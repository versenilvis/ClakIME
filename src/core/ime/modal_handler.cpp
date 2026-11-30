#include "modal_handler.h"
#include "config/config.h"
#include "platform/window_info.h"
#include "apps/modal_editor.h"
#include "platform/log.h"

namespace clak {
namespace ime {

void ModalHandler::updateStatus(const std::string& fallback_program) {
    uint64_t now_us = platform::monotonicNowUs();
    if (now_us - last_editor_check_us_ < config::kCacheCheckIntervalUs) {
        return;
    }
    last_editor_check_us_ = now_us;

    platform::WindowInfo win = platform::getActiveWindow(fallback_program);
    bool was_editor = is_modal_editor_;
    is_modal_editor_ = platform::isEditorActive(win);
    if (!was_editor && is_modal_editor_) {
        editor_mode_ = EditorMode::NORMAL;
        utils::clakLog("modal editor activated: class='" + win.win_class + "' title='" + win.win_title + "' pid=" + std::to_string(win.pid) + " -> mode: NORMAL");
    } else if (was_editor && !is_modal_editor_) {
        utils::clakLog("modal editor deactivated: class='" + win.win_class + "'");
    }
}

void ModalHandler::reset() {
    last_editor_check_us_ = 0;
}

bool ModalHandler::handleKey(const platform::KeyEventInfo& key, const std::function<void()>& on_reset) {
    if (!is_modal_editor_) {
        return false;
    }

    bool has_ctrl_alt = key.hasCtrlAlt();
    bool has_ctrl = key.ctrl;
    uint32_t sym = key.sym;
    const std::string& key_str = key.utf8;

    if (editor_mode_ == EditorMode::INSERT) {
        if (sym == platform::kSymEscape ||
            (has_ctrl && (sym == '[' || sym == 'c' || sym == 'C'))) {
            editor_mode_ = EditorMode::NORMAL;
            if (on_reset) on_reset();
            utils::clakLog("editor mode -> NORMAL (via " + key_str + ")");
            return true;
        }
        return false;
    }

    if (editor_mode_ == EditorMode::COMMAND) {
        if (sym == platform::kSymReturn || sym == platform::kSymKpEnter ||
            sym == platform::kSymEscape ||
            (has_ctrl && (sym == '[' || sym == 'c' || sym == 'C'))) {
            editor_mode_ = EditorMode::NORMAL;
            if (on_reset) on_reset();
            utils::clakLog("editor mode -> NORMAL (via " + key_str + ")");
            return true;
        }
        if (on_reset) on_reset();
        utils::clakLog("editor COMMAND: forward raw '" + key_str + "'");
        return true;
    }

    // normal mode
    if (!has_ctrl_alt) {
        if (sym == ':' || sym == '/' || sym == '?') {
            editor_mode_ = EditorMode::COMMAND;
            if (on_reset) on_reset();
            utils::clakLog("editor mode -> COMMAND (via " + key_str + ")");
            return true;
        }
        if (sym == 'i' || sym == 'I' ||
            sym == 'a' || sym == 'A' ||
            sym == 'o' || sym == 'O' ||
            sym == 'c' || sym == 'C' ||
            sym == 's' || sym == 'S' ||
            sym == 'R' ||
            sym == 0xff63 || sym == 0xff9e) {
            editor_mode_ = EditorMode::INSERT;
            if (on_reset) on_reset();
            utils::clakLog("editor mode -> INSERT (via " + key_str + ")");
            return true;
        }
    }
    if (on_reset) on_reset();
    utils::clakLog("editor NORMAL: forward raw '" + key_str + "'");
    return true;
}

} // namespace ime
} // namespace clak
