#include "egen_sql_adapter.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace tpcesim {
namespace {
std::string diagnostics(SQLHSTMT statement) {
    std::ostringstream text;
    SQLCHAR state[6], message[2048];
    SQLINTEGER native;
    SQLSMALLINT length;
    for (SQLSMALLINT i = 1; SQL_SUCCEEDED(SQLGetDiagRecA(SQL_HANDLE_STMT, statement, i,
             state, &native, message, sizeof(message), &length)); ++i)
        text << "[" << state << "] " << message << " (" << native << ") ";
    return text.str();
}
void check(SQLRETURN rc, SQLHSTMT statement, const char* operation) {
    if (!SQL_SUCCEEDED(rc))
        throw std::runtime_error(std::string(operation) + ": " + diagnostics(statement));
    if (rc == SQL_SUCCESS_WITH_INFO) {
        SQLCHAR state[6], message[2048];
        SQLINTEGER native;
        SQLSMALLINT length;
        for (SQLSMALLINT i = 1; SQL_SUCCEEDED(SQLGetDiagRecA(SQL_HANDLE_STMT, statement, i,
                 state, &native, message, sizeof(message), &length)); ++i) {
            if (state[0] != '0' || state[1] != '1' || (native != 0 && native != 8153))
                throw std::runtime_error(std::string(operation) + ": " + diagnostics(statement));
        }
    }
}
const std::string& cell(const EGenSqlRow& row, size_t index) {
    if (index >= row.size() || !row[index])
        throw std::runtime_error("EGen frame: missing or NULL required result column " + std::to_string(index + 1));
    return *row[index];
}
template<class T> void number(const EGenSqlRow& row, size_t index, T& value) {
    const auto& text = cell(row, index);
    std::istringstream input(text);
    input.imbue(std::locale::classic());
    if constexpr (std::is_integral_v<T>) {
        long long parsed;
        if (!(input >> parsed) || parsed < static_cast<long long>((std::numeric_limits<T>::min)()) ||
            parsed > static_cast<long long>((std::numeric_limits<T>::max)()))
            throw std::runtime_error("EGen frame: invalid integral result");
        value = static_cast<T>(parsed);
    } else {
        double parsed;
        if (!(input >> parsed) || !std::isfinite(parsed))
            throw std::runtime_error("EGen frame: invalid numeric result");
        value = static_cast<T>(parsed);
    }
    input >> std::ws;
    if (!input.eof()) throw std::runtime_error("EGen frame: trailing numeric result data");
}
template<size_t N> void string(const EGenSqlRow& row, size_t index, char (&value)[N]) {
    const auto& text = cell(row, index);
    if (text.size() >= N) throw std::runtime_error("EGen frame: string exceeds output capacity");
    std::memcpy(value, text.c_str(), text.size() + 1);
}
template<size_t N> void nullableString(const EGenSqlRow& row, size_t index, char (&value)[N]) {
    if (index >= row.size()) throw std::runtime_error("EGen frame: missing nullable result column");
    if (!row[index]) value[0] = '\0';
    else string(row, index, value);
}
void timestamp(const EGenSqlRow& row, size_t index, TPCE::TIMESTAMP_STRUCT& value) {
    int year, month, day, hour = 0, minute = 0;
    double seconds = 0;
    const auto& text = cell(row, index);
    int count = std::sscanf(text.c_str(), "%d-%d-%d %d:%d:%lf", &year, &month, &day, &hour, &minute, &seconds);
    if (count != 3 && count != 6) throw std::runtime_error("EGen frame: invalid SQL timestamp");
    value.year = static_cast<short>(year); value.month = static_cast<unsigned short>(month);
    value.day = static_cast<unsigned short>(day); value.hour = static_cast<unsigned short>(hour);
    value.minute = static_cast<unsigned short>(minute); value.second = static_cast<unsigned short>(seconds);
    value.fraction = static_cast<unsigned int>(std::llround((seconds - value.second) * 1000000000.0));
}
template<class T> std::string parameter(T value) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
    return output.str();
}
std::string parameter(const char* value) { return value; }
std::string parameter(const TPCE::TIMESTAMP_STRUCT& value) {
    std::ostringstream output;
    output << std::setfill('0') << std::setw(4) << value.year << '-' << std::setw(2) << value.month
           << '-' << std::setw(2) << value.day << ' ' << std::setw(2) << value.hour << ':'
           << std::setw(2) << value.minute << ':' << std::setw(2) << value.second << '.'
           << std::setw(3) << value.fraction / 1000000;
    return output.str();
}
const EGenSqlRow& one(const EGenSqlResults& results, size_t set, size_t columns) {
    if (set >= results.size() || results[set].columns != columns || results[set].rows.size() != 1)
        throw std::runtime_error("EGen frame: unexpected singleton result shape");
    return results[set].rows[0];
}
const EGenSqlResult& table(const EGenSqlResults& results, size_t set, size_t columns, size_t maximum) {
    if (set >= results.size() || results[set].columns != columns || results[set].rows.size() > maximum)
        throw std::runtime_error("EGen frame: unexpected table result shape");
    return results[set];
}
void countSets(const EGenSqlResults& results, size_t expected) {
    if (results.size() != expected) throw std::runtime_error("EGen frame: unexpected result-set count");
}
}

EGenSqlResults EGenOdbcSession::execute(const std::string& sql, const std::vector<std::string>& params) {
    struct Statement {
        ODBCConnection& connection;
        SQLHSTMT handle;
        ~Statement() { if (handle != SQL_NULL_HSTMT) connection.freeStatement(handle); }
    } statement{connection_, connection_.allocateStatement()};
    if (statement.handle == SQL_NULL_HSTMT)
        throw std::runtime_error("EGen ODBC allocate: " + connection_.getLastError());
    auto handle = statement.handle;
    SQLULEN timeout = 30;
    if (deadline_ != std::chrono::steady_clock::time_point::max()) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline_ - std::chrono::steady_clock::now()).count();
        if (remaining <= 0) throw std::runtime_error("MEE drain deadline expired before SQL operation");
        timeout = (std::min)(timeout, static_cast<SQLULEN>((remaining + 999) / 1000));
    }
    check(SQLSetStmtAttr(handle, SQL_ATTR_QUERY_TIMEOUT,
        reinterpret_cast<SQLPOINTER>(timeout), 0), handle, "SQLSetStmtAttr(SQL_ATTR_QUERY_TIMEOUT)");
    check(SQLPrepareA(handle, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.c_str())), SQL_NTS), handle, "SQLPrepare");
    std::vector<SQLLEN> indicators(params.size(), SQL_NTS);
    for (size_t i = 0; i < params.size(); ++i)
        check(SQLBindParameter(handle, static_cast<SQLUSMALLINT>(i + 1), SQL_PARAM_INPUT, SQL_C_CHAR,
            SQL_VARCHAR, (std::max)(size_t{1}, params[i].size()), 0,
            const_cast<char*>(params[i].c_str()), params[i].size() + 1, &indicators[i]), handle, "SQLBindParameter");
    check(SQLExecute(handle), handle, "SQLExecute");
    EGenSqlResults results;
    for (;;) {
        SQLSMALLINT columns = 0;
        check(SQLNumResultCols(handle, &columns), handle, "SQLNumResultCols");
        if (columns > 0) {
            EGenSqlResult result;
            result.columns = static_cast<size_t>(columns);
            for (;;) {
                auto rc = SQLFetch(handle);
                if (rc == SQL_NO_DATA) break;
                check(rc, handle, "SQLFetch");
                EGenSqlRow row;
                for (SQLUSMALLINT column = 1; column <= columns; ++column) {
                    std::string text;
                    bool nullValue = false;
                    for (;;) {
                        std::array<char, 4096> buffer{};
                        SQLLEN indicator = 0;
                        rc = SQLGetData(handle, column, SQL_C_CHAR, buffer.data(), buffer.size(), &indicator);
                        check(rc, handle, "SQLGetData");
                        if (indicator == SQL_NULL_DATA) { nullValue = true; break; }
                        text.append(buffer.data());
                        if (rc == SQL_SUCCESS) break;
                        if (diagnostics(handle).find("[01004]") == std::string::npos)
                            throw std::runtime_error("SQLGetData warning: " + diagnostics(handle));
                    }
                    if (nullValue) row.emplace_back(std::nullopt);
                    else row.emplace_back(std::move(text));
                }
                result.rows.emplace_back(std::move(row));
            }
            results.emplace_back(std::move(result));
        }
        auto rc = SQLMoreResults(handle);
        if (rc == SQL_NO_DATA) break;
        check(rc, handle, "SQLMoreResults");
    }
    return results;
}
void EGenOdbcSession::begin(const std::string& isolation) {
    if (!connection_.beginTransaction(isolation))
        throw std::runtime_error("EGen ODBC begin: " + connection_.getLastError());
}
void EGenOdbcSession::commit() {
    if (!connection_.commitTransaction())
        throw std::runtime_error("EGen ODBC commit: " + connection_.getLastError());
}
void EGenOdbcSession::rollback() {
    if (!connection_.rollbackTransaction())
        throw std::runtime_error("EGen ODBC rollback: " + connection_.getLastError());
}

EGenRestartWork loadEGenRestartWork(EGenSqlSession& session, bool recover) {
    const auto probe = session.execute(
        "SELECT CASE WHEN EXISTS(SELECT 1 FROM dbo.TRADE WHERE T_ST_ID IN ('PNDG','SBMT')) "
        "OR EXISTS(SELECT 1 FROM dbo.TRADE_REQUEST) THEN 1 ELSE 0 END;");
    countSets(probe, 1);
    int dirty = -1;
    number(one(probe, 0, 1), 0, dirty);
    if (dirty != 0 && dirty != 1) throw std::runtime_error("Invalid pending-work probe result");
    if (!dirty) return {};
    if (!recover)
        throw std::runtime_error("Database contains committed PNDG/SBMT trades or TRADE_REQUEST work; "
                                 "restart with --recover-pending under the exclusive database run lease");
    const auto data = session.execute(
        "SELECT T.T_ID,T.T_ST_ID,T.T_TT_ID,T.T_S_SYMB,T.T_QTY,T.T_BID_PRICE,"
        "R.TR_T_ID,R.TR_TT_ID,R.TR_S_SYMB,R.TR_QTY,R.TR_BID_PRICE,S.S_SYMB "
        "FROM dbo.TRADE AS T FULL OUTER JOIN dbo.TRADE_REQUEST AS R ON R.TR_T_ID=T.T_ID "
        "LEFT JOIN dbo.SECURITY AS S ON S.S_SYMB=T.T_S_SYMB "
        "WHERE T.T_ST_ID IN ('PNDG','SBMT') OR R.TR_T_ID IS NOT NULL;");
    countSets(data, 1);
    if (data[0].columns != 12 || data[0].rows.empty())
        throw std::runtime_error("Invalid or changed committed restart-work result");
    EGenRestartWork work;
    std::set<int64_t> ids;
    for (const auto& row : data[0].rows) {
        if (row.size() != 12) throw std::runtime_error("Malformed committed restart-work row");
        TPCE::TTradeRequest request{};
        number(row, 0, request.trade_id);
        const auto& status = cell(row, 1);
        string(row, 2, request.trade_type_id); string(row, 3, request.symbol);
        number(row, 4, request.trade_qty); number(row, 5, request.price_quote);
        const auto& type = cell(row, 2);
        const bool limit = type == "TLB" || type == "TLS" || type == "TSL";
        const bool market = type == "TMB" || type == "TMS";
        if (request.trade_id <= 0 || !ids.insert(request.trade_id).second ||
            (!market && !limit) || request.trade_qty <= 0 || request.price_quote <= 0 ||
            cell(row, 3).empty() || cell(row, 11) != cell(row, 3))
            throw std::runtime_error("Invalid or duplicate committed restart request");
        if (status == "SBMT") {
            for (size_t i = 6; i <= 10; ++i)
                if (row[i]) throw std::runtime_error("Submitted trade still has TRADE_REQUEST work");
            request.eAction = TPCE::eMEEProcessOrder;
            work.submitted.push_back(request);
        } else if (status == "PNDG" && limit) {
            int64_t id; int quantity; double price;
            number(row, 6, id); number(row, 9, quantity); number(row, 10, price);
            if (id != request.trade_id || cell(row, 7) != type || cell(row, 8) != cell(row, 3) ||
                quantity != request.trade_qty || price != request.price_quote)
                throw std::runtime_error("Pending trade and TRADE_REQUEST do not match");
            request.eAction = TPCE::eMEESetLimitOrderTrigger;
            work.pending.push_back(request);
        } else {
            throw std::runtime_error("Orphan TRADE_REQUEST or invalid pending/submitted trade status");
        }
    }
    return work;
}

EGenSqlResults EGenSqlAdapter::call(const std::string& name, const std::vector<std::string>& params) {
    if (!active_) throw std::runtime_error("EGen frame called without an adapter-owned business transaction");
    std::string sql = "DECLARE @tpcesim_rc int; EXEC @tpcesim_rc=dbo." + name;
    // The imported frame uses SQL NULL to select company-name/issue lookup.
    const bool companyLookup = name == "TradeOrderFrame3" && params.size() == 14 && params[13].empty();
    for (size_t i = 0; i < params.size(); ++i) {
        sql += i ? "," : " ";
        sql += companyLookup && i == 13 ? "NULL" : "?";
    }
    sql += "; SELECT @tpcesim_rc;";
    auto boundParams = params;
    if (companyLookup) boundParams.pop_back();
    auto results = session_.execute(sql, boundParams);
    int status = -1;
    if (results.empty()) throw std::runtime_error(name + ": missing procedure return status");
    number(one(results, results.size() - 1, 1), 0, status);
    if (status != 0) throw std::runtime_error(name + ": procedure returned " + std::to_string(status));
    results.pop_back();
    return results;
}
void EGenSqlAdapter::begin(const std::string& isolation) {
    if (active_ || !committedRequests_.empty()) throw std::runtime_error("Previous EGen transaction is unfinished or has undelivered requests");
    committed_ = false;
    session_.begin(isolation);
    active_ = true;
}
void EGenSqlAdapter::finish() {
    if (active_) commitOpenTransaction();
    else if (!committed_) throw std::runtime_error("EGen transaction has no confirmed final commit");
}
void EGenSqlAdapter::confirmCommitted() {
    const auto results = session_.execute("SELECT @@TRANCOUNT, XACT_STATE();");
    int count = -1, state = -1;
    countSets(results, 1);
    const auto& row = one(results, 0, 2);
    number(row, 0, count); number(row, 1, state);
    if (count != 0 || state != 0) throw std::runtime_error("EGen final commit not confirmed: transaction remains active");
}
void EGenSqlAdapter::commitOpenTransaction() {
    if (!active_) throw std::runtime_error("EGen COMMIT without active business transaction");
    auto results = session_.execute("SELECT @@TRANCOUNT, XACT_STATE();");
    int count = -1, state = -1;
    countSets(results, 1); const auto& row = one(results, 0, 2);
    number(row, 0, count); number(row, 1, state);
    if (count != 1 || state != 1) throw std::runtime_error("Invalid EGen transaction state before final commit");
    session_.commit();
    active_ = false;
    committed_ = true;
    confirmCommitted();
}
void EGenSqlAdapter::rollback() {
    committedRequests_.clear();
    session_.rollback();
    active_ = false;
    committed_ = false;
    confirmCommitted();
}
std::vector<TPCE::TTradeRequest> EGenSqlAdapter::takeCommittedRequests() {
    if (!committed_) throw std::runtime_error("Attempt to publish uncommitted MarketFeed trade requests");
    return std::exchange(committedRequests_, {});
}
void EGenSqlAdapter::validateDataset(int64_t customers, int scale, int days) {
    const auto results = session_.execute(
        "SELECT FORMAT_VERSION,GENERATOR,EGEN_VERSION,CUSTOMER_COUNT,ACTIVE_CUSTOMER_COUNT,"
        "SCALE_FACTOR,DAYS_INITIAL_TRADES,START_CUSTOMER_ID FROM dbo.TPCESIM_EGEN_METADATA;");
    countSets(results, 1); const auto& row = one(results, 0, 8);
    int format, actualScale, actualDays; int64_t total, active, start;
    number(row, 0, format); number(row, 3, total); number(row, 4, active);
    number(row, 5, actualScale); number(row, 6, actualDays); number(row, 7, start);
    if (format != 2 || cell(row, 1) != "TPC-E EGen" || cell(row, 2) != "1.14.0" ||
        total != customers || active != customers || actualScale != scale || actualDays != days || start != 1)
        throw std::runtime_error("Database EGen metadata does not match runtime configuration; rebuild with matching EGen settings");
}

#define FRAME(name) void EGenSqlAdapter::Do##name(const TPCE::T##name##Input* in, TPCE::T##name##Output* out)
#define P(field) parameter(in->field)
#define N(index, field) number(row, index, out->field)
#define S(index, field) string(row, index, out->field)

FRAME(TradeOrderFrame1) {
    const auto results = call("TradeOrderFrame1", {P(acct_id)});
    countSets(results, 2);
    const auto& rows = table(results, 0, 9, 1);
    number(one(results, 1, 1), 0, out->num_found);
    if (out->num_found != static_cast<int>(rows.rows.size())) throw std::runtime_error("TradeOrderFrame1 count mismatch");
    if (rows.rows.empty()) return;
    const auto& row = rows.rows[0];
    N(0, broker_id); N(1, cust_id); S(2, acct_name); N(3, tax_status);
    S(4, cust_l_name); S(5, cust_f_name); S(6, tax_id); N(7, cust_tier); S(8, broker_name);
}
FRAME(TradeOrderFrame2) {
    const auto results = call("TradeOrderFrame2", {P(acct_id), P(exec_f_name), P(exec_l_name), P(exec_tax_id)});
    countSets(results, 1); const auto& rows = table(results, 0, 1, 1);
    if (!rows.rows.empty()) { const auto& row = rows.rows[0]; S(0, ap_acl); }
}
FRAME(TradeOrderFrame3) {
    const auto results = call("TradeOrderFrame3", {P(acct_id), P(cust_id), P(cust_tier), P(is_lifo), P(issue),
        P(st_pending_id), P(st_submitted_id), P(tax_status), P(trade_qty), P(trade_type_id),
        P(type_is_margin), P(co_name), P(requested_price), P(symbol)});
    countSets(results, 1); const auto& row = one(results, 0, 14);
    S(0, co_name); N(1, requested_price); S(2, symbol); N(3, buy_value); N(4, charge_amount);
    N(5, comm_rate); N(6, acct_assets); N(7, market_price); S(8, s_name); N(9, sell_value);
    S(10, status_id); N(11, tax_amount); N(12, type_is_market); N(13, type_is_sell);
}
FRAME(TradeOrderFrame4) {
    const auto results = call("TradeOrderFrame4", {P(acct_id), P(broker_id), P(charge_amount), P(comm_amount),
        P(exec_name), P(is_cash), P(is_lifo), P(requested_price), P(status_id), P(symbol),
        P(trade_qty), P(trade_type_id), P(type_is_market)});
    countSets(results, 1); const auto& row = one(results, 0, 1); N(0, trade_id);
    if (out->trade_id <= 0) throw std::runtime_error("TradeOrderFrame4 returned invalid trade ID");
}
void EGenSqlAdapter::DoTradeOrderFrame5() { rollback(); }
void EGenSqlAdapter::DoTradeOrderFrame6() { commitOpenTransaction(); }

FRAME(TradeResultFrame1) {
    const auto results = call("TradeResultFrame1", {P(trade_id)});
    countSets(results, 2); const auto& rows = table(results, 0, 11, 1);
    number(one(results, 1, 1), 0, out->num_found);
    if (out->num_found != static_cast<int>(rows.rows.size())) throw std::runtime_error("TradeResultFrame1 count mismatch");
    if (rows.rows.empty()) return;
    const auto eligibility = session_.execute(
        "SELECT T_ST_ID FROM dbo.TRADE WITH (UPDLOCK,HOLDLOCK) WHERE T_ID=?;", {P(trade_id)});
    countSets(eligibility, 1);
    if (cell(one(eligibility, 0, 1), 0) != "SBMT")
        throw std::runtime_error("Trade-Result requires an existing submitted trade; completed/pending IDs are rejected");
    const auto& row = rows.rows[0];
    N(0, acct_id); N(1, charge); N(2, hs_qty); S(3, symbol); N(4, trade_is_cash); N(5, trade_qty);
    S(6, type_id); N(7, type_is_market); N(8, type_is_sell); S(9, type_name); N(10, is_lifo);
}
FRAME(TradeResultFrame2) {
    const auto results = call("TradeResultFrame2", {P(trade_id), P(acct_id), P(symbol), P(is_lifo),
        P(trade_price), P(trade_qty), P(type_is_sell), P(hs_qty)});
    countSets(results, 1); const auto& row = one(results, 0, 6);
    N(0, buy_value); N(1, sell_value); timestamp(row, 2, out->trade_dts);
    N(3, broker_id); N(4, cust_id); N(5, tax_status);
}
FRAME(TradeResultFrame3) {
    const auto results = call("TradeResultFrame3", {P(trade_id), P(cust_id), P(buy_value), P(sell_value)});
    countSets(results, 1); const auto& row = one(results, 0, 1); N(0, tax_amount);
}
FRAME(TradeResultFrame4) {
    const auto results = call("TradeResultFrame4", {P(cust_id), P(symbol), P(trade_qty), P(type_id)});
    countSets(results, 1); const auto& row = one(results, 0, 2); N(0, comm_rate); S(1, s_name);
}
void EGenSqlAdapter::DoTradeResultFrame5(const TPCE::TTradeResultFrame5Input* in) {
    countSets(call("TradeResultFrame5", {P(broker_id), P(comm_amount), P(trade_dts),
        P(trade_id), P(trade_price), P(st_completed_id)}), 0);
}
FRAME(TradeResultFrame6) {
    const auto results = call("TradeResultFrame6", {P(acct_id), P(due_date), P(s_name), P(se_amount), P(trade_dts),
        P(trade_id), P(trade_is_cash), P(trade_qty), P(type_name)});
    countSets(results, 1); const auto& row = one(results, 0, 1); N(0, acct_bal);
}

void EGenSqlAdapter::DoMarketFeedFrame1(const TPCE::TMarketFeedFrame1Input* in,
    TPCE::TMarketFeedFrame1Output* out, TPCE::CSendToMarketInterface*) {
    if (!committedRequests_.empty()) throw std::runtime_error("Undelivered MarketFeed trade requests");
    std::vector<std::string> parameters{parameter(in->StatusAndTradeType.status_submitted),
        parameter(in->StatusAndTradeType.type_limit_buy), parameter(in->StatusAndTradeType.type_limit_sell),
        parameter(in->StatusAndTradeType.type_stop_loss)};
    for (const auto& entry : in->Entries) {
        parameters.push_back(parameter(entry.trade_qty)); parameters.push_back(parameter(entry.price_quote));
        parameters.push_back(parameter(entry.symbol));
    }
    const auto results = call("MarketFeedFrame1", parameters);
    if (results.empty()) throw std::runtime_error("MarketFeedFrame1 missing update count");
    std::vector<TPCE::TTradeRequest> requests;
    for (size_t i = 0; i + 1 < results.size(); ++i) {
        const auto& row = one(results, i, 5);
        TPCE::TTradeRequest request{};
        number(row, 0, request.trade_id); number(row, 1, request.price_quote);
        number(row, 2, request.trade_qty); string(row, 3, request.symbol); string(row, 4, request.trade_type_id);
        request.eAction = TPCE::eMEEProcessOrder;
        if (request.trade_id <= 0 || request.trade_qty <= 0 || request.price_quote <= 0)
            throw std::runtime_error("MarketFeedFrame1 invalid returned trade request");
        requests.push_back(request);
    }
    number(one(results, results.size() - 1, 1), 0, out->num_updated);
    out->send_len = static_cast<int>(requests.size());
    committedRequests_ = std::move(requests);
}

FRAME(BrokerVolumeFrame1) {
    std::vector<std::string> parameters;
    for (const auto& name : in->broker_list) parameters.emplace_back(name);
    parameters.emplace_back(in->sector_name);
    const auto results = call("BrokerVolumeFrame1", parameters);
    countSets(results, 1); const auto& rows = table(results, 0, 2, TPCE::max_broker_list_len);
    out->list_len = static_cast<int>(rows.rows.size());
    for (int i = 0; i < out->list_len; ++i) {
        const auto& row = rows.rows[i]; S(0, broker_name[i]); N(1, volume[i]);
    }
}
FRAME(CustomerPositionFrame1) {
    const auto results = call("CustomerPositionFrame1", {P(cust_id), P(tax_id)});
    countSets(results, 2); const auto& row = one(results, 0, 23);
    N(0, cust_id); S(1, c_st_id); S(2, c_l_name); S(3, c_f_name);
    nullableString(row, 4, out->c_m_name); nullableString(row, 5, out->c_gndr);
    N(6, c_tier); timestamp(row, 7, out->c_dob); N(8, c_ad_id);
    nullableString(row, 9, out->c_ctry_1); nullableString(row, 10, out->c_area_1);
    nullableString(row, 11, out->c_local_1); nullableString(row, 12, out->c_ext_1);
    nullableString(row, 13, out->c_ctry_2); nullableString(row, 14, out->c_area_2);
    nullableString(row, 15, out->c_local_2); nullableString(row, 16, out->c_ext_2);
    nullableString(row, 17, out->c_ctry_3); nullableString(row, 18, out->c_area_3);
    nullableString(row, 19, out->c_local_3); nullableString(row, 20, out->c_ext_3);
    nullableString(row, 21, out->c_email_1); nullableString(row, 22, out->c_email_2);
    const auto& rows = table(results, 1, 3, TPCE::max_acct_len);
    out->acct_len = static_cast<int>(rows.rows.size());
    for (int i = 0; i < out->acct_len; ++i) {
        const auto& row = rows.rows[i]; N(0, acct_id[i]); N(1, cash_bal[i]); N(2, asset_total[i]);
    }
}
FRAME(CustomerPositionFrame2) {
    const auto results = call("CustomerPositionFrame2", {P(acct_id)});
    countSets(results, 1); const auto& rows = table(results, 0, 5, TPCE::max_hist_len);
    out->hist_len = static_cast<int>(rows.rows.size());
    for (int i = 0; i < out->hist_len; ++i) {
        const auto& row = rows.rows[i]; timestamp(row, 0, out->hist_dts[i]);
        N(1, qty[i]); S(2, symbol[i]); N(3, trade_id[i]); S(4, trade_status[i]);
    }
}
void EGenSqlAdapter::DoCustomerPositionFrame3() {}
FRAME(MarketWatchFrame1) {
    const auto results = call("MarketWatchFrame1", {P(acct_id), P(industry_name), P(starting_co_id),
        P(ending_co_id), P(c_id), P(start_day)});
    countSets(results, 1); const auto& row = one(results, 0, 1); N(0, pct_change);
}
FRAME(SecurityDetailFrame1) {
    const auto results = call("SecurityDetailFrame1", {P(symbol), P(start_day),
        P(max_rows_to_return), parameter(in->access_lob_flag ? 1 : 0)});
    countSets(results, 5);
    const auto& row = one(results, 0, 37); N(36, last_vol);
    out->fin_len = static_cast<int>(table(results, 1, 13, TPCE::max_fin_len).rows.size());
    out->day_len = static_cast<int>(table(results, 2, 5, TPCE::max_day_len).rows.size());
    out->news_len = static_cast<int>(table(results, 3, in->access_lob_flag ? 4 : 5, TPCE::max_news_len).rows.size());
    table(results, 4, 2, TPCE::max_comp_len);
}
FRAME(TradeStatusFrame1) {
    const auto results = call("TradeStatusFrame1", {P(acct_id)});
    countSets(results, 3); one(results, 0, 3);
    const auto& rows = table(results, 1, 10, TPCE::max_trade_status_len);
    number(one(results, 2, 1), 0, out->num_found);
    if (out->num_found != static_cast<int>(rows.rows.size())) throw std::runtime_error("TradeStatus row count mismatch");
    for (int i = 0; i < out->num_found; ++i) {
        const auto& row = rows.rows[i]; S(4, status_name[i]); N(7, trade_id[i]);
    }
}

namespace {
template<class Output> void lookupRows(const EGenSqlResults& results, Output* out, int frame, int maximum, bool update) {
    if (results.empty()) throw std::runtime_error("TradeLookup/Update missing count row");
    const auto& counts = one(results, results.size() - 1, update ? 2 : 1);
    number(counts, 0, out->num_found);
    if (out->num_found < 0 || out->num_found > maximum ||
        results.size() != static_cast<size_t>(2 * out->num_found + 1))
        throw std::runtime_error("TradeLookup/Update row count mismatch");
    for (int i = 0; i < out->num_found; ++i) {
        const auto& row = one(results, 2 * i, frame == 3 ? (update ? 16 : 14) : 11);
        number(row, 5, out->trade_info[i].is_cash);
        if constexpr (std::is_same_v<Output, TPCE::TTradeLookupFrame1Output> ||
                      std::is_same_v<Output, TPCE::TTradeUpdateFrame1Output>) {
            number(row, 6, out->trade_info[i].is_market);
        } else {
            number(row, frame == 3 ? (update ? 13 : 12) : 9, out->trade_info[i].trade_id);
        }
        table(results, 2 * i + 1, 2, 3);
    }
}
template<class Input> std::vector<std::string> tradeIds(const Input* in, bool update) {
    std::vector<std::string> result{parameter(in->max_trades)};
    if constexpr (std::is_same_v<Input, TPCE::TTradeUpdateFrame1Input>) {
        if (update) result.push_back(parameter(in->max_updates));
    }
    for (const auto& id : in->trade_id) result.push_back(parameter(id));
    return result;
}
}
FRAME(TradeLookupFrame1) {
    const auto results = call("TradeLookupFrame1", tradeIds(in, false));
    lookupRows(results, out, 1, TPCE::TradeLookupFrame1MaxRows, false);
}
FRAME(TradeLookupFrame2) {
    const auto results = call("TradeLookupFrame2", {P(max_trades), P(acct_id), P(start_trade_dts), P(end_trade_dts)});
    lookupRows(results, out, 2, TPCE::TradeLookupFrame2MaxRows, false);
}
FRAME(TradeLookupFrame3) {
    const auto results = call("TradeLookupFrame3", {P(max_trades), P(symbol), P(start_trade_dts), P(end_trade_dts), P(max_acct_id)});
    lookupRows(results, out, 3, TPCE::TradeLookupFrame3MaxRows, false);
}
FRAME(TradeLookupFrame4) {
    const auto results = call("TradeLookupFrame4", {P(acct_id), P(trade_dts)});
    // SQL returns the selected trade/count followed by its holding history.
    countSets(results, 2);
    const auto& row = one(results, 0, 2); N(0, trade_id); N(1, num_trades_found);
    out->num_found = static_cast<int>(table(results, 1, 4, TPCE::TradeLookupFrame4MaxRows).rows.size());
}
FRAME(TradeUpdateFrame1) {
    const auto results = call("TradeUpdateFrame1", tradeIds(in, true));
    lookupRows(results, out, 1, TPCE::TradeUpdateFrame1MaxRows, true);
    number(one(results, results.size() - 1, 2), 1, out->num_updated);
}
FRAME(TradeUpdateFrame2) {
    const auto results = call("TradeUpdateFrame2", {P(acct_id), P(max_trades), P(max_updates), P(start_trade_dts), P(end_trade_dts)});
    lookupRows(results, out, 2, TPCE::TradeUpdateFrame2MaxRows, true);
    number(one(results, results.size() - 1, 2), 1, out->num_updated);
}
FRAME(TradeUpdateFrame3) {
    const auto results = call("TradeUpdateFrame3", {P(max_trades), P(max_updates), P(symbol), P(start_trade_dts), P(end_trade_dts), P(max_acct_id)});
    lookupRows(results, out, 3, TPCE::TradeUpdateFrame3MaxRows, true);
    number(one(results, results.size() - 1, 2), 1, out->num_updated);
}
void EGenSqlAdapter::DoDataMaintenanceFrame1(const TPCE::TDataMaintenanceFrame1Input* in) {
    countSets(call("DataMaintenanceFrame1", {P(vol_incr), P(c_id), P(acct_id), P(co_id),
        P(day_of_month), P(symbol), P(tx_id), P(table_name)}), 0);
}
void EGenSqlAdapter::DoTradeCleanupFrame1(const TPCE::TTradeCleanupFrame1Input*) {
    throw std::runtime_error("Trade-Cleanup is a pre-run recovery operation, not a workload transaction; no SQL adapter is installed");
}
EGenExecutionOutcome executeEGenTransaction(EGenSqlAdapter& db, const std::string& isolation,
                                           const std::function<int()>& harness) {
    EGenExecutionOutcome outcome;
    const auto start = std::chrono::steady_clock::now();
    try {
        db.begin(isolation);
        const int status = harness();
        outcome.expectedRollback = status == TPCE::CBaseTxnErr::EXPECTED_ROLLBACK;
        if (status != TPCE::CBaseTxnErr::SUCCESS && !outcome.expectedRollback)
            throw std::runtime_error("EGen harness status " + std::to_string(status));
        if (outcome.expectedRollback) db.confirmCommitted();
        else db.finish();
        outcome.committed = !outcome.expectedRollback;
    } catch (const std::exception& exception) {
        outcome.error = exception.what();
        try { db.rollback(); } catch (const std::exception& rollbackError) {
            outcome.error += "; rollback failed: "; outcome.error += rollbackError.what();
        }
    } catch (...) {
        outcome.error = "non-standard exception in EGen transaction callback";
        try { db.rollback(); } catch (...) { outcome.error += "; rollback failed"; }
    }
    outcome.completedAt = std::chrono::steady_clock::now();
    outcome.duration = std::chrono::duration_cast<std::chrono::microseconds>(outcome.completedAt - start);
    return outcome;
}
#undef FRAME
#undef P
#undef N
#undef S
}
