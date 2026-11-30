#pragma once

// GDScript's value conversions, for the player_stats.gd ports (PlayerSaveShape
// and the modules after it). MEASURED (Godot 4.7.1, headless, a probe script
// with a Logger counting errors per expression):
// - String(x) takes only String, StringName and NodePath; anything else
//   (null, int, float, bool, Array) is a runtime error.
// - int(x) / float(x) take int, float, bool, String and StringName. A float
//   becomes an int by the C++ cast (int(2.9) 2, int(-2.9) -2); a String by
//   to_int / to_float ("12abc" 12, "1e3" 13, "abc" 0.0).
// - bool(x) takes only bool, int and float (bool("x") is an error).
// - `x as Dictionary` and `var d: Dictionary = x` are errors unless x is a
//   Dictionary (null included). `var a: Array = x` also takes packed arrays.
// - `x is Array` is true for typed arrays and false for packed arrays.
// - `x == "text"` is an error unless x is null, String or StringName;
//   `x in [...]` never is.
// A function that hits one of these errors returns its return type's default
// and its caller carries on, so the native ports answer null there and the
// script reference runs instead.

#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace psv {

inline bool is_text(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::STRING || t == godot::Variant::STRING_NAME;
}

// int(x) / float(x) without an error
inline bool num_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::INT || t == godot::Variant::FLOAT || t == godot::Variant::BOOL || is_text(v);
}
inline int64_t as_int(const godot::Variant &v) { return is_text(v) ? godot::String(v).to_int() : int64_t(v); }
inline double as_float(const godot::Variant &v) { return is_text(v) ? godot::String(v).to_float() : double(v); }

// typeof(x) in [TYPE_INT, TYPE_FLOAT]
inline bool is_number(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::INT || t == godot::Variant::FLOAT;
}

// bool(x) without an error
inline bool bool_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::BOOL || t == godot::Variant::INT || t == godot::Variant::FLOAT;
}

// String(x) without an error
inline bool string_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::STRING || t == godot::Variant::STRING_NAME || t == godot::Variant::NODE_PATH;
}
inline godot::String as_string(const godot::Variant &v) {
	return v.get_type() == godot::Variant::NODE_PATH ? godot::String(godot::NodePath(v)) : godot::String(v);
}

} // namespace psv
