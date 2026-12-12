#include "database_validator.h"
#include "timestamp_helper.h"
#include <iostream>
#include <sstream>

namespace tpcesim {

DatabaseValidator::ValidationResult DatabaseValidator::validate(ODBCConnection& conn, bool silent, int expectedScaleFactor, bool skipRcsiCheck) {
    ValidationResult result;
    
    if (!silent) {
        TS_OUT << "Checking database configuration" << std::endl;
    }
    
    // Check database options (READ_COMMITTED_SNAPSHOT, SNAPSHOT isolation)
    if (!skipRcsiCheck) {
        checkDatabaseOptions(conn, result, silent);
    } else if (!silent) {
        TS_OUT << "[SKIP] READ_COMMITTED_SNAPSHOT/SNAPSHOT check skipped (--skip-rcsi-check)" << std::endl;
    }
    
    // Check required tables exist
    checkRequiredTables(conn, result, silent);
    
    // Check required stored procedures exist
    checkRequiredProcedures(conn, result, silent);
    
    // Check TRADE_ID_SEQ sequence exists
    if (!checkTradeSequence(conn, result, silent)) {
        // Not critical - sequence can be created if missing
        result.addWarning("TRADE_ID_SEQ sequence not found - run sql/create_trade_sequence.sql");
    }
    
    // Check scale factor matches if specified
    if (expectedScaleFactor > 0) {
        checkScaleFactor(conn, result, silent, expectedScaleFactor);
    }
    
    if (!silent && result.success) {
        TS_OUT << "[OK] Database validation passed" << std::endl;
    }
    
    return result;
}

bool DatabaseValidator::checkDatabaseOptions(ODBCConnection& conn, ValidationResult& result, bool silent) {
    SQLHSTMT hstmt = conn.allocateStatement();
    if (hstmt == SQL_NULL_HSTMT) {
        result.addError("Failed to allocate statement for validation");
        return false;
    }
    
    // Check READ_COMMITTED_SNAPSHOT is enabled
    const char* rcsQuery = R"(
        SELECT is_read_committed_snapshot_on 
        FROM sys.databases 
        WHERE database_id = DB_ID()
    )";
    
    if (conn.executeStoredProc(hstmt, rcsQuery)) {
        SQLINTEGER rcsEnabled = 0;
        SQLLEN indicator;
        SQLBindCol(hstmt, 1, SQL_C_SLONG, &rcsEnabled, 0, &indicator);
        
        if (SQLFetch(hstmt) == SQL_SUCCESS) {
            if (rcsEnabled == 0) {
                result.addError("READ_COMMITTED_SNAPSHOT is not enabled on database");
                result.addError("Run: ALTER DATABASE [dbname] SET READ_COMMITTED_SNAPSHOT ON");
            } else if (!silent) {
                TS_OUT << "[OK] READ_COMMITTED_SNAPSHOT enabled" << std::endl;
            }
        }
    }
    SQLFreeStmt(hstmt, SQL_CLOSE);
    
    // Check SNAPSHOT isolation is allowed
    const char* snapshotQuery = R"(
        SELECT snapshot_isolation_state 
        FROM sys.databases 
        WHERE database_id = DB_ID()
    )";
    
    if (conn.executeStoredProc(hstmt, snapshotQuery)) {
        SQLINTEGER snapshotEnabled = 0;
        SQLLEN indicator;
        SQLBindCol(hstmt, 1, SQL_C_SLONG, &snapshotEnabled, 0, &indicator);
        
        if (SQLFetch(hstmt) == SQL_SUCCESS) {
            if (snapshotEnabled == 0) {
                result.addError("SNAPSHOT isolation is not enabled on database");
                result.addError("Run: ALTER DATABASE [dbname] SET ALLOW_SNAPSHOT_ISOLATION ON");
            } else if (!silent) {
                TS_OUT << "[OK] SNAPSHOT isolation enabled" << std::endl;
            }
        }
    }
    SQLFreeStmt(hstmt, SQL_CLOSE);
    
    conn.freeStatement(hstmt);
    return result.success;
}

bool DatabaseValidator::checkRequiredTables(ODBCConnection& conn, ValidationResult& result, bool silent) {
    SQLHSTMT hstmt = conn.allocateStatement();
    if (hstmt == SQL_NULL_HSTMT) {
        result.addError("Failed to allocate statement for table validation");
        return false;
    }
    
    // Core TPC-E tables required for transactions
    const char* requiredTables[] = {
        "SECURITY",         // Required for TradeOrder (symbol lookup)
        "TRADE",            // Required for TradeOrder
        "TRADE_TYPE",       // Required for TradeOrder
        "CUSTOMER",         // Required for TradeOrder Frame1
        "BROKER",           // Required for TradeOrder Frame1/BrokerVolume
        "CUSTOMER_ACCOUNT", // Required for CustomerPosition and TradeOrder
        "HOLDING_SUMMARY",  // Required for CustomerPosition
    };
    
    int missingCount = 0;
    for (const char* table : requiredTables) {
        std::string query = "SELECT COUNT(*) FROM INFORMATION_SCHEMA.TABLES WHERE TABLE_NAME = '";
        query += table;
        query += "'";
        
        if (conn.executeStoredProc(hstmt, query.c_str())) {
            SQLINTEGER count = 0;
            SQLLEN indicator;
            SQLBindCol(hstmt, 1, SQL_C_SLONG, &count, 0, &indicator);
            
            if (SQLFetch(hstmt) == SQL_SUCCESS) {
                if (count == 0) {
                    result.addError(std::string("Required table missing: ") + table);
                    missingCount++;
                }
            }
        }
        SQLFreeStmt(hstmt, SQL_CLOSE);
    }
    
    if (missingCount == 0 && !silent) {
        TS_OUT << "[OK] All required tables found" << std::endl;
    }
    
    conn.freeStatement(hstmt);
    return result.success;
}

bool DatabaseValidator::checkRequiredProcedures(ODBCConnection& conn, ValidationResult& result, bool silent) {
    SQLHSTMT hstmt = conn.allocateStatement();
    if (hstmt == SQL_NULL_HSTMT) {
        result.addError("Failed to allocate statement for procedure validation");
        return false;
    }
    
    // Core stored procedures used by transactions
    const char* requiredProcs[] = {
        "TradeOrderFrame1",
        "TradeOrderFrame2",
        "TradeOrderFrame3",
        "TradeOrderFrame4",
        "BrokerVolumeFrame1",
        "CustomerPositionFrame1",
    };
    
    int missingCount = 0;
    for (const char* proc : requiredProcs) {
        std::string query = "SELECT COUNT(*) FROM INFORMATION_SCHEMA.ROUTINES WHERE ROUTINE_NAME = '";
        query += proc;
        query += "' AND ROUTINE_TYPE = 'PROCEDURE'";
        
        if (conn.executeStoredProc(hstmt, query.c_str())) {
            SQLINTEGER count = 0;
            SQLLEN indicator;
            SQLBindCol(hstmt, 1, SQL_C_SLONG, &count, 0, &indicator);
            
            if (SQLFetch(hstmt) == SQL_SUCCESS) {
                if (count == 0) {
                    result.addError(std::string("Required stored procedure missing: ") + proc);
                    missingCount++;
                }
            }
        }
        SQLFreeStmt(hstmt, SQL_CLOSE);
    }
    
    if (missingCount == 0 && !silent) {
        TS_OUT << "[OK] All required stored procedures found" << std::endl;
    }
    
    conn.freeStatement(hstmt);
    return result.success;
}

bool DatabaseValidator::checkTradeSequence(ODBCConnection& conn, ValidationResult& result, bool silent) {
    SQLHSTMT hstmt = conn.allocateStatement();
    if (hstmt == SQL_NULL_HSTMT) {
        return false;
    }
    
    const char* query = R"(
        SELECT COUNT(*) 
        FROM sys.sequences 
        WHERE name = 'TRADE_ID_SEQ'
    )";
    
    bool found = false;
    if (conn.executeStoredProc(hstmt, query)) {
        SQLINTEGER count = 0;
        SQLLEN indicator;
        SQLBindCol(hstmt, 1, SQL_C_SLONG, &count, 0, &indicator);
        
        if (SQLFetch(hstmt) == SQL_SUCCESS) {
            found = (count > 0);
            if (found && !silent) {
                TS_OUT << "[OK] TRADE_ID_SEQ sequence found" << std::endl;
            }
        }
    }
    
    conn.freeStatement(hstmt);
    return found;
}

bool DatabaseValidator::checkScaleFactor(ODBCConnection& conn, ValidationResult& result, bool silent, int expectedScaleFactor) {
    SQLHSTMT hstmt = conn.allocateStatement();
    if (hstmt == SQL_NULL_HSTMT) {
        return false;
    }
    
    // TPC-E scale factor = number of customers in the CUSTOMER table
    const char* query = "SELECT COUNT(*) FROM CUSTOMER";
    
    bool matched = false;
    if (conn.executeStoredProc(hstmt, query)) {
        SQLINTEGER actualCustomers = 0;
        SQLLEN indicator;
        SQLBindCol(hstmt, 1, SQL_C_SLONG, &actualCustomers, 0, &indicator);
        
        if (SQLFetch(hstmt) == SQL_SUCCESS) {
            if (actualCustomers != expectedScaleFactor) {
                std::ostringstream msg;
                msg << "Scale factor mismatch: database has " << actualCustomers 
                    << " customers but -s " << expectedScaleFactor << " was specified. "
                    << "Use -s " << actualCustomers << " to match the database.";
                result.addWarning(msg.str());
            } else {
                matched = true;
                if (!silent) {
                    TS_OUT << "[OK] Scale factor matches database (" << actualCustomers << " customers)" << std::endl;
                }
            }
        }
    }
    
    conn.freeStatement(hstmt);
    return matched;
}

} // namespace tpcesim
