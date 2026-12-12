#include "workload_simulator.h"
#include "tpce_transactions.h"
#include "database_validator.h"
#include "timestamp_helper.h"
#include "json_output.h"
#include "version.h"
#include "egen_sql_adapter.h"
#include <iostream>
#include <sstream>
#include <thread>
#include <chrono>
#include <iomanip>
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace tpcesim {

// Helper function to output JSON error response
// errorType: "tool_error" for parameter/config errors, "sql_error" for connection/database errors
static void outputJsonError(const std::vector<std::string>& errors, const std::string& errorType = "sql_error") {
    std::string timestamp = JsonOutput::getIsoTimestamp();
    std::cout << "{\n";
    std::cout << "  \"version\": \"" << TPCESIM_VERSION << "\",\n";
    std::cout << "  \"start_time\": \"" << timestamp << "\",\n";
    std::cout << "  \"end_time\": \"" << timestamp << "\",\n";
    std::cout << "  \"errors\": {\n";
    std::cout << "    \"total\": " << errors.size() << ",\n";
    std::cout << "    \"list\": [";
    if (!errors.empty()) {
        std::cout << "\n";
        for (size_t i = 0; i < errors.size(); ++i) {
            std::cout << "      {\n";
            std::cout << "        \"type\": \"" << JsonOutput::escapeJson(errorType) << "\",\n";
            std::cout << "        \"timestamp\": \"" << timestamp << "\",\n";
            std::cout << "        \"message\": \"" << JsonOutput::escapeJson(errors[i]) << "\"\n";
            std::cout << "      }";
            if (i < errors.size() - 1) std::cout << ",";
            std::cout << "\n";
        }
        std::cout << "    ";
    }
    std::cout << "]\n";
    std::cout << "  },\n";
    std::cout << "  \"success\": false\n";
    std::cout << "}\n";
    std::cout << std::flush;
}

WorkloadSimulator::WorkloadSimulator(const WorkloadConfig& config)
    : config_(config), running_(false), startGate_(config.numThreads) {
    
    // Calculate total operations
    if (config_.tpceMode) {
        totalOperationsTarget_ = static_cast<int64_t>(config_.numThreads) * config_.numIterations;
    } else {
        totalOperationsTarget_ = static_cast<int64_t>(config_.numThreads) * 
                                config_.numIterations * config_.queries.size();
    }
    
    if (config_.tpceMode) {
        if (config_.egenInputPath.empty()) {
            if (const char* path = std::getenv("TPC_EGEN_INPUT")) config_.egenInputPath = path;
        }
    }
}

WorkloadSimulator::~WorkloadSimulator() {
    stop();
}

int WorkloadSimulator::run() {
    metrics_.reset();
    running_ = true;
    if (cancellationRequested_) running_ = false;
    const auto cancelledBeforeLaunch = [this] {
        if (!cancellationRequested_) return false;
        if (config_.jsonOutput) outputJsonError({"cancelled"}, "tool_error");
        else TS_ERR << "cancelled" << std::endl;
        return true;
    };
    if (cancelledBeforeLaunch()) return 1;
    if (config_.numThreads <= 0 || config_.numIterations <= 0 ||
        (config_.tpceMode && (config_.egenInputPath.empty() || config_.scaleFactor < 1000 ||
            config_.scaleFactor % 1000 != 0 || config_.startCustomerId != 1 ||
            config_.egenScaleFactor < 1 || config_.egenScaleFactor > 1000000 ||
            config_.daysInitialTrades < 1 || config_.daysInitialTrades > 3650))) {
        const std::string error = "Invalid EGen configuration: require -egen-input (or TPC_EGEN_INPUT), "
            "customers >=1000 in multiples of1000, starting customer1, scale1..1000000 and initial days1..3650";
        if (config_.jsonOutput) outputJsonError({error}, "tool_error");
        else TS_ERR << error << std::endl;
        return 1;
    }
    if (!config_.tpceMode && config_.queries.empty()) {
        TS_ERR << "Error: No queries configured for workload" << std::endl;
        return 1;
    }
    
    if (!config_.jsonOutput) {
        TS_OUT << std::string(70, '=') << std::endl;
        if (config_.tpceMode) {
            TS_OUT << "TPC-E SQL Workload Simulator v" << TPCESIM_VERSION << std::endl;
        } else {
            TS_OUT << "TPC-E SQL Workload Simulator v" << TPCESIM_VERSION << " (Custom Query Mode)" << std::endl;
        }
        TS_OUT << std::string(70, '=') << std::endl;
        
        // In verbose mode, echo the command line for troubleshooting
        if (config_.verboseIntervalSeconds > 0 && !config_.commandLine.empty()) {
            TS_OUT << "Command: " << config_.commandLine << std::endl;
        }
        
        TS_OUT << "[PHASE 1] Configuration" << std::endl;
        TS_OUT << "Threads: " << config_.numThreads << std::endl;
        TS_OUT << "Iterations per thread: " << config_.numIterations << std::endl;
        
        if (config_.tpceMode) {
            TS_OUT << "Mode: TPC-E Benchmark" << std::endl;
            TS_OUT << "Scale Factor: " << config_.scaleFactor << " customers" << std::endl;
            TS_OUT << "Administrative Transactions: " << (config_.includeAdminTransactions ? "Enabled" : "Disabled") << std::endl;
            TS_OUT << "Total operations: " << (config_.numThreads * config_.numIterations) << " transactions" << std::endl;
        } else {
            TS_OUT << "Mode: Custom Queries" << std::endl;
            TS_OUT << "Total operations: " << (config_.numThreads * config_.numIterations * config_.queries.size()) << std::endl;
            TS_OUT << "Queries: " << config_.queries.size() << std::endl;
        }
        
        TS_OUT << "Prepared Statements: " << (config_.usePreparedStatements ? "Yes" : "No") << std::endl;
        
        // Display think time configuration
        if (config_.tpceThinkTimes) {
            TS_OUT << "Think times: TPC-E per-transaction (0-10 seconds, randomized)" << std::endl;
        } else if (config_.thinkTimeMs > 0) {
            TS_OUT << "Think time: " << config_.thinkTimeMs << " ms (uniform)" << std::endl;
        } else {
            TS_OUT << "Think times: None (maximum throughput)" << std::endl;
        }
    }
    
    // Keep this session alive through worker drain and disconnect: its database-scoped
    // advisory lock excludes other cooperating tpcesim processes, not arbitrary writers.
    ODBCConnection validationConn;
    // Validate database configuration and schema (TPC-E mode only)
    if (config_.tpceMode) {
        bool connected;
        
        if (!config_.accessToken.empty()) {
            connected = validationConn.connectWithAccessToken(config_.connectionString, config_.accessToken, config_.loginTimeout);
        } else {
            connected = validationConn.connect(config_.connectionString);
        }
        
        if (!connected) {
            std::string errorMsg = "Failed to connect for validation: " + validationConn.getLastError();
            if (config_.jsonOutput) {
                outputJsonError({errorMsg}, "sql_error");
            } else {
                std::cerr << std::endl;
                TS_ERR << "Error: Failed to connect for validation:" << std::endl;
                printMultiLineError(validationConn.getLastError());
            }
            return 1;
        }
        
        DatabaseValidator::ValidationResult validation = DatabaseValidator::validate(validationConn, config_.jsonOutput, config_.scaleFactor, config_.skipRcsiCheck);
        
        if (!validation.success) {
            if (config_.jsonOutput) {
                outputJsonError(validation.errors, "sql_error");
            } else {
                std::cerr << std::endl;
                TS_ERR << "[VALIDATION FAILED]" << std::endl;
                for (const auto& error : validation.errors) {
                    TS_ERR << "[ERROR] " << error << std::endl;
                }
                std::cerr << std::endl;
                TS_ERR << "To create a compatible TPC-E database, run: tpcesimbuild" << std::endl;
            }
            return 1;
        }
        if (cancelledBeforeLaunch()) return 1;
        try {
            EGenOdbcSession session(validationConn);
            EGenSqlAdapter adapter(session);
            // Reject incompatible metadata before any recovery/advisory procedure.
            adapter.validateDataset(config_.scaleFactor, config_.egenScaleFactor, config_.daysInitialTrades);
            const auto code = [](const EGenSqlResults& results) {
                if (results.size() != 1 || results[0].columns != 1 ||
                    results[0].rows.size() != 1 || results[0].rows[0].size() != 1 ||
                    !results[0].rows[0][0])
                    throw std::runtime_error("Invalid exclusive run lease response");
                const auto& text = *results[0].rows[0][0];
                size_t used = 0;
                const int value = std::stoi(text, &used);
                if (used != text.size()) throw std::runtime_error("Invalid exclusive run lease code");
                return value;
            };
            const int acquired = code(session.execute(
                "DECLARE @result int; EXEC @result = sys.sp_getapplock "
                "@Resource = N'tpcesim:EGen:run', @LockMode = 'Exclusive', "
                "@LockOwner = 'Session', @LockTimeout = 0, @DbPrincipal = 'public'; SELECT @result;"));
            if (acquired < 0)
                throw std::runtime_error("Exclusive EGen run lease unavailable (sp_getapplock code " +
                                         std::to_string(acquired) + "); another run may own this database");
            if (code(session.execute(
                    "SELECT CASE WHEN APPLOCK_MODE('public', N'tpcesim:EGen:run', 'Session') "
                    "= 'Exclusive' THEN 1 ELSE 0 END;")) != 1)
                throw std::runtime_error("Exclusive EGen run lease lost before worker launch");
        } catch (const std::exception& error) {
            if (cancelledBeforeLaunch()) return 1;
            if (config_.jsonOutput) outputJsonError({error.what()}, "sql_error");
            else TS_ERR << error.what() << std::endl;
            return 1;
        }
        
        // Show warnings but continue
        for (const auto& warning : validation.warnings) {
            if (!config_.jsonOutput) {
                TS_OUT << "[WARNING] " << warning << std::endl;
            }
            // Add to metrics for JSON output
            metrics_.addWarning(warning);
        }
    }
    
    // Also add any warnings from config
    for (const auto& warning : config_.warnings) {
        if (!config_.jsonOutput) {
            TS_OUT << "[WARNING] " << warning << std::endl;
        }
        metrics_.addWarning(warning);
    }
    
    if (cancelledBeforeLaunch()) return 1;
    if (config_.tpceMode)
        metrics_.setEGenSettings(config_.scaleFactor, config_.egenScaleFactor, config_.daysInitialTrades);
    totalOperationsCompleted_ = 0;
    
    if (!config_.jsonOutput) {
        TS_OUT << "[PHASE 2] Initializing worker threads" << std::endl;
    }
    struct WorkerJoinGuard {
        WorkloadSimulator* simulator;
        ~WorkerJoinGuard() { if (simulator) simulator->stop(); }
    } joinGuard{this};
    // Launch worker threads
    try {
        for (int i = 0; i < config_.numThreads && running_; ++i)
            threads_.emplace_back(&WorkloadSimulator::workerThread, this, i);
    } catch (const std::exception& error) {
        runtimeError_ = true;
        running_ = false;
        metrics_.recordError(std::string("Worker launch failed: ") + error.what());
        startGate_.cancel();
    }
    {
        std::lock_guard<std::mutex> lock(coordinationMutex_);
        launchedWorkers_ = static_cast<int>(threads_.size());
        launchComplete_ = true;
    }
    coordinationCv_.notify_all();
    if (!config_.jsonOutput) {
        TS_OUT << "Launched " << threads_.size() << " worker thread(s)" << std::endl;
    }
    
    if (!config_.jsonOutput) {
        TS_OUT << "[PHASE 3] Connecting to database" << std::endl;
    }
    
    if (launchedWorkers_ == config_.numThreads) startGate_.waitUntilReady();
    if (!runtimeError_ && running_) {
        if (!config_.jsonOutput) TS_OUT << "[PHASE 4] Executing workload" << std::endl;
        workloadStartTime_ = std::chrono::steady_clock::now();
        metrics_.startMeasurement(workloadStartTime_);
        startGate_.release();
    } else {
        running_ = false;
        startGate_.cancel();
    }
    coordinationCv_.notify_all();
    progressThread_ = std::thread(&WorkloadSimulator::progressMonitorThread, this);

    for (auto& thread : threads_) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    
    // Stop progress monitor
    running_ = false;
    coordinationCv_.notify_all();
    if (progressThread_.joinable()) {
        progressThread_.join();
    }
    
    threads_.clear();
    joinGuard.simulator = nullptr;
    
    if (!config_.jsonOutput) {
        TS_OUT << "[PHASE 5] Workload execution completed" << std::endl;
    }
    
    const auto pending = tradeLedger_.pendingLimits();
    metrics_.setMarketState(pending.size(), tradeLedger_.submitted(), tradeLedger_.processing());
    if (!pending.empty()) {
        std::ostringstream message;
        message << "Committed limit orders still pending in TRADE_REQUEST (" << pending.size()
                << "); CMEE has no finite-run ticker flush API. Trade IDs:";
        for (auto id : pending) message << ' ' << id;
        metrics_.addWarning(message.str());
        if (!config_.jsonOutput) TS_OUT << "[WARNING] " << message.str() << std::endl;
    }
    if (tradeLedger_.processing() != 0) {
        runtimeError_ = true;
        metrics_.recordError("Uncompleted MEE process-order trades: " + std::to_string(tradeLedger_.processing()));
    }
    if (cancellationRequested_) {
        metrics_.recordError("cancelled", "tool_error");
        if (config_.jsonOutput && metrics_.getConnectionStats().count == 0)
            outputJsonError({"cancelled"}, "tool_error");
        else if (!config_.jsonOutput)
            TS_ERR << "cancelled" << std::endl;
    }
    return (cancellationRequested_ || runtimeError_ || successfulConnections_.load() != config_.numThreads) ? 1 : 0;
}

void WorkloadSimulator::requestStop() noexcept {
    cancellationRequested_ = true;
    running_ = false;
    startGate_.cancel();
    coordinationCv_.notify_all();
}

void WorkloadSimulator::stop() {
    requestStop();
    for (auto& thread : threads_) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    threads_.clear();
    if (progressThread_.joinable()) progressThread_.join();
}

void WorkloadSimulator::printSummary() const {
    if (config_.jsonOutput) {
        // JSON output mode (verbose adds detailed metrics)
        if (config_.tpceMode) {
            metrics_.printTPCEJsonMetrics(config_.verboseIntervalSeconds > 0);
        } else {
            metrics_.printSummary(); // Fall back to regular for non-TPC-E
        }
    } else {
        // Regular output mode
        if (config_.tpceMode) {
            metrics_.printTPCESummary();
        } else {
            metrics_.printSummary();
        }
    }
}

void WorkloadSimulator::workerThread(int threadId) {
    ODBCConnection conn;
    std::unique_ptr<EGenRuntime> runtime;
    bool ready = false;
    try {
        const auto start = std::chrono::steady_clock::now();
        bool connected = config_.accessToken.empty() ? conn.connect(config_.connectionString) :
            conn.connectWithAccessToken(config_.connectionString, config_.accessToken, config_.loginTimeout);
        metrics_.recordConnection(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start), connected);
        if (!connected) throw std::runtime_error("Connection failed: " + conn.getLastError());
        if (config_.tpceMode)
            runtime = std::make_unique<EGenRuntime>(config_, threadId, conn, metrics_, tradeLedger_);
        queryServerEdition(conn);
        if (runtime) {
            runtime->setCancellationCheck([this] { return cancellationRequested_.load(); });
            runtime->start();
            if (threadId == 0) runtime->prepareRestart(config_.recoverPending);
        }
        ++successfulConnections_;
        startGate_.arrive();
        ready = true;
        if (startGate_.waitForRelease() && running_) {
            if (runtime) {
                executeTPCEWorkload(*runtime, threadId);
            } else executeWorkload(conn, threadId);
        }
    } catch (const std::exception& exception) {
        runtimeError_ = true;
        running_ = false;
        startGate_.cancel();
        const std::string message = "Worker " + std::to_string(threadId) + ": " + exception.what();
        metrics_.recordError(message);
        if (!config_.jsonOutput) {
            std::lock_guard<std::mutex> lock(outputMutex_);
            TS_ERR << message << std::endl;
        }
    } catch (...) {
        runtimeError_ = true;
        running_ = false;
        startGate_.cancel();
        metrics_.recordError("Worker " + std::to_string(threadId) + ": non-standard exception");
    }
    {
        std::unique_lock<std::mutex> lock(coordinationMutex_);
        if (!ready) startGate_.arrive();
        ++finishedWorkers_;
        if (launchComplete_ && finishedWorkers_ == launchedWorkers_) {
            const auto completion = config_.tpceMode ? tradeLedger_.lastCompletion() : lastCompletion_;
            metrics_.stopMeasurement((std::max)(workloadStartTime_, completion));
        }
        coordinationCv_.notify_all();
        coordinationCv_.wait(lock, [this] { return launchComplete_ && finishedWorkers_ == launchedWorkers_; });
    }
    coordinationCv_.notify_all();
    runtime.reset();
    conn.disconnect();
}

void WorkloadSimulator::executeWorkload(ODBCConnection& conn, int threadId) {
    EGenOdbcSession session(conn);
    
    for (int iter = 0; iter < config_.numIterations && running_; ++iter) {
        // Execute each query in the workload
        for (const auto& query : config_.queries) {
            if (!running_) break;
            
            const auto start = std::chrono::steady_clock::now();
            try {
                session.execute(query);
                const auto end = std::chrono::steady_clock::now();
                {
                    std::lock_guard<std::mutex> lock(coordinationMutex_);
                    lastCompletion_ = (std::max)(lastCompletion_, end);
                }
                metrics_.recordExecution(std::chrono::duration_cast<std::chrono::microseconds>(
                    end - start), true);
            } catch (...) {
                const auto end = std::chrono::steady_clock::now();
                {
                    std::lock_guard<std::mutex> lock(coordinationMutex_);
                    lastCompletion_ = (std::max)(lastCompletion_, end);
                }
                metrics_.recordExecution(std::chrono::duration_cast<std::chrono::microseconds>(
                    end - start), false);
                throw;
            }
            totalOperationsCompleted_++;
            
            // Think time between operations
            if (config_.thinkTimeMs > 0 && iter + 1 < config_.numIterations) {
                std::unique_lock<std::mutex> lock(coordinationMutex_);
                coordinationCv_.wait_for(lock, std::chrono::milliseconds(config_.thinkTimeMs), [this] { return !running_; });
            }
        }
        
        // Progress indicator every 25%
        int progressPercent = ((iter + 1) * 100) / config_.numIterations;
        if (!config_.jsonOutput && config_.verboseIntervalSeconds > 0 && config_.numIterations >= 4 &&
            iter + 1 < config_.numIterations &&
            progressPercent > 0 && (iter + 1) % (config_.numIterations / 4) == 0) {
            TS_OUT << "Thread " << threadId << ": " << progressPercent << "% complete ("
                      << (iter + 1) << "/" << config_.numIterations << " iterations)" << std::endl;
        }
    }
    
}

void WorkloadSimulator::executeTPCEWorkload(EGenRuntime& runtime, int threadId) {
    std::mt19937 rng(std::random_device{}() + threadId);
    try {
        for (int iter = 0; iter < config_.numIterations && running_; ++iter) {
            const auto txnType = runtime.doCustomerTransaction();
            if (running_ && config_.includeAdminTransactions && (iter + 1) % 100 == 0)
                runtime.doMaintenanceTransaction();
            ++totalOperationsCompleted_;
            int thinkTimeMs = config_.thinkTimeMs;
            if (config_.tpceThinkTimes) {
                thinkTimeMs = GetTransactionThinkTime(txnType);
                if (thinkTimeMs > 0) {
                    std::uniform_int_distribution<int> variation(
                        static_cast<int>(thinkTimeMs * 0.8), static_cast<int>(thinkTimeMs * 1.2));
                    thinkTimeMs = variation(rng);
                }
            }
            if (thinkTimeMs > 0 && iter + 1 < config_.numIterations) {
                const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(thinkTimeMs);
                while (running_ && std::chrono::steady_clock::now() < until) {
                    runtime.pumpMarket();
                    std::unique_lock<std::mutex> lock(coordinationMutex_);
                    coordinationCv_.wait_for(lock, std::chrono::milliseconds(5), [this] { return !running_; });
                }
            }
            if (!config_.jsonOutput && config_.verboseIntervalSeconds > 0 &&
                config_.numIterations >= 4 && iter + 1 < config_.numIterations &&
                (iter + 1) % (config_.numIterations / 4) == 0) {
                std::lock_guard<std::mutex> lock(outputMutex_);
                TS_OUT << "Thread " << threadId << ": " << (iter + 1) * 100 / config_.numIterations
                       << "% complete (" << (iter + 1) << "/" << config_.numIterations << " transactions)" << std::endl;
            }
        }
    } catch (...) {
        ++tradeLedger_.generatorsFinished;
        throw;
    }
    ++tradeLedger_.generatorsFinished;
    auto deadline = std::chrono::steady_clock::time_point::max();
    while (running_) {
        if (tradeLedger_.generatorsFinished == config_.numThreads &&
            deadline == std::chrono::steady_clock::time_point::max()) {
            deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
            runtime.beginDrain(deadline);
        }
        runtime.pumpMarket();
        if (tradeLedger_.generatorsFinished == config_.numThreads && tradeLedger_.processing() == 0) break;
        if (std::chrono::steady_clock::now() > deadline)
            throw std::runtime_error("MEE drain timeout: " + std::to_string(tradeLedger_.processing()) +
                                     " submitted market executions remain incomplete");
        std::unique_lock<std::mutex> lock(coordinationMutex_);
        coordinationCv_.wait_for(lock, std::chrono::milliseconds(5), [this] { return !running_; });
    }
}

void WorkloadSimulator::progressMonitorThread() {
    auto lastUpdate = std::chrono::steady_clock::now();
    const int basicUpdateInterval = 30; // Show basic progress every 30 seconds (without -v)
    
    while (running_) {
        {
            std::unique_lock<std::mutex> lock(coordinationMutex_);
            coordinationCv_.wait_for(lock, std::chrono::seconds(1), [this] { return !running_; });
        }
        
        if (!running_) break;
        
        auto now = std::chrono::steady_clock::now();
        auto secondsSinceUpdate = std::chrono::duration_cast<std::chrono::seconds>(now - lastUpdate).count();
        
        // Determine if we should show update
        bool showBasicUpdate = (secondsSinceUpdate >= basicUpdateInterval);
        bool showDetailedUpdate = (config_.verboseIntervalSeconds > 0 && 
                                   secondsSinceUpdate >= config_.verboseIntervalSeconds);
        
        if (showDetailedUpdate || showBasicUpdate) {
            if (!config_.jsonOutput && totalOperationsCompleted_ > 0) {
                if (showDetailedUpdate) {
                    printProgressUpdate(); // Detailed progress
                } else {
                    // Basic progress indicator
                    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - workloadStartTime_).count();
                    int64_t completed = totalOperationsCompleted_.load();
                    double progressPercent = (completed * 100.0) / totalOperationsTarget_;
                    
                    std::ostringstream oss;
                    oss << "[" << elapsed << "s] Progress: " << completed << "/" 
                        << totalOperationsTarget_ << " (" << std::fixed << std::setprecision(1) 
                        << progressPercent << "%)";
                    
                    if (config_.tpceMode) {
                        double currentTpsE = metrics_.getWorkloadThroughput();
                        oss << " - " << std::fixed << std::setprecision(1) 
                            << currentTpsE << " txn/sec";
                    }
                    TS_OUT << oss.str() << std::endl;
                }
                lastUpdate = now;
            }
        }
    }
}

void WorkloadSimulator::printProgressUpdate() {
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - workloadStartTime_).count();
    
    if (elapsed == 0) return;
    
    int64_t completed = totalOperationsCompleted_.load();
    double progressPercent = (completed * 100.0) / totalOperationsTarget_;
    
    // Calculate current rate and ETA
    double currentRate = completed / static_cast<double>(elapsed);
    int64_t remaining = totalOperationsTarget_ - completed;
    int64_t etaSeconds = (currentRate > 0) ? static_cast<int64_t>(remaining / currentRate) : 0;
    
    TS_OUT << "[PROGRESS UPDATE - " << elapsed << "s elapsed]" << std::endl;
    TS_OUT << "Completed: " << completed << "/" << totalOperationsTarget_ 
              << " (" << std::fixed << std::setprecision(1) << progressPercent << "%)" << std::endl;
    
    if (config_.tpceMode) {
        // Show running workload throughput
        double currentTpsE = metrics_.getWorkloadThroughput();
        TS_OUT << "Current throughput: " << std::fixed << std::setprecision(1) << currentTpsE << " txn/sec" << std::endl;
        
        // Show transaction mix (actual counts)
        auto allStats = metrics_.getAllTransactionStats();
        if (!allStats.empty()) {
            TS_OUT << "Transaction Mix (actual):" << std::endl;
            
            // Get expected percentages from config
            const auto& mix = config_.transactionMix;
            
            struct TxnInfo {
                int type;
                std::string name;
                uint64_t count;
                double actualPercent;
                double expectedPercent;
            };
            
            std::vector<TxnInfo> txnInfos;
            uint64_t totalTxns = 0;
            for (const auto& entry : allStats) totalTxns += entry.second.count;
            
            for (const auto& [typeInt, stats] : allStats) {
                if (stats.count > 0) {
                    TxnInfo info;
                    info.type = typeInt;
                    info.name = TransactionTypeName(static_cast<TPCETransactionType>(typeInt));
                    info.count = stats.count;
                    info.actualPercent = (stats.count * 100.0) / totalTxns;
                    
                    // Get expected percentage
                    switch (typeInt) {
                        case 0: info.expectedPercent = mix.brokerVolume; break;
                        case 1: info.expectedPercent = mix.customerPosition; break;
                        case 2: info.expectedPercent = mix.marketWatch; break;
                        case 3: info.expectedPercent = mix.securityDetail; break;
                        case 4: info.expectedPercent = mix.tradeLookup; break;
                        case 5: info.expectedPercent = mix.tradeOrder; break;
                        case 6: info.expectedPercent = mix.tradeStatus; break;
                        case 7: info.expectedPercent = mix.tradeUpdate; break;
                        case 8: info.expectedPercent = mix.marketFeed; break;
                        case 9: info.expectedPercent = mix.tradeResult; break;
                        case 10: info.expectedPercent = mix.dataMaintenance; break;
                        case 11: info.expectedPercent = mix.tradeCleanup; break;
                        default: info.expectedPercent = 0.0; break;
                    }
                    info.expectedPercent /= 10.0;
                    
                    txnInfos.push_back(info);
                }
            }
            
            // Sort by count descending
            std::sort(txnInfos.begin(), txnInfos.end(), 
                [](const TxnInfo& a, const TxnInfo& b) { return a.count > b.count; });
            
            // Print top transaction types
            size_t displayCount = (txnInfos.size() < 8) ? txnInfos.size() : 8;
            for (size_t i = 0; i < displayCount; ++i) {
                const auto& info = txnInfos[i];
                TS_OUT << "  " << std::setw(20) << std::left << info.name 
                          << std::setw(8) << std::right << info.count
                          << "  (" << std::fixed << std::setprecision(1) 
                          << info.actualPercent << "% actual vs " 
                          << info.expectedPercent << "% expected)" << std::endl;
            }
        }
    } else {
        // Custom query mode - show operations per second
        TS_OUT << "Rate: " << std::fixed << std::setprecision(1) 
                  << currentRate << " ops/sec" << std::endl;
    }
    
    // Show ETA
    if (etaSeconds > 0 && progressPercent < 99.0) {
        int etaMinutes = static_cast<int>(etaSeconds / 60);
        int etaSecondsRem = static_cast<int>(etaSeconds % 60);
        std::ostringstream etaOss;
        etaOss << "Estimated time remaining: ";
        if (etaMinutes > 0) {
            etaOss << etaMinutes << "m " << etaSecondsRem << "s";
        } else {
            etaOss << etaSecondsRem << "s";
        }
        TS_OUT << etaOss.str() << std::endl;
    }
}

void WorkloadSimulator::queryServerEdition(ODBCConnection& conn) {
    // Only query once, and only in verbose mode
    if (config_.verboseIntervalSeconds <= 0) return;
    
    bool expected = false;
    if (!editionQueried_.compare_exchange_strong(expected, true)) {
        return; // Another thread already queried
    }
    
    try {
        EGenOdbcSession session(conn);
        const auto results = session.execute("SELECT CAST(SERVERPROPERTY('Edition') AS NVARCHAR(128))");
        if (results.size() == 1 && results[0].rows.size() == 1 && results[0].rows[0].size() == 1 &&
            results[0].rows[0][0] && !results[0].rows[0][0]->empty()) {
            std::lock_guard<std::mutex> lock(editionMutex_);
            serverEdition_ = *results[0].rows[0][0];
            metrics_.setServerEdition(serverEdition_);
        }
    } catch (...) {
        // Ignore errors - server edition is optional diagnostic info
    }
}

} // namespace tpcesim
