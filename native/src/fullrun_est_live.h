#pragma once

// The Elite Jungle's exploration rooms (localserver/maps/est_run: enemies.py
// ExplorationEnemies over jungle_common/session.py JungleRoomActors,
// mechanics.py, presentation.py; live/terrain.py GroundMotion), for the
// full-run port (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace est {

// est_run/session.py create_runtime for an exploration room
std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error);

// jungle_common/scene.motion_position
std::array<double, 2> jungle_motion_position(const double start[2], const Dictionary &move, double elapsed);

} // namespace est
} // namespace fullrun
