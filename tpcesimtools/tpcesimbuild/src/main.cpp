#include "schema_builder.h"
#include "timestamp_helper.h"
#include "json_output.h"
#include "version.h"
#include "database_safety.h"
#include "egen_loader.h"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <chrono>
#include <string>
#include <climits>
#include <cctype>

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
        if (consumed != value.size()) throw std::invalid_argument("trailing characters");
        if (output < minVal || output > maxVal) {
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
        errorMsg = "Error: Server name cannot be empty (-S requires a value)";
        return false;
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
    // Check for invalid format
    if (value.find("..") != std::string::npos) {
        errorMsg = "Error: Invalid server name format";
        return false;
    }
    return true;
}

bool validateDatabaseName(const std::string& value, std::string& errorMsg) {
    if (value.empty()) {
        errorMsg = "Error: Database name cannot be empty (-d requires a value)";
        return false;
    }
    if (value.length() > 128) {
        errorMsg = "Error: Database name exceeds maximum length";
        return false;
    }
    errorMsg = tpcesimbuild::validateBuildTarget(value, false, false);
    if (!errorMsg.empty()) {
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

void printUsage() {
    std::cout << "TPC-E Database Builder (tpcesimbuild) v" << TPCESIMBUILD_VERSION << "\n" << std::endl;
    std::cout << "TPC-E-inspired schema; not TPC-E compliant or an official TPC-E benchmark.\n" << std::endl;
    std::cout << "Usage: tpcesimbuild [options]\n" << std::endl;
    std::cout << "Note: Spaces after parameters are optional (e.g., '-S server' or '-Sserver')\n" << std::endl;
    std::cout << "Connection Options (one method required):" << std::endl;
    std::cout << "\n  Method 1: Full connection string" << std::endl;
    std::cout << "    -c <connection_string>  Full ODBC connection string" << std::endl;
    std::cout << "\n  Method 2: Build connection string" << std::endl;
    std::cout << "    -S <server>             SQL Server name (required)" << std::endl;
    std::cout << "\n    Authentication (choose one):" << std::endl;
    std::cout << "      -E                      Windows Authentication" << std::endl;
    std::cout << "      -A [mode]               Microsoft Entra auth (default: ActiveDirectoryInteractive)" << std::endl;
    std::cout << "                              Modes: ActiveDirectoryInteractive, ActiveDirectoryMsi" << std::endl;
    std::cout << "                              For user-assigned MI: -A ActiveDirectoryMsi -U <client_id>" << std::endl;
    std::cout << "      -T <access_token>       Access token authentication" << std::endl;
    std::cout << "      -U <username>           SQL Server username (use with -P for SQL auth)" << std::endl;
    std::cout << "                              Or client ID (use with -A ActiveDirectoryMsi for user-assigned MI)" << std::endl;
    std::cout << "      -P <password>           SQL Server password" << std::endl;
    std::cout << "\nBuild Options (all optional):\n" << std::endl;
    std::cout << "    -d <database>           Database name (default: TPCE)" << std::endl;
    std::cout << "                            Database created if -use-existing not specified" << std::endl;
    std::cout << "                            Required for Azure SQL Database and SQL database in Fabric" << std::endl;
    std::cout << "    -s <customers>          Customers (default: 1000; 1000..50000, multiples of 1000)" << std::endl;
    std::cout << "    -egen-input <dir>       Required external official EGen flat_in directory" << std::endl;
    std::cout << "    -egen-scale <n>         EGen customers per tpsE (default: 500; 1..1000000)" << std::endl;
    std::cout << "    -egen-days <n>          Eight-hour days of initial trades (default: 300; 1..3650)" << std::endl;
    std::cout << "    -n <threads>            Number of threads for parallel operations (default: 1, max: 1024)" << std::endl;
    std::cout << "                            Applies to indexes/FKs; EGen generation is sequential" << std::endl;
    std::cout << "    -drop                   Drop existing database if exists" << std::endl;
    std::cout << "                            DESTRUCTIVE: requires an explicit -d; default refuses existing databases" << std::endl;
    std::cout << "                            Not allowed for Azure SQL Database and SQL database in Fabric" << std::endl;
    std::cout << "    -noindex                Skip all indexes and foreign keys (creates heap tables)" << std::endl;
    std::cout << "                            Useful for demonstrating index impact on performance" << std::endl;
    std::cout << "    -use-existing           Use existing empty database" << std::endl;
    std::cout << "                            Refuses databases containing user objects; never deletes objects" << std::endl;
    std::cout << "                            Required for Azure SQL Database and SQL database in Fabric" << std::endl;
    std::cout << "    -buildscripts <path>    Path to SQL stored procedure scripts (default: sql/)" << std::endl;
    std::cout << "                            Must use scripts provided with tpcesimbuild" << std::endl;
    std::cout << "    -generate-script <file> Generate database creation script (SQL Server with filegroups)" << std::endl;
    std::cout << "\nOutput Options:\n" << std::endl;
    std::cout << "    -o <file>               Write all output to file" << std::endl;
    std::cout << "    -json                   Output build results as JSON (for automation)" << std::endl;
    std::cout << "    -v                      Verbose mode (detailed output)" << std::endl;
    std::cout << "    -h, -?, --help          Show this help message (default if no parameters specified)" << std::endl;
    std::cout << "\nExamples:" << std::endl;
    std::cout << "  # Minimal (localhost, 1000 customers, 500 customers/tpsE, 300 trade days):" << std::endl;
    std::cout << "  tpcesimbuild -E -egen-input C:\\EGen\\flat_in" << std::endl;
    std::cout << "\n  # Windows Authentication with existing database dropped and created:" << std::endl;
    std::cout << "  tpcesimbuild -S localhost -d TPCE -E -s 1000 -drop -egen-input C:\\EGen\\flat_in" << std::endl;
    std::cout << "\n  # SQL Authentication:" << std::endl;
    std::cout << "  tpcesimbuild -S localhost -d TPCE -U sa -P MyPassword -s 1000 -egen-input C:\\EGen\\flat_in" << std::endl;
    std::cout << "\n  # Generate CREATE DATABASE script only:" << std::endl;
    std::cout << "  tpcesimbuild -S localhost -E -generate-script create_tpce.sql" << std::endl;
    std::cout << "\n  # Azure SQL with Entra Interactive (prompts for login):" << std::endl;
    std::cout << "  tpcesimbuild -S myserver.database.windows.net -d TPCE -A -use-existing -s 1000 -egen-input C:\\EGen\\flat_in" << std::endl;
    std::cout << "\n  # Azure SQL with System-Assigned Managed Identity:" << std::endl;
    std::cout << "  tpcesimbuild -S myserver.database.windows.net -d TPCE -A ActiveDirectoryMsi -use-existing -s 1000 -egen-input C:\\EGen\\flat_in" << std::endl;
    std::cout << "\n  # Azure SQL with User-Assigned Managed Identity:" << std::endl;
    std::cout << "  tpcesimbuild -S myserver.database.windows.net -d TPCE -A ActiveDirectoryMsi -U <client_id> -use-existing -s 1000 -egen-input C:\\EGen\\flat_in" << std::endl;
    std::cout << "\n  # Azure SQL with Access Token:" << std::endl;
    std::cout << "  tpcesimbuild -S myserver.database.windows.net -d TPCE -T $token -use-existing -s 1000 -egen-input C:\\EGen\\flat_in" << std::endl;
}

// Helper to output JSON error for parameter validation failures (tool_error)
int jsonParamError(const std::string& error) {
    if (!OutputManager::instance().isJsonMode()) {
        return 1;  // Not in JSON mode, just return error code
    }
    tpcesimbuild::BuildResult result;
    result.version = TPCESIMBUILD_VERSION;
    result.startTime = tpcesimbuild::JsonOutput::getIsoTimestamp();
    result.endTime = result.startTime;
    result.success = false;
    result.errors.push_back(tpcesimbuild::ErrorEntry("tool_error", result.startTime, error));
    std::cout << result.toJson();
    return 1;
}

// Helper to output JSON result and return exit code
// errorType: "tool_error" for param/config errors, "sql_error" for connection/database errors
int outputJsonAndExit(tpcesimbuild::BuildResult& result, bool success, const std::string& error = "", const std::string& errorType = "sql_error") {
    result.endTime = tpcesimbuild::JsonOutput::getIsoTimestamp();
    result.success = success;
    if (!error.empty()) {
        result.errors.push_back(tpcesimbuild::ErrorEntry(errorType, result.endTime, error));
    }
    // Add any errors collected by OutputManager
    for (const auto& e : OutputManager::instance().getErrors()) {
        if (!e.empty()) {
            result.errors.push_back(tpcesimbuild::ErrorEntry(errorType, result.endTime, e));
        }
    }
    std::cout << result.toJson();
    return success ? 0 : 1;
}

int main(int argc, char* argv[]) {
    tpcesimbuild::BuildConfig config;
    tpcesimbuild::BuildResult buildResult;  // For JSON output
    
    // Early scan for -json flag (must be done before any output)
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "-json") {
            config.jsonOutput = true;
            OutputManager::instance().setJsonMode(true);
            break;
        }
    }
    
    // Record start time for JSON output
    buildResult.startTime = tpcesimbuild::JsonOutput::getIsoTimestamp();
    buildResult.version = TPCESIMBUILD_VERSION;
    
    // Output file option
    std::string outputFile;
    
    // SQL Server connection builder variables
    std::string sqlServer;
    std::string sqlDatabase;
    std::string sqlUsername;
    std::string sqlPassword;
    std::string accessToken;
    std::string authMode = "ActiveDirectoryInteractive";  // Default Entra mode
    bool useIntegratedSecurity = false;
    bool useEntraAuth = false;
    bool useAccessToken = false;
    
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
    
    // Validation error message
    std::string errorMsg;
    
    // Show help if no arguments provided
    if (argc == 1) {
        printUsage();
        return 0;
    }
    
    // Parse command line arguments
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        
        if (arg == "-h" || arg == "-?" || arg == "--help") {
            printUsage();
            return 0;
        }
        else if (arg == "-c" || (arg.length() > 2 && arg.substr(0, 2) == "-c")) {
            std::string value = getParamValue(i, argv, argc, arg, "-c");
            if (value.empty()) {
                TS_ERR << "Error: Connection string cannot be empty (-c requires a value)" << std::endl;
                return jsonParamError("Connection string cannot be empty (-c requires a value)");
            }
            config.connectionString = value;
        }
        else if (arg == "-S" || (arg.length() > 2 && arg.substr(0, 2) == "-S")) {
            std::string value = getParamValue(i, argv, argc, arg, "-S");
            if (!validateServerName(value, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return jsonParamError(errorMsg);
            }
            sqlServer = value;
        }
        else if (arg == "-drop") {
            config.dropExisting = true;
        }
        else if (arg == "-noindex") {
            config.createIndexes = false;
            config.createForeignKeys = false;
        }
        else if ((arg == "-d" || (arg.length() > 2 && arg.substr(0, 2) == "-d")) && arg != "-drop") {
            std::string value = getParamValue(i, argv, argc, arg, "-d");
            if (!validateDatabaseName(value, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return jsonParamError(errorMsg);
            }
            sqlDatabase = value;
            config.databaseName = sqlDatabase;
        }
        else if (arg == "-E") {
            useIntegratedSecurity = true;
        }
        else if (arg.substr(0, 2) == "-A") {
            useEntraAuth = true;
            // Check for auth mode: -A mode or -Amode
            std::string modeValue;
            if (arg.length() > 2) {
                // Format: -Amode
                modeValue = arg.substr(2);
            } else if (i + 1 < argc && argv[i + 1][0] != '-') {
                // Format: -A mode (optional)
                modeValue = argv[++i];
            }
            
            if (!modeValue.empty()) {
                authMode = modeValue;
                // Validate it's a known Entra auth mode
                if (authMode != "ActiveDirectoryInteractive" && 
                    authMode != "ActiveDirectoryMsi") {
                    TS_ERR << "Error: Invalid -A mode. Use 'ActiveDirectoryInteractive' or 'ActiveDirectoryMsi'" << std::endl;
                    return jsonParamError("Invalid -A mode. Use 'ActiveDirectoryInteractive' or 'ActiveDirectoryMsi'");
                }
            }
        }
        else if (arg == "-T" || (arg.length() > 2 && arg.substr(0, 2) == "-T")) {
            std::string value = getParamValue(i, argv, argc, arg, "-T");
            if (value.empty()) {
                TS_ERR << "Error: Access token cannot be empty (-T requires a value)" << std::endl;
                return jsonParamError("Access token cannot be empty (-T requires a value)");
            }
            accessToken = value;
            useAccessToken = true;
        }
        else if (arg == "-U" || (arg.length() > 2 && arg.substr(0, 2) == "-U")) {
            std::string value = getParamValue(i, argv, argc, arg, "-U");
            if (!validateUsername(value, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return jsonParamError(errorMsg);
            }
            sqlUsername = value;
        }
        else if (arg == "-P" || (arg.length() > 2 && arg.substr(0, 2) == "-P")) {
            std::string value = getParamValue(i, argv, argc, arg, "-P");
            if (value.empty()) {
                TS_ERR << "Error: Password cannot be empty (-P requires a value)" << std::endl;
                return jsonParamError("Password cannot be empty (-P requires a value)");
            }
            sqlPassword = value;
            TS_ERR << "WARNING: Password provided via command line is visible in process list and history." << std::endl;
            TS_ERR << "         Consider using -E (Windows Auth), -A (Entra), or -T (Token) instead." << std::endl;
        }
        else if (arg == "-egen-input") {
            config.egenInputPath = getParamValue(i, argv, argc, arg, "-egen-input");
            if (config.egenInputPath.empty()) {
                TS_ERR << "-egen-input requires the official flat_in directory" << std::endl;
                return jsonParamError("-egen-input requires the official flat_in directory");
            }
        }
        else if (arg == "-egen-scale" || arg == "-egen-days") {
            const auto value = getParamValue(i, argv, argc, arg, arg);
            int setting;
            if (!validateInteger(value, arg, setting, 1, arg == "-egen-scale" ? 1000000 : 3650, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return jsonParamError(errorMsg);
            }
            if (arg == "-egen-scale") config.egenScaleFactor = setting;
            else config.daysInitialTrades = setting;
        }
        else if (arg == "-scale" || arg == "-s" || (arg.length() > 2 && arg.substr(0, 2) == "-s")) {
            std::string value = getParamValue(i, argv, argc, arg, arg == "-scale" ? "-scale" : "-s");
            int scaleFactor;
            if (!validateInteger(value, "Customer count", scaleFactor, 1000, 50000, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                TS_ERR << "       (Limited for safety - modify source to override)" << std::endl;
                return jsonParamError(errorMsg);
            }
            // Warning for large scale factors
            if (scaleFactor > 10000) {
                TS_ERR << "\nWARNING: Large scale factor detected!" << std::endl;
                TS_ERR << "  Customers: " << scaleFactor << std::endl;
                TS_ERR << "  This may take considerable time and disk space." << std::endl;
            }
            config.scaleFactor = scaleFactor;
        }
        else if (arg == "-n" || (arg.length() > 2 && arg.substr(0, 2) == "-n")) {
            std::string value = getParamValue(i, argv, argc, arg, "-n");
            int threads;
            if (!validateInteger(value, "Thread count", threads, 1, 1024, errorMsg)) {
                TS_ERR << errorMsg << std::endl;
                return jsonParamError(errorMsg);
            }
            config.threadCount = threads;
        }
        else if (arg == "-use-existing") {
            config.useExisting = true;
        }
        else if (arg == "-buildscripts" || arg.substr(0, 13) == "-buildscripts") {
            std::string scriptsPath = getParamValue(i, argv, argc, arg, "-buildscripts");
            if (scriptsPath.empty()) {
                TS_ERR << "Error: -buildscripts requires a path" << std::endl;
                return jsonParamError("-buildscripts requires a path");
            }
            config.buildScriptsPath = scriptsPath;
        }
        else if (arg == "-generate-script" || arg.substr(0, 16) == "-generate-script") {
            config.generateScriptFile = getParamValue(i, argv, argc, arg, "-generate-script");
            if (config.generateScriptFile.empty()) {
                TS_ERR << "Error: -generate-script requires a filename" << std::endl;
                return jsonParamError("-generate-script requires a filename");
            }
        }
        else if (arg == "-o" || (arg.length() > 2 && arg.substr(0, 2) == "-o")) {
            std::string value = getParamValue(i, argv, argc, arg, "-o");
            if (value.empty()) {
                TS_ERR << "Error: Output file cannot be empty (-o requires a value)" << std::endl;
                return jsonParamError("Output file cannot be empty (-o requires a value)");
            }
            // Handle PowerShell dot-splitting: if value starts with "." or "\", 
            // it might be split from the filename
            if ((value == "." || value == "..") && i + 1 < argc) {
                // Check if next arg looks like a continuation (e.g., "\filename.txt")
                std::string nextArg = argv[i + 1];
                if (!nextArg.empty() && (nextArg[0] == '\\' || nextArg[0] == '/')) {
                    value += nextArg;
                    ++i;
                }
            }
            outputFile = value;
        }
        else if (arg == "-json") {
            config.jsonOutput = true;
        }
        else if (arg == "-v") {
            config.verbose = true;
        }
        else {
            TS_ERR << "tpcesimbuild error: Unknown option: " << arg << ". Use -help to see valid parameters" << std::endl;
            return jsonParamError("tpcesimbuild error: Unknown option: " + arg + ". Use -help to see valid parameters");
        }
    }
    
    errorMsg = tpcesimbuild::validateBuildTarget(config.databaseName, config.dropExisting, config.useExisting);
    if (errorMsg.empty() && config.dropExisting && sqlDatabase.empty()) {
        errorMsg = "-drop requires an explicit database name (-d)";
    }
    if (!errorMsg.empty()) {
        TS_ERR << errorMsg << std::endl;
        return jsonParamError(errorMsg);
    }
    // Validate authentication parameter combinations
    int authMethodCount = 0;
    if (useIntegratedSecurity) authMethodCount++;
    if (useEntraAuth) authMethodCount++;
    if (useAccessToken) authMethodCount++;
    if (!sqlUsername.empty() || !sqlPassword.empty()) authMethodCount++;
    
    if (authMethodCount > 1) {
        TS_ERR << "tpcesimbuild error: Cannot mix authentication methods (-E, -A, -T, -U/-P)" << std::endl;
        return jsonParamError("tpcesimbuild error: Cannot mix authentication methods (-E, -A, -T, -U/-P)");
    }
    
    // Default to localhost if no server specified and using SQL Server parameters
    if (sqlServer.empty() && config.connectionString.empty() && 
        (useIntegratedSecurity || useAccessToken || useEntraAuth || !sqlUsername.empty())) {
        sqlServer = "localhost";
    }
    
    // Default database name if not specified
    if (sqlDatabase.empty() && !sqlServer.empty()) {
        sqlDatabase = "TPCE";
        config.databaseName = sqlDatabase;
    }
    
    // Build connection string if SQL Server flags were used
    if (!sqlServer.empty()) {
        if (!config.connectionString.empty()) {
            TS_ERR << "Error: Cannot use both -c and -S/-d/-E/-U/-P options" << std::endl;
            return jsonParamError("Cannot use both -c and -S/-d/-E/-U/-P options");
        }
        
        config.connectionString = "Driver={ODBC Driver 18 for SQL Server};Server=" + sqlServer + ";";
        
        // For Azure SQL Database and Fabric, connect directly to target database (USE statement not supported)
        // For SQL Server with -use-existing, also connect directly to target database
        // For SQL Server without -use-existing, connect to master for database creation
        bool isAzureServer = (sqlServer.find(".database.windows.net") != std::string::npos ||
                              sqlServer.find(".fabric.microsoft.com") != std::string::npos);

        if ((isAzureServer || useAccessToken) && !config.useExisting) {
            TS_ERR << "Azure SQL, Fabric and access-token builds require -use-existing" << std::endl;
            return jsonParamError("Azure SQL, Fabric and access-token builds require -use-existing");
        }
        
        // Validate that -drop is not used with Azure/Fabric
        if (isAzureServer && config.dropExisting) {
            TS_ERR << "Error: -drop flag is not allowed for Azure SQL Database or Fabric. Database must already exist." << std::endl;
            return jsonParamError("-drop flag is not allowed for Azure SQL Database or Fabric");
        }
        
        if (isAzureServer || config.useExisting) {
            config.connectionString += "Database=" + sqlDatabase + ";";
        } else {
            config.connectionString += "Database=master;";
        }
        
        if (useIntegratedSecurity) {
            config.connectionString += "Trusted_Connection=Yes;";
        } else if (useAccessToken) {
            // Access token is passed separately via SQL_COPT_SS_ACCESS_TOKEN
            // Do not add any authentication keywords to connection string
        } else if (useEntraAuth) {
            config.connectionString += "Authentication=" + authMode + ";";
            // For user-assigned managed identity, add the client ID
            if (authMode == "ActiveDirectoryMsi" && !sqlUsername.empty()) {
                config.connectionString += "UID=" + sqlUsername + ";";
            }
        } else if (!sqlUsername.empty()) {
            config.connectionString += "UID=" + sqlUsername + ";";
            // Check for password in environment variable (for testing only)
            if (sqlPassword.empty()) {
                const char* envPassword = std::getenv("TPCE_SQL_PASSWORD");
                if (envPassword) {
                    sqlPassword = envPassword;
                }
            }
            if (!sqlPassword.empty()) {
                config.connectionString += "PWD=" + sqlPassword + ";";
            }
        } else {
            TS_ERR << "Error: Must specify either -E (Windows Auth), -A (Entra), -T (Token), or -U (SQL Auth)" << std::endl;
            return jsonParamError("Must specify either -E (Windows Auth), -A (Entra), -T (Token), or -U (SQL Auth)");
        }
        
        config.connectionString += "TrustServerCertificate=Yes;";
        
        // Add application name for connection tracking
        config.connectionString += "APP=tpcesimbuild;";
    }
    
    // Validate configuration
    // Save the access token to the config
    if (useAccessToken && !accessToken.empty()) {
        config.accessToken = accessToken;
    }
    if (config.generateScriptFile.empty()) {
        errorMsg = tpcesimbuild::validateEgenSettings(config);
        if (!errorMsg.empty()) {
            TS_ERR << errorMsg << std::endl;
            return jsonParamError(errorMsg);
        }
    } else if (config.scaleFactor % 1000 != 0) {
        return jsonParamError("EGen customer count (-s) must be a multiple of 1000");
    }

    // Set up file output if requested (must be before any output)
    std::ofstream outputFileStream;
    std::streambuf* coutBackup = nullptr;
    std::streambuf* cerrBackup = nullptr;
    
    if (!outputFile.empty()) {
        outputFileStream.open(outputFile);
        if (!outputFileStream.is_open()) {
            std::cerr << "Error: Cannot open output file '" << outputFile << "'" << std::endl;
            return jsonParamError("Cannot open output file '" + outputFile + "'");
        }
        // Redirect stdout and stderr to file
        coutBackup = std::cout.rdbuf(outputFileStream.rdbuf());
        cerrBackup = std::cerr.rdbuf(outputFileStream.rdbuf());
        
        // Print status to console (using backup buffer)
        std::ostream consoleOut(coutBackup);
        consoleOut << "Writing output to: " << outputFile << std::endl;
    }

    // Print connection string in verbose mode
    if (config.verbose && !config.generateScriptFile.empty()) {
        TS_OUT << "[VERBOSE] Generating database creation script" << std::endl;
    }
    if (config.verbose && config.generateScriptFile.empty()) {
        TS_OUT << "[VERBOSE] ODBC Connection String: " << config.connectionString << std::endl;
        if (useAccessToken) {
            TS_OUT << "[VERBOSE] Using access token authentication (token length: " << accessToken.length() << " chars)" << std::endl;
        }
        TS_OUT << "[VERBOSE] Command line: " << commandLine << std::endl;
    }

    // Handle script generation mode
    if (!config.generateScriptFile.empty()) {
        try {
            TS_OUT << std::string(70, '=') << std::endl;
            TS_OUT << "Generating Database Creation Script" << std::endl;
            TS_OUT << std::string(70, '=') << std::endl;
            TS_OUT << "Database: " << config.databaseName << std::endl;
            TS_OUT << "Scale Factor: " << config.scaleFactor << " customers" << std::endl;
            TS_OUT << "Output File: " << config.generateScriptFile << std::endl;
            
            tpcesimbuild::SchemaBuilder builder(config);
            
            if (!builder.generateDatabaseScript(config.generateScriptFile)) {
                TS_ERR << "Script generation FAILED!" << std::endl;
                // Restore streams before exit
                if (coutBackup) std::cout.rdbuf(coutBackup);
                if (cerrBackup) std::cerr.rdbuf(cerrBackup);
                if (outputFileStream.is_open()) {
                    outputFileStream.close();
                    std::cout << "Output written to: " << outputFile << std::endl;
                }
                return jsonParamError("Script generation failed");
            }
            
            TS_OUT << "Script generated successfully!" << std::endl;
            TS_OUT << "Next steps:" << std::endl;
            TS_OUT << "  1. Review and customize the script (file paths, sizes)" << std::endl;
            TS_OUT << "  2. Execute the script to create the database" << std::endl;
            TS_OUT << "  3. Run: tpcesimbuild -S <server> -d " << config.databaseName << " -use-existing -s " << config.scaleFactor
                   << " -egen-input <path-to-flat_in>" << std::endl;
            
            // Restore streams and close file
            if (coutBackup) std::cout.rdbuf(coutBackup);
            if (cerrBackup) std::cerr.rdbuf(cerrBackup);
            if (outputFileStream.is_open()) {
                outputFileStream.close();
                std::cout << "Output written to: " << outputFile << std::endl;
            }
            
            // Output JSON if requested
            if (config.jsonOutput) {
                buildResult.endTime = tpcesimbuild::JsonOutput::getIsoTimestamp();
                buildResult.success = true;
                buildResult.serverEdition = "N/A (script generation only)";
                buildResult.databaseName = config.databaseName;
                buildResult.scaleFactor = config.scaleFactor;
                std::cout << buildResult.toJson();
            }
            
            return 0;
        }
        catch (const std::exception& e) {
            TS_ERR << "Error: " << e.what() << std::endl;
            // Restore streams before exit
            if (coutBackup) std::cout.rdbuf(coutBackup);
            if (cerrBackup) std::cerr.rdbuf(cerrBackup);
            if (outputFileStream.is_open()) {
                outputFileStream.close();
                std::cout << "Output written to: " << outputFile << std::endl;
            }
            return jsonParamError(std::string("Exception: ") + e.what());
        }
    }

    if (config.connectionString.empty()) {
        TS_ERR << "Error: Connection string is required (use -c or -S/-d/-E)" << std::endl;
        if (!config.jsonOutput) printUsage();
        // Restore streams before exit
        if (coutBackup) std::cout.rdbuf(coutBackup);
        if (cerrBackup) std::cerr.rdbuf(cerrBackup);
        if (outputFileStream.is_open()) {
            outputFileStream.close();
            std::cout << "Output written to: " << outputFile << std::endl;
        }
        return jsonParamError("Connection string is required (use -c or -S/-d/-E)");
    }
    
    // Check if ODBC driver is available
    TS_OUT << std::string(70, '=') << std::endl;
    TS_OUT << "TPC-E Database Builder (tpcesimbuild) v" << TPCESIMBUILD_VERSION << std::endl;
    TS_OUT << std::string(70, '=') << std::endl;
    
    // Display configuration summary
    TS_OUT << "Server:       " << (sqlServer.empty() ? "(from connection string)" : sqlServer) << std::endl;
    
    // Display authentication method
    std::string authDisplay;
    if (useIntegratedSecurity) {
        authDisplay = "Windows Authentication";
    } else if (useEntraAuth) {
        if (authMode == "ActiveDirectoryMsi") {
            authDisplay = "Microsoft Entra (Managed Identity)";
        } else {
            authDisplay = "Microsoft Entra (Interactive)";
        }
    } else if (useAccessToken) {
        authDisplay = "Access Token";
    } else if (!sqlUsername.empty()) {
        authDisplay = "SQL Authentication";
    } else {
        authDisplay = "(from connection string)";
    }
    TS_OUT << "Auth:         " << authDisplay << std::endl;
    TS_OUT << "Database:     " << config.databaseName << std::endl;
    TS_OUT << "Scale Factor: " << config.scaleFactor << " customers" << std::endl;
    
    // Calculate and show expected trade count
    long long expectedTrades = static_cast<long long>(config.scaleFactor) * config.daysInitialTrades * 28800 /
                               config.egenScaleFactor;
    TS_OUT << "Trades:       ~" << expectedTrades << std::endl;
    TS_OUT << "EGen:         " << tpcesimbuild::egenVersion() << ", " << config.egenScaleFactor
           << " customers/tpsE, " << config.daysInitialTrades << " initial trade days" << std::endl;
    
    // Show parallel threads if > 1
    if (config.threadCount > 1) {
        TS_OUT << "Threads:      " << config.threadCount << " (parallel)" << std::endl;
    }
    
    if (config.dropExisting) {
        TS_OUT << "Drop:         YES (will drop and recreate)" << std::endl;
    } else if (config.useExisting) {
        TS_OUT << "Mode:         Use existing database" << std::endl;
    }
    if (!config.createIndexes) {
        TS_OUT << "Indexes:      DISABLED (heap tables, no foreign keys)" << std::endl;
    }
    TS_OUT << std::string(70, '=') << std::endl;
    
    // Populate buildResult configuration
    buildResult.databaseName = config.databaseName;
    buildResult.scaleFactor = config.scaleFactor;
    buildResult.threadCount = config.threadCount;
    
    TS_OUT << "[PHASE 1] Checking ODBC Driver Availability" << std::endl;
    TS_OUT << std::string(70, '=') << std::endl;
    std::string driverError;
    if (!tpcesimbuild::ODBCHelper::checkDriverAvailable(driverError)) {
        TS_ERR << driverError << std::endl;
        if (config.jsonOutput) {
            return outputJsonAndExit(buildResult, false, driverError);
        }
        return 1;
    }
    TS_OUT << "ODBC Driver check: OK" << std::endl;
    
    // Track overall start time
    auto overallStartTime = std::chrono::high_resolution_clock::now();
    
    // Build database
    try {
        TS_OUT << std::string(70, '=') << std::endl;
        TS_OUT << "[PHASE 2] Database Setup" << std::endl;
        TS_OUT << std::string(70, '=') << std::endl;
        
        tpcesimbuild::SchemaBuilder builder(config);
        
        if (!builder.build()) {
            TS_ERR << "Database build FAILED!" << std::endl;
            if (config.jsonOutput) {
                return outputJsonAndExit(buildResult, false, "Database build failed");
            }
            return 1;
        }
        
        TS_OUT << std::string(70, '=') << std::endl;
        TS_OUT << "Database '" << config.databaseName << "' built successfully!" << std::endl;
        TS_OUT << "Ready for TPC-E workload simulation." << std::endl;
        
        // Calculate and display total elapsed time
        auto overallEndTime = std::chrono::high_resolution_clock::now();
        auto totalSeconds = std::chrono::duration_cast<std::chrono::seconds>(overallEndTime - overallStartTime).count();
        double totalMinutes = totalSeconds / 60.0;
        buildResult.totalTimeSeconds = static_cast<double>(totalSeconds);
        TS_OUT << "  Completed in " << std::fixed << std::setprecision(1) << totalMinutes << " minutes" << std::endl;
        
        // Note: JSON output on success is handled by SchemaBuilder::build()
        // Only exit with success code if in JSON mode
        if (config.jsonOutput) {
            return 0;
        }
    }
    catch (const std::exception& e) {
        TS_ERR << "Error: " << e.what() << std::endl;
        // Restore streams before exit
        if (coutBackup) std::cout.rdbuf(coutBackup);
        if (cerrBackup) std::cerr.rdbuf(cerrBackup);
        if (outputFileStream.is_open()) {
            outputFileStream.close();
            std::cout << "Output written to: " << outputFile << std::endl;
        }
        if (config.jsonOutput) {
            return outputJsonAndExit(buildResult, false, std::string("Exception: ") + e.what());
        }
        return 1;
    }
    
    // Restore streams and close file
    if (coutBackup) std::cout.rdbuf(coutBackup);
    if (cerrBackup) std::cerr.rdbuf(cerrBackup);
    if (outputFileStream.is_open()) {
        outputFileStream.close();
        std::cout << "Output written to: " << outputFile << std::endl;
    }
    
    return 0;
}
