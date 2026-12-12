#pragma once

#include "odbc_helper.h"
#include <msodbcsql.h>
#include "TableRows.h"
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace tpcesimbuild {

struct EgenColumnBinding {
    std::string name;
    void* source = nullptr;
    int type = 0;
    int length = 0;
    bool nullable = false;
    size_t capacity = 0;
    std::unique_ptr<unsigned char[]> text;
    SQL_TIMESTAMP_STRUCT timestamp{};
    DBDATETIME legacyTimestamp{};

    void prepare() {
        if (text) {
            const char* value = static_cast<const char*>(source);
            const void* end = std::memchr(value, '\0', capacity);
            if (!end) throw std::runtime_error("Unterminated EGen field " + name);
            const auto size = static_cast<const char*>(end) - value;
            const std::int64_t indicator = nullable && size == 0 ? SQL_NULL_DATA : size;
            std::memcpy(text.get(), &indicator, sizeof(indicator));
            std::memcpy(text.get() + sizeof(indicator), value, size);
        } else if (type == SQLDATETIME) {
            auto& value = *static_cast<TPCE::CDateTime*>(source);
            // Match EGen's ODBC loader representation, avoiding a lossy datetime2
            // conversion that can produce SQLSTATE 22008 for fractional seconds.
            legacyTimestamp.dtdays = value.DayNo() - TPCE::CDateTime::YMDtoDayno(1900, 1, 1);
            legacyTimestamp.dttime = value.MSec() * 3 / 10;
        } else if (type == SQLDATETIME2N) {
            TPCE::TIMESTAMP_STRUCT value{};
            static_cast<TPCE::CDateTime*>(source)->GetTimeStamp(&value);
            timestamp.year = value.year;
            timestamp.month = value.month;
            timestamp.day = value.day;
            timestamp.hour = value.hour;
            timestamp.minute = value.minute;
            timestamp.second = value.second;
            timestamp.fraction = value.fraction;
        }
    }

    void* data() {
        if (text) return text.get();
        if (type == SQLDATETIME) return &legacyTimestamp;
        if (type == SQLDATETIME2N) return &timestamp;
        return source;
    }

    int prefixLength() const { return text ? sizeof(std::int64_t) : 0; }
};

template<class T>
EgenColumnBinding egenField(const char* name, T& value) {
    EgenColumnBinding column;
    column.name = name;
    column.source = &value;
    column.length = sizeof(T);
    if constexpr (std::is_same_v<T, TPCE::CDateTime>) {
        column.type = SQLDATETIME2N;
        column.length = sizeof(SQL_TIMESTAMP_STRUCT);
    } else if constexpr (std::is_same_v<T, bool>) {
        column.type = SQLBIT;
    } else if constexpr (std::is_same_v<T, float>) {
        column.type = SQLFLT4;
    } else if constexpr (std::is_same_v<T, double>) {
        column.type = SQLFLT8;
    } else {
        static_assert(std::is_integral_v<T>, "Unsupported EGen field type");
        column.type = sizeof(T) == 8 ? SQLINT8 : sizeof(T) == 4 ? SQLINT4 :
                      sizeof(T) == 2 ? SQLINT2 : SQLINT1;
    }
    return column;
}

template<size_t N>
EgenColumnBinding egenField(const char* name, char (&value)[N], bool nullable = false) {
    EgenColumnBinding column;
    column.name = name;
    column.source = value;
    column.type = SQLVARCHAR;
    column.length = SQL_VARLEN_DATA;
    column.nullable = nullable;
    column.capacity = N;
    column.text = std::make_unique<unsigned char[]>(sizeof(std::int64_t) + N);
    return column;
}

inline EgenColumnBinding egenCharacter(const char* name, char& value) {
    auto column = egenField(name, value);
    column.type = SQLCHARACTER;
    return column;
}

inline EgenColumnBinding egenLegacyDateTime(const char* name, TPCE::CDateTime& value) {
    auto column = egenField(name, value);
    column.type = SQLDATETIME;
    column.length = sizeof(DBDATETIME);
    return column;
}

template<class... Columns>
std::vector<EgenColumnBinding> egenColumns(Columns&&... columns) {
    std::vector<EgenColumnBinding> result;
    result.reserve(sizeof...(columns));
    (result.push_back(std::move(columns)), ...);
    return result;
}

// The order is the database schema order, not a byte-layout assumption about kit rows.
#define F(member) egenField(#member, row.member)
#define N(member) egenField(#member, row.member, true)
#define D(member) egenLegacyDateTime(#member, row.member)
#define ROW(type, ...) \
inline std::vector<EgenColumnBinding> egenBindings(TPCE::type& row) { \
    return egenColumns(__VA_ARGS__); \
}

ROW(ACCOUNT_PERMISSION_ROW, F(AP_CA_ID), F(AP_ACL), F(AP_TAX_ID), F(AP_L_NAME), F(AP_F_NAME))
ROW(ADDRESS_ROW, F(AD_ID), N(AD_LINE1), N(AD_LINE2), F(AD_ZC_CODE), N(AD_CTRY))
ROW(BROKER_ROW, F(B_ID), F(B_ST_ID), F(B_NAME), F(B_NUM_TRADES), F(B_COMM_TOTAL))
ROW(CASH_TRANSACTION_ROW, F(CT_T_ID), D(CT_DTS), F(CT_AMT), N(CT_NAME))
ROW(CHARGE_ROW, F(CH_TT_ID), F(CH_C_TIER), F(CH_CHRG))
ROW(COMMISSION_RATE_ROW, F(CR_C_TIER), F(CR_TT_ID), F(CR_EX_ID), F(CR_FROM_QTY), F(CR_TO_QTY), F(CR_RATE))
ROW(COMPANY_ROW, F(CO_ID), F(CO_ST_ID), F(CO_NAME), F(CO_IN_ID), N(CO_SP_RATE), F(CO_CEO), F(CO_AD_ID), F(CO_DESC), F(CO_OPEN_DATE))
ROW(COMPANY_COMPETITOR_ROW, F(CP_CO_ID), F(CP_COMP_CO_ID), F(CP_IN_ID))
ROW(CUSTOMER_ROW, F(C_ID), F(C_TAX_ID), F(C_ST_ID), F(C_L_NAME), F(C_F_NAME),
    N(C_M_NAME), egenCharacter("C_GNDR", row.C_GNDR), F(C_TIER), F(C_DOB), F(C_AD_ID),
    N(C_CTRY_1), N(C_AREA_1), N(C_LOCAL_1), N(C_EXT_1), N(C_CTRY_2), N(C_AREA_2),
    N(C_LOCAL_2), N(C_EXT_2), N(C_CTRY_3), N(C_AREA_3), N(C_LOCAL_3), N(C_EXT_3), N(C_EMAIL_1), N(C_EMAIL_2))
ROW(CUSTOMER_ACCOUNT_ROW, F(CA_ID), F(CA_B_ID), F(CA_C_ID), N(CA_NAME), F(CA_TAX_ST), F(CA_BAL))
ROW(CUSTOMER_TAXRATE_ROW, F(CX_TX_ID), F(CX_C_ID))
ROW(DAILY_MARKET_ROW, F(DM_DATE), F(DM_S_SYMB), F(DM_CLOSE), F(DM_HIGH), F(DM_LOW), F(DM_VOL))
ROW(EXCHANGE_ROW, F(EX_ID), F(EX_NAME), F(EX_NUM_SYMB), F(EX_OPEN), F(EX_CLOSE), N(EX_DESC), F(EX_AD_ID))
ROW(FINANCIAL_ROW, F(FI_CO_ID), F(FI_YEAR), F(FI_QTR), F(FI_QTR_START_DATE), F(FI_REVENUE), F(FI_NET_EARN),
    F(FI_BASIC_EPS), F(FI_DILUT_EPS), F(FI_MARGIN), F(FI_INVENTORY), F(FI_ASSETS), F(FI_LIABILITY), F(FI_OUT_BASIC), F(FI_OUT_DILUT))
ROW(HOLDING_ROW, F(H_T_ID), F(H_CA_ID), F(H_S_SYMB), D(H_DTS), F(H_PRICE), F(H_QTY))
ROW(HOLDING_HISTORY_ROW, F(HH_H_T_ID), F(HH_T_ID), F(HH_BEFORE_QTY), F(HH_AFTER_QTY))
ROW(HOLDING_SUMMARY_ROW, F(HS_CA_ID), F(HS_S_SYMB), F(HS_QTY))
ROW(INDUSTRY_ROW, F(IN_ID), F(IN_NAME), F(IN_SC_ID))
ROW(LAST_TRADE_ROW, F(LT_S_SYMB), D(LT_DTS), F(LT_PRICE), F(LT_OPEN_PRICE), F(LT_VOL))
ROW(NEWS_ITEM_ROW, F(NI_ID), F(NI_HEADLINE), F(NI_SUMMARY), F(NI_ITEM), D(NI_DTS), F(NI_SOURCE), N(NI_AUTHOR))
ROW(NEWS_XREF_ROW, F(NX_NI_ID), F(NX_CO_ID))
ROW(SECTOR_ROW, F(SC_ID), F(SC_NAME))
ROW(SECURITY_ROW, F(S_SYMB), F(S_ISSUE), F(S_ST_ID), F(S_NAME), F(S_EX_ID), F(S_CO_ID), F(S_NUM_OUT),
    F(S_START_DATE), F(S_EXCH_DATE), F(S_PE), F(S_52WK_HIGH), F(S_52WK_HIGH_DATE), F(S_52WK_LOW),
    F(S_52WK_LOW_DATE), F(S_DIVIDEND), F(S_YIELD))
ROW(SETTLEMENT_ROW, F(SE_T_ID), F(SE_CASH_TYPE), F(SE_CASH_DUE_DATE), F(SE_AMT))
ROW(STATUS_TYPE_ROW, F(ST_ID), F(ST_NAME))
ROW(TAX_RATE_ROW, F(TX_ID), F(TX_NAME), F(TX_RATE))
ROW(TRADE_ROW, F(T_ID), D(T_DTS), F(T_ST_ID), F(T_TT_ID), F(T_IS_CASH), F(T_S_SYMB),
    F(T_QTY), F(T_BID_PRICE), F(T_CA_ID), F(T_EXEC_NAME), F(T_TRADE_PRICE), F(T_CHRG), F(T_COMM), F(T_TAX), F(T_LIFO))
ROW(TRADE_HISTORY_ROW, F(TH_T_ID), D(TH_DTS), F(TH_ST_ID))
ROW(TRADE_REQUEST_ROW, F(TR_T_ID), F(TR_TT_ID), F(TR_S_SYMB), F(TR_QTY), F(TR_BID_PRICE), F(TR_B_ID))
ROW(TRADE_TYPE_ROW, F(TT_ID), F(TT_NAME), F(TT_IS_SELL), F(TT_IS_MRKT))
ROW(WATCH_ITEM_ROW, F(WI_WL_ID), F(WI_S_SYMB))
ROW(WATCH_LIST_ROW, F(WL_ID), F(WL_C_ID))
ROW(ZIP_CODE_ROW, F(ZC_CODE), F(ZC_TOWN), F(ZC_DIV))

#undef ROW
#undef N
#undef D
#undef F

} // namespace tpcesimbuild
