#include "xel_replay.h"
#include <algorithm>
#include <cstdio>
#include <limits>
#include <list>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <unordered_map>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <sddl.h>
#include <io.h>
#include <fcntl.h>
#include <random>
#else
#include <sys/types.h>
#endif

namespace {
constexpr uint64_t noEvent = std::numeric_limits<uint64_t>::max();

class Spool {
public:
    Spool() {
#ifdef _WIN32
        wchar_t directory[MAX_PATH + 1];
        const DWORD length = GetTempPathW(MAX_PATH + 1, directory);
        if (!length || length > MAX_PATH) throw std::runtime_error("Cannot locate replay temporary directory");
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                L"D:P(A;;GA;;;OW)", SDDL_REVISION_1, &descriptor, nullptr)) {
            throw std::runtime_error("Cannot protect replay temporary file");
        }
        std::unique_ptr<void, decltype(&LocalFree)> descriptorOwner(descriptor, &LocalFree);
        SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor, FALSE};
        HANDLE handle = INVALID_HANDLE_VALUE;
        std::random_device random;
        for (int attempt = 0; attempt < 16; ++attempt) {
            const auto path = std::wstring(directory) + L"sqlsim-replay-" +
                std::to_wstring(GetCurrentProcessId()) + L"-" +
                std::to_wstring(random()) + L"-" + std::to_wstring(random()) + L".tmp";
            handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, &attributes,
                CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
            if (handle != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS) break;
        }
        if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot create private replay spool");
        const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_RDWR | _O_BINARY);
        if (fd == -1) { CloseHandle(handle); throw std::runtime_error("Cannot open replay spool descriptor"); }
        file_ = _fdopen(fd, "w+b");
        if (!file_) { _close(fd); throw std::runtime_error("Cannot open replay spool stream"); }
#else
        file_ = std::tmpfile(); // Unlinked, owner-only temporary file.
        if (!file_) throw std::runtime_error("Cannot create private replay spool");
#endif
    }
    ~Spool() { std::fclose(file_); }
    Spool(const Spool&) = delete;
    Spool& operator=(const Spool&) = delete;
    void seek(uint64_t offset) {
        if (offset > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
            throw std::runtime_error("Replay spool offset overflow");
#ifdef _WIN32
        const auto result = _fseeki64(file_, static_cast<int64_t>(offset), SEEK_SET);
#else
        const auto result = fseeko(file_, static_cast<off_t>(offset), SEEK_SET);
#endif
        if (result) throw std::runtime_error("Replay spool seek failed");
    }
    uint64_t tell() {
#ifdef _WIN32
        const auto offset = _ftelli64(file_);
#else
        const auto offset = ftello(file_);
#endif
        if (offset < 0) throw std::runtime_error("Replay spool position failed");
        return static_cast<uint64_t>(offset);
    }
    void read(void* data, size_t bytes) {
        if (bytes && std::fread(data, 1, bytes, file_) != bytes)
            throw std::runtime_error("Replay spool read failed");
    }
    void write(const void* data, size_t bytes) {
        if (bytes && std::fwrite(data, 1, bytes, file_) != bytes)
            throw std::runtime_error("Replay spool write failed (check free disk space)");
    }
    void flush() {
        if (std::fflush(file_)) throw std::runtime_error("Replay spool flush failed (check free disk space)");
    }
    template<class T> void put(const T& value) { write(&value, sizeof(value)); }
    template<class T> T get() { T value{}; read(&value, sizeof(value)); return value; }
    void putString(const std::string& value) {
        put<uint64_t>(value.size()); write(value.data(), value.size());
    }
    std::string getString(size_t maximum) {
        const auto size = get<uint64_t>();
        if (size > maximum) throw std::runtime_error("Replay spool string exceeds memory budget");
        std::string value(static_cast<size_t>(size), '\0');
        read(value.data(), value.size()); return value;
    }
private:
    FILE* file_ = nullptr;
};

size_t eventBytes(const ReplayEvent& e) {
    size_t bytes = sizeof(ReplayEvent) + 64;
    for (const auto* text : {&e.statementText, &e.objectName, &e.databaseName, &e.timestamp,
                            &e.parameterizedSql, &e.procName, &e.rpcDataStream})
        bytes += text->capacity() + 1;
    bytes += e.parameters.capacity() * sizeof(ReplayParam);
    for (const auto& p : e.parameters) bytes += p.value.capacity() + 1;
    return bytes;
}
void writeEvent(Spool& file, const ReplayEvent& e) {
    file.put<uint32_t>(static_cast<uint32_t>(e.eventType));
    file.putString(e.statementText); file.putString(e.objectName);
    file.putString(e.databaseName); file.putString(e.timestamp);
    file.put(e.sessionId); file.put(e.prepareHandle);
    file.putString(e.parameterizedSql); file.putString(e.procName);
    file.putString(e.rpcDataStream);
    file.put(e.originalResult); file.put(e.originalDurationMs); file.put(e.originalCpuMs);
    file.put(e.originalLogicalReads); file.put(e.originalPhysicalReads);
    file.put(e.originalWrites); file.put(e.originalRowCount);
    file.put<uint64_t>(e.parameters.size());
    for (const auto& p : e.parameters) {
        file.put<uint32_t>(static_cast<uint32_t>(p.type));
        file.put<uint8_t>(p.isNull ? 1 : 0); file.putString(p.value);
    }
}
ReplayEvent readEvent(Spool& file, size_t limit) {
    ReplayEvent e;
    const auto type = file.get<uint32_t>();
    if (type > static_cast<uint32_t>(ReplayEventType::Skipped))
        throw std::runtime_error("Invalid replay spool event type");
    e.eventType = static_cast<ReplayEventType>(type);
    size_t remaining = limit;
    const auto text = [&]() {
        auto value = file.getString(remaining);
        remaining -= value.size(); return value;
    };
    e.statementText = text(); e.objectName = text(); e.databaseName = text(); e.timestamp = text();
    e.sessionId = file.get<int64_t>(); e.prepareHandle = file.get<int>();
    e.parameterizedSql = text(); e.procName = text();
    e.rpcDataStream = text();
    e.originalResult = file.get<int>(); e.originalDurationMs = file.get<double>();
    e.originalCpuMs = file.get<double>(); e.originalLogicalReads = file.get<int64_t>();
    e.originalPhysicalReads = file.get<int64_t>(); e.originalWrites = file.get<int64_t>();
    e.originalRowCount = file.get<int64_t>();
    const auto count = file.get<uint64_t>();
    if (count > remaining / sizeof(ReplayParam)) throw std::runtime_error("Invalid replay spool parameter count");
    e.parameters.reserve(static_cast<size_t>(count));
    remaining -= static_cast<size_t>(count) * sizeof(ReplayParam);
    for (uint64_t i = 0; i < count; ++i) {
        const auto ptype = file.get<uint32_t>();
        if (ptype > static_cast<uint32_t>(ReplayParamType::Null))
            throw std::runtime_error("Invalid replay spool parameter type");
        const auto nullValue = file.get<uint8_t>();
        if (nullValue > 1) throw std::runtime_error("Invalid replay spool null flag");
        e.parameters.emplace_back(static_cast<ReplayParamType>(ptype), text(), nullValue != 0);
    }
    return e;
}
}

class ReplayStore : public std::enable_shared_from_this<ReplayStore> {
public:
    explicit ReplayStore(size_t budget) : budget_(budget) {
        if (budget < 65536) throw std::runtime_error("Replay memory budget must be at least 64 KiB");
    }
    uint64_t append(ReplayEvent event) {
        if (count_ >= static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) / 16)
            throw std::runtime_error("Replay event index exceeds spool address range");
        const auto bytes = eventBytes(event);
        if (bytes > budget_ / 4) throw std::runtime_error("Replay event exceeds one quarter of replay memory budget");
        if (!data_ && bytes > budget_ - retained_) spill();
        const auto id = count_++;
        if (data_) {
            index_->seek(id * 16); index_->put(end_); index_->put(noEvent);
            if (!dataAtEnd_) {
                data_->seek(end_);
                dataAtEnd_ = true;
            }
            writeEvent(*data_, event); end_ = data_->tell();
        } else {
            nodes_.push_back({std::make_shared<ReplayEvent>(std::move(event)), noEvent});
            retained_ += bytes;
        }
        return id;
    }
    void link(uint64_t previous, uint64_t next) {
        if (previous >= count_ || next >= count_) throw std::runtime_error("Invalid replay session link");
        if (data_) { index_->seek(previous * 16 + 8); index_->put(next); }
        else nodes_[static_cast<size_t>(previous)].next = next;
    }
    uint64_t next(uint64_t id) {
        if (id >= count_) throw std::runtime_error("Invalid replay event index");
        if (!data_) return nodes_[static_cast<size_t>(id)].next;
        std::lock_guard<std::mutex> guard(mutex_);
        index_->seek(id * 16 + 8); return index_->get<uint64_t>();
    }
    std::shared_ptr<const ReplayEvent> get(uint64_t id) {
        if (id >= count_) throw std::runtime_error("Invalid replay event index");
        if (!data_) return nodes_[static_cast<size_t>(id)].event;
        std::lock_guard<std::mutex> guard(mutex_);
        const auto found = cache_.find(id);
        if (found != cache_.end()) {
            recent_.splice(recent_.begin(), recent_, found->second.position);
            return found->second.event;
        }
        index_->seek(id * 16); const auto offset = index_->get<uint64_t>();
        dataAtEnd_ = false;
        data_->seek(offset);
        auto event = std::make_shared<ReplayEvent>(readEvent(*data_, budget_ / 4));
        const auto bytes = eventBytes(*event);
        const auto cacheLimit = budget_ / 2;
        if (bytes > cacheLimit) throw std::runtime_error("Replay decoded event exceeds cache budget");
        while (retained_ + bytes > cacheLimit) {
            bool evicted = false;
            for (auto it = recent_.end(); it != recent_.begin();) {
                --it;
                auto cached = cache_.find(*it);
                if (cached->second.event.use_count() == 1) {
                    retained_ -= cached->second.bytes;
                    cache_.erase(cached); recent_.erase(it); evicted = true; break;
                }
            }
            if (!evicted) throw std::runtime_error("Replay memory budget exhausted by active events; increase -replaymemory or reduce concurrency");
        }
        recent_.push_front(id);
        try {
            cache_.emplace(id, Cached{event, bytes, recent_.begin()});
        } catch (...) {
            recent_.pop_front();
            throw;
        }
        retained_ += bytes;
        return event;
    }
    void promote(uint64_t id) {
        if (!data_) nodes_[static_cast<size_t>(id)].event->eventType = ReplayEventType::RpcExecuteSql;
        else {
            dataAtEnd_ = false;
            index_->seek(id * 16); data_->seek(index_->get<uint64_t>());
            data_->put<uint32_t>(static_cast<uint32_t>(ReplayEventType::RpcExecuteSql));
            const auto found = cache_.find(id);
            if (found != cache_.end()) {
                found->second.event->eventType = ReplayEventType::RpcExecuteSql;
            }
        }
    }
    void replace(uint64_t id, ReplayEvent event) {
        if (id >= count_) throw std::runtime_error("Invalid replay event replacement");
        const auto bytes = eventBytes(event);
        if (bytes > budget_ / 4) throw std::runtime_error("Replay event exceeds one quarter of replay memory budget");
        if (!data_) {
            const auto prior = eventBytes(*nodes_[static_cast<size_t>(id)].event);
            if (bytes <= budget_ - (retained_ - prior)) {
                nodes_[static_cast<size_t>(id)].event = std::make_shared<ReplayEvent>(std::move(event));
                retained_ = retained_ - prior + bytes;
                return;
            }
            spill();
        }
        data_->seek(end_);
        const auto offset = end_;
        writeEvent(*data_, event);
        end_ = data_->tell();
        dataAtEnd_ = true;
        index_->seek(id * 16);
        index_->put(offset);
        const auto found = cache_.find(id);
        if (found != cache_.end()) {
            retained_ -= found->second.bytes;
            recent_.erase(found->second.position);
            cache_.erase(found);
        }
    }
    void spill() {
        if (data_) return;
        data_ = std::make_shared<Spool>(); index_ = std::make_shared<Spool>();
        for (const auto& node : nodes_) {
            index_->put(end_); index_->put(node.next);
            writeEvent(*data_, *node.event); end_ = data_->tell();
        }
        std::vector<Node>().swap(nodes_); retained_ = 0;
    }
    bool disk() const { return data_ != nullptr; }
    size_t bytes() const { std::lock_guard<std::mutex> guard(mutex_); return retained_; }
    size_t budget() const { return budget_; }
    void seal() {
        if (data_) { data_->flush(); index_->flush(); }
    }
private:
    struct Node { std::shared_ptr<ReplayEvent> event; uint64_t next; };
    struct Cached { std::shared_ptr<ReplayEvent> event; size_t bytes; std::list<uint64_t>::iterator position; };
    size_t budget_;
    size_t retained_ = 0;
    uint64_t count_ = 0, end_ = 0;
    // Reads and promotions require repositioning before the next append.
    bool dataAtEnd_ = true;
    std::vector<Node> nodes_;
    std::shared_ptr<Spool> data_, index_;
    std::unordered_map<uint64_t, Cached> cache_;
    std::list<uint64_t> recent_;
    mutable std::mutex mutex_;
};

class ReplayOrder {
public:
    std::vector<uint64_t> ids;
    std::shared_ptr<Spool> file;
    uint64_t at(size_t position) {
        if (!file) return ids.at(position);
        std::lock_guard<std::mutex> guard(mutex);
        file->seek(static_cast<uint64_t>(position) * 8); return file->get<uint64_t>();
    }
private:
    std::mutex mutex;
};

ReplayEvents ReplayEvents::create(size_t memoryBytes) {
    ReplayEvents events; events.store_ = std::make_shared<ReplayStore>(memoryBytes); return events;
}
ReplayEvents ReplayEvents::session() const {
    ReplayEvents events; events.store_ = store_; events.session_ = true; return events;
}
uint64_t ReplayEvents::append(ReplayEvent event) {
    const auto id = store_->append(std::move(event)); ++count_; return id;
}
void ReplayEvents::appendId(uint64_t id) {
    if (count_) store_->link(last_, id);
    else first_ = id;
    last_ = id; ++count_;
}
void ReplayEvents::replace(uint64_t id, ReplayEvent event) { store_->replace(id, std::move(event)); }
bool ReplayEvents::diskBacked() const { return store_ && store_->disk(); }
size_t ReplayEvents::retainedBytes() const { return store_ ? store_->bytes() : 0; }
void ReplayEvents::seal() const {
    if (store_) store_->seal();
    if (order_ && order_->file) order_->file->flush();
}
ReplayEvents::Iterator::Iterator(const ReplayEvents* events, size_t position, uint64_t id)
    : events_(events), position_(position), id_(id) {}
uint64_t ReplayEvents::Iterator::id() const {
    return events_->order_ ? events_->order_->at(position_) : id_;
}
const ReplayEvent& ReplayEvents::Iterator::operator*() const {
    if (!current_) current_ = events_->store_->get(id());
    return *current_;
}
ReplayEvents::Iterator& ReplayEvents::Iterator::operator++() {
    current_.reset();
    if (++position_ < events_->count_)
        id_ = events_->session_ ? events_->store_->next(id_) : id_ + 1;
    return *this;
}
ReplayEvents::Iterator ReplayEvents::begin() const { return Iterator(this, 0, first_); }
ReplayEvents::Iterator ReplayEvents::end() const { return Iterator(this, count_, noEvent); }

ReplayEvents ReplayEvents::stressSequence() const {
    return orderedSequence(true);
}
ReplayEvents ReplayEvents::chronologicalSequence() const {
    return orderedSequence(false);
}
ReplayEvents ReplayEvents::orderedSequence(bool stress) const {
    struct Key { std::string timestamp; uint64_t id; };
    struct Run { uint64_t offset, count; };
    const auto less = [](const Key& a, const Key& b) {
        return a.timestamp < b.timestamp || (a.timestamp == b.timestamp && a.id < b.id);
    };
    ReplayEvents result;
    result.store_ = store_; result.order_ = std::make_shared<ReplayOrder>();
    if (count_ * sizeof(uint64_t) <= store_->budget() / 8 && !store_->disk()) {
        if (store_->bytes() > store_->budget() - count_ * sizeof(uint64_t)) store_->spill();
    } else store_->spill();
    const bool external = store_->disk();
    if (!external) result.order_->ids.reserve(count_);
    auto runsFile = external ? std::make_shared<Spool>() : nullptr;
    std::vector<Run> runs;
    std::vector<Key> chunk;
    size_t chunkBytes = 0;
    const auto flush = [&]() {
        if (chunk.empty()) return;
        std::sort(chunk.begin(), chunk.end(), less);
        if (runs.size() >= store_->budget() / (64 * sizeof(Run)))
            throw std::runtime_error("Replay sort index exceeds memory budget");
        runs.push_back({runsFile->tell(), chunk.size()});
        for (const auto& key : chunk) { runsFile->putString(key.timestamp); runsFile->put(key.id); }
        chunk.clear(); chunkBytes = 0;
    };
    for (auto it = begin(); it != end(); ++it) {
        const auto& e = *it;
        if (stress && (e.eventType == ReplayEventType::Skipped || e.eventType == ReplayEventType::RpcPrepare ||
            e.eventType == ReplayEventType::RpcUnprepare || e.eventType == ReplayEventType::RpcResetConnection))
            continue;
        if (stress && (e.eventType == ReplayEventType::RpcExecute || e.eventType == ReplayEventType::RpcPrepExec)) {
            if (e.parameterizedSql.empty())
                throw std::runtime_error("Cannot flatten an unresolved prepared replay event");
            store_->promote(it.id());
        }
        if (external) {
            if (e.timestamp.size() > store_->budget() / 1024)
                throw std::runtime_error("Replay timestamp exceeds sort memory budget");
            const auto bytes = 2 * sizeof(Key) + e.timestamp.size() + 1;
            if (chunkBytes + bytes > store_->budget() / 16) flush();
            chunk.push_back({e.timestamp, it.id()}); chunkBytes += bytes;
        } else result.order_->ids.push_back(it.id());
        ++result.count_;
    }
    if (!external) {
        std::sort(result.order_->ids.begin(), result.order_->ids.end(), [&](uint64_t a, uint64_t b) {
            const auto x = store_->get(a), y = store_->get(b);
            return x->timestamp < y->timestamp || (x->timestamp == y->timestamp && a < b);
        });
        result.seal();
        return result;
    }
    flush();
    while (runs.size() > 1) {
        auto output = std::make_shared<Spool>();
        std::vector<Run> merged;
        for (size_t first = 0; first < runs.size(); first += 16) {
            struct Cursor { uint64_t offset, remaining; };
            struct Head { Key key; size_t cursor; };
            const auto greater = [&](const Head& a, const Head& b) { return less(b.key, a.key); };
            std::priority_queue<Head, std::vector<Head>, decltype(greater)> heap(greater);
            std::vector<Cursor> cursors;
            const auto load = [&](size_t i) {
                auto& cursor = cursors[i];
                runsFile->seek(cursor.offset);
                Key key{runsFile->getString(store_->budget() / 1024), runsFile->get<uint64_t>()};
                cursor.offset = runsFile->tell(); --cursor.remaining;
                heap.push({std::move(key), i});
            };
            const auto start = output->tell();
            uint64_t count = 0;
            for (size_t i = first; i < std::min(first + 16, runs.size()); ++i) {
                cursors.push_back({runs[i].offset, runs[i].count});
                if (runs[i].count) load(cursors.size() - 1);
            }
            while (!heap.empty()) {
                auto head = heap.top(); heap.pop();
                output->putString(head.key.timestamp); output->put(head.key.id); ++count;
                if (cursors[head.cursor].remaining) load(head.cursor);
            }
            merged.push_back({start, count});
        }
        runs = std::move(merged); runsFile = std::move(output);
    }
    result.order_->file = std::make_shared<Spool>();
    if (!runs.empty()) {
        runsFile->seek(runs[0].offset);
        for (uint64_t i = 0; i < runs[0].count; ++i) {
            runsFile->getString(store_->budget() / 1024);
            result.order_->file->put(runsFile->get<uint64_t>());
        }
    }
    result.seal();
    return result;
}
