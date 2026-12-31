#pragma once
#include <cstdint>
#include <string>
#include <fcitx/surroundingtext.h>

namespace clak::ime {
// A per-input-context wait. The Wayland server's sync callback does not
// imply that the target editor has applied a key event.
class EditWait {
  public:
    void start(const fcitx::SurroundingText& before, size_t erased, const std::string& added, uint64_t now);
    uint64_t remaining(const fcitx::SurroundingText& current, uint64_t now);
    bool active() const { return deadline_ != 0; }
    void cancel() { deadline_ = 0; suffix_.clear(); }

  private:
    uint64_t deadline_ = 0;
    uint64_t budget_ = 12000;
    size_t cursor_ = 0;
    std::string suffix_;
};

} // namespace clak::ime
