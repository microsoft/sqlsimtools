#pragma once

#include <string>
#include <vector>

namespace tpcesimbuild {

/**
 * TPC-E Database Schema Definition
 * Based on TPC-E v1.14.0 specification
 * 34 tables organized into logical groups (includes DM_Audit_Table for admin transactions)
 */
class TPCETables {
public:
    // Get all table creation DDL statements
    static std::vector<std::string> getTableDDL();
    
    // Get index creation statements
    static std::vector<std::string> getIndexDDL();
    
    // Get foreign key constraint statements
    static std::vector<std::string> getForeignKeyDDL();
    
    // Get individual table groups
    static std::vector<std::string> getCustomerTables();
    static std::vector<std::string> getBrokerTables();
    static std::vector<std::string> getMarketTables();
    static std::vector<std::string> getDimensionTables();
    
    // Table names for reference
    static const std::vector<std::string> ALL_TABLES;
    
private:
    // Customer-related tables
    static std::string createAccountPermission();
    static std::string createCustomer();
    static std::string createCustomerAccount();
    static std::string createCustomerTaxrate();
    static std::string createHolding();
    static std::string createHoldingHistory();
    static std::string createHoldingSummary();
    static std::string createWatchItem();
    static std::string createWatchList();
    
    // Broker-related tables
    static std::string createBroker();
    static std::string createCashTransaction();
    static std::string createCharge();
    static std::string createCommissionRate();
    static std::string createSettlement();
    static std::string createTrade();
    static std::string createTradeHistory();
    static std::string createTradeRequest();
    static std::string createTradeType();
    
    // Market/Security tables
    static std::string createCompany();
    static std::string createCompanyCompetitor();
    static std::string createDailyMarket();
    static std::string createExchange();
    static std::string createFinancial();
    static std::string createIndustry();
    static std::string createLastTrade();
    static std::string createNewsItem();
    static std::string createNewsXRef();
    static std::string createSector();
    static std::string createSecurity();
    
    // Dimension/Reference tables
    static std::string createAddress();
    static std::string createStatusType();
    static std::string createTaxrate();
    static std::string createZipCode();
    
    // Utility tables (for administrative transactions)
    static std::string createDMAuditTable();
};

} // namespace tpcesimbuild
