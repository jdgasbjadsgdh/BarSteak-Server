// The normal Strands' full run (st_run), from the friend's recordings.
//
// Coordinator task 2026-11-21, from the user's request that day: "Give each
// map its own session. Use the data to carefully and at the best of your
// ability, finish etl full run, and build each and every full non elite map,
// and add them into the simulator once everything is done."
// research/docs/ST_RUN_2026-11-21.md.
//
// The Elite Strands run's rooms, encounters and AI (fullrun_est*.cpp,
// fullrun_jungle*.cpp: the same eight rooms entry, canopy1, canopy2, mid,
// canopy4, canopy5, approach, boss), with:
// - entry (floor 0) and canopy4 (floor 4): the friend's recorded normal rooms
//   only (game/data/world/st_run/retail-floors.json.gz, by
//   research/tools/est_retail/export_st_floors.py), never generated; the other
//   floors had no capture file (13 of the 17 sessions came without one);
// - every species' health the normal one: MEASURED 2/3 of the Elite's for the
//   16 species seen in both, the Spitter 350 (not 400); INFERRED 2/3 for the
//   rest, the mid and the boss (game/data/world/st_run/normal-stats.json.gz);
//   every hit as the Elite's (MEASURED: equal in every species seen in both);
// - no door blob: MEASURED, none in the 3 fresh normal rooms (one in each of
//   the 3 Elite recordings), so every exit door is open (the recorded normal
//   doors' interact 1); INFERRED for the floors not recorded;
// - the rooms' zone `jungle`, gdv 0 (MEASURED, the normal CreateWorlds).

#include "fullrun_actors.h"
#include <mutex>
#include "fullrun_est_gen.h"
#include "fullrun_est_live.h"
#include "fullrun_gen.h"
#include "fullrun_jungle_encounters.h"
#include "fullrun_kernel.h"
#include "fullrun_pylit.h"
#include "fullrun_run.h"

#include <godot_cpp/classes/file_access.hpp>

#include <cmath>
#include <cstdio>
#include <functional>
#include <map>

using namespace godot;

namespace fullrun {

namespace {

const char *const STATS_PATH = "res://data/world/st_run/normal-stats.json.gz";
const char *const FLOORS_PATH = "res://data/world/st_run/retail-floors.json.gz";

Variant read_gz_json(const String &path, std::string *error) {
	if (!FileAccess::file_exists(path)) {
		*error = py::utf8(path) + ": missing";
		return Variant();
	}
	PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
	Variant data = py::json_loads(raw, error);
	if (error->empty() && data.get_type() != Variant::DICTIONARY) {
		*error = py::utf8(path) + ": not an object";
	}
	return data;
}

// normal-stats.json.gz: health_rule.exceptions (vid -> {Elite hp: normal
// hp}) and elite_hitpoints (vid -> the reference's Elite healths)
// (made on first use: no Godot value at load time)
Dictionary &st_table() {
	static Dictionary *table = nullptr;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag table_once;
	std::call_once(table_once, [] {
		table = new Dictionary();
		std::string err;
		Variant data = read_gz_json(STATS_PATH, &err);
		if (err.empty()) {
			*table = data;
		}
	});
	return *table;
}

Dictionary st_exceptions() {
	Dictionary rule = st_table().get("health_rule", Dictionary());
	return rule.get("exceptions", Dictionary());
}

// The normal health of what has `elite` in the Elite Strands: 2/3, to the
// nearest (MEASURED for 16 species), or a measured exception (the Spitter).
// A placeholder health (1, -1) stays.
Variant normal_hp(const Variant &vid, const Variant &elite) {
	if (elite.get_type() != Variant::INT && elite.get_type() != Variant::FLOAT) {
		return elite;
	}
	double value = (double)elite;
	if (value <= 1) {
		return elite;
	}
	Dictionary exceptions = st_exceptions();
	if (vid.get_type() == Variant::STRING && exceptions.has(vid)) {
		Dictionary pairs = exceptions[vid];
		String key = String::num_int64((int64_t)std::llround(value));
		if (pairs.has(key)) {
			return py::to_int(pairs[key]);
		}
	}
	if (elite.get_type() == Variant::INT) {
		return ((int64_t)elite * 2 + 1) / 3;
	}
	return (int64_t)std::llround(value * 2 / 3);
}

// The mid's and boss's rolled objects come from the encounters' baseline
// CreateWorld (baseline.hex, not JSON) with the Elite health; objects the
// roll adds from params.py already have the normal one. Only a health the
// reference gives that species in the Elite is made normal, so none is
// scaled twice.
void normal_encounter_objects(Dictionary objects) {
	Dictionary elite = st_table().get("elite_hitpoints", Dictionary());
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		if (objects[ids[i]].get_type() != Variant::DICTIONARY) {
			continue;
		}
		Dictionary p = objects[ids[i]];
		Variant vid = p.has("vid") ? p["vid"] : p.get("vid_", Variant());
		if (!elite.has(vid)) {
			continue;
		}
		Array known = elite[vid];
		for (const char *k : { "hitpoints", "hitpoints_" }) {
			if (p.has(k) && known.has(py::to_int(p[k]))) {
				p[k] = normal_hp(vid, p[k]);
			}
		}
	}
}

// an encounter's entities key -> the species it is the health of, where it
// matters (a measured exception)
Variant entity_vid(const String &key) {
	if (key == "spitter_hp") {
		return String("jungle.spitter");
	}
	return Variant();
}

// pack.json / entities.json `entities`: every health ("hp", "hp_per_bar",
// "*_hp") and the boss's phase pools and gates
void normal_entities(Dictionary entities) {
	Array keys = entities.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant item = entities[keys[i]];
		String key = keys[i].get_type() == Variant::STRING ? (String)keys[i] : String();
		if (item.get_type() == Variant::DICTIONARY) {
			normal_entities(item);
		} else if ((key == "phase_pools" || key == "phase_gates") && item.get_type() == Variant::ARRAY) {
			Array values = item;
			for (int64_t j = 0; j < values.size(); j++) {
				values[j] = normal_hp(Variant(), values[j]);
			}
		} else if (key == "hp" || key == "hp_per_bar" || key.ends_with("_hp")) {
			entities[keys[i]] = normal_hp(entity_vid(key), item);
		}
	}
}

// A reference room document (it has objects and gate_pairs): its door blobs
// taken out and their doors open, as the normal rooms have them.
void open_doors(Dictionary room) {
	Dictionary objects = room.get("objects", Dictionary());
	Dictionary pairs = room.get("gate_pairs", Dictionary());
	Dictionary links = room.get("links", Dictionary());
	Array blobs;
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		if (p.get("vid", Variant()) == Variant(String("jungle.doorblob"))) {
			blobs.push_back(ids[i]);
		}
	}
	for (int64_t i = 0; i < blobs.size(); i++) {
		objects.erase(blobs[i]);
	}
	Array doors = links.keys();
	for (int64_t i = 0; i < doors.size(); i++) {
		Dictionary link = links[doors[i]];
		Variant required = link.get("requires", Variant());
		if (required.get_type() == Variant::STRING && ((String)required).begins_with("doorblob:")) {
			link["requires"] = Variant();
			if (objects.has(doors[i])) {
				((Dictionary)objects[doors[i]])["interact"] = (int64_t)1;
			}
		}
	}
	pairs.clear();
	// the document's own object rows (initial_snapshot rebuilds them from
	// `objects`; kept alike)
	Dictionary world = room.get("world", Dictionary());
	Dictionary state = world.get("worldstate_", Dictionary());
	Dictionary server = state.get("serverworld_", Dictionary());
	Array rows = server.get("obj_", Array());
	for (int64_t i = rows.size() - 1; i >= 0; i--) {
		Dictionary props = ((Dictionary)rows[i]).get("props_", Dictionary());
		if (props.get("vid_", Variant()) == Variant(String("jungle.doorblob"))) {
			rows.remove_at(i);
		}
	}
}

// The archive's Strands files read with the normal values.
void st_stats(Variant &value, const std::string &path) {
	if (path.rfind("maps/est_run/", 0) != 0 && path.rfind("maps/jungle_mid/", 0) != 0 && path.rfind("maps/jungle_boss/", 0) != 0) {
		return;
	}
	std::function<void(Variant &, const Variant &)> walk = [&](Variant &v, const Variant &filed_as) {
		if (v.get_type() == Variant::DICTIONARY) {
			Dictionary d = v;
			Variant vid = d.has("vid") ? d["vid"] : d.has("vid_") ? d["vid_"] : filed_as;
			for (const char *k : { "hitpoints", "hitpoints_", "maxhitpoints", "maxhitpoints_" }) {
				if (d.has(k)) {
					d[k] = normal_hp(vid, d[k]);
				}
			}
			for (const char *zone : { "zone", "zone_" }) {
				if (d.get(zone, Variant()) == Variant(String("jungleHard"))) {
					d[zone] = String("jungle");
					for (const char *gdv : { "gdv", "gdv_" }) {
						if (d.has(gdv)) {
							d[gdv] = (int64_t)0;
						}
					}
				}
			}
			if (d.has("objects") && d.has("gate_pairs")) {
				open_doors(d);
			}
			if (d.get("entities", Variant()).get_type() == Variant::DICTIONARY) {
				normal_entities(d["entities"]);
			}
			Array keys = d.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				if (keys[i] == Variant(String("entities"))) {
					continue;
				}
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
	// a standalone encounter's entities.json is the entities themselves
	if (value.get_type() == Variant::DICTIONARY && (path == "maps/jungle_mid/entities.json" || path == "maps/jungle_boss/entities.json")) {
		normal_entities(value);
	}
}

// A Python literal of a parsed value (py_literals reads it back)
std::string py_repr(const Variant &v) {
	switch (v.get_type()) {
		case Variant::NIL:
			return "None";
		case Variant::BOOL:
			return (bool)v ? "True" : "False";
		case Variant::INT:
			return std::to_string((int64_t)v);
		case Variant::FLOAT: {
			char text[64];
			snprintf(text, sizeof(text), "%.17g", (double)v);
			std::string out = text;
			if (out.find_first_of(".eEn") == std::string::npos) {
				out += ".0";
			}
			return out;
		}
		case Variant::STRING:
		case Variant::STRING_NAME: {
			std::string s = py::utf8((String)v), out = "'";
			for (char c : s) {
				if (c == '\\' || c == '\'') {
					out += '\\';
				}
				out += c;
			}
			return out + "'";
		}
		case Variant::ARRAY: {
			Array a = v;
			std::string out = "[";
			for (int64_t i = 0; i < a.size(); i++) {
				out += (i ? ", " : "") + py_repr(a[i]);
			}
			return out + "]";
		}
		case Variant::DICTIONARY: {
			Dictionary d = v;
			Array keys = d.keys();
			std::string out = "{";
			for (int64_t i = 0; i < keys.size(); i++) {
				out += (i ? ", " : "") + py_repr(keys[i]) + ": " + py_repr(d[keys[i]]);
			}
			return out + "}";
		}
		default:
			return "None";
	}
}

// The jungle encounters' and fauna's params.py (Python tuning tables read
// with py_literals) with the normal health: every *_HP, the spawned species'
// SPAWN_PROPS hitpoints and the boss's PHASE_POOLS / PHASE_GATES, appended as
// later assignments (the last one is the one read).
void st_params(PackedByteArray &bytes, const std::string &path) {
	if (path != "localserver/maps/jungle_mid/params.py" && path != "localserver/maps/jungle_boss/params.py") {
		return;
	}
	Dictionary p = py_literals(std::string((const char *)bytes.ptr(), (size_t)bytes.size()));
	std::string extra = "\n";
	Array keys = p.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		String name = keys[i];
		Variant v = p[keys[i]];
		if (name.ends_with("_HP") && (v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT) && (double)v > 1) {
			extra += py::utf8(name) + " = " + py_repr(normal_hp(Variant(), v)) + "\n";
		} else if ((name == "PHASE_POOLS" || name == "PHASE_GATES") && v.get_type() == Variant::ARRAY) {
			Array values = ((Array)v).duplicate(true);
			for (int64_t j = 0; j < values.size(); j++) {
				values[j] = normal_hp(Variant(), values[j]);
			}
			extra += py::utf8(name) + " = " + py_repr(values) + "\n";
		} else if (name == "SPAWN_PROPS" && v.get_type() == Variant::DICTIONARY) {
			Dictionary props = ((Dictionary)v).duplicate(true);
			Array vids = props.keys();
			for (int64_t j = 0; j < vids.size(); j++) {
				Dictionary row = props[vids[j]];
				if (row.has("hitpoints")) {
					row["hitpoints"] = normal_hp(vids[j], row["hitpoints"]);
				}
			}
			extra += "SPAWN_PROPS = " + py_repr(props) + "\n";
		}
	}
	int64_t at = bytes.size();
	bytes.resize(at + (int64_t)extra.size());
	memcpy(bytes.ptrw() + at, extra.data(), extra.size());
}

// est_run's pack with the recorded normal floors in place of the reference's
class StPack : public est::EstPack {
public:
	std::unique_ptr<est::EstPack> inner;
	std::map<std::string, Array> recorded;

	StPack(std::shared_ptr<Archive> a, std::string *error) {
		archive = a;
		inner = est::make_pack(a, error);
		std::string err;
		Variant data = read_gz_json(FLOORS_PATH, &err);
		if (!err.empty()) {
			if (error->empty()) {
				*error = err;
			}
			return;
		}
		Dictionary rooms = ((Dictionary)data).get("rooms", Dictionary());
		Array roles = rooms.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			recorded[py::utf8(roles[i])] = rooms[roles[i]];
		}
	}

	Array room_names() const override { return inner->room_names(); }
	Variant dynamic_templates() const override { return inner->dynamic_templates(); }
	Variant plan() const override { return inner->plan(); }
	est::EncounterPack *encounter_pack(const std::string &role) override { return inner->encounter_pack(role); }
	std::shared_ptr<Layouts> layouts() override { return inner->layouts(); }
	// the encounter sessions' own roll: its objects at the normal health
	bool roll(const std::string &role, int64_t seed, std::string *error) override {
		if (!inner->roll(role, seed, error)) {
			return false;
		}
		est::EncounterPack *pack = inner->encounter_pack(role);
		if (pack != nullptr) {
			normal_encounter_objects(pack->run_objects);
		}
		return true;
	}

	Dictionary room(const std::string &role, int64_t seed, std::string *error) override {
		Dictionary r;
		auto found = recorded.find(role);
		if (found != recorded.end() && !found->second.is_empty()) {
			// a recorded normal room, as the server sent it
			Array rows = found->second;
			r = py::deepcopy(rows[py::mod(seed, (int64_t)rows.size())]);
			for (const char *field : { "objects", "creators", "links", "switches", "gate_pairs" }) {
				r[field] = gen::int_keys(r.get(field, Dictionary()));
			}
		} else {
			r = inner->room(role, seed, error);
			if (!error->empty()) {
				return Dictionary();
			}
			if (role == "mid" || role == "boss") {
				normal_encounter_objects(r.get("objects", Dictionary()));
			}
		}
		// the encounters' rolled worlds (decoded CreateWorlds, not JSON):
		// the normal zone and gdv too
		Dictionary world = r.get("world", Dictionary());
		Dictionary props = world.get("worldprops_", Dictionary());
		if (props.get("zone_", Variant()) == Variant(String("jungleHard"))) {
			props["zone_"] = String("jungle");
		}
		if (props.has("gdv_")) {
			props["gdv_"] = (int64_t)0;
		}
		return r;
	}
};

// est_run/session.py EstRunLiveSession (fullrun_est.cpp EstWorker), as st_run
class StWorker : public Worker {
public:
	StWorker(std::shared_ptr<Archive> a, std::unique_ptr<Pack> pack, int64_t seed) : Worker("st_run", a, std::move(pack), seed) {}

	bool encounter_finished(RoomInstance *instance) override {
		return (instance->role == "mid" || instance->role == "boss") && jungle::finished(instance->runtime.get(), instance->role);
	}

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		std::string err;
		std::unique_ptr<Runtime> runtime;
		est::EstPack *pack = static_cast<est::EstPack *>(run->pack.get());
		if (instance->role == "mid") {
			runtime = jungle::mid_session(&server, bridge, pack, instance->recipe, instance->seed, &err);
		} else if (instance->role == "boss") {
			runtime = jungle::boss_session(&server, bridge, pack, instance->recipe, instance->seed, &err);
		} else {
			runtime = est::exploration(&server, instance, bridge, run->pack.get(), &err);
		}
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}
};

class StRun : public WorkerRun {
public:
	explicit StRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open_variant("reference.zip", "st", st_stats, st_params);
		std::string error;
		std::unique_ptr<StPack> pack = std::make_unique<StPack>(archive, &error);
		owned = std::make_unique<StWorker>(archive, std::move(pack), seed);
		owned->error = error;
		worker = owned.get();
	}
	std::unique_ptr<StWorker> owned;
};

} // namespace

FULLRUN_REGISTER("st_run", StRun, true)

} // namespace fullrun
