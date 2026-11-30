#pragma once

// Lane MA (port-missions-a): a mission's fields by name, from either its
// GDScript object (the Godot build: `self`) or a plain Dictionary holding
// the same names (an engine-free host such as native/standalone, where
// Object::get/set have no script behind them). Nested holders (a mission's
// `pack`) may be either too.
//
// The plain form: the mission's own Dictionaries and Arrays go in as they
// are (the native code changes them in place, as it does the script's), the
// scalars as values; the native code writes the scalars it moves back into
// the Dictionary (room_time, phase, the id counters...), and the host keeps
// them from there. Keys are Strings, as the GDScript field names.

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>

namespace ma {

// a usable holder: a Dictionary, or a live Object
inline bool holder_ok(const godot::Variant &holder) {
	if (holder.get_type() == godot::Variant::DICTIONARY) return true;
	return holder.get_type() == godot::Variant::OBJECT && (godot::Object *)holder != nullptr;
}

// holder.key (null when the holder has no such field)
inline godot::Variant field(const godot::Variant &holder, const char *key) {
	if (holder.get_type() == godot::Variant::DICTIONARY) {
		godot::Dictionary d = holder;
		return d.get(godot::String(key), godot::Variant());
	}
	if (holder.get_type() == godot::Variant::OBJECT) {
		godot::Object *o = holder;
		if (o != nullptr) return o->get(key);
	}
	return godot::Variant();
}

// holder.key = value
inline void set_field(const godot::Variant &holder, const char *key, const godot::Variant &value) {
	if (holder.get_type() == godot::Variant::DICTIONARY) {
		godot::Dictionary d = holder;
		d[godot::String(key)] = value;
		return;
	}
	if (holder.get_type() == godot::Variant::OBJECT) {
		godot::Object *o = holder;
		if (o != nullptr) o->set(key, value);
	}
}

// `x != null` for a field that holds an object in the Godot build (the
// mission's _host) and true (or anything non-null) in the plain form
inline bool present(const godot::Variant &v) {
	if (v.get_type() == godot::Variant::OBJECT) return (godot::Object *)v != nullptr;
	if (v.get_type() == godot::Variant::BOOL) return (bool)v;
	return v.get_type() != godot::Variant::NIL;
}

// x[i] as Variant::get_indexed reads it. The standalone compat layer has no
// get_indexed, so there it covers what a plain host holds (Arrays, packed
// number arrays, Vector2/Vector2i); any other type reads as not valid there.
inline godot::Variant index(const godot::Variant &x, int64_t i, bool &valid, bool &oob) {
	valid = true;
	oob = false;
	auto pick = [&](int64_t size, auto get) -> godot::Variant {
		int64_t j = i < 0 ? i + size : i;
		if (j < 0 || j >= size) {
			oob = true;
			return godot::Variant();
		}
		return get(j);
	};
	switch (x.get_type()) {
		case godot::Variant::ARRAY: {
			godot::Array a = x;
			return pick(a.size(), [&](int64_t j) { return godot::Variant(a[j]); });
		}
		case godot::Variant::PACKED_FLOAT64_ARRAY: {
			godot::PackedFloat64Array a = x;
			return pick(a.size(), [&](int64_t j) { return godot::Variant(a[j]); });
		}
		case godot::Variant::PACKED_FLOAT32_ARRAY: {
			godot::PackedFloat32Array a = x;
			return pick(a.size(), [&](int64_t j) { return godot::Variant((double)a[j]); });
		}
		case godot::Variant::PACKED_INT64_ARRAY: {
			godot::PackedInt64Array a = x;
			return pick(a.size(), [&](int64_t j) { return godot::Variant(a[j]); });
		}
		case godot::Variant::PACKED_INT32_ARRAY: {
			godot::PackedInt32Array a = x;
			return pick(a.size(), [&](int64_t j) { return godot::Variant((int64_t)a[j]); });
		}
		case godot::Variant::VECTOR2: {
			godot::Vector2 v = x;
			if (i == 0 || i == 1) return godot::Variant((double)v[i]);
			oob = true;
			return godot::Variant();
		}
		case godot::Variant::VECTOR2I: {
			godot::Vector2i v = x;
			if (i == 0 || i == 1) return godot::Variant((int64_t)v[i]);
			oob = true;
			return godot::Variant();
		}
		default:
			valid = false;
			return godot::Variant();
	}
}

} // namespace ma
