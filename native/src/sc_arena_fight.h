#pragma once

#include "sc_arena_formations.h"
#include "sc_arena_phase.h"
#include "sc_arena_shots.h"

#include <deque>
#include <memory>
#include <functional>
#include <vector>

namespace sc_arena {

class Arena {
public:
	struct Vortex {
		uint64_t serial;
		godot::Vector2 position;
		double opened;
		std::deque<double> hoppers;
		bool spout;
		ActorArt art{"scboss/vortex"};
	};
	struct Blast {
		uint64_t serial;
		godot::Vector2 position;
		double age = 0;
		ActorArt art{"scboss/hopper/explosion"};
	};

	Arena(bool elite, uint64_t seed, const godot::Dictionary &profiles, const godot::Dictionary &clips,
		const godot::Dictionary &head_boxes);
	void frame(double dt, const std::vector<Target> &players, const godot::Array &shields);
	void hit_head(int64_t damage);
	std::optional<int64_t> hit_actor(uint64_t serial, int64_t damage);
	std::vector<godot::Rect2> touches() const;
	godot::Rect2 head_box() const;
	double flash() const;
	bool complete() const { return phase.finished(); }
	double time() const { return phase.seconds(); }

	PhaseClock phase;
	Platforms platforms;
	ActorArt head{"scboss/head"}, body{"scboss/body"};
	std::array<ActorArt, 4> eyes{{{"scboss/eye"}, {"scboss/eye"}, {"scboss/eye"}, {"scboss/eye"}}};
	std::vector<Squid> squids;
	std::vector<Hopper> hoppers;
	std::deque<Shot> shots;
	std::vector<Vortex> vortices;
	std::vector<Blast> blasts;
	std::unordered_map<uint64_t, double> platform_art;
	godot::String stage = "ledge";
	bool elite;

private:
	void slice(double dt, const std::vector<Target> &players, const godot::Array &shields);
	void art_tick(double dt);
	bool advance(ActorArt &art, double dt);
	void phase_changed();
	void after(double seconds, std::function<void()> action);
	void run_pending();
	void set_stage(const godot::String &name, const godot::String &shape = "");
	void run_stage();
	void start_attack(const godot::String &kind);
	void reference_shot(const godot::Dictionary &profile, int serial, double window, int group);
	void scream(bool resplit);
	void after_scream(bool resplit);
	void leave_stage();
	void retarget(const godot::String &station);
	void retract();
	void open_vortices();
	void run_vortices();
	void run_summons();
	void summon();
	void run_eyes(const std::vector<Target> &players);
	void charge_eye(size_t index);
	void run_lava();
	void bomb_burst(godot::Vector2 at);
	void add_blast(godot::Vector2 at);
	godot::Vector2 eye_at(size_t index) const;
	godot::Vector2 attack_origin(const godot::Vector2 &size) const;
	godot::Array current_head_boxes() const;
	Shot &spawn_shot(ShotKind kind, godot::Vector2 at, godot::Vector2 v);
	double route_seconds(const godot::String &station) const;

	uint64_t next_serial = 1;
	int stage_serial = 0, circuit_step = -1, circuit_round = 0;
	double since_damage = -1, next_summon = 0, next_lava = 0, eye_period = 0;
	bool arrived = false, fine = false, post_scream_bar = false, lava = false, splitting = false;
	godot::String stage_shape, last_family;
	std::vector<uint64_t> screams;
	std::array<double, 4> next_eye{};
	std::vector<std::pair<double, std::function<void()>>> pending;
	std::unordered_map<int, godot::Vector2> nova_offsets;
	std::vector<Platforms::Ring> rings;
	godot::Dictionary bank, clips, head_boxes, layout;
	godot::Array collision_head;
	ShotTerrain terrain;
	godot::Ref<godot::RandomNumberGenerator> rng, eye_rng;
	std::unique_ptr<Formations> formations;
	std::vector<Target> players_now;
};

} // namespace sc_arena
