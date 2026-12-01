// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <atomic>
#include <cstdint>

namespace bsx::overlay {
enum class FgState : unsigned { unknown, off, on };
inline const char* fg_name(FgState state) {
    return state == FgState::on ? "on" : state == FgState::off ? "off" : "unknown";
}
inline constexpr const char* fg_warning =
    "frame generation is on: overlay may flicker; turn it off to use the overlay";

// The configure hook publishes scalars only; it never takes the renderer lock
// or changes the caller's descriptor. A downstream mod can replace the request,
// so keep this evidence distinct from multiple successful presents per FRAME.
class FrameGeneration {
    std::atomic<uintptr_t> context_{0};
    std::atomic<FgState> request_{FgState::unknown};
    std::atomic<bool> rate_on_{false};
public:
    std::atomic<uint64_t> revision{0}, calls{0}, failures{0}, rejected{0};
    void bind(uintptr_t context) {
        if (context && context_.exchange(context) != context) {
            request_ = FgState::unknown; rate_on_ = false; ++revision;
        }
    }
    bool accepts(uintptr_t context) const { return context && context_.load() == context; }
    void configured(uintptr_t context, bool enabled, bool success) {
        if (!accepts(context)) return;
        ++calls;
        if (!success) { ++failures; return; }
        const auto state = enabled ? FgState::on : FgState::off;
        if (request_.exchange(state) != state) { rate_on_ = false; ++revision; }
    }
    void rate(bool multiple) { rate_on_ = multiple; }
    FgState request() const { return request_.load(); }
    FgState enabled() const { return rate_on_ ? FgState::on : request(); }
    const char* source() const {
        return rate_on_ ? (request() == FgState::on ? "configure-request+present-rate" : "present-rate") :
            request() == FgState::unknown ? "none" : "configure-request";
    }
    // No composition contract has been verified for the shipped provider.
    // Both choices draw normally. Presence of a DLL is deliberately not input.
    const char* path() const { return enabled() == FgState::on ? "standalone-warning" : "standalone"; }
};

// Called for the selected chain only, after a successful outer non-test Present.
// A completed window of at least 32 game FRAMEs limits boundary jitter. This is
// evidence, not a query of the game's setting; a 1:1 proxy can hide generated frames.
class PresentationRate {
    uint64_t first_frame_ = 0, presents_ = 0, revision_ = 0;
    bool started_ = false;
public:
    uint64_t sample_frames = 0, sample_presents = 0;
    void present(uint64_t frame, FrameGeneration& fg, bool eligible = true) {
        if (!eligible) return;
        const auto revision = fg.revision.load();
        if (!started_ || revision_ != revision) {
            first_frame_ = frame; presents_ = 0; revision_ = revision; started_ = true;
            sample_frames = sample_presents = 0; return;
        }
        ++presents_;
        if (frame - first_frame_ < 32) return;
        sample_frames = frame - first_frame_; sample_presents = presents_;
        // Require >= 1.5x outer presents per game FRAME so +/-1..2 async scheduling jitter doesn't flicker the warning.
        fg.rate(sample_presents * 2 >= sample_frames * 3);
        first_frame_ = frame; presents_ = 0;
    }
};
}
