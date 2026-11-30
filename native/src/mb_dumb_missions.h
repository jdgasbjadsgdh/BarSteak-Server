#pragma once

// The Elite Underground Base missions' own rules for the standalone server
// (lane MB, round 4): DumbWaveMission (dumb_wave.gd: the endless and normal
// wave rooms) and DumbMidMission (dumb_mid.gd: the Bouncing Betty), with
// DumbRoom's script-side helpers (dumb_common.gd: _refresh_players,
// _enqueue, _spawn_npc, _region_of, make_telepads, use_telepad, open_doors,
// _w_create, _command, _move) and MissionAdapter's (mission_adapter.gd: slice_count, phase,
// created/retired), statement for statement. Engine-free: the robots, shots
// and lifts are MB14's dumbroom::Room, the controllers MB9-MB11's
// (DumbWaveController, DumbBossController, DumbMidController, plain C++
// objects here), and every
// effect on the room goes through dumbmission::Host (dumbroom::Host plus the
// titles, the victory and a player's way out).
//
// Godot keeps the scripts (the reference); the standalone server's
// GodotRunRoom (native/standalone/server/godot_run_room.hpp) hosts these on
// a RunObjects store (StoreHost), held to Godot's room frame by frame
// (tools/godot_run_room_check.py).
//
// Not here: a player's teleport between pads (use_telepad: on the original
// client's server its pad's reaction moves it, and the script returns), the
// victory's chest (WorldHost._victory_chest: the hub's, on the "victory"
// note).

#include "mb_dumb_boss.h"
#include "mb_dumb_mid.h"
#include "mb_dumb_room.h"
#include "mb_dumb_wave.h"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

#include <memory>
#include <string>

namespace dumbmission {

class Mission;

class Host : public dumbroom::Host {
public:
	Mission *mission = nullptr;
	// WorldHost.show_title, declare_victory, leave_mission
	virtual void title(const godot::String &text) = 0;
	virtual void victory() = 0;
	virtual void leave() = 0;
	// the object's server-only "refusing" meta (boss_guard.gd, retail_game.gd
	// _refusing)
	virtual void set_refusing(int64_t oid, bool refusing) = 0;
	void npc_died(int64_t oid) override;
};

// a Host over a RunObjects store (WorldHost.create/set_props/move_to_mp/
// anim/destroy as RunObjects carries them out); what the clients get besides
// the store: `effects` (["sound", id, name], ["title", text, x, y]) and
// `notes` ({"kind": "victory"}, {"kind": "leave"}, {"kind": "drop_supply",
// "map", "feet"})
class StoreHost : public Host {
public:
	godot::Dictionary store;
	godot::Array effects, notes;
	bool present() override { return true; }
	bool object_place(int64_t oid, double &x, double &y) override;
	void create(int64_t oid, const godot::Dictionary &props) override;
	void set_props(int64_t oid, const godot::Dictionary &values) override;
	void move_to_mp(int64_t oid, double x, double y, int64_t dt_ms) override;
	void sound(int64_t oid, const godot::String &name) override;
	void anim(int64_t oid, int64_t anim_id, int64_t time_ms) override;
	void destroy(int64_t oid, int64_t reason) override;
	void drop_supply(const godot::String &map, const godot::Vector2 &feet_cpx) override;
	void title(const godot::String &text) override;
	void victory() override;
	void leave() override;
	void set_refusing(int64_t oid, bool refusing) override;
	bool won = false;
};

class Mission {
public:
	Mission(const godot::String &map, int64_t room_seed);
	virtual ~Mission() {}
	Mission(const Mission &) = delete;
	Mission &operator=(const Mission &) = delete;

	// the dumb mission of `map` (null: none)
	static std::unique_ptr<Mission> make(const godot::String &map, int64_t room_seed);

	dumbroom::Room room;
	Host *host = nullptr;
	godot::String map_id;
	int64_t seed_value = 0;
	godot::String phase = "waiting";
	godot::Dictionary created;
	godot::Dictionary scene, templates, species, effects;
	godot::Array queue;
	int64_t sequence = 0;
	double room_time = 0.0;
	bool prepared = false, doors_open = false;
	godot::Dictionary npc_regions;
	godot::Array solids;

	void bind(Host *p_host);
	// objects(world): the pack, then WorldData.objects_from_templates
	virtual bool load_pack(std::string *r_error);
	godot::Array objects();
	virtual godot::Array dynamic_ids();
	virtual int64_t spawn_id();
	virtual int64_t exit_id();
	// MissionAdapter.step with the room's players (GodotRunRoom::player_row's
	// rows, their "box" PlayerHurt.box)
	virtual void step(double dt, const godot::Array &players) = 0;
	virtual void on_damage(int64_t id, int64_t dealt) = 0;
	virtual void on_native_destroy(int64_t id, int64_t reason) = 0;
	virtual void on_interact(int64_t id) = 0;
	virtual void controller_npc_died(int64_t) {}
	virtual godot::Variant species_props(const godot::String &) { return godot::Variant(); }

	static int64_t slice_count(double dt);
	void refresh_players(const godot::Array &players);
	void enqueue(double at, const godot::String &kind, const godot::Dictionary &values = godot::Dictionary());
	void w_create(int64_t oid, const godot::Dictionary &props);
	godot::Variant spawn_npc(const godot::String &species_name, double at, const godot::Variant &position);
	godot::Variant region_of(double x, double surface);
	godot::Array solid_rects();
	void make_telepads(const godot::Array &pairs);
	void open_doors(const godot::Array &door_ids);
	// a recorded server command (modifyprops, playsound, move-to)
	void command(int64_t objid, const godot::Dictionary &cmd, double at);
	void move(int64_t objid, const godot::Dictionary &law, double at);
};

// DumbWaveMission: dumb_wave and dumb_normal_wave
class Wave : public Mission {
public:
	Wave(int64_t room_seed, const godot::String &map);
	godot::Dictionary waves;
	godot::Ref<DumbWaveController> ctl;
	godot::Array roster;
	double hp_factor = 1.0;

	godot::Variant species_props(const godot::String &name) override;
	bool load_pack(std::string *r_error) override;
	godot::Array dynamic_ids() override;
	int64_t exit_id() override;
	void on_interact(int64_t id) override;
	void teleport(int64_t source, int64_t destination);
	virtual void prepare();
	void make_controller();
	void step(double dt, const godot::Array &players) override;
	void wave_slice(double dt);
	void controller_npc_died(int64_t objid) override;
	godot::Dictionary available_spawn_species(const godot::Dictionary &spec);
	godot::Variant weighted(const godot::Array &names, const godot::Array &weights);
	godot::String choose_spawn_species(const godot::Dictionary &spec, const godot::Variant &allowed);
	godot::Variant batch_region(const godot::Dictionary &spec, int64_t count);
	void spawn_batch(const godot::Dictionary &event);
	void controller_event(const godot::Dictionary &event);
	void on_damage(int64_t id, int64_t dealt) override;
	void on_native_destroy(int64_t id, int64_t reason) override;
};

// DumbMidMission: dumb_mid (on DumbWaveMission)
class Mid : public Wave {
public:
	explicit Mid(int64_t room_seed);
	godot::Dictionary betty, shields;
	godot::Ref<DumbMidController> mctl;

	bool load_pack(std::string *r_error) override;
	godot::Array dynamic_ids() override;
	void prepare() override;
	void step(double dt, const godot::Array &players) override;
	void mid_slice(double dt);
	void mid_event(const godot::Dictionary &event);
	void on_damage(int64_t id, int64_t dealt) override;
	void on_native_destroy(int64_t id, int64_t reason) override;
};

// DumbBossMission: dumb_boss (on DumbRoom)
class Boss : public Mission {
public:
	explicit Boss(int64_t room_seed);
	godot::Dictionary B;
	godot::Dictionary entities, programs, behaviour, wave_timing;
	int64_t boss_id = 0;
	godot::Array boss_parts;
	godot::Variant boss_eye;
	godot::Ref<DumbBossController> ctl;
	godot::Dictionary species_cache;

	bool load_pack(std::string *r_error) override;
	godot::Variant species_props(const godot::String &name) override;
	godot::Array dynamic_ids() override;
	int64_t spawn_id() override;
	int64_t exit_id() override;
	void on_interact(int64_t id) override;
	void prepare();
	void step(double dt, const godot::Array &players) override;
	void boss_slice(double dt);
	void controller_npc_died(int64_t objid) override;
	godot::Variant spawn_heavy(double at);
	void create_boss(double at);
	void wave_spawn(const godot::String &region, double at);
	godot::Array species_weights(const godot::String &region, const godot::Array &allowed);
	godot::Variant weighted_pick(const godot::Array &names, const godot::Array &weights);
	void controller_event(const godot::Dictionary &event);
	void apply_stage(int64_t stage, bool armor, double at);
	void boss_pose(bool hidden, double at);
	void boss_eye_plan(const godot::Dictionary &decoded, double at);
	void boss_eye_show(const godot::String &frame);
	void boss_eye_hide();
	godot::Array parts(const godot::String &vid);
	void boss_charge(const godot::Dictionary &event, double at);
	void boss_attack(const godot::String &attack, double at, const godot::Variant &slot);
	int64_t boss_hitpoints();
	int64_t boss_max();
	void sync_boss_guard();
	void boss_defeated(double at);
	void on_damage(int64_t id, int64_t dealt) override;
	void on_native_destroy(int64_t id, int64_t reason) override;
};

} // namespace dumbmission
