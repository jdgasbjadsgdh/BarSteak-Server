#pragma once

// lane W's egymob::MiniHost (egy_room.h) on egymini::Minis (mb_egy_minis.h):
// the Graveyard runs' mini-Seekers for egymob::Room. Header only, so that
// nothing compiles it before lane W's egy_room.h is in the tree; include it
// where egymob::Room is set up:
//
//   auto minis = egymini::make_egy_minis(recipe.source_seed, world_bounds_px,
//           recipe.world.objects, store, &error);   // null: error
//   room.minis = minis.get();                        // the run room owns it
//   ... each frame, after the room's step: minis->take_effects() (sounds),
//   minis->take_notes() (drop_supply notes, as GodotRunRoom's)
//
// RetailRunRoom routes the kernel's egy_actor commands (native_actor), and a
// client's damage / destroyed on any id (on_damage / on_destroy ignore ids
// that are not minis, as FullRun asks mini_ai.actors.has(id) first).

#include "egy_room.h"
#include "mb_egy_minis.h"

#include <memory>

namespace egymini {

class EgyMinisHost : public egymob::MiniHost {
public:
	Minis minis;

	void native_actor(const godot::Dictionary &command, double clock) override { minis.native_actor(command, clock); }
	void step(double from_clock, double to_clock, const std::vector<egymob::PlayerView> &players) override {
		std::vector<Player> list;
		list.reserve(players.size());
		for (const egymob::PlayerView &p : players) {
			Player q;
			q.key = p.id;
			q.feet = p.feet;
			q.size = p.size;
			q.targetable = p.targetable;
			list.push_back(q);
		}
		minis.step(from_clock, to_clock, list);
	}
	void on_damage(int64_t id, int64_t dealt) override { minis.on_damage(id, dealt); }
	void on_destroy(int64_t id, int64_t reason) override { minis.on_destroy(id, reason); }
	godot::Array take_effects() { return minis.take_effects(); }
	godot::Array take_notes() { return minis.take_notes(); }
};

// full_run_egy.gd _ready's mini_ai for a run room: the recipe's source seed,
// the room's bounds in logical px (FullRunEgy.world_bounds), the recipe
// world's [id, props] rows, the room's RunObjects store (shared)
inline std::unique_ptr<EgyMinisHost> make_egy_minis(int64_t source_seed, const godot::Rect2 &world_bounds, const godot::Array &world_rows,
		const godot::Dictionary &store, std::string *r_error) {
	auto host = std::make_unique<EgyMinisHost>();
	if (!host->minis.open(source_seed, world_bounds, world_rows, store, r_error)) return nullptr;
	return host;
}

} // namespace egymini
