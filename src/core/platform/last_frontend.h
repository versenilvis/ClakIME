#ifndef CLAK_PLATFORM_LAST_FRONTEND_H
#define CLAK_PLATFORM_LAST_FRONTEND_H

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace clak {
namespace platform {

// persist last active ime frontend ("fcitx5" or "ibus") only when changed
inline void recordLastFrontend(const std::string& frontend) {
    if (frontend != "fcitx5" && frontend != "ibus") {
        return;
    }

    const char* xdg_data = std::getenv("XDG_DATA_HOME");
    std::filesystem::path data_dir;
    if (xdg_data && xdg_data[0] != '\0') {
        data_dir = std::filesystem::path(xdg_data) / "clak";
    } else {
        const char* home = std::getenv("HOME");
        if (!home || home[0] == '\0') return;
        data_dir = std::filesystem::path(home) / ".local" / "share" / "clak";
    }

    std::error_code ec;
    std::filesystem::path file_path = data_dir / "last_frontend";
    {
        std::ifstream in(file_path);
        std::string current;
        if (in && std::getline(in, current) && current == frontend) {
            return;
        }
    }

    std::filesystem::create_directories(data_dir, ec);
    if (ec) return;

    std::ofstream out(file_path, std::ios::trunc);
    if (out) {
        out << frontend << '\n';
    }
}

} // namespace platform
} // namespace clak

#endif
