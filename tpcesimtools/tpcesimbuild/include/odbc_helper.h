#pragma once

#ifdef _WIN32
    #include <windows.h>
#endif

#include <sql.h>
#include <sqlext.h>
#include <string>
#include <vector>

namespace tpcesimbuild {

/**
 * Simple ODBC helper for schema creation and data loading
 */
class ODBCHelper {
public:
    ODBCHelper();
    ~ODBCHelper();

    // Connection management
    bool connect(const std::string& connectionString);
    bool connect(const std::string& connectionString, const std::string& accessToken);
    void disconnect();
    bool isConnected() const { return connected_; }
    
    // Driver verification
    static bool checkDriverAvailable(std::string& errorMessage);

    // SQL execution
    bool executeDDL(const std::string& sql);
    bool executeBatch(const std::vector<std::string>& sqlStatements);
    bool executeFile(const std::string& filePath);
    bool executeQuery(const std::string& sql, std::vector<std::string>& results);
    
    // Database operations
    bool databaseExists(const std::string& dbName, bool& exists);
    bool createDatabase(const std::string& dbName);
    bool createDatabase(const std::string& dbName, int dataSizeMB, int logSizeMB);
    bool useDatabase(const std::string& dbName);
    bool dropDatabase(const std::string& dbName);
    bool tableExists(const std::string& tableName);
    long long getDatabaseSize(const std::string& dbName);
    long long getDatabaseConsumedSize(const std::string& dbName);
    bool setRecoveryModel(const std::string& dbName, const std::string& model);
    bool isAzureSqlDatabase();
    std::string getEngineEdition();
    std::string getVersion();
    
    // Bulk operations
    bool beginTransaction();
    bool commitTransaction();
    bool rollbackTransaction();
    
    // BCP (Bulk Copy) operations
    bool bcpInit(const std::string& tableName, bool enableTablock = true);
    bool bcpBind(int columnNum, void* data, int prefixLen, int dataLen, int sqlType, 
                 const unsigned char* terminator = nullptr, int termLen = 0);
    bool bcpSendRow();
    bool bcpBatch(int* rowsCopied = nullptr);  // Commits current batch, continues session
    bool bcpDone(int* rowsCopied = nullptr);  // Finalizes and returns row count
    
    // Error handling
    std::string getLastError() const { return lastError_; }
    void printDiagnostics();
    
    // Informational messages (warnings from SQL_SUCCESS_WITH_INFO)
    const std::vector<std::string>& getInfoMessages() const { return infoMessages_; }
    void clearInfoMessages() { infoMessages_.clear(); }
    
    // Internal handle access for advanced queries
    SQLHSTMT getStatementHandle() { return hstmt_; }
    SQLHDBC getConnectionHandle() { return hdbc_; }

private:
    void cleanup();
    void captureError(SQLSMALLINT handleType, SQLHANDLE handle);
    void captureInfoMessages(SQLHSTMT stmt);  // Capture warnings/info messages
    
    SQLHENV henv_;
    SQLHDBC hdbc_;
    SQLHSTMT hstmt_;
    bool connected_;
    std::string lastError_;
    std::vector<std::string> infoMessages_;  // Warnings and info messages from SQL_SUCCESS_WITH_INFO
    bool bcpActive_;  // Tracks if BCP session is active
};

} // namespace tpcesimbuild
