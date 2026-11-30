#pragma once

// A Graveyard run room's fight (game/scripts/missions/full_run_egy.gd, the
// FullRunEgy node, over the parts of EgyFight it uses) without the engine:
// lane W, module G4. It owns the room's mobs, drones and shots (G2, G3) and
// the physics space they move in, built as room.gd and WorldObject build
// their bodies (the room's static rects, the store's terrain objects as
// kinematic bodies); it answers what they ask of their fight from the
// room's players (target, late views, airborne); it steps them in
// full_run_egy.gd's order, rolls the drops, spawns the berserkers out of
// dead mechs and the engineers' drones, builds the wallers' walls through
// its host, and reports kills to the kernel as feedback.
//
// MEASURED (egy_fight.gd, retail_player.gd): a Godot enemy's touch and a
// shot's hit hurt no original client on the server (the client decides
// from the published boxes: RetailPlayer.take_damage ignores bullets, and
// hurt_player_in only counts), so `hurt_player_in` and `anyone_touching`
// are false here: nothing in the fight depends on them.
// Script reference: full_run_egy.gd, egy_fight.gd.

#include "egy_drones.h"
#include "egy_mobs.h"
#include "egy_shots.h"

#include <functional>

namespace egymob {

// A player as the fight sees one (a retail player: RemotePlayer's answers)
struct PlayerView {
	int64_t id = 0;
	Vector2 feet; // global_position (feet)
	Vector2 size = Vector2(13.0f, 31.0f); // current_size()
	bool targetable = true; // is_enemy_targetable()
	bool airborne = false; // is_airborne()
	// net_view_s meta (retail_game.gd: how late this client already sees the
	// room), < 0 for none
	double view_s = -1.0;
};

// What the fight asks of its run room (full_run_egy.gd's run_adapter and
// WorldHost): the wallers' walls are kernel-host objects.
class RoomHost {
public:
	virtual ~RoomHost() {}
	virtual bool object_exists(int64_t id) = 0;
	// WorldHost.terrain_overlaps(rect, solid_only) is not empty
	virtual bool terrain_overlaps(const Rect2 &rect, bool solid_only) = 0;
	virtual void create_object(int64_t id, const Dictionary &props) = 0;
	virtual void anim_object(int64_t id, int64_t anim, int64_t ms) = 0;
	// live hulk.wallsegment objects (full_run_egy.gd wall_count)
	virtual int64_t wall_count() = 0;
};

// full_run_egy.gd's mini-Seekers (its mini_ai: HulkMidMission's actors on
// its Controller), played by another module (lane MB, on lane MA's
// HulkController); the room calls it as full_run_egy.gd and FullRun do.
class MiniHost {
public:
	virtual ~MiniHost() {}
	// native_actor(command): the kernel's egy_actor command, at the fight's clock
	virtual void native_actor(const Dictionary &command, double clock) = 0;
	// _physics_process' minis part: set_players, then their own 1/60 s
	// steps over (from_clock, to_clock]
	virtual void step(double from_clock, double to_clock, const std::vector<PlayerView> &players) = 0;
	// FullRun.on_damage / on_native_destroy for one of its ids (it ignores
	// the others; the kernel's row goes as ever)
	virtual void on_damage(int64_t id, int64_t dealt) = 0;
	virtual void on_destroy(int64_t id, int64_t reason) = 0;
};

class Room : public Fight {
public:
	egyphys::Space space;
	RoomHost *host = nullptr;
	MiniHost *minis = nullptr; // not owned; null: no minis played
	// ShieldBlock.taken_at_end for a shot ending on a wall, the floor or
	// its time (the host's shields: lane R's ShieldPlay); unset: never
	std::function<bool(Shot &shot)> shield_at_end;
	double clock = 0.0;
	bool is_normal = false;
	bool won = false;
	int64_t seed_initial = -1; // EgyFight.initial_seed (full runs: -1)
	int64_t entity_counter = 0;
	Rect2 world_bounds;
	godot::Ref<godot::RandomNumberGenerator> rng, drop_rng;
	Pcg global;
	// the manifest's egy_policy and wall template (the wallers)
	Dictionary egy_policy, wall_template;

	// _mobs' children in order: a mob or a drone
	struct Actor {
		Mob *mob = nullptr;
		Drone *drone = nullptr;
	};
	std::vector<Actor> actors;
	std::vector<std::unique_ptr<Mob>> mob_store;
	std::vector<std::unique_ptr<Drone>> drone_store;
	std::vector<Mob *> group; // the mobs in tree order (the neighbours' wake)
	std::vector<std::unique_ptr<Shot>> shots;
	int64_t next_local = 1; // ids for what the fight makes (mobs, drones, shots)
	// full_run_egy.gd native_enemies: kernel object id -> local id
	std::map<int64_t, int64_t> native_enemies;
	// EgyFight._engineers: an engineer's mob id -> {drone id, next}
	struct Engineer {
		int64_t drone = 0;
		double next = 0.0;
	};
	std::map<int64_t, Engineer> engineers;
	// wallers: next wall time, owned walls
	struct Waller {
		double next_wall = 0.0;
		std::vector<int64_t> owned;
	};
	std::map<int64_t, Waller> wallers;
	int64_t wall_id = 200000000;

	// what the step made, for the run room
	Array feedback; // full_run_egy.gd's run_adapter._feedback rows
	Array drops; // [{spec, feet, killer}]
	Array sounds; // [name, at]

	// FullRunEgy._ready: the generators from the recipe's seed
	void setup(int64_t source_seed, bool normal, const Rect2 &bounds);
	// the room's static bodies (room.gd _add_rect_body): solid rects (layer
	// 1), one-way rects (layer 2, one-way down, margin 3)
	void set_static(const Array &solid_rects, const Array &ledge_rects);
	// a terrain object's body (WorldObject._refresh_body), its id the
	// object's: terraintype 1/2, its place and size, its shape type;
	// `alive` false (or another terrain) removes it
	void sync_terrain(int64_t id, const Dictionary &props, bool alive);
	// full_run_egy.gd populate: the recipe world's [id, props] rows
	void populate(const Array &rows);
	// full_run_egy.gd _physics_process (no minis yet)
	void step(double delta, const std::vector<PlayerView> &p_players);
	// the frame's end: deferred calls (berserkers), freed nodes gone
	void end_frame();
	Mob *mob(int64_t local_id) const;
	Drone *drone(int64_t local_id) const;

	// --- Fight ------------------------------------------------------------------
	Vector2 target_feet(const Vector2 &from) override;
	Vector2 lizard_view(const Vector2 &from) override;
	bool target_airborne(const Vector2 &from) override;
	int64_t initial_seed() override { return seed_initial; }
	int64_t next_entity_seed() override;
	bool normal() override { return is_normal; }
	bool victory() override { return won; }
	bool anyone_touching(const Rect2 &, const Vector2 &) override { return false; }
	bool hurt_player_in(const Rect2 &, int64_t, const Vector2 &, Mob &) override { return false; }
	void shot(const ShotOut &s, Mob &m) override;
	void child_shot(const ShotOut &s, Shot &from) override;
	void sfx(const String &name, Mob &m) override;
	void shot_sfx(const String &name, Shot &s) override;
	void enemy_died(Mob &m) override;
	Vector2 missile_target(const Vector2 &from) override;
	Pcg &global_rng() override { return global; }
	Vector2 view_feet(double delay, const Vector2 &from) override;
	Rect2 interior() override { return world_bounds; }
	void drone_shot(const ShotOut &s, Drone &d) override;
	void drone_sfx(const String &name, Drone &d) override;
	void drone_died(Drone &d) override;
	bool mob_alive(int64_t id) override;
	bool shield_takes_end(Shot &shot) override { return shield_at_end ? shield_at_end(shot) : false; }

protected:
	// (protected: a boss fight built on this room -- EgyFight's arena --
	// steps and extends these pieces; enemy_died / drone_died and the Fight
	// hooks are virtual)
	std::vector<PlayerView> players;
	// _target_history / _remote_history: per player [clock, centre]
	std::map<int64_t, std::vector<std::pair<double, Vector2>>> histories;
	std::vector<std::pair<String, Vector2>> deferred_berserkers; // vid, feet; facing below
	std::vector<double> deferred_facing;
	const PlayerView *target_player(const Vector2 &from) const;
	Vector2 target_centre(const Vector2 &from) const;
	double view_delay(double delay, const PlayerView *p) const;
	Vector2 centre_ago(double delay, const Vector2 &from) const;
	Vector2 feet_ago(double delay, const Vector2 &from) const;
	void record_target();
	void step_engineers();
	void step_waller(Mob &m);
	Mob *add_mob(const String &vid, const Vector2 &feet, bool berserker = false);
	Drone *add_drone(const String &vid, const Vector2 &feet, Mob *maker, int64_t with_seed = -1);
	void make_shot(const ShotOut &s);
	void maybe_drop(const Vector2 &feet, int64_t killer);
	double draw_quantile(const Array &q);
};

} // namespace egymob
