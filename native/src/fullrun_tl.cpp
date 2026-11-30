// The normal Temple of the Lost (tl_run): the Elite Lab's rooms, AI and
// encounters (fullrun_etl*.cpp, fullrun_lab_*) with the normal server's
// floors, stats and rules, measured from the friend's recordings.
//
// USER-REQUESTED 2026-11-21 (via the coordinating session): "Use the data to
// carefully and at the best of your ability ... build each and every full non
// elite map, and add them into the simulator". research/docs/TL_RUN_2026-11-21.md.
//
// - the route (MEASURED, two recorded games from their first floor): zone lab
//   floors 0-7 and the boss room, the Elite reference's route without
//   sector_5 (one exploration floor after the mid, not two to four);
// - entry, sector_2, sector_3, sector_4, final_approach: the friend's recorded
//   normal rooms only (game/data/world/tl_run/retail-floors.json.gz,
//   research/tools/efb_retail/export_tl_floors.py), one drawn by the room's seed;
// - bulkhead_1, bulkhead_2, mid: the reference's rooms (every recorded normal
//   one is fixture for fixture the same, MEASURED); boss: the reference's, and
//   the reference's with the recorded normal arena's ledges (its walls, crush
//   walls, claws and Zomputer the same; the ledges differ room to room);
// - every species' and shot's hitpoints / damage / hitboxdamage / armor the
//   normal ones (MEASURED, normal-stats.json.gz `species`; `inferred` for kinds
//   no recording shows), written over the reference's Elite values wherever
//   the archive holds them; the reference rooms' zone labHard and gdv 1 read
//   lab and 0, as the recordings say;
// - the mid and boss: the reference's encounters with the normal rules
//   (tl_rules below).

#include "fullrun_etl_gen.h"
#include <mutex>
#include "fullrun_etl_live.h"
#include "fullrun_gen.h"
#include "fullrun_kernel.h"
#include "fullrun_lab_encounters.h"
#include "fullrun_run.h"
#include <godot_cpp/classes/file_access.hpp>
#include <algorithm>
#include <functional>

using namespace godot;

namespace fullrun {

namespace {

const char *const TL_ROUTE[] = { "entry", "bulkhead_1", "sector_2", "bulkhead_2", "sector_3", "mid", "sector_4", "final_approach", "boss" };
// the rooms tl_run plays as the reference has them
const char *const TL_REFERENCE_ROLES[] = { "bulkhead_1", "bulkhead_2", "mid", "boss" };

Variant tl_load(const String &path) {
	if (!FileAccess::file_exists(path)) {
		return Variant();
	}
	PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
	std::string err;
	Variant data = py::json_loads(raw, &err);
	return err.empty() ? data : Variant();
}

// normal-stats.json.gz (made on first use: no Godot value at load time)
Dictionary &tl_table() {
	static Dictionary *table = nullptr;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag table_once;
	std::call_once(table_once, [] {
		table = new Dictionary();
		Variant data = tl_load("res://data/world/tl_run/normal-stats.json.gz");
		if (data.get_type() == Variant::DICTIONARY) {
			*table = data;
		}
	});
	return *table;
}

// vid -> its normal stats: MEASURED, then INFERRED for the kinds no recording shows
Dictionary &tl_species() {
	static Dictionary *species = nullptr;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag species_once;
	std::call_once(species_once, [] {
		species = new Dictionary();
		Dictionary measured = tl_table().get("species", Dictionary()), inferred = tl_table().get("inferred", Dictionary());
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

Variant stat(const char *vid, const char *key, const Variant &fallback) {
	Dictionary row = tl_species().get(vid, Dictionary());
	return row.get(key, fallback);
}

void put(Dictionary d, const char *key, const Variant &value) {
	if (!d.is_empty() && value.get_type() != Variant::NIL) {
		d[key] = value;
	}
}

Dictionary sub(const Dictionary &d, const char *key) {
	Variant v = d.get(key, Variant());
	return v.get_type() == Variant::DICTIONARY ? (Dictionary)v : Dictionary();
}

Array list(const Dictionary &d, const char *key) {
	Variant v = d.get(key, Variant());
	return v.get_type() == Variant::ARRAY ? (Array)v : Array();
}

// a mid shield's row (scene.json blocks, motion.json blocks.entries)
void tl_shield(Dictionary row) {
	put(row, "hitpoints", stat("lab.zshield", "hitpoints", Variant()));
	put(row, "armor", stat("lab.zshield", "armor", Variant()));
	if (row.has("damage")) {
		put(row, "damage", stat("lab.zshield", "damage", Variant()));
	}
}

// The normal mid and boss (research/docs/TL_RUN_2026-11-21.md):
// mid -- MEASURED (ten recorded fights): shields 4500 hp, armor 50, falling on
// the reference's 15 s clock (first 14.92-15.03 s, then every 15.0 s: the
// Elite's 15.014, kept); the boss's touch 20, its shots (lab.sbullet) 20, the
// pogo zombies' touch 15 and armor 25. INFERRED: the body's 17000 damage
// pool half, 8500, as every measured normal health is half the Elite's (the
// body sends no health; the two recorded kills took 48.6 and 50.5 s from
// vulnerable to dead).
// boss -- MEASURED (one recorded fight): four phases after the first, each
// ended on its 60 s clock (60.00 / 60.19 / 60.10 / 60.00 s); the volleys as
// the normal server fired them (triples every 3.08 s, then singles every
// ~0.62 s in the last two: normal-stats encounters.boss.volleys); no ring
// attacks, no brambles, no line or radial gas (none created). INFERRED: the
// damage gates half the Elite's (p1 5000, then 20000; never binding).
void tl_rules(Dictionary doc, const std::string &path) {
	if (path == "maps/lab_mid/mechanics.json") {
		Dictionary blocks = sub(doc, "blocks"), boss = sub(doc, "boss"), bullets = sub(doc, "bullets"), zombie = sub(doc, "zombie");
		put(blocks, "hitpoints", stat("lab.zshield", "hitpoints", Variant()));
		put(blocks, "armor", stat("lab.zshield", "armor", Variant()));
		put(boss, "contact_damage", stat("lab.midboss", "damage", Variant()));
		if (boss.has("body_hitpoints")) {
			boss["body_hitpoints"] = (int64_t)py::to_int(boss["body_hitpoints"]) / 2;
		}
		put(bullets, "damage", stat("lab.sbullet", "damage", Variant()));
		put(zombie, "armor", stat("lab.pogozombie", "armor", Variant()));
		put(zombie, "contact_damage", stat("lab.pogozombie", "hitboxdamage", Variant()));
	} else if (path == "maps/lab_mid/scene.json") {
		Array blocks = list(doc, "blocks");
		for (int64_t i = 0; i < blocks.size(); i++) {
			tl_shield(blocks[i]);
		}
	} else if (path == "maps/lab_mid/rules/motion.json") {
		Dictionary blocks = sub(doc, "blocks");
		Array entries = list(blocks, "entries");
		for (int64_t i = 0; i < entries.size(); i++) {
			tl_shield(entries[i]);
		}
		if (blocks.has("total_hitpoints")) {
			blocks["total_hitpoints"] = (int64_t)py::to_int(stat("lab.zshield", "hitpoints", (int64_t)9000)) * entries.size();
		}
	} else if (path == "maps/lab_hard/phases.json") {
		Dictionary boss = sub(sub(tl_table(), "encounters"), "boss");
		Array phases = list(doc, "phases");
		for (int64_t i = 0; i < phases.size(); i++) {
			Dictionary p = phases[i];
			Dictionary required = sub(p, "damage_required");
			if (required.has("value")) {
				required["value"] = (int64_t)py::to_int(required["value"]) / 2;
			}
			if (i > 0) {
				// each normal phase after the first: its own 60 s of volleys
				p["min_time_s"] = 60.0;
				p["pattern_duration_s"] = 60.0;
				p["patterns"] = Dictionary();
			}
		}
		Array volleys = list(boss, "volleys");
		if (volleys.is_empty() || phases.size() < 5) {
			return;
		}
		// the first phase's singles as the reference has them (the normal p1
		// fell to damage 1.7 s in: one volley), then the normal's own volleys
		Array sequence, kept = list(doc, "attack_sequence");
		for (int64_t i = 0; i < kept.size(); i++) {
			Dictionary row = kept[i];
			if (py::to_int(row.get("phase_index", (int64_t)-1)) == 0) {
				sequence.push_back(row);
			}
		}
		for (int64_t i = 0; i < volleys.size(); i++) {
			Dictionary row = py::deepcopy(volleys[i]);
			int64_t index = py::to_int(row.get("phase_index", (int64_t)0));
			if (index < 1 || index >= phases.size()) {
				continue;
			}
			// `at` on the reference's clock (rows without a phase use it)
			row["at"] = gen::num(((Dictionary)phases[index])["start"]) + gen::num(row["phase_at"]);
			if (row.get("offsets_deg", Variant()).get_type() == Variant::NIL) {
				row.erase("offsets_deg");
			}
			sequence.push_back(row);
		}
		// the normal's phases end on their clock while a crush wall is held
		// (p3 at 127.96 s, its walls out 96.9-137.7 s; MEASURED)
		doc["wall_hold_pauses_phase"] = false;
		doc["attack_sequence"] = sequence;
		doc["volley_sequence"] = Array();
		doc["tl_normal"] = "attack_sequence: research/tools/efb_retail/export_tl_floors.py boss_rules (MEASURED)";
	} else if (path == "maps/lab_hard/rules/attack-policy.json") {
		put(sub(doc, "ring"), "enabled", false);
	} else if (path == "maps/lab_hard/rules/add-mechanics.json") {
		doc["anchored_spawns"] = Array();
		doc["bramble_waves"] = Array();
	} else if (path == "maps/lab_hard/rules/gas-mode.json") {
		put(sub(doc, "gas"), "enabled", false);
	} else if (path == "maps/lab_hard/rules/special-gas.json") {
		doc["enabled"] = false;
	} else if (path == "maps/lab_hard/rules/arm-motion.json") {
		// the seekers the arms bring: the normal's (their props may carry no vid)
		Array pulls = list(doc, "wall_pulls");
		for (int64_t i = 0; i < pulls.size(); i++) {
			Array seekers = list(pulls[i], "seekers");
			for (int64_t j = 0; j < seekers.size(); j++) {
				Dictionary props = sub(seekers[j], "props");
				put(props, "hitpoints", stat("lab.seeker", "hitpoints", Variant()));
				put(props, "damage", stat("lab.seeker", "damage", Variant()));
			}
		}
	}
}

// the archive's Lab files read with the normal values
void tl_stats(Variant &value, const std::string &path) {
	static const char *const ROOTS[] = { "maps/etl_run/", "maps/lab_mid/", "maps/lab_hard/", "localserver/maps/etl_run/native_profiles.json" };
	bool ours = false;
	for (const char *root : ROOTS) {
		ours = ours || path.rfind(root, 0) == 0;
	}
	// (the module generator's pools: tl_run never generates a room)
	if (!ours || path.rfind("maps/etl_run/modules/", 0) == 0) {
		return;
	}
	Dictionary species = tl_species();
	static const char *const STATS[] = { "hitpoints", "maxhitpoints", "damage", "hitboxdamage", "armor" };
	auto apply = [&](Dictionary d, const Variant &vid) {
		if (vid.get_type() != Variant::STRING || !species.has(vid)) {
			return;
		}
		Dictionary row = species[vid];
		for (const char *name : STATS) {
			std::string key = name;
			Variant want = key == "maxhitpoints" ? row.get("hitpoints", Variant()) : row.get(name, Variant());
			if (want.get_type() == Variant::NIL) {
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
			// a room's world properties: the normal Temple's (zone lab, gdv 0),
			// as its recordings say; the boss room's zone stays ""
			for (const char *zone : { "zone", "zone_" }) {
				if (d.get(zone, Variant()) == Variant(String("labHard"))) {
					d[zone] = String("lab");
				}
				if (d.has(zone)) {
					for (const char *gdv : { "gdv", "gdv_" }) {
						if (d.has(gdv) && py::to_int(d[gdv]) == 1) {
							d[gdv] = (int64_t)0;
						}
					}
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
		tl_rules(value, path);
	}
}

// the normal Temple's rooms: its recorded floors and the reference's
// bulkhead, mid and boss rooms (read through tl_stats)
class TlPack : public Pack {
public:
	Variant templates;
	std::map<std::string, Array> rows;
	std::string error;

	explicit TlPack(std::shared_ptr<Archive> a) {
		archive = std::move(a);
		const std::string root = "maps/etl_run/";
		// the ETL game runs' templates (the zombiespawners' risers added,
		// etl::with_retail_templates), with the normal stats written over the
		// added ones (the archive's own already read through tl_stats)
		Dictionary with_risers = etl::with_retail_templates(archive->json(root + "dynamic-templates.json"));
		for (const char *vid : { "lab.risingzombie", "lab.bigrisingzombie" }) {
			Dictionary t = with_risers.get(vid, Dictionary()), row = tl_species().get(vid, Dictionary());
			for (const char *key : { "hitpoints", "damage", "hitboxdamage", "armor" }) {
				if (t.has(key) && row.has(key)) {
					t[key] = row[key];
				}
			}
		}
		templates = with_risers;
		Dictionary manifest = archive->json(root + "scene.json");
		Dictionary by_role = manifest.get("rooms", Dictionary());
		for (const char *role : TL_REFERENCE_ROLES) {
			Array paths = by_role.get(role, Array());
			for (int64_t i = 0; i < paths.size(); i++) {
				rows[role].push_back(archive->json(root + py::utf8(paths[i])));
			}
		}
		Variant floors = tl_load("res://data/world/tl_run/retail-floors.json.gz");
		Dictionary recorded;
		if (floors.get_type() == Variant::DICTIONARY) {
			recorded = ((Dictionary)floors).get("rooms", Dictionary());
		}
		Array roles = recorded.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			std::string role = py::utf8(roles[i]);
			if (rows.count(role) && !rows[role].is_empty()) {
				continue; // a reference room stays the reference's
			}
			rows[role] = recorded[roles[i]];
		}
		// The boss arena's ledges differ room to room (the reference's 47
		// lab_hard variants, and the recorded normal room: 90 ledges, 70 of them
		// the reference room's); its walls, crush walls, claws, portal and the
		// Zomputer are the same. The normal room's ledges join as a second boss
		// room: the reference's with its ledges replaced (the boss runtime takes
		// ledges as terrain by kind, lab_hard terrain_boxes).
		Array layouts = floors.get_type() == Variant::DICTIONARY ? (Array)((Dictionary)floors).get("boss_layouts", Array()) : Array();
		if (!rows["boss"].is_empty()) {
			const Dictionary reference = rows["boss"][0];
			for (int64_t i = 0; i < layouts.size(); i++) {
				Array ledges = ((Dictionary)layouts[i]).get("ledges", Array());
				if (ledges.is_empty()) {
					continue;
				}
				Dictionary room = py::deepcopy(reference);
				Dictionary objects = room["objects"], metadata = room["metadata"];
				Array keys = objects.keys();
				std::vector<int64_t> free_ids;
				int64_t top = py::to_int(metadata.get("max_objid", (int64_t)0));
				for (int64_t k = 0; k < keys.size(); k++) {
					int64_t oid = py::to_int(keys[k]);
					top = std::max(top, oid);
					if (((Dictionary)objects[keys[k]]).get("vid", Variant()) == Variant(String("lab.ledge"))) {
						objects.erase(keys[k]);
						free_ids.push_back(oid);
					}
				}
				std::sort(free_ids.begin(), free_ids.end());
				for (int64_t j = 0; j < ledges.size(); j++) {
					Array box = ledges[j];
					int64_t oid = j < (int64_t)free_ids.size() ? free_ids[(size_t)j] : ++top;
					Dictionary ledge;
					ledge["xmp"] = box[0];
					ledge["ymp"] = box[1];
					ledge["wmp"] = box[2];
					ledge["hmp"] = box[3];
					ledge["z"] = box[4];
					ledge["terraintype"] = box[5];
					ledge["vid"] = "lab.ledge";
					objects[String::num_int64(oid)] = ledge;
				}
				metadata["max_objid"] = top;
				metadata["tl_ledges_from"] = ((Dictionary)layouts[i]).get("capture_session", Variant());
				rows["boss"].push_back(room);
			}
		}
		for (const char *role : TL_ROUTE) {
			if (rows[role].is_empty()) {
				error = std::string("tl_run: no room for ") + role;
			}
		}
	}

	Array room_names() const override {
		Array out;
		for (const char *role : TL_ROUTE) {
			out.push_back(String(role));
		}
		return out;
	}
	Variant dynamic_templates() const override { return templates; }

	Dictionary room(const std::string &role, int64_t seed, std::string *err) override {
		if (!error.empty()) {
			*err = error;
			return Dictionary();
		}
		auto found = rows.find(role);
		if (found == rows.end() || found->second.is_empty()) {
			*err = "tl_run: no room " + role;
			return Dictionary();
		}
		Array &list = found->second;
		Dictionary r = py::deepcopy(list[py::mod(seed, (int64_t)list.size())]);
		for (const char *field : { "objects", "creators", "links", "switches" }) {
			r[field] = gen::int_keys(r.get(field, Dictionary()));
		}
		r["role"] = String(role.c_str());
		return r;
	}
};

// etl_run/session.py EtlRunLiveSession on the normal Temple's rooms
class TlWorker : public Worker {
public:
	TlWorker(std::shared_ptr<Archive> a, int64_t seed) : Worker("tl_run", a, std::make_unique<TlPack>(a), seed) {}

	bool encounter_finished(RoomInstance *instance) override {
		return (instance->role == "mid" || instance->role == "boss") && lab::finished(instance->runtime.get());
	}

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		std::string err;
		std::unique_ptr<Runtime> runtime;
		if (instance->role == "mid") {
			runtime = lab::mid_session(&server, bridge, *archive, instance->recipe, instance->seed, &err, run->pack->game);
		} else if (instance->role == "boss") {
			runtime = lab::boss_session(&server, bridge, *archive, instance->recipe, instance->seed, &err, run->pack->game);
		} else {
			runtime = etl::exploration(&server, instance, bridge, run->pack.get(), &err);
		}
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}

	// exploration (etl_run's runtime, EtlWorker): 1/60 s steps at a 20 Hz tick (Worker::step). The walkers
	// (chargers, rovers, shamblers, stones, tumbles: fullrun_etl_live.cpp
	// ground_step) turn where the ground ends one step ahead
	// (support(x + direction * speed * dt)), so a 50 ms step looked 3x as far
	// and turned them back at steps they walk down at 60 Hz. MEASURED
	// 2026-11-29 (tick20, same seed): a charger 1,920 px off its 60 Hz path
	// after 15 s. The mid and boss (lab::mid_session / boss_session) keep the
	// whole step.
	bool steps60(RoomInstance *instance) override { return instance->role != "mid" && instance->role != "boss"; }
};

class TlRun : public WorkerRun {
public:
	explicit TlRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open_variant("reference.zip", "tl", tl_stats);
		owned = std::make_unique<TlWorker>(archive, seed);
		TlPack *pack = static_cast<TlPack *>(owned->run->pack.get());
		if (!pack->error.empty()) {
			owned->error = pack->error;
		}
		worker = owned.get();
	}
	std::unique_ptr<TlWorker> owned;
};

} // namespace

FULLRUN_REGISTER("tl_run", TlRun, true)

} // namespace fullrun
