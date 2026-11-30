#pragma once

// The Elite Graveyard's exploration rooms as the worker runs them
// (game/runtime/full_map_worker.py FullRunWorker.activate for egy_run): the
// shared ActorSession with full_map_worker.GodotEnemies (the enemies' AI is
// Godot's own, scripts/missions/full_run_egy.gd), egy_run/mechanics.py
// ExplorationMechanics and egy_run/presentation.py Presentation. For the
// full-run port (research/docs/EGY_RUN_CPP_PORT.md).

#include "fullrun_actors.h"

namespace fullrun {
namespace egy {

// ActorSession(..., map_id='egy_run', enemies_factory=GodotEnemies,
// mechanics_factory=ExplorationMechanics, presentation_factory=Presentation)
std::unique_ptr<Runtime> exploration(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *pack, std::string *error);

} // namespace egy
} // namespace fullrun
