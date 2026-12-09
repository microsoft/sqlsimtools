#include "xel_replay.h"
#include "file_open_error.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <iostream>
#include <stdexcept>
#include <charconv>
#include <iomanip>

namespace {
struct SqlToken {
    size_t begin, end;
    std::string text;
    bool literal = false;
    bool identifier = false;
};

std::vector<SqlToken> replayTokens(const std::string& sql) {
    std::vector<SqlToken> tokens;
    for (size_t i = 0; i < sql.size();) {
        const auto start = i;
        const unsigned char c = static_cast<unsigned char>(sql[i]);
        if (std::isspace(c)) { ++i; continue; }
        if (sql.compare(i, 2, "--") == 0) {
            i = sql.find('\n', i + 2);
            if (i == std::string::npos) break;
            continue;
        }
        if (sql.compare(i, 2, "/*") == 0) {
            size_t depth = 1; i += 2;
            while (i < sql.size() && depth) {
                if (sql.compare(i, 2, "/*") == 0) { ++depth; i += 2; }
                else if (sql.compare(i, 2, "*/") == 0) { --depth; i += 2; }
                else ++i;
            }
            if (depth) throw std::runtime_error("Unterminated comment in replay RPC");
            continue;
        }
        if (c == '\'' || c == '"' || c == '[') {
            const char closing = c == '[' ? ']' : static_cast<char>(c);
            bool closed = false; ++i;
            while (i < sql.size()) {
                if (sql[i++] != closing) continue;
                if (i < sql.size() && sql[i] == closing) { ++i; continue; }
                closed = true; break;
            }
            if (!closed) throw std::runtime_error("Unterminated quoted token in replay RPC");
            std::string text = c == '\'' ? "" : sql.substr(start + 1, i - start - 2);
            std::transform(text.begin(), text.end(), text.begin(),
                [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
            tokens.push_back({start, i, std::move(text), c == '\'', c != '\''});
            continue;
        }
        if (std::isalnum(c) || c == '@' || c == '_' || c == '#') {
            while (i < sql.size()) {
                const auto value = static_cast<unsigned char>(sql[i]);
                if (!std::isalnum(value) && value != '@' && value != '_' && value != '#' && value != '$') break;
                ++i;
            }
        } else ++i;
        auto text = sql.substr(start, i - start);
        std::transform(text.begin(), text.end(), text.begin(),
            [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
        tokens.push_back({start, i, std::move(text), false});
    }
    return tokens;
}

std::string trimReplaySql(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::string replayArgumentValue(const std::string& argument) {
    const auto tokens = replayTokens(argument);
    if (tokens.size() > 2 && tokens[0].text.rfind("@", 0) == 0 && tokens[1].text == "=")
        return trimReplaySql(argument.substr(tokens[2].begin));
    return trimReplaySql(argument);
}

int replayHandleNumber(const std::string& text) {
    int handle = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), handle);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || handle <= 0)
        throw std::runtime_error("Replay prepared handle must be a positive captured integer");
    return handle;
}

bool replayNumberLiteral(const std::string& text) {
    size_t i = 0;
    if (i < text.size() && (text[i] == '-' || text[i] == '+')) ++i;
    size_t digits = 0;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) { ++i; ++digits; }
    if (i < text.size() && text[i] == '.') {
        ++i;
        while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) { ++i; ++digits; }
    }
    if (!digits) return false;
    if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
        ++i;
        if (i < text.size() && (text[i] == '-' || text[i] == '+')) ++i;
        const auto start = i;
        while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) ++i;
        if (i == start) return false;
    }
    return i == text.size();
}

struct PreparedReplaySql {
    std::string sql;
    std::vector<std::string> names;
    size_t bytes() const {
        size_t result = sql.size() + 128;
        for (const auto& name : names) result += name.size() + sizeof(std::string);
        return result;
    }
};

struct PreparedReplaySession {
    std::unordered_map<std::string, int> variables;
    std::unordered_map<int, PreparedReplaySql> handles;
    size_t bytes = 0;
};

// XEvent data_stream is a trace RPC record envelope, not a TDS network packet.
// Only datetime2 payloads are interpreted; other values retain the existing
// declaration-preserving text path.
std::vector<std::string> rawReplayTemporalValues(const std::string& hex,
                                                const std::string& procedure, size_t arguments) {
    if (hex.empty()) return {};
    const auto invalid = []() { throw std::runtime_error("Invalid or unsupported replay RPC data_stream"); };
    const size_t prefix = hex.compare(0, 2, "0x") == 0 || hex.compare(0, 2, "0X") == 0 ? 2 : 0;
    if ((hex.size() - prefix) % 2 != 0) invalid();
    const auto digit = [&](char value) -> unsigned {
        if (value >= '0' && value <= '9') return value - '0';
        if (value >= 'a' && value <= 'f') return value - 'a' + 10;
        if (value >= 'A' && value <= 'F') return value - 'A' + 10;
        invalid(); return 0;
    };
    std::vector<unsigned char> data;
    data.reserve((hex.size() - prefix) / 2);
    for (size_t i = prefix; i < hex.size(); i += 2)
        data.push_back(static_cast<unsigned char>((digit(hex[i]) << 4) | digit(hex[i + 1])));
    const auto number = [&](size_t offset, size_t bytes) -> uint32_t {
        if (offset > data.size() || bytes > data.size() - offset) invalid();
        uint32_t value = 0;
        for (size_t i = 0; i < bytes; ++i) value |= static_cast<uint32_t>(data[offset + i]) << (8 * i);
        return value;
    };
    const auto text = [&](size_t offset, size_t bytes) {
        if (bytes % 2 || offset > data.size() || bytes > data.size() - offset) invalid();
        std::string result;
        for (size_t i = 0; i < bytes; i += 2) {
            const auto c = number(offset + i, 2);
            if (c < 32 || c > 126) invalid();
            result += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return result;
    };
    if (number(0, 4) != 0 || number(4, 4) != arguments + 1) invalid();
    const size_t nameBytes = number(8, 2);
    const auto name = text(10, nameBytes);
    const auto dot = name.find_last_of('.');
    if (name.substr(dot == std::string::npos ? 0 : dot + 1) != procedure) invalid();
    size_t offset = 10 + nameBytes;
    std::vector<std::string> values(arguments);
    for (size_t i = 0; i <= arguments; ++i) {
        const size_t size = number(offset, 4);
        if (offset > data.size() || size > data.size() - offset || size < 10) invalid();
        const auto flags = number(offset + 4, 2);
        const size_t labelBytes = number(offset + 6, 2);
        const auto type = number(offset + 8, 2);
        if (labelBytes > size - 10) invalid();
        const auto label = text(offset + 10, labelBytes);
        const size_t payload = offset + 10 + labelBytes;
        const size_t payloadBytes = size - 10 - labelBytes;
        if (i == arguments) {
            if (type != 0x438 || flags != 3 || label != "int" || payloadBytes != 4) invalid();
        } else if (type & 0x400) {
            invalid();
        } else if ((type & 0xff) == 0x2a) {
            if (flags != 0x87 || (type != 0x2a && type != 0x402a) ||
                label.size() != 12 || label.compare(0, 10, "datetime2(") != 0 ||
                label[10] < '0' || label[10] > '7' || label[11] != ')') invalid();
            if (type == 0x402a) {
                if (payloadBytes != 0) invalid();
                values[i] = "NULL";
            } else {
                if (payloadBytes != 16) invalid();
                const auto year = number(payload, 2), month = number(payload + 2, 2);
                const auto day = number(payload + 4, 2), hour = number(payload + 6, 2);
                const auto minute = number(payload + 8, 2), second = number(payload + 10, 2);
                const auto fraction = number(payload + 12, 4);
                const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
                const unsigned days[] = {31, leap ? 29U : 28U, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
                const unsigned scale = label[10] - '0';
                uint32_t unit = 1;
                for (unsigned place = scale; place < 9; ++place) unit *= 10;
                if (year < 1 || year > 9999 || month < 1 || month > 12 || day < 1 ||
                    day > days[month - 1] || hour > 23 || minute > 59 || second > 59 ||
                    fraction >= 1000000000 || fraction % unit != 0) invalid();
                std::ostringstream value;
                value << '\'' << std::setfill('0') << std::setw(4) << year << '-'
                    << std::setw(2) << month << '-' << std::setw(2) << day << 'T'
                    << std::setw(2) << hour << ':' << std::setw(2) << minute << ':' << std::setw(2) << second;
                if (scale) value << '.' << std::setw(static_cast<int>(scale)) << fraction / unit;
                value << '\'';
                values[i] = value.str();
            }
        }
        offset += size;
    }
    if (offset != data.size()) invalid();
    return values;
}

// Only executable tokens participate: strings, comments and quoted identifiers
// must not manufacture handle assignments or split an RPC at a trailing SELECT.
std::vector<std::string> normalizeReplayRpc(ReplayEvent& event, PreparedReplaySession& state,
                                          size_t& stateBytes, size_t budget) {
    const auto charge = [&](size_t bytes) {
        if (bytes > budget - stateBytes)
            throw std::runtime_error("Replay prepared-statement metadata exceeds memory budget");
        stateBytes += bytes; state.bytes += bytes;
    };
    if (event.eventType == ReplayEventType::RpcResetConnection) {
        stateBytes -= state.bytes; state = PreparedReplaySession{};
        return {};
    }
    const bool batch = event.eventType == ReplayEventType::SqlBatchCompleted;
    const bool executeSql = event.eventType == ReplayEventType::RpcExecuteSql;
    if (batch && event.statementText.find('@') == std::string::npos) return {};
    const auto tokens = replayTokens(event.statementText);
    size_t procedure = tokens.size();
    if (!batch) {
        for (size_t i = 0; i < tokens.size(); ++i) {
            if (tokens[i].literal || (tokens[i].text != "sp_prepare" && tokens[i].text != "sp_prepexec" &&
                tokens[i].text != "sp_execute" && tokens[i].text != "sp_unprepare" &&
                tokens[i].text != "sp_executesql")) continue;
            size_t prefix = i;
            while (prefix >= 2 && tokens[prefix - 1].text == ".") prefix -= 2;
            if (prefix == 0 || tokens[prefix - 1].text == "exec" || tokens[prefix - 1].text == "execute") {
                procedure = i; break;
            }
        }
        if (procedure == tokens.size()) throw std::runtime_error("Cannot locate prepared RPC call");
    }
    for (size_t i = 0; i + 2 < procedure; ++i) {
        const bool declaration = tokens[i].text == "declare" && tokens[i + 2].text == "int";
        const bool assignment = (tokens[i].text == "set" || tokens[i].text == "select") && tokens[i + 2].text == "=";
        if ((!declaration && !assignment) || tokens[i].identifier || tokens[i + 1].identifier ||
            tokens[i + 1].text.rfind("@", 0) != 0) continue;
        const auto& name = tokens[i + 1].text;
        const auto prior = state.variables.find(name);
        if (prior != state.variables.end()) {
            const auto bytes = name.size() + 96;
            stateBytes -= bytes; state.bytes -= bytes; state.variables.erase(prior);
        }
        const auto valueIndex = i + (declaration ? 4 : 3);
        if (valueIndex >= procedure || (declaration && tokens[i + 3].text != "=")) continue;
        if (valueIndex + 1 < procedure) {
            const auto& next = tokens[valueIndex + 1].text;
            if (next != ";" && next != "exec" && next != "execute" && next != "declare" &&
                next != "set" && next != "select") continue;
        }
        const auto& number = tokens[valueIndex].text;
        int handle = 0;
        const auto parsed = std::from_chars(number.data(), number.data() + number.size(), handle);
        if (parsed.ec != std::errc{} || parsed.ptr != number.data() + number.size() || handle <= 0) continue;
        charge(name.size() + 96);
        state.variables[name] = handle;
    }
    if (batch) return {};

    std::vector<std::string> args;
    size_t start = tokens[procedure].end;
    size_t end = event.statementText.size();
    int depth = 0;
    for (size_t i = procedure + 1; i < tokens.size(); ++i) {
        const auto& token = tokens[i];
        if (token.literal) continue;
        if (depth == 0 && (token.text == ";" || token.text == "select" || token.text == "exec" ||
            token.text == "execute" || token.text == "declare")) { end = token.begin; break; }
        if (token.text == "(") ++depth;
        else if (token.text == ")") --depth;
        if (depth == 0 && token.text == ",") {
            args.push_back(trimReplaySql(event.statementText.substr(start, token.begin - start)));
            start = token.end;
        }
    }
    const auto last = trimReplaySql(event.statementText.substr(start, end - start));
    if (!last.empty()) args.push_back(last);
    if (args.empty()) throw std::runtime_error(executeSql ? "Missing sp_executesql SQL" : "Missing prepared RPC handle");
    const auto temporalValues = rawReplayTemporalValues(event.rpcDataStream, tokens[procedure].text, args.size());
    std::string{}.swap(event.rpcDataStream);
    if (!executeSql) {
        const auto handleTokens = replayTokens(replayArgumentValue(args[0]));
        if (handleTokens.empty() || handleTokens.size() > 2 ||
            (handleTokens.size() == 2 && handleTokens[1].text != "output" && handleTokens[1].text != "out"))
            throw std::runtime_error("Unsupported prepared RPC handle expression");
        const auto& handleText = handleTokens[0].text;
        if (handleText.rfind("@", 0) == 0) {
            const auto found = state.variables.find(handleText);
            if (found == state.variables.end()) throw std::runtime_error("Unresolved captured prepared-handle variable " + handleText);
            event.prepareHandle = found->second;
        } else event.prepareHandle = replayHandleNumber(handleText);
    }

    const auto eraseHandle = [&]() {
        const auto found = state.handles.find(event.prepareHandle);
        if (found != state.handles.end()) {
            const auto bytes = found->second.bytes();
            stateBytes -= bytes; state.bytes -= bytes; state.handles.erase(found);
        }
    };
    if (event.eventType == ReplayEventType::RpcUnprepare) {
        if (args.size() != 1) throw std::runtime_error("Unexpected sp_unprepare arguments");
        eraseHandle(); return {};
    }

    size_t valuesStart = 1;
    PreparedReplaySql immediate;
    if (executeSql || event.eventType == ReplayEventType::RpcPrepare || event.eventType == ReplayEventType::RpcPrepExec) {
        if (!executeSql && args.size() < 3) throw std::runtime_error("Missing prepared RPC definitions or SQL");
        if (event.eventType == ReplayEventType::RpcPrepare && args.size() > 4)
            throw std::runtime_error("Unexpected sp_prepare arguments");
        PreparedReplaySql definition;
        const auto definitions = args.size() > 1 ? replayArgumentValue(args[1]) : "NULL";
        const auto sql = replayArgumentValue(args[executeSql ? 0 : 2]);
        const auto sqlTokens = replayTokens(sql);
        const auto isString = [](const std::vector<SqlToken>& value) {
            return (value.size() == 1 && value[0].literal) ||
                (value.size() == 2 && value[0].text == "n" && value[1].literal);
        };
        if (!isString(sqlTokens)) throw std::runtime_error("Prepared RPC SQL must be a captured string literal");
        definition.sql = std::string("EXEC sys.sp_executesql ") + (sqlTokens.size() == 1 ? "N" : "") + sql;
        const auto definitionTokens = replayTokens(definitions);
        if (!(definitionTokens.size() == 1 && definitionTokens[0].text == "null")) {
            if (!isString(definitionTokens)) throw std::runtime_error("Prepared RPC definitions must be NULL or a string literal");
            definition.sql += ", " + (definitionTokens.size() == 1 ? std::string("N") : std::string()) + definitions;
            const auto& literal = definitionTokens.back();
            const auto declaration = definitions.substr(literal.begin + 1, literal.end - literal.begin - 2);
            int nesting = 0;
            bool expectName = true;
            for (const auto& token : replayTokens(declaration)) {
                if (expectName) {
                    if (token.text.rfind("@", 0) != 0) throw std::runtime_error("Invalid prepared parameter declaration");
                    definition.names.push_back(token.text); expectName = false;
                } else if (token.text == "output" || token.text == "out") {
                    throw std::runtime_error("Prepared RPC output parameters are not supported");
                }
                if (token.text == "(") ++nesting;
                else if (token.text == ")") --nesting;
                else if (token.text == "," && nesting == 0) expectName = true;
            }
        }
        for (size_t i = 0; i < definition.names.size(); ++i) definition.sql += ", ?";
        if (executeSql) immediate = std::move(definition);
        else {
            eraseHandle(); charge(definition.bytes());
            state.handles.emplace(event.prepareHandle, std::move(definition));
        }
        valuesStart = executeSql ? std::min(size_t(2), args.size()) : 3;
    }
    const PreparedReplaySql* definition = &immediate;
    if (!executeSql) {
        const auto found = state.handles.find(event.prepareHandle);
        if (found == state.handles.end())
            throw std::runtime_error("Unresolved captured prepared handle " + std::to_string(event.prepareHandle) +
                " in session " + std::to_string(event.sessionId));
        definition = &found->second;
    }
    event.parameterizedSql = definition->sql;
    if (event.eventType == ReplayEventType::RpcPrepare) return {};
    if (args.size() - valuesStart != definition->names.size())
        throw std::runtime_error("Prepared RPC parameter count does not match captured definitions");
    std::vector<std::string> values(definition->names.size());
    for (size_t i = valuesStart; i < args.size(); ++i) {
        const auto valueTokens = replayTokens(args[i]);
        size_t position = i - valuesStart;
        if (valueTokens.size() > 2 && valueTokens[0].text.rfind("@", 0) == 0 && valueTokens[1].text == "=") {
            const auto name = std::find(definition->names.begin(), definition->names.end(), valueTokens[0].text);
            if (name == definition->names.end()) throw std::runtime_error("Unknown named prepared RPC parameter");
            position = static_cast<size_t>(name - definition->names.begin());
        }
        if (!values[position].empty()) throw std::runtime_error("Duplicate prepared RPC parameter");
        values[position] = replayArgumentValue(args[i]);
        const auto parsed = replayTokens(values[position]);
        if (parsed.empty()) throw std::runtime_error("Missing prepared RPC parameter value");
        values[position] = values[position].substr(parsed.front().begin, parsed.back().end - parsed.front().begin);
        const bool string = (parsed.size() == 1 && parsed[0].literal) ||
            (parsed.size() == 2 && parsed[0].text == "n" && parsed[1].literal);
        const bool binary = parsed.size() == 1 && parsed[0].text.rfind("0x", 0) == 0 &&
            parsed[0].text.size() % 2 == 0 && std::all_of(parsed[0].text.begin() + 2, parsed[0].text.end(),
                [](unsigned char c) { return std::isxdigit(c) != 0; });
        if (!string && !binary && !(parsed.size() == 1 && parsed[0].text == "null") &&
            !replayNumberLiteral(values[position]))
            throw std::runtime_error("Prepared RPC values must be captured literals, not variables or expressions");
        if (!temporalValues.empty() && !temporalValues[i].empty()) {
            if (!string && !(parsed.size() == 1 && parsed[0].text == "null"))
                throw std::runtime_error("Raw replay datetime2 parameter does not match captured argument");
            values[position] = temporalValues[i];
        }
    }
    return values;
}
}

// ============================================================================
// XML Entity Decoding
// ============================================================================

std::string XelReplayParser::decodeXmlEntities(const std::string& text) {
    std::string result;
    result.reserve(text.size());
    
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '&') {
            // Find the semicolon
            size_t semi = text.find(';', i);
            if (semi != std::string::npos && semi - i < 10) {
                std::string entity = text.substr(i + 1, semi - i - 1);
                if (entity == "amp") { result += '&'; }
                else if (entity == "lt") { result += '<'; }
                else if (entity == "gt") { result += '>'; }
                else if (entity == "quot") { result += '"'; }
                else if (entity == "apos") { result += '\''; }
                else if (entity.size() > 1 && entity[0] == '#') {
                    // Numeric character reference
                    try {
                        const unsigned long codepoint = (entity[1] == 'x' || entity[1] == 'X')
                            ? std::stoul(entity.substr(2), nullptr, 16)
                            : std::stoul(entity.substr(1));
                        if (codepoint < 0x80) {
                            result += static_cast<char>(codepoint);
                        } else if (codepoint < 0x800) {
                            result += static_cast<char>(0xC0 | (codepoint >> 6));
                            result += static_cast<char>(0x80 | (codepoint & 0x3F));
                        } else if (codepoint < 0x10000 && !(codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
                            result += static_cast<char>(0xE0 | (codepoint >> 12));
                            result += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
                            result += static_cast<char>(0x80 | (codepoint & 0x3F));
                        } else if (codepoint <= 0x10FFFF) {
                            result += static_cast<char>(0xF0 | (codepoint >> 18));
                            result += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
                            result += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
                            result += static_cast<char>(0x80 | (codepoint & 0x3F));
                        } else {
                            result += '&';
                            result += entity;
                            result += ';';
                        }
                    } catch (const std::exception&) {
                        result += '&';
                        result += entity;
                        result += ';';
                    }
                } else {
                    // Unknown entity, keep as-is
                    result += '&';
                    result += entity;
                    result += ';';
                }
                i = semi;
            } else {
                result += '&';
            }
        } else {
            result += text[i];
        }
    }
    return result;
}

// ============================================================================
// Low-level XML Parsing (focused on XEvent format)
// ============================================================================

bool XelReplayParser::skipWhitespace(const std::string& xml, size_t& pos) {
    while (pos < xml.size() && std::isspace(static_cast<unsigned char>(xml[pos]))) {
        ++pos;
    }
    return pos < xml.size();
}

std::string XelReplayParser::parseQuotedValue(const std::string& xml, size_t& pos) {
    if (pos >= xml.size() || (xml[pos] != '"' && xml[pos] != '\'')) return "";
    const char quote = xml[pos];
    ++pos; // skip opening quote
    
    size_t start = pos;
    while (pos < xml.size() && xml[pos] != quote) {
        ++pos;
    }
    std::string value = xml.substr(start, pos - start);
    if (pos < xml.size()) ++pos; // skip closing quote
    return decodeXmlEntities(value);
}

bool XelReplayParser::parseAttributes(const std::string& xml, size_t& pos, 
                                       std::vector<XmlAttribute>& attrs, bool& selfClosing) {
    selfClosing = false;
    
    while (pos < xml.size()) {
        skipWhitespace(xml, pos);
        
        if (pos >= xml.size()) return false;
        
        // Check for self-closing or end of tag
        if (xml[pos] == '/') {
            selfClosing = true;
            ++pos;
            if (pos < xml.size() && xml[pos] == '>') {
                ++pos;
                return true;
            }
            return false;
        }
        if (xml[pos] == '>') {
            ++pos;
            return true;
        }
        
        // Parse attribute name
        size_t nameStart = pos;
        while (pos < xml.size() && xml[pos] != '=' && xml[pos] != '>' && 
               xml[pos] != '/' && !std::isspace(static_cast<unsigned char>(xml[pos]))) {
            ++pos;
        }
        std::string attrName = xml.substr(nameStart, pos - nameStart);
        
        skipWhitespace(xml, pos);
        if (attrName.empty() || pos >= xml.size() || xml[pos] != '=') return false;
        ++pos; // skip '='
        skipWhitespace(xml, pos);
        
        // Parse attribute value
        if (pos >= xml.size() || (xml[pos] != '"' && xml[pos] != '\'')) return false;
        const char quote = xml[pos];
        const size_t quoteEnd = xml.find(quote, pos + 1);
        if (quoteEnd == std::string::npos) return false;
        std::string attrValue = parseQuotedValue(xml, pos);
        
        XmlAttribute attr;
        attr.name = attrName;
        attr.value = attrValue;
        attrs.push_back(std::move(attr));
    }
    return false;
}

std::string XelReplayParser::parseTextContent(const std::string& xml, size_t& pos, 
                                               const std::string& endTag) {
    size_t start = pos;
    std::string closingTag = "</" + endTag + ">";
    size_t endPos = xml.find(closingTag, pos);
    if (endPos == std::string::npos) {
        pos = xml.size();
        return "";
    }
    std::string content = xml.substr(start, endPos - start);
    pos = endPos + closingTag.size();
    return decodeXmlEntities(content);
}

bool XelReplayParser::parseElement(const std::string& xml, size_t& pos,
                                    XmlElement& element, std::string& errorMsg,
                                    size_t depth) {
    constexpr size_t MAX_XML_DEPTH = 64;
    if (depth > MAX_XML_DEPTH) {
        errorMsg = "Replay XML exceeds maximum nesting depth of " + std::to_string(MAX_XML_DEPTH);
        return false;
    }

    skipWhitespace(xml, pos);
    
    if (pos >= xml.size() || xml[pos] != '<') {
        errorMsg = "Expected '<' at position " + std::to_string(pos);
        return false;
    }
    ++pos; // skip '<'
    
    // Skip XML declaration, comments, CDATA, processing instructions
    if (pos < xml.size() && xml[pos] == '?') {
        size_t endPI = xml.find("?>", pos);
        if (endPI == std::string::npos) {
            errorMsg = "Unterminated processing instruction";
            return false;
        }
        pos = endPI + 2;
        return parseElement(xml, pos, element, errorMsg, depth); // Try next element
    }
    
    if (pos < xml.size() && xml[pos] == '!') {
        // Comment or CDATA
        if (xml.substr(pos, 3) == "!--") {
            size_t endComment = xml.find("-->", pos);
            if (endComment == std::string::npos) {
                errorMsg = "Unterminated comment";
                return false;
            }
            pos = endComment + 3;
            return parseElement(xml, pos, element, errorMsg, depth); // Try next element
        }
        if (xml.substr(pos, 8) == "![CDATA[") {
            size_t endCData = xml.find("]]>", pos);
            if (endCData == std::string::npos) {
                errorMsg = "Unterminated CDATA section";
                return false;
            }
            element.textContent = xml.substr(pos + 8, endCData - pos - 8);
            pos = endCData + 3;
            return true;
        }
        // DOCTYPE or other - skip to closing >
        size_t endDecl = xml.find('>', pos);
        if (endDecl != std::string::npos) {
            pos = endDecl + 1;
            return parseElement(xml, pos, element, errorMsg, depth);
        }
        errorMsg = "Unterminated declaration";
        return false;
    }
    
    // Parse tag name
    size_t nameStart = pos;
    while (pos < xml.size() && xml[pos] != '>' && xml[pos] != '/' && 
           !std::isspace(static_cast<unsigned char>(xml[pos]))) {
        ++pos;
    }
    element.tag = xml.substr(nameStart, pos - nameStart);
    
    if (element.tag.empty()) {
        errorMsg = "Empty element tag at position " + std::to_string(nameStart);
        return false;
    }
    
    // Parse attributes
    bool selfClosing = false;
    if (!parseAttributes(xml, pos, element.attributes, selfClosing)) {
        errorMsg = "Failed to parse attributes for <" + element.tag + ">";
        return false;
    }
    
    if (selfClosing) {
        return true;
    }
    
    // Parse content: text or child elements
    while (pos < xml.size()) {
        skipWhitespace(xml, pos);
        if (pos >= xml.size()) break;
        if (xml.compare(pos, 2, "<?") == 0) {
            const auto end = xml.find("?>", pos + 2);
            if (end == std::string::npos) { errorMsg = "Unterminated processing instruction"; return false; }
            pos = end + 2; continue;
        }
        if (xml.compare(pos, 4, "<!--") == 0) {
            const auto end = xml.find("-->", pos + 4);
            if (end == std::string::npos) { errorMsg = "Unterminated comment"; return false; }
            pos = end + 3; continue;
        }
        if (xml.compare(pos, 9, "<![CDATA[") == 0) {
            const auto end = xml.find("]]>", pos + 9);
            if (end == std::string::npos) { errorMsg = "Unterminated CDATA section"; return false; }
            element.textContent += xml.substr(pos + 9, end - pos - 9);
            pos = end + 3; continue;
        }
        
        // Check for closing tag
        if (pos + 1 < xml.size() && xml[pos] == '<' && xml[pos + 1] == '/') {
            // Closing tag
            size_t closeEnd = xml.find('>', pos);
            if (closeEnd == std::string::npos) {
                errorMsg = "Unterminated closing tag for <" + element.tag + ">";
                return false;
            }
            auto closing = xml.substr(pos + 2, closeEnd - pos - 2);
            while (!closing.empty() && std::isspace(static_cast<unsigned char>(closing.back()))) closing.pop_back();
            if (closing != element.tag) {
                errorMsg = "Mismatched closing tag for <" + element.tag + ">";
                return false;
            }
            pos = closeEnd + 1;
            return true;
        }
        
        // Check for child element
        if (xml[pos] == '<') {
            XmlElement child;
            if (!parseElement(xml, pos, child, errorMsg, depth + 1)) {
                return false;
            }
            element.children.push_back(std::move(child));
        } else {
            // Text content - find the next '<'
            size_t textStart = pos;
            while (pos < xml.size() && xml[pos] != '<') {
                ++pos;
            }
            element.textContent += decodeXmlEntities(xml.substr(textStart, pos - textStart));
        }
    }
    
    errorMsg = "Unterminated element <" + element.tag + ">";
    return false;
}

bool XelReplayParser::parseStream(std::istream& input, std::string& errorMsg, size_t memoryBytes) {
    std::vector<std::string> stack;
    std::unordered_map<int64_t, size_t> sessions;
    std::string buffer;
    bool rootSeen = false, closed = false;
    size_t sessionBytes = 0;
    size_t preparedBytes = 0;
    std::unordered_map<int64_t, PreparedReplaySession> preparedSessions;
    std::string previousTimestamp;
    bool chronological = true;
    const auto fail = [&](const std::string& message) { errorMsg = message; return false; };
    const auto append = [&](const std::string& text) {
        if (text.size() > memoryBytes / 4 - buffer.size())
            throw std::runtime_error("Replay XML element exceeds one quarter of replay memory budget");
        buffer += text;
    };
    const auto finishChild = [&]() {
        XmlElement child;
        size_t position = 0;
        if (!parseElement(buffer, position, child, errorMsg, 1)) return false;
        if (child.tag == "event") {
            auto event = processEventElement(child);
            if (event.timestamp < previousTimestamp) chronological = false;
            previousTimestamp = event.timestamp;
            ++data_.totalEvents;
            const bool skipped = event.eventType == ReplayEventType::Skipped;
            if (skipped) ++data_.skippedEvents; else ++data_.replayableEvents;
            data_.allEvents.append(std::move(event));
        }
        buffer.clear();
        return true;
    };
    if (input.peek() == 0xEF) {
        input.get();
        if (input.get() != 0xBB || input.get() != 0xBF) return fail("Invalid replay XML BOM");
    }
    char c;
    while (input.get(c)) {
        if (c != '<') {
            if (stack.size() > 1) append(std::string(1, c));
            else if (!std::isspace(static_cast<unsigned char>(c))) return fail("Unexpected text outside replay event");
            continue;
        }
        std::string token(1, '<');
        char quote = 0;
        bool complete = false;
        while (input.get(c)) {
            if (token.size() >= memoryBytes / 4) return fail("Replay XML token exceeds memory budget");
            token += c;
            if (token.compare(0, 4, "<!--") == 0) {
                complete = token.size() >= 7 && token.compare(token.size() - 3, 3, "-->") == 0;
            } else if (token.compare(0, 9, "<![CDATA[") == 0) {
                complete = token.size() >= 12 && token.compare(token.size() - 3, 3, "]]>") == 0;
            } else if (token.compare(0, 2, "<?") == 0) {
                complete = token.size() >= 4 && token.compare(token.size() - 2, 2, "?>") == 0;
            } else {
                if (quote) { if (c == quote) quote = 0; }
                else if (c == '\'' || c == '"') quote = c;
                else if (c == '>') complete = true;
            }
            if (complete) break;
        }
        if (!complete) return fail("Unterminated replay XML token");
        if (token.compare(0, 4, "<!--") == 0 || token.compare(0, 2, "<?") == 0) {
            if (stack.size() > 1) append(token);
            continue;
        }
        if (token.compare(0, 9, "<![CDATA[") == 0) {
            if (stack.size() <= 1) return fail("CDATA outside replay event");
            append(token); continue;
        }
        if (token.compare(0, 2, "<!") == 0) return fail("Replay XML declarations are not supported");
        const bool closing = token.size() > 2 && token[1] == '/';
        size_t start = closing ? 2 : 1, end = start;
        while (end < token.size() && token[end] != '>' && token[end] != '/' &&
               !std::isspace(static_cast<unsigned char>(token[end]))) ++end;
        const auto name = token.substr(start, end - start);
        if (name.empty()) return fail("Empty replay XML tag");
        const bool selfClosing = token.size() > 2 && token[token.size() - 2] == '/';
        if (!rootSeen) {
            if (closing || name != "replay") return fail("Expected root element <replay>, got <" + name + ">");
            XmlElement root;
            size_t position = 0;
            const auto header = selfClosing ? token : token.substr(0, token.size() - 1) + "/>";
            if (!parseElement(header, position, root, errorMsg, 0)) return false;
            rootSeen = true; closed = selfClosing;
            if (!closed) stack.push_back(name);
            continue;
        }
        if (closed) return fail("Unexpected content after </replay>");
        if (closing) {
            if (stack.empty() || stack.back() != name) return fail("Mismatched replay XML closing tag");
            for (size_t i = end; i + 1 < token.size(); ++i)
                if (!std::isspace(static_cast<unsigned char>(token[i]))) return fail("Invalid replay XML closing tag");
            if (stack.size() > 1) append(token);
            stack.pop_back();
            if (stack.empty()) closed = true;
            else if (stack.size() == 1 && !finishChild()) return false;
        } else {
            append(token);
            if (!selfClosing) {
                stack.push_back(name);
                if (stack.size() > 65) return fail("Replay XML exceeds maximum nesting depth of 64");
            } else if (stack.size() == 1 && !finishChild()) return false;
        }
    }
    if (input.bad()) return fail("Replay XML read failed");
    if (!rootSeen) return fail("Replay file is empty or has no <replay> root");
    if (!closed) return fail("Unterminated replay XML");
    // XEvent buffers can reach the file out of timestamp order, even within a session.
    if (!chronological) data_.allEvents = data_.allEvents.chronologicalSequence();
    for (auto it = data_.allEvents.begin(); it != data_.allEvents.end(); ++it) {
        auto event = *it;
        const bool parameterized = event.eventType == ReplayEventType::RpcExecuteSql ||
            event.eventType == ReplayEventType::RpcPrepExec ||
            event.eventType == ReplayEventType::RpcPrepare || event.eventType == ReplayEventType::RpcExecute ||
            event.eventType == ReplayEventType::RpcUnprepare;
        if (parameterized || event.eventType == ReplayEventType::SqlBatchCompleted ||
            event.eventType == ReplayEventType::RpcResetConnection) {
            const auto values = normalizeReplayRpc(event, preparedSessions[event.sessionId], preparedBytes, memoryBytes / 8);
            for (const auto& value : values) {
                const auto type = inferParamType(value);
                // Preserve numeric literals for conversion by the captured SQL declaration.
                const auto bindingType = type == ReplayParamType::Binary || type == ReplayParamType::Null
                    ? type : ReplayParamType::WVarChar;
                auto parameterValue = stripQuotes(value, type == ReplayParamType::WVarChar);
                if (type == ReplayParamType::Binary) parameterValue.erase(0, 2);
                event.parameters.emplace_back(bindingType, parameterValue, type == ReplayParamType::Null);
            }
            if (parameterized) data_.allEvents.replace(it.id(), event);
        }
        if (event.eventType == ReplayEventType::Skipped) continue;
        const auto sessionId = event.sessionId;
        if (sessions.find(sessionId) == sessions.end()) {
            sessionBytes += sizeof(ReplaySession) + 128 + 2 * event.databaseName.size();
            if (sessionBytes > memoryBytes / 8)
                throw std::runtime_error("Replay session metadata exceeds memory budget");
            ReplaySession session;
            session.sessionId = sessionId; session.databaseName = event.databaseName;
            session.events = data_.allEvents.session();
            sessions.emplace(sessionId, data_.sessions.size());
            data_.sessions.push_back(std::move(session));
        }
        auto& session = data_.sessions[sessions.at(sessionId)];
        if (event.eventType == ReplayEventType::RpcResetConnection) session.usesPooling = true;
        session.events.appendId(it.id());
    }
    return true;
}

// ============================================================================
// Event Processing
// ============================================================================

ReplayEvent XelReplayParser::processEventElement(const XmlElement& element) {
    ReplayEvent event;
    
    // Get event name and timestamp from attributes
    std::string eventName;
    for (const auto& attr : element.attributes) {
        if (attr.name == "name") eventName = attr.value;
        else if (attr.name == "timestamp") event.timestamp = attr.value;
    }
    
    // Extract <data> and <action> values
    std::string dataObjectName;
    std::string dataStatement;
    std::string dataBatchText;
    
    for (const auto& child : element.children) {
        std::string nameAttr;
        for (const auto& attr : child.attributes) {
            if (attr.name == "name") nameAttr = attr.value;
        }
        
        // Get the <value> child text
        // XEvent event_data uses CDATA sections: <value><![CDATA[text]]></value>
        // Our parser stores CDATA content as a child pseudo-element with empty tag,
        // so we check children if the value element's textContent is empty.
        std::string valueText;
        for (const auto& grandchild : child.children) {
            if (grandchild.tag == "value") {
                valueText = grandchild.textContent;
                if (valueText.empty() && !grandchild.children.empty()) {
                    // CDATA child: the text is in the first child's textContent
                    valueText = grandchild.children[0].textContent;
                }
                break;
            }
        }
        
        if (child.tag == "data") {
            if (nameAttr == "object_name") dataObjectName = valueText;
            else if (nameAttr == "statement") dataStatement = valueText;
            else if (nameAttr == "data_stream") event.rpcDataStream = valueText;
            else if (nameAttr == "batch_text") dataBatchText = valueText;
            else if (nameAttr == "result") {
                // Result field: 0=OK, 1=Error, 2=Abort
                try { event.originalResult = std::stoi(valueText); } catch (...) { event.originalResult = 0; }
            }
            else if (nameAttr == "duration") {
                // sql_batch_completed/rpc_completed duration is reported in microseconds.
                try { event.originalDurationMs = std::stod(valueText) / 1000.0; } catch (...) { event.originalDurationMs = -1.0; }
            }
            else if (nameAttr == "cpu_time") {
                // sql_batch_completed/rpc_completed CPU time is reported in milliseconds.
                try { event.originalCpuMs = std::stod(valueText); } catch (...) { event.originalCpuMs = -1.0; }
            }
            else if (nameAttr == "logical_reads") {
                try { event.originalLogicalReads = std::stoll(valueText); } catch (...) { event.originalLogicalReads = -1; }
            }
            else if (nameAttr == "physical_reads") {
                try { event.originalPhysicalReads = std::stoll(valueText); } catch (...) { event.originalPhysicalReads = -1; }
            }
            else if (nameAttr == "writes") {
                try { event.originalWrites = std::stoll(valueText); } catch (...) { event.originalWrites = -1; }
            }
            else if (nameAttr == "row_count") {
                try { event.originalRowCount = std::stoll(valueText); } catch (...) { event.originalRowCount = -1; }
            }
        } else if (child.tag == "action") {
            if (nameAttr == "session_id") {
                try { event.sessionId = std::stoll(valueText); } catch (...) { event.sessionId = 0; }
            }
            else if (nameAttr == "database_name") event.databaseName = valueText;
        }
    }
    
    // Classify the event
    if (eventName == "sql_batch_completed") {
        event.eventType = ReplayEventType::SqlBatchCompleted;
        event.statementText = dataBatchText;
        event.objectName = eventName;
    }
    else if (eventName == "rpc_completed") {
        event.objectName = dataObjectName;
        event.statementText = dataStatement;
        event.eventType = classifyRpcEvent(dataObjectName);
        
        // Process based on RPC type
        switch (event.eventType) {
            case ReplayEventType::RpcExecuteSql:
            case ReplayEventType::RpcPrepExec:
            case ReplayEventType::RpcPrepare:
            case ReplayEventType::RpcExecute:
            case ReplayEventType::RpcUnprepare:
                // Resolved in capture order with per-session prepared state.
                break;
                
            case ReplayEventType::RpcUserProc:
                parseProcParams(event);
                break;
                
            default:
                break;
        }
    }
    else {
        event.eventType = ReplayEventType::Skipped;
    }
    if (event.eventType != ReplayEventType::RpcExecuteSql && event.eventType != ReplayEventType::RpcPrepExec &&
        event.eventType != ReplayEventType::RpcPrepare && event.eventType != ReplayEventType::RpcExecute &&
        event.eventType != ReplayEventType::RpcUnprepare)
        std::string{}.swap(event.rpcDataStream);
    
    return event;
}

ReplayEventType XelReplayParser::classifyRpcEvent(const std::string& objectName) {
    // Case-insensitive comparison
    std::string lower = objectName;
    std::transform(lower.begin(), lower.end(), lower.begin(), 
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    
    if (lower == "sp_executesql") return ReplayEventType::RpcExecuteSql;
    if (lower == "sp_prepexec")  return ReplayEventType::RpcPrepExec;
    if (lower == "sp_prepare")   return ReplayEventType::RpcPrepare;
    if (lower == "sp_execute")   return ReplayEventType::RpcExecute;
    if (lower == "sp_unprepare") return ReplayEventType::RpcUnprepare;
    if (lower == "sp_reset_connection") return ReplayEventType::RpcResetConnection;
    
    // sp_cursor* family - skip these
    if (lower.find("sp_cursor") == 0) return ReplayEventType::Skipped;
    
    // Everything else is a user stored procedure
    return ReplayEventType::RpcUserProc;
}

// ============================================================================
// Parameter Parsing
// ============================================================================

ReplayParamType XelReplayParser::inferParamType(const std::string& value) {
    if (value.empty()) return ReplayParamType::Null;
    
    // NULL literal
    std::string upper = value;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (upper == "NULL") return ReplayParamType::Null;
    
    // N'...' - Unicode string
    if (value.size() >= 3 && (value[0] == 'N' || value[0] == 'n') && value[1] == '\'') {
        return ReplayParamType::WVarChar;
    }
    
    // '...' - ANSI string, but check for datetime pattern first
    if (value.size() >= 2 && value[0] == '\'') {
        // Check for datetime pattern: 'YYYY-MM-DD' (minimum 12 chars: 'YYYY-MM-DD')
        if (value.size() >= 12 && std::isdigit(static_cast<unsigned char>(value[1]))
            && std::isdigit(static_cast<unsigned char>(value[2]))
            && std::isdigit(static_cast<unsigned char>(value[3]))
            && std::isdigit(static_cast<unsigned char>(value[4]))
            && value[5] == '-'
            && std::isdigit(static_cast<unsigned char>(value[6]))
            && std::isdigit(static_cast<unsigned char>(value[7]))
            && value[8] == '-'
            && std::isdigit(static_cast<unsigned char>(value[9]))
            && std::isdigit(static_cast<unsigned char>(value[10]))) {
            return ReplayParamType::Datetime;
        }
        return ReplayParamType::VarChar;
    }
    
    // 0x... - Binary
    if (value.size() >= 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) {
        return ReplayParamType::Binary;
    }
    
    // Check for decimal (contains a dot)
    if (value.find('.') != std::string::npos) {
        // Verify it looks like a number
        bool isNumeric = true;
        for (size_t i = (value[0] == '-' || value[0] == '+') ? 1 : 0; i < value.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(value[i])) && value[i] != '.') {
                isNumeric = false;
                break;
            }
        }
        if (isNumeric) return ReplayParamType::Double;
    }
    
    // Check for integer
    bool isInteger = true;
    for (size_t i = (value[0] == '-' || value[0] == '+') ? 1 : 0; i < value.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(value[i]))) {
            isInteger = false;
            break;
        }
    }
    if (isInteger && !value.empty()) return ReplayParamType::BigInt;
    
    // Default to WVARCHAR for unrecognized formats
    return ReplayParamType::WVarChar;
}

std::string XelReplayParser::stripQuotes(const std::string& value, bool isNvarchar) {
    if (isNvarchar) {
        // N'value' -> value
        if (value.size() >= 3 && (value[0] == 'N' || value[0] == 'n') && value[1] == '\'') {
            std::string inner = value.substr(2, value.size() - 3);
            // Unescape doubled single quotes
            std::string result;
            result.reserve(inner.size());
            for (size_t i = 0; i < inner.size(); ++i) {
                if (i + 1 < inner.size() && inner[i] == '\'' && inner[i + 1] == '\'') {
                    result += '\'';
                    ++i;
                } else {
                    result += inner[i];
                }
            }
            return result;
        }
    } else {
        // 'value' -> value
        if (value.size() >= 2 && value[0] == '\'') {
            std::string inner = value.substr(1, value.size() - 2);
            // Unescape doubled single quotes
            std::string result;
            result.reserve(inner.size());
            for (size_t i = 0; i < inner.size(); ++i) {
                if (i + 1 < inner.size() && inner[i] == '\'' && inner[i + 1] == '\'') {
                    result += '\'';
                    ++i;
                } else {
                    result += inner[i];
                }
            }
            return result;
        }
    }
    return value;
}

std::vector<std::string> XelReplayParser::splitParamValues(const std::string& paramList) {
    return splitTopLevelArgs(paramList, 0);
}

std::vector<std::string> XelReplayParser::splitTopLevelArgs(const std::string& text, size_t startPos) {
    // Split comma-separated arguments starting at startPos, respecting quoted strings.
    // Handles N'...' and '...' with escaped quotes ('').
    std::vector<std::string> args;
    std::string current;
    bool inQuote = false;
    
    for (size_t i = startPos; i < text.size(); ++i) {
        char c = text[i];
        
        if (c == '\'' && !inQuote) {
            inQuote = true;
            current += c;
        } else if (c == '\'' && inQuote) {
            // Check for escaped quote ('')
            if (i + 1 < text.size() && text[i + 1] == '\'') {
                current += c;
                current += text[++i];
            } else {
                inQuote = false;
                current += c;
            }
        } else if (c == ',' && !inQuote) {
            // Trim and add
            size_t s = current.find_first_not_of(" \t\r\n");
            size_t e = current.find_last_not_of(" \t\r\n");
            if (s != std::string::npos) {
                args.push_back(current.substr(s, e - s + 1));
            }
            current.clear();
        } else {
            current += c;
        }
    }
    
    // Add last argument
    size_t s = current.find_first_not_of(" \t\r\n");
    size_t e = current.find_last_not_of(" \t\r\n");
    if (s != std::string::npos) {
        args.push_back(current.substr(s, e - s + 1));
    }
    
    return args;
}

void XelReplayParser::parseProcParams(ReplayEvent& event) {
    // User stored proc statement text from XEvent trace looks like:
    //   exec dbo.sqlsim_test_proc 1,N'hello'
    //   exec dbo.MyProc @id=42,@name=N'test'
    //
    // The object_name field has the unqualified proc name (e.g., "sqlsim_test_proc")
    // The statement text has the full exec with schema prefix.
    //
    // We need to:
    // 1. Extract the schema-qualified proc name from the statement text
    // 2. Extract parameter values
    // 3. Build {CALL proc(?,?,...)} for SQLPrepare
    
    if (event.objectName.empty()) return;
    
    event.procName = event.objectName;
    
    if (event.statementText.empty()) {
        // No statement text — can't extract params, build a bare CALL
        event.parameterizedSql = "{CALL " + event.objectName + "}";
        return;
    }
    
    const std::string& text = event.statementText;
    
    // Find the proc name in the statement text to locate where params start
    // Statement looks like: "exec dbo.sqlsim_test_proc 1,N'hello'"
    // or: "exec [dbo].[MyProc] 1,N'hello'"
    // Find "exec " prefix (case-insensitive)
    std::string lower = text;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    
    size_t execPos = lower.find("exec ");
    size_t afterExec = (execPos != std::string::npos) ? execPos + 5 : 0;
    
    // Skip any leading whitespace after exec
    while (afterExec < text.size() && (text[afterExec] == ' ' || text[afterExec] == '\t')) {
        ++afterExec;
    }
    
    // The proc name runs until the first space or end of string
    // Handle qualified names like dbo.proc or [dbo].[proc]
    size_t procEnd = afterExec;
    bool inBracket = false;
    while (procEnd < text.size()) {
        if (text[procEnd] == '[') inBracket = true;
        else if (text[procEnd] == ']') inBracket = false;
        else if (!inBracket && (text[procEnd] == ' ' || text[procEnd] == '\t')) break;
        ++procEnd;
    }
    
    std::string qualifiedProcName = text.substr(afterExec, procEnd - afterExec);
    if (!qualifiedProcName.empty()) {
        event.procName = qualifiedProcName;
    }
    
    // Everything after the proc name (and whitespace) is the parameter list
    size_t paramsStart = procEnd;
    while (paramsStart < text.size() && (text[paramsStart] == ' ' || text[paramsStart] == '\t')) {
        ++paramsStart;
    }
    
    if (paramsStart >= text.size()) {
        // No parameters
        event.parameterizedSql = "{CALL " + event.procName + "}";
        return;
    }
    
    // Split parameters at top-level commas
    std::vector<std::string> paramValues = splitTopLevelArgs(text, paramsStart);
    
    for (auto& val : paramValues) {
        // Trim whitespace
        size_t start = val.find_first_not_of(" \t\r\n");
        size_t end = val.find_last_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        val = val.substr(start, end - start + 1);
        
        // Handle named params: @name=value → just use the value
        size_t eqPos = std::string::npos;
        bool inQuote = false;
        for (size_t i = 0; i < val.size(); ++i) {
            if (val[i] == '\'') inQuote = !inQuote;
            if (!inQuote && val[i] == '=') { eqPos = i; break; }
        }
        if (eqPos != std::string::npos && eqPos > 0 && val[0] == '@') {
            val = val.substr(eqPos + 1);
            // Trim again
            start = val.find_first_not_of(" \t");
            if (start != std::string::npos) val = val.substr(start);
        }
        
        ReplayParamType ptype = inferParamType(val);
        bool isNull = (ptype == ReplayParamType::Null);
        std::string pval = stripQuotes(val, ptype == ReplayParamType::WVarChar);
        event.parameters.emplace_back(ptype, pval, isNull);
    }
    
    // Build {CALL proc(?,?,...)}
    std::string callSql = "{CALL " + event.procName + "(";
    for (size_t i = 0; i < event.parameters.size(); ++i) {
        if (i > 0) callSql += ",";
        callSql += "?";
    }
    callSql += ")}";
    event.parameterizedSql = callSql;
}

// ============================================================================
// Session Grouping
// ============================================================================

// ============================================================================
// File Parsing Entry Point
// ============================================================================

bool XelReplayParser::parseFile(const std::string& filePath, std::string& errorMsg, size_t memoryBytes) {
    data_ = ReplayData{};
    errno = 0;
    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open()) {
        const int openError = errno;
        errorMsg = "Cannot open replay file: " + filePath + " (" + describeFileOpenFailure(filePath, openError) + ")";
        return false;
    }
    
    try {
        data_.allEvents = ReplayEvents::create(memoryBytes);
        if (parseStream(file, errorMsg, memoryBytes)) { data_.allEvents.seal(); return true; }
    } catch (const std::exception& error) {
        errorMsg = error.what();
    }
    data_ = ReplayData{};
    return false;
}

// ============================================================================
// Stress Mode Sequence Builder
// ============================================================================

void XelReplayParser::buildStressSequence() {
    // Build a flat sequence from all sessions for stress mode:
    // - Drop sp_prepare and sp_unprepare events
    // - Drop sp_reset_connection events  
    // - Keep all other events
    // - Sort by timestamp
    
    data_.allEvents = data_.allEvents.stressSequence();
}

// ============================================================================
// Standalone Utility
// ============================================================================

ReplayParamType inferOdbcParamType(const std::string& value) {
    if (value.empty()) return ReplayParamType::Null;
    
    std::string upper = value;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (upper == "NULL") return ReplayParamType::Null;
    
    if (value.size() >= 3 && (value[0] == 'N' || value[0] == 'n') && value[1] == '\'')
        return ReplayParamType::WVarChar;
    if (value.size() >= 2 && value[0] == '\'') {
        // Check for datetime pattern: 'YYYY-MM-DD'
        if (value.size() >= 12 && std::isdigit(static_cast<unsigned char>(value[1]))
            && std::isdigit(static_cast<unsigned char>(value[2]))
            && std::isdigit(static_cast<unsigned char>(value[3]))
            && std::isdigit(static_cast<unsigned char>(value[4]))
            && value[5] == '-'
            && std::isdigit(static_cast<unsigned char>(value[6]))
            && std::isdigit(static_cast<unsigned char>(value[7]))
            && value[8] == '-'
            && std::isdigit(static_cast<unsigned char>(value[9]))
            && std::isdigit(static_cast<unsigned char>(value[10]))) {
            return ReplayParamType::Datetime;
        }
        return ReplayParamType::VarChar;
    }
    if (value.size() >= 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X'))
        return ReplayParamType::Binary;
    
    if (value.find('.') != std::string::npos) {
        bool numeric = true;
        for (size_t i = (value[0] == '-' || value[0] == '+') ? 1 : 0; i < value.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(value[i])) && value[i] != '.') {
                numeric = false;
                break;
            }
        }
        if (numeric) return ReplayParamType::Double;
    }
    
    bool isInt = !value.empty();
    for (size_t i = (value[0] == '-' || value[0] == '+') ? 1 : 0; i < value.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(value[i]))) {
            isInt = false;
            break;
        }
    }
    if (isInt) return ReplayParamType::BigInt;
    
    return ReplayParamType::WVarChar;
}
