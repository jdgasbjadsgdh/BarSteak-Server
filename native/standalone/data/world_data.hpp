#pragma once

// game/scripts/world/world_data.gd for the standalone server: the exported
// r4 map packs, one folder per map under res://data/world, every file
// gzipped JSON, parsed with Godot's semantics and cached.

#include <godot_cpp/variant/variant.hpp>

#include <string>
#include <vector>

namespace bs::data {

struct LoadTiming {
	double read_us = 0, inflate_us = 0, parse_us = 0;
	size_t compressed_bytes = 0, json_bytes = 0;
};

class WorldData {
public:
	static godot::String path(const godot::String &p_map_id, const godot::String &p_file);
	static bool has(const godot::String &p_map_id, const godot::String &p_file = "world");
	// The parsed file, cached; null when it is missing or unreadable.
	static godot::Variant load(const godot::String &p_map_id, const godot::String &p_file = "world", LoadTiming *r_timing = nullptr);
	static bool cached(const godot::String &p_map_id, const godot::String &p_file = "world");
	static void clear_cache();
	// every <name>.json.gz directly in the map's folder, sorted (DirAccess order)
	static std::vector<std::string> files(const godot::String &p_map_id);
};

} // namespace bs::data
