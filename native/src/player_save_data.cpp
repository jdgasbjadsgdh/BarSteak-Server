#include "player_save_data.h"

#include "player_save_shape.h"
#include "player_stats_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <algorithm>
#include <functional>
#include <vector>

using namespace godot;

namespace {

const char *const COMBAT_SHELLS[] = { "Wildfire", "Duskwing", "Ironclad", "Fabricator" };
const char *const EQUIPMENT_SLOT_ORDER[] = { "main", "second", "special", "mobility", "body", "implant" };

// a plain model's item (its fields, as ItemCatalogue.create_item makes them):
// {id, mods}, null for anything but an item's fields (items/player lane IP15)
Variant saved_fields(const Variant &item) {
	if (item.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary fields = item;
	Dictionary record;
	record["id"] = String(fields.get("id", String()));
	const Dictionary mods = fields.get("applied_modifiers", Dictionary());
	if (!mods.is_empty()) record["mods"] = mods.duplicate();
	return record;
}

} // namespace

Variant PlayerSaveData::character_plain(const Array &fields) { return character_of(fields, saved_fields); }

Variant PlayerSaveData::character_of(const Array &fields, const std::function<Variant(const Variant &)> &saved_item) {
	if (fields.size() != FIELD_COUNT) return Variant();
	// the members are typed in the script; anything else is not this script's model
	static const Variant::Type TYPES[FIELD_COUNT] = {
		Variant::STRING, Variant::STRING, Variant::INT, Variant::INT, Variant::DICTIONARY, Variant::STRING, Variant::STRING,
		Variant::STRING, Variant::ARRAY, Variant::STRING, Variant::DICTIONARY, Variant::PACKED_STRING_ARRAY, Variant::INT,
		Variant::INT, Variant::DICTIONARY, Variant::BOOL, Variant::DICTIONARY, Variant::DICTIONARY, Variant::BOOL,
		Variant::DICTIONARY, Variant::DICTIONARY, Variant::DICTIONARY, Variant::ARRAY, Variant::DICTIONARY,
	};
	for (int i = 0; i < FIELD_COUNT; ++i) {
		if (fields[i].get_type() != TYPES[i]) return Variant();
	}

	// _int_keyed_for_save(keys)
	const Variant keys = PlayerSaveShape::int_keyed_for_save(fields[KEYS]);
	if (keys.get_type() == Variant::NIL) return Variant();

	// _shell_boosts_for_save
	Dictionary shell_boosts;
	{
		const Dictionary by_shell = fields[SHELL_BOOST_FILLED];
		const Array names = by_shell.keys();
		for (int64_t i = 0; i < names.size(); ++i) {
			const Variant boosts = by_shell[names[i]];
			if (!psv::string_ok(names[i]) || boosts.get_type() != Variant::DICTIONARY) return Variant();
			shell_boosts[psv::as_string(names[i])] = Dictionary(boosts).duplicate();
		}
	}

	// _shell_loadouts_for_save
	Dictionary loadouts;
	{
		const Dictionary shell_equipment = fields[SHELL_EQUIPMENT], shell_inventory = fields[SHELL_INVENTORY_SLOTS];
		for (const char *shell : COMBAT_SHELLS) {
			const String name(shell);
			Dictionary equipped; // _blank_equipment's slots all save as null
			if (shell_equipment.has(name)) {
				const Variant value = shell_equipment[name];
				if (value.get_type() != Variant::DICTIONARY) return Variant();
				equipped = value;
			}
			Dictionary gear;
			for (const char *slot : EQUIPMENT_SLOT_ORDER) gear[String(slot)] = saved_item(equipped.get(String(slot), Variant()));
			Array bag;
			if (shell_inventory.has(name)) {
				const Variant value = shell_inventory[name];
				if (value.get_type() != Variant::ARRAY) return Variant();
				const Array carried = value;
				for (int64_t i = 0; i < carried.size(); ++i) bag.append(saved_item(carried[i]));
			} else {
				for (int64_t i = 0; i < INVENTORY_CAPACITY; ++i) bag.append(Variant()); // _blank_inventory
			}
			Dictionary record;
			record["equipment"] = gear;
			record["inventory"] = bag;
			loadouts[name] = record;
		}
	}

	Dictionary equipment_saved;
	{
		const Dictionary equipment = fields[EQUIPMENT];
		for (const char *slot : EQUIPMENT_SLOT_ORDER) equipment_saved[String(slot)] = saved_item(equipment.get(String(slot), Variant()));
	}
	Array inventory_saved;
	{
		const Array inventory = fields[INVENTORY_SLOTS];
		for (int64_t i = 0; i < inventory.size(); ++i) inventory_saved.append(saved_item(inventory[i]));
	}
	Dictionary stash_saved;
	{
		const Dictionary stash = fields[STASH];
		const Array chests = stash.keys();
		for (int64_t i = 0; i < chests.size(); ++i) {
			const Variant stored = stash[chests[i]];
			if (!psv::string_ok(chests[i]) || stored.get_type() != Variant::ARRAY) return Variant();
			const Array source = stored;
			Array contents;
			for (int64_t j = 0; j < source.size(); ++j) contents.append(saved_item(source[j]));
			stash_saved[psv::as_string(chests[i])] = contents;
		}
	}

	const String death_spark_shell = fields[DEATH_SPARK_SHELL];
	Dictionary data;
	data["version"] = SAVE_VERSION;
	data["starting_profile_revision"] = fields[STARTING_PROFILE_REVISION];
	data["player_name"] = fields[PLAYER_NAME];
	data["level"] = fields[LEVEL];
	data["experience"] = fields[EXPERIENCE];
	data["mission_completions"] = Dictionary(fields[MISSION_COMPLETIONS]).duplicate();
	data["shell"] = death_spark_shell.is_empty() ? fields[SHELL] : fields[DEATH_SPARK_SHELL];
	data["last_combat_shell"] = fields[LAST_COMBAT_SHELL];
	data["shell_storage"] = Array(fields[SHELL_STORAGE]).duplicate();
	data["shell_cosmetic"] = fields[SHELL_COSMETIC];
	data["shell_cosmetics"] = Dictionary(fields[SHELL_COSMETICS]).duplicate();
	data["owned_skins"] = Array(PackedStringArray(fields[OWNED_SKINS]));
	data["ec"] = fields[EC];
	data["uc"] = fields[UC];
	data["keys"] = keys;
	data["implant_slot_unlocked"] = fields[IMPLANT_SLOT_UNLOCKED];
	data["ironclad_joined"] = true;
	data["boost_filled"] = Dictionary(fields[BOOST_FILLED]).duplicate();
	data["shell_boost_filled"] = shell_boosts;
	data["fabricator_joined"] = fields[FABRICATOR_JOINED];
	data["shell_loadouts"] = loadouts;
	data["equipment"] = equipment_saved;
	data["inventory"] = inventory_saved;
	data["stash"] = stash_saved;
	return data;
}

namespace {

// GDScript clampi / CLAMP: no ordering of the bounds is assumed
int64_t clampi(int64_t value, int64_t low, int64_t high) { return value < low ? low : (value > high ? high : value); }

bool combat_shell(const String &name) {
	for (const char *shell : COMBAT_SHELLS) {
		if (name == shell) return true;
	}
	return false;
}

// data.get(key, fallback) read as String(...): false where the script stops
bool text_field(const Dictionary &data, const char *key, const String &fallback, String &out) {
	const Variant value = data.get(String(key), fallback);
	if (!psv::string_ok(value)) return false;
	out = psv::as_string(value);
	return true;
}

// data.get(key, fallback) read as int(...)
bool int_field(const Dictionary &data, const char *key, int64_t fallback, int64_t &out) {
	const Variant value = data.get(String(key), fallback);
	if (!psv::num_ok(value)) return false;
	out = psv::as_int(value);
	return true;
}

// `var d: Dictionary = data.get(key, {})`
bool dict_field(const Dictionary &data, const char *key, Dictionary &out) {
	const Variant value = data.get(String(key), Dictionary());
	if (value.get_type() != Variant::DICTIONARY) return false;
	out = value;
	return true;
}

Dictionary blank_boosts() {
	Dictionary out;
	for (const char *key : { "hp", "ammo", "damage", "armor", "speed", "jump", "crit_chance", "crit_damage" }) out[String(key)] = int64_t(0);
	return out;
}

} // namespace

Variant PlayerSaveData::plan(const Dictionary &data, bool include_settings, const String &revision, int64_t max_level,
		int64_t storage_size, const Array &level_xp, int64_t max_xp, const Array &missions, const Array &default_storage) {
	if (level_xp.is_empty()) return Variant();
	for (int64_t i = 0; i < level_xp.size(); ++i) {
		if (level_xp[i].get_type() != Variant::INT) return Variant();
	}
	// MissionScore.minimum / maximum (MissionScoreNative::level_bound) and level_for
	const auto bound = [&level_xp](int64_t level, bool upper) -> int64_t {
		const int64_t index = (level > 0 ? level : 0) - (upper ? 0 : 1);
		return level_xp[clampi(index, 0, level_xp.size() - 1)];
	};
	const auto level_for = [&level_xp](int64_t total) -> int64_t {
		int64_t first = 1, end = level_xp.size();
		while (first < end) {
			const int64_t middle = first + (end - first) / 2;
			if (total < int64_t(level_xp[middle])) end = middle;
			else first = middle + 1;
		}
		return first;
	};

	String saved_revision, player_name;
	if (!text_field(data, "starting_profile_revision", revision, saved_revision)) return Variant();
	if (!text_field(data, "player_name", String(), player_name)) return Variant();
	int64_t level = 0, experience = 0;
	if (!int_field(data, "level", 1, level)) return Variant();
	level = clampi(level, 1, max_level);
	if (!int_field(data, "experience", bound(level, false), experience)) return Variant();
	experience = clampi(experience, bound(level, false), max_xp);
	level = std::min(max_level, level_for(experience));
	const int64_t to_next = bound(level, true) - bound(level, false);

	Dictionary saved_completions, completions;
	if (!dict_field(data, "mission_completions", saved_completions)) return Variant();
	for (int64_t i = 0; i < missions.size(); ++i) {
		if (!saved_completions.has(missions[i])) continue;
		const Variant count = saved_completions[missions[i]];
		if (!psv::num_ok(count)) return Variant();
		completions[missions[i]] = clampi(psv::as_int(count), 0, max_xp);
	}

	String saved_shell, saved_last;
	if (!text_field(data, "shell", "Wildfire", saved_shell)) return Variant();
	const String shell = saved_shell == "Spark" || combat_shell(saved_shell) ? saved_shell : String("Wildfire");
	if (!text_field(data, "last_combat_shell", shell, saved_last)) return Variant();
	const String last = combat_shell(saved_last) ? saved_last : String("Wildfire");

	// `var saved_storage: Array = data.get("shell_storage", [])`: a packed array would convert; left to the script
	const Variant storage_value = data.get(String("shell_storage"), Array());
	if (storage_value.get_type() != Variant::ARRAY) return Variant();
	const Array saved_storage = storage_value;
	Array storage;
	for (int64_t index = 0; index < storage_size; ++index) {
		Variant entry;
		if (index < saved_storage.size()) {
			entry = saved_storage[index];
		} else {
			if (index >= default_storage.size()) return Variant();
			entry = default_storage[index];
		}
		if (!psv::string_ok(entry)) return Variant();
		const String stored = psv::as_string(entry);
		storage.append(stored.is_empty() || combat_shell(stored) ? stored : String());
	}

	String cosmetic;
	if (!text_field(data, "shell_cosmetic", String(), cosmetic)) return Variant();
	Dictionary saved_cosmetics, cosmetics;
	if (!dict_field(data, "shell_cosmetics", saved_cosmetics)) return Variant();
	if (saved_cosmetics.is_empty()) {
		cosmetics[String("Wildfire")] = cosmetic;
	} else {
		const Array names = saved_cosmetics.keys();
		for (int64_t i = 0; i < names.size(); ++i) {
			if (!psv::string_ok(names[i])) return Variant();
			const String name = psv::as_string(names[i]);
			if (!combat_shell(name)) continue;
			const Variant worn = saved_cosmetics[names[i]];
			if (!psv::string_ok(worn)) return Variant();
			cosmetics[name] = psv::as_string(worn);
		}
	}

	// `for map in data.get("owned_skins", [])`: anything but an Array is left to the script
	const Variant skins_value = data.get(String("owned_skins"), Array());
	if (skins_value.get_type() != Variant::ARRAY) return Variant();
	const Array saved_skins = skins_value;
	PackedStringArray skins;
	for (int64_t i = 0; i < saved_skins.size(); ++i) {
		if (saved_skins[i].get_type() != Variant::STRING) continue;
		const String map = saved_skins[i];
		if (!map.is_empty() && !skins.has(map)) skins.append(map);
	}

	int64_t ec = 0, uc = 0;
	if (!int_field(data, "ec", 0, ec) || !int_field(data, "uc", 0, uc)) return Variant();
	const Variant keys = PlayerSaveShape::int_keyed_from_save(data.get(String("keys"), Dictionary()));
	if (keys.get_type() == Variant::NIL) return Variant();
	Variant depository, sc_open_until;
	if (include_settings) {
		depository = PlayerSaveShape::int_keyed_from_save(data.get(String("depository"), Dictionary()));
		if (depository.get_type() == Variant::NIL) return Variant();
		const Variant until = data.get(String("sc_open_until"), 0.0);
		if (!psv::num_ok(until)) return Variant();
		sc_open_until = psv::as_float(until);
	}
	const Variant implant = data.get(String("implant_slot_unlocked"), false);
	if (!psv::bool_ok(implant)) return Variant();

	Array out;
	out.resize(PLAN_COUNT);
	out[PLAN_REVISION] = saved_revision;
	out[PLAN_PLAYER_NAME] = player_name;
	out[PLAN_LEVEL] = level;
	out[PLAN_EXPERIENCE] = experience;
	out[PLAN_EXPERIENCE_TO_NEXT_LEVEL] = to_next;
	out[PLAN_MISSION_COMPLETIONS] = completions;
	out[PLAN_SHELL] = shell;
	out[PLAN_LAST_COMBAT_SHELL] = last;
	out[PLAN_SHELL_STORAGE] = storage;
	out[PLAN_SHELL_COSMETIC] = cosmetic;
	out[PLAN_SHELL_COSMETICS] = cosmetics;
	out[PLAN_OWNED_SKINS] = skins;
	out[PLAN_EC] = ec;
	out[PLAN_UC] = uc;
	out[PLAN_KEYS] = keys;
	out[PLAN_DEPOSITORY] = depository;
	out[PLAN_SC_OPEN_UNTIL] = sc_open_until;
	out[PLAN_IMPLANT_SLOT_UNLOCKED] = bool(implant);
	return out;
}

Variant PlayerSaveData::apply_boosts(const Dictionary &shell_boost_filled, const Dictionary &data) {
	Dictionary by_shell = shell_boost_filled;
	Dictionary saved_by_shell;
	if (!dict_field(data, "shell_boost_filled", saved_by_shell)) return Variant();
	// every read is checked before the first write
	struct Write {
		Variant shell; // the key as saved: a new shell's entry is made under it
		bool create = false;
		Dictionary target;
		Array keys, values;
	};
	std::vector<Write> writes;
	if (saved_by_shell.is_empty()) {
		Dictionary saved_boosts;
		if (!dict_field(data, "boost_filled", saved_boosts)) return Variant();
		const String wildfire("Wildfire");
		if (!by_shell.has(wildfire) || by_shell[wildfire].get_type() != Variant::DICTIONARY) return Variant();
		Write write;
		write.shell = wildfire;
		write.target = by_shell[wildfire];
		write.keys = write.target.keys();
		for (int64_t i = 0; i < write.keys.size(); ++i) {
			const Variant value = saved_boosts.get(write.keys[i], int64_t(0));
			if (!psv::num_ok(value)) return Variant();
			write.values.append(psv::as_int(value));
		}
		writes.push_back(write);
	} else {
		const Array names = saved_by_shell.keys();
		for (int64_t n = 0; n < names.size(); ++n) {
			if (!psv::string_ok(names[n])) return Variant();
			if (!combat_shell(psv::as_string(names[n]))) continue;
			Write write;
			write.shell = names[n];
			if (by_shell.has(names[n])) {
				if (by_shell[names[n]].get_type() != Variant::DICTIONARY) return Variant();
				write.target = by_shell[names[n]];
			} else {
				write.create = true;
				write.target = blank_boosts();
			}
			const Variant saved_value = saved_by_shell[names[n]];
			if (saved_value.get_type() != Variant::DICTIONARY) return Variant();
			const Dictionary saved = saved_value;
			write.keys = write.target.keys();
			for (int64_t i = 0; i < write.keys.size(); ++i) {
				const Variant value = saved.get(write.keys[i], int64_t(0));
				if (!psv::num_ok(value)) return Variant();
				write.values.append(psv::as_int(value));
			}
			writes.push_back(write);
		}
	}
	for (Write &write : writes) {
		if (write.create) by_shell[write.shell] = write.target;
		for (int64_t i = 0; i < write.keys.size(); ++i) write.target[write.keys[i]] = write.values[i];
	}
	return true;
}

Array PlayerSaveData::constants() {
	Array shells, slots;
	for (const char *shell : COMBAT_SHELLS) shells.append(String(shell));
	for (const char *slot : EQUIPMENT_SLOT_ORDER) slots.append(String(slot));
	return Array::make(SAVE_VERSION, shells, slots, INVENTORY_CAPACITY);
}

void PlayerSaveData::_bind_methods() {
	ClassDB::bind_static_method("PlayerSaveData", D_METHOD("character_plain", "fields"), &PlayerSaveData::character_plain);
	ClassDB::bind_static_method("PlayerSaveData", D_METHOD("plan", "data", "include_settings", "revision", "max_level", "storage_size", "level_xp", "max_xp", "missions", "default_storage"), &PlayerSaveData::plan);
	ClassDB::bind_static_method("PlayerSaveData", D_METHOD("apply_boosts", "shell_boost_filled", "data"), &PlayerSaveData::apply_boosts);
	ClassDB::bind_static_method("PlayerSaveData", D_METHOD("constants"), &PlayerSaveData::constants);
}
