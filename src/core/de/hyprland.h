#ifndef CLAK_DE_HYPRLAND_H
#define CLAK_DE_HYPRLAND_H

#include "platform/window_info.h"
#include <optional>
#include <cstdint>

namespace clak {
namespace de {

bool parseHyprlandActiveWindowJson(const std::string& json, window::WindowInfo& info);
bool queryHyprlandActiveWindow(window::WindowInfo& info);
std::optional<uint64_t> queryHyprlandRepeatDelayUs();
std::optional<uint64_t> queryHyprlandRepeatIntervalUs();

} // namespace de
} // namespace clak

#endif
