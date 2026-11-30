// Lane W module G3: see egy_drones.h. Each function names the EgyDrone one
// it follows.
#include "egy_drones.h"

#include <algorithm>
#include <cmath>

namespace egymob {

namespace {
const double PI_D = 3.1415926535897932384626433833;
inline double sgn(double x) { return x > 0.0 ? 1.0 : (x < 0.0 ? -1.0 : 0.0); }
inline bool finite(const Vector2 &v) { return std::isfinite(v.x) && std::isfinite(v.y); }
} // namespace

double Drone::k(const char *name) const { return double(consts().drone.get(name, 0.0)); }

Vector2 Drone::size() { return Vector2(consts().drone.get("SIZE", Vector2(24, 32))); }

Vector2 Drone::feet() const { return position + Vector2(real_t(double(size().x) * 0.5), size().y); }

void Drone::ready(Fight *p_fight, const String &p_vid, const Vector2 &feet_at, int64_t from_maker, double maker_facing, int64_t with_seed) {
	const Consts &c = consts();
	fight = p_fight;
	vid = p_vid;
	maker = from_maker;
	entity_seed = with_seed;
	const Vector2 sz = size();
	position = feet_at - Vector2(real_t(double(sz.x) * 0.5), real_t(double(sz.y) + k("MADE_ABOVE")));
	if (from_maker != 0) _dir = maker_facing >= 0.0 ? 1.0 : -1.0;
	_born_dir = _dir;
	_leg_dir = _dir;
	_rng.instantiate();
	if (fight != nullptr && fight->initial_seed() >= 0) _rng->set_seed(uint64_t(entity_seed >= 0 ? entity_seed : fight->next_entity_seed()));
	else _rng->randomize();
	if (fight != nullptr && fight->normal()) hitpoints = c.normal_drone_hp;
	art.set_animation(vid);
	art.facing = _dir;
	art_fly();
	hurtbox = true;
	_fly.prefix = "_fly_";
	_fly.state = "wait";
	_fire.prefix = "_fire_";
	_fire.state = "idle";
	_think_left = _rng->randf_range(0.0, c.think);
}

// DamageRules.apply_object_armor at 50
void Drone::take_damage(double amount, bool is_crit, int64_t armor_pierce) {
	if (_dead) return;
	const int64_t damage = int64_t(std::round(amount));
	int64_t dealt = damage;
	if (!(damage < 1 || is_crit || armor_pierce > 99)) {
		const int64_t effective = ((100 - armor_pierce) * 50) / 100;
		dealt = std::max<int64_t>((damage * (100 - effective)) / 100, 1);
	}
	if (dealt < 1) return;
	hitpoints -= dealt;
	_since_damage_ms = 0.0;
	update_flash();
	// damage_number.gd setup's one global randi() (as Mob::apply_hit)
	if (fight != nullptr) fight->global_rng().rand();
	if (hitpoints <= 0) die();
}

void Drone::die() {
	if (_dead) return;
	_dead = true;
	if (fight != nullptr) fight->drone_died(*this);
	freed = true;
}

void Drone::engineer_died() {
	if (_dead || _doom_in >= 0.0) return;
	if (_rng->randf() < k("WITH_ENGINEER_AT_ONCE")) {
		die();
	} else {
		const Vector2 lag = consts().drone.get("WITH_ENGINEER_LAG", Vector2());
		_doom_in = _rng->randf_range(lag.x, lag.y);
	}
}

void Drone::update_flash() {
	const double d = consts().flash_duration_ms;
	flash = _since_damage_ms < 0.0 || _since_damage_ms >= d ? 0.0 : (d - _since_damage_ms) / d;
}

void Drone::step(double delta) {
	if (_dead) return;
	const Consts &c = consts();
	if (_since_damage_ms >= 0.0) {
		_since_damage_ms += delta * 1000.0;
		if (_since_damage_ms > c.flash_duration_ms) _since_damage_ms = -1.0;
		update_flash();
	}
	if (maker != 0 && (fight == nullptr || !fight->mob_alive(maker))) {
		engineer_died();
		maker = 0;
		if (_dead) return;
	}
	if (_doom_in >= 0.0) {
		_doom_in -= delta;
		if (_doom_in < 0.0) {
			die();
			return;
		}
	}
	_think_left -= delta;
	if (_think_left <= 0.0) {
		_think_left = std::max(_think_left + c.think, 0.0);
		fsm_think(_fly, c.think);
		fsm_think(_fire, c.think);
	}
	move(delta);
	art.facing = _dir;
	if (_clip_left > 0.0) {
		_clip_left -= delta;
		if (_clip_left <= 0.0) art_fly();
	}
	if (_release_in < INFINITY) {
		_release_in -= delta;
		if (_release_in <= 0.0) {
			_release_in = INFINITY;
			release();
		}
	}
}

void Drone::fsm_think(Fsm &f, double dt) {
	f.time_in_state += dt;
	if (f.sleep_left > 0.0) {
		f.sleep_left -= dt;
		if (f.sleep_left > 1e-6) return;
		f.sleep_left = 0.0;
	}
	if (f.prefix == "_fly_") {
		if (f.state == "wait") fly_wait();
		else if (f.state == "rise") fly_rise();
		else if (f.state == "diag") fly_diag();
		else if (f.state == "leg") fly_leg();
		else if (f.state == "after") fly_after();
	} else if (f.state == "clip") {
		fire_clip();
	}
}

void Drone::move(double delta) {
	const Rect2 room = fight != nullptr ? fight->interior() : Rect2(16, 16, 2336, 848);
	const Vector2 sz = size();
	double dt = delta;
	if (_fly.is_in("rise")) {
		dt = std::min(delta, _rise_left);
		_rise_left -= dt;
	}
	const double x = double(position.x) + double(_vel.x) * dt;
	double y = double(position.y) + double(_vel.y) * dt;
	if (_fly.is_in("diag") && _vdir != 0.0 && (y + double(sz.y) - _alt) * _vdir >= 0.0) {
		y = _alt - double(sz.y);
		_vel.y = 0.0f;
	}
	const Vector2 lo(room.position.x, room.position.y);
	const Vector2 hi(real_t(double(room.position.x + room.size.x) - double(sz.x)), real_t(double(room.position.y + room.size.y) - double(sz.y)));
	_blocked_x = _vel.x != 0.0f && (x < double(lo.x) || x > double(hi.x));
	_blocked_y = _vel.y != 0.0f && (y < double(lo.y) || y > double(hi.y));
	position = Vector2(real_t(std::min(std::max(x, double(lo.x)), double(hi.x))), real_t(std::min(std::max(y, double(lo.y)), double(hi.y))));
}

Vector2 Drone::view(double delay) const {
	if (fight == nullptr) return Vector2(INFINITY, INFINITY);
	return fight->view_feet(delay, position + fight->origin());
}

void Drone::fly_wait() {
	_vel = Vector2();
	const Vector2 t = view(k("LAUNCH_VIEW"));
	if (!finite(t)) return;
	const Vector2 d = t - feet();
	const Vector2 box = consts().drone.get("LAUNCH_BOX", Vector2());
	if (std::abs(double(d.x)) <= double(box.x) && std::abs(double(d.y)) <= double(box.y)) {
		_rise_left = k("RISE_TIME");
		_vel = Vector2(0.0f, real_t(-k("SPEED_NEG")));
		_fly.go("rise");
	}
}

void Drone::fly_rise() {
	if (_fly.time_in_state < k("RISE_TIME")) return;
	_vel = Vector2();
	_fire.go("clip", consts().think * 2.0);
	decide("rise");
}

double Drone::speed_x(double dir) const { return dir > 0.0 ? k("SPEED_POS") : k("SPEED_NEG"); }

void Drone::decide(const String &after) {
	const Vector2 t = view(k("DECIDE_VIEW"));
	if (finite(t)) {
		const Vector2 d = t - feet();
		if (double(d.length()) <= k("DIAG_RANGE")) {
			const double side = d.x != 0.0f ? sgn(d.x) : _dir;
			_vdir = double(d.y) < k("HOVER") ? -1.0 : 1.0;
			_alt = double(t.y) - k("HOVER");
			_dir = side;
			_leg_dir = side;
			_vel = Vector2(real_t(side * speed_x(side)), real_t(_vdir * (_vdir < 0.0 ? k("SPEED_NEG") : k("SPEED_POS"))));
			_fly.restart("diag");
			return;
		}
	}
	if (after == "rise") _leg_dir = _born_dir;
	else if (after == "after") _leg_dir = -1.0;
	else _leg_dir = -_leg_dir;
	_dir = _leg_dir;
	_vel = Vector2(real_t(_leg_dir * speed_x(_leg_dir)), 0.0f);
	_fly.restart("leg");
}

void Drone::fly_diag() {
	const bool reached = (double(feet().y) - _alt) * _vdir >= -0.01;
	if (reached || _blocked_y) {
		_vdir = 0.0;
		_vel = Vector2(real_t(_leg_dir * speed_x(_leg_dir)), 0.0f);
		_fly.go("after");
	}
}

void Drone::fly_leg() {
	if (_blocked_x) {
		turn_at_wall();
		return;
	}
	if (_fly.time_in_state >= k("LEG_TIME") - 0.001) decide("leg");
}

void Drone::fly_after() {
	if (_blocked_x) {
		turn_at_wall();
		return;
	}
	if (_fly.time_in_state >= k("LEG_TIME") - 0.001) decide("after");
}

void Drone::turn_at_wall() {
	_leg_dir = -_leg_dir;
	_dir = _leg_dir;
	_vel = Vector2(real_t(_leg_dir * speed_x(_leg_dir)), 0.0f);
	_fly.restart("leg");
}

void Drone::fire_clip() {
	const Dictionary &d = consts().drone;
	art_attack();
	if (vid == "hulk.bdrone") {
		_release_in = k("BOMB_INTO_CLIP");
		const Array period = d.get("BDRONE_PERIOD", Array());
		_fire.go("clip", double(period[int64_t(_rng->randi()) % period.size()]));
		return;
	}
	_release_in = k("SHOT_INTO_CLIP");
	if (_burst_left <= 0) {
		const godot::Vector2i burst = d.get("SDRONE_BURST", godot::Vector2i());
		_burst_left = _rng->randi_range(burst.x, burst.y);
	}
	_burst_left -= 1;
	if (_burst_left > 0) {
		_fire.go("clip", consts().think * (_rng->randf() < k("SDRONE_GAP_3") ? 3.0 : 4.0));
	} else {
		const Vector2 rest = d.get("SDRONE_REST", Vector2());
		_fire.go("clip", _rng->randf_range(rest.x, rest.y));
	}
}

void Drone::release() {
	if (fight == nullptr) return;
	const Consts &c = consts();
	ShotOut s;
	if (vid == "hulk.bdrone") {
		s.kind = c.kind("DRONEBOMB");
		s.centre = Vector2(centre().x, real_t(double(feet().y) + k("BDRONE_MUZZLE_Y")));
		s.vel = Vector2();
		fight->drone_shot(s, *this);
		fight->drone_sfx("mortargen", *this);
		return;
	}
	const double a = k("SDRONE_ANGLE") * (PI_D / 180.0);
	const double ang = _dir > 0.0 ? a : PI_D - a;
	const Vector2 muzzle = c.drone.get("SDRONE_MUZZLE", Vector2());
	s.kind = c.kind("SGMBULLET");
	s.centre = feet() + Vector2(real_t(double(muzzle.x) * _dir), muzzle.y);
	const float f = float(ang);
	s.vel = Vector2(std::cos(f), std::sin(f)) * real_t(c.shot_speed(s.kind, fight->normal()));
	fight->drone_shot(s, *this);
}

void Drone::art_fly() {
	art.loop = true;
	if (!art.play_state_index(int(k("STATE_FLY")))) art.play_state_index(0);
}

void Drone::art_attack() {
	art.loop = false;
	if (art.play_state_index(int(k("STATE_ATTACK")), true)) {
		const Dictionary clip_s = consts().drone.get("CLIP_S", Dictionary());
		_clip_left = double(clip_s.get(vid, 0.132));
	}
}

} // namespace egymob
