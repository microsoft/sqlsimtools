#include "odbc_helper.h"
#include "timestamp_helper.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <locale>
#include <codecvt>

// Unicode conversion helpers for Wide ODBC APIs
static std::string wcharToUtf8(const SQLWCHAR* wstr) {
    if (!wstr) return "";
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
    return converter.to_bytes(reinterpret_cast<const wchar_t*>(wstr));
}

static std::wstring utf8ToWchar(const std::string& str) {
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
    return converter.from_bytes(str);
}

// BCP API is available through SQL Server ODBC driver extensions
#ifdef _WIN32
    #include <msodbcsql.h>
#endif

// SECURITY FIX: Secure memory zeroing utility
// Prevents compiler optimization from removing memory clearing operations
void secureZeroMemory(void* ptr, size_t size) {
#ifdef _WIN32
    SecureZeroMemory(ptr, size);
#else
    // POSIX alternative - use volatile to prevent optimization
    volatile unsigned char* p = static_cast<volatile unsigned char*>(ptr);
    while (size--) {
        *p++ = 0;
    }
#endif
}

// SECURITY: Sanitize error messages to prevent control character injection
// Removes terminal control sequences and limits message length
std::string sanitizeErrorMessage(const std::string& message) {
    std::string sanitized;
    sanitized.reserve(message.length());
    
    for (unsigned char c : message) {
        // Allow printable ASCII and common whitespace
        if (c >= 32 && c < 127) {
            sanitized += c;
        } else if (c == '\n' || c == '\r' || c == '\t') {
            sanitized += ' '; // Replace with space
        }
        // Skip other control characters (including escape sequences)
    }
    
    // Limit length to prevent excessively long error messages
    const size_t MAX_ERROR_LENGTH = 1000;
    if (sanitized.length() > MAX_ERROR_LENGTH) {
        sanitized = sanitized.substr(0, MAX_ERROR_LENGTH - 3) + "...";
    }
    
    return sanitized;
}

namespace tpcesimbuild {

ODBCHelper::ODBCHelper()
    : henv_(SQL_NULL_HENV), hdbc_(SQL_NULL_HDBC), hstmt_(SQL_NULL_HSTMT), connected_(false), bcpActive_(false) {
}

ODBCHelper::~ODBCHelper() {
    cleanup();
}

bool ODBCHelper::connect(const std::string& connectionString) {
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &henv_);
    if (!SQL_SUCCEEDED(ret)) {
        lastError_ = "Failed to allocate environment handle";
        return false;
    }

    ret = SQLSetEnvAttr(henv_, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_ENV, henv_);
        cleanup();
        return false;
    }

    ret = SQLAllocHandle(SQL_HANDLE_DBC, henv_, &hdbc_);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_ENV, henv_);
        cleanup();
        return false;
    }

    // Enable BCP mode before connecting
    ret = SQLSetConnectAttr(hdbc_, SQL_COPT_SS_BCP, (SQLPOINTER)SQL_BCP_ON, SQL_IS_UINTEGER);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        cleanup();
        return false;
    }

    ret = SQLDriverConnect(hdbc_, NULL, (SQLCHAR*)connectionString.c_str(), SQL_NTS,
                          NULL, 0, NULL, SQL_DRIVER_NOPROMPT);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        
        // Check if error is due to missing driver
        if (lastError_.find("Data source name not found") != std::string::npos ||
            lastError_.find("IM002") != std::string::npos) {
            lastError_ += "\n\nMicrosoft ODBC Driver for SQL Server is not installed.\n"
                         "Please install ODBC Driver 17 or 18:\n"
                         "  Windows: https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server\n"
                         "  Linux: Install msodbcsql17 or msodbcsql18 package";
        }
        
        cleanup();
        return false;
    }

    ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt_);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        cleanup();
        return false;
    }

    connected_ = true;
    return true;
}

bool ODBCHelper::connect(const std::string& connectionString, const std::string& accessToken) {
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &henv_);
    if (!SQL_SUCCEEDED(ret)) {
        lastError_ = "Failed to allocate environment handle";
        return false;
    }

    ret = SQLSetEnvAttr(henv_, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_ENV, henv_);
        cleanup();
        return false;
    }

    ret = SQLAllocHandle(SQL_HANDLE_DBC, henv_, &hdbc_);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_ENV, henv_);
        cleanup();
        return false;
    }

    // Enable BCP mode before connecting
    ret = SQLSetConnectAttr(hdbc_, SQL_COPT_SS_BCP, (SQLPOINTER)SQL_BCP_ON, SQL_IS_UINTEGER);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        cleanup();
        return false;
    }

    // Set access token using SQL_COPT_SS_ACCESS_TOKEN
    // Token format: DWORD dataSize + expanded token bytes (each byte padded with zero)
    size_t tokenLen = accessToken.length();
    DWORD dataSize = 2 * static_cast<DWORD>(tokenLen);  // Each byte becomes 2 bytes with zero padding
    std::vector<unsigned char> tokenData(sizeof(DWORD) + dataSize);
    
    // Set the data size
    *reinterpret_cast<DWORD*>(tokenData.data()) = dataSize;
    
    // Expand access token: each byte followed by a zero padding byte
    unsigned char* tokenBytes = tokenData.data() + sizeof(DWORD);
    for (size_t i = 0, j = 0; i < dataSize; i += 2, j++) {
        tokenBytes[i] = static_cast<unsigned char>(accessToken[j]);
        tokenBytes[i + 1] = 0;
    }

    ret = SQLSetConnectAttr(hdbc_, SQL_COPT_SS_ACCESS_TOKEN, 
                           tokenData.data(), 
                           SQL_IS_POINTER);
    if (!SQL_SUCCEEDED(ret)) {
        // SECURITY: Zero token memory before returning on error
        secureZeroMemory(tokenData.data(), tokenData.size());
        captureError(SQL_HANDLE_DBC, hdbc_);
        cleanup();
        return false;
    }

    ret = SQLDriverConnect(hdbc_, NULL, (SQLCHAR*)connectionString.c_str(), SQL_NTS,
                          NULL, 0, NULL, SQL_DRIVER_NOPROMPT);
    
    // SECURITY FIX: Zero token memory after connection attempt completes
    // The ODBC driver holds a pointer to the token, so we must wait until
    // SQLDriverConnect() finishes before wiping the memory
    secureZeroMemory(tokenData.data(), tokenData.size());
    
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        
        // Check if error is due to missing driver
        if (lastError_.find("Data source name not found") != std::string::npos ||
            lastError_.find("IM002") != std::string::npos) {
            lastError_ += "\n\nMicrosoft ODBC Driver for SQL Server is not installed.\n"
                         "Please install ODBC Driver 17 or 18:\n"
                         "  Windows: https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server\n"
                         "  Linux: Install msodbcsql17 or msodbcsql18 package";
        }
        
        cleanup();
        return false;
    }

    ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt_);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        cleanup();
        return false;
    }

    connected_ = true;
    return true;
}

void ODBCHelper::disconnect() {
    cleanup();
}

bool ODBCHelper::executeDDL(const std::string& sql) {
    if (!connected_) {
        lastError_ = "Not connected";
        return false;
    }

    infoMessages_.clear();
    SQLRETURN ret = SQLExecDirectW(hstmt_, (SQLWCHAR*)utf8ToWchar(sql).c_str(), SQL_NTS);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt_);
        return false;
    }

    // Capture informational messages (warnings) when SQL_SUCCESS_WITH_INFO
    if (ret == SQL_SUCCESS_WITH_INFO || ret == SQL_SUCCESS) {
        captureInfoMessages(hstmt_);
    }

    // Free statement for reuse
    SQLFreeStmt(hstmt_, SQL_CLOSE);
    return true;
}

bool ODBCHelper::executeBatch(const std::vector<std::string>& sqlStatements) {
    if (sqlStatements.empty()) {
        return true;
    }
    
    // For bulk inserts, use multi-row VALUES syntax for better performance
    std::string firstStmt = sqlStatements[0];
    size_t valuesPos = firstStmt.find(" VALUES ");
    
    if (valuesPos != std::string::npos && sqlStatements.size() > 1) {
        // Multi-row INSERT: INSERT INTO TABLE (...) VALUES (...), (...), (...)
        std::string insertPart = firstStmt.substr(0, valuesPos + 8); // Include " VALUES "
        std::ostringstream combinedSql;
        combinedSql << insertPart;
        
        bool first = true;
        for (const auto& stmt : sqlStatements) {
            size_t pos = stmt.find(" VALUES ");
            if (pos != std::string::npos) {
                std::string valuesPart = stmt.substr(pos + 8); // Skip " VALUES "
                if (!first) combinedSql << ",";
                first = false;
                combinedSql << valuesPart;
            }
        }
        
        return executeDDL(combinedSql.str());
    } else {
        // Fall back to individual statements for non-INSERT or single statement
        for (const auto& sql : sqlStatements) {
            if (!executeDDL(sql)) {
                return false;
            }
        }
        return true;
    }
}

bool ODBCHelper::executeFile(const std::string& filePath) {
    std::ifstream file(filePath);
    if (!file.is_open()) {
        lastError_ = "Could not open file: " + filePath;
        return false;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string sql = buffer.str();
    
    return executeDDL(sql);
}

bool ODBCHelper::executeQuery(const std::string& sql, std::vector<std::string>& results) {
    results.clear();
    infoMessages_.clear();
    
    // Create a temporary statement handle
    SQLHSTMT hstmt;
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }
    
    // Execute the query
    ret = SQLExecDirectW(hstmt, (SQLWCHAR*)utf8ToWchar(sql).c_str(), SQL_NTS);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt);
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
        return false;
    }
    
    // Capture informational messages (warnings) when SQL_SUCCESS_WITH_INFO
    if (ret == SQL_SUCCESS_WITH_INFO || ret == SQL_SUCCESS) {
        captureInfoMessages(hstmt);
    }
    
    // Fetch all rows
    SQLWCHAR buffer[256];
    SQLLEN indicator;
    
    while ((ret = SQLFetch(hstmt)) == SQL_SUCCESS || ret == SQL_SUCCESS_WITH_INFO) {
        const SQLRETURN dataRet = SQLGetData(hstmt, 1, SQL_C_WCHAR, buffer, sizeof(buffer), &indicator);
        if (!SQL_SUCCEEDED(dataRet) || dataRet == SQL_SUCCESS_WITH_INFO) {
            captureError(SQL_HANDLE_STMT, hstmt);
            SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
            return false;
        }
        if (indicator != SQL_NULL_DATA) {
            results.push_back(wcharToUtf8(buffer));
        }
    }
    if (ret != SQL_NO_DATA) {
        captureError(SQL_HANDLE_STMT, hstmt);
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
        return false;
    }

    SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
    return true;
}

bool ODBCHelper::databaseExists(const std::string& dbName, bool& exists) {
    exists = false;
    // Use parameterized query to prevent SQL injection
    const wchar_t* sql = L"SELECT database_id FROM sys.databases WHERE name = ?";
    
    SQLRETURN ret = SQLPrepareW(hstmt_, (SQLWCHAR*)sql, SQL_NTS);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt_);
        SQLFreeStmt(hstmt_, SQL_CLOSE);
        return false;
    }
    
    // Bind the database name parameter
    SQLLEN nameLen = dbName.length();
    ret = SQLBindParameter(hstmt_, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 
                          dbName.length(), 0, (SQLPOINTER)dbName.c_str(), 0, &nameLen);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt_);
        SQLFreeStmt(hstmt_, SQL_CLOSE);
        return false;
    }
    
    // Execute the prepared statement
    ret = SQLExecute(hstmt_);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt_);
        SQLFreeStmt(hstmt_, SQL_CLOSE);
        return false;
    }

    ret = SQLFetch(hstmt_);
    const bool success = SQL_SUCCEEDED(ret) || ret == SQL_NO_DATA;
    exists = SQL_SUCCEEDED(ret);
    if (!success) {
        captureError(SQL_HANDLE_STMT, hstmt_);
    }
    SQLFreeStmt(hstmt_, SQL_CLOSE);
    SQLFreeStmt(hstmt_, SQL_RESET_PARAMS);
    return success;
}

bool ODBCHelper::createDatabase(const std::string& dbName) {
    std::string sql = "CREATE DATABASE [" + dbName + "]";
    return executeDDL(sql);
}

bool ODBCHelper::createDatabase(const std::string& dbName, int dataSizeMB, int logSizeMB) {
    // Validate size parameters to prevent integer-based injection or resource issues
    if (dataSizeMB < 1 || dataSizeMB > 100000 || logSizeMB < 1 || logSizeMB > 100000) {
        lastError_ = "Invalid size parameters. Must be between 1 and 100000 MB.";
        return false;
    }
    
    // Query for default data paths
    std::string dataPath, logPath;
    SQLHSTMT tempStmt = SQL_NULL_HSTMT;
    
    if (SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &tempStmt) == SQL_SUCCESS) {
        std::string query = "SELECT SERVERPROPERTY('InstanceDefaultDataPath'), SERVERPROPERTY('InstanceDefaultLogPath')";
        if (SQLExecDirectW(tempStmt, (SQLWCHAR*)utf8ToWchar(query).c_str(), SQL_NTS) == SQL_SUCCESS) {
            SQLWCHAR dataPathBuf[512] = {0};
            SQLWCHAR logPathBuf[512] = {0};
            SQLLEN indicator;
            
            SQLFetch(tempStmt);
            SQLGetData(tempStmt, 1, SQL_C_WCHAR, dataPathBuf, sizeof(dataPathBuf), &indicator);
            SQLGetData(tempStmt, 2, SQL_C_WCHAR, logPathBuf, sizeof(logPathBuf), &indicator);
            
            dataPath = wcharToUtf8(dataPathBuf);
            logPath = wcharToUtf8(logPathBuf);
        }
        SQLFreeHandle(SQL_HANDLE_STMT, tempStmt);
    }
    
    // Escape single quotes in paths (though these come from SQL Server, defense in depth)
    auto escapeSingleQuotes = [](const std::string& str) -> std::string {
        std::string result;
        for (char c : str) {
            if (c == '\'') result += "''";
            else result += c;
        }
        return result;
    };
    
    dataPath = escapeSingleQuotes(dataPath);
    logPath = escapeSingleQuotes(logPath);
    
    std::ostringstream sql;
    sql << "CREATE DATABASE [" << dbName << "] ON PRIMARY ";
    sql << "(NAME = " << dbName << "_Data, ";
    sql << "FILENAME = N'" << dataPath << dbName << "_Data.mdf', ";
    sql << "SIZE = " << dataSizeMB << "MB, ";
    sql << "FILEGROWTH = " << (dataSizeMB / 2) << "MB) ";
    sql << "LOG ON ";
    sql << "(NAME = " << dbName << "_Log, ";
    sql << "FILENAME = N'" << logPath << dbName << "_Log.ldf', ";
    sql << "SIZE = " << logSizeMB << "MB, ";
    sql << "FILEGROWTH = " << (logSizeMB / 2) << "MB)";
    
    TS_OUT << "Executing SQL:" << std::endl;
    TS_OUT << sql.str() << std::endl;
    
    return executeDDL(sql.str());
}

bool ODBCHelper::useDatabase(const std::string& dbName) {
    std::string sql = "USE [" + dbName + "]";
    return executeDDL(sql);
}

bool ODBCHelper::dropDatabase(const std::string& dbName) {
    std::string sql = "DROP DATABASE [" + dbName + "]";
    return executeDDL(sql);
}

bool ODBCHelper::tableExists(const std::string& tableName) {
    SQLHSTMT hstmt;
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt);
    if (!SQL_SUCCEEDED(ret)) {
        return false;
    }

    // Use SQLTablesW to check if table exists
    std::wstring wTableName = utf8ToWchar(tableName);
    ret = SQLTablesW(hstmt, NULL, 0, NULL, 0, 
                    (SQLWCHAR*)wTableName.c_str(), SQL_NTS, 
                    (SQLWCHAR*)L"TABLE", SQL_NTS);
    
    bool exists = false;
    if (SQL_SUCCEEDED(ret)) {
        ret = SQLFetch(hstmt);
        exists = SQL_SUCCEEDED(ret);
    }
    
    SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
    return exists;
}

bool ODBCHelper::beginTransaction() {
    SQLRETURN ret = SQLSetConnectAttr(hdbc_, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }
    return true;
}

bool ODBCHelper::commitTransaction() {
    SQLRETURN ret = SQLEndTran(SQL_HANDLE_DBC, hdbc_, SQL_COMMIT);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }
    SQLSetConnectAttr(hdbc_, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0);
    return true;
}

bool ODBCHelper::rollbackTransaction() {
    SQLRETURN ret = SQLEndTran(SQL_HANDLE_DBC, hdbc_, SQL_ROLLBACK);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }
    SQLSetConnectAttr(hdbc_, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0);
    return true;
}

bool ODBCHelper::setRecoveryModel(const std::string& dbName, const std::string& model) {
    // Validate recovery model - must be one of the allowed values
    if (model != "SIMPLE" && model != "FULL" && model != "BULK_LOGGED") {
        lastError_ = "Invalid recovery model. Must be SIMPLE, FULL, or BULK_LOGGED.";
        return false;
    }
    
    // Valid models: SIMPLE, FULL, BULK_LOGGED
    // For ALTER DATABASE DDL, we cannot use parameters, but validation makes it safe
    std::string sql = "ALTER DATABASE [" + dbName + "] SET RECOVERY " + model;
    return executeDDL(sql);
}

void ODBCHelper::printDiagnostics() {
    if (!connected_) {
        TS_ERR << "Not connected" << std::endl;
        return;
    }

    SQLWCHAR sqlState[6];
    SQLWCHAR message[SQL_MAX_MESSAGE_LENGTH];
    SQLINTEGER nativeError;
    SQLSMALLINT textLength;
    SQLSMALLINT i = 1;

    TS_OUT << "=== ODBC Diagnostics ===" << std::endl;
    
    while (SQLGetDiagRecW(SQL_HANDLE_STMT, hstmt_, i, sqlState, &nativeError,
                        message, SQL_MAX_MESSAGE_LENGTH, &textLength) == SQL_SUCCESS) {
        TS_OUT << "Record " << i << ":" << std::endl;
        TS_OUT << "  SQLState: " << wcharToUtf8(sqlState) << std::endl;
        TS_OUT << "  Native Error: " << nativeError << std::endl;
        TS_OUT << "  Message: " << wcharToUtf8(message) << std::endl;
        i++;
    }
}

bool ODBCHelper::isAzureSqlDatabase() {
    if (!connected_) {
        return false;
    }
    
    // Query SERVERPROPERTY to check engine edition
    // Azure SQL Database returns edition 5 (SQL Database)
    // Azure SQL Managed Instance returns edition 8
    std::string sql = "SELECT CAST(SERVERPROPERTY('EngineEdition') AS INT)";
    
    SQLHSTMT hstmt;
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt);
    if (!SQL_SUCCEEDED(ret)) {
        return false;
    }
    
    ret = SQLExecDirectW(hstmt, (SQLWCHAR*)utf8ToWchar(sql).c_str(), SQL_NTS);
    if (!SQL_SUCCEEDED(ret)) {
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
        return false;
    }
    
    int engineEdition = 0;
    SQLLEN indicator;
    ret = SQLFetch(hstmt);
    if (SQL_SUCCEEDED(ret)) {
        SQLGetData(hstmt, 1, SQL_C_SLONG, &engineEdition, sizeof(engineEdition), &indicator);
    }
    
    SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
    
    // Engine Edition values:
    // 1 = Personal or Desktop Engine
    // 2 = Standard
    // 3 = Enterprise
    // 4 = Express
    // 5 = Azure SQL Database
    // 6 = Azure Synapse Analytics (SQL Data Warehouse)
    // 8 = Azure SQL Managed Instance
    // 9 = Azure SQL Edge
    return (engineEdition == 5 || engineEdition == 8 || engineEdition == 9);
}

std::string ODBCHelper::getEngineEdition() {
    if (!connected_) {
        return "Unknown";
    }
    
    std::string sql = "SELECT CAST(SERVERPROPERTY('EngineEdition') AS INT), "
                      "CAST(SERVERPROPERTY('Edition') AS NVARCHAR(128))";
    
    SQLHSTMT hstmt;
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt);
    if (!SQL_SUCCEEDED(ret)) {
        return "Unknown";
    }
    
    ret = SQLExecDirectW(hstmt, (SQLWCHAR*)utf8ToWchar(sql).c_str(), SQL_NTS);
    if (!SQL_SUCCEEDED(ret)) {
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
        return "Unknown";
    }
    
    int engineEdition = 0;
    SQLWCHAR editionName[256] = {0};
    SQLLEN indicator;
    
    ret = SQLFetch(hstmt);
    if (SQL_SUCCEEDED(ret)) {
        SQLGetData(hstmt, 1, SQL_C_SLONG, &engineEdition, sizeof(engineEdition), &indicator);
        SQLGetData(hstmt, 2, SQL_C_WCHAR, editionName, sizeof(editionName), &indicator);
    }
    
    SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
    
    return wcharToUtf8(editionName) + " (Edition " + std::to_string(engineEdition) + ")";
}

std::string ODBCHelper::getVersion() {
    if (!connected_) {
        return "Unknown";
    }
    
    std::string sql = "SELECT @@VERSION";
    
    SQLHSTMT hstmt;
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt);
    if (!SQL_SUCCEEDED(ret)) {
        return "Unknown";
    }
    
    ret = SQLExecDirectW(hstmt, (SQLWCHAR*)utf8ToWchar(sql).c_str(), SQL_NTS);
    if (!SQL_SUCCEEDED(ret)) {
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
        return "Unknown";
    }
    
    SQLWCHAR version[1024] = {0};
    SQLLEN indicator;
    
    ret = SQLFetch(hstmt);
    if (SQL_SUCCEEDED(ret)) {
        SQLGetData(hstmt, 1, SQL_C_WCHAR, version, sizeof(version), &indicator);
    }
    
    SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
    
    return wcharToUtf8(version);
}

void ODBCHelper::cleanup() {
    if (hstmt_ != SQL_NULL_HSTMT) {
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt_);
        hstmt_ = SQL_NULL_HSTMT;
    }
    
    if (hdbc_ != SQL_NULL_HDBC) {
        if (connected_) {
            SQLDisconnect(hdbc_);
        }
        SQLFreeHandle(SQL_HANDLE_DBC, hdbc_);
        hdbc_ = SQL_NULL_HDBC;
    }
    
    if (henv_ != SQL_NULL_HENV) {
        SQLFreeHandle(SQL_HANDLE_ENV, henv_);
        henv_ = SQL_NULL_HENV;
    }
    
    connected_ = false;
}

void ODBCHelper::captureError(SQLSMALLINT handleType, SQLHANDLE handle) {
    SQLWCHAR sqlState[6];
    SQLWCHAR message[SQL_MAX_MESSAGE_LENGTH];
    SQLINTEGER nativeError;
    SQLSMALLINT textLength;
    SQLSMALLINT recNumber = 1;
    std::string combinedError;

    // Loop through all diagnostic records to capture complete error chain
    while (true) {
        SQLRETURN diagRet = SQLGetDiagRecW(handleType, handle, recNumber, sqlState, &nativeError,
                                          message, SQL_MAX_MESSAGE_LENGTH, &textLength);
        
        if (diagRet == SQL_NO_DATA) {
            break;  // No more diagnostic records
        }
        
        if (diagRet == SQL_SUCCESS || diagRet == SQL_SUCCESS_WITH_INFO) {
            // SECURITY: Sanitize error messages to prevent control character injection
            std::string rawError = wcharToUtf8(sqlState) + ": " + wcharToUtf8(message);
            if (!combinedError.empty()) {
                combinedError += "\n";  // Each error on its own line for readability
            }
            combinedError += sanitizeErrorMessage(rawError);
        } else if (diagRet == SQL_ERROR) {
            if (combinedError.empty()) {
                combinedError = "Error retrieving diagnostic information (SQL_ERROR)";
            }
            break;
        } else if (diagRet == SQL_INVALID_HANDLE) {
            if (combinedError.empty()) {
                combinedError = "Invalid handle passed to SQLGetDiagRec";
            }
            break;
        } else {
            if (combinedError.empty()) {
                combinedError = "Unknown ODBC error (SQLGetDiagRec returned " + std::to_string(diagRet) + ")";
            }
            break;
        }
        
        recNumber++;
    }
    
    if (combinedError.empty()) {
        lastError_ = "No diagnostic information available";
    } else {
        lastError_ = combinedError;
    }
}

void ODBCHelper::captureInfoMessages(SQLHSTMT stmt) {
    // Capture all informational messages (PRINT statements, warnings)
    // These have SQLSTATE 01000 (general warning) or other 01xxx states
    SQLWCHAR sqlState[6];
    SQLWCHAR message[SQL_MAX_MESSAGE_LENGTH];
    SQLINTEGER nativeError;
    SQLSMALLINT textLength;
    SQLSMALLINT recNumber = 1;
    
    while (true) {
        SQLRETURN diagRet = SQLGetDiagRecW(SQL_HANDLE_STMT, stmt, recNumber, sqlState, &nativeError,
                                          message, SQL_MAX_MESSAGE_LENGTH, &textLength);
        
        if (diagRet == SQL_NO_DATA) {
            break;  // No more diagnostic records
        }
        
        if (diagRet == SQL_SUCCESS || diagRet == SQL_SUCCESS_WITH_INFO) {
            std::string state = wcharToUtf8(sqlState);
            // SQLSTATE 01000 is used for PRINT statements and general warnings
            // We capture all informational messages (01xxx states)
            if (state.substr(0, 2) == "01") {
                std::string msg = wcharToUtf8(message);
                
                // Strip ODBC driver prefix: "[Microsoft][ODBC Driver XX for SQL Server][SQL Server]"
                // Look for the last "]" and take everything after it
                size_t lastBracket = msg.rfind(']');
                if (lastBracket != std::string::npos && lastBracket + 1 < msg.length()) {
                    msg = msg.substr(lastBracket + 1);
                }
                
                // Sanitize the message for security
                infoMessages_.push_back(sanitizeErrorMessage(msg));
            }
        } else {
            break;  // Error retrieving diagnostics, stop
        }
        
        recNumber++;
    }
}

bool ODBCHelper::checkDriverAvailable(std::string& errorMessage) {
    SQLHENV henv = SQL_NULL_HENV;
    SQLRETURN ret;
    
    // Allocate environment handle
    ret = SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &henv);
    if (!SQL_SUCCEEDED(ret)) {
        errorMessage = "Failed to initialize ODBC environment";
        return false;
    }
    
    ret = SQLSetEnvAttr(henv, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
    if (!SQL_SUCCEEDED(ret)) {
        SQLFreeHandle(SQL_HANDLE_ENV, henv);
        errorMessage = "Failed to set ODBC version";
        return false;
    }
    
    // Check for SQL Server drivers
    SQLWCHAR driverDesc[256];
    SQLWCHAR driverAttrs[256];
    SQLSMALLINT descLen, attrsLen;
    bool foundSqlServerDriver = false;
    
    ret = SQLDriversW(henv, SQL_FETCH_FIRST, driverDesc, 256, &descLen,
                     driverAttrs, 256, &attrsLen);
    
    while (SQL_SUCCEEDED(ret)) {
        std::string driver = wcharToUtf8(driverDesc);
        if (driver.find("SQL Server") != std::string::npos) {
            foundSqlServerDriver = true;
            break;
        }
        ret = SQLDriversW(henv, SQL_FETCH_NEXT, driverDesc, 256, &descLen,
                        driverAttrs, 256, &attrsLen);
    }
    
    SQLFreeHandle(SQL_HANDLE_ENV, henv);
    
    if (!foundSqlServerDriver) {
        errorMessage = "ERROR: Microsoft ODBC Driver for SQL Server is not installed.\n\n"
                      "Please install ODBC Driver 17 or 18 for SQL Server:\n\n"
                      "Windows:\n"
                      "  Download from: https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server\n"
                      "  Or use: winget install Microsoft.ODBCDriver.18\n\n"
                      "Linux (Ubuntu/Debian):\n"
                      "  sudo apt-get install msodbcsql18\n\n"
                      "Linux (RHEL/CentOS):\n"
                      "  sudo yum install msodbcsql18\n";
        return false;
    }
    
    return true;
}

long long ODBCHelper::getDatabaseSize(const std::string& dbName) {
    // For Azure SQL Database, use sys.database_files (current database context)
    // For SQL Server, use master.sys.master_files
    std::string sql;
    bool needsParam = false;
    
    if (isAzureSqlDatabase()) {
        // Azure SQL: Query current database's files for USED space (not max_size)
        // Use sys.dm_db_partition_stats for actual data size
        sql = "SELECT CAST(SUM(reserved_page_count) * 8.0 / 1024 AS BIGINT) AS SizeMB "
              "FROM sys.dm_db_partition_stats";
    } else {
        // Validate database name for SQL Server
        for (char c : dbName) {
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') {
                return 0;
            }
        }
        
        // SQL Server: Query master.sys.master_files with parameterized query
        sql = "SELECT SUM(CAST(size AS BIGINT)) * 8 / 1024 AS SizeMB FROM master.sys.master_files WHERE database_id = DB_ID(?)";
        needsParam = true;
    }
    
    SQLHSTMT hstmt;
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt);
    if (!SQL_SUCCEEDED(ret)) {
        return 0;
    }
    
    if (needsParam) {
        // Prepare and bind parameter for SQL Server
        ret = SQLPrepareW(hstmt, (SQLWCHAR*)utf8ToWchar(sql).c_str(), SQL_NTS);
        if (!SQL_SUCCEEDED(ret)) {
            SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
            return 0;
        }
        
        SQLLEN nameLen = dbName.length();
        ret = SQLBindParameter(hstmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR,
                              dbName.length(), 0, (SQLPOINTER)dbName.c_str(), 0, &nameLen);
        if (!SQL_SUCCEEDED(ret)) {
            SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
            return 0;
        }
        
        ret = SQLExecute(hstmt);
    } else {
        // Execute directly for Azure SQL (no parameters)
        ret = SQLExecDirectW(hstmt, (SQLWCHAR*)utf8ToWchar(sql).c_str(), SQL_NTS);
    }
    
    if (!SQL_SUCCEEDED(ret)) {
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
        return 0;
    }
    
    // Fetch the result
    SQLBIGINT sizeMB = 0;
    ret = SQLFetch(hstmt);
    if (SQL_SUCCEEDED(ret)) {
        SQLLEN indicator;
        ret = SQLGetData(hstmt, 1, SQL_C_SBIGINT, &sizeMB, sizeof(sizeMB), &indicator);
        if (!SQL_SUCCEEDED(ret) || indicator == SQL_NULL_DATA) {
            sizeMB = 0;
        }
    }
    
    SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
    
    return static_cast<long long>(sizeMB);
}

long long ODBCHelper::getDatabaseConsumedSize(const std::string& dbName) {
    (void)dbName;  // Unused - query uses current database context
    // Returns actual consumed space (data + indexes) for both SQL Server and Azure SQL
    // Uses sys.dm_db_partition_stats which shows reserved pages
    std::string sql = "SELECT CAST(SUM(reserved_page_count) * 8.0 / 1024 AS BIGINT) AS ConsumedMB "
                      "FROM sys.dm_db_partition_stats";
    
    SQLHSTMT hstmt;
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt);
    if (!SQL_SUCCEEDED(ret)) {
        return 0;
    }
    
    // Execute the query
    ret = SQLExecDirectW(hstmt, (SQLWCHAR*)utf8ToWchar(sql).c_str(), SQL_NTS);
    if (!SQL_SUCCEEDED(ret)) {
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
        return 0;
    }
    
    // Fetch the result
    SQLBIGINT sizeMB = 0;
    ret = SQLFetch(hstmt);
    if (SQL_SUCCEEDED(ret)) {
        SQLLEN indicator;
        ret = SQLGetData(hstmt, 1, SQL_C_SBIGINT, &sizeMB, sizeof(sizeMB), &indicator);
        if (!SQL_SUCCEEDED(ret) || indicator == SQL_NULL_DATA) {
            sizeMB = 0;
        }
    }
    
    SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
    
    return static_cast<long long>(sizeMB);
}

bool ODBCHelper::bcpInit(const std::string& tableName, bool enableTablock) {
    if (bcpActive_) {
        lastError_ = "BCP session already active. Call bcpDone() first.";
        return false;
    }
    
    if (!connected_) {
        lastError_ = "Not connected to database";
        return false;
    }

    // Initialize BCP for bulk copy IN (to SQL Server)
    RETCODE ret = bcp_init(hdbc_, (LPCSTR)tableName.c_str(), NULL, NULL, DB_IN);
    if (ret != SUCCEED) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }

    // Enable TABLOCK for minimal logging
    if (enableTablock) {
        ret = bcp_control(hdbc_, BCPHINTS, (void*)"TABLOCK");
        if (ret != SUCCEED) {
            captureError(SQL_HANDLE_DBC, hdbc_);
            return false;
        }
    }

    bcpActive_ = true;
    return true;
}

bool ODBCHelper::bcpBind(int columnNum, void* data, int prefixLen, int dataLen, int sqlType,
                          const unsigned char* terminator, int termLen) {
    if (!bcpActive_) {
        lastError_ = "No active BCP session. Call bcpInit() first.";
        return false;
    }

    // prefixLen: prefix length (0 for no prefix)
    // dataLen: 
    //   - For fixed-length data: actual size (e.g., sizeof(int))
    //   - For null-terminated strings: 0 with terminator specified
    // terminator: terminator bytes for variable-length data (e.g., "\0" for null-terminated strings)
    // termLen: length of terminator (e.g., 1 for "\0")
    RETCODE ret = bcp_bind(hdbc_, (LPCBYTE)data, prefixLen, dataLen, 
                           (LPCBYTE)terminator, termLen, sqlType, columnNum);
    if (ret != SUCCEED) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }

    return true;
}

bool ODBCHelper::bcpSendRow() {
    if (!bcpActive_) {
        lastError_ = "No active BCP session. Call bcpInit() first.";
        return false;
    }

    RETCODE ret = bcp_sendrow(hdbc_);
    if (ret != SUCCEED) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }

    return true;
}

bool ODBCHelper::bcpBatch(int* rowsCopied) {
    if (!bcpActive_) {
        lastError_ = "No active BCP session. Call bcpInit() first.";
        return false;
    }

    DBINT rows = bcp_batch(hdbc_);
    if (rows == -1) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }

    if (rowsCopied) *rowsCopied = rows;
    return true;
}

bool ODBCHelper::bcpDone(int* rowsCopied) {
    if (!bcpActive_) {
        lastError_ = "No active BCP session";
        return false;
    }
    
    DBINT rows = bcp_done(hdbc_);
    if (rows == -1) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        bcpActive_ = false;
        return false;
    }
    
    if (rowsCopied) {
        *rowsCopied = rows;
    }
    
    bcpActive_ = false;
    return true;
}} // namespace tpcesimbuild
