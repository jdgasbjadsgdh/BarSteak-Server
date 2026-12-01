#pragma once

// The standalone server's run-room chests (items/player lane, 2026-11-22):
// a boss's or midboss's chest as the retail game drops, places and offers it,
// without Godot. One RunChests per run or mission room (server/run_room.hpp,
// the MA lane's rooms).
//
// What it does, and the Godot code it follows:
//   victory_drop  WorldHost._victory_chest and room.gd _drop_fight_chest: a
//               mission's (or a Godot fight room's) chest once won
//   maybe_drop  full_run.gd _maybe_chest: once the room's boss or midboss is
//               down (RunRewards.chest_due), once per room, at the recorded
//               spot or the boss's feet (RunRewards.chest_feet, the room's
//               bounds: WorldHost.holds_point, else the first player's feet)
//   drop        MissionChest.drop: MissionChests.roll (the IP17 ChestRolls
//               with mission_chests.gd's rules, then its second shuffle,
//               KillDrops.shuffle_specs; no keys rolled in: the hub's
//               keys_in_chests is off) at the feet, seeded
//   place       MissionChest.place: a chest holding given contents
//               (/spawn chest)
//   frame       its fall (EgyPickup's GRAVITY and FALL_CAP onto the room's
//               terrain: the store's solids, one-way ledges, polygons and
//               terrain objects) and its LIFETIME_S
//   offer       retail_game.gd _offer_chest, each publication: a chest of 2+
//               items, once landed, is each playing client's own CreateLoot
//               (the items as ChestItems.chest_items makes them, IP18, with a
//               boss-kill winner's keys, the Cathedral's UC and each Super
//               Stat by the client's MK: _chest_key_items, _chest_uc_items,
//               _items_for), once per client; a chest of fewer is the
//               server's own
//   rows        retail_game.gd _objects' rows of the server's own chests:
//               the press box (2000000 + n, CHEST_BOX, interact 1, type 5)
//               and the art (3000000 + n + 1, `chest`), n from the room's
//               NetCapture.Ids
//   press       _resolve_press for these targets (not_for: a client that
//               opened one is no longer offered it) and _open_chest_for: the
//               opener's sound, lid (_chest_opened_for) and each piece as a
//               one-item CreateLoot, once per account
// Deltas are Godot-shaped, as retail_game.gd hands StarBreakServer.send_delta
// (session.cpp's send_message takes them as they are).
//
// Data: native/standalone/data/run_chests.json
// (tools/godot_export_run_chests.gd, with --check). The catalogue tables come
// from the hub's login catalogue (LoginCatalogue::chest_tables).
// Held to Godot by tools/run_chests_check.py (tools/run_chests_dump against
// tools/godot_run_chests_record.gd: the real MissionChest and retail_game.gd
// chest functions in the same generated room).
//
// Known difference (MEASURED 2026-11-22, 96 chests in the eff_run boss and
// mid, sc_run boss and etl_run boss rooms): Godot's physics leaves a landed
// chest above the floor by what its motion test leaves of
// CharacterBody2D.safe_margin (0.08 px; 0.005-0.064 px measured, varying
// with the last frame's motion); here it rests on the surface, so a
// CreateLoot's or row's ymp can be up to 41 mp (0.08 px) larger. The frame
// it lands in is the same. A chest started inside terrain (never the game's:
// a boss's feet or a recorded spot) is pushed straight out here; Godot
// recovers it partway, frame by frame.
//
// Threads: none of its own; call it from the thread that runs the room.

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <string>
#include <vector>

namespace standalone {

// What full_run.gd _maybe_chest reads of its room. RetailRunRoom keeps these
// itself (FullRun's _status, state.defeated.has(role), _early_win and
// Room.map_bounds): the caller hands them over.
struct ChestRoomView {
	godot::Dictionary status;
	bool defeated = false;
	bool early_win = false;
	godot::Rect2 bounds;                                     // Room.map_bounds
	godot::Vector2 player_feet = godot::Vector2(INFINITY, INFINITY); // WorldHost.room_player_feet
	godot::Vector2 portal_feet = godot::Vector2(INFINITY, INFINITY); // the room's way home (RetailRunRoom::exit_id), its feet
};

// A client in the room, as retail_game.gd's chest functions read it.
struct ChestClient {
	int64_t id = 0;            // the client id (a Delta's recipient)
	godot::String account;     // server.get_account_name ("" for none)
	int64_t mark = 1;          // _mark_of: its character's MK (1..6)
	bool bot = false;          // _bots.has(id): no UC
	int64_t shell_type = 0;
};

class RunChests {
public:
	// data/run_chests.json, read once for every room
	static bool load_data(const godot::String &path, std::string *r_error);
	static bool data_loaded();
	// the hub catalogue's tables: LoginCatalogue::chest_tables() ("names": the
	// server's name table, "clips" and "super": RetailCatalogue's)
	static void set_catalogue(const godot::Dictionary &tables);
	// one physics frame of a falling body (MissionChest's, EgyPickup's: the
	// same gravity onto the same terrain) of `size` with its feet at `feet`:
	// true once it rests on the floor (run_loot.cpp's pickups use it)
	static bool fall_step(const godot::Dictionary &store, godot::Vector2 &feet, float &velocity, const godot::Vector2 &size, double dt);
	// MissionChest.find_floor on the room store's terrain: the nearest floor
	// to `near` (feet) with room for a chest -- straight down first, then out
	// to either side in 16 px steps within 320 px, each a downward ray from a
	// chest's height above to 400 px below whose first hit faces up (normal
	// y <= -0.7), with the chest's box (less 1 px a side) clear there;
	// Vector2(INF, INF) when there is none
	static godot::Vector2 find_floor(const godot::Dictionary &store, const godot::Vector2 &near);
	// the data's chest maps (any id whose base, before "@", is one): every
	// run, every mission with a MissionDrops family and Godot's fight rooms
	// (sc, sc_boss_elite, hive, hive_elite, egy)
	static bool has_rules(const godot::String &map_id);
	// the chest a chest map's room drops once won (not a run's: its room's
	// role decides): true for a boss's, false for a midboss's
	// (WorldHost.chest_mid), nil for none
	static godot::Variant victory(const godot::String &map_id);
	// MissionChest.recorded_spot: Vector2(INF, INF) for none
	static godot::Vector2 recorded_spot(const godot::String &map_id, bool boss);
	// what run_loot.cpp shares of these: "roll_tables" (MissionDrops.
	// ROLL_TABLES), "names", "clips", "super" (the catalogue's)
	static godot::Dictionary shared(const godot::String &name);
	// A map's chest rules (rule sets resolved): "boss" or "mid"; empty when
	// the map has none
	static godot::Dictionary chest_rules(const godot::String &map_id, bool boss);

	// `map_id`: the run ("eff_run"), `role`: the room ("boss", "mid", ...)
	RunChests(const godot::String &map_id, const godot::String &role);

	// a room note (RetailRunRoom::take_notes): a "boss_fall" is the boss's
	// feet for the chest's spot (full_run.gd _note_boss_fall)
	void note(const godot::Dictionary &room_note);
	// _maybe_chest after the room's frame: the room's chest, once, when due;
	// `seed`: its RandomNumberGenerator's (Godot randomizes one), `uc_seed`:
	// the hub's randi() its UC roll takes. Its number, or 0.
	int64_t maybe_drop(const ChestRoomView &view, int64_t seed, int64_t uc_seed);
	// a mission's or Godot fight room's chest once its room is won
	// (WorldHost._victory_chest, room.gd _drop_fight_chest): victory()'s
	// chest at the recorded spot, else `fallen` (the adapter's chest_feet,
	// else the fallen boss's feet; INF for none) if the room's bounds hold
	// it, else view.player_feet, else the origin. Once per room; its number,
	// or 0 (no chest for this map, or dropped already). (Not for a run's
	// rooms: maybe_drop. Not for the Graveyard fight's: egy_fight.gd drops
	// map "egy"'s boss chest 96 px right of the way out's feet, by drop().)
	int64_t victory_drop(const ChestRoomView &view, const godot::Vector2 &fallen, int64_t seed, int64_t uc_seed);
	// MissionChest.drop / place; `feet` in px. The chest's number (1, 2, ...),
	// or 0 when the data has no rules for this map (error() says so).
	int64_t drop(const godot::Vector2 &feet, bool boss, int64_t seed, int64_t uc_seed);
	int64_t place(const godot::Vector2 &feet, const godot::Array &contents, const godot::Dictionary &shell_items = {});
	// _grant_keys' "chest_keys": {client id: [zones]}, taken once each
	void set_chest_keys(const godot::Dictionary &keys);

	// one physics frame: falls and lifetimes; `store`: the room's
	// (RetailRunRoom::store(): its terrain and terrain objects)
	void frame(const godot::Dictionary &store, double dt = 1.0 / 60.0);
	// _offer_chest for every chest, at a publication: `here`, the clients
	// playing in the room, in the server's order
	void offer(const std::vector<ChestClient> &here);
	// the server's own chests' rows for this publication ({objid: props})
	godot::Dictionary rows();
	// a press: the best of these chests' targets for client `id` with its
	// feet box `body` (overlap score, -1: none), as _resolve_press scores them
	int64_t target(int64_t id, const godot::Rect2 &body, int64_t *r_score = nullptr) const;
	// _open_chest_for on a target target() answered
	void open(const ChestClient &client, int64_t oid);
	// both, for a caller with no other targets: true when a chest took it
	bool press(const ChestClient &client, const godot::Rect2 &body);

	// since the last call: [[client id, Delta], ...] in the order sent
	godot::Array take_sends();

	// _items_for for a caller outside the chests (Eschaton's perf chest):
	// each Super Stat as the client's MK's, the next MK after it
	godot::Array client_items(int64_t mark, const godot::Array &own) const { return items_for(mark, own); }

	// for checks: a chest's state ({"n", "feet", "landed", "frames", "age",
	// "contents", "items", "sent", "opened_by", "not_for", "ids"}), or {}
	godot::Dictionary chest_state(int64_t n) const;
	int64_t chest_count() const { return int64_t(chests.size()); }
	// a chest gone before its time (a check's; Godot's queue_free)
	void remove(int64_t n);
	const std::string &error() const { return failure; }

private:
	struct Chest {
		int64_t n = 0;
		godot::Vector2 feet;
		float velocity = 0.0f;
		bool landed = false;
		int64_t frames = 0;
		double age = 0.0;
		godot::String map_id; // "" for a placed chest
		bool boss = false;
		godot::Array contents;
		godot::Dictionary shell_items; // a perf chest's items by active shell type
		bool has_items = false;
		godot::Array items;           // retail_items
		godot::Dictionary sent;       // retail_sent
		int64_t uc_seed = 0;
		bool uc_rolled = false;
		godot::Array uc_amounts;
		godot::Dictionary uc_sent;
		godot::Dictionary opened_by;  // retail_opened_by: who -> true
		godot::Dictionary opened_ids; // retail_opened_ids: client id -> true (not_for)
		int64_t id = 0;               // NetCapture.Ids: the chest's; its art's is id + 1
		bool gone = false;
	};
	Chest *find(int64_t n);
	const Chest *find(int64_t n) const;
	void fall(Chest &chest, const godot::Dictionary &store, double dt);
	void ensure_items(Chest &chest);
	godot::Array key_items(int64_t id);
	godot::Array uc_items(Chest &chest, const ChestClient &client);
	godot::Array items_for(int64_t mark, const godot::Array &own) const;
	void send(int64_t id, const godot::Dictionary &delta);
	void assign_ids(Chest &chest);
	godot::Rect2 box_of(const Chest &chest) const;

	godot::String map;
	godot::String room_role;
	godot::Vector2 boss_feet = godot::Vector2(INFINITY, INFINITY);
	bool unlocked = false;
	godot::Dictionary chest_keys;
	std::vector<Chest> chests;
	int64_t next_n = 1;
	int64_t next_id = 1; // the room's NetCapture.Ids
	godot::Array sends;
	std::string failure;
};

} // namespace standalone
