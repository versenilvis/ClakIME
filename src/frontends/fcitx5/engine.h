#ifndef CLAK_ENGINE_H
#define CLAK_ENGINE_H

#include <fcitx/action.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>
#include <fcitx/statusarea.h>
#include <fcitx/userinterfacemanager.h>
#include <fcitx-config/configuration.h>
#include <fcitx-config/option.h>
#include <fcitx-utils/signals.h>
#include <functional>
#include <vector>
#include "state.h"
#ifdef CLAK_HAVE_WAYLAND_VK
#include "wayland_keyboard.h"
#endif

namespace clak {
namespace mouse {
class MouseTracker;
}

class ClakSettingsAction : public fcitx::SimpleAction {
public:
    ClakSettingsAction();
    void activate(fcitx::InputContext* ic) override;
};

FCITX_CONFIGURATION(
    ClakFcitxConfig,
    fcitx::ExternalOption settings{this, "settings", "Cài đặt Clak", "clak-gui"};
);

struct RuntimeAppQuirks {
    bool is_rich_text{false};
    bool is_draftjs{false};
};

class ClakEngine : public fcitx::InputMethodEngineV2 {
public:
    ClakEngine(fcitx::Instance* instance);
    ~ClakEngine() override;

    void keyEvent(const fcitx::InputMethodEntry& entry, fcitx::KeyEvent& keyEvent) override;
    void activate(const fcitx::InputMethodEntry& entry, fcitx::InputContextEvent& event) override;
    void deactivate(const fcitx::InputMethodEntry& entry, fcitx::InputContextEvent& event) override;
    void reset(const fcitx::InputMethodEntry& entry, fcitx::InputContextEvent& event) override;

    std::string subMode(const fcitx::InputMethodEntry& entry, fcitx::InputContext& ic) override;
    std::string subModeIconImpl(const fcitx::InputMethodEntry& entry, fcitx::InputContext& ic) override;
    std::string subModeLabelImpl(const fcitx::InputMethodEntry& entry, fcitx::InputContext& ic) override;

    const fcitx::Configuration* getConfig() const override { return &fcitx_config_; }

    fcitx::Instance* instance() { return instance_; }

#ifdef CLAK_HAVE_WAYLAND_VK
    vk::Keyboard& keyboard() { return keyboard_; }
#endif

    void loadConfig();
    void setupConfigWatcher();
    const ClakConfig* config() const { return config_; }
    uint64_t configVersion() const { return config_version_; }
    void setConfigForTest(ClakConfig* config) {
        if (config_) {
            clak_config_free(config_);
        }
        config_ = config;
        config_version_++;
    }

    bool isAppEnabled(const std::string& app);
    void toggleAppEnabled(const std::string& app);
    void setAppEnabled(const std::string& app, bool enabled);
    RuntimeAppQuirks getAppQuirks(const std::string& app, const std::string& site) const;
    void updateAppQuirks(const std::string& app, const std::string& site, const RuntimeAppQuirks& quirks);
    void onMouseClick();
    fcitx::FactoryFor<ime::ClakState>& factory() { return factory_; }
    ime::EditStats& editStats() { return edit_stats_; }
    bool checkBinaryReplaced();
    bool isBinaryReplaced() const { return binary_replaced_; }

private:
    ime::EditStats edit_stats_;
    fcitx::Instance* instance_;
#ifdef CLAK_HAVE_WAYLAND_VK
    vk::Keyboard keyboard_{instance_};
#endif
    fcitx::FactoryFor<ime::ClakState> factory_;

    ClakConfig* config_{nullptr};
    std::unique_ptr<fcitx::EventSourceIO> config_io_;
    int inotify_fd_{-1};
    int inotify_wd_{-1};
    static constexpr size_t kMaxTrackedAppStates = 256;
    static constexpr size_t kMaxTrackedAppQuirks = 64;
    std::unordered_map<std::string, bool> app_states_;
    std::unordered_map<std::string, RuntimeAppQuirks> app_quirks_;
    bool global_enabled_{true};
    bool initial_config_loaded_{false};
    int last_startup_mode_{-1};
    uint64_t config_version_{0};
    std::unique_ptr<mouse::MouseTracker> mouse_tracker_;
    fcitx::SimpleAction toggle_vi_action_;
    fcitx::SimpleAction method_action_;
    fcitx::SimpleAction spelling_action_;
    fcitx::SimpleAction autocorrect_action_;
    ClakSettingsAction settings_action_;
    std::vector<fcitx::ScopedConnection> tray_connections_;
    std::vector<std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>>> event_watchers_;
    fcitx::TrackableObjectReference<fcitx::InputContext> focused_context_;

    void initTrayActions();
    void unregisterTrayActions();
    void attachTrayActions(fcitx::InputContext* ic);
    void syncTrayActions(fcitx::InputContext* ic);
    void applyAndSaveTrayConfig(fcitx::InputContext* ic, const std::function<void(ClakConfig*)>& mutator);
    std::string resolveAppKey(fcitx::InputContext* ic);
    ClakFcitxConfig fcitx_config_;
    uint64_t last_replacement_check_us_{0};
    bool binary_replaced_{false};
    bool notification_sent_{false};
};

class ClakEngineFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance* create(fcitx::AddonManager* manager) override {
        return new ClakEngine(manager->instance());
    }
};

} // namespace clak

#endif // CLAK_ENGINE_H
