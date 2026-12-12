#pragma once

#include "odbc_connection.h"
#include "tpce_types.h"
#include <string>
#include <vector>
#include <random>
#include <chrono>
#include <mutex>

namespace tpcesim {

/**
 * TPC-E Transaction Types
 * Based on TPC-E v1.14.0 specification
 */
enum class TPCETransactionType {
    BROKER_VOLUME = 0,
    CUSTOMER_POSITION = 1,
    MARKET_WATCH = 2,
    SECURITY_DETAIL = 3,
    TRADE_LOOKUP = 4,
    TRADE_ORDER = 5,
    TRADE_STATUS = 6,
    TRADE_UPDATE = 7,
    MARKET_FEED = 8,
    TRADE_RESULT = 9,
    DATA_MAINTENANCE = 10,
    TRADE_CLEANUP = 11
};

/**
 * Convert transaction type to string name
 */
inline const char* TransactionTypeName(TPCETransactionType type) {
    switch (type) {
        case TPCETransactionType::BROKER_VOLUME: return "Broker-Volume";
        case TPCETransactionType::CUSTOMER_POSITION: return "Customer-Position";
        case TPCETransactionType::MARKET_WATCH: return "Market-Watch";
        case TPCETransactionType::SECURITY_DETAIL: return "Security-Detail";
        case TPCETransactionType::TRADE_LOOKUP: return "Trade-Lookup";
        case TPCETransactionType::TRADE_ORDER: return "Trade-Order";
        case TPCETransactionType::TRADE_STATUS: return "Trade-Status";
        case TPCETransactionType::TRADE_UPDATE: return "Trade-Update";
        case TPCETransactionType::MARKET_FEED: return "Market-Feed";
        case TPCETransactionType::TRADE_RESULT: return "Trade-Result";
        case TPCETransactionType::DATA_MAINTENANCE: return "Data-Maintenance";
        case TPCETransactionType::TRADE_CLEANUP: return "Trade-Cleanup";
        default: return "Unknown";
    }
}

/**
 * Get approximate workload think time for transaction type (in milliseconds)
 * Think time represents the time a user spends reviewing transaction results
 * before submitting the next transaction. Automated transactions have 0ms think time.
 * 
 * These values approximate the TPC-E specification:
 * - Interactive transactions: 3-10 seconds (human review time)
 * - Automated transactions: 0 seconds (no human interaction)
 * 
 * Note: Should be applied AFTER transaction completion, with ±20% randomization
 */
inline int GetTransactionThinkTime(TPCETransactionType type) {
    switch (type) {
        // Interactive customer-emulated transactions (human review time)
        case TPCETransactionType::BROKER_VOLUME:       return 5000;  // 5 seconds
        case TPCETransactionType::CUSTOMER_POSITION:   return 5000;  // 5 seconds
        case TPCETransactionType::MARKET_WATCH:        return 3000;  // 3 seconds
        case TPCETransactionType::SECURITY_DETAIL:     return 3000;  // 3 seconds
        case TPCETransactionType::TRADE_LOOKUP:        return 3000;  // 3 seconds
        case TPCETransactionType::TRADE_ORDER:         return 10000; // 10 seconds (longest - complex UI)
        case TPCETransactionType::TRADE_STATUS:        return 3000;  // 3 seconds
        case TPCETransactionType::TRADE_UPDATE:        return 3000;  // 3 seconds
        
        // Automated transactions (no human interaction)
        case TPCETransactionType::MARKET_FEED:         return 0;     // Market data feed (automated)
        case TPCETransactionType::TRADE_RESULT:        return 0;     // Trade completion (automated)
        case TPCETransactionType::DATA_MAINTENANCE:    return 0;     // Background maintenance (automated)
        case TPCETransactionType::TRADE_CLEANUP:       return 0;     // Background cleanup (automated)
        
        default:                                       return 0;
    }
}

/**
 * TPC-E Transaction Mix Settings
 * Default values from TPC-E v1.14.0 specification (out of 1000)
 * By default, only includes the 10 main customer-emulated transactions
 */
struct TPCETransactionMix {
    // Main 10 customer-emulated transactions (default)
    int brokerVolume = 49;        // 4.9%
    int customerPosition = 130;   // 13.0%
    int marketWatch = 180;        // 18.0%
    int securityDetail = 140;     // 14.0%
    int tradeLookup = 80;         // 8.0%
    int tradeOrder = 101;         // 10.1%
    int tradeStatus = 190;        // 19.0%
    int tradeUpdate = 20;         // 2.0%
    int marketFeed = 10;          // 1.0% (background)
    int tradeResult = 100;        // 10.0% (triggered by Trade-Order)
    
    // Administrative transactions (disabled by default, enable with --admin-txns)
    int dataMaintenance = 0;      // 0% (disabled by default)
    int tradeCleanup = 0;         // 0% (disabled by default)
    
    bool includeAdminTransactions = false;
    
    void enableAdminTransactions() {
        includeAdminTransactions = true;
        dataMaintenance = 10;  // 1.0%
        tradeCleanup = 10;     // 1.0%
    }
};

/**
 * Transaction execution result
 */
struct TransactionResult {
    TPCETransactionType type;
    bool success;
    std::chrono::microseconds duration;
    int rowsAffected = 0;
    int warningCount = 0;
    std::string errorMessage;
};

/**
 * Base class for TPC-E transactions
 */
class TPCETransaction {
public:
    virtual ~TPCETransaction() = default;
    
    virtual TPCETransactionType getType() const = 0;
    virtual TransactionResult execute(ODBCConnection& conn) = 0;
    virtual void generateInput(int64_t customerId, int scaleFactor) = 0;
    
protected:
    std::mt19937 rng_{std::random_device{}()};
};

/**
 * Broker-Volume Transaction
 * Analyzes broker trade volume for a sector or specific brokers
 */
class BrokerVolumeTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::BROKER_VOLUME; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    
    TBrokerVolumeFrame1Input frame1Input_;
    TBrokerVolumeFrame1Output frame1Output_;
    
    std::vector<std::string> brokerList_;
    std::string sectorName_;
};

/**
 * Customer-Position Transaction
 * Retrieves customer account position and optionally trade history
 */
class CustomerPositionTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::CUSTOMER_POSITION; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame2(ODBCConnection& conn, SQLHSTMT hstmt);
    
    TCustomerPositionFrame1Input frame1Input_;
    TCustomerPositionFrame1Output frame1Output_;
    TCustomerPositionFrame2Input frame2Input_;
    TCustomerPositionFrame2Output frame2Output_;
    
    int64_t customerId_ = 0;
    int64_t accountId_ = 0;
    std::string taxId_;
    bool getHistory_ = false;
    bool useTaxId_ = false;
};

/**
 * Market-Watch Transaction
 * Displays market information for watch lists, industries, or accounts
 * Uses stored procedure: MarketWatchFrame1
 */
class MarketWatchTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::MARKET_WATCH; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    // Frame execution
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    
    // Frame input/output structures
    TMarketWatchFrame1Input frame1Input_;
    TMarketWatchFrame1Output frame1Output_;
    
    // Additional state for input generation
    int64_t customerId_ = 0;
    int64_t accountId_ = 0;
    std::string industryName_;
    int watchType_ = 0; // 0=account, 1=industry, 2=watchlist
};

/**
 * Security-Detail Transaction
 * Retrieves detailed security information including news, financials, and daily market data
 */
class SecurityDetailTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::SECURITY_DETAIL; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    
    TSecurityDetailFrame1Input frame1Input_;
    TSecurityDetailFrame1Output frame1Output_;
    
    std::string symbol_;
    bool accessLOB_ = false;
};

/**
 * Trade-Lookup Transaction
 * Retrieves trade information by trade ID, account, or time range
 */
class TradeLookupTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::TRADE_LOOKUP; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame2(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame3(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame4(ODBCConnection& conn, SQLHSTMT hstmt);
    
    TTradeLookupFrame1Input frame1Input_;
    TTradeLookupFrame2Input frame2Input_;
    TTradeLookupFrame3Input frame3Input_;
    TTradeLookupFrame4Input frame4Input_;
    
    int64_t accountId_ = 0;
    int64_t tradeId_ = 0;
    std::string symbol_;
    int frame_ = 1; // 1-4
    int maxTrades_ = 20;
};

/**
 * Trade-Order Transaction
 * Submits a new trade order (buy/sell)
 */
class TradeOrderTransaction : public TPCETransaction {
public:
    TradeOrderTransaction() : hstmtFrame1_(SQL_NULL_HSTMT), hstmtFrame2_(SQL_NULL_HSTMT),
                              hstmtFrame3_(SQL_NULL_HSTMT), hstmtFrame4_(SQL_NULL_HSTMT),
                              bindingsSetup_(false) {}
    
    ~TradeOrderTransaction() {
        // Free handles in destructor (Microsoft approach)
        if (hstmtFrame1_ != SQL_NULL_HSTMT) SQLFreeHandle(SQL_HANDLE_STMT, hstmtFrame1_);
        if (hstmtFrame2_ != SQL_NULL_HSTMT) SQLFreeHandle(SQL_HANDLE_STMT, hstmtFrame2_);
        if (hstmtFrame3_ != SQL_NULL_HSTMT) SQLFreeHandle(SQL_HANDLE_STMT, hstmtFrame3_);
        if (hstmtFrame4_ != SQL_NULL_HSTMT) SQLFreeHandle(SQL_HANDLE_STMT, hstmtFrame4_);
    }
    
    TPCETransactionType getType() const override { return TPCETransactionType::TRADE_ORDER; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
    // Load valid symbols from database (called once)
    static void loadSymbols(ODBCConnection& conn);
    
private:
    bool bindFrame1Parameters(ODBCConnection& conn);
    bool bindFrame2Parameters(ODBCConnection& conn);
    bool bindFrame3Parameters(ODBCConnection& conn);
    bool bindFrame4Parameters(ODBCConnection& conn);
    
    // Microsoft approach: Persistent statement handles (allocated once, reused)
    SQLHSTMT hstmtFrame1_;
    SQLHSTMT hstmtFrame2_;
    SQLHSTMT hstmtFrame3_;
    SQLHSTMT hstmtFrame4_;
    bool bindingsSetup_;
    
    TTradeOrderFrame1Input frame1Input_;
    TTradeOrderFrame1Output frame1Output_;
    SQLLEN frame1OutputInd_[10];  // Indicator variables for output columns
    TTradeOrderFrame2Input frame2Input_;
    TTradeOrderFrame2Output frame2Output_;
    TTradeOrderFrame3Input frame3Input_;
    TTradeOrderFrame3Output frame3Output_;
    SQLLEN frame3OutputInd_[10];  // Indicator variables for output columns
    TTradeOrderFrame4Input frame4Input_;
    TTradeOrderFrame4Output frame4Output_;
    SQLLEN frame4OutputInd_[10];  // Indicator variables for output columns    
    int64_t accountId_ = 0;
    std::string symbol_;
    std::string tradeTypeId_;
    int quantity_ = 0;
    double requestedPrice_ = 0.0;
    bool isLifo_ = true;
    bool isMargin_ = false;
    
    // Static symbol cache (loaded once, shared across all instances)
    static std::vector<std::string> validSymbols_;
    static bool symbolsLoaded_;
    static std::mutex symbolsMutex_;
};


/**
 * Trade-Status Transaction  
 * Retrieves status of recent trades for a customer account
 */
class TradeStatusTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::TRADE_STATUS; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    
    TTradeStatusFrame1Input frame1Input_;
    TTradeStatusFrame1Output frame1Output_;
    
    int64_t accountId_ = 0;
};

/**
 * Trade-Update Transaction
 * Updates trade execution information
 */
class TradeUpdateTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::TRADE_UPDATE; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame2(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame3(ODBCConnection& conn, SQLHSTMT hstmt);
    
    TTradeUpdateFrame1Input frame1Input_;
    TTradeUpdateFrame2Input frame2Input_;
    TTradeUpdateFrame3Input frame3Input_;
    
    int64_t tradeId_ = 0;
    int64_t accountId_ = 0;
    int frame_ = 1; // 1-3
    int maxTrades_ = 20;
};

/**
 * Market-Feed Transaction
 * Simulates market data feed updating last trade prices
 */
class MarketFeedTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::MARKET_FEED; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    
    TMarketFeedFrame1Input frame1Input_;
    
    struct PriceQuote {
        std::string symbol;
        double price;
        int qty;
    };
    std::vector<PriceQuote> quotes_;
};

/**
 * Trade-Result Transaction
 * Records the result of a completed trade
 */
class TradeResultTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::TRADE_RESULT; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame2(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame3(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame4(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame5(ODBCConnection& conn, SQLHSTMT hstmt);
    bool executeFrame6(ODBCConnection& conn, SQLHSTMT hstmt);
    
    TTradeResultFrame1Input frame1Input_;
    TTradeResultFrame2Input frame2Input_;
    TTradeResultFrame3Input frame3Input_;
    TTradeResultFrame4Input frame4Input_;
    TTradeResultFrame5Input frame5Input_;
    TTradeResultFrame6Input frame6Input_;
    
    int64_t tradeId_ = 0;
};

/**
 * Data-Maintenance Transaction
 * Performs database maintenance operations
 */
class DataMaintenanceTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::DATA_MAINTENANCE; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    bool executeFrame1(ODBCConnection& conn, SQLHSTMT hstmt);
    
    TDataMaintenanceFrame1Input frame1Input_;
    
    int64_t accountId_ = 0;
    int64_t companyId_ = 0;
    std::string tableName_;
};

/**
 * Trade-Cleanup Transaction
 * Cleans up submitted but not completed trades
 */
class TradeCleanupTransaction : public TPCETransaction {
public:
    TPCETransactionType getType() const override { return TPCETransactionType::TRADE_CLEANUP; }
    TransactionResult execute(ODBCConnection& conn) override;
    void generateInput(int64_t customerId, int scaleFactor) override;
    
private:
    int64_t startTradeId_ = 0;
};

} // namespace tpcesim
