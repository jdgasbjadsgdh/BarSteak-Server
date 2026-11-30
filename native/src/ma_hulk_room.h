#pragma once

// Lane MA (port-missions-a), module MA4: game/scripts/missions/hulk_mid.gd's
// room session (r4's hulk_mid session.py) in native code: the world tick's
// 60 Hz slices, the conduits' volleys, the plasma lasers, the mini-Seekers'
// chase and trails, the Seekers' moves against the walls, fans and deaths,
// hits on conduits, minis and Seekers, the client's own destroys, and the
// victory. It reads and changes the mission's own Dictionaries and Arrays
// (actors, traps, fans, retired, counts, the controller's bosses) and its
// room_time / next_id / phase / tick_solids, as the script does, and returns
// the WorldHost calls in their order as effects for the script to make:
//   [CREATE, id, props]  [DESTROY, id, reason]  [DROP_SUPPLY, feet]
//   [MOVE_TO_MP, id, xmp, ymp, ms]  [SET_PROPS, id, values]
//   [ANIM, id, anim, ms]  [SOUND, id, name]  [VICTORY]
// (the host only receives these: nothing it does is read back). The
// script's functions stay the reference (BARSTEAK_GLUE_NATIVE=0;
// tools/hulk_room_native_verify).
//
// r4's units: mPixel (256 per client px) and seconds.

#include "ma_hulk_controller.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class HulkRoom : public godot::RefCounted {
	GDCLASS(HulkRoom, godot::RefCounted)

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
	};

private:
	// one call's view of the mission (its containers are shared)
	struct Room {
		godot::Variant mission;
		godot::Dictionary actors, traps, fans, retired, counts, objects_mp, dynamic_templates, entities, scene;
		godot::Array fixed_solids, tick_solids;
		double room_time = 0.0;
		int64_t next_id = 0;
		godot::String phase;
		godot::Rect2 bounds_mp;
		bool has_host = false;
		HulkController *controller = nullptr;
		godot::Array effects;
	};
	void load(Room &r, const godot::Variant &mission) const;
	void save(Room &r) const;

	godot::Dictionary templ(Room &r, const godot::String &vid) const;
	int64_t create(Room &r, const godot::String &vid, const godot::Array &pos, const godot::Dictionary &changes) const;
	void retire(Room &r, int64_t oid, int64_t reason, bool native) const;
	void sync(Room &r, godot::Dictionary row) const;
	int64_t laser(Room &r, const godot::Array &pos, double angle, int64_t damage) const;
	void boss_death(Room &r, int64_t oid) const;
	void action(Room &r, const godot::Dictionary &e) const;
	void publish_seeker_hp(Room &r, int64_t oid) const;
	void step_traps(Room &r) const;
	void step_actors(Room &r, const godot::Dictionary &players, double dt) const;
	void victory(Room &r) const;

protected:
	static void _bind_methods();

public:
	// HulkMidMission._rect_mp, .sweep, ._motion
	static godot::Array rect_mp(const godot::Dictionary &p);
	static double sweep(const godot::Array &start, const godot::Array &end, const godot::Array &size,
			const godot::Array &rect);
	static godot::Array motion(const godot::Array &pos, const godot::Array &vel, const godot::Array &size, double dt,
			const godot::Array &blockers);
	// WorldData.ints
	static godot::Variant ints(const godot::Variant &value);

	// objects() past the roll (MA15): the conduits' 800 hp and first shot,
	// the walls as the fixed solids (and this tick's), the room's bounds, and
	// the objects in id order. Null, with nothing changed, where the script
	// would stop on a type error (the script then does it).
	godot::Variant setup(const godot::Variant &mission) const;
	// step()'s bootstrap past its new controller (MA13): each Seeker created
	// where the controller holds it, the first stage's damage to go as its
	// hit points, and its actor row. Null when the controller is not a
	// HulkController (the script creates them then).
	godot::Variant bootstrap(const godot::Variant &mission, godot::Object *controller) const;
	// step()'s part after the players and the bootstrap: the controller's
	// players, the opening volley, the 60 Hz slices, the victory. Null when
	// the controller is not a HulkController (the script steps then).
	godot::Variant room_step(const godot::Variant &mission, godot::Object *controller, const godot::Dictionary &plist,
			double dt) const;
	// _step_actors(dt) with the controller's players (the EGY run's minis too)
	godot::Array step_actors_effects(const godot::Variant &mission, const godot::Dictionary &players, double dt) const;
	// on_damage / on_native_destroy past their `_host = host`; null when the
	// controller is neither null nor a HulkController (the script answers)
	godot::Variant damage(const godot::Variant &mission, godot::Object *controller, int64_t oid, int64_t dealt) const;
	godot::Variant native_destroy(const godot::Variant &mission, godot::Object *controller, int64_t oid, int64_t reason) const;
};

