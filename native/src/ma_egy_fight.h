#pragma once

// The Graveyard boss fight without the engine (lane MA, 2026-11-22, G6):
// game/scripts/egy_fight.gd EgyFight's boss stage -- the opening (1..4 mechs
// and 1..3 barrels on the floor), the entry (the door, the Dropship's waypoint
// legs, the ledges extending), the hover's bobs and decisions (swoop, settle,
// slides and their ledge patterns), the turrets' three ship-wide salvo
// clocks (charging shots on their barrels), the access panels' schedule and
// the generators' deaths, the five bays' first waves, timers, sleeps and
// wakes, their ghosts becoming loaders and lizards (on the ledge or above
// it, by the ship's motion), the engineers' drones, the ledge drops and the
// swoop's jumps, the crash (explosions, the sink, the wreck) and the win.
//
// It is lane W's egymob::Room (egy_room.h: the players' late views, the
// mobs, drones and shots, the drops, the berserkers) with EgyFight's own
// parts on it, and lane MA's maegy::Ship (ma_egy_ship.h) as its Dropship:
// the ship's ledges and armed generators are bodies in the room's space,
// moved at once with the ship (EgyShip.step: the static bodies' transform
// and constant velocity), the ledges' one-way margin grown by the climb.
//
// The opening's barrels are lane MB's egybarrel::Barrel (egy_barrel.gd),
// children of the fight's _mobs: made here, stepped after the fight's step
// (their _physics_process), their blasts, sounds and touches answered here
// (egybarrel::Host).
//
// What the scene tree did around EgyFight is the host's (lane MB's room,
// 2026-11-22): the decor's door art
// (door_tops), the ruin's, the victory portal's and the chest's sprites (the
// notes), the publication of everything (the `layer` order of _mobs'
// children, the ship's parts, the shots), sounds as EgyShip.sfx lets them
// (take_sounds: [name, kind, index or id, centre]), the drops' pickups
// (Room::drops, as a run room's).
//
// Not here: the camera shake (EgyFight._apply_shake: the Godot
// client's camera only; the retail server sends none), the player stand-in's
// damage (hurt_player_in: no original client is hurt by the server, as in
// egymob::Room).
//
// Held to egy_fight.gd by game/tools/ma_egy_fight_verify (MaEgyFightProbe).

#include "egy_room.h"
#include "ma_egy_ship.h"

// the barrels: lane MB's egybarrel::Barrel (mb_egy_barrel.h, egy_barrel.gd);
// without it the opening has none
#if __has_include("mb_egy_barrel.h")
#include "mb_egy_barrel.h"
#endif
#ifndef MB_EGY_BARREL
namespace egybarrel {
class Barrel;
class Host {
public:
	virtual ~Host() {}
};
} // namespace egybarrel
#endif

#include <map>
#include <memory>
#include <vector>

namespace maegy {

class BossFight : public egymob::Room, public ShipFight, public egybarrel::Host {
public:
	enum Stage { OPENING = 0, ENTRY = 1, FIGHT = 2, CRASH = 3, VICTORY = 4 };
	// what _mobs holds, in order (EgyFight's children of _mobs)
	enum ChildKind { MOB = 0, DRONE = 1, BARREL = 2, COVER = 3, GHOST = 4 };
	struct Child {
		ChildKind kind = MOB;
		int64_t id = 0; // a mob's or drone's local id, a barrel's host id, a ghost's id
	};
	// a bay's spawn in flight (EgyFight._ghosts): its cover and ghost sprites
	struct Ghost {
		int64_t id = 0;
		String vid;
		int64_t bay = 0;
		double t = 0.0;
		int64_t seed = -1;
		bool cover_alive = true;
		Sprite cover, ghost;
		Vector2 cover_at, ghost_at;
	};
	// EgyFight._engineers (a bay's engineer: its drones' own generator)
	struct BossEngineer {
		int64_t drone = 0;
		double next = 0.0;
		godot::Ref<godot::RandomNumberGenerator> drone_rng; // null: the fight's
	};

	Ship ship;
	bool ship_alive = false;
	// the barrels (EgyBarrel), in the order made; their ids are their
	// colliders' in the space
	std::vector<std::unique_ptr<egybarrel::Barrel>> barrels;
	int64_t stage = OPENING;
	bool started = false;
	bool victory_won = false;
	double entry_at = -1.0;
	int64_t kills = 0;
	double door_open = 0.0;
	Array history; // EgyFight.history: [clock, what, detail]
	double slide_chance = 0.0;
	int64_t bay_onset = -1;
	double bay_sleep_chance = 0.0, bay_wake_chance = 0.0, bay_hurry_chance = 0.0, bay_wake_alone = 0.0;
	std::vector<Child> layer;
	std::vector<Ghost> ghosts;
	std::map<int64_t, BossEngineer> boss_engineers;
	bool ruin = false; // the wreck's sprite (hulk.dropshipruin, facing 180, z -61) at ruin_feet
	Vector2 ruin_feet;
	double shake = 0.0;
	// the turrets' layout (EgyFight._turret_layout) and the /set choices
	std::vector<TurretSpec> turret_layout;
	int64_t seeking = -1, shotgun = -1;
	// for the host: the notes the fight made ({"kind": "defeated"} once the
	// wreck lies, with "portal_feet" and "chest_feet"; {"kind": "stage"})
	Array notes;

	// EgyFight._ready: `seed` >= 0 seeds the fight (seed_with), else every
	// generator is randomized; `bounds`: the drones' room (EgyArena.INTERIOR)
	void open(int64_t seed, bool p_normal, bool rapid = false, const godot::Dictionary &turrets = {});
	// room.gd's bodies of the arena (EgyArena.SOLID_RECTS, layer 1), in order
	void add_statics();
	// EgyFight._physics_process (the start waits for a player) + step
	void step_fight(double delta, const std::vector<egymob::PlayerView> &p_players);
	// after the space's step (the host's): the frame's end (Room::end_frame;
	// the layer's freed children gone)
	void end_frame_fight();

	// the generators' and panels' (EgyShip parts) client side: a hit on a
	// generator (Weakspot.take_damage), a press on a lit panel the host's
	// player rule passed (AccessPanel activated)
	int64_t damage_generator(int64_t index, double amount);
	void use_panel(int64_t index);
	// a barrel: a client's hit (EgyBarrel.take_damage), its use (kick: the
	// way the player faces, -1 or 1); null when it is gone
	egybarrel::Barrel *barrel(int64_t id) const;
	void damage_barrel(int64_t id, double amount);
	void kick_barrel(int64_t id, int direction);
	// /set turrets L T B R, /set seeking N, /set shotgun N: "" when set
	String set_turret_counts(const Vector4i &counts);
	String set_seeking(int64_t n);
	String set_shotgun(int64_t n);
	bool can_set_turrets() const { return stage == OPENING && entry_at < 0.0; }
	Vector4i turret_counts() const;
	bool turrets_active() override;
	int64_t alive_scavengers() const;
	// EgyFight.victory_portal_feet
	Vector2 victory_portal_feet() const;
	// the door's two pieces' tops now (EgyDecor.set_door), px
	Vector2 door_tops() const;
	// the bay rngs' states and the fight's, for checks
	Dictionary rng_states() const;
	Array take_sounds();
	// the ship's ledge and generator bodies' ids in the space
	static int64_t ledge_body_id(int64_t i) { return LEDGE_IDS + i; }
	static int64_t generator_body_id(int64_t i) { return GENERATOR_IDS + i; }
	static int64_t turret_key(int64_t turret_id) { return TURRET_KEYS + turret_id; }

	// --- ShipFight ---------------------------------------------------------------
	Vector2 turret_centre(Ship &s, int64_t turret) override;
	bool normal() override { return is_normal; }
	void generator_destroyed(int64_t index) override;
	void panel_used(int64_t index) override;
	void sfx(const String &sound, const PartRef &from) override;
	void crashed() override;

	// --- Fight (egymob) ----------------------------------------------------------
	void enemy_died(egymob::Mob &m) override;
	void drone_died(egymob::Drone &d) override;
	int64_t ledge_under(const Vector2 &feet) override;
	bool ledge_position(int64_t ledge, Vector2 *r_at) override;
	bool has_ship() override { return ship_alive; }
	bool attached_place(int64_t launcher, Vector2 *r_at) override;
	void player_blast(egymob::Shot &shot, const Rect2 &box, int64_t damage, std::set<int64_t> &hit_ids) override;
	void sfx(const String &name, egymob::Mob &m) override;
	void shot_sfx(const String &name, egymob::Shot &s) override;
	void drone_sfx(const String &name, egymob::Drone &d) override;
	bool victory() override { return victory_won; }

#ifdef MB_EGY_BARREL
	// --- egybarrel::Host ---------------------------------------------------------
	void barrel_blast(const Vector2 &top_left, egybarrel::Barrel &from) override;
	void barrel_sfx(const String &name, egybarrel::Barrel &from) override;
	bool barrel_touch(const Rect2 &box, double amount, egybarrel::Barrel &self) override;
#endif

private:
	static const int64_t LEDGE_IDS = 910000000;
	static const int64_t GENERATOR_IDS = 910000100;
	static const int64_t TURRET_KEYS = 920000000;
	static const int64_t BARREL_IDS = 930000000;
	enum Event {
		BEGIN_ENTRY,
		EXTEND_ALL,
		ENTRY_HOVER,
		FIRST_WAVE_BATCH,
		BOB,
		DECIDE,
		SWOOP,
		SWOOP_DONE,
		SETTLE,
		HOVER10,
		SLIDE_OUT_A,
		SLIDE_OUT_B,
		SLIDE_BACK_A,
		SLIDE_BACK_B,
		RETRACT_ALL,
		BEGIN_CRASH
	};
	struct Due {
		double t = 0.0;
		int64_t seq = 0;
		Event what = BOB;
	};
	std::vector<Due> events;
	int64_t event_seq = 0;
	godot::Ref<godot::RandomNumberGenerator> salvo_rng;
	int64_t bay_seed = -1;
	std::vector<godot::Ref<godot::RandomNumberGenerator>> bay_rngs;
	std::vector<int64_t> opening_mechs;
	std::map<int64_t, double> salvo_next; // weapon -> next
	double panel_next = -1.0;
	int64_t lit_panel = -1;
	std::vector<double> bay_next, bay_wake;
	std::vector<bool> bay_asleep;
	int64_t first_wave_batches = 0;
	int64_t ship_pose = 3;
	double crash_tick = 0.0;
	double roll_left = 0.0, roll_dt = 0.0;
	int64_t next_ghost = 1;
	std::map<int64_t, int64_t> turret_locks; // turret id -> player id
	Array sound_rows;
	std::map<String, bool> heard; // EgyShip.sfx: one play per name a physics frame
	// the ship freed at the frame's end (its bodies leave the space then)
	bool pending_ship_free = false;

	void seed_with(int64_t value);
	godot::RandomNumberGenerator &bay_rng(int64_t i);
	void log(const String &what, const Variant &detail = Variant());
	void stage_note();
	void at(double t, Event what);
	void run_due();
	void fire(Event what, double t);
	void build_ship();
	void build_turrets(const std::vector<TurretSpec> &layout);
	void build_opening(bool with_mechs);
	egymob::Mob *add_boss_mob(const String &vid, const Vector2 &feet, bool berserker, int64_t with_seed);
	void ship_sound(const String &sound, const String &kind, int64_t index, const Vector2 &at);
	void sync_ship_bodies(bool moved);
	void step_opening();
	void begin_entry(double t);
	void begin_rapid_round();
	void step_door();
	void entry_hover(double t);
	void start_hover(double t, int64_t bobs);
	void decide(double t);
	void swoop(double t);
	void swoop_done(double t);
	void settle(double t);
	void slide_out_a(double t);
	void slide_out_b(double t);
	void slide_back_a(double t);
	void slide_back_b(double t);
	double legs_seconds(const std::vector<int64_t> &ms) const;
	void extend_all();
	void retract_all();
	void pattern_retract();
	void step_turrets();
	void salvo(int64_t weapon);
	void fire_turret(int64_t i);
	egymob::Shot *attached_shot(int64_t kind, const Vector2 &centre_at, int64_t turret_index, double charge);
	void step_panels();
	void first_wave_batch(double t);
	void step_bays(double delta);
	bool bay_is_asleep(int64_t i) const;
	void step_sleeping_bay(int64_t i, double roll);
	void bay_enemy_died(int64_t i);
	void spawn_from_bay(int64_t i);
	void step_ghosts(double delta);
	void step_boss_engineers();
	double draw_quantile_with(const Array &q, godot::RandomNumberGenerator &r);
	void step_ledge_drops(double delta);
	void ship_dropped();
	void begin_crash();
	void step_crash(double delta);
	void on_crashed();
	const egymob::PlayerView *turret_player(int64_t turret);
	bool lock_holds(int64_t player_id) const;
};

} // namespace maegy
