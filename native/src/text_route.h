#pragma once

// retail_game.gd's routing of a typed line, engine-free (lane R, module R8):
// which handler a chat line or command goes to (_text, run_text) and who
// hears a room line. The handlers, the rights (RetailSocial.command_denied)
// and the key master's and social's own tests stay in the script.
//  * command_word(text)                   _command_word / RetailSocial._command
//  * hub_command(text, aliases, hub_commands, hub_only)   _hub_command
//  * text_first(text, host_mode, finisher, aliases, hub_commands, hub_only)
//      _text before the key master: "finisher", "to_hub", "set_name_here" or
//      "" (go on)
//  * run_route(text, portal_keys, remote, hub_only, after_teleport)
//      run_text after the rights: the handler ("roomlock", "bot", "map",
//      "maps", "lobby", "home", "skin", "quick", "quickserv", "teleport" (ask
//      _teleport_command, then again with after_teleport), "revive_all",
//      "kill", "kill_off", "scboss", "spawn_toaster", "hub_only", "players",
//      "commands")
//  * chat_targets(locations, id)          a room line's listeners
// Script references: _text_script, run_text_script, _hub_command_script
// (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class TextRoute : public godot::RefCounted {
	GDCLASS(TextRoute, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::String command_word(const godot::String &text);
	static bool hub_command(const godot::String &text, const godot::Dictionary &aliases, const godot::Array &hub_commands, const godot::Array &hub_only);
	static godot::String text_first(const godot::String &text, bool host_mode, const godot::String &finisher, const godot::Dictionary &aliases,
			const godot::Array &hub_commands, const godot::Array &hub_only);
	static godot::String run_route(const godot::String &text, bool portal_keys, bool remote, const godot::Array &hub_only, bool after_teleport);
	static godot::Variant chat_targets(const godot::Dictionary &locations, const godot::Variant &id);
};
