#include <gtest/gtest.h>
#include <algorithm>
#include <fcitx/instance.h>
#include <fcitx/inputpanel.h>
#include <fcitx-utils/event.h>
#include "mock_input_context.h"
#include "state.h"
#include "engine.h"
#include "core.h"
#include "platform/uinput.h"
#include "platform/window_info.h"
#include "config/config.h"
#include "de/kde.h"
#include "de/hyprland.h"
#include "apps/terminal.h"
#include "apps/browser.h"
#include "apps/sites.h"
#include "platform/text_utils.h"

namespace clak {
namespace test {

class RegressionCorpusTest : public ::testing::Test {
protected:
    void SetUp() override {
        int argc = 1;
        char arg0[] = "clak_regression_test";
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
        uinput::UinputTool::instance().clearMockShiftStateHook();
        platform::clearMockActiveWindow();
        engine_.reset();
        instance_.reset();
    }

    std::unique_ptr<fcitx::Instance> instance_;
    std::unique_ptr<ClakEngine> engine_;
};

TEST_F(RegressionCorpusTest, DelayedRoofCommitsDirectlyAndRecoversEnglish) {
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ic.auto_update_surrounding = true;
    ic.setSurrounding("", 0, 0);
    ime::ClakState state(engine_.get(), &ic);
    ic.typeString("ama", &state);
    EXPECT_EQ(ic.surroundingText().text(), "âm");
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
    ic.typeChar('z', &state);
    EXPECT_EQ(ic.surroundingText().text(), "amaz");
    ic.typeString("on ama ana", &state);
    EXPECT_EQ(ic.surroundingText().text(), "amazon âm ân");
    ic.typeChar('r', &state);
    EXPECT_EQ(ic.surroundingText().text(), "amazon âm ẩn");
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
    ic.typeString(" anarchy analysis", &state);
    EXPECT_EQ(ic.surroundingText().text(), "amazon âm ẩn anarchy analysis");
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
}

TEST_F(RegressionCorpusTest, ProtoNeverStartsAReplacementOrPreedit) {
    for (bool surrounding : {true, false}) {
        MockInputContext ic(instance_->inputContextManager(), "codex-desktop");
        ic.setSurroundingEnabled(surrounding);
        ic.auto_update_surrounding = surrounding;
        if (surrounding) ic.setSurrounding("", 0, 0);
        ime::ClakState state(engine_.get(), &ic);
        std::string expected;
        for (char key : std::string("proto protocol prototype ")) {
            expected += key;
            ic.typeChar(key, &state);
            EXPECT_FALSE(state.isDeleting());
            EXPECT_TRUE(ic.deletions.empty());
            EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
            if (surrounding) EXPECT_EQ(ic.surroundingText().text(), expected);
        }
    }
}

TEST(SurroundingWindow, IntermittentTrailingLettersTriggerFallback) {
    ime::SurroundingVerifier verifier;
    verifier.setExpectation("đươ", 1, "ợ");
    verifier.verify({"đượo", 4, 4, true});
    EXPECT_FALSE(verifier.isRichTextEditor());
    for (int i = 0; i < 6; ++i) {
        verifier.setExpectation("d", 1, "đ");
        verifier.verify({"d", 1, 1, true}); // In flight, not another sample.
        ASSERT_TRUE(verifier.isPending());
        verifier.verify({"đ", 1, 1, true});
    }
    EXPECT_EQ(verifier.mismatchCount(), 1);
    verifier.setExpectation("đuo", 2, "ụo");
    verifier.verify({"đụoo", 4, 4, true});
    EXPECT_TRUE(verifier.isRichTextEditor());
    EXPECT_FALSE(verifier.isDraftJsEditorDirect());
}

TEST(SurroundingWindow, ErrorsAndIgnoredDeletesAgeOut) {
    ime::SurroundingVerifier verifier;
    auto check = [&](const std::string& result) {
        verifier.setExpectation("d", 1, "đ");
        const size_t length = utils::utf8CharCount(result);
        verifier.verify({result, length, length, true});
    };
    check("dđ");
    check("đo");
    for (int i = 0; i < 8; ++i) check("đ");
    ASSERT_EQ(verifier.mismatchCount(), 0);
    check("đo");
    check("đ");
    check("bad");
    EXPECT_FALSE(verifier.isRichTextEditor());
    check("đ");
    check("bad");
    EXPECT_TRUE(verifier.isRichTextEditor());
    EXPECT_FALSE(verifier.isDraftJsEditorDirect());
    verifier.reset(true);
    EXPECT_EQ(verifier.mismatchCount(), 0);
    EXPECT_FALSE(verifier.isRichTextEditor());
}

TEST_F(RegressionCorpusTest, ArdiaFrozenPageTextSwitchesToDirectTypingUntilCaretMoves) {
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ic.setFrontend("wayland_v2");
    ic.setCapabilityFlags(ic.capabilityFlags() | fcitx::CapabilityFlag::ClientUnfocusCommit);
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("old page ", 9, 9);
    EXPECT_FALSE(ic.typeChar('d', &state));
    usleep(70000);
    EXPECT_TRUE(ic.typeChar('e', &state));
    EXPECT_TRUE(ic.typeChar('e', &state));
    ASSERT_EQ(state.expectedBackspaces(), 3u);
    EXPECT_TRUE(ic.deletions.empty());
    for (int i = 0; i < 3; ++i) ic.sendCleanBackspace(&state);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ê");
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
    ic.setSurrounding("dê", 2, 2);
    ic.typeChar('e', &state);
    EXPECT_FALSE(state.isDeleting());
    ASSERT_EQ(ic.deletions.size(), 1u);
    EXPECT_EQ(ic.commits.back(), "ee");
    state.resetHard();
    ic.setSurrounding("message ", 8, 8);
    EXPECT_FALSE(ic.typeChar('d', &state));
    usleep(70000);
    ic.setSurrounding("message d", 9, 9);
    EXPECT_FALSE(ic.typeChar('e', &state));
}

TEST_F(RegressionCorpusTest, ArdiaWaylandCommitsImmediatelyWithoutPreedit) {
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ic.setFrontend("wayland_v2");
    ic.setCapabilityFlags(ic.capabilityFlags() | fcitx::CapabilityFlag::Preedit |
                          fcitx::CapabilityFlag::FormattedPreedit | fcitx::CapabilityFlag::ClientUnfocusCommit);
    ic.invalidateSurrounding();
    ime::ClakState state(engine_.get(), &ic);
    // Model the hidden selected suffix: a printable commit replaces it, but
    // Backspace would only dismiss it without erasing the previous character.
    std::string field;
    bool selected = false;
    ic.on_commit = [&](const std::string& text) {
        selected = false;
        field += text;
    };
    auto type = [&](const std::string& keys, bool suggest) {
        for (char key : keys) {
            EXPECT_TRUE(ic.typeChar(key, &state));
            EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
            const size_t count = state.expectedBackspaces();
            for (size_t i = 0; i < count; ++i) {
                if (ic.sendCleanBackspace(&state)) continue;
                if (selected) {
                    selected = false;
                } else {
                    ASSERT_GT(field.size(), 1u);
                    utils::popUtf8Chars(field, 1);
                }
            }
            selected = suggest;
        }
    };
    for (bool suggest : {false, true}) {
        state.resetHard();
        field = "#";
        type("de", suggest);
        EXPECT_EQ(field, "#de");
        type("e", suggest);
        EXPECT_EQ(field, "#dê");
        type("epseek", suggest);
        EXPECT_EQ(field, "#deepseek");
        state.resetHard();
        field = "#";
        type("ddaay", suggest);
        EXPECT_EQ(field, "#đây");
    }
    state.resetHard();
    ic.setSurrounding("abc", 3, 3);
    EXPECT_FALSE(ic.typeChar('a', &state));
    state.resetHard();
    ic.invalidateSurrounding();
    ic.setMultilineCapability(true);
    EXPECT_FALSE(ic.typeChar('a', &state));
}

TEST_F(RegressionCorpusTest, ArdiaPaletteOverMessengerKeepsDesktopChatProfile) {
    platform::setMockActiveWindow(platform::WindowInfo{"ardia", "messenger.com", 1234});
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ic.setFrontend("wayland_v2");
    ic.setCapabilityFlags(ic.capabilityFlags() | fcitx::CapabilityFlag::ClientUnfocusCommit |
                          fcitx::CapabilityFlag::FormattedPreedit | fcitx::CapabilityFlag::Preedit);
    ime::ClakState state(engine_.get(), &ic);
    ASSERT_EQ(state.currentProfile()->name(), de::isKdeSession() ? "DraftJS-Uinput" : "Meta-SurroundingText");
    for (bool frozen : {false, true}) {
        state.resetHard();
        if (frozen) ic.setSurrounding("chat ", 5, 5);
        else ic.invalidateSurrounding();
        ic.typeString("de", &state);
        if (frozen) usleep(70000);
        ic.typeChar('e', &state);
        ASSERT_EQ(state.expectedBackspaces(), 3u);
        ASSERT_EQ(ic.commits.back(), " ");
        for (int i = 0; i < 3; ++i) ic.sendCleanBackspace(&state);
        EXPECT_EQ(ic.commits.back(), "ê");
        EXPECT_TRUE(ic.deletions.empty());
        EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
    }
    // The real Messenger field reports a moving caret on the same input context.
    ic.setSurrounding("dê", 2, 2);
    ic.typeChar('e', &state);
    if (de::isKdeSession()) {
        EXPECT_TRUE(ic.deletions.empty());
        ASSERT_EQ(state.expectedBackspaces(), 2u);
        ic.sendCleanBackspace(&state);
        ic.sendCleanBackspace(&state);
    } else {
        EXPECT_EQ(ic.deletions.size(), 1u);
    }
    EXPECT_FALSE(state.isDeleting());
    EXPECT_EQ(ic.commits.back(), "ee");
}

TEST(SiteDetection, XPostTitlesRequireProductSuffixOrQuotedPost) {
    for (const auto* title : {R"(Alex on X: "Hello")", "Minh trên X: “Chào bạn”",
                              "Alex on X：\"Hello\" - Ardia", "(2) Mai trên X: \"Chào\" / X - Google Chrome",
                              "Mai on X: \"a - b | c\" / X", "Home / X"}) {
        EXPECT_EQ(apps::extractDomain("ardia", title), "x.com") << title;
    }
    for (const auto* title : {"Tips on X: new features", "on X: \"Hello\"",
                              "Alex on X: \"Hello\" - Google Search", "Working on X: a guide - GitHub",
                              "https://example.org/?q=x.com", "Guide to X - Ardia", "netflix.com"}) {
        EXPECT_FALSE(apps::isDraftJsSite(apps::extractDomain("ardia", title))) << title;
    }
}

TEST_F(RegressionCorpusTest, ArdiaXPostReplyUsesDraftJsWithoutClearingCompletion) {
    platform::WindowInfo win;
    ASSERT_TRUE(de::parseHyprlandActiveWindowJson(
        R"({"class":"ardia","title":"Mai on X: \"Chào \\ bạn\" / X","pid":1234})", win));
    ASSERT_EQ(win.win_title, R"(Mai on X: "Chào \ bạn" / X)");
    platform::setMockActiveWindow(win);
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ic.setFrontend("wayland_v2");
    ic.setCapabilityFlags(ic.capabilityFlags() | fcitx::CapabilityFlag::ClientUnfocusCommit);
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("\n\n", 0, 0);
    ASSERT_EQ(state.currentProfile()->name(), "DraftJS-Uinput");
    ic.typeString("dd", &state);
    ASSERT_EQ(state.expectedBackspaces(), 2u);
    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đ");
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
}

TEST_F(RegressionCorpusTest, ArdiaExplicitUrlOverXPostKeepsCompletionHandling) {
    platform::setMockActiveWindow(platform::WindowInfo{"ardia", R"(Mai on X: "Hello" / X)", 1234});
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ic.setFrontend("wayland_v2");
    ic.setCapabilityFlags(ic.capabilityFlags() | fcitx::CapabilityFlag::ClientUnfocusCommit |
                          fcitx::CapabilityFlag::Url);
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("\n\n", 0, 0);
    ASSERT_EQ(state.currentProfile()->name(), "address-bar");
    ic.typeString("dee", &state);
    ASSERT_EQ(state.expectedBackspaces(), 3u);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), " ");
    for (int i = 0; i < 3; ++i) ic.sendCleanBackspace(&state);
    EXPECT_EQ(ic.commits.back(), "ê");
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
}

TEST_F(RegressionCorpusTest, ArdiaPaletteIgnoresDraftJsTabAndNewlinePlaceholder) {
    platform::setMockActiveWindow(platform::WindowInfo{"ardia", "Twitter - x.com", 1234});
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ic.setFrontend("wayland_v2");
    ic.setCapabilityFlags(ic.capabilityFlags() | fcitx::CapabilityFlag::ClientUnfocusCommit);
    ime::ClakState state(engine_.get(), &ic);
    ic.invalidateSurrounding();
    ASSERT_EQ(state.currentProfile()->name(), "DraftJS-Uinput");
    for (bool placeholder : {false, true}) {
        state.resetHard();
        ic.invalidateSurrounding();
        ic.typeString("de", &state);
        if (placeholder) ic.setSurrounding("\n", 0, 0);
        ic.typeChar('e', &state);
        ASSERT_EQ(state.expectedBackspaces(), 3u);
        ASSERT_FALSE(ic.commits.empty());
        EXPECT_EQ(ic.commits.back(), " ");
        for (int i = 0; i < 3; ++i) ic.sendCleanBackspace(&state);
        EXPECT_EQ(ic.commits.back(), "ê");
        EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
    }
    state.resetHard();
    ic.setSurrounding("note \n", 5, 5);
    EXPECT_FALSE(ic.typeChar('d', &state));
}

TEST_F(RegressionCorpusTest, ArdiaDeepseekWithoutSurrounding) {
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ime::ClakState state(engine_.get(), &ic);
    ic.invalidateSurrounding();
    size_t replacements = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t delay, uint32_t, uint32_t) {
        EXPECT_EQ(count, 2u); // One real Backspace and the sentinel.
        EXPECT_GE(delay, config::kAddressBarPostDelayMs);
        ++replacements;
        return true;
    });

    ic.typeString("dee", &state);
    ASSERT_TRUE(state.isDeleting());
    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ê");
    ic.typeChar('e', &state);
    ASSERT_TRUE(state.isDeleting());
    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);
    EXPECT_EQ(ic.commits.back(), "ee");
    ic.typeString("pseek", &state);
    EXPECT_EQ(replacements, 2u);
}

TEST_F(RegressionCorpusTest, ArdiaAddressHintDoesNotCarrySelectionOrCrossFields) {
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("de", 2, 2);
    EXPECT_EQ(state.currentProfile()->name(), "Chromium-SurroundingText");
    ic.sendKey(FcitxKey_l, fcitx::KeyState::Ctrl, false, &state);
    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('e', &state);
    EXPECT_EQ(state.currentProfile()->name(), "address-bar");
    ic.setSurrounding("deepseek.com", 2, 12);
    EXPECT_TRUE(state.isAutofillCertain(ic.surroundingText()));
    ic.typeChar('e', &state);
    ASSERT_TRUE(state.isDeleting());
    for (int i = 0; i < 3; ++i) ic.sendCleanBackspace(&state);
    ic.setSurrounding("dê", 2, 2);
    EXPECT_EQ(state.currentProfile()->name(), "address-bar");
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));
    state.onDeactivate();
    EXPECT_EQ(state.currentProfile()->name(), "Chromium-SurroundingText");
    ic.sendKey(FcitxKey_d, fcitx::KeyState::Alt, false, &state);
    EXPECT_EQ(state.currentProfile()->name(), "address-bar");
    ic.setMultilineCapability(true);
    EXPECT_NE(state.currentProfile()->name(), "address-bar");
}

TEST_F(RegressionCorpusTest, test_regression_address_bar_dd_to_d) {
    // address bar autocomplete highlight requires extra backspace and uinput routing
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs_sent = count;
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);

    // simulate address bar autocomplete: single line text with selection extending past cursor
    ic.setSurrounding("ddos.com", 1, 8);
    EXPECT_TRUE(state.isAutofillCertain(ic.surroundingText()));

    ic.typeChar('d', &state);

    // expect 3 backspaces: 1 real + 1 autofill clear + 1 sentinel
    EXPECT_EQ(uinput_bs_sent, 3);
    EXPECT_TRUE(state.isDeleting());

    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);

    EXPECT_FALSE(state.isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đ");
}

TEST_F(RegressionCorpusTest, test_regression_address_bar_without_autocomplete_selection_sends_exact_backspaces) {
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_bs_sent = 0;
    uint32_t post_delay_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t post_delay, uint32_t, uint32_t) {
        uinput_bs_sent = count;
        post_delay_sent = post_delay;
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);

    // address bar without autocomplete: cursor == anchor, no active selection
    ic.setSurrounding("d", 1, 1);
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));

    ic.typeChar('d', &state);

    // expect exact 2 backspaces: 1 real + 0 autofill + 1 sentinel, with 20ms post_delay
    EXPECT_EQ(uinput_bs_sent, 2);
    EXPECT_EQ(post_delay_sent, config::kAddressBarPostDelayMs);
    EXPECT_TRUE(state.isDeleting());

    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);

    EXPECT_FALSE(state.isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đ");
}

TEST_F(RegressionCorpusTest, test_regression_address_bar_mid_word_retoning) {
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs_sent = count;
        return true;
    });

    // cursor placed at position 2 after "mo" in "mot cau dung de go thu"
    ic.setSurrounding("mot cau dung de go thu", 2, 2);
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));

    // type 'o' to compose "mô"
    ic.typeChar('o', &state);
    EXPECT_EQ(uinput_bs_sent, 2u);
    EXPECT_TRUE(state.isDeleting());
    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);
    EXPECT_FALSE(state.isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ô");

    // updated surrounding after committing "ô": "môt cau dung de go thu" at cursor 3
    std::string text_after_o = "môt cau dung de go thu";
    size_t cur_after_o = 3;
    ic.setSurrounding(text_after_o, cur_after_o, cur_after_o);

    // type 'j' to compose "mộ"
    ic.typeChar('j', &state);
    EXPECT_EQ(uinput_bs_sent, 2u);
    EXPECT_TRUE(state.isDeleting());
    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);
    EXPECT_FALSE(state.isDeleting());
    EXPECT_EQ(ic.commits.back(), "ộ");
}

TEST_F(RegressionCorpusTest, test_regression_hyprland_stale_selection_during_retoning) {
    // hyprland/niri temporary mid-word selection must not be detected as address bar autocomplete
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    // A transient selection of the final character of "dựng" is ambiguous.
    ic.setSurrounding("dựng", 3, 4);
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));
    ic.setSurrounding("dựng", 4, 3);
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));

    ic.setSurrounding("ẩn danh", 2, 7);
    EXPECT_TRUE(state.isAutofillCertain(ic.surroundingText()));
    ic.setSurrounding("ẩn danh", 7, 2);
    EXPECT_TRUE(state.isAutofillCertain(ic.surroundingText()));

    // selection not extending to line end is not autocomplete
    ic.setSurrounding("google more", 2, 6);
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));

    // reverse direction autocomplete extending to end is valid
    ic.setSurrounding("google", 6, 2);
    EXPECT_TRUE(state.isAutofillCertain(ic.surroundingText()));

    // autocomplete extending to end with spaces in query suggestion is valid
    ic.setSurrounding("cach check hang", 2, 15);
    EXPECT_TRUE(state.isAutofillCertain(ic.surroundingText()));
}

TEST_F(RegressionCorpusTest, ArdiaDocsCanvasUsesSharedEditorPacing) {
    platform::setMockActiveWindow(platform::WindowInfo{"ardia", "Notes - Google Docs - Ardia", 1234});
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ic.setFrontend("wayland_v2");
    ic.setCapabilityFlags(ic.capabilityFlags() | fcitx::CapabilityFlag::ClientUnfocusCommit);
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("  ", 1, 1);
    uint32_t delay = 0, gap = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t post, uint32_t, uint32_t spacing) {
        delay = post;
        gap = spacing;
        return true;
    });
    ic.typeString("dd", &state);
    ASSERT_EQ(state.expectedBackspaces(), 2u);
    EXPECT_EQ(delay, config::kDraftJsPostDelayMs);
    EXPECT_EQ(gap, config::kDraftJsGapMs);
    ic.sendCleanBackspace(&state);
    ic.sendCleanBackspace(&state);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đ");
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
}

TEST_F(RegressionCorpusTest, test_regression_docs_cascading_chars) {
    // google docs must route to uinput to avoid cascading duplicate characters
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ime::ClakState state(engine_.get(), &ic);

    platform::setMockActiveWindow(platform::WindowInfo{
        "google-chrome",
        "Google Docs - Document",
        1234
    });

    ic.setSurrounding("nguoi", 5, 5);
    EXPECT_TRUE(state.shouldUseUinput(true, CLAK_ACTION_REPLACE, ic.surroundingText()));
}

TEST_F(RegressionCorpusTest, test_regression_laf_sentinel_timeout) {
    // A missing sentinel leaves the replacement unconfirmed.
    platform::setMockActiveWindow(platform::WindowInfo{"zen", "Zen Browser", 1234});
    MockInputContext ic(instance_->inputContextManager(), "zen");
    ime::ClakState state(engine_.get(), &ic);

    uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t) {
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    ic.typeChar('d', &state);

    EXPECT_TRUE(state.isDeleting());
    EXPECT_FALSE(state.isSelectionDeletion());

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
    EXPECT_EQ(std::count(ic.commits.begin(), ic.commits.end(), "đ"), 0);
}

TEST_F(RegressionCorpusTest, test_regression_rapid_selection_deletion) {
    // rapid selection deletion uses the 250ms timeout scenario to prevent race conditions
    platform::setMockActiveWindow(platform::WindowInfo{"zen", "Zen Browser", 1234});
    MockInputContext ic(instance_->inputContextManager(), "zen");
    ime::ClakState state(engine_.get(), &ic);

    uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t) {
        return true;
    });

    // simulate text selection shortcut (shift + left arrow)
    fcitx::Key shift_left(FcitxKey_Left, fcitx::KeyState::Shift);
    fcitx::KeyEvent key_event(&ic, shift_left, false);
    state.keyEvent(key_event);

    ic.setSurrounding("text", 0, 4);
    uint64_t before_type_us = fcitx::now(CLOCK_MONOTONIC);
    ic.typeChar('d', &state);
    ic.typeChar('d', &state);

    EXPECT_TRUE(state.isDeleting());
    EXPECT_TRUE(state.isSelectionDeletion());
    // Verify that the selection timeout is armed.
    EXPECT_GE(state.safetyTimerTime(), before_type_us + config::kSelectionDeletionTimeoutUs);

    // at 600ms, the 250ms selection timer has fired and recovered state cleanly
    auto exit_timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC,
        fcitx::now(CLOCK_MONOTONIC) + 600000,
        0,
        [this](fcitx::EventSourceTime*, uint64_t) {
            instance_->eventLoop().exit();
            return true;
        }
    );
    instance_->eventLoop().exec();

    EXPECT_FALSE(state.isDeleting());
    EXPECT_EQ(std::count(ic.commits.begin(), ic.commits.end(), "đ"), 0);
}

TEST_F(RegressionCorpusTest, test_regression_safety_timer_self_reset_crash) {
    // safety timer callback must not call reset() on itself, avoiding sd-event use-after-free crash
    platform::setMockActiveWindow(platform::WindowInfo{"zen", "Zen Browser", 1234});
    MockInputContext ic(instance_->inputContextManager(), "zen");
    ime::ClakState state(engine_.get(), &ic);

    uinput::UinputTool::instance().setMockHandler([](size_t, uint32_t, uint32_t, uint32_t) {
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    ic.typeChar('d', &state);

    EXPECT_TRUE(state.isDeleting());

    // run event loop past the safety timer timeout without throwing EventLoopException
    EXPECT_NO_THROW({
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
    });

    EXPECT_FALSE(state.isDeleting());
    EXPECT_EQ(std::count(ic.commits.begin(), ic.commits.end(), "đ"), 0);
}

TEST_F(RegressionCorpusTest, test_regression_gecko_stale_surrounding) {
    // gecko apps must always use uinput and never call deleteSurroundingText
    MockInputContext ic(instance_->inputContextManager(), "firefox");
    ime::ClakState state(engine_.get(), &ic);

    EXPECT_TRUE(state.isGecko());
    ic.setSurrounding("o", 1, 1);
    EXPECT_TRUE(state.shouldUseUinput(true, CLAK_ACTION_REPLACE, ic.surroundingText()));
}

TEST_F(RegressionCorpusTest, test_regression_twitter_draftjs_dd) {
    // draftjs rich text editors switch to uinput after 3 surrounding text mismatches
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ic.auto_update_surrounding = true;
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    // simulate 3 consecutive stale reports from draftjs
    for (int i = 0; i < 3; ++i) {
        state.reset();
        ic.clearHistory();
        ic.setSurrounding("", 0, 0);
        ic.typeChar('d', &state);
        ic.typeChar('d', &state);
        ic.setSurrounding("stale", 5, 5);
        ic.typeChar(' ', &state);
    }

    EXPECT_TRUE(state.isRichTextEditor());

    // 4th replacement must use uinput
    state.reset();
    ic.clearHistory();
    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);
    ic.typeChar('d', &state);

    EXPECT_GT(uinput_calls, 0);
    EXPECT_TRUE(ic.deletions.empty());
}

TEST_F(RegressionCorpusTest, test_regression_terminal_forward_key_dup) {
    // terminal apps must always use uinput to avoid key event duplication
    MockInputContext ic(instance_->inputContextManager(), "kitty");
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("d", 1, 1);
    EXPECT_TRUE(state.shouldUseUinput(true, CLAK_ACTION_REPLACE, ic.surroundingText()));
}

TEST_F(RegressionCorpusTest, test_regression_adaptive_wait_scales_and_decays) {
    // adaptive latency wait scales up under heavy lag and decays back down when stable
    MockInputContext ic(instance_->inputContextManager(), "zen");
    ime::ClakState state(engine_.get(), &ic);

    EXPECT_EQ(state.adaptiveExtraWaitUs(), 0);

    // fast roundtrip (15ms) maintains 0 extra wait
    state.observeTransactionLatency(15000);
    EXPECT_EQ(state.adaptiveExtraWaitUs(), 0);

    // laggy roundtrip (40ms) scales up by 10ms
    state.observeTransactionLatency(40000);
    EXPECT_EQ(state.adaptiveExtraWaitUs(), 10000);

    // repeated lag scales up further
    state.observeTransactionLatency(45000);
    EXPECT_EQ(state.adaptiveExtraWaitUs(), 20000);

    // 4 consecutive stable transactions trigger a decay step (-10ms)
    for (int i = 0; i < 4; ++i) {
        state.observeTransactionLatency(12000);
    }
    EXPECT_EQ(state.adaptiveExtraWaitUs(), 10000);

    // 4 more stable transactions decay back to 0
    for (int i = 0; i < 4; ++i) {
        state.observeTransactionLatency(12000);
    }
    EXPECT_EQ(state.adaptiveExtraWaitUs(), 0);
}

TEST_F(RegressionCorpusTest, test_regression_newline_does_not_trigger_rich_text_editor) {
    // an empty line with "\n" and cursor 0 must not switch to rich text / uinput mode
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ime::ClakState state(engine_.get(), &ic);

    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('t', &state);
    EXPECT_FALSE(state.isRichTextEditor());

    // continue typing 'h', 'e', 'e', 's' ("thees" -> "thế")
    ic.setSurrounding("t\n", 1, 1);
    ic.typeChar('h', &state);
    ic.setSurrounding("th\n", 2, 2);
    ic.typeChar('e', &state);

    // 2nd 'e' turns "the" into "thê"
    ic.setSurrounding("the\n", 3, 3);
    ic.typeChar('e', &state);
    EXPECT_FALSE(state.isRichTextEditor());
    EXPECT_FALSE(ic.deletions.empty());
    EXPECT_EQ(ic.deletions.back().first, -1);
    EXPECT_EQ(ic.deletions.back().second, 1);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ê");

    // 's' turns "thê" into "thế"
    ic.setSurrounding("thê\n", 3, 3);
    ic.typeChar('s', &state);
    EXPECT_FALSE(state.isRichTextEditor());
    EXPECT_EQ(ic.deletions.back().first, -1);
    EXPECT_EQ(ic.deletions.back().second, 1);
    EXPECT_EQ(ic.commits.back(), "ế");
}

TEST_F(RegressionCorpusTest, test_regression_twitter_draftjs_inss) {
    // typing "instantly" on twitter: i-n-s -> "ín", next 's' cancels tone to "ins", not swallowed
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Home / X", 1234});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    auto* state = ic.propertyFor(&engine_->factory());

    fcitx::InputMethodEntry entry("clak", "Vietnamese", "vi", "clak");
    fcitx::InputContextEvent deact_event(&ic, fcitx::EventType::InputContextInputMethodDeactivated);
    fcitx::InputContextEvent act_event(&ic, fcitx::EventType::InputContextInputMethodActivated);

    size_t uinput_calls = 0;
    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        uinput_bs_sent = count;
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('i', state);
    // chromium ozone wayland text-input pulses deactivate/activate on dom mutation
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    ic.typeChar('n', state);
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    ic.typeChar('s', state);

    // expect 3 backspaces (2 to delete "in" + 1 sentinel) and state->isDeleting() == true
    EXPECT_EQ(uinput_calls, 1);
    EXPECT_EQ(uinput_bs_sent, 3);
    EXPECT_TRUE(state->isDeleting());

    // 2 deletion backspaces arrive
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);

    // simulate chromium deactivate/activate during in-flight deletion
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);
    // deletion must remain in flight until sentinel arrives
    EXPECT_TRUE(state->isDeleting());

    // sentinel backspace arrives, completing deletion cleanly
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ín");

    // simulate post-commit deactivate/activate pulse
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    // user types 2nd 's' to revert tone to "ins" (deletes "ín", 2 chars + 1 sentinel = 3 bs)
    ic.typeChar('s', state);
    EXPECT_EQ(uinput_calls, 2);
    EXPECT_EQ(uinput_bs_sent, 3);
    EXPECT_TRUE(state->isDeleting());

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    EXPECT_EQ(ic.commits.back(), "ins");

    // user continues typing "tantly" to complete "instantly"
    ic.typeChar('t', state);
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    ic.typeChar('a', state);
    ic.typeChar('n', state);
    ic.typeChar('t', state);
    ic.typeChar('l', state);
    ic.typeChar('y', state);
    EXPECT_FALSE(state->isDeleting());
}

TEST_F(RegressionCorpusTest, test_regression_twitter_draftjs_is_n_to_in) {
    // typing "i" then "s" -> "í", then "n" -> "ín", then "s" -> reverts to "ins"
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Home / X", 1234});
    clak_config_set_auto_restore(const_cast<ClakConfig*>(engine_->config()), false);
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    auto* state = ic.propertyFor(&engine_->factory());

    fcitx::InputMethodEntry entry("clak", "Vietnamese", "vi", "clak");
    fcitx::InputContextEvent deact_event(&ic, fcitx::EventType::InputContextInputMethodDeactivated);
    fcitx::InputContextEvent act_event(&ic, fcitx::EventType::InputContextInputMethodActivated);

    size_t uinput_calls = 0;
    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        uinput_bs_sent = count;
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('i', state);
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    ic.typeChar('s', state);
    // expect uinput replacement of "i" with "í"
    EXPECT_EQ(uinput_calls, 1);
    EXPECT_EQ(uinput_bs_sent, 2);
    EXPECT_TRUE(state->isDeleting());

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "í");

    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    // type "n" -> forwards 'n' directly to app (unfiltered), resulting in "ín"
    EXPECT_FALSE(ic.typeChar('n', state));
    EXPECT_EQ(uinput_calls, 1);
    EXPECT_FALSE(state->isDeleting());

    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    // type "s" again -> reverts tone to "ins" (deletes "ín", 2 chars + 1 sentinel = 3 bs)
    ic.typeChar('s', state);
    EXPECT_EQ(uinput_calls, 2);
    EXPECT_EQ(uinput_bs_sent, 3);
    EXPECT_TRUE(state->isDeleting());

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    EXPECT_EQ(ic.commits.back(), "ins");
}

TEST_F(RegressionCorpusTest, test_regression_twitter_delete_all_and_retype) {
    // deleting all text in twitter and typing again resets composition cleanly
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Home / X", 1234});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    auto* state = ic.propertyFor(&engine_->factory());

    fcitx::InputMethodEntry entry("clak", "Vietnamese", "vi", "clak");
    fcitx::InputContextEvent deact_event(&ic, fcitx::EventType::InputContextInputMethodDeactivated);
    fcitx::InputContextEvent act_event(&ic, fcitx::EventType::InputContextInputMethodActivated);

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    // type 'i'
    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('i', state);
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    // type 'n'
    ic.setSurrounding("i\n", 1, 1);
    ic.typeChar('n', state);
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    // type 's' -> triggers replace to "ín"
    ic.setSurrounding("in\n", 2, 2);
    ic.typeChar('s', state);
    EXPECT_EQ(uinput_calls, 1);
    EXPECT_TRUE(state->isDeleting());

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    EXPECT_EQ(ic.commits.back(), "ín");

    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    // simulate user clearing all text on twitter (dom cleared to empty line)
    ic.setSurrounding("\n", 0, 0);

    // user types 'i' again -> must forward cleanly with fresh buffer
    EXPECT_FALSE(ic.typeChar('i', state));
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    // user types 'n'
    ic.setSurrounding("i\n", 1, 1);
    EXPECT_FALSE(ic.typeChar('n', state));
    engine_->deactivate(entry, deact_event);
    engine_->activate(entry, act_event);

    // user types 's' -> must produce "ín", not swallowed or forwarded
    ic.setSurrounding("in\n", 2, 2);
    ic.typeChar('s', state);
    EXPECT_EQ(uinput_calls, 2);
    EXPECT_TRUE(state->isDeleting());

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    EXPECT_EQ(ic.commits.back(), "ín");
}

TEST_F(RegressionCorpusTest, test_regression_unknown_site_draftjs_auto_detect) {
    setenv("CLAK_ADAPTIVE", "1", 1);
    // unknown domain not in hardcoded list
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Some React App - random-site.org", 1234});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uint32_t last_post_delay = 0;
    uint32_t last_gap_ms = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t post_delay, uint32_t, uint32_t gap) {
        uinput_calls++;
        last_post_delay = post_delay;
        last_gap_ms = gap;
        return true;
    });

    // initially not draftjs
    EXPECT_FALSE(state->isDraftJsEditor());

    // 1st mismatch: must NOT switch to WebDraftJs on a single lagging event
    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('d', state);
    EXPECT_FALSE(ic.deletions.empty());
    ic.setSurrounding("dđ", 2, 2);
    ic.typeChar(' ', state);
    EXPECT_FALSE(state->isDraftJsEditor());

    // 2nd mismatch: still must NOT switch to WebDraftJs
    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('d', state);
    ic.setSurrounding("dđ", 2, 2);
    ic.typeChar(' ', state);
    EXPECT_FALSE(state->isDraftJsEditor());

    // 3rd consecutive mismatch: now switches to WebDraftJs
    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('d', state);
    ic.setSurrounding("dđ", 2, 2);
    ic.typeChar('d', state);

    EXPECT_TRUE(state->isDraftJsEditor());
    EXPECT_TRUE(state->isRichTextEditor());

    // next deletion must use uinput with draftjs pacing (adaptive post_delay >= kDraftJsPostDelayMs)
    EXPECT_GT(uinput_calls, 0);
    EXPECT_GE(last_post_delay, config::kDraftJsPostDelayMs);
    EXPECT_GE(last_gap_ms, config::kDraftJsGapMs);

    // focus change (onDeactivate) must reset WebDraftJs classification
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    state->onDeactivate();
    EXPECT_FALSE(state->isDraftJsEditor());
    EXPECT_FALSE(state->isRichTextEditor());
    unsetenv("CLAK_ADAPTIVE");
}

TEST_F(RegressionCorpusTest, test_regression_backspace_hold_continues_deleting_when_composing_empties) {
    platform::setMockActiveWindow(platform::WindowInfo{"gedit", "Untitled Document", 4567});
    MockInputContext ic(instance_->inputContextManager(), "gedit");
    auto* state = ic.propertyFor(&engine_->factory());

    // type "tieng"
    ic.typeString("tieng", state);

    // initial backspace down press while composing (deletes 'g')
    bool filtered = ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, state);
    EXPECT_FALSE(filtered);

    // key-repeats delete 'n', 'e', 'i'
    for (int i = 0; i < 3; ++i) {
        bool rep_filtered = ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, state);
        EXPECT_FALSE(rep_filtered);
    }

    // next repeat deletes final character 't' and empties composing buffer
    bool empty_filtered = ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, state);
    EXPECT_FALSE(empty_filtered);

    // subsequent key-repeats while still held down must continue to forward freely
    bool repeat_filtered1 = ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, state);
    EXPECT_FALSE(repeat_filtered1);
    bool repeat_filtered2 = ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, state);
    EXPECT_FALSE(repeat_filtered2);

    // key release
    ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), true, state);

    // subsequent new backspace press is forwarded normally
    bool new_press_filtered = ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, state);
    EXPECT_FALSE(new_press_filtered);
}

TEST_F(RegressionCorpusTest, test_regression_backspace_hold_does_not_suppress_non_composing_text) {
    platform::setMockActiveWindow(platform::WindowInfo{"gedit", "Untitled Document", 4567});
    MockInputContext ic(instance_->inputContextManager(), "gedit");
    auto* state = ic.propertyFor(&engine_->factory());

    state->reset(true);

    // hold backspace without composing
    bool filtered1 = ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, state);
    EXPECT_FALSE(filtered1);

    // repeat events must not be suppressed
    for (int i = 0; i < 5; ++i) {
        bool repeat_filtered = ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, state);
        EXPECT_FALSE(repeat_filtered);
    }
}

TEST_F(RegressionCorpusTest, test_regression_zero_cursor_surrounding_never_crashes_compositor) {
    // When an editor (e.g. Twitter/DraftJS on GNOME Wayland) reports cursor 0 in surrounding text
    // while replacing 'dd' -> 'đ', calling deleteSurroundingText(-1, 1) violates Wayland protocol
    // and causes Mutter (GNOME Shell) to crash with SIGABRT (assertion before >= start failed).
    // Clak must detect cursor < real_bs, never invoke deleteSurroundingText, and route safely to uinput.
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        uinput_bs_sent = count;
        return true;
    });

    // Twitter Tweet composer on Wayland reports newline with cursor 0
    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('d', state);

    // DraftJS React DOM re-renders without updating surrounding text cursor (cursor remains 0)
    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('d', state);

    // Must NEVER call deleteSurroundingText (which crashes Mutter)
    EXPECT_TRUE(ic.deletions.empty());

    // Must route to uinput with 1 deletion + 1 sentinel = 2 backspaces
    EXPECT_EQ(uinput_calls, 1);
    EXPECT_EQ(uinput_bs_sent, 2);
    EXPECT_TRUE(state->isDeleting());

    // 1st underflow event must NOT flag editor as DraftJS yet (requires 3 consecutive events)
    EXPECT_FALSE(state->isDraftJsEditor());
    EXPECT_FALSE(state->isRichTextEditor());

    // Send backspaces to finish deletion and commit 'đ'
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);

    EXPECT_FALSE(state->isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đ");

    // 2nd underflow event: still not DraftJS
    ic.typeChar(' ', state);
    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('d', state);
    EXPECT_FALSE(state->isDraftJsEditor());
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);

    // 3rd consecutive underflow event: now flagged as DraftJS/RichText
    ic.typeChar(' ', state);
    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('d', state);
    EXPECT_TRUE(state->isDraftJsEditor());
    EXPECT_TRUE(state->isRichTextEditor());
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);

    // Focus switch resets DraftJS flag
    state->onDeactivate();
    EXPECT_FALSE(state->isDraftJsEditor());
    EXPECT_FALSE(state->isRichTextEditor());
}

TEST(SiteDetection, MatchesOnlyCompleteHostLabels) {
    for (const auto* title : {"dropbox.com", "netflix.com", "x.com.example.org", "x.com.invalid",
                              "https://example.org/?q=x.com", "example.org/path/x.com",
                              "example.org/?next=https://x.com", "https://x.com - Google Search",
                              "https://x.com@example.org/", "notfacebook.com", "messenger.com.fake",
                              "nottiktok.com", "fakeclaude.ai", "notdocs.google.com", "threads.net.evil",
                              "C++ threads", "Guide to Twitter", "Facebook support", "How to use Google Docs",
                              "Messenger - Google Search", "x.com - Google Search", "X / XML"}) {
        SCOPED_TRACE(title);
        const auto site = apps::extractDomain("google-chrome", title);
        EXPECT_FALSE(apps::isForceUinputSite(site)) << site;
        EXPECT_FALSE(apps::isMetaSite(site)) << site;
        EXPECT_FALSE(apps::isClaudeSite(site)) << site;
    }
}

TEST(SiteDetection, RecognizesHostsAndBrowserTitles) {
    for (const auto* title : {"X.COM", "X.COM.", "https://user:pass@M.X.COM:443/path",
                              "mobile.Twitter.COM", "Home / X - Google Chrome", "Threads - Helium"}) {
        EXPECT_TRUE(apps::isDraftJsSite(apps::extractDomain("google-chrome", title))) << title;
    }
    EXPECT_TRUE(apps::isMessengerSite("M.Facebook.COM"));
    EXPECT_TRUE(apps::isMessengerSite(apps::extractDomain("ardia", "(3) Messenger | Chat")));
    EXPECT_TRUE(apps::isGoogleDocsSite(apps::extractDomain("helium", "Notes - Google Docs")));
    EXPECT_TRUE(apps::isTikTokSite("www.TIKTOK.COM"));
    EXPECT_TRUE(apps::isClaudeSite("chat.Claude.ai"));
    EXPECT_EQ(apps::extractDomain("google-chrome", ""), "google-chrome");
    for (const auto* app : {"codex-desktop", "knowledge", "zenity", "operations", "electron-chat"}) {
        EXPECT_EQ(apps::extractDomain(app, "Home / X"), app);
    }
    EXPECT_TRUE(apps::isChromiumApp("com.google.Chrome"));
    EXPECT_TRUE(apps::isGeckoApp("org.mozilla.firefox"));
}

TEST_F(RegressionCorpusTest, OrdinaryEditorContentDoesNotTriggerSpecialRouting) {
    for (const auto* text : {"  ", "\xc2\xa0\xc2\xa0", "What is happening?!\n\n", "đang diễn ra\n\n"}) {
        SCOPED_TRACE(text);
        MockInputContext ic(instance_->inputContextManager(), "google-chrome");
        ic.auto_update_surrounding = true;
        ime::ClakState state(engine_.get(), &ic);
        const auto cursor = utils::utf8CharCount(text);
        ic.setSurrounding(text, cursor, cursor);
        ic.typeChar('a', &state);
        EXPECT_FALSE(state.shouldUseUinput(true, 0, ic.surroundingText()));
        ic.typeChar('a', &state);
        EXPECT_FALSE(state.isDraftJsEditor());
        EXPECT_FALSE(state.isRichTextEditor());
        EXPECT_EQ(ic.surroundingText().text(), std::string(text) + "â");
        EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
    }
}

TEST_F(RegressionCorpusTest, test_regression_twitter_draftjs_newline_proactive_detection) {
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Home / X", 1234});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    ic.setSurrounding("What is happening?!\n\n", 21, 21);
    ic.typeChar('d', state);
    ic.typeChar('d', state);

    // Must NEVER call deleteSurroundingText
    EXPECT_TRUE(ic.deletions.empty());
    // Must use uinput
    EXPECT_GT(uinput_calls, 0);
    EXPECT_TRUE(state->isDraftJsEditor());
    EXPECT_TRUE(state->isRichTextEditor());

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đ");
}

TEST_F(RegressionCorpusTest, test_regression_twitter_space_does_not_clear_draftjs_mode) {
    // When typing consecutive words in Twitter composer separated by space,
    // the DraftJS editor detection must persist and NOT be cleared by space or word reset.
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Home / X", 12345});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    // 1st word: "dd" -> "đ" in DraftJS
    ic.setSurrounding("\n\n", 2, 2);
    ic.typeChar('d', state);
    ic.typeChar('d', state);
    EXPECT_TRUE(state->isDraftJsEditor());
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_EQ(ic.commits.back(), "đ");

    // Type space
    ic.typeChar(' ', state);
    // DraftJS mode MUST NOT be cleared by typing space!
    EXPECT_TRUE(state->isDraftJsEditor());

    // 2nd word: "dd" -> "đ"
    size_t prev_uinput = uinput_calls;
    ic.typeChar('d', state);
    ic.typeChar('d', state);

    // 2nd word must also route to uinput and never call deleteSurroundingText
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_GT(uinput_calls, prev_uinput);

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_EQ(ic.commits.back(), "đ");
}

TEST_F(RegressionCorpusTest, test_regression_terminal_kitty_tone_undo_ass_to_as) {
    // In terminal emulators (e.g. Kitty running zsh), surrounding text is ignored or unsupported by PTY.
    // Typing 'a' + 's' -> 'á', then typing 's' again must undo tone to 'as' using uinput backspace,
    // never deleteSurroundingText (which causes 'aá' or 'aáas').
    platform::setMockActiveWindow(platform::WindowInfo{"kitty", "kitty", 1234});
    MockInputContext ic(instance_->inputContextManager(), "kitty");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        uinput_bs_sent += count;
        return true;
    });

    // 1. Type 'a' -> forward key (del=0)
    ic.typeChar('a', state);
    EXPECT_TRUE(ic.commits.empty());
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_EQ(uinput_calls, 0);

    // 2. Type 's' -> replace 'a' with 'á' via uinput (1 bs + 1 sentinel = 2 bs)
    ic.typeChar('s', state);
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_EQ(uinput_calls, 1);
    EXPECT_EQ(uinput_bs_sent, 2);
    EXPECT_TRUE(state->isDeleting());

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "á");

    // 3. Type 's' -> tone undo: replace 'á' with 'as' via uinput (1 bs + 1 sentinel = 2 bs)
    ic.typeChar('s', state);
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_EQ(uinput_calls, 2);
    EXPECT_EQ(uinput_bs_sent, 4);
    EXPECT_TRUE(state->isDeleting());

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "as");
}

TEST_F(RegressionCorpusTest, test_regression_antigravity_vscode_uses_native_surrounding_text_not_uinput) {
    // Antigravity / VSCode is an Electron application. It natively and reliably supports
    // Wayland deleteSurroundingText. It must NOT be treated as a Linux terminal,
    // avoiding synthetic uinput backspaces that race with Electron's DOM and eat characters.
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity", "antigravity", 1234});
    MockInputContext ic(instance_->inputContextManager(), "antigravity");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('a', state);

    ic.setSurrounding("a", 1, 1);
    ic.typeChar('s', state);

    // Must use native deleteSurroundingText, NOT uinput!
    EXPECT_EQ(uinput_calls, 0);
    EXPECT_FALSE(ic.deletions.empty());
    EXPECT_EQ(ic.deletions.back().first, -1);
    EXPECT_EQ(ic.deletions.back().second, 1);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "á");
}

TEST_F(RegressionCorpusTest, test_regression_antigravity_double_newline_chat_never_routes_to_uinput) {
    // In Antigravity / Electron chat prompt, surrounding text ends with "\n\n".
    // Clak must NEVER classify Antigravity as DraftJS or route to Uinput on double newline.
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity", "Antigravity", 1234});
    MockInputContext ic(instance_->inputContextManager(), "antigravity");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    ic.setSurrounding("\n\n", 0, 0);
    ic.typeChar('a', state);

    ic.setSurrounding("a\n\n", 1, 1);
    ic.typeChar('s', state);

    EXPECT_FALSE(state->isDraftJsEditor());
    EXPECT_FALSE(state->isRichTextEditor());
    EXPECT_EQ(uinput_calls, 0);
    EXPECT_FALSE(ic.deletions.empty());
    EXPECT_EQ(ic.deletions.back().first, -1);
    EXPECT_EQ(ic.deletions.back().second, 1);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "á");
}

TEST_F(RegressionCorpusTest, test_regression_brave_fast_typing_stale_surrounding_never_falls_back_to_uinput) {
    // When typing fast in Brave on normal web pages, surrounding text may lag behind (actualWord == preWord).
    // SurroundingVerifier must recognize this as normal IPC latency and NOT increment mismatch count
    // or auto-switch to Uinput.
    platform::setMockActiveWindow(platform::WindowInfo{"brave", "Google - Brave", 5678});
    MockInputContext ic(instance_->inputContextManager(), "brave");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    for (int i = 0; i < 5; ++i) {
        state->reset();
        ic.clearHistory();

        // Type 'a'
        ic.setSurrounding("hello ", 6, 6);
        ic.typeChar('a', state);

        // Type 's' -> replaces 'a' with 'á'
        ic.setSurrounding("hello a", 7, 7);
        ic.typeChar('s', state);

        // Next keystroke 't' arrives while surrounding text is still lagging at "hello a" (preWord)
        ic.setSurrounding("hello a", 7, 7);
        ic.typeChar('t', state);

        // Must NOT switch to uinput!
        EXPECT_FALSE(state->isDraftJsEditor());
        EXPECT_FALSE(state->isRichTextEditor());
        EXPECT_EQ(uinput_calls, 0);
    }
}

TEST_F(RegressionCorpusTest, test_regression_vscode_fast_typing_does_not_falsely_switch_to_uinput) {
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity-ide", "antigravity", 1234});
    MockInputContext ic(instance_->inputContextManager(), "antigravity-ide");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    // fast typing in editor must not trigger uinput
    ic.setSurrounding("xo\n", 2, 2);
    ic.typeChar('a', state);

    ic.setSurrounding("xoa\n", 3, 3);
    ic.typeChar('s', state);

    EXPECT_FALSE(ic.deletions.empty());
    EXPECT_EQ(uinput_calls, 0u);
    EXPECT_FALSE(state->isRichTextEditor());

    // immediate space arrives before wayland roundtrip
    ic.typeChar(' ', state);
    EXPECT_FALSE(state->isRichTextEditor());
    EXPECT_EQ(uinput_calls, 0u);

    // subsequent typing continues using surrounding text
    ic.setSurrounding("xóa \n", 4, 4);
    ic.typeChar('e', state);
    ic.setSurrounding("xóa e\n", 5, 5);
    ic.typeChar('e', state);
    EXPECT_FALSE(state->isRichTextEditor());
    EXPECT_EQ(uinput_calls, 0u);
}

TEST_F(RegressionCorpusTest, test_regression_vscode_editor_fast_consecutive_keys_never_triggers_uinput) {
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity-ide", "antigravity", 1234});
    MockInputContext ic(instance_->inputContextManager(), "antigravity-ide");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    // typing in antigravity chat or code editor with existing sentence
    ic.setSurrounding("thanh status bar chi credit ", 28, 28);
    ic.typeChar('u', state);
    ic.typeChar('s', state);
    ic.typeChar('s', state);
    ic.typeChar('a', state);

    // must never switch to rich text or uinput
    EXPECT_FALSE(state->isRichTextEditor());
    EXPECT_FALSE(state->isDraftJsEditor());
    EXPECT_EQ(uinput_calls, 0u);
    EXPECT_EQ(state->currentProfile()->name(), "VSCode-SurroundingText");
}

TEST_F(RegressionCorpusTest, test_regression_vscode_terminal_frozen_cursor_restores_when_resumed) {
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity-ide", "antigravity", 1234});
    MockInputContext ic(instance_->inputContextManager(), "antigravity-ide");
    auto* state = ic.propertyFor(&engine_->factory());

    // 5 consecutive keys with frozen cursor at empty text in terminal
    ic.setSurrounding("", 0, 0);
    ic.typeChar('k', state);
    ic.typeChar('l', state);
    ic.typeChar('m', state);
    ic.typeChar('n', state);
    ic.typeChar('p', state);
    EXPECT_TRUE(state->isRichTextEditor());

    // cursor moves when switching to editor, restoring surrounding text
    ic.setSurrounding("function test()", 8, 8);
    ic.typeChar('a', state);
    EXPECT_FALSE(state->isRichTextEditor());
}

TEST_F(RegressionCorpusTest, test_regression_vscode_terminal_frozen_cursor_non_zero_switches_to_uinput) {
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity-ide", "antigravity", 1234});
    MockInputContext ic(instance_->inputContextManager(), "antigravity-ide");
    auto* state = ic.propertyFor(&engine_->factory());

    // 4 consecutive keys with frozen cursor at existing command text
    ic.setSurrounding("uus", 3, 3);
    ic.typeChar('p', state);
    ic.typeChar('u', state);
    ic.typeChar('s', state);
    ic.typeChar('h', state);
    EXPECT_TRUE(state->isRichTextEditor());
}

TEST_F(RegressionCorpusTest, test_regression_vscode_terminal_git_push_keeps_uinput_across_space_and_word_boundary) {
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity-ide", "antigravity", 1234});
    MockInputContext ic(instance_->inputContextManager(), "antigravity-ide");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    // type "git" in terminal with frozen cursor at empty string
    ic.setSurrounding("", 0, 0);
    ic.typeChar('g', state);
    ic.typeChar('i', state);
    ic.typeChar('t', state);
    EXPECT_TRUE(state->isRichTextEditor());

    // terminal helper textarea updates to a single dummy space
    ic.setSurrounding(" ", 1, 1);
    ic.typeChar(' ', state);
    EXPECT_TRUE(state->isRichTextEditor());

    // type "push": "p", "u", "s" where 's' forms 'pú'
    // must stay in uinput mode and not call deleteSurroundingText
    ic.typeChar('p', state);
    ic.typeChar('u', state);
    ic.typeChar('s', state);
    EXPECT_GT(uinput_calls, 0u);
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_TRUE(state->isRichTextEditor());

    // complete uinput backspace deletion
    while (state->isDeleting()) {
        ic.sendCleanBackspace(state);
    }

    // second 's' cancels tone to "pus" via uinput backspace
    size_t uinput_before_second_s = uinput_calls;
    ic.typeChar('s', state);
    EXPECT_GT(uinput_calls, uinput_before_second_s);
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_TRUE(state->isRichTextEditor());
}

TEST_F(RegressionCorpusTest, test_regression_vscode_terminal_capability_flag_immediately_uses_terminal_profile) {
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity-ide", "antigravity", 1234});
    MockInputContext ic(instance_->inputContextManager(), "antigravity-ide");
    ic.setCapabilityFlags(fcitx::CapabilityFlag::Terminal);
    auto* state = ic.propertyFor(&engine_->factory());

    // terminal capability flag immediately disables surrounding text
    EXPECT_EQ(state->currentProfile()->name(), "Terminal-Uinput");
    EXPECT_FALSE(state->currentProfile()->allowsSurroundingText());
    EXPECT_TRUE(state->currentProfile()->forcesUinput());
}

TEST_F(RegressionCorpusTest, test_regression_surrounding_subframe_rapid_replacement_buffered_and_replayed) {
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity-ide", "antigravity", 1234});
    fcitx::InputContextManager manager;
    MockInputContext ic(manager, "antigravity-ide");
    ic.setFrontend("wayland_v2");
    ic.focusIn();
    ime::ClakState focused(engine_.get(), &ic);
    auto* state = &focused;

    // type d, o, d to get đo
    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('o', state);
    ic.setSurrounding("do", 2, 2);
    ic.typeChar('d', state);

    // type o, replaces đo with đô
    ic.setSurrounding("đo", 2, 2);
    ic.typeChar('o', state);

    // rapid tone key j arrives while surrounding text is lagging at đo
    ic.typeChar('j', state);
    EXPECT_EQ(state->bufferedKeysCount(), 1u);

    // wayland roundtrip completes and updates surrounding text to đô
    ic.setSurrounding("đô", 2, 2);

    auto exit_timer = instance_->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC,
        fcitx::now(CLOCK_MONOTONIC) + 25000ULL,
        1000,
        [this](fcitx::EventSourceTime*, uint64_t) {
            instance_->eventLoop().exit();
            return true;
        }
    );
    instance_->eventLoop().exec();

    // after replay, buffered key j replaces ô with ộ without corruption
    EXPECT_EQ(state->bufferedKeysCount(), 0u);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ộ");
    EXPECT_FALSE(state->isRichTextEditor());
}

TEST_F(RegressionCorpusTest, test_regression_twitter_early_completion_preserves_sentinel_absorption) {
    // When text-input reactivation completes uinput deletion early during DraftJS typing,
    // subsequent reset or deactivate events must not wipe out in_flight_sentinel_count_,
    // ensuring trailing sentinel backspaces are absorbed and never leak into the application.
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Home / X", 12345});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    auto* state = ic.propertyFor(&engine_->factory());

    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        return true;
    });

    // Mark as DraftJS editor
    ic.setSurrounding("\n\n", 2, 2);
    ic.typeChar('b', state);
    ic.typeChar('a', state);
    ic.typeChar('i', state);
    ic.typeChar('f', state); // REPLACE del=2, commit='ài', expected=3 backspaces (2 real + 1 sentinel)

    // Receive first 2 real backspaces
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);

    // Text-input reactivates during in-flight deletion
    fcitx::InputContextEvent act_event(&ic, fcitx::EventType::InputContextFocusIn);
    fcitx::InputMethodEntry dummy_entry("clak", "Clak", "vi", "clak");
    engine_->activate(dummy_entry, act_event);
    EXPECT_TRUE(state->isDeleting());

    // Deactivate / reset event fires from compositor during in-flight deletion
    fcitx::InputContextEvent deact_event(&ic, fcitx::EventType::InputContextFocusOut);
    engine_->deactivate(dummy_entry, deact_event);
    state->reset(/*force=*/false);
    EXPECT_TRUE(state->isDeleting());

    // The trailing sentinel backspace arrives from uinput, completing deletion cleanly
    ic.clearHistory();
    bool filtered = ic.sendCleanBackspace(state);

    EXPECT_TRUE(filtered);
    EXPECT_FALSE(state->isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ài");
    EXPECT_TRUE(ic.forwarded_keys.empty());
}

TEST_F(RegressionCorpusTest, test_regression_buffered_forward_key_batches_with_pending_commit) {
    // When typing fast in browsers/DraftJS, a vowel or space typed during uinput deletion
    // must be batched into a single commitString with the pending replacement, preventing
    // the second commit from overwriting the first in Wayland/Chromium.
    platform::setMockActiveWindow(platform::WindowInfo{"helium", "x.com", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    auto* state = ic.propertyFor(&engine_->factory());

    // Initial word typing
    ic.typeChar('m', state);
    ic.typeChar('o', state);
    ic.typeChar('o', state); // triggers REPLACE del=1, commit="ô", expected=2 backspaces

    EXPECT_TRUE(state->isDeleting());

    // User types 'i' while uinput deletion is in flight
    ic.typeChar('i', state);

    // Now sentinel backspaces arrive from uinput
    ic.clearHistory();
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state); // completes deletion

    EXPECT_FALSE(state->isDeleting());
    // Must be committed as a single batched commit 'ôi', not separate 'ô' then 'i'
    ASSERT_EQ(ic.commits.size(), 1u);
    EXPECT_EQ(ic.commits[0], "ôi");

    // Also test space buffered during replacement: 'toans '
    state->reset(/*force=*/true);
    ic.clearHistory();
    ic.typeChar('t', state);
    ic.typeChar('o', state);
    ic.typeChar('a', state);
    ic.typeChar('n', state);
    ic.typeChar('s', state); // REPLACE del=2, commit="án"
    EXPECT_TRUE(state->isDeleting());

    // User buffers space while deletion is in flight
    ic.typeChar(' ', state);

    // Complete backspaces (2 real + 1 sentinel = 3 backspaces)
    ic.clearHistory();
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);

    EXPECT_FALSE(state->isDeleting());
    ASSERT_EQ(ic.commits.size(), 1u);
    EXPECT_EQ(ic.commits[0], "án ");
}

TEST_F(RegressionCorpusTest, EditorFeedbackRequiresVisibleReplacementsAcrossBrowserProfiles) {
    for (const char* site : {"x.com", "tiktok.com", "claude.ai", "docs.google.com"}) {
        SCOPED_TRACE(site);
        platform::setMockActiveWindow(platform::WindowInfo{"helium", site, 1234});
        MockInputContext ic(instance_->inputContextManager(), "helium");
        ime::ClakState state(engine_.get(), &ic);
        std::vector<uint32_t> delays;
        uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t post, uint32_t, uint32_t) {
            delays.push_back(post);
            return true;
        });
        std::string prefix;
        for (unsigned i = 0; i < 4; ++i) {
            ic.setSurrounding(prefix, 2*i, 2*i);
            ic.typeChar('d', &state);
            ic.setSurrounding(prefix + "d", 2*i+1, 2*i+1);
            ic.typeChar('d', &state);
            ASSERT_EQ(state.expectedBackspaces(), 2u);
            ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, &state);
            ic.sendKey(FcitxKey_BackSpace, fcitx::KeyStates(), false, &state);
            ASSERT_FALSE(state.isDeleting());
            ASSERT_FALSE(ic.commits.empty());
            ASSERT_EQ(ic.commits.back(), "đ");
            EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
            // The third replacement returns stale text. Revoke the reduction.
            prefix += i == 2 ? "d" : "đ";
            ic.setSurrounding(prefix, 2*i+1, 2*i+1);
            ic.typeChar(' ', &state);
            prefix += " ";
        }
        ASSERT_EQ(delays.size(), 4u);
        EXPECT_EQ(delays[1], delays[0]);
        EXPECT_LT(delays[2], delays[0]);
        EXPECT_EQ(delays[3], delays[0]);
        uinput::UinputTool::instance().clearMockHandler();
    }
}

TEST_F(RegressionCorpusTest, test_regression_tiktok_uses_uinput_with_draftjs_pacing) {
    setenv("CLAK_ADAPTIVE", "1", 1);
    // tiktok comment box uses react contenteditable where surrounding text freezes at cursor 0
    // clak must use uinput with draftjs pacing to ensure reliable deletions without compositor crash or key swallowing
    platform::setMockActiveWindow(platform::WindowInfo{"helium", "tiktok.com", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uint32_t last_post_delay = 0;
    uint32_t last_gap_ms = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t post_delay, uint32_t, uint32_t gap_ms) {
        uinput_calls++;
        last_post_delay = post_delay;
        last_gap_ms = gap_ms;
        return true;
    });

    ic.setSurrounding("m", 1, 1);
    ic.typeChar('o', state);
    ic.setSurrounding("mo", 2, 2);
    ic.typeChar('o', state); // REPLACE del=1, commit="ô"

    // uses uinput with draftjs pacing
    EXPECT_TRUE(state->isDeleting());
    EXPECT_EQ(uinput_calls, 1u);
    EXPECT_GE(last_post_delay, config::kDraftJsPostDelayMs);
    EXPECT_GE(last_gap_ms, config::kDraftJsGapMs);

    // complete backspaces
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ô");

    // typing with frozen cursor 0 (react contenteditable): must route via uinput and never get stuck
    ic.clearHistory();
    state->reset(/*force=*/true);
    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("\n", 0, 0);
    ic.typeChar('d', state);

    EXPECT_TRUE(state->isDeleting());
    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "đ");
    unsetenv("CLAK_ADAPTIVE");
}

TEST_F(RegressionCorpusTest, ClaudeSearchUsesSharedEditorPacing) {
    setenv("CLAK_ADAPTIVE", "1", 1);
    platform::setMockActiveWindow(platform::WindowInfo{"helium", "claude.ai", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uint32_t last_post_delay = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t post_delay, uint32_t, uint32_t) {
        uinput_calls++;
        last_post_delay = post_delay;
        return true;
    });

    // typing 'booj' -> 'bộ'
    ic.setSurrounding("", 0, 0);
    ic.typeChar('b', state);
    ic.setSurrounding("b", 1, 1);
    ic.typeChar('o', state);
    ic.setSurrounding("bo", 2, 2);
    ic.typeChar('o', state); // replaces 'o' with 'ô'

    EXPECT_TRUE(state->isDeleting());
    EXPECT_EQ(uinput_calls, 1u);
    EXPECT_EQ(state->currentProfile()->name(), "DraftJS-Uinput");
    EXPECT_EQ(last_post_delay, config::kDraftJsPostDelayMs);
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    EXPECT_EQ(ic.commits.back(), "ô");

    ic.setSurrounding("bô", 2, 2);
    ic.typeChar('j', state); // replaces 'ô' with 'ộ'
    EXPECT_TRUE(state->isDeleting());
    EXPECT_EQ(uinput_calls, 2u);

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());
    EXPECT_EQ(ic.commits.back(), "ộ");
    unsetenv("CLAK_ADAPTIVE");
}

TEST_F(RegressionCorpusTest, ClaudeChatUsesUinputFromFirstEditWithoutPreedit) {
    platform::setMockActiveWindow(platform::WindowInfo{"ardia", "Notes - Claude - Ardia", 1234});
    for (bool multiline : {true, false}) {
        MockInputContext ic(instance_->inputContextManager(), "ardia");
        ic.setFrontend("wayland_v2");
        ic.setMultilineCapability(multiline);
        ic.setCapabilityFlags(ic.capabilityFlags() | fcitx::CapabilityFlag::Preedit |
                              fcitx::CapabilityFlag::FormattedPreedit | fcitx::CapabilityFlag::ClientUnfocusCommit);
        ime::ClakState state(engine_.get(), &ic);
        uint32_t delay = 0, gap = 0;
        uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t post, uint32_t, uint32_t spacing) {
            delay = post;
            gap = spacing;
            return true;
        });
        ic.setSurrounding("\n", 0, 0);
        ic.typeChar('d', &state);
        ic.setSurrounding("d\n", 1, 1);
        ic.typeChar('d', &state);
        ASSERT_EQ(state.currentProfile()->name(), "DraftJS-Uinput");
        EXPECT_EQ(delay, config::kDraftJsPostDelayMs);
        EXPECT_EQ(gap, config::kDraftJsGapMs);
        ASSERT_EQ(state.expectedBackspaces(), 2u);
        EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
        ic.sendCleanBackspace(&state);
        ic.sendCleanBackspace(&state);
        ASSERT_FALSE(ic.commits.empty());
        EXPECT_EQ(ic.commits.back(), "đ");
        EXPECT_TRUE(ic.deletions.empty());
        EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
        uinput::UinputTool::instance().clearMockHandler();
    }
}

TEST_F(RegressionCorpusTest, ClaudeTabDoesNotOverrideArdiaAddressBar) {
    platform::setMockActiveWindow(platform::WindowInfo{"ardia", "Claude", 1234});
    MockInputContext ic(instance_->inputContextManager(), "ardia");
    ic.setFrontend("wayland_v2");
    ic.setCapabilityFlags(ic.capabilityFlags() | fcitx::CapabilityFlag::Url |
                          fcitx::CapabilityFlag::ClientUnfocusCommit);
    ime::ClakState state(engine_.get(), &ic);
    ic.setSurrounding("\n", 0, 0);
    ic.typeString("dee", &state);
    EXPECT_EQ(state.currentProfile()->name(), "address-bar");
    ASSERT_EQ(state.expectedBackspaces(), 3u);
    for (int i = 0; i < 3; ++i) ic.sendCleanBackspace(&state);
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ê");
    EXPECT_TRUE(ic.inputPanel().clientPreedit().empty());
}

TEST(SiteDetection, ClaudeProfileRespectsAppOverridesAndHostBoundaries) {
    auto profile = [](const std::string& app, const std::string& site, int mode) {
        return apps::createAppProfile(app, site, false, false, false, mode);
    };
    EXPECT_TRUE(profile("ardia", "claude.ai", 2)->preventsUinput());
    EXPECT_FALSE(profile("quickshell", "claude.ai", 0)->forcesUinput());
    EXPECT_FALSE(profile("ardia", "claude.ai.example.org", 0)->forcesUinput());
    EXPECT_TRUE(profile("helium", "chat.claude.ai", 0)->forcesUinput());
}

TEST_F(RegressionCorpusTest, test_kde_support_and_shell_filtering) {
    // desktop shells must be recognized and filtered
    EXPECT_TRUE(de::isDesktopShell("gnome-shell"));
    EXPECT_TRUE(de::isDesktopShell("gjs"));
    EXPECT_TRUE(de::isDesktopShell("plasmashell"));
    EXPECT_TRUE(de::isDesktopShell("org.kde.plasmashell"));
    EXPECT_TRUE(de::isDesktopShell("plasma-desktop"));
    EXPECT_TRUE(de::isDesktopShell("krunner"));
    EXPECT_TRUE(de::isDesktopShell("org.kde.krunner"));
    EXPECT_TRUE(de::isDesktopShell("kscreenlocker_greet"));
    EXPECT_TRUE(de::isDesktopShell("org.kde.kscreenlocker"));
    EXPECT_TRUE(de::isDesktopShell("org.kde.polkit-kde-authentication-agent-1"));
    EXPECT_TRUE(de::isDesktopShell("xdg-desktop-portal-gnome"));

    // normal apps must not be considered desktop shells
    EXPECT_FALSE(de::isDesktopShell("firefox"));
    EXPECT_FALSE(de::isDesktopShell("google-chrome"));
    EXPECT_FALSE(de::isDesktopShell("konsole"));
    EXPECT_FALSE(de::isDesktopShell("yakuake"));
    EXPECT_FALSE(de::isDesktopShell("code"));

    // yakuake must be recognized as terminal app
    EXPECT_TRUE(apps::isTerminalApp("yakuake"));
    EXPECT_TRUE(apps::isTerminalApp("konsole"));
    EXPECT_TRUE(apps::isVteTerminalApp("terminal"));

    // appKey filtering with plasmashell fallback
    platform::setMockActiveWindow(platform::WindowInfo{"plasmashell", "plasmashell", 1234});
    MockInputContext ic(instance_->inputContextManager(), "plasmashell");
    ime::ClakState state(engine_.get(), &ic);
    EXPECT_EQ(state.appKey(), "default");

    // appKey filtering with gjs desktop shell
    platform::setMockActiveWindow(platform::WindowInfo{"gjs", "Desktop Icons", 5678});
    EXPECT_EQ(state.appKey(), "default");
}

TEST_F(RegressionCorpusTest, test_regression_firefox_collapsed_address_bar_autocompletion) {
    MockInputContext ic(instance_->inputContextManager(), "firefox");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    // collapsed cursor without active selection must never trigger autofill extra backspace
    ic.setSurrounding("youtube.com", 4, 4);
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));

    // selection extending to end of address bar correctly triggers autofill
    ic.setSurrounding("youtube.com", 4, 11);
    EXPECT_TRUE(state.isAutofillCertain(ic.surroundingText()));
}

TEST_F(RegressionCorpusTest, test_regression_multiline_ai_ghost_text_never_detected_as_autofill) {
    // multiline code with inline ghost text or selection across lines must not be detected as autofill
    MockInputContext ic(instance_->inputContextManager(), "code");
    ic.setUrlCapability(true);
    ime::ClakState state(engine_.get(), &ic);

    // multiline editor containing newlines
    ic.setSurrounding("function calculateTotal() {\n    return sum * tax;\n}", 26, 48);
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));

    // multiline cursor at 0
    ic.setSurrounding("const a = 1;\nconst b = 2;", 12, 12);
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));
}

TEST(SurroundingWindow, ExtractsUtf8WordsAndSelectionsByCharacter) {
    const std::string line = "🙂 ẩn danh";
    EXPECT_EQ(utils::extractWordBeforeCursor(line, 4), "ẩn");
    EXPECT_EQ(utils::extractWordBeforeCursor(line, 100), "danh");
    EXPECT_EQ(utils::extractSelection(line, 4, 2), "ẩn");
    EXPECT_EQ(utils::extractSelection(line, 0, 1), "🙂");
    EXPECT_EQ(utils::extractSelection(line, 5, 100), "danh");
    EXPECT_TRUE(utils::extractSelection(line, 100, 101).empty());
}

TEST(SurroundingWindow, MessengerUsesCharacterOffsetsForVietnameseAndEmoji) {
    const platform::SurroundingSnapshot first{"ẩn\n\n", 2, 2, true};
    EXPECT_TRUE(ime::SurroundingVerifier::looksLikeMessengerComposer(first));
    EXPECT_TRUE(ime::SurroundingVerifier::isFirstWordOfMessage(first));
    const platform::SurroundingSnapshot next{"đây là\n", 6, 6, true};
    EXPECT_TRUE(ime::SurroundingVerifier::looksLikeMessengerComposer(next));
    EXPECT_FALSE(ime::SurroundingVerifier::isFirstWordOfMessage(next));
    const platform::SurroundingSnapshot middle{"🙂 đây\n", 1, 1, true};
    EXPECT_FALSE(ime::SurroundingVerifier::looksLikeMessengerComposer(middle));
    EXPECT_TRUE(ime::SurroundingVerifier::isFirstWordOfMessage(middle));
    const platform::SurroundingSnapshot emoji{"🙂 x\n", 3, 3, true};
    EXPECT_TRUE(ime::SurroundingVerifier::looksLikeMessengerComposer(emoji));
    EXPECT_FALSE(ime::SurroundingVerifier::isFirstWordOfMessage(emoji));
}

TEST_F(RegressionCorpusTest, CodexTrailingNewlinesDoNotOverrideAdaptiveDelay) {
    auto delayFor = [&](const std::string& app, const std::string& title, const std::string& text) {
        platform::setMockActiveWindow(platform::WindowInfo{app, title, 1234});
        MockInputContext ic(instance_->inputContextManager(), app);
        ic.setSurroundingEnabled(false); // Exercise uinput with a cached snapshot.
        ime::ClakState state(engine_.get(), &ic);
        uint32_t delay = 0;
        uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t post, uint32_t, uint32_t) {
            delay = post;
            return true;
        });
        ic.typeChar('a', &state);
        const auto cursor = utils::utf8CharCount(text.substr(0, text.find('\n')));
        ic.setSurrounding(text, cursor, cursor);
        ic.typeChar('a', &state);
        EXPECT_TRUE(state.isDeleting());
        uinput::UinputTool::instance().clearMockHandler();
        return delay;
    };

    const auto first = delayFor("codex-desktop", "ChatGPT", "a\n");
    const auto later = delayFor("codex-desktop", "Codex", "đang a\n\n");
    EXPECT_LT(first, 40u);
    EXPECT_LT(later, 40u);
    EXPECT_EQ(first, later);
    EXPECT_LT(delayFor("google-chrome", "", "a\n"), 40u);
    EXPECT_LT(delayFor("google-chrome", "example.org", "đang a\n\n"), 40u);
    if (de::isKdeSession()) {
        EXPECT_EQ(delayFor("google-chrome", "Messenger", "a\n"), 60u);
        EXPECT_EQ(delayFor("google-chrome", "Messenger", "đang a\n\n"), 40u);
    }
}

TEST_F(RegressionCorpusTest, test_regression_messenger_composer_shape_and_settle_pacing) {
    // messenger composer shape detection by \n\n or \n placeholder
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");

    // empty placeholder with \n
    ic.setSurrounding("\n", 0, 0);
    EXPECT_TRUE(ime::SurroundingVerifier::looksLikeMessengerComposer(ime::toSnapshot(ic.surroundingText())));
    EXPECT_TRUE(ime::SurroundingVerifier::isFirstWordOfMessage(ime::toSnapshot(ic.surroundingText())));

    // first word of message with \n\n after cursor
    ic.setSurrounding("xin\n\n", 3, 3);
    EXPECT_TRUE(ime::SurroundingVerifier::looksLikeMessengerComposer(ime::toSnapshot(ic.surroundingText())));
    EXPECT_TRUE(ime::SurroundingVerifier::isFirstWordOfMessage(ime::toSnapshot(ic.surroundingText())));

    // subsequent words of message
    ic.setSurrounding("xin chao cac ban\n\n", 16, 16);
    EXPECT_TRUE(ime::SurroundingVerifier::looksLikeMessengerComposer(ime::toSnapshot(ic.surroundingText())));
    EXPECT_FALSE(ime::SurroundingVerifier::isFirstWordOfMessage(ime::toSnapshot(ic.surroundingText())));

    // facebook post box ending with \n\n
    ic.setSurrounding("hom nay troi dep qua\n\n", 20, 20);
    EXPECT_TRUE(ime::SurroundingVerifier::looksLikeFacebookComposer(ime::toSnapshot(ic.surroundingText())));
}

TEST_F(RegressionCorpusTest, test_regression_fixed_delay_env_override_locks_pacing) {
    setenv("CLAK_FIXED_DELAY_MS", "35", 1);
    setenv("CLAK_FIXED_GAP_MS", "9", 1);

    platform::setMockActiveWindow(platform::WindowInfo{"helium", "tiktok.com", 1234});
    MockInputContext ic(instance_->inputContextManager(), "helium");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uint32_t last_post_delay = 0;
    uint32_t last_gap_ms = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t post_delay, uint32_t, uint32_t gap_ms) {
        uinput_calls++;
        last_post_delay = post_delay;
        last_gap_ms = gap_ms;
        return true;
    });

    ic.setSurrounding("m", 1, 1);
    ic.typeChar('o', state);
    ic.setSurrounding("mo", 2, 2);
    ic.typeChar('o', state);

    EXPECT_TRUE(state->isDeleting());
    EXPECT_EQ(uinput_calls, 1u);
    EXPECT_EQ(last_post_delay, 35u);
    EXPECT_EQ(last_gap_ms, 9u);

    ic.sendCleanBackspace(state);
    ic.sendCleanBackspace(state);
    EXPECT_FALSE(state->isDeleting());

    unsetenv("CLAK_FIXED_DELAY_MS");
    unsetenv("CLAK_FIXED_GAP_MS");
}

TEST_F(RegressionCorpusTest, test_regression_firefox_address_bar_url_shape_without_url_cap) {
    platform::setMockActiveWindow(platform::WindowInfo{"firefox", "GitHub - Mozilla Firefox", 1234});
    MockInputContext ic(instance_->inputContextManager(), "firefox");
    // explicitly omit CapabilityFlag::Url to cover forks or builds that skip it
    ime::ClakState state(engine_.get(), &ic);

    size_t uinput_bs_sent = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t count, uint32_t, uint32_t, uint32_t) {
        uinput_bs_sent = count;
        return true;
    });

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', &state);

    ic.setSurrounding("ddos.com", 1, 8);
    EXPECT_TRUE(ime::ClakState::looksLikeUrlAutofill(ic.surroundingText()));
    EXPECT_EQ(state.currentProfile()->name(), "address-bar");
    EXPECT_TRUE(state.isAutofillCertain(ic.surroundingText()));

    ic.typeChar('d', &state);
    EXPECT_EQ(uinput_bs_sent, 3u);

    // prose, plain word, or dotted identifier selections must not trigger URL shape detection
    ic.setSurrounding("hello world", 1, 11);
    EXPECT_FALSE(ime::ClakState::looksLikeUrlAutofill(ic.surroundingText()));
    ic.setSurrounding("word", 1, 4);
    EXPECT_FALSE(ime::ClakState::looksLikeUrlAutofill(ic.surroundingText()));
    ic.setSurrounding("foo.bar", 3, 7);
    EXPECT_FALSE(ime::ClakState::looksLikeUrlAutofill(ic.surroundingText()));
    EXPECT_NE(state.currentProfile()->name(), "address-bar");
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));
    ic.setSurrounding("foo.bar", 4, 7);
    EXPECT_FALSE(ime::ClakState::looksLikeUrlAutofill(ic.surroundingText()));
    EXPECT_NE(state.currentProfile()->name(), "address-bar");
    EXPECT_FALSE(state.isAutofillCertain(ic.surroundingText()));
}

TEST_F(RegressionCorpusTest, test_regression_browser_meta_site_does_not_set_address_bar_on_url_shape) {
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Instagram - Google Chrome", 1234});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    ime::ClakState state(engine_.get(), &ic);

    // surrounding text looks like a url autofill, but active site is meta site (instagram.com)
    ic.setSurrounding("ddos.com", 1, 8);
    EXPECT_NE(state.currentProfile()->name(), "address-bar");
    EXPECT_EQ(state.currentProfile()->name(), "Meta-SurroundingText");

    // typing char must not classify as address-bar or send autofill backspaces
    ic.typeChar('d', &state);
    EXPECT_NE(state.currentProfile()->name(), "address-bar");
}

TEST_F(RegressionCorpusTest, test_regression_verifier_preserves_saw_delete_ignored_across_streak) {
    platform::setMockActiveWindow(platform::WindowInfo{"google-chrome", "Notes - random-site.org", 1234});
    MockInputContext ic(instance_->inputContextManager(), "google-chrome");
    auto* state = ic.propertyFor(&engine_->factory());

    // mismatch 1 shows ignored delete ("dđ"), mismatches 2-3 show generic corruption
    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('d', state);
    ic.setSurrounding("dđ", 2, 2);
    ic.typeChar(' ', state);
    EXPECT_FALSE(state->isDraftJsEditor());

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('d', state);
    ic.setSurrounding("stale", 5, 5);
    ic.typeChar(' ', state);
    EXPECT_FALSE(state->isDraftJsEditor());

    ic.setSurrounding("", 0, 0);
    ic.typeChar('d', state);
    ic.setSurrounding("d", 1, 1);
    ic.typeChar('d', state);
    ic.setSurrounding("stale", 5, 5);
    ic.typeChar(' ', state);

    EXPECT_TRUE(state->isRichTextEditor());
    EXPECT_TRUE(state->isDraftJsEditor());
}

TEST_F(RegressionCorpusTest, test_regression_send_select_aborts_when_physical_shift_pressed) {
    auto& tool = uinput::UinputTool::instance();
    tool.setMockShiftStateHook([]() -> std::optional<bool> { return true; });
    EXPECT_EQ(tool.getShiftModifierState(), uinput::UinputTool::ShiftModifierState::Pressed);
    EXPECT_TRUE(tool.isPhysicalShiftPressed());
    EXPECT_FALSE(tool.send_select(3));

    tool.setMockShiftStateHook([]() -> std::optional<bool> { return false; });
    EXPECT_EQ(tool.getShiftModifierState(), uinput::UinputTool::ShiftModifierState::Released);
    EXPECT_FALSE(tool.isPhysicalShiftPressed());

    tool.setMockShiftStateHook([]() -> std::optional<bool> { return std::nullopt; });
    EXPECT_EQ(tool.getShiftModifierState(), uinput::UinputTool::ShiftModifierState::Unknown);
    EXPECT_FALSE(tool.isPhysicalShiftPressed());
    EXPECT_FALSE(tool.send_select(3));

    tool.clearMockShiftStateHook();
}

TEST_F(RegressionCorpusTest, test_regression_vscode_xterm_air_then_r_never_calls_delete_surrounding) {
    platform::setMockActiveWindow(platform::WindowInfo{"antigravity-ide", "antigravity", 1234});
    MockInputContext ic(instance_->inputContextManager(), "antigravity-ide");
    auto* state = ic.propertyFor(&engine_->factory());

    size_t uinput_calls = 0;
    uinput::UinputTool::instance().setMockHandler([&](size_t, uint32_t, uint32_t, uint32_t) {
        uinput_calls++;
        return true;
    });

    // scenario 1: xterm.js starts with invalid surrounding text (Surr: none)
    ic.invalidateSurrounding();
    ic.typeChar('a', state);
    ic.typeChar('i', state);
    ic.typeChar('r', state);

    EXPECT_EQ(uinput_calls, 1u);
    EXPECT_TRUE(ic.deletions.empty());
    while (state->isDeleting()) {
        ic.sendCleanBackspace(state);
    }
    ASSERT_FALSE(ic.commits.empty());
    EXPECT_EQ(ic.commits.back(), "ải");

    // electron mirrors commitString("ải") into .xterm-helper-textarea (4+ bytes)
    ic.setSurrounding(" đải", 4, 4);
    ic.typeChar('r', state);

    // must stay on uinput instead of calling deleteSurroundingText and producing "ảiair"
    EXPECT_EQ(uinput_calls, 2u);
    EXPECT_TRUE(ic.deletions.empty());
    EXPECT_TRUE(state->isRichTextEditor());
    while (state->isDeleting()) {
        ic.sendCleanBackspace(state);
    }
    EXPECT_EQ(ic.commits.back(), "air");

    // next word after space with frozen helper textarea (>4 bytes) still uses uinput
    ic.typeChar(' ', state);
    ic.typeChar('c', state);
    ic.typeChar('a', state);
    ic.typeChar('s', state);
    EXPECT_EQ(uinput_calls, 3u);
    EXPECT_TRUE(ic.deletions.empty());
    while (state->isDeleting()) {
        ic.sendCleanBackspace(state);
    }
    EXPECT_EQ(ic.commits.back(), "á");
}

TEST_F(RegressionCorpusTest, test_regression_kde_konsole_case_and_wayland_app_id_detection) {
    EXPECT_TRUE(apps::isKonsoleApp("konsole"));
    EXPECT_TRUE(apps::isKonsoleApp("Konsole"));
    EXPECT_TRUE(apps::isKonsoleApp("org.kde.konsole"));
    EXPECT_FALSE(apps::isKonsoleApp("kitty"));

    EXPECT_TRUE(apps::isTerminalApp("Konsole"));
    EXPECT_TRUE(apps::isTerminalApp("org.kde.konsole"));
    EXPECT_TRUE(apps::isTerminalApp("Yakuake"));
    EXPECT_TRUE(apps::isTerminalApp("org.kde.yakuake"));
    EXPECT_FALSE(apps::isVteTerminalApp("Konsole"));
    EXPECT_FALSE(apps::isVteTerminalApp("org.kde.konsole"));

    // empty program with Terminal capability on kde resolves active Konsole class instead of generic vte "terminal"
    platform::setMockActiveWindow(platform::WindowInfo{"org.kde.konsole", "bash - Konsole", 4242});
    MockInputContext ic(instance_->inputContextManager(), "");
    ic.setCapabilityFlags(fcitx::CapabilityFlag::Terminal);
    ime::ClakState state(engine_.get(), &ic);

    EXPECT_EQ(state.appKey(), "org.kde.konsole");
    EXPECT_EQ(state.currentProfile()->name(), "Terminal-Uinput");
    EXPECT_TRUE(state.currentProfile()->forcesUinput());
    EXPECT_FALSE(state.currentProfile()->erasesWithCommittedDel());
}

TEST_F(RegressionCorpusTest, test_regression_extract_word_zero_width_filtering) {
    // editors like voz xenforo or notion insert zero-width characters into empty fields
    std::string text_zwsp = "\u200bdong";
    EXPECT_EQ(utils::extractWordBeforeCursor(text_zwsp, 5), "dong");

    std::string text_empty_zwsp = "\u200b";
    EXPECT_EQ(utils::extractWordBeforeCursor(text_empty_zwsp, 1), "");

    std::string text_zwnbsp = "\ufefftieng";
    EXPECT_EQ(utils::extractWordBeforeCursor(text_zwnbsp, 6), "tieng");
}

} // namespace test
} // namespace clak




