#pragma once

// retail_game.gd's press rules, engine-free (lane R, module R2): what a
// player's input does (_player_input) and what a press does (_resolve_press).
//  * input_plan(hit, blast, homing)     _player_input's decisions, as steps in
//      order: "bay" (_note_bay_press), "cancel" (_cancel_homing), then the
//      last one: "stop" (nothing more), "home" (_start_homing) or "press"
//      (the Star test, the pickup hold, _resolve_press)
//  * overlap_score(body, object)          Interactable.overlap_score
//  * press_score(boxes, body, box, span, now)   _press_score_script
//  * best_target(targets, target_boxes, id, body, span, now)   the target a
//      press takes ([oid, score], oid -1 for none), as _resolve_press's loop
//  * press_action(target, kind, ctx)      _resolve_press's dispatch: ["travel",
//      destination, gate, entrance?], ["rapid"], ["switch_shell", slot],
//      ["create_shell", type], ["dispenser", n], ["toaster_station"],
//      ["key_master"], ["derelict_sealed"], ["native_ui"], ["deposit"],
//      ["buy_shop"], ["buy_hat"], ["buy_skin"], ["exchange"], ["world_object"],
//      ["open_chest"], ["activated"], or [] (nothing). `kind` is the target
//      node's script as _press_kind names it ("" for none or freed).
// Null where the script would stop on a GDScript type error; it answers then.
// Script references: _player_input_script, _resolve_press_script and
// _press_score_script in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

class PressRules : public godot::RefCounted {
	GDCLASS(PressRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t HIT_INTERACT = 128;
	static constexpr int64_t HIT_HOME = 256;
	static godot::Variant input_plan(int64_t hit, const godot::Dictionary &blast, const godot::Variant &homing);
	static int64_t overlap_score(const godot::Rect2 &body, const godot::Rect2 &object);
	static godot::Variant press_score(const godot::Variant &boxes, const godot::Rect2 &body, const godot::Rect2 &box, int64_t span, int64_t now);
	static godot::Variant best_target(const godot::Dictionary &targets, const godot::Variant &target_boxes, const godot::Variant &id,
			const godot::Rect2 &body, int64_t span, int64_t now);
	static godot::Variant press_action(const godot::Dictionary &target, const godot::String &kind, const godot::Dictionary &ctx);
};
