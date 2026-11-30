// The Star Cathedral's Hive in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_hive controller.py ScHiveController and session.py
// ScHiveLiveSession, bound to the run's room as sc_run/encounters.py binds it.
// The worker's players are PlayerStates fresh every step (participants'
// from_bridge/nearest over them).

#include "fullrun_sc_encounters.h"

#include "fullrun_gen.h"
#include "fullrun_py_random.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace godot;

namespace fullrun {
namespace sc {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double PI = 3.141592653589793;
constexpr double VELOCITY_TO_MP_S = 1000. / 256.;
using gen::num;

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
double radians(double d) { return d * (PI / 180.0); }
double degrees(double r) { return r * (180.0 / PI); }
double round_to(double x, int digits) {
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.*f", digits, x);
	return std::strtod(buffer, nullptr);
}
int64_t iround(double x) { return py::round(x); }

// session.sweep_entry
std::optional<double> sweep_entry(const double start[2], const double end[2], const double size[2], const std::array<double, 4> &rect, bool one_way) {
	double x = rect[0], y = rect[1], w = rect[2], h = rect[3];
	double lo = 0., hi = 1.;
	double rows[2][4] = { { start[0], end[0], x - size[0], x + w }, { start[1], end[1], y - size[1], y + h } };
	for (auto &r : rows) {
		double a = r[0], b = r[1], lower = r[2], upper = r[3];
		double delta = b - a;
		if (std::fabs(delta) < 1e-12) {
			if (a < lower || a > upper) {
				return std::nullopt;
			}
			continue;
		}
		double n = (lower - a) / delta, f = (upper - a) / delta;
		lo = std::max(lo, std::min(n, f));
		hi = std::min(hi, std::max(n, f));
		if (lo > hi) {
			return std::nullopt;
		}
	}
	if (!(0 <= lo && lo <= 1)) {
		return std::nullopt;
	}
	if (one_way) {
		double start_bottom = start[1] + size[1], end_bottom = end[1] + size[1];
		if (end_bottom <= y + 1e-9 || start_bottom > y + 1e-9) {
			return std::nullopt;
		}
	}
	return lo;
}

// controller.py ScHiveController
class HiveController {
public:
	Dictionary entities, scene;
	double time = 0.;
	String state = "fighting";
	double hp;
	double next_refill;
	bool kill_unlocked = false;
	std::optional<double> door_at;
	Array pending;
	int64_t event_count = 0, spawn_count = 0, refill_count = 0;
	double damage_after_unlock = 0.;
	struct Emitter {
		Dictionary spec;
		int64_t objid;
		double period, next_spawn, next_summon;
		int64_t anim_pos_ms;
	};
	std::vector<Emitter> emitters;

	HiveController(Dictionary p_entities, Dictionary p_scene) : entities(p_entities), scene(p_scene) {
		Dictionary hp_rule = entities["hp"];
		hp = num(hp_rule["initial"]);
		next_refill = num(hp_rule["first_refill_s"]);
		double lead = num(((Dictionary)entities["spawner"])["emit_ms"]) / 1000.;
		Array spawners = scene["spawners"];
		for (int64_t i = 0; i < spawners.size(); i++) {
			Dictionary spec = spawners[i];
			double first = num(spec["first_spawn_s"]);
			emitters.push_back({ spec, py::to_int(spec["objid"]), num(spec["period_s"]), first, std::max(0., first - lead),
					std::max((int64_t)0, (int64_t)py::round((lead - first) * 1000.)) });
		}
	}

	void emit(Dictionary row, const char *kind) {
		row["kind"] = kind;
		row["at"] = time;
		pending.push_back(row);
		event_count += 1;
	}

	void add_damage(double value, int64_t objid, int64_t overlay) {
		if (state != "fighting" || objid != overlay || hp <= 0) {
			return;
		}
		if (!std::isfinite(value) || value <= 0) {
			return;
		}
		hp = std::max(kill_unlocked ? 0. : 1., hp - value);
		if (kill_unlocked) {
			damage_after_unlock += value;
		}
		if (hp == 0) {
			if (kill_unlocked) {
				state = "cleared";
				door_at = time + num(((Dictionary)entities["death"])["door_delay_s"]);
				Array spawners;
				for (auto &e : emitters) {
					spawners.push_back(e.objid);
				}
				emit(dict({ { "overlay", scene["overlay_id"] }, { "hive", scene["hive_id"] }, { "spawners", spawners } }), "hive_destroy");
			}
		} else {
			emit(dict({ { "hp", (int64_t)hp } }), "hive_hp");
		}
	}

	Array step(double dt) {
		double end = time + dt;
		while (state == "fighting") {
			double when = next_refill;
			for (auto &e : emitters) {
				when = std::min(when, std::min(e.next_spawn, e.next_summon));
			}
			if (when > end + 1e-9) {
				break;
			}
			time = when;
			if (next_refill <= when + 1e-9) {
				Dictionary rule = entities["hp"];
				hp = num(rule["refill"]);
				refill_count += 1;
				kill_unlocked = when >= num(rule["last_refill_s"]) - 1e-9;
				if (kill_unlocked) {
					damage_after_unlock = 0.;
				}
				emit(dict({ { "hp", (int64_t)hp }, { "kill_unlocked", kill_unlocked } }), "hive_refill");
				next_refill = kill_unlocked ? INF : next_refill + num(rule["refill_period_s"]);
			}
			for (auto &e : emitters) {
				if (e.next_summon <= when + 1e-9) {
					emit(dict({ { "spawner", e.objid }, { "anim_pos_ms", e.anim_pos_ms } }), "summon");
					e.next_summon += e.period;
					e.anim_pos_ms = 0;
				}
				if (e.next_spawn <= when + 1e-9) {
					spawn_count += 1;
					emit(dict({ { "spawner", e.objid } }), "spirit_spawn");
					e.next_spawn += e.period;
				}
			}
		}
		if (state == "cleared" && door_at && *door_at <= end + 1e-9) {
			time = *door_at;
			emit(Dictionary(), "doors_open");
			state = "done";
		}
		time = end;
		Array result = pending;
		pending = Array();
		return result;
	}

	Dictionary status() {
		return dict({ { "map", "sc_hive" }, { "state", state }, { "time", round_to(time, 3) }, { "hp", round_to(hp, 1) }, { "refills", refill_count },
				{ "kill_unlocked", kill_unlocked }, { "damage_after_unlock", damage_after_unlock }, { "spirits_spawned", spawn_count }, { "events", event_count } });
	}
};

struct Shot {
	int64_t objid;
	String vid;
	double x, y, w, h, facing, vx, vy, born;
	int64_t creator;
	// spirits
	bool spirit = false;
	double steer_until = 0;
	int64_t turn_dir = 1;
	double turn_step = 0;
	int64_t rolled = 0, pose = 2;
	double next_turn = 0;
};

// session.py ScHiveLiveSession
class Session : public Encounter {
public:
	Transport *server;
	Bridge *bridge;
	std::shared_ptr<Layouts> layouts;
	DeltaBatch batch;
	Dictionary entities, scene, templates, dynamic_templates, motion_profiles;
	String phase = "waiting";
	double room_time = 0.;
	std::optional<double> fight_started;
	const PlayerState *player = nullptr;
	PlayerState player_copy;
	bool has_player = false;
	std::unique_ptr<HiveController> controller;
	OrderedMap<int64_t, Shot> spirits, slivers;
	OrderedMap<int64_t, double> effects;
	int64_t frames = 0, total_damage = 0;
	int64_t overlay_objid;
	std::set<int64_t> static_ids;
	PyRandom guide_rng{ 0x5C1B };
	int64_t next_objid;
	double wire_time_ms = 0.;
	int64_t sent_time_ms = 0;
	std::vector<std::array<double, 4>> terrain, ledges;

	Session(Transport *p_server, Bridge *p_bridge) : server(p_server), bridge(p_bridge), layouts(p_server->layouts), batch(p_server->layouts, 1) {}

	DeltaBatch *delta_batch() override { return &batch; }
	void set_bridge(Bridge *p) override { bridge = p; }
	bool done() const override { return phase == "done" && controller && controller->state == "done"; }

	void prepare() {
		overlay_objid = py::to_int(scene["overlay_id"]);
		Array keys = templates.keys();
		int64_t maxid = 0;
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t id = String(keys[i]).to_int();
			static_ids.insert(id);
			maxid = i == 0 ? id : std::max(maxid, id);
			Dictionary p = templates[keys[i]];
			std::array<double, 4> r{ num(p.get("xmp", (int64_t)0)), num(p.get("ymp", (int64_t)0)), num(p.get("wmp", (int64_t)0)), num(p.get("hmp", (int64_t)0)) };
			Variant t = p.get("terraintype", Variant());
			if (py::eq(t, (int64_t)1)) {
				terrain.push_back(r);
			} else if (py::eq(t, (int64_t)2)) {
				ledges.push_back(r);
			}
		}
		static_ids.erase(overlay_objid);
		next_objid = maxid + 1000;
	}

	int64_t alloc() { return ++next_objid; }

	Dictionary wire_props(const Variant &identity) {
		std::string err;
		Variant value = identity.get_type() == Variant::INT ? py::deepcopy(templates[String::num_int64((int64_t)identity)]) : py::deepcopy(dynamic_templates[identity]);
		return gen::normalize(*layouts, "Properties", value, &err);
	}

	// participants.nearest(from_bridge(bridge), origin)
	const PlayerState *nearest(double ox, double oy) {
		std::vector<const PlayerState *> live;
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
			live.push_back(p);
		}
		const PlayerState *best = nullptr;
		std::tuple<double, int64_t, int64_t> bk;
		for (auto *p : live) {
			double dx = (double)p->cx() - ox, dy = (double)p->cy() - oy;
			std::tuple<double, int64_t, int64_t> k{ dx * dx + dy * dy, p->worldid, p->objid };
			if (best == nullptr || k < bk) {
				best = p;
				bk = k;
			}
		}
		return best;
	}

	Shot create_actor(const String &vid, double x, double y, double facing, double speed, int64_t creator, double at,
			std::optional<double> velocity_deg = std::nullopt) {
		int64_t objid = alloc();
		double angle = radians(velocity_deg ? *velocity_deg : facing);
		double vx = speed * std::cos(angle), vy = speed * std::sin(angle);
		int64_t wx = iround(vx / VELOCITY_TO_MP_S), wy = iround(vy / VELOCITY_TO_MP_S);
		Dictionary props = wire_props(vid);
		if (vid == "sc.spirit" || vid == "sc.sliver") {
			props.erase("lifetime_");
		}
		props["xmp_"] = iround(x);
		props["ymp_"] = iround(y);
		props["facing_"] = iround(facing);
		props["move_"] = dict({ { "vel_", dict({ { "xvel_", wx }, { "yvel_", wy } }) } });
		if (vid == "sc.spirit") {
			props["pose_"] = (int64_t)2;
		}
		batch.create(objid, props, creator);
		batch.sound(objid, vid);
		Shot s;
		s.objid = objid;
		s.vid = vid;
		s.x = x;
		s.y = y;
		s.w = num(props["wmp_"]);
		s.h = num(props["hmp_"]);
		s.facing = facing;
		s.vx = (double)wx * VELOCITY_TO_MP_S;
		s.vy = (double)wy * VELOCITY_TO_MP_S;
		s.born = at;
		s.creator = creator;
		return s;
	}

	void spawn_spirit(int64_t spawner, double at) {
		Array spawners = scene["spawners"];
		Dictionary spec;
		for (int64_t i = 0; i < spawners.size(); i++) {
			if (py::eq(((Dictionary)spawners[i])["objid"], spawner)) {
				spec = spawners[i];
				break;
			}
		}
		Dictionary parent = templates[String::num_int64(spawner)];
		Array off = spec["spawn_offset_mp"];
		Dictionary rule = entities["spirit"];
		double facing = num(spec.has("initial_facing") ? spec["initial_facing"] : spec["facing"]);
		Shot row = create_actor("sc.spirit", num(parent["xmp"]) + num(off[0]), num(parent["ymp"]) + num(off[1]), facing, num(rule["speed_mp_s"]), spawner, at);
		Array windows;
		Array g = ((Dictionary)motion_profiles.get("spawners", Dictionary())).get(String::num_int64(spawner), Array());
		for (int64_t i = 0; i < g.size(); i++) {
			Array commands = ((Dictionary)g[i])["commands"];
			bool any = false;
			double m = 0;
			for (int64_t j = 0; j < commands.size(); j++) {
				Dictionary c = commands[j];
				if (c.has("facing")) {
					double a = num(c["at_s"]);
					m = any ? std::max(m, a) : a;
					any = true;
				}
			}
			windows.push_back(m);
		}
		double window = num(windows[guide_rng.choice_index(windows.size())]);
		row.spirit = true;
		row.steer_until = at + window;
		row.turn_dir = py::to_int(spec.get("turn_dir", (int64_t)1));
		row.turn_step = num(rule["turn_deg_s"]) * num(rule["decision_s"]);
		row.rolled = 0;
		row.pose = 2;
		row.next_turn = at + num(rule["decision_s"]);
		spirits.set(row.objid, row);
	}

	void retire_spirit(int64_t objid, int64_t reason, double at) {
		Shot row;
		if (!spirits.pop(objid, &row)) {
			return;
		}
		batch.move_to(objid, iround(row.x), iround(row.y));
		// USER-REQUESTED 2026-11-18: "the split bullets shuoldnt leave residue if
		// they hit an ironclad shield": an Ironclad shield's removal (3, SHIELD;
		// DISASSEMBLED WorldObject::doShieldBoxes 0x10005a720) ends it there. r4's
		// session split it on 3 as on 4 and 5 (a player, terrain).
		if (reason != 4 && reason != 5) {
			batch.destroy(objid, 1, reason);
			return;
		}
		Dictionary spec = entities["spirit"];
		Dictionary props = dynamic_templates["sc.sliver"];
		double x = row.x + (row.w - num(props["wmp"])) / 2., y = row.y + (row.h - num(props["hmp"])) / 2.;
		auto c = clear_split_origin(x, y, num(props["wmp"]), num(props["hmp"]), row.facing);
		for (int sign : { 1, -1 }) {
			double heading = row.facing + (double)sign * num(spec["split_velocity_deg"]);
			Shot child = create_actor("sc.sliver", c[0], c[1], heading, num(((Dictionary)entities["sliver"])["speed_mp_s"]), objid, at, heading);
			slivers.set(child.objid, child);
		}
		batch.destroy(objid, 1, reason);
	}

	void retire_sliver(int64_t objid, int64_t reason, double at) {
		Shot row;
		if (!slivers.pop(objid, &row)) {
			return;
		}
		batch.move_to(objid, iround(row.x), iround(row.y));
		// (USER-REQUESTED 2026-11-18, retire_spirit: no sc.sliverx for a shield's 3)
		if (reason == 4 || reason == 5) {
			int64_t fxid = alloc();
			Dictionary props = wire_props("sc.sliverx");
			props["xmp_"] = iround(row.x + (row.w - num(props["wmp_"])) / 2.);
			props["ymp_"] = iround(row.y + (row.h - num(props["hmp_"])) / 2.);
			batch.create(fxid, props, objid);
			batch.sound(fxid, "sc.sliverx");
			effects.set(fxid, at + num(props["lifetime_"]) / 1000.);
		}
		batch.destroy(objid, 1, reason);
	}

	std::array<double, 2> clear_split_origin(double x, double y, double bw, double bh, double facing) {
		std::vector<std::array<double, 4>> blockers = terrain;
		blockers.insert(blockers.end(), ledges.begin(), ledges.end());
		const double step = 256.;
		for (int i = 0; i < 64; i++) {
			bool hit = false;
			for (auto &r : blockers) {
				if (r[0] < x + bw && r[1] < y + bh && x < r[0] + r[2] && y < r[1] + r[3]) {
					hit = true;
					break;
				}
			}
			if (!hit) {
				return { x, y };
			}
			x -= std::cos(radians(facing)) * step;
			y -= std::sin(radians(facing)) * step;
		}
		return { x, y };
	}

	void revive(OrderedMap<int64_t, Shot> &actors, int64_t objid, double at) {
		Shot row;
		if (!actors.pop(objid, &row)) {
			return;
		}
		double speed = py::hypot(row.vx, row.vy);
		if (!speed) {
			speed = num(((Dictionary)entities["spirit"])["speed_mp_s"]);
		}
		double heading = degrees(std::atan2(row.vy, row.vx));
		Shot fresh = create_actor(row.vid, row.x, row.y, row.facing, speed, row.creator, at, heading);
		if (row.spirit) {
			fresh.spirit = true;
			fresh.rolled = row.rolled;
			fresh.steer_until = row.steer_until;
			fresh.turn_dir = row.turn_dir;
			fresh.turn_step = row.turn_step;
			fresh.pose = row.pose;
			fresh.next_turn = row.next_turn;
		}
		actors.set(fresh.objid, fresh);
	}

	void restore_overlay(int64_t hp) {
		Dictionary props = wire_props(py::to_int(scene["overlay_id"]));
		props["hitpoints_"] = hp;
		props["invulnerable_"] = false;
		overlay_objid = alloc();
		batch.create(overlay_objid, props);
	}

	void feedback(const Dictionary &event) {
		if (event.has("ownerid") && (py::truthy(event["ownerid"]) ? py::to_int(event["ownerid"]) : 0) != 1) {
			return;
		}
		Variant v = event.get("victim", Variant());
		int64_t victim = py::truthy(v) ? py::to_int(v) : 0;
		Variant kind = event.get("kind", Variant());
		if (kind == Variant("damage") && controller) {
			Variant val = event.get("value", Variant());
			int64_t value = py::truthy(val) ? py::to_int(val) : 0;
			if (victim == overlay_objid && value > 0 && controller->state == "fighting") {
				total_damage += value;
				controller->add_damage((double)value, py::to_int(scene["overlay_id"]), py::to_int(scene["overlay_id"]));
			}
		} else if (kind == Variant("destroy")) {
			Variant r = event.get("reason", Variant());
			int64_t reason = py::truthy(r) ? py::to_int(r) : 0;
			if (spirits.has(victim) || slivers.has(victim)) {
				bool spirit = spirits.has(victim);
				if (reason >= 3 && reason <= 5) {
					if (spirit) {
						retire_spirit(victim, reason, room_time);
					} else {
						retire_sliver(victim, reason, room_time);
					}
				} else if (reason == 2 || reason == 6) {
					revive(spirit ? spirits : slivers, victim, room_time);
				}
			} else if (controller && victim == overlay_objid && reason == 2 && controller->state == "fighting") {
				int64_t display = std::max((int64_t)1, (int64_t)controller->hp);
				restore_overlay(display);
			}
		}
	}

	void handle(const Dictionary &event) {
		String kind = event["kind"];
		double at = num(event["at"]) + *fight_started;
		if (kind == "hive_hp" || kind == "hive_refill") {
			batch.modify(overlay_objid, "HITPOINTS", event["hp"]);
			if (kind == "hive_refill") {
				batch.modify(overlay_objid, "INVULNERABLE", Variant(), false);
			}
		} else if (kind == "summon") {
			Dictionary rule = entities["spawner"];
			batch.modify(event["spawner"], "ANIMPROPS", Variant(), Variant(), Variant(), "AnimationProperties",
					dict({ { "animid_", rule["animid"] }, { "time_", rule["anim_time_ms"] }, { "pos_", event["anim_pos_ms"] } }));
		} else if (kind == "spirit_spawn") {
			spawn_spirit(py::to_int(event["spawner"]), at);
		} else if (kind == "hive_destroy") {
			batch.destroy(overlay_objid, 1, "HITPOINTS");
			Array ids;
			ids.push_back(event["hive"]);
			Array spawners = event["spawners"];
			for (int64_t i = 0; i < spawners.size(); i++) {
				ids.push_back(spawners[i]);
			}
			for (int64_t i = 0; i < ids.size(); i++) {
				batch.destroy(py::to_int(ids[i]), 1, "INTERNAL");
			}
		} else if (kind == "doors_open") {
			Array doors = scene["doors"];
			for (int64_t i = 0; i < doors.size(); i++) {
				Dictionary row = doors[i];
				int64_t property = py::to_int(row["property"]);
				if (property == 43) {
					batch.modify(py::to_int(row["objid"]), "VID", Variant(), Variant(), row["value"]);
				} else if (property == 25) {
					batch.modify(py::to_int(row["objid"]), "INTERACT", row["value"]);
				}
			}
		}
	}

	void turn(Shot &row) {
		Dictionary rule = entities["spirit"];
		if (row.next_turn <= row.steer_until + 1e-9) {
			row.rolled += 1;
			double delta = (double)row.turn_dir * row.turn_step;
			const PlayerState *target = nearest(row.x + row.w / 2., row.y + row.h / 2.);
			if (target != nullptr) {
				double tx = (double)target->cx(), ty = (double)target->cy();
				double bearing = degrees(std::atan2(ty - row.y - row.h / 2., tx - row.x - row.w / 2.));
				double error = py::mod(bearing - row.facing + 180., 360.) - 180.;
				delta = std::max(-row.turn_step, std::min(row.turn_step, error));
			}
			int64_t old_facing = iround(row.facing);
			row.facing += delta;
			if (iround(row.facing) != old_facing) {
				batch.modify(row.objid, "FACING", iround(row.facing));
			}
			double m = py::mod(row.facing, 180.);
			int64_t pose = 45 < m && m <= 135 ? 3 : 2;
			if (pose != row.pose) {
				row.pose = pose;
				batch.modify(row.objid, "POSE", pose);
			}
		}
		double angle = radians(row.facing);
		double speed = num(rule["speed_mp_s"]);
		int64_t wx = iround(speed * std::cos(angle) / VELOCITY_TO_MP_S), wy = iround(speed * std::sin(angle) / VELOCITY_TO_MP_S);
		row.vx = (double)wx * VELOCITY_TO_MP_S;
		row.vy = (double)wy * VELOCITY_TO_MP_S;
		batch.modify(row.objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", dict({ { "vel_", dict({ { "xvel_", wx }, { "yvel_", wy } }) } }));
		batch.move_to(row.objid, iround(row.x), iround(row.y), std::max((int64_t)1, iround(num(rule["decision_s"]) * 1000)));
		row.next_turn += num(rule["decision_s"]);
	}

	void step_actors(double start, double end) {
		for (int pass = 0; pass < 2; pass++) {
			bool spirit = pass == 0;
			OrderedMap<int64_t, Shot> &actors = spirit ? spirits : slivers;
			for (int64_t objid : std::vector<int64_t>(actors.order)) {
				Shot *row = actors.find(objid);
				if (row == nullptr) {
					continue;
				}
				double cursor = std::max(start, row->born);
				while (cursor < end - 1e-9 && actors.has(objid)) {
					row = actors.find(objid);
					if (spirit && row->next_turn <= cursor + 1e-9) {
						turn(*row);
					}
					double boundary = spirit ? std::min(end, row->next_turn) : end;
					double duration = std::max(0., boundary - cursor);
					double origin[2] = { row->x, row->y };
					double target[2] = { row->x + row->vx * duration, row->y + row->vy * duration };
					double size[2] = { row->w, row->h };
					std::optional<double> fraction;
					for (auto &r : terrain) {
						auto h = sweep_entry(origin, target, size, r, false);
						if (h && (!fraction || *h < *fraction)) {
							fraction = h;
						}
					}
					if (!spirit) {
						for (auto &r : ledges) {
							auto h = sweep_entry(origin, target, size, r, true);
							if (h && (!fraction || *h < *fraction)) {
								fraction = h;
							}
						}
					}
					double f = fraction ? *fraction : 1.;
					row->x = origin[0] + (target[0] - origin[0]) * f;
					row->y = origin[1] + (target[1] - origin[1]) * f;
					if (fraction) {
						double when = cursor + duration * f;
						if (spirit) {
							retire_spirit(objid, 5, when);
						} else {
							retire_sliver(objid, 5, when);
						}
						break;
					}
					cursor = boundary;
				}
			}
		}
	}

	void step(double dt) override {
		const PlayerState *state = bridge->player();
		if (state != nullptr) {
			player_copy = *state;
			has_player = true;
		}
		if (phase == "waiting" && has_player) {
			fight_started = room_time;
			controller = std::make_unique<HiveController>(entities, scene);
			phase = "fighting";
		}
		Array events = bridge->poll_events();
		for (int64_t i = 0; i < events.size(); i++) {
			if (events[i].get_type() == Variant::DICTIONARY) {
				feedback(events[i]);
			}
		}
		double start = room_time;
		room_time += dt;
		if (controller) {
			Array list = controller->step(dt);
			for (int64_t i = 0; i < list.size(); i++) {
				handle(list[i]);
			}
			phase = controller->state;
		}
		step_actors(start, room_time);
		for (int64_t objid : std::vector<int64_t>(effects.order)) {
			if (*effects.find(objid) <= room_time) {
				batch.destroy(objid, 1, "LIFETIME");
				effects.pop(objid);
			}
		}
		wire_time_ms += dt * 1000.;
		int64_t target_ms = (int64_t)py::round(wire_time_ms);
		batch.dt = target_ms - sent_time_ms;
		sent_time_ms = target_ms;
		std::string err;
		server->send_delta(batch.encode(&err));
		frames += 1;
		batch.clear();
	}

	Dictionary status() override {
		Dictionary info = dict({ { "map", "sc_hive" }, { "phase", phase }, { "time", round_to(room_time, 3) }, { "spirits", (int64_t)spirits.size() },
				{ "slivers", (int64_t)slivers.size() }, { "effects", (int64_t)effects.size() }, { "damage", total_damage }, { "frames", frames } });
		info["overlay_objid"] = overlay_objid;
		if (controller) {
			info["hive"] = controller->status();
		}
		if (has_player) {
			info["player"] = dict({ { "x", player_copy.xmp }, { "y", player_copy.ymp }, { "hp", player_copy.hp } });
		}
		return info;
	}

	void terrain_ids(const std::set<int64_t> &terrain_set, std::set<int64_t> &out) const override {
		Array keys = scene.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (keys[i] == Variant("inventory")) {
				continue;
			}
			String key = keys[i];
			Variant value = scene[keys[i]];
			if (key.ends_with("_id") && value.get_type() == Variant::INT && terrain_set.count((int64_t)value)) {
				out.insert((int64_t)value);
			}
			terrain_visit(value, terrain_set, out);
		}
	}
};

} // namespace

std::unique_ptr<Runtime> hive_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates, RoomInstance *instance,
		std::string *error) {
	const std::string root = "maps/sc_hive/";
	auto session = std::make_unique<Session>(server, bridge);
	session->scene = py::deepcopy(archive.json(root + "scene.json"));
	session->entities = py::deepcopy(archive.json(root + "entities.json"));
	session->motion_profiles = py::deepcopy(archive.json(root + "motion-profiles.json"));
	session->dynamic_templates = merged_templates(level_templates, archive.json(root + "dynamic-templates.json"));
	Dictionary objects = py::deepcopy(instance->recipe["objects"]);
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		session->templates[py::to_str(keys[i])] = objects[keys[i]];
	}
	session->scene["spawn_id"] = ((Dictionary)instance->recipe["metadata"])["spawn_marker_id"];
	session->prepare();
	return session;
}

} // namespace sc
} // namespace fullrun
