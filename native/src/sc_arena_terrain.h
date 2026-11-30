#pragma once

#include "sc_arena_platforms.h"

#include <godot_cpp/variant/rect2.hpp>
#include <optional>
#include <vector>

namespace sc_arena {

// Room.gd's four measured SCArena walls. Units are logical client px.
inline const std::vector<godot::Rect2> solid_walls{
	{-272, 16, 16, 1984}, {1808, 16, 16, 1984}, {-272, 0, 2096, 16}, {-256, 1984, 2064, 16},
};

// SCHopper's probes are axis aligned. Godot skips bodies that contain the
// ray origin, but a ray starting on the far edge can report that edge.
inline std::optional<godot::Vector2> actor_ray(godot::Vector2 from, godot::Vector2 to,
		bool one_way, const std::vector<Platforms::Piece> &pieces) {
	using godot::Rect2;
	using godot::Vector2;
	using godot::real_t;
	const int axis = from.x == to.x ? 1 : 0;
	const int across = 1 - axis;
	const real_t step = to[axis] - from[axis];
	if (step == 0) return {};
	real_t best = 2;
	Vector2 contact;
	auto test = [&](const Rect2 &box) {
		const Vector2 end = box.get_end();
		if (from[across] < box.position[across] || from[across] > end[across]) return;
		if (box.has_point(from)) return;
		const real_t face = step > 0 ? box.position[axis] : end[axis];
		const real_t far = step > 0 ? end[axis] : box.position[axis];
		const real_t t = from[axis] == far ? real_t(0) : (face - from[axis]) / step;
		if (t < 0 || t > 1 || t >= best) return;
		best = t;
		contact = from;
		if (t != 0) contact[axis] = face;
	};
	for (const Rect2 &box : solid_walls) test(box);
	for (const auto &piece : pieces) {
		if (one_way || !piece.one_way) test(Rect2(piece.previous, piece.size));
	}
	return best <= 1 ? std::optional<Vector2>(contact) : std::nullopt;
}

} // namespace sc_arena
