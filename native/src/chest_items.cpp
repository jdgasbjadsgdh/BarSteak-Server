#include "chest_items.h"

#include "elite_key.h"
#include "new_player_tables.h"
#include "retail_character_write.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>

using namespace godot;

namespace {

// EgyPickup.Kind
enum Kind { HEALTH, AMMO, EC, BOOST, UC, KEY, SLOT };
const char *const KIND_NAMES[] = { "HEALTH", "AMMO", "EC", "BOOST", "UC", "KEY", "SLOT" };
const struct {
	int64_t amount;
	const char *clip;
} EC_CLIPS[] = { { 1, "loot-1ec" }, { 5, "loot-5ec" }, { 10, "loot-10ec" }, { 25, "loot-25ec" } },
  UC_CLIPS[] = { { 1, "loot-1uc" }, { 5, "loot-5uc" } },
  KEY_CLIPS[] = { { 2, "loot-cavekey" }, { 3, "loot-dumbkey" }, { 4, "loot-hulkkey" }, { 5, "loot-junglekey" }, { 6, "loot-labkey" },
	  { 7, "loot-citykey" }, { 15, "loot-unknownkey" }, { 16, "loot-mysteriouskey" } };
const char *const ELITE_KEY_CLIP = "loot-elitekey";
const char *const BOOST_CLIPS[][2] = { { "hp", "maxhealth" }, { "ammo", "maxammo" }, { "damage", "damage" }, { "armor", "armor" },
	{ "speed", "mspeed" }, { "jump", "jheight" }, { "crit_chance", "critchance" }, { "crit_damage", "critmult" } };
const char *const SUPER_STAT = "super";

template <typename T, size_t N>
const char *amount_clip(const T (&rows)[N], int64_t amount) {
	for (const T &row : rows) {
		if (row.amount == amount) return row.clip;
	}
	return nullptr;
}

// GDScript's int(x) (MEASURED 2026-11-22, Godot 4.7.1): an int, float
// (truncated), bool or String/StringName (String.to_int); anything else has no
// constructor and stops the script
bool read_int(const Variant &v, int64_t &r_out) {
	switch (v.get_type()) {
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::BOOL:
			r_out = int64_t(v);
			return true;
		case Variant::STRING:
		case Variant::STRING_NAME:
			r_out = String(v).to_int();
			return true;
		default:
			return false;
	}
}

// String(x) (MEASURED as above): a String, StringName or NodePath only
bool read_string(const Variant &v, String &r_out) {
	switch (v.get_type()) {
		case Variant::STRING:
		case Variant::STRING_NAME:
		case Variant::NODE_PATH:
			r_out = String(v);
			return true;
		default:
			return false;
	}
}

} // namespace

Dictionary ChestItems::tables() {
	Dictionary kind, clips, ec, uc, keys, boosts;
	for (int64_t i = 0; i < 7; ++i) kind[KIND_NAMES[i]] = i;
	clips[int64_t(HEALTH)] = "loot-health1";
	clips[int64_t(AMMO)] = "loot-ammo";
	clips[int64_t(SLOT)] = "loot-impslot1";
	for (const auto &row : EC_CLIPS) ec[row.amount] = row.clip;
	for (const auto &row : UC_CLIPS) uc[row.amount] = row.clip;
	for (const auto &row : KEY_CLIPS) keys[row.amount] = row.clip;
	for (const auto &row : BOOST_CLIPS) boosts[row[0]] = row[1];
	Dictionary out;
	out["kind"] = kind;
	out["clips"] = clips;
	out["ec_clips"] = ec;
	out["uc_clips"] = uc;
	out["key_clips"] = keys;
	out["elite_key_clip"] = ELITE_KEY_CLIP;
	out["boost_clips"] = boosts;
	out["super_stat"] = SUPER_STAT;
	return out;
}

Variant ChestItems::pickup_clip(const Dictionary &spec) {
	// MissionDrops.make
	int64_t kind = HEALTH, ec = 1, uc = 1, tier = 1, zone = 2;
	String boost;
	if (!read_int(spec.get("kind", int64_t(HEALTH)), kind)) return Variant();
	if (kind == EC && !read_int(spec.get("amount", int64_t(1)), ec)) return Variant();
	if (kind == UC && !read_int(spec.get("amount", int64_t(1)), uc)) return Variant();
	if (!read_string(spec.get("key", "hp"), boost)) return Variant();
	if (!read_int(spec.get("tier", int64_t(1)), tier)) return Variant();
	if (!read_int(spec.get("zone", int64_t(2)), zone)) return Variant();
	// EgyPickup.clip_name
	if (kind == EC) {
		const char *clip = amount_clip(EC_CLIPS, ec);
		return String(clip ? clip : "loot-1ec");
	}
	if (kind == UC) {
		const char *clip = amount_clip(UC_CLIPS, uc);
		return String(clip ? clip : "loot-1uc");
	}
	if (kind == KEY) {
		const char *clip = amount_clip(KEY_CLIPS, zone);
		if (!clip && zone == EliteKey::zone()) return String(ELITE_KEY_CLIP);
		return String(clip ? clip : "loot-unknownkey");
	}
	if (kind == BOOST) {
		String stem = "maxhealth";
		for (const auto &row : BOOST_CLIPS) {
			if (boost == row[0]) stem = row[1];
		}
		return String("loot-") + stem + String::num_int64(std::clamp<int64_t>(tier, 1, 5));
	}
	if (kind == HEALTH) return String("loot-health1");
	if (kind == AMMO) return String("loot-ammo");
	if (kind == SLOT) return String("loot-impslot1");
	return Variant(); // CLIPS[kind]: no such key
}

int64_t ChestItems::clip_type(const String &clip, const Dictionary &names, const Dictionary &clip_types) {
	const int64_t type = names.get(clip.to_lower().replace(" ", "_"), int64_t(0));
	return type > 0 ? type : int64_t(clip_types.get(clip, int64_t(0)));
}

Variant ChestItems::chest_items(const Array &contents, const Dictionary &names, const Dictionary &clip_types, const Dictionary &steps) {
	const Dictionary tables = NewPlayerTables::model_tables();
	Array items;
	for (int64_t i = 0; i < contents.size(); ++i) {
		// for spec: Dictionary in chest.contents
		if (contents[i].get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary spec = contents[i];
		Dictionary native;
		if (spec.has("gear")) {
			// _native_gear(spec.gear): the item's record (slot -1), {} for none
			const Variant record = RetailCharacterWrite::plain_item(spec["gear"], -1, names, steps, tables);
			if (record.get_type() != Variant::DICTIONARY) return Variant();
			native = record;
		} else if (spec.has("native")) {
			// (spec.native as Dictionary).duplicate(true)
			if (spec["native"].get_type() != Variant::DICTIONARY) return Variant();
			native = Dictionary(spec["native"]).duplicate(true);
		} else {
			String key;
			if (!read_string(spec.get("key", String()), key)) return Variant();
			if (key == SUPER_STAT) {
				native["type"] = int64_t(-1);
				native["super"] = true;
			} else {
				const Variant clip = pickup_clip(spec);
				if (clip.get_type() != Variant::STRING) return Variant();
				native["type"] = clip_type(clip, names, clip_types);
			}
		}
		int64_t type = 0;
		if (!read_int(native.get("type", int64_t(0)), type)) return Variant();
		if (type > 0 || native.get("super", false).booleanize()) items.append(native);
	}
	return items;
}

Variant ChestItems::key_items(const Array &zones, const Dictionary &names, const Dictionary &clip_types) {
	Array out;
	for (int64_t i = 0; i < zones.size(); ++i) {
		int64_t zone = 0;
		if (!read_int(zones[i], zone)) return Variant();
		Dictionary spec;
		spec["kind"] = int64_t(KEY);
		spec["zone"] = zone;
		const int64_t type = clip_type(pickup_clip(spec), names, clip_types);
		if (type <= 0) continue;
		Dictionary item;
		item["type"] = type;
		out.append(item);
	}
	return out;
}

void ChestItems::_bind_methods() {
	const char *cls = "ChestItems";
	ClassDB::bind_static_method(cls, D_METHOD("tables"), &ChestItems::tables);
	ClassDB::bind_static_method(cls, D_METHOD("pickup_clip", "spec"), &ChestItems::pickup_clip);
	ClassDB::bind_static_method(cls, D_METHOD("clip_type", "clip", "names", "clip_types"), &ChestItems::clip_type);
	ClassDB::bind_static_method(cls, D_METHOD("chest_items", "contents", "names", "clip_types", "steps"), &ChestItems::chest_items);
	ClassDB::bind_static_method(cls, D_METHOD("key_items", "zones", "names", "clip_types"), &ChestItems::key_items);
}
