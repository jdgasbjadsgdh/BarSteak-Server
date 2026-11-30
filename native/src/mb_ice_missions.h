#pragma once

// The Elite Frozen Blight missions' own rules for the standalone server (lane
// MB, round 5): IceMidMission (ice_mid.gd: the Crossbeast's room, rolled
// from the seed) and IceBossMission (ice_boss.gd: the beasts' room, one of
// r4's layouts), on mbmission::Adapter, MissionAdapter (mission_adapter.gd:
// step, on_damage, on_native_destroy, on_interact, apply and its generic
// _apply_script), statement for statement. The controllers are MB1's and
// MB4's (IceMidController, IceBossController); every effect goes through a
// cavemission::Host (the RunObjects StoreHost in the standalone server).
// Godot keeps the scripts (the reference); GodotRunRoom hosts these, held to
// Godot's room frame by frame (tools/godot_run_room_check.py).

#include "mb_cave_mission.h"
#include "mb_ice_boss.h"
#include "mb_ice_mid.h"

#include <memory>
#include <string>

namespace mbmission {

class Adapter {
public:
	virtual ~Adapter() {}
	cavemission::Host *host = nullptr;
	godot::String map_id;
	int64_t seed_value = 0;
	godot::String phase = "waiting";
	godot::Dictionary created, retired, dynamic_templates;
	// the player whose hit is being reported (Net.hitter_peer: here its
	// objid); -1: none
	int64_t hitter = -1;

	// objects(world): the pack and the controller; the template rows (null:
	// the pack is missing)
	virtual godot::Variant objects(std::string *r_error) = 0;
	virtual int64_t spawn_id() { return -1; }
	virtual godot::Array dynamic_ids() { return godot::Array(); }
	virtual int64_t exit_id() { return -1; }
	// chest_feet(): where the won room's chest drops (client px; null: where
	// the boss fell, WorldHost._victory_chest)
	virtual godot::Variant chest_feet() { return godot::Variant(); }
	// the players' "name" wanted with their centres (ScPatriarchMission.step)
	virtual bool wants_names() const { return false; }
	// the players' hurt boxes wanted ("box": PlayerHurt.box, LabMidMission
	// _refresh_players)
	virtual bool wants_boxes() const { return false; }
	// the controller's calls
	virtual bool has_controller() const = 0;
	virtual void c_set_players(const godot::Dictionary &players) = 0;
	virtual void c_start() = 0;
	virtual godot::Array c_step(double dt) = 0;
	virtual godot::Array c_add_damage(double value, int64_t id) = 0;
	virtual godot::Array c_native_destroy(int64_t id, int64_t reason) = 0;

	// MissionAdapter: players {key: {"center", "alive"}} as
	// WorldHost.players_for_controller gives them
	virtual void step(double dt, const godot::Dictionary &players);
	virtual void on_damage(int64_t id, int64_t dealt);
	virtual void on_native_destroy(int64_t id, int64_t reason);
	virtual void on_interact(int64_t id);
	virtual bool apply_extra(const godot::Dictionary &) { return false; }
	void apply_all(const godot::Array &events);
	void apply(const godot::Dictionary &e);
	void apply_script(const godot::Dictionary &e);
	godot::Dictionary templ(const godot::String &vid);
	static int64_t reason_code(const godot::String &reason);
	// the mission of `map` (null: none)
	static std::unique_ptr<Adapter> make(const godot::String &map, int64_t room_seed);
};

class IceMid : public Adapter {
public:
	explicit IceMid(int64_t room_seed);
	godot::Ref<IceMidController> controller;
	godot::Dictionary entities;
	godot::Variant objects(std::string *r_error) override;
	int64_t exit_id() override { return 37; }
	bool has_controller() const override { return controller.is_valid(); }
	void c_set_players(const godot::Dictionary &players) override { controller->set_players(players); }
	void c_start() override { controller->start(); }
	godot::Array c_step(double dt) override { return controller->step(dt); }
	godot::Array c_add_damage(double value, int64_t id) override { return controller->add_damage(value, id, 0); }
	godot::Array c_native_destroy(int64_t id, int64_t reason) override { return controller->native_destroy(id, reason); }
	bool apply_extra(const godot::Dictionary &e) override;
};

class IceBoss : public Adapter {
public:
	explicit IceBoss(int64_t room_seed);
	godot::Ref<IceBossController> controller;
	godot::Dictionary templates, entities, scene, spikes;
	godot::Array solids, ledges, surfaces;
	godot::Variant objects(std::string *r_error) override;
	godot::Array dynamic_ids() override;
	int64_t exit_id() override { return int64_t(scene["portal_id"]); }
	bool has_controller() const override { return controller.is_valid(); }
	void c_set_players(const godot::Dictionary &players) override { controller->set_players(players); }
	void c_start() override { controller->start(); }
	godot::Array c_step(double dt) override { return controller->step(dt); }
	godot::Array c_add_damage(double value, int64_t id) override { return controller->add_damage(value, id, 0); }
	godot::Array c_native_destroy(int64_t id, int64_t reason) override { return controller->native_destroy(id, reason); }
	void on_native_destroy(int64_t id, int64_t reason) override;
	bool apply_extra(const godot::Dictionary &e) override;
};

} // namespace mbmission
