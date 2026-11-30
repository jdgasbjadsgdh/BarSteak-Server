#include "callout_book.h"

#include "mission_rewards.h"
#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string_name.hpp>

using namespace godot;
using namespace script_values;

namespace callout_book {

constexpr int64_t CHARSTAT_CALLOUTS = 8;

// the draw's reads (read only): false where the script would stop; `asks`
// gets the ids whose Spark state it reads (is_spark), in its order; with
// `sparks`, the draw itself
bool draw(const Dictionary &mission_damage, const Dictionary &tallies, const String &key, const Dictionary &locations, const Dictionary &hidden,
		const Dictionary &bots, const Dictionary &downed, const Dictionary *sparks, Array &asks, Dictionary &damage, bool &called, bool &made,
		String &tally_key) {
	called = false;
	if (!tallies.has(key) || !str_ok(tallies[key])) return false;
	tally_key = tallies[key];
	made = !mission_damage.has(tally_key);
	Dictionary tally;
	if (!made) {
		if (mission_damage[tally_key].get_type() != Variant::DICTIONARY) return false;
		tally = mission_damage[tally_key];
		if (!tally.has("called")) return false;
		// one a mission, however often its boss room is revisited
		called = Variant(tally["called"]).booleanize();
		if (called) return true;
	}
	// everyone still in the mission and alive, by the damage they dealt (an
	// AI teammate (/bot) is never in it)
	const Array ids = locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Variant id = ids[i];
		if (!str_ok(locations[id])) return false;
		const String at = locations[id];
		if (!tallies.has(at)) continue;
		if (!str_ok(tallies[at])) return false;
		if (String(tallies[at]) != tally_key) continue;
		if (hidden.has(id) || bots.has(id)) continue;
		if (!num_ok(id)) return false;
		const int64_t n = as_int(id);
		// _callout_eligible: not downed, never left, not a Spark
		if (downed.has(n)) continue;
		const Variant left = made ? Variant(Dictionary()) : tally.get("left", Dictionary());
		if (left.get_type() != Variant::DICTIONARY) return false;
		if (Dictionary(left).has(n)) continue;
		asks.append(n);
		if (sparks == nullptr || sparks->has(n)) continue;
		if (!made && (!tally.has("damage") || tally["damage"].get_type() != Variant::DICTIONARY)) return false;
		const Variant dealt = made ? Variant((int64_t)0) : Dictionary(tally["damage"]).get(id, (int64_t)0);
		if (!num_ok(dealt)) return false;
		damage[n] = as_int(dealt);
	}
	return true;
}

} // namespace callout_book

using namespace callout_book;

Variant CalloutBook::spark_reads(const Dictionary &mission_damage, const Dictionary &tallies, const String &key, const Dictionary &locations,
		const Dictionary &hidden, const Dictionary &bots, const Dictionary &downed) {
	Array asks;
	Dictionary damage;
	bool called = false, made = false;
	String tally_key;
	// (no sparks: the damage reads wait for the draw itself)
	if (!draw(mission_damage, tallies, key, locations, hidden, bots, downed, nullptr, asks, damage, called, made, tally_key)) return Variant();
	return asks;
}

Variant CalloutBook::open(Dictionary mission_damage, const Dictionary &tallies, const String &key, const Dictionary &locations,
		const Dictionary &hidden, const Dictionary &bots, const Dictionary &downed, const Dictionary &sparks) {
	Array asks;
	Dictionary damage;
	bool called = false, made = false;
	String tally_key;
	if (!draw(mission_damage, tallies, key, locations, hidden, bots, downed, &sparks, asks, damage, called, made, tally_key)) return Variant();
	if (called) return Array();
	Dictionary tally;
	if (made) {
		tally["damage"] = Dictionary();
		tally["called"] = false;
		mission_damage[tally_key] = tally;
	} else {
		tally = mission_damage[tally_key];
	}
	tally["called"] = true;
	return Array::make(tally_key, damage);
}

Variant CalloutBook::performer_stats(Dictionary character, bool downed) {
	const Variant simulator_now = character.get("_simulator", Dictionary());
	if (simulator_now.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary simulator = simulator_now;
	const Variant callouts = simulator.get("callouts", (int64_t)0);
	if (!num_ok(callouts)) return Variant();
	const Variant charprops = character.get("charprops", Dictionary());
	if (!downed && charprops.get_type() != Variant::DICTIONARY) return Variant();
	simulator["callouts"] = as_int(callouts) + 1;
	character["_simulator"] = simulator;
	// a shell's counter; a Spark has no shell
	if (!downed) character["charprops"] = MissionRewards::charstat_add(charprops, CHARSTAT_CALLOUTS, 1);
	return character;
}

void CalloutBook::_bind_methods() {
	ClassDB::bind_static_method("CalloutBook", D_METHOD("open", "mission_damage", "tallies", "key", "locations", "hidden", "bots", "downed", "sparks"),
			&CalloutBook::open);
	ClassDB::bind_static_method("CalloutBook", D_METHOD("spark_reads", "mission_damage", "tallies", "key", "locations", "hidden", "bots", "downed"),
			&CalloutBook::spark_reads);
	ClassDB::bind_static_method("CalloutBook", D_METHOD("performer_stats", "character", "downed"), &CalloutBook::performer_stats);
}
