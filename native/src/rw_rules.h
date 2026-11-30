#pragma once

// Lane W's copy of GDScript's rules for the values a port reads (gds_rules.h,
// helper B, MEASURED on Godot 4.7.1), kept to what compiles in the no-Godot
// tree (native/standalone/compat): no Variant::get_named, no Object. So
// `member` reads a Dictionary's key only; any other base is left to the
// script (a String, number, Array or Vector has no member of the names lane
// W reads, so the script stops there too; an Object would be read by the
// script and is never passed).
//   String(x)        String, StringName, NodePath only
//   int(x)/float(x)  int, float, bool, String, StringName (to_int/to_float)
//   bool(x)          bool, int, float only
//   x == "text"      null, String, StringName only; null gives false
//   var d: Dictionary = x   a Dictionary only
//   var a: Array = x        an Array or a packed array
//   for k in x       Dictionary keys, Array elements, String characters,
//                    int ranges (none for <= 0); an error for null, bool...
//   d.key            an error when the key is missing (String and
//                    StringName keys are one key)

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <cstdint>

namespace rw {

inline bool str_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::STRING || t == godot::Variant::STRING_NAME || t == godot::Variant::NODE_PATH;
}
inline bool is_text(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::STRING || t == godot::Variant::STRING_NAME;
}
inline bool num_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::INT || t == godot::Variant::FLOAT || t == godot::Variant::BOOL || is_text(v);
}
inline bool bool_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::BOOL || t == godot::Variant::INT || t == godot::Variant::FLOAT;
}
inline bool eq_ok(const godot::Variant &v) {
	return v.get_type() == godot::Variant::NIL || is_text(v);
}
inline bool eq_text(const godot::Variant &v, const char *text) {
	return is_text(v) && godot::String(v) == text;
}
inline bool is_dict(const godot::Variant &v) { return v.get_type() == godot::Variant::DICTIONARY; }
// int(x) for a num_ok value: a String through to_int()
inline int64_t as_int(const godot::Variant &v) {
	if (is_text(v)) return godot::String(v).to_int();
	if (v.get_type() == godot::Variant::FLOAT) return int64_t(double(v));
	if (v.get_type() == godot::Variant::BOOL) return bool(v) ? 1 : 0;
	return int64_t(v);
}
inline double as_float(const godot::Variant &v) {
	if (is_text(v)) return godot::String(v).to_float();
	if (v.get_type() == godot::Variant::BOOL) return bool(v) ? 1.0 : 0.0;
	return double(v);
}
// bool(x) for a bool_ok value
inline bool as_bool(const godot::Variant &v) {
	if (v.get_type() == godot::Variant::INT) return int64_t(v) != 0;
	if (v.get_type() == godot::Variant::FLOAT) return double(v) != 0.0;
	return bool(v);
}

// base.name of a Dictionary; false where the script stops (or the base is
// not a Dictionary: see above)
inline bool member(const godot::Variant &base, const char *name, godot::Variant &r_value) {
	if (base.get_type() != godot::Variant::DICTIONARY) return false;
	const godot::Dictionary d = base;
	const godot::String key = name;
	if (!d.has(key)) return false;
	r_value = d[key];
	return true;
}

// The values `for k in x` gives, for the forms a test can reach; false where
// the script would stop or the form is not handled (the script answers)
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
		case godot::Variant::FLOAT:
			// for k in 2.5 counts 0, 1, 2 (handled by the script); none for <= 0
			r_values = godot::Array();
			return double(v) <= 0.0;
		default:
			return false;
	}
}

// row[i] of an Array row
inline bool row_at(const godot::Variant &row, int64_t index, godot::Variant &r_value) {
	if (row.get_type() != godot::Variant::ARRAY) return false;
	const godot::Array values = row;
	if (index < 0 || index >= values.size()) return false;
	r_value = values[index];
	return true;
}

} // namespace rw
