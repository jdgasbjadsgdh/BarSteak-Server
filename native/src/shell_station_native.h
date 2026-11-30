#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>

// Assemble character records for the retail Home's bays and creation stations.
class ShellStationNative : public godot::RefCounted {
	GDCLASS(ShellStationNative, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Dictionary switch_bay(godot::Dictionary character, int64_t slot);
	static godot::Dictionary stock_shell(const godot::Dictionary &starter, int64_t type);
	static void clear_fallen(godot::Dictionary character);
};
