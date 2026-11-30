#pragma once

// player_stats.gd's boost tables and the stats derived from them (player
// stats port, module P2). `config` is the active shell's boost table
// (get_boost_config: rows of key, slots, step, base), `filled` the shell's
// boost counts (changed in place where the script changes them) and
// `equipment` the worn items by slot: ItemData objects, read through
// Object::get as the script reads them, or Dictionaries.
// - capacity / value: boost_capacity, _boost_value;
// - sum_equipment: _sum_equipment_value, a property summed over the worn
//   items, in the Dictionary's order;
// - ammo_multiplier / charge_total: get_second_ammo_multiplier,
//   _second_charge_total (DECOMPILED PlayerCharacter::recalculateBonuses);
// - recompute: _recompute_from_boosts' values, in RECOMPUTE order below;
// - set_filled / adjust_all / set_mark / usable: set_boost_filled,
//   adjust_all_boosts, set_mark_target, boost_usable. They answer whether the
//   counts changed; the script then recomputes.
// Each answers null, with nothing changed, where the script would stop on a
// GDScript type error (player_stats_values.h) or the table is not the
// authored shape; the script reference (`_*_script` in player_stats.gd,
// BARSTEAK_GLUE_NATIVE=0) answers then.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

class PlayerBoostStats : public godot::RefCounted {
	GDCLASS(PlayerBoostStats, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// recompute's answer: [_base_max_health, max_health, max_energy,
	// _second_ammo_multiple, damage_bonus, armor, movement_speed, jump_height,
	// critical_chance, critical_damage, the mark's index into ROMAN]
	static godot::Variant capacity(const godot::Array &config, const godot::String &key);
	static godot::Variant value(const godot::Array &config, const godot::String &key, int64_t filled);
	static godot::Variant sum_equipment(const godot::Dictionary &equipment, const godot::StringName &property, const godot::Array &slots);
	static godot::Variant ammo_multiplier(const godot::Dictionary &equipment);
	static godot::Variant charge_total(const godot::Array &config, const godot::Dictionary &equipment, int64_t boost_ammo);
	static godot::Variant recompute(const godot::Dictionary &filled, const godot::Array &config, const godot::Dictionary &equipment);
	static godot::Variant set_filled(const godot::Dictionary &filled, const godot::Array &config, const godot::String &key, int64_t value);
	static godot::Variant adjust_all(const godot::Dictionary &filled, const godot::Array &config, int64_t delta);
	static godot::Variant set_mark(const godot::Dictionary &filled, const godot::Array &config, int64_t target_mark);
	static godot::Variant usable(const godot::Dictionary &filled, const godot::Array &config, const godot::String &key, int64_t tier);
};
