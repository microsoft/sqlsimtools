#include "egen_runtime.h"
#include "egen_sql_adapter.h"
#include "workload_simulator.h"
#include <CE.h>
#include <MEE.h>
#include <DM.h>
#include <EGenLogFormatterTab.h>
#include <TxnHarnessBrokerVolume.h>
#include <TxnHarnessCustomerPosition.h>
#include <TxnHarnessMarketWatch.h>
#include <TxnHarnessSecurityDetail.h>
#include <TxnHarnessTradeLookup.h>
#include <TxnHarnessTradeOrder.h>
#include <TxnHarnessTradeStatus.h>
#include <TxnHarnessTradeUpdate.h>
#include <TxnHarnessTradeResult.h>
#include <TxnHarnessMarketFeed.h>
#include <TxnHarnessDataMaintenance.h>
#include <TxnHarnessTradeCleanup.h>
#include <deque>
#include <algorithm>
#include <stdexcept>
#include <thread>

namespace tpcesim {
void EGenWorkerGate::arrive() {
    std::lock_guard<std::mutex> lock(mutex_); ++ready_; cv_.notify_all();
}
void EGenWorkerGate::waitUntilReady() {
    std::unique_lock<std::mutex> lock(mutex_); cv_.wait(lock, [this] { return ready_ == workers_; });
}
bool EGenWorkerGate::waitForRelease() {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this] { return released_ || cancelled_; });
    return released_ && !cancelled_;
}
void EGenWorkerGate::release() {
    std::lock_guard<std::mutex> lock(mutex_); released_ = true; cv_.notify_all();
}
void EGenWorkerGate::cancel() {
    std::lock_guard<std::mutex> lock(mutex_); cancelled_ = true; cv_.notify_all();
}

bool EGenTradeLedger::accept(int64_t id, bool limit) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id <= 0) throw std::runtime_error("MEE received invalid committed trade ID");
    auto& trade = trades_[id];
    if (trade.accepted || (!limit && trade.triggered)) throw std::runtime_error("Duplicate Trade-Order ID " + std::to_string(id));
    trade.accepted = true;
    trade.limit = limit;
    if (!limit) { trade.triggered = true; ++processing_; ++submitted_; }
    return !limit || !trade.triggered;
}
void EGenTradeLedger::trigger(int64_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id <= 0) throw std::runtime_error("MarketFeed returned invalid trade ID");
    auto& trade = trades_[id];
    if (trade.triggered || trade.completed) throw std::runtime_error("Duplicate MarketFeed trade request " + std::to_string(id));
    trade.triggered = true;
    ++processing_;
    ++submitted_;
}
void EGenTradeLedger::requireProcessing(int64_t id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto found = trades_.find(id);
    if (found == trades_.end() || !found->second.triggered || found->second.completed)
        throw std::runtime_error("Unexpected or duplicate MEE Trade-Result ID " + std::to_string(id));
}
void EGenTradeLedger::complete(int64_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto found = trades_.find(id);
    if (found == trades_.end() || !found->second.triggered || found->second.completed)
        throw std::runtime_error("Unexpected or duplicate committed Trade-Result ID " + std::to_string(id));
    found->second.completed = true;
    --processing_;
}
size_t EGenTradeLedger::processing() const {
    std::lock_guard<std::mutex> lock(mutex_); return processing_;
}
size_t EGenTradeLedger::submitted() const {
    std::lock_guard<std::mutex> lock(mutex_); return submitted_;
}
bool EGenTradeLedger::isPendingLimit(int64_t id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = trades_.find(id);
    return found != trades_.end() && found->second.accepted && found->second.limit &&
           !found->second.triggered && !found->second.completed;
}
void EGenTradeLedger::noteCompletion(std::chrono::steady_clock::time_point time) {
    std::lock_guard<std::mutex> lock(mutex_);
    lastCompletion_ = (std::max)(lastCompletion_, time);
}
std::chrono::steady_clock::time_point EGenTradeLedger::lastCompletion() const {
    std::lock_guard<std::mutex> lock(mutex_); return lastCompletion_;
}
std::vector<int64_t> EGenTradeLedger::pendingLimits() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<int64_t> result;
    for (const auto& entry : trades_)
        if (entry.second.accepted && entry.second.limit && !entry.second.triggered) result.push_back(entry.first);
    return result;
}

namespace {
class RuntimeLogger final : public TPCE::CBaseLogger {
public:
    RuntimeLogger(int id, TPCE::CBaseLogFormatter* formatter)
        : CBaseLogger(TPCE::eDriverAll, id, formatter) {}
private:
    bool SendToLoggerImpl(const char*, const char*, const char*) override { return true; }
};
const char* isolationFor(TPCETransactionType type) {
    switch (type) {
        case TPCETransactionType::BROKER_VOLUME:
        case TPCETransactionType::CUSTOMER_POSITION:
        case TPCETransactionType::TRADE_STATUS: return "SNAPSHOT";
        case TPCETransactionType::TRADE_ORDER:
        case TPCETransactionType::TRADE_UPDATE:
        case TPCETransactionType::MARKET_FEED: return "REPEATABLE READ";
        case TPCETransactionType::TRADE_RESULT: return "SERIALIZABLE";
        default: return "READ COMMITTED";
    }
}
}

struct EGenRuntime::Impl final : TPCE::CCESUTInterface, TPCE::CMEESUTInterface,
    TPCE::CDMSUTInterface, TPCE::CSendToMarketInterface {
    const WorkloadConfig& config;
    MetricsCollector& metrics;
    EGenTradeLedger& ledger;
    TPCE::CLogFormatTab formatter;
    RuntimeLogger logger;
    TPCE::DataFileManager files;
    ODBCConnection marketConnection;
    EGenOdbcSession ceSession, marketSession;
    EGenSqlAdapter ceDb, marketDb;
    TPCE::CCE ce;
    TPCE::CMEE mee;
    TPCE::CDM dm;
    std::deque<TPCE::TTradeRequest> requests;
    TPCETransactionType lastType = TPCETransactionType::TRADE_ORDER;
    std::string failure;
    std::function<bool()> cancellationCheck;
    bool recovering = false;
    size_t recoveryCompletions = 0;
    std::chrono::steady_clock::time_point recoveryDeadline = std::chrono::steady_clock::time_point::max();

    Impl(const WorkloadConfig& cfg, int worker, ODBCConnection& connection, MetricsCollector& collector, EGenTradeLedger& trades)
        : config(cfg), metrics(collector), ledger(trades), logger(worker + 1, &formatter),
          files(cfg.egenInputPath, cfg.scaleFactor, cfg.scaleFactor, TPCE::DataFileManager::IMMEDIATE_LOAD),
          ceSession(connection), marketSession(marketConnection), ceDb(ceSession), marketDb(marketSession),
          ce(this, &logger, files, cfg.scaleFactor, cfg.scaleFactor, cfg.egenScaleFactor, cfg.daysInitialTrades,
             static_cast<UINT32>(worker + 1)),
          mee(0, this, &logger, files, static_cast<UINT32>(worker + 1)),
          dm(this, &logger, files, cfg.scaleFactor, cfg.scaleFactor, cfg.egenScaleFactor, cfg.daysInitialTrades,
             static_cast<UINT32>(worker + 1)) {
        ceDb.validateDataset(cfg.scaleFactor, cfg.egenScaleFactor, cfg.daysInitialTrades);
        const auto start = std::chrono::steady_clock::now();
        bool connected = cfg.accessToken.empty() ? marketConnection.connect(cfg.connectionString) :
            marketConnection.connectWithAccessToken(cfg.connectionString, cfg.accessToken, cfg.loginTimeout);
        metrics.recordConnection(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start), connected);
        if (!connected) throw std::runtime_error("MEE connection failed: " + marketConnection.getLastError());
    }

    template<class Input, class Output, class Harness>
    bool execute(TPCETransactionType type, Input* input, Harness& harness, EGenSqlAdapter& db, Output& output) noexcept {
        const auto outcome = executeEGenTransaction(db, isolationFor(type), [&] {
            harness.DoTxn(input, &output);
            return output.status;
        });
        if (!recovering) {
            ledger.noteCompletion(outcome.completedAt);
            metrics.recordTransaction(type, outcome.duration, outcome.committed);
        } else if (type == TPCETransactionType::TRADE_RESULT && outcome.committed) {
            ++recoveryCompletions;
        }
        if (!outcome.error.empty()) {
            failure = std::string(TransactionTypeName(type)) + ": " + outcome.error;
            metrics.recordError(failure);
        }
        if (outcome.expectedRollback) metrics.addWarning("EGen expected Trade-Order rollback (not counted as committed success)");
        return outcome.committed;
    }

#define CE_CALLBACK(name, type) \
    bool name(TPCE::P##name##TxnInput input) override { \
        lastType = TPCETransactionType::type; \
        TPCE::C##name harness(&ceDb); TPCE::T##name##TxnOutput output{}; \
        return execute(lastType, input, harness, ceDb, output); \
    }
    CE_CALLBACK(BrokerVolume, BROKER_VOLUME)
    CE_CALLBACK(CustomerPosition, CUSTOMER_POSITION)
    CE_CALLBACK(MarketWatch, MARKET_WATCH)
    CE_CALLBACK(SecurityDetail, SECURITY_DETAIL)
    CE_CALLBACK(TradeLookup, TRADE_LOOKUP)
    CE_CALLBACK(TradeStatus, TRADE_STATUS)
    CE_CALLBACK(TradeUpdate, TRADE_UPDATE)
    CE_CALLBACK(DataMaintenance, DATA_MAINTENANCE)
#undef CE_CALLBACK
    bool TradeOrder(TPCE::PTradeOrderTxnInput input, INT32, bool) override {
        lastType = TPCETransactionType::TRADE_ORDER;
        TPCE::CTradeOrder harness(&ceDb, this); TPCE::TTradeOrderTxnOutput output{};
        return execute(lastType, input, harness, ceDb, output);
    }
    bool TradeResult(TPCE::PTradeResultTxnInput input) override {
        // Never allow an exception to cross CMEE's manually locked callback boundary.
        try { ledger.requireProcessing(input->trade_id); }
        catch (const std::exception& error) { failure = error.what(); metrics.recordError(failure); return false; }
        TPCE::CTradeResult harness(&marketDb); TPCE::TTradeResultTxnOutput output{};
        bool success = execute(TPCETransactionType::TRADE_RESULT, input, harness, marketDb, output);
        if (success) {
            try { ledger.complete(input->trade_id); }
            catch (const std::exception& error) { failure = error.what(); metrics.recordError(failure); return false; }
        }
        return success;
    }
    bool MarketFeed(TPCE::PMarketFeedTxnInput input) override {
        TPCE::CMarketFeed harness(&marketDb, this); TPCE::TMarketFeedTxnOutput output{};
        bool success = execute(TPCETransactionType::MARKET_FEED, input, harness, marketDb, output);
        if (success) {
            try {
                for (auto& request : marketDb.takeCommittedRequests()) {
                    ledger.trigger(request.trade_id);
                    requests.push_back(request);
                }
            } catch (const std::exception& error) { failure = error.what(); metrics.recordError(failure); return false; }
        }
        return success;
    }
    bool TradeCleanup(TPCE::PTradeCleanupTxnInput) override {
        failure = "Trade-Cleanup must be performed separately before a run; destructive cleanup is not a workload operation";
        metrics.recordError(failure); return false;
    }
    bool SendToMarket(TPCE::TTradeRequest& request) override {
        bool limit = request.eAction == TPCE::eMEESetLimitOrderTrigger;
        if (request.eAction != TPCE::eMEEProcessOrder && !limit)
            throw std::runtime_error("Unsupported EGen MEE action");
        if (ledger.accept(request.trade_id, limit)) requests.push_back(request);
        return true;
    }
    void checkFailure() {
        if (!failure.empty()) throw std::runtime_error(failure);
    }
    void checkCancellation() {
        if (cancellationCheck && cancellationCheck())
            throw std::runtime_error("EGen market processing cancelled; committed outstanding work requires --recover-pending");
        if (recovering && std::chrono::steady_clock::now() >= recoveryDeadline)
            throw std::runtime_error("60-second restart recovery deadline expired");
    }
    void pump() {
        checkCancellation();
        while (!requests.empty()) {
            checkCancellation();
            auto request = requests.front(); requests.pop_front();
            if (request.eAction == TPCE::eMEESetLimitOrderTrigger &&
                !ledger.isPendingLimit(request.trade_id)) continue;
            mee.SubmitTradeRequest(&request);
            checkFailure();
        }
        mee.GenerateTradeResult();
        checkFailure();
    }
};

EGenRuntime::EGenRuntime(const WorkloadConfig& config, int worker, ODBCConnection& connection,
    MetricsCollector& metrics, EGenTradeLedger& ledger)
    : impl_(std::make_unique<Impl>(config, worker, connection, metrics, ledger)) {}
EGenRuntime::~EGenRuntime() = default;
void EGenRuntime::start() { impl_->mee.SetBaseTime(); }
void EGenRuntime::setCancellationCheck(std::function<bool()> check) {
    impl_->cancellationCheck = std::move(check);
}
void EGenRuntime::prepareRestart(bool recover) {
    auto& runtime = *impl_;
    runtime.checkCancellation();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    runtime.ceSession.setDeadline(deadline);
    runtime.marketSession.setDeadline(deadline);
    size_t submitted = 0, pending = 0;
    try {
        const auto work = loadEGenRestartWork(runtime.ceSession, recover);
        submitted = work.submitted.size(); pending = work.pending.size();
        runtime.recovering = true;
        runtime.recoveryDeadline = deadline;
        // Register every ID before MEE can emit a ticker that triggers another order.
        for (const auto& request : work.pending) {
            runtime.ledger.accept(request.trade_id, true);
            runtime.requests.push_back(request);
        }
        for (const auto& request : work.submitted) {
            runtime.ledger.accept(request.trade_id, false);
            runtime.requests.push_back(request);
        }
        while (!runtime.requests.empty() || runtime.ledger.processing() != 0) {
            runtime.checkCancellation();
            if (std::chrono::steady_clock::now() >= deadline)
                throw std::runtime_error("60-second restart recovery deadline expired");
            runtime.pump();
            if (runtime.ledger.processing() != 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        runtime.recovering = false;
        runtime.ceSession.setDeadline(std::chrono::steady_clock::time_point::max());
        runtime.marketSession.setDeadline(std::chrono::steady_clock::time_point::max());
        if (!work.pending.empty() || !work.submitted.empty())
            runtime.metrics.addWarning("Restart recovery: loaded SBMT=" + std::to_string(work.submitted.size()) +
                ", PNDG=" + std::to_string(work.pending.size()) +
                ", committed Trade-Results=" + std::to_string(runtime.recoveryCompletions) +
                " (excluded from measurement); remaining limit orders stay pending. Fresh official MEE prices "
                "use committed original requests, not bitwise replay of pre-crash prices.");
    } catch (const std::exception& error) {
        runtime.recovering = false;
        runtime.metrics.addWarning("Restart recovery failed: loaded SBMT=" + std::to_string(submitted) +
            ", PNDG=" + std::to_string(pending) + ", committed Trade-Results=" +
            std::to_string(runtime.recoveryCompletions) +
            "; durable outstanding work remains retryable with --recover-pending");
        throw std::runtime_error(std::string("Restart preparation failed: ") + error.what());
    }
}
TPCETransactionType EGenRuntime::doCustomerTransaction() {
    impl_->ce.DoTxn(); impl_->checkFailure(); impl_->pump(); return impl_->lastType;
}
void EGenRuntime::doMaintenanceTransaction() { impl_->dm.DoTxn(); impl_->checkFailure(); }
void EGenRuntime::pumpMarket() { impl_->pump(); }
void EGenRuntime::beginDrain(std::chrono::steady_clock::time_point deadline) {
    impl_->marketSession.setDeadline(deadline);
}
}
