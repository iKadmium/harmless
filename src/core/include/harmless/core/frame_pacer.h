// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#pragma once

#include <cstdint>

namespace harmless {

// Keeps frames at least a minimum time apart.
//
// Retail simulation code misbehaves above 100 fps, and NOLF1's server steps
// by at least 10 ms (porting-hazards.md, "Timing"). It is single short frames
// that do the harm, so a late frame is never made up for by shortening the
// next: the average ends up at or a little under the cap.
//
// Uses whatever clock the caller does, so it can be tested without waiting:
//     sleep(pacer.wait_ns(now()));
//     const auto elapsed = pacer.begin_frame(now());
class FramePacer {
public:
    // 0 means no cap.
    explicit FramePacer(double max_fps = 0) { set_max_fps(max_fps); }

    void set_max_fps(double max_fps)
    {
        // Rounded up, so that the cap is never exceeded.
        interval_ = max_fps > 0 ? static_cast<std::uint64_t>(1e9 / max_fps + 0.999) : 0;
    }

    std::uint64_t interval_ns() const { return interval_; }

    // How long to sleep before the next frame may begin.
    std::uint64_t wait_ns(std::uint64_t now) const
    {
        if (!started_ || now < last_) {
            return 0;
        }
        const std::uint64_t elapsed = now - last_;
        return elapsed < interval_ ? interval_ - elapsed : 0;
    }

    // Call as each frame begins. Returns the time since the last one began,
    // or 0 for the first frame and the first after reset().
    std::uint64_t begin_frame(std::uint64_t now)
    {
        const std::uint64_t elapsed = started_ && now > last_ ? now - last_ : 0;
        last_ = now;
        started_ = true;
        return elapsed;
    }

    // Call after a suspension, so that the gap is not seen as one long frame.
    void reset() { started_ = false; }

private:
    std::uint64_t interval_ = 0;
    std::uint64_t last_ = 0;
    bool started_ = false;
};

} // namespace harmless
