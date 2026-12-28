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
#include <functional>

namespace clak {
namespace ime {


bool ClakState::shouldUseUinput(bool use_surrounding, uint32_t action_type, const fcitx::SurroundingText& /*surr*/) {
    if (modal_handler_.isModalEditor()) {
        return true;
    }

    auto* profile = currentProfile();
    if (profile->forcesUinput()) {
        return true;
    }
    if (profile->preventsUinput()) {
        return false;
    }
    if (profile->hasCustomDeletion()) {
        return false;
    }
    if (action_type == CLAK_ACTION_ADDRESS_BAR_FIX) {
        return true;
    }
    if (isBrowser() && verifier_.isRichTextEditor()) {
        return true;
    }
    return !use_surrounding;
}

bool ClakState::isAutofillCertain(const fcitx::SurroundingText& surr) {
    if (!surr.isValid()) return false;
    auto* profile = currentProfile();
    if (!profile->allowsAutofillHeuristic()) {
        return false;
    }
    const std::string& text = surr.text();
    // multiline editors (including ai inline ghost text in code editors) contain newlines
    if (text.empty() || text.find('\n') != std::string::npos) return false;

    unsigned int cursor = surr.cursor();
    unsigned int anchor = surr.anchor();

    if (cursor != anchor) {
        unsigned int sel_start = std::min(anchor, cursor);
        unsigned int sel_end = std::max(anchor, cursor);
        if (sel_start == 0 || sel_end != utils::utf8CharCount(text)) return false;
        // A single selected character after retoning a Vietnamese word can
        // be a stale compositor selection. Avoid an extra Backspace there.
        return sel_end - sel_start > 1 || sel_end == text.size();
    }

    return false;
}


bool ClakState::handleKey(const fcitx::Key& key) {
    if (key.isModifier()) {
        return false;
    }

    uint64_t now_us = fcitx::now(CLOCK_MONOTONIC);
    last_key_interval_us_ = (last_key_time_us_ > 0 && now_us > last_key_time_us_) ? (now_us - last_key_time_us_) : 0;
    last_key_time_us_ = now_us;

    bool has_ctrl_alt = key.states().test(fcitx::KeyState::Ctrl) ||
                        key.states().test(fcitx::KeyState::Alt) ||
                        key.states().test(fcitx::KeyState::Super);

    std::string key_str = fcitx::Key::keySymToUTF8(key.sym());
    uint32_t sym = key.sym();

    std::string fallback = (ic_ && !ic_->program().empty()) ? ic_->program() : "";
    modal_handler_.updateStatus(fallback);
    if (modal_handler_.handleKey(toKeyInfo(key), [this]() { reset(); })) {
        return false;
    }

    bool is_cursor_move = key.isCursorMove() || (sym >= FcitxKey_Home && sym <= FcitxKey_End);
    bool is_reset_key = is_cursor_move || sym == FcitxKey_Escape ||
                        sym == FcitxKey_Delete || sym == FcitxKey_KP_Delete ||
                        has_ctrl_alt;

    if (is_reset_key) {
        std::string pending = pendingCommitString();
        if (!pending.empty()) {
            doCommitString(pending);
        }
        reset(/*force=*/false);
        return false;
    }

    const char* surr_text = nullptr;
    size_t cursor = 0;
    size_t anchor = 0;

    std::string app = appKey();
    std::string site = activeSite();
    syncRuntimeQuirks(app, site);
    bool is_meta = config::isMetaSite(site) || config::isMetaSite(app);
    bool is_draftjs = isDraftJsEditor();
    bool is_gecko = config::isGeckoApp(app);

    bool has_surrounding = currentProfile()->allowsSurroundingText() &&
                           ic_->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText);
    const auto& surr = ic_->surroundingText();

    // Ardia's Wayland palette inherits the active tab's editor profile.
    // A newline placeholder can survive focus changes even when the real
    // text and inline completion are unavailable to the input method.
    const auto flags = ic_->capabilityFlags();
    const bool ardia_single_line = app == "ardia" &&
        !flags.testAny(fcitx::CapabilityFlag::PasswordOrSensitive) &&
        !flags.test(fcitx::CapabilityFlag::Multiline);
    const bool ardia_wayland = ardia_single_line && has_surrounding &&
        flags.test(fcitx::CapabilityFlag::ClientUnfocusCommit) &&
        ic_->frontend() && std::string_view(ic_->frontend()) == "wayland_v2";
    // DraftJS can keep its empty two-newline snapshot during a replacement.
    // Clearing an inline completion here would insert a space and erase one extra character.
    const bool draftjs_empty = ardia_wayland && surr.isValid() && surr.text() == "\n\n" &&
                               config::isDraftJsSite(site) && !flags.test(fcitx::CapabilityFlag::Url);
    const bool ardia_placeholder = ardia_wayland && surr.isValid() && !draftjs_empty &&
        surr.cursor() == surr.anchor() &&
        (surr.text().empty() || surr.text() == "\n" || surr.text() == "\n\n");
    // A valid snapshot can still belong to the page behind the palette.
    // Require an unchanged caret AND text after a printable key, allowing
    // time for the compositor to deliver normal asynchronous updates.
    const bool ardia_word_key = ardia_wayland && profile_app_mode_ == 0 &&
        ((sym >= 'a' && sym <= 'z') || (sym >= 'A' && sym <= 'Z') || (sym >= '0' && sym <= '9'));
    const bool track_ardia = ardia_word_key && surr.isValid() && !ardia_placeholder && !draftjs_empty &&
        surr.cursor() == surr.anchor();
    const size_t fingerprint = track_ardia ? std::hash<std::string>{}(surr.text()) : 0;
    if (!track_ardia || ardia_snapshot_.cursor != surr.cursor() ||
        ardia_snapshot_.fingerprint != fingerprint) {
        ardia_snapshot_ = {};
    }
    const bool ardia_stale = track_ardia && ardia_snapshot_.since_us &&
        now_us - ardia_snapshot_.since_us >= 60000;
    const bool ardia_direct = ardia_single_line && (!surr.isValid() || ardia_placeholder || ardia_stale);
    // The palette overlays the tab. Override a site's deletion policy only
    // for this edit, so a live Messenger field keeps its normal profile.
    const bool ardia_palette = ardia_word_key && ardia_direct;
    if (ardia_direct) has_surrounding = false;

    if (sym == FcitxKey_BackSpace && has_surrounding && surr.isValid()) {
        if (surr.cursor() == 0 || surr.cursor() != surr.anchor()) {
            reset(/*force=*/true);
            return false;
        }
    }

    if (is_meta || currentProfile()->preventsUinput()) {
        verifier_.setRichTextEditor(false);
        verifier_.setDraftJsEditor(false);
    } else if (!is_gecko && has_surrounding && surr.isValid()) {
        const std::string& text = surr.text();
        if (!config::isVSCodeApp(app) && config::isDraftJsSite(site) &&
            text.size() >= 2 && text.compare(text.size() - 2, 2, "\n\n") == 0) {
            verifier_.setDraftJsEditor(true);
            verifier_.setRichTextEditor(true);
            is_draftjs = true;
        }
        persistRuntimeQuirks(app, site);
    }

    bool valid_surr = has_surrounding && surr.isValid() &&
                      surr.cursor() <= surr.text().size() &&
                      !verifier_.isRichTextEditor();
    bool use_surrounding = valid_surr && currentProfile()->allowsSurroundingText();

    // detect xterm.js in vscode / electron ides (invalid or frozen surrounding cursor)
    bool is_printable = (!key_str.empty() && sym < 0xff00);
    bool is_bs_on_text = (sym == FcitxKey_BackSpace && surr.cursor() > 0);
    if (!currentProfile()->preventsUinput() && config::isVSCodeApp(app) && !has_ctrl_alt) {
        if ((!has_surrounding || !surr.isValid()) && is_printable) {
            vscode_invalid_surr_count_++;
            if (vscode_invalid_surr_count_ >= 2) {
                verifier_.setRichTextEditor(true);
                valid_surr = false;
                use_surrounding = false;
            }
        } else if (has_surrounding && surr.isValid() && (is_printable || is_bs_on_text)) {
            vscode_invalid_surr_count_ = 0;
            bool surr_matches_uinput_commit =
                !last_vscode_uinput_commit_.empty() &&
                surr.text().size() >= last_vscode_uinput_commit_.size() &&
                surr.text().compare(
                    surr.text().size() - last_vscode_uinput_commit_.size(),
                    last_vscode_uinput_commit_.size(),
                    last_vscode_uinput_commit_) == 0;
            bool in_flight_commit = (now_us - last_commit_time_us_ < 60000);
            bool is_terminal_dummy_text = (surr.text().size() <= 3 && surr.text().find('\n') == std::string::npos);

            if (surr_matches_uinput_commit) {
                // ignore helper textarea echoing our own uinput commitString (e.g. xterm.js)
                if (word_used_uinput_) {
                    verifier_.setRichTextEditor(true);
                }
                if (verifier_.isRichTextEditor()) {
                    valid_surr = false;
                    use_surrounding = false;
                }
            } else if ((is_terminal_dummy_text || verifier_.isRichTextEditor()) &&
                       !in_flight_commit &&
                       last_surr_cursor_ == surr.cursor() &&
                       last_surr_text_len_ == surr.text().size()) {
                surr_keystroke_count_++;
                if (surr_keystroke_count_ >= 2) {
                    verifier_.setRichTextEditor(true);
                    valid_surr = false;
                    use_surrounding = false;
                    utils::clakLog("handleKey: detected frozen surrounding cursor in app=" + app + " (cursor=" +
                                   std::to_string(surr.cursor()) + " len=" + std::to_string(surr.text().size()) + "), auto-switched to uinput");
                }
            } else {
                surr_keystroke_count_ = 0;
                // only restore surrounding text when cursor genuinely moved to real multi-char editor text
                if (verifier_.isRichTextEditor() && !word_used_uinput_ && surr.text().size() > 4) {
                    last_vscode_uinput_commit_.clear();
                    verifier_.setRichTextEditor(false);
                    verifier_.setDraftJsEditor(false);
                    valid_surr = true;
                    use_surrounding = currentProfile()->allowsSurroundingText();
                    utils::clakLog("handleKey: surrounding cursor resumed moving in app=" + app + ", restored surrounding text");
                }
            }
            last_surr_cursor_ = surr.cursor();
            last_surr_text_len_ = surr.text().size();
        }
    }

    bool skip_verify = is_gecko || is_meta || currentProfile()->preventsUinput();
    if (verifier_.isPending() && use_surrounding && !skip_verify) {
        std::string actualWord = utils::extractWordBeforeCursor(surr.text(), surr.cursor());
        // delay key if previous surrounding replacement is still in flight on wayland ipc
        if (actualWord == verifier_.preWord() &&
            (now_us - last_commit_time_us_ < 60000) &&
            !is_surr_lag_replaying_ &&
            surr_lag_retries_ < 4 &&
            engine_ && engine_->instance() && std::string(ic_->frontend()) != "mock") {
            key_buffer_.push(toKeyInfo(key));
            surr_lag_retries_++;
            uint64_t elapsed_us = (now_us >= last_commit_time_us_) ? (now_us - last_commit_time_us_) : 0;
            uint64_t delay_us = (elapsed_us < 10000) ? (10000 - elapsed_us) : 4000;
            utils::clakLog("handleKey: surrounding replacement lagging in app=" + app +
                           " (" + std::to_string(elapsed_us / 1000) + "ms since commit, retry " +
                           std::to_string(surr_lag_retries_) + "/4), buffering key for " +
                           std::to_string(delay_us / 1000) + "ms");
            surr_lag_timer_ = engine_->instance()->eventLoop().addTimeEvent(
                CLOCK_MONOTONIC,
                now_us + delay_us,
                1000,
                [this](fcitx::EventSourceTime*, uint64_t) {
                    surr_lag_timer_.reset();
                    is_surr_lag_replaying_ = true;
                    replayBufferedKeys();
                    is_surr_lag_replaying_ = false;
                    return true;
                }
            );
            return true;
        }
        surr_lag_retries_ = 0;
        bool was_draft = verifier_.isDraftJsEditorDirect();
        verifier_.verify(toSnapshot(surr));
        if (!was_draft && verifier_.isDraftJsEditorDirect()) {
            pacing_engine_.onIncident(pacing::PacingGroup::WebDraftJs,
                                      pacing::IncidentType::SurroundingMismatch,
                                      fcitx::now(CLOCK_MONOTONIC),
                                      last_key_interval_us_);
        }
        persistRuntimeQuirks(app, site);
        is_draftjs = isDraftJsEditor();
        use_surrounding = currentProfile()->allowsSurroundingText() && valid_surr && !verifier_.isRichTextEditor() && !is_draftjs;
    } else if (verifier_.isPending()) {
        verifier_.clearPending();
        surr_lag_retries_ = 0;
    }

    if (is_gecko && verifier_.isRichTextEditor()) {
        verifier_.setRichTextEditor(false);
    }

    if (valid_surr) {
        surr_text = surr.text().c_str();
        caret_tracker_.resolveEffectiveOffsets(toSnapshot(surr), cursor, anchor);
    } else {
        caret_tracker_.reset();
        surr_text = nullptr;
        cursor = 0;
        anchor = 0;
    }

    bool is_address_bar = (currentProfile() && currentProfile()->name() == "address-bar") ||
                          (ic_ && ic_->capabilityFlags().test(fcitx::CapabilityFlag::Url)) ||
                          (isBrowser() && (site == "New Tab" || site == "about:blank" || site == "address-bar"));
    bool has_autofill_selection = isAutofillCertain(surr);

    int32_t deletion_mode = CLAK_DELETION_SURROUNDING;
    if (currentProfile()->erasesWithCommittedDel()) {
        deletion_mode = CLAK_DELETION_COMMITTED_DEL;
    } else if (isBrowser() && sym == FcitxKey_BackSpace) {
        // physical BackSpace is held down on the Wayland seat during a BackSpace undo,
        // which collides with uinput KEY_BACKSPACE on the seat; forwardKey bypasses the seat merge
        deletion_mode = CLAK_DELETION_FORWARD_BS;
    } else if (ardia_palette || is_address_bar || has_autofill_selection || shouldUseUinput(use_surrounding, 0, surr)) {
        deletion_mode = CLAK_DELETION_UINPUT;
    } else if (use_surrounding) {
        deletion_mode = CLAK_DELETION_SURROUNDING;
    } else if (currentProfile()->hasCustomDeletion()) {
        deletion_mode = CLAK_DELETION_CUSTOM;
    } else {
        deletion_mode = CLAK_DELETION_FORWARD_BS;
    }

    uint32_t autofill_extra = has_autofill_selection ? 1 : 0;
    apps::UinputPacing pacing = currentProfile()->uinputPacing();
    const ClakConfig* cfg = engine_ ? engine_->config() : nullptr;
    bool adaptive_enabled = cfg ? clak_config_get_adaptive_pacing(cfg) : true;

    const char* env_fixed_delay = utils::clakGetEnv("CLAK_FIXED_DELAY_MS");
    const char* env_fixed_gap = utils::clakGetEnv("CLAK_FIXED_GAP_MS");
    bool fixed_override = (env_fixed_delay != nullptr);
    if (fixed_override) {
        adaptive_enabled = false;
    }

    pacing_engine_.setEnabled(adaptive_enabled);

    bool is_custom_preset = (cfg && clak_config_get_pacing_preset(cfg) == 3);
    pacing_engine_.setCustomMode(is_custom_preset);

    bool is_terminal = ic_ && ic_->capabilityFlags().test(fcitx::CapabilityFlag::Terminal);
    pacing::PacingGroup pgroup = pacing::AdaptivePacingEngine::classify(
        app, site, is_address_bar || has_autofill_selection || ardia_palette, is_draftjs, is_terminal);
    if (cfg) {
        uint32_t term_delay = clak_config_get_terminal_delay_ms(cfg);
        uint32_t term_gap = clak_config_get_terminal_gap_ms(cfg);
        uint32_t term_ceiling = is_custom_preset ? std::min(24u, term_delay + 4u) : 30u;
        pacing_engine_.configureGroup(pacing::PacingGroup::TerminalUinput,
            term_delay, term_gap, term_ceiling, 10);
        uint32_t draft_delay = clak_config_get_draftjs_delay_ms(cfg);
        uint32_t draft_gap = clak_config_get_draftjs_gap_ms(cfg);
        uint32_t draft_ceiling = is_custom_preset ? std::min(32u, draft_delay + 6u) : std::max(60u, draft_delay + 20u);
        uint32_t draft_gap_ceiling = is_custom_preset ? std::min(12u, draft_gap + 4u) : std::max(20u, draft_gap + 10u);
        pacing_engine_.configureGroup(pacing::PacingGroup::WebDraftJs,
            draft_delay, draft_gap, draft_ceiling, draft_gap_ceiling);
        uint32_t heavy_delay = clak_config_get_heavy_app_delay_ms(cfg);
        uint32_t heavy_gap = clak_config_get_heavy_app_gap_ms(cfg);
        uint32_t heavy_ceiling = is_custom_preset ? std::min(28u, heavy_delay + 4u) : 35u;
        pacing_engine_.configureGroup(pacing::PacingGroup::HeavyApp,
            heavy_delay, heavy_gap, heavy_ceiling, 12);
        pacing_engine_.configureGroup(pacing::PacingGroup::SteamCEF,
            4, 3, 18, 4);
        pacing_engine_.configureGroup(pacing::PacingGroup::Default,
            4, 1, 25, 3);
    }

    const bool readable_edit = adaptive_enabled && deletion_mode == CLAK_DELETION_UINPUT &&
        has_surrounding && surr.isValid() && surr.anchor() == surr.cursor() &&
        !flags.testAny(fcitx::CapabilityFlag::PasswordOrSensitive) &&
        !is_address_bar && !has_autofill_selection && !ardia_direct && !draftjs_empty;
    if (!readable_edit) pacing_engine_.resetEditor();

    if (fixed_override) {
        uint32_t f_delay = 10;
        try { f_delay = std::stoul(env_fixed_delay); } catch (...) {}
        auto base_pacing = pacing_engine_.uinputPacing(pgroup);
        uint32_t f_gap = base_pacing.gap_ms;
        if (env_fixed_gap) {
            try { f_gap = std::stoul(env_fixed_gap); } catch (...) {}
        }
        pacing.post_delay_ms = f_delay;
        pacing.gap_ms = f_gap;
        pacing.hold_us = base_pacing.hold_us;
    } else if (isBrowser() && sym == FcitxKey_BackSpace) {
        pacing = {config::kAddressBarPostDelayMs, 4};
    } else if (is_address_bar || has_autofill_selection) {
        pacing = {config::kAddressBarPostDelayMs, 2};
        if (adaptive_enabled) {
            const auto learned = pacing_engine_.uinputPacing(pgroup);
            const auto limits = pacing_engine_.metrics(pgroup);
            pacing.post_delay_ms = std::max(pacing.post_delay_ms, learned.post_delay_ms);
            if (learned.gap_ms > limits.floor_gap_ms) {
                pacing.gap_ms += learned.gap_ms - limits.floor_gap_ms;
            }
            pacing.hold_us = learned.hold_us;
        }
    } else if (adaptive_enabled) {
        pacing = readable_edit
            ? pacing_engine_.editorPacing(pgroup, surr.text(), surr.cursor(), now_us)
            : pacing_engine_.uinputPacing(pgroup);
    } else if (modal_handler_.isModalEditor() || config::isTerminalApp(app)) {
        pacing = {cfg ? clak_config_get_terminal_delay_ms(cfg) : config::kTerminalPostDelayMs,
                  cfg ? clak_config_get_terminal_gap_ms(cfg) : config::kTerminalGapMs};
    } else if (is_draftjs || isDraftJsEditor() || config::isTikTokSite(site)) {
        pacing = {cfg ? clak_config_get_draftjs_delay_ms(cfg) : config::kDraftJsPostDelayMs,
                  cfg ? clak_config_get_draftjs_gap_ms(cfg) : config::kDraftJsGapMs};
    } else if (apps::isSteamApp(app)) {
        pacing = {4, 3};
    } else if (apps::isWpsOfficeApp(app) || apps::isJetBrainsApp(app)) {
        pacing = {cfg ? clak_config_get_heavy_app_delay_ms(cfg) : 15,
                  cfg ? clak_config_get_heavy_app_gap_ms(cfg) : 4};
    }

    if (!fixed_override && ardia_direct && deletion_mode == CLAK_DELETION_UINPUT) {
        pacing.post_delay_ms = std::max(pacing.post_delay_ms, config::kAddressBarPostDelayMs);
    }

    if (!fixed_override) {
        auto snap = toSnapshot(surr);
        if (!ardia_direct && !is_address_bar && !has_autofill_selection &&
            (apps::isMessengerSite(site) || apps::isMessengerSite(app)) &&
            ime::SurroundingVerifier::looksLikeMessengerComposer(snap)) {
            uint32_t settle_delay = ime::SurroundingVerifier::isFirstWordOfMessage(snap) ? 60u : 40u;
            pacing.post_delay_ms = std::max(pacing.post_delay_ms, settle_delay);
        } else if (de::isKdeSession()) {
            pacing.post_delay_ms = std::max(pacing.post_delay_ms, 12u);
        }
    }
    uint32_t pre_delay = pacing_engine_.calculatePreDelay(pgroup, last_commit_time_us_, now_us);

    // A hidden inline completion absorbs the first Backspace. Replace it with
    // a space (or append one when there is no completion), then erase that
    // space and the old Telex suffix in the same tracked uinput batch.
    const bool clear_completion = ardia_palette && deletion_mode == CLAK_DELETION_UINPUT;
    if (clear_completion) {
        autofill_extra = 1;
        pre_delay = std::max(pre_delay, 8u);
        pacing.gap_ms = std::max(pacing.gap_ms, 2u);
    }

    bool recent_selection = (last_selection_time_us_ > 0) && (now_us - last_selection_time_us_ < 1500000);
    bool has_selection = has_surrounding && surr.isValid() && (surr.cursor() != surr.anchor());
    is_selection_deletion_ = recent_selection || has_selection;
    is_address_bar_fix_ = is_address_bar;
    op_group_ = classifyGroup(app, site, is_address_bar || clear_completion, deletion_mode == CLAK_DELETION_UINPUT);

    uint64_t safety_timeout_us = (deletion_mode == CLAK_DELETION_FORWARD_BS)
                                     ? 20000ULL
                                     : (is_selection_deletion_ ? config::kSelectionDeletionTimeoutUs : config::kSafetyTimeoutUs);

    auto cmds = clak_session_process_key(
        rust_session_,
        sym,
        key_str.c_str(),
        has_ctrl_alt,
        surr_text,
        cursor,
        anchor,
        deletion_mode,
        autofill_extra,
        pacing.post_delay_ms,
        pre_delay,
        pacing.gap_ms,
        pacing.hold_us,
        safety_timeout_us,
        now_us);

    bool emitted_uinput = false;
    for (size_t i = 0; i < cmds.count; ++i) {
        if (cmds.commands[i].cmd_type == CLAK_CMD_EMIT_UINPUT_BACKSPACE) {
            if (readable_edit && cmds.commands[i].count > 1) {
                pacing_engine_.expectEdit(surr.text(), surr.cursor(), cmds.commands[i].count - 1,
                                          pendingCommitString(), now_us);
            }
            emitted_uinput = true;
            break;
        }
    }
#ifdef CLAK_HAVE_WAYLAND_VK
    // Only change the transport of an ordinary, unselected word edit.
    // Keep completion, password, shortcut and custom deletion paths intact.
    if (emitted_uinput && engine_ && ic_ && !is_selection_deletion_ &&
        !is_address_bar && !ardia_direct && !clear_completion && !autofill_extra && !has_ctrl_alt &&
        !flags.testAny(fcitx::CapabilityFlag::PasswordOrSensitive) &&
        !key.states().test(fcitx::KeyState::Shift) &&
        engine_->keyboard().replace(*ic_, rust_session_, now_us)) {
        pacing_engine_.resetEditor();
        word_used_uinput_ = true;
        uncommitted_forward_count_ = 0;
        last_text_len_ = 0;
        verifier_.clearPending();
        hotkey_handler_.clearAutofix();
        logLatency(op_group_, op_start_us_, "REPLACE", "wayland-vk");
        op_start_us_ = 0;
        return true;
    }
#endif
    if (emitted_uinput) {
        if (clear_completion) doCommitString(" ");
        uinput_group_ = pgroup;
        if (is_address_bar && config::isChromiumApp(app)) {
            address_bar_hint_ = true;
        }
        if (utils::isLogEnabled() && isBrowser()) {
            utils::clakLog("[BROWSER] profile=" + op_group_ +
                           " flags=" + std::to_string(ic_->capabilityFlags().toInteger()) +
                           " valid=" + std::to_string(surr.isValid()) +
                           " stale=" + std::to_string(ardia_stale) +
                           " placeholder=" + std::to_string(ardia_placeholder) +
                           " draftjs_empty=" + std::to_string(draftjs_empty) +
                           " draftjs=" + std::to_string(is_draftjs) +
                           " clear_completion=" + std::to_string(clear_completion) +
                           " selection=" + std::to_string(has_selection) +
                           " extra=" + std::to_string(autofill_extra) +
                           " delay_ms=" + std::to_string(pacing.post_delay_ms) +
                           " gap_ms=" + std::to_string(pacing.gap_ms) +
                           " pre_ms=" + std::to_string(pre_delay) +
                           " verified=" + std::to_string(pacing_engine_.verifiedEdits()));
        }
        if (valid_surr && surr.cursor() < 1 && !config::isVSCodeApp(app) && !currentProfile()->preventsUinput()) {
            surr_cursor_underflow_count_++;
            if (surr_cursor_underflow_count_ >= 3) {
                verifier_.setRichTextEditor(true);
                if (isBrowser()) {
                    verifier_.setDraftJsEditor(true);
                }
                persistRuntimeQuirks(app, site);
            }
        } else if (surr.isValid() && surr.cursor() >= 1) {
            surr_cursor_underflow_count_ = 0;
        }
    }

    if (cmds.count == 1 && cmds.commands[0].cmd_type == CLAK_CMD_FORWARD_KEY) {
        if (track_ardia && !ardia_snapshot_.since_us) {
            ardia_snapshot_ = {now_us, surr.cursor(), fingerprint};
        }
        hotkey_handler_.clearAutofix();
        verifier_.clearPending();
        if (valid_surr) {
            last_text_len_ = surr.cursor() + 1;
        } else {
            last_text_len_ = 1;
        }
        if (!key_str.empty() && ((ardia_direct && sym >= 0x20 && sym < 0xff00 && !has_ctrl_alt) ||
            shouldDirectCommitPrintableKey(sym, has_ctrl_alt, fcitx::now(CLOCK_MONOTONIC)))) {
            doCommitString(key_str);
            logLatency(currentProfile()->name(), op_start_us_, "COMMIT");
            op_start_us_ = 0;
            return true;
        }
        uncommitted_forward_count_++;
        logLatency(classifyGroup(app, site, false, false), op_start_us_, "FORWARD", "forwardKey");
        op_start_us_ = 0;
        return false;
    }

    const char* af_del = clak_session_last_autofix_delete(rust_session_);
    const char* af_com = clak_session_last_autofix_commit(rust_session_);
    if (af_del && af_del[0] != '\0' && af_com) {
        hotkey_handler_.recordAutofix(af_del, utils::utf8CharCount(af_com), fcitx::now(CLOCK_MONOTONIC));
        utils::clakLog("handleKey: autocorrect applied: '" + std::string(af_del) +
                       "' -> '" + std::string(af_com) + "' (tap Shift to undo)");
    } else {
        hotkey_handler_.clearAutofix();
    }
    executeSessionCommands(cmds);
    last_text_len_ = 0;
    return true;
}

void ClakState::keyEvent(fcitx::KeyEvent& keyEvent) {
    if (ic_ && ic_->capabilityFlags().test(fcitx::CapabilityFlag::Password)) {
        reset(/*force=*/true);
        return;
    }

    std::string app = appKey();
    const auto& key = keyEvent.key();

    if (repeat_handler_.heldKey().sym != 0 && keyEvent.isRelease()) {
        repeat_handler_.cancel();
    }
    syncConfig();

    if (hotkey_handler_.handleKeyEvent(keyEvent, app)) {
        return;
    }
    if (keyEvent.isRelease()) {
        return;
    }

    bool is_ctrl = key.states().test(fcitx::KeyState::Ctrl);
    bool is_shift = key.states().test(fcitx::KeyState::Shift);
    bool is_alt = key.states().test(fcitx::KeyState::Alt);
    bool is_super = key.states().test(fcitx::KeyState::Super);
    bool has_ctrl_alt = is_ctrl || is_alt || is_super;
    uint32_t sym = key.sym();
    if (sym == 0 || sym == FcitxKey_None) {
        return;
    }
    std::string key_str = fcitx::Key::keySymToUTF8(key.sym());

    if (!engine_->isAppEnabled(app)) {
        reset(/*force=*/true);
        return;
    }

    auto* profile = currentProfile();
    if (!key.isModifier() && profile && profile->filterIncomingKey(sym, fcitx::now(CLOCK_MONOTONIC))) {
        keyEvent.filterAndAccept();
        return;
    }

    std::string fallback = (ic_ && ic_->capabilityFlags().test(fcitx::CapabilityFlag::Terminal))
                                ? "terminal"
                                : ((ic_ && !ic_->program().empty() && !de::isDesktopShell(ic_->program())) ? ic_->program() : "");
    modal_handler_.updateStatus(fallback);
    if (modal_handler_.handleKey(toKeyInfo(key), [this]() { reset(); })) {
        return;
    }

    bool is_cursor_move = key.isCursorMove() || (sym >= FcitxKey_Home && sym <= FcitxKey_End);
    bool is_plain_tab = (sym == FcitxKey_Tab || sym == FcitxKey_KP_Tab) && !has_ctrl_alt && !is_shift;
    bool is_special_nav = sym == FcitxKey_Escape ||
                          sym == FcitxKey_Delete || sym == FcitxKey_KP_Delete ||
                          sym == FcitxKey_ISO_Left_Tab ||
                          ((sym == FcitxKey_Tab || sym == FcitxKey_KP_Tab) && !is_plain_tab);

    if ((is_ctrl && !is_alt && (sym == FcitxKey_a || sym == FcitxKey_A)) ||
        (is_shift && is_cursor_move)) {
        last_selection_time_us_ = fcitx::now(CLOCK_MONOTONIC);
    }

    // ctrl+z undoes recent autocorrect or autofix
    bool is_ctrl_z = is_ctrl && !is_alt && !is_super && !key.states().test(fcitx::KeyState::Shift) &&
                     (sym == FcitxKey_z || sym == FcitxKey_Z);
    if (is_ctrl_z && hotkey_handler_.tryUndo(ic_)) {
        repeat_handler_.cancel();
        reset(/*force=*/true);
        keyEvent.filterAndAccept();
        return;
    }

    bool is_clean_backspace = (sym == FcitxKey_BackSpace) && !has_ctrl_alt && !is_shift;
    if (is_clean_backspace && last_uinput_finish_time_us_ > 0 &&
        (fcitx::now(CLOCK_MONOTONIC) - last_uinput_finish_time_us_) < 25000 &&
        apps::isSteamApp(app)) {
        utils::clakLog("keyEvent: steam post-deletion uinput bounce dropped delta=" +
                       std::to_string(fcitx::now(CLOCK_MONOTONIC) - last_uinput_finish_time_us_) + "us");
        keyEvent.filterAndAccept();
        return;
    }
    if (!isDeleting() && is_clean_backspace && in_flight_sentinel_count_ > 0 &&
        fcitx::now(CLOCK_MONOTONIC) <= sentinel_grace_until_us_) {
        in_flight_sentinel_count_--;
        keyEvent.filterAndAccept();
        return;
    }
    if (isDeleting() && currentBackspaceCount() < expectedBackspaces() && is_clean_backspace &&
        uinput::UinputTool::instance().acknowledgeEcho()) {
        if (!clak_session_on_backspace_received(rust_session_)) {
            pacing_engine_.observeDeletionEcho(uinput_group_, fcitx::now(CLOCK_MONOTONIC));
            return;
        }
        keyEvent.filterAndAccept();
        uint64_t t0 = uinput::UinputTool::instance().consume_sentinel_emit_time_us();
        uint64_t rtt_us = 0;
        if (t0 > 0) {
            uint64_t t1 = uinput::monotonic_now_us();
            if (t1 >= t0) {
                rtt_us = t1 - t0;
            }
        }
        finishUinputDeletion(rtt_us);
        return;
    }

    if (ic_) {
        caret_tracker_.onKeyEvent(sym, is_cursor_move, is_shift, has_ctrl_alt, is_special_nav, toSnapshot(ic_->surroundingText()));
    }

    if (has_ctrl_alt || is_cursor_move || is_special_nav) {
        repeat_handler_.cancel();
        if (profile) {
            profile->cancelCustomDeletion();
        }
        if (uinput_active_) {
            abortUinputDeletion(true);
        } else if (isDeleting()) {
            if (safety_timer_) {
                safety_timer_.reset();
            }
            if (commit_timer_) {
                commit_timer_.reset();
            }
            size_t exp = expectedBackspaces();
            size_t cur = currentBackspaceCount();
            if (exp > cur) {
                in_flight_sentinel_count_ = exp - cur;
                sentinel_grace_until_us_ = fcitx::now(CLOCK_MONOTONIC) + 500000;
            }
            is_address_bar_fix_ = false;
            is_selection_deletion_ = false;
            std::string p = pendingCommitString();
            if (!p.empty()) {
                doCommitString(p);
            }
        }
        reset(/*force=*/true);
        if (!is_shift && !is_super && isBrowser() &&
            ((is_ctrl && !is_alt && (sym == FcitxKey_l || sym == FcitxKey_L)) ||
             (is_alt && !is_ctrl && (sym == FcitxKey_d || sym == FcitxKey_D)))) {
            address_bar_hint_ = true;
        }

        if (sym == FcitxKey_BackSpace) {
            uint64_t now_us = fcitx::now(CLOCK_MONOTONIC);
            bool has_surrounding = ic_->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText);
            const auto& surr = ic_->surroundingText();
            bool has_selection = has_surrounding && surr.isValid() && (surr.cursor() != surr.anchor());
            bool recent_selection = (last_selection_time_us_ > 0) && (now_us - last_selection_time_us_ < 1500000);

            if (recent_selection || has_selection) {
                last_selection_time_us_ = 0;
                utils::clakLog("rapid selection backspace: forward clean BackSpace without modifiers");
                ic_->forwardKey(fcitx::Key(FcitxKey_BackSpace));
                keyEvent.filterAndAccept();
                return;
            }
        }

        if (is_cursor_move) {
            return;
        }

        bool is_delete = (sym == FcitxKey_Delete || sym == FcitxKey_KP_Delete);
        if (is_delete) {
            uint64_t now_us = fcitx::now(CLOCK_MONOTONIC);
            bool has_surrounding = ic_->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText);
            const auto& surr = ic_->surroundingText();
            bool has_selection = has_surrounding && surr.isValid() && (surr.cursor() != surr.anchor());
            bool recent_selection = (last_selection_time_us_ > 0) && (now_us - last_selection_time_us_ < 1500000);

            if (recent_selection || has_selection) {
                last_selection_time_us_ = 0;
                utils::clakLog("rapid selection delete: forward clean Delete without modifiers");
                ic_->forwardKey(fcitx::Key(static_cast<fcitx::KeySym>(sym)));
                keyEvent.filterAndAccept();
                return;
            }
        }
        return;
    }

    if (key.isModifier()) {
        repeat_handler_.cancel();
        return;
    }

    if (isDeleting() || (surr_lag_timer_ && !is_surr_lag_replaying_)) {
        repeat_handler_.cancel();
        collision_stats_.buffered_key_interruptions++;
        if (surr_lag_timer_ && !is_surr_lag_replaying_) {
            key_buffer_.push(toKeyInfo(key));
            keyEvent.filterAndAccept();
            return;
        }
        // Buffered input can change the pending replacement during replay.
        pacing_engine_.resetEditor();
        size_t exp = expectedBackspaces();
        size_t cur = currentBackspaceCount();
        auto cmds = clak_session_process_key(
            rust_session_,
            sym,
            key_str.c_str(),
            has_ctrl_alt,
            nullptr,
            0,
            0,
            CLAK_DELETION_UINPUT,
            0,
            0,
            0,
            0,
            0,
            0,
            fcitx::now(CLOCK_MONOTONIC));
        executeSessionCommands(cmds);
        if (!isDeleting() && exp > cur) {
            in_flight_sentinel_count_ = exp - cur;
            sentinel_grace_until_us_ = fcitx::now(CLOCK_MONOTONIC) + 500000;
        }
        keyEvent.filterAndAccept();
        return;
    }

    if (sym == FcitxKey_BackSpace) {
        last_selection_time_us_ = 0;
    }

    repeat_handler_.cancel();

    if (is_plain_tab || sym == FcitxKey_Return || sym == FcitxKey_KP_Enter) {
        address_bar_hint_ = false;
    }

    if (!isDeleting()) {
        op_start_us_ = fcitx::now(CLOCK_MONOTONIC);
    }

    if (handleKey(key)) {
        keyEvent.filterAndAccept();
        if (sym >= 0x20 && sym < 0xff00 && !has_ctrl_alt && sym != FcitxKey_BackSpace &&
            ((!ic_ || std::string(ic_->frontend()) != "mock") || repeat_handler_.enableRepeatForMock())) {
            repeat_handler_.arm(
                makeFcitxTimerScheduler(engine_->instance()->eventLoop()),
                toKeyInfo(key),
                [this](const platform::KeyEventInfo& k) {
                    if (isDeleting()) {
                        repeat_handler_.defer(10000);
                        return;
                    }
                    if (!handleKey(toFcitxKey(k))) {
                        if (!k.utf8.empty()) {
                            doCommitString(k.utf8);
                        }
                    }
                }
            );
        } else {
            repeat_handler_.cancel();
        }
    } else {
        repeat_handler_.cancel();
    }
}

} // namespace ime
} // namespace clak
