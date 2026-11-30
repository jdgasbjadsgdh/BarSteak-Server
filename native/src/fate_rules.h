#pragma once

// retail_game.gd's rules for a fall, a walk-in exit and going Home,
// engine-free (lane R, module R6).
//  * death_plan(id, key, bot, portal_keys, rapid, in_mission, locations,
//      downed, sparks)        _player_died's decision: "bot", "shell_lost",
//      "restore", "spark" or "party_fell"
//  * walk_in(walkins, armed, feet, player_iid)   _walk_in_exits for one
//      player: the walk-in target it enters (its oid; -1 none); `armed`
//      changes as the script's does
//  * walk_in_action(target, exit_rapid)          _enter_walk_in: ["rapid"] or
//      ["travel", destination]
//  * homing_plan(nohome, homing, portal_keys, safe, window, spark, now, key,
//      hp, home_ms, spark_ms)  _start_homing: [] (nothing), ["travel"],
//      ["window"] (the instant window) or ["countdown", entry]
//  * home_window(arrived, now, window_ms)       _home_window
//  * homing_due(homing, locations, now)          _finish_homing: the ids that
//      go Home now, in order; `homing` changes as the script's does
// Null where the script would stop on a GDScript type error; it answers then,
// and nothing has been changed. Script references: the `_*_script` functions
// in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

class FateRules : public godot::RefCounted {
	GDCLASS(FateRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant death_plan(const godot::Variant &id, const godot::String &key, bool bot, bool portal_keys, bool rapid, bool in_mission,
			const godot::Dictionary &locations, const godot::Dictionary &downed, const godot::Dictionary &sparks);
	static godot::Variant walk_in(const godot::Dictionary &walkins, godot::Dictionary armed, const godot::Rect2 &feet, int64_t player_iid);
	static godot::Variant walk_in_action(const godot::Dictionary &target, bool exit_rapid);
	static godot::Variant homing_plan(bool nohome, bool homing, bool portal_keys, bool safe, bool window, bool spark, int64_t now,
			const godot::String &key, int64_t hp, int64_t home_ms, int64_t spark_ms);
	static godot::Variant home_window(const godot::Variant &arrived, int64_t now, int64_t window_ms);
	static godot::Variant homing_due(godot::Dictionary homing, const godot::Dictionary &locations, int64_t now);
};
