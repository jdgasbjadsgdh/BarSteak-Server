#include "mission_grid.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

using namespace godot;

void MissionGrid::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "entries", "under"), &MissionGrid::setup);
	ClassDB::bind_method(D_METHOD("query_all", "r"), &MissionGrid::query_all);
	ClassDB::bind_method(D_METHOD("query", "r"), &MissionGrid::query);
}

int64_t MissionGrid::cell_key(int64_t x, int64_t y) {
	return (int64_t)(((uint64_t)(uint32_t)x << 32) | (uint64_t)(uint32_t)y);
}

// Grid._init
void MissionGrid::setup(const Array &list, const Variant &under) {
	base = Ref<MissionGrid>(Object::cast_to<MissionGrid>((Object *)under));
	entries.clear();
	cells.clear();
	entries.reserve(list.size());
	for (int64_t i = 0; i < list.size(); i++) {
		Array entry = list[i];
		Array box = entry[0];
		Entry e;
		e.entry = list[i];
		e.box = { (double)box[0], (double)box[1], (double)box[2], (double)box[3] };
		e.kind = entry[1];
		entries.push_back(e);
		int64_t idx = (int64_t)entries.size() - 1;
		int64_t x0 = (int64_t)std::floor(e.box[0] / cell), x1 = (int64_t)std::floor((e.box[0] + e.box[2]) / cell);
		int64_t y0 = (int64_t)std::floor(e.box[1] / cell), y1 = (int64_t)std::floor((e.box[1] + e.box[3]) / cell);
		for (int64_t x = x0; x <= x1; x++) {
			for (int64_t y = y0; y <= y1; y++) {
				cells[cell_key(x, y)].push_back(idx);
			}
		}
	}
}

// "%d|%s" % [int(entry[1]), str(entry[0])], made the first time it is asked
const String &MissionGrid::key_of(const Entry &e) const {
	if (!e.keyed) {
		e.key = String::num_int64(e.kind) + "|" + UtilityFunctions::str(((Array)e.entry)[0]);
		e.keyed = true;
	}
	return e.key;
}

// Grid._collect
void MissionGrid::collect(int64_t at, Array &out, std::vector<String> &seen) const {
	auto it = cells.find(at);
	if (it == cells.end()) {
		return;
	}
	for (int64_t idx : it->second) {
		const Entry &e = entries[idx];
		const String &key = key_of(e);
		bool known = false;
		for (const String &s : seen) {
			if (s == key) {
				known = true;
				break;
			}
		}
		if (!known) {
			seen.push_back(key);
			out.push_back(e.entry);
		}
	}
}

// Grid.query_all
Array MissionGrid::query_all(const Array &r) const {
	Array out;
	double r0 = r[0], r1 = r[1], r2 = r[2], r3 = r[3];
	int64_t x0 = (int64_t)std::floor(r0 / cell), x1 = (int64_t)std::floor((r0 + r2) / cell);
	int64_t y0 = (int64_t)std::floor(r1 / cell), y1 = (int64_t)std::floor((r1 + r3) / cell);
	for (int64_t gx = x0; gx <= x1; gx++) {
		for (int64_t gy = y0; gy <= y1; gy++) {
			int64_t at = cell_key(gx, gy);
			if (base.is_valid()) {
				auto b = base->cells.find(at);
				if (b != base->cells.end()) {
					for (int64_t idx : b->second) {
						out.push_back(base->entries[idx].entry);
					}
				}
			}
			auto own = cells.find(at);
			if (own != cells.end()) {
				for (int64_t idx : own->second) {
					out.push_back(entries[idx].entry);
				}
			}
		}
	}
	return out;
}

// Grid.query
Array MissionGrid::query(const Array &r) const {
	Array out;
	std::vector<String> seen;
	double r0 = r[0], r1 = r[1], r2 = r[2], r3 = r[3];
	int64_t x0 = (int64_t)std::floor(r0 / cell), x1 = (int64_t)std::floor((r0 + r2) / cell);
	int64_t y0 = (int64_t)std::floor(r1 / cell), y1 = (int64_t)std::floor((r1 + r3) / cell);
	for (int64_t gx = x0; gx <= x1; gx++) {
		for (int64_t gy = y0; gy <= y1; gy++) {
			int64_t at = cell_key(gx, gy);
			if (base.is_valid()) {
				base->collect(at, out, seen);
			}
			collect(at, out, seen);
		}
	}
	return out;
}
