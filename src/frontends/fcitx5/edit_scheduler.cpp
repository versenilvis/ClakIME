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

uint64_t EditWait::remaining(const fcitx::SurroundingText& current, uint64_t now) {
    if (!active()) return 0;
    if (now > deadline_ + 1000) {
        cancel();
        return 0;
    }
    const bool confirmed = !suffix_.empty() && matches(current, cursor_, suffix_);
    if (!confirmed && now < deadline_) return deadline_ - now;
    // Learn only from actual collisions, not the user's normal inter-key interval.
    if (!suffix_.empty()) {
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
    if (deferred_keys_.empty() && !edit_wait_.remaining(ic_->surroundingText(), fcitx::now(CLOCK_MONOTONIC)))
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

void ClakState::drainDeferredKeys(bool flush) {
    edit_timer_.reset();
    while (!deferred_keys_.empty()) {
        if (!ic_->hasFocus() || !engine_->isAppEnabled(appKey()) ||
            ic_->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive)) {
            cancelDeferredKeys();
            return;
        }
        const auto now = fcitx::now(CLOCK_MONOTONIC);
        const bool waiting = edit_wait_.active();
        const auto delay = flush ? 0 : edit_wait_.remaining(ic_->surroundingText(), now);
        if (delay) {
            // No polling or timer at all unless another key actually arrived.
            edit_timer_ = engine_->instance()->eventLoop().addTimeEvent(
                CLOCK_MONOTONIC, now + std::min<uint64_t>(delay, 2000), 250,
                [this](fcitx::EventSourceTime*, uint64_t) {
                    drainDeferredKeys(false);
                    return true;
                });
            return;
        }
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
    if (flush) edit_wait_.cancel();
}
} // namespace clak::ime
