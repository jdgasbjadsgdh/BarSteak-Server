#pragma once

// An admin's (or semi-admin's) typed command on data, engine-free (admin
// commands lane, module AC1), for the no-Godot hub: retail_game.gd run_text
// and its _run_route handlers for a player WITH rights, returned as actions.
// Players without rights stay SocialPlay's (social_play.h); the rights
// themselves (RetailSocial.command_denied, is_admin, is_semi_admin,
// is_owner) are lane IP's and come in as ctx values.
//
//  * run_text(books, tables, ctx, text)   one typed "/..." line, after
//      RetailSocial.handle_text left it (social_route says it is no social
//      command): the denial, TextRoute.run_route, the handler.
//  * kill_tick(books, ctx)   _repeat_kills, called each loop; it strikes
//      every KILL_EVERY_MS (500) at most (books.kill_checked).
//  * room_locked(books, key)   retail_game.gd room_locked: the input lane
//      IP's command_denied takes (ROOM_LOCKED_COMMANDS).
//  * room_closed(books, key)   _close_room drops the room's record: its lock
//      and its /kill go with it.
//  * cathedral(ctx, word, &ok, &line, &event, &until)   /opensc, /fillkeys,
//      /closesc (AdminCommands._open_sc_command / _close_sc_command and
//      _cathedral_command_remote): the shared answers.
//  * tables_ok(tables)   the data file has what run_text reads.
//
// books (the hub's, changed in place as the script changes its own):
//   locked        {room key: true}   records' ROOM_LOCK_KEY (/roomlock)
//   kills         {room key: {kill_by, kill_started}}   /kill repeating
//   kill_checked  int ms             _kill_checked
//   hidden        {id: true}         game.hidden (/invis)
//   player_quick  {id: bool}         game.player_quick (/quick)
//   server_quick  bool               game.server_quick (/quickserv; boots
//                                    true: MULTIPLAYER_BOSSES_ONLY)
// tables: native/standalone/data/admin_tables.json
//   (game/tools/admin_tables.gd): map_names, sc_mids, maps_help, missions
//   (WorldMissions.MISSIONS' ids), hub_only, quick_on_text, quick_off_text,
//   scboss_usage, bot_limit, kill_every_ms; plus "boss_tables" (the hub's
//   boss tables, DeathPlay's) for /revive all.
// ctx:
//   id, denied (RetailSocial.command_denied(id, text): "" allowed),
//   admin (is_admin(id)), shared_server (RetailSocial.shared_server),
//   portal_keys, remote (remote_locations.has(id)), hosts (room_hosts),
//   now (Time.get_ticks_msec), online (online_ids() order),
//   names {id: username} (server.get_character(id).username),
//   locations {id: room key} (game.locations order),
//   placed {id: true} (players.has(id) and rooms.has(locations[id])),
//   feet {id: Vector2} (players[id].net_feet),
//   rooms {key: {map (room.current_map), in_mission, boss_defeated
//          (the record has boss_defeated_at), objects (the publication
//          record's objects, for _spots_beside)}},
//   sc_boss {key: runtime}   the rooms whose fight is the Star Cathedral
//          run's boss fight, begun (fight.sc_boss_fight()), with
//          fight.status().runtime,
//   characters {id: character}   server.get_character (/skin),
//   death   DeathPlay's hub (death_play.h: locations, characters, downed,
//           homing, portals, bots, players) for /revive all, changed in
//           place by the revives,
//   stats_rows [[id, username or "Loading", world]]   server.get_stats()
//          clients (/players), remote_locations {},
//   roles {base: [roles]}   WorldRunState.run_roles(base, _trip_seed(id,
//          base), run_caches) for /map; a base it needs and lacks comes back
//          as the only action ["need_roles", base]: call again with it,
//   derelict_ready   WorldMissions.ready of the Derelict (/map derelict),
//   depository {counts, until, always_open, now_s} (HubShops' depository,
//          KeyDepository.always_open, unix seconds) for hub_only.
//
// Actions, in order (what the script does, for the hub to carry out):
//   ["chat", id, text, error]              server.send_chat
//   ["announce", id, text]                 RetailSocial.send_announcement:
//                                          send_chat_entry(id, {username
//                                          "BarSteak", message, chattype 3})
//   ["travel", id, destination]            _travel(id, destination)
//   ["travel_at", id, map, instance, at, owner, fail_to, fail_line]
//                                          _travel(id, map, instance, at
//                                          (Vector2 feet), owner); if it
//                                          did not put `id` in that room and
//                                          fail_to >= 0, send fail_line to
//                                          fail_to as an error
//   ["teleport_remote", mover, anchor, fail_to, fail_line]   _teleport_remote
//                                          (a room host's player; none on
//                                          the standalone)
//   ["hidden", id, on]                     set_hidden: server.set_hidden,
//                                          the stand-in's "hidden" meta
//   ["hub_event", event]                   a room host's link_send_event
//   ["kill", id, key, keep, reply]         kill_enemies(id) in room `key`
//                                          (every target with hit points:
//                                          its remaining HP, KILL_DAMAGE
//                                          1000000 for a damage pool or a
//                                          removetype-0 object, credited to
//                                          id); reply: print "RETAIL_KILL by
//                                          <id> in <key> struck <n>
//                                          repeating |once" and send
//                                          CommandRules.kill_line(n, keep)
//   ["scboss_skip", key, target]           fight.admin_skip(target)
//   ["spawn_dispenser", id, ok_line, fail_line]   _spawn_dispenser past its
//                                          room check: ToasterDispensers
//                                          .spot (none: fail_line as an
//                                          error) then spawn (ok_line)
//   ["commands", id, text]                 the "commands" route: the shared
//                                          command model (AdminModel)
//   ["opensc", id, event]                  cathedral_opened_by_command:
//                                          HubShops.fill_all (its event
//                                          `event`)
//   ["closesc", id, until]                 KeyDepository.shut: the
//                                          Cathedral's window ends (`until`)
//   DeathPlay's actions (save_character, char_score, save_now, chat,
//   downed, ...) for /revive all's revives; ["downed", id, false] for a
//   lost shell brought back
//   ["log", line]                          what the script prints
// Null where the inputs are not those shapes. Script reference: those
// functions; tools/admin_play_native_verify runs both on a stubbed game.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class AdminPlay : public godot::RefCounted {
	GDCLASS(AdminPlay, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t KILL_EVERY_MS = 500; // retail_game.gd KILL_EVERY_MS
	static constexpr int64_t BOT_LIMIT = 4; // BOT_LIMIT
	static constexpr int64_t CHAT_ANNOUNCE = 3; // RetailSocial.CHAT_ANNOUNCE

	static godot::Variant run_text(godot::Dictionary books, const godot::Dictionary &tables, const godot::Dictionary &ctx, const godot::String &text);
	static godot::Variant kill_tick(godot::Dictionary books, const godot::Dictionary &ctx);
	static bool room_locked(const godot::Dictionary &books, const godot::String &key);
	static void room_closed(godot::Dictionary books, const godot::String &key);
	// {ok, line, event ("" none), until (null: unchanged)}
	static godot::Dictionary cathedral(const godot::Dictionary &depository, const godot::String &word);
	static bool tables_ok(const godot::Dictionary &tables);
	// fresh books: everything empty, server_quick on
	static godot::Dictionary books();
};
