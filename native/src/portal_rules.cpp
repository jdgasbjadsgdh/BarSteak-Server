#include "portal_rules.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

bool PortalRules::untimed(const String &mission) {
	String base = mission.get_slice("@", 0).get_slice("#", 0);
	return base == "sc" || base == "sc_run" || base == "sc_boss_elite" || base == "esc_run";
}

int64_t PortalRules::capacity(const String &) { return 40; }

void PortalRules::_bind_methods() {
	ClassDB::bind_static_method("PortalRules", D_METHOD("untimed", "mission"), &PortalRules::untimed);
	ClassDB::bind_static_method("PortalRules", D_METHOD("capacity", "mission"), &PortalRules::capacity);
}
