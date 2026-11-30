#include "new_player_tables.h"

#include "fullrun_wire.h"
#include "item_catalogue.h"
#include "item_data_rules.h"
#include "key_depository_rules.h"
#include "retail_item_codec.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <initializer_list>

using namespace godot;

namespace {

// player_stats.gd's boost tables: key, label, slots, step, base, kind
struct BoostRow {
	const char *key;
	const char *label;
	int64_t slots;
	double step;
	double base;
	const char *kind;
};
const BoostRow WILDFIRE_BOOSTS[] = { { "hp", "MAX HP", 5, 2.0, 80.0, "int" }, { "ammo", "AMMO", 1, 1.0, 4.0, "int" },
	{ "damage", "DAMAGE", 5, 2.0, 0.0, "int" }, { "armor", "ARMOR", 4, 1.0, 0.0, "int" }, { "speed", "SPEED", 5, 1.0, 22.0, "int" },
	{ "jump", "JUMP", 5, 1.0, 22.0, "int" }, { "crit_chance", "CRIT %", 4, 0.25, 0.0, "int" },
	{ "crit_damage", "CRIT X", 2, 0.2, 1.4, "critx" } };
const BoostRow DUSKWING_BOOSTS[] = { { "hp", "MAX HP", 5, 2.0, 50.0, "int" }, { "ammo", "AMMO", 1, 1.0, 3.0, "int" },
	{ "damage", "DAMAGE", 5, 2.0, 0.0, "int" }, { "armor", "ARMOR", 2, 1.0, 0.0, "int" }, { "speed", "SPEED", 5, 1.0, 30.0, "int" },
	{ "jump", "JUMP", 5, 1.0, 40.0, "int" }, { "crit_chance", "CRIT %", 6, 0.25, 0.0, "int" },
	{ "crit_damage", "CRIT X", 4, 0.2, 1.4, "critx" } };
const BoostRow IRONCLAD_BOOSTS[] = { { "hp", "MAX HP", 5, 2.0, 100.0, "int" }, { "ammo", "AMMO", 1, 1.0, 4.0, "int" },
	{ "damage", "DAMAGE", 5, 2.0, 0.0, "int" }, { "armor", "ARMOR", 6, 1.0, 0.0, "int" }, { "speed", "SPEED", 4, 1.0, 16.0, "int" },
	{ "jump", "JUMP", 4, 1.0, 20.0, "int" }, { "crit_chance", "CRIT %", 3, 0.25, 0.0, "int" },
	{ "crit_damage", "CRIT X", 2, 0.2, 1.4, "critx" } };
// SOURCE: Fabricator MK table, pinned in data/fabricator_reference.json.
const BoostRow FABRICATOR_BOOSTS[] = { { "hp", "MAX HP", 5, 2.0, 60.0, "int" }, { "ammo", "AMMO", 1, 1.0, 2.0, "int" },
	{ "damage", "DAMAGE", 5, 2.0, 0.0, "int" }, { "armor", "ARMOR", 3, 1.0, 0.0, "int" }, { "speed", "SPEED", 4, 1.0, 28.0, "int" },
	{ "jump", "JUMP", 5, 1.0, 30.0, "int" }, { "crit_chance", "CRIT %", 5, 0.25, 0.0, "int" },
	{ "crit_damage", "CRIT X", 3, 0.2, 1.4, "critx" } };

// retail_character.gd BOOST_FIELDS: boost -> [wire field, scale, offset]
const struct {
	const char *key, *field;
	double scale;
	int64_t offset;
} BOOST_FIELDS[] = { { "hp", "maxhitpoints", 1.0, 0 }, { "ammo", "maxammo", 1.0, 0 }, { "damage", "damagebonus", 1.0, 0 },
	{ "armor", "armor", 1.0, 0 }, { "speed", "walkspeed", 1.0, 50 }, { "jump", "jumpspeed", 1.0, 150 },
	{ "crit_chance", "critchance", 100.0, 0 }, { "crit_damage", "critmult", 100.0, 0 } };

// retail_character.gd ITEM_STATS, in its order (MEASURED and DECOMPILED there)
const struct {
	const char *key;
	int64_t stat;
} ITEM_STATS[] = { { "damage", 9 }, { "armor", 10 }, { "movement_speed", 11 }, { "jump_height", 12 }, { "range", 13 },
	{ "precision", 14 }, { "damage_bonus", 18 }, { "air_jumps", 8 }, { "air_dashes", 21 }, { "knockback_resistance", 22 },
	{ "ammo", 4 }, { "max_health", 2 }, { "penetrating", 32 }, { "bounces", 33 }, { "explosive", 34 }, { "incendiary", 35 },
	{ "shots", 36 }, { "speed", 37 }, { "lifetime", 38 }, { "seeking", 39 }, { "accel", 42 }, { "armor_pierce", 43 },
	{ "simultaneous", 45 }, { "secondary_subs", 46 }, { "barbed", 47 }, { "trisected", 48 }, { "leech", 50 },
	{ "extra_hit", 51 }, { "reflect", 52 }, { "shielded", 56 }, { "cooldown", 57 }, { "quick_shot", 55 }, { "move_time", 53 },
	{ "fire_speed", 55 }, { "air_warps", 21 }, { "air_blasts", 21 }, { "blasts", 36 }, { "lifetime_ms", 38 },
	{ "spin_time_ms", 53 }, { "plinks", 36 }, { "hammer_speed_bonus", 37 }, { "item_armor", 54 },
	{ "fabricator_shielded", 56 }, { "secondary_subobjects", 46 }, { "blockers", 36 }, { "bombs", 36 }, { "gravity", 49 } };

const char *const SHELL_TYPES[] = { "Wildfire", "Duskwing", "Ironclad", "Toaster", "Fabricator" }; // TYPES 1..5
const struct {
	int64_t slot;
	const char *name;
} SLOTS[] = { { 256, "main" }, { 512, "second" }, { 768, "special" }, { 1024, "body" }, { 1280, "mobility" }, { 1536, "implant" } };
const char *const STASH_KEYS[] = { "chest:960,487", "chest:1040,487", "chest:1120,487", "chest:1200,487", "chest:960,568",
	"chest:1040,568", "chest:1120,568", "chest:1200,568", "chest:1280,487", "chest:1280,568", "stash:10", "stash:11", "stash:12",
	"stash:13", "stash:14", "stash:15" };
const char *const DEFAULT_SHELL_STORAGE[] = { "Duskwing", "Ironclad", "Fabricator", "" };
const int64_t SHELL_STORAGE_CAPACITY = 4;
const int64_t BAYS = 5;
const int64_t NEW_PLAYER_KEYS = 5;
const int64_t MAX_LEVEL = 20; // PlayerStats.max_level's default
// mission_score.gd LEVEL_XP, MAX_XP and its MISSIONS' keys, in order
const int64_t LEVEL_XP[] = { 0, 50, 200, 400, 800, 1400, 2200, 3500, 5500, 8000, 12000, 18000, 26000, 38000, 55000, 80000,
	110000, 160000, 230000, 330000 };
const int64_t MAX_XP = 2147483647;
const char *const MISSIONS[] = { "efb", "fb", "ff", "eff", "efc", "fc", "evq", "vq", "eub", "ub", "est", "st", "hulk_normal",
	"egy", "etl", "tl", "sc", "sc_elite", "derelict" };
const char *const STARTING_PROFILE_KEYS[] = { "shell", "last_combat_shell", "shell_storage", "shell_loadouts",
	"shell_boost_filled", "boost_filled", "shell_cosmetic", "shell_cosmetics", "implant_slot_unlocked", "stash", "ec", "uc" };
const char *const STARTING_PROFILE_REVISION = "wildfire-20261016-1";
// player_stats.gd STOCK_KITS (each shell's stock kit)
const struct {
	const char *shell;
	const char *items[3];
} STOCK_KITS[] = { { "Wildfire", { "shotgun", "blast", "frag" } }, { "Duskwing", { "warp", "skein", "aesc" } },
	{ "Ironclad", { "sledge", "kyeser", "mantlet" } }, { "Fabricator", { "dancer", "antiphon", "macron" } } };
const char *const SLOT_KEYS[] = { "main", "second", "special", "mobility", "body", "implant" };

template <size_t N>
Array boost_table(const BoostRow (&rows)[N]) {
	Array out;
	for (const BoostRow &row : rows) {
		Dictionary entry;
		entry["key"] = row.key;
		entry["label"] = row.label;
		entry["slots"] = row.slots;
		entry["step"] = row.step;
		entry["base"] = row.base;
		entry["kind"] = row.kind;
		out.append(entry);
	}
	return out;
}

template <size_t N>
Array names_array(const char *const (&names)[N]) {
	Array out;
	for (const char *name : names) out.append(name);
	return out;
}

String name_key(const String &name) { return name.to_lower().replace(" ", "_"); }

} // namespace

Dictionary NewPlayerTables::catalogue_names(const Array &bundled, const Array &added) {
	Dictionary names;
	for (int64_t i = 0; i < bundled.size(); ++i) {
		const Dictionary value = fullrun::strip(bundled[i]);
		const String name = value.get("name", String()), vid = value.get("lootvid", String());
		const int64_t type = value.get("type", int64_t(0));
		names[name_key(name)] = type;
		if (!vid.is_empty()) names[vid] = type;
	}
	for (int64_t i = 0; i < added.size(); ++i) {
		const Dictionary value = fullrun::strip(added[i]);
		names[name_key(value.get("name", String()))] = value.get("type", int64_t(0));
	}
	return names;
}

int64_t NewPlayerTables::item_type(const Dictionary &fields, const Dictionary &names) {
	// RetailItemCodec::item_type: the item's own native type, else the
	// catalogue's for its name, its id, then its loot clip
	const Dictionary native_data = fields.get("native_data", Dictionary());
	int64_t type = native_data.get("type_", int64_t(0));
	if (type <= 0) type = names.get(name_key(fields.get("display_name", String())), int64_t(0));
	if (type == 0) type = names.get(name_key(fields.get("id", String())), int64_t(0));
	if (type == 0) {
		const String clip = ItemCatalogue::loot_clip(fields.get("id", String()));
		if (!clip.is_empty()) type = names.get(name_key(clip), int64_t(0));
	}
	return type;
}

Dictionary NewPlayerTables::tables(const Dictionary &names) {
	const Array prefixes = ItemDataRules::tables()["modifier_tier_prefix"];
	Dictionary items;
	const Array ids = ItemCatalogue::ids();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Dictionary base = ItemCatalogue::item(ids[i]);
		Array types;
		types.append(item_type(base, names));
		Dictionary probe = base.duplicate(true);
		for (int64_t carried = 1; carried < prefixes.size(); ++carried) {
			probe["display_name"] = String(prefixes[carried]) + String(" ") + String(base["display_name"]);
			types.append(item_type(probe, names));
		}
		const int64_t slot_type = base.get("slot_type", int64_t(0));
		Dictionary entry;
		entry["types"] = types;
		entry["slot"] = slot_type >= 0 && slot_type < 6 ? String(SLOT_KEYS[slot_type]) : String("main");
		entry["slot_type"] = slot_type;
		entry["usable_by"] = Array(PackedStringArray(base["usable_by"]));
		entry["modifier_specs"] = base["modifier_specs"];
		entry["forms"] = base["forms"];
		entry["applied"] = base["applied_modifiers"];
		items[ids[i]] = entry;
	}
	Dictionary boosts;
	boosts["Wildfire"] = boost_table(WILDFIRE_BOOSTS);
	boosts["Duskwing"] = boost_table(DUSKWING_BOOSTS);
	boosts["Ironclad"] = boost_table(IRONCLAD_BOOSTS);
	boosts["Fabricator"] = boost_table(FABRICATOR_BOOSTS);
	Dictionary boost_fields;
	for (const auto &row : BOOST_FIELDS) {
		Array entry;
		entry.append(row.field);
		entry.append(row.scale);
		entry.append(row.offset);
		boost_fields[row.key] = entry;
	}
	Dictionary item_stats;
	for (const auto &row : ITEM_STATS) item_stats[row.key] = row.stat;
	Dictionary types;
	for (int64_t i = 0; i < 5; ++i) types[i + 1] = SHELL_TYPES[i];
	Dictionary slots;
	for (const auto &row : SLOTS) slots[row.slot] = row.name;
	Array level_xp;
	for (const int64_t xp : LEVEL_XP) level_xp.append(xp);
	Dictionary stock;
	for (const auto &kit : STOCK_KITS) stock[kit.shell] = names_array(kit.items);
	Dictionary out;
	out["items"] = items;
	out["boosts"] = boosts;
	out["boost_fields"] = boost_fields;
	out["item_stats"] = item_stats;
	out["count_properties"] = ItemDataRules::tables()["count_modifier_properties"];
	out["types"] = types;
	out["slots"] = slots;
	out["stash_keys"] = names_array(STASH_KEYS);
	out["default_storage"] = names_array(DEFAULT_SHELL_STORAGE);
	out["storage_capacity"] = SHELL_STORAGE_CAPACITY;
	out["bays"] = BAYS;
	out["pillar_zones"] = KeyDepositoryRules::pillar_zones();
	out["new_player_keys"] = NEW_PLAYER_KEYS;
	out["max_level"] = MAX_LEVEL;
	out["level_xp"] = level_xp;
	out["max_xp"] = MAX_XP;
	out["missions"] = names_array(MISSIONS);
	out["starting_profile_keys"] = names_array(STARTING_PROFILE_KEYS);
	out["revision"] = STARTING_PROFILE_REVISION;
	out["stock"] = stock;
	return out;
}

Dictionary NewPlayerTables::type_index(const Dictionary &names) {
	Dictionary out;
	const Array ids = ItemCatalogue::ids();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const int64_t type = item_type(ItemCatalogue::item(ids[i]), names);
		if (type > 0) out[type] = ids[i];
	}
	return out;
}

Dictionary NewPlayerTables::roll_steps(const Dictionary &names) {
	Dictionary item_stats;
	for (const auto &row : ITEM_STATS) item_stats[row.key] = row.stat;
	const Array count_properties = ItemDataRules::tables()["count_modifier_properties"];
	const Dictionary index = type_index(names);
	Dictionary table;
	const Array types = index.keys();
	for (int64_t i = 0; i < types.size(); ++i) {
		const Dictionary base = ItemCatalogue::item(index[types[i]]);
		// _item_roll_steps(base): RetailItemCodec.roll_steps
		const Dictionary steps = RetailItemCodec::roll_steps(base["modifier_specs"], base["slot_type"], item_stats, count_properties);
		if (!steps.is_empty()) table[int64_t(types[i])] = steps;
	}
	return table;
}

Dictionary NewPlayerTables::model_tables() {
	Dictionary types, slots, boost_fields, item_stats, configs;
	for (int64_t i = 0; i < 5; ++i) types[i + 1] = SHELL_TYPES[i];
	for (const auto &row : SLOTS) slots[row.slot] = row.name;
	for (const auto &row : BOOST_FIELDS) {
		Array entry;
		entry.append(row.field);
		entry.append(row.scale);
		entry.append(row.offset);
		boost_fields[row.key] = entry;
	}
	for (const auto &row : ITEM_STATS) item_stats[row.key] = row.stat;
	configs["Wildfire"] = boost_table(WILDFIRE_BOOSTS);
	configs["Duskwing"] = boost_table(DUSKWING_BOOSTS);
	configs["Ironclad"] = boost_table(IRONCLAD_BOOSTS);
	configs["Fabricator"] = boost_table(FABRICATOR_BOOSTS);
	Array combat;
	for (const char *shell : { "Wildfire", "Duskwing", "Ironclad", "Fabricator" }) combat.append(shell);
	Dictionary out;
	out["types"] = types;
	out["slots"] = slots;
	out["boost_fields"] = boost_fields;
	out["item_stats"] = item_stats;
	out["stash_keys"] = names_array(STASH_KEYS);
	out["inventory_capacity"] = int64_t(8);
	out["combat_shells"] = combat;
	out["configs"] = configs;
	out["count_properties"] = ItemDataRules::tables()["count_modifier_properties"];
	out["bays"] = BAYS;
	// apply_save_data's (IP16)
	Array level_xp;
	for (const int64_t xp : LEVEL_XP) level_xp.append(xp);
	out["level_xp"] = level_xp;
	out["max_xp"] = MAX_XP;
	out["missions"] = names_array(MISSIONS);
	out["default_storage"] = names_array(DEFAULT_SHELL_STORAGE);
	out["storage_capacity"] = SHELL_STORAGE_CAPACITY;
	out["max_level"] = MAX_LEVEL;
	return out;
}

void NewPlayerTables::_bind_methods() {
	ClassDB::bind_static_method("NewPlayerTables", D_METHOD("catalogue_names", "bundled", "added"), &NewPlayerTables::catalogue_names);
	ClassDB::bind_static_method("NewPlayerTables", D_METHOD("item_type", "fields", "names"), &NewPlayerTables::item_type);
	ClassDB::bind_static_method("NewPlayerTables", D_METHOD("tables", "names"), &NewPlayerTables::tables);
	ClassDB::bind_static_method("NewPlayerTables", D_METHOD("type_index", "names"), &NewPlayerTables::type_index);
	ClassDB::bind_static_method("NewPlayerTables", D_METHOD("roll_steps", "names"), &NewPlayerTables::roll_steps);
	ClassDB::bind_static_method("NewPlayerTables", D_METHOD("model_tables"), &NewPlayerTables::model_tables);
}
