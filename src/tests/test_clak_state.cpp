#include <gtest/gtest.h>
#include <fcitx/instance.h>
#include <fcitx-utils/event.h>
#include "mock_input_context.h"
#include "state.h"
#include "edit_route.h"
#include "engine.h"
#include "core.h"
#include "platform/uinput.h"
#include "platform/window_info.h"
#include "apps/modal_editor.h"
#include "config/sites.h"
#include "config/config.h"
#include "platform/text_utils.h"

namespace clak {
namespace test {

class ClakStateTest : public ::testing::Test {
protected:
    void SetUp() override {
        int argc = 1;
        char arg0[] = "clak_test";
        char* argv[] = {arg0, nullptr};
        instance_ = std::make_unique<fcitx::Instance>(argc, argv);
        engine_ = std::make_unique<ClakEngine>(instance_.get());
        engine_->setConfigForTest(clak_config_default());
        uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t) {
            return true;
        });
        platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Standard Page", 1234});
    }

    void TearDown() override {
        uinput::UinputTool::instance().clearMockHandler();
        platform::clearMockActiveWindow();
        engine_.reset();
        instance_.reset();
    }

    std::unique_ptr<fcitx::Instance> instance_;
    std::unique_ptr<ClakEngine> engine_;
};

TEST_F(ClakStateTest, GivenGeckoApp_AlwaysRoutesToUinput) {
    // gecko apps like zen must always route deletions to uinput
    platform::setMockActiveWindow(platform::WindowInfo{"zen", "Zen Browser", 1234});
    MockInputContext ic(instance_->inputContextManager(), "zen");
    ime::ClakState state(engine_.get(), &ic);

    EXPECT_TRUE(state.isGecko());

    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs_sent = count;
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    usleep(15000);
    ic.typeChar('d', &state);

    // expect 2 backspaces: 1 real + 1 sentinel loopback
    EXPECT_EQ(uinput_bs_sent, 2);
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_TRUE(state.isDeleting());

    // feed 2 sentinel backspaces to complete the uinput deletion
    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);

    EXPECT_FALSE(state.isDeleting());
    ASSERT_EQ(ic.commits.size(), 1);
    EXPECT_EQ(ic.commits.back(), "đ");
}

TEST_F(ClakStateTest, GivenStaleSurroundingText3TimesInRow_FallsBackToUinput) {
    // rich text editors with stale surrounding text must switch to uinput after 3 mismatches
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ime::ClakState state(engine_.get(), &ic);

    EXPECT_FALSE(state.isGecko());
    EXPECT_FALSE(state.isRichTextEditor());
    EXPECT_EQ(state.mismatchCount(), 0);

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    ic.auto_update_surrounding = true;

    for (int i = 0; i < 3; ++i) {
        state.reset();
        ic.clearHistory();
        ic.setSurrounding("", 0, 0);
        ic.typeChar('d', &state);
        ic.typeChar('d', &state);
        // editor provides stale text instead of composed đ
        ic.setSurrounding("stale", 5, 5);
        ic.typeChar(' ', &state);
        EXPECT_EQ(state.mismatchCount(), i + 1);
    }

    EXPECT_TRUE(state.isRichTextEditor());

    // 4th replacement should automatically use uinput instead of surrounding text
    state.reset();
    ic.clearHistory();
    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    usleep(15000);
    ic.typeChar('d', &state);

    EXPECT_GT(uinput_calls, 0);
    EXPECT_TRUE(ic.deletions.empty());
}

TEST_F(ClakStateTest, GivenSentinelNeverArrives_SafetyTimerFires_AbortsReplacement) {
    platform::setMockActiveWindow(platform::WindowInfo{"zen", "Zen Browser", 1234});
    MockInputContext ic(instance_->inputContextManager(), "zen");
    ic.auto_update_surrounding = true;
    ime::ClakState state(engine_.get(), &ic);

    uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t) {
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    usleep(15000);
    ic.typeChar('d', &state);

    EXPECT_TRUE(state.isDeleting());
    EXPECT_EQ(state.pendingCommitString(), "đ");
    const auto text_before_timeout = ic.surroundingText().text();
    ic.typeString("xy", &state);
    ASSERT_EQ(state.bufferedKeysCount(), 2u);

    // run event loop on the same thread with an exit timer after safety timer
    auto exit_timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC,
        fcitx::now(CLOCK_MONOTONIC) + config::kSafetyTimeoutUs + 100000,
        0,
        [this](fcitx::EventSourceTime*, uint64_t) {
            instance_->eventLoop().exit();
            return true;
        }
    );
    instance_->eventLoop().exec();

    EXPECT_FALSE(state.isDeleting());
    EXPECT_TRUE(state.pendingCommitString().empty());
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    EXPECT_TRUE(ic.commits.empty());
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_EQ(ic.surroundingText().text(), text_before_timeout + "xy");
}

TEST_F(ClakStateTest, GivenKeysBufferedDuringDelete_ReplaysInOriginalOrder) {
    // keystrokes typed while uinput is deleting must buffer and replay in order
    platform::setMockActiveWindow(platform::WindowInfo{"zen", "Zen Browser", 1234});
    MockInputContext ic(instance_->inputContextManager(), "zen");
    ime::ClakState state(engine_.get(), &ic);

    uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t) {
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    usleep(15000);
    ic.typeChar('d', &state);

    EXPECT_TRUE(state.isDeleting());

    // type while deleting is in progress
    ic.typeChar(' ', &state);
    ic.typeChar('b', &state);
    ic.typeChar('a', &state);

    EXPECT_EQ(state.bufferedKeysCount(), 3);
    EXPECT_TRUE(ic.commits.empty());

    // sentinels arrive, completing deletion and triggering replay
    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);

    EXPECT_FALSE(state.isDeleting());
    // Pending commit and buffered forward keys are batched into a single commit to prevent Wayland overwrites
    ASSERT_EQ(ic.commits.size(), 1);
    EXPECT_EQ(ic.commits[0], "đ ba");
}

TEST_F(ClakStateTest, GivenTieengs_WhenKeysArriveDuringUinputDeletion) {
    platform::setMockActiveWindow(platform::WindowInfo{"kitty", "kitty", 1234});
    MockInputContext ic(instance_->inputContextManager(), "kitty");
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurroundingEnabled(false);

    std::vector<std::string> event_order;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        event_order.push_back("uinput_bs_" + std::to_string(count));
        return true;
    });
    ic.on_commit = [&](const std::string& text) {
        event_order.push_back("commit_" + text);
    };

    ic.typeChar('t', &state);
    ic.typeChar('i', &state);
    ic.typeChar('e', &state);
    ic.typeChar('e', &state);

    EXPECT_TRUE(state.isDeleting());
    EXPECT_EQ(event_order.size(), 1u);
    EXPECT_EQ(event_order[0], "uinput_bs_2");

    ic.typeChar('n', &state);
    ic.typeChar('g', &state);
    ic.typeChar('s', &state);

    EXPECT_EQ(state.bufferedKeysCount(), 3u);

    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);

    // in-memory absorption: deletions absorbed without sending new backspaces over uinput
    ASSERT_EQ(event_order.size(), 2u);
    EXPECT_EQ(event_order[1], "commit_ếng");
    EXPECT_FALSE(state.isDeleting());
}

TEST_F(ClakStateTest, GivenStaleSurroundingTextAfterReplacement_DoesNotResetOnToneKey) {
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Chrome", 1234});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("te", 2, 2);
    ic.typeChar('t', &state);
    ic.typeChar('e', &state);
    ic.typeChar('e', &state);

    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ê");

    // stale surrounding text simulation
    ic.setSurrounding("te", 2, 2);
    ic.clearHistory();
    ic.typeChar('s', &state);

    EXPECT_FALSE(ic.deletions.empty());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits[0], "ế");
}

TEST_F(ClakStateTest, GivenStaleSurroundingTextLaggingTwoKeys_DoesNotResetOnTieengs) {
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Chrome", 1234});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("tie", 3, 3);
    ic.typeChar('t', &state);
    ic.typeChar('i', &state);
    ic.typeChar('e', &state);
    ic.typeChar('e', &state);

    // stale surrounding text simulation
    ic.setSurrounding("tie", 3, 3);
    ic.typeChar('n', &state);
    ic.setSurrounding("tie", 3, 3);
    ic.typeChar('g', &state);
    ic.setSurrounding("tie", 3, 3);
    ic.clearHistory();
    ic.typeChar('s', &state);

    ASSERT_FALSE(ic.commits.empty());
    EXPECT_NE(ic.commits[0], "s");
}

TEST_F(ClakStateTest, GivenChromiumNormalPage_UsesSurroundingText) {
    // normal browser page with valid surrounding text should use surrounding text deletion
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ic.auto_update_surrounding = true;
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    usleep(15000);
    ic.typeChar('d', &state);

    EXPECT_FALSE(ic.deletions.empty());
    EXPECT_EQ(ic.deletions[0].first, -1);
    EXPECT_EQ(ic.deletions[0].second, 1);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits[0], "đ");
}

TEST_F(ClakStateTest, GivenGnomeFallbackApp_DetectsGuiEditorWithoutCompositorPid) {
    // gui editors like neovide or gvim on gnome should be detected even without window pid
    platform::setMockActiveWindow(platform::WindowInfo{"", "", 0});
    platform::WindowInfo win = platform::getActiveWindow("neovide");
    EXPECT_EQ(win.win_class, "neovide");
    EXPECT_EQ(win.pid, 0);
    EXPECT_TRUE(platform::isEditorActive(win));
}

TEST_F(ClakStateTest, GivenGnomeFallbackApp_PopulatesTerminalClass) {
    // fallback app should populate terminal class when hyprland socket is absent
    platform::setMockActiveWindow(platform::WindowInfo{"", "", 0});
    platform::WindowInfo win = platform::getActiveWindow("gnome-terminal-server");
    EXPECT_EQ(win.win_class, "gnome-terminal-server");
}

TEST_F(ClakStateTest, GivenX11TemporaryContextFallback_DoesNotAcceptTemporaryName) {
    // temporary context names like ctx_... on x11 must not be treated as real app class
    platform::clearWindowCache();
    platform::clearMockActiveWindow();
    platform::WindowInfo win = platform::getActiveWindow("ctx_12345");
    EXPECT_NE(win.win_class, "ctx_12345");
}

TEST_F(ClakStateTest, GivenAppModeRules_AppliesCorrectProfile) {
    // app mode 1 (uinput) must force uinput
    auto p1 = apps::createAppProfile("myapp", "", false, false, false, 1);
    EXPECT_TRUE(p1->forcesUinput());

    // app mode 2 (surrounding) must allow surrounding and prevent uinput
    auto p2 = apps::createAppProfile("myapp", "", false, false, false, 2);
    EXPECT_TRUE(p2->allowsSurroundingText());
    EXPECT_TRUE(p2->preventsUinput());

    // app mode 2 in browser ignores autofill flag and uses meta profile
    auto p_browser_mode2 = apps::createAppProfile("google-chrome", "example.com", true, false, false, 2);
    EXPECT_EQ(p_browser_mode2->name(), "Meta-SurroundingText");
    EXPECT_NE(p_browser_mode2->name(), "address-bar");

    // app mode 0 (auto) uses standard default profile
    auto p0 = apps::createAppProfile("myapp", "", false, false, false, 0);
    EXPECT_FALSE(p0->forcesUinput());
}

TEST_F(ClakStateTest, GivenXTerminalEmul_RecognizedAsTerminalAndEditorWhenTitleMatches) {
    EXPECT_TRUE(config::isTerminalApp("x-terminal-emul"));
    EXPECT_TRUE(config::isTerminalApp("x-terminal-emulator"));
    EXPECT_TRUE(apps::isVteTerminalApp("gnome-terminal"));
    EXPECT_TRUE(apps::isVteTerminalApp("gnome-terminal-server"));
    EXPECT_TRUE(apps::isVteTerminalApp("x-terminal-emulator"));
    EXPECT_TRUE(apps::isVteTerminalApp("tilix"));
    EXPECT_TRUE(apps::isVteTerminalApp("terminator"));
    platform::WindowInfo win{"x-terminal-emul", "nvim main.rs", 1234};
    EXPECT_TRUE(platform::isEditorActive(win));
}

TEST_F(ClakStateTest, GivenCtrlShift_TogglesEnabledState) {
    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ime::ClakState state(engine_.get(), &ic);
    EXPECT_TRUE(engine_->isAppEnabled("test-app"));

    // strict ctrl then shift toggles off
    ic.sendKey(FcitxKey_Control_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyState::Ctrl, false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyState::Ctrl, true, &state);
    EXPECT_FALSE(engine_->isAppEnabled("test-app"));
    fcitx::InputMethodEntry dummy_entry("clak", "Clak", "vi", "clak");
    EXPECT_EQ(engine_->subModeLabelImpl(dummy_entry, ic), "EN");

    // reverse order shift then ctrl must not toggle
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Control_L, fcitx::KeyState::Shift, false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyState::Ctrl, true, &state);
    ic.sendKey(FcitxKey_Control_L, fcitx::KeyStates(), true, &state);
    EXPECT_FALSE(engine_->isAppEnabled("test-app"));

    // shift+enter followed by ctrl+v must not toggle
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Return, fcitx::KeyState::Shift, false, &state);
    ic.sendKey(FcitxKey_Return, fcitx::KeyState::Shift, true, &state);
    ic.sendKey(FcitxKey_Control_L, fcitx::KeyState::Shift, false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyState::Ctrl, true, &state);
    ic.sendKey(FcitxKey_v, fcitx::KeyState::Ctrl, false, &state);
    ic.sendKey(FcitxKey_v, fcitx::KeyState::Ctrl, true, &state);
    ic.sendKey(FcitxKey_Control_L, fcitx::KeyStates(), true, &state);
    EXPECT_FALSE(engine_->isAppEnabled("test-app"));

    // ctrl then shift toggles back on
    ic.sendKey(FcitxKey_Control_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyState::Ctrl, false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyState::Ctrl, true, &state);
    EXPECT_TRUE(engine_->isAppEnabled("test-app"));
    EXPECT_EQ(engine_->subModeLabelImpl(dummy_entry, ic), "VI");

    // combo with other key (ctrl+shift+t) must not toggle
    ic.sendKey(FcitxKey_Control_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyState::Ctrl, false, &state);
    ic.sendKey(FcitxKey_t, fcitx::KeyStates(fcitx::KeyState::Ctrl) | fcitx::KeyState::Shift, false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyState::Ctrl, true, &state);
    ic.sendKey(FcitxKey_Control_L, fcitx::KeyStates(), true, &state);
    EXPECT_TRUE(engine_->isAppEnabled("test-app"));
}

TEST_F(ClakStateTest, GivenVowelAndHoldingToneKey_RepeatsCharacter) {
    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.setSurrounding("", 0, 0);
    ic.auto_update_surrounding = true;
    ime::ClakState state(engine_.get(), &ic);
    state.setEnableRepeatForMock(true);

    // type a then press s
    ic.sendKey(FcitxKey_a, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_a, fcitx::KeyStates(), true, &state);
    ic.sendKey(FcitxKey_s, fcitx::KeyStates(), false, &state);

    // initial press of s produces á and arms repeat timer
    EXPECT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "á");
    EXPECT_EQ(state.heldKey().sym(), FcitxKey_s);

    // first repeat tick untoggles á to as
    state.onRepeatTimer();
    EXPECT_EQ(ic.commits.back(), "as");
    EXPECT_TRUE(state.isRepeating());

    // subsequent repeat ticks append repeating s
    state.onRepeatTimer();
    EXPECT_EQ(ic.commits.back(), "s");

    state.onRepeatTimer();
    EXPECT_EQ(ic.commits.back(), "s");

    // release s cancels repeat
    ic.sendKey(FcitxKey_s, fcitx::KeyStates(), true, &state);
    EXPECT_EQ(state.heldKey().sym(), 0);
    EXPECT_FALSE(state.isRepeating());
}

TEST_F(ClakStateTest, GivenSteamApp_UsesForwardBackspaceWithTimer) {
    // steam app uses forward backspace and delayed commit instead of uinput
    platform::setMockActiveWindow(platform::WindowInfo{"steamwebhelper", "Steam", 1234});
    MockInputContext ic(instance_->inputContextManager(), "steamwebhelper");
    ime::ClakState state(engine_.get(), &ic);

    EXPECT_TRUE(state.isSteam());
    EXPECT_TRUE(config::isSteamApp("steam"));
    EXPECT_TRUE(config::isSteamApp("steamwebhelper"));
    EXPECT_TRUE(config::isSteamApp("com.valvesoftware.Steam"));
    EXPECT_FALSE(config::isSteamApp("upstream"));
    EXPECT_FALSE(config::isSteamApp("google-chrome"));
    EXPECT_FALSE(config::isSteamApp("zen"));
    EXPECT_FALSE(config::isSteamApp("kitty"));

    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs_sent = count;
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    usleep(15000);
    ic.typeChar('d', &state);

    // uinput must not be used for steam
    EXPECT_EQ(uinput_bs_sent, 0);

    // expect 2 forwarded backspaces (press and release)
    EXPECT_EQ(ic.forwarded_keys.size(), 2);
    EXPECT_EQ(ic.forwarded_keys[0].sym(), FcitxKey_BackSpace);
    EXPECT_EQ(ic.forwarded_keys[1].sym(), FcitxKey_BackSpace);

    EXPECT_TRUE(state.isDeleting());

    auto exit_timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC,
        fcitx::now(CLOCK_MONOTONIC) + 30000,
        0,
        [this](fcitx::EventSourceTime*, uint64_t) {
            instance_->eventLoop().exit();
            return true;
        }
    );
    instance_->eventLoop().exec();

    EXPECT_FALSE(state.isDeleting());
    ASSERT_EQ(ic.commits.size(), 1);
    EXPECT_EQ(ic.commits.back(), "đ");
}

TEST_F(ClakStateTest, GivenSteamApp_ForwardsPrintableKeyToAvoidXimMismatch) {
    // steam passes printable keys through (not filtered, not committed directly)
    // this keeps all input on the same xim channel, so forwardKey(BackSpace) can delete them
    platform::setMockActiveWindow(platform::WindowInfo{"steamwebhelper", "Steam", 1234});
    MockInputContext ic(instance_->inputContextManager(), "steamwebhelper");
    ime::ClakState state(engine_.get(), &ic);

    // printable key is NOT filtered (passes through to app via fcitx native forward)
    fcitx::Key key_n(FcitxKey_n);
    fcitx::KeyEvent event1(&ic, key_n, false);
    state.keyEvent(event1);
    EXPECT_FALSE(event1.filtered());
    EXPECT_TRUE(ic.commits.empty());

    // immediate duplicate reflection within 2ms is filtered and dropped
    fcitx::KeyEvent event2(&ic, key_n, false);
    state.keyEvent(event2);
    EXPECT_TRUE(event2.filtered());
}

TEST_F(ClakStateTest, GivenSteamApp_WhenTypingFast_ProcessesBufferedKeysInStrictOrder) {
    // keys arriving during deletion must be buffered and replayed in strict order
    platform::setMockActiveWindow(platform::WindowInfo{"steamwebhelper", "Steam", 1234});
    MockInputContext ic(instance_->inputContextManager(), "steamwebhelper");
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    usleep(15000);
    ic.typeChar('d', &state);

    EXPECT_TRUE(state.isDeleting());

    // user types fast while deletion is in flight
    ic.typeChar('o', &state);
    ic.typeChar('n', &state);
    ic.typeChar('g', &state);

    EXPECT_TRUE(state.isDeleting());
    EXPECT_EQ(state.bufferedKeysCount(), 3);

    auto timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC,
        fcitx::now(CLOCK_MONOTONIC) + 40000,
        0,
        [this](fcitx::EventSourceTime*, uint64_t) {
            instance_->eventLoop().exit();
            return true;
        }
    );
    instance_->eventLoop().exec();

    EXPECT_FALSE(state.isDeleting());
    EXPECT_EQ(state.bufferedKeysCount(), 0);
    // commits must reflect: initial 'd', replacement 'đ', then batched or sequential 'o', 'n', 'g'
    std::string full_commit;
    for (const auto& c : ic.commits) full_commit += c;
    EXPECT_TRUE(full_commit.find("đ") != std::string::npos);
    EXPECT_TRUE(full_commit.find("ong") != std::string::npos);
}

TEST_F(ClakStateTest, GivenSteamApp_StaggersMultipleBackspacesWithTimers) {
    // verify multiple backspaces are staggered across event loop timers for steam
    platform::setMockActiveWindow(platform::WindowInfo{"steamwebhelper", "Steam", 1234});
    MockInputContext ic(instance_->inputContextManager(), "steamwebhelper");
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    ic.typeChar('u', &state);
    ic.typeChar('o', &state);
    ic.typeChar('n', &state);
    ic.typeChar('g', &state);

    EXPECT_EQ(ic.forwarded_keys.size(), 0);
    ic.typeChar('w', &state);

    EXPECT_TRUE(state.isDeleting());
    // only the first backspace pair should be sent immediately
    EXPECT_EQ(ic.forwarded_keys.size(), 2);

    auto timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC,
        fcitx::now(CLOCK_MONOTONIC) + 80000,
        0,
        [this](fcitx::EventSourceTime*, uint64_t) {
            instance_->eventLoop().exit();
            return true;
        }
    );
    instance_->eventLoop().exec();

    EXPECT_FALSE(state.isDeleting());
    // all 4 backspaces (8 events) must be sent after loop finishes
    EXPECT_EQ(ic.forwarded_keys.size(), 8);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ương");
}

TEST_F(ClakStateTest, GivenSelection_WhenCursorMoveKeyReceived_DoesNotFilterForNativeSelection) {
    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ime::ClakState state(engine_.get(), &ic);

    // simulate shift+right arrow then shift+down arrow
    fcitx::Key key_right(FcitxKey_Right, fcitx::KeyState::Shift);
    fcitx::KeyEvent event_right(&ic, key_right, false);
    state.keyEvent(event_right);

    // cursor move and selection keys must pass through natively so app handles Shift-selection
    EXPECT_FALSE(event_right.filtered());
    EXPECT_TRUE(ic.forwarded_keys.empty());

    fcitx::Key key_down(FcitxKey_Down, fcitx::KeyState::Shift);
    fcitx::KeyEvent event_down(&ic, key_down, false);
    state.keyEvent(event_down);

    EXPECT_FALSE(event_down.filtered());
    EXPECT_TRUE(ic.forwarded_keys.empty());
}

TEST_F(ClakStateTest, GivenSelection_WhenShiftTapped_AutoFixesSelection) {
    clak_config_set_shift_autofix(const_cast<ClakConfig*>(engine_->config()), true);

    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.setSurrounding("ddaay laf moojt baif toans khos", 31, 0);
    ime::ClakState state(engine_.get(), &ic);

    // tap Shift
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), true, &state);

    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đây là một bài toán khó");
    EXPECT_TRUE(ic.deletions.empty());
}

TEST_F(ClakStateTest, GivenMultilinePartialSelection_WhenShiftTapped_ReplacesOnlySelectedRange) {
    clak_config_set_shift_autofix(const_cast<ClakConfig*>(engine_->config()), true);

    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.auto_update_surrounding = true;
    std::string initial = "ddaay laf moot tinhs nawng hay\nddaay laf";
    // anchor at 31 (start of 2nd line), cursor at 40 (end of 2nd line)
    ic.setSurrounding(initial, 40, 31);
    ime::ClakState state(engine_.get(), &ic);

    // tap Shift
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), true, &state);

    EXPECT_TRUE(ic.deletions.empty());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đây là");
    EXPECT_EQ(ic.surroundingText().text(), "ddaay laf moot tinhs nawng hay\nđây là");
}

TEST_F(ClakStateTest, GivenRecentAutoFix_WhenShiftTappedAgain_UndoesToOriginal) {
    clak_config_set_shift_autofix(const_cast<ClakConfig*>(engine_->config()), true);

    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.setSurrounding("ddaay laf moojt baif toans khos", 31, 0);
    ime::ClakState state(engine_.get(), &ic);

    // 1st tap: autofixes
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), true, &state);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đây là một bài toán khó");

    // update surrounding text to reflect the fix
    ic.setSurrounding("đây là một bài toán khó", 23, 23);

    // 2nd tap within 2s: undoes
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), true, &state);
    EXPECT_EQ(ic.commits.back(), "ddaay laf moojt baif toans khos");
}

TEST_F(ClakStateTest, GivenWordBeforeCursor_WhenShiftTapped_AutoFixesWord) {
    clak_config_set_shift_autofix(const_cast<ClakConfig*>(engine_->config()), true);

    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.setSurrounding("toans", 5, 5);
    ime::ClakState state(engine_.get(), &ic);

    // tap Shift
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), true, &state);

    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "toán");
}

TEST_F(ClakStateTest, GivenShiftHeldWithOtherKey_DoesNotTriggerAutoFix) {
    clak_config_set_shift_autofix(const_cast<ClakConfig*>(engine_->config()), true);

    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.setSurrounding("ddaay", 5, 0);
    ime::ClakState state(engine_.get(), &ic);

    // Shift pressed, then 'a' pressed, 'a' released, Shift released
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_a, fcitx::KeyState::Shift, false, &state);
    ic.sendKey(FcitxKey_a, fcitx::KeyState::Shift, true, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), true, &state);

    // commits should not contain "đây" from autofix
    for (const auto& c : ic.commits) {
        EXPECT_NE(c, "đây");
    }
}

TEST_F(ClakStateTest, GivenShiftHeldWithMouseClick_DoesNotTriggerAutoFix) {
    clak_config_set_shift_autofix(const_cast<ClakConfig*>(engine_->config()), true);

    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.setSurrounding("ddaay", 5, 0);
    ime::ClakState state(engine_.get(), &ic);

    // Shift pressed, mouse click (reset called), Shift released
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    state.reset(/*force=*/true);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), true, &state);

    // commits must be empty
    EXPECT_TRUE(ic.commits.empty());
}

TEST_F(ClakStateTest, GivenAutocorrectInGecko_BuffersSubsequentKeystrokesAndReplaysCleanly) {
    clak_config_set_autocorrect(const_cast<ClakConfig*>(engine_->config()), true);
    clak_config_set_auto_restore(const_cast<ClakConfig*>(engine_->config()), false);
    platform::setMockActiveWindow(platform::WindowInfo{"zen", "Zen Browser", 1234});
    MockInputContext ic(instance_->inputContextManager(), "zen");
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs_sent = count;
        return true;
    });

    ic.setSurrounding("", 0, 0);
    // type scrambled word: nheiuef, looping back any intermediate modifier sentinels
    for (char c : std::string("nheiuef")) {
        ic.typeChar(c, &state);
        while (state.isDeleting()) {
            ic.sendCleanBackspace(&state);
        }
    }
    EXPECT_FALSE(state.isDeleting());

    // type space to trigger autocorrect
    ic.typeChar(' ', &state);
    EXPECT_TRUE(state.isDeleting());
    // 6 backspaces for nheìue + 1 sentinel = 7 backspaces
    EXPECT_EQ(uinput_bs_sent, 7);

    // user rapidly types next keys while uinput deletion is in flight
    ic.typeChar('v', &state);
    ic.typeChar('a', &state);
    EXPECT_EQ(state.bufferedKeysCount(), 2);

    // sentinel loopback backspaces arrive
    for (size_t i = 0; i < uinput_bs_sent; ++i) {
        ic.sendCleanBackspace(&state);
    }

    EXPECT_FALSE(state.isDeleting());
    // batched commit contains corrected word with space and the buffered forward keys ("va")
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "nhiều va");
}

TEST_F(ClakStateTest, GivenAutocorrect_ShiftTapUndoesAndRestoresOriginalWord) {
    clak_config_set_autocorrect(const_cast<ClakConfig*>(engine_->config()), true);
    clak_config_set_shift_autofix(const_cast<ClakConfig*>(engine_->config()), true);
    clak_config_set_auto_restore(const_cast<ClakConfig*>(engine_->config()), false);

    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.auto_update_surrounding = true;
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("", 0, 0);
    // type scrambled word + space
    for (char c : std::string("nheiuef ")) {
        ic.typeChar(c, &state);
    }

    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "nhiều ");

    // update surrounding to reflect autocorrect
    ic.setSurrounding("nhiều ", 6, 6);

    // tap Shift to undo autocorrect
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates(), true, &state);

    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "nheìue ");
}

TEST_F(ClakStateTest, GivenAutocorrect_CtrlZUndoesAndRestoresOriginalWord) {
    clak_config_set_autocorrect(const_cast<ClakConfig*>(engine_->config()), true);
    clak_config_set_shift_autofix(const_cast<ClakConfig*>(engine_->config()), true);
    clak_config_set_auto_restore(const_cast<ClakConfig*>(engine_->config()), false);

    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.auto_update_surrounding = true;
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("", 0, 0);
    // type scrambled word + space
    for (char c : std::string("nheiuef ")) {
        ic.typeChar(c, &state);
    }

    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "nhiều ");

    // update surrounding to reflect autocorrect
    ic.setSurrounding("nhiều ", 6, 6);

    // press Ctrl+Z to undo autocorrect
    ic.sendKey(FcitxKey_z, fcitx::KeyState::Ctrl, false, &state);

    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "nheìue ");
}

TEST_F(ClakStateTest, GivenAutocorrect_BackspaceAfterSpaceRevertsToOriginal) {
    clak_config_set_autocorrect(const_cast<ClakConfig*>(engine_->config()), true);

    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.auto_update_surrounding = true;
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("", 0, 0);
    for (char c : std::string("nheiuef ")) {
        ic.typeChar(c, &state);
    }
    EXPECT_EQ(ic.commits.back(), "nhiều ");
    ic.setSurrounding("nhiều ", 6, 6);

    // backspace immediately after autocorrect reverts to original text
    ic.clearHistory();
    ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), true, &state);

    // reverts to original text
    EXPECT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "nheiuef ");
}

TEST_F(ClakStateTest, GivenSpaceAfterWord_WhenBackspacedAndToneKeyTyped_ResumesWord) {
    // typing a word, then space, then backspace allows adding tone to the word
    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ic.auto_update_surrounding = true;
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("", 0, 0);

    // type "toan" + " "
    for (char c : std::string("toan ")) {
        ic.typeChar(c, &state);
    }
    EXPECT_EQ(ic.surroundingText().text(), "toan ");

    // backspace the trailing space
    ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, &state);
    ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), true, &state);
    ic.setSurrounding("toan", 4, 4);
    EXPECT_EQ(ic.surroundingText().text(), "toan");

    // type 's' to add tone
    ic.typeChar('s', &state);
    EXPECT_EQ(ic.surroundingText().text(), "toán");
}

TEST_F(ClakStateTest, GivenAppDetectedAsRichText_WhenDeactivatedAndReactivated_PreservesQuirkInCache) {
    platform::setMockActiveWindow(platform::WindowInfo{"obsidian", "Note - Obsidian", 1234});
    MockInputContext ic(instance_->inputContextManager(), "obsidian");
    ime::ClakState state(engine_.get(), &ic);

    // trigger 3 consecutive surrounding mismatches (simulating rich text editor ignoring deleteSurroundingText)
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('d', &state);
    ic.setSurrounding("dđ", 2, 2);
    ic.typeChar('o', &state);

    ic.setSurrounding("a", 1, 1);
    ic.typeChar('a', &state);
    ic.setSurrounding("aâ", 2, 2);
    ic.typeChar('n', &state);

    ic.setSurrounding("e", 1, 1);
    ic.typeChar('e', &state);
    ic.setSurrounding("eê", 2, 2);
    ic.typeChar('n', &state);

    EXPECT_TRUE(state.isRichTextEditor());

    // deactivate (window switch) normally hard-resets verifier flags; cache must restore them
    state.onDeactivate();
    EXPECT_FALSE(state.isRichTextEditor());

    // typing on reactivation immediately restores rich text quirk and routes to uinput
    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('d', &state);
    EXPECT_TRUE(state.isRichTextEditor());
    EXPECT_EQ(uinput_calls, 1u);
}

TEST_F(ClakStateTest, PropertyTest_BatchReplayMatchesSequentialReference) {
    platform::setMockActiveWindow(platform::WindowInfo{"kitty", "kitty", 1234});

    std::vector<std::string> test_words = {
        "tieengs", "dduowcj", "nguwowfi", "khoong", "thanh", "tharn",
        "tuyeetj", "vowfi", "nhuwxng", "nawngs", "roojng", "lowsn",
        "chieeus", "roji", "xuoongs", "khawps", "thung", "lungx",
        "mown", "mowrn", "suoosi", "luowjn", "uoosn", "chawm", "chir",
        "kieen", "trif", "gawsn", "bos", "ruoojng", "ddoofng", "vawn",
        "hoas", "ddaamj", "ddaf", "barn", "sawsc", "booj", "gox",
        "vieetj", "hoatj", "ddoojng", "muowjt", "maf", "chongs", "chinhs"
    };

    size_t total_uinput_sequential = 0;
    size_t total_uinput_batched = 0;

    for (const auto& word : test_words) {
        // sequential reference path: each key processed after sentinel returns
        std::string ref_screen;
        size_t uinput_ref = 0;
        {
            MockInputContext ic(instance_->inputContextManager(), "kitty");
            ime::ClakState state(engine_.get(), &ic);
            uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t, uint32_t) {
                // real backspaces sent to app are count - 1 (last is sentinel)
                if (count > 1) {
                    utils::popUtf8Chars(ref_screen, count - 1);
                    uinput_ref += (count - 1);
                }
                return true;
            });
            ic.on_commit = [&](const std::string& text) { ref_screen += text; };
            ic.on_forward_key = [&](const fcitx::ForwardKeyEvent& fk) {
                std::string s = fcitx::Key::keySymToUTF8(fk.key().sym());
                if (!s.empty()) ref_screen += s;
            };

            for (char c : word) {
                if (!ic.typeChar(c, &state)) {
                    ref_screen += c;
                }
                if (state.isDeleting()) {
                    state.finishUinputDeletion(100);
                }
            }
        }

        // batched replay path: keys buffered during deletion and replayed in memory
        std::string batched_screen;
        size_t uinput_batched = 0;
        {
            MockInputContext ic(instance_->inputContextManager(), "kitty");
            ime::ClakState state(engine_.get(), &ic);
            uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t, uint32_t) {
                if (count > 1) {
                    utils::popUtf8Chars(batched_screen, count - 1);
                    uinput_batched += (count - 1);
                }
                return true;
            });
            ic.on_commit = [&](const std::string& text) { batched_screen += text; };
            ic.on_forward_key = [&](const fcitx::ForwardKeyEvent& fk) {
                std::string s = fcitx::Key::keySymToUTF8(fk.key().sym());
                if (!s.empty()) batched_screen += s;
            };

            size_t i = 0;
            while (i < word.size()) {
                if (!ic.typeChar(word[i++], &state)) {
                    batched_screen += word[i - 1];
                }
                if (state.isDeleting()) break;
            }
            while (i < word.size()) {
                if (!ic.typeChar(word[i++], &state)) {
                    batched_screen += word[i - 1];
                }
            }
            if (state.isDeleting()) {
                state.finishUinputDeletion(100);
            }
        }

        EXPECT_EQ(batched_screen, ref_screen) << "mismatch on word: " << word;
        total_uinput_sequential += uinput_ref;
        total_uinput_batched += uinput_batched;
    }

    EXPECT_GT(total_uinput_sequential, 0u);
    double reduction_pct = 100.0 * (1.0 - static_cast<double>(total_uinput_batched) / static_cast<double>(total_uinput_sequential));
    std::cout << "[BATCH ABSORPTION] sequential uinput BS=" << total_uinput_sequential
              << ", batched uinput BS=" << total_uinput_batched
              << ", reduction=" << reduction_pct << "%" << std::endl;
    EXPECT_GE(reduction_pct, 40.0);
}

TEST_F(ClakStateTest, FocusChangeAbortsAfterPartialEchoAndDiscardsQueuedText) {
    platform::setMockActiveWindow(platform::WindowInfo{"zen", "Zen Browser", 1234});
    MockInputContext ic(instance_->inputContextManager(), "zen");
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("", 0, 0);
    ic.typeString("dd", &state);
    ASSERT_TRUE(state.isDeleting());
    ASSERT_EQ(state.expectedBackspaces(), 2u);
    ic.sendCleanBackspace(&state);
    ic.typeString("aay", &state);
    ASSERT_EQ(state.bufferedKeysCount(), 3u);
    const auto commits = ic.commits.size();
    state.onFocusChanged();
    EXPECT_FALSE(state.isDeleting());
    EXPECT_EQ(state.safetyTimerTime(), 0u);
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    EXPECT_EQ(ic.commits.size(), commits);
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
}

TEST_F(ClakStateTest, GivenQueueFull_WhenOverflowOccurs_ForwardsKeysDirectly) {
    platform::setMockActiveWindow(platform::WindowInfo{"kitty", "kitty", 1234});
    MockInputContext ic(instance_->inputContextManager(), "kitty");
    ime::ClakState state(engine_.get(), &ic);

    uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t, uint32_t) {
        return true;
    });

    // trigger deletion to enter isDeleting state
    ic.typeChar('d', &state);
    ic.typeChar('d', &state);
    EXPECT_TRUE(state.isDeleting());

    // fill buffer to capacity
    for (size_t i = 0; i < config::kMaxBufferedKeys; ++i) {
        ic.typeChar('a', &state);
    }
    EXPECT_EQ(state.bufferedKeysCount(), config::kMaxBufferedKeys);

    // subsequent key must trigger flush of buffered keys first, then forward new key
    size_t prev_forwarded = ic.forwarded_keys.size();
    const auto commits = ic.commits.size();
    ic.typeChar('z', &state);
    EXPECT_EQ(ic.commits.size(), commits);
    EXPECT_GT(ic.forwarded_keys.size(), prev_forwarded);
    EXPECT_EQ(ic.forwarded_keys.size(), config::kMaxBufferedKeys + 1);
    EXPECT_EQ(ic.forwarded_keys[0].sym(), 'a');
    EXPECT_EQ(ic.forwarded_keys.back().sym(), 'z');
    EXPECT_EQ(state.bufferedKeysCount(), 0);
    EXPECT_FALSE(state.isDeleting());
}

TEST_F(ClakStateTest, GivenUinputFailure_FallsBackToKeycode22PressReleaseAndDelayedCommit) {
    platform::setMockActiveWindow(platform::WindowInfo{"kitty", "kitty", 1234});
    MockInputContext ic(instance_->inputContextManager(), "kitty");
    ime::ClakState state(engine_.get(), &ic);

    uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t, uint32_t) {
        return false;
    });

    std::vector<std::tuple<fcitx::KeySym, int, bool>> events;
    ic.on_forward_key = [&](const fcitx::ForwardKeyEvent& ev) {
        events.emplace_back(ev.key().sym(), ev.key().code(), ev.isRelease());
    };

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    usleep(15000);
    ic.typeChar('d', &state);

    // 1 backspace sent as keycode 22 press then release before any commit
    ASSERT_EQ(events.size(), 2u);
    EXPECT_EQ(std::get<0>(events[0]), FcitxKey_BackSpace);
    EXPECT_EQ(std::get<1>(events[0]), 22);
    EXPECT_FALSE(std::get<2>(events[0]));
    EXPECT_EQ(std::get<0>(events[1]), FcitxKey_BackSpace);
    EXPECT_EQ(std::get<1>(events[1]), 22);
    EXPECT_TRUE(std::get<2>(events[1]));

    EXPECT_TRUE(state.isDeleting());
    EXPECT_TRUE(ic.commits.empty());

    // keys typed while waiting for fallback backspace are buffered
    ic.typeChar('a', &state);
    ic.typeChar('a', &state);
    ic.typeChar('n', &state);
    EXPECT_EQ(state.bufferedKeysCount(), 3u);

    auto exit_timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC,
        fcitx::now(CLOCK_MONOTONIC) + 60000,
        0,
        [this](fcitx::EventSourceTime*, uint64_t) {
            instance_->eventLoop().exit();
            return true;
        }
    );
    instance_->eventLoop().exec();

    EXPECT_FALSE(state.isDeleting());
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    std::string combined;
    for (const auto& c : ic.commits) combined += c;
    EXPECT_EQ(combined, "đân");
    // buffered 'aa' replacement is absorbed in batch_commit without extra backspaces
    EXPECT_EQ(events.size(), 2u);
}

TEST_F(ClakStateTest, GivenUinputFailure_MultiCharFallbackStaysOrderedBeforeCommit) {
    platform::setMockActiveWindow(platform::WindowInfo{"kitty", "kitty", 1234});
    MockInputContext ic(instance_->inputContextManager(), "kitty");
    ime::ClakState state(engine_.get(), &ic);

    uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t, uint32_t) {
        return false;
    });

    std::vector<std::tuple<fcitx::KeySym, int, bool>> events;
    ic.on_forward_key = [&](const fcitx::ForwardKeyEvent& ev) {
        events.emplace_back(ev.key().sym(), ev.key().code(), ev.isRelease());
    };

    ic.setSurrounding("", 0, 0);
    ic.typeChar('t', &state);
    ic.typeChar('i', &state);
    ic.typeChar('e', &state);
    ic.typeChar('n', &state);
    ic.typeChar('e', &state); // tien + e -> tiên (del=2, commit="ên")

    ASSERT_EQ(events.size(), 4u);
    for (size_t i = 0; i < 4; ++i) {
        EXPECT_EQ(std::get<0>(events[i]), FcitxKey_BackSpace);
        EXPECT_EQ(std::get<1>(events[i]), 22);
        EXPECT_EQ(std::get<2>(events[i]), (i % 2) == 1);
    }
    EXPECT_TRUE(state.isDeleting());
    EXPECT_TRUE(ic.commits.empty());

    auto exit_timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC,
        fcitx::now(CLOCK_MONOTONIC) + 60000,
        0,
        [this](fcitx::EventSourceTime*, uint64_t) {
            instance_->eventLoop().exit();
            return true;
        }
    );
    instance_->eventLoop().exec();

    EXPECT_FALSE(state.isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ên");
}

TEST_F(ClakStateTest, GivenKeyBufferOverflowDuringFallback_PendingReplacementCommittedAndTimerIgnored) {
    platform::setMockActiveWindow(platform::WindowInfo{"kitty", "kitty", 1234});
    MockInputContext ic(instance_->inputContextManager(), "kitty");
    ime::ClakState state(engine_.get(), &ic);

    uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t, uint32_t) {
        return false;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    usleep(15000);
    ic.typeChar('d', &state);
    EXPECT_TRUE(state.isDeleting());

    // fill buffer to capacity and overflow while fallback timer is active
    for (size_t i = 0; i < config::kMaxBufferedKeys; ++i) {
        ic.typeChar('a', &state);
    }
    ic.typeChar('z', &state);

    // replacement string must be finalized and committed on overflow, not lost
    EXPECT_FALSE(state.isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đ");
    size_t commit_count = ic.commits.size();

    // running event loop past the original fallback delay must not perform duplicate/stale replay
    auto exit_timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC,
        fcitx::now(CLOCK_MONOTONIC) + 60000,
        0,
        [this](fcitx::EventSourceTime*, uint64_t) {
            instance_->eventLoop().exit();
            return true;
        }
    );
    instance_->eventLoop().exec();

    EXPECT_EQ(ic.commits.size(), commit_count);
}

TEST_F(ClakStateTest, GivenPasswordField_BypassesIMEAndPassthroughKeys) {
    MockInputContext ic(instance_->inputContextManager(), "test-browser");
    ime::ClakState state(engine_.get(), &ic);

    ic.setPasswordCapability(true);

    // keys typed in password field must not be filtered or processed by ime
    bool accepted = ic.sendKey(FcitxKey_v, fcitx::KeyStates(), false, &state);
    EXPECT_FALSE(accepted);

    accepted = ic.sendKey(FcitxKey_i, fcitx::KeyStates(), false, &state);
    EXPECT_FALSE(accepted);

    accepted = ic.sendKey(FcitxKey_e, fcitx::KeyStates(), false, &state);
    EXPECT_FALSE(accepted);

    accepted = ic.sendKey(FcitxKey_e, fcitx::KeyStates(), false, &state);
    EXPECT_FALSE(accepted);

    accepted = ic.sendKey(FcitxKey_t, fcitx::KeyStates(), false, &state);
    EXPECT_FALSE(accepted);

    accepted = ic.sendKey(FcitxKey_j, fcitx::KeyStates(), false, &state);
    EXPECT_FALSE(accepted);

    EXPECT_TRUE(ic.commits.empty());
    EXPECT_TRUE(ic.deletions.empty());

    // disabling password capability restores normal typing
    ic.setPasswordCapability(false);
    ic.clearHistory();

    ic.typeChar('d', &state);
    bool filtered = ic.typeChar('d', &state);
    EXPECT_TRUE(filtered);
}

TEST_F(ClakStateTest, GivenReset_ClearsKeyBuffer) {
    MockInputContext ic(instance_->inputContextManager(), "test-app");
    ime::ClakState state(engine_.get(), &ic);
    state.reset(/*force=*/false);
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    state.onDeactivate();
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
}

TEST_F(ClakStateTest, GivenAddressBarSite_ClassifiedAsAddressBarProfile) {
    platform::setMockActiveWindow(platform::WindowInfo{"helium", "Facebook - Helium", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("https://facebook.com/search", 8, 27);
    ic.setUrlCapability(true);
    EXPECT_EQ(state.currentProfile()->name(), "address-bar");
}

TEST_F(ClakStateTest, AddressBar_NavigationOrDistantTyping_NeverEmitsCorruptDecomposedKeys) {
    platform::setMockActiveWindow(platform::WindowInfo{"helium", "Helium", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_bs = 0;
    std::string committed_text = "";
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs = count;
        return true;
    });
    ic.on_commit = [&](const std::string& text) {
        committed_text += text;
    };

    ic.setSurrounding("một cau de thu", 3, 3);
    ic.sendKey(FcitxKey_Right, fcitx::KeyStates(), false, &state);

    ic.typeChar('a', &state);
    EXPECT_EQ(uinput_bs, 0u);
    EXPECT_NE(committed_text, "ootja");

    // typing tone key 'x' after navigation must not seed 'một' and emit backspaces
    ic.sendKey(FcitxKey_Right, fcitx::KeyStates(), false, &state);
    uinput_bs = 0;
    committed_text = "";
    ic.typeChar('x', &state);
    EXPECT_EQ(uinput_bs, 0u);
    EXPECT_NE(committed_text, "ỗt");

    // navigate to 'mot' and type o-j: 'o' transforms to 'môt', then 'j' transforms to 'một'
    ic.setSurrounding("mot cau de thu", 3, 3);
    uinput_bs = 0;
    committed_text = "";
    ic.typeChar('o', &state);
    while (state.isDeleting()) {
        ic.sendCleanBackspace(&state);
    }
    EXPECT_EQ(committed_text, "ôt");

    // client text buffer now contains 'môt', typing 'j' produces 'một'
    committed_text = "";
    ic.setSurrounding("môt cau de thu", 3, 3);
    ic.typeChar('j', &state);
    EXPECT_GT(uinput_bs, 0u);
    while (state.isDeleting()) {
        ic.sendCleanBackspace(&state);
    }
    EXPECT_EQ(committed_text, "ột");
}

TEST_F(ClakStateTest, AddressBar_Thieu_Backspace_S_ProducesThieuSac) {
    platform::setMockActiveWindow(platform::WindowInfo{"helium", "Helium", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_bs = 0;
    std::string committed_text = "";
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs = count;
        return true;
    });
    ic.on_commit = [&](const std::string& text) {
        committed_text += text;
    };

    // type "thieeu "
    ic.setSurrounding("", 0, 0);
    ic.typeString("thieeu ", &state);
    while (state.isDeleting()) {
        ic.sendCleanBackspace(&state);
    }

    // user backspaces the trailing space
    ic.setSurrounding("thiêu", 5, 5);
    ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, &state);

    // typing 's' uncommits "thiêu" and re-tones to "thiếu" via uinput
    committed_text = "";
    uinput_bs = 0;
    ic.typeChar('s', &state);
    EXPECT_GT(uinput_bs, 0u);
    while (state.isDeleting()) {
        ic.sendCleanBackspace(&state);
    }
    EXPECT_EQ(committed_text, "ếu");
}

TEST_F(ClakStateTest, AddressBar_HeliumThreadsTab_NeverClassifiedAsDraftJs) {
    platform::setMockActiveWindow(platform::WindowInfo{"helium", "Threads - Helium", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    ic.setUrlCapability(true);
    ic.setSurrounding("thiêu", 5, 5);
    ime::ClakState state(engine_.get(), &ic);

    EXPECT_EQ(state.currentProfile()->name(), "address-bar");
}

TEST_F(ClakStateTest, AddressBar_RightArrow_X_NeverCorruptsToCauaau) {
    platform::setMockActiveWindow(platform::WindowInfo{"helium", "Helium", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_bs = 0;
    std::string committed_text = "";
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs = count;
        return true;
    });
    ic.on_commit = [&](const std::string& text) {
        committed_text += text;
    };

    // user is at 'một caua go thu', presses Right Arrow to move to 'go'
    ic.setSurrounding("một caua go thu", 8, 8);
    ic.sendKey(FcitxKey_Right, fcitx::KeyStates(), false, &state);

    // type 'x' after arrow movement must not seed 'caua' and emit backspaces
    ic.typeChar('x', &state);
    EXPECT_EQ(uinput_bs, 0u);
    EXPECT_NE(committed_text, "cẫu");
    EXPECT_NE(committed_text, "ẫu");
}

TEST_F(ClakStateTest, AddressBar_MouseClick_NeverEmitsOotjfng) {
    platform::setMockActiveWindow(platform::WindowInfo{"helium", "Helium", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_bs = 0;
    std::string committed_text = "";
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs = count;
        return true;
    });
    ic.on_commit = [&](const std::string& text) {
        committed_text += text;
    };

    // user types 'o' then 'j' at 'mot' -> transforms to 'một'
    ic.setSurrounding("mot cau dung de go thu", 3, 3);
    ic.typeChar('o', &state);
    while (state.isDeleting()) {
        ic.sendCleanBackspace(&state);
    }
    ic.setSurrounding("môt cau dung de go thu", 3, 3);
    committed_text = "";
    ic.typeChar('j', &state);
    while (state.isDeleting()) {
        ic.sendCleanBackspace(&state);
    }
    EXPECT_EQ(committed_text, "ột");

    // user clicks mouse elsewhere
    state.reset(/*force=*/true);

    // typing 'f' after mouse click must never emit decomposed 'ootjf'
    committed_text = "";
    uinput_bs = 0;
    ic.typeChar('f', &state);
    EXPECT_EQ(uinput_bs, 0u);
    EXPECT_NE(committed_text, "ootjf");
    EXPECT_NE(committed_text, "ootjfng");
}

TEST_F(ClakStateTest, GivenTrayActions_WhenActivated_PopulatesMenuAndTogglesSettings) {
    platform::setMockActiveWindow(platform::WindowInfo{"kitty", "kitty", 1234});
    MockInputContext ic(instance_->inputContextManager(), "kitty");

    std::string tmp_cfg = "/tmp/clak_test_tray_cfg_" + std::to_string(getpid());
    const char* prev_xdg = std::getenv("XDG_CONFIG_HOME");
    std::string saved_xdg = prev_xdg ? prev_xdg : "";
    bool had_xdg = (prev_xdg != nullptr);
    setenv("XDG_CONFIG_HOME", tmp_cfg.c_str(), 1);

    fcitx::InputMethodEntry dummy_entry("clak", "Clak", "vi", "clak");
    fcitx::InputContextEvent activate_ev(&ic, fcitx::EventType::InputContextFocusIn);
    engine_->activate(dummy_entry, activate_ev);

    auto actions = ic.statusArea().actions(fcitx::StatusGroup::InputMethod);
    ASSERT_GE(actions.size(), 5u);

    auto& ui = instance_->userInterfaceManager();
    auto* toggle_vi = ui.lookupAction("clak-toggle-vi");
    auto* method_act = ui.lookupAction("clak-method");
    auto* spelling = ui.lookupAction("clak-spelling");
    auto* autocorrect = ui.lookupAction("clak-autocorrect");
    ASSERT_NE(toggle_vi, nullptr);
    ASSERT_NE(method_act, nullptr);
    ASSERT_NE(spelling, nullptr);
    ASSERT_NE(autocorrect, nullptr);

    EXPECT_FALSE(toggle_vi->isCheckable());
    EXPECT_EQ(toggle_vi->shortText(&ic), "Tiếng Việt");
    EXPECT_EQ(toggle_vi->icon(&ic), "clak-tray-vi-on");
    EXPECT_EQ(engine_->subModeLabelImpl(dummy_entry, ic), "VI");
    toggle_vi->activate(&ic);
    EXPECT_EQ(toggle_vi->shortText(&ic), "Tiếng Anh");
    EXPECT_EQ(toggle_vi->icon(&ic), "clak-tray-vi-on");
    EXPECT_EQ(engine_->subModeLabelImpl(dummy_entry, ic), "EN");
    toggle_vi->activate(&ic);
    EXPECT_EQ(toggle_vi->shortText(&ic), "Tiếng Việt");
    EXPECT_EQ(toggle_vi->icon(&ic), "clak-tray-vi-on");

    EXPECT_EQ(method_act->icon(&ic), "clak-tray-keyboard");
    int expected_next_method = (clak_config_get_method(engine_->config()) + 1) % 4;
    method_act->activate(&ic);
    EXPECT_EQ(clak_config_get_method(engine_->config()), expected_next_method);

    bool before_spelling = clak_config_get_spelling(engine_->config());
    EXPECT_EQ(spelling->icon(&ic), before_spelling ? "clak-tray-spelling-on" : "clak-tray-spelling-off");
    spelling->activate(&ic);
    EXPECT_EQ(clak_config_get_spelling(engine_->config()), !before_spelling);
    EXPECT_EQ(clak_config_get_auto_restore(engine_->config()), !before_spelling);
    EXPECT_EQ(spelling->icon(&ic), !before_spelling ? "clak-tray-spelling-on" : "clak-tray-spelling-off");

    bool before_autocorrect = clak_config_get_autocorrect(engine_->config());
    EXPECT_EQ(autocorrect->icon(&ic), before_autocorrect ? "clak-tray-autocorrect-on" : "clak-tray-autocorrect-off");
    autocorrect->activate(&ic);
    EXPECT_EQ(clak_config_get_autocorrect(engine_->config()), !before_autocorrect);
    EXPECT_EQ(autocorrect->icon(&ic), !before_autocorrect ? "clak-tray-autocorrect-on" : "clak-tray-autocorrect-off");

    ClakConfig* reloaded = clak_config_load();
    ASSERT_NE(reloaded, nullptr);
    EXPECT_EQ(clak_config_get_method(reloaded), expected_next_method);
    EXPECT_EQ(clak_config_get_spelling(reloaded), !before_spelling);
    EXPECT_EQ(clak_config_get_autocorrect(reloaded), !before_autocorrect);
    clak_config_free(reloaded);

    if (had_xdg) {
        setenv("XDG_CONFIG_HOME", saved_xdg.c_str(), 1);
    } else {
        unsetenv("XDG_CONFIG_HOME");
    }
    std::string rm_cmd = "rm -rf " + tmp_cfg;
    (void)system(rm_cmd.c_str());
}

TEST_F(ClakStateTest, GivenUnknownChromiumBrowserWithSessionsDir_AutoDetectsBrowserAndStripsTitleSuffix) {
    std::string tmp_home = "/tmp/clak_test_home_" + std::to_string(getpid());
    std::string app_name = "customfork_" + std::to_string(getpid());
    std::string sessions_dir = tmp_home + "/.config/" + app_name + "/Default/Sessions";
    std::string mkdir_cmd = "mkdir -p " + sessions_dir;
    ASSERT_EQ(system(mkdir_cmd.c_str()), 0);

    const char* prev_home = std::getenv("HOME");
    std::string saved_home = prev_home ? prev_home : "";
    bool had_home = (prev_home != nullptr);
    setenv("HOME", tmp_home.c_str(), 1);

    EXPECT_TRUE(apps::isBrowserApp(app_name));
    EXPECT_TRUE(apps::isChromiumApp(app_name));
    EXPECT_FALSE(apps::isGeckoApp(app_name));
    EXPECT_EQ(apps::extractDomain(app_name, "New Tab - " + app_name), "New Tab");

    if (had_home) {
        setenv("HOME", saved_home.c_str(), 1);
    } else {
        unsetenv("HOME");
    }
    std::string rm_cmd = "rm -rf " + tmp_home;
    (void)system(rm_cmd.c_str());
}

} // namespace test
} // namespace clak

namespace clak::test {
TEST_F(ClakStateTest, HeldShiftSurvivesNormalizationAndExcludesVirtualKeyboard) {
    MockInputContext ic(instance_->inputContextManager());
    for (auto sym : {FcitxKey_F, FcitxKey_I, FcitxKey_O, FcitxKey_D, FcitxKey_A}) {
        fcitx::KeyEvent event(&ic, fcitx::Key(sym, fcitx::KeyState::Shift), false);
        const auto key = ime::typingKey(event);
        EXPECT_EQ(key.sym(), sym);
        ime::EditField field;
        field.keyboardReady = field.surrounding = true;
        field.modified = key.states().test(fcitx::KeyState::Shift);
        EXPECT_EQ(field.route(), ime::EditRoute::Surrounding);
        EXPECT_TRUE(ime::toKeyInfo(key).shift);
    }
}

TEST_F(ClakStateTest, HeldShiftTypesAcronymsAndVietnameseUntilRelease) {
    MockInputContext ic(instance_->inputContextManager());
    ic.auto_update_surrounding = true;
    ime::ClakState state(engine_.get(), &ic);
    for (const auto& [raw, expected] : std::vector<std::pair<std::string, std::string>>{
             {"FIFO", "FIFO"}, {"FISH", "FISH"}, {"FIRST", "FIRST"}, {"FILE", "FILE"},
             {"WIFI", "WIFI"}, {"HTTP", "HTTP"}, {"JSON", "JSON"}, {"CPU", "CPU"},
             {"DDAAY", "ĐÂY"}, {"TIEENGS", "TIẾNG"}, {"VIEETJ", "VIỆT"}, {"NAM", "NAM"},
             {"TRUOWNGF", "TRƯỜNG"}, {"NGUOWIF", "NGƯỜI"}, {"DDUWOWCJ", "ĐƯỢC"},
             {"CHOJN", "CHỌN"}, {"AAM", "ÂM"}}) {
        state.reset(true);
        ic.setSurrounding("", 0, 0);
        ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates{}, false, &state);
        for (char ch : raw) {
            const auto sym = static_cast<fcitx::KeySym>(ch);
            ic.sendKey(sym, fcitx::KeyState::Shift, false, &state);
            ic.sendKey(sym, fcitx::KeyState::Shift, true, &state);
        }
        ic.sendKey(FcitxKey_Shift_L, fcitx::KeyStates{}, true, &state);
        EXPECT_EQ(ic.surroundingText().text(), expected) << raw;
        ic.typeString(" abc", &state);
        EXPECT_EQ(ic.surroundingText().text(), expected + " abc") << raw;
    }
}

TEST(EditRoute, KeyboardDependsOnFieldCapabilities) {
    using ime::EditRoute;
    ime::EditField field{};
    field.surrounding = true;
    EXPECT_EQ(field.route(), EditRoute::Surrounding);
    field.keyboardReady = true;
    EXPECT_EQ(field.route(), EditRoute::Keyboard);
    field.requireKeys = true;
    EXPECT_EQ(field.route(), EditRoute::Keyboard);
    for (auto flag : {&ime::EditField::selected, &ime::EditField::completion,
                      &ime::EditField::modified, &ime::EditField::sensitive}) {
        auto guarded = field;
        guarded.*flag = true;
        EXPECT_EQ(guarded.route(), EditRoute::Uinput);
    }
    field.browserBackspace = true;
    EXPECT_EQ(field.route(), EditRoute::Forward);
    field.committedDel = true;
    EXPECT_EQ(field.route(), EditRoute::CommittedDel);
    field = {};
    field.custom = true;
    EXPECT_EQ(field.route(), EditRoute::Custom);
}

TEST_F(ClakStateTest, EditSchedulerBackspaceResetPreservesFollowingLetters) {
    for (bool selection : {false, true}) {
        fcitx::InputContextManager manager;
        MockInputContext ic(manager, "test-app");
        ic.focusIn();
        ime::ClakState state(engine_.get(), &ic);
        ic.setSurrounding("a", selection ? 1 : 0, 0);
        state.editWait().start(ic.surroundingText(), 1, "â", fcitx::now(CLOCK_MONOTONIC));
        ASSERT_TRUE(ic.sendCleanBackspace(&state));
        ASSERT_TRUE(ic.typeChar('n', &state));
        ASSERT_TRUE(ic.typeChar('m', &state));
        ASSERT_EQ(state.bufferedKeysCount(), 3u);
        ic.sendKey(FcitxKey_Left, fcitx::KeyStates(), false, &state);
        ASSERT_EQ(ic.forwarded_keys.size(), 3u);
        EXPECT_EQ(ic.forwarded_keys[0].sym(), FcitxKey_BackSpace);
        EXPECT_EQ(ic.forwarded_keys[1].sym(), FcitxKey_n);
        EXPECT_EQ(ic.forwarded_keys[2].sym(), FcitxKey_m);
        EXPECT_EQ(state.bufferedKeysCount(), 0u);
    }
}

TEST_F(ClakStateTest, EditSchedulerForwardsCapturedReleaseOnDbus) {
    fcitx::InputContextManager manager;
    MockInputContext ic(manager, "test-app");
    ic.setFrontend("dbus");
    ic.focusIn();
    ime::ClakState state(engine_.get(), &ic);
    std::vector<bool> releases;
    ic.on_forward_key = [&](const fcitx::ForwardKeyEvent& e) { releases.push_back(e.isRelease()); };
    state.editWait().start(ic.surroundingText(), 1, "đ", fcitx::now(CLOCK_MONOTONIC));
    ASSERT_TRUE(ic.typeChar('n', &state));
    ASSERT_TRUE(ic.sendKey(FcitxKey_n, fcitx::KeyStates(), true, &state));
    ic.sendKey(FcitxKey_Left, fcitx::KeyStates(), false, &state);
    EXPECT_EQ(releases, (std::vector<bool>{false, true}));
}

TEST_F(ClakStateTest, EditSchedulerReplaysBurstOnceInOrder) {
    fcitx::InputContextManager manager;
    MockInputContext ic(manager, "test-app");
    ic.setFrontend("wayland_v2");
    ic.focusIn();
    ime::ClakState state(engine_.get(), &ic);
    ic.invalidateSurrounding();
    state.editWait().start(ic.surroundingText(), 1, "đ", fcitx::now(CLOCK_MONOTONIC));
    for (char c : std::string("bnm")) {
        EXPECT_TRUE(ic.typeChar(c, &state));
        EXPECT_TRUE(ic.sendKey(static_cast<fcitx::KeySym>(c), fcitx::KeyStates(), true, &state));
    }
    EXPECT_EQ(state.bufferedKeysCount(), 3u);
    EXPECT_TRUE(ic.forwarded_keys.empty());
    auto exit = instance_->eventLoop().addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + 40000, 0,
        [this](fcitx::EventSourceTime*, uint64_t) { instance_->eventLoop().exit(); return true; });
    instance_->eventLoop().exec();
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    std::string output;
    for (auto k : ic.forwarded_keys) output += fcitx::Key::keySymToUTF8(k.sym());
    EXPECT_EQ(output, "bnm");
    EXPECT_TRUE(ic.commits.empty());
    EXPECT_FALSE(state.isRepeating());
}

TEST_F(ClakStateTest, EditSchedulerCancelsOnFocusResetOrSensitiveField) {
    fcitx::InputContextManager manager;
    MockInputContext ic(manager, "test-app");
    ic.focusIn();
    ime::ClakState state(engine_.get(), &ic);
    auto enqueue = [&] {
        state.editWait().start(ic.surroundingText(), 1, "đ", fcitx::now(CLOCK_MONOTONIC));
        EXPECT_TRUE(ic.typeChar('b', &state));
        EXPECT_EQ(state.bufferedKeysCount(), 1u);
    };
    enqueue();
    state.onFocusChanged();
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    enqueue();
    state.reset(true);
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    enqueue();
    state.onDeactivate();
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    enqueue();
    ic.setPasswordCapability(true);
    EXPECT_FALSE(ic.typeChar('n', &state));
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    EXPECT_TRUE(ic.forwarded_keys.empty());
    EXPECT_TRUE(ic.commits.empty());
}
TEST_F(ClakStateTest, EditSchedulerFlushesBeforeShortcutAndKeepsBackspaceOrder) {
    fcitx::InputContextManager manager;
    MockInputContext ic(manager, "test-app");
    ic.focusIn();
    ime::ClakState state(engine_.get(), &ic);
    ic.invalidateSurrounding();
    state.editWait().start(ic.surroundingText(), 1, "đ", fcitx::now(CLOCK_MONOTONIC));
    EXPECT_TRUE(ic.typeChar('b', &state));
    EXPECT_TRUE(ic.sendCleanBackspace(&state));
    EXPECT_TRUE(ic.typeChar('n', &state));
    EXPECT_FALSE(ic.sendKey(FcitxKey_Left, fcitx::KeyStates(), false, &state));
    ASSERT_EQ(ic.forwarded_keys.size(), 3u);
    EXPECT_EQ(ic.forwarded_keys[0].sym(), FcitxKey_b);
    EXPECT_EQ(ic.forwarded_keys[1].sym(), FcitxKey_BackSpace);
    EXPECT_EQ(ic.forwarded_keys[2].sym(), FcitxKey_n);
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    EXPECT_FALSE(state.editWait().active());
}

TEST_F(ClakStateTest, EditSchedulerStopsDrainingWhenAnotherEditStarts) {
    fcitx::InputContextManager manager;
    MockInputContext ic(manager, "test-app");
    ic.focusIn();
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("d", 1, 1);
    state.editWait().start(ic.surroundingText(), 1, "đ", fcitx::now(CLOCK_MONOTONIC));
    bool first = true;
    ic.on_forward_key = [&](const fcitx::ForwardKeyEvent&) {
        if (first) {
            first = false;
            instance_->eventLoop().exit();
            state.editWait().start(ic.surroundingText(), 1, "â", fcitx::now(CLOCK_MONOTONIC));
        }
    };
    EXPECT_TRUE(ic.typeChar('b', &state));
    EXPECT_TRUE(ic.typeChar('n', &state));
    ic.setSurrounding("đ", 1, 1);
    auto exit = instance_->eventLoop().addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + 100000, 0,
        [this](fcitx::EventSourceTime*, uint64_t) { instance_->eventLoop().exit(); return true; });
    instance_->eventLoop().exec();
    EXPECT_EQ(ic.forwarded_keys.size(), 1u);
    EXPECT_EQ(state.bufferedKeysCount(), 1u);
    state.onFocusChanged();
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
}
} // namespace clak::test

namespace clak::test {
using ime::EditSpacing;

class EditFeedback : public ::testing::Test {
protected:
    ime::EditWait wait;
    fcitx::SurroundingText field;
    uint64_t time = 1000;

    void begin(bool trusted = true) {
        time += 50000;
        field.setText("🙂tie", 4, 4);
        wait.startKeyboard(field, 2, "iế", time, trusted);
    }
    uint64_t report(const std::string& text, unsigned cursor, uint64_t elapsed) {
        field.setText(text, cursor, cursor);
        wait.report(field);
        return wait.remaining(field, time + elapsed);
    }
    void success(uint64_t elapsed = 2000) {
        begin();
        EXPECT_EQ(report("🙂tiế", 4, elapsed), 0u);
    }
};

TEST_F(EditFeedback, PartialInsertionNeedsExactBaseAndGraceBeforeFallback) {
    ime::EditStats stats;
    wait.track(&stats);
    for (int i = 0; i < 3; ++i) {
        time += 50000;
        field.setText("🙂chon", 5, 5);
        wait.startKeyboard(field, 2, "ọn", time, true);
        EXPECT_GT(report("🙂chn", 4, 15000), 0u);
        EXPECT_FALSE(wait.fallback());
        EXPECT_EQ(report("🙂chn", 4, 36000), 0u);
    }
    EXPECT_TRUE(wait.fallback());
    const auto& totals = stats.get(ime::EditRoute::Keyboard);
    EXPECT_EQ(totals.mismatches, 3u);
    EXPECT_EQ(totals.confirmed, 0u);
    success();
    EXPECT_FALSE(wait.fallback());
    EXPECT_EQ(totals.confirmed, 1u);
    EXPECT_EQ(totals.edits, 4u);
}

TEST_F(EditFeedback, UnrelatedEditsAndQuietFieldsAreNotLosses) {
    ime::EditStats stats;
    wait.track(&stats);
    for (auto text : {"🙂xi", "🙂tà", "🙂tx"}) {
        begin();
        EXPECT_EQ(report(text, 3, 40000), 0u);
    }
    begin(false);
    EXPECT_EQ(report("🙂ti", 3, 40000), 0u);
    begin();
    EXPECT_EQ(wait.remaining(field, time + 40000), 0u);
    begin();
    EXPECT_EQ(report("🙂tie", 4, 40000), 0u);
    begin();
    EXPECT_GT(report("🙂ti", 3, 14000), 0u);
    EXPECT_EQ(report("🙂tiế", 4, 22000), 0u);
    EXPECT_EQ(wait.spacing(), EditSpacing{});
    EXPECT_FALSE(wait.fallback());
    const auto& totals = stats.get(ime::EditRoute::Keyboard);
    EXPECT_EQ(totals.edits, 7u);
    EXPECT_EQ(totals.mismatches, 0u);
    EXPECT_EQ(totals.confirmed, 1u);
    EXPECT_EQ(totals.confirmedUs, 22000u);
}

TEST_F(EditFeedback, MissingScalarAtAnyPosition) {
    for (auto text : {"🙂tếể", "🙂táể", "🙂táế"}) {
        begin();
        wait.startKeyboard(field, 2, "áếể", time, true);
        EXPECT_EQ(report(text, 4, 37000), 0u);
        EXPECT_NE(wait.spacing(), EditSpacing{});
    }
    EXPECT_TRUE(wait.fallback());
}

TEST_F(EditFeedback, StatsCountFromStartAndNeverCountACancelTwice) {
    ime::EditStats stats;
    wait.track(&stats);
    wait.setAdaptive(false);
    begin();
    wait.sent(time + 5000);
    EXPECT_EQ(report("🙂tiế", 4, 7000), 0u);
    begin();
    wait.cancel();
    wait.cancel();
    const auto& totals = stats.get(ime::EditRoute::Keyboard);
    EXPECT_EQ(totals.edits, 2u);
    EXPECT_EQ(totals.confirmed, 1u);
    EXPECT_EQ(totals.confirmedUs, 7000u);
}

TEST_F(EditFeedback, LegacyStatsRequireActualFeedbackAndStaySeparate) {
    ime::EditStats stats;
    ime::EditProbe probe;
    for (auto route : {ime::EditRoute::Uinput, ime::EditRoute::Surrounding, ime::EditRoute::Forward,
                       ime::EditRoute::Custom, ime::EditRoute::CommittedDel}) {
        field.setText("🙂tie", 4, 4);
        probe.begin(stats, route, field, 2, "iế", 100, true);
        field.setText("🙂t", 2, 2);
        probe.report(field, 500);
        field.setText("🙂xiế", 4, 4);
        probe.report(field, 700);
        field.setText("🙂tiế", 4, 3);
        probe.report(field, 800);
        field.setText("🙂tiế", 4, 4);
        probe.report(field, 1000);
        probe.report(field, 2000);
        probe.begin(stats, route, field, 1, "a", 3000);
        field.setText("🙂tia", 4, 4);
        probe.report(field, 300000);
        probe.end();
        const auto& totals = stats.get(route);
        EXPECT_EQ(totals.edits, 2u);
        EXPECT_EQ(totals.confirmed, 1u);
        EXPECT_EQ(totals.confirmedUs, 900u);
        EXPECT_EQ(totals.fallbacks, 1u);
    }
    EXPECT_EQ(stats.get(ime::EditRoute::Keyboard).edits, 0u);
}

TEST_F(EditFeedback, ConfirmationTimeAdjustsOnlyTheDeadline) {
    begin();
    EXPECT_EQ(wait.remaining(field, time), 12000u);
    EXPECT_EQ(report("🙂tiế", 4, 2000), 0u);
    begin();
    EXPECT_EQ(wait.remaining(field, time), 10500u);
    EXPECT_EQ(report("🙂tiế", 4, 11000), 0u);
    begin();
    EXPECT_EQ(wait.remaining(field, time), 13000u);
    EXPECT_EQ(wait.spacing(), EditSpacing{});
}

TEST_F(EditFeedback, MissingInitialAndLaterLettersAffectDifferentBoundaries) {
    begin();
    EXPECT_EQ(report("🙂tế", 3, 37000), 0u);
    EXPECT_EQ(wait.spacing(), (EditSpacing{0, 750, 0}));
    begin();
    EXPECT_EQ(wait.gapAfter(1, 4), 0u);
    EXPECT_EQ(wait.gapAfter(2, 4), 750u);
    EXPECT_EQ(wait.gapAfter(3, 4), 0u);
    EXPECT_EQ(report("🙂ti", 3, 37000), 0u);
    EXPECT_EQ(wait.spacing(), (EditSpacing{0, 750, 750}));
    field.setText("d", 1, 1);
    wait.startKeyboard(field, 1, "đ", time, true);
    EXPECT_EQ(report("đ", 1, 2000), 0u);
    EXPECT_EQ(wait.spacing(), (EditSpacing{0, 500, 750}));
    for (int i = 0; i < 3; ++i) success();
    EXPECT_EQ(wait.spacing(), EditSpacing{});
}

TEST_F(EditFeedback, LongReplacementKeepsTotalSpacingBounded) {
    for (int i = 0; i < 4; ++i) {
        begin();
        EXPECT_EQ(report("🙂tieiế", 6, 37000), 0u);
        begin();
        EXPECT_EQ(report("🙂ti", 3, 37000), 0u);
    }
    EXPECT_EQ(wait.spacing(), (EditSpacing{2000, 2000, 2000}));
    for (size_t n = 1; n <= 16; ++n) {
        field.setText(std::string(n, 'a'), n, n);
        wait.startKeyboard(field, n, std::string(16, 'b'), time, true);
        uint32_t total = 0;
        for (size_t i = 1; i < n + 16; ++i) total += wait.gapAfter(i, n + 16);
        EXPECT_LE(total, 6000u);
        EXPECT_EQ(wait.gapAfter(n, n + 16), 2000u);
        EXPECT_EQ(wait.gapAfter(n + 16, n + 16), 0u);
        wait.cancel();
    }
}

TEST_F(EditFeedback, IdleConfirmationDoesNotRewardTransientText) {
    begin();
    field.setText("🙂tiế", 4, 4);
    wait.report(field);
    EXPECT_GT(wait.remaining(field, time + 1000, true), 0u);
    EXPECT_EQ(report("🙂tieiế", 6, 38000), 0u);
    EXPECT_NE(wait.spacing(), EditSpacing{});
}

TEST_F(EditFeedback, DeletionBeforeInsertionIsNotAnError) {
    begin();
    EXPECT_GT(report("🙂t", 2, 13000), 0u);
    EXPECT_EQ(report("🙂tiế", 4, 24000), 0u);
    EXPECT_EQ(wait.spacing(), EditSpacing{});
    EXPECT_FALSE(wait.fallback());
}

TEST_F(EditFeedback, DuplicateOrMissingInsertionSlowsDownThenRecovers) {
    begin();
    EXPECT_EQ(report("🙂tieiế", 6, 37000), 0u);
    EXPECT_NE(wait.spacing(), EditSpacing{});
    begin();
    EXPECT_EQ(report("🙂t", 2, 37000), 0u);
    EXPECT_FALSE(wait.fallback());
    EXPECT_EQ(wait.spacing(), (EditSpacing{750, 1500, 0}));
    for (int i = 0; i < 6; ++i) success(9000);
    EXPECT_EQ(wait.spacing(), EditSpacing{});
    for (int i = 0; i < 5; ++i) success();
    EXPECT_EQ(wait.spacing(), EditSpacing{});
}

TEST_F(EditFeedback, SilentSnapshotCannotTriggerFallbackWithoutAReport) {
    for (int i = 0; i < 5; ++i) {
        begin();
        field.setText("🙂t", 2, 2);
        EXPECT_EQ(wait.remaining(field, time + 40000), 0u);
    }
    EXPECT_FALSE(wait.fallback());
    EXPECT_EQ(wait.spacing(), EditSpacing{});
}

TEST_F(EditFeedback, OnlyOrdinaryKeyboardReplacementsUseAnAvailableFallback) {
    using ime::EditRoute;
    ime::EditField field;
    field.keyboardReady = true;
    const auto preferred = field.route();
    EXPECT_EQ(wait.select(preferred, false, true), EditRoute::Keyboard);
    wait.syncFailed();
    EXPECT_EQ(wait.select(preferred, true, true), EditRoute::Keyboard);
    EXPECT_EQ(wait.select(preferred, false, false), EditRoute::Keyboard);
    for (const auto route : {EditRoute::Surrounding, EditRoute::Custom, EditRoute::Forward,
                             EditRoute::Uinput, EditRoute::CommittedDel})
        EXPECT_EQ(wait.select(route, false, true), route);
    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(wait.select(preferred, false, true), EditRoute::Uinput);
        wait.usedFallback();
    }
    EXPECT_EQ(wait.select(preferred, false, true), EditRoute::Keyboard);
}

TEST_F(EditFeedback, FallbackIsTemporaryAndLocalToTheField) {
    ime::EditStats stats;
    wait.track(&stats);
    for (int i = 0; i < 3; ++i) {
        begin();
        EXPECT_EQ(report("🙂t", 2, 36000), 0u);
    }
    ime::EditWait other;
    EXPECT_FALSE(other.fallback());
    EXPECT_EQ(other.spacing(), EditSpacing{});
    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(wait.fallback());
        wait.usedFallback();
        EXPECT_EQ(stats.keyboardSwitches, 1u);
    }
    EXPECT_FALSE(wait.fallback());
    EXPECT_NE(wait.spacing(), EditSpacing{});
}

TEST_F(EditFeedback, FrozenOrSilentFieldsStayBoundedWithoutSwitchingBackend) {
    for (int i = 0; i < 8; ++i) {
        begin();
        if (i > 1) EXPECT_EQ(wait.remaining(field, time), 8000u);
        if (i % 2) wait.report(field);
        EXPECT_EQ(wait.remaining(field, time + 21000), 0u);
    }
    EXPECT_EQ(wait.spacing(), EditSpacing{});
    EXPECT_FALSE(wait.fallback());
}

TEST_F(EditFeedback, StalePrefixAndUntrustedSnapshotsCannotChangeSpacingOrFallback) {
    for (int i = 0; i < 6; ++i) {
        begin();
        EXPECT_GT(report("🙂xiế", 4, 1000), 0u);
        EXPECT_EQ(wait.remaining(field, time + 21000), 0u);
        begin(false);
        EXPECT_EQ(report("🙂tiế", 4, 1000), 0u);
        begin(false);
        EXPECT_EQ(report("🙂t", 2, 40000), 0u);
    }
    EXPECT_EQ(wait.spacing(), EditSpacing{});
    EXPECT_FALSE(wait.fallback());
}

TEST_F(EditFeedback, FixedSpacingAndBudgetIgnoreFeedback) {
    wait.setAdaptive(false);
    for (int i = 0; i < 8; ++i) success();
    EXPECT_EQ(wait.spacing(), EditSpacing{});
    begin();
    EXPECT_EQ(wait.remaining(field, time), 12000u);
    EXPECT_EQ(report("🙂t", 2, 40000), 0u);
    EXPECT_EQ(wait.spacing(), EditSpacing{});
}

TEST_F(EditFeedback, NoUinputRequiredToRecoverAfterBadFeedback) {
    wait.syncFailed();
    success();
    EXPECT_FALSE(wait.fallback());
    EXPECT_EQ(wait.spacing(), EditSpacing{});
}

TEST_F(ClakStateTest, ANewFocusStartsWithNoSpacing) {
    fcitx::InputContextManager manager;
    MockInputContext ic(manager, "test-app");
    ic.focusIn();
    // Context reset is also the lifetime boundary of any paced delivery.
    ime::ClakState state(engine_.get(), &ic);
    auto& wait = state.editWait();
    wait.syncFailed();
    wait.startKeyboard(ic.surroundingText(), 1, "đ", fcitx::now(CLOCK_MONOTONIC), false);
    ASSERT_TRUE(ic.typeChar('n', &state));
    state.onFocusChanged();
    EXPECT_EQ(state.bufferedKeysCount(), 0u);
    EXPECT_FALSE(wait.active());
    EXPECT_FALSE(wait.fallback());
    EXPECT_EQ(wait.spacing(), EditSpacing{});
}

TEST_F(EditFeedback, SyncTimeoutIsNotProofOfAnEditorFailure) {
    for (int i = 0; i < 5; ++i) success();
    wait.syncLate();
    EXPECT_EQ(wait.spacing(), EditSpacing{});
    EXPECT_FALSE(wait.fallback());
    wait.syncFailed();
    EXPECT_TRUE(wait.fallback());
}
} // namespace clak::test
