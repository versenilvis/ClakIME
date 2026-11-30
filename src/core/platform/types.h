#ifndef CLAK_PLATFORM_TYPES_H
#define CLAK_PLATFORM_TYPES_H

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <functional>
#include <memory>
#include <string>

namespace clak {
namespace platform {

inline uint64_t monotonicNowUs() {
    struct timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000ULL +
           static_cast<uint64_t>(ts.tv_nsec) / 1000ULL;
}

struct SurroundingSnapshot {
    std::string text;
    size_t cursor{0};
    size_t anchor{0};
    bool valid{false};

    bool isValid() const { return valid; }
    const std::string& getText() const { return text; }
};

struct KeyEventInfo {
    uint32_t sym{0};
    uint32_t keycode{0};
    bool shift{false};
    bool ctrl{false};
    bool alt{false};
    bool super{false};
    std::string utf8;

    bool hasCtrlAlt() const { return ctrl || alt || super; }
};

class TimerHandle {
public:
    virtual ~TimerHandle() = default;
    virtual uint64_t timeUs() const = 0;
};

using TimerSchedulerFn = std::function<std::unique_ptr<TimerHandle>(
    uint64_t fire_time_us, std::function<void()> on_fire)>;

using IoWatchSchedulerFn = std::function<std::unique_ptr<TimerHandle>(
    int fd, std::function<void()> on_readable)>;

using ForwardKeyFn = std::function<void(uint32_t sym, uint32_t keycode, bool is_release)>;

// standard X11/XKB keysym constants shared across Fcitx5 and IBus
constexpr uint32_t kSymBackSpace = 0xff08;
constexpr uint32_t kSymTab       = 0xff09;
constexpr uint32_t kSymReturn    = 0xff0d;
constexpr uint32_t kSymEscape    = 0xff1b;
constexpr uint32_t kSymHome      = 0xff50;
constexpr uint32_t kSymLeft      = 0xff51;
constexpr uint32_t kSymUp        = 0xff52;
constexpr uint32_t kSymRight     = 0xff53;
constexpr uint32_t kSymDown      = 0xff54;
constexpr uint32_t kSymPageUp    = 0xff55;
constexpr uint32_t kSymPageDown  = 0xff56;
constexpr uint32_t kSymEnd       = 0xff57;
constexpr uint32_t kSymDelete    = 0xffff;
constexpr uint32_t kSymKpTab     = 0xff89;
constexpr uint32_t kSymKpEnter   = 0xff8d;
constexpr uint32_t kSymKpDelete  = 0xff9f;
constexpr uint32_t kSymIsoLeftTab = 0xfe20;
constexpr uint32_t kSymSpace     = 0x0020;
constexpr uint32_t kSymKpSpace   = 0xff80;
constexpr uint32_t kSymUpperZ    = 0x005a;
constexpr uint32_t kSymLowerZ    = 0x007a;
constexpr uint32_t kSymShiftL    = 0xffe1;
constexpr uint32_t kSymShiftR    = 0xffe2;
constexpr uint32_t kSymControlL  = 0xffe3;
constexpr uint32_t kSymControlR  = 0xffe4;
constexpr uint32_t kSymAltL      = 0xffe9;
constexpr uint32_t kSymAltR      = 0xffea;

} // namespace platform
} // namespace clak

#endif
