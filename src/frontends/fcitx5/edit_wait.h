#pragma once
#include <cstdint>
#include <string>
#include <fcitx/surroundingtext.h>

namespace clak::ime {
enum class EditMode { Burst, Fast, Paced };

// Feedback belongs to one focused input context. A compositor barrier only
// orders delivery. It cannot confirm the resulting text in another client.
class EditWait {
  public:
    void start(const fcitx::SurroundingText& before, size_t erased, const std::string& added, uint64_t now);
    void startKeyboard(const fcitx::SurroundingText& before, size_t erased, const std::string& added,
                       uint64_t now, bool trusted);
    void setAdaptive(bool enabled);
    void sent(uint64_t now);
    void report(const fcitx::SurroundingText& text);
    uint64_t remaining(const fcitx::SurroundingText& current, uint64_t now, bool idle = false);
    bool active() const { return deadline_ != 0; }
    bool watching() const { return active() && keyboard_; }
    void cancel() { deadline_ = 0; suffix_.clear(); keyboard_ = false; }
    EditMode mode() const { return mode_; }
    bool fallback() const { return fallback_ != 0; }
    void usedFallback() { if (fallback_) --fallback_; }
    void syncFailed();
    void syncLate();

  private:
    void observe(const char* result, uint64_t now, bool confirmed, bool mismatch);
    uint64_t deadline_ = 0;
    uint64_t budget_ = 12000;
    size_t cursor_ = 0;
    std::string suffix_;
    EditMode mode_ = EditMode::Burst;
    bool adaptive_ = true;
    bool keyboard_ = false, trusted_ = false, changed_ = false;
    unsigned clean_ = 0, quiet_ = 0, errors_ = 0, fallback_ = 0, reports_ = 0;
    uint64_t sent_at_ = 0;
    size_t before_cursor_ = 0, erased_ = 0;
    size_t expected_hash_ = 0, before_hash_ = 0, deleted_hash_ = 0, duplicate_hash_ = 0;
};
} // namespace clak::ime
