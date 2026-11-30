#pragma once

// The Graveyard runs' mini-Seekers without Godot (lane MB, for lane W's
// Graveyard rooms): full_run_egy.gd's mini_ai (a HulkMidMission whose actors
// are the kernel's egy_actor minis), engine-free, as full_run_egy.gd and
// FullRun drive it:
//   _ready        hulk_mid's state for the run's source seed (lane MA's
//                 MaMission: HulkMidMission.objects(WorldData.load
//                 ("hulk_mid"))), the minis' own HulkController
//                 (_new_controller), next_id 100000000, the room's bounds in
//                 mp, the recipe's solid objects as tick_solids
//   native_actor  an egy_actor command's hulk.miniseeker into actors
//   step          controller.set_players(players_for_controller), then
//                 HulkMidMission._step_actors over hulk_mid's own 1/60 s
//                 steps (HulkRoom.step_actors_effects on controller.players)
//   on_damage / on_destroy   HulkMidMission.on_damage / on_native_destroy
//                 for an id among its actors (FullRun: actors.has(id))
// Every HulkRoom effect goes to the run room's RunObjects store through a
// cavemission::StoreHost (hulk_mid.gd _apply_effects: create, destroy,
// move_to_mp, set_props, anim; sounds as effects, drop_supply as notes).
// Held to Godot's full_run_egy.gd minis by tools/egy_minis_check.py (the same
// commands, players, hits and kills on both sides; every host call compared).

#include "mb_cave_mission.h"

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>

#include <string>
#include <vector>

class MaMission;
class HulkController;
class HulkRoom;

namespace egymini {

// a player as players_for_controller sees one (PlayerHurt.box: feet and size)
struct Player {
	int64_t key = 0;
	godot::Vector2 feet;
	godot::Vector2 size = godot::Vector2(16.0f, 36.0f);
	bool targetable = true;
};

class Minis {
public:
	Minis();
	~Minis();
	Minis(const Minis &) = delete;
	Minis &operator=(const Minis &) = delete;

	// full_run_egy.gd _ready's mini_ai: `world_bounds` the room's bounds in
	// logical px, `world_rows` the recipe world's [id, props] rows, `store`
	// the run room's RunObjects store (shared)
	bool open(int64_t source_seed, const godot::Rect2 &world_bounds, const godot::Array &world_rows, const godot::Dictionary &store,
			std::string *r_error);
	void native_actor(const godot::Dictionary &command, double clock);
	void step(double from_clock, double to_clock, const std::vector<Player> &players);
	void step_controller_players(double from_clock, double to_clock, const godot::Dictionary &players_for_controller);
	void on_damage(int64_t id, int64_t dealt);
	void on_destroy(int64_t id, int64_t reason);
	bool has(int64_t id) const;

	// the host calls' sounds (["sound", id, name]) and drops ({"kind":
	// "drop_supply", "map", "feet"}) since the last take
	godot::Array take_effects();
	godot::Array take_notes();
	// HulkMidMission's fields (actors, next_id, room_time, ...): shared
	godot::Dictionary state() const;
	// WorldHost.players_for_controller for these players
	static godot::Dictionary players_for_controller(const std::vector<Player> &players);

	// the host calls in order, for the check: ["create", id, props],
	// ["destroy", id, reason], ["move", id, xmp, ymp, ms], ["set_props", id,
	// values], ["anim", id, anim, ms], ["sound", id, name], ["drop_supply",
	// map, feet] (off unless `logging`)
	bool logging = false;
	godot::Array log;

private:
	godot::Ref<MaMission> mission;
	godot::Ref<HulkController> controller;
	godot::Ref<HulkRoom> room;
	cavemission::StoreHost host;
	void apply(const godot::Variant &effects);
};

} // namespace egymini
