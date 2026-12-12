#include "tpce_tables.h"

namespace tpcesimbuild {

// Table names in dependency order
const std::vector<std::string> TPCETables::ALL_TABLES = {
    // Dimension/Reference tables (no dependencies)
    "STATUS_TYPE", "TAXRATE", "ZIP_CODE", "ADDRESS",
    "EXCHANGE", "SECTOR", "INDUSTRY",
    "TRADE_TYPE", "CHARGE",
    
    // Company/Security tables
    "COMPANY", "COMPANY_COMPETITOR", "SECURITY",
    "DAILY_MARKET", "FINANCIAL", "LAST_TRADE", "NEWS_ITEM", "NEWS_XREF",
    
    // Customer tables
    "CUSTOMER", "CUSTOMER_TAXRATE", "ACCOUNT_PERMISSION",
    "CUSTOMER_ACCOUNT", "WATCH_LIST", "WATCH_ITEM",
    
    // Broker/Trading tables
    "BROKER", "COMMISSION_RATE",
    "TRADE", "TRADE_HISTORY", "SETTLEMENT", "CASH_TRANSACTION",
    "HOLDING", "HOLDING_HISTORY", "HOLDING_SUMMARY",
    "TRADE_REQUEST",
    
    // Utility tables (for administrative transactions)
    "DM_AUDIT_TABLE"
};

std::vector<std::string> TPCETables::getTableDDL() {
    std::vector<std::string> ddl;
    
    // Add all table creation statements in order matching ALL_TABLES
    ddl.push_back(createStatusType());      // STATUS_TYPE
    ddl.push_back(createTaxrate());         // TAXRATE
    ddl.push_back(createZipCode());         // ZIP_CODE
    ddl.push_back(createAddress());         // ADDRESS
    ddl.push_back(createExchange());        // EXCHANGE
    ddl.push_back(createSector());          // SECTOR
    ddl.push_back(createIndustry());        // INDUSTRY
    ddl.push_back(createTradeType());       // TRADE_TYPE
    ddl.push_back(createCharge());          // CHARGE
    ddl.push_back(createCompany());         // COMPANY
    ddl.push_back(createCompanyCompetitor()); // COMPANY_COMPETITOR
    ddl.push_back(createSecurity());        // SECURITY
    ddl.push_back(createDailyMarket());     // DAILY_MARKET
    ddl.push_back(createFinancial());       // FINANCIAL
    ddl.push_back(createLastTrade());       // LAST_TRADE
    ddl.push_back(createNewsItem());        // NEWS_ITEM
    ddl.push_back(createNewsXRef());        // NEWS_XREF
    ddl.push_back(createCustomer());        // CUSTOMER
    ddl.push_back(createCustomerTaxrate()); // CUSTOMER_TAXRATE
    ddl.push_back(createAccountPermission()); // ACCOUNT_PERMISSION
    ddl.push_back(createCustomerAccount()); // CUSTOMER_ACCOUNT
    ddl.push_back(createWatchList());       // WATCH_LIST
    ddl.push_back(createWatchItem());       // WATCH_ITEM
    ddl.push_back(createBroker());          // BROKER
    ddl.push_back(createCommissionRate());  // COMMISSION_RATE
    ddl.push_back(createTrade());           // TRADE
    ddl.push_back(createTradeHistory());    // TRADE_HISTORY
    ddl.push_back(createSettlement());      // SETTLEMENT
    ddl.push_back(createCashTransaction()); // CASH_TRANSACTION
    ddl.push_back(createHolding());         // HOLDING
    ddl.push_back(createHoldingHistory());  // HOLDING_HISTORY
    ddl.push_back(createHoldingSummary());  // HOLDING_SUMMARY
    ddl.push_back(createTradeRequest());    // TRADE_REQUEST
    
    // Utility tables (for administrative transactions)
    ddl.push_back(createDMAuditTable());    // DM_AUDIT_TABLE
    
    return ddl;
}

// Dimension/Reference Tables

std::string TPCETables::createStatusType() {
    return R"(
CREATE TABLE STATUS_TYPE (
    ST_ID CHAR(4) NOT NULL,
    ST_NAME CHAR(10) NOT NULL,
    PRIMARY KEY (ST_ID)
)
)";
}

std::string TPCETables::createTradeType() {
    return R"(
CREATE TABLE TRADE_TYPE (
    TT_ID CHAR(3) NOT NULL,
    TT_NAME CHAR(12) NOT NULL,
    TT_IS_SELL BIT NOT NULL,
    TT_IS_MRKT BIT NOT NULL,
    PRIMARY KEY (TT_ID),
    CONSTRAINT CK_TRADE_TYPE_IS_SELL CHECK (TT_IS_SELL IN (0, 1)),
    CONSTRAINT CK_TRADE_TYPE_IS_MRKT CHECK (TT_IS_MRKT IN (0, 1))
)
)";
}

std::string TPCETables::createTaxrate() {
    return R"(
CREATE TABLE TAXRATE (
    TX_ID CHAR(4) NOT NULL,
    TX_NAME VARCHAR(50) NOT NULL,
    TX_RATE DECIMAL(6,5) NOT NULL CHECK (TX_RATE >= 0),
    PRIMARY KEY (TX_ID)
)
)";
}

std::string TPCETables::createZipCode() {
    return R"(
CREATE TABLE ZIP_CODE (
    ZC_CODE CHAR(12) NOT NULL,
    ZC_TOWN VARCHAR(80) NOT NULL,
    ZC_DIV VARCHAR(80) NOT NULL,
    PRIMARY KEY (ZC_CODE)
)
)";
}

std::string TPCETables::createAddress() {
    return R"(
CREATE TABLE ADDRESS (
    AD_ID BIGINT NOT NULL,
    AD_LINE1 VARCHAR(80),
    AD_LINE2 VARCHAR(80),
    AD_ZC_CODE CHAR(12) NOT NULL,
    AD_CTRY VARCHAR(80),
    PRIMARY KEY (AD_ID)
)
)";
}

std::string TPCETables::createExchange() {
    return R"(
CREATE TABLE EXCHANGE (
    EX_ID CHAR(6) NOT NULL,
    EX_NAME VARCHAR(100) NOT NULL,
    EX_NUM_SYMB INT NOT NULL,
    EX_OPEN INT NOT NULL,
    EX_CLOSE INT NOT NULL,
    EX_DESC VARCHAR(150),
    EX_AD_ID BIGINT NOT NULL,
    PRIMARY KEY (EX_ID)
)
)";
}

std::string TPCETables::createSector() {
    return R"(
CREATE TABLE SECTOR (
    SC_ID CHAR(2) NOT NULL,
    SC_NAME VARCHAR(30) NOT NULL,
    PRIMARY KEY (SC_ID)
)
)";
}

std::string TPCETables::createIndustry() {
    return R"(
CREATE TABLE INDUSTRY (
    IN_ID CHAR(2) NOT NULL,
    IN_NAME VARCHAR(50) NOT NULL,
    IN_SC_ID CHAR(2) NOT NULL,
    PRIMARY KEY (IN_ID)
)
)";
}

std::string TPCETables::createCharge() {
    return R"(
CREATE TABLE CHARGE (
    CH_TT_ID CHAR(3) NOT NULL,
    CH_C_TIER SMALLINT NOT NULL,
    CH_CHRG DECIMAL(10,2) NOT NULL,
    PRIMARY KEY (CH_TT_ID, CH_C_TIER),
    CONSTRAINT CK_CH_CHRG CHECK (CH_CHRG >= 0),
    CONSTRAINT CK_CH_C_TIER CHECK (CH_C_TIER IN (1, 2, 3))
)
)";
}

// Company/Security Tables

std::string TPCETables::createCompany() {
    return R"(
CREATE TABLE COMPANY (
    CO_ID BIGINT NOT NULL,
    CO_ST_ID CHAR(4) NOT NULL,
    CO_NAME VARCHAR(60) NOT NULL,
    CO_IN_ID CHAR(2) NOT NULL,
    CO_SP_RATE CHAR(4),
    CO_CEO VARCHAR(46) NOT NULL,
    CO_AD_ID BIGINT NOT NULL,
    CO_DESC VARCHAR(150) NOT NULL,
    CO_OPEN_DATE DATE NOT NULL,
    PRIMARY KEY (CO_ID)
)
)";
}

std::string TPCETables::createCompanyCompetitor() {
    return R"(
CREATE TABLE COMPANY_COMPETITOR (
    CP_CO_ID BIGINT NOT NULL,
    CP_COMP_CO_ID BIGINT NOT NULL,
    CP_IN_ID CHAR(2) NOT NULL,
    PRIMARY KEY (CP_CO_ID, CP_COMP_CO_ID, CP_IN_ID)
)
)";
}

std::string TPCETables::createSecurity() {
    return R"(
CREATE TABLE SECURITY (
    S_SYMB CHAR(15) NOT NULL,
    S_ISSUE CHAR(6) NOT NULL,
    S_ST_ID CHAR(4) NOT NULL,
    S_NAME VARCHAR(70) NOT NULL,
    S_EX_ID CHAR(6) NOT NULL,
    S_CO_ID BIGINT NOT NULL,
    S_NUM_OUT BIGINT NOT NULL,
    S_START_DATE DATE NOT NULL,
    S_EXCH_DATE DATE NOT NULL,
    S_PE DECIMAL(10,2) NOT NULL,
    S_52WK_HIGH DECIMAL(8,2) NOT NULL,
    S_52WK_HIGH_DATE DATE NOT NULL,
    S_52WK_LOW DECIMAL(8,2) NOT NULL,
    S_52WK_LOW_DATE DATE NOT NULL,
    S_DIVIDEND DECIMAL(10,2) NOT NULL,
    S_YIELD DECIMAL(5,2) NOT NULL,
    PRIMARY KEY (S_SYMB)
)
)";
}

std::string TPCETables::createDailyMarket() {
    return R"(
CREATE TABLE DAILY_MARKET (
    DM_DATE DATE NOT NULL,
    DM_S_SYMB CHAR(15) NOT NULL,
    DM_CLOSE DECIMAL(8,2) NOT NULL,
    DM_HIGH DECIMAL(8,2) NOT NULL,
    DM_LOW DECIMAL(8,2) NOT NULL,
    DM_VOL BIGINT NOT NULL,
    PRIMARY KEY (DM_DATE, DM_S_SYMB)
)
)";
}

std::string TPCETables::createFinancial() {
    return R"(
CREATE TABLE FINANCIAL (
    FI_CO_ID BIGINT NOT NULL,
    FI_YEAR INT NOT NULL,
    FI_QTR SMALLINT NOT NULL,
    FI_QTR_START_DATE DATE NOT NULL,
    FI_REVENUE DECIMAL(15,2) NOT NULL,
    FI_NET_EARN DECIMAL(15,2) NOT NULL,
    FI_BASIC_EPS DECIMAL(10,2) NOT NULL,
    FI_DILUT_EPS DECIMAL(10,2) NOT NULL,
    FI_MARGIN DECIMAL(10,2) NOT NULL,
    FI_INVENTORY DECIMAL(15,2) NOT NULL,
    FI_ASSETS DECIMAL(15,2) NOT NULL,
    FI_LIABILITY DECIMAL(15,2) NOT NULL,
    FI_OUT_BASIC BIGINT NOT NULL,
    FI_OUT_DILUT BIGINT NOT NULL,
    PRIMARY KEY (FI_CO_ID, FI_YEAR, FI_QTR),
    CONSTRAINT CK_FINANCIAL_QTR CHECK (FI_QTR IN (1, 2, 3, 4))
)
)";
}

std::string TPCETables::createLastTrade() {
    return R"(
CREATE TABLE LAST_TRADE (
    LT_S_SYMB CHAR(15) NOT NULL,
    LT_DTS DATETIME NOT NULL,
    LT_PRICE DECIMAL(8,2) NOT NULL,
    LT_OPEN_PRICE DECIMAL(8,2) NOT NULL,
    LT_VOL BIGINT,
    PRIMARY KEY (LT_S_SYMB)
)
)";
}

std::string TPCETables::createNewsItem() {
    return R"(
CREATE TABLE NEWS_ITEM (
    NI_ID BIGINT NOT NULL,
    NI_HEADLINE VARCHAR(80) NOT NULL,
    NI_SUMMARY VARCHAR(255) NOT NULL,
    NI_ITEM VARCHAR(MAX) NOT NULL,
    NI_DTS DATETIME NOT NULL,
    NI_SOURCE VARCHAR(30) NOT NULL,
    NI_AUTHOR VARCHAR(30),
    PRIMARY KEY (NI_ID)
)
)";
}

std::string TPCETables::createNewsXRef() {
    return R"(
CREATE TABLE NEWS_XREF (
    NX_NI_ID BIGINT NOT NULL,
    NX_CO_ID BIGINT NOT NULL,
    PRIMARY KEY (NX_NI_ID, NX_CO_ID)
)
)";
}

// Customer Tables

std::string TPCETables::createCustomer() {
    return R"(
CREATE TABLE CUSTOMER (
    C_ID BIGINT NOT NULL,
    C_TAX_ID VARCHAR(20) NOT NULL,
    C_ST_ID CHAR(4) NOT NULL,
    C_L_NAME VARCHAR(25) NOT NULL,
    C_F_NAME VARCHAR(20) NOT NULL,
    C_M_NAME CHAR(1),
    C_GNDR CHAR(1),
    C_TIER SMALLINT NOT NULL,
    C_DOB DATE NOT NULL,
    C_AD_ID BIGINT NOT NULL,
    C_CTRY_1 VARCHAR(3),
    C_AREA_1 VARCHAR(3),
    C_LOCAL_1 VARCHAR(10),
    C_EXT_1 VARCHAR(5),
    C_CTRY_2 VARCHAR(3),
    C_AREA_2 VARCHAR(3),
    C_LOCAL_2 VARCHAR(10),
    C_EXT_2 VARCHAR(5),
    C_CTRY_3 VARCHAR(3),
    C_AREA_3 VARCHAR(3),
    C_LOCAL_3 VARCHAR(10),
    C_EXT_3 VARCHAR(5),
    C_EMAIL_1 VARCHAR(50),
    C_EMAIL_2 VARCHAR(50),
    PRIMARY KEY (C_ID),
    CONSTRAINT CK_C_TIER CHECK (C_TIER IN (1, 2, 3)),
    CONSTRAINT CK_C_GNDR CHECK (C_GNDR IN ('M', 'F'))
)
)";
}

std::string TPCETables::createCustomerTaxrate() {
    return R"(
CREATE TABLE CUSTOMER_TAXRATE (
    CX_TX_ID CHAR(4) NOT NULL,
    CX_C_ID BIGINT NOT NULL,
    PRIMARY KEY (CX_TX_ID, CX_C_ID)
)
)";
}

std::string TPCETables::createAccountPermission() {
    return R"(
CREATE TABLE ACCOUNT_PERMISSION (
    AP_CA_ID BIGINT NOT NULL,
    AP_ACL CHAR(4) NOT NULL,
    AP_TAX_ID VARCHAR(20) NOT NULL,
    AP_L_NAME VARCHAR(25) NOT NULL,
    AP_F_NAME VARCHAR(20) NOT NULL,
    PRIMARY KEY (AP_CA_ID, AP_TAX_ID)
)
)";
}

std::string TPCETables::createCustomerAccount() {
    return R"(
CREATE TABLE CUSTOMER_ACCOUNT (
    CA_ID BIGINT NOT NULL,
    CA_B_ID BIGINT NOT NULL,
    CA_C_ID BIGINT NOT NULL,
    CA_NAME VARCHAR(50),
    CA_TAX_ST SMALLINT NOT NULL,
    CA_BAL DECIMAL(12,2) NOT NULL,
    PRIMARY KEY (CA_ID),
    CONSTRAINT CK_CA_TAX_ST CHECK (CA_TAX_ST IN (0, 1, 2))
)
)";
}

std::string TPCETables::createWatchList() {
    return R"(
CREATE TABLE WATCH_LIST (
    WL_ID BIGINT NOT NULL,
    WL_C_ID BIGINT NOT NULL,
    PRIMARY KEY (WL_ID)
)
)";
}

std::string TPCETables::createWatchItem() {
    return R"(
CREATE TABLE WATCH_ITEM (
    WI_WL_ID BIGINT NOT NULL,
    WI_S_SYMB CHAR(15) NOT NULL,
    PRIMARY KEY (WI_WL_ID, WI_S_SYMB)
)
)";
}

// Broker/Trading Tables

std::string TPCETables::createBroker() {
    return R"(
CREATE TABLE BROKER (
    B_ID BIGINT NOT NULL,
    B_ST_ID CHAR(4) NOT NULL,
    B_NAME VARCHAR(49) NOT NULL,
    B_NUM_TRADES INT NOT NULL,
    B_COMM_TOTAL DECIMAL(12,2) NOT NULL,
    PRIMARY KEY (B_ID)
)
)";
}

std::string TPCETables::createCommissionRate() {
    return R"(
CREATE TABLE COMMISSION_RATE (
    CR_C_TIER SMALLINT NOT NULL,
    CR_TT_ID CHAR(3) NOT NULL,
    CR_EX_ID CHAR(6) NOT NULL,
    CR_FROM_QTY INT NOT NULL,
    CR_TO_QTY INT NOT NULL,
    CR_RATE DECIMAL(5,2) NOT NULL,
    PRIMARY KEY (CR_C_TIER, CR_TT_ID, CR_EX_ID, CR_FROM_QTY),
    CONSTRAINT CK_CR_C_TIER CHECK (CR_C_TIER IN (1, 2, 3)),
    CONSTRAINT CK_CR_FROM_QTY CHECK (CR_FROM_QTY >= 0),
    CONSTRAINT CK_CR_TO_QTY CHECK (CR_TO_QTY > CR_FROM_QTY),
    CONSTRAINT CK_CR_RATE CHECK (CR_RATE >= 0)
)
)";
}

std::string TPCETables::createTrade() {
    return R"(
CREATE TABLE TRADE (
    T_ID BIGINT NOT NULL,
    T_DTS DATETIME NOT NULL,
    T_ST_ID CHAR(4) NOT NULL,
    T_TT_ID CHAR(3) NOT NULL,
    T_IS_CASH BIT NOT NULL,
    T_S_SYMB CHAR(15) NOT NULL,
    T_QTY INT NOT NULL,
    T_BID_PRICE DECIMAL(8,2) NOT NULL,
    T_CA_ID BIGINT NOT NULL,
    T_EXEC_NAME VARCHAR(49) NOT NULL,
    T_TRADE_PRICE DECIMAL(8,2),
    T_CHRG DECIMAL(10,2) NOT NULL,
    T_COMM DECIMAL(10,2) NOT NULL,
    T_TAX DECIMAL(10,2) NOT NULL,
    T_LIFO BIT NOT NULL,
    CONSTRAINT CK_T_IS_CASH CHECK (T_IS_CASH IN (0, 1)),
    CONSTRAINT CK_T_LIFO CHECK (T_LIFO IN (0, 1)),
    CONSTRAINT CK_T_BID_PRICE CHECK (T_BID_PRICE > 0),
    CONSTRAINT CK_T_TAX CHECK (T_TAX >= 0),
    CONSTRAINT CK_T_COMM CHECK (T_COMM >= 0),
    CONSTRAINT CK_T_CHRG CHECK (T_CHRG >= 0),
    CONSTRAINT CK_T_QTY CHECK (T_QTY > 0)
)
)";
}

std::string TPCETables::createTradeHistory() {
    return R"(
CREATE TABLE TRADE_HISTORY (
    TH_T_ID BIGINT NOT NULL,
    TH_DTS DATETIME NOT NULL,
    TH_ST_ID CHAR(4) NOT NULL,
    PRIMARY KEY (TH_T_ID, TH_ST_ID)
)
)";
}

std::string TPCETables::createSettlement() {
    return R"(
CREATE TABLE SETTLEMENT (
    SE_T_ID BIGINT NOT NULL,
    SE_CASH_TYPE VARCHAR(40) NOT NULL,
    SE_CASH_DUE_DATE DATE NOT NULL,
    SE_AMT DECIMAL(10,2) NOT NULL,
    PRIMARY KEY (SE_T_ID)
)
)";
}

std::string TPCETables::createCashTransaction() {
    return R"(
CREATE TABLE CASH_TRANSACTION (
    CT_T_ID BIGINT NOT NULL,
    CT_DTS DATETIME NOT NULL,
    CT_AMT DECIMAL(10,2) NOT NULL,
    CT_NAME VARCHAR(100),
    PRIMARY KEY (CT_T_ID)
)
)";
}

std::string TPCETables::createHolding() {
    return R"(
CREATE TABLE HOLDING (
    H_T_ID BIGINT NOT NULL,
    H_CA_ID BIGINT NOT NULL,
    H_S_SYMB CHAR(15) NOT NULL,
    H_DTS DATETIME NOT NULL,
    H_PRICE DECIMAL(8,2) NOT NULL CHECK (H_PRICE > 0),
    H_QTY INT NOT NULL,
    PRIMARY KEY (H_T_ID)
)
)";
}

std::string TPCETables::createHoldingHistory() {
    return R"(
CREATE TABLE HOLDING_HISTORY (
    HH_H_T_ID BIGINT NOT NULL,
    HH_T_ID BIGINT NOT NULL,
    HH_BEFORE_QTY INT NOT NULL,
    HH_AFTER_QTY INT NOT NULL,
    PRIMARY KEY (HH_H_T_ID, HH_T_ID)
)
)";
}

std::string TPCETables::createHoldingSummary() {
    return R"(
CREATE TABLE HOLDING_SUMMARY (
    HS_CA_ID BIGINT NOT NULL,
    HS_S_SYMB CHAR(15) NOT NULL,
    HS_QTY INT NOT NULL,
    PRIMARY KEY (HS_CA_ID, HS_S_SYMB)
)
)";
}

std::string TPCETables::createTradeRequest() {
    return R"(
CREATE TABLE TRADE_REQUEST (
    TR_T_ID BIGINT NOT NULL,
    TR_TT_ID CHAR(3) NOT NULL,
    TR_S_SYMB CHAR(15) NOT NULL,
    TR_QTY INT NOT NULL CHECK (TR_QTY > 0),
    TR_BID_PRICE DECIMAL(8,2) NOT NULL CHECK (TR_BID_PRICE > 0),
    TR_B_ID BIGINT NOT NULL,
    PRIMARY KEY (TR_T_ID)
)
)";
}

std::vector<std::string> TPCETables::getIndexDDL() {
    std::vector<std::string> indexes;
    
    // Key indexes for performance
    indexes.push_back("CREATE INDEX IX_TRADE_DTS ON TRADE(T_DTS)");
    indexes.push_back("CREATE INDEX IX_TRADE_SYMB ON TRADE(T_S_SYMB)");
    indexes.push_back("CREATE INDEX IX_TRADE_CA ON TRADE(T_CA_ID)");
    indexes.push_back("CREATE INDEX IX_HOLDING_CA ON HOLDING(H_CA_ID)");
    indexes.push_back("CREATE INDEX IX_HOLDING_SYMB ON HOLDING(H_S_SYMB)");
    indexes.push_back("CREATE INDEX IX_CUSTOMER_TAX ON CUSTOMER(C_TAX_ID)");
    indexes.push_back("CREATE INDEX IX_SECURITY_CO ON SECURITY(S_CO_ID)");
    indexes.push_back("CREATE INDEX IX_DAILY_MARKET_SYMB ON DAILY_MARKET(DM_S_SYMB)");
    
    return indexes;
}

std::vector<std::string> TPCETables::getForeignKeyDDL() {
    std::vector<std::string> fks;
    
    // Add foreign key constraints (subset for key relationships)
    fks.push_back("ALTER TABLE ADDRESS ADD CONSTRAINT FK_AD_ZC FOREIGN KEY (AD_ZC_CODE) REFERENCES ZIP_CODE(ZC_CODE)");
    fks.push_back("ALTER TABLE INDUSTRY ADD CONSTRAINT FK_IN_SC FOREIGN KEY (IN_SC_ID) REFERENCES SECTOR(SC_ID)");
    fks.push_back("ALTER TABLE COMPANY ADD CONSTRAINT FK_CO_IN FOREIGN KEY (CO_IN_ID) REFERENCES INDUSTRY(IN_ID)");
    fks.push_back("ALTER TABLE SECURITY ADD CONSTRAINT FK_S_CO FOREIGN KEY (S_CO_ID) REFERENCES COMPANY(CO_ID)");
    fks.push_back("ALTER TABLE SECURITY ADD CONSTRAINT FK_S_EX FOREIGN KEY (S_EX_ID) REFERENCES EXCHANGE(EX_ID)");
    fks.push_back("ALTER TABLE CUSTOMER ADD CONSTRAINT FK_C_AD FOREIGN KEY (C_AD_ID) REFERENCES ADDRESS(AD_ID)");
    fks.push_back("ALTER TABLE CUSTOMER_ACCOUNT ADD CONSTRAINT FK_CA_C FOREIGN KEY (CA_C_ID) REFERENCES CUSTOMER(C_ID)");
    fks.push_back("ALTER TABLE CUSTOMER_ACCOUNT ADD CONSTRAINT FK_CA_B FOREIGN KEY (CA_B_ID) REFERENCES BROKER(B_ID)");
    fks.push_back("ALTER TABLE TRADE ADD CONSTRAINT FK_T_S FOREIGN KEY (T_S_SYMB) REFERENCES SECURITY(S_SYMB)");
    fks.push_back("ALTER TABLE TRADE ADD CONSTRAINT FK_T_CA FOREIGN KEY (T_CA_ID) REFERENCES CUSTOMER_ACCOUNT(CA_ID)");
    fks.push_back("ALTER TABLE HOLDING ADD CONSTRAINT FK_H_T FOREIGN KEY (H_T_ID) REFERENCES TRADE(T_ID)");
    
    return fks;
}

std::string TPCETables::createDMAuditTable() {
    // DM_Audit_Table is required for Data-Maintenance administrative transactions
    // This table records audit information for data maintenance operations
    // Schema based on TPC-E specification and Lenovo/Microsoft reference implementation
    return R"(
CREATE TABLE DM_Audit_Table (
    Table_Name      VARCHAR(18),
    Cust_ID         BIGINT,
    Acct_ID         BIGINT,
    Company_ID      BIGINT,
    Day_of_Month    TINYINT,
    Symbol          VARCHAR(15),
    Tax_ID          CHAR(4),
    Vol_Increment   SMALLINT,
    TimeStamp       DATETIME
)
)";
}

} // namespace tpcesimbuild
