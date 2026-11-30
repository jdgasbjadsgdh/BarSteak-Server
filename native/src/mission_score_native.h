#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

class MissionScoreNative : public godot::RefCounted {
	GDCLASS(MissionScoreNative, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::String mission_key(const godot::String &map_id, const godot::Dictionary &maps);
	static godot::Dictionary shell_stats(const godot::Dictionary &charprops);
	static int64_t shell_base_score(const godot::Dictionary &stats, const godot::Dictionary &zones,
			int64_t zone_flag, int64_t max_xp);
	static godot::String times_completed(int64_t previous_count, int64_t cap);
	static int64_t level_bound(int64_t level, bool upper, const godot::Array &thresholds);
	static int64_t level_for(int64_t total, const godot::Array &thresholds);
	static int64_t animation_ms(int64_t before, int64_t after, const godot::Array &thresholds);
	static int64_t award_xp(int64_t before, int64_t previous_count, int64_t points, int64_t cap, int64_t max_xp);
	static godot::Dictionary result(const godot::String &map_id, int64_t previous_count, int64_t previous_xp,
			int64_t level_cap, const godot::Dictionary &maps, const godot::Dictionary &missions, int64_t max_xp);
};
