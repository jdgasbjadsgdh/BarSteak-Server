// The Graveyard boss arena's barrels without the engine (see mb_egy_barrel.h).

#include "mb_egy_barrel.h"

#ifdef MB_EGY_BARREL

#include <algorithm>
#include <cmath>

namespace egybarrel {

void Barrel::place(egyphys::Space &space, int64_t p_id, const Vector2 &p_position) {
	id = p_id;
	position = p_position;
	// a StaticBody2D on layer 2 (a one-way ledge, down, margin 3), its
	// RectangleShape2D of SIZE at SIZE / 2
	const Vector2 size(W, H);
	space.add(id, egyphys::Shape::rectangle(size * 0.5f), position, size * 0.5f, 2, true, 3.0f, false);
}

Rect2 Barrel::rect() const { return rolling ? Rect2(position, Vector2(ROLL_W, ROLL_H)) : Rect2(position, Vector2(W, H)); }

void Barrel::take_damage(double amount) {
	// MEASURED: any player hit breaks it, whatever its size; a rolling barrel
	// has no hitpoints (HITPOINTS=-1)
	if (broken || rolling || amount < 1.0) return;
	hitpoints = std::max<int64_t>(hitpoints - int64_t(std::round(amount)), 0);
	break_now();
}

void Barrel::kick(egyphys::Space &space, int direction) {
	if (broken || rolling) return;
	rolling = true;
	position.y += H - ROLL_H;
	vel = Vector2(real_t(double(direction) * BARREL_SPEED), real_t(BARREL_HOP));
	// not a ledge, not a target while it rolls (its own moves test layers 1 and 2)
	// (CollisionObject2D.collision_layer = 0: at once on the server)
	const int at = space.find(id);
	if (at >= 0) space.colliders[at].layer = 0;
	animation = "hulk.rollingbarrel";
	art_facing = real_t(direction);
	art_state = ROLL_POSE;
	art_restarts += 1;
}

void Barrel::step(egyphys::Space &space, double delta) {
	if (!rolling || broken || freed) return;
	rolled_for += delta;
	if (rolled_for > ROLL_GIVE_UP) {
		freed = true;
		return;
	}
	// the body's transform as the server has it: where the last frame left it
	// (a moved node's transform reaches the server at the transform flush)
	const Vector2 server = position;
	egyphys::BodyShape shape;
	shape.shape = egyphys::Shape::rectangle(Vector2(ROLL_W, ROLL_H) * 0.5f);
	shape.shape_offset = Vector2(ROLL_W, ROLL_H) * 0.5f;
	shape.mask = 1 | 2;
	shape.self_id = id;
	double left = delta;
	while (left > 1e-8) {
		const double st = std::min(ROLL_STEP, left);
		left -= st;
		const double nv = std::min(TERMINAL, double(vel.y) + GRAVITY * st);
		const Vector2 motion(real_t(double(vel.x) * st), real_t((double(vel.y) + nv) * st * 0.5));
		vel.y = real_t(nv);
		egyphys::MotionResult hit;
		// PhysicsBody2D.test_move(global_transform, motion, hit): margin 0.08
		if (space.test_body_motion(shape, server, position, motion, 0.08f, false, &hit)) {
			position += hit.travel;
			break_now();
			return;
		}
		position += motion;
		if (touch()) return;
	}
}

// removetype 7: its 150 lands on the first enemy or standing barrel it meets
bool Barrel::touch() {
	if (host == nullptr || !host->barrel_touch(rect(), double(ROLL_DAMAGE), *this)) return false;
	break_now();
	return true;
}

void Barrel::break_now() {
	if (broken) return;
	broken = true;
	if (host != nullptr) {
		host->barrel_blast(rect().get_center() - Vector2(BLAST_W, BLAST_H) * 0.5f, *this);
		host->barrel_sfx("barrelx", *this);
	}
	freed = true;
}

} // namespace egybarrel

#endif // MB_EGY_BARREL
