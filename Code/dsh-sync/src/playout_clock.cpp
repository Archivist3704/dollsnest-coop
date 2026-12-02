#include "dsh/sync/playout_clock.h"

#include <algorithm>

namespace dsh::sync {
namespace {

std::int64_t to_i64(std::uint64_t v) { return static_cast<std::int64_t>(v); }

std::uint64_t clamp_u64(std::int64_t v) { return v > 0 ? static_cast<std::uint64_t>(v) : 0; }

}

void PlayoutClock::note_sample(std::uint64_t stampMs, std::uint64_t arrivalMs) {
    ++stats_.samples;

    const std::int64_t delta = to_i64(arrivalMs) - to_i64(stampMs);

    if (!haveSample_) {
        haveSample_ = true;
        anchorMs_ = delta;
        anchorTargetMs_ = delta;
        newestStampMs_ = stampMs;
        delayMs_ = config_.delayFloorMs;
        deltas_.push_back(delta);
        stats_.newestStampMs = stampMs;
        return;
    }

    const bool newest = stampMs >= newestStampMs_;
    if (newest) {
        newestStampMs_ = stampMs;
        stats_.newestStampMs = newestStampMs_;
    }

    if (newest && delta - anchorMs_ > to_i64(delayMs_ + config_.rebaseGapMs)) {

        anchorMs_ = delta;
        anchorTargetMs_ = delta;
        deltas_.clear();
        deltas_.push_back(delta);
        ++stats_.rebases;
        return;
    }

    deltas_.push_back(delta);
    while (deltas_.size() > config_.anchorWindow) deltas_.pop_front();

    const std::int64_t windowMin = *std::min_element(deltas_.begin(), deltas_.end());
    if (windowMin < anchorTargetMs_) anchorTargetMs_ = windowMin;
}

PlayoutClock::Frame PlayoutClock::frame(std::uint64_t nowMs) {
    Frame out;
    if (!haveSample_) return out;

    ++stats_.frames;

    const bool refilled = stats_.samples != lastSampleCount_;
    if (refilled) lastSampleCount_ = stats_.samples;

    if (anchorTargetMs_ < anchorMs_) {
        const std::int64_t gap = anchorMs_ - anchorTargetMs_;
        if (gap > to_i64(config_.rebaseGapMs)) {
            anchorMs_ = anchorTargetMs_;
            ++stats_.anchorJumps;
        } else {
            const std::int64_t step = std::min<std::int64_t>(gap, config_.anchorStepPerFrameMs);
            anchorMs_ -= step;
            ++stats_.anchorSteps;
        }
    }

    const std::int64_t nowStamp = to_i64(nowMs) - anchorMs_;
    const std::int64_t newest = to_i64(newestStampMs_);

    std::int64_t render = nowStamp - to_i64(delayMs_);
    bool held = false;
    if (render > newest) {
        render = newest;
        held = true;
    }

    if (!seeded_) {
        seeded_ = true;
        renderMs_ = clamp_u64(render);
        cleanSinceMs_ = nowMs;
    } else if (render > to_i64(renderMs_)) {
        renderMs_ = clamp_u64(render);
    }

    if (held) {
        ++stats_.holds;
        if (!holding_) {
            holding_ = true;
            ++stats_.holdEpisodes;
            holdStartMs_ = nowMs;
            cleanSinceMs_ = nowMs;
        }
    } else if (holding_ && refilled) {

        holding_ = false;
        cleanSinceMs_ = nowMs;
        const std::uint64_t heldForMs = nowMs > holdStartMs_ ? nowMs - holdStartMs_ : 0;
        if (heldForMs <= config_.shortHoldMs) {

            ++stats_.stutters;
            if (delayMs_ < config_.delayCeilingMs) {
                delayMs_ = std::min(config_.delayCeilingMs, delayMs_ + config_.delayRaiseMs);
                ++stats_.raises;
            }
        } else {

            ++stats_.pauses;
        }
    }

    if (!holding_ && delayMs_ > config_.delayFloorMs && nowMs - cleanSinceMs_ >= config_.cleanWindowMs) {
        const std::uint64_t drop = std::min(config_.delayDecayMs, delayMs_ - config_.delayFloorMs);
        delayMs_ -= drop;
        ++stats_.decays;
        cleanSinceMs_ = nowMs;
    }

    const std::int64_t renderFinal = to_i64(renderMs_);
    const double drawn = static_cast<double>(nowStamp - renderFinal);
    const double depth = static_cast<double>(newest - renderFinal);

    out.renderMs = renderMs_;
    out.nowMs = clamp_u64(nowStamp);
    out.have = true;
    out.held = held;
    out.drawnDelayMs = drawn;
    out.depthMs = depth;

    stats_.drawnNowMs = drawn;
    stats_.depthNowMs = depth;
    if (stats_.drawnSamples == 0 || drawn < stats_.drawnMinMs) stats_.drawnMinMs = drawn;
    if (stats_.drawnSamples == 0 || drawn > stats_.drawnMaxMs) stats_.drawnMaxMs = drawn;
    stats_.drawnTotalMs += drawn;
    ++stats_.drawnSamples;

    return out;
}

void PlayoutClock::reset_window() {
    stats_.holds = 0;
    stats_.holdEpisodes = 0;
    stats_.stutters = 0;
    stats_.pauses = 0;
    stats_.raises = 0;
    stats_.decays = 0;
    stats_.rebases = 0;
    stats_.anchorSteps = 0;
    stats_.anchorJumps = 0;
    stats_.drawnSamples = 0;
    stats_.drawnMinMs = 0.0;
    stats_.drawnMaxMs = 0.0;
    stats_.drawnTotalMs = 0.0;
}

void PlayoutClock::reset() {
    haveSample_ = false;
    anchorMs_ = 0;
    anchorTargetMs_ = 0;
    newestStampMs_ = 0;
    deltas_.clear();
    delayMs_ = config_.delayFloorMs;
    renderMs_ = 0;
    seeded_ = false;
    holding_ = false;
    holdStartMs_ = 0;
    lastSampleCount_ = 0;
    cleanSinceMs_ = 0;
    stats_ = Stats{};
}

}
