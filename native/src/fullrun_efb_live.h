#pragma once

// The Elite Frozen Blight's exploration rooms (localserver/maps/efb_run:
// ExplorationEnemies, ExplorationMechanics, Presentation over ActorSession),
// for the full-run port (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

#include <optional>

namespace fullrun {
namespace efb {

// EfbRunLiveSession.create_runtime for an exploration room. game_rules: the
// game's own corrections beyond the reference worker, measured from the user's
// retail captures (bats, fire heads, turret bases, traps:
// research/docs/EFB_ENEMY_FIXES_2026-11-09.md); only a run made with the
// kernel's `retail_floors` (the game's) has them, so the worker transcripts
// replay unchanged.
// `normal`: the normal Frozen Blight's rooms (fb_run), whose few rules differ
// (fullrun_efb_live.cpp namespace game).
std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error,
		bool game_rules = false, bool normal = false);

// efb_run/physics.py swept_shape and surface over (x, y, w, h) bounds, for
// the runs that borrow them (sc_run/physics.py, doors.py, monks.py)
std::optional<double> swept_shape(double bx, double by, double bw, double bh, int64_t shape, double sx, double sy, double ex, double ey,
		double w, double h, bool penetrating = false, double tolerance = 0.);
std::optional<double> surface(double bx, double by, double bw, double bh, int64_t shape, double x, double width, bool upper = true);

} // namespace efb
} // namespace fullrun
