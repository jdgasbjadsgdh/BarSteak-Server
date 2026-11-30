#pragma once

// A player's death on data, engine-free (lane R, module R38), for the
// no-Godot hub: what retail_game.gd does with a death report (type 134:
// StarBreakServer's player_died) and with a revive, returned as actions.
//
//  * died(hub, tables, ctx)   _player_died: the fall's plan (FateRules
//      death_plan), then _bot_down, _shell_lost (show_score with its death
//      XP, ShellFate.shell_lost, the level-up's UC, the saves, _mark_wipe),
//      _restore_shell, _become_spark or _party_fell (Singleplayer: everyone
//      back in their shells, then Eschaton, or /rapid's next round). The
//      fallen player's homing countdown goes without a line.
//  * revive(hub, tables, ctx)   game.revive: a lost shell back (_revive_lost,
//      a shared server's Spark) or a downed one (_restore_shell)
//  * revive_command(hub, tables, ctx)   "/revive ..." through the command
//      model (RetailCommands._revive_command, then game.revive, its line as
//      _run_route sends it), for a player who may type it (RetailSocial:
//      everyone on a single-client server; a shared server's admins and
//      semi-admins, whose rights are not here). "/revive all" is the
//      admins' _revive_all: null.
//  * arrival(hub, ctx)   the death's part of _travel: dead_out (a Spark or
//      downed as they went), the Singleplayer fallen shell back
//      (_restore_shell(id, false)), and a shell coming into a wiped
//      instance keeps its portal open again (PortalBook.clear_wiped)
//  * can_revive_lost(hub, id, portal_keys)
//
// `hub`, changed in place as the script changes its own:
//   locations  {id: room key}, in retail_game.gd's locations order
//   characters {id: character}: the server's (get_character); a save
//              action's character is also put here
//   downed     {id: true}: Singleplayer's fallen Sparks (game.downed)
//   homing     {id: countdown}: game._homing
//   portals    {key: portal}: game.portals (PortalBook's shape)
//   bots       {id: true}: AI teammates (none on the standalone)
//   players    {id: {max_health, feet (net_feet, px), size (px), downed}}:
//              the stand-ins (retail_player.gd: the client's last reported
//              max health, its feet, its body; the "downed" meta)
// tables: the boss tables (native/standalone/data/boss_tables.json:
// score_tables).
// ctx for died: {id, map (the room's current map), rapid (room.rapid_on()),
//   in_mission (room.in_mission()), portal_keys, host_mode, tiers (each item
//   of the fallen shell's ItemDescription tier, in order)}.
// ctx for revive and revive_command: {id, portal_keys} (+ text).
// ctx for arrival: {id, key (the room key arrived in), portal_keys}.
//
// Actions, in order:
//   ["char_score", id, message]          server.send_char_score (ShowCharScore)
//   ["save_character", id, character, refresh]   server.set_character
//   ["save_now", id]                     server.save_now
//   ["chat", id, text, error]            server.send_chat
//   ["downed", id, bool]                 the stand-in's "downed" mark
//   ["bot_down", id]                     _bot_down (an AI teammate fell)
//   ["travel", id, "eschaton"]           _travel (a fallen party, no /rapid)
//   ["rapid_restart", key]               _rapid_restart: the room's next
//                                        round, everyone in it back in
//   ["hub_event", {type: "wiped", instance}]   a room host's
//                                        link_send_event(-1, ...)
//   ["log", line]                        what the script prints
// died returns the actions; revive, revive_command and arrival {actions,
// result} (revive: bool, revive_command: ok, arrival: dead_out). Null where
// the inputs are not those shapes. References: those functions;
// tools/death_play_native_verify runs both.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class DeathPlay : public godot::RefCounted {
	GDCLASS(DeathPlay, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// retail_game.gd NEW_SHELL_DEFAULT
	static constexpr int64_t NEW_SHELL_DEFAULT = 1;
	static godot::Variant died(godot::Dictionary hub, const godot::Dictionary &tables, const godot::Dictionary &ctx);
	static godot::Variant revive(godot::Dictionary hub, const godot::Dictionary &tables, const godot::Dictionary &ctx);
	static godot::Variant revive_command(godot::Dictionary hub, const godot::Dictionary &tables, const godot::Dictionary &ctx);
	static godot::Variant arrival(godot::Dictionary hub, const godot::Dictionary &ctx);
	static bool can_revive_lost(const godot::Dictionary &hub, int64_t id, bool portal_keys);
};
