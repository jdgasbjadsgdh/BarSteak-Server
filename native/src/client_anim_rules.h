#pragma once

// client_anim.gd and portal_visuals.gd's rules in C++ (lane W, module W9),
// engine-free: which state of a clip the client shows (DECOMPILED
// VidAnimData::add, getAnimIdForPose, getAnimIdForAnim, getAnimIdForDestroy,
// WorldObject::fullPose; see client_anim.gd), and a portal's art: its shut
// clip (PortalVisuals.closed_clip), its idle state (the closed lobby
// objects' pose 1, facing 0: for_pose(clip, 1, 0, 0)) and its fit to the
// base portals' box (PortalVisuals.apply: scale and position from the two
// art bounds).
//
// A clip is its states as rows [index, name, flags, prev_pose, param,
// duration_ms] (BpbDocument.BpbState's fields, in the clip's order);
// `fallback` is IroncladPose.FALLBACK (full pose -> the poses tried in turn).
// Answers are null where the script would stop (a state index the clip does
// not have). Ported and held to the scripts, not rerouted: they work on the
// art's own objects and cache by clip (tools/client_anim_rules_native_verify
// runs every clip of every art set through both).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class ClientAnimRules : public godot::RefCounted {
	GDCLASS(ClientAnimRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static int64_t posev_for(int64_t facing);
	static int64_t full_pose(int64_t pose, int64_t facing);
	// ClientAnim.Index: {anims: {ganim: {full pose: [states]}}, transitions:
	// {full pose: {prev pose: state}}, count}
	static godot::Variant index(const godot::Array &states);
	static godot::Variant for_anim(const godot::Array &states, const godot::Variant &ganim, int64_t fp, int64_t id, const godot::Dictionary &fallback);
	static godot::Variant for_pose(const godot::Array &states, int64_t fp, int64_t prev_pose, double pose_ms, int64_t id, const godot::Dictionary &fallback);
	static godot::Variant for_destroy(const godot::Array &states, int64_t reason, int64_t fp, int64_t id, const godot::Dictionary &fallback);
	static godot::Variant idle_state(const godot::Array &states, const godot::Dictionary &fallback);
	static godot::String closed_clip(const godot::String &animation, const godot::Dictionary &closed_clips);
	// [scale, position] of PortalVisuals.apply, or null when either box is empty
	static godot::Variant fit(const godot::Rect2 &source, const godot::Rect2 &reference);
};
