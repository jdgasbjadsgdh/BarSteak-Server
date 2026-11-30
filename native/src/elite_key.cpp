#include "elite_key.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <algorithm>

using namespace godot;

namespace {

const int64_t ZONE = 17;
// The unbound key's count lives in ZoneType 0's (ZONE_TUTORIAL, "Brink" in
// the client's zoneNames): see elite_key.h.
const int64_t UNBOUND_ZONE = 0;
const int64_t ITEM_TYPE = 10217;
const int64_t MAX_HELD = 20;
const char *const ELITE_MAP = "sc_boss_elite";
const char *const CATHEDRAL_RUN = "sc_run";
// The Elite Star Cathedral's full run (another session's kernel: sc_run's
// generation with elite stats, its boss sc_boss_elite). USER-REQUESTED
// 2026-11-10 (main session): "build elite sc full run".
const char *const ELITE_RUN = "esc_run";

String base_map(const String &map) {
	return map.get_slice("@", 0).get_slice("#", 0);
}

int64_t count_in(const Dictionary &keys, const Variant &zone) {
	return keys.has(zone) ? std::max<int64_t>(0, (int64_t)keys[zone]) : 0;
}

} // namespace

int64_t EliteKey::zone() { return ZONE; }

String EliteKey::elite_map() { return ELITE_MAP; }

int64_t EliteKey::item_type() { return ITEM_TYPE; }

namespace {

// A zone's held count in character.accountprops.progress.keys ({zone, count}).
int64_t zone_count(const Dictionary &character, int64_t zone) {
	Dictionary account = character.get("accountprops", Dictionary());
	Dictionary progress = account.get("progress", Dictionary());
	Array keys = progress.get("keys", Array());
	int64_t total = 0;
	for (int64_t i = 0; i < keys.size(); i++) {
		if (keys[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary entry = keys[i];
		// a missing zone is protobuf's default, 0 (the unbound keys' zone)
		if ((int64_t)entry.get("zone", 0) == zone) total += std::max<int64_t>(0, (int64_t)entry.get("count", 0));
	}
	return total;
}

// A copy of `character` holding `count` keys of `zone` (one row a zone).
Dictionary with_zone_count(const Dictionary &character, int64_t zone, int64_t count) {
	Dictionary out = character.duplicate(true);
	Dictionary account = out.get("accountprops", Dictionary());
	Dictionary progress = account.get("progress", Dictionary());
	Array keys = progress.get("keys", Array());
	Array next;
	bool placed = false;
	for (int64_t i = 0; i < keys.size(); i++) {
		if (keys[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary entry = keys[i];
		if ((int64_t)entry.get("zone", 0) != zone) {
			next.push_back(entry);
			continue;
		}
		if (placed) continue;
		entry["zone"] = zone;
		entry["count"] = count;
		next.push_back(entry);
		placed = true;
	}
	if (!placed) {
		Dictionary entry;
		entry["zone"] = zone;
		entry["count"] = count;
		next.push_back(entry);
	}
	progress["keys"] = next;
	account["progress"] = progress;
	out["accountprops"] = account;
	return out;
}

int64_t clamp_held(int64_t n) { return std::min<int64_t>(MAX_HELD, std::max<int64_t>(0, n)); }

} // namespace

Dictionary EliteKey::add_held(const Dictionary &character, int64_t n) {
	return with_zone_count(character, ZONE, clamp_held(held(character) + n));
}

int64_t EliteKey::unbound_zone() { return UNBOUND_ZONE; }

int64_t EliteKey::unbound(const Dictionary &character) {
	// plus any count from before the keys moved into zone 0 (2026-11-10)
	Dictionary simulator = character.get("_simulator", Dictionary());
	return zone_count(character, UNBOUND_ZONE) + std::max<int64_t>(0, (int64_t)simulator.get("unbound_keys", 0));
}

Dictionary EliteKey::add_unbound(const Dictionary &character, int64_t n) {
	Dictionary out = with_zone_count(character, UNBOUND_ZONE, clamp_held(unbound(character) + n));
	Dictionary simulator = out.get("_simulator", Dictionary());
	if (simulator.has("unbound_keys")) {
		simulator.erase("unbound_keys");
		out["_simulator"] = simulator;
	}
	return out;
}

int64_t EliteKey::held(const Dictionary &character) {
	return zone_count(character, ZONE);
}

int64_t EliteKey::held_by_zone(const Dictionary &keys) {
	// PlayerStats.keys is int-keyed; a save read back from JSON may be
	// string-keyed or float-keyed
	int64_t found = count_in(keys, Variant(ZONE));
	if (found == 0) found = count_in(keys, Variant(String::num_int64(ZONE)));
	if (found == 0) found = count_in(keys, Variant((double)ZONE));
	return found;
}

String EliteKey::destination(int64_t keys_held, const String &destination) {
	if (keys_held <= 0) return destination;
	String base = base_map(destination);
	if (base == "sc") return ELITE_MAP;
	if (base != CATHEDRAL_RUN) return destination;
	// the run's boss room (bosses-only portals, /quick) -> the Elite run's
	// boss room (esc_run@boss: the kernel's fight with r4's Elite rules,
	// 2026-11-11); its first floor (an admin with /quick off) -> the Elite run
	return destination.get_slice_count("@") > 1 && destination.get_slice("@", 1) == "boss" ? String(ELITE_RUN) + "@boss@default" : String(ELITE_RUN);
}

String EliteKey::portal_map(const String &map_id) {
	return is_elite(map_id) ? String(CATHEDRAL_RUN) : map_id;
}

bool EliteKey::is_elite(const String &map_id) {
	String base = base_map(map_id);
	return base == ELITE_MAP || base == ELITE_RUN;
}

int64_t EliteKey::zone_alias(const String &text) {
	String wanted = text.strip_edges().to_lower();
	// not "elite key": "/spawn chest key elite key graveyard" lists keys
	// as "key <zone>", so the next key's "key" must stay its own
	if (wanted == "elite" || wanted == "elite sc" || wanted == "elite star cathedral") return ZONE;
	return -1;
}

void EliteKey::_bind_methods() {
	ClassDB::bind_static_method("EliteKey", D_METHOD("zone"), &EliteKey::zone);
	ClassDB::bind_static_method("EliteKey", D_METHOD("elite_map"), &EliteKey::elite_map);
	ClassDB::bind_static_method("EliteKey", D_METHOD("item_type"), &EliteKey::item_type);
	ClassDB::bind_static_method("EliteKey", D_METHOD("add_held", "character", "n"), &EliteKey::add_held);
	ClassDB::bind_static_method("EliteKey", D_METHOD("unbound", "character"), &EliteKey::unbound);
	ClassDB::bind_static_method("EliteKey", D_METHOD("unbound_zone"), &EliteKey::unbound_zone);
	ClassDB::bind_static_method("EliteKey", D_METHOD("add_unbound", "character", "n"), &EliteKey::add_unbound);
	ClassDB::bind_static_method("EliteKey", D_METHOD("held", "character"), &EliteKey::held);
	ClassDB::bind_static_method("EliteKey", D_METHOD("held_by_zone", "keys"), &EliteKey::held_by_zone);
	ClassDB::bind_static_method("EliteKey", D_METHOD("destination", "keys_held", "destination"), &EliteKey::destination);
	ClassDB::bind_static_method("EliteKey", D_METHOD("portal_map", "map_id"), &EliteKey::portal_map);
	ClassDB::bind_static_method("EliteKey", D_METHOD("is_elite", "map_id"), &EliteKey::is_elite);
	ClassDB::bind_static_method("EliteKey", D_METHOD("zone_alias", "text"), &EliteKey::zone_alias);
}
