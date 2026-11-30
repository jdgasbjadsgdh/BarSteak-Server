#include "sc_arena_phase.h"

#include <algorithm>
#include <cmath>

namespace sc_arena {
namespace {

// MEASURED (SC_BOSS_MEASURED.md, section 4; three independent markers).
constexpr std::array<double, 6> boundaries{30, 105, 185, 270, 360, 385};
// COMMUNITY HP and squid caps. All nine public runs paid each stage's
// damage almost immediately, so those recordings measure the timers.
constexpr std::array<int, 5> normal_hp{5000, 15000, 20000, 25000, 50000};
constexpr std::array<int, 5> normal_cap{9, 15, 21, 27, 33};

} // namespace

void PhaseClock::advance_time(double dt) {
	elapsed += dt;
}

int PhaseClock::hp_for(int value) const {
	const int hp = normal_hp[std::clamp(value, 1, 5) - 1];
	// USER-DEFINED Elite fight: phase HP x1.5, timers shared with normal.
	return elite ? hp * 3 / 2 : hp;
}

int PhaseClock::squid_cap() const {
	if (finished()) return 0;
	const int cap = normal_cap[std::max(phase, 1) - 1];
	// USER-REQUESTED 2026-11-11: Elite allows 25% more squids, rounded.
	return elite ? int(std::lround(cap * 1.25)) : cap;
}

int PhaseClock::final_squid_limit() const {
	// r4 phase 5 stops summoning at 8 living squids.
	return elite ? 10 : 8;
}

bool PhaseClock::ready() const {
	return phase > 0 && !finished() && timer_expired && damage_done >= hp_for(phase);
}

void PhaseClock::next() {
	++phase;
	damage_done = 0;
	timer_expired = false;
}

PhaseClock::Change PhaseClock::check_clock() {
	if (finished() || elapsed < boundaries[phase]) return {};
	if (phase == 0) {
		next();
		return {false, true};
	}
	timer_expired = true;
	return {ready(), false};
}

PhaseClock::Change PhaseClock::hit(int64_t dealt) {
	if (phase < 1) return {};
	damage_done += dealt;
	// COMMUNITY: the first hit after both conditions have been met
	// advances the phase. The timer event alone only announces readiness.
	if (!ready()) return {};
	next();
	return {true, true};
}

} // namespace sc_arena
