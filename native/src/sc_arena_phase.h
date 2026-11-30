#pragma once

#include <array>
#include <cstdint>

// SCFight's phase gate in the Godot arenas (sc and sc_boss_elite).
// This runs on the same simulation clock as the formations and projectiles.
namespace sc_arena {

class PhaseClock {
public:
	struct Change {
		bool ready = false;
		bool advanced = false;
	};

	explicit PhaseClock(bool elite) : elite(elite) {}

	// SCFight._step_slice advances the clock before pending actions and
	// movement, then checks the gate after movement and before new summons.
	void advance_time(double dt);
	Change check_clock();
	Change hit(int64_t dealt);

	int number() const { return phase; }
	double seconds() const { return elapsed; }
	int64_t damage() const { return damage_done; }
	bool timer_out() const { return timer_expired; }
	bool finished() const { return phase > 5; }
	int hp_for(int value) const;
	int squid_cap() const;
	int final_squid_limit() const;

private:
	bool ready() const;
	void next();

	bool elite;
	double elapsed = 0;
	int phase = 0;
	int64_t damage_done = 0;
	bool timer_expired = false;
};

} // namespace sc_arena
