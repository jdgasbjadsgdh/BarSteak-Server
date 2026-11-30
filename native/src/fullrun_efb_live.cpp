// The Elite Frozen Blight's exploration rooms, in C++
// (research/docs/FULL_RUN_NATIVE_PORT.md): localserver/maps/efb_run/
// abilities.py, physics.py, mites.py (with the IceBossController creature
// methods it borrows from ice_boss/controller.py), enemies.py, mechanics.py,
// presentation.py, and etl_motion.Terrain / lab_hard.arena.swept_hit.
// Arithmetic follows the Python's own order, in doubles (its ints stay
// exact), so every reply is the worker's.

#include "fullrun_efb_live.h"

#include "fullrun_gen.h"
#include "fullrun_snapshot.h"
#include "fullrun_trap_triggers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

using namespace godot;

namespace fullrun {
namespace efb {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();

double num(const Variant &v) { return gen::num(v); }

// ---------------------------------------------------------------- geometry

struct Bounds {
	double x, y, w, h;
};

struct Pt {
	double x, y;
};

// physics.polygon: its vertices into `v`, their count (0: no such shape).
// A fixed array, not a vector: swept_shape runs for every terrain row in
// every sweep (MEASURED 2026-11-11, SC lag session: in a Cathedral vermin
// room over a quarter of the kernel step, half of it these allocations).
size_t polygon(const Bounds &b, int64_t shape, Pt (&v)[4]) {
	double x = b.x, y = b.y, w = b.w, h = b.h;
	switch (shape) {
		case 0: v[0] = { x, y }; v[1] = { x + w, y }; v[2] = { x + w, y + h }; v[3] = { x, y + h }; return 4;
		case 1: v[0] = { x, y + h }; v[1] = { x + w, y }; v[2] = { x + w, y + h }; return 3;
		case 2: v[0] = { x, y }; v[1] = { x + w, y + h }; v[2] = { x, y + h }; return 3;
		case 3: v[0] = { x, y }; v[1] = { x + w, y }; v[2] = { x, y + h }; return 3;
		case 4: v[0] = { x, y }; v[1] = { x + w, y }; v[2] = { x + w, y + h }; return 3;
		default: return 0;
	}
}

// Python's min/max over a list: the first extreme
double list_min(const double *v, size_t n) {
	double m = v[0];
	for (size_t i = 1; i < n; i++) {
		if (v[i] < m) {
			m = v[i];
		}
	}
	return m;
}
double list_max(const double *v, size_t n) {
	double m = v[0];
	for (size_t i = 1; i < n; i++) {
		if (v[i] > m) {
			m = v[i];
		}
	}
	return m;
}
// max(a, b) / min(a, b): the first when equal
double pmax(double a, double b) { return b > a ? b : a; }
double pmin(double a, double b) { return b < a ? b : a; }

// physics.swept_shape
std::optional<double> swept_shape(const Bounds &bounds, int64_t shape, Pt start, Pt end, double w, double h,
		bool penetrating = false, double tolerance = 0.) {
	Pt vertices[4];
	size_t count = polygon(bounds, shape, vertices);
	Pt axes[6] = { { 1., 0. }, { 0., 1. } };
	size_t naxes = 2;
	for (size_t i = 0; i < count; i++) {
		Pt a = vertices[i], b = vertices[(i + 1) % count];
		axes[naxes++] = { -(b.y - a.y), b.x - a.x };
	}
	double lo = 0., hi = 1.;
	for (size_t k = 0; k < naxes; k++) {
		double nx = axes[k].x, ny = axes[k].y;
		if (nx == ny && ny == 0) {
			continue;
		}
		double values[4];
		for (size_t i = 0; i < count; i++) {
			values[i] = vertices[i].x * nx + vertices[i].y * ny;
		}
		double offsets[4] = { 0., w * nx, h * ny, w * nx + h * ny };
		double lower = list_min(values, count) - list_max(offsets, 4);
		double upper = list_max(values, count) - list_min(offsets, 4);
		double margin = penetrating ? tolerance * py::hypot(nx, ny) : 0.;
		lower += margin;
		upper -= margin;
		if (lower >= upper) {
			return std::nullopt;
		}
		double origin = start.x * nx + start.y * ny;
		double delta = (end.x - start.x) * nx + (end.y - start.y) * ny;
		if (std::fabs(delta) < 1e-12) {
			if (origin < lower || origin > upper || (penetrating && (origin <= lower || origin >= upper))) {
				return std::nullopt;
			}
		} else {
			double a = (lower - origin) / delta, b = (upper - origin) / delta;
			lo = pmax(lo, pmin(a, b));
			hi = pmin(hi, pmax(a, b));
			if (lo > hi || (penetrating && lo >= hi)) {
				return std::nullopt;
			}
		}
	}
	if (penetrating && (hi <= 0. || lo >= 1.)) {
		return std::nullopt;
	}
	return lo;
}

// physics.surface
std::optional<double> surface(const Bounds &b, int64_t shape, double x, double width, bool upper = true) {
	double left = pmax(x, b.x), right = pmin(x + width, b.x + b.w);
	if (left >= right || b.w <= 0 || b.h <= 0) {
		return std::nullopt;
	}
	if (upper) {
		if (shape == 1) {
			return b.y + b.h * (1 - (right - b.x) / b.w);
		}
		if (shape == 2) {
			return b.y + b.h * (left - b.x) / b.w;
		}
		return b.y;
	}
	if (shape == 3) {
		return b.y + b.h * (1 - (left - b.x) / b.w);
	}
	if (shape == 4) {
		return b.y + b.h * (right - b.x) / b.w;
	}
	return b.y + b.h;
}

// lab_hard/arena.swept_hit
std::optional<double> swept_hit(double x, double y, double tx, double ty, double r0, double r1, double r2, double r3) {
	double lo = 0.0, hi = 1.0;
	double axes[2][4] = { { x, tx - x, r0, r2 }, { y, ty - y, r1, r3 } };
	for (auto &a : axes) {
		double origin = a[0], delta = a[1], lower = a[2], upper = a[3];
		if (std::fabs(delta) < 1e-12) {
			if (origin < lower || origin > upper) {
				return std::nullopt;
			}
			continue;
		}
		double p = (lower - origin) / delta, q = (upper - origin) / delta;
		lo = pmax(lo, pmin(p, q));
		hi = pmin(hi, pmax(p, q));
		if (lo > hi) {
			return std::nullopt;
		}
	}
	if (0.0 <= lo && lo <= 1.0) {
		return lo;
	}
	return std::nullopt;
}

struct Triangle {
	int64_t oid;
	Bounds bounds;
	int64_t shape;
	int64_t kind;
};

// a terrain body (etl_motion / physics dicts)
struct Body {
	double x = 0, y = 0, w = 0, h = 0, vy = 0;
	bool grounded = false;
	bool has_support = false;
	int64_t support = 0;
	bool blocked = false;
};

// physics.resolve_triangles
void resolve_triangles(Body &body, const Body &previous, const std::vector<Triangle> &triangles, bool platforms, double tolerance) {
	double x = previous.x, y = previous.y, w = body.w, h = body.h, nx = body.x, ny = body.y;
	bool descending = previous.vy >= 0 && body.vy >= 0;
	std::vector<std::pair<double, int64_t>> floors;
	std::vector<double> ceilings;
	for (const Triangle &t : triangles) {
		if (t.kind == 2 && !platforms) {
			continue;
		}
		auto top = surface(t.bounds, t.shape, nx, w);
		if (!top) {
			continue;
		}
		auto oldtop = surface(t.bounds, t.shape, x, w);
		bool contact = oldtop && std::fabs(y + h - *oldtop) <= tolerance;
		bool crossing = y + h <= (oldtop ? *oldtop : *top) + tolerance && ny + h >= *top - tolerance;
		if (descending && (contact || crossing)) {
			floors.push_back({ *top, t.oid });
		}
		if (t.kind == 1 && previous.vy < 0) {
			auto bottom = surface(t.bounds, t.shape, nx, w, false);
			auto oldbottom = surface(t.bounds, t.shape, x, w, false);
			if (y >= (oldbottom ? *oldbottom : *bottom) - tolerance && ny <= *bottom) {
				ceilings.push_back(*bottom);
			}
		}
	}
	if (!floors.empty()) {
		auto best = floors[0];
		for (auto &f : floors) {
			if (f < best) {
				best = f;
			}
		}
		if (!body.grounded || best.first <= ny + h + tolerance) {
			ny = best.first - h;
			body.vy = 0.;
			body.grounded = true;
			body.has_support = true;
			body.support = best.second;
		}
	} else if (!ceilings.empty()) {
		ny = list_max(ceilings.data(), ceilings.size());
		body.vy = 0.;
		body.grounded = false;
		body.has_support = false;
	}
	bool any = false;
	std::pair<double, int64_t> hit;
	for (const Triangle &t : triangles) {
		if (t.kind != 1) {
			continue;
		}
		auto at = swept_shape(t.bounds, t.shape, { x, y }, { nx, ny }, w, h, true, tolerance);
		if (at) {
			std::pair<double, int64_t> candidate{ *at, t.oid };
			if (!any || candidate < hit) {
				hit = candidate;
			}
			any = true;
		}
	}
	if (any) {
		double t = pmax(0., hit.first - 1e-10);
		double tx = x + (nx - x) * t, ty = y + (ny - y) * t;
		if (std::fabs(ty - ny) > tolerance) {
			body.grounded = false;
			body.has_support = false;
		}
		body.blocked = body.blocked || std::fabs(tx - nx) > tolerance;
		nx = tx;
		ny = ty;
	}
	body.x = nx;
	body.y = ny;
}

// physics.TriangleTerrain over etl_motion.Terrain
class Terrain {
public:
	struct Surface {
		int64_t oid;
		Bounds r;
		int64_t kind;
	};
	std::vector<Surface> surfaces;
	std::vector<Triangle> triangles;

	// rows: (oid, props with xmp/ymp at the actor's position)
	void add(int64_t oid, const Dictionary &p, double x, double y) {
		int64_t shape = py::to_int(p.get("shapetype", (int64_t)0));
		int64_t kind = py::truthy(p.get("terraintype", Variant())) ? py::to_int(p["terraintype"]) : 0;
		Bounds b{ x, y, num(p.get("wmp", (int64_t)0)), num(p.get("hmp", (int64_t)0)) };
		if (shape && (kind == 1 || kind == 2)) {
			triangles.push_back({ oid, b, shape, kind });
		} else if (kind == 1 || kind == 2) {
			surfaces.push_back({ oid, b, kind });
		}
	}

	std::optional<int64_t> support(double x, double y, double w, double h) const {
		for (const Surface &s : surfaces) {
			if (std::fabs(y + h - s.r.y) < 2 && x < s.r.x + s.r.w && x + w > s.r.x) {
				return s.oid;
			}
		}
		for (const Triangle &t : triangles) {
			auto top = surface(t.bounds, t.shape, x, w);
			if (top && std::fabs(y + h - *top) <= 1) {
				return t.oid;
			}
		}
		return std::nullopt;
	}

	void rect_step(Body &body, double dt, double vx, double gravity, double terminal) const {
		double x = body.x, y = body.y, w = body.w, h = body.h;
		double oldvy = body.vy;
		if (body.grounded && !support(x, y, w, h)) {
			body.grounded = false;
		}
		bool grounded = body.grounded;
		double tx = x + vx * dt;
		bool blocked = false;
		for (const Surface &s : surfaces) {
			double sx = s.r.x, sy = s.r.y, sw = s.r.w, sh = s.r.h;
			if (s.kind != 1 || y >= sy + sh || y + h <= sy) {
				continue;
			}
			if (vx > 0 && x + w <= sx && tx + w > sx) {
				tx = sx - w;
				blocked = true;
			} else if (vx < 0 && x >= sx + sw && tx < sx + sw) {
				tx = sx + sw;
				blocked = true;
			}
		}
		if (grounded && support(tx, y, w, h)) {
			body.x = tx;
			body.vy = 0.;
			body.grounded = true;
			body.blocked = blocked;
			return;
		}
		double accelerated = pmin(dt, pmax(0., (terminal - oldvy) / gravity));
		double ty = y + oldvy * accelerated + .5 * gravity * (accelerated * accelerated) + terminal * (dt - accelerated);
		double vy = pmin(terminal, oldvy + gravity * dt);
		bool has_floor = false, has_ceil = false;
		int64_t floor_oid = 0;
		double floor_y = 0, ceil = 0;
		for (const Surface &s : surfaces) {
			double sx = s.r.x, sy = s.r.y, sw = s.r.w, sh = s.r.h;
			if (ty + h >= sy && y + h <= sy + 1 && ty > y) {
				double f = pmax(0., pmin(1., (sy - y - h) / (ty - y)));
				double cx = x + (tx - x) * f;
				if (cx < sx + sw && cx + w > sx && (!has_floor || sy < floor_y)) {
					has_floor = true;
					floor_oid = s.oid;
					floor_y = sy;
				}
			}
			if (s.kind == 1 && ty < sy + sh && sy + sh <= y && ty < y) {
				double f = pmax(0., pmin(1., (sy + sh - y) / (ty - y)));
				double cx = x + (tx - x) * f;
				if (cx < sx + sw && cx + w > sx && (!has_ceil || sy + sh > ceil)) {
					has_ceil = true;
					ceil = sy + sh;
				}
			}
		}
		if (has_floor) {
			ty = floor_y - h;
			vy = 0.;
		} else if (has_ceil) {
			ty = ceil;
			vy = 0.;
		}
		body.x = tx;
		body.y = ty;
		body.vy = vy;
		body.grounded = has_floor;
		body.has_support = has_floor;
		body.support = floor_oid;
		body.blocked = blocked;
	}

	void step(Body &body, double dt, double vx, double gravity, double terminal = 160000.) const {
		if (triangles.empty()) {
			rect_step(body, dt, vx, gravity, terminal);
			return;
		}
		Body previous = body;
		rect_step(body, dt, vx, gravity, terminal);
		resolve_triangles(body, previous, triangles, true, 1.);
	}
};

// ---------------------------------------------------------------- tokens

std::string repr(double x) { return py::float_repr(x); }
std::string repr(int64_t x) { return std::to_string(x); }
std::string tuple(const std::string &a, const std::string &b) { return "(" + a + ", " + b + ")"; }

} // namespace

// ---------------------------------------------------------------- abilities

class EfbSession;

// abilities.rect
static Bounds rect(const Actor &row) { return { row.pos[0], row.pos[1], row.w(), row.h() }; }

// abilities.players
static std::vector<const PlayerState *> live_players(ActorSession *host) {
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

static double dist(double ax, double ay, double bx, double by) { return py::hypot(ax - bx, ay - by); }

// abilities.nearest
static const PlayerState *nearest(ActorSession *host, double px, double py_) {
	const PlayerState *best = nullptr;
	double best_d = 0;
	for (const PlayerState *p : live_players(host)) {
		double d = dist((double)p->cx(), (double)p->cy(), px, py_);
		if (best == nullptr || d < best_d) {
			best = p;
			best_d = d;
		}
	}
	return best;
}

static void changed(ActorSession *host) { host->geometry_epoch += 1; }

static bool is_terrain(const Actor &row, bool platforms = true) {
	Variant kind = row.props.get("terraintype", Variant());
	return py::eq(kind, (int64_t)1) || (platforms && py::eq(kind, (int64_t)2));
}

// abilities.solids
static const std::vector<ActorSession::Solid> &solids(ActorSession *host) {
	auto &c = host->solids_cache;
	if (!c.valid || c.time != host->room_time || c.count != host->actors.size() || c.next_id != host->next_id ||
			c.epoch != host->geometry_epoch) {
		c.valid = true;
		c.time = host->room_time;
		c.count = host->actors.size();
		c.next_id = host->next_id;
		c.epoch = host->geometry_epoch;
		c.rows.clear();
		for (int64_t oid : host->actors.order) {
			const Actor &row = *host->actors.find(oid);
			if (!row.dead && py::eq(row.props.get("terraintype", Variant()), (int64_t)1)) {
				c.rows.push_back({ oid, row.pos[0], row.pos[1], row.w(), row.h() });
			}
		}
	}
	return c.rows;
}

// abilities.swept: (t, oid) of the first hit
static std::optional<std::pair<double, int64_t>> swept(ActorSession *host, Pt start, Pt end, double w, double h,
		std::initializer_list<int64_t> ignore) {
	std::optional<std::pair<double, int64_t>> best;
	for (const auto &s : solids(host)) {
		if (std::find(ignore.begin(), ignore.end(), s.oid) != ignore.end()) {
			continue;
		}
		auto t = swept_hit(start.x, start.y, end.x, end.y, s.x - w, s.y - h, s.x + s.w, s.y + s.h);
		Actor *row = host->actor(s.oid);
		int64_t shape = row != nullptr ? py::to_int(row->props.get("shapetype", (int64_t)0)) : 0;
		if (t && shape) {
			t = swept_shape({ s.x, s.y, s.w, s.h }, shape, start, end, w, h);
		}
		if (t) {
			std::pair<double, int64_t> candidate{ *t, s.oid };
			if (!best || candidate < *best) {
				best = candidate;
			}
		}
	}
	return best;
}

// abilities.prop
static void prop(ActorSession *host, int64_t oid, const String &name, const Variant &value) {
	Actor *row = host->actor(oid);
	String lower = name.to_lower();
	if (row == nullptr || py::eq(row->props.get(lower, Variant()), value)) {
		return;
	}
	row->props[lower] = value;
	if (lower == "vid") {
		row->vid = value;
	}
	if (lower == "terraintype" || lower == "wmp" || lower == "hmp" || lower == "shapetype") {
		changed(host);
	}
	String upper = name.to_upper();
	if (value.get_type() == Variant::BOOL) {
		host->batch.modify(oid, upper, Variant(), value);
	} else if (value.get_type() == Variant::STRING) {
		host->batch.modify(oid, upper, Variant(), Variant(), value);
	} else {
		host->batch.modify(oid, upper, py::round(num(value)));
	}
}

// abilities.move
static void move(ActorSession *host, int64_t oid, double x, double y, double dt, const Variant &pose = Variant(),
		const Variant &facing = Variant()) {
	Actor *row = host->actor(oid);
	if (row == nullptr) {
		return;
	}
	double old[2] = { row->pos[0], row->pos[1] };
	row->pos[0] = x;
	row->pos[1] = y;
	row->pos_int[0] = row->pos_int[1] = false;
	row->vel[0] = dt ? (x - old[0]) / dt : 0;
	row->vel[1] = dt ? (y - old[1]) / dt : 0;
	if (old[0] != x || old[1] != y) {
		if (is_terrain(*row)) {
			changed(host);
		}
		int64_t interval = host->in_step ? host->slice_ms : py::round(dt * 1000);
		host->batch.move_to(oid, py::round(x), py::round(y), std::max((int64_t)1, interval), 0);
	}
	if (pose.get_type() != Variant::NIL) {
		prop(host, oid, "pose", pose);
	}
	if (facing.get_type() != Variant::NIL) {
		prop(host, oid, "facing", facing);
	}
}

// abilities.stop_motion
static void stop_motion(ActorSession *host, int64_t oid) {
	Actor *row = host->actor(oid);
	Dictionary vel;
	vel["xvel"] = (int64_t)0;
	vel["yvel"] = (int64_t)0;
	Dictionary m;
	m["vel"] = vel;
	row->props["move"] = m;
	Dictionary wire_vel;
	wire_vel["xvel_"] = (int64_t)0;
	wire_vel["yvel_"] = (int64_t)0;
	Dictionary message;
	message["vel_"] = wire_vel;
	host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", message, 0);
}

static Dictionary zero_move() {
	Dictionary vel;
	vel["xvel"] = (int64_t)0;
	vel["yvel"] = (int64_t)0;
	Dictionary m;
	m["vel"] = vel;
	return m;
}

// ---------------------------------------------------------------- presentation

class EfbPresentation : public Presentation {
public:
	explicit EfbPresentation(ActorSession *p_host) : host(p_host) {}
	ActorSession *host;

	bool once(int64_t oid, const std::string &key, const std::string &token) {
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return false;
		}
		auto found = row->once.find(key);
		if (found != row->once.end() && found->second == token) {
			return false;
		}
		row->once[key] = token;
		return true;
	}
	void sound(int64_t oid, const String &name, const std::string &token) {
		if (once(oid, "sound:" + py::utf8(name), token)) {
			host->batch.sound(oid, name, 0);
		}
	}
	void attack(int64_t oid, const String &vid, int64_t anim, int64_t time_ms, const std::string &token) {
		std::string key = tuple(repr(anim), token);
		if (!once(oid, "attack", key)) {
			return;
		}
		host->batch.animprops(oid, anim, time_ms, false, 0);
		Actor *row = host->actor(oid);
		if (row != nullptr) {
			Dictionary animprops;
			animprops["animid"] = anim;
			animprops["time"] = time_ms;
			row->props["animprops"] = animprops;
		}
		if (vid == "ice.msworder") {
			sound(oid, "ice.msswing", key);
		} else if (vid == "ice.rdino" && anim == 4) {
			sound(oid, "ice.dinojump", key);
		}
	}
	void projectile_created(int64_t oid, const String &vid) {
		static const std::map<std::string, const char *> names = { { "ice.shard", "ice.genshard" }, { "ice.spine", "ice.genspine" },
			{ "ice.throwball", "ice.genball" }, { "ice.maxe", "ice.genaxe" }, { "ice.mrang", "ice.genrang" }, { "ice.fhead", "ice.genflame" } };
		auto f = names.find(py::utf8(vid));
		if (f != names.end()) {
			sound(oid, f->second, "'birth'");
		}
	}
	void effect_created(int64_t oid, const String &vid) {
		if (vid == "ice.sambush") {
			sound(oid, "ice.smalla", "'release'");
		} else if (vid == "ice.lambush") {
			sound(oid, "ice.largea", "'release'");
		}
	}
};

static EfbPresentation *presentation_of(ActorSession *host) { return static_cast<EfbPresentation *>(host->presentation.get()); }

// ---------------------------------------------------------------- ownership

class Ownership : public Controller {
public:
	Ownership(ActorSession *p_host, std::string p_tag) : host(p_host), tag(std::move(p_tag)) {}
	ActorSession *host;
	std::string tag;
	std::set<int64_t> owned, retired;
	std::set<std::tuple<std::string, int64_t, std::string>> seen;

	void own(int64_t oid) {
		owned.insert(oid);
		host->actor(oid)->tags[tag] = true;
	}

	virtual void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native = false) {
		if (retired.count(oid)) {
			return;
		}
		retired.insert(oid);
		owned.erase(oid);
		Actor *row = host->actor(oid);
		if (row != nullptr && is_terrain(*row)) {
			changed(host);
		}
		host->retire(oid, reason, native);
	}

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
		if (row == nullptr) {
			return true;
		}
		String kind = py::to_str(event.get("kind", Variant()));
		Variant reason = event.get("reason", (int64_t)1);
		if (kind == "damage") {
			if (py::truthy(row->props.get("invulnerable", Variant())) || row->hp.get_type() == Variant::NIL) {
				return true;
			}
			int64_t hp = std::max((int64_t)0, py::to_int(row->hp) - std::max((int64_t)0, py::to_int(event.get("value", (int64_t)0))));
			row->hp = hp;
			prop(host, oid, "hitpoints", hp);
			if (hp > 0) {
				return true;
			}
			reason = "HITPOINTS";
		} else if (kind != "destroy") {
			return true;
		}
		bool hp_death = py::eq(reason, (int64_t)2) || reason == Variant("HITPOINTS") || reason == Variant("hitpoints");
		if (hp_death && drop && host->supplies) {
			Bounds r = rect(*row);
			host->supplies->killed(r.x + r.w / 2, r.y + r.h / 2);
		}
		retire(oid, reason, kind == "destroy");
		return true;
	}

	void own_terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const {
		for (int64_t oid : owned) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
		}
		for (int64_t oid : retired) {
			if (terrain.count(oid)) {
				out.insert(oid);
			}
		}
		for (auto &key : seen) {
			if (terrain.count(std::get<1>(key))) {
				out.insert(std::get<1>(key));
			}
		}
	}
};

class Projectiles : public Ownership {
public:
	struct Shot {
		String vid;
		double vx, vy, gravity;
		int64_t owner;
		double born, expiry;
		// flown by the client from its MOVE law, as live sends it (spawn `flown`)
		bool flown = false;
		int64_t facing_sent = 0;
		// a bouncing ball (the yetikong's, game rules): floor and wall
		// restitution, the touchdown speed it comes to rest below
		bool bounce = false;
		double floor_e = 0., wall_e = 0., rest_vy = 0.;
		double last_x = 0., last_y = 0.;
		int still = 0;
	};
	explicit Projectiles(ActorSession *p_host) : Ownership(p_host, "_efb_projectile") {}
	OrderedMap<int64_t, Shot> shots;
	Dictionary status() override { return Dictionary(); }

	// `flown` (game rules): the shot is created with its MOVE law, the velocity
	// and gravity it flies by in the wire's units (vel 256ths of an mp a ms, an
	// accel 256ths of an mp a ms^2: 25 = 97656.25 mp/s^2), and the client flies
	// it: no position is sent, its facing follows its arc (step). MEASURED
	// live (365 EFB spine volleys, efb_spine_wire_check.py): create + MOVE
	// vel {xvel, yvel, yaccel 25} in one Delta, a FACING every tick or two, no
	// move-to, the destroy BLOCKED or LIFETIME. Without it the original-client
	// server streamed move-tos of a zero law, and the client drew the spines
	// strewn about the spiner (USER-REPORTED 2026-11-12: "this guys throw their
	// spikes very wrong").
	int64_t spawn(const String &vid, double px, double py_, double vx, double vy, int64_t owner, double gravity = 0.,
			std::optional<double> ttl = std::nullopt, const Dictionary &changes = Dictionary(), bool audible = true, bool flown = false) {
		Dictionary props = host->template_props(vid);
		Array keys = changes.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			props[keys[i]] = changes[keys[i]];
		}
		if (ttl) {
			props["lifetime"] = py::round(*ttl * 1000);
		}
		if (flown) {
			Dictionary vel;
			vel["xvel"] = py::round(vx * 256. / 1000.);
			vel["yvel"] = py::round(vy * 256. / 1000.);
			if (gravity != 0.) {
				vel["yaccel"] = py::round(gravity * 256. / 1e6);
			}
			Dictionary law;
			law["vel"] = vel;
			props["move"] = law;
		} else {
			props["move"] = zero_move();
		}
		props["facing"] = py::mod(py::round(degrees(std::atan2(vy, vx))), (int64_t)360);
		int64_t oid = host->create(vid, px, py_, owner, props);
		own(oid);
		Shot s{ vid, vx, vy, gravity, owner, host->frame_start, host->room_time + num(props.get("lifetime", (int64_t)8000)) / 1000. };
		s.flown = flown;
		s.facing_sent = py::round(degrees(std::atan2(vy, vx)));
		shots.set(oid, s);
		if (audible) {
			presentation_of(host)->projectile_created(oid, vid);
		}
		return oid;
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
			if (due == 1 || (due == -1 && host->room_time >= s->expiry)) {
				retire(oid, "LIFETIME");
				continue;
			}
			if (s->born >= host->room_time - 1e-9) {
				continue;
			}
			if (s->bounce) {
				bounce_step(oid, *s, *row, dt);
				continue;
			}
			Bounds r = rect(*row);
			Pt end{ r.x + s->vx * dt, r.y + s->vy * dt + .5 * s->gravity * dt * dt };
			s->vy += s->gravity * dt;
			auto hit = swept(host, { r.x, r.y }, end, r.w, r.h, { oid, s->owner });
			if (hit) {
				double f = pmax(0, hit->first - 1e-6);
				end = { r.x + (end.x - r.x) * f, r.y + (end.y - r.y) * f };
			}
			if (s->flown) {
				// the client flies it: the server's copy follows the same law
				// unsent, and only its facing goes out as it turns
				row->pos[0] = end.x;
				row->pos[1] = end.y;
				row->pos_int[0] = row->pos_int[1] = false;
				row->vel[0] = s->vx;
				row->vel[1] = s->vy;
				int64_t facing = py::round(degrees(std::atan2(s->vy, s->vx)));
				if (facing != s->facing_sent && !hit) {
					s->facing_sent = facing;
					prop(host, oid, "facing", facing);
				}
			} else {
				move(host, oid, end.x, end.y, dt);
			}
			if (hit) {
				retire(oid, "BLOCKED");
			}
		}
	}

	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native = false) override;

	// a bouncing ball's tick: falls on the terrain (floors and ledges), bounces
	// off them and turns back off walls until a touchdown too slow to bounce
	void bounce_step(int64_t oid, Shot &s, Actor &row, double dt) {
		Terrain terrain;
		for (int64_t tid : host->actors.order) {
			const Actor &t = *host->actors.find(tid);
			if (!t.dead && is_terrain(t)) {
				terrain.add(tid, t.props, t.pos[0], t.pos[1]);
			}
		}
		Bounds r = rect(row);
		Body b{ r.x, r.y, r.w, r.h, s.vy, false };
		double impact = s.vy + s.gravity * dt;
		terrain.step(b, dt, s.vx, s.gravity, 1e9);
		if (b.blocked) {
			s.vx = -s.vx * s.wall_e;
			prop(host, oid, "facing", s.vx < 0 ? (int64_t)180 : (int64_t)0);
		}
		if (b.grounded) {
			move(host, oid, b.x, b.y, dt, (int64_t)4);
			if (impact < s.rest_vy) {
				retire(oid, "INTERNAL");
				return;
			}
			s.vy = -impact * s.floor_e;
			s.still = 0;
			return;
		}
		// wedged in the air (a slope's corner): it ends, as a dead bounce does
		s.still = std::fabs(b.x - s.last_x) + std::fabs(b.y - s.last_y) < 1. ? s.still + 1 : 0;
		s.last_x = b.x;
		s.last_y = b.y;
		if (s.still >= 3) {
			retire(oid, "INTERNAL");
			return;
		}
		s.vy = b.vy;
		move(host, oid, b.x, b.y, dt, s.vy < 0 ? (int64_t)3 : (int64_t)1);
	}

	bool expire(int64_t oid) override {
		if (!owned.count(oid)) {
			return false;
		}
		retire(oid, "LIFETIME");
		return true;
	}
	bool feedback(const Dictionary &event) override { return feedback_owned(event, false); }
};

// ---------------------------------------------------------------- native track

// abilities.NativeTrack
struct NativeTrack {
	Pt origin;
	Dictionary movement;
	int64_t started_ms = 0;

	Pt position(ActorSession *host, int64_t clock_ms) const {
		int64_t elapsed = std::max((int64_t)0, clock_ms - started_ms);
		if (py::truthy(movement.get("waypoint", Variant()))) {
			std::string err;
			Dictionary waypoint = gen::normalize(*host->layouts, "Properties_Move_Waypoint", movement["waypoint"], &err);
			auto w = host->instance->snapshot->waypoint_state(waypoint, { origin.x, origin.y }, (double)elapsed, &err);
			return { w.position.x, w.position.y };
		}
		NativeMotion motion(origin.x, origin.y);
		motion.move = movement;
		Vec2d p = motion.position((double)elapsed / 1000.);
		return { p.x, p.y };
	}
};

// ---------------------------------------------------------------- mites

static const std::vector<std::string> MITES_SORTED = { "ice.maxethrower", "ice.mcharger", "ice.mrangthrower", "ice.msworder" };
static bool is_mite(const String &vid) {
	std::string v = py::utf8(vid);
	return std::find(MITES_SORTED.begin(), MITES_SORTED.end(), v) != MITES_SORTED.end();
}

class ExplorationEnemies;
class ExplorationMechanics;

// mites.MiteAbility: pixel-unit actors
class MiteAbility {
public:
	// the game's run (ExplorationEnemies game_rules)
	bool game_rules = false;
	struct A {
		int64_t id;
		std::string kind;
		String vid;
		double pos[2];
		double size[2];
		double vel[2];
		Variant hp;
		int64_t facing;
		int64_t pose;
		bool grounded = false;
		std::string action = "idle";
		double until = 0.;
		double next_attack = 0.;
		bool aggro = false;
		double born = 0, expiry = INF;
		int64_t owner = 0;
		int64_t sign = 1;
		bool stuck = false;
	};
	struct PlatformDelta {
		Pt old, now;
		double w, h;
	};

	MiteAbility(ExplorationEnemies *controller, ActorSession *host);
	ExplorationEnemies *controller;
	ActorSession *host;
	double time = 0., remainder = 0.;
	OrderedMap<int64_t, A> actors;
	std::set<int64_t> retired;
	std::vector<std::pair<int64_t, Pt>> players;
	std::vector<std::tuple<double, std::string, int64_t>> pending;
	int64_t shots = 0;
	Dictionary npc, projectile, emit_anchors;
	// the pack's geometry, in pixels
	double scene_left = -1e9, scene_right = 1e9;
	std::vector<Bounds> solid_rects, ledges, surface_rects;
	std::vector<Triangle> triangles;

	void geometry() {
		solid_rects.clear();
		ledges.clear();
		triangles.clear();
		bool any = false;
		double left = 0, right = 0;
		for (int64_t oid : host->actors.order) {
			const Actor &row = *host->actors.find(oid);
			if (row.dead) {
				continue;
			}
			Variant kind_v = row.props.get("terraintype", Variant());
			int64_t kind = py::eq(kind_v, (int64_t)1) ? 1 : py::eq(kind_v, (int64_t)2) ? 2 : 0;
			if (!kind) {
				continue;
			}
			int64_t shape = py::to_int(row.props.get("shapetype", (int64_t)0));
			Bounds r = rect(row);
			Bounds px{ r.x / 256, r.y / 256, r.w / 256, r.h / 256 };
			if (kind == 1 && !shape) {
				solid_rects.push_back(px);
			}
			if (kind == 2 && !shape) {
				ledges.push_back(px);
			}
			if (shape) {
				triangles.push_back({ oid, px, shape, kind });
			}
			if (kind == 1) {
				double l = r.x / 256, rr = (r.x + r.w) / 256;
				if (!any) {
					left = l;
					right = rr;
					any = true;
				} else {
					left = pmin(left, l);
					right = pmax(right, rr);
				}
			}
		}
		surface_rects = solid_rects;
		surface_rects.insert(surface_rects.end(), ledges.begin(), ledges.end());
		if (any) {
			scene_left = left;
			scene_right = right;
		}
	}

	static Pt center(const A &a) { return { a.pos[0] + a.size[0] / 2, a.pos[1] + a.size[1] / 2 }; }

	// IceBossController.target
	std::optional<Pt> target(const A &a, double distance = INF) const {
		Pt c = center(a);
		bool any = false;
		double best_d = 0;
		Pt best{};
		for (auto &[i, p] : players) {
			double d = dist(c.x, c.y, p.x, p.y);
			if (!any || d < best_d) {
				any = true;
				best_d = d;
				best = p;
			}
		}
		if (!any || best_d > distance) {
			return std::nullopt;
		}
		return best;
	}

	void set_facing(A &a, int64_t sign) {
		int64_t value = sign >= 0 ? 0 : 180;
		if (a.facing != value) {
			a.facing = value;
			prop(host, a.id, "FACING", value);
		}
	}
	void set_pose(A &a, int64_t value) {
		if (a.pose != value) {
			a.pose = value;
			prop(host, a.id, "POSE", value);
		}
	}
	void anim(A &a, int64_t anim, double duration) {
		Actor *row = host->actor(a.id);
		if (row != nullptr) {
			presentation_of(host)->attack(a.id, row->vid, anim, py::round(duration * 1000), repr(time));
		}
	}
	void emit_sound(int64_t oid, const String &name) {
		Actor *row = host->actor(oid);
		std::string token;
		if (name == "ice.msswing") {
			Variant animid;
			if (row != nullptr) {
				Variant animprops = row->props.get("animprops", Dictionary());
				animid = animprops.get_type() == Variant::DICTIONARY ? ((Dictionary)animprops).get("animid", Variant()) : Variant();
			}
			std::string a = animid.get_type() == Variant::NIL ? "None" : repr(py::to_int(animid));
			token = tuple(a, repr(time));
		} else {
			token = repr(time);
		}
		presentation_of(host)->sound(oid, name, token);
	}

	// IceBossController.ground, then the triangles
	void ground_rect(A &a, double dt, double gravity, bool platforms) {
		double x = a.pos[0], y = a.pos[1], w = a.size[0], h = a.size[1], vx = a.vel[0], vy = a.vel[1];
		double nx = pmax(scene_left, pmin(scene_right - w, x + vx * dt));
		for (const Bounds &s : solid_rects) {
			if (y + h > s.y + .05 && y < s.y + s.h - .05) {
				if (vx > 0 && x + w <= s.x + .05 && nx + w > s.x) {
					nx = s.x - w;
				}
				if (vx < 0 && x >= s.x + s.w - .05 && nx < s.x + s.w) {
					nx = s.x + s.w;
				}
			}
		}
		vy += gravity * dt;
		double ny = y + vy * dt;
		a.grounded = false;
		const std::vector<Bounds> &surfaces = platforms ? surface_rects : solid_rects;
		if (vy >= 0) {
			bool any = false;
			double top = 0;
			for (const Bounds &s : surfaces) {
				if (nx + w > s.x + .05 && nx < s.x + s.w - .05 && y + h <= s.y + .1 && ny + h >= s.y) {
					if (!any || s.y < top) {
						top = s.y;
					}
					any = true;
				}
			}
			if (any) {
				ny = top - h;
				vy = 0.;
				a.grounded = true;
			}
		} else {
			bool any = false;
			double bottom = 0;
			for (const Bounds &s : solid_rects) {
				if (nx + w > s.x && nx < s.x + s.w && y >= s.y + s.h - .05 && ny < s.y + s.h) {
					if (!any || s.y + s.h > bottom) {
						bottom = s.y + s.h;
					}
					any = true;
				}
			}
			if (any) {
				ny = bottom;
				vy = 0.;
			}
		}
		a.pos[0] = nx;
		a.pos[1] = ny;
		a.vel[1] = vy;
	}
	void ground(A &a, double dt, double gravity = 1400., bool platforms = true) {
		if (triangles.empty()) {
			ground_rect(a, dt, gravity, platforms);
			return;
		}
		Body previous{ a.pos[0], a.pos[1], a.size[0], a.size[1], a.vel[1], a.grounded };
		ground_rect(a, dt, gravity, platforms);
		Body body{ a.pos[0], a.pos[1], a.size[0], a.size[1], a.vel[1], a.grounded };
		resolve_triangles(body, previous, triangles, platforms, 1.0 / 256);
		a.pos[0] = body.x;
		a.pos[1] = body.y;
		a.vel[1] = body.vy;
		a.grounded = body.grounded;
	}

	static bool overlap(const Bounds &a, const Bounds &b) {
		return a.x < b.x + b.w - .001 && a.x + a.w > b.x + .001 && a.y < b.y + b.h - .001 && a.y + a.h > b.y + .001;
	}

	// IceBossController._flying_tick (axe and rang: the only mite shots)
	void flying_rect(A &a, double dt) {
		double x = a.pos[0], y = a.pos[1], w = a.size[0], h = a.size[1];
		if (time >= a.expiry) {
			remove(a.id, "LIFETIME");
			return;
		}
		if (a.kind == "rang") {
			a.vel[0] -= (double)a.sign * num(projectile["rang_accel_px_s2"]) * dt;
			if (time - a.born > 2 * num(projectile["rang_px_s"]) / num(projectile["rang_accel_px_s2"])) {
				remove(a.id, "INTERNAL");
				return;
			}
		} else if (a.kind == "axe") {
			if (a.stuck) {
				if (game_rules) {
					set_pose(a, 4);
				}
				return;
			}
			double free_x = x + a.vel[0] * dt;
			ground(a, dt, num(projectile["axe_gravity_px_s2"]));
			if (game_rules && std::fabs(a.pos[0] - free_x) > 1e-6 && !a.grounded) {
				// MEASURED live: an axe that meets a wall turns back at the
				// same speed (FACING 180 within a tick; 41 of 601 axes; 1 crossed)
				a.vel[0] = -a.vel[0];
				a.sign = -a.sign;
				set_facing(a, a.sign);
			}
			if (game_rules) {
				// MEASURED live poses: 3 rising, 1 falling, 5 on touchdown, then 4
				set_pose(a, a.grounded ? 5 : a.vel[1] < 0 ? 3 : 1);
			}
			if (a.grounded) {
				a.stuck = true;
				a.vel[0] = a.vel[1] = 0;
				if (!game_rules) {
					set_pose(a, 4);
				}
			}
			return;
		}
		double nx = x + a.vel[0] * dt, ny = y + a.vel[1] * dt;
		Bounds sweep{ pmin(x, nx), pmin(y, ny), w + std::fabs(nx - x), h + std::fabs(ny - y) };
		if (a.kind == "fire" || a.kind == "disc" || a.kind == "rang" || a.kind == "debris") {
			for (const Bounds &s : solid_rects) {
				if (overlap(sweep, s)) {
					remove(a.id, "BLOCKED");
					return;
				}
			}
		}
		a.pos[0] = nx;
		a.pos[1] = ny;
	}
	void flying(int64_t oid, double dt) {
		A *a = actors.find(oid);
		if (triangles.empty()) {
			flying_rect(*a, dt);
			return;
		}
		Pt start{ a->pos[0], a->pos[1] };
		flying_rect(*a, dt);
		a = actors.find(oid);
		if (a == nullptr || !(a->kind == "fire" || a->kind == "disc" || a->kind == "rang" || a->kind == "debris")) {
			return;
		}
		for (const Triangle &t : triangles) {
			if (t.kind == 1 && swept_shape(t.bounds, t.shape, start, { a->pos[0], a->pos[1] }, a->size[0], a->size[1])) {
				remove(oid, "BLOCKED");
				return;
			}
		}
	}

	void add(int64_t oid) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		A a;
		a.id = oid;
		a.kind = "npc";
		a.vid = row->vid;
		a.pos[0] = r.x / 256;
		a.pos[1] = r.y / 256;
		a.size[0] = r.w / 256;
		a.size[1] = r.h / 256;
		a.vel[0] = a.vel[1] = 0.;
		a.hp = row->hp;
		a.facing = py::to_int(row->props.get("facing", (int64_t)0));
		if (game_rules && !row->props.has("pose")) {
			// MEASURED live (2026-11-12, 471 room mites): a mite stands
			// (POSE 4) from the start, in its create or a POSE right after;
			// unsent, the client drew its default pose 1 (airborne)
			prop(host, oid, "pose", (int64_t)4);
		}
		a.pose = py::to_int(row->props.get("pose", (int64_t)4));
		a.next_attack = time + .8;
		actors.set(oid, a);
		stop_motion(host, oid);
	}

	A &create_shot(const std::string &kind, const String &vid, double x, double y, int64_t owner, int64_t sign);
	void projectile_from(A &owner, const std::string &kind);
	void npc_tick(A &a, double dt);
	void remove(int64_t oid, const Variant &reason);
	void step(double dt, const std::set<int64_t> &active);
	void carry(const OrderedMap<int64_t, PlatformDelta> &deltas) {
		for (int64_t oid : actors.order) {
			A &a = *actors.find(oid);
			if (a.kind != "npc" || !a.grounded) {
				continue;
			}
			double x = a.pos[0], y = a.pos[1], w = a.size[0], h = a.size[1];
			for (int64_t platform : deltas.order) {
				const PlatformDelta &d = *deltas.find(platform);
				if (std::fabs((y + h) * 256 - d.old.y) <= 2 && x * 256 < d.old.x + d.w && (x + w) * 256 > d.old.x) {
					a.pos[0] += (d.now.x - d.old.x) / 256;
					a.pos[1] += (d.now.y - d.old.y) / 256;
					break;
				}
			}
		}
	}
	void forget(int64_t oid) {
		actors.pop(oid);
		retired.insert(oid);
		std::vector<std::tuple<double, std::string, int64_t>> keep;
		for (auto &p : pending) {
			if (std::get<2>(p) != oid) {
				keep.push_back(p);
			}
		}
		pending = keep;
	}
};

// ---------------------------------------------------------------- minicrossbeasts

// ice.minicrossbeast: the small Crossbeast of the user's recorded EFB floor-4
// rooms (research/docs/EFB_RETAIL_FLOORS.md, "Minicrossbeast AI"). The
// Crossbeast mid's controller (fullrun_ice.cpp MidController: walk a row to
// its end, turn and attack, throw a seed that bursts into a growing cross of
// fire, then walk on or change rows) at the size and timings the user's
// retail captures show: 7 minicrossbeasts in sessions 20261101-144851 and
// 20261104-151546 (32 edge attacks, 29 move decisions, 20 seeds, 5 kills).
// No reference room holds one, so the worker transcripts never reach this
// code. Units mp (1/256 px) and seconds; Crossbeast constants are its
// entities.json px values x 256.
namespace minicross {
// MEASURED walk: +78 mp per server ms rightwards, -79 leftwards in every leg
// (the server floors ~78.5 mp/ms each ms; the Crossbeast walks 79). FIT 78.5.
constexpr double SPEED = 78500.;
// MEASURED fall (4 drops): 340000 mp/s^2 (the Crossbeast's 1328.125 px/s^2),
// from rest, one row: 40960 mp = 160 px (the Crossbeast's row).
constexpr double GRAVITY = 340000., ROW = 40960.;
// MEASURED: pose 4 for 46-55 ms after a landing, then walk (the Crossbeast's .05 s);
// a fresh room's minicrossbeast lands the same way before its first walk.
constexpr double LAND_S = .05;
// MEASURED: retail turns up to 2450 mp past a ledge's end (one 50 ms server
// step is <= 3950 mp); a recorded body that far over its row still stands on it.
constexpr double OVERHANG = 4096.;
// FIT: edge -> decision 1.02 s (median of 20 seeds 1.02 s, range .98-1.10;
// drops at +1.011-1.025 s); a seed holds the attack one more period (seed ->
// next decision: drops 1.011/1.025 s, walks 1.054-1.096 s).
constexpr double DECIDE_S = 1.02;
// FIT: walking resumes 45 ms after a walk decision (median: walk pose lands
// 1.065 s after the edge or seed, a drop 1.02 s).
constexpr double RESUME_S = .045;
// FIT: one seed per attack when the nearest live player is within 1000 px of
// its centre at the decision (one-player session: seeded at 382-898 px, 5/5;
// none at >= 1053 px, 10/10); never two in one attack (20 seeds).
constexpr double SEED_RANGE = 1000. * 256;
// MEASURED: the seed starts centred over the body, 16 px above it ((61-62, -16)
// px from its top-left, 20/20); its fall is yaccel 20 = 78125 mp/s^2 (the
// Crossbeast's 305.18 px/s^2); it bursts at its 2500 ms lifetime (17/20) or on
// a solid wall/ceiling (3/20, reason INTERNAL, all while rising).
constexpr double SEED_GRAVITY = 78125., SEED_SIZE = 8192.;
// FIT (20 seeds): vx = 0.10 x the player's dx + U(-125, 125) px/s (residual sd
// 71 px/s; measured -123..195), clamped to the Crossbeast's +-230 px/s; vy
// U(-600, -150) px/s, the Crossbeast's clamp (measured -583..-154, no
// dependence on the player's height: slope 0.04).
constexpr double SEED_VX_GAIN = .1, SEED_VX_NOISE = 125. * 256, SEED_VX_LIMIT = 230. * 256;
constexpr double SEED_VY_LOW = -600. * 256, SEED_VY_HIGH = -150. * 256;
// MEASURED (21 bursts): the ice.crossx is centred on the seed; arms of
// ice.crosspart (48 px) at 32 px, then every 48 px, in the order 0/90/180/270
// (the Crossbeast's), each ring on a 200 ms timer re-armed at the tick it
// fires (gaps 201-255 ms); an arm stops at a solid.
constexpr double FX_SIZE = 12288., RAY_FIRST = 32. * 256, RAY_STEP = 48. * 256, RAY_PERIOD = .2;
// FIT: arms grew for up to 11.9 s and only ever ended blocked (the
// Crossbeast stops its at 10 s); 12 s bounds them.
constexpr double RAY_LIFE = 12.;
} // namespace minicross

class MiniCrossbeasts {
public:
	struct Mini {
		std::string state; // land, walk, attack, resume, drop
		double until = 0., vy = 0., landing_y = 0.;
		bool seeded = false;
	};
	struct Seed {
		int64_t owner;
		double vx, vy, born;
	};
	struct Ray {
		double cx, cy, radius, next, until;
		std::vector<int64_t> directions;
	};
	using Run = std::pair<double, double>;

	MiniCrossbeasts(Ownership *p_owner, ActorSession *p_host) : owner(p_owner), host(p_host) {}
	Ownership *owner;
	ActorSession *host;
	OrderedMap<int64_t, Mini> minis;
	OrderedMap<int64_t, Seed> seeds;
	std::vector<Ray> rays;
	OrderedMap<std::string, int64_t> counts;
	bool seen = false;
	// the walkable tops of rectangular terrain (solid or ledge), merged by height
	std::map<double, std::vector<Run>> tops;
	double tops_time = -1.;
	int64_t tops_epoch = -1;

	void count(const std::string &key) {
		int64_t *c = counts.find(key);
		counts.set(key, (c ? *c : 0) + 1);
	}

	void add(int64_t oid) {
		seen = true;
		Mini m;
		m.state = "land";
		m.until = host->room_time + minicross::LAND_S;
		minis.set(oid, m);
	}

	void forget(int64_t oid) {
		minis.pop(oid);
		seeds.pop(oid);
	}

	void build_tops() {
		if (tops_time == host->room_time && tops_epoch == host->geometry_epoch) {
			return;
		}
		tops_time = host->room_time;
		tops_epoch = host->geometry_epoch;
		std::map<double, std::vector<Run>> raw;
		for (int64_t oid : host->actors.order) {
			const Actor &row = *host->actors.find(oid);
			if (row.dead || !is_terrain(row) || py::to_int(row.props.get("shapetype", (int64_t)0))) {
				continue;
			}
			Bounds r = rect(row);
			raw[r.y].push_back({ r.x, r.x + r.w });
		}
		tops.clear();
		for (auto &[y, list] : raw) {
			std::sort(list.begin(), list.end());
			std::vector<Run> merged;
			for (const Run &run : list) {
				if (!merged.empty() && run.first <= merged.back().second + .5) {
					merged.back().second = pmax(merged.back().second, run.second);
				} else {
					merged.push_back(run);
				}
			}
			tops[y] = merged;
		}
	}

	// the run at height y under [x, x + w]
	std::optional<Run> support(double x, double w, double y) {
		build_tops();
		auto found = tops.find(y);
		if (found == tops.end()) {
			return std::nullopt;
		}
		for (const Run &run : found->second) {
			if (run.first - minicross::OVERHANG <= x && x + w <= run.second + minicross::OVERHANG) {
				return run;
			}
		}
		return std::nullopt;
	}

	// the nearest top below feet that holds [x, x + w]
	std::optional<double> landing(double x, double w, double feet) {
		build_tops();
		for (auto it = tops.upper_bound(feet + .5); it != tops.end(); ++it) {
			for (const Run &run : it->second) {
				if (run.first - 1 <= x && x + w <= run.second + 1) {
					return it->first;
				}
			}
		}
		return std::nullopt;
	}

	static bool overlaps(const Bounds &a, const ActorSession::Solid &s) {
		return a.x < s.x + s.w - 1 && a.x + a.w > s.x + 1 && a.y < s.y + s.h - 1 && a.y + a.h > s.y + 1;
	}
	bool blocked(const Bounds &box) {
		for (const auto &s : solids(host)) {
			if (overlaps(box, s)) {
				return true;
			}
		}
		return false;
	}

	void set_pose(int64_t oid, int64_t pose) { prop(host, oid, "pose", pose); }

	void fall(int64_t oid, Mini &m, double landing_y) {
		m.state = "drop";
		m.vy = 0.;
		m.landing_y = landing_y;
		set_pose(oid, 1);
	}

	// MidController.edge_attack: turn back and attack
	void edge_attack(int64_t oid, Mini &m) {
		Actor *row = host->actor(oid);
		prop(host, oid, "facing", py::eq(row->props.get("facing", (int64_t)0), (int64_t)180) ? (int64_t)0 : (int64_t)180);
		set_pose(oid, 4);
		m.state = "attack";
		m.until = host->room_time + minicross::DECIDE_S;
		m.seeded = false;
		count("attacks");
	}

	void walk(int64_t oid, Mini &m, double dt) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		double feet = r.y + r.h;
		auto run = support(r.x, r.w, feet);
		if (!run) {
			auto below = landing(r.x, r.w, feet);
			if (below) {
				fall(oid, m, *below - r.h);
			}
			return;
		}
		int64_t sign = py::eq(row->props.get("facing", (int64_t)0), (int64_t)180) ? -1 : 1;
		double nx = r.x + (double)sign * minicross::SPEED * dt;
		bool edge = false;
		if (nx < run->first) {
			nx = pmin(run->first, r.x);
			edge = true;
		}
		if (nx + r.w > run->second) {
			nx = pmax(run->second - r.w, r.x);
			edge = true;
		}
		// a wall standing on the row: stop against it
		for (const auto &s : solids(host)) {
			if (overlaps({ nx, r.y, r.w, r.h }, s) && !overlaps(r, s)) {
				nx = sign > 0 ? pmax(r.x, pmin(nx, s.x - r.w)) : pmin(r.x, pmax(nx, s.x + s.w));
				edge = true;
			}
		}
		move(host, oid, nx, r.y, dt);
		if (edge) {
			edge_attack(oid, m);
		}
	}

	// MidController.choose_move without its 'up': walk on, or drop a row
	// (MEASURED: 0 jumps up in 13 decisions with a free row above; 4 drops in
	// 9 decisions with a free row below, FIT an even choice as the Crossbeast's)
	void choose_move(int64_t oid, Mini &m) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		double feet = r.y + r.h;
		bool can_drop = support(r.x, r.w, feet + minicross::ROW) && !blocked({ r.x, r.y, r.w, minicross::ROW + r.h });
		int64_t choice = can_drop ? host->rng.choice_index(2) : 0;
		if (choice == 1) {
			fall(oid, m, feet + minicross::ROW - r.h);
			count("drops");
		} else {
			m.state = "resume";
			m.until = host->room_time + minicross::RESUME_S;
		}
	}

	void throw_seed(int64_t oid, const PlayerState *target) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		double dx = (double)target->cx() - (r.x + r.w / 2);
		double vx = pmax(-minicross::SEED_VX_LIMIT, pmin(minicross::SEED_VX_LIMIT,
				minicross::SEED_VX_GAIN * dx + host->rng.uniform(-minicross::SEED_VX_NOISE, minicross::SEED_VX_NOISE)));
		double vy = host->rng.uniform(minicross::SEED_VY_LOW, minicross::SEED_VY_HIGH);
		Dictionary changes;
		changes["move"] = zero_move();
		int64_t sid = host->create("ice.crossseed", r.x + r.w / 2 - minicross::SEED_SIZE / 2, r.y - minicross::SEED_SIZE / 2, oid, changes);
		owner->own(sid);
		seeds.set(sid, { oid, vx, vy, host->room_time });
		presentation_of(host)->sound(sid, "ice.crossseed", "'birth'");
		count("seeds");
	}

	void decide(int64_t oid, Mini &m) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		double cx = r.x + r.w / 2, cy = r.y + r.h / 2;
		const PlayerState *target = nearest(host, cx, cy);
		if (!m.seeded && target != nullptr && dist((double)target->cx(), (double)target->cy(), cx, cy) <= minicross::SEED_RANGE) {
			throw_seed(oid, target);
			m.seeded = true;
			m.until = host->room_time + minicross::DECIDE_S;
			return;
		}
		choose_move(oid, m);
	}

	void drop(int64_t oid, Mini &m, double dt) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		double ny = r.y + m.vy * dt + .5 * minicross::GRAVITY * dt * dt;
		m.vy += minicross::GRAVITY * dt;
		bool landed = ny >= m.landing_y;
		if (landed) {
			ny = m.landing_y;
		}
		move(host, oid, r.x, ny, dt);
		if (landed) {
			set_pose(oid, 4);
			m.state = "land";
			m.until = host->room_time + minicross::LAND_S;
		}
	}

	void tick(int64_t oid, Mini &m, double dt) {
		double now = host->room_time;
		if (m.state == "land" || m.state == "resume") {
			if (now + 1e-9 >= m.until) {
				// a body recorded in mid-air (a rejoin's fall) falls to the row below
				Bounds r = rect(*host->actor(oid));
				auto below = support(r.x, r.w, r.y + r.h) ? std::nullopt : landing(r.x, r.w, r.y + r.h);
				if (below) {
					fall(oid, m, *below - r.h);
				} else {
					m.state = "walk";
					set_pose(oid, 5);
				}
			}
		} else if (m.state == "walk") {
			walk(oid, m, dt);
		} else if (m.state == "attack") {
			if (now + 1e-9 >= m.until) {
				decide(oid, m);
			}
		} else if (m.state == "drop") {
			drop(oid, m, dt);
		}
	}

	// MidController.split: the seed bursts into an ice.crossx and four arms
	void split(int64_t sid, const String &reason) {
		Actor *row = host->actor(sid);
		if (row == nullptr) {
			seeds.pop(sid);
			return;
		}
		Bounds r = rect(*row);
		double cx = r.x + r.w / 2, cy = r.y + r.h / 2;
		seeds.pop(sid);
		owner->retire(sid, reason);
		int64_t fx = host->create("ice.crossx", cx - minicross::FX_SIZE / 2, cy - minicross::FX_SIZE / 2, 0);
		owner->own(fx);
		presentation_of(host)->sound(fx, "ice.crossx", "'birth'");
		double now = host->room_time;
		rays.push_back({ cx, cy, minicross::RAY_FIRST, now + minicross::RAY_PERIOD, now + minicross::RAY_LIFE, { 0, 90, 180, 270 } });
		count("splits");
	}

	void seed_tick(double dt) {
		for (int64_t sid : std::vector<int64_t>(seeds.order)) {
			Seed *s = seeds.find(sid);
			Actor *row = host->actor(sid);
			if (s == nullptr || row == nullptr) {
				seeds.pop(sid);
				continue;
			}
			if (s->born >= host->room_time - 1e-9) {
				continue;
			}
			Bounds r = rect(*row);
			Pt end{ r.x + s->vx * dt, r.y + s->vy * dt + .5 * minicross::SEED_GRAVITY * dt * dt };
			s->vy += minicross::SEED_GRAVITY * dt;
			auto hit = swept(host, { r.x, r.y }, end, r.w, r.h, { sid, s->owner });
			if (hit) {
				double f = pmax(0, hit->first - 1e-6);
				end = { r.x + (end.x - r.x) * f, r.y + (end.y - r.y) * f };
			}
			move(host, sid, end.x, end.y, dt);
			if (hit) {
				split(sid, "INTERNAL");
			}
		}
	}

	void ray_tick() {
		double now = host->room_time;
		std::vector<Ray> keep;
		for (Ray &ray : rays) {
			if (now + 1e-9 >= ray.next) {
				ray.next = now + minicross::RAY_PERIOD;
				for (int64_t direction : std::vector<int64_t>(ray.directions)) {
					int dx = direction == 0 ? 1 : direction == 180 ? -1 : 0;
					int dy = direction == 90 ? 1 : direction == 270 ? -1 : 0;
					double px = ray.cx + dx * ray.radius - minicross::FX_SIZE / 2, py_ = ray.cy + dy * ray.radius - minicross::FX_SIZE / 2;
					if (blocked({ px, py_, minicross::FX_SIZE, minicross::FX_SIZE })) {
						ray.directions.erase(std::find(ray.directions.begin(), ray.directions.end(), direction));
						continue;
					}
					Dictionary changes;
					if (direction) {
						changes["facing"] = direction;
					}
					owner->own(host->create("ice.crosspart", px, py_, 0, changes));
					count("parts");
				}
				ray.radius += minicross::RAY_STEP;
			}
			if (!ray.directions.empty() && now + 1e-9 < ray.until) {
				keep.push_back(ray);
			}
		}
		rays.swap(keep);
	}

	void step(double dt) {
		for (int64_t oid : std::vector<int64_t>(minis.order)) {
			Mini *m = minis.find(oid);
			if (m == nullptr || host->actor(oid) == nullptr) {
				minis.pop(oid);
				continue;
			}
			tick(oid, *m, dt);
		}
		seed_tick(dt);
		ray_tick();
	}

	// a seed's lifetime ends: it bursts
	bool expire(int64_t oid) {
		if (!seeds.has(oid)) {
			return false;
		}
		split(oid, "LIFETIME");
		return true;
	}

	Dictionary status() const {
		Dictionary out;
		out["alive"] = (int64_t)minis.size();
		Dictionary states;
		for (int64_t oid : minis.order) {
			states[String::num_int64(oid)] = py::str(minis.find(oid)->state);
		}
		out["states"] = states;
		out["seeds"] = (int64_t)seeds.size();
		out["rays"] = (int64_t)rays.size();
		Dictionary c;
		for (auto &k : counts.order) {
			c[py::str(k)] = *counts.find(k);
		}
		out["counts"] = c;
		return out;
	}
};

// ---------------------------------------------------------------- game rules

// The game's corrections to the reference worker's Frozen Blight enemies,
// measured from the user's retail captures (44 EFB sessions,
// research/docs/EFB_ENEMY_FIXES_2026-11-09.md). Only a run the game makes
// (the kernel's retail_floors) has them: the worker transcripts replay the
// reference unchanged. Units mp (1/256 px) and seconds.
namespace game {
// USER-REPORTED 2026-11-09: "the bat ai in efb s very off". MEASURED over
// 1063 ice.bug tracks (170245 server steps): from rest a bat accelerates
// toward the nearest player's centre (median angle 0 deg, quartiles -21..18)
// at ~30000 mp/s^2 (median |a| of accelerating steps; quartiles 28284-31623),
// up to ~68000 mp/s (speed mode 68000-68500), and coasts with no steering once
// every player is past ~2600 px (steering share 0.54 at 2250-2500 px, 0.03 at
// 2750-3000). It wakes as before (first move: player at median 989 px).
constexpr double BAT_ACCEL = 30000., BAT_SPEED = 68250., BAT_STEER = 2600. * 256;
// MEASURED: facing turns to the player's side (1171 of 1365 changes), not the
// flight direction; pose alternates 2 <-> 3 with no tie to the flight (dwell
// p10/50/90 0.98/2.1/5.3 s). FIT: a new pose every U(1, 3.5) s.
constexpr double BAT_POSE_MIN = 1., BAT_POSE_MAX = 3.5;
// USER-REPORTED: "the guys who shoot fireballs should only be able to shoot
// left or right". MEASURED (70/70 ice.fhead): facing 3 or 177, velocity
// (+-14979, 785) in 1/256 mp per ms: the reference speed (58593.75 mp/s),
// 3 degrees below the horizontal, on the rdino's facing side.
constexpr double FIRE_DROOP_DEG = 3.;
// USER-REPORTED: "killing the plant guys attached to the walls leaves their
// veins behind". MEASURED: every ice.iturretb is concentric with an
// ice.iturret (offset 14336, 14336 mp: 331/331) and the server removes it,
// reason INTERNAL, in the update its turret dies (95/95, 0 ms).
constexpr double TURRET_BASE_OFFSET = 14336.;
// Traps (USER-REPORTED: "the spawner traps don't work"). MEASURED from each
// trap's show (DRAW true): ice.sambush removed (INTERNAL) at 1.616-1.732 s
// (p10-p90, 391/413), ice.lambush at .886-.975 s (54/56), its ice.dwall
// raised at .481-.615 s (55; the reference waits .9 s).
constexpr double SAMBUSH_GONE = 1.68, LAMBUSH_GONE = .92, LAMBUSH_WALL = .55;
// USER-REPORTED (follow-up): "No mites come out sometimes". The reference
// wakes a trap with a player within 480 px of its centre, but 29 ceiling
// traps of the recorded rooms (and 20 of the reference's) sit 480-600 px above
// a standing player: walking beneath never fires them. MEASURED: retail fired
// single ceiling traps with the player up to 513 px below and up to 966 px to
// the side (166 triggers within 1000 px). FIT: 600 px, the highest trap in
// our rooms.
constexpr double TRAP_RANGE = 600. * 256;
// USER-REPORTED (2026-11-10): "walls still dont come down in efb for traps".
// MEASURED (all 71 ice.dwall of the EFB captures, 44 sessions): the server
// makes the wall where ours does (the ceiling trap's x + 16 px, 96 px above
// its top: in the ceiling) and then drops it, a moveto every tick - 950,
// 2900, 4850, 6800 mp, then 8000-8800 mp a 50 ms tick (1/2 g t^2 from rest,
// g ~ 780000 mp/s^2, at most 160000 mp/s, Terrain::step's terminal speed) -
// until it stands on the floor 112-144 px lower, 0.43-0.66 s after it was
// made; then POSE 4. Ours never moved: it stayed in the ceiling and never
// closed the way. (It still comes down for good only to players' shots:
// every untouched wall stayed until its room was left; 16 server removals,
// all HITPOINTS.)
constexpr double WALL_GRAVITY = 780000.;
// USER-REQUESTED 2026-11-11 (via the main session): "finish the ai". Each
// recorded room played by the kernel along its recording's own player path
// (game/tools/efb_behaviour_replay.gd) against the same rooms live
// (research/tools/efb_retail/efb_behaviour.py; research/docs/EFB_AI_2026-11-11.md):
// MEASURED the time between two volleys (p10/p50/p90, EFB): wall turrets
// 2.99/3.05/4.05 s (ours 2.2; normal FB 3.02), yetikongs 4.64/4.69/4.71 s
// (ours 3.0; normal FB 6.15/6.19/6.22), the mite throwers 2.82/2.89/2.93 s
// (ours 3.0; normal FB 2.81/2.90/2.93).
constexpr double TURRET_PERIOD = 3.05, YETI_PERIOD = 4.69, YETI_PERIOD_NORMAL = 6.19, MITE_PERIOD = 2.89;
// MEASURED the player's distance at each volley (logical px = 2 of ours):
// yetikongs p50 775 / p95 1282, the mite throwers p50 444-454 / p95 2189 and
// 1689 (axe / boomerang); ours stopped at 600 and 600. FIT: the p95 (ours in
// 256-mp px, x2), which gives back p50 735 / 461-480 and p90 1181 / 1210-1217
// (live 775 / 444-454 and 1209 / 1029-1109). Wall turrets and spiners fire
// mostly up close (p50 208 and 442, p90 419 and 778, a far tail to p95 963 and
// 1189): FIT their p90, which their p50 follows more closely than the p95.
// (2026-11-11, refit) Those distances are the player's path as much as the
// rule, and the replay's player never kills: MEASURED instead each shooter's
// reach, the step in its throws per second against the player's distance
// (centre to centre, while the live enemy was seen; a two-rate maximum
// likelihood fit, research/tools/efb_retail/efb_behaviour.py reach): mite
// throwers 900 px (0.18/s within, 0.009/s past it; ours went on to ~1975),
// wall turrets 350 (ours 500), rdinos 375 (ours 525, policy 450), spiners 825
// (ours 875) and yetikongs 1400 (ours 1325) already close. Ours measure past
// its rule by the shot's wind-up (turret +81, thrower +36, rdino +75 px), so
// FIT: rule = live reach - that: turrets 270 px, throwers 865, rdinos 300.
// Normal FB's throwers (21 live throws, reach ~550-650) are too few: INFERRED
// the Elite's.
constexpr double TURRET_RANGE = 540., SPINER_RANGE = 1556., YETI_RANGE = 2564., MITE_RELEASE = 1730., DINO_FIRE = 600.;
// MEASURED (1739 EFB spines, fitted x0 + v t + g t^2 / 2): a spiner lobs
// them UP, not at the player: launch 182 px/s (ours 190), gravity 191 px/s^2
// (ours 190.7), within ~34 deg of straight up (|angle| p50 19, p90 30: ours'
// +-0.6 rad spread about up), the volley leaning toward the player by its
// horizontal speed ~0 within 200 px and ~25 px/s past it (8 deg; normal FB
// ~70 px/s past 350 px: 22 deg, 105 spines). Ours aimed them at the player.
constexpr double SPINE_LEAN_FROM = 200. * 512, SPINE_LEAN_DEG = 8., SPINE_LEAN_DEG_NORMAL = 22.;
// MEASURED: a normal FB spiner's volley is 3 spines (37/37), the Elite's 5
// (294/294).
constexpr int SPINES = 5, SPINES_NORMAL = 3;
// MEASURED (1899 live EFB spine MOVE laws, 2026-11-12): a spine's launch
// speed falls with its angle from straight up -- p50 by 10-degree bin, in the
// wire's units (256ths of an mp a ms; ours flew all at 25000): 5 deg 25859,
// 15 24965, 25 23633, 35 22242, 45 20590, 55 19303, 65 18557 (normal FB the
// same: p50 23761 over its angles). Between bins, linear; mp/s = wire / 0.256.
inline double spine_speed(double degrees_from_up) {
	static const double at[7] = { 25859., 24965., 23633., 22242., 20590., 19303., 18557. };
	double i = (std::fabs(degrees_from_up) - 5.) / 10.;
	if (i <= 0) return at[0] / .256;
	if (i >= 6) return at[6] / .256;
	int j = (int)i;
	return (at[j] + (at[j + 1] - at[j]) * (i - j)) / .256;
}
// MEASURED: a tunneler walks 94.2 px/s in EFB (ours 48000 mp/s, 93.75), 76.5
// in normal FB (p50 of 2236 windows, p95 79): 39168 mp/s.
constexpr double TUNNELER_SPEED_NORMAL = 39168.;
// MEASURED: a normal FB room's shots fly slower (live FB / EFB speed, p50):
// the turrets' shards 0.77 (8 FB shots), the yetikongs' balls 0.87 (23), the
// rdinos' fire heads 0.83 (3: few). Each takes its path at that pace (speed x
// k; a ball's flight time / k, its gravity x k^2).
constexpr double SHARD_PACE_NORMAL = .77, BALL_PACE_NORMAL = .87, FIRE_PACE_NORMAL = .83;
// MEASURED (205 live EFB yetikong balls, client frames, 2026-11-12): thrown
// level on its facing side at |vx| p50 117,406 mp/s whatever the player's
// distance, gravity ~174.5-178.5k; it bounces off floors and ledges (vy
// x .615, p10-p90 .43-.70, 949 bounces; vx kept) and turns back off walls
// (~x .67), and goes INTERNAL on a touchdown once its bounce has died (p50
// 4.1 s, 7 bounces; normal FB the same). Ours aimed a 1 s arc at the player
// and went BLOCKED on its first wall at p50 .2 s (USER-REPORTED: "the orange
// balls ... just dsspear"). BALL_REST is a FIT: a touchdown slower than it
// ends the ball (live last bounces p50 14.8k, earlier p10 24.6k).
constexpr double BALL_SPEED = 117000., BALL_BOUNCE = .62, BALL_BOUNCE_WALL = .67, BALL_REST = 20000.;
} // namespace game

// ---------------------------------------------------------------- enemies

static const std::map<std::string, std::string> &families() {
	static const std::map<std::string, std::string> f = { { "ice.maxethrower", "mite" }, { "ice.mrangthrower", "mite" },
		{ "ice.msworder", "mite" }, { "ice.mcharger", "mite" }, { "ice.bug", "bug" }, { "ice.tunneler", "tunneler" },
		{ "ice.iturret", "turret" }, { "ice.spiner", "spiner" }, { "ice.yetikong", "yeti" }, { "ice.rdino", "dino" },
		{ "ice.minicrossbeast", "minicross" } };
	return f;
}
static std::pair<double, double> policy(const std::string &family) {
	static const std::map<std::string, std::pair<double, double>> p = { { "mite", { 1200, 900 } }, { "bug", { 1000, 800 } },
		{ "tunneler", { 1000, 800 } }, { "turret", { 1200, 1000 } }, { "spiner", { 1200, 1000 } }, { "yeti", { 1400, 1200 } },
		{ "dino", { 1200, 900 } } };
	return p.at(family);
}

class ExplorationEnemies : public Ownership {
public:
	struct Unit {
		String vid;
		std::string family;
		bool active = false;
		double home[2];
		bool home_int[2];
		int64_t direction;
		double next, busy = 0., leg_until;
		bool has_vy = false;
		double vy = 0;
		bool has_span = false;
		double span[2];
		bool span_int[2] = { false, false };
		bool recover_anim = false;
		// game rules: a bat's flight
		double vel[2] = { 0., 0. };
		double pose_until = 0.;
	};
	struct Event {
		double at;
		int64_t owner;
		std::string kind;
		Pt target;
		int64_t angle = 0;
	};

	explicit ExplorationEnemies(ActorSession *p_host, const Dictionary &native, const Dictionary &entities, bool p_game_rules = false,
			bool p_normal = false) :
			Ownership(p_host, "_efb_enemy"), native(native), now(p_host->room_time), mites(this, p_host), projectiles(p_host),
			minicross(this, p_host), game_rules(p_game_rules), normal(p_normal) {
		Dictionary npc = ((Dictionary)entities["npc"]).duplicate(false);
		npc["acquire_px"] = (int64_t)900;
		npc["release_px"] = game_rules ? game::MITE_RELEASE : (int64_t)1200;
		npc["charge_px_s"] = 48000.0 / 256;
		if (game_rules) {
			npc["attack_cd_s"] = game::MITE_PERIOD;
		}
		mites.npc = npc;
		mites.projectile = entities["projectile"];
		mites.emit_anchors = entities.get("emit", Dictionary());
		mites.game_rules = game_rules;
	}
	Dictionary native;
	OrderedMap<int64_t, Unit> units;
	OrderedMap<int64_t, String> components;
	std::vector<Event> pending;
	double now;
	MiteAbility mites;
	Projectiles projectiles;
	MiniCrossbeasts minicross;
	bool game_rules = false;
	bool normal = false;
	// a family's wake-up and firing ranges (256-mp px)
	std::pair<double, double> ranges(const std::string &family) const {
		if (game_rules) {
			if (family == "turret") return { game::TURRET_RANGE, game::TURRET_RANGE };
			if (family == "spiner") return { game::SPINER_RANGE, game::SPINER_RANGE };
			if (family == "yeti") return { game::YETI_RANGE, game::YETI_RANGE };
			if (family == "dino") return { policy(family).first, game::DINO_FIRE };
		}
		return policy(family);
	}
	OrderedMap<std::string, int64_t> counts;
	ExplorationMechanics *mechanics = nullptr;

	void count(const std::string &key) {
		int64_t *c = counts.find(key);
		counts.set(key, (c ? *c : 0) + 1);
	}

	void prepare() override {
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			add_actor(oid);
		}
	}

	bool add_actor(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row == nullptr || row->dead || retired.count(oid)) {
			return false;
		}
		if (owned.count(oid)) {
			return true;
		}
		std::string vid = py::utf8(row->vid);
		if (vid == "ice.iturretb" || vid == "ice.fbody") {
			own(oid);
			components.set(oid, row->vid);
			return true;
		}
		auto f = families().find(vid);
		if (f == families().end()) {
			return false;
		}
		own(oid);
		row->tags.erase("_efb_mechanic");
		const std::string &family = f->second;
		Dictionary &p = row->props;
		int64_t direction = py::eq(p.get("facing", Variant()), (int64_t)180) ? -1 : 1;
		if (!p.has("facing")) {
			direction = host->rng.choice_index(2) == 0 ? -1 : 1;
		}
		Unit u;
		u.vid = row->vid;
		u.family = family;
		u.home[0] = row->pos[0];
		u.home[1] = row->pos[1];
		u.home_int[0] = row->pos_int[0];
		u.home_int[1] = row->pos_int[1];
		u.direction = direction;
		u.next = now + .8;
		u.leg_until = now + .8;
		if (family == "minicross") {
			units.set(oid, u);
			minicross.add(oid);
			return true;
		}
		if (is_mite(row->vid)) {
			units.set(oid, u);
			mites.add(oid);
		} else {
			if (family == "bug" || family == "tunneler") {
				stop_motion(host, oid);
			}
			if (family == "tunneler") {
				Bounds r = rect(*row);
				bool any = false;
				double best[2] = { 0, 0 };
				bool best_int[2] = { false, false };
				// (game rules: a ledge or nest it stands on is its walk too, and
				// a wall beside it stops it, below)
				for (int64_t qid : host->actors.order) {
					const Actor &q = *host->actors.find(qid);
					double qw = num(q.props.get("wmp", (int64_t)0));
					Variant tt = q.props.get("terraintype", Variant());
					bool surface = py::eq(tt, (int64_t)1) || (game_rules && py::eq(tt, (int64_t)2));
					if (surface && qw > r.w && q.pos[0] <= r.x &&
							q.pos[0] + qw >= r.x + r.w && q.pos[1] <= r.y + r.h && q.pos[1] + num(q.props.get("hmp", (int64_t)0)) > r.y) {
						double span[2] = { q.pos[0], q.pos[0] + qw - r.w };
						if (!any || span[1] - span[0] < best[1] - best[0]) {
							best[0] = span[0];
							best[1] = span[1];
							bool wint = q.props.get("wmp", (int64_t)0).get_type() == Variant::INT;
							best_int[0] = q.pos_int[0];
							best_int[1] = q.pos_int[0] && wint && row->props.get("wmp", (int64_t)0).get_type() == Variant::INT;
						}
						any = true;
					}
				}
				u.has_span = true;
				if (any) {
					u.span[0] = best[0];
					u.span[1] = best[1];
					u.span_int[0] = best_int[0];
					u.span_int[1] = best_int[1];
				} else {
					u.span[0] = r.x - 640 * 256;
					u.span[1] = r.x + 640 * 256;
					u.span_int[0] = u.span_int[1] = row->pos_int[0];
				}
				if (game_rules) {
					// MEASURED (69 live EFB tunnelers, 2026-11-12): each walks
					// its own support, wall or ledge, end to end (e.g. support
					// -96..160 px, walk -96..130 with a 48 px body) and never
					// into a wall. Ours took walls only: one on a ledge (51 of
					// 79 on the recorded floors) walked +-640 px through the
					// rock (USER-REPORTED 2026-11-12: "these guys roll into
					// walls"). A wall beside it on its row ends its walk.
					double left = -INF, right = INF;
					for (int64_t qid : host->actors.order) {
						const Actor &q = *host->actors.find(qid);
						if (!py::eq(q.props.get("terraintype", Variant()), (int64_t)1) || q.vid.is_empty()) {
							continue;
						}
						double qw = num(q.props.get("wmp", (int64_t)0)), qh = num(q.props.get("hmp", (int64_t)0));
						if (q.pos[1] >= r.y + r.h || q.pos[1] + qh <= r.y) {
							continue;
						}
						if (q.pos[0] + qw <= r.x) {
							left = pmax(left, q.pos[0] + qw);
						} else if (q.pos[0] >= r.x + r.w) {
							right = pmin(right, q.pos[0]);
						}
					}
					if (left > u.span[0]) {
						u.span[0] = left;
						u.span_int[0] = false;
					}
					if (right - r.w < u.span[1]) {
						u.span[1] = right - r.w;
						u.span_int[1] = false;
					}
					if (u.span[1] < u.span[0]) {
						u.span[0] = u.span[1] = r.x;
					}
				}
			}
			units.set(oid, u);
		}
		return true;
	}

	void attack(int64_t oid, int64_t anim, int64_t ms) {
		Actor *row = host->actor(oid);
		presentation_of(host)->attack(oid, row->vid, anim, ms, repr(now));
		count("attacks");
	}

	Pt anchor(int64_t oid, const String &vid, std::optional<double> angle_in = std::nullopt) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		Dictionary props = host->template_props(vid);
		Variant facing = row->props.get("facing", (int64_t)0);
		String key = row->vid + " -> " + vid + " facing" + py::to_str(facing);
		Dictionary offsets = native["emissionOffsets"];
		Variant fitted = offsets.get(key, Variant());
		if (py::truthy(fitted)) {
			Array median = ((Dictionary)fitted)["medianOffset"];
			return { row->pos[0] + num(median[0]), row->pos[1] + num(median[1]) };
		}
		double angle = radians(angle_in ? *angle_in : num(facing));
		return { r.x + r.w / 2 + std::cos(angle) * 2048 - num(props.get("wmp", (int64_t)0)) / 2,
			r.y + r.h / 2 + std::sin(angle) * 2048 - num(props.get("hmp", (int64_t)0)) / 2 };
	}

	void weapon(int64_t oid, Unit &u, const PlayerState *target) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		const std::string &family = u.family;
		if (now >= u.busy && u.recover_anim) {
			attack(oid, 0, 1122);
			u.recover_anim = false;
		}
		if (target == nullptr || now < u.next) {
			return;
		}
		Pt point{ (double)target->cx(), (double)target->cy() };
		double distance = dist(point.x, point.y, r.x + r.w / 2, r.y + r.h / 2);
		if (distance > ranges(family).second * 256) {
			return;
		}
		int64_t side = point.x >= r.x + r.w / 2 ? 0 : 180;
		if (family == "turret") {
			int64_t angle = py::mod(py::round(degrees(std::atan2(point.y - r.y - r.h / 2, point.x - r.x - r.w / 2))), (int64_t)360);
			prop(host, oid, "facing", angle);
			attack(oid, 1, 1000);
			pending.push_back({ now + .594, oid, "shard", point, angle });
			u.next = now + (game_rules ? game::TURRET_PERIOD : 2.2);
		} else if (family == "spiner") {
			int64_t anim = point.y < r.y + r.h / 2 - 30 * 256 ? 1 : 2;
			int64_t duration = anim == 1 ? 924 : 990;
			prop(host, oid, "facing", side);
			attack(oid, anim, duration);
			pending.push_back({ now + (double)duration / 1000, oid, "spines", point });
			u.next = now + 3.;
		} else if (family == "yeti") {
			prop(host, oid, "facing", side);
			attack(oid, 1, 1056);
			pending.push_back({ now + .792, oid, "throwball", point });
			u.next = now + (game_rules ? (normal ? game::YETI_PERIOD_NORMAL : game::YETI_PERIOD) : 3.);
		} else if (family == "dino") {
			prop(host, oid, "facing", side);
			attack(oid, 4, 1914);
			pending.push_back({ now + .462, oid, "flame", point });
			u.next = now + 3.1;
			u.busy = now + 1.914;
			u.recover_anim = true;
		}
	}

	void emit(const Event &event) {
		int64_t oid = event.owner;
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return;
		}
		Bounds r = rect(*row);
		Pt point = event.target;
		if (event.kind == "spines") {
			double angle = std::atan2(point.y - r.y - r.h / 2, point.x - r.x - r.w / 2);
			int count = 5;
			if (game_rules) {
				// lobbed up, leaning toward the player past 200 px (game::SPINE_LEAN_*)
				double dx = point.x - (r.x + r.w / 2);
				double lean = std::fabs(dx) > game::SPINE_LEAN_FROM ? radians(normal ? game::SPINE_LEAN_DEG_NORMAL : game::SPINE_LEAN_DEG) : 0.;
				angle = -3.141592653589793 / 2 + (dx >= 0 ? lean : -lean);
				count = normal ? game::SPINES_NORMAL : game::SPINES;
			}
			for (int index = 0; index < count; index++) {
				double a = angle + host->rng.uniform(-.6, .6);
				double ox = r.x + host->rng.uniform(0, pmax(0, r.w - 6144));
				double oy = r.y + host->rng.uniform(-8192, r.h / 3);
				double speed = game_rules ? game::spine_speed(degrees(a + 3.141592653589793 / 2)) : 97656.25;
				projectiles.spawn("ice.spine", ox, oy, std::cos(a) * speed, std::sin(a) * speed, oid, 97656.25, 2.5,
						Dictionary(), index == 0, game_rules);
			}
		} else if (event.kind == "shard") {
			double angle = radians((double)event.angle);
			Pt origin = anchor(oid, "ice.shard", (double)event.angle);
			double speed = 39062.5 * (game_rules && normal ? game::SHARD_PACE_NORMAL : 1.);
			projectiles.spawn("ice.shard", origin.x, origin.y, std::cos(angle) * speed, std::sin(angle) * speed, oid);
		} else if (event.kind == "throwball") {
			Pt origin = anchor(oid, "ice.throwball");
			double pace = game_rules && normal ? game::BALL_PACE_NORMAL : 1.;
			double flight = 1. / pace, gravity = 180000. * pace * pace;
			if (game_rules) {
				// thrown level on its facing side, bouncing (game::BALL_*); no
				// lifetime prop, as live; the server ends it after 15 s at most
				// (INFERRED: live's INTERNAL ends reach 13.3 s)
				bool left = py::eq(row->props.get("facing", (int64_t)0), (int64_t)180);
				// a yetikong flush against a wall or slope: the ball starts
				// out of the rock, on its thrower's side (as an axe does); in
				// it, it wedged or fell out of the room (8 of 131 in replay)
				Dictionary tp = host->template_props("ice.throwball");
				double bw = num(tp.get("wmp", (int64_t)0)), bh = num(tp.get("hmp", (int64_t)0));
				for (const ActorSession::Solid &s : solids(host)) {
					double ox = pmin(origin.x + bw, s.x + s.w) - pmax(origin.x, s.x), oy = pmin(origin.y + bh, s.y + s.h) - pmax(origin.y, s.y);
					if (ox > 0 && oy > 0 && ox < oy) {
						origin.x = left ? pmax(origin.x, s.x + s.w) : pmin(origin.x, s.x - bw);
					}
				}
				int64_t ball = projectiles.spawn("ice.throwball", origin.x, origin.y, (left ? -1. : 1.) * game::BALL_SPEED * pace, 0., oid, gravity);
				Projectiles::Shot *shot = projectiles.shots.find(ball);
				if (shot != nullptr) {
					shot->bounce = true;
					shot->floor_e = game::BALL_BOUNCE;
					shot->wall_e = game::BALL_BOUNCE_WALL;
					shot->rest_vy = game::BALL_REST * pace;
					shot->expiry = host->room_time + 15.;
				}
			} else {
				double vx = pmax(-117000. * pace, pmin(117000. * pace, (point.x - origin.x) / flight));
				double vy = (point.y - origin.y - .5 * gravity * (flight * flight)) / flight;
				projectiles.spawn("ice.throwball", origin.x, origin.y, vx, vy, oid, gravity, 8.);
			}
		} else if (event.kind == "flame") {
			Pt origin = anchor(oid, "ice.fhead");
			double angle = std::atan2(point.y - origin.y, point.x - origin.x);
			if (game_rules) {
				// along the rdino's facing, 3 degrees down (game::FIRE_DROOP_DEG)
				bool left = py::eq(row->props.get("facing", (int64_t)0), (int64_t)180);
				angle = radians(left ? 180. - game::FIRE_DROOP_DEG : game::FIRE_DROOP_DEG);
			}
			double fire = 58593.75 * (game_rules && normal ? game::FIRE_PACE_NORMAL : 1.);
			int64_t head = projectiles.spawn("ice.fhead", origin.x, origin.y, std::cos(angle) * fire, std::sin(angle) * fire, oid, 0., 8.);
			int64_t parent = head;
			for (int i = 0; i < 3; i++) {
				Dictionary relative;
				relative["objid"] = parent;
				Dictionary follow;
				follow["maxdist"] = (int64_t)32;
				Dictionary m;
				m["relativeto"] = relative;
				m["follow"] = follow;
				Dictionary changes;
				changes["move"] = m;
				int64_t child = host->create("ice.fbody", origin.x, origin.y, head, changes);
				own(child);
				components.set(child, "ice.fbody");
				host->actor(child)->tags["_efb_flame_head"] = head;
				parent = child;
			}
		}
	}

	void bug(int64_t oid, Unit &u, double dt) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		if (now >= u.leg_until) {
			u.leg_until = now + host->rng.uniform(.6, 1.1);
			u.has_vy = true;
			u.vy = host->rng.uniform(-16000., 16000.);
			if (r.y < u.home[1] - 160 * 256) {
				u.vy = std::fabs(u.vy);
			} else if (r.y > u.home[1] + 160 * 256) {
				u.vy = -std::fabs(u.vy);
			}
		}
		double vy = u.has_vy ? u.vy : 0.;
		double vx = (double)u.direction * std::sqrt(pmax(0, 32500. * 32500. - vy * vy));
		Pt end{ r.x + vx * dt, r.y + vy * dt };
		auto hit = swept(host, { r.x, r.y }, end, r.w, r.h, { oid });
		if (hit) {
			double f = pmax(0, hit->first - 1e-6);
			end = { r.x + (end.x - r.x) * f, r.y + (end.y - r.y) * f };
			u.direction *= -1;
			u.leg_until = now;
		}
		move(host, oid, end.x, end.y, dt, std::fabs(vy) > 12000 ? (int64_t)3 : (int64_t)2, u.direction > 0 ? (int64_t)0 : (int64_t)180);
	}

	// game rules: a bat flies at the nearest player (game::BAT_*)
	void bat(int64_t oid, Unit &u, double dt, const PlayerState *target) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		double cx = r.x + r.w / 2, cy = r.y + r.h / 2;
		if (target != nullptr && dist((double)target->cx(), (double)target->cy(), cx, cy) <= game::BAT_STEER) {
			double dx = (double)target->cx() - cx, dy = (double)target->cy() - cy, d = py::hypot(dx, dy);
			if (d > 0) {
				u.vel[0] += game::BAT_ACCEL * dt * dx / d;
				u.vel[1] += game::BAT_ACCEL * dt * dy / d;
			}
			prop(host, oid, "facing", dx >= 0 ? (int64_t)0 : (int64_t)180);
		}
		double speed = py::hypot(u.vel[0], u.vel[1]);
		if (speed > game::BAT_SPEED) {
			u.vel[0] *= game::BAT_SPEED / speed;
			u.vel[1] *= game::BAT_SPEED / speed;
		}
		// a wall stops the part of the flight that runs into it (the bat slides)
		Pt end{ r.x + u.vel[0] * dt, r.y + u.vel[1] * dt };
		if (swept(host, { r.x, r.y }, end, r.w, r.h, { oid })) {
			double nx = r.x, ny = r.y;
			if (swept(host, { r.x, r.y }, { end.x, r.y }, r.w, r.h, { oid })) {
				u.vel[0] = 0.;
			} else {
				nx = end.x;
			}
			if (swept(host, { nx, r.y }, { nx, end.y }, r.w, r.h, { oid })) {
				u.vel[1] = 0.;
			} else {
				ny = end.y;
			}
			end = { nx, ny };
		}
		Variant pose;
		if (now + 1e-9 >= u.pose_until) {
			pose = py::eq(row->props.get("pose", Variant()), (int64_t)2) ? (int64_t)3 : (int64_t)2;
			u.pose_until = now + host->rng.uniform(game::BAT_POSE_MIN, game::BAT_POSE_MAX);
		}
		move(host, oid, end.x, end.y, dt, pose);
	}

	void tunneler(int64_t oid, Unit &u, double dt) {
		Actor *row = host->actor(oid);
		Bounds r = rect(*row);
		double lo = u.span[0], hi = u.span[1];
		double nx = r.x + (double)u.direction * (game_rules && normal ? game::TUNNELER_SPEED_NORMAL : 48000.) * dt;
		if (nx < lo || nx > hi) {
			nx = pmax(lo, pmin(hi, nx));
			u.direction *= -1;
		}
		move(host, oid, nx, u.home[1], dt, (int64_t)5, u.direction > 0 ? (int64_t)0 : (int64_t)180);
	}

	void follow() {
		for (int64_t oid : std::vector<int64_t>(components.order)) {
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				components.pop(oid);
				continue;
			}
			Variant mv = row->props.get("move", Variant());
			Dictionary m = py::truthy(mv) ? (Dictionary)mv : Dictionary();
			Variant relative = m.get("relativeto", Dictionary());
			Variant parent_v = relative.get_type() == Variant::DICTIONARY ? ((Dictionary)relative).get("objid", Variant()) : Variant();
			Actor *parent = (parent_v.get_type() == Variant::INT) ? host->actor((int64_t)parent_v) : nullptr;
			if (parent == nullptr) {
				if (row->tag("_efb_flame_head").get_type() != Variant::NIL) {
					retire(oid, "INTERNAL");
				}
				continue;
			}
			int64_t target[2] = { py::round(parent->pos[0]), py::round(parent->pos[1]) };
			if (py::truthy(m.get("follow", Variant()))) {
				int64_t dx = (((int64_t)row->pos[0]) >> 8) - (target[0] >> 8);
				int64_t dy = (((int64_t)row->pos[1]) >> 8) - (target[1] >> 8);
				int64_t distance = dx * dx + dy * dy;
				int64_t maximum = py::to_int(((Dictionary)m["follow"]).get("maxdist", (int64_t)0));
				if (distance > maximum * maximum) {
					int64_t root = (int64_t)std::sqrt((double)distance);
					while (root * root > distance) {
						root--;
					}
					while ((root + 1) * (root + 1) <= distance) {
						root++;
					}
					int64_t scale = py::floordiv(maximum << 10, std::max((int64_t)1, root));
					row->pos[0] = (double)(target[0] + (int64_t)((double)(dx * scale) / 1024) * 256);
					row->pos[1] = (double)(target[1] + (int64_t)((double)(dy * scale) / 1024) * 256);
					row->pos_int[0] = row->pos_int[1] = true;
				}
			} else {
				Variant to_v = m.get("to", Variant());
				Dictionary to = py::truthy(to_v) ? (Dictionary)to_v : Dictionary();
				row->pos[0] = (double)target[0] + num(to.get("xmp", (int64_t)0));
				row->pos[1] = (double)target[1] + num(to.get("ymp", (int64_t)0));
			}
		}
	}

	void step(double dt) override;

	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native_flag = false) override {
		if (retired.count(oid)) {
			return;
		}
		Actor *dying = host->actor(oid);
		if (game_rules && dying != nullptr && dying->vid == "ice.iturret") {
			// its ice.iturretb (game::TURRET_BASE_OFFSET) goes in the same update
			double tx = dying->pos[0], ty = dying->pos[1];
			for (int64_t base : std::vector<int64_t>(components.order)) {
				Actor *b = host->actor(base);
				if (b != nullptr && b->vid == "ice.iturretb" && std::fabs(b->pos[0] + game::TURRET_BASE_OFFSET - tx) < 256 &&
						std::fabs(b->pos[1] + game::TURRET_BASE_OFFSET - ty) < 256) {
					retire(base, "INTERNAL");
				}
			}
		}
		units.pop(oid);
		components.pop(oid);
		mites.forget(oid);
		minicross.forget(oid);
		std::vector<Event> keep;
		for (auto &e : pending) {
			if (e.owner != oid) {
				keep.push_back(e);
			}
		}
		pending = keep;
		for (int64_t child : std::vector<int64_t>(host->actors.order)) {
			Actor *row = host->actor(child);
			if (child != oid && row != nullptr && py::eq(row->tag("_efb_flame_head"), oid)) {
				retire(child, "INTERNAL");
			}
		}
		Ownership::retire(oid, reason, native_flag);
	}

	bool feedback(const Dictionary &event) override {
		if (projectiles.feedback(event)) {
			return true;
		}
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		return feedback_owned(event, units.has(oid));
	}

	bool expire(int64_t oid) override {
		if (minicross.expire(oid)) {
			return true;
		}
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
		Dictionary out;
		out["alive"] = (int64_t)units.size();
		OrderedMap<std::string, int64_t> fam;
		for (int64_t oid : units.order) {
			const std::string &f = units.find(oid)->family;
			int64_t *c = fam.find(f);
			fam.set(f, (c ? *c : 0) + 1);
		}
		Dictionary families_out;
		for (auto &k : fam.order) {
			families_out[py::str(k)] = *fam.find(k);
		}
		out["families"] = families_out;
		out["components"] = (int64_t)components.size();
		int64_t flying = 0;
		for (int64_t oid : mites.actors.order) {
			flying += mites.actors.find(oid)->kind != "npc" ? 1 : 0;
		}
		out["projectiles"] = (int64_t)projectiles.shots.size() + flying;
		Dictionary counts_out;
		for (auto &k : counts.order) {
			counts_out[py::str(k)] = *counts.find(k);
		}
		out["counts"] = counts_out;
		if (minicross.seen) {
			out["minicrossbeasts"] = minicross.status();
		}
		out["policyEvidence"] = "D native fields/actions/batches/FOLLOW; existing Ice mite capabilities; FIT speed/anchors; decision gates/navigation SIM";
		return out;
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		own_terrain_ids(terrain, out);
		auto add = [&](int64_t v) {
			if (terrain.count(v)) {
				out.insert(v);
			}
		};
		for (int64_t oid : units.order) {
			add(oid);
			const Unit &u = *units.find(oid);
			for (int i = 0; i < 2; i++) {
				if (u.home_int[i]) {
					add((int64_t)u.home[i]);
				}
				if (u.has_span && u.span_int[i]) {
					add((int64_t)u.span[i]);
				}
			}
		}
		for (int64_t oid : components.order) {
			add(oid);
		}
		for (const Event &e : pending) {
			add((int64_t)e.target.x);
			add((int64_t)e.target.y);
		}
	}
};

void Projectiles::retire(int64_t oid, const Variant &reason, bool native) {
	shots.pop(oid);
	for (int64_t child : std::vector<int64_t>(host->actors.order)) {
		Actor *row = host->actor(child);
		if (row != nullptr && py::eq(row->tag("_efb_flame_head"), oid)) {
			host->enemies ? static_cast<ExplorationEnemies *>(host->enemies.get())->retire(child, "INTERNAL") : void();
		}
	}
	Ownership::retire(oid, reason, native);
}

MiteAbility::MiteAbility(ExplorationEnemies *p_controller, ActorSession *p_host) : controller(p_controller), host(p_host) {}

MiteAbility::A &MiteAbility::create_shot(const std::string &kind, const String &vid, double x, double y, int64_t owner, int64_t sign) {
	Dictionary props = host->template_props(vid);
	props["move"] = zero_move();
	if (game_rules) {
		// MEASURED live: an axe's FACING is only 0 or 180 (a right throw none)
		props["facing"] = sign >= 0 ? (int64_t)0 : (int64_t)180;
	}
	int64_t oid = host->create(vid, x * 256, y * 256, owner, props);
	controller->own(oid);
	host->actor(oid)->tags["_efb_mite_projectile"] = true;
	A a;
	a.id = oid;
	a.kind = kind;
	a.vid = vid;
	a.pos[0] = x;
	a.pos[1] = y;
	a.size[0] = num(props.get("wmp", (int64_t)0)) / 256;
	a.size[1] = num(props.get("hmp", (int64_t)0)) / 256;
	a.vel[0] = a.vel[1] = 0.;
	a.hp = props.get("hitpoints", Variant());
	a.facing = game_rules && sign < 0 ? 180 : 0;
	a.pose = 1;
	a.born = time;
	a.expiry = INF;
	a.owner = owner;
	a.sign = sign;
	return actors.set(oid, a);
}

// IceBossController._projectile for axe / rang
void MiteAbility::projectile_from(A &owner, const std::string &kind) {
	int64_t sign = owner.facing == 0 ? 1 : -1;
	String vid = kind == "axe" ? "ice.maxe" : "ice.mrang";
	Dictionary templates = host->pack->dynamic_templates();
	Dictionary t = templates[vid];
	double w = num(t.get("wmp", (int64_t)0)) / 256, h = num(t.get("hmp", (int64_t)0)) / 256;
	String key = owner.vid + ":" + py::str(kind);
	double dx, dy;
	if (emit_anchors.has(key)) {
		Array anchor = emit_anchors[key];
		dx = num(anchor[0]);
		dy = num(anchor[1]);
	} else {
		dx = owner.size[0] / 2 + 12;
		dy = -owner.size[1] * .62;
	}
	double x = owner.pos[0] + owner.size[0] / 2 + (double)sign * dx - w / 2;
	double y = owner.pos[1] + owner.size[1] + dy - h / 2;
	if (game_rules) {
		// MEASURED live (2026-11-12): an axe thrown at a wall beside its
		// thrower is created flush with the wall's face (thrower 184: x
		// 663552 = the wall's 679936 - the axe's 16384) and turns back; ours
		// was made 6144 mp inside the wall and flew on through it
		// (USER-REPORTED: "the axe throwers can throw their axes through
		// walls"). A side wall only: live leaves one started in a ceiling.
		for (const Bounds &s : solid_rects) {
			double ox = pmin(x + w, s.x + s.w) - pmax(x, s.x), oy = pmin(y + h, s.y + s.h) - pmax(y, s.y);
			if (ox > 0 && oy > 0 && ox < oy) {
				x = sign > 0 ? pmin(x, s.x - w) : pmax(x, s.x + s.w);
			}
		}
	}
	int64_t owner_id = owner.id;
	A &a = create_shot(kind, vid, x, y, owner_id, sign);
	a.expiry = time + num(projectile["axe_life_s"]);
	a.vel[0] = (double)sign * num(projectile[kind == "axe" ? "axe_px_s" : "rang_px_s"]);
	a.vel[1] = kind == "axe" ? -num(projectile["axe_up_px_s"]) : 0;
	set_facing(a, sign);
	shots += 1;
	emit_sound(a.id, kind == "axe" ? "ice.genaxe" : "ice.genrang");
}

void MiteAbility::remove(int64_t oid, const Variant &reason) {
	if (retired.count(oid)) {
		return;
	}
	retired.insert(oid);
	actors.pop(oid);
	controller->retire(oid, reason);
}

// IceBossController._npc_tick
void MiteAbility::npc_tick(A &a, double dt) {
	auto goal = target(a, a.aggro ? num(npc["release_px"]) : num(npc["acquire_px"]));
	bool busy = time < a.until;
	if (busy) {
		if (a.action != "charge") {
			a.vel[0] = 0;
		}
	} else {
		a.aggro = goal.has_value();
		a.vel[0] = 0;
		a.action = "idle";
		set_pose(a, 4);
		if (goal) {
			int64_t sign = goal->x >= center(a).x ? 1 : -1;
			set_facing(a, sign);
			if (time >= a.next_attack) {
				a.next_attack = time + num(npc["attack_cd_s"]);
				String vid = a.vid;
				if (vid == "ice.maxethrower" || vid == "ice.mrangthrower") {
					anim(a, 3, 2.64);
					a.until = time + 2.64;
					a.action = "throw";
					pending.push_back({ time + 1.782, vid == "ice.maxethrower" ? "axe" : "rang", a.id });
				} else if (vid == "ice.msworder") {
					Pt c = center(a);
					double dx = std::fabs(goal->x - c.x), dy = goal->y - c.y;
					double angle = std::fabs(dy) <= num(npc["spear_level_tolerance_px"]) ? 0 : degrees(std::atan2(dy, dx));
					int64_t which = angle < -30 ? 5 : angle > 30 ? 6 : 4;
					anim(a, which, .99);
					emit_sound(a.id, "ice.msswing");
					a.until = time + .99;
					a.action = "spear";
				} else if (vid == "ice.mcharger") {
					a.until = time + num(npc["charge_s"]);
					a.action = "charge";
					a.vel[0] = (double)sign * num(npc["charge_px_s"]);
					set_pose(a, 5);
				}
			}
		}
	}
	ground(a, dt);
	if (!a.grounded) {
		set_pose(a, 1);
	}
}

void MiteAbility::step(double dt, const std::set<int64_t> &active) {
	geometry();
	players.clear();
	int64_t index = 0;
	for (const PlayerState *p : live_players(host)) {
		players.push_back({ index++, { (double)p->cx() / 256, (double)p->cy() / 256 } });
	}
	const double tick = 1.0 / 120;
	remainder += dt;
	while (remainder + 1e-10 >= tick) {
		remainder -= tick;
		time += tick;
		auto ready = pending;
		pending.clear();
		for (auto &[when, kind, oid] : ready) {
			if (when > time + 1e-9) {
				pending.push_back({ when, kind, oid });
				continue;
			}
			A *owner = actors.find(oid);
			if (owner != nullptr && target(*owner, num(npc["release_px"]))) {
				projectile_from(*owner, kind);
			}
		}
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			A *a = actors.find(oid);
			if (a == nullptr) {
				continue;
			}
			if (!host->actors.has(oid)) {
				actors.pop(oid);
				continue;
			}
			if (a->kind == "npc") {
				if (active.count(oid)) {
					npc_tick(*a, tick);
				} else {
					a->vel[0] = 0.;
					ground(*a, tick);
				}
			} else if (host->wire_lifetime_due(oid) == 1) {
				remove(oid, "LIFETIME");
			} else {
				flying(oid, tick);
			}
		}
	}
	for (int64_t oid : std::vector<int64_t>(actors.order)) {
		A *a = actors.find(oid);
		if (a == nullptr || !host->actors.has(oid)) {
			continue;
		}
		move(host, oid, a->pos[0] * 256, a->pos[1] * 256, dt);
		if (a->kind == "rang" || (a->kind == "axe" && !game_rules)) {
			int64_t facing = a->stuck ? a->facing : py::mod(py::round(degrees(std::atan2(a->vel[1], a->vel[0]))), (int64_t)360);
			prop(host, oid, "facing", facing);
		}
	}
}

// ---------------------------------------------------------------- mechanics

static bool is_mechanism(const String &vid) {
	static const std::set<std::string> m = { "ice.sambush", "ice.lambush", "ice.miteball", "ice.dwall", "ice.fwall", "ice.cnest",
		"ice.wledge", "ice.track", "ice.ddebris" };
	return m.count(py::utf8(vid)) > 0;
}

class ExplorationMechanics : public Ownership {
public:
	struct State {
		String vid;
		std::string phase = "idle";
		bool used = false;
		bool has_child = false;
		int64_t child = 0;
		double next = 0.;
		bool has_hide = false;
		double hide_at = 0;
		bool has_body = false;
		Body body;
		String species;
		bool has_landed = false;
		double landed_at = 0;
		bool hatched = false;
	};
	struct Event {
		double at;
		int64_t owner;
		std::string kind;
	};

	explicit ExplorationMechanics(ActorSession *p_host, bool p_game_rules = false) :
			Ownership(p_host, "_efb_mechanic"), now(p_host->room_time), projectiles(p_host), game_rules(p_game_rules) {
		projectiles.tag = "_efb_mechanic_projectile";
	}
	bool game_rules = false;
	OrderedMap<int64_t, State> states;
	OrderedMap<int64_t, NativeTrack> tracks;
	std::vector<Event> pending;
	double now;
	Projectiles projectiles;
	bool has_clock = false;
	int64_t physics_clock = 0;
	OrderedMap<int64_t, MiteAbility::PlatformDelta> platform_deltas;
	// platform_deltas' (old, new) positions as Python ints (dynamic_ids)
	ExplorationEnemies *enemies = nullptr;
	// the game's run: a trap's hidden trigger box is spent (TRIGGER 0) on the
	// first player in it, as retail (fullrun_trap_triggers.h; FB 25, EFB 71
	// boxes). Reference transcripts keep theirs.
	TrapTriggers trap_triggers;

	void prepare() override {
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			add_actor(oid);
		}
		if (game_rules) {
			trap_triggers.prepare(host);
		}
	}

	bool add_actor(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row == nullptr || row->dead || row->tagged("_efb_enemy") || retired.count(oid)) {
			return false;
		}
		if (owned.count(oid)) {
			return true;
		}
		if (!is_mechanism(row->vid)) {
			return false;
		}
		own(oid);
		State state;
		state.vid = row->vid;
		Variant mv = row->props.get("move", Variant());
		if (row->vid != "ice.miteball" && py::truthy(mv) && !py::truthy(((Dictionary)mv).get("relativeto", Variant()))) {
			tracks.set(oid, NativeTrack{ { row->pos[0], row->pos[1] }, py::deepcopy(mv), 0 });
		}
		if (row->vid == "ice.miteball") {
			Bounds r = rect(*row);
			state.has_body = true;
			state.body = Body{ r.x, r.y, r.w, r.h, 0., false };
			state.species = py::str(MITES_SORTED[(size_t)host->rng.choice_index((int64_t)MITES_SORTED.size())]);
			row->props["move"] = zero_move();
		}
		states.set(oid, state);
		return true;
	}

	void pre_physics(double dt) {
		int64_t clock = host->wire_end_ms;
		if (has_clock && clock == physics_clock) {
			return;
		}
		has_clock = true;
		physics_clock = clock;
		platform_deltas = OrderedMap<int64_t, MiteAbility::PlatformDelta>();
		for (int64_t oid : std::vector<int64_t>(tracks.order)) {
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				tracks.pop(oid);
				continue;
			}
			Pt old{ row->pos[0], row->pos[1] };
			Pt now_at = tracks.find(oid)->position(host, clock);
			if (old.x != now_at.x || old.y != now_at.y) {
				row->pos[0] = now_at.x;
				row->pos[1] = now_at.y;
				row->pos_int[0] = row->pos_int[1] = false;
				if (is_terrain(*row)) {
					changed(host);
					platform_deltas.set(oid, { old, now_at, row->w(), row->h() });
				}
			}
		}
	}

	void start_warning(int64_t oid, State &state) {
		Actor *row = host->actor(oid);
		String vid = row->vid;
		bool small = vid == "ice.sambush";
		state.used = true;
		state.phase = "warning";
		state.has_hide = true;
		state.hide_at = now + (small ? 1.65 : .9);
		if (game_rules) {
			// a spent trap is removed, the large one's wall comes sooner (game::*)
			state.hide_at = now + (small ? game::SAMBUSH_GONE : game::LAMBUSH_GONE);
		}
		prop(host, oid, "draw", true);
		presentation_of(host)->attack(oid, vid, small ? 1 : 0, small ? 1650 : 900, repr(now));
		pending.push_back({ now + (small ? 1.056 : game_rules ? game::LAMBUSH_WALL : .9), oid, small ? "egg" : "barrier" });
	}

	void egg(int64_t owner) {
		Actor *row = host->actor(owner);
		Bounds r = rect(*row);
		Variant facing = row->props.get("facing", (int64_t)270);
		Dictionary props = host->template_props("ice.miteball");
		double bw = num(props["wmp"]), bh = num(props["hmp"]);
		bool up = py::eq(facing, (int64_t)90);
		double px = r.x + r.w / 2 - bw / 2, py_ = up ? r.y : r.y + r.h - bh;
		Dictionary changes;
		changes["move"] = zero_move();
		int64_t child = host->create("ice.miteball", px, py_, owner, changes);
		add_actor(child);
		State *state = states.find(child);
		state->body.vy = up ? 0. : -117760.;
		presentation_of(host)->effect_created(owner, "ice.sambush");
		State *site = states.find(owner);
		if (site != nullptr) {
			site->has_child = true;
			site->child = child;
		}
	}

	void barrier(int64_t owner) {
		Actor *row = host->actor(owner);
		Bounds r = rect(*row);
		if (!py::eq(row->props.get("facing", (int64_t)0), (int64_t)90)) {
			return;
		}
		int64_t child = host->create("ice.dwall", r.x + 8192, r.y - 49152, owner);
		add_actor(child);
		State *wall = states.find(child);
		Actor *made = host->actor(child);
		if (game_rules && wall != nullptr && made != nullptr) {
			// it drops to the floor (game::WALL_GRAVITY)
			Bounds w = rect(*made);
			wall->has_body = true;
			wall->body = Body{ w.x, w.y, w.w, w.h, 0., false };
		}
		State *site = states.find(owner);
		if (site != nullptr) {
			site->has_child = true;
			site->child = child;
		}
		presentation_of(host)->effect_created(owner, "ice.lambush");
	}

	void hatch(int64_t oid, State &state);

	void step(double dt) override {
		now = host->room_time;
		pre_physics(dt);
		if (game_rules) {
			trap_triggers.step(host);
		}
		Terrain terrain;
		for (int64_t oid : host->actors.order) {
			const Actor &row = *host->actors.find(oid);
			if (is_terrain(row)) {
				terrain.add(oid, row.props, row.pos[0], row.pos[1]);
			}
		}
		for (int64_t oid : std::vector<int64_t>(states.order)) {
			State *state = states.find(oid);
			if (state == nullptr) {
				continue;
			}
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				states.pop(oid);
				continue;
			}
			Bounds r = rect(*row);
			String vid = state->vid;
			const PlayerState *target = nearest(host, r.x + r.w / 2, r.y + r.h / 2);
			if (vid == "ice.sambush" || vid == "ice.lambush") {
				double reach = game_rules ? game::TRAP_RANGE : 480 * 256;
				if (!state->used && target != nullptr && dist((double)target->cx(), (double)target->cy(), r.x + r.w / 2, r.y + r.h / 2) <= reach) {
					start_warning(oid, *state);
				}
				if (state->has_hide && now >= state->hide_at) {
					state->has_hide = false;
					if (game_rules) {
						retire(oid, "INTERNAL");
						continue;
					}
					prop(host, oid, "draw", false);
				}
			} else if (vid == "ice.miteball") {
				Body &b = state->body;
				terrain.step(b, dt, 0., 180000.);
				move(host, oid, b.x, b.y, dt, b.grounded ? (int64_t)4 : b.vy < 0 ? (int64_t)3 : (int64_t)1);
				if (b.grounded) {
					if (!state->has_landed) {
						state->has_landed = true;
						state->landed_at = now;
					} else if (now + 1e-9 >= state->landed_at + .05) {
						hatch(oid, *state);
					}
				}
			} else if (vid == "ice.dwall" && state->has_body) {
				// a large trap's wall dropping (game::WALL_GRAVITY): no pose
				// on the way, 4 once it stands
				Body &b = state->body;
				terrain.step(b, dt, 0., game::WALL_GRAVITY);
				move(host, oid, b.x, b.y, dt, b.grounded ? Variant((int64_t)4) : Variant());
				if (b.grounded) {
					state->has_body = false;
				}
			} else if (vid == "ice.ddebris" && target != nullptr && now >= state->next) {
				double px = (double)target->cx(), py_ = (double)target->cy();
				if (r.x - 48 * 256 <= px && px <= r.x + r.w + 48 * 256 && 0 < py_ - r.y && py_ - r.y < 700 * 256) {
					presentation_of(host)->attack(oid, vid, 2, 528, repr(now));
					pending.push_back({ now + .528, oid, "debris" });
					state->next = now + 5.;
				}
			}
		}
		for (const Event &event : std::vector<Event>(pending)) {
			if (event.at > now + 1e-9) {
				continue;
			}
			for (size_t i = 0; i < pending.size(); i++) {
				if (pending[i].at == event.at && pending[i].owner == event.owner && pending[i].kind == event.kind) {
					pending.erase(pending.begin() + (std::ptrdiff_t)i);
					break;
				}
			}
			Actor *row = host->actor(event.owner);
			if (row == nullptr) {
				continue;
			}
			if (event.kind == "egg") {
				egg(event.owner);
			} else if (event.kind == "barrier") {
				barrier(event.owner);
			} else {
				projectiles.spawn("ice.ddebris", row->pos[0], row->pos[1], 0., 0., event.owner, 115200., 8.);
			}
		}
		projectiles.step(dt);
	}

	void retire(int64_t oid, const Variant &reason = "INTERNAL", bool native = false) override {
		states.pop(oid);
		tracks.pop(oid);
		std::vector<Event> keep;
		for (auto &e : pending) {
			if (e.owner != oid) {
				keep.push_back(e);
			}
		}
		pending = keep;
		Ownership::retire(oid, reason, native);
	}

	bool feedback(const Dictionary &event) override {
		if (projectiles.feedback(event)) {
			return true;
		}
		return feedback_owned(event, false);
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
		Dictionary out;
		out["objects"] = (int64_t)states.size();
		out["movingPlatforms"] = (int64_t)tracks.size();
		out["projectiles"] = (int64_t)projectiles.shots.size();
		OrderedMap<std::string, int64_t> inventory;
		for (int64_t oid : states.order) {
			std::string v = py::utf8(states.find(oid)->vid);
			int64_t *c = inventory.find(v);
			inventory.set(v, (c ? *c : 0) + 1);
		}
		Dictionary inv;
		for (auto &k : inventory.order) {
			inv[py::str(k)] = *inventory.find(k);
		}
		out["inventory"] = inv;
		out["evidence"] = "D native loop platforms, warning/egg/body/450HP wall fields; outlet FIT; private watcher/proximity/RNG/debris cadence SIM";
		Array unresolved;
		unresolved.push_back("cnest is retained native terrain; no creator-proven independent spawning rule assigned");
		out["unresolved"] = unresolved;
		return out;
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		own_terrain_ids(terrain, out);
		auto add = [&](int64_t v) {
			if (terrain.count(v)) {
				out.insert(v);
			}
		};
		for (int64_t oid : states.order) {
			add(oid);
		}
		for (int64_t oid : tracks.order) {
			add(oid);
		}
		for (int64_t oid : platform_deltas.order) {
			add(oid);
		}
	}
};

void ExplorationMechanics::hatch(int64_t oid, State &state) {
	Actor *row = host->actor(oid);
	if (row == nullptr || state.hatched) {
		return;
	}
	state.hatched = true;
	Bounds r = rect(*row);
	String vid = state.species;
	Dictionary p = host->template_props(vid);
	Dictionary changes;
	changes["hitpoints"] = row->hp;
	if (game_rules) {
		changes["pose"] = (int64_t)4;
	}
	int64_t child = host->create(vid, r.x + (r.w - num(p["wmp"])) / 2, r.y + r.h - num(p["hmp"]), oid, changes);
	host->created_at_end(child);
	enemies->add_actor(child);
	MiteAbility::A *a = enemies->mites.actors.find(child);
	a->next_attack = now + .396;
	if (!game_rules) {
		a->action = "emerge";
		a->until = now + .396;
		presentation_of(host)->attack(child, vid, 1, 396, repr(now));
	}
	// (game rules) MEASURED live (511 mites hatched from a trap's ball,
	// 2026-11-12): created without a pose, the first message is POSE 4 at
	// p50 .067 s, never an animation 1; ours played animation 1 (396 ms) and
	// sent no pose, and the mite rolled in place (USER-REPORTED: "when efb
	// mobs fall out of the cieling ... they kind of roll in place for a
	// second"). Its first throw is no sooner (live p50 .416 s).
	retire(oid, "INTERNAL");
}

void ExplorationEnemies::step(double dt) {
	now = host->room_time;
	if (mechanics != nullptr) {
		mechanics->pre_physics(dt);
		mites.carry(mechanics->platform_deltas);
	}
	std::set<int64_t> active;
	for (int64_t oid : std::vector<int64_t>(units.order)) {
		Unit *u = units.find(oid);
		if (u == nullptr) {
			continue;
		}
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			units.pop(oid);
			continue;
		}
		if (u->family == "minicross") {
			continue; // MiniCrossbeasts.step: no wake-up gate (a fresh room's walks at once)
		}
		Bounds r = rect(*row);
		const PlayerState *target = nearest(host, r.x + r.w / 2, r.y + r.h / 2);
		double gate = ranges(u->family).first;
		if (!u->active && target != nullptr && dist((double)target->cx(), (double)target->cy(), r.x + r.w / 2, r.y + r.h / 2) <= gate * 256) {
			u->active = true;
			count("activations");
		}
		if (!u->active) {
			continue;
		}
		if (u->family == "mite") {
			active.insert(oid);
		} else if (u->family == "bug") {
			if (game_rules) {
				bat(oid, *u, dt, target);
			} else {
				bug(oid, *u, dt);
			}
		} else if (u->family == "tunneler") {
			tunneler(oid, *u, dt);
		} else {
			weapon(oid, *u, target);
		}
	}
	mites.step(dt, active);
	minicross.step(dt);
	for (const Event &event : std::vector<Event>(pending)) {
		if (now + 1e-9 >= event.at) {
			for (size_t i = 0; i < pending.size(); i++) {
				const Event &e = pending[i];
				if (e.at == event.at && e.owner == event.owner && e.kind == event.kind && e.target.x == event.target.x &&
						e.target.y == event.target.y && e.angle == event.angle) {
					pending.erase(pending.begin() + (std::ptrdiff_t)i);
					break;
				}
			}
			emit(event);
		}
	}
	projectiles.step(dt);
	follow();
}

// ---------------------------------------------------------------- session

std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error,
		bool game_rules, bool normal) {
	Archive &archive = *pack->archive;
	const Variant &native = archive.json("localserver/maps/efb_run/native_profiles.json");
	const Variant &entities = archive.json("maps/ice_boss/entities.json");
	if (!archive.error.empty()) {
		*error = archive.error;
		return nullptr;
	}
	Dictionary native_d = native, entities_d = entities;
	auto session = std::make_unique<ActorSession>(server, instance, bridge, pack, "efb_run",
			[native_d, entities_d, game_rules, normal](ActorSession *host) {
				return std::make_unique<ExplorationEnemies>(host, native_d, entities_d, game_rules, normal);
			},
			[game_rules](ActorSession *host) {
				auto mechanics = std::make_unique<ExplorationMechanics>(host, game_rules);
				auto *enemies = static_cast<ExplorationEnemies *>(host->enemies.get());
				enemies->mechanics = mechanics.get();
				mechanics->enemies = enemies;
				return mechanics;
			},
			[](ActorSession *host) { return std::make_unique<EfbPresentation>(host); });
	if (!session->error.empty()) {
		*error = session->error;
	}
	return session;
}

std::optional<double> swept_shape(double bx, double by, double bw, double bh, int64_t shape, double sx, double sy, double ex, double ey,
		double w, double h, bool penetrating, double tolerance) {
	return swept_shape(Bounds{ bx, by, bw, bh }, shape, Pt{ sx, sy }, Pt{ ex, ey }, w, h, penetrating, tolerance);
}
std::optional<double> surface(double bx, double by, double bw, double bh, int64_t shape, double x, double width, bool upper) {
	return surface(Bounds{ bx, by, bw, bh }, shape, x, width, upper);
}

} // namespace efb
} // namespace fullrun
