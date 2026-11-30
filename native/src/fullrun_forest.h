#pragma once

// The Fire Forest encounters (localserver/maps/fireforest controller and
// session, with game/runtime/eff_capture_policy.py MeasuredForestController
// and full_map_worker's EFF drop policy), bound to the Elite Fire Forest's
// own rooms (eff_run/encounters.py), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace forest {

// eff_run/encounters.create
std::unique_ptr<Runtime> encounter(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *level_pack, std::string *error);
// eff_run/encounters.finished
bool finished(Runtime *runtime);

} // namespace forest
} // namespace fullrun
