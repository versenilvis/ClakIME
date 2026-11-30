#ifndef CLAK_IBUS_RUNTIME_H
#define CLAK_IBUS_RUNTIME_H

#include "platform/mouse_tracker.h"
#include "platform/types.h"
#include "core.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

namespace clak {
namespace ibus_fe {

class ClakIbusSession;

struct RuntimeAppQuirks {
    bool is_rich_text{false};
    bool is_draftjs{false};
    bool is_canvas{false};
};

class ClakIbusRuntime {
public:
    static ClakIbusRuntime& instance();

    void init();
    void shutdown();

    const ClakConfig* config() const { return config_; }
    uint64_t configVersion() const { return config_version_; }
    void reloadConfig();

    bool isAppEnabled(const std::string& app) const;
    void toggleAppEnabled(const std::string& app);
    void setAppEnabled(const std::string& app, bool enabled);
    void mutateAndSaveConfig(const std::function<void(ClakConfig*)>& mutator);

    RuntimeAppQuirks getAppQuirks(const std::string& app, const std::string& site) const;
    void updateAppQuirks(const std::string& app, const std::string& site, const RuntimeAppQuirks& q);

    void setActiveSession(ClakIbusSession* session) { active_session_ = session; }
    ClakIbusSession* activeSession() const { return active_session_; }

private:
    ClakIbusRuntime() = default;
    ~ClakIbusRuntime();

    void setupConfigWatcher();

    ClakConfig* config_{nullptr};
    uint64_t config_version_{0};
    bool global_enabled_{true};
    std::unordered_map<std::string, bool> app_states_;
    std::unordered_map<std::string, RuntimeAppQuirks> runtime_quirks_;
    std::unique_ptr<mouse::MouseTracker> mouse_tracker_;
    std::unique_ptr<platform::TimerHandle> config_io_;
    int inotify_fd_{-1};
    int inotify_wd_{-1};
    ClakIbusSession* active_session_{nullptr};
};

} // namespace ibus_fe
} // namespace clak

#endif
