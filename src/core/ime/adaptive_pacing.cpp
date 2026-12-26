#include "ime/adaptive_pacing.h"
#include "config/sites.h"
#include "apps/wps.h"
#include "apps/steam.h"
#include "apps/ide.h"
#include "platform/log.h"
#include "platform/text_utils.h"
#include <functional>
#include <algorithm>
#include <cstdlib>

namespace clak {
namespace pacing {

namespace {
bool isAdaptiveMode() {
    if (utils::clakGetEnv("CLAK_SIMPLE_BACKOFF")) {
        return false;
    }
    const char* env = utils::clakGetEnv("CLAK_ADAPTIVE");
    if (env && std::string(env) == "0") {
        return false;
    }
    return true;
}

bool isSimpleBackoffMode() {
    return !isAdaptiveMode();
}
} // namespace

AdaptivePacingEngine::AdaptivePacingEngine(bool enabled)
    : enabled_(enabled) {
    if (isSimpleBackoffMode()) {
        web_draftjs_.metrics = {13, 2, 13, 30, 2, 4, 0, 0, 0, 0, 13, 30, config::kDefaultUinputHoldUs, 13, 0};
        terminal_uinput_.metrics = {13, 2, 13, 30, 2, 4, 0, 0, 0, 0, 13, 30, config::kDefaultUinputHoldUs, 13, 0};
        heavy_app_.metrics = {13, 2, 13, 30, 2, 4, 0, 0, 0, 0, 13, 30, config::kDefaultUinputHoldUs, 13, 0};
        steam_cef_.metrics = {6, 3, 4, 18, 2, 4, 0, 0, 0, 0, 0, 20, config::kDefaultUinputHoldUs, 6, 0};
        default_group_.metrics = {13, 2, 13, 30, 2, 4, 0, 0, 0, 0, 13, 30, config::kDefaultUinputHoldUs, 13, 0};
    } else {
        web_draftjs_.metrics = {16, 8, 10, 40, 4, 20, 0, 0, 0, 0, 8, 30, config::kDefaultUinputHoldUs, 10, 0};
        terminal_uinput_.metrics = {12, 3, 0, 30, 0, 10, 0, 0, 0, 0, 0, 0, config::kDefaultUinputHoldUs, 0, 0};
        heavy_app_.metrics = {15, 4, 8, 35, 3, 12, 0, 0, 0, 0, 8, 30, config::kDefaultUinputHoldUs, 8, 0};
        steam_cef_.metrics = {6, 3, 4, 18, 2, 4, 0, 0, 0, 0, 0, 20, config::kDefaultUinputHoldUs, 6, 0};
        default_group_.metrics = {8, 2, 4, 30, 2, 10, 0, 0, 0, 0, 8, 30, config::kDefaultUinputHoldUs, 4, 0};
    }

    // Docs and Claude start with the same limits but learn independently.
    // A fast sentinel alone cannot confirm a browser has applied the edit.
    if (isSimpleBackoffMode()) {
        google_docs_.metrics = default_group_.metrics;
    } else {
        google_docs_.metrics = {16, 3, 13, 35, 2, 10, 0, 0, 0, 0, 8, 30, config::kDefaultUinputHoldUs, 13, 0};
    }

    claude_.metrics = google_docs_.metrics;

    const char* env_hold = utils::clakGetEnv("CLAK_UINPUT_HOLD_US");
    if (env_hold) {
        try {
            uint32_t h = static_cast<uint32_t>(std::stoul(env_hold));
            terminal_uinput_.metrics.hold_us = h;
            default_group_.metrics.hold_us = h;
            heavy_app_.metrics.hold_us = h;
            steam_cef_.metrics.hold_us = h;
            web_draftjs_.metrics.hold_us = h;
            google_docs_.metrics.hold_us = h;
            claude_.metrics.hold_us = h;
        } catch (...) {}
    }

    const char* env_pinned = utils::clakGetEnv("CLAK_PINNED_DELAY_MS");
    if (env_pinned) {
        try {
            uint32_t p = static_cast<uint32_t>(std::stoul(env_pinned));
            for (auto* g : {&web_draftjs_, &terminal_uinput_, &heavy_app_, &steam_cef_, &default_group_, &google_docs_, &claude_}) {
                g->metrics.post_delay_ms = p;
                g->metrics.floor_post_ms = p;
                g->metrics.ceiling_post_ms = p;
                g->metrics.ssthresh_post_ms = p;
            }
        } catch (...) {}
    }

    const char* env_pinned_gap = utils::clakGetEnv("CLAK_PINNED_GAP_MS");
    if (env_pinned_gap) {
        try {
            uint32_t g_val = static_cast<uint32_t>(std::stoul(env_pinned_gap));
            for (auto* g : {&web_draftjs_, &terminal_uinput_, &heavy_app_, &steam_cef_, &default_group_, &google_docs_, &claude_}) {
                g->metrics.gap_ms = g_val;
                g->metrics.floor_gap_ms = g_val;
                g->metrics.ceiling_gap_ms = g_val;
            }
        } catch (...) {}
    }
}

void AdaptivePacingEngine::setEnabled(bool enabled) {
    if (!enabled) resetEditor();
    enabled_ = enabled;
}

bool AdaptivePacingEngine::isEnabled() const {
    return enabled_;
}

void AdaptivePacingEngine::setCustomMode(bool custom) {
    custom_mode_ = custom;
}

bool AdaptivePacingEngine::isCustomMode() const {
    return custom_mode_;
}

AdaptivePacingEngine::GroupState& AdaptivePacingEngine::getGroup(PacingGroup group) {
    switch (group) {
        case PacingGroup::WebDraftJs:
            return web_draftjs_;
        case PacingGroup::TerminalUinput:
            return terminal_uinput_;
        case PacingGroup::HeavyApp:
            return heavy_app_;
        case PacingGroup::SteamCEF:
            return steam_cef_;
        case PacingGroup::Claude:
            return claude_;
        case PacingGroup::GoogleDocs:
            return google_docs_;
        case PacingGroup::Default:
        default:
            return default_group_;
    }
}

const AdaptivePacingEngine::GroupState& AdaptivePacingEngine::getGroup(PacingGroup group) const {
    switch (group) {
        case PacingGroup::WebDraftJs:
            return web_draftjs_;
        case PacingGroup::TerminalUinput:
            return terminal_uinput_;
        case PacingGroup::HeavyApp:
            return heavy_app_;
        case PacingGroup::SteamCEF:
            return steam_cef_;
        case PacingGroup::Claude:
            return claude_;
        case PacingGroup::GoogleDocs:
            return google_docs_;
        case PacingGroup::Default:
        default:
            return default_group_;
    }
}

void AdaptivePacingEngine::configureGroup(PacingGroup group, uint32_t floor_delay_ms, uint32_t floor_gap_ms,
                                         uint32_t ceiling_delay_ms, uint32_t ceiling_gap_ms) {
    if (isSimpleBackoffMode()) {
        floor_delay_ms = 13;
        floor_gap_ms = 2;
        ceiling_delay_ms = 30;
        ceiling_gap_ms = 4;
    }

    const char* env_pinned = utils::clakGetEnv("CLAK_PINNED_DELAY_MS");
    if (env_pinned) {
        try {
            uint32_t p = static_cast<uint32_t>(std::stoul(env_pinned));
            floor_delay_ms = p;
            ceiling_delay_ms = p;
        } catch (...) {}
    }

    const char* env_pinned_gap = utils::clakGetEnv("CLAK_PINNED_GAP_MS");
    if (env_pinned_gap) {
        try {
            uint32_t g_val = static_cast<uint32_t>(std::stoul(env_pinned_gap));
            floor_gap_ms = g_val;
            ceiling_gap_ms = g_val;
        } catch (...) {}
    }

    auto& g = getGroup(group);
    bool was_unconfigured = (g.metrics.ceiling_post_ms == 0);
    if (const char* env_hold = utils::clakGetEnv("CLAK_UINPUT_HOLD_US")) {
        try {
            g.metrics.hold_us = static_cast<uint32_t>(std::stoul(env_hold));
        } catch (...) {}
    }
    ceiling_delay_ms = std::max(floor_delay_ms, ceiling_delay_ms);
    ceiling_gap_ms = std::max(floor_gap_ms, ceiling_gap_ms);
    if (g.configured && g.metrics.floor_post_ms == floor_delay_ms && g.metrics.floor_gap_ms == floor_gap_ms &&
        g.metrics.ceiling_post_ms == ceiling_delay_ms && g.metrics.ceiling_gap_ms == ceiling_gap_ms) {
        return;
    }
    if (editor_.group == group) resetEditor();
    g.configured = true;
    g.metrics.floor_post_ms = floor_delay_ms;
    g.metrics.floor_gap_ms = floor_gap_ms;
    g.metrics.ceiling_post_ms = ceiling_delay_ms;
    g.metrics.ceiling_gap_ms = ceiling_gap_ms;
    if (isSimpleBackoffMode()) {
        g.metrics.pre_delay_ms = 13;
        g.metrics.post_commit_window_ms = 30;
    }

    if (g.incident_timestamps_us.empty() && (!isSimpleBackoffMode() || was_unconfigured || g.metrics.post_delay_ms < floor_delay_ms || g.metrics.post_delay_ms > ceiling_delay_ms)) {
        g.metrics.post_delay_ms = floor_delay_ms;
        g.metrics.gap_ms = floor_gap_ms;
        g.metrics.ssthresh_post_ms = floor_delay_ms;
    } else {
        if (g.metrics.post_delay_ms < floor_delay_ms) {
            g.metrics.post_delay_ms = floor_delay_ms;
        } else if (g.metrics.post_delay_ms > ceiling_delay_ms) {
            g.metrics.post_delay_ms = ceiling_delay_ms;
        }

        if (g.metrics.gap_ms < floor_gap_ms) {
            g.metrics.gap_ms = floor_gap_ms;
        } else if (g.metrics.gap_ms > ceiling_gap_ms) {
            g.metrics.gap_ms = ceiling_gap_ms;
        }

        if (g.metrics.ssthresh_post_ms < floor_delay_ms) {
            g.metrics.ssthresh_post_ms = floor_delay_ms;
        } else if (g.metrics.ssthresh_post_ms > ceiling_delay_ms) {
            g.metrics.ssthresh_post_ms = ceiling_delay_ms;
        }
    }
}

void AdaptivePacingEngine::onIncident(PacingGroup group, IncidentType incident, uint64_t now_us, uint64_t key_interval_us) {
    if (!enabled_) {
        return;
    }

    // ignore key collisions or deliberate timeouts
    if (incident == IncidentType::KeyInterruption ||
        incident == IncidentType::SelectionTimeout ||
        incident == IncidentType::AddressBarDelay) {
        return;
    }

    // ignore sub-frame surrounding mismatches caused by in-flight wayland ipc
    if (incident == IncidentType::SurroundingMismatch && key_interval_us > 0 && key_interval_us < 16000) {
        utils::clakLog("adaptive pacing: ignored sub-frame surrounding mismatch (interval=" +
                       std::to_string(key_interval_us / 1000) + "ms < 16ms)");
        return;
    }

    auto& g = getGroup(group);
    if (editor_.group == group) resetEditor();
    g.cooldown_until_us = now_us + 4000000;
    if (incident == IncidentType::PacingStarvation) {
        g.timeout_backoff = std::min(3u, g.timeout_backoff + 1);
    }

    // purge incidents outside sliding window
    while (!g.incident_timestamps_us.empty() &&
           now_us - g.incident_timestamps_us.front() > kSlidingWindowUs) {
        g.incident_timestamps_us.pop_front();
    }
    g.incident_timestamps_us.push_back(now_us);

    if (isSimpleBackoffMode()) {
        g.metrics.post_delay_ms = 30;
        g.metrics.gap_ms = 4;
        g.metrics.consecutive_clean_words = 0;
        utils::clakLog("[PACING_INCIDENT] group=" + std::to_string(static_cast<int>(group)) +
                       " post_delay=" + std::to_string(g.metrics.post_delay_ms) + "ms simple_backoff=1");
        return;
    }

    // update ssthresh threshold to current delay + 2ms margin
    uint32_t last_incident_delay = g.metrics.post_delay_ms;
    g.metrics.ssthresh_post_ms = std::min(g.metrics.ceiling_post_ms, last_incident_delay + 2);
    if (utils::clakGetEnv("CLAK_DISABLE_SSTHRESH")) {
        g.metrics.ssthresh_post_ms = g.metrics.floor_post_ms;
    }

    // additive increase tailored per group
    uint32_t step_delay = kAdditiveDelayStepMs;
    uint32_t step_gap = kAdditiveGapStepMs;
    if (group == PacingGroup::SteamCEF) {
        step_delay = 2;
        step_gap = 1;
    }

    g.metrics.post_delay_ms = std::min(g.metrics.ceiling_post_ms,
                                       g.metrics.post_delay_ms + step_delay);
    g.metrics.gap_ms = std::min(g.metrics.ceiling_gap_ms,
                                g.metrics.gap_ms + step_gap);
    g.metrics.consecutive_clean_words = 0;
    utils::clakLog("[PACING_INCIDENT] group=" + std::to_string(static_cast<int>(group)) +
                   " post_delay=" + std::to_string(g.metrics.post_delay_ms) +
                   "ms ssthresh=" + std::to_string(g.metrics.ssthresh_post_ms) + "ms");
}

void AdaptivePacingEngine::observeTimerDrift(PacingGroup group, uint64_t deadline_us, uint64_t fired_at_us) {
    if (!enabled_ || custom_mode_ || deadline_us == 0 || fired_at_us <= deadline_us || isSimpleBackoffMode() || utils::clakGetEnv("CLAK_PINNED_DELAY_MS")) {
        return;
    }
    uint64_t drift_us = fired_at_us - deadline_us;
    if (drift_us >= 5000) {
        auto& g = getGroup(group);
        uint32_t drift_ms = static_cast<uint32_t>((drift_us + 999) / 1000);
        g.metrics.drift_compensation_ms = std::min(15u, std::max(g.metrics.drift_compensation_ms, drift_ms));
        utils::clakLog("adaptive pacing: event loop drift " + std::to_string(drift_ms) + "ms detected, compensating");
    }
}

void AdaptivePacingEngine::onTransactionSuccess(PacingGroup group) {
    if (!enabled_) {
        return;
    }

    auto& g = getGroup(group);
    if (g.metrics.drift_compensation_ms > 0) {
        g.metrics.drift_compensation_ms -= 1;
    }
    g.metrics.consecutive_clean_words++;

    if (isSimpleBackoffMode()) {
        uint32_t decay_words = (group == PacingGroup::SteamCEF) ? 5 : kConservativeDecayWordThreshold;
        if (g.metrics.consecutive_clean_words >= decay_words) {
            g.metrics.consecutive_clean_words = 0;
            if (g.metrics.post_delay_ms > g.metrics.floor_post_ms) {
                g.metrics.post_delay_ms -= 1;
            }
            if (g.metrics.gap_ms > g.metrics.floor_gap_ms) {
                g.metrics.gap_ms -= 1;
            }
        }
        return;
    }

    // determine if rtt is healthy relative to observed p10 baseline
    uint32_t rtt_threshold = std::max(2u, g.metrics.min_rtt_ms * 3 / 2);
    bool rtt_healthy = (g.metrics.smoothed_rtt_ms == 0) ||
                       (g.metrics.min_rtt_ms == 0) ||
                       (g.metrics.smoothed_rtt_ms <= rtt_threshold);

    // steam cef and fast typing flow decay quickly
    bool is_steam = (group == PacingGroup::SteamCEF);
    bool is_fast_typing = (g.last_key_interval_us > 0 && g.last_key_interval_us < 180000ULL);
    bool above_ssthresh = (g.metrics.post_delay_ms > g.metrics.ssthresh_post_ms);
    bool use_fast_decay = (above_ssthresh || is_fast_typing || (is_steam && g.metrics.smoothed_rtt_ms <= 4)) && rtt_healthy;

    uint32_t decay_threshold = use_fast_decay ?
        ((is_steam || is_fast_typing) ? 1 : kFastDecayWordThreshold) :
        kConservativeDecayWordThreshold;
    uint32_t step = use_fast_decay ? ((is_steam || is_fast_typing) ? 2 : kFastDecayStepMs) : kConservativeDecayStepMs;

    if (g.metrics.consecutive_clean_words >= decay_threshold) {
        g.metrics.consecutive_clean_words = 0;
        if (g.metrics.post_delay_ms > g.metrics.floor_post_ms) {
            uint32_t delta = g.metrics.post_delay_ms - g.metrics.floor_post_ms;
            g.metrics.post_delay_ms -= std::min(step, delta);
        }
        if (g.metrics.gap_ms > g.metrics.floor_gap_ms) {
            uint32_t delta = g.metrics.gap_ms - g.metrics.floor_gap_ms;
            g.metrics.gap_ms -= std::min(step, delta);
        }
        // relax ssthresh downwards during sustained clean periods
        if (!use_fast_decay && g.metrics.ssthresh_post_ms > g.metrics.post_delay_ms) {
            g.metrics.ssthresh_post_ms = g.metrics.post_delay_ms;
        }
        if ((is_steam || is_fast_typing) && g.metrics.post_delay_ms < g.metrics.ssthresh_post_ms) {
            g.metrics.ssthresh_post_ms = g.metrics.post_delay_ms;
        }
        if (g.metrics.commit_delay_ms > 0 && g.metrics.smoothed_rtt_ms < 20) {
            g.metrics.commit_delay_ms -= 1;
        }
    }
}

void AdaptivePacingEngine::recordRtt(PacingGroup group, uint64_t rtt_us, uint64_t key_interval_us) {
    if (rtt_us == 0) {
        return;
    }

    auto& g = getGroup(group);
    if (key_interval_us > 0) {
        g.last_key_interval_us = key_interval_us;
    }
    uint32_t rtt_ms = static_cast<uint32_t>((rtt_us + 500) / 1000);

    // track baseline rtt using asymmetric filter with p10 buffer to resist outliers
    if (rtt_ms > 0) {
        g.rtt_samples.push_back(rtt_ms);
        if (g.rtt_samples.size() > 50) {
            g.rtt_samples.pop_front();
        }
        std::vector<uint32_t> sorted(g.rtt_samples.begin(), g.rtt_samples.end());
        std::sort(sorted.begin(), sorted.end());
        size_t p10_idx = sorted.size() / 10;
        uint32_t current_p10 = sorted[p10_idx];

        if (g.metrics.min_rtt_ms == 0) {
            g.metrics.min_rtt_ms = current_p10;
        } else if (current_p10 < g.metrics.min_rtt_ms) {
            // fast drop when system returns to idle or a lower baseline is confirmed
            g.metrics.min_rtt_ms = current_p10;
        } else if (current_p10 > g.metrics.min_rtt_ms) {
            // asymmetric: baseline can only creep up during prolonged clean periods with zero incidents
            if (g.incident_timestamps_us.empty() && g.metrics.consecutive_clean_words >= 50) {
                g.metrics.min_rtt_ms += 1;
            }
        }
    }

    // smoothed rtt using exponential moving average
    if (g.metrics.smoothed_rtt_ms == 0) {
        g.metrics.smoothed_rtt_ms = rtt_ms;
    } else {
        g.metrics.smoothed_rtt_ms = (g.metrics.smoothed_rtt_ms * 7 + rtt_ms * 3) / 10;
    }

    // dynamic auto pacing based on observed rtt and typing speed
    if (enabled_ && !utils::clakGetEnv("CLAK_PINNED_DELAY_MS")) {
        if (isSimpleBackoffMode()) {
            if (rtt_ms >= 60 || g.metrics.smoothed_rtt_ms >= 40) {
                g.metrics.post_delay_ms = 30;
                g.metrics.gap_ms = 4;
                g.metrics.consecutive_clean_words = 0;
            }
        } else {
            bool is_steam = (group == PacingGroup::SteamCEF);
            uint32_t healthy_rtt = std::max(4u, g.metrics.floor_post_ms + 2);
            bool rtt_low = (rtt_ms <= healthy_rtt);
            bool active_fast_typing = (key_interval_us > 0 && key_interval_us < 200000ULL);

            if ((is_steam && rtt_ms <= 4) || (active_fast_typing && rtt_low)) {
                // real-time per-transaction convergence to floor during active typing
                uint32_t step = (key_interval_us > 0 && key_interval_us < 120000ULL) ? 2 : 1;
                if (g.metrics.post_delay_ms > g.metrics.floor_post_ms) {
                    uint32_t delta = g.metrics.post_delay_ms - g.metrics.floor_post_ms;
                    g.metrics.post_delay_ms -= std::min(step, delta);
                }
                if (g.metrics.gap_ms > g.metrics.floor_gap_ms) {
                    g.metrics.gap_ms = g.metrics.floor_gap_ms;
                }
                if (g.metrics.ssthresh_post_ms > g.metrics.post_delay_ms) {
                    g.metrics.ssthresh_post_ms = g.metrics.post_delay_ms;
                }
            } else if (group == PacingGroup::WebDraftJs || group == PacingGroup::HeavyApp ||
                       (group != PacingGroup::GoogleDocs && group != PacingGroup::Claude && rtt_ms >= 60)) {
                // For Docs and Claude, observeAck already increases the delay once per slow ack.
                // Mirroring the same RTT here would also jump to the ceiling on a single stall.
                if (g.metrics.smoothed_rtt_ms > g.metrics.floor_post_ms) {
                    uint32_t target_post = std::min(g.metrics.ceiling_post_ms, g.metrics.smoothed_rtt_ms);
                    if (target_post > g.metrics.post_delay_ms) {
                        g.metrics.post_delay_ms = target_post;
                    }
                }
                if (g.metrics.smoothed_rtt_ms >= 20) {
                    g.metrics.commit_delay_ms = std::min(20u, std::max(10u, g.metrics.smoothed_rtt_ms / 2));
                } else {
                    g.metrics.commit_delay_ms = 0;
                }
            }
        }
    }
}

// Keep one short-lived prediction, without retaining or logging the user's text.
// The cursor is in Unicode characters, while word comparisons use UTF-8 bytes.
void AdaptivePacingEngine::expectEdit(const std::string& text, size_t cursor, size_t erased,
                                      const std::string& added, uint64_t now_us) {
    if (!enabled_ || !erased || cursor < erased || added.empty() || added.size() > 128 ||
        added.find_first_of(" \t\r\n") != std::string::npos) {
        resetEditor();
        return;
    }
    const auto word = utils::extractWordBeforeCursor(text, cursor);
    if (word.size() > 128 || utils::utf8CharCount(word) < erased) return resetEditor();
    auto expected = word;
    utils::popUtf8Chars(expected, erased);
    expected += added;
    if (expected == word) return resetEditor();
    editor_.duplicate_cursor = cursor + utils::utf8CharCount(added);
    editor_.expected_cursor = editor_.duplicate_cursor - erased;
    editor_.expected_hash = std::hash<std::string>{}(expected);
    editor_.duplicate_hash = std::hash<std::string>{}(word + added);
    editor_.last_edit_us = now_us;
    editor_.pending = true;
    editor_.confirmed_now = false;
}

apps::UinputPacing AdaptivePacingEngine::editorPacing(PacingGroup group, const std::string& text,
                                                      size_t cursor, uint64_t now_us) {
    auto result = uinputPacing(group);
    if (editor_.group != group || (editor_.last_edit_us && now_us - editor_.last_edit_us > 2000000)) {
        resetEditor();
        editor_.group = group;
    }
    editor_.confirmed_now = false;
    if (!enabled_ || isSimpleBackoffMode() || utils::clakGetEnv("CLAK_PINNED_DELAY_MS") ||
        utils::clakGetEnv("CLAK_PINNED_GAP_MS") || utils::clakGetEnv("CLAK_FIXED_DELAY_MS")) {
        resetEditor();
        return result;
    }
    const auto& g = getGroup(group);
    if (editor_.pending) {
        editor_.pending = false;
        const auto actual = std::hash<std::string>{}(utils::extractWordBeforeCursor(text, cursor));
        if (cursor == editor_.duplicate_cursor && actual == editor_.duplicate_hash) {
            // The insertion landed, but the original suffix is still present.
            onIncident(group, IncidentType::SurroundingMismatch, now_us);
            return uinputPacing(group);
        }
        if (cursor != editor_.expected_cursor || actual != editor_.expected_hash) {
            // A stale snapshot, cursor movement or other external edit is inconclusive.
            editor_.matches = editor_.multi_matches = 0;
            return result;
        }
        editor_.confirmed_now = true;
        if (now_us >= g.cooldown_until_us) {
            // A single deletion gives no evidence about inter-key spacing.
            if (editor_.duplicate_cursor - editor_.expected_cursor > 1) {
                editor_.multi_matches = std::min(32u, editor_.multi_matches + 1);
            }
            editor_.matches = std::min(32u, editor_.matches + 1);
        }
    }

    // A fast loopback alone never earns a reduction. A slow or jittery
    // delivery invalidates the streak even when the text eventually matches.
    if (!g.delivery_us || g.timeout_backoff || g.metrics.drift_compensation_ms ||
        g.metrics.commit_delay_ms || g.delivery_us + 2 * g.deviation_us > 12000 ||
        g.metrics.smoothed_rtt_ms >= 8) {
        editor_.matches = editor_.multi_matches = 0;
        return result;
    }
    const auto step = editor_.matches / 2;
    if (result.post_delay_ms == g.metrics.floor_post_ms) {
        result.post_delay_ms -= std::min(step, result.post_delay_ms / 2);
    }
    if (result.gap_ms == g.metrics.floor_gap_ms) {
        result.gap_ms -= std::min(editor_.multi_matches / 2, result.gap_ms / 2);
    }
    return result;
}

size_t AdaptivePacingEngine::beginBurst(PacingGroup group, uint32_t count, uint32_t pre_ms,
                                        uint32_t post_ms, uint32_t gap_ms, uint32_t hold_us,
                                        uint64_t now_us) {
    remaining_echoes_ = 0;
    burst_timeout_us_ = 0;
    if (!enabled_ || isSimpleBackoffMode() || count < 2) return 0;

    const auto& g = getGroup(group);
    remaining_echoes_ = count - 1;
    planned_echo_us_ = now_us + pre_ms * 1000ULL;
    echo_spacing_us_ = gap_ms * 1000ULL + hold_us;
    worst_lag_us_ = 0;

    // Budget the requested injection time separately from compositor lag.
    // Start conservatively, then track the slowest echo and its variation.
    const uint64_t planned = (pre_ms + uint64_t{post_ms}) * 1000 +
                             (count - 2) * echo_spacing_us_ + hold_us;
    const uint64_t rtt = g.metrics.smoothed_rtt_ms * 1000ULL;
    const uint64_t slack = g.delivery_us == 0 ? 250000 :
        std::clamp<uint64_t>(g.delivery_us + 4 * g.deviation_us + 2 * rtt, 120000, 800000);
    burst_timeout_us_ = planned + (slack << g.timeout_backoff);
    if (g.timeout_backoff || rtt >= 20000 || g.delivery_us > 25000) return 1;
    return g.delivery_us && g.delivery_us < 6000 && rtt < 6000 ? 4 : 2;
}

void AdaptivePacingEngine::observeDeletionEcho(PacingGroup group, uint64_t now_us) {
    if (!remaining_echoes_) return;
    if (now_us > planned_echo_us_) {
        worst_lag_us_ = std::max(worst_lag_us_, now_us - planned_echo_us_);
    }
    planned_echo_us_ += echo_spacing_us_;
    if (--remaining_echoes_) return;
    auto& g = getGroup(group);
    const auto sample = std::clamp<uint64_t>(worst_lag_us_, 1, config::kSafetyTimeoutUs);
    if (!g.delivery_us) {
        g.delivery_us = sample;
        g.deviation_us = sample / 2;
    } else {
        const auto diff = std::max(sample, g.delivery_us) - std::min(sample, g.delivery_us);
        g.deviation_us = (3 * g.deviation_us + diff) / 4;
        g.delivery_us = (7 * g.delivery_us + sample) / 8;
    }
}

uint64_t AdaptivePacingEngine::burstTimeout(uint64_t cap_us) const {
    return burst_timeout_us_ ? std::min(cap_us, burst_timeout_us_) : cap_us;
}

void AdaptivePacingEngine::observeAck(PacingGroup group, uint64_t rtt_us, uint64_t now_us) {
    if (rtt_us == 0) return;
    auto& g = getGroup(group);
    if (g.timeout_backoff) --g.timeout_backoff;
    const auto previous = metrics(group);
    const auto slow_ack_us = std::max<uint64_t>(20000, (uint64_t{previous.post_delay_ms} + 4) * 1000);
    recordRtt(group, rtt_us);
    if (rtt_us >= slow_ack_us) {
        onIncident(group, IncidentType::SlowAck, now_us);
    } else {
        onTransactionSuccess(group);
    }
}

PacingMetrics AdaptivePacingEngine::metrics(PacingGroup group) const {
    return getGroup(group).metrics;
}

apps::UinputPacing AdaptivePacingEngine::uinputPacing(PacingGroup group, uint64_t key_interval_us) const {
    const auto& m = getGroup(group).metrics;
    uint32_t eff_post = std::min(m.ceiling_post_ms, m.post_delay_ms + m.drift_compensation_ms);
    uint32_t eff_gap = m.gap_ms;

    // dynamically scale down delay in real-time across all groups during fast typing bursts
    if (key_interval_us > 0 && key_interval_us < 280000ULL) {
        if (key_interval_us <= 80000ULL) {
            eff_post = m.floor_post_ms;
            eff_gap = m.floor_gap_ms;
        } else {
            float ratio = static_cast<float>(key_interval_us - 80000ULL) / 200000.0f;
            uint32_t target_post = m.floor_post_ms + static_cast<uint32_t>((eff_post - m.floor_post_ms) * ratio);
            eff_post = std::max(m.floor_post_ms, target_post);
            uint32_t target_gap = m.floor_gap_ms + static_cast<uint32_t>((eff_gap - m.floor_gap_ms) * ratio);
            eff_gap = std::max(m.floor_gap_ms, target_gap);
        }
    }

    return {eff_post, eff_gap, m.hold_us};
}

void AdaptivePacingEngine::setHoldUs(PacingGroup group, uint32_t hold_us) {
    getGroup(group).metrics.hold_us = hold_us;
}

uint32_t AdaptivePacingEngine::driftCompensation(PacingGroup group) const {
    return getGroup(group).metrics.drift_compensation_ms;
}

uint32_t AdaptivePacingEngine::commitCompensation(PacingGroup group) const {
    const auto& m = getGroup(group).metrics;
    return std::max(m.drift_compensation_ms, m.commit_delay_ms);
}

uint32_t AdaptivePacingEngine::calculatePreDelay(PacingGroup group, uint64_t last_commit_time_us, uint64_t now_us) const {
    const char* env_pre = utils::clakGetEnv("CLAK_PINNED_PRE_DELAY_MS");
    if (env_pre) {
        try {
            return static_cast<uint32_t>(std::stoul(env_pre));
        } catch (...) {}
    }
    if (!enabled_ || last_commit_time_us == 0) {
        return 0;
    }
    if (!isSimpleBackoffMode() && (group == PacingGroup::TerminalUinput || group == PacingGroup::SteamCEF)) {
        return 0;
    }
    const auto& g = getGroup(group);
    const auto& m = g.metrics;
    uint64_t window_us = static_cast<uint64_t>(m.post_commit_window_ms) * 1000ULL;
    if (editor_.group == group && editor_.confirmed_now && editor_.matches >= 2) return 0;
    if (now_us <= last_commit_time_us || (now_us - last_commit_time_us) < window_us) {
        if (isSimpleBackoffMode()) {
            return m.post_delay_ms;
        }
        if (group != PacingGroup::WebDraftJs && (m.smoothed_rtt_ms < 20 || (g.last_key_interval_us > 0 && g.last_key_interval_us < 250000ULL))) {
            return 0;
        }
        uint32_t eff_pre = std::max(16u, m.pre_delay_ms);
        // adapt pre-delay to target application latency under load
        if (m.smoothed_rtt_ms > eff_pre) {
            eff_pre = std::min(m.ceiling_post_ms, std::max(eff_pre, m.smoothed_rtt_ms / 2));
        }
        return eff_pre;
    }
    return 0;
}

PacingGroup AdaptivePacingEngine::classify(const std::string& app, const std::string& site, bool is_autofill, bool is_draftjs, bool is_terminal) {
    if (is_terminal) {
        return PacingGroup::TerminalUinput;
    }
    if (!is_autofill && apps::isClaudeSite(site) && apps::isBrowserApp(app)) {
        return PacingGroup::Claude;
    }
    if (!is_autofill && apps::isGoogleDocsSite(site)) {
        return PacingGroup::GoogleDocs;
    }
    if (is_draftjs || config::isDraftJsSite(site) || config::isTikTokSite(site)) {
        return PacingGroup::WebDraftJs;
    }
    if (apps::isSteamApp(app)) {
        return PacingGroup::SteamCEF;
    }
    if (apps::isWpsOfficeApp(app) || apps::isJetBrainsApp(app)) {
        return PacingGroup::HeavyApp;
    }
    if (config::isTerminalApp(app)) {
        return PacingGroup::TerminalUinput;
    }
    if (is_autofill) {
        return PacingGroup::WebDraftJs;
    }
    return PacingGroup::Default;
}

} // namespace pacing
} // namespace clak
