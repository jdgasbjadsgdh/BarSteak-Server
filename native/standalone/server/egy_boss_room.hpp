#pragma once

// The Graveyard runs' boss arena on the standalone server (lane MB,
// 2026-11-22): egy_run@boss (elite) and gy_run@boss (normal), with
// RetailRunRoom's interface, so the hub hosts it as its other run rooms.
// In Godot this room is room.gd's EGY arena: no world room, EgyDecor's art,
// the arena's bodies, FullRunReturn, and the EgyFight (room.gd
// _spawn_egy_fight). Here:
//   - the static part comes from data/egy_arena.json (game/tools/
//     egy_arena_export.tscn: the room built without its fight and published
//     as _travel's arrival does): the geometry of the arena's bodies
//     (5000000+), the scene's draws (6000000+), the gate beacon, the decor's
//     six sprite entries (the gate, the right wall, the door's two pieces:
//     moved with the fight's door_tops), the room's world data, every
//     `hulk` clip;
//   - the fight is lane MA's maegy::BossFight (EgyFight's boss stage on lane
//     W's egymob::Room and MA's Dropship; lane MB's barrels), stepped as
//     EgyFight._physics_process with the room's players (retail players:
//     always airborne, as RemotePlayer.is_airborne);
//   - the publication is retail_game.gd _objects' capture walk over the
//     EgyFight subtree, in its order: _mobs' children (mobs, drones,
//     barrels, a bay spawn's cover and ghost), _projectiles' (the shots),
//     the Dropship's (its hull, bays, ledges, generators with their panels,
//     turrets), then the wreck. Each node as its rule makes it: receivers
//     (ServerGlue.capture_receiver: 3500000 + its small id), sprites
//     (CaptureRows.sprite_row: 3000000+), interactables (CaptureRows.
//     interact_row: 2000000+, a barrel's use and a lit panel), shots' and
//     touches' boxes (ShotRows), and the collision shapes of bodies on
//     layers 1, 2 and 32 (retail_geometry.gd: 5000000+, ids once per shape).
//     NetCapture.Ids: small ids in walk order, a picture forgets what it did
//     not name. Every BpbSprite's clock ticks after the publication.
//   - hits: a client's hit on a receiver (damage), a use (interact): a
//     barrel's (kick, the way the player faces) or a lit panel's.
//   - the victory: room.gd _on_egy_defeated's EgyVictoryPortal, published by
//     the room (a room child after the fight: an exit, its lobbyportal art);
//     used, a travel note home.
//   - notes: {"kind": "victory", "portal_feet", "chest_feet"} once the wreck
//     lies (EgyFight.defeated: the hub's chest and boss win), {"kind":
//     "egy_drop", "spec", "feet", "killer"} (EgyFight._maybe_drop), {"kind":
//     "travel", "destination": "eschaton", ...} (the portal used), and the
//     fight's sounds as effects ["egy_sound", name, kind, index, at].
// Held to Godot's room by tools/egy_arena_check.py (game/tools/
// egy_arena_record.tscn, the fight seeded as lane MA's ma_egy_fight_verify
// seeds it).

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace maegy {
class BossFight;
struct Sprite;
}
namespace egymob {
struct Art;
struct Clip;
class Room;
}

namespace standalone {

class EgyBossRoom {
public:
	// data/egy_arena.json and data/egy_tables.json (lane W's) in `dir`
	static bool load_data(const godot::String &dir, std::string *r_error);
	static bool data_loaded();
	static bool hosts(const godot::String &map_id, const godot::String &role);
	// tools: >= 0 seeds the fight (EgyFight.initial_seed) and Godot's global
	// generator (initial_seed * 31 + 7); -1 (the server): randomized
	static int64_t fight_seed;

	EgyBossRoom();
	~EgyBossRoom();
	EgyBossRoom(const EgyBossRoom &) = delete;
	EgyBossRoom &operator=(const EgyBossRoom &) = delete;

	bool open(const godot::String &map_id, int64_t seed, const godot::String &role, std::string *r_error,
			bool rapid = false, const godot::Dictionary &turrets = {});
	// retail_game.gd _travel: room.EGY_ENTRANCE
	godot::Vector2 spawn_feet(const godot::String &entry = "default") const;
	godot::String art_pvid() const { return "hulk"; }
	godot::Dictionary create_world(int64_t world_id, const godot::Vector2 &spawn, bool quick, int64_t population = 1, int64_t now_ms = -1);
	godot::Dictionary publish(int64_t population = 1, int64_t now_ms = -1);
	void frame(const godot::Array &players, double dt = 1.0 / 60.0);
	::egymob::Room *egy_room() const;
	// RetailRunRoom::player_row's
	static godot::Dictionary player_row(int64_t objid, const godot::String &name, const godot::Dictionary &state);

	void arrived(int64_t player_objid);
	// retail_game.gd _state's kill_latency for this player's credits (its
	// round trip + buffer + 75 ms), set on the hit EgyEnemy before its
	// take_damage (_credit_hit), as RetailRunRoom::set_kill_latency
	void set_kill_latency(int64_t player_objid, double seconds);
	void damage(int64_t id, int64_t dealt, int64_t player_objid);
	godot::PackedStringArray turret_command(const godot::String &text);
	void destroyed(int64_t id, int64_t reason);
	void interact(int64_t id, int64_t player_objid);

	godot::Array take_effects();
	godot::Array take_commands();
	godot::Array take_notes();
	godot::Dictionary take_removed_reasons();

	const godot::Dictionary &store() const { return objects_store; }
	godot::Dictionary record() { return retail_record; }
	// the rows only the CreateWorld carries (Hub::send_run_world leaves them
	// out of the client's view, so the publications' diffs never see them)
	const godot::Dictionary &fixed() const { return fixed_ids; }
	int64_t clock() const { return int64_t(clock_ms); }
	const godot::Dictionary &recipe() const { return room_recipe; }
	godot::String map_id() const { return map; }
	godot::String role() const { return room_role; }
	godot::String phase() const;
	bool initialized() const { return fight != nullptr; }
	bool failed() const { return has_failed; }
	const std::string &error() const { return failure; }
	int64_t publications() const { return pub_seq; }
	maegy::BossFight *fight_state() { return fight.get(); }

private:
	struct Clock {
		godot::String anim;
		const egymob::Clip *clip = nullptr;
		int state = -1;
		godot::String state_name;
		int64_t state_flags = -1;
		double time_ms = 0.0;
		bool loop = true;
		bool playing = true;
		int64_t plays = -1;
		bool turns = false;
	};

	std::unique_ptr<maegy::BossFight> fight;
	godot::String map, room_role;
	bool normal = false, has_failed = false;
	std::string failure;
	double clock_ms = 0.0;
	int64_t pub_seq = 0;
	godot::Dictionary objects_store, retail_record, room_recipe, removed_reasons;
	godot::Array effects, commands, notes, last_players;
	godot::Vector2 arrival;
	bool arriving = true, ticks = false;
	double tick_dt = 1.0 / 60.0;
	int64_t frames = 0;
	bool victory_noted = false;
	// room.gd _on_egy_defeated's EgyVictoryPortal (its feet: the fight's)
	bool portal_open = false;
	godot::Vector2 portal_feet;
	// NetCapture.Ids
	std::map<std::string, int64_t> small;
	std::set<std::string> seen;
	int64_t next_small = 1;
	// retail_geometry.gd's ids, by shape
	std::map<std::string, std::vector<int64_t>> geometry_ids;
	int64_t geometry_next = 5000000;
	std::map<std::string, Clock> clocks;
	std::map<int64_t, godot::String> hurtbox_vid; // small -> vid (HURTBOX_VID meta)
	std::map<int64_t, double> kill_latency_of; // player objid -> seconds (set_kill_latency)
	godot::Dictionary views; // oid -> the receiver's view (record.receivers)
	// The arena's unchanging rows, one copy each, the same Dictionary every
	// publication (the scene's 6000000s, the bodies' 5000000s, the spawn):
	// the diff passes a row it published before by identity. Rebuilt every
	// publication they were ~1,300 deep copies and deep compares a step.
	godot::Dictionary kept_rows; // oid -> its copy
	// the scene's rows (6000000s: the arena's 1,247 art tiles) go out in the
	// CreateWorld only; no publication carries them, so no diff walks them
	godot::Dictionary fixed_ids; // oid -> true
	godot::Dictionary spawn_source, spawn_copy;
	godot::Dictionary kept_row(int64_t oid, const godot::Dictionary &source);
	// a retired walk id's books (its hurtbox's revisions and VID, its art's
	// flash and turn, its slow death, its credit): ids never come back
	void retire(const std::string &key, int64_t id);
	uint64_t walks = 0;
	void forget_gone_clocks();
	godot::Dictionary interact_keys; // oid -> node key

	int64_t of(const std::string &key);
	void end_pass();
	Clock &part_clock(const std::string &key, const maegy::Sprite &s);
	void tick_clocks(double delta);
	void sync_clocks();
	godot::Dictionary objects_rows(int64_t now_ms, bool with_fixed);
	void walk(godot::Dictionary &out);
	void sprite_row(godot::Dictionary &out, const std::string &key, const godot::String &anim, const Clock *clock, const egymob::Art *art,
			const godot::Vector2 &at, int64_t z, double rotation, double facing, bool attack, int64_t receiver_small, double level,
			const godot::String &set = "hulk");
	void receiver_row(godot::Dictionary &out, const std::string &key, int64_t small_id, int64_t hp, const godot::Rect2 &box, bool mortal,
			int64_t armor, const godot::String &prefix, int64_t death_delay, bool invulnerable);
	void geometry_row(godot::Dictionary &out, const std::string &key, const godot::Rect2 &box, bool one_way, bool terrain);
	void interact_row(godot::Dictionary &out, const std::string &key, const godot::Vector2 &at, const godot::Rect2 &hover,
			const godot::Dictionary &description, const godot::String &prompt = godot::String(), const godot::String &name = godot::String());
	void drain();
};

} // namespace standalone
