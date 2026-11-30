// Elite Undercity rooms built from recorded chambers, in game only
// (retail_floors without recorded_floors). The reference is
// research/tools/eub_gen/procgen.py: the same algorithm and the same draws
// (PyRandom seeded with the same string), from the chamber catalogue
// research/tools/eub_gen/export_chambers.py writes to
// data/world/eub_run/chambers.json.gz.
//
// USER-STATED (2026-11-12, via the main session): "make sure eub is also
// procedurally generated, this is the most important part eub is very
// varied". MEASURED (research/tools/eub_gen, research/docs/
// MAPWORK_COMPARISON.md): live EUB never repeats a room (32 first visits,
// all distinct); every recorded room is closed walled chambers joined by
// telepad pairs, each switch and its doors inside one chamber (374/374), and
// 10 of the 14 chamber layouts seen more than once appear on more than one
// floor.
#pragma once

#include <godot_cpp/variant/dictionary.hpp>

#include <cstdint>
#include <string>

namespace fullrun {
namespace eub {

class ChamberRooms {
public:
	// false with *error set on a broken file; true (and inactive) when the
	// file is absent
	bool load(std::string *error);
	bool has(const std::string &role) const;
	// a room row in the eub-run-room-content-v1 shape (objects, links and
	// switches keyed by int, as BasePack::room hands rows on)
	godot::Dictionary build(const std::string &role, int64_t seed, std::string *error) const;

	godot::Dictionary data;
};

} // namespace eub
} // namespace fullrun
