#include "repeat_handler.h"
#include "de/keyboard_settings.h"
#include "platform/log.h"

namespace clak {
namespace ime {

RepeatHandler::~RepeatHandler() {
    cancel();
}

uint64_t RepeatHandler::repeatDelayUs() {
    return de::getRepeatDelayUs();
}

uint64_t RepeatHandler::repeatIntervalUs() {
    return de::getRepeatIntervalUs();
}

void RepeatHandler::arm(const platform::TimerSchedulerFn& schedule_timer,
                        const platform::KeyEventInfo& key,
                        std::function<void(const platform::KeyEventInfo&)> callback) {
    if (is_repeating_ && held_key_.sym == key.sym) {
        return;
    }
    schedule_timer_ = schedule_timer;
    held_key_ = key;
    is_repeating_ = false;
    callback_ = std::move(callback);
    if (!schedule_timer_) return;
    uint64_t now_us = platform::monotonicNowUs();
    uint64_t delay_us = repeatDelayUs();
    repeat_timer_ = schedule_timer_(now_us + delay_us, [this]() { onTimer(); });
}

void RepeatHandler::cancel() {
    if (repeat_timer_) {
        repeat_timer_.reset();
    }
    schedule_timer_ = nullptr;
    held_key_ = platform::KeyEventInfo{};
    is_repeating_ = false;
    callback_ = nullptr;
}

void RepeatHandler::defer(uint64_t delay_us) {
    if (repeat_timer_ && schedule_timer_) {
        uint64_t now_us = platform::monotonicNowUs();
        repeat_timer_ = schedule_timer_(now_us + delay_us, [this]() { onTimer(); });
    }
}

void RepeatHandler::onTimer() {
    if (held_key_.sym == 0) return;

    if (!is_repeating_) {
        utils::clakLog("onRepeatTimer: start repeat sym=" + std::to_string(held_key_.sym));
        is_repeating_ = true;
    }

    if (callback_) {
        callback_(held_key_);
    }

    if (repeat_timer_ && schedule_timer_ && held_key_.sym != 0) {
        uint64_t now_us = platform::monotonicNowUs();
        repeat_timer_ = schedule_timer_(now_us + repeatIntervalUs(), [this]() { onTimer(); });
    }
}

} // namespace ime
} // namespace clak
