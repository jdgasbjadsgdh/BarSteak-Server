#pragma once

// Lane MA (port-missions-a), module MA6: game/scripts/missions/forest.gd's
// Pack._generate (r4's fireforest scene.py: the seeded rooms) in native code.
// MID: a stepped forest floor or an underground cave rising to the Goblin
// Master's cliff, the gate and the portal. BOSS: four rock pillars (two of
// them high) and a perch over goblin-spawner floors, columns with ragged
// profiles, some cut through, the exit bay and the Goblin Mother's pillar.
// Then r4's terrain shell: full collision solids, and only the ground's edge
// cells drawn as tile walls.
//
// Engine-free: the map's dynamic templates in, the room's templates and scene
// out, with the same RandomNumberGenerator draws, the same ids and the same
// Dictionary orders as the script (tools/forest_pack_native_verify).
// Pack._generate_script stays the reference (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class ForestPack : public godot::RefCounted {
	GDCLASS(ForestPack, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// {"templates", "scene", "next_id"} for `kind` ("mid" / "boss") and the seed
	static godot::Dictionary generate(const godot::String &kind, int64_t seed_value,
			const godot::Dictionary &dynamic_templates);
};
