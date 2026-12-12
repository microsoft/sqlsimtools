#pragma once

#include "odbc_helper.h"
#include <string>
#include <thread>
#include <mutex>
#include <atomic>

namespace tpcesimbuild {

/**
 * Configuration for TPC-E database build
 */
struct BuildConfig {
    std::string connectionString;
    std::string accessToken;            // Microsoft Entra access token (optional)
    std::string databaseName = "TPCE";
    std::string generateScriptFile;     // Generate script instead of building
    std::string buildScriptsPath = "sql"; // Path to SQL stored procedure scripts (default: sql/)
    int scaleFactor = 1000;             // Customers, in complete EGen load units of 1000
    std::string egenInputPath;          // Explicit external EGen flat_in directory
    int egenScaleFactor = 500;          // Customers per tpsE (not customer count)
    int daysInitialTrades = 300;        // Eight-hour days of initial trades
    int threadCount = 1;                // Number of threads for parallel operations (1 = sequential)
    bool dropExisting = false;
    bool useExisting = false;           // Use existing empty database (Azure SQL)
    bool createIndexes = true;          // Create indexes (false with -noindex)
    bool createForeignKeys = true;      // Create foreign keys (false with -noindex)
    bool verbose = false;
    bool jsonOutput = false;            // Output build results as JSON
};

/**
 * TPC-E Schema Builder
 * Creates the complete TPC-E database schema
 */
class SchemaBuilder {
public:
    explicit SchemaBuilder(const BuildConfig& config);

    // Build process
    bool build();

    // Script generation
    bool generateDatabaseScript(const std::string& filename);

    // Individual build steps
    bool createSchema();
    bool createTables();
    bool createIndexes();
    bool createForeignKeys();
    bool createStoredProcedures();
    bool validateSchema();

    // Filegroup support
    bool detectFilegroups();
    std::string getTableFilegroup(const std::string& tableName);

    // Progress reporting
    void setProgressCallback(void (*callback)(const std::string& message));

private:
    void log(const std::string& message);
    void logInfoMessages();  // Log any SQL_SUCCESS_WITH_INFO messages from last DDL
    bool executeSQL(const std::string& sql, const std::string& description);
    void calculateDatabaseSizes(int& dataSizeMB, int& logSizeMB) const;
    void printThreadSafeMessage(const std::string& message);
    bool createIndexInThread(const std::string& indexDDL, int indexNum, int totalIndexes,
                             std::atomic<int>& successCount);
    bool createFKInThread(const std::string& fkDDL, int fkNum, int totalFKs,
                          std::atomic<int>& successCount);
    std::string generateCreateDatabaseSQL() const;
    bool executeSQLFile(const std::string& filepath, const std::string& description);
    bool checkSnapshotIsolation();

    // Filegroup tracking
    bool hasFixedFilegroup = false;
    bool hasScalingFilegroup = false;
    bool hasGrowingFilegroup = false;

    BuildConfig config_;
    ODBCHelper db_;
    void (*progressCallback_)(const std::string&) = nullptr;
    std::mutex consoleMutex_;
};

} // namespace tpcesimbuild
