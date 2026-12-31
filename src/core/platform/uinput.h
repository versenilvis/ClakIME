#ifndef CLAK_UINPUT_UINPUT_H
#define CLAK_UINPUT_UINPUT_H

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <memory>
#include "echo_window.h"
#include <atomic>
#include <ctime>
#include <functional>
#include <optional>
#include <utility>
#include "config/config.h"

namespace clak {
namespace uinput {

inline uint64_t monotonic_now_us() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000ULL +
           static_cast<uint64_t>(ts.tv_nsec) / 1000ULL;
}

using BackspaceHook = std::function<bool(size_t count, uint32_t post_delay_ms, uint32_t pre_delay_ms, uint32_t gap_ms)>;
using BackspaceHookWithHold = std::function<bool(size_t count, uint32_t post_delay_ms, uint32_t pre_delay_ms, uint32_t gap_ms, uint32_t hold_us)>;

class UinputTool {
public:
    enum class ShiftModifierState {
        Released,
        Pressed,
        Unknown
    };

    static UinputTool& instance();

    bool directAvailable() const { return direct_fd_ >= 0 || bool(mock_handler_); }
    bool send_backspace(size_t count, uint32_t post_delay_ms = 0, uint32_t pre_delay_ms = 0, uint32_t gap_ms = 0, uint32_t hold_us = config::kDefaultUinputHoldUs, size_t window = 0);
    bool send_select(size_t count);
    ShiftModifierState getShiftModifierState() const;
    bool isPhysicalShiftPressed() const;

    uint64_t consume_sentinel_emit_time_us() noexcept {
        return sentinel_emit_time_us_.exchange(0, std::memory_order_acq_rel);
    }

    // Called on the input thread. Never take the device write lock here.
    bool acknowledgeEcho() {
        return !window_ || window_->acknowledge();
    }

    size_t cancel_pending() noexcept {
        std::lock_guard<std::mutex> lock(backspace_batch_mutex_);
        if (window_) window_->cancel();
        ++active_batch_id_;
        return std::exchange(emitted_in_batch_, 0);
    }

    void setMockHandler(BackspaceHook handler) {
        mock_handler_ = [h = std::move(handler)](size_t c, uint32_t p, uint32_t pr, uint32_t g, uint32_t) {
            return h ? h(c, p, pr, g) : true;
        };
    }
    void setMockHandler(BackspaceHookWithHold handler) { mock_handler_ = std::move(handler); }
    void clearMockHandler() { mock_handler_ = nullptr; }
    void setMockShiftStateHook(std::function<std::optional<bool>()> hook) { mock_shift_hook_ = std::move(hook); }
    void clearMockShiftStateHook() { mock_shift_hook_ = nullptr; }

private:
    UinputTool();
    ~UinputTool();

    bool init_direct_uinput();
    bool send_backspace_direct(size_t count, uint32_t post_delay_ms, uint32_t pre_delay_ms, uint32_t gap_ms, uint32_t hold_us);
    bool send_select_direct(size_t count);

    bool init_xtest();
    bool send_backspace_xtest(size_t count, uint32_t post_delay_ms, uint32_t pre_delay_ms, uint32_t gap_ms);
    bool send_select_xtest(size_t count);

    int direct_fd_{-1};
    std::mutex uinput_mutex_;
    std::atomic<uint64_t> sentinel_emit_time_us_{0};
    std::mutex backspace_batch_mutex_;
    std::shared_ptr<EchoWindow> window_;
    uint64_t active_batch_id_{0};
    size_t emitted_in_batch_{0};
    void* xcb_lib_{nullptr};
    void* xtest_lib_{nullptr};
    void* xcb_conn_{nullptr};
    std::mutex xtest_mutex_;
    BackspaceHookWithHold mock_handler_{nullptr};
    std::function<std::optional<bool>()> mock_shift_hook_{nullptr};
};

} // namespace uinput
} // namespace clak

#endif
