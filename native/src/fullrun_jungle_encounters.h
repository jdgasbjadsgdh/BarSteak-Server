#pragma once

// The Elite Jungle's encounters (localserver/maps/jungle_mid, jungle_boss)
// bound to the run's rooms (est_run/encounters.py), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"
#include "fullrun_est_gen.h"

namespace fullrun {
namespace jungle {

// JungleMidLiveSession over the run's mid pack, rolled again for the room
std::unique_ptr<Runtime> mid_session(Transport *server, Bridge *bridge, est::EstPack *pack, const Dictionary &recipe, int64_t seed, std::string *error);
// JungleBossLiveSession likewise
std::unique_ptr<Runtime> boss_session(Transport *server, Bridge *bridge, est::EstPack *pack, const Dictionary &recipe, int64_t seed, std::string *error);
// a Jungle encounter session: est_run/encounters.finished asks it
class Encounter : public Runtime {
public:
	// phase == 'defeated' (the boss also waits for its head to be retired)
	virtual bool done() const = 0;
};
inline bool finished(Runtime *runtime, const std::string &role) { return static_cast<Encounter *>(runtime)->done(); }

} // namespace jungle
} // namespace fullrun
