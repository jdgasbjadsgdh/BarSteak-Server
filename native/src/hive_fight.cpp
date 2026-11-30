#include "hive_fight.h"

#include "shield_play.h"
#include "shield_sweep.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

using godot::Rect2;
using godot::Vector2;
using godot::real_t;

namespace hive {
namespace {

constexpr double PI = 3.14159265358979323846;
constexpr double radians(double degrees) { return degrees * (PI / 180.0); }

const Rect2 capture_rect(606.07f, 16.42f, 145.07f, 191.04f);

// MEASURED: maps/sc_hive/scene.json, first spirit and median of 18
// periods per mouth. Offset is the spawn centre relative to the overlay.
// Initial headings were 177 / 3 degrees in 19 of 19 captures per side.
struct Mouth {
	int index;
	double first, period, heading;
	Vector2 offset;
	std::initializer_list<double> windows;
};

const Mouth spawners[] = {
	{0, 0.515, 3.025, 177, {-76.5f, -54.5f}, {3.437}},
	{3, 1.730, 3.0275, 3, {75.5f, -55.0f}, {2.923, 6.027}},
	{1, 2.336, 3.0305, 177, {-72.0f, -5.0f}, {7.975, 4.684, 5.684, 3.836}},
	{4, 0.965, 3.024, 3, {81.0f, -4.5f}, {7.92, 7.745, 7.72, 3.14}},
	{2, 1.430, 3.0305, 177, {-76.0f, 45.5f}, {5.392}},
	{5, 1.069, 3.031, 3, {79.5f, 45.0f}, {6.625, 3.597, 4.465}},
};

// MEASURED: wire velocities, r4 maps/sc_hive/entities.json. The split
// directions are the reverse of flight +/- 20 degrees.
constexpr double spirit_speed = 62369.86 / 512.0;
constexpr double sliver_speed = 97653.48 / 512.0;
constexpr double windup = 0.792; // spawner emit_ms, from entities.json
constexpr double residue_life = 1.0; // dynamic-templates.json, sc.sliverx
constexpr double residue_fade = 0.528; // authored BPB fade-out

// MEASURED: captured sc.fledge160 objects 32, 31, 30, 14, 11, 13, 12,
// 15, 26, 27, 28, 29 and 25. The last (right-wall sc.ledge) is still.
constexpr double platform_phase[] = {226, 288, 328, 82, 50, 93, 208, 314, 20, 202, 339, 257};

bool ray_rect(Vector2 from, Vector2 to, const Rect2 &box, real_t &fraction, int &face, Vector2 &contact) {
	const Vector2 half = box.size * real_t(0.5);
	const Vector2 centre = box.position + half;
	from -= centre;
	to -= centre;
	const Vector2 step = to - from;
	real_t low = 0;
	real_t high = 1;
	for (int axis = 0; axis < 2; ++axis) {
		if (step[axis] == 0) {
			if (std::abs(from[axis]) > half[axis]) return false;
			continue;
		}
		const real_t sign = step[axis] > 0 ? -1 : 1;
		const real_t entry = (sign * half[axis] - from[axis]) / step[axis];
		const real_t exit = (-sign * half[axis] - from[axis]) / step[axis];
		if (entry > low) {
			low = entry;
			face = (axis + 1) * int(sign);
		}
		high = std::min(high, exit);
		if (low > high) return false;
	}
	fraction = low;
	contact = (from + step * low) + centre;
	return face != 0;
}

} // namespace

Rect2 Shot::hitbox() const {
	// MEASURED: sc.sliverx is 16384 x 16384 mp. Preserve the fight's
	// 18 px spirit/sliver boxes, which are used for its collision rays.
	const real_t side = kind == Kind::residue ? 32 : 18;
	const Vector2 size(side, side);
	return Rect2(position - size * real_t(0.5), size);
}

int Shot::damage(double scale) const {
	if (disarmed || (ending && kind != Kind::residue)) return 0;
	const int base = kind == Kind::spirit ? 20 : (kind == Kind::sliver ? 35 : 45);
	return int(base * scale);
}

Fight::Fight(bool elite, std::vector<Rect2> walls, std::vector<Rect2> platforms, Durations clips) :
		speed_scale(elite ? 1.25 : 1), stage_health(elite ? 25000 : 20000), health(stage_health),
		durations(clips), solids(std::move(walls)), ledge_bases(std::move(platforms)), ledges(ledge_bases) {
	steering.instantiate();
	steering->set_seed(0x5C1B);
	for (size_t i = 0; i < next_spirit.size(); ++i) {
		next_spirit[i] = spawners[i].first / scale();
		next_windup[i] = next_spirit[i] - windup / scale();
		mouth_art[i * 2].play(Clip::mouth);
		mouth_art[i * 2 + 1].play(Clip::fire);
	}
}

Rect2 Fight::boss_box() const {
	return Rect2(capture_rect.get_center() - capture_rect.size * real_t(0.5), capture_rect.size);
}

double Fight::flash() const {
	return since_damage_ms < 0 ? 0 : std::max(0.0, (132.0 - since_damage_ms) / 132.0);
}

void Fight::finish(Shot &shot) {
	if (shot.ending) return;
	shot.ending = true;
	shot.art.play(shot.kind == Shot::Kind::spirit ? Clip::spirit_pop : Clip::sliver_pop);
}

void Fight::hit(int64_t dealt) {
	if (!alive() || dealt <= 0) return;
	health = std::max<int64_t>(phase > 4 ? 0 : 1, health - dealt);
	since_damage_ms = 0;
	if (alive()) return;
	for (Shot &shot : projectiles) {
		if (shot.disarmed && shot.kind == Shot::Kind::residue) continue;
		shot.disarmed = true;
		if (shot.kind == Shot::Kind::residue && !shot.ending) {
			shot.ending = true;
			shot.art.play(Clip::fade);
		} else if (shot.kind != Shot::Kind::residue) {
			finish(shot);
		}
	}
}

bool Fight::take_shield(Shot &shot, const godot::Array &shields, const Vector2 &moved) {
	if (shields.is_empty() || !ShieldSweep::swept_touches(shields, shot.hitbox(), moved)) return false;
	// USER-REQUESTED (2026-11-18): a spirit or sliver taken by an
	// Ironclad before its terrain retire leaves no split or residue.
	// Keep its harmless box for the client's Reflect (RetailPlayer._take).
	shot.held = shot.disarmed = true;
	return true;
}

void Fight::end_shield(uint64_t serial) {
	for (Shot &shot : projectiles) {
		if (shot.serial != serial || shot.kind == Shot::Kind::residue) continue;
		if (shot.held) shot.removed = true;
		else if (!shot.disarmed) finish(shot);
		return;
	}
}

Shot &Fight::spawn(Shot::Kind kind, Vector2 at, Vector2 velocity, Clip clip) {
	projectiles.push_back({next_shot++, kind, at, velocity});
	Shot &shot = projectiles.back();
	shot.art.play(clip);
	return shot;
}

void Fight::fire(double dt) {
	firing_age += dt;
	for (size_t i = 0; i < next_spirit.size(); ++i) {
		const Mouth &mouth = spawners[i];
		const double period = mouth.period / scale();
		while (next_windup[i] <= firing_age) {
			if (next_windup[i] >= 0) {
				mouth_art[mouth.index * 2 + 1].play(Clip::fire);
				mouth_firing[mouth.index] = true;
			}
			next_windup[i] += period;
		}
		while (next_spirit[i] <= firing_age) {
			const Vector2 velocity = Vector2::from_angle(real_t(radians(mouth.heading))) * real_t(spirit_speed * scale());
			Shot &shot = spawn(Shot::Kind::spirit, capture_rect.get_center() + mouth.offset, velocity, Clip::spirit);
			shot.seek_seconds = mouth.windows.begin()[steering->randi() % mouth.windows.size()];
			next_spirit[i] += period;
		}
	}
}

void Fight::seek(Shot &shot, double dt, const std::vector<Player> &players) const {
	const double interval = 0.05 / scale();
	shot.seek_age += dt;
	if (shot.seek_age < interval) return;
	const double turns = std::floor(shot.seek_age / interval);
	shot.seek_age -= turns * interval;
	const Player *target = nullptr;
	real_t nearest = std::numeric_limits<real_t>::infinity();
	// INFERRED: NetPlayers.pick chooses the nearest targetable player's feet.
	for (const Player &player : players) {
		const real_t distance = player.feet.distance_squared_to(shot.position);
		if (player.targetable && distance < nearest) {
			target = &player;
			nearest = distance;
		}
	}
	if (!target) return;
	const Vector2 aim = target->feet - Vector2(0, real_t(target->height * 0.5));
	const double difference = godot::Math::wrapf(double((aim - shot.position).angle()) - shot.velocity.angle(), -PI, PI);
	const double turn = radians(3.0) * turns;
	shot.velocity = shot.velocity.rotated(real_t(std::clamp(difference, -turn, turn)));
}

bool Fight::surface(Vector2 from, Vector2 step, bool one_way, Vector2 &at) const {
	const Vector2 direction = step.normalized();
	const Vector2 across = Vector2(-step.y, step.x).normalized();
	for (real_t offset : {real_t(0), real_t(9), real_t(-9)}) {
		const Vector2 start = from + across * offset;
		const Vector2 end = start + step + direction * real_t(9);
		real_t nearest = 2;
		Vector2 contact;
		auto test = [&](const Rect2 &box, bool platform) {
			int face = 0;
			real_t fraction = 0;
			Vector2 hit;
			if (!ray_rect(start, end, box, fraction, face, hit) || fraction >= nearest ||
					(platform && face != -2)) return;
			nearest = fraction;
			contact = hit;
		};
		for (const Rect2 &wall : solids) test(wall, false);
		if (one_way && step.y > 0) {
			for (const Rect2 &ledge : ledges) test(ledge, true);
		}
		if (nearest <= 1) {
			at = contact - direction * real_t(0.5);
			return true;
		}
	}
	return false;
}

Vector2 Fight::clear_origin(Vector2 origin, Vector2 back) const {
	for (int i = 0; i < 64; ++i) {
		const Rect2 box(origin - Vector2(9, 9), Vector2(18, 18));
		const auto intersects = [&](const Rect2 &rect) { return rect.intersects(box, true); };
		if (std::none_of(solids.begin(), solids.end(), intersects) &&
				std::none_of(ledges.begin(), ledges.end(), intersects)) break;
		origin += back * real_t(0.5);
	}
	return origin;
}

void Fight::step_shot(Shot &shot, double dt, const std::vector<Player> &players, const godot::Array &shields) {
	if (shot.removed) return;
	if (shot.held) {
		shot.held_ms += dt * 1000.0;
		if (shot.held_ms >= ShieldPlay::SHIELD_GRACE_MS) shot.removed = true;
		return;
	}
	if (shot.kind == Shot::Kind::residue) {
		shot.age += dt;
		if (!shot.ending && shot.age >= (residue_life - residue_fade) / scale()) {
			shot.ending = true;
			shot.art.play(Clip::fade);
		}
		if (shot.age >= residue_life / scale() + 0.1) shot.removed = true;
		return;
	}
	if (shot.ending) return;
	shot.age += dt;
	if (shot.age >= 30.0 / scale()) {
		finish(shot);
		return;
	}
	if (shot.kind == Shot::Kind::spirit && shot.age < shot.seek_seconds / scale()) seek(shot, dt, players);
	const Vector2 step = shot.velocity * real_t(dt);
	const Vector2 before = shot.position;
	if (!surface(shot.position, step, shot.kind == Shot::Kind::sliver, shot.position)) {
		// USER-STATED (2026-10-14): a shot flies through the player. Native
		// clients decide the touch from the published damage box.
		shot.position += step;
		take_shield(shot, shields, shot.position - before);
		return;
	}
	if (take_shield(shot, shields, shot.position - before)) return;
	if (shot.kind == Shot::Kind::spirit) {
		const Vector2 back = (-shot.velocity).normalized();
		const Vector2 origin = clear_origin(shot.position, back);
		for (double angle : {20.0, -20.0}) {
			const Vector2 v = back.rotated(real_t(radians(angle))) * real_t(sliver_speed * scale());
			spawn(Shot::Kind::sliver, origin, v, Clip::sliver);
		}
	} else {
		spawn(Shot::Kind::residue, shot.position, Vector2(), Clip::appear);
	}
	finish(shot);
}

real_t Fight::platform_offset(size_t index) const {
	if (platform_age_ms == 0 || index >= std::size(platform_phase)) return 0;
	// DECOMPILED MoveUtil::evaluateSinusoidal: 2000 ms period,
	// amplitude 1000 mPixels, individual phase offsets in degrees.
	const double angle = platform_phase[index] + platform_age_ms * 360.0 / 2000.0;
	return real_t((1000.0 / 512.0) * std::sin(radians(angle)));
}

void Fight::step(double dt, const std::vector<Player> &players, const godot::Array &shields) {
	const size_t before = projectiles.size();
	platform_age_ms += dt * 1000.0;
	for (size_t i = 0; i < ledges.size() && i < std::size(platform_phase); ++i) {
		const Rect2 &base = ledge_bases[i];
		ledges[i].position.y = (base.get_center().y + platform_offset(i)) - base.size.y * real_t(0.5);
	}
	if (alive()) {
		since_damage_ms += since_damage_ms >= 0 ? dt * 1000.0 : 0;
		phase_age += dt;
		// USER-REPORTED (2026-10-22): each of the four refills requires
		// both the elapsed stage minimum and the spent HP. Then the
		// next stage gets its full timer. The fourth refill unlocks death.
		if (phase <= 4 && health == 1 && phase_age >= 15.0 / scale()) {
			++phase;
			health = stage_health;
			phase_age = 0;
		}
		fire(dt);
	}
	for (size_t i = 0; i < before; ++i) step_shot(projectiles[i], dt, players, shields);
	if (!shields.is_empty()) {
		for (size_t i = before; i < projectiles.size(); ++i) {
			Shot &shot = projectiles[i];
			if (shot.kind != Shot::Kind::residue) take_shield(shot, shields, Vector2());
		}
	}
}

bool Fight::advance(Animation &animation, double dt) {
	if (animation.finished) return false;
	animation.ms += (dt * 1000.0) * scale();
	const int duration = durations[size_t(animation.clip)];
	if (duration == 0 || animation.ms < duration) return false;
	switch (animation.clip) {
		case Clip::fire:
		case Clip::spirit_pop:
		case Clip::sliver_pop:
		case Clip::appear:
		case Clip::fade:
			animation.ms = duration;
			animation.finished = true;
			return true;
		default:
			return false;
	}
}

void Fight::advance_art(double dt) {
	if (alive()) {
		advance(body_art, dt);
		advance(vines_art, dt);
		for (size_t i = 0; i < mouths_firing().size(); ++i) {
			advance(mouth_art[i * 2], dt);
			if (advance(mouth_art[i * 2 + 1], dt)) mouth_firing[i] = false;
		}
	}
	for (Shot &shot : projectiles) {
		if (shot.removed || !advance(shot.art, dt)) continue;
		if (shot.art.clip == Clip::appear) shot.art.play(Clip::residue);
		else shot.removed = true;
	}
	projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(),
		[](const Shot &shot) { return shot.removed; }), projectiles.end());
}

} // namespace hive
