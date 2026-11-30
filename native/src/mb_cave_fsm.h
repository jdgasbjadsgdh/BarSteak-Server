#pragma once

// The Fungus Cave runs' enemies (game/scripts/missions/cave_fsm.gd, and the
// machine driving in full_run_efc.gd) in native code: lane MB module MB13.
// The live Elite and normal Fungus Cave runs (efc_run, fc_run) are not kernel
// runs: these machines are their server. For the no-Godot server.
//
// cavefsm::Room is engine-free (Variant containers, Vector2/Rect2 math and
// RandomNumberGenerator only). It holds every machine (all 18 species of
// cave_fsm.gd in one struct, field for field) and the room's part of
// full_run_efc.gd (populate, step, on_damage, on_native_destroy's machine
// part, spawn, solid_at, ground_at, clear_line). Everything it asks of the
// room goes through cavefsm::World: the terrain (WorldHost.terrain_overlaps
// with a 0.5 px box), the objects it reads (existence, props), and its
// effects (create, set_props, move_to_mp, anim, destroy) and the drop roll
// (`native_destroyed`, full_run_efc.gd drop_for). A World applies each
// effect at once, so a machine reads what it wrote as the script does.
//
// The standalone server gives Room a World over its own object store
// (RunObjects), recording each effect for the clients. (Until 2026-11-29 a
// Godot class, CaveFsmNative, also ran a Room on the GDScript WorldHost.)
//
// Float rules (as GDScript): Vector2 parts are real_t (float); scalar math
// on them is double, so parts are promoted before arithmetic.
// Script reference: cave_fsm.gd's machines and full_run_efc.gd's driving
// (BARSTEAK_GLUE_NATIVE=0, or a library without the class);
// tools/cave_fsm_native_verify.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <map>
#include <memory>
#include <vector>

namespace cavefsm {

constexpr double TICK = 50.0;
constexpr double GRAVITY = 660.0;
constexpr double FALL_MAX = 312.0;
constexpr double WIRE = 131.072;
constexpr double STEP = 6.0;
constexpr double WAKE_RANGE = 1400.0;
constexpr double LOOK_MIN = 487.0;
constexpr double LOOK_MAX = 555.0;
constexpr double MP = 512.0;
constexpr int64_t REASON_INTERNAL = 1;
constexpr int64_t REASON_HITPOINTS = 2;
constexpr int64_t REASON_BLOCKED = 5;

// A player as the machines see one (full_run_efc.gd _targets: the hurt box,
// logical px; `key` stands for the node).
struct Target {
	godot::Variant key;
	godot::Rect2 box;
};

class World {
public:
	virtual ~World() {}
	// WorldHost.get_object(id) != null
	virtual bool exists(int64_t id) = 0;
	// the live object's props (empty when none)
	virtual godot::Dictionary props(int64_t id) = 0;
	// WorldHost.objects' ids, in its order
	virtual godot::Array object_ids() = 0;
	// is_instance_valid(target.node) for a Target's key (the Thrower keeps
	// its target past the step that gave it)
	virtual bool target_valid(const godot::Variant &key) = 0;
	// WorldHost.terrain_overlaps(Rect2(point, (0.5, 0.5)), solid_only) is not empty
	virtual bool terrain_at(const godot::Vector2 &point, bool solid_only) = 0;
	virtual void create(int64_t id, const godot::Dictionary &props) = 0;
	virtual void set_props(int64_t id, const godot::Dictionary &values) = 0;
	virtual void move_to_mp(int64_t id, double xmp, double ymp, int64_t dt_ms) = 0;
	virtual void anim(int64_t id, int64_t anim_id, int64_t ms) = 0;
	virtual void destroy(int64_t id, int64_t reason) = 0;
	// full_run_efc.gd on_native_destroy's tail: the drop for a machine the
	// room lost (after its own `destroyed`)
	virtual void native_destroyed(int64_t id, int64_t reason, const godot::String &vid, const godot::Vector2 &pos, const godot::Vector2 &size,
			bool no_drop) = 0;
};

enum Kind {
	NONE,
	DRILL_BAT,
	THROWER,
	PATROLLER,
	SWARMER,
	HOPPER,
	DARTER,
	ROLL_WORM,
	SPORE_SHROOM,
	SPAWNER,
	GLOBE,
	DRIP_SLIME,
	SLIME,
	DROPLET,
	KING_NATIVE,
	WALL_WORM,
	SHUTTER,
};

struct Lid {
	int64_t id;
	godot::Vector2 home;
	double sign;
};

class Room;

struct Machine {
	Room *room = nullptr;
	Kind kind = NONE;
	int64_t oid = 0;
	godot::String vid;
	godot::Vector2 pos, size, vel, home;
	int64_t facing = 0;
	godot::String state;
	double state_ms = 0.0;
	double sleep_ms = 0.0;
	bool on_ground = false;
	bool no_drop = false;
	godot::Ref<godot::RandomNumberGenerator> rng;
	double acc = 0.0;
	godot::Vector2 sent = godot::Vector2(INFINITY, INFINITY);
	double clock = 0.0;
	double turned_ms = -mb::INF;
	bool placed = false;
	// species
	int64_t spears = 1;          // Thrower
	bool has_target = false;     // Thrower.target
	godot::Variant target_key;
	double speed = 0.0;          // Patroller (walk), Darter
	bool lunge = false;          // Hopper
	godot::Vector2 heading = godot::Vector2(1, 0); // Darter
	std::vector<Lid> lids;       // SporeShroom
	bool puffed = false, shut = false;
	bool darter = false;         // Spawner
	double drip_ms = 0.0, warn_ms = 0.0, left = 0.0; // DripSlime
	int64_t lost = 0;            // Slime
	int64_t act = 0;             // KingNative, WallWorm
	int64_t fired = 0;           // KingNative
	bool spat = false;           // WallWorm
	bool out = false;            // Shutter

	World &world() const;
	void setup(int64_t id, const godot::String &kind_vid);
	void start();
	void tick(double dt_ms, const std::vector<Target> &targets);
	bool awake(const std::vector<Target> &targets) const;
	void think(const std::vector<Target> &targets);
	void damaged(int64_t dealt);
	void destroyed(int64_t reason);
	void gone();
	void claim_lids();
	void enter(const godot::String &next, double sleep = 0.0);
	godot::Vector2 centre() const { return pos + size * 0.5; }
	double dir() const { return facing == 180 ? -1.0 : 1.0; }
	void push();
	void face(int64_t f);
	bool turn_back();
	void look_again();
	void face_point(double x);
	void pose(int64_t p);
	void anim(int64_t id, int64_t ms);
	void props(const godot::Dictionary &values);
	int64_t spawn_at(const godot::String &child, const godot::Vector2 &offset, const godot::Vector2 &child_size,
			const godot::Dictionary &extra = godot::Dictionary());
	const Target *nearest(const std::vector<Target> &targets) const;
	godot::Vector2 offset_to(const Target &t) const { return t.box.get_center() - centre(); }
	bool sees(const Target &t) const;
	double surface(double x, double y_from, double depth);
	bool wall_at(double x);
	bool edge_ahead();
	bool wall_ahead();
	godot::String walk(double dt);
	godot::String walk_inner(double dt);
	void settle();
	bool kill_if_spent();
	// species thinks
	void think_drill_bat(const std::vector<Target> &targets);
	void think_thrower(const std::vector<Target> &targets);
	void release();
	void think_patroller();
	void think_swarmer(const std::vector<Target> &targets);
	void think_hopper();
	void think_darter(const std::vector<Target> &targets);
	void think_roll_worm(const std::vector<Target> &targets);
	void think_spore_shroom();
	void set_lids(bool open);
	void think_spawner(const std::vector<Target> &targets);
	void think_globe();
	void think_drip_slime(const std::vector<Target> &targets);
	bool ceiling_ahead(double step);
	void drip();
	void think_slime(const std::vector<Target> &targets);
	void droplet();
	void think_droplet();
	void think_king(const std::vector<Target> &targets);
	void think_wall_worm(const std::vector<Target> &targets);
	void think_shutter();
};

class Room {
public:
	World *world = nullptr;
	godot::Dictionary templates;
	int64_t seed = 0;
	int64_t next_id = 0;
	double time_ms = 0.0;
	bool populating = false;
	// machines in the order full_run_efc.gd's `machines` Dictionary keeps them
	std::map<int64_t, std::unique_ptr<Machine>> by_id;
	std::vector<int64_t> order;
	// machines the room let go of, kept until the next step: one may still be
	// running (kill_if_spent ends its own machine)
	std::vector<std::unique_ptr<Machine>> dead;

	// the vid's machine, or nothing (CaveFsm.make)
	static Kind kind_of(const godot::String &vid);
	Machine *make(const godot::String &vid, int64_t oid);
	void erase(int64_t oid);
	// erase, keeping the machine alive in `dead`; the machine
	Machine *release(int64_t oid);
	Machine *machine(int64_t oid) const;
	// full_run_efc.gd populate: objects [[id, props], ...] (recipe.world.objects)
	void populate(const godot::Array &objects, int64_t room_seed, int64_t first_id);
	void step(double dt, const std::vector<Target> &targets);
	void damaged(int64_t oid, int64_t dealt);
	// full_run_efc.gd on_native_destroy (the machine's part, then the drop)
	void native_destroy(int64_t oid, int64_t reason);
	int64_t spawn(const godot::String &vid, const godot::Vector2 &at, const godot::Dictionary &extra);
	bool solid_at(const godot::Vector2 &p) { return world->terrain_at(p, true); }
	bool ground_at(const godot::Vector2 &p) { return world->terrain_at(p, false); }
	bool clear_line(const godot::Vector2 &a, const godot::Vector2 &b);
};

// a machine's fields as the script's would read: {vid, state, pos, size,
// vel, facing, state_ms, sleep_ms, on_ground, no_drop, rng_state} (null: none)
godot::Variant view(const Machine *m);

} // namespace cavefsm

