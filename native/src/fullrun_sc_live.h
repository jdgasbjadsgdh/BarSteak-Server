#pragma once

// The Star Cathedral's rooms at play (localserver/maps/sc_run), for the
// full-run port (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace sc {

// ScRunLiveSession.create_runtime for an exploration room
std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error);

} // namespace sc
} // namespace fullrun
