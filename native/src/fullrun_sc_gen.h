#pragma once

// The Star Cathedral's rooms (localserver/maps/sc_run: catalogue.py ScContent,
// generator.py ScRoomGenerator, monks.py MonkPopulation, directed.py and
// layout.py's seeded door graph, scene.py ScRunPack, doors.py), for the
// full-run port (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_run.h"

#include <array>
#include <optional>

namespace fullrun {
namespace sc {

// scene.ScRunPack, configured for one seed
class ScPack : public Pack {
public:
	godot::Dictionary plan_doc; // layout plan, rooms included
	godot::Dictionary dynamic_templates_doc, dynamic_template_variants;
	godot::Array room_names() const override { return ((godot::Dictionary)plan_doc["rooms"]).keys(); }
	godot::Dictionary room(const std::string &role, int64_t seed, std::string *error) override;
	// run_generation.descriptor: SC's typed route without its room bank
	godot::Variant plan() const override;
	godot::Variant dynamic_templates() const override { return dynamic_templates_doc; }
	// ScRunPack.props(vid)
	godot::Dictionary props(const godot::String &vid) const;
};

// ScLevelRun's pack: the level planned for the run's seed (pack.configure)
std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, int64_t seed, std::string *error);
// layout.stable_seed
int64_t stable_seed(int64_t seed, const std::string &name);
// doors.arrival: nullopt when no port has this entry
std::optional<std::array<int64_t, 2>> arrival(const godot::Dictionary &recipe, const godot::String &entry, double wmp, double hmp,
		std::string *error);

} // namespace sc
} // namespace fullrun
