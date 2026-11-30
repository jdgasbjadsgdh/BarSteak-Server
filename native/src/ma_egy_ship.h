#pragma once

// The Graveyard boss's Dropship without the engine (lane MA, 2026-11-22,
// Graveyard piece G6): game/scripts/egy_ship.gd EgyShip -- the ship's motion
// programs (EgyArena's waypoint legs: entry, bob, settle, slides; the swoop
// replayed from its 50 ms table; the crash sink) and its parts, each at its
// measured offset riding the ship: 22 ledges (Ledge: extend / retract, solid
// when the 1782 ms animation ends), five generators (Weakspot: closed, open,
// armed, closing, destroyed), their access panels (AccessPanel: lit, usable,
// the press's latency, the generator's open) and the turrets (Turret: wake,
// turn, hold), plus the EgyArena functions they are built with
// (turret_layout, choose_weapons, side_step, pick_weighted, swoop_table).
//
// Plain state: no Node, no physics. What the scene tree did for the script
// is the host's (EgyFight's port, ma_egy_fight): it asks the fight through
// ShipFight (a turret's target, whether the turrets are active, a
// generator's death, a panel used, a sound, the crash's end), it moves the
// parts' bodies in its physics space from the parts' places after each
// step (EgyShip.step hands the ledges and armed generators the ship's new
// transform at once, with the ship's velocity: ledge_rect, weakspot_rect,
// velocity, Ledge::margin), and it draws the parts from their Sprite rows
// (which clip, which state or `param` state, restarted when; the clip
// timing is the publication's).
//
// Not here: a generator's player clipping (Weakspot._start_clipping: the
// collision exception of a player inside it when it turns solid -- the
// original clients move their own players), the damage numbers and
// PlayerStats (the host's), the panel's player-near rule (Interactable:
// the host's, before use_panel).
//
// Numbers follow the script's types: positions are Vector2 (float), the
// script's float variables double; constants come from
// ma_egy_arena_data.inc (generated from egy_arena.gd, bit for bit).
// Held to EgyShip by game/tools/ma_egy_ship_verify (the probe
// MaEgyShipProbe beside it).

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>
#include <godot_cpp/variant/vector4i.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace maegy {

using godot::Array;
using godot::Dictionary;
using godot::Rect2;
using godot::String;
using godot::Variant;
using godot::Vector2;
using godot::Vector2i;
using godot::Vector4i;

// EgyArena (egy_arena.gd), typed where the ship reads it; `value` for the rest
struct Arena {
	Dictionary all; // every constant, by name (EgyArena's and egy_tables_generated's)
	Vector2 ship_size, ship_start;
	std::vector<int64_t> entry_leg_ms;
	double entry_leg_dx = 0, home_right_x = 0, home_left_x = 0;
	double bob_leg = 0, bob_max = 0, bob_step = 0;
	std::vector<double> settle_ms_per_px, swoop_height_changes;
	double swoop_tick = 0, swoop_pose_2_at = 0, swoop_pose_3_at = 0;
	std::vector<Vector2> swoop_left, swoop_right;
	std::vector<int64_t> slide_a_ms, slide_b_ms;
	double slide_far_x = 0, slide_mid_x = 0;
	double crash_sink_speed = 0, crash_rest_y = 0, crash_anim_period = 0;
	Rect2 crash_bossx_rect;
	Vector2 ledge_size;
	struct LedgeRow {
		Vector2 at;
		int64_t row = 0;
	};
	std::vector<LedgeRow> ledges;
	double ledge_anim = 0;
	std::vector<Vector2> portals, weakspots, panels;
	Vector2 portal_size, weakspot_size, panel_size, turret_size;
	double portal_floor = 0;
	double weakspot_arm = 0, weakspot_open_time = 0, weakspot_disarm = 0, weakspot_open_delay = 0;
	int64_t weakspot_hp = 0, normal_weakspot_hp = 0;
	double panel_arm = 0, panel_use_latency = 0;
	Vector2i turret_left_count, turret_row_count, normal_turret_left_count, normal_turret_row_count;
	Vector4i turret_set_max;
	double side_step_min = 0, turret_right_x = 0, turret_turn_rate = 0, turret_wake_range = 0;
	// the other scripts' (egy_ship.gd Ledge.ONE_WAY_MARGIN, HitFlash.DURATION_MS)
	double one_way_margin = 0, flash_ms = 0;

	static const Arena &get();
	Variant value(const String &name) const { return all.get(name, Variant()); }
};

enum Weapon { CSBULLET = 0, SCATTER = 1, MISSILE = 2 };

// a turret of a layout: [offset, side, weapon] (side 0 left, 1 top, 2 bottom, 3 right)
struct TurretSpec {
	Vector2 offset;
	int64_t side = 0;
	int64_t weapon = 0;
};

// EgyArena's static functions
double side_step(int64_t n);
bool turret_counts_valid(const Vector4i &counts, bool normal = false);
Vector4i turret_counts_min(bool normal = false);
std::vector<TurretSpec> turret_layout(godot::RandomNumberGenerator &rng, const Vector4i &counts = Vector4i(), int64_t seeking = -1,
		int64_t shotgun = -1, bool normal = false);
void choose_weapons(godot::RandomNumberGenerator &rng, std::vector<TurretSpec> &layout, const std::vector<int64_t> &sides, int64_t n,
		int64_t weapon);
// `table`'s keys in its own order
String pick_weighted(godot::RandomNumberGenerator &rng, const Dictionary &table);
const std::vector<Vector2> &swoop_table(bool leftward);
Array layout_array(const std::vector<TurretSpec> &layout);
std::vector<TurretSpec> layout_from(const Array &rows);

// A part's BpbSprite, as the script drives it: its clip (animation_name),
// the state it last played (`state` an index, or the state whose param is
// `param` when >= 0), with restart, and how many times that happened
// (`plays`: the publication restarts the clock on each).
struct Sprite {
	String animation_name;
	int64_t state = 0;
	int64_t param = -1;
	bool restart = false;
	bool loop = true;
	int64_t plays = 0;
	double rotation = 0.0; // radians
	double facing = 1.0;
	int64_t z = 0;
	bool visible = true;
	void play(int64_t index, bool with_restart = false) {
		state = index;
		param = -1;
		restart = with_restart;
		plays++;
	}
	void play_param(int64_t p) {
		param = p;
		restart = true;
		plays++;
	}
	Dictionary row() const;
};

// which part made a sound (EgyShip.sfx's `from`)
enum PartKind { SHIP = 0, LEDGE = 1, WEAKSPOT = 2, PANEL = 3, TURRET = 4, BAY = 5 };
struct PartRef {
	PartKind kind = SHIP;
	int64_t index = 0;
};

class Ship;

// What the Dropship asks of its fight (EgyFight's methods EgyShip calls)
class ShipFight {
public:
	virtual ~ShipFight() {}
	// EgyFight.turret_centre(turret): its locked player's centre, INF for none
	virtual Vector2 turret_centre(Ship &ship, int64_t turret) = 0;
	// EgyFight.turrets_active()
	virtual bool turrets_active() = 0;
	virtual bool normal() { return false; }
	// Weakspot._destroy -> EgyFight.generator_destroyed(index)
	virtual void generator_destroyed(int64_t) {}
	// AccessPanel._server_use -> EgyFight.panel_used(index)
	virtual void panel_used(int64_t) {}
	// EgyShip.sfx(sound, from): every call (the host keeps sfx's one play
	// per name per physics frame)
	virtual void sfx(const String &, const PartRef &) {}
	// the `crashed` signal (EgyFight._on_crashed): mid-step; the ship must
	// outlive the step it is called from
	virtual void crashed() {}
};

struct Ledge {
	Vector2 position; // offset from the ship's top-left
	int64_t row = 0;
	bool extended = false;
	bool solid = false;
	double pending = 0.0;
	bool want_solid = false;
	double off_timer = -1.0;
	float margin = 3.0f; // its shape's one_way_collision_margin
	Sprite art;
};

struct Weakspot {
	int64_t index = 0;
	Vector2 position;
	int64_t hitpoints = 0;
	String state = "closed";
	bool damageable = false;
	double t = 0.0;
	double since_damage_ms = -1.0;
	bool readout_visible = true;
	Sprite art;
};

struct Panel {
	int64_t index = 0;
	Vector2 position;
	bool lit = false;
	bool enabled = false; // Interactable.enabled
	double arm = 0.0;
	double use_in = -1.0;
	double open_in = -1.0;
	Sprite art;
};

struct Turret {
	int64_t id = 0; // unique in the ship (its node, for the fight's locks)
	Vector2 position;
	int64_t side = 0;
	int64_t weapon = 0;
	double facing = 0.0;
	bool awake = false;
	double hold = 0.0;
	bool visible = true;
	Sprite art;
	// Turret.centre / muzzle, global, from the ship's place
	Vector2 centre(const Vector2 &ship_at) const;
	Vector2 muzzle(const Vector2 &ship_at, double radius, double angle_offset) const;
};

class Ship {
public:
	ShipFight *fight = nullptr;
	Vector2 position; // the ship's top-left (EgyShip.position, in the fight)
	Vector2 velocity;
	Vector2 last_step;
	int64_t pose = 3;
	int64_t z = -55;
	Sprite hull;
	std::vector<Sprite> bays;
	std::vector<Ledge> ledges;
	std::vector<Weakspot> weakspots;
	std::vector<Panel> panels;
	std::vector<Turret> turrets;
	int64_t next_turret_id = 1;

	// EgyShip._ready + _build_parts (EgyFight._build_ship's position); the
	// generator's hit points the normal fight's when `normal`
	void build(ShipFight *fight, bool normal);
	void seed_with(int64_t value);
	void build_turrets(const std::vector<TurretSpec> &layout);

	Vector2 size() const;
	Rect2 rect() const;
	Vector2 bay_spawn_feet(int64_t i) const;
	String program() const { return program_name; }
	bool is_swooping() const { return !swoop.empty(); }
	bool is_idle() const;
	// the solid ledge these feet stand on (or where the ship was a step ago), -1 for none
	int64_t ledge_under(const Vector2 &feet) const;

	void start_entry();
	void start_bob();
	int64_t start_swoop();
	void start_settle();
	void start_slide_half(bool outward, bool second_half);
	void wait(double seconds);
	void start_crash();
	void step(double delta);
	Vector2 random_explosion_point();

	// a part's place (global: ship + offset)
	Vector2 ledge_at(int64_t i) const { return position + ledges[i].position; }
	Rect2 ledge_rect(int64_t i) const;
	Rect2 weakspot_rect(int64_t i) const;
	Rect2 panel_rect(int64_t i) const;

	// Ledge
	void ledge_set_extended(int64_t i, bool on);
	void ledge_retract_for(int64_t i, double seconds);
	void ledge_extend_now(int64_t i);
	// Weakspot
	void weakspot_open(int64_t i);
	// take_damage: what it took (0 when not armed or below 1)
	int64_t weakspot_damage(int64_t i, double amount);
	// AccessPanel
	void panel_light(int64_t i, bool on);
	// the press (AccessPanel activated -> _on_used), the host's player rule passed
	void use_panel(int64_t i);

	// the rng's state (for checks)
	uint64_t rng_state() const;
	// everything, for checks: plain rows
	Dictionary state() const;

private:
	godot::Ref<godot::RandomNumberGenerator> rng;
	std::vector<std::pair<Vector2, double>> legs;
	Vector2 leg_from;
	double leg_t = 0.0;
	std::vector<Vector2> swoop;
	Vector2 swoop_from;
	double swoop_t = 0.0;
	double swoop_lift = 0.0;
	double wait_left = 0.0;
	String program_name;
	bool sinking = false;
	double crash_anim = 0.0;

	void set_legs(const std::vector<std::pair<Vector2, double>> &next);
	int64_t ledge_at_feet(const Vector2 &feet) const;
	void sfx(const String &sound, PartKind kind, int64_t index);
	void ledge_tick(int64_t i, double delta);
	void weakspot_step(int64_t i, double delta);
	void weakspot_set_damageable(int64_t i, bool on);
	void weakspot_begin_closing(int64_t i);
	void weakspot_destroy(int64_t i);
	void panel_step(int64_t i, double delta);
	void panel_server_use(int64_t i);
	void turret_step(int64_t i, double delta);
};

} // namespace maegy
