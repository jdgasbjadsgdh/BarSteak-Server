#pragma once

// The standalone hub's slash commands behind the rights (items/player lane,
// 2026-11-22): retail_game.gd run_text and its _run_route handlers, without
// Godot. HubCommands::run is RetailSocial.command_denied (HubRights), then
// the route TextRoute.run_route picks, then that route's answer as Godot
// gives it; whatever needs the hub's rooms and players comes back as an
// action for the hub to carry out.
//
// Routes and what each one answers or asks of the hub:
//   denied      the reason, as an error chat line
//   roomlock    /roomlock [on|off]: CommandRules.roomlock_command; a change
//               is ["room_lock", id, on] and its notice to the room's others
//   bot         the owner's AI teammates: as Godot without RetailBot (bots
//               stay GDScript): "AI teammates need this server's native
//               library rebuilt (RetailBot)."
//   map         /map <map> [room]: CommandRules.map_destination / map_room
//               (the run's rooms from ctx.roles_for), WorldRunState
//               .map_command's room check, the Derelict when not ready, and
//               a known destination: ["travel", id, destination]
//   maps        MAPS_HELP
//   lobby       /lobby, /eschaton: ["travel", id, "eschaton"]
//   home        /home (admins: instant): ["travel", id, "home"]
//   skin        /skin [name|default]: SkinShop.owned / wear; a change is
//               ["save_character", id, character, false], ["delta", id,
//               {statboost}], ["save_now", id]
//   quick       /quick [on|off] (multiplayer): ["player_quick", id, on]
//   quickserv   /quickserv [on|off]: a change is ["server_quick", on] and
//               ["announce", other, line] to everyone online
//   teleport    /tp, /tphere, /bring: CommandRules.teleport_plan; a move is
//               ["teleport", mover, anchor] after the lines (the hub moves
//               the mover beside the anchor: _teleport; on failure it says
//               plan "fail" to the caller); /tpall: ["tpall", id] (the hub:
//               RoomCalls.tpall_movers, lines, moves); /invis, /vanish:
//               ["hidden", id, on]
//   revive_all  /revive all: ["revive_all", id] (the hub: RetailPlay's
//               revive, _revive_all)
//   kill        /kill, /kill off: ["kill", id, off] (the hub: kill_enemies
//               or _stop_kill, the line CommandRules.kill_line)
//   scboss      ["scboss", id, rest] (the kernel's admin_skip)
//   spawn_toaster  /spawn toaster: ["spawn_toaster", id] (the hub:
//               ToasterDispensers::spot / spawn, room_offers.hpp; its line)
//   players     /players, /who: CommandRules.players_lines
//   commands    the shared command model (AdminCommands: /give, /spawn
//               chest, /heal, /set, ...): ["command_model", id, text]
// Actions also: ["chat", id, text, error], ["log", line]. Result:
// {"ok", "messages", "route", "actions"}.
//
// Held to Godot by tools/rights_check.py (with HubRights).

#include "hub_rights.hpp"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <functional>
#include <vector>

namespace standalone {

struct CommandContext {
	DeniedContext denied;                 // the room lock, factions, everyone online (in order)
	bool portal_keys = true;              // retail_game.gd portal_keys: a multiplayer hub
	bool in_room = false;                 // locations.has(id) and rooms.has(its key)
	std::vector<int64_t> room_others;     // the others in the caller's room (in locations' order)
	std::function<bool(int64_t)> placed;  // retail_game.gd _placed(id)
	// WorldRunState.run_roles(base, the trip's seed): a run's rooms
	std::function<godot::Array(const godot::String &)> roles_for;
	godot::Dictionary player_quick;       // id -> bool: players' own /quick
	bool server_quick = true;             // /quickserv's switch (boots on)
	godot::Dictionary character;          // server.get_character(id) (/skin)
	godot::Array stats_rows;              // [[id, username or "Loading", world], ...] (/players)
	godot::Dictionary hidden;             // id -> true: invisible admins
};

class HubCommands {
public:
	// run_text(id, text): the result {"ok", "messages", "route", "actions"}
	static godot::Dictionary run(const HubRights &rights, const RightsClient &c, const godot::String &text, const CommandContext &ctx);
	// retail_game.gd quick_start(id) on a multiplayer hub
	static bool quick_start(const CommandContext &ctx, int64_t id);
};

} // namespace standalone
