#pragma once

#include "odbc_connection.h"
#include <string>
#include <vector>

namespace tpcesim {

/**
 * Validates database schema and configuration for TPC-E workload
 */
class DatabaseValidator {
public:
    struct ValidationResult {
        bool success = true;
        std::vector<std::string> errors;
        std::vector<std::string> warnings;
        
        void addError(const std::string& error) {
            errors.push_back(error);
            success = false;
        }
        
        void addWarning(const std::string& warning) {
            warnings.push_back(warning);
        }
    };
    
    /**
     * Validate database is properly configured for TPC-E workload
     * @param conn Active database connection
     * @param silent If true, suppress console output
     * @param expectedScaleFactor Expected scale factor (customer count) for validation
     * @return Validation result with any errors/warnings
     */
    static ValidationResult validate(ODBCConnection& conn, bool silent = false, int expectedScaleFactor = 0, bool skipRcsiCheck = false);
    
private:
    static bool checkDatabaseOptions(ODBCConnection& conn, ValidationResult& result, bool silent);
    static bool checkRequiredTables(ODBCConnection& conn, ValidationResult& result, bool silent);
    static bool checkRequiredProcedures(ODBCConnection& conn, ValidationResult& result, bool silent);
    static bool checkTradeSequence(ODBCConnection& conn, ValidationResult& result, bool silent);
    static bool checkScaleFactor(ODBCConnection& conn, ValidationResult& result, bool silent, int expectedScaleFactor);
};

} // namespace tpcesim
