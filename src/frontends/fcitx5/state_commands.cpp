#include "state.h"
#include "engine.h"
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


void ClakState::doCommitString(const std::string& text) {
    if (text.empty()) return;
    doCommitDirect(text);
}

void ClakState::doCommitDirect(const std::string& text) {
    if (text.empty()) return;
    last_commit_time_us_ = fcitx::now(CLOCK_MONOTONIC);
    uncommitted_forward_count_ = 0;
    if (ic_) {
        ic_->commitString(text);
    }
}

bool ClakState::shouldDirectCommitPrintableKey(uint32_t sym, bool has_ctrl_alt, uint64_t now_us) {
    if (has_ctrl_alt || sym < 0x20 || sym >= 0xff00) {
        return false;
    }
    auto* profile = currentProfile();
    if (profile && profile->directCommitPrintableKey()) {
        return true;
    }
    // keep printable keys on commitString within 50ms of a commit on D-Bus frontends
    // so a fast forwarded key cannot overtake the preceding commitString over IPC
    if (ic_ && ic_->frontend() && last_commit_time_us_ > 0 && now_us >= last_commit_time_us_ &&
        (now_us - last_commit_time_us_) < 50000ULL) {
        std::string_view fe(ic_->frontend());
        if (fe == "dbus" || fe == "ibus") {
            return true;
        }
    }
    return false;
}

void ClakState::forwardBackspacePressRelease(size_t count) {
    if (!ic_ || count == 0) return;
    // x11/wayland keycode 22 matches evdev KEY_BACKSPACE (14 + 8)
    const fcitx::Key bs_key(FcitxKey_BackSpace, fcitx::KeyStates(), 22);
    for (size_t i = 0; i < count; ++i) {
        ic_->forwardKey(bs_key, false);
        ic_->forwardKey(bs_key, true);
    }
}

bool ClakState::scheduleForwardBackspaceFallback(size_t count, const std::string& commit_str, const std::string& app) {
    (void)commit_str;
    (void)app;
    repeat_handler_.cancel();
    uint64_t delay_us = std::min<uint64_t>(20000ULL, 8000ULL + count * 2000ULL);
    auto cmds = clak_session_switch_to_forward_fallback(rust_session_, delay_us);
    executeSessionCommands(cmds, nullptr, true);
    return true;
}


void ClakState::executeSessionCommands(const ClakSessionCommandList& list, const KeyTiming* timing, bool fallback) {
    if (!list.commands || list.count == 0) return;
    auto measure = [&](EditRoute route, size_t erased, const std::string& added) {
        if (!ic_ || !engine_ || !utils::isLogEnabled() ||
            ic_->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive)) return;
        edit_probe_.begin(engine_->editStats(), route, ic_->surroundingText(), erased, added,
                          fcitx::now(CLOCK_MONOTONIC), fallback);
    };
    for (size_t i = 0; i < list.count; ++i) {
        const auto& cmd = list.commands[i];
        switch (cmd.cmd_type) {
            case CLAK_CMD_FORWARD_KEY: {
                if (ic_) {
                    if (shouldDirectCommitPrintableKey(cmd.sym, false, fcitx::now(CLOCK_MONOTONIC))) {
                        std::string s = fcitx::Key::keySymToUTF8(static_cast<fcitx::KeySym>(cmd.sym));
                        if (!s.empty()) {
                            doCommitDirect(s);
                            break;
                        }
                    }
                    ic_->forwardKey(fcitx::Key(static_cast<fcitx::KeySym>(cmd.sym)));
                }
                break;
            }
            case CLAK_CMD_COMMIT_STRING: {
                if (cmd.text && cmd.text[0] != '\0') {
                    if (cmd.text[0] == '\x7f') {
                        const auto erased = std::string_view(cmd.text).find_first_not_of('\x7f');
                        if (erased != std::string_view::npos)
                            measure(EditRoute::CommittedDel, erased, cmd.text + erased);
                    }
                    doCommitDirect(cmd.text);
                }
                break;
            }
            case CLAK_CMD_DELETE_SURROUNDING: {
                if (ic_) {
                    const auto& surr = ic_->surroundingText();
                    if (surr.isValid() && surr.cursor() < cmd.count) {
                        utils::clakLog("WARNING: surr.cursor()=" + std::to_string(surr.cursor()) +
                                       " < count=" + std::to_string(cmd.count) +
                                       ", skipping deleteSurroundingText to prevent compositor crash!");
                        std::string to_commit = "";
                        if (i + 1 < list.count && list.commands[i + 1].cmd_type == CLAK_CMD_COMMIT_STRING) {
                            to_commit = list.commands[i + 1].text ? list.commands[i + 1].text : "";
                        }
                        scheduleForwardBackspaceFallback(cmd.count, to_commit, appKey());
                    } else {
                        const auto* next = i + 1 < list.count ? &list.commands[i + 1] : nullptr;
                        const std::string expectedCommit = next && next->cmd_type == CLAK_CMD_COMMIT_STRING &&
                            next->text ? next->text : "";
                        measure(EditRoute::Surrounding, cmd.count, expectedCommit);
                        if (surr.isValid() && surr.cursor() >= cmd.count) {
                            std::string wordBefore = utils::extractWordBeforeCursor(surr.text(), surr.cursor());
                            verifier_.setExpectation(wordBefore, cmd.count, expectedCommit);
                            if (verifier_.isPending() && ic_->hasFocus()) {
                                edit_wait_.start(surr, cmd.count, expectedCommit, fcitx::now(CLOCK_MONOTONIC));
                            }
                        }
                        ic_->deleteSurroundingText(cmd.offset, cmd.count);
                        logLatency(op_group_, op_start_us_, "REPLACE", "surrounding");
                        op_start_us_ = 0;
                    }
                }
                break;
            }
            case CLAK_CMD_EMIT_UINPUT_BACKSPACE: {
                const auto pacing = timing ? timing->pacing
                    : apps::UinputPacing{cmd.post_delay_ms, cmd.gap_ms, cmd.hold_us};
                const auto pre = timing ? timing->pre_delay : cmd.pre_delay_ms;
                const size_t window = pacing_engine_.beginBurst(
                    uinput_group_, cmd.count, pre, pacing.post_delay_ms,
                    pacing.gap_ms, pacing.hold_us, fcitx::now(CLOCK_MONOTONIC));
                if (!uinput::UinputTool::instance().send_backspace(
                        cmd.count, pacing.post_delay_ms, pre, pacing.gap_ms, pacing.hold_us, window)) {
                    pacing_engine_.resetEditor();
                    utils::clakLog("ERROR: uinput send_backspace failed! app=" + appKey());
                    uint64_t delay_us = std::min<uint64_t>(20000ULL, 8000ULL + cmd.count * 2000ULL);
                    auto fallback_cmds = clak_session_switch_to_forward_fallback(rust_session_, delay_us);
                    executeSessionCommands(fallback_cmds, nullptr, true);
                    return;
                }
                if (utils::isLogEnabled())
                    measure(EditRoute::Uinput, cmd.count ? cmd.count - 1 : 0, pendingCommitString());
                uinput_active_ = true;
                word_used_uinput_ = true;
                break;
            }
            case CLAK_CMD_START_TIMER: {
                if (!engine_ || !engine_->instance()) break;
                if (cmd.timer_id == CLAK_TIMER_SAFETY) {
                    const uint64_t deadline_us = fcitx::now(CLOCK_MONOTONIC) + pacing_engine_.burstTimeout(cmd.delay_us);
                    safety_timer_ = engine_->instance()->eventLoop().addTimeEvent(
                        CLOCK_MONOTONIC,
                        deadline_us,
                        1000,
                        [this, deadline_us](fcitx::EventSourceTime*, uint64_t) {
                            if (safety_timer_) safety_timer_.reset();
                            if (isDeleting()) {
                                handleSafetyTimeout(deadline_us);
                            }
                            return true;
                        }
                    );
                } else if (cmd.timer_id == CLAK_TIMER_COMMIT) {
                    commit_timer_ = engine_->instance()->eventLoop().addTimeEvent(
                        CLOCK_MONOTONIC,
                        fcitx::now(CLOCK_MONOTONIC) + cmd.delay_us,
                        1000,
                        [this](fcitx::EventSourceTime*, uint64_t) {
                            if (commit_timer_) commit_timer_.reset();
                            executeSessionCommands(clak_session_on_timer_fired(
                                rust_session_, CLAK_TIMER_COMMIT, fcitx::now(CLOCK_MONOTONIC)));
                            return true;
                        }
                    );
                }
                break;
            }
            case CLAK_CMD_CANCEL_TIMER: {
                if (cmd.timer_id == CLAK_TIMER_SAFETY) {
                    if (uinput_active_ && safety_timer_) uinput::UinputTool::instance().cancel_pending();
                    uinput_active_ = false;
                    safety_timer_.reset();
                } else if (cmd.timer_id == CLAK_TIMER_COMMIT && commit_timer_) {
                    commit_timer_.reset();
                }
                break;
            }
            case CLAK_CMD_FORWARD_BACKSPACE: {
                if (utils::isLogEnabled()) measure(EditRoute::Forward, cmd.count, pendingCommitString());
                forwardBackspacePressRelease(cmd.count);
                break;
            }
            case CLAK_CMD_START_CUSTOM_DELETION: {
                if (currentProfile() && engine_ && engine_->instance()) {
                    measure(EditRoute::Custom, cmd.count, cmd.text ? cmd.text : "");
                    currentProfile()->startCustomDeletion(
                        makeFcitxTimerScheduler(engine_->instance()->eventLoop()),
                        [this](uint32_t sym, uint32_t keycode, bool is_release) {
                            if (ic_) {
                                ic_->forwardKey(fcitx::Key(static_cast<fcitx::KeySym>(sym), fcitx::KeyStates(), keycode), is_release);
                            }
                        },
                        cmd.count,
                        cmd.text ? cmd.text : "",
                        [this](const std::string& str) { doCommitDirect(str); },
                        [this]() {
                            executeSessionCommands(clak_session_on_sentinel_received(
                                rust_session_, fcitx::now(CLOCK_MONOTONIC)));
                        }
                    );
                }
                break;
            }
        }
    }
}


} // namespace ime
} // namespace clak
