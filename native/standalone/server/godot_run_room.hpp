#pragma once

// The standalone server's Godot-driven run rooms (lane MB, 2026-11-22): the
// Elite and normal Fungus Cave runs' rooms (efc_run, fc_run), which no kernel
// plays -- in Godot, FullRun builds them from the run's own data and
// full_run_efc.gd's machines (cave_fsm.gd) are their server. Here the same
// rooms, built and played without Godot, with the interface of lane W's
// RetailRunRoom (run_room.hpp), so the hub hosts either the same way.
//
// What it does, and the Godot code it follows:
//   open           WorldRunState for the run (the manifest's compiled or
//                  basket plan, RunRules.compiled_plan; the Elite run's
//                  secret door floor, SecretRooms.efc_door/efc_rooms; the
//                  room's recipe: EfcFloor.build for the Elite run's built
//                  floors, else the recorded room, WorldData.ints), then
//                  Room._build_world_room (FullRun's world document, objects
//                  and dynamic ids, WorldRoom.setup's partition: static
//                  terrain and fight objects), the fight objects in a
//                  RunObjects store (WorldHost.begin), and FullRun.begin:
//                  walk-in doors, the room's machines (full_run_efc.gd
//                  populate: cavefsm::StoreRoom, mb_cave_fsm_store.h),
//                  _refresh_links.
//   create_world, publish   as RetailRunRoom's (retail_game.gd _travel's
//                  CreateWorld; _objects and _cap_hp_objects), on this
//                  room's store.
//   frame          one physics frame (60 Hz): FullRun.step for a Godot run
//                  (no kernel: full_run_efc.gd step with the players' hurt
//                  boxes, _check_boundaries), then the live objects' own
//                  step (RunObjects.step); an object that step ends (its
//                  lifetime, or blocked by terrain) is reported to the
//                  machines as WorldObject.remove(reason, true) reports it
//                  (FullRun.on_native_destroy: a droplet stopped on terrain
//                  leaves a small slime).
//   damage, destroyed, interact   a client's hit (FullRun.on_damage: the
//                  machine's damaged), an object its client ended
//                  (on_native_destroy: the machine's end, then the drop
//                  roll, here a "drop" note), a use (the room's links).
//
// Also the standalone missions Godot plays (role "entry"): the Underground
// Base's (dumb_wave, dumb_normal_wave, dumb_mid, dumb_boss: mb_dumb_missions,
// dumbroom), the Fungus Cave boss (cave_boss, and the runs' boss rooms
// efc_run@boss / fc_run@boss nested as FullRun nests it: mb_cave_mission),
// the Elite Frozen Blight's mid and boss (ice_mid, ice_boss) and the Star
// Cathedral's Bonesaw and Patriarch (sc_bonesaw, sc_patriarch) and the
// Elite Temple of the Lost's mid and boss (lab_mid, lab_hard) on
// mbmission::Adapter (mb_ice_missions, mb_sc_missions, mb_lab_missions,
// mb_lab_hard_mission).
//
// Notes (take_notes): {"kind": "travel", "link", "player"}, {"kind":
// "leave"}, and {"kind": "drop", "id", "reason", "vid", "pos", "size",
// "no_drop", "props"} where full_run_efc.gd _lost rolls a kill's drop (its
// own RNG and MissionDrops/KillDrops: the hub's, as the pickups it makes are
// retail_game.gd's captured nodes); the missions' {"kind": "victory"} (with
// "chest_feet", client px, where the adapter names its chest's spot:
// sc_patriarch), {"kind": "chest_due", "role"} (a run's boss room),
// {"kind": "drop_supply", "map", "feet"} (a victory a client's kill brings
// on also carries "fallen_feet", the boss's fall: WorldHost._victory_chest's
// last_native_destroyed), {"kind": "say", "speaker",
// "text"} (MissionAdapter.say_npc) and {"kind": "pass_for", "id",
// "players"} (WorldObject.pass_for: retail_game _personal_pass sends the
// listed players, by their keys, TERRAINTYPE 0 on that object alone).
//
// Not here yet: the drops' pickups and chests, a secret room's pile
// (SecretPile: a {"kind": "secret_pile"} note), co-op hit points and the
// server's own hit credit (as RetailRunRoom).
//
// Held to Godot by tools/godot_run_room_check.py (run_room_check.py's checks
// with tools/godot_run_room_dump): the CreateWorld against the Godot hub's on
// a /map trip, and the store and every publication frame by frame against
// Godot's own room (tools/godot_run_room_record.gd).

#include <mb_cave_fsm_store.h>
#include <mb_cave_mission.h>
#include <mb_dumb_missions.h>
#include <mb_ice_missions.h>
#include <mb_lab_hard_mission.h>
#include <mb_lab_missions.h>
#include <mb_sc_missions.h>

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <memory>
#include <string>

namespace standalone {

class GodotRunRoom {
public:
	// native/standalone/data/run_rooms.json (RetailRunRoom's data), read once
	static bool load_data(const godot::String &path, std::string *r_error);
	static bool data_loaded();
	// a room this class hosts: a Fungus Cave run's room (its boss's too:
	// CaveBossMission nested in FullRun), the Fungus Cave boss mission
	// (cave_boss), an Underground Base mission's (dumb_wave,
	// dumb_normal_wave, dumb_mid, dumb_boss) or an Elite Frozen Blight
	// mission's (ice_mid, ice_boss); a mission's role is "entry"
	static bool hosts(const godot::String &map_id, const godot::String &role);

	GodotRunRoom();
	~GodotRunRoom();
	GodotRunRoom(const GodotRunRoom &) = delete;
	GodotRunRoom &operator=(const GodotRunRoom &) = delete;

	bool open(const godot::String &map_id, int64_t seed, const godot::String &role, std::string *r_error);

	godot::Vector2 spawn_feet(const godot::String &entry = "default") const;
	godot::String art_pvid() const;
	godot::Dictionary create_world(int64_t world_id, const godot::Vector2 &spawn, bool quick, int64_t population = 1);
	// one 50 ms publication's objects; `now_ms`: the server's clock for
	// _refused (-1: the room's own, its frames' time)
	godot::Dictionary publish(int64_t population = 1, int64_t now_ms = -1);

	// one physics frame; `players`: player_row's rows (their "box": the hurt
	// box the machines see, PlayerHurt.box)
	void frame(const godot::Array &players, double dt = 1.0 / 60.0);
	static godot::Dictionary player_row(int64_t objid, const godot::String &name, const godot::Dictionary &state);

	void arrived(int64_t player_objid);
	void damage(int64_t id, int64_t dealt, int64_t player_objid);
	void destroyed(int64_t id, int64_t reason);
	void interact(int64_t id, int64_t player_objid);

	godot::Array take_effects();
	godot::Array take_commands();
	godot::Array take_notes();
	godot::Dictionary take_removed_reasons();

	const godot::Dictionary &store() const { return objects_store; }
	// retail_game.gd's room record for this room, shared (not a copy), as
	// RetailRunRoom::record: "key", "data", "objects" (the last
	// publication's rows, CreateWorld's included), "spawn", "pub_seq" and
	// _objects' bookkeeping, for the play loop to credit hits on in place
	// (own_credit; credited_at is store meta, on publish()'s clock: _refused
	// gives the encounter's hit points back REFUSED_MS after)
	godot::Dictionary record() { return retail_record; }
	// the room's clock: its frames' time, ms
	int64_t clock() const;
	const godot::Dictionary &recipe() const { return room_recipe; }
	const godot::Dictionary &descriptor() const { return manifest; }
	godot::String map_id() const { return map; }
	godot::String role() const { return room_role; }
	godot::String phase() const { return room_phase; }
	bool initialized() const { return is_initialized; }
	bool failed() const { return has_failed; }
	const std::string &error() const { return failure; }
	int64_t publications() const;
	int64_t script_fallbacks() const { return 0; }
	// the room's machines (cavefsm::Room), for tools
	const cavefsm::Room &machines() const { return cave->room; }

private:
	bool open_mission(std::string *r_error);
	bool open_cave_mission(std::string *r_error);
	bool open_adapter_mission(std::string *r_error);
	void drain_adapter();
	void destroyed_now(int64_t id, int64_t reason);
	godot::Dictionary boss_players(const godot::Array &players, bool with_names = false, bool with_boxes = false) const;
	void drain_boss();
	void boss_triggers(const godot::Array &players);
	void drain_mission();
	void report_step(const godot::Array &order, const godot::Dictionary &ended);
	void refresh_links();
	void check_boundaries(const godot::Array &players);
	bool allows(const godot::Dictionary &link);
	void drain_cave();
	godot::Dictionary objects_rows(int64_t population, int64_t now_ms);
	void object_rows(godot::Dictionary &out, const godot::Dictionary &pools, bool solo, int64_t now_ms);

	godot::String map;
	godot::String room_role;
	int64_t run_seed = 0;
	godot::Dictionary manifest, run_plan, room_recipe, world;
	godot::Array room_objects, fight_objects;
	godot::Dictionary dynamic_ids;
	godot::Dictionary objects_store;
	godot::Dictionary link_values, link_objects;
	godot::Dictionary progress, activated, defeated, rooms;
	godot::Array roles;
	godot::String room_phase = "exploring";
	bool is_initialized = false, has_failed = false, won_rearmed = false;
	godot::Dictionary armed;
	godot::Array effects, commands, notes;
	bool victory_noted = false; // take_notes: one victory a room
	godot::Dictionary retail_record;
	double clock_ms = 0.0;
	godot::Rect2 map_rect;
	std::string failure;
	std::unique_ptr<cavefsm::StoreRoom> cave;
	// an Underground Base mission (MissionAdapter on WorldHost: the store)
	std::unique_ptr<dumbmission::Mission> mission;
	std::unique_ptr<dumbmission::StoreHost> mission_host;
	godot::Dictionary spawn_props;
	// the Fungus Cave boss (CaveBossMission): the mission, or nested in a
	// run's boss room (boss_run)
	std::unique_ptr<cavemission::Boss> boss;
	std::unique_ptr<cavemission::StoreHost> boss_host;
	bool boss_run = false, chest_offered = false;
	// a MissionAdapter mission (ice_mid, ice_boss: mbmission::Adapter)
	std::unique_ptr<mbmission::Adapter> adapter;
	std::unique_ptr<cavemission::StoreHost> adapter_host;
};

} // namespace standalone
