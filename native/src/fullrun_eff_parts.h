#pragma once

// Elite Fire Forest floors built from recorded parts (retail_floors only).
//
// USER-CHOSEN (2026-11-11, via the main session): "Parts library" -- floors
// built from parts cut from the recorded runs (the user's and the friend's
// MapWork runs), the cut points measured from the recordings
// (research/docs/MAPWORK_COMPARISON.md). The data,
// game/data/world/eff_run/parts-library.json.gz, is written offline by
// research/tools/eff_parts/export_splice_parts.py: every recorded room of
// floors 0, 1, 3 and 5 as objects, and the measured cuts where two recorded
// rooms hold the same part with nothing else in the cut column. A floor is
// one recorded room continued at such cuts by other recorded rooms (so every
// join it uses was recorded), its frame rebuilt, and kept only if all four
// shells reach its exit door (the model of research/tools/eff_parts/reach.py,
// calibrated on every recorded room).

#include "fullrun_run.h"

#include <string>

namespace fullrun {
namespace eff {

class PartsLibrary {
public:
	// res://data/world/eff_run/parts-library.json.gz; false (and an error)
	// only for a file that is there but unreadable
	bool load(std::string *error);
	bool has(const std::string &role) const;
	// A recipe for `role` in the shape of `reference` (its world, links and
	// metadata conventions), or an empty Dictionary when no floor passed
	// (the caller then builds the reference room as before).
	Dictionary build(const std::string &role, const Dictionary &reference, int64_t seed, std::string *error) const;

	Dictionary data;
};

} // namespace eff
} // namespace fullrun
