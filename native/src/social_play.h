#pragma once

// A player's typed lines and the social tick on data, engine-free (lane R,
// module R31), for the no-Godot hub: what retail_game.gd _text (with
// _key_master_text, RetailSocial.handle_text, run_text and its handlers)
// and RetailSocial._process (_name_check) do for a player WITHOUT rights,
// returned as actions. The owner's, admins' and semi-admins' rights are not
// here (deferred for the user's review): every player is answered as a
// shared server's non-admin (RetailSocial.command_denied's "Unknown
// command" for the commands they would need), and the two commands that
// test rights against the network (/owner) or the server's account links
// (/link, /unlink) come back for the hub to answer.
//
//  * text(social, tables, ctx, text)   one PlayerText (type 19)
//  * faction_request(social, tables, ctx, action, name)   a FactionAction
//      (type 44: 0 the roster window's packet, 1 registers a faction)
//  * tick(social, tables, ctx)   once a second (_name_check)
//  * tokenize(source)   AdminCommands._tokenize
//  * factions_data(factions), load_factions(parsed)   RetailSocial._save's
//      document ({version 1, factions}) and _load's reading of one
//
// `social` is the hub's social books, changed in place: factions, invites,
// reply_to, names (_name_check's: SocialTick), friends (FriendBook's
// players), profiles (FriendBook's), km_window (the key master's client
// windows seen). `tables`: game/tools/social_tables.gd (the script's
// command lists, aliases and help, and the command model's item listings
// (module R32: AdminCommands /items, /<shell> items, /item);
// native/standalone/data/social_tables.json).
// ctx: {id, host_mode, portal_keys, remote (a relayed player:
// remote_locations), names (id -> username of everyone online), online
// (game.online_ids() order), located (game.locations order), characters
// (id -> character, the ones _apply may change), maps (id -> the current
// map of its room), downed (id -> true), key_master_ready, near_key_master
// (_near_key_master), stats_rows ([[id, username or "Loading", world]] for
// /who), hidden, remote_locations, version_lines (build_info.gd lines())}.
//
// Actions, in order:
//   ["chat", id, text, error]          server.send_chat
//   ["entry", id, line]                server.send_chat_entry
//   ["roster", id, data]               server.send_faction_roster
//   ["links", id, links]               server.send_user_links
//   ["player_chat", to, from, text]    server.send_player_chat (room chat)
//   ["save_character", id, character, create]   server.set_character
//   ["control", id, name, value]       server.client_control (clear, leave,
//                                      chatname)
//   ["delta", id, delta]               server.send_delta
//   ["save_now", id]                   server.save_now
//   ["save_factions"], ["save_friends"]  the stores changed
//   ["combo_claim", "module"]          the module's finisher line:
//                                      RetailPlay::combo_claim
//   ["to_hub", text]                   a room host's: the hub runs it
//   ["show_score", id]                 retail_game.gd show_score(id, false)
//   ["travel", id, destination]        _travel (/lobby)
//   ["link", id, rest], ["unlink", id]   StarBreakServer.link_command /
//                                      unlink_command: lines on ok, else
//                                      the first as an error
//   ["owner", id, rest]                /owner: the owner's claim (rights)
//   ["model_command", id, text]        /toaster items: ExtraShells.item_lines
//                                      on the server's catalogue (the hub's)
//   ["log", line]                      what the script prints
// Null where the inputs are not those shapes. References: those functions;
// tools/social_play_native_verify runs both.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

class SocialPlay : public godot::RefCounted {
	GDCLASS(SocialPlay, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant text(godot::Dictionary social, const godot::Dictionary &tables, const godot::Dictionary &ctx, const godot::String &text);
	static godot::Variant faction_request(godot::Dictionary social, const godot::Dictionary &tables, const godot::Dictionary &ctx, int64_t action,
			const godot::String &name);
	static godot::Variant tick(godot::Dictionary social, const godot::Dictionary &tables, const godot::Dictionary &ctx);
	static godot::PackedStringArray tokenize(const godot::String &source);
	static godot::Dictionary factions_data(const godot::Dictionary &factions);
	static godot::Dictionary load_factions(const godot::Variant &parsed);
	// RetailSocial.command_denied for a player without rights ("" allowed)
	static godot::String denied(const godot::Dictionary &tables, const godot::String &text);
};
