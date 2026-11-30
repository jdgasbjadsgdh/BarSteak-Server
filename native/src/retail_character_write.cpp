#include "retail_character_write.h"

#include "new_player_tables.h"
#include "player_stats_values.h"
#include "retail_item_codec.h"
#include "retail_shell_stats.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

using namespace godot;

namespace {

const int64_t INVENTORY_BASE = 3840;
const int64_t STASH_BASE = 4096;
const char *const KEPT_RECORD = "retail_native_item";

Dictionary blank_boosts() {
	Dictionary out;
	for (const char *key : { "hp", "ammo", "damage", "armor", "speed", "jump", "crit_chance", "crit_damage" }) out[key] = int64_t(0);
	return out;
}

bool array_like(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::ARRAY || (t >= Variant::PACKED_BYTE_ARRAY && t < Variant::VARIANT_MAX);
}

// StarBreakServer::split_item_rolls (starbreak_server.cpp split_item_record):
// a StatBoost carrying several whole rolls of a stat with a roll step becomes
// a StatBoost per roll; the record is copied only when one is split
Dictionary split_record(const Dictionary &item, const Dictionary &steps) {
	const Dictionary table = steps.get(int64_t(item.get("type", int64_t(0))), Dictionary());
	const Variant boosts_v = item.get("statboosts", Variant());
	if (table.is_empty() || boosts_v.get_type() != Variant::ARRAY) return item;
	const Array boosts = boosts_v;
	Array out;
	bool split = false;
	for (int64_t i = 0; i < boosts.size(); ++i) {
		if (boosts[i].get_type() != Variant::DICTIONARY) {
			out.push_back(boosts[i]);
			continue;
		}
		const Dictionary boost = boosts[i];
		const Variant raw = boost.get("stat", int64_t(0));
		const int64_t stat = raw.get_type() == Variant::DICTIONARY ? int64_t(Dictionary(raw).get("value", int64_t(0))) : int64_t(raw);
		const int64_t step = table.get(stat, int64_t(0)), val = boost.get("val", int64_t(0));
		if (step != 0 && val % step == 0 && val / step >= 2) {
			for (int64_t roll = 0; roll < val / step; ++roll) {
				Dictionary one = boost.duplicate(true);
				one["val"] = step;
				out.push_back(one);
			}
			split = true;
			continue;
		}
		out.push_back(boost);
	}
	if (!split) return item;
	Dictionary copy = item.duplicate(true);
	copy["statboosts"] = out;
	return copy;
}

// RetailItemCodec::item_properties of an item's fields; `kept` its kept
// record (the ItemData's retail_native_item meta), null for none
Dictionary record_of(const Dictionary &fields, const Variant &kept, int64_t type, int64_t slot, const Dictionary &steps,
		const Dictionary &stat_ids, const Array &count_properties) {
	if (type <= 0) return Dictionary();
	const bool has_kept = kept.get_type() == Variant::DICTIONARY;
	Dictionary out = has_kept ? Dictionary(kept).duplicate(true) : Dictionary();
	out["type"] = type;
	if (slot >= 0) out["slotpos"] = slot;
	else out.erase("slotpos");
	if (has_kept) {
		out = split_record(out, steps);
	} else {
		const Array boosts = RetailItemCodec::encode(fields.get("applied_modifiers", Dictionary()), fields.get("modifier_specs", Dictionary()),
				int64_t(fields.get("slot_type", int64_t(0))), stat_ids, count_properties);
		if (!boosts.is_empty()) out["statboosts"] = boosts;
	}
	const Variant boosts = out.get("statboosts", Variant());
	if (boosts.get_type() == Variant::ARRAY) out["statboosts"] = RetailItemCodec::unset_zero_vals(boosts);
	return out;
}

// _write_native_rest's writer: the model's members and its items' records
struct Writer {
	Dictionary tables;
	virtual ~Writer() {}
	virtual Variant get(const char *name) const = 0;
	// native_item(item, slot); false where the script stops
	virtual bool native_item(const Variant &item, int64_t slot, Dictionary &r_out) = 0;

	// _write_loadout(name, original); false where the script stops
	bool write_loadout(const String &name, const Dictionary &original, Dictionary &r_out) {
		Dictionary out = original.duplicate(true);
		out["type"] = Dictionary(tables["types"]).find_key(name);
		// get_shell_cosmetic(name): String(shell_cosmetics.get(name, ""))
		const Variant cosmetics_v = get("shell_cosmetics");
		if (cosmetics_v.get_type() != Variant::DICTIONARY) return false;
		const Variant cosmetic = Dictionary(cosmetics_v).get(name, String());
		if (!psv::string_ok(cosmetic)) return false;
		out["imagemap"] = psv::as_string(cosmetic);
		Array items;
		out["items"] = items;
		const String old_shell = get("shell");
		const bool active = name == old_shell;
		const Variant shell_boosts = get("shell_boost_filled");
		if (!active && shell_boosts.get_type() != Variant::DICTIONARY) return false;
		const Variant filled = active ? get("boost_filled") : Dictionary(shell_boosts).get(name, blank_boosts());
		if (filled.get_type() != Variant::DICTIONARY) return false;
		// get_boost_config() with `shell` set to `name`
		const Array combat = tables["combat_shells"];
		const String boost_shell = combat.has(name) ? name : String(get("_last_combat_shell"));
		const Dictionary configs = tables["configs"];
		const Array config = configs.has(boost_shell) ? Array(configs[boost_shell]) : Array(configs["Wildfire"]);
		out.merge(RetailShellStats::encode(filled, config, tables["boost_fields"], false), true);
		// out["hitpoints"] = int(out.maxhitpoints); out["ammo"] = int(out.maxammo)
		if (!out.has("maxhitpoints") || !psv::num_ok(out["maxhitpoints"])) return false;
		out["hitpoints"] = psv::as_int(out["maxhitpoints"]);
		if (!out.has("maxammo") || !psv::num_ok(out["maxammo"])) return false;
		out["ammo"] = psv::as_int(out["maxammo"]);
		out["mainslots"] = int64_t(1);
		out["secslots"] = int64_t(1);
		out["invslots"] = int64_t(8);
		out["impslots"] = bool(get("implant_slot_unlocked")) ? int64_t(1) : int64_t(0);
		const Variant equipment = get("shell_equipment"), bags = get("shell_inventory_slots");
		if (!active && (equipment.get_type() != Variant::DICTIONARY || bags.get_type() != Variant::DICTIONARY)) return false;
		const Variant gear_v = active ? get("equipment") : Dictionary(equipment).get(name, Dictionary());
		if (gear_v.get_type() != Variant::DICTIONARY) return false;
		const Variant bag_v = active ? get("inventory_slots") : Dictionary(bags).get(name, Array());
		if (!array_like(bag_v)) return false;
		const Dictionary gear = gear_v;
		const Dictionary slots = tables["slots"];
		const Array slot_ids = slots.keys();
		for (int64_t i = 0; i < slot_ids.size(); ++i) {
			Dictionary record;
			if (!native_item(gear.get(slots[slot_ids[i]], Variant()), psv::as_int(slot_ids[i]), record)) return false;
			if (!record.is_empty()) items.append(record);
		}
		const Array bag = bag_v;
		for (int64_t i = 0; i < bag.size(); ++i) {
			Dictionary record;
			if (!native_item(bag[i], INVENTORY_BASE + i, record)) return false;
			if (!record.is_empty()) items.append(record);
		}
		r_out = out;
		return true;
	}

	// _write_native_rest(out, replace_items): `out`, or null with it untouched
	Variant rest(Dictionary out, bool replace_items) {
		Dictionary account, progress, props;
		Array slotted, stash_items;
		if (replace_items) {
			// var account: Dictionary = out.accountprops
			if (!out.has("accountprops") || out["accountprops"].get_type() != Variant::DICTIONARY) return Variant();
			account = out["accountprops"];
			const Variant progress_v = account.get("progress", Dictionary());
			if (progress_v.get_type() != Variant::DICTIONARY) return Variant();
			progress = progress_v;
			if (!out.has("charprops") || out["charprops"].get_type() != Variant::DICTIONARY) return Variant();
			if (!write_loadout(get("shell"), out["charprops"], props)) return Variant();
			const Variant storage_v = get("shell_storage");
			if (!array_like(storage_v)) return Variant();
			const Array storage = storage_v;
			for (int64_t i = 0; i < storage.size(); ++i) {
				if (!psv::is_text(storage[i])) return Variant();
				const String name = storage[i];
				if (name.is_empty()) continue;
				Dictionary stored;
				if (!write_loadout(name, Dictionary(), stored)) return Variant();
				stored["charslotid"] = i;
				stored["charid"] = int64_t(100) + i;
				slotted.append(stored);
			}
			const Variant stash_v = get("stash");
			if (stash_v.get_type() != Variant::DICTIONARY) return Variant();
			const Dictionary stash = stash_v;
			const Array keys = tables["stash_keys"];
			for (int64_t chest = 0; chest < keys.size(); ++chest) {
				// var contents: Array = stash.get(STASH_KEYS[chest], [])
				const Variant contents_v = stash.get(keys[chest], Array());
				if (!array_like(contents_v)) return Variant();
				const Array contents = contents_v;
				for (int64_t i = 0; i < contents.size(); ++i) {
					Dictionary record;
					if (!native_item(contents[i], STASH_BASE + chest * 256 + i, record)) return Variant();
					if (!record.is_empty()) stash_items.append(record);
				}
			}
		}
		// var meta: Dictionary = out.get("_simulator", {}).duplicate(true)
		const Variant meta_v = out.get("_simulator", Dictionary());
		if (meta_v.get_type() != Variant::DICTIONARY) return Variant();
		const Variant completions = get("mission_completions");
		if (completions.get_type() != Variant::DICTIONARY) return Variant();
		Dictionary meta = Dictionary(meta_v).duplicate(true);
		Dictionary simulator;
		simulator["level"] = get("level");
		simulator["experience"] = get("experience");
		simulator["mission_completions"] = Dictionary(completions).duplicate();
		simulator["quick_mode"] = get("quick_mode");
		meta.merge(simulator, true);
		// everything is known: write it, in the script's order
		if (replace_items) {
			out["playertype"] = int64_t(1);
			out["charprops"] = props;
			out["slottedcharprops"] = slotted;
			progress["stash"] = stash_items;
			account["progress"] = progress;
		}
		out["_simulator"] = meta;
		return out;
	}
};

// A plain model (the standalone server's): its members in a Dictionary,
// items as their fields with the kept record under "retail_native_item"
struct PlainWriter : Writer {
	Dictionary state, names, steps;
	Variant get(const char *name) const override { return state.get(name, Variant()); }
	bool native_item(const Variant &item, int64_t slot, Dictionary &r_out) override {
		r_out = Dictionary();
		if (item.get_type() == Variant::NIL) return true;
		if (item.get_type() != Variant::DICTIONARY) return false;
		const Dictionary fields = item;
		const int64_t type = NewPlayerTables::item_type(fields, names);
		r_out = record_of(fields, fields.get(KEPT_RECORD, Variant()), type, slot, steps, tables["item_stats"], tables["count_properties"]);
		return true;
	}
};

} // namespace

Variant RetailCharacterWrite::rest(Object *model, Dictionary out, bool replace_items, Object *endpoint, const Callable &loot_clip,
		const Callable &roll_steps, const Dictionary &tables) {
	(void)model, (void)out, (void)replace_items, (void)endpoint, (void)loot_clip, (void)roll_steps, (void)tables;
	return Variant();
}

Variant RetailCharacterWrite::item(const Variant &item, int64_t slot, Object *endpoint, const Callable &loot_clip,
		const Callable &roll_steps, const Dictionary &tables) {
	(void)item, (void)slot, (void)endpoint, (void)loot_clip, (void)roll_steps, (void)tables;
	return Variant();
}

Dictionary RetailCharacterWrite::split_rolls(const Dictionary &record, const Dictionary &steps) { return split_record(record, steps); }

Variant RetailCharacterWrite::plain_item(const Variant &fields, int64_t slot, const Dictionary &names, const Dictionary &steps,
		const Dictionary &tables) {
	PlainWriter w;
	w.tables = tables;
	w.names = names;
	w.steps = steps;
	Dictionary record;
	if (!w.native_item(fields, slot, record)) return Variant();
	return record;
}

Variant RetailCharacterWrite::plain_rest(const Dictionary &state, Dictionary out, bool replace_items, const Dictionary &names,
		const Dictionary &steps, const Dictionary &tables) {
	PlainWriter w;
	w.state = state;
	w.tables = tables;
	w.names = names;
	w.steps = steps;
	return w.rest(out, replace_items);
}

void RetailCharacterWrite::_bind_methods() {
	const char *cls = "RetailCharacterWrite";
	ClassDB::bind_static_method(cls, D_METHOD("rest", "model", "out", "replace_items", "endpoint", "loot_clip", "roll_steps", "tables"),
			&RetailCharacterWrite::rest);
	ClassDB::bind_static_method(cls, D_METHOD("item", "item", "slot", "endpoint", "loot_clip", "roll_steps", "tables"),
			&RetailCharacterWrite::item);
	ClassDB::bind_static_method(cls, D_METHOD("split_rolls", "record", "steps"), &RetailCharacterWrite::split_rolls);
	ClassDB::bind_static_method(cls, D_METHOD("plain_item", "fields", "slot", "names", "steps", "tables"), &RetailCharacterWrite::plain_item);
	ClassDB::bind_static_method(cls, D_METHOD("plain_rest", "state", "out", "replace_items", "names", "steps", "tables"),
			&RetailCharacterWrite::plain_rest);
}
