#pragma once

#include <string>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <iostream>
#include <vector>

/**
 * Timestamp utility for adding timestamps to output
 */
class TimestampHelper {
public:
    /**
     * Get current timestamp formatted as "YYYY-MM-DD HH:MM:SS.mmm | "
     */
    static std::string getCurrentTimestamp() {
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
        oss << std::put_time(&tm_now, "%Y-%m-%d %H:%M:%S");
        oss << '.' << std::setfill('0') << std::setw(3) << ms.count() << " | ";
        return oss.str();
    }
    
    /**
     * Prefix every line in a string with a timestamp
     */
    static std::string prefixLines(const std::string& text) {
        if (text.empty()) return text;
        
        std::string timestamp = getCurrentTimestamp();
        std::ostringstream result;
        std::istringstream stream(text);
        std::string line;
        
        while (std::getline(stream, line)) {
            result << timestamp << line;
            if (!stream.eof()) {
                result << '\n';
            }
        }
        
        // Handle case where text ends with newline
        if (!text.empty() && text.back() == '\n') {
            result << '\n';
        }
        
        return result.str();
    }
};

// Helper macro to print with timestamp
#define TS_OUT std::cout << TimestampHelper::getCurrentTimestamp()
#define TS_ERR std::cerr << TimestampHelper::getCurrentTimestamp()

// Forward declaration - OutputManager must be defined before this function is used
class OutputManager;

// Helper function to print multi-line error messages with timestamps on each line
// In JSON mode, collects errors for JSON output instead of printing
// NOTE: Implementation below after OutputManager is defined
void printMultiLineError(const std::string& message);

/**
 * Output manager for controlling output based on JSON mode
 * When JSON mode is enabled, stdout is suppressed and messages are collected
 */
class OutputManager {
public:
    static OutputManager& instance() {
        static OutputManager inst;
        return inst;
    }
    
    void setJsonMode(bool enabled) { jsonMode_ = enabled; }
    bool isJsonMode() const { return jsonMode_; }
    
    // Add error for JSON output
    void addError(const std::string& error) {
        if (!error.empty()) {
            errors_.push_back(error);
        }
    }
    
    // Log error to stderr (with timestamp) AND collect for JSON output
    void logError(const std::string& error) {
        if (!error.empty()) {
            errors_.push_back(error);
            if (!jsonMode_) {
                std::cerr << TimestampHelper::getCurrentTimestamp() << error << std::endl;
            }
        }
    }
    
    const std::vector<std::string>& getErrors() const { return errors_; }
    void clearErrors() { errors_.clear(); }
    
private:
    OutputManager() = default;
    bool jsonMode_ = false;
    std::vector<std::string> errors_;
};

/**
 * Null stream that discards output (used in JSON mode)
 */
class NullStream : public std::ostream {
    class NullBuffer : public std::streambuf {
    public:
        int overflow(int c) override { return c; }
    } nullBuffer_;
public:
    NullStream() : std::ostream(&nullBuffer_) {}
};

// Global null stream instance
inline NullStream& getNullStream() {
    static NullStream ns;
    return ns;
}

// Helper macros to print with timestamp (suppressed in JSON mode)
#define TS_OUT (OutputManager::instance().isJsonMode() ? getNullStream() : (std::cout << TimestampHelper::getCurrentTimestamp()))
#define TS_ERR (OutputManager::instance().isJsonMode() ? (OutputManager::instance().addError(""), getNullStream()) : (std::cerr << TimestampHelper::getCurrentTimestamp()))

// Helper macro for continuation output (like " OK" after a "Doing something..." message)
// Suppressed in JSON mode using the global OutputManager singleton
#define COUT_IF_NOT_JSON (OutputManager::instance().isJsonMode() ? getNullStream() : std::cout)

// Implementation of printMultiLineError (after OutputManager is defined)
inline void printMultiLineError(const std::string& message) {
    std::istringstream stream(message);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty()) {
            if (OutputManager::instance().isJsonMode()) {
                // In JSON mode, collect errors for JSON output
                OutputManager::instance().addError(line);
            } else {
                // In text mode, print with timestamp
                std::cerr << TimestampHelper::getCurrentTimestamp() << line << std::endl;
            }
        }
    }
}
