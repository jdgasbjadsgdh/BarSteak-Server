// The Elite Fire Forest's exploration rooms, in C++
// (research/docs/FULL_RUN_NATIVE_PORT.md): localserver/maps/eff_run/physics.py,
// presentation.py, mechanics.py, enemies.py (with its _Fauna over the Forest
// controller's frog/bug law), and the worker's own EFF policies
// (game/runtime/eff_capture_policy.py MeasuredFauna / MeasuredForestEnemies,
// full_map_worker.py install_eff_flyer_walls and install_eff_drop_policy).
// Arithmetic in the Python's order, in doubles.

#include "fullrun_eff_live.h"

#include "fullrun_gen.h"
#include "fullrun_snapshot.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <limits>
#include <optional>

using namespace godot;

namespace fullrun {
namespace eff {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();

double num(const Variant &v) { return gen::num(v); }
Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double pmax(double a, double b) { return b > a ? b : a; }
double pmin(double a, double b) { return b < a ? b : a; }
double dist(double ax, double ay, double bx, double by) { return py::hypot(ax - bx, ay - by); }
std::string repr(double x) { return py::float_repr(x); }
std::string repr(int64_t x) { return std::to_string(x); }

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

double w_of(const Actor &row) { return num(pget(row.props, "wmp")); }
double h_of(const Actor &row) { return num(pget(row.props, "hmp")); }
bool kind_is(const Actor &row, int64_t kind) { return py::eq(pget(row.props, "terraintype", Variant()), kind); }

// ---------------------------------------------------------------- physics

// dumb_common/physics.sweep_entry
std::optional<double> sweep_entry(const double start[2], const double end[2], const double size[2], double x, double y, double w, double h) {
	double lo = 0., hi = 1.;
	double axes[2][4] = { { start[0], end[0], x - size[0], x + w }, { start[1], end[1], y - size[1], y + h } };
	for (auto &axis : axes) {
		double a = axis[0], b = axis[1], lower = axis[2], upper = axis[3];
		double delta = b - a;
		if (std::fabs(delta) < 1e-12) {
			if (a <= lower || a >= upper) {
				return std::nullopt;
			}
			continue;
		}
		double near_ = (lower - a) / delta, far_ = (upper - a) / delta;
		lo = pmax(lo, pmin(near_, far_));
		hi = pmin(hi, pmax(near_, far_));
		if (lo > hi) {
			return std::nullopt;
		}
	}
	if (0 <= lo && lo <= 1 && hi >= 0) {
		return lo;
	}
	return std::nullopt;
}

struct Hit {
	double fraction;
	std::vector<std::string> axes;
	std::vector<std::array<double, 2>> normals;
};

// eff_run/physics.terrain_hit
std::optional<Hit> terrain_hit(const Actor &row, const double start[2], const double end[2], const double size[2], std::string *error) {
	double x = row.pos[0], y = row.pos[1], w = w_of(row), h = h_of(row);
	if (w <= 0 || h <= 0) {
		return std::nullopt;
	}
	int64_t shape = py::to_int(pget(row.props, "shapetype", (int64_t)0));
	if (shape < 0 || shape > 4) {
		*error = "Unsupported EFF native terrain shape " + std::to_string(shape);
		return std::nullopt;
	}
	if (!sweep_entry(start, end, size, x, y, w, h)) {
		return std::nullopt;
	}
	std::vector<std::array<double, 2>> v;
	switch (shape) {
		case 0: v = { { x, y }, { x + w, y }, { x + w, y + h }, { x, y + h } }; break;
		case 1: v = { { x, y + h }, { x + w, y }, { x + w, y + h } }; break;
		case 2: v = { { x, y }, { x + w, y + h }, { x, y + h } }; break;
		case 3: v = { { x, y }, { x + w, y }, { x, y + h } }; break;
		default: v = { { x, y }, { x + w, y }, { x + w, y + h } }; break;
	}
	struct Axis {
		const char *label;
		double ax, ay;
	};
	std::vector<Axis> axes = { { "x", 1, 0 }, { "y", 0, 1 } };
	if (shape) {
		axes.push_back(shape == 1 || shape == 3 ? Axis{ "diagonal", h, w } : Axis{ "diagonal", -h, w });
	}
	double sw = size[0], sh = size[1], lo = 0., hi = 1.;
	Hit out;
	for (const Axis &a : axes) {
		double values[4];
		for (size_t i = 0; i < v.size(); i++) {
			values[i] = v[i][0] * a.ax + v[i][1] * a.ay;
		}
		double offsets[4] = { 0, sw * a.ax, sh * a.ay, sw * a.ax + sh * a.ay };
		double vmin = values[0], vmax = values[0], omin = offsets[0], omax = offsets[0];
		for (size_t i = 1; i < v.size(); i++) {
			vmin = values[i] < vmin ? values[i] : vmin;
			vmax = values[i] > vmax ? values[i] : vmax;
		}
		for (int i = 1; i < 4; i++) {
			omin = offsets[i] < omin ? offsets[i] : omin;
			omax = offsets[i] > omax ? offsets[i] : omax;
		}
		double lower = vmin - omax, upper = vmax - omin;
		double origin = start[0] * a.ax + start[1] * a.ay;
		double delta = (end[0] - start[0]) * a.ax + (end[1] - start[1]) * a.ay;
		if (std::fabs(delta) < 1e-12) {
			if (origin <= lower || origin >= upper) {
				return std::nullopt;
			}
		} else {
			double p = (lower - origin) / delta, q = (upper - origin) / delta;
			double near_ = pmin(p, q), far_ = pmax(p, q);
			double magnitude = py::hypot(a.ax, a.ay);
			double sign = delta > 0 ? -1 : 1;
			std::array<double, 2> normal{ sign * a.ax / magnitude, sign * a.ay / magnitude };
			if (near_ > lo) {
				lo = near_;
				out.axes = { a.label };
				out.normals = { normal };
			} else if (near_ >= 0 && std::fabs(near_ - lo) < 1e-12) {
				out.axes.push_back(a.label);
				out.normals.push_back(normal);
			}
			hi = pmin(hi, far_);
			if (lo > hi) {
				return std::nullopt;
			}
		}
	}
	out.fraction = lo;
	return out;
}

// eff_run/physics.terrain_contact
std::optional<double> terrain_contact(const Actor &row, const double start[2], const double end[2], const double size[2], std::string *error) {
	double w = w_of(row), h = h_of(row);
	if (w <= 0 || h <= 0) {
		return std::nullopt;
	}
	if (py::to_int(pget(row.props, "shapetype", (int64_t)0)) == 0) {
		return sweep_entry(start, end, size, row.pos[0], row.pos[1], w, h);
	}
	auto hit = terrain_hit(row, start, end, size, error);
	if (!hit) {
		return std::nullopt;
	}
	return hit->fraction;
}

// eff_run/physics.floor_height
std::optional<double> floor_height(const Actor &row, double left, double right) {
	double x = row.pos[0], y = row.pos[1], w = w_of(row), h = h_of(row);
	if (!w || right <= x || left >= x + w) {
		return std::nullopt;
	}
	int64_t shape = py::to_int(pget(row.props, "shapetype", (int64_t)0));
	if (shape == 1) {
		return y + h * (1 - pmax(0, pmin(1, (pmin(right, x + w) - x) / w)));
	}
	if (shape == 2) {
		return y + h * pmax(0, pmin(1, (pmax(left, x) - x) / w));
	}
	return y;
}

} // namespace

// a ground() state dict (vy, grounded, support, support_pos, edge, gravity)
struct GroundState {
	double vy = 0.;
	bool grounded = false;
	bool has_support = false;
	int64_t support = 0;
	bool has_support_pos = false;
	double support_pos[2] = { 0, 0 };
	bool edge = false;
	double gravity = 340000.;
};

namespace {

// eff_run/physics.ground
bool ground(ActorSession *host, Actor &row, GroundState &state, double dt, double vx, bool avoid_edges = false) {
	double w = w_of(row), h = h_of(row), x = row.pos[0], y = row.pos[1], vy = state.vy;
	std::vector<Actor *> surfaces;
	for (int64_t oid : host->actors.order) {
		Actor *r = host->actors.find(oid);
		if (oid == row.id || r->dead) {
			continue;
		}
		if (r->creator == row.id && r->vid == "forest.minerrock") {
			continue;
		}
		if (!(kind_is(*r, 1) || kind_is(*r, 2)) || !(w_of(*r) > 0) || !(h_of(*r) > 0)) {
			continue;
		}
		surfaces.push_back(r);
	}
	Actor *support = state.has_support ? host->actor(state.support) : nullptr;
	if (support != nullptr && state.has_support_pos && state.grounded) {
		x += support->pos[0] - state.support_pos[0];
		y += support->pos[1] - state.support_pos[1];
	}
	double oldx = x, oldy = y, nx = x + vx * dt, feet = y + h;
	for (Actor *r : surfaces) {
		double sx = r->pos[0], sy = r->pos[1], sw = w_of(*r), sh = h_of(*r);
		int64_t shape = py::to_int(pget(r->props, "shapetype", (int64_t)0));
		if (!kind_is(*r, 1) || shape == 1 || shape == 2) {
			continue;
		}
		if (y >= sy + sh || y + h <= sy) {
			continue;
		}
		if (state.grounded && 0 <= feet - sy && feet - sy <= 32 * 256) {
			continue;
		}
		if (vx > 0 && x + w <= sx && nx + w > sx) {
			nx = sx - w;
		} else if (vx < 0 && x >= sx + sw && nx < sx + sw) {
			nx = sx + sw;
		}
	}
	if (avoid_edges && state.grounded && support != nullptr) {
		double sx = support->pos[0], sr = sx + w_of(*support);
		double center = nx + w / 2;
		if (center < sx || center > sr) {
			bool equivalent = false;
			for (Actor *r : surfaces) {
				auto f = floor_height(*r, nx, nx + w);
				if (f && std::fabs(*f - feet) <= 32 * 256) {
					equivalent = true;
					break;
				}
			}
			if (!equivalent) {
				nx = x;
				state.edge = true;
			} else {
				state.edge = false;
			}
		}
	}
	double gravity = state.gravity, cap = 160000.;
	double accelerate = pmax(0, pmin(dt, (cap - vy) / gravity));
	double ny = y + vy * accelerate + .5 * gravity * accelerate * accelerate + cap * (dt - accelerate);
	vy = pmin(cap, vy + gravity * dt);
	bool any = false;
	double best_top = 0;
	Actor *best = nullptr;
	if (vy >= 0) {
		for (Actor *r : surfaces) {
			auto top = floor_height(*r, nx, nx + w);
			if (!top) {
				continue;
			}
			auto previous_top = floor_height(*r, oldx, oldx + w);
			double step = state.grounded ? 32 * 256 : 0;
			bool crossed = previous_top && feet <= *previous_top + 1 && ny + h >= *top - 1;
			if (crossed || (feet - step - 1 <= *top && *top <= ny + h + 1)) {
				if (!any || *top < best_top) {
					best_top = *top;
					best = r;
				}
				any = true;
			}
		}
	}
	state.grounded = any;
	if (any) {
		ny = best_top - h;
		vy = 0.;
		state.has_support = true;
		state.support = best->id;
		state.has_support_pos = true;
		state.support_pos[0] = best->pos[0];
		state.support_pos[1] = best->pos[1];
	} else {
		state.has_support = false;
		state.has_support_pos = false;
		if (vy < 0) {
			for (Actor *r : surfaces) {
				double sx = r->pos[0], sy = r->pos[1], sw = w_of(*r), sh = h_of(*r);
				if (kind_is(*r, 1) && nx + w > sx && nx < sx + sw && y >= sy + sh && ny < sy + sh) {
					ny = sy + sh;
					vy = 0.;
				}
			}
		}
	}
	row.pos[0] = nx;
	row.pos[1] = ny;
	row.pos_int[0] = row.pos_int[1] = false;
	row.vel[0] = dt ? (nx - oldx) / dt : 0.;
	row.vel[1] = dt ? (ny - oldy) / dt : 0.;
	state.vy = vy;
	return std::fabs(nx - oldx - vx * dt) > 1;
}

// ---------------------------------------------------------------- presentation

class EffPresentation : public Presentation {
public:
	explicit EffPresentation(ActorSession *p_host) : host(p_host) {}
	ActorSession *host;
	std::set<std::string> seen;
	std::deque<std::string> order;

	bool once(const std::string &key) {
		if (seen.count(key)) {
			return false;
		}
		seen.insert(key);
		order.push_back(key);
		if (order.size() > 4096) {
			seen.erase(order.front());
			order.pop_front();
		}
		return true;
	}
	void body_created(int64_t oid) override {
		static const std::map<std::string, const char *> sounds = { { "forest.gtproj", "forest.gthrow" }, { "forest.gftseed", "forest.gthrow" },
			{ "forest.bcbomb", "forest.bomblaunch" }, { "forest.bdbomb", "forest.bomblaunch" }, { "forest.bcbombx", "forest.bombx" },
			{ "forest.bdbombx", "forest.firex" }, { "forest.gftfire", "forest.firex" } };
		Actor *row = host->actor(oid);
		if (row != nullptr && once("('create', " + repr(oid) + ")")) {
			auto f = sounds.find(py::utf8(row->vid));
			if (f != sounds.end()) {
				host->batch.sound(oid, f->second, 0);
			}
		}
	}
	void action(int64_t oid, const std::string &name, const std::string &token) {
		static const std::map<std::string, std::pair<int64_t, int64_t>> actions = { { "throw", { 1, 1782 } }, { "firethrow", { 6, 1782 } },
			{ "hop", { 2, 528 } }, { "drop", { 1, 1386 } }, { "hive", { 1, 2000 } }, { "miner", { 5, 600 } }, { "seed_open", { 5, 660 } },
			// ff_run (MEASURED): the normal fire thrower's clip; the exploration Goblin Master's
			{ "firethrow_normal", { 7, 1188 } }, { "master", { 2, 2178 } } };
		if (!once("('action', " + repr(oid) + ", '" + name + "', " + token + ")")) {
			return;
		}
		auto a = actions.at(name);
		host->batch.animprops(oid, a.first, a.second, false, 0);
	}
	void sound(int64_t oid, const String &name, const std::string &token) {
		if (once("('sound', " + repr(oid) + ", '" + py::utf8(name) + "', " + token + ")")) {
			host->batch.sound(oid, name, 0);
		}
	}
};

EffPresentation *presentation_of(ActorSession *host) { return static_cast<EffPresentation *>(host->presentation.get()); }

// ---------------------------------------------------------------- mechanics

const std::vector<std::string> ROCKS = { "forest.rock8x8", "forest.rock12x12", "forest.rock48x48", "forest.rock48x64", "forest.rock64x48", "forest.rock64x64" };

class EffMechanics : public Controller {
public:
	explicit EffMechanics(ActorSession *p_host) : host(p_host) {}
	ActorSession *host;
	struct Native {
		NativeMotion model{ 0, 0 };
		Dictionary move;
		bool has_parent = false;
		int64_t parent = 0;
	};
	struct Rock {
		double born;
		bool accelerated = false;
	};
	OrderedMap<int64_t, Native> native;
	OrderedMap<int64_t, Rock> rocks;
	OrderedMap<int64_t, double> spawners;
	std::set<int64_t> owned;
	OrderedMap<std::string, int64_t> counts;
	bool has_advanced = false;
	double advanced_at = 0;
	std::string error;

	void count(const std::string &k) {
		int64_t *c = counts.find(k);
		counts.set(k, (c ? *c : 0) + 1);
	}

	void prepare() override {
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			Actor *row = host->actor(oid);
			if (row->tagged("_eff_driven")) {
				continue;
			}
			std::string vid = py::utf8(row->vid);
			if (vid == "forest.rockspawner") {
				spawners.set(oid, host->room_time + host->rng.uniform(.1, .6));
			}
			if (vid.rfind("forest.rock", 0) == 0 && vid != "forest.rockspawner") {
				add_rock(oid);
			}
			if (py::truthy(pget(row->props, "move", Variant())) && !rocks.has(oid)) {
				adopt_motion(oid);
			}
		}
		prepare_retail();
	}

	// ---- USER-RECORDED retail Trooper rooms (floor 6), drawn only with
	// retail_floors (research/tools/eff_retail/export_trooper_rooms.py,
	// research/docs/FULL_RUN_IMPROVEMENTS_2026-11-09.md). No reference room
	// carries `switches` or `retail_ambushes`, so the worker transcripts never
	// reach this code.
	//
	// The ambush: MEASURED in the three 2026-10-20 recordings
	// (research/docs/references/eff_enemy_20261021 enemy_births; frames of
	// 20261020-210128/-210728 room 7): once the player is inside the hidden
	// trigger, each of its ten helper boxes shows a `forest.teleportfxenemy`
	// (the helper's box, z -5, lifetime 1452) and a `forest.trooper` follows
	// it, bottom-centred in the box, facing 180 (10/10 births).
	// Entry -> first effect 365 / 398 ms (frame-timed, two runs); effects
	// spread over 810 / 700 / 730 ms; effect -> Trooper 750-800 ms, median
	// 770 (n=30). FIT: first effect at +0.36 s, each helper's effect a
	// uniform 0-0.75 s later (the server's order is not recovered), its
	// Trooper 0.77 s after it.
	static constexpr double AMBUSH_FIRST_EFFECT = .36, AMBUSH_SPREAD = .75, AMBUSH_ARRIVAL = .77;
	struct Ambush {
		int64_t trigger = 0;
		std::vector<int64_t> helpers;
		bool fired = false;
	};
	struct Arrival {
		int64_t helper = 0;
		double effect_at = 0, trooper_at = 0;
		bool effect_done = false;
	};
	std::vector<Ambush> ambushes;
	std::vector<Arrival> arrivals;

	void prepare_retail() {
		Dictionary metadata = host->recipe.get("metadata", Dictionary());
		Array rows = metadata.get("retail_ambushes", Array());
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary row = rows[i];
			Ambush a;
			a.trigger = py::to_int(row["trigger"]);
			Array helpers = row["helpers"];
			for (int64_t j = 0; j < helpers.size(); j++) {
				a.helpers.push_back(py::to_int(helpers[j]));
			}
			a.fired = py::truthy(host->instance->flags.get("ambush:" + String::num_int64(a.trigger), Variant()));
			ambushes.push_back(a);
		}
		if (!ambushes.empty()) {
			Dictionary templates = host->pack->dynamic_templates();
			if (!templates.has("forest.teleportfxenemy")) {
				templates["forest.teleportfxenemy"] = dict({ { "vid", "forest.teleportfxenemy" }, { "wmp", (int64_t)17920 }, { "hmp", (int64_t)38400 },
						{ "z", (int64_t)-5 }, { "lifetime", (int64_t)1452 } });
			}
		}
	}

	static bool inside(const PlayerState *p, double x, double y, double w, double h) {
		return p->alive && (double)p->xmp < x + w && (double)(p->xmp + p->wmp) > x && (double)p->ymp < y + h && (double)(p->ymp + p->hmp) > y;
	}

	void step_retail() {
		if (ambushes.empty()) {
			return;
		}
		double at = host->room_time;
		for (Ambush &a : ambushes) {
			Actor *trigger = a.fired ? nullptr : host->actor(a.trigger);
			if (trigger == nullptr) {
				continue;
			}
			double x = trigger->pos[0], y = trigger->pos[1], w = num(pget(trigger->props, "wmp")), h = num(pget(trigger->props, "hmp"));
			bool entered = false;
			for (const PlayerState *p : host->players) {
				entered = entered || inside(p, x, y, w, h);
			}
			if (!entered) {
				continue;
			}
			a.fired = true;
			host->unlock("ambush:" + String::num_int64(a.trigger));
			count("ambushes");
			for (int64_t helper : a.helpers) {
				Arrival r;
				r.helper = helper;
				r.effect_at = at + AMBUSH_FIRST_EFFECT + host->rng.uniform(0., AMBUSH_SPREAD);
				r.trooper_at = r.effect_at + AMBUSH_ARRIVAL;
				arrivals.push_back(r);
			}
		}
		for (Arrival &r : arrivals) {
			Actor *helper = host->actor(r.helper);
			if (helper == nullptr) {
				r.trooper_at = -1;
				continue;
			}
			double hx = helper->pos[0], hy = helper->pos[1], hw = num(pget(helper->props, "wmp")), hh = num(pget(helper->props, "hmp"));
			if (!r.effect_done && at >= r.effect_at) {
				r.effect_done = true;
				int64_t fx = host->create("forest.teleportfxenemy", hx, hy, r.helper);
				host->created_at_end(fx);
				count("ambush_effects");
			}
			if (r.trooper_at >= 0 && at >= r.trooper_at) {
				Dictionary t = host->template_props("forest.trooper");
				double tw = num(pget(t, "wmp")), th = num(pget(t, "hmp"));
				int64_t oid = host->create("forest.trooper", hx + std::floor((hw - tw) / 2), hy + hh - th, r.helper, dict({ { "facing", (int64_t)180 } }));
				host->created_at_end(oid);
				host->enemies->add_actor(oid);
				r.trooper_at = -1;
				count("ambush_troopers");
			}
		}
		arrivals.erase(std::remove_if(arrivals.begin(), arrivals.end(), [](const Arrival &r) { return r.trooper_at < 0; }), arrivals.end());
	}

	// A switch opens its gate. MEASURED (20261020-210128 room 7, frames and
	// server events): either switch of a pair removed the forest.vgate288
	// between them and set BOTH to vid forest.switchdone, animprops
	// {animid 0, time 990} and interact 0; the two pairs were used 11 s apart.
	// SIM: the reach (120 px from the switch's centre) is the Undercity's.
	bool interact(int64_t oid, const PlayerState *player_in) override {
		Dictionary switches = host->recipe.get("switches", Dictionary());
		if (!switches.has(oid)) {
			return false;
		}
		const PlayerState *player = player_in ? player_in : host->player;
		if (player == nullptr || !player->alive || py::truthy(player->raw.get("spectator", false)) ||
				py::truthy(player->raw.get("interaction_blocked", false))) {
			return false;
		}
		Variant loaded = player->raw.get("loaded", true);
		if (loaded.get_type() == Variant::BOOL && !(bool)loaded) {
			return false;
		}
		Actor *row = host->actor(oid);
		if (row == nullptr || row->vid != "forest.switch") {
			return false;
		}
		double w = num(pget(row->props, "wmp")), h = num(pget(row->props, "hmp"));
		if (py::hypot((double)player->cx() - row->pos[0] - w / 2, (double)player->cy() - row->pos[1] - h / 2) > 120 * 256) {
			return false;
		}
		Dictionary state = switches[oid];
		if (!host->unlock(state.get("flag", "switch:" + String::num_int64(oid)))) {
			return false;
		}
		Array targets = state.get("targets", Array());
		for (int64_t i = 0; i < targets.size(); i++) {
			int64_t gate = py::to_int(targets[i]);
			if (host->actor(gate) != nullptr) {
				host->retire(gate, "INTERNAL");
				host->geometry_epoch += 1;
				count("gates_opened");
			}
		}
		Array pair = state.get("pair", Array());
		if (pair.is_empty()) {
			pair.push_back(oid);
		}
		for (int64_t i = 0; i < pair.size(); i++) {
			int64_t sw = py::to_int(pair[i]);
			Actor *s = host->actor(sw);
			if (s == nullptr) {
				continue;
			}
			s->props["vid"] = "forest.switchdone";
			s->vid = "forest.switchdone";
			s->props["interact"] = (int64_t)0;
			host->batch.modify(sw, "VID", Variant(), Variant(), String("forest.switchdone"));
			host->batch.animprops(sw, 0, 990, false, 0);
			host->batch.modify(sw, "INTERACT", (int64_t)0);
		}
		count("switches_used");
		return true;
	}

	void adopt_motion(int64_t oid) {
		Actor *row = host->actor(oid);
		Dictionary move = py::deepcopy(row->props["move"]);
		Variant relative = move.get("relativeto", Variant());
		Native n;
		if (py::truthy(relative) && ((Dictionary)relative).get("objid", Variant()).get_type() != Variant::NIL) {
			n.has_parent = true;
			n.parent = py::to_int(((Dictionary)relative)["objid"]);
		}
		n.model = NativeMotion(n.has_parent ? 0 : row->pos[0], n.has_parent ? 0 : row->pos[1]);
		n.model.move = move;
		n.model.at = row->born;
		n.move = move;
		native.set(oid, n);
		owned.insert(oid);
		row->tags["_eff_mechanic"] = true;
	}
	void add_rock(int64_t oid) {
		Actor *row = host->actor(oid);
		adopt_motion(oid);
		rocks.set(oid, Rock{ row->born, false });
		row->tags["_eff_rock"] = true;
	}

	void advance_movers(double dt) {
		double logical_at = host->room_time;
		if (has_advanced && advanced_at == logical_at) {
			return;
		}
		has_advanced = true;
		advanced_at = logical_at;
		double at = (double)host->wire_end_ms / 1000.;
		for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
			Actor *row = host->actor(oid);
			if (row->tagged("_eff_driven")) {
				continue;
			}
			if (py::truthy(pget(row->props, "move", Variant()))) {
				Native *n = native.find(oid);
				if (n == nullptr || !py::eq(n->move, row->props["move"])) {
					adopt_motion(oid);
				}
			}
		}
		for (int64_t oid : std::vector<int64_t>(native.order)) {
			Native *state = native.find(oid);
			Actor *row = host->actor(oid);
			if (row == nullptr) {
				native.pop(oid);
				rocks.pop(oid);
				continue;
			}
			if (row->tagged("_eff_driven")) {
				native.pop(oid);
				rocks.pop(oid);
				owned.erase(oid);
				row->tags.erase("_eff_mechanic");
				row->tags.erase("_eff_rock");
				continue;
			}
			double origin[2] = { 0, 0 };
			if (state->has_parent) {
				Actor *owner = host->actor(state->parent);
				if (owner == nullptr) {
					host->retire(oid, "INTERNAL");
					native.pop(oid);
					continue;
				}
				origin[0] = owner->pos[0];
				origin[1] = owner->pos[1];
			}
			Rock *rock = rocks.find(oid);
			if (rock != nullptr && !rock->accelerated && at - rock->born >= 2.) {
				Dictionary vel = pget(state->move, "vel", Dictionary());
				double current = num(pget(vel, "yvel")) + num(pget(vel, "yaccel")) * (at - state->model.at) * 1000;
				Variant limit = pget(vel, "minyvel", (int64_t)-12500);
				current = pmax(num(limit), current);
				Dictionary move = dict({ { "vel", dict({ { "yvel", py::round(current) }, { "yaccel", (int64_t)-20 }, { "minyvel", limit } }) } });
				state->model.set(move, at);
				state->move = py::deepcopy(move);
				row->props["move"] = py::deepcopy(move);
				row->props["z"] = (int64_t)55;
				row->props["blocktype"] = (int64_t)4;
				rock->accelerated = true;
				int64_t offset = host->in_step ? host->slice_ms : 0;
				host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", move), offset);
				host->batch.props(oid, dict({ { "Z", (int64_t)55 }, { "BLOCKTYPE", (int64_t)4 } }), offset);
				count("rock_accelerated");
			}
			Vec2d local = state->model.position(at);
			double old[2] = { row->pos[0], row->pos[1] };
			double position[2] = { origin[0] + local.x, origin[1] + local.y };
			if (rock != nullptr && rock->accelerated) {
				double size[2] = { w_of(*row), h_of(*row) };
				bool blocked = false;
				for (int64_t key : host->actors.order) {
					Actor *r = host->actor(key);
					if (key == oid || !kind_is(*r, 1)) {
						continue;
					}
					if (terrain_contact(*r, old, position, size, &error)) {
						blocked = true;
						break;
					}
				}
				if (blocked) {
					host->retire(oid, "BLOCKED");
					native.pop(oid);
					rocks.pop(oid);
					continue;
				}
			}
			row->pos[0] = position[0];
			row->pos[1] = position[1];
			row->pos_int[0] = row->pos_int[1] = false;
			row->vel[0] = dt ? (position[0] - old[0]) / dt : 0;
			row->vel[1] = dt ? (position[1] - old[1]) / dt : 0;
		}
	}

	void step(double dt) override {
		advance_movers(dt);
		double at = host->room_time;
		for (int64_t parent : std::vector<int64_t>(spawners.order)) {
			Actor *row = host->actor(parent);
			if (row == nullptr) {
				continue;
			}
			if (at < *spawners.find(parent)) {
				continue;
			}
			spawners.set(parent, at + host->rng.uniform(.45, .75));
			if (rocks.size() >= 96) {
				continue;
			}
			String vid = py::str(ROCKS[(size_t)host->rng.choice_index((int64_t)ROCKS.size())]);
			Dictionary p = host->template_props(vid);
			double w = num(p["wmp"]), x = row->pos[0], y = row->pos[1], sw = w_of(*row);
			if (sw < w + 16 * 256) {
				continue;
			}
			int64_t limit = -host->rng.randint(10000, 15000);
			double rx = host->rng.uniform(x + 8 * 256, x + sw - w - 8 * 256);
			Dictionary changes = dict({ { "move", dict({ { "vel", dict({ { "yvel", (int64_t)0 }, { "yaccel", (int64_t)-5 }, { "minyvel", limit } }) } }) },
					{ "lifetime", (int64_t)25000 } });
			int64_t oid = host->create(vid, rx, y + 6 * 256, 0, changes);
			host->created_at_end(oid);
			add_rock(oid);
			count("rocks_created");
		}
		step_retail();
	}

	bool expire(int64_t oid) override {
		if (!owned.count(oid)) {
			return false;
		}
		native.pop(oid);
		rocks.pop(oid);
		owned.erase(oid);
		host->retire(oid, "LIFETIME");
		return true;
	}

	bool feedback(const Dictionary &event) override {
		if (event.has("ownerid") && (py::truthy(event["ownerid"]) ? py::to_int(event["ownerid"]) : 0) != host->worldid) {
			return false;
		}
		Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (!owned.count(oid)) {
			return false;
		}
		Variant reason = event.get("reason", Variant());
		bool ends = py::eq(reason, (int64_t)5) || py::eq(reason, (int64_t)6) || py::eq(reason, (int64_t)7) || reason == Variant("BLOCKED") ||
				reason == Variant("LIFETIME") || reason == Variant("CANCEL");
		if (event.get("kind", Variant()) == Variant("destroy") && ends) {
			native.pop(oid);
			rocks.pop(oid);
			owned.erase(oid);
			host->retire(oid, reason);
		}
		return true;
	}

	Dictionary status() override {
		Dictionary out;
		out["rocks"] = (int64_t)rocks.size();
		out["spawners"] = (int64_t)spawners.size();
		out["native_motions"] = (int64_t)native.size();
		Dictionary c;
		for (auto &k : counts.order) {
			c[py::str(k)] = *counts.find(k);
		}
		out["counts"] = c;
		out["evidence"] = "D native rock motion/geometry; SIM type/cadence/cap25s lifetime; no server player damage loop";
		return out;
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		auto add = [&](int64_t v) {
			if (terrain.count(v)) {
				out.insert(v);
			}
		};
		for (int64_t oid : native.order) {
			add(oid);
		}
		for (int64_t oid : rocks.order) {
			add(oid);
		}
		for (int64_t oid : spawners.order) {
			add(oid);
		}
		for (int64_t oid : owned) {
			add(oid);
		}
		// a retail Trooper room's switch gates go when a switch is used
		Dictionary switches = host->recipe.get("switches", Dictionary());
		Array keys = switches.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Array targets = ((Dictionary)switches[keys[i]]).get("targets", Array());
			for (int64_t j = 0; j < targets.size(); j++) {
				add(py::to_int(targets[j]));
			}
		}
	}
};

} // namespace

namespace {

// eff_run/gftseed_profiles.py VELOCITIES_BY_PHASE
const std::vector<std::vector<std::pair<int64_t, int64_t>>> VELOCITIES_BY_PHASE = {
	{ { 18432, -29833 }, { 24064, -25304 }, { 21504, -27728 }, { 29440, -18664 }, { 30976, -16017 }, { 14592, -31869 }, { 27904, -21193 }, { 15872, -31291 }, { 22016, -27320 }, { 31488, -14929 }, { 28416, -20203 }, { 29440, -18674 }, { 28160, -20694 }, { 22784, -26543 }, { 18432, -29813 }, { 23808, -25736 }, { 20480, -28435 }, { 22784, -26539 }, { 17920, -30127 }, { 23296, -26119 }, { 28160, -20698 }, { 22784, -26531 }, { 30976, -16023 }, { 28416, -20204 }, { 26368, -23112 }, { 18432, -29857 }, { 31232, -15499 }, { 29952, -18208 }, { 30720, -16554 }, { 30208, -17650 }, { 27136, -22174 }, { 17920, -30114 }, { 21504, -27708 }, { 28928, -19692 }, { 25088, -24450 }, { 23808, -25761 }, { 27392, -21678 }, { 22272, -26950 }, { 22784, -26539 }, { 23296, -26128 }, { 16384, -31029 }, { 30464, -17123 }, { 30464, -17105 }, { 24064, -25301 }, { 15872, -31323 }, { 15872, -31301 }, { 22272, -26923 }, { 18944, -29445 }, { 17408, -30482 }, { 25088, -24452 }, { 23296, -26139 }, { 28928, -19696 }, { 30720, -16578 }, { 15104, -31628 } },
	{ { 25344, -23973 }, { 21504, -27718 }, { 27904, -21198 }, { 20480, -28456 }, { 22784, -26546 }, { 13568, -32357 }, { 22016, -27319 }, { 25856, -23530 }, { 23808, -25723 }, { 22272, -26937 }, { 28416, -20197 }, { 22784, -26532 }, { 11776, -33017 }, { 24064, -25315 }, { 14080, -32111 }, { 18432, -29810 }, { 25856, -23529 }, { 22784, -26522 }, { 29952, -18172 }, { 23808, -25756 }, { 11776, -33005 }, { 28416, -20204 }, { 28160, -20735 }, { 12288, -32816 }, { 25856, -23548 }, { 27136, -22156 }, { 22784, -26552 }, { 29952, -18172 }, { 20992, -28081 }, { 26624, -22649 }, { 27136, -22173 }, { 23808, -25720 }, { 18944, -29509 }, { 23808, -25725 }, { 29952, -18148 }, { 18432, -29833 }, { 13568, -32345 }, { 23808, -25742 }, { 29440, -18691 }, { 15872, -31309 }, { 22016, -27308 }, { 28928, -19711 }, { 18944, -29482 }, { 17408, -30461 }, { 23808, -25741 }, { 29440, -18660 }, { 27392, -21653 }, { 29440, -18702 }, { 27904, -21200 }, { 26368, -23089 }, { 24576, -24912 } },
	{ { 27904, -21182 }, { 29952, -18172 }, { 28160, -20682 }, { 23808, -25737 }, { 29952, -18153 }, { 22784, -26560 }, { 27904, -21190 }, { 26624, -22615 }, { 22784, -26547 }, { 26368, -23083 }, { 22784, -26526 }, { 28160, -20661 }, { 21504, -27703 }, { 19968, -28821 }, { 25344, -23981 }, { 28928, -19702 }, { 27136, -22170 }, { 25088, -24453 }, { 27136, -22171 }, { 30720, -16585 }, { 29440, -18718 }, { 32000, -13838 }, { 32256, -13276 }, { 29440, -18696 }, { 29184, -19246 }, { 22784, -26533 }, { 32000, -13811 }, { 28416, -20196 }, { 27392, -21644 }, { 24064, -25294 }, { 24576, -24909 }, { 29952, -18148 }, { 26624, -22654 }, { 30976, -16023 }, { 18432, -29802 }, { 29952, -18171 }, { 23808, -25739 }, { 31232, -15458 }, { 28416, -20213 }, { 26368, -23092 }, { 24576, -24893 }, { 27904, -21170 }, { 22272, -26966 }, { 32000, -13786 }, { 28928, -19703 }, { 27392, -21649 }, { 20992, -28033 } },
};

const int64_t GFT_YACCEL = 70, GFT_MAXYVEL = 40960;
const int64_t MUZZLES_LEFT[3][2] = { { 5376, 1792 }, { 4864, 2048 }, { 4352, 2560 } };
const int64_t MUZZLES_RIGHT[3][2] = { { 6400, 1792 }, { 6912, 2048 }, { 7424, 2560 } };
const int64_t MINER_VELOCITIES[16][2] = { { 90000, -97000 }, { 124000, -61000 }, { 107000, -104000 }, { 85000, -94000 }, { 114000, -74000 },
	{ 130000, -72000 }, { 95000, -83000 }, { 83000, -128000 }, { 86000, -103000 }, { 135000, -63000 }, { 88000, -126000 }, { 104000, -91000 },
	{ 78000, -95000 }, { 105000, -65000 }, { 80000, -133000 }, { 86000, -106000 } };

const std::map<std::string, std::string> &species_of() {
	static const std::map<std::string, std::string> s = { { "forest.goblinsworder", "sword" }, { "forest.gsshield", "shield" },
		{ "forest.goblinthrower", "throw" }, { "forest.goblinfirethrower", "firethrow" }, { "forest.goblinhopling", "hop" },
		{ "forest.bombcrawler", "crawler" }, { "forest.bombdropper", "dropper" }, { "forest.largeplant", "plant" },
		{ "forest.goblinhive", "hive" }, { "forest.jumper", "jumper" }, { "forest.miner", "miner" }, { "forest.gobling", "bug" },
		{ "forest.yjball", "frog" } };
	return s;
}
// enemies.PROJECTILES, with the capture policy's forest.bullet
bool is_projectile(const String &vid) {
	// (forest.gmseed, forest.gmseedpart: the normal Fire Forest's exploration
	// Goblin Master's seeds, ff_run only -- EffEnemies::normal)
	static const std::set<std::string> s = { "forest.bcbomb", "forest.bdbomb", "forest.gtproj", "forest.gftseed", "forest.lpseed", "forest.lpflame",
		"forest.minerrock", "forest.bullet", "forest.gmseed", "forest.gmseedpart" };
	return s.count(py::utf8(vid)) > 0;
}
bool is_effect(const String &vid) {
	static const std::set<std::string> s = { "forest.bcbombx", "forest.bdbombx", "forest.gftfire", "forest.gmseedx", "forest.firebombx" };
	return s.count(py::utf8(vid)) > 0;
}

// full_map_worker EFF_DROP_*: supply chance per killed group, one shared mix
double drop_chance(const std::string &group) {
	static const std::map<std::string, double> c = { { "regular", .2448 }, { "bug", .1676 }, { "frog", .0114 }, { "large", .6132 }, { "hive", 1. } };
	return c.at(group);
}
std::string drop_group(const String &vid) {
	static const std::map<std::string, std::string> g = { { "forest.yjball", "frog" }, { "forest.gobling", "bug" }, { "forest.trooper", "large" },
		{ "forest.largeplant", "large" }, { "forest.goblinhive", "hive" } };
	auto f = g.find(py::utf8(vid));
	return f == g.end() ? "regular" : f->second;
}

class EffEnemies;

// enemies._Fauna (MeasuredFauna): the Forest controller's frog/bug law on
// this room's terrain
class Fauna {
public:
	struct A {
		int64_t id;
		std::string kind;
		String vid;
		double pos[2], size[2], vel[2];
		Variant hp;
		double born, expiry = INF;
		bool grounded = false;
		int64_t facing, pose;
		double next_jump = 0.;
		double gravity;
		int64_t patrol_sign;
	};
	EffEnemies *owner;
	ActorSession *host;
	double time;
	OrderedMap<int64_t, A> actors;
	std::set<int64_t> retired;
	Dictionary npc;
	double floor = 0;
	std::vector<std::array<double, 2>> players;

	Fauna(EffEnemies *p_owner, ActorSession *p_host, const Dictionary &entities) : owner(p_owner), host(p_host), time(p_host->room_time) {
		npc = py::deepcopy(entities["npc"]);
		bool any = false;
		for (int64_t oid : host->actors.order) {
			const Actor &r = *host->actors.find(oid);
			double y = r.pos[1] + h_of(r);
			floor = !any || y > floor ? y : floor;
			any = true;
		}
		floor /= 256;
	}

	std::optional<std::array<double, 2>> target(const A &a, double distance) const {
		double cx = a.pos[0] + a.size[0] / 2, cy = a.pos[1] + a.size[1] / 2;
		bool any = false;
		double best_d = 0;
		std::array<double, 2> best{};
		for (auto &p : players) {
			double d = dist(cx, cy, p[0], p[1]);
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
	void face(A &a, double sign) {
		int64_t facing = sign >= 0 ? 0 : 180;
		if (a.facing != facing) {
			a.facing = facing;
			host->batch.props(a.id, dict({ { "FACING", facing } }), 0);
		}
	}
	void pose(A &a, int64_t value) {
		if (a.pose != value) {
			a.pose = value;
			host->batch.props(a.id, dict({ { "POSE", value } }), 0);
		}
	}
	void remove(int64_t id, const String &reason);
	void ground(A &a, double dt);
	void actors_step(double dt, const std::set<int64_t> &awake);
	void step(double dt);
};

// enemies.ExplorationEnemies with eff_capture_policy.MeasuredForestEnemies,
// the flyer walls and the drop policy the worker installs
class EffEnemies : public Controller {
public:
	struct State {
		std::string species;
		int64_t dir;
		bool awake = false;
		double next;
		GroundState g;
		double home[2];
		bool home_int[2];
		double leg_until = 0.;
		bool has_pending_jump = false;
		double pending_jump = 0;
		std::set<int64_t> children;
		double mining_until = 0.;
		double fly_vel[2] = { 0, 0 };
		bool has_rest = false;
		double rest_until = 0;
		int64_t drop_phase = 0, crawler_phase = 0;
	};
	struct Shot {
		NativeMotion model{ 0, 0 };
		String vid;
		bool opened = false, pose_started = false;
	};
	struct Event {
		double at;
		int64_t parent;
		std::string kind;
		int64_t phase = -1;
		int64_t capture_phase = -1;
	};
	struct Trooper {
		int64_t direction;
		std::string movement = "patrol", attack = "ready";
		double think_at = 0.;
		bool has_fire_at = false;
		double fire_at = 0;
		double hold_until = 0., ready_at = 0.;
		GroundState physics;
	};
	struct Flame {
		double next;
		GroundState g;
		int64_t direction;
	};

	EffEnemies(ActorSession *p_host, const Dictionary &fauna_entities) : host(p_host), fauna_entities(fauna_entities) {
		normal = fauna_entities.get("normal", Dictionary());
		Dictionary templates = host->pack->dynamic_templates();
		if (!templates.has("forest.bullet")) {
			templates["forest.bullet"] = dict({ { "vid", "forest.bullet" }, { "wmp", (int64_t)2560 }, { "hmp", (int64_t)2560 }, { "lifetime", (int64_t)4000 },
					{ "blocktype", (int64_t)4 }, { "ownertype", (int64_t)2 }, { "damage", (int64_t)30 }, { "removetype", (int64_t)3 } });
		}
		if (!templates.has("forest.trooper")) {
			templates["forest.trooper"] = dict({ { "vid", "forest.trooper" }, { "wmp", (int64_t)13824 }, { "hmp", (int64_t)24576 }, { "blocktype", (int64_t)1 },
					{ "ownertype", (int64_t)2 }, { "damage", (int64_t)30 }, { "hitpoints", (int64_t)240 }, { "soundprefix", "forest.grunt" } });
		}
		host->supplies->rates_hook = [this]() {
			std::vector<std::pair<int64_t, double>> mix = { { 18, .2881 }, { 21, .3254 }, { 49, .2678 }, { 96, .0678 }, { 50, .0508 } };
			return std::make_pair(drop_chance(drop_class.empty() ? "bug" : drop_class), mix);
		};
	}

	ActorSession *host;
	Dictionary fauna_entities;
	// The normal Fire Forest's rules (ff_run, native/src/fullrun_ff.cpp
	// ff_rules: its entities carry a "normal" block; the Elite run's never
	// do, so everything below that reads it is ff_run's alone). MEASURED in
	// the friend's normal recordings, research/docs/FF_RUN_2026-11-21.md.
	Dictionary normal;
	bool is_normal() const { return !normal.is_empty(); }
	double normal_num(const char *key, double fallback) const {
		Variant v = normal.get(key, Variant());
		return v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT ? (double)v : fallback;
	}
	Dictionary master() const { return normal.get("master", Dictionary()); }
	void master_seed(Actor &parent, int64_t index);
	void seed_split(int64_t oid, const double center[2]);
	OrderedMap<int64_t, Trooper> troopers;
	OrderedMap<int64_t, Flame> flames;
	std::set<int64_t> owned, effects, retired;
	OrderedMap<int64_t, State> states;
	OrderedMap<int64_t, Shot> shots;
	std::vector<Event> pending;
	OrderedMap<std::string, int64_t> counts;
	std::set<std::string> seen;
	std::deque<std::string> order;
	std::unique_ptr<Fauna> fauna;
	EffMechanics *mechanics = nullptr;
	std::string drop_class;
	std::string error;
	// install_eff_flyer_walls, while a step runs
	bool filtering = false;
	std::map<int64_t, std::array<double, 2>> flyers;
	struct SolidRect {
		double x, y, w, h;
		int64_t shape;
	};
	std::vector<SolidRect> rects;

	void count(const std::string &k) {
		int64_t *c = counts.find(k);
		counts.set(k, (c ? *c : 0) + 1);
	}

	std::vector<std::array<double, 2>> players() const {
		std::vector<std::array<double, 2>> out;
		for (const PlayerState *p : host->players) {
			if (p->alive) {
				out.push_back({ (double)p->cx(), (double)p->cy() });
			}
		}
		if (host->players.empty() && host->player != nullptr && host->player->alive) {
			out.push_back({ (double)host->player->cx(), (double)host->player->cy() });
		}
		return out;
	}

	std::optional<std::array<double, 2>> target(const Actor &row, double maximum = INF) const {
		double cx = row.pos[0] + num(pget(row.props, "wmp")) / 2, cy = row.pos[1] + num(pget(row.props, "hmp")) / 2;
		bool any = false;
		double best_d = 0;
		std::array<double, 2> best{};
		for (auto &p : players()) {
			double d = dist(cx, cy, p[0], p[1]);
			if (!any || d < best_d) {
				any = true;
				best_d = d;
				best = p;
			}
		}
		if (!any || best_d > maximum) {
			return std::nullopt;
		}
		return best;
	}

	// batch.move_to, through the flyer walls while a step runs
	static bool in_solid(const SolidRect &r, double px, double py_) {
		if (!(r.x <= px && px <= r.x + r.w && r.y <= py_ && py_ <= r.y + r.h)) {
			return false;
		}
		double u = (px - r.x) / r.w, v = (py_ - r.y) / r.h;
		switch (r.shape) {
			case 1: return u + v >= 1;
			case 2: return v >= u;
			case 3: return u + v <= 1;
			case 4: return v <= u;
			default: return true;
		}
	}
	bool box_blocked(double x, double y, double w, double h) const {
		double points[9][2];
		int k = 0;
		for (int i = 0; i < 3; i++) {
			for (int j = 0; j < 3; j++) {
				points[k][0] = x + w * i / 2;
				points[k][1] = y + h * j / 2;
				k++;
			}
		}
		for (const SolidRect &r : rects) {
			if (r.x >= x + w || x >= r.x + r.w || r.y >= y + h || y >= r.y + r.h) {
				continue;
			}
			if (r.shape == 0) {
				return true;
			}
			for (auto &p : points) {
				if (in_solid(r, p[0], p[1])) {
					return true;
				}
			}
		}
		return false;
	}
	void send_move(int64_t oid, double x_in, double y_in, int64_t move_dt);

	void prepare() override;
	bool add_actor(int64_t oid) override;
	void face(Actor &row, State &state, int64_t direction) {
		state.dir = direction;
		int64_t facing = direction > 0 ? 0 : 180;
		if (py::eq(pget(row.props, "facing"), facing)) {
			return;
		}
		row.props["facing"] = facing;
		host->batch.modify(row.id, "FACING", facing);
		if (state.species == "shield") {
			for (int64_t oid : host->actors.order) {
				Actor *child = host->actor(oid);
				Variant mv = pget(child->props, "move", Variant());
				Dictionary m = py::truthy(mv) ? (Dictionary)mv : Dictionary();
				Variant rel = m.get("relativeto", Dictionary());
				if (rel.get_type() != Variant::DICTIONARY || !py::eq(((Dictionary)rel).get("objid", Variant()), row.id)) {
					continue;
				}
				Dictionary move = dict({ { "relativeto", dict({ { "objid", row.id } }) },
						{ "to", dict({ { "xmp", (int64_t)(direction > 0 ? 15104 : -6912) }, { "ymp", (int64_t)(direction > 0 ? 0 : 1024) } }) } });
				child->props["move"] = move;
				host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", move), 0);
			}
		}
	}
	void set_pose(Actor &row, int64_t value) {
		if (!py::eq(pget(row.props, "pose"), value)) {
			row.props["pose"] = value;
			host->batch.modify(row.id, "POSE", value);
		}
	}
	void schedule(const Actor &row, double delay, const std::string &kind, int64_t phase = -1) {
		Event e;
		e.parent = row.id;
		e.kind = kind;
		e.phase = phase;
		if (kind == "throw") {
			static const double delays[3] = { .396, .594, .792 };
			delay = delays[phase < 0 ? 0 : phase];
		}
		if (kind == "drop" && is_normal()) {
			// ff_run: one bomb, straight down (MEASURED: 49 of 61 normal
			// drop actions dropped one, 0.03-0.08 s after the action; every
			// normal bomb (0, 20000) from the phase-0 muzzle)
			e.capture_phase = 0;
			delay = normal_num("drop_delay_s", .05);
		} else if (kind == "drop") {
			State *state = states.find(row.id);
			int64_t p = state->drop_phase;
			state->drop_phase = (p + 1) % 3;
			e.capture_phase = p;
			static const double delays[3] = { .1, .86, 1.27 };
			delay = delays[p];
		}
		e.at = host->room_time + delay;
		pending.push_back(e);
	}
	int64_t shot(Actor &parent, const String &vid, Dictionary vel, std::optional<std::array<double, 2>> point = std::nullopt,
			Dictionary changes = Dictionary());
	void emit(const Event &event);
	void impact(int64_t oid, const Variant &reason = "BLOCKED", std::optional<std::array<double, 2>> effect_point = std::nullopt);
	// _retire as the drop policy wraps it, over the capture policy's, over the base
	void retire(int64_t oid, const Variant &reason, bool drop = false) {
		Actor *row = host->actor(oid);
		std::string saved = drop_class;
		drop_class = drop_group(row != nullptr ? row->vid : String());
		troopers.pop(oid);
		flames.pop(oid);
		base_retire(oid, reason, drop);
		drop_class = saved;
	}
	void base_retire(int64_t oid, const Variant &reason, bool drop) {
		if (retired.count(oid)) {
			return;
		}
		Actor *row = host->actor(oid);
		retired.insert(oid);
		states.pop(oid);
		shots.pop(oid);
		effects.erase(oid);
		if (fauna) {
			fauna->actors.pop(oid);
		}
		if (row != nullptr && drop) {
			host->supplies->killed(row->pos[0] + num(pget(row->props, "wmp")) / 2, row->pos[1] + num(pget(row->props, "hmp")));
		}
		std::vector<int64_t> children;
		for (int64_t key : host->actors.order) {
			Actor *r = host->actor(key);
			if (py::truthy(r->vid)) {
				continue;
			}
			Variant mv = pget(r->props, "move", Variant());
			Dictionary m = py::truthy(mv) ? (Dictionary)mv : Dictionary();
			Variant rel = m.get("relativeto", Dictionary());
			if (rel.get_type() == Variant::DICTIONARY && py::eq(((Dictionary)rel).get("objid", Variant()), oid)) {
				children.push_back(key);
			}
		}
		for (int64_t key : children) {
			host->retire(key, "INTERNAL");
		}
		host->retire(oid, reason);
		count("retired");
	}
	void fire_trooper(Actor &row, Trooper &fsm);
	void step_trooper(Actor &row, Trooper &fsm, double dt);
	void step_flames();
	void base_step(double dt);
	void step(double dt) override;
	bool expire(int64_t oid) override {
		if (!owned.count(oid)) {
			return false;
		}
		Shot *s = shots.find(oid);
		// (a Goblin Master's seed bursts when its fuse runs out: MEASURED,
		// ff_run's recordings destroy it with LIFETIME and create its parts)
		if (s != nullptr && (s->vid == "forest.bcbomb" || s->vid == "forest.gmseed")) {
			impact(oid, "LIFETIME");
		} else {
			retire(oid, "LIFETIME");
		}
		return true;
	}
	bool feedback(const Dictionary &event) override;
	Dictionary status() override;
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		auto add = [&](int64_t v) {
			if (terrain.count(v)) {
				out.insert(v);
			}
		};
		for (int64_t oid : troopers.order) {
			add(oid);
		}
		for (int64_t oid : flames.order) {
			add(oid);
		}
		for (int64_t oid : owned) {
			add(oid);
		}
		for (int64_t oid : states.order) {
			add(oid);
			const State &s = *states.find(oid);
			for (int i = 0; i < 2; i++) {
				if (s.home_int[i]) {
					add((int64_t)s.home[i]);
				}
			}
			for (int64_t c : s.children) {
				add(c);
			}
		}
		for (int64_t oid : shots.order) {
			add(oid);
		}
		for (int64_t oid : effects) {
			add(oid);
		}
		for (int64_t oid : retired) {
			add(oid);
		}
	}
};

void EffEnemies::send_move(int64_t oid, double x_in, double y_in, int64_t move_dt) {
	// the callers hand move_to their rounded position
	double x = (double)py::round(x_in), y = (double)py::round(y_in);
	Actor *row = host->actor(oid);
	auto flyer = flyers.find(oid);
	if (filtering && flyer != flyers.end() && row != nullptr) {
		double w = num(row->props["wmp"]), h = num(row->props["hmp"]);
		double ox = flyer->second[0], oy = flyer->second[1];
		if (!box_blocked(ox, oy, w, h)) {
			double candidates[4][2] = { { x, y }, { x, oy }, { ox, y }, { ox, oy } };
			for (auto &c : candidates) {
				if (!box_blocked(c[0], c[1], w, h)) {
					x = c[0];
					y = c[1];
					break;
				}
			}
		}
		row->pos[0] = x;
		row->pos[1] = y;
		flyer->second = { x, y };
		if (fauna) {
			Fauna::A *a = fauna->actors.find(oid);
			if (a != nullptr) {
				a->pos[0] = x / 256;
				a->pos[1] = y / 256;
			}
		}
		x = (double)py::round(x);
		y = (double)py::round(y);
	}
	host->batch.move_to(oid, py::round(x), py::round(y), move_dt, 0);
}

void EffEnemies::prepare() {
	fauna = std::make_unique<Fauna>(this, host, fauna_entities);
	for (int64_t oid : std::vector<int64_t>(host->actors.order)) {
		add_actor(oid);
	}
}

bool EffEnemies::add_actor(int64_t oid) {
	Actor *row = host->actor(oid);
	if (row != nullptr && row->vid == "forest.trooper") {
		if (!owned.count(oid)) {
			owned.insert(oid);
			row->tags["_eff_driven"] = true;
			Trooper fsm;
			fsm.direction = py::eq(pget(row->props, "facing"), (int64_t)180) ? -1 : 1;
			troopers.set(oid, fsm);
		}
		return true;
	}
	// ExplorationEnemies.add_actor
	if (row == nullptr || owned.count(oid)) {
		return false;
	}
	String vid = row->vid;
	if (is_projectile(vid)) {
		owned.insert(oid);
		row->tags["_eff_driven"] = true;
		Shot s;
		s.model = NativeMotion(row->pos[0], row->pos[1]);
		s.model.move = py::deepcopy(pget(row->props, "move", Dictionary()));
		s.model.at = row->born;
		s.vid = vid;
		shots.set(oid, s);
	} else if (is_effect(vid)) {
		owned.insert(oid);
		effects.insert(oid);
	} else {
		auto sp = species_of().find(py::utf8(vid));
		// ff_run's exploration Goblin Master (a still turret: master_seed)
		bool master_here = sp == species_of().end() && vid == "forest.goblinmaster" && !master().is_empty();
		if (sp == species_of().end() && !master_here) {
			return false;
		}
		const std::string species = master_here ? std::string("master") : sp->second;
		owned.insert(oid);
		row->tags["_eff_driven"] = true;
		State state;
		state.species = species;
		state.dir = py::eq(pget(row->props, "facing"), (int64_t)180) ? -1 : 1;
		state.next = host->room_time + .2;
		state.home[0] = row->pos[0];
		state.home[1] = row->pos[1];
		state.home_int[0] = row->pos_int[0];
		state.home_int[1] = row->pos_int[1];
		states.set(oid, state);
		if (species == "bug" || species == "frog" || species == "jumper") {
			std::string kind = species == "jumper" ? "frog" : species;
			Fauna::A a;
			a.id = oid;
			a.kind = kind;
			a.vid = vid;
			a.pos[0] = row->pos[0] / 256;
			a.pos[1] = row->pos[1] / 256;
			a.size[0] = num(row->props["wmp"]) / 256;
			a.size[1] = num(row->props["hmp"]) / 256;
			a.vel[0] = a.vel[1] = 0.;
			a.hp = row->hp;
			a.born = host->room_time;
			a.facing = py::to_int(pget(row->props, "facing"));
			a.pose = py::to_int(pget(row->props, "pose", (int64_t)1));
			a.gravity = num(fauna->npc[kind == "frog" ? "frog_gravity_px_s2" : "gravity_px_s2"]);
			a.patrol_sign = state.dir;
			fauna->actors.set(oid, a);
		}
		if (species == "shield") {
			bool has_child = false;
			for (int64_t key : host->actors.order) {
				Actor *r = host->actor(key);
				Variant mv = pget(r->props, "move", Variant());
				Dictionary m = py::truthy(mv) ? (Dictionary)mv : Dictionary();
				Variant rel = m.get("relativeto", Dictionary());
				if (rel.get_type() == Variant::DICTIONARY && py::eq(((Dictionary)rel).get("objid", Variant()), oid)) {
					has_child = true;
					break;
				}
			}
			if (!has_child) {
				bool right = state.dir > 0;
				Dictionary move = dict({ { "relativeto", dict({ { "objid", oid } }) },
						{ "to", dict({ { "xmp", (int64_t)(right ? 15104 : -6912) }, { "ymp", (int64_t)(right ? 0 : 1024) } }) } });
				int64_t born_ms = row->wire_born_ms;
				int64_t child = host->create("", row->pos[0], row->pos[1], oid, dict({ { "move", move } }));
				if (host->in_step && born_ms == host->wire_end_ms) {
					host->created_at_end(child);
				}
			}
		}
	}
	// MeasuredForestEnemies: native flames hop and slide instead
	row = host->actor(oid);
	if (row != nullptr && row->vid == "forest.lpflame") {
		shots.pop(oid);
		row->props.erase("move");
		auto pending_create = host->pending_creates.find(oid);
		if (pending_create != host->pending_creates.end()) {
			((Dictionary)((Dictionary)pending_create->second["create_"])["props_"]).erase("move_");
		}
		if (!flames.has(oid)) {
			Flame f;
			f.next = row->born;
			f.g.vy = -48000.;
			f.g.grounded = false;
			f.g.gravity = 340000.;
			f.direction = py::eq(pget(row->props, "facing"), (int64_t)180) ? -1 : 1;
			flames.set(oid, f);
		}
	}
	return true;
}

int64_t EffEnemies::shot(Actor &parent, const String &vid, Dictionary vel, std::optional<std::array<double, 2>> point, Dictionary changes) {
	// MeasuredForestEnemies._shot
	if (vid == "forest.bcbomb") {
		State *state = states.find(parent.id);
		int64_t phase = state->crawler_phase;
		state->crawler_phase = (phase + 1) % 3;
		static const int64_t v[3][2] = { { 20784, -12000 }, { 19283, -22981 }, { 15732, -43225 } };
		vel = dict({ { "xvel", state->dir * v[phase][0] }, { "yvel", v[phase][1] }, { "yaccel", (int64_t)40 } });
		if (is_normal()) {
			// ff_run: each lob at half the speed and gravity (MEASURED, the
			// normal crawlers' 352 lobs: (10392, -6000), (9641, -11490),
			// (7866, -21612), yaccel 20: the Elite's halved, toward zero)
			double k = normal_num("crawler_scale", .5);
			vel = dict({ { "xvel", state->dir * (int64_t)((double)v[phase][0] * k) }, { "yvel", (int64_t)((double)v[phase][1] * k) },
					{ "yaccel", (int64_t)(40. * k) } });
		}
		point = std::array<double, 2>{ parent.pos[0] + (num(parent.props["wmp"]) - 2560) / 2, parent.pos[1] - 1280 };
		if (phase == 2) {
			state->has_rest = true;
			state->rest_until = host->room_time + host->rng.uniform(1.85, 3.75);
		}
	} else if (vid == "forest.lpseed") {
		double angle = radians((double)host->rng.randint(-15, 15));
		vel = dict({ { "xvel", (int64_t)(30000 * std::sin(angle)) }, { "yvel", (int64_t)(-30000 * std::cos(angle)) }, { "yaccel", (int64_t)30 } });
	}
	if (vid == "forest.lpflame") {
		Dictionary c = changes.duplicate(false);
		c["facing"] = (int64_t)(num(pget(vel, "xvel")) < 0 ? 180 : 0);
		c["lifetime"] = (int64_t)1000;
		changes = c;
	}
	// ExplorationEnemies._shot
	std::array<double, 2> at = point ? *point : std::array<double, 2>{ parent.pos[0] + num(pget(parent.props, "wmp")) / 2, parent.pos[1] + num(pget(parent.props, "hmp")) / 2 };
	changes = py::deepcopy(changes);
	if (vid != "forest.gftseed") {
		changes["move"] = dict({ { "vel", py::deepcopy(vel) } });
	}
	if (vid == "forest.bdbomb" || vid == "forest.lpseed" || vid == "forest.minerrock") {
		if (!changes.has("lifetime")) {
			changes["lifetime"] = (int64_t)(vid == "forest.minerrock" ? 12000 : 6000);
		}
	}
	int64_t oid = host->create(vid, at[0], at[1], parent.id, changes);
	add_actor(oid);
	count("projectiles");
	if (vid == "forest.gftseed") {
		Actor *row = host->actor(oid);
		row->props.erase("facing");
		((Dictionary)((Dictionary)host->pending_creates[oid]["create_"])["props_"]).erase("facing_");
		if (num(pget(vel, "xvel")) < 0) {
			row->props["facing"] = (int64_t)180;
			host->batch.modify(oid, "FACING", (int64_t)180);
		}
		host->created_at_end(oid);
		Shot *s = shots.find(oid);
		s->model.at = host->actor(oid)->born;
		s->model.move = dict({ { "vel", py::deepcopy(vel) } });
	}
	return oid;
}

void EffEnemies::emit(const Event &event) {
	Actor *parent = host->actor(event.parent);
	if (parent == nullptr || retired.count(parent->id)) {
		return;
	}
	State *state = states.find(parent->id);
	int64_t direction = state->dir;
	if (event.kind == "hive") {
		int64_t live = 0;
		for (int64_t c : state->children) {
			live += host->actors.has(c) ? 1 : 0;
		}
		if (live >= 6) {
			return;
		}
		static const char *vids[4] = { "forest.goblinsworder", "forest.goblinthrower", "forest.goblinfirethrower", "forest.goblinhopling" };
		String vid = vids[host->rng.choice_index(4)];
		double height = num(host->template_props(vid)["hmp"]);
		int64_t child = host->create(vid, parent->pos[0] + 11776, parent->pos[1] + num(parent->props["hmp"]) - height, parent->id);
		host->created_at_end(child);
		add_actor(child);
		state = states.find(parent->id);
		state->children.insert(child);
		presentation_of(host)->sound(child, "forest.goblinhivespawn", repr(child));
		count("hive_births");
		return;
	}
	if (event.kind == "throw") {
		int64_t phase = event.phase < 0 ? 0 : event.phase;
		static const int64_t d[3][2] = { { 17664, 1024 }, { 16896, 1024 }, { 16896, 1280 } };
		double dx = (double)d[phase][0], dy = (double)d[phase][1];
		if (direction < 0) {
			dx = num(parent->props["wmp"]) - dx - 4608;
		}
		shot(*parent, "forest.gtproj", dict({ { "xvel", direction * 10000 }, { "yvel", (int64_t)0 } }),
				std::array<double, 2>{ parent->pos[0] + dx, parent->pos[1] + dy });
		return;
	}
	if (event.kind == "drop") {
		int64_t phase = event.capture_phase < 0 ? 0 : event.capture_phase;
		static const int64_t v[3][2] = { { -12202, 27406 }, { 0, 30000 }, { 19283, 22981 } };
		static const int64_t d[3][2] = { { 6400, 7168 }, { 6656, 6656 }, { 6656, 5888 } };
		double dx = (double)d[phase][0], dy = (double)d[phase][1];
		if (direction < 0) {
			dx = num(parent->props["wmp"]) - dx - 2560;
		}
		Dictionary vel = dict({ { "xvel", direction * v[phase][0] }, { "yvel", v[phase][1] } });
		if (is_normal()) {
			// ff_run: straight down (MEASURED, all 81 normal bombs (0, 20000))
			vel = dict({ { "xvel", (int64_t)0 }, { "yvel", (int64_t)normal_num("drop_yvel", 20000) } });
		}
		shot(*parent, "forest.bdbomb", vel, std::array<double, 2>{ parent->pos[0] + dx, parent->pos[1] + dy });
		return;
	}
	if (event.kind == "mseed") {
		master_seed(*parent, event.phase < 0 ? 0 : event.phase);
		return;
	}
	if (event.kind == "firethrow") {
		int64_t phase = event.phase < 0 ? 0 : event.phase;
		const auto &choices = VELOCITIES_BY_PHASE[(size_t)phase];
		auto pair = choices[(size_t)host->rng.choice_index((int64_t)choices.size())];
		int64_t vx = pair.first, vy = pair.second;
		vx = direction > 0 ? vx : -vx - 256;
		const int64_t *m = direction > 0 ? MUZZLES_RIGHT[phase] : MUZZLES_LEFT[phase];
		shot(*parent, "forest.gftseed", dict({ { "xvel", vx }, { "yvel", vy }, { "yaccel", GFT_YACCEL }, { "maxyvel", GFT_MAXYVEL } }),
				std::array<double, 2>{ parent->pos[0] + (double)m[0], parent->pos[1] + (double)m[1] });
	}
}

void EffEnemies::impact(int64_t oid, const Variant &reason, std::optional<std::array<double, 2>> effect_point) {
	Shot *s = shots.find(oid);
	if (s != nullptr && s->vid == "forest.lpseed" && is_normal()) {
		// ff_run: a plant's seed ends where it lands (MEASURED: the 30 normal
		// seeds that ended were BLOCKED, with no flames, sound or effect)
		retire(oid, reason);
		return;
	}
	if (s != nullptr && s->vid == "forest.gmseed") {
		Actor *row = host->actor(oid);
		if (row != nullptr) {
			double center[2] = { row->pos[0] + num(pget(row->props, "wmp")) / 2, row->pos[1] + num(pget(row->props, "hmp")) / 2 };
			seed_split(oid, center);
		}
		retire(oid, reason, false);
		return;
	}
	if (s != nullptr && s->vid == "forest.lpseed") {
		// MeasuredForestEnemies._impact: two flames from the impact point
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return;
		}
		for (int64_t direction : { (int64_t)-1, (int64_t)1 }) {
			row = host->actor(oid);
			int64_t child = shot(*row, "forest.lpflame", dict({ { "xvel", direction } }), std::array<double, 2>{ row->pos[0], row->pos[1] });
			host->created_at_end(child);
			Flame *f = flames.find(child);
			if (f != nullptr) {
				f->next = host->actor(child)->born;
			}
		}
		presentation_of(host)->sound(oid, "forest.lpseedsplit", repr(oid));
		retire(oid, reason);
		return;
	}
	Shot taken;
	if (!shots.pop(oid, &taken)) {
		return;
	}
	Actor *row = host->actor(oid);
	if (row == nullptr) {
		return;
	}
	String vid = taken.vid;
	double center[2] = { row->pos[0] + num(pget(row->props, "wmp")) / 2, row->pos[1] + num(pget(row->props, "hmp")) / 2 };
	String effect = vid == "forest.bcbomb" ? "forest.bcbombx" : vid == "forest.bdbomb" ? "forest.bdbombx" : vid == "forest.gftseed" ? "forest.gftfire" : "";
	if (!effect.is_empty()) {
		Dictionary p = host->template_props(effect);
		std::array<double, 2> at = effect_point ? *effect_point : std::array<double, 2>{ center[0] - num(p["wmp"]) / 2, center[1] - num(p["hmp"]) };
		int64_t child = host->create(effect, at[0], at[1], oid);
		host->created_at_end(child);
		owned.insert(child);
		effects.insert(child);
	}
	retire(oid, reason, false);
}

// ff_run: the exploration Goblin Master's seed (MEASURED, the friend's normal
// recordings: 3 masters, 36 seeds, research/docs/FF_RUN_2026-11-21.md). It
// stands still and never turns (its recorded facing); each of an attack's
// three seeds leaves its muzzle (top-left offsets as the mid's Master: (17, 39),
// (20, 21), (28, 46) px, mirrored when it faces right) at 30000 (457.8 px/s),
// a whole-degree angle 31-73 above level towards its facing, gravity 40, and
// bursts when its fuse runs out (412-1481 ms) or it hits a wall: the mid's
// Master's "seed" attack in the Elite arena (fullrun_forest.cpp mid_emit).
void EffEnemies::master_seed(Actor &parent, int64_t index) {
	Dictionary m = master();
	State *state = states.find(parent.id);
	if (state == nullptr || m.is_empty()) {
		return;
	}
	Array muzzles = m.get("muzzles", Array());
	if (muzzles.is_empty()) {
		return;
	}
	Array muzzle = muzzles[py::mod(index, (int64_t)muzzles.size())];
	double size = 8192;
	double dx = num(muzzle[0]), dy = num(muzzle[1]);
	if (state->dir > 0) {
		dx = num(parent.props["wmp"]) - dx - size;
	}
	Array angles = m.get("angle_deg", Array());
	Array lives = m.get("life_ms", Array());
	int64_t degrees = host->rng.randint(angles.size() == 2 ? py::to_int(angles[0]) : 31, angles.size() == 2 ? py::to_int(angles[1]) : 73);
	int64_t life = host->rng.randint(lives.size() == 2 ? py::to_int(lives[0]) : 412, lives.size() == 2 ? py::to_int(lives[1]) : 1481);
	double speed = num(pget(m, "speed", (int64_t)30000));
	double a = radians((double)degrees);
	Dictionary vel = dict({ { "xvel", state->dir * (int64_t)(speed * std::cos(a)) }, { "yvel", -(int64_t)(speed * std::sin(a)) },
			{ "yaccel", py::to_int(pget(m, "gravity", (int64_t)40)) } });
	int64_t oid = shot(parent, "forest.gmseed", vel, std::array<double, 2>{ parent.pos[0] + dx, parent.pos[1] + dy },
			dict({ { "lifetime", life }, { "facing", (int64_t)(state->dir > 0 ? 0 : 180) } }));
	presentation_of(host)->sound(oid, "forest.gthrow", repr(oid));
	count("master_seeds");
}

// ff_run: a Master's seed burst (MEASURED: a forest.gmseedx, 250 ms, at its
// centre and 4 forest.gmseedpart -- the Elite's 5 -- at 12000 (183.1 px/s),
// 90 degrees apart from a whole-degree start, each 5 s or until it hits a
// wall; parts start ~16 px out, INFERRED from the recorded positions)
void EffEnemies::seed_split(int64_t oid, const double center[2]) {
	Dictionary m = master();
	Dictionary fx = host->template_props("forest.gmseedx");
	int64_t effect = host->create("forest.gmseedx", center[0] - num(pget(fx, "wmp", (int64_t)16384)) / 2,
			center[1] - num(pget(fx, "hmp", (int64_t)16384)) / 2, oid);
	host->created_at_end(effect);
	owned.insert(effect);
	effects.insert(effect);
	int64_t parts = m.is_empty() ? 5 : py::to_int(pget(m, "parts", (int64_t)4));
	double speed = num(pget(m, "part_speed", (int64_t)12000));
	double out = num(pget(m, "part_offset", (int64_t)4200));
	int64_t base = host->rng.randint(0, 359 / parts);
	for (int64_t i = 0; i < parts; i++) {
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return;
		}
		double a = radians((double)base + (double)i * 360. / (double)parts);
		double ux = std::cos(a), uy = std::sin(a);
		int64_t child = shot(*row, "forest.gmseedpart", dict({ { "xvel", (int64_t)(speed * ux) }, { "yvel", (int64_t)(speed * uy) } }),
				std::array<double, 2>{ center[0] + ux * out - 2560, center[1] + uy * out - 2560 });
		host->created_at_end(child);
	}
	count("seed_splits");
}

void EffEnemies::fire_trooper(Actor &row, Trooper &fsm) {
	double dx = fsm.direction > 0 ? 14336 : -3072;
	double point[2] = { row.pos[0] + dx, row.pos[1] + 6400 };
	auto goal = target(row);
	double vx, vy;
	if (goal) {
		vx = (*goal)[0] - point[0] - 1280;
		vy = (*goal)[1] - point[1] - 1280;
	} else {
		vx = (double)fsm.direction;
		vy = 0;
	}
	double length = py::hypot(vx, vy);
	if (!length) {
		length = 1.;
	}
	Dictionary vel = dict({ { "xvel", (((int64_t)(vx / length * 22500)) >> 8) * 256 }, { "yvel", (((int64_t)(vy / length * 22500)) >> 8) * 256 } });
	int64_t oid = shot(row, "forest.bullet", vel, std::array<double, 2>{ point[0], point[1] },
			dict({ { "pose", (int64_t)(std::fabs(vx) >= std::fabs(vy) ? 2 : 3) } }));
	presentation_of(host)->sound(oid, "forest.bulletgen", repr(oid));
	count("trooper_shots");
}

void EffEnemies::step_trooper(Actor &row, Trooper &fsm, double dt) {
	double at = host->room_time;
	if (fsm.has_fire_at && at >= fsm.fire_at) {
		fire_trooper(row, fsm);
		fsm.has_fire_at = false;
		fsm.attack = "recovery";
	}
	if (fsm.attack == "recovery" && at >= fsm.ready_at) {
		fsm.attack = "ready";
	}
	if (at >= fsm.think_at) {
		fsm.think_at = at + .05;
		auto goal = target(row, 600 * 512);
		double dx = goal ? (*goal)[0] - row.pos[0] - num(row.props["wmp"]) / 2 : 0;
		if (fsm.attack == "ready" && goal && dx * fsm.direction >= 0) {
			fsm.attack = "windup";
			fsm.has_fire_at = true;
			fsm.fire_at = at + .300;
			fsm.hold_until = at + .528;
			fsm.ready_at = at + 1.25;
			host->batch.animprops(row.id, 2, 528, false, 0);
		}
	}
	fsm.movement = at < fsm.hold_until ? "hold" : "patrol";
	double vx = fsm.movement == "hold" ? 0 : fsm.direction > 0 ? 39000 : -40000;
	bool blocked = ground(host, row, fsm.physics, dt, vx, true);
	if (vx && (blocked || fsm.physics.edge)) {
		fsm.direction *= -1;
		int64_t facing = fsm.direction > 0 ? 0 : 180;
		row.props["facing"] = facing;
		host->batch.modify(row.id, "FACING", facing);
	}
	int64_t pose = fsm.movement == "hold" ? 4 : fsm.physics.grounded ? 5 : 1;
	if (!py::eq(pget(row.props, "pose"), pose)) {
		row.props["pose"] = pose;
		host->batch.modify(row.id, "POSE", pose);
	}
	send_move(row.id, row.pos[0], row.pos[1], std::max((int64_t)1, py::round(dt * 1000)));
}

void EffEnemies::step_flames() {
	double at = host->room_time;
	for (int64_t oid : std::vector<int64_t>(flames.order)) {
		Flame *state = flames.find(oid);
		if (state == nullptr) {
			continue;
		}
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			flames.pop(oid);
			continue;
		}
		if (host->wire_lifetime_due(oid) == 1) {
			retire(oid, "LIFETIME");
			continue;
		}
		while (at + 1e-9 >= state->next) {
			double previous_vy = state->g.vy;
			state->g.vy += .5 * 340000 * .05;
			ground(host, *row, state->g, .05, state->direction > 0 ? 54000 : -55000);
			if (!state->g.grounded) {
				state->g.vy = pmin(160000., previous_vy + 340000 * .05);
			}
			int64_t pose = state->g.grounded ? 5 : state->g.vy < 0 ? 3 : 1;
			if (!py::eq(pget(row->props, "pose"), pose)) {
				row->props["pose"] = pose;
				host->batch.modify(oid, "POSE", pose);
			}
			send_move(oid, row->pos[0], row->pos[1], 50);
			state->next += .05;
		}
	}
}

bool seed_departing_side(const Actor &row, const double start[2], const double end[2], const double size[2], const Hit &hit) {
	if (hit.fraction != 0 || !hit.normals.empty()) {
		return false;
	}
	double x = row.pos[0], w = num(pget(row.props, "wmp"));
	return (start[0] + size[0] == x && end[0] < start[0]) || (start[0] == x + w && end[0] > start[0]);
}

void EffEnemies::base_step(double dt) {
	double at = host->room_time;
	if (mechanics != nullptr) {
		mechanics->advance_movers(dt);
	}
	int64_t move_dt = std::max((int64_t)1, py::round(dt * 1000));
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
		std::string species = state->species;
		// In game only (pack->game: the run carried retail_floors; the worker
		// transcripts never do): bomb crawlers and hives act room-wide.
		// MEASURED (research/tools/eff_ai/measure_ranges.py, the user's EFF
		// sessions; shots by enemies no player had hit yet, distance to the
		// nearest player): crawler lobs n=840, 28% within the reference's
		// shooting 194560 and 64% within its waking 460800, up to 2185624;
		// hive births n=32, 25% / 50%, up to 1447425. Throwers, fire
		// throwers, droppers and plants keep the reference's gates (92-100%
		// of their live shots within 194560).
		const double reach_wide = host->pack->game && (species == "crawler" || species == "hive") ? 2250000. : 0.;
		if (target(*row, reach_wide > 0 ? reach_wide : 1800 * 256)) {
			state->awake = true;
		}
		if (!state->awake || species == "bug" || species == "frog" || species == "jumper") {
			continue;
		}
		// (ff_run's exploration Goblin Master: MEASURED, its first attack with
		// the player 797-850 px away, as the mid's Master's acquire_px 850)
		const double reach = species == "master" ? num(pget(master(), "acquire_px", (int64_t)850)) * 256 : reach_wide > 0 ? reach_wide : 760 * 256;
		auto nearby = target(*row, reach);
		int64_t direction = nearby && (*nearby)[0] > row->pos[0] + num(row->props["wmp"]) / 2 ? 1 : -1;
		if (nearby && (species == "sword" || species == "shield")) {
			face(*row, *state, direction);
		}
		double vx = (double)state->dir * (state->dir > 0 ? 19000 : 20000);
		if ((species == "sword" || species == "shield") && nearby) {
			vx = state->dir > 0 ? 97000 : -98000;
		}
		if (species == "crawler") {
			vx = state->dir > 0 ? 39000 : -40000;
		}
		if (species == "hop") {
			vx = state->dir > 0 ? 70000 : -71000;
		}
		if (species == "miner") {
			vx = state->dir > 0 ? 117000 : -118000;
			if (at < state->mining_until) {
				vx = 0;
			}
		}
		if (species == "plant" || species == "hive" || species == "master") {
			vx = 0;
		}
		if (species == "dropper") {
			if (at >= state->leg_until) {
				state->leg_until = at + 2.;
				double px = nearby ? (*nearby)[0] : state->home[0], py_ = nearby ? (*nearby)[1] : state->home[1];
				double dx = px - row->pos[0], dy = py_ - 180 * 256 - row->pos[1];
				double distance = pmax(1, py::hypot(dx, dy));
				state->fly_vel[0] = dx / distance * 58000;
				state->fly_vel[1] = dy / distance * 58000;
			}
			row->vel[0] = state->fly_vel[0];
			row->vel[1] = state->fly_vel[1];
			row->pos[0] = row->pos[0] + row->vel[0] * dt;
			row->pos[1] = row->pos[1] + row->vel[1] * dt;
			row->pos_int[0] = row->pos_int[1] = false;
		} else if (species != "plant" && species != "hive" && species != "master") {
			if (state->has_pending_jump && at >= state->pending_jump) {
				state->g.vy = species == "hop" ? -150000 : -99840;
				state->g.grounded = false;
				state->has_pending_jump = false;
			}
			bool avoid = species == "throw" || species == "firethrow" || species == "crawler" || species == "miner";
			bool blocked = ground(host, *row, state->g, dt, vx, avoid);
			if (blocked || state->g.edge) {
				face(*row, *state, -state->dir);
			}
			bool mining = species == "miner" && at < state->mining_until;
			set_pose(*row, !state->g.grounded && state->g.vy < 0 ? 3 : !state->g.grounded ? 1 : mining ? 4 : nearby ? 5 : 4);
		}
		if (nearby && at >= state->next) {
			if (species == "throw" || species == "firethrow") {
				face(*row, *state, direction);
				// ff_run: a fire thrower throws one seed, with its own clip
				// (MEASURED: 88 of 88 normal attacks one seed, ~0.36 s after
				// animation 7 / 1188 ms; the Elite's three after 6 / 1782 ms)
				bool single = species == "firethrow" && is_normal();
				presentation_of(host)->action(oid, single ? "firethrow_normal" : species, repr(at));
				static const double delays[3] = { .396, .594, .759 };
				for (int64_t phase = 0; phase < (single ? 1 : 3); phase++) {
					schedule(*row, delays[phase], species, phase);
				}
				state->next = at + 2.3;
			} else if (species == "master") {
				// ff_run: MEASURED, animation 2 / 2178 ms, then three seeds
				// 0.62, 0.95 and 1.29 s later, every 3.03 s (median of 11)
				presentation_of(host)->action(oid, "master", repr(at));
				Dictionary m = master();
				Array delays = m.get("delays_s", Array());
				for (int64_t phase = 0; phase < 3; phase++) {
					schedule(*row, delays.size() == 3 ? num(delays[phase]) : .62 + .33 * (double)phase, "mseed", phase);
				}
				state->next = at + num(pget(m, "period_s", 3.03));
			} else if (species == "crawler") {
				shot(*row, "forest.bcbomb", dict({ { "xvel", state->dir * 20784 }, { "yvel", (int64_t)-12000 }, { "yaccel", (int64_t)40 } }));
				state = states.find(oid);
				state->next = at + .71;
			} else if (species == "dropper") {
				presentation_of(host)->action(oid, "drop", repr(at));
				for (double delay : { .1, .88, 1.295 }) {
					schedule(*row, delay, "drop");
				}
				state->next = at + 2.4;
			} else if (species == "plant") {
				int64_t vxseed = host->rng.randint(-5000, 5000);
				shot(*row, "forest.lpseed",
						dict({ { "xvel", vxseed }, { "yvel", -py::round(std::sqrt(30000. * 30000. - (double)(vxseed * vxseed))) }, { "yaccel", (int64_t)30 } }),
						std::array<double, 2>{ row->pos[0] + num(row->props["wmp"]) / 2 - 4096, row->pos[1] - 4096 });
				state = states.find(oid);
				state->next = at + 1.05;
			} else if (species == "hive") {
				presentation_of(host)->action(oid, "hive", repr(at));
				schedule(*row, 1.2, "hive");
				state->next = at + 3.2;
			} else if ((species == "hop" || species == "jumper") && state->g.grounded) {
				face(*row, *state, direction);
				state->has_pending_jump = true;
				state->pending_jump = at + (species == "hop" ? .528 : 0);
				if (species == "hop") {
					presentation_of(host)->action(oid, "hop", repr(at));
				}
				state->next = at + 2.4;
			} else if (species == "miner") {
				presentation_of(host)->action(oid, "miner", repr(at));
				std::vector<int64_t> picks = host->rng.sample_indices(16, 4);
				for (int64_t k : picks) {
					int64_t xvel = MINER_VELOCITIES[k][0], yvel = MINER_VELOCITIES[k][1];
					row = host->actor(oid);
					State *s2 = states.find(oid);
					shot(*row, "forest.minerrock",
							dict({ { "xvel", py::round((double)(-s2->dir * xvel) * 256 / 1000) }, { "yvel", py::round((double)yvel * 256 / 1000) },
									{ "yaccel", py::round(340000. * 256 / 1000000) } }),
							std::array<double, 2>{ row->pos[0], row->pos[1] });
				}
				state = states.find(oid);
				state->mining_until = at + .6;
				state->next = at + .515;
			}
		}
		if (species != "plant" && species != "hive") {
			row = host->actor(oid);
			send_move(oid, row->pos[0], row->pos[1], move_dt);
		}
	}
	fauna->step(dt);
	for (int64_t oid : std::vector<int64_t>(fauna->actors.order)) {
		Actor *row = host->actor(oid);
		if (row != nullptr) {
			send_move(oid, row->pos[0], row->pos[1], move_dt);
		}
	}
	std::vector<Event> due, later;
	for (auto &e : pending) {
		(e.at <= at ? due : later).push_back(e);
	}
	pending = later;
	for (auto &e : due) {
		emit(e);
	}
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
		if (host->wire_lifetime_due(oid) == 1) {
			expire(oid);
			continue;
		}
		double native_at = (double)host->wire_end_ms / 1000.;
		bool seed = s->vid == "forest.gftseed";
		if (seed && native_at <= row->born) {
			continue;
		}
		Vec2d e = s->model.position(native_at);
		double end[2] = { e.x, e.y }, old[2] = { row->pos[0], row->pos[1] }, size[2] = { num(row->props["wmp"]), num(row->props["hmp"]) };
		std::vector<Actor *> solids;
		for (int64_t key : host->actors.order) {
			Actor *r = host->actor(key);
			if (key != oid && !shots.has(key) && kind_is(*r, 1)) {
				solids.push_back(r);
			}
		}
		std::optional<std::pair<Hit, Actor *>> detail;
		std::optional<double> contact;
		if (seed) {
			for (Actor *r : solids) {
				auto h = terrain_hit(*r, old, end, size, &error);
				if (h && !seed_departing_side(*r, old, end, size, *h)) {
					if (!detail || h->fraction < detail->first.fraction) {
						detail = std::make_pair(*h, r);
					}
				}
			}
			if (detail) {
				contact = detail->first.fraction;
			}
		} else {
			for (Actor *r : solids) {
				auto hit = terrain_contact(*r, old, end, size, &error);
				if (hit && (!contact || *hit < *contact)) {
					contact = hit;
				}
			}
		}
		row->pos[0] = end[0];
		row->pos[1] = end[1];
		row->pos_int[0] = row->pos_int[1] = false;
		row->vel[0] = dt ? (end[0] - old[0]) / dt : 0.;
		row->vel[1] = dt ? (end[1] - old[1]) / dt : 0.;
		if (seed) {
			if (!s->pose_started) {
				set_pose(*row, 3);
				s->pose_started = true;
			}
			if (detail && detail->first.axes == std::vector<std::string>{ "x" } && !detail->first.normals.empty()) {
				double fraction = detail->first.fraction;
				Dictionary v = s->model.move["vel"];
				double ms = pmax(0, (native_at - s->model.at) * 1000);
				double velocity = pmin(num(pget(v, "maxyvel", INF)), num(pget(v, "yvel")) + num(pget(v, "yaccel")) * ms);
				double x = old[0] + (end[0] - old[0]) * fraction;
				row->pos[0] = x;
				row->pos[1] = end[1];
				Variant xvel = pget(v, "xvel");
				Variant reflected = xvel.get_type() == Variant::FLOAT ? Variant(-num(xvel) - 256) : Variant(-py::to_int(xvel) - 256);
				s->model.origin = { row->pos[0], row->pos[1] };
				s->model.at = native_at;
				s->model.move = dict({ { "vel", dict({ { "xvel", reflected }, { "yvel", velocity }, { "yaccel", GFT_YACCEL }, { "maxyvel", GFT_MAXYVEL } }) } });
				int64_t facing = num(reflected) > 0 ? 0 : 180;
				row->props["facing"] = facing;
				host->batch.modify(oid, "FACING", facing);
				count("gftseed_side_bounces");
				contact.reset();
			}
			if (!contact) {
				send_move(oid, row->pos[0], row->pos[1], move_dt);
				continue;
			}
		}
		if (s->vid == "forest.lpseed" && !s->opened && at - row->born >= .8) {
			presentation_of(host)->action(oid, "seed_open", repr(oid));
			s->opened = true;
		}
		if (contact) {
			double f = pmax(0, *contact - .001);
			row->pos[0] = old[0] + (end[0] - old[0]) * f;
			row->pos[1] = old[1] + (end[1] - old[1]) * f;
			if (s->vid == "forest.minerrock") {
				shots.pop(oid);
				row->props.erase("move");
				host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", Dictionary(), 0);
				send_move(oid, row->pos[0], row->pos[1], 1);
			} else if (seed && detail->first.axes == std::vector<std::string>{ "y" } && detail->first.normals.size() == 1 &&
					detail->first.normals[0][0] == 0. && detail->first.normals[0][1] == -1.) {
				Dictionary fire = host->template_props("forest.gftfire");
				double floor = detail->second->pos[1];
				impact(oid, "BLOCKED",
						std::array<double, 2>{ std::floor(end[0] / 256) * 256 + (size[0] - num(fire["wmp"])) / 2, floor - num(fire["hmp"]) });
			} else {
				impact(oid);
			}
		}
	}
}

void EffEnemies::step(double dt) {
	// install_eff_flyer_walls: droppers and bugs slide along solid terrain
	flyers.clear();
	for (int64_t oid : host->actors.order) {
		State *s = states.find(oid);
		if (s != nullptr && (s->species == "dropper" || s->species == "bug")) {
			Actor *row = host->actor(oid);
			flyers[oid] = { row->pos[0], row->pos[1] };
		}
	}
	filtering = !flyers.empty();
	rects.clear();
	if (filtering) {
		for (int64_t oid : host->actors.order) {
			Actor *row = host->actor(oid);
			if (row->dead || !kind_is(*row, 1)) {
				continue;
			}
			double w = w_of(*row), h = h_of(*row);
			if (w > 0 && h > 0) {
				rects.push_back({ row->pos[0], row->pos[1], w, h, py::to_int(pget(row->props, "shapetype", (int64_t)0)) });
			}
		}
	}
	base_step(dt);
	for (int64_t oid : states.order) {
		State *s = states.find(oid);
		if (s->species == "crawler" && s->has_rest) {
			s->next = pmax(s->next, s->rest_until);
		}
	}
	for (int64_t oid : std::vector<int64_t>(troopers.order)) {
		Trooper *fsm = troopers.find(oid);
		Actor *row = host->actor(oid);
		if (fsm != nullptr && row != nullptr && !retired.count(oid)) {
			step_trooper(*row, *fsm, dt);
		}
	}
	step_flames();
	filtering = false;
}

bool EffEnemies::feedback(const Dictionary &event) {
	String kind = py::to_str(event.get("kind", Variant()));
	if (kind != "damage" && kind != "destroy") {
		return false;
	}
	if (event.has("ownerid") && (py::truthy(event["ownerid"]) ? py::to_int(event["ownerid"]) : 0) != host->worldid) {
		return false;
	}
	Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
	int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
	if (!owned.count(oid)) {
		return false;
	}
	if (retired.count(oid)) {
		return true;
	}
	for (const char *k : { "event_id", "seq", "native_t", "source_t_ms" }) {
		if (event.has(k)) {
			std::string key = std::string(k) + "|" + py::utf8(py::to_str(event[k])) + "|" + std::to_string(oid) + "|" + py::utf8(kind) + "|" +
					py::utf8(py::to_str(event.get("value", Variant()))) + "|" + py::utf8(py::to_str(event.get("reason", Variant())));
			if (seen.count(key)) {
				return true;
			}
			seen.insert(key);
			order.push_back(key);
			if (order.size() > 4096) {
				seen.erase(order.front());
				order.pop_front();
			}
			break;
		}
	}
	Actor *row = host->actor(oid);
	if (row == nullptr) {
		return true;
	}
	if (py::truthy(pget(row->props, "invulnerable", Variant()))) {
		return true;
	}
	Variant reason = event.get("reason", (int64_t)2);
	if (kind == "damage") {
		Variant v = event.has("value") ? event["value"] : event.get("val", (int64_t)0);
		int64_t value = py::truthy(v) ? py::to_int(v) : 0;
		if (value <= 0 || row->hp.get_type() == Variant::NIL) {
			return true;
		}
		int64_t hp = std::max((int64_t)0, py::to_int(row->hp) - value);
		row->hp = hp;
		row->props["hitpoints"] = hp;
		host->batch.modify(oid, "HITPOINTS", hp);
		if (hp > 0) {
			return true;
		}
		reason = (int64_t)2;
	}
	Shot *s = shots.find(oid);
	bool lifetime = py::eq(reason, (int64_t)6) || reason == Variant("LIFETIME");
	if (s != nullptr) {
		if (s->vid == "forest.gftseed" && lifetime) {
			retire(oid, reason);
		} else if (py::eq(reason, (int64_t)5) || lifetime || reason == Variant("BLOCKED")) {
			impact(oid, reason);
		} else {
			retire(oid, reason);
		}
	} else {
		bool hp_death = py::eq(reason, (int64_t)2) || py::to_str(reason).to_upper() == "HITPOINTS";
		retire(oid, reason, states.has(oid) && hp_death);
	}
	return true;
}

Dictionary EffEnemies::status() {
	Dictionary out;
	OrderedMap<std::string, int64_t> species;
	for (int64_t oid : states.order) {
		const std::string &sp = states.find(oid)->species;
		int64_t *c = species.find(sp);
		species.set(sp, (c ? *c : 0) + 1);
	}
	Dictionary sp_out;
	for (auto &k : species.order) {
		sp_out[py::str(k)] = *species.find(k);
	}
	sp_out["trooper"] = (int64_t)troopers.size();
	out["species"] = sp_out;
	out["projectiles"] = (int64_t)shots.size();
	Dictionary c;
	for (auto &k : counts.order) {
		c[py::str(k)] = *counts.find(k);
	}
	out["counts"] = c;
	out["evidence"] = "D templates/slots/sounds and native MOVE; FIT asymmetric speeds; SIM perception/navigation/cooldowns/launch selection";
	out["flames"] = (int64_t)flames.size();
	OrderedMap<std::string, int64_t> movement, attack;
	for (int64_t oid : troopers.order) {
		const Trooper &t = *troopers.find(oid);
		int64_t *m = movement.find(t.movement);
		movement.set(t.movement, (m ? *m : 0) + 1);
		int64_t *a = attack.find(t.attack);
		attack.set(t.attack, (a ? *a : 0) + 1);
	}
	Dictionary mo, ao;
	for (auto &k : movement.order) {
		mo[py::str(k)] = *movement.find(k);
	}
	for (auto &k : attack.order) {
		ao[py::str(k)] = *attack.find(k);
	}
	out["trooper_movement_fsm"] = mo;
	out["trooper_attack_fsm"] = ao;
	out["capture_policy"] = "MEASURED emitters/traits; FIT flame motion; SIM Trooper perception, routing, recovery; no recovered Lua";
	return out;
}

// ---------------------------------------------------------------- fauna

void Fauna::remove(int64_t id, const String &reason) {
	if (retired.count(id)) {
		return;
	}
	retired.insert(id);
	actors.pop(id);
	owner->retire(id, reason);
}

void Fauna::ground(A &a, double dt) {
	// MeasuredFauna.ground
	if (a.vel[0]) {
		a.vel[0] = (a.vel[0] > 0 ? 58000. : -59000.) / 256;
	}
	if (a.kind == "frog") {
		a.gravity = 340000. / 256;
	}
	// _Fauna.ground
	Actor *row = host->actor(a.id);
	EffEnemies::State *state = owner->states.find(a.id);
	bool was = a.grounded;
	row->pos[0] = a.pos[0] * 256;
	row->pos[1] = a.pos[1] * 256;
	state->g.vy = a.vel[1] * 256;
	state->g.grounded = a.grounded;
	state->g.gravity = a.gravity * 256;
	eff::ground(host, *row, state->g, dt, a.vel[0] * 256);
	a.pos[0] = row->pos[0] / 256;
	a.pos[1] = row->pos[1] / 256;
	a.vel[1] = state->g.vy / 256;
	a.grounded = state->g.grounded;
	if (a.kind == "frog" && a.grounded && !was) {
		a.next_jump = time + num(npc["frog_rest_s"]);
		pose(a, 1);
	}
}

// ForestController.actors_step for frogs and bugs
void Fauna::actors_step(double dt, const std::set<int64_t> &awake) {
	std::vector<int64_t> ids;
	for (int64_t oid : actors.order) {
		if (awake.count(oid)) {
			ids.push_back(oid);
		}
	}
	std::set<int64_t> live(ids.begin(), ids.end());
	for (int64_t oid : ids) {
		if (!live.count(oid)) {
			continue;
		}
		A *a = actors.find(oid);
		if (a == nullptr) {
			continue;
		}
		if (time >= a->expiry) {
			live.erase(oid);
			remove(oid, "LIFETIME");
			continue;
		}
		double speed = num(npc["speed_px_s"]);
		auto p = target(*a, num(npc["acquire_px"]));
		if (a->grounded) {
			a->vel[0] = 0;
			if (p) {
				int64_t sign = (*p)[0] > a->pos[0] + a->size[0] / 2 ? 1 : -1;
				face(*a, (double)sign);
				if (a->kind == "frog" && time >= a->next_jump) {
					a->vel[0] = (double)sign * speed;
					a->vel[1] = -num(npc["frog_jump_px_s"]);
					pose(*a, 3);
					presentation_of(host)->sound(a->id, "forest.jumperjump", repr(time));
				} else if (a->kind == "bug") {
					a->vel[0] = (double)sign * speed;
				}
			} else if (a->kind == "bug") {
				a->vel[0] = (double)a->patrol_sign * speed;
				face(*a, (double)a->patrol_sign);
			}
		} else if (a->kind == "bug" || !p) {
			a->vel[0] = 0;
		}
		double old_x = a->pos[0], intended = a->vel[0];
		ground(*a, dt);
		if (a->kind == "bug" && a->grounded && !p && std::fabs(intended) > 0 && std::fabs(a->pos[0] - old_x) < std::fabs(intended * dt) * .1) {
			a->patrol_sign *= -1;
		}
		if (a->pos[1] > floor + 512) {
			live.erase(oid);
			remove(oid, "LIFETIME");
		}
	}
}

void Fauna::step(double dt) {
	time = host->room_time;
	players.clear();
	for (auto &p : owner->players()) {
		players.push_back({ p[0] / 256, p[1] / 256 });
	}
	std::set<int64_t> awake;
	for (int64_t oid : actors.order) {
		EffEnemies::State *s = owner->states.find(oid);
		if (s != nullptr && s->awake) {
			awake.insert(oid);
		}
	}
	actors_step(dt, awake);
	for (int64_t oid : std::vector<int64_t>(actors.order)) {
		if (!host->actors.has(oid)) {
			actors.pop(oid);
		}
	}
	for (int64_t oid : std::vector<int64_t>(actors.order)) {
		Actor *row = host->actor(oid);
		A *a = actors.find(oid);
		if (row == nullptr) {
			actors.pop(oid);
			continue;
		}
		row->pos[0] = a->pos[0] * 256;
		row->pos[1] = a->pos[1] * 256;
		row->pos_int[0] = row->pos_int[1] = false;
		row->vel[0] = a->vel[0] * 256;
		row->vel[1] = a->vel[1] * 256;
		row->props["facing"] = a->facing;
		row->props["pose"] = a->pose;
	}
}

} // namespace

std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error) {
	Dictionary entities = py::deepcopy(pack->archive->json("maps/eff_run/encounters/mid/entities.json"));
	auto session = std::make_unique<ActorSession>(server, instance, bridge, pack, "eff_run",
			[entities](ActorSession *host) { return std::make_unique<EffEnemies>(host, entities); },
			[](ActorSession *host) {
				auto mechanics = std::make_unique<EffMechanics>(host);
				static_cast<EffEnemies *>(host->enemies.get())->mechanics = mechanics.get();
				return mechanics;
			},
			[](ActorSession *host) { return std::make_unique<EffPresentation>(host); });
	if (!session->error.empty()) {
		*error = session->error;
	}
	return session;
}

} // namespace eff
} // namespace fullrun
