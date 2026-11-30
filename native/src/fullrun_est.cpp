// The Elite Jungle's full run (localserver/maps/est_run), in C++
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"
#include "fullrun_est_gen.h"
#include "fullrun_est_live.h"
#include "fullrun_jungle_encounters.h"
#include "fullrun_gen.h"
#include "fullrun_kernel.h"

#include <algorithm>

using namespace godot;

namespace fullrun {

namespace {

// est_run/session.py EstRunLiveSession
class EstWorker : public Worker {
public:
	EstWorker(std::shared_ptr<Archive> a, std::unique_ptr<Pack> pack, int64_t seed) : Worker("est_run", a, std::move(pack), seed) {}

	bool encounter_finished(RoomInstance *instance) override {
		return (instance->role == "mid" || instance->role == "boss") && jungle::finished(instance->runtime.get(), instance->role);
	}

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		if (instance->role == "mid") {
			std::string err;
			std::unique_ptr<Runtime> runtime =
					jungle::mid_session(&server, bridge, static_cast<est::EstPack *>(run->pack.get()), instance->recipe, instance->seed, &err);
			if (!err.empty()) {
				error = err;
			}
			return runtime;
		}
		if (instance->role == "boss") {
			std::string err;
			std::unique_ptr<Runtime> runtime =
					jungle::boss_session(&server, bridge, static_cast<est::EstPack *>(run->pack.get()), instance->recipe, instance->seed, &err);
			if (!err.empty()) {
				error = err;
			}
			return runtime;
		}
		std::string err;
		std::unique_ptr<Runtime> runtime = est::exploration(&server, instance, bridge, run->pack.get(), &err);
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}
};

class EstRun : public WorkerRun {
public:
	explicit EstRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open("reference.zip");
		std::string error;
		std::unique_ptr<est::EstPack> pack = est::make_pack(archive, &error);
		owned = std::make_unique<EstWorker>(archive, std::move(pack), seed);
		owned->error = error;
		worker = owned.get();
	}
	std::unique_ptr<EstWorker> owned;
};

} // namespace

FULLRUN_REGISTER("est_run", EstRun, true)

} // namespace fullrun
