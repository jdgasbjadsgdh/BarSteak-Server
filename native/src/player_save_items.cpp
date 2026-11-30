#include "player_save_items.h"

#include "ip_values.h"
#include "item_data_rules.h"
#include "player_save_shape.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string_name.hpp>

using namespace godot;

namespace {

// base.forms: an ItemData's (Object::get) or a field Dictionary's; false
// where the item is neither
bool forms_of(const Variant &base, Dictionary &r_forms) {
	if (base.get_type() == Variant::DICTIONARY) {
		const Variant forms = Dictionary(base).get("forms", Dictionary());
		if (forms.get_type() != Variant::DICTIONARY) return false;
		r_forms = forms;
		return true;
	}
	return false;
}

// the modifiers with_modifiers would give `base` for `requested`; false where the script stops
bool applied_for(const Variant &base, const Dictionary &requested, Dictionary &r_applied) {
	const Variant plan = ItemDataRules::with_modifiers(base, requested);
	if (plan.get_type() != Variant::DICTIONARY) return false;
	r_applied = Dictionary(plan)["applied"];
	return true;
}

Dictionary choose(const String &id, const char *what, const Variant &value) {
	Dictionary out;
	out["id"] = id;
	out[what] = value;
	return out;
}

// _item_from_save(entry)
Variant from_save(const Variant &entry, const Dictionary &items) {
	if (entry.get_type() != Variant::DICTIONARY) return Dictionary();
	const Dictionary record = entry;
	// String(entry.get("id", ""))
	const Variant id_v = record.get("id", String());
	if (!psv::string_ok(id_v)) return Variant();
	const String id = psv::as_string(id_v);
	if (id.is_empty()) return Dictionary();
	// Items.get_item(id): _items.get(ItemData.normalize_key(id))
	const Variant base = items.get(ItemDataRules::normalize_key(id), Variant());
	if (base.get_type() == Variant::NIL) {
		Dictionary out;
		out["warning"] = String("Saved item id no longer exists, dropping it: ") + id;
		return out;
	}
	Dictionary forms;
	if (!forms_of(base, forms)) return Variant();
	const Variant mods_v = PlayerSaveShape::coerce_mods(record.get("mods", Dictionary()));
	if (mods_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary mods = mods_v;
	if (forms.is_empty()) {
		// Items.create_item(id, mods): base.with_modifiers(mods)
		Dictionary applied;
		if (!applied_for(base, mods, applied)) return Variant();
		return choose(id, "mods", mods);
	}
	// a form-locked item: the form whose modifiers are the saved ones, else the first
	Array numbers = forms.keys();
	numbers.sort();
	for (int64_t i = 0; i < numbers.size(); ++i) {
		// Items.create_form(id, int(number))
		if (!psv::num_ok(numbers[i])) return Variant();
		const int64_t number = psv::as_int(numbers[i]);
		if (!forms.has(number)) continue;
		const Variant requested = forms[number];
		if (requested.get_type() != Variant::DICTIONARY) return Variant();
		Dictionary applied;
		if (!applied_for(base, requested, applied)) return Variant();
		const Variant same = PlayerSaveShape::mods_equal(applied, mods);
		if (same.get_type() != Variant::BOOL) return Variant();
		if (bool(same)) return choose(id, "form", number);
	}
	const int64_t first = psv::as_int(numbers[0]);
	if (!forms.has(first)) return Dictionary();
	return choose(id, "form", first);
}

// a saved loadout's choices: false where the script stops
bool loadout(const Variant &equipment_v, const Variant &inventory_v, const String &shell, const Array &slot_order,
		int64_t capacity, const Dictionary &items, Array &r_out) {
	if (equipment_v.get_type() != Variant::DICTIONARY) return false;
	const Dictionary equipment = equipment_v;
	Dictionary gear;
	for (int64_t i = 0; i < slot_order.size(); ++i) {
		const Variant choice = from_save(equipment.get(slot_order[i], Variant()), items);
		if (choice.get_type() == Variant::NIL) return false;
		gear[slot_order[i]] = choice;
	}
	// var saved_inventory: Array = ...
	if (!ipv::is_array(inventory_v) && !ipv::is_packed(inventory_v)) return false;
	const Array inventory = inventory_v;
	Array bag;
	const int64_t count = inventory.size() < capacity ? inventory.size() : capacity;
	for (int64_t i = 0; i < count; ++i) {
		const Variant choice = from_save(inventory[i], items);
		if (choice.get_type() == Variant::NIL) return false;
		bag.append(choice);
	}
	Array row;
	row.append(shell);
	row.append(gear);
	row.append(bag);
	r_out.append(row);
	return true;
}

} // namespace

Variant PlayerSaveItems::from_save(const Variant &entry, const Dictionary &items) { return ::from_save(entry, items); }

Variant PlayerSaveItems::plan(const Dictionary &data, const String &loadout_shell, const Array &combat_shells,
		const Array &slot_order, int64_t inventory_capacity, const Dictionary &items) {
	const Variant saved_v = data.get("shell_loadouts", Dictionary());
	if (saved_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary saved = saved_v;
	Array loadouts;
	const bool legacy = saved.is_empty();
	if (legacy) {
		// the save from before per-shell loadouts: the loadout shell's
		// (shell_equipment[legacy_shell] holds only the combat shells)
		if (!combat_shells.has(loadout_shell)) return Variant();
		if (!loadout(data.get("equipment", Dictionary()), data.get("inventory", Array()), loadout_shell, slot_order,
					inventory_capacity, items, loadouts))
			return Variant();
	} else {
		for (int64_t s = 0; s < combat_shells.size(); ++s) {
			const Variant record_v = saved.get(combat_shells[s], Dictionary());
			if (record_v.get_type() != Variant::DICTIONARY) return Variant();
			const Dictionary record = record_v;
			if (!loadout(record.get("equipment", Dictionary()), record.get("inventory", Array()), combat_shells[s], slot_order,
						inventory_capacity, items, loadouts))
				return Variant();
		}
	}
	const Variant stash_v = data.get("stash", Dictionary());
	if (stash_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary stash = stash_v;
	Array chests;
	const Array keys = stash.keys();
	for (int64_t k = 0; k < keys.size(); ++k) {
		Array entries;
		if (!ipv::iterate(stash[keys[k]], entries)) return Variant();
		Array contents;
		for (int64_t e = 0; e < entries.size(); ++e) {
			const Variant choice = ::from_save(entries[e], items);
			if (choice.get_type() == Variant::NIL) return Variant();
			contents.append(choice);
		}
		// stash[String(chest_key)] = contents
		if (!psv::string_ok(keys[k])) return Variant();
		Array row;
		row.append(psv::as_string(keys[k]));
		row.append(contents);
		chests.append(row);
	}
	Dictionary out;
	out["legacy"] = legacy;
	out["loadouts"] = loadouts;
	out["stash"] = chests;
	return out;
}

void PlayerSaveItems::_bind_methods() {
	ClassDB::bind_static_method("PlayerSaveItems", D_METHOD("from_save", "entry", "items"), &PlayerSaveItems::from_save);
	ClassDB::bind_static_method("PlayerSaveItems",
			D_METHOD("plan", "data", "loadout_shell", "combat_shells", "slot_order", "inventory_capacity", "items"),
			&PlayerSaveItems::plan);
}
