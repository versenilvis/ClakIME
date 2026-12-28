#pragma once

#include "core.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fcitx {
class Instance;
class InputContext;
} // namespace fcitx

namespace clak::vk {
struct Stroke {
    uint32_t code; // evdev, not XKB
    uint32_t group;
};

const std::string& keymap();
std::vector<Stroke> plan(size_t erased, const std::string& text);

class Keyboard {
  public:
    explicit Keyboard(fcitx::Instance* instance);
    ~Keyboard();
    bool replace(fcitx::InputContext& ic, ClakSession* session, uint64_t now);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace clak::vk
