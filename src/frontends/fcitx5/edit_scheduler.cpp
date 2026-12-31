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
const char* modeName(EditMode mode) {
    if (mode == EditMode::Fast) return "fast";
    if (mode == EditMode::Paced) return "paced";
    return "burst";
}
size_t fingerprint(std::string_view value) {
    return std::hash<std::string_view>{}(value);
}
std::string_view prefix(const fcitx::SurroundingText& text) {
    return std::string_view(text.text()).substr(0, utils::utf8ByteOffset(text.text(), text.cursor()));
}
} // namespace

void EditWait::startKeyboard(const fcitx::SurroundingText& before, size_t erased,
                             const std::string& added, uint64_t now, bool trusted) {
    start(before, erased, added, now);
    keyboard_ = true;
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
    *this = {};
    adaptive_ = enabled;
}

void EditWait::sent(uint64_t now) {
    sent_at_ = now;
    const auto limit = mode_ == EditMode::Fast ? 6000 : budget_;
    deadline_ = now + (suffix_.empty() || quiet_ >= 2 ? 8000 : limit);
}

void EditWait::report(const fcitx::SurroundingText& text) {
    if (!watching() || !text.isValid()) return;
    ++reports_;
    changed_ |= text.cursor() != before_cursor_ || fingerprint(prefix(text)) != before_hash_;
}

void EditWait::syncLate() {
    if (!adaptive_) return;
    // A busy compositor can miss a deadline even when delivery succeeds.
    if (mode_ == EditMode::Fast) mode_ = EditMode::Burst;
    clean_ = 0;
    budget_ = 20000;
    utils::clakLog("[EDIT] sync late");
}

void EditWait::syncFailed() {
    // Never send the same edit twice, even when the compositor is silent.
    if (adaptive_) mode_ = EditMode::Paced;
    clean_ = 0;
    fallback_ = 3;
    utils::clakLog("[EDIT] sync failed; fallback=3");
}

void EditWait::observe(const char* result, uint64_t now, bool confirmed, bool mismatch) {
    const auto previous = mode_;
    const auto elapsed = now - sent_at_;
    if (!adaptive_) return;
    quiet_ = confirmed || mismatch || changed_ ? 0 : std::min(2u, quiet_ + 1);
    if (confirmed) {
        fallback_ = 0;
        errors_ = 0;
        if (elapsed <= 6000 || mode_ == EditMode::Paced) {
            if (elapsed <= 6000) budget_ = std::max<uint64_t>(6000, budget_ - 500);
            if (++clean_ >= 5) {
                mode_ = mode_ == EditMode::Paced ? EditMode::Burst : EditMode::Fast;
                clean_ = 0;
            }
        } else {
            clean_ = 0;
            if (mode_ == EditMode::Fast) mode_ = EditMode::Burst;
            budget_ = std::min<uint64_t>(20000, std::max(budget_, elapsed + 2000));
        }
    } else {
        clean_ = 0;
        if (mode_ == EditMode::Fast) mode_ = EditMode::Burst;
        if (mismatch) {
            mode_ = EditMode::Paced;
            budget_ = 20000;
            if (++errors_ >= 3) {
                fallback_ = 3;
                errors_ = 0;
            }
        } else {
            errors_ = 0;
            if (changed_) budget_ = std::min<uint64_t>(20000, budget_ + 2000);
        }
    }
    if (utils::isLogEnabled()) {
        utils::clakLog(std::string("[EDIT] mode=") + modeName(previous) + " result=" + result +
                       " next=" + modeName(mode_) + " elapsed_us=" + std::to_string(elapsed) +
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
        const bool readable = trusted_ && current.isValid() && current.cursor() == current.anchor();
        const bool duplicate = readable && current.cursor() == cursor_ + erased_ &&
                               fingerprint(prefix(current)) == duplicate_hash_;
        const bool missing = readable && current.cursor() == before_cursor_ - erased_ &&
                             fingerprint(prefix(current)) == deleted_hash_;
        // A browser may report only the deletion for a whole frame. Give
        // the insertion a bounded grace period before treating it as lost.
        if ((duplicate || missing) && now < sent_at_ + 36000)
            return sent_at_ + 36000 - now;
        const char* result = match ? (trusted_ ? "confirmed" : "suffix") : duplicate ? "duplicate" : missing ? "missing" :
                             !reports_ ? "silent" : !changed_ ? "frozen" : "unverified";
        observe(result, now, match && trusted_, !match && (duplicate || missing));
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
    const auto key = event.key();
    if (event.isRelease()) {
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
