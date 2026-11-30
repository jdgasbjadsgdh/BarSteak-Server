#pragma once

#include "sc_arena_actors.h"
#include "sc_arena_platforms.h"

#include <godot_cpp/variant/dictionary.hpp>
#include "sc_shot_kernel.h"

#include <optional>
#include <unordered_map>

namespace sc_arena {

// SCShotKernel's existing sweeps and plinko, supplied with the C++ platforms.
class ShotTerrain {
public:
	ShotTerrain();
	void set_platforms(const std::vector<Platforms::Piece> &pieces);
	std::optional<godot::Vector2> impact(godot::Vector2 at, godot::Vector2 step, godot::Vector2 size) const;
	double landing(godot::Vector2 from, godot::Vector2 to, godot::Vector2 size) const;
	godot::Array plinko(godot::Vector2 at, godot::Vector2 v, godot::Vector2 size, double dt, int64_t support) const;

private:
	godot::Ref<ScShotKernel> kernel;
	std::unordered_map<uint64_t, godot::Ref<godot::RefCounted>> identities;
};

enum class ShotKind { squid, lob, launch, plinko, aimed, nova, bomb, bits, scream };

class Shot {
public:
	Shot(uint64_t serial, ShotKind kind, godot::Vector2 centre, godot::Vector2 velocity, bool elite);
	void reference(const godot::Dictionary &profile, godot::Vector2 offset,
		double window, const godot::Dictionary &dwell, godot::RandomNumberGenerator &rng);
	void charge();
	void release(godot::Vector2 at, godot::Vector2 v);
	// True for a landed bomb. The fight owns the resulting bits.
	bool step(double dt, const ShotTerrain &terrain, const godot::Array &shields);
	void end_shield();
	int damage() const;
	bool shieldable() const;
	godot::Rect2 box() const { return {position, size}; }
	godot::Vector2 centre() const;
	godot::String clip() const;
	godot::Dictionary anim;
	double animation_at = 0, pose_at = 0;
	int pose = 1, facing = 0;
	bool rotate = false, driven = true, charging = false, removed = false, held = false, settled = false;
	uint64_t serial;
	ShotKind kind;
	double age = 0, art_ms = 0, gravity = 0;
	godot::Vector2 position, velocity, size;

private:
	struct Motion {
		godot::Vector2 begin;
		double since = 0;
		godot::Dictionary move;
		godot::Vector2 at(double when) const;
		void set(const godot::Dictionary &value, double when);
	};
	void apply(double through);
	void recall(const godot::Dictionary &profile, const godot::Dictionary &dwell,
		double window, godot::RandomNumberGenerator &rng);
	bool finish(bool landed, godot::Vector2 from, const godot::Array &shields);
	bool shield(godot::Vector2 from, const godot::Array &shields);

	std::optional<Motion> motion;
	godot::Dictionary fall_move;
	godot::Array commands;
	godot::Vector2 offset;
	int64_t next_command = 0, support = 0;
	double real_age = 0, held_ms = 0, life, scale, fall_at, reference_duration = -1;
	bool elite, falling = false;
};

} // namespace sc_arena
