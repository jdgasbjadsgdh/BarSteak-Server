// DumbRoom's robots, shots and lifts (game/scripts/missions/dumb_common.gd)
// in native code: see mb_dumb_room.h. Each method is the script's of the
// same name, statement for statement; a row is the script's Dictionary, read
// and written with the script's keys and value types.

#include "mb_dumb_room.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/core/object.hpp>

#include <cmath>
#include <vector>

using namespace godot;

namespace dumbroom {

#include "mb_dumb_room_npc.inc"

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool B(const Variant &v) { return v.booleanize(); }

// a[i] = v and d[k] = v as statements (no vexing parse)
inline void put(Array a, int64_t i, const Variant &v) { a[i] = v; }
inline void put(Dictionary d, const Variant &k, const Variant &v) { d[k] = v; }
// a[i] of an Array held in a Variant
inline Variant at(const Variant &a, int64_t i) { return Array(a)[i]; }
inline Dictionary dict(const Variant &v) { return Dictionary(v); }

inline double deg_to_rad(double d) { return d * (Math::PI / 180.0); }
inline double rad_to_deg(double r) { return r * (180.0 / Math::PI); }
inline double fposmod(double x, double y) {
	double value = std::fmod(x, y);
	if ((value < 0 && y > 0) || (value > 0 && y < 0)) {
		value += y;
	}
	value += 0.0;
	return value;
}
inline int64_t roundi(double v) { return int64_t(std::round(v)); }

Dictionary d1(const char *k, const Variant &v) {
	Dictionary d;
	d[k] = v;
	return d;
}

// counts[k] += 1
void bump(Dictionary counts, const char *k) {
	counts[k] = counts.get(k, Variant()) .operator int64_t() + 1;
}

bool in(const Variant &v, std::initializer_list<const char *> list) {
	if (v.get_type() != Variant::STRING && v.get_type() != Variant::STRING_NAME) return false;
	const String s = v;
	for (const char *e : list) {
		if (s == e) return true;
	}
	return false;
}

// surfaces()' rows and the walls, as numbers
struct Rect5 {
	double x, y, w, h;
	int64_t t;
};

std::vector<Rect5> rects_of(const Array &rows) {
	std::vector<Rect5> out;
	out.reserve(size_t(rows.size()));
	for (int64_t n = 0; n < rows.size(); n++) {
		const Array r = rows[n];
		out.push_back({ F(r[0]), F(r[1]), F(r[2]), F(r[3]), r.size() > 4 ? I(r[4]) : 0 });
	}
	return out;
}

// sweep_entry on numbers
double sweep_entry_n(const double start[2], const double end[2], const double size[2], const Rect5 &rect) {
	double lo = 0.0;
	double hi = 1.0;
	const double origin[2] = { rect.x, rect.y };
	const double extent[2] = { rect.w, rect.h };
	for (int j = 0; j < 2; j++) {
		const double a = start[j];
		const double b = end[j];
		const double lower = origin[j] - size[j];
		const double upper = origin[j] + extent[j];
		const double delta = b - a;
		if (std::fabs(delta) < 1e-12) {
			if (a <= lower || a >= upper) return -1.0;
			continue;
		}
		const double near_t = (lower - a) / delta;
		const double far_t = (upper - a) / delta;
		lo = mb::maxf(lo, mb::minf(near_t, far_t));
		hi = mb::minf(hi, mb::maxf(near_t, far_t));
		if (lo > hi) return -1.0;
	}
	return lo >= 0.0 && lo <= 1.0 && hi >= 0.0 ? lo : -1.0;
}

// sweep_contact on numbers: false for none
bool sweep_contact_n(const double start[2], const double end[2], const double size[2], const Rect5 &rect, double &when, std::vector<int> &axes) {
	double near_t = -mb::INF;
	double far_t = mb::INF;
	axes.clear();
	const double origin[2] = { rect.x, rect.y };
	const double extent[2] = { rect.w, rect.h };
	for (int axis = 0; axis < 2; axis++) {
		const double a = start[axis];
		const double b = end[axis];
		const double lower = origin[axis] - size[axis];
		const double upper = origin[axis] + extent[axis];
		const double delta = b - a;
		if (std::fabs(delta) < 1e-12) {
			if (a <= lower || a >= upper) return false;
			continue;
		}
		const double t1 = (lower - a) / delta;
		const double t2 = (upper - a) / delta;
		const double entry = mb::minf(t1, t2);
		const double exit = mb::maxf(t1, t2);
		if (entry > near_t + 1e-9) {
			near_t = entry;
			axes.clear();
			axes.push_back(axis);
		} else if (std::fabs(entry - near_t) <= 1e-9) {
			axes.push_back(axis);
		}
		far_t = mb::minf(far_t, exit);
	}
	if (near_t > far_t || near_t < -1e-9 || near_t > 1.0 || far_t <= 0.0) return false;
	when = mb::maxf(0.0, near_t);
	return true;
}

} // namespace

// ------------------------------------------------------------------ pack

Dictionary Room::projectile_props(const String &key) {
	return Dictionary(archetypes.get(String("dumb.") + key, Dictionary())).duplicate(true);
}

Array Room::emit_points(const String &vid, int64_t slot, const Array &position, const Array &size, int64_t facing) {
	const Array table = animations.get(vid, Array());
	if (slot < 0 || slot >= table.size()) return Array();
	const double flip = facing == 180 ? -1.0 : 1.0;
	Array out;
	const Array points = dict(table[slot]).get("points", Array());
	for (int64_t n = 0; n < points.size(); n++) {
		const Dictionary point = points[n];
		Dictionary e;
		e["x"] = F(position[0]) + F(size[0]) / 2.0 + flip * F(point["x"]) * 256.0;
		e["y"] = F(position[1]) + F(size[1]) + F(point["y"]) * 256.0;
		e["angle"] = flip == 1.0 ? F(point["angle"]) : fposmod(540.0 - F(point["angle"]), 360.0);
		e["time"] = point["time"];
		out.push_back(e);
	}
	return out;
}

bool Room::pose(int64_t oid, int64_t p) {
	if (actors.has(oid)) {
		Dictionary row = actors[oid];
		if (I(row.get("pose", 0)) == p) return false;
		row["pose"] = p;
	}
	host->set_props(oid, d1("POSE", p));
	return true;
}

// Where an object is now: simulated rows from their row, the rest from the
// client object itself.
Array Room::position_of(int64_t objid) {
	if (!actors.has(objid)) return mb::pair(0.0, 0.0);
	const Dictionary row = actors[objid];
	if (in(row["kind"], { "npc", "projectile", "fx", "betty" })) {
		return mb::pair(F(at(row["pos"], 0)), F(at(row["pos"], 1)));
	}
	if (host->present()) {
		double x = 0.0, y = 0.0;
		if (host->object_place(objid, x, y)) return mb::pair(x, y);
	}
	return mb::pair(F(at(row["start"], 0)), F(at(row["start"], 1)));
}

// ------------------------------------------------------------------ players

Variant Room::nearest_player(const Array &origin) {
	Variant best;
	double bd = mb::INF;
	const double ox = F(origin[0]), oy = F(origin[1]);
	for (int64_t n = 0; n < players.size(); n++) {
		const Dictionary p = players[n];
		const Array c = p["center"];
		// Vector2(...).length(): real_t parts
		const double d = double(Vector2(real_t(F(c[0]) - ox), real_t(F(c[1]) - oy)).length());
		if (d < bd) {
			bd = d;
			best = p;
		}
	}
	return best;
}

// ------------------------------------------------------------------ actors

Dictionary Room::add_actor(int64_t objid, const Dictionary &props, double at_s, const String &kind, const Variant &hp, const Variant &ai,
		const Array &vel, const Array &accel) {
	const double x = F(props.get("xmp", 0));
	const double y = F(props.get("ymp", 0));
	Dictionary row;
	row["objid"] = objid;
	row["props"] = props.duplicate(true);
	row["kind"] = kind;
	row["start"] = mb::pair(x, y);
	row["epoch"] = at_s;
	const Variant move = props.get("move", Variant());
	row["move"] = move.get_type() == Variant::DICTIONARY ? Dictionary(move).duplicate(true) : Dictionary();
	row["hp"] = hp;
	row["ai"] = ai;
	row["vid"] = String(props.get("vid", ""));
	row["npc"] = kind == "npc";
	row["pos"] = mb::pair(x, y);
	row["vel"] = mb::pair(F(vel[0]), F(vel[1]));
	row["accel"] = mb::pair(F(accel[0]), F(accel[1]));
	row["sent"] = mb::pair(x, y);
	row["sent_at"] = at_s;
	row["send_at"] = at_s;
	row["expire"] = Variant();
	row["facing"] = I(props.get("facing", 0));
	row["pose"] = I(props.get("pose", 0));
	actors[objid] = row;
	return row;
}

void Room::sync_actor(Dictionary row, double at_s) {
	if (at_s < F(row["send_at"])) return;
	const Array pos = row["pos"];
	const Array sent = row["sent"];
	if (std::fabs(F(pos[0]) - F(sent[0])) < 256.0 && std::fabs(F(pos[1]) - F(sent[1])) < 256.0) return;
	const int64_t dt_ms = mb::maxi(1, roundi((at_s - F(row["sent_at"])) * 1000.0));
	host->move_to_mp(I(row["objid"]), std::round(F(pos[0])), std::round(F(pos[1])), dt_ms);
	row["sent"] = pos.duplicate();
	row["sent_at"] = at_s;
	row["send_at"] = at_s + (row["kind"] == Variant("projectile") ? 0.05 : 0.08);
}

void Room::retire(int64_t objid, int64_t reason, double at_s, bool native) {
	if (!actors.has(objid) || retired.has(objid)) return;
	const Dictionary row = actors[objid];
	retired[objid] = true;
	const String vid = String(dict(row["props"]).get("vid", ""));
	if (vid == "dumb.drone" && reason >= 1 && reason <= 5) drone_burst(row, at_s);
	if ((vid == "dumb.munitions" || vid == "dumb.tankmunitions") && reason >= 1 && reason <= 6) munitions_burst(row, at_s);
	const String row_vid = String(row["vid"]);
	const String effect = row_vid == "dumb.missile" ? String("missilex") : (row_vid == "dumb.rocketbullet" ? String("rocketbulletx") : String());
	if (!effect.is_empty() && (reason == 2 || reason == 4 || reason == 5 || reason == 6)) projectile_explosion(effect, row, at_s);
	if (row["kind"] == Variant("npc")) npc_died(objid, row, at_s, reason);
	if (!native && host->present()) host->destroy(objid, reason);
	actors.erase(objid);
	const Variant parent = drone_parents.get(objid, Variant());
	drone_parents.erase(objid);
	if (parent.get_type() != Variant::NIL && drone_children.has(parent)) {
		Dictionary(drone_children[parent]).erase(objid);
	}
}

void Room::npc_died(int64_t objid, const Dictionary &row, double at_s, int64_t reason) {
	if (reason == DESTROY_HITPOINTS && host->present()) {
		const Array pos = position_of(objid);
		const Dictionary p = row["props"];
		host->drop_supply(map_id, Vector2(real_t((F(pos[0]) + F(p.get("wmp", 0)) / 2.0) / 256.0), real_t((F(pos[1]) + F(p.get("hmp", 0)) / 2.0) / 256.0)));
	}
	host->npc_died(objid);
}

// The lobbed shell splits into 8 shrapnel.
void Room::munitions_burst(const Dictionary &row, double at_s) {
	const Dictionary templ = dict(NPC["PROJECTILES"])["munitionshrapnel"];
	const Array origin = row.get("split_origin", row["sent"]);
	const double x = std::round(F(origin[0]) / 256.0) * 256.0;
	const double y = std::round(F(origin[1]) / 256.0) * 256.0;
	for (int64_t index = 0; index < 8; index++) {
		const double angle = deg_to_rad(double(index) * 45.0);
		const Variant child = spawn_shot("munitionshrapnel", 0, at_s, mb::pair(x, y),
				mb::pair(mb::cos(angle) * F(templ["speed"]), mb::sin(angle) * F(templ["speed"])));
		if (index == 0 && child.get_type() != Variant::NIL) host->sound(I(child), "dumb.shrapnelgen");
	}
	bump(counts, "splits");
}

// Death: 10 shrapnel inside a 36 degree fan, not a ring.
void Room::drone_burst(const Dictionary &row, double at_s) {
	const Dictionary templ = dict(NPC["PROJECTILES"])["droneshrapnel"];
	const Dictionary p = row["props"];
	const double cx = F(at(row["pos"], 0)) + F(p.get("wmp", 0)) / 2.0;
	const double cy = F(at(row["pos"], 1)) + F(p.get("hmp", 0)) / 2.0;
	const int64_t n = mb::maxi(2, I(NPC["DRONE_FAN_COUNT"]));
	const double center = I(row.get("facing", 0)) == 180 ? Math::PI : 0.0;
	const double spread = deg_to_rad(F(NPC["DRONE_FAN_DEGREES"]));
	for (int64_t index = 0; index < n; index++) {
		const double angle = center + (double(index) / double(n - 1) - 0.5) * spread;
		spawn_shot("droneshrapnel", 0, at_s, mb::pair(cx - F(templ["wmp"]) / 2.0, cy - F(templ["hmp"]) / 2.0),
				mb::pair(mb::cos(angle) * F(templ["speed"]), mb::sin(angle) * F(templ["speed"])));
	}
	bump(counts, "splits");
}

void Room::projectile_explosion(const String &key, const Dictionary &parent, double at_s) {
	Dictionary props = projectile_props(key);
	if (props.is_empty()) return;
	const Dictionary p = parent["props"];
	props["xmp"] = roundi(F(at(parent["pos"], 0)) + (F(p["wmp"]) - F(props["wmp"])) / 2.0);
	props["ymp"] = roundi(F(at(parent["pos"], 1)) + (F(p["hmp"]) - F(props["hmp"])) / 2.0);
	next_id += 1;
	Dictionary row = add_actor(next_id, props, at_s, "fx");
	row["expire"] = at_s + F(props.get("lifetime", 500)) / 1000.0;
	host->create(next_id, props);
}

// A heavy rocket goes on the client's own velocity law.
void Room::native_velocity(int64_t objid, double at_s) {
	Dictionary row = actors[objid];
	const double cap = F(row.get("max_speed", 195312.5)) / 3.90625;
	const Array vel = row["vel"];
	const Array accel = row["accel"];
	Dictionary velocity;
	velocity["xvel"] = roundi(F(vel[0]) / 3.90625);
	velocity["yvel"] = roundi(F(vel[1]) / 3.90625);
	velocity["xaccel"] = roundi(F(accel[0]) / 3906.25);
	velocity["yaccel"] = roundi(F(accel[1]) / 3906.25);
	velocity["minxvel"] = -roundi(cap);
	velocity["maxxvel"] = roundi(cap);
	row["native_velocity"] = true;
	host->set_props(objid, d1("MOVE", d1("vel", velocity)));
}

int64_t Room::drone_child_count(int64_t parent) {
	return Dictionary(drone_children.get(parent, Dictionary())).size();
}

Variant Room::spawn_shot(const String &key, int64_t creator, double at_s, const Variant &position, Variant vel, const Variant &accel,
		const Variant &lifetime_ms, const Variant &target, const Variant &facing) {
	const Variant producer = actors.get(creator, Variant());
	const bool has_producer = producer.get_type() != Variant::NIL;
	if (key == "drone" && has_producer &&
			drone_child_count(creator) >= I(dict(dict(NPC["SPECIES"])["sniper"])["max_pets"])) {
		bump(counts, "cap_skips");
		return Variant();
	}
	const Dictionary templ = dict(NPC["PROJECTILES"])[key];
	Dictionary props = projectile_props(key);
	const bool has_position = position.get_type() != Variant::NIL;
	Dictionary merged;
	merged["xmp"] = has_position ? F(at(position, 0)) : 0.0;
	merged["ymp"] = has_position ? F(at(position, 1)) : 0.0;
	merged["wmp"] = templ["wmp"];
	merged["hmp"] = templ["hmp"];
	merged["z"] = int64_t(9);
	merged["blocktype"] = templ["blocktype"];
	merged["ownertype"] = int64_t(2);
	merged["damage"] = templ["damage"];
	merged["removetype"] = I(props.get("removetype", 3));
	merged["vid"] = templ["vid"];
	props.merge(merged, true);
	props["z"] = I(templ.get("z", props.get("z", 9)));
	if (key == "munitions" && has_producer && String(dict(producer)["vid"]) == "dumb.launcher") {
		Dictionary big;
		big["wmp"] = int64_t(8192);
		big["hmp"] = int64_t(8192);
		big["z"] = int64_t(10);
		props.merge(big, true);
	}
	if (B(templ.get("rotate", false))) props["rotate"] = true;
	if (templ.has("trail")) props["movetrail"] = templ["trail"];
	if (templ.has("armor_pierce")) props["armorpierce"] = templ["armor_pierce"];
	const Variant life = lifetime_ms.get_type() == Variant::NIL ? templ.get("lifetime_ms", Variant()) : lifetime_ms;
	const bool has_life = life.get_type() != Variant::NIL;
	if (has_life) props["lifetime"] = I(life);
	if (target.get_type() != Variant::NIL && has_position) {
		const double dx = F(at(target, 0)) - F(at(position, 0));
		const double dy = F(at(target, 1)) - F(at(position, 1));
		double length = std::sqrt(dx * dx + dy * dy);
		if (length == 0.0) length = 1.0;
		vel = mb::pair(dx / length * F(templ["speed"]), dy / length * F(templ["speed"]));
	}
	next_id += 1;
	const int64_t objid = next_id;
	const bool has_vel = vel.get_type() != Variant::NIL;
	const Array v = has_vel ? Array(vel) : mb::pair(0.0, F(templ["speed"]));
	Dictionary row = add_actor(objid, props, at_s, "projectile", templ.get("hp", Variant()), Variant(), v,
			accel.get_type() != Variant::NIL ? Array(accel) : mb::pair(0.0, 0.0));
	if (key == "drone") {
		Dictionary ai;
		ai["species"] = "drone";
		ai["parent"] = creator;
		ai["next_shot_at"] = mb::INF;
		Dictionary changes;
		changes["kind"] = "npc";
		changes["npc"] = true;
		changes["hp"] = I(props.get("hitpoints", 300));
		changes["ai"] = ai;
		row.merge(changes, true);
		if (has_producer) {
			if (!drone_children.has(creator)) drone_children[creator] = Dictionary();
			put(dict(drone_children[creator]), objid, true);
			drone_parents[objid] = creator;
		}
	}
	if (has_life) row["expire"] = at_s + F(life) / 1000.0;
	host->create(objid, props);
	Variant p = dict(NPC["PROJECTILE_POSE"]).get(key, Variant());
	if (key == "munitionshrapnel" && has_vel) p = std::fabs(F(v[1])) < 1.0 ? 2 : 3;
	if (p.get_type() != Variant::NIL) pose(objid, I(p));
	if (facing.get_type() != Variant::NIL) {
		row["facing"] = I(facing);
		host->set_props(objid, d1("FACING", I(facing)));
	}
	if (has_vel && (B(templ.get("rotate", false)) || key == "laserbullet" || key == "drone")) {
		host->set_props(objid, d1("FACING", roundi(fposmod(rad_to_deg(std::atan2(F(v[1]), F(v[0]))), 360.0))));
	}
	bump(counts, "shots");
	const Dictionary sounds = NPC["PROJECTILE_SOUNDS"];
	if (sounds.has(key)) host->sound(objid, String(sounds[key]));
	return objid;
}

// ------------------------------------------------------------------ steps

void Room::step_dynamics(double start, double end) {
	step_npcs(start, end);
	step_projectiles(start, end);
}

void Room::step_npcs(double start, double end) {
	const Array ids = actors.keys();
	for (int64_t n = 0; n < ids.size(); n++) {
		const Variant objid = ids[n];
		if (!actors.has(objid)) continue;
		Dictionary row = actors[objid];
		if (row["kind"] != Variant("npc") || retired.has(objid)) continue;
		if (F(row["epoch"]) > end) continue;
		if (row["expire"].get_type() != Variant::NIL && end >= F(row["expire"])) {
			retire(I(objid), DESTROY_LIFETIME, end);
			continue;
		}
		npc_tick(row, mb::maxf(0.0, end - mb::maxf(start, F(row["epoch"]))), end);
		if (actors.has(objid)) sync_actor(row, end);
	}
}

void Room::step_projectiles(double start, double end) {
	const std::vector<Rect5> wall_rects = rects_of(walls);
	const Array ids = actors.keys();
	for (int64_t n = 0; n < ids.size(); n++) {
		const Variant objid = ids[n];
		if (!actors.has(objid)) continue;
		Dictionary row = actors[objid];
		if (F(row["epoch"]) > end) continue;
		if (row["kind"] == Variant("fx")) {
			if (row["expire"].get_type() != Variant::NIL && end >= F(row["expire"])) retire(I(objid), DESTROY_LIFETIME, end);
			continue;
		}
		if (row["kind"] != Variant("projectile") || retired.has(objid)) continue;
		const double dt = mb::maxf(0.0, end - mb::maxf(start, F(row["epoch"])));
		if (row["vid"] == Variant("dumb.boundingproj")) {
			step_bounding(row, dt, end);
			continue;
		}
		if (String(dict(row["props"]).get("vid", "")) == "dumb.munitions" && B(row.get("bounce", false))) {
			step_munitions(row, dt, end);
			continue;
		}
		const Array vel0 = row["vel"];
		const Array accel0 = row["accel"];
		const double vx = F(vel0[0]);
		const double vy = F(vel0[1]);
		const double ax = F(accel0[0]);
		const double ay = F(accel0[1]);
		double nx, ny;
		const Variant missile = row.get("missile_motion", Variant());
		const double px = F(at(row["pos"], 0)), py = F(at(row["pos"], 1));
		if (missile.get_type() != Variant::NIL) {
			const Dictionary mm = missile;
			double speed = std::sqrt(vx * vx + vy * vy);
			double angle = std::atan2(vy, vx);
			const double midpoint = angle + F(mm["turn_rate"]) * dt / 2.0;
			const double travel = (speed + F(mm["thrust"]) * dt / 2.0) * dt;
			nx = px + mb::cos(midpoint) * travel;
			ny = py + mb::sin(midpoint) * travel;
			angle += F(mm["turn_rate"]) * dt;
			speed += F(mm["thrust"]) * dt;
			row["vel"] = mb::pair(mb::cos(angle) * speed, mb::sin(angle) * speed);
			const int64_t facing = roundi(fposmod(rad_to_deg(angle), 360.0)) % 360;
			if (facing != I(row["facing"])) {
				row["facing"] = facing;
				host->set_props(I(objid), d1("FACING", facing));
			}
			const Array nv = row["vel"];
			pose(I(objid), std::fabs(F(nv[0])) >= std::fabs(F(nv[1])) ? 2 : 3);
		} else {
			const Variant cap = row.get("max_speed", Variant());
			double accelerating = dt;
			if (cap.get_type() != Variant::NIL) {
				const double speed2 = std::sqrt(vx * vx + vy * vy);
				const double acc = std::sqrt(ax * ax + ay * ay);
				accelerating = acc > 0.0 ? mb::minf(dt, mb::maxf(0.0, (F(cap) - speed2) / acc)) : 0.0;
			}
			nx = px + vx * dt + ax * accelerating * (dt - accelerating / 2.0);
			ny = py + vy * dt + ay * accelerating * (dt - accelerating / 2.0);
			row["vel"] = mb::pair(vx + ax * accelerating, vy + ay * accelerating);
		}
		const Dictionary props = row["props"];
		const double size[2] = { F(props["wmp"]), F(props["hmp"]) };
		double first = mb::INF;
		const double from[2] = { px, py };
		const double to[2] = { nx, ny };
		for (const Rect5 &wall : wall_rects) {
			const double t = sweep_entry_n(from, to, size, wall);
			if (t >= 0.0) first = mb::minf(first, t);
		}
		const bool hit = first < mb::INF;
		if (hit) {
			const double fraction = mb::maxf(0.0, first - 1e-6);
			nx = px + (nx - px) * fraction;
			ny = py + (ny - py) * fraction;
		}
		row["pos"] = mb::pair(nx, ny);
		const bool expire = row["expire"].get_type() != Variant::NIL && end >= F(row["expire"]);
		const bool is_blocked = hit || outside(nx, ny, props) || blocked(nx, ny, props);
		if (expire || is_blocked) {
			if (is_blocked) row["split_origin"] = Array(row["sent"]).duplicate();
			row["send_at"] = 0.0;
			sync_actor(row, end);
			if (expire) {
				bump(counts, "lifetime");
				retire(I(objid), DESTROY_LIFETIME, end);
			} else {
				bump(counts, "wall_hits");
				retire(I(objid), 5, end);
			}
			continue;
		}
		if (!B(row.get("native_velocity", false))) sync_actor(row, end);
	}
}

// Light's constant diagonal shot reflects on solid terrain.
void Room::step_bounding(Dictionary row, double dt, double end) {
	double remaining = dt;
	const Dictionary props = row["props"];
	const double size[2] = { F(props["wmp"]), F(props["hmp"]) };
	std::vector<Rect5> geometry;
	for (const Rect5 &s : rects_of(surfaces())) {
		if (s.t == 1) geometry.push_back(s);
	}
	std::vector<int> axes_of;
	for (int i = 0; i < 8; i++) {
		const Array start = row["pos"];
		const Array vel = row["vel"];
		const double from[2] = { F(start[0]), F(start[1]) };
		const double to[2] = { from[0] + F(vel[0]) * remaining, from[1] + F(vel[1]) * remaining };
		struct Contact {
			double when;
			std::vector<int> axes;
		};
		std::vector<Contact> contacts;
		for (const Rect5 &wall : geometry) {
			double when = 0.0;
			if (sweep_contact_n(from, to, size, wall, when, axes_of)) contacts.push_back({ when, axes_of });
		}
		if (contacts.empty()) {
			row["pos"] = mb::pair(to[0], to[1]);
			break;
		}
		double fraction = mb::INF;
		for (const Contact &c : contacts) fraction = mb::minf(fraction, c.when);
		// axes = {} in first-seen order
		std::vector<int> axes;
		for (const Contact &c : contacts) {
			if (std::fabs(c.when - fraction) < 1e-8) {
				for (int axis : c.axes) {
					bool seen = false;
					for (int a : axes) seen = seen || a == axis;
					if (!seen) axes.push_back(axis);
				}
			}
		}
		Array pos = mb::pair(from[0] + (to[0] - from[0]) * fraction, from[1] + (to[1] - from[1]) * fraction);
		row["pos"] = pos;
		Array v = row["vel"];
		for (int axis : axes) {
			v[axis] = -F(v[axis]);
			pos[axis] = F(pos[axis]) + (F(v[axis]) >= 0.0 ? 1e-4 : -1e-4);
		}
		remaining *= 1.0 - fraction;
		if (remaining < 1e-9) break;
	}
	sync_actor(row, end);
	if (row["expire"].get_type() != Variant::NIL && end >= F(row["expire"])) {
		bump(counts, "lifetime");
		retire(I(row["objid"]), DESTROY_LIFETIME, end);
	}
}

double Room::munitions_floor(const Dictionary &row, double nx, double ny) {
	if (floor_rule != FLOOR_WALLS) return 262144.0;
	// DumbMidMission.munitions_floor
	const double x = F(at(row["pos"], 0));
	const double y = F(at(row["pos"], 1));
	const Dictionary props = row["props"];
	const double w = F(props["wmp"]);
	const double h = F(props["hmp"]);
	double best = mb::INF;
	for (const Rect5 &s : rects_of(walls)) {
		if (mb::maxf(x, nx) + w > s.x && mb::minf(x, nx) < s.x + s.w && s.y >= y + h - 256.0) best = mb::minf(best, s.y);
	}
	return best < mb::INF ? best : 155648.0;
}

void Room::step_munitions(Dictionary row, double dt, double end) {
	const double x = F(at(row["pos"], 0));
	const double y = F(at(row["pos"], 1));
	double vx = F(at(row["vel"], 0));
	const double vy = F(at(row["vel"], 1));
	const Dictionary props = row["props"];
	const double w = F(props.get("wmp", 8192));
	const double h = F(props.get("hmp", 8192));
	const double gravity = MUNITIONS_GRAVITY;
	const double accelerating = mb::minf(dt, mb::maxf(0.0, (MUNITIONS_TERMINAL - vy) / gravity));
	double nx = x + vx * dt;
	double ny = y + vy * dt + gravity * accelerating * (dt - accelerating / 2.0);
	double next_vy = mb::minf(MUNITIONS_TERMINAL, vy + gravity * dt);
	const double floor_y = munitions_floor(row, nx, ny);
	if (next_vy > 0.0 && ny + h >= floor_y) {
		const double gap = mb::maxf(0.0, floor_y - h - y);
		double contact = gap > 0.0 ? (std::sqrt(vy * vy + 2.0 * gravity * gap) - vy) / gravity : 0.0;
		if (contact > accelerating) {
			const double covered = vy * accelerating + 0.5 * gravity * accelerating * accelerating;
			contact = accelerating + mb::maxf(0.0, gap - covered) / MUNITIONS_TERMINAL;
		}
		const double remaining = mb::maxf(0.0, dt - mb::minf(dt, contact));
		const Array rebound = NPC["MUNITIONS_REBOUND_SPEED"];
		const double impulse = rng->randf_range(F(rebound[0]), F(rebound[1]));
		row["rebound_count"] = I(row.get("rebound_count", 0)) + 1;
		ny = floor_y - h - impulse * remaining + 0.5 * gravity * remaining * remaining;
		next_vy = -impulse + gravity * remaining;
		if (!B(row.get("side_push", false))) {
			row["side_push"] = true;
			vx = MUNITIONS_SIDE_SPEED * (rng->randi_range(0, 1) == 0 ? -1.0 : 1.0);
		}
	}
	for (const Rect5 &s : rects_of(walls)) {
		if (ny + h <= s.y || ny >= s.y + s.h) continue;
		if (vx > 0.0 && x + w <= s.x && nx + w > s.x) {
			nx = s.x - w;
			vx = 0.0;
		} else if (vx < 0.0 && x >= s.x + s.w && nx < s.x + s.w) {
			nx = s.x + s.w;
			vx = 0.0;
		}
	}
	row["vel"] = mb::pair(vx, next_vy);
	row["pos"] = mb::pair(nx, ny);
	sync_actor(row, end);
	if (row["expire"].get_type() != Variant::NIL && end >= F(row["expire"])) {
		bump(counts, "lifetime");
		retire(I(row["objid"]), DESTROY_LIFETIME, end);
	}
}

bool Room::outside(double x, double y, const Dictionary &props) {
	return x < F(bounds[0]) || y < F(bounds[1]) || x + F(props.get("wmp", 0)) > F(bounds[2]) || y + F(props.get("hmp", 0)) > F(bounds[3]);
}

bool Room::blocked(double x, double y, const Dictionary &props) {
	const double w = F(props.get("wmp", 0));
	const double h = F(props.get("hmp", 0));
	for (int64_t n = 0; n < walls.size(); n++) {
		const Array s = walls[n];
		const double sx = F(s[0]), sy = F(s[1]), sw = F(s[2]), sh = F(s[3]);
		if (x < sx + sw && x + w > sx && y < sy + sh && y + h > sy) return true;
	}
	return false;
}

// ------------------------------------------------------------------ physics

double Room::sweep_entry(const Array &start, const Array &end, const Array &size, const Array &rect) {
	const double a[2] = { F(start[0]), F(start[1]) };
	const double b[2] = { F(end[0]), F(end[1]) };
	const double s[2] = { F(size[0]), F(size[1]) };
	return sweep_entry_n(a, b, s, { F(rect[0]), F(rect[1]), F(rect[2]), F(rect[3]), 0 });
}

Variant Room::sweep_contact(const Array &start, const Array &end, const Array &size, const Array &rect) {
	const double a[2] = { F(start[0]), F(start[1]) };
	const double b[2] = { F(end[0]), F(end[1]) };
	const double s[2] = { F(size[0]), F(size[1]) };
	double when = 0.0;
	std::vector<int> axes;
	if (!sweep_contact_n(a, b, s, { F(rect[0]), F(rect[1]), F(rect[2]), F(rect[3]), 0 }, when, axes)) return Variant();
	Array list;
	for (int axis : axes) list.push_back(int64_t(axis));
	Array out;
	out.push_back(when);
	out.push_back(list);
	return out;
}

// Collision terrain now: (x, y, w, h, terraintype), moving pieces where they are.
Array Room::surfaces() {
	Array out;
	const Array rows = actors.values();
	for (int64_t n = 0; n < rows.size(); n++) {
		const Dictionary row = rows[n];
		const Dictionary props = row["props"];
		const int64_t t = I(props.get("terraintype", 0));
		if (t == 1 || t == 2) {
			const Array pos = position_of(I(row["objid"]));
			Array s;
			s.push_back(pos[0]);
			s.push_back(pos[1]);
			s.push_back(F(props.get("wmp", 0)));
			s.push_back(F(props.get("hmp", 0)));
			s.push_back(t);
			out.push_back(s);
		}
	}
	return out;
}

// ------------------------------------------------------------------ npcs

void Room::face(Dictionary row, double dx) {
	const int64_t facing = dx >= 0.0 ? 0 : 180;
	if (I(row["facing"]) != facing) {
		row["facing"] = facing;
		host->set_props(I(row["objid"]), d1("FACING", facing));
	}
}

// Walls stop horizontal travel; ledges support only downward travel.
Array Room::ground_step(Dictionary row, double dt, double vx) {
	const double x = F(at(row["pos"], 0));
	const double y = F(at(row["pos"], 1));
	const Dictionary props = row["props"];
	const double w = F(props["wmp"]);
	const double h = F(props["hmp"]);
	double nx = x + vx * dt;
	const std::vector<Rect5> geometry = rects_of(surfaces());
	for (const Rect5 &s : geometry) {
		if (s.t != 1 || y + h <= s.y || y >= s.y + s.h) continue;
		if (vx > 0.0 && x + w <= s.x && nx + w > s.x) nx = mb::minf(nx, s.x - w);
		if (vx < 0.0 && x >= s.x + s.w && nx < s.x + s.w) nx = mb::maxf(nx, s.x + s.w);
	}
	const Array vel = row["vel"];
	double vy = F(vel[1]);
	const double g = F(NPC["NPC_GRAVITY"]);
	double ny = y + vy * dt + 0.5 * g * dt * dt;
	vy += g * dt;
	bool supported = false;
	for (const Rect5 &s2 : geometry) {
		if (nx + w <= s2.x || nx >= s2.x + s2.w) continue;
		if (s2.t == 1 && F(vel[1]) < 0.0 && y >= s2.y + s2.h && ny < s2.y + s2.h) {
			ny = s2.y + s2.h;
			vy = 0.0;
		}
		if (y + h <= s2.y + 1.0 && ny + h >= s2.y && vy >= 0.0) {
			ny = mb::minf(ny, s2.y - h);
			vy = 0.0;
			supported = true;
		}
	}
	row["pos"] = mb::pair(nx, ny);
	put(vel, 1, vy);
	Array out;
	out.push_back(supported);
	out.push_back(std::fabs(nx - (x + vx * dt)) > 1.0);
	return out;
}

bool Room::fly_step(Dictionary row, double dt, double vx, double vy) {
	const double x = F(at(row["pos"], 0));
	const double y = F(at(row["pos"], 1));
	const Dictionary props = row["props"];
	const double w = F(props["wmp"]);
	const double h = F(props["hmp"]);
	double nx = x + vx * dt;
	const double ny = y + vy * dt;
	bool hit = false;
	for (const Rect5 &s : rects_of(surfaces())) {
		if (s.t != 1) continue;
		if (ny + h <= s.y || ny >= s.y + s.h) continue;
		if (vx > 0.0 && x + w <= s.x && nx + w > s.x) {
			nx = mb::minf(nx, s.x - w);
			hit = true;
		} else if (vx < 0.0 && x >= s.x + s.w && nx < s.x + s.w) {
			nx = mb::maxf(nx, s.x + s.w);
			hit = true;
		}
	}
	row["pos"] = mb::pair(nx, mb::maxf(npc_ceiling, mb::minf(ny, 262144.0 - h)));
	return hit;
}

Array Room::muzzle(const Dictionary &row, const String &key, int64_t direction) {
	const double x = F(at(row["pos"], 0));
	const double y = F(at(row["pos"], 1));
	const Dictionary props = row["props"];
	const double w = F(props["wmp"]);
	const double h = F(props["hmp"]);
	const String species = dict(row["ai"])["species"];
	const Dictionary projectiles = NPC["PROJECTILES"];
	if (species == "heavy") {
		const Dictionary anim_points = NPC["HEAVY_ANIM_POINTS"];
		if (anim_points.has(key)) {
			const Array point = anim_points[key];
			const Dictionary shot = projectiles[key];
			const double cx = x + w / 2.0 + double(direction) * F(point[0]) * 256.0;
			const double cy = y + h + F(point[1]) * 256.0;
			return mb::pair(cx - F(shot["wmp"]) / 2.0, cy - F(shot["hmp"]) / 2.0);
		}
		const Array fm = dict(NPC["HEAVY_MUZZLE_MP"])[key];
		const double shotw = F(dict(projectiles[key])["wmp"]);
		return mb::pair(direction < 0 ? x - F(fm[0]) : x + w + F(fm[0]) - shotw, y + F(fm[1]));
	}
	if (species == "sniper") return mb::pair(x + (direction < 0 ? 1280.0 : 3840.0), y - 8960.0);
	if (species == "trooper") return mb::pair(x + (direction < 0 ? -3072.0 : 14336.0), y + 6400.0);
	const int64_t slot = (key == "bullet" || key == "boundingproj") ? 1 : (species == "erocketeer" ? 5 : 3);
	if (species == "light" || species == "rocketeer" || species == "erocketeer") {
		const Array points = emit_points(String(row["vid"]), slot, mb::pair(x, y), mb::pair(w, h), direction < 0 ? 180 : 0);
		if (!points.is_empty()) {
			const Dictionary shot2 = projectiles[key];
			const Dictionary p0 = points[0];
			return mb::pair(F(p0["x"]) - F(shot2["wmp"]) / 2.0, F(p0["y"]) - F(shot2["hmp"]) / 2.0);
		}
	}
	return mb::pair(direction < 0 ? x - 4096.0 : x + w - 2560.0, y + h * 0.3);
}

void Room::fire(Dictionary row, const String &key, double at_s, int64_t direction) {
	const Dictionary props = row["props"];
	const Variant pv = nearest_player(mb::pair(F(at(row["pos"], 0)) + F(props["wmp"]) / 2.0, F(at(row["pos"], 1)) + F(props["hmp"]) / 2.0));
	if (pv.get_type() == Variant::NIL) return;
	const Dictionary p = pv;
	const Dictionary ai = row["ai"];
	const Dictionary main_actions = NPC["HEAVY_MAIN_ACTIONS"];
	if (direction == 0) {
		if (main_actions.has(key) && ai["species"] == Variant("heavy")) direction = I(ai.get("action_dir", 0));
		if (direction == 0) direction = I(row["facing"]) == 180 ? -1 : 1;
	}
	const Array origin = muzzle(row, key, direction);
	const Array target = mb::pair(F(p["xmp"]) + F(p["wmp"]) / 2.0, F(p["ymp"]) + F(p["hmp"]) / 2.0);
	const int64_t oid = I(row["objid"]);
	if (key == "bullet" && ai["species"] == Variant("trooper")) {
		const double speed = F(dict(dict(NPC["PROJECTILES"])["bullet"])["speed"]);
		spawn_shot(key, oid, at_s, origin, mb::pair(double(direction) * speed, 0.0), Variant(), Variant(), Variant(),
				direction < 0 ? Variant(int64_t(180)) : Variant());
		return;
	}
	if (main_actions.has(key)) {
		const Dictionary action = main_actions[key];
		const Variant shot = spawn_shot(key, oid, at_s, origin, mb::pair(double(direction) * F(action["initial_speed"]), 0.0),
				mb::pair(double(direction) * F(action["accel"]), 0.0), Variant(), Variant(), direction < 0 ? int64_t(180) : int64_t(0));
		if (shot.get_type() != Variant::NIL) {
			put(dict(actors[shot]), "max_speed", F(action["max_speed"]));
			native_velocity(I(shot), at_s);
		}
	} else if (key == "munitions") {
		spawn_shot(key, oid, at_s, origin, mb::pair(double(direction) * 59000.0, 28000.0), mb::pair(0.0, F(NPC["NPC_GRAVITY"])));
	} else if (key == "missile") {
		Variant base = ai.get("fire_angle", Variant());
		if (base.get_type() == Variant::NIL) base = std::atan2(F(target[1]) - F(origin[1]), F(target[0]) - F(origin[0]));
		const double ux = mb::cos(F(base));
		const double uy = mb::sin(F(base));
		const Dictionary flight = dict(NPC["MISSILE_FLIGHT"])[ai["species"]];
		const Variant shot2 = spawn_shot(key, oid, at_s, origin, mb::pair(ux * F(flight["initial_speed"]), uy * F(flight["initial_speed"])),
				mb::pair(ux * F(flight["acceleration"]), uy * F(flight["acceleration"])));
		if (shot2.get_type() != Variant::NIL) {
			Dictionary motion;
			motion["thrust"] = F(flight["acceleration"]);
			motion["turn_rate"] = deg_to_rad(triangular(-F(flight["turn_degrees"]), F(flight["turn_degrees"]), 0.0));
			put(dict(actors[shot2]), "missile_motion", motion);
		}
	} else if (key == "drone") {
		spawn_shot(key, oid, at_s, origin, Variant(), Variant(), Variant(), target);
	} else if (key == "boundingproj") {
		spawn_shot(key, oid, at_s, origin, mb::pair(double(direction) * 78000.0, 78000.0));
	} else {
		spawn_shot(key, oid, at_s, origin, Variant(), Variant(), Variant(), target);
	}
}

// Python's random.triangular(low, high, mode).
double Room::triangular(double low, double high, double mode) {
	double u = rng->randf();
	double c = high != low ? (mode - low) / (high - low) : 0.5;
	if (u > c) {
		u = 1.0 - u;
		c = 1.0 - c;
		const double t = low;
		low = high;
		high = t;
	}
	return low + (high - low) * std::sqrt(u * c);
}

void Room::announce(Dictionary row, const Variant &key, int64_t anim, const Variant &emit, double at_s, double duration) {
	Dictionary ai = row["ai"];
	if (ai["species"] == Variant("heavy")) {
		pose(I(row["objid"]), 4);
		ai["action_dir"] = I(row["facing"]) == 180 ? -1 : 1;
	}
	host->anim(I(row["objid"]), anim, roundi(duration * 1000.0));
	ai["action_until"] = at_s + duration;
	ai["pending_key"] = key;
	ai["pending_at"] = emit.get_type() != Variant::NIL ? Variant(at_s + F(emit)) : Variant();
}

// Starting aggro and keeping an engaged target are separate decisions.
bool Room::acquire_target(Dictionary row, const Dictionary &player, const Dictionary &spec, double at_s) {
	Dictionary ai = row["ai"];
	const Dictionary props = row["props"];
	const double dx = F(player["xmp"]) + F(player["wmp"]) / 2.0 - F(at(row["pos"], 0)) - F(props["wmp"]) / 2.0;
	const double dy = F(player["ymp"]) + F(player["hmp"]) / 2.0 - F(at(row["pos"], 1)) - F(props["hmp"]) / 2.0;
	const double radius = B(ai.get("acquired", false)) ? F(spec["aggro_mp"]) : F(spec.get("acquire_mp", spec["aggro_mp"]));
	const bool active = std::sqrt(dx * dx + dy * dy) <= radius || at_s < F(ai.get("alert_until", -1.0));
	ai["acquired"] = active;
	return active;
}

void Room::npc_tick(Dictionary row, double dt, double at_s) {
	const Dictionary props = row["props"];
	const Variant pv = nearest_player(mb::pair(F(at(row["pos"], 0)) + F(props["wmp"]) / 2.0, F(at(row["pos"], 1)) + F(props["hmp"]) / 2.0));
	if (pv.get_type() == Variant::NIL) return;
	const Dictionary p = pv;
	Dictionary ai = row["ai"];
	const String name = ai["species"];
	const Dictionary spec = dict(NPC["SPECIES"])[name];
	const int64_t oid = I(row["objid"]);
	const double x = F(at(row["pos"], 0));
	const double y = F(at(row["pos"], 1));
	const double w = F(props["wmp"]);
	const double h = F(props["hmp"]);
	const double dx = F(p["xmp"]) + F(p["wmp"]) / 2.0 - x - w / 2.0;
	const double dy = F(p["ymp"]) + F(p["hmp"]) - y - h;
	const bool acquired = acquire_target(row, p, spec, at_s);
	if (ai.get("pending_at", Variant()).get_type() != Variant::NIL && at_s >= F(ai["pending_at"])) {
		const Variant key = ai.get("pending_key", Variant());
		ai.erase("pending_key");
		ai["pending_at"] = Variant();
		if (key.get_type() != Variant::NIL) fire(row, String(key), at_s);
	}
	if (name == "drone") {
		const double ty = F(p["ymp"]) + F(p["hmp"]) / 2.0 - y - h / 2.0;
		double length = std::sqrt(dx * dx + ty * ty);
		if (length == 0.0) length = 1.0;
		const double ds = F(dict(dict(NPC["SPECIES"])["drone"])["walk_speed"]);
		fly_step(row, dt, dx / length * ds, ty / length * ds);
		face(row, dx);
		pose(oid, std::fabs(dx) >= std::fabs(ty) ? 2 : 3);
		return;
	}
	if (name == "sniper") {
		face(row, dx);
		pose(oid, 2);
		if (acquired && drone_child_count(oid) < I(spec["max_pets"]) && at_s >= F(ai["next_shot_at"]) &&
				ai.get("pending_at", Variant()).get_type() == Variant::NIL) {
			announce(row, "drone", 2, 0.61, at_s, 1.056);
			ai["next_shot_at"] = at_s + F(spec["cadence_s"]);
		}
		return;
	}
	if (name == "heavy") {
		const bool active = at_s < F(ai.get("action_until", 0.0));
		if (acquired && at_s >= F(ai.get("next_shell_at", F(row["epoch"]) + 2.07))) {
			if (!active) face(row, dx);
			fire(row, "munitions", at_s, dx >= 0.0 ? 1 : -1);
			ai["next_shell_at"] = at_s + F(NPC["HEAVY_SHELL_INTERVAL_S"]);
		}
		if (!ai.has("walk_at")) ai["walk_at"] = at_s;
		const bool moving = !active && std::fmod(at_s - F(ai["walk_at"]), 1.80) < 0.90;
		if (acquired) ai["dir"] = dx >= 0.0 ? 1 : -1;
		const int64_t direction = I(ai.get("dir", 1));
		const Array res = ground_step(row, dt, moving ? double(direction) * 19500.0 : 0.0);
		if (B(res[1])) ai["dir"] = -direction;
		if (!active) face(row, acquired ? dx : double(direction));
		pose(oid, moving ? 5 : 4);
		if (moving && at_s >= F(ai.get("next_step_anim", 0.0))) {
			const int64_t slot = B(ai.get("step_flip", false)) ? 0 : 1;
			ai["step_flip"] = !B(ai.get("step_flip", false));
			ai["next_step_anim"] = at_s + 1.8;
			host->anim(oid, slot, 1848);
		}
		if (acquired && !active && at_s >= F(ai["next_shot_at"])) {
			Array choices;
			choices.push_back("rocketbullet");
			choices.push_back("rocketbulletap");
			if (std::fabs(dx) < 98304.0 && std::fabs(dy) < F(props["hmp"]) + F(p["hmp"])) choices.push_back("beam");
			const String key2 = choices[rng->randi_range(0, choices.size() - 1)];
			const Dictionary action = dict(NPC["HEAVY_MAIN_ACTIONS"])[key2];
			announce(row, key2 == "beam" ? Variant() : Variant(key2), I(action["anim"]), action["emit_s"], at_s, F(action["time_ms"]) / 1000.0);
			ai["next_shot_at"] = F(ai["action_until"]) + 0.1;
			if (key2 == "beam") host->sound(oid, "dumb.heavybeam");
		}
		return;
	}
	if (name == "rocketeer" || name == "erocketeer") {
		rocketeer_tick(row, p, dt, at_s, dx, dy, acquired);
		return;
	}
	if (name == "light" || name == "elight") {
		if (name == "light" && ai.get("hop_started", Variant()).get_type() != Variant::NIL) {
			const double elapsed = at_s - F(ai["hop_started"]);
			const int64_t index = I(ai.get("hop_shot", 0));
			if (index < 3 && elapsed >= 0.05 + F(Array(NPC["LIGHT_SHOT_GAPS_S"])[index])) {
				announce(row, "boundingproj", 1, 0.066, at_s, 0.264);
				ai["hop_shot"] = index + 1;
			}
			if (!B(ai.get("hop_landed", false))) {
				const Array r1 = ground_step(row, dt, F(ai["hop_dir"]) * F(NPC["LIGHT_BACKHOP_VX"]));
				pose(oid, 3);
				ai["hop_landed"] = r1[0];
			} else {
				ground_step(row, dt, 0.0);
				pose(oid, 5);
			}
			if (B(ai.get("hop_landed", false)) && I(ai.get("hop_shot", 0)) == 3 && ai.get("pending_at", Variant()).get_type() == Variant::NIL) {
				ai["hop_started"] = Variant();
				ai["dir"] = -I(ai["hop_dir"]);
			}
			return;
		}
		if (!ai.has("dir")) ai["dir"] = dx >= 0.0 ? 1 : -1;
		const int64_t direction2 = I(ai["dir"]);
		const Array r2 = ground_step(row, dt, double(direction2) * F(spec["walk_speed"]));
		if (B(r2[1])) ai["dir"] = -direction2;
		face(row, double(direction2));
		pose(oid, B(r2[0]) ? 5 : 1);
		if (name == "light" && acquired && std::fabs(dx) < 65536.0 && std::fabs(dy) < 12288.0 && B(r2[0]) && at_s >= F(ai["next_shot_at"])) {
			face(row, dx);
			Dictionary hop;
			hop["hop_started"] = at_s;
			hop["hop_dir"] = dx >= 0.0 ? -1 : 1;
			hop["hop_shot"] = 0;
			hop["hop_landed"] = false;
			ai.merge(hop, true);
			put(Array(row["vel"]), 1, F(NPC["LIGHT_BACKHOP_VY"]));
			ai["next_shot_at"] = at_s + 3.0;
		}
		return;
	}
	// trooper
	const bool active2 = at_s < F(ai.get("action_until", 0.0));
	const bool level = std::fabs(dy) <= 12288.0;
	double vx = 0.0;
	if (active2) {
		vx = 0.0;
	} else if (acquired && level) {
		face(row, dx);
		if (at_s >= F(ai["next_shot_at"])) {
			announce(row, "bullet", 2, 0.264, at_s, 0.528);
			ai["next_shot_at"] = at_s + 1.295;
		}
	} else {
		if (!ai.has("dir")) ai["dir"] = dx >= 0.0 ? 1 : -1;
		int64_t direction3 = I(ai["dir"]);
		vx = double(direction3) * 39000.0;
		bool has_support = false;
		Rect5 support{};
		for (const Rect5 &s : rects_of(surfaces())) {
			if (std::fabs(y + h - s.y) < 2.0 && x + w > s.x && x < s.x + s.w) {
				support = s;
				has_support = true;
				break;
			}
		}
		if (has_support) {
			const double lo = support.x;
			const double hi = support.x + support.w - w;
			if (x + vx * dt < lo || x + vx * dt > hi) {
				direction3 = -direction3;
				ai["dir"] = direction3;
				vx = double(direction3) * 39000.0;
				put(Array(row["pos"]), 0, mb::maxf(lo, mb::minf(x, hi)));
			}
		}
		face(row, vx);
	}
	const Array r3 = ground_step(row, dt, vx);
	if (B(r3[1])) ai["dir"] = -I(ai.get("dir", 1));
	pose(oid, B(r3[0]) ? (vx != 0.0 ? 5 : 4) : 1);
}

void Room::rocketeer_tick(Dictionary row, const Dictionary &p, double dt, double at_s, double dx, double, bool acquired) {
	Dictionary ai = row["ai"];
	const int64_t oid = I(row["objid"]);
	const double x = F(at(row["pos"], 0));
	const double y = F(at(row["pos"], 1));
	const Dictionary props = row["props"];
	const double w = F(props["wmp"]);
	const double h = F(props["hmp"]);
	const double ceiling = npc_ceiling;
	const bool elite = ai["species"] == Variant("erocketeer");
	if (!ai.has("mode")) ai["mode"] = "wait";
	const String mode = ai["mode"];
	if (mode == "wait") pose(oid, 4);
	if (mode == "wait" && acquired && at_s >= F(ai["next_shot_at"])) {
		face(row, dx);
		ai["dir"] = dx >= 0.0 ? 1 : -1;
		const double target_gap = double(Vector2(real_t(mb::maxf(0.0, std::fabs(dx) - (w + F(p["wmp"])) / 2.0)),
				real_t(mb::maxf(0.0, mb::maxf(F(p["ymp"]) - y - h, y - F(p["ymp"]) - F(p["hmp"])))))
						.length());
		const bool close = target_gap <= 98304.0;
		if (!elite && close) {
			announce(row, "bullet", 1, 0.462, at_s, 1.056);
			ai["hop_at"] = at_s + 1.156;
			ai["mode"] = "shot_wait";
			ai["hop_dir"] = dx >= 0.0 ? -1 : 1;
		} else if (!elite) {
			host->anim(oid, 2, 1056);
		}
		if (elite || !close) {
			ai["takeoff_at"] = at_s + 0.57;
			ai["hover_y"] = mb::maxf(ceiling, y - F(NPC["ROCKETEER_FLIGHT_HEIGHT"]));
			ai["lift_speed"] = 20000.0;
			ai["mode"] = "launch";
		}
	} else if (mode == "shot_wait") {
		pose(oid, 4);
		if (at_s >= F(ai["hop_at"])) {
			ai["mode"] = "backhop";
			put(Array(row["vel"]), 1, F(NPC["ROCKETEER_BACKHOP_VY"]));
		}
	} else if (mode == "backhop") {
		const Array res = ground_step(row, dt, F(ai["hop_dir"]) * F(NPC["ROCKETEER_BACKHOP_VX"]));
		pose(oid, F(at(row["vel"], 1)) < 0.0 ? 3 : 1);
		if (B(res[0])) {
			pose(oid, 4);
			host->anim(oid, 2, 1056);
			Dictionary launch;
			launch["mode"] = "launch";
			launch["takeoff_at"] = at_s + 0.25;
			launch["hover_y"] = mb::maxf(ceiling, F(at(row["pos"], 1)) - F(NPC["ROCKETEER_FLIGHT_HEIGHT"]));
			launch["lift_speed"] = 20000.0;
			ai.merge(launch, true);
		}
	} else if (mode == "launch") {
		if (at_s >= F(ai["takeoff_at"])) {
			ai["mode"] = "takeoff";
			ai["lift_elapsed"] = 0.0;
			ai["lift_origin_y"] = at(row["pos"], 1);
			host->sound(oid, "dumb.rocketeerjump");
		}
	} else if (mode == "takeoff") {
		pose(oid, 3);
		ai["lift_elapsed"] = mb::minf(F(NPC["ROCKETEER_TAKEOFF_S"]), F(ai["lift_elapsed"]) + dt);
		const double elapsed = F(ai["lift_elapsed"]);
		ai["lift_speed"] = F(NPC["ROCKETEER_LIFT_SPEED"]) + F(NPC["ROCKETEER_LIFT_ACCEL"]) * elapsed;
		const double rise = F(NPC["ROCKETEER_LIFT_SPEED"]) * elapsed + 0.5 * F(NPC["ROCKETEER_LIFT_ACCEL"]) * elapsed * elapsed;
		put(Array(row["pos"]), 1, mb::maxf(ceiling, F(ai["lift_origin_y"]) - rise));
		if (elapsed >= F(NPC["ROCKETEER_TAKEOFF_S"])) {
			ai["mode"] = "fly";
			ai["next_shot_at"] = at_s;
		}
	} else if (mode == "fly") {
		if (at_s >= F(ai.get("landing_at", mb::INF))) {
			ai["mode"] = "fall";
			put(Array(row["vel"]), 1, 0.0);
			ai.erase("landing_at");
			ai.erase("firing_until");
			return;
		}
		const bool firing = F(ai.get("firing_until", 0.0)) > at_s;
		const bool turning = ai.has("wall_turn_at");
		const bool waiting_turn = turning && at_s < F(ai["wall_turn_at"]);
		if (turning && !waiting_turn && !firing) {
			const Variant turn = ai["wall_turn_dir"];
			ai["dir"] = turn;
			ai.erase("wall_turn_dir");
			ai.erase("wall_turn_at");
		}
		if (!firing && ai.has("turn_after_fire") && !waiting_turn) {
			const Variant turn = ai["turn_after_fire"];
			ai["dir"] = turn;
			ai.erase("turn_after_fire");
		}
		int64_t direction;
		if (firing) {
			direction = I(ai.get("fire_dir", ai.get("dir", 1)));
		} else {
			if (!ai.has("dir")) ai["dir"] = dx >= 0.0 ? 1 : -1;
			direction = I(ai["dir"]);
		}
		double speed = elite ? 78000.0 : (std::fabs(dx) > 65536.0 ? 7140.0 : 0.0);
		if (waiting_turn || (firing && ai.has("turn_after_fire"))) speed = 0.0;
		if (fly_step(row, dt, double(direction) * speed, 0.0)) {
			if (firing) {
				ai["turn_after_fire"] = -direction;
			} else {
				row["send_at"] = 0.0;
				sync_actor(row, at_s);
				ai["wall_turn_at"] = at_s + 0.085;
				ai["wall_turn_dir"] = -direction;
			}
		}
		if (F(ai.get("firing_until", 0.0)) > at_s) {
			face(row, F(ai["fire_dir"]));
		} else {
			ai["fire_dir"] = dx >= 0.0 ? 1 : -1;
			face(row, double(direction));
		}
		pose(oid, 2);
		if ((acquired || I(ai.get("volley_left", 0)) > 0) && at_s >= F(ai["next_shot_at"]) && ai.get("pending_at", Variant()).get_type() == Variant::NIL) {
			int64_t left = I(ai.get("volley_left", 0));
			if (left <= 0) {
				left = I(NPC["MISSILE_VOLLEY_SHOTS"]);
				ai["volley_gap"] = F(NPC["MISSILE_VOLLEY_FIRST_GAP_S"]);
			}
			ai["fire_dir"] = direction;
			const double tx = F(p["xmp"]) + F(p["wmp"]) / 2.0;
			const double ty = F(p["ymp"]) + F(p["hmp"]) / 2.0;
			ai["fire_angle"] = std::atan2(ty - y - h / 2.0, tx - x - w / 2.0);
			ai["firing_until"] = at_s + (elite ? 1.056 : 0.660);
			announce(row, "missile", elite ? 5 : 3, 0.198, at_s, elite ? 1.056 : 0.660);
			left -= 1;
			ai["volley_left"] = left;
			if (left > 0) {
				const double gap = mb::maxf(F(NPC["MISSILE_VOLLEY_MIN_GAP_S"]), F(ai["volley_gap"]));
				ai["next_shot_at"] = at_s + gap;
				ai["volley_gap"] = gap - F(NPC["MISSILE_VOLLEY_GAP_STEP_S"]);
			} else {
				ai["landing_at"] = at_s + F(NPC["ROCKETEER_LAND_AFTER_LAST_ANIM_S"]);
				ai["next_shot_at"] = mb::INF;
			}
		}
	} else if (mode == "fall") {
		const Array res2 = ground_step(row, dt, 0.0);
		pose(oid, B(res2[0]) ? 4 : 1);
		if (B(res2[0])) {
			ai["mode"] = "rest";
			const Array rest = NPC["ROCKETEER_GROUND_REST_S"];
			ai["next_shot_at"] = at_s + rng->randf_range(F(rest[0]), F(rest[1]));
		}
	} else if (mode == "rest") {
		pose(oid, 4);
		if (acquired && at_s >= F(ai["next_shot_at"])) {
			ai["dir"] = dx >= 0.0 ? 1 : -1;
			face(row, dx);
			Dictionary launch;
			launch["mode"] = "launch";
			launch["takeoff_at"] = at_s;
			launch["hover_y"] = mb::maxf(ceiling, y - F(NPC["ROCKETEER_FLIGHT_HEIGHT"]));
			launch["lift_speed"] = 20000.0;
			ai.merge(launch, true);
			if (!elite) host->anim(oid, 2, 1056);
		}
	}
}

// ------------------------------------------------------------------ lifts

void Room::step_elevators(double start, double end, const Dictionary &rule, const Array &identities) {
	const double dt = mb::maxf(0.0, end - start);
	const double bottom = F(rule["bottom_ymp"]);
	const double speed = F(rule["speed_mp_s"]);
	for (int64_t n = 0; n < identities.size(); n++) {
		const int64_t objid = I(identities[n]);
		if (!actors.has(objid)) continue;
		Dictionary row = actors[objid];
		const Dictionary p = row["props"];
		const double x = F(at(row["start"], 0));
		const double y = F(at(row["start"], 1));
		const Dictionary state = lifts.get(objid, Dictionary());
		const Variant rider = lift_rider(state, x, y, F(p["wmp"]));
		double ceiling = F(rule.get("ceiling_ymp", 0));
		bool occupied = false;
		bool squeeze = false;
		bool released = B(state.get("released", false));
		if (rider.get_type() == Variant::NIL) {
			released = false;
		} else {
			const Dictionary rd = rider;
			const double feet = F(rd["ymp"]) + F(rd["hmp"]);
			const double gap = feet - y;
			const Array solids = actors.values();
			for (int64_t k = 0; k < solids.size(); k++) {
				const Dictionary solid = solids[k];
				const Dictionary sp = solid["props"];
				if (I(sp.get("terraintype", 0)) != 1) continue;
				const Array spos = position_of(I(solid["objid"]));
				const double underside = F(spos[1]) + F(sp.get("hmp", 0));
				if (F(rd["xmp"]) + F(rd["wmp"]) > F(spos[0]) && F(rd["xmp"]) < F(spos[0]) + F(sp.get("wmp", 0)) && underside <= F(rd["ymp"]) + 256.0) {
					ceiling = mb::maxf(ceiling, underside);
				}
			}
			if (F(rd["ymp"]) > ceiling + F(rd["hmp"]) + 512.0) released = false;
			occupied = !released && std::fabs(gap) <= (B(state.get("occupied", false)) ? RIDE_BAND_MP : RIDE_MOUNT_MP);
			squeeze = B(state.get("squeeze", false));
			if (occupied && F(rd["ymp"]) <= ceiling + 512.0 && y <= ceiling + F(rd["hmp"]) + 1024.0) squeeze = true;
			if (squeeze) {
				occupied = true;
				if (y <= ceiling + 1.0) {
					squeeze = false;
					occupied = false;
					released = true;
				}
			}
		}
		const double target = occupied ? ceiling : bottom;
		double new_y = y + mb::maxf(-speed * dt, mb::minf(speed * dt, target - y));
		new_y = mb::maxf(ceiling, mb::minf(bottom, new_y));
		if (std::fabs(new_y - y) > 1e-6) {
			row["start"] = mb::pair(x, new_y);
			row["pos"] = mb::pair(x, new_y);
			host->move_to_mp(objid, std::round(x), std::round(new_y), mb::maxi(1, roundi(dt * 1000.0)));
		}
		Dictionary next;
		next["y"] = new_y;
		next["target"] = target;
		next["occupied"] = occupied;
		next["squeeze"] = squeeze;
		next["released"] = released;
		next["rider"] = rider.get_type() != Variant::NIL ? dict(rider)["key"] : Variant();
		lifts[objid] = next;
	}
}

// The player a lift serves now: the one riding it already, else one
// standing on it, else one over it; null when nobody is over it.
Variant Room::lift_rider(const Dictionary &state, double x, double y, double w) {
	Array over;
	for (int64_t n = 0; n < players.size(); n++) {
		const Dictionary pl = players[n];
		if (F(pl["xmp"]) + F(pl["wmp"]) > x && F(pl["xmp"]) < x + w) over.push_back(pl);
	}
	if (over.is_empty()) return Variant();
	const Variant rider = state.get("rider", Variant());
	for (int64_t n = 0; n < over.size(); n++) {
		const Dictionary pl2 = over[n];
		if (rider.get_type() != Variant::NIL && pl2["key"] == rider) return pl2;
	}
	for (int64_t n = 0; n < over.size(); n++) {
		const Dictionary pl3 = over[n];
		if (std::fabs(F(pl3["ymp"]) + F(pl3["hmp"]) - y) <= RIDE_MOUNT_MP) return pl3;
	}
	return over[0];
}

} // namespace dumbroom

