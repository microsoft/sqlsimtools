#pragma once

#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <iomanip>
#include <chrono>

namespace tpcesimbuild {

/**
 * Structured error entry for JSON output
 * Each error has a type, timestamp, and message
 */
struct ErrorEntry {
    std::string type;       // "tool_error" or "sql_error"
    std::string timestamp;  // ISO 8601 format
    std::string message;    // Error message
    
    ErrorEntry() = default;
    ErrorEntry(const std::string& t, const std::string& ts, const std::string& msg)
        : type(t), timestamp(ts), message(msg) {}
};

/**
 * Simple JSON output helper for tpcesimbuild
 * Provides basic JSON formatting without external dependencies
 */
class JsonOutput {
public:
    /**
     * Escape a string for JSON output
     */
    static std::string escapeJson(const std::string& str) {
        std::ostringstream oss;
        for (char c : str) {
            switch (c) {
                case '"':  oss << "\\\""; break;
                case '\\': oss << "\\\\"; break;
                case '\b': oss << "\\b"; break;
                case '\f': oss << "\\f"; break;
                case '\n': oss << "\\n"; break;
                case '\r': oss << "\\r"; break;
                case '\t': oss << "\\t"; break;
                default:
                    if (c < 32) {
                        oss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c);
                    } else {
                        oss << c;
                    }
            }
        }
        return oss.str();
    }
    
    /**
     * Get current timestamp in ISO 8601 format with milliseconds
     */
    static std::string getIsoTimestamp() {
        auto now = std::chrono::system_clock::now();
        auto time_t_now = std::chrono::system_clock::to_time_t(now);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
        
        std::tm tm_now;
        #ifdef _WIN32
        localtime_s(&tm_now, &time_t_now);
        #else
        localtime_r(&time_t_now, &tm_now);
        #endif
        
        std::ostringstream oss;
        oss << std::put_time(&tm_now, "%Y-%m-%dT%H:%M:%S");
        oss << '.' << std::setfill('0') << std::setw(3) << ms.count();
        return oss.str();
    }
};

/**
 * Build result data for JSON output
 */
struct BuildResult {
    // Version
    std::string version;
    
    // Configuration
    std::string databaseName;
    int scaleFactor = 0;
    int threadCount = 0;
    std::string serverEdition;
    
    // Status
    bool success = false;
    std::string startTime;
    std::string endTime;
    
    // Timing (in seconds)
    double totalTimeSeconds = 0.0;
    std::map<std::string, double> phaseTimings;  // phase name -> seconds
    
    // Table row counts
    std::map<std::string, long long> tableCounts;
    
    // Database size (detailed breakdown)
    long long databaseSizeMB = 0;
    long long dataUsedMB = 0;
    long long dataAllocatedMB = 0;
    long long logUsedMB = 0;
    long long logAllocatedMB = 0;
    
    // Errors - list of structured error entries
    std::vector<ErrorEntry> errors;
    
    /**
     * Output build result as JSON
     */
    std::string toJson() const {
        std::ostringstream json;
        json << std::fixed << std::setprecision(3);
        
        json << "{\n";
        json << "  \"version\": \"" << JsonOutput::escapeJson(version) << "\",\n";
        json << "  \"start_time\": \"" << JsonOutput::escapeJson(startTime) << "\",\n";
        json << "  \"end_time\": \"" << JsonOutput::escapeJson(endTime) << "\",\n";
        json << "  \"success\": " << (success ? "true" : "false") << ",\n";
        json << "  \"server_edition\": \"" << JsonOutput::escapeJson(serverEdition) << "\",\n";
        
        // Configuration
        json << "  \"configuration\": {\n";
        json << "    \"database\": \"" << JsonOutput::escapeJson(databaseName) << "\",\n";
        json << "    \"scale_factor\": " << scaleFactor << ",\n";
        json << "    \"threads\": " << threadCount << "\n";
        json << "  },\n";
        
        // Timing
        json << "  \"timing\": {\n";
        json << "    \"total_seconds\": " << totalTimeSeconds << ",\n";
        json << "    \"phases\": {\n";
        bool firstPhase = true;
        for (const auto& phase : phaseTimings) {
            if (!firstPhase) json << ",\n";
            json << "      \"" << JsonOutput::escapeJson(phase.first) << "\": " << phase.second;
            firstPhase = false;
        }
        json << "\n    }\n";
        json << "  },\n";
        
        // Table counts
        json << "  \"tables\": {\n";
        bool firstTable = true;
        for (const auto& table : tableCounts) {
            if (!firstTable) json << ",\n";
            json << "    \"" << JsonOutput::escapeJson(table.first) << "\": " << table.second;
            firstTable = false;
        }
        json << "\n  },\n";
        
        // Database size (detailed)
        json << "  \"database_size\": {\n";
        json << "    \"total_consumed_mb\": " << databaseSizeMB << ",\n";
        json << "    \"data_used_mb\": " << dataUsedMB << ",\n";
        json << "    \"data_allocated_mb\": " << dataAllocatedMB << ",\n";
        json << "    \"log_used_mb\": " << logUsedMB << ",\n";
        json << "    \"log_allocated_mb\": " << logAllocatedMB << "\n";
        json << "  },\n";
        
        // Errors block with total count and list of structured error entries
        json << "  \"errors\": {\n";
        json << "    \"total\": " << errors.size() << ",\n";
        json << "    \"list\": [";
        if (!errors.empty()) {
            json << "\n";
            for (size_t i = 0; i < errors.size(); ++i) {
                const auto& err = errors[i];
                json << "      {\n";
                json << "        \"type\": \"" << JsonOutput::escapeJson(err.type) << "\",\n";
                json << "        \"timestamp\": \"" << JsonOutput::escapeJson(err.timestamp) << "\",\n";
                json << "        \"message\": \"" << JsonOutput::escapeJson(err.message) << "\"\n";
                json << "      }";
                if (i < errors.size() - 1) json << ",";
                json << "\n";
            }
            json << "    ";
        }
        json << "]\n";
        json << "  }\n";
        
        json << "}\n";
        
        return json.str();
    }
};

} // namespace tpcesimbuild
