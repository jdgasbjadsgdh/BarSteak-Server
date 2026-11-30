// The Elite Fire Forest's full run (localserver/maps/eff_run), in C++
// (research/docs/FULL_RUN_NATIVE_PORT.md). In progress: generation.

#include "fullrun_actors.h"
#include "fullrun_eff_gen.h"
#include "fullrun_eff_live.h"
#include "fullrun_forest.h"
#include "fullrun_kernel.h"

#include <algorithm>

using namespace godot;

namespace fullrun {

namespace {

// EffRunLiveSession under FullRunWorker
class EffWorker : public Worker {
public:
	EffWorker(std::shared_ptr<Archive> a, std::unique_ptr<Pack> pack, int64_t seed) : Worker("eff_run", a, std::move(pack), seed) {}

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		std::string err;
		if (instance->role == "mid" || instance->role == "boss") {
			std::unique_ptr<Runtime> runtime = forest::encounter(&server, instance, bridge, run->pack.get(), &err);
			if (!err.empty()) {
				error = err;
			}
			return runtime;
		}
		std::unique_ptr<Runtime> runtime = eff::exploration(&server, instance, bridge, run->pack.get(), &err);
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}

	bool encounter_finished(RoomInstance *instance) override {
		return (instance->role == "mid" || instance->role == "boss") && forest::finished(instance->runtime.get());
	}

	// exploration: 1/60 s steps at a 20 Hz tick (Worker::step: edge stops,
	// ledge landings, the sword/shield chase and re-armed timers depend on the
	// step). The forest encounters step 1/120 s themselves. elite-hub-20hz,
	// research/docs/WORLD_HZ_20.md.
	bool steps60(RoomInstance *instance) override { return instance->role != "mid" && instance->role != "boss"; }
};

class EffRun : public WorkerRun {
public:
	explicit EffRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open("reference.zip");
		std::string error;
		std::unique_ptr<Pack> pack = eff::make_pack(archive, &error);
		owned = std::make_unique<EffWorker>(archive, std::move(pack), seed);
		owned->error = error;
		worker = owned.get();
	}
	std::unique_ptr<EffWorker> owned;
};

} // namespace

FULLRUN_REGISTER("eff_run", EffRun, true)

} // namespace fullrun
