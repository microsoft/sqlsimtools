#include "metrics_collector.h"
#include "tpce_transactions.h"
#include <iostream>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using tpcesim::MetricsCollector;
using tpcesim::TPCETransactionType;
using namespace std::chrono;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void requireNear(double actual, double expected, const char* message) {
    require(std::abs(actual - expected) < 1e-9, message);
}

std::string json(const MetricsCollector& metrics) {
    std::ostringstream output;
    auto previous = std::cout.rdbuf(output.rdbuf());
    metrics.printTPCEJsonMetrics(true);
    std::cout.rdbuf(previous);
    return output.str();
}

void checkMeasurementLifecycle() {
    MetricsCollector metrics;
    const auto start = steady_clock::now() - seconds(20);
    metrics.stopMeasurement(start);
    metrics.recordTransaction(TPCETransactionType::TRADE_RESULT, microseconds(1), true);
    requireNear(metrics.getElapsedSeconds(), 0.0, "Not-started elapsed must be zero");
    requireNear(metrics.getTPSE(), 0.0, "Not-started primary rate must be zero");
    requireNear(metrics.getWorkloadThroughput(), 0.0, "Not-started aggregate rate must be zero");
    metrics.reset();
    require(metrics.getAllTransactionStats().empty(), "Reset must clear all transaction types");

    metrics.recordConnection(microseconds(100), true);
    metrics.recordExecution(microseconds(200), false);
    metrics.recordFetch(microseconds(300), true);
    metrics.recordError("setup error");
    metrics.addWarning("setup warning");
    metrics.recordWarningCount(1);
    metrics.startMeasurement(start);
    require(metrics.getConnectionStats().successCount == 1, "Start must preserve connections");
    require(metrics.getTotalErrors() == 1 && metrics.getRecentErrors().size() == 1,
            "Start must preserve errors");
    require(metrics.getTotalWarnings() == 1 && metrics.getWarnings().size() == 1,
            "Start must preserve warnings");
    metrics.recordTransaction(TPCETransactionType::TRADE_ORDER, microseconds(1000), true);
    metrics.recordTransaction(TPCETransactionType::MARKET_WATCH, microseconds(1000), true);
    metrics.recordTransaction(TPCETransactionType::TRADE_RESULT, microseconds(1000), false);
    metrics.stopMeasurement(start + milliseconds(1250));
    requireNear(metrics.getElapsedSeconds(), 1.25, "Fractional interval must be preserved");
    requireNear(metrics.getTPSE(), 0.0, "Only successful Trade-Result may raise the primary rate");
    requireNear(metrics.getWorkloadThroughput(), 1.6, "Aggregate rate must count other successes");
    auto frozen = json(metrics);
    metrics.stopMeasurement(start + seconds(100));
    metrics.startMeasurement(start + seconds(200));
    require(json(metrics) == frozen, "Repeated start/stop and reporting must not change stopped metrics");

    metrics.reset();
    require(metrics.getAllTransactionStats().empty(), "Reset must clear transaction failures and successes");
    require(metrics.getConnectionStats().count == 0 && metrics.getExecutionStats().count == 0 &&
            metrics.getFetchStats().count == 0, "Reset must clear operation metrics");
    require(metrics.getTotalErrors() == 0 && metrics.getRecentErrors().empty() &&
            metrics.getTotalWarnings() == 0 && metrics.getWarnings().empty(),
            "Reset must clear errors and warnings");
    metrics.startMeasurement(start);
    metrics.stopMeasurement(start);
    requireNear(metrics.getElapsedSeconds(), 0.0, "Zero interval must remain zero");
    requireNear(metrics.getTPSE(), 0.0, "Zero interval primary rate must be zero");
    requireNear(metrics.getWorkloadThroughput(), 0.0, "Zero interval aggregate rate must be zero");
}
}

int runFixture(int argc, char* argv[]) {
    checkMeasurementLifecycle();
    tpcesim::MetricsCollector metrics;
    const auto start = std::chrono::steady_clock::now() - std::chrono::seconds(20);
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "-json-empty") {
        metrics.printTPCEJsonMetrics(true);
        return 0;
    }
    metrics.startMeasurement(start);
    metrics.recordTransaction(tpcesim::TPCETransactionType::TRADE_ORDER,
                              std::chrono::microseconds(1000), true);
    metrics.recordTransaction(tpcesim::TPCETransactionType::TRADE_ORDER,
                              std::chrono::microseconds(2000), false);
    metrics.recordTransaction(tpcesim::TPCETransactionType::MARKET_WATCH,
                              std::chrono::microseconds(3000), true);
    metrics.recordTransaction(tpcesim::TPCETransactionType::TRADE_RESULT,
                              std::chrono::microseconds(4000), true);
    metrics.recordTransaction(tpcesim::TPCETransactionType::TRADE_RESULT,
                              std::chrono::microseconds(5000), false);
    metrics.setMarketState(2, 3, 0);
    metrics.setEGenSettings(1000, 500, 300);
    metrics.stopMeasurement(mode == "-json-zero" ? start : start + std::chrono::milliseconds(1250));
    if (mode == "-json-zero") {
        requireNear(metrics.getTPSE(), 0.0, "Successful results with zero interval must have zero rate");
        requireNear(metrics.getWorkloadThroughput(), 0.0, "Aggregate with zero interval must have zero rate");
        metrics.printTPCEJsonMetrics(true);
        return 0;
    }
    requireNear(metrics.getTPSE(), 0.8, "Primary rate must count one committed Trade-Result");
    requireNear(metrics.getWorkloadThroughput(), 2.4, "Aggregate rate must count three successes");
    const auto frozen = json(metrics);
    metrics.stopMeasurement(start + std::chrono::hours(1));
    require(json(metrics) == frozen, "Final JSON must use the frozen interval and timestamps");
    if (mode == "-json") {
        metrics.printTPCEJsonMetrics(true);
    } else {
        metrics.printTPCESummary();
    }
    metrics.reset();
    const auto resetOutput = json(metrics);
    require(resetOutput.find("\"pending_limit_orders\"") == std::string::npos &&
            resetOutput.find("\"submitted_market_executions\"") == std::string::npos &&
            resetOutput.find("\"pending_market_executions\"") == std::string::npos &&
            resetOutput.find("\"pending_submitted_trades\"") == std::string::npos &&
            resetOutput.find("\"workload_generator\"") == std::string::npos,
            "Reset must clear the previous run's optional provenance and market ledger state");
    metrics.startMeasurement(start);
    metrics.recordTransaction(TPCETransactionType::MARKET_WATCH, std::chrono::microseconds(1), true);
    metrics.stopMeasurement(start + std::chrono::milliseconds(1250));
    requireNear(metrics.getTPSE(), 0.0, "Reset must not retain old committed Trade-Results");
    requireNear(metrics.getWorkloadThroughput(), 0.8, "Reset must not retain old aggregate successes");
    return 0;
}

int main(int argc, char* argv[]) {
    try {
        return runFixture(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "Metrics regression failed: " << error.what() << '\n';
        return 1;
    }
}
