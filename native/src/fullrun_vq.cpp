// The normal Vanquished full run (vq_run), in C++. research/docs/VQ_RUN_2026-11-21.md
//
// USER-REQUESTED 2026-11-21 (via the coordinating session): "build each and
// every full non elite map, and add them into the simulator". Built from the
// friend's Windows map recordings of the normal (gdv 0) mission, zone `city`:
// two whole runs, every room a fresh first entry.
//
// The Elite run's kernel (fullrun_evq.cpp EvqRun: the same nine roles, the
// floors' AI, r4's mid and boss rooms for CityMission) in the normal flavor
// (fullrun_city.h):
//   - floors: the recorded normal rooms only, two per role
//     (game/data/world/vq_run/retail-floors.json.gz, written by
//     research/tools/vq_retail/export_vq_floors.py), drawn by the run's seed;
//   - stats: every hostile's and shot's hitpoints / damage / hitboxdamage /
//     armor / lifetime as the normal server sent them (MEASURED,
//     game/data/world/vq_run/normal-stats.json.gz `species`; `inferred` the
//     three it never showed) over everything the floors' AI creates;
//   - speeds: the straight shots' normal speeds (MEASURED `speeds`);
//   - no sand worm: the normal rooms' worm head never surfaces (MEASURED);
//   - the mid and boss: r4's rooms (MEASURED identical to the recorded normal
//     ones) with the recorded rooms' own props; the game runs their fights
//     with CityMission and the normal rules (full_run.gd, city.gd
//     `normal_rules`: normal-stats `encounter_rules`).

#include "fullrun_city.h"
#include "fullrun_py.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

using namespace godot;

namespace fullrun {
namespace {

const char *const STATS_PATH = "res://data/world/vq_run/normal-stats.json.gz";

Dictionary load_stats() {
	if (!FileAccess::file_exists(STATS_PATH)) return Dictionary();
	PackedByteArray raw = FileAccess::get_file_as_bytes(STATS_PATH).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
	std::string why;
	Variant out = py::json_loads(raw, &why);
	return why.empty() && out.get_type() == Variant::DICTIONARY ? Dictionary(out) : Dictionary();
}

CityFlavor vq_flavor() {
	CityFlavor flavor;
	flavor.map = "vq_run";
	flavor.title = "Vanquished";
	flavor.floors = "res://data/world/vq_run/retail-floors.json.gz";
	Dictionary table = load_stats();
	Dictionary species = table.get("species", Dictionary());
	Dictionary stats = species.duplicate(true);
	// the few the recordings never showed (INFERRED), under the measured ones
	Dictionary inferred = table.get("inferred", Dictionary());
	Array vids = inferred.keys();
	for (int64_t i = 0; i < vids.size(); i++) {
		Dictionary row = Dictionary(stats.get(vids[i], Dictionary())).duplicate(true);
		Dictionary guess = inferred[vids[i]];
		Array keys = guess.keys();
		for (int64_t j = 0; j < keys.size(); j++)
			if (!row.has(keys[j])) row[keys[j]] = guess[keys[j]];
		stats[vids[i]] = row;
	}
	flavor.stats = stats;
	flavor.speeds = Dictionary(table.get("speeds", Dictionary())).duplicate(true);
	// USER-REPORTED 2026-11-22 (via the coordinating session): "Regular vq is
	// not supposed to have the worwms that come out of the ground". MEASURED:
	// each normal room has one city.whead and no city.wbody, and in all 18
	// recorded rooms it never moves or changes (no move / prop event, still in
	// every frame); the mid has none. It stays where it was recorded.
	flavor.worm = false;
	return flavor;
}

class VqRun : public Run {
	std::unique_ptr<Run> run;

public:
	explicit VqRun(int64_t seed) : run(make_city_run(seed, vq_flavor())) {}
	Worker *retail_worker() override { return run->retail_worker(); }
	Dictionary init_generation() override { return run->init_generation(); }
	Dictionary generate_room(const String &role) override { return run->generate_room(role); }
	Dictionary activate(const String &role) override { return run->activate(role); }
	Dictionary step(const Dictionary &command) override { return run->step(command); }
	Dictionary sync(const Dictionary &command) override { return run->sync(command); }
};

} // namespace

FULLRUN_REGISTER("vq_run", VqRun, true)

} // namespace fullrun
