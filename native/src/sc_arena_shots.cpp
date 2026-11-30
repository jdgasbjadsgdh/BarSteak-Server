#include "sc_arena_shots.h"

#include "sc_arena_formations.h"
#include "sc_arena_terrain.h"
#include "shield_sweep.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

using namespace godot;

namespace sc_arena {
namespace {

constexpr double inf = std::numeric_limits<double>::infinity();
constexpr double tau = 6.28318530717958647692;

Dictionary row(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary result;
	for (const auto &field : fields) result[field.first] = field.second;
	return result;
}

constexpr const char *clip_names[] = {"scboss/squid/shot", "scboss/shot/dshot", "scboss/shot/rshot",
	"scboss/shot/plinkos", "scboss/shot/gshot", "scboss/shot/gshot", "scboss/shot/bomb",
	"scboss/shot/bits", "scboss/shot/scream"};
const Vector2 sizes[] = {{10, 10}, {16, 16}, {16, 16}, {24, 24}, {32, 32}, {32, 32}, {32, 32}, {8, 8}, {64, 480}};
constexpr double lifetimes[] = {inf, inf, inf, inf, 8, 1.25, 12, 1.5, 10};
const Rect2 arena(-256, 16, 2064, 1968);

double motion_axis(double o, const Dictionary &v, const String &key, double ms) {
	const double speed = v.get(key + String("vel"), 0), accel = v.get(key + String("accel"), 0);
	const double low = v.get(String("min") + key + "vel", -inf), high = v.get(String("max") + key + "vel", inf);
	const double end = speed + accel * ms;
	if (accel != 0 && (end < low || end > high)) {
		const double limit = end < low ? low : high;
		const double before = std::clamp((limit - speed) / accel, 0.0, ms);
		return o + (speed * before + 0.5 * accel * before * before + limit * (ms - before)) / 256;
	}
	return o + (speed * ms + 0.5 * accel * ms * ms) / 256;
}

Vector2 point(const Dictionary &entry, Vector2 fallback = {}) {
	return Vector2(double(entry.get("xmp", fallback.x)), double(entry.get("ymp", fallback.y)));
}

Dictionary move_to(Vector2 at, double ms) {
	return row({{"to", row({{"xmp", double(at.x)}, {"ymp", double(at.y)}, {"dt", ms}})}});
}

} // namespace

ShotTerrain::ShotTerrain() {
	kernel.instantiate();
	Array walls;
	for (const Rect2 &box : solid_walls) walls.append(box);
	kernel->set_solid(walls);
}

void ShotTerrain::set_platforms(const std::vector<Platforms::Piece> &pieces) {
	std::unordered_set<uint64_t> present;
	Array surfaces;
	for (const auto &piece : pieces) {
		present.insert(piece.serial);
		auto &identity = identities[piece.serial];
		if (identity.is_null()) identity.instantiate();
		// ScShotKernel uses the object's ID solely for supporting a
		// perching plinko. These tokens are kept by the room.
		surfaces.append(row({{"id", identity.ptr()}, {"box", piece.box()},
			{"old", Rect2(piece.position + piece.previous - piece.position, piece.size)},
			{"one_way", piece.one_way}}));
	}
	for (auto it = identities.begin(); it != identities.end();) {
		if (present.count(it->first)) ++it;
		else it = identities.erase(it);
	}
	kernel->set_surfaces(surfaces);
}

std::optional<Vector2> ShotTerrain::impact(Vector2 at, Vector2 step, Vector2 size) const {
	const Array hit = kernel->terrain_ahead(at, step, size, 1);
	if (hit.is_empty()) return {};
	return Vector2(hit[3]);
}

double ShotTerrain::landing(Vector2 from, Vector2 to, Vector2 size) const {
	return kernel->landing_top(from, to, size);
}

Array ShotTerrain::plinko(Vector2 at, Vector2 v, Vector2 size, double dt, int64_t support) const {
	return kernel->plinko(at, v, size, dt, support);
}

// SCReferenceMotion integrates captured moves in mp (MIT reference motion.py).
Vector2 Shot::Motion::at(double when) const {
	double ms = std::max(0.0, (when - since) * 1000);
	if (move.has("vel")) {
		const Dictionary v = move["vel"];
		return Vector2(motion_axis(begin.x, v, "x", ms), motion_axis(begin.y, v, "y", ms));
	}
	if (move.has("elliptical")) {
		const Dictionary e = move["elliptical"];
		const double angle = double(e.get("angle", 0)) * tau / 360;
		const double theta = (ms + double(e.get("pos", 0))) * tau / std::max(1.0, double(e.get("period", 10000)));
		const double a = double(e.get("radiusamp", 0)) * std::cos(theta);
		const double b = double(e.get("radiusbmp", 0)) * std::sin(theta);
		return Vector2(double(e.get("xmp", begin.x)) + a * std::cos(angle) - b * std::sin(angle),
			double(e.get("ymp", begin.y)) + a * std::sin(angle) + b * std::cos(angle));
	}
	Vector2 pos = begin;
	const Dictionary wp = move.get("waypoint", Dictionary());
	Array points = wp.get("points", Array());
	if (move.has("to")) {
		const Dictionary to = move["to"];
		points = Array::make(to);
		ms += double(to.get("pos", 0));
		if (to.has("start")) pos = point(to["start"], pos);
	} else if (bool(wp.get("loop", false))) {
		double total = 0;
		for (int64_t i = 0; i < points.size(); ++i) total += std::max(1.0, double(Dictionary(points[i]).get("dt", 1)));
		if (total > 0) ms = std::fmod(ms, total);
	}
	for (int64_t i = 0; i < points.size(); ++i) {
		const Dictionary entry = points[i];
		const double dt = std::max(1.0, double(entry.get("dt", 1)));
		const Vector2 next = point(entry, pos);
		if (ms < dt) return pos.lerp(next, real_t(ms / dt));
		pos = next;
		ms -= dt;
	}
	return pos;
}

void Shot::Motion::set(const Dictionary &value, double when) {
	begin = at(when);
	since = when;
	move = value;
}

Shot::Shot(uint64_t serial, ShotKind kind, Vector2 at, Vector2 v, bool elite) :
		serial(serial), kind(kind), velocity(v), size(sizes[size_t(kind)]),
		life(lifetimes[size_t(kind)]), scale(elite && kind != ShotKind::scream ? 1.2 : 1.0),
		fall_at(inf), elite(elite) {
	position = at - size * real_t(0.5);
	if (kind == ShotKind::squid) anim = row({{"animid", 5}, {"time", 528}});
}

String Shot::clip() const { return clip_names[size_t(kind)]; }
Vector2 Shot::centre() const { return position + size * real_t(0.5); }
int Shot::damage() const { return charging || held || kind == ShotKind::scream ? 0 : (elite ? 25 : 20); }

bool Shot::shieldable() const {
	return kind == ShotKind::squid || kind == ShotKind::lob || kind == ShotKind::launch ||
		kind == ShotKind::plinko || kind == ShotKind::bomb;
}

void Shot::charge() {
	charging = true;
	age = animation_at = 0;
	anim = row({{"animid", 1}, {"time", 1056}, {"loop", true}});
}

void Shot::release(Vector2 at, Vector2 v) {
	charging = false;
	position = at - size * real_t(0.5);
	velocity = v;
	age = real_age = pose_at = animation_at = 0;
	anim = row({{"animid", 5}, {"time", 528}});
}

void Shot::reference(const Dictionary &profile, Vector2 shift,
		double window, const Dictionary &rshot, RandomNumberGenerator &rng) {
	const Dictionary props = profile["props"];
	reference_duration = profile["duration"];
	if (bool(profile.get("prescaled", false))) scale = 1;
	life = inf;
	fall_at = profile.get("fall_at", inf);
	fall_move = profile.get("fall_move", Dictionary());
	pose = props.get("pose", 1);
	facing = props.get("facing", 0);
	rotate = props.get("rotate", false);
	size = Vector2(double(props["wmp"]), double(props["hmp"])) / real_t(512);
	offset = shift;
	anim = props.get("animprops", Dictionary());
	position = point(props) / real_t(512) + offset;
	motion = Motion{point(props)};
	if (props.has("move")) motion->set(props["move"], 0);
	commands = Array(profile["commands"]).duplicate();
	if (profile.has("plinko_velocity")) {
		const Array v = profile["plinko_velocity"];
		velocity = Vector2(double(v[0]), double(v[1])) / real_t(512);
		motion.reset();
	} else if (kind == ShotKind::launch) recall(profile, rshot, window, rng);
	apply(0);
}

void Shot::recall(const Dictionary &profile, const Dictionary &rshot, double window, RandomNumberGenerator &rng) {
	if (profile.has("recall")) {
		const Array plan = profile["recall"];
		const double span = plan[1];
		reference_duration = std::min(double(plan[0]), window - span - 0.55) + span + 0.06;
		return;
	}
	if (!profile.has("outbound")) return;
	const Array plan = profile["outbound"];
	const Vector2 from = motion->begin, far{real_t(double(plan[1])), real_t(double(plan[2]))};
	const double at = plan[0], speed = profile.get("native_speed", 1.0);
	const double distance = far.distance_to(from) / 256.0;
	double stall = at;
	auto append_move = [&](double t, Vector2 target, double dt) {
		commands.append(row({{"t", t}, {"modifyprops", row({{"property", 41}, {"decoded", move_to(target, dt)}})}}));
	};
	if (distance < 1118 * 0.92 && distance > 1) {
		const Vector2 target = from + (far - from).normalized() * real_t(1118) * real_t(256);
		const double pad = 1.2 / speed;
		append_move(at, target, int64_t(pad * 1000));
		stall += pad;
	}
	Formations weights(Dictionary(), rng);
	const double dwell = weights.weighted(rshot["dwell_s_weights"]).to_float();
	const Array span_range = rshot["return_s"];
	const double span = rng.randf_range(float(double(span_range[0])), float(double(span_range[1]))) / speed;
	const double begin = std::max(stall + 1.79, std::min(stall + dwell, window - span - 0.55));
	commands.append(row({{"t", begin - 0.41}, {"animprops", row({{"animid", 1}, {"time", 264}})},
		{"modifyprops", row({{"property", 13}, {"intval", 184}})}}));
	append_move(begin, from, span * 1000);
	reference_duration = begin + span + 0.06;

	std::vector<Dictionary> sorted;
	for (int64_t i = 0; i < commands.size(); ++i) sorted.push_back(commands[i]);
	std::stable_sort(sorted.begin(), sorted.end(), [](const Dictionary &a, const Dictionary &b) {
		return double(a.get("t", 0)) < double(b.get("t", 0));
	});
	commands = Array();
	for (const auto &command : sorted) commands.append(command);
}

void Shot::apply(double through) {
	while (next_command < commands.size()) {
		const Dictionary c = commands[next_command];
		const double at = c.get("t", 0);
		if (at > through) return;
		++next_command;
		const Dictionary mod = c.get("modifyprops", Dictionary());
		const int prop = mod.get("property", 0);
		if (motion && c.has("movetoxmp")) {
			motion->set(move_to(Vector2(double(c["movetoxmp"]), double(c["movetoymp"])),
				std::max(1.0, double(c.get("movetodt", 1)))), at);
		}
		if (motion && prop == 41 && mod.has("decoded")) motion->set(mod["decoded"], at);
		if (c.has("animprops")) {
			anim = c["animprops"];
			animation_at = at;
		}
		if (prop == 49) {
			anim = mod.get("decoded", Dictionary());
			animation_at = at;
		}
		if (prop == 14 && (kind == ShotKind::aimed || kind == ShotKind::nova)) {
			reference_duration = at + std::max(0.0, double(mod.get("intval", 0))) / 1000;
		}
		if (prop == 46) {
			pose = mod.get("intval", 1);
			pose_at = at;
		}
		if (prop == 13) facing = mod.get("intval", 0);
	}
}

bool Shot::shield(Vector2 from, const Array &shields) {
	if (!shieldable() || shields.is_empty() || !ShieldSweep::swept_touches(shields, box(), position - from)) return false;
	held = true;
	return true;
}

bool Shot::finish(bool landed, Vector2 from, const Array &shields) {
	if (!charging && shield(from, shields)) return false;
	removed = true;
	return landed && kind == ShotKind::bomb;
}

void Shot::end_shield() {
	if (shieldable()) removed = true;
}

bool Shot::step(double dt, const ShotTerrain &terrain, const Array &shields) {
	if (removed) return false;
	if (held) {
		held_ms += dt * 1000;
		if (held_ms >= 300) removed = true;
		return false;
	}
	const Vector2 from = position;
	if (charging) {
		age += dt;
		shield(from, shields);
		return false;
	}
	real_age += dt;
	const double scaled = dt * scale;
	age += kind == ShotKind::bomb ? dt : scaled;
	if (reference_duration >= 0 && age >= reference_duration) return finish(false, from, shields);
	if (motion) {
		apply(kind == ShotKind::bomb ? std::min(age, fall_at - 0.000001) : age);
		if (kind == ShotKind::bomb && age >= fall_at && !falling) {
			falling = true;
			motion->set(fall_move, fall_at);
		}
		const Vector2 next = motion->at(age) / real_t(512) + offset;
		if (falling) {
			const double top = terrain.landing(from, next, size);
			if (std::isfinite(top)) {
				position = Vector2(next.x, top - sizes[size_t(kind)].y);
				return finish(true, from, shields);
			}
		}
		if ((kind == ShotKind::squid || kind == ShotKind::lob) && real_age >= 0.15) {
			if (const auto hit = terrain.impact(from, next - from, sizes[size_t(kind)])) {
				position = *hit;
				return finish(false, from, shields);
			}
		}
		position = next;
	} else if (kind == ShotKind::plinko) {
		apply(age);
		const Array moved = terrain.plinko(position, velocity, size, scaled, support);
		position = moved[0];
		velocity = moved[1];
		support = moved[2];
	} else {
		if (real_age >= life) return finish(false, from, shields);
		if (settled) return false;
		Vector2 step = velocity * real_t(scaled);
		if (gravity > 0) {
			const double previous = velocity.y, cap = 30000.0 / 131.072;
			const double before = std::clamp((cap - previous) / gravity, 0.0, scaled);
			step.y = real_t(previous * before + 0.5 * gravity * before * before + cap * (scaled - before));
			velocity.y = real_t(std::min(cap, previous + gravity * scaled));
		}
		position += step;
		if (kind == ShotKind::bits) {
			const double top = terrain.landing(from, position, size);
			if (std::isfinite(top)) {
				position.y = real_t(top - size.y);
				velocity = Vector2();
				settled = true;
			}
		} else if (kind == ShotKind::squid && real_age >= 0.15) {
			if (const auto hit = terrain.impact(from, step, size)) {
				position = *hit;
				return finish(true, from, shields);
			}
		}
	}
	if (kind == ShotKind::bomb && position.y > 1007616.0 / 512) return finish(true, from, shields);
	if (kind == ShotKind::plinko && position.y > 2080) return finish(false, from, shields);
	if ((kind == ShotKind::squid || kind == ShotKind::lob || kind == ShotKind::launch) &&
			!arena.grow(2048).has_point(position)) return finish(false, from, shields);
	shield(from, shields);
	return false;
}

} // namespace sc_arena
