#pragma once

// The Elite Lab's exploration rooms (localserver/maps/etl_run: enemies.py,
// mechanics.py, abilities.py, presentation.py, etl_motion.py, and the
// lab_hard seeker capability they borrow), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace etl {

// etl_run/session.py EtlActorSession for an exploration room
std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error);

} // namespace etl
} // namespace fullrun
