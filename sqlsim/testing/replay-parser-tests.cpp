#include "xel_replay.h"
#include "connection_barrier.h"
#include <atomic>
#include <future>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>
#include <exception>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace {
void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}
void checkConnectionBarrier() {
    for (int iteration = 0; iteration < 500; ++iteration) {
        sqlsim::ConnectionBarrier barrier;
        std::atomic<int> completions{0};
        auto completion = [&]() { ++completions; };
        auto worker = std::async(std::launch::async, [&]() {
            barrier.arrive(2, completion);
            return barrier.wait(2);
        });
        barrier.arrive(2, completion);
        const bool finished = worker.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
        if (!finished) barrier.cancel();
        const bool released = worker.get();
        require(finished && released && completions == 1, "Connection completion lost a wakeup");
    }
    {
        sqlsim::ConnectionBarrier barrier;
        int completions = 0;
        auto completion = [&]() { ++completions; };
        barrier.arrive(3, completion);
        barrier.arrive(3, completion);
        auto worker = std::async(std::launch::async, [&]() { return barrier.wait(3); });
        // A failed final connection arrives but never waits or executes a query.
        barrier.arrive(3, completion);
        const bool finished = worker.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
        if (!finished) barrier.cancel();
        const bool released = worker.get();
        require(finished && released && completions == 1, "Failed final connection did not release peers");
    }
    {
        sqlsim::ConnectionBarrier barrier;
        auto worker = std::async(std::launch::async, [&]() { return barrier.wait(2); });
        barrier.cancel();
        const bool finished = worker.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
        require(finished && !worker.get() && !barrier.wait(2), "Cancellation did not release connection waiters");
    }
    std::cout << "Connection barrier race/failure/cancellation checks passed\n";
}
struct Fixture {
    std::filesystem::path path;
    Fixture() {
        const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() / ("sqlsim-parser-test-" + std::to_string(unique) + ".xml");
    }
    ~Fixture() { std::error_code error; std::filesystem::remove(path, error); }
    void write(const std::string& text) {
        std::ofstream output(path, std::ios::binary);
        output << text; require(static_cast<bool>(output), "Cannot write test fixture");
    }
    void generate(size_t count, size_t padding) {
        std::ofstream output(path, std::ios::binary);
        output << "<?xml version='1.0'?><replay><!-- <event> is not an event -->";
        const std::string body(padding, 'x');
        for (size_t i = 0; i < count; ++i) {
            output << "<event name='sql_batch_completed' timestamp='" << 1000000000ULL + i
                << "'><data name='batch_text'><value>SELECT " << i << "; -- " << body
                << "</value></data><action name='session_id'><value>" << i % 8
                << "</value></action><action name='database_name'><value>master</value></action></event>";
        }
        output << "</replay>";
        require(static_cast<bool>(output), "Cannot write generated fixture");
    }
};
void checkRawTemporalReplay() {
    const auto little = [](uint32_t value, size_t bytes) {
        std::string result;
        for (size_t i = 0; i < bytes; ++i) result += static_cast<char>((value >> (8 * i)) & 255);
        return result;
    };
    const auto wide = [](const std::string& value) {
        std::string result;
        for (char c : value) { result += c; result += '\0'; }
        return result;
    };
    const auto record = [&](uint32_t type, const std::string& label, const std::string& payload) {
        return little(static_cast<uint32_t>(10 + 2 * label.size() + payload.size()), 4) +
            little((type & 255) == 0x2a ? 0x87 : 3, 2) +
            little(static_cast<uint32_t>(2 * label.size()), 2) + little(type, 2) + wide(label) + payload;
    };
    const auto timestamp = [&](unsigned month, uint32_t fraction) {
        return little(2026, 2) + little(month, 2) + little(3, 2) +
            little(4, 2) + little(5, 2) + little(6, 2) + little(fraction, 4);
    };
    const auto stream = [&](const std::string& procedure, const std::string& label,
                            const std::string& payload, bool nullValue = false, bool named = false) {
        std::string bytes = little(0, 4) + little(named ? 5 : 4, 4) +
            little(static_cast<uint32_t>(2 * procedure.size()), 2) + wide(procedure);
        bytes += record(0x20e7, "nvarchar(max)", little(0, 4));
        bytes += record(0x20e7, "nvarchar(max)", little(0, 4));
        if (named) bytes += record(0x38, "int", little(42, 4));
        bytes += record(nullValue ? 0x402a : 0x2a, label, payload);
        bytes += record(0x438, "int", little(0, 4));
        std::string hex = "0x";
        constexpr char digits[] = "0123456789abcdef";
        for (unsigned char c : bytes) { hex += digits[c >> 4]; hex += digits[c & 15]; }
        return hex;
    };
    const auto event = [](const std::string& raw, const std::string& value = "'2026-02-03 04:05:06.1991286848'") {
        return "<event name='rpc_completed'><data name='object_name'><value>sp_executesql</value></data>"
            "<data name='statement'><value><![CDATA[exec sp_executesql N'SELECT @v,@v',N'@v datetime2(7)',@v=" +
            value + "]]></value></data><data name='data_stream'><value>" + raw +
            "</value></data><action name='session_id'><value>1</value></action></event>";
    };
    Fixture fixture;
    for (bool spill : {false, true}) {
        const auto whole = stream("sys.sp_executesql", "datetime2(0)", timestamp(2, 0));
        const auto fractional = stream("sp_executesql", "datetime2(7)", timestamp(2, 123456700));
        const auto millis = stream("sp_executesql", "datetime2(3)", timestamp(2, 123000000));
        const auto nullValue = stream("sp_executesql", "datetime2(7)", "", true);
        std::string xml = "<replay>" + event(whole) + event(fractional, "'2026-02-03 04:05:06.0000000'") +
            event(millis) + event(nullValue, "NULL");
        if (spill) {
            for (int i = 0; i < 30; ++i)
                xml += "<event name='sql_batch_completed'><data name='batch_text'><value>SELECT 1 /*" +
                    std::string(4000, 'x') + "*/</value></data></event>";
        }
        fixture.write(xml + "</replay>");
        XelReplayParser parser;
        std::string error;
        require(parser.parseFile(fixture.path.string(), error, spill ? 65536 : 1024 * 1024), error);
        require(parser.getReplayData().allEvents.diskBacked() == spill, "Raw temporal storage path not exercised");
        auto it = parser.getReplayData().sessions[0].events.begin();
        for (const auto& expected : {"2026-02-03T04:05:06", "2026-02-03T04:05:06.1234567",
                                     "2026-02-03T04:05:06.123", "NULL"}) {
            const auto& captured = *it;
            require(captured.parameters.size() == 1 && captured.parameters[0].value == expected &&
                captured.parameters[0].isNull == (std::string(expected) == "NULL") && captured.rpcDataStream.empty(),
                "Raw datetime2 value, scale, NULL or stream cleanup changed");
            ++it;
        }
        parser.buildStressSequence();
        require((*parser.getReplayData().allEvents.begin()).parameters[0].value == "2026-02-03T04:05:06",
                "Stress preparation lost recovered datetime2");
    }
    const auto valid = stream("sp_executesql", "datetime2(7)", timestamp(2, 123456700));
    auto invalidHex = valid; invalidHex.back() = 'z';
    auto badCount = valid; badCount.replace(10, 8, "05000000");
    for (const auto& raw : {invalidHex, badCount, valid.substr(0, valid.size() - 2), valid + "00",
            stream("sp_execute", "datetime2(7)", timestamp(2, 0)),
            stream("sp_executesql", "datetime2(7)", timestamp(13, 0)),
            stream("sp_executesql", "datetime2(3)", timestamp(2, 123456700)),
            stream("sp_executesql", "datetime2(8)", timestamp(2, 0)),
            stream("sp_executesql", "datetime2(7)", timestamp(2, 0), true)}) {
        fixture.write("<replay>" + event(raw) + "</replay>");
        XelReplayParser parser;
        std::string error;
        require(!parser.parseFile(fixture.path.string(), error) && error.find("data_stream") != std::string::npos &&
            parser.getReplayData().totalEvents == 0, "Invalid raw temporal data was accepted or silently ignored");
    }
    fixture.write("<replay>" + event("", "'2026-02-03 04:05:06.1234567'") + "</replay>");
    XelReplayParser textOnly;
    std::string error;
    require(textOnly.parseFile(fixture.path.string(), error), error);
    require((*textOnly.getReplayData().sessions[0].events.begin()).parameters[0].value == "2026-02-03 04:05:06.1234567",
            "Text-only replay compatibility changed");
    auto namedEvent = event(stream("sp_executesql", "datetime2(7)", timestamp(2, 123456700), false, true));
    const auto declaration = namedEvent.find("@v datetime2(7)',@v=");
    namedEvent.replace(declaration, std::string("@v datetime2(7)',@v=").size(),
        "@v datetime2(7), @id int',@id=42,@v=");
    fixture.write("<replay>" + namedEvent + "</replay>");
    XelReplayParser named;
    require(named.parseFile(fixture.path.string(), error), error);
    const auto parameters = (*named.getReplayData().sessions[0].events.begin()).parameters;
    require(parameters.size() == 2 && parameters[0].value == "2026-02-03T04:05:06.1234567" &&
        parameters[1].value == "42", "Raw temporal recovery changed reordered named-argument mapping");
    std::cout << "Raw datetime2 recovery, exact fractions, NULL, validation and spill checks passed\n";
}
void checkSessions(const ReplayData& data, size_t count) {
    require(data.totalEvents == count && data.replayableEvents == count && data.skippedEvents == 0,
            "Incorrect capture counts");
    require(data.sessions.size() == 8, "Incorrect session count");
    for (size_t session = 0; session < 8; ++session) {
        size_t ordinal = session;
        for (const auto& event : data.sessions[session].events) {
            require(event.sessionId == static_cast<int64_t>(session), "Wrong session assignment");
            require(event.statementText.compare(0, ("SELECT " + std::to_string(ordinal) + ";").size(),
                "SELECT " + std::to_string(ordinal) + ";") == 0, "Changed session event order");
            ordinal += 8;
        }
        require(ordinal >= count && ordinal < count + 8, "Missing session events");
    }
}
void checkStress(XelReplayParser& parser, size_t count) {
    parser.buildStressSequence();
    require(parser.getReplayData().allEvents.size() == count, "Missing stress events");
    std::string previous;
    size_t visited = 0;
    for (const auto& event : parser.getReplayData().allEvents) {
        require(previous <= event.timestamp, "Stress sequence is not timestamp ordered");
        previous = event.timestamp; ++visited;
    }
    require(visited == count, "Incorrect stress traversal count");
}
void checkBufferedAppends() {
    auto events = ReplayEvents::create(128 * 1024);
    constexpr size_t count = 4096;
#ifdef _WIN32
    IO_COUNTERS before{}, after{};
    require(GetProcessIoCounters(GetCurrentProcess(), &before) != 0, "Cannot read spool I/O counters");
#endif
    for (size_t i = 0; i < count; ++i) {
        ReplayEvent event;
        event.eventType = ReplayEventType::SqlBatchCompleted;
        event.statementText = "SELECT " + std::to_string(i);
        events.append(std::move(event));
    }
    events.seal();
#ifdef _WIN32
    require(GetProcessIoCounters(GetCurrentProcess(), &after) != 0, "Cannot read spool I/O counters");
    // Index updates still seek; record appends must not also flush once per event.
    require(after.WriteOperationCount - before.WriteOperationCount < count * 3 / 2,
            "Sequential replay appends flush too many individual writes");
#endif
    require(events.diskBacked(), "Buffered-append fixture did not spill");
    require((*events.begin()).statementText == "SELECT 0", "Random spool read changed data");
    ReplayEvent promoted;
    promoted.eventType = ReplayEventType::RpcExecute;
    promoted.statementText = "SELECT promoted";
    promoted.parameterizedSql = promoted.statementText;
    events.append(std::move(promoted));
    events.seal();
    auto stress = events.stressSequence();
    require(stress.size() == count + 1, "Append after a read lost an event");
    ReplayEvent finalEvent;
    finalEvent.eventType = ReplayEventType::SqlBatchCompleted;
    finalEvent.statementText = "SELECT after promotion";
    events.append(std::move(finalEvent));
    events.seal();
    size_t visited = 0;
    for (const auto& event : events) {
        const auto expected = visited < count ? "SELECT " + std::to_string(visited)
            : visited == count ? "SELECT promoted" : "SELECT after promotion";
        require(event.statementText == expected, "Append after repositioning overwrote spool data");
        if (visited == count)
            require(event.eventType == ReplayEventType::RpcExecuteSql, "Spool promotion was lost");
        ++visited;
    }
    require(visited == count + 2, "Append after promotion lost an event");
}
void runLarge(size_t count, size_t padding) {
    Fixture fixture; fixture.generate(count, padding);
    const auto fileBytes = std::filesystem::file_size(fixture.path);
    require(fileBytes > 100 * 1024 * 1024 && count > 100000, "Fixture does not exceed both old limits");
    XelReplayParser parser;
    std::string error;
    const auto started = std::chrono::steady_clock::now();
    require(parser.parseFile(fixture.path.string(), error, 16 * 1024 * 1024), error);
    const auto parsed = std::chrono::steady_clock::now();
    require(parser.getReplayData().allEvents.diskBacked(), "Large capture did not spill");
    checkSessions(parser.getReplayData(), count);
    require(parser.getReplayData().allEvents.retainedBytes() <= 8 * 1024 * 1024, "Cache exceeds budget");
    checkStress(parser, count);
    const auto finished = std::chrono::steady_clock::now();
    std::cout << "Large capture: bytes=" << fileBytes << ", events=" << count
        << ", parseSeconds=" << std::chrono::duration<double>(parsed - started).count()
        << ", traversalAndSortSeconds=" << std::chrono::duration<double>(finished - parsed).count()
        << ", retainedBytes=" << parser.getReplayData().allEvents.retainedBytes();
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    require(GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)) != 0, "Cannot measure peak memory");
    std::cout << ", processPeakWorkingSet=" << memory.PeakWorkingSetSize;
#endif
    std::cout << '\n';
}
}

int main(int argc, char* argv[]) {
    try {
        if (argc >= 3 && argc <= 4 && std::string(argv[1]) == "--file") {
            XelReplayParser parser;
            std::string error;
            const auto budget = argc == 4 ? std::stoull(argv[3]) * 1024 * 1024 : 256 * 1024 * 1024;
            require(parser.parseFile(argv[2], error, budget), error);
            const auto& data = parser.getReplayData();
            std::cout << "Parsed events=" << data.totalEvents << ", replayable=" << data.replayableEvents
                << ", skipped=" << data.skippedEvents << ", sessions=" << data.sessions.size()
                << ", diskBacked=" << data.allEvents.diskBacked() << '\n';
            parser.buildStressSequence();
            std::cout << "Stress events=" << data.allEvents.size() << '\n';
            return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--connection-barrier") {
            checkConnectionBarrier(); return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--spool-failure") {
            Fixture fixture; fixture.generate(1000, 500);
            XelReplayParser parser;
            std::string error;
#ifdef _WIN32
            wchar_t original[32768];
            const auto length = GetEnvironmentVariableW(L"TMP", original, 32768);
            require(length < 32768, "Cannot read temporary environment");
            const auto unavailable = fixture.path.wstring() + L".missing";
            require(SetEnvironmentVariableW(L"TMP", unavailable.c_str()) != 0, "Cannot set temporary environment");
            const bool parsed = parser.parseFile(fixture.path.string(), error, 65536);
            require(SetEnvironmentVariableW(L"TMP", length ? original : nullptr) != 0, "Cannot restore temporary environment");
#else
            rlimit original{};
            require(getrlimit(RLIMIT_NOFILE, &original) == 0, "Cannot read descriptor limit");
            auto limited = original; limited.rlim_cur = 4;
            require(setrlimit(RLIMIT_NOFILE, &limited) == 0, "Cannot limit test descriptors");
            const bool parsed = parser.parseFile(fixture.path.string(), error, 65536);
            require(setrlimit(RLIMIT_NOFILE, &original) == 0, "Cannot restore descriptor limit");
#endif
            require(!parsed && error.find("private replay spool") != std::string::npos,
                    "Spool creation failure was not reported: " + error);
            require(parser.getReplayData().totalEvents == 0, "Spool failure retained partial input");
            std::cout << "Replay spool failure check passed\n"; return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--large") {
            runLarge(321327, 1000); return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--multi-gb") {
            runLarge(140000, 16384); return 0;
        }
        checkBufferedAppends();
        checkRawTemporalReplay();
        Fixture fixture;
        const auto rpc = [](int session, const std::string& procedure, const std::string& statement,
                            const std::string& timestamp = "") {
            return "<event name='rpc_completed' timestamp='" + timestamp + "'><data name='object_name'><value>" + procedure +
                "</value></data><data name='statement'><value><![CDATA[" + statement +
                "]]></value></data><action name='session_id'><value>" + std::to_string(session) +
                "</value></action></event>";
        };
        auto preparedXml = "<replay>" +
            rpc(87, "sp_prepexec", "declare @p1 int\nset @p1=3\nexec sp_prepexec @p1 output,N'@value int',N'SELECT @value',11\nselect @p1") +
            rpc(88, "sp_prepexec", "DECLARE @p1 int=3; EXEC sys.sp_prepexec @p1 OUTPUT,NULL,N'SELECT 88'; SELECT @p1") +
            rpc(87, "sp_execute", "exec sp_execute 3,42") +
            rpc(88, "sp_execute", "exec sp_execute 3") +
            rpc(87, "sp_unprepare", "exec sp_unprepare 3") +
            rpc(87, "sp_executesql", "EXEC [sys].[sp_executesql]\n"
                "N'SELECT @_msparam_0, @_msparam_0, N''@p1 ?'', @text, @amount /* @p2 */',"
                "N'@_msparam_0 int, @text nvarchar(50), @amount decimal(30,8)',"
                "@amount=1234567890123456789012.12345678,@text=N'O''Brien, @p1 ?',@_msparam_0=42;") +
            rpc(88, "sp_executesql", "EXEC sp_executesql N'SELECT 1'");
        for (int i = 0; i < 20; ++i)
            preparedXml += "<event name='sql_batch_completed'><data name='batch_text'><value>SELECT 1 /*" +
                std::string(4000, 'x') + "*/</value></data></event>";
        preparedXml += "</replay>";
        fixture.write(preparedXml);
        for (const size_t budget : {size_t(256 * 1024 * 1024), size_t(65536)}) {
            XelReplayParser prepared;
            std::string preparedError;
            require(prepared.parseFile(fixture.path.string(), preparedError, budget), preparedError);
            require(prepared.getReplayData().allEvents.diskBacked() == (budget == 65536),
                    "Prepared replay regression did not exercise the requested storage backend");
            auto first = prepared.getReplayData().sessions[0].events.begin();
            require((*first).eventType == ReplayEventType::RpcPrepExec && (*first).prepareHandle == 3,
                    "Inline RPC handle assignment was not resolved");
            require((*first).parameters.size() == 1 && (*first).parameters[0].value == "11",
                    "Trailing SELECT contaminated prepared RPC parameters");
            ++first;
            require((*first).prepareHandle == 3 && (*first).parameters.size() == 1 &&
                    (*first).parameters[0].value == "42", "Prepared execution lost its handle or parameters");
            require((*first).parameterizedSql.find("SELECT @value") != std::string::npos,
                    "Prepared execution did not resolve its SQL");
            ++first; ++first;
            require((*first).eventType == ReplayEventType::RpcExecuteSql &&
                    (*first).parameterizedSql.find("SELECT @_msparam_0, @_msparam_0, N''@p1 ?''") != std::string::npos &&
                    (*first).parameters.size() == 3 && (*first).parameters[0].value == "42" &&
                    (*first).parameters[1].value == "O'Brien, @p1 ?" &&
                    (*first).parameters[2].value == "1234567890123456789012.12345678" &&
                    (*first).parameters[2].type == ReplayParamType::WVarChar,
                    "sp_executesql changed SQL tokens, named argument order, or decimal precision");
            auto second = prepared.getReplayData().sessions[1].events.begin(); ++second;
            require((*second).parameterizedSql.find("SELECT 88") != std::string::npos,
                    "Prepared handles leaked between sessions");
            ++second;
            require((*second).parameters.empty() &&
                    (*second).parameterizedSql == "EXEC sys.sp_executesql N'SELECT 1'",
                    "Parameterless sp_executesql did not retain its captured SQL");
            prepared.buildStressSequence();
            require(prepared.getReplayData().allEvents.size() == 26, "Stress lifecycle filtering changed");
            for (const auto& event : prepared.getReplayData().allEvents) {
                if (event.eventType == ReplayEventType::SqlBatchCompleted) continue;
                require(event.eventType == ReplayEventType::RpcExecuteSql &&
                        event.parameterizedSql.find("sp_executesql") != std::string::npos,
                        "Stress execution retained a connection-local handle dependency");
            }
        }
        for (const size_t budget : {size_t(256 * 1024 * 1024), size_t(65536)}) {
            std::string unordered = "<replay>" +
                rpc(100, "sp_execute", "EXEC sp_execute 3,42", "2026-01-01T00:00:02.000Z") +
                rpc(100, "sp_unprepare", "EXEC sp_unprepare 3", "2026-01-01T00:00:03.000Z") +
                rpc(100, "sp_prepexec", "DECLARE @p1 int=3; EXEC sp_prepexec @p1 OUTPUT,N'@v int',N'SELECT @v',11",
                    "2026-01-01T00:00:01.000Z") +
                rpc(100, "sp_prepexec", "DECLARE @p1 int=3; EXEC sp_prepexec @p1 OUTPUT,NULL,N'SELECT 99'",
                    "2026-01-01T00:00:04.000Z") +
                rpc(100, "sp_execute", "EXEC sp_execute 3", "2026-01-01T00:00:04.000Z");
            for (int i = 0; i < 20; ++i)
                unordered += "<event name='sql_batch_completed' timestamp='2026-01-01T00:00:05.000Z'>"
                    "<data name='batch_text'><value>SELECT 1 /*" + std::string(4000, 'x') +
                    "*/</value></data></event>";
            fixture.write(unordered + "</replay>");
            XelReplayParser prepared;
            std::string error;
            require(prepared.parseFile(fixture.path.string(), error, budget), error);
            require(prepared.getReplayData().allEvents.diskBacked() == (budget == 65536),
                    "Unordered prepared regression did not exercise the requested storage backend");
            auto event = prepared.getReplayData().sessions[0].events.begin();
            require((*event).eventType == ReplayEventType::RpcPrepExec && (*event).parameters[0].value == "11",
                    "Preparation was not restored to chronological order");
            ++event;
            require((*event).eventType == ReplayEventType::RpcExecute && (*event).parameters[0].value == "42",
                    "Execution was resolved against the wrong handle lifetime");
            ++event; ++event; ++event;
            require((*event).eventType == ReplayEventType::RpcExecute &&
                    (*event).parameterizedSql.find("SELECT 99") != std::string::npos,
                    "Equal-timestamp ordering or captured handle reuse changed");
            prepared.buildStressSequence();
            require(prepared.getReplayData().allEvents.size() == 24,
                    "Chronological preparation discarded replay events");
            fixture.write("<replay>" +
                rpc(100, "sp_prepare", "EXEC sp_prepare 3,NULL,N'SELECT 1'", "2026-01-01T00:00:02.000Z") +
                rpc(100, "sp_execute", "EXEC sp_execute 3", "2026-01-01T00:00:01.000Z") + "</replay>");
            require(!prepared.parseFile(fixture.path.string(), error, budget) &&
                    error.find("Unresolved captured prepared handle") != std::string::npos &&
                    prepared.getReplayData().totalEvents == 0,
                    "Chronological resolution borrowed a future preparation");
        }
        {
            XelReplayParser prepared;
            std::string preparedError;
            const auto prepare = rpc(1, "sp_prepare", "sp_prepare 7,N'@second decimal(30,8), @first nvarchar(100)',N'SELECT @first,@second,@first,N''@p1 ?'''");
            fixture.write("<replay>" + prepare +
                rpc(1, "sp_execute", "EXEC sp_execute 7,@first=N'O''Brien, SELECT @p1',@second=1234567890123456789012.12345678") +
                rpc(1, "sp_unprepare", "EXEC sp_unprepare 7") +
                rpc(1, "sp_prepexec", "/* SET @h=999 */ DECLARE @h int=999; SET @h=7; EXEC sp_prepexec @h OUTPUT,NULL,N'SELECT 2'; SELECT @h") +
                rpc(1, "sp_reset_connection", "EXEC sp_reset_connection") +
                rpc(1, "sp_prepexec", "DECLARE @h int=7; EXEC sp_prepexec @h OUTPUT,NULL,N'SELECT 3'; SELECT @h") +
                "</replay>");
            require(prepared.parseFile(fixture.path.string(), preparedError), preparedError);
            auto event = prepared.getReplayData().sessions[0].events.begin(); ++event;
            require((*event).parameters.size() == 2 &&
                    (*event).parameters[0].value == "1234567890123456789012.12345678" &&
                    (*event).parameters[1].value == "O'Brien, SELECT @p1",
                    "Named or high-precision prepared values changed");
            require(prepared.getReplayData().sessions[0].events.size() == 6,
                    "Fast replay discarded the prepared reset boundary");
            ++event; ++event;
            require((*event).prepareHandle == 7, "Inline handle assignments were not applied in statement order");
            fixture.write("<replay><event name='sql_batch_completed'><data name='batch_text'>"
                "<value>DECLARE @h int; SET @h=7;</value></data>"
                "<action name='session_id'><value>1</value></action></event>" +
                rpc(1, "sp_prepare", "EXEC sp_prepare @h OUTPUT,NULL,N'SELECT 7'") +
                rpc(1, "sp_execute", "EXEC sp_execute 7") + "</replay>");
            require(prepared.parseFile(fixture.path.string(), preparedError), preparedError);
            for (const auto& invalid : {
                    rpc(1, "sp_execute", "sp_execute 7,1,N'x'"),
                    prepare + rpc(2, "sp_execute", "sp_execute 7,1,N'x'"),
                    prepare + rpc(1, "sp_unprepare", "sp_unprepare 7") +
                        rpc(1, "sp_execute", "sp_execute 7,1,N'x'"),
                    prepare + rpc(1, "sp_reset_connection", "sp_reset_connection") +
                        rpc(1, "sp_execute", "sp_execute 7,1,N'x'"),
                    rpc(1, "sp_prepexec", "EXEC sp_prepexec @h OUTPUT,NULL,N'SET @h=7'"),
                    rpc(1, "sp_prepexec", "DECLARE @h int=7; SET @h=NULL; EXEC sp_prepexec @h OUTPUT,NULL,N'SELECT 7'"),
                    prepare + rpc(1, "sp_execute", "sp_execute 7,GETDATE(),N'x'"),
                    prepare + rpc(1, "sp_execute", "sp_execute 7,1"),
                    rpc(1, "sp_prepare", "sp_prepare 7,N'@p int OUTPUT',N'SELECT @p=1'")}) {
                fixture.write("<replay>" + invalid + "</replay>");
                require(!prepared.parseFile(fixture.path.string(), preparedError) && !preparedError.empty() &&
                        prepared.getReplayData().totalEvents == 0,
                        "Unresolved or unsupported prepared RPC silently produced a workload");
            }
            std::string oversized = "<replay>";
            for (int handle = 1; handle <= 20; ++handle)
                oversized += rpc(1, "sp_prepare", "sp_prepare " + std::to_string(handle) +
                    ",NULL,N'SELECT 1 /*" + std::string(1000, 'x') + "*/'");
            fixture.write(oversized + "</replay>");
            require(!prepared.parseFile(fixture.path.string(), preparedError, 65536) &&
                    preparedError.find("metadata exceeds memory budget") != std::string::npos,
                    "Active prepared SQL bypassed the replay memory budget");
        }
        fixture.generate(1500, 500);
        std::string error;
        XelReplayParser memory, disk;
        require(memory.parseFile(fixture.path.string(), error), error);
        require(!memory.getReplayData().allEvents.diskBacked(), "Small capture unnecessarily spilled");
        require(disk.parseFile(fixture.path.string(), error, 65536), error);
        require(disk.getReplayData().allEvents.diskBacked(), "Forced-spill capture stayed in memory");
        checkSessions(memory.getReplayData(), 1500);
        checkSessions(disk.getReplayData(), 1500);
        // Copies share records, and concurrent/repeated cursors remain independent.
        auto copy = disk.getReplayData();
        std::vector<std::thread> workers;
        std::vector<size_t> counts(8);
        std::vector<std::exception_ptr> failures(8);
        for (size_t i = 0; i < 8; ++i) {
            workers.emplace_back([&, i]() {
                try {
                    for (int repeat = 0; repeat < 2; ++repeat)
                        for (const auto& event : copy.sessions[i].events) {
                            require(event.sessionId == static_cast<int64_t>(i), "Concurrent cursor changed session");
                            ++counts[i];
                        }
                } catch (...) { failures[i] = std::current_exception(); }
            });
        }
        for (auto& worker : workers) worker.join();
        for (const auto& failure : failures) if (failure) std::rethrow_exception(failure);
        for (size_t i = 0; i < 8; ++i)
            require(counts[i] == 2 * copy.sessions[i].events.size(), "Concurrent cursor lost events");
        checkStress(memory, 1500);
        checkStress(disk, 1500);
        fixture.generate(1500, 500);
        { std::ofstream output(fixture.path, std::ios::app); output << "<broken>"; }
        XelReplayParser malformedSpill;
        require(!malformedSpill.parseFile(fixture.path.string(), error, 65536) &&
            malformedSpill.getReplayData().totalEvents == 0, "Malformed disk-backed tail retained a partial workload");
        fixture.write("<replay><event name='sql_batch_completed'><data name='batch_text'>"
            "<value>SELECT <![CDATA['<event> & >']]><?test?><![CDATA[;]]></value></data>"
            "<action name='session_id'><value>1</value></action></event></replay>");
        require(memory.parseFile(fixture.path.string(), error), error);
        require((*memory.getReplayData().allEvents.begin()).statementText == "SELECT '<event> & >';",
                "CDATA/processing instruction text changed");
        fixture.write("<replay><event name='rpc_completed'><data name='object_name'><value>sp_prepare</value>"
            "</data><data name='statement'><value>sp_prepare 7, N'@p int', N'SELECT @p'</value></data>"
            "<action name='session_id'><value>1</value></action></event>"
            "<event name='rpc_completed'><data name='object_name'><value>sp_execute</value></data>"
            "<data name='statement'><value>sp_execute 7, 42</value></data>"
            "<action name='session_id'><value>1</value></action></event></replay>");
        require(memory.parseFile(fixture.path.string(), error), error);
        auto it = memory.getReplayData().sessions[0].events.begin();
        require((*it).eventType == ReplayEventType::RpcPrepare, "Prepare lifecycle lost");
        ++it; require((*it).eventType == ReplayEventType::RpcExecute, "Execute lifecycle lost");
        memory.buildStressSequence();
        require(memory.getReplayData().allEvents.size() == 1 &&
            (*memory.getReplayData().allEvents.begin()).eventType == ReplayEventType::RpcExecuteSql,
            "Stress filtering/promotion changed");
        for (const auto& xml : {
                "<replay><event></replay>",
                "<replay><event a='unterminated></event></replay>",
                "<replay></replay><replay/>",
                "<!DOCTYPE replay SYSTEM 'file:///private'><replay/>",
                "<replay><event><data></wrong></event></replay>",
                "<replay><!-- unterminated"}) {
            fixture.write(xml);
            require(!memory.parseFile(fixture.path.string(), error) && !error.empty(), "Malformed XML accepted");
            require(memory.getReplayData().totalEvents == 0, "Failed parse retained a partial workload");
        }
        std::string deep = "<replay>";
        for (int i = 0; i < 66; ++i) deep += "<nested>";
        for (int i = 0; i < 66; ++i) deep += "</nested>";
        fixture.write(deep + "</replay>");
        require(!memory.parseFile(fixture.path.string(), error) && error.find("depth") != std::string::npos,
                "Depth guard missing");
        fixture.generate(1, 20000);
        require(!memory.parseFile(fixture.path.string(), error, 65536) &&
            error.find("memory budget") != std::string::npos, "Oversized event guard missing");
        auto pinned = ReplayEvents::create(65536);
        for (int i = 0; i < 20; ++i) {
            ReplayEvent event; event.statementText.assign(5000, 'x'); pinned.append(std::move(event));
        }
        pinned.seal();
        require(pinned.diskBacked(), "Pinned-event fixture did not spill");
        std::vector<ReplayEvents::Iterator> held;
        bool exhausted = false;
        for (auto cursor = pinned.begin(); cursor != pinned.end(); ++cursor) {
            try { static_cast<void>(*cursor); held.push_back(cursor); }
            catch (const std::runtime_error& failure) {
                require(std::string(failure.what()).find("active events") != std::string::npos, failure.what());
                exhausted = true; break;
            }
        }
        require(exhausted && pinned.retainedBytes() <= 32768, "Pinned-event budget not enforced");
        held.clear();
        size_t restored = 0;
        for (const auto& event : pinned) { require(event.statementText.size() == 5000, "Cache recovery changed data"); ++restored; }
        require(restored == 20, "Cache cannot recover after pinned events are released");
        std::cout << "Replay parser/storage focused checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Replay parser test failed: " << error.what() << '\n';
        return 1;
    }
}
