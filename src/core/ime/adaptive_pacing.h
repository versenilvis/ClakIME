#ifndef CLAK_IME_ADAPTIVE_PACING_H
#define CLAK_IME_ADAPTIVE_PACING_H

#include "apps/app_profile.h"
#include "config/config.h"
#include <string>
#include <deque>
#include <cstdint>

namespace clak {
namespace pacing {

enum class PacingGroup {
    WebDraftJs,
    TerminalUinput,
    HeavyApp,
    SteamCEF,
    Default,
    GoogleDocs,
    Claude
};

enum class IncidentType {
    PacingStarvation,      // sentinel lost without intervening key collision
    KeyInterruption,       // user key collided while uinput was in flight
    SelectionTimeout,      // deliberate 250ms selection timeout
    AddressBarDelay,       // deliberate 20ms autofill delay
    SurroundingMismatch,   // surrounding text verification detected mismatch
    SlowAck                // sentinels are returning late
};

struct PacingMetrics {
    uint32_t post_delay_ms{16};
    uint32_t gap_ms{8};
    uint32_t floor_post_ms{16};
    uint32_t ceiling_post_ms{40};
    uint32_t floor_gap_ms{8};
    uint32_t ceiling_gap_ms{20};
    uint32_t consecutive_clean_words{0};
    uint32_t drift_compensation_ms{0};
    uint32_t smoothed_rtt_ms{0};
    uint32_t commit_delay_ms{0};
    uint32_t pre_delay_ms{8};
    uint32_t post_commit_window_ms{30};
    uint32_t hold_us{config::kDefaultUinputHoldUs};
    uint32_t ssthresh_post_ms{0};
    uint32_t min_rtt_ms{0};
};

class AdaptivePacingEngine {
public:
    explicit AdaptivePacingEngine(bool enabled = true);

    void setEnabled(bool enabled);
    bool isEnabled() const;
    void setCustomMode(bool custom);
    bool isCustomMode() const;

    // configure base floor from preset or user settings
    void configureGroup(PacingGroup group, uint32_t floor_delay_ms, uint32_t floor_gap_ms,
                        uint32_t ceiling_delay_ms, uint32_t ceiling_gap_ms);
    void setHoldUs(PacingGroup group, uint32_t hold_us);

    // pure event handlers
    void onIncident(PacingGroup group, IncidentType incident, uint64_t now_us, uint64_t key_interval_us = 0);
    void observeTimerDrift(PacingGroup group, uint64_t deadline_us, uint64_t fired_at_us);
    void onTransactionSuccess(PacingGroup group);
    void recordRtt(PacingGroup group, uint64_t rtt_us, uint64_t key_interval_us = 0);
    void observeAck(PacingGroup group, uint64_t rtt_us, uint64_t now_us);

    // One outstanding replacement per input context. Count includes the sentinel.
    size_t beginBurst(PacingGroup group, uint32_t count, uint32_t pre_ms, uint32_t post_ms,
                      uint32_t gap_ms, uint32_t hold_us, uint64_t now_us);
    void observeDeletionEcho(PacingGroup group, uint64_t now_us);
    uint64_t burstTimeout(uint64_t cap_us) const;

    // Feedback is scoped to the current input context, not the website.
    apps::UinputPacing editorPacing(PacingGroup group, const std::string& text,
                                   size_t cursor, uint64_t now_us);
    void expectEdit(const std::string& text, size_t cursor, size_t erased,
                    const std::string& added, uint64_t now_us);
    bool awaitingEditorFeedback() const { return editor_.pending; }
    uint32_t verifiedEdits() const { return editor_.matches; }
    void resetEditor() { editor_ = {}; }

    // retrieval
    PacingMetrics metrics(PacingGroup group) const;
    apps::UinputPacing uinputPacing(PacingGroup group, uint64_t key_interval_us = 0) const;
    uint32_t driftCompensation(PacingGroup group) const;
    uint32_t commitCompensation(PacingGroup group) const;
    uint32_t calculatePreDelay(PacingGroup group, uint64_t last_commit_time_us, uint64_t now_us) const;

    // classify app and site into pacing group
    static PacingGroup classify(const std::string& app, const std::string& site, bool is_autofill, bool is_draftjs = false, bool is_terminal = false);
    static const char* groupName(PacingGroup group) {
        switch (group) {
            case PacingGroup::WebDraftJs: return "WebDraftJs";
            case PacingGroup::TerminalUinput: return "TerminalUinput";
            case PacingGroup::HeavyApp: return "HeavyApp";
            case PacingGroup::SteamCEF: return "SteamCEF";
            case PacingGroup::Claude: return "Claude";
            case PacingGroup::GoogleDocs: return "GoogleDocs";
            case PacingGroup::Default: default: return "Default";
        }
    }

    // constants
    static constexpr uint64_t kSlidingWindowUs = 10000000ULL; // 10 seconds
    static constexpr uint32_t kFastDecayWordThreshold = 5;
    static constexpr uint32_t kConservativeDecayWordThreshold = 20;
    static constexpr uint32_t kFastDecayStepMs = 2;
    static constexpr uint32_t kConservativeDecayStepMs = 1;
    static constexpr uint32_t kAdditiveDelayStepMs = 4;
    static constexpr uint32_t kAdditiveGapStepMs = 2;

private:
    struct GroupState {
        PacingMetrics metrics;
        std::deque<uint64_t> incident_timestamps_us;
        std::deque<uint32_t> rtt_samples;
        uint64_t last_key_interval_us{0};
        bool configured{false};
        uint64_t delivery_us{0};
        uint64_t deviation_us{0};
        unsigned timeout_backoff{0};
        uint64_t cooldown_until_us{0};
    };

    GroupState& getGroup(PacingGroup group);
    const GroupState& getGroup(PacingGroup group) const;

    struct EditorFeedback {
        PacingGroup group{PacingGroup::Default};
        uint32_t matches{0};
        uint64_t last_edit_us{0};
        uint32_t multi_matches{0};
        bool pending{false};
        bool confirmed_now{false};
        size_t expected_cursor{0};
        size_t expected_hash{0};
        size_t duplicate_cursor{0};
        size_t duplicate_hash{0};
    } editor_;

    uint64_t burst_timeout_us_{0};
    uint64_t planned_echo_us_{0};
    uint64_t echo_spacing_us_{0};
    uint32_t remaining_echoes_{0};
    uint64_t worst_lag_us_{0};
    bool enabled_{true};
    bool custom_mode_{false};
    GroupState web_draftjs_;
    GroupState terminal_uinput_;
    GroupState heavy_app_;
    GroupState steam_cef_;
    GroupState default_group_;
    GroupState google_docs_;
    GroupState claude_;
};

// resolve xdg state path (~/.local/state/clak/pacing.json)
std::string defaultStateFilePath();

} // namespace pacing
} // namespace clak

#endif
