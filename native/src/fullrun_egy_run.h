#pragma once

// The Elite Graveyard's run (fullrun_egy.cpp EgyRun) on another archive and
// pack: the normal Graveyard's (fullrun_gy.cpp, research/docs/GY_RUN_2026-11-21.md).

#include "fullrun_kernel.h"
#include "fullrun_run.h"

namespace fullrun {

// EgyRun's worker (switches, mid, boss gate; mid and boss Godot's) on `pack`,
// reporting `map` as its id; `error`: the pack's, returned by every request
std::unique_ptr<Run> egy_run_on(int64_t seed, std::shared_ptr<Archive> archive, std::unique_ptr<Pack> pack, const std::string &error,
		const char *map);

} // namespace fullrun
