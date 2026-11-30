#pragma once

// Small rules of the world scripts, engine-free (helper B module B5):
//   world_host.gd       without_prompt (a walk-in door carries no interact
//                       prompt), sound_path, holds (a point inside the
//                       room's bounds), the victory chest's rules (a
//                       midboss map, the fallen boss's feet)
//   mission_chest.gd    recorded_spot (a boss chest's measured spot)
//   mission_chests.gd   is_elite, loot_tier
//   world_missions.gd   midboss, final_boss
//   world_run_cache.gd  internal_trip, a room's arrival marker props
//   generated_run.gd    key (a generated run's id)
// The script's own tables (MissionChest.BOSS_SPOTS, WorldMissions.MISSIONS,
// MissionDrops.ROLL_TABLES) are passed in. Where the script would stop on a
// GDScript type error these answer null and it answers instead
// (gds_rules.h). Script reference: the _*_script functions beside each
// (BARSTEAK_GLUE_NATIVE=0); tools/world_rules_native_verify.

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/vector2.hpp>

class WorldRules : public godot::RefCounted {
	GDCLASS(WorldRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// `values` itself when it carries no prompt, else a copy with INTERACT / interact 0
	static godot::Variant without_prompt(const godot::Dictionary &values);
	// "<pack>.<name>" -> res://assets/sfx/<pack>/<name>.ogg ("pc" without a pack)
	static godot::String sound_path(const godot::String &sound_name);
	static bool holds(const godot::Rect2 &bounds, const godot::Vector2 &point);
	// the maps whose victory chest is a midboss's
	static bool chest_mid(const godot::String &map_id);
	// the feet of a fallen enemy that had 1000 hit points or more, else Vector2.INF
	static godot::Variant fallen_feet(godot::Object *fallen);

	static godot::Variant recorded_spot(const godot::String &map_id, bool boss, const godot::Dictionary &spots,
			const godot::Dictionary &roll_tables);
	static godot::Variant is_elite(const godot::String &map_id, const godot::Dictionary &missions, const godot::Dictionary &roll_tables);
	static godot::Variant loot_tier(const godot::String &map_id, bool boss, const godot::Dictionary &missions,
			const godot::Dictionary &roll_tables);

	static bool midboss(const godot::String &map_id);
	static bool final_boss(const godot::String &map_id);

	static bool internal_trip(const godot::String &from_map, const godot::String &to_map);
	static godot::Dictionary arrival_props(const godot::Vector2 &feet);
	static godot::String run_key(const godot::String &map, int64_t run_seed);
};
