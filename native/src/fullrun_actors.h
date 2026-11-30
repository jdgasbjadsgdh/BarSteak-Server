#pragma once

// The full-run worker's room host, in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
//
// - PlayerState, Bridge, Transport: game/runtime/full_map_worker.py's stand-ins
//   for the live bridge and the TCP server (live/bridge.py PlayerState);
// - ActorSession: localserver/maps/run_common/actors.py, the common actor
//   host every exploration room runs (wire clock, lifetimes, births, feedback);
// - SupplyDrops: localserver/supply.py with game_settings' default rates (the
//   worker has no settings file);
// - change / apply_progress: run_common/session.py;
// - Worker: FullRunWorker's activate / step / reply, for any run whose rooms
//   are Runtimes.
//
// Every value a reply can show is kept as Python keeps it (Variant: int vs
// float, dict order); positions are doubles, as Python's arithmetic is.

#include "fullrun_kernel.h"
#include "fullrun_py_random.h"
#include "fullrun_run.h"
#include "fullrun_wire.h"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fullrun {

// True while WorkerRun::generate_room activates a room only for its
// dynamic_ids: the room's session is never stepped, so work done only for
// play (the SC boss's first course) can wait.
extern thread_local bool generating_room;

namespace py {
// a == b as Python compares values (bool is an int, 1 == 1.0)
bool eq(const Variant &a, const Variant &b);
// int(v) of a number (toward zero)
int64_t to_int(const Variant &v);
} // namespace py

// live/bridge.py PlayerState
struct PlayerState {
	int64_t objid = 0, worldid = 0, xmp = 0, ymp = 0, wmp = 10 * 1024, hmp = 20 * 1024, hp = 0, maxhp = 0, facing = 1;
	bool alive = true;
	Dictionary raw;
	static PlayerState from(const Dictionary &values);
	// center(): (xmp + wmp // 2, ymp + hmp // 2), Python ints
	int64_t cx() const { return xmp + py::floordiv(wmp, (int64_t)2); }
	int64_t cy() const { return ymp + py::floordiv(hmp, (int64_t)2); }
};

// full_map_worker.Bridge
struct Bridge {
	OrderedMap<int64_t, PlayerState> players;
	Array events;
	Array commands;
	bool interact_key = false;
	int64_t focus = -1; // -1: None
	int64_t serial = 0;
	// snapshot(): the focused player, else the first; null when none
	const PlayerState *player() const;
	// request_player_teleport: a command for the game, acknowledged at once
	int64_t request_player_teleport(int64_t oid, int64_t player, const Array &point);
	Array poll_events();
};

class RoomInstance;

// full_map_worker.Transport: a sent Delta becomes reply events and is applied
// to the active room's snapshot
class Transport {
public:
	explicit Transport(std::shared_ptr<Layouts> p_layouts) : layouts(std::move(p_layouts)) {}
	std::shared_ptr<Layouts> layouts;
	Array output;
	// Opt-in original packets for a retail connection. Empty during every
	// existing Godot/offline run, so its events and snapshots stay identical.
	std::function<void(int, const godot::PackedByteArray &)> wire_sink;
	RoomInstance *instance = nullptr;
	std::string error;
	// _send_raw(kind 12)
	void send_delta(const godot::PackedByteArray &payload);
	// _send_raw(kind 20): a Chat message's npc_say
	void send_chat(const String &speaker, const String &text);
};

struct DumbRow;

// One actor row (actors.py ActorSession._row): id/objid, vid, props, pos, vel,
// hp, dead, creator, the wire birth, and the per-map tags controllers set.
struct Actor {
	int64_t id = 0;
	String vid;
	Dictionary props;
	double pos[2] = { 0.0, 0.0 };
	// whether pos is still the props' Python ints (run_generation's walk
	// counts ints only)
	bool pos_int[2] = { false, false };
	double vel[2] = { 0.0, 0.0 };
	Variant hp;
	bool dead = false;
	bool has_creator = false;
	int64_t creator = 0;
	int64_t wire_born_ms = 0;
	double born = 0.0;
	std::map<std::string, Variant> tags;
	// presentation once() state: key -> token (repr)
	std::map<std::string, std::string> once;
	// a row Dumb's actor host has decorated (dumb_common/actors.py rows)
	std::shared_ptr<DumbRow> dumb;
	bool tagged(const char *key) const {
		auto f = tags.find(key);
		return f != tags.end() && py::truthy(f->second);
	}
	Variant tag(const char *key) const {
		auto f = tags.find(key);
		return f == tags.end() ? Variant() : f->second;
	}
	double w() const;
	double h() const;
};

class ActorSession;

// An ActorSession's enemies or mechanics (the factories' controllers)
class Controller {
public:
	virtual ~Controller() = default;
	virtual void prepare() {}
	virtual void step(double dt) {}
	virtual bool feedback(const Dictionary &event) { return false; }
	virtual bool expire(int64_t oid) { return false; }
	virtual Dictionary status() = 0;
	virtual bool add_actor(int64_t oid) { return false; }
	virtual bool interact(int64_t oid, const PlayerState *player) { return false; }
	virtual void teleport_feedback(const Dictionary &event) {}
	virtual bool has_teleport_feedback() const { return false; }
	// mechanics._teleport_press(player), which the worker calls for each
	// player before the interactions, when the mechanics have one
	virtual bool has_teleport_press() const { return false; }
	virtual void teleport_press(const PlayerState *player) {}
	// run_generation.runtime_terrain_ids over this controller's attributes
	virtual void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const {}
};

// The map's presentation (cues on births)
class Presentation {
public:
	virtual ~Presentation() = default;
	virtual void body_created(int64_t oid) {}
};

// supply.py SupplyDrops with game_settings' defaults for the map
class SupplyDrops {
public:
	SupplyDrops(Transport *p_server, std::string *p_error, std::string p_map, PyRandom p_rng) :
			server(p_server), error(p_error), map_id(std::move(p_map)), rng(p_rng) {}
	// supply.py's rng=None: random.Random(None), seeded from the OS
	static PyRandom os_random();
	Transport *server;
	std::string *error;
	// the worker's own rate policy for a map, when it installs one
	// (full_map_worker.install_eff_drop_policy)
	std::function<std::pair<double, std::vector<std::pair<int64_t, double>>>()> rates_hook;
	std::string map_id;
	PyRandom rng;
	Array pending;
	// (item, probability) rows
	std::vector<std::pair<int64_t, double>> outcomes(const std::vector<std::pair<int64_t, double>> &extra = {}) const;
	Variant killed(double x, double y, const std::vector<std::pair<int64_t, double>> &extra = {});
	void flush();
	// game_settings.supply_rates(load(), map_id): (chance, table)
	static std::pair<double, std::vector<std::pair<int64_t, double>>> rates(const std::string &map_id);
};

// actors.py ActorSession
class ActorSession : public Runtime {
public:
	using Factory = std::function<std::unique_ptr<Controller>(ActorSession *)>;
	using PresentationFactory = std::function<std::unique_ptr<Presentation>(ActorSession *)>;

	ActorSession(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string map_id,
			const Factory &enemies_factory, const Factory &mechanics_factory, const PresentationFactory &presentation_factory);

	Transport *server;
	RoomInstance *instance;
	Bridge *bridge;
	Pack *pack;
	Dictionary recipe;
	std::string map_id;
	std::shared_ptr<Layouts> layouts;
	int64_t worldid = 1;
	DeltaBatch batch;
	PyRandom rng;
	double room_time = 0.0;
	double frame_start = 0.0;
	double wire_ms = 0.0;
	int64_t sent_ms = 0;
	int64_t wire_end_ms = 0;
	int64_t slice_ms = 0;
	bool in_step = false;
	std::map<int64_t, Dictionary> pending_creates; // oid -> its create update (shared)
	std::vector<int64_t> pending_order;
	OrderedMap<int64_t, int64_t> lifetimes;
	int64_t frames = 0;
	String phase = "exploring";
	const PlayerState *player = nullptr;
	// players: the bridge's, by objid
	std::vector<const PlayerState *> players;
	std::set<int64_t> retired;
	OrderedMap<int64_t, Actor> actors;
	int64_t next_id = 0;
	std::unique_ptr<SupplyDrops> supplies;
	std::unique_ptr<Presentation> presentation;
	std::unique_ptr<Controller> enemies, mechanics;
	std::string error;
	// a map's abilities' geometry epoch and cached solids (efb_run/abilities.py
	// changed / solids: keyed by room_time, actor count, next id, epoch)
	int64_t geometry_epoch = 0;
	struct Solid {
		int64_t oid;
		double x, y, w, h;
	};
	struct SolidsCache {
		bool valid = false;
		double time = 0;
		size_t count = 0;
		int64_t next_id = 0, epoch = 0;
		std::vector<Solid> rows;
	} solids_cache;

	Actor *actor(int64_t oid) { return actors.find(oid); }
	// pack.props(vid), else the session's own templates
	Dictionary template_props(const String &vid);
	int64_t create(const String &vid, double x, double y, int64_t creator = 0, const Dictionary &changes = Dictionary());
	void set_wire_birth(int64_t oid, int64_t born_ms);
	void created_at_end(int64_t oid);
	// wire_lifetime_due: -1 None, 0 False, 1 True
	int wire_lifetime_due(int64_t oid) const;
	bool unlock(const String &key);
	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native = false);
	void feedback(const Dictionary &event);
	void step(double dt) override;
	Dictionary status() override;
	DeltaBatch *delta_batch() override { return &batch; }
	void actor_prop(int64_t oid, const String &field, const Variant &value) override;
	Controller *mechanics_controller() override { return mechanics.get(); }
	void set_bridge(Bridge *p_bridge) override { bridge = p_bridge; }
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		enemies->terrain_ids(terrain, out);
		mechanics->terrain_ids(terrain, out);
	}
	Dictionary normalize(const String &type, const Variant &value);

public: // the reconnect reconcile (sc_run ScRunLiveSession.initial_snapshot) expires lifetimes too
	void finalize_birth_offsets();
	void expire_lifetimes();
	void expire_actor(int64_t oid);
};

// run_common/session.py change(instance, oid, field, value, emit)
void change(RoomInstance *instance, int64_t oid, const String &field, const Variant &value, bool emit);
// RunLiveSession.apply_progress
void apply_progress(LevelRun *run, RoomInstance *instance, bool emit);
// RunLiveSession.initial_snapshot (prepare_document: as given)
bool initial_snapshot(const std::shared_ptr<Layouts> &layouts, LevelRun *run, RoomInstance *instance, std::string *error,
		const std::function<void(Dictionary &)> &prepare_document = nullptr);

// full_map_worker.FullRunWorker, for one map whose rooms are Runtimes
class Worker {
public:
	Worker(std::string map_id, std::shared_ptr<Archive> archive, std::unique_ptr<Pack> pack, int64_t seed);
	virtual ~Worker() = default;

	std::string map_id;
	std::shared_ptr<Archive> archive;
	std::shared_ptr<Layouts> layouts;
	std::unique_ptr<LevelRun> run;
	std::map<std::string, std::unique_ptr<Bridge>> bridges;
	Bridge *bridge = nullptr;
	Transport server;
	std::string role = "entry";
	int64_t sequence = 0;
	std::set<std::string> wrappers;
	std::string error;

	// the room's runtime (session.create_runtime)
	virtual std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) = 0;
	// wrapper.encounter_finished()
	virtual bool encounter_finished(RoomInstance *instance) { return false; }
	// session.prepare_document (RunLiveSession: the document as given)
	virtual void prepare_document(RoomInstance *instance, Dictionary &document) {}
	// run_generation.runtime_terrain_ids(instance.runtime, recipe)
	virtual Array dynamic_ids(RoomInstance *instance);
	// run_generation.generate_room's map-specific touches to the compiled recipe
	virtual void compile_room(RoomInstance *instance, Dictionary &compiled) {}
	// true: this room's runtime was written for 1/60 s steps and runs a longer
	// command (a 20 Hz world tick's 50 ms) as that many of them (step,
	// fullrun_step60.h); false: it takes the whole slice (it substeps itself,
	// or is time-based throughout)
	virtual bool steps60(RoomInstance *instance) { return false; }

	// FullRunWorker.activate (resume: a revisit reconciles its absence)
	virtual Dictionary activate(const String &role, bool reply = true, bool resume = true);
	Dictionary step(const Dictionary &command);
	Dictionary reply(bool initial = false);
	// the worker's map-specific work after a room's step (sc_run's timer,
	// Gens and collapse), its progress pass, and what follows it
	virtual void after_runtime_step(RoomInstance *instance) {}
	virtual void progress(RoomInstance *instance, bool emit) { apply_progress(run.get(), instance, emit); }
	virtual void after_progress(RoomInstance *instance) {}
	// reply()'s map-specific fields and commands
	virtual void decorate_reply(Dictionary &result, Array &commands, RoomInstance *instance, bool initial) {}
	// Run::sync: the run's shared state from its other room hosts
	virtual Dictionary sync(const Dictionary &command) {
		Dictionary out;
		out["ok"] = true;
		out["op"] = "run_sync";
		return out;
	}
};

// A run whose rooms a Worker hosts: the worker's five operations
// (run_generation.descriptor / generate_room, FullRunWorker.activate / step)
class WorkerRun : public Run {
public:
	Worker *worker = nullptr;
	Worker *retail_worker() override { return worker; }
	// generation only: the room runtime is not ported yet, so generate_room
	// cannot activate the room for its dynamic_ids
	bool runtime_pending = false;
	// roles whose runtime is not ported yet (their dynamic_ids wait too)
	std::set<std::string> pending_roles;

	// run_generation.descriptor
	Dictionary init_generation() override {
		Dictionary descriptor;
		descriptor["schema"] = (int64_t)2;
		descriptor["map"] = py::str(worker->map_id);
		descriptor["generation"] = "lazy-source-v1";
		descriptor["seed"] = worker->run->seed;
		descriptor["roles"] = worker->run->pack->room_names().duplicate(false);
		descriptor["typed_route"] = worker->run->pack->plan();
		descriptor["dynamic_templates"] = plain(py::deepcopy(worker->run->pack->dynamic_templates()));
		Dictionary out;
		out["ok"] = true;
		out["descriptor"] = descriptor;
		Array generated;
		for (const std::string &role : worker->run->rooms.order) {
			generated.push_back(py::str(role));
		}
		out["generated_roles"] = generated;
		return out;
	}
	// run_generation.generate_room (dynamic_ids wait for the runtime)
	Dictionary generate_room(const String &role) override {
		if (!worker->run->pack->room_names().has(role)) {
			return failure("Unknown numbered room: " + role);
		}
		RoomInstance *instance = worker->run->room(py::utf8(role));
		if (instance == nullptr) {
			return failure(py::str(worker->run->error));
		}
		Dictionary recipe = instance->recipe;
		Dictionary compiled;
		Array keys = recipe.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			String k = keys[i];
			if (k != "world" && k != "objects") {
				compiled[k] = py::deepcopy(recipe[k]);
			}
		}
		compiled["world"] = world_document(recipe);
		compiled["source_seed"] = instance->seed;
		worker->compile_room(instance, compiled);
		if (!worker->error.empty()) {
			return failure(py::str(worker->error));
		}
		if (runtime_pending || pending_roles.count(py::utf8(role))) {
			compiled["dynamic_ids"] = Array();
		} else {
			generating_room = true;
			Dictionary activated = worker->activate(role);
			generating_room = false;
			if (!(bool)activated.get("ok", false)) {
				return activated;
			}
			compiled["dynamic_ids"] = worker->dynamic_ids(instance);
		}
		Dictionary out;
		out["ok"] = true;
		out["role"] = role;
		out["recipe"] = compiled;
		Array generated;
		for (const std::string &r : worker->run->rooms.order) {
			generated.push_back(py::str(r));
		}
		out["generated_roles"] = generated;
		return out;
	}

	// run_generation.readable
	static Variant readable(const Variant &value) {
		if (value.get_type() == Variant::DICTIONARY) {
			Dictionary d = value;
			if (d.size() == 1 && d.has("raw")) {
				std::vector<uint8_t> raw = py::b64decode(d["raw"]);
				return String::utf8((const char *)raw.data(), (int64_t)raw.size());
			}
			Dictionary out;
			Array keys = d.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				out[keys[i]] = readable(d[keys[i]]);
			}
			return out;
		}
		if (value.get_type() == Variant::ARRAY) {
			Array a = value, out;
			for (int64_t i = 0; i < a.size(); i++) {
				out.push_back(readable(a[i]));
			}
			return out;
		}
		return value;
	}

	// run_generation.world_document
	Dictionary world_document(const Dictionary &recipe) {
		Dictionary world = recipe["world"];
		Dictionary props = py::truthy(world.get("worldprops_", Variant())) ? ((Dictionary)world["worldprops_"]).duplicate(false) : Dictionary();
		Variant decoration = props.get("decoration_", Dictionary());
		props.erase("decoration_");
		Dictionary out;
		out["map"] = py::str(worker->map_id);
		out["props"] = readable(plain(props));
		out["decoration"] = readable(plain(decoration));
		out["spawn"] = (int64_t)((Dictionary)recipe["metadata"])["spawn_marker_id"];
		Dictionary objects = recipe["objects"];
		Array ids = py::sorted(objects.keys());
		Array rows;
		for (int64_t i = 0; i < ids.size(); i++) {
			Array row;
			row.push_back((int64_t)ids[i]);
			row.push_back(plain(objects[ids[i]]));
			rows.push_back(row);
		}
		out["objects"] = rows;
		return out;
	}
	Dictionary activate(const String &role) override { return worker->activate(role); }
	Dictionary step(const Dictionary &command) override { return worker->step(command); }
	Dictionary sync(const Dictionary &command) override { return worker->sync(command); }
};

// run_generation.runtime_terrain_ids' visit() over a Python-shaped value:
// int dict keys, ints under *_id / objid / id keys, ints in lists
void terrain_visit(const Variant &value, const std::set<int64_t> &terrain, std::set<int64_t> &out);

// ints of a recipe's terrain (terraintype 1 or 2)
std::set<int64_t> recipe_terrain(const Dictionary &recipe);

} // namespace fullrun
