#include "ma_mission_extras.h"
#include "ma_fields.h"

#include "gds_rules.h"
#include "ma_hulk_room.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

using namespace godot;

// CityMission.apply_extra and ForestMission.apply_extra, statement for
// statement, with every value the script reads checked first by GDScript's
// own rules (gds_rules.h): the first that would stop the script answers null.

namespace {

constexpr double CLIENT = 256.0;

inline int64_t roundi(double x) { return (int64_t)std::round(x); }
inline int64_t maxi(int64_t a, int64_t b) { return a > b ? a : b; }

// d[key] (the key must be there) read as String() reads it
bool str_at(const Dictionary &d, const char *key, String &out) {
	if (!d.has(key)) return false;
	Variant v = d[key];
	if (!gds::str_ok(v)) return false;
	out = v;
	return true;
}
// d[key] read as float() / int() read it
bool num_at(const Dictionary &d, const char *key, double &out) {
	if (!d.has(key)) return false;
	Variant v = d[key];
	if (!gds::num_ok(v)) return false;
	out = gds::as_float(v);
	return true;
}
bool int_at(const Dictionary &d, const char *key, int64_t &out) {
	if (!d.has(key)) return false;
	Variant v = d[key];
	if (!gds::num_ok(v)) return false;
	out = gds::as_int(v);
	return true;
}
// float(x[i]) of a value read by index
bool num_index(const Variant &x, int64_t i, double &out) {
	bool valid = false, oob = false;
	Variant v = ma::index(x, i, valid, oob);
	if (!valid || oob || !gds::num_ok(v)) return false;
	out = gds::as_float(v);
	return true;
}
// float(d[key][0]), float(d[key][1])
bool pair_at(const Dictionary &d, const char *key, double &x, double &y) {
	if (!d.has(key)) return false;
	Variant v = d[key];
	return num_index(v, 0, x) && num_index(v, 1, y);
}
// var a: Dictionary = d[key]
bool dict_at(const Dictionary &d, const char *key, Dictionary &out) {
	if (!d.has(key)) return false;
	Variant v = d[key];
	if (v.get_type() != Variant::DICTIONARY) return false;
	out = v;
	return true;
}
inline bool one_of(const String &k, std::initializer_list<const char *> names) {
	for (const char *n : names) {
		if (k == n) return true;
	}
	return false;
}

Dictionary with_defaults(Dictionary p) {
	static const char *const keys[] = { "draw", "decorate", "boundsworld", "knockback", "removetype", "pose", "isinternal" };
	const Variant values[] = { true, true, true, true, (int64_t)1, (int64_t)1, false };
	for (int i = 0; i < 7; i++) {
		if (!p.has(keys[i])) p[keys[i]] = values[i];
	}
	return p;
}

struct Out {
	Array effects;
	void add(std::initializer_list<Variant> items) {
		Array e;
		for (const Variant &v : items) e.push_back(v);
		effects.push_back(e);
	}
};

Array answer(bool handled, const Out &out) {
	Array a;
	a.push_back(handled);
	a.push_back(out.effects);
	return a;
}

} // namespace

void MissionExtras::_bind_methods() {
	ClassDB::bind_method(D_METHOD("city_extra", "mission", "e"), &MissionExtras::city_extra);
	ClassDB::bind_method(D_METHOD("forest_extra", "mission", "e"), &MissionExtras::forest_extra);
	ClassDB::bind_method(D_METHOD("city_normal_rules", "mission"), &MissionExtras::city_normal_rules);
	ClassDB::bind_method(D_METHOD("city_solids", "mission"), &MissionExtras::city_solids);
	ClassDB::bind_static_method("MissionExtras", D_METHOD("reason_code", "reason"), &MissionExtras::reason_code);
	BIND_ENUM_CONSTANT(CREATE);
	BIND_ENUM_CONSTANT(DESTROY);
	BIND_ENUM_CONSTANT(DROP_SUPPLY);
	BIND_ENUM_CONSTANT(SET_PROPS);
	BIND_ENUM_CONSTANT(SOUND);
	BIND_ENUM_CONSTANT(VICTORY);
	BIND_ENUM_CONSTANT(WORLD_SOUND);
	BIND_ENUM_CONSTANT(DAMAGE_NUMBER);
}

int64_t MissionExtras::reason_code(const String &reason) {
	String r = reason.to_upper();
	if (r == "INTERNAL") return 1;
	if (r == "HITPOINTS") return 2;
	if (r == "SHIELD") return 3;
	if (r == "DAMAGES") return 4;
	if (r == "BLOCKED") return 5;
	if (r == "LIFETIME") return 6;
	if (r == "CANCEL") return 7;
	return 1;
}

Variant MissionExtras::city_extra(const Variant &mission, const Dictionary &e) const {
	if (!ma::holder_ok(mission)) return Variant();
	Variant kv = e.get("kind", "");
	if (!gds::str_ok(kv)) return Variant();
	String k = kv;
	Variant iv = e.get("id", 0);
	if (!gds::num_ok(iv)) return Variant();
	int64_t oid = gds::as_int(iv);
	Out out;
	if (k == "sound") {
		String name;
		if (!str_at(e, "name", name)) return Variant();
		if (oid != 0) {
			out.add({ (int64_t)SOUND, oid, name });
		} else {
			out.add({ (int64_t)WORLD_SOUND, name });
		}
	} else if (k == "damage_visual") {
		int64_t value;
		if (!int_at(e, "value", value)) return Variant();
		out.add({ (int64_t)DAMAGE_NUMBER, oid, value });
	} else if (k == "create") {
		Dictionary a;
		if (!dict_at(e, "actor", a)) return Variant();
		int64_t aid;
		String vid, kind;
		double x, y, expiry, born, hp = 0.0;
		int64_t facing, pose;
		if (!int_at(a, "id", aid) || !str_at(a, "vid", vid)) return Variant();
		Variant properties = a.get("properties", Dictionary());
		if (properties.get_type() != Variant::DICTIONARY) return Variant();
		if (!pair_at(a, "pos", x, y) || !int_at(a, "facing", facing) || !int_at(a, "pose", pose)) return Variant();
		if (!num_at(a, "expiry", expiry) || !num_at(a, "born", born)) return Variant();
		bool has_hp = a.get("hp", Variant()).get_type() != Variant::NIL;
		if (has_hp && !num_at(a, "hp", hp)) return Variant();
		if (!str_at(a, "kind", kind)) return Variant();
		// everything read: now as the script does it
		Dictionary dynamic_templates = ma::field(mission, "dynamic_templates");
		Dictionary p = Dictionary(dynamic_templates.get(vid, Dictionary())).duplicate(true);
		p.merge(HulkRoom::ints(properties), true);
		p["xmp"] = roundi(x * CLIENT);
		p["ymp"] = roundi(y * CLIENT);
		p["facing"] = facing;
		p["pose"] = pose;
		double life = expiry - born;
		p["lifetime"] = std::isfinite(life) ? maxi(1, roundi(life * 1000.0)) : (int64_t)-1;
		if (has_hp) p["hitpoints"] = hp >= 0.0 ? maxi(1, (int64_t)std::ceil(hp)) : (int64_t)hp;
		if (kind == "worm" || kind == "wormpart") {
			p.erase("hitpoints");
			p.erase("invulnerable");
			p.erase("killachievement");
		}
		if (kind == "anchor") {
			p.erase("xmp");
			p.erase("ymp");
		}
		if (one_of(kind, { "midboss", "body", "tank", "claw", "flyer", "infantry", "skiff", "hawk", "copter", "clone" })) {
			p["removetype"] = (int64_t)0;
		}
		Dictionary created = ma::field(mission, "created");
		created[aid] = true;
		out.add({ (int64_t)CREATE, aid, with_defaults(p) });
	} else if (k == "cart_path") {
		Dictionary path;
		double ex, ey, duration;
		if (!dict_at(e, "path", path) || !pair_at(path, "end", ex, ey) || !num_at(path, "duration", duration)) return Variant();
		Dictionary point;
		point["xmp"] = roundi(ex * CLIENT);
		point["ymp"] = roundi(ey * CLIENT);
		point["dt"] = roundi(duration * 1000.0);
		Array points;
		points.push_back(point);
		Dictionary waypoint;
		waypoint["points"] = points;
		Dictionary move;
		move["waypoint"] = waypoint;
		Dictionary values;
		values["MOVE"] = move;
		out.add({ (int64_t)SET_PROPS, oid, values });
	} else if (k == "destroy_once") {
		Dictionary retired = ma::field(mission, "retired");
		if (!retired.has(oid)) {
			String reason;
			if (!str_at(e, "reason", reason)) return Variant();
			retired[oid] = true;
			out.add({ (int64_t)DESTROY, oid, reason_code(reason) });
		}
	} else if (k == "remove") {
		Dictionary a2;
		int64_t rid;
		if (!dict_at(e, "actor", a2) || !int_at(a2, "id", rid)) return Variant();
		Dictionary retired = ma::field(mission, "retired");
		if (retired.has(rid)) return answer(true, out);
		// the rest of the reads, in the script's order
		String kind, reason;
		if (!str_at(a2, "kind", kind)) return Variant();
		bool drops_kind = one_of(kind, { "flyer", "infantry", "skiff", "hawk", "copter" });
		bool reason_read = false;
		double px = 0, py = 0, sx = 0, sy = 0;
		bool drop = false;
		if (drops_kind) {
			if (!str_at(e, "reason", reason)) return Variant();
			reason_read = true;
			if (reason == "HITPOINTS") {
				if (!pair_at(a2, "pos", px, py) || !pair_at(a2, "size", sx, sy)) return Variant();
				drop = true;
			}
		}
		Variant qv = e.get("quiet", false);
		if (!gds::bool_ok(qv)) return Variant();
		bool quiet = qv;
		if (!quiet && !reason_read) {
			if (!str_at(e, "reason", reason)) return Variant();
		}
		retired[rid] = true;
		if (drop) {
			out.add({ (int64_t)DROP_SUPPLY, ma::field(mission, "map_id"), Vector2((real_t)(px + sx / 2.0), (real_t)(py + sy)) });
		}
		if (quiet) {
			Dictionary values;
			values["DRAW"] = false;
			values["VID"] = "";
			out.add({ (int64_t)SET_PROPS, rid, values });
			out.add({ (int64_t)DESTROY, rid, reason_code("CANCEL") });
		} else {
			out.add({ (int64_t)DESTROY, rid, reason_code(reason) });
		}
	} else if (k == "victory") {
		ma::set_field(mission, "phase", "done");
		Dictionary scene = ma::field(mission, "scene");
		int64_t portal = scene["portal_id"];
		if (String(ma::field(mission, "kind")) == "mid") {
			Dictionary values;
			values["VID"] = "city.nextDoor";
			out.add({ (int64_t)SET_PROPS, portal, values });
		}
		Dictionary values;
		values["INTERACT"] = (int64_t)1;
		values["DRAW"] = true;
		out.add({ (int64_t)SET_PROPS, portal, values });
		out.add({ (int64_t)VICTORY });
	} else if (one_of(k, { "devices_started", "lane_unlocked", "mid_boss_spawn", "mid_center_return", "mid_phase_two",
					   "mid_death", "hurt_jump", "hologram_spawn", "hologram_dissipate", "flyer_volley",
					   "volley_backshot_cancelled", "skiff_arrived", "skiff_bomb", "cargo_fall", "cargo_landed",
					   "claw_crush", "cluster_split", "bomb_explode", "bomb_bounce", "missile_armed", "hammer_extended",
					   "worm_eruption", "opening_wave", "stage", "tank_timer", "tank_dead", "claws_spawn", "claw_dead",
					   "claw_bounce", "body_collapse", "target_locked", "body_attack", "body_downward_round",
					   "final_relaunch_ready", "cargo_crushed" })) {
		// (known, nothing to do)
	} else {
		return answer(false, out);
	}
	return answer(true, out);
}

Variant MissionExtras::forest_extra(const Variant &mission, const Dictionary &e) const {
	if (!ma::holder_ok(mission)) return Variant();
	Variant kv = e.get("kind", "");
	if (!gds::str_ok(kv)) return Variant();
	String k = kv;
	Variant iv = e.get("id", 0);
	if (!gds::num_ok(iv)) return Variant();
	int64_t oid = gds::as_int(iv);
	Out out;
	if (k == "motion_path") {
		if (!e.has("points")) return Variant();
		Array items;
		if (!gds::iterate(e["points"], items)) return Variant();
		Array points;
		for (int64_t i = 0; i < items.size(); i++) {
			if (items[i].get_type() != Variant::DICTIONARY) return Variant();
			Dictionary pt = items[i];
			double x, y;
			int64_t dt_ms;
			if (!pair_at(pt, "pos", x, y) || !int_at(pt, "dt_ms", dt_ms)) return Variant();
			Dictionary point;
			point["xmp"] = roundi(x * CLIENT);
			point["ymp"] = roundi(y * CLIENT);
			point["dt"] = dt_ms;
			points.push_back(point);
		}
		Dictionary waypoint;
		waypoint["points"] = points;
		waypoint["loop"] = false;
		Dictionary move;
		move["waypoint"] = waypoint;
		Dictionary values;
		values["MOVE"] = move;
		out.add({ (int64_t)SET_PROPS, oid, values });
		return answer(true, out);
	}
	if (k == "motion_path_end") {
		Dictionary values;
		values["MOVE"] = Dictionary();
		out.add({ (int64_t)SET_PROPS, oid, values });
		return answer(true, out);
	}
	if (k == "create") {
		Dictionary a;
		String vid, kind;
		double x, y, expiry = 0.0, born = 0.0;
		int64_t facing, pose, hp = 0, aid;
		if (!dict_at(e, "actor", a) || !str_at(a, "vid", vid)) return Variant();
		Variant properties = a.get("properties", Dictionary());
		if (properties.get_type() != Variant::DICTIONARY) return Variant();
		if (!pair_at(a, "pos", x, y) || !int_at(a, "facing", facing) || !int_at(a, "pose", pose)) return Variant();
		bool has_hp = a.get("hp", Variant()).get_type() != Variant::NIL;
		if (has_hp && !int_at(a, "hp", hp)) return Variant();
		if (!str_at(a, "kind", kind)) return Variant();
		bool timed = one_of(kind, { "fx", "seed", "groundseed", "part", "flame", "fireball", "firebomb", "tail" });
		if (timed && (!num_at(a, "expiry", expiry) || !num_at(a, "born", born))) return Variant();
		if (!int_at(a, "id", aid)) return Variant();
		// MissionAdapter.template: WorldData.with_defaults(WorldData.ints(copy))
		Dictionary dynamic_templates = ma::field(mission, "dynamic_templates");
		Dictionary p = with_defaults(HulkRoom::ints(Dictionary(dynamic_templates.get(vid, Dictionary())).duplicate(true)));
		p.merge(HulkRoom::ints(properties), true);
		p["xmp"] = roundi(x * CLIENT);
		p["ymp"] = roundi(y * CLIENT);
		p["facing"] = facing;
		p["pose"] = pose;
		if (has_hp) p["hitpoints"] = hp;
		if (timed) {
			double life = expiry - born;
			p["lifetime"] = std::isfinite(life) ? maxi(1, roundi(life * 1000.0)) : (int64_t)-1;
		}
		Dictionary created = ma::field(mission, "created");
		created[aid] = true;
		out.add({ (int64_t)CREATE, aid, p });
		return answer(true, out);
	}
	if (k == "platform_accelerate") {
		double speed;
		if (!num_at(e, "speed", speed)) return Variant();
		Dictionary vel;
		vel["yvel"] = (int64_t)-10000;
		vel["yaccel"] = (int64_t)-20;
		vel["minyvel"] = -roundi(speed * 65536.0 / 1000.0);
		Dictionary move;
		move["vel"] = vel;
		Dictionary values;
		values["Z"] = (int64_t)55;
		values["BLOCKTYPE"] = (int64_t)4;
		values["MOVE"] = move;
		out.add({ (int64_t)SET_PROPS, oid, values });
		return answer(true, out);
	}
	if (k == "remove") {
		Dictionary a2;
		int64_t rid;
		if (!dict_at(e, "actor", a2) || !int_at(a2, "id", rid)) return Variant();
		Dictionary retired = ma::field(mission, "retired");
		if (retired.has(rid)) return answer(true, out);
		String kind, reason;
		if (!str_at(a2, "kind", kind)) return Variant();
		if (kind == "frog" || kind == "bug") {
			if (!str_at(e, "reason", reason)) return Variant();
			if (reason == "HITPOINTS") {
				double px, py, sx, sy;
				if (!pair_at(a2, "pos", px, py) || !pair_at(a2, "size", sx, sy)) return Variant();
				out.add({ (int64_t)DROP_SUPPLY, ma::field(mission, "map_id"), Vector2((real_t)(px + sx / 2.0), (real_t)(py + sy)) });
			}
		}
		return answer(false, out);
	}
	if (k == "boss_destroy") {
		Dictionary retired = ma::field(mission, "retired");
		if (!retired.has(oid)) {
			String reason;
			if (!str_at(e, "reason", reason)) return Variant();
			String kind = ma::field(mission, "kind");
			out.add({ (int64_t)WORLD_SOUND, String(kind == "mid" ? "forest.goblinmasterdeath" : "forest.goblinmotherdeath") });
			out.add({ (int64_t)DESTROY, oid, reason_code(reason) });
			retired[oid] = true;
		}
		return answer(true, out);
	}
	if (k == "victory") {
		Variant pack = ma::field(mission, "pack");
		if (!ma::holder_ok(pack)) return Variant(); // (before anything changes)
		ma::set_field(mission, "phase", "done");
		Dictionary scene = ma::field(pack, "scene");
		out.add({ (int64_t)WORLD_SOUND, String("forest.gatepowerdown") });
		out.add({ (int64_t)DESTROY, (int64_t)scene["gate_id"], (int64_t)1 });
		Dictionary values;
		values["INTERACT"] = (int64_t)255;
		out.add({ (int64_t)SET_PROPS, (int64_t)scene["portal_id"], values });
		out.add({ (int64_t)VICTORY });
		return answer(true, out);
	}
	return answer(false, out);
}

// ---------------------------------------------------------------- MA14

// CityMission._apply_normal_rules (data only: copies, so the shared
// WorldData cache keeps r4's own)
Variant MissionExtras::city_normal_rules(const Variant &mission) const {
	if (!ma::holder_ok(mission)) return Variant();
	Variant nr = ma::field(mission, "normal_rules");
	if (!gds::is_dict(nr)) return Variant();
	Dictionary normal = nr;
	if (normal.is_empty()) return true;
	Variant ev = ma::field(mission, "entities");
	Variant tv = ma::field(mission, "templates");
	Variant dv = ma::field(mission, "dynamic_templates");
	if (!gds::is_dict(ev) || !gds::is_dict(tv) || !gds::is_dict(dv)) return Variant();
	// every read checked before anything changes
	Variant rv = normal.get("encounter_rules", Dictionary());
	if (!gds::is_dict(rv)) return Variant();
	Dictionary rules = rv;
	Dictionary entities = ev;
	Array sections = rules.keys();
	for (int64_t i = 0; i < sections.size(); i++) {
		if (!entities.has(sections[i]) || !gds::is_dict(entities[sections[i]]) || !gds::is_dict(rules[sections[i]])) {
			return Variant();
		}
	}
	Variant sv = normal.get("encounter_species", Dictionary());
	if (!gds::is_dict(sv)) return Variant();
	Dictionary species = sv;
	// a vid these rooms never showed takes the floors' value (the mid's evil
	// cart: 15, not r4's 25)
	Variant fv = normal.get("species", Dictionary());
	if (!gds::is_dict(fv)) return Variant();
	Dictionary floors = fv;
	const Dictionary tables_in[2] = { tv, dv };
	for (const Dictionary &table : tables_in) {
		Array keys = table.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant pv = table[keys[i]];
			if (!gds::is_dict(pv)) return Variant();
			Variant vid = Dictionary(pv).get("vid", keys[i]);
			if (!gds::str_ok(vid)) return Variant();
			if (!gds::is_dict(species.get(String(vid), floors.get(String(vid), Dictionary())))) return Variant();
		}
	}
	entities = entities.duplicate(true);
	Dictionary templates = Dictionary(tv).duplicate(true);
	Dictionary dynamic = Dictionary(dv).duplicate(true);
	ma::set_field(mission, "entities", entities);
	ma::set_field(mission, "templates", templates);
	ma::set_field(mission, "dynamic_templates", dynamic);
	for (int64_t i = 0; i < sections.size(); i++) {
		Dictionary(entities[sections[i]]).merge(rules[sections[i]], true);
	}
	static const char *const stats[] = { "hitpoints", "damage", "hitboxdamage", "armor" };
	const Dictionary tables[2] = { templates, dynamic };
	for (const Dictionary &table : tables) {
		Array keys = table.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = table[keys[i]];
			String vid = p.get("vid", keys[i]);
			Dictionary row = species.get(vid, floors.get(vid, Dictionary()));
			for (const char *stat : stats) {
				if (row.has(stat) && p.has(stat)) p[stat] = row[stat];
			}
		}
	}
	return true;
}

// objects()'s solids (terraintype 1, but the barricades) and ledges
// (terraintype 2), CityMission.rect each, in id order
Variant MissionExtras::city_solids(const Variant &mission) const {
	if (!ma::holder_ok(mission)) return Variant();
	Variant tv = ma::field(mission, "templates");
	Variant sv = ma::field(mission, "solids");
	Variant lv = ma::field(mission, "ledges");
	if (!gds::is_dict(tv) || !gds::is_array(sv) || !gds::is_array(lv)) return Variant();
	Dictionary templates = tv;
	Array keys = templates.keys();
	std::vector<int64_t> ids;
	for (int64_t i = 0; i < keys.size(); i++) {
		if (!gds::num_ok(keys[i])) return Variant();
		ids.push_back(gds::as_int(keys[i]));
	}
	std::sort(ids.begin(), ids.end());
	// checked first: every row there, a Dictionary, its numbers numbers
	for (int64_t id : ids) {
		String key = String::num_int64(id);
		if (!templates.has(key) || !gds::is_dict(templates[key])) return Variant();
		Dictionary p = templates[key];
		Variant tt = p.get("terraintype", 0);
		if (!gds::num_ok(tt)) return Variant();
		int64_t t = gds::as_int(tt);
		if (t == 1 && !gds::str_ok(p.get("vid", ""))) return Variant();
		// rect() only for what it keeps: no barricade's numbers are read
		bool kept = t == 2;
		if (t == 1) {
			String vid = p.get("vid", "");
			kept = vid != "city.barricade" && vid != "city.sbarricade";
		}
		if (kept) {
			for (const char *k : { "xmp", "ymp", "wmp", "hmp" }) {
				if (!gds::num_ok(p.get(k, 0))) return Variant();
			}
		}
	}
	Array solids = sv;
	Array ledges = lv;
	for (int64_t id : ids) {
		Dictionary p = templates[String::num_int64(id)];
		int64_t t = gds::as_int(p.get("terraintype", 0));
		if (t != 1 && t != 2) continue;
		Array rect;
		for (const char *k : { "xmp", "ymp", "wmp", "hmp" }) {
			rect.push_back((double)gds::as_int(p.get(k, 0)) / 256.0);
		}
		if (t == 1) {
			String vid = p.get("vid", "");
			if (vid != "city.barricade" && vid != "city.sbarricade") solids.push_back(rect);
		}
		if (t == 2) ledges.push_back(rect);
	}
	return true;
}
