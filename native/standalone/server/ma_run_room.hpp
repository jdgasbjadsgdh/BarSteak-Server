#pragma once

// The standalone server's rooms of lane MA's missions (2026-11-22): the
// rooms MaMission plays (native/src/ma_mission.h), hosted without Godot with
// the interface of lane W's RetailRunRoom (run_room.hpp) and lane MB's
// GodotRunRoom (godot_run_room.hpp), so the hub hosts any of them the same
// way.
//
// The rooms, as session.cpp routes them (map@role):
//   city_mid@entry    the Elite Vanquished Mid   (city.gd, CityMission)
//   city_boss@entry   the Elite Vanquished       (city.gd)
//   forest_mid@entry  the Elite Fire Forest Mid  (forest.gd, ForestMission)
//   forest_boss@entry the Elite Fire Forest      (forest.gd)
//   jungle_mid@entry  the Elite Strands Mid      (jungle_mid.gd)
//   jungle_boss@entry the Elite Strands          (jungle_boss.gd)
//   hulk_mid@entry    the Elite Graveyard Mid    (hulk_mid.gd)
//   evq_run@mid, evq_run@boss   the Elite Vanquished run's floor 5 and boss
//   vq_run@mid, vq_run@boss     the normal Vanquished run's (the city rooms
//                               with vq_run's normal-stats over r4's numbers)
//   egy_run@mid, gy_run@mid     the Graveyard runs' mid (hulk_mid's fight on
//                               the recipe's room; gy_run's mid-rules)
// The first seven are Eschaton's ready missions (WorldMissions: each map its
// own address, role "entry"); the last six are rooms of a run (address
// "<run>@<role>@<entry>"), whose other rooms lane W's RetailRunRoom hosts:
// open_in puts this room in the same RetailRun instance. rooms() lists them;
// hosts() answers for one.
//
// What it does, and the Godot code it follows (GodotRunRoom's mission path,
// with MaMission in place of the Underground Base's):
//   open           Room._build_world_room for a mission map: its world
//                  document (WorldData.load(map)), the adapter
//                  (WorldMissions.make_adapter(map, seed): MaMission.open
//                  with the tables its objects() loads), its objects,
//                  dynamic and spawn ids, WorldRoom.setup's partition
//                  (static terrain and fight objects), then WorldHost.begin
//                  (the fight objects in a RunObjects store).
//   create_world, publish   retail_game.gd _travel's CreateWorld and the
//                  50 ms publication (_objects, _cap_hp_objects) on this
//                  room's store, as GodotRunRoom carries them out.
//   frame          one physics frame: WorldHost._physics_process (the
//                  adapter's step with players_for_controller: each
//                  player's hurt box centre in mPixel, and the box), then
//                  the live objects' own step (RunObjects.step); an object it
//                  ends (lifetime, blocked) is reported to the mission as
//                  WorldObject.remove(reason, true) reports it.
//   damage, destroyed, interact   WorldHost.on_damage, on_native_destroy
//                  (the client ended it), on_interact.
// A Vanquished run's room is FullRun around the nested CityMission
// (full_run.gd: objects, dynamic_ids, spawn_id, begin, step, on_damage,
// on_native_destroy, on_interact, room_victory): the run's recipe for the room
// (WorldRunState.room: its world document, links, spawn marker), the city
// fight's own objects (seed: the recipe's source seed ^ the run's), the run's
// AI kernel told the room is active, the links' doors (_refresh_links,
// _check_boundaries: the walk-in doors' trips, _travel), the fight's fall
// marking the room defeated (its doors open, the boss's wins the run), the
// chest's view for lane IP's RunChests (chest_view: FullRun._maybe_chest's).
// MaMission's effects are WorldHost's calls on the store: create, destroy,
// set_props, move_to_mp / move_to, anim as WorldObject.play_anim; a sound
// is an effect (["sound", id, name], retail_game.gd's server_sound_sink), a
// shake too (["shake", magnitude, duration_ms]); world sounds and damage
// numbers stay with Godot's own clients (no retail sink), as in Godot. The
// boss guard sets the store's "refusing" meta (WorldObject.set_meta).
//
// Notes (take_notes), as RetailRunRoom's where it has them: {"kind":
// "travel", "player", "destination": "<run>@<role>@<entry>", "role",
// "entry", "link"} and {"kind": "leave", "player", "link"?} (a run room's
// trips); {"kind": "kill", "id", "reason", "props", "meta"} (a run room's
// client kill: FullRun._drop_for, the hub's RunKillDrops/MissionDrops roll);
// {"kind": "drop_supply", "map", "feet"} (WorldHost
// drop_supply: the hub's MissionDrops roll), {"kind": "victory", "exit_id",
// "chest_feet" (the adapter's, Vector2.INF when it has none), "fallen"
// ({id, props} of the last object the client ended, or null): what
// WorldHost._victory_chest reads}, {"kind": "leave", "player"} (the room's
// way out used: WorldHost.leave_mission).
//
// Held to Godot by tools/ma_run_room_check.py (tools/ma_run_room_dump): the
// store and every publication frame by frame against Godot's own room
// (tools/godot_mission_room_record.gd, lane MB's recorder), with a player at
// the spawn and the same hits on both sides.
//
// A Graveyard run's mid shares the run's Graveyard state with lane W's rooms
// (WorldRunState.activated, mid_defeated: its switches, the mid's fall) through
// RetailRun's accessors activate(colour), activated_colours(), mid_defeated(),
// set_mid_defeated() -- proposed to lane W; until RetailRun has them the room
// keeps that state to itself (ma_run_room.cpp shares_graveyard picks).
//
// Not here yet: the chests and the drops' pickups (the hub's: lane
// IP, from chest_view and the notes); the run room's visit count
// (WorldRunState.room(role).visits: RetailRun keeps it private); co-op hit
// points and the server's own hit credit (as GodotRunRoom).

#include <ma_mission.h>

#include "run_chests.hpp" // ChestRoomView
#include "run_room.hpp"   // RetailRun

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <memory>
#include <string>

namespace standalone {

// a Graveyard run's shared state while lane W's RetailRun has no accessors
// for it (ma_run_room.cpp: shares_graveyard): this room's own
struct MaGraveyardLocal {
	bool mid = false;
	godot::Dictionary colours;
};

class MaRunRoom {
public:
	// native/standalone/data/run_rooms.json (RetailRunRoom's data), read once
	static bool load_data(const godot::String &path, std::string *r_error);
	static bool data_loaded();
	// a room this class hosts (one of rooms())
	static bool hosts(const godot::String &map_id, const godot::String &role);
	// the rooms it hosts, as "map@role"
	static godot::PackedStringArray rooms();

	MaRunRoom();
	~MaRunRoom();
	MaRunRoom(const MaRunRoom &) = delete;
	MaRunRoom &operator=(const MaRunRoom &) = delete;

	// `seed`: a ready mission's world seed (Room.world_seed: the adapter's),
	// or a run's seed (a run room of a run of its own)
	bool open(const godot::String &map_id, int64_t seed, const godot::String &role, std::string *r_error);
	// a Vanquished room of the run instance `run` (RetailRunRoom::open_in's)
	bool open_in(const std::shared_ptr<RetailRun> &run, const godot::String &role, std::string *r_error);
	// players come back to the run room after it stood empty (FullRun.resumed)
	void resumed();
	const std::shared_ptr<RetailRun> &run_instance() const { return run; }
	bool is_run_room() const { return run != nullptr; }

	// Room._arrival_point (WorldRoom.spawn_point): a player's feet arriving
	godot::Vector2 spawn_feet(const godot::String &entry = "default") const;
	// the LoadPVid art set of the trip (Room.trip_art: the map's pvid)
	godot::String art_pvid() const;
	godot::Dictionary create_world(int64_t world_id, const godot::Vector2 &spawn, bool quick, int64_t population = 1);
	godot::Dictionary publish(int64_t population = 1);

	// one physics frame; `players`: player_row's rows
	void frame(const godot::Array &players, double dt = 1.0 / 60.0);
	// GodotRunRoom::player_row's row (its "box": PlayerHurt.box)
	static godot::Dictionary player_row(int64_t objid, const godot::String &name, const godot::Dictionary &state);

	void arrived(int64_t player_objid);
	void damage(int64_t id, int64_t dealt, int64_t player_objid);
	void destroyed(int64_t id, int64_t reason);
	void interact(int64_t id, int64_t player_objid);

	// FullRun.exit_id: the run room's way out of the run, -2 for none (a
	// ready mission's: its adapter's)
	int64_t exit_id() const;
	// what full_run.gd _maybe_chest reads of a run room, for RunChests
	ChestRoomView chest_view() const;

	godot::Array take_effects();
	godot::Array take_commands();
	godot::Array take_notes();
	godot::Dictionary take_removed_reasons();

	// retail_game.gd's room record for this room (shared, not a copy)
	godot::Dictionary record() { return retail_record; }
	const godot::Dictionary &store() const { return objects_store; }
	godot::String map_id() const { return map; }
	godot::String role() const { return room_role; }
	godot::String phase() const;
	bool initialized() const { return is_initialized; }
	bool failed() const { return has_failed; }
	const std::string &error() const { return failure; }
	int64_t publications() const;
	int64_t script_fallbacks() const { return 0; }
	// the mission (MaMission), for tools
	MaMission *mission() const { return adapter.ptr(); }

private:
	// MaMission's effects, as WorldHost carries the calls out on the store
	void apply(const godot::Array &effects_in, int64_t player_objid = 0);
	void report_step(const godot::Array &order, const godot::Dictionary &before, const godot::Dictionary &ended);
	bool open_mission(std::string *r_error);
	bool open_graveyard_mid();
	bool fail(const std::string &why, std::string *r_error);
	// FullRun's link machinery (as RetailRunRoom carries it out)
	bool allows(const godot::Dictionary &link);
	void refresh_links();
	void check_boundaries(const godot::Array &players);
	void travel(const godot::Dictionary &link, int64_t player_objid);
	// FullRun.room_victory for the nested city fight: true when the room's
	// WorldHost declares its victory
	bool room_victory();
	godot::Dictionary objects_rows(int64_t population);
	void object_rows(godot::Dictionary &out, const godot::Dictionary &pools, bool solo);

	godot::String map;
	godot::String room_role;
	int64_t room_seed = 0;
	godot::Ref<MaMission> adapter;
	godot::Dictionary world;
	godot::Array room_objects, fight_objects;
	godot::Dictionary dynamic_ids;
	godot::Dictionary objects_store;
	godot::Dictionary spawn_props;
	godot::Dictionary fallen; // {id, props}: WorldHost.last_native_destroyed
	// a run room's
	std::shared_ptr<RetailRun> run;
	godot::Dictionary room_recipe;
	godot::String cursor_role, cursor_entry;
	godot::Dictionary link_values, link_objects, armed;
	bool mid_defeated = false, won_rearmed = false;
	MaGraveyardLocal graveyard_local;
	bool is_initialized = false, has_failed = false, won = false;
	godot::Array effects, commands, notes;
	godot::Dictionary retail_record;
	godot::Rect2 map_rect;
	std::string failure;
};

} // namespace standalone
