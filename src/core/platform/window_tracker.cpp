#include "platform/window_info.h"
#include "platform/x11_tracker.h"
#include "de/hyprland.h"
#include "de/sway_niri.h"
#include "de/gnome.h"
#include "de/kde.h"
#include "apps/terminal.h"
#include "apps/browser.h"
#include <chrono>

namespace clak {
namespace window {

static std::optional<WindowInfo> s_mock_window_info;

void setMockActiveWindow(std::optional<WindowInfo> info) {
    s_mock_window_info = std::move(info);
}

void clearMockActiveWindow() {
    s_mock_window_info = std::nullopt;
}

static WindowInfo s_cached_info;
static int64_t s_last_ms = 0;

void clearWindowCache() {
    s_last_ms = 0;
    s_cached_info = WindowInfo{};
}

WindowInfo getActiveWindow(const std::string& fallback_app) {
    if (s_mock_window_info.has_value()) {
        WindowInfo info = *s_mock_window_info;
        if (info.win_class.empty() && !fallback_app.empty()) {
            info.win_class = fallback_app;
        }
        return info;
    }

    auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    // cache window info for 500ms to avoid querying compositor on every keystroke
    if (now_ms - s_last_ms < 500 && !s_cached_info.win_class.empty()) {
        if (fallback_app.empty() || s_cached_info.win_class == fallback_app) {
            return s_cached_info;
        }
    }
    s_last_ms = now_ms;

    WindowInfo info;

    // 1. try wayland compositor native ipc (hyprland, sway, niri)
    bool compositor_ok = de::queryHyprlandActiveWindow(info);
    if (!compositor_ok || (info.win_class.empty() && info.pid == 0)) {
        compositor_ok = de::querySwayActiveWindow(info);
    }
    if (!compositor_ok || (info.win_class.empty() && info.pid == 0)) {
        compositor_ok = de::queryNiriActiveWindow(info);
    }

    bool is_temp_ctx = fallback_app.rfind("ctx_", 0) == 0;

    // 2. if compositor ipc did not resolve, query at-spi or x11 hierarchy
    if (!compositor_ok || info.win_class.empty() || is_temp_ctx) {
        if (de::queryAtspiActiveWindow(info) && !info.win_class.empty() && info.win_class.rfind("ctx_", 0) != 0) {
            // found active window via at-spi
        } else if (queryX11ActiveWindow(info) && !info.win_class.empty()) {
            // resolved window class via x11 tree traversal
        } else if (!fallback_app.empty() && !de::isDesktopShell(fallback_app) && !is_temp_ctx) {
            info.win_class = fallback_app;
            info.win_title = fallback_app;
        } else {
            std::string term = apps::detectRunningTerminalApp();
            if (!term.empty()) {
                info.win_class = term;
                info.win_title = term;
            } else {
                std::string browser = apps::detectRunningBrowserApp();
                if (!browser.empty()) {
                    info.win_class = browser;
                    info.win_title = browser;
                }
            }
        }
    }

    if (de::isDesktopShell(info.win_class)) {
        info.win_class.clear();
        info.win_title.clear();
    }

    if (!info.win_class.empty()) {
        s_cached_info = info;
    }
    return s_cached_info.win_class.empty() ? info : s_cached_info;
}

} // namespace window
} // namespace clak
