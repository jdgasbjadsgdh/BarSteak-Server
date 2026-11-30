#pragma once

// The 2D physics the Graveyard's mobs move by (lane W, module G1), without the
// engine: Godot 4.7.1's GodotPhysics2D test_body_motion, ray and shape
// queries, and CharacterBody2D.move_and_slide, ported line for line from the
// engine's source (modules/godot_physics_2d: godot_space_2d.cpp,
// godot_collision_solver_2d(_sat).cpp, godot_shape_2d.*,
// godot_physics_server_2d.cpp _shape_col_cbk; scene/2d/physics:
// character_body_2d.cpp, physics_body_2d.cpp move_and_collide), for the shapes
// the rooms and the mobs have: rectangles and convex polygons, every transform
// a translation (no rotation or scale), so a transform's xform of a vector is
// that vector plus its origin exactly, in float as the engine does it.
//
// What is kept of the engine's server:
//  - Space: the colliders (one shape each: a static body's shape, or a
//    kinematic body's -- AnimatableBody2D, sync_to_physics -- whose new
//    place (set_kinematic) takes effect at the space's step, as
//    GodotBody2D's new_transform does, its linear velocity the move over the
//    step), their collision layers, one-way flags (direction, margin), the
//    collision exceptions;
//  - the broadphase's cull: every collider whose AABB meets the query, in
//    the order they were added (the engine's BVH order is its own; see
//    egy_physics_verify for where that shows);
//  - Body: a CharacterBody2D with one RectangleShape2D, grounded motion.
// Real numbers are godot::real_t (float), as in the engine.
//
// Script reference: the engine itself (tools/egy_physics_native_verify runs
// both on the same rooms and motions).

#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace egyphys {

using godot::real_t;
using godot::Rect2;
using godot::Vector2;

struct Shape {
	enum Type { RECTANGLE = 4, CONVEX_POLYGON = 6 };
	Type type = RECTANGLE;
	Vector2 half_extents; // RECTANGLE
	std::vector<Vector2> points, normals; // CONVEX_POLYGON (normal to next segment)
	Rect2 aabb; // local (GodotShape2D::configure)

	static Shape rectangle(const Vector2 &p_half_extents);
	static Shape convex(const std::vector<Vector2> &p_points);
};

struct Collider {
	int64_t id = 0; // the caller's own
	Shape shape;
	Vector2 origin; // the shape's global transform's origin (body * shape)
	Vector2 body_origin; // the body's transform origin
	uint32_t layer = 1;
	bool one_way = false;
	Vector2 one_way_direction = Vector2(0, 1);
	real_t one_way_margin = 0;
	bool kinematic = false;
	Vector2 linear_velocity; // a kinematic body's, over the last step
	bool enabled = true;
	// kinematic: the place the next step moves it to
	bool pending = false;
	Vector2 pending_body_origin;
	Rect2 aabb_cache; // body * shape xform of the shape's AABB
};

struct MotionResult {
	Vector2 travel, remainder;
	Vector2 collision_point, collision_normal, collider_velocity;
	real_t collision_depth = 0, collision_safe_fraction = 0, collision_unsafe_fraction = 0;
	int collider = -1; // index into Space::colliders
	int64_t collider_id = 0;
	real_t get_angle(const Vector2 &p_up_direction) const;
};

// the moving body's side of a query: its shape, mask, exceptions
struct BodyShape {
	Shape shape;
	Vector2 shape_offset; // the shape's transform in the body
	uint32_t mask = 0;
	std::set<int64_t> exceptions; // collider ids it does not collide with
	int64_t self_id = -1; // a collider that is the body itself (none: -1)
};

class Space {
public:
	std::vector<Collider> colliders;
	real_t last_step = 1.0f / 60.0f; // GodotSpace2D last_step (physics step)
	real_t contact_max_allowed_penetration = 0.3f;
	// tools: the broadphase's order to cull in (collider ids, first first),
	// in place of the order of adding; empty: the order of adding
	std::vector<int64_t> cull_order;
	// tools: when set, test_body_motion writes its steps here
	mutable std::string *trace = nullptr;

	// a body with one shape at `shape_offset` in it; its index
	int add(int64_t id, const Shape &shape, const Vector2 &body_origin, const Vector2 &shape_offset, uint32_t layer, bool one_way,
			real_t one_way_margin, bool kinematic);
	int find(int64_t id) const;
	void remove(int64_t id);
	void set_enabled(int64_t id, bool enabled);
	// a body's collision layer now (CollisionObject2D.collision_layer: a ledge
	// going passable, a generator arming); takes effect at once, as the
	// server's layer change does
	void set_layer(int64_t id, uint32_t layer);
	// a kinematic body's new place: taken at the next step (its first: at once)
	void set_kinematic(int64_t id, const Vector2 &body_origin);
	// GodotSpace2D's step for the kinematic bodies: each takes its new place,
	// its linear velocity the move over `p_step`
	void step(real_t p_step);

	// `server`: the body's transform as the server has it (a kinematic body's:
	// its place at the last step; Body::server_position)
	bool test_body_motion(const BodyShape &body, const Vector2 &server, const Vector2 &from, const Vector2 &motion, real_t margin,
			bool recovery_as_collision, MotionResult *r_result) const;
	// PhysicsDirectSpaceState2D.intersect_ray (bodies, no areas): the hit's
	// collider index, -1 for none
	int intersect_ray(const Vector2 &from, const Vector2 &to, uint32_t mask, const std::set<int64_t> &exclude, bool hit_from_inside,
			Vector2 *r_position, Vector2 *r_normal) const;
	// intersect_shape with a shape at `origin` (+ motion, margin): how many
	// colliders it meets, up to `max_results`
	int intersect_shape(const Shape &shape, const Vector2 &origin, const Vector2 &motion, real_t margin, uint32_t mask,
			const std::set<int64_t> &exclude, int max_results) const;

	// PhysicsDirectSpaceState2D.cast_motion (bodies): the safe and unsafe
	// fractions of `motion` (1, 1: nothing in the way)
	void cast_motion(const Shape &shape, const Vector2 &origin, const Vector2 &motion, real_t margin, uint32_t mask,
			const std::set<int64_t> &exclude, real_t *r_safe, real_t *r_unsafe) const;
	// PhysicsDirectSpaceState2D.get_rest_info (bodies): false for none; the
	// deepest contact's point and normal, and its collider index
	bool rest_info(const Shape &shape, const Vector2 &origin, const Vector2 &motion, real_t margin, uint32_t mask,
			const std::set<int64_t> &exclude, Vector2 *r_point, Vector2 *r_normal, int *r_collider) const;

private:
	void cull_aabb(const Rect2 &aabb, std::vector<int> &r_out) const;
};

// CharacterBody2D (grounded motion) with one rectangle
class Body {
public:
	Vector2 position; // its global transform's origin
	// the server's transform of it (CharacterBody2D is a KINEMATIC body: a new
	// transform is taken at the space's step, the first one at once)
	Vector2 server_position;
	bool server_set = false;
	// the body is placed (set_global_position): the first time, the server
	// takes it at once
	void place(const Vector2 &p_position);
	// the space stepped: the server has the body where it is
	void synced() { server_position = position; server_set = true; }
	Vector2 velocity;
	BodyShape shape;
	Vector2 up_direction = Vector2(0, -1);
	real_t margin = 0.08f;
	int max_slides = 4;
	real_t floor_max_angle;
	real_t wall_min_slide_angle;
	real_t floor_snap_length = 1;
	bool floor_stop_on_slope = true;
	bool floor_constant_speed = false;
	bool floor_block_on_wall = true;
	bool slide_on_ceiling = true;
	enum PlatformOnLeave { ADD_VELOCITY, ADD_UPWARD_VELOCITY, DO_NOTHING };
	PlatformOnLeave platform_on_leave = ADD_VELOCITY;
	uint32_t platform_floor_layers = 0xFFFFFFFF;
	uint32_t platform_wall_layers = 0;

	bool on_floor = false, on_ceiling = false, on_wall = false;
	Vector2 floor_normal, wall_normal, platform_velocity, last_motion, real_velocity;
	int platform = -1; // collider index (platform_rid)
	int64_t platform_id = 0;
	uint32_t platform_layer = 0;
	std::vector<MotionResult> motion_results;
	Vector2 previous_position;

	Body();
	bool move_and_slide(const Space &space, double delta);
	bool is_on_floor_only() const { return on_floor && !on_wall && !on_ceiling; }
	bool is_on_wall_only() const { return on_wall && !on_floor && !on_ceiling; }

private:
	bool move_and_collide(const Space &space, const Vector2 &motion, MotionResult &r_result, bool test_only, bool cancel_sliding,
			bool recovery_as_collision, const std::set<int> *exclude_colliders);
	void move_and_slide_grounded(const Space &space, double delta, bool was_on_floor);
	void apply_floor_snap(const Space &space, bool wall_as_floor);
	void snap_on_floor(const Space &space, bool was_on_floor, bool vel_dir_facing_up, bool wall_as_floor = false);
	bool on_floor_if_snapped(const Space &space, bool was_on_floor, bool vel_dir_facing_up);
	void set_collision_direction(const Space &space, const MotionResult &result);
	void set_platform_data(const Space &space, const MotionResult &result);
};

} // namespace egyphys
