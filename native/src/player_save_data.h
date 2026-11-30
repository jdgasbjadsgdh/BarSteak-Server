#pragma once

// player_stats.gd's save serialization (player stats port, module P3): the
// character part of save_data, with _item_to_save, _shell_boosts_for_save
// and _shell_loadouts_for_save. The script passes its members as `fields`
// (FIELD order below) and the ItemData script, which `item is ItemData` is
// tested against; it keeps _remember_shell_loadout and, with settings, the
// GameSettings, depository and sc_open_until entries. Items stay ItemData
// objects: only their `id` and `applied_modifiers` are read.
// character answers null where a part of the script would stop on a GDScript
// type error (a shell's boosts not a Dictionary, a count that is no number,
// a chest key that is not text...) or iterate something that is not an
// Array; the script reference (_save_data_script, BARSTEAK_GLUE_NATIVE=0)
// answers then.

#include <godot_cpp/classes/ref_counted.hpp>

#include <functional>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/variant.hpp>

class PlayerSaveData : public godot::RefCounted {
	GDCLASS(PlayerSaveData, godot::RefCounted)

protected:
	static void _bind_methods();
	static godot::Variant character_of(const godot::Array &fields, const std::function<godot::Variant(const godot::Variant &)> &saved_item);

public:
	enum Field {
		STARTING_PROFILE_REVISION,
		PLAYER_NAME,
		LEVEL,
		EXPERIENCE,
		MISSION_COMPLETIONS,
		DEATH_SPARK_SHELL,
		SHELL,
		LAST_COMBAT_SHELL,
		SHELL_STORAGE,
		SHELL_COSMETIC,
		SHELL_COSMETICS,
		OWNED_SKINS,
		EC,
		UC,
		KEYS,
		IMPLANT_SLOT_UNLOCKED,
		BOOST_FILLED,
		SHELL_BOOST_FILLED,
		FABRICATOR_JOINED,
		SHELL_EQUIPMENT,
		SHELL_INVENTORY_SLOTS,
		EQUIPMENT,
		INVENTORY_SLOTS,
		STASH,
		FIELD_COUNT,
	};
	static constexpr int64_t SAVE_VERSION = 1;
	static constexpr int64_t INVENTORY_CAPACITY = 8;

	// save_data's character part of a plain model (items/player lane IP15):
	// the same fields, each item its fields (ItemCatalogue.create_item) with
	// `id` and `applied_modifiers`; engine-free
	static godot::Variant character_plain(const godot::Array &fields);

	// Module P4: the plain values apply_save_data reads from a save, in PLAN
	// order, for the script to assign where its reference assigns them (it
	// keeps _initialize_shell_cosmetics, _initialize_shell_boosts and the
	// items). `revision`, `max_level` and `storage_size` are the model's own;
	// `level_xp`, `max_xp` and `missions` are mission_score.gd's LEVEL_XP,
	// MAX_XP and the MISSIONS keys; `default_storage` is DEFAULT_SHELL_STORAGE.
	// Null, and the script reference runs from its start, where it would stop
	// on a type error before the saved boosts.
	enum Plan {
		PLAN_REVISION,
		PLAN_PLAYER_NAME,
		PLAN_LEVEL,
		PLAN_EXPERIENCE,
		PLAN_EXPERIENCE_TO_NEXT_LEVEL,
		PLAN_MISSION_COMPLETIONS,
		PLAN_SHELL,
		PLAN_LAST_COMBAT_SHELL,
		PLAN_SHELL_STORAGE,
		PLAN_SHELL_COSMETIC,
		PLAN_SHELL_COSMETICS, // before _initialize_shell_cosmetics
		PLAN_OWNED_SKINS,
		PLAN_EC,
		PLAN_UC,
		PLAN_KEYS,
		PLAN_DEPOSITORY, // null without settings
		PLAN_SC_OPEN_UNTIL, // null without settings
		PLAN_IMPLANT_SLOT_UNLOCKED,
		PLAN_COUNT,
	};
	static godot::Variant plan(const godot::Dictionary &data, bool include_settings, const godot::String &revision, int64_t max_level,
			int64_t storage_size, const godot::Array &level_xp, int64_t max_xp, const godot::Array &missions,
			const godot::Array &default_storage);
	// The saved boosts into `shell_boost_filled`, in place, once
	// _initialize_shell_boosts has run: the legacy `boost_filled` into the
	// Wildfire's, or each combat shell's own. True; or null with nothing
	// changed where the script would stop on a type error, and
	// _apply_saved_boosts_script answers.
	static godot::Variant apply_boosts(const godot::Dictionary &shell_boost_filled, const godot::Dictionary &data);
	// [SAVE_VERSION, COMBAT_SHELLS, EQUIPMENT_SLOT_ORDER, INVENTORY_CAPACITY], for the verifier to compare with player_stats.gd's
	static godot::Array constants();
};
