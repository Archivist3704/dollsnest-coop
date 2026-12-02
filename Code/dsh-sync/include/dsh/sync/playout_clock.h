#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>

namespace dsh::sync {

class PlayoutClock {
public:
    struct Config {
        std::uint64_t delayFloorMs = 500;
        std::uint64_t delayCeilingMs = 1000;
        std::uint64_t delayRaiseMs = 50;
        std::uint64_t delayDecayMs = 20;
        std::uint64_t cleanWindowMs = 10000;
        std::uint64_t shortHoldMs = 200;
        std::uint64_t rebaseGapMs = 250;
        std::int64_t  anchorStepPerFrameMs = 2;
        std::size_t   anchorWindow = 64;
    };

    struct Frame {
        std::uint64_t renderMs = 0;
        std::uint64_t nowMs = 0;
        bool          have = false;
        bool          held = false;
        double        drawnDelayMs = 0.0;
        double        depthMs = 0.0;
    };

    struct Stats {
        std::uint64_t samples = 0;
        std::uint64_t frames = 0;
        std::uint64_t holds = 0;
        std::uint64_t holdEpisodes = 0;
        std::uint64_t stutters = 0;
        std::uint64_t pauses = 0;
        std::uint64_t raises = 0;
        std::uint64_t decays = 0;
        std::uint64_t rebases = 0;
        std::uint64_t anchorSteps = 0;
        std::uint64_t anchorJumps = 0;
        std::uint64_t drawnSamples = 0;
        double        drawnNowMs = 0.0;
        double        drawnMinMs = 0.0;
        double        drawnMaxMs = 0.0;
        double        drawnTotalMs = 0.0;
        double        depthNowMs = 0.0;
        std::uint64_t newestStampMs = 0;
    };

    explicit PlayoutClock(Config config = {}) : config_(config) {}

    void note_sample(std::uint64_t stampMs, std::uint64_t arrivalMs);

    [[nodiscard]] Frame frame(std::uint64_t nowMs);

    void reset();

    void reset_window();

    [[nodiscard]] bool          running() const noexcept { return haveSample_; }
    [[nodiscard]] std::uint64_t delayMs() const noexcept { return delayMs_; }
    [[nodiscard]] const Stats&  stats() const noexcept { return stats_; }

private:
    Config config_;

    bool          haveSample_ = false;
    std::int64_t  anchorMs_ = 0;
    std::int64_t  anchorTargetMs_ = 0;
    std::uint64_t newestStampMs_ = 0;

    std::deque<std::int64_t> deltas_;

    std::uint64_t delayMs_ = 500;
    std::uint64_t renderMs_ = 0;
    bool          seeded_ = false;
    bool          holding_ = false;
    std::uint64_t holdStartMs_ = 0;
    std::uint64_t lastSampleCount_ = 0;
    std::uint64_t cleanSinceMs_ = 0;

    Stats stats_{};
};

}
