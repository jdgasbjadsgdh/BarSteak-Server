#pragma once

// Lane MA (port-missions-a), module MA12: the map-specific halves of the
// event dispatch, CityMission.apply_extra (city.gd) and
// ForestMission.apply_extra (forest.gd), in native code: how a controller's
// create, remove, cart path, motion path, platform push, boss death, sound
// and victory become WorldHost calls (the props a created object carries, its
// lifetime and hit points, which deaths drop supplies, the removal reasons).
//
// Each reads the event and the mission's own tables, changes the mission's
// `created`, `retired` and `phase` as the script does, and answers
// [handled, effects], the WorldHost calls in order:
//   [CREATE, id, props]  [DESTROY, id, reason]  [DROP_SUPPLY, map, feet]
//   [SET_PROPS, id, values]  [SOUND, id, name]  [VICTORY]
//   [WORLD_SOUND, name]  [DAMAGE_NUMBER, id, value]
// Where the script would stop on a type error it answers null before it
// changes anything, and the script (_apply_extra_script) answers, error and
// all (tools/mission_extras_native_verify).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/variant.hpp>

class MissionExtras : public godot::RefCounted {
	GDCLASS(MissionExtras, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	enum Effect {
		CREATE = 0,
		DESTROY = 1,
		DROP_SUPPLY = 2,
		SET_PROPS = 4,
		SOUND = 6,
		VICTORY = 7,
		WORLD_SOUND = 8,
		DAMAGE_NUMBER = 10,
	};

	godot::Variant city_extra(const godot::Variant &mission, const godot::Dictionary &e) const;
	godot::Variant forest_extra(const godot::Variant &mission, const godot::Dictionary &e) const;
	// MA14: CityMission.objects()'s tables past their loading:
	// _apply_normal_rules (the normal Vanquished's stats over r4's) and the
	// terrain's solids (but the barricades) and ledges in id order. True when
	// done; null, with nothing changed, where the script would stop on a type
	// error (the script then does it).
	godot::Variant city_normal_rules(const godot::Variant &mission) const;
	godot::Variant city_solids(const godot::Variant &mission) const;
	// MissionAdapter.reason_code
	static int64_t reason_code(const godot::String &reason);
};

