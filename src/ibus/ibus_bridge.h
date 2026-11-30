#ifndef CLAK_IBUS_BRIDGE_H
#define CLAK_IBUS_BRIDGE_H

#include "platform/types.h"
#include <glib.h>
#include <ibus.h>
#include <algorithm>
#include <memory>

namespace clak {
namespace ibus_fe {

class GlibTimerHandle : public platform::TimerHandle {
public:
    GlibTimerHandle(uint64_t fire_time_us, std::function<void()> on_fire)
        : fire_time_us_(fire_time_us),
          active_id_(std::make_shared<guint>(0)) {
        uint64_t now_us = platform::monotonicNowUs();
        guint delay_ms = (fire_time_us > now_us)
                             ? static_cast<guint>(std::max<uint64_t>(1, (fire_time_us - now_us + 500) / 1000))
                             : 1;
        auto* ctx = new CallbackCtx{active_id_, std::move(on_fire)};
        *active_id_ = g_timeout_add_full(
            G_PRIORITY_DEFAULT,
            delay_ms,
            [](gpointer data) -> gboolean {
                auto* c = static_cast<CallbackCtx*>(data);
                *c->active_id = 0;
                if (c->cb) {
                    c->cb();
                }
                return G_SOURCE_REMOVE;
            },
            ctx,
            [](gpointer data) { delete static_cast<CallbackCtx*>(data); });
    }

    ~GlibTimerHandle() override {
        if (*active_id_ != 0) {
            g_source_remove(*active_id_);
            *active_id_ = 0;
        }
    }

    uint64_t timeUs() const override { return fire_time_us_; }

private:
    struct CallbackCtx {
        std::shared_ptr<guint> active_id;
        std::function<void()> cb;
    };

    uint64_t fire_time_us_{0};
    std::shared_ptr<guint> active_id_;
};

class GlibIoHandle : public platform::TimerHandle {
public:
    GlibIoHandle(int fd, std::function<void()> on_readable) {
        GIOChannel* channel = g_io_channel_unix_new(fd);
        auto* ctx = new CallbackCtx{std::move(on_readable)};
        source_id_ = g_io_add_watch_full(
            channel,
            G_PRIORITY_DEFAULT,
            static_cast<GIOCondition>(G_IO_IN | G_IO_PRI),
            [](GIOChannel*, GIOCondition, gpointer data) -> gboolean {
                auto* c = static_cast<CallbackCtx*>(data);
                if (c->cb) {
                    c->cb();
                }
                return G_SOURCE_CONTINUE;
            },
            ctx,
            [](gpointer data) { delete static_cast<CallbackCtx*>(data); });
        g_io_channel_unref(channel);
    }

    ~GlibIoHandle() override {
        if (source_id_ != 0) {
            g_source_remove(source_id_);
            source_id_ = 0;
        }
    }

    uint64_t timeUs() const override { return 0; }

private:
    struct CallbackCtx {
        std::function<void()> cb;
    };

    guint source_id_{0};
};

inline platform::TimerSchedulerFn makeGlibTimerScheduler() {
    return [](uint64_t fire_time_us, std::function<void()> on_fire) -> std::unique_ptr<platform::TimerHandle> {
        return std::make_unique<GlibTimerHandle>(fire_time_us, std::move(on_fire));
    };
}

inline platform::IoWatchSchedulerFn makeGlibIoScheduler() {
    return [](int fd, std::function<void()> on_readable) -> std::unique_ptr<platform::TimerHandle> {
        return std::make_unique<GlibIoHandle>(fd, std::move(on_readable));
    };
}

inline std::string ibusKeyvalToUtf8(guint keyval) {
    gunichar uc = ibus_keyval_to_unicode(keyval);
    if (uc == 0 || (uc < 0x20 && uc != '\t' && uc != '\n' && uc != '\r')) {
        return {};
    }
    char buf[8]{};
    int len = g_unichar_to_utf8(uc, buf);
    if (len <= 0) return {};
    return std::string(buf, static_cast<size_t>(len));
}

inline platform::KeyEventInfo toKeyInfo(guint keyval, guint keycode, guint state) {
    platform::KeyEventInfo info;
    info.sym = keyval;
    info.keycode = keycode;
    info.shift = (state & IBUS_SHIFT_MASK) != 0;
    info.ctrl = (state & IBUS_CONTROL_MASK) != 0;
    info.alt = (state & IBUS_MOD1_MASK) != 0;
    info.super = (state & IBUS_SUPER_MASK) != 0;
    info.utf8 = ibusKeyvalToUtf8(keyval);
    return info;
}

} // namespace ibus_fe
} // namespace clak

#endif
