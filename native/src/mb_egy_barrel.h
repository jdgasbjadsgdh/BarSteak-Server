#pragma once

// The Graveyard boss arena's barrels without the engine (lane MB, for lane
// MA's maegy::BossFight): game/scripts/egy_barrel.gd's EgyBarrel, statement
// for statement, on lane W's egyphys::Space. A standing barrel
// (`hulk.standingbarrel`, 32 x 48, 100 hp) is a one-way ledge (a static body
// on layer 2, one-way down, margin 3) players stand on and use; any player
// hit breaks it; used, it turns into a `hulk.rollingbarrel` (32 x 32) sent
// the way the player faces, falling in 20 ms steps (PhysicsBody2D.test_move
// against layers 1 and 2), until it meets a surface or touches an enemy, a
// drone or a standing barrel (its 150 lands on the first, in their groups'
// order); broken, it leaves the player-owned `hulk.barrelx` blast centred on
// it. No chain: the blast is a plain 48 x 48 box (EgyFight.player_blast).
//
// The fight (egybarrel::Host) makes the blast, plays the sound and answers
// the rolling barrel's touch; it calls step() where the barrel's
// _physics_process runs (after the fight's own step: the barrels are
// children of its _mobs) and removes a freed barrel's collider at the
// frame's end (queue_free). The art is kept as BpbSprite's state for the
// publication (animation, state index, facing, restarts).
// Script reference: egy_barrel.gd. Built only with lane W's egy_physics.h
// in the tree (until its series is merged, nothing here compiles).

#if __has_include("egy_physics.h")
#define MB_EGY_BARREL 1
#include "egy_physics.h"

#include <godot_cpp/variant/string.hpp>

namespace egybarrel {

using godot::real_t;
using godot::Rect2;
using godot::String;
using godot::Vector2;

class Barrel;

class Host {
public:
	virtual ~Host() {}
	// break_now: EgyProjectile.make(projectile_host, BARRELX, top_left,
	// Vector2.ZERO, fight) with player_owned
	virtual void barrel_blast(const Vector2 &top_left, Barrel &from) = 0;
	// EgyShip.sfx(name, barrel)
	virtual void barrel_sfx(const String &name, Barrel &from) = 0;
	// _touch: the first live node of the groups egy_enemies, egy_drones,
	// egy_barrels (in that order, each in its tree order; never `self`)
	// whose body_rect() / rect() meets `box`: its take_damage(amount, false,
	// 0, that rect's centre); true when one was hit
	virtual bool barrel_touch(const Rect2 &box, double amount, Barrel &self) = 0;
};

class Barrel {
public:
	static constexpr real_t W = 32.0f, H = 48.0f, ROLL_W = 32.0f, ROLL_H = 32.0f;
	static constexpr double BARREL_SPEED = 59000.0 / 512.0;
	static constexpr double BARREL_HOP = -78000.0 / 512.0;
	static constexpr double GRAVITY = 340000.0 / 512.0;
	static constexpr double TERMINAL = 160000.0 / 512.0;
	static constexpr double ROLL_STEP = 0.02;
	static constexpr int64_t ROLL_DAMAGE = 150;
	static constexpr int64_t ROLL_POSE = 1;
	static constexpr double ROLL_GIVE_UP = 6.0;
	// P.DATA[BARRELX]'s size
	static constexpr real_t BLAST_W = 48.0f, BLAST_H = 48.0f;

	Host *host = nullptr;
	int64_t id = 0; // its collider's id in the space (the caller's)
	Vector2 position; // the StaticBody2D's (its top-left)
	int64_t hitpoints = 100;
	bool broken = false, rolling = false;
	// queue_free asked: the caller drops it, and its collider, at the frame's end
	bool freed = false;
	// usable (Interactable present): standing and whole
	bool usable() const { return !broken && !rolling && !freed; }
	Vector2 vel;
	double rolled_for = 0.0;
	// BpbSprite: the clip, its state index, facing, and a restart count (each
	// play_state_index(..., restart) begins the state again)
	String animation = "hulk.standingbarrel";
	int64_t art_state = 0;
	real_t art_facing = 1.0f;
	int64_t art_restarts = 0;
	Vector2 art_position() const { return rolling ? Vector2(ROLL_W * 0.5f, ROLL_H) : Vector2(W * 0.5f, H); }

	// _ready: the static body (layer 2, one-way down, margin 3), the shape
	// at SIZE / 2 in it
	void place(egyphys::Space &space, int64_t p_id, const Vector2 &p_position);
	Rect2 rect() const;
	// MEASURED (hulk.standingbarrel, REMOVETYPE 1)
	bool dies_at_zero_hp() const { return !broken && !rolling; }
	// any player hit breaks it (a rolling barrel has no hit points)
	void take_damage(double amount);
	// mechanics.interact: rolling the way `direction` (-1, 1), its feet kept
	void kick(egyphys::Space &space, int direction);
	// _physics_process
	void step(egyphys::Space &space, double delta);
	void break_now();

private:
	bool touch();
};

} // namespace egybarrel

#endif // __has_include("egy_physics.h")
