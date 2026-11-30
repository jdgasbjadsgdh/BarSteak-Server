#pragma once

// The Fungus Cave runs' enemies (cavefsm::Room, mb_cave_fsm.h, lane MB module
// MB13) on a RunObjects store (lane W, run_objects.h) instead of a WorldHost:
// the standalone server's Fungus Cave rooms. Engine-free: the store is the
// room's object list, its terrain the store's (RunObjects::set_terrain), and
// every effect a machine has on the room is applied to the store at once (a
// machine reads back what it wrote, as on a WorldHost) and recorded, in order,
// for the clients:
//   ["create", id, props]         RunObjects::create
//   ["set_props", id, values]     RunObjects::set_props
//   ["move", id, xmp, ymp, dt_ms] RunObjects::move_to_mp
//   ["anim", id, anim_id, ms]     WorldHost.anim: the object's animprops
//   ["destroy", id, reason]       RunObjects::destroy
//   ["drop", id, reason, vid, pos, size, no_drop]
//                                 full_run_efc.gd _lost: the host's drop roll
//                                 for a machine the room lost
// A player's key stays valid (Thrower's is_instance_valid(target.node)) while
// it is in the step's `connected` list.
// Godot: CaveFsmStore runs one for tools/cave_fsm_native_verify, against the
// script's machines on a WorldHost.

#include "mb_cave_fsm.h"

namespace cavefsm {

class StoreWorld : public World {
public:
	godot::Dictionary store;
	godot::Array effects;
	std::vector<godot::Variant> connected;

	bool exists(int64_t id) override;
	godot::Dictionary props(int64_t id) override;
	godot::Array object_ids() override;
	bool target_valid(const godot::Variant &key) override;
	bool terrain_at(const godot::Vector2 &point, bool solid_only) override;
	void create(int64_t id, const godot::Dictionary &props) override;
	void set_props(int64_t id, const godot::Dictionary &values) override;
	void move_to_mp(int64_t id, double xmp, double ymp, int64_t dt_ms) override;
	void anim(int64_t id, int64_t anim_id, int64_t ms) override;
	void destroy(int64_t id, int64_t reason) override;
	void native_destroyed(int64_t id, int64_t reason, const godot::String &vid, const godot::Vector2 &pos, const godot::Vector2 &size,
			bool no_drop) override;
};

// A room's machines on its store.
class StoreRoom {
public:
	StoreWorld world;
	Room room;

	StoreRoom() { room.world = &world; }
	StoreRoom(const StoreRoom &) = delete;
	StoreRoom &operator=(const StoreRoom &) = delete;

	// full_run_efc.gd populate: `objects` the recipe's [[id, props], ...] (the
	// store holds the room's fight objects already, RunObjects::begin)
	void populate(const godot::Dictionary &store, const godot::Array &objects, const godot::Dictionary &templates, int64_t room_seed,
			int64_t first_id);
	void step(double dt, const std::vector<Target> &targets, const std::vector<godot::Variant> &connected);
	// the effects since the last drain
	godot::Array drain();
};

} // namespace cavefsm

// Godot: a StoreRoom, for the parity check.
class CaveFsmStore : public godot::RefCounted {
	GDCLASS(CaveFsmStore, godot::RefCounted)

	std::unique_ptr<cavefsm::StoreRoom> room;

protected:
	static void _bind_methods();

public:
	CaveFsmStore();
	void populate(const godot::Dictionary &store, const godot::Array &objects, const godot::Dictionary &templates, int64_t room_seed,
			int64_t first_id);
	// players [[key, Rect2 box], ...]; connected: every valid player's key
	void step(double dt, const godot::Array &players, const godot::Array &connected);
	void on_damage(int64_t id, int64_t dealt);
	void on_native_destroy(int64_t id, int64_t reason);
	godot::Array drain();
	godot::Array machine_ids() const;
	godot::Variant machine_view(int64_t id) const;
	int64_t get_next_id() const { return room->room.next_id; }
};
