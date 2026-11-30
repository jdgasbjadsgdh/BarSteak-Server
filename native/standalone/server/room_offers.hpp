#pragma once

// The standalone server's per-client room offers (items/player lane,
// 2026-11-22): what retail_game.gd sends each client of a room once per
// arrival, without Godot.
//
// ToasterDispensers, one per room (any room: /spawn toaster makes them):
//   spot     _dispenser_spot: the floor beside a player, nearest first (0,
//            +-96 .. +-384 px), found as MissionChest.find_floor finds one
//            (straight down, then out to either side; a floor, its chest box
//            clear), within 48 px of where it looked, where the dispenser's
//            press box overlaps no other press target
//   spawn    _spawn_dispenser's entry: number n, objects 6300000 + 2n (art)
//            and + 1 (press box)
//   offer    _offer_dispensers, each publication: a copy (its art -- the
//            add-on's spawner where the client's report 136 says it has it,
//            else a stock clip: ExtraShells.dispenser_art -- and its press
//            box, created in that client's world alone) to each client
//            playing in the room that has none since it arrived; and the
//            room's press targets for the copies still held ("only" those
//            clients)
//   use      _use_dispenser: a Spark becomes a Toaster (HubShops::
//            become_toaster); its copy is used up (destroyed in that client)
// EschatonLodge, one per hub: _offer_lodge, the add-on's `eschatonlodge`
// decor once per arrival in Eschaton to each client whose add-on has the
// clip, looked at every 500 ms -- only with Eschaton's wings
// (BARSTEAK_ESCHATON_WINGS=1, eschaton_wings.gd enabled(); off by default,
// and the standalone hub has no wings yet).
//
// A client's `arrival`: anything that changes each time it arrives in a room
// (Godot keys these by the arrival's player stand-in, players[id]).
// Deltas are Godot-shaped ([[client id, Delta], ...]).
// Held to Godot by tools/room_offers_check.py.

#include "hub_shops.hpp"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <vector>

namespace standalone {

// A client in the room at a publication.
struct OfferClient {
	int64_t id = 0;
	int64_t arrival = 0;        // its arrival's token
	bool playing = false;       // phase 3 in this room's world
	godot::String module_info;  // its report 136
};

class ToasterDispensers {
public:
	// `home`: the room is a Home (the stock art then is the Home's own)
	explicit ToasterDispensers(bool home = false) : in_home(home) {}

	// _dispenser_spot beside a player whose feet are `near`, on the room
	// store's terrain, clear of `targets` (the room's other press boxes);
	// Vector2(INF, INF) when there is none
	static godot::Vector2 spot(const godot::Dictionary &store, const godot::Vector2 &near, const godot::Array &targets);
	// a new dispenser at `feet`: its number
	int64_t spawn(const godot::Vector2 &feet);
	// each publication: the copies to send ([[id, Delta], ...] via
	// take_sends) and the press targets ({oid: {box, toaster_dispenser, only}})
	godot::Dictionary offer(const std::vector<OfferClient> &here);
	// a press on dispenser `n` (its target's toaster_dispenser) by `client`
	// in its current arrival; `charid` the new shell's
	godot::Array use(const HubClient &client, int64_t arrival, int64_t n, int64_t charid);
	godot::Array take_sends();
	int64_t count() const { return int64_t(entries.size()); }

private:
	struct Entry {
		int64_t n = 0;
		godot::Vector2 feet;
		godot::Dictionary sent; // client id -> arrival
		godot::Dictionary used; // client id -> true
	};
	bool in_home = false;
	std::vector<Entry> entries;
	godot::Array sends;
	static int64_t made; // _dispensers_made (the server's, every room's)
};

class EschatonLodge {
public:
	// eschaton_wings.gd enabled(): BARSTEAK_ESCHATON_WINGS=1
	static bool enabled();
	// _offer_lodge at `now_ms`: [[id, Delta], ...]
	godot::Array offer(const std::vector<OfferClient> &here, int64_t now_ms);

private:
	int64_t next_ms = 0;
	godot::Dictionary sent; // client id -> arrival
};

} // namespace standalone
