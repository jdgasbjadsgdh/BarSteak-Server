#include "retail_character_read.h"

#include "ip_values.h"
#include "item_data_rules.h"
#include "retail_item_codec.h"
#include "retail_shell_stats.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string_name.hpp>

using namespace godot;

namespace {

const char *const EQUIPMENT_KEYS[] = { "main", "second", "special", "mobility", "body", "implant" };
const int64_t STASH_CHEST_SLOTS = 6;
const int64_t INVENTORY_BASE = 3840;

// a catalogue item's property: an ItemData's (Object::get) or a field Dictionary's
bool base_field(const Variant &base, const char *name, Variant &r_value) {
	if (base.get_type() == Variant::DICTIONARY) {
		const Dictionary fields = base;
		r_value = fields.has(name) ? fields[name] : ItemDataRules::defaults().get(name, Variant());
		return true;
	}
	return false;
}

// int(x) of a Dictionary's value, `fallback` when absent
bool int_at(const Dictionary &d, const char *key, const Variant &fallback, int64_t &r_n) {
	const Variant value = d.has(key) ? d[key] : fallback;
	if (!psv::num_ok(value)) return false;
	r_n = psv::as_int(value);
	return true;
}

// for entry: Dictionary in v
bool dict_entries(const Variant &v, Array &r_entries) {
	if (!ipv::iterate(v, r_entries)) return false;
	for (int64_t i = 0; i < r_entries.size(); ++i) {
		if (r_entries[i].get_type() != Variant::DICTIONARY) return false;
	}
	return true;
}

// x.key on a Dictionary: an error when the key is missing
bool member(const Dictionary &d, const char *key, Variant &r_value) {
	if (!d.has(key)) return false;
	r_value = d[key];
	return true;
}

String type_name(const Dictionary &types, int64_t type, const char *fallback) {
	const Variant name = types.get(type, String(fallback));
	return psv::string_ok(name) ? psv::as_string(name) : String(fallback);
}

// The model's type table is filled the first time godot_item reads an item
// (_fill_item_ids); null `item_ids` is a table not filled yet, and the answer
// is then {"fill_ids": true}: the caller fills it and asks again.
bool fill_marker(const Variant &v) {
	return v.get_type() == Variant::DICTIONARY && Dictionary(v).has("fill_ids");
}

Variant fill_ids() {
	Dictionary out;
	out["fill_ids"] = true;
	return out;
}

Variant item_choice(const Dictionary &props, const Variant &item_ids_v, const Dictionary &items, const Dictionary &item_stats) {
	int64_t type = 0;
	if (!int_at(props, "type", int64_t(0), type)) return Variant();
	if (item_ids_v.get_type() != Variant::DICTIONARY) return fill_ids();
	const Dictionary item_ids = item_ids_v;
	if (!item_ids.has(type)) return Dictionary();
	// Items.get_item(_item_ids[type]): the id is a String
	const Variant id_v = item_ids[type];
	if (!psv::is_text(id_v)) return Variant();
	const Variant base = items.get(ItemDataRules::normalize_key(id_v), Variant());
	if (base.get_type() == Variant::NIL) return Variant(); // base.modifier_specs on null
	Variant specs, slot, base_id;
	if (!base_field(base, "modifier_specs", specs) || !base_field(base, "slot_type", slot) || !base_field(base, "id", base_id))
		return Variant();
	if (specs.get_type() != Variant::DICTIONARY || slot.get_type() != Variant::INT || !psv::is_text(base_id)) return Variant();
	// _item_modifiers(base, props.get("statboosts", [])): a typed Array
	const Variant boosts = props.get("statboosts", Array());
	if (!ipv::is_array(boosts) && !ipv::is_packed(boosts)) return Variant();
	const Dictionary mods = RetailItemCodec::decode(Array(boosts), specs, int64_t(slot), item_stats);
	// Items.create_item(base.id, mods), else base.with_modifiers(mods): either
	// way with_modifiers(mods)
	if (ItemDataRules::with_modifiers(base, mods).get_type() != Variant::DICTIONARY) return Variant();
	Dictionary out;
	out["id"] = String(base_id);
	out["mods"] = mods;
	out["props"] = props;
	return out;
}

Variant loadout_of(const Dictionary &props, const Variant &item_ids, const Dictionary &items, const Dictionary &configs,
		const String &last_combat_shell, const Dictionary &tables) {
	const Dictionary types = tables["types"];
	const Dictionary slots = tables["slots"];
	const int64_t capacity = tables["inventory_capacity"];
	const Array combat = tables["combat_shells"];
	int64_t type = 1;
	if (!int_at(props, "type", int64_t(1), type)) return Variant();
	const String name = type_name(types, type, "Wildfire");
	Dictionary gear;
	for (const char *key : EQUIPMENT_KEYS) gear[key] = Variant();
	Array bag;
	bag.resize(capacity);
	Array entries;
	if (!dict_entries(props.get("items", Array()), entries)) return Variant();
	for (int64_t i = 0; i < entries.size(); ++i) {
		const Dictionary entry = entries[i];
		const Variant choice = item_choice(entry, item_ids, items, tables["item_stats"]);
		if (choice.get_type() == Variant::NIL || fill_marker(choice)) return choice;
		int64_t slot = -1;
		if (!int_at(entry, "slotpos", int64_t(-1), slot)) return Variant();
		if (slots.has(slot)) {
			gear[slots[slot]] = choice;
		} else if (slot >= INVENTORY_BASE && slot < INVENTORY_BASE + capacity) {
			bag[slot - INVENTORY_BASE] = choice;
		}
	}
	const Variant cosmetic = props.get("imagemap", String());
	if (!psv::string_ok(cosmetic)) return Variant();
	// get_boost_config() with `shell` set to the loadout's: its own table for a
	// combat shell, else the last combat shell's (Wildfire's for any other)
	const String boost_shell = combat.has(name) ? name : last_combat_shell;
	const Array config = configs.has(boost_shell) ? Array(configs[boost_shell]) : Array(configs["Wildfire"]);
	Dictionary boosts;
	for (const char *key : { "hp", "ammo", "damage", "armor", "speed", "jump", "crit_chance", "crit_damage" }) boosts[key] = int64_t(0);
	boosts.merge(RetailShellStats::decode(props, config, tables["boost_fields"]), true);
	Array row;
	row.append(name);
	row.append(gear);
	row.append(bag);
	row.append(psv::as_string(cosmetic));
	row.append(boosts);
	return row;
}

} // namespace

Variant RetailCharacterRead::item(const Dictionary &props, const Variant &item_ids, const Dictionary &items,
		const Dictionary &item_stats) {
	return item_choice(props, item_ids, items, item_stats);
}

Variant RetailCharacterRead::loadout(const Dictionary &props, const Variant &item_ids, const Dictionary &items,
		const Dictionary &configs, const String &last_combat_shell, const Dictionary &tables) {
	return loadout_of(props, item_ids, items, configs, last_combat_shell, tables);
}

Variant RetailCharacterRead::plan(const Dictionary &document, const Dictionary &live, const Variant &item_ids,
		const Dictionary &items, const Dictionary &configs, const String &last_combat_shell, int64_t storage_size,
		const Dictionary &tables) {
	const Dictionary types = tables["types"];
	const Array stash_keys = tables["stash_keys"];
	Dictionary out;
	// var meta: Dictionary = document.get("_simulator", {})
	const Variant meta_v = document.get("_simulator", Dictionary());
	if (meta_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary meta = meta_v;
	int64_t level = 1, experience = 0;
	if (!int_at(meta, "level", int64_t(1), level)) return Variant();
	const Variant quick = meta.get("quick_mode", false);
	if (!psv::bool_ok(quick)) return Variant();
	if (!int_at(meta, "experience", int64_t(0), experience)) return Variant();
	const Variant completions = meta.get("mission_completions", Dictionary());
	if (completions.get_type() != Variant::DICTIONARY) return Variant();
	out["level"] = level;
	out["quick_mode"] = bool(quick);
	out["experience"] = experience;
	out["mission_completions"] = Dictionary(completions).duplicate();
	// var props: Dictionary = document.charprops
	Variant props_v;
	if (!member(document, "charprops", props_v) || props_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary props = props_v;
	Array loadouts;
	const Variant first = loadout_of(props, item_ids, items, configs, last_combat_shell, tables);
	if (first.get_type() == Variant::NIL || fill_marker(first)) return first;
	loadouts.append(first);
	Array bays;
	Array stored;
	if (!dict_entries(document.get("slottedcharprops", Array()), stored)) return Variant();
	for (int64_t i = 0; i < stored.size(); ++i) {
		const Dictionary record = stored[i];
		const Variant row = loadout_of(record, item_ids, items, configs, last_combat_shell, tables);
		if (row.get_type() == Variant::NIL || fill_marker(row)) return row;
		loadouts.append(row);
		int64_t index = -1;
		if (!int_at(record, "charslotid", int64_t(-1), index)) return Variant();
		if (index >= 0 && index < storage_size) {
			int64_t type = 0;
			if (!int_at(record, "type", int64_t(0), type)) return Variant();
			Array bay;
			bay.append(index);
			bay.append(type_name(types, type, ""));
			bays.append(bay);
		}
	}
	out["loadouts"] = loadouts;
	out["bays"] = bays;
	int64_t type = 1;
	if (!int_at(props, "type", int64_t(1), type)) return Variant();
	out["shell"] = type_name(types, type, "Wildfire");
	// int(live.get("hitpoints_", props.get("hitpoints", max_health))): absent
	// keys leave the model's max, known only after its recompute
	const Variant hp = live.has("hitpoints_") ? live["hitpoints_"] : (props.has("hitpoints") ? props["hitpoints"] : Variant());
	if (live.has("hitpoints_") || props.has("hitpoints")) {
		if (!psv::num_ok(hp)) return Variant();
		out["hitpoints"] = psv::as_int(hp);
	}
	if (live.has("maxhitpoints_")) {
		if (!psv::num_ok(live["maxhitpoints_"])) return Variant();
		out["maxhitpoints"] = psv::as_int(live["maxhitpoints_"]);
	}
	if (props.has("ammo")) {
		if (!psv::num_ok(props["ammo"])) return Variant();
		out["ammo"] = psv::as_int(props["ammo"]);
	}
	int64_t implants = 0;
	if (!int_at(props, "impslots", int64_t(0), implants)) return Variant();
	out["implant"] = implants > 0;
	const Variant name = document.get("username", String());
	if (!psv::string_ok(name)) return Variant();
	out["name"] = psv::as_string(name);
	const Variant invulnerable = document.get("admininvul", false);
	if (!psv::bool_ok(invulnerable)) return Variant();
	out["godmode"] = bool(invulnerable);
	// var account: Dictionary = document.accountprops
	Variant account_v;
	if (!member(document, "accountprops", account_v) || account_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary account = account_v;
	int64_t ec = 0;
	if (!int_at(account, "ec", int64_t(0), ec)) return Variant();
	out["ec"] = ec;
	// account.get("progress", {}).get(...): a Dictionary's two-argument get
	const Variant progress_v = account.get("progress", Dictionary());
	if (progress_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary progress = progress_v;
	int64_t uc = 0;
	if (!int_at(progress, "uc", int64_t(0), uc)) return Variant();
	out["uc"] = uc;
	Array keys;
	Array key_entries;
	if (!dict_entries(progress.get("keys", Array()), key_entries)) return Variant();
	for (int64_t i = 0; i < key_entries.size(); ++i) {
		const Dictionary entry = key_entries[i];
		Variant zone, count;
		if (!member(entry, "zone", zone) || !psv::num_ok(zone)) return Variant();
		if (!member(entry, "count", count) || !psv::num_ok(count)) return Variant();
		Array pair;
		pair.append(psv::as_int(zone));
		pair.append(psv::as_int(count));
		keys.append(pair);
	}
	out["keys"] = keys;
	Array stash;
	Array stash_entries;
	if (!dict_entries(progress.get("stash", Array()), stash_entries)) return Variant();
	for (int64_t i = 0; i < stash_entries.size(); ++i) {
		const Dictionary entry = stash_entries[i];
		int64_t slot = -1;
		if (!int_at(entry, "slotpos", int64_t(-1), slot)) return Variant();
		const int64_t chest = (slot >> 8) - 16;
		const int64_t index = slot & 255;
		if (chest < 0 || chest >= stash_keys.size() || index >= STASH_CHEST_SLOTS) continue;
		const Variant choice = item_choice(entry, item_ids, items, tables["item_stats"]);
		if (choice.get_type() == Variant::NIL || fill_marker(choice)) return choice;
		Array row;
		row.append(stash_keys[chest]);
		row.append(index);
		row.append(choice);
		stash.append(row);
	}
	out["stash"] = stash;
	return out;
}

void RetailCharacterRead::_bind_methods() {
	const char *cls = "RetailCharacterRead";
	ClassDB::bind_static_method(cls, D_METHOD("item", "props", "item_ids", "items", "item_stats"), &RetailCharacterRead::item);
	ClassDB::bind_static_method(cls, D_METHOD("loadout", "props", "item_ids", "items", "configs", "last_combat_shell", "tables"),
			&RetailCharacterRead::loadout);
	ClassDB::bind_static_method(cls,
			D_METHOD("plan", "document", "live", "item_ids", "items", "configs", "last_combat_shell", "storage_size", "tables"),
			&RetailCharacterRead::plan);
}
