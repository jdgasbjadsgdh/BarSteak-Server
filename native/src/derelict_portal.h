#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>

// The Derelict's portal in Eschaton on the original-client server
// (retail_game.gd "the Derelict's portal"; research/docs/DERELICT_PORTAL.md).
//
// USER-REQUESTED 2026-11-13: "the other ai made a derelict portal, add that
// in", then: "the derilict shold be opened with unknown keys. but keep it
// uninteractable for now, only accesible by /map". So: one fixed portal,
// outside the rotating gates (GateRotation), drawn with the other tool's art
// (game/assets/derelict/scene-v3/pieces/portal-derelict-v3.png); no interact
// target and no press while interactable() is off (the default), and the
// Derelict (derelict_run) is reached only by an admin's /map. Once it is
// turned on (BARSTEAK_DERELICT_PORTAL=1 in the server's environment) it is a
// keyed gate like the others: the client's own keyuse reaction asks for an
// Unknown key (ZoneType 15, enumNames::zoneNames "Unknown"; the key EUB, EGY
// and the Star Cathedral's chests drop, MissionChests.KEY_MIX), and the
// server spends its copy when the portal opens (retail_game.gd _instance_for).
//
// Art and scale (AGENTS.md reference rule). USER-REQUESTED 2026-11-15 (via
// the main session, with a screenshot of the live portal): "resize the
// derelict portal so it is the same size as the other portals. Also it needs
// to be covered when closed like the other portals". MEASURED from the
// client's base BPB (frame 0 of the closed nucaveportal/nueiceportal and the
// open caveportal; research/tools/derelict/build_portal_v4.py --measure):
// every gate's door window is 31 x 65 logical at x -15.5..15.5, y -72..-7
// about the clip's anchor, and the closed cover is a 0.72 blend toward
// (185, 241, 250) over it. DECOMPILED (native/client/retail_menu.cpp
// `overlapping`): the client anchors an animation at its body's bottom
// centre. So the other tool's original v5 portal (208 x 328 native, first
// sized to the Star Cathedral portal's 104 x 164 canvas, which drew it larger
// than every gate) is scaled by 65/87 (its 87-logical rift becomes the 65
// door): a 156 x 246 native = 78 x 123 logical canvas at feet + (-39, -95.5),
// the rift's bottom 7 above the feet, centred. Closed (`portal-derelict-
// closed-v4`) wears the measured cover over the rift; open (`-open-v4`) shows
// the corridor. Original pixels only: the gates are measured, not copied.
// The body is a live gate's 55 x 80 (GateRotation, MEASURED). The live
// portals draw at z 0 (GateRotation's MEASURED snapshot fields); so does
// this. The art is one still frame per state (the real gates animate, 21
// frames over 1386 ms; this mission has no portal animation yet).
//
// Placement (USER-STATED 2026-11-13 via the main session: "make the
// derilict's main portal area the top of the left side of hte new branch"):
// the topmost left shelf of the new left tower (16, 1072 logical at
// 2026-11-13 16:50), the live gate slot's own feet on that shelf. The Eschaton wings own that
// shelf, its reservation out of the rotation and the point
// (game/server/eschaton_wings.gd DERELICT_FEET); retail_game.gd passes it in
// as `at`. Without the wings (BARSTEAK_ESCHATON_WINGS=0) there is no portal.
//
// The compatibility modules draw `barsteak.derelict:<name>:<w>:<h>:<flip>`
// from client-addons/derelict_surfaces/<name>.png beside the module (Mac:
// native/client/retail_menu.cpp draw_derelict_image). A client without that
// file, or a module without that draw path (Windows, the web client's
// inject.js), draws nothing for it: no box, no crash (MEASURED in the code
// paths; research/docs/DERELICT_PORTAL.md).
class DerelictPortal : public godot::RefCounted {
	GDCLASS(DerelictPortal, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// "derelict_run".
	static godot::String mission();
	// Whether `map_id` (a room id, "derelict_run@reactor", "#<instance>") is
	// the Derelict.
	static bool is_mission(const godot::String &map_id);
	// The key the portal takes once interactable: ZoneType 15, Unknown.
	static int64_t key_zone();
	// Off unless BARSTEAK_DERELICT_PORTAL=1: the portal is art only.
	static bool interactable();
	// The key a trip into the Derelict takes (KeyDepository.portal_zone):
	// key_zone() once interactable, else -1 (an admin's /map takes none).
	static int64_t portal_zone();
	// Whether opening it is announced to everyone ("<name> has opened a
	// portal to the Derelict", PortalAnnounce): only once interactable; an
	// admin's /map trip into a map without a portal says nothing.
	static bool announced();
	// The zone in that line: "Derelict" (the mission's title carries
	// "The ... — Graybox", which PortalAnnounce's "to the <zone>" doubles).
	static godot::String zone_name();
	// The gate card's name, description (the module adds it to the client's
	// table: control "gatedesc"), difficulty (mk), and a sealed press's line.
	static godot::String gate_name();
	static godot::String description();
	static int64_t difficulty();
	static godot::String sealed_line();
	// The art's rectangle (78 x 123 logical) and the press body (55 x 80,
	// a live gate's) for feet `at`.
	static godot::Rect2 art_rect(const godot::Vector2 &at);
	static godot::Rect2 body(const godot::Vector2 &at);
	// Closed (covered) or open art.
	static godot::String art_vid(bool open);
	// The add-on file each is drawn from: "portal-derelict-closed-v4.png", "-open-v4.png".
	static godot::String art_file(bool open);
	// Server object ids 6800000/6800001: below the gates' 7000000 and the
	// Eschaton wings' 6900000.. (game/server/eschaton_wings.gd), above the
	// scene draws' 6000000, telepads' 6100000 and fireworks' 6200000.
	static int64_t art_object_id();
	static int64_t target_object_id();
	// The published art row: drawn, never interactable, no collision; covered
	// unless `open` (an instance opened through the switched-on portal).
	static godot::Dictionary art_props(const godot::Vector2 &at, bool open);
	// The animated portal (USER-REQUESTED 2026-11-15: "the portal should be
	// animated like the other portals ... the animation art for the other
	// portals is universal"): the client add-on's `derelictportal`, the gates'
	// own clips with the Derelict's door (state 0 shut and covered, 2 open).
	// Sent, per client, only to a client that reports the clip
	// (retail_game.gd _offer_derelict_art); any other gets art_props.
	static godot::String clip_vid();
	static godot::Dictionary clip_props(const godot::Vector2 &at, bool open);
	// The press row: always sent (the card, the highlight, and while no
	// Derelict instance is open the Unknown key's keyuse); a press goes in
	// only once interactable(), else it is refused (retail_game.gd
	// _derelict_sealed_press). `keyed`: no Derelict instance is open.
	static godot::Dictionary target_props(const godot::Vector2 &at, bool keyed);
};
