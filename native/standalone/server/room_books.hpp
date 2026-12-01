// A run room's books by size, for finding what accumulates over a room's
// life (heavy-rooms session, 2026-11-30). BARSTEAK_ROOM_BOOKS=<n>: a
// ROOM_BOOKS line every n-th publication of each room; unset: nothing.
#pragma once

#include <bs_compat/core.hpp>
#include <cstdlib>
#include <string>

namespace standalone {

// every n-th publication (0: never)
inline int64_t room_books_every() {
	static const int64_t every = []() {
		const char *v = std::getenv("BARSTEAK_ROOM_BOOKS");
		return v != nullptr ? int64_t(std::atoll(v)) : int64_t(0);
	}();
	return every;
}

// "name=size" for each Dictionary or Array entry of `record` (sizes > 0)
inline std::string record_sizes(const godot::Dictionary &record) {
	std::string out;
	const godot::Array keys = record.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const godot::Variant v = record[keys[i]];
		int64_t n = -1;
		if (v.get_type() == godot::Variant::DICTIONARY) n = godot::Dictionary(v).size();
		else if (v.get_type() == godot::Variant::ARRAY) n = godot::Array(v).size();
		if (n <= 0) continue;
		out += " ";
		out += godot::String(keys[i]).utf8().get_data();
		out += "=" + std::to_string(n);
	}
	return out;
}

} // namespace standalone
