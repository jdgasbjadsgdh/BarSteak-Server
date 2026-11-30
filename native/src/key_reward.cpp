#include "key_reward.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <algorithm>
#include <utility>
#include <vector>

using namespace godot;

namespace {

const int64_t TOP = 5;
const int64_t PER_WINNER = 1;

// KEY_DAMAGE_MINIMUM: the damage a player must be strictly OVER, in the
// whole mission, to earn keys there. USER-STATED 2026-11-10 ("over 100
// damage in efb and eff, 300 in efc and evq, 500 in eub and est, and 1000 in
// egy and etl"). Keyed by MissionScore.mission_key, so a full run (efb_run)
// and its standalone boss map (ice_boss) share a row. Tune here.
struct Minimum {
	const char *mission;
	int64_t over;
};
const Minimum KEY_DAMAGE_MINIMUM[] = {
	{"efb", 100}, {"eff", 100},
	// the normal Frozen Blight (fb_run): EFB's (the main session: "use EFB's
	// 100 unless the data says otherwise"; the recordings say nothing of it)
	{"fb", 100},
	// the normal Fire Forest (ff_run): EFF's, as fb took EFB's (its
	// recordings say nothing of the callout keys)
	{"ff", 100},
	// the normal Underground Base (ub_run): EUB's, as fb takes EFB's
	// (INFERRED; the recordings say nothing of keys)
	{"ub", 500},
	{"efc", 300}, {"evq", 300},
	// the normal Vanquished (vq_run): EVQ's, as fb took EFB's (INFERRED: the
	// recordings say nothing of it)
	{"vq", 300},
	// the normal Fungus Cave (fc_run): EFC's, as fb takes EFB's (INFERRED)
	{"fc", 300},
	{"eub", 500}, {"est", 500},
	// the normal Strands (st_run): EST's, as fb takes EFB's (INFERRED: the
	// recordings say nothing of it)
	{"st", 500},
	{"egy", 1000}, {"etl", 1000},
};
// Every mission the table does not name (the Star Cathedral, the Hive, the
// regular Graveyard): the first rule, "less than 1000 ... cant get keys".
const int64_t DEFAULT_MINIMUM = 1000;
// PlayerCharacter::PlayerCharacter clamps each zone's count to 0..20
// (DECOMPILED 0x100022ba0); applyBoost STAT_KEY adds nothing past 20.
const int64_t MAX_HELD = 20;
// enumNames::zoneNames has 20 zones; applyBoost rejects a subtype past them.
const int64_t NUM_ZONE = 20;

int64_t damage_of(const Dictionary &damage, const Variant &id) {
	return std::max<int64_t>(0, (int64_t)damage[id]);
}

} // namespace

int64_t KeyReward::top() { return TOP; }

int64_t KeyReward::default_minimum() { return DEFAULT_MINIMUM; }

int64_t KeyReward::minimum_damage(const String &mission) {
	for (const Minimum &row : KEY_DAMAGE_MINIMUM)
		if (mission == row.mission) return row.over;
	return DEFAULT_MINIMUM;
}

int64_t KeyReward::per_winner() { return PER_WINNER; }

PackedInt64Array KeyReward::ranking(const Dictionary &damage) {
	std::vector<std::pair<int64_t, int64_t>> rows; // (damage, id)
	Array ids = damage.keys();
	for (int64_t i = 0; i < ids.size(); i++) rows.emplace_back(damage_of(damage, ids[i]), (int64_t)ids[i]);
	std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
		return a.first != b.first ? a.first > b.first : a.second < b.second;
	});
	PackedInt64Array out;
	for (const auto &row : rows) out.push_back(row.second);
	return out;
}

PackedInt64Array KeyReward::winners(const Dictionary &damage, int64_t minimum) {
	PackedInt64Array ranked = ranking(damage), out;
	for (int64_t i = 0; i < ranked.size() && i < TOP; i++)
		if (damage_of(damage, ranked[i]) > minimum) out.push_back(ranked[i]);
	return out;
}

String KeyReward::announcement(const PackedStringArray &names) {
	int64_t n = names.size();
	if (n == 0) return String();
	if (n == 1) return names[0] + String(" was granted keys!");
	if (n == 2) return names[0] + String(" and ") + names[1] + String(" were granted keys!");
	String out;
	for (int64_t i = 0; i < n - 1; i++) out += names[i] + String(", ");
	return out + String("and ") + names[n - 1] + String(" were granted keys!");
}

int64_t KeyReward::zone(int64_t portal_zone, bool keyless, const Dictionary &mix, double roll) {
	if (portal_zone >= 0) return portal_zone;
	if (!keyless || mix.is_empty()) return -1;
	// MissionChests._pick's order: the table's own, each zone its weight
	Array zones = mix.keys();
	double total = 0.0;
	for (int64_t i = 0; i < zones.size(); i++) total += std::max(0.0, (double)mix[zones[i]]);
	if (total <= 0.0) return -1;
	double at = std::clamp(roll, 0.0, 1.0) * total;
	for (int64_t i = 0; i < zones.size(); i++) {
		at -= std::max(0.0, (double)mix[zones[i]]);
		if (at < 0.0) return (int64_t)zones[i];
	}
	return (int64_t)zones[zones.size() - 1];
}

int64_t KeyReward::held(const Dictionary &character, int64_t zone) {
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

Dictionary KeyReward::add_keys(const Dictionary &character, int64_t zone, int64_t n) {
	Dictionary out = character.duplicate(true);
	if (zone < 0 || zone >= NUM_ZONE) return out;
	Dictionary account = out.get("accountprops", Dictionary());
	Dictionary progress = account.get("progress", Dictionary());
	Array keys = progress.get("keys", Array());
	int64_t now = std::min<int64_t>(MAX_HELD, std::max<int64_t>(0, held(character, zone) + n));
	Array next;
	bool placed = false;
	for (int64_t i = 0; i < keys.size(); i++) {
		if (keys[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary entry = keys[i];
		if ((int64_t)entry.get("zone", -1) != zone) {
			next.push_back(entry);
			continue;
		}
		if (placed) continue; // one row a zone
		entry["count"] = now;
		next.push_back(entry);
		placed = true;
	}
	if (!placed) {
		Dictionary entry;
		entry["zone"] = zone;
		entry["count"] = now;
		next.push_back(entry);
	}
	progress["keys"] = next;
	account["progress"] = progress;
	out["accountprops"] = account;
	return out;
}

void KeyReward::_bind_methods() {
	ClassDB::bind_static_method("KeyReward", D_METHOD("top"), &KeyReward::top);
	ClassDB::bind_static_method("KeyReward", D_METHOD("minimum_damage", "mission"), &KeyReward::minimum_damage);
	ClassDB::bind_static_method("KeyReward", D_METHOD("default_minimum"), &KeyReward::default_minimum);
	ClassDB::bind_static_method("KeyReward", D_METHOD("per_winner"), &KeyReward::per_winner);
	ClassDB::bind_static_method("KeyReward", D_METHOD("ranking", "damage"), &KeyReward::ranking);
	ClassDB::bind_static_method("KeyReward", D_METHOD("winners", "damage", "minimum"), &KeyReward::winners);
	ClassDB::bind_static_method("KeyReward", D_METHOD("announcement", "names"), &KeyReward::announcement);
	ClassDB::bind_static_method("KeyReward", D_METHOD("zone", "portal_zone", "keyless", "mix", "roll"), &KeyReward::zone);
	ClassDB::bind_static_method("KeyReward", D_METHOD("add_keys", "character", "zone", "n"), &KeyReward::add_keys);
	ClassDB::bind_static_method("KeyReward", D_METHOD("held", "character", "zone"), &KeyReward::held);
}
