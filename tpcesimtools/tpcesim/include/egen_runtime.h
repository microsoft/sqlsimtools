#pragma once

#include "tpce_transactions.h"
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <condition_variable>

namespace tpcesim {
struct WorkloadConfig;
class MetricsCollector;

class EGenWorkerGate {
public:
    explicit EGenWorkerGate(int workers) : workers_(workers) {}
    void arrive();
    void waitUntilReady();
    bool waitForRelease();
    void release();
    void cancel();
private:
    const int workers_;
    int ready_ = 0;
    bool released_ = false, cancelled_ = false;
    std::mutex mutex_;
    std::condition_variable cv_;
};

class EGenTradeLedger {
public:
    bool accept(int64_t id, bool limit);
    void trigger(int64_t id);
    void requireProcessing(int64_t id) const;
    void complete(int64_t id);
    size_t processing() const;
    size_t submitted() const;
    bool isPendingLimit(int64_t id) const;
    std::vector<int64_t> pendingLimits() const;
    void noteCompletion(std::chrono::steady_clock::time_point time);
    std::chrono::steady_clock::time_point lastCompletion() const;
    std::atomic<int> generatorsFinished{0};
private:
    struct Trade { bool accepted = false; bool limit = false; bool triggered = false; bool completed = false; };
    mutable std::mutex mutex_;
    std::map<int64_t, Trade> trades_;
    size_t processing_ = 0;
    size_t submitted_ = 0;
    std::chrono::steady_clock::time_point lastCompletion_{};
};

class EGenRuntime {
public:
    EGenRuntime(const WorkloadConfig&, int worker, ODBCConnection&, MetricsCollector&, EGenTradeLedger&);
    ~EGenRuntime();
    void start();
    void prepareRestart(bool recover);
    void setCancellationCheck(std::function<bool()> check);
    TPCETransactionType doCustomerTransaction();
    void doMaintenanceTransaction();
    void pumpMarket();
    void beginDrain(std::chrono::steady_clock::time_point deadline);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
