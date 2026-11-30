#include "fullrun_snapshot.h"

#include <cmath>
#include <cstring>
#include <algorithm>

#include <godot_cpp/templates/hash_map.hpp>

using namespace godot;

namespace fullrun {

namespace {

// a Python number as a double
inline double num(const Variant &v, double fallback = 0.0) {
	switch (v.get_type()) {
		case Variant::INT: return (double)(int64_t)v;
		case Variant::FLOAT: return (double)v;
		case Variant::BOOL: return (bool)v ? 1.0 : 0.0;
		default: return fallback;
	}
}

inline bool is_int(const Variant &v) {
	return v.get_type() == Variant::INT || v.get_type() == Variant::BOOL;
}

inline Dictionary dict_of(const Variant &v) {
	return v.get_type() == Variant::DICTIONARY ? (Dictionary)v : Dictionary();
}

// one lookup (and one key String) per read; has + [] did both twice
inline Variant dget(const Dictionary &d, const char *key, const Variant &fallback = Variant()) {
	return d.get(String(key), fallback);
}
inline Variant dget(const Dictionary &d, const String &key, const Variant &fallback = Variant()) {
	return d.get(key, fallback);
}

// isqrt
int64_t isqrt(int64_t n) {
	if (n <= 0) {
		return 0;
	}
	int64_t x = (int64_t)std::sqrt((double)n);
	while (x * x > n) {
		x--;
	}
	while ((x + 1) * (x + 1) <= n) {
		x++;
	}
	return x;
}

} // namespace

// --- motion ----------------------------------------------------------------------------

thread_local int motion_revision = 0;

double motion_axis(double origin, double velocity, double accel, double minimum, double maximum, double ms) {
	if (motion_revision >= 1 && accel == 0.0) {
		return origin + (double)(((int64_t)velocity) >> 8) * ms;
	}
	double end = velocity + accel * ms;
	bool limited = end < minimum || end > maximum;
	double limit = end < minimum ? minimum : maximum;
	if (limited && accel != 0.0) {
		double before = std::max(0.0, std::min(ms, (limit - velocity) / accel));
		return origin + (velocity * before + .5 * accel * before * before + limit * (ms - before)) / 256.;
	}
	return origin + (velocity * ms + .5 * accel * ms * ms) / 256.;
}

Vec2d NativeMotion::position(double when, bool *xi_out, bool *yi_out) const {
	bool dummy_x, dummy_y;
	bool &xi = xi_out != nullptr ? *xi_out : dummy_x;
	bool &yi = yi_out != nullptr ? *yi_out : dummy_y;
	xi = yi = false; // NativeMotion.__init__ takes float(x), float(y)
	double ms = std::max(0., (when - at) * 1000.);
	double x = origin.x, y = origin.y;
	const Dictionary &m = move;
	if (py::truthy(dget(m, "vel"))) {
		Dictionary v = m["vel"];
		return { motion_axis(x, num(dget(v, "xvel", 0)), num(dget(v, "xaccel", 0)), num(dget(v, "minxvel", -INFINITY)),
						 num(dget(v, "maxxvel", INFINITY)), ms),
			motion_axis(y, num(dget(v, "yvel", 0)), num(dget(v, "yaccel", 0)), num(dget(v, "minyvel", -INFINITY)),
					num(dget(v, "maxyvel", INFINITY)), ms) };
	}
	if (py::truthy(dget(m, "elliptical"))) {
		Dictionary e = m["elliptical"];
		double rad = (ms + num(dget(e, "pos", 0))) * 2 * 3.141592653589793 / std::max(1.0, num(dget(e, "period", 10000)));
		double angle = radians(num(dget(e, "angle", 0)));
		double ra = num(dget(e, "radiusamp", 0)), rb = num(dget(e, "radiusbmp", 0));
		if (motion_revision >= 1) {
			ra += num(dget(e, "ravel", 0)) * ms;
			rb = (e.has("radiusbmp") ? num(e["radiusbmp"]) : num(dget(e, "radiusamp", 0))) + num(dget(e, "rbvel", 0)) * ms;
		}
		double a = ra * std::cos(rad);
		double b = rb * std::sin(rad);
		return { num(dget(e, "xmp", x)) + a * std::cos(angle) - b * std::sin(angle),
			num(dget(e, "ymp", y)) + a * std::sin(angle) + b * std::cos(angle) };
	}
	Dictionary waypoint = py::truthy(dget(m, "waypoint")) ? (Dictionary)m["waypoint"] : Dictionary();
	Array points;
	if (py::truthy(dget(waypoint, "points"))) {
		points = waypoint["points"];
	} else if (py::truthy(dget(m, "to"))) {
		points.push_back(m["to"]);
	}
	double total = 0;
	for (int64_t i = 0; i < points.size(); i++) {
		total += std::max(1.0, num(dget(points[i], "dt", 1)));
	}
	if (total != 0 && py::truthy(dget(waypoint, "loop"))) {
		ms = py::mod(ms, total);
	}
	if (py::truthy(dget(m, "to"))) {
		Dictionary p = m["to"];
		ms += num(dget(p, "pos", 0));
		if (py::truthy(dget(p, "start"))) {
			Dictionary s = p["start"];
			if (s.has("xmp")) {
				xi = is_int(s["xmp"]);
			}
			if (s.has("ymp")) {
				yi = is_int(s["ymp"]);
			}
			x = num(dget(s, "xmp", x));
			y = num(dget(s, "ymp", y));
		}
	}
	for (int64_t i = 0; i < points.size(); i++) {
		Dictionary p = points[i];
		double dt = std::max(1.0, num(dget(p, "dt", 1)));
		double tx = num(dget(p, "xmp", x)), ty = num(dget(p, "ymp", y));
		bool txi = p.has("xmp") ? is_int(p["xmp"]) : xi;
		bool tyi = p.has("ymp") ? is_int(p["ymp"]) : yi;
		if (ms < dt) {
			double f = ms / dt;
			xi = yi = false;
			return { x + (tx - x) * f, y + (ty - y) * f };
		}
		ms -= dt;
		x = tx;
		y = ty;
		xi = txi;
		yi = tyi;
	}
	return { x, y };
}

void NativeMotion::set(const Dictionary &new_move, double when, bool copy_move) {
	origin = position(when);
	at = when;
	move = copy_move ? (Dictionary)py::deepcopy(new_move) : new_move;
}

void NativeMotion::correct(const Variant &x, const Variant &y, double when) {
	Vec2d old = position(when);
	origin = { x.get_type() == Variant::NIL ? old.x : num(x), y.get_type() == Variant::NIL ? old.y : num(y) };
	at = when;
	move = Dictionary();
}

namespace {
// `key` without its trailing underscores ("xmp_" -> "xmp"), remembered: the
// same few dozen field names, stripped for every position read (MEASURED
// 2026-11-11, SC lag session). Never freed, like N(). One table a thread: an
// insert may rehash, and rooms' kernels may read positions on several threads
// (main session, 2026-11-22).
const String &plain_key(const String &key) {
	static thread_local HashMap<String, String> *known = new HashMap<String, String>();
	const String *found = known->getptr(key);
	if (found != nullptr) {
		return *found;
	}
	String k = key;
	while (k.ends_with("_")) {
		k = k.substr(0, k.length() - 1);
	}
	return known->insert(key, k)->value;
}
} // namespace

Variant plain(const Variant &value) {
	if (value.get_type() == Variant::DICTIONARY) {
		Dictionary in = value, out;
		Array keys = in.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			out[plain_key(keys[i])] = plain(in[keys[i]]);
		}
		return out;
	}
	if (value.get_type() == Variant::ARRAY) {
		Array in = value, out;
		for (int64_t i = 0; i < in.size(); i++) {
			out.push_back(plain(in[i]));
		}
		return out;
	}
	return value;
}

// --- decode_delta --------------------------------------------------------------------

Variant delta_text(const Variant &value, const String &key) {
	if (value.get_type() == Variant::DICTIONARY) {
		Dictionary in = value;
		if (in.size() == 1 && in.has("raw")) {
			if (key == "messageval_") {
				return value;
			}
			std::vector<uint8_t> raw = py::b64decode(in["raw"]);
			return String::utf8((const char *)raw.data(), (int64_t)raw.size());
		}
		Dictionary out;
		Array keys = in.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			out[keys[i]] = delta_text(in[keys[i]], keys[i]);
		}
		return out;
	}
	if (value.get_type() == Variant::ARRAY) {
		Array in = value, out;
		for (int64_t i = 0; i < in.size(); i++) {
			out.push_back(delta_text(in[i], key));
		}
		return out;
	}
	return value;
}

Dictionary decode_delta(const Layouts &layouts, const PackedByteArray &payload, std::string *error) {
	return delta_text(layouts.decode("Delta", payload, true, error));
}

// --- WorldSnapshot ---------------------------------------------------------------------

const std::map<int64_t, std::pair<const char *, const char *>> &WorldSnapshot::message_fields() {
	static const std::map<int64_t, std::pair<const char *, const char *>> fields = {
		{ 23, { "playerdata_", "PlayerData" } },
		{ 26, { "interactdescription_", "InteractDescription" } },
		{ 41, { "move_", "Properties_Move" } },
		{ 42, { "move_to", "Linear" } },
		{ 44, { "drawmods_", "DrawMods" } },
		{ 49, { "animprops_", "AnimationProperties" } },
		{ 52, { "interactreaction_", "Reaction" } },
		{ 53, { "triggerreaction_", "Reaction" } },
	};
	return fields;
}

namespace {

// a Vec2d whose components are each a Python int or float
struct PyPair {
	double x = 0, y = 0;
	bool xi = false, yi = false;
};

} // namespace

WorldSnapshot::WorldSnapshot(std::shared_ptr<Layouts> p_layouts, const Dictionary &document, int64_t p_max_objects) :
		layouts(std::move(p_layouts)), max_objects(p_max_objects) {
	template_document = py::deepcopy(document);
	std::set<std::string> fields;
	Array field_rows = dict_of(layouts->types["Properties"])["fields"];
	for (int64_t i = 0; i < field_rows.size(); i++) {
		fields.insert(py::utf8(((Dictionary)field_rows[i])["name"]));
	}
	static const std::map<std::string, std::string> aliases = {
		{ "DISPLAY_NAME", "displayname" }, { "IDESCRIPTION", "interactdescription" },
		{ "IREACTION", "interactreaction" }, { "TREACTION", "triggerreaction" }
	};
	Dictionary shared = layouts->enums["SharedProperty"];
	Array names = shared.keys();
	for (int64_t i = 0; i < names.size(); i++) {
		std::string name = py::utf8(names[i]);
		std::string stem = name;
		size_t at = stem.find("PROPERTY_");
		while (at != std::string::npos) {
			stem.erase(at, 9);
			at = stem.find("PROPERTY_");
		}
		auto alias = aliases.find(stem);
		std::string field;
		if (alias != aliases.end()) {
			field = alias->second;
		} else {
			field = stem;
			for (char &c : field) {
				c = (char)tolower((unsigned char)c);
			}
		}
		field += "_";
		if (fields.count(field)) {
			properties[(int64_t)shared[names[i]]] = py::str(field);
		}
	}
	Dictionary state = dict_of(dget(document, "worldstate_", Dictionary()));
	Array worlds;
	worlds.push_back(dget(state, "serverworld_", Dictionary()));
	Array clients = dget(state, "clientworld_", Array());
	for (int64_t i = 0; i < clients.size(); i++) {
		worlds.push_back(clients[i]);
	}
	for (int64_t i = 0; i < worlds.size(); i++) {
		Dictionary world = worlds[i];
		Variant owner = dget(world, "ownerid_");
		if (owner.get_type() == Variant::NIL) {
			continue;
		}
		Array objs = dget(world, "obj_", Array());
		for (int64_t j = 0; j < objs.size(); j++) {
			Dictionary obj = objs[j];
			create((int64_t)owner, (int64_t)obj["objid_"], dict_of(dget(obj, "props_", Dictionary())), 0.);
		}
	}
}

void WorldSnapshot::create(int64_t owner, int64_t objid, const Dictionary &props, double at) {
	ObjKey key{ owner, objid };
	retired.pop(key);
	if (!objects.has(key) && (int64_t)objects.size() >= max_objects) {
		error = "SnapshotObjectLimit";
		return;
	}
	Object obj;
	obj.props = py::deepcopy(props);
	obj.born = obj.motion_at = obj.anim_at = obj.pose_at = at;
	obj.origin = { num(dget(props, "xmp_", 0)), num(dget(props, "ymp_", 0)) };
	obj.origin_xi = is_int(dget(props, "xmp_", 0));
	obj.origin_yi = is_int(dget(props, "ymp_", 0));
	obj.follow_position = obj.origin;
	obj.follow_xi = obj.origin_xi;
	obj.follow_yi = obj.origin_yi;
	objects.set(key, obj);
}

void WorldSnapshot::apply(const Dictionary &message) {
	Dictionary update = dict_of(dget(message, "worldupdate_"));
	if (update.is_empty()) {
		return;
	}
	int64_t owner = (int64_t)update["worldid_"];
	Array general = dget(update, "generalupdates_", Array());
	for (int64_t i = 0; i < general.size(); i++) {
		Dictionary row = general[i];
		double at = time + num(dget(row, "offset_", 0)) / 1000.;
		if (row.has("create_")) {
			Dictionary value = row["create_"];
			create(owner, (int64_t)value["objid_"], dict_of(dget(value, "props_", Dictionary())), at);
		}
		if (row.has("destroy_")) {
			Dictionary value = row["destroy_"];
			int64_t target = (int64_t)dget(value, "ownerid_", owner);
			if (target == 0) {
				target = owner;
			}
			retire({ target, (int64_t)value["objid_"] });
		}
		if (row.has("damage_")) {
			Dictionary value = row["damage_"];
			int64_t target = (int64_t)dget(value, "ownerid_", owner);
			if (target == 0) {
				target = owner;
			}
			Object *obj = objects.find({ target, (int64_t)value["objid_"] });
			if (obj != nullptr && obj->props.has("hitpoints_")) {
				obj->props["hitpoints_"] = std::max((int64_t)0, (int64_t)obj->props["hitpoints_"] - (int64_t)dget(value, "val_", 0));
			}
		}
	}
	Array updates = dget(update, "objectupdates_", Array());
	for (int64_t i = 0; i < updates.size(); i++) {
		Dictionary row = updates[i];
		ObjKey key{ owner, (int64_t)row["objid_"] };
		Object *obj = objects.find(key);
		if (obj == nullptr) {
			continue;
		}
		double at = time + num(dget(row, "offset_", 0)) / 1000.;
		Dictionary modify = dict_of(dget(row, "modifyprops_"));
		// The object's position before this update, read only for the
		// updates below that use it (a move-to, a move_ set or cleared, an
		// xmp_/ymp_ write) and still before any of them changes the object.
		// Most updates (hit points, animations, poses) did not use it, and
		// the read was ~19 % of applying an SC step's delta (MEASURED
		// 2026-11-16, ESC run, 8 players over 6 rooms). Same values.
		bool needs_current = row.has("movetoxmp_") || row.has("movetoymp_");
		if (!needs_current && !modify.is_empty()) {
			int64_t number = (int64_t)modify["property_"];
			auto message_field = message_fields().find(number);
			if (message_field != message_fields().end()) {
				needs_current = number == 42 || String(message_field->second.first) == "move_";
			} else {
				auto field_of = properties.find(number);
				needs_current = field_of != properties.end() && (field_of->second == "xmp_" || field_of->second == "ymp_");
			}
		}
		bool cxi = false, cyi = false;
		Vec2d current{ 0., 0. };
		if (needs_current) {
			current = position_flags(key, at, nullptr, &cxi, &cyi);
		}
		if (!modify.is_empty()) {
			int64_t number = (int64_t)modify["property_"];
			auto field_of = properties.find(number);
			auto message_field = message_fields().find(number);
			if (message_field != message_fields().end() && motion_revision >= 1
					&& !modify.has("messageval_") && !modify.has("intval_") && !modify.has("boolval_") && !modify.has("stringval_")) {
				// sc_reference world_snapshot.py (sc_run's revision): "A
				// property-only ModifyProps is the native clear operation.
				// Freeze motion at this update's clock so revisiting the room
				// cannot restart the old path." -- the field goes, and a cleared
				// move_ leaves the object where it stands. The older reference
				// raises SnapshotMessagePropertyMissing here (below), which
				// stopped the Cathedral mid-run (USER-REPORTED 2026-11-04,
				// "game runtime stopped" while doing SC).
				String field = number == 42 ? String("move_") : message_field->second.first;
				obj->props.erase(field);
				if (field == "move_") {
					obj->props["xmp_"] = py::round(current.x);
					obj->props["ymp_"] = py::round(current.y);
					obj->origin = current;
					obj->origin_xi = cxi;
					obj->origin_yi = cyi;
					obj->motion_at = at;
					obj->follow_position = current;
					obj->follow_xi = cxi;
					obj->follow_yi = cyi;
				} else if (field == "animprops_") {
					obj->anim_at = at;
				}
			} else if (message_field != message_fields().end()) {
				String field = message_field->second.first;
				Variant encoded = dget(modify, "messageval_");
				Variant raw = encoded.get_type() == Variant::DICTIONARY ? dget(encoded, "raw") : encoded;
				if (raw.get_type() == Variant::NIL) {
					error = "SnapshotMessagePropertyMissing";
					return;
				}
				std::vector<uint8_t> bytes = py::b64decode(raw);
				PackedByteArray blob;
				blob.resize((int64_t)bytes.size());
				if (!bytes.empty()) {
					memcpy(blob.ptrw(), bytes.data(), bytes.size());
				}
				Variant value = layouts->decode(message_field->second.second, blob, false, &error);
				if (number == 42) {
					Dictionary wrapped;
					wrapped["to_"] = value;
					value = wrapped;
					field = "move_";
				}
				obj->props[field] = value;
				if (field == "move_") {
					obj->origin = current;
					obj->origin_xi = cxi;
					obj->origin_yi = cyi;
					obj->motion_at = at;
					obj->follow_position = current;
					obj->follow_xi = cxi;
					obj->follow_yi = cyi;
				} else if (field == "animprops_") {
					obj->anim_at = at;
				}
			} else if (field_of != properties.end()) {
				String field = field_of->second;
				bool found = false;
				for (const char *payload : { "intval_", "boolval_", "stringval_" }) {
					if (modify.has(payload)) {
						obj->props[field] = modify[payload];
						found = true;
						break;
					}
				}
				if (!found && motion_revision >= 1) {
					obj->props.erase(field);
				}
				if (field == "pose_" || field == "posetime_") {
					obj->pose_at = at;
				}
				if (field == "pose_") {
					obj->props["posetime_"] = (int64_t)0;
				}
				if (field == "lifetime_") {
					obj->born = at;
				}
				if (field == "xmp_" || field == "ymp_") {
					Variant px = dget(obj->props, "xmp_");
					Variant py_ = dget(obj->props, "ymp_");
					obj->origin = { px.get_type() == Variant::NIL ? current.x : num(px),
						py_.get_type() == Variant::NIL ? current.y : num(py_) };
					obj->origin_xi = px.get_type() == Variant::NIL ? cxi : is_int(px);
					obj->origin_yi = py_.get_type() == Variant::NIL ? cyi : is_int(py_);
					obj->motion_at = at;
					obj->props.erase("move_");
				}
			} else if (number == 2 || number == 5 || number == 3 || number == 6 || number == 8 || number == 10) {
				const char *target = number == 2 || number == 3 ? "xmp_" : number == 5 || number == 6 ? "ymp_" : number == 8 ? "wmp_" : "hmp_";
				int64_t value = (int64_t)dget(modify, "intval_", 0) * 256;
				if (number == 3 || number == 6) {
					value -= py::floordiv((int64_t)dget(obj->props, number == 3 ? "wmp_" : "hmp_", 0), (int64_t)2);
				}
				obj->props[target] = value;
			} else {
				unsupported.insert(number);
			}
		}
		if (row.has("movetoxmp_") || row.has("movetoymp_")) {
			Variant ex = row.has("movetoxmp_") ? row["movetoxmp_"] : (cxi ? Variant((int64_t)current.x) : Variant(current.x));
			Variant ey = row.has("movetoymp_") ? row["movetoymp_"] : (cyi ? Variant((int64_t)current.y) : Variant(current.y));
			Dictionary start;
			start["xmp_"] = cxi ? Variant((int64_t)current.x) : Variant(current.x);
			start["ymp_"] = cyi ? Variant((int64_t)current.y) : Variant(current.y);
			Dictionary to;
			to["xmp_"] = ex;
			to["ymp_"] = ey;
			to["dt_"] = std::max((int64_t)1, (int64_t)dget(row, "movetodt_", 1));
			to["pos_"] = (int64_t)0;
			to["start_"] = start;
			Dictionary move;
			move["to_"] = to;
			obj->props["move_"] = move;
			obj->origin = current;
			obj->origin_xi = cxi;
			obj->origin_yi = cyi;
			obj->motion_at = at;
		}
	}
	revision += 1;
	if (num(dget(update, "dt_", 0)) > 0) {
		advance(num(update["dt_"]) / 1000.);
	}
}

void WorldSnapshot::apply_bytes(const PackedByteArray &payload) {
	apply(decode_delta(*layouts, payload, &error));
}

void WorldSnapshot::advance(double dt) {
	if (objects.size() <= 1) {
		Object *entry = objects.order.empty() ? nullptr : objects.find(objects.order.front());
		Dictionary move = entry != nullptr ? dict_of(dget(entry->props, "move_")) : Dictionary();
		if (move.is_empty() || (!move.has("to_") && !move.has("follow_"))) {
			time += dt;
			if (entry != nullptr) {
				ObjKey key = objects.order.front();
				double life = num(dget(entry->props, "lifetime_", 0));
				if (life > 0 && (time - entry->born) * 1000 >= life) {
					retire(key);
				}
			}
			if (retired.size() <= 1) {
				if (!retired.order.empty()) {
					ObjKey k = retired.order.front();
					if (time - retired.find(k)->first > 2) {
						retired.pop(k);
					}
				}
			} else {
				std::vector<ObjKey> keys = retired.order;
				for (const ObjKey &k : keys) {
					if (time - retired.find(k)->first > 2) {
						retired.pop(k);
					}
				}
			}
			return;
		}
	}
	time += dt;
	// the keys read for every object below, built once per advance rather than
	// once per object and read (MEASURED 2026-11-10, SC lag session: a
	// Cathedral room's ~1,000 objects, every kernel step). Same reads.
	const String k_move("move_"), k_to("to_"), k_dt("dt_"), k_pos("pos_"), k_follow("follow_"), k_lifetime("lifetime_");
	// One pass over the objects ends the moves that are over and notes, in
	// the objects' order, the followers and the expired; then the followers
	// follow and the expired retire, as the three passes this was did. Each
	// row's move_ is final once its own turn is done (nothing else here
	// writes it), and no step before the retirements touches a lifetime_ or
	// birth, so the notes are what those passes read. MEASURED 2026-11-16
	// (ESC run, 8 players over 6 rooms): advance was ~5 % of the host's main
	// thread, a Dictionary read per object per pass.
	std::vector<ObjKey> keys = objects.order;
	std::vector<ObjKey> followers, expired;
	for (const ObjKey &key : keys) {
		Object *obj = objects.find(key);
		if (obj == nullptr) {
			continue;
		}
		double life = num(dget(obj->props, k_lifetime, 0));
		if (life > 0 && (time - obj->born) * 1000 >= life) {
			expired.push_back(key);
		}
		// no move_ Dictionary with a to_ Dictionary: duration 0, nothing to
		// end (read without building the empty Dictionaries dict_of gave)
		Variant move_v = obj->props.get(k_move, Variant());
		if (move_v.get_type() != Variant::DICTIONARY) {
			continue;
		}
		Variant to_v = ((Dictionary)move_v).get(k_to, Variant());
		if (to_v.get_type() == Variant::DICTIONARY) {
			Dictionary point = to_v;
			double duration = num(dget(point, k_dt, 0));
			if (duration > 0 && (time - obj->motion_at) * 1000 + num(dget(point, k_pos, 0)) >= duration) {
				double end = obj->motion_at + std::max(0.0, duration - num(dget(point, k_pos, 0))) / 1000.;
				bool xi = false, yi = false;
				Vec2d position = position_flags(key, end, nullptr, &xi, &yi);
				obj->props.erase("move_");
				obj->props["xmp_"] = py::round(position.x);
				obj->props["ymp_"] = py::round(position.y);
				obj->origin = position;
				obj->origin_xi = xi;
				obj->origin_yi = yi;
				obj->motion_at = end;
				continue;
			}
		}
		if (((Dictionary)move_v).has(k_follow)) {
			followers.push_back(key);
		}
	}
	std::map<ObjKey, std::pair<Vec2d, std::pair<bool, bool>>> memo;
	for (const ObjKey &key : followers) {
		follow(key, std::set<ObjKey>(), memo);
	}
	for (const ObjKey &key : expired) {
		retire(key);
	}
	std::vector<ObjKey> old = retired.order;
	for (const ObjKey &k : old) {
		if (time - retired.find(k)->first > 2) {
			retired.pop(k);
		}
	}
}

Vec2d WorldSnapshot::follow(const ObjKey &key, std::set<ObjKey> seen, std::map<ObjKey, std::pair<Vec2d, std::pair<bool, bool>>> &memo) {
	auto m = memo.find(key);
	if (m != memo.end()) {
		last_xi = m->second.second.first;
		last_yi = m->second.second.second;
		return m->second.first;
	}
	Object *obj = objects.find(key);
	Dictionary move = dict_of(dget(obj->props, "move_", Dictionary()));
	Dictionary parent = dict_of(dget(move, "relativeto_", Dictionary()));
	int64_t world = (int64_t)dget(parent, "worldid_", key.first);
	ObjKey target{ world == 0 ? key.first : world, (int64_t)dget(parent, "objid_", 0) };
	if (!move.has("follow_") || !objects.has(target) || seen.count(key)) {
		return position_flags(key, time, nullptr, &last_xi, &last_yi);
	}
	std::set<ObjKey> deeper = seen;
	deeper.insert(key);
	Vec2d p = follow(target, deeper, memo);
	bool pxi = last_xi, pyi = last_yi;
	Vec2d old = obj->follow_position;
	bool oxi = obj->follow_xi, oyi = obj->follow_yi;
	// (int(v) >> 8): toward zero, then an arithmetic shift, which floors
	int64_t dx = (py::trunc(old.x) >> 8) - (py::trunc(p.x) >> 8);
	int64_t dy = (py::trunc(old.y) >> 8) - (py::trunc(p.y) >> 8);
	int64_t distance2 = dx * dx + dy * dy;
	int64_t maximum = std::max((int64_t)0, (int64_t)dget(dict_of(move["follow_"]), "maxdist_", 0));
	if (distance2 > maximum * maximum) {
		int64_t scale = py::floordiv(maximum << 10, std::max((int64_t)1, isqrt(distance2)));
		old = { p.x + (double)(py::trunc((double)(dx * scale) / 1024) * 256), p.y + (double)(py::trunc((double)(dy * scale) / 1024) * 256) };
		oxi = pxi;
		oyi = pyi;
	}
	obj->follow_position = old;
	obj->follow_xi = oxi;
	obj->follow_yi = oyi;
	memo[key] = { old, { oxi, oyi } };
	last_xi = oxi;
	last_yi = oyi;
	return old;
}

void WorldSnapshot::retire(const ObjKey &key) {
	Object row;
	if (objects.pop(key, &row)) {
		retired.set(key, { time, row });
		retired.move_to_end(key);
		while (retired.size() > 2048) {
			retired.pop_first();
		}
	}
}

const WorldSnapshot::Object *WorldSnapshot::recent_source(const ObjKey &key) const {
	const Object *row = objects.find(key);
	if (row != nullptr) {
		return row;
	}
	const auto *recent = retired.find(key);
	return recent != nullptr && time - recent->first <= 2 ? &recent->second : nullptr;
}

Vec2d WorldSnapshot::position_at(const ObjKey &key, double at, const std::set<ObjKey> *seen) const {
	bool xi, yi;
	return position_flags(key, at, seen, &xi, &yi);
}

// position(), with whether each component is a Python int
Vec2d WorldSnapshot::position_flags(const ObjKey &key, double at, const std::set<ObjKey> *seen_in, bool *xi, bool *yi) const {
	*xi = *yi = false;
	const Object *obj = objects.find(key);
	if (obj == nullptr) {
		return { 0., 0. };
	}
	if (seen_in != nullptr && seen_in->count(key)) {
		*xi = obj->origin_xi;
		*yi = obj->origin_yi;
		return obj->origin;
	}
	// The objects already on this path and this one, for a parent's or a lerp
	// target's position, built only then: most objects have neither, and the
	// set was copied for every position read (MEASURED 2026-11-11, SC lag
	// session: every object update of every kernel step).
	std::set<ObjKey> seen;
	bool seen_built = false;
	auto deeper = [&]() -> const std::set<ObjKey> * {
		if (!seen_built) {
			if (seen_in != nullptr) {
				seen = *seen_in;
			}
			seen.insert(key);
			seen_built = true;
		}
		return &seen;
	};
	const Dictionary &props = obj->props;
	Dictionary movement = dict_of(dget(props, "move_", Dictionary()));
	if (py::truthy(dget(movement, "follow_"))) {
		*xi = obj->follow_xi;
		*yi = obj->follow_yi;
		return obj->follow_position;
	}
	double elapsed = std::max(0., at - obj->motion_at);
	double ms = elapsed * 1000.;
	bool has_parent = false;
	ObjKey parent;
	Dictionary relative = dict_of(dget(movement, "relativeto_"));
	if (py::truthy(relative)) {
		int64_t world = (int64_t)dget(relative, "worldid_", key.first);
		parent = { world == 0 ? key.first : world, (int64_t)dget(relative, "objid_", 0) };
		has_parent = objects.has(parent);
	}
	Vec2d origin = obj->origin;
	bool oxi = obj->origin_xi, oyi = obj->origin_yi;
	if (has_parent) {
		bool pxi, pyi;
		Vec2d original_parent = position_flags(parent, obj->motion_at, deeper(), &pxi, &pyi);
		origin = { origin.x - original_parent.x, origin.y - original_parent.y };
		oxi = oxi && pxi;
		oyi = oyi && pyi;
	}
	if (py::truthy(dget(movement, "lerp_")) && has_parent) {
		Dictionary lerp = movement["lerp_"];
		Dictionary target_ref = dict_of(dget(lerp, "target_", Dictionary()));
		int64_t world = (int64_t)dget(target_ref, "worldid_", key.first);
		ObjKey target{ world == 0 ? key.first : world, (int64_t)dget(target_ref, "objid_", 0) };
		if (objects.has(target)) {
			bool a, b;
			Vec2d p = position_flags(parent, at, deeper(), &a, &b);
			Vec2d q = position_flags(target, at, deeper(), &a, &b);
			double amount = num(dget(lerp, "percentage_", 0)) / 100.;
			if (py::truthy(dget(lerp, "center_"))) {
				const Dictionary &pprops = objects.find(parent)->props;
				const Dictionary &qprops = objects.find(target)->props;
				p = { p.x + num(dget(pprops, "wmp_", 0)) / 2, p.y + num(dget(pprops, "hmp_", 0)) / 2 };
				q = { q.x + num(dget(qprops, "wmp_", 0)) / 2, q.y + num(dget(qprops, "hmp_", 0)) / 2 };
				return { p.x + (q.x - p.x) * amount - num(dget(props, "wmp_", 0)) / 2,
					p.y + (q.y - p.y) * amount - num(dget(props, "hmp_", 0)) / 2 };
			}
			return { p.x + (q.x - p.x) * amount, p.y + (q.y - p.y) * amount };
		}
	}
	NativeMotion model(origin.x, origin.y);
	// plain() of no movement is an empty Dictionary, as `move` already is
	if (!movement.is_empty()) {
		model.move = plain(movement);
	}
	bool lxi = false, lyi = false;
	Vec2d local = model.position(elapsed, &lxi, &lyi);
	if (py::truthy(dget(movement, "waypoint_"))) {
		std::string ignored;
		WaypointState w = waypoint_state(movement["waypoint_"], origin, ms, &ignored);
		local = w.position;
		// the cursor itself comes back when no point is under way
		lxi = w.index < 0 && w.position.x == origin.x && oxi;
		lyi = w.index < 0 && w.position.y == origin.y && oyi;
	}
	if (py::truthy(dget(movement, "sin_"))) {
		Dictionary s = movement["sin_"];
		double progress = num(dget(s, "pos_", 0)) + ms;
		double angle = radians(num(dget(s, "angle_", 0)));
		double period = std::max(1.0, num(dget(s, "period_", 1000)));
		int64_t velocity = (int64_t)dget(s, "vel_", 0);
		double travel = (double)(velocity >> 8) * progress;
		double phase = num(dget(s, "offset_", 0))
				+ (double)py::trunc((velocity != 0 ? travel / (period * 256) : progress / period) * 360);
		double wave = num(dget(s, "amp_", 0)) * std::sin(radians(phase));
		local = { num(dget(s, "xmp_", origin.x)) + travel * std::cos(angle) - wave * std::sin(angle),
			num(dget(s, "ymp_", origin.y)) + travel * std::sin(angle) + wave * std::cos(angle) };
		lxi = lyi = false;
	}
	if (has_parent) {
		bool pxi, pyi;
		Vec2d p = position_flags(parent, at, deeper(), &pxi, &pyi);
		local = { local.x + p.x, local.y + p.y };
		lxi = lxi && pxi;
		lyi = lyi && pyi;
	}
	*xi = lxi;
	*yi = lyi;
	return local;
}

WorldSnapshot::WaypointState WorldSnapshot::waypoint_state(const Dictionary &waypoint, Vec2d origin, double elapsed, std::string *error) const {
	Array points = dget(waypoint, "points_", Array());
	Vec2d cursor = origin;
	WaypointState out;
	if (points.is_empty()) {
		out.position = cursor;
		out.start = cursor;
		return out;
	}
	for (int turn = 0; turn < 2; turn++) {
		for (int64_t index = 0; index < points.size(); index++) {
			Dictionary point = points[index];
			Dictionary start_ref = turn == 0 ? dict_of(dget(point, "start_", Dictionary())) : Dictionary();
			Vec2d start = { num(dget(start_ref, "xmp_", cursor.x)), num(dget(start_ref, "ymp_", cursor.y)) };
			double duration = std::max(1.0, num(dget(point, "dt_", 1)));
			double progress = elapsed + (turn == 0 ? num(dget(point, "pos_", 0)) : 0.0);
			Vec2d target = { num(dget(point, "xmp_", cursor.x)), num(dget(point, "ymp_", cursor.y)) };
			if (progress < duration) {
				out.position = { start.x + (target.x - start.x) * progress / duration,
					start.y + (target.y - start.y) * progress / duration };
				out.index = index;
				out.progress = progress;
				out.start = start;
				return out;
			}
			elapsed = progress - duration;
			cursor = target;
		}
		if (!py::truthy(dget(waypoint, "loop_"))) {
			out.position = cursor;
			out.start = cursor;
			return out;
		}
		double total = 0;
		for (int64_t i = 0; i < points.size(); i++) {
			total += std::max(1.0, num(dget(points[i], "dt_", 1)));
		}
		elapsed = py::mod(elapsed, total);
	}
	if (error != nullptr) {
		*error = "SnapshotInvalidWaypoint";
	}
	return out;
}

Dictionary WorldSnapshot::properties_at(const ObjKey &key) const {
	const Object *obj = objects.find(key);
	Dictionary props = py::deepcopy(obj->props);
	Vec2d xy = position_at(key, time, nullptr);
	props["xmp_"] = py::round(xy.x);
	props["ymp_"] = py::round(xy.y);
	double age = std::max(0., time - obj->born) * 1000;
	if (num(dget(props, "lifetime_", 0)) > 0) {
		props["lifetime_"] = std::max((int64_t)1, py::round(num(props["lifetime_"]) - age));
	}
	if (props.has("posetime_")) {
		props["posetime_"] = (int64_t)props["posetime_"] + py::round(std::max(0., time - obj->pose_at) * 1000);
	}
	Variant animation_v = dget(props, "animprops_");
	if (py::truthy(animation_v)) {
		Dictionary animation = animation_v;
		int64_t elapsed = py::round(std::max(0., time - obj->anim_at) * 1000);
		animation["pos_"] = (int64_t)dget(animation, "pos_", 0) + elapsed;
		int64_t t = (int64_t)dget(animation, "time_", 0);
		if (py::truthy(dget(animation, "loop_")) && t > 0) {
			animation["pos_"] = py::mod((int64_t)animation["pos_"], t);
		} else if (t > 0 && (int64_t)animation["pos_"] >= t) {
			props.erase("animprops_");
		}
	}
	Variant movement_v = dget(props, "move_");
	if (py::truthy(movement_v)) {
		Dictionary movement = movement_v;
		int64_t elapsed = py::round(std::max(0., time - obj->motion_at) * 1000);
		if (movement.has("to_")) {
			Dictionary point = movement["to_"];
			Vec2d origin = obj->origin;
			Dictionary relative = dict_of(dget(movement, "relativeto_"));
			if (py::truthy(relative)) {
				int64_t world = (int64_t)dget(relative, "worldid_", key.first);
				ObjKey parent{ world == 0 ? key.first : world, (int64_t)dget(relative, "objid_", 0) };
				Vec2d p = position_at(parent, obj->motion_at, nullptr);
				origin = { origin.x - p.x, origin.y - p.y };
			}
			if (!point.has("start_")) {
				Dictionary start;
				start["xmp_"] = py::round(origin.x);
				start["ymp_"] = py::round(origin.y);
				point["start_"] = start;
			}
			point["pos_"] = (int64_t)dget(point, "pos_", 0) + elapsed;
		} else if (movement.has("vel_")) {
			Dictionary v = movement["vel_"];
			for (const char *axis : { "x", "y" }) {
				String a = axis;
				int64_t velocity = (int64_t)dget(v, a + "vel_", 0) + (int64_t)dget(v, a + "accel_", 0) * elapsed;
				int64_t lo = (int64_t)dget(v, "min" + a + "vel_", (int64_t)-2147483648LL);
				int64_t hi = (int64_t)dget(v, "max" + a + "vel_", (int64_t)2147483647LL);
				v[a + "vel_"] = std::max(lo, std::min(hi, velocity));
			}
		} else if (movement.has("waypoint_")) {
			Dictionary waypoint = movement["waypoint_"];
			Array points = dget(waypoint, "points_", Array());
			std::string ignored;
			WaypointState w = waypoint_state(waypoint, obj->origin, (double)elapsed, &ignored);
			if (w.index < 0) {
				props.erase("move_");
			} else {
				Array remaining;
				for (int64_t i = w.index; i < points.size(); i++) {
					remaining.push_back(points[i]);
				}
				if (py::truthy(dget(waypoint, "loop_"))) {
					for (int64_t i = 0; i < w.index; i++) {
						remaining.push_back(points[i]);
					}
				}
				for (int64_t i = 0; i < remaining.size(); i++) {
					Dictionary point = remaining[i];
					point.erase("pos_");
					point.erase("start_");
				}
				Dictionary first = remaining[0];
				first["pos_"] = py::round(w.progress);
				Dictionary start;
				start["xmp_"] = py::round(w.start.x);
				start["ymp_"] = py::round(w.start.y);
				first["start_"] = start;
				waypoint["points_"] = remaining;
			}
		} else if (movement.has("elliptical_")) {
			Dictionary e = movement["elliptical_"];
			e["pos_"] = (int64_t)dget(e, "pos_", 0) + elapsed;
			if (motion_revision >= 1 && (num(dget(e, "ravel_", 0)) != 0 || num(dget(e, "rbvel_", 0)) != 0)) {
				Variant a = dget(e, "radiusamp_", 0);
				Variant b = e.has("radiusbmp_") ? e["radiusbmp_"] : a;
				e["radiusamp_"] = py::round(num(a) + num(dget(e, "ravel_", 0)) * (double)elapsed);
				e["radiusbmp_"] = py::round(num(b) + num(dget(e, "rbvel_", 0)) * (double)elapsed);
			}
		} else if (movement.has("sin_")) {
			Dictionary s = movement["sin_"];
			s["pos_"] = (int64_t)dget(s, "pos_", 0) + elapsed;
		}
	}
	return props;
}

Dictionary WorldSnapshot::document(int64_t viewer_worldid) {
	if (!unsupported.empty() && error.empty()) {
		error = "SnapshotUnsupportedProperties";
	}
	Dictionary result = py::deepcopy(template_document);
	result["worldid_"] = viewer_worldid;
	Dictionary state = result["worldstate_"];
	Dictionary server = state["serverworld_"];
	int64_t server_owner = (int64_t)server["ownerid_"];
	std::vector<ObjKey> keys = objects.order;
	std::sort(keys.begin(), keys.end());
	Array objs;
	for (const ObjKey &key : keys) {
		if (key.first != server_owner) {
			continue;
		}
		Dictionary row;
		row["objid_"] = key.second;
		row["props_"] = properties_at(key);
		objs.push_back(row);
	}
	server["obj_"] = objs;
	state["clientworld_"] = Array();
	return result;
}

} // namespace fullrun
