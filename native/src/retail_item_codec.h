#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

// Convert between Godot modifier ranks and the retail protocol's StatBoost rows.
class RetailItemCodec : public godot::RefCounted {
	GDCLASS(RetailItemCodec, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static bool is_count_modifier(const godot::Dictionary &spec, const godot::Array &count_properties);
	static godot::Array encode(const godot::Dictionary &applied, const godot::Dictionary &specs,
			int64_t slot, const godot::Dictionary &stat_ids, const godot::Array &count_properties);
	static godot::Dictionary decode(const godot::Array &boosts, const godot::Dictionary &specs,
			int64_t slot, const godot::Dictionary &stat_ids);
	static godot::Dictionary roll_steps(const godot::Dictionary &specs, int64_t slot,
			const godot::Dictionary &stat_ids, const godot::Array &count_properties);
	static godot::Array unset_zero_vals(const godot::Array &boosts);
};
