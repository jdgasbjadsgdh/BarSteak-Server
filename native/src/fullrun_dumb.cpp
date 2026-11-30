// Dumb's shared actor host and NPC law in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// dumb_common/actors.py, npcs.py, physics.py, scene.py; dumb_boss/scene.py's
// pack data; dumb_wave/controller.py.

#include "fullrun_dumb.h"

#include "fullrun_gen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace godot;

namespace fullrun {

namespace {

double num(const Variant &v) { return gen::num(v); }
Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double pmax(double a, double b) { return b > a ? b : a; }
double pmin(double a, double b) { return b < a ? b : a; }

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

// reason as Python compares it against ints (a string is never one)
int64_t reason_int(const Variant &r) { return r.get_type() == Variant::INT ? (int64_t)r : -1; }
bool hp_death(const Variant &r) { return reason_int(r) == 2 || r == Variant("HITPOINTS") || r == Variant("DESTROYREASON_HITPOINTS"); }

} // namespace

// ---------------------------------------------------------------- helpers

std::array<double, 2> motion_position(const double start[2], const Dictionary &move, double elapsed) {
	if (move.is_empty()) {
		return { start[0], start[1] };
	}
	Variant vel_v = move.get("vel", Variant());
	if (py::truthy(vel_v)) {
		Dictionary vel = vel_v;
		const double unit = 1000. / 256.;
		std::array<double, 2> out;
		const char *v[2] = { "xvel", "yvel" }, *a[2] = { "xaccel", "yaccel" };
		for (int j = 0; j < 2; j++) {
			out[j] = start[j] + num(pget(vel, v[j])) * unit * elapsed + .5 * num(pget(vel, a[j])) * 3906.25 * elapsed * elapsed;
		}
		return out;
	}
	Array points;
	Variant waypoint = move.get("waypoint", Variant());
	Variant pts = py::truthy(waypoint) ? ((Dictionary)waypoint).get("points", Variant()) : Variant();
	if (pts.get_type() != Variant::NIL) {
		points = pts;
	} else if (move.has("to")) {
		points.push_back(move["to"]);
	}
	std::array<double, 2> position{ start[0], start[1] };
	double remaining = pmax(0., elapsed);
	for (int64_t i = 0; i < points.size(); i++) {
		Dictionary point = points[i];
		std::array<double, 2> end{ num(pget(point, "xmp", position[0])), num(pget(point, "ymp", position[1])) };
		double seconds = pmax(0., num(pget(point, "dt")) / 1000.);
		if (seconds > 0 && remaining < seconds) {
			double factor = remaining / seconds;
			return { position[0] + (end[0] - position[0]) * factor, position[1] + (end[1] - position[1]) * factor };
		}
		position = end;
		remaining -= seconds;
	}
	return position;
}

Variant dumb_normalize(const Layouts &layouts, const String &type, const Variant &value, std::string *error) {
	if (value.get_type() == Variant::DICTIONARY) {
		Dictionary d = value;
		if (d.has("value") && d.has("name")) {
			return d["value"];
		}
	}
	if (value.get_type() != Variant::DICTIONARY) {
		return value;
	}
	Dictionary types = layouts.types;
	Dictionary t = types.get(type, Dictionary());
	Array field_list = t.get("fields", Array());
	std::map<std::string, Dictionary> fields;
	for (int64_t i = 0; i < field_list.size(); i++) {
		Dictionary f = field_list[i];
		fields[py::utf8(f["name"])] = f;
	}
	Dictionary in = value, out;
	Array keys = in.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		std::string key = py::utf8(keys[i]);
		std::string name = fields.count(key) ? key : key + "_";
		if (!fields.count(name)) {
			if (error->empty()) {
				*error = "unknown " + py::utf8(type) + " field " + key;
			}
			return out;
		}
		Variant item = in[keys[i]];
		Variant child = fields[name].get("item", Variant());
		if (py::truthy(child)) {
			if (item.get_type() == Variant::ARRAY) {
				Array rows = item, converted;
				for (int64_t j = 0; j < rows.size(); j++) {
					converted.push_back(dumb_normalize(layouts, child, rows[j], error));
				}
				item = converted;
			} else {
				item = dumb_normalize(layouts, child, item, error);
			}
		}
		out[py::str(name)] = item;
	}
	return out;
}

std::optional<double> dumb_sweep_entry(const double start[2], const double end[2], const double size[2], const double rect[4]) {
	double lo = 0., hi = 1.;
	double axes[2][4] = { { start[0], end[0], rect[0] - size[0], rect[0] + rect[2] }, { start[1], end[1], rect[1] - size[1], rect[1] + rect[3] } };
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

std::optional<SweepContact> dumb_sweep_contact(const double start[2], const double end[2], const double size[2], const double rect[4]) {
	double near_ = -DUMB_INF, far_ = DUMB_INF;
	std::vector<int> axes;
	double table[2][4] = { { start[0], end[0], rect[0] - size[0], rect[0] + rect[2] }, { start[1], end[1], rect[1] - size[1], rect[1] + rect[3] } };
	for (int axis = 0; axis < 2; axis++) {
		double a = table[axis][0], b = table[axis][1], lower = table[axis][2], upper = table[axis][3];
		double delta = b - a;
		if (std::fabs(delta) < 1e-12) {
			if (a <= lower || a >= upper) {
				return std::nullopt;
			}
			continue;
		}
		double p = (lower - a) / delta, q = (upper - a) / delta;
		double entry = std::min(p, q), exit = std::max(p, q);
		if (entry > near_ + 1e-9) {
			near_ = entry;
			axes = { axis };
		} else if (std::fabs(entry - near_) <= 1e-9) {
			axes.push_back(axis);
		}
		far_ = pmin(far_, exit);
	}
	if (near_ > far_ || near_ < -1e-9 || near_ > 1 || far_ <= 0) {
		return std::nullopt;
	}
	return SweepContact{ pmax(0., near_), axes };
}

const PlayerState *dumb_nearest(const Bridge *bridge, double x, double y) {
	const PlayerState *best = nullptr;
	double best_d = 0;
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
		double dx = (double)p->cx() - x, dy = (double)p->cy() - y;
		double d = dx * dx + dy * dy;
		if (best == nullptr || d < best_d ||
				(d == best_d && std::make_pair(p->worldid, p->objid) < std::make_pair(best->worldid, best->objid))) {
			best = p;
			best_d = d;
		}
	}
	return best;
}

// ---------------------------------------------------------------- pack

Variant DumbPack::species_props(const String &species) {
	std::string key = py::utf8(species);
	if (key.rfind("dumb.", 0) == 0) {
		key = key.substr(5);
	}
	std::string vid = "dumb." + key;
	if (owner_templates.has(py::str(vid))) {
		return py::deepcopy(owner_templates[py::str(vid)]);
	}
	auto cached = species_cache.find(key);
	if (cached != species_cache.end()) {
		return py::deepcopy(cached->second);
	}
	if (archetypes.has(py::str(vid))) {
		return py::deepcopy(archetypes[py::str(vid)]);
	}
	Dictionary found;
	bool any = false;
	Dictionary profiles = programs.get("profiles", Dictionary());
	Array pk = profiles.keys();
	for (int64_t i = 0; i < pk.size(); i++) {
		Dictionary profile = profiles[pk[i]];
		Variant pv = profile.get("props", Variant());
		Dictionary props = py::truthy(pv) ? (Dictionary)pv : Dictionary();
		if (props.get("vid", Variant()) != Variant(py::str(vid)) || !py::truthy(profile.get("npc", Variant()))) {
			continue;
		}
		found = props;
		any = true;
		if (key == "heavy") {
			break;
		}
	}
	if (!any) {
		return Variant();
	}
	Dictionary props = py::deepcopy(found);
	props.erase("move");
	props.erase("lifetime");
	species_cache[key] = props;
	return py::deepcopy(props);
}

Dictionary DumbPack::projectile_props(const String &key) {
	String vid = key.begins_with("dumb.") ? key : "dumb." + key;
	return py::deepcopy(archetypes.get(vid, Dictionary()));
}

bool DumbPack::first_emit_point(const String &vid, int64_t slot, double x, double y, double w, double h, int64_t facing, double *ox, double *oy,
		std::string *error) {
	Array table = animations.get(vid, Array());
	if (!(0 <= slot && slot < table.size())) {
		*error = "invalid animation " + py::utf8(vid) + "/" + std::to_string(slot);
		return false;
	}
	Array points = ((Dictionary)table[slot])["points"];
	if (points.is_empty()) {
		return false;
	}
	Dictionary point = points[0];
	double flip = facing != 180 ? 1 : -1;
	*ox = x + w / 2 + flip * num(point["x"]) * 256;
	*oy = y + h + num(point["y"]) * 256;
	return true;
}

// ---------------------------------------------------------------- host

void DumbHost::count(const std::string &k) {
	int64_t *c = counts.find(k);
	counts.set(k, (c ? *c : 0) + 1);
}

int64_t DumbHost::offset(double at) { return std::max((int64_t)0, py::round((at - frame_start()) * 1000.)); }

Dictionary DumbHost::wire_props(const Dictionary &props) { return dumb_normalize(*layouts, "Properties", py::deepcopy(props), &error); }

Actor &DumbHost::base_add_actor(int64_t objid, const Dictionary &props, double at, const std::string &kind, const Variant &hp, const Variant &ai,
		const double *vel, const double *accel) {
	Actor row;
	row.id = objid;
	row.props = py::deepcopy(props);
	row.vid = props.get("vid", "");
	row.hp = hp;
	row.pos[0] = num(pget(props, "xmp"));
	row.pos[1] = num(pget(props, "ymp"));
	row.vel[0] = vel ? vel[0] : 0.;
	row.vel[1] = vel ? vel[1] : 0.;
	auto dr = std::make_shared<DumbRow>();
	dr->kind = kind;
	dr->start[0] = num(pget(props, "xmp"));
	dr->start[1] = num(pget(props, "ymp"));
	dr->epoch = at;
	Variant mv = props.get("move", Variant());
	dr->move = py::truthy(mv) ? (Dictionary)py::deepcopy(mv) : Dictionary();
	dr->ai = ai;
	dr->npc = kind == "npc";
	dr->sent[0] = row.pos[0];
	dr->sent[1] = row.pos[1];
	dr->sent_at = dr->send_at = at;
	dr->facing = py::to_int(pget(props, "facing"));
	Variant pose = props.get("pose", Variant());
	dr->pose = py::truthy(pose) ? py::to_int(pose) : 0;
	dr->accel[0] = accel ? accel[0] : 0.;
	dr->accel[1] = accel ? accel[1] : 0.;
	row.dumb = dr;
	return actors->set(objid, row);
}

std::array<double, 2> DumbHost::position(int64_t objid, std::optional<double> at_in) {
	Actor *row = actor(objid);
	if (row == nullptr) {
		return { 0., 0. };
	}
	double at = at_in ? *at_in : room_time();
	DumbRow &r = d(*row);
	if (r.kind == "npc" || r.kind == "projectile" || r.kind == "fx") {
		return { row->pos[0], row->pos[1] };
	}
	if (r.move.has("relativeto")) {
		Dictionary rel = r.move["relativeto"];
		Variant parent = rel.get("objid", Variant());
		if (parent.get_type() == Variant::INT && actors->has((int64_t)parent) && (int64_t)parent != objid) {
			auto p = position((int64_t)parent, at);
			Variant to = r.move.get("to", Variant());
			Dictionary offset = py::truthy(to) ? (Dictionary)to : Dictionary();
			return { p[0] + num(pget(offset, "xmp")), p[1] + num(pget(offset, "ymp")) };
		}
	}
	return motion_position(r.start, r.move, pmax(0., at - r.epoch));
}

void DumbHost::move_row(int64_t objid, const Dictionary &move, double at) {
	Actor *row = actor(objid);
	auto p = position(objid, at);
	DumbRow &r = d(*row);
	r.start[0] = p[0];
	r.start[1] = p[1];
	r.move = py::deepcopy(move);
	r.epoch = at;
}

void DumbHost::command_modify(int64_t objid, int64_t prop, const Dictionary &decoded, double at) {
	if (actor(objid) == nullptr || prop == 19 || prop == 20) {
		return;
	}
	String type = prop == 41 ? "Properties_Move" : "AnimationProperties";
	if (prop == 41) {
		move_row(objid, decoded, at);
	}
	batch_modify(objid, prop, Variant(), Variant(), Variant(), type, dumb_normalize(*layouts, type, decoded, &error), offset(at));
}

void DumbHost::anim(int64_t objid, int64_t animid, int64_t time_ms, double at) {
	command_modify(objid, 49, dict({ { "animid", animid }, { "time", time_ms } }), at);
}

bool DumbHost::set_pose(int64_t objid, int64_t pose, double at) {
	Actor *row = actor(objid);
	if (row != nullptr) {
		if (d(*row).pose == pose) {
			return false;
		}
		d(*row).pose = pose;
	}
	batch_modify(objid, "POSE", pose, Variant(), Variant(), String(), Variant(), offset(at));
	return true;
}

void DumbHost::sync_actor(Actor &row, double at) {
	DumbRow &r = d(row);
	if (at < r.send_at) {
		return;
	}
	if (std::fabs(row.pos[0] - r.sent[0]) < 256 && std::fabs(row.pos[1] - r.sent[1]) < 256) {
		return;
	}
	int64_t dt_ms = std::max((int64_t)1, (int64_t)py::round((at - r.sent_at) * 1000.));
	batch_move_to(row.id, py::round(row.pos[0]), py::round(row.pos[1]), dt_ms, offset(at));
	r.sent[0] = row.pos[0];
	r.sent[1] = row.pos[1];
	r.sent_at = at;
	r.send_at = at + (r.kind == "projectile" ? 0.05 : 0.08);
}

void DumbHost::base_retire(int64_t objid, const Variant &reason, double at, bool native) {
	Actor *row = actor(objid);
	if (row == nullptr || retired->count(objid)) {
		return;
	}
	retired->insert(objid);
	int64_t r = reason_int(reason);
	Variant vid = row->props.get("vid", Variant());
	if (vid == Variant("dumb.drone") && r >= 1 && r <= 5) {
		drone_burst(*row, at);
		row = actor(objid);
	}
	if ((vid == Variant("dumb.munitions") || vid == Variant("dumb.tankmunitions")) && r >= 1 && r <= 6) {
		munitions_burst(*row, at);
		row = actor(objid);
	}
	String effect = row->vid == "dumb.missile" ? "missilex" : row->vid == "dumb.rocketbullet" ? "rocketbulletx" : "";
	if (!effect.is_empty() && (r == 2 || r == 4 || r == 5 || r == 6)) {
		projectile_explosion(effect, *row, at);
		row = actor(objid);
	}
	if (d(*row).kind == "npc") {
		npc_died(objid, *row, at, reason);
	}
	if (!native) {
		batch_destroy(objid, reason, offset(at));
	}
	actors->pop(objid);
	auto parent = drone_parents.find(objid);
	if (parent != drone_parents.end()) {
		auto children = drone_children.find(parent->second);
		if (children != drone_children.end()) {
			children->second.erase(objid);
		}
		drone_parents.erase(parent);
	}
}

void DumbHost::npc_died(int64_t objid, Actor &row, double at, const Variant &reason) {
	if (hp_death(reason)) {
		auto p = position(objid, at);
		supplies->killed(p[0] + num(pget(row.props, "wmp")) / 2., p[1] + num(pget(row.props, "hmp")) / 2.);
	}
}

void DumbHost::base_munitions_burst(Actor &row, double at) {
	Dictionary projectiles = params["PROJECTILES"];
	if (!projectiles.has("munitionshrapnel")) {
		return;
	}
	Dictionary t = projectiles["munitionshrapnel"];
	DumbRow &r = d(row);
	double sx = r.has_split ? r.split_origin[0] : r.sent[0], sy = r.has_split ? r.split_origin[1] : r.sent[1];
	double x = (double)(py::round(sx / 256) * 256), y = (double)(py::round(sy / 256) * 256);
	int64_t source = row.id;
	for (int64_t index = 0; index < 8; index++) {
		double angle = radians((double)(index * 45));
		ShotArgs a;
		a.has_position = true;
		a.position[0] = x;
		a.position[1] = y;
		a.has_vel = true;
		a.vel[0] = std::cos(angle) * num(t["speed"]);
		a.vel[1] = std::sin(angle) * num(t["speed"]);
		auto child = spawn_shot("munitionshrapnel", 0, at, a);
		if (index == 0 && child) {
			batch->sound(*child, "dumb.shrapnelgen", offset(at));
		}
	}
	(void)source;
	count("splits");
}

void DumbHost::drone_burst(Actor &row, double at) {
	Dictionary t = ((Dictionary)params["PROJECTILES"])["droneshrapnel"];
	double x = row.pos[0], y = row.pos[1];
	double cx = x + num(pget(row.props, "wmp")) / 2, cy = y + num(pget(row.props, "hmp")) / 2;
	int64_t n = std::max((int64_t)2, (int64_t)num(params["DRONE_FAN_COUNT"]));
	double center = d(row).facing == 180 ? 3.141592653589793 : 0.0;
	double spread = radians(num(params["DRONE_FAN_DEGREES"]));
	for (int64_t index = 0; index < n; index++) {
		double angle = center + ((double)index / (double)(n - 1) - 0.5) * spread;
		ShotArgs a;
		a.has_position = true;
		a.position[0] = cx - num(t["wmp"]) / 2;
		a.position[1] = cy - num(t["hmp"]) / 2;
		a.has_vel = true;
		a.vel[0] = std::cos(angle) * num(t["speed"]);
		a.vel[1] = std::sin(angle) * num(t["speed"]);
		spawn_shot("droneshrapnel", 0, at, a);
	}
	count("splits");
}

void DumbHost::projectile_explosion(const String &key, Actor &parent, double at) {
	Dictionary props = pack.projectile_props(key);
	if (props.is_empty()) {
		return;
	}
	double x = parent.pos[0], y = parent.pos[1];
	props["xmp"] = py::round(x + (num(parent.props["wmp"]) - num(props["wmp"])) / 2);
	props["ymp"] = py::round(y + (num(parent.props["hmp"]) - num(props["hmp"])) / 2);
	next_id() += 1;
	int64_t oid = next_id();
	Actor &row = add_actor(oid, props, at, "fx");
	d(row).has_expire = true;
	d(row).expire = at + num(props["lifetime"]) / 1000.;
	batch_create(oid, wire_props(props), 0, offset(at));
}

void DumbHost::native_velocity(int64_t objid, double at) {
	Actor &row = *actor(objid);
	DumbRow &r = d(row);
	double cap = (r.has_max_speed ? r.max_speed : 195312.5) / 3.90625;
	Dictionary velocity = dict({ { "xvel", py::round(row.vel[0] / 3.90625) }, { "yvel", py::round(row.vel[1] / 3.90625) },
			{ "xaccel", py::round(r.accel[0] / 3906.25) }, { "yaccel", py::round(r.accel[1] / 3906.25) }, { "minxvel", -py::round(cap) },
			{ "maxxvel", py::round(cap) } });
	r.native_velocity = true;
	batch_modify(objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
			dumb_normalize(*layouts, "Properties_Move", dict({ { "vel", velocity } }), &error), offset(at));
}

std::optional<int64_t> DumbHost::base_spawn_shot(const String &key, int64_t creator, double at, ShotArgs args) {
	Actor *producer = actor(creator);
	Dictionary species = params["SPECIES"];
	if (key == "drone" && producer != nullptr && drone_child_count(creator) >= py::to_int(((Dictionary)species["sniper"])["max_pets"])) {
		count("cap_skips");
		return std::nullopt;
	}
	Dictionary t = py::deepcopy(((Dictionary)params["PROJECTILES"])[key]);
	Dictionary props = pack.projectile_props(key);
	props["xmp"] = args.has_position ? args.position[0] : 0.;
	props["ymp"] = args.has_position ? args.position[1] : 0.;
	props["wmp"] = t["wmp"];
	props["hmp"] = t["hmp"];
	props["z"] = (int64_t)9;
	props["blocktype"] = t["blocktype"];
	props["ownertype"] = (int64_t)2;
	props["damage"] = t["damage"];
	props["removetype"] = props.get("removetype", (int64_t)3);
	props["vid"] = t["vid"];
	props["z"] = t.get("z", props.get("z", (int64_t)9));
	if (key == "munitions" && producer != nullptr && producer->vid == "dumb.launcher") {
		props["wmp"] = (int64_t)8192;
		props["hmp"] = (int64_t)8192;
		props["z"] = (int64_t)10;
	}
	if (py::truthy(t.get("rotate", Variant()))) {
		props["rotate"] = true;
	}
	if (py::truthy(t.get("trail", Variant()))) {
		props["movetrail"] = t["trail"];
	}
	if (py::truthy(t.get("armor_pierce", Variant()))) {
		props["armorpierce"] = t["armor_pierce"];
	}
	Variant life = args.lifetime_ms.get_type() == Variant::NIL ? t.get("lifetime_ms", Variant()) : args.lifetime_ms;
	if (py::truthy(life)) {
		props["lifetime"] = life;
	}
	bool has_vel = args.has_vel;
	double vel[2] = { args.vel[0], args.vel[1] };
	if (args.has_target && args.has_position) {
		double dx = args.target[0] - args.position[0], dy = args.target[1] - args.position[1];
		double length = py::hypot(dx, dy);
		if (!length) {
			length = 1.;
		}
		vel[0] = dx / length * num(t["speed"]);
		vel[1] = dy / length * num(t["speed"]);
		has_vel = true;
	}
	next_id() += 1;
	int64_t objid = next_id();
	double use_vel[2] = { has_vel ? vel[0] : 0., has_vel ? vel[1] : num(t["speed"]) };
	double use_accel[2] = { args.has_accel ? args.accel[0] : 0., args.has_accel ? args.accel[1] : 0. };
	Actor *row = &add_actor(objid, props, at, "projectile", t.get("hp", Variant()), Variant(), use_vel, use_accel);
	if (key == "drone") {
		DumbRow &r = d(*row);
		r.kind = "npc";
		r.npc = true;
		row->hp = props.get("hitpoints", (int64_t)300);
		r.ai = dict({ { "species", "drone" }, { "parent", creator }, { "next_shot_at", DUMB_INF } });
		if (producer != nullptr) {
			drone_children[creator].insert(objid);
			drone_parents[objid] = creator;
		}
	}
	if (py::truthy(life)) {
		d(*row).has_expire = true;
		d(*row).expire = at + num(life) / 1000.;
	}
	batch_create(objid, wire_props(props), actors->has(creator) ? creator : 0, offset(at));
	row = actor(objid);
	Dictionary poses = params["PROJECTILE_POSE"];
	Variant pose = poses.get(key, Variant());
	if (key == "munitionshrapnel" && has_vel) {
		pose = std::fabs(vel[1]) < 1 ? (int64_t)2 : (int64_t)3;
	}
	if (py::truthy(pose)) {
		set_pose(objid, py::to_int(pose), at);
	}
	if (args.has_facing) {
		d(*row).facing = args.facing;
		batch_modify(objid, "FACING", args.facing, Variant(), Variant(), String(), Variant(), offset(at));
	}
	if (has_vel && (py::truthy(t.get("rotate", Variant())) || key == "laserbullet" || key == "drone")) {
		int64_t angle = py::round(py::mod(degrees(std::atan2(vel[1], vel[0])), 360.));
		batch_modify(objid, "FACING", angle, Variant(), Variant(), String(), Variant(), offset(at));
	}
	count("shots");
	Dictionary sounds = params["PROJECTILE_SOUNDS"];
	if (sounds.has(key)) {
		batch->sound(objid, sounds[key], offset(at));
	}
	return objid;
}

std::optional<int64_t> DumbHost::spawn_npc(const String &species, double at, std::optional<std::array<double, 2>> position) {
	Variant pv = species_props(species);
	if (pv.get_type() == Variant::NIL) {
		return std::nullopt;
	}
	Dictionary props = pv;
	if (position) {
		props["xmp"] = py::round((*position)[0]);
		props["ymp"] = py::round((*position)[1]);
	}
	Variant hp = props.get("hitpoints", Variant());
	Dictionary spec = ((Dictionary)params["SPECIES"]).get(species, Dictionary());
	int64_t dir = rng->random() < 0.5 ? 1 : -1;
	Variant cadence = spec.get("cadence_s", Variant());
	double next_shot = at + rng->uniform(0.2, py::truthy(cadence) ? num(cadence) : 1.0);
	Dictionary ai = dict({ { "species", species }, { "dir", dir }, { "next_shot_at", next_shot }, { "min_x", num(pget(props, "xmp")) - 24576 },
			{ "max_x", num(pget(props, "xmp")) + 24576 } });
	// actors.py _region_of: the first npc_regions rect the NPC stands in
	// clamps its walk span (dumb_boss: params.REGIONS)
	Array region_names = npc_regions.keys();
	double rx = num(pget(props, "xmp")), surface = num(pget(props, "ymp")) + num(pget(props, "hmp"));
	for (int64_t i = 0; i < region_names.size(); i++) {
		Array rect = ((Dictionary)npc_regions[region_names[i]])["rect"];
		if (num(rect[0]) - 8192 <= rx && rx <= num(rect[0]) + num(rect[2]) + 8192 && std::fabs(surface - num(rect[1])) <= 4096) {
			ai["min_x"] = pmax(num(rect[0]), num(ai["min_x"]));
			ai["max_x"] = pmin(num(rect[0]) + num(rect[2]) - 16384, num(ai["max_x"]));
			ai["min_x"] = pmin(num(ai["min_x"]), num(ai["max_x"]));
			break;
		}
	}
	next_id() += 1;
	int64_t objid = next_id();
	add_actor(objid, props, at, "npc", hp, ai);
	batch_create(objid, wire_props(props), 0, offset(at));
	count("spawns");
	count("npcs");
	return objid;
}

void DumbHost::step_npcs(double start, double end) {
	double dt = pmax(0., end - start);
	(void)dt;
	for (int64_t objid : std::vector<int64_t>(actors->order)) {
		Actor *row = actor(objid);
		if (row == nullptr || !row->dumb || d(*row).kind != "npc" || retired->count(objid)) {
			continue;
		}
		DumbRow &r = d(*row);
		if (r.epoch > end) {
			continue;
		}
		if (r.has_expire && end >= r.expire) {
			retire(objid, (int64_t)6, end);
			continue;
		}
		npc_tick(*row, pmax(0., end - pmax(start, r.epoch)), end);
		row = actor(objid);
		if (row != nullptr) {
			sync_actor(*row, end);
		}
	}
}

void DumbHost::base_step_projectiles(double start, double end) {
	for (int64_t objid : std::vector<int64_t>(actors->order)) {
		Actor *row = actor(objid);
		if (row == nullptr || !row->dumb) {
			continue;
		}
		DumbRow &r = d(*row);
		if (r.epoch > end) {
			continue;
		}
		if (r.kind == "fx") {
			if (r.has_expire && end >= r.expire) {
				retire(objid, (int64_t)6, end);
			}
			continue;
		}
		if (r.kind != "projectile" || retired->count(objid)) {
			continue;
		}
		double dt = pmax(0., end - pmax(start, r.epoch));
		if (row->vid == "dumb.boundingproj") {
			step_bounding(*row, dt, end);
			continue;
		}
		if (row->props.get("vid", Variant()) == Variant("dumb.munitions") && r.bounce) {
			step_munitions(*row, dt, end);
			continue;
		}
		double vx = row->vel[0], vy = row->vel[1], ax = r.accel[0], ay = r.accel[1];
		double nx, ny;
		if (r.has_missile) {
			double speed = py::hypot(vx, vy), angle = std::atan2(vy, vx);
			double midpoint = angle + r.turn_rate * dt / 2;
			double travel = (speed + r.thrust * dt / 2) * dt;
			nx = row->pos[0] + std::cos(midpoint) * travel;
			ny = row->pos[1] + std::sin(midpoint) * travel;
			angle += r.turn_rate * dt;
			speed += r.thrust * dt;
			row->vel[0] = std::cos(angle) * speed;
			row->vel[1] = std::sin(angle) * speed;
			int64_t facing = py::mod(py::round(py::mod(degrees(angle), 360.)), (int64_t)360);
			if (facing != r.facing) {
				r.facing = facing;
				batch_modify(objid, "FACING", facing, Variant(), Variant(), String(), Variant(), offset(end));
			}
			set_pose(objid, std::fabs(row->vel[0]) >= std::fabs(row->vel[1]) ? 2 : 3, end);
		} else {
			double accelerating = dt;
			if (r.has_max_speed && r.max_speed) {
				double speed = py::hypot(vx, vy), accel = py::hypot(ax, ay);
				accelerating = accel ? pmin(dt, pmax(0., (r.max_speed - speed) / accel)) : 0.;
			}
			nx = row->pos[0] + vx * dt + ax * accelerating * (dt - accelerating / 2);
			ny = row->pos[1] + vy * dt + ay * accelerating * (dt - accelerating / 2);
			row->vel[0] = vx + ax * accelerating;
			row->vel[1] = vy + ay * accelerating;
		}
		double size[2] = { num(row->props["wmp"]), num(row->props["hmp"]) };
		bool any = false;
		double best = 0;
		for (auto &wall : walls) {
			double rect[4] = { wall[0], wall[1], wall[2], wall[3] };
			double end_pt[2] = { nx, ny };
			auto t = dumb_sweep_entry(row->pos, end_pt, size, rect);
			if (t) {
				best = any ? pmin(best, *t) : *t;
				any = true;
			}
		}
		if (any) {
			double fraction = pmax(0., best - 1e-6);
			nx = row->pos[0] + (nx - row->pos[0]) * fraction;
			ny = row->pos[1] + (ny - row->pos[1]) * fraction;
		}
		row->pos[0] = nx;
		row->pos[1] = ny;
		bool expire = r.has_expire && end >= r.expire;
		bool block = any || outside(nx, ny, row->props) || blocked(nx, ny, row->props);
		if (expire || block) {
			if (block) {
				r.has_split = true;
				r.split_origin[0] = r.sent[0];
				r.split_origin[1] = r.sent[1];
			}
			r.send_at = 0.;
			sync_actor(*row, end);
			if (expire) {
				count("lifetime");
				retire(objid, (int64_t)6, end);
			} else {
				count("wall_hits");
				retire(objid, (int64_t)5, end);
			}
			continue;
		}
		if (!r.native_velocity) {
			sync_actor(*row, end);
		}
	}
}

void DumbHost::step_bounding(Actor &row, double dt, double end) {
	double remaining = dt;
	double size[2] = { num(row.props["wmp"]), num(row.props["hmp"]) };
	std::vector<std::array<double, 4>> geometry;
	for (auto &s : surfaces()) {
		if (s[4] == 1) {
			geometry.push_back({ s[0], s[1], s[2], s[3] });
		}
	}
	DumbRow &r = d(row);
	for (int i = 0; i < 8; i++) {
		double start[2] = { row.pos[0], row.pos[1] };
		double vx = row.vel[0], vy = row.vel[1];
		double finish[2] = { start[0] + vx * remaining, start[1] + vy * remaining };
		std::vector<SweepContact> contacts;
		for (auto &wall : geometry) {
			auto c = dumb_sweep_contact(start, finish, size, wall.data());
			if (c) {
				contacts.push_back(*c);
			}
		}
		if (contacts.empty()) {
			row.pos[0] = finish[0];
			row.pos[1] = finish[1];
			break;
		}
		double fraction = contacts[0].fraction;
		for (auto &c : contacts) {
			fraction = pmin(fraction, c.fraction);
		}
		std::set<int> axes;
		for (auto &c : contacts) {
			if (std::fabs(c.fraction - fraction) < 1e-8) {
				axes.insert(c.axes.begin(), c.axes.end());
			}
		}
		row.pos[0] = start[0] + (finish[0] - start[0]) * fraction;
		row.pos[1] = start[1] + (finish[1] - start[1]) * fraction;
		for (int axis : axes) {
			row.vel[axis] *= -1;
			row.pos[axis] += std::copysign(1e-4, row.vel[axis]);
		}
		r.rebound_count += 1;
		remaining *= 1 - fraction;
		if (remaining < 1e-9) {
			break;
		}
	}
	sync_actor(row, end);
	Actor *again = actor(row.id);
	if (again != nullptr && d(*again).has_expire && end >= d(*again).expire) {
		count("lifetime");
		retire(row.id, (int64_t)6, end);
	}
}

void DumbHost::step_munitions(Actor &row, double dt, double end) {
	DumbRow &r = d(row);
	double x = row.pos[0], y = row.pos[1], vx = row.vel[0], vy = row.vel[1];
	double w = num(pget(row.props, "wmp", (int64_t)8192)), h = num(pget(row.props, "hmp", (int64_t)8192));
	const double gravity = 340000., terminal = 160000.;
	double accelerating = pmin(dt, pmax(0., (terminal - vy) / gravity));
	double nx = x + vx * dt;
	double ny = y + vy * dt + gravity * accelerating * (dt - accelerating / 2);
	double next_vy = pmin(terminal, vy + gravity * dt);
	double floor = munitions_floor(row, nx, ny);
	if (next_vy > 0 && ny + h >= floor) {
		double gap = pmax(0., floor - h - y);
		double contact = gap ? (std::sqrt(vy * vy + 2 * gravity * gap) - vy) / gravity : 0.;
		if (contact > accelerating) {
			double covered = vy * accelerating + .5 * gravity * accelerating * accelerating;
			contact = accelerating + pmax(0., gap - covered) / terminal;
		}
		double remaining = pmax(0., dt - pmin(dt, contact));
		Array range = params["MUNITIONS_REBOUND_SPEED"];
		double impulse = rng->uniform(num(range[0]), num(range[1]));
		r.rebound_count += 1;
		ny = floor - h - impulse * remaining + .5 * gravity * remaining * remaining;
		next_vy = -impulse + gravity * remaining;
		if (!r.side_push) {
			r.side_push = true;
			vx = std::copysign(59000., rng->choice_index(2) == 0 ? -1. : 1.);
		}
	}
	for (auto &wall : walls) {
		double sx = wall[0], sy = wall[1], sw = wall[2], sh = wall[3];
		if (ny + h <= sy || ny >= sy + sh) {
			continue;
		}
		if (vx > 0 && x + w <= sx && nx + w > sx) {
			nx = sx - w;
			vx = 0.;
		} else if (vx < 0 && x >= sx + sw && nx < sx + sw) {
			nx = sx + sw;
			vx = 0.;
		}
	}
	row.vel[0] = vx;
	row.vel[1] = next_vy;
	row.pos[0] = nx;
	row.pos[1] = ny;
	sync_actor(row, end);
	Actor *again = actor(row.id);
	if (again != nullptr && d(*again).has_expire && end >= d(*again).expire) {
		count("lifetime");
		retire(row.id, (int64_t)6, end);
	}
}

bool DumbHost::outside(double x, double y, const Dictionary &props) const {
	return x < bounds[0] || y < bounds[1] || x + num(pget(props, "wmp")) > bounds[2] || y + num(pget(props, "hmp")) > bounds[3];
}

bool DumbHost::blocked(double x, double y, const Dictionary &props) const {
	double w = num(pget(props, "wmp")), h = num(pget(props, "hmp"));
	for (auto &wall : walls) {
		if (x < wall[0] + wall[2] && x + w > wall[0] && y < wall[1] + wall[3] && y + h > wall[1]) {
			return true;
		}
	}
	return false;
}

void DumbHost::note_npc_damage(Actor &row, double at) {
	DumbRow &r = d(row);
	if (r.kind == "npc" && r.ai.get_type() == Variant::DICTIONARY) {
		Dictionary ai = r.ai;
		ai["alert_until"] = pmax(num(ai.get("alert_until", (int64_t)0)), at + 3.);
	}
}

// ---------------------------------------------------------------- npcs

void DumbHost::face(Actor &row, double dx, double at) {
	int64_t facing = dx >= 0 ? 0 : 180;
	if (d(row).facing != facing) {
		d(row).facing = facing;
		batch_modify(row.id, "FACING", facing, Variant(), Variant(), String(), Variant(), offset(at));
	}
}

std::vector<std::array<double, 5>> DumbHost::surfaces() {
	std::vector<std::array<double, 5>> out;
	for (int64_t oid : actors->order) {
		Actor *row = actor(oid);
		Variant kind = row->props.get("terraintype", Variant());
		int64_t k = py::eq(kind, (int64_t)1) ? 1 : py::eq(kind, (int64_t)2) ? 2 : 0;
		if (!k) {
			continue;
		}
		auto p = row->dumb ? position(oid) : std::array<double, 2>{ row->pos[0], row->pos[1] };
		out.push_back({ p[0], p[1], num(pget(row->props, "wmp")), num(pget(row->props, "hmp")), (double)k });
	}
	return out;
}

std::pair<bool, bool> DumbHost::npcs_ground_step(Actor &row, double dt, double vx) {
	double x = row.pos[0], y = row.pos[1], w = num(row.props["wmp"]), h = num(row.props["hmp"]);
	double nx = x + vx * dt;
	auto geometry = surfaces();
	for (auto &s : geometry) {
		double sx = s[0], sy = s[1], sw = s[2], sh = s[3];
		if (s[4] != 1 || y + h <= sy || y >= sy + sh) {
			continue;
		}
		if (vx > 0 && x + w <= sx && nx + w > sx) {
			nx = pmin(nx, sx - w);
		}
		if (vx < 0 && x >= sx + sw && nx < sx + sw) {
			nx = pmax(nx, sx + sw);
		}
	}
	double g = num(params["NPC_GRAVITY"]);
	double vy = row.vel[1];
	double ny = y + vy * dt + .5 * g * dt * dt;
	vy += g * dt;
	bool supported = false;
	for (auto &s : geometry) {
		double sx = s[0], sy = s[1], sw = s[2], sh = s[3];
		if (nx + w <= sx || nx >= sx + sw) {
			continue;
		}
		if (s[4] == 1 && row.vel[1] < 0 && y >= sy + sh && ny < sy + sh) {
			ny = sy + sh;
			vy = 0.;
		}
		if (y + h <= sy + 1 && ny + h >= sy && vy >= 0) {
			ny = pmin(ny, sy - h);
			vy = 0.;
			supported = true;
		}
	}
	row.pos[0] = nx;
	row.pos[1] = ny;
	row.vel[1] = vy;
	return { supported, std::fabs(nx - (x + vx * dt)) > 1 };
}

bool DumbHost::npcs_fly_step(Actor &row, double dt, double vx, double vy) {
	double x = row.pos[0], y = row.pos[1], w = num(row.props["wmp"]), h = num(row.props["hmp"]);
	double nx = x + vx * dt, ny = y + vy * dt;
	bool hit = false;
	for (auto &s : surfaces()) {
		double sx = s[0], sy = s[1], sw = s[2], sh = s[3];
		if (s[4] != 1 || ny + h <= sy || ny >= sy + sh) {
			continue;
		}
		if (vx > 0 && x + w <= sx && nx + w > sx) {
			nx = pmin(nx, sx - w);
			hit = true;
		} else if (vx < 0 && x >= sx + sw && nx < sx + sw) {
			nx = pmax(nx, sx + sw);
			hit = true;
		}
	}
	row.pos[0] = nx;
	row.pos[1] = pmax(has_ceiling ? npc_ceiling : 0., pmin(ny, 262144 - h));
	return hit;
}

std::array<double, 2> DumbHost::muzzle(Actor &row, const String &key, int64_t direction) {
	double x = row.pos[0], y = row.pos[1], w = num(row.props["wmp"]), h = num(row.props["hmp"]);
	Dictionary ai = d(row).ai;
	String species = ai["species"];
	Dictionary projectiles = params["PROJECTILES"];
	if (species == "heavy") {
		Dictionary points = params["HEAVY_ANIM_POINTS"];
		if (points.has(key)) {
			Array point = points[key];
			Dictionary shot = projectiles[key];
			double cx = x + w / 2 + (double)direction * num(point[0]) * 256;
			double cy = y + h + num(point[1]) * 256;
			return { cx - num(shot["wmp"]) / 2, cy - num(shot["hmp"]) / 2 };
		}
		Array mp = ((Dictionary)params["HEAVY_MUZZLE_MP"])[key];
		double front = num(mp[0]), top = num(mp[1]), shotw = num(((Dictionary)projectiles[key])["wmp"]);
		return { direction < 0 ? x - front : x + w + front - shotw, y + top };
	}
	if (species == "sniper") {
		return { x + (direction < 0 ? 1280 : 3840), y - 8960 };
	}
	if (species == "trooper") {
		return { x + (direction < 0 ? -3072 : 14336), y + 6400 };
	}
	int64_t slot = (key == "bullet" || key == "boundingproj") ? 1 : (species == "erocketeer" ? 5 : 3);
	if (species == "light" || species == "rocketeer" || species == "erocketeer") {
		double px, py_;
		if (pack.first_emit_point(row.vid, slot, x, y, w, h, direction < 0 ? 180 : 0, &px, &py_, &error)) {
			Dictionary shot = projectiles[key];
			return { px - num(shot["wmp"]) / 2, py_ - num(shot["hmp"]) / 2 };
		}
	}
	return { direction < 0 ? x - 4096 : x + w - 2560, y + h * .3 };
}

void DumbHost::fire(Actor &row_in, const String &key, double at, std::optional<int64_t> direction_in) {
	int64_t objid = row_in.id;
	Actor &row = row_in;
	const PlayerState *p = dumb_nearest(bridge, row.pos[0] + num(row.props["wmp"]) / 2, row.pos[1] + num(row.props["hmp"]) / 2);
	if (p == nullptr) {
		return;
	}
	Dictionary ai = d(row).ai;
	Dictionary heavy_actions = params["HEAVY_MAIN_ACTIONS"];
	int64_t direction;
	if (direction_in) {
		direction = *direction_in;
	} else {
		Variant dv = heavy_actions.has(key) && ai["species"] == Variant("heavy") ? ai.get("action_dir", Variant()) : Variant();
		direction = py::truthy(dv) ? py::to_int(dv) : (d(row).facing == 180 ? -1 : 1);
	}
	auto origin = muzzle(row, key, direction);
	double target[2] = { (double)p->xmp + (double)p->wmp / 2, (double)p->ymp + (double)p->hmp / 2 };
	Dictionary projectiles = params["PROJECTILES"];
	ShotArgs a;
	a.has_position = true;
	a.position[0] = origin[0];
	a.position[1] = origin[1];
	if (key == "bullet" && ai["species"] == Variant("trooper")) {
		double speed = num(((Dictionary)projectiles["bullet"])["speed"]);
		a.has_vel = true;
		a.vel[0] = (double)direction * speed;
		a.vel[1] = 0.;
		Dictionary trooper = ((Dictionary)tick_params.get("SPECIES", Dictionary())).get("trooper", Dictionary());
		if (py::truthy(trooper.get("aimed", false))) {
			// in game only (EUB live gates, fullrun_eub_live.cpp): MEASURED, live
			// troopers aim at their target
			double angle = std::atan2(target[1] - a.position[1], target[0] - a.position[0]);
			a.vel[0] = std::cos(angle) * speed;
			a.vel[1] = std::sin(angle) * speed;
		}
		if (a.vel[0] < 0) {
			a.has_facing = true;
			a.facing = 180;
		}
		spawn_shot(key, objid, at, a);
		return;
	}
	if (heavy_actions.has(key)) {
		Dictionary action = heavy_actions[key];
		a.has_vel = true;
		a.vel[0] = (double)direction * num(action["initial_speed"]);
		a.vel[1] = 0.;
		a.has_accel = true;
		a.accel[0] = (double)direction * num(action["accel"]);
		a.accel[1] = 0.;
		a.has_facing = true;
		a.facing = direction < 0 ? 180 : 0;
		auto shot = spawn_shot(key, objid, at, a);
		if (shot) {
			d(*actor(*shot)).has_max_speed = true;
			d(*actor(*shot)).max_speed = num(action["max_speed"]);
			native_velocity(*shot, at);
		}
	} else if (key == "munitions") {
		a.has_vel = true;
		a.vel[0] = (double)direction * 59000.;
		a.vel[1] = 28000.;
		a.has_accel = true;
		a.accel[0] = 0.;
		a.accel[1] = num(params["NPC_GRAVITY"]);
		spawn_shot(key, objid, at, a);
	} else if (key == "missile") {
		Variant fa = ai.get("fire_angle", Variant());
		double base = fa.get_type() == Variant::NIL ? std::atan2(target[1] - origin[1], target[0] - origin[0]) : num(fa);
		double ux = std::cos(base), uy = std::sin(base);
		Dictionary flight = ((Dictionary)params["MISSILE_FLIGHT"])[ai["species"]];
		a.has_vel = true;
		a.vel[0] = ux * num(flight["initial_speed"]);
		a.vel[1] = uy * num(flight["initial_speed"]);
		a.has_accel = true;
		a.accel[0] = ux * num(flight["acceleration"]);
		a.accel[1] = uy * num(flight["acceleration"]);
		auto shot = spawn_shot(key, objid, at, a);
		if (shot) {
			DumbRow &r = d(*actor(*shot));
			r.has_missile = true;
			r.thrust = num(flight["acceleration"]);
			double turn = num(flight["turn_degrees"]);
			r.turn_rate = radians(rng->triangular(-turn, turn, 0.));
		}
	} else if (key == "drone") {
		a.has_target = true;
		a.target[0] = target[0];
		a.target[1] = target[1];
		if (!spawn_shot(key, objid, at, a)) {
			return;
		}
	} else if (key == "boundingproj") {
		a.has_vel = true;
		a.vel[0] = (double)direction * 78000.;
		a.vel[1] = 78000.;
		spawn_shot(key, objid, at, a);
	} else {
		a.has_target = true;
		a.target[0] = target[0];
		a.target[1] = target[1];
		spawn_shot(key, objid, at, a);
	}
}

void DumbHost::announce(Actor &row, const Variant &key, int64_t anim_id, const Variant &emit, double at, double duration) {
	Dictionary ai = d(row).ai;
	if (ai["species"] == Variant("heavy")) {
		set_pose(row.id, 4, at);
		ai["action_dir"] = d(row).facing == 180 ? (int64_t)-1 : (int64_t)1;
	}
	anim(row.id, anim_id, py::round(duration * 1000), at);
	ai["action_until"] = at + duration;
	ai["pending_key"] = key;
	ai["pending_at"] = emit.get_type() != Variant::NIL ? Variant(at + num(emit)) : Variant();
}

bool DumbHost::acquire_target(Actor &row, const PlayerState &player, const Dictionary &spec, double at) {
	double x = row.pos[0], y = row.pos[1];
	Dictionary ai = d(row).ai;
	double dx = (double)player.xmp + (double)player.wmp / 2 - x - num(row.props["wmp"]) / 2;
	double dy = (double)player.ymp + (double)player.hmp / 2 - y - num(row.props["hmp"]) / 2;
	double radius = py::truthy(ai.get("acquired", Variant())) ? num(spec["aggro_mp"]) : num(spec.get("acquire_mp", spec["aggro_mp"]));
	bool active = py::hypot(dx, dy) <= radius || at < num(ai.get("alert_until", (int64_t)-1));
	ai["acquired"] = active;
	return active;
}

void DumbHost::tick(Actor &row_ref, double dt, double at) {
	int64_t objid = row_ref.id;
	const PlayerState *pp = dumb_nearest(bridge, row_ref.pos[0] + num(row_ref.props["wmp"]) / 2, row_ref.pos[1] + num(row_ref.props["hmp"]) / 2);
	if (pp == nullptr || !pp->alive) {
		return;
	}
	const PlayerState &p = *pp;
	Dictionary &P = tick_params;
	Actor *rowp = actor(objid);
	Dictionary ai = d(*rowp).ai;
	String name = ai["species"];
	Dictionary spec = ((Dictionary)P["SPECIES"])[name];
	double x = rowp->pos[0], y = rowp->pos[1], w = num(rowp->props["wmp"]), h = num(rowp->props["hmp"]);
	double dx = (double)p.xmp + (double)p.wmp / 2 - x - w / 2;
	double dy = (double)p.ymp + (double)p.hmp - y - h;
	bool acquired = acquire_target(*rowp, p, spec, at);
	Variant pending_at = ai.get("pending_at", Variant());
	if (pending_at.get_type() != Variant::NIL && at >= num(pending_at)) {
		Variant key = ai.get("pending_key", Variant());
		ai.erase("pending_key");
		ai["pending_at"] = Variant();
		if (py::truthy(key)) {
			fire(*rowp, key, at);
			rowp = actor(objid);
		}
	}
	Actor &row = *rowp;
	DumbRow &r = d(row);
	if (name == "drone") {
		double ty = (double)p.ymp + (double)p.hmp / 2 - y - h / 2;
		double length = py::hypot(dx, ty);
		if (!length) {
			length = 1.;
		}
		double speed = num(((Dictionary)((Dictionary)P["SPECIES"])["drone"])["walk_speed"]);
		fly_step(row, dt, dx / length * speed, ty / length * speed);
		face(row, dx, at);
		set_pose(objid, std::fabs(dx) >= std::fabs(ty) ? 2 : 3, at);
		return;
	}
	if (name == "sniper") {
		face(row, dx, at);
		set_pose(objid, 2, at);
		int64_t pets = drone_child_count(objid);
		if (acquired && pets < py::to_int(spec["max_pets"]) && at >= num(ai["next_shot_at"]) && ai.get("pending_at", Variant()).get_type() == Variant::NIL) {
			announce(row, "drone", 2, .61, at, 1.056);
			ai["next_shot_at"] = at + num(spec["cadence_s"]);
		}
		return;
	}
	if (name == "heavy") {
		bool can_fire = acquired;
		bool active = at < num(ai.get("action_until", 0.));
		if (can_fire && at >= num(ai.get("next_shell_at", r.epoch + 2.07))) {
			if (!active) {
				face(row, dx, at);
			}
			fire(row, "munitions", at, dx >= 0 ? 1 : -1);
			ai["next_shell_at"] = at + num(P["HEAVY_SHELL_INTERVAL_S"]);
		}
		if (!ai.has("walk_at")) {
			ai["walk_at"] = at;
		}
		double walk_phase = num(ai["walk_at"]);
		bool moving = !active && py::mod(at - walk_phase, 1.80) < .90;
		if (acquired) {
			ai["dir"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
		}
		if (!ai.has("dir")) {
			ai["dir"] = (int64_t)1;
		}
		int64_t direction = py::to_int(ai["dir"]);
		double vx = moving ? (double)direction * 19500 : 0.;
		auto [grounded, wall] = ground_step(row, dt, vx);
		(void)grounded;
		if (wall) {
			ai["dir"] = -direction;
		}
		if (!active) {
			face(row, acquired ? dx : (double)direction, at);
		}
		set_pose(objid, moving ? 5 : 4, at);
		if (moving && at >= num(ai.get("next_step_anim", 0.))) {
			bool flip = py::truthy(ai.get("step_flip", false));
			int64_t slot = flip ? 0 : 1;
			ai["step_flip"] = !flip;
			ai["next_step_anim"] = at + 1.8;
			anim(objid, slot, 1848, at);
		}
		if (can_fire && !active && at >= num(ai["next_shot_at"])) {
			std::vector<String> choices = { "rocketbullet", "rocketbulletap" };
			if (std::fabs(dx) < 98304 && std::fabs(dy) < num(row.props["hmp"]) + (double)p.hmp) {
				choices.push_back("beam");
			}
			String key = choices[(size_t)rng->choice_index((int64_t)choices.size())];
			Dictionary action = ((Dictionary)P["HEAVY_MAIN_ACTIONS"])[key];
			announce(row, key == "beam" ? Variant() : Variant(key), py::to_int(action["anim"]), action["emit_s"], at, num(action["time_ms"]) / 1000.);
			ai["next_shot_at"] = num(ai["action_until"]) + .1;
			if (key == "beam") {
				batch->sound(objid, "dumb.heavybeam", offset(at));
			}
		}
		return;
	}
	if (name == "rocketeer" || name == "erocketeer") {
		double ceiling = has_ceiling ? npc_ceiling : 0.;
		bool elite = name == "erocketeer";
		if (!ai.has("mode")) {
			ai["mode"] = "wait";
		}
		String mode = ai["mode"];
		if (mode == "wait") {
			set_pose(objid, 4, at);
		}
		if (mode == "wait" && acquired && at >= num(ai["next_shot_at"])) {
			face(row, dx, at);
			ai["dir"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
			double target_gap = py::hypot(pmax(0., std::fabs(dx) - (w + (double)p.wmp) / 2),
					pmax(pmax(0., (double)p.ymp - y - h), y - (double)p.ymp - (double)p.hmp));
			bool close = target_gap <= 98304;
			if (!elite && close) {
				announce(row, "bullet", 1, .462, at, 1.056);
				ai["hop_at"] = at + 1.156;
				ai["mode"] = "shot_wait";
				ai["hop_dir"] = dx >= 0 ? (int64_t)-1 : (int64_t)1;
			} else if (!elite) {
				anim(objid, 2, 1056, at);
			}
			if (elite || !close) {
				ai["takeoff_at"] = at + .57;
				ai["hover_y"] = pmax(ceiling, y - num(P["ROCKETEER_FLIGHT_HEIGHT"]));
				ai["lift_speed"] = 20000.;
				ai["mode"] = "launch";
			}
		} else if (mode == "shot_wait") {
			set_pose(objid, 4, at);
			if (at >= num(ai["hop_at"])) {
				ai["mode"] = "backhop";
				row.vel[1] = num(P["ROCKETEER_BACKHOP_VY"]);
			}
		} else if (mode == "backhop") {
			auto [landed, hit] = ground_step(row, dt, (double)py::to_int(ai["hop_dir"]) * num(P["ROCKETEER_BACKHOP_VX"]));
			(void)hit;
			set_pose(objid, row.vel[1] < 0 ? 3 : 1, at);
			if (landed) {
				set_pose(objid, 4, at);
				anim(objid, 2, 1056, at);
				ai["mode"] = "launch";
				ai["takeoff_at"] = at + .25;
				ai["hover_y"] = pmax(ceiling, row.pos[1] - num(P["ROCKETEER_FLIGHT_HEIGHT"]));
				ai["lift_speed"] = 20000.;
			}
		} else if (mode == "launch") {
			if (at >= num(ai["takeoff_at"])) {
				ai["mode"] = "takeoff";
				ai["lift_elapsed"] = 0.;
				ai["lift_origin_y"] = row.pos[1];
				batch->sound(objid, "dumb.rocketeerjump", offset(at));
			}
		} else if (mode == "takeoff") {
			set_pose(objid, 3, at);
			double takeoff = num(P["ROCKETEER_TAKEOFF_S"]);
			ai["lift_elapsed"] = pmin(takeoff, num(ai["lift_elapsed"]) + dt);
			double elapsed = num(ai["lift_elapsed"]);
			double lift = num(P["ROCKETEER_LIFT_SPEED"]), accel = num(P["ROCKETEER_LIFT_ACCEL"]);
			ai["lift_speed"] = lift + accel * elapsed;
			double rise = lift * elapsed + .5 * accel * elapsed * elapsed;
			row.pos[1] = pmax(ceiling, num(ai["lift_origin_y"]) - rise);
			if (elapsed >= takeoff) {
				ai["mode"] = "fly";
				ai["next_shot_at"] = at;
			}
		} else if (mode == "fly") {
			if (at >= num(ai.get("landing_at", DUMB_INF))) {
				ai["mode"] = "fall";
				row.vel[1] = 0.;
				ai.erase("landing_at");
				ai.erase("firing_until");
				return;
			}
			bool firing = num(ai.get("firing_until", 0.)) > at;
			bool turning = ai.has("wall_turn_at");
			bool waiting_turn = turning && at < num(ai["wall_turn_at"]);
			if (turning && !waiting_turn && !firing) {
				ai["dir"] = ai["wall_turn_dir"];
				ai.erase("wall_turn_dir");
				ai.erase("wall_turn_at");
			}
			if (!firing && ai.has("turn_after_fire") && !waiting_turn) {
				ai["dir"] = ai["turn_after_fire"];
				ai.erase("turn_after_fire");
			}
			int64_t direction;
			if (firing) {
				direction = py::to_int(ai.get("fire_dir", ai.get("dir", (int64_t)1)));
			} else {
				if (!ai.has("dir")) {
					ai["dir"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
				}
				direction = py::to_int(ai["dir"]);
			}
			double speed = elite ? 78000. : (std::fabs(dx) > 65536 ? 7140. : 0.);
			if (waiting_turn || (firing && ai.has("turn_after_fire"))) {
				speed = 0.;
			}
			if (fly_step(row, dt, (double)direction * speed, 0.)) {
				if (firing) {
					ai["turn_after_fire"] = -direction;
				} else {
					r.send_at = 0.;
					sync_actor(row, at);
					ai["wall_turn_at"] = at + .085;
					ai["wall_turn_dir"] = -direction;
				}
			}
			if (num(ai.get("firing_until", 0.)) > at) {
				face(row, num(ai["fire_dir"]), at);
			} else {
				ai["fire_dir"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
				face(row, (double)direction, at);
			}
			set_pose(objid, 2, at);
			if ((acquired || num(ai.get("volley_left", (int64_t)0)) > 0) && at >= num(ai["next_shot_at"]) && ai.get("pending_at", Variant()).get_type() == Variant::NIL) {
				Variant lv = ai.get("volley_left", Variant());
				int64_t left = py::truthy(lv) ? py::to_int(lv) : 0;
				if (left <= 0) {
					left = py::to_int(P["MISSILE_VOLLEY_SHOTS"]);
					ai["volley_gap"] = P["MISSILE_VOLLEY_FIRST_GAP_S"];
				}
				ai["fire_dir"] = direction;
				double target[2] = { (double)p.xmp + (double)p.wmp / 2, (double)p.ymp + (double)p.hmp / 2 };
				ai["fire_angle"] = std::atan2(target[1] - y - h / 2, target[0] - x - w / 2);
				ai["firing_until"] = at + (elite ? 1.056 : .660);
				announce(row, "missile", elite ? 5 : 3, .198, at, elite ? 1.056 : .660);
				left -= 1;
				ai["volley_left"] = left;
				if (left > 0) {
					double gap = pmax(num(P["MISSILE_VOLLEY_MIN_GAP_S"]), num(ai["volley_gap"]));
					ai["next_shot_at"] = at + gap;
					ai["volley_gap"] = gap - num(P["MISSILE_VOLLEY_GAP_STEP_S"]);
				} else {
					ai["landing_at"] = at + num(P["ROCKETEER_LAND_AFTER_LAST_ANIM_S"]);
					ai["next_shot_at"] = DUMB_INF;
				}
			}
		} else if (mode == "fall") {
			auto [landed, hit] = ground_step(row, dt, 0.);
			(void)hit;
			set_pose(objid, landed ? 4 : 1, at);
			if (landed) {
				ai["mode"] = "rest";
				Array rest = P["ROCKETEER_GROUND_REST_S"];
				ai["next_shot_at"] = at + rng->uniform(num(rest[0]), num(rest[1]));
			}
		} else if (mode == "rest") {
			set_pose(objid, 4, at);
			if (acquired && at >= num(ai["next_shot_at"])) {
				ai["dir"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
				face(row, dx, at);
				ai["mode"] = "launch";
				ai["takeoff_at"] = at;
				ai["hover_y"] = pmax(ceiling, y - num(P["ROCKETEER_FLIGHT_HEIGHT"]));
				ai["lift_speed"] = 20000.;
				if (!elite) {
					anim(objid, 2, 1056, at);
				}
			}
		}
		return;
	}
	if (name == "light" || name == "elight") {
		if (name == "light" && ai.get("hop_started", Variant()).get_type() != Variant::NIL) {
			double elapsed = at - num(ai["hop_started"]);
			int64_t index = py::to_int(ai.get("hop_shot", (int64_t)0));
			Array gaps = P["LIGHT_SHOT_GAPS_S"];
			if (index < 3 && elapsed >= .05 + num(gaps[index])) {
				announce(row, "boundingproj", 1, .066, at, .264);
				ai["hop_shot"] = index + 1;
			}
			if (!py::truthy(ai.get("hop_landed", Variant()))) {
				auto [landed, hit] = ground_step(row, dt, (double)py::to_int(ai["hop_dir"]) * num(P["LIGHT_BACKHOP_VX"]));
				(void)hit;
				set_pose(objid, 3, at);
				ai["hop_landed"] = landed;
			} else {
				ground_step(row, dt, 0.);
				set_pose(objid, 5, at);
			}
			if (py::truthy(ai.get("hop_landed", Variant())) && py::to_int(ai.get("hop_shot", (int64_t)0)) == 3 &&
					ai.get("pending_at", Variant()).get_type() == Variant::NIL) {
				ai["hop_started"] = Variant();
				ai["dir"] = -py::to_int(ai["hop_dir"]);
			}
			return;
		}
		if (!ai.has("dir")) {
			ai["dir"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
		}
		int64_t direction = py::to_int(ai["dir"]);
		auto [grounded, hit] = ground_step(row, dt, (double)direction * num(spec["walk_speed"]));
		if (hit) {
			ai["dir"] = -direction;
		}
		face(row, (double)direction, at);
		set_pose(objid, grounded ? 5 : 1, at);
		if (name == "light" && acquired && std::fabs(dx) < 65536 && std::fabs(dy) < 12288 && grounded && at >= num(ai["next_shot_at"])) {
			face(row, dx, at);
			ai["hop_started"] = at;
			ai["hop_dir"] = dx >= 0 ? (int64_t)-1 : (int64_t)1;
			ai["hop_shot"] = (int64_t)0;
			ai["hop_landed"] = false;
			row.vel[1] = num(P["LIGHT_BACKHOP_VY"]);
			ai["next_shot_at"] = at + 3.;
		}
		return;
	}
	bool active = at < num(ai.get("action_until", 0.));
	// in game only (EUB live gates): an aiming trooper needs no level line
	bool level = std::fabs(dy) <= 12288 || py::truthy(spec.get("aimed", false));
	double vx;
	if (active) {
		vx = 0.;
	} else if (acquired && level) {
		vx = 0.;
		face(row, dx, at);
		if (!active && at >= num(ai["next_shot_at"])) {
			announce(row, "bullet", 2, .264, at, .528);
			ai["next_shot_at"] = at + 1.295;
		}
	} else {
		if (!ai.has("dir")) {
			ai["dir"] = dx >= 0 ? (int64_t)1 : (int64_t)-1;
		}
		int64_t direction = py::to_int(ai["dir"]);
		vx = (double)direction * 39000;
		for (auto &s : surfaces()) {
			if (std::fabs(y + h - s[1]) < 2 && x + w > s[0] && x < s[0] + s[2]) {
				double lo = s[0], hi = s[0] + s[2] - w;
				if (x + vx * dt < lo || x + vx * dt > hi) {
					direction = -direction;
					ai["dir"] = direction;
					vx = (double)direction * 39000;
					row.pos[0] = pmax(lo, pmin(x, hi));
				}
				break;
			}
		}
		face(row, vx, at);
	}
	auto [grounded, hit] = ground_step(row, dt, vx);
	if (hit) {
		ai["dir"] = -py::to_int(ai.get("dir", (int64_t)1));
	}
	set_pose(objid, grounded ? (vx ? 5 : 4) : 1, at);
}

// ---------------------------------------------------------------- wave

void DumbWave::emit(const Dictionary &e) {
	Dictionary event = e.duplicate(false);
	event["at"] = time;
	events.push_back(event);
}

int64_t DumbWave::pattern_wave(std::optional<int64_t> w) const { return std::min(w ? *w : wave, py::to_int(config["wave_count"])); }

double DumbWave::interval(std::optional<int64_t> w_in) const {
	int64_t w = w_in ? *w_in : wave;
	Dictionary r = ((Array)config["waves"])[pattern_wave(w) - 1];
	double base = num(r["batch_interval_s"]);
	if (py::to_int(r["batch_count"]) == 1) {
		return 0.;
	}
	int64_t extra = std::max((int64_t)0, w - py::to_int(config["wave_count"]));
	Dictionary loop = config["loop"];
	return pmax(num(loop["min_interval_s"]), base - (double)extra * num(loop["interval_decrement_s"])) / spawn_rate;
}

int64_t DumbWave::quota(std::optional<int64_t> w_in) const {
	int64_t w = w_in ? *w_in : wave;
	if (!w) {
		return 0;
	}
	int64_t base = py::to_int(((Dictionary)((Array)config["waves"])[pattern_wave(w) - 1])["spawn_total"]);
	Dictionary loop = config["loop"];
	if (!py::truthy(loop["enabled"])) {
		return base;
	}
	return base + std::max((int64_t)0, w - py::to_int(config["wave_count"])) * py::to_int(loop.get("spawn_increment_per_wave", (int64_t)0));
}

void DumbWave::countdown(int64_t w, double seconds) {
	wave = w;
	cycle = py::floordiv(w - 1, py::to_int(config["wave_count"]));
	state = "countdown";
	until = time + seconds;
	has_last = false;
	title_tick();
}

void DumbWave::title_tick() {
	int64_t number = std::max((int64_t)1, (int64_t)std::ceil(until - time - 1e-8));
	if (!has_last || number != last_number) {
		has_last = true;
		last_number = number;
		Dictionary e;
		e["kind"] = "title";
		e["text"] = String::num_int64(number);
		emit(e);
	}
}

void DumbWave::start_wave() {
	cycle = py::floordiv(wave - 1, py::to_int(config["wave_count"]));
	state = "wave";
	row = ((Array)config["waves"])[pattern_wave() - 1];
	alive.clear();
	pending = issued = created = 0;
	int64_t total = quota();
	int64_t n = py::to_int(row["batch_count"]);
	groups.assign((size_t)n, 1);
	if (wave > py::to_int(config["wave_count"])) {
		Array pool = row["batch_sizes"];
		groups.clear();
		for (int64_t i = 0; i < pool.size(); i++) {
			groups.push_back(py::to_int(pool[i]));
		}
		int64_t sum = 0;
		for (int64_t g : groups) {
			sum += g;
		}
		int64_t remaining = total - sum;
		while (remaining > 0) {
			int64_t size = std::min(remaining, py::to_int(pool[rng.choice_index(pool.size())]));
			groups.push_back(size);
			remaining -= size;
		}
		rng.shuffle(groups);
	} else if (row.has("batch_sizes") && total == py::to_int(row["spawn_total"])) {
		Array pool = row["batch_sizes"];
		groups.clear();
		for (int64_t i = 0; i < pool.size(); i++) {
			groups.push_back(py::to_int(pool[i]));
		}
		rng.shuffle(groups);
	} else {
		for (int64_t i = 0; i < total - n; i++) {
			groups[(size_t)rng.randbelow((uint64_t)n)] += 1;
		}
	}
	group_index = 0;
	next_spawn = time + num(config["first_flash_delay_s"]);
	Dictionary t;
	t["kind"] = "title";
	t["text"] = "Wave " + String::num_int64(wave);
	if (config.has("wave_title")) {
		// In game only (fullrun_eub_gen.cpp writes it with retail_floors):
		// MEASURED (68 live EUB sessions, research/docs/MAPWORK_COMPARISON.md)
		// "Wave N of 3", as dumb_normal_wave's title_format
		t["text"] = String(config["wave_title"]).replace("{wave}", String::num_int64(wave)).replace("{count}", String::num_int64(py::to_int(config["wave_count"])));
	}
	emit(t);
	Dictionary s;
	s["kind"] = "wave_start";
	emit(s);
}

Array DumbWave::begin() {
	countdown(1, num(((Dictionary)((Array)config["waves"])[0])["countdown_s"]));
	return take();
}

Array DumbWave::step(double dt) {
	double end = time + dt;
	while (time < end - 1e-9) {
		if (state == "countdown") {
			title_tick();
			double number = pmax(1, std::ceil(until - time - 1e-8));
			double boundary = pmin(pmin(end, until), until - number + 1);
			time = pmax(time + pmin(1e-8, end - time), boundary);
			if (time >= until - 1e-8) {
				time = until;
				start_wave();
			}
		} else if (state == "wave") {
			while (group_index < groups.size() && next_spawn <= time + 1e-8) {
				int64_t amount = groups[group_index];
				group_index++;
				pending += amount;
				issued += amount;
				Dictionary e;
				e["kind"] = "spawn_batch";
				e["count"] = amount;
				emit(e);
				next_spawn += interval();
			}
			if (issued == quota() && !pending && alive.empty()) {
				Dictionary e;
				e["kind"] = "wave_clear";
				emit(e);
				if (wave >= py::to_int(config["wave_count"])) {
					Dictionary loop = config["loop"];
					if (!py::truthy(loop["enabled"])) {
						state = "done";
						Dictionary c;
						c["kind"] = "complete";
						emit(c);
						time = end;
						break;
					}
					countdown(wave + 1, num(loop["countdown_s"]));
				} else {
					countdown(wave + 1, num(((Dictionary)((Array)config["waves"])[wave])["countdown_s"]));
				}
				continue;
			}
			time = group_index < groups.size() ? pmin(end, next_spawn) : end;
		} else {
			time = end;
		}
	}
	return take();
}

Dictionary DumbWave::status() {
	Dictionary out;
	out["state"] = py::str(state);
	out["wave"] = wave;
	out["pattern_wave"] = pattern_wave();
	out["cycle"] = cycle + 1;
	out["spawned"] = created;
	out["pending"] = pending;
	out["alive"] = (int64_t)alive.size();
	out["quota"] = quota();
	if (wave) {
		char buffer[64];
		std::snprintf(buffer, sizeof buffer, "%.3f", interval());
		out["interval_s"] = std::strtod(buffer, nullptr);
	} else {
		out["interval_s"] = Variant();
	}
	return out;
}

} // namespace fullrun
