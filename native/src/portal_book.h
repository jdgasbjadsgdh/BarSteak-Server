#pragma once

// retail_game.gd's mission instances and portals, engine-free (helper A,
// module A5): the bookkeeping of `portals` (portal key -> {"instance",
// "mission", "opened_at", "closes_at", "entered", "entrance"[, "gate",
// "wiped"]}), of the rooms left empty, of keys and of run seeds.
//  * portal_holds      _portal_holds: an open portal keeps its instance's rooms
//  * empty_rooms       _close_empty_rooms: the rooms to close now
//  * hub_kept          _hub_kept
//  * portal_expired, portal_open, portal_enter   _instance_for's portal rules
//  * instance_portals, mark_wiped, clear_wiped   the portals of an instance
//  * held_keys, spend_key   _held_keys, _spend_key
//  * left_mission      _left_mission's record
//  * set_instance_seed, new_run_seed   _set_instance_seed, _new_run_seed
// The script keeps the rooms, the sends, the gates and the log. Null where
// the script would stop on a GDScript type error; it answers then, and
// nothing has been changed. Script references: the `_*_script` functions in
// retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class PortalBook : public godot::RefCounted {
	GDCLASS(PortalBook, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t SEEDS_KEPT = 4096;
	static int64_t instance_of(const godot::String &key);
	static bool boss_portal(const godot::String &mission);
	// `override` > 0: every portal's capacity (a test setting)
	static int64_t capacity(const godot::String &mission, int64_t override);
	static godot::Variant portal_holds(const godot::Dictionary &portals, int64_t instance, int64_t now, int64_t capacity_override);
	static bool hub_kept(const godot::String &key, const godot::Dictionary &locations, bool close_hubs);
	// the room keys to close, in order
	static godot::Variant empty_rooms(godot::Dictionary rooms, const godot::Dictionary &locations, const godot::Dictionary &remote_locations,
			const godot::Dictionary &portals, const godot::Dictionary &hub_holds, int64_t now, bool portal_keys, bool close_hubs, int64_t capacity_override,
			int64_t empty_ms);
	// "" still open; "timer" | "full": it closes now
	static godot::Variant portal_expired(const godot::Dictionary &portal, int64_t now, int64_t capacity);
	static godot::Dictionary portal_open(int64_t instance, const godot::String &mission, int64_t now, int64_t closes_at, const godot::String &entrance, int64_t gate);
	// [instance, entered, closes_at, full]
	static godot::Variant portal_enter(godot::Dictionary portal, int64_t now, bool untimed, int64_t capacity, int64_t crowd, int64_t crowd_ms);
	static godot::Variant instance_portals(const godot::Dictionary &portals, int64_t instance);
	// the keys of the portals marked
	static godot::Variant mark_wiped(godot::Dictionary portals, int64_t instance);
	static godot::Variant clear_wiped(godot::Dictionary portals, int64_t instance);
	static godot::Variant held_keys(const godot::Dictionary &character, int64_t zone);
	static godot::Variant spend_key(godot::Dictionary character, int64_t zone);
	// 0 not a leaving; 1 a dead player's trip back; 2 left (first time); 3 left again
	static godot::Variant left_mission(godot::Dictionary mission_damage, const godot::Dictionary &rooms, const godot::Variant &id, const godot::String &from_key,
			const godot::String &to_key, bool dead);
	// whether the seed changed
	static godot::Variant set_instance_seed(godot::Dictionary seeds, int64_t instance, int64_t run_seed);
	static int64_t new_run_seed(int64_t random);
};
