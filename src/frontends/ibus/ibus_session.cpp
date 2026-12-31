#include "ibus_engine.h"
#include "ibus_bridge.h"
#include "ibus_runtime.h"
#include "apps/browser.h"
#include "apps/sites.h"
#include "apps/terminal.h"
#include "config/config.h"
#include "platform/uinput.h"
#include "platform/log.h"
#include "platform/text_utils.h"
#include "platform/window_info.h"

#include <unistd.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace clak {
namespace ibus_fe {

namespace {

constexpr const char* kMethodNames[] = {"Telex", "VNI", "VIQR", "TeipVNI"};
constexpr int kMethodCount = 4;

#if IBUS_CHECK_VERSION(1, 5, 34)
constexpr guint kHiddenTextHint = IBUS_INPUT_HINT_HIDDEN_TEXT;
#else
// A binary built with older headers can still receive this bit from a newer IBus daemon.
constexpr guint kHiddenTextHint = 1u << 12;
#endif

bool isGnomeWayland() {
    static const bool enabled = [] {
        if (g_strcmp0(g_getenv("XDG_SESSION_TYPE"), "wayland") != 0) return false;
        const auto* desktops = g_getenv("XDG_CURRENT_DESKTOP");
        if (!desktops) return false;
        g_auto(GStrv) names = g_strsplit(desktops, ":", -1);
        for (auto name = names; *name; ++name) {
            if (g_ascii_strcasecmp(*name, "GNOME") == 0) return true;
        }
        return false;
    }();
    return enabled;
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

} // namespace

// --- ClakIbusSession ---

ClakIbusSession::ClakIbusSession(IBusEngine* engine)
    : engine_(engine),
      editor_context_(
          [this]() {
              ime::InputContextMeta meta;
              meta.is_terminal = (capabilities_ & IBUS_CAP_SURROUNDING_TEXT) == 0 &&
                                 apps::isTerminalApp(platform::getActiveWindow().win_class);
              return meta;
          },
          verifier_) {
    const ClakConfig* cfg = ClakIbusRuntime::instance().config();
    int method = cfg ? clak_config_get_method(cfg) : CLAK_METHOD_TELEX;
    rust_session_ = clak_session_new(method);
    syncConfig();

    prop_list_ = ibus_prop_list_new();
    g_object_ref_sink(prop_list_);

    IBusText* vi_label = ibus_text_new_from_string("Tiếng Việt (VI)");
    IBusText* vi_symbol = ibus_text_new_from_string("VI");
    // gnome shell tracks the "InputMode" key to update the top-bar indicator dynamically
    prop_vi_ = ibus_property_new("InputMode", PROP_TYPE_NORMAL, vi_label, "clak-vi", nullptr, TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
    ibus_property_set_symbol(prop_vi_, vi_symbol);
    ibus_prop_list_append(prop_list_, prop_vi_);

    IBusText* m_label = ibus_text_new_from_string("Kiểu gõ (Telex)");
    prop_method_ = ibus_property_new("clak.method", PROP_TYPE_NORMAL, m_label, "clak-tray-keyboard", nullptr, TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
    ibus_prop_list_append(prop_list_, prop_method_);

    IBusText* sp_label = ibus_text_new_from_string("Chính tả");
    prop_spelling_ = ibus_property_new("clak.spelling", PROP_TYPE_TOGGLE, sp_label, "clak-tray-spelling-on", nullptr, TRUE, TRUE, PROP_STATE_CHECKED, nullptr);
    ibus_prop_list_append(prop_list_, prop_spelling_);

    IBusText* ac_label = ibus_text_new_from_string("Tự sửa");
    prop_autocorrect_ = ibus_property_new("clak.autocorrect", PROP_TYPE_TOGGLE, ac_label, "clak-tray-autocorrect-on", nullptr, TRUE, TRUE, PROP_STATE_CHECKED, nullptr);
    ibus_prop_list_append(prop_list_, prop_autocorrect_);

    IBusText* s_label = ibus_text_new_from_string("Cài đặt Clak...");
    prop_settings_ = ibus_property_new("clak.settings", PROP_TYPE_NORMAL, s_label, "clak-tray-settings", nullptr, TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
    ibus_prop_list_append(prop_list_, prop_settings_);
}

ClakIbusSession::~ClakIbusSession() {
    if (uinput_active_) {
        uinput::UinputTool::instance().cancel_pending();
    }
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
}

void ClakIbusSession::persistRuntimeQuirks(const std::string& app, const std::string& site) {
    RuntimeAppQuirks q{
        verifier_.isRichTextEditor(),
        verifier_.isDraftJsEditorDirect()};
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
    utils::clakLog("[IBus] ack rtt_us=" + std::to_string(rtt_us));
    pacing_engine_.observeAck(uinput_group_, rtt_us, last_uinput_finish_time_us_);

    uint32_t comp_ms = pacing_engine_.isEnabled() ? pacing_engine_.commitCompensation(uinput_group_) : 0;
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

void ClakIbusSession::abortUinputDeletion(bool replay_keys) {
    pacing_engine_.resetEditor();
    auto& device = uinput::UinputTool::instance();
    const size_t emitted = device.cancel_pending();
    const size_t received = currentBackspaceCount();
    if (emitted > received) {
        in_flight_sentinel_count_ = emitted - received;
        sentinel_grace_until_us_ = platform::monotonicNowUs() + 50000;
    }
    device.consume_sentinel_emit_time_us();
    uinput_active_ = false;
    word_used_uinput_ = false;
    safety_timer_.reset();
    commit_timer_.reset();
    surr_lag_timer_.reset();
    surr_lag_retries_ = 0;
    is_surr_lag_replaying_ = false;
    verifier_.clearPending();
    caret_tracker_.reset();
    repeat_handler_.cancel();
    executeSessionCommands(clak_session_abort_deletion(rust_session_, replay_keys));
}

void ClakIbusSession::handleSafetyTimeout(uint64_t deadline_us) {
    const uint64_t now_us = platform::monotonicNowUs();
    utils::clakLog("[IBus] timeout echoes=" + std::to_string(currentBackspaceCount()) +
                   "/" + std::to_string(expectedBackspaces()));
    pacing_engine_.observeTimerDrift(uinput_group_, deadline_us, now_us);
    pacing_engine_.onIncident(uinput_group_, pacing::IncidentType::PacingStarvation, now_us);
    abortUinputDeletion(true);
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
                const size_t window = pacing_engine_.beginBurst(
                    uinput_group_, cmd.count, cmd.pre_delay_ms, cmd.post_delay_ms,
                    cmd.gap_ms, cmd.hold_us, platform::monotonicNowUs());
                if (!uinput::UinputTool::instance().send_backspace(
                        cmd.count, cmd.post_delay_ms, cmd.pre_delay_ms, cmd.gap_ms, cmd.hold_us, window)) {
                    pacing_engine_.resetEditor();
                    uint64_t delay_us = std::min<uint64_t>(20000ULL, 8000ULL + cmd.count * 2000ULL);
                    executeSessionCommands(clak_session_switch_to_forward_fallback(rust_session_, delay_us));
                    return;
                }
                uinput_active_ = true;
                word_used_uinput_ = true;
                break;
            }
            case CLAK_CMD_START_TIMER: {
                const auto delay = cmd.timer_id == CLAK_TIMER_SAFETY
                    ? pacing_engine_.burstTimeout(cmd.delay_us) : cmd.delay_us;
                uint64_t fire_us = platform::monotonicNowUs() + delay;
                if (cmd.timer_id == CLAK_TIMER_SAFETY) {
                    safety_timer_ = timer_sched(fire_us, [this, fire_us]() {
                        safety_timer_.reset();
                        if (isDeleting()) handleSafetyTimeout(fire_us);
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
                if (cmd.timer_id == CLAK_TIMER_SAFETY) {
                    if (uinput_active_ && safety_timer_) uinput::UinputTool::instance().cancel_pending();
                    uinput_active_ = false;
                    safety_timer_.reset();
                }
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

    auto* profile = currentProfile();

    bool is_draftjs = editor_context_.isDraftJsEditor();
    guint purpose = 0, hints = 0;
    const bool gnome = isGnomeWayland() && engine_;
    if (gnome) ibus_engine_get_content_type(engine_, &purpose, &hints);
    const bool private_field = purpose == IBUS_INPUT_PURPOSE_PASSWORD || purpose == IBUS_INPUT_PURPOSE_PIN ||
                               (hints & (IBUS_INPUT_HINT_PRIVATE | kHiddenTextHint));
    // GNOME Shell supplies a single input context for native Wayland clients.
    // Empty lines can be placeholders in Chromium editors, not the typed word.
    const bool shell_context = gnome && (capabilities_ & IBUS_CAP_FOCUS) &&
        !(capabilities_ & (IBUS_CAP_PROPERTY | IBUS_CAP_AUXILIARY_TEXT | IBUS_CAP_LOOKUP_TABLE));
    const bool placeholder = shell_context && surr.isValid() && surr.cursor == surr.anchor &&
        (surr.text.empty() || surr.text == "\n" || surr.text == "\n\n");
    // Opt-in for the GNOME session where Shell hides Ardia's identity.
    // Only a newly typed letter may own a hidden completion.
    const bool shell_trial = shell_context && !private_field && profile_app_mode_ == 0 &&
        purpose == IBUS_INPUT_PURPOSE_FREE_FORM && !has_ctrl_alt &&
        g_strcmp0(g_getenv("CLAK_IBUS_ARDIA_TRIAL"), "1") == 0 &&
        profile->allowsSurroundingText() && !profile->hasCustomDeletion() &&
        !profile->preventsUinput() && !profile->erasesWithCommittedDel() &&
        (app == "ardia" || profile->name() == "Chromium-SurroundingText");
    const bool shell_editor = shell_trial && surr.isValid() && surr.cursor == surr.anchor;
    const bool valid_surr = surr.isValid() && !shell_editor && !placeholder && surr.cursor <= utils::utf8CharCount(surr.text) &&
                            !verifier_.isRichTextEditor();
    const bool gnome_candidate = gnome && !private_field && valid_surr && profile_app_mode_ == 0 &&
        profile->allowsSurroundingText() && !profile->preventsUinput() &&
        !profile->hasCustomDeletion() && !has_ctrl_alt && surr.cursor > 0 &&
        surr.cursor == surr.anchor && !ime::EditorContextDetector::looksLikeUrlAutofill(surr);
    bool use_surrounding = profile->allowsSurroundingText() && valid_surr && !is_draftjs;

    if (verifier_.isPending() && (use_surrounding || gnome_candidate) && !editor_context_.isGecko() && !currentProfile()->preventsUinput()) {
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
    bool is_address_bar = purpose == IBUS_INPUT_PURPOSE_URL || profile_is_autofill_ ||
                          (is_browser && (site == "New Tab" || site == "about:blank" || site == "address-bar"));

    int32_t deletion_mode = CLAK_DELETION_SURROUNDING;
    if (currentProfile()->erasesWithCommittedDel()) {
        deletion_mode = CLAK_DELETION_COMMITTED_DEL;
    } else if (is_browser && sym == platform::kSymBackSpace) {
        deletion_mode = CLAK_DELETION_FORWARD_BS;
    } else if (is_address_bar || currentProfile()->forcesUinput() || !use_surrounding) {
        deletion_mode = currentProfile()->preventsUinput() ? CLAK_DELETION_FORWARD_BS : CLAK_DELETION_UINPUT;
    }

    // Some native rich editors drop injected backspace echoes. Keep the
    // whole word on IBus rather than retrying a partially delivered edit.
    if (shell_editor && deletion_mode == CLAK_DELETION_UINPUT) {
        deletion_mode = CLAK_DELETION_FORWARD_BS;
    }

    // GNOME Shell passes the adjacent IBus calls to Mutter, which can batch
    // them into one text-input-v3 done. Never use inferred caret positions.
    if ((deletion_mode == CLAK_DELETION_UINPUT ||
         (shell_context && deletion_mode == CLAK_DELETION_SURROUNDING)) && gnome_candidate &&
        !verifier_.isRichTextEditor() && cursor == surr.cursor && anchor == surr.anchor &&
        (!is_address_bar || cursor == utils::utf8CharCount(surr.text))) {
        deletion_mode = CLAK_DELETION_MATCHED_SURROUNDING;
    }

    bool is_terminal = apps::isTerminalApp(app);
    auto pgroup = pacing::AdaptivePacingEngine::classify(app, site, is_address_bar, is_draftjs, is_terminal);
    apps::UinputPacing pacing = currentProfile()->uinputPacing();
    const ClakConfig* cfg = ClakIbusRuntime::instance().config();
    const bool adaptive_enabled = !cfg || clak_config_get_adaptive_pacing(cfg);
    pacing_engine_.setEnabled(adaptive_enabled);
    pacing_engine_.setCustomMode(cfg && clak_config_get_pacing_preset(cfg) == 3);
    const bool readable_edit = adaptive_enabled &&
        (deletion_mode == CLAK_DELETION_UINPUT || deletion_mode == CLAK_DELETION_MATCHED_SURROUNDING) &&
        !is_address_bar && surr.isValid() && surr.cursor == surr.anchor &&
        currentProfile()->allowsSurroundingText() && !ime::EditorContextDetector::looksLikeUrlAutofill(surr);
    if (!readable_edit) pacing_engine_.resetEditor();
    if (adaptive_enabled) {
        pacing = readable_edit
            ? pacing_engine_.editorPacing(pgroup, surr.text, surr.cursor, now_us)
            : pacing_engine_.uinputPacing(pgroup);
    }
    if (is_browser && sym == platform::kSymBackSpace) {
        pacing = {config::kAddressBarPostDelayMs, 4};
    } else if (is_address_bar) {
        const auto learned = pacing;
        pacing = {config::kAddressBarPostDelayMs, 2};
        if (adaptive_enabled) {
            const auto limits = pacing_engine_.metrics(pgroup);
            pacing.post_delay_ms = std::max(pacing.post_delay_ms, learned.post_delay_ms);
            if (learned.gap_ms > limits.floor_gap_ms) {
                pacing.gap_ms += learned.gap_ms - limits.floor_gap_ms;
            }
            pacing.hold_us = learned.hold_us;
        }
    }

    const bool opaque_input = shell_context && !private_field && !valid_surr && profile_app_mode_ == 0 &&
        !is_terminal && !has_ctrl_alt && currentProfile()->allowsSurroundingText() &&
        !currentProfile()->hasCustomDeletion() && !currentProfile()->preventsUinput();
    const bool word_letter = sym < 128 && g_ascii_isalpha(sym);
    const bool clear_completion = shell_trial && opaque_input && !surr.isValid() &&
        word_letter && committed_letter_ && deletion_mode == CLAK_DELETION_UINPUT;
    committed_letter_ = false;
    if (opaque_input) {
        pacing.post_delay_ms = std::max(pacing.post_delay_ms, config::kDraftJsPostDelayMs);
    }
    uint32_t pre_delay = pacing_engine_.calculatePreDelay(pgroup, last_commit_time_us_, now_us);
    if (clear_completion) {
        pre_delay = std::max(pre_delay, 10u);
        pacing.gap_ms = std::max(pacing.gap_ms, 3u);
        pacing.post_delay_ms = std::max(pacing.post_delay_ms, config::kAddressBarPostDelayMs);
    }
    uint64_t safety_timeout_us = (deletion_mode == CLAK_DELETION_FORWARD_BS) ? 20000ULL : config::kSafetyTimeoutUs;

    auto cmds = clak_session_process_key(
        rust_session_,
        sym,
        key.utf8.c_str(),
        has_ctrl_alt,
        surr_text,
        cursor,
        anchor,
        deletion_mode,
        clear_completion ? 1 : 0,
        pacing.post_delay_ms,
        pre_delay,
        pacing.gap_ms,
        pacing.hold_us,
        safety_timeout_us,
        now_us);

    if (cmds.count == 1 && cmds.commands[0].cmd_type == CLAK_CMD_FORWARD_KEY) {
        verifier_.clearPending();
        const bool direct_letter = opaque_input && word_letter;
        if ((direct_letter || shouldDirectCommitPrintableKey(sym, has_ctrl_alt, now_us)) && !key.utf8.empty()) {
            committed_letter_ = direct_letter && shell_trial && !surr.isValid();
            doCommitDirect(key.utf8);
            return true;
        }
        return false;
    }

    if (cmds.count == 0) {
        return false;
    }

    // A real space replaces the inline selection or appends one character.
    // Include that character in the same deletion burst, never in a retry.
    if (clear_completion && cmds.commands[0].cmd_type == CLAK_CMD_EMIT_UINPUT_BACKSPACE) {
        doCommitDirect(" ");
    }
    if (deletion_mode == CLAK_DELETION_MATCHED_SURROUNDING &&
        cmds.commands[0].cmd_type == CLAK_CMD_DELETE_SURROUNDING) {
        pacing_engine_.resetEditor();
    } else if (readable_edit) {
        for (size_t i = 0; i < cmds.count; ++i) {
            const auto& cmd = cmds.commands[i];
            if (cmd.cmd_type == CLAK_CMD_EMIT_UINPUT_BACKSPACE && cmd.count > 1) {
                const char* pending = clak_session_pending_commit(rust_session_);
                pacing_engine_.expectEdit(surr.text, surr.cursor, cmd.count - 1, pending ? pending : "", now_us);
            }
        }
    }
    if (!private_field && utils::isLogEnabled()) {
        const auto& first = cmds.commands[0];
        const char* layer = first.cmd_type == CLAK_CMD_DELETE_SURROUNDING ?
            (deletion_mode == CLAK_DELETION_MATCHED_SURROUNDING ? "gnome-surrounding" : "surrounding") :
            first.cmd_type == CLAK_CMD_EMIT_UINPUT_BACKSPACE ? "uinput" :
            first.cmd_type == CLAK_CMD_FORWARD_BACKSPACE ? "forward-bs" : "other";
        utils::clakLog(std::string("[IBus] layer=") + layer + " profile=" + currentProfile()->name() +
            " trial=" + std::to_string(shell_trial) + " clear=" + std::to_string(clear_completion) +
            " shell=" + std::to_string(shell_context) + " caps=" + std::to_string(capabilities_) +
            " purpose=" + std::to_string(purpose) + " empty=" + std::to_string(placeholder) +
            " browser=" + std::to_string(is_browser) + " ardia=" + std::to_string(app == "ardia") +
            " url=" + std::to_string(is_address_bar) + " valid=" + std::to_string(surr.isValid()) +
            " rich=" + std::to_string(verifier_.isRichTextEditor()) +
            " selection=" + std::to_string(surr.cursor != surr.anchor) +
            " at_start=" + std::to_string(!surr.cursor) + " count=" + std::to_string(first.count));
    }
    uinput_group_ = pgroup;
    executeSessionCommands(cmds);
    return true;
}

gboolean ClakIbusSession::processKeyEvent(guint keyval, guint keycode, guint state) {
    bool is_release = (state & IBUS_RELEASE_MASK) != 0;
    syncConfig();

    if (isValidKeyval(keyval)) {
        platform::KeyEventInfo toggle_key = toKeyInfo(keyval, keycode, state);
        std::string shortcut = "ctrl_shift";
        if (const ClakConfig* cfg = ClakIbusRuntime::instance().config()) {
            char* sc_c = clak_config_get_toggle_shortcut(cfg);
            shortcut = platform::normalizeToggleShortcut(sc_c);
            if (sc_c) clak_free_string(sc_c);
        }
        if (toggle_hotkey_.handleKey(toggle_key, is_release, shortcut)) {
            std::string app = editor_context_.appKey();
            reset(true);
            ClakIbusRuntime::instance().toggleAppEnabled(app);
            return TRUE;
        }
    }

    if (is_release) {
        if (repeat_handler_.heldKey().sym != 0) {
            repeat_handler_.cancel();
        }
        return FALSE;
    }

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
    if (isDeleting() && currentBackspaceCount() < expectedBackspaces() && is_clean_bs &&
        uinput::UinputTool::instance().acknowledgeEcho()) {
        if (!clak_session_on_backspace_received(rust_session_)) {
            pacing_engine_.observeDeletionEcho(uinput_group_, platform::monotonicNowUs());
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
        if (uinput_active_) {
            abortUinputDeletion(true);
        } else if (isDeleting()) {
            safety_timer_.reset();
            commit_timer_.reset();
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
        pacing_engine_.resetEditor();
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
    syncProperties(false);
    if (engine_ && prop_list_) {
        ibus_engine_register_properties(engine_, prop_list_);
    }
}

void ClakIbusSession::focusOut() {
    pacing_engine_.resetEditor();
    if (uinput_active_) {
        abortUinputDeletion(false);
    }
    auto& runtime = ClakIbusRuntime::instance();
    if (runtime.activeSession() == this) {
        runtime.setActiveSession(nullptr);
    }
    key_buffer_.clear();
    cached_surr_ = {};
    reset(true);
}

void ClakIbusSession::reset(bool force) {
    committed_letter_ = false;
    if (force) pacing_engine_.resetEditor();
    if (force && uinput_active_) {
        abortUinputDeletion(false);
    } else if (force && isDeleting()) {
        commit_timer_.reset();
        clak_session_abort_deletion(rust_session_, false);
    }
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
    syncProperties(false);
    if (engine_ && prop_list_) {
        ibus_engine_register_properties(engine_, prop_list_);
    }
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
    if (name == "InputMode" || name == "clak.toggle_vi") {
        std::string app = editor_context_.appKey();
        reset(true);
        ClakIbusRuntime::instance().toggleAppEnabled(app);
    } else if (name == "clak.method") {
        ClakIbusRuntime::instance().mutateAndSaveConfig([](ClakConfig* cfg) {
            int cur = clak_config_get_method(cfg);
            clak_config_set_method(cfg, (cur + 1) % kMethodCount);
        });
    } else if (name == "clak.spelling") {
        ClakIbusRuntime::instance().mutateAndSaveConfig([](ClakConfig* cfg) {
            bool next = !clak_config_get_spelling(cfg);
            clak_config_set_spelling(cfg, next);
            clak_config_set_auto_restore(cfg, next);
        });
    } else if (name == "clak.autocorrect") {
        ClakIbusRuntime::instance().mutateAndSaveConfig([](ClakConfig* cfg) {
            bool next = !clak_config_get_autocorrect(cfg);
            clak_config_set_autocorrect(cfg, next);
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

void ClakIbusSession::syncProperties(bool push_update) {
    if (!engine_) return;
    auto& rt = ClakIbusRuntime::instance();
    bool vi_on = rt.isAppEnabled(editor_context_.appKey());
    if (prop_vi_) {
        ibus_property_set_label(prop_vi_, ibus_text_new_from_string(vi_on ? "Tiếng Việt (VI)" : "Tiếng Anh (EN)"));
        ibus_property_set_symbol(prop_vi_, ibus_text_new_from_string(vi_on ? "VI" : "EN"));
        ibus_property_set_icon(prop_vi_, vi_on ? "clak-vi" : "clak-en");
        if (push_update) ibus_engine_update_property(engine_, prop_vi_);
    }
    if (prop_method_) {
        int m = rt.config() ? clak_config_get_method(rt.config()) : 0;
        if (m < 0 || m >= kMethodCount) m = 0;
        std::string label = std::string("Kiểu gõ (") + kMethodNames[m] + ")";
        ibus_property_set_label(prop_method_, ibus_text_new_from_string(label.c_str()));
        if (push_update) ibus_engine_update_property(engine_, prop_method_);
    }
    if (prop_spelling_) {
        bool sp_on = rt.config() ? clak_config_get_spelling(rt.config()) : true;
        ibus_property_set_state(prop_spelling_, sp_on ? PROP_STATE_CHECKED : PROP_STATE_UNCHECKED);
        ibus_property_set_icon(prop_spelling_, sp_on ? "clak-tray-spelling-on" : "clak-tray-spelling-off");
        if (push_update) ibus_engine_update_property(engine_, prop_spelling_);
    }
    if (prop_autocorrect_) {
        bool ac_on = rt.config() ? clak_config_get_autocorrect(rt.config()) : true;
        ibus_property_set_state(prop_autocorrect_, ac_on ? PROP_STATE_CHECKED : PROP_STATE_UNCHECKED);
        ibus_property_set_icon(prop_autocorrect_, ac_on ? "clak-tray-autocorrect-on" : "clak-tray-autocorrect-off");
        if (push_update) ibus_engine_update_property(engine_, prop_autocorrect_);
    }
}

} // namespace ibus_fe
} // namespace clak
