#pragma once
// A player's Home for the standalone server (lane R, 2026-11-22): retail_game.gd
// ensure_room("home", owner) and what _travel, _sync_home and _objects make of
// it, without Godot. Its static parts come from the Godot build
// (tools/godot_export_home.gd -> data/home_tables.json): the room data (props,
// decoration), the art rows (record.scene), the Godot colliders' terrain rows
// and the capture walk with every dynamic node shown. The owner's state picks
// what the walk shows, as the nodes do in Godot:
//   * the stash chests' marks (HomeChest._refresh_marks: a slot holding an
//     item the command model knows; RetailCharacter's stash: slotpos >> 8 -
//     16 the chest, & 255 the slot),
//   * the five bays (ShellStorage._refresh: an occupied bay's stored-shell
//     preview -- its class's clip, then that bay's own stored character's
//     main weapon map or "empty" and its skin (not one look per class:
//     2026-11-30, two stored Wildfires) -- and the glass case, an empty
//     bay's empty case; a
//     bay whose content changed plays the case's "used" clip once,
//     HomeDecor.play_once),
//   * the Toaster station's screen (the owner's client reports the add-on
//     clip: ExtraShells.has_addon_clip).
// Rows are made as retail_game.gd makes them: CaptureRows' interact and
// sprite rows, the walk's ids handed out as NetCapture.Ids does (each node its
// own on first sight, kept), then PublishRows.hub_rows' fixture fields. One
// deliberate difference (2026-11-29, objects()): a hidden sprite (an empty
// bay's figure, an empty chest slot's mark) takes its id at its first walk
// too, so ids follow the walk and a bay's figure stays under its glass
// (equal z draws by id). Godot gives it one when it is first shown, so a
// comparison with a Home whose bays or chests are not all full now differs
// in those ids.
// Presses: record()'s "targets" (CaptureRows' press targets: a chest's
// native_ui, a bay's switch_shell_slot, a station's create_shell or
// toaster_station, the exit's destination "eschaton"), for the play loop
// (RetailPlay::input) as on any room.
//
// Held to Godot: tools/home_room_check.py (the Godot build's own _travel to
// Home, tools/godot_home_record.gd, for several owners, against this file's
// CreateWorld, publications and press targets).
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <array>
#include <string>
#include <vector>

namespace standalone {

class HomeRoom {
public:
	// native/standalone/data/home_tables.json, read once for every Home
	static bool load_data(const std::string &path, std::string *r_error);
	static bool data_loaded();
	// Eschaton's arrival point for a player coming back from Home
	// (room._arrival_point("eschaton", "home"))
	static godot::Vector2 hub_arrival_from_home();

	// ensure_room("home", owner): the room key "home:<owner>". `portal_keys`:
	// a multiplayer server (retail_game.gd portal_keys: --max-clients > 1),
	// whose Home has the four shell creation stations (ShellStation_0..3:
	// Singleplayer's Home has none, the Toaster's station either way)
	bool open(int64_t owner, bool portal_keys = true);
	int64_t owner() const { return room_owner; }
	godot::String key() const;
	// where a player arriving from `from_map` stands (room._arrival_point)
	godot::Vector2 spawn_feet(const godot::String &from_map = "eschaton") const;
	// the trip's LoadPVid art set (room.trip_art("home"))
	godot::String art_pvid() const { return "home"; }

	// _sync_home: the owner's character (the server's) and its client's
	// module string (report 136); on each arrival and state reply. Nothing
	// changes while the character's items, bays and stash stay the same.
	void sync(const godot::Dictionary &character, const godot::String &module_info);
	// the Toaster station made a Toaster (retail_game.gd _become_toaster):
	// its screen plays the creation clip until now + INTERACT_MS
	void toaster_used(int64_t now_ms);
	void station_used(int64_t index);

	// the CreateWorld document for client `world_id` arriving with its feet
	// at `spawn` (px): _objects with _fresh_rows, then TravelDoc.create_world
	// (Home has no quick arrival)
	godot::Dictionary create_world(int64_t world_id, const godot::Vector2 &spawn, int64_t now_ms);
	// one publication's objects ({objid: props}): _objects
	godot::Dictionary publish(int64_t now_ms);
	// the room's clock (its sprites' clips run while someone is in it)
	void frame(double dt = 1.0 / 60.0);

	// retail_game.gd's record for this room (shared): key, data, objects,
	// spawn, targets, target_boxes, targets_at, walkins, sprite_flash
	godot::Dictionary record() { return retail_record; }
	// the room's own notes since the last call: none yet (a Home has no
	// fight; its presses are the play loop's)
	godot::Array take_notes();

private:
	struct Bay {
		bool first = true;          // ShellStorage._shown_from not the owner's model yet
		godot::String shown_key;    // content_key()
		godot::String case_clip;    // _case.animation_name
		int64_t case_state = 0;
		bool case_loop = true;
		double case_started = 0.0;  // the room clock when its state began
		bool occupied = false;
		godot::String preview_anim;
		godot::Array preview_variants;
		bool toaster = false;
		double preview_started = 0.0;
	};
	godot::Dictionary objects(bool fresh, int64_t now_ms);
	godot::Dictionary sprite_entry(const godot::Dictionary &item, int64_t index);
	int64_t id_of(int64_t index);
	double position(double started, int64_t duration, bool loop) const;

	int64_t room_owner = 0;
	bool multiplayer = true; // portal_keys
	godot::Dictionary retail_record;
	godot::Dictionary ids;   // walk index -> small id (NetCapture.Ids.of)
	int64_t next_id = 1;
	double clock_ms = 0.0;
	godot::String signature; // _sync_home's home_signature
	bool synced = false;
	std::vector<Bay> bays;
	std::vector<std::vector<bool>> chest_marks; // [chest][slot]
	bool screen = false;      // the owner's client has the Toaster screen's clip
	int64_t interact_until = 0;
	std::array<double, 4> station_started;
	godot::Array notes;
};

} // namespace standalone
