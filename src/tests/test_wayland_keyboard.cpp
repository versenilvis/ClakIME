#ifdef CLAK_HAVE_WAYLAND_VK
#include "wayland_keyboard.h"
#include <gtest/gtest.h>
#include <xkbcommon/xkbcommon.h>
#include <fcitx-utils/utf8.h>

TEST(WaylandKeyboard, KeymapSurvivesCompositorRoundTrip) {
    auto* ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    ASSERT_NE(ctx, nullptr);
    auto* source = xkb_keymap_new_from_string(ctx, clak::vk::keymap().c_str(), XKB_KEYMAP_FORMAT_TEXT_V1,
                                              XKB_KEYMAP_COMPILE_NO_FLAGS);
    ASSERT_NE(source, nullptr);
    char* serialized = xkb_keymap_get_as_string(source, XKB_KEYMAP_FORMAT_TEXT_V1);
    ASSERT_NE(serialized, nullptr);
    auto* map =
        xkb_keymap_new_from_string(ctx, serialized, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    free(serialized);
    ASSERT_NE(map, nullptr);
    auto* state = xkb_state_new(map);
    ASSERT_NE(state, nullptr);
    const std::string samples = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                "àáảãạăằắẳẵặâầấẩẫậèéẻẽẹêềếểễệìíỉĩịòóỏõọôồốổỗộơờớởỡợùúủũụưừứửữựỳýỷỹỵđ"
                                "ÀÁẢÃẠĂẰẮẲẴẶÂẦẤẨẪẬÈÉẺẼẸÊỀẾỂỄỆÌÍỈĨỊÒÓỎÕỌÔỒỐỔỖỘƠỜỚỞỠỢÙÚỦŨỤƯỪỨỬỮỰỲÝỶỸỴĐ";
    auto check = [&](const std::string& text) {
        const auto keys = clak::vk::plan(2, text);
        ASSERT_GE(keys.size(), 3u);
        std::string result;
        for (size_t i = 0; i < keys.size(); ++i) {
            xkb_state_update_mask(state, 0, 0, 0, 0, 0, keys[i].group);
            const auto code = keys[i].code + 8;
            if (i < 2) {
                EXPECT_EQ(xkb_state_key_get_one_sym(state, code), XKB_KEY_BackSpace);
            } else {
                char buf[8]{};
                ASSERT_GT(xkb_state_key_get_utf8(state, code, buf, sizeof(buf)), 0);
                result += buf;
            }
        }
        EXPECT_EQ(result, text);
    };
    for (auto it = samples.begin(); it != samples.end();) {
        auto begin = it;
        uint32_t cp;
        it = fcitx::utf8::getNextChar(it, samples.end(), &cp);
        check(std::string(begin, it));
    }
    for (auto word : {"đường", "đây", "Tiếng", "Việt", "ĐỪNG", "amazon"})
        check(word);
    xkb_state_unref(state);
    xkb_keymap_unref(map);
    xkb_keymap_unref(source);
    xkb_context_unref(ctx);
}

TEST(WaylandKeyboard, UnsupportedEditsCannotEmitEvenOneBackspace) {
    for (auto text : {"", "a🙂", "hi there", "a\n", "a\t", "e\u0301", "\xff"}) {
        EXPECT_TRUE(clak::vk::plan(1, text).empty());
    }
    EXPECT_TRUE(clak::vk::plan(0, "a").empty());
    EXPECT_TRUE(clak::vk::plan(17, "a").empty());
    EXPECT_TRUE(clak::vk::plan(2, std::string(31, 'a')).empty());
}
#endif
