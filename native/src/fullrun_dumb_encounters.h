#pragma once

// The Undercity encounters (localserver/maps/dumb_mid, dumb_boss) bound to
// the Elite Undercity's rooms (eub_run/encounters.py), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace dumb {

// DumbMidLiveSession on the run's mid room (encounter_room: managed objects removed)
std::unique_ptr<Runtime> mid_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &room, int64_t seed, int64_t next_id);
bool mid_finished(Runtime *runtime);
// DumbBossLiveSession on the run's boss room
std::unique_ptr<Runtime> boss_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &room, int64_t seed, int64_t next_id,
		std::string *error);
bool boss_finished(Runtime *runtime);

} // namespace dumb
} // namespace fullrun
