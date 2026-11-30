#pragma once

// One rule for an encounter's boss whose hits do nothing right now
// (research/docs/REDUNDANCY_AUDIT.md B5). Six encounters had their own copy
// of it, each with its own flag, its own status()["refusing"] list and this
// comment: fullrun_sc_boss.cpp, fullrun_ice.cpp, fullrun_forest.cpp,
// fullrun_lab_hard.cpp, fullrun_jungle_boss.cpp, fullrun_dumb_boss.cpp. Each
// still says WHEN its boss takes hits (its own state machine); this says what
// that means and how it is reported.
//
// A boss refuses its hits while the guard applies (live hit points are
// published and the fight is not over) and either its state takes no hits
// (an intro, a cocoon, a rise, outside an attack window) or its stage's
// required damage is already dealt -- unless a hit now is what starts the
// next stage, which must land.
//
// While its hits do nothing, the boss is listed in status()["refusing"],
// which is never sent to clients: full_run.gd sets it on the objects as
// server-only meta, and retail_game.gd (_refusing) then holds the published
// HP, credits nothing, and sends the true value once when it ends. The
// original client keeps predicting hits, so they show (as in the live game)
// and the HP does not come back up at every hit. USER-REPORTED 2026-11-10:
// "damage seems to waver when killing enemies with a lot of health, as in it
// sometimes increases"; then, with such a boss published INVULNERABLE,
// "sometimes teh boss cant take dmg weirdly" and "The boss should still be
// able to get hit, but the boss will just. be on a timer".
// MEASURED 2026-11-10 (research/tools/wire/hp_rise_check.py, one client
// through a 60-120 ms proxy, 120 s, before the guards): HP rises per boss --
// efb_run 216, eff_run 229, eub_run 453 (950 on two clients; 80 % of the
// damage dealt was refused), sc_run 229 (540 on two), etl_run 34, est_run 591.
// An undeclared refusal is still caught by retail_game.gd _refused (a credit
// the encounter never took, re-armed after 500 ms).

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <cstdint>
#include <vector>

namespace fullrun {

struct BossGuard {
	bool refusing = false;

	// The stage's (phase's, window's) required damage is dealt. One tolerance
	// for every encounter: fullrun_dumb_boss.cpp and fullrun_lab_hard.cpp had
	// 1e-9; the others compared exactly, on whole numbers, which this keeps.
	static bool spent(double dealt, double required) {
		return dealt + 1e-9 >= required;
	}

	// active: the guard applies at all; damageable: the boss's state takes
	// hits; spent_now: its stage's required damage is dealt; advances: a hit
	// now starts the next stage (so it lands even though the stage is spent).
	void sync(bool active, bool damageable, bool spent_now, bool advances = false) {
		refusing = active && (!damageable || (spent_now && !advances));
	}

	// status()["refusing"]: these ids while the boss refuses, else none
	// (full_run.gd _apply_refusing).
	godot::Array list(const std::vector<int64_t> &ids) const {
		godot::Array out;
		if (refusing) {
			for (int64_t id : ids) {
				out.push_back(id);
			}
		}
		return out;
	}
};

} // namespace fullrun
