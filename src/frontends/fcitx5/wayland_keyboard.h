#pragma once

#include "core.h"
#include "edit_wait.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fcitx {
class Instance;
class InputContext;
class SurroundingText;
} // namespace fcitx

namespace clak::vk {
struct Stroke {
    uint32_t code; // evdev, not XKB
    uint32_t group;
    uint32_t mods = 0;
};

const std::string& keymap();
std::vector<Stroke> plan(size_t erased, const std::string& text);

// Connection callbacks never reference the input context or a timer.
struct Delivery {
    std::vector<Stroke> keys;
    size_t next = 0;
    uint64_t resume = 0, timeout = 0;
    std::shared_ptr<bool> synced;
    bool pending() const { return bool(synced); }
};

class Keyboard {
  public:
    explicit Keyboard(fcitx::Instance* instance);
    ~Keyboard();
    bool available(fcitx::InputContext& ic) const;
    bool replace(fcitx::InputContext& ic, ClakSession* session, uint64_t now, ime::EditWait& wait, Delivery& delivery);
    uint64_t advance(fcitx::InputContext& ic, ime::EditWait& wait, Delivery& delivery, uint64_t now, bool flush);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace clak::vk
