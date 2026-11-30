// The Star Cathedral's boss in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_boss (sc_reference.zip) controller.py ScBossController
// and session.py ScBossLiveSession, bound to the run's room as
// sc_run/encounters.py binds it. difficulty.py is the identity in a normal
// fight (the pack's entities carry no 'difficulty'): actor_profile returns its
// profile and every rate is one. The Elite fight (esc_run's boss room:
// boss_session's `elite`) is r4's sc_boss_elite: its scene.py load_rules /
// initial_props and difficulty.py's rates, applied here and in
// fullrun_sc_boss_course.cpp (nova_payload); hit points and hits come x1.5 /
// x1.25 from the run's elite archive already (fullrun_sc.cpp elite_stats).

#include "fullrun_boss_guard.h"
#include "fullrun_sc_boss_course.h"
#include "fullrun_sc_encounters.h"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <queue>
#include <set>
#include <tuple>

namespace fullrun {
namespace sc {

namespace {

using namespace boss;
constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double PI = 3.141592653589793;
constexpr double MP_PER_WIRE_VELOCITY_SECOND = 1000. / 256.;

Variant pget(const Dictionary &d, const char *k, const Variant &f = Variant()) { return d.has(k) ? d[k] : f; }
bool nil(const Variant &v) { return v.get_type() == Variant::NIL; }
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
Dictionary sub(const Dictionary &d, const char *k) {
	Variant v = pget(d, k);
	return v.get_type() == Variant::DICTIONARY ? (Dictionary)v : Dictionary();
}
Array list(const Variant &v) { return v.get_type() == Variant::ARRAY ? (Array)v : Array(); }
double pnum(const Dictionary &d, const char *k, double f = 0) {
	Variant v = pget(d, k);
	return nil(v) ? f : num(v);
}
double dist(Pt a, Pt b) { return py::hypot(a[0] - b[0], a[1] - b[1]); }
bool is_hp_death(const Variant &reason) { return py::eq(reason, (int64_t)2) || reason == Variant("HITPOINTS") || reason == Variant("DESTROYREASON_HITPOINTS"); }
bool reason_in(const Variant &reason, std::initializer_list<int64_t> ints, std::initializer_list<const char *> names) {
	if (reason.get_type() == Variant::INT) {
		for (int64_t i : ints) {
			if ((int64_t)reason == i) {
				return true;
			}
		}
	}
	for (auto *n : names) {
		if (reason == Variant(n)) {
			return true;
		}
	}
	return false;
}

// controller.py ScBossController
class BossController {
public:
	Dictionary rules;
	double time = 0.;
	String state = "intro";
	int64_t stage = 0;
	double stage_started = 0.;
	Variant hp;
	double damage = 0., stage_damage = 0.;
	int64_t squid_count = 0;
	double next_wave;
	int64_t wave_count = 0;
	Array pending;

	explicit BossController(const Dictionary &p_rules) : rules(p_rules) { next_wave = pnum(rules, "first_wave_s", 0.); }

	Dictionary rule() const { return ((Array)rules["stages"])[std::max((int64_t)0, stage - 1)]; }
	bool ready() const {
		return state == "fighting" && !nil(hp) && num(hp) == 0 && time >= stage_started + num(rule()["duration_s"]) - 1e-9;
	}
	void emit(const char *kind, Dictionary values = Dictionary()) {
		values["kind"] = kind;
		values["at"] = time;
		pending.push_back(values);
	}
	void start_stage(int64_t s) {
		stage = s;
		state = "fighting";
		stage_started = time;
		hp = num(rule()["hp"]);
		stage_damage = 0.;
		next_wave = std::min(next_wave, time + num(rule()["wave_period_s"]));
		emit("stage_start", dict({ { "stage", s }, { "hp", (int64_t)num(hp) } }));
	}
	void add_damage(double value, int64_t objid) {
		if (state != "fighting" || objid != 6) {
			return;
		}
		if (!std::isfinite(value) || value <= 0) {
			return;
		}
		damage += value;
		if (ready()) {
			if (stage == ((Array)rules["stages"]).size()) {
				state = "done";
				emit("boss_destroy");
			} else {
				start_stage(stage + 1);
			}
			return;
		}
		stage_damage += value;
		hp = std::max(0., num(hp) - value);
		emit("boss_damage", dict({ { "stage", stage }, { "hp", (int64_t)num(hp) } }));
	}
	Array step(double dt) {
		double end = time + dt;
		while (state != "done") {
			double deadline = state == "intro" ? num(rules["intro_s"]) : INF;
			double when = std::min(deadline, next_wave);
			if (when > end + 1e-9) {
				break;
			}
			time = when;
			if (deadline <= when + 1e-9) {
				start_stage(1);
			}
			if (next_wave <= when + 1e-9) {
				int64_t cap = py::to_int(rule()["squid_cap"]);
				bool allowed = squid_count + 2 <= cap && !(stage == 5 && squid_count >= (int64_t)pnum(rules, "stage5_squid_limit", 8.));
				if (allowed) {
					squid_count += 2;
					wave_count += 1;
					emit("summon_pair", dict({ { "stage", stage } }));
				}
				double period = state == "fighting" ? num(rule()["wave_period_s"]) : pnum(rules, "intro_wave_period_s", 6.);
				next_wave = when + period;
			}
		}
		time = end;
		Array result = pending;
		pending = Array();
		return result;
	}
	Dictionary status() const {
		return dict({ { "map", "sc_boss" }, { "state", state }, { "time", round_to(time, 3) }, { "stage", stage }, { "hp", hp }, { "ready_for_next_hit", ready() },
				{ "stage_age_s", round_to(time - stage_started, 3) }, { "damage", damage }, { "stage_damage", stage_damage }, { "squid_count", squid_count },
				{ "waves", wave_count } });
	}
};

struct Row {
	int64_t objid;
	String vid;
	double born;
	Dictionary props;
	NativeMotion motion{ 0, 0 };
	Variant hp;
	Dictionary d; // the row's other Python keys (expiry, bounds, charging, ...)
	bool has(const char *k) const { return d.has(k); }
	Variant get(const char *k, const Variant &f = Variant()) const { return d.has(k) ? d[k] : f; }
	double expiry() const { return d.has("expiry") ? num(d["expiry"]) : INF; }
	Pt pos(double at) const {
		Vec2d p = motion.position(at);
		return { p.x, p.y };
	}
};

struct Squid {
	int64_t objid;
	double x, y, home_x, home_y, born, active_at, move_at;
	bool active = false;
	int64_t hp;
	double next_shoot, phase;
	NativeMotion motion{ 0, 0 };
	double wmp = 24576., hmp = 24576., vx = 0., vy = 0.;
	Dictionary gait, leg;
	bool has_gait = false;
	Variant last_blocked;
	double next_position_sync = -INF;
};

struct Item {
	double at;
	int64_t seq;
	std::string kind;
	Array args;
	Variant course;
	bool operator>(const Item &o) const { return at > o.at || (at == o.at && seq > o.seq); }
};

const std::set<std::string> UNLIMITED_SHOTS = { "scboss.sshot", "scboss.dshot", "scboss.rshot", "scboss.plinkos" };
const std::set<std::string> BLOCKED_SHOTS = { "scboss.dshot", "scboss.sshot" };
bool in(const std::set<std::string> &s, const String &v) { return s.count(py::utf8(v)) > 0; }

class Session : public Encounter, public CourseHost {
public:
	Transport *server;
	Bridge *bridge;
	std::shared_ptr<Layouts> layouts;
	DeltaBatch batch;
	Pack pk;
	int64_t seed;
	PyRandom rng;
	std::unique_ptr<SupplyDrops> supplies;
	std::string error;
	String phase = "waiting";
	double room_time = 0.;
	std::unique_ptr<BossController> controller;
	bool has_player = false;
	PlayerState player_copy;
	std::vector<const PlayerState *> players;
	OrderedMap<int64_t, Row> actors, platforms;
	OrderedMap<int64_t, Squid> squids;
	std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
	int64_t sequence_ = 0, next_objid = 1000;
	double wire_ms = 0.;
	int64_t sent_ms = 0;
	int64_t head_id = 6;
	NativeMotion head{ 0, 0 };
	double next_head = 0.;
	Variant course_index;
	double course_age = 0.;
	int64_t generation = 0;
	String platform_state = "initial";
	Array fine_loop_specs;
	bool has_fine_loop_specs = false;
	String flow_role = "intro", current_mode = "normal";
	bool second_rise_complete = false;
	double final_unlock_at = INF, active_platform_window_end = INF;
	int64_t formation_epoch = 0;
	double platform_transition_until = 0.;
	int64_t course_serial = 0;
	std::optional<double> next_bombs;
	double final_started = -INF; // when stage 5 began (lock_final)
	// The game's own run (Pack::game): the head publishes the current stage's
	// remaining HP, so a client shows a real figure. Transcript replays keep
	// the source's `1 - damage`, which goes negative.
	bool live_hp = false;
	// The same flag drives two more game-run corrections (transcript replays
	// keep the source): the squids' wander (wander_heading) and the body's
	// `swing` before the ledge splits. Its own generator, so the course and
	// summon draws stay the source's for a given seed.
	PyRandom wander_rng;
	bool body_swung = false;
	std::vector<int64_t> final_portal_ids;
	std::optional<double> final_portal_offset;
	Variant prepared_course;
	std::optional<double> done_at;
	// Game runs: the boss's death plays out before its objects go (boss_destroy).
	std::optional<double> dying_until;
	// /scboss, an admin's test tool (retail_game.gd; USER-REQUESTED 2026-11-10:
	// "just make tools", to test late joiners on each platform stage): the
	// target the step's feedback carried, applied around this step's
	// scene_step (admin_skip_platforms, admin_skip_stage).
	String skip_request;
	int64_t pending_births = 0;
	bool initial_scream = false;
	std::vector<double> second_shatters;
	size_t second_index = 0;
	double course_end = 0.;
	double course_duration = 20.;
	Dictionary course_plan;
	OrderedMap<int64_t, double> next_eye_shot;
	double eye_shot_period;
	OrderedMap<int64_t, int64_t> charge_shots;
	int64_t frames = 0;
	// _platform_surfaces' cache
	bool surface_cache_valid = false;
	std::tuple<double, size_t, int64_t, double> surface_key;
	std::vector<Surface> surface_rows;
	double fragment_width = -1, fragment_height = -1;

	Session(Transport *p_server, Bridge *p_bridge, int64_t p_seed) :
			server(p_server), bridge(p_bridge), layouts(p_server->layouts), batch(p_server->layouts, 1), seed(p_seed), rng(p_seed) {}

	DeltaBatch *delta_batch() override { return &batch; }
	void set_bridge(Bridge *p) override { bridge = p; }
	bool done() const override { return phase == "done" && controller && controller->state == "done" && !dying_until; }

	Dictionary tmpl(const char *id) const { return pk.templates[id]; }
	Dictionary entities() const { return pk.entities; }
	Dictionary programs() const { return pk.programs; }
	// The Elite fight (r4's sc_boss_elite; USER-REQUESTED 2026-11-11 via the
	// main session: ESC's boss "SC behaviour, Elite numbers", the kernel's own
	// fight with r4's Elite rules rather than Godot's older arena): set by
	// boss_session, with pk.entities' `difficulty` (maps/sc_boss_elite).
	bool elite = false;
	double mod(const char *key) const {
		Dictionary d = sub(pk.entities, "difficulty");
		return d.has(key) ? num(d[key]) : 1.;
	}
	// the user's Elite squid count (boss_session): 25% more than the normal fight's
	static constexpr double ELITE_SQUID_COUNT_SCALE = 1.25;
	// difficulty.scaled_int: integer halves round up
	static int64_t scaled_int(double value, double factor) { return (int64_t)std::floor(value * factor + .5); }
	double projectile_speed() const { return elite ? mod("projectile_speed") : 1.; }
	// USER-REQUESTED 2026-11-18: "make novas in sc 2x more likely, and 4x more
	// likely in esc". The nova's weight in each stop's slot_mix is doubled
	// (quadrupled in Elite) against the other shapes there; a stop with no nova
	// payload (the opening right) still never rolls one.
	static constexpr double NOVA_ODDS = 2., ELITE_NOVA_ODDS = 4.;
	double nova_odds() const { return elite ? ELITE_NOVA_ODDS : NOVA_ODDS; }

	// difficulty.actor_profile, Elite only: a projectile's clock and laws run
	// projectile_speed times as fast (a bomb's clock keeps its pace, its laws
	// do not; an rshot keeps its hold before the recall), and a command's
	// damage and hit points scale. Its props' own are the elite archive's.
	Dictionary elite_profile(const Dictionary &profile, bool platform) {
		static const std::set<std::string> PROJECTILES = { "scboss.sshot", "scboss.dshot", "scboss.rshot", "scboss.gshot", "scboss.plinkos",
			"scboss.bomb", "scboss.bits" };
		if (platform) {
			return profile;
		}
		Dictionary result = py::deepcopy(profile);
		String vid = result["vid"];
		bool projectile = PROJECTILES.count(py::utf8(vid)) > 0;
		double speed = projectile ? projectile_speed() : 1.;
		double time_scale = vid != String("scboss.bomb") ? speed : 1.;
		Array commands = list(pget(result, "commands"));
		double recall = -1., outbound = 0., saved = 0.;
		if (vid == String("scboss.rshot")) {
			for (int64_t i = 0; i < commands.size(); i++) {
				Dictionary m = sub(commands[i], "modifyprops");
				if (py::to_int(pget(m, "property", (int64_t)-1)) == 41 && py::truthy(pget(sub(m, "decoded"), "to"))) {
					recall = num(((Dictionary)commands[i])["t"]);
				}
			}
			if (recall >= 0.) {
				for (int64_t i = 0; i < commands.size(); i++) {
					Dictionary c = commands[i];
					if (num(c["t"]) < recall && !nil(pget(c, "movetoxmp"))) {
						outbound = std::max(outbound, num(c["t"]));
					}
				}
				saved = outbound * (1. - 1. / speed);
			}
		}
		auto motion_time = [&](double t) {
			if (recall >= 0.) {
				if (t <= outbound) {
					return t / speed;
				}
				if (t <= recall) {
					return t - saved;
				}
				return recall - saved + (t - recall) / speed;
			}
			return t / time_scale;
		};
		Dictionary props = result["props"];
		if (projectile && py::truthy(pget(props, "move"))) {
			props["move"] = scale_move(props["move"], speed);
		}
		for (int64_t i = 0; i < commands.size(); i++) {
			Dictionary c = commands[i];
			c["t"] = motion_time(num(c["t"]));
			if (py::truthy(pget(c, "movetodt"))) {
				c["movetodt"] = std::max((int64_t)1, scaled_int(num(c["movetodt"]), 1. / speed));
			}
			Dictionary m = sub(c, "modifyprops");
			if (m.is_empty()) {
				continue;
			}
			int64_t prop = py::to_int(pget(m, "property", (int64_t)-1));
			if (prop == 41 && projectile && py::truthy(pget(m, "decoded"))) {
				m["decoded"] = scale_move(m["decoded"], speed);
			}
			double factor = (prop == 17 || prop == 18) ? mod("enemy_damage") : (prop == 19 || prop == 20) ? mod("enemy_hp") : 0.;
			if (factor > 0. && pnum(m, "intval", 0.) > 0.) {
				m["intval"] = scaled_int(num(m["intval"]), factor);
			}
		}
		Dictionary end = sub(result, "observed_end");
		if (!nil(pget(end, "t")) && !nil(pget(result, "source_born"))) {
			double born_t = num(result["source_born"]);
			end["t"] = born_t + motion_time(num(end["t"]) - born_t);
		}
		return result;
	}

	// session.prepare
	void prepare() {
		pack = &pk;
		supplies = std::make_unique<SupplyDrops>(server, &error, "sc_run", SupplyDrops::os_random());
		Dictionary h = tmpl("6");
		head = NativeMotion(num(h["xmp"]), num(h["ymp"]));
		struct Eye {
			double period;
			double phases[4];
		};
		const Eye templates[7] = { { 4.74, { .665, .648, 0., .633 } }, { 3.96, { .439, .942, 0., .687 } }, { 3.91, { .049, .458, 0., .762 } },
			{ 7.58, { .334, .476, 0., .024 } }, { 3.92, { .161, .439, 0., .602 } }, { 3.87, { .749, .925, 0., .814 } }, { 3.90, { .597, .200, 0., .308 } } };
		const Eye &chosen = templates[rng.choice_index(7)];
		eye_shot_period = chosen.period / (elite ? mod("eye_rate") : 1.);
		for (int i = 0; i < 4; i++) {
			next_eye_shot.set(8 + i, 1.01 + chosen.phases[i] * eye_shot_period);
		}
	}

	int64_t alloc() { return ++next_objid; }
	void schedule(double at, const std::string &kind, Array args, const Variant &course = Variant()) {
		sequence_ += 1;
		queue.push({ at, sequence_, kind, args, course });
	}

	// participants.active_players / nearest over the worker's bridge
	std::vector<const PlayerState *> targets() {
		std::vector<const PlayerState *> out;
		for (int64_t key : bridge->players.order) {
			const PlayerState *p = bridge->players.find(key);
			if (!p->alive || py::truthy(p->raw.get("spectator", false))) {
				continue;
			}
			Variant loaded = p->raw.get("loaded", true);
			if (loaded.get_type() == Variant::BOOL && !(bool)loaded) {
				continue;
			}
			if (p->maxhp > 0 && p->hp <= 0) {
				continue;
			}
			out.push_back(p);
		}
		std::stable_sort(out.begin(), out.end(), [](const PlayerState *a, const PlayerState *b) {
			return std::make_pair(a->worldid, a->objid) < std::make_pair(b->worldid, b->objid);
		});
		return out;
	}
	const PlayerState *nearest(Pt origin, std::optional<double> radius = std::nullopt) {
		const PlayerState *best = nullptr;
		std::tuple<double, int64_t, int64_t> bk;
		for (auto *p : players) {
			double dx = (double)p->cx() - origin[0], dy = (double)p->cy() - origin[1];
			std::tuple<double, int64_t, int64_t> k{ dx * dx + dy * dy, p->worldid, p->objid };
			if (best == nullptr || k < bk) {
				best = p;
				bk = k;
			}
		}
		if (best != nullptr && radius && std::get<0>(bk) > *radius * *radius) {
			return nullptr;
		}
		return best;
	}
	static Pt center(const PlayerState *p) { return { (double)p->cx(), (double)p->cy() }; }

	Dictionary normalize(const char *type, const Variant &v) {
		std::string err;
		return gen::normalize(*layouts, type, v, &err);
	}

	// ----------------------------------------------------------- step

	void step(double dt) override {
		const PlayerState *state = bridge->player();
		if (state != nullptr) {
			player_copy = *state;
			has_player = true;
		}
		players = targets();
		if (phase == "waiting" && has_player) {
			preload_course();
			controller = std::make_unique<BossController>(pk.entities);
			if (live_hp) {
				publish_head_hp();
			}
			phase = "intro";
			if (elite) {
				batch.props(head_id, dict({ { "ARMOR", (int64_t)mod("boss_armor") } }));
			}
			for (const char *i : { "13", "14" }) {
				Dictionary p = tmpl(i);
				squids.set(String(i).to_int(), squid_row(String(i).to_int(), num(p["xmp"]), num(p["ymp"]), -.445));
			}
		}
		if (controller) {
			Array events = bridge->poll_events();
			for (int64_t i = 0; i < events.size(); i++) {
				if (events[i].get_type() == Variant::DICTIONARY) {
					feedback(events[i]);
				}
			}
			controller->squid_count = std::max((int64_t)0, (int64_t)squids.size() + pending_births);
			// (the reference's: phase 5's clock waits for the line; the game's
			// runs time it from the rumble, MEASURED 25.01-25.05 s in every raid,
			// SC_BOSS_MEASURED.md §10, while the line takes 6-8 s to form)
			if (!live_hp && controller->stage == 5 && platform_state == "final_move") {
				controller->stage_started += dt;
			}
			Array events2 = controller->step(dt);
			room_time = controller->time;
			for (int64_t i = 0; i < events2.size(); i++) {
				handle(events2[i]);
			}
			if (controller->state != "done") {
				admin_skip_platforms();
				scene_step();
				admin_skip_stage();
			}
			drain();
			actors_step(dt);
			if (shake_stop_at && room_time >= *shake_stop_at - 1e-9) {
				batch.shake(0);
				shake_stop_at.reset();
			}
			if (dying_until && room_time >= *dying_until - 1e-9) {
				batch.shake(0);
				destroy_boss();
			}
			phase = controller->state;
			sync_boss_guard();
		}
		wire_ms += dt * 1000;
		frames += 1;
		int64_t ms = py::round(wire_ms);
		batch.dt = ms - sent_ms;
		sent_ms = ms;
		std::string err;
		server->send_delta(batch.encode(&err));
		batch.clear();
		supplies->flush();
	}

	void preload_course() {
		if (nil(prepared_course)) {
			prepared_course = synthesize_course();
		}
	}

	void feedback(const Dictionary &event) {
		if (event.has("ownerid") && (py::truthy(event["ownerid"]) ? py::to_int(event["ownerid"]) : 0) != 1) {
			return;
		}
		if (event.get("kind", Variant()) == Variant("admin_skip")) {
			skip_request = String(event.get("target", String()));
			return;
		}
		Variant v = event.get("victim", Variant());
		int64_t victim = py::truthy(v) ? py::to_int(v) : 0;
		Variant kind = event.get("kind", Variant());
		Variant val = event.get("value", Variant());
		int64_t value = py::truthy(val) ? py::to_int(val) : 0;
		if (kind == Variant("damage") && value > 0) {
			if (victim == head_id && controller->state != "done") {
				if (!(controller->stage == 4 && controller->ready() && !final_transition_ready())) {
					controller->add_damage((double)value, 6);
				}
				publish_head_hp();
			} else if (squids.has(victim)) {
				Squid &s = *squids.find(victim);
				if (!s.active) {
					return;
				}
				if (s.hp == 0 && room_time >= s.active_at + .5) {
					remove(victim, "HITPOINTS");
				} else {
					s.hp = std::max((int64_t)0, s.hp - value);
					if (s.hp == 0 && room_time >= s.active_at + .5) {
						remove(victim, "HITPOINTS");
					} else {
						batch.modify(victim, "HITPOINTS", std::max((int64_t)1, s.hp));
					}
				}
			} else if (actors.has(victim) && !nil(actors.find(victim)->hp)) {
				Row &a = *actors.find(victim);
				a.hp = py::to_int(a.hp) - value;
				if (py::to_int(a.hp) <= 0) {
					remove(victim, "HITPOINTS");
				} else {
					a.props["hitpoints"] = a.hp;
					batch.modify(victim, "HITPOINTS", a.hp);
				}
			}
		} else if (kind == Variant("destroy")) {
			Variant r = event.get("reason", Variant());
			int64_t reason = py::truthy(r) ? py::to_int(r) : 1;
			if (victim == head_id && controller->state != "done") {
				std::string err;
				Dictionary p = pk.wire_props((int64_t)6, &err, *layouts);
				Pt q = head_pos(room_time);
				p["xmp_"] = (int64_t)q[0];
				p["ymp_"] = (int64_t)q[1];
				head_id = alloc();
				batch.create(head_id, p);
				if (live_hp) {
					publish_head_hp();
				}
			} else if (squids.has(victim)) {
				Squid &s = *squids.find(victim);
				if (s.active && room_time < s.active_at + .5) {
					repair_squid(victim);
				} else {
					remove(victim, reason);
				}
			} else if (actors.has(victim)) {
				remove(victim, reason);
			}
		}
	}

	// /scboss targets: "fight" (the intro ends), "halves", "orbit",
	// "stage N" (1-5), "final" (stage 5), "next". The stage a target asks
	// for, -1 for next, 0 for none.
	static int64_t skip_stage_of(const String &target) {
		if (target == "fight") {
			return 1;
		}
		if (target == "final") {
			return 5;
		}
		if (target == "next") {
			return -1;
		}
		if (target.begins_with("stage ")) {
			int64_t n = target.substr(6).strip_edges().to_int();
			return n >= 1 && n <= 5 ? n : 0;
		}
		return 0;
	}

	// The ledge's break-ups brought forward, which scene_step then runs this
	// step as it would at split_s / shatter_s: "halves" splits the ledge now
	// (the halves keep their 15.6 s before the shatter); "orbit", and any
	// stage from 2 on, shatters it now (the platforms orbit from stage 2 on
	// in every fight, and lock_final needs the course's pieces).
	void admin_skip_platforms() {
		if (skip_request.is_empty()) {
			return;
		}
		int64_t stage = skip_stage_of(skip_request);
		if (stage == -1) {
			stage = controller->state == "intro" ? 1 : controller->stage + 1;
		}
		double split = num(pk.scene["split_s"]), shatter = num(pk.scene["shatter_s"]);
		if (skip_request == "halves" && platform_state == "initial") {
			pk.scene["split_s"] = room_time;
			pk.scene["shatter_s"] = room_time + (shatter - split);
		} else if ((skip_request == "orbit" || stage >= 2) && (platform_state == "initial" || platform_state == "split")) {
			pk.scene["split_s"] = std::min(split, room_time);
			pk.scene["shatter_s"] = room_time;
		}
	}

	// The asked stage starts now with its HP and its whole timer, as if the
	// last hit of the stage before had just landed: after scene_step, so a
	// skip to 5 from the ledge has this step's course pieces for lock_final.
	// Never backwards: the platforms do not come back. "next" in stage 5
	// defeats the boss (boss_destroy: its death, then the callout and the
	// portal). Any skip ends the intro. The controller's events are handled
	// here, in this step, as feedback()'s hits are: a boss_destroy left for
	// the next step let this step's phase read "done" with no death begun
	// (done() true at once, the death never played -- MEASURED 2026-11-10,
	// research/tools/wire/scboss_skip_wire_check.py).
	void admin_skip_stage() {
		if (skip_request.is_empty()) {
			return;
		}
		String target = skip_request;
		skip_request = String();
		int64_t current = controller->state == "intro" ? 0 : controller->stage;
		int64_t stage = skip_stage_of(target);
		if (stage == -1 && current == ((Array)controller->rules["stages"]).size()) {
			controller->state = "done";
			controller->emit("boss_destroy");
		} else {
			stage = std::max(stage == -1 ? current + 1 : stage, (int64_t)1);
			if (stage <= current) {
				return;
			}
			controller->start_stage(stage);
		}
		Array events = controller->step(0.);
		for (int64_t i = 0; i < events.size(); i++) {
			handle(events[i]);
		}
	}

	// HITPOINTS on the head. Live: the current stage's remaining HP while it
	// has any; 0 while hits do not lower it (the 30 s intro, a spent stage
	// waiting for its timer, the 4 -> 5 bar-window gate). The original client
	// takes its own hits off the last value the server sent and the server
	// re-sends only a changed value, so a figure that stood still under fire
	// (the intro's 5000, a spent stage's 1) ran down to 0 on the client, which
	// then reported nothing more: no hit after the stage timer, no next stage.
	// (A spent stage's 1 got further hits only while a credit happened to
	// publish a transient 0, which the server then pooled: timing-dependent.)
	// USER-REPORTED 2026-11-09 (shared server): "it doesnt seem like sc boss
	// can be defeated"; MEASURED: a 16-minute two-player fight on Oracle with
	// no defeat, and a synthetic solo fight stuck in stage 1 with no credit
	// after 15 s (research/tools/wire/sc_boss_fight_check.py). At 0 the server
	// publishes its damage pool (retail_game.gd _pool_gated: an encounter-owned
	// counter), which the client can always hit and every hit is credited.
	// The head's hits do nothing in the intro, while a spent stage waits for its
	// timer, and at the 4 -> 5 bar-window gate; once a spent stage's timer has run,
	// the next hit starts the next stage (ready()), so it must be hittable then.
	// The rule and what a refusal does: fullrun_boss_guard.h.
	BossGuard guard;
	void sync_boss_guard() {
		bool active = live_hp && controller && controller->state != "done" && !dying_until;
		// spent: the stage's pool is at 0 (controller->hp, what is left)
		bool spent = active && !nil(controller->hp) && num(controller->hp) == 0;
		guard.sync(active, active && controller->state == "fighting", spent,
				spent && controller->ready() && !(controller->stage == 4 && !final_transition_ready()));
	}

	void publish_head_hp() {
		if (!live_hp) {
			batch.modify(head_id, "HITPOINTS", (int64_t)1 - (int64_t)controller->damage);
			return;
		}
		double hp = controller->state == "fighting" && !nil(controller->hp) ? num(controller->hp) : 0.;
		batch.modify(head_id, "HITPOINTS", std::max<int64_t>(0, (int64_t)std::ceil(hp)));
	}

	Pt head_pos(double at) {
		Vec2d p = head.position(at);
		return { p.x, p.y };
	}

	// Phase 4 -> 5 waits only for an active upper-bar (U) window to end
	// (research/docs/SC_BOSS_VIDEO_2026-11-09.md): in the solo video the
	// stage-4 timer ran out mid-bar, the bar finished its lob run, and the
	// phase-5 rumble came with the first head hit after the bar broke up
	// (371.05 s), with no further circuit stop. The source's extra gates
	// (the fine rise settled, then half of the next right stop's attack,
	// `final_unlock_at`) held phase 5 back to 384-412 s in solo runs.
	bool final_transition_ready() {
		if (flow_side == "U" && room_time < active_platform_window_end) {
			return false;
		}
		return true;
	}

	void handle(const Dictionary &event) {
		String kind = event["kind"];
		if (kind == "summon_pair") {
			batch.animprops(7, 4, 2904);
			pending_births += 2;
			schedule(room_time + .924, "summon_pair", Array());
		} else if (kind == "stage_start") {
			if (live_hp) {
				publish_head_hp();
			}
			if (py::to_int(event["stage"]) == 5) {
				// The phase-5 rumble: MEASURED mag 4 for 8150 ms in every
				// recorded raid (SC_BOSS_MEASURED.md §3); the solo video shakes
				// from 371.05 s to ~378.8 s (SC_BOSS_VIDEO_2026-11-09.md).
				batch.shake(4, (int64_t)8150);
				lock_final();
			}
		} else if (kind == "boss_destroy") {
			course_serial += 1;
			for (int64_t portal : final_portal_ids) {
				remove(portal, "INTERNAL");
			}
			final_portal_ids.clear();
			for (int64_t eye : std::vector<int64_t>(charge_shots.order)) {
				int64_t shot = *charge_shots.find(eye);
				if (actors.has(shot)) {
					remove(shot, "INTERNAL");
				}
			}
			charge_shots = OrderedMap<int64_t, int64_t>();
			next_bombs.reset();
			if (live_hp) {
				// The death, MEASURED in all 8 full raid recordings
				// (sc_boss_recorder, 2026-09-17..22): at the kill a screen
				// shake of 12 with no duration and, in the same tick, the
				// body's `interact` clip (animprops 5, 3564 ms: state 5,
				// ganim 55); 3605-3700 ms later the shake stops (0) and the
				// head, body and four eyes are destroyed (reason 1), which the
				// client shows with their destroy clips (ganim 60: head
				// 1254 ms, body 2508 ms), and the world announce goes out.
				// USER-REQUESTED 2026-11-10: "the boss should have an
				// exploding animation as it dies".
				shake_stop_at.reset();
				batch.shake(12);
				batch.animprops(7, 5, 3564);
				dying_until = room_time + DEATH_S;
				return;
			}
			destroy_boss();
		}
	}

	// The 8 raids' kill -> destroy gaps: 3605, 3610, 3625, 3633, 3649, 3650,
	// 3650, 3700 ms (median 3641).
	static constexpr double DEATH_S = 3.641;

	// The ledge's break-ups (the shatter, ~45 s, and the re-split): MEASURED in
	// all 9 raid recordings, a shake of 10 with no duration, stopped (0)
	// 3.95-4.58 s later (median 4.0). The source's 12 for 700 ms stays for
	// transcript replays. Shakes reach the original client only since the
	// server forwards them (WorldHost.server_shake_sink, 2026-11-10).
	static constexpr double LEDGE_SHAKE_S = 4.0;
	std::optional<double> shake_stop_at;

	void ledge_shake() {
		if (!live_hp) {
			batch.shake(12, (int64_t)700);
			return;
		}
		batch.shake(10);
		shake_stop_at = room_time + LEDGE_SHAKE_S;
	}

	void destroy_boss() {
		for (int64_t i : { head_id, (int64_t)7, (int64_t)8, (int64_t)9, (int64_t)10, (int64_t)11 }) {
			batch.destroy(i, 1, "INTERNAL");
		}
		done_at = room_time;
		dying_until.reset();
	}

	// ----------------------------------------------------------- queue

	Row *row_of(int64_t objid) {
		Row *r = actors.find(objid);
		return r != nullptr ? r : platforms.find(objid);
	}

	void drain() {
		while (!queue.empty() && queue.top().at <= room_time + 1e-9) {
			Item it = queue.top();
			queue.pop();
			if (!nil(it.course) && py::to_int(it.course) != course_serial) {
				continue;
			}
			double at = it.at;
			const std::string &kind = it.kind;
			Array &args = it.args;
			if (kind == "command") {
				int64_t objid = args[0];
				if (actors.has(objid) || platforms.has(objid)) {
					command(objid, args[1], num(args[2]), num(args[3]), at);
				}
			} else if (kind == "create") {
				if (controller->state != "done") {
					profile_actor(args[0], num(args[1]), num(args[2]), at);
				}
			} else if (kind == "create_platform") {
				if (controller->state != "done") {
					Dictionary profile = args[0];
					Row &row = profile_actor(profile, 0, 0, at, true, it.course);
					if (py::truthy(pget(profile, "end_t"))) {
						schedule(at + std::max(.05, num(profile["end_t"]) - num(profile["t"])), "remove", arr({ row.objid, "INTERNAL" }));
					}
				}
			} else if (kind == "head_command") {
				if (controller->state != "done") {
					command(head_id, args[0], 0, 0, at);
				}
			} else if (kind == "summon_pair") {
				pending_births = std::max((int64_t)0, pending_births - 2);
				if (controller->state != "done" && (int64_t)squids.size() + 2 <= py::to_int(controller->rule()["squid_cap"]) &&
						!(controller->stage == 5 && squids.size() >= 8)) {
					spawn_pair(at);
				}
			} else if (kind == "squid_shots") {
				squid_shots(args[0], at);
			} else if (kind == "remove") {
				remove(args[0], args[1]);
			} else if (kind == "hopper_birth") {
				if (controller->state != "done" && controller->stage != 5) {
					formation_hopper(args[0], args[1], args[2], args[3]);
				}
			} else if (kind == "platform_stable") {
				if (controller->state != "done" && controller->stage != 5 && current_mode != "nova") {
					platform_stable(args[0], args[1]);
				}
			} else if (kind == "vortex_birth") {
				if (controller->state != "done" && controller->stage != 5) {
					vortex_birth(args[0], args[1]);
				}
			} else if (kind == "lane_begin") {
				Row *row = actors.find(args[0]);
				if (row != nullptr) {
					Pt p = row->pos(at);
					row->d["lane_start"] = arr({ p[0], p[1] });
				}
			} else if (kind == "lane_exit") {
				int64_t objid = args[0];
				Row *row = actors.find(objid);
				if (row != nullptr) {
					Array target = args[1];
					double span = num(args[2]);
					Variant start = row->get("lane_start");
					row->d.erase("lane_start");
					Pt p = row->pos(at);
					Pt s = nil(start) ? p : Pt{ num(((Array)start)[0]), num(((Array)start)[1]) };
					double dx = num(target[0]) - s[0], dy = num(target[1]) - s[1];
					if (span > 0. && (dx != 0 || dy != 0)) {
						Dictionary vel = dict({ { "xvel", py::round(dx / span / 1000. * 256.) }, { "yvel", py::round(dy / span / 1000. * 256.) } });
						command(objid, dict({ { "t", 0. }, { "modifyprops", dict({ { "property", (int64_t)41 }, { "decoded", dict({ { "vel", vel } }) } }) } }), 0, 0, at);
					}
				}
			} else if (kind == "eye_shot") {
				if (controller->state != "done") {
					eye_shot(args[0], at);
				}
			} else if (kind == "rshot_pad") {
				Row *row = actors.find(args[0]);
				if (row != nullptr && !py::truthy(row->get("recalled"))) {
					Array target = args[1];
					double span = num(args[2]);
					Dictionary move = dict({ { "to", dict({ { "xmp", (int64_t)num(target[0]) }, { "ymp", (int64_t)num(target[1]) }, { "dt", (int64_t)(span * 1000) } }) } });
					row->motion.set(move, at);
					batch.modify(args[0], "MOVE", Variant(), Variant(), Variant(), "Properties_Move", normalize("Properties_Move", move));
				}
			} else if (kind == "rshot_anim") {
				if (actors.has(args[0])) {
					batch.modify(args[0], (int64_t)13, (int64_t)184);
					batch.animprops(args[0], 1, 264);
				}
			} else if (kind == "rshot_sound") {
				if (actors.has(args[0])) {
					batch.sound(args[0], "scboss.rshot");
				}
			} else if (kind == "rshot_recalled") {
				Row *row = actors.find(args[0]);
				if (row != nullptr) {
					row->d["recalled"] = true;
				}
			} else if (kind == "rshot_recall") {
				if (controller->state != "done") {
					Row *row = actors.find(args[0]);
					if (row != nullptr) {
						Array target = args[1];
						double span = num(args[2]);
						Dictionary move = dict({ { "to", dict({ { "xmp", (int64_t)num(target[0]) }, { "ymp", (int64_t)num(target[1]) }, { "dt", (int64_t)(span * 1000) } }) } });
						row->motion.set(move, at);
						batch.modify(args[0], "MOVE", Variant(), Variant(), Variant(), "Properties_Move", normalize("Properties_Move", move));
					}
				}
			} else if (kind == "formation") {
				if (controller->state != "done" && controller->stage != 5) {
					platform_formed(args[0]);
				}
			} else if (kind == "flow") {
				Dictionary entry = args[0];
				flow_role = entry["role"];
				current_mode = pget(entry, "mode", "normal");
				flow_side = entry["side"];
				platform_transition_until = entry.has("settle_at") ? num(entry["settle_at"]) : course_age + (entry.has("settle_t") ? num(entry["settle_t"]) : num(entry["t"]));
				active_platform_window_end = course_age + (entry.has("end_t") ? num(entry["end_t"]) : num(entry["t"]));
				formation_epoch += 1;
				if (generation == 2) {
					schedule(entry.has("settle_at") ? num(entry["settle_at"]) : at, "fine_settled", arr({ entry }), it.course);
				}
			} else if (kind == "fine_settled") {
				Dictionary entry = args[0];
				second_rise_complete = true;
				platform_formed(entry["side"], pget(entry, "mode", "normal"));
			} else if (kind == "final_locked") {
				platform_state = "final";
				flow_role = "final";
				// The six spouts and the first bomb wave are timed from the
				// start of phase 5, not from the end of the platforms' move:
				// the solo video opens them 6.65 s after the phase-5 rumble
				// (the raids: ~6 s, first wave ~7.7 s; SC_BOSS_MEASURED.md §6).
				// A slower move still has the line in place first.
				next_bombs = std::max(at, final_started + 6.65);
			} else if (kind == "platform_orbit") {
				int64_t objid = args[0];
				Row *row = platforms.find(objid);
				if (row != nullptr && py::eq(row->get("motion_epoch"), args[1])) {
					row->motion.set(args[2], at);
					batch.modify(objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", normalize("Properties_Move", args[2]));
				}
			}
		}
	}

	void command(int64_t objid, const Dictionary &c, double dx, double dy, double at) {
		Row *row = row_of(objid);
		if (py::truthy(pget(c, "playsound"))) {
			batch.sound(objid, ((Dictionary)c["playsound"])["soundname"]);
		}
		if (c.has("movetoxmp") || c.has("movetoymp")) {
			Variant xv = pget(c, "movetoxmp"), yv = pget(c, "movetoymp");
			Variant x = nil(xv) ? Variant() : Variant(py::round(num(xv) + dx));
			Variant y = nil(yv) ? Variant() : Variant(py::round(num(yv) + dy));
			Variant duration = pget(c, "movetodt");
			if (platforms.has(objid)) {
				Pt s = row->pos(at);
				double distance = py::hypot((nil(x) ? s[0] : num(x)) - s[0], (nil(y) ? s[1] : num(y)) - s[1]);
				double last = row->has("last_position_at") ? num(row->d["last_position_at"]) : at - .05;
				int64_t interval = std::max((int64_t)17, (int64_t)((at - last) * 1000.));
				int64_t d = py::truthy(duration) ? py::to_int(duration) : interval;
				duration = std::max(d, (int64_t)std::ceil(distance / (MAX_PLATFORM_SPEED_PX_S * 256.) * 1000.));
				row->d["last_position_at"] = at;
				row->d["motion_epoch"] = py::to_int(row->get("motion_epoch", (int64_t)0)) + 1;
			}
			batch.move_to(objid, x, y, duration);
			if (row != nullptr) {
				Pt s = row->pos(at);
				row->motion.set(dict({ { "to", dict({ { "xmp", nil(x) ? Variant(s[0]) : x }, { "ymp", nil(y) ? Variant(s[1]) : y },
												 { "dt", std::max((int64_t)1, py::truthy(duration) ? py::to_int(duration) : (int64_t)1) },
												 { "start", dict({ { "xmp", s[0] }, { "ymp", s[1] } }) } }) } }),
						at);
			}
		}
		Dictionary m = sub(c, "modifyprops");
		if (m.is_empty()) {
			return;
		}
		int64_t prop = py::to_int(m["property"]);
		if (row != nullptr && in(UNLIMITED_SHOTS, row->vid) && prop == 14) {
			return;
		}
		if (prop == 41 || prop == 49) {
			Variant dv = pget(m, "decoded");
			Dictionary v = py::truthy(dv) ? (Dictionary)dv : Dictionary();
			if (prop == 41) {
				v = translate(v, dx, dy);
				if (row != nullptr) {
					if (platforms.has(objid)) {
						v = platform_move(*row, v, at);
					}
					Dictionary wp = sub(v, "waypoint");
					Array points = list(pget(wp, "points"));
					if (!points.is_empty() && !py::truthy(pget(wp, "loop"))) {
						Pt p = row->pos(at);
						Dictionary p0 = points[0];
						Variant tx = pget(p0, "xmp"), ty = pget(p0, "ymp");
						if (!nil(tx) && !nil(ty)) {
							double d = py::hypot(num(tx) - p[0], num(ty) - p[1]) / 256.;
							if (d > 100.) {
								int64_t old = py::truthy(pget(p0, "dt", (int64_t)1)) ? py::to_int(pget(p0, "dt", (int64_t)1)) : 1;
								int64_t dt = std::max(old, std::min((int64_t)6000, (int64_t)(d / 450. * 1000.)));
								if (dt != old) {
									Dictionary first = p0.duplicate(false);
									first["dt"] = dt;
									Array pts = arr({ first });
									for (int64_t i = 1; i < points.size(); i++) {
										pts.push_back(((Dictionary)points[i]).duplicate(false));
									}
									Dictionary nwp = wp.duplicate(false);
									nwp["points"] = pts;
									v = v.duplicate(false);
									v["waypoint"] = nwp;
								}
							}
						}
					}
					row->motion.set(v, at);
				}
			}
			batch.modify(objid, prop, Variant(), Variant(), Variant(), prop == 41 ? "Properties_Move" : "AnimationProperties",
					normalize(prop == 41 ? "Properties_Move" : "AnimationProperties", v));
		} else {
			batch.modify(objid, prop, pget(m, "intval"), pget(m, "boolval"), pget(m, "stringval"));
			if (row != nullptr && prop == 14) {
				row->d["native_lifetime"] = true;
				row->d["expiry"] = at + std::max(0., pnum(m, "intval", 0)) / 1000.;
			}
		}
	}

	Dictionary platform_move(Row &row, Dictionary move, double at) {
		row.d["motion_epoch"] = py::to_int(row.get("motion_epoch", (int64_t)0)) + 1;
		Pt p = row.pos(at);
		double x = p[0], y = p[1];
		move = py::deepcopy(move);
		if (py::truthy(pget(move, "elliptical"))) {
			Pt t = ellipse_entry_point(move["elliptical"]);
			double distance = py::hypot(t[0] - x, t[1] - y);
			if (distance > 256.) {
				int64_t dt = std::max((int64_t)1500, (int64_t)std::ceil(distance / (MAX_PLATFORM_SPEED_PX_S * 256.) * 1000.));
				schedule(at + (double)dt / 1000., "platform_orbit", arr({ row.objid, row.d["motion_epoch"], move }), course_serial);
				return dict({ { "to", dict({ { "xmp", (int64_t)t[0] }, { "ymp", (int64_t)t[1] }, { "dt", dt }, { "start", dict({ { "xmp", (int64_t)x }, { "ymp", (int64_t)y } }) } }) } });
			}
			return move;
		}
		if (py::truthy(pget(move, "to"))) {
			Dictionary q = move["to"];
			double distance = py::hypot(pnum(q, "xmp", x) - x, pnum(q, "ymp", y) - y);
			q["dt"] = std::max(py::to_int(pget(q, "dt", (int64_t)1)), (int64_t)std::ceil(distance / (MAX_PLATFORM_SPEED_PX_S * 256.) * 1000.));
			q["start"] = dict({ { "xmp", (int64_t)x }, { "ymp", (int64_t)y } });
			q["pos"] = (int64_t)0;
		}
		Dictionary wp = sub(move, "waypoint");
		if (!wp.is_empty()) {
			Array points = list(pget(wp, "points"));
			for (int64_t i = 0; i < points.size(); i++) {
				Dictionary q = points[i];
				double tx = pnum(q, "xmp", x), ty = pnum(q, "ymp", y);
				q["dt"] = std::max(py::to_int(pget(q, "dt", (int64_t)1)), (int64_t)std::ceil(py::hypot(tx - x, ty - y) / (MAX_PLATFORM_SPEED_PX_S * 256.) * 1000.));
				x = tx;
				y = ty;
			}
		}
		return move;
	}

	static bool continuous_lane(const Dictionary &move) {
		if (move.is_empty()) {
			return false;
		}
		if (py::truthy(pget(move, "vel")) || py::truthy(pget(move, "elliptical"))) {
			return true;
		}
		return py::truthy(pget(sub(move, "waypoint"), "loop"));
	}

	struct FiniteLane {
		double t;
		int64_t x, y;
		double span;
	};
	static std::optional<FiniteLane> last_finite_lane(const Array &commands) {
		std::optional<FiniteLane> found;
		for (int64_t i = 0; i < commands.size(); i++) {
			Dictionary c = commands[i];
			Dictionary m = sub(c, "modifyprops");
			if (!py::eq(pget(m, "property"), (int64_t)41)) {
				continue;
			}
			Dictionary to = sub(sub(m, "decoded"), "to");
			if (to.is_empty() || !py::truthy(pget(to, "dt"))) {
				continue;
			}
			found = FiniteLane{ pnum(c, "t", 0.), (int64_t)pnum(to, "xmp", 0), (int64_t)pnum(to, "ymp", 0), num(to["dt"]) / 1000. };
		}
		return found;
	}

	void carry_last_velocity(const Dictionary &profile, Row &row, double at) {
		Array commands = list(pget(profile, "commands"));
		std::vector<std::array<double, 3>> samples;
		for (int64_t i = 0; i < commands.size(); i++) {
			Dictionary c = commands[i];
			if (!nil(pget(c, "movetoxmp")) && !nil(pget(c, "movetoymp"))) {
				samples.push_back({ pnum(c, "t", 0.), num(c["movetoxmp"]), num(c["movetoymp"]) });
			}
		}
		if (samples.size() < 2) {
			return;
		}
		for (int64_t i = commands.size() - 1; i >= 0; i--) {
			Dictionary c = commands[i];
			if (py::eq(pget(sub(c, "modifyprops"), "property"), (int64_t)41)) {
				Variant dv = pget(sub(c, "modifyprops"), "decoded");
				if (num(c["t"]) >= samples.back()[0] && continuous_lane(py::truthy(dv) ? (Dictionary)dv : Dictionary())) {
					return;
				}
				break;
			}
		}
		auto a = samples[samples.size() - 2], b = samples.back();
		double span = (b[0] - a[0]) * 1000.;
		if (span <= 0.) {
			return;
		}
		double vx = (b[1] - a[1]) * 256. / span, vy = (b[2] - a[2]) * 256. / span;
		if (!(vx || vy)) {
			return;
		}
		row.d["bounds"] = true;
		row.d["carry_t"] = b[0];
		schedule(at + b[0], "command",
				arr({ row.objid, dict({ { "t", b[0] }, { "modifyprops", dict({ { "property", (int64_t)41 }, { "decoded", dict({ { "vel", dict({ { "xvel", py::round(vx) }, { "yvel", py::round(vy) } }) } }) } }) } }),
						(int64_t)0, (int64_t)0 }));
	}

	Row &profile_actor(const Dictionary &profile_in, double dx = 0, double dy = 0, std::optional<double> at_opt = std::nullopt, bool platform = false,
			const Variant &course = Variant()) {
		Dictionary profile = elite ? elite_profile(profile_in, platform) : profile_in;
		double at = at_opt ? *at_opt : room_time;
		Dictionary p = translate(profile["props"], dx, dy);
		String vid = profile["vid"];
		if (!platform && in(UNLIMITED_SHOTS, vid)) {
			p["lifetime"] = (int64_t)-1;
		}
		int64_t objid = alloc();
		Row row;
		row.objid = objid;
		row.vid = vid;
		row.born = at;
		row.props = p;
		row.motion = NativeMotion(num(p["xmp"]), num(p["ymp"]));
		row.hp = pget(p, "hitpoints");
		if (py::truthy(pget(p, "move"))) {
			row.motion.set(p["move"], at);
		}
		Dictionary end = sub(profile, "observed_end");
		std::optional<double> end_age;
		if (py::truthy(pget(end, "t")) && !nil(pget(profile, "source_born"))) {
			end_age = num(end["t"]) - num(profile["source_born"]);
		}
		if (num(pget(p, "lifetime", (int64_t)-1)) >= 0) {
			row.d["expiry"] = at + num(p["lifetime"]) / 1000.;
		} else if (vid == "scboss.gshot" && end_age && *end_age != 0 && py::eq(pget(end, "reason"), (int64_t)1)) {
			row.d["expiry"] = at + *end_age;
		}
		bool carry = false;
		if (!platform && in(UNLIMITED_SHOTS, vid)) {
			row.d["bounds"] = true;
			carry = true;
		}
		if (vid == "scboss.hopper") {
			int64_t direction = py::eq(pget(p, "facing", (int64_t)0), (int64_t)0) ? 1 : -1;
			row.hp = pget(p, "hitpoints", (int64_t)500);
			row.d["vx"] = 0.;
			row.d["vy"] = 0.;
			row.d["next_jump"] = at + hopper_first_delay();
			row.d["grounded"] = false;
			row.d["direction"] = direction;
			row.d["turns"] = (int64_t)0;
			double born = num(profile["source_born"]);
			double end_t = end.has("t") ? num(end["t"]) : born + 30.;
			row.d["expiry"] = at + std::max(10., std::min(100., end_t - born));
			std::optional<int64_t> door;
			double best = 0;
			for (int64_t id : actors.order) {
				Row &a = *actors.find(id);
				if (a.vid == "scboss.vortex" && py::eq(pget(a.props, "lifetime"), (int64_t)5000) && std::fabs(num(a.props["xmp"]) + 8192 - num(p["xmp"])) < 1024 &&
						std::fabs(num(a.props["ymp"]) + 4096 - num(p["ymp"])) < 1024) {
					double k = std::fabs(at - a.born - 1.32);
					if (!door || k < best) {
						door = id;
						best = k;
					}
				}
			}
			if (door) {
				row.d["portal_id"] = *door;
				remove(*door, "INTERNAL");
			}
		}
		Array commands = list(pget(profile, "commands"));
		if (vid == "scboss.bomb") {
			for (int64_t i = 0; i < commands.size(); i++) {
				Dictionary c = commands[i];
				Dictionary m = sub(c, "modifyprops");
				if (py::eq(pget(m, "property"), (int64_t)41) && !py::truthy(pget(m, "decoded"))) {
					row.d["fall_at"] = at + num(c["t"]);
					break;
				}
			}
			row.d["falling"] = false;
		}
		if (vid == "scboss.plinkos") {
			double speed = projectile_speed();
			std::vector<Dictionary> samples;
			for (int64_t i = 0; i < commands.size(); i++) {
				Dictionary c = commands[i];
				double t = num(c["t"]);
				if (!nil(pget(c, "movetoxmp")) && !nil(pget(c, "movetoymp")) && 0 <= t && t <= .25 / speed) {
					samples.push_back(c);
				}
			}
			double vx = 23000., vy = 16750.;
			if (samples.size() >= 2) {
				double span = num(samples.back()["t"]) - num(samples[0]["t"]);
				if (span > 0) {
					vx = (num(samples.back()["movetoxmp"]) - num(samples[0]["movetoxmp"])) / span;
				}
			}
			row.d["vx"] = std::max(-76000. * speed, std::min(76000. * speed, vx));
			row.d["vy"] = vy * speed;
			row.d["x"] = num(p["xmp"]);
			row.d["y"] = num(p["ymp"]);
			row.d.erase("expiry");
			carry = false;
		}
		Row &stored = (platform ? platforms : actors).set(objid, row);
		batch.create(objid, normalize("Properties", p));
		if (py::truthy(pget(p, "animprops"))) {
			Dictionary ap = p["animprops"];
			batch.animprops(objid, py::to_int(pget(ap, "animid", (int64_t)0)), py::to_int(pget(ap, "time", (int64_t)0)), py::truthy(pget(ap, "loop", false)));
		}
		if (vid != "scboss.hopper") {
			double fall_at = stored.has("fall_at") ? num(stored.d["fall_at"]) : INF;
			for (int64_t i = 0; i < commands.size(); i++) {
				Dictionary c = commands[i];
				double t = num(c["t"]);
				if (platform && t > course_duration + 1e-9) {
					continue;
				}
				if (vid == "scboss.bomb" && at + t >= fall_at) {
					continue;
				}
				if (vid == "scboss.plinkos") {
					int64_t prop = py::to_int(pget(sub(c, "modifyprops"), "property", (int64_t)-1));
					if (c.has("movetoxmp") || c.has("movetoymp") || prop == 14 || prop == 41) {
						continue;
					}
				}
				schedule(at + t, "command", arr({ objid, c, dx, dy }), platform ? course : Variant());
			}
		}
		if (carry) {
			auto lane = last_finite_lane(commands);
			Row &r = platform ? *platforms.find(objid) : *actors.find(objid);
			if (vid == "scboss.rshot") {
				plan_rshot_recall(profile, r, at, dx, dy);
			} else {
				carry_last_velocity(profile, r, at);
				if (lane) {
					Array target = arr({ (int64_t)((double)lane->x + dx), (int64_t)((double)lane->y + dy) });
					schedule(at + lane->t, "lane_begin", arr({ objid }));
					schedule(at + lane->t + lane->span, "lane_exit", arr({ objid, target, lane->span }));
				}
			}
		}
		return platform ? *platforms.find(objid) : *actors.find(objid);
	}

	std::optional<double> formation_end_after(double when) {
		if (course_plan.is_empty()) {
			return std::nullopt;
		}
		Array forms = list(pget(course_plan, "formations"));
		for (int64_t i = 0; i < forms.size(); i++) {
			double lo = course_age + num(((Dictionary)forms[i])["t"]);
			if (i + 1 >= forms.size()) {
				break;
			}
			double hi = course_age + num(((Dictionary)forms[i + 1])["t"]);
			if (lo <= when && when < hi) {
				return hi;
			}
		}
		return std::nullopt;
	}

	double weighted_seconds(const Variant &table_v, double fallback) {
		if (!py::truthy(table_v)) {
			return fallback;
		}
		Dictionary table = table_v;
		Array keys = table.keys();
		std::vector<double> weights;
		for (int64_t i = 0; i < keys.size(); i++) {
			weights.push_back(num(table[keys[i]]));
		}
		return String(keys[rng.choices_weighted(weights, 1)[0]]).to_float();
	}

	void plan_rshot_recall(const Dictionary &profile, Row &row, double at, double dx, double dy) {
		Array muzzle = arr({ (int64_t)num(row.props["xmp"]), (int64_t)num(row.props["ymp"]) });
		Dictionary spec = sub(pk.entities, "rshot");
		Array commands = list(pget(profile, "commands"));
		std::optional<std::pair<double, Dictionary>> recall;
		for (int64_t i = commands.size() - 1; i >= 0; i--) {
			Dictionary c = commands[i];
			Dictionary m = sub(c, "modifyprops");
			Dictionary to = sub(sub(m, "decoded"), "to");
			if (py::eq(pget(m, "property"), (int64_t)41) && !to.is_empty()) {
				recall = std::make_pair(pnum(c, "t", 0.), to);
				break;
			}
		}
		bool cut_off = !recall;
		std::optional<double> stall_t;
		double start, span;
		if (recall) {
			start = at + recall->first;
			span = std::max(.05, pnum(recall->second, "dt", 4200) / 1000.);
		} else {
			double x0 = num(muzzle[0]), y0 = num(muzzle[1]);
			std::optional<std::array<double, 3>> far_sample;
			double far_d = 0;
			for (int64_t i = 0; i < commands.size(); i++) {
				Dictionary c = commands[i];
				if (nil(pget(c, "movetoxmp"))) {
					continue;
				}
				std::array<double, 3> q{ pnum(c, "t", 0.), num(c["movetoxmp"]), num(pget(c, "movetoymp")) };
				double d = py::hypot(q[1] - x0, q[2] - y0);
				if (!far_sample || d > far_d) {
					far_sample = q;
					far_d = d;
				}
			}
			if (!far_sample) {
				return;
			}
			double ft = (*far_sample)[0], fx = (*far_sample)[1], fy = (*far_sample)[2];
			double far_px = py::hypot(fx - x0, fy - y0) / 256.;
			double standard = pnum(spec, "outbound_median_px", 1118.);
			if (far_px < standard * .92 && far_px > 1.) {
				double ux = (fx - x0) / (far_px * 256.), uy = (fy - y0) / (far_px * 256.);
				Array target = arr({ (int64_t)(x0 + ux * standard * 256.), (int64_t)(y0 + uy * standard * 256.) });
				double pad_s = 1.2 / projectile_speed();
				schedule(at + ft, "rshot_pad", arr({ row.objid, target, pad_s }));
				stall_t = ft + pad_s;
			} else {
				stall_t = ft;
			}
			double dwell = weighted_seconds(pget(spec, "dwell_s_weights"), 6.34);
			Array range = spec.has("return_s") ? (Array)spec["return_s"] : arr({ 4.09, 6.38 });
			span = rng.uniform(num(range[0]), num(range[1])) / projectile_speed();
			start = at + *stall_t + dwell;
		}
		auto slot_end = formation_end_after(at);
		if (slot_end) {
			start = std::min(start, *slot_end - span - 0.55);
		}
		if (cut_off) {
			start = std::max(start, at + *stall_t + 1.79);
			schedule(std::max(at, start - 0.41), "rshot_anim", arr({ row.objid }));
			schedule(start, "rshot_recall", arr({ row.objid, muzzle, span }));
			schedule(start, "rshot_sound", arr({ row.objid }));
		}
		schedule(start + span, "rshot_recalled", arr({ row.objid }));
		schedule(start + span + .06, "remove", arr({ row.objid, "LIFETIME" }));
	}

	// ----------------------------------------------------------- scene

	void scene_step() {
		double t = room_time;
		while (true) {
			std::vector<int64_t> due;
			for (int64_t i : next_eye_shot.order) {
				if (t >= *next_eye_shot.find(i)) {
					due.push_back(i);
				}
			}
			if (due.empty()) {
				break;
			}
			for (int64_t i : due) {
				double fire = *next_eye_shot.find(i);
				batch.animprops(i, 1, 2112);
				charge_shots.set(i, charge_eye_shot(i, room_time));
				schedule(room_time + 1.056, "eye_shot", arr({ i }));
				next_eye_shot.set(i, fire + eye_shot_period);
			}
		}
		if (t >= next_head) {
			Array idle = pk.programs["head_idle"];
			double tick = py::mod(t, 30.);
			Dictionary command_ = idle[0];
			double best = std::fabs(num(command_["t"]) - tick);
			for (int64_t i = 1; i < idle.size(); i++) {
				double d = std::fabs(num(((Dictionary)idle[i])["t"]) - tick);
				if (d < best) {
					best = d;
					command_ = idle[i];
				}
			}
			Dictionary move = command_["move"];
			head.set(move, t);
			batch.modify(head_id, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", normalize("Properties_Move", move));
			Pt h = head_pos(t);
			Dictionary base = tmpl("6");
			for (const char *i : { "8", "9", "10", "11" }) {
				Dictionary p = tmpl(i);
				batch.move_to(String(i).to_int(), (int64_t)(h[0] + num(p["xmp"]) - num(base["xmp"])), (int64_t)(h[1] + num(p["ymp"]) - num(base["ymp"])), (int64_t)50);
			}
			next_head = t + .05;
		}
		for (int64_t eye : std::vector<int64_t>(charge_shots.order)) {
			int64_t shot = *charge_shots.find(eye);
			Row *row = actors.find(shot);
			if (row != nullptr && py::truthy(row->get("charging"))) {
				Pt o = eye_origin(eye, t);
				row->motion.correct(o[0] - 2560, o[1] - 2560, t);
				batch.move_to(shot, (int64_t)(o[0] - 2560), (int64_t)(o[1] - 2560), (int64_t)50);
			}
		}
		if (controller->stage == 5) {
			if (next_bombs && t >= *next_bombs) {
				bomb_wave();
				*next_bombs += 8.7;
			}
			return;
		}
		if (!initial_scream && t >= num(pk.scene["shatter_s"]) - 1.065) {
			initial_scream = true;
			shatter_scream();
		}
		// The body's `swing` (state 1, ganim 22, 2904 ms) -- the hands
		// sweeping before the ledge breaks. MEASURED in every raid recording
		// (~/Desktop/untitled folder/scboss_*.jsonl, `anim` on object 7): once
		// per fight, 2.24-2.26 s before the lrledge is destroyed (fight clock
		// 29.99-30.04 -> 32.24-32.28, SC_BOSS_MEASURED.md §10); the body's
		// only other clips are `summon` (every summon) and `interact` (the
		// kill), which the session already plays. USER-REPORTED 2026-11-21:
		// "the boss hands should be animated, they move when the boss splits
		// platforms".
		if (live_hp && !body_swung && platform_state == "initial" && t >= num(pk.scene["split_s"]) - 2.25) {
			body_swung = true;
			batch.animprops(7, 1, 2904);
		}
		if (platform_state == "initial" && t >= num(pk.scene["split_s"])) {
			batch.sound(12, "scboss.fracture");
			batch.destroy(12, 1, "INTERNAL");
			platform_state = "split";
			course_duration = 20.;
			Array prefix = pk.programs["prefix"];
			for (int64_t i = 0; i < prefix.size(); i++) {
				Row &row = profile_actor(prefix[i], 0, 0, t, true);
				batch.sound(row.objid, "scboss.fracture");
			}
		}
		if (platform_state == "split" && t >= num(pk.scene["shatter_s"])) {
			begin_course(choose_course());
			plan_second_shatter();
		} else if (platform_state == "orbit") {
			if (generation == 1) {
				step_second_shatter();
			} else if (generation == 2 && t >= course_end) {
				if (controller->stage >= 5 || controller->state == "done") {
					platform_state = "final";
				} else {
					loop_fine();
				}
			}
		}
	}

	// ----------------------------------------------------------- course choice

	Array slot_plan() {
		Dictionary payloads = pget(pk.programs, "slot_payloads", Dictionary());
		Dictionary mixes = pget(pk.entities, "slot_mix", Dictionary());
		Array cycle = pk.entities.has("slot_side_cycle") ? (Array)pk.entities["slot_side_cycle"] : arr({ "U", "R", "D", "L", "U", "R" });
		Array plan;
		for (int64_t slot = 0; slot < cycle.size(); slot++) {
			String key = String::num_int64(slot);
			Dictionary mix = pget(mixes, key.utf8().get_data(), Dictionary());
			Dictionary slot_payloads = pget(payloads, key.utf8().get_data(), Dictionary());
			std::vector<String> keys;
			std::vector<double> weights;
			Array mk = mix.keys();
			for (int64_t i = 0; i < mk.size(); i++) {
				if (py::truthy(slot_payloads.get(mk[i], Variant()))) {
					keys.push_back(mk[i]);
					weights.push_back(num(mix[mk[i]]) * (mk[i] == Variant("nova") ? nova_odds() : 1.));
				}
			}
			if (keys.empty()) {
				continue;
			}
			String mode = keys[rng.choices_weighted(weights, 1)[0]];
			// BARSTEAK_SC_COURSE_TRACE=1 (checks): each stop's effective weights and roll
			static const bool slot_trace = OS::get_singleton()->get_environment("BARSTEAK_SC_COURSE_TRACE") == "1";
			if (slot_trace) {
				String row;
				for (size_t i = 0; i < keys.size(); i++) {
					row += (i ? "," : "") + keys[i] + "=" + String::num(weights[i], 4);
				}
				UtilityFunctions::print("SC_SLOT_TRACE elite=", elite ? 1 : 0, " slot=", slot, " weights=", row, " mode=", mode);
			}
			Array windows = slot_payloads[mode];
			Array win = windows[rng.choice_index(windows.size())];
			Dictionary entry = dict({ { "slot", slot }, { "side", cycle[slot] }, { "mode", mode }, { "course", py::to_int(win[0]) }, { "start", num(win[1]) },
					{ "end", num(win[2]) } });
			if (mode == "nova") {
				Dictionary w = sub(sub(pk.entities, "nova"), "ring_weights");
				if (w.is_empty()) {
					w = dict({ { "1", 1. } });
				}
				Array wk = w.keys();
				std::vector<double> ww;
				for (int64_t i = 0; i < wk.size(); i++) {
					ww.push_back(num(w[wk[i]]));
				}
				entry["rings"] = String(wk[rng.choices_weighted(ww, 1)[0]]).to_int();
			}
			plan.push_back(entry);
		}
		return plan;
	}

	static Array angle_sorted(const Array &rows) {
		auto c = centroid(rows);
		double cx = c.first, cy = c.second;
		std::vector<std::pair<double, Variant>> v;
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary p = ((Dictionary)rows[i])["props"];
			v.push_back({ std::atan2(num(p["ymp"]) - cy, num(p["xmp"]) - cx), rows[i] });
		}
		std::stable_sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.first < b.first; });
		Array out;
		for (auto &e : v) {
			out.push_back(e.second);
		}
		return out;
	}
	static double angle_of(const Dictionary &row, double cx, double cy) {
		Dictionary p = row["props"];
		return std::atan2(num(p["ymp"]) + pnum(p, "hmp", 0) / 2 - cy, num(p["xmp"]) + pnum(p, "wmp", 0) / 2 - cx);
	}
	// sum(xs)/len(xs): exact for the ints rows usually hold, compensated for floats
	static std::pair<double, double> centroid(const Array &rows) {
		std::vector<double> xs, ys;
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary p = ((Dictionary)rows[i])["props"];
			xs.push_back(num(p["xmp"]));
			ys.push_back(num(p["ymp"]));
		}
		return { py::sum(xs) / (double)rows.size(), py::sum(ys) / (double)rows.size() };
	}

	std::vector<std::pair<Dictionary, Dictionary>> match_slot_pieces(const Array &ours, const Array &theirs, bool repeat) override {
		std::vector<std::pair<Dictionary, Dictionary>> pairs;
		if (ours.is_empty() || theirs.is_empty()) {
			return pairs;
		}
		Array a = angle_sorted(ours), b = angle_sorted(theirs);
		auto ac = centroid(a), bc = centroid(b);
		std::vector<double> bangs;
		for (int64_t i = 0; i < b.size(); i++) {
			bangs.push_back(angle_of(b[i], bc.first, bc.second));
		}
		for (int64_t i = 0; i < a.size(); i++) {
			if (i < b.size()) {
				pairs.push_back({ a[i], b[i] });
				continue;
			}
			if (!repeat) {
				break;
			}
			double ai = angle_of(a[i], ac.first, ac.second);
			int64_t j = 0;
			double best = 0;
			for (int64_t k = 0; k < b.size(); k++) {
				double d = std::fabs(py::mod(ai - bangs[k] + PI, 2 * PI) - PI);
				if (k == 0 || d < best) {
					best = d;
					j = k;
				}
			}
			pairs.push_back({ a[i], b[j] });
		}
		return pairs;
	}

	// rings: source_id -> (radius, period, cx, cy), in platform order
	std::vector<std::pair<Variant, std::array<int64_t, 4>>> payload_rings(int64_t course_index_, double start, double end) {
		std::vector<std::pair<Variant, std::array<int64_t, 4>>> found;
		Array platforms_ = pk.courses_at(course_index_)["platforms"];
		for (int64_t k = 0; k < platforms_.size(); k++) {
			Dictionary q = platforms_[k];
			Array commands = list(pget(q, "commands"));
			for (int64_t i = 0; i < commands.size(); i++) {
				Dictionary c = commands[i];
				double t = pnum(c, "t", 0.);
				if (!(start <= t && t < end)) {
					continue;
				}
				Dictionary m = sub(c, "modifyprops");
				if (!py::eq(pget(m, "property"), (int64_t)41)) {
					continue;
				}
				Dictionary e = sub(sub(m, "decoded"), "elliptical");
				if (!e.is_empty()) {
					std::array<int64_t, 4> v{ (int64_t)pnum(e, "radiusamp", 0), (int64_t)pnum(e, "period", 1), (int64_t)pnum(e, "xmp", 0), (int64_t)pnum(e, "ymp", 0) };
					auto f = std::find_if(found.begin(), found.end(), [&](auto &r) { return py::eq(r.first, q.get("source_id", Variant())); });
					if (f == found.end()) {
						found.push_back({ q.get("source_id", Variant()), v });
					} else {
						f->second = v;
					}
					break;
				}
			}
		}
		return found;
	}

	std::array<int64_t, 2> nova_ring_center(int64_t radius, const std::vector<std::array<int64_t, 4>> &base, String side) {
		Dictionary head_t = tmpl("6");
		Dictionary bounds = pk.scene["bounds"];
		double hx = num(head_t["xmp"]), hy = num(head_t["ymp"]), hr = hx + num(head_t["wmp"]), hb = hy + num(head_t["hmp"]);
		Dictionary nova = sub(pk.entities, "nova");
		int64_t maxr = 0;
		for (auto &q : base) {
			maxr = std::max(maxr, q[0]);
		}
		double reach = std::max((double)maxr, (double)(int64_t)(pnum(nova, "single_min_radius_px", 256) * 256));
		double gap = (double)(int64_t)(pnum(nova, "gap_px", 24) * 256);
		double left = INF, right = -INF, top = INF, bottom = -INF;
		for (auto &q : base) {
			left = std::min(left, (double)(q[2] - q[0]));
			right = std::max(right, (double)(q[2] + q[0]));
			top = std::min(top, (double)(q[3] - q[0]));
			bottom = std::max(bottom, (double)(q[3] + q[0]));
		}
		if (side != "U" && side != "R" && side != "D" && side != "L") {
			double sx = 0, sy = 0;
			for (auto &q : base) {
				sx += (double)q[2];
				sy += (double)q[3];
			}
			double dx = (sx / (double)base.size() - (hx + hr) / 2) / std::max(1., num(head_t["wmp"]));
			double dy = (sy / (double)base.size() - (hy + hb) / 2) / std::max(1., num(head_t["hmp"]));
			side = std::fabs(dx) > std::fabs(dy) ? (dx >= 0 ? "R" : "L") : (dy >= 0 ? "D" : "U");
		}
		if (fragment_width < 0) {
			Array courses_ = pk.courses();
			for (int64_t c = 0; c < courses_.size(); c++) {
				Array ps = ((Dictionary)courses_[c])["platforms"];
				for (int64_t i = 0; i < ps.size(); i++) {
					Dictionary p = ((Dictionary)ps[i])["props"];
					fragment_width = std::max(fragment_width, num(p["wmp"]));
					fragment_height = std::max(fragment_height, num(p["hmp"]));
				}
			}
		}
		double width = fragment_width, height = fragment_height;
		if (side == "U" || side == "D") {
			left = std::min(left, hx - reach);
			right = std::max(right, hr + reach);
			if (side == "U") {
				top = std::min(top, hy - 2 * reach - gap);
				bottom = hy - gap - height;
			} else {
				top = hb + gap;
				bottom = std::max(bottom, hb + 2 * reach + gap);
			}
		} else {
			top = std::min(top, hy - reach);
			bottom = std::max(bottom, hb + reach);
			if (side == "L") {
				left = std::min(left, hx - 2 * reach - gap);
				right = hx - gap - width;
			} else {
				left = hr + gap;
				right = std::max(right, hr + 2 * reach + gap);
			}
		}
		left = std::max(left, num(bounds["x"]) * 256) + (double)radius;
		right = std::min(right, (num(bounds["x"]) + num(bounds["w"])) * 256 - width) - (double)radius;
		top = std::max(top, num(bounds["y"]) * 256) + (double)radius;
		bottom = std::min(bottom, (num(bounds["y"]) + num(bounds["h"])) * 256 - height) - (double)radius;
		if (left > right || top > bottom) {
			return { base.back()[2], base.back()[3] };
		}
		int64_t x = rng.randint((int64_t)std::ceil(left), (int64_t)std::floor(right));
		int64_t y = rng.randint((int64_t)std::ceil(top), (int64_t)std::floor(bottom));
		return { x, y };
	}

	std::vector<std::array<int64_t, 4>> orbit_targets(const std::vector<std::pair<Variant, std::array<int64_t, 4>>> &rings, int64_t count, const String &side) {
		std::set<std::array<int64_t, 4>> unique;
		for (auto &r : rings) {
			unique.insert(r.second);
		}
		// sorted(set, key=radius): ties in radius fall back to the tuple order
		std::vector<std::array<int64_t, 4>> base(unique.begin(), unique.end());
		std::stable_sort(base.begin(), base.end(), [](auto &a, auto &b) { return a[0] < b[0]; });
		if (base.empty()) {
			return {};
		}
		Dictionary rules = sub(pk.entities, "nova");
		if (count == 1) {
			auto best = base[0];
			for (auto &q : base) {
				if (q[0] > best[0]) {
					best = q;
				}
			}
			int64_t minimum = (int64_t)(pnum(rules, "single_min_radius_px", 256) * 256);
			if (best[0] < minimum) {
				best[1] = py::round((double)best[1] * (double)minimum / (double)std::max((int64_t)1, best[0]));
				best[0] = minimum;
			}
			return { best };
		}
		std::vector<std::array<int64_t, 4>> targets(base.begin(), base.begin() + std::min((size_t)count, base.size()));
		int64_t missing = count - (int64_t)targets.size();
		if (missing > 0) {
			auto last = base.back();
			Array rp = rules.has("radius_px") ? (Array)rules["radius_px"] : arr({ (int64_t)88, (int64_t)130 });
			double low = std::min(num(rp[0]), num(rp[1])), high = std::max(num(rp[0]), num(rp[1]));
			high = std::max(1., std::min(high, (double)last[0] / 256. - pnum(rules, "gap_px", 24)));
			low = std::min(low, high);
			for (int64_t i = 0; i < missing; i++) {
				double r = missing == 1 ? high : high - (high - low) * (double)i / (double)(missing - 1);
				int64_t radius = py::round(r * 256);
				int64_t period = std::max((int64_t)1, py::round((double)last[1] * (double)radius / (double)std::max((int64_t)1, last[0])));
				auto c = nova_ring_center(radius, base, side);
				targets.push_back({ radius, period, c[0], c[1] });
			}
		}
		return targets;
	}

	void assign_nova_rings(Dictionary slot) override {
		auto rings = payload_rings(py::to_int(slot["course"]), num(slot["start"]), num(slot["end"]));
		if (rings.empty()) {
			return;
		}
		std::set<int64_t> radii;
		for (auto &r : rings) {
			radii.insert(r.second[0]);
		}
		int64_t count = slot.has("rings") ? py::to_int(slot["rings"]) : (int64_t)radii.size();
		auto targets = orbit_targets(rings, count, pget(slot, "side", ""));
		if (targets.empty()) {
			return;
		}
		std::vector<std::pair<Variant, std::array<int64_t, 4>>> order = rings;
		std::stable_sort(order.begin(), order.end(), [](auto &a, auto &b) {
			if (a.second[0] != b.second[0]) {
				return a.second[0] < b.second[0];
			}
			if (a.second[1] != b.second[1]) {
				return a.second[1] < b.second[1];
			}
			return py::less(a.first, b.first);
		});
		std::vector<std::vector<Variant>> buckets(targets.size());
		for (size_t i = 0; i < order.size(); i++) {
			buckets[i % targets.size()].push_back(order[i].first);
		}
		Dictionary mapping;
		for (size_t i = 0; i < buckets.size(); i++) {
			auto t = targets[i];
			for (size_t j = 0; j < buckets[i].size(); j++) {
				mapping[buckets[i][j]] = dict({ { "xmp", t[2] }, { "ymp", t[3] }, { "radius", t[0] }, { "period", t[1] },
						{ "pos", py::round((double)t[1] * (double)j / (double)std::max((size_t)1, buckets[i].size())) } });
			}
		}
		slot["orbit_map"] = mapping;
	}

	Variant synthesize_course() {
		Array plan = slot_plan();
		if (plan.is_empty()) {
			return pk.courses_at(nil(course_index) ? 0 : py::to_int(course_index));
		}
		std::string err;
		Dictionary course = compile_course(this, plan, Variant(), true, true, &err);
		if (!err.empty() && error.empty()) {
			error = err;
		}
		return course;
	}

	int64_t choose_course() {
		int64_t count = pk.courses().size();
		if (count <= 1) {
			return 0;
		}
		bool late = controller && controller->stage >= 3;
		Dictionary table = sub(pk.entities, "course_weights");
		Array weights = list(pget(table, late ? "late" : "early"));
		std::vector<double> w;
		if (weights.size() != count) {
			for (int64_t i = 0; i < count; i++) {
				w.push_back((double)(late ? 1 + i : count - i));
			}
		} else {
			for (int64_t i = 0; i < count; i++) {
				w.push_back(num(weights[i]));
			}
		}
		return rng.choices_weighted(w, 1)[0];
	}

	void shatter_scream() {
		Pt h = head_pos(room_time);
		Dictionary base = tmpl("6");
		Array screams = pk.programs["shatter_screams"];
		for (int64_t i = 0; i < screams.size(); i++) {
			profile_actor(screams[i], h[0] - num(base["xmp"]), h[1] - num(base["ymp"]));
		}
		batch.animprops(head_id, 3, 1254);
	}

	void platform_formed(const String &side, String mode = String()) {
		if (mode.is_empty()) {
			mode = current_mode;
		}
		if (generation < 2 || controller->stage == 5) {
			return;
		}
		if (mode == "nova") {
			return;
		}
		schedule(room_time + .45, "platform_stable", arr({ side, formation_epoch }), course_serial);
	}

	void platform_stable(const String &side, const Variant &epoch) {
		if (!nil(epoch) && py::to_int(epoch) != formation_epoch) {
			return;
		}
		schedule(room_time + .01, "vortex_birth", arr({ side, formation_epoch }), course_serial);
	}

	std::vector<int64_t> platforms_by_x() {
		std::vector<int64_t> rows(platforms.order);
		std::stable_sort(rows.begin(), rows.end(), [&](int64_t a, int64_t b) { return platforms.find(a)->pos(room_time)[0] < platforms.find(b)->pos(room_time)[0]; });
		return rows;
	}

	void vortex_birth(const String &side, const Variant &epoch) {
		if (!nil(epoch) && py::to_int(epoch) != formation_epoch) {
			return;
		}
		if (current_mode == "nova" || controller->stage == 5) {
			return;
		}
		Dictionary spec = pk.entities["hopper"];
		int64_t count = py::to_int(spec["formation_count"]);
		double complete_wave = std::max(5., pnum(spec, "first_hopper_s", 1.32) + (double)(count - 1) * num(spec["formation_spacing_s"]));
		if (room_time + complete_wave > active_platform_window_end) {
			return;
		}
		auto rows = platforms_by_x();
		if (rows.empty()) {
			return;
		}
		std::vector<std::pair<Array, int64_t>> spawn_points;
		for (int64_t n = 0; n < count; n++) {
			Row &row = *platforms.find(rows[std::min(rows.size() - 1, (size_t)((double)((n + 1) * (int64_t)rows.size()) / (double)(count + 1)))]);
			Pt p = row.pos(room_time);
			Dictionary q = py::deepcopy(pk.dynamic_templates["scboss.vortex"]);
			q["xmp"] = (int64_t)(p[0] + (num(row.props["wmp"]) - num(q["wmp"])) / 2);
			q["ymp"] = (int64_t)(p[1] - num(q["hmp"]) - 8192);
			Row &portal = profile_actor(dict({ { "vid", "scboss.vortex" }, { "props", q }, { "commands", Array() }, { "source_born", 0. } }), 0, 0, room_time);
			batch.animprops(portal.objid, 3, 1188);
			spawn_points.push_back({ arr({ py::to_int(q["xmp"]) + 8192, py::to_int(q["ymp"]) + 4096 }), portal.objid });
		}
		double delay = pnum(spec, "first_hopper_s", 1.32);
		for (int64_t n = 0; n < count; n++) {
			if (rng.random() >= pnum(spec, "portal_spawn_probability", .8)) {
				continue;
			}
			schedule(room_time + delay + (double)n * num(spec["formation_spacing_s"]), "hopper_birth",
					arr({ n, spawn_points[n].first, formation_epoch, spawn_points[n].second }), course_serial);
		}
		schedule(room_time + pnum(spec, "wave_period_s", 8.), "vortex_birth", arr({ side, formation_epoch }), course_serial);
	}

	void formation_hopper(int64_t n, const Variant &point, const Variant &epoch, const Variant &portal_id) {
		if (!nil(epoch) && py::to_int(epoch) != formation_epoch) {
			return;
		}
		if (!nil(portal_id) && !actors.has(py::to_int(portal_id))) {
			return;
		}
		Dictionary q = py::deepcopy(pk.programs["hopper_template"]);
		q["commands"] = Array();
		q.erase("observed_end");
		Dictionary p = q["props"];
		if (py::truthy(point)) {
			Array pt = point;
			p["xmp"] = (int64_t)num(pt[0]);
			p["ymp"] = (int64_t)num(pt[1]);
		} else {
			auto rows = platforms_by_x();
			if (rows.empty()) {
				return;
			}
			int64_t count = py::to_int(((Dictionary)pk.entities["hopper"])["formation_count"]);
			Row &row = *platforms.find(rows[std::min(rows.size() - 1, (size_t)py::floordiv((n + 1) * (int64_t)rows.size(), count + 1))]);
			Pt xy = row.pos(room_time);
			p["xmp"] = (int64_t)(xy[0] + (num(row.props["wmp"]) - num(p["wmp"])) / 2);
			p["ymp"] = (int64_t)(xy[1] - num(p["hmp"]) - 4096);
		}
		q["source_born"] = 0.;
		Row &actor = profile_actor(q);
		if (!nil(portal_id)) {
			actor.d["portal_id"] = portal_id;
			remove(py::to_int(portal_id), "INTERNAL");
		}
	}

	void begin_course(int64_t index) {
		course_serial += 1;
		int64_t serial = course_serial;
		course_index = index;
		course_age = room_time;
		Dictionary course = py::truthy(prepared_course) ? (Dictionary)prepared_course : (Dictionary)synthesize_course();
		prepared_course = Variant();
		course_plan = course;
		// BARSTEAK_SC_COURSE_TRACE=1 (checks): which course each one is
		static const bool course_trace = OS::get_singleton()->get_environment("BARSTEAK_SC_COURSE_TRACE") == "1";
		if (course_trace) {
			UtilityFunctions::print("SC_COURSE_TRACE index=", index, " hash=", String::num_uint64(uint64_t(course.hash()), 16),
				" duration=", course.get("duration_s", Variant()));
		}
		course_duration = num(course["duration_s"]);
		course_end = course_age + course_duration;
		std::vector<int64_t> old(platforms.order);
		platform_state = "orbit";
		generation = 1;
		batch.sound(7, "scboss.fracture");
		ledge_shake();
		for (int64_t id : old) {
			remove(id, "INTERNAL");
		}
		Array ps = course["platforms"];
		for (int64_t i = 0; i < ps.size(); i++) {
			profile_actor(py::deepcopy(ps[i]), 0, 0, room_time, true, serial);
		}
		Array attacks = course["attacks"];
		for (int64_t i = 0; i < attacks.size(); i++) {
			Dictionary a = attacks[i];
			if (a["vid"] == Variant("scboss.scream")) {
				continue;
			}
			schedule(course_age + num(a["t"]), "create", arr({ a, (int64_t)0, (int64_t)0 }), serial);
		}
		Array head_commands = course["head"];
		for (int64_t i = 0; i < head_commands.size(); i++) {
			schedule(course_age + num(((Dictionary)head_commands[i])["t"]), "head_command", arr({ head_commands[i] }), serial);
		}
		Array forms = course["formations"];
		for (int64_t i = 0; i < forms.size(); i++) {
			Dictionary f = forms[i];
			Dictionary entry = f.duplicate(false);
			entry["role"] = pget(f, "role", "coarse_" + String(f["side"]));
			entry["mode"] = pget(f, "mode", "normal");
			schedule(course_age + num(f["t"]), "flow", arr({ entry }), serial);
		}
	}

	void plan_second_shatter() {
		Dictionary course = !course_plan.is_empty() ? course_plan : pk.courses_at(py::to_int(course_index));
		if (!nil(pget(course, "second_shatter_s"))) {
			second_shatters = { course_age + num(course["second_shatter_s"]) };
		} else {
			Array forms = list(pget(course, "formations"));
			std::vector<String> seen;
			for (int64_t i = 0; i < forms.size(); i++) {
				String side = ((Dictionary)forms[i])["side"];
				if (seen.empty() && side != "U") {
					continue;
				}
				seen.push_back(side);
			}
			second_shatters.clear();
			if (seen.size() >= 6) {
				second_shatters.push_back(course_end);
			}
		}
		second_index = 0;
	}

	void step_second_shatter() {
		double t = room_time;
		while (second_index < second_shatters.size()) {
			if (t < second_shatters[second_index]) {
				return;
			}
			if (controller->stage == 3 || controller->stage == 4) {
				begin_fine();
				return;
			}
			second_index += 1;
		}
		if (t >= course_end && generation == 1) {
			if (controller->stage == 3 || controller->stage == 4) {
				begin_fine();
			} else {
				repeat_coarse();
			}
		}
	}

	void repeat_coarse() {
		Dictionary course = synthesize_course();
		double first_end = num(((Dictionary)((Array)course["formations"])[1])["t"]);
		course_serial += 1;
		int64_t serial = course_serial;
		course_age = room_time - first_end;
		course_plan = course;
		course_duration = num(course["duration_s"]);
		course_end = course_age + course_duration;
		Array live;
		for (int64_t id : platforms.order) {
			Row &r = *platforms.find(id);
			live.push_back(dict({ { "objid", id }, { "props", r.props } }));
		}
		for (auto &[ours, theirs] : match_slot_pieces(live, course["platforms"], true)) {
			Array commands = theirs["commands"];
			for (int64_t i = 0; i < commands.size(); i++) {
				Dictionary c = commands[i];
				if (num(c["t"]) >= first_end) {
					schedule(course_age + num(c["t"]), "command", arr({ ours["objid"], c, (int64_t)0, (int64_t)0 }), serial);
				}
			}
		}
		Array attacks = course["attacks"];
		for (int64_t i = 0; i < attacks.size(); i++) {
			Dictionary a = attacks[i];
			if (num(a["t"]) >= first_end) {
				schedule(course_age + num(a["t"]), "create", arr({ a, (int64_t)0, (int64_t)0 }), serial);
			}
		}
		Array forms = course["formations"];
		for (int64_t i = 1; i < forms.size(); i++) {
			schedule(course_age + num(((Dictionary)forms[i])["t"]), "flow", arr({ forms[i] }), serial);
		}
		plan_second_shatter();
	}

	double nearest_gap(Row &row, const Dictionary &spot) {
		Pt p = row.pos(room_time);
		double dx = p[0] - num(spot["xmp"]), dy = p[1] - num(spot["ymp"]);
		return dx * dx + dy * dy;
	}

	void begin_fine() {
		generation = 2;
		course_serial += 1;
		int64_t serial = course_serial;
		Dictionary programs_ = pk.programs;
		Array survivors = programs_["fine_platforms"];
		fine_loop_specs = survivors;
		has_fine_loop_specs = true;
		Array debris = list(pget(programs_, "fine_debris"));
		Array kills = list(pget(programs_, "fine_kills"));
		Array carry = list(pget(programs_, "fine_survivors"));
		batch.sound(7, "scboss.fracture");
		ledge_shake();
		std::vector<double> normal;
		Array fine_attacks = list(pget(programs_, "fine_attacks"));
		for (int64_t i = 0; i < fine_attacks.size(); i++) {
			Dictionary a = fine_attacks[i];
			if (a["vid"] == Variant("scboss.dshot")) {
				normal.push_back(num(a["t"]));
			}
		}
		double last_normal = normal.empty() ? 29.235 : *std::max_element(normal.begin(), normal.end());
		std::optional<double> departure;
		for (int64_t i = 0; i < survivors.size(); i++) {
			Dictionary q = survivors[i];
			Array commands = q["commands"];
			for (int64_t j = 0; j < commands.size(); j++) {
				Dictionary c = commands[j];
				double t = num(q["t"]) + num(c["t"]);
				if (py::eq(pget(sub(c, "modifyprops"), "property"), (int64_t)41) && t > last_normal && (!departure || t < *departure)) {
					departure = t;
				}
			}
		}
		course_duration = departure ? *departure : 31.609;
		shatter_scream();
		std::vector<int64_t> old(platforms.order);
		std::vector<int64_t> keep;
		for (int64_t i = 0; i < carry.size(); i++) {
			Dictionary spot = carry[i];
			std::optional<int64_t> best;
			double bd = 0;
			for (int64_t id : old) {
				if (std::find(keep.begin(), keep.end(), id) != keep.end()) {
					continue;
				}
				double d = nearest_gap(*platforms.find(id), spot);
				if (!best || d < bd) {
					best = id;
					bd = d;
				}
			}
			if (!best) {
				break;
			}
			keep.push_back(*best);
		}
		for (size_t i = 0; i < keep.size(); i++) {
			Array commands = list(pget((Dictionary)carry[(int64_t)i], "commands"));
			for (int64_t j = 0; j < commands.size(); j++) {
				Dictionary c = commands[j];
				if (num(c["t"]) < course_duration) {
					schedule(room_time + num(c["t"]), "command", arr({ keep[i], c, (int64_t)0, (int64_t)0 }), serial);
				}
			}
		}
		std::vector<int64_t> retire;
		for (int64_t id : old) {
			if (std::find(keep.begin(), keep.end(), id) == keep.end()) {
				retire.push_back(id);
			}
		}
		std::vector<std::pair<double, int64_t>> plan;
		for (int64_t i = 0; i < kills.size(); i++) {
			if (retire.empty()) {
				break;
			}
			Dictionary k = kills[i];
			size_t best = 0;
			double bd = 0;
			for (size_t r = 0; r < retire.size(); r++) {
				double d = nearest_gap(*platforms.find(retire[r]), k);
				if (r == 0 || d < bd) {
					best = r;
					bd = d;
				}
			}
			plan.push_back({ num(k["t"]), retire[best] });
			retire.erase(retire.begin() + (long)best);
		}
		double tail = kills.is_empty() ? 1.5 : num(((Dictionary)kills[kills.size() - 1])["t"]) + .55;
		for (int64_t id : retire) {
			plan.push_back({ tail, id });
		}
		for (auto &[when, id] : plan) {
			schedule(room_time + when, "remove", arr({ id, "INTERNAL" }), serial);
		}
		for (int64_t i = 0; i < survivors.size(); i++) {
			schedule(room_time + num(((Dictionary)survivors[i])["t"]), "create_platform", arr({ survivors[i], (int64_t)0, (int64_t)0 }), serial);
		}
		for (int64_t i = 0; i < debris.size(); i++) {
			schedule(room_time + num(((Dictionary)debris[i])["t"]), "create_platform", arr({ debris[i], (int64_t)0, (int64_t)0 }), serial);
		}
		for (int64_t i = 0; i < fine_attacks.size(); i++) {
			Dictionary a = fine_attacks[i];
			if (a["vid"] == Variant("scboss.scream") || a["vid"] == Variant("scboss.vortex") || a["vid"] == Variant("scboss.hopper")) {
				continue;
			}
			if (num(a["t"]) >= course_duration) {
				continue;
			}
			schedule(room_time + num(a["t"]), "create", arr({ a, (int64_t)0, (int64_t)0 }), serial);
		}
		flow_role = "rise2";
		current_mode = "normal";
		flow_side = "U";
		formation_epoch += 1;
		double settled = (normal.empty() ? 12.549 : *std::min_element(normal.begin(), normal.end())) - .32;
		platform_transition_until = room_time + settled;
		schedule(room_time + settled, "fine_settled", arr({ dict({ { "side", "U" }, { "mode", "normal" } }) }), serial);
		platform_state = "orbit";
		course_end = room_time + course_duration;
		active_platform_window_end = course_end;
		final_unlock_at = INF;
	}

	void loop_fine() {
		if (!has_fine_loop_specs || fine_loop_specs.is_empty()) {
			platform_state = "final";
			return;
		}
		Array rolled = slot_plan();
		Array plan;
		if (rolled.size() == 6) {
			plan = arr({ rolled[5], rolled[2], rolled[3], rolled[4] });
		} else {
			for (int64_t i = 1; i < std::min((int64_t)5, rolled.size()); i++) {
				plan.push_back(rolled[i]);
			}
		}
		if (plan.is_empty()) {
			return;
		}
		Array live;
		for (int64_t id : platforms.order) {
			Row &row = *platforms.find(id);
			Pt p = row.pos(room_time);
			Dictionary props = row.props.duplicate(false);
			props["xmp"] = (int64_t)p[0];
			props["ymp"] = (int64_t)p[1];
			live.push_back(dict({ { "vid", row.vid }, { "props", props }, { "commands", Array() }, { "source_id", id }, { "source_born", 0. } }));
		}
		std::string err;
		Dictionary course = compile_course(this, plan, live, false, false, &err);
		if (!err.empty()) {
			error = err;
			return;
		}
		Dictionary right = ((Array)course["formations"])[0];
		if (std::isinf(final_unlock_at)) {
			final_unlock_at = room_time + num(right["attack_t"]) + (num(right["end_t"]) - num(right["attack_t"])) * .5;
		}
		course_serial += 1;
		int64_t serial = course_serial;
		Dictionary byid;
		Array ps = course["platforms"];
		for (int64_t i = 0; i < ps.size(); i++) {
			byid[((Dictionary)ps[i])["source_id"]] = ps[i];
		}
		for (int64_t id : platforms.order) {
			Array commands = ((Dictionary)byid[id])["commands"];
			for (int64_t i = 0; i < commands.size(); i++) {
				Dictionary c = commands[i];
				schedule(room_time + num(c["t"]), "command", arr({ id, c, (int64_t)0, (int64_t)0 }), serial);
			}
		}
		Array attacks = course["attacks"];
		for (int64_t i = 0; i < attacks.size(); i++) {
			Dictionary a = attacks[i];
			if (a["vid"] == Variant("scboss.hopper") || a["vid"] == Variant("scboss.vortex")) {
				continue;
			}
			schedule(room_time + num(a["t"]), "create", arr({ a, (int64_t)0, (int64_t)0 }), serial);
		}
		Array forms = course["formations"];
		for (int64_t i = 0; i < forms.size(); i++) {
			Dictionary f = forms[i];
			Dictionary entry = f.duplicate(false);
			entry["settle_at"] = room_time + num(f["settle_t"]);
			schedule(room_time + num(f["t"]), "flow", arr({ entry }), serial);
		}
		course_duration = num(course["duration_s"]);
		course_end = room_time + course_duration;
		course_plan = course;
		course_age = room_time;
	}

	void lock_final() {
		final_started = room_time;
		course_serial += 1;
		platform_state = "final_move";
		flow_role = "final_down";
		formation_epoch += 1;
		Array final = pk.programs["final_platforms"];
		std::vector<int64_t> old(platforms.order);
		std::stable_sort(old.begin(), old.end(), [&](int64_t a, int64_t b) { return platforms.find(a)->pos(room_time)[0] < platforms.find(b)->pos(room_time)[0]; });
		std::vector<Dictionary> targets_;
		for (int64_t i = 0; i < final.size(); i++) {
			targets_.push_back(final[i]);
		}
		std::stable_sort(targets_.begin(), targets_.end(), [](const Dictionary &a, const Dictionary &b) { return num(a["xmp"]) < num(b["xmp"]); });
		for (size_t i = old.size(); i < targets_.size(); i++) {
			Dictionary q = targets_[i].duplicate(false);
			if (!old.empty()) {
				Pt p = platforms.find(old.back())->pos(room_time);
				q["xmp"] = (int64_t)p[0];
				q["ymp"] = (int64_t)p[1];
			}
			Row &row = profile_actor(dict({ { "vid", targets_[i]["vid"] }, { "props", q }, { "commands", Array() }, { "source_born", 0. } }), 0, 0, std::nullopt, true);
			old.push_back(row.objid);
		}
		for (size_t i = targets_.size(); i < old.size(); i++) {
			remove(old[i], "INTERNAL");
		}
		if (old.size() > targets_.size()) {
			old.resize(targets_.size());
		}
		if (live_hp) {
			final_paths(old, targets_);
			return;
		}
		double distance = 0;
		for (size_t i = 0; i < old.size(); i++) {
			distance = std::max(distance, dist(platforms.find(old[i])->pos(room_time), { num(targets_[i]["xmp"]), num(targets_[i]["ymp"]) }));
		}
		double duration = std::max(1.5, distance / (MAX_PLATFORM_SPEED_PX_S * 256.));
		for (size_t i = 0; i < old.size(); i++) {
			Row &row = *platforms.find(old[i]);
			Dictionary p = targets_[i];
			row.props["vid"] = p["vid"];
			row.props["wmp"] = p["wmp"];
			row.props["hmp"] = p["hmp"];
			row.vid = p["vid"];
			batch.props(row.objid, dict({ { "VID", p["vid"] }, { "WMP", p["wmp"] }, { "HMP", p["hmp"] } }));
			Dictionary c = dict({ { "modifyprops", dict({ { "property", (int64_t)41 },
												 { "decoded", dict({ { "to", dict({ { "xmp", p["xmp"] }, { "ymp", p["ymp"] }, { "dt", (int64_t)std::ceil(duration * 1000.) } }) } }) } }) } });
			command(row.objid, c, 0, 0, room_time);
		}
		next_bombs.reset();
		schedule(room_time + duration, "final_locked", Array(), course_serial);
	}

	// The game's runs: the pieces' way into the phase-5 line as the original
	// server sends it. USER-REPORTED (2026-11-13, via the main session): "The
	// way in which the platforms in sc enter the last stage is very off" -- the
	// reference moved every piece in one straight line to its slot in the
	// line's order, through the boss, in ~1.7 s. MEASURED (the nine raid
	// recordings, ~/Desktop/untitled folder/scboss_*.jsonl; 967 pieces;
	// research/docs/SC_BOSS_FINAL_LINE_2026-11-13.md): 0.16-0.30 s into phase 5
	// every piece gets a waypoint path at a constant 152.6 lpx/s, no ease:
	// - a piece above the boss (y < 700, x 560-810 lpx) first slides level to a
	//   column beside it: right (x 838-872) from left of x 720, left (x
	//   512-557) from right of it;
	// - then straight down (or up) to 16-52 lpx under the line;
	// - then across into its slot, slots dealt at random (rank correlation
	//   -0.13 ... 0.22 between where a piece drops and where it ends).
	// The line is whole 5.9-8.4 s after the rumble.
	void final_paths(const std::vector<int64_t> &pieces, const std::vector<Dictionary> &targets) {
		const double LPX = 512., SPEED = 152.6 * LPX, LINE_Y = 1120. * LPX;
		PyRandom paths(seed ^ 0x5CF1A1);
		std::vector<size_t> slot(pieces.size());
		for (size_t i = 0; i < slot.size(); i++) {
			slot[i] = i;
		}
		for (size_t i = slot.size(); i > 1; i--) {
			std::swap(slot[i - 1], slot[(size_t)paths.randrange(0, (int64_t)i)]);
		}
		double duration = 0;
		for (size_t i = 0; i < pieces.size(); i++) {
			Row &row = *platforms.find(pieces[i]);
			const Dictionary &p = targets[slot[i]];
			row.props["vid"] = p["vid"];
			row.props["wmp"] = p["wmp"];
			row.props["hmp"] = p["hmp"];
			row.vid = p["vid"];
			batch.props(row.objid, dict({ { "VID", p["vid"] }, { "WMP", p["wmp"] }, { "HMP", p["hmp"] } }));
			Pt at = row.pos(room_time);
			std::vector<Pt> path;
			if (at[1] < 700. * LPX && at[0] >= 560. * LPX && at[0] <= 810. * LPX) {
				double column = at[0] < 720. * LPX ? paths.uniform(838., 872.) : paths.uniform(512., 557.);
				path.push_back({ std::round(column * LPX), at[1] });
			}
			double x = path.empty() ? at[0] : path.back()[0];
			path.push_back({ x, std::round(LINE_Y + paths.uniform(16., 52.) * LPX) });
			path.push_back({ num(p["xmp"]), num(p["ymp"]) });
			Array points;
			Pt last = at;
			double total = 0;
			for (const Pt &q : path) {
				int64_t dt = std::max((int64_t)1, (int64_t)std::ceil(dist(last, q) / SPEED * 1000.));
				total += (double)dt / 1000.;
				points.push_back(dict({ { "xmp", (int64_t)q[0] }, { "ymp", (int64_t)q[1] }, { "dt", dt } }));
				last = q;
			}
			duration = std::max(duration, total);
			command(row.objid, dict({ { "modifyprops", dict({ { "property", (int64_t)41 }, { "decoded", dict({ { "waypoint", dict({ { "points", points }, { "loop", false } }) } }) } }) } }), 0, 0, room_time);
		}
		next_bombs.reset();
		schedule(room_time + std::max(1.5, duration), "final_locked", Array(), course_serial);
	}

	void bomb_wave() {
		Array bombs = pk.programs["final_bombs"];
		Dictionary portal_data = pk.final_portals;
		double offset = 0;
		Array portals = list(pget(portal_data, "portals"));
		if (!platforms.order.empty() && !portals.is_empty()) {
			double left = INF, right = -INF;
			for (int64_t id : platforms.order) {
				Row &r = *platforms.find(id);
				Pt p = r.pos(room_time);
				left = std::min(left, p[0]);
				right = std::max(right, p[0] + num(r.props["wmp"]));
			}
			double a = INF, b = -INF;
			for (int64_t i = 0; i < portals.size(); i++) {
				Dictionary p = ((Dictionary)portals[i])["props"];
				a = std::min(a, num(p["xmp"]));
				b = std::max(b, num(p["xmp"]) + num(p["wmp"]));
			}
			offset = (left + right - a - b) / 2.;
		}
		if (!final_portal_offset) {
			final_portal_offset = offset;
		} else {
			offset = *final_portal_offset;
		}
		if (final_portal_ids.empty()) {
			for (int64_t i = 0; i < portals.size(); i++) {
				Row &row = profile_actor(portals[i], offset);
				final_portal_ids.push_back(row.objid);
			}
		}
		double delay = pnum(portal_data, "bomb_delay_s", 0.);
		for (int64_t i = 0; i < bombs.size(); i++) {
			schedule(room_time + delay, "create", arr({ bombs[i], offset, (int64_t)0 }));
		}
	}

	// ----------------------------------------------------------- squids

	Squid squid_row(int64_t objid, double x, double y, double born) {
		Squid s;
		s.objid = objid;
		s.x = s.home_x = x;
		s.y = s.home_y = y;
		s.born = born;
		s.active_at = born + 2.;
		s.move_at = born + 2. + 2.32;
		s.hp = py::to_int(pget(sub(pk.entities, "squid"), "hp", (int64_t)1500));
		s.next_shoot = born + 2. + 1.314;
		s.phase = (double)py::mod(objid, (int64_t)7) * .4;
		s.motion = NativeMotion(x, y);
		return s;
	}

	void spawn_pair(double at) {
		Array flights = pk.programs["flights"];
		int64_t n = rng.randrange(0, flights.size() / 2) * 2;
		Pt h = head_pos(at);
		Dictionary base = tmpl("6");
		double dx = h[0] - num(base["xmp"]), dy = h[1] - num(base["ymp"]);
		std::vector<Dictionary> chosen = { flights[n], flights[n + 1] };
		Dictionary patterns = pk.spawn_patterns;
		Array pflights = list(pget(patterns, "flights"));
		if (!pflights.is_empty()) {
			String sector = flow_side;
			if (sector == "LR") {
				sector = rng.choice_index(2) == 0 ? "L" : "R";
			}
			if (at < platform_transition_until && !platforms.order.empty()) {
				std::vector<double> xs, ys;
				for (int64_t id : platforms.order) {
					Pt p = platforms.find(id)->pos(at);
					xs.push_back(p[0]);
					ys.push_back(p[1]);
				}
				double sx = py::sum(xs), sy = py::sum(ys);
				double cx = sx / (double)platforms.size() - h[0] - 61440, cy = sy / (double)platforms.size() - h[1] - 107520;
				String actual = std::fabs(cx) >= std::fabs(cy) ? (cx > 0 ? "R" : "L") : (cy > 0 ? "D" : "U");
				sector = rng.choice_index(2) == 0 ? actual : sector;
			}
			Dictionary counts = patterns["counts"];
			Dictionary weights = counts.has(sector) && py::truthy(counts[sector]) ? (Dictionary)counts[sector] : (Dictionary)counts["U"];
			Array sectors = weights.keys();
			std::vector<double> w;
			for (int64_t i = 0; i < sectors.size(); i++) {
				w.push_back(num(weights[sectors[i]]));
			}
			chosen.clear();
			for (int emitter = 0; emitter < 2; emitter++) {
				String desired = sectors[rng.choices_weighted(w, 1)[0]];
				std::vector<Dictionary> pool, half;
				for (int64_t i = 0; i < pflights.size(); i++) {
					Dictionary f = pflights[i];
					if (f["side"] == Variant(desired)) {
						pool.push_back(f);
					}
				}
				for (auto &f : pool) {
					if ((num(((Dictionary)f["props"])["xmp"]) < 364544) == (emitter == 0)) {
						half.push_back(f);
					}
				}
				if (!half.empty()) {
					pool = half;
				}
				if (!pool.empty()) {
					chosen.push_back(dict({ { "props", pool[rng.choice_index((int64_t)pool.size())]["props"] } }));
				}
			}
		}
		for (auto &profile : chosen) {
			Dictionary p = translate(profile["props"], dx, dy);
			// r4's EliteScBossPack: the markers' flights x squid_speed
			if (elite && py::truthy(pget(p, "move"))) {
				p["move"] = scale_move(p["move"], mod("squid_speed"));
			}
			int64_t i = alloc();
			batch.create(i, normalize("Properties", p));
			if (py::truthy(pget(p, "move"))) {
				batch.modify(i, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", normalize("Properties_Move", p["move"]));
			}
			batch.sound(i, "scboss.summon");
			Squid row = squid_row(i, num(p["xmp"]), num(p["ymp"]), at);
			if (py::truthy(pget(p, "move"))) {
				row.motion.set(p["move"], at);
			}
			squids.set(i, row);
		}
	}

	void repair_squid(int64_t victim) {
		Squid s;
		squids.pop(victim, &s);
		int64_t i = alloc();
		std::string err;
		Dictionary p = pk.wire_props("scboss.summons", &err, *layouts);
		p["xmp_"] = (int64_t)s.x;
		p["ymp_"] = (int64_t)s.y;
		p["hitpoints_"] = std::max((int64_t)1, s.hp);
		p["invulnerable_"] = false;
		p["damage_"] = pget(sub(pk.entities, "squid"), "damage", (int64_t)20);
		batch.create(i, p);
		s.objid = i;
		squids.set(i, s);
	}

	std::optional<double> aggro_radius() {
		Variant r = pget(sub(pk.entities, "squid"), "aggro_radius_mp");
		return nil(r) ? std::nullopt : std::optional<double>(num(r));
	}

	void squid_shots(int64_t objid, double at) {
		Squid *s = squids.find(objid);
		if (s == nullptr || !s->active || controller->state == "done") {
			return;
		}
		Dictionary spec = sub(pk.entities, "squid");
		Pt origin{ s->x + 12288, s->y + 12288 };
		const PlayerState *target = nearest(origin, aggro_radius());
		if (target == nullptr) {
			return;
		}
		Pt tc = center(target);
		double angle = std::atan2(tc[1] - origin[1], tc[0] - origin[0]);
		std::vector<double> spread;
		Array sd = list(pget(spec, "spread_degrees"));
		if (sd.is_empty()) {
			spread = { 0. };
		} else {
			for (int64_t i = 0; i < sd.size(); i++) {
				spread.push_back(num(sd[i]));
			}
		}
		Dictionary weights = sub(spec, "shot_count_weights");
		if (!weights.is_empty()) {
			std::vector<int64_t> counts;
			Array wk = weights.keys();
			for (int64_t i = 0; i < wk.size(); i++) {
				counts.push_back(String(wk[i]).to_int());
			}
			std::sort(counts.begin(), counts.end());
			std::vector<double> w;
			for (int64_t c : counts) {
				w.push_back(num(weights[String::num_int64(c)]));
			}
			int64_t count = counts[rng.choices_weighted(w, 1)[0]];
			double spacing = pnum(spec, "spread_step_degrees", 12.);
			spread.clear();
			for (int64_t i = 0; i < count; i++) {
				spread.push_back(((double)i - (double)(count - 1) / 2.) * spacing);
			}
		}
		for (double deg : spread) {
			double turn = radians(deg);
			Dictionary p = py::deepcopy(pk.dynamic_templates["scboss.sshot"]);
			p["xmp"] = (int64_t)(origin[0] - 2560);
			p["ymp"] = (int64_t)(origin[1] - 2560);
			p["pose"] = (int64_t)1;
			p["draw"] = true;
			p["animprops"] = dict({ { "animid", (int64_t)5 }, { "time", (int64_t)528 } });
			double speed = num(spec["shot_speed_mp_s"]);
			p["move"] = dict({ { "vel", dict({ { "xvel", (int64_t)(std::cos(angle + turn) * speed / MP_PER_WIRE_VELOCITY_SECOND) },
												 { "yvel", (int64_t)(std::sin(angle + turn) * speed / MP_PER_WIRE_VELOCITY_SECOND) } }) } });
			profile_actor(dict({ { "vid", "scboss.sshot" }, { "props", p }, { "commands", Array() }, { "source_born", 0. } }), 0, 0, at);
			batch.sound(next_objid, "scboss.sshot");
		}
	}

	void next_leg(Squid &s, double t, const Dictionary &spec, const PlayerState *target) {
		bool vertical = t < num(s.gait["hold_until"]);
		Array curves = pk.squid_calibration["speed_curves"];
		Dictionary curve_ = curves[rng.choice_index(curves.size())];
		double duration = num(curve_["duration"]);
		Variant destination;
		double ux, uy;
		if (vertical) {
			duration = std::min(duration, num(s.gait["hold_until"]) - t);
			ux = 0.;
			uy = num(s.gait["sign"]);
		} else if (false && live_hp) {
			// OFF since 2026-11-22 (USER-REPORTED: "Players reported that the
			// squid ai is much worse now. Revert back to what it was like
			// before"): the snap51 wander (wander_heading) made the squids
			// drift at random instead of hunting; every leg aims at the
			// nearest player again, as before snap51.
			Pt u = wander_heading(s, target, curve_distance(curve_));
			ux = u[0];
			uy = u[1];
		} else if (target != nullptr) {
			Pt d = squid_destination(s, center(target));
			destination = arr({ d[0], d[1] });
			double dx = d[0] - (s.x + 12288), dy = d[1] - (s.y + 12288);
			double distance = py::hypot(dx, dy);
			if (distance > 16 * 256) {
				ux = dx / distance;
				uy = dy / distance;
			} else {
				ux = uy = 0.;
			}
		} else {
			ux = uy = 0.;
		}
		Array speeds = curve_["speeds"], times;
		for (int64_t i = 0; i < speeds.size(); i++) {
			times.push_back(((Array)speeds[i])[0]);
		}
		s.leg = dict({ { "until", t + duration }, { "start", t }, { "duration", duration }, { "curve", curve_ }, { "ux", ux }, { "uy", uy }, { "target", destination },
				{ "origin", arr({ s.x + 12288, s.y + 12288 }) }, { "times", times }, { "vx", 0. }, { "vy", 0. } });
	}

	// The distance (mp) a recorded leg's speed curve covers over its duration.
	static double curve_distance(const Dictionary &curve_) {
		Array sp = curve_["speeds"];
		double d = 0.;
		for (int64_t i = 1; i < sp.size(); i++) {
			Array a = sp[i - 1], b = sp[i];
			d += (num(a[1]) + num(b[1])) * .5 * (num(b[0]) - num(a[0]));
		}
		if (!sp.is_empty()) {
			Array last = sp[sp.size() - 1];
			d += num(last[1]) * std::max(0., num(curve_["duration"]) - num(last[0]));
		}
		return d;
	}

	// A wandering squid's next straight leg, game runs only. The source aims
	// every leg at the nearest player's position and stops there ("a live
	// reconstruction required by the user, not a decoded AI field", its own
	// squid-calibration.json); solo, that stacks every squid on the one
	// player (probe 2026-11-21: nearest-squid distance median 1 px, 77-93 %
	// overlapping). USER-REPORTED: "they clump together too much".
	//   MEASURED, the raid recordings' squids (SC_BOSS_MEASURED.md §11,
	//   sc_boss_mechanics.txt): heading toward the nearest player cos 0.129
	//   (sd 0.40, ~0.14-0.17 at every distance); straight legs (turning
	//   median 0); after the vertical window still mostly vertical (|vy|
	//   median 47 px/s, |vx| 15); nearest other squid median 235-275 px, 2-3 %
	//   within 48 px. The solo video's squids drift toward the player at
	//   heading cos ~0.2 (SC_BOSS_VIDEO_2026-11-09.md §3).
	//   INFERRED: a random heading, vertical-weighted (x scaled 0.45),
	//   accepted with probability (1 + c cos) / (1 + c) toward the player
	//   (c = 0.26: mean cos 0.13), c = 1 beyond 600 px so a solo fight's adds
	//   stay in it; of 5 such headings the one whose leg ends farthest from
	//   the other squids and inside the boss's area (x -150..1650, y
	//   200..1600) wins.
	Pt wander_heading(const Squid &s, const PlayerState *target, double leg_mp) {
		const double cx = s.x + 12288, cy = s.y + 12288, LPX = 512.;
		double tux = 0., tuy = 0., td = 0.;
		if (target != nullptr) {
			Pt c = center(target);
			td = std::hypot(c[0] - cx, c[1] - cy);
			if (td > 1.) {
				tux = (c[0] - cx) / td;
				tuy = (c[1] - cy) / td;
			}
		}
		double bias = td > 600. * LPX ? 1. : .26;
		std::vector<Pt> others;
		for (int64_t id : squids.order) {
			const Squid *o = squids.find(id);
			if (o == nullptr || o->objid == s.objid) {
				continue;
			}
			double ox = o->x + 12288, oy = o->y + 12288;
			others.push_back({ ox, oy });
			if (o->active && o->leg.has("ux")) {
				double left = std::max(0., std::min(3., num(o->leg.get("until", 0.)) - room_time));
				others.push_back({ ox + num(o->leg["ux"]) * 56. * LPX * left, oy + num(o->leg["uy"]) * 56. * LPX * left });
			}
		}
		const double X0 = -150. * LPX, X1 = 1650. * LPX, Y0 = 200. * LPX, Y1 = 1600. * LPX, SPREAD = 160. * LPX;
		std::optional<Pt> best;
		double best_score = 0.;
		int accepted = 0;
		for (int tries = 0; tries < 60 && accepted < 5; tries++) {
			double a = wander_rng.random() * 2. * PI;
			double ux = std::cos(a) * .45, uy = std::sin(a);
			double n = std::hypot(ux, uy);
			ux /= n;
			uy /= n;
			if (wander_rng.random() * (1. + bias) > 1. + bias * (ux * tux + uy * tuy)) {
				continue;
			}
			accepted += 1;
			double ex = cx + ux * leg_mp, ey = cy + uy * leg_mp;
			double score = 4. * (std::max(0., X0 - ex) + std::max(0., ex - X1) + std::max(0., Y0 - ey) + std::max(0., ey - Y1));
			for (const Pt &o : others) {
				score += std::max(0., SPREAD - std::hypot(ex - o[0], ey - o[1]));
			}
			if (!best || score < best_score) {
				best = Pt{ ux, uy };
				best_score = score;
			}
		}
		if (!best) {
			return { tux, tuy };
		}
		return *best;
	}

	void squid_move(Squid &s, double t, double dt, const Dictionary &spec, const PlayerState *target) {
		if (t >= num(s.leg["until"])) {
			next_leg(s, t, spec, target);
		}
		Dictionary leg = s.leg;
		Array points = ((Dictionary)leg["curve"])["speeds"];
		double age = std::max(0., t - num(leg["start"]));
		Array times = leg["times"];
		int64_t index = 0;
		while (index < times.size() && num(times[index]) <= age) {
			index += 1;
		}
		index = std::min(points.size() - 1, index);
		double speed;
		if (index) {
			Array a = points[index - 1], b = points[index];
			double f = std::max(0., std::min(1., (age - num(a[0])) / std::max(1e-6, num(b[0]) - num(a[0]))));
			speed = num(a[1]) + (num(b[1]) - num(a[1])) * f;
		} else {
			speed = num(((Array)points[0])[1]);
		}
		speed = std::min(speed, 175 * 256.) * pnum(spec, "movement_speed_multiplier", 1.);
		double ux = num(leg["ux"]), uy = num(leg["uy"]);
		if (py::truthy(leg["target"])) {
			Array tg = leg["target"];
			double dx = num(tg[0]) - (s.x + 12288), dy = num(tg[1]) - (s.y + 12288);
			double remaining = dx * ux + dy * uy;
			if (remaining <= 16 * 256) {
				speed = 0.;
				leg["until"] = std::min(num(leg["until"]), t + .1);
			} else {
				speed = std::min(speed, std::sqrt(2 * std::min(num(spec["accel_x_mp_s2"]), num(spec["accel_y_mp_s2"])) * (remaining - 16 * 256)));
			}
		}
		leg["vx"] = ux * speed;
		leg["vy"] = uy * speed;
		double step_x = pnum(spec, "accel_x_mp_s2", 150. * 256) * dt, step_y = pnum(spec, "accel_y_mp_s2", 400. * 256) * dt;
		s.vx += std::max(-step_x, std::min(step_x, num(leg["vx"]) - s.vx));
		s.vy += std::max(-step_y, std::min(step_y, num(leg["vy"]) - s.vy));
		double nx = s.x + s.vx * dt, ny = s.y + s.vy * dt;
		Variant blocked = squid_solid_collision(s, nx, ny);
		if (blocked == Variant("x")) {
			s.vx = 0.;
			leg["until"] = std::min(num(leg["until"]), t + .15);
		} else if (blocked == Variant("y")) {
			s.vy = 0.;
			leg["vy"] = 0.;
			leg["until"] = std::min(num(leg["until"]), t + .15);
		}
		s.x = nx;
		s.y = ny;
		s.home_x = nx;
		s.home_y = ny;
		s.motion.correct(nx, ny, t);
		bool force = !nil(blocked) && !(blocked == s.last_blocked);
		sync_position(s.objid, s.next_position_sync, nx, ny, force);
		s.last_blocked = blocked;
	}

	void sync_position(int64_t objid, double &next_sync, double x, double y, bool force) {
		if (force || room_time + 1e-9 >= next_sync) {
			batch.move_to(objid, (int64_t)x, (int64_t)y, (int64_t)50);
			next_sync = room_time + .05;
		}
	}

	std::vector<Box> squid_boxes() {
		std::vector<Box> boxes;
		for (int64_t id : platforms.order) {
			Row &p = *platforms.find(id);
			if (!py::eq(pget(p.props, "terraintype"), (int64_t)1)) {
				continue;
			}
			Pt q = p.pos(room_time);
			boxes.push_back({ q[0], q[1], pnum(p.props, "wmp", 0), pnum(p.props, "hmp", 0) });
		}
		if (platform_state == "initial" && pk.templates.has("12")) {
			Dictionary base = tmpl("12");
			boxes.push_back({ num(base["xmp"]), num(base["ymp"]), num(base["wmp"]), num(base["hmp"]) });
		}
		return boxes;
	}

	Variant squid_solid_collision(const Squid &s, double &nx, double &ny) {
		double ox = s.x, oy = s.y;
		Variant blocked;
		std::array<double, 2> size{ s.wmp, s.hmp };
		for (auto &box : squid_boxes()) {
			auto hit = sweep({ ox, oy }, { nx, ny }, size, box);
			if (!hit) {
				continue;
			}
			Pt p = stop_at_face({ nx, ny }, size, box, hit->second);
			nx = p[0];
			ny = p[1];
			blocked = hit->second[0] ? "x" : "y";
		}
		return blocked;
	}

	Pt squid_destination(const Squid &s, Pt target) {
		std::array<double, 2> size{ s.wmp, s.hmp };
		double w = size[0], h = size[1];
		Pt start{ s.x, s.y }, end{ target[0] - w / 2, target[1] - h / 2 };
		auto boxes = solid_boxes();
		std::optional<std::pair<double, Box>> first;
		for (auto &box : boxes) {
			auto hit = sweep(start, end, size, box);
			if (hit && (!first || hit->first < first->first)) {
				first = std::make_pair(hit->first, box);
			}
		}
		if (!first) {
			return target;
		}
		Box box = first->second;
		double gap = 512.;
		Pt corners[4] = { { box[0] - w - gap, box[1] - h - gap }, { box[0] + box[2] + gap, box[1] - h - gap }, { box[0] - w - gap, box[1] + box[3] + gap },
			{ box[0] + box[2] + gap, box[1] + box[3] + gap } };
		std::optional<Pt> best;
		double bd = 0;
		for (auto &p : corners) {
			bool visible = true;
			for (auto &b : boxes) {
				if (sweep(start, p, size, b)) {
					visible = false;
					break;
				}
			}
			if (!visible) {
				continue;
			}
			double d = dist(start, p) + dist(p, end);
			if (!best || d < bd) {
				best = p;
				bd = d;
			}
		}
		if (!best) {
			return target;
		}
		return { (*best)[0] + w / 2, (*best)[1] + h / 2 };
	}

	// ----------------------------------------------------------- actors

	void actors_step(double dt) {
		double t = room_time;
		Dictionary spec = sub(pk.entities, "squid");
		for (int64_t i : std::vector<int64_t>(squids.order)) {
			Squid *sp = squids.find(i);
			if (sp == nullptr) {
				continue;
			}
			Squid &s = *sp;
			if (!s.active) {
				Vec2d q = s.motion.position(t);
				double nx = q.x, ny = q.y;
				Variant blocked = squid_solid_collision(s, nx, ny);
				if (py::truthy(blocked)) {
					s.motion.correct(nx, ny, t);
					batch.modify(i, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", Dictionary());
					batch.move_to(i, (int64_t)nx, (int64_t)ny, (int64_t)50);
				}
				s.x = nx;
				s.y = ny;
			}
			if (!s.active && t >= s.active_at) {
				s.active = true;
				Vec2d q = s.motion.position(t);
				s.x = q.x;
				s.y = q.y;
				s.home_x = s.x;
				s.home_y = s.y;
				s.move_at = t + rng.uniform(2.26, 2.40);
				const PlayerState *target = nearest({ s.x + 12288, s.y + 12288 }, aggro_radius());
				double sign = target != nullptr ? (center(target)[1] > s.y + 12288 ? 1. : -1.) : (rng.choice_index(2) == 0 ? -1. : 1.);
				double hold = s.move_at + rng.uniform(3.3, 4.0);
				s.gait = dict({ { "start", s.move_at }, { "hold_until", hold }, { "sign", sign } });
				s.has_gait = true;
				s.vx = 0.;
				s.vy = 0.;
				s.leg = dict({ { "until", s.move_at }, { "vx", 0. }, { "vy", 0. } });
				next_leg(s, s.move_at, spec, target);
				s.motion.correct(s.x, s.y, t);
				batch.modify(i, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", Dictionary());
				batch.modify(i, "VID", Variant(), Variant(), "scboss.summons");
				batch.props(i, dict({ { "OWNERTYPE", (int64_t)2 }, { "DAMAGE", pget(spec, "damage", (int64_t)20) }, { "HITPOINTS", pget(spec, "hp", (int64_t)1500) },
										{ "INVULNERABLE", false }, { "SOUNDPREFIX", "scboss.summons" } }));
				batch.animprops(i, 1, 1254);
			}
			if (s.active) {
				const PlayerState *target = nearest({ s.x + 12288, s.y + 12288 }, aggro_radius());
				if (t >= s.move_at) {
					squid_move(s, t, dt, spec, target);
				}
				if (t >= s.next_shoot) {
					s.next_shoot = t + num(spec["shoot_period_s"]);
					if (target != nullptr) {
						batch.animprops(i, 2, 1254);
						schedule(t + num(spec["shoot_emit_s"]), "squid_shots", arr({ i }));
					}
				}
				if (done_at && t >= *done_at + 20.) {
					remove(i, "LIFETIME");
				}
			}
		}
		std::optional<std::vector<Box>> boxes;
		for (int64_t i : std::vector<int64_t>(actors.order)) {
			Row *a = actors.find(i);
			if (a == nullptr) {
				continue;
			}
			if (a->expiry() <= t) {
				remove(i, "LIFETIME");
			} else if (a->vid == "scboss.plinkos") {
				plinko_step(*a, dt);
			} else if (a->vid == "scboss.bits") {
				bits_step(*a, dt);
			} else if (in(BLOCKED_SHOTS, a->vid) && !py::truthy(a->get("charging"))) {
				if (!boxes) {
					boxes = solid_boxes();
				}
				projectile_blocked(*a, dt, *boxes);
			} else if (py::truthy(a->get("bounds"))) {
				Dictionary b = pk.scene["bounds"];
				Pt p = a->pos(t);
				double margin = 4096. * 256.;
				double left = num(b["x"]) * 256. - margin, top = num(b["y"]) * 256. - margin;
				double right = (num(b["x"]) + num(b["w"])) * 256. + margin, bottom = (num(b["y"]) + num(b["h"])) * 256. + margin;
				if (p[0] < left || p[0] > right || p[1] < top || p[1] > bottom) {
					remove(i, "LIFETIME");
				}
			} else if (a->vid == "scboss.hopper") {
				hopper_step(*a, dt);
			} else if (a->vid == "scboss.bomb") {
				bomb_step(*a, dt);
			}
		}
	}

	std::vector<Surface> platform_surfaces(std::optional<double> dt_opt = std::nullopt) {
		double dt = dt_opt ? *dt_opt : 1. / 60.;
		auto key = std::make_tuple(room_time, platforms.size(), course_serial, dt);
		if (surface_cache_valid && surface_key == key) {
			return surface_rows;
		}
		std::vector<Surface> rows;
		for (int64_t id : platforms.order) {
			Row &row = *platforms.find(id);
			int64_t terrain = py::to_int(pget(row.props, "terraintype", (int64_t)0));
			if (terrain != 1 && terrain != 2) {
				continue;
			}
			Pt p = row.pos(room_time), o = row.pos(std::max(0., room_time - dt));
			double w = num(row.props["wmp"]), h = num(row.props["hmp"]);
			rows.push_back({ id, { p[0], p[1], w, h }, { o[0], o[1], w, h }, terrain });
		}
		surface_cache_valid = true;
		surface_key = key;
		surface_rows = rows;
		return rows;
	}

	std::vector<Box> solid_boxes() {
		std::vector<Box> boxes;
		for (const char *ident : { "1", "2", "3", "4" }) {
			if (!pk.templates.has(ident)) {
				continue;
			}
			Dictionary p = tmpl(ident);
			if (py::eq(pget(p, "terraintype"), (int64_t)1)) {
				boxes.push_back({ num(p["xmp"]), num(p["ymp"]), pnum(p, "wmp", 0), pnum(p, "hmp", 0) });
			}
		}
		if (platform_state == "initial" && pk.templates.has("12")) {
			Dictionary base = tmpl("12");
			boxes.push_back({ num(base["xmp"]), num(base["ymp"]), pnum(base, "wmp", 0), pnum(base, "hmp", 0) });
		}
		for (int64_t id : platforms.order) {
			Row &p = *platforms.find(id);
			if (!py::eq(pget(p.props, "terraintype"), (int64_t)1)) {
				continue;
			}
			Pt q = p.pos(room_time);
			boxes.push_back({ q[0], q[1], pnum(p.props, "wmp", 0), pnum(p.props, "hmp", 0) });
		}
		return boxes;
	}

	bool projectile_blocked(Row &a, double dt, const std::vector<Box> &boxes) {
		if (room_time - a.born < .15) {
			return false;
		}
		double w = pnum(a.props, "wmp", 8192), h = pnum(a.props, "hmp", 8192);
		double now = room_time;
		Pt p1 = a.pos(now), p0 = a.pos(std::max(a.born, now - dt));
		std::optional<std::tuple<double, Box, std::array<int, 2>>> best;
		for (auto &box : boxes) {
			auto hit = sweep(p0, p1, { w, h }, box);
			if (hit && (!best || hit->first < std::get<0>(*best))) {
				best = std::make_tuple(hit->first, box, hit->second);
			}
		}
		if (best) {
			double f = std::get<0>(*best);
			Pt point{ p0[0] + (p1[0] - p0[0]) * f, p0[1] + (p1[1] - p0[1]) * f };
			Pt q = stop_at_face(point, { w, h }, std::get<1>(*best), std::get<2>(*best));
			a.motion.correct(q[0], q[1], now);
			batch.move_to(a.objid, (int64_t)q[0], (int64_t)q[1]);
			remove(a.objid, "BLOCKED");
			return true;
		}
		return false;
	}

	void plinko_step(Row &a, double dt) {
		double speed = projectile_speed();
		double x = num(a.d["x"]), y = num(a.d["y"]);
		double pw = num(a.props["wmp"]), ph = num(a.props["hmp"]);
		double g = 340000. * speed * speed, vy = num(a.d["vy"]);
		auto surfaces = platform_surfaces(dt);
		Variant sup = a.get("support");
		if (!nil(sup)) {
			for (auto &q : surfaces) {
				if (py::eq(q.ident, sup)) {
					if (x + pw > q.old[0] && x < q.old[0] + q.old[2] && std::fabs(y + ph - q.old[1]) < 512) {
						x += q.box[0] - q.old[0];
						y += q.box[1] - q.old[1];
					}
					break;
				}
			}
		}
		a.d.erase("support");
		double vx = num(a.d["vx"]);
		if (std::fabs(vx) < 6000. * speed) {
			vx = std::copysign(6000. * speed, vx != 0 ? vx : 1.);
			a.d["vx"] = vx;
		}
		double nx = x + vx * dt, ny = y + vy * dt + .5 * g * dt * dt;
		a.d["vy"] = std::min(180000. * speed, vy + g * dt);
		struct Hit {
			double f;
			Variant ident;
			Box box;
			std::array<int, 2> normal;
		};
		std::optional<Hit> best;
		bool rolling_changed = false;
		bool any_hits = false;
		for (auto &q : surfaces) {
			if (q.terrain == 2) {
				double before = y + ph - q.old[1], after = ny + ph - q.box[1];
				if (before > 512 || after < 0 || after <= before) {
					continue;
				}
				double f = std::max(0., std::min(1., -before / (after - before)));
				double cx = x + (nx - x) * f, px = q.old[0] + (q.box[0] - q.old[0]) * f;
				if (cx + pw > px && cx < px + q.box[2]) {
					any_hits = true;
					if (!best || f < best->f) {
						best = Hit{ f, q.ident, q.box, { 0, -1 } };
					}
				}
			} else if (q.terrain == 1) {
				auto hit = sweep({ x, y }, { nx, ny }, { pw, ph }, q.box);
				if (hit) {
					any_hits = true;
					if (!best || hit->first < best->f) {
						best = Hit{ hit->first, q.ident, q.box, hit->second };
					}
				}
			}
		}
		if (best) {
			double f = best->f;
			Pt c = stop_at_face({ x + (nx - x) * f, y + (ny - y) * f }, { pw, ph }, best->box, best->normal);
			double rest = dt * (1 - f);
			if (best->normal[1] < 0) {
				double rebound = std::max(0., vy + g * dt * f) * .625;
				a.d["vy"] = rebound >= 12000 * speed ? -rebound : 0.;
				if (num(a.d["vy"]) == 0.) {
					double velocity = roll_velocity(c[0], pw, num(a.d["vx"]), surfaces, best->box[1], speed);
					rolling_changed = std::fabs(velocity - num(a.d["vx"])) > 1.;
					a.d["vx"] = velocity;
					nx = c[0] + velocity * rest;
				} else {
					nx = x + num(a.d["vx"]) * dt;
				}
				ny = c[1] - 1. + num(a.d["vy"]) * rest;
				if (num(a.d["vy"]) == 0. && nx + pw > best->box[0] && nx < best->box[0] + best->box[2]) {
					a.d["support"] = best->ident;
				}
			} else if (best->normal[1] > 0) {
				a.d["vy"] = std::fabs(num(a.d["vy"])) * .625;
				nx = x + num(a.d["vx"]) * dt;
				ny = c[1] + 1. + num(a.d["vy"]) * rest;
			} else {
				a.d["vx"] = -num(a.d["vx"]) * .8;
				nx = c[0] + best->normal[0] + num(a.d["vx"]) * rest;
				ny = y + vy * dt + .5 * g * dt * dt;
			}
			if (room_time >= num(a.get("bounce_notice_at", -INF))) {
				a.d["bounce_notice_at"] = room_time + .15;
				batch.sound(a.objid, "scboss.pshotp");
			}
		}
		a.d["x"] = nx;
		a.d["y"] = ny;
		a.motion.correct(nx, ny, room_time);
		double next_sync = a.has("next_position_sync") ? num(a.d["next_position_sync"]) : -INF;
		sync_position(a.objid, next_sync, nx, ny, any_hits && (std::fabs(num(a.d["vy"])) >= 12000. * speed || rolling_changed));
		a.d["next_position_sync"] = next_sync;
		Dictionary b = pk.scene["bounds"];
		if (ny > (num(b["y"]) + num(b["h"]) + 192) * 256) {
			remove(a.objid, "INTERNAL");
		}
	}

	double hopper_first_delay() {
		Dictionary spec = sub(pk.entities, "hopper");
		Array r = spec.has("first_jump_s") && py::truthy(spec["first_jump_s"]) ? (Array)spec["first_jump_s"] : arr({ .56, 1.44 });
		return rng.uniform(num(r[0]), num(r[1]));
	}
	double hopper_jump_period() {
		Dictionary spec = sub(pk.entities, "hopper");
		Dictionary table = sub(spec, "jump_period_weights");
		if (!table.is_empty()) {
			return weighted_seconds(table, 1.5);
		}
		return pnum(spec, "jump_period_s", 1.5);
	}

	void hopper_step(Row &a, double dt) {
		Pt p0 = a.pos(room_time);
		double x = p0[0], y = p0[1];
		bool was_grounded = py::truthy(a.d["grounded"]);
		bool jumped = false;
		double pw = num(a.props["wmp"]), ph = num(a.props["hmp"]);
		const PlayerState *target = nearest({ x + pw / 2, y + ph / 2 });
		Dictionary spec = pk.entities["hopper"];
		int64_t direction = a.d["direction"];
		if (py::truthy(a.d["grounded"]) && room_time >= num(a.d["next_jump"])) {
			int64_t desired = target != nullptr ? (center(target)[0] > x + pw / 2 ? 1 : -1) : direction;
			if (desired != direction && py::to_int(a.d["turns"]) < py::to_int(spec["max_direction_changes"])) {
				direction = desired;
				a.d["direction"] = direction;
				a.d["turns"] = py::to_int(a.d["turns"]) + 1;
			}
			a.d["vy"] = -num(spec["jump_mp_s"]);
			a.d["grounded"] = false;
			a.d["next_jump"] = room_time + hopper_jump_period();
			jumped = true;
			batch.animprops(a.objid, 5, 330);
		}
		a.d["vx"] = (double)direction * num(spec["speed_mp_s"]);
		a.d["vy"] = std::min(160000., num(a.d["vy"]) + num(spec["gravity_mp_s2"]) * dt);
		a.d["grounded"] = false;
		double nx = x + num(a.d["vx"]) * dt, ny = y + num(a.d["vy"]) * dt;
		if (num(a.d["vy"]) >= 0) {
			for (auto &s : platform_surfaces(dt)) {
				double px = s.box[0], py_ = s.box[1], w = s.box[2];
				if (nx + pw > px && nx < px + w && y + ph <= py_ && ny + ph >= py_) {
					ny = py_ - ph;
					a.d["vy"] = 0.;
					a.d["grounded"] = true;
					break;
				}
			}
		}
		a.motion.correct(nx, ny, room_time);
		double next_sync = a.has("next_position_sync") ? num(a.d["next_position_sync"]) : -INF;
		sync_position(a.objid, next_sync, nx, ny, jumped || was_grounded != py::truthy(a.d["grounded"]));
		a.d["next_position_sync"] = next_sync;
		int64_t facing = direction >= 0 ? 0 : 180, pose = py::truthy(a.d["grounded"]) ? 5 : 3;
		if (!py::eq(a.get("sent_facing"), facing) || nil(a.get("sent_facing"))) {
			batch.modify(a.objid, "FACING", facing);
			a.d["sent_facing"] = facing;
		}
		if (!py::eq(a.get("sent_pose"), pose) || nil(a.get("sent_pose"))) {
			batch.modify(a.objid, "POSE", pose);
			a.d["sent_pose"] = pose;
		}
		if (ny > 1007616) {
			remove(a.objid, "BLOCKED");
		}
	}

	Pt eye_origin(int64_t objid, double at) {
		Dictionary p = pk.templates[String::num_int64(objid)];
		Dictionary base = tmpl("6");
		Pt h = head_pos(at);
		double ex = h[0] + num(p["xmp"]) - num(base["xmp"]), ey = h[1] + num(p["ymp"]) - num(base["ymp"]);
		return { ex + num(p["wmp"]) / 2, ey + num(p["hmp"]) / 2 };
	}

	int64_t charge_eye_shot(int64_t objid, double at) {
		Pt origin = eye_origin(objid, at);
		Dictionary q = py::deepcopy(pk.dynamic_templates["scboss.sshot"]);
		q["xmp"] = (int64_t)(origin[0] - 2560);
		q["ymp"] = (int64_t)(origin[1] - 2560);
		q["hitboxdamage"] = (int64_t)0;
		q["damage"] = (int64_t)0;
		q["ownertype"] = (int64_t)0;
		q["blocktype"] = (int64_t)0;
		q["lifetime"] = (int64_t)-1;
		q["z"] = (int64_t)7;
		q["draw"] = true;
		q["pose"] = (int64_t)1;
		q["animprops"] = dict({ { "animid", (int64_t)1 }, { "time", (int64_t)1056 }, { "loop", true } });
		Row &row = profile_actor(dict({ { "vid", "scboss.sshot" }, { "props", q }, { "commands", Array() }, { "source_born", 0. } }), 0, 0, at);
		row.d["expiry"] = at + 3.;
		row.d["charging"] = true;
		row.d["charged_by"] = objid;
		row.d["charge_origin"] = arr({ origin[0], origin[1] });
		return row.objid;
	}

	void eye_shot(int64_t objid, double at) {
		Pt origin = eye_origin(objid, at);
		const PlayerState *target = nearest(origin);
		double angle = target != nullptr ? std::atan2(center(target)[1] - origin[1], center(target)[0] - origin[0]) : std::atan2(573440 - origin[1], 409600 - origin[0]);
		double speed = projectile_speed();
		int64_t damage = elite ? scaled_int(20, mod("enemy_damage")) : 20;
		Dictionary vel = dict({ { "xvel", (int64_t)(std::cos(angle) * 78000 * speed / MP_PER_WIRE_VELOCITY_SECOND) },
				{ "yvel", (int64_t)(std::sin(angle) * 78000 * speed / MP_PER_WIRE_VELOCITY_SECOND) } });
		int64_t shot = 0;
		bool had = charge_shots.has(objid);
		if (had) {
			shot = *charge_shots.find(objid);
			charge_shots.pop(objid);
		}
		Row *row = had ? actors.find(shot) : nullptr;
		if (row == nullptr) {
			Dictionary q = py::deepcopy(pk.dynamic_templates["scboss.sshot"]);
			q["xmp"] = (int64_t)(origin[0] - 2560);
			q["ymp"] = (int64_t)(origin[1] - 2560);
			row = &profile_actor(dict({ { "vid", "scboss.sshot" }, { "props", q }, { "commands", Array() }, { "source_born", 0. } }), 0, 0, at);
			shot = row->objid;
		}
		row->d.erase("charging");
		row->d.erase("expiry");
		row->d["bounds"] = true;
		double x = origin[0] - 2560, y = origin[1] - 2560;
		row->motion.correct(x, y, at);
		batch.move_to(shot, (int64_t)x, (int64_t)y);
		row->motion.set(dict({ { "vel", vel } }), at);
		batch.modify(shot, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", normalize("Properties_Move", dict({ { "vel", vel } })));
		batch.props(shot, dict({ { "DAMAGE", damage }, { "HITBOXDAMAGE", damage }, { "OWNERTYPE", (int64_t)2 }, { "BLOCKTYPE", (int64_t)4 }, { "LIFETIME", (int64_t)-1 },
								  { "Z", (int64_t)7 } }));
		row->props["damage"] = damage;
		row->props["hitboxdamage"] = damage;
		row->props["ownertype"] = (int64_t)2;
		row->props["blocktype"] = (int64_t)4;
		row->props["lifetime"] = (int64_t)-1;
		row->props["z"] = (int64_t)7;
		batch.animprops(shot, 5, 528);
		batch.sound(shot, "scboss.sshot");
	}

	// difficulty.scale_move: a lane time-dilated (velocities x speed,
	// accelerations x speed^2, waypoint and `to` times and an ellipse's period
	// / speed); speed 1 leaves it as it was
	Dictionary scale_move(Dictionary move, double speed) {
		move = py::deepcopy(move);
		auto scaled = [](double v, double f) { return (int64_t)std::floor(v * f + .5); };
		Dictionary velocity = sub(move, "vel");
		Array keys = velocity.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			String k = keys[i];
			if (k.ends_with("vel")) {
				velocity[keys[i]] = scaled(num(velocity[keys[i]]), speed);
			} else if (k.ends_with("accel")) {
				velocity[keys[i]] = scaled(num(velocity[keys[i]]), speed * speed);
			}
		}
		if (speed == 1.) {
			return move;
		}
		Array timed = list(pget(sub(move, "waypoint"), "points"));
		if (py::truthy(pget(move, "to"))) {
			timed.push_back(move["to"]);
		}
		for (int64_t i = 0; i < timed.size(); i++) {
			if (timed[i].get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary point = timed[i];
			if (point.has("dt")) {
				point["dt"] = std::max((int64_t)1, scaled(num(point["dt"]), 1. / speed));
			}
			if (point.has("pos")) {
				point["pos"] = scaled(num(point["pos"]), 1. / speed);
			}
		}
		Dictionary ellipse = sub(move, "elliptical");
		for (const char *key : { "period", "pos" }) {
			if (ellipse.has(key)) {
				ellipse[key] = std::max((int64_t)(String(key) == "period" ? 1 : 0), scaled(num(ellipse[key]), 1. / speed));
			}
		}
		return move;
	}

	void bomb_step(Row &a, double dt) {
		double t = room_time;
		double fall_at = a.has("fall_at") ? num(a.d["fall_at"]) : INF;
		if (!py::truthy(a.d["falling"]) && t >= fall_at) {
			a.d["falling"] = true;
			Dictionary move = scale_move(dict({ { "vel", dict({ { "xvel", (int64_t)0 }, { "yvel", (int64_t)0 }, { "yaccel", (int64_t)87 }, { "maxyvel", (int64_t)48000 } }) } }),
					projectile_speed());
			a.motion.set(move, fall_at);
			batch.modify(a.objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", normalize("Properties_Move", move));
		}
		if (!py::truthy(a.d["falling"])) {
			return;
		}
		Pt p = a.pos(t), o = a.pos(std::max(fall_at, t - dt));
		double pw = num(a.props["wmp"]), ph = num(a.props["hmp"]);
		std::optional<double> impact;
		for (int64_t id : platforms.order) {
			Row &pl = *platforms.find(id);
			Pt q = pl.pos(t);
			if (o[1] + ph <= q[1] && q[1] <= p[1] + ph && p[0] + pw > q[0] && p[0] < q[0] + num(pl.props["wmp"])) {
				impact = impact ? std::min(*impact, q[1]) : q[1];
			}
		}
		if (impact) {
			a.motion.correct(p[0], *impact - ph, t);
			batch.move_to(a.objid, (int64_t)p[0], (int64_t)(*impact - ph));
			remove(a.objid, "BLOCKED");
		} else if (p[1] > 1007616) {
			remove(a.objid, "BLOCKED");
		}
	}

	void bits_step(Row &a, double dt) {
		if (py::truthy(a.get("landed"))) {
			return;
		}
		double t = room_time;
		Pt p = a.pos(t), o = a.pos(std::max(a.born, t - dt));
		double pw = num(a.props["wmp"]), ph = num(a.props["hmp"]);
		std::optional<double> hit;
		for (int64_t id : platforms.order) {
			Row &row = *platforms.find(id);
			Pt q = row.pos(t);
			if (o[1] + ph <= q[1] && q[1] <= p[1] + ph && p[0] + pw > q[0] && p[0] < q[0] + num(row.props["wmp"])) {
				hit = hit ? std::min(*hit, q[1]) : q[1];
			}
		}
		if (hit) {
			double y = *hit - ph;
			a.d["landed"] = true;
			a.motion.correct(p[0], y, t);
			batch.modify(a.objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", Dictionary());
			batch.move_to(a.objid, (int64_t)p[0], (int64_t)y);
			batch.modify(a.objid, "POSE", (int64_t)4);
		}
	}

	void remove(int64_t objid, const Variant &reason) {
		bool small_enemy = squids.has(objid);
		Row row;
		Squid squid;
		bool is_row = actors.pop(objid, &row) || platforms.pop(objid, &row);
		bool is_squid = !is_row && squids.pop(objid, &squid);
		if (!is_row && !is_squid) {
			return;
		}
		if (small_enemy && is_hp_death(reason)) {
			Vec2d p = squid.motion.position(room_time);
			supplies->killed(p.x + squid.wmp / 2., p.y + squid.hmp / 2.);
		}
		if (is_row && row.vid == "scboss.bomb" && reason_in(reason, { 3, 4, 5 }, { "BLOCKED" })) {
			Pt p = row.pos(room_time);
			double left = p[0] - 1000 * 256, right = p[0] + 1000 * 256;
			bool any = false;
			for (int64_t id : platforms.order) {
				Row &r = *platforms.find(id);
				Pt q = r.pos(room_time);
				double a = q[0], b = q[0] + num(r.props["wmp"]);
				left = any ? std::min(left, a) : a;
				right = any ? std::max(right, b) : b;
				any = true;
			}
			for (int k = 0; k < 8; k++) {
				Dictionary q = py::deepcopy(pk.dynamic_templates["scboss.bits"]);
				double bx = p[0] + (num(row.props["wmp"]) - num(q["wmp"])) / 2., by = p[1] + 10 * 256;
				double vx = rng.uniform(-74000, 74000);
				if (bx - left < 180 * 256 && vx < 0) {
					vx = -vx;
				}
				if (right - bx < 180 * 256 && vx > 0) {
					vx = -vx;
				}
				double vy = rng.uniform(-55000, -35000);
				q["xmp"] = (int64_t)bx;
				q["ymp"] = (int64_t)by;
				q["lifetime"] = (int64_t)1500;
				q["pose"] = (int64_t)3;
				q["move"] = dict({ { "vel", dict({ { "xvel", (int64_t)(vx / MP_PER_WIRE_VELOCITY_SECOND) }, { "yvel", (int64_t)(vy / MP_PER_WIRE_VELOCITY_SECOND) },
											 { "yaccel", (int64_t)54 }, { "maxyvel", (int64_t)30000 } }) } });
				profile_actor(dict({ { "vid", "scboss.bits" }, { "props", q }, { "commands", Array() }, { "source_born", 0. } }));
			}
		}
		batch.destroy(objid, 1, reason);
	}

	Dictionary status() override {
		Dictionary result = dict({ { "map", "sc_boss" }, { "phase", phase }, { "time", round_to(room_time, 3) }, { "head_objid", head_id },
				{ "squids", (int64_t)squids.size() }, { "actors", (int64_t)actors.size() }, { "platforms", (int64_t)platforms.size() },
				{ "platform_state", platform_state }, { "generation", generation }, { "course", course_index }, { "frames", frames } });
		if (controller) {
			result["boss"] = controller->status();
		}
		result["refusing"] = guard.list({ head_id });
		if (has_player) {
			result["player"] = dict({ { "x", player_copy.xmp }, { "y", player_copy.ymp }, { "hp", player_copy.hp } });
		}
		return result;
	}

	// run_generation.runtime_terrain_ids: pack.scene (the session has no controller attributes then)
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		Array keys = pk.scene.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (keys[i] == Variant("inventory")) {
				continue;
			}
			String key = keys[i];
			Variant value = pk.scene[keys[i]];
			if (key.ends_with("_id") && value.get_type() == Variant::INT && terrain.count((int64_t)value)) {
				out.insert((int64_t)value);
			}
			terrain_visit(value, terrain, out);
		}
	}
};

} // namespace

std::shared_ptr<boss::SharedPrograms> boss_programs(const std::shared_ptr<Archive> &archive) {
	return boss::shared_programs(archive);
}

bool advance_boss_programs(boss::SharedPrograms &programs, int64_t budget_usec) {
	return programs.advance(budget_usec);
}

std::unique_ptr<Runtime> boss_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates, RoomInstance *instance,
		bool live_hp, std::shared_ptr<boss::SharedPrograms> programs, std::string *error, bool elite) {
	const std::string root = "maps/sc_boss/";
	auto session = std::make_unique<Session>(server, bridge, instance->seed);
	session->live_hp = live_hp;
	session->wander_rng.seed_int(instance->seed ^ (int64_t)0x5c1d5eed);
	Pack &pk = session->pk;
	pk.scene = py::deepcopy(archive.json(root + "scene.json"));
	pk.entities = py::deepcopy(archive.json(root + "entities.json"));
	// programs.json and ScBossPack.__init__'s precomputation from it, shared by
	// the process's boss sessions; read-only: everything that changes a
	// profile copies it first
	std::string adopted = pk.adopt(std::move(programs));
	if (!adopted.empty()) {
		*error = adopted;
		return session;
	}
	pk.squid_calibration = archive.json(root + "squid-calibration.json");
	for (auto [name, field] : { std::make_pair("fine-directions.json", &pk.fine_directions), std::make_pair("spawn-patterns.json", &pk.spawn_patterns),
				 std::make_pair("final-portals.json", &pk.final_portals) }) {
		if (archive.has(root + name)) {
			*field = archive.json(root + name);
		}
	}
	pk.dynamic_templates = merged_templates(level_templates, archive.json(root + "dynamic-templates.json"));
	Dictionary objects = py::deepcopy(instance->recipe["objects"]);
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		pk.templates[py::to_str(keys[i])] = objects[keys[i]];
	}
	pk.scene["spawn_id"] = ((Dictionary)instance->recipe["metadata"])["spawn_marker_id"];
	// The Elite fight: r4's EliteScBossPack over the normal pack (scene.py
	// load_rules and initial_props), but for hit points and hits, which the
	// elite archive has already (EscRun's elite_stats: x1.5 and x1.25).
	if (elite && archive.has("maps/sc_boss_elite/entities.json")) {
		Dictionary m = py::deepcopy(sub(archive.json("maps/sc_boss_elite/entities.json"), "difficulty"));
		if (!m.is_empty()) {
			session->elite = true;
			Dictionary e = pk.entities;
			e["difficulty"] = m;
			double spawn = pnum(m, "squid_spawn_rate", 1.);
			e["intro_wave_period_s"] = pnum(e, "intro_wave_period_s", 6.) / spawn;
			// USER-REQUESTED 2026-11-11 (via the main session): "also for esc,
			// allow there to be 25% more squids" -- 25% more than the normal
			// boss's, in place of r4's squid_cap_bonus (+2): every stage's cap
			// 9/15/21/27/33 -> 11/19/26/34/41 (nearest; r4's: 11/17/23/29/35),
			// and phase 5's limit 8 -> 10
			Array stages = e["stages"];
			for (int64_t i = 0; i < stages.size(); i++) {
				Dictionary stage = stages[i];
				stage["wave_period_s"] = num(stage["wave_period_s"]) / spawn;
				stage["squid_cap"] = (int64_t)std::llround(py::to_int(stage["squid_cap"]) * Session::ELITE_SQUID_COUNT_SCALE);
			}
			e["stage5_squid_limit"] = (int64_t)std::llround(8 * Session::ELITE_SQUID_COUNT_SCALE);
			Dictionary squid = e["squid"];
			double squid_speed = pnum(m, "squid_speed", 1.);
			squid["shoot_period_s"] = num(squid["shoot_period_s"]) / pnum(m, "squid_fire_rate", 1.);
			squid["damage"] = Session::scaled_int(20, pnum(m, "enemy_damage", 1.));
			squid["movement_speed_multiplier"] = squid_speed;
			squid["shot_count_weights"] = py::deepcopy(m["squid_shot_count_weights"]);
			squid["spread_step_degrees"] = pnum(m, "squid_spread_step_degrees", 12.);
			for (const char *key : { "accel_x_mp_s2", "accel_y_mp_s2" }) {
				squid[key] = num(squid[key]) * squid_speed;
			}
			// the head's armour (initial_props): the template, and the room's
			// own object 6, which its first publication carries
			int64_t armor = (int64_t)pnum(m, "boss_armor", 50.);
			if (pk.templates.has("6")) {
				((Dictionary)pk.templates["6"])["armor"] = armor;
			}
			Dictionary objects = instance->recipe["objects"];
			Array okeys = objects.keys();
			for (int64_t i = 0; i < okeys.size(); i++) {
				if (py::to_str(okeys[i]) == String("6") && objects[okeys[i]].get_type() == Variant::DICTIONARY) {
					((Dictionary)objects[okeys[i]])["armor"] = armor;
				}
			}
		}
	}
	session->prepare();
	// The first course, built here rather than on the first step that has a
	// player (step: waiting -> intro). Building it stopped every room of the
	// host for that frame (MEASURED 2026-11-16: the SC boss room's first
	// step 482 ms on an M3, while the room's other players waited; live SC
	// hosts: a 419 ms frame with no room build). A room host now builds the
	// whole Cathedral when its instance starts (retail_game.gd
	// _prebuild_run), so this lands on the first player's loading screen.
	// Nothing draws from the session's random numbers between here and that
	// step (a waiting step without a player only reads the bridge), so the
	// course and the fight are the same. BARSTEAK_SC_COURSE_EARLY=0: as before.
	// Not when the session is made only for a recipe's dynamic_ids
	// (generate_room): it is never stepped, and the course was ~0.5 s of the
	// boss recipe's 1.3 s, in the first player's loading screen when the
	// prefetch worker had not reached the boss yet (MEASURED 2026-11-16).
	static const bool course_early = OS::get_singleton()->get_environment("BARSTEAK_SC_COURSE_EARLY") != "0";
	if (course_early && !generating_room && session->error.empty()) {
		session->preload_course();
	}
	if (!session->error.empty()) {
		*error = session->error;
	}
	return session;
}

} // namespace sc
} // namespace fullrun
