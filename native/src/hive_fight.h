#pragma once

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <array>
#include <cstdint>
#include <deque>
#include <vector>

// State and physics for the Godot Hive arenas. All positions and sizes are
// logical px (512 mPixels per px). Only the wire adapter assigns object IDs.
namespace hive {

enum class Clip { body, vines, mouth, fire, spirit, spirit_pop, sliver, sliver_pop,
	appear, residue, fade, count };

struct Animation {
	Clip clip = Clip::body;
	double ms = 0;
	bool finished = false;

	void play(Clip next) { *this = {next}; }
};

struct Player {
	godot::Vector2 feet;
	double height;
	bool targetable;
};

struct Shot {
	enum class Kind { spirit, sliver, residue };

	uint64_t serial;
	Kind kind;
	godot::Vector2 position, velocity;
	double age = 0, seek_age = 0, seek_seconds = 0, held_ms = 0;
	Animation art;
	bool ending = false, disarmed = false, held = false, removed = false;

	godot::Rect2 hitbox() const;
	int damage(double scale) const;
};

class Fight {
public:
	using Durations = std::array<int, static_cast<size_t>(Clip::count)>;

	Fight(bool elite, std::vector<godot::Rect2> solids, std::vector<godot::Rect2> ledges, Durations clips);
	void step(double dt, const std::vector<Player> &players, const godot::Array &shields = {});
	void advance_art(double dt);
	void hit(int64_t dealt);
	void end_shield(uint64_t serial);

	godot::Rect2 boss_box() const;
	const std::deque<Shot> &shots() const { return projectiles; }
	const std::vector<godot::Rect2> &platforms() const { return ledges; }
	const std::array<Animation, 12> &mouths() const { return mouth_art; }
	const std::array<bool, 6> &mouths_firing() const { return mouth_firing; }
	const Animation &body() const { return body_art; }
	const Animation &vines() const { return vines_art; }
	godot::real_t platform_offset(size_t index) const;
	double flash() const;
	double scale() const { return speed_scale; }
	int stage() const { return phase; }
	int64_t hp() const { return health; }
	bool alive() const { return health > 0; }

private:
	void fire(double dt);
	void step_shot(Shot &shot, double dt, const std::vector<Player> &players, const godot::Array &shields);
	bool take_shield(Shot &shot, const godot::Array &shields, const godot::Vector2 &moved);
	void seek(Shot &shot, double dt, const std::vector<Player> &players) const;
	bool surface(godot::Vector2 from, godot::Vector2 step, bool one_way, godot::Vector2 &at) const;
	godot::Vector2 clear_origin(godot::Vector2 from, godot::Vector2 back) const;
	Shot &spawn(Shot::Kind kind, godot::Vector2 at, godot::Vector2 velocity, Clip clip);
	void finish(Shot &shot);
	bool advance(Animation &animation, double dt);

	const double speed_scale;
	const int64_t stage_health;
	double phase_age = 0, firing_age = 0, platform_age_ms = 0, since_damage_ms = -1;
	int phase = 1;
	int64_t health;
	uint64_t next_shot = 1;

	Durations durations;
	std::vector<godot::Rect2> solids, ledge_bases, ledges;
	std::deque<Shot> projectiles;
	std::array<double, 6> next_spirit, next_windup;
	std::array<Animation, 12> mouth_art;
	std::array<bool, 6> mouth_firing{};
	Animation body_art{Clip::body}, vines_art{Clip::vines};
	godot::Ref<godot::RandomNumberGenerator> steering;
};

} // namespace hive
