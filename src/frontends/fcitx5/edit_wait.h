#pragma once
#include "edit_route.h"
#include <array>
#include <cstdint>
#include <string>
#include <fcitx/surroundingtext.h>

namespace clak::ime {
// Extra spacing learned independently at each boundary of a replacement.
struct EditSpacing {
    uint32_t eraseUs = 0, replaceUs = 0, insertUs = 0;
    bool operator==(const EditSpacing& other) const {
        return eraseUs == other.eraseUs && replaceUs == other.replaceUs && insertUs == other.insertUs;
    }
    bool operator!=(const EditSpacing& other) const { return !(*this == other); }
};

// Totals belong to one Fcitx process. Only counters leave the input context.
struct EditStats {
    struct Totals {
        uint64_t edits = 0, confirmed = 0, mismatches = 0, confirmedUs = 0, fallbacks = 0;
    };
    std::array<Totals, static_cast<size_t>(EditRoute::CommittedDel) + 1> routes{};
    uint64_t keyboardSwitches = 0;
    const Totals& get(EditRoute route) const { return routes[static_cast<size_t>(route)]; }
    void record(EditRoute route, bool confirmed, uint64_t elapsed, bool mismatch = false, bool fallback = false);
};

// Passive measurement for existing backends. Never block a key for telemetry.
class EditProbe {
  public:
    void begin(EditStats& stats, EditRoute route, const fcitx::SurroundingText& before,
               size_t erased, const std::string& added, uint64_t now, bool fallback = false);
    void report(const fcitx::SurroundingText& current, uint64_t now);
    void end();
  private:
    EditStats* stats_ = nullptr;
    EditRoute route_{};
    bool fallback_ = false;
    size_t expected_ = 0, cursor_ = 0;
    uint64_t start_ = 0;
};

// Feedback belongs to one focused input context. A compositor barrier only
// orders delivery. It cannot confirm the resulting text in another client.
class EditWait {
  public:
    void track(EditStats* stats) { stats_ = stats; }
    void start(const fcitx::SurroundingText& before, size_t erased, const std::string& added, uint64_t now);
    void startKeyboard(const fcitx::SurroundingText& before, size_t erased, const std::string& added,
                       uint64_t now, bool trusted);
    void setAdaptive(bool enabled);
    void sent(uint64_t now);
    void report(const fcitx::SurroundingText& text);
    uint64_t remaining(const fcitx::SurroundingText& current, uint64_t now, bool idle = false);
    bool active() const { return deadline_ != 0; }
    bool watching() const { return active() && keyboard_; }
    void cancel();
    const EditSpacing& spacing() const { return spacing_; }
    uint32_t gapAfter(size_t sent, size_t total) const;
    bool fallback() const { return fallback_ != 0; }
    EditRoute select(EditRoute preferred, bool completion, bool uinputReady) const {
        if (preferred == EditRoute::Keyboard && !completion && fallback() && uinputReady)
            return EditRoute::Uinput;
        return preferred;
    }
    void usedFallback();
    void syncFailed();
    void syncLate();

  private:
    enum class Fault { None, Duplicate, Missing, FirstLetter, LaterLetter };
    void observe(const char* result, uint64_t now, bool confirmed, Fault fault);
    Fault partialInsertion(const fcitx::SurroundingText& current) const;
    EditStats* stats_ = nullptr;
    uint64_t started_at_ = 0;
    uint64_t deadline_ = 0;
    uint64_t budget_ = 12000;
    size_t cursor_ = 0;
    std::string suffix_;
    EditSpacing spacing_;
    bool adaptive_ = true;
    bool keyboard_ = false, trusted_ = false, changed_ = false;
    unsigned quiet_ = 0, errors_ = 0, fallback_ = 0, reports_ = 0;
    uint64_t sent_at_ = 0;
    size_t before_cursor_ = 0, erased_ = 0;
    size_t expected_hash_ = 0, before_hash_ = 0, deleted_hash_ = 0, duplicate_hash_ = 0;
};
} // namespace clak::ime
