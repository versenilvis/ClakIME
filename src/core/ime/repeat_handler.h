#ifndef CLAK_IME_REPEAT_HANDLER_H
#define CLAK_IME_REPEAT_HANDLER_H

#include "platform/types.h"
#include <functional>
#include <memory>
#include <cstdint>

namespace clak {
namespace ime {

class RepeatHandler {
public:
  RepeatHandler() = default;
  ~RepeatHandler();

  void arm(const platform::TimerSchedulerFn& schedule_timer,
           const platform::KeyEventInfo& key,
           std::function<void(const platform::KeyEventInfo&)> callback);
  void cancel();
  void onTimer();
  void defer(uint64_t delay_us);

  bool isRepeating() const { return is_repeating_; }
  platform::KeyEventInfo heldKey() const { return held_key_; }
  void setEnableRepeatForMock(bool enable) { enable_repeat_for_mock_ = enable; }
  bool enableRepeatForMock() const { return enable_repeat_for_mock_; }

  static uint64_t repeatDelayUs();
  static uint64_t repeatIntervalUs();

private:
  platform::TimerSchedulerFn schedule_timer_;
  std::unique_ptr<platform::TimerHandle> repeat_timer_;
  platform::KeyEventInfo held_key_;
  bool is_repeating_{false};
  bool enable_repeat_for_mock_{false};
  std::function<void(const platform::KeyEventInfo&)> callback_;
};

} // namespace ime
} // namespace clak

#endif
