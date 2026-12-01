#pragma once
// The standalone server's play loop (lane R, 2026-11-22): what retail_game.gd
// does with a playing client's reports, on the lane's native modules
// (PlayRules, native/src/play_rules.h, on CreditHit, CreditRules, CoopBook,
// PressRules, HeldPresses), returned as actions for the hub to apply.
//
// Per client report:
//   state_reply  a ServerDeltaAck (type 13) paired with the request it
//                answers: retail_game.gd _state's reply part
//                (_state_reply_script): observed hit points, the hit credit
//                (own_credit, credited_at, the encounter floors of below-zero
//                rooms), the co-op ledger by view, hidden HP, gate reports,
//                kills the client made unseen, lost hurt boxes, rows resent.
//   input        a PlayerInput (type 14), with the interaction pose of the
//                last type 133 as "_pose": _player_input, _press_now,
//                _hold_press, _resolve_press.
//   held_replies a state reply's count for the client's held presses (call it
//                before state_reply: _state's _count_held_replies)
//   settle       each tick while the client has held presses
//                (_settle_held_presses): resumed, a pickup (["pickup", body]:
//                the loot spot by that body goes), still waiting;
//                ["held_done"] once none is held
//
// The caller keeps, per client, its books (a Dictionary: the stand-in's metas
// in Godot) and passes the room's record (retail_game.gd's room record: what
// RetailRunRoom keeps as `record`, the hub's own for Eschaton). For a run room
// the credit reads each published object as data: store_receivers makes
// record.receivers from the room's RunObjects store (its props and meta, the
// same Dictionaries: the credit changes them in place, as _credit_hit changes
// a WorldObject's). The snapshot is ServerDeltaAck.worldstate_ with
// "expected" (the paired request's published rows) and "rtt_ms", as
// StarBreakServer hands retail_game.gd _state.
//
// Actions, in order (PlayRules' own shapes):
//   ["damage", id, amount, player_objid]   RetailRunRoom::damage (the kernel's
//                                          on_damage: WorldHost.on_damage)
//   ["destroyed", id, reason]              RetailRunRoom::destroyed (2: HITPOINTS)
//   ["take_damage", id, amount]            a hub receiver's (the training dummy)
//   ["delta", client id, delta]            a Delta for that client (extra hit
//                                          numbers, a lost hurt box made again)
//   ["combo_claim", "credit"]              the Toaster finisher's Leech
//   ["pose", props]                        the player's reported pose
//                                          (retail_player.gd update_native)
//   ["bay"], ["cancel_homing"], ["start_homing"], ["blocked"], ["held"]
//   ["travel", destination, gate, entrance]  a portal or door (entrance: a
//                                          run's entrance, retail_game.gd run_entrance)
//   ["interact", id, player_objid]         RetailRunRoom::interact (a run
//                                          room's object: host.on_interact)
//   ["switch_shell", slot], ["create_shell", type], ["dispenser", n],
//   ["toaster_station"], ["key_master"], ["derelict_sealed"], ["deposit", id],
//   ["buy_shop"], ["buy_hat", id], ["buy_skin", id], ["exchange"],
//   ["open_chest", id], ["activated", id], ["rapid"], ["native_ui"]
//   ["log", line]                          what retail_game.gd prints
// apply() carries out the run room's own (damage, destroyed, interact).
//
// Held to Godot: game/tools/play_rules_native_verify (PlayRules against
// retail_game.gd's script on real WorldObjects, reply by reply) and
// tools/retail_play_check.py (this file's build against the Godot build of
// PlayRules, reply by reply, on the recorded inputs of
// tools/godot_play_record.gd).
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <functional>
#include <string>

namespace standalone {

class RetailRunRoom;

class RetailPlay {
public:
	struct Result {
		godot::Array actions;
		bool ok = false;           // false: inputs not of PlayRules' shapes
		bool kill_pending = false; // publish at once (a kill this reply made)
		bool credit_local = false; // the credit took the client's number to 0
	};
	// record.receivers: each object `store` holds that the last publication
	// (record.objects) carried, as {props, meta, alive, host} over the
	// store's own Dictionaries (meta made for an object that has none)
	static void store_receivers(godot::Dictionary record, godot::Dictionary store);
	// the hub's training dummy as a receiver
	static void dummy_receiver(godot::Dictionary record, int64_t oid);
	// ctx: {id, player_objid, now, wall, kick {extra_hit, leech}, finisher,
	// credits_below_zero, below_zero_credit, buffer_ms, portal_keys,
	// mission_damage, population} (play_rules.h)
	static Result state_reply(godot::Dictionary record, godot::Dictionary client, const godot::Dictionary &snapshot, const godot::Dictionary &ctx);
	// BARSTEAK_CREDIT_CHECK=1: each state reply also credited the whole way
	// (PlayRules::fast_rows off) on deep copies of the record, the client's
	// books, the snapshot and ctx, and everything compared: the actions,
	// kill_pending, credit_local, the record, the client's books, the
	// mission tally. CREDIT_CHECK_MISMATCH lines for the first differences;
	// the counts by credit_check_line (and Hub's decode comparison).
	static bool credit_check();
	static godot::String credit_check_line();
	static void credit_check_decode(bool same, const godot::String &detail);
	// ctx: {id, player_objid, now, blast, homing, blocks_interact, feet_box,
	// buffer_ms, press_now_only, pickup_hold, loot_spot, kit, room_key,
	// exit_rapid_names, eschaton, rapid, run_maps} (play_rules.h)
	static Result input(godot::Dictionary record, godot::Dictionary client, const godot::Dictionary &input, const godot::Dictionary &ctx);
	static bool held_replies(godot::Dictionary client, const godot::Dictionary &snapshot, int64_t now);
	// ctx as input's, with kit (the client's kit now)
	static Result settle(godot::Dictionary record, godot::Dictionary client, const godot::Dictionary &ctx);
	// the rest of a state reply (call it before state_reply, after
	// held_replies; props: the player's latest, StarBreakServer.get_player):
	// the stand-in's pose, Toaster sounds and finishers, the Extra Hit
	// controls, old clients, the level check, homing, the elite key,
	// refill, /nohit, Home, the shake. ctx and actions: play_rules.h
	// state_extras (["room_sound", sound, delta, except id]: a Delta for
	// everyone in the room but that one; ["control", id, name, value]:
	// client_control)
	static Result state_extras(const godot::Dictionary &record, godot::Dictionary client, const godot::Dictionary &props, const godot::Dictionary &ctx);
	// the Toaster finisher's Leech claimed: state_reply's ["combo_claim",
	// "credit"], or the module's "/__barsteak finisher" line ("module");
	// ctx {id, now, character, props}
	static Result combo_claim(godot::Dictionary client, const godot::String &source, const godot::Dictionary &ctx);
	// A player's chat and the social tick (SocialPlay, native/src/social_play.h:
	// every player answered as one without rights): social is the hub's
	// books {factions, invites, reply_to, names, friends, profiles,
	// km_window}; tables native/standalone/data/social_tables.json
	// (load_social_tables); ctx and actions: social_play.h. Load and save
	// the stores with SocialPlay::load_factions / factions_data and
	// FriendBook::load_data / store_data on ["save_factions"] /
	// ["save_friends"].
	static godot::Dictionary load_social_tables(const std::string &path, std::string *error);
	static Result social_text(godot::Dictionary social, const godot::Dictionary &tables, const godot::Dictionary &ctx, const godot::String &text);
	// a FactionAction (type 44): 0 the roster, 1 a registration
	static Result faction_request(godot::Dictionary social, const godot::Dictionary &tables, const godot::Dictionary &ctx, int64_t action,
			const godot::String &name);
	// once a second
	static Result social_tick(godot::Dictionary social, const godot::Dictionary &tables, const godot::Dictionary &ctx);
	// A boss win (BossWin, native/src/boss_win.h: retail_game.gd
	// _boss_defeated): RetailRunRoom's {"kind": "victory"} note. hub
	// {mission_damage, portals, room (the boss room's record)}, changed in
	// place; tables load_boss_tables(native/standalone/data/boss_tables.json);
	// ctx and actions: boss_win.h (["chest_keys", room key, {id: zones}]:
	// RunChests::set_chest_keys).
	static godot::Dictionary load_boss_tables(const std::string &path, std::string *error);
	static Result boss_defeated(godot::Dictionary hub, const godot::Dictionary &tables, const godot::Dictionary &ctx);
	// the tagged encoding (ints as text, floats by their bits, Vector2 /
	// Vector2i / Rect2 by their components, Dictionaries as [key, value]
	// pairs) as game/tools/boss_tables.gd and play_rules_native_verify.gd enc
	// write it
	static godot::Variant untag(const godot::Variant &tagged);
	// Homing ([H]), /quick and the score overlay (PlayRules, play_rules.h:
	// start_homing, cancel_homing, homing_due, quick_command, show_score):
	// `homing` the hub's countdowns (id -> {due, key, spark, hp}),
	// `player_quick` its players' own /quick (id -> bool)
	static Result start_homing(godot::Dictionary homing, const godot::Dictionary &ctx);
	static godot::Array cancel_homing(godot::Dictionary homing, int64_t id, const godot::String &why);
	static Result homing_due(godot::Dictionary homing, const godot::Dictionary &locations, int64_t now);
	static Result quick_command(godot::Dictionary player_quick, const godot::Dictionary &ctx);
	// tier_of(type): an item's ItemDescription tier (the server's catalogue);
	// ctx as play_rules.h show_score's, its tiers made here
	static Result show_score(const godot::Dictionary &character, const godot::Dictionary &boss_tables, godot::Dictionary ctx,
			const std::function<int64_t(int64_t type)> &tier_of);
	// A player's death (DeathPlay, native/src/death_play.h; module R38):
	//   died            the death report (type 134: StarBreakServer's
	//                   player_died), retail_game.gd _player_died
	//   revive          game.revive
	//   revive_command  a "/revive ..." line from a player who may type it
	//                   (RetailSocial: everyone on a single-client server; a
	//                   shared server's non-admins get SocialPlay's "Unknown
	//                   command"); not ok for "/revive all" (the admins')
	//   arrival         the death's part of a trip (_travel), before the
	//                   new room's world is made: result dead_out
	// hub {locations, characters, downed, homing, portals, bots, players},
	// the hub's books, changed in place; boss_tables load_boss_tables'.
	// died's ctx {id, map, rapid, in_mission, portal_keys, host_mode}: its
	// tiers made here with tier_of (the fallen shell's items). Actions and
	// the rest of ctx: death_play.h.
	struct Death {
		godot::Array actions;
		bool ok = false;     // false: inputs not of DeathPlay's shapes
		bool result = false; // revive: revived; revive_command: its line ok; arrival: dead_out
	};
	static Death died(godot::Dictionary hub, const godot::Dictionary &boss_tables, godot::Dictionary ctx,
			const std::function<int64_t(int64_t type)> &tier_of);
	static Death revive(godot::Dictionary hub, const godot::Dictionary &boss_tables, const godot::Dictionary &ctx);
	static Death revive_command(godot::Dictionary hub, const godot::Dictionary &boss_tables, const godot::Dictionary &ctx);
	static Death arrival(godot::Dictionary hub, const godot::Dictionary &ctx);
	// The players' shields against a run room's kernel shots: ShieldPlay
	// (native/src/shield_play.h) on its tables
	// (native/standalone/data/shield_tables.json, read here): per state
	// reply shield_rel(props, tables) and the constructs'
	// (get_player_shields), then each physics tick ShieldPlay::tick(book,
	// players, shots, frame, now) -> ["shield_take", oid] / ["shield_end",
	// oid] for the room; ShieldPlay::taken_at_end for a shot's own end;
	// ShieldPlay::shield_row for a held shot's row.
	static godot::Dictionary load_shield_tables(const std::string &path, std::string *error);
	// the run room's part of `actions`: damage, destroyed, interact
	static void apply(RetailRunRoom &room, const godot::Array &actions);

	// A trip's instance (retail_game.gd _instance_for, PlayRules.travel):
	// `result` ["travel", destination, instance] (0: no mission; the hub then
	// enter_run(s, map, role, entry, instance), rooms keyed
	// <map>@<role>#<instance>) or ["refused", reason, chat or null]
	// (gate_shut, no_key, faction: the player stays). `actions` the hub's to
	// carry out in order: ["gate_close", gate, reason, now], ["chat", id,
	// text, error], ["save_character", character], ["open_seed", instance,
	// mission], ["gate_open", gate, now, closes_at], ["gate_used", gate,
	// entered], ["gate_closes", gate, closes_at], ["announce_portal_open",
	// mission, destination, portal], ["log", line].
	struct Trip {
		godot::Array result;
		godot::Array actions;
		bool ok = false; // false: inputs not of PlayRules' shapes
	};
	// book {portals, instances}: the hub's, kept across trips. ctx as
	// play_rules.h travel's, without paid: take_key_drop(id, zone) is asked
	// only when the trip opens a keyed portal (StarBreakServer.take_key_drop,
	// KEY_PAID_MS 3000).
	static Trip portal_trip(godot::Dictionary book, godot::Dictionary ctx, const std::function<bool(int64_t id, int64_t zone)> &take_key_drop);
	// A press's ["travel", destination, gate, entrance] (input's actions):
	// its destination (an entrance: an open portal's own, else
	// run_entrance(run), the hub's rest of retail_game.gd run_entrance:
	// the Derelict's, /quick's boss room, the elite key's; null keeps the
	// run), "lobby" as "eschaton", then portal_trip with
	// trip_ctx(destination, pressed_gate)'s ctx. capacity_override:
	// BARSTEAK_PORTAL_CAPACITY's (0: PortalRules').
	static Trip press_trip(godot::Dictionary book, const godot::Array &press, int64_t now,
			const std::function<godot::String(const godot::String &run)> &run_entrance,
			const std::function<godot::Dictionary(const godot::String &destination, const godot::String &pressed_gate)> &trip_ctx,
			const std::function<bool(int64_t id, int64_t zone)> &take_key_drop, int64_t capacity_override = 0);

	// What a trip's ctx knows of maps (TripFacts, native/src/trip_facts.h,
	// on native/standalone/data/trip_tables.json: load it once with
	// load_trip_tables; {} and the error on failure):
	static godot::Dictionary load_trip_tables(const std::string &path, std::string *error);
	// {destination, mission, here, here_mission, zone}: add id, now, gate
	// state, portal_keys, character, faction, key_master_ready for portal_trip
	static godot::Dictionary trip_ctx(const godot::Dictionary &tables, const godot::String &destination, const godot::String &here,
			const godot::String &here_map);
	// run_entrance's rest for press_trip: the Derelict's first room, /quick's
	// boss room, the elite key's Elite Star Cathedral. elite_trip: the elite
	// key is spent once its holder's client reports from there
	// (retail_game.gd _elite_trips / _spend_elite_key: the hub's).
	static godot::String run_entrance_rest(const godot::Dictionary &tables, const godot::String &run, bool quick, int64_t elite_held,
			bool *elite_trip = nullptr);
};

} // namespace standalone
