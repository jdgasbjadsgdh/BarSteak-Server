#pragma once

// KeyDepository (scripts/key_depository.gd), the Star Cathedral key
// depository's rules, engine-free (items/player lane module IP1): the eight
// pillars, one per key zone, each taking 250 keys; a pillar's count, its
// vid, the deposit test, one key into a pillar (the eighth full pillar
// empties them all and opens the Cathedral for 20 minutes), /opensc,
// /closesc, the window's end, the deposit tooltip, a zone typed by a player
// and the key a mission's portal takes.
//
// The tables are native (`tables()` equals the script's constants; the
// verifier holds them to it). The state stays the caller's: the script
// passes in what it reads from its autoloads --
//   shared     EschatonState.shared() (a Godot game's Eschaton: its server's)
//   counts     the Dictionary numused reads: EschatonState.counts when
//              shared, else PlayerStats.depository (null: no PlayerStats)
//   keys       PlayerStats.keys (null: no PlayerStats)
//   until      EschatonState.open_until when shared, else
//              PlayerStats.sc_open_until (null: no PlayerStats)
//   open       sc_open()
//   now        KeyDepository.now(), the Unix clock
// -- and writes back what these answer (a new sc_open_until). Dictionaries
// handed in are changed in place where the script changes them.
// Where the script would stop on a GDScript type error (a count or held key
// that int() refuses) these answer null with nothing changed, and the
// script answers instead (player_stats_values.h). Script reference: key_depository.gd's
// _*_script functions (BARSTEAK_GLUE_NATIVE=0); tools/key_depository_native_verify.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class KeyDepositoryRules : public godot::RefCounted {
	GDCLASS(KeyDepositoryRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// ZONE_NAMES, MISSION_ZONE, KEYLESS_MISSIONS, PILLARS, TOTAL_USES,
	// MAX_HELD, SC_OPEN_SECONDS, VID_OPEN, VID_DONE and the three events
	static godot::Dictionary tables();
	static godot::String zone_name(int64_t zone);
	// the PILLARS row [object id, zone, captured count], [] for none
	static godot::Array pillar(int64_t object_id);
	static int64_t zone_of(int64_t object_id);
	static godot::Array pillar_zones();
	// the object's box in Eschaton's INTERACTABLES rows ([id, _, Rect2, ...]),
	// Rect2() for none; null for a row the script could not read
	static godot::Variant rect_of(const godot::Array &interactables, int64_t object_id);
	// the key zone opening `map_id`'s portal, -1 for none; `map_mission` is
	// MissionScore.MAP_MISSION, `derelict_zone` DerelictPortal.portal_zone()
	static int64_t portal_zone(const godot::String &map_id, const godot::Dictionary &map_mission, int64_t derelict_zone);
	// a zone as a player types it ("graveyard", "elite strands", "17"), -1
	static int64_t zone_from_text(const godot::String &text);

	static godot::Variant held(int64_t zone, const godot::Variant &keys);
	static godot::Variant numused(int64_t object_id, bool shared, const godot::Variant &counts);
	static godot::Variant complete(int64_t object_id, bool shared, const godot::Variant &counts);
	static godot::Variant filled_count(bool shared, const godot::Variant &counts);
	static godot::Variant all_complete(bool shared, const godot::Variant &counts);
	static bool sc_open(bool shared, bool always_open, const godot::Variant &until, double now);
	static int64_t sc_seconds_left(bool shared, bool always_open, const godot::Variant &until, double now);
	static godot::Variant vid_for(int64_t object_id, bool open, bool shared, const godot::Variant &counts);
	// deposit's test: a pillar, a PlayerStats (keys not null), the Cathedral
	// shut, the pillar not full, a key of its zone held
	static godot::Variant deposit_allowed(int64_t object_id, bool open, bool shared, const godot::Variant &counts,
			const godot::Variant &keys);
	// one key into the pillar: `depository` (PlayerStats.depository, null for
	// none) is written; [event, new sc_open_until or null], or null
	static godot::Variant record_deposit(int64_t object_id, bool shared, const godot::Variant &counts,
			const godot::Variant &depository, double now);
	// /opensc: [event ("" refused), new sc_open_until or null]
	static godot::Array fill_all(bool open, bool shared, const godot::Variant &depository, double now);
	// /closesc: false, or the new sc_open_until (0.001)
	static godot::Variant shut(bool has_stats, bool always_open, bool shared, bool open);
	// tick: the window is over and the Cathedral shuts now
	static bool tick_closes(bool shared, bool always_open, const godot::Variant &until, bool open);
	// DepositInteractElement's tooltip rows ({kind, text, color}), or null
	static godot::Variant tooltip_rows(int64_t object_id, bool shared, const godot::Variant &counts,
			const godot::Variant &keys);
};
