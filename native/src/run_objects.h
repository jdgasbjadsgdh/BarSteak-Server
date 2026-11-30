#pragma once

// A run room's live objects without nodes (lane W, module W13): what
// world_host.gd (WorldHost.objects: create, set_props with its walk-in doors,
// placed marks and hp_answer, destroy, move_to_mp) and world_object.gd
// (setup's defaults, set_props, clear_props, move_to) keep of each object, as
// plain data, and a kernel reply's events applied to it as
// ServerGlue.dispatch_run_events applies them to a WorldHost. For the no-Godot
// server: it rebuilds a retail run world from kernel replies with this.
//
// The store is a Dictionary, changed in place:
//   objects          {id: props}, the live objects in WorldHost.objects' order
//                    (props with WorldData.CLIENT_DEFAULTS, as setup fills them)
//   meta             {id: {encounter_hp, hp_answers, hp_pending, placed,
//                    most_hitpoints, hp_known}}: what the objects keep beside
//                    their props (hp_pending is the retail server's own credit:
//                    retail_game.gd _credit_hit sets it)
//   walk_in_doors    {id: true}: doors walked through, never prompting
//   removed_reasons  {id: reason}, while keep_removed_reasons (the original
//                    client's Destroy reasons, read and cleared by the server)
//   keep_removed_reasons  bool
// dynamic_ids answers the live ids (the rows that carry the defaults; a room's
// static terrain stays sparse). published answers each live object's row as
// retail_game.gd _object_rows_script begins it (its props, damageable
// non-player objects not bound to the world, no Godot-only interactlabel);
// the server's own HP bookkeeping and client laws come after, in its lane.
//
// apply_events answers {handled, created, changed, touched, destroyed,
// deferred, effects}: touched is created and changed in their order, the ids
// FullRun._friendly_environment is asked about, one call each, destroyed [id, props or null] what _note_boss_fall is given,
// effects the events that change no object (sounds, shakes, flashes, titles,
// announcements, NPC lines, damage numbers), deferred the events
// dispatch_run_events hands its fallback (a field of the wrong type), and
// handled false where it hands the whole list back (an entry that is no
// Dictionary). Motion between replies (the move laws) is WorldObjectCore's.
// Engine-free (WorldRoomData's ints and defaults). Ported and held to the
// script: Godot keeps its WorldObjects (tools/run_objects_native_verify runs
// both on the same replies).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/variant.hpp>

class RunObjects : public godot::RefCounted {
	GDCLASS(RunObjects, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Dictionary make_store(bool keep_removed_reasons);
	// WorldHost.begin: the room's fight objects ([{id, props}])
	static void begin(godot::Dictionary store, const godot::Array &fight_objects);
	// ServerGlue.run_props: ints, the client's defaults, a hurting volume an enemy's
	static godot::Dictionary run_props(const godot::Variant &props);
	static godot::Variant create(godot::Dictionary store, int64_t id, const godot::Dictionary &props);
	static void set_props(godot::Dictionary store, int64_t id, const godot::Dictionary &values);
	// WorldObject.set_props alone (not WorldHost.set_props: no walk-in prompt
	// dropped, no placed mark, no hit-point answer): what a reply's snapshot
	// sets on an object it has (FullRun._apply_ops' "set" for a snapshot)
	static void set_object_props(godot::Dictionary store, int64_t id, const godot::Dictionary &values);
	static void clear_props(godot::Dictionary store, int64_t id, const godot::Array &fields);
	static void move_to_mp(godot::Dictionary store, int64_t id, double xmp, double ymp, int64_t dt_ms);
	static void destroy(godot::Dictionary store, int64_t id, int64_t reason);
	static godot::Dictionary apply_events(godot::Dictionary store, const godot::Variant &events, const godot::Dictionary &local_ids);
	// a reply's snapshot (full_run.gd _poll, ServerGlue.reconcile_run_snapshot):
	// every row [id, props] set on its live object (a Cathedral run's first
	// cleared of what it no longer has), created unless the room's static
	// terrain, and every live object not in it destroyed. `replaced`: doors
	// this room replaced (a forest midboss room's), `static_ids`: FullRun
	// _static_id's answers. {handled, touched}: touched the live ids
	// _friendly_environment is asked about, in order.
	static godot::Dictionary apply_snapshot(godot::Dictionary store, const godot::Variant &rows, const godot::Dictionary &local_ids, bool cathedral,
			const godot::Dictionary &replaced, const godot::Dictionary &static_ids);
	// one physics step of every live object (module W14, world_object.gd
	// _physics_process's data part): its lifetime (whole ms, the fraction
	// carried; an object whose lifetime runs out goes, REASON_LIFETIME), its
	// motion law (_advance_motion / _add_time: to, vel, waypoint, elliptical,
	// follow, lerp, sin, relativeto) and its clip running out (_advance_anim).
	// Not here: a projectile blocked by terrain, hurting players, triggers
	// (terrain and players are the server's). {expired: [ids]}
	static godot::Dictionary step(godot::Dictionary store, double dt_ms);
	// a physics frame begins: the objects created from now until its step
	// are not stepped by it, only from the next one (WorldStepper.add's
	// skip_frame: a WorldObject added in a physics frame, by a reply that
	// frame's FullRun.step reads, first steps in the next). Without it, step
	// steps every live object.
	static void begin_frame(godot::Dictionary store);
	// the room's static terrain (module W15: WorldRoom's solid_rects,
	// ledge_rects, solid_polygons, ledge_polygons, as WorldRoomData::partition
	// makes them): with it, step also removes a projectile (blocktype 3, or 4
	// through solids only) that comes into terrain it was not already in
	// (world_object.gd _check_blocked, WorldHost.terrain_overlaps and
	// ledge_top: a one-way platform stops only what comes down onto it), with
	// REASON_BLOCKED, listed in `blocked`. Without it nothing blocks, as a
	// WorldHost without a world room.
	static void set_terrain(godot::Dictionary store, const godot::Array &solids, const godot::Array &ledges, const godot::Array &solid_polygons,
			const godot::Array &ledge_polygons);
	// WorldHost.terrain_overlaps: the terrain `rect` meets, as its keys (as the
	// first query of a physics frame: within step, WorldHost's per-frame boxes
	// of the terrain objects, grown 32 px, are kept from the step's first one)
	static godot::Dictionary terrain_overlaps(const godot::Dictionary &store, const godot::Rect2 &rect, bool solid_only);
	// the trigger objects' players (module W16, world_object.gd _check_trigger):
	// each live object with `trigger` set against each player's box ([key,
	// Rect2] in NetPlayers.all's order, PlayerHurt.box), once per entry;
	// answers [[id, key], ...] in the order on_trigger is called. `sweep`: the
	// deployed main's rule (snap58): a box that went straight through the
	// object since the last check (up to TRIGGER_SWEEP_MAX, 600 px) is in it
	// too. Run it after step, with the players' boxes as they are then.
	static godot::Array check_triggers(godot::Dictionary store, const godot::Array &players, bool sweep);
	static godot::Dictionary dynamic_ids(const godot::Dictionary &store);
	static godot::Dictionary published(const godot::Dictionary &store);
	// Advance the store's copy of a steered law at publication time.
	static bool publish_steered(const godot::Dictionary &props, const godot::Dictionary &meta, godot::Dictionary row);
};
