#pragma once

#include "sc_arena_platforms.h"
#include <godot_cpp/variant/dictionary.hpp>

namespace sc_arena {

class Formations {
public:
	Formations(const godot::Dictionary &bank, godot::RandomNumberGenerator &rng) : bank(bank), rng(rng) {}
	godot::String weighted(const godot::Dictionary &weights, double nova_odds = 1.0);
	godot::String shape(int slot, const godot::String &side, bool elite);
	godot::Dictionary layout(int slot, const godot::String &shape);
	std::vector<std::array<double, 4>> circles(const godot::Dictionary &layout);
	std::vector<godot::Vector2> points(const std::vector<Platforms::Piece> &pieces,
		const godot::Array &refs, bool pachinko) const;
	std::array<godot::Vector2, 2> halves();
	std::vector<godot::Vector2> opening_bar(size_t n);
	std::vector<godot::Vector2> line(size_t n);

private:
	void balance(const std::vector<Platforms::Piece> &pieces, std::vector<godot::Vector2> &targets) const;
	godot::Dictionary bank;
	godot::RandomNumberGenerator &rng;
};

template <size_t N>
double quantile(const double (&table)[N], godot::RandomNumberGenerator &rng) {
	const double u = double(rng.randf()) * (N - 1);
	const size_t i = std::min(size_t(u), N - 2);
	return table[i] + (table[i + 1] - table[i]) * (u - double(i));
}

} // namespace sc_arena
