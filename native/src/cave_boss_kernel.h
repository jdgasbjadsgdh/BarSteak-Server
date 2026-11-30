#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <array>
#include <cstdint>
#include <random>
#include <vector>

// The cave boss encounter's insects in flight (game/scripts/missions/
// cave_boss.gd, Controller._fly) in native code (USER-STATED 2026-10-26:
// "Port everything. Like I said."). MEASURED in the EFC boss floor: 15
// insects at 33-60 us each, 0.5-0.9 ms a step -- most of its controller.
// The rows stay the controller's dictionaries, written as the GDScript
// writes them (doubles, new arrays); the dart event is the GDScript's.
class CaveBossKernel : public godot::RefCounted {
	GDCLASS(CaveBossKernel, godot::RefCounted)

	std::vector<std::array<double, 4>> solids;
	// the fly releases' own draws (seed), apart from the controller's
	std::mt19937_64 gen{ 0xCAFE };
	double uniform(double lo, double hi);

protected:
	static void _bind_methods();

public:
	// CaveBossMission.solids, once (they never change in a fight).
	void set_solids(const godot::Array &list);
	// Controller._fly on `row`; true when it darts at a target (emit
	// "insect_dart").
	bool fly(godot::Dictionary row, double dt, double time, const godot::Dictionary &players,
			const godot::Dictionary &r) const;

	// The boss's fly releases as the original server makes them (MEASURED in
	// 24 recorded boss fights, research/docs/EFC_BOSS_FLIES_2026-11-13.md).
	// USER-REPORTED (2026-11-13, via the main session): "efc should release
	// flies everytime the worm retreats". Positions in the controller's px
	// (256 mp), delays in seconds.
	void seed(int64_t value);
	// The body's sink back into its pit after rise `rise` (1-based): it roars
	// 1-6 times, each roar spitting two flies upward out of the pit.
	// [{at: delay after the sink ends, flies: [[x, y], [x, y]]}, ...]
	godot::Array sink_release(int64_t rise);
	// Whether one claw releases its fly, and when: `kind` "entry" (it has
	// come in for round `number`; the delay counts from its arrival), "fast"
	// (fast rise `number`) or "final" (the last rise; both from the rise's
	// start). The delay in seconds, or -1 for none.
	double claw_release(const godot::String &kind, int64_t number);
};
