#pragma once

#include <condition_variable>
#include <mutex>

namespace sqlsim {
class ConnectionBarrier {
public:
    template<typename Completion>
    void arrive(int expectedThreads, Completion completion) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (cancelled_) return;
        if (++completed_ == expectedThreads) {
            condition_.notify_all();
            completion();
        }
    }

    bool wait(int expectedThreads) {
        std::unique_lock<std::mutex> lock(mutex_);
        condition_.wait(lock, [&]() { return cancelled_ || completed_ >= expectedThreads; });
        return !cancelled_;
    }

    void cancel() {
        std::lock_guard<std::mutex> lock(mutex_);
        cancelled_ = true;
        condition_.notify_all();
    }

private:
    // Predicate changes and notifications must share the waiter's mutex.
    std::mutex mutex_;
    std::condition_variable condition_;
    int completed_ = 0;
    bool cancelled_ = false;
};
}
