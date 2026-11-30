#pragma once

// MEASURED (2026-11-22, tools/dumb_boss_native_verify): a script's const
// Dictionary is read-only, and its operator[] returns one shared slot, so a
// Variant& from one lookup is overwritten by the next. Copy a value out (or
// use .get) before looking up another.
//
// Shared helpers of lane MB's mission ports (port-missions-b, 2026-11-22):
// the standalone missions' controllers (game/scripts/missions/ice_*, cave_*,
// dumb_*, lab_*, sc_bonesaw, sc_patriarch) moved to native classes that keep
// the script's own state shapes (Dictionaries and Arrays of the same keys and
// Variant types), so the fields the adapters and tools read stay readable as
// properties, events come out as the script builds them, and the engine's
// own RandomNumberGenerator makes the same draws. Engine-free but for Variant
// and RandomNumberGenerator (both in native/standalone/compat).
//
// The arithmetic is the script's, in its order: GDScript floats are doubles,
// and the build turns contraction off (SConstruct -ffp-contract=off), so a
// C++ expression written in the script's order rounds as the script does.

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <cmath>
#include <cstdint>
#include <limits>

namespace mb {

constexpr double INF = std::numeric_limits<double>::infinity();

// Godot's clampf / minf / maxf (Math::clamp, MIN, MAX)
inline double clampf(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double minf(double a, double b) { return a < b ? a : b; }
inline double maxf(double a, double b) { return a > b ? a : b; }
inline int64_t mini(int64_t a, int64_t b) { return a < b ? a : b; }
inline int64_t maxi(int64_t a, int64_t b) { return a > b ? a : b; }
// GDScript round(): half away from zero
inline double round(double v) { return std::round(v); }
// GDScript's sin and cos: libm's, one call each. MEASURED (2026-11-22,
// tools/sc_bonesaw_native_verify): clang fuses a sin and a cos of one
// argument into __sincos_stret, whose sin can differ from libm's sin in the
// last bit; kept out of line so no two calls meet.
#if defined(_MSC_VER)
#define MB_NOINLINE __declspec(noinline)
#else
#define MB_NOINLINE __attribute__((noinline))
#endif
MB_NOINLINE inline double sin(double x) { return std::sin(x); }
MB_NOINLINE inline double cos(double x) { return std::cos(x); }

// Vector2(a, b).length(): real_t (float) components
inline double vlength(double a, double b) {
	const float x = float(a), y = float(b);
	return double(std::sqrt(x * x + y * y));
}

// Vector2(a0, a1).distance_to(Vector2(b0, b1)): real_t (float) components
inline double vdist(double a0, double a1, double b0, double b1) {
	const float ax = float(a0), ay = float(a1), bx = float(b0), by = float(b1);
	return double(std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)));
}

// float(x) for the numbers a controller keeps (int, float, bool)
inline double f(const godot::Variant &v) { return double(v); }
inline int64_t i(const godot::Variant &v) { return int64_t(v); }

// d.get(k, fallback)
inline godot::Variant get(const godot::Dictionary &d, const godot::Variant &k, const godot::Variant &fallback = godot::Variant()) {
	return d.get(k, fallback);
}

// [a, b] and [a, b, c, d] of doubles
inline godot::Array pair(double a, double b) {
	godot::Array out;
	out.push_back(a);
	out.push_back(b);
	return out;
}
inline godot::Array quad(double a, double b, double c, double d) {
	godot::Array out;
	out.push_back(a);
	out.push_back(b);
	out.push_back(c);
	out.push_back(d);
	return out;
}

// A controller's emit(kind, fields): a deep copy of the fields, then "kind"
// and "at" (so the fields' keys come first, as the script's).
inline void emit(godot::Array &events, double time, const char *kind, const godot::Dictionary &fields = godot::Dictionary()) {
	godot::Dictionary e = fields.duplicate(true);
	e["kind"] = kind;
	e["at"] = time;
	events.push_back(e);
}

// The pack's rect(p): [xmp, ymp, wmp, hmp] / 256 (client px), each through
// int() first.
inline godot::Array rect(const godot::Dictionary &p) {
	return quad(double(int64_t(p.get("xmp", (int64_t)0))) / 256.0, double(int64_t(p.get("ymp", (int64_t)0))) / 256.0,
			double(int64_t(p.get("wmp", (int64_t)0))) / 256.0, double(int64_t(p.get("hmp", (int64_t)0))) / 256.0);
}

// overlap(a, b) of [x, y, w, h] rects, with the r4 sessions' 0.001 slack
inline bool overlap(double ax, double ay, double aw, double ah, const godot::Array &b) {
	const double bx = b[0], by = b[1], bw = b[2], bh = b[3];
	return ax < bx + bw - 0.001 && ax + aw > bx + 0.001 && ay < by + bh - 0.001 && ay + ah > by + 0.001;
}

// WorldData.ints_script: integral finite floats below 9e15 become ints,
// through Dictionaries and Arrays (new containers, key order kept)
inline godot::Variant ints(const godot::Variant &value) {
	switch (value.get_type()) {
		case godot::Variant::DICTIONARY: {
			const godot::Dictionary src = value;
			godot::Dictionary d;
			const godot::Array keys = src.keys();
			for (int64_t n = 0; n < keys.size(); n++) {
				d[keys[n]] = ints(src[keys[n]]);
			}
			return d;
		}
		case godot::Variant::ARRAY: {
			const godot::Array src = value;
			godot::Array a;
			for (int64_t n = 0; n < src.size(); n++) {
				a.push_back(ints(src[n]));
			}
			return a;
		}
		case godot::Variant::FLOAT: {
			const double v = value;
			if (std::isfinite(v) && v == std::floor(v) && std::fabs(v) < 9.0e15) {
				return int64_t(v);
			}
			return value;
		}
		default:
			return value;
	}
}

} // namespace mb

// A field the script's controller keeps, readable and writable as a property
// of the same name (its accessors are prefixed so they never meet a method
// of the script's, such as set_players).
#define MB_FIELD(T, name)                        \
	T name{};                                    \
	T _mbget_##name() const { return name; }     \
	void _mbset_##name(const T &v) { name = v; }

#define MB_BIND(cls, vtype, name)                                                                \
	godot::ClassDB::bind_method(godot::D_METHOD("_mbget_" #name), &cls::_mbget_##name);         \
	godot::ClassDB::bind_method(godot::D_METHOD("_mbset_" #name, "value"), &cls::_mbset_##name); \
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::vtype, #name), "_mbset_" #name, "_mbget_" #name);

// A field of any Variant type (null included)
#define MB_BIND_VAR(cls, name)                                                                   \
	godot::ClassDB::bind_method(godot::D_METHOD("_mbget_" #name), &cls::_mbget_##name);         \
	godot::ClassDB::bind_method(godot::D_METHOD("_mbset_" #name, "value"), &cls::_mbset_##name); \
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::NIL, #name, godot::PROPERTY_HINT_NONE, "",     \
						 godot::PROPERTY_USAGE_DEFAULT | godot::PROPERTY_USAGE_NIL_IS_VARIANT),              \
			"_mbset_" #name, "_mbget_" #name);
