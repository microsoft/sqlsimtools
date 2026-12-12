#pragma once

#ifdef _WIN32
    #include <windows.h>
#endif

#include <sql.h>
#include <sqlext.h>
#include <string>
#include <vector>
#include <memory>
#include <chrono>

namespace tpcesim {

/**
 * RAII wrapper for ODBC connections with performance metrics
 */
class ODBCConnection {
public:
    ODBCConnection();
    ~ODBCConnection();

    // Disable copy, enable move
    ODBCConnection(const ODBCConnection&) = delete;
    ODBCConnection& operator=(const ODBCConnection&) = delete;
    ODBCConnection(ODBCConnection&&) noexcept;
    ODBCConnection& operator=(ODBCConnection&&) noexcept;

    // Connection management
    bool connect(const std::string& connectionString);
    bool connectWithAccessToken(const std::string& connectionString, const std::string& accessToken, int loginTimeout = 0);
    void disconnect();
    bool isConnected() const { return connected_; }
    
    // Driver verification
    static bool checkDriverAvailable(std::string& errorMessage);

    // Query execution
    bool execute(const std::string& query);
    bool executePrepared(const std::string& query);
    
    // Fetch operations
    bool fetch();
    bool getData(SQLUSMALLINT columnNumber, SQLSMALLINT targetType, 
                 SQLPOINTER targetValue, SQLLEN bufferLength, SQLLEN* indicator);
    std::string getColumnValue(SQLUSMALLINT columnNumber);
    SQLLEN getRowCount();

    // Performance metrics
    std::chrono::microseconds getLastExecutionTime() const { return lastExecutionTime_; }
    std::chrono::microseconds getLastFetchTime() const { return lastFetchTime_; }
    
    // Error handling
    std::string getLastError() const { return lastError_; }
    void printDiagnostics();
    
    // Informational messages (PRINT statements and routine messages from SQL_SUCCESS_WITH_INFO)
    const std::vector<std::string>& getInfoMessages() const { return infoMessages_; }
    void clearInfoMessages() { infoMessages_.clear(); }
    
    // Real ODBC warnings (non-01000 states like 01004, 01001, 01003)
    const std::vector<std::string>& getWarnings() const { return warnings_; }
    int getWarningCount() const { return static_cast<int>(warnings_.size()); }
    void clearWarnings() { warnings_.clear(); }
    
    // Stored procedure support - statement handle management
    SQLHSTMT allocateStatement();
    void freeStatement(SQLHSTMT hstmt);
    
    // Stored procedure support - parameter and column binding
    bool bindInputParam(SQLHSTMT hstmt, SQLUSMALLINT paramNumber, 
                       SQLSMALLINT cType, SQLSMALLINT sqlType,
                       SQLULEN columnSize, SQLSMALLINT decimalDigits,
                       SQLPOINTER paramValue, SQLLEN bufferLength,
                       SQLLEN* indicator = nullptr);
    
    bool bindOutputColumn(SQLHSTMT hstmt, SQLUSMALLINT columnNumber,
                         SQLSMALLINT targetType, SQLPOINTER targetValue,
                         SQLLEN bufferLength, SQLLEN* indicator = nullptr);
    
    // Stored procedure support - execution and fetching
    bool executeStoredProc(SQLHSTMT hstmt, const std::string& procCall);
    bool executePreparedProc(SQLHSTMT hstmt, const std::string& procCall);  // SQLExecDirect with pre-bound params
    bool fetchResult(SQLHSTMT hstmt);
    
    // Transaction management
    bool beginTransaction(const std::string& isolation = "SNAPSHOT");
    bool commitTransaction();
    bool rollbackTransaction();

private:
    void cleanup();
    void captureError(SQLSMALLINT handleType, SQLHANDLE handle);
    void captureInfoMessages(SQLHSTMT stmt);  // Capture warnings/info messages
    bool setIsolationLevel(const std::string& isolation);
    bool endTransaction(SQLSMALLINT completion);
    
    SQLHENV henv_;          // Environment handle
    SQLHDBC hdbc_;          // Connection handle
    SQLHSTMT hstmt_;        // Statement handle
    
    bool connected_;
    std::string lastError_;
    std::vector<std::string> infoMessages_;  // PRINT statements and routine info from SQL_SUCCESS_WITH_INFO
    std::vector<std::string> warnings_;       // Real ODBC warnings (non-01000 states: 01001, 01003, 01004, etc.)
    
    std::chrono::microseconds lastExecutionTime_;
    std::chrono::microseconds lastFetchTime_;
};

} // namespace tpcesim
