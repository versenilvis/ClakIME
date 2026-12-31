#include "state.h"
#include "engine.h"
#include "config/config.h"
#include "config/sites.h"
#include "de/kde.h"
#include "platform/log.h"

namespace clak::ime {
ClakState::KeyTiming ClakState::prepareUinput(uint64_t now_us, size_t count, bool readable,
                                              bool completion, bool clear_completion) {
    const auto& surr = ic_->surroundingText();
    const auto app = appKey();
    const bool web_editor = isBrowser() && (currentProfile()->forcesUinput() || verifier_.isRichTextEditor());
    apps::UinputPacing pacing = currentProfile()->uinputPacing();
    const ClakConfig* cfg = engine_ ? engine_->config() : nullptr;
    bool adaptive_enabled = cfg ? clak_config_get_adaptive_pacing(cfg) : true;

    const char* env_fixed_delay = utils::clakGetEnv("CLAK_FIXED_DELAY_MS");
    const char* env_fixed_gap = utils::clakGetEnv("CLAK_FIXED_GAP_MS");
    bool fixed_override = (env_fixed_delay != nullptr);
    if (fixed_override) {
        adaptive_enabled = false;
    }

    pacing_engine_.setEnabled(adaptive_enabled);

    bool is_custom_preset = (cfg && clak_config_get_pacing_preset(cfg) == 3);
    pacing_engine_.setCustomMode(is_custom_preset);

    bool is_terminal = ic_ && ic_->capabilityFlags().test(fcitx::CapabilityFlag::Terminal);
    pacing::PacingGroup pgroup = pacing::AdaptivePacingEngine::classify(
        app, {}, completion, web_editor, is_terminal);
    if (cfg) {
        uint32_t term_delay = clak_config_get_terminal_delay_ms(cfg);
        uint32_t term_gap = clak_config_get_terminal_gap_ms(cfg);
        uint32_t term_ceiling = is_custom_preset ? std::min(24u, term_delay + 4u) : 30u;
        pacing_engine_.configureGroup(pacing::PacingGroup::TerminalUinput,
            term_delay, term_gap, term_ceiling, 10);
        uint32_t draft_delay = clak_config_get_draftjs_delay_ms(cfg);
        uint32_t draft_gap = clak_config_get_draftjs_gap_ms(cfg);
        uint32_t draft_ceiling = is_custom_preset ? std::min(32u, draft_delay + 6u) : std::max(60u, draft_delay + 20u);
        uint32_t draft_gap_ceiling = is_custom_preset ? std::min(12u, draft_gap + 4u) : std::max(20u, draft_gap + 10u);
        pacing_engine_.configureGroup(pacing::PacingGroup::WebDraftJs,
            draft_delay, draft_gap, draft_ceiling, draft_gap_ceiling);
        uint32_t heavy_delay = clak_config_get_heavy_app_delay_ms(cfg);
        uint32_t heavy_gap = clak_config_get_heavy_app_gap_ms(cfg);
        uint32_t heavy_ceiling = is_custom_preset ? std::min(28u, heavy_delay + 4u) : 35u;
        pacing_engine_.configureGroup(pacing::PacingGroup::HeavyApp,
            heavy_delay, heavy_gap, heavy_ceiling, 12);
        pacing_engine_.configureGroup(pacing::PacingGroup::SteamCEF,
            4, 3, 18, 4);
        pacing_engine_.configureGroup(pacing::PacingGroup::Default,
            4, 1, 25, 3);
    }

    const bool readable_edit = adaptive_enabled && readable;
    if (!readable_edit) pacing_engine_.resetEditor();

    if (fixed_override) {
        uint32_t f_delay = 10;
        try { f_delay = std::stoul(env_fixed_delay); } catch (...) {}
        auto base_pacing = pacing_engine_.uinputPacing(pgroup);
        uint32_t f_gap = base_pacing.gap_ms;
        if (env_fixed_gap) {
            try { f_gap = std::stoul(env_fixed_gap); } catch (...) {}
        }
        pacing.post_delay_ms = f_delay;
        pacing.gap_ms = f_gap;
        pacing.hold_us = base_pacing.hold_us;
    } else if (completion) {
        pacing = {config::kAddressBarPostDelayMs, 2};
        if (adaptive_enabled) {
            const auto learned = pacing_engine_.uinputPacing(pgroup);
            const auto limits = pacing_engine_.metrics(pgroup);
            pacing.post_delay_ms = std::max(pacing.post_delay_ms, learned.post_delay_ms);
            if (learned.gap_ms > limits.floor_gap_ms) {
                pacing.gap_ms += learned.gap_ms - limits.floor_gap_ms;
            }
            pacing.hold_us = learned.hold_us;
        }
    } else if (adaptive_enabled) {
        pacing = readable_edit
            ? pacing_engine_.editorPacing(pgroup, surr.text(), surr.cursor(), now_us)
            : pacing_engine_.uinputPacing(pgroup);
    } else if (modal_handler_.isModalEditor() || pgroup == pacing::PacingGroup::TerminalUinput) {
        pacing = {cfg ? clak_config_get_terminal_delay_ms(cfg) : config::kTerminalPostDelayMs,
                  cfg ? clak_config_get_terminal_gap_ms(cfg) : config::kTerminalGapMs};
    } else if (pgroup == pacing::PacingGroup::WebDraftJs) {
        pacing = {cfg ? clak_config_get_draftjs_delay_ms(cfg) : config::kDraftJsPostDelayMs,
                  cfg ? clak_config_get_draftjs_gap_ms(cfg) : config::kDraftJsGapMs};
    } else if (pgroup == pacing::PacingGroup::SteamCEF) {
        pacing = {4, 3};
    } else if (pgroup == pacing::PacingGroup::HeavyApp) {
        pacing = {cfg ? clak_config_get_heavy_app_delay_ms(cfg) : 15,
                  cfg ? clak_config_get_heavy_app_gap_ms(cfg) : 4};
    }

    if (!fixed_override && de::isKdeSession())
        pacing.post_delay_ms = std::max(pacing.post_delay_ms, 12u);
    uint32_t pre_delay = pacing_engine_.calculatePreDelay(pgroup, last_commit_time_us_, now_us);
    if (clear_completion) {
        pre_delay = std::max(pre_delay, 8u);
        pacing.gap_ms = std::max(pacing.gap_ms, 2u);
    }
    uinput_group_ = pgroup;
    if (readable_edit && count > 1)
        pacing_engine_.expectEdit(surr.text(), surr.cursor(), count - 1, pendingCommitString(), now_us);
    return {pacing, pre_delay};
}
} // namespace clak::ime
