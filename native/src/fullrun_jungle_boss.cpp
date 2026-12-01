// The Elite Jungle's boss in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/jungle_boss/session.py JungleBossLiveSession (over
// jungle_common/session.py JungleRoomActors) and controller.py
// JungleBossController (sweeps, lanes, time+damage phase gates, waves), on
// the run's compiled boss pack (est_run/scene.py CompiledBossPack) with the
// room's roll already on it (its rolled path: no runtime configuration).

#include "fullrun_jungle_encounters.h"

#include "fullrun_boss_guard.h"
#include "fullrun_dumb.h"
#include "fullrun_jungle.h"
#include "fullrun_pylit.h"

#include <algorithm>
#include <cmath>
#include <functional>

using namespace godot;

namespace fullrun {
namespace jungle {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();

int64_t phase_index(int64_t phase) { return std::max((int64_t)0, std::min((int64_t)3, phase - 1)); }
double at_index(const Dictionary &P, const char *name, int64_t i) { return num(((Array)P[name])[i]); }

// jungle_boss/controller.py JungleBossController
class BossController {
public:
	BossController(const Dictionary &p_params, const Dictionary &scene, int64_t seed) : P(p_params), rng(seed) {
		state = "dormant";
		Variant first = scene.get("first_lane_mp", Variant());
		lane = py::truthy(first) ? num(first) : num(P["FIRST_LANE_Y_MP"]);
		Variant sweep = scene.get("sweep_mp", Variant());
		Array s = py::truthy(sweep) ? (Array)sweep : (Array)P["SWEEP_X_MP"];
		span[0] = num(s[0]);
		span[1] = num(s[1]);
		x = span[1];
		pass_dur = pass_duration();
		hp = num(P["SOLO_HP"]) * num(P["COOP_HP_MULTIPLIER"]);
		Array worms_list = scene.get("initial_worms", Array());
		for (int64_t i = 0; i < worms_list.size(); i++) {
			worms.insert(py::to_int(((Dictionary)worms_list[i])["head"]));
		}
		for (const char *k : { "snake_waves", "skitter_waves", "fireshot_volleys", "passes", "phases" }) {
			counts.values.set(k, 0);
		}
		counts.values.set("phases", 1);
		next_fireshot = draw_fireshot();
	}
	Dictionary P;
	PyRandom rng;
	std::string state;
	int64_t phase = 1;
	double time = 0., phase_started = 0., damage_total = 0., phase_damage = 0.;
	int64_t pass_index = 0;
	double lane = 0;
	int64_t dir = -1;
	double span[2] = { 0, 0 };
	double x = 0, pass_t = 0., pass_dur = 0, dwell_t = 0.;
	int64_t hold_phase = 1;
	bool kill_unlocked = false, kill_armed = false;
	double hp = 0;
	std::set<int64_t> worms;
	Counts counts;
	double next_snake = INF, next_skitter = INF, next_fireshot = 0;

	double draw(const char *table) {
		double rate = at_index(P, table, phase_index(phase));
		if (rate <= 0) {
			return INF;
		}
		return time + rng.expovariate(rate);
	}
	double draw_fireshot() { return time + rng.uniform(0., num(P["FIRESHOT_COOLDOWN_S"])); }
	double pass_duration() { return std::fabs(span[1] - span[0]) / at_index(P, "PHASE_SPEED_MP_S", phase_index(phase)); }
	double pool(int64_t i) { return at_index(P, "PHASE_POOLS", i); }

	void add_damage(double value) {
		value = std::max(0., value);
		damage_total += value;
		phase_damage += value;
		if (value > 0 && phase == 4 && kill_unlocked && phase_damage >= pool(3)) {
			kill_armed = true;
		}
	}
	bool defeated() { return phase == 4 && kill_unlocked && kill_armed && phase_damage >= pool(3); }
	double remaining_hp() {
		int64_t index = phase_index(phase);
		double sum = 0;
		for (int64_t i = index + 1; i < 4; i++) {
			sum += pool(i);
		}
		return sum + std::max(0., pool(index) - phase_damage);
	}
	bool gate_open() {
		int64_t index = phase_index(phase);
		Variant need_t = ((Array)P["PHASE_TIME_S"])[index];
		Variant need_d = ((Array)P["PHASE_POOLS"])[index];
		if (need_t.get_type() == Variant::NIL || need_d.get_type() == Variant::NIL) {
			return false;
		}
		return time - phase_started >= num(need_t) && phase_damage >= num(need_d);
	}

	Array npc_died(int64_t objid) {
		if (worms.count(objid)) {
			worms.erase(objid);
			if (worms.empty() && state == "dormant") {
				return activate();
			}
		}
		return Array();
	}

	Dictionary pass_event() {
		double end_x = dir < 0 ? span[0] : span[1];
		Array start, end;
		start.push_back(x);
		start.push_back(lane);
		end.push_back(end_x);
		end.push_back(lane);
		Dictionary e;
		e["kind"] = "boss_pass";
		e["start"] = start;
		e["end"] = end;
		e["duration_s"] = pass_dur;
		e["dir"] = (int64_t)(dir < 0 ? -1 : 1);
		return e;
	}

	Array activate() {
		state = "sweep";
		kill_unlocked = kill_armed = false;
		damage_total = phase_damage = 0.;
		phase_started = time;
		next_snake = draw("SNAKE_WAVE_RATE") + num(P["SNAKE_OPENING_DELAY_S"]);
		next_skitter = INF;
		next_fireshot = draw_fireshot();
		x = span[1];
		dir = -1;
		pass_t = 0.;
		pass_dur = pass_duration();
		counts.add("passes");
		pass_index = *counts.values.find("passes");
		Array out;
		Dictionary a;
		a["kind"] = "boss_activate";
		a["lane"] = lane;
		out.push_back(a);
		out.push_back(pass_event());
		return out;
	}

	double choose_lane(const std::vector<double> &heights) {
		Array range = P["LANE_RANGE_MP"];
		double lo = num(range[0]), hi = num(range[1]);
		std::vector<std::pair<double, double>> intervals;
		if (pass_index < 2) {
			intervals.push_back({ lo, hi });
		} else {
			double gap = num(P["MIN_LANE_GAP_MP"]);
			std::pair<double, double> pairs[2] = { { lo, std::min(hi, lane - gap) }, { std::max(lo, lane + gap), hi } };
			for (auto &p : pairs) {
				double a = std::ceil(p.first), b = std::floor(p.second);
				if (a <= b) {
					intervals.push_back({ a, b });
				}
			}
		}
		if (!heights.empty() && rng.random() < num(P["LANE_PLAYER_CHANCE"])) {
			std::set<double> candidates;
			for (double height : heights) {
				std::vector<double> projected;
				for (auto &iv : intervals) {
					projected.push_back(std::min(std::max(height, iv.first), iv.second));
				}
				double distance = INF;
				for (double y : projected) {
					distance = std::min(distance, std::fabs(y - height));
				}
				for (double y : projected) {
					if (std::fabs(y - height) == distance) {
						candidates.insert(y);
					}
				}
			}
			double group = num(P["LANE_PLAYER_GROUP_MP"]);
			std::map<double, std::pair<int64_t, double>> scores;
			std::pair<int64_t, double> best{ -1, -INF };
			bool any = false;
			for (double y : candidates) {
				int64_t near = 0;
				double closest = INF;
				for (double height : heights) {
					near += std::fabs(height - y) <= group ? 1 : 0;
					closest = std::min(closest, std::fabs(height - y));
				}
				std::pair<int64_t, double> score{ near, -closest };
				scores[y] = score;
				if (!any || score > best) {
					best = score;
					any = true;
				}
			}
			std::vector<double> picks;
			for (double y : candidates) {
				if (scores[y] == best) {
					picks.push_back(y);
				}
			}
			lane = picks[(size_t)rng.choice_index((int64_t)picks.size())];
		} else {
			double total = 0;
			for (auto &iv : intervals) {
				total += iv.second - iv.first;
			}
			double d = rng.random() * total;
			lane = intervals.back().second;
			for (auto &iv : intervals) {
				if (d <= iv.second - iv.first) {
					lane = iv.first + d;
					break;
				}
				d -= iv.second - iv.first;
			}
		}
		lane = std::floor(lane);
		return lane;
	}

	Array spawn_events(bool skitter) {
		Array events;
		while (skitter && time >= next_skitter) {
			Dictionary e;
			e["kind"] = "skitter_wave";
			events.push_back(e);
			counts.add("skitter_waves");
			next_skitter = INF;
		}
		while (time >= next_snake) {
			Dictionary e;
			e["kind"] = "snake_wave";
			e["count"] = ((Array)P["SNAKE_WAVE_SIZE"])[phase_index(phase)];
			events.push_back(e);
			counts.add("snake_waves");
			next_snake = draw("SNAKE_WAVE_RATE");
		}
		while (time >= next_fireshot) {
			int64_t index = phase_index(phase);
			bool aimed = rng.random() < at_index(P, "FIRESHOT_AIM_CHANCE", index);
			Array burst = ((Array)P["FIRESHOT_BURST_SIZE"])[index];
			int64_t count = aimed ? 1 : rng.randint(py::to_int(burst[0]), py::to_int(burst[1]));
			Dictionary e;
			e["kind"] = "fireshot_volley";
			e["aimed"] = aimed;
			e["count"] = count;
			events.push_back(e);
			counts.add("fireshot_volleys");
			next_fireshot += num(P["FIRESHOT_COOLDOWN_S"]) + (aimed ? 0. : (double)count * num(P["FIRESHOT_RUN_GAP_S"]));
		}
		return events;
	}

	Array step(double dt, const std::vector<double> &player_ys) {
		Array events;
		if (state == "defeated" || dt <= 0) {
			return events;
		}
		time += dt;
		if (state == "dormant") {
			return events;
		}
		if (state == "sweep") {
			pass_t += dt;
			double fraction = std::min(1., pass_t / pass_dur);
			x = dir < 0 ? span[1] + (span[0] - span[1]) * fraction : span[0] + (span[1] - span[0]) * fraction;
			if (pass_t >= pass_dur) {
				x = dir < 0 ? span[0] : span[1];
				state = "dwell";
				dwell_t = 0.;
				hold_phase = phase;
				Dictionary e;
				e["kind"] = "boss_hold";
				e["lane"] = lane;
				events.push_back(e);
			}
			events.append_array(spawn_events(true));
		} else if (state == "dwell") {
			dwell_t += dt;
			if (dwell_t >= at_index(P, "PHASE_DWELL_S", phase_index(hold_phase))) {
				if (phase == 4 && gate_open()) {
					kill_unlocked = true;
				}
				if (phase < 4 && gate_open()) {
					phase += 1;
					phase_damage = 0.;
					kill_armed = false;
					phase_started = time;
					counts.values.set("phases", phase);
					next_snake = draw("SNAKE_WAVE_RATE");
					next_skitter = INF;
					Dictionary e;
					e["kind"] = "phase";
					e["phase"] = phase;
					events.push_back(e);
				}
				choose_lane(player_ys);
				dir = dir < 0 ? 1 : -1;
				pass_t = 0.;
				pass_dur = pass_duration();
				state = "sweep";
				counts.add("passes");
				pass_index = *counts.values.find("passes");
				events.push_back(pass_event());
			}
			events.append_array(spawn_events(false));
		}
		if (defeated() && state != "defeated") {
			state = "defeated";
			Dictionary e;
			e["kind"] = "boss_defeated";
			events.push_back(e);
		}
		return events;
	}

	Dictionary status() {
		Dictionary out;
		out["state"] = py::str(state);
		out["phase"] = phase;
		out["time"] = round_to(time, 3);
		out["lane_px"] = round_to(lane / 256, 1);
		out["x_px"] = round_to(x / 256, 1);
		out["dir"] = dir;
		out["pass_index"] = pass_index;
		out["hp"] = py::round(hp);
		out["damage"] = py::round(damage_total);
		out["remaining_hp"] = py::round(remaining_hp());
		out["phase_damage"] = py::round(phase_damage);
		out["gate_open"] = gate_open();
		out["worms_left"] = (int64_t)worms.size();
		out["counts"] = counts.dict();
		return out;
	}
};

// jungle_boss/session.py JungleBossLiveSession
class BossSession : public Encounter, public JungleActors {
public:
	Transport *server;
	Bridge *live_bridge;
	std::shared_ptr<Layouts> layouts;
	DeltaBatch own_batch;
	PyRandom own_rng;
	est::EncounterPack pack;
	std::unique_ptr<SupplyDrops> supplies;
	int64_t seed;
	double frame_start = 0., wire_ms = 0.;
	int64_t sent_ms = 0, frames = 0, next_id = 0, sequence = 0;
	std::unique_ptr<BossController> controller;
	std::string phase = "dormant";
	std::vector<Rect> solids;
	double bounds[4] = { 0, 0, 0, 0 };
	Dictionary scene, templates, boss;
	int64_t head_id = 0;
	std::vector<int64_t> parts, segments_tail;
	std::map<int64_t, double> offsets_x;
	std::vector<int64_t> initial_worm_heads;
	double boss_hp = 0., boss_hp_at = 0.;
	int64_t boss_hp_sent = 0;
	bool has_pass_platforms = false;
	std::set<Rect> pass_platforms;
	struct Queued {
		double at;
		int64_t seq;
		Dictionary action;
		bool operator>(const Queued &o) const { return at > o.at || (at == o.at && seq > o.seq); }
	};
	std::vector<Queued> queue;

	BossSession(Transport *p_server, Bridge *p_bridge, est::EstPack *run_pack, int64_t p_seed, std::string *err) :
			server(p_server), live_bridge(p_bridge), layouts(p_server->layouts), own_batch(p_server->layouts, 1), own_rng(p_seed), seed(p_seed) {
		// the pack keeps the room's roll (run_objects already set: no re-roll)
		pack = *run_pack->encounter_pack("boss");
		pack.run_objects = py::deepcopy(pack.run_objects);
		PackedByteArray text = run_pack->archive->read("localserver/maps/jungle_boss/params.py");
		fauna = py_literals(std::string((const char *)text.ptr(), (size_t)text.size()));
		boss_params = fauna;
		supplies = std::make_unique<SupplyDrops>(server, &error, "jungle_boss", SupplyDrops::os_random());
		scene = pack.data["scene"];
		templates = pack.data["templates"];
		boss = scene["boss"];
		head_id = py::to_int(boss["head"]);
		Array p = boss["parts"];
		for (int64_t i = 0; i < p.size(); i++) {
			parts.push_back(py::to_int(p[i]));
		}
		Array segs = boss["segments"];
		for (int64_t i = 0; i < segs.size(); i++) {
			segments_tail.push_back(py::to_int(segs[i]));
		}
		segments_tail.push_back(py::to_int(boss["tail"]));
		Dictionary offsets = scene["chain_offsets_mp"];
		Array ok = offsets.keys();
		for (int64_t i = 0; i < ok.size(); i++) {
			offsets_x[String(ok[i]).to_int()] = num(((Array)offsets[ok[i]])[0]);
		}
		for (const char *k : { "spawns", "npcs", "shots", "worms", "pods", "hoppers", "hives", "native_damage", "native_destroy", "splits", "cap_skips",
					 "wall_hits", "lifetime", "pincer_slashes", "boss_passes" }) {
			counts.values.set(k, 0);
		}
		next_id = gen::max_key(gen::int_keys(templates)) + 1000;
		Array tk = templates.keys();
		std::vector<std::array<double, 4>> ledges;
		for (int64_t i = 0; i < tk.size(); i++) {
			Dictionary t = templates[tk[i]];
			Variant tt = t.get("terraintype", Variant());
			if ((py::eq(tt, (int64_t)1) || py::eq(tt, (int64_t)2)) && t.has("xmp") && t.has("ymp")) {
				solids.push_back({ num(t["xmp"]), num(t["ymp"]), pnum(t, "wmp"), pnum(t, "hmp") });
			}
			if (t.get("vid", Variant()) == Variant("jungle.ledge")) {
				platforms.push_back({ pnum(t, "xmp"), pnum(t, "ymp"), pnum(t, "wmp"), pnum(t, "hmp") });
			}
		}
		std::stable_sort(platforms.begin(), platforms.end(), [](const Rect &a, const Rect &b) {
			if (a[1] != b[1]) {
				return a[1] < b[1];
			}
			return a[0] < b[0];
		});
		Variant bm = scene.get("bounds_mp", Variant());
		Array b = py::truthy(bm) ? (Array)bm : Array();
		double defaults[4] = { -262144, 90112, 1024000, 712704 };
		for (int i = 0; i < 4; i++) {
			bounds[i] = b.size() == 4 ? num(b[i]) : defaults[i];
		}
		bool any_floor = false;
		double floor_y = 0;
		std::vector<Dictionary> markers;
		for (int64_t i = 0; i < tk.size(); i++) {
			Dictionary t = templates[tk[i]];
			if (py::eq(t.get("terraintype", Variant()), (int64_t)1) && pnum(t, "damage") >= 1000) {
				floor_y = any_floor ? std::min(floor_y, num(t["ymp"])) : num(t["ymp"]);
				any_floor = true;
			}
			if (py::eq(t.get("terraintype", Variant()), (int64_t)4) && t.has("xmp") && t.has("ymp")) {
				markers.push_back(t);
			}
		}
		pit_y = any_floor ? floor_y : bounds[3];
		if (markers.size() >= 3) {
			double mx0 = INF, my0 = INF, mx1 = -INF, my1 = -INF;
			for (auto &m : markers) {
				mx0 = std::min(mx0, num(m["xmp"]));
				my0 = std::min(my0, num(m["ymp"]));
				mx1 = std::max(mx1, num(m["xmp"]));
				my1 = std::max(my1, num(m["ymp"]));
			}
			bounds[0] = mx0;
			bounds[1] = my0;
			bounds[2] = mx1;
			bounds[3] = my1;
		}
		Array ids = pack.run_objects.keys();
		for (int64_t i = 0; i < ids.size(); i++) {
			add_row(py::to_int(ids[i]), pack.run_objects[ids[i]], 0.);
		}
		promote_room();
		boss_hp = num(fauna["SOLO_HP"]) * num(fauna["COOP_HP_MULTIPLIER"]);
		boss_hp_at = 0.;
		boss_hp_sent = py::round(boss_hp);
		for (int64_t part : parts) {
			own_batch.modify(part, "HITPOINTS", py::round(boss_hp));
			own_batch.modify(part, "MAXHITPOINTS", py::round(boss_hp));
		}
		pincer_pairs = py::deepcopy(pack.run_pincers);
		for (int64_t i = 0; i < pincer_pairs.size(); i++) {
			PincerTimer t;
			t.remain = own_rng.uniform(0.0, F("PINCER_CD_S"));
			pincer_timers[py::to_int(((Dictionary)pincer_pairs[i])["left"])] = t;
		}
	}

	PyRandom &rng() override { return own_rng; }
	DeltaBatch &batch() override { return own_batch; }
	int64_t offset(double at) override { return std::max((int64_t)0, py::round((at - frame_start) * 1000.)); }
	DeltaBatch *delta_batch() override { return &own_batch; }
	void set_bridge(Bridge *p) override { live_bridge = p; }
	std::vector<const PlayerState *> combat_players() override { return active_players(live_bridge); }
	const PlayerState *target_player(const std::array<double, 2> &origin) override { return dumb_nearest(live_bridge, origin[0], origin[1]); }

	// JungleRoomActors._add_actor
	Row &add_row(int64_t objid, const Dictionary &props, double at, const std::string &kind = "static", const Variant &hp = Variant(), const Ai *ai = nullptr,
			const double *vel = nullptr, const double *accel = nullptr, std::optional<int64_t> parent = std::nullopt) {
		Row row;
		row.objid = objid;
		row.props = py::deepcopy(props);
		row.kind = kind;
		row.hp = hp;
		if (ai) {
			row.ai = *ai;
		}
		row.vid = props.get("vid", "");
		row.npc = kind == "npc";
		row.parent = parent;
		row.pos = { pnum(props, "xmp"), pnum(props, "ymp") };
		if (vel) {
			row.vel[0] = vel[0];
			row.vel[1] = vel[1];
		}
		if (accel) {
			row.accel[0] = accel[0];
			row.accel[1] = accel[1];
		}
		row.sent = row.pos;
		row.sent_at = row.send_at = at;
		row.facing = pnum(props, "facing");
		return actors.set(objid, row);
	}

	int64_t create(const String &vid, Dictionary props, double at, const std::string &kind = "npc", const Variant &hp = Variant(), const Ai *ai = nullptr,
			const double *vel = nullptr, const double *accel = nullptr, std::optional<int64_t> parent = std::nullopt) override {
		next_id += 1;
		int64_t objid = next_id;
		Dictionary full = props.duplicate(false);
		full["vid"] = vid;
		if (!full.has("ownertype")) {
			full["ownertype"] = (int64_t)2;
		}
		add_row(objid, full, at, kind, hp, ai, vel, accel, parent);
		std::string err;
		own_batch.create(objid, dumb_normalize(*layouts, "Properties", py::deepcopy(full), &err), parent ? *parent : 0, offset(at));
		counts.add("spawns");
		return objid;
	}

	// JungleRoomActors._sync_actor, and the boss's hopper waypoints
	void sync_actor(Row &row, double at, std::optional<double> interval = std::nullopt) override {
		if (row.ai.species != "hopper") {
			if (row.native_motion || at < row.send_at) {
				return;
			}
			if (std::fabs(row.pos[0] - row.sent[0]) < 256 && std::fabs(row.pos[1] - row.sent[1]) < 256) {
				return;
			}
			int64_t dt_ms = std::max((int64_t)1, py::round((at - row.sent_at) * 1000.));
			own_batch.move_to(row.objid, py::round(row.pos[0]), py::round(row.pos[1]), dt_ms, offset(at));
			row.sent = row.pos;
			row.sent_at = at;
			row.send_at = at + (interval ? *interval : (row.kind == "projectile" ? 0.05 : 0.08));
			return;
		}
		Ai &ai = row.ai;
		bool g = ai.grounded, b = ai.birth_arc;
		int64_t d = ai.dir;
		if (at < row.send_at && row.has_motion_state && row.ms_grounded == g && row.ms_birth_arc == b && row.ms_dir == d) {
			return;
		}
		double x = row.pos[0], y = row.pos[1], vx = ai.vel[0], vy = ai.vel[1];
		double gravity = F("HOPPER_GRAVITY_MP_S2"), cap = F("HOPPER_FALL_CAP_MP_S");
		Array points;
		Dictionary start;
		start["xmp_"] = py::round(x);
		start["ymp_"] = py::round(y);
		Dictionary first;
		first["xmp_"] = py::round(x);
		first["ymp_"] = py::round(y);
		first["dt_"] = (int64_t)1;
		first["pos_"] = (int64_t)0;
		first["start_"] = start;
		points.push_back(first);
		double pw = num(row.props["wmp"]), ph = num(row.props["hmp"]);
		for (int index = 1; index < 6; index++) {
			double t = index * .02;
			double delay = std::min(t, ai.birth_delay);
			double active = t - delay;
			double acceleration = std::min(active, std::max(0., (cap - vy) / gravity));
			double nx = x + vx * t;
			double ny = y + vy * (delay + acceleration) + .5 * gravity * acceleration * acceleration;
			ny += cap * (active - acceleration);
			if (ai.grounded) {
				nx = x;
				ny = y;
			} else if (vy + gravity * active > 0) {
				for (auto &p : platforms) {
					if (p[0] <= nx + pw / 2 && nx + pw / 2 <= p[0] + p[2] && y + ph <= p[1] + 1 && ny + ph >= p[1]) {
						ny = p[1] - ph;
					}
				}
			}
			Dictionary point;
			point["xmp_"] = py::round(nx);
			point["ymp_"] = py::round(ny);
			point["dt_"] = (int64_t)20;
			points.push_back(point);
		}
		Dictionary waypoint;
		waypoint["points_"] = points;
		Dictionary move;
		move["waypoint_"] = waypoint;
		own_batch.modify(row.objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", move, offset(at));
		row.has_motion_state = true;
		row.ms_grounded = g;
		row.ms_birth_arc = b;
		row.ms_dir = d;
		row.sent = row.pos;
		row.sent_at = at;
		row.send_at = at + .08;
	}

	void retire(int64_t objid, const Variant &reason, double at, bool native = false) override {
		Row row;
		if (!actors.pop(objid, &row)) {
			return;
		}
		retired.insert(objid);
		bool hp_death = py::eq(reason, (int64_t)2) || reason == Variant("HITPOINTS") || reason == Variant("DESTROYREASON_HITPOINTS");
		if (row.kind == "npc" && row.ai.species != "hopper" && hp_death) {
			supplies->killed(row.pos[0] + pnum(row.props, "wmp") / 2., row.pos[1] + pnum(row.props, "hmp") / 2.);
		}
		if (!native) {
			int64_t code = reason.get_type() == Variant::INT ? (int64_t)reason : 1;
			own_batch.destroy(objid, 1, code == 2 ? "HITPOINTS" : code == 6 ? "LIFETIME" : "INTERNAL", offset(at));
		}
	}

	// JungleRoomActors.spawn_props over JungleBossPack.species_props
	Dictionary spawn_props(const String &vid) override {
		Dictionary spawn = fauna["SPAWN_PROPS"];
		Dictionary props = spawn.has(vid) ? ((Dictionary)spawn[vid]).duplicate(false) : Dictionary();
		Array tk = templates.keys();
		for (int64_t i = 0; i < tk.size(); i++) {
			Dictionary p = templates[tk[i]];
			if (p.get("vid", Variant()) == Variant(vid)) {
				Dictionary recorded = py::deepcopy(p);
				Array keys = recorded.keys();
				for (int64_t k = 0; k < keys.size(); k++) {
					if (!props.has(keys[k])) {
						props[keys[k]] = recorded[keys[k]];
					}
				}
				break;
			}
		}
		props["ownertype"] = (int64_t)2;
		return props;
	}

	void transform(Row &row, const String &vid, const std::string &species, int64_t hp, double at) override {}

	// JungleBossLiveSession._chain_tick: links held at the link spacing
	void chain_tick(Row &row, double at) override {
		std::vector<int64_t> chain = row.chain;
		double need = F("SNAKE_LINK_MP");
		for (size_t order = 1; order < chain.size(); order++) {
			Row *link = actors.find(chain[order]), *parent = actors.find(chain[order - 1]);
			if (link == nullptr || parent == nullptr) {
				continue;
			}
			double dx = link->pos[0] - parent->pos[0], dy = link->pos[1] - parent->pos[1];
			double dist = py::hypot(dx, dy);
			if (dist > 1) {
				link->pos = { parent->pos[0] + dx / dist * need, parent->pos[1] + dy / dist * need };
			}
		}
	}

	void enqueue(double at, const Dictionary &action) {
		sequence += 1;
		queue.push_back({ at, sequence, action });
		std::push_heap(queue.begin(), queue.end(), std::greater<Queued>());
	}

	void attach_worm(int64_t head, const std::vector<int64_t> &body, int64_t tail, double at) {
		Row *row = actors.find(head);
		if (row == nullptr) {
			return;
		}
		row->kind = "npc";
		row->npc = true;
		if (!py::truthy(row->hp)) {
			row->hp = fauna["SNAKE_HEAD_HP"];
		}
		Ai ai;
		ai.species = "snake";
		row->ai = ai;
		std::vector<int64_t> links{ head };
		links.insert(links.end(), body.begin(), body.end());
		links.push_back(tail);
		double angle = row->facing * (PI / 180.0);
		double vx = std::cos(angle), vy = std::sin(angle);
		double mag = py::hypot(vx, vy);
		if (!mag) {
			mag = 1.;
		}
		double ux = vx / mag, uy = vy / mag;
		double link_mp = F("SNAKE_LINK_MP");
		for (size_t index = 0; index < links.size(); index++) {
			Row *link = actors.find(links[index]);
			if (link == nullptr) {
				continue;
			}
			link->kind = index == 0 ? "npc" : "chain";
			link->parent = head;
			link->link_index = (int64_t)index;
			if (index) {
				double off = link_mp * (double)index;
				link->pos = { row->pos[0] - ux * off, row->pos[1] - uy * off };
				Dictionary relative;
				relative["objid_"] = links[index - 1];
				Dictionary follow;
				follow["maxdist_"] = py::round(link_mp / 256.);
				Dictionary move;
				move["relativeto_"] = relative;
				move["follow_"] = follow;
				own_batch.modify(links[index], "MOVE", Variant(), Variant(), Variant(), "Properties_Move", move, offset(at));
			}
		}
		row->chain = links;
	}

	void promote_room() {
		for (int64_t part : parts) {
			Row *row = actors.find(part);
			if (row == nullptr) {
				continue;
			}
			row->kind = part == head_id ? "boss" : "part";
			row->parent = head_id;
		}
		initial_worm_heads.clear();
		for (int64_t i = 0; i < pack.run_worms.size(); i++) {
			Dictionary worm = pack.run_worms[i];
			int64_t head = py::to_int(worm["head"]);
			std::vector<int64_t> body;
			Array b = worm["body"];
			for (int64_t j = 0; j < b.size(); j++) {
				body.push_back(py::to_int(b[j]));
			}
			attach_worm(head, body, py::to_int(worm["tail"]), 0.);
			initial_worm_heads.push_back(head);
		}
		for (int64_t i = 0; i < pack.run_hives.size(); i++) {
			int64_t oid = py::to_int(pack.run_hives[i]);
			Variant hp = ((Dictionary)pack.run_objects[oid]).get("hitpoints", Variant());
			activate_hive(oid, py::truthy(hp) ? py::to_int(hp) : py::to_int(fauna["HIVE_HP"]));
		}
		for (int64_t i = 0; i < pack.run_skitters.size(); i++) {
			activate_skitter(py::to_int(pack.run_skitters[i]));
		}
	}

	int64_t snake_cap() { return py::to_int(((Array)fauna["SNAKE_ALIVE_CAP"])[phase_index(controller ? controller->phase : 1)]); }

	std::array<double, 2> worm_spawn_point(std::optional<int64_t> edge_in) {
		double x0 = bounds[0], y0 = bounds[1], x1 = bounds[2], y1 = bounds[3];
		Array mr = fauna["SNAKE_SPAWN_MARGIN_RANGE_MP"];
		double margin = own_rng.uniform(num(mr[0]), num(mr[1]));
		int64_t edge = edge_in ? *edge_in : own_rng.randrange(4);
		if (edge == 0) {
			return { x0 - margin, y0 + own_rng.random() * (y1 - y0) };
		}
		if (edge == 1) {
			return { x1 + margin, y0 + own_rng.random() * (y1 - y0) };
		}
		if (edge == 2) {
			return { x0 + own_rng.random() * (x1 - x0), y0 - margin };
		}
		double x = x0 + own_rng.random() * (x1 - x0);
		Array bottom = fauna["SNAKE_BOTTOM_MARGIN_MP"];
		return { x, y1 - own_rng.uniform(num(bottom[0]), num(bottom[1])) };
	}

	std::optional<int64_t> spawn_worm(double at, std::array<double, 2> position) {
		int64_t alive = 0;
		for (int64_t oid : actors.order) {
			alive += actors.find(oid)->ai.species == "snake" ? 1 : 0;
		}
		if (alive >= snake_cap()) {
			counts.add("cap_skips");
			return std::nullopt;
		}
		Dictionary base = spawn_props("jungle.snakehead"), body_props = spawn_props("jungle.snakebody"), tail_props = spawn_props("jungle.snaketail");
		for (Dictionary *p : { &base, &body_props, &tail_props }) {
			p->erase("move");
			p->erase("lifetime");
		}
		double x = position[0], y = position[1];
		auto at_xy = [&](Dictionary p) {
			Dictionary out = p.duplicate(false);
			out["xmp"] = (int64_t)x;
			out["ymp"] = (int64_t)y;
			return out;
		};
		int64_t head = create("jungle.snakehead", at_xy(base), at, "npc", fauna["SNAKE_HEAD_HP"]);
		counts.add("worms");
		std::vector<int64_t> chain{ head };
		for (int64_t i = 0; i < py::to_int(fauna["SNAKE_BODY_COUNT"]); i++) {
			chain.push_back(create("jungle.snakebody", at_xy(body_props), at, "chain"));
		}
		int64_t tail = create("jungle.snaketail", at_xy(tail_props), at, "chain");
		chain.push_back(tail);
		attach_worm(head, std::vector<int64_t>(chain.begin() + 1, chain.end() - 1), tail, at);
		double cx = (bounds[0] + bounds[2]) / 2, cy = (bounds[1] + bounds[3]) / 2;
		double dx = cx - x, dy = cy - y;
		double dist = py::hypot(dx, dy);
		if (dist > 1) {
			double speed = F("SNAKE_SPEED_MP_S");
			Row &h = *actors.find(head);
			h.ai.vel[0] = dx / dist * speed;
			h.ai.vel[1] = dy / dist * speed;
		}
		counts.add("npcs");
		return head;
	}

	bool platform_has_skitter(const Rect &platform) {
		for (int64_t oid : actors.order) {
			Row &r = *actors.find(oid);
			if (r.ai.species == "skitter" && r.ai.platform && *r.ai.platform == platform) {
				return true;
			}
		}
		return false;
	}

	std::optional<int64_t> spawn_skitter(double at, const Rect *platform) {
		int64_t alive = 0;
		for (int64_t oid : actors.order) {
			alive += actors.find(oid)->npc ? 1 : 0;
		}
		if (alive >= py::to_int(fauna["NPC_CAP"]) || platforms.empty()) {
			counts.add("cap_skips");
			return std::nullopt;
		}
		if (platform == nullptr) {
			return std::nullopt;
		}
		double px = (*platform)[0], py_ = (*platform)[1], pw = (*platform)[2];
		Dictionary props = spawn_props("jungle.skitterup");
		props["xmp"] = (int64_t)(px + pw / 2 - 7680);
		props["ymp"] = (int64_t)(py_ - 12288);
		props["hitpoints"] = fauna["SKITTER_HP"];
		int64_t oid = create("jungle.skitterup", props, at, "npc", fauna["SKITTER_HP"]);
		activate_skitter(oid);
		Row &row = *actors.find(oid);
		row.ai.platform = *platform;
		row.pos = { num(props["xmp"]), num(props["ymp"]) };
		counts.add("npcs");
		return oid;
	}

	void roll_pass_skitters(double at, double head_x, double head_y, int64_t direction, double head_w = 172032.) {
		if (!has_pass_platforms) {
			has_pass_platforms = true;
			pass_platforms.clear();
		}
		int64_t phase_i = phase_index(controller ? controller->phase : 1);
		double chance = at_index(fauna, "SKITTER_PASS_CHANCE", phase_i);
		double inset = F("SKITTER_PASS_Y_INSET_MP");
		for (const Rect &platform : std::vector<Rect>(platforms)) {
			if (pass_platforms.count(platform)) {
				continue;
			}
			double px = platform[0], py_ = platform[1], pw = platform[2], ph = platform[3];
			if (py_ - 12288 < head_y + inset || py_ + ph > head_y + head_w - inset) {
				continue;
			}
			bool passed = direction > 0 ? head_x + head_w / 2 >= px + pw / 2 : head_x + head_w / 2 <= px + pw / 2;
			if (!passed) {
				continue;
			}
			bool overlapping = false;
			for (int64_t part : parts) {
				Row *row = actors.find(part);
				if (row == nullptr) {
					continue;
				}
				if (row->pos[0] <= px + pw / 2 - 7680 && row->pos[0] + pnum(row->props, "wmp", head_w) >= px + pw / 2 + 7680 && row->pos[1] + inset <= py_ - 12288 &&
						row->pos[1] + pnum(row->props, "hmp", head_w) - inset >= py_ + ph) {
					overlapping = true;
					break;
				}
			}
			if (!overlapping) {
				continue;
			}
			pass_platforms.insert(platform);
			if (platform_has_skitter(platform)) {
				continue;
			}
			if (own_rng.random() < chance) {
				spawn_skitter(at, &platform);
			}
		}
	}

	Dictionary to_move(double x1, double y1, int64_t dt, double x0, double y0) {
		Dictionary start;
		start["xmp_"] = (int64_t)x0;
		start["ymp_"] = (int64_t)y0;
		Dictionary to;
		to["xmp_"] = (int64_t)x1;
		to["ymp_"] = (int64_t)y1;
		to["dt_"] = dt;
		to["pos_"] = (int64_t)0;
		to["start_"] = start;
		Dictionary move;
		move["to_"] = to;
		return move;
	}

	void boss_pass(const Dictionary &event, double at) {
		Array s = event["start"], e = event["end"];
		double x0 = num(s[0]), y0 = num(s[1]), x1 = num(e[0]), y1 = num(e[1]);
		double duration_s = num(event["duration_s"]);
		int64_t duration_ms = std::max((int64_t)1, py::round(duration_s * 1000.));
		Row &row = *actors.find(head_id);
		row.pass_start = { x0, y0 };
		Variant d = event.get("dir", Variant());
		row.dir = py::truthy(d) ? py::to_int(d) : (x1 > x0 ? 1 : -1);
		row.pos = { x0, y0 };
		row.pos_end = { x1, y1 };
		row.pass_at = at;
		row.has_pass = true;
		row.pass_dur = std::max(1e-3, duration_s);
		has_pass_platforms = true;
		pass_platforms.clear();
		bool first_pass = *counts.values.find("boss_passes") == 0;
		double speed = std::fabs(x1 - x0) / row.pass_dur;
		for (int64_t part : segments_tail) {
			Row *link = actors.find(part);
			if (link == nullptr) {
				continue;
			}
			auto f = offsets_x.find(part);
			double maxgap = f == offsets_x.end() ? F("PART_SPACING") : f->second;
			if (first_pass) {
				link->pos = { x0, y0 };
				own_batch.modify(part, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", to_move(x0, y0, 1, x0, y0), offset(at));
			}
			Array a, b;
			a.push_back(x0);
			a.push_back(y0);
			b.push_back(x1);
			b.push_back(y1);
			Dictionary action;
			action["kind"] = "boss_part_pass";
			action["objid"] = part;
			action["start"] = a;
			action["end"] = b;
			action["duration"] = row.pass_dur;
			action["direction"] = row.dir;
			enqueue(at + maxgap / speed, action);
		}
		own_batch.modify(head_id, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", to_move(x1, y1, duration_ms, x0, y0), offset(at));
		own_batch.modify(head_id, "FACING", (int64_t)(row.dir < 0 ? 180 : 0), Variant(), Variant(), String(), Variant(), offset(at));
		counts.add("boss_passes");
	}

	void boss_part_pass(const Dictionary &action, double at) {
		Row *row = actors.find(py::to_int(action["objid"]));
		if (row == nullptr) {
			return;
		}
		Array s = action["start"], e = action["end"];
		Row::PartMotion m;
		m.start = { num(s[0]), num(s[1]) };
		m.end = { num(e[0]), num(e[1]) };
		m.at = at;
		m.duration = num(action["duration"]);
		row->part_motion = m;
		row->pos = m.start;
		row->dir = py::to_int(action["direction"]);
		own_batch.modify(row->objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
				to_move(m.end[0], m.end[1], std::max((int64_t)1, py::round(m.duration * 1000)), m.start[0], m.start[1]), offset(at));
		own_batch.modify(row->objid, "FACING", (int64_t)(row->dir < 0 ? 180 : 0), Variant(), Variant(), String(), Variant(), offset(at));
	}

	static std::array<double, 2> part_position(const Row &row, double at) {
		if (!row.part_motion) {
			return row.pos;
		}
		const Row::PartMotion &m = *row.part_motion;
		double fraction = std::max(0., std::min(1., (at - m.at) / m.duration));
		return { m.start[0] + (m.end[0] - m.start[0]) * fraction, m.start[1] + (m.end[1] - m.start[1]) * fraction };
	}

	std::array<double, 2> head_position(double at) {
		Row &row = *actors.find(head_id);
		if (!row.has_pass) {
			return row.pos;
		}
		double elapsed = std::max(0., at - row.pass_at);
		if (row.pass_dur <= 0) {
			return row.pos_end;
		}
		double frac = std::min(1., elapsed / row.pass_dur);
		return { row.pass_start[0] + (row.pos_end[0] - row.pass_start[0]) * frac, row.pass_start[1] + (row.pos_end[1] - row.pass_start[1]) * frac };
	}

	void boss_defeated(double at) {
		// one line a fight: the parts explode from here for BOSS_DEATH_S
		// (est_boss_check.py times the hits it credits after it)
		UtilityFunctions::print("FULLRUN_JUNGLE_BOSS_DEATH ", at);
		phase = "defeated";
		if (controller) {
			controller->state = "defeated";
		}
		if (!queue.empty()) {
			std::vector<Queued> kept;
			for (auto &q : queue) {
				Variant kind = q.action.get("kind", Variant());
				if (!(kind == Variant("controller") || kind == Variant("fireshot"))) {
					kept.push_back(q);
				}
			}
			queue = kept;
			std::make_heap(queue.begin(), queue.end(), std::greater<Queued>());
		}
		std::vector<int64_t> hitboxes;
		for (int64_t oid : actors.order) {
			Row &r = *actors.find(oid);
			Variant draw = r.props.get("draw", Variant());
			Variant damage = r.props.get("damage", Variant());
			if (draw.get_type() == Variant::BOOL && !(bool)draw && (py::truthy(damage) ? num(damage) : 0.) >= 1000000) {
				hitboxes.push_back(oid);
			}
		}
		for (int64_t oid : hitboxes) {
			retire(oid, (int64_t)1, at);
		}
		for (int64_t part : parts) {
			if (actors.has(part)) {
				own_batch.modify(part, "HITBOXDAMAGE", (int64_t)0, Variant(), Variant(), String(), Variant(), offset(at));
			}
		}
		Array death_shake = fauna["DEATH_SHAKE"];
		own_batch.shake(py::to_int(death_shake[0]), py::to_int(death_shake[1]), offset(at));
		auto hp_pos = head_position(at);
		std::vector<int64_t> live_parts;
		for (int64_t part : parts) {
			if (actors.has(part)) {
				live_parts.push_back(part);
			}
		}
		int64_t count = py::to_int(fauna["BOSSX_COUNT"]);
		double death_s = F("BOSS_DEATH_S");
		for (int64_t index = 0; index < count; index++) {
			double when = at + death_s * ((double)index + own_rng.random()) / (double)count;
			Dictionary action;
			action["kind"] = "bossx";
			if (!live_parts.empty()) {
				Row &part = *actors.find(live_parts[(size_t)own_rng.choice_index((int64_t)live_parts.size())]);
				double spread = 96 * 256;
				double dx = own_rng.uniform(-spread, spread);
				double dy = own_rng.uniform(-spread, spread);
				action["x"] = part.pos[0];
				action["y"] = part.pos[1];
				action["dx"] = dx;
				action["dy"] = dy;
				action["part"] = part.objid;
			} else {
				action["x"] = hp_pos[0];
				action["y"] = hp_pos[1];
				action["dx"] = 0.;
				action["dy"] = 0.;
				action["part"] = Variant();
			}
			enqueue(when, action);
		}
		for (int64_t part : parts) {
			if (actors.has(part)) {
				own_batch.modify(part, "HITPOINTS", (int64_t)0, Variant(), Variant(), String(), Variant(), offset(at));
				own_batch.modify(part, "INVULNERABLE", Variant(), true, Variant(), String(), Variant(), offset(at));
			}
		}
		Dictionary vanish;
		vanish["kind"] = "boss_vanish";
		enqueue(at + death_s, vanish);
	}

	void boss_vanish(double at) {
		own_batch.shake(0, Variant(), offset(at));
		for (int64_t part : parts) {
			if (actors.has(part)) {
				retire(part, (int64_t)6, at);
			}
		}
		std::vector<Queued> kept;
		for (auto &q : queue) {
			if (q.action.get("kind", Variant()) != Variant("boss_part_pass")) {
				kept.push_back(q);
			}
		}
		queue = kept;
		std::make_heap(queue.begin(), queue.end(), std::greater<Queued>());
	}

	void fireshot_volley(double at, const Variant &count, const Variant &aimed_v) {
		if (!actors.has(head_id)) {
			return;
		}
		int64_t phase_i = phase_index(controller ? controller->phase : 1);
		if (own_rng.random() < at_index(fauna, "FIRESHOT_EMPTY_CHANCE", phase_i)) {
			counts.add("empty_volleys");
			return;
		}
		if (parts.empty()) {
			return;
		}
		bool aimed = aimed_v.get_type() == Variant::NIL ? own_rng.random() < at_index(fauna, "FIRESHOT_AIM_CHANCE", phase_i) : (bool)aimed_v;
		int64_t run;
		if (count.get_type() != Variant::NIL) {
			run = py::to_int(count);
		} else if (aimed) {
			run = 1;
		} else {
			Array burst = ((Array)fauna["FIRESHOT_BURST_SIZE"])[phase_i];
			run = own_rng.randint(py::to_int(burst[0]), py::to_int(burst[1]));
		}
		auto target = player_center(nullptr);
		int64_t best = parts[0];
		double best_d = INF;
		for (int64_t i : parts) {
			Row &r = *actors.find(i);
			double d = py::hypot(r.pos[0] + pnum(r.props, "wmp", 172032) / 2 - target[0], r.pos[1] + pnum(r.props, "hmp", 172032) / 2 - target[1]);
			if (d < best_d) {
				best = i;
				best_d = d;
			}
		}
		for (int64_t index = 0; index < run; index++) {
			Dictionary action;
			action["kind"] = "fireshot";
			action["part"] = best;
			action["aimed"] = aimed;
			enqueue(at + (double)index * F("FIRESHOT_RUN_GAP_S"), action);
		}
	}

	void fireshot_shot(int64_t part, double at, bool aimed) {
		Row *row = actors.find(part);
		Row *head = actors.find(head_id);
		if (row == nullptr || head == nullptr) {
			return;
		}
		int64_t direction = row->dir ? row->dir : (head->dir ? head->dir : -1);
		double w = pnum(row->props, "wmp", F("BOSS_HEAD_WMP")), h = pnum(row->props, "hmp", F("BOSS_HEAD_WMP"));
		auto position = part == head_id ? head_position(at) : part_position(*row, at);
		double wmp0 = at_index(fauna, "FIRESHOT_WMP", 0);
		double mx = position[0] + w / 2. - wmp0 / 2, my = position[1] + h / 2. - wmp0 / 2;
		std::array<double, 2> origin{ mx + 8192, my + 8192 };
		auto target = player_center(&origin);
		double angle = aimed ? std::atan2(target[1] - my - 8192, target[0] - mx - 8192)
							 : (double)((direction < 0 ? 180 : 0) + own_rng.randint(-90, 90)) * (PI / 180.0);
		double speed = at_index(fauna, "FIRESHOT_SPEED_MP_S", 0);
		double vel[2] = { std::cos(angle) * speed, std::sin(angle) * speed };
		int64_t oid = spawn_shot("fireshot1", part, at, { mx, my }, vel, degrees(angle));
		actors.find(oid)->split_facing = direction < 0 ? 180 : 0;
	}

	void split_fireshot(Row &row, double at) {
		Dictionary shots = fauna["SHOTS"];
		if (!shots.has(row.shot)) {
			return;
		}
		Dictionary spec = shots[row.shot];
		if (!py::truthy(spec.get("children", Variant()))) {
			return;
		}
		int64_t index = py::to_int(spec["tier"]);
		double speed = at_index(fauna, "FIRESHOT_SPEED_MP_S", std::min((int64_t)2, index + 1));
		int64_t count = py::to_int(((Array)fauna["FIRESHOT_CHILDREN"])[index]);
		double spacing = at_index(fauna, "FIRESHOT_SPACING_DEG", index);
		double base = row.split_facing;
		double shift = (num(row.props["wmp"]) - at_index(fauna, "FIRESHOT_WMP", index + 1)) / 2;
		std::array<double, 2> position{ row.pos[0] + shift, row.pos[1] + shift };
		int64_t objid = row.objid;
		String key = "fireshot" + String::num_int64(index + 2);
		for (int64_t slot = 0; slot < count; slot++) {
			double deg = base + spacing * (double)slot;
			double angle = deg * (PI / 180.0);
			double vel[2] = { std::cos(angle) * speed, std::sin(angle) * speed };
			int64_t spawned = spawn_shot(key, objid, at, position, vel, deg);
			if (slot == 0) {
				own_batch.sound(spawned, "jungle.shotsplit", offset(at));
			}
		}
		counts.add("splits");
	}

	void spawn_bossx(double x, double y, double at, double dx, double dy) {
		Dictionary props = spawn_props("jungle.bossx");
		props["xmp"] = (int64_t)(x + dx);
		props["ymp"] = (int64_t)(y + dy);
		props["lifetime"] = fauna["BOSSX_LIFETIME_MS"];
		int64_t oid = create("jungle.bossx", props, at, "fx");
		actors.find(oid)->expire = at + F("BOSSX_LIFETIME_MS") / 1000.;
		own_batch.sound(oid, "jungle.bossx", offset(at));
	}

	void controller_event(const Dictionary &event) {
		String kind = event["kind"];
		double at = event.has("at") ? num(event["at"]) : room_time;
		if (phase == "defeated") {
			return;
		}
		if (kind == "boss_activate") {
			phase = "sweep";
			for (int64_t part : parts) {
				own_batch.modify(part, "HITPOINTS", py::round(boss_hp), Variant(), Variant(), String(), Variant(), offset(at));
				own_batch.modify(part, "MAXHITPOINTS", py::round(boss_hp), Variant(), Variant(), String(), Variant(), offset(at));
			}
			boss_hp_at = at;
			boss_hp_sent = py::round(boss_hp);
		} else if (kind == "boss_pass") {
			boss_pass(event, at);
		} else if (kind == "boss_hold") {
			phase = "dwell";
		} else if (kind == "phase") {
			own_batch.world_sound(fauna["PHASE_SOUND"], offset(at));
			Array shake = fauna["PHASE_SHAKE"];
			own_batch.shake(py::to_int(shake[0]), py::to_int(shake[1]), offset(at));
		} else if (kind == "snake_wave") {
			int64_t edge = own_rng.randrange(4);
			Variant c = event.get("count", (int64_t)1);
			for (int64_t i = 0; i < py::to_int(c); i++) {
				spawn_worm(at, worm_spawn_point(edge));
			}
		} else if (kind == "skitter_wave") {
			spawn_skitter(at, nullptr);
		} else if (kind == "fireshot_volley") {
			fireshot_volley(at, event.get("count", Variant()), event.get("aimed", Variant()));
		} else if (kind == "boss_defeated") {
			boss_defeated(at);
		}
	}

	void npc_tick(Row &row, double dt, double at) {
		const std::string species = row.ai.species;
		if (species == "snake") {
			snake_tick(row, dt, at);
		} else if (species == "skitter") {
			skitter_tick(row, dt, at);
		} else if (species == "pod") {
			pod_tick(row, at);
		} else if (species == "hive") {
			hive_tick(row, at);
		} else if (species == "hopper") {
			hopper_tick(row, dt, at);
		}
	}

	void step_npcs(double start, double end) {
		double dt = std::max(0., end - start);
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			Row *row = actors.find(oid);
			if (row == nullptr || row->kind != "npc" || retired.count(oid)) {
				continue;
			}
			npc_tick(*row, dt, end);
			row = actors.find(oid);
			if (row != nullptr) {
				sync_actor(*row, end);
			}
		}
	}

	bool outside(double x, double y, const Dictionary &props) const {
		return x < bounds[0] - 400000 || y < bounds[1] - 400000 || x + pnum(props, "wmp") > bounds[2] + 400000 || y + pnum(props, "hmp") > bounds[3] + 400000;
	}
	bool blocked(double x, double y, const Dictionary &props, const String &shot) const {
		if (shot == "fireshot1" || shot == "fireshot2" || shot == "fireshot3") {
			return false;
		}
		Dictionary shots = fauna["SHOTS"];
		Dictionary spec = shots.has(shot) ? (Dictionary)shots[shot] : Dictionary();
		if (!py::truthy(spec.get("terrain", Variant()))) {
			return outside(x, y, props);
		}
		double w = pnum(props, "wmp"), h = pnum(props, "hmp");
		for (auto &s : solids) {
			if (x < s[0] + s[2] && x + w > s[0] && y < s[1] + s[3] && y + h > s[1]) {
				return true;
			}
		}
		return outside(x, y, props);
	}

	void step_projectiles(double start, double end) {
		double dt = std::max(0., end - start);
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			Row *rp = actors.find(oid);
			if (rp == nullptr) {
				continue;
			}
			Row &row = *rp;
			if (row.kind == "fx") {
				if (row.expire && end >= *row.expire) {
					retire(oid, (int64_t)6, end);
				}
				continue;
			}
			if (row.kind != "projectile" || retired.count(oid)) {
				continue;
			}
			double vx = row.vel[0], vy = row.vel[1], ax = row.accel[0], ay = row.accel[1];
			double nx = row.pos[0] + (vx + ax * dt / 2) * dt;
			double ny = row.pos[1] + (vy + ay * dt / 2) * dt;
			row.vel[0] = vx + ax * dt;
			row.vel[1] = vy + ay * dt;
			row.pos = { nx, ny };
			bool expired = row.expire && end >= *row.expire;
			if ((row.shot == "fireshot1" || row.shot == "fireshot2") && expired) {
				row.send_at = 0.;
				sync_actor(row, end);
				split_fireshot(row, end);
				retire(oid, (int64_t)6, end);
				continue;
			}
			bool hit = blocked(nx, ny, row.props, row.shot);
			if (expired || hit) {
				row.send_at = 0.;
				sync_actor(row, end);
				if (expired) {
					counts.add("lifetime");
					retire(oid, (int64_t)6, end);
				} else {
					counts.add("wall_hits");
					retire(oid, (int64_t)1, end);
				}
				continue;
			}
			sync_actor(row, end);
		}
	}

	void step_boss(double start, double end) {
		Row *head = actors.find(head_id);
		if (head == nullptr || !head->has_pass) {
			return;
		}
		if (phase == "defeated") {
			head->pos = head_position(end);
			for (int64_t part : segments_tail) {
				Row *prow = actors.find(part);
				if (prow != nullptr) {
					prow->pos = part_position(*prow, end);
				}
			}
			return;
		}
		auto position = head_position(end);
		head->pos = position;
		int64_t direction = head->dir ? head->dir : -1;
		bool holding = controller && controller->state == "dwell";
		for (int64_t part : segments_tail) {
			Row *prow = actors.find(part);
			if (prow != nullptr) {
				prow->pos = part_position(*prow, end);
			}
		}
		if (!holding) {
			roll_pass_skitters(end, position[0], position[1], direction);
		}
		Variant tv = boss.get("tell", Variant());
		int64_t tell_id = py::truthy(tv) ? py::to_int(tv) : 0;
		Row *tell = actors.find(tell_id);
		if (tell != nullptr) {
			Dictionary t = templates.get(String::num_int64(tell_id), Dictionary());
			Dictionary move = dict_or_empty(t.get("move", Variant()));
			Dictionary to = dict_or_empty(move.get("to", Dictionary()));
			Variant xv = to.get("xmp", Variant());
			double off = std::fabs(py::truthy(xv) ? num(xv) : F("BOSS_TELL_OFFSET_MP"));
			tell->pos = { position[0] + (double)direction * off, position[1] };
			sync_actor(*tell, end, 0.05);
		}
	}

	void npc_died(int64_t objid, Row &row, double at) {
		if (row.ai.species == "hopper") {
			hopper_burst(row, at);
		} else if (row.ai.species == "snake") {
			for (int64_t oid : std::vector<int64_t>(row.chain)) {
				if (oid != objid && actors.has(oid)) {
					retire(oid, (int64_t)2, at);
				}
			}
		}
		retire(objid, (int64_t)2, at);
		if (controller) {
			Array events = controller->npc_died(objid);
			for (int64_t i = 0; i < events.size(); i++) {
				Dictionary e = ((Dictionary)events[i]).duplicate(false);
				e["at"] = at;
				Dictionary action;
				action["kind"] = "controller";
				action["event"] = e;
				enqueue(at, action);
			}
		}
	}

	void feedback(const Dictionary &event) {
		if (event.has("ownerid")) {
			Variant o = event["ownerid"];
			int64_t owner = py::truthy(o) ? py::to_int(o) : 0;
			if (owner != 0 && owner != 1) {
				return;
			}
		}
		Variant v = event.get("victim", Variant());
		int64_t victim = py::truthy(v) ? py::to_int(v) : 0;
		Row *row = actors.find(victim);
		if (row == nullptr) {
			return;
		}
		Variant kind = event.get("kind", Variant());
		if (kind == Variant("damage")) {
			Variant val = event.get("value", Variant());
			int64_t value = py::truthy(val) ? py::to_int(val) : 0;
			if (value <= 0) {
				return;
			}
			counts.add("native_damage");
			if (std::find(parts.begin(), parts.end(), victim) != parts.end() && controller) {
				controller->add_damage((double)value);
				int64_t remaining = std::max((int64_t)1, (int64_t)std::ceil(controller->remaining_hp()));
				if (remaining <= 1 || room_time >= boss_hp_at) {
					for (int64_t part : parts) {
						own_batch.modify(part, "HITPOINTS", remaining, Variant(), Variant(), String(), Variant(), offset(room_time));
						own_batch.modify(part, "MAXHITPOINTS", py::round(boss_hp), Variant(), Variant(), String(), Variant(), offset(room_time));
					}
					boss_hp_at = room_time + 0.05;
					boss_hp_sent = remaining;
				}
				sync_boss_guard(room_time);
				if (controller->defeated() && phase != "defeated") {
					boss_defeated(room_time);
				}
			} else if (row->hp.get_type() != Variant::NIL) {
				Variant hp = row->hp.get_type() == Variant::INT ? Variant((int64_t)row->hp - value) : Variant(num(row->hp) - (double)value);
				row->hp = hp;
				if (num(hp) <= 0) {
					npc_died(victim, *row, room_time);
				} else {
					own_batch.modify(victim, "HITPOINTS", hp, Variant(), Variant(), String(), Variant(), offset(room_time));
				}
			}
		} else if (kind == Variant("destroy")) {
			Variant r = event.get("reason", Variant());
			int64_t value = py::truthy(r) ? py::to_int(r) : 1;
			counts.add("native_destroy");
			if (row->kind == "npc" || row->kind == "projectile" || row->kind == "chain" || row->kind == "fx") {
				if (row->ai.species == "pod" && value == 6) {
					pod_fire(*row, room_time);
					return;
				}
				if (row->kind == "projectile" && value == 6) {
					split_fireshot(*row, room_time);
				}
				row = actors.find(victim);
				if (row != nullptr && row->ai.species == "snake") {
					for (int64_t oid : std::vector<int64_t>(row->chain)) {
						if (oid != victim) {
							retire(oid, value, room_time);
						}
					}
					if (controller) {
						Array events = controller->npc_died(victim);
						for (int64_t i = 0; i < events.size(); i++) {
							Dictionary e = ((Dictionary)events[i]).duplicate(false);
							e["at"] = room_time;
							Dictionary action;
							action["kind"] = "controller";
							action["event"] = e;
							enqueue(room_time, action);
						}
					}
				}
				retire(victim, value, room_time, true);
			}
		}
	}

	// The snake's hit points fall only while its phase's pool is not spent
	// (remaining_hp floors there until the phase's timer) and not before it
	// wakes (dormant); in phase 4 a hit after kill_unlocked arms the kill. The
	// rule and what a refusal does: fullrun_boss_guard.h.
	BossGuard guard;
	std::vector<int64_t> guard_parts; // the parts that take damage
	void sync_boss_guard(double) {
		if (!controller || phase == "defeated" || controller->state == "defeated") {
			guard.sync(false, false, false);
			return;
		}
		if (guard_parts.empty()) {
			guard_parts.clear();
			for (int64_t part : parts) {
				Row *row = actors.find(part);
				if (row != nullptr && !py::truthy(row->props.get("invulnerable", Variant(false)))) {
					guard_parts.push_back(part);
				}
			}
		}
		guard.sync(true, controller->state != "dormant",
				BossGuard::spent(controller->phase_damage, controller->pool(phase_index(controller->phase))),
				controller->phase == 4 && controller->kill_unlocked);
	}

	void step(double dt) override {
		const PlayerState *state = live_bridge->player();
		if (state != nullptr) {
			player = state;
		}
		frame_start = room_time;
		if (!controller && state != nullptr && state->alive) {
			controller = std::make_unique<BossController>(fauna, scene, seed);
			if (!initial_worm_heads.empty()) {
				controller->worms = std::set<int64_t>(initial_worm_heads.begin(), initial_worm_heads.end());
			}
			room_time = frame_start = 0.;
		}
		Array fb = live_bridge->poll_events();
		for (int64_t i = 0; i < fb.size(); i++) {
			if (fb[i].get_type() == Variant::DICTIONARY) {
				feedback(fb[i]);
			}
		}
		if (controller) {
			double start = room_time, end = room_time + dt;
			std::vector<double> player_ys;
			double head_height = pnum(templates.get(String::num_int64(head_id), Dictionary()), "hmp", 172032);
			for (const PlayerState *p : combat_players()) {
				player_ys.push_back((double)p->ymp + ((double)p->hmp - head_height) / 2);
			}
			Array events = controller->step(dt, player_ys);
			for (int64_t i = 0; i < events.size(); i++) {
				Dictionary e = ((Dictionary)events[i]).duplicate(false);
				e["at"] = end;
				Dictionary action;
				action["kind"] = "controller";
				action["event"] = e;
				enqueue(end, action);
			}
			while (!queue.empty() && queue.front().at <= end + 1e-9) {
				std::pop_heap(queue.begin(), queue.end(), std::greater<Queued>());
				Queued q = queue.back();
				queue.pop_back();
				double at = q.at;
				String kind = q.action["kind"];
				if (kind == "controller") {
					controller_event(q.action["event"]);
				} else if (kind == "fireshot") {
					fireshot_shot(py::to_int(q.action["part"]), at, py::truthy(q.action.get("aimed", true)));
				} else if (kind == "boss_part_pass") {
					boss_part_pass(q.action, at);
				} else if (kind == "bossx") {
					Variant pv = q.action.get("part", Variant());
					Row *part = pv.get_type() != Variant::NIL ? actors.find(py::to_int(pv)) : nullptr;
					std::array<double, 2> base;
					if (part != nullptr && part->objid == head_id) {
						base = head_position(at);
					} else if (part != nullptr) {
						base = part_position(*part, at);
					} else {
						base = { num(q.action["x"]), num(q.action["y"]) };
					}
					spawn_bossx(base[0], base[1], at, num(q.action.get("dx", 0.)), num(q.action.get("dy", 0.)));
				} else if (kind == "boss_vanish") {
					boss_vanish(at);
				}
			}
			step_npcs(start, end);
			step_projectiles(start, end);
			step_pincers(start, end);
			step_boss(start, end);
			room_time = end;
			sync_boss_guard(room_time);
			if (phase != "defeated" && controller->state != "dormant") {
				phase = controller->state;
			}
		}
		wire_ms += dt * 1000.;
		int64_t target = py::round(wire_ms);
		own_batch.dt = target - sent_ms;
		sent_ms = target;
		std::string err;
		server->send_delta(own_batch.encode(&err));
		frames += 1;
		own_batch.clear();
		supplies->flush();
	}

	Dictionary status() override {
		Dictionary out;
		out["map"] = "jungle_boss";
		out["phase"] = py::str(phase);
		out["time"] = round_to(room_time, 3);
		std::vector<int64_t> standing;
		for (int64_t part : guard_parts) {
			if (actors.find(part) != nullptr) {
				standing.push_back(part);
			}
		}
		out["refusing"] = guard.list(standing);
		out["frames"] = frames;
		out["controller"] = controller ? Variant(controller->status()) : Variant();
		int64_t npcs = 0, projectiles = 0;
		for (int64_t oid : actors.order) {
			const std::string &k = actors.find(oid)->kind;
			npcs += k == "npc" ? 1 : 0;
			projectiles += k == "projectile" ? 1 : 0;
		}
		out["npcs"] = npcs;
		out["projectiles"] = projectiles;
		out["actors"] = (int64_t)actors.size();
		out["pending"] = (int64_t)queue.size();
		out["counts"] = counts.dict();
		return out;
	}

	// est_run/encounters.finished: defeated, and the head gone
	bool done() const override { return phase == "defeated" && !actors.has(head_id); }

	// run_generation.runtime_terrain_ids: the session's pack.scene
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override { terrain_visit(scene, terrain, out); }
};

} // namespace

std::unique_ptr<Runtime> boss_session(Transport *server, Bridge *bridge, est::EstPack *pack, const Dictionary &recipe, int64_t seed, std::string *error) {
	auto session = std::make_unique<BossSession>(server, bridge, pack, seed, error);
	session->next_id = std::max(session->next_id, gen::max_key(recipe["objects"]) + 1000);
	return session;
}

} // namespace jungle
} // namespace fullrun
