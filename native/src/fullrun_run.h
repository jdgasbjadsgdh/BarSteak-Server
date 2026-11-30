#pragma once

// A full run's persistent state (localserver/maps/run_common/run.py:
// LevelRun, RoomInstance, room_seed), for the full-run port. A Pack is a
// map's compiled rooms (efb_run/scene.py EfbRunPack, ...).

#include "fullrun_py.h"
#include "fullrun_snapshot.h"

#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fullrun {

// run.room_seed
int64_t room_seed(int64_t seed, const std::string &role);

class DeltaBatch;
class Controller;
struct Bridge;

// A room's live simulation (run_common/actors.py ActorSession, or an
// encounter controller's session): stepped, and asked for its status.
class Runtime {
public:
	virtual ~Runtime() = default;
	virtual void step(double dt) = 0;
	virtual Dictionary status() = 0;
	// runtime.batch, when it has one (session.change emits through it)
	virtual DeltaBatch *delta_batch() { return nullptr; }
	// session.change's write into runtime.actors[oid]['props']
	virtual void actor_prop(int64_t oid, const String &field, const Variant &value) {}
	// runtime.mechanics (interactions), when it has one
	virtual Controller *mechanics_controller() { return nullptr; }
	// FullRunWorker.set_players: the runtime reads the room's bridge
	virtual void set_bridge(Bridge *bridge) {}
	// run_generation.runtime_terrain_ids: the terrain ids the runtime's
	// controllers hold
	virtual void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const {}
};

// a map's compiled rooms
// init/init_generation's `retail_floors` (fullrun_kernel.cpp): set only while
// the run is being constructed
extern thread_local bool retail_floors;
// init/init_generation's `recorded_floors`: with retail_floors, the recorded
// floors as they are in place of procedural ones (EFB: fullrun_efb_pieces.h)
extern thread_local bool recorded_floors;

class Pack {
public:
	virtual ~Pack() = default;
	// The game's own run, not a worker-transcript replay: its init command
	// carried retail_floors (NativeRunBridge always sends it, so the game and
	// the original-client server do; the recorded transcripts never do). Read
	// when the pack is made, the only time the kernel holds the flag.
	bool game = retail_floors;
	// esc_run (fullrun_sc.cpp EscRun): the Star Cathedral run with elite
	// enemies. Its live rooms scale their own health and hit constants as
	// elite_stats scales the archive's (fullrun_sc_rooms.h elite_health).
	bool elite = false;
	virtual Array room_names() const = 0;
	// pack.room(role, seed): the room's recipe (objects/creators/links/
	// switches keyed by int ids, as the pack makes them)
	virtual Dictionary room(const std::string &role, int64_t seed, std::string *error) = 0;
	virtual Variant plan() const { return Variant(); }
	virtual Variant dynamic_templates() const = 0;
	std::shared_ptr<Archive> archive;
};

class RoomInstance {
public:
	RoomInstance(Dictionary p_recipe, int64_t p_seed) : recipe(std::move(p_recipe)), seed(p_seed) {
		role = py::utf8(recipe["role"]);
	}
	Dictionary recipe;
	std::string role;
	int64_t seed;
	std::unique_ptr<Runtime> runtime;
	std::unique_ptr<WorldSnapshot> snapshot;
	int64_t visits = 0;
	Dictionary flags;
};

class LevelRun {
public:
	LevelRun(std::unique_ptr<Pack> p_pack, int64_t p_seed) : pack(std::move(p_pack)), seed(p_seed) {}
	virtual ~LevelRun() = default;
	std::unique_ptr<Pack> pack;
	int64_t seed;
	OrderedMap<std::string, std::unique_ptr<RoomInstance>> rooms;
	std::string current = "entry";
	std::string entry = "default";
	bool completed = false;
	std::set<std::string> defeated;
	int64_t transitions = 0;
	Dictionary player;
	Array events;
	std::string error;

	RoomInstance *room(const std::string &role);
	bool mark_defeated(const std::string &role);
	virtual bool allows(const Dictionary &link, const std::string &role = "");
	Array defeated_list() const; // sorted(self.defeated) / list(set) as the reply shows it
	virtual Dictionary status();
};

} // namespace fullrun
