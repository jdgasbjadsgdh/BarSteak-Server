#pragma once

// The Elite Temple of the Lost's boss fought on its own, for the standalone
// server (lane MB, round 6): LabHardMission (game/scripts/missions/
// lab_hard.gd: the session half -- the room (one of r4's 46 captured layouts
// from the seed, the thickened boundary), the volleys, the spikes and the
// spike balls they grow, the claws' strikes, the wall pulls, the seekers,
// the line and special gas, the body's pursuit and the death) and its Pack,
// statement for statement, on mbmission::Adapter and MB6 / MB7's
// LabHardArenaMotion, LabHardTargetLock and LabHardController (the adapter's
// own RNG shared, as the script shares it; the wall clock's idle claws a
// callable back into this, as _idle_wall_claws). Every effect goes through a
// cavemission::Host (the RunObjects StoreHost in the standalone server).
// Players are keyed by their objids (the script: their peer ids); a hit's
// player is the adapter's `hitter` (Net.hitter_peer). Godot keeps the script
// (the reference); GodotRunRoom hosts this, held to Godot's room frame by
// frame (tools/godot_run_room_check.py).

#include "mb_ice_missions.h"
#include "mb_lab_hard_control.h"
#include "mb_lab_hard_motion.h"

namespace mbmission {

class LabHard : public Adapter {
public:
	explicit LabHard(int64_t room_seed);

	// Pack (r4 LabHardPack)
	struct Pack {
		godot::Dictionary scene, templates, phase_doc, cadence, dynamic_templates, gas_mode, line_gas, attack_policy, seeker_policy,
				add_mechanics, claw_motion, arm_motion, boss_movement, special_gas, death_sequence, wire_cache;
		int64_t boss_objid = 2;
		godot::Array claw_ids, segment_ids, wall_ids;
		bool load_all();
		void index();
		void apply_room(const godot::Array &objs);
		godot::Dictionary tpl(int64_t objid) const;
		godot::Array object_ids(const godot::String &vid) const;
		godot::Array play_bounds() const { return scene["bounds"]; }
		godot::Dictionary wire_props(const godot::String &vid);
		godot::Dictionary data() const;
	};

	Pack pack;
	godot::Ref<godot::RandomNumberGenerator> rng;
	godot::Ref<LabHardController> ctl;
	godot::Ref<LabHardArenaMotion> motion;
	godot::Ref<LabHardTargetLock> lock;
	godot::String layout_name;
	double room_time = 0.0, fight_room_start = 0.0;
	godot::Array boss_pos, boss_vel;
	int64_t next_objid = 9000;
	godot::Dictionary bullets, adds, arms, seekers, blasers, gas_cores, death_fx;
	godot::Variant gas, special_gas_origin;
	godot::Dictionary claw_busy;
	godot::Array claw_steps, claw_facings, pending_seekers;
	godot::Dictionary wall_groups, pending_wall_groups;
	godot::Array pending_shakes;
	double wall_pull_busy_until = 0.0, wall_hold_until = 0.0;
	bool boss_pull_stopped = false;
	double boss_move_due = 0.0;
	godot::Variant gas_wall_choice, static_terrain;
	godot::Dictionary claw_states, claw_ready;
	double claw_scan_at = 0.0;
	godot::Variant claw_started;
	godot::Array players_now;
	godot::Variant player;
	godot::Dictionary histories;
	double death_time = 0.0;
	int64_t death_bursts = 0;
	bool corpse_done = false, boss_destroyed = false, boss_parts_removed = false;
	int64_t spike_balls = 0, seeker_shots = 0;

	godot::Variant objects(std::string *r_error) override;
	godot::Array dynamic_ids() override;
	bool has_controller() const override { return ctl.is_valid(); }
	void c_set_players(const godot::Dictionary &) override {}
	void c_start() override {}
	godot::Array c_step(double) override { return godot::Array(); }
	godot::Array c_add_damage(double, int64_t) override { return godot::Array(); }
	godot::Array c_native_destroy(int64_t, int64_t) override { return godot::Array(); }
	void step(double dt, const godot::Dictionary &players) override;
	void on_damage(int64_t id, int64_t dealt) override;
	void on_native_destroy(int64_t id, int64_t reason) override;
	void on_interact(int64_t) override {}

private:
	void thicken_boundary(godot::Array &out);
	static void thicken_props(int64_t objid, godot::Dictionary props);
	int64_t alloc();
	void w_create(int64_t oid, const godot::Dictionary &props);
	void w_props(int64_t oid, const godot::Dictionary &values);
	void w_destroy(int64_t oid, const godot::String &reason);
	void w_move_to(int64_t oid, double x, double y, int64_t dt_ms);
	void w_anim(int64_t oid, int64_t animid, int64_t time_ms);
	void w_sound(int64_t oid, const godot::String &name);
	void w_shake(int64_t magnitude, int64_t duration_ms = 0);
	void refresh_players(const godot::Dictionary &players);
	void track_players();
	godot::Variant nearest(const godot::Array &list, const godot::Array &origin);
	godot::Variant lagged_player_center(double lag_s, const godot::Variant &who = godot::Variant());
	void boss_readout();
	void supply_at(double x_mp, double y_mp);
	void lab_slice(double dt);
	void begin_fight();
	void queue_shake(double when, int64_t magnitude, int64_t duration);
	void step_shakes(double now);
	void handle_event(const godot::Dictionary &event);
	int64_t boss_anim_time_ms(const godot::String &anim_name);
	void anim(const godot::String &anim_name);
	godot::Array boss_center();
	double aim_angle(double x, double y);
	godot::Variant aim_deg();
	double aim_angle_lagged(double x, double y, double lag_s);
	void emit_volley(const godot::Dictionary &event);
	int64_t spawn_bullet(double x, double y, double angle);
	void step_bullets(double dt);
	godot::Array blocker_boxes();
	godot::Array terrain_boxes();
	godot::Array terrain_groups();
	void emit_arm(const godot::Dictionary &event);
	godot::Array clip_arm(const godot::Array &points, const godot::Dictionary &props, const godot::Dictionary &recipe);
	godot::Variant arm_contact(double x, double y, double tx, double ty, const godot::Array &walls, double radius);
	godot::Array arm_point(godot::Dictionary arm, double age);
	void arm_moving_wall_contact(godot::Dictionary arm, double age, double aim);
	void step_arms(double dt);
	void land_spike(const godot::Dictionary &arm);
	void step_adds(double dt);
	void damage_add(int64_t objid, int64_t value);
	bool wall_claw_idle(int64_t claw);
	godot::Array idle_wall_claws();
	bool wall_pull_waiting_for(int64_t claw);
	godot::Dictionary claw_policy();
	void claw_reserve_wall(int64_t claw, double home_at);
	double claw_move(int64_t claw, const godot::Array &target_center, bool face);
	void step_claw_attacks();
	godot::String group_key_of(const godot::Dictionary &event) const;
	void queue_wall_pull(const godot::Dictionary &event);
	void step_pending_wall_groups();
	void emit_wall_pull(const godot::Dictionary &event);
	void step_motion(double dt);
	void spawn_seeker_wave(const godot::Dictionary &event);
	void step_seekers(double dt);
	void push_seeker_out_of_walls(godot::Dictionary s);
	void spawn_seeker_bullet(godot::Dictionary s, double px, double py);
	void damage_seeker(int64_t objid, int64_t value);
	void begin_gas(const godot::Dictionary &event);
	void emit_gas_wave(const godot::Dictionary &event);
	void stop_gas();
	int64_t spawn_blaser(double x, double y, int64_t damage = 30, double lifetime = 1.0);
	void step_gas(double dt);
	void spawn_special_gas_core(double life_s);
	void spawn_special_gas_ring(const godot::Dictionary &event);
	void step_blasers(double dt);
	bool clamp_boss_to_walls();
	double boss_speed_mp_s(int64_t index);
	void step_boss(double dt);
	void begin_death();
	void spawn_burst();
	void step_death_fx();
	void step_death(double dt);
	void destroy_boss_parts();
	godot::Array mpos(int64_t objid, double now);
};

} // namespace mbmission
