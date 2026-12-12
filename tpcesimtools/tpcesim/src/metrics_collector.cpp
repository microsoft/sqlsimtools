#include "metrics_collector.h"
#include "tpce_transactions.h"
#include "json_output.h"
#include "timestamp_helper.h"
#include "version.h"
#include <algorithm>
#include <iostream>
#include <iomanip>
#include <numeric>
#include <ctime>
#include <sstream>

namespace tpcesim {

namespace {
std::string formatTimestamp(std::chrono::system_clock::time_point time) {
    auto seconds = std::chrono::time_point_cast<std::chrono::seconds>(time);
    auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(time - seconds);
    auto value = std::chrono::system_clock::to_time_t(seconds);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &value);
#else
    localtime_r(&value, &local);
#endif
    std::ostringstream result;
    result << std::put_time(&local, "%Y-%m-%dT%H:%M:%S")
           << '.' << std::setfill('0') << std::setw(3) << milliseconds.count();
    return result.str();
}
}

MetricsCollector::MetricsCollector() 
    : wallStartTime_(std::chrono::system_clock::now()) {
}

void MetricsCollector::startMeasurement(std::chrono::steady_clock::time_point start) {
    std::lock_guard<std::mutex> lock(measurementMutex_);
    if (measurementStarted_) return;
    startTime_ = start;
    wallStartTime_ = std::chrono::system_clock::now() +
        std::chrono::duration_cast<std::chrono::system_clock::duration>(
            start - std::chrono::steady_clock::now());
    measurementStarted_ = true;
}

void MetricsCollector::stopMeasurement(std::chrono::steady_clock::time_point end) {
    std::lock_guard<std::mutex> lock(measurementMutex_);
    if (!measurementStarted_ || measurementStopped_) return;
    endTime_ = (std::max)(startTime_, end);
    measurementStopped_ = true;
}

void MetricsCollector::setMarketState(uint64_t pendingLimitOrders, uint64_t submittedMarketExecutions,
                                      uint64_t pendingMarketExecutions) {
    std::lock_guard<std::mutex> lock(metadataMutex_);
    marketState_ = {pendingLimitOrders, submittedMarketExecutions, pendingMarketExecutions, true};
}

void MetricsCollector::setEGenSettings(uint64_t customers, uint64_t egenScaleFactor,
                                      uint64_t daysInitialTrades) {
    std::lock_guard<std::mutex> lock(metadataMutex_);
    egenSettings_ = {customers, egenScaleFactor, daysInitialTrades, true};
}

MetricsCollector::MeasurementSnapshot MetricsCollector::getMeasurementSnapshot() const {
    std::lock_guard<std::mutex> lock(measurementMutex_);
    auto elapsed = std::chrono::steady_clock::duration::zero();
    if (measurementStarted_) {
        auto end = measurementStopped_ ? endTime_ : std::chrono::steady_clock::now();
        elapsed = (std::max)(end - startTime_, elapsed);
    }
    return {
        std::chrono::duration<double>(elapsed).count(),
        formatTimestamp(wallStartTime_),
        formatTimestamp(wallStartTime_ +
            std::chrono::duration_cast<std::chrono::system_clock::duration>(elapsed))
    };
}

void MetricsCollector::recordConnection(std::chrono::microseconds duration, bool success) {
    std::lock_guard<std::mutex> lock(connectionMetrics_.mutex);
    connectionMetrics_.durations.push_back(static_cast<double>(duration.count()));
    if (success) {
        connectionMetrics_.successCount.fetch_add(1, std::memory_order_relaxed);
    } else {
        connectionMetrics_.failureCount.fetch_add(1, std::memory_order_relaxed);
    }
}

void MetricsCollector::recordExecution(std::chrono::microseconds duration, bool success) {
    std::lock_guard<std::mutex> lock(executionMetrics_.mutex);
    executionMetrics_.durations.push_back(static_cast<double>(duration.count()));
    if (success) {
        executionMetrics_.successCount.fetch_add(1, std::memory_order_relaxed);
    } else {
        executionMetrics_.failureCount.fetch_add(1, std::memory_order_relaxed);
    }
}

void MetricsCollector::recordFetch(std::chrono::microseconds duration, bool success) {
    std::lock_guard<std::mutex> lock(fetchMetrics_.mutex);
    fetchMetrics_.durations.push_back(static_cast<double>(duration.count()));
    if (success) {
        fetchMetrics_.successCount.fetch_add(1, std::memory_order_relaxed);
    } else {
        fetchMetrics_.failureCount.fetch_add(1, std::memory_order_relaxed);
    }
}

void MetricsCollector::recordError(const std::string& error, const std::string& errorType) {
    totalErrors_.fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(errorMutex_);
    recentErrors_.push_back(ErrorEntry(errorType, JsonOutput::getIsoTimestamp(), error));
    if (recentErrors_.size() > 100) {
        recentErrors_.erase(recentErrors_.begin());
    }
}

MetricsCollector::Statistics MetricsCollector::calculateStats(const MetricData& data) const {
    Statistics stats;
    
    std::lock_guard<std::mutex> lock(data.mutex);
    
    stats.count = data.durations.size();
    stats.successCount = data.successCount.load(std::memory_order_relaxed);
    stats.failureCount = data.failureCount.load(std::memory_order_relaxed);
    
    if (stats.count == 0) {
        return stats;
    }
    
    // Calculate average
    double sum = std::accumulate(data.durations.begin(), data.durations.end(), 0.0);
    stats.avgMicroseconds = sum / stats.count;
    
    // Calculate min/max
    stats.minMicroseconds = *std::min_element(data.durations.begin(), data.durations.end());
    stats.maxMicroseconds = *std::max_element(data.durations.begin(), data.durations.end());
    
    // Calculate percentiles
    std::vector<double> sorted = data.durations;
    std::sort(sorted.begin(), sorted.end());
    
    stats.p50Microseconds = sorted[sorted.size() * 50 / 100];
    stats.p95Microseconds = sorted[sorted.size() * 95 / 100];
    stats.p99Microseconds = sorted[sorted.size() * 99 / 100];
    
    return stats;
}

MetricsCollector::Statistics MetricsCollector::getConnectionStats() const {
    return calculateStats(connectionMetrics_);
}

MetricsCollector::Statistics MetricsCollector::getExecutionStats() const {
    return calculateStats(executionMetrics_);
}

MetricsCollector::Statistics MetricsCollector::getFetchStats() const {
    return calculateStats(fetchMetrics_);
}

std::vector<ErrorEntry> MetricsCollector::getRecentErrors(size_t count) const {
    std::lock_guard<std::mutex> lock(errorMutex_);
    size_t start = recentErrors_.size() > count ? recentErrors_.size() - count : 0;
    return std::vector<ErrorEntry>(recentErrors_.begin() + start, recentErrors_.end());
}

void MetricsCollector::reset() {
    {
        std::lock_guard<std::mutex> lock(connectionMetrics_.mutex);
        connectionMetrics_.durations.clear();
        connectionMetrics_.successCount = 0;
        connectionMetrics_.failureCount = 0;
    }
    {
        std::lock_guard<std::mutex> lock(executionMetrics_.mutex);
        executionMetrics_.durations.clear();
        executionMetrics_.successCount = 0;
        executionMetrics_.failureCount = 0;
    }
    {
        std::lock_guard<std::mutex> lock(fetchMetrics_.mutex);
        fetchMetrics_.durations.clear();
        fetchMetrics_.successCount = 0;
        fetchMetrics_.failureCount = 0;
    }
    {
        std::lock_guard<std::mutex> lock(errorMutex_);
        recentErrors_.clear();
    }
    {
        std::lock_guard<std::mutex> lock(transactionMetricsMutex_);
        transactionMetrics_.clear();
    }
    totalErrors_ = 0;
    totalWarnings_ = 0;
    warnings_.clear();
    {
        std::lock_guard<std::mutex> lock(metadataMutex_);
        marketState_ = {};
        egenSettings_ = {};
    }
    {
        std::lock_guard<std::mutex> lock(measurementMutex_);
        startTime_ = {};
        endTime_ = {};
        wallStartTime_ = std::chrono::system_clock::now();
        measurementStarted_ = false;
        measurementStopped_ = false;
    }
}

void MetricsCollector::printSummary() const {
    auto elapsed = getElapsedSeconds();
    
    TS_OUT << std::string(70, '=') << std::endl;
    TS_OUT << "ODBC Driver Performance Metrics Summary" << std::endl;
    TS_OUT << std::string(70, '=') << std::endl;
    TS_OUT << "Total Runtime: " << elapsed << " seconds" << std::endl;
    
    auto printStats = [](const std::string& name, const Statistics& stats) {
        TS_OUT << name << ":" << std::endl;
        TS_OUT << "Total Operations: " << stats.count << std::endl;
        TS_OUT << "Successful: " << stats.successCount 
                  << " (" << (stats.count > 0 ? (100.0 * stats.successCount / stats.count) : 0) << "%)" << std::endl;
        TS_OUT << "Failed: " << stats.failureCount << std::endl;
        
        if (stats.count > 0) {
            TS_OUT << std::fixed << std::setprecision(2);
            TS_OUT << "Avg Latency: " << stats.avgMicroseconds / 1000.0 << " ms" << std::endl;
            TS_OUT << "Min Latency: " << stats.minMicroseconds / 1000.0 << " ms" << std::endl;
            TS_OUT << "Max Latency: " << stats.maxMicroseconds / 1000.0 << " ms" << std::endl;
            TS_OUT << "P50 Latency: " << stats.p50Microseconds / 1000.0 << " ms" << std::endl;
            TS_OUT << "P95 Latency: " << stats.p95Microseconds / 1000.0 << " ms" << std::endl;
            TS_OUT << "P99 Latency: " << stats.p99Microseconds / 1000.0 << " ms" << std::endl;
        }
        TS_OUT << std::endl;
    };
    
    printStats("Connection Operations", getConnectionStats());
    printStats("Query Execution Operations", getExecutionStats());
    printStats("Fetch Operations", getFetchStats());
    
    TS_OUT << "Total Errors: " << totalErrors_.load(std::memory_order_relaxed) << std::endl;
    
    auto errors = getRecentErrors(5);
    if (!errors.empty()) {
        TS_OUT << "Recent Errors (last " << errors.size() << "):" << std::endl;
        for (size_t i = 0; i < errors.size(); ++i) {
            TS_OUT << "" << (i + 1) << ". " << errors[i].message << std::endl;
        }
    }
    
    TS_OUT << std::string(70, '=') << std::endl;
}

// TPC-E specific metrics methods

void MetricsCollector::recordTransaction(TPCETransactionType type, 
                                        std::chrono::microseconds duration, bool success) {
    int typeIndex = static_cast<int>(type);
    
    std::lock_guard<std::mutex> lock(transactionMetricsMutex_);
    
    auto& metrics = transactionMetrics_[typeIndex];
    
    std::lock_guard<std::mutex> metricsLock(metrics.mutex);
    metrics.durations.push_back(static_cast<double>(duration.count()));
    
    if (success) {
        metrics.successCount.fetch_add(1, std::memory_order_relaxed);
    } else {
        metrics.failureCount.fetch_add(1, std::memory_order_relaxed);
    }
}

MetricsCollector::Statistics MetricsCollector::getTransactionStats(TPCETransactionType type) const {
    int typeIndex = static_cast<int>(type);
    
    std::lock_guard<std::mutex> lock(transactionMetricsMutex_);
    
    auto it = transactionMetrics_.find(typeIndex);
    if (it == transactionMetrics_.end()) {
        return Statistics();
    }
    
    return calculateStats(it->second);
}

std::map<int, MetricsCollector::Statistics> MetricsCollector::getAllTransactionStats() const {
    std::map<int, Statistics> results;
    
    std::lock_guard<std::mutex> lock(transactionMetricsMutex_);
    
    for (const auto& pair : transactionMetrics_) {
        results[pair.first] = calculateStats(pair.second);
    }
    
    return results;
}

double MetricsCollector::getTPSE() const {
    double elapsed = getElapsedSeconds();
    if (elapsed == 0.0) return 0.0;
    std::lock_guard<std::mutex> lock(transactionMetricsMutex_);
    auto result = transactionMetrics_.find(static_cast<int>(TPCETransactionType::TRADE_RESULT));
    return result == transactionMetrics_.end() ? 0.0 :
        result->second.successCount.load(std::memory_order_relaxed) / elapsed;
}

double MetricsCollector::getWorkloadThroughput() const {
    double elapsed = getElapsedSeconds();
    if (elapsed == 0.0) return 0.0;
    
    uint64_t totalTransactions = 0;
    std::lock_guard<std::mutex> lock(transactionMetricsMutex_);
    
    for (const auto& pair : transactionMetrics_) {
        totalTransactions += pair.second.successCount.load();
    }
    
    return totalTransactions / elapsed;
}

double MetricsCollector::getElapsedSeconds() const {
    return getMeasurementSnapshot().elapsedSeconds;
}

void MetricsCollector::printTPCESummary() const {
    auto elapsed = getElapsedSeconds();
    MarketState marketState;
    EGenSettings egenSettings;
    {
        std::lock_guard<std::mutex> lock(metadataMutex_);
        marketState = marketState_;
        egenSettings = egenSettings_;
    }
    
    TS_OUT << std::string(85, '=') << std::endl;
    TS_OUT << "TPC-E-inspired Workload Results (not an official TPC-E benchmark)" << std::endl;
    TS_OUT << std::string(85, '=') << std::endl;
    
    if (egenSettings.supplied) {
        TS_OUT << "Workload Generator: TPC-E EGen 1.14.0" << std::endl;
        TS_OUT << "EGen Customers: " << egenSettings.customers << std::endl;
        TS_OUT << "EGen Customers per tpsE: " << egenSettings.customersPerTPSE << std::endl;
        TS_OUT << "EGen Initial Trade Days: " << egenSettings.initialTradeDays << std::endl;
    }
    if (marketState.supplied) {
        TS_OUT << "Pending Limit Orders: " << marketState.pendingLimitOrders << std::endl;
        TS_OUT << "Submitted Market Executions: " << marketState.submittedMarketExecutions << std::endl;
        TS_OUT << "Pending Submitted Trades: " << marketState.pendingMarketExecutions << std::endl;
    }

    // Show server edition if available (verbose mode)
    if (!serverEdition_.empty()) {
        TS_OUT << "Server Edition: " << serverEdition_ << std::endl;
    }
    
    TS_OUT << "Total Runtime: " << std::fixed << std::setprecision(2) << elapsed << " seconds" << std::endl;
    
    // Overall metrics
    uint64_t totalSuccess = 0;
    uint64_t totalFailures = 0;
    
    auto allStats = getAllTransactionStats();
    
    for (const auto& pair : allStats) {
        totalSuccess += pair.second.successCount;
        totalFailures += pair.second.failureCount;
    }
    auto tradeResult = allStats.find(static_cast<int>(TPCETransactionType::TRADE_RESULT));
    uint64_t completedTradeResults = tradeResult == allStats.end() ? 0 : tradeResult->second.successCount;
    
    TS_OUT << "Overall Metrics:" << std::endl;
    TS_OUT << "Total Transactions: " << (totalSuccess + totalFailures) << std::endl;
    TS_OUT << "Successful: " << totalSuccess << std::endl;
    TS_OUT << "Failed: " << totalFailures << std::endl;
    if (totalWarnings_.load(std::memory_order_relaxed) > 0) {
        TS_OUT << "Warnings: " << totalWarnings_.load(std::memory_order_relaxed) << std::endl;
    }
    TS_OUT << "Completed Trade-Result/sec: " << std::fixed << std::setprecision(2)
              << (elapsed > 0.0 ? completedTradeResults / elapsed : 0.0) << std::endl;
    TS_OUT << "Throughput (transactions/sec): " << std::fixed << std::setprecision(2)
              << (elapsed > 0.0 ? totalSuccess / elapsed : 0.0) << std::endl;
    TS_OUT << std::endl;
    
    // Per-transaction type breakdown
    TS_OUT << std::string(85, '-') << std::endl;
    TS_OUT << "Per-Transaction Type Breakdown:" << std::endl;
    TS_OUT << std::string(85, '-') << std::endl;
    
    TS_OUT << std::left << std::setw(25) << "Transaction Type" 
              << std::right << std::setw(10) << "Count"
              << std::setw(10) << "Success"
              << std::setw(10) << "Avg(ms)"
              << std::setw(10) << "P50(ms)"
              << std::setw(10) << "P95(ms)"
              << std::setw(10) << "P99(ms)"
              << std::endl;
    TS_OUT << std::string(85, '-') << std::endl;
    
    for (const auto& pair : allStats) {
        TPCETransactionType type = static_cast<TPCETransactionType>(pair.first);
        const auto& stats = pair.second;
        
        if (stats.count == 0) continue;
        
        TS_OUT << std::left << std::setw(25) << TransactionTypeName(type)
                  << std::right << std::fixed << std::setprecision(2)
                  << std::setw(10) << stats.count
                  << std::setw(10) << stats.successCount
                  << std::setw(10) << (stats.avgMicroseconds / 1000.0)
                  << std::setw(10) << (stats.p50Microseconds / 1000.0)
                  << std::setw(10) << (stats.p95Microseconds / 1000.0)
                  << std::setw(10) << (stats.p99Microseconds / 1000.0)
                  << std::endl;
    }
    
    TS_OUT << std::string(85, '=') << std::endl;
    
    // Errors
    if (totalErrors_.load(std::memory_order_relaxed) > 0) {
        TS_OUT << "Total Errors: " << totalErrors_.load(std::memory_order_relaxed) << std::endl;
        
        auto errors = getRecentErrors(5);
        if (!errors.empty()) {
            TS_OUT << "Recent Errors (last " << errors.size() << "):" << std::endl;
            for (size_t i = 0; i < errors.size(); ++i) {
                TS_OUT << "" << (i + 1) << ". " << errors[i].message << std::endl;
            }
        }
        TS_OUT << std::endl;
    }
}

void MetricsCollector::printTPCEJsonMetrics(bool verbose) const {
    const auto measurement = getMeasurementSnapshot();
    double elapsedSeconds = measurement.elapsedSeconds;
    MarketState marketState;
    EGenSettings egenSettings;
    {
        std::lock_guard<std::mutex> lock(metadataMutex_);
        marketState = marketState_;
        egenSettings = egenSettings_;
    }
    
    // Collect all transaction statistics
    std::map<int, Statistics> allStats = getAllTransactionStats();
    
    // Calculate totals
    int64_t totalSuccess = 0;
    int64_t totalFailures = 0;
    for (const auto& pair : allStats) {
        totalSuccess += pair.second.successCount;
        totalFailures += pair.second.failureCount;
    }
    
    auto tradeResult = allStats.find(static_cast<int>(TPCETransactionType::TRADE_RESULT));
    uint64_t completedTradeResults = tradeResult == allStats.end() ? 0 : tradeResult->second.successCount;
    double tradeResultsPerSecond = elapsedSeconds > 0.0 ? completedTradeResults / elapsedSeconds : 0.0;
    double workloadThroughput = elapsedSeconds > 0.0 ? totalSuccess / elapsedSeconds : 0.0;
    int64_t totalErrors = totalErrors_.load(std::memory_order_relaxed);
    int64_t totalWarnings = totalWarnings_.load(std::memory_order_relaxed);
    
    // Start JSON output (no timestamps - must be valid JSON)
    std::cout << "{\n";
    std::cout << "  \"version\": \"" << TPCESIM_VERSION << "\",\n";
    std::cout << "  \"official_tpce_result\": false,\n";
    std::cout << "  \"throughput_metric\": \"committed_trade_results_per_second\",\n";
    std::cout << "  \"start_time\": \"" << measurement.startTime << "\",\n";
    std::cout << "  \"end_time\": \"" << measurement.endTime << "\",\n";
    std::cout << "  \"elapsed_seconds\": " << std::fixed << std::setprecision(9) << elapsedSeconds << ",\n";
    
    // Include server edition in verbose mode
    if (verbose && !serverEdition_.empty()) {
        std::cout << "  \"server_edition\": \"" << JsonOutput::escapeJson(serverEdition_) << "\",\n";
    }
    
    std::cout << "  \"trade_results_per_second\": " << std::fixed << std::setprecision(9) << tradeResultsPerSecond << ",\n";
    std::cout << "  \"completed_trade_results\": " << completedTradeResults << ",\n";
    std::cout << "  \"tpsE\": " << tradeResultsPerSecond << ",\n";
    std::cout << "  \"workload_transactions_per_second\": " << workloadThroughput << ",\n";
    if (egenSettings.supplied) {
        std::cout << "  \"workload_generator\": {\n";
        std::cout << "    \"name\": \"TPC-E EGen\",\n";
        std::cout << "    \"version\": \"1.14.0\",\n";
        std::cout << "    \"customers\": " << egenSettings.customers << ",\n";
        std::cout << "    \"customers_per_tpse\": " << egenSettings.customersPerTPSE << ",\n";
        std::cout << "    \"initial_trade_days\": " << egenSettings.initialTradeDays << "\n";
        std::cout << "  },\n";
    }
    if (marketState.supplied) {
        std::cout << "  \"pending_limit_orders\": " << marketState.pendingLimitOrders << ",\n";
        std::cout << "  \"submitted_market_executions\": " << marketState.submittedMarketExecutions << ",\n";
        std::cout << "  \"pending_market_executions\": " << marketState.pendingMarketExecutions << ",\n";
        std::cout << "  \"pending_submitted_trades\": " << marketState.pendingMarketExecutions << ",\n";
    }
    std::cout << "  \"total_transactions\": " << (totalSuccess + totalFailures) << ",\n";
    std::cout << "  \"successful_transactions\": " << totalSuccess << ",\n";
    std::cout << "  \"failed_transactions\": " << totalFailures << ",\n";
    if (totalWarnings > 0) {
        std::cout << "  \"total_warnings\": " << totalWarnings << ",\n";
    }
    
    // Verbose mode: add connection and operation statistics
    if (verbose) {
        auto connStats = getConnectionStats();
        auto execStats = getExecutionStats();
        
        std::cout << "  \"connection_operations\": {\n";
        std::cout << "    \"total\": " << connStats.count << ",\n";
        std::cout << "    \"successful\": " << connStats.successCount << ",\n";
        std::cout << "    \"failed\": " << connStats.failureCount << ",\n";
        if (connStats.count > 0) {
            std::cout << "    \"avg_latency_ms\": " << std::fixed << std::setprecision(2) << (connStats.avgMicroseconds / 1000.0) << ",\n";
            std::cout << "    \"min_latency_ms\": " << std::fixed << std::setprecision(2) << (connStats.minMicroseconds / 1000.0) << ",\n";
            std::cout << "    \"max_latency_ms\": " << std::fixed << std::setprecision(2) << (connStats.maxMicroseconds / 1000.0) << ",\n";
            std::cout << "    \"p50_latency_ms\": " << std::fixed << std::setprecision(2) << (connStats.p50Microseconds / 1000.0) << ",\n";
            std::cout << "    \"p95_latency_ms\": " << std::fixed << std::setprecision(2) << (connStats.p95Microseconds / 1000.0) << ",\n";
            std::cout << "    \"p99_latency_ms\": " << std::fixed << std::setprecision(2) << (connStats.p99Microseconds / 1000.0) << "\n";
        } else {
            std::cout << "    \"avg_latency_ms\": 0\n";
        }
        std::cout << "  },\n";
        
        std::cout << "  \"execution_operations\": {\n";
        std::cout << "    \"total\": " << execStats.count << ",\n";
        std::cout << "    \"successful\": " << execStats.successCount << ",\n";
        std::cout << "    \"failed\": " << execStats.failureCount << ",\n";
        if (execStats.count > 0) {
            std::cout << "    \"avg_latency_ms\": " << std::fixed << std::setprecision(2) << (execStats.avgMicroseconds / 1000.0) << ",\n";
            std::cout << "    \"min_latency_ms\": " << std::fixed << std::setprecision(2) << (execStats.minMicroseconds / 1000.0) << ",\n";
            std::cout << "    \"max_latency_ms\": " << std::fixed << std::setprecision(2) << (execStats.maxMicroseconds / 1000.0) << ",\n";
            std::cout << "    \"p50_latency_ms\": " << std::fixed << std::setprecision(2) << (execStats.p50Microseconds / 1000.0) << ",\n";
            std::cout << "    \"p95_latency_ms\": " << std::fixed << std::setprecision(2) << (execStats.p95Microseconds / 1000.0) << ",\n";
            std::cout << "    \"p99_latency_ms\": " << std::fixed << std::setprecision(2) << (execStats.p99Microseconds / 1000.0) << "\n";
        } else {
            std::cout << "    \"avg_latency_ms\": 0\n";
        }
        std::cout << "  },\n";
        
        // Calculate throughput over time (if we had more than 5 seconds of data)
        if (elapsedSeconds > 5.0) {
            std::cout << "  \"performance_metrics\": {\n";
            std::cout << "    \"avg_latency_ms\": " << std::fixed << std::setprecision(2) << (execStats.avgMicroseconds / 1000.0) << ",\n";
            std::cout << "    \"throughput_per_second\": " << std::fixed << std::setprecision(9) << workloadThroughput << "\n";
            std::cout << "  },\n";
        }
    }
    
    // Transaction details array
    std::cout << "  \"transactions\": [\n";
    bool firstTxn = true;
    for (const auto& pair : allStats) {
        TPCETransactionType type = static_cast<TPCETransactionType>(pair.first);
        const auto& stats = pair.second;
        
        if (stats.count == 0) continue;
        
        if (!firstTxn) std::cout << ",\n";
        firstTxn = false;
        
        std::cout << "    {\n";
        std::cout << "      \"type\": \"" << JsonOutput::escapeJson(TransactionTypeName(type)) << "\",\n";
        std::cout << "      \"count\": " << stats.count << ",\n";
        std::cout << "      \"successful\": " << stats.successCount << ",\n";
        std::cout << "      \"failed\": " << stats.failureCount << ",\n";
        
        if (verbose) {
            // More detailed metrics in verbose mode
            std::cout << "      \"success_rate\": " << std::fixed << std::setprecision(2) 
                      << (stats.count > 0 ? (stats.successCount * 100.0 / stats.count) : 0.0) << ",\n";
            std::cout << "      \"transactions_per_second\": " << std::fixed << std::setprecision(9) 
                      << (elapsedSeconds > 0 ? (stats.successCount / elapsedSeconds) : 0.0) << ",\n";
        }
        
        std::cout << "      \"avg_microseconds\": " << std::fixed << std::setprecision(2) << stats.avgMicroseconds << ",\n";
        std::cout << "      \"avg_milliseconds\": " << std::fixed << std::setprecision(2) << (stats.avgMicroseconds / 1000.0) << ",\n";
        std::cout << "      \"min_microseconds\": " << std::fixed << std::setprecision(2) << stats.minMicroseconds << ",\n";
        std::cout << "      \"max_microseconds\": " << std::fixed << std::setprecision(2) << stats.maxMicroseconds << ",\n";
        std::cout << "      \"p50_microseconds\": " << std::fixed << std::setprecision(2) << stats.p50Microseconds << ",\n";
        std::cout << "      \"p95_microseconds\": " << std::fixed << std::setprecision(2) << stats.p95Microseconds << ",\n";
        std::cout << "      \"p99_microseconds\": " << std::fixed << std::setprecision(2) << stats.p99Microseconds << "\n";
        std::cout << "    }";
    }
    std::cout << "\n  ]";
    
    // Errors block with total count and list of structured error entries
    auto errors = getRecentErrors(verbose ? 10 : 5);
    std::cout << ",\n  \"errors\": {\n";
    std::cout << "    \"total\": " << totalErrors << ",\n";
    std::cout << "    \"list\": [";
    if (!errors.empty()) {
        std::cout << "\n";
        for (size_t i = 0; i < errors.size(); ++i) {
            const auto& err = errors[i];
            std::cout << "      {\n";
            std::cout << "        \"type\": \"" << JsonOutput::escapeJson(err.type) << "\",\n";
            std::cout << "        \"timestamp\": \"" << JsonOutput::escapeJson(err.timestamp) << "\",\n";
            std::cout << "        \"message\": \"" << JsonOutput::escapeJson(err.message) << "\"\n";
            std::cout << "      }";
            if (i < errors.size() - 1) std::cout << ",";
            std::cout << "\n";
        }
        std::cout << "    ";
    }
    std::cout << "]\n";
    std::cout << "  }";
    
    // Add warnings array if any exist
    if (!warnings_.empty()) {
        std::cout << ",\n  \"warnings\": [\n";
        for (size_t i = 0; i < warnings_.size(); ++i) {
            std::cout << "    \"" << JsonOutput::escapeJson(warnings_[i]) << "\"";
            if (i < warnings_.size() - 1) std::cout << ",";
            std::cout << "\n";
        }
        std::cout << "  ]";
    }
    
    std::cout << ",\n  \"success\": " << (totalErrors == 0 ? "true" : "false") << "\n";
    std::cout << "}\n";
    std::cout << std::flush;
}

} // namespace tpcesim
