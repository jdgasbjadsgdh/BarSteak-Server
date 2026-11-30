#pragma once

// retail_game.gd's room-wide calls, engine-free (lane R, module R12):
// whom /revive all and /tpall move and what they answer, who hears a run's
// line and an encounter's speech, a won mission's zone-complete message,
// and the /quick a login starts with.
//  * fallen(admin, key, locations, players, revivable, downed)
//      _revive_all's players to revive and bring (sorted)
//  * revive_answer(moved, self_revived)       _revive_all's answer
//  * tpall_movers(id, online, placed, remote) _tpall's movers (sorted)
//  * tpall_line(count)                        _tpall's answer
//  * tally_targets(locations, tallies, tally) _run_announcement's listeners
//  * room_targets(locations, key)             _mission_speech's listeners
//  * zone_complete(done)                      _boss_defeated's ZoneComplete
//  * quick_wanted(character, want)            _quick_off for one player:
//      null (unchanged) or the character with its _simulator.quick_mode
// Null where the script would stop on a GDScript type error (except where
// noted, where it means "nothing to do"); the script answers then. Script
// references: the `_*_script` functions in retail_game.gd
// (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class RoomCalls : public godot::RefCounted {
	GDCLASS(RoomCalls, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant fallen(int64_t admin, const godot::String &key, const godot::Dictionary &locations, const godot::Dictionary &players,
			const godot::Dictionary &revivable, const godot::Dictionary &downed);
	static godot::String revive_answer(int64_t moved, bool self_revived);
	static godot::Variant tpall_movers(int64_t id, const godot::Array &online, const godot::Dictionary &placed, const godot::Dictionary &remote);
	static godot::String tpall_line(int64_t count);
	static godot::Variant tally_targets(const godot::Dictionary &locations, const godot::Dictionary &tallies, const godot::String &tally);
	static godot::Variant room_targets(const godot::Dictionary &locations, const godot::String &key);
	static godot::Variant zone_complete(const godot::Dictionary &done);
	static godot::Variant quick_wanted(const godot::Dictionary &character, bool want);
};
