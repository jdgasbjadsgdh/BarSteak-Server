#pragma once

// The Fungus Cave boss fight's own rules for the standalone server (lane MB,
// round 5): CaveBossMission (game/scripts/missions/cave_boss.gd: the pack,
// the claws' rounds, arms and flinches, the body's rises and scales, the
// hives, insects, rollers and acid, the death and the way out) with
// MissionAdapter's generic event applier (mission_adapter.gd apply /
// _apply_script), statement for statement, on MB5's CaveBossController and
// its CaveBossKernel flies. Engine-free: every effect goes through
// cavemission::Host. It plays the standalone mission (cave_boss) and the
// Elite and normal Fungus Cave runs' boss rooms (FullRun nests it there:
// efc_run@boss reads cave_boss, fc_run@boss reads fc_boss).
//
// Godot keeps the script (the reference); the standalone server's
// GodotRunRoom hosts this on a RunObjects store (StoreHost), held to Godot's
// room frame by frame (tools/godot_run_room_check.py).

#include "mb_cave_boss.h"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <string>

namespace cavemission {

class Host {
public:
	virtual ~Host() {}
	virtual void create(int64_t oid, const godot::Dictionary &props) = 0;
	virtual void set_props(int64_t oid, const godot::Dictionary &values) = 0;
	virtual void move_to_mp(int64_t oid, double x, double y, int64_t dt_ms) = 0;
	virtual void anim(int64_t oid, int64_t anim_id, int64_t time_ms) = 0;
	virtual void sound(int64_t oid, const godot::String &name) = 0;
	// WorldHost.world_sound: a sound for the whole room
	virtual void world_sound(const godot::String &name) = 0;
	virtual void shake(int64_t magnitude, int64_t duration_ms) = 0;
	virtual void destroy(int64_t oid, int64_t reason) = 0;
	virtual void drop_supply(const godot::String &map, const godot::Vector2 &feet_cpx) = 0;
	virtual void victory() = 0;
	virtual void leave() = 0;
	// MissionAdapter.say_npc (Net.npc_say, retail_game _mission_speech)
	virtual void say_npc(const godot::String &speaker, const godot::String &text) {}
	// WorldObject.pass_for on `oid` (retail_game _personal_pass: the listed
	// players alone get TERRAINTYPE 0 on it); `players`: the players' keys
	virtual void pass_for(int64_t oid, const godot::Array &players) {}
	// WorldHost.get_object(oid).props (null: no such object)
	virtual godot::Variant object_props(int64_t oid) { return godot::Variant(); }
};

// a Host over a RunObjects store; `effects` (["sound", id, name],
// ["world_sound", name], ["shake", magnitude, duration]) and `notes` ({"kind": "victory"} once,
// with "chest_feet" (Vector2, client px) where the adapter names its chest's
// spot, {"kind": "leave"}, {"kind": "drop_supply", "map", "feet"}, {"kind":
// "say", "speaker", "text"}, {"kind": "pass_for", "id", "players"})
class StoreHost : public Host {
public:
	godot::Dictionary store;
	godot::Array effects, notes;
	godot::Variant chest_feet;
	bool won = false;
	void create(int64_t oid, const godot::Dictionary &props) override;
	void set_props(int64_t oid, const godot::Dictionary &values) override;
	void move_to_mp(int64_t oid, double x, double y, int64_t dt_ms) override;
	void anim(int64_t oid, int64_t anim_id, int64_t time_ms) override;
	void sound(int64_t oid, const godot::String &name) override;
	void world_sound(const godot::String &name) override;
	void shake(int64_t magnitude, int64_t duration_ms) override;
	void destroy(int64_t oid, int64_t reason) override;
	void drop_supply(const godot::String &map, const godot::Vector2 &feet_cpx) override;
	void victory() override;
	void leave() override;
	void say_npc(const godot::String &speaker, const godot::String &text) override;
	void pass_for(int64_t oid, const godot::Array &players) override;
	godot::Variant object_props(int64_t oid) override;
};

class Boss {
public:
	// CaveBossMission._init(room_seed, data, drops)
	Boss(int64_t room_seed, const godot::String &data = "cave_boss", const godot::String &drops = "cave_boss");
	Boss(const Boss &) = delete;
	Boss &operator=(const Boss &) = delete;

	Host *host = nullptr;
	godot::String data_map, drop_map, map_id;
	int64_t seed_value = 0;
	godot::String phase = "waiting";
	godot::Dictionary created, retired, dynamic_templates;
	godot::Dictionary scene, entities, templates;
	godot::Array solids, ledges, surfaces;
	godot::Dictionary scales, scale_hits;
	godot::Array body_parts;
	godot::Ref<godot::RandomNumberGenerator> scale_rng;
	int64_t body_damage = 0;
	bool bootstrapped = false;
	double clock = 0.0;
	godot::Dictionary flinch, hide_at, behind;
	godot::Ref<CaveBossController> controller;

	// objects(world): the pack and the controller; the template rows (null:
	// the pack is missing)
	godot::Variant objects(std::string *r_error);
	int64_t spawn_id();
	godot::Array dynamic_ids();
	int64_t exit_id();
	void on_trigger(int64_t id);
	godot::Dictionary props(const godot::String &vid);
	// step(host, dt, players): players {key: {"center": [x, y], "alive": true}}
	// as WorldHost.players_for_controller gives them
	void step(double dt, const godot::Dictionary &players);
	void on_damage(int64_t id, int64_t dealt);
	void on_native_destroy(int64_t id, int64_t reason);

	godot::Dictionary roller_motion(const godot::Dictionary &row);
	void create(int64_t oid, const godot::Dictionary &p);
	void destroy(int64_t oid, const godot::String &reason = "INTERNAL");
	void mouth_round(const godot::Dictionary &m, bool initial);
	void body_vulnerability(bool active);
	godot::Array parts(const godot::Dictionary &m);
	// MissionAdapter.apply: apply_extra, else _apply_script
	void apply_all(const godot::Array &events);
	void apply(const godot::Dictionary &e);
	bool apply_extra(const godot::Dictionary &e);
	void apply_script(const godot::Dictionary &e);
	// MissionAdapter.template
	godot::Dictionary templ(const godot::String &vid);
	static int64_t reason_code(const godot::String &reason);
};

} // namespace cavemission
