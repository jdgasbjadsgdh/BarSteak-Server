#include "key_master.h"

#include "elite_key.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <algorithm>

using namespace godot;

namespace {

// The live bench (MEASURED, docs/references/eschaton_capture_20260918_133540
// object 59 `lobby.bench`: xmp 117, ymp 1970, 75 x 30 in the record's frame).
const int64_t BENCH_OBJECT = 59;
const Rect2 BENCH_BOX(117.0, 1970.0, 75.0, 30.0);
const char *const BENCH_VID = "lobby.bench";
// USER-STATED prices.
const int64_t FACTION_EC = 500;
const int64_t FACTION_KEYS = 5;
const int64_t ELITE_UNBOUND = 2;
const int64_t ELITE_EACH = 10;
const int64_t ELITE_MAX = 20; // the client clamps every key count to 0..20
// The key types a faction key can be (USER-STATED 2026-11-10: "5 keys of a
// type and 500ec gives u a faction of THAT type"): the types this server's
// portals take, KeyDepository.portal_zone -- Fungus Cave 2, Underground Base 3,
// Graveyard 4, Strands 5, Temple of the Lost 6, Vanquished 7 (an elite portal
// takes its normal zone's key, USER-STATED 2026-11-09). Menu option n is zone
// n + 1, as before.
const int64_t PAYMENT_FIRST = 2, PAYMENT_LAST = 7;
// The depository pillars' zones (MEASURED, KEY_DEPOSITORY.md): the "regular
// keys" of the elite recipe (INFERRED reading of "10 of each regular key").
const int64_t REGULAR[] = {2, 3, 4, 5, 6, 7, 15, 16};
// enumNames::zoneNames (DECOMPILED Mac 1.14.6 0x1001e39b0), as
// game/scripts/key_depository.gd ZONE_NAMES.
const char *const ZONE_NAMES[] = {
	"Brink", "Fire Forest", "Fungus Cave", "Underground Base", "Graveyard",
	"Strands", "Temple of the Lost", "Vanquished", "Elite Fire Forest",
	"Elite Fungus Cave", "Elite Underground Base", "Elite Graveyard",
	"Elite Strands", "Elite Temple of the Lost", "Elite Vanquished", "Unknown",
	"Mysterious", "Star Cathedral", "Frozen Blight", "Elite Frozen Blight",
};
const char *const SIM = "_simulator";
// Faction keys per type: _simulator.faction_key_types {"<zone>": count}.
// _simulator.faction_keys (an int) are the generic keys sold before keys had a
// type (deployed 2026-11-10 18:49 UTC); they still open a portal of any type.
const char *const SIM_FACTION = "faction_keys";
const char *const SIM_FACTION_TYPES = "faction_key_types";

String zone_name(int64_t zone) {
	return zone >= 0 && zone < 20 ? String(ZONE_NAMES[zone]) : String("Unknown");
}

String num(int64_t n) { return String::num_int64(n); }

String plural(int64_t n, const String &one, const String &many) {
	return num(n) + " " + (n == 1 ? one : many);
}

int64_t sim_count(const Dictionary &character, const char *key) {
	Dictionary sim = character.get(SIM, Dictionary());
	return std::max<int64_t>(0, (int64_t)sim.get(key, 0));
}

void set_sim_count(Dictionary &character, const char *key, int64_t value) {
	Dictionary sim = character.get(SIM, Dictionary());
	sim[key] = std::max<int64_t>(0, value);
	character[SIM] = sim;
}

int64_t typed_keys(const Dictionary &character, int64_t zone) {
	Dictionary sim = character.get(SIM, Dictionary());
	Dictionary types = sim.get(SIM_FACTION_TYPES, Dictionary());
	return std::max<int64_t>(0, (int64_t)types.get(String::num_int64(zone), 0));
}

void set_typed_keys(Dictionary &character, int64_t zone, int64_t value) {
	Dictionary sim = character.get(SIM, Dictionary());
	Dictionary types = sim.get(SIM_FACTION_TYPES, Dictionary());
	types[String::num_int64(zone)] = std::max<int64_t>(0, value);
	sim[SIM_FACTION_TYPES] = types;
	character[SIM] = sim;
}

String faction_key_name(int64_t zone) { return "Faction key (" + (zone >= 0 ? zone_name(zone) : String("any portal")) + ")"; }

// "Graveyard 1, Strands 2" (and the generic ones), or "none".
String held_summary(const Dictionary &character) {
	PackedStringArray parts;
	for (int64_t zone = PAYMENT_FIRST; zone <= PAYMENT_LAST; zone++)
		if (int64_t n = typed_keys(character, zone)) parts.push_back(zone_name(zone) + " " + num(n));
	if (int64_t n = sim_count(character, SIM_FACTION)) parts.push_back("any portal " + num(n));
	return parts.is_empty() ? String("none") : String(", ").join(parts);
}

int64_t ec_of(const Dictionary &character) {
	Dictionary account = character.get("accountprops", Dictionary());
	return (int64_t)account.get("ec", 0);
}

// `character` (a deep copy the caller owns) with `delta` keys of `zone`.
void add_keys(Dictionary &character, int64_t zone, int64_t delta) {
	Dictionary account = character.get("accountprops", Dictionary());
	Dictionary progress = account.get("progress", Dictionary());
	Array keys = progress.get("keys", Array());
	bool found = false;
	for (int64_t i = 0; i < keys.size(); i++) {
		if (keys[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary entry = keys[i];
		if ((int64_t)entry.get("zone", -1) != zone) continue;
		entry["count"] = std::max<int64_t>(0, (int64_t)entry.get("count", 0) + delta);
		found = true;
		break;
	}
	if (!found && delta > 0) {
		Dictionary entry;
		entry["zone"] = zone;
		entry["count"] = delta;
		keys.push_back(entry);
	}
	progress["keys"] = keys;
	account["progress"] = progress;
	character["accountprops"] = account;
}

void add_ec(Dictionary &character, int64_t delta) {
	Dictionary account = character.get("accountprops", Dictionary());
	account["ec"] = (int64_t)account.get("ec", 0) + delta;
	character["accountprops"] = account;
}

// The payment zone a `/buy` argument names: its menu number or the start of
// its zone name ("grave", "temple"); -1 for neither.
int64_t payment_choice(const String &text) {
	String wanted = text.strip_edges().to_lower();
	if (wanted.begins_with("faction ")) wanted = wanted.substr(8).strip_edges();
	if (wanted.is_empty()) return -1;
	if (wanted.is_valid_int()) {
		int64_t n = wanted.to_int();
		return n >= 1 && n <= PAYMENT_LAST - PAYMENT_FIRST + 1 ? PAYMENT_FIRST + n - 1 : -1;
	}
	for (int64_t zone = PAYMENT_FIRST; zone <= PAYMENT_LAST; zone++)
		if (zone_name(zone).to_lower() == wanted) return zone;
	for (int64_t zone = PAYMENT_FIRST; zone <= PAYMENT_LAST; zone++)
		if (zone_name(zone).to_lower().begins_with(wanted)) return zone;
	return -1;
}

Dictionary result(bool ok, const PackedStringArray &lines, const Dictionary &character = Dictionary()) {
	Dictionary out;
	out["ok"] = ok;
	out["lines"] = lines;
	if (ok) out["character"] = character;
	return out;
}

} // namespace

int64_t KeyMaster::object_id() { return BENCH_OBJECT; }
Rect2 KeyMaster::box() { return BENCH_BOX; }
int64_t KeyMaster::faction_key_ec() { return FACTION_EC; }
int64_t KeyMaster::faction_key_keys() { return FACTION_KEYS; }

PackedInt64Array KeyMaster::payment_zones() {
	PackedInt64Array out;
	for (int64_t zone = PAYMENT_FIRST; zone <= PAYMENT_LAST; zone++) out.push_back(zone);
	return out;
}

PackedInt64Array KeyMaster::regular_zones() {
	PackedInt64Array out;
	for (int64_t zone : REGULAR) out.push_back(zone);
	return out;
}

void KeyMaster::enable_record(const Dictionary &data) {
	Array rows = data.get("objects", Array());
	for (int64_t i = 0; i < rows.size(); i++) {
		if (rows[i].get_type() != Variant::ARRAY) continue;
		Array row = rows[i];
		if (row.size() < 2 || (int64_t)row[0] != BENCH_OBJECT || row[1].get_type() != Variant::DICTIONARY) continue;
		Dictionary props = row[1];
		if (String(props.get("vid", "")) != BENCH_VID) continue;
		props["interact"] = 1;
		Dictionary description;
		description["type"] = 0;
		props["interactdescription"] = description;
	}
}

int64_t KeyMaster::key_count(const Dictionary &character, int64_t zone) {
	Dictionary account = character.get("accountprops", Dictionary());
	Dictionary progress = account.get("progress", Dictionary());
	Array keys = progress.get("keys", Array());
	int64_t total = 0;
	for (int64_t i = 0; i < keys.size(); i++) {
		if (keys[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary entry = keys[i];
		if ((int64_t)entry.get("zone", -1) == zone) total += std::max<int64_t>(0, (int64_t)entry.get("count", 0));
	}
	return total;
}

int64_t KeyMaster::faction_keys(const Dictionary &character, int64_t zone) {
	if (zone >= 0) return typed_keys(character, zone);
	int64_t total = sim_count(character, SIM_FACTION);
	for (int64_t z = PAYMENT_FIRST; z <= PAYMENT_LAST; z++) total += typed_keys(character, z);
	return total;
}


PackedStringArray KeyMaster::menu(const Dictionary &character, const String &faction) {
	PackedStringArray lines;
	lines.push_back("Key Master: Keys for every lock, friend. What'll it be?");
	lines.push_back("FACTION KEYS: " + num(FACTION_KEYS) + " keys of a type + " + num(FACTION_EC) + " EC make a Faction key of THAT type. The next portal of that type you open lets only your faction in. Yours: " + held_summary(character) + ".");
	int64_t shown = 0;
	for (int64_t zone = PAYMENT_FIRST; zone <= PAYMENT_LAST; zone++) {
		int64_t held = key_count(character, zone);
		if (held < FACTION_KEYS) continue;
		lines.push_back("  /buy " + num(zone - PAYMENT_FIRST + 1) + "  " + faction_key_name(zone) + ": " + num(FACTION_KEYS) + " " + zone_name(zone) + " keys + " + num(FACTION_EC) + " EC (you have " + num(held) + " keys)");
		shown++;
	}
	if (shown == 0) lines.push_back("  You have no portal key type with " + num(FACTION_KEYS) + " keys.");
	lines.push_back("ELITE KEY: " + num(ELITE_UNBOUND) + " Unbound keys + " + num(ELITE_EACH) + " of each regular key. The Star Cathedral portal uses one up to take you to the Elite Star Cathedral. (You hold " + num(EliteKey::held(character)) + ".)");
	String have = "  /buy elite  (Unbound " + num(std::min(EliteKey::unbound(character), ELITE_UNBOUND)) + "/" + num(ELITE_UNBOUND);
	for (int64_t zone : REGULAR) have += ", " + zone_name(zone) + " " + num(std::min(key_count(character, zone), ELITE_EACH)) + "/" + num(ELITE_EACH);
	lines.push_back(have + ")");
	lines.push_back("You have " + num(ec_of(character)) + " EC. " + (faction.is_empty() ? String("You are not in a faction.") : "Faction: " + faction + "."));
	return lines;
}

String KeyMaster::window(const Dictionary &character, const String &faction) {
	PackedStringArray lines;
	lines.push_back("KEY MASTER");
	lines.push_back("Keys for every lock, friend.");
	lines.push_back("What can we do for you?");
	lines.push_back("info\t" + num(ec_of(character)) + " EC,  " + plural(EliteKey::unbound(character), "Unbound key", "Unbound keys") + ",  " + plural(EliteKey::held(character), "Elite Key", "Elite Keys") + ".");
	lines.push_back("info\tFaction keys: " + held_summary(character) + ".");
	lines.push_back("head\tFACTION KEY: " + num(FACTION_KEYS) + " keys of a type + " + num(FACTION_EC) + " EC");
	lines.push_back("info\tThe next portal of THAT type you open");
	lines.push_back("info\tlets only your faction in.");
	if (faction.is_empty()) lines.push_back("info\tJoin a faction to buy faction keys.");
	else {
		int64_t shown = 0;
		for (int64_t zone = PAYMENT_FIRST; zone <= PAYMENT_LAST; zone++) {
			if (key_count(character, zone) < FACTION_KEYS) continue;
			lines.push_back(num(zone - PAYMENT_FIRST + 1) + "\t" + faction_key_name(zone));
			shown++;
		}
		if (shown == 0) lines.push_back("info\tYou have no key type with " + num(FACTION_KEYS) + " keys.");
	}
	lines.push_back("head\tELITE KEY: " + num(ELITE_UNBOUND) + " Unbound + " + num(ELITE_EACH) + " of each key");
	lines.push_back("elite\tMake an Elite Key");
	return String("\n").join(lines);
}

Dictionary KeyMaster::buy(const Dictionary &character, const String &rest, const String &faction) {
	PackedStringArray lines;
	String wanted = rest.strip_edges().to_lower();
	if (wanted == "elite" || wanted == "elite key" || wanted == "e") {
		if (EliteKey::held(character) >= ELITE_MAX) {
			lines.push_back("Key Master: You already carry " + num(ELITE_MAX) + " Elite Keys, as many as anyone can hold.");
			return result(false, lines);
		}
		PackedStringArray missing;
		if (EliteKey::unbound(character) < ELITE_UNBOUND) missing.push_back("Unbound " + num(EliteKey::unbound(character)) + "/" + num(ELITE_UNBOUND));
		for (int64_t zone : REGULAR) {
			int64_t held = key_count(character, zone);
			if (held < ELITE_EACH) missing.push_back(zone_name(zone) + " " + num(held) + "/" + num(ELITE_EACH));
		}
		if (!missing.is_empty()) {
			lines.push_back("Key Master: Not enough keys for an Elite Key. Missing: " + String(", ").join(missing) + ".");
			if (EliteKey::unbound(character) < ELITE_UNBOUND) lines.push_back("Unbound keys come from the Star Cathedral boss, to the player it calls out.");
			return result(false, lines);
		}
		Dictionary out = EliteKey::add_held(EliteKey::add_unbound(character, -ELITE_UNBOUND), 1);
		for (int64_t zone : REGULAR) add_keys(out, zone, -ELITE_EACH);
		lines.push_back("Key Master: Here is your Elite Key (for " + num(ELITE_UNBOUND) + " Unbound keys and " + num(ELITE_EACH) + " of each regular key). You hold " + num(EliteKey::held(out)) + ". The Star Cathedral portal uses one up to take you to the Elite Star Cathedral.");
		return result(true, lines, out);
	}
	int64_t zone = payment_choice(wanted);
	if (zone < 0) {
		lines.push_back("Key Master: I don't sell that. Press [A] on me for my list, then /buy <number> or /buy elite.");
		return result(false, lines);
	}
	if (faction.is_empty()) {
		lines.push_back("Key Master: A " + faction_key_name(zone) + " is for faction members. Join a faction first (/accept an invite, or register one at the Faction Registry).");
		return result(false, lines);
	}
	int64_t held = key_count(character, zone);
	if (held < FACTION_KEYS) {
		lines.push_back("Key Master: A " + faction_key_name(zone) + " costs " + num(FACTION_KEYS) + " " + zone_name(zone) + " keys, and you have " + num(held) + ".");
		return result(false, lines);
	}
	int64_t ec = ec_of(character);
	if (ec < FACTION_EC) {
		lines.push_back("Key Master: A " + faction_key_name(zone) + " costs " + num(FACTION_EC) + " EC, and you have " + num(ec) + ".");
		return result(false, lines);
	}
	Dictionary out = character.duplicate(true);
	add_keys(out, zone, -FACTION_KEYS);
	add_ec(out, -FACTION_EC);
	set_typed_keys(out, zone, typed_keys(character, zone) + 1);
	lines.push_back("Key Master: Here is your " + faction_key_name(zone) + " (for " + num(FACTION_EC) + " EC and " + num(FACTION_KEYS) + " " + zone_name(zone) + " keys). You hold " + num(typed_keys(out, zone)) + ".");
	lines.push_back("The next " + zone_name(zone) + " portal you open lets only " + faction + " members in, and uses one up.");
	return result(true, lines, out);
}

Dictionary KeyMaster::use_faction_key(const Dictionary &character, const String &faction, int64_t zone) {
	Dictionary out;
	out["used"] = false;
	if (faction.is_empty() || zone < PAYMENT_FIRST || zone > PAYMENT_LAST) return out;
	Dictionary next = character.duplicate(true);
	int64_t key = zone;
	if (typed_keys(character, zone) > 0) set_typed_keys(next, zone, typed_keys(character, zone) - 1);
	else if (sim_count(character, SIM_FACTION) > 0) { set_sim_count(next, SIM_FACTION, sim_count(character, SIM_FACTION) - 1); key = -1; }
	else return out;
	out["used"] = true;
	out["character"] = next;
	out["name"] = faction_key_name(key);
	out["left"] = key >= 0 ? typed_keys(next, zone) : sim_count(next, SIM_FACTION);
	return out;
}

bool KeyMaster::may_enter(const String &portal_faction, const String &faction) {
	return portal_faction.is_empty() || portal_faction.to_lower() == faction.to_lower();
}

void KeyMaster::_bind_methods() {
	ClassDB::bind_static_method("KeyMaster", D_METHOD("object_id"), &KeyMaster::object_id);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("box"), &KeyMaster::box);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("faction_key_ec"), &KeyMaster::faction_key_ec);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("faction_key_keys"), &KeyMaster::faction_key_keys);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("payment_zones"), &KeyMaster::payment_zones);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("regular_zones"), &KeyMaster::regular_zones);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("enable_record", "data"), &KeyMaster::enable_record);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("key_count", "character", "zone"), &KeyMaster::key_count);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("faction_keys", "character", "zone"), &KeyMaster::faction_keys, DEFVAL(-1));
	ClassDB::bind_static_method("KeyMaster", D_METHOD("menu", "character", "faction"), &KeyMaster::menu);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("window", "character", "faction"), &KeyMaster::window);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("buy", "character", "rest", "faction"), &KeyMaster::buy);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("use_faction_key", "character", "faction", "zone"), &KeyMaster::use_faction_key);
	ClassDB::bind_static_method("KeyMaster", D_METHOD("may_enter", "portal_faction", "faction"), &KeyMaster::may_enter);
}
