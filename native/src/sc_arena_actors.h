#pragma once

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace sc_arena {

struct Target {
	godot::Vector2 feet;
	bool targetable;
};

std::optional<godot::Vector2> nearest(const std::vector<Target> &players, godot::Vector2 at);

struct ActorArt {
	godot::String key;
	double ms = 0;

	void play(const godot::String &clip);
};

struct SquidShot {
	godot::Vector2 centre, velocity;
};

class Squid {
public:
	enum class State { marker, alive, dying };

	Squid(uint64_t serial, godot::Vector2 hand, godot::Vector2 target, uint64_t seed, bool elite);
	std::vector<SquidShot> step(double dt, const std::vector<Target> &players);
	void hit(int64_t dealt);
	void art_finished();
	godot::Rect2 box() const;
	double flash() const;
	int contact_damage() const;
	bool can_die() const;
	bool removed() const { return gone; }

	uint64_t serial;
	godot::Vector2 position, velocity;
	State state = State::marker;
	int64_t hp = 1500;
	double age = 0;
	ActorArt art{"scboss/squid/marker"};

private:
	void die();
	void emerge();
	std::vector<SquidShot> fire(const std::vector<Target> &players);

	godot::Vector2 from, destination;
	double heading = 0, turn = 0, since_shot = 0, dying_for = 0;
	double since_damage_ms = -1;
	bool elite, armed = false, gone = false;
	godot::Ref<godot::RandomNumberGenerator> rng;
};

using ActorRay = std::function<std::optional<godot::Vector2>(godot::Vector2 from, godot::Vector2 to, bool platforms)>;

class Hopper {
public:
	Hopper(uint64_t serial, godot::Vector2 at, uint64_t seed, bool elite);
	bool step(double dt, const ActorRay &ray);
	void hit(int64_t dealt);
	bool art_finished();
	godot::Rect2 box() const;
	double flash() const;
	int contact_damage() const;
	bool removed() const { return gone; }

	uint64_t serial;
	godot::Vector2 position, velocity;
	int64_t hp;
	double age = 0, facing;
	bool dying = false, exploding = false;
	ActorArt art{"scboss/hopper/air"};

private:
	void die();
	bool explode();

	double since_damage_ms = -1;
	double next_hop = 1.6, crouching = -1, rise_for = 0;
	double dying_for = 0, exploding_for = 0, floor_despawn;
	bool elite, gone = false;
	godot::Ref<godot::RandomNumberGenerator> rng;
};

} // namespace sc_arena
