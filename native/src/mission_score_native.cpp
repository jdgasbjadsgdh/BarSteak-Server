#include "mission_score_native.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>

using namespace godot;

void MissionScoreNative::_bind_methods() {
	ClassDB::bind_static_method("MissionScoreNative", D_METHOD("mission_key", "map_id", "maps"), &MissionScoreNative::mission_key);
	ClassDB::bind_static_method("MissionScoreNative", D_METHOD("shell_stats", "charprops"), &MissionScoreNative::shell_stats);
	ClassDB::bind_static_method("MissionScoreNative", D_METHOD("shell_base_score", "stats", "zones", "zone_flag", "max_xp"),
			&MissionScoreNative::shell_base_score);
	ClassDB::bind_static_method("MissionScoreNative", D_METHOD("times_completed", "previous_count", "cap"), &MissionScoreNative::times_completed);
	ClassDB::bind_static_method("MissionScoreNative", D_METHOD("level_bound", "level", "upper", "thresholds"), &MissionScoreNative::level_bound);
	ClassDB::bind_static_method("MissionScoreNative", D_METHOD("level_for", "total", "thresholds"), &MissionScoreNative::level_for);
	ClassDB::bind_static_method("MissionScoreNative", D_METHOD("animation_ms", "before", "after", "thresholds"), &MissionScoreNative::animation_ms);
	ClassDB::bind_static_method("MissionScoreNative", D_METHOD("award_xp", "before", "previous_count", "points", "cap", "max_xp"),
			&MissionScoreNative::award_xp);
	ClassDB::bind_static_method("MissionScoreNative", D_METHOD("result", "map_id", "previous_count", "previous_xp", "level_cap", "maps", "missions", "max_xp"),
			&MissionScoreNative::result);
}

String MissionScoreNative::mission_key(const String &map_id, const Dictionary &maps) {
	return maps.get(map_id.get_slice("@", 0), String());
}

Dictionary MissionScoreNative::shell_stats(const Dictionary &charprops) {
	Dictionary stats;
	const Array rows = charprops.get("stats", Array());
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (rows[i].get_type() != Variant::DICTIONARY) continue;
		const Dictionary row = rows[i];
		const int64_t stat = row.get("stat", int64_t(0));
		stats[stat] = int64_t(row.get("val", int64_t(0)));
	}
	return stats;
}

int64_t MissionScoreNative::shell_base_score(const Dictionary &stats, const Dictionary &zones,
		int64_t zone_flag, int64_t max_xp) {
	const Array zone_ids = zones.keys();
	int64_t base = 0;
	for (int64_t i = 0; i < zone_ids.size(); ++i) {
		const Variant &zone = zone_ids[i];
		const Array info = zones[zone];
		const int64_t cap = info[1];
		const int64_t count = std::max(int64_t(stats.get(zone_flag | int64_t(zone), int64_t(0))), int64_t(0));
		base += int64_t(info[0]) * (cap < 0 ? count : std::min(count, cap));
	}
	// INFERRED from the community score table. One point per five kills
	// up to 100, then the ally, mission, callout and secret counters.
	const int64_t kills = std::max(int64_t(stats.get(int64_t(10), int64_t(0))), int64_t(0));
	base += std::min(kills / 5, int64_t(100));
	base += int64_t(stats.get(int64_t(12), int64_t(0))) +
			5 * int64_t(stats.get(int64_t(20), int64_t(0))) +
			10 * int64_t(stats.get(int64_t(8), int64_t(0))) +
			5 * int64_t(stats.get(int64_t(9), int64_t(0)));
	return std::clamp(base, int64_t(0), max_xp);
}

String MissionScoreNative::times_completed(int64_t previous_count, int64_t cap) {
	if (cap < 0) return String::num_int64(previous_count + 1);
	if (previous_count >= cap) return "MAX";
	return String::num_int64(previous_count + 1) + "/" + String::num_int64(cap);
}

int64_t MissionScoreNative::level_bound(int64_t level, bool upper, const Array &thresholds) {
	const int64_t index = std::max(level, int64_t(0)) - (upper ? 0 : 1);
	return thresholds[std::clamp(index, int64_t(0), thresholds.size() - 1)];
}

int64_t MissionScoreNative::level_for(int64_t total, const Array &thresholds) {
	// score::scoreLevel_ treats each cutoff as the start of the next level.
	int64_t first = 1;
	int64_t end = thresholds.size();
	while (first < end) {
		const int64_t middle = first + (end - first) / 2;
		if (total < int64_t(thresholds[middle])) end = middle;
		else first = middle + 1;
	}
	return first;
}

int64_t MissionScoreNative::animation_ms(int64_t before, int64_t after, const Array &thresholds) {
	// XPLevelBars::XPLevelBars: 10 ms per XP, at least 2 s per level gained.
	return std::max(10 * std::max(after - before, int64_t(0)),
			2000 * std::max(level_for(after, thresholds) - level_for(before, thresholds), int64_t(0)));
}

int64_t MissionScoreNative::award_xp(int64_t before, int64_t previous_count, int64_t points, int64_t cap, int64_t max_xp) {
	const int64_t gain = cap < 0 || previous_count < cap ? points : 0;
	return std::min(before + gain, max_xp);
}

Dictionary MissionScoreNative::result(const String &map_id, int64_t previous_count, int64_t previous_xp,
		int64_t level_cap, const Dictionary &maps, const Dictionary &missions, int64_t max_xp) {
	const String mission = mission_key(map_id, maps);
	if (mission.is_empty()) return Dictionary();
	const Array info = missions[mission];
	const int64_t limit = info[2];
	const int64_t before = std::clamp(previous_xp, int64_t(0), max_xp);
	const int64_t after = award_xp(before, previous_count, info[1], limit, max_xp);
	const int64_t count = std::max(previous_count, int64_t(0));
	Dictionary out;
	out["mission"] = mission;
	out["source_map"] = map_id;
	out["title"] = String(info[0]);
	out["zone"] = String(info[3]);
	out["previous_count"] = count;
	out["count"] = std::min(count, max_xp - 1) + 1;
	out["limit"] = limit;
	out["xp_gain"] = after - before;
	out["xp_before"] = before;
	out["xp_after"] = after;
	out["max_level"] = std::clamp(level_cap, int64_t(1), int64_t(20));
	return out;
}
