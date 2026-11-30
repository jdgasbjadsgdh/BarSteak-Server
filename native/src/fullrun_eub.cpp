// The Elite Undercity's full run (localserver/maps/eub_run), in C++
// (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_actors.h"
#include "fullrun_eub_gen.h"
#include "fullrun_eub_live.h"
#include "fullrun_dumb_encounters.h"
#include "fullrun_gen.h"
#include "fullrun_kernel.h"

#include <algorithm>

using namespace godot;

namespace fullrun {

namespace {

class EubWorker : public Worker {
public:
	EubWorker(std::shared_ptr<Archive> a, std::unique_ptr<Pack> pack, int64_t seed) : Worker("eub_run", a, std::move(pack), seed) {}

	// EubRunLiveSession.encounter_kind
	static std::string encounter_kind(RoomInstance *instance) {
		Variant kind = ((Dictionary)instance->recipe["metadata"]).get("encounter_kind", Variant());
		if (py::truthy(kind)) {
			return py::utf8(kind);
		}
		const std::string &role = instance->role;
		return role == "mid" || role == "boss" || role == "wave_chamber" ? role : "";
	}

	// EubRunLiveSession.prepare_document: encounter-managed objects start absent
	void prepare_document(RoomInstance *instance, Dictionary &document) override {
		Array managed = ((Dictionary)instance->recipe["metadata"]).get("encounter_managed_initial_ids", Array());
		if (managed.is_empty()) {
			return;
		}
		Dictionary world = ((Dictionary)document["worldstate_"])["serverworld_"];
		Array rows = world["obj_"], kept;
		for (int64_t i = 0; i < rows.size(); i++) {
			if (!managed.has(((Dictionary)rows[i])["objid_"])) {
				kept.push_back(rows[i]);
			}
		}
		world["obj_"] = kept;
	}

	// every room: 1/60 s steps at a 20 Hz tick (Worker::step). The dumb AI
	// (DumbHost::tick), its projectiles' bursts, backhops, wall turns, the
	// wave chamber's teleports and the mid/boss sessions' dynamics step once a
	// call. elite-hub-20hz, research/docs/WORLD_HZ_20.md.
	bool steps60(RoomInstance *) override { return true; }

	bool encounter_finished(RoomInstance *instance) override {
		std::string kind = encounter_kind(instance);
		if (kind == "mid") {
			return dumb::mid_finished(instance->runtime.get());
		}
		if (kind == "boss") {
			return dumb::boss_finished(instance->runtime.get());
		}
		return false;
	}

	std::unique_ptr<Runtime> create_runtime(RoomInstance *instance) override {
		std::string kind = encounter_kind(instance);
		if (kind == "mid" || kind == "boss") {
			// route.EubPlannedPack.encounter_room: managed objects removed
			Dictionary room = py::deepcopy(instance->recipe);
			Dictionary objects = room["objects"], creators = room.get("creators", Dictionary());
			Array managed = ((Dictionary)room["metadata"]).get("encounter_managed_initial_ids", Array());
			for (int64_t i = 0; i < managed.size(); i++) {
				objects.erase(managed[i]);
				creators.erase(managed[i]);
			}
			int64_t next = gen::max_key(instance->recipe["objects"]) + 1000;
			if (kind == "mid") {
				return dumb::mid_session(&server, bridge, *archive, room, instance->seed, next);
			}
			std::string err;
			std::unique_ptr<Runtime> runtime = dumb::boss_session(&server, bridge, *archive, room, instance->seed, next, &err);
			if (!err.empty()) {
				error = err;
			}
			return runtime;
		}
		std::string err;
		std::unique_ptr<Runtime> runtime = eub::exploration(&server, instance, bridge, run->pack.get(), kind == "wave_chamber", &err);
		if (!err.empty()) {
			error = err;
		}
		return runtime;
	}
};

class EubRun : public WorkerRun {
public:
	explicit EubRun(int64_t seed) {
		std::shared_ptr<Archive> archive = Archive::open("reference.zip");
		std::string error;
		std::unique_ptr<Pack> pack = eub::make_pack(archive, seed, &error);
		owned = std::make_unique<EubWorker>(archive, std::move(pack), seed);
		owned->error = error;
		worker = owned.get();
	}
	std::unique_ptr<EubWorker> owned;
};

} // namespace

// (ub_run, fullrun_ub.cpp: these rooms' AI over its own pack)
std::unique_ptr<Worker> eub::make_worker(std::shared_ptr<Archive> archive, std::unique_ptr<Pack> pack, int64_t seed) {
	return std::make_unique<EubWorker>(std::move(archive), std::move(pack), seed);
}

FULLRUN_REGISTER("eub_run", EubRun, true)

} // namespace fullrun
