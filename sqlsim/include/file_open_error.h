#pragma once

#include <cerrno>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <filesystem>
#endif

// Capture errno immediately after a failed open, before formatting the message.
inline std::string describeFileOpenFailure([[maybe_unused]] const std::string& path, int savedErrno) {
    std::string reason = savedErrno == 0
        ? "The operating system did not report a reason"
        : std::generic_category().message(savedErrno);
    if (!reason.empty() && reason[0] >= 'a' && reason[0] <= 'z') {
        reason[0] = static_cast<char>(reason[0] - 'a' + 'A');
    }
#ifdef _WIN32
    // Windows can report an overlong ordinary path as "path not found".
    if ((savedErrno == ENOENT || savedErrno == ENAMETOOLONG) && path.rfind("\\\\?\\", 0) != 0) {
        std::error_code pathError;
        const auto fullPath = std::filesystem::absolute(path, pathError);
        const size_t length = pathError ? path.size() : fullPath.native().size();
        if (length > 259) {
            reason += "; the full path is " + std::to_string(length) +
                      " characters; Windows paths longer than 259 characters may require the \\\\?\\ prefix";
        }
    }
#endif
    return reason;
}
