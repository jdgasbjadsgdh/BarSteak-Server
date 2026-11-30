#pragma once

// The Elite Lab's rooms (localserver/maps/etl_run: scene.py EtlRunPack,
// generator.py EtlModuleGenerator with wall_backing.with_wall_backing,
// route.py typed routes), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_run.h"

namespace fullrun {
namespace etl {

// EtlLevelRun's pack: the typed route planned for the run's seed
std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, int64_t seed, std::string *error);

// A copy of a run's dynamic templates with the zombiespawners' risers added
// (lab.risingzombie, lab.bigrisingzombie: the game runs' risers,
// fullrun_etl_retail_mechanics.inc). The Elite values, MEASURED in the
// 2026-11-15 captures; a run on the ETL code (tl_run) writes its own stats
// over them. research/docs/ETL_RETAIL_MECHANICS_2026-11-21.md.
godot::Variant with_retail_templates(const godot::Variant &templates);

} // namespace etl
} // namespace fullrun
