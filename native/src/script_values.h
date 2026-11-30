#pragma once

// GDScript's value conversions, for the retail_game.gd ports (helper A).
// MEASURED (Godot 4.7.1, HELPER_NOTES.md): String(x) takes only String,
// StringName and NodePath; int(x) / float(x) take int, float, bool, String
// and StringName; anything else is a script error, where a port answers null
// and the script answers.

#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <cmath>

namespace script_values {

inline bool str_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::STRING || t == godot::Variant::STRING_NAME || t == godot::Variant::NODE_PATH;
}
inline bool num_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::INT || t == godot::Variant::FLOAT || t == godot::Variant::BOOL || t == godot::Variant::STRING || t == godot::Variant::STRING_NAME;
}
// bool(x): MEASURED, only bool, int and float
inline bool bool_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::BOOL || t == godot::Variant::INT || t == godot::Variant::FLOAT;
}
inline double as_float(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::STRING || t == godot::Variant::STRING_NAME ? godot::String(v).to_float() : double(v);
}
inline int64_t as_int(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::STRING || t == godot::Variant::STRING_NAME ? godot::String(v).to_int() : int64_t(v);
}
inline godot::String num(int64_t n) { return godot::String::num_int64(n); }
// "%.0f" % x (Godot's sprintf: String::num(abs(x), 0), then the sign)
inline godot::String f0(double v) {
	const godot::String digits = godot::String::num(std::fabs(v), 0);
	return std::signbit(v) ? godot::String("-") + digits : digits;
}

} // namespace script_values
