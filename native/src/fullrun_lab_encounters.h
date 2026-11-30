#pragma once

// The Elite Lab's encounters (localserver/maps/lab_mid, lab_hard) bound to the
// run's rooms (etl_run/encounters.py), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace lab {

// a Lab encounter session: est_run/encounters.finished asks it (phase 'done')
class Encounter : public Runtime {
public:
	virtual bool done() const = 0;
};
inline bool finished(Runtime *runtime) { return static_cast<Encounter *>(runtime)->done(); }

// LabMidLiveSession with the room's objects bound as its templates.
// live: the game's own run (Pack::game). No population cap since 2026-11-22
// (fullrun_lab_mid.cpp; each client's share is budgeted in publish_world).
std::unique_ptr<Runtime> mid_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &recipe, int64_t seed, std::string *error, bool live = false);

// LabHardLiveSession (Zomputer C2) with the room's objects bound as its templates.
// live_hp: the game's own run (Pack::game) -- the Zomputer publishes its
// phase's damage still required (fullrun_lab_hard.cpp publish_boss_hp).
std::unique_ptr<Runtime> boss_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &recipe, int64_t seed, std::string *error, bool live_hp = false);

} // namespace lab
} // namespace fullrun
