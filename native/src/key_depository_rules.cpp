#include "key_depository_rules.h"

#include "elite_key.h"
#include "player_stats_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace {

bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }

// row[index] of an Array row; false where the script would stop
bool row_at(const Variant &row, int64_t index, Variant &r_value) {
	if (row.get_type() != Variant::ARRAY) return false;
	const Array values = row;
	if (index < 0 || index >= values.size()) return false;
	r_value = values[index];
	return true;
}

// enumNames::zoneNames, indexed by ZoneType. DECOMPILED (mvmmoclient
// 0x1001e39b0); key_depository.gd ZONE_NAMES.
const char *const ZONE_NAMES[] = {
	"Brink", "Fire Forest", "Fungus Cave", "Underground Base", "Graveyard",
	"Strands", "Temple of the Lost", "Vanquished", "Elite Fire Forest",
	"Elite Fungus Cave", "Elite Underground Base", "Elite Graveyard",
	"Elite Strands", "Elite Temple of the Lost", "Elite Vanquished", "Unknown",
	"Mysterious", "Star Cathedral", "Frozen Blight", "Elite Frozen Blight",
};
const int64_t ZONE_COUNT = sizeof(ZONE_NAMES) / sizeof(ZONE_NAMES[0]);

// ZoneType per mission, DECOMPILED from the client's _PVIDS (0x1001fcaa0);
// key_depository.gd MISSION_ZONE, in its order.
struct MissionZone {
	const char *mission;
	int64_t zone;
};
const MissionZone MISSION_ZONE[] = {
	{"fb", 18}, {"fc", 2}, {"ff", 1}, {"ub", 3}, {"st", 5}, {"efb", 19}, {"eff", 8}, {"efc", 9}, {"evq", 14},
	{"vq", 7}, {"eub", 10}, {"est", 12}, {"hulk_normal", 4}, {"egy", 11}, {"etl", 13}, {"tl", 6}, {"sc", 17},
	{"sc_elite", 17},
};

// USER-STATED 2026-11-09: "efb and eff dont need keys to open"; fb and ff
// MEASURED keyuse -1 (gate_rotation.cpp). key_depository.gd KEYLESS_MISSIONS.
const char *const KEYLESS_MISSIONS[] = {"efb", "eff", "fb", "ff"};

// [object id, keyuse (ZoneType), numused when captured]. MEASURED, KEY
// capture key_captures/20261106-133548; key_depository.gd PILLARS.
struct Pillar {
	int64_t object_id;
	int64_t zone;
	int64_t captured;
};
const Pillar PILLARS[] = {
	{132, 2, 250}, {134, 7, 250}, {136, 3, 250}, {138, 5, 250},
	{140, 6, 250}, {142, 4, 141}, {144, 15, 250}, {146, 16, 29},
};
const int64_t PILLAR_COUNT = sizeof(PILLARS) / sizeof(PILLARS[0]);

// InteractDescription.totaluses of every pillar. MEASURED.
const int64_t TOTAL_USES = 250;
// PlayerCharacter::PlayerCharacter clamps held keys to 0..20. DECOMPILED.
const int64_t MAX_HELD = 20;
// USER-STATED (2026-11-05): "sc stays open for 20 minutes".
const int64_t SC_OPEN_SECONDS = 20 * 60;
// /closesc's "in the past, and still 'was open' to tick"
const double SHUT_UNTIL = 0.001;

const char *const VID_OPEN = "lobby.keydrop";
const char *const VID_DONE = "lobby.keydropdone";
// EschatonState.EVENT_* (scripts/world/eschaton_state.gd)
const char *const EVENT_DEPOSIT = "deposit";
const char *const EVENT_OPEN = "open";
const char *const EVENT_CLOSE = "close";

const Pillar *find_pillar(int64_t object_id) {
	for (const Pillar &p : PILLARS) {
		if (p.object_id == object_id) return &p;
	}
	return nullptr;
}

int64_t clamp_uses(int64_t n) { return std::clamp(n, int64_t(0), TOTAL_USES); }

// numused(object_id): false where the script would stop (int() of a value it
// refuses, a counts that is not a Dictionary)
bool read_numused(int64_t object_id, bool shared, const Variant &counts, int64_t &r_n) {
	const Pillar *entry = find_pillar(object_id);
	if (entry == nullptr) {
		r_n = 0;
		return true;
	}
	if (shared) {
		// clampi(int(EschatonState.counts.get(object_id, entry[2])), 0, TOTAL_USES)
		if (!is_dict(counts)) return false;
		const Variant value = Dictionary(counts).get(object_id, entry->captured);
		if (!psv::num_ok(value)) return false;
		r_n = clamp_uses(psv::as_int(value));
		return true;
	}
	// saved = stats.depository.get(object_id, null) if stats != null else null
	Variant saved;
	if (counts.get_type() != Variant::NIL) {
		if (!is_dict(counts)) return false;
		saved = Dictionary(counts).get(object_id, Variant());
	}
	if (saved.get_type() == Variant::NIL) {
		r_n = clamp_uses(entry->captured);
		return true;
	}
	if (!psv::num_ok(saved)) return false;
	r_n = clamp_uses(psv::as_int(saved));
	return true;
}

// held(zone): clampi(int(stats.keys.get(zone, 0)), 0, MAX_HELD), 0 without stats
bool read_held(int64_t zone, const Variant &keys, int64_t &r_n) {
	if (keys.get_type() == Variant::NIL) {
		r_n = 0;
		return true;
	}
	if (!is_dict(keys)) return false;
	const Variant value = Dictionary(keys).get(zone, int64_t(0));
	if (!psv::num_ok(value)) return false;
	r_n = std::clamp(psv::as_int(value), int64_t(0), MAX_HELD);
	return true;
}

// filled_count over a view where `override_id` (if >= 0) reads `override_n`
bool read_filled(bool shared, const Variant &counts, int64_t override_id, int64_t override_n, int64_t &r_n) {
	r_n = 0;
	for (const Pillar &p : PILLARS) {
		int64_t n = 0;
		if (p.object_id == override_id) {
			n = clamp_uses(override_n);
		} else if (!read_numused(p.object_id, shared, counts, n)) {
			return false;
		}
		if (n >= TOTAL_USES) r_n += 1;
	}
	return true;
}

Dictionary row(const char *kind, const String &text, const Color &color) {
	Dictionary out;
	out["kind"] = kind;
	out["text"] = text;
	out["color"] = color;
	return out;
}

Dictionary spacer() {
	Dictionary out;
	out["kind"] = "spacer";
	return out;
}

} // namespace

Dictionary KeyDepositoryRules::tables() {
	Array names;
	for (const char *name : ZONE_NAMES) names.append(name);
	Dictionary mission_zone;
	for (const MissionZone &m : MISSION_ZONE) mission_zone[m.mission] = m.zone;
	Array keyless;
	for (const char *m : KEYLESS_MISSIONS) keyless.append(m);
	Array pillars;
	for (const Pillar &p : PILLARS) {
		Array entry;
		entry.append(p.object_id);
		entry.append(p.zone);
		entry.append(p.captured);
		pillars.append(entry);
	}
	Dictionary out;
	out["zone_names"] = names;
	out["mission_zone"] = mission_zone;
	out["keyless_missions"] = keyless;
	out["pillars"] = pillars;
	out["total_uses"] = TOTAL_USES;
	out["max_held"] = MAX_HELD;
	out["sc_open_seconds"] = SC_OPEN_SECONDS;
	out["vid_open"] = VID_OPEN;
	out["vid_done"] = VID_DONE;
	out["event_deposit"] = EVENT_DEPOSIT;
	out["event_open"] = EVENT_OPEN;
	out["event_close"] = EVENT_CLOSE;
	return out;
}

String KeyDepositoryRules::zone_name(int64_t zone) {
	return zone >= 0 && zone < ZONE_COUNT ? String(ZONE_NAMES[zone]) : String("Unknown");
}

Array KeyDepositoryRules::pillar(int64_t object_id) {
	Array out;
	const Pillar *p = find_pillar(object_id);
	if (p == nullptr) return out;
	out.append(p->object_id);
	out.append(p->zone);
	out.append(p->captured);
	return out;
}

int64_t KeyDepositoryRules::zone_of(int64_t object_id) {
	const Pillar *p = find_pillar(object_id);
	return p != nullptr ? p->zone : -1;
}

Array KeyDepositoryRules::pillar_zones() {
	Array out;
	for (const Pillar &p : PILLARS) out.append(p.zone);
	return out;
}

Variant KeyDepositoryRules::rect_of(const Array &interactables, int64_t object_id) {
	for (int64_t i = 0; i < interactables.size(); ++i) {
		// int(entry[0]) == object_id: return entry[2] (a Rect2 return)
		Variant id;
		if (!row_at(interactables[i], 0, id) || !psv::num_ok(id)) return Variant();
		if (psv::as_int(id) != object_id) continue;
		Variant rect;
		if (!row_at(interactables[i], 2, rect) || rect.get_type() != Variant::RECT2) return Variant();
		return rect;
	}
	return Rect2();
}

int64_t KeyDepositoryRules::portal_zone(const String &map_id, const Dictionary &map_mission, int64_t derelict_zone) {
	// WorldRunState.base_map(map_id) if is_run(map_id) else the "@" slice: both
	// branches are map_id.get_slice("@", 0)
	const String mission = map_id.get_slice("@", 0);
	if (mission == "sc" || mission == "sc_run" || mission == "esc_run") return -1;
	// The Derelict: Unknown keys once its Eschaton portal is turned on, none
	// while it is /map only (DerelictPortal.portal_zone)
	if (mission == "derelict_run") return derelict_zone;
	// MissionScore.mission_key(mission)
	const String key = map_mission.get(mission.get_slice("@", 0), String());
	for (const char *keyless : KEYLESS_MISSIONS) {
		if (key == keyless) return -1;
	}
	int64_t zone = -1;
	for (const MissionZone &m : MISSION_ZONE) {
		if (key == m.mission) {
			zone = m.zone;
			break;
		}
	}
	// An elite mission takes its normal zone's key (elite ZoneTypes 8..14 are
	// forest..city + 7). USER-STATED 2026-11-09.
	if (zone >= 8 && zone <= 14) zone -= 7;
	return zone;
}

int64_t KeyDepositoryRules::zone_from_text(const String &text) {
	const String wanted = text.strip_edges().to_lower();
	// "elite", "elite sc", "elite star cathedral": the elite key's zone
	const int64_t alias = EliteKey::zone_alias(wanted);
	if (alias >= 0) return alias;
	if (wanted.is_valid_int()) {
		const int64_t n = wanted.to_int();
		return n >= 0 && n < ZONE_COUNT ? n : -1;
	}
	for (int64_t i = 0; i < ZONE_COUNT; ++i) {
		if (String(ZONE_NAMES[i]).to_lower() == wanted) return i;
	}
	for (int64_t i = 0; i < ZONE_COUNT; ++i) {
		if (String(ZONE_NAMES[i]).to_lower().begins_with(wanted)) return i;
	}
	return -1;
}

Variant KeyDepositoryRules::held(int64_t zone, const Variant &keys) {
	int64_t n = 0;
	if (!read_held(zone, keys, n)) return Variant();
	return n;
}

Variant KeyDepositoryRules::numused(int64_t object_id, bool shared, const Variant &counts) {
	int64_t n = 0;
	if (!read_numused(object_id, shared, counts, n)) return Variant();
	return n;
}

Variant KeyDepositoryRules::complete(int64_t object_id, bool shared, const Variant &counts) {
	int64_t n = 0;
	if (!read_numused(object_id, shared, counts, n)) return Variant();
	return n >= TOTAL_USES;
}

Variant KeyDepositoryRules::filled_count(bool shared, const Variant &counts) {
	int64_t n = 0;
	if (!read_filled(shared, counts, -1, 0, n)) return Variant();
	return n;
}

Variant KeyDepositoryRules::all_complete(bool shared, const Variant &counts) {
	int64_t n = 0;
	if (!read_filled(shared, counts, -1, 0, n)) return Variant();
	return n == PILLAR_COUNT;
}

bool KeyDepositoryRules::sc_open(bool shared, bool always_open, const Variant &until, double now) {
	// a game's Eschaton follows its server; single player's is always open
	if (shared) return double(until) > now;
	if (always_open) return true;
	return until.get_type() != Variant::NIL && double(until) > now;
}

int64_t KeyDepositoryRules::sc_seconds_left(bool shared, bool always_open, const Variant &until, double now) {
	if (shared) return std::max<int64_t>(0, int64_t(std::ceil(double(until) - now)));
	if (always_open) return -1;
	if (until.get_type() == Variant::NIL) return 0;
	return std::max<int64_t>(0, int64_t(std::ceil(double(until) - now)));
}

Variant KeyDepositoryRules::vid_for(int64_t object_id, bool open, bool shared, const Variant &counts) {
	// While the Cathedral is open every pillar draws lobby.keydropdone
	// whatever its count; closed, the full ones do. MEASURED.
	if (open) return VID_DONE;
	int64_t n = 0;
	if (!read_numused(object_id, shared, counts, n)) return Variant();
	return n >= TOTAL_USES ? VID_DONE : VID_OPEN;
}

Variant KeyDepositoryRules::deposit_allowed(int64_t object_id, bool open, bool shared, const Variant &counts,
		const Variant &keys) {
	// zone < 0 or stats == null or not pillars_usable() or complete(object_id)
	// or held(zone) <= 0: refused
	const int64_t zone = zone_of(object_id);
	if (zone < 0 || keys.get_type() == Variant::NIL || open) return false;
	int64_t n = 0;
	if (!read_numused(object_id, shared, counts, n)) return Variant();
	if (n >= TOTAL_USES) return false;
	int64_t have = 0;
	if (!read_held(zone, keys, have)) return Variant();
	return have > 0;
}

Variant KeyDepositoryRules::record_deposit(int64_t object_id, bool shared, const Variant &counts,
		const Variant &depository, double now) {
	Array out;
	if (depository.get_type() == Variant::NIL) {
		// no PlayerStats: ""
		out.append(String());
		out.append(Variant());
		return out;
	}
	if (!is_dict(depository)) return Variant();
	// numused reads EschatonState.counts when shared, the depository otherwise
	const Variant source = shared ? counts : depository;
	int64_t before = 0;
	if (!read_numused(object_id, shared, source, before)) return Variant();
	const int64_t written = before + 1; // before is 0..250
	// all_complete() after the write: the written pillar reads its new count
	// when numused reads the depository
	int64_t filled = 0;
	if (!read_filled(shared, source, shared ? -1 : object_id, written, filled)) return Variant();
	Dictionary pillars = depository;
	pillars[object_id] = written;
	if (filled != PILLAR_COUNT) {
		out.append(EVENT_DEPOSIT);
		out.append(Variant());
		return out;
	}
	// the opening empties every pillar (MEASURED: numused 0 on all eight)
	for (const Pillar &p : PILLARS) pillars[p.object_id] = int64_t(0);
	out.append(EVENT_OPEN);
	out.append(now + double(SC_OPEN_SECONDS));
	return out;
}

Array KeyDepositoryRules::fill_all(bool open, bool shared, const Variant &depository, double now) {
	Array refused;
	refused.append(String());
	refused.append(Variant());
	if (depository.get_type() != Variant::DICTIONARY || open || shared) return refused;
	Dictionary pillars = depository;
	for (const Pillar &p : PILLARS) pillars[p.object_id] = TOTAL_USES;
	const int64_t last = PILLARS[PILLAR_COUNT - 1].object_id;
	pillars[last] = TOTAL_USES - 1;
	// record_deposit(last): every count is an int now, so it opens
	return record_deposit(last, false, Variant(), depository, now);
}

Variant KeyDepositoryRules::shut(bool has_stats, bool always_open, bool shared, bool open) {
	if (!has_stats || always_open || shared || !open) return false;
	return SHUT_UNTIL;
}

bool KeyDepositoryRules::tick_closes(bool shared, bool always_open, const Variant &until, bool open) {
	// a game's Cathedral shuts when its server says so
	if (shared) return false;
	if (always_open || until.get_type() == Variant::NIL || double(until) <= 0.0 || open) return false;
	return true;
}

Variant KeyDepositoryRules::tooltip_rows(int64_t object_id, bool shared, const Variant &counts, const Variant &keys) {
	// DepositInteractElement::create's ToolTip, line by line. DECOMPILED
	// (mvmmoclient 0x1000a8860).
	const Color white(1, 1, 1, 1);
	const Color green(0, 1, 0, 1);
	const Color red(1, 0, 0, 1);
	const int64_t zone = zone_of(object_id);
	const String zname = zone_name(zone);
	int64_t used = 0;
	if (!read_numused(object_id, shared, counts, used)) return Variant();
	Array rows;
	rows.append(row("label", String("Enter ") + zname + String(" keys to open the Star Cathedral"), white));
	rows.append(spacer());
	rows.append(row("label", String("Keys: ") + String::num_int64(used) + String(" / ") + String::num_int64(TOTAL_USES), white));
	rows.append(spacer());
	if (used >= TOTAL_USES) {
		rows.append(row("label", "Complete", green));
		return rows;
	}
	int64_t have = 0;
	if (!read_held(zone, keys, have)) return Variant();
	if (have > 0) {
		rows.append(row("label", String::num_int64(have) + String(" ") + zname + String(" keys available."), green));
		rows.append(spacer());
		rows.append(row("key", String("Enter a ") + zname + String(" key"), white));
	} else {
		rows.append(row("label", String("You do not have any ") + zname + String(" keys"), red));
	}
	return rows;
}

void KeyDepositoryRules::_bind_methods() {
	const char *cls = "KeyDepositoryRules";
	ClassDB::bind_static_method(cls, D_METHOD("tables"), &KeyDepositoryRules::tables);
	ClassDB::bind_static_method(cls, D_METHOD("zone_name", "zone"), &KeyDepositoryRules::zone_name);
	ClassDB::bind_static_method(cls, D_METHOD("pillar", "object_id"), &KeyDepositoryRules::pillar);
	ClassDB::bind_static_method(cls, D_METHOD("zone_of", "object_id"), &KeyDepositoryRules::zone_of);
	ClassDB::bind_static_method(cls, D_METHOD("pillar_zones"), &KeyDepositoryRules::pillar_zones);
	ClassDB::bind_static_method(cls, D_METHOD("rect_of", "interactables", "object_id"), &KeyDepositoryRules::rect_of);
	ClassDB::bind_static_method(cls, D_METHOD("portal_zone", "map_id", "map_mission", "derelict_zone"),
			&KeyDepositoryRules::portal_zone);
	ClassDB::bind_static_method(cls, D_METHOD("zone_from_text", "text"), &KeyDepositoryRules::zone_from_text);
	ClassDB::bind_static_method(cls, D_METHOD("held", "zone", "keys"), &KeyDepositoryRules::held);
	ClassDB::bind_static_method(cls, D_METHOD("numused", "object_id", "shared", "counts"), &KeyDepositoryRules::numused);
	ClassDB::bind_static_method(cls, D_METHOD("complete", "object_id", "shared", "counts"), &KeyDepositoryRules::complete);
	ClassDB::bind_static_method(cls, D_METHOD("filled_count", "shared", "counts"), &KeyDepositoryRules::filled_count);
	ClassDB::bind_static_method(cls, D_METHOD("all_complete", "shared", "counts"), &KeyDepositoryRules::all_complete);
	ClassDB::bind_static_method(cls, D_METHOD("sc_open", "shared", "always_open", "until", "now"), &KeyDepositoryRules::sc_open);
	ClassDB::bind_static_method(cls, D_METHOD("sc_seconds_left", "shared", "always_open", "until", "now"),
			&KeyDepositoryRules::sc_seconds_left);
	ClassDB::bind_static_method(cls, D_METHOD("vid_for", "object_id", "open", "shared", "counts"), &KeyDepositoryRules::vid_for);
	ClassDB::bind_static_method(cls, D_METHOD("deposit_allowed", "object_id", "open", "shared", "counts", "keys"),
			&KeyDepositoryRules::deposit_allowed);
	ClassDB::bind_static_method(cls, D_METHOD("record_deposit", "object_id", "shared", "counts", "depository", "now"),
			&KeyDepositoryRules::record_deposit);
	ClassDB::bind_static_method(cls, D_METHOD("fill_all", "open", "shared", "depository", "now"), &KeyDepositoryRules::fill_all);
	ClassDB::bind_static_method(cls, D_METHOD("shut", "has_stats", "always_open", "shared", "open"), &KeyDepositoryRules::shut);
	ClassDB::bind_static_method(cls, D_METHOD("tick_closes", "shared", "always_open", "until", "open"),
			&KeyDepositoryRules::tick_closes);
	ClassDB::bind_static_method(cls, D_METHOD("tooltip_rows", "object_id", "shared", "counts", "keys"),
			&KeyDepositoryRules::tooltip_rows);
}
