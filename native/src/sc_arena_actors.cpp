#include "sc_arena_actors.h"

#include <algorithm>
#include <cmath>
#include <limits>

using godot::Rect2;
using godot::Vector2;
using godot::real_t;

namespace sc_arena {
namespace {

constexpr double pi = 3.14159265358979323846;
constexpr double infinity = std::numeric_limits<double>::infinity();

const Vector2 squid_size(48, 48), hopper_size(16, 32);
const Rect2 arena(-256, 16, 2064, 1968);
constexpr double marker_time = 1.981; // MEASURED spawn to squid
constexpr double spawn_protection = 0.5; // COMMUNITY: it can take damage but cannot die
constexpr double flash_duration = 132.0;

void step_flash(double &since, double dt) {
	if (since < 0) return;
	since += dt * 1000.0;
	if (since > flash_duration) since = -1;
}

double flash_level(double since) {
	return since < 0 ? 0 : (flash_duration - since) / flash_duration;
}

} // namespace

std::optional<Vector2> nearest(const std::vector<Target> &players, Vector2 at) {
	std::optional<Vector2> result;
	double distance = infinity;
	for (const Target &player : players) {
		if (!player.targetable) continue;
		const double candidate = player.feet.distance_squared_to(at);
		if (candidate < distance) {
			result = player.feet;
			distance = candidate;
		}
	}
	return result;
}

void ActorArt::play(const godot::String &clip) {
	key = clip;
	ms = 0;
}

Squid::Squid(uint64_t serial, Vector2 hand, Vector2 target, uint64_t seed, bool elite) :
		serial(serial), position(hand), from(hand), destination(target), elite(elite) {
	rng.instantiate();
	rng->set_seed(seed);
}

Rect2 Squid::box() const { return {position, squid_size}; }
double Squid::flash() const { return flash_level(since_damage_ms); }
bool Squid::can_die() const { return age >= marker_time + spawn_protection; }

int Squid::contact_damage() const {
	return state == State::alive && (hp > 0 || !can_die()) ? (elite ? 25 : 20) : 0;
}

void Squid::die() {
	state = State::dying;
	dying_for = 0;
	art.play("scboss/squid/die");
}

void Squid::hit(int64_t dealt) {
	if (state != State::alive || dealt <= 0) return;
	hp -= dealt;
	since_damage_ms = 0;
	if (hp <= 0 && can_die()) die();
}

void Squid::art_finished() {
	if (state == State::dying) gone = true;
	else if (art.key == "scboss/squid/shoot") art.play("scboss/squid");
}

void Squid::emerge() {
	state = State::alive;
	hp = elite ? 2250 : 1500;
	since_shot = 0;
	// MEASURED: recorded turn deciles at 59.6 px/s. Direction
	// at birth and the sense of the turn are independent draws.
	constexpr double turns[] = {0, 0, 0, 0, 0, 0, 0, 6.8, 11.4, 14.8, 21.1};
	heading = rng->randf_range(0, real_t(2 * pi));
	const double u = double(rng->randf()) * 10;
	const int i = std::min(int(u), 9);
	const double draw = turns[i] + (turns[i + 1] - turns[i]) * (u - i);
	turn = draw * (pi / 180) * (rng->randf() < 0.5 ? 1 : -1);
	art.play("scboss/squid");
}

std::vector<SquidShot> Squid::fire(const std::vector<Target> &players) {
	const Vector2 at = position + squid_size * real_t(0.5);
	const auto target = nearest(players, at);
	if (!target) return {};
	const Vector2 aim = (*target - at).normalized();
	int count = 1;
	if (elite) {
		const double roll = rng->randf();
		// Elite 1/2/3-shot distribution (SCArena.ELITE).
		count = roll < 0.5 ? 1 : (roll < 0.8 ? 2 : 3);
	}
	std::vector<SquidShot> launches;
	for (int i = 0; i < count; ++i) {
		const double angle = (i - (count - 1) * 0.5) * (12 * pi / 180);
		launches.push_back({at, aim.rotated(real_t(angle)) * real_t(78000.0 / 512)});
	}
	art.play("scboss/squid/shoot");
	return launches;
}

std::vector<SquidShot> Squid::step(double dt, const std::vector<Target> &players) {
	age += dt;
	step_flash(since_damage_ms, dt);
	if (state == State::marker) {
		position = from.lerp(destination, real_t(std::min(age / 2.0, 1.0)));
		if (age >= marker_time) emerge();
		return {};
	}
	if (state == State::dying) {
		dying_for += dt;
		if (dying_for >= 0.6) gone = true;
		return {};
	}
	if (hp <= 0 && can_die()) {
		die();
		return {};
	}
	heading = godot::Math::wrapf(heading + turn * dt, -pi, pi);
	velocity = Vector2(real_t(std::cos(heading)), real_t(std::sin(heading))) * real_t(59.6) * real_t(elite ? 1.2 : 1.0);
	position += velocity * real_t(dt);
	const Vector2 limit = arena.get_end() - squid_size;
	// INFERRED: the recordings did not show what happens at the edge;
	// preserve SCSquid's reflection and clamp at each wall.
	if (position.x < arena.position.x || position.x > limit.x) {
		heading = pi - heading;
		position.x = std::clamp(position.x, arena.position.x, limit.x);
	}
	if (position.y < arena.position.y || position.y > limit.y) {
		heading = -heading;
		position.y = std::clamp(position.y, arena.position.y, limit.y);
	}
	since_shot += dt;
	const double due = armed ? 5.03 / (elite ? 1.2 : 1.0) : 2.35;
	if (since_shot < due) return {};
	since_shot = 0;
	armed = true;
	return fire(players);
}

Hopper::Hopper(uint64_t serial, Vector2 at, uint64_t seed, bool elite) :
		serial(serial), position(at), hp(elite ? 750 : 500), floor_despawn(infinity), elite(elite) {
	rng.instantiate();
	rng->set_seed(seed);
	// INFERRED choice: the direction is independent of where players stand.
	facing = rng->randf() < 0.5 ? 1.0 : -1.0;
}

Rect2 Hopper::box() const { return {position, hopper_size}; }
double Hopper::flash() const { return flash_level(since_damage_ms); }
int Hopper::contact_damage() const { return dying ? 0 : (elite ? 19 : 15); }

void Hopper::die() {
	dying = true;
	exploding = false;
	dying_for = 0;
	art.play("scboss/hopper/die");
}

bool Hopper::explode() {
	if (dying || !exploding) return false;
	dying = gone = true;
	exploding = false;
	return true;
}

bool Hopper::art_finished() {
	if (dying) gone = true;
	return explode();
}

void Hopper::hit(int64_t dealt) {
	if (dying || gone || dealt <= 0) return;
	hp -= dealt;
	since_damage_ms = 0;
	if (hp <= 0) die();
}

bool Hopper::step(double dt, const ActorRay &ray) {
	step_flash(since_damage_ms, dt);
	if (dying) {
		dying_for += dt;
		if (dying_for >= 0.66) gone = true;
		return false;
	}
	age += dt;
	if (exploding) {
		exploding_for += dt;
		return exploding_for >= 0.528 && explode();
	}
	// MEASURED: 76.2 px/s run, crouch before takeoff, 312.5 px/s fall cap.
	constexpr double speed = 76.2, interval = 1.6, crouch_time = 0.330;
	const Vector2 mid = position + hopper_size * real_t(0.5);
	if (ray(mid, mid + Vector2(real_t(facing * (9 + speed * dt)), 0), false)) facing = -facing;
	bool grounded = false;
	if (velocity.y >= 0) {
		const Vector2 feet = position + Vector2(8, 32);
		const real_t reach = real_t(std::max(3.0, velocity.y * dt + 1));
		if (const auto top = ray(feet - Vector2(0, 2), feet + Vector2(0, reach), true)) {
			grounded = true;
			position.y = top->y - 32;
		}
	}
	auto play = [this](const char *key) { if (art.key != key) art.play(key); };
	if (grounded && age >= next_hop && crouching < 0) {
		crouching = 0;
		play("scboss/hopper/crouch");
	}
	if (crouching >= 0) {
		crouching += dt;
		if (crouching >= crouch_time) {
			crouching = -1;
			velocity.y = -336;
			rise_for = 0.066;
			play("scboss/hopper/rise");
			next_hop = age + interval;
		}
	} else if (grounded) {
		rise_for = 0;
		play("scboss/hopper");
	} else {
		rise_for = std::max(0.0, rise_for - dt);
		if (rise_for == 0) play("scboss/hopper/air");
	}
	velocity.x = crouching >= 0 ? 0 : real_t(facing * speed);
	if (!grounded || velocity.y < 0) velocity.y = real_t(std::min(velocity.y + 650.0 * dt, 312.5));
	else velocity.y = 0;
	position += velocity * real_t(dt);
	if (position.y > 1968) {
		die();
		return false;
	}
	if (grounded && floor_despawn == infinity && position.y + 32 >= 1983.5) {
		const double from_birth = rng->randf_range(10.54f, 10.65f);
		const double on_floor = rng->randf_range(0.27f, 0.43f);
		floor_despawn = std::max(from_birth, age + on_floor);
	}
	if (age >= floor_despawn - 0.528) {
		exploding = true;
		exploding_for = 0;
		velocity = Vector2();
		play("scboss/hopper/windup");
	}
	return false;
}

} // namespace sc_arena
