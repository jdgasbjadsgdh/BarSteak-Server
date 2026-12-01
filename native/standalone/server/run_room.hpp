#pragma once

// The standalone server's run room (lane W, 2026-11-22): one room of a
// kernel-driven full run, as the retail game hosts it -- generated, played
// and published without Godot.
//
// What it does, and the Godot code it follows:
//   open           the room's recipe from the generation kernel
//                  (GeneratedRun.for_run: init_generation, generate_room;
//                  WorldRunState.room, its Fire Forest midboss door), the
//                  room as Room._build_world_room builds it (FullRun's world
//                  document, objects and dynamic ids, WorldRoom.setup's
//                  partition: static terrain and fight objects), the fight
//                  objects in a RunObjects store (WorldHost.begin), then
//                  FullRun.begin: walk-in doors, the AI kernel's init and
//                  activate (NativeRunBridge), _refresh_links.
//   create_world   the CreateWorld document a player travelling in gets
//                  (retail_game.gd _travel): every published row (_objects
//                  with _fresh_rows: static terrain sparse, live objects with
//                  the client's defaults, the beacon 1999997), _cap_hp_objects,
//                  the spawn marker 1999999 and _world_props (the room's own
//                  props, decoration, invultime, safe).
//   frame          one physics frame (60 Hz): FullRun.step (_poll's replies:
//                  the first snapshot, events, the reply's bookkeeping,
//                  _refresh_links, the win; then the step command as
//                  NativeRunBridge sends it; the walk-in doors a player came
//                  into: a "travel" note), then the live objects' own step
//                  (RunObjects.step: lifetimes, motion laws, clips, blocked
//                  projectiles).
//   publish        one 50 ms publication's objects (retail_game.gd _objects
//                  and _cap_hp_objects): what the hub's publish_hub diffs.
//   player_row     a player's row for the kernel from its client's state
//                  report (retail_player.gd update_native, full_run.gd
//                  _players).
//   damage, destroyed, interact   a client's hit, an object its client ended,
//                  a use: the kernel's feedback and interactions
//                  (FullRun.on_damage, on_native_destroy, _on_interact_script).
//   take_messages, sound_update   what the retail server sends for the
//                  room's effects (shakes, flashes, titles, notices, NPC
//                  lines at once; sounds after each publication).
//   take_notes     trips (into another room of the run, out of it, into
//                  another mission; the Cathedral's warp to its boss: a trip
//                  with "warp"), the win, a boss's fall, a secret room's pile
//                  ({"kind": "secret_pile", "at", "contents"}: SecretPile's
//                  spot and rolled chest contents, for the hub's chest
//                  code: retail_game.gd _offer_chest sends one CreateLoot
//                  per player once the chest lands), a player the kernel
//                  moved ({"kind": "teleport", "player", "point"}: the retail
//                  server sends nothing for it unless BARSTEAK_NATIVE_TELEPORT=1).
//   kernel commands  sc_boss_warp (FullRun._warp_to_boss), patriarch_platform
//                  (the trapdoor's terraintype, and retail_game.gd
//                  _personal_pass: the player it calls alone is sent
//                  terraintype 0, a {"scope": "player"} message), teleport.
//   the Underground Base telepads   each publication of an eub/ub room runs
//                  retail_game.gd _telepad_presentation (TelepadFx): lit
//                  pads in its rows, a use's teleportfx creates and their
//                  ends as room messages.
// A run instance's rooms share a RetailRun (open_in): its kernels and state.
//
// For a trip, build the CreateWorld when the player travels (open_in, then
// create_world at once) and send it when the client has loaded the art, as
// retail_game.gd _travel and StarBreakServer.enter_world do: its rows are the
// room as it stood then, and the publications that follow carry what changed
// since (MEASURED, eff_run entry, Godot: the exit portal row 3 goes out with
// interact 1, and the fifth Delta sets it to 255 once the first reply is in).
//
// Replies reach the store as RunDriver's ops (native/src/mb_run_driver.h:
// snapshot_ops, event_ops), carried out on a RunObjects store
// (native/src/run_objects.h) as FullRun._apply_ops carries them out on a
// WorldHost. A reply RunDriver leaves to the script goes through RunObjects'
// own appliers (apply_snapshot = ServerGlue.reconcile_run_snapshot,
// apply_events = dispatch_run_events).
//
// Held to Godot by tools/run_room_check.py (tools/run_room_dump): the
// CreateWorld against the Godot hub's on a /map trip, and the store and every
// publication frame by frame against Godot's own room and retail_game.gd's
// _objects (tools/godot_run_room_record.gd).
//
// Threads: open and frame make kernel requests (FullRunKernel::request_json),
// which take fullrun::kernel_mutex() themselves: never call them holding it.
// The rest touches only this room's own Dictionaries.
//
// Not here yet (each is the retail game's, on the hub's side or a later
// step): co-op hit points (_coop_*), the server's own hit credit
// (_credit_hit: own_credit, credited_at), hidden-HP mode, carrying out the
// trips and sending the chests (the notes say what), the boss chest
// (MissionChest.drop at the win: the boss_fall note gives where), the
// Godot-driven runs (efc_run, fc_run: GodotRunRoom; the Graveyard runs; the
// Fungus Cave and Vanquished mid/boss fights).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "run_chests.hpp" // ChestRoomView

#include <functional>
#include <memory>
#include <set>
#include <map>
#include <string>

class FullRunKernel;

namespace egymob {
class Room;
class RoomHost;
class Shot;
class MiniHost;
} // namespace egymob

namespace standalone {

class RetailRunRoom;
constexpr int64_t EGY_SHOT_IDS = 900000000;
godot::Dictionary egy_bullet_info(const ::egymob::Shot &shot);
godot::Array egy_shield_shots(const ::egymob::Room &fight);
void egy_shield(::egymob::Room &fight, const godot::Array &actions);

// One run instance: what a WorldRunCache holds for its rooms (its
// WorldRunState and the run's AI bridge). The rooms of an instance share its
// generation kernel, its AI kernel (launched by the first room, with that
// room's role, as WorldRunCache.reference_bridge does; each room activates
// its own role, and replies go to the room their role names) and its state:
// the defeated rooms, each room's flags, the Cathedral's progress
// (retail_room.gd full_run_cache; each room keeps its own cursor).
class RetailRun {
public:
	static std::shared_ptr<RetailRun> open(const godot::String &map_id, int64_t seed, std::string *r_error);

	godot::String map_id() const { return map; }
	int64_t seed() const { return run_seed; }
	const godot::Array &roles() const { return role_list; }
	const godot::Dictionary &descriptor() const { return run_descriptor; }
	// WorldRunState.room(role): {recipe, flags, visits}, the recipe generated
	// once ({} and r_error for a room the run has not)
	godot::Dictionary room(const godot::String &role, std::string *r_error);
	// WorldRunState.allows / destination_spawn / move / address; `current`,
	// `entry`: the asking room's cursor (its own WorldRunState's)
	bool allows(const godot::Dictionary &link, const godot::String &role, const godot::String &current);
	godot::Vector2 destination_spawn(const godot::String &role, const godot::String &entry);
	godot::Dictionary move(const godot::Dictionary &link, const godot::String &from_role, godot::String &current, godot::String &entry);
	godot::String address(const godot::String &role, const godot::String &entry) const;
	bool completed() const;
	// WorldRunState.activate (a Graveyard switch): true when it changed
	bool activate(const godot::String &colour);
	// the Graveyard's state, shared by the run's rooms (lane MA's mid among
	// them): the switches' colours, the mid beaten (its fall sets it), the
	// boss gate (WorldRunState.boss_open: every colour on)
	const godot::Dictionary &activated_colours() const { return activated; }
	bool mid_defeated() const { return bool(progress.get("mid_defeated", false)); }
	void set_mid_defeated() { progress["mid_defeated"] = true; }
	bool boss_open() const;
	bool mark_defeated(const godot::String &role);
	// WorldRunState.unlock: true the first time `key` is asked of the room
	bool unlock(const godot::String &key, const godot::String &role);
	const godot::Dictionary &defeated_roles() const { return defeated; }
	// the AI kernel, answered at once; the replies each room polls
	void send(const godot::Dictionary &command, const godot::String &role);
	godot::Array poll(const godot::String &role);
	void restart_room(const godot::String &role);

private:
	friend class RetailRunRoom;
	RetailRun() = default;
	void route(const godot::Dictionary &reply, const godot::String &role);

	godot::String map;
	int64_t run_seed = 0;
	bool cathedral = false, forest = false;
	godot::Ref<FullRunKernel> generation, kernel;
	std::map<std::string, godot::Ref<FullRunKernel>> restarted_kernels;
	godot::Dictionary run_descriptor, run_plan;
	godot::Array role_list;
	godot::Dictionary progress, activated, defeated, rooms;
	godot::Dictionary pending; // role -> [reply]
};

class RetailRunRoom {
public:
	// native/standalone/data/run_rooms.json (tools/godot_export_run_rooms.gd),
	// read once for every room
	static bool load_data(const godot::String &path, std::string *r_error);
	static bool data_loaded();
	// a run room this class hosts: a generated run the kernel plays (not a
	// Godot-built run, not the Graveyard, not a mid/boss fight Godot plays)
	static bool hosts(const godot::String &map_id, const godot::String &role);

	RetailRunRoom();
	~RetailRunRoom();
	RetailRunRoom(const RetailRunRoom &) = delete;
	RetailRunRoom &operator=(const RetailRunRoom &) = delete;

	// `map_id`: the run (e.g. "eff_run"), `seed`: the run's seed
	// (retail_game.gd _seed_of), `role`: the room ("entry", "mid", ...): a
	// room of a run of its own
	bool open(const godot::String &map_id, int64_t seed, const godot::String &role, std::string *r_error);
	// a room of the run instance `run` (retail_game.gd ensure_room with the
	// instance's WorldRunCache: run_caches[_run_cache_key]); the run's first
	// room launches its AI kernel
	bool open_in(const std::shared_ptr<RetailRun> &run, const godot::String &role, std::string *r_error);
	// players come back to the room after it stood empty (FullRun.resumed:
	// its doors re-armed, activate again)
	void resumed();
	const std::shared_ptr<RetailRun> &run_instance() const { return run; }

	// WorldRunState.destination_spawn: a player's feet arriving by `entry`
	// (Vector2(INF, INF) when the recipe has none)
	godot::Vector2 spawn_feet(const godot::String &entry = "default") const;
	// the LoadPVid art set of the trip (retail_game.gd _travel: the run's map
	// pvid, "scboss" for that decoration, a zone's "-s" pack for a secret room)
	godot::String art_pvid() const;
	// the CreateWorld document for client `world_id` arriving with its feet
	// at `spawn` (px); `quick`: a /quick player (invultime 0); `population`:
	// the players in the room with it
	godot::Dictionary create_world(int64_t world_id, const godot::Vector2 &spawn, bool quick, int64_t population = 1);
	// one 50 ms publication's objects ({objid: props}); `population`: the
	// players in the room (retail_game.gd _population); `now_ms`: the
	// server's clock (Time.get_ticks_msec; -1: the room's own, its frames'
	// time), for the Underground Base telepads' flashes. A publication can
	// queue messages (the telepads'): send take_messages() before it.
	godot::Dictionary publish(int64_t population = 1, int64_t now_ms = -1);

	// one physics frame; `players`: the room's targetable players' rows
	// (player_row), in the order the room lists them
	void frame(const godot::Array &players, double dt = 1.0 / 60.0);
	static godot::Dictionary player_row(int64_t objid, const godot::String &name, const godot::Dictionary &state);
	// a Graveyard room's hurtboxes as the play loop's receivers: call right
	// after RetailPlay::store_receivers(room.record(), room.store()), which
	// rebuilds record["receivers"] from the store (each a world-object view
	// of kind "godot": PlayRules credits it and its "damage" action comes
	// to damage(), the Godot receiver's take_damage)
	void egy_receivers();
	// retail_game.gd's kill latency for a player (s: (rtt + client buffer +
	// 75) / 1000), given to a Graveyard mob it hits (a mech's death delay)
	void set_kill_latency(int64_t player_objid, double seconds);
	// retail_game.gd _hidden_begin's mode for this room (the hub's): every
	// player located here runs a module that keeps rows below 0 (report 136
	// "negative-rows=1"); its hidden-HP bosses then go out at the placeholder
	void set_hidden_mode(bool on) { hidden_wanted = on; }
	// a Graveyard room's fight (lane W G4; null elsewhere). The players'
	// rows may also carry "feet" (Vector2), "airborne", "targetable" and
	// "view_s" (retail_game.gd's net_view_s): what EgyFight reads of a player.
	::egymob::Room *egy_room() const { return egy.get(); }
	// egy_tables.json beside run_rooms.json (load_data loads it): the
	// Graveyard runs are hosted when it loaded
	static bool graveyard_ready();
	// tools: a Graveyard room's mobs seeded (EgyFight.initial_seed; -1: live, randomized)
	static int64_t egy_seed;
	// the server's world ticks a second (Options.world_hz): a Cathedral
	// room's 50 ms kernel steps spread over the ticks (FullRun._phase_wait,
	// Engine.physics_ticks_per_second)
	static int64_t ticks_per_second;

	// a player (back) in the room: the walk-in doors it stands in must see it
	// leave first (FullRun.player_arrived)
	void arrived(int64_t player_objid);
	void damage(int64_t id, int64_t dealt, int64_t player_objid);
	// the notes link `link_id` would give `player_objid` now (FullRun._travel),
	// the room's cursor left as it was (tools: each link's trip)
	godot::Array trip_of(int64_t link_id, int64_t player_objid);
	// FullRun.exit_id: the room's own way out of the run, -2 for none (a won
	// room then gets an Eschaton portal: the victory note's portal_feet)
	int64_t exit_id() const;
	// what full_run.gd _maybe_chest reads of the room, for RunChests
	// (run_chests.hpp): FullRun._status (the last reply's), whether the run
	// has this room defeated (state.defeated.has(role)), _early_win (the
	// Underground Base boss's death) and Room.map_bounds (WorldRoom
	// player_bounds); player_feet stays INF (WorldHost.room_player_feet: the
	// hub's)
	ChestRoomView chest_view() const;
	void destroyed(int64_t id, int64_t reason);
	void vine_chest(int64_t id, const godot::Dictionary &props);
	std::set<int64_t> vine_chests; // the vines that left their chest (once each)
	void interact(int64_t id, int64_t player_objid);

	// since the last call: the replies' effects (RunDriver's ops that change
	// no object: ["sound", id, name], ["shake", magnitude, duration],
	// ["flash", start, hold, end, color], ["title", text, x, y],
	// ["announce", text], ["say", speaker, text], ["damage", id, value]; a
	// reply RunDriver leaves to the script gives its raw events), the
	// kernel's commands, and the room's own notes
	// ({"kind": "victory", "exit_id", "portal_feet"?: where Room's
	// WorldExitPortal stands when exit_id < 0}; {"kind": "travel", "player", "destination":
	// "<run>@<role>@<entry>", "role", "entry", "link"} into another room of
	// the run (WorldRunState.move moved this room's cursor), or "destination":
	// another mission with "mission": true; {"kind": "leave", "player"} out of
	// the run; {"kind": "boss_fall", "id", "props"})
	godot::Array take_effects();
	// since the last call, in order: what the retail server sends for the
	// effects at once ({"scope": "player", "player": objid, "delta"}: one
	// player's own, the Patriarch's trapdoor) -- {"scope": "room" | "run", "delta": {"worldupdate":
	// {"worldid": 1, "generalupdates": [{screenshake | screenflash |
	// worldtitle}]}}} or {"scope", "chat": {username?, message, chattype}}
	// (a notice: CHAT_ZONEANNOUNCE 5 to every player of the run instance; an
	// NPC line: CHAT_ENEMY 2 to the room's)
	godot::Array take_messages();
	// after each publication (retail_game.gd _flush_host_sounds): the room's
	// sounds since the last, as one Delta for its players, {} for none;
	// `objects` is that publication's
	godot::Dictionary sound_update(const godot::Dictionary &objects);
	godot::Array take_commands();
	godot::Array take_notes();
	// the Destroy reasons of the objects gone since the last call (WorldHost
	// removed_reasons, read and cleared by retail_game.gd _destroy_reasons)
	godot::Dictionary take_removed_reasons();

	const godot::Dictionary &store() const { return objects_store; }
	// the room's frames' clock (ms): publish()'s default now_ms
	int64_t clock() const;
	// retail_game.gd's room record for this room, shared (not a copy): what
	// _objects and its helpers keep between publications -- "key", "data"
	// (the world document as built), "objects" (the last publication's rows,
	// CreateWorld's included), "spawn", "pub_seq", "static_rows",
	// "first_seq" / "value_seq", "gate_at", "damage_pools" /
	// "receiver_pools_prev", "ungated", "floors", "gate_revision",
	// "refusing", "refusal_end", "rearm", "own_credit", "client_laws",
	// "hidden_mode", "personal_pass", "host_sounds", the telepads' -- for the
	// play loop to credit hits on in place (own_credit; credited_at is store
	// meta, on publish()'s clock: _refused gives the encounter's hit points
	// back REFUSED_MS after). Not kept here: receivers, targets (the play
	// loop's).
	godot::Dictionary record() { return retail_record; }
	const godot::Dictionary &recipe() const { return room_recipe; }
	const godot::Dictionary &descriptor() const { return run->descriptor(); }
	godot::String map_id() const { return map; }
	godot::String role() const { return room_role; }
	godot::String phase() const { return room_phase; }
	bool initialized() const { return is_initialized; }
	bool failed() const { return has_failed; }
	bool sc_boss_fight() const;
	const godot::Dictionary &runtime_status() const { return status; }
	void admin_skip(const godot::String &target);
	const std::string &error() const { return failure; }
	int64_t publications() const;
	// the snapshots and event lists RunDriver left to the script's appliers
	int64_t script_fallbacks() const { return script_replies; }

private:
	void send(const godot::Dictionary &command);
	void travel(const godot::Dictionary &link, int64_t player_objid);
	void message(const godot::Array &op);
	void command(const godot::Dictionary &asked);
	void personal_pass(int64_t oid, const godot::Array &listed);
	void secret_pile();
	void telepads(godot::Dictionary out, int64_t now);
	void poll();
	godot::Dictionary existing() const;
	void apply_ops(const godot::Array &ops, bool through_host);
	void reply_done(const godot::Dictionary &reply);
	void refresh_links();
	void check_boundaries(const godot::Array &players);
	void mark_telepads();
	bool allows(const godot::Dictionary &link);
	godot::Dictionary objects_rows(bool fresh, int64_t population, int64_t now_ms);
	void object_rows(godot::Dictionary &out, const godot::Dictionary &pools, bool solo, int64_t now_ms);

	godot::String map;
	godot::String room_role;
	godot::String cursor_role, cursor_entry; // its WorldRunState's current / entry
	int64_t run_seed = 0;
	bool cathedral = false, forest = false;
	std::shared_ptr<RetailRun> run;
	godot::Dictionary room_recipe, world;
	godot::Array room_objects, fight_objects;
	godot::Dictionary dynamic_ids;      // WorldRoom.dynamic_ids
	godot::Dictionary static_ids;       // FullRun._static_id's answers
	godot::Dictionary objects_store;    // RunObjects
	godot::Dictionary local_ids;        // the Graveyard's: its local enemies' ids (FullRun._local_split)
	// lane W G4: a Graveyard room's fight (full_run_egy.gd, egymob::Room),
	// stepped after the room's objects each frame; its terrain bodies are
	// the store's terrain objects (egy_terrain: the ids synced)
	bool graveyard = false;
	std::unique_ptr<::egymob::Room> egy;
	std::unique_ptr<::egymob::RoomHost> egy_host;
	// the minis' host (lane MB's egymini::EgyMinisHost where that header is in the tree)
	std::unique_ptr<::egymob::MiniHost> egy_minis;
	std::vector<int64_t> egy_terrain;
	bool egy_ticks = false; // the art clocks tick from the second frame on
	bool egy_arriving = false; // create_world's publication: the arriving player's feet
	godot::Vector2 egy_arrival;
	double egy_tick_dt = 1.0 / 60.0;
	void egy_begin(const godot::Dictionary &parts);
	void egy_frame(const godot::Array &players, double dt);
	// G5: the fight's rows in a publication (retail_game.gd's capture walk
	// over FullRunEgy), its record small ids (NetCapture.Ids) by node key
	std::map<std::string, int64_t> egy_small;
	std::set<std::string> egy_seen;
	int64_t egy_next = 1;
	std::map<int64_t, godot::Variant> egy_hurtbox_vid; // receiver key -> HURTBOX_VID meta
	std::map<int64_t, bool> egy_rotates; // art key -> net_rotates meta
	int64_t egy_of(const std::string &key);
	godot::Dictionary egy_views; // hurtbox oid -> its receiver view (the last walk's)
	std::map<int64_t, double> egy_kill_latency;
	int64_t egy_frames = 0; // Engine.get_process_frames for the fight's hit receivers
	// a client's hit on a hurtbox of the fight (kill_latency < 0: unchanged)
	bool egy_hit(int64_t oid, int64_t fresh, double kill_latency);
	void egy_rows(godot::Dictionary &out);
	godot::Dictionary route_fixtures;   // the Cathedral's (configure)
	godot::Dictionary link_values, link_objects;
	godot::Dictionary status, refusing_ids;
	godot::String room_phase = "exploring";
	bool is_initialized = false, has_failed = false, early_win = false, victory_announced = false, won_rearmed = false;
	godot::Dictionary armed; // "<link>:<player objid>": out of that door since
	bool boss_warp_pending = false;
	godot::Array last_players; // the frame's player rows
	double clock_ms = 0.0;
	double waiting_time = 0.0, step_interval = 0.0;
	int64_t script_replies = 0;
	godot::Array feedback, interactions;
	godot::Array effects, commands, notes, messages;
	godot::Dictionary retail_record; // retail_game.gd's room record
	bool hidden_wanted = false;      // set_hidden_mode
	godot::Rect2 map_rect;
	std::string failure;
};

} // namespace standalone
