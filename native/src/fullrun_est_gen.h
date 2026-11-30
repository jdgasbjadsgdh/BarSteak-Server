#pragma once

// The Elite Jungle's rooms (localserver/maps/est_run: scene.py EstRunPack,
// generator.py EstOpenModuleGenerator; jungle_mid/scene.py and
// jungle_boss/scene.py rolled encounter worlds), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_run.h"

namespace fullrun {
namespace est {

// est_run/scene.py CompiledMidPack / CompiledBossPack: pack.json's fields,
// and what the last rolled_world left on the pack
struct EncounterPack {
	std::string root;
	Dictionary data; // pack.json: map, scene, templates, entities, dynamic / programs
	Dictionary run_objects;
	Array orphaned_anchors;
	// jungle_mid: the rolled mechanisms
	Array pincers, pushers, hives, skitters;
	Array protected_platforms;
	// jungle_boss
	Array run_pincers, run_hives, run_skitters, run_worms;
};

class EstPack : public Pack {
public:
	virtual EncounterPack *encounter_pack(const std::string &role) = 0;
	virtual std::shared_ptr<Layouts> layouts() = 0;
	// pack.rolled_world(seed) for an encounter: the roll and its pruning
	// land on the encounter pack
	virtual bool roll(const std::string &role, int64_t seed, std::string *error) = 0;
};

std::unique_ptr<EstPack> make_pack(std::shared_ptr<Archive> archive, std::string *error);

// tools/make_create_world.unwrap_decompress / lz4block.decompress
bool lz4_block(const uint8_t *data, size_t size, size_t expected, std::vector<uint8_t> &out, std::string *error);
// jungle_common.scene.strip_underscores
Variant strip_underscores(const Variant &value);
// jungle_common.scene.platform_slabs over an objects dict's values
std::vector<std::array<Variant, 4>> platform_slabs(const Dictionary &objects, const String &vid = "jungle.ledge");

} // namespace est
} // namespace fullrun
