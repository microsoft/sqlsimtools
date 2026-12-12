#pragma once

#include <chrono>
#include <atomic>
#include <vector>
#include <mutex>
#include <string>
#include <map>
#include "json_output.h"  // For ErrorEntry

namespace tpcesim {

// Forward declaration
enum class TPCETransactionType;

/**
 * Thread-safe metrics collection for performance analysis
 */
class MetricsCollector {
public:
    MetricsCollector();

    // Record operations
    void recordConnection(std::chrono::microseconds duration, bool success);
    void recordExecution(std::chrono::microseconds duration, bool success);
    void recordFetch(std::chrono::microseconds duration, bool success);
    void recordError(const std::string& error, const std::string& errorType = "sql_error");
    
    // TPC-E specific: record transaction execution
    void recordTransaction(TPCETransactionType type, std::chrono::microseconds duration, bool success);

    // Aggregate statistics
    struct Statistics {
        uint64_t count = 0;
        uint64_t successCount = 0;
        uint64_t failureCount = 0;
        double avgMicroseconds = 0.0;
        double minMicroseconds = 0.0;
        double maxMicroseconds = 0.0;
        double p50Microseconds = 0.0;
        double p95Microseconds = 0.0;
        double p99Microseconds = 0.0;
    };

    Statistics getConnectionStats() const;
    Statistics getExecutionStats() const;
    Statistics getFetchStats() const;
    
    // TPC-E specific: get per-transaction statistics
    Statistics getTransactionStats(TPCETransactionType type) const;
    std::map<int, Statistics> getAllTransactionStats() const;
    
    // Call at coordinated worker release and last work completion. Reset before reuse.
    void startMeasurement(std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now());
    void stopMeasurement(std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now());

    // Successful committed Trade-Result/sec; not official TPC-E tpsE.
    double getTPSE() const;
    double getWorkloadThroughput() const;
    double getElapsedSeconds() const;
    void setMarketState(uint64_t pendingLimitOrders, uint64_t submittedMarketExecutions,
                        uint64_t pendingMarketExecutions);
    void setEGenSettings(uint64_t customers, uint64_t egenScaleFactor, uint64_t daysInitialTrades);
    
    // Server info (verbose mode)
    void setServerEdition(const std::string& edition) { serverEdition_ = edition; }
    const std::string& getServerEdition() const { return serverEdition_; }
    
    // Warnings collection
    void addWarning(const std::string& warning) { warnings_.push_back(warning); }
    void setWarnings(const std::vector<std::string>& warnings) { warnings_ = warnings; }
    const std::vector<std::string>& getWarnings() const { return warnings_; }
    void recordWarningCount(int count) { totalWarnings_.fetch_add(count, std::memory_order_relaxed); }
    uint64_t getTotalWarnings() const { return totalWarnings_.load(std::memory_order_relaxed); }
    
    uint64_t getTotalErrors() const { return totalErrors_.load(std::memory_order_relaxed); }
    std::vector<ErrorEntry> getRecentErrors(size_t count = 10) const;

    void reset();
    void printSummary() const;
    void printTPCESummary() const; // TPC-E specific summary
    void printTPCEJsonMetrics(bool verbose = false) const; // TPC-E JSON output (verbose adds detailed metrics)

private:
    struct MetricData {
        std::vector<double> durations;
        std::atomic<uint64_t> successCount{0};
        std::atomic<uint64_t> failureCount{0};
        mutable std::mutex mutex;
    };

    Statistics calculateStats(const MetricData& data) const;

    struct MeasurementSnapshot {
        double elapsedSeconds;
        std::string startTime;
        std::string endTime;
    };
    MeasurementSnapshot getMeasurementSnapshot() const;

    MetricData connectionMetrics_;
    MetricData executionMetrics_;
    MetricData fetchMetrics_;
    
    // TPC-E specific: per-transaction-type metrics
    std::map<int, MetricData> transactionMetrics_;
    mutable std::mutex transactionMetricsMutex_;
    
    std::atomic<uint64_t> totalErrors_{0};
    std::atomic<uint64_t> totalWarnings_{0};
    mutable std::mutex errorMutex_;
    std::vector<ErrorEntry> recentErrors_;
    
    mutable std::mutex measurementMutex_;
    std::chrono::steady_clock::time_point startTime_{};
    std::chrono::steady_clock::time_point endTime_{};
    std::chrono::system_clock::time_point wallStartTime_;
    bool measurementStarted_ = false;
    bool measurementStopped_ = false;

    struct MarketState {
        uint64_t pendingLimitOrders = 0;
        uint64_t submittedMarketExecutions = 0;
        uint64_t pendingMarketExecutions = 0;
        bool supplied = false;
    };
    struct EGenSettings {
        uint64_t customers = 0;
        uint64_t customersPerTPSE = 0;
        uint64_t initialTradeDays = 0;
        bool supplied = false;
    };
    mutable std::mutex metadataMutex_;
    MarketState marketState_;
    EGenSettings egenSettings_;
    
    // Server info (verbose mode)
    std::string serverEdition_;
    
    // Warnings collection
    std::vector<std::string> warnings_;
};

} // namespace tpcesim
