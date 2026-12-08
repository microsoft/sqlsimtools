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
            output << "<event name='sql_batch_completed' timestamp='" << count - i
                << "'><data name='batch_text'><value>SELECT " << i << "; -- " << body
                << "</value></data><action name='session_id'><value>" << i % 8
                << "</value></action><action name='database_name'><value>master</value></action></event>";
        }
        output << "</replay>";
        require(static_cast<bool>(output), "Cannot write generated fixture");
    }
};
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
        Fixture fixture; fixture.generate(1500, 500);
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
