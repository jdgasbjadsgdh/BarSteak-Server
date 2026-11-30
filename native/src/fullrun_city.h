#pragma once

// The Vanquished runs' kernel (fullrun_evq.cpp EvqRun) for both difficulties:
// the Elite run (evq_run, research/docs/EVQ_RUN_2026-11-13.md) as it always was,
// and through a CityFlavor the normal one (vq_run, fullrun_vq.cpp,
// research/docs/VQ_RUN_2026-11-21.md): its own recorded floors, and the normal
// server's stats and shot speeds over everything the floors' AI creates.

#include "fullrun_kernel.h"

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <memory>
#include <string>

namespace fullrun {

struct CityFlavor {
	// the run's map id (its descriptor) and its name in errors
	std::string map = "evq_run";
	std::string title = "Elite Vanquished";
	// the recorded floors (export_floors.py / export_vq_floors.py); its
	// `encounters` (if any) are the mid's and boss's own world props
	godot::String floors = "res://data/world/evq_run/retail-floors.json.gz";
	// vid -> {hitpoints, damage, hitboxdamage, armor, lifetime}: written over
	// those props of every object the run creates (empty: the Elite's own)
	godot::Dictionary stats;
	// vid -> px/s: the speed of the shots it fires in a straight line
	godot::Dictionary speeds;
	// the sand worm surfaces from the lava (Elite: MEASURED 34 eruptions); the
	// normal Vanquished's never does (its rooms' one city.whead never moves)
	bool worm = true;
};

std::unique_ptr<Run> make_city_run(int64_t seed, const CityFlavor &flavor);

} // namespace fullrun
