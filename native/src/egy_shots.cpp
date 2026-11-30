// Lane W module G3: see egy_shots.h. Each function names the EgyProjectile one
// it follows; the comments in quotes are the script's.
#include "egy_shots.h"

#include <algorithm>
#include <cmath>

namespace egymob {

namespace {

const double PI_D = 3.1415926535897932384626433833;
const double CMP_EPS = 0.00001;

inline double sgn(double x) { return x > 0.0 ? 1.0 : (x < 0.0 ? -1.0 : 0.0); }
inline bool finite(const Vector2 &v) { return std::isfinite(v.x) && std::isfinite(v.y); }
inline double lerp(double a, double b, double w) { return a + (b - a) * w; }

// Math::is_equal_approx(double, double), Math::wrapf
bool equal_approx(double a, double b) {
	if (a == b) return true;
	double tolerance = CMP_EPS * std::abs(a);
	if (tolerance < CMP_EPS) tolerance = CMP_EPS;
	return std::abs(a - b) < tolerance;
}
double wrapf(double value, double min, double max) {
	const double range = max - min;
	if (std::abs(range) < CMP_EPS) return min;
	const double result = value - (range * std::floor((value - min) / range));
	if (equal_approx(result, max)) return min;
	return result;
}
// Vector2.angle(): atan2 of the float parts
double angle(const Vector2 &v) { return double(std::atan2(v.y, v.x)); }

const int64_t GENERATOR_WALL = 1 << 5;
const int64_t SURFACE = 0b11;

struct Kinds {
	int64_t sgmbullet, sshot, smissile, grenade, rpg, ngrenade, napalm, flame, dronebomb, csbullet, scatter, bossmissile,
			grenadex, grenadepulse, barrelx, cannonshotx;
	explicit Kinds(const Consts &c) {
		sgmbullet = c.kind("SGMBULLET");
		sshot = c.kind("SSHOT");
		smissile = c.kind("SMISSILE");
		grenade = c.kind("GRENADE");
		rpg = c.kind("RPG");
		ngrenade = c.kind("NGRENADE");
		napalm = c.kind("NAPALM");
		flame = c.kind("FLAME");
		dronebomb = c.kind("DRONEBOMB");
		csbullet = c.kind("CSBULLET");
		scatter = c.kind("SCATTER");
		bossmissile = c.kind("BOSSMISSILE");
		grenadex = c.kind("GRENADEX");
		grenadepulse = c.kind("GRENADEPULSE");
		barrelx = c.kind("BARRELX");
		cannonshotx = c.kind("CANNONSHOTX");
	}
};
const Kinds &K() {
	static Kinds *kinds = new Kinds(consts());
	return *kinds;
}

Array data_row(const Consts &c, int64_t kind) { return Dictionary(c.projectile.get("DATA", Dictionary())).get(kind, Array()); }

} // namespace

bool Shot::shield_removable() const {
	// SHIELD_REMOVABLE
	const Kinds &n = K();
	return kind == n.sgmbullet || kind == n.sshot || kind == n.smissile || kind == n.grenade || kind == n.dronebomb
			|| kind == n.csbullet || kind == n.scatter || kind == n.bossmissile || kind == n.grenadex;
}

int64_t Shot::stop_mask() const { return int64_t(data_row(*k, kind)[4]); }

void Shot::ready(Fight *p_fight, egyphys::Space *p_space, int64_t p_kind, const Vector2 &top_left, const Vector2 &vel) {
	k = &consts();
	fight = p_fight;
	space = p_space;
	kind = p_kind;
	velocity = vel;
	position = top_left;
	const Array row = data_row(*k, kind);
	_size = row[1];
	_damage = row[2];
	const Dictionary normal_damage = k->projectile.get("NORMAL_DAMAGE", Dictionary());
	if (fight != nullptr && fight->normal() && normal_damage.has(kind)) _damage = int64_t(normal_damage[kind]);
	_life = row[3];
	build_art(row[0]);
	const Kinds &n = K();
	if (kind == n.bossmissile) _speed = k->proj("BOSSMISSILE_SLOW");
	else if (kind == n.smissile) _speed = k->proj("SMISSILE_SLOW");
	else if (kind == n.grenade) {
		const Vector2 first = k->projectile.get("GRENADE_PULSE_FIRST", Vector2());
		_next_pulse = fight->global_rng().random(double(first.x), double(first.y));
	} else if (kind == n.barrelx) {
		player_owned = true;
	}
}

int Shot::state_with_flags(int64_t flags) const {
	const Clip *c = clip(String(data_row(*k, kind)[0]));
	if (c == nullptr) return -1;
	for (size_t i = 0; i < c->states.size(); i++)
		if (c->states[i].flags == flags) return int(i);
	return -1;
}

void Shot::build_art(const String &vid) {
	art.set_animation(vid);
	art.loop = true;
	const int state = kind == K().flame ? state_with_flags(1) : 0;
	has_art = art.play_state_index(std::max(state, 0), true);
	if (!has_art) return;
	face();
}

void Shot::face() {
	if (!has_art) return;
	const Kinds &n = K();
	if (kind == n.csbullet || kind == n.flame) {
		if (velocity.length_squared() > 0.0f)
			art_rotation = double(real_t(std::round(angle(velocity) * (180.0 / PI_D)) * (PI_D / 180.0)));
		return;
	}
	if (kind == n.rpg && velocity.x != 0.0f) art.facing = velocity.x < 0.0f ? -1.0 : 1.0;
	if (kind == n.napalm && velocity.x < 0.0f) art.facing = -1.0;
}

void Shot::on_launch() {
	if (!launch_sound.is_empty() && fight != nullptr) fight->shot_sfx(launch_sound, *this);
}

void Shot::step(double delta) {
	if (_spent) return;
	const Vector2 origin = fight != nullptr ? fight->origin() : Vector2();
	if (attached_to != 0) {
		Vector2 at;
		if (fight == nullptr || !fight->attached_place(attached_to, &at)) {
			finish(false);
			return;
		}
		position = at - origin + attach_offset;
	}
	if (charge_left > 0.0) {
		charge_left -= delta;
		if (charge_left > 0.0) return;
		charge_left = 0.0;
		attached_to = 0;
		on_launch();
	}
	_age += delta;
	if (_life > 0.0 && _age >= _life) {
		finish(true);
		return;
	}
	const Kinds &n = K();
	if (_landed && kind == n.napalm) ride_rest();
	const Vector2 from = position;
	if (kind == n.bossmissile || kind == n.smissile) {
		home(delta);
	} else if (kind == n.rpg) {
		const double s = std::min(double(velocity.length()) + k->proj("RPG_ACCEL") * delta, k->proj("RPG_MAX"));
		velocity = velocity.normalized() * real_t(s);
	} else if (kind == n.ngrenade) {
		velocity.y = real_t(double(velocity.y) + k->proj("NGRENADE_AY") * delta);
	} else if (kind == n.napalm) {
		if (!_landed) velocity.y = real_t(std::min(double(velocity.y) + k->proj("FIRE_GRAVITY") * delta, k->proj("FALL_CAP")));
	} else if (kind == n.dronebomb) {
		const double bomb_vy = velocity.y;
		velocity.y = real_t(double(velocity.y) + k->proj("FIRE_GRAVITY") * delta);
		_mean_vy = (bomb_vy + double(velocity.y)) * 0.5;
	} else if (kind == n.flame) {
		_mean_v = flame_speed_up(delta);
	} else if (kind == n.grenade) {
		const double g = _age <= k->proj("GRENADE_RISE_TIME") ? k->proj("GRENADE_RISE_GRAVITY") : k->proj("GRAVITY");
		const double vy_before = velocity.y;
		velocity.y = real_t(std::min(double(velocity.y) + g * delta, k->proj("FALL_CAP")));
		_mean_vy = (vy_before + double(velocity.y)) * 0.5;
		_next_pulse -= delta;
		if (_next_pulse <= 0.0) {
			_next_pulse += k->proj("GRENADE_PULSE_EVERY");
			spawn_child(n.grenadepulse, centre());
		}
	}
	Vector2 step_v = velocity * real_t(delta);
	if (kind == n.grenade || kind == n.dronebomb) step_v.y = real_t(_mean_vy * delta);
	else if (kind == n.flame) step_v = _mean_v * real_t(delta);
	if ((kind == n.grenade || kind == n.napalm) && step_v.length_squared() > 0.0f) {
		const Hit generator_hit = generator_ahead(step_v);
		if (generator_hit.ok) {
			position = generator_hit.position - _size * 0.5f;
			touch(from);
			finish(true);
			return;
		}
	}
	if (kind == n.grenade) {
		bounce(step_v);
	} else if (kind == n.napalm) {
		fall_and_stick(step_v);
	} else {
		const int64_t mask = stop_mask() | GENERATOR_WALL;
		if (mask != 0 && step_v.length_squared() > 0.0f) {
			const Hit hit = nearer_hit(terrain_ahead(step_v, mask), generator_ahead(step_v), step_v);
			if (hit.ok) {
				position = hit.position - _size * 0.5f;
				if (kind == n.rpg || kind == n.ngrenade) stop_short(hit);
				else if (kind == n.dronebomb) stop_at_face(hit);
				touch(from);
				finish(true, true);
				return;
			}
		}
		position += step_v;
	}
	touch(from);
	face();
}

void Shot::home(double delta) {
	const Vector2 t = target();
	const Kinds &n = K();
	const double slow = kind == n.bossmissile ? k->proj("BOSSMISSILE_SLOW") : k->proj("SMISSILE_SLOW");
	const double fast = kind == n.bossmissile ? k->proj("BOSSMISSILE_FAST")
											  : (fight != nullptr && fight->normal() ? k->proj("NORMAL_SMISSILE_FAST") : k->proj("SMISSILE_FAST"));
	if (_speed <= 0.0) _speed = slow;
	if (finite(t) && !_boosting && checks_now(delta) && double(centre().distance_to(t)) <= k->proj("MISSILE_BOOST_RANGE")) _boosting = true;
	if (_boosting) _speed = std::min(_speed + k->proj("MISSILE_ACCEL") * delta, fast);
	double heading = velocity.length_squared() > 0.0f ? angle(velocity) : 0.0;
	if (_boosting && finite(t)) {
		const double want = angle(t - centre());
		const double diff = wrapf(want - heading, -PI_D, PI_D);
		const double turn = k->proj("HOMING_TURN") * (PI_D / 180.0) * delta;
		heading += std::min(std::max(diff, -turn), turn);
	}
	velocity = Vector2(real_t(std::cos(heading)), real_t(std::sin(heading))) * real_t(_speed);
}

Vector2 Shot::flame_speed_up(double delta) {
	const Vector2 before = velocity;
	const double accel = velocity.y != 0.0f ? k->proj("FLAME_LOB_ACCEL") : k->proj("FLAME_LAUNCH_ACCEL");
	const double cap = double(Dictionary(k->projectile.get("SPEED", Dictionary())).get(K().flame, 0.0));
	if (velocity.x != 0.0f) velocity.x = real_t(sgn(velocity.x) * std::min(std::abs(double(velocity.x)) + accel * delta, cap));
	if (velocity.y != 0.0f) velocity.y = real_t(sgn(velocity.y) * std::min(std::abs(double(velocity.y)) + accel * delta, cap));
	return (before + velocity) * 0.5f;
}

bool Shot::checks_now(double delta) const {
	if (kind != K().smissile) return true;
	const double check = k->proj("SMISSILE_CHECK");
	return _age <= delta || std::floor(_age / check) != std::floor((_age - delta) / check);
}

Vector2 Shot::target() const {
	if (fight != nullptr) return fight->missile_target(position + (fight != nullptr ? fight->origin() : Vector2()));
	return Vector2(INFINITY, INFINITY);
}

void Shot::bounce(const Vector2 &step_v) {
	const Hit hit = terrain_ahead(step_v, SURFACE);
	if (!hit.ok) {
		position += step_v;
		return;
	}
	const Vector2 nrm = hit.normal;
	const Vector2 at = hit.position;
	if (std::abs(nrm.y) > std::abs(nrm.x)) {
		if (std::abs(double(step_v.y)) > 0.0001) {
			const double edge_y = double(position.y) + (step_v.y > 0.0f ? double(_size.y) : 0.0);
			position += step_v * real_t(std::min(std::max((double(at.y) - edge_y) / double(step_v.y), 0.0), 1.0));
		}
		velocity.y = nrm.y < 0.0f ? real_t(-k->proj("GRENADE_BOUNCE_VY")) : std::abs(velocity.y);
	} else {
		if (std::abs(double(step_v.x)) > 0.0001) {
			const double edge_x = double(position.x) + (step_v.x > 0.0f ? double(_size.x) : 0.0);
			position += step_v * real_t(std::min(std::max((double(at.x) - edge_x) / double(step_v.x), 0.0), 1.0));
		}
		velocity.x = -velocity.x;
	}
}

void Shot::stop_short(const Hit &hit) {
	const Vector2 nrm = hit.normal;
	if (nrm.length_squared() < 0.25f) return;
	const double half = std::abs(double(nrm.x)) * double(_size.x) * 0.5 + std::abs(double(nrm.y)) * double(_size.y) * 0.5;
	const double short_by = double(fight->global_rng().math_randf()) * double(velocity.length()) * k->proj("SERVER_TICK");
	position = (hit.position - _size * 0.5f) + nrm.normalized() * real_t(half + short_by);
}

void Shot::stop_at_face(const Hit &hit) {
	const Vector2 nrm = hit.normal;
	if (nrm.length_squared() < 0.25f) return;
	const double half = std::abs(double(nrm.x)) * double(_size.x) * 0.5 + std::abs(double(nrm.y)) * double(_size.y) * 0.5;
	position = (hit.position - _size * 0.5f) + nrm.normalized() * real_t(half);
}

void Shot::fall_and_stick(const Vector2 &step_v) {
	if (_landed) return;
	if (step_v.x != 0.0f) {
		const Hit side = terrain_ahead(Vector2(step_v.x, 0.0f), SURFACE);
		if (!side.ok) {
			position.x += step_v.x;
		} else {
			velocity.x = 0.0f;
			const real_t face_x = side.position.x;
			position.x = step_v.x < 0.0f ? face_x : real_t(double(face_x) - double(_size.x));
		}
	}
	if (step_v.y == 0.0f) return;
	const Hit hit = terrain_ahead(Vector2(0.0f, step_v.y), SURFACE);
	if (!hit.ok) {
		position.y += step_v.y;
		return;
	}
	if (hit.normal.y > -0.5f) {
		// "an underside: it stops rising"
		velocity.y = 0.0f;
		return;
	}
	position = hit.position - Vector2(real_t(double(_size.x) * 0.5), _size.y);
	velocity = Vector2();
	_landed = true;
	_rest_on = hit.collider >= 0 ? space->colliders[hit.collider].id : -1;
	if (_rest_on >= 0) {
		const egyphys::Collider &c = space->colliders[hit.collider];
		const Vector2 body = c.pending ? c.pending_body_origin : c.body_origin;
		_rest_offset = (fight->origin() + position) - body;
	}
}

void Shot::ride_rest() {
	if (_rest_on < 0) return;
	const int i = space->find(_rest_on);
	if (i < 0 || !space->colliders[i].enabled || !(space->colliders[i].layer & 0b11)) {
		_rest_on = -1;
		_landed = false;
		velocity = Vector2();
		return;
	}
	const egyphys::Collider &c = space->colliders[i];
	const Vector2 body = c.pending ? c.pending_body_origin : c.body_origin;
	const Vector2 at = body + _rest_offset;
	position = at - fight->origin();
}

Shot::Hit Shot::terrain_ahead(const Vector2 &step_v, int64_t mask) const {
	Hit out;
	if (space == nullptr || double(step_v.length()) < 0.0001) return out;
	const Vector2 origin = fight->origin();
	const Vector2 from = origin + centre();
	const Vector2 lead = step_v.normalized() * real_t(std::max(double(_size.x), double(_size.y))) * 0.5f;
	Vector2 pos, nrm;
	const int hit = space->intersect_ray(from, from + step_v + lead, uint32_t(mask), std::set<int64_t>(), false, &pos, &nrm);
	if (hit < 0) return out;
	const uint32_t layer = space->colliders[hit].layer;
	if (!((layer & 1) || (layer & 32))) {
		if (step_v.y <= 0.0f || nrm.y > -0.5f) return out;
	}
	out.ok = true;
	out.position = pos - origin;
	out.normal = nrm;
	out.collider = hit;
	return out;
}

Shot::Hit Shot::generator_ahead(const Vector2 &step_v) const {
	Hit out;
	if (space == nullptr || step_v.length_squared() < 0.00000001f) return out;
	const Vector2 origin = fight->origin();
	const Vector2 from = origin + centre();
	const egyphys::Shape box = egyphys::Shape::rectangle(_size * 0.5f);
	const std::set<int64_t> none;
	Vector2 point, nrm;
	int collider = -1;
	// "already in it"
	if (space->rest_info(box, from, Vector2(), 0.0f, uint32_t(GENERATOR_WALL), none, &point, &nrm, &collider)) {
		Vector2 n_in = nrm;
		if (n_in.dot(step_v) > 0.0f) n_in = -n_in;
		out.ok = true;
		out.position = from - origin;
		out.normal = n_in;
		out.collider = collider;
		return out;
	}
	real_t safe = 1, unsafe = 1;
	space->cast_motion(box, from, step_v, 0.0f, uint32_t(GENERATOR_WALL), none, &safe, &unsafe);
	if (unsafe >= 1.0f) return out;
	if (!space->rest_info(box, from + step_v * unsafe, Vector2(), 0.0f, uint32_t(GENERATOR_WALL), none, &point, &nrm, &collider)) return out;
	Vector2 n = nrm;
	if (n.dot(step_v) > 0.0f) n = -n;
	const Vector2 meet = from + step_v * safe;
	const double half = std::abs(double(n.x)) * double(_size.x) * 0.5 + std::abs(double(n.y)) * double(_size.y) * 0.5;
	out.ok = true;
	out.position = meet - n * real_t(half) - origin;
	out.normal = n;
	out.collider = collider;
	return out;
}

Shot::Hit Shot::nearer_hit(const Hit &wall, const Hit &generator, const Vector2 &step_v) const {
	if (!generator.ok) return wall;
	if (!wall.ok) return generator;
	const Vector2 dir = step_v.normalized();
	const double to_wall = (wall.position - centre()).dot(dir);
	const double to_generator = (generator.position - centre()).dot(dir);
	return to_generator <= to_wall ? generator : wall;
}

void Shot::touch(const Vector2 &from) {
	if (damage() < 1 || fight == nullptr) return;
	if (!player_owned) {
		if (!fight->anyone_touching(touch_area(from), fight->origin() + position + _size * 0.5f)) return;
	}
	std::vector<Rect2> boxes = authored_hit_rects();
	if (boxes.empty()) boxes.push_back(Rect2(from, _size).merge(rect()));
	for (const Rect2 &box : boxes) {
		if (player_owned) {
			fight->player_blast(*this, box, _damage, _hit_ids);
		} else if (fight->hurt_player_by(box, damage(), centre(), *this)) {
			return;
		}
	}
}

Rect2 Shot::touch_area(const Vector2 &from) const {
	Rect2 area = Rect2(from, _size).merge(rect());
	if (has_art && art.clip != nullptr) {
		const Rect2 reach = art.clip->hit_reach;
		if (reach.has_area())
			area = area.merge(Rect2(position + Vector2(real_t(double(_size.x) * 0.5), _size.y) + reach.position, reach.size));
	}
	return area;
}

std::vector<Rect2> Shot::authored_hit_rects() const {
	std::vector<Rect2> out;
	if (!has_art) return out;
	const State *st = art.current_state();
	if (st == nullptr) return out;
	const int64_t t_ms = art.current_time_ms();
	const Vector2 feet = position + Vector2(real_t(double(_size.x) * 0.5), _size.y);
	for (const Box &box : st->boxes) {
		if (!box.is_hit() || !box.active_at(t_ms)) continue;
		Rect2 r = box.logical_rect();
		if (art.facing < 0.0) r.position.x = -(r.position.x + r.size.x);
		out.push_back(Rect2(feet + r.position, r.size));
	}
	return out;
}

void Shot::spawn_child(int64_t child_kind, const Vector2 &at_centre) {
	if (fight == nullptr) return;
	ShotOut s;
	s.kind = child_kind;
	s.centre = at_centre;
	s.vel = Vector2();
	fight->child_shot(s, *this);
}

void Shot::finish(bool, bool blocked) {
	if (_spent) return;
	if (shield_removable() && !player_owned && charge_left <= 0.0 && fight != nullptr && fight->shield_takes_end(*this)) return;
	_spent = true;
	const int64_t child = int64_t(data_row(*k, kind)[5]);
	if (child >= 0 && charge_left <= 0.0) spawn_child(child, centre());
	const Kinds &n = K();
	if (kind == n.rpg || kind == n.ngrenade) {
		const godot::Vector2i count = k->projectile.get("NAPALM_COUNT", godot::Vector2i());
		const double vx = k->proj("NAPALM_VX_MP");
		const Vector2 vy = k->projectile.get("NAPALM_VY_MP", Vector2());
		const double mpx = k->proj("MPX");
		Pcg &g = fight->global_rng();
		const int32_t pieces = g.random(int32_t(count.x), int32_t(count.y));
		for (int32_t i = 0; i < pieces; i++) {
			const double x = g.random(-vx, vx);
			const double y = g.random(double(vy.x), double(vy.y));
			napalm(Vector2(real_t(x), real_t(y)) / real_t(mpx));
		}
	} else if (kind == n.dronebomb) {
		if (blocked) {
			spawn_child(n.cannonshotx, position);
			fight->shot_sfx("mortarx", *this);
		} else {
			const godot::Vector2i fan = k->projectile.get("DRONEBOMB_NAPALM", godot::Vector2i());
			const int32_t count = fight->global_rng().random(int32_t(fan.x), int32_t(fan.y));
			const double fan_mp = k->proj("DRONEBOMB_FAN_MP");
			const double mpx = k->proj("MPX");
			for (int32_t i = 0; i < count; i++) {
				const double f = double(i) / double(std::max<int32_t>(1, count - 1));
				napalm(Vector2(real_t(lerp(-fan_mp, fan_mp, f) / mpx), 0.0f));
			}
		}
	}
	freed = true;
}

void Shot::napalm(const Vector2 &vel) {
	if (fight == nullptr) return;
	ShotOut s;
	s.kind = K().napalm;
	s.centre = centre();
	s.vel = vel;
	fight->child_shot(s, *this);
}

// EgyProjectile.net_bullet_end
void Shot::net_bullet_end(int64_t reason) {
	if (_shield_held) {
		_shield_held = false;
		if (has_art && !shield_meta) play_destroy();
		else freed = true;
		return;
	}
	if (reason == 2 && !_spent && charge_left <= 0.0 && shield_removable()) {
		_spent = true;
		_damage = 0;
		play_destroy();
	}
}

// ShieldBlock.play_destroy (DESTROY_PARAM 60)
void Shot::play_destroy() {
	if (has_art && art.clip != nullptr) {
		for (size_t i = 0; i < art.clip->states.size(); i++) {
			if (art.clip->states[i].param == 60) {
				art.loop = false;
				art.playing = true;
				art.play_state_index(int(i), true);
				destroying = true;
				return;
			}
		}
	}
	freed = true;
}

void Shot::after_process() {
	if (destroying && art.finished) freed = true;
}

void Shot::shield_hold() {
	if (_spent) return;
	_spent = true;
	_damage = 0;
	_shield_held = true;
}

Shot::Net Shot::net_bullet() const {
	Net out;
	const Vector2 origin = fight != nullptr ? fight->origin() : Vector2();
	int64_t amount = _spent ? 0 : damage();
	if (fight != nullptr && fight->victory() && k->victory_immune) amount = 0;
	std::vector<Rect2> rects = authored_hit_rects();
	if (rects.empty()) rects.push_back(rect());
	for (const Rect2 &r : rects) out.boxes.push_back({ Rect2(r.position + origin, r.size), amount });
	out.stop = stop_mask();
	out.shield = !_spent && charge_left <= 0.0 && shield_removable();
	if (charge_left <= 0.0 && !_landed && !_spent) {
		out.has_velocity = true;
		out.velocity = kind == K().grenade ? Vector2(velocity.x, real_t(_mean_vy)) : velocity;
	}
	return out;
}

} // namespace egymob
