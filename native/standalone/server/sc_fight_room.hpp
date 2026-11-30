#pragma once

#include <sc_arena_fight.h>

#include <memory>
#include <string>
#include <unordered_map>

namespace standalone {

// The standalone versions of Room._spawn_sc_boss's two SCFight arenas.
class ScFightRoom {
public:
	static bool hosts(const godot::String &map, const godot::String &role);
	static bool load_data(const godot::String &path, std::string *error);
	static bool data_loaded();
	bool open(const godot::String &map, int64_t seed, const godot::String &role, std::string *error);

	godot::Dictionary create_world(int64_t id, const godot::Vector2 &at, bool quick, int64_t population = 1);
	godot::Dictionary publish(int64_t population = 1, int64_t now_ms = -1);
	void frame(const godot::Array &players, double dt = 1.0 / 60.0);
	godot::Vector2 spawn_feet(const godot::String &entry = "default") const;
	godot::String art_pvid() const;
	static godot::Dictionary player_row(int64_t id, const godot::String &name, const godot::Dictionary &state);

	void arrived(int64_t) {}
	void damage(int64_t id, int64_t dealt, int64_t player);
	void destroyed(int64_t id, int64_t reason);
	void interact(int64_t id, int64_t player);
	const godot::Dictionary &store() const { return objects_store; }
	godot::Dictionary record() { return retail_record; }
	godot::Array take_notes();
	godot::Array take_effects() { return {}; }
	godot::Array take_commands() { return {}; }
	godot::Dictionary take_removed_reasons();
	int64_t clock() const;
	int64_t publications() const;
	bool failed() const { return false; }
	const sc_arena::Arena &fight_state() const { return *fight; }

private:
	struct Links {
		int64_t receiver = 0, art = 0, geometry = 0;
		bool rotates = false;
	};
	struct Health {
		int64_t max, last, revision = 0;
	};

	godot::Dictionary rows(int64_t population, int64_t now, const godot::Array &feet);
	void terrain_rows(godot::Dictionary out);
	void actor_rows(godot::Dictionary out, const godot::Array &feet);
	void head_rows(godot::Dictionary out, const godot::Array &feet);
	void shot_row(godot::Dictionary out, const sc_arena::Shot &shot);
	void art_row(godot::Dictionary out, int64_t id, godot::Vector2 at, int64_t z,
		const sc_arena::ActorArt &state, int64_t link = 0, double flash = 0, double facing = 1,
		double angle = 0, bool *rotates = nullptr, bool seek = false, int64_t override_state = -1);
	godot::Dictionary receiver(godot::Dictionary out, int64_t id, godot::Rect2 box, int64_t hp,
		const godot::String &vid, bool gated, int64_t armor = 0);
	void sync_terrain();
	int64_t head_hp() const;

	godot::String map;
	int64_t seed = 0, next_id = 0, geometry_next = 0, exit = 0, head_id = 0;
	double ms = 0, won_at = -1;
	godot::Dictionary definition, retail_record, objects_store, previous_pools, clips, templates;
	godot::Array player_feet, notes;
	std::unique_ptr<sc_arena::Arena> fight;
	std::unordered_map<uint64_t, Links> platform_links, actor_links;
	std::unordered_map<int64_t, Health> health;
};

} // namespace standalone
