#pragma once

// WorldHost.players_for_controller for the standalone's rooms (egy-bugs lane,
// 2026-11-29): of the hub's player rows for a room (Hub::run_tick), the ones
// an enemy may target -- retail_player.gd is_enemy_targetable (not downed,
// not hidden by /invis) and never a Spark (the hub's "targetable", see
// session.cpp run_tick). retail_game.gd gives a room's controllers, mission
// adapters and kernel step only these (WorldHost._physics_process:
// adapter.step(self, delta, players_for_controller()); full_run.gd step ->
// _step_command(players)); everything else of the room (walk-in doors in
// these rooms, trigger objects, the hurt boxes' feet, the publication) keeps
// every player. The rows are given without the hub's own keys ("targetable",
// "view_s"), as full_run.gd _players builds them.

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

namespace standalone {

inline godot::Array targetable_rows(const godot::Array &players) {
	godot::Array out;
	for (int64_t i = 0; i < players.size(); ++i) {
		const godot::Dictionary row = players[i];
		if (!bool(row.get("targetable", true))) continue;
		if (!row.has("targetable") && !row.has("view_s")) {
			out.append(row);
			continue;
		}
		godot::Dictionary plain = row.duplicate();
		plain.erase("targetable");
		plain.erase("view_s");
		out.append(plain);
	}
	return out;
}

} // namespace standalone
