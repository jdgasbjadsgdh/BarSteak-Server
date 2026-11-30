#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <vector>

// The Star Cathedral shots' sweeps (SCShot._terrain_ahead, _landing_surface,
// _step_plinko and SCShotPhysics) over the room's walls and the platforms'
// pieces, in native code (USER-STATED 2026-10-25: optimize the rest of the
// game the way the world objects were, in C++). Every shot swept every piece
// in GDScript each step: ~160 us a shot a step with fifty shots up. The
// GDScript stays the fallback and the reference (tools/sc_native_verify).
//
// Floats as the GDScript has them: Vector2/Rect2 components are 32-bit, and
// arithmetic on them is done in doubles before being stored back.
class ScShotKernel : public godot::RefCounted {
	GDCLASS(ScShotKernel, godot::RefCounted)

	struct Surface {
		godot::Rect2 box;
		godot::Rect2 old;
		bool one_way = false;
		int64_t id = 0;
	};
	std::vector<godot::Rect2> solid;
	std::vector<Surface> surfaces;

	// SCShotPhysics.sweep; false: no hit.
	static bool sweep(godot::Vector2 start, godot::Vector2 end, godot::Vector2 size, godot::Rect2 box,
			double &fraction, godot::Vector2 &normal);
	static godot::Vector2 stop_at_face(godot::Vector2 point, godot::Vector2 size, godot::Rect2 box,
			godot::Vector2 normal);
	double roll_velocity(double x, double width, double vx, double top) const;

protected:
	static void _bind_methods();

public:
	// A.SOLID_RECTS (Array of Rect2), once.
	void set_solid(const godot::Array &rects);
	// SCShot._build_surfaces' list: [{id, box, old, one_way}], each time it is built.
	void set_surfaces(const godot::Array &list);
	// _terrain_ahead: [] or [fraction, normal, box, position].
	godot::Array terrain_ahead(godot::Vector2 pos, godot::Vector2 step, godot::Vector2 size, int64_t mask) const;
	// _landing_surface: the top met, or INF.
	double landing_top(godot::Vector2 from, godot::Vector2 to, godot::Vector2 size) const;
	// _step_plinko's motion: [to, velocity, support id (0: none), bounced].
	godot::Array plinko(godot::Vector2 position, godot::Vector2 velocity, godot::Vector2 size, double dt,
			int64_t support) const;
};
