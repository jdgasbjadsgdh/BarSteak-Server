// The normal Underground Base's full run (ub_run), in C++.
//
// USER-REQUESTED 2026-11-21 (via the coordinating session): "Use the data to
// carefully and at the best of your ability ... build each and every full non
// elite map, and add them into the simulator". The data: the friend's normal
// UB recordings (Windows map recorder, mission UB, SBNUB001), two runs of
// 2026-11-15 (twelve floors before the boss) and 2026-11-17 (eight), 23
// rooms. research/docs/UB_RUN_2026-11-21.md has every number below and where
// it was measured.
//
// The Elite Undercity's rooms and AI (fullrun_eub*.cpp, fullrun_dumb*.cpp: the
// same typed route of entrance, exploration, fixed-pattern, wave chamber,
// betty mid, approach and boss) with:
// - its floors: the friend's recorded normal rooms only
//   (game/data/world/ub_run/retail-floors.json.gz,
//   research/tools/efb_retail/export_ub_floors.py, through the Elite
//   exporter's conversion), never the reference's Elite rooms nor rooms
//   built from Elite chambers; the encounter rooms (wave chamber, mid, boss)
//   are the reference's, the same rooms;
// - every species' and shot's hitpoints / damage / hitboxdamage / armor /
//   lifetime as the normal server sent them (MEASURED,
//   game/data/world/ub_run/normal-stats.json.gz), over the reference's Elite
//   values in its rooms, templates, encounters and AI parameters;
// - its wave chamber's measured waves (game/data/world/ub_run/waves.json.gz);
// - the betty mid and the boss with the normal rules (ub_rules below);
// - its route weights (normal_run below).

#include "fullrun_actors.h"
#include <mutex>
#include "fullrun_eub_gen.h"
#include "fullrun_kernel.h"

#include <godot_cpp/classes/file_access.hpp>

#include <functional>

using namespace godot;

namespace fullrun {

namespace {

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

Array list(std::initializer_list<Variant> items) {
	Array a;
	for (const Variant &v : items) {
		a.push_back(v);
	}
	return a;
}

// vid -> its normal stats (made on first use: no Godot value at load time)
Dictionary &ub_species() {
	static Dictionary *species = nullptr;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag species_once;
	std::call_once(species_once, [] {
		species = new Dictionary();
		const String path = "res://data/world/ub_run/normal-stats.json.gz";
		if (FileAccess::file_exists(path)) {
			PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
			std::string err;
			Variant data = py::json_loads(raw, &err);
			if (err.empty() && data.get_type() == Variant::DICTIONARY) {
				*species = ((Dictionary)data).get("species", Dictionary());
			}
		}
		// INFERRED (never seen in the normal recordings; the reference keeps
		// them): the shield turret's wall and the heavy's armor-piercing
		// rocket. Every measured normal health is exactly half the Elite's
		// (22 of 22 species), every measured armor 50 where the Elite's is 75
		// (heavy, tank, boss shield), and a 20 / 25 Elite hit is 15 normally
		// (shield turret, rocketeer... sniper 25 -> 15).
		if (!species->has("dumb.shieldwall")) {
			(*species)["dumb.shieldwall"] = dict({ { "hitpoints", (int64_t)125 }, { "armor", (int64_t)50 }, { "damage", (int64_t)15 } });
		}
		if (!species->has("dumb.rocketbulletap")) {
			(*species)["dumb.rocketbulletap"] = dict({ { "damage", (int64_t)15 } });
		}
	});
	return *species;
}

// the archive files ub_run reads with its normal values: the reference's
// rooms, templates and encounters (not its fingerprinted pools: modules/,
// route-pool, scene, map; nor the boss's animation programs) and the AI's
// parameter files
bool ub_document(const std::string &path) {
	if (path == "localserver/maps/dumb_common/params.py" || path == "localserver/maps/dumb_boss/params.py" ||
			path == "localserver/maps/eub_run/profiles.py") {
		return true;
	}
	if (path.size() >= 22 && (path.compare(path.size() - 13, 13, "programs.json") == 0 || path.compare(path.size() - 22, 22, "animation-points.json") == 0)) {
		return false;
	}
	return path.rfind("maps/eub_run/rooms/", 0) == 0 || path.rfind("maps/eub_run/encounters/", 0) == 0 ||
			path == "maps/eub_run/dynamic-templates.json" || path == "maps/eub_run/dynamic-template-variants.json";
}

// The normal mid and boss (MEASURED unless marked; UB_RUN_2026-11-21.md):
// - the betty mid (2026-11-15 floor 2, a whole fight): bouncing bettys 1050
//   (Elite 2100), each into 4 small bettys of 500 (1000), each into 6 mini
//   bettys of 60 (120): split_hp. INFERRED: depleted_native_hp its health,
//   piece_damage_gate 3000 (half the Elite's 6000, as every health).
// - the boss, two whole fights (2026-11-15, 2026-11-17), five appearances
//   each, none failed: shield armor 50 (Elite 75); attack window from
//   arrival to the stop 20.7 / 20.7 s (S1/S2) and 25.2-25.8 s (S3-S5; to
//   the recall 26.2-28.2), so [20, 20, 25, 25, 25] plus the hop in progress
//   (the Elite's [30, 30, 35, 35, 40] the same way); wave windows (the boss
//   hidden at the center) 7.76/8.05, 7.70/10.03, 8.91/7.60, 9.10/9.50 s
//   (means [7.9, 8.9, 8.3, 9.3]); wave spawns 18/19, 14/20, 16/15, 22/29
//   (means rounded up [19, 17, 16, 26]; Elite [33, 35, 24, 38]); no
//   erocketeer or elight in any boss wave; tick gaps 1.0 / 0.7 s after S4
//   and the first spawn 7.5 / 3.6 s after hiding, as the Elite's.
//   INFERRED: the gate 7500 an appearance (half the Elite's 15000, as every
//   health; the lowest normal appearance dealt 30,201, so no recording
//   decides it).
// - the flame turret's jet: damage 20 when it turns on (Elite 40).
// - the sniper drone's actor health 30 (INFERRED: half the reference's 60,
//   as its sent health 150 is half the Elite's 300).
void ub_rules(Dictionary d, const std::string &path) {
	if (path == "localserver/maps/dumb_common/params.py" || path == "localserver/maps/dumb_boss/params.py") {
		Dictionary projectiles = d.get("PROJECTILES", Dictionary());
		Dictionary drone = projectiles.get("drone", Dictionary());
		if (drone.has("hp")) {
			drone["hp"] = (int64_t)30;
		}
	}
	if (path == "localserver/maps/dumb_boss/params.py") {
		d["STAGE_GATES"] = list({ (int64_t)7500, (int64_t)7500, (int64_t)7500, (int64_t)7500, (int64_t)7500 });
		d["ATTACK_WINDOW_S"] = list({ 20., 20., 25., 25., 25. });
		d["WAVE_WINDOW_S"] = list({ 7.9, 8.9, 8.3, 9.3 });
		d["WAVE_SPAWNS"] = list({ (int64_t)19, (int64_t)17, (int64_t)16, (int64_t)26 });
		d["BOSS_ARMOR"] = (int64_t)50;
		Dictionary regions = d.get("REGIONS", Dictionary());
		Array names = regions.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			Dictionary region = regions[names[i]];
			Array allowed = region.get("allowed", Array()), kept;
			for (int64_t j = 0; j < allowed.size(); j++) {
				if (allowed[j] != Variant("erocketeer") && allowed[j] != Variant("elight")) {
					kept.push_back(allowed[j]);
				}
			}
			if (!kept.is_empty()) {
				region["allowed"] = kept;
			}
		}
	} else if (path == "localserver/maps/eub_run/profiles.py") {
		Dictionary laser = d.get("LASER", Dictionary());
		Dictionary flame = ub_species().get("dumb.flame", Dictionary());
		if (laser.has("damage") && flame.has("damage")) {
			laser["damage"] = flame["damage"];
		}
	} else if (path == "maps/eub_run/encounters/mid/betty.json") {
		d["split_hp"] = list({ (int64_t)1050, (int64_t)500, (int64_t)60 });
		d["depleted_native_hp"] = (int64_t)1050;
		d["piece_damage_gate"] = (int64_t)3000;
	}
}

// the archive's Underground Base files read with the normal values
void ub_stats(Variant &value, const std::string &path) {
	if (!ub_document(path)) {
		return;
	}
	Dictionary species = ub_species();
	static const char *const STATS[] = { "hitpoints", "maxhitpoints", "damage", "hitboxdamage", "armor", "lifetime" };
	// a species' row -> the dict holding its stats (`vid` or `vid_` in it, or
	// the key a template is filed under)
	auto apply = [&](Dictionary d, const Variant &vid) {
		if (vid.get_type() != Variant::STRING || !species.has(vid)) {
			return;
		}
		Dictionary row = species[vid];
		for (const char *stat : STATS) {
			std::string key = stat;
			Variant want = key == "maxhitpoints" ? row.get("hitpoints", Variant()) : row.get(stat, Variant());
			if (want.get_type() == Variant::NIL) {
				continue;
			}
			std::vector<std::string> keys = { key, key + "_" };
			if (key == "lifetime") {
				keys.push_back("lifetime_ms"); // params.py's PROJECTILES
			}
			for (const std::string &k : keys) {
				if (!d.has(k.c_str()) || d[k.c_str()].get_type() == Variant::NIL) {
					continue;
				}
				// a placeholder health (1, -1) stays
				if (key.find("hitpoints") != std::string::npos && py::to_int(d[k.c_str()]) <= 1) {
					continue;
				}
				d[k.c_str()] = want;
			}
		}
	};
	std::function<void(Variant &, const Variant &)> walk = [&](Variant &v, const Variant &filed_as) {
		if (v.get_type() == Variant::DICTIONARY) {
			Dictionary d = v;
			apply(d, d.has("vid") ? d["vid"] : d.has("vid_") ? d["vid_"] : filed_as);
			// the reference's (Elite) rooms' zone: the normal Underground
			// Base's, as its recordings say (zone dumb)
			for (const char *zone : { "zone", "zone_" }) {
				if (d.get(zone, Variant()) == Variant(String("dumbHard"))) {
					d[zone] = String("dumb");
				}
			}
			// and its difficulty: gdv 0 in every normal room (MEASURED, all
			// 23), 1 in the reference's
			for (const char *gdv : { "gdv", "gdv_" }) {
				if (d.has(gdv) && py::to_int(d[gdv]) == 1) {
					d[gdv] = (int64_t)0;
				}
			}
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
	if (value.get_type() == Variant::DICTIONARY) {
		ub_rules(value, path);
	}
}

// The normal run's route (UB_RUN_2026-11-21.md). The two recorded runs:
// 2026-11-15 mid at room 3, waves at 5 and 7, fixed patterns at 9 and 11,
// twelve rooms before the boss; 2026-11-17 mid at 3, wave at 7, fixed
// pattern at 5, eight rooms. The Elite route's grammar (USER-STATED for it:
// events at odd rooms 3-9, at least one wave and one mid, 8/10/12 rooms)
// fits both, so it is kept, with:
// - lengths 8/10/12 weighted 2:1:2: INFERRED, the recorded counts (1, 0, 1)
//   with one added to each, as the Elite run's 4:6:1 were made;
// - the mid at room 3 in both runs: its weights 8:1:1:1 over rooms 3/5/7/9
//   (INFERRED, the Elite's 8:1 preference moved to the measured room); the
//   waves at 5 (once) and 7 (twice): 1:8:8:1;
// - a third event in one of the two runs: probability .5 (INFERRED, n = 2;
//   the Elite's .1 is USER-STATED for the Elite run only).
const eub::NormalRun &normal_run() {
	static eub::NormalRun *run = nullptr;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag run_once;
	std::call_once(run_once, [] {
		run = new eub::NormalRun();
		run->floors = "res://data/world/ub_run/retail-floors.json.gz";
		run->waves = "res://data/world/ub_run/waves.json.gz";
		run->length_weights = { 2, 1, 2 };
		auto weights = [](int64_t a, int64_t b, int64_t c, int64_t e) {
			Dictionary w;
			w[(int64_t)3] = a;
			w[(int64_t)5] = b;
			w[(int64_t)7] = c;
			w[(int64_t)9] = e;
			return w;
		};
		run->mid_position_weights = weights(8, 1, 1, 1);
		run->wave_position_weights = weights(1, 8, 8, 1);
		run->extra_event_probability = .5;
	});
	return *run;
}

class UbRun : public WorkerRun {
public:
	explicit UbRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open_variant("reference.zip", "ub", ub_stats);
		std::string error;
		std::unique_ptr<Pack> pack = eub::make_pack(archive, seed, &error, normal_run());
		owned = eub::make_worker(archive, std::move(pack), seed);
		// its descriptor and documents name this run (GeneratedRun.install
		// checks the descriptor's map)
		owned->map_id = "ub_run";
		owned->error = error;
		worker = owned.get();
	}
	std::unique_ptr<Worker> owned;
};

} // namespace

FULLRUN_REGISTER("ub_run", UbRun, true)

} // namespace fullrun
