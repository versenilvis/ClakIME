#include "ibus_runtime.h"
#include "ibus_bridge.h"
#include "ibus_engine.h"
#include "platform/last_frontend.h"
#include "platform/log.h"
#include "platform/uinput.h"

#include <sys/inotify.h>
#include <unistd.h>
#include <cstdlib>

namespace clak {
namespace ibus_fe {

namespace {

constexpr size_t kMaxTrackedAppStates = 256;
constexpr size_t kMaxTrackedQuirks = 512;

std::string makeQuirkKey(const std::string& app, const std::string& site) {
    if (app.empty()) return "";
    return site.empty() ? app : (app + "|" + site);
}

std::string getConfigFilePath() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    std::string dir = (xdg && xdg[0] != '\0')
                          ? std::string(xdg) + "/clak"
                          : std::string(std::getenv("HOME") ? std::getenv("HOME") : ".") + "/.config/clak";
    return dir + "/config.toml";
}

} // namespace

// --- ClakIbusRuntime ---

ClakIbusRuntime& ClakIbusRuntime::instance() {
    static ClakIbusRuntime s_instance;
    return s_instance;
}

ClakIbusRuntime::~ClakIbusRuntime() {
    shutdown();
}

void ClakIbusRuntime::init() {
    platform::recordLastFrontend("ibus");
    uinput::UinputTool::instance();
    reloadConfig();
    setupConfigWatcher();
    if (!mouse_tracker_) {
        mouse_tracker_ = std::make_unique<mouse::MouseTracker>(
            makeGlibIoScheduler(),
            [this]() {
                if (active_session_) {
                    utils::clakLog("ibus mouse_tracker: click detected, resetting composition");
                    active_session_->reset(true);
                }
            });
    }
}

void ClakIbusRuntime::shutdown() {
    mouse_tracker_.reset();
    config_io_.reset();
    if (inotify_wd_ >= 0 && inotify_fd_ >= 0) {
        inotify_rm_watch(inotify_fd_, inotify_wd_);
        inotify_wd_ = -1;
    }
    if (inotify_fd_ >= 0) {
        close(inotify_fd_);
        inotify_fd_ = -1;
    }
    if (config_) {
        clak_config_free(config_);
        config_ = nullptr;
    }
}

void ClakIbusRuntime::reloadConfig() {
    if (config_) {
        clak_config_free(config_);
        config_ = nullptr;
    }
    config_ = clak_config_load();
    config_version_++;
    if (config_) {
        global_enabled_ = (clak_config_get_startup_mode(config_) == 0);
        bool cfg_debug = clak_config_get_debug_log(config_);
        const char* env_log = utils::clakGetEnv("CLAK_LOG");
        if (!env_log) {
            utils::setLogEnabled(cfg_debug);
        }
    }
    if (active_session_) {
        active_session_->syncProperties();
    }
}

void ClakIbusRuntime::setupConfigWatcher() {
    if (inotify_fd_ >= 0) return;
    std::string cfg_path = getConfigFilePath();
    std::string cfg_dir = cfg_path.substr(0, cfg_path.find_last_of('/'));
    inotify_fd_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (inotify_fd_ < 0) return;
    inotify_wd_ = inotify_add_watch(inotify_fd_, cfg_dir.c_str(), IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE);
    if (inotify_wd_ < 0) {
        close(inotify_fd_);
        inotify_fd_ = -1;
        return;
    }
    auto io_sched = makeGlibIoScheduler();
    config_io_ = io_sched(inotify_fd_, [this]() {
        char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
        bool changed = false;
        while (true) {
            ssize_t len = read(inotify_fd_, buf, sizeof(buf));
            if (len <= 0) break;
            for (char* ptr = buf; ptr < buf + len;) {
                auto* ev = reinterpret_cast<struct inotify_event*>(ptr);
                if (ev->len > 0 && std::string(ev->name) == "config.toml") {
                    changed = true;
                }
                ptr += sizeof(struct inotify_event) + ev->len;
            }
        }
        if (changed) {
            utils::clakLog("ibus: config.toml change detected, reloading");
            reloadConfig();
        }
    });
}

bool ClakIbusRuntime::isAppEnabled(const std::string& app) const {
    if (config_) {
        int app_mode = clak_config_get_app_mode(config_, app.c_str());
        if (app_mode == 3) return false;
        if (clak_config_get_remember_state(config_)) {
            auto it = app_states_.find(app);
            if (it != app_states_.end()) return it->second;
            return clak_config_get_startup_mode(config_) == 0;
        }
    }
    return global_enabled_;
}

void ClakIbusRuntime::toggleAppEnabled(const std::string& app) {
    setAppEnabled(app, !isAppEnabled(app));
}

void ClakIbusRuntime::setAppEnabled(const std::string& app, bool enabled) {
    if (config_ && clak_config_get_remember_state(config_)) {
        if (app_states_.size() >= kMaxTrackedAppStates) app_states_.clear();
        app_states_[app] = enabled;
    } else {
        global_enabled_ = enabled;
    }
    if (active_session_) {
        active_session_->syncProperties();
    }
}

void ClakIbusRuntime::mutateAndSaveConfig(const std::function<void(ClakConfig*)>& mutator) {
    if (!config_) reloadConfig();
    if (!config_) return;
    mutator(config_);
    clak_config_save_toml(config_);
    config_version_++;
    if (active_session_) {
        active_session_->syncProperties();
    }
}

RuntimeAppQuirks ClakIbusRuntime::getAppQuirks(const std::string& app, const std::string& site) const {
    std::string key = makeQuirkKey(app, site);
    if (key.empty()) return {};
    auto it = runtime_quirks_.find(key);
    return (it != runtime_quirks_.end()) ? it->second : RuntimeAppQuirks{};
}

void ClakIbusRuntime::updateAppQuirks(const std::string& app, const std::string& site, const RuntimeAppQuirks& q) {
    std::string key = makeQuirkKey(app, site);
    if (key.empty()) return;
    if (runtime_quirks_.size() >= kMaxTrackedQuirks && runtime_quirks_.find(key) == runtime_quirks_.end()) {
        runtime_quirks_.clear();
    }
    runtime_quirks_[key] = q;
}


} // namespace ibus_fe
} // namespace clak
