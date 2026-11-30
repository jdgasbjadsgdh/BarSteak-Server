#pragma once

// The Elite Fire Forest's exploration rooms (localserver/maps/eff_run over
// ActorSession, with the worker's EFF policies), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace eff {

// EffRunLiveSession.create_runtime for an exploration room
std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error);

} // namespace eff
} // namespace fullrun
