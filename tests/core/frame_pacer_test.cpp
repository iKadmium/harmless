// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

#include "test.h"

#include <harmless/core/frame_pacer.h>

using harmless::FramePacer;

namespace {
constexpr std::uint64_t ms = 1'000'000;
}

TEST(frame_pacer_first_frame_does_not_wait)
{
    FramePacer pacer(100);
    CHECK(pacer.interval_ns() == 10 * ms);
    CHECK(pacer.wait_ns(5 * ms) == 0);
    CHECK(pacer.begin_frame(5 * ms) == 0);
}

TEST(frame_pacer_waits_out_the_interval)
{
    FramePacer pacer(100);
    pacer.begin_frame(1000 * ms);
    CHECK(pacer.wait_ns(1003 * ms) == 7 * ms);
    CHECK(pacer.wait_ns(1010 * ms) == 0);
    CHECK(pacer.begin_frame(1010 * ms) == 10 * ms);
}

TEST(frame_pacer_never_shortens_a_frame_to_catch_up)
{
    FramePacer pacer(100);
    std::uint64_t now = 0;
    pacer.begin_frame(now);
    // Work of varying length, with sleeps that overrun by half a millisecond.
    const std::uint64_t work[] = {3, 25, 1, 0, 12, 2, 9, 40, 1, 1};
    for (const auto w : work) {
        now += w * ms;
        if (const auto wait = pacer.wait_ns(now); wait > 0) {
            now += wait + ms / 2;
        }
        CHECK(pacer.begin_frame(now) >= 10 * ms);
    }
}

TEST(frame_pacer_rounds_so_the_cap_holds)
{
    FramePacer pacer(60);
    CHECK(pacer.interval_ns() == 16'666'667);
}

TEST(frame_pacer_without_cap_measures_only)
{
    FramePacer pacer;
    pacer.begin_frame(10);
    CHECK(pacer.wait_ns(11) == 0);
    CHECK(pacer.begin_frame(15) == 5);
}

TEST(frame_pacer_reset_hides_a_suspension)
{
    FramePacer pacer(100);
    pacer.begin_frame(0);
    pacer.reset();
    CHECK(pacer.wait_ns(60'000 * ms) == 0);
    CHECK(pacer.begin_frame(60'000 * ms) == 0);
    CHECK(pacer.begin_frame(60'010 * ms) == 10 * ms);
}
