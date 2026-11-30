// The normal Fire Forest's full run (ff_run), in C++.
//
// USER-REQUESTED 2026-11-21: "Give each map its own session. Use the data to
// carefully and at the best of your ability, finish etl full run, and build
// each and every full non elite map, and add them into the simulator once
// everything is done." The normal (gdv 0) Fire Forest, from the friend's
// Windows map-recorder sessions (24 rooms: three whole runs), as fb_run is the
// normal Frozen Blight's: research/docs/FF_RUN_2026-11-21.md.
//
// The Elite Fire Forest's run (fullrun_eff*.cpp, fullrun_forest.cpp) with:
// - its exploration rooms (entry, exploration1, rock_ascent, exploration3,
//   exploration5, approach): the friend's recorded normal rooms only, three a
//   role, one drawn per room seed (game/data/world/ff_run/retail-floors.json.gz,
//   research/tools/eff_retail/export_ff_floors.py), never generated;
// - every species' and shot's hitpoints / damage / hitboxdamage / armor (and a
//   shot's lifetime) as the normal server sent them (MEASURED,
//   game/data/world/ff_run/normal-stats.json.gz), over the reference's Elite
//   values in the arenas, templates and encounters (ff_stats);
// - the mid and the boss: the Elite run's encounters and arenas (the recorded
//   normal mid is the same room as 2 of the 6 recorded Elite mids; the boss
//   arenas vary per run in both) with the normal rules (ff_rules);
// - the exploration AI's normal rules, the Goblin Master among them
//   (fullrun_eff_live.cpp EffEnemies::normal, which only this run's data
//   turns on).

#include "fullrun_actors.h"
#include <mutex>
#include "fullrun_eff_gen.h"
#include "fullrun_eff_live.h"
#include "fullrun_forest.h"
#include "fullrun_gen.h"
#include "fullrun_kernel.h"
#include "fullrun_run.h"

#include <godot_cpp/classes/file_access.hpp>

#include <functional>
#include <map>

using namespace godot;

namespace fullrun {

namespace {

Dictionary read_gz_json(const String &path) {
	if (!FileAccess::file_exists(path)) {
		return Dictionary();
	}
	PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
	std::string err;
	Variant data = py::json_loads(raw, &err);
	return err.empty() && data.get_type() == Variant::DICTIONARY ? (Dictionary)data : Dictionary();
}

// vid -> its normal stats: the MEASURED rows, then the INFERRED ones for what
// the recordings never showed (normal-stats.json.gz `inferred`, each with its
// reason). Made on first use: no Godot value at load time.
Dictionary &ff_species() {
	static Dictionary *species = nullptr;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag species_once;
	std::call_once(species_once, [] {
		species = new Dictionary();
		Dictionary table = read_gz_json("res://data/world/ff_run/normal-stats.json.gz");
		Dictionary measured = table.get("species", Dictionary());
		Dictionary inferred = table.get("inferred", Dictionary());
		Array keys = inferred.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			(*species)[keys[i]] = inferred[keys[i]];
		}
		keys = measured.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			(*species)[keys[i]] = measured[keys[i]];
		}
	});
	return *species;
}

// The normal Master and Mother, and the exploration AI's normal rules.
// MEASURED from the friend's three normal runs (FF_RUN_2026-11-21.md):
// - the mid's Master: 600 hp (its required damage, as the Elite's 1000 is its
//   1000 hp); dead 20.50, 20.78 and 20.57 s after room entry in the three runs
//   (killed far faster than its health allows, so its time gate): min_s 20
//   (the timer starts at the first hit; the Elite's 30);
// - the Mother: each stage 500 hp (published at its start); the flight stage
//   lasted 26.43 / 26.50 / 26.44 s, the high stage 30.15 / 30.41 / 30.21 s
//   (the Elite's 40.0 and 40.0 measured in the user's Elite fight, as the
//   reference's 40): phase_min_s [26.4, 26.4, 30.2] -- the ground stage's is
//   INFERRED as the flight's (each recording opens with the Mother already
//   fighting; its stage ended 29.8-33.3 s in);
// - a Master's seed bursts into 4 parts (the Elite's 5): 324 parts of 81 seeds.
// The exploration block ("normal"): fullrun_eff_live.cpp EffEnemies.
void ff_rules(Dictionary entities, const std::string &path) {
	auto set = [](Dictionary group, const char *key, const Variant &value) {
		if (!group.is_empty()) {
			group[key] = value;
		}
	};
	Dictionary boss = entities.get("boss", Dictionary());
	Dictionary projectile = entities.get("projectile", Dictionary());
	if (path == "maps/eff_run/encounters/mid/entities.json") {
		set(boss, "required_damage", (int64_t)600);
		set(boss, "min_s", (int64_t)20);
		set(projectile, "part_count", (int64_t)4);
		// The exploration rooms read this file for their fauna
		// (fullrun_eff_live.cpp exploration): their normal rules ride on it.
		Dictionary master;
		master["acquire_px"] = (int64_t)850;
		master["period_s"] = 3.03;
		master["delays_s"] = Array::make(.62, .96, 1.29);
		// the mid's Master's muzzles, as its seeds left both kinds (top-left
		// offsets, facing left; MEASURED (4352, 9984), (5120, 5376), (7168, 11776))
		master["muzzles"] = Array::make(Array::make((int64_t)4352, (int64_t)9984), Array::make((int64_t)5120, (int64_t)5376),
				Array::make((int64_t)7168, (int64_t)11776));
		master["speed"] = (int64_t)30000;
		master["gravity"] = (int64_t)40;
		master["angle_deg"] = Array::make((int64_t)31, (int64_t)73);
		master["life_ms"] = Array::make((int64_t)412, (int64_t)1481);
		master["parts"] = (int64_t)4;
		master["part_speed"] = (int64_t)12000;
		master["part_offset"] = (int64_t)4200;
		Dictionary normal;
		normal["master"] = master;
		normal["crawler_scale"] = .5;
		normal["drop_yvel"] = (int64_t)20000;
		normal["drop_delay_s"] = .05;
		entities["normal"] = normal;
	} else if (path == "maps/eff_run/encounters/boss/entities.json") {
		set(boss, "required_damage", (int64_t)500);
		set(boss, "phase_min_s", Array::make(26.4, 26.4, 30.2));
		set(projectile, "part_count", (int64_t)4);
	}
}

// the archive's Fire Forest files read with the normal values
void ff_stats(Variant &value, const std::string &path) {
	if (path.rfind("maps/eff_run/", 0) != 0) {
		return;
	}
	// (the generators' pools: ff_run never generates a room)
	for (const char *pool : { "maps/eff_run/modules/", "maps/eff_run/fifth-modules/", "maps/eff_run/fixed-third/" }) {
		if (path.rfind(pool, 0) == 0) {
			return;
		}
	}
	Dictionary species = ff_species();
	static const char *const STATS[] = { "hitpoints", "maxhitpoints", "damage", "hitboxdamage", "armor", "lifetime" };
	auto apply = [&](Dictionary d, const Variant &vid) {
		if (vid.get_type() != Variant::STRING || !species.has(vid)) {
			return;
		}
		Dictionary row = species[vid];
		for (const char *stat : STATS) {
			std::string key = stat;
			Variant want = key == "maxhitpoints" ? row.get("hitpoints", Variant()) : row.get(stat, Variant());
			if (want.get_type() != Variant::INT) {
				continue;
			}
			for (const std::string &k : { key, key + "_" }) {
				// a placeholder health (1, -1) stays
				if (d.has(k.c_str()) && !(key.find("hitpoints") != std::string::npos && py::to_int(d[k.c_str()]) <= 1)) {
					d[k.c_str()] = want;
				}
			}
		}
	};
	std::function<void(Variant &, const Variant &)> walk = [&](Variant &v, const Variant &filed_as) {
		if (v.get_type() == Variant::DICTIONARY) {
			Dictionary d = v;
			apply(d, d.has("vid") ? d["vid"] : d.has("vid_") ? d["vid_"] : filed_as);
			Array keys = d.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				Variant item = d[keys[i]];
				if (item.get_type() == Variant::DICTIONARY || item.get_type() == Variant::ARRAY) {
					walk(item, keys[i]);
				}
			}
		} else if (v.get_type() == Variant::ARRAY) {
			Array a = v;
			for (int64_t i = 0; i < a.size(); i++) {
				Variant item = a[i];
				if (item.get_type() == Variant::DICTIONARY || item.get_type() == Variant::ARRAY) {
					walk(item, Variant());
				}
			}
		}
	};
	walk(value, Variant());
	if (value.get_type() != Variant::DICTIONARY) {
		return;
	}
	ff_rules(value, path);
	// The mid's and boss's rooms (the Elite run's arenas): the normal
	// server's world properties. MEASURED: gdv 0 in every normal room, the mid
	// zone `forest`. The boss room keeps zone `forest_boss`: the normal server
	// sent "" (the Elite one `forest_boss`), INFERRED harmless to keep.
	if (path == "maps/eff_run/rooms/mid.json" || path == "maps/eff_run/rooms/boss.json") {
		Dictionary world = ((Dictionary)value).get("world", Dictionary());
		Dictionary props = world.get("worldprops_", Dictionary());
		if (!props.is_empty()) {
			props["gdv_"] = (int64_t)0;
			if (path == "maps/eff_run/rooms/mid.json") {
				props["zone_"] = String("forest");
			}
		}
	}
}

// The Elite run's pack for the mid and boss; the recorded rooms for the rest.
class FfRunPack : public Pack {
public:
	std::unique_ptr<Pack> forest;
	std::map<std::string, Array> rows;
	std::string error;

	explicit FfRunPack(std::shared_ptr<Archive> a) {
		archive = a;
		forest = eff::make_pack(a, &error);
		Dictionary floors = read_gz_json("res://data/world/ff_run/retail-floors.json.gz");
		Dictionary rooms = floors.get("rooms", Dictionary());
		Array roles = rooms.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			rows[py::utf8(roles[i])] = rooms[roles[i]];
		}
		if (error.empty() && rows.empty()) {
			error = "ff_run: res://data/world/ff_run/retail-floors.json.gz has no rooms";
		}
	}
	Array room_names() const override { return forest->room_names(); }
	Variant dynamic_templates() const override { return forest->dynamic_templates(); }
	Dictionary room(const std::string &role, int64_t seed, std::string *err) override {
		if (!error.empty()) {
			*err = error;
			return Dictionary();
		}
		auto found = rows.find(role);
		if (found == rows.end() || found->second.is_empty()) {
			Dictionary r = forest->room(role, seed, err);
			// The arena builder gives both bosses the Elite's flat 1000 hp
			// (fullrun_eff_gen.cpp ArenaBuilder); the normal server's room
			// shows the Master at 600, the Mother at 500 (MEASURED, as their
			// stages' required damage, ff_rules).
			Dictionary objects = r.get("objects", Dictionary());
			Array ids = objects.keys();
			for (int64_t i = 0; i < ids.size(); i++) {
				Dictionary p = objects[ids[i]];
				Variant vid = p.get("vid", Variant());
				if ((vid == Variant(String("forest.egoblinmaster")) || vid == Variant(String("forest.goblinmother"))) && ff_species().has(vid)) {
					Variant hp = ((Dictionary)ff_species()[vid]).get("hitpoints", Variant());
					if (hp.get_type() == Variant::INT) {
						p["hitpoints"] = hp;
					}
				}
			}
			return r;
		}
		// one of the role's recorded rooms, as the server sent it
		Dictionary r = py::deepcopy(found->second[py::mod(seed, (int64_t)found->second.size())]);
		for (const char *field : { "objects", "creators", "links", "gate_pairs", "switches" }) {
			r[field] = gen::int_keys(r.get(field, Dictionary()));
		}
		((Dictionary)r["metadata"])["runtime_seed"] = (int64_t)(seed & 0x7fffffff);
		return r;
	}
};

// EffRunLiveSession under FullRunWorker, as fullrun_eff.cpp's EffWorker
class FfWorker : public Worker {
public:
	FfWorker(std::shared_ptr<Archive> a, std::unique_ptr<Pack> pack, int64_t seed) : Worker("ff_run", a, std::move(pack), seed) {}

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		std::string err;
		std::unique_ptr<Runtime> runtime = instance->role == "mid" || instance->role == "boss"
				? forest::encounter(&server, instance, bridge, run->pack.get(), &err)
				: eff::exploration(&server, instance, bridge, run->pack.get(), &err);
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}

	bool encounter_finished(RoomInstance *instance) override {
		return (instance->role == "mid" || instance->role == "boss") && forest::finished(instance->runtime.get());
	}

	// as the Elite run's: exploration at 1/60 s steps, the encounters step 1/120 s themselves
	bool steps60(RoomInstance *instance) override { return instance->role != "mid" && instance->role != "boss"; }
};

class FfRun : public WorkerRun {
public:
	explicit FfRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open_variant("reference.zip", "ff", ff_stats);
		auto pack = std::make_unique<FfRunPack>(archive);
		std::string error = pack->error;
		owned = std::make_unique<FfWorker>(archive, std::move(pack), seed);
		owned->error = error;
		worker = owned.get();
	}
	std::unique_ptr<FfWorker> owned;
};

} // namespace

FULLRUN_REGISTER("ff_run", FfRun, true)

} // namespace fullrun
