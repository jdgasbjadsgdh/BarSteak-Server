// The Star Cathedral's guardians fought on their own (see mb_sc_missions.h).

#include "mb_sc_missions.h"

#include "world_room_data.h"

#include "../standalone/data/world_data.hpp"

#include <algorithm>
#include <cmath>

using namespace godot;

namespace mbmission {

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }

Variant load(const String &map, const String &file) {
	return bs::data::WorldData::load(map, file);
}

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> items) {
	Dictionary d;
	for (const auto &it : items) d[it.first] = it.second;
	return d;
}

// objects(): the pack (scene, entities as loaded, templates, dynamic
// templates) and the walls the controllers see (sc.wall solids)
bool load_pack(const String &map, Dictionary &scene, Dictionary &entities, Dictionary &templates, Dictionary &dynamic_templates,
		Array &solids, std::string *r_error) {
	const Variant sc = load(map, "scene"), ents = load(map, "entities"), tpl = load(map, "templates"), dyn = load(map, "dynamic-templates");
	if (sc.get_type() != Variant::DICTIONARY || ents.get_type() != Variant::DICTIONARY || tpl.get_type() != Variant::DICTIONARY ||
			dyn.get_type() != Variant::DICTIONARY) {
		*r_error = "the mission's pack is missing";
		return false;
	}
	scene = WorldRoomData::ints(sc);
	entities = ents;
	templates = WorldRoomData::ints(tpl);
	dynamic_templates = WorldRoomData::ints(dyn);
	const Array values = templates.values();
	for (int64_t i = 0; i < values.size(); i++) {
		const Dictionary p = values[i];
		if (I(p.get("terraintype", 0)) == 1 && String(p.get("vid", "")) == "sc.wall") {
			Array r;
			r.push_back(F(p.get("xmp", 0)) / 256.0);
			r.push_back(F(p.get("ymp", 0)) / 256.0);
			r.push_back(F(p.get("wmp", 0)) / 256.0);
			r.push_back(F(p.get("hmp", 0)) / 256.0);
			solids.push_back(r);
		}
	}
	return true;
}

// a MOVE to (x, y) client px over dt ms
Dictionary move_props(double x, double y, int64_t dt) {
	return kv({ { "MOVE", kv({ { "to", kv({ { "xmp", roundi(x * 256.0) }, { "ymp", roundi(y * 256.0) }, { "dt", dt } }) } }) } });
}

} // namespace

// ------------------------------------------------------------------ ScBonesaw

ScBonesaw::ScBonesaw(int64_t room_seed) {
	map_id = "sc_bonesaw";
	seed_value = room_seed;
}

Variant ScBonesaw::objects(std::string *r_error) {
	if (!load_pack(map_id, scene, entities, templates, dynamic_templates, solids, r_error)) return Variant();
	ctl.instantiate();
	ctl->setup(scene, entities, templates, solids, seed_value, Callable());
	return WorldRoomData::template_rows(templates);
}

Array ScBonesaw::dynamic_ids() {
	Array out = Array(scene["boss_ids"]).duplicate();
	out.append_array(scene["turret_ids"]);
	out.push_back(I(scene["exit_id"]));
	out.push_back(I(scene["entry_id"]));
	return out;
}

void ScBonesaw::on_interact(int64_t id) {
	if (phase == "done" && (id == I(scene["exit_id"]) || id == I(scene["entry_id"]))) host->leave();
}

void ScBonesaw::step(double dt, const Dictionary &players) {
	ctl->set_players(players);
	if (!bootstrapped && !players.is_empty()) {
		bootstrapped = true;
		ctl->start();
		phase = "fighting";
		const Array ids = ctl->bosses.keys();
		for (int64_t i = 0; i < ids.size(); i++) publish_boss_hp(I(ids[i]));
	}
	apply_all(ctl->step(dt));
}

bool ScBonesaw::apply_extra(const Dictionary &e) {
	const String kind = String(e["kind"]);
	const int64_t oid = I(e.get("id", 0));
	if (kind == "props") {
		host->set_props(oid, e["values"]);
	} else if (kind == "anim") {
		host->anim(oid, I(e["anim"]), roundi(F(e["duration"]) * 1000.0));
	} else if (kind == "sound") {
		host->sound(oid, String(e["name"]));
	} else if (kind == "body_move") {
		host->set_props(oid, move_props(F(e["x"]), F(e["y"]), roundi(F(e["duration"]) * 1000.0)));
	} else if (kind == "move") {
		const Array pos = e["pos"];
		host->move_to_mp(oid, double(roundi(F(pos[0]) * 256.0)), double(roundi(F(pos[1]) * 256.0)), 50);
	} else if (kind == "create") {
		const Dictionary a = e["actor"];
		const String vid = String(a["vid"]);
		Dictionary p = !vid.is_empty() ? templ(vid) : WorldRoomData::with_defaults(Dictionary());
		p.merge(Dictionary(WorldRoomData::ints(a.get("properties", Dictionary()))), true);
		const Array pos = a["pos"];
		p["xmp"] = roundi(F(pos[0]) * 256.0);
		p["ymp"] = roundi(F(pos[1]) * 256.0);
		for (const char *key : { "facing", "pose" })
			if (a.has(key)) p[key] = a[key];
		if (a.get("attach", Variant()).get_type() != Variant::NIL) {
			const Array rel = a["relative"];
			p["move"] = kv({ { "relativeto", kv({ { "objid", I(a["attach"]) } }) },
					{ "to", kv({ { "xmp", roundi((32.0 + F(rel[0]) - F(p.get("wmp", 0)) / 512.0) * 256.0) },
									{ "ymp", roundi((32.0 + F(rel[1]) - F(p.get("hmp", 0)) / 512.0) * 256.0) } }) } });
		}
		created[I(a["id"])] = true;
		host->create(I(a["id"]), p);
	} else if (kind == "remove" || kind == "retire_turret") {
		if (retired.has(oid)) return true;
		retired[oid] = true;
		host->destroy(oid, reason_code(String(e.get("reason", "INTERNAL"))));
	} else if (kind == "boss_dying") {
		const Dictionary b = ctl->bosses[oid];
		Dictionary v = move_props(F(b["x"]), F(b["y"]), 1);
		v["INVULNERABLE"] = true;
		v["DAMAGE"] = int64_t(0);
		host->set_props(oid, v);
	} else if (kind == "boss_dead") {
		host->set_props(oid, kv({ { "VID", "sc.wplatformdest" }, { "OWNERTYPE", int64_t(0) }, { "TERRAINTYPE", int64_t(0) },
									 { "DAMAGE", int64_t(0) }, { "HITPOINTS", int64_t(-1) } }));
	} else if (kind == "victory") {
		phase = "done";
		host->set_props(I(scene["exit_id"]), kv({ { "VID", "sc.coredoor" }, { "INTERACT", int64_t(255) } }));
		host->set_props(I(scene["entry_id"]), kv({ { "VID", "sc.door" }, { "INTERACT", int64_t(255) } }));
		host->victory();
	}
	return true;
}

void ScBonesaw::on_damage(int64_t id, int64_t dealt) {
	apply_all(ctl->add_damage(double(dealt), id));
	publish_boss_hp(id);
}

// _publish_boss_hp: a platform's HITPOINTS, its damage still required, at
// least 1 (USER-REPORTED 2026-11-09: "some bosses have wayyyy to much health")
void ScBonesaw::publish_boss_hp(int64_t oid) {
	const Variant bv = ctl->bosses.get(oid, Variant());
	if (bv.get_type() == Variant::NIL) return;
	const Dictionary b = bv;
	if (bool(b["dead"]) || String(b["action"]) == "dying") return;
	const double required = F(Dictionary(ctl->e["boss"])["required_damage"]);
	host->set_props(oid, kv({ { "HITPOINTS", std::max<int64_t>(1, int64_t(std::ceil(required - F(b["damage"])))) } }));
}

void ScBonesaw::on_native_destroy(int64_t id, int64_t reason) {
	apply_all(ctl->native_destroy(id, reason));
}

// ------------------------------------------------------------------ ScPatriarch

ScPatriarch::ScPatriarch(int64_t room_seed) {
	map_id = "sc_patriarch";
	seed_value = room_seed;
}

Variant ScPatriarch::objects(std::string *r_error) {
	if (!load_pack(map_id, scene, entities, templates, dynamic_templates, solids, r_error)) return Variant();
	ctl.instantiate();
	ctl->setup(entities, solids, seed_value, Callable());
	return WorldRoomData::template_rows(templates);
}

Array ScPatriarch::dynamic_ids() {
	Array out;
	out.push_back(BOSS);
	out.push_back(I(scene["platform_id"]));
	out.push_back(I(scene["entry_id"]));
	out.push_back(I(scene["exit_id"]));
	out.append_array(scene["turret_ids"]);
	return out;
}

void ScPatriarch::on_interact(int64_t id) {
	if (phase == "done" && (id == I(scene["exit_id"]) || id == I(scene["entry_id"]))) host->leave();
}

// step: the players with their names (Net.local_name, or a RemotePlayer's
// display_name: here the row's "name")
void ScPatriarch::step(double dt, const Dictionary &players) {
	Dictionary plist;
	const Array keys = players.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		const Dictionary pl = players[keys[i]];
		plist[keys[i]] = kv({ { "center", pl["center"] }, { "alive", true }, { "name", String(pl.get("name", "Player")) } });
	}
	ctl->set_players(plist);
	if (!bootstrapped && !plist.is_empty()) {
		bootstrapped = true;
		ctl->start();
		phase = "fighting";
	}
	apply_all(ctl->step(dt));
}

bool ScPatriarch::apply_extra(const Dictionary &e) {
	const String kind = String(e["kind"]);
	const int64_t oid = I(e.get("id", 0));
	if (kind == "props") {
		host->set_props(oid, e["values"]);
	} else if (kind == "anim") {
		host->anim(oid, I(e["anim"]), roundi(F(e["duration"]) * 1000.0));
	} else if (kind == "sound") {
		host->sound(oid, String(e["name"]));
	} else if (kind == "world_sound") {
		host->world_sound(String(e["name"]));
	} else if (kind == "body_move" || kind == "actor_lerp") {
		const int64_t target = kind == "body_move" ? BOSS : oid;
		const Array pos = e["pos"];
		host->set_props(target, move_props(F(pos[0]), F(pos[1]), std::max<int64_t>(1, roundi(F(e["duration"]) * 1000.0))));
	} else if (kind == "move") {
		const Array pos = e["pos"];
		host->move_to_mp(oid, double(roundi(F(pos[0]) * 256.0)), double(roundi(F(pos[1]) * 256.0)), 50);
	} else if (kind == "create") {
		const Dictionary a = e["actor"];
		Dictionary p = templ(String(a["vid"]));
		p.merge(Dictionary(WorldRoomData::ints(a.get("properties", Dictionary()))), true);
		const Array pos = a["pos"];
		p["xmp"] = roundi(F(pos[0]) * 256.0);
		p["ymp"] = roundi(F(pos[1]) * 256.0);
		const String akind = String(a["kind"]);
		if (akind == "bomb" || akind == "snake" || akind == "spirit") {
			const Array vel = a["vel"];
			p["move"] = kv({ { "vel", kv({ { "xvel", roundi(F(vel[0]) * 65536.0 / 1000.0) }, { "yvel", roundi(F(vel[1]) * 65536.0 / 1000.0) } }) } });
		}
		p.erase("lifetime");
		created[I(a["id"])] = true;
		host->create(I(a["id"]), p);
	} else if (kind == "rock_launch") {
		const Array v = e["velocity"];
		// Vector2(v[0], v[1]).length(): real_t, as Godot's
		double n = double(Vector2(real_t(F(v[0])), real_t(F(v[1]))).length());
		if (n == 0.0) n = 1.0;
		const double acc = F(Dictionary(entities["rocks"])["acceleration_px_s2"]);
		const int64_t ax = roundi(F(v[0]) / n * acc * 65536.0 / 1e6);
		const int64_t ay = roundi(F(v[1]) / n * acc * 65536.0 / 1e6);
		const int64_t cx = roundi(std::fabs(F(v[0])) * 65536.0 / 1000.0);
		const int64_t cy = roundi(std::fabs(F(v[1])) * 65536.0 / 1000.0);
		host->set_props(oid, kv({ { "MOVE", kv({ { "vel", kv({ { "xvel", int64_t(0) }, { "yvel", int64_t(0) }, { "xaccel", ax }, { "yaccel", ay },
															  { "minxvel", -cx }, { "maxxvel", cx }, { "minyvel", -cy }, { "maxyvel", cy } }) } }) } }));
	} else if (kind == "remove") {
		if (retired.has(oid)) return true;
		retired[oid] = true;
		host->destroy(oid, reason_code(String(e.get("reason", "INTERNAL"))));
	} else if (kind == "selected") {
		host->say_npc("Patriarch", String(e["name"]) + String(", face me!"));
		platform_for(e["player"]);
	} else if (kind == "selection_reset") {
		platform_for(Variant());
	} else if (kind == "victory") {
		phase = "done";
		host->set_props(I(scene["exit_id"]), kv({ { "VID", "sc.coredoor" }, { "INTERACT", int64_t(255) } }));
		host->set_props(I(scene["entry_id"]), kv({ { "VID", "sc.door" }, { "INTERACT", int64_t(255) } }));
		host->victory();
	}
	return true;
}

// _platform_for: the duellist's trapdoor open (the player's key; the
// session maps it to the client, as _peer_of maps the node to its peer)
void ScPatriarch::platform_for(const Variant &key) {
	Array players;
	if (key.get_type() != Variant::NIL) players.push_back(key);
	host->pass_for(I(scene["platform_id"]), players);
}

void ScPatriarch::on_damage(int64_t id, int64_t dealt) {
	apply_all(ctl->add_damage(double(dealt), id));
}

void ScPatriarch::on_native_destroy(int64_t id, int64_t reason) {
	apply_all(ctl->native_destroy(id, reason));
}

} // namespace mbmission
