#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <mutex>

namespace clak::uinput {

// One window per worker. The input thread only acknowledges or cancels.
// A sentinel must follow every deletion echo, even with unused credits.
class EchoWindow {
public:
    explicit EchoWindow(size_t limit) : limit_(limit) {}

    bool waitForSlot(size_t sent, bool sentinel) {
        std::unique_lock lock(mutex_);
        const bool ready = ready_.wait_for(lock, std::chrono::milliseconds(800), [&] {
            return cancelled_ || allowed(sent, sentinel);
        });
        if (!ready || cancelled_) return false;
        issued_ = sent + 1;
        return true;
    }

    bool acknowledge() {
        std::lock_guard lock(mutex_);
        if (cancelled_ || echoes_ >= issued_) return false;
        ++echoes_;
        ready_.notify_one();
        return true;
    }

    void cancel() {
        std::lock_guard lock(mutex_);
        cancelled_ = true;
        ready_.notify_one();
    }

private:
    bool allowed(size_t sent, bool sentinel) const {
        return sentinel ? sent <= echoes_ : sent < echoes_ + limit_;
    }
    const size_t limit_;
    size_t issued_{0};
    size_t echoes_{0};
    bool cancelled_{false};
    std::mutex mutex_;
    std::condition_variable ready_;
};

} // namespace clak::uinput
