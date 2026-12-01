#pragma once

// The front door of the standalone server: the original client's transport
// through the handshake, reusing native/src/starbreak_protocol.cpp
// (framing, RC4, the reference protobuf codec) compiled against the compat
// layer. Mirrors StarBreakServer::accept_clients and the CONNECT phase of
// StarBreakServer::message (native/src/starbreak_server.cpp): Hello ->
// Connect -> cipher -> Joined + character/item catalogue.
//
// After that, for --map=eff_run, the native EFF endpoint (StarBreakServer
// without external worlds, game/server/starbreak_server.gd): LoadPVid ->
// (22) CreateWorld from the kernel's room snapshot -> (11) the player ->
// the room stepped at 60 Hz, its Deltas sent to every playing client
// (prepare_room, send_world, send_player, step_room, broadcast_wire there).
// tools/world_check.py compares the two servers' streams.

#include <idle_kick.h>
#include "event_loop.hpp"

#include "godot_run_room.hpp"
#include "home_room.hpp"
#include "hive_room.hpp"
#include "sc_fight_room.hpp"
#include "egy_boss_room.hpp"
#include "ma_run_room.hpp"
#include "hub_shops.hpp"
#include "hub_commands.hpp"
#include "ip_limit.hpp"
#include "retail_play.hpp"
#include "run_chests.hpp"
#include "run_loot.hpp"
#include "room_pool.hpp"
#include "room_offers.hpp"
#include "run_room.hpp"
#include <eschaton_walkers.h>
#include <gate_rotation.h>
#include <starbreak_protocol.h>
#include <zombie_interest.h>

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace fullrun {
class Run;
class Worker;
} // namespace fullrun

namespace bs::server {

struct Options {
	int port = 7777;
	std::string bind = "*";
	int64_t max_clients = 20;
	std::string map = "eschaton";
	double duration = 0; // seconds; 0 = run until stopped
	// the world tick (--world-hz, its old spelling --tick-hz; BARSTEAK_WORLD_HZ):
	// every room steps once a tick by 1/world_hz s. 20 Hz is live StarBreak's
	// world frame (MEASURED, research/docs/NET_SMOOTHNESS.md: dt 50-55 ms, ~19.6
	// frames/s; USER-REQUESTED 2026-11-29: "let's do it the same way as real
	// starbreak"), the Godot server's since 2026-11-18 (retail_game.gd
	// WORLD_HZ_20_MISSIONS, research/docs/WORLD_HZ_20.md). 60: the rate before.
	int world_hz = 20;
	int64_t seed = 12345; // the native room's (StarBreakServer: options.seed)
	std::string role = "entry";
	std::string profile; // --profile: one local player's save (max_clients 1)
	std::string profiles; // --profiles: a folder, one save per account name
	// eschaton_state.gd: --no-world-save keeps Eschaton in memory only;
	// --captured-depository starts the pillars from KeyDepository.PILLARS
	bool world_save = true;
	bool no_persistence = false;
	godot::Dictionary rights;
	bool captured_depository = false;
	// development: a hub login travels into this run's entry room after its
	// first hub publication (stands in for a portal press or /map, whose rights
	// rules are not ported); empty: no travel
	std::string travel_on_join;
	// --announce-file (retail_social.gd poll_announcement): text written there
	// reaches every player once as a BarSteak line, and the file goes (the
	// deploy's 30-second restart warning)
	std::string announce_file;
};

class Hub {
public:
	enum Phase { CONNECT, LOADING_ART, CREATING_WORLD, PLAYING, CLOSED };
	struct Session {
		int64_t id = 0;
		int fd = -1;
		uint32_t challenge = 0;
		Phase phase = CONNECT;
		std::string peer;
		standalone::IpSession ip;
		uint64_t world_arrival = 0;
		std::optional<godot::Vector2> hub_arrival;
		godot::Ref<StarBreakProtocol> protocol;
		uint64_t frames_in = 0, frames_out = 0;
		int64_t pending_art = 0, pending_create = 0;
		godot::Dictionary character;
		// the hub's publication (StarBreakServer::Client): the client's view
		// (its CreateWorld's rows, then each publication), whether it shares
		// the room's diff, and the state requests in flight
		bool in_hub = false, shared_stream = false;
		// a run room it is in or going to (`run_key`, empty: the hub), its
		// arrival feet there, whether it has travelled on join
		std::string run_key;
		godot::Vector2 run_spawn;
		bool travelled = false;
		// the trip's CreateWorld, built as the player travels (retail_game.gd
		// _travel, StarBreakServer::enter_world's document) and sent once the
		// art is loaded; the mission it last left (Room._arrival_point's
		// from_map); its feet in the hub (the CreateWorld's spawn marker)
		godot::Dictionary run_document;
		// in its own Home (lane R's HomeRoom; retail_game.gd home:<owner>): the owner
		int64_t home_owner = 0;
		// retail_game.gd's arrival metas: portal_entry (a mission entered from
		// outside it: TravelRules.portal_entry) and arrived_ms (its first
		// state report there), for HOME's instant window
		bool portal_entry = false;
		int64_t arrived_ms = -1;
		// game.downed / the stand-in's "downed" meta (lane R's DeathPlay)
		bool downed = false;
		bool refill = false, client_no_hit = false;
		godot::String from_map;
		godot::Vector2 hub_feet;
		// the play loop (lane R's RetailPlay): the client's books (the
		// stand-in's metas), its box as its last pose said
		// (retail_player.gd update_native: feet_box), the interaction pose of
		// its last type 133 (StarBreakServer: handed with the next input)
		godot::Dictionary play_books, pending_pose;
		godot::Rect2 pose_box;
		uint64_t environment_epoch = 0; // the hub publication its view is (0: its CreateWorld)
		godot::Dictionary environment;
		struct StateRequest {
			uint64_t sent = 0;
			godot::Dictionary objects;
			godot::Variant positive_hp_keys;
		};
		std::deque<StateRequest> state_requests;
		int64_t state_requested = 0;
		// Its replies wait in the client's uplink ahead of everything else it
		// sends, its death report (MT134) too. USER-REPORTED 2026-11-30 (via
		// the main session): "after I lose all my health, it takes a while for
		// my character to actually die", the HUD gone in between (the client
		// removes its avatar and HUD as it sends MT134). MEASURED
		// (native/standalone/tools/death_timing_check.py, the Temple mid with
		// 1,300 zombies, 13 KB replies, 6 in flight): the report came 622 ms
		// after 0 HP over a 1 Mbit/s uplink, 1,583 ms over 400 kbit/s; 6 ms
		// direct. So a new request goes out only while the replies in flight,
		// each counted at the client's last reply size, stay within
		// STATE_BYTES_IN_FLIGHT; one may always be in flight. Small replies
		// keep the cap's depth (6 at up to 2.7 KB).
		static constexpr int64_t STATE_BYTES_IN_FLIGHT = 16 * 1024;
		int64_t state_bytes_last = 0;
		bool state_request_open(int64_t cap) const {
			const int64_t n = int64_t(state_requests.size());
			if (n >= cap) return false;
			return n == 0 || (n + 1) * state_bytes_last <= STATE_BYTES_IN_FLIGHT;
		}
		// retail_game.gd: told once a login (_km_ask_pending, _online_pending,
		// the slow_deaths_told meta)
		bool km_ask_pending = false, online_pending = false, slowdeath_told = false;
		// report 136: which client module it runs (StarBreakServer module_info)
		godot::String module_info;
		// its module writes compact state replies ("compact-rows=1": each row
		// cut to hitpoints and maxhitpoints), so a crowd room's zombies are
		// budgeted at that size (zombie_interest::Crowd)
		bool compact_rows = false;
		// its state replies' sizes (MT13 payloads) and the time spent on them
		// (decode to credit; STARBREAK_STATE_SIZES at its close)
		int64_t state_replies = 0, state_bytes = 0, state_bytes_max = 0, state_us = 0;
		// the largest crowd in a run room publication for it, and the most of
		// it ever left out of its view
		int64_t crowd_max = 0, crowd_left_out_max = 0;
		uint64_t arrivals = 0; // hub arrivals (Godot: a new player node each)
		godot::Array derelict_art_mark; // record.derelict_art_sent[id]
		godot::Dictionary native_state; // the client's last ServerDeltaAck.worldstate
		// its last state reply's rows by their bytes: a row sent again
		// unchanged is the same decoded row, not decoded again
		fullrun::Layouts::RowCache reply_rows;
		int64_t state_updates = 0;
		godot::String account_name;
		bool profile_dirty = false, profile_heavy = false;
		uint64_t profile_saved_at = 0;
		// the character (128) and account (129) reports: the last processed
		// bytes and what the fast path compares with (StarBreakServer::Client)
		godot::PackedByteArray last_report[2];
		std::vector<int> report_numbers[2];
		godot::PackedByteArray report_heavy[2];
		godot::Variant report_props[2], report_heavy_value[2];
		int64_t character_reports = 0;
		godot::Dictionary key_drops; // zone -> when a report lowered its key count
		// other players' sub-worlds as this client has them (relay_peer), and
		// this client's own clock for relaying it (TimePasses, relay_report)
		godot::Dictionary peer_states, peer_shots;
		// --profiles: this session's save, once its account name came
		godot::String profile_file, save_key;
		uint64_t last_read = 0;
		bool character_sync_pending = false;
		int64_t character_revision = 0;
		godot::PackedByteArray last_slot_report[5]; // one per Home bay
		int64_t relay_clock = -1, frame_clock = 0, time_passes = 0;
		uint64_t relay_sample = 0;
	};

	// opens the codec and the bundled catalogue (as StarBreakServer::start)
	bool start(const Options &p_options, std::string *r_error);
	void attach(net::EventLoop &p_loop);
	godot::Dictionary stats(int port, uint64_t ticks) const;
	// one world tick (1 / Options.world_hz s): the rooms step while anyone plays
	void tick();
	// the world tick's step in seconds (1 / Options.world_hz)
	double world_dt() const { return 1.0 / double(options.world_hz); }
	void sweep_closed();
	// StarBreakServer::stop: every session's dirty save written
	void shutdown();
	Hub();
	~Hub();
	size_t sessions() const { return by_fd.size(); }
	uint64_t accepted = 0, dropped = 0, joined = 0;
	std::string last_disconnect;

private:
	Options options;
	net::EventLoop *loop = nullptr;
	godot::Ref<StarBreakProtocol> codec;
	godot::Dictionary data_version;
	std::vector<godot::PackedByteArray> descriptions, items;
	std::map<int64_t, std::unique_ptr<Session>> clients;
	std::map<int, Session *> by_fd;
	std::vector<int64_t> closed_sessions;
	standalone::HubRights rights;
	standalone::IpLimit ip_limit;
	godot::Dictionary hidden_players;
	godot::Dictionary locked_rooms;
	std::map<std::string, standalone::ToasterDispensers> dispensers;
	void command_text(Session &s, const godot::String &text);
	void command_actions(const godot::Array &actions);
	void model_command(Session &s, const godot::String &text);
	void model_actions(Session &s, const godot::Array &actions);
	godot::Dictionary admin_tables, admin_books, admin_catalogue, admin_roll_steps;
	std::map<std::string, std::unique_ptr<standalone::RunChests>> placed_chests;
	bool prepare_admin_model(std::string *r_error);
	bool spawn_chest(Session &s, const godot::Array &contents, const godot::String &preset);
	void publish_placed_chests(const godot::String &key, godot::Dictionary objects);
	void frame_placed_chests();
	// Eschaton's permanent perf chest (retail_game.gd _offer_perf_chest):
	// each player's own, once per visit (a visit: Session::arrivals, counted
	// by send_hub_world); perf_chest_sent: client id -> the visit it was sent
	// on, perf_chest_wait: client id -> {visit, when it was first seen here
	// without an account name}. USER-REPORTED 2026-11-30: "if I leave and
	// come back, it doesnt respawn, like it should" -- the old per-id flag
	// was only cleared by Eschaton's publication, which never saw a player
	// who left and came back between two of them (or while no one else was
	// there).
	std::map<int64_t, int64_t> perf_chest_sent;
	std::map<int64_t, std::pair<int64_t, double>> perf_chest_wait;
	void offer_perf_chests();
	standalone::ChestClient chest_client(const Session &s) const;
	void set_room_mode(Session &s, const godot::String &mode, bool on);
	void process_rapid_restarts();
	void exit_run(Session &s);
	std::set<std::string> rapid_restarts;
	standalone::RightsClient rights_client(const Session &s) const;
	std::vector<standalone::RightsClient> rights_online() const;
	void name_hues();
	bool admit(Session &s);
	bool command_travel(Session &s, const godot::String &destination);
	godot::Dictionary room_record(Session &s);
	bool teleport(Session &mover, Session &anchor, const godot::Vector2 &at);
	void revive_all(Session &s);
	int64_t kill_enemies(Session &s, const godot::Dictionary &record);
	void repeat_kills();
	void spawn_dispenser(Session &s);
	void offer_dispensers();
	void close_room_commands(const godot::String &key);
	uint64_t kill_checked = 0;
	int64_t next_id = 2; // StarBreakServer::next_id starts at 2
	godot::Dictionary player; // the bundled practice player (class_players.json "1")
	// the native room (prepare_room): its run, the worker that sends its wire
	std::unique_ptr<fullrun::Run> run;
	fullrun::Worker *worker = nullptr;
	godot::String art_pvid;
	int64_t ticks = 0, credit_ms = 0, deltas = 0, ready = 0;
	std::string room_error;

	bool prepare_room(std::string *r_error);
	// --map=eschaton: the hub's world (stage A: the recorded world's static
	// rows as retail_game.gd publishes them, its properties and spawn)
	godot::Dictionary hub_data;
	godot::Vector2 hub_spawn; // the login spawn (SpawnPoint.of_room), feet
	bool prepare_hub(std::string *r_error);
	// retail_game.gd configure_starting_character: the hub's newcomers start
	// on the starting profile (RetailCharacterNative::new_player)
	bool prepare_starter(std::string *r_error);
	// every shell's stock kit, which a new shell from the creation station
	// gets (retail_game.gd _stock_starter: the starter, or _stock_kit)
	godot::Dictionary stock_starter;
	bool prepare_catalogue(std::string *r_error);
	void send_hub_world(Session &s);
	// eschaton_decor.gd: the animated pieces (EschatonDecor._objects with a
	// clip), as the data export lists them, and each clip's state durations
	struct DecorPiece {
		int64_t id = 0;
		godot::String set_name, vid;
		int64_t state = 0; // the state index in its clip
		bool loop = true;
		double phase_ms = 0.0;
	};
	std::vector<DecorPiece> hub_decor;
	godot::Dictionary hub_clips; // "set/vid" -> [[duration_ms, frames], ...]
	uint64_t hub_decor_start = 0; // EschatonDecor._time_ms counts from here
	double hub_decor_time() const;
	bool set_decor_vid(int64_t id, const godot::String &vid, int64_t state = 0, bool loop = true, bool restart = false);
	// eschaton_state.gd's server copy: pillar counts, the Cathedral's window
	godot::Dictionary hub_constants;
	std::map<int64_t, int64_t> eschaton_counts;
	double eschaton_open_until = 0.0;
	void eschaton_server_load();
	godot::String pillar_vid(int64_t id) const;
	void show_key_pillars();
	// retail_game.gd _eschaton_event for the hub (Eschaton bugs lane,
	// 2026-11-29): the depository's events as the room shows them (room.gd
	// _show_key_pillars, _play_cathedral_opening, _sync_cathedral; sc_opening.gd;
	// _spawn_sc_portal), each publication's due steps (cathedral_tick: a
	// deposit's 264 ms timer, the opening's end)
	void cathedral_event(const godot::String &event, int64_t object_id);
	void cathedral_tick(int64_t now);
	void sync_cathedral();
	void spawn_sc_portal(bool arrive, int64_t now);
	void publish_sc_portal(godot::Dictionary &out);
	std::vector<int64_t> pillar_timers;   // a deposit's 0.264 s timer -> _show_key_pillars
	int64_t sc_opening_at = -1;           // the ScOpening node, from this ms (-1: none)
	int64_t sc_portal_at = -1;            // the ScPortal node, from this ms (-1: none)
	bool sc_portal_arrive = false;        // it came with its beam (arrival_state 2)
	int64_t sc_portal_id = 0;             // its NetCapture.Ids number (its art: the next)
	godot::String sc_portal_map;          // WorldMissions.ready("sc_run") ? "sc_run" : "sc"
	// retail_game.gd _publish_walkers: the roomba, the old lady and the drone
	godot::Ref<EschatonWalkers> walkers;
	int64_t walker_clock = 0;
	uint64_t walker_wall = 0;
	void publish_walkers(godot::Dictionary &out, bool fresh, int64_t credit);
	// retail_game.gd _process / _publish_room for the hub
	double hub_clock = 0.0;
	uint64_t hub_frame_usec = 0;
	uint64_t hub_publications = 0;
	godot::Dictionary hub_previous, hub_spawn_row;
	// the Eschaton scene's captured rows (retail_game.gd _capture_children:
	// interact boxes, shown sprites, the training dummy's hurtbox), made by
	// CaptureRows from the room's capture table (data/hub_scene.json, lane R's
	// game/tools/capture_table_export.gd) and data/hub_receivers.json, in walk
	// order as [oid, row]; the press targets and walk-ins they leave
	// (record.targets / record.walkins) and the dummies' oids
	godot::Array hub_scene_rows;
	godot::Dictionary hub_scene_targets, hub_scene_walkins, hub_dummies;
	// the hub's room record as retail_game.gd keeps it for the play loop
	// (key, objects: the last publication, targets: this publication's press
	// targets, targets_at, target_boxes: their boxes over time, walkins,
	// receivers: the training dummy), and the portals' book (portals,
	// instances: retail_game.gd portals and _instances, PlayRules.travel)
	godot::Dictionary hub_record, portal_book;
	// the hub's shops and stations (lane IP's HubShops: the key pillars, the
	// Santa, hat and skin stands, the UC exchange, the key master), the
	// generator their presses draw from, the scene's hat-stand targets by
	// stand index (2000013/15/17/19 as captured: a rotation re-keys them)
	std::unique_ptr<standalone::HubShops> hub_shops;
	godot::Ref<godot::RandomNumberGenerator> hub_rng;
	godot::Array hat_target_shapes;
	standalone::HubClient hub_client(Session &s);
	godot::String faction_name(const Session &s) const;
	// players' chat and the social books (lane R's SocialPlay: every player
	// answered as one without rights), trip facts (TripFacts)
	godot::Dictionary social_books, social_tables, trip_tables;
	bool social_loaded = false, trip_loaded = false;
	bool command_trip = false; // command_travel's portal_press
	int64_t replying_to = -1; // player_text: the player whose typed command is being answered
	void announce_portal_open(Session &s, const godot::Array &action);
	void ensure_social();
	uint64_t social_tick_at = 0;
	uint64_t announce_checked = 0;
	void poll_announcement();
	void player_text(Session &s, const godot::String &text);
	void faction_message(Session &s, int64_t action, const godot::String &name);
	godot::Dictionary social_ctx(Session *s);
	void social_actions(const godot::Array &actions);
	void social_tick();
	// the faction and friend stores beside the profiles folder (retail_social.gd
	// store_path: <profiles>/../factions.json; RetailFriends: friends.json)
	std::string factions_path, friends_path;
	void load_social_stores();
	void save_social_store(bool factions);
	void shop_press(Session &s, int64_t oid);
	void shop_actions(const godot::Array &actions);
	void hub_targets_begin(int64_t now);
	void player_input(Session &s, const godot::PackedByteArray &payload);
	void note_pose(Session &s, const godot::Dictionary &props);
	void play_actions(Session &s, const godot::Array &actions);
	void settle_run_presses();
	void portal_press(Session &s, const godot::Array &press);
	// retail_game.gd _state's reply part in Eschaton: the training dummy's
	// hits (_credit_hit's dummy branch -> TrainingDummy.take_damage: its hit
	// clip and flash, dummy_rows each publication)
	void hub_state_reply(Session &s, const godot::Dictionary &worldstate, const godot::Dictionary &expected, int64_t rtt_ms);
	void dummy_rows(godot::Dictionary &out, bool fresh);
	godot::Dictionary hub_dummy_sprites; // a dummy's hurtbox oid -> its sprite's oid
	int64_t dummy_hit_at = -1;           // TrainingDummy._play_hit's last start (ms)
	int64_t dummy_flash_serial = 0;      // its sprite's hit-flash serial (armor's low byte)
	bool dummy_flash_due = false;        // a credited hit since the last publication
	void run_state_reply(Session &s, const godot::Dictionary &worldstate, const godot::Dictionary &expected, int64_t rtt_ms,
			const godot::Variant &positive_hp_keys = {});
	void state_extras(Session &s);
	// a client's kit as LootBook reads it: its shell and the sorted item types
	static godot::Array kit_of(const godot::Dictionary &character);
	uint64_t loot_watch_at = 0;
	void watch_loot();
	uint64_t extras_frame = 0;

	bool prepare_scene(std::string *r_error);
	int64_t hub_shake = -1; // record.shake
	// record.hidden_mode for Eschaton (retail_game.gd _hidden_begin): every
	// player there runs a module that keeps rows below 0
	bool hub_hidden_mode = false;
	bool hub_hidden_begin();
	bool room_lists_negative(const std::string &key, const Session *arriving = nullptr) const;
	const Session *hub_arriving = nullptr; // the player whose hub CreateWorld is being made
	godot::Dictionary hub_objects(bool fresh, int64_t credit);
	void hub_tick();
	void publish_hub(const godot::Dictionary &objects, int64_t dt);
	void replicate_peers(Session &viewer, int64_t dt);
	bool same_room(const Session &a, const Session &b) const;
	// run rooms, as the retail game hosts them after a trip: lane W's
	// standalone::RetailRunRoom for the kernel's runs, lane MB's GodotRunRoom
	// for the rooms Godot drives; one stream per room (retail_game.gd rooms[],
	// keyed `<map>@<role>#<instance>` as _room_key), its 50 ms publication
	// clock, the run instance it belongs to (_run_cache_key: `<map>#<n>`)
	struct RunStream {
		std::unique_ptr<standalone::RetailRunRoom> room;
		std::unique_ptr<standalone::GodotRunRoom> godot_room;
		// lane MA's MaRunRoom: its missions' rooms (the Vanquished runs' mid
		// and boss, Eschaton's city, forest, jungle and hulk missions)
		std::unique_ptr<standalone::MaRunRoom> ma_room;
		// Codex's HiveRoom: the Hive fights (hive, hive_elite)
		std::unique_ptr<standalone::HiveRoom> hive_room;
		// lane MB's EgyBossRoom: the Graveyard runs' boss arena (egy_run@boss, gy_run@boss)
		std::unique_ptr<standalone::EgyBossRoom> egy_boss;
		// Codex's ScFightRoom: the legacy Star Cathedral arenas (sc, sc_boss_elite)
		std::unique_ptr<standalone::ScFightRoom> sc_room;
		std::string instance;
		godot::String map_id, role, entry;
		godot::Dictionary mission_damage; // the play loop's tally of damage by player (MissionRewards)
		// the room's boss or midboss chest (lane IP's RunChests: dropped once
		// the room is won, falling, offered to each player, opened by a press)
		std::unique_ptr<standalone::RunChests> chests;
		// its kill drops (lane IP's RunLoot: the kill plan, the drops'
		// pickups falling and offered to each player)
		std::unique_ptr<standalone::RunLoot> loot;
		// _personal_pass's per-client terrain overrides: oid -> {client id: terraintype}
		godot::Dictionary personal_pass;
		// the players' shields against the room's shots (lane R's ShieldPlay):
		// its book (the trail, the held shots), the physics-frame counter
		// shared by tick and taken_at_end, and this frame's players
		godot::Dictionary shield_book;
		int64_t shield_frame = 0;
		int64_t shield_now = 0;
		godot::Array shield_players;
		int64_t shield_takes = 0, shield_ends = 0; // since the last RETAIL_SHIELD line
		godot::Dictionary previous;
		zombie_interest::Steering steering;
		uint64_t publications = 0;
		double clock = 0.0;
		// retail_game.gd _process: a credited kill (_kill_pending) publishes at
		// the next frame with the time that has really passed
		bool publish_now = false;
		// the room's world tick as 1/60 s sub-steps, the 60 Hz world's frames
		// (BARSTEAK_ROOM_STEP60, Hub::room_substeps), instead of one frame of
		// world_dt; 0: not decided yet
		int substeps = 0;
		uint64_t frame_usec = 0;
		int64_t empty_since = -1;
		::egymob::Room *egy_room() const { return egy_boss ? egy_boss->egy_room() : room ? room->egy_room() : nullptr; }
		template <class F>
		auto with(F &&f) {
			return room ? f(*room) : ma_room ? f(*ma_room) : hive_room ? f(*hive_room) : egy_boss ? f(*egy_boss) : sc_room ? f(*sc_room) : f(*godot_room);
		}
	};
	std::map<std::string, RunStream> run_streams;
	// the kernel runs' instances (retail_game.gd run_caches: WorldRunCache)
	std::map<std::string, std::shared_ptr<standalone::RetailRun>> run_instances;
	bool run_data_loaded = false;
	// HOME's countdowns (retail_game.gd _homing: id -> {due, key, spark, hp})
	// and the players' own /quick (player_quick; /quickserv's server_quick)
	godot::Dictionary homing;
	// retail_game.gd _idle / _idle_sweep (native/src/idle_kick.cpp): a player
	// idle in a mission for IdleKick::LIMIT_MS (125 s) goes back to Eschaton;
	// shared servers only (portal_keys)
	IdleKick idle_kick;
	uint64_t idle_checked = 0;
	void idle_sweep();
	// a player's death (lane R's R38 DeathPlay): the death book's kept parts
	// (downed), rebuilt around them per call (death_hub), and the catalogue's
	// item tiers for the score overlay
	godot::Dictionary death_downed;
	std::map<int64_t, int64_t> item_tiers;
	int64_t item_tier(int64_t type);
	godot::Dictionary death_hub();
	void death_actions(const godot::Array &actions);
	void player_died(Session &s);
	void death_arrival(Session &s, const godot::String &key);
	// retail_game.gd _note_bay_press + _settle_bay_presses: a bay press that
	// switched no shell gets the same avatar back
	void bay_reissue(Session &s);
	void ensure_boss_tables();
	godot::Dictionary player_quick;
	// /quickserv: on at boot, as Godot's server_quick (USER-STATED 2026-11-22: "/quick should be on server wide by default")
	bool server_quick = true;
	godot::String room_here(const Session &s) const;
	void start_homing(Session &s);
	void homing_tick();
	// shield_tables.json (RetailPlay::load_shield_tables; empty: no shields,
	// retail_player.gd's BARSTEAK_RETAIL_SHIELD=0)
	godot::Dictionary shield_tables;
	godot::Array player_shields(const Session &s) const;
	uint64_t travel_turn = 0; // --travel-on-join=<a,b,...>: the next login's map
	std::unique_ptr<RoomPool> room_pool; // the run rooms' frames (server/room_pool.hpp)
	// the tick's phases since the last take_phase_times (STANDALONE_LOAD):
	// the hub, the run rooms' frames, their publications
	uint64_t phase_usec[3] = { 0, 0, 0 };

public:
	godot::String take_phase_times();

private:
	// Room._arrival_point("eschaton", from_map) per mission (data/hub_returns.json)
	godot::Dictionary hub_returns;
	void travel_to_run(Session &s, const godot::String &map_id);
	bool enter_run(Session &s, const godot::String &map_id, const godot::String &role, const godot::String &entry, int64_t instance,
			std::optional<godot::Vector2> at = {}, const godot::Dictionary &modes = {});
	bool load_run_data();
	void reset_world_client(Session &s);
	void return_to_hub(Session &s);
	void send_run_world(Session &s);
	void close_empty_rooms(int64_t now);
	void run_tick();
	int room_substeps(const RunStream &stream) const;
	void run_notes(RunStream &stream, const std::string &key);
	void run_messages(RunStream &stream, const std::string &key);
	void publish_run(RunStream &stream, const std::string &key, int64_t dt);
	Session *session_of_player(int64_t objid);
	// the players' Homes (lane R's HomeRoom), one per owner, each with its
	// publication clock
	struct HomeStream {
		std::unique_ptr<standalone::HomeRoom> room;
		godot::Dictionary previous;
		uint64_t publications = 0;
		double clock = 0.0;
		uint64_t frame_usec = 0;
		int64_t empty_since = -1;
	};
	std::map<int64_t, HomeStream> homes;
	bool home_data_loaded = false;
	bool enter_home(Session &s, int64_t owner_id = 0, std::optional<godot::Vector2> at = {});
	void home_tick();
	void publish_home(HomeStream &home, Session &s, const godot::Dictionary &objects, int64_t dt);
	bool chests_loaded = false;
	bool loot_loaded = false;
	// the hub's loot spots and kit memory (lane IP's LootBook), the boss
	// win's tables (lane R's RetailPlay::load_boss_tables)
	standalone::LootBook loot_book;
	godot::Dictionary boss_tables;
	bool boss_tables_loaded = false;
	void apply_room_actions(RunStream &stream, const godot::Array &actions);
	void run_loot_send(RunStream &stream, const std::string &key);
	void boss_win(RunStream &stream, const std::string &key, const godot::Dictionary &note);
	void run_chests_frame(RunStream &stream, const std::string &key, const godot::Array &notes);
	void send_chest_loot(standalone::RunChests &chests, const godot::String &key);
	bool chest_press(Session &s);
	godot::PackedByteArray encode_world_delta(const godot::Dictionary &previous, const godot::Dictionary &objects, int64_t dt, godot::String &error,
			const godot::Dictionary &reasons);
	void send_chat(Session &s, const godot::String &text, bool error = false);
	// retail_game.gd's gate rotation (_setup_gates, _rotate_gates,
	// _publish_gates), from the live hub's inputs (data/hub_gates.json)
	godot::Dictionary hub_gate_inputs;
	godot::Ref<GateRotation> gates;
	bool gates_tried = false;
	godot::Dictionary hub_destroy_reasons; // set_world_events: the next publication's
	void setup_gates(int64_t now);
	void rotate_gates(int64_t now);
	void publish_gates(godot::Dictionary &out);
	// retail_game.gd _publish_derelict_portal / _offer_derelict_art
	int derelict_ready = -1;
	uint64_t derelict_art_next = 0;
	void publish_derelict_portal(godot::Dictionary &out);
	void offer_derelict_art(const godot::Vector2 &feet, bool open);
	void send_world(Session &s);
	void send_player(Session &s);
	void step_room();
	godot::Dictionary get_player(const Session &s) const;
	void save_profile(Session &s);
	void attach_profile(Session &s);
	void apply_account_name(Session &s, const godot::String &name);
	godot::String name_in_use(int64_t id, const godot::String &name) const;
	void set_character(Session &s, const godot::Dictionary &value, bool refresh);
	void client_control(Session &s, const godot::String &action, const godot::String &value);
	static godot::String profile_stem(const godot::String &account);
	static bool guest_player_name(const godot::Variant &p_value);
	static bool loopback_host(const godot::String &host);
	void character_report(Session &s, int type, const godot::PackedByteArray &payload);
	void forget_reports(Session &s);
	void modify_inventory(Session &s, const godot::Dictionary &command);
	void relay_report(Session &peer, uint64_t asked);
	void peer_rows(const Session &peer, godot::Dictionary &avatar, godot::Dictionary &rows) const;
	void relay_peer(Session &viewer, Session &peer, int64_t dt, const godot::Dictionary &avatar, const godot::Dictionary &rows);
	std::vector<Session *> sessions_by_id();
	Session *session_by_id(int64_t id);
	static bool default_player_name(const godot::Variant &p_value);
	void broadcast_wire(int type, const godot::PackedByteArray &payload);

	void accept(int fd, const std::string &peer);
	void receive(int fd, const uint8_t *data, size_t size);
	void message(Session &s, int type, const godot::PackedByteArray &payload);
	void send(Session &s, int type, const godot::PackedByteArray &payload);
	void send_message(Session &s, int type, const char *name, const godot::Dictionary &value);
	void fail(Session &s, const godot::String &reason);
};

} // namespace bs::server
