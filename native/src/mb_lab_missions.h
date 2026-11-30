#pragma once

// The Elite Temple of the Lost Mid fought on its own, for the standalone
// server (lane MB, round 5): LabMidMission (game/scripts/missions/lab_mid.gd:
// the session half -- the eye's patrol tours and its dance, the seeds that
// land as pogo zombies and the zombies' walking and hopping, the volleys,
// the death flight and the door), statement for statement, on mbmission::
// Adapter and MB8's LabMidTerrain / LabMidController (the adapter's own RNG
// shared with the controller, as the script shares it). Every effect goes
// through a cavemission::Host (the RunObjects StoreHost in the standalone
// server); the eye's position is the store's (WorldHost.get_object). Godot
// keeps the script (the reference); GodotRunRoom hosts this, held to Godot's
// room frame by frame (tools/godot_run_room_check.py).

#include "mb_ice_missions.h"
#include "mb_lab_mid.h"

namespace mbmission {

class LabMid : public Adapter {
public:
	explicit LabMid(int64_t room_seed);

	godot::Dictionary scene, mechanics, templates, motion, timegates, zombie_motion;
	godot::Ref<LabMidController> ctl;
	godot::Ref<godot::RandomNumberGenerator> rng;
	double room_time = 0.0;
	int64_t boss_id = 3;
	godot::Dictionary boss_template;
	godot::Array boss_pos;
	godot::Ref<LabMidTerrain> terrain;
	godot::Dictionary blocks, seeds, zombies, bullets;
	godot::String boss_phase = "patrol";
	godot::Variant patrol_move, patrol_next_at;
	double patrol_ends = 0.0, patrol_hover = 12.9;
	godot::Variant dance_state, dance_pending, dance_mode;
	double dance_due = 0.0, dance_hold = 0.0;
	bool boss_phase2 = false;
	int64_t pair_index = 0, dense_index = 0;
	double death_time = 0.0, death_duration = 0.1;
	int64_t death_waves = 1, death_wave_index = 0, death_wave_bursts = 4;
	double death_wave_period = 0.5;
	godot::Array exit_from, exit_to;
	bool corpse_done = false, door_open = false;
	int64_t next_objid = 9000;
	godot::Array players_now;

	godot::Variant objects(std::string *r_error) override;
	int64_t spawn_id() override;
	godot::Array dynamic_ids() override;
	int64_t exit_id() override;
	bool wants_boxes() const override { return true; }
	bool has_controller() const override { return ctl.is_valid(); }
	void c_set_players(const godot::Dictionary &) override {}
	void c_start() override {}
	godot::Array c_step(double) override { return godot::Array(); }
	godot::Array c_add_damage(double, int64_t) override { return godot::Array(); }
	godot::Array c_native_destroy(int64_t, int64_t) override { return godot::Array(); }
	// players {key: {"center", "alive", "box"}}
	void step(double dt, const godot::Dictionary &players) override;
	void on_damage(int64_t id, int64_t dealt) override;
	void on_native_destroy(int64_t id, int64_t reason) override;
	void on_interact(int64_t id) override;

	static godot::Variant flat(const godot::Variant &value);
	godot::Dictionary wire_props(const godot::String &vid);
	void w_create(int64_t oid, const godot::Dictionary &props);
	void w_props(int64_t oid, const godot::Dictionary &values);
	void w_destroy(int64_t oid, const godot::String &reason);
	void w_sound(int64_t oid, const godot::String &name);
	int64_t alloc();
	godot::String sound(const godot::String &key, const godot::String &fallback);
	void refresh_players(const godot::Dictionary &players);
	godot::Variant nearest_center(double ox, double oy);
	void lab_slice(double dt);
	void begin_fight();
	void handle_event(const godot::Dictionary &event);
	godot::Array boss_now();
	godot::Array boss_center();
	godot::Dictionary boss_rule();
	double boss_speed();
	static int64_t leg_dt(double x0, double y0, double x1, double y1, double speed);
	godot::Variant pick(const godot::Array &list);
	godot::Array next_patrol_move();
	void apply_boss_move(const godot::Dictionary &move);
	double body_damage_fraction();
	godot::String body_movement_mode();
	void dance_begin_move();
	void dance_wander(const godot::String &mode);
	void enter_dance();
	godot::Array next_dance_radius();
	void dance_dash();
	void dance_ellipse();
	void step_boss_script();
	void emit_seeds(const godot::Dictionary &event);
	void step_seeds(double dt);
	godot::Dictionary zombie_rules();
	godot::Dictionary zombie_ai();
	bool zombie_may_hop(const godot::Dictionary &zombie, const godot::Dictionary &ai, double adx, double py);
	bool zombie_over_ledge(const godot::Dictionary &zombie);
	void zombie_drop_through(int64_t objid, godot::Dictionary zombie);
	bool zombie_in_aggro(const godot::Dictionary &zombie, const godot::Dictionary &ai, double px, double py);
	double zombie_pace(int64_t objid, godot::Dictionary zombie, double dx, double walk);
	double zombie_patrol(int64_t objid, godot::Dictionary zombie, double walk);
	void zombie_pose(int64_t objid, godot::Dictionary zombie, int64_t pose);
	void zombie_facing(int64_t objid, godot::Dictionary zombie, int64_t facing);
	void spawn_zombie(double x, double y);
	void zombie_hop(int64_t objid, godot::Dictionary zombie, double vx);
	godot::Dictionary body_step(godot::Dictionary zombie, double dt, double vx, double gravity);
	void step_zombies(double dt);
	void emit_volley(const godot::Dictionary &event);
	void spawn_bullet(double x, double y, double angle);
	void step_bullets(double dt);
	void begin_death();
	void spawn_burst();
	void open_door();
	void step_death(double dt);
};

} // namespace mbmission
