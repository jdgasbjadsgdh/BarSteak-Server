// The Graveyard runs' mini-Seekers without Godot (see mb_egy_minis.h).

#include "mb_egy_minis.h"

#include "ma_hulk_controller.h"
#include "ma_mission.h"
#include "world_room_data.h"

#include "../standalone/data/world_data.hpp"

#include <algorithm>

using namespace godot;

namespace egymini {

namespace {

// HulkMidMission.HZ
constexpr double HZ = 60.0;

Variant load(const String &file) {
	return bs::data::WorldData::load("hulk_mid", file);
}

Array arr(std::initializer_list<Variant> items) {
	Array out;
	for (const auto &v : items) out.push_back(v);
	return out;
}

} // namespace

Minis::Minis() {}
Minis::~Minis() {}

bool Minis::open(int64_t source_seed, const Rect2 &world_bounds, const Array &world_rows, const Dictionary &store, std::string *r_error) {
	// mini_ai = HulkMidMission.new(source_seed); mini_ai.objects(WorldData.load("hulk_mid"))
	Dictionary tables;
	const PackedStringArray names = MaMission::tables_for("hulk_mid");
	for (int64_t i = 0; i < names.size(); i++) tables[names[i]] = load(names[i]);
	mission.instantiate();
	const Array rows = mission->open("hulk_mid", source_seed, tables, Dictionary(load("world")), Dictionary());
	if (rows.is_empty()) {
		*r_error = "hulk_mid's tables are missing";
		return false;
	}
	Dictionary st = mission->get_state();
	// mini_ai._host = run_adapter._host (MaMission's state has a host from the start)
	// mini_ai.controller = mini_ai._new_controller(): HulkController.setup(_pack_me(), seed_value)
	const Dictionary pack = st["pack"];
	Dictionary view;
	view["entities"] = pack["entities"];
	view["scene"] = pack["scene"];
	controller.instantiate();
	controller->setup(view, source_seed);
	st["next_id"] = int64_t(100000000);
	st["_bounds_mp"] = Rect2(world_bounds.position * real_t(512.0), world_bounds.size * real_t(512.0));
	// mini_ai.tick_solids.clear(), then the recipe's solid objects (in place:
	// the array objects() left there)
	Array tick = st["tick_solids"];
	tick.clear();
	for (int64_t i = 0; i < world_rows.size(); i++) {
		const Dictionary p = Array(world_rows[i])[1];
		if (int64_t(p.get("terraintype", 0)) == 1) tick.push_back(arr({ p.get("xmp", 0), p.get("ymp", 0), p.get("wmp", 0), p.get("hmp", 0) }));
	}
	room.instantiate();
	host.store = store;
	return true;
}

Dictionary Minis::state() const { return mission.is_valid() ? mission->get_state() : Dictionary(); }

bool Minis::has(int64_t id) const { return Dictionary(state().get("actors", Dictionary())).has(id); }

// full_run_egy.gd native_actor: a kernel egy_actor's mini-Seeker
void Minis::native_actor(const Dictionary &command, double clock) {
	const int64_t oid = int64_t(command.get("id", 0));
	const Dictionary p = WorldRoomData::ints(command.get("props", Dictionary()));
	if (String(p.get("vid", "")) != "hulk.miniseeker") return;
	Dictionary actors = state()["actors"];
	Dictionary row;
	row["id"] = oid;
	row["vid"] = "hulk.miniseeker";
	row["props"] = p;
	row["pos"] = arr({ double(p["xmp"]), double(p["ymp"]) });
	row["vel"] = arr({ 0.0, 0.0 });
	row["born"] = clock;
	row["expire"] = Variant();
	row["next_sync"] = 0.0;
	row["pose"] = int64_t(-1);
	row["hp"] = p.get("hitpoints", Variant());
	row["kind"] = "mini";
	row["launch_until"] = clock;
	row["activated"] = false;
	row["cycle_origin"] = clock;
	row["next_trail"] = clock;
	row["target"] = Variant();
	actors[oid] = row;
}

// WorldHost.players_for_controller (ServerGlue.world_host_players): the
// targetable players, each its hurt box's centre in mp (x2 px, x256)
Dictionary Minis::players_for_controller(const std::vector<Player> &players) {
	Dictionary out;
	for (const Player &p : players) {
		if (!p.targetable) continue;
		const Rect2 box(p.feet - Vector2(p.size.x * real_t(0.5), p.size.y), p.size);
		const Vector2 c = box.get_center() * real_t(2.0) * real_t(256.0);
		Dictionary row;
		row["center"] = arr({ double(c.x), double(c.y) });
		row["alive"] = true;
		out[p.key] = row;
	}
	return out;
}

void Minis::step(double from_clock, double to_clock, const std::vector<Player> &players) {
	step_controller_players(from_clock, to_clock, players_for_controller(players));
}

// full_run_egy.gd _physics_process' minis part
void Minis::step_controller_players(double from_clock, double to_clock, const Dictionary &players) {
	if (!mission.is_valid()) return;
	controller->set_players(players);
	Dictionary st = state();
	double t = from_clock;
	while (t < to_clock - 1e-9) {
		const double st_dt = std::min(1.0 / HZ, to_clock - t);
		t = to_clock - (t + st_dt) < 1e-9 ? to_clock : t + st_dt;
		st["room_time"] = t;
		apply(room->step_actors_effects(st, controller->get_players(), st_dt));
	}
	st["room_time"] = to_clock;
}

void Minis::on_damage(int64_t id, int64_t dealt) {
	if (!has(id)) return;
	apply(room->damage(state(), controller.ptr(), id, dealt));
}

void Minis::on_destroy(int64_t id, int64_t reason) {
	if (!has(id)) return;
	apply(room->native_destroy(state(), controller.ptr(), id, reason));
}

// hulk_mid.gd _apply_effects on the run's host
void Minis::apply(const Variant &effects) {
	if (effects.get_type() != Variant::ARRAY) return;
	const Array list = effects;
	for (int64_t i = 0; i < list.size(); i++) {
		const Array e = list[i];
		switch (int64_t(e[0])) {
			case 0:
				if (logging) log.push_back(arr({ "create", int64_t(e[1]), Dictionary(e[2]).duplicate(true) }));
				host.create(int64_t(e[1]), e[2]);
				break;
			case 1:
				if (logging) log.push_back(arr({ "destroy", int64_t(e[1]), int64_t(e[2]) }));
				host.destroy(int64_t(e[1]), int64_t(e[2]));
				break;
			case 2:
				if (logging) log.push_back(arr({ "drop_supply", "hulk_mid", arr({ double(Vector2(e[1]).x), double(Vector2(e[1]).y) }) }));
				host.drop_supply("hulk_mid", e[1]);
				break;
			case 3:
				if (logging) log.push_back(arr({ "move", int64_t(e[1]), double(e[2]), double(e[3]), int64_t(e[4]) }));
				host.move_to_mp(int64_t(e[1]), double(e[2]), double(e[3]), int64_t(e[4]));
				break;
			case 4:
				if (logging) log.push_back(arr({ "set_props", int64_t(e[1]), Dictionary(e[2]).duplicate(true) }));
				host.set_props(int64_t(e[1]), e[2]);
				break;
			case 5:
				if (logging) log.push_back(arr({ "anim", int64_t(e[1]), int64_t(e[2]), int64_t(e[3]) }));
				host.anim(int64_t(e[1]), int64_t(e[2]), int64_t(e[3]));
				break;
			case 6:
				if (logging) log.push_back(arr({ "sound", int64_t(e[1]), String(e[2]) }));
				host.sound(int64_t(e[1]), String(e[2]));
				break;
			default:
				break; // (7, the victory: never a mini's)
		}
	}
}

Array Minis::take_effects() {
	Array out = host.effects;
	host.effects = Array();
	return out;
}

Array Minis::take_notes() {
	Array out = host.notes;
	host.notes = Array();
	return out;
}

} // namespace egymini
