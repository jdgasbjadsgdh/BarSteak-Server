#pragma once

// GDScript's own rules for the values a ported function reads, so a port can
// tell where the script would stop on a type error and answer null there
// (the script then answers, as HELPER_NOTES.md "Deferral answers" has it).
// MEASURED (Godot 4.7.1 headless, a Logger counting errors per call; helper
// B's probe, 2026-11-21):
//   String(x)        String, StringName (NodePath) only
//   int(x)/float(x)  int, float, bool, String, StringName; a String through
//                    to_int()/to_float() ("12abc" 12, "-7.9" -7, "abc" 0)
//   bool(x)          bool, int, float only (a String is an error)
//   x == "text"      null, String, StringName only; null gives false
//   if x / not x     any value, never an error
//   x.get(k, d)      a Dictionary only (an Object's get takes one argument)
//   var d: Dictionary = x   a Dictionary only
//   var a: Array = x / Array(x)   an Array or a packed array
//   x.is_empty()     String, StringName, Array, Dictionary, packed arrays
//   for k in x       Dictionary keys, Array/packed elements, String
//                    characters, int/float ranges (none for <= 0), Vector2;
//                    an error for null, bool, StringName, Object
//   x in array       never an error; "a" matches &"a", 1 does not match 1.0
//   d.key / o.prop   an error when the key or property is missing
//                    (Variant::get_named's valid flag is the same test)
// Engine-free but for Variant itself.

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <cstdint>

namespace gds {

inline bool str_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::STRING || t == godot::Variant::STRING_NAME || t == godot::Variant::NODE_PATH;
}
inline bool num_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::INT || t == godot::Variant::FLOAT || t == godot::Variant::BOOL || t == godot::Variant::STRING ||
			t == godot::Variant::STRING_NAME;
}
inline bool bool_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::BOOL || t == godot::Variant::INT || t == godot::Variant::FLOAT;
}
// x == "text" / x != "text"
inline bool eq_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::NIL || t == godot::Variant::STRING || t == godot::Variant::STRING_NAME;
}
inline bool is_text(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::STRING || t == godot::Variant::STRING_NAME;
}
inline bool is_dict(const godot::Variant &v) { return v.get_type() == godot::Variant::DICTIONARY; }
inline bool is_array(const godot::Variant &v) { return v.get_type() == godot::Variant::ARRAY; }
// var a: Array = x
inline bool array_ok(const godot::Variant &v) {
	const godot::Variant::Type t = v.get_type();
	return t == godot::Variant::ARRAY || (t >= godot::Variant::PACKED_BYTE_ARRAY && t < godot::Variant::VARIANT_MAX);
}

// as GDScript converts: a StringName through String (int(&"7") is 7)
inline int64_t as_int(const godot::Variant &v) {
	return is_text(v) ? godot::String(v).to_int() : int64_t(v);
}
inline double as_float(const godot::Variant &v) {
	return is_text(v) ? godot::String(v).to_float() : double(v);
}
// x == "text" for an eq_ok value (null is never equal)
inline bool eq_text(const godot::Variant &v, const char *text) {
	return is_text(v) && godot::String(v) == text;
}

// GDScript int arithmetic wraps at 64 bits
inline int64_t add(int64_t a, int64_t b) { return int64_t(uint64_t(a) + uint64_t(b)); }
inline int64_t sub(int64_t a, int64_t b) { return int64_t(uint64_t(a) - uint64_t(b)); }
inline int64_t mul(int64_t a, int64_t b) { return int64_t(uint64_t(a) * uint64_t(b)); }

// `for k in x` that runs no iteration and raises no error: an empty
// Dictionary, Array or String, an int <= 0, the float 0.0
inline bool loops_none(const godot::Variant &v) {
	switch (v.get_type()) {
		case godot::Variant::DICTIONARY:
			return godot::Dictionary(v).is_empty();
		case godot::Variant::ARRAY:
			return godot::Array(v).is_empty();
		case godot::Variant::STRING:
			return godot::String(v).is_empty();
		case godot::Variant::INT:
			return int64_t(v) <= 0;
		case godot::Variant::FLOAT:
			return double(v) == 0.0;
		default:
			return false;
	}
}

// The values `for k in x` gives, for the forms recipes use or a test can
// reach: a Dictionary's keys, an Array's elements, a String's characters, a
// small int's range. False where the script would stop (null, a bool, an
// Object...) or for a form not handled here: the script answers then.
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
			r_values = godot::Array();
			return double(v) == 0.0;
		default:
			return false;
	}
}

// row[i] of an Array row; false where the script would stop (not an Array
// here: the script answers) or the index is out of range
inline bool row_at(const godot::Variant &row, int64_t index, godot::Variant &r_value) {
	if (row.get_type() != godot::Variant::ARRAY) return false;
	const godot::Array values = row;
	if (index < 0 || index >= values.size()) return false;
	r_value = values[index];
	return true;
}

// base.name as GDScript reads it (a Dictionary's key, an Object's property);
// false where the script would raise an error
inline bool member(const godot::Variant &base, const char *name, godot::Variant &r_value) {
	if (base.get_type() == godot::Variant::OBJECT && base.get_validated_object() == nullptr) return false;
	bool valid = false;
	r_value = base.get_named(godot::StringName(name), valid);
	return valid;
}

// is_instance_valid(x): a live object (false for a freed one and anything else)
inline bool instance_valid(const godot::Variant &v) {
	return v.get_type() == godot::Variant::OBJECT && v.get_validated_object() != nullptr;
}

} // namespace gds
