#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/string.hpp>

// How long a mission portal on the original-client server takes players
// (retail_game.gd _instance_for, portals). Every mission's portal shuts 4
// minutes after it opens, or 30 s after its 10th entry (USER-STATED
// 2026-11-09), or at its capacity. USER-REQUESTED 2026-11-10: "for sc portals,
// they should stay open until they fill or sc closes" -- the Star Cathedral's
// (sc_run, and sc_boss_elite and esc_run, which share its portal: elite_key.h) has no
// timer and no crowd rule; it shuts when full, when the Cathedral closes
// (KeyDepository: 20 minutes, or /closesc), or when its boss falls (the
// existing boss-defeat close: that run is over).
//
// Capacity: 40 for every portal. MEASURED for the Star Cathedral (KEY capture
// 20261106-160034: lobby.scportal totaluses 40, three portals filling 40/40,
// each replaced by a new one at the same spot 5.06 s later -- a new
// instance; research/docs/KEY_DEPOSITORY.md); USER-STATED for the others.
class PortalRules : public godot::RefCounted {
	GDCLASS(PortalRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// Whether `mission`'s portal (a base map) stays open with no timer: the
	// Star Cathedral's.
	static bool untimed(const godot::String &mission);
	// The entries a portal takes before it is full.
	static int64_t capacity(const godot::String &mission);
};
