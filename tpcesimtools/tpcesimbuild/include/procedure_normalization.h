#pragma once

#include <cctype>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

namespace tpcesimbuild {
namespace procedure_detail {

struct Token {
    std::string text;
    size_t position;
};

inline std::string maskLiteralsAndComments(const std::string& sql, bool& complete) {
    std::string code = sql;
    enum class State { Code, LineComment, BlockComment, String, Bracket, QuotedIdentifier };
    State state = State::Code;
    int depth = 0;
    for (size_t i = 0; i < sql.size(); ++i) {
        const char ch = sql[i];
        const char next = i + 1 < sql.size() ? sql[i + 1] : '\0';
        const auto hide = [&](size_t position) {
            if (code[position] != '\n' && code[position] != '\r') code[position] = ' ';
        };
        if (state == State::Code) {
            if (ch == '-' && next == '-') {
                state = State::LineComment;
                hide(i);
                hide(++i);
            } else if (ch == '/' && next == '*') {
                state = State::BlockComment;
                depth = 1;
                hide(i);
                hide(++i);
            } else if (ch == '\'' || ch == '[' || ch == '"') {
                state = ch == '\'' ? State::String :
                        ch == '[' ? State::Bracket : State::QuotedIdentifier;
                hide(i);
            }
        } else if (state == State::LineComment) {
            hide(i);
            if (ch == '\n') state = State::Code;
        } else if (state == State::BlockComment) {
            hide(i);
            if (ch == '/' && next == '*') {
                ++depth;
                hide(++i);
            } else if (ch == '*' && next == '/') {
                hide(++i);
                if (--depth == 0) state = State::Code;
            }
        } else {
            hide(i);
            const char closing = state == State::String ? '\'' :
                                 state == State::Bracket ? ']' : '"';
            if (ch == closing) {
                if (next == closing) hide(++i);
                else state = State::Code;
            }
        }
    }
    complete = state == State::Code || state == State::LineComment;
    return code;
}

inline std::vector<Token> tokens(const std::string& code) {
    std::vector<Token> result;
    for (size_t i = 0; i < code.size();) {
        const auto identifier = [](char ch) {
            return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' ||
                   ch == '@' || ch == '#' || ch == '$';
        };
        if (!identifier(code[i])) { ++i; continue; }
        const size_t start = i;
        std::string text;
        while (i < code.size() && identifier(code[i])) {
            text += static_cast<char>(std::toupper(static_cast<unsigned char>(code[i++])));
        }
        result.push_back({std::move(text), start});
    }
    return result;
}

inline std::string trimUpper(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    text = text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    for (auto& ch : text) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    // Whitespace between tokens is immaterial, but only the exact two-word commands qualify.
    std::string result;
    bool space = false;
    for (const char ch : text) {
        if (std::isspace(static_cast<unsigned char>(ch))) {
            space = true;
        } else {
            if (space && !result.empty() && ch != ';') result += ' ';
            result += ch;
            space = false;
        }
    }
    return result;
}

} // namespace procedure_detail

// The imported kit spreads transaction boundaries across procedure calls. The runtime
// owns those boundaries instead; leave source files and every non-procedure batch intact.
inline std::string normalizeProcedureTransactions(const std::string& batch) {
    bool complete = false;
    const auto code = procedure_detail::maskLiteralsAndComments(batch, complete);
    const auto tokens = procedure_detail::tokens(code);
    if (tokens.size() < 2 || tokens[0].text != "CREATE" ||
        (tokens[1].text != "PROCEDURE" && tokens[1].text != "PROC")) return batch;
    if (!complete) throw std::runtime_error("Unterminated literal/comment in CREATE PROCEDURE batch");

    std::string normalized = batch;
    for (size_t i = 2; i < tokens.size(); ++i) {
        const auto& token = tokens[i];
        const auto next = i + 1 < tokens.size() ? tokens[i + 1].text : "";
        const bool beginTransaction = token.text == "BEGIN" &&
            (next == "TRANSACTION" || next == "TRAN" || next == "DISTRIBUTED");
        const bool otherBoundary = token.text == "COMMIT" || token.text == "ROLLBACK" ||
            (token.text == "SAVE" && (next == "TRANSACTION" || next == "TRAN")) ||
            (token.text == "SET" && next == "IMPLICIT_TRANSACTIONS");
        if (!beginTransaction && !otherBoundary) continue;

        const auto preceding = code.rfind('\n', token.position);
        const size_t start = preceding == std::string::npos ? 0 : preceding + 1;
        const auto following = code.find('\n', token.position);
        const size_t end = following == std::string::npos ? code.size() : following;
        auto statement = procedure_detail::trimUpper(code.substr(start, end - start));
        if (!statement.empty() && statement.back() == ';') statement.pop_back();
        if (statement != "BEGIN TRANSACTION" && statement != "COMMIT TRANSACTION") {
            throw std::runtime_error("Unsupported transaction syntax in CREATE PROCEDURE: " + statement);
        }
        // Erase only executable characters, retaining comments and their exact contents.
        for (size_t position = start; position < end; ++position) {
            if (code[position] != ' ' && code[position] != '\t' && code[position] != '\r')
                normalized[position] = ' ';
        }
    }
    return normalized;
}

// The kit names 64 duplicate TRADE_TYPE indexes and a named PK not created by
// this builder. Let the optimizer use the existing PK without changing other hints.
inline std::string normalizeProcedureForDeployment(const std::string& batch) {
    std::string normalized = normalizeProcedureTransactions(batch);
    bool complete = false;
    const auto code = procedure_detail::maskLiteralsAndComments(normalized, complete);
    const auto tokens = procedure_detail::tokens(code);
    if (tokens.size() < 2 || tokens[0].text != "CREATE" ||
        (tokens[1].text != "PROCEDURE" && tokens[1].text != "PROC")) return normalized;

    static const std::regex hint(
        R"(^\s+WITH\s*\(\s*INDEX\s*\(\s*(?:IX_TT_NC_index(?:[0-9]|[1-5][0-9]|6[0-3])|PK_TRADE_TYPE)\s*\)\s*\))",
        std::regex_constants::icase);
    for (const auto& token : tokens) {
        if (token.text != "TRADE_TYPE") continue;
        const auto start = token.position + token.text.size();
        std::match_results<std::string::const_iterator> match;
        if (!std::regex_search(code.cbegin() + start, code.cend(), match, hint)) continue;
        const auto end = start + static_cast<size_t>(match.length());
        // Keep offsets, line endings, and masked comment/literal contents unchanged.
        for (size_t position = start; position < end; ++position) {
            if (!std::isspace(static_cast<unsigned char>(code[position])))
                normalized[position] = ' ';
        }
    }
    return normalized;
}

} // namespace tpcesimbuild
