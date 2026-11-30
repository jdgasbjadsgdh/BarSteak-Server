#pragma once

// The standalone server's run-room loot (items/player lane, 2026-11-22): a
// kill's drop as the retail game rolls and sends it, and the loot spots a
// held press waits on, without Godot.
//
// RunLoot, one per run room:
//   kill        a client's kill in a RetailRunRoom (FullRun.on_native_destroy
//               with REASON_HITPOINTS: full_run.gd _drop_for, its kill_plan on
//               the room's store): a boss's fall (its note for RunChests: the
//               room's chest spot), else a regular enemy's MissionDrops roll
//               (KillDrops.roll_mission; the Derelict's salvage room rolls
//               twice) at its feet. Call it before RetailRunRoom::destroyed.
//   drop_note   a GodotRunRoom "drop" note (full_run_efc.gd _lost/_drop_at,
//               on the room's own generator, source_seed ^ 0xEFC): the Elite
//               Fungus Cave's drill bats' own rate, the King Native's bundle,
//               the normal Fungus Cave King's chest (to RunChests::place),
//               else MissionDrops.roll
//   offer       each publication: every pickup made since, one CreateLoot of
//               its own to every client playing in the room
//               (retail_game.gd _capture_node on the EgyPickup,
//               StarBreakServer.spawn_loot; a Super Stat by the room's first
//               client's MK); a pickup no client was there for waits
//   take_sends  [[client id, Delta], ...] (Godot-shaped)
//
// LootBook, one per hub: what retail_game.gd keeps per client for the held
// presses (lane R's RetailPlay ctx: loot_spot, pickup_hold, kit):
//   note / note_sends   _note_loot: a spot [at, reach] where loot was made for
//               the client in its room (LOOT_REACH_PX; a client chest's
//               pieces CHEST_LOOT_REACH_PX), none for an autoapply item
//   loot_spot   _loot_near: the spot by a feet box (ctx loot_spot), -1
//   pickup      a held press that turned out a pickup (RetailPlay settle's
//               ["pickup", body]): the spot by that body goes
//   remember_kit / kit_before   _remember_kit (the kit as each state reply
//               saw it, near loot) and _kit_before_press (ctx kit for a
//               press's first hold)
//   watch_drops _watch_drops: a kit report with fewer of an item is the
//               client's own drop, a spot at its feet (the pickups' kit
//               reports: what a held press over a door or bay waits for)
//   forget      a client gone, or into another room
//
// Data: native/standalone/data/run_loot.json (tools/godot_export_run_loot.gd,
// --check) beside run_chests.json (RunChests::load_data first: its roll
// tables) and the catalogue (RunChests::set_catalogue, and
// LootBook::set_autoapply with LoginCatalogue::chest_tables()["autoapply"]).
// Held to Godot by tools/run_loot_check.py (tools/run_loot_dump against
// tools/godot_run_loot_record.gd: kills in the same generated rooms, the
// real full_run.gd / full_run_efc.gd drops, retail_game.gd's capture and
// spawn_loot, its _loot_spots).
//
// Known difference: a pickup that lands before it is sent rests on the floor
// here; Godot's physics leaves up to its safe_margin (0.08 px) above it (as
// RunChests'). One in the air falls exactly as EgyPickup's first frames do.

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <string>
#include <vector>

namespace standalone {

class RunChests;

class RunLoot {
public:
	static bool load_data(const godot::String &path, std::string *r_error);
	static bool data_loaded();

	// `efc_seed`: a GodotRunRoom's drop generator (its recipe's source_seed
	// ^ 0xEFC, full_run_efc.gd); unused in a RetailRunRoom
	RunLoot(const godot::String &map_id, const godot::String &role, int64_t efc_seed = 0);

	// a client's kill (`reason` 2, HITPOINTS) of object `id` in a
	// RetailRunRoom whose store is `store`, before its destroyed(); `rng`:
	// the hub's generator (Godot's global randf). A boss's fall answers its
	// note for RunChests::note ({"kind": "boss_fall", "props"}), else {}.
	godot::Dictionary kill(const godot::Dictionary &store, int64_t id, int64_t reason, const godot::Ref<godot::RandomNumberGenerator> &rng);
	// a GodotRunRoom "drop" note; a King Native's chest goes to `chests`
	void drop_note(const godot::Dictionary &note, RunChests *chests);
	// a Graveyard room's "egy_drop" note ({spec, feet, killer}: lane W's
	// EgyEnemy kill drop, rolled by the room): its pickup at those feet
	void egy_drop(const godot::Dictionary &note);
	// one physics frame (after the room's): the pickups not sent yet fall as
	// EgyPickup does (24 x 24, onto the room store's terrain)
	void frame(const godot::Dictionary &store, double dt = 1.0 / 60.0);
	// at a publication: `here`, the clients playing in the room in the
	// server's order; `first_mark`: the room's first client's MK
	void offer(const godot::Array &here, int64_t first_mark);
	godot::Array take_sends();
	// the pickups not sent yet: [[spec, Vector2 feet, velocity, landed], ...]
	const godot::Array &pending() const { return pickups; }

private:
	void pickup(const godot::Dictionary &spec, const godot::Vector2 &feet);
	void drop_at(const godot::String &vid, const godot::Vector2 &pos, const godot::Vector2 &size, bool no_drop, RunChests *chests);

	godot::String map;
	godot::String room_role;
	godot::Ref<godot::RandomNumberGenerator> efc_rng;
	godot::Array pickups;
	godot::Array sends;
};

class LootBook {
public:
	// BARSTEAK_PRESS_PICKUP_WAIT != "0" (retail_game.gd _pickup_hold)
	static bool pickup_hold();
	void set_autoapply(const godot::Dictionary &types) { autoapply = types; }

	void note(int64_t id, const godot::String &room, const godot::Vector2 &at, int64_t type, double reach = -1.0);
	// every CreateLoot in `sends` ([[id, Delta], ...]: RunLoot's, RunChests')
	// noted for its client in `room`: one item at LOOT_REACH_PX, a client
	// chest's at CHEST_LOOT_REACH_PX
	void note_sends(const godot::String &room, const godot::Array &sends);
	int64_t loot_spot(int64_t id, const godot::String &room, const godot::Rect2 &body) const;
	void pickup(int64_t id, const godot::String &room, const godot::Rect2 &body);
	// `kit`: the client's kit types now (sorted), `frame`: the poll's
	void remember_kit(int64_t id, const godot::String &room, const godot::Rect2 &feet_box, const godot::Array &kit, int64_t frame);
	godot::Array kit_before(int64_t id, const godot::String &room, int64_t frame, const godot::Array &kit_now) const;
	// `reports`: the client's character reports so far; answers the types it
	// dropped (each noted at `feet`)
	godot::Array watch_drops(int64_t id, const godot::String &room, int64_t reports, int64_t shell, const godot::Array &kit,
			const godot::Vector2 &feet, int64_t frame);
	void forget(int64_t id);

	// for checks: {id: {room, spots}}
	const godot::Dictionary &spots() const { return loot_spots; }

private:
	godot::Dictionary autoapply;
	godot::Dictionary loot_spots; // _loot_spots
	godot::Dictionary kit_seen;   // _kit_seen
	godot::Dictionary kit_reports; // _kit_reports
};

} // namespace standalone
