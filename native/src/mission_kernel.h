#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <array>
#include <unordered_map>
#include <vector>

// The ETL encounter controllers' hot helpers (game/scripts/missions/*.gd,
// the r4 sessions ported to GDScript), in native code (USER-STATED
// 2026-10-26: "Port everything. Like I said."). MEASURED per controller
// (world_native_verify's rooms, M3): jungle boss 0.90 ms a step, city boss
// 0.87, jungle mid 0.51, forest boss 0.47, city mid 0.37, lab mid 0.31; in
// the jungle most of it is _platform_index (a slab_key string built for every
// platform, 16 us a skitter) and _sync_actor (70 a step).
//
// Each method mirrors the GDScript function named beside it, on the
// controller's own dictionaries and arrays (doubles, as the GDScript keeps
// them); the GDScript is the reference (tools/world_native_verify).
class MissionKernel : public godot::RefCounted {
	GDCLASS(MissionKernel, godot::RefCounted)

	// CityMission.Grid's cells, by grid object (they never change once built)
	struct BoxGrid {
		std::unordered_map<int64_t, std::vector<std::array<double, 4>>> cells;
	};
	mutable std::unordered_map<uint64_t, BoxGrid> grids;
	const BoxGrid &grid_of(godot::Object *grid) const;

protected:
	static void _bind_methods();

public:
	// JungleCommon.slab_key(p) == slab_key(q) for some q in `platforms`
	// (_platform_index).
	bool has_slab(const godot::Array &platforms, const godot::Array &p) const;
	// JungleCommon._platform_of
	godot::Variant platform_of(const godot::Array &platforms, const godot::Dictionary &protected_platforms, double x,
			double y, double pad) const;
	// JungleCommon._sync_actor's decision and row update: [x, y, dt_ms] for
	// _w_move, or [] when nothing is sent.
	godot::Array sync_actor(godot::Dictionary row, double at, const godot::Variant &interval) const;
	// CityMission.Controller.cargo_step's settling of every crate, in its
	// order (positions and fall speeds written as it goes); per crate
	// [crate, pose, event (0 none, 1 cargo_fall, 2 cargo_landed), y] for the
	// GDScript's pose() and emit(), which nothing in the loop reads.
	godot::Array city_cargo_step(const godot::Dictionary &actors, godot::Object *fixed_grid, double dt) const;
	// LabMidMission.Controller.bullet_hit
	bool lab_bullet_hit(const godot::Array &surfaces, const godot::Array &start, const godot::Array &end) const;
	// ForestMission.Controller.platforms_step's rise of every platform (in
	// `actors.values()` order): positions written as it goes; per platform
	// [row, accelerated now, removed (BLOCKED)] for the GDScript's emit(),
	// remove() and platform_boxes, in the same order.
	godot::Array forest_platforms(const godot::Dictionary &actors, const godot::Dictionary &r, double time) const;
	// ForestMission.Controller.ground up to `resolve_embedded`: the walk,
	// the fall, the landing on the solids or a rising platform (riding it),
	// the ceiling; `a` written as it does. Returns the actor's grounded flag
	// before the step (was_grounded).
	bool forest_ground(godot::Dictionary a, double dt, const godot::Array &solids, const godot::Array &platform_boxes,
			const godot::Dictionary &actors) const;
	// Whether a pos/size box overlaps any solid (resolve_embedded's first
	// test, Controller._overlaps).
	bool forest_embedded(const godot::Array &pos, double w, double h, const godot::Array &solids) const;
	// actors_step's falling sweep: the first contact (ForestMission.swept_box)
	// over every box, -1 for none.
	double forest_sweep(const godot::Array &start, const godot::Array &end, const godot::Array &size,
			const godot::Array &boxes) const;
	// LabHardMission._step_bullets' sweep: the first contact
	// (LabHardMission.swept_hit) over every [objid, box] row, INF for none.
	double lab_sweep(double x, double y, double tx, double ty, const godot::Array &rows, double radius) const;
	// CityMission.Controller.step's boxes for one sub-step, in actors order:
	// [solid grid entries ([cargo box, id]), the cargo boxes (the same
	// arrays), the carts' boxes, platform grid entries ([cart box, 0])].
	godot::Array city_boxes(const godot::Dictionary &actors) const;
	// CityMission.Controller.step's wire pass: the moves and facings it emits
	// (appended to the controller's `events` as emit() writes them).
	void city_wire(godot::Object *controller) const;
	// CityMission.Controller.target(a, distance): the nearest player's
	// centre (ties to the lower key), null when none is within `distance`.
	godot::Variant city_target(const godot::Dictionary &players, const godot::Dictionary &a, double distance) const;
};
