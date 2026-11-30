// LabHardMission.ArenaMotion and TargetLock (game/scripts/missions/
// lab_hard.gd) in native code: lane MB module MB6. See mb_lab_hard_motion.h.
// Each function follows the script's of the same name, statement for
// statement (r4's units: mPixel and seconds).

#include "mb_lab_hard_motion.h"
#include "mb_sort.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}
Dictionary dict_of(const Dictionary &d, const char *k) {
	const Variant v = d.get(k, Dictionary());
	return v;
}

} // namespace

// ------------------------------------------------------------------ motion

void LabHardArenaMotion::setup(const Dictionary &p_templates, int64_t p_boss_objid, const Array &p_boss) {
	templates = p_templates;
	boss_objid = p_boss_objid;
	boss_position = p_boss;
}

Dictionary LabHardArenaMotion::tpl(int64_t objid) const {
	return templates.get(String::num_int64(objid), Dictionary());
}

Array LabHardArenaMotion::_position(int64_t objid, double now, std::vector<int64_t> visited, const Dictionary &tr) const {
	if (objid == boss_objid) {
		return mb::pair(F(boss_position[0]), F(boss_position[1]));
	}
	if (std::find(visited.begin(), visited.end(), objid) != visited.end()) {
		UtilityFunctions::push_warning(String("LabHard: cyclic arena attachment ") + String::num_int64(objid));
		return mb::pair(0.0, 0.0);
	}
	visited.push_back(objid);
	const Dictionary props = tpl(objid);
	const Variant track = tr.get(objid, Variant());
	const Dictionary mv = !is_null(track) ? Dictionary(Dictionary(track)["move"]) : dict_of(props, "move");
	const Dictionary to = dict_of(mv, "to");
	const Variant parent = dict_of(mv, "relativeto").get("objid", Variant());
	Array target;
	if (!is_null(parent)) {
		const Array pp = _position(I(parent), now, visited, tr);
		double px = pp[0];
		double py = pp[1];
		target = mb::pair(px + F(to.get("xmp", (int64_t)0)), py + F(to.get("ymp", (int64_t)0)));
		const Dictionary lerp = dict_of(mv, "lerp");
		const Variant target_id = dict_of(lerp, "target").get("objid", Variant());
		if (!is_null(target_id)) {
			const Array tp = _position(I(target_id), now, visited, tr);
			double tx = tp[0];
			double ty = tp[1];
			const double amount = F(lerp.get("percentage", (int64_t)0)) / 100.0;
			if (lerp.get("center", false).booleanize()) {
				const Dictionary sp = tpl(I(parent));
				const Dictionary ep = tpl(I(target_id));
				px += F(sp.get("wmp", (int64_t)0)) / 2.0;
				py += F(sp.get("hmp", (int64_t)0)) / 2.0;
				tx += F(ep.get("wmp", (int64_t)0)) / 2.0;
				ty += F(ep.get("hmp", (int64_t)0)) / 2.0;
				target = mb::pair(px + (tx - px) * amount - F(props.get("wmp", (int64_t)0)) / 2.0,
						py + (ty - py) * amount - F(props.get("hmp", (int64_t)0)) / 2.0);
			} else {
				target = mb::pair(px + (tx - px) * amount, py + (ty - py) * amount);
			}
		}
	} else {
		target = mb::pair(F(to.get("xmp", props.get("xmp", (int64_t)0))), F(to.get("ymp", props.get("ymp", (int64_t)0))));
	}
	if (is_null(track)) {
		return target;
	}
	const Dictionary trk = track;
	const double duration = F(to.get("dt", (int64_t)0)) / 1000.0;
	const double amount2 = duration > 0.0 ? mb::clampf((now - F(trk["start"])) / duration, 0.0, 1.0) : 1.0;
	const Array from = trk["from"];
	return mb::pair(F(from[0]) + (F(target[0]) - F(from[0])) * amount2, F(from[1]) + (F(target[1]) - F(from[1])) * amount2);
}

Array LabHardArenaMotion::position(int64_t objid, double now, const Variant &visited, const Variant &tracks_in) const {
	std::vector<int64_t> path;
	if (!is_null(visited)) {
		const Array keys = Dictionary(visited).keys();
		for (int64_t n = 0; n < keys.size(); n++) {
			path.push_back(I(keys[n]));
		}
	}
	return _position(objid, now, path, is_null(tracks_in) ? tracks : Dictionary(tracks_in));
}

Array LabHardArenaMotion::projected_position(int64_t objid, double when) const {
	Array legs;
	for (int64_t n = 0; n < queue.size(); n++) {
		const Array q = queue[n];
		if (I(q[2]) == objid && F(q[0]) <= when) {
			legs.push_back(q);
		}
	}
	if (legs.is_empty()) {
		return _position(objid, when, {}, tracks);
	}
	Dictionary t2 = tracks.duplicate();
	for (int64_t n = 0; n < legs.size(); n++) {
		const Array q = legs[n];
		const Array origin = _position(objid, F(q[0]), {}, t2);
		Variant mv = q[3];
		if (bool(q[4])) {
			mv = kv({ { "to", kv({ { "xmp", origin[0] }, { "ymp", origin[1] }, { "dt", (int64_t)0 } }) } });
		}
		t2[objid] = kv({ { "start", F(q[0]) }, { "move", mv }, { "from", origin } });
	}
	return _position(objid, when, {}, t2);
}

void LabHardArenaMotion::schedule(double when, int64_t objid, const Variant &mv, bool hold) {
	seq += 1;
	Array row;
	row.push_back(when);
	row.push_back(seq);
	row.push_back(objid);
	row.push_back(mv);
	row.push_back(hold);
	int64_t i = queue.size();
	while (i > 0) {
		const Array prev = queue[i - 1];
		if (F(prev[0]) > when || (F(prev[0]) == when && I(prev[1]) > seq)) {
			i -= 1;
		} else {
			break;
		}
	}
	queue.insert(i, row);
}

void LabHardArenaMotion::cancel(int64_t objid) {
	Array keep;
	for (int64_t n = 0; n < queue.size(); n++) {
		const Array q = queue[n];
		if (I(q[2]) != objid) {
			keep.push_back(q);
		}
	}
	queue = keep;
}

bool LabHardArenaMotion::by_time(const Variant &a, const Variant &b) {
	const Array x = a;
	const Array y = b;
	return F(x[0]) < F(y[0]) || (F(x[0]) == F(y[0]) && I(x[1]) < I(y[1]));
}

void LabHardArenaMotion::retime(int64_t objid, double old_at, double new_at) {
	for (int64_t n = 0; n < queue.size(); n++) {
		Array q = queue[n];
		if (I(q[2]) == objid && std::fabs(F(q[0]) - old_at) < 1e-8) {
			q[0] = new_at;
		}
	}
	mb::sort_custom(queue, &LabHardArenaMotion::by_time);
}

Array LabHardArenaMotion::due(double now) {
	Array out;
	while (!queue.is_empty() && F(Array(queue[0])[0]) <= now + 1e-9) {
		const Array q = queue.pop_front();
		const int64_t objid = q[2];
		const Array origin = _position(objid, F(q[0]), {}, tracks);
		Variant mv = q[3];
		const bool hold = q[4];
		if (hold) {
			mv = kv({ { "to", kv({ { "xmp", roundi(F(origin[0])) }, { "ymp", roundi(F(origin[1])) }, { "dt", (int64_t)0 } }) } });
		}
		tracks[objid] = kv({ { "start", F(q[0]) }, { "move", mv }, { "from", origin } });
		Array pair;
		pair.push_back(objid);
		pair.push_back(hold ? Variant() : mv);
		out.push_back(pair);
	}
	return out;
}

void LabHardArenaMotion::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "templates", "boss_objid", "boss_position"), &LabHardArenaMotion::setup);
	ClassDB::bind_method(D_METHOD("position", "objid", "now", "visited", "tracks_in"), &LabHardArenaMotion::position, DEFVAL(Variant()),
			DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("projected_position", "objid", "when"), &LabHardArenaMotion::projected_position);
	ClassDB::bind_method(D_METHOD("schedule", "when", "objid", "mv", "hold"), &LabHardArenaMotion::schedule, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("cancel", "objid"), &LabHardArenaMotion::cancel);
	ClassDB::bind_method(D_METHOD("retime", "objid", "old_at", "new_at"), &LabHardArenaMotion::retime);
	ClassDB::bind_method(D_METHOD("due", "now"), &LabHardArenaMotion::due);
	MB_BIND(LabHardArenaMotion, ARRAY, boss_position)
	MB_BIND(LabHardArenaMotion, DICTIONARY, tracks)
	MB_BIND(LabHardArenaMotion, ARRAY, queue)
	MB_BIND(LabHardArenaMotion, INT, seq)
}

// ------------------------------------------------------------------ target

LabHardTargetLock::LabHardTargetLock() {
	interval = 10.0;
	override_chance = 0.1;
}

double LabHardTargetLock::dist(const Array &a, const Array &b) {
	return mb::vdist(F(a[0]), F(a[1]), F(b[0]), F(b[1]));
}

void LabHardTargetLock::add_damage(const Variant &who, double value, double at) {
	if (is_null(who) || value <= 0.0) {
		return;
	}
	const int64_t k = I(Dictionary(who)["key"]);
	if (!damage_events.is_empty()) {
		Array last = damage_events[damage_events.size() - 1];
		if (F(last[0]) == at && I(last[1]) == k) {
			last[2] = F(last[2]) + value;
			return;
		}
	}
	Array e;
	e.push_back(at);
	e.push_back(k);
	e.push_back(value);
	damage_events.push_back(e);
}

bool LabHardTargetLock::_closer(const Variant &a, const Variant &b) const {
	const Dictionary pa = a;
	const Dictionary pb = b;
	const double da = cmp_damage[I(pa["key"])];
	const double db = cmp_damage[I(pb["key"])];
	if (da != db) {
		return da > db;
	}
	return dist(pa["center"], cmp_origin) < dist(pb["center"], cmp_origin);
}

Variant LabHardTargetLock::select(const Array &players, const Array &origin, double now, double hand_reach, const Ref<RandomNumberGenerator> &rng) {
	Dictionary live;
	for (int64_t n = 0; n < players.size(); n++) {
		const Dictionary p = players[n];
		live[I(p["key"])] = p;
	}
	if (now < next_check && !is_null(key) && live.has(key)) {
		return live[key];
	}
	next_check = now + interval;
	while (!damage_events.is_empty() && F(Array(damage_events[0])[0]) < now - interval) {
		damage_events.pop_front();
	}
	Dictionary damage;
	for (int64_t n = 0; n < damage_events.size(); n++) {
		const Array e = damage_events[n];
		const int64_t who = I(e[1]);
		if (live.has(who)) {
			damage[who] = F(damage.get(who, 0.0)) + F(e[2]);
		}
	}
	Array contributors;
	for (int64_t n = 0; n < players.size(); n++) {
		const Dictionary p = players[n];
		if (F(damage.get(I(p["key"]), 0.0)) > 0.0) {
			contributors.push_back(p);
		}
	}
	const Array &pool = !contributors.is_empty() ? contributors : players;
	Variant target;
	double bd = mb::INF;
	for (int64_t n = 0; n < pool.size(); n++) {
		const Dictionary p = pool[n];
		const double d = dist(p["center"], origin);
		if (d < bd) {
			bd = d;
			target = p;
		}
	}
	Array close;
	for (int64_t n = 0; n < contributors.size(); n++) {
		const Dictionary p = contributors[n];
		if (dist(p["center"], origin) <= hand_reach) {
			close.push_back(p);
		}
	}
	if (!close.is_empty()) {
		cmp_damage = damage;
		cmp_origin = origin;
		mb::sort_custom(
				close, [](const Variant &a, const Variant &b, const void *self) { return static_cast<const LabHardTargetLock *>(self)->_closer(a, b); }, this);
		cmp_damage = Dictionary();
		cmp_origin = Array();
		target = close[0];
	}
	Array others;
	for (int64_t n = 0; n < players.size(); n++) {
		const Variant p = players[n];
		if (p != target && dist(Dictionary(p)["center"], origin) <= hand_reach) {
			others.push_back(p);
		}
	}
	if (!others.is_empty() && rng->randf() < override_chance) {
		target = others[rng->randi_range(0, int32_t(others.size() - 1))];
	}
	key = !is_null(target) ? Variant(I(Dictionary(target)["key"])) : Variant();
	return target;
}

void LabHardTargetLock::_bind_methods() {
	ClassDB::bind_static_method("LabHardTargetLock", D_METHOD("dist", "a", "b"), &LabHardTargetLock::dist);
	ClassDB::bind_method(D_METHOD("add_damage", "who", "value", "at"), &LabHardTargetLock::add_damage);
	ClassDB::bind_method(D_METHOD("select", "players", "origin", "now", "hand_reach", "rng"), &LabHardTargetLock::select);
	MB_BIND(LabHardTargetLock, FLOAT, interval)
	MB_BIND(LabHardTargetLock, FLOAT, override_chance)
	MB_BIND_VAR(LabHardTargetLock, key)
	MB_BIND(LabHardTargetLock, FLOAT, next_check)
	MB_BIND(LabHardTargetLock, ARRAY, damage_events)
}
