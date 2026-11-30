#pragma once

// Lane MA (port-missions-a), module MA9: the Elite Strands rooms' fauna rolls
// (game/scripts/missions/jungle_mid.gd and jungle_boss.gd objects(): r4's
// JungleMidPack / JungleBossPack.rolled_world) in native code.
//   mid_roll: the fixed room with its pincer pairs, stone pushers, hives and
//     skitters rolled on the platforms (the entrance's slab and its first step
//     kept clear);
//   boss_roll: the CreateWorld room with pincers, hive clusters, skitters and
//     the eye worms rolled in.
// Plus JungleRoom.platform_slabs. Engine-free: the maps' tables in, the rolled
// objects and the rooms' fauna lists out, with the scripts' draws, ids,
// orders and types (tools/jungle_pack_native_verify). The scripts' bodies stay
// the reference (_objects_script, BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class JunglePack : public godot::RefCounted {
	GDCLASS(JunglePack, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Array platform_slabs(const godot::Dictionary &objects_by_id, const godot::String &vid);
	// {run_objects, protected_platforms, pack_pincers, pushers, pack_hives, pack_skitters}
	static godot::Dictionary mid_roll(const godot::Dictionary &scene, const godot::Dictionary &entities,
			const godot::Dictionary &templates, const godot::Dictionary &dynamic, int64_t seed_value,
			const godot::Array &rolled_vids);
	// {run_objects, run_pincers, run_hives, run_skitters, run_worms}
	static godot::Dictionary boss_roll(const godot::Array &items, const godot::Dictionary &templates,
			const godot::Dictionary &P, const godot::Dictionary &fauna, int64_t seed_value, const godot::Array &room_vids);
};
