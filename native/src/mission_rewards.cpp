#include "mission_rewards.h"

#include "mission_score_native.h"
#include "uc_exchange.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

#include <cmath>

using namespace godot;

namespace {

// GDScript int(x) without an error (MEASURED, Godot 4.7.1)
bool num_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::INT || t == Variant::FLOAT || t == Variant::BOOL || t == Variant::STRING || t == Variant::STRING_NAME;
}
// as GDScript converts: a StringName through String
int64_t as_int(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME ? String(v).to_int() : int64_t(v);
}
// GDScript String(x) without an error
bool str_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME || t == Variant::NODE_PATH;
}
// `var x: Dictionary = d.get(key, {})`: a new {} when absent, false where the
// typed assignment fails (anything but a Dictionary there, null included)
bool dict_at(const Dictionary &d, const char *key, Dictionary &r_out) {
	if (!d.has(key)) {
		r_out = Dictionary();
		return true;
	}
	const Variant v = d[key];
	if (v.get_type() != Variant::DICTIONARY) return false;
	r_out = v;
	return true;
}

int64_t completion_zone(const String &mission, const Dictionary &tables) {
	const Dictionary zones = tables["zones"];
	if (zones.has(mission)) return as_int(zones[mission]);
	return as_int(Dictionary(tables["custom"]).get(mission, -1));
}

// _deeds over `counts`, false where the script would stop
bool deeds_of(const Dictionary &counts, const Dictionary &tables, int64_t &r_bits) {
	int64_t bits = 1;
	const Array keys = counts.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant value = counts[keys[i]];
		if (!num_ok(value)) return false;
		if (as_int(value) <= 0) continue;
		if (!str_ok(keys[i])) return false;
		const int64_t zone = completion_zone(String(keys[i]), tables);
		if (zone >= 0) bits |= int64_t(1) << zone;
	}
	r_bits = bits;
	return true;
}

// _put_account_score
void put_account_score(Dictionary character, int64_t total, int64_t deeds) {
	Dictionary account, progress;
	dict_at(character, "accountprops", account);
	dict_at(account, "progress", progress);
	progress["totalscore"] = total;
	progress["deeds"] = deeds;
	account["progress"] = progress;
	character["accountprops"] = account;
}

// _level_uc once its inputs are known good
int64_t add_level_uc(Dictionary character, int64_t before, int64_t after, const Array &levels) {
	const int64_t gained = MissionScoreNative::level_for(after, levels) - MissionScoreNative::level_for(before, levels);
	if (gained <= 0) return 0;
	const Dictionary done = UcExchange::level_reward(character, gained);
	character["accountprops"] = Dictionary(done["character"])["accountprops"];
	return as_int(done["uc"]);
}

// _death_xp, false where the script would stop
bool death_xp(const Dictionary &simulator, const Dictionary &props, int64_t final_score, int64_t &r_xp) {
	Dictionary revived;
	if (!dict_at(simulator, "death_xp_revived", revived)) return false;
	int64_t paid = 0;
	if (!revived.is_empty()) {
		const Variant theirs = revived.get("charid", -1), ours = props.get("charid", -2);
		if (!num_ok(theirs) || !num_ok(ours)) return false;
		if (as_int(theirs) == as_int(ours)) {
			const Variant xp = revived.get("xp", 0);
			if (!num_ok(xp)) return false;
			paid = as_int(xp);
		}
	}
	r_xp = final_score - paid > 0 ? final_score - paid : 0; // maxi
	return true;
}

} // namespace

int64_t MissionRewards::callout_pick(const Dictionary &damage, double roll) {
	Array ids = damage.keys();
	if (ids.is_empty()) return 0;
	ids.sort();
	double total = 0.0;
	for (int64_t i = 0; i < ids.size(); ++i) total += std::pow(double(damage[ids[i]]), 2.0);
	if (total <= 0.0) {
		int64_t at = int64_t(roll * double(ids.size()));
		at = at < 0 ? 0 : (at > ids.size() - 1 ? ids.size() - 1 : at); // clampi
		return int64_t(ids[at]);
	}
	double at = (roll < 0.0 ? 0.0 : (roll > 1.0 ? 1.0 : roll)) * total; // clampf
	for (int64_t i = 0; i < ids.size(); ++i) {
		at -= std::pow(double(damage[ids[i]]), 2.0);
		if (at < 0.0) return int64_t(ids[i]);
	}
	return int64_t(ids[ids.size() - 1]);
}

void MissionRewards::tally(const Dictionary &mission_damage, const String &key, int64_t id, int64_t amount) {
	if (amount <= 0 || key.is_empty()) return;
	Dictionary all = mission_damage;
	if (!all.has(key)) {
		Dictionary entry;
		entry["damage"] = Dictionary();
		entry["called"] = false;
		all[key] = entry;
	}
	Dictionary damage = Dictionary(all[key])["damage"];
	damage[id] = int64_t(damage.get(id, int64_t(0))) + amount;
}

void MissionRewards::death_xp_paid(const Dictionary &simulator, const Dictionary &props, int64_t final_xp) {
	Dictionary sim = simulator;
	const Dictionary revived = sim.get("death_xp_revived", Dictionary());
	const int64_t paid = !revived.is_empty() && int64_t(revived.get("charid", -1)) == int64_t(props.get("charid", -2)) ? int64_t(revived.get("xp", 0)) : 0;
	sim.erase("death_xp_revived");
	Dictionary given;
	given["charid"] = int64_t(props.get("charid", 0));
	given["xp"] = final_xp > paid ? final_xp : paid; // maxi
	sim["death_xp_given"] = given;
}

Dictionary MissionRewards::charstat_add(const Dictionary &charprops, int64_t stat, int64_t amount) {
	Dictionary props = charprops;
	Array stats = props.get("stats", Array());
	for (int64_t i = 0; i < stats.size(); ++i) {
		if (stats[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary row = stats[i];
		if (int64_t(row.get("stat", 0)) == stat) {
			row["val"] = int64_t(row.get("val", 0)) + amount;
			props["stats"] = stats;
			return props;
		}
	}
	Dictionary row;
	row["stat"] = stat;
	row["val"] = amount;
	stats.append(row);
	props["stats"] = stats;
	return props;
}

Variant MissionRewards::deeds(const Dictionary &counts, const Dictionary &tables) {
	int64_t bits = 0;
	if (!deeds_of(counts, tables, bits)) return Variant();
	return bits;
}

Variant MissionRewards::level_uc(const Dictionary &character, int64_t before, int64_t after, const Dictionary &tables) {
	const Array levels = tables["levels"];
	const int64_t gained = MissionScoreNative::level_for(after, levels) - MissionScoreNative::level_for(before, levels);
	// level_reward hands back the same character without accountprops, whose
	// `.accountprops` the script then fails on
	if (gained > 0 && !character.has("accountprops")) return Variant();
	return add_level_uc(character, before, after, levels);
}

Variant MissionRewards::award_all(const Array &entries, const String &mission, int64_t zone, int64_t points, int64_t cap, const Dictionary &tables) {
	const int64_t stat = as_int(tables["zone_flag"]) | zone;
	const int64_t max_xp = as_int(tables["max_xp"]);
	const Array levels = tables["levels"];
	// every entry first: nothing changes where the script would stop on one
	for (int64_t i = 0; i < entries.size(); ++i) {
		if (entries[i].get_type() != Variant::ARRAY || Array(entries[i]).size() < 2 || Array(entries[i])[1].get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary character = Array(entries[i])[1];
		// shell_stats(character.charprops) takes a Dictionary
		if (!character.has("charprops") || Variant(character["charprops"]).get_type() != Variant::DICTIONARY) return Variant();
		Dictionary simulator, counts, account, progress;
		if (!dict_at(character, "_simulator", simulator) || !num_ok(simulator.get("experience", 0))) return Variant();
		if (!dict_at(simulator, "mission_completions", counts) || !num_ok(counts.get(mission, 0))) return Variant();
		// _deeds over the counts with this one raised
		const Array keys = counts.keys();
		for (int64_t k = 0; k < keys.size(); ++k) {
			if (Variant(keys[k]) == Variant(mission)) continue;
			const Variant value = counts[keys[k]];
			if (!num_ok(value)) return Variant();
			if (as_int(value) > 0 && !str_ok(keys[k])) return Variant();
		}
		if (!dict_at(character, "accountprops", account) || !dict_at(account, "progress", progress)) return Variant();
	}
	Array out;
	for (int64_t i = 0; i < entries.size(); ++i) {
		const Array entry = entries[i];
		Dictionary character = entry[1];
		const int64_t previous = as_int(MissionScoreNative::shell_stats(character["charprops"]).get(stat, 0));
		Dictionary simulator, counts;
		dict_at(character, "_simulator", simulator);
		int64_t before = as_int(simulator.get("experience", 0));
		before = before < 0 ? 0 : (before > max_xp ? max_xp : before); // clampi
		const int64_t after = MissionScoreNative::award_xp(before, previous, points, cap, max_xp);
		dict_at(simulator, "mission_completions", counts);
		counts[mission] = as_int(counts.get(mission, 0)) + 1;
		simulator["mission_completions"] = counts;
		simulator["experience"] = after;
		simulator["level"] = MissionScoreNative::level_for(after, levels);
		character["_simulator"] = simulator;
		character["charprops"] = charstat_add(character["charprops"], stat, 1);
		int64_t deeds = 0;
		deeds_of(counts, tables, deeds);
		put_account_score(character, after, deeds);
		const int64_t uc = add_level_uc(character, before, after, levels);
		Dictionary row;
		row["id"] = as_int(entry[0]);
		row["mission"] = mission;
		row["zone"] = zone;
		row["previous"] = previous;
		row["cap"] = cap;
		row["gain"] = after - before;
		row["before"] = before;
		row["after"] = after;
		row["deeds"] = deeds;
		Dictionary award;
		award["row"] = row;
		award["level_uc"] = uc;
		out.append(award);
	}
	return out;
}

Variant MissionRewards::score_sheet(const Dictionary &props, const Dictionary &simulator, const Array &tiers, bool award, const Dictionary &tables) {
	const Variant experience_value = simulator.get("experience", 0);
	if (!num_ok(experience_value)) return Variant();
	const int64_t experience = as_int(experience_value);
	const int64_t zone_flag = as_int(tables["zone_flag"]);
	const int64_t max_xp = as_int(tables["max_xp"]);
	const Dictionary stats = MissionScoreNative::shell_stats(props);
	const int64_t base = MissionScoreNative::shell_base_score(stats, tables["zone_score"], zone_flag, max_xp);
	// SCOREBONUS_GEAR: 100 per equipped item tier, at most the base (INFERRED,
	// retail_game.gd show_score)
	int64_t gear = 0;
	for (int64_t i = 0; i < tiers.size(); ++i) {
		const int64_t tier = as_int(tiers[i]);
		gear += (tier > 0 ? tier : 0) * 100;
	}
	gear = gear < base ? gear : base; // mini
	Array bonuses;
	if (gear > 0) {
		Dictionary bonus;
		bonus["bonus"] = tables["bonus_gear"];
		bonus["value"] = gear;
		bonuses.append(bonus);
	}
	Dictionary completions;
	if (!dict_at(simulator, "mission_completions", completions)) return Variant();
	int64_t normal = 0, elite = 0, normal_done = 0, elite_done = 0;
	const Dictionary zones = tables["zones"];
	const Array missions = zones.keys();
	for (int64_t i = 0; i < missions.size(); ++i) {
		const String mission = missions[i];
		// efb..etl and sc_elite are elite; hulk_normal and sc are not
		const bool is_elite = mission.begins_with("e") || mission.ends_with("_elite");
		if (is_elite) elite += 1;
		else normal += 1;
		if (as_int(stats.get(zone_flag | as_int(zones[missions[i]]), 0)) > 0) {
			if (is_elite) elite_done += 1;
			else normal_done += 1;
		}
	}
	// SCOREBONUS_ALL_MISSION / ALL_ELITE_MISSION: 1000 / 2000 (INFERRED)
	if (normal > 0 && normal_done == normal) {
		Dictionary bonus;
		bonus["bonus"] = tables["bonus_all"];
		bonus["value"] = int64_t(1000);
		bonuses.append(bonus);
	}
	if (elite > 0 && elite_done == elite) {
		Dictionary bonus;
		bonus["bonus"] = tables["bonus_elite"];
		bonus["value"] = int64_t(2000);
		bonuses.append(bonus);
	}
	int64_t final_score = base;
	for (int64_t i = 0; i < bonuses.size(); ++i) final_score += as_int(Dictionary(bonuses[i])["value"]);
	int64_t after = experience;
	if (award) {
		int64_t paid = 0;
		if (!death_xp(simulator, props, final_score, paid)) return Variant();
		after = experience + paid < max_xp ? experience + paid : max_xp; // mini
	}
	int64_t deeds = 0;
	if (!deeds_of(completions, tables, deeds)) return Variant();
	Dictionary score;
	score["basescore"] = base;
	score["bonuses"] = bonuses;
	score["finalscore"] = final_score;
	score["prevtotalscore"] = experience;
	Dictionary shell = props;
	shell["score"] = score;
	Dictionary sheet;
	sheet["base"] = base;
	sheet["bonuses"] = bonuses;
	sheet["final"] = final_score;
	sheet["before"] = experience;
	sheet["after"] = after;
	sheet["deeds"] = deeds;
	return sheet;
}

void MissionRewards::_bind_methods() {
	ClassDB::bind_static_method("MissionRewards", D_METHOD("callout_pick", "damage", "roll"), &MissionRewards::callout_pick);
	ClassDB::bind_static_method("MissionRewards", D_METHOD("tally", "mission_damage", "key", "id", "amount"), &MissionRewards::tally);
	ClassDB::bind_static_method("MissionRewards", D_METHOD("death_xp_paid", "simulator", "props", "final_xp"), &MissionRewards::death_xp_paid);
	ClassDB::bind_static_method("MissionRewards", D_METHOD("charstat_add", "charprops", "stat", "amount"), &MissionRewards::charstat_add);
	ClassDB::bind_static_method("MissionRewards", D_METHOD("deeds", "counts", "tables"), &MissionRewards::deeds);
	ClassDB::bind_static_method("MissionRewards", D_METHOD("level_uc", "character", "before", "after", "tables"), &MissionRewards::level_uc);
	ClassDB::bind_static_method("MissionRewards", D_METHOD("award_all", "entries", "mission", "zone", "points", "cap", "tables"), &MissionRewards::award_all);
	ClassDB::bind_static_method("MissionRewards", D_METHOD("score_sheet", "props", "simulator", "tiers", "award", "tables"), &MissionRewards::score_sheet);
}
