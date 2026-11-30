#include "shell_station_native.h"

#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

using namespace godot;

Dictionary ShellStationNative::switch_bay(Dictionary character, int64_t slot) {
	Array stored = Array(character.get("slottedcharprops", Array())).duplicate(true);
	Dictionary active = Dictionary(character["charprops"]).duplicate(true);
	Dictionary selected;
	for (int64_t i = stored.size() - 1; i >= 0; --i) {
		const Dictionary candidate = stored[i];
		if (int64_t(candidate.get("charslotid", int64_t(-1))) != slot) continue;
		selected = candidate;
		stored.remove_at(i);
	}
	if (int64_t(active.get("type", int64_t(0))) > 0) {
		active["charslotid"] = slot;
		stored.push_back(active);
	}
	if (selected.is_empty()) {
		Dictionary spark;
		spark["charid"] = int64_t(0);
		spark["type"] = int64_t(0);
		character["charprops"] = spark;
		character["playertype"] = int64_t(2);
	} else {
		selected.erase("charslotid");
		character["charprops"] = selected;
		character["playertype"] = int64_t(1);
		clear_fallen(character);
	}
	character["slottedcharprops"] = stored;
	return character;
}

Dictionary ShellStationNative::stock_shell(const Dictionary &starter, int64_t type) {
	const Dictionary active = starter.get("charprops", Dictionary());
	Dictionary shell;
	if (int64_t(active.get("type", int64_t(0))) == type) shell = active.duplicate(true);
	const Array stored = starter.get("slottedcharprops", Array());
	for (int64_t i = 0; shell.is_empty() && i < stored.size(); ++i) {
		const Dictionary candidate = stored[i];
		if (int64_t(candidate.get("type", int64_t(0))) == type) shell = candidate.duplicate(true);
	}
	if (shell.is_empty()) return shell;
	shell.erase("charslotid");
	shell["charid"] = int64_t(Time::get_singleton()->get_unix_time_from_system()) & int64_t(0x7fffffff);
	return shell;
}

void ShellStationNative::clear_fallen(Dictionary character) {
	Dictionary simulator = character.get("_simulator", Dictionary());
	for (const char *key : {"lost_shell", "lost_shell_type", "lost_max_health"}) simulator.erase(key);
	character["_simulator"] = simulator;
}

void ShellStationNative::_bind_methods() {
	ClassDB::bind_static_method("ShellStationNative", D_METHOD("switch_bay", "character", "slot"), &ShellStationNative::switch_bay);
	ClassDB::bind_static_method("ShellStationNative", D_METHOD("stock_shell", "starter", "type"), &ShellStationNative::stock_shell);
	ClassDB::bind_static_method("ShellStationNative", D_METHOD("clear_fallen", "character"), &ShellStationNative::clear_fallen);
}
