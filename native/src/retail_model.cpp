#include "retail_model.h"

#include "item_catalogue.h"
#include "new_player_tables.h"
#include "player_boost_stats.h"
#include "player_save_data.h"
#include "player_save_items.h"
#include "player_save_shape.h"
#include "player_stats_values.h"
#include "retail_character_native.h"
#include "retail_character_read.h"
#include "retail_character_write.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <algorithm>

using namespace godot;

namespace {

const char *const EQUIPMENT_KEYS[] = { "main", "second", "special", "mobility", "body", "implant" };
const char *const ROMAN[] = { "I", "II", "III", "IV", "V", "VI" };
const int64_t INVENTORY_CAPACITY = 8;

Dictionary blank_equipment() {
	Dictionary out;
	for (const char *key : EQUIPMENT_KEYS) out[key] = Variant();
	return out;
}

Array blank_inventory() {
	Array out;
	out.resize(INVENTORY_CAPACITY);
	return out;
}

Dictionary blank_boosts() {
	Dictionary out;
	for (const char *key : { "hp", "ammo", "damage", "armor", "speed", "jump", "crit_chance", "crit_damage" }) out[key] = int64_t(0);
	return out;
}

// every catalogue item's fields, built once (never freed)
Dictionary *g_items = nullptr;
const Dictionary &catalogue_items() {
	if (g_items == nullptr) {
		g_items = new Dictionary();
		const Array ids = ItemCatalogue::ids();
		for (int64_t i = 0; i < ids.size(); ++i) (*g_items)[ids[i]] = ItemCatalogue::item(ids[i]);
	}
	return *g_items;
}

// _item_from_retail_choice: the item a choice names, as godot_item makes it
Variant item_from(const Variant &choice) {
	if (choice.get_type() != Variant::DICTIONARY || !Dictionary(choice).has("id")) return Variant();
	const Dictionary c = choice;
	const String id = c["id"];
	const Dictionary mods = c["mods"];
	// Items.create_item(base.id, mods), else base.with_modifiers(mods)
	Variant made = ItemCatalogue::create_item(id, mods);
	if (made.get_type() != Variant::DICTIONARY) made = ItemCatalogue::instance(id, mods);
	if (made.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary item = made;
	item["retail_native_item"] = Dictionary(c["props"]).duplicate(true);
	return item;
}

bool combat(const Dictionary &tables, const String &shell) { return Array(tables["combat_shells"]).has(shell); }

// get_boost_config() for the model's shell (_boost_shell)
Array config_of(const Dictionary &tables, const Dictionary &state) {
	const String shell = state["shell"];
	const String boost_shell = combat(tables, shell) ? shell : String(state["_last_combat_shell"]);
	const Dictionary configs = tables["configs"];
	return configs.has(boost_shell) ? Array(configs[boost_shell]) : Array(configs["Wildfire"]);
}

} // namespace

Dictionary RetailModel::fresh() {
	Dictionary s;
	s["shell"] = "Wildfire";
	s["_last_combat_shell"] = "Wildfire";
	Array storage;
	for (const char *bay : { "Duskwing", "Ironclad", "Fabricator", "" }) storage.append(bay);
	s["shell_storage"] = storage;
	s["equipment"] = blank_equipment();
	s["inventory_slots"] = blank_inventory();
	s["shell_equipment"] = Dictionary();
	s["shell_inventory_slots"] = Dictionary();
	s["shell_cosmetics"] = Dictionary();
	s["shell_cosmetic"] = "";
	s["boost_filled"] = blank_boosts();
	s["shell_boost_filled"] = Dictionary();
	s["_base_max_health"] = int64_t(80);
	s["max_health"] = int64_t(80);
	s["health"] = int64_t(80);
	s["max_energy"] = int64_t(4);
	s["energy"] = int64_t(4);
	s["_second_ammo_multiple"] = int64_t(1);
	s["damage_bonus"] = 0.0;
	s["armor"] = int64_t(0);
	s["movement_speed"] = 22.0;
	s["jump_height"] = 22.0;
	s["critical_chance"] = 0.0;
	s["critical_damage"] = 1.4;
	s["mark"] = "I";
	s["implant_slot_unlocked"] = false;
	s["player_name"] = "";
	s["godmode"] = false;
	s["ec"] = int64_t(0);
	s["uc"] = int64_t(0);
	s["keys"] = Dictionary();
	s["stash"] = Dictionary();
	s["level"] = int64_t(1);
	s["experience"] = int64_t(0);
	s["mission_completions"] = Dictionary();
	s["quick_mode"] = false;
	s["document"] = Dictionary();
	// save_data's other members (IP15)
	s["_starting_profile_revision"] = "";
	s["death_spark_shell"] = "";
	s["owned_skins"] = PackedStringArray();
	s["_fabricator_joined"] = true;
	s["experience_to_next_level"] = int64_t(50);
	return s;
}

namespace {

const char *const SLOT_KEYS[] = { "main", "second", "special", "mobility", "body", "implant" };

String slot_key_of(const Dictionary &item) {
	const int64_t slot = item.get("slot_type", int64_t(0));
	return slot >= 0 && slot < 6 ? String(SLOT_KEYS[slot]) : String("main");
}

String loadout_shell(const Dictionary &tables, const Dictionary &s) {
	const String shell = s["shell"];
	return combat(tables, shell) ? shell : String(s["_last_combat_shell"]);
}

// _activate_shell_loadout / _activate_shell_boosts / _activate_shell_cosmetic
void activate_loadout(const Dictionary &tables, Dictionary &s, const String &name) {
	if (!combat(tables, name)) return;
	Dictionary equipment = s["shell_equipment"], bags = s["shell_inventory_slots"];
	if (!equipment.has(name)) equipment[name] = blank_equipment();
	if (!bags.has(name)) bags[name] = blank_inventory();
	s["equipment"] = equipment[name];
	s["inventory_slots"] = bags[name];
}
void activate_boosts(const Dictionary &tables, Dictionary &s, const String &name) {
	if (!combat(tables, name)) return;
	Dictionary boosts = s["shell_boost_filled"];
	if (!boosts.has(name)) boosts[name] = blank_boosts();
	s["_last_combat_shell"] = name;
	s["boost_filled"] = boosts[name];
}
void activate_cosmetic(const Dictionary &tables, Dictionary &s, const String &name) {
	if (!combat(tables, name)) return;
	Dictionary cosmetics = s["shell_cosmetics"];
	if (!cosmetics.has(name)) cosmetics[name] = String();
	s["shell_cosmetic"] = String(cosmetics[name]);
}

// _recompute_from_boosts; false where the script would answer
bool recompute(const Dictionary &tables, Dictionary &s) {
	const Variant v_v = PlayerBoostStats::recompute(s["boost_filled"], config_of(tables, s), s["equipment"]);
	if (v_v.get_type() != Variant::ARRAY) return false;
	const Array v = v_v;
	s["_base_max_health"] = v[0];
	s["max_health"] = v[1];
	s["health"] = v[1];
	s["max_energy"] = v[2];
	s["_second_ammo_multiple"] = v[3];
	s["energy"] = v[2];
	s["damage_bonus"] = v[4];
	s["armor"] = std::max<int64_t>(int64_t(v[5]), 0);
	s["movement_speed"] = v[6];
	s["jump_height"] = v[7];
	s["critical_chance"] = v[8];
	s["critical_damage"] = v[9];
	s["mark"] = ROMAN[std::clamp<int64_t>(int64_t(v[10]), 0, 5)];
	return true;
}

// the stock kit's base items into a shell's gear where its slot is free
void grant(Dictionary &s, const char *shell, std::initializer_list<const char *> ids) {
	Dictionary equipment = s["shell_equipment"];
	if (!equipment.has(shell)) equipment[shell] = blank_equipment();
	Dictionary gear = equipment[shell];
	for (const char *id : ids) {
		const Variant item = ItemCatalogue::item(id);
		if (item.get_type() != Variant::DICTIONARY) continue;
		const String key = slot_key_of(item);
		if (gear.get(key, Variant()).get_type() == Variant::NIL) gear[key] = item;
	}
}

// _item_from_choice (IP4's choices)
Variant saved_item_from(const Variant &choice_v, const String &shell, bool require_usable) {
	if (choice_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary choice = choice_v;
	if (!choice.has("id")) return Variant(); // none, or a warning the script pushes
	const Variant item = choice.has("form") ? ItemCatalogue::create_form(choice["id"], choice["form"])
											: ItemCatalogue::create_item(choice["id"], choice["mods"]);
	if (item.get_type() != Variant::DICTIONARY) return Variant();
	if (require_usable) {
		const PackedStringArray usable = Dictionary(item).get("usable_by", PackedStringArray());
		if (!usable.is_empty() && !usable.has(shell)) return Variant();
	}
	return item;
}

} // namespace

Variant RetailModel::apply_save(const Dictionary &state, const Dictionary &data) {
	const Dictionary tables = NewPlayerTables::model_tables();
	Dictionary s = state.duplicate(true);
	// RetailCharacter.apply_save_data: PlayerStats' four bays around the base call
	Array storage = s.get("shell_storage", Array());
	const int64_t capacity = tables["storage_capacity"], bays = tables["bays"];
	auto bays_back = [&](Dictionary &st) {
		Array back = st["shell_storage"];
		while (back.size() > capacity) back.pop_back();
		while (back.size() < bays) back.append(String());
		st["shell_storage"] = back;
	};
	while (storage.size() > capacity) storage.pop_back();
	while (storage.size() < capacity) storage.append(String());
	s["shell_storage"] = storage;
	Array out;
	// _save_readable: this build's version and the parts' kinds
	const Variant version = data.get("version", Variant());
	const Variant shape = PlayerSaveShape::shape_ok(data);
	if (shape.get_type() != Variant::BOOL) return Variant();
	if (!psv::is_number(version) || psv::as_int(version) != 1 || !bool(shape)) {
		bays_back(s);
		out.append(false);
		out.append(s);
		return out;
	}
	const Variant plan_v = PlayerSaveData::plan(data, false, s.get("_starting_profile_revision", String()), tables["max_level"], storage.size(),
			tables["level_xp"], tables["max_xp"], tables["missions"], tables["default_storage"]);
	if (plan_v.get_type() != Variant::ARRAY) return Variant();
	const Array plan = plan_v;
	s["_starting_profile_revision"] = plan[PlayerSaveData::PLAN_REVISION];
	s["player_name"] = plan[PlayerSaveData::PLAN_PLAYER_NAME];
	s["level"] = plan[PlayerSaveData::PLAN_LEVEL];
	s["experience"] = plan[PlayerSaveData::PLAN_EXPERIENCE];
	s["experience_to_next_level"] = plan[PlayerSaveData::PLAN_EXPERIENCE_TO_NEXT_LEVEL];
	Dictionary completions;
	completions.merge(plan[PlayerSaveData::PLAN_MISSION_COMPLETIONS]);
	s["mission_completions"] = completions;
	s["shell"] = plan[PlayerSaveData::PLAN_SHELL];
	s["_last_combat_shell"] = plan[PlayerSaveData::PLAN_LAST_COMBAT_SHELL];
	const Array planned_bays = plan[PlayerSaveData::PLAN_SHELL_STORAGE];
	for (int64_t i = 0; i < storage.size(); ++i) storage[i] = planned_bays[i];
	s["shell_cosmetic"] = plan[PlayerSaveData::PLAN_SHELL_COSMETIC];
	Dictionary cosmetics;
	cosmetics.merge(plan[PlayerSaveData::PLAN_SHELL_COSMETICS]);
	s["shell_cosmetics"] = cosmetics;
	// _initialize_shell_cosmetics
	const Array shells = tables["combat_shells"];
	for (int64_t i = 0; i < shells.size(); ++i) {
		if (!cosmetics.has(shells[i])) cosmetics[shells[i]] = String(shells[i]) == "Wildfire" ? s["shell_cosmetic"] : Variant(String());
	}
	activate_cosmetic(tables, s, loadout_shell(tables, s));
	s["owned_skins"] = plan[PlayerSaveData::PLAN_OWNED_SKINS];
	s["ec"] = plan[PlayerSaveData::PLAN_EC];
	s["uc"] = plan[PlayerSaveData::PLAN_UC];
	s["keys"] = plan[PlayerSaveData::PLAN_KEYS];
	s["implant_slot_unlocked"] = plan[PlayerSaveData::PLAN_IMPLANT_SLOT_UNLOCKED];
	// _initialize_shell_boosts, then the saved boosts
	Dictionary boosts = s["shell_boost_filled"];
	if (!boosts.has("Wildfire")) boosts["Wildfire"] = s["boost_filled"];
	if (!boosts.has("Duskwing")) boosts["Duskwing"] = blank_boosts();
	activate_boosts(tables, s, s["shell"]);
	if (PlayerSaveData::apply_boosts(boosts, data).get_type() == Variant::NIL) return Variant();
	activate_boosts(tables, s, loadout_shell(tables, s));
	// _apply_saved_items (IP4's plan)
	const Variant items_v = PlayerSaveItems::plan(data, loadout_shell(tables, s), shells, Array::make("main", "second", "special", "mobility",
			"body", "implant"), INVENTORY_CAPACITY, catalogue_items());
	if (items_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary items = items_v;
	Dictionary equipment, bags;
	s["shell_equipment"] = equipment;
	s["shell_inventory_slots"] = bags;
	s["equipment"] = blank_equipment();
	s["inventory_slots"] = blank_inventory();
	for (int64_t i = 0; i < shells.size(); ++i) {
		// _initialize_shell_loadouts: Wildfire's are the model's own
		const bool wildfire = String(shells[i]) == "Wildfire";
		equipment[shells[i]] = wildfire ? s["equipment"] : Variant(blank_equipment());
		bags[shells[i]] = wildfire ? s["inventory_slots"] : Variant(blank_inventory());
	}
	activate_loadout(tables, s, loadout_shell(tables, s));
	const Array rows = items["loadouts"];
	for (int64_t r = 0; r < rows.size(); ++r) {
		const Array row = rows[r];
		const String shell = row[0];
		Dictionary target = equipment[shell];
		const Dictionary gear = row[1];
		const Array keys = gear.keys();
		for (int64_t k = 0; k < keys.size(); ++k) target[keys[k]] = saved_item_from(gear[keys[k]], shell, true);
		Array bag = bags[shell];
		const Array picks = row[2];
		for (int64_t k = 0; k < picks.size(); ++k) bag[k] = saved_item_from(picks[k], shell, false);
	}
	activate_loadout(tables, s, loadout_shell(tables, s));
	const Variant ironclad_joined = data.get("ironclad_joined", false), fabricator_joined = data.get("fabricator_joined", false);
	if (!psv::bool_ok(ironclad_joined) || !psv::bool_ok(fabricator_joined)) return Variant();
	if (!bool(ironclad_joined)) {
		// _welcome_ironclad
		const Dictionary gear = equipment.get("Ironclad", Dictionary());
		bool bare = true;
		const Array slots = gear.keys();
		for (int64_t i = 0; i < slots.size(); ++i) bare = bare && gear[slots[i]].get_type() == Variant::NIL;
		if (bare) grant(s, "Ironclad", { "sledge", "kyeser", "mantlet" });
		if (String(s["shell"]) != "Ironclad" && !storage.has("Ironclad")) {
			for (int64_t i = 1; i < storage.size(); ++i) {
				if (String(storage[i]).is_empty()) {
					storage[i] = "Ironclad";
					break;
				}
			}
		}
	}
	bool joined = bool(fabricator_joined);
	if (!joined) {
		// _welcome_fabricator
		grant(s, "Fabricator", { "dancer", "antiphon", "macron" });
		if (String(s["shell"]) == "Fabricator" || storage.has("Fabricator")) {
			joined = true;
		} else {
			for (const int64_t i : { 2, 3, 0, 1 }) {
				if (i < storage.size() && String(storage[i]).is_empty()) {
					storage[i] = "Fabricator";
					joined = true;
					break;
				}
			}
		}
	}
	s["_fabricator_joined"] = joined;
	Dictionary stash;
	const Array chests = items["stash"];
	for (int64_t c = 0; c < chests.size(); ++c) {
		const Array row = chests[c];
		Array contents;
		const Array choices = row[1];
		for (int64_t i = 0; i < choices.size(); ++i) contents.append(saved_item_from(choices[i], String(), false));
		stash[row[0]] = contents;
	}
	s["stash"] = stash;
	if (!recompute(tables, s)) return Variant();
	bays_back(s);
	out.append(true);
	out.append(s);
	return out;
}

Variant RetailModel::save_data(Dictionary state) {
	const Dictionary tables = NewPlayerTables::model_tables();
	// _remember_shell_loadout(_loadout_shell()): the loadout shell's gear and
	// bag are the model's own (a change to `state`, as to the model)
	const String shell = state.get("shell", String());
	const String loadout = combat(tables, shell) ? shell : String(state.get("_last_combat_shell", String()));
	if (combat(tables, loadout)) {
		Dictionary equipment = state["shell_equipment"], bags = state["shell_inventory_slots"];
		equipment[loadout] = state["equipment"];
		bags[loadout] = state["inventory_slots"];
	}
	Array fields;
	for (const char *name : { "_starting_profile_revision", "player_name", "level", "experience", "mission_completions",
				 "death_spark_shell", "shell", "_last_combat_shell", "shell_storage", "shell_cosmetic", "shell_cosmetics", "owned_skins",
				 "ec", "uc", "keys", "implant_slot_unlocked", "boost_filled", "shell_boost_filled", "_fabricator_joined",
				 "shell_equipment", "shell_inventory_slots", "equipment", "inventory_slots", "stash" })
		fields.append(state.get(name, Variant()));
	return PlayerSaveData::character_plain(fields);
}

Variant RetailModel::write_native(const Dictionary &state, const Dictionary &before, bool replace_items, const Dictionary &names) {
	const Dictionary tables = NewPlayerTables::model_tables();
	Array fields;
	for (const char *name : { "boost_filled", "health", "implant_slot_unlocked", "shell_cosmetic", "ec", "uc", "keys", "player_name", "godmode" })
		fields.append(state.get(name, Variant()));
	const Variant changed = RetailCharacterNative::write_changes(state.get("document", Dictionary()), before, fields, config_of(tables, state),
			tables["boost_fields"]);
	if (changed.get_type() != Variant::DICTIONARY) return Variant();
	return write_rest(state, changed, replace_items, names);
}

Variant RetailModel::read(const Dictionary &document, const Dictionary &live, const Dictionary &state_in, const Dictionary &names) {
	const Dictionary tables = NewPlayerTables::model_tables();
	Dictionary s = state_in.duplicate(true);
	const Array storage_in = s.get("shell_storage", Array());
	const int64_t bays = tables["bays"];
	const Dictionary doc = document.duplicate(true);
	const Variant plan_v = RetailCharacterRead::plan(doc, live, NewPlayerTables::type_index(names), catalogue_items(), tables["configs"],
			s.get("_last_combat_shell", String("Wildfire")), std::max(storage_in.size(), bays), tables);
	if (plan_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary plan = plan_v;
	s["document"] = doc;
	s["level"] = plan["level"];
	s["quick_mode"] = plan["quick_mode"];
	s["experience"] = plan["experience"];
	s["mission_completions"] = plan["mission_completions"];
	Dictionary shell_equipment = s["shell_equipment"], bags = s["shell_inventory_slots"], cosmetics = s["shell_cosmetics"],
			boosts = s["shell_boost_filled"];
	const Array loadouts = plan["loadouts"];
	for (int64_t i = 0; i < loadouts.size(); ++i) {
		const Array row = loadouts[i];
		Dictionary gear = blank_equipment();
		const Dictionary chosen = row[1];
		const Array keys = chosen.keys();
		for (int64_t k = 0; k < keys.size(); ++k) gear[keys[k]] = item_from(chosen[keys[k]]);
		Array bag = blank_inventory();
		const Array picks = row[2];
		for (int64_t k = 0; k < picks.size(); ++k) bag[k] = item_from(picks[k]);
		shell_equipment[row[0]] = gear;
		bags[row[0]] = bag;
		cosmetics[row[0]] = row[3];
		boosts[row[0]] = row[4];
	}
	// five Home bays on this server, the rest emptied, then the document's
	Array storage = storage_in;
	if (storage.size() < bays) {
		const int64_t was = storage.size();
		storage.resize(bays);
		for (int64_t i = was; i < bays; ++i) storage[i] = String();
	}
	for (int64_t i = 0; i < storage.size(); ++i) storage[i] = String();
	const Array bay_rows = plan["bays"];
	for (int64_t i = 0; i < bay_rows.size(); ++i) storage[int64_t(Array(bay_rows[i])[0])] = Array(bay_rows[i])[1];
	s["shell_storage"] = storage;
	const String shell = plan["shell"];
	s["shell"] = shell;
	s["_last_combat_shell"] = shell;
	if (combat(tables, shell)) {
		// _activate_shell_loadout, _activate_shell_boosts, _activate_shell_cosmetic
		if (!shell_equipment.has(shell)) shell_equipment[shell] = blank_equipment();
		if (!bags.has(shell)) bags[shell] = blank_inventory();
		s["equipment"] = shell_equipment[shell];
		s["inventory_slots"] = bags[shell];
		if (!boosts.has(shell)) boosts[shell] = blank_boosts();
		s["boost_filled"] = boosts[shell];
		if (!cosmetics.has(shell)) cosmetics[shell] = String();
		s["shell_cosmetic"] = String(cosmetics[shell]);
	}
	// _recompute_from_boosts (PlayerBoostStats::recompute's order)
	const Variant v_v = PlayerBoostStats::recompute(s["boost_filled"], config_of(tables, s), s["equipment"]);
	if (v_v.get_type() != Variant::ARRAY) return Variant();
	const Array v = v_v;
	s["_base_max_health"] = v[0];
	s["max_health"] = v[1];
	s["health"] = v[1];
	s["max_energy"] = v[2];
	s["_second_ammo_multiple"] = v[3];
	s["energy"] = v[2];
	s["damage_bonus"] = v[4];
	s["armor"] = std::max<int64_t>(int64_t(v[5]), 0); // the armor setter's maxi(value, 0)
	s["movement_speed"] = v[6];
	s["jump_height"] = v[7];
	s["critical_chance"] = v[8];
	s["critical_damage"] = v[9];
	s["mark"] = ROMAN[std::clamp<int64_t>(int64_t(v[10]), 0, 5)];
	s["health"] = plan.has("hitpoints") ? plan["hitpoints"] : s["max_health"];
	if (plan.has("maxhitpoints")) s["max_health"] = plan["maxhitpoints"];
	s["energy"] = plan.has("ammo") ? plan["ammo"] : s["max_energy"];
	s["implant_slot_unlocked"] = plan["implant"];
	s["player_name"] = plan["name"];
	s["godmode"] = plan["godmode"];
	s["ec"] = plan["ec"];
	s["uc"] = plan["uc"];
	Dictionary keys;
	const Array pairs = plan["keys"];
	for (int64_t i = 0; i < pairs.size(); ++i) keys[Array(pairs[i])[0]] = Array(pairs[i])[1];
	s["keys"] = keys;
	Dictionary stash;
	const Array rows = plan["stash"];
	for (int64_t i = 0; i < rows.size(); ++i) {
		const Array row = rows[i];
		if (!stash.has(row[0])) {
			Array blank;
			blank.resize(6);
			stash[row[0]] = blank;
		}
		Array chest = stash[row[0]];
		chest[int64_t(row[1])] = item_from(row[2]);
	}
	s["stash"] = stash;
	return s;
}

Variant RetailModel::write_rest(const Dictionary &state, const Dictionary &out, bool replace_items, const Dictionary &names) {
	return RetailCharacterWrite::plain_rest(state, out, replace_items, names, NewPlayerTables::roll_steps(names), NewPlayerTables::model_tables());
}

void RetailModel::_bind_methods() {
	ClassDB::bind_static_method("RetailModel", D_METHOD("fresh"), &RetailModel::fresh);
	ClassDB::bind_static_method("RetailModel", D_METHOD("read", "document", "live", "state", "names"), &RetailModel::read);
	ClassDB::bind_static_method("RetailModel", D_METHOD("write_rest", "state", "out", "replace_items", "names"), &RetailModel::write_rest);
	ClassDB::bind_static_method("RetailModel", D_METHOD("save_data", "state"), &RetailModel::save_data);
	ClassDB::bind_static_method("RetailModel", D_METHOD("apply_save", "state", "data"), &RetailModel::apply_save);
	ClassDB::bind_static_method("RetailModel", D_METHOD("write_native", "state", "before", "replace_items", "names"), &RetailModel::write_native);
}
