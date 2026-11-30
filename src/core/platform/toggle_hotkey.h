#ifndef CLAK_PLATFORM_TOGGLE_HOTKEY_H
#define CLAK_PLATFORM_TOGGLE_HOTKEY_H

#include "platform/types.h"
#include <cctype>
#include <string>

namespace clak {
namespace platform {

inline std::string normalizeToggleShortcut(const char* raw) {
    if (!raw) return "ctrl_shift";
    std::string out;
    for (const char* p = raw; *p; ++p) {
        char c = *p;
        if (c == '+' || c == ' ' || c == '-') {
            if (!out.empty() && out.back() != '_') {
                out.push_back('_');
            }
        } else {
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
    }
    return out.empty() ? "ctrl_shift" : out;
}

class ToggleHotkeyTracker {
public:
    void reset() {
        ctrl_pressed_first_ = false;
        ctrl_shift_armed_ = false;
        alt_pressed_first_ = false;
        alt_shift_armed_ = false;
    }

    bool isModifierComboArmed() const {
        return ctrl_shift_armed_ || alt_shift_armed_;
    }

    // returns true when the configured toggle shortcut triggers on this key event
    bool handleKey(const KeyEventInfo& key, bool is_release, const std::string& shortcut) {
        bool is_shift_sym = (key.sym == kSymShiftL || key.sym == kSymShiftR);
        bool is_ctrl_sym = (key.sym == kSymControlL || key.sym == kSymControlR);
        bool is_alt_sym = (key.sym == kSymAltL || key.sym == kSymAltR);

        if (is_release) {
            if (shortcut == "ctrl_shift") {
                if (ctrl_shift_armed_ && (is_shift_sym || is_ctrl_sym)) {
                    ctrl_shift_armed_ = false;
                    ctrl_pressed_first_ = false;
                    return true;
                }
                if (is_ctrl_sym) {
                    ctrl_pressed_first_ = false;
                }
            } else if (shortcut == "alt_shift") {
                if (alt_shift_armed_ && (is_shift_sym || is_alt_sym)) {
                    alt_shift_armed_ = false;
                    alt_pressed_first_ = false;
                    return true;
                }
                if (is_alt_sym) {
                    alt_pressed_first_ = false;
                }
            }
            return false;
        }

        bool is_space = (key.sym == kSymSpace || key.sym == kSymKpSpace);
        bool is_z = (key.sym == kSymLowerZ || key.sym == kSymUpperZ);

        bool match_toggle = false;
        if (shortcut == "alt_z" && key.alt && !key.ctrl && is_z) {
            match_toggle = true;
        } else if (shortcut == "super_space" && key.super && is_space) {
            match_toggle = true;
        } else if (shortcut == "ctrl_space" && key.ctrl && !key.shift && !key.alt && is_space) {
            match_toggle = true;
        } else if (shortcut == "shift_space" && key.shift && !key.ctrl && !key.alt && is_space) {
            match_toggle = true;
        } else if (shortcut == "alt_space" && key.alt && !key.ctrl && is_space) {
            match_toggle = true;
        }

        if (match_toggle) {
            reset();
            return true;
        }

        if (shortcut == "ctrl_shift") {
            if (ctrl_shift_armed_) {
                if (!is_ctrl_sym && !is_shift_sym) {
                    ctrl_shift_armed_ = false;
                }
            } else if (is_ctrl_sym && !key.shift && !key.alt && !key.super) {
                ctrl_pressed_first_ = true;
            } else if (is_shift_sym && ctrl_pressed_first_ && key.ctrl) {
                ctrl_shift_armed_ = true;
                ctrl_pressed_first_ = false;
            } else {
                ctrl_pressed_first_ = false;
            }
        } else if (shortcut == "alt_shift") {
            if (alt_shift_armed_) {
                if (!is_alt_sym && !is_shift_sym) {
                    alt_shift_armed_ = false;
                }
            } else if (is_alt_sym && !key.shift && !key.ctrl && !key.super) {
                alt_pressed_first_ = true;
            } else if (is_shift_sym && alt_pressed_first_ && key.alt) {
                alt_shift_armed_ = true;
                alt_pressed_first_ = false;
            } else {
                alt_pressed_first_ = false;
            }
        }

        return false;
    }

private:
    bool ctrl_pressed_first_{false};
    bool ctrl_shift_armed_{false};
    bool alt_pressed_first_{false};
    bool alt_shift_armed_{false};
};

} // namespace platform
} // namespace clak

#endif
