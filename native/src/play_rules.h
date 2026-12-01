#pragma once

// The retail game's play loop on data, engine-free (lane R, module R27), for
// the no-Godot server (native/standalone/server/retail_play.hpp wraps it):
// what retail_game.gd does with a client's state reply and its presses,
// returning the effects as actions for the hub to apply.
//
//  * state_reply(record, client, snapshot, ctx)   _state's reply part
//      (_state_reply_script, _state_observed, the credit loop _credit_loop
//      with its callbacks _credit_hit, _gate_report, _credit_absent,
//      _credit_resync, and _coop_client / _coop_fresh): observed hit points,
//      the hit credit (CreditHit), own_credit / credited_at, the co-op
//      ledger, hidden HP, gate reports, kills the client made unseen, lost
//      hurt boxes. `record` is the room's record as RunRows publishes it
//      (receivers: each object as data {props, alive, meta, host}, or a
//      training dummy {kind: "dummy"}); `client` the client's own books (the
//      stand-in's metas: native_seen_objects, native_absent_objects,
//      credit_lows, native_stuck, native_missing_hurtboxes, coop_state,
//      rtt_ms, net_view_s, dummy_low); `snapshot` the reply
//      (ServerDeltaAck.worldstate_ with "expected", the paired request's
//      rows, and "rtt_ms"); ctx: {id, player_objid, now, wall, kick
//      {extra_hit, leech}, finisher, credits_below_zero, below_zero_credit,
//      buffer_ms, portal_keys, mission_damage, population}. Returns
//      {actions, kill_pending, credit_local}; actions in order:
//        ["damage", oid, amount, player_objid]   the kernel's on_damage
//        ["destroyed", oid, reason]              the object goes (2: HITPOINTS)
//        ["take_damage", oid, amount]            a Godot-side receiver's (the dummy)
//        ["delta", client id, delta]             a Delta for that client
//        ["combo_claim", "credit"]               the Toaster finisher's Leech
//        ["log", line]                           what the script prints
//  * input(record, client, input, ctx)   _player_input and the press
//      (_press_now, _hold_press, _resolve_press): ctx {id, player_objid, now,
//      blast (BlastGate.press), homing (or null), blocks_interact, feet_box,
//      buffer_ms, press_now_only, pickup_hold, loot_spot (or null), kit,
//      room_key, exit_rapid_names, eschaton, rapid, run_maps}. Returns
//      actions in order: ["pose", props], ["bay"], ["cancel_homing"],
//      ["start_homing"], ["blocked"], ["held"], then the press's own, as
//      PressRules.press_action plans it: ["travel", destination, gate,
//      entrance], ["interact", oid, player_objid] (a run room's object),
//      ["switch_shell", slot], ["create_shell", type], ["dispenser", n],
//      ["toaster_station"], ["key_master"], ["derelict_sealed"],
//      ["deposit", oid], ["buy_shop"], ["buy_hat", oid], ["buy_skin", oid],
//      ["exchange"], ["open_chest", oid], ["activated", oid], ["rapid"],
//      ["native_ui"]; and ["log", line].
//  * held_replies(client, snapshot, now)   _count_held_replies (in _state,
//      before the reply's own part)
//  * settle(record, client, ctx)   _settle_held_presses (each tick): a held
//      press resumes (its press resolved as above), turns out a pickup
//      (["pickup", body]: the loot spot by it goes), or waits; ["held_done"]
//      once none is held. ctx as input's, with kit (the kit now)
//  * travel(book, ctx)   _instance_for: the instance a trip goes to.
//      book {portals, instances} (the hub's: retail_game.gd portals and
//      _instances); ctx {id, now, destination, mission (_mission_of),
//      here (the room key), here_mission (_mission_of of its map),
//      side_rooms (RUN_SIDE_ROOMS when absent), pressed_gate ("gate:<n>" or
//      ""), gates_on, gate_pressable (GateRotation.gate(n, now).pressable),
//      gate_open_ms, capacity and untimed (PortalRules' when absent;
//      capacity: BARSTEAK_PORTAL_CAPACITY's), zone (_mission_zone),
//      portal_keys, paid (take_key_drop's answer: asked for by a result
//      ["need_paid", zone], the call then made again with it, its actions
//      kept), character (changed in place, as
//      the server's), faction (_faction_name), key_master_ready}. Returns {result, actions}: result ["travel",
//      destination, instance] (0: no mission) or ["refused", reason, chat
//      or null] (gate_shut, no_key, faction); actions in order:
//      ["close_portal" as "log"], ["gate_close", gate, reason, now],
//      ["chat", id, text, error], ["save_character", character],
//      ["open_seed", instance, mission] (_open_seed: the hub's seeds),
//      ["gate_open", gate, now, closes_at], ["gate_used", gate, entered],
//      ["gate_closes", gate, closes_at], ["announce_portal_open", mission,
//      destination, portal], ["log", line]
//  * entrance(book, run, pressed_gate, now, capacity)   run_entrance's
//      first rule: an open portal's own entrance ("" when none)
//  * state_extras(record, client, props, ctx)   the rest of _state (module
//      R30), before its reply part and after held_replies: _remember_kit
//      (client kit_seen), arrived_ms, then with the player's props
//      (StarBreakServer.get_player): the stand-in's pose, _toaster_sound
//      (toaster_anim, kick_ms, _toaster_combo_report on toaster_combo, the
//      attack sound), _extra_hit_controls, _warn_old_toaster_client, the
//      shields, _sync_level (level_check), homing cancelled by damage,
//      _spend_elite_key (elite_key_due: the room key the hub's
//      _elite_trip_done set), refill, /nohit; then Home and the screen
//      shake. ctx {id, now, frame (the hub's tick count), has_loot (it has
//      loot spots), loot_near (_loot_near of its feet box grown 64 px),
//      kit, module_info, character, downed, here (its room key), homing_hp
//      (or null), shields, no_hit (the room's), room_map, sc_opening}.
//      Actions in order: ["pose", props], ["room_sound", sound, delta,
//      except id] (to everyone in the room but that one), ["delta", id,
//      delta], ["control", id, name, value] (StarBreakServer.client_control),
//      ["chat", id, text, error], ["construct_shields"], ["cancel_homing",
//      "damage"], ["save_character", character], ["sync_home"] (the hub's
//      Home), ["log", line]. Client books: portal_entry (the hub's),
//      arrived_ms, kit_seen, toaster_anim, kick_ms, toaster_combo,
//      extra_ctl_at, extrahit_sent, noextra_sent, toaster_client_checked,
//      level_check, elite_key_due, refill (the hub's), no_hit, retail_shake
//  * combo_claim(client, source, ctx)   _toaster_combo_claim: the finisher's
//      Leech claimed ("credit": state_reply's ["combo_claim", "credit"];
//      "module": the "/__barsteak finisher" line); ctx {id, now, character,
//      props}; actions ["delta", ...] (the Leech), ["log", ...]
//  * start_homing(homing, ctx)   _start_homing ([H], module R35): `homing`
//      the hub's countdowns (id -> {due, key, spark, hp}, changed in place);
//      ctx {id, now, key (its room), map (the room's current map), data (the
//      room record's data: its props' nohome; safe: Eschaton and Home),
//      portal_keys, arrived_ms (the client book's, or null: the instant
//      window), spark, health (the stand-in's)}. Actions: ["travel", id,
//      "home"] (now), or the countdown kept; ["log", line]
//  * cancel_homing(homing, id, why)   _cancel_homing (state_extras'
//      ["cancel_homing", "damage"], input's ["cancel_homing"]: "input", an
//      enemy's hit on the client: "hit")
//  * homing_due(homing, locations, now)   _finish_homing (each tick):
//      ["travel", id, "home"] for each countdown that ran out (one whose
//      player left its room is dropped). A fall drops the countdown
//      without a line (_player_died: homing.erase(id))
//  * quick_command(player_quick, ctx)   _player_quick_command (/quick, a
//      player's own switch for the portals they open: TripFacts.quick_start
//      reads it; who may type it is the hub's); ctx {id, text, portal_keys,
//      server_quick, character}; actions ["chat", ...], ["log", ...]
//  * show_score(character, tables, ctx)   show_score: tables the boss
//      tables (score_tables); ctx {id, fallen, charprops (else the
//      character's), award, tiers (each item's ItemDescription tier, in
//      order), name (RetailSocial._name, for a fallen shell)}. {actions:
//      [["char_score", id, message] (server.send_char_score), ["log", ...]],
//      result: {final, before, after}}
//  * level_xp()   mission_score.gd LEVEL_XP
//  * close_portal(portals, key, reason, gates_on, now)   _close_portal:
//      ["log", RETAIL_PORTAL_CLOSED ...], ["gate_close", gate, LIFETIME or
//      INTERNAL, now]
//  * press_span(rtt_ms, buffer_ms, press_now_only)   _press_span_ms
// Null where the inputs are not the shapes above. References: those
// functions in retail_game.gd; tools/play_rules_native_verify runs both.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class PlayRules : public godot::RefCounted {
	GDCLASS(PlayRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant state_reply(godot::Dictionary record, godot::Dictionary client, const godot::Dictionary &snapshot, const godot::Dictionary &ctx);
	// the credit loop passes by, in a few plain tests, every row it would
	// leave as it is (BARSTEAK_CREDIT_FAST=0: every row the whole way, as
	// before; the standalone's BARSTEAK_CREDIT_CHECK runs both and compares)
	static bool &fast_rows();
	// rows passed by and rows that took the whole way since the start
	// (the fast path only; for the checks)
	static int64_t &rows_passed();
	static int64_t &rows_whole();
	static godot::Variant input(godot::Dictionary record, godot::Dictionary client, const godot::Dictionary &input, const godot::Dictionary &ctx);
	static godot::Variant held_replies(godot::Dictionary client, const godot::Dictionary &snapshot, int64_t now);
	static godot::Variant settle(const godot::Dictionary &record, godot::Dictionary client, const godot::Dictionary &ctx);
	static godot::String entrance(const godot::Dictionary &book, const godot::String &run, const godot::String &pressed_gate, int64_t now, int64_t capacity);
	static godot::Variant travel(godot::Dictionary book, const godot::Dictionary &ctx);
	static godot::Variant state_extras(const godot::Dictionary &record, godot::Dictionary client, const godot::Dictionary &props, const godot::Dictionary &ctx);
	static godot::Variant combo_claim(godot::Dictionary client, const godot::String &source, const godot::Dictionary &ctx);
	static godot::Array level_xp();
	static godot::Variant start_homing(godot::Dictionary homing, const godot::Dictionary &ctx);
	static godot::Array cancel_homing(godot::Dictionary homing, int64_t id, const godot::String &why);
	static godot::Variant homing_due(godot::Dictionary homing, const godot::Dictionary &locations, int64_t now);
	static godot::Variant quick_command(godot::Dictionary player_quick, const godot::Dictionary &ctx);
	static godot::Variant show_score(const godot::Dictionary &character, const godot::Dictionary &tables, const godot::Dictionary &ctx);
	static godot::Array close_portal(godot::Dictionary portals, const godot::String &key, const godot::String &reason, bool gates_on, int64_t now);
	static int64_t press_span(int64_t rtt_ms, int64_t buffer_ms, bool press_now_only);
};
