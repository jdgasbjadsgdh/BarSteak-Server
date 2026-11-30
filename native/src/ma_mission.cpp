#include "ma_mission.h"

#include "ma_city_controller.h"
#include "ma_fields.h"
#include "ma_forest_controller.h"
#include "ma_forest_pack.h"
#include "ma_hulk_controller.h"
#include "ma_hulk_pack.h"
#include "ma_hulk_room.h"
#include "ma_jungle_controllers.h"
#include "ma_jungle_pack.h"
#include "ma_jungle_room.h"
#include "ma_mission_extras.h"

#include "world_room_data.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <cstring>
#include <limits>

using namespace godot;

// Each function below is the GDScript adapter's function of the same name,
// statement for statement, on the plain state; the WorldHost calls it makes
// are effects, in order.

namespace {

constexpr double CLIENT = 256.0;

inline Array fx(int64_t code) {
	Array e;
	e.push_back(code);
	return e;
}

inline bool is_nil(const Variant &v) { return v.get_type() == Variant::NIL; }

#include "ma_mission_data.inc"

// MissionAdapter.reason_code
int64_t reason_code(const String &reason) { return MissionExtras::reason_code(reason); }

} // namespace

void MaMission::_bind_methods() {
	ClassDB::bind_static_method("MaMission", D_METHOD("tables_for", "map"), &MaMission::tables_for);
	ClassDB::bind_method(D_METHOD("open", "map", "seed", "tables", "world", "options"), &MaMission::open);
	ClassDB::bind_method(D_METHOD("step", "dt", "players"), &MaMission::step);
	ClassDB::bind_method(D_METHOD("damage", "id", "dealt"), &MaMission::damage);
	ClassDB::bind_method(D_METHOD("native_destroy", "id", "reason"), &MaMission::native_destroy);
	ClassDB::bind_method(D_METHOD("interact", "id"), &MaMission::interact);
	ClassDB::bind_method(D_METHOD("get_state"), &MaMission::get_state);
	ClassDB::bind_method(D_METHOD("get_map"), &MaMission::get_map);
	ClassDB::bind_method(D_METHOD("get_phase"), &MaMission::get_phase);
	ClassDB::bind_method(D_METHOD("get_controller"), &MaMission::get_controller);
	ClassDB::bind_method(D_METHOD("spawn_id"), &MaMission::spawn_id);
	ClassDB::bind_method(D_METHOD("exit_id"), &MaMission::exit_id);
	ClassDB::bind_method(D_METHOD("boss_ids"), &MaMission::boss_ids);
	ClassDB::bind_method(D_METHOD("dynamic_ids"), &MaMission::dynamic_ids);
	ClassDB::bind_method(D_METHOD("current_targets"), &MaMission::current_targets);
	ClassDB::bind_method(D_METHOD("chest_feet"), &MaMission::chest_feet);
	ClassDB::bind_static_method("MaMission", D_METHOD("data", "name"), &MaMission::data);
	BIND_ENUM_CONSTANT(CREATE);
	BIND_ENUM_CONSTANT(DESTROY);
	BIND_ENUM_CONSTANT(DROP_SUPPLY);
	BIND_ENUM_CONSTANT(MOVE_TO_MP);
	BIND_ENUM_CONSTANT(SET_PROPS);
	BIND_ENUM_CONSTANT(ANIM);
	BIND_ENUM_CONSTANT(SOUND);
	BIND_ENUM_CONSTANT(VICTORY);
	BIND_ENUM_CONSTANT(WORLD_SOUND);
	BIND_ENUM_CONSTANT(SHAKE);
	BIND_ENUM_CONSTANT(DAMAGE_NUMBER);
	BIND_ENUM_CONSTANT(MOVE_TO);
	BIND_ENUM_CONSTANT(LEAVE);
	BIND_ENUM_CONSTANT(GUARD);
}

PackedStringArray MaMission::tables_for(const String &map) {
	PackedStringArray out;
	if (map == "hulk_mid") {
		out.push_back("scene");
		out.push_back("templates");
		out.push_back("entities");
		out.push_back("dynamic-templates");
	} else if (map == "city_mid" || map == "city_boss") {
		out.push_back("scene");
		out.push_back("entities");
		out.push_back("templates");
		out.push_back("dynamic-templates");
		out.push_back("emitters");
	} else if (map == "forest_mid" || map == "forest_boss") {
		out.push_back("entities");
		out.push_back("dynamic-templates");
	} else if (map == "jungle_mid") {
		out.push_back("scene");
		out.push_back("entities");
		out.push_back("templates");
		out.push_back("dynamic-templates");
	} else if (map == "jungle_boss") {
		out.push_back("scene");
		out.push_back("templates");
	}
	return out;
}

Variant MaMission::data(const String &name) {
	if (name == "jungle_mid.FAUNA") return ma_jungle_mid_fauna();
	if (name == "jungle_mid.ROLLED_VIDS") return ma_jungle_mid_rolled_vids();
	if (name == "jungle_boss.P") return ma_jungle_boss_p();
	if (name == "jungle_boss.FAUNA") return ma_jungle_boss_fauna();
	if (name == "jungle_boss.ROOM_VIDS") return ma_jungle_boss_room_vids();
	return Variant();
}

String MaMission::get_phase() const { return state.get("phase", ""); }

void MaMission::add(const Array &list) {
	for (int64_t i = 0; i < list.size(); i++) {
		Array e = list[i];
		// HulkRoom's supply drop is [DROP_SUPPLY, feet] (hulk_mid.gd names its
		// map): this one's form is [DROP_SUPPLY, map, feet]
		if (e.size() == 2 && (int64_t)e[0] == DROP_SUPPLY) {
			Array f = fx(DROP_SUPPLY);
			f.push_back(map);
			f.push_back(e[1]);
			e = f;
		}
		effects.push_back(e);
	}
}

// MissionAdapter.template: WorldData.with_defaults(WorldData.ints(copy))
Dictionary MaMission::templ(const String &vid) const {
	Dictionary dynamic = state.get("dynamic_templates", Dictionary());
	Dictionary props = HulkRoom::ints(Dictionary(dynamic.get(vid, Dictionary())).duplicate(true));
	static const char *const keys[] = { "draw", "decorate", "boundsworld", "knockback", "removetype", "pose", "isinternal" };
	const Variant values[] = { true, true, true, true, (int64_t)1, (int64_t)1, false };
	for (int i = 0; i < 7; i++) {
		if (!props.has(keys[i])) props[keys[i]] = values[i];
	}
	return props;
}

Array MaMission::open(const String &p_map, int64_t p_seed, const Dictionary &tables, const Dictionary &world,
		const Dictionary &options) {
	map = p_map;
	seed = p_seed;
	state = Dictionary();
	controller.unref();
	effects = Array();
	rng.instantiate();
	if (!hulk_room.is_valid()) hulk_room.instantiate();
	if (!extras.is_valid()) extras.instantiate();
	if (!jungle_room.is_valid()) jungle_room.instantiate();
	guard_parts = Array();
	// MissionAdapter's own fields
	state["map_id"] = map;
	state["seed_value"] = seed;
	state["dynamic_templates"] = Dictionary();
	state["created"] = Dictionary();
	state["retired"] = Dictionary();
	state["phase"] = "waiting";
	// a host is there from the first call (the script's _host is set by then)
	state["_host"] = true;
	if (map == "hulk_mid") return open_hulk(tables);
	if (city()) return open_city(tables, options);
	if (forest()) return open_forest(tables);
	if (jungle()) return open_jungle(tables, world);
	ERR_PRINT("MaMission: no such map " + map);
	return Array();
}

Array MaMission::step(double dt, const Dictionary &players) {
	effects = Array();
	if (map == "hulk_mid") {
		step_hulk(dt, players);
	} else if (city()) {
		// CityMission.step
		CityController *c = Object::cast_to<CityController>(controller.ptr());
		if (c == nullptr) return effects;
		c->set_players(players);
		if (!(bool)state["bootstrapped"] && !players.is_empty()) {
			state["bootstrapped"] = true;
			c->start();
			state["phase"] = "fighting";
		}
		apply_all(c->step(dt));
	} else if (forest()) {
		// MissionAdapter.step
		ForestController *c = Object::cast_to<ForestController>(controller.ptr());
		if (c == nullptr) return effects;
		c->set_players(players);
		if (get_phase() == "waiting" && !players.is_empty()) {
			c->start();
			state["phase"] = "fighting";
		}
		apply_all(c->step(dt));
	} else if (jungle()) {
		step_jungle(dt, players);
	}
	return effects;
}

Array MaMission::damage(int64_t id, int64_t dealt) {
	effects = Array();
	if (map == "hulk_mid") {
		Variant made = hulk_room->damage(state, controller.ptr(), id, dealt);
		if (made.get_type() == Variant::ARRAY) add(made);
	} else if (city()) {
		// CityMission.on_damage
		CityController *c = Object::cast_to<CityController>(controller.ptr());
		if (Dictionary(state["retired"]).has(id) || dealt < 0 || c == nullptr) return effects;
		apply_all(c->add_damage((double)dealt, id, Variant(), Variant()));
	} else if (forest()) {
		// MissionAdapter.on_damage (the player id is 0 there)
		ForestController *c = Object::cast_to<ForestController>(controller.ptr());
		if (Dictionary(state["retired"]).has(id) || c == nullptr) return effects;
		apply_all(c->add_damage((double)dealt, id, (int64_t)0, Variant()));
	} else if (map == "jungle_mid") {
		Variant made = jungle_room->mid_damage(state, controller.ptr(), id, dealt);
		if (made.get_type() == Variant::ARRAY) add(made);
	} else if (map == "jungle_boss") {
		// JungleBossMission.on_damage: the hit, then the guard and the defeat
		Variant answer = jungle_room->boss_damage(state, controller.ptr(), id, dealt);
		if (answer.get_type() == Variant::ARRAY) {
			Array a = answer;
			add(a[0]);
			if ((bool)a[1]) {
				sync_boss_guard();
				Variant after = jungle_room->boss_defeat_check(state, controller.ptr());
				if (after.get_type() == Variant::ARRAY) add(after);
			}
		}
	}
	return effects;
}

Array MaMission::native_destroy(int64_t id, int64_t reason) {
	effects = Array();
	if (map == "hulk_mid") {
		Variant made = hulk_room->native_destroy(state, controller.ptr(), id, reason);
		if (made.get_type() == Variant::ARRAY) add(made);
	} else if (city()) {
		CityController *c = Object::cast_to<CityController>(controller.ptr());
		if (c != nullptr) apply_all(c->native_destroy(id, reason));
	} else if (forest()) {
		// ForestMission.on_native_destroy (not MissionAdapter's: no retired mark)
		ForestController *c = Object::cast_to<ForestController>(controller.ptr());
		if (c != nullptr) apply_all(c->native_destroy(id, reason));
	} else if (map == "jungle_mid") {
		Variant made = jungle_room->mid_native_destroy(state, controller.ptr(), id, reason);
		if (made.get_type() == Variant::ARRAY) add(made);
	} else if (map == "jungle_boss") {
		Variant made = jungle_room->boss_native_destroy(state, controller.ptr(), id, reason);
		if (made.get_type() == Variant::ARRAY) add(made);
	}
	return effects;
}

// on_interact: the way out once the room is done
Array MaMission::interact(int64_t id) {
	effects = Array();
	if (map == "jungle_mid") {
		// (the mid's way out is its doors once the Swirl is "defeated")
		if (get_phase() == "defeated" && Array(Dictionary(state["scene"])["doors"]).has(id)) effects.push_back(fx(LEAVE));
		return effects;
	}
	if (get_phase() != "done") return effects;
	if (map == "hulk_mid") {
		Dictionary scene = Dictionary(state["pack"])["scene"];
		if (id == (int64_t)scene["exit_id"] || id == (int64_t)scene["entry_id"]) effects.push_back(fx(LEAVE));
	} else if (city() || forest() || map == "jungle_boss") {
		if (id == exit_id()) effects.push_back(fx(LEAVE));
	}
	return effects;
}

int64_t MaMission::spawn_id() const {
	if (city()) return (int64_t)Dictionary(state["scene"])["spawn_id"];
	if (forest()) return (int64_t)Dictionary(Dictionary(state["pack"])["scene"])["spawn_id"];
	if (jungle()) return (int64_t)Dictionary(state["scene"])["spawn_id"];
	return -1;
}

int64_t MaMission::exit_id() const {
	if (map == "hulk_mid") return (int64_t)Dictionary(Dictionary(state["pack"])["scene"])["exit_id"];
	if (city()) return (int64_t)Dictionary(state["scene"])["portal_id"];
	if (forest()) return (int64_t)Dictionary(Dictionary(state["pack"])["scene"])["portal_id"];
	if (map == "jungle_mid") return (int64_t)Array(Dictionary(state["scene"])["doors"])[1];
	if (map == "jungle_boss") return (int64_t)Dictionary(state["scene"])["portal"];
	return -1;
}

Array MaMission::boss_ids() const {
	Array out;
	if (map == "hulk_mid") {
		Array spawns = Dictionary(Dictionary(state["pack"])["scene"])["boss_spawns"];
		for (int64_t i = 0; i < spawns.size(); i++) out.push_back((int64_t)Dictionary(spawns[i])["id"]);
	} else if (forest()) {
		out.push_back((int64_t)Dictionary(Dictionary(state["pack"])["scene"])["boss_id"]);
	} else if (map == "jungle_mid") {
		out.push_back((int64_t)Dictionary(state["scene"])["mouth"]);
	}
	return out;
}

Array MaMission::dynamic_ids() const {
	Array out;
	if (map == "hulk_mid") {
		out = Dictionary(state["traps"]).keys();
		Dictionary scene = Dictionary(state["pack"])["scene"];
		out.push_back((int64_t)scene["entry_id"]);
		out.push_back((int64_t)scene["exit_id"]);
	} else if (city()) {
		Dictionary scene = state["scene"];
		out.push_back((int64_t)scene["portal_id"]);
		out.append_array(scene["sentry_ids"]);
		out.append_array(scene["cargo_ids"]);
	} else if (forest()) {
		Dictionary scene = Dictionary(state["pack"])["scene"];
		out.push_back(scene["gate_id"]);
		out.push_back(scene["portal_id"]);
		out.push_back(scene["boss_id"]);
		out.append_array(scene.get("spawner_ids", Array()));
	} else if (map == "jungle_mid") {
		Dictionary scene = state["scene"];
		out.push_back((int64_t)scene["base"]);
		out.push_back((int64_t)scene["mouth"]);
		out.push_back((int64_t)scene["head"]);
		out.append_array(scene["segments"]);
		out.append_array(scene["doors"]);
	} else if (map == "jungle_boss") {
		Dictionary boss = state["boss"];
		out = Array(boss["parts"]).duplicate();
		out.push_back((int64_t)boss["tell"]);
		out.push_back((int64_t)Dictionary(state["scene"])["portal"]);
	}
	return out;
}

Variant MaMission::chest_feet() const {
	if (map == "hulk_mid") return Vector2(278528, 188416) / 512.0;
	if (map == "jungle_mid") {
		Array mouth = state["mouth_position"];
		if (mouth.size() < 2) return Vector2(INFINITY, INFINITY);
		return Vector2((real_t)((double)mouth[0] + 12288.0), (real_t)((double)mouth[1] + 24576.0)) / 512.0;
	}
	return Variant();
}

Array MaMission::current_targets() const {
	CityController *c = Object::cast_to<CityController>(controller.ptr());
	if (c != nullptr) return c->current_targets();
	if (map == "jungle_boss") {
		// the eye worms while it sleeps, then the boss
		JungleBossController *b = Object::cast_to<JungleBossController>(controller.ptr());
		Dictionary actors = state["actors"];
		if (b == nullptr || b->get_state() == "dormant") {
			Array out;
			Array heads = state["initial_worm_heads"];
			for (int64_t i = 0; i < heads.size(); i++) {
				if (actors.has((int64_t)heads[i])) out.push_back((int64_t)heads[i]);
			}
			return out;
		}
		Array out;
		out.push_back((int64_t)Dictionary(state["boss"])["head"]);
		return out;
	}
	return Array();
}

// ---------------------------------------------------------------- events

void MaMission::apply_all(const Variant &events) {
	if (events.get_type() != Variant::ARRAY) return;
	Array list = events;
	for (int64_t i = 0; i < list.size(); i++) {
		if (list[i].get_type() == Variant::DICTIONARY) apply(list[i]);
	}
}

void MaMission::apply(const Dictionary &e) {
	// apply_extra: the map's own events (MissionExtras), [handled, effects]
	Variant answer;
	if (map == "city_mid" || map == "city_boss") answer = extras->city_extra(state, e);
	else if (map == "forest_mid" || map == "forest_boss") answer = extras->forest_extra(state, e);
	if (answer.get_type() == Variant::ARRAY) {
		Array a = answer;
		add(a[1]);
		if ((bool)a[0]) return;
	} else if (map.begins_with("city") || map.begins_with("forest")) {
		ERR_PRINT("MaMission: an event of the wrong shape, left (the script would stop on it)");
		return;
	}
	apply_generic(e);
}

// MissionAdapter._apply_script; an event the script would stop on (a field
// of the wrong type) is left, with an error line
void MaMission::apply_generic(const Dictionary &e) {
	String kind = e.get("kind", "");
	int64_t oid = e.get("id", 0);
	Dictionary created = state["created"];
	Dictionary retired = state["retired"];
	if (kind == "props") {
		Array f = fx(SET_PROPS);
		f.push_back(oid);
		f.push_back(e["values"]);
		effects.push_back(f);
	} else if (kind == "anim") {
		Array f = fx(ANIM);
		f.push_back(oid);
		f.push_back((int64_t)e["anim"]);
		f.push_back((int64_t)std::round((double)e["duration"] * 1000.0));
		effects.push_back(f);
	} else if (kind == "sound") {
		Array f = fx(SOUND);
		f.push_back(oid);
		f.push_back(String(e["name"]));
		effects.push_back(f);
	} else if (kind == "shake") {
		Array f = fx(SHAKE);
		f.push_back((int64_t)e.get("magnitude", 0));
		f.push_back((int64_t)std::round((double)e.get("duration", 0)));
		effects.push_back(f);
	} else if (kind == "move") {
		Array pos = e["pos"];
		Array f = fx(MOVE_TO);
		f.push_back(oid);
		f.push_back((double)pos[0]);
		f.push_back((double)pos[1]);
		f.push_back((int64_t)50);
		effects.push_back(f);
	} else if (kind == "create") {
		Dictionary a = e["actor"];
		Dictionary p = templ(String(a["vid"]));
		Array pos2 = a["pos"];
		p["xmp"] = (int64_t)std::round((double)pos2[0] * CLIENT);
		p["ymp"] = (int64_t)std::round((double)pos2[1] * CLIENT);
		p["facing"] = (int64_t)a.get("facing", 0);
		p["pose"] = (int64_t)a.get("pose", 1);
		if (!is_nil(a.get("hp", Variant()))) p["hitpoints"] = (int64_t)a["hp"];
		if (String(a.get("kind", "")) == "fx") {
			p["draw"] = true;
			p["facing"] = (int64_t)270;
		}
		created[(int64_t)a["id"]] = true;
		Array f = fx(CREATE);
		f.push_back((int64_t)a["id"]);
		f.push_back(p);
		effects.push_back(f);
	} else if (kind == "remove") {
		Dictionary a2 = e["actor"];
		int64_t rid = a2["id"];
		if (retired.has(rid)) return;
		retired[rid] = true;
		Array f = fx(DESTROY);
		f.push_back(rid);
		f.push_back(reason_code(String(e.get("reason", "INTERNAL"))));
		effects.push_back(f);
	} else if (kind == "retire_small") {
		retired[oid] = true;
		Array f = fx(DESTROY);
		f.push_back(oid);
		f.push_back((int64_t)1);
		effects.push_back(f);
	} else if (kind == "victory") {
		state["phase"] = "done";
		effects.push_back(fx(VICTORY));
	}
}

// ---------------------------------------------------------------- hulk_mid

// HulkMidMission._init and objects(): Pack._init's tables, the roll, then
// HulkRoom.setup (objects() past the roll)
Array MaMission::open_hulk(const Dictionary &tables) {
	Dictionary pack;
	pack["scene"] = HulkRoom::ints(tables.get("scene", Dictionary()));
	pack["templates"] = HulkRoom::ints(tables.get("templates", Dictionary()));
	pack["entities"] = HulkRoom::ints(tables.get("entities", Dictionary()));
	pack["dynamic_templates"] = HulkRoom::ints(tables.get("dynamic-templates", Dictionary()));
	state["pack"] = pack;
	state["dynamic_templates"] = pack["dynamic_templates"];
	state["objects_mp"] = Dictionary();
	state["traps"] = Dictionary();
	state["actors"] = Dictionary();
	state["fans"] = Dictionary();
	state["fixed_solids"] = Array();
	state["tick_solids"] = Array();
	state["room_time"] = 0.0;
	state["next_id"] = (int64_t)1000;
	state["bootstrapped"] = false;
	Dictionary counts;
	counts["lasers"] = (int64_t)0;
	counts["minis"] = (int64_t)0;
	counts["trails"] = (int64_t)0;
	state["counts"] = counts;
	state["_bounds_mp"] = Rect2();
	Array rolled = HulkPack::rolled_objects(pack["scene"], pack["templates"], pack["entities"], seed);
	state["objects_mp"] = rolled[0];
	state["traps"] = rolled[1];
	Variant out = hulk_room->setup(state);
	if (out.get_type() != Variant::ARRAY) {
		ERR_PRINT("MaMission: hulk_mid's tables are not a room (HulkRoom.setup refused them)");
		return Array();
	}
	return out;
}

// HulkMidMission.step: the players as the room sees them, the bootstrap
// (the controller, the Seekers), then the room's step
void MaMission::step_hulk(double dt, const Dictionary &players) {
	Dictionary plist;
	Array keys = players.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary row;
		row["center"] = Dictionary(players[keys[i]])["center"];
		row["alive"] = true;
		plist[keys[i]] = row;
	}
	if (!(bool)state["bootstrapped"] && !plist.is_empty()) {
		Ref<HulkController> c;
		c.instantiate();
		Dictionary pack = state["pack"];
		Dictionary view;
		view["entities"] = pack["entities"];
		view["scene"] = pack["scene"];
		c->setup(view, seed);
		controller = Ref<RefCounted>(c.ptr());
		state["phase"] = "fighting";
		state["bootstrapped"] = true;
		Variant made = hulk_room->bootstrap(state, c.ptr());
		if (made.get_type() == Variant::ARRAY) add(made);
	}
	if (!controller.is_valid()) return;
	Variant made = hulk_room->room_step(state, controller.ptr(), plist, dt);
	if (made.get_type() == Variant::ARRAY) add(made);
}

// ---------------------------------------------------------------- city

// CityMission._init and objects(): the tables (r4's own, or the normal
// Vanquished's numbers over them), the terrain's solids and ledges, the
// controller, the objects from the templates
Array MaMission::open_city(const Dictionary &tables, const Dictionary &options) {
	state["kind"] = map == "city_boss" ? "boss" : "mid";
	state["scene"] = HulkRoom::ints(tables.get("scene", Dictionary()));
	state["entities"] = tables.get("entities", Dictionary());
	state["templates"] = HulkRoom::ints(tables.get("templates", Dictionary()));
	state["dynamic_templates"] = HulkRoom::ints(tables.get("dynamic-templates", Dictionary()));
	state["emitters"] = tables.get("emitters", Dictionary());
	state["solids"] = Array();
	state["ledges"] = Array();
	state["bootstrapped"] = false;
	state["normal_rules"] = options.get("normal_rules", Dictionary());
	if (extras->city_normal_rules(state).get_type() == Variant::NIL || extras->city_solids(state).get_type() == Variant::NIL) {
		ERR_PRINT("MaMission: the city's tables are not a room (MissionExtras refused them)");
		return Array();
	}
	Ref<CityController> c;
	c.instantiate();
	c->setup(state, seed);
	controller = Ref<RefCounted>(c.ptr());
	Variant rows = WorldRoomData::template_rows(state["templates"]);
	return rows.get_type() == Variant::ARRAY ? Array(rows) : Array();
}

// ---------------------------------------------------------------- forest

// ForestMission._init and objects(): Pack._init (the tables, ForestPack's
// seeded room, its solids), the controller, the objects from the templates
Array MaMission::open_forest(const Dictionary &tables) {
	String kind = map == "forest_boss" ? "boss" : "mid";
	state["kind"] = kind;
	Dictionary pack;
	pack["kind"] = kind;
	pack["entities"] = HulkRoom::ints(tables.get("entities", Dictionary()));
	pack["dynamic_templates"] = HulkRoom::ints(tables.get("dynamic-templates", Dictionary()));
	Dictionary built = ForestPack::generate(kind, seed, pack["dynamic_templates"]);
	pack["templates"] = built["templates"];
	pack["scene"] = built["scene"];
	pack["_next_id"] = (int64_t)built["next_id"];
	pack["solids"] = Dictionary(pack["scene"])["collision_solids"];
	pack["surfaces"] = pack["solids"];
	state["pack"] = pack;
	state["dynamic_templates"] = pack["dynamic_templates"];
	state["native_expiry"] = Dictionary();
	Ref<ForestController> c;
	c.instantiate();
	c->setup(pack, seed);
	controller = Ref<RefCounted>(c.ptr());
	Variant rows = WorldRoomData::template_rows(pack["templates"]);
	return rows.get_type() == Variant::ARRAY ? Array(rows) : Array();
}

// ---------------------------------------------------------------- the Elite Strands

// JungleMidMission / JungleBossMission _init and objects(): JungleRoom's
// fields, the tables, the fauna roll (JunglePack), the objects in id order
Array MaMission::open_jungle(const Dictionary &tables, const Dictionary &world) {
	bool mid = map == "jungle_mid";
	rng->set_seed(seed);
	state["rng"] = Variant(rng.ptr());
	state["fauna"] = mid ? ma_jungle_mid_fauna() : ma_jungle_boss_fauna();
	state["actors"] = Dictionary();
	state["room_time"] = 0.0;
	Dictionary counts;
	for (const char *k : { "spawns", "pods", "hoppers", "hives", "shots", "cap_skips", "lifetime", "wall_hits",
				 "pincer_slashes", "native_damage", "native_destroy" }) {
		counts[k] = (int64_t)0;
	}
	state["counts"] = counts;
	state["platforms"] = Array();
	state["protected_platforms"] = Dictionary();
	state["solids"] = Array();
	state["bounds"] = Array();
	state["pit_y"] = 0.0;
	state["pincer_pairs"] = Array();
	state["pincer_timers"] = Dictionary();
	state["_pincer_at"] = 0.0;
	state["_pincer_last"] = 0.0;
	state["_next_id"] = (int64_t)0;
	state["_players"] = Array();
	state["prepared"] = false;
	Dictionary run_objects;
	if (mid) {
		state["scene"] = HulkRoom::ints(tables.get("scene", Dictionary()));
		state["entities"] = tables.get("entities", Dictionary());
		state["templates"] = HulkRoom::ints(tables.get("templates", Dictionary()));
		state["dynamic"] = HulkRoom::ints(tables.get("dynamic-templates", Dictionary()));
		state["dynamic_templates"] = state["dynamic"];
		state["mouth_id"] = (int64_t)0;
		state["mouth_position"] = Array();
		state["base_position"] = Array();
		state["rest_mouth"] = Array();
		state["worm_motion"] = Variant();
		Array velocity;
		velocity.push_back(0.0);
		velocity.push_back(0.0);
		state["worm_velocity"] = velocity;
		state["motion_decision"] = std::numeric_limits<double>::infinity();
		Dictionary rolled = JunglePack::mid_roll(state["scene"], state["entities"], state["templates"], state["dynamic"],
				seed, ma_jungle_mid_rolled_vids());
		run_objects = rolled["run_objects"];
		state["run_objects"] = run_objects;
		state["protected_platforms"] = rolled["protected_platforms"];
		state["pack_pincers"] = rolled["pack_pincers"];
		state["pushers"] = rolled["pushers"];
		state["pack_hives"] = rolled["pack_hives"];
		state["pack_skitters"] = rolled["pack_skitters"];
	} else {
		state["scene"] = HulkRoom::ints(tables.get("scene", Dictionary()));
		state["templates"] = HulkRoom::ints(tables.get("templates", Dictionary()));
		state["P"] = ma_jungle_boss_p();
		Dictionary scene = state["scene"];
		state["boss"] = scene["boss"];
		Dictionary offsets;
		Dictionary chain = scene["chain_offsets_mp"];
		Array ck = chain.keys();
		for (int64_t i = 0; i < ck.size(); i++) offsets[String(ck[i]).to_int()] = chain[ck[i]];
		state["offsets"] = offsets;
		state["queue"] = Array();
		state["sequence"] = (int64_t)0;
		state["boss_hp"] = 0.0;
		state["_boss_hp_at"] = 0.0;
		state["_pass_platforms"] = Variant();
		state["initial_worm_heads"] = Array();
		state["_death_dir"] = (int64_t)-1;
		Variant items = WorldRoomData::object_rows(world.get("objects", Array()));
		Dictionary rolled = JunglePack::boss_roll(items.get_type() == Variant::ARRAY ? Array(items) : Array(),
				state["templates"], state["P"], state["fauna"], seed, ma_jungle_boss_room_vids());
		run_objects = rolled["run_objects"];
		state["run_objects"] = run_objects;
		state["run_pincers"] = rolled["run_pincers"];
		state["run_hives"] = rolled["run_hives"];
		state["run_skitters"] = rolled["run_skitters"];
		state["run_worms"] = rolled["run_worms"];
	}
	Array ids = run_objects.keys();
	ids.sort();
	Array out;
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary row;
		row["id"] = (int64_t)ids[i];
		row["props"] = WorldRoomData::with_defaults(Dictionary(run_objects[ids[i]]).duplicate(true));
		out.push_back(row);
	}
	return out;
}

// JungleRoom._refresh_players: each player's hurt box (PlayerHurt.box, px) as
// r4's participant in mPixel
void MaMission::jungle_players(const Dictionary &players) {
	Array list;
	Array keys = players.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant row = players[keys[i]];
		if (row.get_type() != Variant::DICTIONARY) continue;
		Variant bv = Dictionary(row).get("box", Variant());
		if (bv.get_type() != Variant::RECT2) continue;
		Rect2 box = bv;
		Vector2 c = box.get_center();
		Dictionary p;
		p["key"] = keys[i];
		p["xmp"] = (double)box.position.x * 512.0;
		p["ymp"] = (double)box.position.y * 512.0;
		p["wmp"] = (double)box.size.x * 512.0;
		p["hmp"] = (double)box.size.y * 512.0;
		Array center;
		center.push_back((double)c.x * 512.0);
		center.push_back((double)c.y * 512.0);
		p["center"] = center;
		list.push_back(p);
	}
	state["_players"] = list;
}

// JungleMidMission.step / JungleBossMission.step on the native session
void MaMission::step_jungle(double dt, const Dictionary &players) {
	if (map == "jungle_mid") {
		jungle_players(players);
		bool opened = false;
		if (!controller.is_valid() && !Array(state["_players"]).is_empty()) {
			Ref<JungleMidController> c;
			c.instantiate();
			c->setup(state, seed);
			controller = Ref<RefCounted>(c.ptr());
			opened = true;
		}
		Variant made = jungle_room->mid_step(state, controller.ptr(), dt, opened);
		if (made.get_type() == Variant::ARRAY) add(made);
		else ERR_PRINT("MaMission: JungleRoomNative.mid_step refused its controller");
		return;
	}
	if (!(bool)state["prepared"]) {
		Variant made = jungle_room->boss_prepare(state);
		if (made.get_type() == Variant::ARRAY) add(made);
	}
	jungle_players(players);
	if (!controller.is_valid() && !Array(state["_players"]).is_empty()) {
		Ref<JungleBossController> c;
		c.instantiate();
		c->setup(state, seed);
		Dictionary worms;
		Array heads = state["initial_worm_heads"];
		for (int64_t i = 0; i < heads.size(); i++) worms[(int64_t)heads[i]] = true;
		c->set_worms(worms);
		controller = Ref<RefCounted>(c.ptr());
		state["room_time"] = 0.0;
		state["phase"] = "dormant";
	}
	JungleBossController *b = Object::cast_to<JungleBossController>(controller.ptr());
	if (b == nullptr) return;
	Variant made = jungle_room->boss_step(state, b, dt);
	if (made.get_type() == Variant::ARRAY) add(made);
	else ERR_PRINT("MaMission: JungleRoomNative.boss_step refused its controller");
	sync_boss_guard();
	String phase = get_phase();
	if (phase != "defeated" && phase != "done" && b->get_state() != "dormant") state["phase"] = b->get_state();
}

// JungleBossMission._sync_boss_guard: whether the boss refuses its hits now
// (BossGuard: boss_guard.gd / fullrun_boss_guard.h), on its parts
void MaMission::sync_boss_guard() {
	JungleBossController *b = Object::cast_to<JungleBossController>(controller.ptr());
	if (b == nullptr) return;
	Dictionary actors = state["actors"];
	if (guard_parts.is_empty()) {
		Array parts = Dictionary(state["boss"]).get("parts", Array());
		for (int64_t i = 0; i < parts.size(); i++) {
			int64_t o = parts[i];
			if (actors.has(o) && !(bool)Dictionary(Dictionary(actors[o])["props"]).get("invulnerable", false)) {
				guard_parts.push_back(parts[i]);
			}
		}
	}
	bool refusing = false;
	String phase = get_phase();
	if (phase != "defeated" && phase != "done" && b->get_state() != "defeated") {
		int64_t ph = b->get_phase();
		int64_t index = ph - 1 < 0 ? 0 : (ph - 1 > 3 ? 3 : ph - 1);
		double required = Array(Dictionary(state["P"])["PHASE_POOLS"])[index];
		bool spent = b->get_phase_damage() + 1e-9 >= required;
		bool damageable = b->get_state() != "dormant";
		bool advances = ph == 4 && b->get_kill_unlocked();
		refusing = !damageable || (spent && !advances);
	}
	Array f = fx(GUARD);
	f.push_back(guard_parts.duplicate());
	f.push_back(refusing);
	effects.push_back(f);
}
