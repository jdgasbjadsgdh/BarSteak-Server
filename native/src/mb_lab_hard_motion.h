#pragma once

// The Elite Temple of the Lost boss (game/scripts/missions/lab_hard.gd,
// LabHardMission): its arena mirror and its target lock in native code, lane
// MB module MB6. The adapter asks them every tick (every wall, hand and
// segment position goes through ArenaMotion.position).
//   - LabHardArenaMotion: LabHardMission.ArenaMotion (relative links, lerps,
//     timed legs; the queue of scheduled legs), field for field;
//   - LabHardTargetLock: LabHardMission.TargetLock (r4's DamageTargetLock).
// The pack's templates come in at setup (Pack.tpl reads them by id); the
// boss position is the adapter's own Array, shared as the script shares it.
// Sorts go through the engine's own sort_custom, as the script's.
// Script references: the inner ArenaMotion and TargetLock
// (BARSTEAK_GLUE_NATIVE=0, or a library without these classes);
// tools/lab_hard_motion_native_verify.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>

#include <vector>

class LabHardArenaMotion : public godot::RefCounted {
	GDCLASS(LabHardArenaMotion, godot::RefCounted)

	godot::Dictionary templates;
	int64_t boss_objid = 2;

	godot::Dictionary tpl(int64_t objid) const;
	godot::Array _position(int64_t objid, double now, std::vector<int64_t> visited, const godot::Dictionary &tr) const;
	static bool by_time(const godot::Variant &a, const godot::Variant &b);

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Array, boss_position)
	MB_FIELD(godot::Dictionary, tracks)
	MB_FIELD(godot::Array, queue)
	MB_FIELD(int64_t, seq)

	// ArenaMotion._init(pack, boss): the pack's templates and boss id.
	void setup(const godot::Dictionary &p_templates, int64_t p_boss_objid, const godot::Array &p_boss);
	godot::Array position(int64_t objid, double now, const godot::Variant &visited, const godot::Variant &tracks_in) const;
	godot::Array projected_position(int64_t objid, double when) const;
	void schedule(double when, int64_t objid, const godot::Variant &mv, bool hold);
	void cancel(int64_t objid);
	void retime(int64_t objid, double old_at, double new_at);
	godot::Array due(double now);
};

class LabHardTargetLock : public godot::RefCounted {
	GDCLASS(LabHardTargetLock, godot::RefCounted)

	// the sort's context (close.sort_custom's lambda)
	godot::Dictionary cmp_damage;
	godot::Array cmp_origin;
	bool _closer(const godot::Variant &a, const godot::Variant &b) const;

protected:
	static void _bind_methods();

public:
	MB_FIELD(double, interval)
	MB_FIELD(double, override_chance)
	MB_FIELD(godot::Variant, key)
	MB_FIELD(double, next_check)
	MB_FIELD(godot::Array, damage_events)

	LabHardTargetLock();

	// LabHardMission._dist (Vector2.distance_to)
	static double dist(const godot::Array &a, const godot::Array &b);
	void add_damage(const godot::Variant &who, double value, double at);
	godot::Variant select(const godot::Array &players, const godot::Array &origin, double now, double hand_reach,
			const godot::Ref<godot::RandomNumberGenerator> &rng);
};
