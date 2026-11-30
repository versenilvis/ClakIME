#include "ibus_engine.h"
#include "apps/browser.h"
#include "apps/sites.h"
#include "apps/steam.h"
#include "apps/terminal.h"
#include "apps/wps.h"
#include "config/config.h"
#include "config/sites.h"
#include "de/kde.h"
#include "platform/uinput.h"
#include "platform/log.h"
#include "platform/text_utils.h"
#include "platform/window_info.h"

#include <sys/inotify.h>
#include <unistd.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace clak {
namespace ibus_fe {

namespace {

constexpr const char* kMethodNames[] = {"Telex", "VNI", "VIQR", "TeipVNI"};
constexpr int kMethodCount = 4;
constexpr size_t kMaxTrackedAppStates = 256;
constexpr size_t kMaxTrackedQuirks = 512;

std::string makeQuirkKey(const std::string& app, const std::string& site) {
    if (app.empty()) return "";
    return site.empty() ? app : (app + "|" + site);
}

bool isValidKeyval(guint keyval) {
    return keyval != 0 && keyval != IBUS_KEY_VoidSymbol;
}

bool isModifierKeyval(guint keyval) {
    switch (keyval) {
        case IBUS_KEY_Shift_L:
        case IBUS_KEY_Shift_R:
        case IBUS_KEY_Control_L:
        case IBUS_KEY_Control_R:
        case IBUS_KEY_Alt_L:
        case IBUS_KEY_Alt_R:
        case IBUS_KEY_Meta_L:
        case IBUS_KEY_Meta_R:
        case IBUS_KEY_Super_L:
        case IBUS_KEY_Super_R:
        case IBUS_KEY_Caps_Lock:
        case IBUS_KEY_Num_Lock:
        case IBUS_KEY_ISO_Level3_Shift:
        case IBUS_KEY_ISO_Level5_Shift:
            return true;
        default:
            return false;
    }
}

bool isCursorMoveKeyval(guint keyval) {
    return keyval == IBUS_KEY_Home || keyval == IBUS_KEY_Left ||
           keyval == IBUS_KEY_Up || keyval == IBUS_KEY_Right ||
           keyval == IBUS_KEY_Down || keyval == IBUS_KEY_Page_Up ||
           keyval == IBUS_KEY_Page_Down || keyval == IBUS_KEY_End;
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

// --- ClakIbusSession ---

ClakIbusSession::ClakIbusSession(IBusEngine* engine)
    : engine_(engine),
      editor_context_(
          [this]() {
              ime::InputContextMeta meta;
              meta.is_terminal = (capabilities_ & IBUS_CAP_SURROUNDING_TEXT) == 0 &&
                                 apps::isTerminalApp(platform::getActiveWindow().win_class);
              meta.is_multiline = true;
              meta.surrounding = currentSurrounding();
              return meta;
          },
          verifier_) {
    const ClakConfig* cfg = ClakIbusRuntime::instance().config();
    int method = cfg ? clak_config_get_method(cfg) : CLAK_METHOD_TELEX;
    rust_session_ = clak_session_new(method);
    syncConfig();

    prop_list_ = ibus_prop_list_new();
    g_object_ref_sink(prop_list_);

    IBusText* vi_label = ibus_text_new_from_string("Tiếng Việt");
    prop_vi_ = ibus_property_new("clak.toggle_vi", PROP_TYPE_NORMAL, vi_label, "clak-vi", nullptr, TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
    ibus_prop_list_append(prop_list_, prop_vi_);

    IBusText* m_label = ibus_text_new_from_string("Kiểu gõ (Telex)");
    prop_method_ = ibus_property_new("clak.method", PROP_TYPE_NORMAL, m_label, "clak-tray-keyboard", nullptr, TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
    ibus_prop_list_append(prop_list_, prop_method_);

    IBusText* s_label = ibus_text_new_from_string("Cài đặt Clak...");
    prop_settings_ = ibus_property_new("clak.settings", PROP_TYPE_NORMAL, s_label, "clak-tray-settings", nullptr, TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
    ibus_prop_list_append(prop_list_, prop_settings_);
}

ClakIbusSession::~ClakIbusSession() {
    if (ClakIbusRuntime::instance().activeSession() == this) {
        ClakIbusRuntime::instance().setActiveSession(nullptr);
    }
    safety_timer_.reset();
    commit_timer_.reset();
    surr_lag_timer_.reset();
    repeat_handler_.cancel();
    if (prop_list_) {
        g_object_unref(prop_list_);
        prop_list_ = nullptr;
    }
    if (rust_session_) {
        clak_session_free(rust_session_);
        rust_session_ = nullptr;
    }
}

void ClakIbusSession::syncConfig() {
    auto& rt = ClakIbusRuntime::instance();
    const ClakConfig* cfg = rt.config();
    if (cfg && rust_session_ && applied_config_version_ != rt.configVersion()) {
        clak_session_apply_config(rust_session_, cfg);
        applied_config_version_ = rt.configVersion();
    }
}

platform::SurroundingSnapshot ClakIbusSession::currentSurrounding() const {
    if (!(capabilities_ & IBUS_CAP_SURROUNDING_TEXT)) {
        return {};
    }
    if (engine_) {
        IBusText* text = nullptr;
        guint cursor = 0;
        guint anchor = 0;
        ibus_engine_get_surrounding_text(engine_, &text, &cursor, &anchor);
        if (text) {
            platform::SurroundingSnapshot snap;
            const gchar* str = ibus_text_get_text(text);
            snap.text = str ? str : "";
            snap.cursor = cursor;
            snap.anchor = anchor;
            snap.valid = true;
            return snap;
        }
    }
    return cached_surr_;
}

void ClakIbusSession::syncRuntimeQuirks(const std::string& app, const std::string& site) {
    auto q = ClakIbusRuntime::instance().getAppQuirks(app, site);
    verifier_.setRichTextEditor(q.is_rich_text);
    verifier_.setDraftJsEditor(q.is_draftjs);
    verifier_.setCanvasEditor(q.is_canvas);
}

void ClakIbusSession::persistRuntimeQuirks(const std::string& app, const std::string& site) {
    RuntimeAppQuirks q{
        verifier_.isRichTextEditor(),
        verifier_.isDraftJsEditorDirect(),
        verifier_.isCanvasEditor()};
    ClakIbusRuntime::instance().updateAppQuirks(app, site, q);
}

apps::AppProfile* ClakIbusSession::currentProfile() {
    std::string app = editor_context_.appKey();
    std::string site = editor_context_.activeSite();
    syncRuntimeQuirks(app, site);
    const ClakConfig* cfg = ClakIbusRuntime::instance().config();
    int app_mode = cfg ? clak_config_get_app_mode(cfg, app.c_str()) : 0;
    bool is_browser = apps::isBrowserApp(app);
    bool is_url_site = is_browser && (site == "New Tab" || site == "about:blank" || site == "address-bar");
    bool is_url_shape = is_browser && app_mode == 0 && !apps::isMetaSite(site) && !apps::isMetaSite(app) &&
                        ime::EditorContextDetector::looksLikeUrlAutofill(currentSurrounding());
    bool is_address_bar = is_url_site || is_url_shape;
    bool is_draftjs = editor_context_.isDraftJsEditor();
    bool is_terminal = apps::isTerminalApp(app);

    if (!profile_ || profile_app_ != app || profile_site_ != site ||
        profile_is_autofill_ != is_address_bar || profile_is_draftjs_ != is_draftjs ||
        profile_is_terminal_ != is_terminal || profile_app_mode_ != app_mode) {
        profile_ = apps::createAppProfile(app, site, is_address_bar, is_draftjs, is_terminal, app_mode);
        profile_app_ = app;
        profile_site_ = site;
        profile_is_autofill_ = is_address_bar;
        profile_is_draftjs_ = is_draftjs;
        profile_is_terminal_ = is_terminal;
        profile_app_mode_ = app_mode;
    }
    return profile_.get();
}

void ClakIbusSession::doCommitDirect(const std::string& text) {
    if (text.empty() || !engine_) return;
    last_commit_time_us_ = platform::monotonicNowUs();
    IBusText* ibus_text = ibus_text_new_from_string(text.c_str());
    ibus_engine_commit_text(engine_, ibus_text);
}

bool ClakIbusSession::shouldDirectCommitPrintableKey(uint32_t sym, bool has_ctrl_alt, uint64_t now_us) {
    if (has_ctrl_alt || sym < 0x20 || sym >= 0xff00) {
        return false;
    }
    auto* profile = currentProfile();
    if (profile && profile->directCommitPrintableKey()) {
        return true;
    }
    if (last_commit_time_us_ > 0 && now_us >= last_commit_time_us_ && (now_us - last_commit_time_us_) < 50000ULL) {
        return true;
    }
    return false;
}

void ClakIbusSession::forwardBackspacePressRelease(size_t count) {
    if (!engine_ || count == 0) return;
    for (size_t i = 0; i < count; ++i) {
        ibus_engine_forward_key_event(engine_, IBUS_KEY_BackSpace, 14, 0);
        ibus_engine_forward_key_event(engine_, IBUS_KEY_BackSpace, 14, IBUS_RELEASE_MASK);
    }
}

bool ClakIbusSession::scheduleForwardBackspaceFallback(size_t count, const std::string&) {
    repeat_handler_.cancel();
    uint64_t delay_us = std::min<uint64_t>(20000ULL, 8000ULL + count * 2000ULL);
    auto cmds = clak_session_switch_to_forward_fallback(rust_session_, delay_us);
    executeSessionCommands(cmds);
    return true;
}

void ClakIbusSession::replayBufferedKeys(const std::string& initial_batch) {
    key_buffer_.replay(
        initial_batch,
        [this](const platform::KeyEventInfo& k) { return handleKey(k); },
        [this](const std::string& s) { doCommitDirect(s); },
        [this](const platform::KeyEventInfo& k) {
            if (engine_) {
                guint st = 0;
                if (k.shift) st |= IBUS_SHIFT_MASK;
                if (k.ctrl) st |= IBUS_CONTROL_MASK;
                if (k.alt) st |= IBUS_MOD1_MASK;
                if (k.super) st |= IBUS_SUPER_MASK;
                ibus_engine_forward_key_event(engine_, k.sym, k.keycode, st);
            }
        },
        [this]() { return isDeleting(); },
        nullptr);
}

void ClakIbusSession::finishUinputDeletion(uint64_t rtt_us) {
    safety_timer_.reset();
    last_uinput_finish_time_us_ = platform::monotonicNowUs();
    uinput::UinputTool::instance().consume_sentinel_emit_time_us();

    std::string app = editor_context_.appKey();
    std::string site = editor_context_.activeSite();
    auto pgroup = pacing::AdaptivePacingEngine::classify(app, site, is_address_bar_fix_, editor_context_.isDraftJsEditor(), apps::isTerminalApp(app));
    (void)rtt_us;
    pacing_engine_.onTransactionSuccess(pgroup);
    is_address_bar_fix_ = false;
    is_selection_deletion_ = false;

    uint32_t comp_ms = pacing_engine_.commitCompensation(pgroup);
    if (comp_ms > 0) {
        commit_timer_ = makeGlibTimerScheduler()(
            platform::monotonicNowUs() + comp_ms * 1000ULL,
            [this]() {
                commit_timer_.reset();
                executeSessionCommands(clak_session_on_sentinel_received(rust_session_, platform::monotonicNowUs()));
            });
    } else {
        executeSessionCommands(clak_session_on_sentinel_received(rust_session_, platform::monotonicNowUs()));
    }
}

void ClakIbusSession::handleSafetyTimeout() {
    if (!isDeleting()) return;
    uinput::UinputTool::instance().cancel_pending();
    is_address_bar_fix_ = false;
    is_selection_deletion_ = false;
    auto cmds = clak_session_on_timer_fired(rust_session_, CLAK_TIMER_SAFETY, platform::monotonicNowUs());
    executeSessionCommands(cmds);
}

void ClakIbusSession::executeSessionCommands(const ClakSessionCommandList& list) {
    if (!list.commands || list.count == 0) return;
    auto timer_sched = makeGlibTimerScheduler();
    for (size_t i = 0; i < list.count; ++i) {
        const auto& cmd = list.commands[i];
        switch (cmd.cmd_type) {
            case CLAK_CMD_FORWARD_KEY: {
                if (engine_) {
                    if (shouldDirectCommitPrintableKey(cmd.sym, false, platform::monotonicNowUs())) {
                        std::string s = ibusKeyvalToUtf8(cmd.sym);
                        if (!s.empty()) {
                            doCommitDirect(s);
                            break;
                        }
                    }
                    ibus_engine_forward_key_event(engine_, cmd.sym, 0, 0);
                }
                break;
            }
            case CLAK_CMD_COMMIT_STRING: {
                if (cmd.text && cmd.text[0] != '\0') {
                    doCommitDirect(cmd.text);
                }
                break;
            }
            case CLAK_CMD_DELETE_SURROUNDING: {
                if (engine_) {
                    auto surr = currentSurrounding();
                    if (surr.isValid() && surr.cursor < cmd.count) {
                        std::string to_commit;
                        if (i + 1 < list.count && list.commands[i + 1].cmd_type == CLAK_CMD_COMMIT_STRING) {
                            to_commit = list.commands[i + 1].text ? list.commands[i + 1].text : "";
                        }
                        scheduleForwardBackspaceFallback(cmd.count, to_commit);
                    } else {
                        if (surr.isValid() && surr.cursor >= cmd.count) {
                            std::string wordBefore = utils::extractWordBeforeCursor(surr.text, surr.cursor);
                            std::string expectedCommit;
                            if (i + 1 < list.count && list.commands[i + 1].cmd_type == CLAK_CMD_COMMIT_STRING) {
                                expectedCommit = list.commands[i + 1].text ? list.commands[i + 1].text : "";
                            }
                            verifier_.setExpectation(wordBefore, cmd.count, expectedCommit);
                        }
                        ibus_engine_delete_surrounding_text(engine_, cmd.offset, cmd.count);
                    }
                }
                break;
            }
            case CLAK_CMD_EMIT_UINPUT_BACKSPACE: {
                if (!uinput::UinputTool::instance().send_backspace(
                        cmd.count, cmd.post_delay_ms, cmd.pre_delay_ms, cmd.gap_ms, cmd.hold_us)) {
                    uint64_t delay_us = std::min<uint64_t>(20000ULL, 8000ULL + cmd.count * 2000ULL);
                    executeSessionCommands(clak_session_switch_to_forward_fallback(rust_session_, delay_us));
                    return;
                }
                word_used_uinput_ = true;
                break;
            }
            case CLAK_CMD_START_TIMER: {
                uint64_t fire_us = platform::monotonicNowUs() + cmd.delay_us;
                if (cmd.timer_id == CLAK_TIMER_SAFETY) {
                    safety_timer_ = timer_sched(fire_us, [this]() {
                        safety_timer_.reset();
                        if (isDeleting()) handleSafetyTimeout();
                    });
                } else if (cmd.timer_id == CLAK_TIMER_COMMIT) {
                    commit_timer_ = timer_sched(fire_us, [this]() {
                        commit_timer_.reset();
                        executeSessionCommands(clak_session_on_timer_fired(
                            rust_session_, CLAK_TIMER_COMMIT, platform::monotonicNowUs()));
                    });
                }
                break;
            }
            case CLAK_CMD_CANCEL_TIMER: {
                if (cmd.timer_id == CLAK_TIMER_SAFETY) safety_timer_.reset();
                else if (cmd.timer_id == CLAK_TIMER_COMMIT) commit_timer_.reset();
                break;
            }
            case CLAK_CMD_FORWARD_BACKSPACE: {
                forwardBackspacePressRelease(cmd.count);
                break;
            }
            case CLAK_CMD_START_CUSTOM_DELETION: {
                if (currentProfile()) {
                    currentProfile()->startCustomDeletion(
                        timer_sched,
                        [this](uint32_t sym, uint32_t keycode, bool is_release) {
                            if (engine_) {
                                ibus_engine_forward_key_event(engine_, sym, keycode, is_release ? IBUS_RELEASE_MASK : 0);
                            }
                        },
                        cmd.count,
                        cmd.text ? cmd.text : "",
                        [this](const std::string& str) { doCommitDirect(str); },
                        [this]() {
                            executeSessionCommands(clak_session_on_sentinel_received(
                                rust_session_, platform::monotonicNowUs()));
                        });
                }
                break;
            }
        }
    }
}

bool ClakIbusSession::handleKey(const platform::KeyEventInfo& key) {
    if (!rust_session_ || !engine_) return false;
    syncConfig();

    std::string app = editor_context_.appKey();
    std::string site = editor_context_.activeSite();
    if (!ClakIbusRuntime::instance().isAppEnabled(app)) {
        reset(true);
        return false;
    }

    bool has_ctrl_alt = key.hasCtrlAlt();
    uint32_t sym = key.sym;
    if (sym == 0) return false;

    uint64_t now_us = platform::monotonicNowUs();
    if (last_key_time_us_ > 0 && now_us >= last_key_time_us_) {
        last_key_interval_us_ = now_us - last_key_time_us_;
    }
    last_key_time_us_ = now_us;

    modal_handler_.updateStatus(app);
    if (modal_handler_.handleKey(key, [this]() { reset(); })) {
        return false;
    }

    auto surr = currentSurrounding();
    if (sym == platform::kSymBackSpace && surr.isValid()) {
        if (surr.cursor == 0 || surr.cursor != surr.anchor) {
            reset(true);
            return false;
        }
    }

    bool valid_surr = surr.isValid() && surr.cursor <= surr.text.size() &&
                      !verifier_.isCanvasEditor() && !verifier_.isRichTextEditor();
    bool is_draftjs = editor_context_.isDraftJsEditor();
    bool use_surrounding = currentProfile()->allowsSurroundingText() && valid_surr && !is_draftjs;

    if (verifier_.isPending() && use_surrounding && !editor_context_.isGecko() && !currentProfile()->preventsUinput()) {
        std::string actualWord = utils::extractWordBeforeCursor(surr.text, surr.cursor);
        if (actualWord == verifier_.preWord() &&
            (now_us - last_commit_time_us_ < 60000) &&
            !is_surr_lag_replaying_ &&
            surr_lag_retries_ < 4) {
            key_buffer_.push(key);
            surr_lag_retries_++;
            uint64_t elapsed_us = (now_us >= last_commit_time_us_) ? (now_us - last_commit_time_us_) : 0;
            uint64_t delay_us = (elapsed_us < 10000) ? (10000 - elapsed_us) : 4000;
            surr_lag_timer_ = makeGlibTimerScheduler()(now_us + delay_us, [this]() {
                surr_lag_timer_.reset();
                is_surr_lag_replaying_ = true;
                replayBufferedKeys();
                is_surr_lag_replaying_ = false;
            });
            return true;
        }
        surr_lag_retries_ = 0;
        verifier_.verify(surr);
        persistRuntimeQuirks(app, site);
        is_draftjs = editor_context_.isDraftJsEditor();
        use_surrounding = currentProfile()->allowsSurroundingText() && valid_surr && !verifier_.isRichTextEditor() && !is_draftjs;
    } else if (verifier_.isPending()) {
        verifier_.clearPending();
        surr_lag_retries_ = 0;
    }

    const char* surr_text = nullptr;
    size_t cursor = 0;
    size_t anchor = 0;
    if (valid_surr) {
        surr_text = surr.text.c_str();
        caret_tracker_.resolveEffectiveOffsets(surr, cursor, anchor);
    } else {
        caret_tracker_.reset();
    }

    bool is_browser = apps::isBrowserApp(app);
    bool is_address_bar = (currentProfile() && currentProfile()->name() == "address-bar") ||
                          (is_browser && (site == "New Tab" || site == "about:blank" || site == "address-bar"));

    int32_t deletion_mode = CLAK_DELETION_SURROUNDING;
    if (currentProfile()->erasesWithCommittedDel()) {
        deletion_mode = CLAK_DELETION_COMMITTED_DEL;
    } else if (is_browser && sym == platform::kSymBackSpace) {
        deletion_mode = CLAK_DELETION_FORWARD_BS;
    } else if (is_address_bar || currentProfile()->forcesUinput() || !use_surrounding) {
        deletion_mode = currentProfile()->preventsUinput() ? CLAK_DELETION_FORWARD_BS : CLAK_DELETION_UINPUT;
    }

    bool is_terminal = apps::isTerminalApp(app);
    auto pgroup = pacing::AdaptivePacingEngine::classify(app, site, is_address_bar, is_draftjs, is_terminal);
    apps::UinputPacing pacing = currentProfile()->uinputPacing();
    const ClakConfig* cfg = ClakIbusRuntime::instance().config();
    if (!cfg || clak_config_get_adaptive_pacing(cfg)) {
        pacing = pacing_engine_.uinputPacing(pgroup, last_key_interval_us_);
    }
    if (is_address_bar || (is_browser && sym == platform::kSymBackSpace)) {
        pacing = {config::kAddressBarPostDelayMs, (is_browser && sym == platform::kSymBackSpace) ? 4u : 2u};
    }

    uint32_t pre_delay = pacing_engine_.calculatePreDelay(pgroup, last_commit_time_us_, now_us);
    uint64_t safety_timeout_us = (deletion_mode == CLAK_DELETION_FORWARD_BS) ? 20000ULL : config::kSafetyTimeoutUs;
    is_address_bar_fix_ = is_address_bar;

    auto cmds = clak_session_process_key(
        rust_session_,
        sym,
        key.utf8.c_str(),
        has_ctrl_alt,
        surr_text,
        cursor,
        anchor,
        deletion_mode,
        0,
        pacing.post_delay_ms,
        pre_delay,
        pacing.gap_ms,
        pacing.hold_us,
        safety_timeout_us,
        now_us);

    if (cmds.count == 1 && cmds.commands[0].cmd_type == CLAK_CMD_FORWARD_KEY) {
        verifier_.clearPending();
        if (shouldDirectCommitPrintableKey(sym, has_ctrl_alt, now_us) && !key.utf8.empty()) {
            doCommitDirect(key.utf8);
            return true;
        }
        return false;
    }

    if (cmds.count == 0) {
        return false;
    }

    executeSessionCommands(cmds);
    return true;
}

gboolean ClakIbusSession::processKeyEvent(guint keyval, guint keycode, guint state) {
    if ((state & IBUS_RELEASE_MASK) != 0) {
        if (repeat_handler_.heldKey().sym != 0) {
            repeat_handler_.cancel();
        }
        return FALSE;
    }
    syncConfig();

    if (!isValidKeyval(keyval) || isModifierKeyval(keyval)) {
        repeat_handler_.cancel();
        return FALSE;
    }

    platform::KeyEventInfo key = toKeyInfo(keyval, keycode, state);
    std::string app = editor_context_.appKey();
    if (!ClakIbusRuntime::instance().isAppEnabled(app)) {
        reset(true);
        return FALSE;
    }

    bool has_ctrl_alt = key.hasCtrlAlt();
    bool is_cursor_move = isCursorMoveKeyval(keyval);
    bool is_plain_tab = (keyval == platform::kSymTab || keyval == platform::kSymKpTab) && !has_ctrl_alt && !key.shift;
    bool is_special_nav = keyval == platform::kSymEscape ||
                          keyval == platform::kSymDelete || keyval == platform::kSymKpDelete ||
                          keyval == platform::kSymIsoLeftTab ||
                          ((keyval == platform::kSymTab || keyval == platform::kSymKpTab) && !is_plain_tab);

    bool is_clean_bs = (keyval == platform::kSymBackSpace) && !has_ctrl_alt && !key.shift;
    if (!isDeleting() && is_clean_bs && in_flight_sentinel_count_ > 0 &&
        platform::monotonicNowUs() <= sentinel_grace_until_us_) {
        in_flight_sentinel_count_--;
        return TRUE;
    }
    if (isDeleting() && expectedBackspaces() > 0 && is_clean_bs) {
        if (!clak_session_on_backspace_received(rust_session_)) {
            return FALSE;
        }
        uint64_t t0 = uinput::UinputTool::instance().consume_sentinel_emit_time_us();
        uint64_t rtt_us = 0;
        if (t0 > 0) {
            uint64_t t1 = uinput::monotonic_now_us();
            if (t1 >= t0) rtt_us = t1 - t0;
        }
        finishUinputDeletion(rtt_us);
        return TRUE;
    }

    caret_tracker_.onKeyEvent(keyval, is_cursor_move, key.shift, has_ctrl_alt, is_special_nav, currentSurrounding());

    if (has_ctrl_alt || is_cursor_move || is_special_nav) {
        repeat_handler_.cancel();
        if (currentProfile()) currentProfile()->cancelCustomDeletion();
        if (isDeleting()) {
            safety_timer_.reset();
            commit_timer_.reset();
            size_t exp = expectedBackspaces();
            size_t cur = currentBackspaceCount();
            if (exp > cur) {
                in_flight_sentinel_count_ = exp - cur;
                sentinel_grace_until_us_ = platform::monotonicNowUs() + 500000;
            }
            is_address_bar_fix_ = false;
            is_selection_deletion_ = false;
            uinput::UinputTool::instance().cancel_pending();
            clak_session_reset(rust_session_, false);
        }
        reset(false);
        return FALSE;
    }

    if (isDeleting() || (surr_lag_timer_ && !is_surr_lag_replaying_)) {
        repeat_handler_.cancel();
        if (surr_lag_timer_ && !is_surr_lag_replaying_) {
            key_buffer_.push(key);
            return TRUE;
        }
        auto cmds = clak_session_process_key(
            rust_session_, keyval, key.utf8.c_str(), has_ctrl_alt,
            nullptr, 0, 0, CLAK_DELETION_UINPUT, 0, 0, 0, 0, 0, 0, platform::monotonicNowUs());
        executeSessionCommands(cmds);
        return TRUE;
    }

    repeat_handler_.cancel();
    if (handleKey(key)) {
        if (keyval >= 0x20 && keyval < 0xff00 && !has_ctrl_alt && keyval != platform::kSymBackSpace) {
            repeat_handler_.arm(
                makeGlibTimerScheduler(),
                key,
                [this](const platform::KeyEventInfo& k) {
                    if (isDeleting()) {
                        repeat_handler_.defer(10000);
                        return;
                    }
                    if (!handleKey(k) && !k.utf8.empty()) {
                        doCommitDirect(k.utf8);
                    }
                });
        }
        return TRUE;
    }

    return FALSE;
}

void ClakIbusSession::focusIn() {
    ClakIbusRuntime::instance().setActiveSession(this);
    if (engine_ && prop_list_) {
        ibus_engine_register_properties(engine_, prop_list_);
    }
    syncProperties();
}

void ClakIbusSession::focusOut() {
    reset(false);
}

void ClakIbusSession::reset(bool force) {
    if (isDeleting()) return;
    repeat_handler_.cancel();
    safety_timer_.reset();
    commit_timer_.reset();
    surr_lag_timer_.reset();
    is_surr_lag_replaying_ = false;
    surr_lag_retries_ = 0;
    caret_tracker_.reset();
    verifier_.reset(force);
    editor_context_.reset();
    if (rust_session_) {
        clak_session_reset(rust_session_, force);
    }
}

void ClakIbusSession::enable() {
    ClakIbusRuntime::instance().setActiveSession(this);
    if (engine_ && prop_list_) {
        ibus_engine_register_properties(engine_, prop_list_);
    }
    syncProperties();
}

void ClakIbusSession::disable() {
    reset(true);
}

void ClakIbusSession::setCapabilities(guint caps) {
    capabilities_ = caps;
    if ((caps & IBUS_CAP_SURROUNDING_TEXT) != 0 && engine_) {
        ibus_engine_get_surrounding_text(engine_, nullptr, nullptr, nullptr);
    }
}

void ClakIbusSession::setSurroundingText(IBusText* text, guint cursor_pos, guint anchor_pos) {
    if (text) {
        const gchar* str = ibus_text_get_text(text);
        cached_surr_.text = str ? str : "";
        cached_surr_.cursor = cursor_pos;
        cached_surr_.anchor = anchor_pos;
        cached_surr_.valid = true;
    } else {
        cached_surr_ = {};
    }
}

void ClakIbusSession::propertyActivate(const gchar* prop_name, guint) {
    if (!prop_name) return;
    std::string name(prop_name);
    if (name == "clak.toggle_vi") {
        ClakIbusRuntime::instance().toggleAppEnabled(editor_context_.appKey());
        reset(true);
    } else if (name == "clak.method") {
        ClakIbusRuntime::instance().mutateAndSaveConfig([](ClakConfig* cfg) {
            int cur = clak_config_get_method(cfg);
            clak_config_set_method(cfg, (cur + 1) % kMethodCount);
        });
    } else if (name == "clak.settings") {
        const char* home = std::getenv("HOME");
        std::string local_bin = home ? std::string(home) + "/.local/bin/clak-gui" : "";
        if (!local_bin.empty() && access(local_bin.c_str(), X_OK) == 0) {
            g_spawn_command_line_async(local_bin.c_str(), nullptr);
        } else {
            g_spawn_command_line_async("clak-gui", nullptr);
        }
    }
}

void ClakIbusSession::syncProperties() {
    if (!engine_) return;
    auto& rt = ClakIbusRuntime::instance();
    bool vi_on = rt.isAppEnabled(editor_context_.appKey());
    if (prop_vi_) {
        ibus_property_set_label(prop_vi_, ibus_text_new_from_string(vi_on ? "Tiếng Việt (VI)" : "Tiếng Anh (EN)"));
        ibus_property_set_symbol(prop_vi_, ibus_text_new_from_string(vi_on ? "VI" : "EN"));
        ibus_property_set_icon(prop_vi_, vi_on ? "clak-vi" : "clak-en");
        ibus_engine_update_property(engine_, prop_vi_);
    }
    if (prop_method_) {
        int m = rt.config() ? clak_config_get_method(rt.config()) : 0;
        if (m < 0 || m >= kMethodCount) m = 0;
        std::string label = std::string("Kiểu gõ (") + kMethodNames[m] + ")";
        ibus_property_set_label(prop_method_, ibus_text_new_from_string(label.c_str()));
        ibus_engine_update_property(engine_, prop_method_);
    }
}

} // namespace ibus_fe
} // namespace clak

// --- GObject IBusEngine subclass ---

typedef struct _ClakIBusEngine ClakIBusEngine;
typedef struct _ClakIBusEngineClass ClakIBusEngineClass;

struct _ClakIBusEngine {
    IBusEngine parent;
    clak::ibus_fe::ClakIbusSession* session;
};

struct _ClakIBusEngineClass {
    IBusEngineClass parent;
};

G_DEFINE_TYPE(ClakIBusEngine, clak_ibus_engine, IBUS_TYPE_ENGINE)

static void clak_ibus_engine_init(ClakIBusEngine* self) {
    self->session = new clak::ibus_fe::ClakIbusSession(IBUS_ENGINE(self));
}

static void clak_ibus_engine_destroy(IBusObject* obj) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(obj);
    if (self->session) {
        delete self->session;
        self->session = nullptr;
    }
    IBUS_OBJECT_CLASS(clak_ibus_engine_parent_class)->destroy(obj);
}

static gboolean clak_ibus_process_key_event(IBusEngine* engine, guint keyval, guint keycode, guint state) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    return self->session ? self->session->processKeyEvent(keyval, keycode, state) : FALSE;
}

static void clak_ibus_focus_in(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->focusIn();
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->focus_in(engine);
}

static void clak_ibus_focus_out(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->focusOut();
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->focus_out(engine);
}

static void clak_ibus_reset(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->reset(false);
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->reset(engine);
}

static void clak_ibus_enable(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->enable();
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->enable(engine);
}

static void clak_ibus_disable(IBusEngine* engine) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->disable();
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->disable(engine);
}

static void clak_ibus_set_capabilities(IBusEngine* engine, guint caps) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->setCapabilities(caps);
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->set_capabilities(engine, caps);
}

static void clak_ibus_set_surrounding_text(IBusEngine* engine, IBusText* text, guint cursor_pos, guint anchor_pos) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->setSurroundingText(text, cursor_pos, anchor_pos);
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->set_surrounding_text(engine, text, cursor_pos, anchor_pos);
}

static void clak_ibus_property_activate(IBusEngine* engine, const gchar* prop_name, guint prop_state) {
    auto* self = reinterpret_cast<ClakIBusEngine*>(engine);
    if (self->session) self->session->propertyActivate(prop_name, prop_state);
    IBUS_ENGINE_CLASS(clak_ibus_engine_parent_class)->property_activate(engine, prop_name, prop_state);
}

static void clak_ibus_engine_class_init(ClakIBusEngineClass* klass) {
    IBusObjectClass* obj_class = IBUS_OBJECT_CLASS(klass);
    obj_class->destroy = clak_ibus_engine_destroy;

    IBusEngineClass* engine_class = IBUS_ENGINE_CLASS(klass);
    engine_class->process_key_event = clak_ibus_process_key_event;
    engine_class->focus_in = clak_ibus_focus_in;
    engine_class->focus_out = clak_ibus_focus_out;
    engine_class->reset = clak_ibus_reset;
    engine_class->enable = clak_ibus_enable;
    engine_class->disable = clak_ibus_disable;
    engine_class->set_capabilities = clak_ibus_set_capabilities;
    engine_class->set_surrounding_text = clak_ibus_set_surrounding_text;
    engine_class->property_activate = clak_ibus_property_activate;
}
