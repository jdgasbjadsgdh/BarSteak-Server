#include "player_save_shape.h"

#include "player_stats_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

using namespace godot;

namespace {

enum Kind { TEXT, NUMBER, FLAG, DICT, LIST };

bool kind_ok(const Variant &v, Kind kind) {
	const Variant::Type t = v.get_type();
	switch (kind) {
		case TEXT: return t == Variant::STRING;
		case NUMBER: return t == Variant::INT || t == Variant::FLOAT;
		case FLAG: return t == Variant::BOOL || t == Variant::INT || t == Variant::FLOAT;
		case DICT: return t == Variant::DICTIONARY;
		case LIST: return t == Variant::ARRAY;
	}
	return false;
}

struct Field {
	const char *key;
	Kind kind;
};

// `kinds` in _save_shape_ok, in its order
const Field FIELDS[] = {
	{ "starting_profile_revision", TEXT },
	{ "player_name", TEXT },
	{ "level", NUMBER },
	{ "shell", TEXT },
	{ "last_combat_shell", TEXT },
	{ "shell_cosmetic", TEXT },
	{ "experience", NUMBER },
	{ "mission_completions", DICT },
	{ "shell_storage", LIST },
	{ "shell_cosmetics", DICT },
	{ "owned_skins", LIST },
	{ "ec", NUMBER },
	{ "uc", NUMBER },
	{ "implant_slot_unlocked", FLAG },
	{ "ironclad_joined", FLAG },
	{ "fabricator_joined", FLAG },
	{ "boost_filled", DICT },
	{ "shell_boost_filled", DICT },
	{ "shell_loadouts", DICT },
	{ "equipment", DICT },
	{ "inventory", LIST },
	{ "stash", DICT },
	{ "keys", DICT },
	{ "depository", DICT },
	{ "sc_open_until", NUMBER },
};

// data.get(key, {}) once the kinds loop has passed: a Dictionary, or absent
Dictionary dict_of(const Dictionary &data, const char *key) {
	const Variant value = data.get(String(key), Dictionary());
	return value.get_type() == Variant::DICTIONARY ? Dictionary(value) : Dictionary();
}

bool all_numbers(const Dictionary &d) {
	const Array values = d.values();
	for (int64_t i = 0; i < values.size(); ++i) {
		if (!psv::is_number(values[i])) return false;
	}
	return true;
}

} // namespace

Variant PlayerSaveShape::shape_ok(const Dictionary &data) {
	for (const Field &field : FIELDS) {
		const String key(field.key);
		if (data.has(key) && !kind_ok(data[key], field.kind)) return false;
	}
	if (!all_numbers(dict_of(data, "mission_completions"))) return false;
	// each shell's boosts, then the legacy `boost_filled`
	Array boosts = dict_of(data, "shell_boost_filled").values();
	boosts.append(data.get(String("boost_filled"), Dictionary()));
	for (int64_t i = 0; i < boosts.size(); ++i) {
		if (boosts[i].get_type() != Variant::DICTIONARY) return false;
		if (!all_numbers(Dictionary(boosts[i]))) return false;
	}
	const Array loadouts = dict_of(data, "shell_loadouts").values();
	for (int64_t i = 0; i < loadouts.size(); ++i) {
		if (loadouts[i].get_type() != Variant::DICTIONARY) return false;
		const Dictionary record = loadouts[i];
		if (record.get(String("equipment"), Dictionary()).get_type() != Variant::DICTIONARY) return false;
		if (record.get(String("inventory"), Array()).get_type() != Variant::ARRAY) return false;
	}
	const Array chests = dict_of(data, "stash").values();
	for (int64_t i = 0; i < chests.size(); ++i) {
		if (chests[i].get_type() != Variant::ARRAY) return false;
	}
	for (const char *name : { "keys", "depository" }) {
		const Dictionary counts = dict_of(data, name);
		const Array keys = counts.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			// `String(key).is_valid_int()`: a key that is not text stops the script
			if (!psv::string_ok(keys[i])) return Variant();
			if (!psv::as_string(keys[i]).is_valid_int() || !psv::is_number(counts[keys[i]])) return false;
		}
	}
	return true;
}

Variant PlayerSaveShape::int_keyed_for_save(const Dictionary &counts) {
	Dictionary saved;
	const Array keys = counts.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant value = counts[keys[i]];
		if (!psv::num_ok(keys[i]) || !psv::num_ok(value)) return Variant();
		saved[String::num_int64(psv::as_int(keys[i]))] = psv::as_int(value);
	}
	return saved;
}

Variant PlayerSaveShape::int_keyed_from_save(const Variant &saved) {
	Dictionary counts;
	if (saved.get_type() != Variant::DICTIONARY) return counts;
	const Dictionary source = saved;
	const Array keys = source.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant value = source[keys[i]];
		if (!psv::num_ok(keys[i]) || !psv::num_ok(value)) return Variant();
		counts[psv::as_int(keys[i])] = psv::as_int(value);
	}
	return counts;
}

Variant PlayerSaveShape::coerce_mods(const Variant &raw) {
	Dictionary out;
	if (raw.get_type() != Variant::DICTIONARY) return out;
	const Dictionary source = raw;
	const Array keys = source.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant value = source[keys[i]];
		if (!psv::string_ok(keys[i])) return Variant();
		if (value.get_type() == Variant::BOOL) {
			out[psv::as_string(keys[i])] = value;
		} else {
			if (!psv::num_ok(value)) return Variant();
			out[psv::as_string(keys[i])] = psv::as_int(value);
		}
	}
	return out;
}

Variant PlayerSaveShape::mods_equal(const Dictionary &a, const Dictionary &b) {
	if (a.size() != b.size()) return false;
	const Array keys = a.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (!b.has(keys[i])) return false;
		const Variant x = a[keys[i]], y = b[keys[i]];
		if (x.get_type() == Variant::BOOL || y.get_type() == Variant::BOOL) {
			if (!psv::bool_ok(x) || !psv::bool_ok(y)) return Variant();
			if (bool(x) != bool(y)) return false;
		} else {
			if (!psv::num_ok(x) || !psv::num_ok(y)) return Variant();
			if (psv::as_int(x) != psv::as_int(y)) return false;
		}
	}
	return true;
}

void PlayerSaveShape::_bind_methods() {
	ClassDB::bind_static_method("PlayerSaveShape", D_METHOD("shape_ok", "data"), &PlayerSaveShape::shape_ok);
	ClassDB::bind_static_method("PlayerSaveShape", D_METHOD("int_keyed_for_save", "counts"), &PlayerSaveShape::int_keyed_for_save);
	ClassDB::bind_static_method("PlayerSaveShape", D_METHOD("int_keyed_from_save", "saved"), &PlayerSaveShape::int_keyed_from_save);
	ClassDB::bind_static_method("PlayerSaveShape", D_METHOD("coerce_mods", "raw"), &PlayerSaveShape::coerce_mods);
	ClassDB::bind_static_method("PlayerSaveShape", D_METHOD("mods_equal", "a", "b"), &PlayerSaveShape::mods_equal);
}
