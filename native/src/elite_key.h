#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

// The elite key: the Star Cathedral portal leads a player who holds it to the
// Elite Star Cathedral. USER-REQUESTED 2026-11-10: "Remove the elite star
// cathedral portal from eschaton. Instead, make there be an elite key, and
// whenever a player has it in their inventory, the star cathedral portal that
// they go into will turn into an elite star cathedral". USER-STATED later the
// same day: the key is used up when it opens the Elite Star Cathedral ("Yes,
// used up"); only admins hand it out for now (chests, /give), until the key
// master (2 unbound keys + 10 of each pillar key) exists; "make star
// cathedral drop an unbound key to whoever got callout".
//
// What the key is. In StarBreak a held key is a count per ZoneType in
// AccountProgress.keys, shown in the inventory's KEYS slot (DECOMPILED:
// PlayerCharacter reads the counts, clamped 0..20; applyBoost STAT_KEY 44
// takes a ZoneType subtype; research/docs/KEY_DEPOSITORY.md). The real game
// has no Elite Star Cathedral and no elite or Cathedral key item: the
// captured item catalogue's only keys are 145 Temple of the Lost, 205
// Unknown and 206 Mysterious (all auto-applied into those counts), and the
// client's art has loot-<zone>key for 2-7, 15, 16 only. So the elite key is
// the client's own ZoneType 17 key, "Star Cathedral" in its zoneNames: a
// real key type the client names and counts itself, which no pillar takes
// (the pillars take 2-7, 15, 16) and no chest drops, so nobody holds one by
// accident. Admins: /keys elite <n>, /give key elite [n], /spawn chest key
// elite (the drop is simulator item ITEM_TYPE "Elite Key", auto-applied STAT_KEY
// subtype 17: DISASSEMBLED applyBoost takes any subtype < NUM_ZONE 20).
//
// The unbound key has no client counterpart either (no "unbound" anywhere in
// the client binary). USER-REQUESTED 2026-11-10: "add in unbound keys into the
// key counter in inventory". DISASSEMBLED KeysToolTip::KeysToolTip (Mac 1.14.6,
// 0x1000cfcb0): the inventory's KEYS panel lists, for each ZoneType 0..19 with a
// count above 0 (PlayerCharacter+0x220, from AccountProgress.keys), the label
// enumNames::zoneName(zone) and the count -- text only, no icons, nothing else.
// So the closest real mechanism is a zone's count: the unbound keys are
// ZoneType 0's (ZONE_TUTORIAL, the only zone with no portal, pillar or drop
// that is not a mission's name). The client counts, shows and reports them
// itself (KEYS panel, "+1 <zone> Key" on a STAT_KEY boost, clamped 0..20).
// Its label is the client's zoneNames[0], "Brink"; reading "Unbound" needs the
// compatibility module to point zoneNames[0] (0x1001e39b0, __DATA) at another
// string: a client update. (Before 2026-11-10 22:30 the count was
// character._simulator.unbound_keys; unbound() still adds it, add_unbound()
// folds it in.)
//
// The elite key is spent once its holder is in the Elite Star Cathedral
// (retail_game.gd), with a CreatePlayer, because the client's account report
// (type 129) replaces the server's whole accountprops on every change.
//
// The portal stays one shared mission, as every portal here: whoever enters
// while an instance is open joins it, Elite or not (retail_game.gd
// run_entrance: "whoever joins an open portal goes to that portal's
// entrance"); the first one in decides, Elite if they hold the key. So the
// Elite Star Cathedral shares the Star Cathedral's portal record
// (portal_map). Elite SC itself is the standalone boss map sc_boss_elite
// (r4's variant: game/scripts/sc_arena.gd ELITE); there is no Elite full run.
class EliteKey : public godot::RefCounted {
	GDCLASS(EliteKey, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// ZoneType 17 (enumNames::zoneNames "Star Cathedral").
	static int64_t zone();
	// The elite key's drop item (retail_catalogue.gd registers it).
	static int64_t item_type();
	// A copy of `character` holding `n` more elite keys (n < 0: fewer),
	// clamped to 0..20 as the client clamps every zone (PlayerCharacter).
	static godot::Dictionary add_held(const godot::Dictionary &character, int64_t n);
	// Unbound keys held (ZoneType unbound_zone()'s count).
	static int64_t unbound(const godot::Dictionary &character);
	// The zone the unbound keys are counted in: 0.
	static int64_t unbound_zone();
	// A copy of `character` holding `n` more unbound keys (clamped 0..20, as
	// the client clamps a zone). The client must be told: a CreatePlayer, or
	// a STAT_KEY boost of unbound_zone() (its account report replaces the
	// server's accountprops).
	static godot::Dictionary add_unbound(const godot::Dictionary &character, int64_t n);
	// The Elite Star Cathedral's map.
	static godot::String elite_map();
	// Keys of zone() a character holds (character.accountprops.progress.keys,
	// the original-client server's copy of AccountProgress.keys).
	static int64_t held(const godot::Dictionary &character);
	// The same from {zone: count} (PlayerStats.keys, Godot's own game).
	static int64_t held_by_zone(const godot::Dictionary &keys);
	// Where the Star Cathedral portal takes a player: the Elite Star
	// Cathedral (the Elite run's boss room esc_run@boss for the run's boss
	// room, sc_boss_elite for the Godot sc map, the Elite full run esc_run for
	// the run's first floor) when `keys_held`
	// > 0 and `destination` is the Cathedral's
	// entrance (sc_run, any of its rooms, or the Godot sc map), else
	// `destination` unchanged. Only for a portal entry, never an admin's /map.
	static godot::String destination(int64_t keys_held, const godot::String &destination);
	// The map whose portal record a map uses: the Elite Star Cathedral's
	// (sc_boss_elite, esc_run) is the Star Cathedral's (sc_run), everything
	// else its own.
	static godot::String portal_map(const godot::String &map_id);
	// Whether `map_id` (any room of it) is an Elite Star Cathedral: the boss
	// map sc_boss_elite or the full run esc_run.
	static bool is_elite(const godot::String &map_id);
	// zone() for the /keys and /give names "elite", "elite sc", "elite star
	// cathedral"; -1 for anything else.
	static int64_t zone_alias(const godot::String &text);
};
