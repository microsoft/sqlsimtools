#include "egen_runtime.h"
#include "egen_sql_adapter.h"
#include <CE.h>
#include <MEE.h>
#include <DM.h>
#include <EGenLogFormatterTab.h>
#include <TxnHarnessTradeOrder.h>
#include <TxnHarnessTradeResult.h>
#include <TxnHarnessMarketFeed.h>
#include <chrono>
#include <cstring>
#include <iostream>
#include <set>
#include <stdexcept>
#include <thread>

namespace {
using namespace tpcesim;
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
template<class Action> void mustThrow(Action action, const char* message) {
    try { action(); } catch (const std::exception&) { return; }
    throw std::runtime_error(message);
}
EGenSqlResult result(std::initializer_list<std::initializer_list<const char*>> rows, size_t columns) {
    EGenSqlResult result; result.columns = columns;
    for (const auto& source : rows) {
        EGenSqlRow row;
        for (const auto& value : source) row.emplace_back(std::string(value));
        result.rows.push_back(std::move(row));
    }
    return result;
}
class FrameSession final : public EGenSqlSession {
public:
    std::vector<std::string> calls;
    bool badCommit = false, missingTrade = false, badReturn = false, badShape = false, completedTrade = false;
    bool rollbackSeen = false;
    std::string failOperation;
    int commitAttempts = 0;
    bool active = false;
    void begin(const std::string&) override {
        require(!active, "Business transactions must not nest"); active = true;
    }
    void commit() override {
        require(active, "Commit requires business transaction");
        ++commitAttempts;
        if (badCommit) throw std::runtime_error("injected final commit failure");
        active = false;
    }
    void rollback() override { rollbackSeen = true; active = false; }
    EGenSqlResults execute(const std::string& sql, const std::vector<std::string>& p = {}) override {
        calls.push_back(sql);
        if (!failOperation.empty() && sql.find("dbo.TradeResultFrame1") != std::string::npos)
            throw std::runtime_error(failOperation + ": injected driver failure while consuming frame results");
        if (sql.find("SELECT T_ST_ID") != std::string::npos) {
            require(p.size() == 1 && p[0] == "123456789", "Eligibility must check actual submitted ID");
            return {result({{completedTrade ? "CMPT" : "SBMT"}}, 1)};
        }
        if (sql.find("ROLLBACK") != std::string::npos) { rollbackSeen = true; return {}; }
        if (sql.find("SELECT @@TRANCOUNT") != std::string::npos) {
            return {result({{active ? "1" : "0", active ? "1" : "0"}}, 2)};
        }
        EGenSqlResults data;
        if (sql.find("dbo.TradeResultFrame1") != std::string::npos) {
            require(p.size() == 1 && p[0] == "123456789", "TR must use actual submitted trade ID");
            data = missingTrade ?
                EGenSqlResults{result({}, 11), result({{"0"}}, 1)} :
                EGenSqlResults{result({{"900", "2", "100", "TEST", "1", "10", "TMS", "1", "1", "Market-Sell", "0"}}, 11),
                               result({{"1"}}, 1)};
        } else if (sql.find("dbo.TradeResultFrame2") != std::string::npos) {
            require(p[0] == "123456789" && p[1] == "900" && p[2] == "TEST" &&
                    p[4] == "20" && p[5] == "10" && p[6] == "1" && p[7] == "100",
                    "TR frame2 inputs must propagate frame1 and MEE outputs");
            data = {result({{"100", "200", "2025-01-02 12:34:56.123", "7", "4300000001", "1"}}, 6)};
        } else if (sql.find("dbo.TradeResultFrame3") != std::string::npos) {
            require(p[2] == "100" && p[3] == "200", "TR tax inputs must propagate frame2");
            data = {result({{"12"}}, 1)};
        } else if (sql.find("dbo.TradeResultFrame4") != std::string::npos) {
            require(p[0] == "4300000001" && p[1] == "TEST" && p[2] == "10" && p[3] == "TMS",
                    "TR commission lookup inputs must propagate prior frames");
            data = {result({{"1.5", "Security"}}, 2)};
        } else if (sql.find("dbo.TradeResultFrame5") != std::string::npos) {
            require(p[0] == "7" && std::stod(p[1]) == 3 && p[2] == "2025-01-02 12:34:56.123" &&
                    p[3] == "123456789" && p[4] == "20" && p[5] == "CMPT",
                    "Official harness must calculate and round real commission");
        } else if (sql.find("dbo.TradeResultFrame6") != std::string::npos) {
            require(p[0] == "900" && p[1] == "2025-01-04 00:00:00.000" && std::stod(p[3]) == 183,
                    "Official harness must calculate settlement from actual tax, charge and commission");
            data = {result({{"1000"}}, 1)};
        } else if (sql.find("dbo.CustomerPositionFrame1") != std::string::npos) {
            data = {result({{"4300000001", "ACTV", "Last", "First", "", "", "1",
                             "1980-01-02", "1", "", "", "", "", "", "", "", "", "", "", "", "", "", ""}}, 23),
                    result({{"900", "100", "200"}}, 3)};
            for (size_t i : {4u, 5u, 9u, 10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u, 18u, 19u, 20u, 21u, 22u})
                data[0].rows[0][i] = std::nullopt;
        } else if (sql.find("dbo.TradeOrderFrame1") != std::string::npos) {
            data = {result({{"7", "4300000001", "Account", "1", "Last", "First", "TAX", "1", "Broker"}}, 9),
                    result({{"1"}}, 1)};
        } else if (sql.find("dbo.TradeOrderFrame3") != std::string::npos) {
            if (p.size() == 13)
                require(sql.find(",NULL;") != std::string::npos,
                        "Empty EGen symbol must select imported SQL company-name lookup with NULL");
            require(p[1] == "4300000001" && p[2] == "1" && p[7] == "1",
                    "TO frame3 must use frame1 customer/tax outputs");
            data = {result({{"Company", "20", "TEST", "0", "2", "1.5", "0", "20", "Security", "0", "SBMT", "0", "1", "0"}}, 14)};
        } else if (sql.find("dbo.TradeOrderFrame4") != std::string::npos) {
            require(p[1] == "7" && std::stod(p[3]) == 3 && p[9] == "TEST", "TO frame4 must receive actual calculated commission");
            data = {result({{"123456789"}}, 1)};
        } else if (sql.find("dbo.MarketFeedFrame1") != std::string::npos) {
            require(p.size() == 64, "MarketFeed must bind all20 official ticker entries");
            data = {result({{"123456789", "20", "10", "TEST", "TLS"}}, 5), result({{"20"}}, 1)};
        } else throw std::runtime_error("Unexpected SQL in fake: " + sql);
        if (badShape && !data.empty()) ++data[0].columns;
        data.push_back(result({{badReturn ? "9" : "0"}}, 1));
        return data;
    }
};

struct Requests final : TPCE::CSendToMarketInterface {
    std::vector<TPCE::TTradeRequest> trades;
    bool SendToMarket(TPCE::TTradeRequest& request) override { trades.push_back(request); return true; }
};
TPCE::TTradeOrderTxnInput orderInput() {
    TPCE::TTradeOrderTxnInput in{};
    in.acct_id = 900; in.trade_qty = 10; in.requested_price = 20;
    std::strcpy(in.exec_f_name, "First"); std::strcpy(in.exec_l_name, "Last");
    std::strcpy(in.exec_tax_id, "TAX"); std::strcpy(in.symbol, "TEST");
    std::strcpy(in.trade_type_id, "TMB"); std::strcpy(in.st_pending_id, "PNDG");
    std::strcpy(in.st_submitted_id, "SBMT");
    return in;
}
void checkHarnessPropagation() {
    FrameSession customerSession; EGenSqlAdapter customerDb(customerSession);
    TPCE::TCustomerPositionFrame1Input customerIn{};
    TPCE::TCustomerPositionFrame1Output customerOut{};
    std::strcpy(customerOut.c_ext_1, "old");
    customerDb.begin("SNAPSHOT");
    customerDb.DoCustomerPositionFrame1(&customerIn, &customerOut);
    customerDb.finish();
    require(customerOut.c_ext_1[0] == '\0' && customerOut.c_email_2[0] == '\0' &&
            customerOut.cust_id == 4300000001LL && customerOut.acct_len == 1,
            "Nullable customer fields must map to empty EGen strings without discarding required outputs");

    FrameSession session; EGenSqlAdapter db(session); Requests market;
    TPCE::CTradeOrder order(&db, &market); auto in = orderInput(); TPCE::TTradeOrderTxnOutput out{};
    db.begin("REPEATABLE READ"); order.DoTxn(&in, &out); db.finish();
    require(out.status == 0 && out.trade_id == 123456789 && market.trades.size() == 1 &&
            market.trades[0].trade_id == out.trade_id && market.trades[0].price_quote == 20,
            "Committed TO must submit actual frame4 ID/price to MEE");
    in.symbol[0] = '\0'; std::strcpy(in.co_name, "Company");
    db.begin("REPEATABLE READ"); order.DoTxn(&in, &out); db.finish();
    require(out.status == 0, "Company-name Trade-Order lookup must complete");
    session.calls.clear(); market.trades.clear(); in.roll_it_back = 1;
    db.begin("REPEATABLE READ"); order.DoTxn(&in, &out);
    require(session.rollbackSeen && market.trades.empty() && out.status == TPCE::CBaseTxnErr::EXPECTED_ROLLBACK,
            "Expected rollback must never submit a market request");
    session.rollbackSeen = false; in.roll_it_back = 0; session.badCommit = true;
    db.begin("REPEATABLE READ");
    mustThrow([&] { order.DoTxn(&in, &out); }, "Final commit failure must propagate");
    require(market.trades.empty(), "Failed commit must never reach MEE");

    FrameSession trSession; EGenSqlAdapter trDb(trSession); TPCE::CTradeResult tr(&trDb);
    TPCE::TTradeResultTxnInput trIn{}; trIn.trade_id = 123456789; trIn.trade_price = 20;
    TPCE::TTradeResultTxnOutput trOut{};
    trDb.begin("SERIALIZABLE"); tr.DoTxn(&trIn, &trOut); trDb.finish();
    require(trOut.status == 0 && trOut.acct_id == 900 && trOut.acct_bal == 1000, "TR harness must propagate real outputs");
    trSession.missingTrade = true; trDb.begin("SERIALIZABLE"); tr.DoTxn(&trIn, &trOut);
    require(trOut.status < 0, "Missing trade must not have a success-shaped harness status");
    trDb.rollback(); trSession.missingTrade = false; trSession.badReturn = true; trDb.begin("SERIALIZABLE");
    mustThrow([&] { tr.DoTxn(&trIn, &trOut); }, "Procedure status errors must fail explicitly");
    trDb.rollback(); trSession.badReturn = false; trSession.badShape = true; trDb.begin("SERIALIZABLE");
    mustThrow([&] { tr.DoTxn(&trIn, &trOut); }, "Malformed SQL shape must fail explicitly");
    trDb.rollback(); trSession.badShape = false; trSession.completedTrade = true; trDb.begin("SERIALIZABLE");
    mustThrow([&] { tr.DoTxn(&trIn, &trOut); }, "Already completed trade must never execute again");

    FrameSession mfSession; EGenSqlAdapter mfDb(mfSession); TPCE::CMarketFeed mf(&mfDb, &market);
    TPCE::TMarketFeedTxnInput mfIn{}; mfIn.unique_symbols = 20; TPCE::TMarketFeedTxnOutput mfOut{};
    mfDb.begin("REPEATABLE READ"); mf.DoTxn(&mfIn, &mfOut); mfDb.finish();
    const auto requests = mfDb.takeCommittedRequests();
    require(mfOut.status == 0 && mfOut.send_len == 1 && requests.size() == 1 &&
            requests[0].trade_id == 123456789 && requests[0].eAction == TPCE::eMEEProcessOrder,
            "MF must preserve actual returned limit request for deferred MEE submission");
    mfSession.badCommit = true;
    mfDb.begin("REPEATABLE READ");
    mustThrow([&] { mf.DoTxn(&mfIn, &mfOut); mfDb.finish(); }, "MarketFeed commit failure must propagate");
    mfDb.rollback();
    mustThrow([&] { mfDb.takeCommittedRequests(); }, "Failed MF commit must publish no market request");
}
void checkProductionExecutionBoundary() {
    for (const auto* operation : {"SQLFetch", "SQLMoreResults"}) {
        FrameSession session; session.failOperation = operation;
        EGenSqlAdapter db(session); TPCE::CTradeResult harness(&db);
        TPCE::TTradeResultTxnInput in{}; in.trade_id = 123456789; in.trade_price = 20;
        TPCE::TTradeResultTxnOutput out{};
        const auto outcome = executeEGenTransaction(db, "SERIALIZABLE", [&] {
            harness.DoTxn(&in, &out); return out.status;
        });
        require(!outcome.committed && outcome.error.find(operation) != std::string::npos &&
                session.rollbackSeen && session.commitAttempts == 0,
                "Fetch/drain failure must prevent committed success and roll back the entire official harness");
    }
    for (int failure = 0; failure < 3; ++failure) {
        FrameSession session; session.badCommit = failure == 0;
        session.missingTrade = failure == 1; session.completedTrade = failure == 2;
        EGenSqlAdapter db(session); TPCE::CTradeResult harness(&db);
        TPCE::TTradeResultTxnInput in{}; in.trade_id = 123456789; in.trade_price = 20;
        TPCE::TTradeResultTxnOutput out{};
        const auto outcome = executeEGenTransaction(db, "SERIALIZABLE", [&] {
            harness.DoTxn(&in, &out); return out.status;
        });
        require(!outcome.committed && !outcome.error.empty() && session.rollbackSeen,
                "Commit, missing-trade and completed-trade failures must never produce success");
    }
    FrameSession session; EGenSqlAdapter db(session); Requests market;
    TPCE::CTradeOrder harness(&db, &market); auto in = orderInput(); in.roll_it_back = 1;
    TPCE::TTradeOrderTxnOutput out{};
    const auto rollback = executeEGenTransaction(db, "REPEATABLE READ", [&] {
        harness.DoTxn(&in, &out); return out.status;
    });
    require(!rollback.committed && rollback.expectedRollback && rollback.error.empty() &&
            session.rollbackSeen && market.trades.empty() && session.commitAttempts == 0,
            "Intentional EGen rollback must be neither a committed completion nor a SQL error");
}
void checkWorkerInitializationGate() {
    EGenWorkerGate gate(2); std::atomic<bool> executed{false};
    std::thread waiting([&] { gate.arrive(); if (gate.waitForRelease()) executed = true; });
    // The other worker fails while initializing. It still reports arrival, but cancels
    // rather than releasing the already connected worker into the measurement phase.
    gate.cancel(); gate.arrive(); gate.waitUntilReady(); gate.release(); waiting.join();
    require(!executed, "Initialization failure must cancel connected workers waiting at the start gate");

    EGenWorkerGate normal(2);
    std::thread ready([&] { normal.arrive(); if (normal.waitForRelease()) executed = true; });
    normal.arrive(); normal.waitUntilReady();
    require(!executed, "No worker may execute before all setup has completed and measurement is released");
    normal.release(); ready.join();
    require(executed, "Successful coordinated initialization must release workers");
}
void checkLedger() {
    EGenTradeLedger ledger;
    require(ledger.accept(1, false), "Market order accepted once");
    mustThrow([&] { ledger.accept(1, false); }, "Duplicate market order must fail");
    ledger.requireProcessing(1); ledger.complete(1);
    mustThrow([&] { ledger.complete(1); }, "Duplicate completion must fail");
    mustThrow([&] { ledger.requireProcessing(99); }, "Unsubmitted trade must never execute");
    require(ledger.accept(2, true) && ledger.pendingLimits().size() == 1, "Limit must stay pending until MF");
    ledger.trigger(2); ledger.requireProcessing(2); ledger.complete(2);
    require(!ledger.isPendingLimit(2),
            "A limit triggered before its queued watcher is submitted must not install a stale watcher");
    ledger.trigger(3);
    require(!ledger.accept(3, true), "MF/TO registration race must not enqueue duplicate limit trigger");
    ledger.complete(3);
    require(ledger.processing() == 0 && ledger.pendingLimits().empty() && ledger.submitted() == 3,
            "Every submitted execution must complete exactly once");
    std::vector<std::thread> workers;
    for (int worker = 0; worker < 4; ++worker) {
        workers.emplace_back([&, worker] {
            for (int i = 0; i < 250; ++i) {
                int64_t id = 1000 + worker * 250 + i;
                ledger.accept(id, false); ledger.requireProcessing(id); ledger.complete(id);
            }
        });
    }
    for (auto& worker : workers) worker.join();
    require(ledger.processing() == 0 && ledger.submitted() == 1003, "Concurrent workers must not lose accepted execution IDs");
}
void checkDatasetContract() {
    class Metadata final : public EGenSqlSession {
    public:
        bool normalized = true;
        void begin(const std::string&) override {}
        void commit() override {}
        void rollback() override {}
        EGenSqlResults execute(const std::string&, const std::vector<std::string>& = {}) override {
            return {result({{normalized ? "2" : "1", "TPC-E EGen", "1.14.0", "1000", "1000", "500", "300", "1"}}, 8)};
        }
    } session;
    EGenSqlAdapter db(session);
    db.validateDataset(1000, 500, 300);
    mustThrow([&] { db.validateDataset(1000, 500, 299); }, "Initial trade days must match the generated data");
    session.normalized = false;
    mustThrow([&] { db.validateDataset(1000, 500, 300); }, "Legacy cross-frame transaction deployments must be rejected");
}
void checkRestartExtraction() {
    class RestartSession final : public EGenSqlSession {
    public:
        EGenSqlResult data = result({
            {"101", "SBMT", "TMS", "TEST", "100", "20", "", "", "", "", "", "TEST"},
            {"102", "PNDG", "TLB", "TEST", "200", "19", "102", "TLB", "TEST", "200", "19", "TEST"}
        }, 12);
        int calls = 0;
        RestartSession() {
            for (size_t i = 6; i <= 10; ++i) data.rows[0][i] = std::nullopt;
        }
        void begin(const std::string&) override { throw std::runtime_error("Restart extraction must be read-only"); }
        void commit() override { throw std::runtime_error("Restart extraction must not commit"); }
        void rollback() override { throw std::runtime_error("Restart extraction must not mutate"); }
        EGenSqlResults execute(const std::string& sql, const std::vector<std::string>& p = {}) override {
            ++calls;
            require(p.empty() && sql.find("SELECT ") == 0, "Restart extraction must only issue read-only SQL");
            if (sql.find("SELECT CASE WHEN EXISTS") == 0) {
                require(sql.find("T_ST_ID IN ('PNDG','SBMT')") != std::string::npos &&
                        sql.find("dbo.TRADE_REQUEST") != std::string::npos,
                        "Bounded dirty probe must cover both durable work sources");
                return {result({{data.rows.empty() ? "0" : "1"}}, 1)};
            }
            require(sql.find("FULL OUTER JOIN dbo.TRADE_REQUEST") != std::string::npos &&
                    sql.find("T.T_ST_ID IN ('PNDG','SBMT') OR R.TR_T_ID IS NOT NULL") != std::string::npos,
                    "Recovery must include orphan requests and exclude completed trades without requests");
            return {data};
        }
    };
    RestartSession session;
    mustThrow([&] { loadEGenRestartWork(session, false); }, "Dirty database must fail closed without explicit opt-in");
    require(session.calls == 1, "Default dirty check must not load outstanding requests");
    const auto work = loadEGenRestartWork(session, true);
    require(work.submitted.size() == 1 && work.pending.size() == 1 &&
            work.submitted[0].trade_id == 101 && work.submitted[0].trade_qty == 100 &&
            work.submitted[0].price_quote == 20 && std::string(work.submitted[0].trade_type_id) == "TMS" &&
            work.submitted[0].eAction == TPCE::eMEEProcessOrder &&
            work.pending[0].trade_id == 102 && work.pending[0].price_quote == 19 &&
            work.pending[0].eAction == TPCE::eMEESetLimitOrderTrigger,
            "Recovery must reconstruct submitted execution versus pending limit actions from committed fields");
    EGenTradeLedger ledger;
    for (const auto& pending : work.pending) ledger.accept(pending.trade_id, true);
    for (const auto& submitted : work.submitted) ledger.accept(submitted.trade_id, false);
    require(ledger.isPendingLimit(102), "Seeded recovered limit must initially need a MEE watcher");
    ledger.complete(101);
    std::thread otherWorker([&] { ledger.trigger(102); ledger.requireProcessing(102); ledger.complete(102); });
    otherWorker.join();
    require(ledger.processing() == 0 && ledger.pendingLimits().empty(),
            "Recovery-seeded limits must be safely triggerable by another worker");
    mustThrow([&] { ledger.trigger(102); }, "Seeded recovered limit must not execute twice");

    for (int malformed = 0; malformed < 13; ++malformed) {
        RestartSession bad;
        switch (malformed) {
            case 0: bad.data.rows[0][0] = std::nullopt; break;
            case 1: bad.data.rows[0][0] = "0"; break;
            case 2: bad.data.rows[0][2] = "BAD"; break;
            case 3: bad.data.rows[0][4] = "0"; break;
            case 4: bad.data.rows[0][5] = "-1"; break;
            case 5: bad.data.rows[0][11] = std::nullopt; break;
            case 6: bad.data.rows[0][6] = "101"; break;
            case 7: bad.data.rows[1][6] = std::nullopt; break;
            case 8: bad.data.rows[1][10] = "18"; break;
            case 9: bad.data.rows[1][1] = "CMPT"; break;
            case 10: bad.data.rows[1][2] = "TMB"; break;
            case 11: bad.data.rows.push_back(bad.data.rows[0]); break;
            case 12: bad.data.rows[1][0] = std::nullopt; break;
        }
        mustThrow([&] { loadEGenRestartWork(bad, true); },
                  "Malformed, duplicate, mismatched and orphan restart work must fail instead of being omitted");
    }
    // A previous callback can fail after commit. A fresh extraction must use the
    // current durable state, not the failed callback's old in-memory request.
    session.data.rows.clear();
    const auto retry = loadEGenRestartWork(session, true);
    require(retry.submitted.empty() && retry.pending.empty(),
            "Already completed IDs must not be reconstructed on retry");
    require(loadEGenRestartWork(session, false).submitted.empty(),
            "Fresh database startup must remain opt-in free");
}
class Logger final : public TPCE::CBaseLogger {
public:
    explicit Logger(TPCE::CBaseLogFormatter* formatter) : CBaseLogger(TPCE::eDriverAll, 1, formatter) {}
    bool SendToLoggerImpl(const char*, const char*, const char*) override { return true; }
};
struct GeneratorSut final : TPCE::CCESUTInterface, TPCE::CMEESUTInterface, TPCE::CDMSUTInterface {
    std::set<std::string> types;
    std::vector<TPCE::TTradeOrderTxnInput> orders;
    std::vector<TPCE::TTradeResultTxnInput> results;
    int feeds = 0;
    std::set<std::string> maintenanceTables;
#define CAPTURE(name) bool name(TPCE::P##name##TxnInput) override { types.insert(#name); return true; }
    CAPTURE(BrokerVolume) CAPTURE(CustomerPosition) CAPTURE(MarketWatch) CAPTURE(SecurityDetail)
    CAPTURE(TradeLookup) CAPTURE(TradeStatus) CAPTURE(TradeUpdate)
#undef CAPTURE
    bool TradeOrder(TPCE::PTradeOrderTxnInput in, INT32, bool) override { types.insert("TradeOrder"); orders.push_back(*in); return true; }
    bool TradeResult(TPCE::PTradeResultTxnInput in) override { results.push_back(*in); return true; }
    bool MarketFeed(TPCE::PMarketFeedTxnInput) override { ++feeds; return true; }
    bool DataMaintenance(TPCE::PDataMaintenanceTxnInput input) override {
        maintenanceTables.insert(input->table_name); return true;
    }
    bool TradeCleanup(TPCE::PTradeCleanupTxnInput) override {
        throw std::runtime_error("Cleanup must not run as an ordinary maintenance transaction");
    }
};
void checkOfficialGenerators(const std::string& inputPath) {
    TPCE::DataFileManager files(inputPath, 1000, 1000, TPCE::DataFileManager::IMMEDIATE_LOAD);
    TPCE::CLogFormatTab formatter; Logger logger(&formatter); GeneratorSut sut;
    TPCE::CCE ce(&sut, &logger, files, 1000, 1000, 500, 300, 1, 12345, 67890);
    for (int i = 0; i < 1000; ++i) ce.DoTxn();
    require(sut.types.size() == 8 && !sut.orders.empty(), "Actual CCE must produce all eight CE types, not random TR/MF");
    const auto& order = sut.orders.front();
    require(order.acct_id > 0 && order.exec_f_name[0] && order.exec_l_name[0] && order.exec_tax_id[0] &&
            order.trade_type_id[0] && order.trade_qty > 0, "Actual CCE must supply generated identity and order data");
    TPCE::CDM dm(&sut, &logger, files, 1000, 1000, 500, 300, 1, 12345);
    for (int i = 0; i < 12; ++i) dm.DoTxn();
    require(sut.maintenanceTables.size() == 12, "Actual CDM must visit the twelve maintenance tables");
    TPCE::CMEE mee(0, &sut, &logger, files, 1, 12345, 67890); mee.SetBaseTime();
    // Use official CCE symbol generation, with a known process-order action.
    std::string symbol;
    for (const auto& candidate : sut.orders) if (candidate.symbol[0]) { symbol = candidate.symbol; break; }
    require(!symbol.empty(), "CCE must produce symbol-addressed orders");
    for (int i = 1; i <= 12; ++i) {
        TPCE::TTradeRequest request{}; request.trade_id = i; request.trade_qty = 100;
        request.price_quote = 20; request.eAction = TPCE::eMEEProcessOrder;
        std::strcpy(request.symbol, symbol.c_str()); std::strcpy(request.trade_type_id, "TMB");
        mee.SubmitTradeRequest(&request);
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (sut.results.size() < 12 && std::chrono::steady_clock::now() < deadline) {
        mee.GenerateTradeResult(); std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    require(sut.results.size() == 12 && sut.feeds >= 1, "Actual MEE must execute submitted IDs and generate real ticker feeds");
    std::set<int64_t> ids;
    for (const auto& result : sut.results) {
        require(result.trade_id >= 1 && result.trade_id <= 12 && result.trade_price > 0, "MEE must preserve submitted IDs and compute prices");
        require(ids.insert(result.trade_id).second, "MEE must not duplicate callbacks");
    }
}
}
int main(int argc, char** argv) {
    try {
        require(argc == 2, "Pass external EGen flat_in directory");
        checkHarnessPropagation(); checkProductionExecutionBoundary(); checkWorkerInitializationGate();
        checkLedger(); checkDatasetContract(); checkRestartExtraction(); checkOfficialGenerators(argv[1]);
        std::cout << "EGen runtime offline regressions passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "EGen runtime regression failure: " << error.what() << '\n'; return 1;
    }
}
