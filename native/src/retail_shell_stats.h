#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

// Translate authored shell boost counts to and from retail character fields.
class RetailShellStats : public godot::RefCounted {
	GDCLASS(RetailShellStats, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Dictionary decode(const godot::Dictionary &props, const godot::Array &config,
			const godot::Dictionary &fields);
	static godot::Dictionary encode(const godot::Dictionary &filled, const godot::Array &config,
			const godot::Dictionary &fields, bool round_before_conversion);
	static int64_t mark(const godot::Dictionary &filled, const godot::Array &config);
};
