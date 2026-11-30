#include "ma_jungle_room.h"
#include "ma_fields.h"

#include "ma_hulk_room.h"
#include "ma_jungle_pack.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/templates/sort_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <initializer_list>
#include <limits>
#include <vector>

using namespace godot;

// Every function below is the GDScript function of the same name in
// jungle_common.gd (JungleRoom) or jungle_mid.gd (JungleMidMission, Orbit),
// statement for statement; the WorldHost calls are effects, in order.

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double TAU = 6.2831853071795864769252867666;
constexpr int64_t DESTROY_INTERNAL = 1;
constexpr int64_t DESTROY_HITPOINTS = 2;
constexpr int64_t DESTROY_LIFETIME = 6;

// sin and cos kept apart (see ma_city_controller.cpp: no fused sincos)
double (*volatile libm_sin)(double) = ::sin;
double (*volatile libm_cos)(double) = ::cos;
inline double gsin(double x) { return libm_sin(x); }
inline double gcos(double x) { return libm_cos(x); }

inline double maxf(double a, double b) { return a > b ? a : b; }
inline double minf(double a, double b) { return a < b ? a : b; }
inline int64_t maxi(int64_t a, int64_t b) { return a > b ? a : b; }
inline int64_t roundi(double x) { return (int64_t)std::round(x); }
inline int64_t ceili(double x) { return (int64_t)std::ceil(x); }
inline bool is_nil(const Variant &v) { return v.get_type() == Variant::NIL; }
inline double el(const Variant &array, int64_t i) { return (double)Array(array)[i]; }
inline Array AR(const Variant &v) { return v; }
inline Dictionary DI(const Variant &v) { return v; }
inline Array arr2(const Variant &a, const Variant &b) {
	Array r;
	r.push_back(a);
	r.push_back(b);
	return r;
}
inline Dictionary d1(const char *k, const Variant &v) {
	Dictionary d;
	d[k] = v;
	return d;
}
inline Dictionary d2(const char *k1, const Variant &v1, const char *k2, const Variant &v2) {
	Dictionary d;
	d[k1] = v1;
	d[k2] = v2;
	return d;
}
inline bool one_of(const String &k, std::initializer_list<const char *> names) {
	for (const char *n : names) {
		if (k == n) return true;
	}
	return false;
}
inline double vlen(double x, double y) { return Vector2((real_t)x, (real_t)y).length(); }
inline String species_of(const Dictionary &row) {
	Variant ai = row["ai"];
	return ai.get_type() == Variant::DICTIONARY ? String(DI(ai).get("species", "")) : String();
}
// JungleRoom.slab_key
String slab_key(const Array &p) {
	return String::num_int64((int64_t)p[0]) + "," + String::num_int64((int64_t)p[1]) + "," +
			String::num_int64((int64_t)p[2]) + "," + String::num_int64((int64_t)p[3]);
}

} // namespace

// ================================================================ Orbit

void JungleOrbit::_bind_methods() {
	ClassDB::bind_method(D_METHOD("fields"), &JungleOrbit::fields);
}

void JungleOrbit::setup(int64_t member, int64_t wave, double born, const Dictionary &config) {
	sign = wave % 2 == 1 ? -1.0 : 1.0;
	period = config["initial_period_ms"];
	phase = Math::fposmod((double)(member + 1) / 5.0, 1.0);
	hold_until = born + (double)config["birth_hold_s"];
	step_mp = config["step_mp"];
	speed_mp_s = config["radial_speed_mp_s"];
	period_factor = config["period_factor"];
}

bool JungleOrbit::advance(double start, double end) {
	bool changed = start < hold_until && hold_until <= end;
	double cursor = start;
	while (cursor < end - 1e-10) {
		if (cursor < hold_until) {
			double held = minf(end, hold_until) - cursor;
			phase = Math::fposmod(phase + held * 1000.0 / (double)period, 1.0);
			cursor += held;
			continue;
		}
		double distance = (double)(completed + 1) * step_mp - radius;
		bool growth = completed < target;
		double seconds = growth ? minf(end - cursor, distance / speed_mp_s) : end - cursor;
		phase = Math::fposmod(phase + seconds * 1000.0 / (double)period, 1.0);
		if (growth) radius += speed_mp_s * seconds;
		cursor += seconds;
		if (growth && distance <= speed_mp_s * seconds + 1e-6) {
			completed += 1;
			radius = (double)completed * step_mp;
			period = (int64_t)((double)period * period_factor);
			changed = true;
		}
	}
	return changed;
}

Dictionary JungleOrbit::wire(int64_t parent, double at) const {
	Dictionary ellipse;
	ellipse["xmp"] = (int64_t)4096;
	ellipse["ymp"] = (int64_t)4096;
	ellipse["radiusamp"] = roundi(radius) * (int64_t)sign;
	ellipse["radiusbmp"] = roundi(radius);
	ellipse["period"] = period;
	ellipse["pos"] = roundi(phase * (double)period) % period;
	if (growing(at)) {
		ellipse["ravel"] = (int64_t)sign * roundi(speed_mp_s / 1000.0);
		ellipse["rbvel"] = roundi(speed_mp_s / 1000.0);
	}
	Dictionary out;
	out["relativeto"] = d1("objid", parent);
	out["elliptical"] = ellipse;
	return out;
}

Array JungleOrbit::position(const Array &mouth) const {
	double angle = phase * TAU;
	return arr2((double)mouth[0] + 4096.0 + sign * radius * gcos(angle), (double)mouth[1] + 4096.0 + radius * gsin(angle));
}

void JungleOrbit::load(const Dictionary &f) {
	sign = f["sign"];
	radius = f["radius"];
	completed = f["completed"];
	target = f["target"];
	period = f["period"];
	phase = f["phase"];
	hold_until = f["hold_until"];
	step_mp = f["step_mp"];
	speed_mp_s = f["speed_mp_s"];
	period_factor = f["period_factor"];
}

Dictionary JungleOrbit::fields() const {
	Dictionary d;
	d["sign"] = sign;
	d["radius"] = radius;
	d["completed"] = completed;
	d["target"] = target;
	d["period"] = period;
	d["phase"] = phase;
	d["hold_until"] = hold_until;
	d["step_mp"] = step_mp;
	d["speed_mp_s"] = speed_mp_s;
	d["period_factor"] = period_factor;
	return d;
}

// ================================================================ the room

namespace {

struct Room {
	Variant m;
	Ref<RandomNumberGenerator> rng;
	Ref<MissionKernel> kernel;
	// moves one row's orbit at a time (rows hold the fields)
	Ref<JungleOrbit> orbit_tmp;
	Dictionary actors, counts, protected_platforms, pincer_timers, retired, created, fauna;
	Array platforms, solids, bounds, pincer_pairs, players;
	double room_time = 0.0, pit_y = 0.0, pincer_at = 0.0, pincer_last = 0.0;
	int64_t next_id = 0;
	String phase, map_id;
	bool has_host = false;
	Array effects;

	virtual ~Room() {}

	virtual void load(const Variant &mission) {
		m = mission;
		rng = Ref<RandomNumberGenerator>(Object::cast_to<RandomNumberGenerator>((Object *)ma::field(mission, "rng")));
		kernel.instantiate();
		orbit_tmp.instantiate();
		actors = ma::field(mission, "actors");
		counts = ma::field(mission, "counts");
		protected_platforms = ma::field(mission, "protected_platforms");
		pincer_timers = ma::field(mission, "pincer_timers");
		retired = ma::field(mission, "retired");
		created = ma::field(mission, "created");
		fauna = ma::field(mission, "fauna");
		platforms = ma::field(mission, "platforms");
		solids = ma::field(mission, "solids");
		bounds = ma::field(mission, "bounds");
		pincer_pairs = ma::field(mission, "pincer_pairs");
		players = ma::field(mission, "_players");
		room_time = ma::field(mission, "room_time");
		pit_y = ma::field(mission, "pit_y");
		pincer_at = ma::field(mission, "_pincer_at");
		pincer_last = ma::field(mission, "_pincer_last");
		next_id = ma::field(mission, "_next_id");
		phase = ma::field(mission, "phase");
		map_id = ma::field(mission, "map_id");
		has_host = ma::present(ma::field(mission, "_host"));
	}
	virtual void save() {
		ma::set_field(m, "platforms", platforms);
		ma::set_field(m, "solids", solids);
		ma::set_field(m, "bounds", bounds);
		ma::set_field(m, "pincer_pairs", pincer_pairs);
		ma::set_field(m, "room_time", room_time);
		ma::set_field(m, "pit_y", pit_y);
		ma::set_field(m, "_pincer_at", pincer_at);
		ma::set_field(m, "_pincer_last", pincer_last);
		ma::set_field(m, "_next_id", next_id);
		ma::set_field(m, "phase", phase);
	}

	double fz(const char *key) const { return (double)fauna[key]; }

	// ------------------------------------------------------------ wire
	void w_create(int64_t oid, const Dictionary &props) {
		created[oid] = true;
		if (!has_host) return;
		Dictionary p = HulkRoom::ints(props.duplicate(true));
		static const char *const keys[] = { "draw", "decorate", "boundsworld", "knockback", "removetype", "pose", "isinternal" };
		const Variant values[] = { true, true, true, true, (int64_t)1, (int64_t)1, false };
		for (int i = 0; i < 7; i++) {
			if (!p.has(keys[i])) p[keys[i]] = values[i];
		}
		Array e;
		e.push_back((int64_t)JungleRoomNative::CREATE);
		e.push_back(oid);
		e.push_back(p);
		effects.push_back(e);
	}
	void w_props(int64_t oid, const Dictionary &values) {
		if (!has_host) return;
		Array e;
		e.push_back((int64_t)JungleRoomNative::SET_PROPS);
		e.push_back(oid);
		e.push_back(values);
		effects.push_back(e);
	}
	void w_move(int64_t oid, double x, double y, int64_t dt_ms) {
		if (!has_host) return;
		Array e;
		e.push_back((int64_t)JungleRoomNative::MOVE_TO_MP);
		e.push_back(oid);
		e.push_back(x);
		e.push_back(y);
		e.push_back(dt_ms);
		effects.push_back(e);
	}
	void w_anim(int64_t oid, int64_t anim_id, int64_t ms) {
		if (!has_host) return;
		Array e;
		e.push_back((int64_t)JungleRoomNative::ANIM);
		e.push_back(oid);
		e.push_back(anim_id);
		e.push_back(ms);
		effects.push_back(e);
	}
	void w_sound(int64_t oid, const String &name) {
		if (!has_host) return;
		Array e;
		e.push_back((int64_t)JungleRoomNative::SOUND);
		e.push_back(oid);
		e.push_back(name);
		effects.push_back(e);
	}

	// ------------------------------------------------------------ players
	Variant target_player(double ox, double oy) const {
		Variant best;
		double bd = INF;
		for (int64_t i = 0; i < players.size(); i++) {
			Dictionary p = players[i];
			Array c = p["center"];
			double d = vlen((double)c[0] - ox, (double)c[1] - oy);
			if (d < bd) {
				bd = d;
				best = p;
			}
		}
		return best;
	}
	Array player_center(const Variant &origin) const {
		Variant player;
		if (!is_nil(origin)) {
			player = target_player(el(origin, 0), el(origin, 1));
		} else if (!players.is_empty()) {
			player = players[0];
		}
		if (is_nil(player)) return arr2(0.0, 0.0);
		Array c = DI(player)["center"];
		return arr2((double)c[0], (double)c[1]);
	}

	// ------------------------------------------------------------ actors
	Dictionary add_actor(int64_t objid, const Dictionary &props, double at, const char *kind, const Variant &hp,
			const Variant &ai, const Array &vel, const Array &accel, const Variant &parent) {
		double x = props.get("xmp", 0);
		double y = props.get("ymp", 0);
		Dictionary row;
		row["objid"] = objid;
		row["props"] = props.duplicate(true);
		row["kind"] = String(kind);
		row["start"] = arr2(x, y);
		row["epoch"] = at;
		Variant move = props.get("move", Variant());
		row["move"] = move.get_type() == Variant::DICTIONARY ? Variant(Dictionary(props.get("move", Dictionary())).duplicate(true))
															  : Variant(Dictionary());
		row["hp"] = hp;
		row["ai"] = ai;
		row["vid"] = String(props.get("vid", ""));
		row["npc"] = String(kind) == "npc";
		row["parent"] = parent;
		row["pos"] = arr2(x, y);
		row["vel"] = arr2((double)vel[0], (double)vel[1]);
		row["accel"] = arr2((double)accel[0], (double)accel[1]);
		row["sent"] = arr2(x, y);
		row["sent_at"] = at;
		row["send_at"] = at;
		row["expire"] = Variant();
		row["facing"] = props.get("facing", 0);
		row["tick_s"] = 0.0;
		actors[objid] = row;
		return row;
	}

	virtual void sync_actor(Dictionary row, double at, const Variant &interval) {
		Array mv = kernel->sync_actor(row, at, interval);
		if (!mv.is_empty()) w_move((int64_t)row["objid"], mv[0], mv[1], mv[2]);
	}

	void retire(int64_t objid, int64_t reason, double at, bool native = false) {
		if (!actors.has(objid)) return;
		Dictionary row = actors[objid];
		actors.erase(objid);
		retired[objid] = true;
		String species = species_of(row);
		if (row["kind"] == Variant("npc") && species != "hopper" && reason == DESTROY_HITPOINTS && has_host) {
			Dictionary p = row["props"];
			Array pos = row["pos"];
			Array e;
			e.push_back((int64_t)JungleRoomNative::DROP_SUPPLY);
			e.push_back(map_id);
			e.push_back(Vector2((real_t)(((double)pos[0] + (double)p.get("wmp", 0) / 2.0) / 256.0),
					(real_t)(((double)pos[1] + (double)p.get("hmp", 0) / 2.0) / 256.0)));
			effects.push_back(e);
		}
		if (!native && has_host) {
			Array e;
			e.push_back((int64_t)JungleRoomNative::DESTROY);
			e.push_back(objid);
			e.push_back(reason);
			effects.push_back(e);
		}
	}

	int64_t next_objid() { return ++next_id; }

	int64_t create(const String &vid, const Dictionary &props, double at, const char *kind, const Variant &hp,
			const Variant &ai, const Array &vel, const Array &accel, const Variant &parent) {
		int64_t objid = next_objid();
		Dictionary full = props.duplicate(true);
		full["vid"] = vid;
		if (!full.has("ownertype")) full["ownertype"] = (int64_t)2;
		add_actor(objid, full, at, kind, hp, ai, vel, accel, parent);
		w_create(objid, full);
		counts["spawns"] = (int64_t)counts["spawns"] + 1;
		return objid;
	}
	int64_t create(const String &vid, const Dictionary &props, double at, const char *kind = "npc",
			const Variant &hp = Variant(), const Variant &ai = Variant()) {
		return create(vid, props, at, kind, hp, ai, arr2(0.0, 0.0), arr2(0.0, 0.0), Variant());
	}

	void activate_hive(int64_t objid, int64_t hp) {
		if (!actors.has(objid)) return;
		Dictionary row = actors[objid];
		row["kind"] = "npc";
		row["npc"] = true;
		row["hp"] = hp;
		Dictionary ai;
		ai["species"] = "hive";
		ai["next_toss"] = room_time + rng->randf_range(1.0, 3.0);
		row["ai"] = ai;
	}

	void activate_skitter(int64_t objid) {
		if (!actors.has(objid)) return;
		Dictionary row = actors[objid];
		row["kind"] = "npc";
		row["npc"] = true;
		Variant hp = DI(row["props"]).get("hitpoints", Variant());
		row["hp"] = !is_nil(hp) && (int64_t)hp != 0 ? (int64_t)hp : (int64_t)fauna["SKITTER_HP"];
		double w = DI(row["props"]).get("wmp", 15360);
		double h = DI(row["props"]).get("hmp", 12288);
		Dictionary ai;
		ai["species"] = "skitter";
		ai["dir"] = (int64_t)1;
		ai["active"] = false;
		Variant platform = platform_of(el(row["pos"], 0) + w / 2.0, el(row["pos"], 1) + h / 2.0, 80000.0);
		if (!is_nil(platform)) {
			ai["platform"] = platform;
			Array corners = this->corners(platform);
			row["pos"] = arr2(maxf(el(corners[1], 0), minf(el(corners[0], 0), el(row["pos"], 0))), el(corners[0], 1));
			ai["corner"] = (int64_t)1;
		}
		row["ai"] = ai;
	}

	Array corners(const Array &platform) const {
		double px = platform[0];
		double py = platform[1];
		double pw = platform[2];
		double w = 15360.0;
		double left = px - fz("SKITTER_EDGE_X_MP");
		double right = px + pw - w + fz("SKITTER_EDGE_X_MP");
		double top = py - 12288.0;
		double bottom = py + fz("SKITTER_BOTTOM_MP");
		Array out;
		out.push_back(arr2(right, top));
		out.push_back(arr2(left, top));
		out.push_back(arr2(left, bottom));
		out.push_back(arr2(right, bottom));
		return out;
	}

	virtual Dictionary species_props(const String &) const { return Dictionary(); }

	Dictionary spawn_props(const String &vid) const {
		Dictionary props = Dictionary(DI(fauna["SPAWN_PROPS"]).get(vid, Dictionary())).duplicate(true);
		Dictionary recorded = species_props(vid);
		Array keys = recorded.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (!props.has(keys[i])) props[keys[i]] = recorded[keys[i]];
		}
		props["ownertype"] = (int64_t)2;
		return props;
	}

	int64_t spawn_pod(double at, double x, double y, const Variant &parent) {
		Dictionary props = spawn_props("jungle.skitterp");
		Dictionary changes;
		changes["xmp"] = (int64_t)x;
		changes["ymp"] = (int64_t)y;
		changes["lifetime"] = (int64_t)(fz("SKITTER_POD_LIFETIME_S") * 1000.0);
		props.merge(changes, true);
		Dictionary ai;
		ai["species"] = "pod";
		ai["expire"] = at + fz("SKITTER_POD_LIFETIME_S");
		int64_t objid = create("jungle.skitterp", props, at, "npc", (int64_t)fauna["SKITTER_POD_HP"], ai, arr2(0.0, 0.0),
				arr2(0.0, 0.0), parent);
		w_anim(objid, 1, (int64_t)fauna["POD_CREATE_ANIM_MS"]);
		DI(actors[objid])["expire"] = at + fz("SKITTER_POD_LIFETIME_S");
		counts["pods"] = (int64_t)counts["pods"] + 1;
		return objid;
	}

	int64_t species_count(const String &species) const {
		int64_t n = 0;
		Array values = actors.values();
		for (int64_t i = 0; i < values.size(); i++) {
			if (species_of(values[i]) == species) n += 1;
		}
		return n;
	}

	Variant spawn_hopper(double at, double x, double y, const Variant &hp) {
		int64_t hp_value = is_nil(hp) ? (int64_t)fauna["HOPPER_HP"] : (int64_t)hp;
		if (species_count("hopper") >= (int64_t)fauna["HOPPER_CAP"]) {
			counts["cap_skips"] = (int64_t)counts["cap_skips"] + 1;
			return Variant();
		}
		Dictionary props = spawn_props("jungle.hopper");
		Dictionary changes;
		changes["xmp"] = (int64_t)x;
		changes["ymp"] = (int64_t)y;
		changes["hitpoints"] = hp_value;
		changes["damage"] = (int64_t)0;
		props.merge(changes, true);
		Array delays = fauna["HOPPER_BIRTH_GRAVITY_DELAY_S"];
		Dictionary ai;
		ai["species"] = "hopper";
		ai["vel"] = arr2(0.0, fz("HOPPER_BIRTH_VY_MP_S"));
		ai["birth_delay"] = (double)delays[rng->randi_range(0, delays.size() - 1)];
		ai["birth_arc"] = true;
		ai["grounded"] = false;
		ai["next_decision"] = at;
		ai["dir"] = (int64_t)(rng->randi_range(0, 1) == 0 ? -1 : 1);
		int64_t objid = create("jungle.hopper", props, at, "npc", hp_value, ai);
		w_props(objid, d1("POSE", (int64_t)3));
		w_sound(objid, "jungle.hopperspawn");
		counts["hoppers"] = (int64_t)counts["hoppers"] + 1;
		return objid;
	}

	Variant spawn_hive(double at, double x, double y) {
		if (species_count("hive") >= (int64_t)fauna["HIVE_CAP"]) {
			counts["cap_skips"] = (int64_t)counts["cap_skips"] + 1;
			return Variant();
		}
		Dictionary props = spawn_props("jungle.hopperhive");
		Dictionary changes;
		changes["xmp"] = (int64_t)x;
		changes["ymp"] = (int64_t)y;
		changes["hitpoints"] = (int64_t)fauna["HIVE_SMALL_HP"];
		props.merge(changes, true);
		int64_t objid = create("jungle.hopperhive", props, at, "npc", (int64_t)fauna["HIVE_SMALL_HP"]);
		activate_hive(objid, (int64_t)fauna["HIVE_SMALL_HP"]);
		counts["hives"] = (int64_t)counts["hives"] + 1;
		return objid;
	}

	Variant spawn_shot(const String &key, int64_t creator, double at, const Array &position, const Array &vel,
			const Array &accel, const Variant &facing) {
		if (!is_nil(fauna.get("PROJECTILE_CAP", Variant()))) {
			int64_t live = 0;
			Array values = actors.values();
			for (int64_t i = 0; i < values.size(); i++) {
				if (DI(values[i])["kind"] == Variant("projectile")) live += 1;
			}
			if (live >= (int64_t)fauna["PROJECTILE_CAP"]) {
				counts["cap_skips"] = (int64_t)counts["cap_skips"] + 1;
				return Variant();
			}
		}
		Dictionary spec = DI(fauna["SHOTS"])[key];
		Dictionary props = Dictionary(spec["props"]).duplicate(true);
		props["xmp"] = (int64_t)(double)position[0];
		props["ymp"] = (int64_t)(double)position[1];
		double heading = Math::rad_to_deg(std::atan2((double)vel[1], (double)vel[0]));
		props["facing"] = roundi(is_nil(facing) ? heading : (double)facing);
		int64_t objid = create(String(spec["vid"]), props, at, "projectile", Variant(), Variant(), vel, accel, creator);
		Dictionary row = actors[objid];
		row["shot"] = key;
		row["expire"] = at + (double)spec["lifetime_s"];
		row["creator"] = creator;
		row["split_facing"] = props["facing"];
		if ((int64_t)spec.get("children", 0) == 0) w_props(objid, d1("LIFETIME", (int64_t)((double)spec["lifetime_s"] * 1000.0)));
		w_sound(objid, key.begins_with("fireshot") ? "jungle.shotgen" : "jungle.swirlbshoot");
		counts["shots"] = (int64_t)counts["shots"] + 1;
		return objid;
	}

	virtual void npc_tick(Dictionary, double, double) {}

	void step_npcs(double start, double end) {
		double dt = maxf(0.0, end - start);
		Array keys = actors.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant objid = keys[i];
			if (!actors.has(objid)) continue;
			Dictionary row = actors[objid];
			if (row["kind"] != Variant("npc") || retired.has(objid)) continue;
			npc_tick(row, dt, end);
			if (actors.has(objid)) sync_actor(row, end, Variant());
		}
	}

	void skitter_tick(Dictionary row, double dt, double at) {
		Dictionary ai = row["ai"];
		Variant player = target_player(el(row["pos"], 0), el(row["pos"], 1));
		if (!(bool)ai.get("active", false)) {
			if (is_nil(player)) return;
			Array center = DI(player)["center"];
			if (vlen((double)center[0] - el(row["pos"], 0), (double)center[1] - el(row["pos"], 1)) > fz("SKITTER_RANGE_MP")) return;
			ai["active"] = true;
			ai["next_pod"] = at + fz("SKITTER_POD_INTERVAL_S");
		}
		double w = DI(row["props"]).get("wmp", 15360);
		double h = DI(row["props"]).get("hmp", 12288);
		Variant platform = ai.get("platform", Variant());
		if (is_nil(platform) || !kernel->has_slab(platforms, platform)) {
			platform = platform_of(el(row["pos"], 0) + w / 2.0, el(row["pos"], 1) + h / 2.0, 80000.0);
			ai["platform"] = platform;
			if (is_nil(platform)) return;
			int64_t nearest = nearest_corner(platform, row["pos"]);
			Array cs = this->corners(platform);
			row["pos"] = arr2(el(cs[nearest], 0), el(cs[nearest], 1));
			ai["corner"] = (nearest + 1) % 4;
		}
		Array cs = this->corners(platform);
		double remaining = dt;
		while (remaining > 1e-9) {
			int64_t corner = ai.get("corner", 1);
			double tx = el(cs[corner], 0);
			double ty = el(cs[corner], 1);
			double x = el(row["pos"], 0);
			double y = el(row["pos"], 1);
			double dx = tx - x;
			double dy = ty - y;
			double distance = std::sqrt(dx * dx + dy * dy);
			double speed;
			if (corner == 0 || corner == 2) {
				speed = std::abs(el(cs[2], 1) - el(cs[1], 1)) / fz("SKITTER_SIDE_S");
			} else if (corner == 3) {
				double span = el(cs[0], 0) - el(cs[1], 0);
				speed = span / maxf(0.05, span / fz("SKITTER_SPEED_MP_S") - fz("SKITTER_BOTTOM_LEAD_S"));
			} else {
				speed = fz("SKITTER_SPEED_MP_S");
			}
			double travel_s = speed > 0.0 ? distance / speed : 0.0;
			if (travel_s > remaining) {
				row["pos"] = arr2(x + dx / distance * speed * remaining, y + dy / distance * speed * remaining);
				break;
			}
			row["pos"] = arr2(tx, ty);
			remaining -= travel_s;
			corner = (corner + 1) % 4;
			ai["corner"] = corner;
			String vid = corner == 2 || corner == 3 ? "jungle.skitterdown" : "jungle.skitterup";
			if (Variant(vid) != row["vid"]) {
				w_props((int64_t)row["objid"], d1("VID", vid));
				row["vid"] = vid;
				w_anim((int64_t)row["objid"], 1, 1320);
			}
		}
		if (at >= (double)ai["next_pod"]) {
			ai["next_pod"] = (double)ai["next_pod"] + fz("SKITTER_POD_INTERVAL_S");
			spawn_pod(at, el(row["pos"], 0) + 2560.0, el(row["pos"], 1) + 1024.0, row["objid"]);
		}
	}

	Variant platform_of(double x, double y, double pad) const {
		return kernel->platform_of(platforms, protected_platforms, x, y, pad);
	}

	int64_t nearest_corner(const Array &platform, const Array &pos) const {
		Array cs = this->corners(platform);
		int64_t best = 0;
		double bd = INF;
		for (int64_t i = 0; i < 4; i++) {
			double d = vlen(el(cs[i], 0) - (double)pos[0], el(cs[i], 1) - (double)pos[1]);
			if (d < bd) {
				bd = d;
				best = i;
			}
		}
		return best;
	}

	void pod_tick(Dictionary row, double at) {
		if (is_nil(row["expire"]) || at < (double)row["expire"]) return;
		pod_fire(row, at);
	}

	void pod_fire(Dictionary row, double at) {
		if ((bool)row.get("fired", false)) return;
		row["fired"] = true;
		int64_t shots = AR(fauna["SKITTER_POD_SHOTS"])[0];
		Array target = player_center(row["pos"]);
		double base = std::atan2((double)target[1] - el(row["pos"], 1), (double)target[0] - el(row["pos"], 0));
		for (int64_t i = 0; i < shots; i++) {
			double jitter = fz("SWIRL_AIM_JITTER_DEG");
			// (a double, as GDScript has it: the binding returns a float, whose
			// deg_to_rad overload would work in float32)
			double angle = base + Math::deg_to_rad((double)rng->randf_range(-jitter, jitter));
			double speed = fz("SWIRL_SPEED_MP_S");
			spawn_shot("swirlbb", (int64_t)row["objid"], at, row["pos"], arr2(gcos(angle) * speed, gsin(angle) * speed),
					arr2(0.0, 0.0), Math::rad_to_deg(angle));
		}
		counts["lifetime"] = (int64_t)counts["lifetime"] + 1;
		retire((int64_t)row["objid"], DESTROY_LIFETIME, at);
	}

	void hive_tick(Dictionary row, double at) {
		if (!(bool)fauna.get("PREBOSS_HOPPER", true)) return;
		Dictionary ai = row["ai"];
		if (!is_nil(ai.get("release_at", Variant())) && at >= (double)ai["release_at"]) {
			ai["release_at"] = Variant();
			bool big = (int64_t)row["hp"] > (int64_t)fauna["HIVE_SMALL_HP"];
			spawn_hopper(at, el(row["pos"], 0) + 6144.0, el(row["pos"], 1),
					big ? (int64_t)fauna["HOPPER_BIG_HP"] : (int64_t)fauna["HOPPER_HP"]);
		}
		Variant player = target_player(el(row["pos"], 0), el(row["pos"], 1));
		Array center = !is_nil(player) ? Array(DI(player)["center"]) : arr2(0.0, 0.0);
		if (is_nil(player) || vlen((double)center[0] - el(row["pos"], 0), (double)center[1] - el(row["pos"], 1)) > fz("HIVE_RANGE_MP")) {
			return;
		}
		if (at >= (double)ai.get("next_toss", 0.0)) {
			double cycle = (int64_t)row["hp"] > (int64_t)fauna["HIVE_SMALL_HP"] ? fz("HIVE_BIG_CYCLE_S") : fz("HIVE_SMALL_CYCLE_S");
			ai["next_toss"] = at + cycle;
			ai["release_at"] = at + fz("HIVE_TOSS_ANIM_MS") / 1000.0;
			w_anim((int64_t)row["objid"], 2, (int64_t)fauna["HIVE_TOSS_ANIM_MS"]);
		}
	}

	void hopper_tick(Dictionary row, double dt, double at) {
		Dictionary ai = row["ai"];
		if ((bool)ai.get("grounded", false)) {
			if (at < (double)ai["takeoff_at"]) return;
			hopper_takeoff(row, at);
		}
		double vx = el(ai["vel"], 0);
		double vy = el(ai["vel"], 1);
		double x = el(row["pos"], 0);
		double y = el(row["pos"], 1);
		double w = DI(row["props"]).get("wmp", 12288);
		double h = DI(row["props"]).get("hmp", 12288);
		double gravity = fz("HOPPER_GRAVITY_MP_S2");
		double cap = fz("HOPPER_FALL_CAP_MP_S");
		double pause_s = minf(dt, (double)ai.get("birth_delay", 0.0));
		ai["birth_delay"] = maxf(0.0, (double)ai.get("birth_delay", 0.0) - pause_s);
		double active_s = dt - pause_s;
		double accel_s = minf(active_s, maxf(0.0, (cap - vy) / gravity));
		double nx = x + vx * dt;
		double ny = y + vy * (pause_s + accel_s) + 0.5 * gravity * accel_s * accel_s + cap * (active_s - accel_s);
		vy = minf(cap, vy + gravity * active_s);
		Variant ground;
		if (vy > 0.0) {
			for (int64_t i = 0; i < platforms.size(); i++) {
				Array p = platforms[i];
				double p0 = p[0], p1 = p[1], p2 = p[2];
				if (p0 <= nx + w / 2.0 && nx + w / 2.0 <= p0 + p2 && y + h <= p1 + 1.0 && ny + h >= p1) {
					ground = is_nil(ground) ? p1 : minf((double)ground, p1);
				}
			}
		}
		if (ny + h >= pit_y) {
			row["pos"] = arr2(nx, pit_y - h);
			sync_actor(row, at, Variant());
			retire((int64_t)row["objid"], DESTROY_INTERNAL, at);
			return;
		}
		if (!is_nil(ground)) {
			ny = (double)ground - h;
			vy = 0.0;
			ai["grounded"] = true;
			ai["takeoff_at"] = at + fz("HOPPER_GROUND_S");
			bool first = ai.get("birth_arc", false);
			w_props((int64_t)row["objid"], d1("POSE", (int64_t)(first ? 4 : 5)));
			if (!first && rng->randf() < fz("HOPPER_HIVE_CHANCE")) {
				if (maybe_found_hive(nx, ny, at)) {
					row["pos"] = arr2(nx, ny);
					retire((int64_t)row["objid"], DESTROY_INTERNAL, at);
					return;
				}
			}
		}
		row["pos"] = arr2(nx, ny);
		ai["vel"] = arr2(vx, vy);
	}

	void hopper_takeoff(Dictionary row, double at) {
		Dictionary ai = row["ai"];
		bool first = ai.get("birth_arc", false);
		ai.erase("birth_arc");
		if (first) AR(ai["vel"])[0] = (double)ai["dir"] * fz("HOPPER_SPEED_MP_S");
		double vy = first ? fz("HOPPER_FIRST_VY_MP_S") : fz("HOPPER_BOUNCE_VY_MP_S");
		Variant large_chance = fauna.get("HOPPER_LARGE_HOP_CHANCE", Variant());
		Array chase_vy = fauna["HOPPER_CHASE_VY_MP_S"];
		if (!first && !is_nil(large_chance) && rng->randf() < (double)large_chance) {
			vy = rng->randf_range((double)chase_vy[0], (double)chase_vy[1]);
		}
		if (at >= (double)ai.get("next_decision", 0.0)) {
			Array decision = fauna["HOPPER_DECISION_S"];
			ai["next_decision"] = at + rng->randf_range((double)decision[0], (double)decision[1]);
			Dictionary props = row["props"];
			double c0 = el(row["pos"], 0) + (double)props["wmp"] / 2.0, c1 = el(row["pos"], 1) + (double)props["hmp"] / 2.0;
			Variant player = target_player(c0, c1);
			Array target = !is_nil(player) ? Array(DI(player)["center"]) : arr2(0.0, 0.0);
			if (!is_nil(player) && vlen((double)target[0] - c0, (double)target[1] - c1) <= fz("HOPPER_RANGE_MP")) {
				ai["dir"] = (int64_t)((double)target[0] >= c0 ? 1 : -1);
				Array chase = fauna["HOPPER_CHASE_SPEED_MP_S"];
				AR(ai["vel"])[0] = (double)ai["dir"] * (double)(rng->randi_range((int64_t)chase[0] / 1000, (int64_t)chase[1] / 1000) * 1000);
				if (is_nil(large_chance) && !first) vy = rng->randf_range((double)chase_vy[0], (double)chase_vy[1]);
			}
			w_sound((int64_t)row["objid"], "jungle.hopperjump");
		}
		ai["grounded"] = false;
		AR(ai["vel"])[1] = vy;
		w_props((int64_t)row["objid"], d1("POSE", (int64_t)3));
		if (!(bool)ai.get("armed", false)) {
			ai["armed"] = true;
			DI(row["props"])["damage"] = (int64_t)fauna["HOPPER_DAMAGE"];
			w_props((int64_t)row["objid"], d1("DAMAGE", (int64_t)fauna["HOPPER_DAMAGE"]));
		}
		int64_t facing = el(ai["vel"], 0) >= 0.0 ? 0 : 180;
		if (facing != (int64_t)row["facing"]) {
			row["facing"] = facing;
			w_props((int64_t)row["objid"], d1("FACING", facing));
		}
	}

	bool maybe_found_hive(double x, double y, double at) {
		double w = 12288.0;
		double feet = y + w;
		for (int64_t i = 0; i < platforms.size(); i++) {
			Array p = platforms[i];
			if (protected_platforms.has(slab_key(p))) continue;
			double px = p[0], py = p[1], pw = p[2], ph = p[3];
			if (!(px <= x + w / 2.0 && x + w / 2.0 <= px + pw)) continue;
			if (std::abs(feet - py) > 14000.0) continue;
			double hive_w = 24576.0;
			double hx = minf(maxf(x + w / 2.0 - hive_w / 2.0, px), px + pw - hive_w);
			Array values = actors.values();
			for (int64_t j = 0; j < values.size(); j++) {
				Dictionary hive = values[j];
				if (species_of(hive) == "hive") {
					double h0 = el(hive["pos"], 0), h1 = el(hive["pos"], 1);
					if (hx < h0 + hive_w && hx + hive_w > h0 && std::abs(h1 - (py + ph)) < 512.0) return false;
				}
			}
			return !is_nil(spawn_hive(at, hx, py + ph));
		}
		return false;
	}

	virtual bool blocked(double x, double y, const Dictionary &props, const String &shot) const {
		Dictionary spec = DI(fauna["SHOTS"]).get(shot, Dictionary());
		if (!(bool)spec.get("terrain", false)) return outside(x, y, props);
		double w = props.get("wmp", 0);
		double h = props.get("hmp", 0);
		for (int64_t i = 0; i < solids.size(); i++) {
			Array s = solids[i];
			double s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
			if (x < s0 + s2 && x + w > s0 && y < s1 + s3 && y + h > s1) return true;
		}
		return outside(x, y, props);
	}

	bool outside(double x, double y, const Dictionary &props) const {
		return x < (double)bounds[0] - 400000.0 || y < (double)bounds[1] - 400000.0 ||
				x + (double)props.get("wmp", 0) > (double)bounds[2] + 400000.0 ||
				y + (double)props.get("hmp", 0) > (double)bounds[3] + 400000.0;
	}

	bool player_over_platform(const Dictionary &pair) const {
		Variant platform = pair.get("platform", Variant());
		if (is_nil(platform)) return false;
		double px = el(platform, 0), py = el(platform, 1), pw = el(platform, 2);
		for (int64_t i = 0; i < players.size(); i++) {
			Dictionary player = players[i];
			double cx = (double)player["xmp"] + (double)player["wmp"] / 2.0;
			double feet = (double)player["ymp"] + (double)player["hmp"];
			if (px - fz("PINCER_PASS_X_PAD_MP") <= cx && cx <= px + pw + fz("PINCER_PASS_X_PAD_MP") &&
					py - fz("PINCER_PASS_ABOVE_MP") <= feet && feet <= py + fz("PINCER_PASS_TOUCH_MP")) {
				return true;
			}
		}
		return false;
	}

	void step_pincers(double, double end) {
		if (end < pincer_at) return;
		double elapsed = maxf(0.0, end - pincer_last);
		pincer_last = end;
		pincer_at = end + 0.05;
		for (int64_t i = 0; i < pincer_pairs.size(); i++) {
			Dictionary pair = pincer_pairs[i];
			int64_t left = pair["left"];
			int64_t right = pair["right"];
			Variant sv = pincer_timers.get(left, Variant());
			if (is_nil(sv)) continue;
			Dictionary state = sv;
			Variant reset = fauna.get("PINCER_RESET_ANIM_ID", Variant());
			if (!is_nil(reset) && !is_nil(state.get("restore_at", Variant())) && end >= (double)state["restore_at"]) {
				const int64_t both[2] = { left, right };
				for (int64_t oid : both) w_anim(oid, (int64_t)reset, (int64_t)fauna["PINCER_RESET_ANIM_MS"]);
				state["restore_at"] = Variant();
			}
			state["remain"] = (double)state["remain"] - elapsed;
			bool fire = false;
			if (!is_nil(state["pending"])) {
				state["pending"] = (double)state["pending"] - elapsed;
				if ((double)state["pending"] <= 0.0) fire = true;
			}
			if (!fire && (double)state["remain"] <= 0.0) fire = true;
			if (!fire && is_nil(state["pending"]) && player_over_platform(pair)) {
				if ((double)state["remain"] <= fz("PINCER_CD_S") - fz("PINCER_PASS_MIN_S")) {
					state["pending"] = fz("PINCER_PASS_DELAY_S");
					state["armed"] = true;
				}
			}
			if (!fire) continue;
			state["remain"] = fz("PINCER_CD_S");
			state["pending"] = Variant();
			state["armed"] = false;
			if (!is_nil(reset)) state["restore_at"] = end + fz("PINCER_ANIM_MS") / 1000.0;
			const int64_t both[2] = { left, right };
			for (int64_t oid : both) {
				w_sound(oid, String(fauna["PINCER_SOUND"]));
				w_anim(oid, (int64_t)fauna["PINCER_ANIM_ID"], (int64_t)fauna["PINCER_ANIM_MS"]);
			}
			counts["pincer_slashes"] = (int64_t)counts["pincer_slashes"] + 1;
		}
	}

	void hopper_burst(const Dictionary &row, double at) {
		String vid = String(fauna["HOPPER_EXPLODE"]);
		Dictionary props = spawn_props(vid);
		Dictionary changes;
		changes["xmp"] = (int64_t)el(row["pos"], 0);
		changes["ymp"] = (int64_t)el(row["pos"], 1);
		changes["damage"] = (int64_t)fauna["HOPPER_EXPLODE_DAMAGE"];
		props.merge(changes, true);
		int64_t oid = create(vid, props, at, "fx");
		DI(actors[oid])["expire"] = at + 0.333;
		w_sound(oid, "jungle.hopperxgen");
	}
};

// ================================================================ the mid

struct MidRoom : Room {
	JungleMidController *ctl = nullptr;
	Dictionary scene, entities, templates, dynamic, run_objects;
	Array pack_pincers, pushers, pack_hives, pack_skitters;
	Array mouth_position, base_position, rest_mouth, worm_velocity;
	Variant worm_motion;
	double motion_decision = INF;
	int64_t mouth_id = 0;
	bool prepared = false;

	void load(const Variant &mission) override {
		Room::load(mission);
		scene = ma::field(mission, "scene");
		entities = ma::field(mission, "entities");
		templates = ma::field(mission, "templates");
		dynamic = ma::field(mission, "dynamic");
		run_objects = ma::field(mission, "run_objects");
		pack_pincers = ma::field(mission, "pack_pincers");
		pushers = ma::field(mission, "pushers");
		pack_hives = ma::field(mission, "pack_hives");
		pack_skitters = ma::field(mission, "pack_skitters");
		mouth_position = ma::field(mission, "mouth_position");
		base_position = ma::field(mission, "base_position");
		rest_mouth = ma::field(mission, "rest_mouth");
		worm_velocity = ma::field(mission, "worm_velocity");
		worm_motion = ma::field(mission, "worm_motion");
		motion_decision = ma::field(mission, "motion_decision");
		mouth_id = ma::field(mission, "mouth_id");
		prepared = ma::field(mission, "prepared");
	}
	void save() override {
		Room::save();
		ma::set_field(m, "mouth_position", mouth_position);
		ma::set_field(m, "base_position", base_position);
		ma::set_field(m, "rest_mouth", rest_mouth);
		ma::set_field(m, "worm_velocity", worm_velocity);
		ma::set_field(m, "worm_motion", worm_motion);
		ma::set_field(m, "motion_decision", motion_decision);
		ma::set_field(m, "mouth_id", mouth_id);
		ma::set_field(m, "prepared", prepared);
	}

	Dictionary species_props(const String &vid) const override {
		if (dynamic.has(vid)) return Dictionary(dynamic[vid]).duplicate(true);
		Array values = templates.values();
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary p = values[i];
			if (String(p.get("vid", "")) == vid) return p.duplicate(true);
		}
		return Dictionary();
	}

	void prepare() {
		prepared = true;
		next_id = 0;
		Array keys = run_objects.keys();
		for (int64_t i = 0; i < keys.size(); i++) next_id = maxi(next_id, (int64_t)keys[i]);
		next_id += 1000;
		for (int64_t i = 0; i < keys.size(); i++) {
			add_actor((int64_t)keys[i], run_objects[keys[i]], 0.0, "static", Variant(), Variant(), arr2(0.0, 0.0), arr2(0.0, 0.0),
					Variant());
		}
		platforms = JunglePack::platform_slabs(run_objects, "jungle.ledge");
		solids = Array();
		Array values = run_objects.values();
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary p = values[i];
			int64_t t = p.get("terraintype", 0);
			if (t == 1 || t == 2) {
				Array s;
				s.push_back((double)p.get("xmp", 0));
				s.push_back((double)p.get("ymp", 0));
				s.push_back((double)p.get("wmp", 0));
				s.push_back((double)p.get("hmp", 0));
				solids.push_back(s);
			}
		}
		Array b = scene["bounds_mp"];
		bounds = Array();
		for (int64_t i = 0; i < b.size(); i++) bounds.push_back((double)b[i]);
		pit_y = bounds[3];
		mouth_id = scene["mouth"];
		Dictionary mouth = actors[mouth_id];
		mouth["kind"] = "boss";
		mouth["hp"] = (int64_t)575;
		mouth_position = AR(mouth["pos"]).duplicate();
		base_position = AR(DI(actors[(int64_t)scene["base"]])["pos"]).duplicate();
		rest_mouth = mouth_position.duplicate();
		pincer_pairs = pack_pincers.duplicate(true);
		for (int64_t i = 0; i < pincer_pairs.size(); i++) {
			Dictionary p = pincer_pairs[i];
			Dictionary timer;
			timer["remain"] = rng->randf_range(0.0, fz("PINCER_CD_S"));
			timer["pending"] = Variant();
			timer["armed"] = false;
			timer["restore_at"] = Variant();
			pincer_timers[(int64_t)p["left"]] = timer;
		}
		for (int64_t i = 0; i < pack_hives.size(); i++) activate_hive(pack_hives[i], 1125);
		for (int64_t i = 0; i < pack_skitters.size(); i++) activate_skitter(pack_skitters[i]);
		body_positions();
	}

	void body_positions() {
		double b0 = (double)base_position[0] + 51200.0, b1 = (double)base_position[1] + 51200.0;
		double m0 = (double)mouth_position[0] + 12288.0, m1 = (double)mouth_position[1] + 12288.0;
		const double fractions[6] = { 0.14, 0.28, 0.42, 0.57, 0.71, 0.85 };
		Array segs = scene["segments"];
		for (int64_t i = 0; i < segs.size(); i++) {
			int64_t sid = segs[i];
			if (actors.has(sid)) {
				DI(actors[sid])["pos"] = arr2(b0 + (m0 - b0) * fractions[i] - 25600.0, b1 + (m1 - b1) * fractions[i] - 25600.0);
			}
		}
		int64_t head = scene["head"];
		if (actors.has(head)) DI(actors[head])["pos"] = arr2((double)mouth_position[0] - 13312.0, (double)mouth_position[1] - 13312.0);
	}

	void action(const Dictionary &event) {
		String kind = event["kind"];
		double at = event["at"];
		if (kind == "bar_break") {
			phase = (int64_t)event["bar"] == 13 ? "finishing" : "recovering";
			if (actors.has(mouth_id)) {
				Dictionary row = actors[mouth_id];
				mouth_position = AR(row["pos"]).duplicate();
				row["hp"] = (int64_t)575;
				DI(row["props"])["invulnerable"] = true;
				w_props(mouth_id, d2("INVULNERABLE", true, "HITPOINTS", (int64_t)575));
				w_anim(mouth_id, 2, 924);
			}
			Array values = actors.values();
			for (int64_t i = 0; i < values.size(); i++) {
				Dictionary orb = values[i];
				Variant held = orb.get("orbit", Variant());
				if (held.get_type() == Variant::DICTIONARY) {
					Dictionary f = held;
					orbit_tmp->load(f);
					orbit_tmp->expand();
					f.merge(orbit_tmp->fields(), true);
					send_orbit(orb, at);
				}
			}
		} else if (kind == "recover") {
			if (actors.has(mouth_id)) {
				DI(DI(actors[mouth_id])["props"])["invulnerable"] = false;
				w_props(mouth_id, d1("INVULNERABLE", false));
			}
			phase = ctl->get_broken() >= 2 ? "sweep" : "idle";
		} else if (kind == "motion") {
			choose_motion(at);
		} else if (kind == "wave") {
			spawn_ring(event["ring"], at);
		} else if (kind == "egg") {
			spawn_egg(at, Variant());
		} else if (kind == "egg_cast") {
			w_anim(mouth_id, 2, 924);
		} else if (kind == "victory") {
			victory(at);
		}
	}

	void spawn_ring(int64_t ring, double at) {
		Dictionary props = spawn_props("jungle.swirlb");
		for (int64_t n = 0; n < 5; n++) {
			Dictionary p = props.duplicate(true);
			p["xmp"] = roundi((double)mouth_position[0] + 4096.0);
			p["ymp"] = roundi((double)mouth_position[1] + 4096.0);
			Dictionary ai;
			ai["species"] = "orbiter";
			ai["ring"] = ring;
			ai["born"] = at;
			ai["next_shot"] = at + rng->randf_range(1.0, 4.0);
			int64_t oid = create("jungle.swirlb", p, at, "npc", (int64_t)600, ai, arr2(0.0, 0.0), arr2(0.0, 0.0), mouth_id);
			Dictionary row = actors[oid];
			row["native_motion"] = true;
			Ref<JungleOrbit> orbit;
			orbit.instantiate();
			orbit->setup(n, ring, at, entities["orbiters"]);
			row["orbit"] = orbit->fields();
			w_anim(oid, 1, 528);
			send_orbit(row, at);
		}
	}

	void send_orbit(const Dictionary &row, double at) {
		orbit_tmp->load(row["orbit"]);
		w_props((int64_t)row["objid"], d1("MOVE", orbit_tmp->wire(mouth_id, at)));
	}

	Dictionary ellipse_wire() const {
		Dictionary mo = worm_motion;
		Dictionary e;
		e["xmp"] = roundi(el(mo["center"], 0));
		e["ymp"] = roundi(el(mo["center"], 1));
		e["radiusamp"] = roundi((double)mo["rx"]);
		e["radiusbmp"] = roundi((double)mo["ry"]);
		e["period"] = (int64_t)6000;
		e["pos"] = roundi((double)mo["phase"] * 6000.0);
		e["ravel"] = roundi((double)mo["drx"] / 1000.0);
		e["rbvel"] = roundi((double)mo["dry"] / 1000.0);
		return d1("elliptical", e);
	}

	void choose_motion(double at) {
		int64_t bars = ctl->get_broken();
		if (bars < 2 || !actors.has(mouth_id)) return;
		Dictionary row = actors[mouth_id];
		Dictionary config = entities["movement"];
		Dictionary move;
		double p0 = el(row["pos"], 0), p1 = el(row["pos"], 1);
		if (bars < 6) {
			double angle = rng->randf_range(0.0, TAU);
			double r = config["transit_radius_mp"];
			Array target = arr2((double)rest_mouth[0] + r * gcos(angle), (double)rest_mouth[1] + r * gsin(angle));
			Dictionary mo;
			mo["kind"] = "transit";
			mo["epoch"] = at;
			mo["start"] = AR(row["pos"]).duplicate();
			mo["target"] = target;
			worm_motion = mo;
			Dictionary to;
			to["xmp"] = roundi((double)target[0]);
			to["ymp"] = roundi((double)target[1]);
			to["dt"] = (int64_t)4000;
			to["start"] = d2("xmp", roundi(p0), "ymp", roundi(p1));
			move = d1("to", to);
			motion_decision = at + (double)config["decision_s"];
		} else if (bars < 10) {
			Array offs = config["ellipse_center_offset_mp"];
			Array center = arr2((double)base_position[0] + (double)offs[0], (double)base_position[1] + (double)offs[1]);
			double radius = vlen(p0 - (double)center[0], p1 - (double)center[1]);
			double angle2 = std::atan2(p1 - (double)center[1], p0 - (double)center[0]);
			Dictionary mo;
			mo["kind"] = "ellipse";
			mo["center"] = center;
			mo["rx"] = radius;
			mo["ry"] = radius;
			mo["phase"] = Math::fposmod(angle2 / TAU, 1.0);
			mo["drx"] = (double)rng->randi_range(5, 9) * 1000.0;
			mo["dry"] = (double)rng->randi_range(5, 9) * 1000.0;
			worm_motion = mo;
			motion_decision = INF;
			move = ellipse_wire();
		} else {
			double angle3 = rng->randf_range(0.0, TAU);
			double t0 = (double)rest_mouth[0] + 102400.0 * gcos(angle3), t1 = (double)rest_mouth[1] + 102400.0 * gsin(angle3);
			double dx = t0 - p0;
			double dy = t1 - p1;
			double distance = maxf(1.0, std::sqrt(dx * dx + dy * dy));
			double a0 = std::round(9.0 * dx / distance), a1 = std::round(9.0 * dy / distance);
			Dictionary mo;
			mo["kind"] = "velocity";
			mo["accel"] = arr2(a0 * 3906.25, a1 * 3906.25);
			worm_motion = mo;
			motion_decision = at + rng->randf_range(2.0, 3.5);
			Dictionary to;
			to["xmp"] = roundi(p0);
			to["ymp"] = roundi(p1);
			to["dt"] = (int64_t)1;
			to["start"] = d2("xmp", roundi(p0), "ymp", roundi(p1));
			move = d1("to", to);
			row["sent"] = AR(row["pos"]).duplicate();
			row["sent_at"] = at - 0.05;
			row["send_at"] = at;
		}
		row["native_motion"] = DI(worm_motion)["kind"] != Variant("velocity");
		w_props(mouth_id, d1("MOVE", move));
	}

	void step_worm(double dt, double at) {
		if (!actors.has(mouth_id) || is_nil(worm_motion)) return;
		Dictionary row = actors[mouth_id];
		Array previous = AR(row["pos"]).duplicate();
		Dictionary mo = worm_motion;
		String kind = mo["kind"];
		if (kind == "transit") {
			double f = minf(1.0, maxf(0.0, (at - (double)mo["epoch"]) / 4.0));
			double s0 = el(mo["start"], 0), s1 = el(mo["start"], 1), g0 = el(mo["target"], 0), g1 = el(mo["target"], 1);
			row["pos"] = arr2(s0 + (g0 - s0) * f, s1 + (g1 - s1) * f);
		} else if (kind == "ellipse") {
			mo["phase"] = Math::fposmod((double)mo["phase"] + dt / 6.0, 1.0);
			mo["rx"] = (double)mo["rx"] + (double)mo["drx"] * dt;
			mo["ry"] = (double)mo["ry"] + (double)mo["dry"] * dt;
			double angle = (double)mo["phase"] * TAU;
			row["pos"] = arr2(el(mo["center"], 0) + (double)mo["rx"] * gcos(angle), el(mo["center"], 1) + (double)mo["ry"] * gsin(angle));
			double rx = mo["rx"], ry = mo["ry"];
			if ((maxf(rx, ry) >= 102400.0 && (double)mo["drx"] > 0.0) || (minf(rx, ry) <= 6144.0 && (double)mo["drx"] < 0.0)) {
				mo["drx"] = -(double)mo["drx"];
				mo["dry"] = -(double)mo["dry"];
				w_props(mouth_id, d1("MOVE", ellipse_wire()));
			}
		} else {
			Dictionary config = entities["movement"];
			double o0 = el(row["pos"], 0) - (double)rest_mouth[0], o1 = el(row["pos"], 1) - (double)rest_mouth[1];
			double radius = vlen(o0, o1);
			double max_distance = config["max_distance_mp"];
			if (radius > (double)config["turn_distance_mp"]) {
				double n0 = o0 / maxf(1.0, radius), n1 = o1 / maxf(1.0, radius);
				double strength = (double)config["accel_wire"] * 3906.25;
				mo["accel"] = arr2(-n0 * strength, -n1 * strength);
				double radial = (double)worm_velocity[0] * n0 + (double)worm_velocity[1] * n1;
				double allowed = std::sqrt(2.0 * strength * maxf(0.0, max_distance - radius));
				if (radial > allowed) {
					worm_velocity = arr2((double)worm_velocity[0] - n0 * (radial - allowed), (double)worm_velocity[1] - n1 * (radial - allowed));
				}
			}
			Array accel = mo["accel"];
			Array pos = row["pos"];
			for (int j = 0; j < 2; j++) {
				double velocity = maxf(-156250.0, minf(156250.0, (double)worm_velocity[j] + (double)accel[j] * dt));
				pos[j] = (double)pos[j] + (velocity + (double)worm_velocity[j]) * dt / 2.0;
				worm_velocity[j] = velocity;
			}
			o0 = el(row["pos"], 0) - (double)rest_mouth[0];
			o1 = el(row["pos"], 1) - (double)rest_mouth[1];
			radius = vlen(o0, o1);
			if (radius > max_distance) {
				double n0 = o0 / radius, n1 = o1 / radius;
				row["pos"] = arr2((double)rest_mouth[0] + n0 * max_distance, (double)rest_mouth[1] + n1 * max_distance);
				double radial2 = maxf(0.0, (double)worm_velocity[0] * n0 + (double)worm_velocity[1] * n1);
				worm_velocity = arr2((double)worm_velocity[0] - n0 * radial2, (double)worm_velocity[1] - n1 * radial2);
			}
			sync_actor(row, at, 0.05);
		}
		if (DI(worm_motion)["kind"] != Variant("velocity") && dt > 0.0) {
			worm_velocity = arr2((el(row["pos"], 0) - (double)previous[0]) / dt, (el(row["pos"], 1) - (double)previous[1]) / dt);
		}
		mouth_position = AR(row["pos"]).duplicate();
		body_positions();
		if (at >= motion_decision) choose_motion(at);
	}

	void step_pushers(double at) {
		for (int64_t i = 0; i < pushers.size(); i++) {
			Dictionary pusher = pushers[i];
			int64_t oid = pusher["objid"];
			if (!actors.has(oid)) continue;
			Dictionary row = actors[oid];
			double lo = pusher["lo"];
			double span = (double)pusher["hi"] - lo;
			double ph = Math::fposmod((double)pusher["phase"] + at * 25600.0 / span, 2.0);
			AR(row["pos"])[0] = lo + span * (ph <= 1.0 ? ph : 2.0 - ph);
			sync_actor(row, at, 0.05);
		}
	}

	void aimed_shot(const Dictionary &row, double at) {
		Dictionary props = row["props"];
		double c0 = el(row["pos"], 0) + (double)props.get("wmp", 0) / 2.0;
		double c1 = el(row["pos"], 1) + (double)props.get("hmp", 0) / 2.0;
		Array target = player_center(Variant());
		double angle = std::atan2((double)target[1] - c1, (double)target[0] - c0);
		double speed = fz("SWIRL_SPEED_MP_S");
		spawn_shot("swirlbb", (int64_t)row["objid"], at, arr2(c0 - 2048.0, c1 - 2048.0), arr2(gcos(angle) * speed, gsin(angle) * speed),
				arr2(0.0, 0.0), Variant());
	}

	void npc_tick(Dictionary row, double dt, double at) override {
		String species = species_of(row);
		if (species == "skitter") {
			skitter_tick(row, dt, at);
		} else if (species == "pod") {
			pod_tick(row, at);
		} else if (species == "hive") {
			hive_tick(row, at);
		} else if (species == "hopper") {
			hopper_tick(row, dt, at);
		} else if (species == "orbiter") {
			orbiter_tick(row, dt, at);
		} else if (one_of(species, { "egg", "larva", "chrysalis", "spitter" })) {
			cocoon_tick(row, dt, at);
		}
	}

	void orbiter_tick(Dictionary row, double dt, double at) {
		Dictionary ai = row["ai"];
		Dictionary f = row["orbit"];
		orbit_tmp->load(f);
		bool changed = orbit_tmp->advance(at - dt, at);
		f.merge(orbit_tmp->fields(), true);
		Array pos = orbit_tmp->position(mouth_position);
		if (changed) send_orbit(row, at);
		row["pos"] = pos;
		if (at >= (double)ai["next_shot"]) {
			aimed_shot(row, at);
			Array interval = DI(entities["orbiters"])["shot_interval_s"];
			ai["next_shot"] = at + rng->randf_range((double)interval[0], (double)interval[1]);
		}
	}

	void spawn_egg(double at, const Variant &creator) {
		int64_t n = 0;
		Array values = actors.values();
		for (int64_t i = 0; i < values.size(); i++) {
			if (one_of(species_of(values[i]), { "egg", "larva", "chrysalis", "spitter" })) n += 1;
		}
		if (n >= 16) {
			counts["cap_skips"] = (int64_t)counts["cap_skips"] + 1;
			return;
		}
		Variant found = actors.get(!is_nil(creator) ? (int64_t)creator : mouth_id, Variant());
		if (is_nil(found)) return;
		Dictionary source = found;
		Dictionary props = spawn_props("jungle.spitegg");
		Dictionary sp = source["props"];
		double x = el(source["pos"], 0) + (double)sp.get("wmp", 0) / 2.0 - (double)props["wmp"] / 2.0;
		double y = el(source["pos"], 1) + (double)sp.get("hmp", 0);
		Dictionary vel;
		vel["xvel"] = (int64_t)0;
		vel["yvel"] = (int64_t)0;
		vel["xaccel"] = (int64_t)0;
		vel["yaccel"] = (int64_t)0;
		Dictionary changes;
		changes["xmp"] = roundi(x);
		changes["ymp"] = roundi(y);
		changes["move"] = d1("vel", vel);
		props.merge(changes, true);
		Dictionary ai;
		ai["species"] = "egg";
		ai["platform"] = Variant();
		ai["vx"] = 0.0;
		ai["vy"] = 0.0;
		ai["transform"] = Variant();
		create("jungle.spitegg", props, at, "npc", (int64_t)750, ai, arr2(0.0, 0.0), arr2(0.0, 0.0), source["objid"]);
	}

	void transform(Dictionary row, const String &vid, const String &species, int64_t hp, double at) {
		if (!actors.has(row["objid"])) return;
		double old_center = el(row["pos"], 0) + (double)DI(row["props"])["wmp"] / 2.0;
		Dictionary props = spawn_props(vid);
		Array plat = DI(row["ai"])["platform"];
		double x = minf(maxf(old_center - (double)props["wmp"] / 2.0, (double)plat[0]), (double)plat[0] + (double)plat[2] - (double)props["wmp"]);
		double y = (double)plat[1] - (double)props["hmp"];
		Dictionary ai;
		ai["species"] = species;
		ai["platform"] = plat;
		ai["born"] = at;
		if (species == "larva") {
			Dictionary more;
			more["transform"] = at + 1.4;
			more["direction"] = (int64_t)(rng->randi_range(0, 1) == 0 ? -1 : 1);
			ai.merge(more, true);
		} else if (species == "chrysalis") {
			double life = DI(entities["cocoons"])["chrysalis_lifetime_s"];
			ai["transform"] = at + life;
			props["lifetime"] = roundi(life * 1000.0);
			props["animprops"] = d2("animid", (int64_t)0, "time", (int64_t)1452);
		} else {
			ai["next_shot"] = at + 3.0;
			props["pose"] = (int64_t)1;
			props["facing"] = (int64_t)0;
		}
		retire((int64_t)row["objid"], DESTROY_INTERNAL, at);
		Dictionary changes;
		changes["xmp"] = roundi(x);
		changes["ymp"] = roundi(y);
		changes["hitpoints"] = hp;
		props.merge(changes, true);
		create(vid, props, at, "npc", hp, ai);
	}

	void cocoon_tick(Dictionary row, double dt, double at) {
		Dictionary ai = row["ai"];
		Dictionary props = row["props"];
		String species = ai["species"];
		Dictionary cocoons = entities["cocoons"];
		if (species == "egg") {
			if (is_nil(ai["transform"])) {
				double old_x = el(row["pos"], 0);
				double old_y = el(row["pos"], 1);
				double gravity = cocoons["egg_gravity_mp_s2"];
				double nx = old_x + (double)ai["vx"] * dt;
				double ny = old_y + (double)ai["vy"] * dt + gravity * dt * dt / 2.0;
				ai["vy"] = minf(160000.0, (double)ai["vy"] + gravity * dt);
				row["pos"] = arr2(nx, ny);
				if ((double)ai["vy"] > 0.0) {
					Variant platform;
					double pw = props["wmp"], ph = props["hmp"];
					for (int64_t i = 0; i < platforms.size(); i++) {
						Array p = platforms[i];
						double p0 = p[0], p1 = p[1], p2 = p[2];
						if (p0 <= nx + pw / 2.0 && nx + pw / 2.0 <= p0 + p2 && old_y + ph <= p1 + 1.0 && ny + ph >= p1) {
							if (is_nil(platform) || p1 < el(platform, 1)) platform = p;
						}
					}
					if (!is_nil(platform)) {
						if (protected_platforms.has(slab_key(platform))) {
							retire((int64_t)row["objid"], DESTROY_INTERNAL, at);
							return;
						}
						AR(row["pos"])[1] = el(platform, 1) - ph;
						ai["platform"] = platform;
						ai["transform"] = at + 0.3;
					}
				}
				if (ny >= pit_y) retire((int64_t)row["objid"], DESTROY_INTERNAL, at);
			} else if (at >= (double)ai["transform"]) {
				transform(row, "jungle.larva", "larva", 180, at);
			}
		} else if (species == "larva") {
			Array plat = ai["platform"];
			double lo = plat[0];
			double width = plat[2];
			double x = el(row["pos"], 0) + (double)ai["direction"] * 32768.0 * dt;
			if (!(lo <= x && x <= lo + width - (double)props["wmp"])) ai["direction"] = -(int64_t)ai["direction"];
			AR(row["pos"])[0] = minf(maxf(x, lo), lo + width - (double)props["wmp"]);
			if (at >= (double)ai["transform"]) transform(row, "jungle.chrysalis", "chrysalis", 1125, at);
		} else if (species == "chrysalis") {
			if (at >= (double)ai["transform"]) transform(row, "jungle.spitter", "spitter", 600, at);
		} else {
			Array target = player_center(Variant());
			double pw = props["wmp"], ph = props["hmp"];
			double c0 = el(row["pos"], 0) + pw / 2.0, c1 = el(row["pos"], 1) + ph / 2.0;
			bool acquired = !players.is_empty() &&
					vlen((double)target[0] - c0, (double)target[1] - c1) <= (double)cocoons["spitter_acquire_radius_mp"];
			ai["acquired"] = acquired;
			if (acquired) {
				double d0 = (double)target[0] - pw / 2.0 + gcos(at) * 24576.0, d1v = (double)target[1] - ph / 2.0 - 32768.0;
				double distance = vlen(d0 - el(row["pos"], 0), d1v - el(row["pos"], 1));
				double blend = minf(1.0, 64000.0 * dt / maxf(1.0, distance));
				double old_x2 = el(row["pos"], 0);
				row["pos"] = arr2(el(row["pos"], 0) + (d0 - el(row["pos"], 0)) * blend, el(row["pos"], 1) + (d1v - el(row["pos"], 1)) * blend);
				double dx = el(row["pos"], 0) - old_x2;
				if (std::abs(dx) > 1.0) {
					int64_t facing = dx > 0.0 ? 0 : 180;
					if (facing != (int64_t)row["facing"]) {
						row["facing"] = facing;
						props["facing"] = facing;
						w_props((int64_t)row["objid"], d1("FACING", facing));
					}
				}
			}
			if (!is_nil(ai.get("release_at", Variant())) && at >= (double)ai["release_at"]) {
				spawn_egg(at, row["objid"]);
				ai["release_at"] = Variant();
			}
			if (at >= (double)ai["next_shot"]) {
				w_anim((int64_t)row["objid"], 1, 1716);
				ai["release_at"] = at + (double)cocoons["spitter_windup_s"];
				ai["next_shot"] = at + rng->randf_range(3.5, 6.0);
			}
		}
	}

	void step_projectiles(double start, double end) {
		double dt = end - start;
		Array keys = actors.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant oid = keys[i];
			if (!actors.has(oid)) continue;
			Dictionary row = actors[oid];
			if (row["kind"] == Variant("projectile")) {
				Array pos = row["pos"];
				Array vel = row["vel"];
				row["pos"] = arr2((double)pos[0] + (double)vel[0] * dt, (double)pos[1] + (double)vel[1] * dt);
				bool expired = end >= (double)row["expire"];
				if (expired || blocked(el(row["pos"], 0), el(row["pos"], 1), row["props"], String(row["shot"]))) {
					retire((int64_t)oid, expired ? DESTROY_LIFETIME : DESTROY_INTERNAL, end);
				} else {
					sync_actor(row, end, 0.05);
				}
			} else if (row["kind"] == Variant("fx") && !is_nil(row["expire"]) && end >= (double)row["expire"]) {
				retire((int64_t)oid, DESTROY_LIFETIME, end);
			}
		}
	}

	void npc_died(int64_t objid, const Dictionary &row, double at) {
		if (species_of(row) == "hopper") hopper_burst(row, at);
		retire(objid, DESTROY_HITPOINTS, at);
	}

	void victory(double at) {
		phase = "defeated";
		Dictionary parts;
		Array segs = scene["segments"];
		for (int64_t i = 0; i < segs.size(); i++) parts[(int64_t)segs[i]] = true;
		parts[(int64_t)scene["head"]] = true;
		parts[mouth_id] = true;
		Array keys = actors.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant oid = keys[i];
			if (!actors.has(oid)) continue;
			Dictionary row = actors[oid];
			String k = row["kind"];
			if (parts.has((int64_t)oid) || one_of(k, { "npc", "projectile", "fx" })) retire((int64_t)oid, DESTROY_INTERNAL, at);
		}
		Array doors = scene["doors"];
		for (int64_t i = 0; i < doors.size(); i++) {
			int64_t door = doors[i];
			w_props(door, d2("VID", String("jungle.door"), "INTERACT", (int64_t)1));
			if (actors.has(door)) DI(actors[door])["vid"] = "jungle.door";
		}
		if (has_host) {
			Array e;
			e.push_back((int64_t)JungleRoomNative::VICTORY);
			effects.push_back(e);
		}
	}

	void advance_world(double start, double end) {
		if (end - start <= 1e-10) return;
		room_time = end;
		if (phase != "defeated") {
			step_worm(end - start, end);
			step_npcs(start, end);
			step_projectiles(start, end);
			step_pincers(start, end);
		}
		step_pushers(end);
	}
};

} // namespace

// ================================================================ the boss

namespace {

// jungle_boss.gd's queue order: time, then arrival (every item apart)
inline bool queue_before(const Array &a, const Array &b) {
	double a0 = a[0], b0 = b[0];
	return a0 < b0 || (a0 == b0 && (int64_t)a[1] < (int64_t)b[1]);
}

// _prepare's platform sort: y, then x (ties as Godot's own sort leaves them)
struct LowerThenLeft {
	bool operator()(const Array &a, const Array &b) const {
		double a0 = a[0], a1 = a[1], b0 = b[0], b1 = b[1];
		return a1 < b1 || (a1 == b1 && a0 < b0);
	}
};

// JungleBossMission.phase_index
inline int64_t phase_index(int64_t ph) {
	int64_t v = ph - 1;
	return v < 0 ? 0 : (v > 3 ? 3 : v);
}

struct BossRoom : Room {
	JungleBossController *ctl = nullptr;
	Dictionary scene, templates, run_objects, boss, offsets, P;
	Array run_pincers, run_hives, run_skitters, run_worms, queue, initial_worm_heads;
	int64_t sequence = 0, death_dir = -1;
	double boss_hp = 0.0, boss_hp_at = 0.0;
	Variant pass_platforms;
	bool prepared = false;

	void load(const Variant &mission) override {
		Room::load(mission);
		scene = ma::field(mission, "scene");
		templates = ma::field(mission, "templates");
		run_objects = ma::field(mission, "run_objects");
		boss = ma::field(mission, "boss");
		offsets = ma::field(mission, "offsets");
		P = ma::field(mission, "P");
		run_pincers = ma::field(mission, "run_pincers");
		run_hives = ma::field(mission, "run_hives");
		run_skitters = ma::field(mission, "run_skitters");
		run_worms = ma::field(mission, "run_worms");
		queue = ma::field(mission, "queue");
		initial_worm_heads = ma::field(mission, "initial_worm_heads");
		sequence = ma::field(mission, "sequence");
		death_dir = ma::field(mission, "_death_dir");
		boss_hp = ma::field(mission, "boss_hp");
		boss_hp_at = ma::field(mission, "_boss_hp_at");
		pass_platforms = ma::field(mission, "_pass_platforms");
		prepared = ma::field(mission, "prepared");
	}
	void save() override {
		Room::save();
		ma::set_field(m, "queue", queue);
		ma::set_field(m, "sequence", sequence);
		ma::set_field(m, "_death_dir", death_dir);
		ma::set_field(m, "boss_hp", boss_hp);
		ma::set_field(m, "_boss_hp_at", boss_hp_at);
		ma::set_field(m, "_pass_platforms", pass_platforms);
		ma::set_field(m, "prepared", prepared);
	}

	double pz(const char *key) const { return (double)P[key]; }
	int64_t ctl_phase() const { return ctl != nullptr ? ctl->get_phase() : 1; }

	Dictionary species_props(const String &vid) const override {
		Array values = templates.values();
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary p = values[i];
			if (String(p.get("vid", "")) == vid) return p.duplicate(true);
		}
		return Dictionary();
	}

	void prepare() {
		prepared = true;
		next_id = 0;
		Array tkeys = templates.keys();
		for (int64_t i = 0; i < tkeys.size(); i++) next_id = maxi(next_id, String(tkeys[i]).to_int());
		next_id += 1000;
		Array rkeys = run_objects.keys();
		for (int64_t i = 0; i < rkeys.size(); i++) next_id = maxi(next_id, (int64_t)rkeys[i] + 1);
		solids = Array();
		Array values = templates.values();
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary p = values[i];
			int64_t t = p.get("terraintype", 0);
			if ((t == 1 || t == 2) && p.has("xmp") && p.has("ymp")) {
				Array s;
				s.push_back((double)p["xmp"]);
				s.push_back((double)p["ymp"]);
				s.push_back((double)p.get("wmp", 0));
				s.push_back((double)p.get("hmp", 0));
				solids.push_back(s);
			}
		}
		std::vector<Array> plats;
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary p = values[i];
			if (String(p.get("vid", "")) == "jungle.ledge") {
				Array s;
				s.push_back((double)p.get("xmp", 0));
				s.push_back((double)p.get("ymp", 0));
				s.push_back((double)p.get("wmp", 0));
				s.push_back((double)p.get("hmp", 0));
				plats.push_back(s);
			}
		}
		if (!plats.empty()) {
			SortArray<Array, LowerThenLeft> sorter;
			sorter.sort(plats.data(), (int64_t)plats.size());
		}
		platforms = Array();
		for (const Array &a : plats) platforms.push_back(a);
		Array fallback;
		fallback.push_back((int64_t)-262144);
		fallback.push_back((int64_t)90112);
		fallback.push_back((int64_t)1024000);
		fallback.push_back((int64_t)712704);
		Array sb = scene.get("bounds_mp", fallback);
		bounds = Array();
		for (int64_t i = 0; i < 4; i++) bounds.push_back((double)sb[i]);
		pit_y = bounds[3];
		double floor_y = INF;
		Array xs, ys;
		int64_t markers = 0;
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary p = values[i];
			int64_t t = p.get("terraintype", 0);
			if (t == 1 && (int64_t)p.get("damage", 0) >= 1000) floor_y = minf(floor_y, (double)p["ymp"]);
			if (t == 4 && p.has("xmp") && p.has("ymp")) {
				markers += 1;
				xs.push_back((double)p["xmp"]);
				ys.push_back((double)p["ymp"]);
			}
		}
		if (floor_y < INF) pit_y = floor_y;
		if (markers >= 3) {
			bounds = Array();
			bounds.push_back(xs.min());
			bounds.push_back(ys.min());
			bounds.push_back(xs.max());
			bounds.push_back(ys.max());
		}
		for (int64_t i = 0; i < rkeys.size(); i++) {
			add_actor((int64_t)rkeys[i], run_objects[rkeys[i]], 0.0, "static", Variant(), Variant(), arr2(0.0, 0.0),
					arr2(0.0, 0.0), Variant());
		}
		int64_t head = boss["head"];
		Array parts = boss["parts"];
		for (int64_t i = 0; i < parts.size(); i++) {
			int64_t part = parts[i];
			if (actors.has(part)) {
				Dictionary row = actors[part];
				row["kind"] = part == head ? "boss" : "part";
				row["parent"] = head;
			}
		}
		for (int64_t i = 0; i < run_worms.size(); i++) {
			Dictionary worm = run_worms[i];
			attach_worm(worm["head"], worm["body"], worm["tail"], 0.0);
			initial_worm_heads.push_back((int64_t)worm["head"]);
		}
		for (int64_t i = 0; i < run_hives.size(); i++) {
			int64_t oid2 = run_hives[i];
			activate_hive(oid2, (int64_t)DI(run_objects[oid2]).get("hitpoints", P["HIVE_HP"]));
		}
		for (int64_t i = 0; i < run_skitters.size(); i++) activate_skitter(run_skitters[i]);
		boss_hp = pz("SOLO_HP") * pz("COOP_HP_MULTIPLIER");
		for (int64_t i = 0; i < parts.size(); i++) {
			w_props(parts[i], d2("HITPOINTS", roundi(boss_hp), "MAXHITPOINTS", roundi(boss_hp)));
		}
		pincer_pairs = run_pincers.duplicate(true);
		for (int64_t i = 0; i < pincer_pairs.size(); i++) {
			Dictionary pair = pincer_pairs[i];
			Dictionary timer;
			timer["remain"] = rng->randf_range(0.0, fz("PINCER_CD_S"));
			timer["pending"] = Variant();
			timer["armed"] = false;
			timer["restore_at"] = Variant();
			pincer_timers[(int64_t)pair["left"]] = timer;
		}
	}

	void enqueue(double at, const char *kind, const Dictionary &values) {
		sequence += 1;
		Dictionary e;
		e["kind"] = String(kind);
		e.merge(values, true);
		Array item;
		item.push_back(at);
		item.push_back(sequence);
		item.push_back(e);
		// sort_custom's order for a key every item holds apart: the place
		// after every item before it
		int64_t lo = 0, hi = queue.size();
		while (lo < hi) {
			int64_t mid = (lo + hi) / 2;
			if (queue_before(queue[mid], item)) lo = mid + 1;
			else hi = mid;
		}
		queue.insert(lo, item);
	}

	void attach_worm(int64_t head, const Array &body, int64_t tail, double) {
		if (!actors.has(head)) return;
		Dictionary row = actors[head];
		row["kind"] = "npc";
		row["npc"] = true;
		if (is_nil(row["hp"])) row["hp"] = (int64_t)P["SNAKE_HEAD_HP"];
		Dictionary ai;
		ai["species"] = "snake";
		ai["vel"] = arr2(0.0, 0.0);
		row["ai"] = ai;
		Array links;
		links.push_back(head);
		links.append_array(body);
		links.push_back(tail);
		double angle = Math::deg_to_rad((double)row.get("facing", 0));
		double ux = gcos(angle);
		double uy = gsin(angle);
		for (int64_t index = 0; index < links.size(); index++) {
			if (!actors.has((int64_t)links[index])) continue;
			Dictionary link = actors[(int64_t)links[index]];
			link["kind"] = index == 0 ? "npc" : "chain";
			link["parent"] = head;
			link["link_index"] = index;
			if (index > 0) {
				double off = pz("SNAKE_LINK_MP") * (double)index;
				link["pos"] = arr2(el(row["pos"], 0) - ux * off, el(row["pos"], 1) - uy * off);
				Dictionary move;
				move["relativeto"] = d1("objid", (int64_t)links[index - 1]);
				move["follow"] = d1("maxdist", roundi(pz("SNAKE_LINK_MP") / 256.0));
				w_props(links[index], d1("MOVE", move));
			}
		}
		row["chain"] = links;
	}

	void sync_actor(Dictionary row, double at, const Variant &interval) override {
		if (species_of(row) != "hopper") {
			Room::sync_actor(row, at, interval);
			return;
		}
		Dictionary ai = row["ai"];
		Array state;
		state.push_back((bool)ai.get("grounded", false));
		state.push_back((bool)ai.get("birth_arc", false));
		state.push_back(ai.get("dir", Variant()));
		if (at < (double)row["send_at"] && row.get("motion_state", Variant()) == Variant(state)) return;
		double x = el(row["pos"], 0);
		double y = el(row["pos"], 1);
		double vx = el(ai["vel"], 0);
		double vy = el(ai["vel"], 1);
		double g = fz("HOPPER_GRAVITY_MP_S2");
		double cap = fz("HOPPER_FALL_CAP_MP_S");
		Dictionary props = row["props"];
		double w = props["wmp"], h = props["hmp"];
		Array points;
		Dictionary first;
		first["xmp"] = roundi(x);
		first["ymp"] = roundi(y);
		first["dt"] = (int64_t)1;
		first["pos"] = (int64_t)0;
		first["start"] = d2("xmp", roundi(x), "ymp", roundi(y));
		points.push_back(first);
		for (int64_t index = 1; index < 6; index++) {
			double t = (double)index * 0.02;
			double delay = minf(t, (double)ai.get("birth_delay", 0.0));
			double active = t - delay;
			double acceleration = minf(active, maxf(0.0, (cap - vy) / g));
			double nx = x + vx * t;
			double ny = y + vy * (delay + acceleration) + 0.5 * g * acceleration * acceleration + cap * (active - acceleration);
			if ((bool)ai.get("grounded", false)) {
				nx = x;
				ny = y;
			} else if (vy + g * active > 0.0) {
				for (int64_t i = 0; i < platforms.size(); i++) {
					Array p = platforms[i];
					double p0 = p[0], p1 = p[1], p2 = p[2];
					if (p0 <= nx + w / 2.0 && nx + w / 2.0 <= p0 + p2 && y + h <= p1 + 1.0 && ny + h >= p1) ny = p1 - h;
				}
			}
			Dictionary point;
			point["xmp"] = roundi(nx);
			point["ymp"] = roundi(ny);
			point["dt"] = (int64_t)20;
			points.push_back(point);
		}
		w_props((int64_t)row["objid"], d1("MOVE", d1("waypoint", d1("points", points))));
		row["motion_state"] = state;
		row["sent"] = AR(row["pos"]).duplicate();
		row["sent_at"] = at;
		row["send_at"] = at + 0.08;
	}

	Variant spawn_worm(double at, const Variant &position) {
		if (species_count("snake") >= (int64_t)AR(P["SNAKE_ALIVE_CAP"])[phase_index(ctl_phase())]) {
			counts["cap_skips"] = (int64_t)counts["cap_skips"] + 1;
			return Variant();
		}
		Dictionary base = spawn_props("jungle.snakehead");
		Dictionary body_props = spawn_props("jungle.snakebody");
		Dictionary tail_props = spawn_props("jungle.snaketail");
		Dictionary all[3] = { base, body_props, tail_props };
		for (Dictionary &props : all) {
			props.erase("move");
			props.erase("lifetime");
		}
		Array pos = !is_nil(position) ? Array(position) : worm_spawn_point(-1);
		double x = pos[0];
		double y = pos[1];
		int64_t hp = P["SNAKE_HEAD_HP"];
		Dictionary at_xy;
		at_xy["xmp"] = (int64_t)x;
		at_xy["ymp"] = (int64_t)y;
		Dictionary head_props = base.duplicate();
		head_props.merge(at_xy, true);
		int64_t head = create("jungle.snakehead", head_props, at, "npc", hp);
		Array chain;
		for (int64_t i = 0; i < (int64_t)P["SNAKE_BODY_COUNT"]; i++) {
			Dictionary bp = body_props.duplicate();
			bp.merge(at_xy, true);
			chain.push_back(create("jungle.snakebody", bp, at, "chain"));
		}
		Dictionary tp = tail_props.duplicate();
		tp.merge(at_xy, true);
		int64_t tail = create("jungle.snaketail", tp, at, "chain");
		attach_worm(head, chain, tail, at);
		double cx = ((double)bounds[0] + (double)bounds[2]) / 2.0;
		double cy = ((double)bounds[1] + (double)bounds[3]) / 2.0;
		double dx = cx - x;
		double dy = cy - y;
		double distance = std::sqrt(dx * dx + dy * dy);
		if (distance > 1.0) {
			DI(DI(actors[head])["ai"])["vel"] = arr2(dx / distance * pz("SNAKE_SPEED_MP_S"), dy / distance * pz("SNAKE_SPEED_MP_S"));
		}
		return head;
	}

	Array worm_spawn_point(int64_t edge) {
		Array range = P["SNAKE_SPAWN_MARGIN_RANGE_MP"];
		double margin = rng->randf_range((double)range[0], (double)range[1]);
		if (edge < 0) edge = rng->randi_range(0, 3);
		double b0 = bounds[0], b1 = bounds[1], b2 = bounds[2], b3 = bounds[3];
		if (edge == 0) return arr2(b0 - margin, b1 + (double)rng->randf() * (b3 - b1));
		if (edge == 1) return arr2(b2 + margin, b1 + (double)rng->randf() * (b3 - b1));
		if (edge == 2) return arr2(b0 + (double)rng->randf() * (b2 - b0), b1 - margin);
		double xr = b0 + (double)rng->randf() * (b2 - b0);
		Array bottom = P["SNAKE_BOTTOM_MARGIN_MP"];
		return arr2(xr, b3 - (double)rng->randf_range((double)bottom[0], (double)bottom[1]));
	}

	bool platform_has_skitter(const Array &platform) const {
		String key = slab_key(platform);
		Array values = actors.values();
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary row = values[i];
			if (species_of(row) == "skitter") {
				Variant pl = DI(row["ai"]).get("platform", Variant());
				if (!is_nil(pl) && slab_key(pl) == key) return true;
			}
		}
		return false;
	}

	Variant spawn_skitter(double at, const Variant &platform) {
		int64_t alive = 0;
		Array values = actors.values();
		for (int64_t i = 0; i < values.size(); i++) {
			if ((bool)DI(values[i])["npc"]) alive += 1;
		}
		if (alive >= (int64_t)P["NPC_CAP"] || platforms.is_empty()) {
			counts["cap_skips"] = (int64_t)counts["cap_skips"] + 1;
			return Variant();
		}
		if (is_nil(platform)) return Variant();
		Dictionary props = spawn_props("jungle.skitterup");
		Dictionary c;
		c["xmp"] = (int64_t)(el(platform, 0) + el(platform, 2) / 2.0 - 7680.0);
		c["ymp"] = (int64_t)(el(platform, 1) - 12288.0);
		c["hitpoints"] = fauna["SKITTER_HP"];
		props.merge(c, true);
		int64_t oid = create("jungle.skitterup", props, at, "npc", (int64_t)fauna["SKITTER_HP"]);
		activate_skitter(oid);
		Dictionary row = actors[oid];
		DI(row["ai"])["platform"] = platform;
		row["pos"] = arr2((double)props["xmp"], (double)props["ymp"]);
		return oid;
	}

	void roll_pass_skitters(double at, double head_x, double head_y, int64_t direction, double head_w = 172032.0) {
		if (is_nil(pass_platforms)) pass_platforms = Dictionary();
		Dictionary passed_set = pass_platforms;
		double chance = (double)AR(P["SKITTER_PASS_CHANCE"])[phase_index(ctl_phase())];
		double inset = pz("SKITTER_PASS_Y_INSET_MP");
		Array parts = boss["parts"];
		for (int64_t i = 0; i < platforms.size(); i++) {
			Array platform = platforms[i];
			String key = slab_key(platform);
			if (passed_set.has(key)) continue;
			double px = platform[0], py = platform[1], pw = platform[2], ph = platform[3];
			if (py - 12288.0 < head_y + inset || py + ph > head_y + head_w - inset) continue;
			bool passed = direction > 0 ? (head_x + head_w / 2.0 >= px + pw / 2.0) : (head_x + head_w / 2.0 <= px + pw / 2.0);
			if (!passed) continue;
			bool overlapping = false;
			for (int64_t j = 0; j < parts.size(); j++) {
				int64_t oid = parts[j];
				if (!actors.has(oid)) continue;
				Dictionary row = actors[oid];
				Dictionary props = row["props"];
				double r0 = el(row["pos"], 0), r1 = el(row["pos"], 1);
				if (r0 <= px + pw / 2.0 - 7680.0 && r0 + (double)props.get("wmp", head_w) >= px + pw / 2.0 + 7680.0 &&
						r1 + inset <= py - 12288.0 && r1 + (double)props.get("hmp", head_w) - inset >= py + ph) {
					overlapping = true;
					break;
				}
			}
			if (!overlapping) continue;
			passed_set[key] = true;
			if (platform_has_skitter(platform)) continue;
			if (rng->randf() < chance) spawn_skitter(at, platform);
		}
	}

	void world_sound(const String &name) {
		if (!has_host) return;
		Array e;
		e.push_back((int64_t)JungleRoomNative::WORLD_SOUND);
		e.push_back(name);
		effects.push_back(e);
	}
	void shake(int64_t magnitude, int64_t ms) {
		if (!has_host) return;
		Array e;
		e.push_back((int64_t)JungleRoomNative::SHAKE);
		e.push_back(magnitude);
		e.push_back(ms);
		effects.push_back(e);
	}

	void controller_event(const Dictionary &event) {
		String kind = event["kind"];
		double at = event.get("at", room_time);
		if (phase == "defeated" || phase == "done") return;
		if (kind == "boss_activate") {
			phase = "sweep";
			Array parts = boss["parts"];
			for (int64_t i = 0; i < parts.size(); i++) {
				w_props(parts[i], d2("HITPOINTS", roundi(boss_hp), "MAXHITPOINTS", roundi(boss_hp)));
			}
			boss_hp_at = at;
		} else if (kind == "boss_pass") {
			boss_pass(event, at);
		} else if (kind == "boss_hold") {
			phase = "dwell";
		} else if (kind == "phase") {
			if (has_host) {
				world_sound(String(P["PHASE_SOUND"]));
				Array s = P["PHASE_SHAKE"];
				shake(s[0], s[1]);
			}
		} else if (kind == "snake_wave") {
			int64_t edge = rng->randi_range(0, 3);
			int64_t count = event.get("count", 1);
			for (int64_t i = 0; i < count; i++) spawn_worm(at, worm_spawn_point(edge));
		} else if (kind == "skitter_wave") {
			spawn_skitter(at, Variant());
		} else if (kind == "fireshot_volley") {
			fireshot_volley(at, event.get("count", Variant()), event.get("aimed", Variant()));
		} else if (kind == "boss_defeated") {
			boss_defeated(at);
		}
	}

	void boss_pass(const Dictionary &event, double at) {
		int64_t head = boss["head"];
		double x0 = el(event["start"], 0), y0 = el(event["start"], 1);
		double x1 = el(event["end"], 0), y1 = el(event["end"], 1);
		int64_t duration_ms = maxi(1, roundi((double)event["duration_s"] * 1000.0));
		// `actors[head]` with no head (a room given no world: objects({})) is
		// where the script stops, before it changes anything; godot-cpp's
		// operator[] would put a null row there instead
		if (!actors.has(head)) return;
		Dictionary row = actors[head];
		row["start"] = arr2(x0, y0);
		row["dir"] = (int64_t)event.get("dir", x1 > x0 ? 1 : -1);
		row["pos"] = arr2(x0, y0);
		row["pos_end"] = arr2(x1, y1);
		row["pass_at"] = at;
		row["pass_dur"] = maxf(1e-3, (double)event["duration_s"]);
		pass_platforms = Dictionary();
		bool first_pass = (int64_t)counts.get("boss_passes", 0) == 0;
		double speed = std::abs(x1 - x0) / (double)row["pass_dur"];
		Array parts = AR(boss["segments"]).duplicate();
		parts.push_back(boss["tail"]);
		for (int64_t i = 0; i < parts.size(); i++) {
			int64_t part = parts[i];
			if (!actors.has(part)) continue;
			Dictionary link = actors[part];
			Array fallback;
			fallback.push_back(P["PART_SPACING"]);
			fallback.push_back((int64_t)0);
			double maxgap = (double)Array(offsets.get(part, fallback))[0];
			if (first_pass) {
				link["pos"] = arr2(x0, y0);
				Dictionary to;
				to["xmp"] = (int64_t)x0;
				to["ymp"] = (int64_t)y0;
				to["dt"] = (int64_t)1;
				to["pos"] = (int64_t)0;
				to["start"] = d2("xmp", (int64_t)x0, "ymp", (int64_t)y0);
				w_props(part, d1("MOVE", d1("to", to)));
			}
			Dictionary values;
			values["objid"] = part;
			values["start"] = arr2(x0, y0);
			values["end"] = arr2(x1, y1);
			values["duration"] = (double)row["pass_dur"];
			values["direction"] = row["dir"];
			enqueue(at + maxgap / speed, "boss_part_pass", values);
		}
		Dictionary to;
		to["xmp"] = (int64_t)x1;
		to["ymp"] = (int64_t)y1;
		to["dt"] = duration_ms;
		to["pos"] = (int64_t)0;
		to["start"] = d2("xmp", (int64_t)x0, "ymp", (int64_t)y0);
		w_props(head, d2("MOVE", d1("to", to), "FACING", (int64_t)((int64_t)row["dir"] < 0 ? 180 : 0)));
		counts["boss_passes"] = (int64_t)counts.get("boss_passes", 0) + 1;
	}

	void boss_part_pass(const Dictionary &action, double at) {
		int64_t oid = action["objid"];
		if (!actors.has(oid)) return;
		Dictionary row = actors[oid];
		Array s = action["start"];
		Array e = action["end"];
		Dictionary motion;
		motion["start"] = s;
		motion["end"] = e;
		motion["at"] = at;
		motion["duration"] = action["duration"];
		row["part_motion"] = motion;
		row["pos"] = arr2(s[0], s[1]);
		row["dir"] = action["direction"];
		Dictionary to;
		to["xmp"] = (int64_t)(double)e[0];
		to["ymp"] = (int64_t)(double)e[1];
		to["dt"] = maxi(1, roundi((double)action["duration"] * 1000.0));
		to["pos"] = (int64_t)0;
		to["start"] = d2("xmp", (int64_t)(double)s[0], "ymp", (int64_t)(double)s[1]);
		w_props(oid, d2("MOVE", d1("to", to), "FACING", (int64_t)((int64_t)row["dir"] < 0 ? 180 : 0)));
	}

	static Array part_position(const Dictionary &row, double at) {
		Variant move = row.get("part_motion", Variant());
		if (is_nil(move)) return AR(row["pos"]).duplicate();
		Dictionary mo = move;
		double f = (at - (double)mo["at"]) / (double)mo["duration"];
		f = f < 0.0 ? 0.0 : (f > 1.0 ? 1.0 : f);
		double s0 = el(mo["start"], 0), s1 = el(mo["start"], 1), e0 = el(mo["end"], 0), e1 = el(mo["end"], 1);
		return arr2(s0 + (e0 - s0) * f, s1 + (e1 - s1) * f);
	}

	Array boss_head_position(double at) const {
		Dictionary row = actors.get((int64_t)boss["head"], Dictionary());
		if (row.is_empty() || !row.has("pass_at")) return Array(row.get("pos", arr2(0.0, 0.0))).duplicate();
		double elapsed = maxf(0.0, at - (double)row["pass_at"]);
		if ((double)row["pass_dur"] <= 0.0) return AR(row["pos_end"]).duplicate();
		double f = minf(1.0, elapsed / (double)row["pass_dur"]);
		double s0 = el(row["start"], 0), s1 = el(row["start"], 1), e0 = el(row["pos_end"], 0), e1 = el(row["pos_end"], 1);
		return arr2(s0 + (e0 - s0) * f, s1 + (e1 - s1) * f);
	}

	void boss_defeated(double at) {
		phase = "defeated";
		if (ctl != nullptr) ctl->set_state("defeated");
		Array kept;
		for (int64_t i = 0; i < queue.size(); i++) {
			String k = DI(AR(queue[i])[2])["kind"];
			if (k != "controller" && k != "fireshot") kept.push_back(queue[i]);
		}
		queue = kept;
		Array hitboxes;
		Array keys = actors.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = DI(actors[keys[i]])["props"];
			if (!(bool)p.get("draw", true) && (double)p.get("damage", 0) >= 1000000.0) hitboxes.push_back((int64_t)keys[i]);
		}
		for (int64_t i = 0; i < hitboxes.size(); i++) retire(hitboxes[i], DESTROY_INTERNAL, at);
		Array parts = boss["parts"];
		for (int64_t i = 0; i < parts.size(); i++) {
			if (actors.has(parts[i])) w_props(parts[i], d1("HITBOXDAMAGE", (int64_t)0));
		}
		if (has_host) {
			Array s = P["DEATH_SHAKE"];
			shake(s[0], s[1]);
		}
		Array head_pos = boss_head_position(at);
		Array live_parts;
		for (int64_t i = 0; i < parts.size(); i++) {
			if (actors.has((int64_t)parts[i])) live_parts.push_back(parts[i]);
		}
		int64_t count = P["BOSSX_COUNT"];
		for (int64_t index = 0; index < count; index++) {
			double when = at + pz("BOSS_DEATH_S") * ((double)index + (double)rng->randf()) / (double)count;
			if (!live_parts.is_empty()) {
				Dictionary part2 = actors[(int64_t)live_parts[rng->randi_range(0, live_parts.size() - 1)]];
				double spread = 96.0 * 256.0;
				Dictionary values;
				values["x"] = AR(part2["pos"])[0];
				values["y"] = AR(part2["pos"])[1];
				values["dx"] = (double)rng->randf_range(-spread, spread);
				values["dy"] = (double)rng->randf_range(-spread, spread);
				values["part"] = part2["objid"];
				enqueue(when, "bossx", values);
			} else {
				Dictionary values;
				values["x"] = head_pos[0];
				values["y"] = head_pos[1];
				values["dx"] = 0.0;
				values["dy"] = 0.0;
				values["part"] = Variant();
				enqueue(when, "bossx", values);
			}
		}
		Dictionary head_row = actors.get((int64_t)boss["head"], Dictionary());
		death_dir = head_row.get("dir", -1);
		for (int64_t i = 0; i < parts.size(); i++) {
			if (actors.has(parts[i])) w_props(parts[i], d2("HITPOINTS", (int64_t)0, "INVULNERABLE", true));
		}
		enqueue(at + pz("BOSS_DEATH_S"), "boss_vanish", Dictionary());
	}

	void boss_vanish(double at) {
		if (has_host) shake(0, 0);
		Array parts = boss["parts"];
		for (int64_t i = 0; i < parts.size(); i++) {
			if (actors.has(parts[i])) retire(parts[i], DESTROY_LIFETIME, at);
		}
		Array kept;
		for (int64_t i = 0; i < queue.size(); i++) {
			if (DI(AR(queue[i])[2])["kind"] != Variant("boss_part_pass")) kept.push_back(queue[i]);
		}
		queue = kept;
		phase = "done";
		w_props(scene["portal"], d2("INTERACT", (int64_t)1, "DRAW", true));
		if (has_host) {
			Array e;
			e.push_back((int64_t)JungleRoomNative::VICTORY);
			effects.push_back(e);
		}
	}

	void fireshot_volley(double at, const Variant &count, Variant aimed) {
		if (!actors.has((int64_t)boss["head"])) return;
		int64_t ph = phase_index(ctl_phase());
		if (rng->randf() < (double)AR(P["FIRESHOT_EMPTY_CHANCE"])[ph]) return;
		Array all = boss["parts"];
		Array parts;
		for (int64_t i = 0; i < all.size(); i++) {
			if (actors.has((int64_t)all[i])) parts.push_back(all[i]);
		}
		if (parts.is_empty()) return;
		if (is_nil(aimed)) aimed = rng->randf() < (double)AR(P["FIRESHOT_AIM_CHANCE"])[ph];
		Array burst = AR(P["FIRESHOT_BURST_SIZE"])[ph];
		int64_t run = !is_nil(count) ? (int64_t)count : ((bool)aimed ? 1 : rng->randi_range((int64_t)burst[0], (int64_t)burst[1]));
		Array target = player_center(Variant());
		int64_t part = parts[0];
		double bd = INF;
		for (int64_t i = 0; i < parts.size(); i++) {
			Dictionary r = actors[(int64_t)parts[i]];
			Dictionary props = r["props"];
			double d = vlen(el(r["pos"], 0) + (double)props.get("wmp", 172032) / 2.0 - (double)target[0],
					el(r["pos"], 1) + (double)props.get("hmp", 172032) / 2.0 - (double)target[1]);
			if (d < bd) {
				bd = d;
				part = parts[i];
			}
		}
		for (int64_t index = 0; index < run; index++) {
			enqueue(at + (double)index * pz("FIRESHOT_RUN_GAP_S"), "fireshot", d2("part", part, "aimed", aimed));
		}
	}

	void fireshot_shot(int64_t part, double at, bool aimed) {
		if (!actors.has(part) || !actors.has((int64_t)boss["head"])) return;
		Dictionary row = actors[part];
		Dictionary head = actors[(int64_t)boss["head"]];
		int64_t direction = row.get("dir", head.get("dir", -1));
		if (direction == 0) direction = -1;
		Dictionary props = row["props"];
		double w = props.get("wmp", P["BOSS_HEAD_WMP"]);
		double h = props.get("hmp", P["BOSS_HEAD_WMP"]);
		Array position = part == (int64_t)boss["head"] ? boss_head_position(at) : part_position(row, at);
		double fw = (double)AR(P["FIRESHOT_WMP"])[0];
		double mx = (double)position[0] + w / 2.0 - fw / 2.0;
		double my = (double)position[1] + h / 2.0 - fw / 2.0;
		Array target = player_center(arr2(mx + 8192.0, my + 8192.0));
		double angle = aimed ? std::atan2((double)target[1] - my - 8192.0, (double)target[0] - mx - 8192.0)
							 : Math::deg_to_rad((double)((direction < 0 ? 180 : 0) + rng->randi_range(-90, 90)));
		double speed = (double)AR(P["FIRESHOT_SPEED_MP_S"])[0];
		Variant oid = spawn_shot("fireshot1", part, at, arr2(mx, my), arr2(gcos(angle) * speed, gsin(angle) * speed),
				arr2(0.0, 0.0), Math::rad_to_deg(angle));
		if (!is_nil(oid)) DI(actors[oid])["split_facing"] = (int64_t)(direction < 0 ? 180 : 0);
	}

	void split_fireshot(const Dictionary &row, double at) {
		Dictionary spec = DI(fauna["SHOTS"]).get(String(row["shot"]), Dictionary());
		if (spec.is_empty() || (int64_t)spec.get("children", 0) == 0) return;
		int64_t index = spec["tier"];
		double speed = (double)AR(P["FIRESHOT_SPEED_MP_S"])[index + 1 < 2 ? index + 1 : 2];
		int64_t n = AR(P["FIRESHOT_CHILDREN"])[index];
		double spacing = AR(P["FIRESHOT_SPACING_DEG"])[index];
		double base = row.get("split_facing", row["facing"]);
		double shift = ((double)DI(row["props"])["wmp"] - (double)AR(P["FIRESHOT_WMP"])[index + 1]) / 2.0;
		Array position = arr2(el(row["pos"], 0) + shift, el(row["pos"], 1) + shift);
		for (int64_t slot = 0; slot < n; slot++) {
			double degrees = base + spacing * (double)slot;
			double angle = Math::deg_to_rad(degrees);
			Variant spawned = spawn_shot(String("fireshot") + String::num_int64(index + 2), (int64_t)row["objid"], at, position,
					arr2(gcos(angle) * speed, gsin(angle) * speed), arr2(0.0, 0.0), degrees);
			if (is_nil(spawned)) break;
			if (slot == 0) w_sound(spawned, "jungle.shotsplit");
		}
	}

	void npc_tick(Dictionary row, double dt, double at) override {
		String species = species_of(row);
		if (species == "snake") {
			snake_tick(row, dt, at);
		} else if (species == "skitter") {
			skitter_tick(row, dt, at);
		} else if (species == "pod") {
			pod_tick(row, at);
		} else if (species == "hive") {
			hive_tick(row, at);
		} else if (species == "hopper") {
			hopper_tick(row, dt, at);
		}
	}

	void snake_tick(Dictionary row, double dt, double at) {
		Dictionary ai = row["ai"];
		Dictionary props = row["props"];
		double hw = (double)props.get("wmp", 12288) / 2.0, hh = (double)props.get("hmp", 12288) / 2.0;
		Variant player = target_player(el(row["pos"], 0) + hw, el(row["pos"], 1) + hh);
		double speed = pz("SNAKE_SPEED_MP_S");
		if (at >= (double)ai.get("next_lock", 0.0)) {
			if (!is_nil(player)) {
				Array c = DI(player)["center"];
				double dx = (double)c[0] - el(row["pos"], 0) - hw;
				double dy = (double)c[1] - el(row["pos"], 1) - hh;
				double distance = std::sqrt(dx * dx + dy * dy);
				if (distance > 1.0) ai["vel"] = arr2(dx / distance * speed, dy / distance * speed);
			}
			if (vlen(el(ai["vel"], 0), el(ai["vel"], 1)) < 1.0) {
				double a = Math::deg_to_rad((double)row["facing"]);
				ai["vel"] = arr2(gcos(a) * speed, gsin(a) * speed);
			}
			Array leg = P["SNAKE_LEG_S"];
			ai["next_lock"] = at + (double)rng->randf_range((double)leg[0], (double)leg[1]);
			double heading = Math::rad_to_deg(std::atan2(el(ai["vel"], 1), el(ai["vel"], 0)));
			row["facing"] = heading;
			w_props((int64_t)row["objid"], d1("FACING", roundi(heading)));
		}
		Array pos = row["pos"];
		pos[0] = (double)pos[0] + el(ai["vel"], 0) * dt;
		pos[1] = (double)pos[1] + el(ai["vel"], 1) * dt;
		if (at >= (double)ai.get("next_pose", 0.0)) {
			ai["next_pose"] = at + pz("SNAKE_POSE_S");
			ai["pose"] = (int64_t)((int64_t)ai.get("pose", 0) == 2 ? 3 : 2);
			w_props((int64_t)row["objid"], d1("POSE", ai["pose"]));
		}
		chain_tick(row);
	}

	void chain_tick(const Dictionary &row) {
		Array chain = row.get("chain", Array());
		double need = pz("SNAKE_LINK_MP");
		for (int64_t order = 1; order < chain.size(); order++) {
			if (!actors.has((int64_t)chain[order]) || !actors.has((int64_t)chain[order - 1])) continue;
			Dictionary link = actors[(int64_t)chain[order]];
			Dictionary parent = actors[(int64_t)chain[order - 1]];
			double dx = el(link["pos"], 0) - el(parent["pos"], 0);
			double dy = el(link["pos"], 1) - el(parent["pos"], 1);
			double distance = std::sqrt(dx * dx + dy * dy);
			if (distance > 1.0) {
				link["pos"] = arr2(el(parent["pos"], 0) + dx / distance * need, el(parent["pos"], 1) + dy / distance * need);
			}
		}
	}

	bool blocked(double x, double y, const Dictionary &props, const String &shot) const override {
		if (shot == "fireshot1" || shot == "fireshot2" || shot == "fireshot3") return false;
		return Room::blocked(x, y, props, shot);
	}

	void step_projectiles(double start, double end) {
		double dt = maxf(0.0, end - start);
		Array keys = actors.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant objid = keys[i];
			if (!actors.has(objid)) continue;
			Dictionary row = actors[objid];
			if (row["kind"] == Variant("fx")) {
				if (!is_nil(row["expire"]) && end >= (double)row["expire"]) retire(objid, DESTROY_LIFETIME, end);
				continue;
			}
			if (row["kind"] != Variant("projectile")) continue;
			double vx = el(row["vel"], 0), vy = el(row["vel"], 1), ax = el(row["accel"], 0), ay = el(row["accel"], 1);
			double nx = el(row["pos"], 0) + (vx + ax * dt / 2.0) * dt;
			double ny = el(row["pos"], 1) + (vy + ay * dt / 2.0) * dt;
			row["vel"] = arr2(vx + ax * dt, vy + ay * dt);
			row["pos"] = arr2(nx, ny);
			String shot = row["shot"];
			if ((shot == "fireshot1" || shot == "fireshot2") && end >= (double)row["expire"]) {
				row["send_at"] = 0.0;
				sync_actor(row, end, Variant());
				split_fireshot(row, end);
				retire(objid, DESTROY_LIFETIME, end);
				continue;
			}
			bool expire = !is_nil(row["expire"]) && end >= (double)row["expire"];
			bool block = blocked(nx, ny, row["props"], shot);
			if (expire || block) {
				row["send_at"] = 0.0;
				sync_actor(row, end, Variant());
				retire(objid, expire ? DESTROY_LIFETIME : DESTROY_INTERNAL, end);
				continue;
			}
			sync_actor(row, end, Variant());
		}
	}

	void npc_died(int64_t objid, const Dictionary &row, double at) {
		String species = species_of(row);
		if (species == "hopper") {
			hopper_burst(row, at);
		} else if (species == "snake") {
			Array chain = row.get("chain", Array());
			for (int64_t i = 0; i < chain.size(); i++) {
				int64_t oid = chain[i];
				if (oid != objid && actors.has(oid)) retire(oid, DESTROY_HITPOINTS, at);
			}
		}
		retire(objid, DESTROY_HITPOINTS, at);
		if (ctl != nullptr) {
			Array events = ctl->npc_died(objid);
			for (int64_t i = 0; i < events.size(); i++) {
				Dictionary e = events[i];
				e["at"] = at;
				enqueue(at, "controller", d1("event", e));
			}
		}
	}

	void spawn_bossx(double x, double y, double at, double dx, double dy) {
		Dictionary props = spawn_props("jungle.bossx");
		Dictionary c;
		c["xmp"] = (int64_t)(x + dx);
		c["ymp"] = (int64_t)(y + dy);
		c["lifetime"] = (int64_t)P["BOSSX_LIFETIME_MS"];
		props.merge(c, true);
		int64_t oid = create("jungle.bossx", props, at, "fx");
		DI(actors[oid])["expire"] = at + pz("BOSSX_LIFETIME_MS") / 1000.0;
		w_sound(oid, "jungle.bossx");
	}

	void step_boss(double, double end) {
		int64_t head_id = boss["head"];
		if (!actors.has(head_id)) return;
		Dictionary head = actors[head_id];
		if (!head.has("pass_at")) return;
		Array position = boss_head_position(end);
		head["pos"] = position;
		Array parts = AR(boss["segments"]).duplicate();
		parts.push_back(boss["tail"]);
		for (int64_t i = 0; i < parts.size(); i++) {
			int64_t part = parts[i];
			if (actors.has(part)) DI(actors[part])["pos"] = part_position(actors[part], end);
		}
		if (phase == "defeated") return;
		int64_t direction = head.get("dir", -1);
		bool holding = ctl != nullptr && ctl->get_state() == "dwell";
		if (!holding) roll_pass_skitters(end, position[0], position[1], direction);
		int64_t tell_id = boss.get("tell", 0);
		if (actors.has(tell_id)) {
			Dictionary tell = actors[tell_id];
			Dictionary tm = Dictionary(templates.get(String::num_int64(tell_id), Dictionary())).get("move", Dictionary());
			double offset = std::abs((double)Dictionary(tm.get("to", Dictionary())).get("xmp", P["BOSS_TELL_OFFSET_MP"]));
			tell["pos"] = arr2((double)position[0] + (double)direction * offset, position[1]);
			sync_actor(tell, end, 0.05);
		}
	}

	void slice(double dt, const Array &player_ys) {
		double start = room_time;
		double end = room_time + dt;
		Array events = ctl->step(dt, player_ys);
		for (int64_t i = 0; i < events.size(); i++) {
			Dictionary e = events[i];
			e["at"] = end;
			enqueue(end, "controller", d1("event", e));
		}
		while (!queue.is_empty() && (double)AR(queue[0])[0] <= end + 1e-9) {
			Array item = queue.pop_front();
			double at = item[0];
			Dictionary action = item[2];
			String kind = action["kind"];
			if (kind == "controller") {
				controller_event(action["event"]);
			} else if (kind == "fireshot") {
				fireshot_shot(action["part"], at, (bool)action.get("aimed", true));
			} else if (kind == "boss_part_pass") {
				boss_part_pass(action, at);
			} else if (kind == "bossx") {
				Variant part_id = action.get("part", Variant());
				Variant part = !is_nil(part_id) ? actors.get(part_id, Variant()) : Variant();
				Array base;
				if (!is_nil(part) && (int64_t)DI(part)["objid"] == (int64_t)boss["head"]) {
					base = boss_head_position(at);
				} else if (!is_nil(part)) {
					base = part_position(part, at);
				} else {
					base = arr2(action["x"], action["y"]);
				}
				spawn_bossx(base[0], base[1], at, (double)action.get("dx", 0.0), (double)action.get("dy", 0.0));
			} else if (kind == "boss_vanish") {
				boss_vanish(at);
			}
		}
		step_npcs(start, end);
		step_projectiles(start, end);
		step_pincers(start, end);
		step_boss(start, end);
		room_time = end;
	}
};

} // namespace

// ================================================================ bindings

void JungleRoomNative::_bind_methods() {
	ClassDB::bind_method(D_METHOD("mid_step", "mission", "controller", "dt", "opened"), &JungleRoomNative::mid_step);
	ClassDB::bind_method(D_METHOD("mid_damage", "mission", "controller", "id", "dealt"), &JungleRoomNative::mid_damage);
	ClassDB::bind_method(D_METHOD("mid_native_destroy", "mission", "controller", "id", "reason"),
			&JungleRoomNative::mid_native_destroy);
	ClassDB::bind_method(D_METHOD("boss_prepare", "mission"), &JungleRoomNative::boss_prepare);
	ClassDB::bind_method(D_METHOD("boss_step", "mission", "controller", "dt"), &JungleRoomNative::boss_step);
	ClassDB::bind_method(D_METHOD("boss_damage", "mission", "controller", "id", "dealt"), &JungleRoomNative::boss_damage);
	ClassDB::bind_method(D_METHOD("boss_defeat_check", "mission", "controller"), &JungleRoomNative::boss_defeat_check);
	ClassDB::bind_method(D_METHOD("boss_native_destroy", "mission", "controller", "id", "reason"),
			&JungleRoomNative::boss_native_destroy);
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
}

Variant JungleRoomNative::mid_step(const Variant &mission, Object *controller, double dt, bool opened) const {
	JungleMidController *ctl = Object::cast_to<JungleMidController>(controller);
	if (!ma::holder_ok(mission) || (controller != nullptr && ctl == nullptr)) return Variant();
	MidRoom r;
	r.load(mission);
	r.ctl = ctl;
	if (!r.prepared) r.prepare();
	if (ctl != nullptr && opened) {
		r.phase = "idle";
		Array begin = ctl->begin();
		for (int64_t i = 0; i < begin.size(); i++) r.action(begin[i]);
	}
	if (ctl != nullptr) {
		double end = r.room_time + dt;
		while (r.room_time < end - 1e-9) {
			double target = minf(end, r.room_time + 1.0 / 60.0);
			Array events = ctl->step(target - r.room_time);
			for (int64_t i = 0; i < events.size(); i++) {
				Dictionary e2 = events[i];
				r.advance_world(r.room_time, (double)e2["at"]);
				r.action(e2);
			}
			r.advance_world(r.room_time, target);
		}
	}
	r.save();
	return r.effects;
}

Variant JungleRoomNative::mid_damage(const Variant &mission, Object *controller, int64_t id, int64_t dealt) const {
	JungleMidController *ctl = Object::cast_to<JungleMidController>(controller);
	if (!ma::holder_ok(mission) || (controller != nullptr && ctl == nullptr)) return Variant();
	MidRoom r;
	r.load(mission);
	r.ctl = ctl;
	if (!r.actors.has(id) || dealt <= 0) return r.effects;
	Dictionary row = r.actors[id];
	if (id == r.mouth_id) {
		if (ctl == nullptr) return r.effects;
		r.counts["native_damage"] = (int64_t)r.counts["native_damage"] + 1;
		Array events = ctl->add_damage((double)dealt);
		for (int64_t i = 0; i < events.size(); i++) r.action(events[i]);
		if (r.actors.has(id)) {
			row["hp"] = ctl->get_hp();
			r.w_props(id, d1("HITPOINTS", ceili(ctl->get_hp())));
		}
		r.save();
		return r.effects;
	}
	String k = row["kind"];
	if (!one_of(k, { "npc", "projectile", "fx" })) return r.effects;
	if (!is_nil(row["hp"])) {
		r.counts["native_damage"] = (int64_t)r.counts["native_damage"] + 1;
		row["hp"] = (double)row["hp"] - (double)dealt;
		if ((double)row["hp"] <= 0.0) {
			r.npc_died(id, row, r.room_time);
		} else {
			r.w_props(id, d1("HITPOINTS", ceili((double)row["hp"])));
		}
	}
	r.save();
	return r.effects;
}

Variant JungleRoomNative::mid_native_destroy(const Variant &mission, Object *controller, int64_t id, int64_t reason) const {
	JungleMidController *ctl = Object::cast_to<JungleMidController>(controller);
	if (!ma::holder_ok(mission) || (controller != nullptr && ctl == nullptr)) return Variant();
	MidRoom r;
	r.load(mission);
	r.ctl = ctl;
	if (!r.actors.has(id)) return r.effects;
	Dictionary row = r.actors[id];
	if (id == r.mouth_id) {
		if (ctl != nullptr && reason == DESTROY_HITPOINTS) {
			Array events = ctl->add_damage(ctl->get_hp());
			for (int64_t i = 0; i < events.size(); i++) r.action(events[i]);
			r.save();
		}
		return r.effects;
	}
	String k = row["kind"];
	if (!one_of(k, { "npc", "projectile", "fx" })) return r.effects;
	r.counts["native_destroy"] = (int64_t)r.counts["native_destroy"] + 1;
	String species = species_of(row);
	if (species == "pod" && reason == DESTROY_LIFETIME) {
		r.pod_fire(row, r.room_time);
	} else if (species == "chrysalis" && reason == DESTROY_LIFETIME) {
		r.transform(row, "jungle.spitter", "spitter", 600, r.room_time);
	} else {
		r.retire(id, reason, r.room_time, true);
	}
	r.save();
	return r.effects;
}

Variant JungleRoomNative::boss_prepare(const Variant &mission) const {
	if (!ma::holder_ok(mission)) return Variant();
	BossRoom r;
	r.load(mission);
	if (!r.prepared) r.prepare();
	r.save();
	return r.effects;
}

Variant JungleRoomNative::boss_step(const Variant &mission, Object *controller, double dt) const {
	JungleBossController *ctl = Object::cast_to<JungleBossController>(controller);
	if (!ma::holder_ok(mission) || ctl == nullptr) return Variant();
	BossRoom r;
	r.load(mission);
	r.ctl = ctl;
	// player_ys: each player's box centred on the head's height
	double head_height = Dictionary(r.templates[String::num_int64((int64_t)r.boss["head"])]).get("hmp", 172032);
	Array player_ys;
	for (int64_t i = 0; i < r.players.size(); i++) {
		Dictionary p = r.players[i];
		player_ys.push_back((double)p["ymp"] + ((double)p["hmp"] - head_height) / 2.0);
	}
	// MissionAdapter.slice_count
	int64_t slices = maxi(1, ceili(dt * 60.0 - 1e-6));
	for (int64_t i = 0; i < slices; i++) r.slice(dt / (double)slices, player_ys);
	r.save();
	return r.effects;
}

Variant JungleRoomNative::boss_damage(const Variant &mission, Object *controller, int64_t id, int64_t dealt) const {
	JungleBossController *ctl = Object::cast_to<JungleBossController>(controller);
	if (!ma::holder_ok(mission) || (controller != nullptr && ctl == nullptr)) return Variant();
	BossRoom r;
	r.load(mission);
	r.ctl = ctl;
	Array out;
	bool guard = false;
	if (r.actors.has(id) && dealt > 0) {
		Dictionary row = r.actors[id];
		r.counts["native_damage"] = (int64_t)r.counts["native_damage"] + 1;
		if (AR(r.boss["parts"]).has(id) && ctl != nullptr) {
			ctl->add_damage((double)dealt);
			int64_t remaining = maxi(1, ceili(ctl->remaining_hp()));
			if (remaining <= 1 || r.room_time >= r.boss_hp_at) {
				Array parts = r.boss["parts"];
				for (int64_t i = 0; i < parts.size(); i++) {
					r.w_props(parts[i], d2("HITPOINTS", remaining, "MAXHITPOINTS", roundi(r.boss_hp)));
				}
				r.boss_hp_at = r.room_time + 0.05;
			}
			guard = true;
		} else if (!is_nil(row["hp"])) {
			row["hp"] = (double)row["hp"] - (double)dealt;
			if ((double)row["hp"] <= 0.0) {
				r.npc_died(id, row, r.room_time);
			} else {
				r.w_props(id, d1("HITPOINTS", ceili((double)row["hp"])));
			}
		}
		r.save();
	}
	out.push_back(r.effects);
	out.push_back(guard);
	return out;
}

Variant JungleRoomNative::boss_defeat_check(const Variant &mission, Object *controller) const {
	JungleBossController *ctl = Object::cast_to<JungleBossController>(controller);
	if (!ma::holder_ok(mission) || ctl == nullptr) return Variant();
	BossRoom r;
	r.load(mission);
	r.ctl = ctl;
	if (ctl->defeated() && r.phase != "defeated" && r.phase != "done") {
		r.boss_defeated(r.room_time);
		r.save();
	}
	return r.effects;
}

Variant JungleRoomNative::boss_native_destroy(const Variant &mission, Object *controller, int64_t id, int64_t reason) const {
	JungleBossController *ctl = Object::cast_to<JungleBossController>(controller);
	if (!ma::holder_ok(mission) || (controller != nullptr && ctl == nullptr)) return Variant();
	BossRoom r;
	r.load(mission);
	r.ctl = ctl;
	if (!r.actors.has(id)) return r.effects;
	Dictionary row = r.actors[id];
	r.counts["native_destroy"] = (int64_t)r.counts["native_destroy"] + 1;
	String k = row["kind"];
	if (!one_of(k, { "npc", "projectile", "chain", "fx" })) {
		r.save();
		return r.effects;
	}
	String species = species_of(row);
	if (species == "pod" && reason == DESTROY_LIFETIME) {
		r.pod_fire(row, r.room_time);
		r.save();
		return r.effects;
	}
	if (k == "projectile" && reason == DESTROY_LIFETIME) r.split_fireshot(row, r.room_time);
	if (species == "snake") {
		Array chain = row.get("chain", Array());
		for (int64_t i = 0; i < chain.size(); i++) {
			int64_t oid = chain[i];
			if (oid != id) r.retire(oid, reason, r.room_time);
		}
		if (ctl != nullptr) {
			Array events = ctl->npc_died(id);
			for (int64_t i = 0; i < events.size(); i++) {
				Dictionary e = events[i];
				e["at"] = r.room_time;
				r.enqueue(r.room_time, "controller", d1("event", e));
			}
		}
	}
	r.retire(id, reason, r.room_time, true);
	r.save();
	return r.effects;
}
