#include "state.h"
#include "engine.h"
#include "config/config.h"
#include "platform/log.h"
#include "platform/text_utils.h"

#include <algorithm>
#include <string_view>
#include <fcitx/instance.h>

namespace clak::ime {
namespace {
bool matches(const fcitx::SurroundingText& text, size_t cursor, const std::string& suffix) {
    if (!text.isValid() || text.cursor() != cursor || text.anchor() != cursor) return false;
    const auto end = utils::utf8ByteOffset(text.text(), cursor);
    return end >= suffix.size() && text.text().compare(end - suffix.size(), suffix.size(), suffix) == 0;
}
} // namespace

void EditWait::start(const fcitx::SurroundingText& before, size_t erased,
                     const std::string& added, uint64_t now) {
    cancel();
    if (before.isValid() && before.cursor() == before.anchor() && before.cursor() >= erased) {
        cursor_ = before.cursor() - erased + utils::utf8CharCount(added);
        // An unchanged snapshot cannot acknowledge a replacement.
        if (!matches(before, cursor_, added)) suffix_ = added;
    }
    deadline_ = now + (suffix_.empty() ? 8000 : budget_);
}

namespace {
size_t fingerprint(std::string_view value) {
    return std::hash<std::string_view>{}(value);
}
std::string_view prefix(const fcitx::SurroundingText& text) {
    return std::string_view(text.text()).substr(0, utils::utf8ByteOffset(text.text(), text.cursor()));
}
} // namespace

void EditStats::record(EditRoute route, bool confirmed, uint64_t elapsed, bool mismatch, bool fallback) {
    static constexpr const char* names[] = {"wayland-vk", "surrounding", "uinput", "forward", "custom", "committed-del"};
    static_assert(std::size(names) == static_cast<size_t>(EditRoute::CommittedDel) + 1);
    const auto index = static_cast<size_t>(route);
    auto& t = routes[index];
    ++t.edits;
    t.confirmed += confirmed;
    t.mismatches += mismatch;
    t.fallbacks += fallback;
    if (confirmed) t.confirmedUs += elapsed;
    if (!utils::isLogEnabled()) return;
    utils::clakLog(std::string("[EDIT_STATS] backend=") + names[index] +
                   " edits=" + std::to_string(t.edits) + " confirmed=" + std::to_string(t.confirmed) +
                   " confirmed_pct=" + std::to_string(100 * t.confirmed / t.edits) +
                   " mismatch=" + std::to_string(t.mismatches) +
                   " unknown=" + std::to_string(t.edits - t.confirmed - t.mismatches) +
                   " mean_confirm_us=" + std::to_string(t.confirmed ? t.confirmedUs / t.confirmed : 0) +
                   " fallback_edits=" + std::to_string(t.fallbacks) +
                   " wvk_switches=" + std::to_string(keyboardSwitches));
}

void EditProbe::begin(EditStats& stats, EditRoute route, const fcitx::SurroundingText& before,
                      size_t erased, const std::string& added, uint64_t now, bool fallback) {
    end();
    if (!before.isValid() || before.cursor() != before.anchor() || before.cursor() < erased ||
        !erased || added.empty()) {
        stats.record(route, false, 0, false, fallback);
        return;
    }
    cursor_ = before.cursor() - erased + utils::utf8CharCount(added);
    if (matches(before, cursor_, added)) {
        stats.record(route, false, 0, false, fallback);
        return;
    }
    const auto end = utils::utf8ByteOffset(before.text(), before.cursor() - erased);
    expected_ = fingerprint(before.text().substr(0, end) + added);
    stats_ = &stats;
    route_ = route;
    start_ = now;
    fallback_ = fallback;
}

void EditProbe::report(const fcitx::SurroundingText& current, uint64_t now) {
    if (!stats_) return;
    if (now - start_ > 250000) return end();
    if (current.isValid() && current.cursor() == cursor_ && current.anchor() == cursor_ &&
        fingerprint(prefix(current)) == expected_) {
        stats_->record(route_, true, now - start_, false, fallback_);
        stats_ = nullptr;
    }
}

void EditProbe::end() {
    if (stats_) stats_->record(route_, false, 0, false, fallback_);
    stats_ = nullptr;
}

void EditWait::cancel() {
    if (keyboard_ && stats_) stats_->record(EditRoute::Keyboard, false, 0);
    deadline_ = 0;
    suffix_.clear();
    keyboard_ = false;
}

// A dropped key can leave the rest of the new suffix intact. Require the
// entire untouched prefix and exactly one omitted Unicode scalar.
EditWait::Fault EditWait::partialInsertion(const fcitx::SurroundingText& current) const {
    if (current.cursor() + 1 != cursor_) return Fault::None;
    const auto base = before_cursor_ - erased_;
    if (current.cursor() <= base) return Fault::None;
    const auto actual = prefix(current);
    const auto split = utils::utf8ByteOffset(current.text(), base);
    if (split > actual.size() || fingerprint(actual.substr(0, split)) != deleted_hash_ ||
        fingerprint(actual) == before_hash_) return Fault::None;
    const auto tail = actual.substr(split);
    const std::string_view expected(suffix_);
    if (tail.size() >= expected.size()) return Fault::None;
    // Both strings are valid UTF-8. Compare whole codepoints up to the
    // first difference, then skip the missing scalar in the expected text.
    size_t i = 0;
    while (i < tail.size() && tail[i] == expected[i]) ++i;
    while (i && (expected[i] & 0xc0) == 0x80) --i;
    size_t next = i + 1;
    while (next < expected.size() && (expected[next] & 0xc0) == 0x80) ++next;
    if (expected.substr(next) != tail.substr(i)) return Fault::None;
    return i == 0 ? Fault::FirstLetter : Fault::LaterLetter;
}

void EditWait::startKeyboard(const fcitx::SurroundingText& before, size_t erased,
                             const std::string& added, uint64_t now, bool trusted) {
    start(before, erased, added, now);
    keyboard_ = true;
    started_at_ = now;
    trusted_ = trusted && !suffix_.empty();
    reports_ = 0;
    changed_ = false;
    before_cursor_ = before.cursor();
    erased_ = erased;
    if (before.isValid()) {
        const auto old = prefix(before);
        before_hash_ = fingerprint(old);
        if (trusted_) {
            const auto base = old.substr(0, utils::utf8ByteOffset(before.text(), before_cursor_ - erased));
            deleted_hash_ = fingerprint(base);
            expected_hash_ = fingerprint(std::string(base) + added);
            duplicate_hash_ = fingerprint(std::string(old) + added);
        }
    }
    sent(now);
}

void EditWait::setAdaptive(bool enabled) {
    if (adaptive_ == enabled || active()) return;
    auto* stats = stats_;
    *this = {};
    stats_ = stats;
    adaptive_ = enabled;
}

void EditWait::sent(uint64_t now) {
    sent_at_ = now;
    deadline_ = now + (suffix_.empty() || quiet_ >= 2 ? 8000 : budget_);
}

void EditWait::report(const fcitx::SurroundingText& text) {
    if (!watching() || !text.isValid()) return;
    ++reports_;
    changed_ |= text.cursor() != before_cursor_ || fingerprint(prefix(text)) != before_hash_;
}

void EditWait::syncLate() {
    if (!adaptive_) return;
    // A busy compositor can miss a deadline even when delivery succeeds.
    budget_ = 20000;
    utils::clakLog("[EDIT] sync late");
}

void EditWait::usedFallback() {
    // A whole cooling-off period counts as one switch, not one per key.
    if (fallback_ == 3 && stats_) ++stats_->keyboardSwitches;
    if (fallback_) --fallback_;
}

void EditWait::syncFailed() {
    // Never send the same edit twice, even when the compositor is silent.
    errors_ = 0;
    fallback_ = 3;
    utils::clakLog("[EDIT] sync failed; fallback=3");
}

uint32_t EditWait::gapAfter(size_t sent, size_t total) const {
    if (!sent || sent >= total) return 0;
    if (sent == erased_) return spacing_.replaceUs;
    // Keep even long replacements bounded to 2 ms per phase. Avoid
    // sub-timer-resolution gaps by splitting long runs into chunks.
    const bool erase = sent < erased_;
    const auto gap = erase ? spacing_.eraseUs : spacing_.insertUs;
    if (!gap) return 0;
    const auto length = erase ? erased_ : total - erased_;
    const auto position = erase ? sent : sent - erased_;
    const size_t stride = 1 + (length - 1) / (2000 / gap + 1);
    return position % stride == 0 ? gap : 0;
}

void EditWait::observe(const char* result, uint64_t now, bool confirmed, Fault fault) {
    const bool mismatch = fault != Fault::None;
    if (stats_) stats_->record(EditRoute::Keyboard, confirmed, now - started_at_, mismatch);
    keyboard_ = false;
    const auto elapsed = now - sent_at_;
    if (!adaptive_) return;
    quiet_ = confirmed || mismatch || changed_ ? 0 : std::min(2u, quiet_ + 1);
    if (confirmed) {
        fallback_ = 0;
        errors_ = 0;
        // Increase the feedback deadline immediately on slow responses,
        // but shrink it gradually. Client latency alone never spaces keys.
        const auto target = std::clamp<uint64_t>(elapsed + 2000, 6000, 20000);
        budget_ = target >= budget_ ? target : (3 * budget_ + target) / 4;
        auto relax = [](uint32_t& gap) { gap -= std::min(gap, 250u); };
        if (erased_ > 1) relax(spacing_.eraseUs);
        relax(spacing_.replaceUs);
        if (utils::utf8CharCount(suffix_) > 1) relax(spacing_.insertUs);
    } else if (mismatch) {
        auto widen = [](uint32_t& gap) { gap = std::min(2000u, gap + 750u); };
        if (fault == Fault::LaterLetter) {
            widen(spacing_.insertUs);
        } else {
            if (fault == Fault::Duplicate && erased_ > 1) widen(spacing_.eraseUs);
            widen(spacing_.replaceUs);
        }
        budget_ = 20000;
        if (++errors_ >= 3) {
            fallback_ = 3;
            errors_ = 0;
        }
    } else {
        errors_ = 0;
        if (changed_) budget_ = std::min<uint64_t>(20000, budget_ + 2000);
    }
    if (utils::isLogEnabled()) {
        utils::clakLog(std::string("[EDIT] result=") + result +
                       " elapsed_us=" + std::to_string(elapsed) +
                       " erase_us=" + std::to_string(spacing_.eraseUs) +
                       " replace_us=" + std::to_string(spacing_.replaceUs) +
                       " insert_us=" + std::to_string(spacing_.insertUs) +
                       " budget_us=" + std::to_string(budget_) + " fallback=" + std::to_string(fallback_));
    }
}

uint64_t EditWait::remaining(const fcitx::SurroundingText& current, uint64_t now, bool idle) {
    if (!active()) return 0;
    if (keyboard_) {
        const bool match = !suffix_.empty() && matches(current, cursor_, suffix_) &&
                           (!trusted_ || fingerprint(prefix(current)) == expected_hash_);
        // A web editor may normalize the just-inserted text again. When no
        // key is waiting, sample a second time before rewarding a quick match.
        if (idle && trusted_ && match && now < sent_at_ + 4000)
            return sent_at_ + 4000 - now;
        if (!match && now < deadline_) return deadline_ - now;
        // A transient deletion is normal. Classify it only at the deadline
        // and only if the original text was the exact suffix the IME erased.
        const bool readable = trusted_ && changed_ && current.isValid() && current.cursor() == current.anchor();
        const bool duplicate = readable && current.cursor() == cursor_ + erased_ &&
                               fingerprint(prefix(current)) == duplicate_hash_;
        const bool missing = readable && current.cursor() == before_cursor_ - erased_ &&
                             fingerprint(prefix(current)) == deleted_hash_;
        const auto fault = !readable || match ? Fault::None : duplicate ? Fault::Duplicate :
                           missing ? Fault::Missing : partialInsertion(current);
        // A browser may report only the deletion for a whole frame. Give
        // the insertion a bounded grace period before treating it as lost.
        if (fault != Fault::None && now < sent_at_ + 36000)
            return sent_at_ + 36000 - now;
        const char* result = match ? (trusted_ ? "confirmed" : "suffix") : duplicate ? "duplicate" : missing ? "missing" :
                             fault != Fault::None ? "partial" : !reports_ ? "silent" : !changed_ ? "frozen" : "unverified";
        observe(result, now, match && trusted_, fault);
        cancel();
        return 0;
    }
    if (now > deadline_ + 1000) {
        cancel();
        return 0;
    }
    const bool confirmed = !suffix_.empty() && matches(current, cursor_, suffix_);
    if (!confirmed && now < deadline_) return deadline_ - now;
    // Learn only from actual collisions, not the user's normal inter-key interval.
    if (adaptive_ && !suffix_.empty()) {
        budget_ = confirmed ? std::max<uint64_t>(6000, budget_ - 500)
                            : std::min<uint64_t>(20000, budget_ + 2000);
    }
    cancel();
    return 0;
}

void ClakState::cancelDeferredKeys() {
    edit_timer_.reset();
    deferred_keys_.clear();
    edit_probe_.end();
    edit_wait_.cancel();
    edit_wait_ = {};
#ifdef CLAK_HAVE_WAYLAND_VK
    delivery_ = {};
#endif
}

bool ClakState::deferKey(fcitx::KeyEvent& event) {
    if (!ic_->hasFocus() || ic_->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive)) {
        cancelDeferredKeys();
        return false;
    }
    // Queue normalized letters, but replay the raw modifier state before Shift is released.
    const auto key = event.key();
    if (event.isRelease()) {
        if (key.sym() == FcitxKey_Shift_L || key.sym() == FcitxKey_Shift_R) {
            drainDeferredKeys(true);
            return false;
        }
        for (auto& pending : deferred_keys_) {
            if (!pending.released && pending.raw.sym() == event.rawKey().sym()) {
                pending.released = true;
                event.filterAndAccept();
                return true;
            }
        }
        return false;
    }
    // Never let a shortcut or cursor move overtake previously accepted text.
    const auto sym = key.sym();
    const bool plain = key.states() == fcitx::KeyState::NoState &&
        ((sym >= 0x20 && sym <= 0x7e) || sym == FcitxKey_BackSpace || sym == FcitxKey_Return);
    if (!plain || deferred_keys_.size() >= config::kMaxBufferedKeys) {
        drainDeferredKeys(true);
        return false;
    }
    if (deferred_keys_.empty() &&
#ifdef CLAK_HAVE_WAYLAND_VK
        !delivery_.pending() &&
#endif
        !edit_wait_.remaining(ic_->surroundingText(), fcitx::now(CLOCK_MONOTONIC)))
        return false;
    repeat_handler_.cancel();
    deferred_keys_.push_back({event.rawKey(), event.time()});
    if (utils::isLogEnabled()) {
        utils::clakLog("[EDIT] queued depth=" + std::to_string(deferred_keys_.size()));
    }
    event.filterAndAccept();
    if (!edit_timer_) drainDeferredKeys(false);
    return true;
}

void ClakState::armEditTimer(uint64_t delay) {
    edit_timer_ = engine_->instance()->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + delay, 250,
        [this](fcitx::EventSourceTime*, uint64_t) {
            drainDeferredKeys(false);
            return true;
        });
}

void ClakState::drainDeferredKeys(bool flush) {
    edit_timer_.reset();
    while (!deferred_keys_.empty() || edit_wait_.watching()) {
        if (!ic_->hasFocus() || !engine_->isAppEnabled(appKey()) ||
            ic_->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive)) {
            cancelDeferredKeys();
            return;
        }
        const auto now = fcitx::now(CLOCK_MONOTONIC);
        const bool waiting = edit_wait_.active();
#ifdef CLAK_HAVE_WAYLAND_VK
        if (delivery_.pending()) {
            const auto delay = engine_->keyboard().advance(*ic_, edit_wait_, delivery_, now, flush);
            if (delay) {
                armEditTimer(delay);
                return;
            }
        }
#endif
        const auto delay = flush ? 0 : edit_wait_.remaining(ic_->surroundingText(), now, deferred_keys_.empty());
        if (delay) {
            armEditTimer(std::min<uint64_t>(delay, 2000));
            return;
        }
        if (deferred_keys_.empty()) break;
        if (waiting && utils::isLogEnabled()) {
            utils::clakLog("[EDIT] resume depth=" + std::to_string(deferred_keys_.size()) +
                           " flush=" + std::to_string(flush));
        }
        const auto pending = deferred_keys_.front();
        deferred_keys_.pop_front();
        fcitx::KeyEvent replay(ic_, pending.raw, false, pending.time);
        dispatchKey(replay);
        // The Fcitx Wayland v2 frontend forwards a full press/release pair.
        if (!replay.filtered() && !replay.accepted()) {
            const bool paired = ic_->frontend() && std::string_view(ic_->frontend()) == "wayland_v2";
            ic_->forwardKey(pending.raw, false, pending.time);
            if (pending.released && !paired && ic_->hasFocus())
                ic_->forwardKey(pending.raw, true, pending.time);
        }
        if (pending.released) repeat_handler_.cancel();
        // dispatchKey may have started another edit. Check its deadline before
        // popping the next key instead of replaying the entire burst at once.
    }
    if (flush) {
        edit_timer_.reset();
        edit_wait_.cancel();
    }
}
} // namespace clak::ime
