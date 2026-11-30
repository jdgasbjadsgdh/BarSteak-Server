#pragma once

// The Star Cathedral's guardians fought on their own, for the standalone
// server (lane MB, round 5): ScBonesawMission (sc_bonesaw.gd) and
// ScPatriarchMission (sc_patriarch.gd), their session halves (objects, step,
// _action, on_damage, on_native_destroy, on_interact), statement for
// statement, on mbmission::Adapter and MB2's / MB3's controllers
// (ScBonesawController, ScPatriarchController). Every effect goes through a
// cavemission::Host (the RunObjects StoreHost in the standalone server):
// the Patriarch's "face me!" is a say_npc and its per-viewer trapdoor a
// pass_for (retail_game _personal_pass: the session sends the listed players
// their own TERRAINTYPE 0). Godot keeps the scripts (the reference);
// GodotRunRoom hosts these, held to Godot's room frame by frame
// (tools/godot_run_room_check.py).

#include "mb_ice_missions.h"
#include "mb_sc_bonesaw.h"
#include "mb_sc_patriarch.h"

namespace mbmission {

class ScBonesaw : public Adapter {
public:
	explicit ScBonesaw(int64_t room_seed);
	godot::Ref<ScBonesawController> ctl;
	godot::Dictionary scene, entities, templates;
	godot::Array solids;
	bool bootstrapped = false;
	godot::Variant objects(std::string *r_error) override;
	int64_t spawn_id() override { return int64_t(scene["spawn_id"]); }
	godot::Array dynamic_ids() override;
	int64_t exit_id() override { return int64_t(scene["exit_id"]); }
	bool has_controller() const override { return ctl.is_valid(); }
	void c_set_players(const godot::Dictionary &players) override { ctl->set_players(players); }
	void c_start() override { ctl->start(); }
	godot::Array c_step(double dt) override { return ctl->step(dt); }
	godot::Array c_add_damage(double value, int64_t id) override { return ctl->add_damage(value, id); }
	godot::Array c_native_destroy(int64_t id, int64_t reason) override { return ctl->native_destroy(id, reason); }
	void step(double dt, const godot::Dictionary &players) override;
	void on_damage(int64_t id, int64_t dealt) override;
	void on_native_destroy(int64_t id, int64_t reason) override;
	void on_interact(int64_t id) override;
	// _action: every kind (the script has no generic fallback)
	bool apply_extra(const godot::Dictionary &e) override;
	void publish_boss_hp(int64_t oid);
};

class ScPatriarch : public Adapter {
public:
	static constexpr int64_t BOSS = 4;
	explicit ScPatriarch(int64_t room_seed);
	godot::Ref<ScPatriarchController> ctl;
	godot::Dictionary scene, entities, templates;
	godot::Array solids;
	bool bootstrapped = false;
	godot::Variant objects(std::string *r_error) override;
	int64_t spawn_id() override { return int64_t(scene["spawn_id"]); }
	godot::Array dynamic_ids() override;
	int64_t exit_id() override { return int64_t(scene["exit_id"]); }
	godot::Variant chest_feet() override { return godot::Vector2(256.0, 360.0); }
	bool wants_names() const override { return true; }
	bool has_controller() const override { return ctl.is_valid(); }
	void c_set_players(const godot::Dictionary &players) override { ctl->set_players(players); }
	void c_start() override { ctl->start(); }
	godot::Array c_step(double dt) override { return ctl->step(dt); }
	godot::Array c_add_damage(double value, int64_t id) override { return ctl->add_damage(value, id); }
	godot::Array c_native_destroy(int64_t id, int64_t reason) override { return ctl->native_destroy(id, reason); }
	// players {key: {"center", "alive", "name"}}
	void step(double dt, const godot::Dictionary &players) override;
	void on_damage(int64_t id, int64_t dealt) override;
	void on_native_destroy(int64_t id, int64_t reason) override;
	void on_interact(int64_t id) override;
	bool apply_extra(const godot::Dictionary &e) override;
	void platform_for(const godot::Variant &key);
};

} // namespace mbmission
