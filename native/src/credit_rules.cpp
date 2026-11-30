#include "credit_rules.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

using namespace godot;
using namespace script_values;

namespace credit_rules {

constexpr int64_t GATE_HP = 1;

// `d.key = v`: an existing key keeps its spelling, a new one is a StringName
void put(Dictionary d, const char *key, const Variant &v) {
	const String k(key);
	if (d.has(k)) d[k] = v;
	else d[StringName(k)] = v;
}

} // namespace credit_rules

using namespace credit_rules;

Variant CreditRules::gate_report(Dictionary record, int64_t id, int64_t oid, const Dictionary &before, const Dictionary &after,
		const Dictionary &seen, const Dictionary &observed, int64_t beacon) {
	// the reads, in the script's order
	if (!record.has("damage_pools") || record["damage_pools"].get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary pools = record["damage_pools"];
	if (!pools.has(oid) || pools[oid].get_type() != Variant::DICTIONARY) return Variant();
	Dictionary entry = pools[oid];
	if (!entry.has("revision") || !num_ok(entry["revision"])) return Variant();
	const int64_t revision = as_int(entry["revision"]);
	const Variant spent_by_now = record.get("gate_spent", Dictionary());
	if (spent_by_now.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary spent_by = spent_by_now;
	const Variant spent_now = spent_by.get(id, Dictionary());
	if (spent_now.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary spent = spent_now;
	const Variant was = spent.get(oid, (int64_t)-1);
	if (!num_ok(was)) return Variant();
	// one hit a revision
	if (as_int(was) == revision) return false;
	const Variant max_now = entry.get("max", GATE_HP + revision);
	if (!num_ok(max_now)) return Variant();
	const int64_t at_revision = as_int(max_now);
	const Variant before_max = before.get("maxhitpoints", (int64_t)-2);
	if (!num_ok(before_max)) return Variant();
	if (as_int(before_max) != at_revision) return false;
	const Variant before_hp = before.get("hitpoints", (int64_t)0);
	if (!num_ok(before_hp)) return Variant();
	if (as_int(before_hp) > GATE_HP + 1) return false;
	bool hit = false;
	if (after.has("hitpoints_")) {
		const Variant after_max = after.get("maxhitpoints_", (int64_t)-1);
		if (!num_ok(after_max)) return Variant();
		if (as_int(after_max) == at_revision) {
			const Variant before_gate = before.get("hitpoints", GATE_HP);
			if (!num_ok(after["hitpoints_"]) || !num_ok(before_gate)) return Variant();
			hit = as_int(after["hitpoints_"]) < as_int(before_gate);
		}
	} else {
		const Variant beacon_now = observed.get(beacon, Dictionary());
		if (beacon_now.get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary beacon_row = beacon_now;
		if (beacon_row.has("hitpoints_")) {
			const Variant seq = entry.get("seq", (int64_t)1 << 60);
			if (!num_ok(beacon_row["hitpoints_"]) || !num_ok(seq)) return Variant();
			hit = as_int(beacon_row["hitpoints_"]) >= as_int(seq);
		} else {
			const Variant row = seen.get(oid, Dictionary());
			if (row.get_type() != Variant::DICTIONARY) return Variant();
			const Variant seen_max = Dictionary(row).get("maxhitpoints_", (int64_t)-1);
			if (!num_ok(seen_max)) return Variant();
			hit = as_int(seen_max) == at_revision;
		}
	}
	if (!hit) return false;
	spent[oid] = revision;
	spent_by[id] = spent;
	record["gate_spent"] = spent_by;
	put(entry, "low", (int64_t)0);
	return true;
}

Variant CreditRules::hidden_begin(Dictionary record, bool mode) {
	const Variant was_now = record.get("hidden", Dictionary());
	if (was_now.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary was = was_now;
	const Variant mode_now = record.get("hidden_mode", false);
	if (!bool_ok(mode_now)) return Variant();
	const bool changed = mode != mode_now.booleanize();
	const Array oids = was.keys();
	if (changed && !oids.is_empty()) {
		if (record.has("coop_track") && record["coop_track"].get_type() != Variant::DICTIONARY) return Variant();
		if (record.get("own_credit", Dictionary()).get_type() != Variant::DICTIONARY) return Variant();
		if (record.get("rearm", Dictionary()).get_type() != Variant::DICTIONARY) return Variant();
	}
	if (changed) {
		for (int64_t i = 0; i < oids.size(); ++i) {
			if (record.has("coop_track")) Dictionary(record["coop_track"]).erase(oids[i]);
			Dictionary(record.get("own_credit", Dictionary())).erase(oids[i]);
			Dictionary(record.get("rearm", Dictionary())).erase(oids[i]);
		}
		record["hidden_virtual"] = Dictionary();
	}
	record["hidden_mode"] = mode;
	record["hidden"] = Dictionary();
	return changed;
}

Variant CreditRules::noextra_words(const Dictionary &record) {
	PackedInt64Array ids;
	for (const char *key : { "damage_pools", "hidden" }) {
		const Variant v = record.get(key, Dictionary());
		if (v.get_type() != Variant::DICTIONARY) return Variant();
		const Array keys = Dictionary(v).keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			if (!num_ok(keys[i])) return Variant();
			const int64_t n = as_int(keys[i]);
			if (String(key) == String("hidden") && ids.has(n)) continue;
			ids.push_back(n);
		}
	}
	ids.sort();
	String words;
	for (int64_t i = 0; i < ids.size(); ++i) words += (i > 0 ? String(" ") : String()) + num(ids[i]);
	return words;
}

void CreditRules::_bind_methods() {
	ClassDB::bind_static_method("CreditRules", D_METHOD("gate_report", "record", "id", "oid", "before", "after", "seen", "observed", "beacon"),
			&CreditRules::gate_report);
	ClassDB::bind_static_method("CreditRules", D_METHOD("hidden_begin", "record", "mode"), &CreditRules::hidden_begin);
	ClassDB::bind_static_method("CreditRules", D_METHOD("noextra_words", "record"), &CreditRules::noextra_words);
}
