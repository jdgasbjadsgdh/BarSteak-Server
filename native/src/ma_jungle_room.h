#pragma once

// Lane MA (port-missions-a), modules MA10-MA11: the Elite Strands rooms'
// sessions in native code: game/scripts/missions/jungle_common.gd (JungleRoom:
// the fauna and the actor transport) with jungle_mid.gd's session (the
// Swirl: its orbiting rings, transits, ellipses and lunges, eggs, larvae,
// chrysalises and spitters, stone pushers) and jungle_boss.gd's.
//
// As HulkRoom (ma_hulk_room.h): each call reads the mission's own
// Dictionaries and Arrays, changes them as the script does, writes back the
// scalars it moved (room_time, the id counter, the mouth's place...) and
// returns the WorldHost calls in their order as effects:
//   [CREATE, id, props]  [DESTROY, id, reason]  [DROP_SUPPLY, map, feet]
//   [MOVE_TO_MP, id, xmp, ymp, ms]  [SET_PROPS, id, values]  [ANIM, id, anim, ms]
//   [SOUND, id, name]  [VICTORY]  [WORLD_SOUND, name]  [SHAKE, magnitude, ms]
// The scripts' functions stay the reference (BARSTEAK_GLUE_NATIVE=0;
// tools/jungle_room_native_verify). It needs the native controllers
// (ma_jungle_controllers.h); with the script's, the script steps.
//
// r4's units: mPixel (256 per client px) and seconds.

#include "ma_jungle_controllers.h"
#include "mission_kernel.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

// jungle_mid.gd's Orbit (r4's orbits.py): an orbiter's ring, natively. An
// actor row holds its orbit as fields() (a plain Dictionary); the room loads
// one into a JungleOrbit to move it and writes the fields back.
class JungleOrbit : public godot::RefCounted {
	GDCLASS(JungleOrbit, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	double sign = 1.0;
	double radius = 0.0;
	int64_t completed = 0;
	int64_t target = 1;
	int64_t period = 5000;
	double phase = 0.0;
	double hold_until = 0.0;
	double step_mp = 0.0;
	double speed_mp_s = 0.0;
	double period_factor = 1.0;

	void setup(int64_t member, int64_t wave, double born, const godot::Dictionary &config);
	void expand() { target += 1; }
	bool advance(double start, double end);
	bool growing(double at) const { return at >= hold_until && completed < target; }
	godot::Dictionary wire(int64_t parent, double at) const;
	godot::Array position(const godot::Array &mouth) const;
	godot::Dictionary fields() const;
	// the fields back from fields() (the rows keep their orbit as that
	// Dictionary: a Variant holding an object owns it in Godot, not in the
	// standalone compat layer)
	void load(const godot::Dictionary &f);
};

class JungleRoomNative : public godot::RefCounted {
	GDCLASS(JungleRoomNative, godot::RefCounted)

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
	};

	// jungle_mid.gd step() past its players and controller: _prepare (when not
	// yet), the controller's opening (`opened`: it was made this tick), the
	// 60 Hz slices. Null when `controller` is not a JungleMidController.
	godot::Variant mid_step(const godot::Variant &mission, godot::Object *controller, double dt, bool opened) const;
	// on_damage / on_native_destroy past their `_host = host`
	godot::Variant mid_damage(const godot::Variant &mission, godot::Object *controller, int64_t id, int64_t dealt) const;
	godot::Variant mid_native_destroy(const godot::Variant &mission, godot::Object *controller, int64_t id,
			int64_t reason) const;

	// jungle_boss.gd step(), split where the script reads its host's objects
	// (_sync_boss_guard stays in the script): _prepare; then, past the
	// players and the controller, the slices. Null when `controller` is not a
	// JungleBossController.
	godot::Variant boss_prepare(const godot::Variant &mission) const;
	godot::Variant boss_step(const godot::Variant &mission, godot::Object *controller, double dt) const;
	// on_damage up to its _sync_boss_guard, and the defeat check after it
	godot::Variant boss_damage(const godot::Variant &mission, godot::Object *controller, int64_t id, int64_t dealt) const;
	godot::Variant boss_defeat_check(const godot::Variant &mission, godot::Object *controller) const;
	godot::Variant boss_native_destroy(const godot::Variant &mission, godot::Object *controller, int64_t id,
			int64_t reason) const;
};

