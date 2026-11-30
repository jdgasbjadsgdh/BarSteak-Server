#pragma once

// Lane MA (port-missions-a), modules MA17-MA21: this lane's missions whole,
// engine-free, for a host without Godot (native/standalone): what the
// GDScript adapters (hulk_mid.gd, city.gd, forest.gd, jungle_mid.gd,
// jungle_boss.gd over scripts/world/mission_adapter.gd) do around the native
// pieces (the packs, controllers, rooms and MissionExtras of MA1-MA16): the
// room's objects from its tables, the bootstrap, each step with the
// players, a player's hit, an object the client ended, a use, and every
// WorldHost call they make, returned as effects in order:
//   [CREATE, id, props]  [DESTROY, id, reason]  [DROP_SUPPLY, map, feet]
//   [MOVE_TO_MP, id, xmp, ymp, ms]  [SET_PROPS, id, values]  [ANIM, id, anim, ms]
//   [SOUND, id, name]  [VICTORY]  [WORLD_SOUND, name]  [SHAKE, magnitude, ms]
//   [DAMAGE_NUMBER, id, value]  [MOVE_TO, id, x, y, ms] (px)  [LEAVE]
//   [GUARD, ids, refusing]: the boss guard's server-only meta on those
//   objects (jungle_boss.gd _sync_boss_guard)
// The host applies them to its own store (a WorldHost in Godot, RunObjects
// without it). The mission's state is the plain form (ma_fields.h): a
// Dictionary of the GDScript mission's fields, which a host may adjust as
// full_run.gd adjusts the script's (normal_rules, the pack's tables).
//
// Inputs, as the GDScript adapters get them:
//   tables   {name: WorldData.load(map, name)} for tables_for(map)
//   world    the room's world document (jungle_boss's objects(world))
//   options  what a run sets on the script's mission before objects():
//            "normal_rules" (city: full_run.gd's vq_run normal-stats)
//   players  {key: {"center": [x, y] (mp), "alive": bool}}; the Elite
//            Strands rooms also need "box": the player's hurt box
//            (PlayerHurt.box: Rect2 in px)
// Held to the GDScript adapters by tools/ma_mission_native_verify (the same
// inputs to both, every WorldHost call compared).

#include "ma_hulk_room.h"
#include "ma_jungle_room.h"
#include "ma_mission_extras.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class MaMission : public godot::RefCounted {
	GDCLASS(MaMission, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	enum Effect {
		CREATE = 0,
		DESTROY = 1,
		DROP_SUPPLY = 2,
		MOVE_TO_MP = 3,
		SET_PROPS = 4,
		ANIM = 5,
		SOUND = 6,
		VICTORY = 7,
		WORLD_SOUND = 8,
		SHAKE = 9,
		DAMAGE_NUMBER = 10,
		MOVE_TO = 11,
		LEAVE = 12,
		GUARD = 13,
	};

	// the WorldData tables each map's objects() loads
	static godot::PackedStringArray tables_for(const godot::String &map);
	// the GDScript constants MaMission carries (ma_mission_data.inc):
	// "jungle_mid.FAUNA", "jungle_mid.ROLLED_VIDS", "jungle_boss.P",
	// "jungle_boss.FAUNA", "jungle_boss.ROOM_VIDS"
	static godot::Variant data(const godot::String &name);
	// the mission's _init and objects(): the room's objects [{id, props}]
	// (empty for a map this does not play)
	godot::Array open(const godot::String &map, int64_t seed, const godot::Dictionary &tables,
			const godot::Dictionary &world, const godot::Dictionary &options);
	godot::Array step(double dt, const godot::Dictionary &players);
	godot::Array damage(int64_t id, int64_t dealt);
	godot::Array native_destroy(int64_t id, int64_t reason);
	godot::Array interact(int64_t id);

	godot::Dictionary get_state() const { return state; }
	godot::String get_map() const { return map; }
	godot::String get_phase() const;
	godot::Object *get_controller() const { return controller.ptr(); }
	int64_t spawn_id() const;
	int64_t exit_id() const;
	godot::Array boss_ids() const;
	godot::Array dynamic_ids() const;
	godot::Array current_targets() const;
	// where the reward chest goes (Vector2.INF: no place yet; null: the
	// adapter has none)
	godot::Variant chest_feet() const;

private:
	godot::String map;
	int64_t seed = 0;
	godot::Dictionary state;
	godot::Ref<godot::RefCounted> controller;
	godot::Ref<godot::RandomNumberGenerator> rng;
	godot::Ref<HulkRoom> hulk_room;
	godot::Ref<MissionExtras> extras;
	godot::Array effects;

	// MissionAdapter.apply: a controller event, map's own first (MissionExtras)
	void apply(const godot::Dictionary &e);
	void apply_all(const godot::Variant &events);
	// MissionAdapter._apply_script (the generic events)
	void apply_generic(const godot::Dictionary &e);
	void add(const godot::Array &list);
	godot::Dictionary templ(const godot::String &vid) const;

	godot::Array open_hulk(const godot::Dictionary &tables);
	void step_hulk(double dt, const godot::Dictionary &players);
	godot::Array open_city(const godot::Dictionary &tables, const godot::Dictionary &options);
	godot::Array open_forest(const godot::Dictionary &tables);
	godot::Array open_jungle(const godot::Dictionary &tables, const godot::Dictionary &world);
	void jungle_players(const godot::Dictionary &players);
	void step_jungle(double dt, const godot::Dictionary &players);
	void sync_boss_guard();
	bool jungle() const { return map == "jungle_mid" || map == "jungle_boss"; }
	godot::Ref<JungleRoomNative> jungle_room;
	godot::Array guard_parts;
	bool city() const { return map == "city_mid" || map == "city_boss"; }
	bool forest() const { return map == "forest_mid" || map == "forest_boss"; }
};

