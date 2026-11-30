#include "retail_character_native.h"

#include "player_save_data.h"
#include "player_save_shape.h"
#include "player_stats_values.h"
#include "retail_item_codec.h"
#include "retail_shell_stats.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string.hpp>

#include <algorithm>
#include <vector>

using namespace godot;

Variant RetailCharacterNative::write_changes(const Dictionary &document, const Dictionary &before, const Array &fields,
		const Array &config, const Dictionary &boost_fields) {
	if (fields.size() != FIELD_COUNT) return Variant();
	// the members are typed in the script
	static const Variant::Type TYPES[FIELD_COUNT] = {
		Variant::DICTIONARY, Variant::INT, Variant::BOOL, Variant::STRING, Variant::INT, Variant::INT, Variant::DICTIONARY,
		Variant::STRING, Variant::BOOL,
	};
	for (int i = 0; i < FIELD_COUNT; ++i) {
		if (fields[i].get_type() != TYPES[i]) return Variant();
	}
	const Dictionary boost_filled = fields[BOOST_FILLED];
	const int64_t health = fields[HEALTH];
	const bool implant = fields[IMPLANT_SLOT_UNLOCKED];
	const String cosmetic = fields[SHELL_COSMETIC];
	const int64_t ec = fields[EC], uc = fields[UC];
	const Dictionary keys = fields[KEYS];
	const String player_name = fields[PLAYER_NAME];
	const bool godmode = fields[GODMODE];

	// `out.charprops`, `out.accountprops`, `account.get("progress", {})`: typed Dictionary locals
	if (!document.has("charprops") || document["charprops"].get_type() != Variant::DICTIONARY) return Variant();
	if (!document.has("accountprops") || document["accountprops"].get_type() != Variant::DICTIONARY) return Variant();
	if (Dictionary(document["accountprops"]).get("progress", Dictionary()).get_type() != Variant::DICTIONARY) return Variant();
	// `before.<part>`: the part is there, and of the kind it is compared as
	for (const char *part : { "boost_filled", "implant_slot_unlocked", "shell_cosmetic", "ec", "uc", "keys", "player_name" }) {
		if (!before.has(String(part))) return Variant();
	}
	const Variant before_boosts = before["boost_filled"], before_keys = before["keys"];
	// a Dictionary compares with a Dictionary or with null (MEASURED: `{} != null` is true, no error)
	const auto comparable = [](const Variant &v) { return v.get_type() == Variant::DICTIONARY || v.get_type() == Variant::NIL; };
	if (!comparable(before_boosts) || !comparable(before_keys)) return Variant();
	const Variant before_health = before.get("_health", health), before_godmode = before.get("_godmode", godmode);
	const Variant before_implant = before["implant_slot_unlocked"], before_cosmetic = before["shell_cosmetic"];
	const Variant before_ec = before["ec"], before_uc = before["uc"], before_name = before["player_name"];
	if (!psv::num_ok(before_health) || !psv::bool_ok(before_implant) || !psv::string_ok(before_cosmetic) || !psv::num_ok(before_ec)
			|| !psv::num_ok(before_uc) || !psv::string_ok(before_name) || !psv::bool_ok(before_godmode)) {
		return Variant();
	}
	const Variant saved_keys = PlayerSaveShape::int_keyed_for_save(keys);
	if (saved_keys.get_type() == Variant::NIL) return Variant();

	Dictionary out = document.duplicate(true);
	Dictionary props = out["charprops"];
	Dictionary account = out["accountprops"];
	if (before_boosts.get_type() == Variant::NIL || boost_filled != Dictionary(before_boosts)) props.merge(RetailShellStats::encode(boost_filled, config, boost_fields, true), true);
	if (health != psv::as_int(before_health)) props["hitpoints"] = health;
	if (implant != bool(before_implant)) props["impslots"] = int64_t(implant ? 1 : 0);
	if (cosmetic != psv::as_string(before_cosmetic)) props["imagemap"] = cosmetic;
	if (ec != psv::as_int(before_ec)) account["ec"] = ec;
	Dictionary progress = account.get("progress", Dictionary());
	if (uc != psv::as_int(before_uc)) progress["uc"] = uc;
	if (before_keys.get_type() == Variant::NIL || Dictionary(saved_keys) != Dictionary(before_keys)) {
		Array entries;
		const Array zones = keys.keys();
		for (int64_t i = 0; i < zones.size(); ++i) {
			Dictionary entry;
			entry["zone"] = psv::as_int(zones[i]);
			entry["count"] = psv::as_int(keys[zones[i]]);
			entries.append(entry);
		}
		progress["keys"] = entries;
	}
	if (!progress.is_empty()) account["progress"] = progress;
	if (player_name != psv::as_string(before_name)) out["username"] = player_name.is_empty() ? String("Player") : player_name;
	if (godmode != bool(before_godmode)) out["admininvul"] = godmode;
	return out;
}

namespace {

const char *const COMBAT_SHELLS[] = { "Wildfire", "Duskwing", "Ironclad", "Fabricator" };
const char *const EQUIPMENT_SLOT_ORDER[] = { "main", "second", "special", "mobility", "body", "implant" };
const int64_t INVENTORY_CAPACITY = 8, MAX_APPLIED_MODIFIERS = 4;

bool combat_shell(const String &name) {
	for (const char *shell : COMBAT_SHELLS) {
		if (name == shell) return true;
	}
	return false;
}

Dictionary blank_boosts() {
	Dictionary out;
	for (const char *key : { "hp", "ammo", "damage", "armor", "speed", "jump", "crit_chance", "crit_damage" }) out[String(key)] = int64_t(0);
	return out;
}

// A Dictionary read by an integer key that may be text (after JSON)
Variant by_number(const Dictionary &table, int64_t number) {
	const Array keys = table.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (psv::num_ok(keys[i]) && psv::as_int(keys[i]) == number) return table[keys[i]];
	}
	return Variant();
}

// The command model's item: a catalogue entry with the modifiers it carries.
struct Item {
	bool valid = false;
	Dictionary entry; // the catalogue's
	Dictionary applied; // ItemData.applied_modifiers
	int64_t carried = 0;
};

struct Catalogue {
	Dictionary items;
	Array count_properties;
	Dictionary item_stats;

	// ItemData.with_modifiers: the modifiers of `requested` the item takes
	Item with_modifiers(const Dictionary &entry, const Dictionary &requested) const {
		Item item;
		item.valid = true;
		item.entry = entry;
		const Dictionary specs = entry.get("modifier_specs", Dictionary());
		const Array keys = requested.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			if (!psv::string_ok(keys[i])) continue;
			const String key = psv::as_string(keys[i]);
			if (!specs.has(key) || specs[key].get_type() != Variant::DICTIONARY) continue;
			const Dictionary spec = specs[key];
			const Variant value = requested[keys[i]];
			if (String(spec.get("kind", "number")) == "flag") {
				if (!psv::bool_ok(value) || !bool(value)) continue;
				if (item.carried + 1 > MAX_APPLIED_MODIFIERS) break;
				item.applied[key] = true;
				item.carried += 1;
				continue;
			}
			if (!psv::num_ok(value)) continue;
			const Variant max_rank = spec.get("max_rank", int64_t(1));
			const int64_t high = psv::num_ok(max_rank) ? psv::as_int(max_rank) : 1;
			int64_t rank = psv::as_int(value);
			rank = rank < 0 ? 0 : (rank > high ? high : rank);
			if (rank <= 0) continue;
			const bool count = RetailItemCodec::is_count_modifier(spec, count_properties);
			int64_t weight = count ? std::max(rank, int64_t(1)) : 1;
			if (item.carried + weight > MAX_APPLIED_MODIFIERS) {
				// a count field's steps are separate modifiers: the ones that fit stay
				if (!count || item.carried >= MAX_APPLIED_MODIFIERS) break;
				rank = MAX_APPLIED_MODIFIERS - item.carried;
				weight = rank;
			}
			item.applied[key] = rank;
			item.carried += weight;
		}
		return item;
	}

	// Items.get_item: by ItemData.normalize_key
	bool find(const String &id, Dictionary &entry) const {
		const String key = id.strip_edges().to_lower().replace("-", "_").replace(" ", "_");
		if (!items.has(key) || items[key].get_type() != Variant::DICTIONARY) return false;
		entry = items[key];
		return true;
	}

	// PlayerStats._item_from_save. Where a part of the script stops on a type
	// error it goes on with that part's default (no item, no modifiers).
	Item from_save(const Variant &saved) const {
		if (saved.get_type() != Variant::DICTIONARY) return Item();
		const Dictionary record = saved;
		const Variant id_value = record.get("id", String());
		if (!psv::string_ok(id_value)) return Item();
		const String id = psv::as_string(id_value);
		Dictionary entry;
		if (id.is_empty() || !find(id, entry)) return Item();
		const Variant coerced = PlayerSaveShape::coerce_mods(record.get("mods", Dictionary()));
		const Dictionary mods = coerced.get_type() == Variant::DICTIONARY ? Dictionary(coerced) : Dictionary();
		const Dictionary forms = entry.get("forms", Dictionary());
		if (forms.is_empty()) return with_modifiers(entry, mods);
		// a form-locked item is one of its forms: the one with these modifiers, else its first
		std::vector<int64_t> numbers;
		const Array form_keys = forms.keys();
		for (int64_t i = 0; i < form_keys.size(); ++i) {
			if (psv::num_ok(form_keys[i])) numbers.push_back(psv::as_int(form_keys[i]));
		}
		std::sort(numbers.begin(), numbers.end());
		for (const int64_t number : numbers) {
			const Variant form = by_number(forms, number);
			if (form.get_type() != Variant::DICTIONARY) continue;
			const Item candidate = with_modifiers(entry, form);
			const Variant same = PlayerSaveShape::mods_equal(candidate.applied, mods);
			if (same.get_type() == Variant::BOOL && bool(same)) return candidate;
		}
		if (numbers.empty()) return Item();
		const Variant first = by_number(forms, numbers[0]);
		return first.get_type() == Variant::DICTIONARY ? with_modifiers(entry, first) : Item();
	}

	bool usable_by(const Item &item, const String &shell) const {
		const Array shells = item.entry.get("usable_by", Array());
		return shells.is_empty() || shells.has(shell);
	}

	// RetailCharacter.native_item: the ItemProperties of an item in `slot`
	bool record(const Item &item, int64_t slot, Dictionary &out) const {
		if (!item.valid) return false;
		const Array types = item.entry.get("types", Array());
		if (item.carried < 0 || item.carried >= types.size() || !psv::num_ok(types[item.carried])) return false;
		const int64_t type = psv::as_int(types[item.carried]);
		if (type <= 0) return false;
		out = Dictionary();
		out["type"] = type;
		out["slotpos"] = slot;
		const Variant slot_type = item.entry.get("slot_type", int64_t(0));
		const Array boosts = RetailItemCodec::encode(item.applied, item.entry.get("modifier_specs", Dictionary()),
				psv::num_ok(slot_type) ? psv::as_int(slot_type) : 0, item_stats, count_properties);
		if (!boosts.is_empty()) out["statboosts"] = RetailItemCodec::unset_zero_vals(boosts);
		return true;
	}
};

struct Loadout {
	Item gear[6];
	std::vector<Item> bag = std::vector<Item>(size_t(INVENTORY_CAPACITY));
};

int slot_index(const String &slot) {
	for (int i = 0; i < 6; ++i) {
		if (slot == EQUIPMENT_SLOT_ORDER[i]) return i;
	}
	return -1;
}

int shell_index(const String &name) {
	for (int i = 0; i < 4; ++i) {
		if (name == COMBAT_SHELLS[i]) return i;
	}
	return -1;
}

} // namespace

Variant RetailCharacterNative::new_player(const Dictionary &default_character, const Variant &profile, bool stock_only, const Dictionary &tables) {
	Catalogue catalogue;
	catalogue.items = tables.get("items", Dictionary());
	catalogue.count_properties = tables.get("count_properties", Array());
	catalogue.item_stats = tables.get("item_stats", Dictionary());
	const Dictionary boost_configs = tables.get("boosts", Dictionary()), boost_fields = tables.get("boost_fields", Dictionary());
	const Dictionary types = tables.get("types", Dictionary()), slots = tables.get("slots", Dictionary());
	const Array stash_keys = tables.get("stash_keys", Array()), default_storage = tables.get("default_storage", Array());
	const Array pillar_zones = tables.get("pillar_zones", Array());
	const int64_t bays = psv::as_int(tables.get("bays", int64_t(5))), capacity = psv::as_int(tables.get("storage_capacity", int64_t(4)));
	const int64_t max_level = psv::as_int(tables.get("max_level", int64_t(20)));
	const int64_t new_keys = psv::as_int(tables.get("new_player_keys", int64_t(5)));
	// mission_score.gd's level thresholds, as whole numbers
	Array level_xp;
	{
		const Array source = tables.get("level_xp", Array());
		for (int64_t i = 0; i < source.size(); ++i) level_xp.append(psv::as_int(source[i]));
	}

	// read_native: what write_native later compares the new player with
	if (!default_character.has("charprops") || default_character["charprops"].get_type() != Variant::DICTIONARY) return Variant();
	if (!default_character.has("accountprops") || default_character["accountprops"].get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary default_props = default_character["charprops"], default_account = default_character["accountprops"];
	const Variant progress_value = default_account.get("progress", Dictionary());
	if (progress_value.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary default_progress = progress_value;
	Dictionary before;
	{
		const Variant ec = default_account.get("ec", int64_t(0)), uc = default_progress.get("uc", int64_t(0));
		const Variant name = default_character.get("username", String()), god = default_character.get("admininvul", false);
		const Variant key_rows = default_progress.get("keys", Array());
		if (!psv::num_ok(ec) || !psv::num_ok(uc) || !psv::string_ok(name) || !psv::bool_ok(god) || key_rows.get_type() != Variant::ARRAY) return Variant();
		Dictionary held;
		const Array rows = key_rows;
		for (int64_t i = 0; i < rows.size(); ++i) {
			if (rows[i].get_type() != Variant::DICTIONARY) return Variant();
			const Dictionary row = rows[i];
			if (!row.has("zone") || !row.has("count") || !psv::num_ok(row["zone"]) || !psv::num_ok(row["count"])) return Variant();
			held[psv::as_int(row["zone"])] = psv::as_int(row["count"]);
		}
		before["ec"] = psv::as_int(ec);
		before["uc"] = psv::as_int(uc);
		before["keys"] = PlayerSaveShape::int_keyed_for_save(held);
		before["player_name"] = psv::as_string(name);
		before["_godmode"] = bool(god);
	}
	const Variant simulator = default_character.get("_simulator", Dictionary());
	if (simulator.get_type() != Variant::DICTIONARY) return Variant();
	const Variant quick = Dictionary(simulator).get("quick_mode", false);
	if (!psv::bool_ok(quick)) return Variant();

	// reset_to_new_player
	String shell("Wildfire"), last("Wildfire"), cosmetic, player_name;
	Array storage; // the bays
	for (int64_t i = 0; i < capacity; ++i) storage.append(i < default_storage.size() ? Variant(default_storage[i]) : Variant(String()));
	Dictionary cosmetics, shell_boosts, keys, completions;
	for (const char *name : COMBAT_SHELLS) cosmetics[String(name)] = String();
	shell_boosts[String("Wildfire")] = blank_boosts();
	shell_boosts[String("Duskwing")] = blank_boosts();
	for (int64_t i = 0; i < pillar_zones.size(); ++i) keys[psv::as_int(pillar_zones[i])] = new_keys;
	int64_t ec = 0, uc = 0, level = 1, experience = 0;
	bool implant = false;
	Loadout loadouts[4];
	Dictionary stash; // chest key -> Array of saved items, as the profile has them
	bool granted = false;

	if (!stock_only && profile.get_type() == Variant::DICTIONARY) {
		// grant_starting_profile: the profile over the new player's own save
		const Dictionary starting = profile;
		Dictionary data;
		data["version"] = int64_t(1);
		data["starting_profile_revision"] = String();
		data["player_name"] = String();
		data["level"] = int64_t(1);
		data["experience"] = int64_t(0);
		data["mission_completions"] = Dictionary();
		data["shell"] = shell;
		data["last_combat_shell"] = last;
		data["shell_storage"] = storage.duplicate();
		data["shell_cosmetic"] = String();
		data["shell_cosmetics"] = cosmetics.duplicate();
		data["owned_skins"] = Array();
		data["ec"] = int64_t(0);
		data["uc"] = int64_t(0);
		data["keys"] = PlayerSaveShape::int_keyed_for_save(keys);
		data["implant_slot_unlocked"] = false;
		data["ironclad_joined"] = true;
		data["boost_filled"] = blank_boosts();
		data["shell_boost_filled"] = shell_boosts.duplicate(true);
		data["fabricator_joined"] = true;
		data["shell_loadouts"] = Dictionary();
		data["equipment"] = Dictionary();
		data["inventory"] = Array();
		data["stash"] = Dictionary();
		const Array profile_keys = tables.get("starting_profile_keys", Array());
		for (int64_t i = 0; i < profile_keys.size(); ++i) {
			if (starting.has(profile_keys[i])) data[profile_keys[i]] = starting[profile_keys[i]];
		}
		data["ironclad_joined"] = true;
		data["fabricator_joined"] = true;
		data["starting_profile_revision"] = tables.get("revision", String());

		// apply_save_data(data, false); a profile that is not a save leaves the stock kit
		const Variant shape = PlayerSaveShape::shape_ok(data);
		if (shape.get_type() == Variant::BOOL && bool(shape)) {
			const Variant plan_value = PlayerSaveData::plan(data, false, String(), max_level, capacity, level_xp,
					psv::as_int(tables.get("max_xp", int64_t(2147483647))), tables.get("missions", Array()), default_storage);
			if (plan_value.get_type() != Variant::ARRAY) return Variant();
			const Array plan = plan_value;
			player_name = plan[PlayerSaveData::PLAN_PLAYER_NAME];
			level = plan[PlayerSaveData::PLAN_LEVEL];
			experience = plan[PlayerSaveData::PLAN_EXPERIENCE];
			completions = plan[PlayerSaveData::PLAN_MISSION_COMPLETIONS];
			shell = plan[PlayerSaveData::PLAN_SHELL];
			last = plan[PlayerSaveData::PLAN_LAST_COMBAT_SHELL];
			storage = plan[PlayerSaveData::PLAN_SHELL_STORAGE];
			cosmetic = plan[PlayerSaveData::PLAN_SHELL_COSMETIC];
			cosmetics = plan[PlayerSaveData::PLAN_SHELL_COSMETICS];
			// _initialize_shell_cosmetics
			for (const char *name : COMBAT_SHELLS) {
				if (!cosmetics.has(String(name))) cosmetics[String(name)] = String(name) == "Wildfire" ? cosmetic : String();
			}
			ec = plan[PlayerSaveData::PLAN_EC];
			uc = plan[PlayerSaveData::PLAN_UC];
			keys = plan[PlayerSaveData::PLAN_KEYS];
			implant = plan[PlayerSaveData::PLAN_IMPLANT_SLOT_UNLOCKED];
			// _initialize_shell_boosts, the saved boosts, _activate_shell_boosts
			if (combat_shell(shell)) {
				if (!shell_boosts.has(shell)) shell_boosts[shell] = blank_boosts();
				last = shell;
			}
			if (PlayerSaveData::apply_boosts(shell_boosts, data).get_type() == Variant::NIL) return Variant();
			const String worn = combat_shell(shell) ? shell : last;
			if (!shell_boosts.has(worn)) shell_boosts[worn] = blank_boosts();
			last = worn;

			// _apply_saved_items
			const Dictionary saved_loadouts = data.get("shell_loadouts", Dictionary());
			if (saved_loadouts.is_empty()) {
				Loadout &target = loadouts[shell_index(worn)];
				const Dictionary gear = data.get("equipment", Dictionary());
				for (int i = 0; i < 6; ++i) {
					const Item item = catalogue.from_save(gear.get(String(EQUIPMENT_SLOT_ORDER[i]), Variant()));
					if (item.valid && catalogue.usable_by(item, worn)) target.gear[i] = item;
				}
				const Array bag = data.get("inventory", Array());
				for (int64_t i = 0; i < std::min(bag.size(), INVENTORY_CAPACITY); ++i) target.bag[size_t(i)] = catalogue.from_save(bag[i]);
			} else {
				for (int s = 0; s < 4; ++s) {
					const String name(COMBAT_SHELLS[s]);
					const Variant record_value = saved_loadouts.get(name, Dictionary());
					if (record_value.get_type() != Variant::DICTIONARY) return Variant();
					const Dictionary record = record_value;
					const Variant gear_value = record.get("equipment", Dictionary()), bag_value = record.get("inventory", Array());
					if (gear_value.get_type() != Variant::DICTIONARY || bag_value.get_type() != Variant::ARRAY) return Variant();
					const Dictionary gear = gear_value;
					for (int i = 0; i < 6; ++i) {
						const Item item = catalogue.from_save(gear.get(String(EQUIPMENT_SLOT_ORDER[i]), Variant()));
						if (item.valid && catalogue.usable_by(item, name)) loadouts[s].gear[i] = item;
					}
					const Array bag = bag_value;
					for (int64_t i = 0; i < std::min(bag.size(), INVENTORY_CAPACITY); ++i) loadouts[s].bag[size_t(i)] = catalogue.from_save(bag[i]);
				}
			}
			const Dictionary saved_stash = data.get("stash", Dictionary());
			const Array chests = saved_stash.keys();
			for (int64_t i = 0; i < chests.size(); ++i) {
				if (!psv::string_ok(chests[i]) || saved_stash[chests[i]].get_type() != Variant::ARRAY) return Variant();
				stash[psv::as_string(chests[i])] = saved_stash[chests[i]];
			}
			granted = true;
		}
	}
	if (!granted) {
		// _grant_starting_gear: each shell's stock kit, by slot
		const Dictionary stock = tables.get("stock", Dictionary());
		for (int s = 0; s < 4; ++s) {
			const Array ids = stock.get(String(COMBAT_SHELLS[s]), Array());
			for (int64_t i = 0; i < ids.size(); ++i) {
				Dictionary entry;
				if (!psv::string_ok(ids[i]) || !catalogue.find(psv::as_string(ids[i]), entry)) continue;
				const int slot = slot_index(String(entry.get("slot", "main")));
				if (slot < 0 || loadouts[s].gear[slot].valid) continue;
				// Items.get_item: the catalogue's own item, as it stands
				Item item;
				item.valid = true;
				item.entry = entry;
				item.applied = entry.get("applied", Dictionary());
				loadouts[s].gear[slot] = item;
			}
		}
	}
	// RetailCharacter keeps five bays
	while (storage.size() < bays) storage.append(String());

	// write_native(before, true): what changed, then every loadout and the Home chests
	const String worn = combat_shell(shell) ? shell : last;
	const Dictionary boost_filled = shell_boosts.get(worn, blank_boosts());
	before["boost_filled"] = boost_filled;
	before["implant_slot_unlocked"] = implant;
	before["shell_cosmetic"] = cosmetic;
	Array fields;
	fields.resize(FIELD_COUNT);
	fields[BOOST_FILLED] = boost_filled;
	fields[HEALTH] = int64_t(0);
	fields[IMPLANT_SLOT_UNLOCKED] = implant;
	fields[SHELL_COSMETIC] = cosmetic;
	fields[EC] = ec;
	fields[UC] = uc;
	fields[KEYS] = keys;
	fields[PLAYER_NAME] = player_name;
	fields[GODMODE] = bool(before["_godmode"]);
	before["_health"] = int64_t(0);
	const Variant changed = write_changes(default_character, before, fields, boost_configs.get(worn, Array()), boost_fields);
	if (changed.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary out = changed;

	// RetailCharacter._write_loadout
	const auto write_loadout = [&](const String &name, const Dictionary &original) -> Dictionary {
		Dictionary props = original.duplicate(true);
		Variant type;
		const Array type_keys = types.keys();
		for (int64_t i = 0; i < type_keys.size(); ++i) {
			if (psv::string_ok(types[type_keys[i]]) && psv::as_string(types[type_keys[i]]) == name && psv::num_ok(type_keys[i])) {
				type = psv::as_int(type_keys[i]);
				break;
			}
		}
		props["type"] = type;
		props["imagemap"] = String(cosmetics.get(name, String()));
		Array items;
		props["items"] = items;
		const String table = combat_shell(name) ? name : last;
		const Dictionary filled = name == shell ? boost_filled : Dictionary(shell_boosts.get(name, blank_boosts()));
		props.merge(RetailShellStats::encode(filled, boost_configs.get(table, Array()), boost_fields, false), true);
		props["hitpoints"] = psv::as_int(props["maxhitpoints"]);
		props["ammo"] = psv::as_int(props["maxammo"]);
		props["mainslots"] = int64_t(1);
		props["secslots"] = int64_t(1);
		props["invslots"] = int64_t(8);
		props["impslots"] = int64_t(implant ? 1 : 0);
		const int index = shell_index(name == shell ? worn : name);
		if (index < 0) return props;
		const Array slot_keys = slots.keys();
		for (int64_t i = 0; i < slot_keys.size(); ++i) {
			const int slot = slot_index(String(slots[slot_keys[i]]));
			Dictionary record;
			if (slot >= 0 && catalogue.record(loadouts[index].gear[slot], psv::as_int(slot_keys[i]), record)) items.append(record);
		}
		for (size_t i = 0; i < loadouts[index].bag.size(); ++i) {
			Dictionary record;
			if (catalogue.record(loadouts[index].bag[i], 3840 + int64_t(i), record)) items.append(record);
		}
		return props;
	};

	Dictionary account = out["accountprops"];
	Dictionary progress = account.get("progress", Dictionary());
	const Dictionary props = write_loadout(shell, out["charprops"]);
	{
		// write_native first writes what the command changed (boosts, hit
		// points, the implant slot, the cosmetic) into charprops, and the
		// loadout then writes over all of it. Only where a field the default
		// character lacks would stand is left open by that: it must be the
		// same place whether or not the first write happened.
		Dictionary early = Dictionary(out["charprops"]).duplicate(true);
		for (const char *field : { "maxhitpoints", "maxammo", "damagebonus", "armor", "walkspeed", "jumpspeed", "critchance", "critmult",
					 "hitpoints", "impslots", "imagemap" }) {
			if (!early.has(String(field))) early[String(field)] = Variant();
		}
		if (write_loadout(shell, early).keys() != props.keys()) return Variant();
	}
	out["playertype"] = int64_t(1);
	out["charprops"] = props;
	Array stored_shells;
	out["slottedcharprops"] = stored_shells;
	for (int64_t i = 0; i < storage.size(); ++i) {
		const String name = storage[i];
		if (name.is_empty()) continue;
		Dictionary stored = write_loadout(name, Dictionary());
		stored["charslotid"] = i;
		stored["charid"] = int64_t(100) + i;
		stored_shells.append(stored);
	}
	Array stash_items;
	progress["stash"] = stash_items;
	for (int64_t chest = 0; chest < stash_keys.size(); ++chest) {
		const Array contents = stash.get(stash_keys[chest], Array());
		for (int64_t i = 0; i < contents.size(); ++i) {
			Dictionary record;
			if (catalogue.record(catalogue.from_save(contents[i]), 4096 + chest * 256 + i, record)) stash_items.append(record);
		}
	}
	account["progress"] = progress;
	Dictionary meta = Dictionary(out.get("_simulator", Dictionary())).duplicate(true);
	Dictionary now;
	now["level"] = level;
	now["experience"] = experience;
	now["mission_completions"] = completions.duplicate();
	now["quick_mode"] = bool(quick);
	meta.merge(now, true);
	out["_simulator"] = meta;
	return out;
}

void RetailCharacterNative::_bind_methods() {
	ClassDB::bind_static_method("RetailCharacterNative", D_METHOD("new_player", "default_character", "profile", "stock_only", "tables"),
			&RetailCharacterNative::new_player);
	ClassDB::bind_static_method("RetailCharacterNative", D_METHOD("write_changes", "document", "before", "fields", "config", "boost_fields"),
			&RetailCharacterNative::write_changes);
}
