#pragma once

// Elite Frozen Blight floors, procedural: built each run from pieces of the
// recorded floors (retail_floors only; the worker transcripts never see it).
//
// USER-REQUESTED (2026-11-11, via the main session): "The efb needs to be
// fully procedural btw" -- every EFB floor generated each run, as live is,
// from the CreateWorld recordings, materials exact, enclosed, reachable by
// all four shells. Live builds a floor from map parts that recur at other
// offsets on other floors (research/docs/EFB_CAPTURE_FINDINGS.md); here every
// recorded floor (game/data/world/efb_run/retail-floors.json.gz) is cut at
// its necks -- straight passages where the interior on each side meets only
// there -- into pieces (research/tools/efb_parts/pieces.py writes
// game/data/world/efb_run/pieces.json.gz). A floor is walked from one
// recording's spawn to a recording's way on, switching recordings only where
// the next piece's passage is the same kind as the last's (axis, width,
// direction), so every wall meets a wall. It is kept only if:
// - it joins at least two recordings;
// - no piece overlaps another;
// - its size is within the recorded floors' range for that floor;
// - the client's interior flood from its spawn stays inside its walls
//   (research/tools/eff_parts/enclosure.py, world_tiles.gd);
// - all four shells climb from the spawn to the way on (the reach model of
//   research/tools/eff_parts/reach.py, calibrated on every recorded EFB floor).
// The reference implementation is research/tools/efb_parts/assemble.py.

#include "fullrun_run.h"

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fullrun {
namespace efb {

class FloorPieces {
public:
	// res://data/world/efb_run/pieces.json.gz; false (and an error) only for
	// a file that is there but unreadable
	bool load(const String &path, std::string *error);
	bool builds(const std::string &role) const;
	// a floor for `role`, or an empty Dictionary when no walk passed in the
	// library's tries (`why` then says what failed most)
	Dictionary build(const std::string &role, int64_t seed, std::string *why) const;

	struct Neck {
		bool row = true;
		int64_t line = 0, lo = 0, hi = 0, dir = 0;
	};
	struct Obj {
		int64_t id = 0;
		Dictionary props;
		int64_t x = 0, y = 0, w = 0, h = 0;
		int64_t terrain = 0, shape = 0;
		bool vid = false, dynamic = false;
	};
	struct Piece {
		bool has_entry = false, has_exit = false, last = false;
		Neck entry, exit;
		std::vector<Obj> objects;
		std::vector<std::array<int64_t, 3>> interior;   // row runs: y, x0, x1
		int floor = 0, index = 0;
	};
	struct Floor {
		std::string session;
		int64_t spawn_id = 0;
		Dictionary entries, support, links, world, room;
		std::vector<Piece> pieces;
	};
	struct Role {
		std::vector<Floor> floors;
		int64_t size[4] = { 0, 0, 0, 0 };   // interior width min/max, height min/max (cells)
		std::string next;
	};

private:
	std::map<std::string, Role> roles;
	double switch_chance = 0.5, slack = 0.15;
	int64_t tries = 400;
};

} // namespace efb
} // namespace fullrun
