#include "apps/steam.h"
#include "platform/log.h"

namespace clak {
namespace apps {

bool isSteamApp(const std::string& app) {
    if (app.empty()) return false;
    if (app == "steam" || app == "steamwebhelper" || app == "com.valvesoftware.Steam") return true;
    if (app.rfind("steamwebhelper", 0) == 0 || app.rfind("steam", 0) == 0) return true;
    return false;
}

namespace {

class SteamProfile : public AppProfile {
public:
    std::string name() const override { return "Steam-ForwardKey"; }
    bool allowsSurroundingText() const override { return false; }
    // steam uses forwardKey for both characters and backspaces
    // mixing commitString with forwardKey(BackSpace) breaks cef xim pipeline
    bool directCommitPrintableKey() const override { return false; }
    bool hasCustomDeletion() const override { return true; }

    bool filterIncomingKey(uint32_t sym, uint64_t now_us) override {
        // drop cef/xwayland duplicate key echoes arriving within 2ms
        if (sym == last_sym_ && (now_us - last_time_us_) < 2000) {
            utils::clakLog("steam duplicate key dropped: sym=" + std::to_string(sym) +
                           " delta=" + std::to_string(now_us - last_time_us_) + "us");
            return true;
        }
        last_sym_ = sym;
        last_time_us_ = now_us;
        return false;
    }

    void startCustomDeletion(
        const platform::TimerSchedulerFn& schedule_timer,
        const platform::ForwardKeyFn& forward_key,
        size_t count,
        const std::string& commit_str,
        std::function<void(const std::string&)> commit_fn,
        std::function<void()> on_completed
    ) override {
        cancelCustomDeletion();
        scheduleStep(schedule_timer, forward_key, count, 0, commit_str, std::move(commit_fn), std::move(on_completed));
    }

    void cancelCustomDeletion() override {
        if (timer_) {
            timer_.reset();
        }
    }

    void reset() override {
        last_sym_ = 0;
        last_time_us_ = 0;
        cancelCustomDeletion();
    }

private:
    void scheduleStep(
        const platform::TimerSchedulerFn& schedule_timer,
        const platform::ForwardKeyFn& forward_key,
        size_t total_backspaces,
        size_t current_backspaces,
        std::string commit_str,
        std::function<void(const std::string&)> commit_fn,
        std::function<void()> on_completed
    ) {
        if (!forward_key || !schedule_timer) return;

        if (current_backspaces < total_backspaces) {
            forward_key(platform::kSymBackSpace, 0, false);
            forward_key(platform::kSymBackSpace, 0, true);
            size_t next_count = current_backspaces + 1;

            uint64_t now_us = platform::monotonicNowUs();
            if (next_count < total_backspaces) {
                timer_ = schedule_timer(
                    now_us + 2000,
                    [this, schedule_timer, forward_key, total_backspaces, next_count,
                     commit_str = std::move(commit_str),
                     commit_fn = std::move(commit_fn),
                     on_completed = std::move(on_completed)]() mutable {
                        scheduleStep(schedule_timer, forward_key, total_backspaces, next_count, std::move(commit_str), std::move(commit_fn), std::move(on_completed));
                    });
            } else {
                timer_ = schedule_timer(
                    now_us + 8000,
                    [this, on_completed = std::move(on_completed)]() {
                        cancelCustomDeletion();
                        // on_completed triggers clak_session_on_sentinel_received which commits pending_commit
                        if (on_completed) {
                            on_completed();
                        }
                    });
            }
        }
    }

    uint32_t last_sym_{0};
    uint64_t last_time_us_{0};
    std::unique_ptr<platform::TimerHandle> timer_;
};

} // namespace

std::unique_ptr<AppProfile> createSteamProfile() {
    return std::make_unique<SteamProfile>();
}

} // namespace apps
} // namespace clak
