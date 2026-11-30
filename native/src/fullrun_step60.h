#pragma once

#include <algorithm>
#include <cmath>

// A full run's kernel step at a 20 Hz world tick (retail_game.gd
// _host_world_hz: a room host steps its rooms every 50 ms) against the 60 Hz
// world it was written and verified at (tools/full_run_native_verify.gd
// replays 1/60 s steps). Where a result depends on the step's size rather than
// on the time passed (an integration, a landing tested at the step's end, a
// timer re-armed from the step that saw it due), these keep a 50 ms step to
// what three 1/60 s steps did. At dt <= 1/60 every one of them is the step
// unchanged, so a 60 Hz world's replies stay identical.
// research/docs/NET_SMOOTHNESS.md (20 Hz world), elite-hub-20hz notes.
namespace fullrun {
namespace step60 {

constexpr double STEP = 1.0 / 60.0;

// How many 1/60 s steps `dt` is: 1 at 60 Hz, 3 at 20 Hz.
inline int count(double dt) {
	if (!(dt > STEP + 1e-9)) {
		return 1;
	}
	return std::max(1, (int)std::ceil(dt / STEP - 1e-6));
}

// How much of a step of `dt` lay past the 60 Hz frame that first saw
// `value >= limit` (value counted up with the time, as `at` or a phase's
// clock): 0 at 60 Hz; 0, 1/60 or 2/60 s in a 50 ms step. A timer re-armed
// from the step that saw it due re-arms from that frame instead
// (`next = at - over(...) + period`), so its period is the 60 Hz world's,
// not rounded up to whole 50 ms steps.
inline double over(double value, double limit, double dt) {
	int n = count(dt);
	double sub = dt / n;
	int k = 0;
	while (k + 1 < n && value - sub * (k + 1) >= limit) {
		++k;
	}
	return sub * k;
}

} // namespace step60
} // namespace fullrun
