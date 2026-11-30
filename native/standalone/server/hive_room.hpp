#pragma once

#include <hive_fight.h>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <memory>
#include <string>
#include <unordered_map>

namespace standalone {

// The two standalone Hive arenas. The fixture contains the measured room
// and BPB descriptors. Fight owns the live simulation, and this adapter
// publishes the same IDs and properties as retail_game.gd's scene walk.
class HiveRoom {
public:
	static bool hosts(const godot::String &map, const godot::String &role);
	static bool load_data(const godot::String &path, std::string *error);
	static bool data_loaded();
	bool open(const godot::String &map, int64_t seed, const godot::String &role, std::string *error);

	godot::Dictionary create_world(int64_t id, const godot::Vector2 &spawn, bool quick, int64_t population = 1);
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
	godot::Array take_effects();
	godot::Array take_commands() { return {}; }
	godot::Dictionary take_removed_reasons();
	int64_t clock() const { return int64_t(ms); }
	int64_t publications() const;
	bool failed() const { return false; }
	const hive::Fight &fight_state() const { return *fight; }

private:
	struct ShotIds {
		int64_t body = 0, art = 0;
		bool rotates = false;
	};
	godot::Dictionary rows(int64_t population, int64_t now, const godot::Array &feet);
	void boss_rows(godot::Dictionary out, const godot::Dictionary &pools, int64_t now, const godot::Array &feet);
	void shot_rows(godot::Dictionary out);
	void sync_store();

	godot::String map;
	int64_t seed = 0, next_id = 0, exit_id = 0;
	int64_t receiver_id = 0, receiver_max = 0, receiver_last = 0, receiver_revision = 0;
	double ms = 0, exit_ms = 0;
	godot::Dictionary definition, retail_record, objects_store;
	godot::Array player_feet, notes, effects;
	std::unique_ptr<hive::Fight> fight;
	std::array<int64_t, 12> mouth_ids{};
	std::unordered_map<uint64_t, ShotIds> shot_ids;
	godot::Dictionary exit_armed;
};

} // namespace standalone
