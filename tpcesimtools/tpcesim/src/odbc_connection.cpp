#include "odbc_connection.h"
#include "timestamp_helper.h"
#include <msodbcsql.h>
#include <iostream>
#include <cstring>
#include <vector>
#include <thread>
#include <sstream>
#include <codecvt>
#include <locale>

// Uncomment to enable detailed debug logging for ODBC operations
// #define DEBUG_ODBC

namespace tpcesim {

// Helper function to convert UTF-16 (Windows wchar_t) to UTF-8
// This is needed for proper Unicode support in ODBC data retrieval
static std::string wcharToUtf8(const SQLWCHAR* wstr, SQLLEN length = -1) {
    if (!wstr) return "";
    
    // Calculate length if not provided
    size_t wlen = 0;
    if (length < 0) {
        while (wstr[wlen]) wlen++;
    } else {
        wlen = static_cast<size_t>(length);
    }
    
    if (wlen == 0) return "";
    
#ifdef _WIN32
    // Use Windows API for reliable conversion
    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, reinterpret_cast<const wchar_t*>(wstr), 
                                       static_cast<int>(wlen), nullptr, 0, nullptr, nullptr);
    if (utf8Len <= 0) return "";
    
    std::string utf8(utf8Len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, reinterpret_cast<const wchar_t*>(wstr), 
                        static_cast<int>(wlen), &utf8[0], utf8Len, nullptr, nullptr);
    return utf8;
#else
    // POSIX fallback using codecvt (deprecated in C++17 but widely supported)
    std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t> converter;
    return converter.to_bytes(reinterpret_cast<const char16_t*>(wstr), 
                              reinterpret_cast<const char16_t*>(wstr + wlen));
#endif
}

// Helper function to convert UTF-8 to UTF-16 (Windows wchar_t)
// This is needed for proper Unicode support in ODBC query execution
static std::wstring utf8ToWchar(const std::string& utf8) {
    if (utf8.empty()) return L"";
    
#ifdef _WIN32
    // Use Windows API for reliable conversion
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), 
                                   static_cast<int>(utf8.length()), nullptr, 0);
    if (wlen <= 0) return L"";
    
    std::wstring wstr(wlen, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), 
                        static_cast<int>(utf8.length()), &wstr[0], wlen);
    return wstr;
#else
    // POSIX fallback using codecvt
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> converter;
    return converter.from_bytes(utf8);
#endif
}

// Secure memory zeroing utility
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

ODBCConnection::ODBCConnection() 
    : henv_(SQL_NULL_HENV), hdbc_(SQL_NULL_HDBC), hstmt_(SQL_NULL_HSTMT), 
      connected_(false), lastExecutionTime_(0), lastFetchTime_(0) {
}

ODBCConnection::~ODBCConnection() {
    cleanup();
}

ODBCConnection::ODBCConnection(ODBCConnection&& other) noexcept
    : henv_(other.henv_), hdbc_(other.hdbc_), hstmt_(other.hstmt_),
      connected_(other.connected_), lastError_(std::move(other.lastError_)),
      infoMessages_(std::move(other.infoMessages_)),
      warnings_(std::move(other.warnings_)),
      lastExecutionTime_(other.lastExecutionTime_), lastFetchTime_(other.lastFetchTime_) {
    other.henv_ = SQL_NULL_HENV;
    other.hdbc_ = SQL_NULL_HDBC;
    other.hstmt_ = SQL_NULL_HSTMT;
    other.connected_ = false;
}

ODBCConnection& ODBCConnection::operator=(ODBCConnection&& other) noexcept {
    if (this != &other) {
        cleanup();
        henv_ = other.henv_;
        hdbc_ = other.hdbc_;
        hstmt_ = other.hstmt_;
        connected_ = other.connected_;
        lastError_ = std::move(other.lastError_);
        infoMessages_ = std::move(other.infoMessages_);
        warnings_ = std::move(other.warnings_);
        lastExecutionTime_ = other.lastExecutionTime_;
        lastFetchTime_ = other.lastFetchTime_;
        
        other.henv_ = SQL_NULL_HENV;
        other.hdbc_ = SQL_NULL_HDBC;
        other.hstmt_ = SQL_NULL_HSTMT;
        other.connected_ = false;
    }
    return *this;
}

bool ODBCConnection::connect(const std::string& connectionString) {
    auto start = std::chrono::steady_clock::now();
    
#ifdef DEBUG_ODBC
    std::ostringstream tid; tid << std::this_thread::get_id();
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] Connect: Starting connection" << std::endl;
#endif
    
    // Allocate environment handle
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &henv_);
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] SQLAllocHandle(ENV) result=" << ret << std::endl;
#endif
    if (!SQL_SUCCEEDED(ret)) {
        lastError_ = "Failed to allocate environment handle";
        return false;
    }

    // Set ODBC version
    ret = SQLSetEnvAttr(henv_, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_ENV, henv_);
        cleanup();
        return false;
    }

    // Allocate connection handle
    ret = SQLAllocHandle(SQL_HANDLE_DBC, henv_, &hdbc_);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_ENV, henv_);
        cleanup();
        return false;
    }

    // Connect to database
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] SQLDriverConnect: Connecting to database" << std::endl;
#endif
    ret = SQLDriverConnect(hdbc_, NULL, 
                          (SQLCHAR*)connectionString.c_str(), SQL_NTS,
                          NULL, 0, NULL, SQL_DRIVER_NOPROMPT);
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] SQLDriverConnect result=" << ret << std::endl;
#endif
    
    auto end = std::chrono::steady_clock::now();
    lastExecutionTime_ = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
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

    // Allocate statement handle
    ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt_);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        cleanup();
        return false;
    }
    
    // Set connection options (Microsoft approach)
    // XACT_ABORT ON: Auto-rollback transactions on error (prevents pending transactions)
    // NOCOUNT ON: Don't return row count messages (improves performance)
    // ARITHABORT ON: Required for indexed views (TPC-E requirement)
    // Then set default isolation level to READ COMMITTED
    SQLHSTMT hstmtTemp;
    ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmtTemp);
    if (SQL_SUCCEEDED(ret)) {
        SQLExecDirectW(hstmtTemp, (SQLWCHAR*)L"SET NOCOUNT ON SET XACT_ABORT ON SET ARITHABORT ON SET TRANSACTION ISOLATION LEVEL READ COMMITTED", SQL_NTS);
        SQLFreeHandle(SQL_HANDLE_STMT, hstmtTemp);
    }

    connected_ = true;
    return true;
}

bool ODBCConnection::connectWithAccessToken(const std::string& connectionString, const std::string& accessToken, int loginTimeout) {
    auto start = std::chrono::steady_clock::now();

    // Allocate environment handle
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &henv_);
    if (!SQL_SUCCEEDED(ret)) {
        lastError_ = "Failed to allocate environment handle";
        return false;
    }

    // Set ODBC version
    ret = SQLSetEnvAttr(henv_, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_ENV, henv_);
        cleanup();
        return false;
    }

    // Allocate connection handle
    ret = SQLAllocHandle(SQL_HANDLE_DBC, henv_, &hdbc_);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_ENV, henv_);
        cleanup();
        return false;
    }
    
    // Set login timeout if specified (0 = use driver default)
    if (loginTimeout > 0) {
        ret = SQLSetConnectAttr(hdbc_, SQL_ATTR_LOGIN_TIMEOUT, (SQLPOINTER)(SQLULEN)loginTimeout, 0);
        if (!SQL_SUCCEEDED(ret)) {
            captureError(SQL_HANDLE_DBC, hdbc_);
            cleanup();
            return false;
        }
    }

    // Prepare access token: expand each byte with a zero padding byte
    // SECURITY: Platform-independent token size validation with proper overflow checking
    const size_t MAX_TOKEN_LENGTH = 10000; // Azure tokens typically < 10KB
    size_t tokenLength = accessToken.length();
    
    // Validate token length before any arithmetic operations
    if (tokenLength == 0) {
        lastError_ = "Access token is empty";
        cleanup();
        return false;
    }
    if (tokenLength > MAX_TOKEN_LENGTH) {
        lastError_ = "Access token exceeds maximum allowed size";
        cleanup();
        return false;
    }
    
    // Check for safe multiplication (prevent integer overflow)
    if (tokenLength > SIZE_MAX / 2) {
        lastError_ = "Access token too large for safe processing";
        cleanup();
        return false;
    }

    DWORD dataSize = 2 * static_cast<DWORD>(tokenLength);
    std::vector<BYTE> tokenData;
    try {
        tokenData.resize(sizeof(DWORD) + dataSize);
    } catch (const std::bad_alloc&) {
        lastError_ = "Failed to allocate memory for access token";
        cleanup();
        return false;
    }
    ACCESSTOKEN* pAccToken = reinterpret_cast<ACCESSTOKEN*>(tokenData.data());
    pAccToken->dataSize = dataSize;

    // Expand access token with padding bytes
    for (size_t i = 0, j = 0; i < dataSize; i += 2, j++) {
        pAccToken->data[i] = static_cast<BYTE>(accessToken[j]);
        pAccToken->data[i + 1] = 0;
    }

    // Set the access token attribute before connecting
    ret = SQLSetConnectAttr(hdbc_, SQL_COPT_SS_ACCESS_TOKEN, (SQLPOINTER)pAccToken, SQL_IS_POINTER);
    if (!SQL_SUCCEEDED(ret)) {
        // SECURITY: Zero token memory before returning on error
        secureZeroMemory(tokenData.data(), tokenData.size());
        captureError(SQL_HANDLE_DBC, hdbc_);
        cleanup();
        return false;
    }

    // Connect to database (without UID, PWD, Authentication, or Trusted_Connection in connection string)
#ifdef DEBUG_ODBC
    std::ostringstream tid; tid << std::this_thread::get_id();
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] connectWithAccessToken: SQLDriverConnect with access token" << std::endl;
#endif
    ret = SQLDriverConnect(hdbc_, NULL,
                          (SQLCHAR*)connectionString.c_str(), SQL_NTS,
                          NULL, 0, NULL, SQL_DRIVER_NOPROMPT);
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] SQLDriverConnect result=" << ret << std::endl;
#endif

    // SECURITY: Zero token memory after connection attempt completes
    // The ODBC driver holds a pointer to the token, so we must wait until
    // SQLDriverConnect() finishes before wiping the memory
    secureZeroMemory(tokenData.data(), tokenData.size());

    auto end = std::chrono::steady_clock::now();
    lastExecutionTime_ = std::chrono::duration_cast<std::chrono::microseconds>(end - start);

    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        cleanup();
        return false;
    }

    // Allocate statement handle
    ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt_);
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] connectWithAccessToken: SQLAllocHandle(STMT) result=" << ret << std::endl;
#endif
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        cleanup();
        return false;
    }

    // Set connection options (Microsoft approach)
    // XACT_ABORT ON: Auto-rollback transactions on error (prevents pending transactions)
    // NOCOUNT ON: Don't return row count messages (improves performance)
    // ARITHABORT ON: Required for indexed views (TPC-E requirement)
    // Then set default isolation level to READ COMMITTED
    SQLHSTMT hstmtTemp;
    ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmtTemp);
    if (SQL_SUCCEEDED(ret)) {
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] connectWithAccessToken: Executing connection options" << std::endl;
#endif
        SQLExecDirectW(hstmtTemp, (SQLWCHAR*)L"SET NOCOUNT ON SET XACT_ABORT ON SET ARITHABORT ON SET TRANSACTION ISOLATION LEVEL READ COMMITTED", SQL_NTS);
        SQLFreeHandle(SQL_HANDLE_STMT, hstmtTemp);
    }

    connected_ = true;
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] connectWithAccessToken: Connection established successfully" << std::endl;
#endif
    return true;
}

void ODBCConnection::disconnect() {
    cleanup();
}

bool ODBCConnection::execute(const std::string& query) {
    try {
        if (!connected_) {
            lastError_ = "Not connected";
            return false;
        }

        // Close any existing cursor
        SQLCloseCursor(hstmt_);
        infoMessages_.clear();
        warnings_.clear();

        auto start = std::chrono::steady_clock::now();
        
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC] SQLExecDirectW: " << query.substr(0, 80) << (query.length() > 80 ? "..." : "") << std::endl;
#endif
        std::wstring wquery = utf8ToWchar(query);
        SQLRETURN ret = SQLExecDirectW(hstmt_, (SQLWCHAR*)wquery.c_str(), SQL_NTS);
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC] SQLExecDirectW result=" << ret << std::endl;
#endif
        
        auto end = std::chrono::steady_clock::now();
        lastExecutionTime_ = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        
        // SQL_NO_DATA (100) is a success code for UPDATE/DELETE with 0 rows affected
        if (!SQL_SUCCEEDED(ret) && ret != SQL_NO_DATA) {
            captureError(SQL_HANDLE_STMT, hstmt_);
            return false;
        }
        
        // Capture informational messages (warnings) when SQL_SUCCESS_WITH_INFO
        if (ret == SQL_SUCCESS_WITH_INFO || ret == SQL_SUCCESS) {
            captureInfoMessages(hstmt_);
        }
        
        return true;
    } catch (const std::exception& e) {
        lastError_ = std::string("Exception in execute: ") + e.what();
        return false;
    } catch (...) {
        lastError_ = "Unknown exception in execute";
        return false;
    }
}

bool ODBCConnection::executePrepared(const std::string& query) {
    try {
        if (!connected_) {
            lastError_ = "Not connected";
            return false;
        }

        // Close any existing cursor and reset statement
        SQLCloseCursor(hstmt_);
        SQLFreeStmt(hstmt_, SQL_RESET_PARAMS);
        infoMessages_.clear();
        warnings_.clear();

        // Prepare statement
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC] SQLPrepareW: " << query.substr(0, 80) << (query.length() > 80 ? "..." : "") << std::endl;
#endif
        std::wstring wquery = utf8ToWchar(query);
        SQLRETURN ret = SQLPrepareW(hstmt_, (SQLWCHAR*)wquery.c_str(), SQL_NTS);
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC] SQLPrepareW result=" << ret << std::endl;
#endif
        if (!SQL_SUCCEEDED(ret)) {
            captureError(SQL_HANDLE_STMT, hstmt_);
            return false;
        }

        auto start = std::chrono::steady_clock::now();
        
        // Execute prepared statement
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC] SQLExecute: Executing prepared statement" << std::endl;
#endif
        ret = SQLExecute(hstmt_);
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC] SQLExecute result=" << ret << std::endl;
#endif
        
        auto end = std::chrono::steady_clock::now();
        lastExecutionTime_ = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        
        if (!SQL_SUCCEEDED(ret)) {
            captureError(SQL_HANDLE_STMT, hstmt_);
            return false;
        }
        
        // Capture informational messages (warnings) when SQL_SUCCESS_WITH_INFO
        if (ret == SQL_SUCCESS_WITH_INFO || ret == SQL_SUCCESS) {
            captureInfoMessages(hstmt_);
        }
        
        return true;
    } catch (const std::exception& e) {
        lastError_ = std::string("Exception in executePrepared: ") + e.what();
        return false;
    } catch (...) {
        lastError_ = "Unknown exception in executePrepared";
        return false;
    }
}

bool ODBCConnection::fetch() {
    if (!connected_) {
        lastError_ = "Not connected";
        return false;
    }

    auto start = std::chrono::steady_clock::now();
    
    SQLRETURN ret = SQLFetch(hstmt_);
#ifdef DEBUG_ODBC
    std::ostringstream tid; tid << std::this_thread::get_id();
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] SQLFetch result=" << ret << (ret == SQL_NO_DATA ? " (SQL_NO_DATA)" : "") << std::endl;
#endif
    
    auto end = std::chrono::steady_clock::now();
    lastFetchTime_ = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    if (ret == SQL_NO_DATA) {
        return false; // No more rows
    }
    
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt_);
        return false;
    }
    
    return true;
}

SQLLEN ODBCConnection::getRowCount() {
    if (!connected_) {
        return -1;
    }
    
    SQLLEN rowCount = 0;
    SQLRETURN ret = SQLRowCount(hstmt_, &rowCount);
    
    if (!SQL_SUCCEEDED(ret)) {
        // SQLRowCount failed - this is an actual error
        captureError(SQL_HANDLE_STMT, hstmt_);
        return -1;
    }
    
    // rowCount is valid: >= 0 for UPDATE/INSERT/DELETE, -1 for SELECT/no rows
    return rowCount;
}

bool ODBCConnection::getData(SQLUSMALLINT columnNumber, SQLSMALLINT targetType,
                            SQLPOINTER targetValue, SQLLEN bufferLength, SQLLEN* indicator) {
    if (!connected_) {
        lastError_ = "Not connected";
        return false;
    }

    SQLRETURN ret = SQLGetData(hstmt_, columnNumber, targetType, 
                               targetValue, bufferLength, indicator);
    
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt_);
        return false;
    }
    
    return true;
}

std::string ODBCConnection::getColumnValue(SQLUSMALLINT columnNumber) {
    if (!connected_ || hstmt_ == SQL_NULL_HSTMT) {
        return "";
    }

    SQLLEN indicator = 0;
    SQLWCHAR initialBuffer[4096];  // 4096 wchars = ~8KB, same effective size as before

    // First attempt with standard buffer (Unicode)
    SQLRETURN ret = SQLGetData(hstmt_, columnNumber, SQL_C_WCHAR, 
                               initialBuffer, sizeof(initialBuffer), &indicator);
    
    if (indicator == SQL_NULL_DATA) {
        return "NULL";
    }

    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt_);
        return "";
    }

    // indicator is in bytes for SQL_C_WCHAR
    // If data fits in initial buffer, convert and return it
    if (indicator >= 0 && indicator < static_cast<SQLLEN>(sizeof(initialBuffer))) {
        SQLLEN wcharCount = indicator / sizeof(SQLWCHAR);
        return wcharToUtf8(initialBuffer, wcharCount);
    }

    // Data was truncated - need to allocate larger buffer
    // For very large columns, limit to reasonable maximum to prevent memory issues
    const size_t MAX_COLUMN_SIZE = 1024 * 1024; // 1MB limit (in bytes of UTF-16)
    size_t totalBytes = (indicator > 0) ? static_cast<size_t>(indicator) : sizeof(initialBuffer);
    
    if (totalBytes > MAX_COLUMN_SIZE) {
        // Return truncated data with warning indicator
        SQLLEN wcharCount = (sizeof(initialBuffer) - sizeof(SQLWCHAR)) / sizeof(SQLWCHAR);
        std::string result = wcharToUtf8(initialBuffer, wcharCount);
        result += "... [DATA TRUNCATED - Column size exceeds 1MB limit]";
        return result;
    }

    // Allocate buffer for full data
    size_t wcharCount = totalBytes / sizeof(SQLWCHAR);
    std::vector<SQLWCHAR> fullBuffer(wcharCount + 1);

    // Reset cursor and get the full data
    ret = SQLGetData(hstmt_, columnNumber, SQL_C_WCHAR, 
                     fullBuffer.data(), (wcharCount + 1) * sizeof(SQLWCHAR), &indicator);
    
    if (!SQL_SUCCEEDED(ret)) {
        // If we can't get the full data, return what we got initially
        SQLLEN initCount = (sizeof(initialBuffer) - sizeof(SQLWCHAR)) / sizeof(SQLWCHAR);
        return wcharToUtf8(initialBuffer, initCount);
    }

    SQLLEN resultChars = indicator / sizeof(SQLWCHAR);
    return wcharToUtf8(fullBuffer.data(), resultChars);
}

void ODBCConnection::printDiagnostics() {
    if (!connected_) {
        TS_ERR << "Not connected" << std::endl;
        return;
    }

    SQLWCHAR sqlState[6];
    SQLWCHAR message[SQL_MAX_MESSAGE_LENGTH];
    SQLINTEGER nativeError;
    SQLSMALLINT textLength;
    SQLSMALLINT i = 1;

    TS_OUT << "\n=== ODBC Diagnostics ===" << std::endl;
    
    while (SQLGetDiagRecW(SQL_HANDLE_STMT, hstmt_, i, sqlState, &nativeError,
                        message, SQL_MAX_MESSAGE_LENGTH, &textLength) == SQL_SUCCESS) {
        TS_OUT << "Record " << i << ":" << std::endl;
        TS_OUT << "  SQLState: " << wcharToUtf8(sqlState) << std::endl;
        TS_OUT << "  Native Error: " << nativeError << std::endl;
        TS_OUT << "  Message: " << wcharToUtf8(message) << std::endl;
        i++;
    }
}

void ODBCConnection::cleanup() {
#ifdef DEBUG_ODBC
    std::ostringstream tid; tid << std::this_thread::get_id();
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] cleanup: Starting cleanup" << std::endl;
#endif
    if (hstmt_ != SQL_NULL_HSTMT) {
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] cleanup: Freeing statement handle" << std::endl;
#endif
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt_);
        hstmt_ = SQL_NULL_HSTMT;
    }
    
    if (hdbc_ != SQL_NULL_HDBC) {
        if (connected_) {
#ifdef DEBUG_ODBC
            TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] cleanup: Disconnecting" << std::endl;
#endif
            SQLDisconnect(hdbc_);
        }
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] cleanup: Freeing connection handle" << std::endl;
#endif
        SQLFreeHandle(SQL_HANDLE_DBC, hdbc_);
        hdbc_ = SQL_NULL_HDBC;
    }
    
    if (henv_ != SQL_NULL_HENV) {
#ifdef DEBUG_ODBC
        TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] cleanup: Freeing environment handle" << std::endl;
#endif
        SQLFreeHandle(SQL_HANDLE_ENV, henv_);
        henv_ = SQL_NULL_HENV;
    }
    
    connected_ = false;
}

void ODBCConnection::captureError(SQLSMALLINT handleType, SQLHANDLE handle) {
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
            // Note: SQL_SUCCESS_WITH_INFO means message was truncated but we still have valid data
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

void ODBCConnection::captureInfoMessages(SQLHSTMT stmt) {
    // Capture all informational messages from SQL_SUCCESS_WITH_INFO
    // 01000 = PRINT statements, "Changed database context", routine messages → infoMessages_
    // Other 01xxx (01001, 01003, 01004, etc.) = real ODBC warnings → both infoMessages_ and warnings_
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
            // Only process 01xxx states (informational/warning)
            if (state.substr(0, 2) == "01") {
                std::string msg = wcharToUtf8(message);
                
                // Strip ODBC driver prefix: "[Microsoft][ODBC Driver XX for SQL Server][SQL Server]"
                // Look for the last "]" and take everything after it
                size_t lastBracket = msg.rfind(']');
                if (lastBracket != std::string::npos && lastBracket + 1 < msg.length()) {
                    msg = msg.substr(lastBracket + 1);
                }
                
                std::string sanitized = sanitizeErrorMessage(msg);
                infoMessages_.push_back(sanitized);
                
                // Real ODBC warnings have specific states (not the 01000 catch-all)
                // 01000 is used for PRINT, "Changed database context", "Changed language", etc.
                if (state != "01000") {
                    warnings_.push_back(state + ": " + sanitized);
                }
            }
        } else {
            break;  // Error retrieving diagnostics, stop
        }
        
        recNumber++;
    }
}

bool ODBCConnection::checkDriverAvailable(std::string& errorMessage) {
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

// =============================================================================
// Stored Procedure Support Methods
// =============================================================================

SQLHSTMT ODBCConnection::allocateStatement() {
    if (!connected_) {
        lastError_ = "Not connected to database";
        return SQL_NULL_HSTMT;
    }
    
    SQLHSTMT hstmt = SQL_NULL_HSTMT;
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmt);
#ifdef DEBUG_ODBC
    std::ostringstream tid; tid << std::this_thread::get_id();
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] allocateStatement: SQLAllocHandle result=" << ret << ", handle=" << hstmt << std::endl;
#endif
    
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return SQL_NULL_HSTMT;
    }
    
    return hstmt;
}

void ODBCConnection::freeStatement(SQLHSTMT hstmt) {
    if (hstmt != SQL_NULL_HSTMT) {
#ifdef DEBUG_ODBC
        std::ostringstream tid; tid << std::this_thread::get_id();
        TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] freeStatement: Freeing handle=" << hstmt << std::endl;
#endif
        SQLFreeHandle(SQL_HANDLE_STMT, hstmt);
    }
}

bool ODBCConnection::bindInputParam(SQLHSTMT hstmt, SQLUSMALLINT paramNumber,
                                   SQLSMALLINT cType, SQLSMALLINT sqlType,
                                   SQLULEN columnSize, SQLSMALLINT decimalDigits,
                                   SQLPOINTER paramValue, SQLLEN bufferLength,
                                   SQLLEN* indicator) {
#ifdef DEBUG_ODBC
    std::ostringstream tid; tid << std::this_thread::get_id();
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] SQLBindParameter: param=" << paramNumber << ", cType=" << cType << ", sqlType=" << sqlType << std::endl;
#endif
    SQLRETURN ret = SQLBindParameter(hstmt, paramNumber, SQL_PARAM_INPUT,
                                     cType, sqlType, columnSize, decimalDigits,
                                     paramValue, bufferLength, indicator);
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] SQLBindParameter result=" << ret << std::endl;
#endif
    
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt);
        return false;
    }
    
    return true;
}

bool ODBCConnection::bindOutputColumn(SQLHSTMT hstmt, SQLUSMALLINT columnNumber,
                                     SQLSMALLINT targetType, SQLPOINTER targetValue,
                                     SQLLEN bufferLength, SQLLEN* indicator) {
#ifdef DEBUG_ODBC
    std::ostringstream tid; tid << std::this_thread::get_id();
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] SQLBindCol: column=" << columnNumber << ", targetType=" << targetType << std::endl;
#endif
    SQLRETURN ret = SQLBindCol(hstmt, columnNumber, targetType,
                               targetValue, bufferLength, indicator);
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] SQLBindCol result=" << ret << std::endl;
#endif
    
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt);
        return false;
    }
    
    return true;
}

bool ODBCConnection::executeStoredProc(SQLHSTMT hstmt, const std::string& procCall) {
    // For non-persistent handles - just execute directly
    auto start = std::chrono::steady_clock::now();
    infoMessages_.clear();
    warnings_.clear();
    
#ifdef DEBUG_ODBC
    std::ostringstream tid; tid << std::this_thread::get_id();
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] executeStoredProc: " << procCall.substr(0, 80) << (procCall.length() > 80 ? "..." : "") << std::endl;
#endif
    std::wstring wprocCall = utf8ToWchar(procCall);
    SQLRETURN ret = SQLExecDirectW(hstmt, (SQLWCHAR*)wprocCall.c_str(), SQL_NTS);
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC][TID:" << tid.str() << "] executeStoredProc result=" << ret << std::endl;
#endif
    
    auto end = std::chrono::steady_clock::now();
    lastExecutionTime_ = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt);
        return false;
    }
    
    // Capture informational messages (warnings) when SQL_SUCCESS_WITH_INFO
    if (ret == SQL_SUCCESS_WITH_INFO || ret == SQL_SUCCESS) {
        captureInfoMessages(hstmt);
    }
    
    return true;
}

bool ODBCConnection::executePreparedProc(SQLHSTMT hstmt, const std::string& procCall) {
    // Microsoft approach: Use SQLExecDirect even with pre-bound parameters
    // This works with persistent handles that have parameters bound in advance
    auto start = std::chrono::steady_clock::now();
    infoMessages_.clear();
    warnings_.clear();
    
    std::wstring wprocCall = utf8ToWchar(procCall);
    SQLRETURN ret = SQLExecDirectW(hstmt, (SQLWCHAR*)wprocCall.c_str(), SQL_NTS);
    
    auto end = std::chrono::steady_clock::now();
    lastExecutionTime_ = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt);
        return false;
    }
    
    // Capture informational messages (warnings) when SQL_SUCCESS_WITH_INFO
    if (ret == SQL_SUCCESS_WITH_INFO || ret == SQL_SUCCESS) {
        captureInfoMessages(hstmt);
    }
    
    return true;
}

bool ODBCConnection::fetchResult(SQLHSTMT hstmt) {
    auto start = std::chrono::steady_clock::now();
    
    SQLRETURN ret = SQLFetch(hstmt);
#ifdef DEBUG_ODBC
    TS_OUT << "[DEBUG ODBC] fetchResult: SQLFetch result=" << ret << (ret == SQL_NO_DATA ? " (SQL_NO_DATA)" : "") << std::endl;
#endif
    
    auto end = std::chrono::steady_clock::now();
    lastFetchTime_ = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    
    if (ret == SQL_NO_DATA) {
        return false;  // No more rows
    }
    
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_STMT, hstmt);
        return false;
    }
    
    return true;
}

bool ODBCConnection::setIsolationLevel(const std::string& isolation) {
    if (isolation != "SNAPSHOT" && isolation != "READ COMMITTED" &&
        isolation != "REPEATABLE READ" && isolation != "SERIALIZABLE") {
        lastError_ = "Unsupported transaction isolation level";
        return false;
    }
    SQLHSTMT hstmtTemp = SQL_NULL_HSTMT;
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hdbc_, &hstmtTemp);
    if (!SQL_SUCCEEDED(ret)) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }
    
    const std::string sql = "SET TRANSACTION ISOLATION LEVEL " + isolation;
    ret = SQLExecDirectA(hstmtTemp, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.c_str())), SQL_NTS);
    if (ret != SQL_SUCCESS) captureError(SQL_HANDLE_STMT, hstmtTemp);
    SQLFreeHandle(SQL_HANDLE_STMT, hstmtTemp);
    return ret == SQL_SUCCESS;
}

bool ODBCConnection::beginTransaction(const std::string& isolation) {
    // Choose isolation before switching to manual commit, so the first frame starts
    // under the correct isolation rather than attempting an in-flight SNAPSHOT switch.
    if (!setIsolationLevel(isolation)) return false;
    SQLRETURN ret = SQLSetConnectAttr(hdbc_, SQL_ATTR_AUTOCOMMIT,
                                     (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
    if (ret != SQL_SUCCESS) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }
    return true;
}

bool ODBCConnection::endTransaction(SQLSMALLINT completion) {
    SQLRETURN ret = SQLEndTran(SQL_HANDLE_DBC, hdbc_, completion);
    if (ret != SQL_SUCCESS) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }
    
    ret = SQLSetConnectAttr(hdbc_, SQL_ATTR_AUTOCOMMIT,
                           (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0);
    
    if (ret != SQL_SUCCESS) {
        captureError(SQL_HANDLE_DBC, hdbc_);
        return false;
    }
    
    return setIsolationLevel("READ COMMITTED");
}

bool ODBCConnection::commitTransaction() { return endTransaction(SQL_COMMIT); }
bool ODBCConnection::rollbackTransaction() { return endTransaction(SQL_ROLLBACK); }

} // namespace tpcesim

