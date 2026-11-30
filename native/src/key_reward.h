#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

// Keys for a boss kill. USER-REQUESTED 2026-11-10: "the top 5 players on the
// callout leaderboard get keys. It'll send a message (before the callout
// message) about who has gotten keys. For example, if my username is Hashem,
// and I'm the only one who got keys, then it'll say Hashem was granted keys!
// if my friend swagdood was also granted keys, it'll say. swagdood and Hashem
// were granted keys! or swagdood, kiwis, and Hashem were granted keys!. Also,
// if someone does less than 1000 damage in a map, they cant get keys no
// matter what."
//
// USER-REQUESTED later the same day (the minimum is per map, strictly
// over): "Remove chest keys so that only the top 5 damagers who did over 1k
// damage get the chest. Also, a caveat to the rule. It should be over 100
// damage in efb and eff, 300 in efc and evq, 500 in eub and est, and 1000 in
// egy and etl" -- and "No, just keys": the rest of a boss chest stays for
// everyone. The minimums are KEY_DAMAGE_MINIMUM (key_reward.cpp), one table.
//
// The callout leaderboard is the mission's damage tally (retail_game.gd
// mission_damage: every hit a player landed in the mission, all its rooms,
// not just the boss) over the players still in the mission when the boss
// dies -- the same players and numbers the callout is drawn from. Ranked by
// damage, most first (ties: the lower client id first, the order they
// joined the server). The first TOP of that ranking get keys, less anyone
// not over the mission's minimum; such a player does not let the next one in.
//
// Not in any capture: the live server's own key grant. MEASURED there, keys
// came only out of boss chests (research/docs/KEY_DEPOSITORY.md "Keys"), and
// no recording holds a "granted keys" chat line (the Star Cathedral
// recorder's 54 announcement lines are callouts, portal openings and the
// Cathedral's opening). The client has no "granted" string (strings, Mac
// 1.14.6), so the line is the server's. INFERRED: the names in leaderboard
// order. The keys themselves (since 2026-11-10 afternoon) are the boss
// chest's old key roll for each winner, thrown out of the chest
// (retail_game.gd _grant_keys, MissionChests.roll_keys); zone(),
// per_winner(), add_keys() and held() below are the first version's and
// unused by the server now.
class KeyReward : public godot::RefCounted {
	GDCLASS(KeyReward, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// How many of the leaderboard's top get keys (5).
	static int64_t top();
	// The damage a player must be strictly over, in the whole mission, to
	// earn keys there: KEY_DAMAGE_MINIMUM's row for `mission` (the
	// MissionScore.mission_key of the boss's map: efb, eff, efc, evq, eub,
	// est, egy, etl -- a full run and its standalone boss map alike), else
	// default_minimum().
	static int64_t minimum_damage(const godot::String &mission);
	// Every mission the table does not name (1000).
	static int64_t default_minimum();
	// Keys each winner gets (1, INFERRED).
	static int64_t per_winner();
	// The callout leaderboard: `damage` {client id -> damage dealt} as ids,
	// most damage first, ties by the lower id.
	static godot::PackedInt64Array ranking(const godot::Dictionary &damage);
	// Who gets keys: the first top() of ranking() that dealt more than
	// `minimum` (minimum_damage), in leaderboard order.
	static godot::PackedInt64Array winners(const godot::Dictionary &damage, int64_t minimum);
	// The chat line naming them, in the user's own form: "A was granted
	// keys!", "A and B were granted keys!", "A, B, and C were granted keys!"
	// (a serial comma from three names on). "" for nobody.
	static godot::String announcement(const godot::PackedStringArray &names);
	// The key a win gives: the mission's portal key (`portal_zone`,
	// KeyDepository.portal_zone) when it takes one; else, for a mission
	// whose portal is free (EFB, EFF: `keyless`), one of its boss chest's
	// keys drawn by weight from `mix` {ZoneType -> weight}
	// (MissionChests.KEY_MIX) with `roll` in [0, 1); else -1, no keys (the
	// Star Cathedral, which gives its callout an unbound key instead, and
	// the Hive).
	static int64_t zone(int64_t portal_zone, bool keyless, const godot::Dictionary &mix, double roll);
	// A copy of `character` holding `n` more keys of `zone`
	// (accountprops.progress.keys), clamped to 0..20 as the client clamps
	// every zone (PlayerCharacter::PlayerCharacter, applyBoost STAT_KEY).
	static godot::Dictionary add_keys(const godot::Dictionary &character, int64_t zone, int64_t n);
	// Keys of `zone` `character` holds.
	static int64_t held(const godot::Dictionary &character, int64_t zone);
};
