#pragma once

// retail_game.gd's typed-command rules, engine-free (helper A, module A1):
// what a typed line means and what it answers, once RetailSocial has let the
// command through (the rights stay in retail_social.gd command_denied).
//  * /map <map> [room]            map_destination, map_room (_map_destination)
//  * /scboss [...]                scboss (_scboss_command)
//  * /tp, /tphere, /bring, /tpall, /invis   teleport_words, teleport_plan,
//                                 invisible_command (_teleport_command ...)
//  * /quick, /quickserv, /roomlock          quick_command, quickserv_command,
//                                 roomlock_command
//  * /kill's lines and its repeat rule      kill_line, kill_repeat
//  * /players, /who               players_lines (_players_lines)
// The script keeps the lookups, the sends and the moves. Null where the
// script would stop on a GDScript type error; it answers then. Script
// references: the `_*_script` functions beside each call
// (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

class CommandRules : public godot::RefCounted {
	GDCLASS(CommandRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t KILL_LIMIT_MS = 600000;
	// {"ok": true, "destination"} | {"ok": false, "message"}, or {"base",
	// "room"}: a room of a run, which map_room names from the run's roles
	static godot::Variant map_destination(const godot::String &args, const godot::Dictionary &map_names, const godot::Dictionary &sc_mids);
	static godot::Variant map_room(const godot::String &base, const godot::String &room, const godot::Array &roles);
	// [line, target, where]: `target` not empty is the skip the kernel is asked
	// for; `where` is the fight's state line (the log's)
	static godot::Variant scboss(const godot::Variant &runtime, const godot::String &rest, const godot::String &usage);
	// [kind, command, argument]: 0 not one of these, 1 /tpall, 2 /invis, 3 /tp /tphere /bring
	static godot::Array teleport_words(const godot::String &text);
	// {"move": 0 refused | 1 here | 2 through a room host, "line", "told", "mover", "anchor", "fail"}
	static godot::Dictionary teleport_plan(const godot::String &command, const godot::String &who, int64_t id, int64_t other, bool hosts,
			bool remote_id, bool remote_other, bool placed_id, bool placed_other, const godot::String &name_id, const godot::String &name_other);
	// [ok, line, on]
	static godot::Array invisible_command(const godot::String &arg, bool hidden);
	// [ok, line, want]
	static godot::Array quick_command(const godot::String &text, bool current);
	// [ok, line, want, changed]
	static godot::Array quickserv_command(const godot::String &text, bool current, const godot::String &on_text, const godot::String &off_text);
	// [line, change]: change 1 locks, 0 unlocks, -1 leaves the room as it is
	static godot::Array roomlock_command(const godot::String &text, bool locked);
	static godot::String kill_line(int64_t struck, bool keep);
	// [] no /kill runs in the room; [id, ""] strike again; [id, reason] stop
	static godot::Variant kill_repeat(const godot::Dictionary &record, const godot::Variant &key, const godot::Dictionary &locations, int64_t now);
	// rows: [[client id, username, world] ...]
	static godot::Variant players_lines(int64_t id, bool admin, const godot::Array &rows, const godot::Dictionary &hidden, const godot::Dictionary &remote_locations);
};
