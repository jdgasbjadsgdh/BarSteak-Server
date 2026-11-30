#pragma once

// retail_game.gd's shell death and revival, engine-free (helper A, module
// A4): what happens to a character's record when its shell falls or comes
// back. Each changes `character` in place, as the script does, and the script
// then saves it (StarBreakServer.set_character) and tells the player.
//  * spark_pos           where the Spark appears: the fallen shell's box
//  * become_spark        _become_spark: the shell kept aside for this mission
//  * max_health          _max_health: the health a returning shell starts with
//  * restore_shell       _restore_shell: the shell kept aside comes back
//  * shell_lost          _shell_lost's record: the shell kept as lost
//  * revive_lost         _revive_lost: a lost shell comes back (/revive)
//  * retire_shell_aside  _retire_shell_aside: a Toaster's set-aside shell
//  * put_account_score, account_score_stale   _put_account_score,
//                        _sync_account_score's test
//  * level_check         _sync_level: whether the client's level is corrected
// Null where the script would stop on a GDScript type error; it answers then,
// and nothing has been changed. Script references: the `_*_script` functions
// in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/vector2.hpp>

class ShellFate : public godot::RefCounted {
	GDCLASS(ShellFate, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t LEVEL_CHECK_MS = 3000;
	static godot::Dictionary spark_pos(const godot::Vector2 &net_feet, const godot::Vector2 &body);
	// `player_max`: the avatar's max_health, 0 without an avatar
	static godot::Variant become_spark(godot::Dictionary character, bool has_player, int64_t player_max, const godot::Vector2 &net_feet, const godot::Vector2 &body);
	// `player_max`: the avatar's max_health, 0 without one or while it is downed
	static godot::Variant max_health(const godot::Dictionary &character, int64_t player_max);
	// true: saved by the caller; false: nothing to bring back
	static godot::Variant restore_shell(godot::Dictionary character, bool was_down, bool refresh, int64_t player_max);
	// the character's simulator record, for the caller's score bookkeeping
	static godot::Variant shell_lost(godot::Dictionary character, bool has_player, int64_t player_max, const godot::Vector2 &net_feet, const godot::Vector2 &body,
			int64_t default_type);
	static godot::Variant revive_lost(godot::Dictionary character);
	// [] nothing to do; [active type, aside type, "active" | "bay"]
	static godot::Variant retire_shell_aside(godot::Dictionary character);
	static godot::Variant put_account_score(godot::Dictionary character, int64_t total, int64_t deeds);
	static godot::Variant account_score_stale(const godot::Dictionary &character, int64_t total, int64_t deeds);
	// after the 3 s gate: true to send the account's XP again (at most 3 times a value)
	static godot::Variant level_check(godot::Dictionary check, const godot::Variant &client_level, int64_t xp, int64_t level);
};
