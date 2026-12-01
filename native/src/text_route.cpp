#include "text_route.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

using namespace godot;
using namespace script_values;

String TextRoute::command_word(const String &text) {
	return text.strip_edges().trim_prefix("/").get_slice(" ", 0).to_lower();
}

bool TextRoute::hub_command(const String &text, const Dictionary &aliases, const Array &hub_commands, const Array &hub_only) {
	if (!text.begins_with("/")) return false;
	const String command = command_word(text);
	return hub_commands.has(aliases.get(command, command)) || hub_commands.has(command) || hub_only.has(command);
}

String TextRoute::text_first(const String &text, bool host_mode, const String &finisher, const Dictionary &aliases, const Array &hub_commands,
		const Array &hub_only) {
	// a module's reserved line: its Toaster's third kick connected
	if (text.strip_edges() == finisher) return "finisher";
	// a room host: tells, factions, friends, announcements are the hub's
	if (host_mode && hub_command(text, aliases, hub_commands, hub_only)) return "to_hub";
	if (host_mode && text.to_lower().begins_with("/set name")) return "set_name_here";
	return String();
}

String TextRoute::run_route(const String &text, bool portal_keys, bool remote, const Array &hub_only, bool after_teleport) {
	const String word = command_word(text);
	const String lower = text.strip_edges().to_lower();
	if (!after_teleport) {
		if (word == String("roomlock")) return "roomlock";
		if (word == String("bot")) return "bot";
		if (text.begins_with("/map ")) return "map";
		if (lower == String("/maps")) return "maps";
		if (text == String("/lobby") || text == String("/eschaton")) return "lobby";
		if (text == String("/home")) return "home";
		if (word == String("skin")) return "skin";
		if (portal_keys && word == String("quick")) return "quick";
		if (portal_keys && word == String("quickserv")) return "quickserv";
		return "teleport";
	}
	if (lower == String("/revive all")) return "revive_all";
	if (lower == String("/kill")) return "kill";
	if (lower == String("/kill off")) return "kill_off";
	if (word == String("scboss")) return "scboss";
	const PackedStringArray spawn = lower.split(" ", false);
	if (spawn.size() == 2 && spawn[0] == String("/spawn") && spawn[1] == String("toaster")) return "spawn_toaster";
	if (remote && hub_only.has(word)) return "hub_only";
	if (word == String("players") || word == String("who") || word == String("where")) return "players"; // /where: USER-REQUESTED 2026-11-30, "make it function like how /who worked earlier" (everyone online and where)
	return "commands";
}

Variant TextRoute::chat_targets(const Dictionary &locations, const Variant &id) {
	// `locations[other] != locations[id]`: two texts (or nothing); anything
	// else stops the script
	// (the script reads locations[id] in its loop: an empty room list reads nothing)
	if (locations.is_empty()) return Array();
	if (!locations.has(id)) return Variant();
	const Variant here = locations[id];
	Array out;
	if (here.get_type() == Variant::NIL) {
		// (comparing with nothing is no error: the others without a room)
		const Array all = locations.keys();
		for (int64_t i = 0; i < all.size(); ++i)
			if (locations[all[i]].get_type() == Variant::NIL) out.append(all[i]);
		return out;
	}
	if (!str_ok(here)) return Variant();
	const Array others = locations.keys();
	for (int64_t i = 0; i < others.size(); ++i) {
		const Variant at = locations[others[i]];
		if (at.get_type() == Variant::NIL) continue; // (a text is never nothing)
		if (at.get_type() != Variant::STRING && at.get_type() != Variant::STRING_NAME) return Variant();
		if (String(at) == String(here)) out.append(others[i]);
	}
	return out;
}

void TextRoute::_bind_methods() {
	ClassDB::bind_static_method("TextRoute", D_METHOD("command_word", "text"), &TextRoute::command_word);
	ClassDB::bind_static_method("TextRoute", D_METHOD("hub_command", "text", "aliases", "hub_commands", "hub_only"), &TextRoute::hub_command);
	ClassDB::bind_static_method("TextRoute", D_METHOD("text_first", "text", "host_mode", "finisher", "aliases", "hub_commands", "hub_only"),
			&TextRoute::text_first);
	ClassDB::bind_static_method("TextRoute", D_METHOD("run_route", "text", "portal_keys", "remote", "hub_only", "after_teleport"), &TextRoute::run_route);
	ClassDB::bind_static_method("TextRoute", D_METHOD("chat_targets", "locations", "id"), &TextRoute::chat_targets);
}
