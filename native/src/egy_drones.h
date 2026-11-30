#pragma once

// The Graveyard's drones (game/scripts/egy_drone.gd, EgyDrone) without the
// engine: lane W, module G3. The engineers' and the rooms' sdrones (bursts
// of sgmbullets) and bdrones (drone bombs): wait, rise, then diagonal and
// level legs inside the fight's interior, their fire machine on its own
// timer. Each function keeps the script's name and its random draws.
// Script reference: egy_drone.gd (tools/egy_mobs_native_verify).

#include "egy_mobs.h"

namespace egymob {

class Drone {
public:
	Fight *fight = nullptr;
	int64_t id = 0; // the caller's own
	int64_t kernel_id = 0; // the kernel's object id (0: none)
	int64_t maker = 0; // its engineer (Fight::mob_alive), 0 for none

	// --- EgyDrone's members ---------------------------------------------------
	String vid = "hulk.sdrone";
	int64_t hitpoints = 500;
	Art art;
	bool hurtbox = false;
	bool _dead = false;
	bool freed = false;
	Fsm _fly, _fire;
	double _think_left = 0.0, _dir = 1.0, _born_dir = 1.0;
	Vector2 _vel;
	double _rise_left = 0.0, _alt = 0.0, _vdir = 0.0, _leg_dir = 1.0;
	bool _blocked_x = false, _blocked_y = false;
	int64_t _burst_left = 0;
	double _release_in = INFINITY, _clip_left = 0.0, _doom_in = -1.0, _since_damage_ms = -1.0;
	godot::Ref<godot::RandomNumberGenerator> _rng;
	int64_t entity_seed = -1;
	Vector2 position; // top-left, in the fight's space
	double flash = 0.0;

	// EgyDrone.make + _ready
	// `maker_facing`: the engineer's _facing (0: none)
	void ready(Fight *p_fight, const String &p_vid, const Vector2 &feet_at, int64_t from_maker, double maker_facing, int64_t with_seed = -1);
	void step(double delta);
	Vector2 centre() const { return position + size() * 0.5f; }
	Vector2 feet() const;
	Rect2 body_rect() const { return Rect2(position, size()); }
	bool is_alive() const { return !_dead; }
	double heading() const { return _dir; }
	bool launched() const { return !_fly.is_in("wait"); }
	void take_damage(double amount, bool is_crit = false, int64_t armor_pierce = 0);
	void die();
	void engineer_died();
	static Vector2 size();

private:
	void move(double delta);
	Vector2 view(double delay) const;
	void fsm_think(Fsm &f, double dt);
	void fly_wait();
	void fly_rise();
	void decide(const String &after);
	double speed_x(double dir) const;
	void fly_diag();
	void fly_leg();
	void fly_after();
	void turn_at_wall();
	void fire_clip();
	void release();
	void update_flash();
	void art_fly();
	void art_attack();
	double k(const char *name) const;
};

} // namespace egymob
