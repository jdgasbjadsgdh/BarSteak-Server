#pragma once

// The players' shields on a server without Godot, engine-free (lane R,
// module R36): what retail_player.gd's RetailPlayer does with an original
// client's Ironclad shield and its constructs' shields against a room's
// kernel shots (WorldObjects), as data and actions.
//  * shield_rel(props, tables)   _native_shield: the BOX_SHIELD boxes of the
//      clip the client shows for this report, relative to the feet
//      ([x, y, w, h] in a PackedFloat32Array): its animation (animprops'
//      state at pos of time, scaled to the state's length), else its pose
//      (IroncladPose), mirrored to its facing (PlayerPose's)
//  * shield_rects(rel, feet, construct)   shield_rects: those at the feet,
//      then the constructs' (StarBreakServer.get_player_shields, mp)
//  * removable(props)   WorldObject.shield_removable: an enemy's shot with
//      REMOVETYPE bit 2 that hurts
//  * tick(book, players, shots, frame, now)   one physics tick's shield pass
//      (each RetailPlayer's _physics_process, in order): the held shots
//      whose grace is over end (_end_held: PlayerPose.held_due,
//      SHIELD_GRACE_MS), then each present, standing player with shields
//      takes every removable shot its shields touch, swept over the shot's
//      move since the tick before (ShieldPass, ShieldSweep): held, not
//      ended (its client's own shield takes it then: its Reflect). `book`
//      the room's (the trail, the held shots; changed in place); `players`
//      [{rel, feet, construct, present, downed}] in the room's order;
//      `shots` [[oid, props, alive]] for kernel shots (WorldObjects: their
//      rows' props), [oid, props, alive, {shield, boxes}] for Godot shots
//      (an EgyProjectile's net_bullet(): its "shield" and its boxes, world
//      px), in IroncladKit.SHOT_GROUPS' order (egy_projectiles, sc_shots,
//      hive_projectiles, net_bullets, then world_shots) and each group's;
//      a shot taken once keeps its mark (SHIELD_META) while it is listed:
//      never taken again. Actions:
//      ["shield_take", oid] (the run room holds it: WorldObject.shield_hold,
//      its encounter told of the SHIELD removal; its row drawn as
//      shield_row), ["shield_end", oid] (its hold is over: removed,
//      REASON_SHIELD)
//  * taken_at_end(book, players, oid, props, frame, now, bullet)   ShieldBlock
//      .taken_at_end: a shot's own end (a wall, the floor, its time) in the
//      step that carried it through a shield is the shield's (taken and
//      held as above; true)
//  * shield_row(row)   a held shot's row: undrawn, harmless
// `tables`: game/tools/shield_tables.gd (native/standalone/data/
// shield_tables.json). Reference: retail_player.gd, world_object.gd,
// shield_block.gd; tools/shield_play_native_verify runs both.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

class ShieldPlay : public godot::RefCounted {
	GDCLASS(ShieldPlay, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t SHIELD_GRACE_MS = 300;
	static godot::PackedFloat32Array shield_rel(const godot::Dictionary &props, const godot::Dictionary &tables);
	static godot::Array shield_rects(const godot::PackedFloat32Array &rel, const godot::Vector2 &feet, const godot::Array &construct);
	static bool removable(const godot::Dictionary &props);
	static godot::Array tick(godot::Dictionary book, const godot::Array &players, const godot::Array &shots, int64_t frame, int64_t now);
	static godot::Variant taken_at_end(godot::Dictionary book, const godot::Array &players, int64_t oid, const godot::Dictionary &props, int64_t frame,
			int64_t now, const godot::Variant &bullet = godot::Variant());
	static void shield_row(godot::Dictionary row);
};
