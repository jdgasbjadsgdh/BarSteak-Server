#pragma once

// Dumb's shared actor host and NPC law (localserver/maps/dumb_common:
// actors.py DumbActorHost, npcs.py, physics.py, scene.py; dumb_boss/scene.py
// DumbBossPack's data; dumb_wave/controller.py), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md). Positions in mp, as Dumb keeps
// them; arithmetic in the Python's order.
//
// A DumbHost is the Python host object: its virtual methods are the ones the
// map hosts override (eub_run/enemies.py ExplorationEnemies, the encounter
// sessions), and npcs.tick runs with the host's own fly/ground steps and
// parameters, as ExplorationEnemies rebinds it.

#include "fullrun_actors.h"
#include "fullrun_snapshot.h"

#include <limits>
#include <optional>

namespace fullrun {

constexpr double DUMB_INF = std::numeric_limits<double>::infinity();

// a Dumb row's own fields (DumbActorHost._add_actor), beside Actor's pos,
// vel, props, hp, vid
struct DumbRow {
	std::string kind = "static";
	double start[2] = { 0, 0 };
	double epoch = 0;
	Dictionary move;
	Variant ai; // dict or None
	bool npc = false;
	double sent[2] = { 0, 0 };
	double sent_at = 0, send_at = 0;
	bool has_expire = false;
	double expire = 0;
	int64_t facing = 0, pose = 0;
	double accel[2] = { 0, 0 };
	bool native_velocity = false;
	std::shared_ptr<NativeMotion> native_motion;
	int64_t native_motion_ms = 0;
	bool has_max_speed = false;
	double max_speed = 0;
	bool has_missile = false;
	double thrust = 0, turn_rate = 0;
	bool bounce = false;
	bool has_split = false;
	double split_origin[2] = { 0, 0 };
	int64_t rebound_count = 0;
	bool side_push = false;
};

// dumb_boss/scene.py DumbBossPack's data (archetypes, programs, animation
// points), as EubNpcPack binds it
struct DumbPack {
	Dictionary archetypes, programs, animations, scene, entities, templates;
	Dictionary owner_templates; // EubNpcPack: the run's dynamic templates first
	std::map<std::string, Dictionary> species_cache;
	Variant species_props(const String &species);
	Dictionary projectile_props(const String &key);
	// emit_points(...)[0]: (x, y), or false when the slot has no points
	bool first_emit_point(const String &vid, int64_t slot, double x, double y, double w, double h, int64_t facing, double *ox, double *oy,
			std::string *error);
};

// dumb_common/scene.motion_position
std::array<double, 2> motion_position(const double start[2], const Dictionary &move, double elapsed);
// dumb_common/scene.normalize (enum dicts {name, value} become the value)
Variant dumb_normalize(const Layouts &layouts, const String &type, const Variant &value, std::string *error);
// dumb_common/physics
std::optional<double> dumb_sweep_entry(const double start[2], const double end[2], const double size[2], const double rect[4]);
struct SweepContact {
	double fraction;
	std::vector<int> axes;
};
std::optional<SweepContact> dumb_sweep_contact(const double start[2], const double end[2], const double size[2], const double rect[4]);

// participants.active_players / nearest over the worker's bridge
const PlayerState *dumb_nearest(const Bridge *bridge, double x, double y);

class DumbHost {
public:
	virtual ~DumbHost() = default;

	OrderedMap<int64_t, Actor> *actors = nullptr;
	std::set<int64_t> *retired = nullptr;
	DeltaBatch *batch = nullptr;
	std::shared_ptr<Layouts> layouts;
	PyRandom *rng = nullptr;
	SupplyDrops *supplies = nullptr;
	const Bridge *bridge = nullptr;
	const PlayerState *player = nullptr;
	int64_t worldid = 1;
	DumbPack pack;
	// params.py (with the host's own overrides)
	Dictionary params;
	// actors.py npc_regions (dumb_boss: params.REGIONS; empty elsewhere)
	Dictionary npc_regions;
	OrderedMap<std::string, int64_t> counts;
	std::map<int64_t, std::set<int64_t>> drone_children;
	std::map<int64_t, int64_t> drone_parents;
	double bounds[4] = { 0, 0, 0, 0 };
	double npc_ceiling = 0, npc_floor = 0;
	bool has_ceiling = false;
	std::vector<std::array<double, 5>> walls;
	std::string error;
	// munitions_floor (DumbActorHost default 262144.)
	virtual double munitions_floor(Actor &row, double nx, double ny) { return 262144.; }

	// the host's clock
	virtual double room_time() const = 0;
	virtual double frame_start() const = 0;
	virtual int64_t &next_id() = 0;

	void count(const std::string &k);
	Actor *actor(int64_t oid) { return actors->find(oid); }
	DumbRow &d(Actor &row) { return *row.dumb; }

	// actors.py
	virtual int64_t offset(double at);
	Actor &base_add_actor(int64_t objid, const Dictionary &props, double at, const std::string &kind = "static", const Variant &hp = Variant(),
			const Variant &ai = Variant(), const double *vel = nullptr, const double *accel = nullptr);
	virtual Actor &add_actor(int64_t objid, const Dictionary &props, double at, const std::string &kind = "static", const Variant &hp = Variant(),
			const Variant &ai = Variant(), const double *vel = nullptr, const double *accel = nullptr) {
		return base_add_actor(objid, props, at, kind, hp, ai, vel, accel);
	}
	std::array<double, 2> position(int64_t objid, std::optional<double> at = std::nullopt);
	void move_row(int64_t objid, const Dictionary &move, double at);
	// _command for an ANIMPROPS / MOVE modify
	void command_modify(int64_t objid, int64_t prop, const Dictionary &decoded, double at);
	virtual void sync_actor(Actor &row, double at);
	virtual void retire(int64_t objid, const Variant &reason, double at, bool native = false) { base_retire(objid, reason, at, native); }
	void base_retire(int64_t objid, const Variant &reason, double at, bool native = false);
	virtual void npc_died(int64_t objid, Actor &row, double at, const Variant &reason);
	virtual void munitions_burst(Actor &row, double at) { base_munitions_burst(row, at); }
	void base_munitions_burst(Actor &row, double at);
	void drone_burst(Actor &row, double at);
	void projectile_explosion(const String &key, Actor &parent, double at);
	virtual void native_velocity(int64_t objid, double at);
	int64_t drone_child_count(int64_t parent) {
		auto f = drone_children.find(parent);
		return f == drone_children.end() ? 0 : (int64_t)f->second.size();
	}
	struct ShotArgs {
		bool has_position = false;
		double position[2] = { 0, 0 };
		bool has_vel = false;
		double vel[2] = { 0, 0 };
		bool has_accel = false;
		double accel[2] = { 0, 0 };
		Variant lifetime_ms;
		bool has_target = false;
		double target[2] = { 0, 0 };
		bool has_facing = false;
		int64_t facing = 0;
	};
	virtual std::optional<int64_t> spawn_shot(const String &key, int64_t creator, double at, ShotArgs args) { return base_spawn_shot(key, creator, at, args); }
	std::optional<int64_t> base_spawn_shot(const String &key, int64_t creator, double at, ShotArgs args);
	virtual Variant species_props(const String &species) { return pack.species_props(species); }
	std::optional<int64_t> spawn_npc(const String &species, double at, std::optional<std::array<double, 2>> position);
	void anim(int64_t objid, int64_t animid, int64_t time_ms, double at);
	bool set_pose(int64_t objid, int64_t pose, double at);
	virtual void step_dynamics(double start, double end) {
		step_npcs(start, end);
		step_projectiles(start, end);
	}
	void step_npcs(double start, double end);
	virtual void npc_tick(Actor &row, double dt, double at) { tick(row, dt, at); }
	virtual void step_projectiles(double start, double end) { base_step_projectiles(start, end); }
	void base_step_projectiles(double start, double end);
	void step_bounding(Actor &row, double dt, double end);
	void step_munitions(Actor &row, double dt, double end);
	bool outside(double x, double y, const Dictionary &props) const;
	bool blocked(double x, double y, const Dictionary &props) const;

	// the batch as the host wraps it (eub_run/enemies.py _Batch)
	virtual Dictionary batch_create(int64_t oid, const Dictionary &props, int64_t creatorid, int64_t offset) {
		return batch->create(oid, props, creatorid, offset);
	}
	virtual void batch_modify(int64_t oid, const Variant &key, const Variant &intval, const Variant &boolval, const Variant &stringval,
			const String &message_type, const Variant &message, int64_t offset) {
		batch->modify(oid, key, intval, boolval, stringval, message_type, message, offset);
	}
	virtual void batch_destroy(int64_t oid, const Variant &reason, int64_t offset) { batch->destroy(oid, worldid, reason, offset); }
	virtual void batch_move_to(int64_t oid, int64_t x, int64_t y, int64_t dt, int64_t offset) { batch->move_to(oid, x, y, dt, offset); }
	Dictionary wire_props(const Dictionary &props);

	// npcs.py
	void face(Actor &row, double dx, double at);
	std::vector<std::array<double, 5>> surfaces();
	std::pair<bool, bool> npcs_ground_step(Actor &row, double dt, double vx);
	virtual std::pair<bool, bool> ground_step(Actor &row, double dt, double vx) { return npcs_ground_step(row, dt, vx); }
	bool npcs_fly_step(Actor &row, double dt, double vx, double vy);
	virtual bool fly_step(Actor &row, double dt, double vx, double vy) { return npcs_fly_step(row, dt, vx, vy); }
	std::array<double, 2> muzzle(Actor &row, const String &key, int64_t direction);
	void fire(Actor &row, const String &key, double at, std::optional<int64_t> direction = std::nullopt);
	void announce(Actor &row, const Variant &key, int64_t anim_id, const Variant &emit, double at, double duration);
	bool acquire_target(Actor &row, const PlayerState &p, const Dictionary &spec, double at);
	void tick(Actor &row, double dt, double at);
	void note_npc_damage(Actor &row, double at);
	// npcs.tick reads these from its params global (the host may override)
	Dictionary tick_params;
};

// dumb_wave/controller.py DumbWaveController
class DumbWave {
public:
	DumbWave(const Dictionary &config, int64_t seed, double spawn_rate = 1.) : config(config), rng(seed), spawn_rate(spawn_rate) {}
	Dictionary config;
	PyRandom rng;
	double spawn_rate;
	double time = 0.;
	int64_t wave = 0, cycle = 0;
	std::string state = "waiting";
	Array events;
	std::set<int64_t> alive;
	int64_t pending = 0, issued = 0, created = 0;
	double next_spawn = DUMB_INF, until = DUMB_INF;
	bool has_last = false;
	int64_t last_number = 0;
	std::vector<int64_t> groups;
	size_t group_index = 0;
	Dictionary row;

	Array begin();
	Array step(double dt);
	void npc_created(int64_t id) {
		pending = std::max((int64_t)0, pending - 1);
		created += 1;
		alive.insert(id);
	}
	void npc_died(int64_t id) { alive.erase(id); }
	Dictionary status();

private:
	void emit(const Dictionary &e);
	int64_t pattern_wave(std::optional<int64_t> w = std::nullopt) const;
	double interval(std::optional<int64_t> w = std::nullopt) const;
	int64_t quota(std::optional<int64_t> w = std::nullopt) const;
	void countdown(int64_t w, double seconds);
	void title_tick();
	void start_wave();
	Array take() {
		Array e = events;
		events = Array();
		return e;
	}
};

} // namespace fullrun
