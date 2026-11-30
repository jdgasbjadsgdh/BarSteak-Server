#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <array>
#include <unordered_map>
#include <vector>

// CityMission.Grid (game/scripts/missions/city.gd) in native code
// (USER-STATED 2026-10-26: "Port everything"): the boxes in 256 px cells, a
// grid over a base one, query_all (every entry of the cells, repeats too) and
// query (each entry once, told apart by the same "kind|str(box)" key). The
// city controller rebuilds its crate grid every 1/60 s and asks it for every
// move. Same entries (the same arrays), same order; the GDScript Grid is the
// reference (tools/world_native_verify) and a shell over this one.
class MissionGrid : public godot::RefCounted {
	GDCLASS(MissionGrid, godot::RefCounted)

public:
	struct Entry {
		godot::Variant entry;
		std::array<double, 4> box;
		int64_t kind = 0;
		mutable godot::String key;
		mutable bool keyed = false;
	};

private:
	double cell = 256.0;
	std::vector<Entry> entries;
	std::unordered_map<int64_t, std::vector<int64_t>> cells;
	godot::Ref<MissionGrid> base;

	const godot::String &key_of(const Entry &e) const;
	void collect(int64_t at, godot::Array &out, std::vector<godot::String> &seen) const;

protected:
	static void _bind_methods();

public:
	static int64_t cell_key(int64_t x, int64_t y);
	void setup(const godot::Array &list, const godot::Variant &under);
	godot::Array query_all(const godot::Array &r) const;
	godot::Array query(const godot::Array &r) const;

	// for MissionKernel: the boxes in a cell (this grid's only)
	const std::unordered_map<int64_t, std::vector<int64_t>> &cell_map() const { return cells; }
	const std::vector<Entry> &all_entries() const { return entries; }
	double cell_size() const { return cell; }
};
