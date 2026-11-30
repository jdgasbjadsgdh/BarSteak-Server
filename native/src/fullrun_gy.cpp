// The normal Graveyard's full run (gy_run), research/docs/GY_RUN_2026-11-21.md.
//
// USER-REQUESTED 2026-11-21 (via the coordinating session): build each normal
// (non-Elite) map from the friend's recordings and add it to the simulator.
// The Elite Graveyard's run (fullrun_egy.cpp: its worker, switches, mid and
// boss gate; the enemies' AI, the mid and the boss Godot's) with:
//
// - the hall, green, purple and yellow rooms: the friend's recorded normal
//   rooms only, one each (game/data/world/gy_run/retail-rooms.json.gz, by
//   research/tools/egy_retail/export_gy_rooms.py), never generated;
// - the entry, which the normal recordings do not hold: the Elite pack's own
//   (its 42 recorded native-library entry bases, generated as egy_run's are)
//   or the friend's recorded Elite entry, made normal (normal_room below):
//   INFERRED;
// - every species' and shot's stats the normal ones (MEASURED,
//   game/data/world/gy_run/normal-stats.json.gz): the archive's Elite rooms
//   and templates read through gy_stats, every room passed through
//   normal_room; the zone `hulk` and gdv 0, as the normal recordings say.

#include "fullrun_actors.h"
#include <mutex>
#include "fullrun_egy_gen.h"
#include "fullrun_egy_run.h"
#include "fullrun_gen.h"
#include "fullrun_kernel.h"
#include "fullrun_run.h"
#include <godot_cpp/classes/file_access.hpp>
#include <functional>
#include <set>

using namespace godot;

namespace fullrun {

namespace {

Variant read_gz_json(const String &path, std::string *error) {
	if (!FileAccess::file_exists(path)) {
		*error = py::utf8(path) + " is missing";
		return Variant();
	}
	PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
	std::string parse_error;
	Variant data = py::json_loads(raw, &parse_error);
	if (!parse_error.empty() || data.get_type() != Variant::DICTIONARY) {
		*error = py::utf8(path) + ": " + (parse_error.empty() ? std::string("not an object") : parse_error);
		return Variant();
	}
	return data;
}

// vid -> its normal stats (MEASURED; made on first use: no Godot value at load time)
Dictionary &gy_species() {
	static Dictionary *species = nullptr;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag species_once;
	std::call_once(species_once, [] {
		species = new Dictionary();
		std::string error;
		Variant data = read_gz_json("res://data/world/gy_run/normal-stats.json.gz", &error);
		if (data.get_type() == Variant::DICTIONARY) {
			*species = ((Dictionary)data).get("species", Dictionary());
		}
	});
	return *species;
}

// INFERRED (no normal mid recorded): the mid's conduits (terminals and wall
// conduits, 800 hp in the Elite's templates) at half, as every measured
// normal hostile and field generator has half the Elite's health
// (research/docs/GY_RUN_2026-11-21.md "Mid").
const char *const MID_CONDUITS[] = { "hulk.terminaldown", "hulk.terminalup", "hulk.lconduit", "hulk.vconduit" };
const int64_t MID_CONDUIT_HP = 400;
// INFERRED: a mini-Seeker's health at half the Elite's 350 (the same rule; its
// normal hit, 30, is MEASURED: the yellow room's canisters)
const int64_t MINI_SEEKER_HP = 175;

// Write the normal values over the Elite's in every dict naming a species
// (`vid`/`vid_`, or the key a template is filed under), in both spellings.
void apply_species(Variant &value) {
	Dictionary species = gy_species();
	static const char *const STATS[] = { "hitpoints", "maxhitpoints", "damage", "hitboxdamage", "armor" };
	auto apply = [&](Dictionary d, const Variant &vid) {
		if (vid.get_type() != Variant::STRING) {
			return;
		}
		for (const char *conduit : MID_CONDUITS) {
			if ((String)vid == String(conduit)) {
				for (const char *k : { "hitpoints", "hitpoints_" }) {
					if (d.has(k)) {
						d[k] = MID_CONDUIT_HP;
					}
				}
			}
		}
		if ((String)vid == String("hulk.miniseeker")) {
			for (const char *k : { "hitpoints", "hitpoints_" }) {
				if (d.has(k)) {
					d[k] = MINI_SEEKER_HP;
				}
			}
		}
		if (!species.has(vid)) {
			return;
		}
		Dictionary row = species[vid];
		for (const char *stat : STATS) {
			std::string key = stat;
			Variant want = key == "maxhitpoints" ? row.get("hitpoints", Variant()) : row.get(stat, Variant());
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
			// the Elite's zone and difficulty: the normal Graveyard's (MEASURED:
			// every normal room zone "hulk" or "", gdv 0)
			for (const char *zone : { "zone", "zone_" }) {
				if (d.get(zone, Variant()) == Variant(String("hulkHard"))) {
					d[zone] = String("hulk");
				}
			}
			if (d.has("zone_") && d.has("gdv_")) {
				d["gdv_"] = (int64_t)0;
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
}

// the archive's Graveyard files read with the normal values
void gy_stats(Variant &value, const std::string &path) {
	if (path.rfind("maps/egy_run/", 0) != 0) {
		return;
	}
	apply_species(value);
}

// INFERRED: what an Elite room keeps in the normal Graveyard. MEASURED over
// the four recorded normal rooms (158 hostiles) and r4's hulk_normal spawn
// table: no rpg scavenger (19-28 in every Elite library room of those roles),
// no Elite loader (hulk.eloader; normal rooms carry hulk.scavengerloader,
// the same 20480 x 40960 body), no danger floors (hulk.danger*: 70-75 in
// every Elite green/purple room, none in the normal ones).
bool dropped_in_normal(const String &vid) {
	return vid == "hulk.rpgscavenger" || vid.begins_with("hulk.danger");
}

// A room recipe as the normal Graveyard has it: Elite-only things out, the
// Elite loader the normal one, every stat the normal one, zone hulk, gdv 0.
void normal_room(Dictionary recipe) {
	Dictionary objects = recipe.get("objects", Dictionary());
	Array ids = objects.keys();
	std::set<int64_t> dropped;
	Array removed = Array();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		String vid = p.get("vid", "");
		if (dropped_in_normal(vid)) {
			dropped.insert(py::to_int(ids[i]));
			Dictionary row;
			row["objid"] = py::to_int(ids[i]);
			row["vid"] = vid;
			row["reason"] = "INFERRED: not in the normal Graveyard (GY_RUN_2026-11-21.md)";
			removed.push_back(row);
			objects.erase(ids[i]);
		} else if (vid == "hulk.eloader") {
			p["vid"] = String("hulk.scavengerloader");
		}
	}
	Dictionary world = recipe.get("world", Dictionary());
	Dictionary state = world.get("worldstate_", Dictionary());
	Dictionary server_world = state.get("serverworld_", Dictionary());
	Array rows = server_world.get("obj_", Array());
	Array kept;
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary row = rows[i];
		if (dropped.count(py::to_int(row.get("objid_", (int64_t)0)))) {
			continue;
		}
		Dictionary props = row.get("props_", Dictionary());
		if (props.get("vid_", Variant()) == Variant(String("hulk.eloader"))) {
			props["vid_"] = String("hulk.scavengerloader");
		}
		kept.push_back(row);
	}
	if (!server_world.is_empty()) {
		server_world["obj_"] = kept;
	}
	Dictionary creators = recipe.get("creators", Dictionary());
	Array made = creators.keys();
	for (int64_t i = 0; i < made.size(); i++) {
		if (dropped.count(py::to_int(made[i])) || dropped.count(py::to_int(creators[made[i]]))) {
			creators.erase(made[i]);
		}
	}
	Dictionary metadata = recipe.get("metadata", Dictionary());
	if (!removed.is_empty()) {
		Array before = metadata.get("removed_objects", Array());
		before.append_array(removed);
		metadata["removed_objects"] = before;
	}
	metadata["gy_normal"] = String("gy_run: species stats MEASURED (normal-stats.json.gz); zone hulk, gdv 0");
	Variant whole = recipe;
	apply_species(whole);
}

// The Elite pack's rooms, with the normal Graveyard's recorded rooms in place
// of its hall, green, purple and yellow, and its recorded Elite entry beside
// the library's entries.
class GyRunPack : public Pack {
public:
	std::unique_ptr<Pack> egy;
	std::map<std::string, Array> recorded;
	Array recorded_entries;
	std::string error;

	GyRunPack(std::shared_ptr<Archive> a, std::string *pack_error) {
		archive = a;
		egy = egy::make_pack(a, pack_error);
		std::string why;
		Variant data = read_gz_json("res://data/world/gy_run/retail-rooms.json.gz", &why);
		if (data.get_type() != Variant::DICTIONARY) {
			if (pack_error->empty()) {
				*pack_error = why;
			}
			return;
		}
		Dictionary rooms = ((Dictionary)data).get("rooms", Dictionary());
		Array roles = rooms.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			std::string role = py::utf8(roles[i]);
			if (role == "entry") {
				recorded_entries = rooms[roles[i]];
			} else {
				recorded[role] = rooms[roles[i]];
			}
		}
	}

	Array room_names() const override { return egy->room_names(); }
	Variant dynamic_templates() const override { return egy->dynamic_templates(); }

	static Dictionary keyed(const Dictionary &row) {
		Dictionary r = py::deepcopy(row);
		for (const char *field : { "objects", "creators", "links", "switches" }) {
			r[field] = gen::int_keys(r.get(field, Dictionary()));
		}
		return r;
	}

	Dictionary room(const std::string &role, int64_t seed, std::string *err) override {
		Dictionary r;
		auto found = recorded.find(role);
		if (found != recorded.end() && !found->second.is_empty()) {
			// a recorded normal room, as the server sent it
			r = keyed(found->second[py::mod(seed, (int64_t)found->second.size())]);
		} else if (role == "entry" && !recorded_entries.is_empty() && py::mod(seed, (int64_t)43) == 42) {
			// INFERRED weighting: the friend's recorded Elite entry as likely
			// as each of the Elite library's 42 entry bases
			r = keyed(recorded_entries[py::mod(seed / 43, (int64_t)recorded_entries.size())]);
		} else {
			r = egy->room(role, seed, err);
			if (!err->empty()) {
				return Dictionary();
			}
		}
		normal_room(r);
		return r;
	}
};

std::unique_ptr<Run> make_gy_run(int64_t seed) {
	std::shared_ptr<Archive> archive = Archive::open_variant("sc_reference.zip", "gy", gy_stats);
	std::string error;
	auto pack = std::make_unique<GyRunPack>(archive, &error);
	return egy_run_on(seed, archive, std::move(pack), error, "gy_run");
}

} // namespace

// FULLRUN_REGISTER("gy_run", ...), by a factory: the run is fullrun_egy.cpp's
// EgyRun on this file's archive and pack (fullrun_egy_run.h)
static Registrar fullrun_registrar_GyRun("gy_run", [](int64_t seed) { return make_gy_run(seed); }, true);

} // namespace fullrun
