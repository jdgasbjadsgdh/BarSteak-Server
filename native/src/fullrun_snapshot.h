#pragma once

// The reference's server-world mirror (localserver/world_snapshot.py) and the
// MOVE geometry it evaluates (localserver/maps/sc_boss/motion.py,
// NativeMotion), for the full-run port. The snapshot holds every object's
// Properties as Python-shaped values (`xmp_`, `move_` ...), applies decoded
// Delta messages exactly as WorldSnapshot.apply does, and answers
// properties_at / document as Python does -- the C++ keeps the arithmetic in
// Python's order and its rounding (half to even).

#include "fullrun_pb.h"
#include "fullrun_py.h"

#include <map>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fullrun {

struct Vec2d {
	double x = 0.0, y = 0.0;
};

// NativeMotion: one object's MOVE from an origin at a time.
class NativeMotion {
public:
	NativeMotion(double x, double y) : origin{ x, y } {}
	Vec2d origin;
	double at = 0.0;
	// the MOVE with its keys stripped of '_' (plain())
	Dictionary move;
	// position(at); `xi`/`yi`, when given, say whether each component is a
	// Python int (a finished move answers its target as the message gave it)
	Vec2d position(double when, bool *xi = nullptr, bool *yi = nullptr) const;
	void set(const Dictionary &new_move, double when, bool copy_move = true);
	void correct(const Variant &x, const Variant &y, double when);
};

// Which Python the arithmetic follows: 0 = reference.zip (every run but the
// Cathedral), 1 = sc_reference.zip, whose sc_boss/motion.py integrates an
// unaccelerated velocity on the wire's >>8 and grows spirals (ravel/rbvel,
// radiusbmp defaulting to radiusamp), and whose world_snapshot.py drops a
// property-only scalar ModifyProps and advances spiral radii. FullRunKernel
// sets it for each request from its run's map.
extern thread_local int motion_revision;

// motion.axis
double motion_axis(double origin, double velocity, double accel, double minimum, double maximum, double ms);
// world_snapshot.plain: keys with their trailing '_' removed
Variant plain(const Variant &value);
// math.radians / math.degrees as CPython multiplies
inline double radians(double x) { return x * (3.141592653589793 / 180.0); }
inline double degrees(double x) { return x * (180.0 / 3.141592653589793); }

// world_snapshot.decode_delta: a Delta's bytes to its values, strings as
// text but each messageval_ kept {raw: base64}.
Dictionary decode_delta(const Layouts &layouts, const godot::PackedByteArray &payload, std::string *error);
// the same text() pass over a message already decoded with raw strings
Variant delta_text(const Variant &value, const String &key = String());

// An insertion-ordered map, as Python's dict and OrderedDict keep keys.
template <typename K, typename V>
class OrderedMap {
public:
	std::vector<K> order;
	std::map<K, V> values;

	V *find(const K &k) {
		auto f = values.find(k);
		return f == values.end() ? nullptr : &f->second;
	}
	const V *find(const K &k) const {
		auto f = values.find(k);
		return f == values.end() ? nullptr : &f->second;
	}
	bool has(const K &k) const { return values.count(k) > 0; }
	size_t size() const { return values.size(); }
	// d[k] = v: a new key goes last, an existing one keeps its place
	V &set(const K &k, V v) {
		auto f = values.find(k);
		if (f == values.end()) {
			order.push_back(k);
			return values.emplace(k, std::move(v)).first->second;
		}
		f->second = std::move(v);
		return f->second;
	}
	bool pop(const K &k, V *out = nullptr) {
		auto f = values.find(k);
		if (f == values.end()) {
			return false;
		}
		if (out != nullptr) {
			*out = std::move(f->second);
		}
		values.erase(f);
		for (size_t i = 0; i < order.size(); i++) {
			if (order[i] == k) {
				order.erase(order.begin() + (std::ptrdiff_t)i);
				break;
			}
		}
		return true;
	}
	void move_to_end(const K &k) {
		for (size_t i = 0; i < order.size(); i++) {
			if (order[i] == k) {
				order.erase(order.begin() + (std::ptrdiff_t)i);
				order.push_back(k);
				return;
			}
		}
	}
	// popitem(last=False)
	void pop_first() {
		if (order.empty()) {
			return;
		}
		K k = order.front();
		order.erase(order.begin());
		values.erase(k);
	}
};

using ObjKey = std::pair<int64_t, int64_t>; // (owner world, objid)

class WorldSnapshot {
public:
	struct Object {
		Dictionary props;
		double born = 0.0, motion_at = 0.0, anim_at = 0.0, pose_at = 0.0;
		// origin / follow_position, and whether each component is a Python
		// int there (create() takes them from props; positions are floats)
		Vec2d origin;
		Vec2d follow_position;
		bool origin_xi = false, origin_yi = false, follow_xi = false, follow_yi = false;
	};

	WorldSnapshot(std::shared_ptr<Layouts> layouts, const Dictionary &document, int64_t max_objects = 16000);

	std::shared_ptr<Layouts> layouts;
	Dictionary template_document;
	double time = 0.0;
	int64_t revision = 0;
	int64_t max_objects;
	OrderedMap<ObjKey, Object> objects;
	OrderedMap<ObjKey, std::pair<double, Object>> retired;
	std::set<int64_t> unsupported;
	// SharedProperty number -> Properties field
	std::map<int64_t, String> properties;
	std::string error;

	void create(int64_t owner, int64_t objid, const Dictionary &props, double at);
	void apply(const Dictionary &message);
	void apply_bytes(const godot::PackedByteArray &payload);
	void advance(double dt);
	void retire(const ObjKey &key);
	const Object *recent_source(const ObjKey &key) const;
	Vec2d position(const ObjKey &key) const { return position_at(key, time, nullptr); }
	Vec2d position_at(const ObjKey &key, double at, const std::set<ObjKey> *seen) const;
	// position() and whether each component is a Python int
	Vec2d position_flags(const ObjKey &key, double at, const std::set<ObjKey> *seen, bool *xi, bool *yi) const;
	Dictionary properties_at(const ObjKey &key) const;
	Dictionary document(int64_t viewer_worldid);

	// waypoint_state: (position, index or -1, progress, start)
	struct WaypointState {
		Vec2d position;
		int64_t index = -1;
		double progress = 0.0;
		Vec2d start;
	};
	WaypointState waypoint_state(const Dictionary &waypoint, Vec2d origin, double elapsed, std::string *error) const;

	// MESSAGE_FIELDS: property number -> (field, type)
	static const std::map<int64_t, std::pair<const char *, const char *>> &message_fields();

private:
	bool last_xi = false, last_yi = false;
	Vec2d follow(const ObjKey &key, std::set<ObjKey> seen, std::map<ObjKey, std::pair<Vec2d, std::pair<bool, bool>>> &memo);
};

} // namespace fullrun
