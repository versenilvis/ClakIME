#include "platform/echo_window.h"
#include <future>
#include <gtest/gtest.h>
#include <cstdlib>
#include "ime/adaptive_pacing.h"

using namespace clak::pacing;

class AdaptivePacingTest : public ::testing::Test {
protected:
    void SetUp() override {
        setenv("CLAK_ADAPTIVE", "1", 1);
        unsetenv("CLAK_SIMPLE_BACKOFF");
    }
    void TearDown() override {
        unsetenv("CLAK_ADAPTIVE");
    }
};

TEST_F(AdaptivePacingTest, ClaudeLearnsIndependentlyFromDocsSearchAndOtherTabs) {
    constexpr auto group = PacingGroup::Claude;
    EXPECT_EQ(AdaptivePacingEngine::classify("ardia", "CLAUDE.AI", false), group);
    EXPECT_EQ(AdaptivePacingEngine::classify("helium", "chat.claude.ai", false, true), group);
    EXPECT_EQ(AdaptivePacingEngine::classify("ardia", "claude.ai", true), PacingGroup::WebDraftJs);
    EXPECT_EQ(AdaptivePacingEngine::classify("quickshell", "claude.ai", false), PacingGroup::Default);
    AdaptivePacingEngine engine;
    engine.setCustomMode(true);
    engine.configureGroup(PacingGroup::Default, 4, 1, 25, 3);
    engine.observeAck(group, 90000, 1000000);
    EXPECT_EQ(engine.uinputPacing(group).post_delay_ms, 20u);
    EXPECT_EQ(engine.uinputPacing(group).gap_ms, 5u);
    EXPECT_EQ(engine.uinputPacing(PacingGroup::GoogleDocs).post_delay_ms, 16u);
    EXPECT_EQ(engine.uinputPacing(PacingGroup::Default).post_delay_ms, 4u);
    EXPECT_EQ(engine.uinputPacing(PacingGroup::WebDraftJs).gap_ms, 8u);
    for (int i = 0; i < 200; ++i) engine.observeAck(group, 1000, 1100000 + i * 50000);
    EXPECT_EQ(engine.uinputPacing(group).post_delay_ms, 13u);
    EXPECT_EQ(engine.uinputPacing(group, 35000).gap_ms, 2u);
}

TEST_F(AdaptivePacingTest, GoogleDocsUsesItsOwnGroupExceptForAddressBarAndTerminal) {
    for (auto site : {"docs.google.com", "sheets.google.com", "slides.google.com", "M.Docs.Google.Com"}) {
        EXPECT_EQ(AdaptivePacingEngine::classify("ardia", site, false), PacingGroup::GoogleDocs);
    }
    EXPECT_EQ(AdaptivePacingEngine::classify("ardia", "docs.google.com", true), PacingGroup::WebDraftJs);
    EXPECT_EQ(AdaptivePacingEngine::classify("ardia", "docs.google.com", false, false, true), PacingGroup::TerminalUinput);
    EXPECT_EQ(AdaptivePacingEngine::classify("ardia", "docs.google.com.example.org", false), PacingGroup::Default);
}

TEST_F(AdaptivePacingTest, GoogleDocsBacksOffIndependentlyAndKeepsItsBurstFloor) {
    AdaptivePacingEngine engine;
    engine.setCustomMode(true);
    engine.configureGroup(PacingGroup::Default, 4, 1, 25, 3);
    constexpr auto docs = PacingGroup::GoogleDocs;
    EXPECT_EQ(engine.uinputPacing(docs).post_delay_ms, 16u);
    EXPECT_EQ(engine.uinputPacing(docs).gap_ms, 3u);
    engine.observeAck(docs, 45000, 1000000);
    EXPECT_EQ(engine.uinputPacing(docs).post_delay_ms, 20u);
    EXPECT_GT(engine.uinputPacing(docs).gap_ms, 3u);
    EXPECT_EQ(engine.uinputPacing(PacingGroup::Default).post_delay_ms, 4u);
    EXPECT_EQ(engine.uinputPacing(PacingGroup::WebDraftJs).gap_ms, 8u);
    for (int i = 0; i < 200; ++i) {
        engine.observeAck(docs, 1000, 1100000 + i * 50000);
    }
    EXPECT_EQ(engine.uinputPacing(docs).post_delay_ms, 13u);
    EXPECT_EQ(engine.uinputPacing(docs, 35000).post_delay_ms, 13u);
    EXPECT_EQ(engine.uinputPacing(docs, 35000).gap_ms, 2u);
    engine.onIncident(PacingGroup::Default, IncidentType::PacingStarvation, 12000000);
    EXPECT_EQ(engine.uinputPacing(docs).post_delay_ms, 13u);
}

TEST_F(AdaptivePacingTest, GoogleDocsRepeatedStallsStayBounded) {
    AdaptivePacingEngine engine;
    constexpr auto docs = PacingGroup::GoogleDocs;
    for (int i = 1; i <= 10; ++i) {
        engine.observeAck(docs, 90000, i * 100000);
        if (i == 1) EXPECT_EQ(engine.uinputPacing(docs).post_delay_ms, 20u);
    }
    EXPECT_EQ(engine.uinputPacing(docs).post_delay_ms, 35u);
    EXPECT_EQ(engine.uinputPacing(docs).gap_ms, 10u);
}

TEST_F(AdaptivePacingTest, InitialMetricsAndFloors) {
    AdaptivePacingEngine engine;
    EXPECT_TRUE(engine.isEnabled());

    auto web = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_EQ(web.post_delay_ms, 16u);
    EXPECT_EQ(web.gap_ms, 8u);
    EXPECT_EQ(web.floor_post_ms, 10u);
    EXPECT_EQ(web.ceiling_post_ms, 40u);

    auto term = engine.metrics(PacingGroup::TerminalUinput);
    EXPECT_EQ(term.post_delay_ms, 12u);
    EXPECT_EQ(term.gap_ms, 3u);

    auto heavy = engine.metrics(PacingGroup::HeavyApp);
    EXPECT_EQ(heavy.post_delay_ms, 15u);
    EXPECT_EQ(heavy.gap_ms, 4u);

    auto steam = engine.metrics(PacingGroup::SteamCEF);
    EXPECT_EQ(steam.post_delay_ms, 6u);
    EXPECT_EQ(steam.gap_ms, 3u);
    EXPECT_EQ(steam.floor_post_ms, 4u);
    EXPECT_EQ(steam.ceiling_post_ms, 18u);
}

TEST_F(AdaptivePacingTest, AdditiveIncreaseOnStarvation) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;

    engine.onIncident(PacingGroup::WebDraftJs, IncidentType::PacingStarvation, t0);
    auto m = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_EQ(m.post_delay_ms, 20u); // 16 + 4
    EXPECT_EQ(m.gap_ms, 10u);        // 8 + 2
    EXPECT_EQ(m.consecutive_clean_words, 0u);

    // second incident
    engine.onIncident(PacingGroup::WebDraftJs, IncidentType::PacingStarvation, t0 + 100000ULL);
    m = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_EQ(m.post_delay_ms, 24u);
    EXPECT_EQ(m.gap_ms, 12u);
}

TEST_F(AdaptivePacingTest, FilterKeyCollisionAndDeliberateTimeouts) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;

    // key interruption should NOT increase delay
    engine.onIncident(PacingGroup::WebDraftJs, IncidentType::KeyInterruption, t0);
    auto m = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_EQ(m.post_delay_ms, 16u);
    EXPECT_EQ(m.gap_ms, 8u);

    // selection and address bar delays should also be ignored
    engine.onIncident(PacingGroup::WebDraftJs, IncidentType::SelectionTimeout, t0 + 10000ULL);
    engine.onIncident(PacingGroup::WebDraftJs, IncidentType::AddressBarDelay, t0 + 20000ULL);
    m = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_EQ(m.post_delay_ms, 16u);
    EXPECT_EQ(m.gap_ms, 8u);
}

TEST_F(AdaptivePacingTest, SlowDecayTowardsFloor) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;

    // bump up delay first
    engine.onIncident(PacingGroup::TerminalUinput, IncidentType::PacingStarvation, t0);
    auto m = engine.metrics(PacingGroup::TerminalUinput);
    EXPECT_EQ(m.post_delay_ms, 16u); // 12 + 4
    EXPECT_EQ(m.gap_ms, 5u);         // 3 + 2

    // record baseline idle rtt (2ms) then elevated rtt (25ms) so conservative decay is used
    engine.recordRtt(PacingGroup::TerminalUinput, 2000ULL);
    engine.recordRtt(PacingGroup::TerminalUinput, 25000ULL);

    // simulate 19 successful transactions -> no decay yet
    for (int i = 0; i < 19; ++i) {
        engine.onTransactionSuccess(PacingGroup::TerminalUinput);
    }
    m = engine.metrics(PacingGroup::TerminalUinput);
    EXPECT_EQ(m.post_delay_ms, 16u);
    EXPECT_EQ(m.gap_ms, 5u);

    // 20th transaction -> 1ms decay
    engine.onTransactionSuccess(PacingGroup::TerminalUinput);
    m = engine.metrics(PacingGroup::TerminalUinput);
    EXPECT_EQ(m.post_delay_ms, 15u);
    EXPECT_EQ(m.gap_ms, 4u);

    // decay repeatedly towards floor, never drops below floor
    for (int i = 0; i < 20 * 20; ++i) {
        engine.onTransactionSuccess(PacingGroup::TerminalUinput);
    }
    m = engine.metrics(PacingGroup::TerminalUinput);
    EXPECT_EQ(m.post_delay_ms, 0u);
    EXPECT_EQ(m.gap_ms, 0u);
}

TEST_F(AdaptivePacingTest, CeilingClamp) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;

    // trigger starvation 20 times -> should be capped at ceiling (40ms, gap 20ms)
    for (int i = 0; i < 20; ++i) {
        engine.onIncident(PacingGroup::WebDraftJs, IncidentType::PacingStarvation, t0 + i * 10000ULL);
    }
    auto m = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_EQ(m.post_delay_ms, 40u);
    EXPECT_EQ(m.gap_ms, 20u);
}

TEST_F(AdaptivePacingTest, Classification) {
    EXPECT_EQ(AdaptivePacingEngine::classify("x-terminal-emulator", "", false), PacingGroup::TerminalUinput);
    EXPECT_EQ(AdaptivePacingEngine::classify("kitty", "", false), PacingGroup::TerminalUinput);
    EXPECT_EQ(AdaptivePacingEngine::classify("alacritty", "", false), PacingGroup::TerminalUinput);

    EXPECT_EQ(AdaptivePacingEngine::classify("google-chrome", "x.com", false), PacingGroup::WebDraftJs);
    EXPECT_EQ(AdaptivePacingEngine::classify("firefox", "twitter.com", false), PacingGroup::WebDraftJs);
    EXPECT_EQ(AdaptivePacingEngine::classify("brave", "tiktok.com", false), PacingGroup::WebDraftJs);

    EXPECT_EQ(AdaptivePacingEngine::classify("wps", "", false), PacingGroup::HeavyApp);
    EXPECT_EQ(AdaptivePacingEngine::classify("steam", "", false), PacingGroup::SteamCEF);
    EXPECT_EQ(AdaptivePacingEngine::classify("steamwebhelper", "", false), PacingGroup::SteamCEF);
    EXPECT_EQ(AdaptivePacingEngine::classify("idea.sh", "", false), PacingGroup::HeavyApp);

    EXPECT_EQ(AdaptivePacingEngine::classify("gedit", "", false), PacingGroup::Default);
    EXPECT_EQ(AdaptivePacingEngine::classify("electron-xterm", "clak_electron_xterm", false), PacingGroup::TerminalUinput);
}

TEST_F(AdaptivePacingTest, SubFrameMismatchIgnored) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;

    // sub-frame ipc latency (< 16ms) ignored
    engine.onIncident(PacingGroup::WebDraftJs, IncidentType::SurroundingMismatch, t0, 8000ULL);
    auto m = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_EQ(m.post_delay_ms, 16u);
    EXPECT_EQ(m.gap_ms, 8u);

    // intervals >= 16ms accounted for
    engine.onIncident(PacingGroup::WebDraftJs, IncidentType::SurroundingMismatch, t0 + 100000ULL, 20000ULL);
    m = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_EQ(m.post_delay_ms, 20u);
    EXPECT_EQ(m.gap_ms, 10u);
}

TEST_F(AdaptivePacingTest, EventLoopTimerDriftCompensation) {
    AdaptivePacingEngine engine;

    // drift < 5ms ignored
    engine.observeTimerDrift(PacingGroup::WebDraftJs, 1000000ULL, 1003000ULL);
    EXPECT_EQ(engine.driftCompensation(PacingGroup::WebDraftJs), 0u);

    // drift >= 5ms increases compensation
    engine.observeTimerDrift(PacingGroup::WebDraftJs, 1000000ULL, 1008000ULL);
    EXPECT_EQ(engine.driftCompensation(PacingGroup::WebDraftJs), 8u);
    auto pacing = engine.uinputPacing(PacingGroup::WebDraftJs);
    EXPECT_EQ(pacing.post_delay_ms, 24u);

    // drift capped at 15ms
    engine.observeTimerDrift(PacingGroup::WebDraftJs, 1000000ULL, 1030000ULL);
    EXPECT_EQ(engine.driftCompensation(PacingGroup::WebDraftJs), 15u);

    // success decays drift compensation
    engine.onTransactionSuccess(PacingGroup::WebDraftJs);
    EXPECT_EQ(engine.driftCompensation(PacingGroup::WebDraftJs), 14u);
}

TEST_F(AdaptivePacingTest, DynamicRttAutoPacing) {
    AdaptivePacingEngine engine;

    // fast rtt keeps default delay and zero commit settle window
    engine.recordRtt(PacingGroup::WebDraftJs, 8000ULL);
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).smoothed_rtt_ms, 8u);
    EXPECT_EQ(engine.commitCompensation(PacingGroup::WebDraftJs), 0u);

    // high rtt raises post delay and sets commit settle window
    for (int i = 0; i < 5; ++i) {
        engine.recordRtt(PacingGroup::WebDraftJs, 34000ULL);
    }
    auto m = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_GE(m.smoothed_rtt_ms, 25u);
    EXPECT_GE(m.post_delay_ms, 25u);
    EXPECT_GE(engine.commitCompensation(PacingGroup::WebDraftJs), 10u);
}

TEST_F(AdaptivePacingTest, CalculatePreDelayWithinPostCommitWindow) {
    AdaptivePacingEngine engine;
    uint64_t t_commit = 5000000ULL;

    EXPECT_EQ(engine.calculatePreDelay(PacingGroup::WebDraftJs, 0, t_commit), 0u);
    EXPECT_EQ(engine.calculatePreDelay(PacingGroup::WebDraftJs, t_commit, t_commit), 16u);
    EXPECT_EQ(engine.calculatePreDelay(PacingGroup::WebDraftJs, t_commit, t_commit + 15000ULL), 16u);
    EXPECT_EQ(engine.calculatePreDelay(PacingGroup::WebDraftJs, t_commit, t_commit + 40000ULL), 0u);

    // elevated rtt expands pre-delay buffer up to ceiling
    engine.recordRtt(PacingGroup::WebDraftJs, 60000ULL);
    EXPECT_EQ(engine.calculatePreDelay(PacingGroup::WebDraftJs, t_commit, t_commit), 30u);

    // terminal uinput always skips pre-delay to avoid scheduler jitter
    EXPECT_EQ(engine.calculatePreDelay(PacingGroup::TerminalUinput, t_commit, t_commit), 0u);
    EXPECT_EQ(engine.calculatePreDelay(PacingGroup::TerminalUinput, t_commit, t_commit + 15000ULL), 0u);
}

TEST_F(AdaptivePacingTest, ConfigureGroupZeroFloorAppliesImmediately) {
    AdaptivePacingEngine engine;
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 12u);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).gap_ms, 3u);

    engine.configureGroup(PacingGroup::TerminalUinput, 0, 0, 30, 10);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 0u);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).gap_ms, 0u);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).floor_post_ms, 0u);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).floor_gap_ms, 0u);

    engine.recordRtt(PacingGroup::TerminalUinput, 60000ULL);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 30u);
    engine.configureGroup(PacingGroup::TerminalUinput, 0, 0, 30, 10);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 30u);
}

TEST_F(AdaptivePacingTest, FastDecayWhenRttLow) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;
    // baseline idle rtt
    engine.recordRtt(PacingGroup::TerminalUinput, 2000ULL);
    // raise delay via starvation incidents
    engine.onIncident(PacingGroup::TerminalUinput, IncidentType::PacingStarvation, t0);
    engine.onIncident(PacingGroup::TerminalUinput, IncidentType::PacingStarvation, t0 + 10000ULL);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 20u);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).ssthresh_post_ms, 18u);

    // low rtt indicates clean idle ipc, above ssthresh allows fast decay
    engine.recordRtt(PacingGroup::TerminalUinput, 2000ULL);

    // 5 clean transactions should decay by 2ms down to ssthresh
    for (int i = 0; i < 5; ++i) {
        engine.onTransactionSuccess(PacingGroup::TerminalUinput);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 18u);

    // at ssthresh, fast decay halts and switches to conservative decay
    for (int i = 0; i < 5; ++i) {
        engine.onTransactionSuccess(PacingGroup::TerminalUinput);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 18u);
}

TEST_F(AdaptivePacingTest, ConservativeDecayWhenRttHigh) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;
    // record baseline idle rtt (2ms) across multiple samples
    for (int i = 0; i < 10; ++i) {
        engine.recordRtt(PacingGroup::TerminalUinput, 2000ULL);
    }
    engine.onIncident(PacingGroup::TerminalUinput, IncidentType::PacingStarvation, t0);
    engine.onIncident(PacingGroup::TerminalUinput, IncidentType::PacingStarvation, t0 + 10000ULL);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 20u);

    // high rtt (25ms) indicates ongoing system load
    engine.recordRtt(PacingGroup::TerminalUinput, 25000ULL);

    // 5 transactions must not decay under high rtt
    for (int i = 0; i < 5; ++i) {
        engine.onTransactionSuccess(PacingGroup::TerminalUinput);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 20u);

    // only after 20 clean transactions does it decay by 1ms
    for (int i = 0; i < 15; ++i) {
        engine.onTransactionSuccess(PacingGroup::TerminalUinput);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 19u);
}

TEST_F(AdaptivePacingTest, FastOutlierDoesNotPolluteP10Baseline) {
    AdaptivePacingEngine engine;
    // normal samples around 10ms
    for (int i = 0; i < 20; ++i) {
        engine.recordRtt(PacingGroup::TerminalUinput, 10000ULL);
    }
    // a single anomalously fast sample (100us = 0ms)
    engine.recordRtt(PacingGroup::TerminalUinput, 100ULL);

    // min_rtt_ms (p10) should still be 10ms, not 0ms
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).min_rtt_ms, 10u);
}

TEST_F(AdaptivePacingTest, ProlongedHighRttDoesNotInflateBaselineOrTriggerPrematureDecay) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;
    // initial idle baseline of 2ms
    for (int i = 0; i < 20; ++i) {
        engine.recordRtt(PacingGroup::TerminalUinput, 2000ULL);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).min_rtt_ms, 2u);

    // simulate a heavy load spike that triggers starvation
    engine.onIncident(PacingGroup::TerminalUinput, IncidentType::PacingStarvation, t0);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 16u);

    // simulate 100 transactions under prolonged high RTT (30ms) during a 5-minute build
    for (int i = 0; i < 100; ++i) {
        engine.recordRtt(PacingGroup::TerminalUinput, 30000ULL);
        engine.onTransactionSuccess(PacingGroup::TerminalUinput);
    }

    // asymmetric filter ensures baseline does NOT jump to 30ms
    EXPECT_LE(engine.metrics(PacingGroup::TerminalUinput).min_rtt_ms, 4u);

    // while under high RTT load, fast decay must NOT have triggered, preserving safe delay
    EXPECT_GT(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, engine.metrics(PacingGroup::TerminalUinput).floor_post_ms);
}

TEST_F(AdaptivePacingTest, SsthreshPreventsPrematureDecayAtHighDelay) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;
    for (int i = 0; i < 10; ++i) {
        engine.recordRtt(PacingGroup::WebDraftJs, 2000ULL);
    }
    // force delay up to 28ms via multiple incidents
    for (int i = 0; i < 3; ++i) {
        engine.onIncident(PacingGroup::WebDraftJs, IncidentType::PacingStarvation, t0 + i * 10000ULL);
    }
    // current delay is 28ms, ssthresh is 26ms
    auto m = engine.metrics(PacingGroup::WebDraftJs);
    EXPECT_EQ(m.post_delay_ms, 28u);
    EXPECT_EQ(m.ssthresh_post_ms, 26u);

    // fast decay drops delay from 28ms to 26ms in 5 words
    for (int i = 0; i < 5; ++i) {
        engine.onTransactionSuccess(PacingGroup::WebDraftJs);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).post_delay_ms, 26u);

    // in the next 14 words of brief idle, ssthresh holds delay at 26ms
    for (int i = 0; i < 14; ++i) {
        engine.onTransactionSuccess(PacingGroup::WebDraftJs);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).post_delay_ms, 26u);
}

TEST_F(AdaptivePacingTest, TcpStyleSsthreshDecayAndRelaxation) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;
    // baseline idle rtt (2ms)
    engine.recordRtt(PacingGroup::WebDraftJs, 2000ULL);

    // initial draftjs post delay is 16ms
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).post_delay_ms, 16u);

    // incident at 16ms establishes ssthresh at 18ms (16 + 2) and raises delay to 20ms
    engine.onIncident(PacingGroup::WebDraftJs, IncidentType::PacingStarvation, t0);
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).post_delay_ms, 20u);
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).ssthresh_post_ms, 18u);

    // fast decay above ssthresh: 5 clean words drop delay by 2ms to 18ms
    for (int i = 0; i < 5; ++i) {
        engine.onTransactionSuccess(PacingGroup::WebDraftJs);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).post_delay_ms, 18u);

    // at ssthresh, fast decay halts to prevent dropping into the danger zone
    for (int i = 0; i < 5; ++i) {
        engine.onTransactionSuccess(PacingGroup::WebDraftJs);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).post_delay_ms, 18u);

    // conservative decay: after 20 clean words total, decays 1ms and relaxes ssthresh
    for (int i = 0; i < 15; ++i) {
        engine.onTransactionSuccess(PacingGroup::WebDraftJs);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).post_delay_ms, 17u);
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).ssthresh_post_ms, 17u);

    // recurring incident at 17ms raises ssthresh to 19ms and delay to 21ms
    engine.onIncident(PacingGroup::WebDraftJs, IncidentType::PacingStarvation, t0 + 5000000ULL);
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).post_delay_ms, 21u);
    EXPECT_EQ(engine.metrics(PacingGroup::WebDraftJs).ssthresh_post_ms, 19u);
}

TEST_F(AdaptivePacingTest, SteamCefSmartPacingAndFastDecay) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;

    auto m = engine.metrics(PacingGroup::SteamCEF);
    EXPECT_EQ(m.post_delay_ms, 6u);
    EXPECT_EQ(m.floor_post_ms, 4u);
    EXPECT_EQ(m.ceiling_post_ms, 18u);
    EXPECT_EQ(m.gap_ms, 3u);

    // pre-delay for Steam is 0ms for instant backspace
    EXPECT_EQ(engine.calculatePreDelay(PacingGroup::SteamCEF, t0, t0 + 1000ULL), 0u);

    // incident causes small additive increase (+2ms)
    engine.onIncident(PacingGroup::SteamCEF, IncidentType::PacingStarvation, t0);
    m = engine.metrics(PacingGroup::SteamCEF);
    EXPECT_EQ(m.post_delay_ms, 8u);
    EXPECT_EQ(m.ssthresh_post_ms, 8u);

    // with healthy RTT (0-1ms), recordRtt steps delay down towards floor immediately
    engine.recordRtt(PacingGroup::SteamCEF, 1000ULL);
    m = engine.metrics(PacingGroup::SteamCEF);
    EXPECT_EQ(m.post_delay_ms, 7u);

    // clean transaction drops delay down towards floor
    engine.onTransactionSuccess(PacingGroup::SteamCEF);
    m = engine.metrics(PacingGroup::SteamCEF);
    EXPECT_EQ(m.post_delay_ms, 5u);

    // next clean transaction hits 4ms floor
    engine.onTransactionSuccess(PacingGroup::SteamCEF);
    m = engine.metrics(PacingGroup::SteamCEF);
    EXPECT_EQ(m.post_delay_ms, 4u);
}

TEST_F(AdaptivePacingTest, RealtimePacingAdaptsToTypingSpeedAcrossAllGroups) {
    AdaptivePacingEngine engine;
    uint64_t t0 = 1000000ULL;

    // bump up delay for Terminal and Default
    engine.onIncident(PacingGroup::TerminalUinput, IncidentType::PacingStarvation, t0);
    engine.onIncident(PacingGroup::Default, IncidentType::PacingStarvation, t0);
    EXPECT_EQ(engine.metrics(PacingGroup::TerminalUinput).post_delay_ms, 16u);
    EXPECT_EQ(engine.metrics(PacingGroup::Default).post_delay_ms, 12u);

    // when user types fast (interval = 60ms), uinputPacing scales down delay in real-time
    auto pacing_term = engine.uinputPacing(PacingGroup::TerminalUinput, 60000ULL);
    EXPECT_LE(pacing_term.post_delay_ms, 8u);

    auto pacing_default = engine.uinputPacing(PacingGroup::Default, 60000ULL);
    EXPECT_LE(pacing_default.post_delay_ms, 8u);

    // during fast typing with low RTT, recordRtt converges towards floor immediately
    engine.recordRtt(PacingGroup::Default, 2000ULL, 60000ULL);
    EXPECT_LT(engine.metrics(PacingGroup::Default).post_delay_ms, 12u);

    engine.onTransactionSuccess(PacingGroup::Default);
    EXPECT_LE(engine.metrics(PacingGroup::Default).post_delay_ms, 8u);
}

TEST(SimpleBackoffModeTest, SimpleBackoffModeUsesFixed13WithBackoffAndDecay) {
    setenv("CLAK_SIMPLE_BACKOFF", "1", 1);
    AdaptivePacingEngine engine;

    for (auto grp : {PacingGroup::WebDraftJs, PacingGroup::TerminalUinput, PacingGroup::HeavyApp, PacingGroup::Default}) {
        auto m = engine.metrics(grp);
        EXPECT_EQ(m.post_delay_ms, 13u);
        EXPECT_EQ(m.gap_ms, 2u);
        EXPECT_EQ(m.floor_post_ms, 13u);
        EXPECT_EQ(m.ceiling_post_ms, 30u);
        EXPECT_EQ(engine.calculatePreDelay(grp, 1000000ULL, 1010000ULL), 13u);
    }

    // incident jumps to 30ms / 4ms
    engine.onIncident(PacingGroup::Default, IncidentType::PacingStarvation, 1000000ULL);
    EXPECT_EQ(engine.metrics(PacingGroup::Default).post_delay_ms, 30u);
    EXPECT_EQ(engine.metrics(PacingGroup::Default).gap_ms, 4u);
    EXPECT_EQ(engine.calculatePreDelay(PacingGroup::Default, 1000000ULL, 1010000ULL), 30u);

    // 20 clean words decay by 1ms
    for (int i = 0; i < 20; ++i) {
        engine.onTransactionSuccess(PacingGroup::Default);
    }
    EXPECT_EQ(engine.metrics(PacingGroup::Default).post_delay_ms, 29u);
    EXPECT_EQ(engine.metrics(PacingGroup::Default).gap_ms, 3u);
    unsetenv("CLAK_SIMPLE_BACKOFF");
}

TEST_F(AdaptivePacingTest, BurstDeadlineIncludesRequestedDelaysAndRespectsCap) {
    AdaptivePacingEngine engine;
    const auto group = PacingGroup::Claude;
    EXPECT_EQ(engine.beginBurst(group, 5, 8, 16, 3, 500, 1000000), 2u);
    EXPECT_EQ(engine.burstTimeout(1000000), 285000u);
    EXPECT_EQ(engine.burstTimeout(250000), 250000u);
    for (auto t : {1009000, 1012500, 1016000, 1019500}) engine.observeDeletionEcho(group, t);
    EXPECT_EQ(engine.beginBurst(group, 2, 0, 16, 0, 0, 1200000), 4u);
    EXPECT_EQ(engine.burstTimeout(1000000), 136000u);
}

TEST_F(AdaptivePacingTest, SlowEchoLimitsOutstandingKeysOnlyInItsGroup) {
    AdaptivePacingEngine engine;
    const auto group = PacingGroup::GoogleDocs;
    engine.beginBurst(group, 3, 0, 16, 3, 0, 1000000);
    engine.observeDeletionEcho(group, 1002000);
    engine.observeDeletionEcho(group, 1103000);
    EXPECT_EQ(engine.beginBurst(group, 2, 0, 16, 0, 0, 1200000), 1u);
    EXPECT_EQ(engine.burstTimeout(1000000), 316000u);
    EXPECT_EQ(engine.beginBurst(PacingGroup::Claude, 2, 0, 16, 0, 0, 1300000), 2u);
    EXPECT_EQ(engine.burstTimeout(1000000), 266000u);
}

TEST_F(AdaptivePacingTest, TimeoutBacksOffUntilSuccessfulAckAndDisabledKeepsFixedTimeout) {
    AdaptivePacingEngine engine;
    const auto group = PacingGroup::Default;
    for (int i = 0; i < 5; ++i) engine.onIncident(group, IncidentType::PacingStarvation, 1000000+i);
    EXPECT_EQ(engine.beginBurst(group, 2, 0, 8, 0, 0, 2000000), 1u);
    EXPECT_EQ(engine.burstTimeout(1000000), 1000000u);
    for (int i = 0; i < 3; ++i) engine.observeAck(group, 1000, 3000000+i);
    EXPECT_EQ(engine.beginBurst(group, 2, 0, 8, 0, 0, 4000000), 2u);
    EXPECT_EQ(engine.burstTimeout(1000000), 258000u);
    engine.setEnabled(false);
    EXPECT_EQ(engine.beginBurst(group, 2, 0, 8, 0, 0, 5000000), 0u);
    EXPECT_EQ(engine.burstTimeout(1000000), 1000000u);
}

TEST(EchoWindowTest, SentinelNeedsAllEchoesAndExtraBackspacesAreNotAcknowledged) {
    using namespace std::chrono_literals;
    clak::uinput::EchoWindow window(4);
    EXPECT_FALSE(window.acknowledge());
    ASSERT_TRUE(window.waitForSlot(0, false));
    ASSERT_TRUE(window.waitForSlot(1, false));
    ASSERT_TRUE(window.acknowledge());
    auto ready = std::async(std::launch::async, [&] { return window.waitForSlot(2, true); });
    EXPECT_EQ(ready.wait_for(10ms), std::future_status::timeout);
    ASSERT_TRUE(window.acknowledge());
    EXPECT_TRUE(ready.get());
    EXPECT_TRUE(window.acknowledge());
    EXPECT_FALSE(window.acknowledge());
}

TEST(EchoWindowTest, CongestionBlocksOnlyWorkerAndCancellationReleasesIt) {
    using namespace std::chrono_literals;
    clak::uinput::EchoWindow window(1);
    ASSERT_TRUE(window.waitForSlot(0, false));
    auto second = std::async(std::launch::async, [&] { return window.waitForSlot(1, false); });
    EXPECT_EQ(second.wait_for(10ms), std::future_status::timeout);
    window.acknowledge();
    ASSERT_TRUE(second.get());
    auto last = std::async(std::launch::async, [&] { return window.waitForSlot(2, true); });
    window.cancel();
    EXPECT_FALSE(last.get());
    EXPECT_FALSE(window.acknowledge());
}

namespace {
constexpr auto web = PacingGroup::WebDraftJs;

clak::apps::UinputPacing confirmEdit(AdaptivePacingEngine& engine, uint64_t now, bool multi = false) {
    engine.editorPacing(web, "xin an", 6, now);
    engine.expectEdit("xin an", 6, multi ? 2 : 1, multi ? "ẩn" : "m", now);
    engine.beginBurst(web, multi ? 3 : 2, 0, 15, 12, 0, now);
    engine.observeDeletionEcho(web, now + 1000);
    if (multi) engine.observeDeletionEcho(web, now + 13000);
    engine.observeAck(web, 700, now + 30000);
    return engine.editorPacing(web, multi ? "xin ẩn" : "xin am", 6, now + 40000);
}
}

TEST_F(AdaptivePacingTest, OnlyVerifiedEditsCanLowerConfiguredStartingValues) {
    AdaptivePacingEngine engine;
    engine.setCustomMode(true);
    engine.configureGroup(web, 15, 12, 21, 12);
    for (int i = 0; i < 30; ++i) engine.observeAck(web, 500, 1000 + i);
    EXPECT_EQ(engine.editorPacing(web, "a", 1, 2000).post_delay_ms, 15u);
    EXPECT_EQ(confirmEdit(engine, 100000).post_delay_ms, 15u);
    const auto second = confirmEdit(engine, 200000);
    EXPECT_EQ(second.post_delay_ms, 14u);
    EXPECT_EQ(second.gap_ms, 12u);
    EXPECT_EQ(engine.calculatePreDelay(web, 235000, 240000), 0u);
    for (int i = 3; i < 36; ++i) confirmEdit(engine, i * 100000, true);
    const auto warm = engine.editorPacing(web, "a", 1, 3600000);
    EXPECT_EQ(warm.post_delay_ms, 8u);
    EXPECT_EQ(warm.gap_ms, 6u);
    EXPECT_EQ(engine.metrics(web).floor_post_ms, 15u);
    EXPECT_EQ(engine.editorPacing(web, "a", 1, 6000000).post_delay_ms, 15u);
}

TEST_F(AdaptivePacingTest, StaleTextIsInconclusiveButMissedDeletionBacksOffImmediately) {
    AdaptivePacingEngine engine;
    engine.configureGroup(web, 15, 12, 21, 12);
    confirmEdit(engine, 100000, true);
    confirmEdit(engine, 200000, true);
    engine.expectEdit("xin an", 6, 2, "ẩn", 300000);
    EXPECT_EQ(engine.editorPacing(web, "xin an", 6, 320000).post_delay_ms, 15u);
    EXPECT_EQ(engine.verifiedEdits(), 0u);
    engine.expectEdit("xin an", 6, 2, "ẩn", 400000);
    EXPECT_EQ(engine.editorPacing(web, "xin anẩn", 8, 450000).post_delay_ms, 19u);
    EXPECT_EQ(engine.verifiedEdits(), 0u);
    confirmEdit(engine, 500000);
    EXPECT_EQ(engine.verifiedEdits(), 0u);
}

TEST_F(AdaptivePacingTest, UnreliableDeliveryContextChangeAndFixedSettingsDiscardFeedback) {
    AdaptivePacingEngine engine;
    engine.configureGroup(web, 15, 12, 21, 12);
    confirmEdit(engine, 100000);
    confirmEdit(engine, 200000);
    engine.editorPacing(PacingGroup::HeavyApp, "xin am", 6, 245000);
    EXPECT_EQ(engine.verifiedEdits(), 0u);
    confirmEdit(engine, 300000);
    confirmEdit(engine, 400000);
    engine.beginBurst(web, 2, 0, 15, 12, 0, 500000);
    engine.observeDeletionEcho(web, 560000);
    EXPECT_EQ(engine.editorPacing(web, "xin am", 6, 570000).post_delay_ms, 15u);
    engine.setEnabled(false);
    EXPECT_EQ(confirmEdit(engine, 600000).post_delay_ms, 15u);
    EXPECT_EQ(engine.verifiedEdits(), 0u);
}

TEST_F(AdaptivePacingTest, InvalidPredictionsAndPinnedTimingNeverEnableReducedDelay) {
    AdaptivePacingEngine engine;
    engine.configureGroup(web, 15, 12, 21, 12);
    confirmEdit(engine, 100000);
    confirmEdit(engine, 200000);
    engine.expectEdit("a", 1, 2, "â", 300000);
    EXPECT_EQ(engine.verifiedEdits(), 0u);
    confirmEdit(engine, 400000);
    confirmEdit(engine, 500000);
    engine.expectEdit("a", 1, 1, "â b", 600000);
    EXPECT_EQ(engine.verifiedEdits(), 0u);
    confirmEdit(engine, 700000);
    confirmEdit(engine, 800000);
    setenv("CLAK_PINNED_GAP_MS", "12", 1);
    const auto result = engine.editorPacing(web, "xin am", 6, 900000);
    unsetenv("CLAK_PINNED_GAP_MS");
    EXPECT_EQ(result.post_delay_ms, 15u);
    EXPECT_EQ(engine.verifiedEdits(), 0u);
}
