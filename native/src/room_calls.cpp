#include "room_calls.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;
using namespace script_values;

namespace room_calls {

bool dict_ok(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool field_num(const Dictionary &d, const char *key, int64_t &out) {
	if (!d.has(key) || !num_ok(d[key])) return false;
	out = as_int(d[key]);
	return true;
}

} // namespace room_calls

using namespace room_calls;

Variant RoomCalls::fallen(int64_t admin, const String &key, const Dictionary &locations, const Dictionary &players, const Dictionary &revivable,
		const Dictionary &downed) {
	Array out;
	const Array ids = locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Variant id = ids[i];
		if (!num_ok(id)) return Variant();
		if (as_int(id) == admin) continue;
		if (!str_ok(locations[id])) return Variant();
		if (String(locations[id]) != key || !players.has(id)) continue;
		if (revivable.has(as_int(id)) || downed.has(id)) out.append(as_int(id));
	}
	out.sort();
	return out;
}

String RoomCalls::revive_answer(int64_t moved, bool self_revived) {
	if (moved == 0) return self_revived ? "You are back in your shell; nobody else here is dead." : "Nobody here is dead.";
	return String("Revived ") + num(moved) + String(" player") + String(moved == 1 ? "" : "s") + String(" and brought them to you") +
			String(self_revived ? " (and you)" : "") + String(".");
}

Variant RoomCalls::tpall_movers(int64_t id, const Array &online, const Dictionary &placed, const Dictionary &remote) {
	Array out;
	for (int64_t i = 0; i < online.size(); ++i) {
		if (!num_ok(online[i])) return Variant();
		const int64_t other = as_int(online[i]);
		if (other != id && (placed.has(other) || remote.has(other))) out.append(other);
	}
	out.sort();
	return out;
}

String RoomCalls::tpall_line(int64_t count) {
	return String("Brought ") + num(count) + String(" player") + String(count == 1 ? "" : "s") + String(" to you.");
}

Variant RoomCalls::tally_targets(const Dictionary &locations, const Dictionary &tallies, const String &tally) {
	Array to;
	const Array ids = locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		if (!str_ok(locations[ids[i]])) return Variant();
		const String at = locations[ids[i]];
		if (!tallies.has(at)) continue;
		if (!str_ok(tallies[at])) return Variant();
		if (String(tallies[at]) != tally) continue;
		if (!num_ok(ids[i])) return Variant();
		to.append(as_int(ids[i]));
	}
	return to;
}

Variant RoomCalls::room_targets(const Dictionary &locations, const String &key) {
	Array to;
	const Array ids = locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		if (!str_ok(locations[ids[i]])) return Variant();
		if (String(locations[ids[i]]) != key) continue;
		if (!num_ok(ids[i])) return Variant();
		to.append(as_int(ids[i]));
	}
	return to;
}

Variant RoomCalls::zone_complete(const Dictionary &done) {
	int64_t zone = 0, previous = 0, cap = 0, gain = 0, after = 0, deeds = 0, before = 0;
	if (!field_num(done, "after", after)) return Variant();
	Dictionary boost;
	boost["stat"] = (int64_t)64; // STAT_TOTALSCORE
	boost["val"] = after;
	if (!field_num(done, "zone", zone) || !field_num(done, "previous", previous) || !field_num(done, "cap", cap) || !field_num(done, "gain", gain) ||
			!field_num(done, "deeds", deeds) || !field_num(done, "before", before))
		return Variant();
	Dictionary xp;
	xp["totalscore"] = after;
	xp["deeds"] = deeds;
	Dictionary zone_message;
	zone_message["zonetype"] = zone;
	zone_message["prevnum"] = previous;
	zone_message["maxnum"] = cap;
	zone_message["score"] = gain;
	zone_message["xplevelscore"] = xp;
	zone_message["prevtotalscore"] = before;
	Dictionary delta;
	delta["statboost"] = boost;
	return Array::make(delta, zone_message);
}

Variant RoomCalls::quick_wanted(const Dictionary &character, bool want) {
	// the character is empty when client_joined fires: later
	if (character.is_empty()) return Array::make(String("wait"));
	const Variant simulator = character.get("_simulator", Dictionary());
	if (!dict_ok(simulator)) return Variant();
	const Variant mode = Dictionary(simulator).get("quick_mode", false);
	if (!bool_ok(mode)) return Variant();
	if (mode.booleanize() == want) return Array::make(String("same"));
	Dictionary next = character.duplicate(true);
	if (!dict_ok(next.get("_simulator", Variant()))) next["_simulator"] = Dictionary();
	Dictionary sim = next["_simulator"];
	sim["quick_mode"] = want;
	return Array::make(String("set"), next);
}

void RoomCalls::_bind_methods() {
	ClassDB::bind_static_method("RoomCalls", D_METHOD("fallen", "admin", "key", "locations", "players", "revivable", "downed"), &RoomCalls::fallen);
	ClassDB::bind_static_method("RoomCalls", D_METHOD("revive_answer", "moved", "self_revived"), &RoomCalls::revive_answer);
	ClassDB::bind_static_method("RoomCalls", D_METHOD("tpall_movers", "id", "online", "placed", "remote"), &RoomCalls::tpall_movers);
	ClassDB::bind_static_method("RoomCalls", D_METHOD("tpall_line", "count"), &RoomCalls::tpall_line);
	ClassDB::bind_static_method("RoomCalls", D_METHOD("tally_targets", "locations", "tallies", "tally"), &RoomCalls::tally_targets);
	ClassDB::bind_static_method("RoomCalls", D_METHOD("room_targets", "locations", "key"), &RoomCalls::room_targets);
	ClassDB::bind_static_method("RoomCalls", D_METHOD("zone_complete", "done"), &RoomCalls::zone_complete);
	ClassDB::bind_static_method("RoomCalls", D_METHOD("quick_wanted", "character", "want"), &RoomCalls::quick_wanted);
}
