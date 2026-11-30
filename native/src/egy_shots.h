#pragma once

// The Graveyard's shots and explosions (game/scripts/egy_projectile.gd,
// EgyProjectile) without the engine: lane W, module G3. Every kind the mobs,
// drones and barrels make: bullets, pellets, homing missiles, grenades and
// their pulses, rockets, napalm grenades, napalm, flames, drone bombs,
// csbullets, scatter shots and every explosion. Each function keeps the
// script's name and its draws from the global generator (Fight::global_rng:
// the script's randf_range / randf / randi_range).
//
// A shot lives in its fight's space (egyphys: its wall rays, the armed
// generators' sweep), its place is the fight's (the fight sits at the room's
// origin, as full_run_egy.gd's), its children (pulses, bursts, napalm) are
// made through Fight::shot as the mobs' shots are.
// Script reference: egy_projectile.gd (tools/egy_shots_native_verify).

#include "egy_mobs.h"

namespace egymob {

class Shot {
public:
	Fight *fight = nullptr;
	egyphys::Space *space = nullptr;
	int64_t id = 0; // the caller's own

	// --- EgyProjectile's members ----------------------------------------------
	int64_t kind = 0;
	Vector2 velocity;
	Vector2 position; // top-left, in the fight's space
	bool player_owned = false;
	double charge_left = 0.0;
	int64_t attached_to = 0; // a launcher (Fight::attached_place), 0: none
	Vector2 attach_offset;
	String launch_sound;
	double _age = 0.0, _life = -1.0;
	int64_t _damage = 0;
	Vector2 _size = Vector2(1, 1);
	bool has_art = false;
	Art art;
	double art_rotation = 0.0;
	bool _spent = false, _boosting = false;
	double _speed = 0.0, _next_pulse = 0.0, _mean_vy = 0.0;
	Vector2 _mean_v;
	bool _landed = false;
	int64_t _rest_on = -1; // a collider's id (CollisionObject2D), -1: null
	Vector2 _rest_offset;
	std::set<int64_t> _hit_ids;
	bool _shield_held = false;
	// an original client's shield holds it (retail_player.gd _take:
	// SHIELD_META, its art hidden); playing its destroy state till it frees
	bool shield_meta = false, destroying = false;
	bool freed = false; // queue_free()

	// EgyProjectile.make + _ready
	void ready(Fight *p_fight, egyphys::Space *p_space, int64_t p_kind, const Vector2 &top_left, const Vector2 &vel);
	void step(double delta);
	Vector2 size() const { return _size; }
	Rect2 rect() const { return Rect2(position, _size); }
	Vector2 centre() const { return position + _size * 0.5f; }
	int64_t damage() const { return charge_left > 0.0 ? 0 : _damage; }
	bool is_charging() const { return charge_left > 0.0; }
	void harmless() { _damage = 0; }
	// an Ironclad shield on a server took it (shield_hold)
	void shield_hold();
	// a player's game ended it (net_bullet_end; NetBullets.END_SHIELD = 2)
	void net_bullet_end(int64_t reason);
	// ShieldBlock.play_destroy: its art's destroy state once, then freed
	void play_destroy();
	// the art's clock ran its destroy state out: freed (animation_finished)
	void after_process();
	// the boxes it hurts with now (authored_hit_rects; [] : its rect)
	std::vector<Rect2> authored_hit_rects() const;
	// net_bullet's parts: boxes [rect, amount], stop mask, shield-removable,
	// and its velocity while it flies (has_velocity)
	struct Net {
		std::vector<std::pair<Rect2, int64_t>> boxes;
		int64_t stop = 0;
		bool shield = false;
		bool has_velocity = false;
		Vector2 velocity;
	};
	Net net_bullet() const;
	bool shield_removable() const;

private:
	const Consts *k = nullptr;
	int64_t stop_mask() const;
	int state_with_flags(int64_t flags) const;
	void build_art(const String &vid);
	void face();
	void on_launch();
	void home(double delta);
	Vector2 flame_speed_up(double delta);
	bool checks_now(double delta) const;
	Vector2 target() const;
	struct Hit {
		bool ok = false;
		Vector2 position, normal;
		int collider = -1;
	};
	void bounce(const Vector2 &step_v);
	void stop_short(const Hit &hit);
	void stop_at_face(const Hit &hit);
	void fall_and_stick(const Vector2 &step_v);
	void ride_rest();
	Hit terrain_ahead(const Vector2 &step_v, int64_t mask) const;
	Hit generator_ahead(const Vector2 &step_v) const;
	Hit nearer_hit(const Hit &wall, const Hit &generator, const Vector2 &step_v) const;
	void touch(const Vector2 &from);
	Rect2 touch_area(const Vector2 &from) const;
	void spawn_child(int64_t child_kind, const Vector2 &at_centre);
	void finish(bool expired, bool blocked = false);
	void napalm(const Vector2 &vel);
};

} // namespace egymob
