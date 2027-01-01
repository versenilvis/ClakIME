#ifndef CLAK_IME_FCITX_BRIDGE_H
#define CLAK_IME_FCITX_BRIDGE_H

#include "platform/types.h"
#include <fcitx-utils/event.h>
#include <fcitx-utils/key.h>
#include <fcitx/inputcontext.h>

namespace clak {
namespace ime {

inline platform::SurroundingSnapshot toSnapshot(const fcitx::SurroundingText& surr) {
    platform::SurroundingSnapshot snap;
    snap.valid = surr.isValid();
    if (snap.valid) {
        snap.text = surr.text();
        snap.cursor = surr.cursor();
        snap.anchor = surr.anchor();
    }
    return snap;
}

// Fcitx folds Shift into printable keysyms during normalization. Keep
// the normalized symbol, but do not let WVK clear a still-held modifier.
inline fcitx::Key typingKey(const fcitx::KeyEvent& event) {
    auto key = event.key();
    if (event.rawKey().states().test(fcitx::KeyState::Shift))
        return fcitx::Key(key.sym(), key.states() | fcitx::KeyState::Shift, key.code());
    return key;
}

inline platform::KeyEventInfo toKeyInfo(const fcitx::Key& key) {
    platform::KeyEventInfo info;
    info.sym = key.sym();
    info.keycode = key.code();
    info.shift = key.states().test(fcitx::KeyState::Shift);
    info.ctrl = key.states().test(fcitx::KeyState::Ctrl);
    info.alt = key.states().test(fcitx::KeyState::Alt);
    info.super = key.states().test(fcitx::KeyState::Super);
    info.utf8 = fcitx::Key::keySymToUTF8(key.sym());
    return info;
}

inline fcitx::Key toFcitxKey(const platform::KeyEventInfo& info) {
    fcitx::KeyStates states;
    if (info.shift) states |= fcitx::KeyState::Shift;
    if (info.ctrl) states |= fcitx::KeyState::Ctrl;
    if (info.alt) states |= fcitx::KeyState::Alt;
    if (info.super) states |= fcitx::KeyState::Super;
    return fcitx::Key(static_cast<fcitx::KeySym>(info.sym), states, info.keycode);
}

class FcitxTimerHandle : public platform::TimerHandle {
public:
    FcitxTimerHandle(fcitx::EventLoop& loop, uint64_t fire_time_us, std::function<void()> on_fire) {
        source_ = loop.addTimeEvent(
            CLOCK_MONOTONIC,
            fire_time_us,
            1000,
            [cb = std::move(on_fire)](fcitx::EventSourceTime*, uint64_t) {
                if (cb) cb();
                return true;
            });
    }

    uint64_t timeUs() const override { return source_ ? source_->time() : 0; }

private:
    std::unique_ptr<fcitx::EventSourceTime> source_;
};

class FcitxIoHandle : public platform::TimerHandle {
public:
    FcitxIoHandle(fcitx::EventLoop& loop, int fd, std::function<void()> on_readable) {
        source_ = loop.addIOEvent(
            fd,
            fcitx::IOEventFlag::In,
            [cb = std::move(on_readable)](fcitx::EventSourceIO*, int, fcitx::IOEventFlags) {
                if (cb) cb();
                return true;
            });
    }

    uint64_t timeUs() const override { return 0; }

private:
    std::unique_ptr<fcitx::EventSourceIO> source_;
};

inline platform::TimerSchedulerFn makeFcitxTimerScheduler(fcitx::EventLoop& loop) {
    return [&loop](uint64_t fire_time_us, std::function<void()> on_fire) -> std::unique_ptr<platform::TimerHandle> {
        return std::make_unique<FcitxTimerHandle>(loop, fire_time_us, std::move(on_fire));
    };
}

inline platform::IoWatchSchedulerFn makeFcitxIoScheduler(fcitx::EventLoop& loop) {
    return [&loop](int fd, std::function<void()> on_readable) -> std::unique_ptr<platform::TimerHandle> {
        return std::make_unique<FcitxIoHandle>(loop, fd, std::move(on_readable));
    };
}

} // namespace ime
} // namespace clak

#endif
