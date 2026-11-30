// The Elite Frozen Blight's full run (localserver/maps/efb_run), in C++
// (research/docs/FULL_RUN_NATIVE_PORT.md). In progress: the descriptor.

#include "fullrun_efb_gen.h"
#include <mutex>
#include "fullrun_efb_live.h"
#include "fullrun_efb_pieces.h"
#include "fullrun_ice.h"
#include "fullrun_kernel.h"
#include "fullrun_pb.h"
#include "fullrun_run.h"
#include <godot_cpp/classes/file_access.hpp>
#include <algorithm>
#include <functional>
#include <set>

using namespace godot;

namespace fullrun {

namespace {

// efb_run/scene.py EfbRunPack: the compiled rooms and templates
class EfbRunPack : public Pack {
public:
	Dictionary manifest;
	Variant templates;
	Variant template_variants;
	std::map<std::string, Array> room_rows;

	// `floors`/`only_recorded`: the normal Frozen Blight's run (fb_run) plays
	// its own recorded floors only; the Elite's adds them to the reference's
	explicit EfbRunPack(std::shared_ptr<Archive> a, String floors = "res://data/world/efb_run/retail-floors.json.gz", bool only_recorded = false) :
			floors_path(floors), recorded_only(only_recorded) {
		archive = std::move(a);
		const std::string root = "maps/efb_run/";
		manifest = archive->json(root + "scene.json");
		templates = archive->json(root + "dynamic-templates.json");
		template_variants = archive->json(root + "dynamic-template-variants.json");
		Dictionary rooms = manifest["rooms"];
		Array roles = rooms.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			Array paths = rooms[roles[i]];
			Array rows;
			for (int64_t j = 0; j < paths.size(); j++) {
				rows.push_back(archive->json(root + py::utf8(paths[j])));
			}
			room_rows[py::utf8(roles[i])] = rows;
		}
		if (retail_floors || recorded_only) {
			add_retail_floors();
		}
		// USER-REQUESTED (2026-11-11, via the main session): "The efb needs to
		// be fully procedural btw": the game's floors are built each run from
		// pieces of the recorded ones (fullrun_efb_pieces.h); fb_run and a
		// research replay that asks for recorded_floors keep the recordings
		if (retail_floors && !recorded_only && !fullrun::recorded_floors) {
			pieces = std::make_unique<efb::FloorPieces>();
			std::string why;
			if (!pieces->load("res://data/world/efb_run/pieces.json.gz", &why)) {
				error = why;
			}
		}
		// the kernel holds retail_floors only while the run is made: the
		// rooms' runtimes read it from here (efb::exploration game_rules)
		game_rules = retail_floors;
	}
	bool game_rules = false;

	// USER-STATED (2026-11-04): "use the data I've collected for eub, efb, evq
	// to make improvements"; the user chose "EFB retail floors": the floors
	// they recorded in retail (native elite capture SBEFB001), each a whole
	// server room at entry, join the reference's rooms for that floor number
	// (research/tools/efb_retail/export_floors.py writes them;
	// research/docs/EFB_RETAIL_FLOORS.md). The reference has 1-3 recorded
	// rooms a floor; the user's recordings add 13/8/4/3/2 for floors 0/1/2/4/5
	// (2026-11-09: thin rejoined rooms left out, FULL_RUN_IMPROVEMENTS_2026-11-09.md),
	// and 5 mid and 2 boss rooms (2026-11-11, export_floors.py convert_encounter).
	std::set<std::string> retail_variants;
	std::unique_ptr<efb::FloorPieces> pieces;
	String floors_path;
	bool recorded_only = false;
	void add_retail_floors() {
		const String path = floors_path;
		if (!FileAccess::file_exists(path)) {
			return;
		}
		PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
		std::string parse_error;
		Variant data = py::json_loads(raw, &parse_error);
		if (!parse_error.empty() || data.get_type() != Variant::DICTIONARY) {
			error = py::utf8(floors_path) + ": " + (parse_error.empty() ? std::string("not an object") : parse_error);
			return;
		}
		Dictionary rooms = ((Dictionary)data).get("rooms", Dictionary());
		Array roles = rooms.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			std::string role = py::utf8(roles[i]);
			// (2026-11-11: the recorded mid and boss rooms too, "add all teh
			// pieces"; their encounters find their pieces by kind, fullrun_ice.cpp)
			if (room_rows.find(role) == room_rows.end()) {
				continue;
			}
			Array list = rooms[roles[i]];
			if (recorded_only && !list.is_empty()) {
				room_rows[role] = Array();
			}
			for (int64_t j = 0; j < list.size(); j++) {
				Dictionary row = list[j];
				retail_variants.insert(py::utf8(row["variant"]));
				room_rows[role].push_back(row);
			}
		}
	}
	Array room_names() const override { return manifest["route"]; }
	Variant dynamic_templates() const override { return templates; }
	Dictionary flat_config, xy_config, tower_config;
	std::unique_ptr<efb::ModuleGenerator> flat;
	std::unique_ptr<efb::SlopedGenerator> xy;
	std::unique_ptr<efb::TowerGenerator> tower;
	Array xy_roles;
	std::string error;

	// the generators EfbRunPack.__init__ enables (generate=None: as configured)
	void make_generators() {
		const std::string root = "maps/efb_run/";
		flat_config = archive->has(root + "modules/enabled.json") ? (Dictionary)archive->json(root + "modules/enabled.json") : Dictionary();
		xy_config = archive->has(root + "modules/xy-enabled.json") ? (Dictionary)archive->json(root + "modules/xy-enabled.json") : Dictionary();
		tower_config = archive->has(root + "modules/tower-enabled.json") ? (Dictionary)archive->json(root + "modules/tower-enabled.json") : Dictionary();
		if (py::truthy(flat_config.get("enabled", false))) {
			flat = std::make_unique<efb::ModuleGenerator>(*archive, &error);
			if (error.empty() && !py_equal_str(flat_config.get("content_version", Variant()), flat->data["content_version"])) {
				error = "Ice module enabled/pool version differs";
			}
		}
		if (py::truthy(xy_config.get("enabled", false))) {
			Array fallback;
			fallback.push_back("final_approach");
			fallback.push_back("sector_2");
			xy_roles = xy_config.get("roles", fallback);
			xy = std::make_unique<efb::SlopedGenerator>(*archive, &error);
			if (error.empty() && !py_equal_str(xy_config.get("content_version", Variant()), xy->data["content_version"])) {
				error = "Ice XY enabled/pool version differs";
			}
		}
		if (py::truthy(tower_config.get("enabled", false))) {
			tower = std::make_unique<efb::TowerGenerator>(*archive, &error);
			if (error.empty() && !py_equal_str(tower_config.get("content_version", Variant()), tower->data["content_version"])) {
				error = "Ice tower enabled/pool version differs";
			}
		}
	}
	static bool py_equal_str(const Variant &a, const Variant &b) {
		return a.get_type() == Variant::STRING && b.get_type() == Variant::STRING && (String)a == (String)b;
	}

	// EfbRunPack.room
	Dictionary room(const std::string &role, int64_t seed, std::string *err) override {
		if (recorded_only) {
			// fb_run: its recorded floors and the reference's encounters, as they are
			if (!error.empty()) {
				*err = error;
				return Dictionary();
			}
			Array rows = room_rows[role];
			Dictionary r = py::deepcopy(rows[py::mod(seed, (int64_t)rows.size())]);
			for (const char *field : { "objects", "creators", "links", "switches" }) {
				r[field] = gen::int_keys(r[field]);
			}
			return r;
		}
		if (pieces && error.empty() && pieces->builds(role)) {
			std::string why;
			Dictionary built = pieces->build(role, seed, &why);
			if (!built.is_empty()) {
				return built;
			}
			// no walk passed in the library's tries: the floor is drawn as before
		}
		if (!flat && !xy && !tower && error.empty()) {
			make_generators();
		}
		if (!error.empty()) {
			*err = error;
			return Dictionary();
		}
		Array rows = room_rows[role];
		Dictionary r = py::deepcopy(rows[py::mod(seed, (int64_t)rows.size())]);
		for (const char *field : { "objects", "creators", "links", "switches" }) {
			r[field] = gen::int_keys(r[field]);
		}
		if (retail_variants.count(py::utf8(r["variant"]))) {
			// a recorded retail room is used as the server sent it
			return r;
		}
		if (tower && role == "sector_3") {
			r = tower->generate(r, seed, err);
			if (!err->empty()) {
				return Dictionary();
			}
			Dictionary g = ((Dictionary)r["metadata"])["generation"];
			Dictionary components = g["component_versions"];
			components["activation_config"] = py::str(gen::digest(tower_config));
			g["content_version"] = py::str(gen::digest(components));
			g["activation"] = "modules/tower-enabled.json";
			g["normal_full_pool_route_verified"] = false;
			g["playtest_status"] = "Two whole native tower layers reordered locally; normal tower/run traversal awaits user playtest";
			return r;
		}
		if (xy && xy_roles.has(py::str(role))) {
			r = xy->generate(r, seed, err);
			if (!err->empty()) {
				return Dictionary();
			}
			Dictionary g = ((Dictionary)r["metadata"])["generation"];
			Dictionary components = g["component_versions"];
			components["activation_config"] = py::str(gen::digest(xy_config));
			g["content_version"] = py::str(gen::digest(components));
			g["activation"] = "modules/xy-enabled.json";
			g["normal_full_pool_route_verified"] = false;
			g["playtest_status"] = "User playtest pending; static/native loading and one accepted node do not prove the whole pool or run";
			return r;
		}
		return flat ? flat->generate(r, seed, err) : r;
	}
};

// EfbRunLiveSession under FullRunWorker
class EfbWorker : public Worker {
public:
	EfbWorker(std::shared_ptr<Archive> a, int64_t seed) : Worker("efb_run", a, std::make_unique<EfbRunPack>(a), seed) {}
	EfbWorker(std::shared_ptr<Archive> a, std::unique_ptr<EfbRunPack> pack, int64_t seed) : Worker("efb_run", a, std::move(pack), seed) {}

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		std::string err;
		if (instance->role == "mid" || instance->role == "boss") {
			std::unique_ptr<Runtime> runtime = ice::encounter(&server, instance, bridge, run->pack.get(), &err);
			if (!err.empty()) {
				error = err;
			}
			return runtime;
		}
		EfbRunPack *ice = static_cast<EfbRunPack *>(run->pack.get());
		std::unique_ptr<Runtime> runtime = efb::exploration(&server, instance, bridge, run->pack.get(), &err, ice->game_rules,
				ice->recorded_only);
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}

	bool encounter_finished(RoomInstance *instance) override {
		return (instance->role == "mid" || instance->role == "boss") && ice::finished(instance->runtime.get());
	}

	// exploration (efb and fb): 1/60 s steps at a 20 Hz tick (Worker::step:
	// the Yetikong ball's rebound is the step's end speed, so a 50 ms step
	// could keep it hopping over BALL_REST). The ice encounters step 1/120 s
	// themselves. elite-hub-20hz, research/docs/WORLD_HZ_20.md.
	bool steps60(RoomInstance *instance) override { return instance->role != "mid" && instance->role != "boss"; }
};

class EfbRun : public WorkerRun {
public:
	explicit EfbRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open("reference.zip");
		owned = std::make_unique<EfbWorker>(archive, seed);
		worker = owned.get();
	}
	std::unique_ptr<EfbWorker> owned;
};

// The normal Frozen Blight (fb_run). USER-REQUESTED 2026-11-11 (via the main
// session): "Ok, create frozen bligth as well and put it inthe map pool". The
// Elite run's rooms and AI, with:
// - its floors 0, 1, 2, 4, 5, its mid and boss rooms: the friend's normal
//   recordings only (game/data/world/fb_run/retail-floors.json.gz,
//   research/tools/efb_retail/export_fb_floors.py), 3 rooms each since
//   2026-11-21 (three recorded runs; research/docs/FB_RUN_2026-11-21.md), one
//   drawn per room from the run's seed;
// - every species' and shot's hitpoints / damage / hitboxdamage / armor as the
//   normal server sent them (MEASURED, game/data/world/fb_run/normal-stats.json.gz),
//   over the reference's Elite values in the rooms, templates and encounters;
// - the mid and the boss: the reference's encounters with normal rules (below).
// research/docs/FB_RUN_2026-11-11.md.
// vid -> its normal stats (made on first use: no Godot value at load time)
Dictionary &fb_species() {
	static Dictionary *species = nullptr;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag species_once;
	std::call_once(species_once, [] {
		species = new Dictionary();
		const String path = "res://data/world/fb_run/normal-stats.json.gz";
		if (FileAccess::file_exists(path)) {
			PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
			std::string err;
			Variant data = py::json_loads(raw, &err);
			if (err.empty() && data.get_type() == Variant::DICTIONARY) {
				*species = ((Dictionary)data).get("species", Dictionary());
			}
		}
	});
	return *species;
}

// The normal Crossbeast and boss rules. MEASURED from the friend's first normal
// boss fight (research/docs/FB_RUN_2026-11-11.md): the Dino's phase 36 s, its calls
// 11.7 s in and 24.4 s apart, debris hits 5; the Crossbeast 500 hp (its
// required damage, as the Elite's 1000 is its 1000 hp). INFERRED: the damage
// gates half the Elite's (never binding in that fight; every measured normal
// hit is half the Elite's), the Dino's body hit 15 (half of 30).
// 2026-11-11 ("finish the ai"; research/docs/EFB_AI_2026-11-11.md): the
// normal FB's thrown shots fly slower than the Elite's (MEASURED, live speed
// FB / EFB, p50: axe 0.82 (69 shots), boomerang 0.76 (39), the Crossbeast's
// seed 0.67 (13)); each takes its path at that pace (speeds x k, gravity and
// a boomerang's turn x k^2).
// 2026-11-21 (research/docs/FB_RUN_2026-11-21.md; the friend's 2 more normal
// boss fights, read against the 2 Elite fights of the same batch, where the
// reference's rules hold to the tick: the final horn 41.98 s after the first,
// 60 - 18; the Dino gone 60.0 s after it stood up): MEASURED upper bounds, the
// fastest of the 3 normal fights: the horn phase ended (its final horn) 30.6 s
// after its first horn, so its minimum is at most 18 + 30.6 (48, not 78: the
// first fight's "78 s" was its final horn's time from the room's entry); the
// first horn came 30.3 s after entry, so the body phase lasts at most 12.3 s
// (12, not the Elite's 20); waves of up to 15 mite balls (8-15 over 12
// waves, not 12). The Dino stood 37.1 and 37.4 s (min 36 holds); its calls
// came 10.4 and 24.7 s in, 16.7 s apart (11.7 / 24.4 kept: not one clock).
void fb_rules(Dictionary entities, const std::string &path) {
	auto set = [](Dictionary group, const char *key, const Variant &value) {
		if (!group.is_empty()) {
			group[key] = value;
		}
	};
	auto scale = [](Dictionary group, const char *key, double k) {
		if (group.has(key)) {
			group[key] = (double)group[key] * k;
		}
	};
	if (path == "maps/ice_mid/entities.json") {
		set(entities.get("boss", Dictionary()), "required_damage", (int64_t)500);
		Dictionary fire = entities.get("fire", Dictionary());
		for (const char *key : { "seed_vx_limit", "seed_up_min", "seed_up_max" }) {
			scale(fire, key, .67);
		}
		scale(fire, "gravity_px_s2", .67 * .67);
	} else if (path == "maps/ice_boss/entities.json") {
		Dictionary projectile = entities.get("projectile", Dictionary());
		scale(projectile, "axe_px_s", .82);
		scale(projectile, "axe_up_px_s", .82);
		scale(projectile, "axe_gravity_px_s2", .82 * .82);
		scale(projectile, "rang_px_s", .76);
		scale(projectile, "rang_accel_px_s2", .76 * .76);
		Dictionary small = entities.get("small", Dictionary()), large = entities.get("large", Dictionary());
		set(small, "body_damage", (int64_t)1000);
		set(small, "body_min_s", (int64_t)12);
		set(small, "horn_damage", (int64_t)1000);
		set(small, "horn_min_s", (int64_t)48);
		set(small, "wave_size", (int64_t)15);
		set(large, "required_damage", (int64_t)2000);
		set(large, "min_s", (int64_t)36);
		set(large, "summon_first_s", 11.7);
		set(large, "summon_interval_s", 24.4);
		set(large, "hitboxdamage", (int64_t)15);
		set(entities.get("projectile", Dictionary()), "debris_damage", (int64_t)5);
	}
}

// the archive's Frozen Blight files read with the normal values
void fb_stats(Variant &value, const std::string &path) {
	if (path.rfind("maps/efb_run/", 0) != 0 && path.rfind("maps/ice_mid/", 0) != 0 && path.rfind("maps/ice_boss/", 0) != 0) {
		return;
	}
	// (the module generator's pools: fb_run never generates a room)
	if (path.rfind("maps/efb_run/modules/", 0) == 0) {
		return;
	}
	Dictionary species = fb_species();
	static const char *const STATS[] = { "hitpoints", "maxhitpoints", "damage", "hitboxdamage", "armor" };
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
			// the reference's (Elite) rooms' zone: the normal Frozen Blight's,
			// as its recordings say (zone ice)
			for (const char *zone : { "zone", "zone_" }) {
				if (d.get(zone, Variant()) == Variant(String("iceHard"))) {
					d[zone] = String("ice");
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
		fb_rules(value, path);
	}
}

class FbRun : public WorkerRun {
public:
	explicit FbRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open_variant("reference.zip", "fb", fb_stats);
		owned = std::make_unique<EfbWorker>(archive,
				std::make_unique<EfbRunPack>(archive, "res://data/world/fb_run/retail-floors.json.gz", true), seed);
		worker = owned.get();
	}
	std::unique_ptr<EfbWorker> owned;
};

} // namespace

FULLRUN_REGISTER("efb_run", EfbRun, true)
FULLRUN_REGISTER("fb_run", FbRun, true)

} // namespace fullrun
