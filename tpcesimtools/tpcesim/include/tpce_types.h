#pragma once

#ifdef _WIN32
    #include <windows.h>
#endif

#include <sql.h>
#include <sqlext.h>

namespace tpcesim {

// =============================================================================
// TPC-E Type Definitions
// Based on TPC-E v1.14.0 specification
// =============================================================================

// TPC-E identifier type (64-bit integer)
typedef SQLBIGINT TIdent;

// String length constants from TPC-E spec
constexpr int cACL_len = 4;
constexpr int cAD_LINE_len = 80;
constexpr int cAREA_len = 3;
constexpr int cB_NAME_len = 49;
constexpr int cCA_NAME_len = 50;
constexpr int cCEO_NAME_len = 46;
constexpr int cCO_NAME_len = 60;
constexpr int cCTRY_len = 3;
constexpr int cDIV_len = 2;
constexpr int cEMAIL_len = 50;
constexpr int cEXEC_NAME_len = 49;
constexpr int cEXT_len = 5;
constexpr int cF_NAME_len = 25;
constexpr int cGNDR_len = 1;
constexpr int cIN_NAME_len = 50;
constexpr int cL_NAME_len = 25;
constexpr int cLOCAL_len = 10;
constexpr int cM_NAME_len = 1;
constexpr int cNEWS_len = 10000;
constexpr int cS_DESC_len = 150;
constexpr int cS_EX_ID_len = 6;
constexpr int cS_ISSUE_len = 6;
constexpr int cS_NAME_len = 70;
constexpr int cSC_NAME_len = 20;
constexpr int cSP_RATE_len = 4;
constexpr int cST_ID_len = 4;
constexpr int cST_NAME_len = 10;
constexpr int cSYMBOL_len = 15;
constexpr int cTAX_ID_len = 20;
constexpr int cTT_ID_len = 3;
constexpr int cZC_CODE_len = 12;
constexpr int cZC_TOWN_len = 80;
constexpr int cZC_DIV_len = 80;

// =============================================================================
// Market-Watch Transaction (1 frame)
// =============================================================================

struct TMarketWatchFrame1Input {
    TIdent acct_id;                          // Customer account ID (optional, 0 if not used)
    char industry_name[cIN_NAME_len + 1];    // Industry name (optional, empty if not used)
    TIdent starting_co_id;                   // Starting company ID (optional, 0 if not used)
    TIdent ending_co_id;                     // Ending company ID (optional, 0 if not used)
    TIdent c_id;                             // Customer ID (optional, 0 if not used)
    SQL_TIMESTAMP_STRUCT start_day;          // Start date for price comparison
};

struct TMarketWatchFrame1Output {
    double pct_change;                       // Percentage change in market cap
};

// =============================================================================
// Broker-Volume Transaction (1 frame)
// =============================================================================

struct TBrokerVolumeFrame1Input {
    char broker_list[cB_NAME_len * 40 + 1]; // List of broker names (comma-separated)
    char sector_name[cSC_NAME_len + 1];     // Sector name
};

struct TBrokerVolumeFrame1Output {
    char broker_name[cB_NAME_len + 1];
    double volume;
    // Note: This is a multi-row result set
    int list_len;                            // Number of rows returned
};

// =============================================================================
// Security-Detail Transaction (1 frame)
// =============================================================================

struct TSecurityDetailFrame1Input {
    TIdent max_rows_to_return;               // Maximum number of news items
    TIdent access_lob_flag;                  // Whether to access LOB data
    SQL_TIMESTAMP_STRUCT start_day;          // Start date for news
    char symbol[cSYMBOL_len + 1];            // Security symbol
};

struct TSecurityDetailFrame1Output {
    char s_name[cS_NAME_len + 1];
    char co_id[11];  // Company ID as string
    SQL_TIMESTAMP_STRUCT start_date;
    SQL_TIMESTAMP_STRUCT ex_date;
    double pe_ratio;
    double s52_wk_high;
    SQL_TIMESTAMP_STRUCT s52_wk_high_date;
    double s52_wk_low;
    SQL_TIMESTAMP_STRUCT s52_wk_low_date;
    double divid;
    double yield;
    // ... and more fields (news items, financial data)
};

// =============================================================================
// Trade-Status Transaction (1 frame)
// =============================================================================

struct TTradeStatusFrame1Input {
    TIdent acct_id;                          // Account ID
};

struct TTradeStatusFrame1Output {
    TIdent trade_id;
    SQL_TIMESTAMP_STRUCT trade_dts;
    char status_name[cST_NAME_len + 1];
    char type_name[12];  // Trade type name
    char symbol[cSYMBOL_len + 1];
    int trade_qty;
    char exec_name[cEXEC_NAME_len + 1];
    double charge;
    char s_name[cS_NAME_len + 1];
    char ex_name[100];  // Exchange name
    // Note: Multi-row result (up to 50 recent trades)
};

// =============================================================================
// Customer-Position Transaction (2 frames)
// =============================================================================

struct TCustomerPositionFrame1Input {
    TIdent cust_id;                          // Customer ID
    char tax_id[cTAX_ID_len + 1];           // Tax ID (alternative to cust_id)
};

struct TCustomerPositionFrame1Output {
    TIdent cust_id;
    char c_st_id[cST_ID_len + 1];
    char c_l_name[cL_NAME_len + 1];
    char c_f_name[cF_NAME_len + 1];
    char c_m_name[cM_NAME_len + 1];
    char c_gndr[cGNDR_len + 1];
    int c_tier;
    SQL_TIMESTAMP_STRUCT c_dob;
    TIdent c_ad_id;
    char c_ctry_1[cCTRY_len + 1];
    char c_area_1[cAREA_len + 1];
    char c_local_1[cLOCAL_len + 1];
    char c_ext_1[cEXT_len + 1];
    char c_ctry_2[cCTRY_len + 1];
    char c_area_2[cAREA_len + 1];
    char c_local_2[cLOCAL_len + 1];
    char c_ext_2[cEXT_len + 1];
    char c_ctry_3[cCTRY_len + 1];
    char c_area_3[cAREA_len + 1];
    char c_local_3[cLOCAL_len + 1];
    char c_ext_3[cEXT_len + 1];
    char c_email_1[cEMAIL_len + 1];
    char c_email_2[cEMAIL_len + 1];
    
    // Second result set: account information (array binding)
    int acct_len;                            // Number of accounts
    TIdent acct_id[10];                      // Account IDs (max 10)
    double cash_bal[10];                     // Cash balances
    double asset_total[10];                  // Asset totals
};

struct TCustomerPositionFrame2Input {
    TIdent acct_id;                          // Account ID from Frame 1
};

struct TCustomerPositionFrame2Output {
    SQL_TIMESTAMP_STRUCT hist_dts[10];       // Trade dates (max 10)
    int qty[10];                             // Quantities
    char symbol[10][cSYMBOL_len + 1];       // Symbols
    TIdent trade_id[10];                     // Trade IDs
    char trade_status[10][cST_ID_len + 1];  // Trade statuses
    int hist_len;                            // Number of history records
};

// =============================================================================
// Trade-Order Transaction (4 frames)
// =============================================================================

struct TTradeOrderFrame1Input {
    TIdent acct_id;                          // Account ID
};

struct TTradeOrderFrame1Output {
    TIdent broker_id;
    TIdent cust_id;
    char acct_name[cCA_NAME_len + 1];
    int tax_status;
    char cust_l_name[cL_NAME_len + 1];
    char cust_f_name[cF_NAME_len + 1];
    char tax_id[cTAX_ID_len + 1];
    int cust_tier;
    char broker_name[cB_NAME_len + 1];
    int num_found;                           // 0 or 1
};

struct TTradeOrderFrame2Input {
    TIdent acct_id;
    char exec_f_name[cF_NAME_len + 1];
    char exec_l_name[cL_NAME_len + 1];
    char exec_tax_id[cTAX_ID_len + 1];
};

struct TTradeOrderFrame2Output {
    char ap_acl[cACL_len + 1];              // Access control level
};

struct TTradeOrderFrame3Input {
    TIdent acct_id;
    TIdent cust_id;
    int cust_tier;
    int is_lifo;
    char issue[cS_ISSUE_len + 1];
    char st_pending_id[cST_ID_len + 1];
    char st_submitted_id[cST_ID_len + 1];
    int tax_status;
    int trade_qty;
    char trade_type_id[cTT_ID_len + 1];
    int type_is_margin;
    char co_name[cCO_NAME_len + 1];
    double requested_price;
    char symbol[cSYMBOL_len + 1];
};

struct TTradeOrderFrame3Output {
    char co_name[cCO_NAME_len + 1];
    double requested_price;
    char symbol[cSYMBOL_len + 1];
    double buy_value;
    double charge_amount;
    double comm_rate;
    double acct_assets;
    double market_price;
    char s_name[cS_NAME_len + 1];
    double sell_value;
    char status_id[cST_ID_len + 1];
    double tax_amount;
    int type_is_market;
    int type_is_sell;
};

struct TTradeOrderFrame4Input {
    TIdent acct_id;
    TIdent broker_id;
    double charge_amount;
    double comm_amount;
    char exec_name[cEXEC_NAME_len + 1];
    int is_cash;
    int is_lifo;
    double requested_price;
    char status_id[cST_ID_len + 1];
    char symbol[cSYMBOL_len + 1];
    int trade_qty;
    char trade_type_id[cTT_ID_len + 1];
    int type_is_market;
};

struct TTradeOrderFrame4Output {
    TIdent trade_id;                         // Generated trade ID
};

// =============================================================================
// Trade-Lookup Transaction (4 frames)
// =============================================================================

struct TTradeLookupFrame1Input {
    int max_trades;                          // Maximum trades (up to 20)
    TIdent trade_id[20];                     // Array of trade IDs
};

struct TTradeLookupFrame2Input {
    TIdent acct_id;                          // Account ID
    SQL_TIMESTAMP_STRUCT start_trade_dts;    // Start timestamp
    SQL_TIMESTAMP_STRUCT end_trade_dts;      // End timestamp
    int max_trades;                          // Maximum trades
};

struct TTradeLookupFrame3Input {
    char symbol[cSYMBOL_len + 1];            // Security symbol
    SQL_TIMESTAMP_STRUCT start_trade_dts;    // Start timestamp
    SQL_TIMESTAMP_STRUCT end_trade_dts;      // End timestamp
    int max_trades;                          // Maximum trades
    TIdent max_acct_id;                      // Maximum account ID
};

struct TTradeLookupFrame4Input {
    TIdent acct_id;                          // Account ID
    SQL_TIMESTAMP_STRUCT trade_dts;          // Trade timestamp
};

// =============================================================================
// Trade-Update Transaction (3 frames)
// =============================================================================

struct TTradeUpdateFrame1Input {
    int max_trades;                          // Maximum trades (up to 20)
    int max_updates;                         // Maximum updates
    TIdent trade_id[20];                     // Array of trade IDs
};

struct TTradeUpdateFrame2Input {
    TIdent acct_id;                          // Account ID
    SQL_TIMESTAMP_STRUCT start_trade_dts;    // Start timestamp
    SQL_TIMESTAMP_STRUCT end_trade_dts;      // End timestamp
    int max_trades;                          // Maximum trades
    int max_updates;                         // Maximum updates
};

struct TTradeUpdateFrame3Input {
    char symbol[cSYMBOL_len + 1];            // Security symbol
    SQL_TIMESTAMP_STRUCT start_trade_dts;    // Start timestamp
    SQL_TIMESTAMP_STRUCT end_trade_dts;      // End timestamp
    int max_trades;                          // Maximum trades
    int max_updates;                         // Maximum updates
};

// =============================================================================
// Trade-Result Transaction (6 frames)
// =============================================================================

struct TTradeResultFrame1Input {
    TIdent trade_id;                         // Trade ID
};

struct TTradeResultFrame2Input {
    TIdent trade_id;                         // Trade ID
    TIdent acct_id;                          // Account ID
    char symbol[cSYMBOL_len + 1];            // Security symbol
    int is_lifo;                             // LIFO flag
    double trade_price;                      // Trade price
    int trade_qty;                           // Trade quantity
    int type_is_sell;                        // Sell flag
    int hs_qty;                              // Holding summary quantity
};

struct TTradeResultFrame3Input {
    TIdent buy_value;                        // Buy value
    TIdent cust_id;                          // Customer ID
    TIdent sell_value;                       // Sell value
    TIdent trade_id;                         // Trade ID
};

struct TTradeResultFrame4Input {
    TIdent cust_id;                          // Customer ID
    char symbol[cSYMBOL_len + 1];            // Security symbol
    int trade_qty;                           // Trade quantity
    char type_id[cTT_ID_len + 1];            // Trade type ID
};

struct TTradeResultFrame5Input {
    TIdent broker_id;                        // Broker ID
    double comm_amount;                      // Commission amount
    char st_completed_id[cST_ID_len + 1];   // Completed status ID
    SQL_TIMESTAMP_STRUCT trade_dts;          // Trade timestamp
    TIdent trade_id;                         // Trade ID
    double trade_price;                      // Trade price
};

struct TTradeResultFrame6Input {
    TIdent acct_id;                          // Account ID
    SQL_TIMESTAMP_STRUCT due_date;           // Due date
    double se_amount;                        // Settlement amount
    SQL_TIMESTAMP_STRUCT trade_dts;          // Trade timestamp
    TIdent trade_id;                         // Trade ID
    int trade_is_cash;                       // Cash trade flag
    int trade_qty;                           // Trade quantity
    char type_name[15];                      // Trade type name
};

// =============================================================================
// Market-Feed Transaction (1 frame)
// =============================================================================

struct TMarketFeedFrame1Input {
    char st_submitted_id[cST_ID_len + 1];   // Submitted status
    char type_limit_buy[cTT_ID_len + 1];    // Limit buy type
    char type_limit_sell[cTT_ID_len + 1];   // Limit sell type
    char type_stop_loss[cTT_ID_len + 1];    // Stop loss type
    
    // Price quote arrays (up to 20)
    int qty[20];                             // Quantities
    double price[20];                        // Prices
    char symbol[20][cSYMBOL_len + 1];        // Symbols
    int num_quotes;                          // Number of quotes
};

// =============================================================================
// Data-Maintenance Transaction (1 frame)
// =============================================================================

struct TDataMaintenanceFrame1Input {
    TIdent acct_id;                          // Account ID
    TIdent c_id;                             // Customer ID
    TIdent co_id;                            // Company ID
    int day_of_month;                        // Day of month
    int vol_incr;                            // Volume increment
    char symbol[cSYMBOL_len + 1];            // Security symbol
    char table_name[20];                     // Table name
    char tx_id[5];                           // Tax ID
};

} // namespace tpcesim
