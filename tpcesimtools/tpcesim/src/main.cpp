#include "workload_simulator.h"
#include "timestamp_helper.h"
#include "version.h"
#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <climits>
#include <cctype>
#include <cstdlib>
#include <csignal>
#include <stdexcept>

namespace {
#ifdef _WIN32
std::atomic<bool> consoleCancelled{false};
static_assert(std::atomic<bool>::is_always_lock_free, "Console cancellation needs a lock-free flag");
BOOL WINAPI consoleControlHandler(DWORD event) {
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
    consoleCancelled.store(true, std::memory_order_relaxed);
    return TRUE;
}
bool cancellationPending() { return consoleCancelled.load(std::memory_order_relaxed); }
#else
volatile std::sig_atomic_t consoleCancelled = 0;
void consoleControlHandler(int) { consoleCancelled = 1; }
bool cancellationPending() { return consoleCancelled != 0; }
#endif

class ConsoleCancellation {
public:
    ConsoleCancellation() {
#ifdef _WIN32
        consoleCancelled.store(false, std::memory_order_relaxed);
        if (!SetConsoleCtrlHandler(consoleControlHandler, TRUE))
            throw std::runtime_error("Unable to register console cancellation handler");
#else
        consoleCancelled = 0;
        previous_ = std::signal(SIGINT, consoleControlHandler);
        if (previous_ == SIG_ERR)
            throw std::runtime_error("Unable to register console cancellation handler");
#endif
    }
    ~ConsoleCancellation() {
#ifdef _WIN32
        // Close/logoff/shutdown retain the OS default: no promise of graceful shutdown.
        SetConsoleCtrlHandler(consoleControlHandler, FALSE);
#else
        std::signal(SIGINT, previous_);
#endif
    }
private:
#ifndef _WIN32
    using Handler = void (*)(int);
    Handler previous_ = SIG_DFL;
#endif
};

class CancellationObserver {
public:
    explicit CancellationObserver(tpcesim::WorkloadSimulator& simulator)
        : thread_([this, &simulator] {
            std::unique_lock<std::mutex> lock(mutex_);
            while (!finished_) {
                if (cancellationPending()) {
                    simulator.requestStop();
                    return;
                }
                cv_.wait_for(lock, std::chrono::milliseconds(50), [this] { return finished_; });
            }
        }) {}
    ~CancellationObserver() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            finished_ = true;
        }
        cv_.notify_all();
        thread_.join();
    }
private:
    std::mutex mutex_;
    std::condition_variable cv_;
    bool finished_ = false;
    std::thread thread_;
};
}

// Helper function to get parameter value (supports both "-Svalue" and "-S value")
std::string getParamValue(int& index, char* argv[], int argc, const std::string& currentArg, const std::string& flag) {
    if (currentArg.length() > flag.length()) {
        // Value is concatenated (e.g., "-n10")
        return currentArg.substr(flag.length());
    } else if (index + 1 < argc) {
        std::string nextArg = argv[index + 1];
        
        // Check if next argument looks like a flag (starts with '-' but isn't a negative number)
        if (nextArg[0] == '-' && nextArg.length() > 1 && !std::isdigit(nextArg[1])) {
            return ""; // It's a flag, not a value
        }
        
        // Value is space-separated
        return argv[++index];
    }
    return "";
}

// Validation helper for numeric parameters
bool validateInteger(const std::string& value, const std::string& paramName, int& output, 
                     int minVal, int maxVal, std::string& errorMsg) {
    if (value.empty()) {
        errorMsg = "Error: " + paramName + " cannot be empty";
        return false;
    }
    
    try {
        size_t consumed = 0;
        output = std::stoi(value, &consumed);
        if (consumed != value.size() || output < minVal || output > maxVal) {
            errorMsg = "Error: " + paramName + " must be between " + std::to_string(minVal) + 
                      " and " + std::to_string(maxVal);
            return false;
        }
    } catch (const std::invalid_argument&) {
        errorMsg = "Error: Invalid " + paramName + " value '" + value + "'";
        return false;
    } catch (const std::out_of_range&) {
        errorMsg = "Error: " + paramName + " value out of range";
        return false;
    }
    
    return true;
}

// Validation helper for connection string parameters to prevent injection
bool validateServerName(const std::string& value, std::string& errorMsg) {
    if (value.empty()) {
        return true; // Empty is OK - will default to localhost
    }
    if (value.length() > 253) {
        errorMsg = "Error: Server name exceeds maximum length";
        return false;
    }
    // Check for connection string injection attempts
    if (value.find_first_of(";{}") != std::string::npos) {
        errorMsg = "Error: Server name contains invalid characters (connection string metacharacters not allowed)";
        return false;
    }
    return true;
}

bool validateDatabaseName(const std::string& value, std::string& errorMsg) {
    if (value.empty()) {
        errorMsg = "Error: Database name cannot be empty (-D requires a value)";
        return false;
    }
    if (value.length() > 128) {
        errorMsg = "Error: Database name exceeds maximum length";
        return false;
    }
    // SQL Server database name restrictions
    if (value.find_first_of("\"[]{}|\\/:*?<>;") != std::string::npos) {
        errorMsg = "Error: Database name contains invalid characters";
        return false;
    }
    return true;
}

bool validateUsername(const std::string& value, std::string& errorMsg) {
    if (value.empty()) {
        errorMsg = "Error: Username cannot be empty (-U requires a value)";
        return false;
    }
    if (value.length() > 128) {
        errorMsg = "Error: Username exceeds maximum length";
        return false;
    }
    // Check for connection string injection attempts
    if (value.find_first_of(";{}") != std::string::npos) {
        errorMsg = "Error: Username contains invalid characters (connection string metacharacters not allowed)";
        return false;
    }
    return true;
}

bool validatePassword(const std::string& value, std::string& errorMsg) {
    if (value.empty()) {
        errorMsg = "Error: Password cannot be empty (-P requires a value)";
        return false;
    }
    if (value.length() > 128) {
        errorMsg = "Error: Password exceeds maximum length";
        return false;
    }
    // Check for connection string injection attempts
    if (value.find_first_of(";{}") != std::string::npos) {
        errorMsg = "Error: Password contains invalid characters (connection string metacharacters not allowed)";
        return false;
    }
    return true;
}

void printUsage() {
    std::cout << "\nTPC-E SQL Workload Simulator v" << TPCESIM_VERSION << " - ODBC Driver Testing Tool\n";
    std::cout << "Usage: tpcesim [options]\n";
    std::cout << "TPC-E-inspired workload; not TPC-E compliant or an official TPC-E benchmark.\n";
    std::cout << "Note: Spaces after parameters are optional (e.g., '-S server' or '-Sserver')\n\n";
    std::cout << "Connection Options (one method required):\n\n";
    std::cout << "  Method 1: Full connection string\n";
    std::cout << "    -c <connection_string>  Complete ODBC connection string\n\n";
    std::cout << "  Method 2: Build connection string\n";
    std::cout << "    -S <server>             SQL Server name (., localhost, or server[,port])\n";
    std::cout << "    -d <database>           Database name (required for TPC-E)\n\n";
    std::cout << "    Authentication (choose one):\n";
    std::cout << "      -E                      Windows Authentication\n";
    std::cout << "      -A [mode]               Microsoft Entra auth (default: ActiveDirectoryInteractive)\n";
    std::cout << "                              Modes: ActiveDirectoryInteractive, ActiveDirectoryMsi\n";
    std::cout << "                              For user-assigned MI: -A ActiveDirectoryMsi -U <client_id>\n";
    std::cout << "      -T <access_token>       Access token authentication\n";
    std::cout << "      -U <username>           SQL Server username (use with -P for SQL auth)\n";
    std::cout << "                              Or client ID (use with -A ActiveDirectoryMsi for user-assigned MI)\n";
    std::cout << "      -P <password>           SQL Server password\n\n";
    std::cout << "    Connection Settings:\n";
    std::cout << "      -l <seconds>            Login timeout (default: driver default, range: 0-86400)\n\n";
    std::cout << "Workload Options:\n\n";
    std::cout << "    -n <threads>            Concurrent threads (default: 1, range: 1-2147483647)\n";
    std::cout << "    -r <iterations>         Iterations per thread (default: 100, range: 1-2147483647)\n\n";
    std::cout << "TPC-E Options:\n\n";
    std::cout << "    -s <customers>          EGen customers (default: 1000, multiples of 1000 up to 50000)\n";
    std::cout << "    -egen-input <path>      EGen 1.14.0 flat_in directory (or TPC_EGEN_INPUT)\n";
    std::cout << "    -egen-scale <number>    EGen customers per tpsE (default: 500; must match dataset)\n";
    std::cout << "    -egen-days <number>     Initial trade history workdays (default: 300; must match dataset)\n";
    std::cout << "    -w <milliseconds>       Uniform think time between ALL transactions (default: 0)\n";
    std::cout << "    --tpce-think-times      Use approximate per-transaction think times (0-10 sec)\n";
    std::cout << "                            Overrides -w, adds realistic user behavior simulation\n";
    std::cout << "    --admin-txns            Run EGen Data-Maintenance every 100 customer requests\n";
    std::cout << "                            Trade-Cleanup is not implemented in this adapter\n\n";
    std::cout << "    --recover-pending      Explicitly restore committed prior-run market work before measurement\n";
    std::cout << "                            Uses a fresh MEE; not exact random replay (default: fail closed)\n\n";
    std::cout << "Ctrl+C/Ctrl+Break: cooperative cancellation between business transactions; exits nonzero.\n";
    std::cout << "Close/logoff/shutdown use OS defaults; graceful completion is not guaranteed.\n\n";
    std::cout << "Output Options:\n\n";
    std::cout << "    -o <file>               Write all output to file including errors (like sqlcmd -o)\n";
    std::cout << "    -v [seconds]            Verbose mode: show per-thread progress details\n";
    std::cout << "                            Without -v: periodic summary every 30 seconds\n";
    std::cout << "                            With -v: per-thread progress (default interval: 30s)\n";
    std::cout << "    -json                   Output in JSON format (structured, machine-readable)\n";
    std::cout << "    -h, -?, --help          Show this help message\n\n";
    std::cout << "Examples:\n\n";
    std::cout << "  # First set TPC_EGEN_INPUT to the licensed kit's flat_in directory.\n";
    std::cout << "  # Use a fresh EGen-built database with matching -s/-egen-scale/-egen-days.\n\n";
    std::cout << "  # Basic TPC-E benchmark with Windows Authentication:\n";
    std::cout << "  tpcesim -S localhost -d tpce -E -n 4 -r 1000\n\n";
    std::cout << "  # TPC-E with scale factor and admin transactions:\n";
    std::cout << "  tpcesim -S localhost -d tpce -E -n 4 -r 1000 -s 5000 --admin-txns\n\n";
    std::cout << "  # Azure SQL with Entra Interactive:\n";
    std::cout << "  tpcesim -S myserver.database.windows.net -d tpce -A -n 4 -r 1000\n\n";
    std::cout << "  # Azure SQL with Access Token:\n";
    std::cout << "  tpcesim -S myserver.database.windows.net -d tpce -T $token -n 4 -r 1000\n\n";
    std::cout << "  # JSON output for automation:\n";
    std::cout << "  tpcesim -S localhost -d tpce -E -n 4 -r 1000 -json\n\n";
    std::cout << "  # Output to file:\n";
    std::cout << "  tpcesim -S localhost -d tpce -E -n 4 -r 1000 -o results.txt\n";
    std::cout << std::endl;
}

int main(int argc, char* argv[]) {
    tpcesim::WorkloadConfig config;
    config.tpceMode = true;  // Always run in TPC-E mode
    if (const char* inputPath = std::getenv("TPC_EGEN_INPUT")) {
        config.egenInputPath = inputPath;
    }
    
    // Build command line string for verbose output (redacting sensitive values)
    std::string commandLine;
    for (int i = 0; i < argc; ++i) {
        if (i > 0) commandLine += " ";
        std::string arg(argv[i]);
        
        // Redact sensitive parameters: -T (token), -P (password)
        if ((arg == "-T" || arg == "-P") && i + 1 < argc) {
            commandLine += arg + " ***REDACTED***";
            ++i;  // Skip the sensitive value
            continue;
        }
        // Handle concatenated form: -Tvalue or -Pvalue
        if (arg.length() > 2 && (arg.substr(0, 2) == "-T" || arg.substr(0, 2) == "-P")) {
            commandLine += arg.substr(0, 2) + "***REDACTED***";
            continue;
        }
        
        // Quote arguments containing spaces
        if (arg.find(' ') != std::string::npos) {
            commandLine += "\"" + arg + "\"";
        } else {
            commandLine += arg;
        }
    }
    
    // SQL Server connection builder variables
    std::string sqlServer;
    std::string sqlDatabase;
    std::string sqlUsername;
    std::string sqlPassword;
    std::string accessToken;
    bool useIntegratedSecurity = false;
    std::string entraAuthType;
    
    // Show help if no arguments (like sqlcmd/sqlsim)
    if (argc == 1) {
        printUsage();
        return 1;
    }
    
    // Parse command line arguments
    std::string errorMsg;
    
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        
        if (arg == "-h" || arg == "-?" || arg == "--help") {
            printUsage();
            return 0;
        }
        else if (arg == "-egen-input") {
            config.egenInputPath = getParamValue(i, argv, argc, arg, "-egen-input");
            if (config.egenInputPath.empty()) {
                TS_ERR << "Error: -egen-input requires the EGen flat_in directory" << std::endl;
                return 1;
            }
        }
        else if (arg == "-egen-scale" || arg == "-egen-days") {
            const std::string flag = arg;
            int& setting = flag == "-egen-scale" ? config.egenScaleFactor : config.daysInitialTrades;
            if (!validateInteger(getParamValue(i, argv, argc, arg, flag), flag,
                                 setting, 1, flag == "-egen-scale" ? 1000000 : 3650, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return 1;
            }
        }
        else if (arg == "-c" || (arg.length() > 2 && arg.substr(0, 2) == "-c")) {
            std::string value = getParamValue(i, argv, argc, arg, "-c");
            if (value.empty()) {
                TS_ERR << "Error: Connection string cannot be empty (-c requires a value)" << std::endl;
                return 1;
            }
            config.connectionString = value;
        }
        else if (arg == "-S" || (arg.length() > 2 && arg.substr(0, 2) == "-S")) {
            std::string value = getParamValue(i, argv, argc, arg, "-S");
            // Empty value is allowed - will default to localhost later
            if (!validateServerName(value, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return 1;
            }
            sqlServer = value;
        }
        else if (arg == "-d" || (arg.length() > 2 && arg.substr(0, 2) == "-d")) {
            std::string value = getParamValue(i, argv, argc, arg, "-d");
            if (value.empty()) {
                TS_ERR << "Error: Database name cannot be empty (-d requires a value)" << std::endl;
                return 1;
            }
            if (!validateDatabaseName(value, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return 1;
            }
            sqlDatabase = value;
        }
        else if (arg == "-E") {
            useIntegratedSecurity = true;
        }
        else if (arg == "-A") {
            // Check if next arg is an auth type
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                entraAuthType = argv[++i];
                // Validate auth type (case-insensitive)
                std::string authTypeUpper = entraAuthType;
                for (auto& c : authTypeUpper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                
                if (authTypeUpper != "ACTIVEDIRECTORYINTERACTIVE" && authTypeUpper != "ACTIVEDIRECTORYMSI") {
                    TS_ERR << "Error: Unknown authentication type '" << entraAuthType << "'" << std::endl;
                    TS_ERR << "Valid options: ActiveDirectoryInteractive, ActiveDirectoryMsi" << std::endl;
                    return 1;
                }
            } else {
                entraAuthType = "ActiveDirectoryInteractive";
            }
        }
        else if (arg == "-T" || (arg.length() > 2 && arg.substr(0, 2) == "-T")) {
            std::string value = getParamValue(i, argv, argc, arg, "-T");
            if (value.empty()) {
                TS_ERR << "Error: Access token cannot be empty (-T requires a value)" << std::endl;
                return 1;
            }
            accessToken = value;
        }
        else if (arg == "-U" || (arg.length() > 2 && arg.substr(0, 2) == "-U")) {
            std::string value = getParamValue(i, argv, argc, arg, "-U");
            if (value.empty()) {
                TS_ERR << "Error: Username cannot be empty (-U requires a value)" << std::endl;
                return 1;
            }
            if (!validateUsername(value, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return 1;
            }
            sqlUsername = value;
        }
        else if (arg == "-P" || (arg.length() > 2 && arg.substr(0, 2) == "-P")) {
            std::string value = getParamValue(i, argv, argc, arg, "-P");
            if (!validatePassword(value, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return 1;
            }
            sqlPassword = value;
            // SECURITY: Warn about password visibility
            TS_ERR << "WARNING: Password provided via command line is visible in process list and history." << std::endl;
        }
        else if (arg == "-n" || (arg.length() > 2 && arg.substr(0, 2) == "-n")) {
            std::string value = getParamValue(i, argv, argc, arg, "-n");
            if (!validateInteger(value, "Number of threads", config.numThreads, 1, INT_MAX, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return 1;
            }
        }
        else if (arg == "-l" || (arg.length() > 2 && arg.substr(0, 2) == "-l")) {
            std::string value = getParamValue(i, argv, argc, arg, "-l");
            if (!validateInteger(value, "Login timeout", config.loginTimeout, 0, 86400, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return 1;
            }
        }
        else if (arg == "-r" || (arg.length() > 2 && arg.substr(0, 2) == "-r" && std::isdigit(arg[2]))) {
            std::string value = getParamValue(i, argv, argc, arg, "-r");
            if (!validateInteger(value, "Iterations per thread", config.numIterations, 1, INT_MAX, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return 1;
            }
        }
        else if (arg == "-w" || (arg.length() > 2 && arg.substr(0, 2) == "-w")) {
            std::string value = getParamValue(i, argv, argc, arg, "-w");
            if (!validateInteger(value, "Think time", config.thinkTimeMs, 0, INT_MAX, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return 1;
            }
        }
        else if (arg == "-s" || (arg.length() > 2 && arg.substr(0, 2) == "-s")) {
            std::string value = getParamValue(i, argv, argc, arg, "-s");
            if (!validateInteger(value, "Customer count", config.scaleFactor, 1000, 50000, errorMsg) ||
                config.scaleFactor % 1000 != 0) {
                TS_ERR << errorMsg << std::endl;
                TS_ERR << "Error: EGen customer count must be a multiple of 1000" << std::endl;
                return 1;
            }
        }
        else if (arg == "--admin-txns") {
            config.includeAdminTransactions = true;
        }
        else if (arg == "--recover-pending") {
            config.recoverPending = true;
        }
        else if (arg == "--tpce-think-times") {
            config.tpceThinkTimes = true;
        }
        else if (arg == "--skip-rcsi-check") {
            config.skipRcsiCheck = true;
        }
        else if (arg == "-v" || arg == "--verbose") {
            // Check if next arg is a number (optional seconds parameter)
            if (i + 1 < argc) {
                try {
                    int seconds = std::stoi(argv[i + 1]);
                    if (seconds > 0) {
                        config.verboseIntervalSeconds = seconds;
                        ++i; // consume the number
                    } else {
                        config.verboseIntervalSeconds = 30; // default
                    }
                } catch (...) {
                    // Next arg is not a number, use default
                    config.verboseIntervalSeconds = 30;
                }
            } else {
                config.verboseIntervalSeconds = 30; // default
            }
        }
        else if (arg == "-json") {
            config.jsonOutput = true;
        }
        else if (arg == "-o" || (arg.length() > 2 && arg.substr(0, 2) == "-o")) {
            std::string value = getParamValue(i, argv, argc, arg, "-o");
            if (value.empty()) {
                TS_ERR << "Error: -o requires output file path" << std::endl;
                return 1;
            }
            config.outputFile = value;
            
            // Handle PowerShell dot-splitting for file extensions (e.g., -ooutput.txt becomes -ooutput and .txt)
            while (i + 1 < argc && argv[i + 1][0] == '.') {
                config.outputFile += argv[++i];
            }
        }
        else {
            TS_ERR << "tpcesim error: Unknown option: " << arg << ". Use -help to see valid parameters" << std::endl;
            return 1;
        }
    }
    
    // Validate authentication parameter combinations
    int authMethodCount = 0;
    if (useIntegratedSecurity) authMethodCount++;
    if (!entraAuthType.empty()) authMethodCount++;
    if (!accessToken.empty()) authMethodCount++;
    if (!sqlUsername.empty() || !sqlPassword.empty()) authMethodCount++;
    
    if (authMethodCount > 1) {
        TS_ERR << "tpcesim error: Cannot mix authentication methods (-E, -A, -T, -U/-P)" << std::endl;
        return 1;
    }
    
    // Build connection string if SQL Server flags were used (or default to localhost)
    // If any auth flag is used without -S, default to localhost
    bool usingSqlFlags = !sqlServer.empty() || useIntegratedSecurity || !entraAuthType.empty() || 
                         !accessToken.empty() || !sqlUsername.empty() || !sqlDatabase.empty();
    
    if (usingSqlFlags) {
        if (!config.connectionString.empty()) {
            TS_ERR << "tpcesim error: Cannot use both -c and -S/-d/-E/-U/-P options" << std::endl;
            return 1;
        }
        
        // Default to localhost if no server specified
        if (sqlServer.empty()) {
            sqlServer = "localhost";
        }
        
        // Build connection string using ostringstream for efficiency
        std::ostringstream connStr;
        connStr << "Driver={ODBC Driver 18 for SQL Server};Server=" << sqlServer << ";";
        
        // For Azure SQL Database, database is required in connection string
        if (!sqlDatabase.empty()) {
            connStr << "Database=" << sqlDatabase << ";";
        }
        
        // Authentication
        if (!accessToken.empty()) {
            // Access token authentication takes precedence
            config.accessToken = accessToken;
            connStr << "TrustServerCertificate=Yes;";
        } else if (useIntegratedSecurity) {
            connStr << "Trusted_Connection=Yes;";
        } else if (!entraAuthType.empty()) {
            connStr << "Authentication=" << entraAuthType << ";";
            // For user-assigned managed identity, need client ID
            if (!sqlUsername.empty()) {
                connStr << "UID=" << sqlUsername << ";";
            }
        } else if (!sqlUsername.empty()) {
            // SQL Authentication
            connStr << "UID=" << sqlUsername << ";";
            if (!sqlPassword.empty()) {
                connStr << "PWD=" << sqlPassword << ";";
            }
        } else {
            TS_ERR << "Error: Must specify either -E (Windows Auth), -A (Entra), -T (Access Token), or -U (SQL Auth)" << std::endl;
            return 1;
        }
        
        // Only add TrustServerCertificate if not using access token (already added above)
        if (accessToken.empty()) {
            connStr << "TrustServerCertificate=Yes;";
        }
        
        // Add login timeout if specified
        if (config.loginTimeout > 0) {
            connStr << "Connection Timeout=" << config.loginTimeout << ";";
        }
        
        // Add application name for connection tracking
        connStr << "APP=tpcesim;";
        
        config.connectionString = connStr.str();
    }
    
    // Validate configuration
    if (config.connectionString.empty()) {
        TS_ERR << "Error: Connection string is required (use -c or -S/-d/-E/-A/-U)" << std::endl;
        printUsage();
        return 1;
    }
    
    // Validate TPC-E scale factor
    if (config.tpceMode) {
        if (config.egenInputPath.empty()) {
            TS_ERR << "Error: EGen input files are required; use -egen-input <flat_in> or TPC_EGEN_INPUT"
                   << std::endl;
            return 1;
        }
        if (config.includeAdminTransactions && !config.jsonOutput) {
            TS_OUT << "EGen Data-Maintenance enabled; Trade-Cleanup is not implemented" << std::endl;
        }
    }
    
    // Check if ODBC driver is available
    std::string driverError;
    if (!tpcesim::ODBCConnection::checkDriverAvailable(driverError)) {
        TS_ERR << driverError << std::endl;
        return 1;
    }
    
    // Store command line for verbose output
    config.commandLine = commandLine;
    
    // Output file redirection (like sqlcmd -o)
    std::ofstream outputFileStream;
    std::streambuf* coutBackup = nullptr;
    std::streambuf* cerrBackup = nullptr;
    bool usingOutputFile = !config.outputFile.empty();
    
    if (usingOutputFile) {
        // Show minimal console output before redirecting
        TS_OUT << "=== TPC-E SQL Workload Simulator v" << TPCESIM_VERSION << " ===" << std::endl;
        TS_OUT << "Output redirected to: " << config.outputFile << std::endl;
        
        outputFileStream.open(config.outputFile);
        if (!outputFileStream.is_open()) {
            TS_ERR << "Error: Cannot open output file: " << config.outputFile << std::endl;
            return 1;
        }
        coutBackup = std::cout.rdbuf();
        cerrBackup = std::cerr.rdbuf();
        std::cout.rdbuf(outputFileStream.rdbuf());
        std::cerr.rdbuf(outputFileStream.rdbuf());
    }
    
    // Run workload simulation
    try {
        ConsoleCancellation consoleCancellation;
        tpcesim::WorkloadSimulator simulator(config);
        int exitCode;
        {
            // Observe cancellation during validation and worker initialization as well as measurement.
            CancellationObserver observer(simulator);
            exitCode = simulator.run();
        }
        
        // Include failed measured runs without duplicating preflight error JSON.
        if (exitCode == 0 || simulator.getMetrics().getConnectionStats().count > 0) {
            simulator.printSummary();
        }
        
        // Restore stdout and stderr if they were redirected
        if (coutBackup != nullptr) {
            std::cout.rdbuf(coutBackup);
            std::cerr.rdbuf(cerrBackup);
            outputFileStream.close();
            
            // Show completion message to console
            if (exitCode == 0) {
                TS_OUT << "Execution complete. See " << config.outputFile << " for results." << std::endl;
            } else {
                TS_OUT << "Execution completed with errors. See " << config.outputFile << " for details." << std::endl;
            }
        }
        
        return exitCode;
    }
    catch (const std::exception& e) {
        // Restore streams before error output if redirected
        if (coutBackup != nullptr) {
            std::cout.rdbuf(coutBackup);
            std::cerr.rdbuf(cerrBackup);
            outputFileStream.close();
        }
        TS_ERR << "Error: " << e.what() << std::endl;
        return 1;
    }
}
