#pragma once

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/rect2.hpp>

#include <array>
#include <cstdint>
#include <deque>
#include <vector>

namespace sc_arena {

// SCPlatforms' moving bodies and split particles, in logical client px.
// Serials preserve the Godot child order while the live piece list changes.
class Platforms {
public:
	struct Leg {
		godot::Vector2 to;
		double seconds;
	};

	struct Ring {
		uint64_t piece;
		godot::Vector2 centre;
		double radius, omega, angle;
	};

	struct Piece {
		uint64_t serial;
		godot::Vector2 position, size, previous;
		bool one_way;
		int side = 0;
		bool resplit_done = false;
		std::deque<Leg> path;
		godot::Vector2 leg_from, blast_velocity;
		double leg_elapsed = 0, blast_left = 0;
		bool blast_steady = false;
		Ring ring{};

		godot::Rect2 box() const { return {position, size}; }
		godot::Vector2 centre() const;
		bool arrived() const { return path.empty() && blast_left <= 0; }
		void step(double dt);
		void plan(std::deque<Leg> legs);
		void blast(godot::Vector2 velocity, double seconds, bool steady = false);
	};

	struct Particle {
		uint64_t serial;
		godot::Vector2 position, velocity;
		double gravity;
		double age = 0;
	};

	explicit Platforms(uint64_t seed);
	void set_phase(int value) { phase = value; }
	void step(double dt);
	bool all_arrived() const;
	godot::Rect2 cloud() const;
	const std::vector<Piece> &pieces() const { return bodies; }
	const std::vector<Particle> &particles() const { return debris; }
	int particles_thrown() const { return thrown; }

	void break_ledge();
	void send_halves(const std::array<godot::Vector2, 2> &targets);
	int scream_contact(const godot::Rect2 &box, bool resplit);
	void finish_resplit();
	void gather_bar(const std::vector<godot::Vector2> &slots, bool ordered = false);
	void route(int from_corner);
	void form(const std::vector<godot::Vector2> &slots, bool ordered);
	void to_sides();
	std::vector<Ring> rings_entry(const std::vector<std::array<double, 4>> &circles);
	void start_rings(const std::vector<Ring> &plan);
	void to_line(const std::vector<godot::Vector2> &slots);

private:
	Piece &add(godot::Vector2 at, godot::Vector2 size, bool one_way);
	void burst(const godot::Rect2 &box, int count);
	godot::Vector2 random_blast();
	void shatter_half(size_t index);
	void resplit_piece(size_t index);
	void plan(Piece &piece, const std::vector<godot::Vector2> &points);
	std::vector<godot::Vector2> assign(const std::vector<godot::Vector2> &slots, bool ordered);
	double speed() const;

	enum class Stage { ledge, halves, fragments, line };
	Stage stage = Stage::ledge;
	int phase = 0, thrown = 0;
	uint64_t next_serial = 1;
	double resplit_rate = -1, resplit_carry = 0;
	std::vector<Piece> bodies;
	std::vector<Particle> debris;
	godot::Ref<godot::RandomNumberGenerator> rng;
};

} // namespace sc_arena
