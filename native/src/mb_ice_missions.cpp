// The Elite Frozen Blight missions' own rules (see mb_ice_missions.h).

#include "mb_ice_missions.h"

#include "mb_lab_hard_mission.h"
#include "mb_lab_missions.h"
#include "mb_sc_missions.h"

#include "world_room_data.h"

#include "../standalone/data/world_data.hpp"

#include <cmath>

using namespace godot;

namespace mbmission {

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline Dictionary dict(const Variant &v) { return Dictionary(v); }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }

Dictionary d1(const char *k, const Variant &v) {
	Dictionary d;
	d[k] = v;
	return d;
}

Variant load(const String &map, const String &file) {
	return bs::data::WorldData::load(map, file);
}

// the Packs' rect(p)
Array rect_of(const Dictionary &p) {
	return mb::quad(double(I(p.get("xmp", 0))) / 256.0, double(I(p.get("ymp", 0))) / 256.0, double(I(p.get("wmp", 0))) / 256.0,
			double(I(p.get("hmp", 0))) / 256.0);
}

} // namespace

// ------------------------------------------------------------------ MissionAdapter

std::unique_ptr<Adapter> Adapter::make(const String &map, int64_t room_seed) {
	if (map == "ice_mid") return std::make_unique<IceMid>(room_seed);
	if (map == "ice_boss") return std::make_unique<IceBoss>(room_seed);
	if (map == "sc_bonesaw") return std::make_unique<ScBonesaw>(room_seed);
	if (map == "sc_patriarch") return std::make_unique<ScPatriarch>(room_seed);
	if (map == "lab_mid") return std::make_unique<LabMid>(room_seed);
	if (map == "lab_hard") return std::make_unique<LabHard>(room_seed);
	return nullptr;
}

int64_t Adapter::reason_code(const String &reason) {
	const String r = reason.to_upper();
	if (r == "INTERNAL") return 1;
	if (r == "HITPOINTS") return 2;
	if (r == "SHIELD") return 3;
	if (r == "DAMAGES") return 4;
	if (r == "BLOCKED") return 5;
	if (r == "LIFETIME") return 6;
	if (r == "CANCEL") return 7;
	return 1;
}

Dictionary Adapter::templ(const String &vid) {
	return WorldRoomData::with_defaults(Dictionary(WorldRoomData::ints(Dictionary(dynamic_templates.get(vid, Dictionary())).duplicate(true))));
}

void Adapter::step(double dt, const Dictionary &players) {
	if (!has_controller()) return;
	c_set_players(players);
	if (phase == "waiting" && !players.is_empty()) {
		c_start();
		phase = "fighting";
	}
	apply_all(c_step(dt));
}

void Adapter::on_damage(int64_t id, int64_t dealt) {
	if (retired.has(id) || !has_controller()) return;
	apply_all(c_add_damage(double(dealt), id));
}

void Adapter::on_native_destroy(int64_t id, int64_t reason) {
	if (!has_controller()) return;
	retired[id] = true;
	apply_all(c_native_destroy(id, reason));
}

void Adapter::on_interact(int64_t id) {
	if (phase == "done" && id == exit_id()) host->leave();
}

void Adapter::apply_all(const Array &events) {
	for (int64_t i = 0; i < events.size(); i++) apply(events[i]);
}

void Adapter::apply(const Dictionary &e) {
	if (apply_extra(e)) return;
	apply_script(e);
}

// MissionAdapter._apply_script
void Adapter::apply_script(const Dictionary &e) {
	const String kind = String(e.get("kind", ""));
	const int64_t oid = I(e.get("id", 0));
	if (kind == "props") {
		host->set_props(oid, e["values"]);
	} else if (kind == "anim") {
		host->anim(oid, I(e["anim"]), roundi(F(e["duration"]) * 1000.0));
	} else if (kind == "sound") {
		host->sound(oid, String(e["name"]));
	} else if (kind == "shake") {
		host->shake(I(e.get("magnitude", 0)), roundi(F(e.get("duration", 0))));
	} else if (kind == "move") {
		const Array pos = e["pos"];
		host->move_to_mp(oid, double(roundi(F(pos[0]) * 256.0)), double(roundi(F(pos[1]) * 256.0)), 50);
	} else if (kind == "create") {
		const Dictionary a = e["actor"];
		Dictionary p = templ(String(a["vid"]));
		const Array pos2 = a["pos"];
		p["xmp"] = roundi(F(pos2[0]) * 256.0);
		p["ymp"] = roundi(F(pos2[1]) * 256.0);
		p["facing"] = I(a.get("facing", 0));
		p["pose"] = I(a.get("pose", 1));
		if (a.get("hp", Variant()).get_type() != Variant::NIL) p["hitpoints"] = I(a["hp"]);
		if (String(a.get("kind", "")) == "fx") {
			p["draw"] = true;
			p["facing"] = int64_t(270);
		}
		created[I(a["id"])] = true;
		host->create(I(a["id"]), p);
	} else if (kind == "remove") {
		const Dictionary a2 = e["actor"];
		const int64_t rid = I(a2["id"]);
		if (retired.has(rid)) return;
		retired[rid] = true;
		host->destroy(rid, reason_code(String(e.get("reason", "INTERNAL"))));
	} else if (kind == "retire_small") {
		retired[oid] = true;
		host->destroy(oid, 1);
	} else if (kind == "victory") {
		phase = "done";
		host->victory();
	}
}

// ------------------------------------------------------------------ IceMid

IceMid::IceMid(int64_t room_seed) {
	map_id = "ice_mid";
	seed_value = room_seed;
}

// objects: the pack's roll (IceMidController.generate, index) and the controller
Variant IceMid::objects(std::string *r_error) {
	const Variant base = load(map_id, "templates");
	const Variant ents = load(map_id, "entities");
	const Variant dyn = load(map_id, "dynamic-templates");
	if (base.get_type() != Variant::DICTIONARY || ents.get_type() != Variant::DICTIONARY || dyn.get_type() != Variant::DICTIONARY) {
		*r_error = "the mid's pack is missing";
		return Variant();
	}
	entities = WorldRoomData::ints(ents);
	controller.instantiate();
	const Variant rolled = controller->generate(base, seed_value);
	if (rolled.get_type() != Variant::ARRAY) {
		*r_error = "the mid's room did not roll";
		return Variant();
	}
	const Dictionary templates = Array(rolled)[0];
	const Dictionary scene = Array(rolled)[1];
	const Array ix = controller->index(templates, scene);
	dynamic_templates = dyn;
	controller->setup(templates, entities, scene, ix[0], ix[1], ix[2], dyn, seed_value, Callable());
	return WorldRoomData::template_rows(templates);
}

bool IceMid::apply_extra(const Dictionary &e) {
	const String kind = String(e.get("kind", ""));
	if (kind == "death_begin") {
		if (!retired.has(39)) {
			host->world_sound(String(dict(entities["sounds"])["death"]));
			host->destroy(39, 1);
			retired[39] = true;
		}
		return true;
	}
	if (kind == "victory") {
		phase = "done";
		Dictionary v;
		v["VID"] = "ice.nextDoor";
		v["INTERACT"] = int64_t(255);
		host->set_props(37, v);
		host->victory();
		return true;
	}
	return false;
}

// ------------------------------------------------------------------ IceBoss

IceBoss::IceBoss(int64_t room_seed) {
	map_id = "ice_boss";
	seed_value = room_seed;
}

// objects: Pack (one of r4's layouts, from the seed) and the controller
Variant IceBoss::objects(std::string *r_error) {
	const Variant ents = load(map_id, "entities"), dyn = load(map_id, "dynamic-templates"), sc = load(map_id, "scene"),
				  layouts_v = load(map_id, "layouts");
	if (ents.get_type() != Variant::DICTIONARY || sc.get_type() != Variant::DICTIONARY || layouts_v.get_type() != Variant::ARRAY) {
		*r_error = "the boss's pack is missing";
		return Variant();
	}
	entities = WorldRoomData::ints(ents);
	dynamic_templates = WorldRoomData::ints(dyn);
	scene = WorldRoomData::ints(sc);
	const Array layouts = layouts_v;
	Ref<RandomNumberGenerator> rng;
	rng.instantiate();
	rng->set_seed(uint64_t(seed_value));
	const Dictionary variant = layouts[rng->randi_range(0, layouts.size() - 1)];
	templates = WorldRoomData::ints(Dictionary(variant["templates"]).duplicate(true));
	scene.merge(Dictionary(WorldRoomData::ints(variant["scene"])), true);
	const Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		const Dictionary p = templates[keys[i]];
		const int64_t t = I(p.get("terraintype", 0));
		if (t == 1) solids.push_back(rect_of(p));
		else if (t == 2) ledges.push_back(rect_of(p));
		if (String(p.get("vid", "")) == "ice.ddebris") spikes[String(keys[i]).to_int()] = rect_of(p);
	}
	surfaces = solids.duplicate();
	surfaces.append_array(ledges);
	controller.instantiate();
	controller->setup(templates, dynamic_templates, entities, scene, solids, ledges, surfaces, spikes, seed_value, Callable());
	return WorldRoomData::template_rows(templates);
}

Array IceBoss::dynamic_ids() {
	Array out;
	for (const char *k : { "gate_id", "cover_id", "portal_id", "small_id", "large_id" }) out.push_back(scene[k]);
	return out;
}

void IceBoss::on_native_destroy(int64_t id, int64_t reason) {
	apply_all(controller->native_destroy(id, reason));
}

bool IceBoss::apply_extra(const Dictionary &e) {
	const String kind = String(e.get("kind", ""));
	const int64_t oid = I(e.get("id", 0));
	if (kind == "remove") {
		const Dictionary a = e["actor"];
		if (String(a.get("kind", "")) == "npc" && String(e.get("reason", "")) == "HITPOINTS") {
			const Array pos = a["pos"], size = a["size"];
			host->drop_supply(map_id, Vector2(real_t(F(pos[0]) + F(size[0]) / 2.0), real_t(F(pos[1]) + F(size[1]))));
		}
		return false;
	}
	if (kind == "death_begin") {
		if (!retired.has(oid)) {
			host->world_sound(String(dict(entities["sounds"])["boss_death"]));
			host->destroy(oid, 1);
			retired[oid] = true;
		}
		return true;
	}
	if (kind == "ceiling_safe") {
		const Array ids = spikes.keys();
		for (int64_t i = 0; i < ids.size(); i++) host->set_props(I(ids[i]), d1("DAMAGE", int64_t(0)));
		return true;
	}
	if (kind == "victory") {
		phase = "done";
		for (const char *k : { "large_id", "cover_id", "gate_id" }) {
			const int64_t id = I(scene[k]);
			if (!retired.has(id)) {
				host->destroy(id, 1);
				retired[id] = true;
			}
		}
		host->set_props(I(scene["portal_id"]), d1("INTERACT", int64_t(255)));
		host->victory();
		return true;
	}
	return false;
}

} // namespace mbmission
