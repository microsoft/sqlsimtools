#include "schema_builder.h"
#include "timestamp_helper.h"
#include "tpce_tables.h"
#include "egen_loader.h"
#include "json_output.h"
#include "database_safety.h"
#include "procedure_normalization.h"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <chrono>
#include <algorithm>
#include <filesystem>

// Helper macro for continuation output (like " OK" after a "Doing something..." message)
// Suppressed in JSON mode using the global OutputManager singleton
#define COUT_IF_NOT_JSON (OutputManager::instance().isJsonMode() ? getNullStream() : std::cout)

namespace tpcesimbuild {

namespace {
const std::vector<std::pair<std::string, std::string>>& procedureScripts() {
    static const std::vector<std::pair<std::string, std::string>> files = {
        {"Get_Next_T_ID.sql", "Get_Next_T_ID helper"},
        {"BrokerVolume.sql", "Broker-Volume (1 frame)"},
        {"CustomerPosition.sql", "Customer-Position (2 frames)"},
        {"MarketWatch.sql", "Market-Watch (1 frame)"},
        {"SecurityDetail.sql", "Security-Detail (1 frame)"},
        {"TradeLookup.sql", "Trade-Lookup (4 frames)"},
        {"TradeOrder.sql", "Trade-Order (4 frames)"},
        {"TradeStatus.sql", "Trade-Status (1 frame)"},
        {"TradeUpdate.sql", "Trade-Update (3 frames)"},
        {"MarketFeed.sql", "Market-Feed (1 frame)"},
        {"TradeResult.sql", "Trade-Result (6 frames)"},
        {"DataMaintenance.sql", "Data-Maintenance (1 frame)"}
    };
    return files;
}
}

SchemaBuilder::SchemaBuilder(const BuildConfig& config)
    : config_(config) {
}

bool SchemaBuilder::build() {
    const auto targetError = validateBuildTarget(config_.databaseName, config_.dropExisting, config_.useExisting);
    if (!targetError.empty()) {
        TS_ERR << targetError << std::endl;
        return false;
    }
    for (const auto& script : procedureScripts()) {
        const auto path = std::filesystem::path(config_.buildScriptsPath) / script.first;
        std::error_code error;
        const bool present = std::filesystem::is_regular_file(path, error);
        if (!present || error) {
            log("ERROR: SQL procedure scripts are incomplete: " + path.string() +
                (error ? " (" + error.message() + ")" : " is missing") +
                ". The source-only checkout excludes imported procedures; "
                "provide original replacements with -buildscripts before building a database.");
            return false;
        }
    }
    // Keep the parsed inputs alive: configuration, availability and parsing must succeed
    // before connecting, and especially before a requested database drop.
    EgenDataset dataset(config_);
    auto buildStartTime = std::chrono::high_resolution_clock::now();
    std::string startTimestamp = JsonOutput::getIsoTimestamp();
    
    // Connect to SQL Server
    TS_OUT << "Connecting to database server..." << std::flush;
    if (config_.verbose) {
        COUT_IF_NOT_JSON << "\n";
        TS_OUT << "  Connection string: " << config_.connectionString << std::endl;
        TS_OUT << "  Using access token: " << (!config_.accessToken.empty() ? "Yes" : "No") << std::endl;
    }
    auto startTime = std::chrono::high_resolution_clock::now();
    bool connected = false;
    if (!config_.accessToken.empty()) {
        // Use access token authentication
        connected = db_.connect(config_.connectionString, config_.accessToken);
    } else {
        // Use standard authentication (Windows, SQL, or Entra)
        connected = db_.connect(config_.connectionString);
    }
    if (!connected) {
        std::cerr << std::endl;  // Newline after "Connecting to database server..."
        TS_ERR << "ERROR: Failed to connect:" << std::endl;
        printMultiLineError(db_.getLastError());
        return false;
    }
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
    COUT_IF_NOT_JSON << " Connected successfully (" << duration.count() << " ms)" << std::endl;
    
    // Display SQL Server version
    std::string version = db_.getVersion();
    TS_OUT << version << std::endl;
    
    // Database creation/management
    if (config_.useExisting) {
        // Use existing database - we're already connected to it
        // No need to check existence or switch context
        TS_OUT << "Using existing database '" << config_.databaseName << "'" << std::endl;
        
        std::vector<std::string> results;
        const std::string identitySQL =
            "SELECT CASE WHEN DB_ID() > 4 AND DB_NAME() = N'" + config_.databaseName +
            "' AND HAS_PERMS_BY_NAME(DB_NAME(), 'DATABASE', 'VIEW DEFINITION') = 1 "
            "THEN '1' ELSE '0' END";
        if (!db_.executeQuery(identitySQL, results) || results.size() != 1 || results[0] != "1") {
            TS_ERR << "Cannot verify target database and metadata visibility; refusing to build. "
                   << db_.getLastError() << std::endl;
            return false;
        }
        if (!db_.executeQuery(
                "SELECT CASE WHEN EXISTS (SELECT 1 FROM sys.objects WHERE is_ms_shipped = 0) "
                "THEN '1' ELSE '0' END", results) ||
            results.size() != 1 || (results[0] != "0" && results[0] != "1")) {
            TS_ERR << "Cannot verify database is empty; refusing to build. " << db_.getLastError() << std::endl;
            return false;
        }
        const auto error = validateDatabaseContents(true, results[0] == "1", false, true);
        if (!error.empty()) {
            TS_ERR << error << std::endl;
            return false;
        }
    } else {
        bool exists = false;
        if (!db_.databaseExists(config_.databaseName, exists)) {
            TS_ERR << "Cannot check target database existence; refusing to build. "
                   << db_.getLastError() << std::endl;
            return false;
        }
        const auto error = validateDatabaseContents(exists, false, config_.dropExisting, false);
        if (!error.empty()) {
            TS_ERR << error << std::endl;
            return false;
        }
        if (exists) {
            TS_OUT << "Dropping existing database '" << config_.databaseName << "'..." << std::flush;
            
            // Force disconnect all users and drop
            std::string forceDropSQL = 
                "USE master; "
                "ALTER DATABASE [" + config_.databaseName + "] SET SINGLE_USER WITH ROLLBACK IMMEDIATE; "
                "DROP DATABASE [" + config_.databaseName + "];";
            
            if (!db_.executeDDL(forceDropSQL)) {
                log("ERROR: Could not drop database: " + db_.getLastError());
                return false;
            }
            COUT_IF_NOT_JSON << " Done" << std::endl;
        }
        
        // Calculate optimal sizes based on scale factor
        int dataSizeMB, logSizeMB;
        calculateDatabaseSizes(dataSizeMB, logSizeMB);
        
        TS_OUT << "Creating database '" << config_.databaseName << "' "
               << "(Data: " << dataSizeMB << " MB, Log: " << logSizeMB << " MB)..." << std::flush;
        
        // Try to create database with filegroups (SQL Server supports it, Azure/Fabric will fall back)
        std::string createDbSQL = generateCreateDatabaseSQL();
        if (db_.executeDDL(createDbSQL)) {
            // Success - database created with filegroups
            hasFixedFilegroup = true;
            hasScalingFilegroup = true;
            hasGrowingFilegroup = true;
            COUT_IF_NOT_JSON << " Done" << std::endl;
        } else {
            // Failed (probably Azure SQL/Fabric) - fall back to simple creation
            if (!db_.createDatabase(config_.databaseName, dataSizeMB, logSizeMB)) {
                log("ERROR: Failed to create database: " + db_.getLastError());
                return false;
            }
            // Filegroups not created, flags remain false
            COUT_IF_NOT_JSON << " Done" << std::endl;
        }
    }
    
    // Switch to target database (only needed for SQL Server when not using -use-existing)
    if (!config_.useExisting) {
        // Enable snapshot isolation BEFORE connecting to the database
        // READ_COMMITTED_SNAPSHOT requires exclusive access, so set it while connected to master
        TS_OUT << "Enabling snapshot isolation..." << std::flush;
        std::string enableSnapshot = "ALTER DATABASE [" + config_.databaseName + "] SET ALLOW_SNAPSHOT_ISOLATION ON";
        if (db_.executeDDL(enableSnapshot)) {
            COUT_IF_NOT_JSON << " OK" << std::endl;
        } else {
            COUT_IF_NOT_JSON << " SKIPPED (not supported)" << std::endl;
        }
        
        // Enable READ_COMMITTED_SNAPSHOT for TPC-E workload
        TS_OUT << "Enabling read committed snapshot..." << std::flush;
        std::string enableRCS = "ALTER DATABASE [" + config_.databaseName + "] SET READ_COMMITTED_SNAPSHOT ON";
        if (db_.executeDDL(enableRCS)) {
            COUT_IF_NOT_JSON << " OK" << std::endl;
        } else {
            COUT_IF_NOT_JSON << " SKIPPED (not supported)" << std::endl;
        }
        
        // Now connect to the database
        if (!db_.useDatabase(config_.databaseName)) {
            log("ERROR: Failed to use database: " + db_.getLastError());
            return false;
        }
    } else {
        // For existing databases, detect if filegroups already exist
        detectFilegroups();
        
        // Check if snapshot isolation is enabled (required for TPC-E stored procedures)
        checkSnapshotIsolation();
    }
    
    // Standard TPC-E build: Optimal order for performance
    // PHASE 3: Schema Creation
    if (!config_.jsonOutput) {
        TS_OUT << std::string(70, '=') << std::endl;
        TS_OUT << "[PHASE 3] Schema Creation" << std::endl;
        TS_OUT << std::string(70, '=') << std::endl;
    }
    
    // 1. Create tables (without indexes/FKs)
    if (!createTables()) {
        return false;
    }
    
    // 2. Set recovery model to SIMPLE for faster bulk loading
    // This will fail gracefully on Azure SQL Database/Fabric which don't support recovery model changes
    bool needRecoveryRestore = false;
    
    // PHASE 4: Data Loading
    if (!config_.jsonOutput) {
        TS_OUT << std::string(70, '=') << std::endl;
        TS_OUT << "[PHASE 4] Data Loading" << std::endl;
        TS_OUT << std::string(70, '=') << std::endl;
    }
    
    TS_OUT << "Setting recovery model to SIMPLE for bulk load..." << std::flush;
    if (db_.setRecoveryModel(config_.databaseName, "SIMPLE")) {
        COUT_IF_NOT_JSON << " OK" << std::endl;
        needRecoveryRestore = true;
    } else {
        COUT_IF_NOT_JSON << " SKIPPED (not supported or already SIMPLE)" << std::endl;
    }
    
    dataset.load();
    
    // PHASE 5: Finalization (indexes, foreign keys, stored procedures, validation)
    if (!config_.jsonOutput) {
        TS_OUT << std::string(70, '=') << std::endl;
        TS_OUT << "[PHASE 5] Finalization" << std::endl;
        TS_OUT << std::string(70, '=') << std::endl;
    }
    
    // 4. Add indexes (now that data is loaded, still in SIMPLE recovery)
    if (config_.createIndexes) {
        if (!createIndexes()) {
            return false;
        }
    } else {
        TS_OUT << "Skipping index creation (-noindex specified)" << std::endl;
    }
    
    // 5. Add foreign keys (after indexes for better performance)
    if (config_.createForeignKeys) {
        if (!createForeignKeys()) {
            return false;
        }
    } else {
        TS_OUT << "Skipping foreign key creation (-noindex specified)" << std::endl;
    }

    // 6. Create stored procedures (after schema is complete)
    if (!createStoredProcedures()) {
        return false;
    }

        // 7. Validate everything was created
    if (!validateSchema()) {
        return false;
    }
    
    // 8. Restore recovery model to FULL (final step after all objects created)
    if (needRecoveryRestore) {
        TS_OUT << "Restoring recovery model to FULL..." << std::flush;
        if (db_.setRecoveryModel(config_.databaseName, "FULL")) {
            COUT_IF_NOT_JSON << " OK" << std::endl;
        } else {
            COUT_IF_NOT_JSON << " WARNING: Could not restore recovery model" << std::endl;
        }
    }
    // Absence of this final marker makes partial/legacy databases unusable by EGen runtime.
    dataset.writeMetadata(db_);
    

    // Calculate and display timing statistics
    auto buildEndTime = std::chrono::high_resolution_clock::now();
    auto totalDuration = std::chrono::duration_cast<std::chrono::seconds>(buildEndTime - buildStartTime);
    
    // Get database size
    long long consumedMB = db_.getDatabaseConsumedSize(config_.databaseName);
    
    // Get server edition for reporting
    std::string serverEdition = db_.getEngineEdition();
    
    // Query data and log file sizes separately (for detailed breakdown)
    std::string sizeQuery = 
        "SELECT "
        "  SUM(CASE WHEN type = 0 THEN CAST(size AS BIGINT) * 8 / 1024 END) AS DataAllocatedMB, "
        "  SUM(CASE WHEN type = 0 THEN CAST(FILEPROPERTY(name, 'SpaceUsed') AS BIGINT) * 8 / 1024 END) AS DataUsedMB, "
        "  SUM(CASE WHEN type = 1 THEN CAST(size AS BIGINT) * 8 / 1024 END) AS LogAllocatedMB, "
        "  SUM(CASE WHEN type = 1 THEN CAST(FILEPROPERTY(name, 'SpaceUsed') AS BIGINT) * 8 / 1024 END) AS LogUsedMB "
        "FROM sys.database_files";
    
    long long dataAllocated = 0, dataUsed = 0, logAllocated = 0, logUsed = 0;
    std::vector<std::string> sizeResults;
    if (db_.executeQuery(sizeQuery, sizeResults) && sizeResults.size() >= 4) {
        try {
            dataAllocated = std::stoll(sizeResults[0]);
            dataUsed = std::stoll(sizeResults[1]);
            logAllocated = std::stoll(sizeResults[2]);
            logUsed = std::stoll(sizeResults[3]);
        } catch (...) {
            // Keep zeros on failure
        }
    }
    
    if (config_.jsonOutput) {
        // Output JSON result
        BuildResult result;
        result.startTime = startTimestamp;
        result.endTime = JsonOutput::getIsoTimestamp();
        result.databaseName = config_.databaseName;
        result.scaleFactor = config_.scaleFactor;
        result.threadCount = config_.threadCount;
        result.serverEdition = serverEdition;
        result.success = true;
        result.totalTimeSeconds = static_cast<double>(totalDuration.count());
        result.databaseSizeMB = consumedMB;
        result.dataUsedMB = dataUsed;
        result.dataAllocatedMB = dataAllocated;
        result.logUsedMB = logUsed;
        result.logAllocatedMB = logAllocated;
        
        // Collect table row counts
        for (const auto& tableName : TPCETables::ALL_TABLES) {
            std::vector<std::string> rowCountResults;
            std::string countSQL = "SELECT COUNT(*) FROM " + tableName;
            if (db_.executeQuery(countSQL, rowCountResults) && !rowCountResults.empty()) {
                try {
                    result.tableCounts[tableName] = std::stoll(rowCountResults[0]);
                } catch (...) {
                    result.tableCounts[tableName] = 0;
                }
            }
        }
        
        std::cout << result.toJson() << std::endl;
    } else {
        // Normal text output
        TS_OUT << "========================================" << std::endl;
        TS_OUT << "  BUILD STATISTICS" << std::endl;
        TS_OUT << "========================================" << std::endl;
        TS_OUT << "  Total Build Time: " << totalDuration.count() << " seconds" << std::endl;
        
        // Format size display
        if (consumedMB >= 1024) {
            double sizeGB = consumedMB / 1024.0;
            TS_OUT << "  Database Size (consumed): " << std::fixed << std::setprecision(2) 
                   << sizeGB << " GB (" << consumedMB << " MB)" << std::endl;
        } else {
            TS_OUT << "  Database Size (consumed): " << consumedMB << " MB" << std::endl;
        }
        
        TS_OUT << "========================================" << std::endl;
    }
    return true;
}

bool SchemaBuilder::createTables() {
    TS_OUT << "Creating " << TPCETables::ALL_TABLES.size() << " TPC-E tables..." << std::endl;
    
    auto tables = TPCETables::getTableDDL();
    size_t totalTables = tables.size();
    
    for (size_t i = 0; i < totalTables; ++i) {
        std::string tableName = TPCETables::ALL_TABLES[i];
        TS_OUT << "  [" << (i + 1) << "/" << totalTables << "] Creating " << tableName << "..." << std::flush;
        
        // Get the filegroup clause for this table (empty if filegroups not available)
        std::string filegroupClause = getTableFilegroup(tableName);
        std::string ddl = tables[i];
        
        // Strip PRIMARY KEY constraints if -noindex specified (creates heap tables)
        if (!config_.createIndexes) {
            // Remove PRIMARY KEY (...) clause from DDL
            // Handles both: "PRIMARY KEY (col)" and "PRIMARY KEY (col)," and ",\n    PRIMARY KEY (col)"
            size_t pkPos = ddl.find("PRIMARY KEY");
            if (pkPos != std::string::npos) {
                // Find the opening parenthesis after PRIMARY KEY
                size_t openParen = ddl.find('(', pkPos);
                if (openParen != std::string::npos) {
                    // Find matching closing parenthesis
                    int parenCount = 1;
                    size_t closeParen = openParen + 1;
                    while (closeParen < ddl.length() && parenCount > 0) {
                        if (ddl[closeParen] == '(') parenCount++;
                        else if (ddl[closeParen] == ')') parenCount--;
                        closeParen++;
                    }
                    
                    // Determine what to remove: start from before PRIMARY KEY, end after closing paren
                    size_t removeStart = pkPos;
                    size_t removeEnd = closeParen;
                    
                    // Skip any whitespace after closing paren
                    while (removeEnd < ddl.length() && (ddl[removeEnd] == ' ' || ddl[removeEnd] == '\n' || ddl[removeEnd] == '\r' || ddl[removeEnd] == '\t')) {
                        removeEnd++;
                    }
                    
                    // Check for comma after - if present, remove it (PRIMARY KEY is followed by more constraints)
                    bool commaAfter = (removeEnd < ddl.length() && ddl[removeEnd] == ',');
                    if (commaAfter) {
                        removeEnd++; // Include the comma after
                    }
                    
                    // Check for comma before PRIMARY KEY (PRIMARY KEY is preceded by column definitions)
                    size_t searchBack = removeStart;
                    while (searchBack > 0 && (ddl[searchBack-1] == ' ' || ddl[searchBack-1] == '\n' || ddl[searchBack-1] == '\r' || ddl[searchBack-1] == '\t')) {
                        searchBack--;
                    }
                    bool commaBefore = (searchBack > 0 && ddl[searchBack-1] == ',');
                    
                    // If there's a comma before but NOT after, remove the comma before
                    // (This handles case where PRIMARY KEY is the last constraint)
                    if (commaBefore && !commaAfter) {
                        removeStart = searchBack - 1;
                    }
                    
                    // Remove the PRIMARY KEY clause
                    ddl = ddl.substr(0, removeStart) + ddl.substr(removeEnd);
                }
            }
        }
        
        // Add filegroup clause if available
        if (!filegroupClause.empty()) {
            size_t semicolonPos = ddl.rfind(';');
            if (semicolonPos != std::string::npos) {
                ddl = ddl.substr(0, semicolonPos) + filegroupClause + ";";
            } else {
                ddl += filegroupClause;
            }
        }
        
        if (!executeSQL(ddl, "Create " + tableName)) {
            COUT_IF_NOT_JSON << " FAILED" << std::endl;
            return false;
        }
        COUT_IF_NOT_JSON << " OK" << std::endl;
        
        // Show progress at 25% intervals
        if ((i + 1) % (totalTables / 4) == 0 && (i + 1) != totalTables) {
            TS_OUT << "  Progress: " << ((i + 1) * 100 / totalTables) << "% complete" << std::endl;
        }
    }
    
    TS_OUT << "All " << totalTables << " tables created successfully" << std::endl;
    
    // Create SEQUENCE for Trade ID generation
    TS_OUT << "Creating TRADE_ID_SEQ sequence..." << std::flush;
    std::string createSeqSQL = 
        "CREATE SEQUENCE TRADE_ID_SEQ "
        "AS BIGINT "
        "START WITH 1 "
        "INCREMENT BY 1 "
        "MINVALUE 1 "
        "MAXVALUE 9223372036854775807 "
        "NO CYCLE "
        "CACHE 50";  // Cache improves performance under high concurrency
    
    if (!db_.executeDDL(createSeqSQL)) {
        COUT_IF_NOT_JSON << " FAILED" << std::endl;
        log("Failed to create TRADE_ID_SEQ: " + db_.getLastError());
        return false;
    }
    COUT_IF_NOT_JSON << " OK" << std::endl;
    
    return true;
}

bool SchemaBuilder::createIndexes() {
    TS_OUT << "Creating indexes..." << std::endl;
    
    // Before adding PRIMARY KEY, reset TRADE_ID_SEQ to start after existing data
    TS_OUT << "  Resetting TRADE_ID_SEQ to match loaded data..." << std::flush;
    std::string resetSeqSQL = 
        "DECLARE @MaxTradeId BIGINT; "
        "DECLARE @SQL NVARCHAR(MAX); "
        "SELECT @MaxTradeId = ISNULL(MAX(T_ID), 0) FROM TRADE; "
        "SET @SQL = N'ALTER SEQUENCE TRADE_ID_SEQ RESTART WITH ' + CAST(@MaxTradeId + 1 AS NVARCHAR(20)); "
        "EXEC sp_executesql @SQL;";
    
    if (!db_.executeDDL(resetSeqSQL)) {
        COUT_IF_NOT_JSON << " FAILED" << std::endl;
        log("Failed to reset TRADE_ID_SEQ: " + db_.getLastError());
        return false;
    }
    COUT_IF_NOT_JSON << " OK" << std::endl;
    
    // First add PRIMARY KEY and CHECK constraints to TRADE table (were deferred for bulk load performance)
    TS_OUT << "  Adding PRIMARY KEY to TRADE table..." << std::flush;
    if (!db_.executeDDL("ALTER TABLE TRADE ADD CONSTRAINT PK_TRADE PRIMARY KEY (T_ID)")) {
        COUT_IF_NOT_JSON << " FAILED" << std::endl;
        log("Failed to add PRIMARY KEY to TRADE: " + db_.getLastError());
        return false;
    }
    COUT_IF_NOT_JSON << " OK" << std::endl;
    
    TS_OUT << "  Adding CHECK constraints to TRADE table..." << std::flush;
    if (!db_.executeDDL("ALTER TABLE TRADE ADD CONSTRAINT CHK_TRADE_QTY CHECK (T_QTY > 0)")) {
        COUT_IF_NOT_JSON << " FAILED" << std::endl;
        log("Failed to add CHECK constraint: " + db_.getLastError());
        return false;
    }
    if (!db_.executeDDL("ALTER TABLE TRADE ADD CONSTRAINT CHK_TRADE_BID_PRICE CHECK (T_BID_PRICE > 0)")) {
        COUT_IF_NOT_JSON << " FAILED" << std::endl;
        return false;
    }
    if (!db_.executeDDL("ALTER TABLE TRADE ADD CONSTRAINT CHK_TRADE_CHRG CHECK (T_CHRG >= 0)")) {
        COUT_IF_NOT_JSON << " FAILED" << std::endl;
        return false;
    }
    if (!db_.executeDDL("ALTER TABLE TRADE ADD CONSTRAINT CHK_TRADE_COMM CHECK (T_COMM >= 0)")) {
        COUT_IF_NOT_JSON << " FAILED" << std::endl;
        return false;
    }
    if (!db_.executeDDL("ALTER TABLE TRADE ADD CONSTRAINT CHK_TRADE_TAX CHECK (T_TAX >= 0)")) {
        COUT_IF_NOT_JSON << " FAILED" << std::endl;
        return false;
    }
    COUT_IF_NOT_JSON << " OK" << std::endl;
    
    auto indexes = TPCETables::getIndexDDL();
    
    size_t totalIndexes = indexes.size();
    
    // Add filegroup clauses to indexes if filegroups are available
    for (size_t i = 0; i < totalIndexes; ++i) {
        std::string& indexDDL = indexes[i];
        
        // Extract table name from index DDL (format: "CREATE INDEX name ON TABLE(...)")
        size_t onPos = indexDDL.find(" ON ");
        if (onPos != std::string::npos) {
            size_t tableStart = onPos + 4;
            size_t tableEnd = indexDDL.find('(', tableStart);
            if (tableEnd != std::string::npos) {
                std::string tableName = indexDDL.substr(tableStart, tableEnd - tableStart);
                std::string filegroupClause = getTableFilegroup(tableName);
                
                if (!filegroupClause.empty()) {
                    // Insert filegroup clause before closing parenthesis
                    size_t closeParenPos = indexDDL.rfind(')');
                    if (closeParenPos != std::string::npos) {
                        indexDDL.insert(closeParenPos + 1, filegroupClause);
                    }
                }
            }
        }
    }
    
    if (config_.threadCount == 1) {
        // Sequential index creation
        size_t successCount = 0;
        
        for (size_t i = 0; i < totalIndexes; ++i) {
            TS_OUT << "  [" << (i + 1) << "/" << totalIndexes << "] Creating index..." << std::flush;
            
            if (!db_.executeDDL(indexes[i])) {
                COUT_IF_NOT_JSON << " WARNING: Failed" << std::endl;
                log("Index creation failed: " + db_.getLastError());
            } else {
                COUT_IF_NOT_JSON << " OK" << std::endl;
                successCount++;
            }
        }
        
        TS_OUT << "Indexes created: " << successCount << "/" << totalIndexes << " successful" << std::endl;
        return true;
    }
    
    // Parallel index creation
    TS_OUT << "  Using parallel index creation (multiple connections)..." << std::endl;
    auto startTime = std::chrono::high_resolution_clock::now();
    
    std::atomic<int> successCount(0);
    std::vector<std::thread> threads;
    
    // Use configured thread count
    const int numWorkers = (totalIndexes < config_.threadCount) ? static_cast<int>(totalIndexes) : config_.threadCount;
    
    for (int workerId = 0; workerId < numWorkers; ++workerId) {
        threads.emplace_back([this, &indexes, workerId, numWorkers, totalIndexes, &successCount]() {
            // Each thread creates its own connection
            ODBCHelper threadDb;
            bool connected = false;
            if (!config_.accessToken.empty()) {
                connected = threadDb.connect(config_.connectionString, config_.accessToken);
            } else {
                connected = threadDb.connect(config_.connectionString);
            }
            if (!connected) {
                printThreadSafeMessage("  ERROR: Worker " + std::to_string(workerId) + 
                                      " failed to connect - " + threadDb.getLastError());
                return;
            }
            
            // Process indexes assigned to this worker
            for (size_t i = workerId; i < totalIndexes; i += numWorkers) {
                if (createIndexInThread(indexes[i], static_cast<int>(i + 1), 
                                       static_cast<int>(totalIndexes), successCount)) {
                    // Success handled in createIndexInThread
                } else {
                    // Error already logged in createIndexInThread
                }
            }
            
            threadDb.disconnect();
        });
    }
    
    // Wait for all threads to complete
    for (auto& thread : threads) {
        thread.join();
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
    
    TS_OUT << "Indexes created: " << successCount << "/" << totalIndexes 
           << " successful (" << duration.count() << " ms)" << std::endl;
    return true;
}

bool SchemaBuilder::createForeignKeys() {
    TS_OUT << "Creating foreign keys..." << std::endl;
    auto fks = TPCETables::getForeignKeyDDL();
    
    size_t totalFKs = fks.size();
    
    if (config_.threadCount == 1) {
        // Sequential FK creation
        size_t fkSuccessCount = 0;
        
        for (size_t i = 0; i < totalFKs; ++i) {
            TS_OUT << "  [" << (i + 1) << "/" << totalFKs << "] Creating foreign key..." << std::flush;
            
            if (!db_.executeDDL(fks[i])) {
                COUT_IF_NOT_JSON << " WARNING: Failed" << std::endl;
                log("FK creation failed: " + db_.getLastError());
            } else {
                COUT_IF_NOT_JSON << " OK" << std::endl;
                fkSuccessCount++;
            }
        }
        
        TS_OUT << "Foreign keys created: " << fkSuccessCount << "/" << totalFKs << " successful" << std::endl;
        return true;
    }
    
    // Parallel FK creation
    TS_OUT << "  Using parallel foreign key creation (multiple connections)..." << std::endl;
    auto startTime = std::chrono::high_resolution_clock::now();
    
    std::atomic<int> fkSuccessCount(0);
    std::vector<std::thread> threads;
    
    // Use configured thread count
    const int numWorkers = (totalFKs < config_.threadCount) ? static_cast<int>(totalFKs) : config_.threadCount;
    for (int workerId = 0; workerId < numWorkers; ++workerId) {
        threads.emplace_back([this, &fks, workerId, numWorkers, totalFKs, &fkSuccessCount]() {
            ODBCHelper threadDb;
            bool connected = false;
            if (!config_.accessToken.empty()) {
                connected = threadDb.connect(config_.connectionString, config_.accessToken);
            } else {
                connected = threadDb.connect(config_.connectionString);
            }
            if (!connected) {
                printThreadSafeMessage("  ERROR: FK Worker " + std::to_string(workerId) + 
                                      " failed to connect - " + threadDb.getLastError());
                return;
            }
            
            // Process FKs assigned to this worker
            for (size_t i = workerId; i < totalFKs; i += numWorkers) {
                if (createFKInThread(fks[i], static_cast<int>(i + 1), 
                                    static_cast<int>(totalFKs), fkSuccessCount)) {
                    // Success handled in createFKInThread
                }
            }
            
            threadDb.disconnect();
        });
    }
    
    // Wait for all threads
    for (auto& thread : threads) {
        thread.join();
    }
    
    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
    
    TS_OUT << "Foreign keys created: " << fkSuccessCount << "/" << totalFKs 
           << " successful (" << duration.count() << " ms)" << std::endl;
    return true;
}

bool SchemaBuilder::validateSchema() {
    TS_OUT << "Validating schema..." << std::flush;
    
    int tableCount = 0;
    for (const auto& tableName : TPCETables::ALL_TABLES) {
        if (db_.tableExists(tableName)) {
            tableCount++;
        } else {
            log("WARNING: Table " + tableName + " not found!");
        }
    }
    
    bool allTablesFound = (tableCount == static_cast<int>(TPCETables::ALL_TABLES.size()));
    
    if (allTablesFound) {
        COUT_IF_NOT_JSON << " OK (" << tableCount << "/" << TPCETables::ALL_TABLES.size() << " tables)" << std::endl;
    } else {
        COUT_IF_NOT_JSON << " WARNING: Only found " << tableCount << "/" << TPCETables::ALL_TABLES.size() << " tables" << std::endl;
    }
    
    return allTablesFound;
}

void SchemaBuilder::setProgressCallback(void (*callback)(const std::string&)) {
    progressCallback_ = callback;
}

void SchemaBuilder::log(const std::string& message) {
    // Always show ERROR messages, verbose flag only controls other messages
    bool isError = (message.find("ERROR") != std::string::npos || 
                    message.find("Failed") != std::string::npos ||
                    message.find("failed") != std::string::npos);
    
    // In JSON mode, collect errors for JSON output
    if (OutputManager::instance().isJsonMode() && isError) {
        OutputManager::instance().addError(message);
    }
    
    if (config_.verbose || isError) {
        if (isError) {
            // Check if message contains newlines (multi-line ODBC errors)
            if (message.find('\n') != std::string::npos) {
                printMultiLineError(message);
            } else {
                TS_ERR << message << std::endl;
            }
        } else {
            TS_OUT << message << std::endl;
        }
    }
    if (progressCallback_) {
        progressCallback_(message);
    }
}

void SchemaBuilder::logInfoMessages() {
    const auto& infoMsgs = db_.getInfoMessages();
    if (!infoMsgs.empty() && config_.verbose) {
        for (const auto& msg : infoMsgs) {
            log("  INFO: " + msg);
        }
    }
}

bool SchemaBuilder::executeSQL(const std::string& sql, const std::string& description) {
    if (!db_.executeDDL(sql)) {
        log("ERROR executing " + description + ": " + db_.getLastError());
        return false;
    }
    logInfoMessages();
    return true;
}

void SchemaBuilder::calculateDatabaseSizes(int& dataSizeMB, int& logSizeMB) const {
    // TPC-E size estimates based on scale factor (customers)
    // Base formula: DataSize = ScaleFactor * RowsPerCustomer * AvgRowSize
    
    int scaleFactor = config_.scaleFactor;
    
    // Estimate data size components (in KB)
    long long customerData = scaleFactor * 1; // 1 KB per customer with related data
    long long accountData = static_cast<long long>(scaleFactor * 3 * 0.5); // ~3 accounts per customer, 0.5 KB each
    long long companyData = scaleFactor / 2; // EGen: 500 companies per 1000 customers
    long long securityData = scaleFactor * 685LL / 1000;
    const long long tradeCount = scaleFactor * static_cast<long long>(config_.daysInitialTrades) *
                                 28800 / config_.egenScaleFactor;
    long long tradeData = tradeCount / 5; // Roughly 0.2 KB per trade before related tables/indexes
    long long holdingData = static_cast<long long>(scaleFactor * 100 * 0.15); // ~100 holdings/customer, 0.15 KB each
    long long referenceData = 100; // Reference tables (small)
    
    // Total data in KB, then convert to MB
    long long totalDataKB = customerData + accountData + companyData + securityData + 
                            tradeData + holdingData + referenceData;
    
    // Account for indexes (typically 1.5-2x data size for TPC-E)
    long long totalWithIndexesKB = totalDataKB * 2;
    
    // Convert to MB and add 20% buffer
    // Bound initial preallocation to 1 TiB; larger requested datasets use file autogrowth.
    dataSizeMB = static_cast<int>(std::min(totalWithIndexesKB / 1024 * 12 / 10, 1048576LL));
    
    // Round up to nearest 100 MB for cleaner allocation
    dataSizeMB = ((dataSizeMB + 99) / 100) * 100;
    
    // Minimum size: 100 MB
    if (dataSizeMB < 100) dataSizeMB = 100;
    
    // Log size: 10-15% of data size for bulk insert operations (SIMPLE recovery)
    logSizeMB = dataSizeMB / 8;
    
    // Round up to nearest 50 MB
    logSizeMB = ((logSizeMB + 49) / 50) * 50;
    
    // Minimum log size: 50 MB
    if (logSizeMB < 50) logSizeMB = 50;
}

void SchemaBuilder::printThreadSafeMessage(const std::string& message) {
    std::lock_guard<std::mutex> lock(consoleMutex_);
    TS_OUT << message << std::endl;
}

bool SchemaBuilder::createIndexInThread(const std::string& indexDDL, int indexNum, 
                                        int totalIndexes, std::atomic<int>& successCount) {
    ODBCHelper threadDb;
    bool connected = false;
    if (!config_.accessToken.empty()) {
        connected = threadDb.connect(config_.connectionString, config_.accessToken);
    } else {
        connected = threadDb.connect(config_.connectionString);
    }
    if (!connected) {
        printThreadSafeMessage("  [" + std::to_string(indexNum) + "/" + 
                              std::to_string(totalIndexes) + "] ERROR: Connection failed");
        return false;
    }
    
    // Switch to target database (only needed when not using -use-existing mode)
    if (!config_.useExisting) {
        if (!threadDb.useDatabase(config_.databaseName)) {
            printThreadSafeMessage("  [" + std::to_string(indexNum) + "/" + 
                                  std::to_string(totalIndexes) + "] ERROR: Cannot use database");
            threadDb.disconnect();
            return false;
        }
    }
    
    printThreadSafeMessage("  [" + std::to_string(indexNum) + "/" + 
                          std::to_string(totalIndexes) + "] Creating index...");
    
    if (!threadDb.executeDDL(indexDDL)) {
        printThreadSafeMessage("  [" + std::to_string(indexNum) + "/" + 
                              std::to_string(totalIndexes) + "] WARNING: Failed - " + 
                              threadDb.getLastError());
        threadDb.disconnect();
        return false;
    }
    
    // Log any info messages from SQL_SUCCESS_WITH_INFO
    if (config_.verbose) {
        for (const auto& msg : threadDb.getInfoMessages()) {
            printThreadSafeMessage("  [" + std::to_string(indexNum) + "/" + 
                                  std::to_string(totalIndexes) + "] INFO: " + msg);
        }
    }
    
    printThreadSafeMessage("  [" + std::to_string(indexNum) + "/" + 
                          std::to_string(totalIndexes) + "] OK");
    successCount++;
    threadDb.disconnect();
    return true;
}

bool SchemaBuilder::createFKInThread(const std::string& fkDDL, int fkNum, 
                                     int totalFKs, std::atomic<int>& successCount) {
    ODBCHelper threadDb;
    bool connected = false;
    if (!config_.accessToken.empty()) {
        connected = threadDb.connect(config_.connectionString, config_.accessToken);
    } else {
        connected = threadDb.connect(config_.connectionString);
    }
    if (!connected) {
        printThreadSafeMessage("  [" + std::to_string(fkNum) + "/" + 
                              std::to_string(totalFKs) + "] ERROR: Connection failed");
        return false;
    }
    
    // Switch to target database (only needed when not using -use-existing mode)
    if (!config_.useExisting) {
        if (!threadDb.useDatabase(config_.databaseName)) {
            printThreadSafeMessage("  [" + std::to_string(fkNum) + "/" + 
                                  std::to_string(totalFKs) + "] ERROR: Cannot use database");
            threadDb.disconnect();
            return false;
        }
    }
    
    printThreadSafeMessage("  [" + std::to_string(fkNum) + "/" + 
                          std::to_string(totalFKs) + "] Creating foreign key...");
    
    if (!threadDb.executeDDL(fkDDL)) {
        printThreadSafeMessage("  [" + std::to_string(fkNum) + "/" + 
                              std::to_string(totalFKs) + "] WARNING: Failed - " + 
                              threadDb.getLastError());
        threadDb.disconnect();
        return false;
    }
    
    // Log any info messages from SQL_SUCCESS_WITH_INFO
    if (config_.verbose) {
        for (const auto& msg : threadDb.getInfoMessages()) {
            printThreadSafeMessage("  [" + std::to_string(fkNum) + "/" + 
                                  std::to_string(totalFKs) + "] INFO: " + msg);
        }
    }
    
    printThreadSafeMessage("  [" + std::to_string(fkNum) + "/" + 
                          std::to_string(totalFKs) + "] OK");
    successCount++;
    threadDb.disconnect();
    return true;
}

bool SchemaBuilder::generateDatabaseScript(const std::string& filename) {
    // Try to open the file - this validates the path is writable
    std::ofstream scriptFile(filename);
    if (!scriptFile.is_open()) {
        std::cerr << "ERROR: Could not create script file: " << filename << std::endl;
        std::cerr << "       Check that the path exists and you have write permissions" << std::endl;
        return false;
    }
    
    // Write header
    scriptFile << "----------------------------------------------------------------\n";
    scriptFile << "--\n";
    scriptFile << "--  TPC-E Database Creation Script\n";
    scriptFile << "--  Generated by tpcesimbuild\n";
    scriptFile << "--\n";
    scriptFile << "--  Database: " << config_.databaseName << "\n";
    scriptFile << "--  Scale Factor: " << config_.scaleFactor << " customers\n";
    scriptFile << "--\n";
    scriptFile << "--  Instructions:\n";
    scriptFile << "--  1. Review and customize file paths below\n";
    scriptFile << "--  2. Execute this script to create the database\n";
    scriptFile << "--  3. Run tpcesimbuild with -use-existing to load data\n";
    scriptFile << "--\n";
    scriptFile << "----------------------------------------------------------------\n\n";
    
    // Generate the CREATE DATABASE SQL
    scriptFile << generateCreateDatabaseSQL();
    scriptFile << "\nGO\n\n";
    
    // Add snapshot isolation configuration
    scriptFile << "----------------------------------------------------------------\n";
    scriptFile << "-- Configure snapshot isolation for TPC-E stored procedures\n";
    scriptFile << "----------------------------------------------------------------\n\n";
    scriptFile << "ALTER DATABASE [" << config_.databaseName << "] SET ALLOW_SNAPSHOT_ISOLATION ON;\n";
    scriptFile << "GO\n\n";
    scriptFile << "ALTER DATABASE [" << config_.databaseName << "] SET READ_COMMITTED_SNAPSHOT ON;\n";
    scriptFile << "GO\n";
    
    scriptFile.close();
    TS_OUT << "Generated script with filegroups for optimal performance." << std::endl;
    return true;
}

std::string SchemaBuilder::generateCreateDatabaseSQL() const {
    // Calculate sizes
    int dataSizeMB, logSizeMB;
    calculateDatabaseSizes(dataSizeMB, logSizeMB);
    
    // Size allocation across filegroups (based on TPC-E spec):
    // PRIMARY: 10% (metadata)
    // fixed_fg: 15% (reference data)
    // scaling_fg: 35% (customers, companies, securities)
    // growing_fg: 40% (trades, holdings)
    int primarySizeMB = dataSizeMB / 10;
    int fixedSizeMB = (dataSizeMB * 15) / 100;
    int scalingSizeMB = (dataSizeMB * 35) / 100;
    int growingSizeMB = (dataSizeMB * 40) / 100;
    
    std::ostringstream sql;
    sql << "CREATE DATABASE [" << config_.databaseName << "]\n";
    sql << "ON PRIMARY\n";
    sql << "(\n";
    sql << "    NAME = '" << config_.databaseName << "_Data',\n";
    sql << "    FILENAME = 'C:\\SQLData\\" << config_.databaseName << "_Data.mdf',\n";
    sql << "    SIZE = " << primarySizeMB << "MB,\n";
    sql << "    FILEGROWTH = " << (primarySizeMB / 2) << "MB\n";
    sql << "),\n";
    sql << "FILEGROUP fixed_fg\n";
    sql << "(\n";
    sql << "    NAME = '" << config_.databaseName << "_Fixed',\n";
    sql << "    FILENAME = 'C:\\SQLData\\" << config_.databaseName << "_Fixed.ndf',\n";
    sql << "    SIZE = " << fixedSizeMB << "MB,\n";
    sql << "    FILEGROWTH = " << (fixedSizeMB / 2) << "MB\n";
    sql << "),\n";
    sql << "FILEGROUP scaling_fg\n";
    sql << "(\n";
    sql << "    NAME = '" << config_.databaseName << "_Scaling',\n";
    sql << "    FILENAME = 'C:\\SQLData\\" << config_.databaseName << "_Scaling.ndf',\n";
    sql << "    SIZE = " << scalingSizeMB << "MB,\n";
    sql << "    FILEGROWTH = " << (scalingSizeMB / 2) << "MB\n";
    sql << "),\n";
    sql << "FILEGROUP growing_fg\n";
    sql << "(\n";
    sql << "    NAME = '" << config_.databaseName << "_Growing',\n";
    sql << "    FILENAME = 'C:\\SQLData\\" << config_.databaseName << "_Growing.ndf',\n";
    sql << "    SIZE = " << growingSizeMB << "MB,\n";
    sql << "    FILEGROWTH = " << (growingSizeMB / 2) << "MB\n";
    sql << ")\n";
    sql << "LOG ON\n";
    sql << "(\n";
    sql << "    NAME = '" << config_.databaseName << "_Log',\n";
    sql << "    FILENAME = 'C:\\SQLData\\" << config_.databaseName << "_Log.ldf',\n";
    sql << "    SIZE = " << logSizeMB << "MB,\n";
    sql << "    FILEGROWTH = " << (logSizeMB / 2) << "MB\n";
    sql << ");\n";
    
    return sql.str();
}

bool SchemaBuilder::detectFilegroups() {
    // Query sys.filegroups to see what's available
    // Silently detect - will gracefully fall back to PRIMARY if not found
    hasFixedFilegroup = false;
    hasScalingFilegroup = false;
    hasGrowingFilegroup = false;
    
    // Query sys.filegroups in current database context
    // Works on SQL Server, silently fails on Azure SQL/Fabric
    std::string sql = "SELECT name FROM sys.filegroups WHERE name IN ('fixed_fg', 'scaling_fg', 'growing_fg')";
    
    std::vector<std::string> filegroups;
    if (db_.executeQuery(sql, filegroups)) {
        for (const auto& fg : filegroups) {
            if (fg == "fixed_fg") hasFixedFilegroup = true;
            if (fg == "scaling_fg") hasScalingFilegroup = true;
            if (fg == "growing_fg") hasGrowingFilegroup = true;
        }
    }
    
    // Silently use filegroups if available, fall back to PRIMARY otherwise
    return (hasFixedFilegroup || hasScalingFilegroup || hasGrowingFilegroup);
}

bool SchemaBuilder::checkSnapshotIsolation() {
    // Check if snapshot isolation is enabled
    // Query sys.databases - concatenate values since executeQuery only reads first column
    std::string sql = "SELECT CAST(snapshot_isolation_state AS VARCHAR) + ' ' + "
                      "CAST(is_read_committed_snapshot_on AS VARCHAR) "
                      "FROM sys.databases WHERE name = DB_NAME()";
    
    std::vector<std::string> results;
    if (!db_.executeQuery(sql, results)) {
        // Query failed - might be Azure SQL/Fabric where it's enabled by default
        return true;
    }
    
    // Parse results: "0 0" or "1 1" (state, flag)
    if (results.empty()) {
        return true;
    }
    
    // Extract the two values
    std::istringstream iss(results[0]);
    int snapshotState = 0;
    int readCommittedSnapshot = 0;
    iss >> snapshotState >> readCommittedSnapshot;
    
    // snapshot_isolation_state: 0=OFF, 1=ON (transitioning), 2=ON
    // is_read_committed_snapshot_on: 0=OFF, 1=ON
    bool isSnapshotEnabled = (snapshotState >= 1);
    bool isRCSEnabled = (readCommittedSnapshot == 1);
    
    if (!isSnapshotEnabled || !isRCSEnabled) {
        TS_OUT << "" << std::endl;
        TS_OUT << "========================================" << std::endl;
        TS_OUT << "WARNING: Snapshot Isolation Not Enabled" << std::endl;
        TS_OUT << "========================================" << std::endl;
        TS_OUT << "TPC-E stored procedures require snapshot isolation to be enabled." << std::endl;
        TS_OUT << "Please run these commands before continuing:" << std::endl;
        TS_OUT << "" << std::endl;
        TS_OUT << "  ALTER DATABASE [" << config_.databaseName << "] SET ALLOW_SNAPSHOT_ISOLATION ON;" << std::endl;
        TS_OUT << "  ALTER DATABASE [" << config_.databaseName << "] SET READ_COMMITTED_SNAPSHOT ON;" << std::endl;
        TS_OUT << "" << std::endl;
        TS_OUT << "Current settings:" << std::endl;
        TS_OUT << "  ALLOW_SNAPSHOT_ISOLATION: " << (isSnapshotEnabled ? "ON" : "OFF") << std::endl;
        TS_OUT << "  READ_COMMITTED_SNAPSHOT: " << (isRCSEnabled ? "ON" : "OFF") << std::endl;
        TS_OUT << "========================================" << std::endl;
        TS_OUT << "" << std::endl;
        
        // Don't fail the build, just warn
        return false;
    }
    
    return true;
}

std::string SchemaBuilder::getTableFilegroup(const std::string& tableName) {
    // Fixed tables (reference data)
    if (tableName == "STATUS_TYPE" || tableName == "TAXRATE" || tableName == "ZIP_CODE" ||
        tableName == "EXCHANGE" || tableName == "SECTOR" || tableName == "INDUSTRY" ||
        tableName == "TRADE_TYPE" || tableName == "CHARGE") {
        return hasFixedFilegroup ? " ON fixed_fg" : "";
    }
    
    // Growing tables (transaction data)
    if (tableName == "TRADE" || tableName == "TRADE_HISTORY" || tableName == "TRADE_REQUEST" ||
        tableName == "HOLDING" || tableName == "HOLDING_HISTORY" || tableName == "HOLDING_SUMMARY" ||
        tableName == "CASH_TRANSACTION" || tableName == "SETTLEMENT") {
        return hasGrowingFilegroup ? " ON growing_fg" : "";
    }
    
    // Scaling tables (everything else - customers, companies, securities, etc.)
    return hasScalingFilegroup ? " ON scaling_fg" : "";
}

bool SchemaBuilder::executeSQLFile(const std::string& filepath, const std::string& description) {
    (void)description;  // Parameter reserved for future use
    std::ifstream sqlFile(filepath);
    if (!sqlFile.is_open()) {
        log("ERROR: Could not open SQL file: " + filepath);
        return false;
    }

    std::stringstream buffer;
    buffer << sqlFile.rdbuf();
    std::string sqlContent = buffer.str();
    sqlFile.close();

    if (sqlContent.empty()) {
        log("WARNING: SQL file is empty: " + filepath);
        return true;  // Empty file is not an error
    }

    // Execute the SQL content
    // Split by GO statements for SQL Server batch execution
    std::vector<std::string> batches;
    std::istringstream stream(sqlContent);
    std::string line, currentBatch;
    
    while (std::getline(stream, line)) {
        // Check if line is a GO statement (case-insensitive, standalone)
        std::string trimmedLine = line;
        // Trim leading/trailing whitespace
        trimmedLine.erase(0, trimmedLine.find_first_not_of(" \t\r\n"));
        trimmedLine.erase(trimmedLine.find_last_not_of(" \t\r\n") + 1);
        
        // Skip USE database statements (we're already connected to the target database)
        if (trimmedLine.length() >= 3 && 
            (trimmedLine.substr(0, 3) == "USE" || trimmedLine.substr(0, 3) == "use" || 
             trimmedLine.substr(0, 3) == "Use")) {
            continue;  // Skip this line
        }
        
        if (trimmedLine == "GO" || trimmedLine == "go" || trimmedLine == "Go" || trimmedLine == "gO") {
            if (!currentBatch.empty()) {
                batches.push_back(currentBatch);
                currentBatch.clear();
            }
        } else {
            currentBatch += line + "\n";
        }
    }
    
    // Add remaining batch
    if (!currentBatch.empty()) {
        batches.push_back(currentBatch);
    }

    try {
        for (auto& batch : batches) batch = normalizeProcedureForDeployment(batch);
    } catch (const std::exception& error) {
        log("ERROR: Cannot normalize procedure deployment in " + filepath + ": " + error.what());
        return false;
    }

    // Execute each batch
    for (const auto& batch : batches) {
        if (!batch.empty() && batch.find_first_not_of(" \t\r\n") != std::string::npos) {
            if (!db_.executeDDL(batch)) {
                log("ERROR: Failed to execute batch from " + filepath + ": " + db_.getLastError());
                return false;
            }
        }
    }

    return true;
}

bool SchemaBuilder::createStoredProcedures() {
    TS_OUT << "Creating TPC-E stored procedures..." << std::flush;
    auto startTime = std::chrono::high_resolution_clock::now();

    size_t totalFrames = 0;
    for (const auto& [filename, description] : procedureScripts()) {
        const auto filepath = (std::filesystem::path(config_.buildScriptsPath) / filename).string();
        if (config_.verbose) {
            COUT_IF_NOT_JSON << "\n";
            TS_OUT << "  Creating " << description << "..." << std::flush;
        }
        
        if (!executeSQLFile(filepath, description)) {
            COUT_IF_NOT_JSON << " FAILED" << std::endl;
            log("ERROR: Failed to create stored procedures from " + filepath);
            return false;
        }
        
        if (config_.verbose) {
            COUT_IF_NOT_JSON << " OK" << std::endl;
        }
        
        // Count frames for total
        size_t frameCount = 1;
        if (description.find("2 frames") != std::string::npos) frameCount = 2;
        else if (description.find("3 frames") != std::string::npos) frameCount = 3;
        else if (description.find("4 frames") != std::string::npos) frameCount = 4;
        else if (description.find("6 frames") != std::string::npos) frameCount = 6;
        if (filename != "Get_Next_T_ID.sql") totalFrames += frameCount;
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);
    
    TS_OUT << "Created " << procedureScripts().size() - 1 << " transactions (" << totalFrames
           << " stored procedures) + 1 helper in " << duration.count() << " ms" << std::endl;
    
    return true;
}

} // namespace tpcesimbuild
