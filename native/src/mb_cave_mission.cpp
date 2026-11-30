// The Fungus Cave boss fight's own rules (see mb_cave_mission.h). Each
// method is cave_boss.gd's (or mission_adapter.gd's) of the same name.

#include "mb_cave_mission.h"

#include "run_objects.h"
#include "world_room_data.h"

#include "../standalone/data/world_data.hpp"

#include <cmath>

using namespace godot;

namespace cavemission {

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool truthy(const Variant &v) { return v.booleanize(); }
inline Dictionary dict(const Variant &v) { return Dictionary(v); }
inline Variant at(const Variant &a, int64_t i) { return Array(a)[i]; }
inline void put(Dictionary d, const Variant &k, const Variant &v) { d[k] = v; }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }
// CaveBossMission._mp: client px to mPixels
inline int64_t mp(double v) { return roundi(v * 256.0); }

Dictionary d1(const char *k, const Variant &v) {
	Dictionary d;
	d[k] = v;
	return d;
}

bool in(const Variant &v, std::initializer_list<const char *> list) {
	if (v.get_type() != Variant::STRING) return false;
	const String s = v;
	for (const char *e : list) {
		if (s == e) return true;
	}
	return false;
}

Variant load(const String &map, const String &file) {
	return bs::data::WorldData::load(map, file);
}

// CaveBossMission._rect
Array rect_of(const Dictionary &p) {
	return mb::quad(double(I(p.get("xmp", 0))) / 256.0, double(I(p.get("ymp", 0))) / 256.0, double(I(p.get("wmp", 0))) / 256.0,
			double(I(p.get("hmp", 0))) / 256.0);
}

// CaveBossMission._shuffle
void shuffle(const Ref<RandomNumberGenerator> &rng, Array list) {
	for (int64_t i = list.size() - 1; i > 0; i--) {
		const int64_t j = rng->randi_range(0, i);
		const Variant t = list[i];
		list[i] = list[j];
		list[j] = t;
	}
}

} // namespace

// ------------------------------------------------------------------ host

void StoreHost::create(int64_t oid, const Dictionary &props) {
	RunObjects::create(store, oid, props);
}

void StoreHost::set_props(int64_t oid, const Dictionary &values) {
	RunObjects::set_props(store, oid, values);
}

void StoreHost::move_to_mp(int64_t oid, double x, double y, int64_t dt_ms) {
	RunObjects::move_to_mp(store, oid, x, y, dt_ms);
}

void StoreHost::anim(int64_t oid, int64_t anim_id, int64_t time_ms) {
	if (!Dictionary(store.get("objects", Dictionary())).has(oid)) return;
	Dictionary clip;
	clip["animid"] = anim_id;
	clip["time"] = time_ms > 1 ? time_ms : int64_t(1);
	clip["pos"] = int64_t(0);
	clip["loop"] = false;
	RunObjects::set_props(store, oid, d1("animprops", clip));
}

void StoreHost::sound(int64_t oid, const String &name) {
	Array e;
	e.push_back("sound");
	e.push_back(oid);
	e.push_back(name);
	effects.push_back(e);
}

void StoreHost::world_sound(const String &name) {
	Array e;
	e.push_back("world_sound");
	e.push_back(name);
	effects.push_back(e);
}

void StoreHost::shake(int64_t magnitude, int64_t duration_ms) {
	Array e;
	e.push_back("shake");
	e.push_back(magnitude);
	e.push_back(duration_ms);
	effects.push_back(e);
}

void StoreHost::destroy(int64_t oid, int64_t reason) {
	RunObjects::destroy(store, oid, reason);
}

void StoreHost::drop_supply(const String &map, const Vector2 &feet_cpx) {
	Dictionary note;
	note["kind"] = "drop_supply";
	note["map"] = map;
	note["feet"] = feet_cpx;
	notes.push_back(note);
}

void StoreHost::victory() {
	if (won) return;
	won = true;
	Dictionary n = d1("kind", "victory");
	if (chest_feet.get_type() != Variant::NIL) n["chest_feet"] = chest_feet;
	notes.push_back(n);
}

void StoreHost::leave() {
	notes.push_back(d1("kind", "leave"));
}

void StoreHost::say_npc(const String &speaker, const String &text) {
	Dictionary n = d1("kind", "say");
	n["speaker"] = speaker;
	n["text"] = text;
	notes.push_back(n);
}

Variant StoreHost::object_props(int64_t oid) {
	const Dictionary objects = store.get("objects", Dictionary());
	return objects.get(oid, Variant());
}

// WorldObject.pass_for reaches retail_game only for an object the room has
// (ScPatriarchMission._platform_for: get_object, else nothing)
void StoreHost::pass_for(int64_t oid, const Array &players) {
	if (!Dictionary(store.get("objects", Dictionary())).has(oid)) return;
	Dictionary n = d1("kind", "pass_for");
	n["id"] = oid;
	n["players"] = players.duplicate();
	notes.push_back(n);
}

// ------------------------------------------------------------------ Boss

Boss::Boss(int64_t room_seed, const String &data, const String &drops) :
		data_map(data), drop_map(drops), map_id(data), seed_value(room_seed) {
	scale_rng.instantiate();
	scale_rng->set_seed(uint64_t(room_seed ^ 0xCA7E));
}

int64_t Boss::reason_code(const String &reason) {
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

Dictionary Boss::templ(const String &vid) {
	return WorldRoomData::with_defaults(Dictionary(WorldRoomData::ints(Dictionary(dynamic_templates.get(vid, Dictionary())).duplicate(true))));
}

Dictionary Boss::props(const String &vid) {
	return templ(vid);
}

// CaveBossPack: the fixed room, its walls and ledges as physics, the scales
// and the parts that ride on the boss
Variant Boss::objects(std::string *r_error) {
	const Variant s = load(data_map, "scene"), e = load(data_map, "entities"), t = load(data_map, "templates"),
				  dt = load(data_map, "dynamic-templates");
	if (s.get_type() != Variant::DICTIONARY || e.get_type() != Variant::DICTIONARY || t.get_type() != Variant::DICTIONARY) {
		*r_error = "the boss's pack is missing";
		return Variant();
	}
	scene = WorldRoomData::ints(s);
	entities = e;
	templates = WorldRoomData::ints(t);
	dynamic_templates = WorldRoomData::ints(dt);
	Dictionary exterior;
	const Array outside = scene.get("exterior_ids", Array());
	for (int64_t i = 0; i < outside.size(); i++) exterior[I(outside[i])] = true;
	const int64_t boss = I(scene["boss_id"]);
	Array ids;
	const Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) ids.push_back(String(keys[i]).to_int());
	ids.sort();
	for (int64_t n = 0; n < ids.size(); n++) {
		const int64_t i = I(ids[n]);
		const Dictionary p = templates[String::num_int64(i)];
		const String vid = p.get("vid", "");
		if (vid == "cave.wall" || exterior.has(i)) solids.push_back(rect_of(p));
		else if (vid == "cave.ledge") ledges.push_back(rect_of(p));
		if (vid.begins_with("cave.scale")) {
			scales[i] = p;
			scale_hits[i] = int64_t(0);
		}
		const Dictionary move = p.get("move", Variant()).get_type() == Variant::DICTIONARY ? Dictionary(p["move"]) : Dictionary();
		if (I(dict(move.get("relativeto", Dictionary())).get("objid", -1)) == boss) body_parts.push_back(i);
	}
	surfaces = solids.duplicate();
	surfaces.append_array(ledges);
	controller.instantiate();
	// (the players function: our snapshots are never of a shape it is for)
	controller->setup(scene, entities, dynamic_templates, solids, ledges, surfaces, seed_value, Callable());
	return WorldRoomData::template_rows(templates);
}

int64_t Boss::spawn_id() {
	return I(scene["spawn_id"]);
}

Array Boss::dynamic_ids() {
	Array out;
	out.push_back(I(scene["boss_id"]));
	out.push_back(I(scene["exit_trigger"]));
	out.append_array(body_parts);
	out.append_array(scales.keys());
	return out;
}

int64_t Boss::exit_id() {
	return I(scene["exit_trigger"]);
}

// the room's boxes are spent on the first player in them; the exit is not
void Boss::on_trigger(int64_t id) {
	if (id != I(scene["exit_trigger"])) host->set_props(id, d1("TRIGGER", int64_t(0)));
	else if (phase == "done") host->leave();
}

void Boss::step(double dt, const Dictionary &players) {
	clock += dt;
	const Array flinching = flinch.keys();
	for (int64_t i = 0; i < flinching.size(); i++) {
		Dictionary f = flinch[flinching[i]];
		if (clock >= F(f["until"])) {
			flinch.erase(flinching[i]);
		} else if (clock >= F(f["next"])) {
			host->anim(I(flinching[i]), 1, 462);
			f["next"] = F(f["next"]) + scale_rng->randf_range(0.205, 0.25);
		}
	}
	const Array hiding = hide_at.keys();
	for (int64_t i = 0; i < hiding.size(); i++) {
		if (clock >= F(hide_at[hiding[i]])) {
			hide_at.erase(hiding[i]);
			host->set_props(I(hiding[i]), d1("DRAW", false));
		}
	}
	controller->set_players(players);
	if (!bootstrapped && !players.is_empty()) {
		bootstrapped = true;
		controller->start();
		phase = "fighting";
		body_vulnerability(true);
	}
	apply_all(controller->step(dt));
}

Dictionary Boss::roller_motion(const Dictionary &row) {
	const Dictionary r = entities["roller"];
	const int64_t limit = roundi(F(row.get("roll_speed", std::fabs(F(at(row["vel"], 0))))) * 65.536);
	const int64_t vertical = roundi(F(r["terminal_px_s"]) * 65.536);
	Dictionary vel;
	vel["xvel"] = roundi(F(at(row["vel"], 0)) * 65.536);
	vel["yvel"] = roundi(F(at(row["vel"], 1)) * 65.536);
	vel["xaccel"] = int64_t(0);
	vel["yaccel"] = roundi(F(r["gravity_px_s2"]) * 65536.0 / 1000000.0);
	vel["minxvel"] = -limit;
	vel["maxxvel"] = limit;
	vel["minyvel"] = -vertical;
	vel["maxyvel"] = vertical;
	return d1("vel", vel);
}

void Boss::create(int64_t oid, const Dictionary &p) {
	if (created.has(oid)) return;
	created[oid] = true;
	host->create(oid, p);
}

void Boss::destroy(int64_t oid, const String &reason) {
	if (retired.has(oid)) return;
	retired[oid] = true;
	host->destroy(oid, reason_code(reason));
}

void Boss::mouth_round(const Dictionary &m, bool initial) {
	const String vid = truthy(m["weak"]) ? "cave.bossclawtarget" : "cave.bossclaw";
	const int64_t facing = I(m["side"]) == 1 ? 0 : 180;
	if (initial) {
		Dictionary p = props(vid);
		Dictionary merged;
		merged["xmp"] = mp(F(at(m["pos"], 0)));
		merged["ymp"] = mp(F(at(m["pos"], 1)));
		merged["hitpoints"] = I(m["hp"]);
		merged["armor"] = I(m["armor"]);
		merged["damage"] = int64_t(0);
		merged["facing"] = facing;
		merged["invulnerable"] = true;
		merged["draw"] = true;
		p.merge(merged, true);
		create(I(m["id"]), p);
		Dictionary base = props("cave.bossarmsegmentbase");
		Dictionary bm;
		bm["xmp"] = mp(F(at(m["home"], 0)));
		bm["ymp"] = mp(F(at(m["home"], 1)));
		bm["invulnerable"] = true;
		bm["facing"] = facing;
		bm["damage"] = int64_t(0);
		base.merge(bm, true);
		create(I(m["base"]), base);
		const Array positions = controller->chain_positions(m);
		static const int64_t PERCENTAGES[] = { 18, 36, 54, 72, 90 };
		const Array segments = m["segments"];
		for (int64_t i = 0; i < segments.size(); i++) {
			Dictionary sp = props("cave.bossarmsegment");
			Dictionary sm;
			sm["xmp"] = mp(F(at(positions[i], 0)));
			sm["ymp"] = mp(F(at(positions[i], 1)));
			sm["invulnerable"] = true;
			sm["facing"] = facing;
			sm["damage"] = int64_t(0);
			sp.merge(sm, true);
			if (String(m["slot"]) != "R4") {
				Dictionary lerp;
				lerp["target"] = d1("objid", I(m["id"]));
				lerp["percentage"] = PERCENTAGES[i];
				lerp["center"] = true;
				Dictionary move;
				move["relativeto"] = d1("objid", I(m["base"]));
				move["lerp"] = lerp;
				sp["move"] = move;
			}
			create(I(segments[i]), sp);
		}
	} else {
		behind.erase(I(m["id"]));
		flinch.erase(I(m["id"]));
		Dictionary values;
		values["VID"] = vid;
		values["DRAW"] = true;
		values["HITPOINTS"] = I(m["hp"]);
		values["ARMOR"] = I(m["armor"]);
		values["DAMAGE"] = int64_t(0);
		values["INVULNERABLE"] = true;
		values["Z"] = int64_t(40);
		host->set_props(I(m["id"]), values);
		host->move_to_mp(I(m["id"]), double(mp(F(at(m["pos"], 0)))), double(mp(F(at(m["pos"], 1)))), 1);
		const Array oids = parts(m);
		for (int64_t i = 0; i < oids.size(); i++) {
			Dictionary v;
			v["DRAW"] = true;
			v["DAMAGE"] = int64_t(0);
			v["INVULNERABLE"] = true;
			host->set_props(I(oids[i]), v);
		}
	}
}

void Boss::body_vulnerability(bool active) {
	for (int64_t i = 0; i < body_parts.size(); i++) {
		const int64_t oid = I(body_parts[i]);
		const Dictionary p = templates[String::num_int64(oid)];
		if (String(p.get("vid", "")) == "cave.bossbodysegment") {
			Dictionary v;
			v["HITPOINTS"] = active ? int64_t(1) : int64_t(0);
			v["INVULNERABLE"] = !active;
			host->set_props(oid, v);
		}
	}
	const int64_t cap = I(dict(entities["scales"])["hits_to_remove"]);
	const Array ids = scales.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		if (I(scale_hits[ids[i]]) < cap) {
			Dictionary v;
			v["HITPOINTS"] = int64_t(1);
			v["INVULNERABLE"] = !active;
			host->set_props(I(ids[i]), v);
		}
	}
}

Array Boss::parts(const Dictionary &m) {
	Array out;
	out.push_back(m["base"]);
	out.append_array(m["segments"]);
	return out;
}

void Boss::apply_all(const Array &events) {
	for (int64_t i = 0; i < events.size(); i++) apply(events[i]);
}

void Boss::apply(const Dictionary &e) {
	if (apply_extra(e)) return;
	apply_script(e);
}

bool Boss::apply_extra(const Dictionary &e) {
	const String kind = String(e.get("kind", ""));
	const int64_t oid = I(e.get("id", 0));
	const Dictionary sounds = entities["sounds"];
	const int64_t boss_id = I(scene["boss_id"]);
	if (kind == "mouth_round") {
		mouth_round(e["mouth"], truthy(e["initial"]));
	} else if (kind == "mouth_active") {
		const Dictionary m = e["mouth"];
		const int64_t hit = I(dict(entities["mouth"]).get("damage", 40));
		Dictionary v;
		v["HITPOINTS"] = I(m["hp"]);
		v["ARMOR"] = I(m["armor"]);
		v["INVULNERABLE"] = !truthy(m["weak"]);
		v["DAMAGE"] = hit;
		host->set_props(I(m["id"]), v);
		const Array oids = parts(m);
		for (int64_t i = 0; i < oids.size(); i++) host->set_props(I(oids[i]), d1("DAMAGE", hit));
	} else if (kind == "mouth_move") {
		const Array pos = e["pos"];
		host->move_to_mp(oid, double(mp(F(pos[0]))), double(mp(F(pos[1]))), 50);
		const Dictionary m2 = Dictionary(controller->mouths)[oid];
		if (truthy(m2.get("dead", false)) && String(m2.get("action", "")) == "hide" && !behind.has(oid)) {
			behind[oid] = true;
			host->set_props(oid, d1("Z", int64_t(61)));
		}
		if (String(m2["slot"]) == "R4") {
			Dictionary moved = m2.duplicate();
			moved["pos"] = pos;
			const Array chain = controller->chain_positions(moved);
			const Array segments = m2["segments"];
			for (int64_t i = 0; i < segments.size(); i++)
				host->move_to_mp(I(segments[i]), double(mp(F(at(chain[i], 0)))), double(mp(F(at(chain[i], 1)))), 50);
		}
	} else if (kind == "mouth_hp" || kind == "actor_hp") {
		host->set_props(oid, d1("HITPOINTS", I(e["hp"])));
	} else if (kind == "mouth_defeated") {
		Dictionary v;
		v["DAMAGE"] = int64_t(0);
		v["HITPOINTS"] = int64_t(0);
		v["INVULNERABLE"] = true;
		host->set_props(oid, v);
		host->sound(oid, String(dict(sounds["hit_prefixes"])["mouth"]) + "death");
		host->anim(oid, 1, 462);
		Dictionary f;
		f["next"] = clock + scale_rng->randf_range(0.205, 0.25);
		f["until"] = clock + 1.8;
		flinch[oid] = f;
		const Dictionary m3 = Dictionary(controller->mouths)[oid];
		const Array oids = parts(m3);
		for (int64_t i = 0; i < oids.size(); i++) host->set_props(I(oids[i]), d1("DAMAGE", int64_t(0)));
	} else if (kind == "mouth_hide") {
		const Dictionary m4 = Dictionary(controller->mouths)[oid];
		Array all;
		all.push_back(oid);
		all.append_array(parts(m4));
		for (int64_t i = 0; i < all.size(); i++) {
			Dictionary v;
			v["DRAW"] = false;
			v["DAMAGE"] = int64_t(0);
			host->set_props(I(all[i]), v);
		}
	} else if (kind == "body_move") {
		const Array start = scene["body_start"];
		const Array top = scene["body_top"];
		Array points;
		Dictionary up;
		up["xmp"] = mp(F(top[0]));
		up["ymp"] = mp(F(top[1]));
		up["dt"] = roundi(F(e["up_s"]) * 1000.0);
		points.push_back(up);
		if (e["down_s"].get_type() != Variant::NIL) {
			Dictionary down;
			down["xmp"] = mp(F(start[0]));
			down["ymp"] = mp(F(start[1]));
			down["dt"] = roundi(F(e["down_s"]) * 1000.0);
			points.push_back(down);
		}
		Dictionary waypoint;
		waypoint["points"] = points;
		waypoint["loop"] = false;
		host->set_props(boss_id, d1("MOVE", d1("waypoint", waypoint)));
		body_vulnerability(true);
	} else if (kind == "body_return") {
		body_vulnerability(true);
		const Dictionary sc = entities["scales"];
		const Array ids = scale_hits.keys();
		for (int64_t i = 0; i < ids.size(); i++) {
			const Variant part = ids[i];
			if (I(scale_hits[part]) == 1) {
				hide_at.erase(part);
				scale_hits[part] = int64_t(0);
				Dictionary v;
				v["ARMOR"] = I(sc["first_armor"]);
				v["VID"] = String(dict(templates[String::num_int64(I(part))])["vid"]);
				v["HITPOINTS"] = int64_t(1);
				v["DRAW"] = true;
				host->set_props(I(part), v);
			}
		}
		Array missing;
		for (int64_t i = 0; i < ids.size(); i++)
			if (I(scale_hits[ids[i]]) >= I(sc["hits_to_remove"])) missing.push_back(ids[i]);
		const Array regen = sc["regen_count"];
		const int64_t amount = mb::mini(missing.size(), scale_rng->randi_range(I(regen[0]), I(regen[1])));
		shuffle(scale_rng, missing);
		for (int64_t i = 0; i < amount; i++) {
			const Variant part = missing[i];
			hide_at.erase(part);
			scale_hits[part] = int64_t(0);
			Dictionary v;
			v["ARMOR"] = I(sc["first_armor"]);
			v["VID"] = String(dict(templates[String::num_int64(I(part))])["vid"]);
			v["HITPOINTS"] = int64_t(1);
			v["DRAW"] = true;
			v["INVULNERABLE"] = false;
			host->set_props(I(part), v);
		}
		if (I(e.get("roars", 0)) == 0) host->sound(boss_id, String(sounds["boss_return"]));
	} else if (kind == "create") {
		const Dictionary row = e["actor"];
		Dictionary p = props(String(row["vid"]));
		p["xmp"] = mp(F(at(row["pos"], 0)));
		p["ymp"] = mp(F(at(row["pos"], 1)));
		if (row.has("facing")) p["facing"] = I(row["facing"]);
		if (String(row["kind"]) == "roller") p["move"] = roller_motion(row);
		create(I(row["id"]), p);
		if (in(row["kind"], { "insect", "roller" })) host->sound(I(row["id"]), String(sounds["insect_spawn"]));
		else if (String(row["kind"]) == "effect") host->sound(I(row["id"]), String(sounds["explosion"]));
	} else if (kind == "remove") {
		const Dictionary row2 = e["actor"];
		if (in(row2["kind"], { "hive", "insect", "roller" }) && String(e["reason"]) == "HITPOINTS") {
			host->drop_supply(drop_map, Vector2(real_t(F(at(row2["pos"], 0)) + F(at(row2["size"], 0)) / 2.0),
												 real_t(F(at(row2["pos"], 1)) + F(at(row2["size"], 1)) / 2.0)));
		}
		if (!truthy(e.get("native", false))) destroy(oid, String(e["reason"]));
		else retired[oid] = true;
	} else if (kind == "actor_move") {
		const Dictionary row3 = e["actor"];
		const int64_t x = mp(F(at(row3["pos"], 0)));
		const int64_t y = mp(F(at(row3["pos"], 1)));
		if (String(row3["kind"]) == "roller") {
			Dictionary v;
			v["XMP"] = x;
			v["YMP"] = y;
			v["MOVE"] = roller_motion(row3);
			host->set_props(I(row3["id"]), v);
		} else {
			host->move_to_mp(I(row3["id"]), double(x), double(y), 50);
		}
		if (String(row3["kind"]) == "insect") {
			double vx = F(at(row3["vel"], 0));
			double vy = F(at(row3["vel"], 1));
			if (std::fabs(vx) + std::fabs(vy) < 0.1) {
				vx = F(at(row3["heading"], 0));
				vy = F(at(row3["heading"], 1));
			}
			const int64_t pose = std::fabs(vx) >= std::fabs(vy) ? 2 : 3;
			const int64_t facing = pose == 2 ? (vx >= 0.0 ? 0 : 180) : (vy >= 0.0 ? 90 : 270);
			Dictionary v;
			v["POSE"] = pose;
			v["FACING"] = facing;
			host->set_props(I(row3["id"]), v);
		} else {
			Dictionary v;
			v["FACING"] = F(at(row3["vel"], 0)) >= 0.0 ? int64_t(0) : int64_t(180);
			v["POSE"] = F(at(row3["vel"], 1)) == 0.0 ? int64_t(2) : int64_t(3);
			host->set_props(I(row3["id"]), v);
		}
	} else if (kind == "death_start") {
		body_vulnerability(false);
		const Array hazards = scene.get("hazard_ids", mb::pair(0, 0));
		Array hz = hazards;
		if (!scene.has("hazard_ids")) {
			hz = Array();
			hz.push_back(int64_t(147));
			hz.push_back(int64_t(148));
			hz.push_back(int64_t(149));
		}
		for (int64_t i = 0; i < hz.size(); i++) host->set_props(I(hz[i]), d1("DAMAGE", int64_t(0)));
		const Array mouths = Dictionary(controller->mouths).values();
		for (int64_t i = 0; i < mouths.size(); i++) {
			const Dictionary m5 = mouths[i];
			Array all;
			all.push_back(m5["id"]);
			all.append_array(parts(m5));
			for (int64_t k = 0; k < all.size(); k++) {
				Dictionary v;
				v["DAMAGE"] = int64_t(0);
				v["INVULNERABLE"] = true;
				host->set_props(I(all[k]), v);
			}
			host->anim(I(m5["id"]), 1, 264);
		}
		host->anim(boss_id, 1, 594);
		host->sound(boss_id, "cave.bossscream");
	} else if (kind == "death_move") {
		const Array dp = e["pos"];
		Dictionary to;
		to["xmp"] = mp(F(dp[0]));
		to["ymp"] = mp(F(dp[1]));
		to["dt"] = int64_t(200);
		host->set_props(boss_id, d1("MOVE", d1("to", to)));
		host->sound(boss_id, "cave.bossscream");
	} else if (kind == "victory") {
		Array gone;
		gone.push_back(boss_id);
		gone.append_array(body_parts);
		for (int64_t i = 0; i < gone.size(); i++) destroy(I(gone[i]));
		const Array mouths = Dictionary(controller->mouths).values();
		for (int64_t i = 0; i < mouths.size(); i++) {
			const Dictionary m6 = mouths[i];
			Array all;
			all.push_back(m6["id"]);
			all.append_array(parts(m6));
			for (int64_t k = 0; k < all.size(); k++) destroy(I(all[k]));
		}
		host->set_props(I(scene["exit_trigger"]), d1("TRIGGER", int64_t(1)));
		phase = "done";
		host->victory();
	} else if (kind == "body_roar") {
		host->anim(boss_id, 1, 594);
		host->sound(boss_id, "cave.bossscream");
	} else if (kind == "insect_dart" || kind == "roller_roll") {
		host->sound(oid, String(sounds[kind == "insect_dart" ? "insect_dart" : "roller_roll"]));
	} else if (kind == "round" || kind == "weak_pair_defeated" || kind == "mouth_attack" || kind == "roller_consumed" || kind == "roller_contact") {
		// (nothing to send)
	} else {
		return false;
	}
	return true;
}

// MissionAdapter._apply_script
void Boss::apply_script(const Dictionary &e) {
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
		// WorldHost.move_to: client px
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

// the client's damage reports: scales chip and break, the body takes the
// hit and stays at 1 hp, everything else is the controller's
void Boss::on_damage(int64_t id, int64_t dealt) {
	if (retired.has(id) || dealt <= 0) return;
	const String state = controller->state;
	const bool quiet = state == "waiting" || state == "death" || state == "done";
	if (scales.has(id)) {
		const Dictionary sc = entities["scales"];
		const int64_t cap = I(sc["hits_to_remove"]);
		if (!quiet && I(scale_hits[id]) < cap) {
			scale_hits[id] = I(scale_hits[id]) + 1;
			const int64_t count = I(scale_hits[id]);
			const String base = String(dict(scales[id])["vid"]);
			static const char *A1[] = { "cave.scalea", "cave.scaleb", "cave.scalec" };
			static const int64_t HIT[] = { 1, 2, 1 }, BREAK[] = { 2, 1, 2 };
			int64_t hit_anim = 1, break_anim = 2;
			for (int k = 0; k < 3; k++) {
				if (base == A1[k]) {
					hit_anim = HIT[k];
					break_anim = BREAK[k];
				}
			}
			if (count < cap) {
				Dictionary v;
				v["ARMOR"] = I(sc["damaged_armor"]);
				v["VID"] = base + String("dmg");
				host->set_props(id, v);
				host->anim(id, hit_anim, 594);
			} else {
				Dictionary v;
				v["HITPOINTS"] = int64_t(0);
				v["VID"] = base + String("dmg");
				v["INVULNERABLE"] = true;
				host->set_props(id, v);
				host->anim(id, break_anim, 594);
				host->sound(id, String(dict(entities["sounds"])["scale_break"]));
				hide_at[id] = clock + 0.56;
			}
		}
		return;
	}
	if (body_parts.has(id)) {
		if (!quiet) {
			host->set_props(id, d1("HITPOINTS", int64_t(1)));
			body_damage += dealt;
		}
		return;
	}
	apply_all(controller->add_damage(double(dealt), id, Variant()));
}

void Boss::on_native_destroy(int64_t id, int64_t reason) {
	if (Dictionary(controller->mouths).has(id) || body_parts.has(id)) return;
	apply_all(controller->native_destroy(id, reason));
}

} // namespace cavemission
