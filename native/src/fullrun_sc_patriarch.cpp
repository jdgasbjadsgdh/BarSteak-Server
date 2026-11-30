// The Star Cathedral's Patriarch duel in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_patriarch controller.py PatriarchController, turrets.py
// WallTurrets and session.py PatriarchLiveSession's wire adapter, bound to the
// run's room as sc_run/encounters.py binds it (bound_pack, create, finished).
// The worker's Transport has no room, so personalize_delta is the identity
// (full_map_worker.activate replaces it), and its Bridge has no
// snapshot_players or duel_entry.

#include "fullrun_sc_encounters.h"

#include "fullrun_gen.h"
#include "fullrun_py_random.h"

#include <godot_cpp/classes/time.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

namespace fullrun {
namespace sc {

Dictionary merged_templates(const Dictionary &level, const Dictionary &own) {
	Dictionary merged = py::deepcopy(level);
	Dictionary o = py::deepcopy(own);
	Array keys = o.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		merged[keys[i]] = o[keys[i]];
	}
	return merged;
}

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double PI = 3.141592653589793;
using gen::num;

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
Array arr(std::initializer_list<Variant> v) {
	Array a;
	for (auto &x : v) {
		a.push_back(x);
	}
	return a;
}
double radians(double d) { return d * (PI / 180.0); }
double degrees(double r) { return r * (180.0 / PI); }

// controller.sweep: first swept AABB contact
std::optional<double> sweep(const double origin[2], const double delta[2], const std::array<double, 4> &box, const double size[2]) {
	double lo = 0., hi = 1.;
	for (int k = 0; k < 2; k++) {
		double p = origin[k], d = delta[k], b = box[k], w = box[k + 2], s = size[k];
		double near_ = b - s, far_ = b + w;
		if (std::fabs(d) < 1e-10) {
			if (!(near_ < p && p < far_)) {
				return std::nullopt;
			}
		} else {
			double a = (near_ - p) / d, z = (far_ - p) / d;
			lo = std::max(lo, std::min(a, z));
			hi = std::min(hi, std::max(a, z));
			if (hi < lo) {
				return std::nullopt;
			}
		}
	}
	return hi >= 0 && lo <= 1 ? std::optional<double>(lo) : std::nullopt;
}

using Key = std::pair<int64_t, int64_t>;
std::string key_repr(const Key &k) { return "(" + std::to_string(k.first) + ", " + std::to_string(k.second) + ")"; }

struct PActor {
	int64_t id;
	String vid, kind;
	double pos[2], size[2], vel[2];
	double born, until;
	// rock / incen state
	String phase;
	double rise_from = 0, rise_to = 0, rise_end = 0;
	double target_velocity[2] = { 0, 0 };
	bool grounded = false;
	double next_motion = 0;
	std::optional<int64_t> creator;
	Dictionary properties;
	bool has_properties = false;
};

struct PlayerRow {
	double center[2];
	String name;
	int64_t life_id;
};

class Controller;

// turrets.py WallTurrets
class Turrets {
public:
	struct Row {
		Dictionary mount;
		int64_t id;
		String side;
		double x, y;
		double angle, next = INF, next_cycle = INF;
		int64_t remaining = 0;
		bool has_pending = false;
		double pending_at = 0, pending_angle = 0;
		double next_sync = 0.;
	};
	Controller *host;
	Dictionary rules;
	bool active = false;
	double rate;
	std::vector<Row> rows;
	explicit Turrets(Controller *h);
	Row *row(int64_t id) {
		for (auto &r : rows) {
			if (r.id == id) {
				return &r;
			}
		}
		return nullptr;
	}
	void activate();
	void stop() {
		active = false;
		for (auto &t : rows) {
			t.next = INF;
			t.next_cycle = INF;
			t.remaining = 0;
			t.has_pending = false;
		}
	}
	void step(double dt);
	void fire(Row &t, double angle);
	Dictionary status() {
		int64_t pending = 0;
		for (auto &t : rows) {
			pending += t.has_pending;
		}
		return dict({ { "active", active }, { "devices", (int64_t)rows.size() }, { "pending", pending } });
	}
};

class Controller {
public:
	static constexpr double STEP = 1. / 120;
	Dictionary entities, scene, templates;
	std::vector<std::array<double, 4>> solids;
	Dictionary dynamic_templates;
	PyRandom rng;
	double time = 0., remainder = 0.;
	String state = "waiting", action = "idle";
	double until = INF;
	std::vector<std::pair<Key, PlayerRow>> players;
	std::optional<Key> selected;
	Variant selected_life;
	Array events;
	OrderedMap<int64_t, PActor> actors;
	int64_t next_id = 2000;
	std::set<std::string> seen_damage;
	int64_t hp;
	double boss_pos[2] = { 864., 576. };
	struct Motion {
		double start, end, origin[2], dest[2];
	};
	std::optional<Motion> body_motion;
	int64_t volley = 0;
	struct Pending {
		double at, pos[2], vel[2];
	};
	std::vector<Pending> pending;
	std::vector<int64_t> rock_queue;
	Variant last_attack;
	std::unique_ptr<Turrets> turrets;
	double enemy_hp = 1.0, boss_attack_rate = 1.0, turret_attack_rate = 1.0; // game_settings.balance('sc_patriarch')

	Controller(Dictionary p_entities, Dictionary p_scene, Dictionary p_templates, std::vector<std::array<double, 4>> p_solids, int64_t seed) :
			entities(p_entities), scene(p_scene), templates(p_templates), solids(std::move(p_solids)), rng(seed) {
		hp = std::max((int64_t)1, py::round(num(sub("boss")["hp"]) * enemy_hp));
		turrets = std::make_unique<Turrets>(this);
	}

	Dictionary sub(const char *k) { return entities[k]; }
	double e(const char *group, const char *k) { return num(((Dictionary)entities[group])[k]); }

	void emit(const char *kind, Dictionary data = Dictionary()) {
		Dictionary ev = dict({ { "kind", kind }, { "at", time } });
		Array keys = data.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			ev[keys[i]] = py::deepcopy(data[keys[i]]);
		}
		events.push_back(ev);
	}
	Array drain() {
		Array out = events;
		events = Array();
		return out;
	}

	void set_players(const std::vector<const PlayerState *> &live) {
		players.clear();
		for (auto *p : live) {
			if (!p->alive) {
				continue;
			}
			Variant name = p->raw.get("name", Variant());
			Variant life = p->raw.get("life_id", (int64_t)0);
			players.push_back({ { p->worldid, p->objid }, { { (double)p->cx() / 256, (double)p->cy() / 256 }, py::truthy(name) ? (String)name : String("Player"),
																py::to_int(life) } });
		}
	}
	const PlayerRow *player(const std::optional<Key> &key) const {
		if (!key) {
			return nullptr;
		}
		for (auto &p : players) {
			if (p.first == *key) {
				return &p.second;
			}
		}
		return nullptr;
	}

	void start() {
		if (state != "waiting") {
			return;
		}
		state = "selecting";
		until = time + e("boss", "select_delay_s");
		emit("activated", dict({ { "id", (int64_t)4 } }));
	}

	double attack_gap(double seconds) const { return seconds / boss_attack_rate; }
	std::optional<std::array<double, 2>> target() const {
		const PlayerRow *p = player(selected);
		if (p == nullptr) {
			return std::nullopt;
		}
		return std::array<double, 2>{ p->center[0], p->center[1] };
	}

	bool select() {
		if (players.empty()) {
			return false;
		}
		std::vector<Key> keys;
		for (auto &p : players) {
			keys.push_back(p.first);
		}
		std::stable_sort(keys.begin(), keys.end(), [](const Key &a, const Key &b) { return key_repr(a) < key_repr(b); });
		selected = keys[(size_t)rng.choice_index((int64_t)keys.size())];
		const PlayerRow *p = player(selected);
		selected_life = p->life_id;
		emit("selected", dict({ { "player", arr({ selected->first, selected->second }) }, { "name", p->name }, { "life", selected_life } }));
		emit("props", dict({ { "id", (int64_t)4 }, { "values", dict({ { "INVULNERABLE", false } }) } }));
		state = "fighting";
		action = "idle";
		turrets->activate();
		until = time + attack_gap(e("boss", "first_attack_delay_s"));
		return true;
	}

	void abandon() {
		turrets->stop();
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			remove(oid, "INTERNAL");
		}
		pending.clear();
		rock_queue.clear();
		body_motion.reset();
		boss_pos[0] = 864.;
		boss_pos[1] = 576.;
		emit("body_move", dict({ { "pos", arr({ boss_pos[0], boss_pos[1] }) }, { "duration", .001 } }));
		emit("props", dict({ { "id", (int64_t)4 }, { "values", dict({ { "INVULNERABLE", true }, { "FACING", (int64_t)180 } }) } }));
		emit("selection_reset", dict({ { "player", selected ? Variant(arr({ selected->first, selected->second })) : Variant() } }));
		selected.reset();
		selected_life = Variant();
		state = "selecting";
		action = "idle";
		until = time + e("lifecycle", "reselect_delay_s");
	}

	Array add_damage(double value, int64_t objid, const Variant &event_id) {
		if (objid != 4 || state != "fighting" || !std::isfinite(value) || value <= 0) {
			return Array();
		}
		if (event_id.get_type() != Variant::NIL) {
			std::string k = py::utf8(py::to_str(event_id)) + (event_id.get_type() == Variant::STRING ? "#s" : "#n");
			if (seen_damage.count(k)) {
				return Array();
			}
			seen_damage.insert(k);
		}
		hp = std::max((int64_t)0, hp - (int64_t)value);
		emit("props", dict({ { "id", (int64_t)4 }, { "values", dict({ { "HITPOINTS", hp } }) } }));
		if (hp == 0) {
			die();
		}
		return drain();
	}

	void die() {
		if (state == "dying" || state == "done") {
			return;
		}
		state = "dying";
		until = time + e("boss", "death_s");
		turrets->stop();
		pending.clear();
		rock_queue.clear();
		body_motion.reset();
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			remove(oid, "INTERNAL");
		}
		emit("sound", dict({ { "id", (int64_t)4 }, { "name", "sc.patriarchdeath" } }));
		emit("remove", dict({ { "id", (int64_t)4 }, { "reason", "HITPOINTS" } }));
		emit("boss_dying");
		for (int64_t oid : { 14, 15 }) {
			Dictionary step = templates[String::num_int64(oid)];
			emit("actor_lerp", dict({ { "id", oid }, { "pos", arr({ scene["left"], num(step["ymp"]) / 256 }) }, { "duration", 2. } }));
		}
		emit("selection_reset", dict({ { "player", selected ? Variant(arr({ selected->first, selected->second })) : Variant() } }));
		selected.reset();
		selected_life = Variant();
	}

	Array native_destroy(int64_t objid, int64_t reason) {
		if (objid == 4 && reason == 2 && hp <= 0) {
			die();
		}
		PActor *a = actors.find(objid);
		if (a != nullptr && (a->kind == "rock" || a->kind == "bomb" || a->kind == "snake" || a->kind == "spirit") && reason >= 3 && reason <= 6) {
			const char *names[4] = { "SHIELD", "DAMAGES", "BLOCKED", "LIFETIME" };
			remove(objid, names[reason - 3]);
		}
		return drain();
	}

	Dictionary actor_dict(const PActor &a) {
		Dictionary d = dict({ { "id", a.id }, { "vid", a.vid }, { "pos", arr({ a.pos[0], a.pos[1] }) }, { "size", arr({ a.size[0], a.size[1] }) },
				{ "kind", a.kind }, { "vel", arr({ a.vel[0], a.vel[1] }) }, { "born", a.born }, { "until", a.until } });
		if (a.creator) {
			d["creator"] = *a.creator;
		}
		if (a.has_properties) {
			d["properties"] = a.properties;
		}
		return d;
	}

	PActor &spawn(const String &vid, double x, double y, const String &kind, double vx = 0., double vy = 0., double life = 12.) {
		int64_t oid = next_id;
		next_id += 1;
		PActor a;
		a.id = oid;
		a.vid = vid;
		a.kind = kind;
		a.pos[0] = x;
		a.pos[1] = y;
		a.size[0] = a.size[1] = kind == "incen" ? 16 : 32;
		a.vel[0] = vx;
		a.vel[1] = vy;
		a.born = time;
		a.until = time + life;
		return actors.set(oid, a);
	}
	void created(int64_t oid) { emit("create", dict({ { "actor", actor_dict(*actors.find(oid)) } })); }

	void remove(int64_t oid, const char *reason = "LIFETIME") {
		PActor a;
		if (actors.pop(oid, &a)) {
			if (a.kind == "rock" && String(reason) != "INTERNAL") {
				emit("world_sound", dict({ { "name", "sc.sliverx" }, { "pos", arr({ a.pos[0] + 16, a.pos[1] + 16 }) } }));
			}
			emit("remove", dict({ { "id", oid }, { "reason", reason } }));
		}
	}

	void animate(int64_t slot, double duration) { emit("anim", dict({ { "id", (int64_t)4 }, { "anim", slot }, { "duration", duration } })); }

	void body_move(double x, double y, double duration) {
		body_motion = Motion{ time, time + duration, { boss_pos[0], boss_pos[1] }, { x, y } };
		emit("body_move", dict({ { "pos", arr({ x, y }) }, { "duration", duration } }));
	}

	void choose_attack() {
		Dictionary weights = sub("boss")["weights"];
		std::vector<String> choices;
		Array wk = weights.keys();
		for (int64_t i = 0; i < wk.size(); i++) {
			if (num(weights[wk[i]]) > 0) {
				choices.push_back(wk[i]);
			}
		}
		if (choices.empty()) {
			return;
		}
		if (choices.size() > 1 && last_attack.get_type() == Variant::STRING) {
			auto f = std::find(choices.begin(), choices.end(), (String)last_attack);
			if (f != choices.end()) {
				choices.erase(f);
			}
		}
		std::vector<double> w;
		for (auto &c : choices) {
			w.push_back(num(weights[c]));
		}
		String kind = choices[(size_t)rng.choices_weighted(w, 1)[0]];
		begin_attack(kind);
	}

	void begin_attack(const String &kind) {
		if (state != "fighting") {
			return;
		}
		last_attack = kind;
		action = kind;
		volley = 0;
		pending.clear();
		emit("attack", dict({ { "attack", kind }, { "player", selected ? Variant(arr({ selected->first, selected->second })) : Variant() } }));
		if (kind == "charge") {
			animate(4, e("charge", "windup_s"));
			until = time + e("charge", "windup_s");
			action = "charge_ready";
		} else if (kind == "rocks") {
			animate(2, e("rocks", "rise_s"));
			rock_queue.clear();
			int64_t count = py::to_int(sub("rocks")["count"]);
			for (int64_t i = 0; i < count; i++) {
				double x = rng.uniform(768, 944), y = rng.uniform(432, 640);
				PActor &a = spawn("sc.rock", x, 704, "rock", 0., 0., e("rocks", "life_s"));
				a.phase = "rising";
				a.rise_from = 704.;
				a.rise_to = y;
				a.rise_end = time + e("rocks", "rise_s");
				int64_t id = a.id;
				Dictionary ad = actor_dict(a);
				ad["phase"] = "rising";
				ad["rise_from"] = 704.;
				ad["rise_to"] = y;
				ad["rise_end"] = a.rise_end;
				ad["target_velocity"] = arr({ 0., 0. });
				emit("create", dict({ { "actor", ad } }));
				emit("actor_lerp", dict({ { "id", id }, { "pos", arr({ x, y }) }, { "duration", e("rocks", "rise_s") } }));
				rock_queue.push_back(id);
			}
			until = time + e("rocks", "rise_s") + .62;
		} else if (kind == "acid") {
			body_move(864, e("acid", "hover_y"), e("acid", "rise_s"));
			action = "acid_rise";
			until = time + e("acid", "rise_s") / 2;
		} else if (kind == "snakes") {
			animate(6, e("snakes", "interval_s"));
			action = "snake_emit";
			until = time + e("snakes", "emit_s");
		}
	}

	void release_rock() {
		while (!rock_queue.empty()) {
			int64_t id = rock_queue.back();
			rock_queue.pop_back();
			PActor *a = actors.find(id);
			if (a == nullptr) {
				continue;
			}
			auto t = target();
			std::array<double, 2> tgt = t ? *t : std::array<double, 2>{ 100, 600 };
			double d[2] = { tgt[0] - (a->pos[0] + 16), tgt[1] - (a->pos[1] + 16) };
			double n = py::hypot(d[0], d[1]);
			if (!n) {
				n = 1;
			}
			a->phase = "released";
			a->vel[0] = a->vel[1] = 0.;
			double speed = e("rocks", "speed_px_s");
			a->target_velocity[0] = d[0] / n * speed;
			a->target_velocity[1] = d[1] / n * speed;
			animate(1, 1.056);
			emit("sound", dict({ { "id", (int64_t)4 }, { "name", "sc.patlob" } }));
			emit("rock_launch", dict({ { "id", id }, { "target", arr({ tgt[0], tgt[1] }) }, { "velocity", arr({ a->target_velocity[0], a->target_velocity[1] }) } }));
			break;
		}
		if (!rock_queue.empty()) {
			until = time + attack_gap(e("rocks", "release_interval_s"));
		} else {
			rest();
		}
	}

	void bomb() {
		double origin[2] = { boss_pos[0] + 4, boss_pos[1] + 36 };
		int64_t angle = rng.randint(py::to_int(sub("acid")["throw_angle_min_deg"]), py::to_int(sub("acid")["throw_angle_max_deg"]));
		double r = radians((double)angle);
		double speed = e("acid", "speed_px_s");
		double v[2] = { std::cos(r) * speed, std::sin(r) * speed };
		PActor &a = spawn("sc.bomb", origin[0], origin[1], "bomb", v[0], v[1], 6.);
		created(a.id);
		animate(5, .264);
		emit("sound", dict({ { "id", (int64_t)4 }, { "name", "sc.patdrop" } }));
		emit("bomb_throw", dict({ { "angle_deg", angle }, { "origin", arr({ origin[0], origin[1] }) }, { "velocity", arr({ v[0], v[1] }) } }));
		volley += 1;
		if (volley < py::to_int(sub("acid")["count"])) {
			until = time + attack_gap(e("acid", "interval_s"));
		} else {
			action = "acid_return";
			until = std::max(time, body_motion ? body_motion->end : time) + e("acid", "hold_s");
		}
	}

	void snake_segment(const double origin[2], const double vel[2]) {
		PActor &a = spawn("sc.bomb", origin[0], origin[1], "snake", vel[0], vel[1], e("snakes", "life_s"));
		a.has_properties = true;
		a.properties = dict({ { "movetrail", "sc.bomb" }, { "rotate", true }, { "blocktype", (int64_t)4 } });
		created(a.id);
	}

	void snakes() {
		double origin[2] = { boss_pos[0] - 8, boss_pos[1] + 37 };
		double shift = rng.uniform(-.12, .12);
		int64_t count = py::to_int(sub("snakes")["count"]), segments = py::to_int(sub("snakes")["segments"]);
		double speed = e("snakes", "speed_px_s");
		for (int64_t i = 0; i < count; i++) {
			double a = 2 * PI * (double)i / (double)count + shift;
			double v[2] = { std::cos(a) * speed, std::sin(a) * speed };
			snake_segment(origin, v);
			for (int64_t segment = 1; segment < segments; segment++) {
				pending.push_back({ time + (double)segment * e("snakes", "segment_interval_s"), { origin[0], origin[1] }, { v[0], v[1] } });
			}
		}
		emit("sound", dict({ { "id", (int64_t)4 }, { "name", "sc.patshoot" } }));
		emit("snake_volley", dict({ { "count", count } }));
		volley += 1;
		if (volley < py::to_int(sub("snakes")["volleys"])) {
			action = "snake_ready";
			until = time + std::max(0., attack_gap(e("snakes", "interval_s")) - e("snakes", "emit_s"));
		} else {
			rest();
		}
	}

	void splash(const double pos[2]) {
		int64_t count = py::to_int(sub("acid")["spread_count"]);
		std::optional<int64_t> first;
		for (int64_t i = 0; i < count; i++) {
			double angle = radians((double)i * e("acid", "spread_angle_step_deg"));
			double speed = e("acid", "spread_speed_px_s");
			PActor &a = spawn("sc.incen", pos[0], 704, "incen", std::cos(angle) * speed, std::sin(angle) * speed, e("acid", "spread_life_s"));
			a.grounded = false;
			a.next_motion = time + e("acid", "spread_update_s");
			Dictionary ad = actor_dict(a);
			ad["grounded"] = false;
			ad["next_motion"] = a.next_motion;
			emit("create", dict({ { "actor", ad } }));
			if (!first) {
				first = a.id;
			}
		}
		emit("sound", dict({ { "id", first ? Variant(*first) : Variant() }, { "name", "sc.bombx" } }));
		emit("acid_splash", dict({ { "pos", arr({ pos[0], pos[1] }) }, { "count", count } }));
	}

	void rest() {
		action = "idle";
		until = time + attack_gap(e("boss", "recovery_s"));
	}

	void transition() {
		if (action == "idle") {
			choose_attack();
		} else if (action == "charge_ready") {
			animate(7, .924);
			emit("sound", dict({ { "id", (int64_t)4 }, { "name", "sc.patcharge" } }));
			emit("props", dict({ { "id", (int64_t)4 }, { "values", dict({ { "FACING", (int64_t)180 } }) } }));
			body_move(e("charge", "left_x"), 576, e("charge", "travel_s"));
			action = "charge_left";
			until = time + e("charge", "travel_s");
		} else if (action == "charge_left") {
			animate(7, .924);
			emit("sound", dict({ { "id", (int64_t)4 }, { "name", "sc.patcharge" } }));
			emit("props", dict({ { "id", (int64_t)4 }, { "values", dict({ { "FACING", (int64_t)0 } }) } }));
			body_move(e("charge", "right_x"), 576, e("charge", "travel_s"));
			action = "charge_right";
			until = time + e("charge", "travel_s");
		} else if (action == "charge_right") {
			emit("props", dict({ { "id", (int64_t)4 }, { "values", dict({ { "FACING", (int64_t)180 } }) } }));
			rest();
		} else if (action == "rocks") {
			release_rock();
		} else if (action == "acid_rise") {
			action = "acid_drop";
			bomb();
		} else if (action == "acid_drop") {
			bomb();
		} else if (action == "acid_return") {
			body_move(864, 576, e("acid", "rise_s"));
			action = "acid_land";
			until = time + e("acid", "rise_s");
		} else if (action == "acid_land") {
			rest();
		} else if (action == "snake_ready") {
			animate(6, e("snakes", "interval_s"));
			action = "snake_emit";
			until = time + e("snakes", "emit_s");
		} else if (action == "snake_emit") {
			snakes();
		}
	}

	void advance_actors(double dt) {
		std::vector<std::array<double, 4>> boxes = solids;
		boxes.push_back({ 32, 224, 960, 32 });
		for (int64_t id : std::vector<int64_t>(actors.order)) {
			PActor *a = actors.find(id);
			if (a == nullptr) {
				continue;
			}
			if (time >= a->until) {
				remove(id);
				continue;
			}
			double old[2] = { a->pos[0], a->pos[1] };
			if (a->kind == "rock") {
				if (a->phase == "rising") {
					double f = std::min(1., (time - a->born) / (a->rise_end - a->born));
					a->pos[1] = a->rise_from + (a->rise_to - a->rise_from) * f;
					if (f >= 1) {
						a->phase = "waiting";
					}
					continue;
				}
				if (a->phase == "waiting") {
					continue;
				}
				double n = py::hypot(a->target_velocity[0], a->target_velocity[1]);
				if (!n) {
					n = 1;
				}
				for (int j = 0; j < 2; j++) {
					double delta = a->target_velocity[j] - a->vel[j];
					double limit = std::fabs(a->target_velocity[j]) / n * e("rocks", "acceleration_px_s2") * dt;
					a->vel[j] += std::max(-limit, std::min(limit, delta));
				}
			} else if (a->kind == "incen") {
				if (a->grounded) {
					continue;
				}
				if (time + 1e-9 < a->next_motion) {
					continue;
				}
				double step = e("acid", "spread_update_s"), g = e("acid", "spread_gravity_px_s2");
				a->pos[0] = old[0] + a->vel[0] * step;
				a->pos[1] = old[1] + a->vel[1] * step + .5 * g * step * step;
				a->vel[1] += g * step;
				a->next_motion += step;
				a->pos[0] = std::max(32., std::min(976., a->pos[0]));
				if (a->pos[1] >= 720) {
					a->pos[1] = 720;
					a->vel[0] = a->vel[1] = 0.;
					a->grounded = true;
					emit("props", dict({ { "id", id }, { "values", dict({ { "POSE", (int64_t)4 } }) } }));
				}
				emit("move", dict({ { "id", id }, { "pos", arr({ a->pos[0], a->pos[1] }) } }));
				continue;
			}
			double delta[2] = { a->vel[0] * dt, a->vel[1] * dt };
			std::optional<std::pair<double, size_t>> best;
			for (size_t b = 0; b < boxes.size(); b++) {
				auto hit = sweep(old, delta, boxes[b], a->size);
				if (hit && (!best || *hit < best->first)) {
					best = std::make_pair(*hit, b);
				}
			}
			if (best) {
				a->pos[0] = old[0] + delta[0] * best->first;
				a->pos[1] = old[1] + delta[1] * best->first;
				if (a->kind == "bomb" && delta[1] > 0 && boxes[best->second][1] == 736) {
					double p[2] = { a->pos[0], a->pos[1] };
					splash(p);
				}
				remove(id, "BLOCKED");
				continue;
			}
			a->pos[0] = old[0] + delta[0];
			a->pos[1] = old[1] + delta[1];
		}
	}

	Array step(double dt) {
		if (state == "waiting") {
			return drain();
		}
		remainder += dt;
		while (remainder + 1e-10 >= STEP) {
			remainder -= STEP;
			time += STEP;
			if (state == "fighting") {
				const PlayerRow *p = player(selected);
				if (p == nullptr || !py::eq(p->life_id, selected_life)) {
					abandon();
				}
			}
			if (body_motion) {
				Motion &m = *body_motion;
				double f = std::min(1., (time - m.start) / (m.end - m.start));
				boss_pos[0] = m.origin[0] + (m.dest[0] - m.origin[0]) * f;
				boss_pos[1] = m.origin[1] + (m.dest[1] - m.origin[1]) * f;
				if (f >= 1) {
					body_motion.reset();
				}
			}
			if (time + 1e-9 >= until) {
				if (state == "selecting") {
					if (!select()) {
						until = time + .1;
					}
				} else if (state == "fighting") {
					transition();
				} else if (state == "dying") {
					state = "done";
					emit("victory");
				}
			}
			std::vector<Pending> due, keep;
			for (auto &p : pending) {
				(p.at <= time + 1e-9 ? due : keep).push_back(p);
			}
			pending = keep;
			for (auto &p : due) {
				snake_segment(p.pos, p.vel);
			}
			turrets->step(STEP);
			advance_actors(STEP);
		}
		return drain();
	}

	Dictionary status() {
		return dict({ { "state", state }, { "action", action }, { "time", time }, { "hp", hp },
				{ "selected", selected ? Variant(arr({ selected->first, selected->second })) : Variant() }, { "selected_life", selected_life },
				{ "body", arr({ boss_pos[0], boss_pos[1] }) }, { "actors", (int64_t)actors.size() }, { "turrets", turrets->status() } });
	}
};

Turrets::Turrets(Controller *h) : host(h) {
	rules = h->entities["turrets"];
	rate = h->turret_attack_rate;
	Array mounts = rules["mounts"];
	for (int64_t i = 0; i < mounts.size(); i++) {
		Dictionary m = mounts[i];
		Row r;
		r.mount = m;
		r.id = py::to_int(m["id"]);
		r.side = m["side"];
		r.x = num(m["x"]);
		r.y = num(m["y"]);
		r.angle = num(m["facing"]);
		rows.push_back(r);
	}
}
void Turrets::activate() {
	active = true;
	Array order = rules["fire_order"];
	for (int64_t i = 0; i < order.size(); i++) {
		Row *t = row(py::to_int(order[i]));
		t->next = host->time + num(rules["first_delay_s"]) / rate + (double)i * (num(rules["stagger_s"]) / rate);
		t->remaining = 0;
		t->has_pending = false;
		t->next_cycle = INF;
	}
}
void Turrets::step(double dt) {
	auto target = host->target();
	if (!active || host->state != "fighting" || !target) {
		return;
	}
	for (auto &t : rows) {
		if (t.has_pending) {
			if (host->time + 1e-9 >= t.pending_at) {
				fire(t, t.pending_angle);
				t.has_pending = false;
			}
			continue;
		}
		double dx = (*target)[0] - (t.x + 32), dy = (*target)[1] - (t.y + 32);
		if (dx * (t.side == "left" ? 1 : -1) <= 0) {
			continue;
		}
		double desired = py::mod(degrees(std::atan2(dy, dx)), 360.);
		double delta = py::mod(desired - t.angle + 180, 360.) - 180;
		double turn = num(rules["turn_deg_s"]) * dt;
		t.angle = py::mod(t.angle + std::max(-turn, std::min(turn, delta)), 360.);
		if (host->time >= t.next_sync && std::fabs(delta) > 1) {
			host->emit("props", dict({ { "id", t.id }, { "values", dict({ { "FACING", py::mod(py::round(t.angle), (int64_t)360) } }) } }));
			t.next_sync = host->time + .1;
		}
		if (host->time + 1e-9 < t.next || std::fabs(delta) > 5) {
			continue;
		}
		if (!t.remaining) {
			t.remaining = py::to_int(rules["burst_count"]);
			t.next_cycle = host->time + num(rules["cycle_s"]) / rate;
		}
		t.remaining -= 1;
		t.has_pending = true;
		t.pending_at = host->time + num(rules["windup_s"]);
		t.pending_angle = t.angle;
		t.next = t.remaining ? host->time + num(rules["shot_interval_s"]) / rate : t.next_cycle;
		host->emit("props", dict({ { "id", t.id }, { "values", dict({ { "FACING", py::mod(py::round(t.angle), (int64_t)360) } }) } }));
		host->emit("anim", dict({ { "id", t.id }, { "anim", (int64_t)0 }, { "duration", rules["animation_s"] } }));
		host->emit("sound", dict({ { "id", t.id }, { "name", "sc.cturret1" } }));
		host->emit("turret_warning", dict({ { "id", t.id }, { "angle", t.angle }, { "target", arr({ (*target)[0], (*target)[1] }) } }));
	}
}
void Turrets::fire(Row &t, double angle) {
	int64_t spirits = 0;
	for (int64_t id : host->actors.order) {
		spirits += host->actors.find(id)->kind == "spirit";
	}
	if (spirits >= py::to_int(rules["cap"])) {
		return;
	}
	double direction[2] = { std::cos(radians(angle)), std::sin(radians(angle)) };
	double origin[2] = { t.x + 32, t.y + 32 };
	double muzzle = num(rules["muzzle_px"]), speed = num(rules["speed_px_s"]);
	double pos[2] = { origin[0] + direction[0] * muzzle - 16, origin[1] + direction[1] * muzzle - 16 };
	PActor &a = host->spawn("sc.spirit", pos[0], pos[1], "spirit", direction[0] * speed, direction[1] * speed, num(rules["life_s"]));
	a.creator = t.id;
	a.has_properties = true;
	a.properties = dict({ { "damage", rules["damage"] }, { "facing", py::mod(py::round(angle), (int64_t)360) } });
	int64_t id = a.id;
	host->created(id);
	host->emit("sound", dict({ { "id", id }, { "name", "sc.tbullet" } }));
	host->emit("turret_shot", dict({ { "id", t.id }, { "projectile", id }, { "angle", angle }, { "damage", rules["damage"] } }));
}

// session.py PatriarchLiveSession
class Session : public Encounter {
public:
	Transport *server;
	Bridge *bridge;
	std::shared_ptr<Layouts> layouts;
	DeltaBatch batch;
	Dictionary dynamic_templates;
	int64_t seed;
	std::unique_ptr<Controller> controller;
	String phase = "waiting";
	double room_time = 0.;
	bool bootstrapped = false;
	std::set<int64_t> retired, created;
	int64_t frames = 0, native_damage = 0;
	double max_tick_ms = 0., wire_ms = 0., frame_start = 0.;
	int64_t sent_ms = 0;
	std::vector<double> tick_costs;

	Session(Transport *p_server, Bridge *p_bridge, int64_t p_seed) : server(p_server), bridge(p_bridge), layouts(p_server->layouts), batch(p_server->layouts, 1), seed(p_seed) {}

	DeltaBatch *delta_batch() override { return &batch; }
	void set_bridge(Bridge *p) override { bridge = p; }
	bool done() const override { return phase == "done" && controller->state == "done"; }
	void commands(Array &out) override {
		Variant player;
		if (controller->selected) {
			player = controller->selected->second;
		}
		out.push_back(dict({ { "kind", "patriarch_platform" }, { "id", (int64_t)18 }, { "open", controller->state == "dying" || controller->state == "done" },
				{ "player", player } }));
	}

	Dictionary props(const String &vid) { return py::deepcopy(dynamic_templates.get(vid, Dictionary())); }

	// run_generation.runtime_terrain_ids: the controller's attributes and pack.scene
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		Dictionary scene = controller->scene;
		Array keys = scene.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (keys[i] == Variant("inventory")) {
				continue;
			}
			String key = keys[i];
			Variant value = scene[keys[i]];
			if (key.ends_with("_id") && value.get_type() == Variant::INT && terrain.count((int64_t)value)) {
				out.insert((int64_t)value);
			}
			terrain_visit(value, terrain, out);
		}
		Array lists;
		Dictionary actor_keys;
		for (int64_t id : controller->actors.order) {
			actor_keys[id] = true;
		}
		lists.push_back(actor_keys);
		Array queue;
		for (int64_t id : controller->rock_queue) {
			queue.push_back(id);
		}
		lists.push_back(queue);
		if (controller->selected) {
			lists.push_back(arr({ controller->selected->first, controller->selected->second }));
		}
		terrain_visit(lists, terrain, out);
	}

	void apply(const Dictionary &ev) {
		String kind = ev["kind"];
		Variant oidv = ev.get("id", Variant());
		int64_t oid = oidv.get_type() == Variant::NIL ? 0 : py::to_int(oidv);
		int64_t off = std::max((int64_t)0, py::round((num(ev["at"]) - frame_start) * 1000));
		if (kind == "props") {
			batch.props(oid, ev["values"], off);
		} else if (kind == "anim") {
			batch.animprops(oid, py::to_int(ev["anim"]), py::round(num(ev["duration"]) * 1000), false, off);
		} else if (kind == "sound") {
			batch.sound(oid, ev["name"], off);
		} else if (kind == "world_sound") {
			Array pos = ev["pos"];
			batch.general.push_back(dict({ { "offset_", off },
					{ "playsound_", dict({ { "soundname_", ev["name"] }, { "wx_", py::round(num(pos[0])) }, { "wy_", py::round(num(pos[1])) } }) } }));
		} else if (kind == "body_move" || kind == "actor_lerp") {
			Array pos = ev["pos"];
			batch.modify(kind == "body_move" ? 4 : oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
					dict({ { "to_", dict({ { "xmp_", py::round(num(pos[0]) * 256) }, { "ymp_", py::round(num(pos[1]) * 256) },
											{ "dt_", std::max((int64_t)1, py::round(num(ev["duration"]) * 1000)) } }) } }),
					off);
		} else if (kind == "move") {
			Array pos = ev["pos"];
			batch.move_to(oid, py::round(num(pos[0]) * 256), py::round(num(pos[1]) * 256), (int64_t)50, off);
		} else if (kind == "create") {
			Dictionary a = ev["actor"];
			Dictionary p = props(a["vid"]);
			Dictionary extra = a.get("properties", Dictionary());
			Array ek = extra.keys();
			for (int64_t i = 0; i < ek.size(); i++) {
				p[ek[i]] = extra[ek[i]];
			}
			Array pos = a["pos"];
			p["xmp"] = py::round(num(pos[0]) * 256);
			p["ymp"] = py::round(num(pos[1]) * 256);
			String k = a["kind"];
			if (k == "bomb" || k == "snake" || k == "spirit") {
				Array vel = a["vel"];
				p["move"] = dict({ { "vel", dict({ { "xvel", py::round(num(vel[0]) * 65536 / 1000) }, { "yvel", py::round(num(vel[1]) * 65536 / 1000) } }) } });
			}
			p.erase("lifetime");
			std::string err;
			int64_t id = py::to_int(a["id"]);
			batch.create(id, gen::normalize(*layouts, "Properties", p, &err), py::to_int(a.get("creator", (int64_t)4)), off);
			created.insert(id);
		} else if (kind == "rock_launch") {
			Array v = ev["velocity"];
			double vx = num(v[0]), vy = num(v[1]);
			double n = py::hypot(vx, vy);
			if (!n) {
				n = 1;
			}
			double acc = num(((Dictionary)controller->entities["rocks"])["acceleration_px_s2"]);
			int64_t accel[2] = { py::round(vx / n * acc * 65536 / 1e6), py::round(vy / n * acc * 65536 / 1e6) };
			int64_t cap[2] = { py::round(std::fabs(vx) * 65536 / 1000), py::round(std::fabs(vy) * 65536 / 1000) };
			batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
					dict({ { "vel_", dict({ { "xvel_", (int64_t)0 }, { "yvel_", (int64_t)0 }, { "xaccel_", accel[0] }, { "yaccel_", accel[1] },
											 { "minxvel_", -cap[0] }, { "maxxvel_", cap[0] }, { "minyvel_", -cap[1] }, { "maxyvel_", cap[1] } }) } }),
					off);
		} else if (kind == "remove") {
			if (retired.count(oid)) {
				return;
			}
			retired.insert(oid);
			batch.destroy(oid, 1, ev.get("reason", "INTERNAL"), off);
			created.erase(oid);
		} else if (kind == "selected") {
			server->send_chat("Patriarch", String(ev["name"]) + ", face me!");
		} else if (kind == "victory") {
			phase = "done";
			batch.props(17, dict({ { "VID", "sc.coredoor" }, { "INTERACT", (int64_t)255 } }), off);
			batch.props(12, dict({ { "VID", "sc.door" }, { "INTERACT", (int64_t)255 } }), off);
		}
	}
	void apply_all(const Array &events) {
		for (int64_t i = 0; i < events.size(); i++) {
			apply(events[i]);
		}
	}

	void feedback(const Dictionary &e) {
		if (e.has("ownerid") && (py::truthy(e["ownerid"]) ? py::to_int(e["ownerid"]) : 0) != 1) {
			return;
		}
		Variant v = e.get("victim", Variant());
		int64_t oid = py::truthy(v) ? py::to_int(v) : 0;
		if (retired.count(oid)) {
			return;
		}
		Variant kind = e.get("kind", Variant());
		if (kind == Variant("damage")) {
			Variant val = e.get("value", Variant());
			int64_t value = py::truthy(val) ? py::to_int(val) : 0;
			if (value <= 0) {
				return;
			}
			native_damage += 1;
			apply_all(controller->add_damage((double)value, oid, e.get("event_id", Variant())));
		} else if (kind == Variant("destroy")) {
			Variant r = e.get("reason", Variant());
			apply_all(controller->native_destroy(oid, py::truthy(r) ? py::to_int(r) : 0));
		}
	}

	void step(double dt) override {
		uint64_t began = Time::get_singleton()->get_ticks_usec();
		frame_start = controller->time;
		std::vector<const PlayerState *> live;
		for (int64_t key : bridge->players.order) {
			const PlayerState *p = bridge->players.find(key);
			if (p->alive) {
				live.push_back(p);
			}
		}
		controller->set_players(live);
		if (!bootstrapped && !controller->players.empty()) {
			bootstrapped = true;
			controller->start();
			phase = "fighting";
		}
		Array events = bridge->poll_events();
		for (int64_t i = 0; i < events.size(); i++) {
			if (events[i].get_type() == Variant::DICTIONARY) {
				feedback(events[i]);
			}
		}
		apply_all(controller->step(dt));
		room_time = controller->time;
		wire_ms += dt * 1000;
		int64_t ms = py::round(wire_ms);
		batch.dt = ms - sent_ms;
		sent_ms = ms;
		std::string err;
		server->send_delta(batch.encode(&err));
		batch.clear();
		frames += 1;
		double cost = (double)(Time::get_singleton()->get_ticks_usec() - began) / 1000.;
		max_tick_ms = std::max(max_tick_ms, cost);
		tick_costs.push_back(cost);
		if (tick_costs.size() > 12000) {
			tick_costs.erase(tick_costs.begin(), tick_costs.end() - 6000);
		}
	}

	Dictionary status() override {
		std::vector<double> costs = tick_costs;
		std::sort(costs.begin(), costs.end());
		int64_t over = 0;
		for (double c : costs) {
			over += c > 1000. / 60;
		}
		Variant p99 = costs.empty() ? Variant((int64_t)0) : Variant(costs[std::min(costs.size() - 1, (size_t)((double)costs.size() * .99))]);
		return dict({ { "map", "sc_patriarch" }, { "phase", phase }, { "seed", seed }, { "time", room_time }, { "controller", controller->status() },
				{ "frames", frames }, { "native_damage", native_damage }, { "max_tick_ms", max_tick_ms }, { "p99_tick_ms", p99 }, { "over_budget", over } });
	}
};

} // namespace

std::unique_ptr<Runtime> patriarch_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates, RoomInstance *instance,
		std::string *error) {
	const std::string root = "maps/sc_patriarch/";
	Dictionary entities = py::deepcopy(archive.json(root + "entities.json"));
	Dictionary scene = py::deepcopy(archive.json(root + "scene.json"));
	Dictionary own = archive.json(root + "dynamic-templates.json");
	Dictionary objects = py::deepcopy(instance->recipe["objects"]);
	Dictionary templates;
	std::vector<std::array<double, 4>> solids;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		templates[py::to_str(keys[i])] = p;
		if (py::eq(p.get("terraintype", Variant()), (int64_t)1) && p.get("vid", Variant()) == Variant("sc.wall")) {
			solids.push_back({ num(p.get("xmp", (int64_t)0)) / 256, num(p.get("ymp", (int64_t)0)) / 256, num(p.get("wmp", (int64_t)0)) / 256,
					num(p.get("hmp", (int64_t)0)) / 256 });
		}
	}
	scene["spawn_id"] = ((Dictionary)instance->recipe["metadata"])["spawn_marker_id"];
	auto session = std::make_unique<Session>(server, bridge, instance->seed);
	session->dynamic_templates = merged_templates(level_templates, own);
	session->controller = std::make_unique<Controller>(entities, scene, templates, solids, instance->seed);
	return session;
}

} // namespace sc
} // namespace fullrun
