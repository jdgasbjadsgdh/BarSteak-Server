#pragma once

// GDScript value rules for the items/player lane's ports (IP modules), on top
// of player_stats_values.h (psv: int()/float()/bool()/String() acceptance,
// MEASURED there). Engine-free but for Variant itself, so the standalone
// server compiles them unchanged.

#include "player_stats_values.h"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <cmath>
#include <cstdint>

namespace ipv {

inline bool is_dict(const godot::Variant &v) { return v.get_type() == godot::Variant::DICTIONARY; }
inline bool is_array(const godot::Variant &v) { return v.get_type() == godot::Variant::ARRAY; }
inline bool is_packed(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t >= godot::Variant::PACKED_BYTE_ARRAY && t < godot::Variant::VARIANT_MAX;
}

// row[index] of an Array row; false where the script would stop
inline bool row_at(const godot::Variant &row, int64_t index, godot::Variant &r_value) {
	if (row.get_type() != godot::Variant::ARRAY) return false;
	const godot::Array values = row;
	if (index < 0 || index >= values.size()) return false;
	r_value = values[index];
	return true;
}

// The values `for x in v` gives: a Dictionary's keys, an Array's or packed
// array's elements, a String's characters, an int's or float's range (none
// for <= 0). False where the script would stop (null, bool, Object, ...) or
// for a form not handled here (a vector): the caller defers to the script.
inline bool iterate(const godot::Variant &v, godot::Array &r_values) {
	switch (v.get_type()) {
		case godot::Variant::DICTIONARY:
			r_values = godot::Dictionary(v).keys();
			return true;
		case godot::Variant::ARRAY:
			r_values = v;
			return true;
		case godot::Variant::STRING: {
			const godot::String text = v;
			r_values = godot::Array();
			for (int64_t i = 0; i < text.length(); ++i) r_values.append(text.substr(i, 1));
			return true;
		}
		case godot::Variant::INT: {
			const int64_t n = v;
			if (n > 4096) return false;
			r_values = godot::Array();
			for (int64_t i = 0; i < n; ++i) r_values.append(i);
			return true;
		}
		case godot::Variant::FLOAT: {
			// 0.0, 1.0, ... below it (none for <= 0)
			const double n = v;
			if (n > 4096.0) return false;
			r_values = godot::Array();
			for (double i = 0.0; i < n; i += 1.0) r_values.append(i);
			return true;
		}
		default:
			if (is_packed(v)) {
				r_values = godot::Array(v);
				return true;
			}
			return false;
	}
}

// Math::is_equal_approx (Godot 4.7 core/math/math_funcs.h), CMP_EPSILON 1e-5
inline bool is_equal_approx(double a, double b) {
	if (a == b) return true;
	double tolerance = 0.00001 * std::fabs(a);
	if (tolerance < 0.00001) tolerance = 0.00001;
	return std::fabs(a - b) < tolerance;
}

// roundi / roundf (Math::round is std::round)
inline int64_t roundi(double x) { return int64_t(std::round(x)); }

// clampi(x, lo, hi): Godot's CLAMP, x < lo ? lo : (x > hi ? hi : x)
inline int64_t clampi(int64_t x, int64_t lo, int64_t hi) { return x < lo ? lo : (x > hi ? hi : x); }

} // namespace ipv
