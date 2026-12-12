#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace tpcesimbuild {

inline std::string validateBuildTarget(const std::string& name, bool dropExisting, bool useExisting) {
    if (name.empty() || name.size() > 128 ||
        name.find_first_of("'\"[]{}|\\/:*?<>;=") != std::string::npos ||
        std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; })) {
        return "Database name contains invalid characters or has an invalid length";
    }
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto last = lower.find_last_not_of(' ');
    lower.erase(last == std::string::npos ? 0 : last + 1);
    if (lower.empty() || lower == "master" || lower == "model" || lower == "msdb" ||
        lower == "tempdb" || lower == "mssqlsystemresource") {
        return "System databases cannot be used as build targets";
    }
    if (dropExisting && useExisting) {
        return "-drop and -use-existing are mutually exclusive";
    }
    return "";
}

inline std::string validateDatabaseContents(bool exists, bool hasUserObjects,
                                          bool dropExisting, bool useExisting) {
    if (useExisting) {
        if (!exists) return "-use-existing requires an existing empty database";
        if (hasUserObjects) return "-use-existing requires an empty database; no objects were deleted";
    } else if (exists && !dropExisting) {
        return "Database already exists; choose a new name or explicitly use -drop to destroy and recreate it";
    }
    return "";
}

} // namespace tpcesimbuild
