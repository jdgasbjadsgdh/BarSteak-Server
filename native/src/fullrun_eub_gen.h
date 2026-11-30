#pragma once

// The Elite Undercity's rooms (localserver/maps/eub_run: scene.py EubRunPack,
// generator.py, route.py typed routes), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_run.h"

#include <vector>

namespace fullrun {

class Worker;

namespace eub {

// The normal Underground Base (ub_run, fullrun_ub.cpp) over these rooms:
// its own recorded floors only (never the reference's Elite rooms where it
// has one of its own), its own wave chamber rosters and route weights.
struct NormalRun {
	String floors; // its retail floors (export_ub_floors.py)
	String waves; // its wave chamber (dumb_normal_wave/waves.json's shape)
	std::vector<double> length_weights; // preboss lengths 8, 10, 12
	Dictionary wave_position_weights, mid_position_weights; // slots 3/5/7/9
	double extra_event_probability = .1;
};

// EubLevelRun's pack: the typed route planned for the run's seed
std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, int64_t seed, std::string *error);
std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, int64_t seed, std::string *error, const NormalRun &normal);
// the Elite Undercity's worker (its rooms' AI) over `pack` (fullrun_eub.cpp)
std::unique_ptr<Worker> make_worker(std::shared_ptr<Archive> archive, std::unique_ptr<Pack> pack, int64_t seed);
// EubRunPack.wave_rules
Dictionary wave_rules(Pack *pack);
// the game's own wave spawn regions (dumb_normal_wave scene.json), in game only
Dictionary wave_spawn_scene(Pack *pack);

} // namespace eub
} // namespace fullrun
