#pragma once

// The Elite Fire Forest's rooms (localserver/maps/eff_run/scene.py EffRunPack
// with generator.py, third_generator.py, fifth_generator.py, walls.py, and
// fireforest/scene.py's encounter arenas), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_run.h"

namespace fullrun {
namespace eff {

// fireforest/scene.py ForestPack: an encounter arena and its scene
struct ForestPack {
	std::string kind;
	Dictionary entities, dynamic_templates;
	Dictionary templates; // str(oid) -> props
	Dictionary scene;
	// ForestPack(kind, root, seed); strips: the game's merged wall strips
	// (retail_floors, captured when the run was made)
	static ForestPack make(Archive &archive, const std::string &root, const std::string &kind, int64_t seed, std::string *error,
			bool strips = false);
	Dictionary props(const String &vid) const;
};

// EffRunPack(): content, templates and the enabled generators
std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, std::string *error);

} // namespace eff
} // namespace fullrun
