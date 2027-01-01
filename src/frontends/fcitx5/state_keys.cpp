#include "state.h"
#include "edit_route.h"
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
    edit_probe_.end();
    if (key.isModifier()) {
        return false;
    }

    uint64_t now_us = fcitx::now(CLOCK_MONOTONIC);
#ifdef CLAK_HAVE_WAYLAND_VK
    const bool rapid_key = last_key_time_us_ && now_us - last_key_time_us_ < 40000;
#endif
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
    auto* profile = currentProfile();
    const bool keyboard = profile_keyboard_ && !profile->hasCustomDeletion() &&
                          !profile->erasesWithCommittedDel();
    bool is_draftjs = !keyboard && isDraftJsEditor();
    bool is_gecko = !keyboard && config::isGeckoApp(app);

    bool has_surrounding = profile->allowsSurroundingText() &&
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
                               (keyboard || config::isDraftJsSite(site)) && !flags.test(fcitx::CapabilityFlag::Url);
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
            resetComposition(/*force=*/true);
            return false;
        }
    }

    if (profile->preventsUinput()) {
        verifier_.setRichTextEditor(false);
        verifier_.setDraftJsEditor(false);
    } else if (!keyboard && !is_gecko && has_surrounding && surr.isValid()) {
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
                      (keyboard || !verifier_.isRichTextEditor());
    bool use_surrounding = valid_surr && profile->allowsSurroundingText();

    // detect xterm.js in vscode / electron ides (invalid or frozen surrounding cursor)
    bool is_printable = (!key_str.empty() && sym < 0xff00);
    bool is_bs_on_text = (sym == FcitxKey_BackSpace && surr.cursor() > 0);
    if (!keyboard && !profile->preventsUinput() && config::isVSCodeApp(app) && !has_ctrl_alt) {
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
                    use_surrounding = profile->allowsSurroundingText();
                    utils::clakLog("handleKey: surrounding cursor resumed moving in app=" + app + ", restored surrounding text");
                }
            }
            last_surr_cursor_ = surr.cursor();
            last_surr_text_len_ = surr.text().size();
        }
    }

    bool skip_verify = keyboard || is_gecko || profile->preventsUinput();
    if (verifier_.isPending() && use_surrounding && !skip_verify) {
        bool was_draft = verifier_.isDraftJsEditorDirect();
        verifier_.verify(toSnapshot(surr));
        if (!was_draft && verifier_.isDraftJsEditorDirect()) {
            pacing_engine_.onIncident(pacing::PacingGroup::WebDraftJs,
                                      pacing::IncidentType::SurroundingMismatch,
                                      fcitx::now(CLOCK_MONOTONIC),
                                      last_key_interval_us_);
        }
        persistRuntimeQuirks(app, site);
        is_draftjs = !keyboard && isDraftJsEditor();
        profile = currentProfile();
        use_surrounding = profile->allowsSurroundingText() && valid_surr && !verifier_.isRichTextEditor() && !is_draftjs;
    } else if (verifier_.isPending()) {
        verifier_.clearPending();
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

    const bool is_address_bar = profile_autofill_;
    bool has_autofill_selection = isAutofillCertain(surr);

    const bool recent_selection = last_selection_time_us_ && now_us - last_selection_time_us_ < 1500000;
    const bool has_selection = surr.isValid() && surr.cursor() != surr.anchor();
    is_selection_deletion_ = recent_selection || has_selection;
    is_address_bar_fix_ = is_address_bar;
    const bool completion = ardia_palette || is_address_bar || has_autofill_selection;
    EditField field;
    edit_wait_.setAdaptive(clak_config_get_adaptive_pacing(engine_->config()));
    field.keyboardReady = keyboard;
    field.selected = is_selection_deletion_;
    field.completion = ardia_direct || has_autofill_selection;
    field.modified = has_ctrl_alt || key.states().test(fcitx::KeyState::Shift);
    field.sensitive = flags.testAny(fcitx::CapabilityFlag::PasswordOrSensitive);
    field.browserBackspace = isBrowser() && sym == FcitxKey_BackSpace;
    field.committedDel = profile_->erasesWithCommittedDel();
    field.custom = profile_->hasCustomDeletion();
    field.surrounding = use_surrounding;
    field.requireKeys = completion || (!field.ordinaryKeyboard() && shouldUseUinput(use_surrounding, 0, surr));
    const auto preferred = field.route();
    // A bounded fallback applies only to future ordinary keyboard edits.
    // Never route a selection, a shortcut or an in-flight edit through it.
    const auto route = edit_wait_.select(preferred, completion,
        edit_wait_.fallback() && uinput::UinputTool::instance().directAvailable());
    const auto deletion_mode = sessionMode(route);
    const bool clear_completion = ardia_palette && route == EditRoute::Uinput;
    const uint32_t autofill_extra = has_autofill_selection || clear_completion;
    op_group_ = completion ? "address-bar" : "editor";

    uint64_t safety_timeout_us = (deletion_mode == CLAK_DELETION_FORWARD_BS)
                                     ? 20000ULL
                                     : (is_selection_deletion_ ? config::kSelectionDeletionTimeoutUs : config::kSafetyTimeoutUs);

#ifdef CLAK_HAVE_WAYLAND_VK
    // During a burst, an editor may report a prefix from several keys ago.
    // Let the engine continue its own word instead of rebuilding from that
    // partial snapshot. The scheduler still reads the real caret for feedback.
    if (rapid_key && route == EditRoute::Keyboard && !is_address_bar &&
        ((sym >= 'a' && sym <= 'z') || (sym >= 'A' && sym <= 'Z'))) {
        surr_text = nullptr;
        cursor = anchor = 0;
    }
#endif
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
        0, 0, 0, 0, // resolve pacing only if a real uinput batch is needed
        safety_timeout_us,
        now_us);

    size_t batch = 0;
    for (size_t i = 0; i < cmds.count; ++i) {
        if (cmds.commands[i].cmd_type == CLAK_CMD_EMIT_UINPUT_BACKSPACE) {
            batch = cmds.commands[i].count;
            break;
        }
    }
#ifdef CLAK_HAVE_WAYLAND_VK
    if (batch && route == EditRoute::Keyboard)
        edit_wait_.track(utils::isLogEnabled() ? &engine_->editStats() : nullptr);
    if (batch && route == EditRoute::Keyboard &&
        (!is_address_bar || (valid_surr && cursor == surr.cursor() && anchor == cursor &&
                             cursor == utils::utf8CharCount(surr.text()) &&
                             clak_session_matches_keyboard_suffix(rust_session_, surr_text))) &&
        engine_->keyboard().replace(*ic_, rust_session_, now_us, edit_wait_, delivery_)) {
        armEditTimer(1000);
        pacing_engine_.resetEditor();
        word_used_uinput_ = false;
        uncommitted_forward_count_ = 0;
        last_text_len_ = 0;
        verifier_.clearPending();
        hotkey_handler_.clearAutofix();
        logLatency(op_group_, op_start_us_, "REPLACE", "wayland-vk");
        op_start_us_ = 0;
        return true;
    }
#endif
    const bool readable = has_surrounding && surr.isValid() && !has_selection &&
        !field.sensitive && !completion && !ardia_direct && !draftjs_empty;
    KeyTiming timing{};
    // A plain letter or space can be the first observation of the preceding
    // replacement. Consume it before the next edit changes the visible prefix.
    if (!batch && pacing_engine_.awaitingEditorFeedback()) {
        if (readable) pacing_engine_.editorPacing(uinput_group_, surr.text(), surr.cursor(), now_us);
        else pacing_engine_.resetEditor();
    }
    if (batch) {
        if (route != preferred) edit_wait_.usedFallback();
        timing = prepareUinput(now_us, batch, readable, completion || ardia_direct, clear_completion);
        const auto& [pacing, pre_delay] = timing;
        // Hidden inline completion consumes the first Backspace.
        if (clear_completion) doCommitString(" ");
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
        if (!keyboard && valid_surr && surr.cursor() < 1 && !config::isVSCodeApp(app) && !currentProfile()->preventsUinput()) {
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
            logLatency(op_group_, op_start_us_, "COMMIT");
            op_start_us_ = 0;
            return true;
        }
        uncommitted_forward_count_++;
        logLatency(op_group_, op_start_us_, "FORWARD", "forwardKey");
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
    executeSessionCommands(cmds, batch ? &timing : nullptr, batch && preferred == EditRoute::Keyboard);
    last_text_len_ = 0;
    return true;
}

void ClakState::keyEvent(fcitx::KeyEvent& event) {
    if ((edit_wait_.active() || !deferred_keys_.empty()) && deferKey(event)) return;
    dispatchKey(event);
}

void ClakState::dispatchKey(fcitx::KeyEvent& keyEvent) {
    if (ic_ && ic_->capabilityFlags().test(fcitx::CapabilityFlag::Password)) {
        reset(/*force=*/true);
        return;
    }

    std::string app = appKey();
    const auto key = typingKey(keyEvent);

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

    if (isDeleting()) {
        repeat_handler_.cancel();
        collision_stats_.buffered_key_interruptions++;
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
                    // A repeat tick is generated locally, outside keyEvent().
                    if (edit_wait_.watching() || !deferred_keys_.empty() ||
                        edit_wait_.remaining(ic_->surroundingText(), fcitx::now(CLOCK_MONOTONIC))) return;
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
