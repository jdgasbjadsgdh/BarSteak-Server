#pragma once

// The Elite Undercity's exploration rooms (localserver/maps/eub_run over
// ActorSession and Dumb's actor host), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace eub {

// EubRunLiveSession.create_runtime for a room that is not mid/boss
std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, bool wave_chamber, std::string *error);

} // namespace eub
} // namespace fullrun
