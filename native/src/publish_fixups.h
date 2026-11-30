#pragma once

// Per-publication row fixups from retail_game.gd that only rewrite the
// publication's rows (`out`: oid -> row Dictionary), engine-free:
// - sc_native_art: the Star Cathedral arena (Godot's SCArena) published as the
//   native kernel's SC boss reaches the original client: a hurtbox and its own
//   art row (tag 0xF1 in `armor`) become one sized object, the kernel's other
//   art gets its template's size, hurtboxes get their art's soundprefix
//   (_sc_native_art; script reference _sc_native_art_script).
// - sc_sized: `row` drawn about the art's anchor at `size` (_sc_sized).
// - boss_telepads: the EUB boss room's pad anchors carry the client's own
//   teleport use and reaction (_boss_telepad_reactions after its map check).
// The script keeps the template loading (WorldData) and the switches.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

class PublishFixups : public godot::RefCounted {
	GDCLASS(PublishFixups, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// `templates`: vid -> {wmp, hmp, soundprefix}; `art_fields`: the art
	// fields a merged hurtbox takes (SC_ART_FIELDS); `sized_art`: vids sized
	// as objects of their own (SC_SIZED_ART); `merge`: BARSTEAK_SC_NATIVE_ART
	// on (merge and size), else only the soundprefix pass.
	static void sc_native_art(const godot::Dictionary &out, const godot::Dictionary &templates, const godot::Array &art_fields,
			const godot::Array &sized_art, bool merge);
	static void sc_sized(const godot::Dictionary &row, const godot::Dictionary &origin, const godot::Dictionary &size);
	// `pairs`: [[pad, destination anchor]] (BOSS_TELEPADS); a pad's anchor is pad - 1.
	static void boss_telepads(const godot::Dictionary &out, const godot::Array &pairs);
};
