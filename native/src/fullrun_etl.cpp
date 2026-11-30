// The Elite Lab's full run (localserver/maps/etl_run), in C++
// (research/docs/FULL_RUN_NATIVE_PORT.md). In progress: generation.

#include "fullrun_actors.h"
#include "fullrun_etl_gen.h"
#include "fullrun_etl_live.h"
#include "fullrun_lab_encounters.h"
#include "fullrun_gen.h"
#include "fullrun_kernel.h"

#include <algorithm>

using namespace godot;

namespace fullrun {

namespace {

// etl_run/session.py EtlRunLiveSession
class EtlWorker : public Worker {
public:
	EtlWorker(std::shared_ptr<Archive> a, std::unique_ptr<Pack> pack, int64_t seed) : Worker("etl_run", a, std::move(pack), seed) {}

	bool encounter_finished(RoomInstance *instance) override {
		return (instance->role == "mid" || instance->role == "boss") && lab::finished(instance->runtime.get());
	}

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		if (instance->role == "mid" || instance->role == "boss") {
			std::string err;
			std::unique_ptr<Runtime> runtime = instance->role == "mid" ? lab::mid_session(&server, bridge, *archive, instance->recipe, instance->seed, &err, run->pack->game)
					: lab::boss_session(&server, bridge, *archive, instance->recipe, instance->seed, &err, run->pack->game);
			if (!err.empty()) {
				error = err;
			}
			return runtime;
		}
		std::string err;
		std::unique_ptr<Runtime> runtime = etl::exploration(&server, instance, bridge, run->pack.get(), &err);
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}

	// exploration: 1/60 s steps at a 20 Hz tick (Worker::step). The walkers
	// (chargers, rovers, shamblers, stones, tumbles: fullrun_etl_live.cpp
	// ground_step) turn where the ground ends one step ahead
	// (support(x + direction * speed * dt)), so a 50 ms step looked 3x as far
	// and turned them back at steps they walk down at 60 Hz. MEASURED
	// 2026-11-29 (tick20, same seed): a charger 1,920 px off its 60 Hz path
	// after 15 s. The mid and boss (lab::mid_session / boss_session) keep the
	// whole step.
	bool steps60(RoomInstance *instance) override { return instance->role != "mid" && instance->role != "boss"; }
};

class EtlRun : public WorkerRun {
public:
	explicit EtlRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open("reference.zip");
		std::string error;
		std::unique_ptr<Pack> pack = etl::make_pack(archive, seed, &error);
		owned = std::make_unique<EtlWorker>(archive, std::move(pack), seed);
		owned->error = error;
		worker = owned.get();
	}
	std::unique_ptr<EtlWorker> owned;
};

} // namespace

FULLRUN_REGISTER("etl_run", EtlRun, true)

} // namespace fullrun
