#pragma once

#include "odbc_connection.h"
#include "metrics_collector.h"
#include "egen_runtime.h"
#include <vector>
#include <string>
#include <memory>
#include <atomic>
#include <thread>
#include <condition_variable>

namespace tpcesim {

/**
 * Configuration for workload simulation
 */
struct WorkloadConfig {
    std::string connectionString;
    std::string accessToken;       // Optional: Entra access token for authentication
    std::string commandLine;       // Command line for verbose output
    int numThreads = 1;
    int numIterations = 100;
    int thinkTimeMs = 0;           // Uniform delay between ALL transactions (legacy)
    bool tpceThinkTimes = false;   // Approximate per-transaction think times (0-10 seconds)
    bool usePreparedStatements = false;
    bool useConnectionPooling = false;
    int connectionPoolSize = 10;
    std::vector<std::string> queries;
    std::vector<std::string> warnings;  // Warnings to display/output
    
    // Timeout options (in seconds, 0 = driver default)
    int loginTimeout = 0;          // Connection login timeout
    
    // TPC-E specific settings
    bool tpceMode = false;         // Enable TPC-E transaction mode
    int scaleFactor = 1000;        // Loaded and active EGen customer count
    std::string egenInputPath;
    int daysInitialTrades = 300;
    int egenScaleFactor = 500;     // Customers per nominal tpsE, not customer count
    int64_t startCustomerId = 1;  // Starting customer ID
    bool includeAdminTransactions = false; // Include Data-Maintenance and Trade-Cleanup
    bool recoverPending = false;   // Explicitly restore prior committed market work before measurement
    TPCETransactionMix transactionMix; // Transaction mix ratios
    
    // Verbose mode
    int verboseIntervalSeconds = 0;  // Progress update interval (0=disabled, >0=seconds between updates)
    
    // Output options
    bool jsonOutput = false;          // Output in JSON format
    std::string outputFile;           // Optional: Write all output to file (like sqlcmd -o)
    bool skipRcsiCheck = false;       // Skip READ_COMMITTED_SNAPSHOT/SNAPSHOT validation
};

/**
 * SQL Workload Simulator for ODBC driver testing
 */
class WorkloadSimulator {
public:
    explicit WorkloadSimulator(const WorkloadConfig& config);
    ~WorkloadSimulator();

    // Workload execution
    int run();  // Returns nonzero for any setup, callback, SQL, or drain failure
    void requestStop() noexcept;  // Signal only; the run owner joins workers
    void stop();
    
    // Results
    const MetricsCollector& getMetrics() const { return metrics_; }
    void printSummary() const;

private:
    void workerThread(int threadId);
    void executeWorkload(ODBCConnection& conn, int threadId);
    void executeTPCEWorkload(EGenRuntime& runtime, int threadId);
    void progressMonitorThread();
    void printProgressUpdate();
    void queryServerEdition(ODBCConnection& conn);  // Query server edition in verbose mode
    
    WorkloadConfig config_;
    MetricsCollector metrics_;
    std::atomic<bool> running_;
    std::atomic<bool> cancellationRequested_{false};
    std::vector<std::thread> threads_;
    std::thread progressThread_;
    
    // Progress tracking
    std::atomic<int64_t> totalOperationsCompleted_{0};
    int64_t totalOperationsTarget_;
    std::chrono::steady_clock::time_point workloadStartTime_;
    
    // Connection phase coordination
    std::atomic<int> connectionsCompleted_{0};
    std::atomic<int> successfulConnections_{0};
    std::vector<std::string> connectionMessages_;
    std::mutex connectionMessagesMutex_;
    
    // Thread-safe output mutex
    mutable std::mutex outputMutex_;
    
    // Server Edition (verbose mode only)
    std::string serverEdition_;
    std::atomic<bool> editionQueried_{false};
    std::mutex editionMutex_;
    
    // TPC-E specific components
    EGenTradeLedger tradeLedger_;
    std::mutex coordinationMutex_;
    std::condition_variable coordinationCv_;
    int finishedWorkers_ = 0;
    int launchedWorkers_ = 0;
    bool launchComplete_ = false;
    std::chrono::steady_clock::time_point lastCompletion_{};
    std::atomic<bool> runtimeError_{false};
    EGenWorkerGate startGate_;
};

} // namespace tpcesim
