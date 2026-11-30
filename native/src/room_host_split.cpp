#include "room_host_split.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/templates/sort_array.hpp>

#include <cmath>
#include <vector>

using namespace godot;

namespace {

// Godot's Array.sort_custom is SortArray (an unstable introsort) over the
// elements with the script's comparison; godot-cpp's SortArray is the same
// algorithm, so equal-size runs end up in the same order as the script's.
struct LongerFirst {
	bool operator()(const Variant &x, const Variant &y) const { return Array(x).size() > Array(y).size(); }
};

bool entry_or_boss(const String &role) { return role == "entry" || role == "boss"; }

} // namespace

Array RoomHostSplit::cathedral_parts(const Dictionary &manifest, const Array &roles, int64_t count, const String &keep) {
	const Dictionary route = manifest.get("typed_route", Dictionary());
	const Array arms = Dictionary(route.get("topology", Dictionary())).get("arms", Array());
	Dictionary neighbours;
	const Array edges = route.get("edges", Array());
	for (int64_t i = 0; i < edges.size(); ++i) {
		const Dictionary edge = edges[i];
		const String a = edge.get("a", ""), b = edge.get("b", "");
		if (!neighbours.has(a)) neighbours[a] = Array();
		if (!neighbours.has(b)) neighbours[b] = Array();
		Array(neighbours[a]).append(b);
		Array(neighbours[b]).append(a);
	}
	Dictionary group_of;
	Array groups;
	for (int64_t i = 0; i < arms.size(); ++i) {
		const Array arm_rooms = Dictionary(arms[i]).get("rooms", Array());
		Array rooms_of_arm;
		for (int64_t r = 0; r < arm_rooms.size(); ++r) {
			const String role = arm_rooms[r];
			if (group_of.has(role) || entry_or_boss(role)) continue;
			group_of[role] = groups.size();
			rooms_of_arm.append(role);
		}
		groups.append(rooms_of_arm);
	}
	// the rooms off an arm join it, nearest first
	bool grew = true;
	while (grew) {
		grew = false;
		for (int64_t i = 0; i < roles.size(); ++i) {
			const String role = roles[i];
			if (group_of.has(role) || entry_or_boss(role)) continue;
			const Array others = neighbours.get(role, Array());
			for (int64_t o = 0; o < others.size(); ++o) {
				const String other = others[o];
				if (group_of.has(other)) {
					group_of[role] = group_of[other];
					Array(groups[int64_t(group_of[other])]).append(role);
					grew = true;
					break;
				}
			}
		}
	}
	// the room part 0 was built for stays there (out of any arm)
	if (keep != "entry" && group_of.has(keep)) {
		Array(groups[int64_t(group_of[keep])]).erase(keep);
		group_of.erase(keep);
	}
	Array parts;
	for (int64_t i = 0; i < count; ++i) parts.append(Array());
	bool has_boss = false;
	for (int64_t i = 0; i < roles.size(); ++i) {
		const String role = roles[i];
		if (role == "boss" && keep != "boss") {
			has_boss = true;
			continue;
		}
		if (!group_of.has(role)) Array(parts[0]).append(role);
	}
	if (count <= 1) {
		for (int64_t g = 0; g < groups.size(); ++g) Array(parts[0]).append_array(groups[g]);
		if (has_boss) Array(parts[0]).append("boss");
		return parts;
	}
	// A long arm is cut into runs of neighbouring rooms (in door order from its
	// root); MEASURED 2026-11-17 (retail_game.gd _cathedral_parts).
	int64_t total = 0;
	for (int64_t g = 0; g < groups.size(); ++g) total += Array(groups[g]).size();
	const int64_t spread = int64_t(std::ceil(double(total) / double(count - 1)));
	const int64_t most = spread > 4 ? spread : 4; // maxi(4, ceili(...))
	Array chunks;
	for (int64_t g = 0; g < groups.size(); ++g) {
		const Array group = groups[g];
		Dictionary members;
		for (int64_t r = 0; r < group.size(); ++r) members[group[r]] = true;
		const String root = Dictionary(arms[g]).get("root", !group.is_empty() ? group[0] : Variant(""));
		Array ordered;
		Array queue;
		if (members.has(root)) queue.append(root);
		Dictionary seen;
		seen[root] = true;
		while (!queue.is_empty()) {
			const String at = queue.pop_front();
			ordered.append(at);
			const Array others = neighbours.get(at, Array());
			for (int64_t o = 0; o < others.size(); ++o) {
				const String other = others[o];
				if (members.has(other) && !seen.has(other)) {
					seen[other] = true;
					queue.append(other);
				}
			}
		}
		for (int64_t r = 0; r < group.size(); ++r)
			if (!seen.has(group[r])) ordered.append(group[r]);
		for (int64_t start = 0; start < ordered.size(); start += most) chunks.append(ordered.slice(start, start + most));
	}
	// the largest runs first, each to the part with the fewest rooms
	if (chunks.size() > 1) {
		std::vector<Variant> runs;
		runs.reserve(size_t(chunks.size()));
		for (int64_t c = 0; c < chunks.size(); ++c) runs.push_back(chunks[c]);
		SortArray<Variant, LongerFirst, true> sorter;
		sorter.sort(runs.data(), int64_t(runs.size()));
		for (int64_t c = 0; c < chunks.size(); ++c) chunks[c] = runs[size_t(c)];
	}
	if (has_boss) chunks.append(Array::make("boss"));
	for (int64_t c = 0; c < chunks.size(); ++c) {
		int64_t best = 1;
		for (int64_t p = 1; p < count; ++p)
			if (Array(parts[p]).size() < Array(parts[best]).size()) best = p;
		Array(parts[best]).append_array(chunks[c]);
	}
	return parts;
}

Variant RoomHostSplit::remember_generators(Dictionary known, int64_t instance, const Variant &gens_value, bool outbound) {
	const Variant told_value = known.get(instance, Array());
	if (gens_value.get_type() != Variant::ARRAY || told_value.get_type() != Variant::ARRAY) return Variant();
	const Array gens = gens_value, told = told_value;
	Array updated = told.duplicate();
	// Compare every entry with the old list, so duplicate fresh entries
	// stay in their original order just as in the script's filter.
	for (int64_t i = 0; i < gens.size(); ++i) {
		if (!told.has(gens[i])) updated.append(gens[i]);
	}
	if (outbound && updated.size() == told.size()) return false;
	known[instance] = updated;
	return true;
}

void RoomHostSplit::_bind_methods() {
	ClassDB::bind_static_method("RoomHostSplit", D_METHOD("cathedral_parts", "manifest", "roles", "count", "keep"), &RoomHostSplit::cathedral_parts);
}
