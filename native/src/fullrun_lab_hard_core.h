#pragma once

// The Elite Lab boss's headless pieces (localserver/maps/lab_hard: scene.py
// LabHardPack, arena.py ArenaMotion, phases.py PhaseMachine, scheduling.py,
// attack_clocks.py, controller.py LabHardBossController with its gas
// schedulers), for the full-run port (research/docs/FULL_RUN_NATIVE_PORT.md).
// Events are Python-shaped dicts; draws come from the session's one rng.

#include "fullrun_actors.h"
#include "fullrun_gen.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>

namespace fullrun {
namespace lab {

using namespace godot;
using gen::num;

constexpr double HARD_INF = std::numeric_limits<double>::infinity();

inline Variant hget(const Dictionary &d, const char *k, const Variant &f = Variant()) { return d.has(k) ? d[k] : f; }
inline double hnum(const Dictionary &d, const char *k, double f = 0) {
	Variant v = d.get(k, Variant());
	return py::truthy(v) ? num(v) : f;
}
inline Dictionary hsub(const Dictionary &d, const char *k) {
	Variant v = d.get(k, Variant());
	return v.get_type() == Variant::DICTIONARY ? (Dictionary)v : Dictionary();
}
inline Array harr(const Variant &v) { return v.get_type() == Variant::ARRAY ? (Array)v : Array(); }
inline double hround(double x, int digits) {
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.*f", digits, x);
	return std::strtod(buffer, nullptr);
}
// dict(base, **changes)
inline Dictionary with(const Dictionary &base, std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d = base.duplicate(false);
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
// a Python-hashable key from a few values (tuple keys)
inline String key_of(std::initializer_list<Variant> parts) {
	String out;
	for (const Variant &v : parts) {
		out += py::to_str(v) + "|";
	}
	return out;
}

// scene.LabHardPack with the room bound (etl_run/encounters._bind_templates)
struct HardPack {
	Dictionary scene, templates, phase_doc, cadence, dynamic_templates, gas_mode, line_gas, attack_policy, seeker_policy, add_mechanics, claw_motion,
			arm_motion, boss_movement, special_gas, death_sequence;
	int64_t boss_objid() const { return py::to_int(((Dictionary)scene["boss"])["objid"]); }
	double fight_start() const { return num(((Dictionary)((Array)phase_doc["phases"])[0])["start"]); }
	Dictionary triple_spread() const { return hsub(phase_doc, "triple_spread"); }
	Array bounds() const { return scene["bounds"]; }
	std::array<double, 4> play_bounds() const {
		Array b = bounds();
		return { num(b[0]), num(b[1]), num(b[2]), num(b[3]) };
	}
	std::vector<int64_t> object_ids(const String &vid) const {
		std::vector<int64_t> out;
		Dictionary inv = hsub(scene, "inventory");
		Array a = harr(inv.get(vid, Variant()));
		for (int64_t i = 0; i < a.size(); i++) {
			out.push_back(py::to_int(a[i]));
		}
		return out;
	}
	std::vector<int64_t> claw_ids() const { return object_ids("lab.armclaw"); }
	std::vector<int64_t> wall_ids() const { return object_ids("lab.crushwall"); }
	Dictionary tmpl(int64_t objid) const {
		String k = String::num_int64(objid);
		return templates.has(k) && templates[k].get_type() == Variant::DICTIONARY ? ((Dictionary)templates[k]).duplicate(false) : Dictionary();
	}
	bool has_template(int64_t objid) const { return !tmpl(objid).is_empty(); }
	Array add_spawns() const { return harr(add_mechanics.get("anchored_spawns", Variant())); }
	// add_waves: anchored-add recipes grouped into their batches
	Array add_waves() const {
		Array waves;
		Array recipes = add_spawns();
		for (int64_t i = 0; i < recipes.size(); i++) {
			Dictionary row = recipes[i];
			double when = hnum(row, "at");
			if (!waves.is_empty() && when - num(((Dictionary)waves[waves.size() - 1])["at"]) <= 2.0) {
				((Array)((Dictionary)waves[waves.size() - 1])["recipes"]).push_back(row);
			} else {
				Array r;
				r.push_back(row);
				Dictionary w;
				w["at"] = when;
				w["recipes"] = r;
				waves.push_back(w);
			}
		}
		return waves;
	}
	Dictionary seeker_params() const { return hsub(add_mechanics, "seeker"); }
	// seeker_spawns: phase-relative, arm-linked lab.seeker creates
	Array seeker_spawns() const {
		Array assigned;
		Array pulls = harr(arm_motion.get("wall_pulls", Variant()));
		for (int64_t i = 0; i < pulls.size(); i++) {
			Dictionary row = pulls[i];
			if (row.get("phase_index", Variant()).get_type() == Variant::NIL) {
				continue;
			}
			double base = hnum(row, "phase_at") + hnum(row, "anim_lead_s") + hnum(row, "freeze_s");
			Array seekers = harr(row.get("seekers", Variant()));
			for (int64_t j = 0; j < seekers.size(); j++) {
				Dictionary seeker = seekers[j];
				Dictionary d;
				d["phase_index"] = py::to_int(row["phase_index"]);
				d["phase_at"] = base + hnum(seeker, "delay_s");
				d["props"] = hsub(seeker, "props").duplicate(false);
				d["claw"] = (int64_t)hnum(row, "claw");
				d["wall"] = (int64_t)hnum(row, "wall");
				d["arm_segment"] = (int64_t)hnum(seeker, "arm_segment");
				d["arm_base"] = (int64_t)hnum(seeker, "arm_base");
				d["arm_claw"] = (int64_t)hnum(seeker, "arm_claw");
				d["arm_fraction"] = hnum(seeker, "arm_fraction");
				assigned.push_back(d);
			}
		}
		if (!assigned.is_empty()) {
			return assigned;
		}
		return harr(seeker_params().get("spawns", Variant())).duplicate();
	}
};

// arena.wall_normal
inline std::array<int64_t, 2> wall_normal(const Dictionary &props, const std::array<double, 4> &bounds) {
	double x = num(props["xmp"]), y = num(props["ymp"]), w = num(props["wmp"]), h = num(props["hmp"]);
	std::pair<double, std::array<int64_t, 2>> faces[4] = { { std::fabs(x + w - bounds[0]), { 1, 0 } }, { std::fabs(x - bounds[2]), { -1, 0 } },
		{ std::fabs(y + h - bounds[1]), { 0, 1 } }, { std::fabs(y - bounds[3]), { 0, -1 } } };
	auto best = faces[0];
	for (auto &f : faces) {
		if (f.first < best.first || (f.first == best.first && f.second < best.second)) {
			best = f;
		}
	}
	return best.second;
}

// arena.swept_hit
inline std::optional<double> swept_hit(double x, double y, double tx, double ty, const std::array<double, 4> &r, double radius = 0) {
	double lo = 0.0, hi = 1.0;
	double rows[2][4] = { { x, tx - x, r[0] - radius, r[2] + radius }, { y, ty - y, r[1] - radius, r[3] + radius } };
	for (auto &row : rows) {
		if (std::fabs(row[1]) < 1e-12) {
			if (row[0] < row[2] || row[0] > row[3]) {
				return std::nullopt;
			}
			continue;
		}
		double a = (row[2] - row[0]) / row[1], b = (row[3] - row[0]) / row[1];
		lo = std::max(lo, std::min(a, b));
		hi = std::min(hi, std::max(a, b));
		if (lo > hi) {
			return std::nullopt;
		}
	}
	return (0.0 <= lo && lo <= 1.0) ? std::optional<double>(lo) : std::nullopt;
}

// arena.ArenaMotion
class ArenaMotion {
public:
	ArenaMotion(const HardPack *p_pack, const std::array<double, 2> *p_boss) : pack(p_pack), boss(p_boss) {}
	struct Track {
		double start;
		Dictionary move;
		std::array<double, 2> from;
	};
	struct Leg {
		double when;
		int64_t seq, objid;
		Dictionary move;
		bool hold;
		bool operator>(const Leg &o) const { return when > o.when || (when == o.when && seq > o.seq); }
		bool operator<(const Leg &o) const { return when < o.when || (when == o.when && seq < o.seq); }
	};
	const HardPack *pack;
	const std::array<double, 2> *boss;
	std::map<int64_t, Track> tracks;
	std::vector<Leg> queue;
	int64_t seq = 0;

	std::array<double, 2> position(int64_t objid, double now, std::set<int64_t> visited = {}, const std::map<int64_t, Track> *use = nullptr) const {
		if (objid == pack->boss_objid()) {
			return *boss;
		}
		visited.insert(objid);
		Dictionary props = pack->tmpl(objid);
		const std::map<int64_t, Track> &t = use ? *use : tracks;
		auto f = t.find(objid);
		Dictionary move = f != t.end() ? f->second.move : (py::truthy(props.get("move", Variant())) ? (Dictionary)props["move"] : Dictionary());
		Dictionary to = hsub(move, "to");
		Variant parent = hsub(move, "relativeto").get("objid", Variant());
		std::array<double, 2> target;
		if (parent.get_type() != Variant::NIL) {
			int64_t pid = py::to_int(parent);
			auto p = position(pid, now, visited, use);
			double px = p[0], py_ = p[1];
			target = { px + (double)(int64_t)hnum(to, "xmp"), py_ + (double)(int64_t)hnum(to, "ymp") };
			Dictionary lerp = hsub(move, "lerp");
			Variant target_id = hsub(lerp, "target").get("objid", Variant());
			if (target_id.get_type() != Variant::NIL) {
				auto tp = position(py::to_int(target_id), now, visited, use);
				double tx = tp[0], ty = tp[1];
				double amount = hnum(lerp, "percentage") / 100.0;
				if (py::truthy(lerp.get("center", Variant()))) {
					Dictionary sp = pack->tmpl(pid), ep = pack->tmpl(py::to_int(target_id));
					px += hnum(sp, "wmp") / 2.0;
					py_ += hnum(sp, "hmp") / 2.0;
					tx += hnum(ep, "wmp") / 2.0;
					ty += hnum(ep, "hmp") / 2.0;
					target = { px + (tx - px) * amount - hnum(props, "wmp") / 2.0, py_ + (ty - py_) * amount - hnum(props, "hmp") / 2.0 };
				} else {
					target = { px + (tx - px) * amount, py_ + (ty - py_) * amount };
				}
			}
		} else {
			double dx = to.has("xmp") ? num(to["xmp"]) : hnum(props, "xmp"), dy = to.has("ymp") ? num(to["ymp"]) : hnum(props, "ymp");
			target = { (double)(int64_t)dx, (double)(int64_t)dy };
		}
		if (f == t.end()) {
			return target;
		}
		double duration = hnum(to, "dt") / 1000.0;
		double amount = duration ? std::min(1.0, std::max(0.0, (now - f->second.start) / duration)) : 1.0;
		return { f->second.from[0] + (target[0] - f->second.from[0]) * amount, f->second.from[1] + (target[1] - f->second.from[1]) * amount };
	}

	std::array<double, 2> projected_position(int64_t objid, double when) const {
		std::vector<Leg> legs;
		for (auto &l : queue) {
			if (l.objid == objid && l.when <= when) {
				legs.push_back(l);
			}
		}
		if (legs.empty()) {
			return position(objid, when);
		}
		std::sort(legs.begin(), legs.end());
		std::map<int64_t, Track> t = tracks;
		for (auto &l : legs) {
			auto origin = position(objid, l.when, {}, &t);
			Dictionary move = l.move;
			if (l.hold) {
				Dictionary to;
				to["xmp"] = origin[0];
				to["ymp"] = origin[1];
				to["dt"] = (int64_t)0;
				move = Dictionary();
				move["to"] = to;
			}
			t[objid] = { l.when, move, origin };
		}
		return position(objid, when, {}, &t);
	}

	void schedule(double when, int64_t objid, const Dictionary &move, bool hold = false) {
		seq += 1;
		queue.push_back({ when, seq, objid, move, hold });
		std::push_heap(queue.begin(), queue.end(), std::greater<Leg>());
	}
	void cancel(int64_t objid) {
		std::vector<Leg> kept;
		for (auto &l : queue) {
			if (l.objid != objid) {
				kept.push_back(l);
			}
		}
		queue = kept;
		std::make_heap(queue.begin(), queue.end(), std::greater<Leg>());
	}
	void retime(int64_t objid, double old_at, double new_at) {
		for (auto &l : queue) {
			if (l.objid == objid && std::fabs(l.when - old_at) < 1e-8) {
				l.when = new_at;
			}
		}
		std::make_heap(queue.begin(), queue.end(), std::greater<Leg>());
	}
	// (objid, move or none)
	std::vector<std::pair<int64_t, std::optional<Dictionary>>> due(double now) {
		std::vector<std::pair<int64_t, std::optional<Dictionary>>> out;
		while (!queue.empty() && queue.front().when <= now + 1e-9) {
			std::pop_heap(queue.begin(), queue.end(), std::greater<Leg>());
			Leg l = queue.back();
			queue.pop_back();
			auto origin = position(l.objid, l.when);
			Dictionary move = l.move;
			if (l.hold) {
				Dictionary to;
				to["xmp"] = py::round(origin[0]);
				to["ymp"] = py::round(origin[1]);
				to["dt"] = (int64_t)0;
				move = Dictionary();
				move["to"] = to;
			}
			tracks[l.objid] = { l.when, move, origin };
			out.push_back({ l.objid, l.hold ? std::nullopt : std::optional<Dictionary>(move) });
		}
		return out;
	}
};

// phases.PhaseMachine
struct PhaseSpec {
	String id;
	double duration, damage_required;
};
struct Transition {
	int64_t index;
	PhaseSpec spec;
	double at, phase_damage, carry;
};
class PhaseMachine {
public:
	explicit PhaseMachine(std::vector<PhaseSpec> p_specs) : specs(std::move(p_specs)) {}
	std::vector<PhaseSpec> specs;
	int64_t index = 0;
	double time_in_phase = 0, damage_in_phase = 0, total_damage = 0, clock = 0;
	bool finished = false, final_ready = false, hold = false;
	const PhaseSpec &spec() const { return specs[(size_t)std::min(index, (int64_t)specs.size() - 1)]; }
	void add_damage(double value) {
		if (finished || value <= 0) {
			return;
		}
		damage_in_phase += value;
		total_damage += value;
	}
	std::vector<Transition> step(double dt) {
		std::vector<Transition> out;
		if (finished) {
			return out;
		}
		double cursor = clock;
		clock += dt;
		if (hold) {
			time_in_phase += dt;
			return out;
		}
		double remaining = dt;
		while (!finished) {
			const PhaseSpec s = spec();
			if (final_ready) {
				time_in_phase += remaining;
				break;
			}
			double wait = std::max(0.0, s.duration - time_in_phase);
			if (damage_in_phase + 1e-9 < s.damage_required || wait > remaining + 1e-9) {
				time_in_phase += remaining;
				break;
			}
			cursor += wait;
			remaining = std::max(0.0, remaining - wait);
			out.push_back({ index, s, cursor, damage_in_phase, remaining });
			index += 1;
			if (index >= (int64_t)specs.size()) {
				finished = true;
				time_in_phase = damage_in_phase = 0.0;
				break;
			}
			time_in_phase = damage_in_phase = 0.0;
		}
		return out;
	}
	Dictionary status() const {
		Dictionary d;
		d["phase"] = spec().id;
		d["index"] = index;
		d["time_in_phase"] = hround(time_in_phase, 3);
		d["damage_in_phase"] = damage_in_phase;
		d["damage_required"] = spec().damage_required;
		d["total_damage"] = total_damage;
		d["final_ready"] = final_ready;
		d["finished"] = finished;
		return d;
	}
};

inline std::vector<PhaseSpec> specs_from_document(const Dictionary &document) {
	std::vector<PhaseSpec> specs;
	Array phases = harr(document.get("phases", Variant()));
	for (int64_t i = 0; i < phases.size(); i++) {
		Dictionary row = phases[i];
		Variant gate = row.get("gate", Variant());
		Variant required = row.get("damage_required", Variant());
		Variant value = required.get_type() == Variant::DICTIONARY ? ((Dictionary)required).get("value", Variant()) : required;
		double v = value.get_type() == Variant::NIL ? 10000.0 : num(value);
		double duration;
		if (gate == Variant("time")) {
			duration = num(row.has("min_time_s") ? row["min_time_s"] : row["duration_s"]);
			v = 0.0;
		} else if (gate == Variant("damage")) {
			duration = 0.0;
		} else {
			duration = num(row.has("min_time_s") ? row["min_time_s"] : row["duration_s"]);
		}
		specs.push_back({ row["id"], duration, v });
	}
	return specs;
}

// scheduling.arm_layout: base <-> claw, wall -> base
struct ArmLayout {
	std::map<int64_t, int64_t> claws, bases, walls;
};
inline ArmLayout arm_layout(const HardPack &pack) {
	ArmLayout a;
	for (int64_t claw : pack.claw_ids()) {
		Dictionary move = hsub(pack.tmpl(claw), "move");
		int64_t base = (int64_t)hnum(hsub(move, "relativeto"), "objid");
		if (base) {
			a.claws[base] = claw;
			a.bases[claw] = base;
		}
	}
	Array pulls = harr(pack.arm_motion.get("wall_pulls", Variant()));
	for (int64_t i = 0; i < pulls.size(); i++) {
		Dictionary row = pulls[i];
		auto f = a.bases.find((int64_t)hnum(row, "claw"));
		if (f != a.bases.end() && f->second) {
			a.walls[py::to_int(row["wall"])] = f->second;
		}
	}
	return a;
}

using PullPlan = std::map<String, std::map<int64_t, int64_t>>; // key (phase_index, group_at) -> old -> new

// scheduling.remap_pull_row
inline Dictionary remap_pull_row(Dictionary row, const PullPlan *plan, const ArmLayout &layout) {
	String key = key_of({ row.get("phase_index", Variant()), row.get("group_at", Variant()) });
	const std::map<int64_t, int64_t> *mapping = nullptr;
	if (plan) {
		auto f = plan->find(key);
		if (f != plan->end() && !f->second.empty()) {
			mapping = &f->second;
		}
	}
	Array group_in = row.has("group_walls") && py::truthy(row["group_walls"]) ? (Array)row["group_walls"] : Array();
	if (group_in.is_empty()) {
		group_in.push_back(row.get("wall", Variant()));
	}
	Array group;
	for (int64_t i = 0; i < group_in.size(); i++) {
		int64_t w = py::to_int(group_in[i]);
		if (mapping) {
			auto m = mapping->find(w);
			w = m == mapping->end() ? w : m->second;
		}
		group.push_back(w);
	}
	row["group_walls"] = group;
	int64_t old_wall = (int64_t)hnum(row, "wall");
	int64_t new_wall = old_wall;
	if (mapping) {
		auto m = mapping->find(old_wall);
		new_wall = m == mapping->end() ? old_wall : m->second;
	}
	if (new_wall != old_wall) {
		row["wall"] = new_wall;
		Array walls;
		walls.push_back(new_wall);
		row["walls"] = walls;
		auto ob = layout.walls.find(old_wall), nb = layout.walls.find(new_wall);
		if (ob != layout.walls.end() && ob->second && nb != layout.walls.end() && nb->second) {
			int64_t new_base = nb->second;
			auto c = layout.claws.find(new_base);
			row["claw"] = c != layout.claws.end() ? Variant(c->second) : row.get("claw", Variant());
			Array claws;
			claws.push_back(row["claw"]);
			row["claws"] = claws;
			Dictionary home = hsub(row, "claw_home").duplicate(false);
			Dictionary rel;
			rel["objid"] = new_base;
			home["relativeto"] = rel;
			row["claw_home"] = home;
			Array seekers = harr(row.get("seekers", Variant())), out;
			for (int64_t i = 0; i < seekers.size(); i++) {
				Dictionary s = ((Dictionary)seekers[i]).duplicate(false);
				s["arm_base"] = new_base;
				s["arm_claw"] = c != layout.claws.end() ? c->second : (int64_t)0;
				s["arm_segment"] = (int64_t)0;
				out.push_back(s);
			}
			row["seekers"] = out;
		}
	}
	return row;
}

// scheduling.PhaseSchedule
class PhaseSchedule {
public:
	std::vector<double> periods;
	std::vector<std::vector<std::pair<double, Dictionary>>> rows;
	bool repeat = true;
	std::function<Dictionary(Dictionary)> map_event;
	std::optional<int64_t> phase;
	size_t cursor = 0;
	int64_t cycle = 0;

	PhaseSchedule(const HardPack &pack, const std::vector<std::pair<double, Dictionary>> &input, const std::vector<double> *p_periods = nullptr,
			std::function<Dictionary(Dictionary)> p_map = nullptr) :
			map_event(std::move(p_map)) {
		Array phases = pack.phase_doc["phases"];
		std::vector<double> starts;
		for (int64_t i = 0; i < phases.size(); i++) {
			starts.push_back(num(((Dictionary)phases[i])["start"]) - pack.fight_start());
			Dictionary p = phases[i];
			periods.push_back(num(p.has("pattern_duration_s") ? p["pattern_duration_s"] : p["duration_s"]));
		}
		if (p_periods) {
			periods = *p_periods;
		}
		rows.resize((size_t)phases.size());
		for (auto &[at, event] : input) {
			int64_t index;
			if (event.has("phase_index")) {
				index = py::to_int(event["phase_index"]);
			} else {
				index = (int64_t)(std::upper_bound(starts.begin(), starts.end(), at + 1e-9) - starts.begin()) - 1;
			}
			if (0 <= index && index < phases.size()) {
				double offset = std::max(0.0, event.has("phase_at") ? num(event["phase_at"]) : at - starts[(size_t)index]);
				rows[(size_t)index].push_back({ offset, event.duplicate(false) });
			}
		}
		for (auto &pattern : rows) {
			std::stable_sort(pattern.begin(), pattern.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
		}
	}

	Array step(double now, int64_t ph, double age, const std::set<std::string> &suppressed = {}) {
		Array result;
		if (!phase || *phase != ph) {
			phase = ph;
			cursor = 0;
			cycle = 0;
		}
		if (ph < 0 || ph >= (int64_t)rows.size()) {
			return result;
		}
		auto &pattern = rows[(size_t)ph];
		if (pattern.empty()) {
			return result;
		}
		double period = periods[(size_t)ph];
		double epoch = now - age;
		while (true) {
			if (cursor == pattern.size()) {
				if (!repeat || period <= 0) {
					break;
				}
				cursor = 0;
				cycle += 1;
			}
			double offset = pattern[cursor].first;
			Dictionary event = pattern[cursor].second;
			double local_at = offset + (double)cycle * period;
			if (local_at > age + 1e-9) {
				break;
			}
			cursor += 1;
			if (suppressed.count(py::utf8(event["kind"]))) {
				continue;
			}
			Variant sw = event.get("suppress_with", Variant());
			if (sw.get_type() == Variant::STRING && suppressed.count(py::utf8(sw))) {
				continue;
			}
			Dictionary e = with(event, { { "at", hround(epoch + local_at, 6) }, { "phase", "p" + String::num_int64(ph + 1) }, { "loop", cycle } });
			if (map_event) {
				e = map_event(e);
			}
			result.push_back(e);
		}
		return result;
	}
};

// scheduling.randomised_pull_plan
inline PullPlan randomised_pull_plan(const HardPack &pack, PyRandom &rng) {
	std::vector<int64_t> pool = pack.wall_ids();
	std::sort(pool.begin(), pool.end());
	OrderedMap<String, std::vector<int64_t>> groups;
	Array pulls = harr(pack.arm_motion.get("wall_pulls", Variant()));
	for (int64_t i = 0; i < pulls.size(); i++) {
		Dictionary row = pulls[i];
		String key = key_of({ row.get("phase_index", Variant()), row.get("group_at", Variant()) });
		std::vector<int64_t> *g = groups.find(key);
		if (g == nullptr) {
			groups.set(key, { py::to_int(row["wall"]) });
		} else {
			g->push_back(py::to_int(row["wall"]));
		}
	}
	PullPlan plan;
	for (const String &key : groups.order) {
		std::vector<int64_t> recorded = *groups.find(key);
		size_t size = recorded.size();
		std::vector<int64_t> drawn;
		if (0 < size && size <= pool.size()) {
			for (int64_t i : rng.sample_indices((int64_t)pool.size(), (int64_t)size)) {
				drawn.push_back(pool[(size_t)i]);
			}
		} else {
			drawn = recorded;
		}
		std::vector<int64_t> sorted_rec = recorded;
		std::sort(sorted_rec.begin(), sorted_rec.end());
		std::map<int64_t, int64_t> m;
		for (size_t i = 0; i < sorted_rec.size() && i < drawn.size(); i++) {
			m[sorted_rec[i]] = drawn[i];
		}
		plan[key] = m;
	}
	return plan;
}

// attack_clocks.WallPullClock
class WallPullClock {
public:
	WallPullClock(const HardPack &p_pack, PyRandom *p_rng) : pack(p_pack), rng(p_rng) {
		policy = hsub(pack.attack_policy, "wall");
		enabled = py::truthy(policy.get("enabled", Variant()));
		std::vector<double> starts;
		Array phases = harr(pack.phase_doc.get("phases", Variant()));
		for (int64_t i = 0; i < phases.size(); i++) {
			starts.push_back(hnum(phases[i], "start") - pack.fight_start());
		}
		Array pulls = harr(pack.arm_motion.get("wall_pulls", Variant()));
		for (int64_t i = 0; i < pulls.size(); i++) {
			Dictionary row = pulls[i];
			Variant phase = row.get("phase_index", Variant());
			int64_t p;
			if (phase.get_type() == Variant::NIL) {
				double at = hnum(row, "at");
				p = std::max((int64_t)0, (int64_t)(std::upper_bound(starts.begin(), starts.end(), at) - starts.begin()) - 1);
			} else {
				p = py::to_int(phase);
			}
			Variant ga = row.has("group_at") ? row["group_at"] : row.get("at", Variant());
			String key = key_of({ p, ga });
			auto *g = groups.find(key);
			if (g == nullptr) {
				groups.set(key, { p, { row } });
			} else {
				g->second.push_back(row);
			}
		}
		layout = arm_layout(pack);
	}
	const HardPack &pack;
	PyRandom *rng;
	Dictionary policy;
	bool enabled = false;
	OrderedMap<String, std::pair<int64_t, std::vector<Dictionary>>> groups;
	ArmLayout layout;
	std::optional<double> next_at;
	int64_t serial = 0;
	std::optional<double> release_wait, release_at;
	std::optional<int64_t> wait_phase;
	bool ring_group_seen = false;
	std::function<std::vector<int64_t>()> available_claws;
	std::optional<std::vector<Dictionary>> pending_source;
	std::optional<int64_t> pending_phase;
	bool waiting_for_claws = false;

	void note_release(double until) {
		if (release_wait) {
			release_at = until;
			wait_phase.reset();
			next_at = HARD_INF;
		}
	}
	Array samples(const char *by_phase, const char *flat, int64_t phase, double fallback) {
		Dictionary table = hsub(policy, by_phase);
		Array rows = harr(table.get("p" + String::num_int64(phase + 1), Variant()));
		if (!rows.is_empty()) {
			return rows;
		}
		rows = harr(policy.get(flat, Variant()));
		if (rows.is_empty()) {
			rows.push_back(fallback);
		}
		return rows;
	}
	double pick(const Array &a) { return num(a[rng->choice_index(a.size())]); }

	Array step(double now, int64_t phase, double age) {
		Array events;
		if (!enabled || phase < 1) {
			return events;
		}
		if (!next_at) {
			Array delays = harr(policy.get("initial_delay_samples_s", Variant()));
			if (delays.is_empty()) {
				delays.push_back(9.);
			}
			next_at = now - age + pick(delays);
		} else if (release_at && (!wait_phase || *wait_phase != phase)) {
			release_wait = pick(samples("next_after_release_by_phase", "next_after_release_samples_s", phase, 15.));
			wait_phase = phase;
			next_at = *release_at + *release_wait;
		}
		if (now + 1e-9 < *next_at) {
			return events;
		}
		std::vector<std::vector<Dictionary>> candidates;
		for (const String &k : groups.order) {
			auto &g = *groups.find(k);
			if (g.first == phase) {
				candidates.push_back(g.second);
			}
		}
		if (candidates.empty()) {
			return events;
		}
		if (phase >= 2 && !ring_group_seen) {
			std::vector<std::vector<Dictionary>> leaders, pairs;
			for (auto &rows : candidates) {
				if (rows.size() >= 2) {
					pairs.push_back(rows);
					for (auto &r : rows) {
						if (py::eq(r["wall"], (int64_t)217)) {
							leaders.push_back(rows);
							break;
						}
					}
				}
			}
			if (!leaders.empty()) {
				candidates = leaders;
			} else if (!pairs.empty()) {
				candidates = pairs;
			}
		}
		if (!pending_source || !pending_phase || *pending_phase != phase) {
			pending_source = candidates[(size_t)rng->choice_index((int64_t)candidates.size())];
			pending_phase = phase;
		}
		std::vector<Dictionary> source = *pending_source;
		String key = key_of({ source[0].get("phase_index", Variant()), source[0].get("group_at", Variant()) });
		std::set<int64_t> available;
		if (available_claws) {
			for (int64_t c : available_claws()) {
				available.insert(c);
			}
		} else {
			for (auto &[b, c] : layout.claws) {
				available.insert(c);
			}
		}
		std::vector<int64_t> walls = pack.wall_ids();
		std::sort(walls.begin(), walls.end());
		std::vector<int64_t> eligible;
		for (int64_t wall : walls) {
			auto b = layout.walls.find(wall);
			if (b == layout.walls.end()) {
				continue;
			}
			auto c = layout.claws.find(b->second);
			if (c != layout.claws.end() && available.count(c->second)) {
				eligible.push_back(wall);
			}
		}
		if (eligible.size() < source.size()) {
			waiting_for_claws = true;
			return events;
		}
		std::vector<int64_t> drawn;
		for (int64_t i : rng->sample_indices((int64_t)eligible.size(), (int64_t)source.size())) {
			drawn.push_back(eligible[(size_t)i]);
		}
		waiting_for_claws = false;
		pending_source.reset();
		if (phase >= 2) {
			ring_group_seen = true;
		}
		std::vector<int64_t> originals;
		for (auto &r : source) {
			originals.push_back(py::to_int(r["wall"]));
		}
		std::sort(originals.begin(), originals.end());
		PullPlan plan;
		for (size_t i = 0; i < originals.size(); i++) {
			plan[key][originals[i]] = drawn[i];
		}
		double hold = pick(samples("hold_after_hands_home_by_phase", "hold_after_hands_home_samples_s", phase, 12.));
		Array rw = harr(policy.get("next_after_release_samples_s", Variant()));
		if (rw.is_empty()) {
			rw.push_back(15.);
		}
		release_wait = pick(rw);
		serial += 1;
		next_at = HARD_INF;
		Array group_walls;
		for (auto &r : source) {
			group_walls.push_back(r["wall"]);
		}
		for (auto &original : source) {
			Dictionary row = py::deepcopy(original);
			row["kind"] = "wall_pull";
			row["group_walls"] = group_walls.duplicate();
			Array w, c;
			w.push_back(row["wall"]);
			c.push_back(row["claw"]);
			row["walls"] = w;
			row["claws"] = c;
			row["captured_pull"] = py::deepcopy(original);
			row = remap_pull_row(row, &plan, layout);
			row["at"] = hround(now, 6);
			row["phase_index"] = phase;
			row["phase_at"] = age;
			row["phase"] = "p" + String::num_int64(phase + 1);
			row["group_at"] = now;
			row["wall_group"] = serial;
			row["loop"] = serial;
			row["interactive"] = true;
			row["hold_after_hands_home_s"] = hold;
			events.push_back(row);
		}
		return events;
	}
};

// attack_clocks.RingBurstClock
class RingBurstClock {
public:
	RingBurstClock(const HardPack &pack, PyRandom *p_rng) : rng(p_rng) {
		policy = hsub(pack.attack_policy, "ring");
		enabled = py::truthy(policy.get("enabled", Variant())) && py::truthy(policy.get("profiles", Variant()));
	}
	const double LEAD_S = .205;
	Dictionary policy;
	PyRandom *rng;
	bool enabled = false;
	std::optional<double> unlock_at;
	std::optional<String> unlock_group;
	std::optional<double> start;
	std::vector<double> offsets;
	size_t cursor = 0, anim_cursor = 0;
	double base = 0.;
	int64_t direction = 1;
	double rest = 5.48;
	bool paused = false;

	void note_wall_pull(const Dictionary &row, int64_t phase) {
		if (!enabled || phase < 2 || row.get("attach_at", Variant()).get_type() == Variant::NIL) {
			return;
		}
		String key = key_of({ row.has("wall_group") ? row["wall_group"] : row.get("group_at", Variant()), row.get("loop", (int64_t)0) });
		if (!unlock_group) {
			unlock_group = key;
		} else if (key != *unlock_group) {
			return;
		}
		double candidate = num(row["attach_at"]) - hnum(policy, "unlock_before_attach_s", .102);
		if (!unlock_at || candidate < *unlock_at) {
			unlock_at = candidate;
		}
	}
	void begin(double when, std::optional<double> aim_deg) {
		Array profiles = policy["profiles"];
		Dictionary profile = profiles[rng->choice_index(profiles.size())];
		offsets.clear();
		Array o = profile["offsets_s"];
		for (int64_t i = 0; i < o.size(); i++) {
			offsets.push_back(num(o[i]));
		}
		direction = py::to_int(profile["direction"]);
		base = rng->uniform(0., 360.);
		if (aim_deg) {
			double delta = py::mod(*aim_deg - base + 180.0, 360.0) - 180.0;
			if (std::fabs(delta) > 1.0) {
				direction = delta > 0 ? 1 : -1;
			}
		}
		Array rs = harr(policy.get("rest_samples_s", Variant()));
		if (rs.is_empty()) {
			rs.push_back(5.48);
		}
		rest = num(rs[rng->choice_index(rs.size())]);
		start = when;
		cursor = anim_cursor = 0;
	}
	Array step(double now, int64_t phase, bool suppressed, std::optional<double> resume_at, std::optional<double> aim_deg) {
		std::vector<Dictionary> events;
		if (!enabled || !unlock_at) {
			return Array();
		}
		if (suppressed) {
			if (!paused) {
				start.reset();
				paused = true;
			}
			if (!resume_at || now < *resume_at - LEAD_S) {
				return Array();
			}
			if (!start) {
				begin(std::max(*unlock_at, *resume_at), aim_deg);
			}
		} else {
			if (!start) {
				begin(paused ? std::max(*unlock_at, now) : *unlock_at, aim_deg);
			}
			paused = false;
		}
		while (true) {
			while (anim_cursor < offsets.size()) {
				double at = *start + offsets[anim_cursor] - LEAD_S;
				if (at > now + 1e-9) {
					break;
				}
				Dictionary e;
				e["kind"] = "boss_anim";
				e["anim"] = "SHOOT4";
				e["animid"] = (int64_t)2;
				e["time_ms"] = (int64_t)396;
				e["pattern"] = "ring";
				e["at"] = hround(at, 6);
				events.push_back(e);
				anim_cursor += 1;
			}
			while (cursor < offsets.size()) {
				double at = *start + offsets[cursor];
				if (at > now + 1e-9 || suppressed) {
					break;
				}
				double angle = py::mod(base + (double)direction * 14.4 * (double)cursor, 360.);
				Dictionary e;
				e["kind"] = "volley";
				e["pattern"] = "ring";
				e["count"] = (int64_t)1;
				e["damage"] = (int64_t)45;
				e["facing_deg"] = angle;
				e["base_deg"] = hround(base, 3);
				e["phase"] = "p" + String::num_int64(phase + 1);
				e["at"] = hround(at, 6);
				events.push_back(e);
				cursor += 1;
			}
			double next_start = *start + offsets.back() + rest;
			if (cursor < offsets.size() || next_start - LEAD_S > now) {
				break;
			}
			begin(next_start, aim_deg);
		}
		std::stable_sort(events.begin(), events.end(), [](const Dictionary &a, const Dictionary &b) { return num(a["at"]) < num(b["at"]); });
		Array out;
		for (auto &e : events) {
			out.push_back(e);
		}
		return out;
	}
};

// controller.GasScheduler: line gas swept along a pulled pair of walls
class GasScheduler {
public:
	explicit GasScheduler(const HardPack &p_pack) : pack(p_pack) {
		Dictionary gas = hsub(pack.gas_mode, "gas");
		Dictionary wire = pack.line_gas;
		wave_period = hnum(wire, "wave_period_s", 2.421);
		Array wo = harr(wire.get("wave_offsets_s", Variant()));
		if (wo.is_empty()) {
			for (int i = 0; i < 15; i++) {
				wave_offsets.push_back(i * wave_period);
			}
		} else {
			for (int64_t i = 0; i < wo.size(); i++) {
				wave_offsets.push_back(num(wo[i]));
			}
		}
		anim_lead = hnum(wire, "anim_lead_s", 1.17);
		resume_tail = hnum(wire, "resume_tail_s", 4.28);
		suppress_lead = hnum(wire, "suppress_lead_s", 3.025);
		first_offset = hnum(gas, "first_offset_mp", 36176);
		cell_mp = hnum(gas, "cell_mp", 40960);
		gap_mp = hnum(gas, "gap_mp", 3328);
		lifetime_s = hnum(gas, "lifetime_s", 1.05);
		front_speed = hnum(gas, "front_speed", 102400);
		spawn_interval = hnum(gas, "spawn_interval_s", 0.205);
	}
	const double LEAD_S = 0.561;
	const HardPack &pack;
	double wave_period, anim_lead, resume_tail, suppress_lead, first_offset, cell_mp, gap_mp, lifetime_s, front_speed, spawn_interval;
	std::vector<double> wave_offsets;
	String axis;
	std::vector<int64_t> walls;
	double start = 0, next_wave = 0;
	size_t waves = 0, anim_cursor = 0;
	bool fired = false, started = false, stopped = false, suppressed = false, announced = false;
	std::optional<String> group_key;
	bool active() const { return started && !stopped; }

	void note_wall_pull(const Dictionary &row, int64_t phase_index) {
		// (gas.enabled false: the normal Temple's boss, tl_run, gasses nothing; MEASURED)
		if (phase_index != 2 || row.get("attach_at", Variant()).get_type() == Variant::NIL ||
				!py::truthy(hsub(pack.gas_mode, "gas").get("enabled", true))) {
			return;
		}
		String key = key_of({ row.has("wall_group") ? row["wall_group"] : row.get("group_at", Variant()), row.get("loop", (int64_t)0) });
		if (fired) {
			if (group_key && key == *group_key && waves == 0) {
				start = std::max(start, num(row["attach_at"]) + LEAD_S);
				next_wave = start;
			}
			return;
		}
		Array gw = harr(row.get("group_walls", Variant()));
		if (gw.is_empty()) {
			gw = harr(row.get("walls", Variant()));
		}
		if (gw.size() != 2) {
			return;
		}
		auto b = pack.play_bounds();
		auto n0 = wall_normal(pack.tmpl(py::to_int(gw[0])), b), n1 = wall_normal(pack.tmpl(py::to_int(gw[1])), b);
		bool parallel = (n0[0] == 0 && n1[0] == 0) || (n0[1] == 0 && n1[1] == 0);
		if (!parallel) {
			return;
		}
		axis = n0[0] == 0 ? "horizontal" : "vertical";
		walls = { py::to_int(gw[0]), py::to_int(gw[1]) };
		fired = true;
		group_key = key;
		started = true;
		start = num(row["attach_at"]) + LEAD_S;
		next_wave = start;
	}
	Array step(double now) {
		Array events;
		if (!started || stopped) {
			if (stopped) {
				suppressed = false;
			}
			return events;
		}
		suppressed = now + 1e-9 >= start - suppress_lead;
		while (anim_cursor < wave_offsets.size() && now + 1e-9 >= start + wave_offsets[anim_cursor] - anim_lead) {
			double when = start + wave_offsets[anim_cursor] - anim_lead;
			Dictionary e;
			if (!announced) {
				e["kind"] = "gas_start";
				e["at"] = hround(when, 6);
				e["wall"] = walls[0];
				e["axis"] = axis;
				e["front_speed"] = front_speed;
				e["spawn_interval"] = spawn_interval;
				e["first_offset_mp"] = first_offset;
				e["cell_mp"] = cell_mp;
				e["gap_mp"] = gap_mp;
				e["lifetime_s"] = lifetime_s;
				e["anim"] = "SHOOT3";
				e["origin"] = "boss";
				announced = true;
			} else {
				e["kind"] = "boss_anim";
				e["anim"] = "SHOOT3";
				e["at"] = hround(when, 6);
			}
			events.push_back(e);
			anim_cursor += 1;
		}
		while (waves < wave_offsets.size() && start + wave_offsets[waves] <= now + 1e-9) {
			Dictionary e;
			e["kind"] = "gas_wave";
			e["at"] = hround(start + wave_offsets[waves], 6);
			e["wave"] = (int64_t)waves;
			events.push_back(e);
			waves += 1;
		}
		double last = start + wave_offsets.back();
		if (waves >= wave_offsets.size() && now + 1e-9 >= last + resume_tail) {
			stopped = true;
			suppressed = false;
			Dictionary e;
			e["kind"] = "gas_stop";
			e["at"] = hround(now, 6);
			events.push_back(e);
		}
		return events;
	}
};

// controller.SpecialGasScheduler: the final phase's radial gas roll
class SpecialGasScheduler {
public:
	SpecialGasScheduler(const HardPack &p_pack, PyRandom *p_rng) : pack(p_pack), rng(p_rng) {
		Dictionary doc = pack.special_gas;
		gas_chance = hnum(doc, "gas_chance", .3);
		Variant rs = doc.get("roll_scope", Variant());
		roll_scope = py::truthy(rs) ? (String)rs : String("fight");
		first_burst_delay = num(doc.get("first_burst_after_freeze_s", 8.599));
		suppression_delay = num(doc.get("suppression_after_freeze_s", 2.814));
		resume_tail = num(doc.get("resume_after_last_ring_s", 2.735));
		std::vector<double> offsets;
		Array bursts_doc = harr(doc.get("bursts", Variant()));
		for (int64_t i = 0; i < bursts_doc.size(); i++) {
			Dictionary burst = bursts_doc[i];
			offsets.push_back(hnum(burst, "phase_at"));
			std::vector<std::pair<double, Dictionary>> timeline;
			Dictionary anim = hsub(burst, "anim");
			Dictionary a;
			a["kind"] = "special_gas_anim";
			a["animid"] = (int64_t)hnum(anim, "animid", 5);
			a["time_ms"] = (int64_t)hnum(anim, "time", 2640);
			timeline.push_back({ 0.0, a });
			double core_at = hnum(burst, "core_delay_s", 0.67);
			Dictionary c;
			c["kind"] = "special_gas_core";
			c["life_s"] = hnum(burst, "core_life_s", 0.2);
			timeline.push_back({ core_at, c });
			Array rings = harr(burst.get("rings", Variant()));
			for (int64_t r = 0; r < rings.size(); r++) {
				Dictionary ring = rings[r];
				Array offs = harr(ring.get("offsets", Variant()));
				Dictionary e;
				e["kind"] = "special_gas_ring";
				e["ring"] = r;
				e["offsets"] = offs.duplicate();
				e["count"] = (int64_t)hnum(ring, "count", (double)offs.size());
				e["sound"] = r == 0 ? Variant("lab.blaser") : Variant();
				timeline.push_back({ core_at + hnum(ring, "delay_s"), e });
			}
			std::stable_sort(timeline.begin(), timeline.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
			bursts.push_back(timeline);
		}
		for (double v : offsets) {
			burst_offsets.push_back(v - offsets[0]);
		}
	}
	const HardPack &pack;
	PyRandom *rng;
	double gas_chance, first_burst_delay, suppression_delay, resume_tail;
	String roll_scope;
	std::vector<std::vector<std::pair<double, Dictionary>>> bursts;
	std::vector<double> burst_offsets;
	std::vector<std::pair<double, Dictionary>> timeline;
	size_t cursor = 0;
	bool decided = false, rolled_once = false, started = false, stopped = false, suppressed = false;
	std::set<String> seen_groups;
	std::optional<double> ends_at, suppression_at;
	std::optional<String> active_group;
	double anchor_action_end = 0.;
	std::set<int64_t> planned_walls;
	bool active() const { return started && !stopped; }

	void note_wall_pull(const Dictionary &row, int64_t phase_index) {
		// (enabled false: the normal Temple's boss, tl_run, gasses nothing; MEASURED)
		if (phase_index != ((Array)pack.phase_doc["phases"]).size() - 1 || row.get("attach_at", Variant()).get_type() == Variant::NIL ||
				!py::truthy(pack.special_gas.get("enabled", true))) {
			return;
		}
		Array walls = harr(row.get("group_walls", Variant()));
		if (walls.is_empty()) {
			walls = harr(row.get("walls", Variant()));
		}
		if (walls.size() < 4) {
			return;
		}
		String key = key_of({ row.has("wall_group") ? row["wall_group"] : row.get("group_at", Variant()), row.get("loop", (int64_t)0) });
		if (started && (!active_group || key != *active_group)) {
			return;
		}
		if (!active_group || key != *active_group) {
			if (seen_groups.count(key)) {
				return;
			}
			seen_groups.insert(key);
			if (roll_scope == "fight" && rolled_once) {
				return;
			}
			rolled_once = true;
			decided = true;
			if (rng->random() >= gas_chance) {
				return;
			}
			active_group = key;
			planned_walls.clear();
		}
		anchor_action_end = std::max(anchor_action_end, num(row.has("freeze_at") ? row["freeze_at"] : row["attach_at"]));
		planned_walls.insert(py::to_int(row["wall"]));
		if (planned_walls.size() < 4) {
			return;
		}
		suppression_at = anchor_action_end + suppression_delay;
		double anchor = anchor_action_end + first_burst_delay;
		timeline.clear();
		for (size_t i = 0; i < burst_offsets.size(); i++) {
			for (auto &[local, payload] : bursts[i]) {
				timeline.push_back({ anchor + burst_offsets[i] + local, payload });
			}
		}
		std::stable_sort(timeline.begin(), timeline.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
		started = true;
		double last = timeline.empty() ? anchor : timeline.back().first;
		ends_at = last + resume_tail;
	}
	Array step(double now) {
		Array events;
		if (!started || stopped || planned_walls.size() < 4) {
			if (stopped) {
				suppressed = false;
			}
			return events;
		}
		suppressed = now + 1e-9 >= *suppression_at;
		while (cursor < timeline.size() && timeline[cursor].first <= now + 1e-9) {
			Dictionary row = timeline[cursor].second.duplicate(false);
			row["at"] = hround(timeline[cursor].first, 6);
			events.push_back(row);
			cursor += 1;
		}
		if (now + 1e-9 >= *ends_at) {
			stopped = true;
			suppressed = false;
		}
		return events;
	}
};

// scheduling.encounter_schedules
struct Schedules {
	std::unique_ptr<PhaseSchedule> volleys, structures, seekers;
};

inline Schedules encounter_schedules(const HardPack &pack, const PullPlan &pull_plan, PyRandom *rng) {
	ArmLayout layout = arm_layout(pack);
	std::vector<std::pair<double, Dictionary>> volleys, structures, adds, carry_rows;
	Array seq = harr(pack.phase_doc.get("attack_sequence", Variant()));
	if (seq.is_empty()) {
		seq = harr(pack.phase_doc.get("volley_sequence", Variant()));
	}
	static const std::map<std::string, double> ANIM_LEAD_S = { { "single", 1.01 }, { "triple", 0.56 }, { "ring", 0.205 } };
	for (int64_t i = 0; i < seq.size(); i++) {
		Dictionary row = seq[i];
		int64_t count = (int64_t)hnum(row, "count", 1);
		Variant pv = row.get("pattern", Variant());
		String pattern = py::truthy(pv) ? (String)pv : String(count == 1 ? "single" : count == 3 ? "triple" : "ring");
		Dictionary event = with(row, { { "kind", "volley" }, { "pattern", pattern }, { "damage", (int64_t)45 } });
		if (pattern == "ring") {
			event["step_deg"] = 14.4;
		}
		double at = num(row["at"]) - pack.fight_start();
		Dictionary spec = hsub(row, "animation");
		auto lf = ANIM_LEAD_S.find(py::utf8(pattern));
		double lead = hnum(spec, "lead_s", lf == ANIM_LEAD_S.end() ? 0. : lf->second);
		bool carry = pattern == "triple" && py::eq(row.get("phase_index", Variant()), (int64_t)1) && row.get("phase_at", Variant()).get_type() != Variant::NIL;
		if (lead) {
			Dictionary animation;
			animation["kind"] = "boss_anim";
			animation["anim"] = pattern == "ring" ? "SHOOT4" : "SHOOT";
			animation["suppress_with"] = "volley";
			animation["pattern"] = pattern;
			animation["at"] = at;
			if (spec.get("animid", Variant()).get_type() != Variant::NIL) {
				animation["animid"] = spec["animid"];
				animation["time_ms"] = spec["time_ms"];
			}
			if (row.has("phase_index")) {
				animation["phase_index"] = row["phase_index"];
				animation["phase_at"] = std::max(0., num(row["phase_at"]) - lead);
			}
			volleys.push_back({ at - lead, animation });
			if (carry) {
				carry_rows.push_back({ std::max(0.0, num(row["phase_at"]) - lead), animation });
			}
		}
		volleys.push_back({ at, event });
		if (carry) {
			carry_rows.push_back({ num(row["phase_at"]), event });
		}
	}
	Array bramble = harr(pack.add_mechanics.get("bramble_waves", Variant()));
	for (int64_t i = 0; i < bramble.size(); i++) {
		Dictionary wave = bramble[i];
		Dictionary event;
		event["kind"] = "arm_pull";
		event["segments"] = (int64_t)((Array)wave["tendrils"]).size();
		event["wave"] = wave;
		if (wave.has("phase_index")) {
			event["phase_index"] = wave["phase_index"];
			event["phase_at"] = wave["phase_at"];
		}
		structures.push_back({ num(wave["at"]), event });
	}
	Array pulls = harr(pack.arm_motion.get("wall_pulls", Variant()));
	std::map<String, Array> groups;
	for (int64_t i = 0; i < pulls.size(); i++) {
		Dictionary row = pulls[i];
		groups[key_of({ row.get("phase_index", Variant()), row.get("group_at", Variant()) })].push_back(py::to_int(row["wall"]));
	}
	bool coupled = false;
	for (int64_t i = 0; i < pulls.size(); i++) {
		Dictionary row = pulls[i];
		coupled = coupled || py::truthy(row.get("seekers", Variant()));
		String key = key_of({ row.get("phase_index", Variant()), row.get("group_at", Variant()) });
		Array gw = groups.count(key) ? groups[key].duplicate() : Array();
		if (gw.is_empty()) {
			gw.push_back(row["wall"]);
		}
		Array w, c;
		w.push_back(row["wall"]);
		c.push_back(row["claw"]);
		Dictionary event = with(row, { { "kind", "wall_pull" }, { "walls", w }, { "claws", c }, { "group_walls", gw } });
		event["captured_pull"] = event.duplicate(false);
		event = remap_pull_row(event, &pull_plan, layout);
		double at = num(row["at"]) - (row.has("phase_index") ? 0. : hnum(row, "anim_lead_s"));
		structures.push_back({ at, event });
	}
	Dictionary params = pack.seeker_params();
	std::map<std::pair<int64_t, int64_t>, int64_t> by_wall;
	for (auto &[key, mapping] : pull_plan) {
		(void)key;
	}
	// (the pull plan's keys carry the phase index first)
	for (int64_t i = 0; i < pulls.size(); i++) {
		Dictionary row = pulls[i];
		String key = key_of({ row.get("phase_index", Variant()), row.get("group_at", Variant()) });
		auto f = pull_plan.find(key);
		if (f == pull_plan.end()) {
			continue;
		}
		Variant pi = row.get("phase_index", Variant());
		for (auto &[old_wall, new_wall] : f->second) {
			by_wall[{ py::truthy(pi) ? py::to_int(pi) : 0, old_wall }] = new_wall;
		}
	}
	if (!coupled) {
		Array spawns = pack.seeker_spawns();
		for (int64_t i = 0; i < spawns.size(); i++) {
			Dictionary row = spawns[i];
			auto f = by_wall.find({ (int64_t)hnum(row, "phase_index"), (int64_t)hnum(row, "wall") });
			if (f != by_wall.end() && f->second != (int64_t)hnum(row, "wall")) {
				auto nb = layout.walls.find(f->second);
				if (nb != layout.walls.end() && nb->second) {
					auto cl = layout.claws.find(nb->second);
					row = with(row, { { "arm_base", nb->second }, { "arm_claw", cl != layout.claws.end() ? cl->second : (int64_t)0 }, { "arm_segment", (int64_t)0 } });
				}
			}
			Dictionary event = with(row, { { "kind", "seeker_spawn" }, { "props", row["props"] }, { "first_shot_delay_s", params.get("first_shot_delay_s", Variant()) },
												 { "shot_period_s", params.get("shot_period_s", Variant()) } });
			double at;
			if (row.has("at")) {
				at = num(row["at"]);
			} else {
				int64_t index = (int64_t)hnum(row, "phase_index");
				Array phases = harr(pack.phase_doc.get("phases", Variant()));
				double start = index < phases.size() ? hnum(phases[index], "start") : 0.0;
				at = start + hnum(row, "phase_at");
			}
			adds.push_back({ at, event });
		}
	}
	// repeated wall pulls draw their walls afresh each loop
	auto repeated_plan = std::make_shared<std::map<String, std::map<int64_t, int64_t>>>();
	const HardPack *pk = &pack;
	auto remap_repeated = [repeated_plan, pk, layout, rng](Dictionary event) -> Dictionary {
		if (rng == nullptr || event["kind"] != Variant("wall_pull") || !py::truthy(event.get("loop", Variant()))) {
			return event;
		}
		Dictionary captured = event["captured_pull"];
		String key = key_of({ captured.get("phase_index", Variant()), captured.get("group_at", Variant()) });
		String cycle_key = key + py::to_str(event["loop"]) + "|";
		if (!repeated_plan->count(cycle_key)) {
			std::vector<int64_t> original;
			Array gw = captured["group_walls"];
			for (int64_t i = 0; i < gw.size(); i++) {
				original.push_back(py::to_int(gw[i]));
			}
			std::sort(original.begin(), original.end());
			std::vector<int64_t> pool = pk->wall_ids();
			std::sort(pool.begin(), pool.end());
			std::vector<int64_t> drawn;
			if (original.size() <= pool.size()) {
				for (int64_t i : rng->sample_indices((int64_t)pool.size(), (int64_t)original.size())) {
					drawn.push_back(pool[(size_t)i]);
				}
			} else {
				for (size_t i = 0; i < original.size(); i++) {
					drawn.push_back(pool[(size_t)rng->choice_index((int64_t)pool.size())]);
				}
			}
			std::map<int64_t, int64_t> m;
			for (size_t i = 0; i < original.size(); i++) {
				m[original[i]] = drawn[i];
			}
			(*repeated_plan)[cycle_key] = m;
		}
		Dictionary fresh = with(captured, { { "at", event["at"] }, { "phase", event["phase"] }, { "loop", event["loop"] } });
		PullPlan plan;
		plan[key] = (*repeated_plan)[cycle_key];
		return remap_pull_row(fresh, &plan, layout);
	};
	Array phases = harr(pack.phase_doc.get("phases", Variant()));
	std::optional<std::vector<double>> volley_periods;
	if (!carry_rows.empty() && phases.size() > 1) {
		Dictionary p1 = phases[1];
		double base_period = num(p1.has("pattern_duration_s") ? p1["pattern_duration_s"] : p1["duration_s"]);
		for (int64_t phase_index = 2; phase_index < phases.size(); phase_index++) {
			for (auto &[offset, event] : carry_rows) {
				volleys.push_back({ offset, with(event, { { "phase_index", phase_index }, { "phase_at", offset } }) });
			}
		}
		std::vector<double> periods;
		for (int64_t i = 0; i < phases.size(); i++) {
			Dictionary p = phases[i];
			periods.push_back(num(p.has("pattern_duration_s") ? p["pattern_duration_s"] : p["duration_s"]));
		}
		for (size_t i = 2; i < periods.size(); i++) {
			periods[i] = base_period;
		}
		volley_periods = periods;
	}
	Schedules s;
	s.volleys = std::make_unique<PhaseSchedule>(pack, volleys, volley_periods ? &*volley_periods : nullptr);
	s.structures = std::make_unique<PhaseSchedule>(pack, structures, nullptr, remap_repeated);
	s.seekers = std::make_unique<PhaseSchedule>(pack, adds);
	return s;
}

// controller.LabHardBossController
class BossController {
public:
	BossController(const HardPack &p_pack, PyRandom *p_rng) :
			pack(p_pack), rng(p_rng), machine(specs_from_document(pack.phase_doc)), gas(pack), special_gas(pack, rng), rings(pack, rng), wall_clock(pack, rng) {
		pull_plan = randomised_pull_plan(pack, *rng);
		sched = encounter_schedules(pack, pull_plan, rng);
		Dictionary first;
		first["kind"] = "boss_anim";
		first["anim"] = "SHOOT";
		first["phase"] = "p1";
		first["at"] = 0.0;
		events.push_back(first);
	}
	const HardPack &pack;
	PyRandom *rng;
	PhaseMachine machine;
	double time = 0.0;
	Array events;
	bool death_emitted = false;
	PullPlan pull_plan;
	Schedules sched;
	GasScheduler gas;
	bool gas_resume_done = false;
	SpecialGasScheduler special_gas;
	RingBurstClock rings;
	WallPullClock wall_clock;
	double wall_hold_until = 0.0;

	void note_wall_hold(double until, double release_at) {
		// (phases.wall_hold_pauses_phase false: the normal Temple's boss,
		// tl_run, changes phase on its 60 s clock with walls held; MEASURED)
		if (py::truthy(pack.phase_doc.get("wall_hold_pauses_phase", true))) {
			wall_hold_until = std::max(wall_hold_until, until);
		}
		wall_clock.note_release(release_at);
	}
	void add_damage(double value) { machine.add_damage(value); }

	Array step(double dt, std::optional<double> aim_deg) {
		Array out;
		if (machine.finished) {
			return out;
		}
		double tick_start = time;
		time += dt;
		double held = std::min(dt, std::max(0., wall_hold_until - tick_start));
		std::vector<Transition> transitions;
		if (held > 0) {
			machine.hold = true;
			machine.step(held);
		}
		machine.hold = false;
		if (dt - held > 0 || held == 0) {
			transitions = machine.step(dt - held);
		}
		static const char *TRANSITION_ANIM[] = { "INTERACT", "INTERACT2", "INTERACT2", "INTERACT2" };
		for (auto &t : transitions) {
			Dictionary e;
			e["kind"] = "phase_change";
			e["phase"] = t.index + 1 < (int64_t)machine.specs.size() ? Variant(machine.specs[(size_t)t.index + 1].id) : Variant("dead");
			e["anim"] = t.index >= 0 && t.index < 4 ? TRANSITION_ANIM[t.index] : "INTERACT2";
			e["at"] = hround(t.at, 6);
			e["phase_damage"] = t.phase_damage;
			out.push_back(e);
		}
		int64_t phase = machine.index;
		double age = machine.time_in_phase;
		if (machine.finished) {
			Dictionary e;
			e["kind"] = "death";
			e["at"] = hround(time, 6);
			death_emitted = true;
			out.push_back(e);
			events.append_array(out);
			return out;
		}
		out.append_array(gas.step(time));
		out.append_array(special_gas.step(time));
		bool suppress = gas.suppressed || special_gas.suppressed;
		if (gas.stopped && !gas_resume_done && !rings.enabled) {
			suppress = true;
			gas_resume_done = true;
		}
		std::set<std::string> sup;
		if (suppress) {
			sup.insert("volley");
		}
		Array recorded = sched.volleys->step(time, phase, age, sup);
		if (rings.enabled && phase >= 2) {
			if (!rings.unlock_at) {
				Array kept;
				for (int64_t i = 0; i < recorded.size(); i++) {
					if (((Dictionary)recorded[i]).get("pattern", Variant()) == Variant("triple")) {
						kept.push_back(recorded[i]);
					}
				}
				recorded = kept;
			} else {
				recorded = Array();
			}
		}
		out.append_array(recorded);
		std::optional<double> resume;
		if (gas.active()) {
			resume = gas.start + gas.wave_offsets.back() + gas.resume_tail;
		}
		if (special_gas.active() && special_gas.ends_at) {
			resume = resume ? std::max(*resume, *special_gas.ends_at) : *special_gas.ends_at;
		}
		out.append_array(rings.step(time, phase, suppress, resume, aim_deg));
		Array wall_events = sched.structures->step(time, phase, age);
		if (wall_clock.enabled) {
			Array kept;
			for (int64_t i = 0; i < wall_events.size(); i++) {
				if (((Dictionary)wall_events[i])["kind"] != Variant("wall_pull")) {
					kept.push_back(wall_events[i]);
				}
			}
			kept.append_array(wall_clock.step(time, phase, age));
			wall_events = kept;
		}
		out.append_array(wall_events);
		for (int64_t i = 0; i < wall_events.size(); i++) {
			Dictionary row = wall_events[i];
			if (row["kind"] != Variant("wall_pull")) {
				continue;
			}
			gas.note_wall_pull(row, phase);
			special_gas.note_wall_pull(row, phase);
		}
		out.append_array(sched.seekers->step(time, phase, age));
		events.append_array(out);
		return out;
	}

	Dictionary status() {
		Dictionary s = machine.status();
		s["map"] = "lab_hard";
		s["time"] = hround(time, 3);
		Dictionary cad;
		Array ck = pack.cadence.keys();
		for (int64_t i = 0; i < ck.size(); i++) {
			if (ck[i] == Variant("wall_groups")) {
				continue;
			}
			Variant v = pack.cadence[ck[i]];
			cad[ck[i]] = v.get_type() == Variant::FLOAT ? Variant(hround((double)v, 3)) : v;
		}
		s["cadence"] = cad;
		s["events"] = (int64_t)events.size();
		s["death"] = death_emitted;
		Dictionary g;
		g["active"] = gas.active();
		g["started"] = gas.started;
		g["stopped"] = gas.stopped;
		s["gas"] = g;
		Dictionary sg;
		sg["active"] = special_gas.active();
		sg["started"] = special_gas.started;
		sg["stopped"] = special_gas.stopped;
		sg["bursts"] = (int64_t)special_gas.bursts.size();
		s["special_gas"] = sg;
		return s;
	}
};

} // namespace lab
} // namespace fullrun
