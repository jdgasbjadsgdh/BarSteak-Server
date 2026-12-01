// The Elite Lab's exploration rooms in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/etl_run/enemies.py ExplorationEnemies (with
// lab_hard/session.py's _step_seekers/_push_seeker_out_of_walls borrowed by
// _SeekerAbility), mechanics.py ExplorationMechanics (switch challenges,
// pressure plates, turrets, generators), abilities.py (Ownership,
// Projectiles, swept solids, set_prop/move/follow), presentation.py and
// etl_motion.py (NativeMotion, Terrain). Same draws, same orders, same wire.

#include "fullrun_etl_live.h"

#include "fullrun_gen.h"
#include "fullrun_trap_triggers.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <optional>
#include <set>

using namespace godot;

namespace fullrun {
namespace etl {

namespace {

constexpr double PI = 3.141592653589793;
constexpr double INF = std::numeric_limits<double>::infinity();
using gen::num;

Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double pnum(const Dictionary &d, const char *k, double f = 0) { return d.has(k) ? num(d[k]) : f; }
Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
Dictionary dict_or_empty(const Variant &v) { return py::truthy(v) && v.get_type() == Variant::DICTIONARY ? (Dictionary)v : Dictionary(); }
double dist(const std::array<double, 2> &a, const std::array<double, 2> &b) { return py::hypot(a[0] - b[0], a[1] - b[1]); }
std::string repr(double v) {
	char b[40];
	std::snprintf(b, sizeof b, "%.17g", v);
	return b;
}
Dictionary vel_zero() { return dict({ { "vel", dict({ { "xvel", (int64_t)0 }, { "yvel", (int64_t)0 } }) } }); }

struct Rect {
	double x, y, w, h;
};

// ------------------------------------------------------------------ abilities

Rect rect(const Actor &row) { return { row.pos[0], row.pos[1], num(row.props.get("wmp", (int64_t)0)), num(row.props.get("hmp", (int64_t)0)) }; }
// abilities.center: PlayerState.center()
std::array<double, 2> center(const PlayerState *p) { return { (double)p->cx(), (double)p->cy() }; }

std::vector<const PlayerState *> players(ActorSession *host) {
	std::vector<const PlayerState *> values = host->players;
	if (values.empty() && host->player != nullptr) {
		values.push_back(host->player);
	}
	std::vector<const PlayerState *> out;
	for (const PlayerState *p : values) {
		if (p != nullptr && p->alive) {
			out.push_back(p);
		}
	}
	return out;
}

const PlayerState *nearest(ActorSession *host, const std::array<double, 2> &point) {
	const PlayerState *best = nullptr;
	double best_d = 0;
	for (const PlayerState *p : players(host)) {
		double d = dist(center(p), point);
		if (best == nullptr || d < best_d) {
			best = p;
			best_d = d;
		}
	}
	return best;
}

bool is_terrain(const Actor &row) {
	Variant k = row.props.get("terraintype", Variant());
	return py::eq(k, (int64_t)1) || py::eq(k, (int64_t)2);
}
void geometry_changed(ActorSession *host) { host->geometry_epoch += 1; }

const std::vector<ActorSession::Solid> &solid_rows(ActorSession *host) {
	auto &c = host->solids_cache;
	if (!c.valid || c.time != host->room_time || c.count != host->actors.size() || c.next_id != host->next_id || c.epoch != host->geometry_epoch) {
		c.valid = true;
		c.time = host->room_time;
		c.count = host->actors.size();
		c.next_id = host->next_id;
		c.epoch = host->geometry_epoch;
		c.rows.clear();
		for (int64_t oid : host->actors.order) {
			const Actor &row = *host->actors.find(oid);
			if (py::eq(row.props.get("terraintype", Variant()), (int64_t)1)) {
				c.rows.push_back({ oid, row.pos[0], row.pos[1], num(row.props.get("wmp", (int64_t)0)), num(row.props.get("hmp", (int64_t)0)) });
			}
		}
	}
	return c.rows;
}

// lab_hard/arena.swept_hit
std::optional<double> swept_hit(double x, double y, double tx, double ty, const double r[4]) {
	double lo = 0.0, hi = 1.0;
	double rows[2][4] = { { x, tx - x, r[0], r[2] }, { y, ty - y, r[1], r[3] } };
	for (auto &row : rows) {
		double origin = row[0], delta = row[1], lower = row[2], upper = row[3];
		if (std::fabs(delta) < 1e-12) {
			if (origin < lower || origin > upper) {
				return std::nullopt;
			}
			continue;
		}
		double a = (lower - origin) / delta, b = (upper - origin) / delta;
		lo = std::max(lo, std::min(a, b));
		hi = std::min(hi, std::max(a, b));
		if (lo > hi) {
			return std::nullopt;
		}
	}
	return (0.0 <= lo && lo <= 1.0) ? std::optional<double>(lo) : std::nullopt;
}

std::optional<std::pair<double, int64_t>> swept(ActorSession *host, std::array<double, 2> start, std::array<double, 2> end, double w, double h,
		const std::vector<int64_t> &ignore, bool departing_contact = false) {
	std::optional<std::pair<double, int64_t>> best;
	for (const auto &s : solid_rows(host)) {
		if (std::find(ignore.begin(), ignore.end(), s.oid) != ignore.end()) {
			continue;
		}
		double bounds[4] = { s.x - w, s.y - h, s.x + s.w, s.y + s.h };
		auto t = swept_hit(start[0], start[1], end[0], end[1], bounds);
		if (departing_contact && t && *t == 0 &&
				((start[0] == bounds[0] && end[0] < start[0]) || (start[0] == bounds[2] && end[0] > start[0]) || (start[1] == bounds[1] && end[1] < start[1]) ||
						(start[1] == bounds[3] && end[1] > start[1]))) {
			continue;
		}
		if (t) {
			std::pair<double, int64_t> c{ *t, s.oid };
			if (!best || c < *best) {
				best = c;
			}
		}
	}
	return best;
}

void set_prop(ActorSession *host, int64_t oid, const String &name, const Variant &value) {
	Actor *row = host->actor(oid);
	String lower = name.to_lower();
	if (row == nullptr || py::eq(row->props.get(lower, Variant()), value)) {
		return;
	}
	if (row->props.get(lower, Variant()).get_type() == Variant::STRING && value.get_type() == Variant::STRING && (String)row->props[lower] == (String)value) {
		return;
	}
	row->props[lower] = value;
	if (lower == "terraintype" || lower == "wmp" || lower == "hmp") {
		geometry_changed(host);
	}
	String upper = name.to_upper();
	if (value.get_type() == Variant::STRING) {
		host->batch.modify(oid, upper, Variant(), Variant(), value);
	} else if (value.get_type() == Variant::BOOL) {
		host->batch.modify(oid, upper, Variant(), value);
	} else {
		host->batch.modify(oid, upper, py::round(num(value)));
	}
	if (lower == "vid") {
		row->vid = value;
	}
}

void move(ActorSession *host, int64_t oid, std::array<double, 2> point, double dt, const Variant &pose = Variant(), const Variant &facing = Variant()) {
	Actor *row = host->actor(oid);
	if (row == nullptr) {
		return;
	}
	double old[2] = { row->pos[0], row->pos[1] };
	row->vel[0] = dt ? (point[0] - old[0]) / dt : 0.;
	row->vel[1] = dt ? (point[1] - old[1]) / dt : 0.;
	row->pos[0] = point[0];
	row->pos[1] = point[1];
	row->pos_int[0] = row->pos_int[1] = false;
	bool moved = old[0] != point[0] || old[1] != point[1];
	if (moved && is_terrain(*row)) {
		geometry_changed(host);
	}
	int64_t interval = host->in_step ? host->slice_ms : py::round(dt * 1000);
	if (moved) {
		host->batch.move_to(oid, py::round(point[0]), py::round(point[1]), std::max((int64_t)1, interval), 0);
	}
	if (pose.get_type() != Variant::NIL) {
		set_prop(host, oid, "pose", pose);
	}
	if (facing.get_type() != Variant::NIL) {
		set_prop(host, oid, "facing", facing);
	}
}

bool follow(ActorSession *host, int64_t oid) {
	Actor *row = host->actor(oid);
	if (row == nullptr) {
		return false;
	}
	Dictionary movement = dict_or_empty(row->props.get("move", Variant()));
	Variant parent_v = dict_or_empty(movement.get("relativeto", Variant())).get("objid", Variant());
	if (parent_v.get_type() == Variant::NIL || host->actor(py::to_int(parent_v)) == nullptr) {
		return false;
	}
	Actor *p = host->actor(py::to_int(parent_v));
	Dictionary to = dict_or_empty(movement.get("to", Variant()));
	double x = p->pos[0] + pnum(to, "xmp"), y = p->pos[1] + pnum(to, "ymp");
	Dictionary lerp = dict_or_empty(movement.get("lerp", Variant()));
	Variant target_v = dict_or_empty(lerp.get("target", Variant())).get("objid", Variant());
	if (target_v.get_type() != Variant::NIL && host->actor(py::to_int(target_v)) != nullptr) {
		Actor *end = host->actor(py::to_int(target_v));
		double amount = pnum(lerp, "percentage") / 100.;
		double ax = p->pos[0], ay = p->pos[1], bx = end->pos[0], by = end->pos[1];
		bool centered = py::truthy(lerp.get("center", Variant()));
		if (centered) {
			ax += pnum(p->props, "wmp") / 2;
			ay += pnum(p->props, "hmp") / 2;
			bx += pnum(end->props, "wmp") / 2;
			by += pnum(end->props, "hmp") / 2;
		}
		x = ax + (bx - ax) * amount;
		y = ay + (by - ay) * amount;
		if (centered) {
			x -= pnum(row->props, "wmp") / 2;
			y -= pnum(row->props, "hmp") / 2;
		}
	}
	if ((row->pos[0] != x || row->pos[1] != y) && is_terrain(*row)) {
		geometry_changed(host);
	}
	row->pos[0] = x;
	row->pos[1] = y;
	row->pos_int[0] = row->pos_int[1] = false;
	return true;
}

// etl_motion.NativeMotion
struct NativeMotion {
	std::array<double, 2> origin{ 0, 0 };
	double started = 0.;
	Dictionary move;
	NativeMotion() {}
	explicit NativeMotion(std::array<double, 2> p) : origin(p) {}
	void set(const Dictionary &m, double now) {
		origin = position(now);
		started = now;
		move = m;
	}
	std::array<double, 2> position(double now) const {
		double age = std::max(0., now - started);
		Dictionary ellipse = dict_or_empty(move.get("elliptical", Variant()));
		if (!ellipse.is_empty()) {
			double angle = pnum(ellipse, "angle") * (PI / 180.0) + 2 * PI * age / (num(ellipse["period"]) / 1000.);
			double radius = pnum(ellipse, "radiusamp");
			return { num(ellipse["xmp"]) + radius * std::cos(angle), num(ellipse["ymp"]) + radius * std::sin(angle) };
		}
		Array points;
		Variant pv = dict_or_empty(move.get("waypoint", Variant())).get("points", Variant());
		if (pv.get_type() == Variant::ARRAY) {
			points = pv;
		} else if (py::truthy(move.get("to", Variant()))) {
			points.push_back(move["to"]);
		}
		std::array<double, 2> o = origin;
		for (int64_t i = 0; i < points.size(); i++) {
			Dictionary p = points[i];
			std::array<double, 2> target{ pnum(p, "xmp", o[0]), pnum(p, "ymp", o[1]) };
			double duration = pnum(p, "dt") / 1000.;
			if (duration > 0 && age < duration) {
				double f = age / duration;
				return { o[0] + (target[0] - o[0]) * f, o[1] + (target[1] - o[1]) * f };
			}
			o = target;
			age -= duration;
		}
		return o;
	}
};

struct Body {
	double x = 0, y = 0, w = 0, h = 0, vy = 0;
	bool grounded = false, blocked = false;
	std::optional<int64_t> support;
};

// etl_motion.Terrain over the host's live terrain rows
class Terrain {
public:
	struct S {
		int64_t oid;
		double x, y, w, h;
		int64_t kind;
	};
	std::vector<S> surfaces;
	explicit Terrain(ActorSession *host) {
		for (int64_t oid : host->actors.order) {
			const Actor &row = *host->actors.find(oid);
			if (!is_terrain(row)) {
				continue;
			}
			Variant k = row.props.get("terraintype", Variant());
			surfaces.push_back({ oid, row.pos[0], row.pos[1], pnum(row.props, "wmp"), pnum(row.props, "hmp"), py::truthy(k) ? py::to_int(k) : 0 });
		}
	}
	Terrain() {}
	std::optional<int64_t> support(double x, double y, double w, double h) const {
		for (auto &s : surfaces) {
			if (std::fabs(y + h - s.y) < 2 && x < s.x + s.w && x + w > s.x) {
				return s.oid;
			}
		}
		return std::nullopt;
	}
	void step(Body &b, double dt, double vx, double gravity, double terminal = 160000.) const {
		double x = b.x, y = b.y, w = b.w, h = b.h, oldvy = b.vy;
		if (b.grounded && !support(x, y, w, h)) {
			b.grounded = false;
		}
		bool grounded = b.grounded;
		double tx = x + vx * dt;
		bool blocked = false;
		for (auto &s : surfaces) {
			if (s.kind != 1 || y >= s.y + s.h || y + h <= s.y) {
				continue;
			}
			if (vx > 0 && x + w <= s.x && tx + w > s.x) {
				tx = s.x - w;
				blocked = true;
			} else if (vx < 0 && x >= s.x + s.w && tx < s.x + s.w) {
				tx = s.x + s.w;
				blocked = true;
			}
		}
		if (grounded && support(tx, y, w, h)) {
			b.x = tx;
			b.vy = 0.;
			b.grounded = true;
			b.blocked = blocked;
			return;
		}
		double accelerated = std::min(dt, std::max(0., (terminal - oldvy) / gravity));
		double ty = y + oldvy * accelerated + .5 * gravity * accelerated * accelerated + terminal * (dt - accelerated);
		double vy = std::min(terminal, oldvy + gravity * dt);
		std::optional<std::pair<int64_t, double>> floor;
		std::optional<double> ceil;
		for (auto &s : surfaces) {
			if (ty + h >= s.y && y + h <= s.y + 1 && ty > y) {
				double f = std::max(0., std::min(1., (s.y - y - h) / (ty - y)));
				double cx = x + (tx - x) * f;
				if (cx < s.x + s.w && cx + w > s.x && (!floor || s.y < floor->second)) {
					floor = std::make_pair(s.oid, s.y);
				}
			}
			if (s.kind == 1 && ty < s.y + s.h && s.y + s.h <= y && ty < y) {
				double f = std::max(0., std::min(1., (s.y + s.h - y) / (ty - y)));
				double cx = x + (tx - x) * f;
				if (cx < s.x + s.w && cx + w > s.x && (!ceil || s.y + s.h > *ceil)) {
					ceil = s.y + s.h;
				}
			}
		}
		if (floor) {
			ty = floor->second - h;
			vy = 0.;
		} else if (ceil) {
			ty = *ceil;
			vy = 0.;
		}
		b.x = tx;
		b.y = ty;
		b.vy = vy;
		b.grounded = floor.has_value();
		b.support = floor ? std::optional<int64_t>(floor->first) : std::nullopt;
		b.blocked = blocked;
	}
	bool landing_above(const Body &b, double player_y, double max_rise) const {
		double feet = b.y + b.h;
		for (auto &s : surfaces) {
			if (0 < feet - s.y && feet - s.y <= max_rise && b.x + b.w > s.x && b.x < s.x + s.w && s.y >= player_y - 40 * 256) {
				return true;
			}
		}
		return false;
	}
};

// ------------------------------------------------------------- presentation

// presentation.projectile_top_left
std::optional<std::array<double, 2>> projectile_top_left(const Actor &emitter, const Dictionary &projectile) {
	const Dictionary &p = emitter.props;
	String vid = emitter.vid;
	double x = emitter.pos[0], y = emitter.pos[1], w = pnum(p, "wmp"), h = pnum(p, "hmp");
	String child = projectile.get("vid", Variant());
	double cw = pnum(projectile, "wmp"), ch = pnum(projectile, "hmp");
	if ((child == "lab.thumper" || child == "lab.thumperp") && cw == 8192 && ch == 8192) {
		if (((vid == "lab.turretv" || vid == "lab.turretvp") && w == 8192 && h == 24576) ||
				((vid == "lab.turreth" || vid == "lab.turrethp" || vid == "lab.turrethceiling" || vid == "lab.turrethceilingp") && w == 24576 && h == 8192)) {
			return std::array<double, 2>{ x + (w - cw) / 2, y + (h - ch) / 2 };
		}
	}
	if (child == "lab.electricity" && cw == 16384 && ch == 16384 && w == 32768 && h == 32768) {
		double ox, oy;
		double facing = pnum(p, "facing");
		if (vid == "lab.epturretup") {
			ox = 8192;
			oy = -6144;
		} else if (vid == "lab.epturretdown") {
			ox = 8192;
			oy = 24832;
		} else if (vid == "lab.epturret" && (facing == 0 || facing == 180)) {
			ox = facing == 0 ? 23552 : -7168;
			oy = 8704;
		} else {
			return std::nullopt;
		}
		return std::array<double, 2>{ x + ox, y + oy };
	}
	return std::nullopt;
}

class EtlPresentation : public Presentation {
public:
	explicit EtlPresentation(ActorSession *p_host) : host(p_host) {}
	ActorSession *host;

	bool once(int64_t oid, const std::string &key, const std::string &token) {
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return false;
		}
		auto f = row->once.find(key);
		if (f != row->once.end() && f->second == token) {
			return false;
		}
		row->once[key] = token;
		return true;
	}
	void sound(int64_t oid, const String &name, const std::string &token, std::optional<int64_t> offset = std::nullopt) {
		if (once(oid, "sound:" + py::utf8(name), token)) {
			host->batch.sound(oid, name, offset ? *offset : 0);
		}
	}
	void body_created(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return;
		}
		if (row->vid == "lab.flowerdropper") {
			sound(oid, "lab.flowerregen", "s:create");
		} else if (row->vid == "lab.clingvineup" || row->vid == "lab.clingvinedown") {
			sound(oid, "lab.cvineregen", "s:create");
		} else if (row->vid == "lab.plantsnake") {
			sound(oid, "lab.snakeregen", "s:create");
		}
	}
	void attack(int64_t oid, const String &vid, int64_t anim, int64_t time_ms, double token) {
		std::string t = "(" + repr(token) + "," + std::to_string(anim) + ")";
		if (!once(oid, "attack", t)) {
			return;
		}
		host->batch.animprops(oid, anim, time_ms, false, 0);
		Actor *row = host->actor(oid);
		if (row != nullptr) {
			row->props["animprops"] = dict({ { "animid", anim }, { "time", time_ms } });
		}
		const char *s = vid.begins_with("lab.epturret") ? "lab.pulsecharge"
				: (vid == "lab.shambler" && anim == 4) ? "lab.shamblerattack"
				: (vid == "lab.rovingturret" && (anim == 3 || anim == 4)) ? "lab.rapidattacktell"
				: (vid == "lab.plantsnake" && anim == 1) ? "lab.snakeattack"
														 : nullptr;
		if (s) {
			sound(oid, s, t);
		}
	}
	void projectile_created(int64_t oid, const String &vid) {
		const char *name = (vid == "lab.sbullet" || vid == "lab.bullet") ? "lab.bullet"
				: vid == "lab.seed" ? "lab.seed"
				: vid == "lab.electricity" ? "lab.epulse"
				: vid == "lab.thumper" ? "lab.thumper"
				: vid == "lab.explodingflower" ? "lab.flower"
											   : nullptr;
		if (name) {
			sound(oid, name, "s:create");
		}
	}
	void effect_created(int64_t oid, const String &vid) {
		if (vid == "lab.explodingflowerx") {
			sound(oid, "lab.flowerx", "s:create");
		}
	}
};

EtlPresentation *presentation_of(ActorSession *host) { return static_cast<EtlPresentation *>(host->presentation.get()); }

// pack.props(vid): the run's dynamic template (KeyError when absent)
Dictionary pack_props(ActorSession *host, const String &vid, std::string *error) {
	Dictionary templates = host->pack->dynamic_templates();
	if (!templates.has(vid)) {
		if (error->empty()) {
			*error = "ETL compiled dynamic template missing: " + py::utf8(vid);
		}
		return Dictionary();
	}
	return py::deepcopy(templates[vid]);
}

class Projectiles;

// a controller that keeps projectiles (Ownership.retire's anchor_removed)
class HasProjectiles {
public:
	virtual ~HasProjectiles() = default;
	virtual Projectiles *shots() = 0;
};

// abilities.Ownership
class Ownership : public Controller {
public:
	Ownership(ActorSession *p_host, std::string p_tag) : host(p_host), tag(std::move(p_tag)) {}
	ActorSession *host;
	std::string tag;
	std::set<int64_t> owned, retired;
	std::set<std::tuple<std::string, int64_t, std::string>> seen;
	std::string error;

	void own(int64_t oid) {
		owned.insert(oid);
		host->actor(oid)->tags[tag] = true;
	}
	virtual void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native = false);

	bool feedback_owned(const Dictionary &event, bool drop) {
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (!owned.count(oid) && !retired.count(oid)) {
			return false;
		}
		if (retired.count(oid)) {
			return true;
		}
		Variant identity = event.has("event_id") ? event["event_id"] : event.get("seq", Variant());
		if (identity.get_type() != Variant::NIL) {
			auto key = std::make_tuple(py::utf8(py::to_str(event.get("kind", Variant()))), oid, py::utf8(py::to_str(identity)));
			if (seen.count(key)) {
				return true;
			}
			seen.insert(key);
		}
		Actor *row = host->actor(oid);
		if (row == nullptr || py::truthy(row->props.get("invulnerable", Variant()))) {
			return true;
		}
		String kind = py::to_str(event.get("kind", Variant()));
		Variant reason = event.get("reason", (int64_t)2);
		if (kind == "damage" && row->hp.get_type() != Variant::NIL) {
			int64_t hp = std::max((int64_t)0, py::to_int(row->hp) - std::max((int64_t)0, py::to_int(event.get("value", (int64_t)0))));
			row->hp = hp;
			row->props["hitpoints"] = hp;
			host->batch.modify(oid, "HITPOINTS", hp);
			if (hp > 0) {
				return true;
			}
			reason = "HITPOINTS";
		} else if (kind != "destroy") {
			return true;
		}
		bool hp_death = py::eq(reason, (int64_t)2) || reason == Variant("HITPOINTS") || reason == Variant("hitpoints");
		if (hp_death && drop && row->hp.get_type() != Variant::NIL && host->supplies) {
			Rect r = rect(*row);
			host->supplies->killed(r.x + r.w / 2, r.y + r.h / 2);
		}
		retire(oid, reason, kind == "destroy");
		return true;
	}

	void own_terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const {
		for (const std::set<int64_t> *s : { &owned, &retired }) {
			for (int64_t oid : *s) {
				if (terrain.count(oid)) {
					out.insert(oid);
				}
			}
		}
	}
};

// abilities.Projectiles
class Projectiles : public Ownership {
public:
	struct Shot {
		String vid;
		double vx = 0, vy = 0, gravity = 0, born = 0, expires = 0;
		Variant impact;
		int64_t creator = 0;
		bool collide = false, anchored = false;
		std::optional<int64_t> first_flight_pose;
		std::optional<int64_t> hit_object;
	};
	Projectiles(ActorSession *p_host, std::string p_tag) : Ownership(p_host, std::move(p_tag)) {}
	OrderedMap<int64_t, Shot> shots;
	Dictionary status() override { return Dictionary(); }

	int64_t spawn(const String &vid, std::array<double, 2> position, std::array<double, 2> velocity, int64_t creator, double gravity = 0.,
			std::optional<double> lifetime = std::nullopt, const Variant &impact = Variant(), const Dictionary &changes = Dictionary()) {
		Dictionary props = pack_props(host, vid, &error);
		Array keys = changes.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			props[keys[i]] = changes[keys[i]];
		}
		if (lifetime) {
			props["lifetime"] = py::round(*lifetime * 1000);
		}
		props["move"] = vel_zero();
		props["facing"] = py::mod(py::round(degrees(std::atan2(velocity[1], velocity[0]))), (int64_t)360);
		int64_t oid = host->create(vid, position[0], position[1], creator, props);
		own(oid);
		double born = host->in_step ? host->frame_start : host->room_time;
		Shot s;
		s.vid = vid;
		s.vx = velocity[0];
		s.vy = velocity[1];
		s.gravity = gravity;
		s.born = born;
		s.expires = born + num(props.get("lifetime", (int64_t)8000)) / 1000;
		s.impact = impact;
		s.creator = creator;
		Variant bt = props.get("blocktype", (int64_t)0);
		s.collide = py::eq(bt, (int64_t)1) || py::eq(bt, (int64_t)4) || impact == Variant("lab.brambled");
		if (vid == "lab.thumper" || vid == "lab.thumperp") {
			double vx = velocity[0], vy = velocity[1];
			if (vx && std::fabs(vy) <= 1e-9) {
				s.first_flight_pose = 2;
			} else if (vy && std::fabs(vx) <= 1e-9) {
				s.first_flight_pose = 3;
			}
		} else if (vid == "lab.seed") {
			s.first_flight_pose = 2;
		}
		shots.set(oid, s);
		presentation_of(host)->projectile_created(oid, vid);
		return oid;
	}

	void finish(int64_t oid, const Variant &reason = "BLOCKED", bool native = false) {
		Shot shot;
		bool had = shots.pop(oid, &shot);
		Actor *row = host->actor(oid);
		bool reason_ok = reason == Variant("BLOCKED") || reason == Variant("LIFETIME") || py::eq(reason, (int64_t)5) || py::eq(reason, (int64_t)6);
		bool lifetime = reason == Variant("LIFETIME") || py::eq(reason, (int64_t)6);
		if (had && row != nullptr && py::truthy(shot.impact) && reason_ok && !(shot.impact == Variant("lab.brambled") && lifetime)) {
			if (shot.impact == Variant("lab.brambled")) {
				Dictionary p = pack_props(host, "lab.brambled", &error);
				std::array<double, 2> position{ row->pos[0] + pnum(row->props, "wmp") / 2 - num(p["wmp"]) / 2,
					row->pos[1] + pnum(row->props, "hmp") / 2 - num(p["hmp"]) / 2 };
				if (shot.hit_object && host->actor(*shot.hit_object) != nullptr) {
					Actor *base = host->actor(*shot.hit_object);
					p["move"] = dict({ { "relativeto", dict({ { "objid", *shot.hit_object } }) },
							{ "to", dict({ { "xmp", py::round(position[0] - base->pos[0]) }, { "ymp", py::round(position[1] - base->pos[1]) } }) } });
				}
				int64_t child = host->create("lab.brambled", position[0], position[1], oid, p);
				own(child);
				Shot c;
				c.vid = "lab.brambled";
				c.born = host->room_time;
				c.expires = host->room_time + 60.;
				c.creator = oid;
				c.anchored = true;
				shots.set(child, c);
				host->created_at_end(child);
				presentation_of(host)->attack(child, "lab.brambled", 3, 396, host->room_time);
			} else {
				int64_t child = host->create(shot.impact, row->pos[0], row->pos[1], oid);
				own(child);
				Dictionary p = host->actor(child)->props;
				Shot c;
				c.vid = shot.impact;
				c.born = host->room_time;
				c.expires = host->room_time + num(p.get("lifetime", (int64_t)500)) / 1000;
				c.creator = oid;
				c.anchored = true;
				shots.set(child, c);
				host->created_at_end(child);
				presentation_of(host)->effect_created(child, shot.impact);
			}
		}
		retire(oid, reason, native);
	}

	void step(double dt) override {
		for (int64_t oid : std::vector<int64_t>(shots.order)) {
			Shot *s = shots.find(oid);
			if (s == nullptr) {
				continue;
			}
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				shots.pop(oid);
				continue;
			}
			int due = host->wire_lifetime_due(oid);
			if (due == 1 || (due == -1 && host->room_time + 1e-9 >= s->expires)) {
				finish(oid, "LIFETIME");
				continue;
			}
			if (s->anchored) {
				Variant parent = dict_or_empty(dict_or_empty(row->props.get("move", Variant())).get("relativeto", Variant())).get("objid", Variant());
				if (parent.get_type() != Variant::NIL && host->actor(py::to_int(parent)) == nullptr) {
					finish(oid, "INTERNAL");
				} else if (parent.get_type() != Variant::NIL) {
					follow(host, oid);
				}
				continue;
			}
			if (s->born >= host->room_time - 1e-9) {
				continue;
			}
			Rect r = rect(*row);
			double vy = s->vy, gy = s->gravity;
			std::array<double, 2> end{ r.x + s->vx * dt, r.y + vy * dt + .5 * gy * dt * dt };
			s->vy = std::min(160000., vy + gy * dt);
			std::optional<std::pair<double, int64_t>> hit;
			if (s->collide) {
				hit = swept(host, { r.x, r.y }, end, r.w, r.h, { oid, s->creator }, s->vid == "lab.thumper" || s->vid == "lab.thumperp");
			}
			if (hit) {
				s->hit_object = hit->second;
				double f = std::max(0., hit->first - 1e-6);
				end = { r.x + (end[0] - r.x) * f, r.y + (end[1] - r.y) * f };
			}
			if ((end[0] != r.x || end[1] != r.y) && s->first_flight_pose) {
				int64_t pose = *s->first_flight_pose;
				s->first_flight_pose.reset();
				set_prop(host, oid, "pose", pose);
			}
			move(host, oid, end, dt);
			if (hit) {
				finish(oid, "BLOCKED");
			}
		}
	}

	bool feedback(const Dictionary &event) override {
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (!owned.count(oid) && !retired.count(oid)) {
			return false;
		}
		if (event.get("kind", Variant()) == Variant("destroy")) {
			if (!retired.count(oid)) {
				finish(oid, event.get("reason", (int64_t)1), true);
			}
			return true;
		}
		bool result = feedback_owned(event, false);
		if (retired.count(oid)) {
			shots.pop(oid);
		}
		return result;
	}

	bool expire(int64_t oid) override {
		if (!owned.count(oid)) {
			return false;
		}
		finish(oid, "LIFETIME");
		return true;
	}

	void anchor_removed(int64_t oid) {
		for (int64_t child : std::vector<int64_t>(shots.order)) {
			Shot *s = shots.find(child);
			Actor *row = host->actor(child);
			if (s != nullptr && s->anchored && row != nullptr) {
				Variant parent = dict_or_empty(dict_or_empty(row->props.get("move", Variant())).get("relativeto", Variant())).get("objid", Variant());
				if (parent.get_type() != Variant::NIL && py::eq(parent, oid)) {
					finish(child, "INTERNAL");
				}
			}
		}
	}
};

void Ownership::retire(int64_t oid, const Variant &reason, bool native) {
	if (retired.count(oid)) {
		return;
	}
	for (Controller *c : { host->enemies.get(), host->mechanics.get() }) {
		HasProjectiles *h = dynamic_cast<HasProjectiles *>(c);
		if (h != nullptr) {
			h->shots()->anchor_removed(oid);
		}
	}
	retired.insert(oid);
	owned.erase(oid);
	host->retire(oid, reason, native);
}

// -------------------------------------------------------------- the species

const std::map<std::string, std::string> &families() {
	static const std::map<std::string, std::string> f = { { "lab.seeker", "seeker" }, { "lab.charger", "charger" }, { "lab.swoopingmold", "mold" },
		{ "lab.rovingturretbase", "rover" }, { "lab.rovingturret", "mounted" }, { "lab.epturret", "pulse" }, { "lab.epturretup", "pulse" },
		{ "lab.epturretdown", "pulse" }, { "lab.shambler", "shambler" }, { "lab.stonehead", "stone" }, { "lab.tumble", "tumble" }, { "lab.vcritspot", "vine" },
		{ "lab.eatercritspot", "eater" }, { "lab.flowerdropper", "flower" }, { "lab.plantsnake", "snake" }, { "lab.clingvineup", "cling" },
		{ "lab.clingvinedown", "cling" } };
	return f;
}
const std::set<std::string> &components_vids() {
	static const std::set<std::string> c = { "lab.cshield", "lab.stonenose", "lab.vflapup", "lab.vflapdown", "lab.dflapup", "lab.dflapdown", "lab.eaterbase",
		"lab.eatersegments", "lab.eaterleavesup", "lab.eaterleavesdown", "lab.brambleshield" };
	return c;
}
std::optional<double> ground_speed(const std::string &family) {
	static const std::map<std::string, double> g = { { "charger", 68000. }, { "rover", 39780. }, { "shambler", 19000. }, { "stone", 29160. }, { "tumble", 78000. } };
	auto f = g.find(family);
	return f == g.end() ? std::nullopt : std::optional<double>(f->second);
}
struct Policy {
	double wake, acquire, attack, period;
};
Policy policy(const std::string &family) {
	static const std::map<std::string, Policy> p = { { "seeker", { 1200, 900, 700, 2.355 } }, { "charger", { 1200, 800, 120, 2.4 } },
		{ "mold", { 1200, 700, 250, 2.4 } }, { "rover", { 1200, 900, 700, 4.6 } }, { "mounted", { 1200, 900, 700, 4.6 } }, { "pulse", { 1000, 850, 850, 6.6 } },
		{ "shambler", { 1100, 750, 100, 2.2 } }, { "stone", { 1100, 700, 120, 3. } }, { "tumble", { 1100, 800, 600, 6. } }, { "vine", { 1200, 900, 600, 4. } },
		{ "eater", { 1200, 1000, 900, 3.2 } }, { "flower", { 1000, 800, 600, 4. } }, { "snake", { 1000, 700, 250, 4. } }, { "cling", { 1000, 600, 250, 8. } } };
	return p.at(family);
}

struct Unit {
	String vid;
	std::string family;
	Body body;
	std::array<double, 2> home{ 0, 0 };
	bool active = false;
	int64_t direction = 1;
	double next_attack = 0, busy = 0, recovery = 0;
	std::string phase = "dormant";
	double phase_end = 0;
	std::array<double, 2> velocity{ 0, 0 };
	double jump_after = 0;
	NativeMotion track;
	int64_t leg = 0, burst_left = 0;
};

struct Seeker {
	double x = 0, y = 0, wmp = 0, hmp = 0, next_move = 0, next_shot = 0, period = 0;
	std::string mode = "approach";
	double pause_until = 0, last_shot = -999;
	std::array<double, 2> recoil_velocity{ 0, 0 };
	double recoil_until = 0;
	std::array<double, 2> retreat_dir{ 0, 0 };
	double retreat_left = 0, retreat_end = 0;
	bool has_sent = false;
	int64_t sent_pose[2] = { 0, 0 };
};

struct Pending {
	double at;
	int64_t owner;
	String vid;
	std::array<double, 2> target{ 0, 0 };
	double speed = 0;
	std::optional<double> angle, lifetime;
	double gravity = 0;
	Variant impact;
};

// lab_hard/session.py LabHardLiveSession seeker constants
const double SEEKER_SPED = 58009, SEEKER_MOVE_STEP = 0.05, SEEKER_FIRE_DELAY = 2.114, SEEKER_FIRE_PERIOD = 2.355, SBULLET_SPED = 77621;

class Enemies : public Ownership, public HasProjectiles {
public:
	Enemies(ActorSession *p_host, Dictionary p_native) : Ownership(p_host, "_etl_enemy"), native(std::move(p_native)), projectiles(p_host, "_etl_projectile") {
		now = host->room_time;
	}
	Dictionary native;
	OrderedMap<int64_t, Unit> units;
	OrderedMap<int64_t, String> components;
	std::deque<std::pair<double, std::vector<std::array<double, 2>>>> history;
	Projectiles projectiles;
	std::vector<Pending> pending;
	OrderedMap<std::string, int64_t> counts;
	double now = 0;
	OrderedMap<int64_t, Seeker> seekers;
	Terrain ground;
	OrderedMap<int64_t, double> component_deaths;
	// The game's vine (lab.vcritspot with its two flaps and spines). MEASURED
	// from the user's ETL recordings (~/Downloads/SBPE-Mac-Windows-Parity/
	// etl_captures: 20261105-222012 visits 3 and 4, vines 263 and 615, the
	// cleanest fits; 20261104-155256 visit 3, vines 23 and 207, the armour
	// cycle and the one death). USER-REPORTED 2026-11-30 (via the main
	// session): "It didn't seem to move at all and it didn't look right".
	// - It sleeps (nothing sent) until a player is near: moves were seen with
	//   the nearest player 139-829 px away (VINE_AWAKE, INFERRED 900 px).
	// - Awake, the crit spot loops around its spawn point, a 50 ms move-to a
	//   step: x 42.6-42.9 px at 1.78-1.80 rad/s, y 34.2-34.5 px at
	//   1.83-1.86 rad/s, about 87 degrees apart, centred 43.5 px left of and
	//   18 px below the spawn point (fits within 2.2-3.2 px rms). Two of five
	//   vines drew a wider figure eight (x at half the rate); not modelled.
	// - Its flaps follow it (MOVE relative to the crit spot, every step), at
	//   rest 17.5 px above and 7 px below it, opened to 55 px above and
	//   44.5 px below while it is vulnerable.
	// - Its armour cycles: 90 for 2.53 s, then 25 with the mouth open for
	//   2.03 s, then 0.745 s at rest (medians of 5-6); first armour 1.3 s
	//   after it wakes (1.14 and 1.53 s).
	struct VineState {
		bool awake = false, woke = false;
		double t = 0, phase_end = 0;
		std::string phase = "rest";
		int64_t up = -1, down = -1;
	};
	std::map<int64_t, VineState> vines;
	static constexpr double VINE_AWAKE = 900. * 512, VINE_CX = -43.5 * 512, VINE_CY = 18. * 512, VINE_AX = 42.7 * 512, VINE_AY = 34.4 * 512,
							VINE_WX = 1.79, VINE_WY = 1.845, VINE_PX = 1.370, VINE_PY = 2.854, VINE_FIRST_REST_S = 1.3, VINE_ARMORED_S = 2.53,
							VINE_OPEN_S = 2.03, VINE_REST_S = .745, VINE_FLAP_X = -17152, VINE_FLAP_UP_REST = -8960, VINE_FLAP_DOWN_REST = 3584,
							VINE_FLAP_UP_OPEN = -28160, VINE_FLAP_DOWN_OPEN = 22784;
	void vine_flap(int64_t flap, int64_t crit, double y) {
		Actor *row = host->actor(flap), *c = host->actor(crit);
		if (row == nullptr || c == nullptr) {
			return;
		}
		Dictionary movement = dict({ { "relativeto", dict({ { "objid", crit } }) }, { "to", dict({ { "xmp", (int64_t)VINE_FLAP_X }, { "ymp", (int64_t)y } }) } });
		row->props["move"] = movement;
		host->batch.modify(flap, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", movement), 0);
		row->pos[0] = c->pos[0] + VINE_FLAP_X;
		row->pos[1] = c->pos[1] + y;
		row->pos_int[0] = row->pos_int[1] = false;
	}
	void retail_vine(int64_t oid, Unit &u, double dt, double distance) {
		VineState &v = vines[oid];
		if (v.up < 0 && v.down < 0) {
			for (int64_t child : components.order) {
				Actor *row = host->actor(child);
				Variant parent = row != nullptr ? parent_of(child) : Variant();
				if (row == nullptr || parent.get_type() == Variant::NIL || py::to_int(parent) != oid) {
					continue;
				}
				if (row->vid == "lab.vflapup") {
					v.up = child;
				} else if (row->vid == "lab.vflapdown") {
					v.down = child;
				}
			}
			component_parent.erase(v.up);
			component_parent.erase(v.down);
		}
		if (distance > VINE_AWAKE) {
			v.awake = false;
			return;
		}
		if (!v.awake) {
			v.awake = true;
			if (!v.woke) {
				v.woke = true;
				v.phase = "rest";
				v.phase_end = VINE_FIRST_REST_S;
			}
		}
		v.t += dt;
		while (v.t >= v.phase_end) {
			if (v.phase == "rest") {
				v.phase = "armored";
				v.phase_end += VINE_ARMORED_S;
				set_prop(host, oid, "armor", (int64_t)90);
			} else if (v.phase == "armored") {
				v.phase = "open";
				v.phase_end += VINE_OPEN_S;
				set_prop(host, oid, "armor", (int64_t)25);
			} else {
				v.phase = "rest";
				v.phase_end += VINE_REST_S;
			}
		}
		double x = u.home[0] + VINE_CX + VINE_AX * std::sin(VINE_WX * v.t + VINE_PX);
		double y = u.home[1] + VINE_CY + VINE_AY * std::sin(VINE_WY * v.t + VINE_PY);
		u.body.x = x;
		u.body.y = y;
		move(host, oid, { x, y }, dt);
		bool open = v.phase == "open";
		vine_flap(v.up, oid, open ? VINE_FLAP_UP_OPEN : VINE_FLAP_UP_REST);
		vine_flap(v.down, oid, open ? VINE_FLAP_DOWN_OPEN : VINE_FLAP_DOWN_REST);
	}
	std::map<int64_t, std::pair<int64_t, std::array<double, 2>>> component_parent; // _etl_component_parent / _offset

	Projectiles *shots() override { return &projectiles; }
	void count(const std::string &k) {
		int64_t *c = counts.find(k);
		counts.set(k, (c ? *c : 0) + 1);
	}

#include "fullrun_etl_retail_enemies.inc"

	Variant parent_of(int64_t oid) {
		Actor *row = host->actor(oid);
		Dictionary rel = dict_or_empty(dict_or_empty(row->props.get("move", Variant())).get("relativeto", Variant()));
		Variant fallback;
		if (row->has_creator) {
			fallback = row->creator;
		} else {
			Dictionary creators = host->recipe.get("creators", Dictionary());
			fallback = creators.get(oid, Variant());
		}
		return rel.has("objid") ? rel["objid"] : fallback;
	}

	void prepare() override {
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			add_actor(oid);
		}
		for (int64_t oid : components.order) {
			Variant parent = parent_of(oid);
			Actor *row = host->actor(oid);
			if (parent.get_type() != Variant::NIL && host->actor(py::to_int(parent)) != nullptr) {
				Actor *p = host->actor(py::to_int(parent));
				component_parent[oid] = { py::to_int(parent), { row->pos[0] - p->pos[0], row->pos[1] - p->pos[1] } };
			}
		}
	}

	bool add_actor(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row == nullptr || retired.count(oid)) {
			return false;
		}
		if (owned.count(oid)) {
			return true;
		}
		if (retail_add(oid, row)) {
			return true;
		}
		String vid = row->vid;
		if (components_vids().count(py::utf8(vid))) {
			own(oid);
			components.set(oid, vid);
			return true;
		}
		auto f = families().find(py::utf8(vid));
		if (f == families().end()) {
			return false;
		}
		std::string family = f->second;
		Rect r = rect(*row);
		Unit u;
		u.vid = vid;
		u.family = family;
		u.body = { r.x, r.y, r.w, r.h, 0., false };
		u.home = { row->pos[0], row->pos[1] };
		u.direction = py::eq(row->props.get("facing", Variant()), (int64_t)180) ? -1 : 1;
		u.next_attack = now + .8;
		u.jump_after = now + .8;
		u.track = NativeMotion({ row->pos[0], row->pos[1] });
		own(oid);
		row->tags.erase("_etl_mechanic");
		units.set(oid, u);
		retail_train(oid);
		if (family == "seeker") {
			Seeker s;
			s.x = u.body.x;
			s.y = u.body.y;
			s.wmp = u.body.w;
			s.hmp = u.body.h;
			s.next_move = now;
			s.next_shot = now + SEEKER_FIRE_DELAY;
			s.period = retail_period("seeker", SEEKER_FIRE_PERIOD);
			seekers.set(oid, s);
		}
		if (!py::truthy(dict_or_empty(row->props.get("move", Variant())).get("relativeto", Variant()))) {
			row->props["move"] = vel_zero();
			host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
					dict({ { "vel_", dict({ { "xvel_", (int64_t)0 }, { "yvel_", (int64_t)0 } }) } }), 0);
		}
		return true;
	}

	void attack(int64_t oid, int64_t anim, int64_t duration) {
		Unit &u = *units.find(oid);
		u.busy = now + (double)duration / 1000;
		u.recovery = u.busy + .4;
		presentation_of(host)->attack(oid, u.vid, anim, duration, now);
		count("attacks");
	}

	void schedule(int64_t oid, const String &vid, double delay, std::array<double, 2> target, double speed, double gravity = 0.,
			std::optional<double> lifetime = std::nullopt, const Variant &impact = Variant()) {
		Pending p;
		p.owner = oid;
		p.vid = vid;
		p.at = now + delay;
		p.target = target;
		p.speed = speed;
		p.gravity = gravity;
		p.lifetime = lifetime;
		p.impact = impact;
		pending.push_back(p);
	}

	static std::array<double, 2> body_center(const Body &b) { return { b.x + b.w / 2, b.y + b.h / 2 }; }

	void ground_step(int64_t oid, Unit &u, double dt, const PlayerState *target, bool acquired) {
		Body &b = u.body;
		const std::string &family = u.family;
		double speed = *ground_speed(family);
		double vx = (double)u.direction * speed;
		if (now < u.recovery) {
			vx = 0.;
		}
		// game runs: a rover base walks toward the player and stands while its gun locks and fires
		bool chase = family == "rover" && retail_game() && target != nullptr;
		if (family == "rover" && retail_game()) {
			vx = retail_rover_vx(oid, u, target, speed, dt);
		}
		if (family == "shambler" && target != nullptr && acquired) {
			auto p = center(target);
			auto c = body_center(b);
			if (std::fabs(p[0] - c[0]) <= 100 * 256 && std::fabs(p[1] - c[1]) < b.h && now >= u.next_attack) {
				attack(oid, 4, 1320);
				u.next_attack = now + retail_period("shambler", 2.2);
				vx = 0.;
			}
		}
		if (family == "charger" && acquired && target != nullptr && b.grounded && now >= u.jump_after) {
			auto p = center(target);
			if (p[1] < body_center(b)[1] - 80 * 256 && ground.landing_above(b, p[1], 200 * 256)) {
				b.vy = -185000.;
				b.grounded = false;
				u.jump_after = now + 2.4;
			}
		}
		if (family == "charger" && retail_game() && vx && b.grounded && b.vy >= 0 && now + 1e-9 >= u.jump_after) {
			retail_charger_hop(u);
		}
		ground.step(b, dt, vx, 340000.);
		if (b.blocked && !chase) {
			u.direction *= -1;
		}
		if (b.grounded && vx && !chase) {
			if (!ground.support(b.x + (double)u.direction * speed * dt, b.y, b.w, b.h)) {
				u.direction *= -1;
			}
		}
		int64_t pose = (b.grounded && vx && !(chase && b.blocked)) ? 5 : b.grounded ? 4 : b.vy < 0 ? 3 : 1;
		if (family == "charger" && retail_game()) {
			pose = retail_charger_gallop(u, vx);
		}
		move(host, oid, { b.x, b.y }, dt, pose, (int64_t)(u.direction > 0 ? 0 : 180));
	}

	void mold(int64_t oid, Unit &u, double dt, const PlayerState *target, bool acquired) {
		Body &b = u.body;
		double vx = (double)u.direction * 78000., vy = 0.;
		if (u.phase != "dive" && u.phase != "return" && acquired && target != nullptr && now >= u.next_attack) {
			auto p = center(target);
			auto c = body_center(b);
			if (p[1] > c[1] + 80 * 256 && std::fabs(p[0] - c[0]) < 250 * 256) {
				u.phase = "dive";
				u.phase_end = now + 1.0;
				u.velocity = { (double)u.direction * 78000., 79000. };
				u.next_attack = now + policy("mold").period;
				presentation_of(host)->sound(oid, "lab.swoopingmolddrop", "f:" + repr(now));
			}
		}
		if (u.phase == "dive") {
			vx = u.velocity[0];
			vy = u.velocity[1];
			if (now >= u.phase_end) {
				u.phase = "return";
			}
		} else if (u.phase == "return") {
			vy = std::max(-79000., std::min(79000., (u.home[1] - b.y) / std::max(dt, 1e-6)));
			if (std::fabs(u.home[1] - b.y) < 256) {
				u.phase = "patrol";
				u.next_attack = std::max(u.next_attack, now + .8);
			}
		}
		std::array<double, 2> old{ b.x, b.y }, end{ b.x + vx * dt, b.y + vy * dt };
		auto hit = swept(host, old, end, b.w, b.h, { oid });
		if (hit) {
			double f = std::max(0., hit->first - 1e-6);
			end = { old[0] + (end[0] - old[0]) * f, old[1] + (end[1] - old[1]) * f };
			u.direction *= -1;
			if (u.phase == "dive") {
				u.phase = "return";
			}
		}
		b.x = end[0];
		b.y = end[1];
		move(host, oid, end, dt, (int64_t)(vy ? 3 : 2), (int64_t)(vx >= 0 ? 0 : 180));
	}

	void weapon(int64_t oid, Unit &u, double dt, const PlayerState *target, bool acquired) {
		Body &b = u.body;
		const std::string &family = u.family;
		double distance = target != nullptr ? dist(center(target), body_center(b)) : INF;
		if (target != nullptr && acquired && now >= u.next_attack && distance <= retail_range(family, policy(family).attack * 256.)) {
			auto point = center(target);
			if (family == "pulse") {
				attack(oid, 4, 2508);
				double angle = u.vid.ends_with("up") ? 270 : u.vid.ends_with("down") ? 90 : (point[0] >= body_center(b)[0] ? 0 : 180);
				if (retail_game()) {
					retail_queue_beam(oid, now + 1.980); // game runs: the retail beam
					u.phase_end = now + 4.55;
					u.phase = "pulse-hold";
				} else {
				Pending p;
				p.owner = oid;
				p.vid = "lab.electricity";
				p.at = now + 1.980;
				p.angle = angle;
				p.speed = 0.;
				p.target = point;
				p.lifetime = 2.25;
				pending.push_back(p);
				u.phase_end = now + 4.55;
				u.phase = "pulse-hold";
				}
			} else if (family == "mounted") {
				auto c = body_center(b);
				set_prop(host, oid, "facing", py::mod(py::round(degrees(std::atan2(point[1] - c[1], point[0] - c[0]))), (int64_t)360));
				rover_aim[oid] = degrees(std::atan2(point[1] - c[1], point[0] - c[0]));
				attack(oid, 3, 2970);
				u.phase = "rapid";
				u.phase_end = now + 2.970;
				u.burst_left = 20;
			} else if (family == "eater") {
				attack(oid, 1, 1848);
				schedule(oid, "lab.seed", 1.452, point, 110000.);
				double offset = std::max(-240. * 256, std::min(240. * 256, point[0] - body_center(b)[0]));
				Array pts;
				pts.push_back(dict({ { "xmp", py::round(u.home[0] + offset) }, { "ymp", py::round(u.home[1]) }, { "dt", (int64_t)2500 } }));
				u.track.set(dict({ { "waypoint", dict({ { "points", pts } }) } }), now);
				u.phase = "extend";
				u.phase_end = now + 2.5;
			} else if (family == "flower") {
				schedule(oid, "lab.explodingflower", .1, point, 0., 340000., 5., "lab.explodingflowerx");
			} else if (family == "snake") {
				attack(oid, 1, 2970);
				u.phase = "strike";
				u.phase_end = now + 2.970;
				u.velocity = { point[0] >= body_center(b)[0] ? 39000. : -39000., 0. };
			}
			u.next_attack = family == "mounted" ? INF : now + retail_period(family, policy(family).period);
		}
		if (family == "mounted" && u.phase == "rapid" && now >= u.phase_end) {
			if (u.burst_left > 0 && target != nullptr) {
				attack(oid, 5, 264);
				if (retail_game()) {
					retail_rover_shot(oid);
				} else {
					schedule(oid, "lab.bullet", 0., center(target), 78000.);
				}
				u.burst_left -= 1;
				u.phase_end += .103;
			} else {
				attack(oid, 4, 2970);
				u.phase = "rover-recover";
				u.phase_end = now + 2.970;
				u.next_attack = u.phase_end + .4;
			}
		}
		if (family == "mounted" && u.phase == "rover-recover" && now >= u.phase_end) {
			u.phase = "patrol";
		}
		if (family == "pulse" && u.phase == "pulse-hold" && now >= u.phase_end) {
			if (u.vid == "lab.epturret") {
				u.leg ^= 1;
				u.track.set(dict({ { "to", dict({ { "xmp", u.home[0] }, { "ymp", u.home[1] + 32768. * (double)u.leg }, { "dt", (int64_t)1677 } }) } }), now);
				u.phase = "pulse-slide";
				presentation_of(host)->sound(oid, "lab.epmove", "f:" + repr(now));
			} else {
				u.phase = "patrol";
			}
		}
		if (family == "pulse" || family == "eater") {
			auto position = u.track.position(now);
			b.x = position[0];
			b.y = position[1];
			if (family == "eater" && u.phase == "extend" && now >= u.phase_end) {
				u.track.set(dict({ { "to", dict({ { "xmp", u.home[0] }, { "ymp", u.home[1] }, { "dt", (int64_t)2500 } }) } }), now);
				u.phase = "return";
			}
			move(host, oid, position, dt);
		} else if (family == "snake" && u.phase == "strike") {
			double vx = u.velocity[0];
			std::array<double, 2> end{ b.x + vx * dt, b.y };
			if (now >= u.phase_end || swept(host, { b.x, b.y }, end, b.w, b.h, { oid })) {
				u.phase = "return";
			} else {
				b.x = end[0];
				b.y = end[1];
			}
			move(host, oid, { b.x, b.y }, dt, (int64_t)2, (int64_t)(vx > 0 ? 0 : 180));
		} else if (family == "snake" && u.phase == "return") {
			b.x += std::max(-39000 * dt, std::min(39000 * dt, u.home[0] - b.x));
			move(host, oid, { b.x, b.y }, dt, (int64_t)4);
		}
	}

	void follow_components() {
		for (int pass = 0; pass < 3; pass++) {
			std::vector<int64_t> ids(components.order);
			for (int64_t oid : units.order) {
				if (units.find(oid)->family == "mounted") {
					ids.push_back(oid);
				}
			}
			for (int64_t oid : ids) {
				Actor *row = host->actor(oid);
				if (row == nullptr) {
					continue;
				}
				if (row->vid == "lab.cshield" || row->vid == "lab.brambleshield") {
					Variant parent = parent_of(oid);
					Unit *owner = parent.get_type() != Variant::NIL ? units.find(py::to_int(parent)) : nullptr;
					std::string expected = row->vid == "lab.cshield" ? "charger" : "tumble";
					if (owner != nullptr && owner->family == expected) {
						double offset = owner->direction > 0 ? owner->body.w : -num(row->props["wmp"]);
						Dictionary movement = dict_or_empty(row->props.get("move", Variant()));
						Dictionary to = dict_or_empty(movement.get("to", Variant()));
						if (!py::eq(to.get("xmp", Variant()), offset) || to.get("xmp", Variant()).get_type() == Variant::NIL) {
							Variant ov = offset == std::floor(offset) ? Variant((int64_t)offset) : Variant(offset);
							movement = dict({ { "relativeto", dict({ { "objid", parent } }) }, { "to", dict({ { "xmp", ov }, { "ymp", (int64_t)0 } }) } });
							row->props["move"] = movement;
							host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", movement), 0);
						}
						// game runs: the shield faces with its tumble (MEASURED: FACING 0 / 180
						// sent with each turn, about 3,000 each way)
						if (retail_game() && row->vid == "lab.brambleshield") {
							set_prop(host, oid, "facing", (int64_t)(owner->direction > 0 ? 0 : 180));
						}
					}
				}
				if (follow(host, oid)) {
					Unit *u = units.find(oid);
					if (u != nullptr) {
						u->body.x = row->pos[0];
						u->body.y = row->pos[1];
					}
					continue;
				}
				auto cp = component_parent.find(oid);
				if (cp != component_parent.end() && host->actor(cp->second.first) != nullptr) {
					Actor *p = host->actor(cp->second.first);
					row->pos[0] = p->pos[0] + cp->second.second[0];
					row->pos[1] = p->pos[1] + cp->second.second[1];
					row->pos_int[0] = row->pos_int[1] = false;
				}
			}
		}
	}

	// participants.nearest over the _SeekerAbility's combat players
	struct SeekerPlayer {
		std::array<double, 2> c;
		int64_t identity;
	};
	std::vector<SeekerPlayer> seeker_players() {
		std::vector<SeekerPlayer> out;
		int64_t index = 0;
		for (const PlayerState *p : players(host)) {
			out.push_back({ center(p), index });
			index += 1;
		}
		return out;
	}
	std::array<double, 2> lagged(double delay, const SeekerPlayer &player) {
		for (auto it = history.rbegin(); it != history.rend(); ++it) {
			if (it->first <= now - delay) {
				if ((size_t)player.identity < it->second.size()) {
					return it->second[(size_t)player.identity];
				}
				return player.c;
			}
		}
		return player.c;
	}

	// lab_hard _step_seekers over the active seekers
	void step_seekers(double dt, const std::vector<int64_t> &active) {
		Dictionary fit = native["seeker_policy"], recoil = native["seeker_recoil"];
		bool recoil_enabled = py::truthy(recoil.get("enabled", Variant()));
		double margin = 1024;
		double b0 = -1e9, b1 = -1e9, b2 = 1e9, b3 = 1e9;
		for (int64_t oid : active) {
			Seeker &s = *seekers.find(oid);
			std::vector<SeekerPlayer> list = seeker_players();
			const SeekerPlayer *target = nullptr;
			double best = 0;
			std::array<double, 2> origin{ s.x + (s.wmp ? s.wmp : 12288) / 2, s.y + (s.hmp ? s.hmp : 12288) / 2 };
			for (auto &p : list) {
				double dx = p.c[0] - origin[0], dy = p.c[1] - origin[1];
				double d = dx * dx + dy * dy;
				if (target == nullptr || d < best) {
					target = &p;
					best = d;
				}
			}
			if (target == nullptr) {
				continue;
			}
			double px = target->c[0], py_ = target->c[1];
			double dx = px - s.x - (s.wmp ? s.wmp : 12288) / 2, dy = py_ - s.y - (s.hmp ? s.hmp : 12288) / 2;
			double d = py::hypot(dx, dy);
			if (d < 1.0) {
				dx = 1.0;
				dy = 0.0;
				d = 1.0;
			}
			while (now + 1e-9 >= s.next_shot) {
				s.next_shot += s.period;
				s.last_shot = now;
				attack(oid, 2, 1782);
				Pending p;
				p.at = now;
				p.owner = oid;
				p.vid = "lab.sbullet";
				p.target = { px, py_ };
				p.speed = SBULLET_SPED;
				pending.push_back(p);
				if (recoil_enabled) {
					auto t = lagged(pnum(recoil, "target_history_s", .5), *target);
					double rx = t[0] - s.x - (s.wmp ? s.wmp : 12288) / 2, ry = t[1] - s.y - (s.hmp ? s.hmp : 12288) / 2;
					double component = pnum(recoil, "component_speed_mp_s", 20000);
					s.mode = "fire_recoil";
					s.recoil_velocity = { rx >= 0 ? -component : component, ry >= 0 ? -component : component };
					s.recoil_until = now + pnum(recoil, "duration_s", .56);
					s.pause_until = 0.;
					s.next_move = std::min(s.next_move, now);
				}
			}
			double vx = 0., vy = 0.;
			if (s.mode == "fire_recoil" && now < s.recoil_until) {
				double remaining = std::min(dt, s.recoil_until - now);
				vx = s.recoil_velocity[0] * remaining;
				vy = s.recoil_velocity[1] * remaining;
			} else if (now >= s.pause_until) {
				if (s.mode == "retreat") {
					double step = std::min(s.retreat_left, pnum(fit, "retreat_speed_mp_s", 83200) * dt);
					vx = s.retreat_dir[0] * step;
					vy = s.retreat_dir[1] * step;
					s.retreat_left -= step;
					if (s.retreat_left <= 1 || now >= s.retreat_end || d >= pnum(fit, "retreat_clear_mp", 300 * 256)) {
						s.mode = "pause";
						s.pause_until = now + pnum(fit, "pause_s", .16);
					}
				} else if (d <= pnum(fit, "retreat_trigger_mp", 200 * 256) + 1) {
					s.mode = "retreat";
					s.retreat_dir = { -dx / d, -dy / d };
					s.retreat_left = pnum(fit, "max_retreat_distance_mp", 150 * 256);
					s.retreat_end = now + pnum(fit, "max_retreat_duration_s", .65);
				} else {
					s.mode = "approach";
					double speed = pnum(fit, "approach_speed_mp_s", SEEKER_SPED);
					if (!recoil_enabled &&
							((s.next_shot - .10 <= now && now <= s.next_shot) || now - s.last_shot < pnum(fit, "fire_slow_window_s", .55))) {
						speed = pnum(fit, "slow_speed_mp_s", 28000);
					}
					double step = std::min(speed * dt, std::max(0., d - pnum(fit, "retreat_trigger_mp", 200 * 256)));
					vx = dx / d * step;
					vy = dy / d * step;
				}
			}
			s.x = std::min(std::max(s.x + vx, b0 + margin), b2 - (s.wmp ? s.wmp : 12288) - margin);
			s.y = std::min(std::max(s.y + vy, b1 + margin), b3 - (s.hmp ? s.hmp : 12288) - margin);
			// _push_seeker_out_of_walls
			double width = s.wmp ? s.wmp : 12288, height = s.hmp ? s.hmp : 12288;
			for (const auto &sr : solid_rows(host)) {
				double box[4] = { sr.x, sr.y, sr.x + sr.w, sr.y + sr.h };
				double left = s.x, top = s.y, right = left + width, bottom = top + height;
				if (right <= box[0] || left >= box[2] || bottom <= box[1] || top >= box[3]) {
					continue;
				}
				std::pair<double, int> options[4] = { { right - box[0], 0 }, { box[2] - left, 1 }, { bottom - box[1], 2 }, { box[3] - top, 3 } };
				static const char *names[4] = { "left", "right", "top", "bottom" };
				auto pick = options[0];
				for (auto &o : options) {
					if (o.first < pick.first || (o.first == pick.first && std::string(names[o.second]) < std::string(names[pick.second]))) {
						pick = o;
					}
				}
				if (pick.second == 0) {
					s.x = box[0] - width;
				} else if (pick.second == 1) {
					s.x = box[2];
				} else if (pick.second == 2) {
					s.y = box[1] - height;
				} else {
					s.y = box[3];
				}
			}
			if (now + 1e-9 >= s.next_move) {
				s.next_move = now + SEEKER_MOVE_STEP;
			}
		}
	}

	void step(double dt) override {
		now = host->room_time;
		ground = Terrain(host);
		for (int64_t oid : std::vector<int64_t>(component_deaths.order)) {
			double end = *component_deaths.find(oid);
			if (now + 1e-9 >= end) {
				retire(oid, "INTERNAL");
				component_deaths.pop(oid);
			}
		}
		std::vector<std::array<double, 2>> centers;
		for (const PlayerState *p : players(host)) {
			centers.push_back(center(p));
		}
		history.push_back({ now, centers });
		if (history.size() > 120) {
			history.pop_front();
		}
		std::vector<int64_t> active_seekers;
		for (int64_t oid : std::vector<int64_t>(units.order)) {
			Unit *up = units.find(oid);
			if (up == nullptr) {
				continue;
			}
			if (host->actor(oid) == nullptr) {
				units.pop(oid);
				continue;
			}
			Unit &u = *up;
			const PlayerState *target = nearest(host, body_center(u.body));
			Policy p = policy(u.family);
			double distance = target != nullptr ? dist(center(target), body_center(u.body)) : INF;
			if (u.family == "vine" && retail_game()) {
				retail_vine(oid, u, dt, target != nullptr ? dist(center(target), { u.home[0] + u.body.w / 2, u.home[1] + u.body.h / 2 }) : INF);
				continue;
			}
			if (!u.active && distance <= retail_wake(u.family, p.wake * 256)) {
				u.active = true;
				count("activations");
				if (u.family == "seeker") {
					seekers.find(oid)->next_shot = now + SEEKER_FIRE_DELAY;
				}
			}
			bool acquired = target != nullptr && distance <= p.acquire * 256;
			if (!u.active) {
				if (ground_speed(u.family)) {
					ground.step(u.body, dt, 0., 340000.);
					move(host, oid, { u.body.x, u.body.y }, dt, (int64_t)(u.body.grounded ? 4 : 1));
				}
				continue;
			}
			if (u.family == "seeker") {
				if (target != nullptr) {
					active_seekers.push_back(oid);
				}
			} else if (ground_speed(u.family)) {
				ground_step(oid, u, dt, target, acquired);
			} else if (u.family == "mold") {
				if (retail_game()) {
					retail_swoop(oid, u, dt);
				} else {
					mold(oid, u, dt, target, acquired);
				}
			} else if (u.family == "vine") {
				double x = u.home[0] + std::sin(now / 2.) * 16 * 256, y = u.home[1] + std::sin(now / 3.) * 32 * 256;
				u.body.x = x;
				u.body.y = y;
				move(host, oid, { x, y }, dt);
			} else {
				weapon(oid, u, dt, target, acquired);
			}
		}
		step_seekers(dt, active_seekers);
		retail_step(dt);
		for (int64_t oid : active_seekers) {
			Actor *row = host->actor(oid);
			Seeker *s = seekers.find(oid);
			if (row == nullptr || s == nullptr) {
				continue;
			}
			double old[2] = { row->pos[0], row->pos[1] };
			row->pos[0] = s->x;
			row->pos[1] = s->y;
			row->pos_int[0] = row->pos_int[1] = false;
			row->vel[0] = dt ? (row->pos[0] - old[0]) / dt : 0.;
			row->vel[1] = dt ? (row->pos[1] - old[1]) / dt : 0.;
			int64_t interval = host->slice_ms;
			if (old[0] != row->pos[0] || old[1] != row->pos[1]) {
				host->batch.move_to(oid, py::round(s->x), py::round(s->y), std::max((int64_t)1, interval), 0);
			}
			Unit *u = units.find(oid);
			if (u != nullptr) {
				u->body.x = s->x;
				u->body.y = s->y;
			}
			set_prop(host, oid, "pose", (int64_t)(std::fabs(row->vel[1]) > 1 ? 3 : std::fabs(row->vel[0]) > 1 ? 2 : 1));
			if (retail_game()) {
				retail_seeker_face(oid, *row);
			}
		}
		follow_components();
		std::vector<Pending> list = pending;
		for (const Pending &event : list) {
			if (event.at > now + 1e-9) {
				continue;
			}
			for (size_t i = 0; i < pending.size(); i++) {
				if (pending[i].at == event.at && pending[i].owner == event.owner && pending[i].vid == event.vid && pending[i].target == event.target) {
					pending.erase(pending.begin() + (std::ptrdiff_t)i);
					break;
				}
			}
			int64_t owner = event.owner;
			Actor *row = host->actor(owner);
			if (row == nullptr || retired.count(owner)) {
				continue;
			}
			Rect r = rect(*row);
			std::array<double, 2> origin{ r.x + r.w / 2, r.y + r.h / 2 };
			double angle = event.angle ? *event.angle * (PI / 180.0) : std::atan2(event.target[1] - origin[1], event.target[0] - origin[0]);
			Dictionary props = pack_props(host, event.vid, &error);
			auto position = projectile_top_left(*row, props);
			if (!position) {
				position = std::array<double, 2>{ origin[0] - pnum(props, "wmp") / 2, origin[1] - pnum(props, "hmp") / 2 };
			}
			std::array<double, 2> velocity = (event.speed == 0 && event.vid == "lab.electricity")
					? std::array<double, 2>{ 0., 0. }
					: std::array<double, 2>{ std::cos(angle) * event.speed, std::sin(angle) * event.speed };
			projectiles.spawn(event.vid, *position, velocity, owner, event.gravity, event.lifetime, event.impact);
		}
		projectiles.step(dt);
	}

	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native_ = false) override {
		if (retired.count(oid)) {
			return;
		}
		retail_retire(oid);
		Actor *source = host->actor(oid);
		bool hp_death = py::eq(reason, (int64_t)2) || reason == Variant("HITPOINTS") || reason == Variant("hitpoints");
		if (source != nullptr && source->vid == "lab.brambleshield" && hp_death) {
			follow(host, oid);
			Rect r = rect(*source);
			for (int i = 0; i < 10; i++) {
				double angle = host->rng.uniform(0., 2 * PI);
				projectiles.spawn("lab.bramble", { r.x + r.w / 2, r.y + r.h / 2 }, { std::cos(angle) * 78000., std::sin(angle) * 78000. }, oid, 0., 60.,
						"lab.brambled");
			}
		}
		for (int64_t child : std::vector<int64_t>(host->actors.order)) {
			if (child == oid) {
				continue;
			}
			Actor *row = host->actor(child);
			if (row == nullptr) {
				continue;
			}
			bool mine = components.has(child) || units.has(child);
			Variant parent;
			auto cp = component_parent.find(child);
			if (cp != component_parent.end()) {
				parent = cp->second.first;
			}
			if (parent.get_type() == Variant::NIL && mine) {
				parent = parent_of(child);
			}
			Variant lerp_target = dict_or_empty(dict_or_empty(dict_or_empty(row->props.get("move", Variant())).get("lerp", Variant())).get("target", Variant()))
										  .get("objid", Variant());
			bool referenced = lerp_target.get_type() != Variant::NIL && py::eq(lerp_target, oid);
			// game runs: the vine's moving spines (lerped toward its crit spot)
			// go with it, INTERNAL (MEASURED: the recorded vine death); they are
			// no unit or component of this kernel's
			const bool vine_spine = retail_game() && referenced && row->vid == "lab.vspines";
			if (((parent.get_type() != Variant::NIL && py::eq(parent, oid)) || referenced) && (mine || vine_spine)) {
				if ((row->vid == "lab.vflapup" || row->vid == "lab.vflapdown") && retail_game() && source != nullptr) {
					// MEASURED (the recorded vine death, 20261104-155256 visit 3,
					// vine 23): the flaps lose their contact damage, become
					// platforms (TERRAINTYPE 2) and spread apart over 250 ms (the
					// upper to 40 px left / 86.5 px above the crit spot, the lower
					// to 101 px below it); they turn into the dead flaps
					// (lab.dflapup/down) and stay. The spines go (below).
					bool up = row->vid.ends_with("up");
					set_prop(host, child, "damage", (int64_t)0);
					set_prop(host, child, "terraintype", (int64_t)2);
					component_parent.erase(child);
					row->props["move"] = dict({ { "to", dict({ { "xmp", py::round(source->pos[0] - 20480) },
																 { "ymp", py::round(source->pos[1] + (up ? -44288 : 51712)) }, { "dt", (int64_t)250 } }) } });
					host->batch.modify(child, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", row->props["move"]), 0);
					set_prop(host, child, "vid", up ? "lab.dflapup" : "lab.dflapdown");
				} else if (row->vid == "lab.vflapup" || row->vid == "lab.vflapdown") {
					set_prop(host, child, "vid", row->vid.ends_with("up") ? "lab.dflapup" : "lab.dflapdown");
					set_prop(host, child, "damage", (int64_t)0);
					component_parent.erase(child);
					row->props["move"] = dict({ { "to", dict({ { "xmp", py::round(row->pos[0]) }, { "ymp", py::round(row->pos[1]) } }) } });
					host->batch.modify(child, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", row->props["move"]), 0);
					component_deaths.set(child, host->room_time + .924);
				} else {
					retire(child, "INTERNAL");
				}
			}
		}
		units.pop(oid);
		components.pop(oid);
		seekers.pop(oid);
		std::vector<Pending> kept;
		for (auto &e : pending) {
			if (e.owner != oid) {
				kept.push_back(e);
			}
		}
		pending = kept;
		Ownership::retire(oid, reason, native_);
	}

	bool feedback(const Dictionary &event) override {
		if (projectiles.feedback(event) || retail_feedback(event)) {
			return true;
		}
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		Unit *u = units.find(oid);
		return feedback_owned(event, u != nullptr && u->family != "mounted");
	}

	bool expire(int64_t oid) override {
		if (projectiles.expire(oid)) {
			return true;
		}
		if (!owned.count(oid)) {
			return false;
		}
		retire(oid, "LIFETIME");
		return true;
	}

	Dictionary status() override {
		OrderedMap<std::string, int64_t> fams;
		for (int64_t oid : units.order) {
			const std::string &f = units.find(oid)->family;
			int64_t *c = fams.find(f);
			fams.set(f, (c ? *c : 0) + 1);
		}
		Dictionary families_d, counts_d;
		for (auto &k : fams.order) {
			families_d[py::str(k)] = *fams.find(k);
		}
		for (auto &k : counts.order) {
			counts_d[py::str(k)] = *counts.find(k);
		}
		Dictionary out = dict({ { "alive", (int64_t)units.size() }, { "components", (int64_t)components.size() }, { "projectiles", (int64_t)projectiles.shots.size() },
				{ "families", families_d }, { "counts", counts_d },
				{ "policyEvidence", "D fields/actions/sounds; lab_hard seeker FIT capability; species activation/choice/navigation SIM" } });
		retail_status(out);
		return out;
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		own_terrain_ids(terrain, out);
		projectiles.own_terrain_ids(terrain, out);
		for (int64_t oid : units.order) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
		}
		for (int64_t oid : components.order) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
		}
	}
};

// ---------------------------------------------------------------- mechanics

const std::set<std::string> &turrets() {
	static const std::set<std::string> s = { "lab.turretv", "lab.turretvp", "lab.turreth", "lab.turrethp", "lab.turrethceiling", "lab.turrethceilingp" };
	return s;
}
const std::set<std::string> &generators() {
	static const std::set<std::string> s = { "lab.bouldergen", "lab.bulkgen", "lab.bulkgenh", "lab.flowervine", "lab.clingvinebase", "lab.clingvinebaseup",
		"lab.snakegen", "lab.leafemitter" };
	return s;
}
const std::set<std::string> &statics() {
	static const std::set<std::string> s = { "lab.trap", "lab.trapm", "lab.pplate", "lab.switch", "lab.switchopen", "lab.display1", "lab.display2",
		"lab.display3", "lab.blastdoor", "lab.blastdoorup", "lab.bulkhead", "lab.bulkheadh", "lab.bbulkhead", "lab.zombiespawner", "lab.vspines", "lab.bledge" };
	return s;
}

struct MState {
	String vid;
	std::array<double, 2> home{ 0, 0 };
	double next = 0;
	std::optional<int64_t> child, occupied;
	bool occupied_set = false;
	bool pressed = false, rearm = true;
	std::optional<double> expire, trap_at;
	double release = 0, press_at = 0;
	std::vector<int64_t> fired_traps;
};

struct Challenge {
	int64_t sw;
	double pressed, open_at;
	std::string phase;
	int64_t next_row = 0;
	Array spawned;
	bool opened = false;
	double next_deploy = 0;
};

// interactions.can_interact
bool can_interact(const PlayerState *player) {
	if (player == nullptr || !player->alive) {
		return false;
	}
	const Dictionary &raw = player->raw;
	if (py::truthy(raw.get("spectator", Variant())) || raw.get("loaded", true) == Variant(false) || py::truthy(raw.get("interaction_blocked", Variant()))) {
		return false;
	}
	if (raw.get("vid", Variant()) != Variant("assassin") && !py::eq(raw.get("player_type", Variant()), (int64_t)2)) {
		return true;
	}
	if (raw.has("action_type")) {
		Variant a = raw["action_type"];
		return !(a == Variant("FlailSpinAction") || a == Variant("DashAction") || a == Variant("DashDownAction"));
	}
	Dictionary animation = dict_or_empty(raw.get("animprops", Variant()));
	Variant id = animation.has("animid_") ? animation["animid_"] : animation.get("animid", Variant());
	for (int64_t blocked : { 10, 11, 12, 13, 14, 19, 24, 29 }) {
		if (py::eq(id, blocked)) {
			return false;
		}
	}
	return true;
}

class Mechanics : public Ownership, public HasProjectiles {
public:
	Mechanics(ActorSession *p_host, Dictionary p_native) : Ownership(p_host, "_etl_mechanic"), native(std::move(p_native)), projectiles(p_host, "_etl_mechanic_projectile") {
		now = host->room_time;
	}
	Dictionary native;
	OrderedMap<int64_t, MState> states;
	OrderedMap<int64_t, NativeMotion> tracks;
	Projectiles projectiles;
	struct Shot {
		double at;
		int64_t owner;
	};
	std::vector<Shot> pending;
	std::optional<Challenge> challenge;
	double now = 0;
	OrderedMap<std::string, int64_t> counts;
	std::map<int64_t, std::vector<int64_t>> plate_traps;

	Projectiles *shots() override { return &projectiles; }
	void count(const std::string &k) {
		int64_t *c = counts.find(k);
		counts.set(k, (c ? *c : 0) + 1);
	}

#include "fullrun_etl_retail_mechanics.inc"

	void prepare() override {
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			add_actor(oid);
		}
		std::vector<int64_t> traps;
		for (int64_t oid : host->actors.order) {
			if (host->actor(oid)->vid == "lab.trap") {
				traps.push_back(oid);
			}
		}
		for (int64_t oid : host->actors.order) {
			Actor *row = host->actor(oid);
			if (row->vid != "lab.pplate") {
				continue;
			}
			Rect r = rect(*row);
			std::vector<int64_t> matches;
			for (int64_t tid : traps) {
				Actor *t = host->actor(tid);
				if (t->pos[0] == r.x && py::eq(t->props.get("wmp", Variant()), r.w) && std::fabs(t->pos[1] + pnum(t->props, "hmp") - r.y) <= 8192) {
					matches.push_back(tid);
				}
			}
			plate_traps[oid] = matches;
		}
		retail_prepare();
	}

	bool add_actor(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row == nullptr || row->tagged("_etl_enemy") || retired.count(oid)) {
			return false;
		}
		if (owned.count(oid)) {
			return true;
		}
		std::string vid = py::utf8(row->vid);
		if (!turrets().count(vid) && !generators().count(vid) && !statics().count(vid)) {
			return false;
		}
		own(oid);
		MState s;
		s.vid = row->vid;
		s.home = { row->pos[0], row->pos[1] };
		s.next = now + .8;
		states.set(oid, s);
		Dictionary movement = dict_or_empty(row->props.get("move", Variant()));
		if (!movement.is_empty() && !py::truthy(movement.get("relativeto", Variant()))) {
			NativeMotion track({ row->pos[0], row->pos[1] });
			track.set(movement, now);
			tracks.set(oid, track);
		}
		return true;
	}

	void set_move(int64_t oid, const Dictionary &movement) {
		Actor *row = host->actor(oid);
		NativeMotion *track = tracks.find(oid);
		if (track == nullptr) {
			track = &tracks.set(oid, NativeMotion({ row->pos[0], row->pos[1] }));
		}
		double clock = (double)host->wire_end_ms / 1000.;
		track->set(movement, clock);
		row->props["move"] = py::deepcopy(movement);
		int64_t offset = host->in_step ? host->slice_ms : 0;
		host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", movement), offset);
	}

	void attack(int64_t oid, int64_t anim, int64_t duration) {
		String vid = host->actor(oid)->vid;
		presentation_of(host)->attack(oid, vid, anim, duration, now);
	}

	bool interact(int64_t oid, const PlayerState *player) override {
		if (player != nullptr && !can_interact(player)) {
			return false;
		}
		MState *state = states.find(oid);
		Actor *row = host->actor(oid);
		if (state == nullptr || row == nullptr || row->vid != "lab.switch" || challenge) {
			return false;
		}
		now = host->room_time;
		set_prop(host, oid, "interact", (int64_t)0);
		Challenge c;
		c.sw = oid;
		c.pressed = now;
		c.open_at = now + .2;
		c.phase = "switch-delay";
		challenge = c;
		// EtlActorSession.unlock('bulkhead_switch')
		Dictionary metadata = host->recipe.get("metadata", Dictionary());
		String key = "bulkhead_switch";
		if (py::truthy(metadata.get("encounter_key", Variant()))) {
			key = "encounter:" + py::to_str(metadata.get("encounter_kind", Variant()));
		}
		host->unlock(key);
		return true;
	}

	void open_challenge() {
		Challenge &c = *challenge;
		set_prop(host, c.sw, "vid", "lab.switchopen");
		for (int64_t key : std::vector<int64_t>(host->actors.order)) {
			Actor *row = host->actor(key);
			if (row->vid == "lab.blastdoor" || row->vid == "lab.blastdoorup") {
				double x = row->pos[0], y = row->pos[1];
				double dy = row->vid.ends_with("up") ? -81920 : 81920;
				set_move(key, dict({ { "to", dict({ { "xmp", py::round(x) }, { "ymp", py::round(y + dy) }, { "dt", (int64_t)3000 } }) } }));
				presentation_of(host)->sound(key, "lab.bdooropen", "f:" + repr(now));
			} else if (row->vid == "lab.display1" || row->vid == "lab.display2") {
				set_prop(host, key, "vid", row->vid == "lab.display1" ? "lab.display2" : "lab.display3");
			}
		}
		if (retail_challenge()) {
			c.phase = "barricade";
			return;
		}
		c.phase = "deploying";
		c.next_deploy = now + .650;
	}

	void step_challenge() {
		if (!challenge) {
			return;
		}
		Challenge &c = *challenge;
		if (c.phase == "switch-delay" && now + 1e-9 >= c.open_at) {
			open_challenge();
		}
		if (c.phase == "deploying" && now + 1e-9 >= c.next_deploy) {
			Dictionary metadata = host->recipe.get("metadata", Dictionary());
			Variant role = metadata.has("source_role") ? metadata["source_role"] : host->recipe.get("role", "bulkhead_1");
			Dictionary spawns = native["challenge_spawns"];
			Array source = spawns.has(role) ? (Array)spawns[role] : (Array)spawns["bulkhead_1"];
			std::set<double> ys_set;
			for (int64_t i = 0; i < source.size(); i++) {
				ys_set.insert(num(((Array)((Dictionary)source[i])["position"])[1]));
			}
			std::vector<double> ys(ys_set.begin(), ys_set.end());
			if (c.next_row < (int64_t)ys.size()) {
				double y = ys[(size_t)c.next_row];
				for (int64_t i = 0; i < source.size(); i++) {
					Dictionary item = source[i];
					Array position = item["position"];
					if (num(position[1]) != y) {
						continue;
					}
					Dictionary props = py::deepcopy(item["props"]);
					String vid = props["vid"];
					props.erase("vid");
					int64_t child = host->create(vid, num(position[0]), num(position[1]), c.sw, props);
					add_actor(child);
					set_prop(host, child, "facing", item["facing"]);
					attack(child, 3, 594);
					if ((String)item["vid_after"] != vid) {
						set_prop(host, child, "vid", item["vid_after"]);
					}
					if (py::truthy(item.get("deploy_move", Variant()))) {
						set_move(child, item["deploy_move"]);
					}
					states.find(child)->next = now + 1.070;
					c.spawned.push_back(child);
				}
				c.next_row += 1;
				c.next_deploy += .175;
			}
			if (c.next_row >= (int64_t)ys.size()) {
				c.phase = "active";
			}
		}
		c.opened = now + 1e-9 >= c.open_at + 3.;
	}

	void plate(int64_t oid, MState &state) {
		Actor *row = host->actor(oid);
		Rect r = rect(*row);
		bool down = false;
		for (const PlayerState *p : players(host)) {
			auto c = center(p);
			double ph = (double)p->hmp, pw = (double)p->wmp;
			if (c[0] + pw / 2 > r.x && c[0] - pw / 2 < r.x + r.w && std::fabs(c[1] + ph / 2 - r.y) <= 4096) {
				down = true;
			}
		}
		if (!down) {
			state.rearm = true;
		}
		if (down && state.rearm && !state.pressed) {
			state.pressed = true;
			state.rearm = false;
			state.release = now + .576;
			state.trap_at = now + .051;
			state.fired_traps.clear();
			state.press_at = now;
			set_move(oid, dict({ { "to", dict({ { "xmp", state.home[0] }, { "ymp", state.home[1] + 2048 }, { "dt", (int64_t)100 } }) } }));
			presentation_of(host)->sound(oid, "lab.pplatetrigger", "f:" + repr(now));
		}
		if (state.trap_at && now + 1e-9 >= *state.trap_at) {
			for (int64_t trap : plate_traps[oid]) {
				if (host->actor(trap) != nullptr) {
					attack(trap, 1, 1980);
					state.fired_traps.push_back(trap);
				}
			}
			state.trap_at.reset();
		}
		if (state.pressed && now + 1e-9 >= state.release) {
			set_move(oid, dict({ { "to", dict({ { "xmp", state.home[0] }, { "ymp", state.home[1] }, { "dt", (int64_t)100 } }) } }));
			int64_t offset = host->in_step ? host->slice_ms : 0;
			for (int64_t trap : state.fired_traps) {
				Actor *current = host->actor(trap);
				if (current == nullptr || current->vid != "lab.trap") {
					continue;
				}
				presentation_of(host)->sound(trap, "lab.trap", "(plate-return," + std::to_string(oid) + "," + repr(state.press_at) + ")", offset);
			}
			state.fired_traps.clear();
			state.pressed = false;
		}
	}

	void turret(int64_t oid, MState &state) {
		Actor *row = host->actor(oid);
		Rect r = rect(*row);
		std::array<double, 2> c{ r.x + r.w / 2, r.y + r.h / 2 };
		const PlayerState *target = nearest(host, c);
		if (target == nullptr || now < state.next || dist(center(target), c) > 1000 * 256) {
			return;
		}
		attack(oid, 1, 990);
		pending.push_back({ now + .792, oid });
		state.next = now + 3.0;
	}

	int64_t new_enemy(const String &vid, std::array<double, 2> position, int64_t owner) {
		int64_t child = host->create(vid, position[0], position[1], owner);
		host->enemies->add_actor(child);
		return child;
	}

	void generator(int64_t oid, MState &state) {
		if (retail && (state.vid == "lab.bulkgen" || state.vid == "lab.bulkgenh")) {
			return; // game runs: trigger-fired barricades (retail_step)
		}
		if (retail && state.vid == "lab.bouldergen") {
			retail_bouldergen(oid); // game runs: the retail falling blocks
			return;
		}
		Actor *row = host->actor(oid);
		String vid = state.vid;
		Rect r = rect(*row);
		std::array<double, 2> point{ r.x + r.w / 2, r.y + r.h / 2 };
		const PlayerState *target = nearest(host, point);
		if (target == nullptr || dist(center(target), point) > 1000 * 256 || now < state.next) {
			return;
		}
		if (state.child && host->actor(*state.child) != nullptr) {
			return;
		}
		if (vid == "lab.flowervine" || vid == "lab.clingvinebase" || vid == "lab.clingvinebaseup" || vid == "lab.snakegen") {
			String species = vid == "lab.flowervine" ? "lab.flowerdropper" : vid == "lab.clingvinebase" ? "lab.clingvinedown"
					: vid == "lab.clingvinebaseup" ? "lab.clingvineup"
												 : "lab.plantsnake";
			Dictionary props = pack_props(host, species, &error);
			double cw = pnum(props, "wmp"), ch = pnum(props, "hmp");
			std::array<double, 2> position;
			if (vid == "lab.flowervine") {
				position = { r.x + r.w / 2 - cw / 2, r.y - ch / 2 };
			} else if (vid == "lab.snakegen") {
				position = { r.x, r.y };
			} else {
				position = { r.x + r.w / 2 - cw / 2, vid == "lab.clingvinebase" ? r.y + r.h : r.y - ch };
			}
			if (state.occupied && host->actor(*state.occupied) != nullptr) {
				return;
			}
			if (state.occupied) {
				state.occupied.reset();
				state.next = now + 8.;
				return;
			}
			std::optional<int64_t> match;
			for (int64_t key : host->actors.order) {
				Actor *q = host->actor(key);
				if (q->vid == species && q->pos[0] == position[0] && q->pos[1] == position[1]) {
					match = match ? std::min(*match, key) : key;
				}
			}
			if (match) {
				state.occupied = match;
				return;
			}
			int64_t child = new_enemy(species, position, oid);
			state.child = child;
			if (species.begins_with("lab.clingvine")) {
				attack(child, 2, 1848);
			} else if (species == "lab.plantsnake") {
				attack(child, 2, 1056);
			} else {
				attack(child, 1, 660);
			}
			state.next = now + 8.;
		} else if (vid == "lab.leafemitter") {
			auto p = center(target);
			double angle = std::atan2(p[1] - point[1], p[0] - point[0]);
			projectiles.spawn("lab.leaf", point, { std::cos(angle) * 80000, std::sin(angle) * 80000 }, oid, 0., 13.5);
			state.next = now + 2.5;
		} else if (vid == "lab.bouldergen") {
			state.child = projectiles.spawn("lab.boulders", { r.x + r.w / 2 - 16384, r.y + r.h }, { 0., 0. }, oid, 340000., 12.);
			presentation_of(host)->sound(oid, "lab.bulkheaddown", "f:" + repr(now));
			state.next = now + 5.;
		} else if (vid == "lab.bulkgen" || vid == "lab.bulkgenh") {
			bool h = vid.ends_with("h");
			String species = h ? "lab.bulkheadh" : "lab.bulkhead";
			Dictionary props = pack_props(host, species, &error);
			double cw = num(props["wmp"]), ch = num(props["hmp"]);
			std::array<double, 2> position = h ? std::array<double, 2>{ r.x + r.w, r.y + r.h / 2 - ch / 2 } : std::array<double, 2>{ r.x + r.w / 2 - cw / 2, r.y + r.h };
			bool overlaps = false;
			for (int64_t key : host->actors.order) {
				if (key == oid) {
					continue;
				}
				Actor *q = host->actor(key);
				if (py::eq(q->props.get("terraintype", Variant()), (int64_t)1) && q->pos[0] < position[0] + cw && q->pos[0] + pnum(q->props, "wmp") > position[0] &&
						q->pos[1] < position[1] + ch && q->pos[1] + pnum(q->props, "hmp") > position[1]) {
					overlaps = true;
					break;
				}
			}
			if (!overlaps) {
				int64_t child = host->create(species, position[0], position[1], oid);
				add_actor(child);
				states.find(child)->expire = now + 8.;
				state.child = child;
				attack(child, 1, 462);
				presentation_of(host)->sound(child, "lab.bulkhead", "f:" + repr(now));
				String turret_vid = h ? "lab.turreth" : "lab.turretv";
				Dictionary turret_props = pack_props(host, turret_vid, &error);
				std::array<double, 2> origin = vid == "lab.bulkgenh" ? std::array<double, 2>{ host->actor(child)->pos[0], host->actor(child)->pos[1] } : position;
				int64_t gun = host->create(turret_vid, origin[0], origin[1], child, turret_props);
				add_actor(gun);
				states.find(gun)->expire = now + 8.;
				if (vid == "lab.bulkgenh" && cw == 26624 && ch == 32768 && pnum(turret_props, "wmp", -1) == 24576 && pnum(turret_props, "hmp", -1) == 8192) {
					set_prop(host, gun, "facing", (int64_t)270);
					attack(gun, 3, 594);
					Actor *g = host->actor(gun);
					set_move(gun, dict({ { "to", dict({ { "xmp", py::round(g->pos[0]) }, { "ymp", py::round(g->pos[1]) - 8192 }, { "dt", (int64_t)500 } }) } }));
				}
			}
			state.next = now + 10.;
		}
	}

	void step(double dt) override {
		now = host->room_time;
		step_challenge();
		retail_step();
		for (int64_t oid : std::vector<int64_t>(states.order)) {
			MState *state = states.find(oid);
			if (state == nullptr) {
				continue;
			}
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				states.pop(oid);
				continue;
			}
			if (state->expire && now + 1e-9 >= *state->expire) {
				retire(oid, "LIFETIME");
				continue;
			}
			std::string vid = py::utf8(row->vid);
			if (turrets().count(vid)) {
				turret(oid, *state);
			} else if (state->vid == "lab.pplate") {
				plate(oid, *state);
			} else if (generators().count(py::utf8(state->vid))) {
				generator(oid, *state);
			}
		}
		for (int64_t oid : std::vector<int64_t>(tracks.order)) {
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				tracks.pop(oid);
				continue;
			}
			auto position = tracks.find(oid)->position((double)host->wire_end_ms / 1000.);
			if ((row->pos[0] != position[0] || row->pos[1] != position[1]) && is_terrain(*row)) {
				geometry_changed(host);
			}
			row->pos[0] = position[0];
			row->pos[1] = position[1];
			row->pos_int[0] = row->pos_int[1] = false;
		}
		for (int64_t oid : std::set<int64_t>(owned)) {
			if (host->actor(oid) != nullptr) {
				follow(host, oid);
			}
		}
		std::vector<Shot> list = pending;
		for (const Shot &event : list) {
			if (event.at > now + 1e-9) {
				continue;
			}
			for (size_t i = 0; i < pending.size(); i++) {
				if (pending[i].at == event.at && pending[i].owner == event.owner) {
					pending.erase(pending.begin() + (std::ptrdiff_t)i);
					break;
				}
			}
			Actor *row = host->actor(event.owner);
			if (row == nullptr) {
				continue;
			}
			Rect r = rect(*row);
			String vid = row->vid;
			double facing = pnum(row->props, "facing");
			double angle;
			if (vid.begins_with("lab.turretv")) {
				angle = facing == 180 ? 180 : 0;
			} else {
				angle = (vid.contains("ceiling") || facing == 180) ? 90 : 270;
			}
			String shot = vid.ends_with("p") ? "lab.thumperp" : "lab.thumper";
			double speed = shot.ends_with("p") ? 29500. : 39215.686;
			std::array<double, 2> origin{ r.x + r.w / 2, r.y + r.h / 2 };
			double rad = angle * (PI / 180.0);
			auto position = projectile_top_left(*row, pack_props(host, shot, &error));
			projectiles.spawn(shot, position ? *position : origin, { std::cos(rad) * speed, std::sin(rad) * speed }, event.owner, 0., 8.);
		}
		projectiles.step(dt);
	}

	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native_ = false) override {
		MState state;
		bool had = states.pop(oid, &state);
		tracks.pop(oid);
		std::vector<Shot> kept;
		for (auto &e : pending) {
			if (e.owner != oid) {
				kept.push_back(e);
			}
		}
		pending = kept;
		if (had && state.child && host->actor(*state.child) != nullptr) {
			int64_t child = *state.child;
			if (host->actor(child)->tagged("_etl_enemy")) {
				static_cast<Ownership *>(dynamic_cast<Ownership *>(host->enemies.get()))->retire(child, "INTERNAL");
			}
		}
		for (int64_t child : std::vector<int64_t>(host->actors.order)) {
			Actor *row = host->actor(child);
			if (row != nullptr && row->has_creator && row->creator == oid && states.has(child)) {
				retire(child, "INTERNAL");
			}
		}
		Ownership::retire(oid, reason, native_);
	}

	bool feedback(const Dictionary &event) override {
		if (projectiles.feedback(event) || retail_feedback(event)) {
			return true;
		}
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		Actor *row = host->actor(oid);
		bool drop = row != nullptr && turrets().count(py::utf8(row->vid)) && row->hp.get_type() != Variant::NIL && num(row->hp) > 1 &&
				py::eq(row->props.get("removetype", Variant()), (int64_t)1);
		return feedback_owned(event, drop);
	}

	bool expire(int64_t oid) override {
		if (projectiles.expire(oid)) {
			return true;
		}
		if (!owned.count(oid)) {
			return false;
		}
		retire(oid, "LIFETIME");
		return true;
	}

	Dictionary status() override {
		OrderedMap<std::string, int64_t> inventory;
		for (int64_t oid : states.order) {
			std::string v = py::utf8(states.find(oid)->vid);
			int64_t *c = inventory.find(v);
			inventory.set(v, (c ? *c : 0) + 1);
		}
		Dictionary inv, counts_d;
		for (auto &k : inventory.order) {
			inv[py::str(k)] = *inventory.find(k);
		}
		for (auto &k : counts.order) {
			counts_d[py::str(k)] = *counts.find(k); // only the game's retail mechanics count
		}
		Variant ch;
		if (challenge) {
			ch = dict({ { "switch", challenge->sw }, { "pressed", challenge->pressed }, { "open_at", challenge->open_at }, { "phase", py::str(challenge->phase) },
					{ "next_row", challenge->next_row }, { "spawned", challenge->spawned.duplicate() }, { "opened", challenge->opened } });
			if (challenge->phase != "switch-delay") {
				((Dictionary)ch)["next_deploy"] = challenge->next_deploy;
			}
		}
		Array unresolved;
		unresolved.push_back("lab.zombiespawner: no child observed in this run; preserved static, no invented pogo wave");
		Dictionary out = dict({ { "objects", (int64_t)states.size() }, { "projectiles", (int64_t)projectiles.shots.size() }, { "inventory", inv }, { "challenge", ch },
				{ "counts", counts_d }, { "policyEvidence", "D plate/doors/deployment/animation/projectile fields; trigger/generator/cadence SIM" },
				{ "unresolved", unresolved } });
		retail_status(out);
		return out;
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		own_terrain_ids(terrain, out);
		projectiles.own_terrain_ids(terrain, out);
		for (int64_t oid : states.order) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
		}
		for (int64_t oid : tracks.order) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
		}
		for (auto &[plate, traps] : plate_traps) {
			if (terrain.count(plate)) {
				out.insert(plate);
			}
			for (int64_t t : traps) {
				if (terrain.count(t)) {
					out.insert(t);
				}
			}
		}
	}
};

} // namespace

std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error) {
	Dictionary native = py::deepcopy(pack->archive->json("localserver/maps/etl_run/native_profiles.json"));
	auto session = std::make_unique<ActorSession>(server, instance, bridge, pack, "etl_run",
			[native](ActorSession *host) { return std::make_unique<Enemies>(host, native); },
			[native](ActorSession *host) { return std::make_unique<Mechanics>(host, native); },
			[](ActorSession *host) { return std::make_unique<EtlPresentation>(host); });
	if (!session->error.empty()) {
		*error = session->error;
	}
	for (Controller *c : { session->enemies.get(), session->mechanics.get() }) {
		Ownership *o = dynamic_cast<Ownership *>(c);
		if (o != nullptr && !o->error.empty() && error->empty()) {
			*error = o->error;
		}
	}
	return session;
}

} // namespace etl
} // namespace fullrun
