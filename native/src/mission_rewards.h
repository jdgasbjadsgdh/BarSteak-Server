#pragma once

// retail_game.gd's mission-reward helpers, engine-free: the damage-weighted
// callout pick (callout_pick), the per-credit damage tally (_tally_damage's
// bookkeeping), the death-XP record (_death_xp_paid) and a character-stat
// increment (_charstat_add). The script keeps its bodies as the reference
// (*_script, BARSTEAK_GLUE_NATIVE=0) and the roll, the records and the
// constants.
//
// Module 27, the score bookkeeping: the account's deeds (_deeds), a level-up's
// UC (_level_uc), a boss win's award for each player in the room
// (_complete_mission's per-player body: _award_all) and the score sheet of
// the ShowCharScore overlay (show_score's sums: _score_sheet, with _death_xp).
// `tables` carries the script's authored tables: {zones: MISSION_ZONE,
// custom: CUSTOM_MISSION_ZONE, levels: MissionScore.LEVEL_XP, zone_score:
// MissionScore.ZONE_SCORE, zone_flag: CHARSTAT_ZONE, max_xp: MAX_XP,
// bonus_gear / bonus_all / bonus_elite: SCORE_BONUS_*}. Where the script
// itself would stop on a GDScript type error (a typed Dictionary given
// something else, int() of an array ...), these answer null and change
// nothing, and the script answers as before.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class MissionRewards : public godot::RefCounted {
	GDCLASS(MissionRewards, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// The player whose share of damage squared covers `roll` (0..1), ids in
	// ascending order; 0 with no damage.
	static int64_t callout_pick(const godot::Dictionary &damage, double roll);
	// mission_damage[key].damage[id] += amount (a new {damage, called} entry
	// for a new key); nothing for amount <= 0 or an empty key.
	static void tally(const godot::Dictionary &mission_damage, const godot::String &key, int64_t id, int64_t amount);
	// simulator.death_xp_given = {charid, xp: max(final, the revived XP of
	// this character)}; death_xp_revived is consumed.
	static void death_xp_paid(const godot::Dictionary &simulator, const godot::Dictionary &props, int64_t final_xp);
	// charprops.stats' `stat` row += amount (a new row when absent).
	static godot::Dictionary charstat_add(const godot::Dictionary &charprops, int64_t stat, int64_t amount);

	// AccountProgress.deeds: 1 | 1 << ZoneType of every mission counted above 0.
	static godot::Variant deeds(const godot::Dictionary &counts, const godot::Dictionary &tables);
	// +UC for the levels gained from `before` to `after`, put in `character`'s
	// accountprops (UcExchange.level_reward); the UC added.
	static godot::Variant level_uc(const godot::Dictionary &character, int64_t before, int64_t after, const godot::Dictionary &tables);
	// A boss win for every [id, character] of `entries`: the characters are
	// changed in place (counts, XP, level, the zone charStat, the account's
	// score, a level-up's UC); per entry {row, level_uc}, `row` as
	// _complete_mission's out. Null (nothing changed) where the script would
	// stop on any of them.
	static godot::Variant award_all(const godot::Array &entries, const godot::String &mission, int64_t zone, int64_t points, int64_t cap,
			const godot::Dictionary &tables);
	// show_score's sums for the shell `props` (props.score is set): {base,
	// bonuses, final, before, after, deeds}; `tiers`: each equipped item's tier.
	static godot::Variant score_sheet(const godot::Dictionary &props, const godot::Dictionary &simulator, const godot::Array &tiers, bool award,
			const godot::Dictionary &tables);
};
