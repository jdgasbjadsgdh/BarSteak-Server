#pragma once

// The Frozen Blight's two encounters, in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/ice_boss (IceBossController, IceBossLiveSession) and
// ice_mid (IceMidController, IceMidLiveSession), bound to the run's own room
// as efb_run/encounters.py binds them (bound_pack, BoundMidController,
// BoundMidSession, create, finished).

#include "fullrun_actors.h"

namespace fullrun {
namespace ice {

// efb_run/encounters.create: the room's encounter session
std::unique_ptr<Runtime> encounter(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *level_pack, std::string *error);
// efb_run/encounters.finished
bool finished(Runtime *runtime);

} // namespace ice
} // namespace fullrun
