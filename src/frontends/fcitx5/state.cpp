#include "state.h"
#include "engine.h"
#include "config/config.h"
#include "config/sites.h"
#include "de/kde.h"
#include "platform/uinput.h"
#include "platform/log.h"
#include "platform/text_utils.h"

#include <fcitx/inputcontext.h>
#include <fcitx/instance.h>
#include <fcitx/addonmanager.h>
#if __has_include(<fcitx-module/clipboard/clipboard_public.h>)
#define CLAK_HAVE_FCITX5_CLIPBOARD 1
#include <fcitx-module/clipboard/clipboard_public.h>
#endif
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/utf8.h>
#include <dlfcn.h>

namespace clak {
namespace ime {

ClakState::ClakState(ClakEngine* engine, fcitx::InputContext* ic)
    : engine_(engine),
      ic_(ic),
      editor_context_(
          [ic]() {
              InputContextMeta meta;
              if (ic) {
                  meta.program = ic->program();
                  meta.is_terminal = ic->capabilityFlags().test(fcitx::CapabilityFlag::Terminal);
              }
              return meta;
          },
          verifier_),
      hotkey_handler_(
          engine,
          ic,
          [this](const std::string& text) { doCommitString(text); },
          [this](bool force) { reset(force); },
          [this]() { return currentProfile(); }
      ) {
    int method = (engine_ && engine_->config()) ? clak_config_get_method(engine_->config()) : CLAK_METHOD_TELEX;
    rust_session_ = clak_session_new(method);
    syncConfig();
}

void ClakState::syncConfig() {
    if (!engine_ || !rust_session_) return;
    const ClakConfig* cfg = engine_->config();
    if (cfg && applied_config_version_ != engine_->configVersion()) {
        clak_session_apply_config(rust_session_, cfg);
        applied_config_version_ = engine_->configVersion();
    }
}

void ClakState::flushCollisionStats() {
    if (collision_stats_.total_replaces > 0 || collision_stats_.buffered_key_interruptions > 0 || collision_stats_.batch_absorbed_ops > 0) {
        utils::clakLog("[COLLISION_STATS] replaces=" + std::to_string(collision_stats_.total_replaces) +
                       " collisions=" + std::to_string(collision_stats_.total_collisions) +
                       " missing_rtt=" + std::to_string(collision_stats_.missing_rtt_count) +
                       " key_interrupts=" + std::to_string(collision_stats_.buffered_key_interruptions) +
                       " batch_absorbed=" + std::to_string(collision_stats_.batch_absorbed_ops));
        collision_stats_ = {};
    }
}

void ClakState::onFocusChanged() {
    cancelDeferredKeys();
    pacing_engine_.resetEditor();
    address_bar_hint_ = false;
    ardia_snapshot_ = {};
    if (uinput_active_) {
        abortUinputDeletion(false);
    }
}

void ClakState::onDeactivate() {
    cancelDeferredKeys();
    pacing_engine_.resetEditor();
    address_bar_hint_ = false;
    ardia_snapshot_ = {};
    flushCollisionStats();
    surr_cursor_underflow_count_ = 0;
    caret_tracker_.reset();
    hotkey_handler_.reset();
    applied_quirk_key_.clear();
    if (!isDeleting()) {
        verifier_.reset(/*hard_reset=*/true);
        bool is_terminal = (ic_ && ic_->capabilityFlags().test(fcitx::CapabilityFlag::Terminal)) ||
                           config::isTerminalApp(appKey());
        if (is_terminal) {
            resetHard();
        }
    }
}

ClakState::~ClakState() {
    if (uinput_active_) {
        uinput::UinputTool::instance().cancel_pending();
    }
    flushCollisionStats();
    if (rust_session_) {
        clak_session_free(rust_session_);
        rust_session_ = nullptr;
    }
}

void ClakState::reset(bool force) {
    if (!force && edit_wait_.watching()) return;
    if (force) cancelDeferredKeys();
    resetComposition(force);
}

// Resetting a word (e.g. Backspace at column zero) must not discard later
// accepted keys. Only a change of input context owns the whole queue.
void ClakState::resetComposition(bool force) {
    std::string app = appKey();
    std::string site = activeSite();
    if (isDeleting()) {
        utils::clakLog("reset: ignored mid-flight uinput deletion (sentinel in flight: " +
                       std::to_string(currentBackspaceCount()) + "/" + std::to_string(expectedBackspaces()) +
                       " pending='" + pendingCommitString() + "' app=" + app + " site='" + site + "')");
        return;
    }
    hotkey_handler_.onReset();
    uint64_t now_us = fcitx::now(CLOCK_MONOTONIC);
    if (!force) {
        // guard against false reset from web apps within 50ms post-commit window
        if (last_commit_time_us_ > 0 && (now_us - last_commit_time_us_) < 50000) {
            utils::clakLog("reset: ignored false reset within 50ms post-commit window (delta=" +
                           std::to_string(now_us - last_commit_time_us_) + "us) app=" + app + " site='" + site + "'");
            return;
        }
        if (in_flight_sentinel_count_ > 0 && now_us <= sentinel_grace_until_us_) {
            utils::clakLog("reset: ignored false reset while sentinel in flight app=" + app + " site='" + site + "'");
            return;
        }
        if (bufferedKeysCount() > 0) {
            utils::clakLog("reset: ignored reset while keys buffered (count=" +
                           std::to_string(bufferedKeysCount()) + ") app=" + app + " site='" + site + "'");
            return;
        }
    }
    if (force) {
        if (collision_stats_.total_replaces > 0) {
            utils::clakLog("[COLLISION_STATS] replaces=" + std::to_string(collision_stats_.total_replaces) +
                           " collisions=" + std::to_string(collision_stats_.total_collisions) +
                           " missing_rtt=" + std::to_string(collision_stats_.missing_rtt_count));
            collision_stats_ = {};
        }
        hotkey_handler_.clearAutofix();
        last_key_time_us_ = 0;
        last_key_interval_us_ = 0;
    }
    if (bufferedKeysCount() > 0 || !pendingCommitString().empty() || uncommitted_forward_count_ > 0) {
        utils::clakLog("reset: clearing state (force=" + std::to_string(force ? 1 : 0) +
                       " fwd=" + std::to_string(uncommitted_forward_count_) +
                       " buf_len=" + std::to_string(bufferedKeysCount()) + ") app=" + app + " site='" + site + "'");
    }
    address_bar_hint_ = false;
    ardia_snapshot_ = {};
    uncommitted_forward_count_ = 0;
    last_text_len_ = 0;
    if (safety_timer_) {
        safety_timer_.reset();
    }
    if (commit_timer_) {
        commit_timer_.reset();
    }
    if (retired_commit_timer_) {
        retired_commit_timer_.reset();
    }
    ++fallback_seq_;
    repeat_handler_.cancel();
    modal_handler_.reset();
    if (profile_) {
        profile_->reset();
    }

    is_address_bar_fix_ = false;
    is_selection_deletion_ = false;
    if (force) {
        pacing_engine_.resetEditor();
        last_uinput_finish_time_us_ = 0;
    }
    if (now_us > sentinel_grace_until_us_) {
        in_flight_sentinel_count_ = 0;
        sentinel_grace_until_us_ = 0;
    }
    last_surr_cursor_ = 0;
    last_surr_text_len_ = 0;
    surr_keystroke_count_ = 0;
    word_used_uinput_ = false;
    if (force) {
        verifier_.reset(/*hard_reset=*/false);
        if (config::isVSCodeApp(appKey())) {
            verifier_.setRichTextEditor(false);
        }
        vscode_invalid_surr_count_ = 0;
        last_vscode_uinput_commit_.clear();
    } else {
        verifier_.clearPending();
    }
    editor_context_.reset();
    if (rust_session_) {
        clak_session_reset(rust_session_, force);
    }
}

void ClakState::resetHard() {
    caret_tracker_.reset();
    hotkey_handler_.onMouseClicked();
    verifier_.reset(/*hard_reset=*/true);
    reset(/*force=*/true);
}

static bool shouldCacheRuntimeQuirks(const std::string& app, const std::string& site) {
    if (app.empty()) return false;
    if (config::isVSCodeApp(app) || config::isGeckoApp(app)) return false;
    if (config::isMetaSite(site) || config::isMetaSite(app)) return false;
    if (apps::isBrowserApp(app) && site.empty()) return false;
    return true;
}

void ClakState::syncRuntimeQuirks(const std::string& app, const std::string& site) {
    if (!engine_ || !shouldCacheRuntimeQuirks(app, site)) {
        return;
    }
    std::string key = site.empty() ? app : (app + "|" + site);
    if (applied_quirk_key_ == key) {
        return;
    }
    applied_quirk_key_ = key;
    RuntimeAppQuirks cached = engine_->getAppQuirks(app, site);
    if (cached.is_rich_text) {
        verifier_.setRichTextEditor(true);
    }
    if (cached.is_draftjs) {
        verifier_.setDraftJsEditor(true);
    }
}

void ClakState::persistRuntimeQuirks(const std::string& app, const std::string& site) {
    if (!engine_ || !shouldCacheRuntimeQuirks(app, site)) {
        return;
    }
    RuntimeAppQuirks q{
        verifier_.isRichTextEditor(),
        verifier_.isDraftJsEditorDirect()
    };
    engine_->updateAppQuirks(app, site, q);
}

apps::AppProfile* ClakState::currentProfile() {
    std::string app = appKey();
    std::string site = activeSite();
    if (profile_ && (profile_app_ != app || profile_site_ != site)) {
        ardia_snapshot_ = {};
        verifier_.clearPending();
        verifier_.clearMismatches();
    }

    int app_mode = 0;
    if (engine_ && engine_->config()) {
        app_mode = clak_config_get_app_mode(engine_->config(), app.c_str());
    }
    bool keyboard = false;
#ifdef CLAK_HAVE_WAYLAND_VK
    keyboard = app_mode == 0 && engine_ && ic_ && engine_->keyboard().available(*ic_);
#endif
    if (!keyboard) syncRuntimeQuirks(app, site);
    bool has_url_cap = ic_ && ic_->capabilityFlags().test(fcitx::CapabilityFlag::Url);
    bool is_browser = apps::isBrowserApp(app);
    bool is_url_site = is_browser && (site == "New Tab" || site == "about:blank" || site == "address-bar");
    bool is_url_shape = is_browser && app_mode == 0 && (keyboard || (!apps::isMetaSite(site) && !apps::isMetaSite(app))) &&
                        ic_ && looksLikeUrlAutofill(ic_->surroundingText());
    // A Chromium completion may collapse after a Telex edit. Never carry the
    // previous selection into a new edit or a different field.
    if (address_bar_hint_) {
        if (!ic_ || !is_browser || app_mode != 0 || profile_site_ != site || profile_app_ != app ||
            ic_->capabilityFlags().test(fcitx::CapabilityFlag::Multiline)) {
            address_bar_hint_ = false;
        } else {
            const auto& text = ic_->surroundingText();
            const bool partial_selection = text.cursor() != text.anchor() && text.cursor() && text.anchor();
            if (text.isValid() && ((!is_url_shape && partial_selection) ||
                                   text.text().find('\n') != std::string::npos)) {
                address_bar_hint_ = false;
            }
        }
    }
    bool is_address_bar = has_url_cap || is_url_site || is_url_shape || address_bar_hint_;
    bool is_draftjs = !keyboard && isDraftJsEditor();
    bool is_terminal = ic_ && ic_->capabilityFlags().test(fcitx::CapabilityFlag::Terminal);

    if (!profile_ || profile_app_ != app || profile_site_ != site ||
        profile_keyboard_ != keyboard || profile_autofill_ != is_address_bar || profile_draftjs_ != is_draftjs ||
        profile_terminal_ != is_terminal || profile_app_mode_ != app_mode) {
        // A virtual keyboard sees a text field, regardless of the browser tab.
        // Keep terminal protocols, explicit user modes and URL handling intact.
        profile_keyboard_ = keyboard;
        if (keyboard && !is_address_bar && !is_terminal) {
            // Keep dedicated deletion protocols, but do not inherit legacy
            // editor profiles or their cached surrounding-text workarounds.
            profile_ = apps::createAppProfile(app, "", false, false);
            if (!profile_->hasCustomDeletion() && !profile_->erasesWithCommittedDel())
                profile_ = apps::createDefaultProfile();
        } else if (is_browser && app_mode == 0 && !is_address_bar && !is_terminal &&
                   apps::isForceUinputSite(site)) {
            // Older frontends need a hint when surrounding deletion silently fails.
            // Use one shared key profile and learn timing from the field itself.
            profile_ = apps::createDraftJsProfile();
        } else {
            profile_ = apps::createAppProfile(app, keyboard ? "" : site, is_address_bar, is_draftjs, is_terminal, app_mode);
        }
        profile_app_ = app;
        profile_site_ = site;
        profile_autofill_ = is_address_bar;
        profile_draftjs_ = is_draftjs;
        profile_terminal_ = is_terminal;
        profile_app_mode_ = app_mode;
    }
    return profile_.get();
}

void ClakState::logLatency(const std::string& group, uint64_t start_us, const std::string& action_type, const std::string& layer) {
    if (start_us == 0) return;
    uint64_t now_us = fcitx::now(CLOCK_MONOTONIC);
    double delta_ms = (now_us >= start_us) ? static_cast<double>(now_us - start_us) / 1000.0 : 0.0;
    std::string line = "[LATENCY] group=" + group + " delta_ms=" + std::to_string(delta_ms) + " action=" + action_type;
    if (!layer.empty()) {
        line += " layer=" + layer;
    }
    utils::clakLog(line);
}

void ClakState::logCsv(uint64_t rtt_us, const std::string& action) {
    if (op_start_us_ == 0) return;
    uint64_t now_us = fcitx::now(CLOCK_MONOTONIC);
    double delta_ms = (now_us >= op_start_us_) ? static_cast<double>(now_us - op_start_us_) / 1000.0 : 0.0;
    std::string frontend = (ic_ && ic_->frontend()) ? ic_->frontend() : "unknown";
    std::string app = appKey();
    std::string group = op_group_.empty() ? (currentProfile() ? currentProfile()->name() : "unknown") : op_group_;
    utils::logRttCsv(rtt_us, delta_ms, frontend, group, app, action);
}

void ClakState::observeTransactionLatency(uint64_t elapsed_us) {
    if (elapsed_us >= 35000) {
        if (adaptive_extra_us_ < 100000) {
            adaptive_extra_us_ = std::min<uint64_t>(100000, adaptive_extra_us_ + 10000);
        }
        stable_transactions_count_ = 0;
    } else if (elapsed_us <= 20000) {
        stable_transactions_count_++;
        if (stable_transactions_count_ >= 4) {
            if (adaptive_extra_us_ >= 10000) {
                adaptive_extra_us_ -= 10000;
            } else {
                adaptive_extra_us_ = 0;
            }
            stable_transactions_count_ = 0;
        }
    }
}

void ClakState::abortUinputDeletion(bool replay_keys) {
    edit_probe_.end();
    pacing_engine_.resetEditor();
    auto& device = uinput::UinputTool::instance();
    const size_t emitted = device.cancel_pending();
    const size_t received = currentBackspaceCount();
    if (emitted > received) {
        // Fcitx reports a plain Backspace for both physical keys and loopbacks.
        in_flight_sentinel_count_ = emitted - received;
        sentinel_grace_until_us_ = fcitx::now(CLOCK_MONOTONIC) + 50000;
    }
    device.consume_sentinel_emit_time_us();
    uinput_active_ = false;
    safety_timer_.reset();
    commit_timer_.reset();
    is_address_bar_fix_ = false;
    is_selection_deletion_ = false;
    word_used_uinput_ = false;
    uncommitted_forward_count_ = 0;
    verifier_.clearPending();
    caret_tracker_.reset();
    hotkey_handler_.clearAutofix();
    repeat_handler_.cancel();
    executeSessionCommands(clak_session_abort_deletion(rust_session_, replay_keys));
}

void ClakState::handleSafetyTimeout(uint64_t deadline_us) {
    const uint64_t actual_fired_us = fcitx::now(CLOCK_MONOTONIC);
    pacing_engine_.observeTimerDrift(uinput_group_, deadline_us, actual_fired_us);
    pacing_engine_.onIncident(uinput_group_, pacing::IncidentType::PacingStarvation, actual_fired_us);
    logCsv(0, "TIMEOUT");
    logLatency(op_group_, op_start_us_, "REPLACE_TIMEOUT");
    op_start_us_ = 0;
    abortUinputDeletion(true);
}

void ClakState::finishUinputDeletion(uint64_t rtt_us) {
    if (!isDeleting()) return;
    if (safety_timer_) {
        safety_timer_.reset();
    }
    if (commit_timer_) {
        commit_timer_.reset();
    }
    if (retired_commit_timer_) {
        retired_commit_timer_.reset();
    }
    ++fallback_seq_;

    size_t exp = expectedBackspaces();
    size_t cur = currentBackspaceCount();
    if (exp > cur) {
        in_flight_sentinel_count_ = exp - cur;
        sentinel_grace_until_us_ = fcitx::now(CLOCK_MONOTONIC) + 500000;
    }
    is_address_bar_fix_ = false;
    is_selection_deletion_ = false;
    last_uinput_finish_time_us_ = fcitx::now(CLOCK_MONOTONIC);

    std::string app = appKey();
    std::string site = activeSite();
    const auto pgroup = uinput_group_;
    pacing_engine_.observeAck(pgroup, rtt_us, last_uinput_finish_time_us_);
    auto pm = pacing_engine_.metrics(pgroup);
    uint32_t active_post_delay = pm.post_delay_ms;
    const char* env_fixed_delay = utils::clakGetEnv("CLAK_FIXED_DELAY_MS");
    if (env_fixed_delay) {
        try { active_post_delay = std::stoul(env_fixed_delay); } catch (...) {}
    }
    utils::clakLog("[PACING] group=" + std::to_string(static_cast<int>(pgroup)) +
                   " post_delay=" + std::to_string(active_post_delay) +
                   "ms rtt=" + std::to_string((rtt_us + 500) / 1000) +
                   "ms ssthresh=" + std::to_string(pm.ssthresh_post_ms) +
                   "ms clean=" + std::to_string(pm.consecutive_clean_words));

    if (op_start_us_ > 0) {
        uint64_t now_us = fcitx::now(CLOCK_MONOTONIC);
        uint64_t roundtrip_us = (now_us > op_start_us_) ? (now_us - op_start_us_) : 0;
        observeTransactionLatency(roundtrip_us);
    }
    logCsv(rtt_us, "UINPUT");
    logLatency(op_group_, op_start_us_, "REPLACE", "uinput");
    op_start_us_ = 0;

    uint32_t compensation_ms = pacing_engine_.isEnabled() ? pacing_engine_.commitCompensation(pgroup) : 0;
    if ((apps::isKonsoleApp(app) || apps::isKonsoleApp(site)) && compensation_ms < 8) {
        compensation_ms = 8;
    }
    if (compensation_ms > 0 && engine_ && engine_->instance()) {
        commit_timer_ = engine_->instance()->eventLoop().addTimeEvent(
            CLOCK_MONOTONIC,
            fcitx::now(CLOCK_MONOTONIC) + compensation_ms * 1000ULL,
            1000,
            [this](fcitx::EventSourceTime*, uint64_t) {
                commit_timer_.reset();
                executeSessionCommands(clak_session_on_sentinel_received(rust_session_, fcitx::now(CLOCK_MONOTONIC)));
                return true;
            }
        );
    } else {
        executeSessionCommands(clak_session_on_sentinel_received(rust_session_, fcitx::now(CLOCK_MONOTONIC)));
    }
}


} // namespace ime
} // namespace clak
