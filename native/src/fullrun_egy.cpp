// The Elite Graveyard's full run (localserver/maps/egy_run), in C++
// (research/docs/EGY_RUN_CPP_PORT.md): what game/runtime/full_map_worker.py
// does for egy_run, on sc_reference.zip (the archive the worker reads for
// EGY). The worker hosts only the exploration rooms' environment -- the
// enemies' AI, the mid (hulk_mid) and the boss are Godot's own
// (scripts/missions/full_run_egy.gd, hulk_mid.gd, the egy_run@boss room).
//
// - EgyLevelRun: egy_run/run.py EgyRun (the three colour switches, the
//   mid, the boss gate, allows);
// - EgyWorker: FullRunWorker.activate / step for egy_run -- session.py's
//   _initial_snapshot and _progress, the switch progress each step brings,
//   and "EGY encounters must use Godot AI" for mid and boss.

#include "fullrun_actors.h"
#include "fullrun_egy_gen.h"
#include "fullrun_egy_live.h"
#include "fullrun_egy_run.h"
#include "fullrun_gen.h"
#include "fullrun_kernel.h"

using namespace godot;

namespace fullrun {

namespace {

const char *COLOURS[3] = { "green", "purple", "yellow" };

// egy_run/run.py EgyRun
class EgyLevelRun : public LevelRun {
public:
	EgyLevelRun(std::unique_ptr<Pack> p_pack, int64_t p_seed) : LevelRun(std::move(p_pack), p_seed) {}
	std::map<std::string, bool> activated = { { "green", false }, { "purple", false }, { "yellow", false } };
	bool mid_defeated = false;

	bool boss_open() const {
		for (auto &kv : activated) {
			if (!kv.second) {
				return false;
			}
		}
		return true;
	}

	bool allows(const Dictionary &link, const std::string &) override {
		Variant required = link.get("requires", Variant());
		if (required.get_type() == Variant::STRING) {
			std::string key = py::utf8(required);
			auto f = activated.find(key);
			if (f != activated.end() && !f->second) {
				return false;
			}
			if (key == "boss" && !boss_open()) {
				return false;
			}
			if (key == "mid" && !mid_defeated) {
				return false;
			}
		}
		if (link.get("destination", Variant()) == Variant("boss") && !boss_open()) {
			return false;
		}
		return true;
	}

	Dictionary status() override {
		Dictionary out;
		out["seed"] = seed;
		out["room"] = py::str(current);
		out["entry"] = py::str(entry);
		Dictionary switches;
		for (const char *c : COLOURS) {
			switches[c] = activated[c];
		}
		out["switches"] = switches;
		out["bossGateOpen"] = boss_open();
		out["midDefeated"] = mid_defeated;
		out["completed"] = completed;
		out["transitions"] = transitions;
		Dictionary visited;
		for (const std::string &role : rooms.order) {
			visited[py::str(role)] = rooms.find(role)->get()->visits;
		}
		out["visited"] = visited;
		return out;
	}
};

class EgyWorker : public Worker {
public:
	// `map`: the run's id (the normal Graveyard's, gy_run: fullrun_gy.cpp)
	EgyWorker(std::shared_ptr<Archive> a, std::unique_ptr<Pack> pack, int64_t seed, const char *map = "egy_run") :
			Worker(map, a, std::move(pack), seed) {
		std::unique_ptr<Pack> owned = std::move(run->pack);
		run = std::make_unique<EgyLevelRun>(std::move(owned), seed);
	}

	EgyLevelRun *egy() { return static_cast<EgyLevelRun *>(run.get()); }

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		std::string err;
		std::unique_ptr<Runtime> runtime = egy::exploration(&server, instance, bridge, run->pack.get(), &err);
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}

	// session._initial_snapshot: the recipe's own world, the boss's turrets out
	bool initial_snapshot(RoomInstance *instance, std::string *err) {
		if (instance->snapshot) {
			return true;
		}
		Dictionary document = py::deepcopy(instance->recipe["world"]);
		document["worldid_"] = (int64_t)2;
		Dictionary state = document["worldstate_"];
		Dictionary server_world = state["serverworld_"];
		server_world["ownerid_"] = (int64_t)1;
		state["clientworld_"] = Array();
		if (instance->role == "boss") {
			Array objects = server_world["obj_"], kept;
			for (int64_t i = 0; i < objects.size(); i++) {
				Dictionary props = ((Dictionary)objects[i])["props_"];
				if (props.get("vid_", Variant()) != Variant("hulk.bossgunturret")) {
					kept.push_back(objects[i]);
				}
			}
			server_world["obj_"] = kept;
		}
		instance->snapshot = std::make_unique<WorldSnapshot>(layouts, document);
		if (!instance->snapshot->error.empty()) {
			*err = instance->snapshot->error;
			return false;
		}
		egy_progress(instance, false);
		return true;
	}

	// session._progress: persistent switch/gate progress on the room's world
	void egy_progress(RoomInstance *instance, bool emit) {
		WorldSnapshot *snapshot = instance->snapshot.get();
		if (snapshot == nullptr) {
			return;
		}
		Runtime *runtime = instance->runtime.get();
		ActorSession *actors = dynamic_cast<ActorSession *>(runtime);
		DeltaBatch *batch = (emit && runtime != nullptr) ? runtime->delta_batch() : nullptr;
		EgyLevelRun *r = egy();
		Dictionary switches = instance->recipe.get("switches", Dictionary());
		Dictionary links = instance->recipe.get("links", Dictionary());
		std::vector<ObjKey> keys(snapshot->objects.order);
		for (const ObjKey &key : keys) {
			if (key.first != 1) {
				continue;
			}
			int64_t oid = key.second;
			WorldSnapshot::Object *obj = snapshot->objects.find(key);
			if (obj == nullptr) {
				continue;
			}
			String vid = obj->props.get("vid_", "");
			if (instance->role == "hall") {
				String last = vid.length() > 0 ? vid.substr(vid.length() - 1, 1) : String();
				const char *colour = last == "1" ? "green" : last == "2" ? "purple" : last == "3" ? "yellow" : nullptr;
				if (vid.begins_with("hulk.forcefield") && colour != nullptr && r->activated[colour]) {
					snapshot->retire(key);
					if (actors != nullptr) {
						actors->actors.pop(oid);
					}
					if (batch != nullptr) {
						batch->destroy(oid, 1, "INTERNAL", 0);
					}
				} else if (vid.begins_with("hulk.door") && colour != nullptr) {
					change(instance, oid, "interact", (int64_t)(r->activated[colour] ? 255 : 1), batch != nullptr);
				} else if (vid == "hulk.bossgate" || vid == "hulk.bossgateopen") {
					change(instance, oid, "vid", r->boss_open() ? "hulk.bossgateopen" : "hulk.bossgate", batch != nullptr);
					change(instance, oid, "interact", (int64_t)(r->boss_open() ? 1 : 0), batch != nullptr);
				}
			}
			Variant colour = switches.has(oid) ? switches[oid] : switches.get(String::num_int64(oid), Variant());
			if (py::truthy(colour)) {
				std::string c = py::utf8(colour);
				int number = c == "green" ? 1 : c == "purple" ? 2 : 3;
				bool enabled = c != "yellow" || r->mid_defeated;
				bool on = r->activated[c];
				bool inactive = on || !enabled;
				change(instance, oid, "vid", "hulk.switch" + String::num_int64(number) + (inactive ? "open" : ""), batch != nullptr);
				change(instance, oid, "interact", (int64_t)(on ? 255 : enabled ? 1 : 0), batch != nullptr);
			}
			Variant link = links.has(oid) ? links[oid] : links.get(String::num_int64(oid), Variant());
			if (py::truthy(link) && link.get_type() == Variant::DICTIONARY) {
				Variant requires = ((Dictionary)link).get("requires", Variant());
				if (requires == Variant("green") || requires == Variant("purple") || requires == Variant("yellow")) {
					bool enabled = r->allows(link, instance->role);
					change(instance, oid, "draw", enabled, batch != nullptr);
					change(instance, oid, "interact", (int64_t)(enabled ? 1 : 0), batch != nullptr);
				}
			}
		}
	}

	void progress(RoomInstance *instance, bool emit) override { egy_progress(instance, emit); }

	// FullRunWorker.activate for egy_run
	Dictionary activate(const String &role_in, bool want_reply = true, bool resume = true) override {
		if (!run->pack->room_names().has(role_in)) {
			return failure("ValueError: Unknown room: " + role_in);
		}
		std::string r = py::utf8(role_in);
		role = r;
		run->current = r;
		std::unique_ptr<Bridge> &slot = bridges[r];
		if (!slot) {
			slot = std::make_unique<Bridge>();
		}
		bridge = slot.get();
		RoomInstance *instance = run->room(r);
		if (instance == nullptr) {
			return failure(py::str(run->error));
		}
		server.instance = instance;
		if (!instance->runtime) {
			std::string err;
			if (!initial_snapshot(instance, &err)) {
				return failure(py::str(err));
			}
			if (r == "mid" || r == "boss") {
				return failure("ValueError: EGY encounters must use Godot AI");
			}
			instance->runtime = create_runtime(instance);
			if (!error.empty()) {
				return failure(py::str(error));
			}
			wrappers.insert(r);
		}
		progress(instance, true);
		return want_reply ? reply(true) : Dictionary();
	}

	// FullRunWorker.step's egy_run part, before the players: the run's
	// switches and mid as the game reports them
	Dictionary step_progress(const Dictionary &command) {
		String r = command.get("role", py::str(role));
		if (py::utf8(r) != role) {
			Dictionary activated = activate(r, false, false);
			if (activated.has("ok") && !(bool)activated["ok"]) {
				return activated;
			}
		}
		RoomInstance *instance = run->room(role);
		if (instance == nullptr || !instance->runtime) {
			return failure("AttributeError: the room has no runtime");
		}
		Dictionary progress_in = command.get("progress", Dictionary());
		Dictionary activated = progress_in.get("activated", Dictionary());
		Array colours = activated.keys();
		EgyLevelRun *e = egy();
		for (int64_t i = 0; i < colours.size(); i++) {
			std::string c = py::utf8(py::to_str(colours[i]));
			if (e->activated.count(c)) {
				e->activated[c] = py::truthy(activated[colours[i]]);
			}
		}
		if (progress_in.has("mid_defeated")) {
			e->mid_defeated = py::truthy(progress_in["mid_defeated"]);
		}
		egy_progress(instance, true);
		return Dictionary();
	}
};

class EgyRun : public WorkerRun {
public:
	explicit EgyRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open("sc_reference.zip");
		std::string error;
		std::unique_ptr<Pack> pack = egy::make_pack(archive, &error);
		owned = std::make_unique<EgyWorker>(archive, std::move(pack), seed);
		owned->error = error;
		worker = owned.get();
		// run_generation.generate_room: the mid and boss are Godot's; their
		// recipes carry no dynamic ids and the worker never activates them
		pending_roles = { "mid", "boss" };
	}

	// the normal Graveyard's run (fullrun_gy.cpp make_gy_run): its own
	// archive (sc_reference.zip with normal stats) and pack, the same worker
	EgyRun(int64_t seed, std::shared_ptr<Archive> archive, std::unique_ptr<Pack> pack, const std::string &error, const char *map) {
		owned = std::make_unique<EgyWorker>(archive, std::move(pack), seed, map);
		owned->error = error;
		worker = owned.get();
		pending_roles = { "mid", "boss" };
	}

	Dictionary init_generation() override {
		if (!owned->error.empty()) {
			return failure(py::str(owned->error));
		}
		return WorkerRun::init_generation();
	}

	Dictionary activate(const String &role) override {
		if (!owned->error.empty()) {
			return failure(py::str(owned->error));
		}
		return WorkerRun::activate(role);
	}

	Dictionary step(const Dictionary &command) override {
		Dictionary early = owned->step_progress(command);
		if (early.has("ok") && !(bool)early["ok"]) {
			return early;
		}
		return worker->step(command);
	}

	std::unique_ptr<EgyWorker> owned;
};

} // namespace

FULLRUN_REGISTER("egy_run", EgyRun, true)

std::unique_ptr<Run> egy_run_on(int64_t seed, std::shared_ptr<Archive> archive, std::unique_ptr<Pack> pack, const std::string &error,
		const char *map) {
	return std::make_unique<EgyRun>(seed, std::move(archive), std::move(pack), error, map);
}

} // namespace fullrun
