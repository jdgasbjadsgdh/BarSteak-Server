// The Elite Lab's boss (Zomputer C2) in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/lab_hard/session.py LabHardLiveSession with claw_attacks.py
// ClawAttacks and participants.DamageTargetLock, over the headless pieces in
// fullrun_lab_hard_core.h, with the run room's objects bound as its templates
// (etl_run/encounters.py _bind_templates).

#include "fullrun_boss_guard.h"
#include "fullrun_lab_encounters.h"
#include "fullrun_lab_hard_core.h"

#include <deque>
#include <memory>

using namespace godot;

namespace fullrun {
namespace lab {

namespace {

constexpr double PI = 3.141592653589793;

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
double dist(std::array<double, 2> a, std::array<double, 2> b) { return py::hypot(a[0] - b[0], a[1] - b[1]); }
double deg(double r) { return r * (180.0 / PI); }
double rad(double d) { return d * (PI / 180.0); }

// lab_hard/scene.normalize_props
Variant normalize_props(const Layouts &layouts, const String &type_name, const Variant &value) {
	if (value.get_type() != Variant::DICTIONARY) {
		return value;
	}
	Dictionary fields;
	Array rows = hsub(layouts.types, String(type_name).utf8().get_data()).get("fields", Array());
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary f = rows[i];
		fields[f["name"]] = f;
	}
	Dictionary in = value, out;
	Array keys = in.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		String name = py::to_str(keys[i]);
		if (!fields.has(name) && fields.has(name + "_")) {
			name = name + "_";
		}
		Variant item = in[keys[i]];
		if (fields.has(name)) {
			String child = ((Dictionary)fields[name]).get("item", String());
			if (!child.is_empty()) {
				if (item.get_type() == Variant::DICTIONARY) {
					item = normalize_props(layouts, child, item);
				} else if (item.get_type() == Variant::ARRAY) {
					Array a = item, b;
					for (int64_t j = 0; j < a.size(); j++) {
						b.push_back(a[j].get_type() == Variant::DICTIONARY ? normalize_props(layouts, child, a[j]) : a[j]);
					}
					item = b;
				}
			}
		}
		out[name] = item;
	}
	return out;
}

std::array<double, 2> center_of(const PlayerState *p) { return { (double)p->cx(), (double)p->cy() }; }
std::tuple<int64_t, int64_t> identity(const PlayerState *p) { return { p->worldid, p->objid }; }
std::tuple<int64_t, int64_t, int64_t> life_identity(const PlayerState *p) {
	Variant life = p->raw.get("life_id", (int64_t)0);
	return { p->worldid, p->objid, py::truthy(life) ? py::to_int(life) : 0 };
}
// participants.nearest
const PlayerState *nearest(const std::vector<const PlayerState *> &players, std::array<double, 2> origin) {
	const PlayerState *best = nullptr;
	double bd = 0;
	for (const PlayerState *p : players) {
		auto c = center_of(p);
		double d = (c[0] - origin[0]) * (c[0] - origin[0]) + (c[1] - origin[1]) * (c[1] - origin[1]);
		if (best == nullptr || d < bd || (d == bd && identity(p) < identity(best))) {
			best = p;
			bd = d;
		}
	}
	return best;
}

// participants.DamageTargetLock
class DamageTargetLock {
public:
	double interval = 10., override_chance = .1;
	std::optional<std::tuple<int64_t, int64_t, int64_t>> key;
	double next_check = 0.;
	std::deque<std::tuple<double, std::tuple<int64_t, int64_t, int64_t>, double>> events;

	void add_damage(const PlayerState *player, double value, double at) {
		if (player == nullptr || value <= 0) {
			return;
		}
		auto k = life_identity(player);
		double amount = value;
		if (!events.empty() && std::get<0>(events.back()) == at && std::get<1>(events.back()) == k) {
			amount += std::get<2>(events.back());
			events.pop_back();
		}
		events.push_back({ at, k, amount });
	}
	const PlayerState *select(const std::vector<const PlayerState *> &candidates, std::array<double, 2> origin, double now, double reach, PyRandom &rng) {
		std::map<std::tuple<int64_t, int64_t, int64_t>, const PlayerState *> live;
		for (auto *p : candidates) {
			live[life_identity(p)] = p;
		}
		if (now < next_check && key && live.count(*key)) {
			return live[*key];
		}
		next_check = now + interval;
		while (!events.empty() && std::get<0>(events.front()) < now - interval) {
			events.pop_front();
		}
		std::map<std::tuple<int64_t, int64_t, int64_t>, double> damage;
		for (auto &[t, k, v] : events) {
			if (live.count(k)) {
				damage[k] += v;
			}
		}
		std::vector<const PlayerState *> contributors;
		for (auto *p : candidates) {
			if (damage.count(life_identity(p)) && damage[life_identity(p)] > 0) {
				contributors.push_back(p);
			}
		}
		const PlayerState *target = nearest(contributors.empty() ? candidates : contributors, origin);
		const PlayerState *best = nullptr;
		for (auto *p : contributors) {
			if (dist(center_of(p), origin) > reach) {
				continue;
			}
			if (best == nullptr) {
				best = p;
				continue;
			}
			auto a = std::make_tuple(-damage[life_identity(p)], dist(center_of(p), origin), identity(p));
			auto b = std::make_tuple(-damage[life_identity(best)], dist(center_of(best), origin), identity(best));
			if (a < b) {
				best = p;
			}
		}
		if (best) {
			target = best;
		}
		std::vector<const PlayerState *> others;
		for (auto *p : candidates) {
			if (p != target && dist(center_of(p), origin) <= reach) {
				others.push_back(p);
			}
		}
		if (!others.empty() && rng.random() < override_chance) {
			target = others[(size_t)rng.choice_index((int64_t)others.size())];
		}
		key.reset();
		if (target) {
			key = life_identity(target);
		}
		return target;
	}
};

std::vector<const PlayerState *> active_players(const Bridge *bridge) {
	std::vector<const PlayerState *> out;
	for (int64_t key : bridge->players.order) {
		const PlayerState *p = bridge->players.find(key);
		if (!p->alive || py::truthy(p->raw.get("spectator", false))) {
			continue;
		}
		Variant loaded = p->raw.get("loaded", true);
		if (loaded.get_type() == Variant::BOOL && !(bool)loaded) {
			continue;
		}
		if (p->maxhp > 0 && p->hp <= 0) {
			continue;
		}
		out.push_back(p);
	}
	return out;
}

const std::map<std::string, std::pair<int64_t, int64_t>> BOSS_ANIM = { { "SHOOT", { 1, 1320 } }, { "SHOOT4", { 2, 396 } }, { "SHOOT3", { 4, 1320 } },
	{ "SUMMON", { 5, 2640 } }, { "SHOOT2", { 6, 1320 } }, { "DESTROY", { 7, 1848 } }, { "INTERACT", { 8, 594 } }, { "INTERACT2", { 9, 264 } } };

struct Bullet {
	double x, y, vx, vy, born, next_move;
	double lifetime = 6.5;
	bool spike = false;
};
struct Add {
	double hp, max, expire;
	Variant anchor;
};
struct Arm {
	double start, expire, next_move;
	std::vector<std::array<double, 4>> points;
	size_t cursor = 0;
	bool landed = false;
	std::optional<Dictionary> anchor; // objid, box, hit
	std::array<double, 4> anchor_box{ 0, 0, 0, 0 };
	Dictionary recipe;
	double half[2];
	std::vector<std::pair<double, int64_t>> poses;
};
struct Seeker {
	double hp, max, x, y, next_move, next_shot, period;
	std::string mode = "approach";
	double pause_until = 0., last_shot = -999., wmp = 12288, hmp = 12288;
	std::array<double, 2> recoil_velocity{ 0, 0 };
	double recoil_until = 0;
	std::array<double, 2> retreat_dir{ 0, 0 };
	double retreat_left = 0, retreat_end = 0;
	bool has_sent = false;
	int64_t sent[2] = { 0, 0 };
};
struct Front {
	std::array<double, 2> origin;
	int64_t dir;
	double born;
	int64_t index;
	Array trail;
	bool sound;
};
struct ClawStep {
	double at;
	int64_t claw;
	double dx, dy;
	std::array<double, 2> rest;
	std::optional<int64_t> facing;
};
struct ClawState {
	std::string mode;
	std::array<double, 2> target;
	double due;
};
struct WallMember {
	int64_t wall;
	double home_at, home_done;
};
struct WallGroup {
	double start, home_at;
	std::vector<WallMember> members;
};

class Session : public Encounter {
public:
	// LabHardLiveSession constants
	const double BULLET_SPEED = 440.0 * 256.0, BULLET_LIFETIME = 6.5, BULLET_MOVE_STEP = 0.05, ARM_MOVE_STEP = 0.05, CLAW_SPED_MP_S = 157000,
				 SPIKE_PLATFORM_ARMING_S = 1.0, SPIKE_GRAVITY_MP_S2 = 20000.0, WALL_PULL_DEPTH = 64 * 256, WALL_MIN_GAP_PX = 160, WALL_NEAR_RANGE_PX = 500,
				 WALL_NEAR_GAP_PX = 280, WALL_FAR_GAP_CAP_PX = 360, WALL_MIN_MOVE_S = 0.001, CLAW_TELEGRAPH_S = 1.122, CLAW_REACH_MP_S = 156314.0,
				 WALL_LINK_DELAY_S = 0.2, CLAW_DRAG_MP_S = 78080.0, WALL_RETURN_SPED_MP_S = 78080.0, WALL_HOLD_SECONDS = 14.5, ADD_LIFETIME = 60.0,
				 SEEKER_SPED = 58009, SEEKER_MOVE_STEP = 0.05, SBULLET_SPED = 77621, SBULLET_LIFETIME = 8.0, SEEKER_FIRE_DELAY = 2.114,
				 SEEKER_FIRE_PERIOD = 2.355, DEATH_BURST_SECONDS = 2.6, DEATH_CORPSE_DELAY = 2.765, DEATH_LOOT_DELAY = 2.761, DEATH_END = 6.0,
				 BOSS_MOVE_STEP = 0.05, BOSS_INERTIA_TAU = 2.5, BOSS_PURSUIT_LAG_S = 0.75;
	const int64_t WALL_MOVE_MS = 1700, ADD_HITPOINTS = 75, SEEKER_HITPOINTS = 200, SBULLET_DAMAGE = 30, DEATH_BURSTS = 45, BOSS_MOVE_MS = 50,
				  BULLET_MOVE_MS = 50, ARM_MOVE_MS = 50;
	const double BOSS_SPEED[5] = { 0.0, 20000.0, 19000.0, 62000.0, 80000.0 };

	Transport *server;
	Bridge *bridge;
	std::shared_ptr<Layouts> layouts;
	DeltaBatch batch;
	HardPack pack;
	PyRandom rng;
	std::unique_ptr<SupplyDrops> supplies;
	std::deque<Dictionary> pending_loot;
	std::string phase = "waiting", error;
	double phase_time = 0., room_time = 0.;
	const PlayerState *player = nullptr;
	std::unique_ptr<BossController> controller;
	// The game's own run (Pack::game, fullrun_etl.cpp): HITPOINTS on the
	// Zomputer is the current phase's damage still required, at least 1 (a
	// phase that waits only for its timer, or whose damage is done, shows 1).
	// The reference keeps its template's 1 throughout, which the
	// original-client server turned into a 1,000,000 damage pool: SBPE showed
	// the Temple of the Lost boss with 1,000,000 HP. USER-REPORTED 2026-11-09:
	// "some bosses have wayyyy to much health". Transcripts (live_hp false)
	// are unchanged.
	bool live_hp = false;
	int64_t boss_hp_sent = -1;
	std::array<double, 2> boss_pos{ 0, 0 }, boss_vel{ 0, 0 };
	double ring_base = 0.;
	int64_t next_objid = 9000;
	OrderedMap<int64_t, Bullet> bullets;
	OrderedMap<int64_t, Add> adds;
	OrderedMap<int64_t, Arm> arms;
	std::unique_ptr<ArenaMotion> motion;
	bool gas_on = false;
	struct Gas {
		bool active;
		String axis;
		std::array<double, 2> origin;
		double front_speed, spawn_interval, first_offset, cell_mp, gap_mp, lifetime_s;
		std::vector<Front> fronts;
	};
	std::optional<Gas> gas;
	std::optional<int64_t> gas_wall_choice;
	OrderedMap<int64_t, double> blasers, gas_cores;
	std::optional<std::array<double, 2>> special_gas_origin;
	int64_t spike_balls = 0;
	OrderedMap<int64_t, Seeker> seekers;
	int64_t seeker_shots = 0;
	double death_time = 0.;
	int64_t death_bursts = 0;
	OrderedMap<int64_t, double> death_fx;
	bool corpse_done = false, loot_done = false, boss_destroyed = false, boss_parts_removed = false;
	double total_boss_damage = 0.;
	std::vector<ClawStep> claw_steps;
	std::vector<std::tuple<double, int64_t, int64_t>> claw_facings;
	std::map<int64_t, double> claw_busy;
	std::vector<std::pair<double, Dictionary>> pending_seekers;
	std::map<String, WallGroup> wall_groups;
	OrderedMap<String, std::vector<Dictionary>> pending_wall_groups;
	std::vector<std::tuple<double, int64_t, Variant>> pending_shakes;
	using History = std::deque<std::array<double, 3>>;
	std::shared_ptr<History> player_history = std::make_shared<History>();
	std::map<std::tuple<int64_t, int64_t, int64_t>, std::shared_ptr<History>> player_histories;
	DamageTargetLock movement_targets;
	double wall_pull_busy_until = 0., wall_return_park_until = 0., wall_hold_until = 0., boss_move_due = 0., fight_room_start = 0.;
	bool boss_pull_stopped = false;
	double wire_time_ms = 0.;
	int64_t sent_time_ms = 0, frames = 0;
	// ClawAttacks
	Dictionary claw_policy;
	bool claws_enabled = false;
	OrderedMap<int64_t, ClawState> claw_states;
	std::map<int64_t, double> claw_ready;
	double claw_scan_at = 0.;
	std::optional<double> claw_started;

	Session(Transport *p_server, Bridge *p_bridge, Archive &archive, const Dictionary &recipe, int64_t seed) :
			server(p_server), bridge(p_bridge), layouts(p_server->layouts), batch(p_server->layouts, 1), rng(seed) {
		const std::string root = "maps/lab_hard/", rules = root + "rules/";
		auto load = [&](const std::string &path) { return archive.has(path) ? (Dictionary)py::deepcopy(archive.json(path)) : Dictionary(); };
		pack.scene = load(root + "scene.json");
		pack.phase_doc = load(root + "phases.json");
		pack.cadence = load(root + "cadence.json");
		pack.dynamic_templates = load(root + "dynamic-templates.json");
		pack.gas_mode = load(rules + "gas-mode.json");
		pack.line_gas = load(rules + "line-gas.json");
		pack.attack_policy = load(rules + "attack-policy.json");
		pack.seeker_policy = load(rules + "seeker-policy.json");
		pack.add_mechanics = load(rules + "add-mechanics.json");
		pack.claw_motion = load(rules + "claw-motion.json");
		pack.arm_motion = load(rules + "arm-motion.json");
		pack.boss_movement = load(rules + "boss-movement.json");
		pack.special_gas = load(rules + "special-gas.json");
		pack.death_sequence = load(rules + "death-sequence.json");
		// etl_run/encounters._bind_templates
		Dictionary objects = py::deepcopy(recipe["objects"]);
		Array keys = objects.keys();
		Dictionary inventory;
		Array walls;
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary props = objects[keys[i]];
			pack.templates[py::to_str(keys[i])] = props;
			Variant vid = props.get("vid", "");
			if (!inventory.has(vid)) {
				inventory[vid] = Array();
			}
			((Array)inventory[vid]).push_back(keys[i]);
			if (vid == Variant("lab.crushwall")) {
				Dictionary w = props.duplicate(false);
				w["objid"] = keys[i];
				walls.push_back(w);
			}
		}
		pack.scene["inventory"] = inventory;
		pack.scene["walls"] = walls;
		claw_policy = hsub(pack.attack_policy, "claw");
		claws_enabled = py::truthy(claw_policy.get("enabled", Variant()));
		supplies = std::make_unique<SupplyDrops>(server, &error, "lab_hard", SupplyDrops::os_random());
		Dictionary boss = pack.tmpl(pack.boss_objid());
		boss_pos = { hnum(boss, "xmp"), hnum(boss, "ymp") };
		motion = std::make_unique<ArenaMotion>(&pack, &boss_pos);
	}

	DeltaBatch *delta_batch() override { return &batch; }
	void set_bridge(Bridge *p) override { bridge = p; }
	// USER-REQUESTED 2026-11-12 ("the completion screen should come right
	// after the boss dies"). MEASURED (the 2 live Elite Temple of the Lost
	// kills, etl_captures 11-01 18:10:47 and 21:51:07): STAT_DEED and the
	// boss chest reach the client 21-42 ms before the boss's removal (its
	// corpse, the shake stopping, the lobbyportal drawn), 2.75-2.84 s after
	// its death began. The reference ends the death 6.0 s in (DEATH_END,
	// 3.235 s after the removal); the game's run counts the room won at the
	// removal while the death phase itself (bullets, explosions) runs on.
	bool done() const override { return phase == "done" || (live_hp && boss_destroyed); }
	std::vector<const PlayerState *> combat_players() { return active_players(bridge); }

	int64_t alloc() {
		next_objid += 1;
		while (pack.templates.has(String::num_int64(next_objid))) {
			next_objid += 1;
		}
		return next_objid;
	}
	Dictionary wire(const String &vid) {
		Dictionary props = pack.dynamic_templates.has(vid) ? ((Dictionary)pack.dynamic_templates[vid]).duplicate(false) : Dictionary();
		if (props.is_empty()) {
			Array keys = pack.templates.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				Dictionary p = pack.templates[keys[i]];
				if (p.get("vid", Variant()) == Variant(vid)) {
					props = p.duplicate(false);
					break;
				}
			}
		}
		props.erase("move");
		props.erase("move_");
		return normalize_props(*layouts, "Properties", props);
	}
	std::array<double, 2> boss_center() {
		Dictionary t = pack.tmpl(pack.boss_objid());
		return { boss_pos[0] + (double)(int64_t)(hnum(t, "wmp") / 2), boss_pos[1] + (double)(int64_t)(hnum(t, "hmp") / 2) };
	}
	int64_t phase_index() const { return controller ? controller->machine.index : 0; }

	int64_t anim_time(const std::string &name) {
		auto a = BOSS_ANIM.at(name);
		Array specs = harr(pack.phase_doc.get("phases", Variant()));
		int64_t index = phase_index();
		if (0 <= index && index < specs.size()) {
			Dictionary row = hsub(hsub(specs[index], "boss_anims"), name.c_str());
			if (py::truthy(row.get("time_ms", Variant()))) {
				return py::to_int(row["time_ms"]);
			}
		}
		return a.second;
	}
	void anim(const std::string &name) {
		auto f = BOSS_ANIM.find(name);
		if (f != BOSS_ANIM.end()) {
			batch.animprops(pack.boss_objid(), f->second.first, anim_time(name));
		}
	}

	// ----------------------------------------------------------- players

	void track_player() {
		auto players = combat_players();
		std::set<std::tuple<int64_t, int64_t, int64_t>> live;
		for (auto *p : players) {
			auto key = life_identity(p);
			live.insert(key);
			auto f = player_histories.find(key);
			std::shared_ptr<History> history;
			if (f == player_histories.end()) {
				history = (players.size() == 1 && player_histories.empty()) ? player_history : std::make_shared<History>();
				player_histories[key] = history;
			} else {
				history = f->second;
			}
			auto c = center_of(p);
			if (!history->empty() && history->back()[0] == room_time) {
				history->back() = { room_time, c[0], c[1] };
			} else {
				history->push_back({ room_time, c[0], c[1] });
				if (history->size() > 180) {
					history->pop_front();
				}
			}
		}
		for (auto it = player_histories.begin(); it != player_histories.end();) {
			it = live.count(it->first) ? std::next(it) : player_histories.erase(it);
		}
		if (player != nullptr) {
			auto f = player_histories.find(life_identity(player));
			if (f != player_histories.end()) {
				player_history = f->second;
			}
		}
	}
	std::optional<std::array<double, 2>> lagged_center(double lag, const PlayerState *p = nullptr) {
		if (p == nullptr) {
			p = player;
		}
		if (p == nullptr) {
			return std::nullopt;
		}
		std::shared_ptr<History> history;
		auto f = player_histories.find(life_identity(p));
		if (f != player_histories.end()) {
			history = f->second;
		} else if (p == player) {
			history = player_history;
		}
		if (!history || history->empty()) {
			return center_of(p);
		}
		double when = room_time - lag;
		for (auto it = history->rbegin(); it != history->rend(); ++it) {
			if ((*it)[0] <= when + 1e-9) {
				return std::array<double, 2>{ (*it)[1], (*it)[2] };
			}
		}
		return std::array<double, 2>{ history->front()[1], history->front()[2] };
	}
	double aim_angle(double x, double y) {
		if (player == nullptr) {
			return 90.0;
		}
		auto c = center_of(player);
		return deg(std::atan2(c[1] - y, c[0] - x));
	}
	std::optional<double> aim_deg() {
		if (player == nullptr) {
			return std::nullopt;
		}
		auto t = lagged_center(0.0);
		if (!t) {
			return std::nullopt;
		}
		auto c = boss_center();
		return py::mod(deg(std::atan2((*t)[1] - c[1], (*t)[0] - c[0])), 360.0);
	}
	double aim_angle_lagged(double x, double y, double lag) {
		if (player == nullptr) {
			return 90.0;
		}
		double when = room_time - lag;
		std::optional<std::array<double, 2>> p;
		for (auto it = player_history->rbegin(); it != player_history->rend(); ++it) {
			if ((*it)[0] <= when + 1e-6) {
				p = std::array<double, 2>{ (*it)[1], (*it)[2] };
				break;
			}
		}
		if (!p) {
			p = center_of(player);
		}
		return deg(std::atan2((*p)[1] - y, (*p)[0] - x));
	}

	void sync_player() {
		const PlayerState *state = bridge->player();
		if (state != nullptr) {
			player = state;
		}
		std::optional<std::vector<const PlayerState *>> damage_players;
		Array events = bridge->poll_events();
		for (int64_t i = 0; i < events.size(); i++) {
			if (events[i].get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary event = events[i];
			if (event.has("ownerid") && (py::truthy(event["ownerid"]) ? py::to_int(event["ownerid"]) : 0) != 1) {
				continue;
			}
			Variant kind = event.get("kind", Variant());
			Variant vv = event.get("victim", Variant());
			int64_t victim = py::truthy(vv) ? py::to_int(vv) : 0;
			if (kind == Variant("destroy")) {
				Variant r = event.get("reason", Variant());
				if (py::eq(r, (int64_t)2) || r == Variant("HITPOINTS") || r == Variant("DESTROYREASON_HITPOINTS")) {
					if (adds.has(victim)) {
						damage_add(victim, adds.find(victim)->hp);
					} else if (seekers.has(victim)) {
						damage_seeker(victim, seekers.find(victim)->hp);
					}
					continue;
				}
			}
			if (kind != Variant("damage")) {
				continue;
			}
			Variant val = event.get("value", Variant());
			int64_t value = py::truthy(val) ? py::to_int(val) : 0;
			if (value <= 0) {
				continue;
			}
			if (victim == pack.boss_objid()) {
				if (phase == "fighting" && controller) {
					controller->add_damage((double)value);
					total_boss_damage += (double)value;
					publish_boss_hp();
					if (!damage_players) {
						damage_players = combat_players();
					}
					const PlayerState *reporter = nullptr;
					Variant source = event.get("player_id", Variant());
					if (source.get_type() == Variant::ARRAY && ((Array)source).size() >= 2) {
						Array s = source;
						for (auto *p : *damage_players) {
							if (identity(p) == std::make_tuple(py::to_int(s[0]), py::to_int(s[1]))) {
								reporter = p;
							}
						}
					}
					if (reporter == nullptr && damage_players->size() == 1 && source.get_type() == Variant::NIL &&
							event.get("authority", Variant()) != Variant("environment-damage/1")) {
						reporter = (*damage_players)[0];
					}
					movement_targets.add_damage(reporter, (double)value, room_time);
				}
			} else if (adds.has(victim)) {
				damage_add(victim, (double)value);
			} else if (seekers.has(victim)) {
				damage_seeker(victim, (double)value);
			}
		}
		player = movement_targets.select(combat_players(), boss_center(), room_time, num(claw_policy.get("max_reach_mp", (int64_t)140000)), rng);
	}

	// The zomputer's hits do nothing once its phase's required damage is dealt
	// (PhaseMachine::step moves on at the phase's time) and outside the fight.
	// The rule and what a refusal does: fullrun_boss_guard.h.
	BossGuard guard;
	void sync_boss_guard() {
		bool fighting = controller && phase == "fighting" && !controller->machine.finished;
		guard.sync(live_hp, fighting,
				fighting && BossGuard::spent(controller->machine.damage_in_phase, controller->machine.spec().damage_required));
	}

	void publish_boss_hp() {
		if (!live_hp || !controller || controller->machine.finished) {
			return;
		}
		const PhaseMachine &m = controller->machine;
		int64_t left = std::max<int64_t>(1, (int64_t)std::ceil(m.spec().damage_required - m.damage_in_phase));
		if (left != boss_hp_sent) {
			batch.modify(pack.boss_objid(), "HITPOINTS", left);
			boss_hp_sent = left;
		}
	}

	// ------------------------------------------------------------- events

	void handle_event(const Dictionary &event) {
		String kind = event.get("kind", "");
		if (kind == "boss_anim") {
			if (event.get("animid", Variant()).get_type() != Variant::NIL) {
				batch.animprops(pack.boss_objid(), py::to_int(event["animid"]), py::to_int(event["time_ms"]));
			} else {
				Variant a = event.get("anim", Variant());
				anim(py::truthy(a) ? py::utf8(a) : "SHOOT");
			}
		} else if (kind == "phase_change") {
			Variant a = event.get("anim", Variant());
			anim(py::truthy(a) ? py::utf8(a) : "INTERACT2");
			batch.shake(6, (int64_t)1500);
			if (event.get("phase", Variant()) == Variant("p2")) {
				batch.modify(pack.boss_objid(), "VID", Variant(), Variant(), "lab.zomputer");
			}
			publish_boss_hp();
		} else if (kind == "volley") {
			emit_volley(event);
		} else if (kind == "arm_pull") {
			emit_arm(event);
		} else if (kind == "seeker_spawn") {
			spawn_seeker_wave(event);
		} else if (kind == "wall_pull") {
			String key = key_of({ event.get("phase_index", Variant()), event.has("wall_group") ? event["wall_group"] : event.get("group_at", Variant()),
					event.get("loop", (int64_t)0) });
			std::vector<Dictionary> *g = pending_wall_groups.find(key);
			if (g == nullptr) {
				pending_wall_groups.set(key, { event });
			} else {
				g->push_back(event);
			}
		} else if (kind == "gas_start") {
			begin_gas(event);
		} else if (kind == "gas_wave") {
			emit_gas_wave(event);
		} else if (kind == "gas_stop") {
			if (gas) {
				gas->active = false;
				gas->fronts.clear();
			}
			gas_wall_choice.reset();
		} else if (kind == "special_gas_anim") {
			batch.animprops(pack.boss_objid(), (int64_t)hnum(event, "animid", 5), (int64_t)hnum(event, "time_ms", 2640));
		} else if (kind == "special_gas_core") {
			spawn_special_gas_core(hnum(event, "life_s", 0.2));
		} else if (kind == "special_gas_ring") {
			spawn_special_gas_ring(event);
		} else if (kind == "death") {
			begin_death();
		}
	}

	// ------------------------------------------------------------ volleys

	void emit_volley(const Dictionary &event) {
		Variant pattern = event.get("pattern", Variant());
		int64_t count = (int64_t)hnum(event, "count", 1);
		auto c = boss_center();
		double aim = aim_angle(c[0], c[1]);
		double sx = c[0] - 512, sy = c[1] + 2048;
		std::vector<double> angles;
		if (pattern == Variant("single")) {
			Dictionary spread = hsub(pack.phase_doc, "single_spread");
			aim = aim_angle_lagged(c[0], c[1], num(spread.get("aim_lag_s", .98)));
			double scatter = num(spread.get("half_width_deg", 10.0));
			angles.push_back(py::mod(aim + rng.uniform(-scatter, scatter), 360.0));
		} else if (pattern == Variant("triple")) {
			Array offsets = harr(event.get("offsets_deg", Variant()));
			if (offsets.size() == 3) {
				double lagged = aim_angle_lagged(c[0], c[1], hnum(pack.triple_spread(), "aim_lag_s"));
				for (int64_t i = 0; i < 3; i++) {
					angles.push_back(py::mod(lagged + num(offsets[i]), 360.0));
				}
			} else {
				angles = { aim - 10.0, aim, aim + 10.0 };
			}
		} else if (event.get("facing_deg", Variant()).get_type() != Variant::NIL) {
			angles.push_back(py::mod(num(event["facing_deg"]), 360.0));
		} else {
			double step = hnum(event, "step_deg", 14.4);
			double base;
			Variant bv = event.get("base_deg", Variant());
			if (bv.get_type() == Variant::NIL) {
				base = ring_base;
				ring_base = py::mod(ring_base + step, 360.0);
			} else {
				base = num(bv);
			}
			for (int64_t i = 0; i < count; i++) {
				angles.push_back(py::mod(base + (double)i * step, 360.0));
			}
		}
		Dictionary t = wire("lab.bbullet");
		for (double angle : angles) {
			spawn_bullet(sx - hnum(t, "wmp_") / 2.0, sy - hnum(t, "hmp_") / 2.0, angle);
		}
	}

	void spawn_bullet(double x, double y, double angle) {
		int64_t objid = alloc();
		Dictionary props = wire("lab.bbullet");
		props["xmp_"] = (int64_t)x;
		props["ymp_"] = (int64_t)y;
		props["facing_"] = py::mod((int64_t)angle, (int64_t)360);
		props["pose_"] = (int64_t)3;
		batch.create(objid, props, pack.boss_objid());
		batch.sound(objid, "lab.bbullet");
		Bullet b;
		b.x = x;
		b.y = y;
		b.vx = std::cos(rad(angle)) * BULLET_SPEED;
		b.vy = std::sin(rad(angle)) * BULLET_SPEED;
		b.born = b.next_move = room_time;
		bullets.set(objid, b);
	}

	std::vector<std::pair<int64_t, std::array<double, 4>>> blocker_boxes() {
		std::vector<std::pair<int64_t, std::array<double, 4>>> out;
		for (int64_t oid : pack.object_ids("lab.wall")) {
			Dictionary p = pack.tmpl(oid);
			double x = num(p["xmp"]), y = num(p["ymp"]);
			out.push_back({ oid, { x, y, x + num(p["wmp"]), y + num(p["hmp"]) } });
		}
		for (int64_t oid : pack.wall_ids()) {
			Dictionary p = pack.tmpl(oid);
			auto pos = motion->position(oid, room_time);
			out.push_back({ oid, { pos[0], pos[1], pos[0] + num(p["wmp"]), pos[1] + num(p["hmp"]) } });
		}
		return out;
	}
	struct TerrainBox {
		int64_t oid;
		std::array<double, 4> box;
		String vid;
	};
	std::vector<TerrainBox> terrain_boxes() {
		std::vector<TerrainBox> out;
		for (const char *vid : { "lab.ledge", "lab.wall" }) {
			for (int64_t oid : pack.object_ids(vid)) {
				Dictionary p = pack.tmpl(oid);
				double x = num(p["xmp"]), y = num(p["ymp"]);
				out.push_back({ oid, { x, y, x + num(p["wmp"]), y + num(p["hmp"]) }, vid });
			}
		}
		for (int64_t oid : pack.wall_ids()) {
			Dictionary p = pack.tmpl(oid);
			auto pos = motion->position(oid, room_time);
			out.push_back({ oid, { pos[0], pos[1], pos[0] + num(p["wmp"]), pos[1] + num(p["hmp"]) }, "lab.crushwall" });
		}
		return out;
	}
	static std::array<int64_t, 2> box_normal(const std::array<double, 4> &box, double hx, double hy, double radius) {
		std::pair<double, std::array<int64_t, 2>> edges[4] = { { std::fabs(hy - (box[1] - radius)), { 0, -1 } }, { std::fabs(hy - (box[3] + radius)), { 0, 1 } },
			{ std::fabs(hx - (box[0] - radius)), { -1, 0 } }, { std::fabs(hx - (box[2] + radius)), { 1, 0 } } };
		auto best = edges[0];
		for (auto &e : edges) {
			if (e.first < best.first) {
				best = e;
			}
		}
		return best.second;
	}

	void step_bullets(double dt) {
		auto bounds = pack.play_bounds();
		auto terrain = blocker_boxes();
		for (int64_t objid : std::vector<int64_t>(bullets.order)) {
			Bullet &b = *bullets.find(objid);
			double x = b.x, y = b.y, tx = x + b.vx * dt, ty = y + b.vy * dt;
			std::optional<std::pair<double, int64_t>> contact;
			for (auto &[tid, box] : terrain) {
				auto hit = swept_hit(x, y, tx, ty, box, 0);
				if (hit && (!contact || std::make_pair(*hit, tid) < *contact)) {
					contact = std::make_pair(*hit, tid);
				}
			}
			if (contact) {
				b.x = x + (tx - x) * contact->first;
				b.y = y + (ty - y) * contact->first;
				batch.move_to(objid, (int64_t)b.x, (int64_t)b.y, BULLET_MOVE_MS);
				batch.destroy(objid, 1, "BLOCKED");
				bullets.pop(objid);
				continue;
			}
			b.x = tx;
			b.y = ty;
			double age = room_time - b.born;
			if (b.x < bounds[0] || b.x > bounds[2] || b.y < bounds[1] || b.y > bounds[3]) {
				batch.destroy(objid, 1, "BLOCKED");
				bullets.pop(objid);
				continue;
			}
			if (age >= b.lifetime) {
				batch.destroy(objid, 1, "LIFETIME");
				bullets.pop(objid);
				continue;
			}
			if (room_time + 1e-9 >= b.next_move) {
				batch.move_to(objid, (int64_t)b.x, (int64_t)b.y, BULLET_MOVE_MS);
				b.next_move = room_time + BULLET_MOVE_STEP;
			}
		}
	}

	// --------------------------------------------------------------- arms

	std::optional<std::tuple<double, int64_t, std::array<double, 4>, std::array<int64_t, 2>>> arm_contact(double x, double y, double tx, double ty,
			const std::vector<std::pair<int64_t, std::array<double, 4>>> &walls, double radius) {
		std::optional<std::tuple<double, int64_t, std::array<double, 4>, std::array<int64_t, 2>>> contact;
		for (auto &[tid, box] : walls) {
			if (box[0] - radius <= x && x <= box[2] + radius && box[1] - radius <= y && y <= box[3] + radius) {
				continue;
			}
			auto hit = swept_hit(x, y, tx, ty, box, radius);
			if (hit && (!contact || *hit < std::get<0>(*contact))) {
				double hx = x + (tx - x) * *hit, hy = y + (ty - y) * *hit;
				contact = std::make_tuple(*hit, tid, box, box_normal(box, hx, hy, radius));
			}
		}
		return contact;
	}

	std::pair<std::vector<std::array<double, 4>>, std::optional<Dictionary>> clip_arm(std::vector<std::array<double, 4>> points, const Dictionary &props,
			const Dictionary &recipe, std::array<double, 4> *anchor_box) {
		double half_x = hnum(props, "wmp_", 6144) / 2.0, half_y = hnum(props, "hmp_", 6144) / 2.0;
		double radius = std::max(half_x, half_y);
		std::vector<std::pair<int64_t, std::array<double, 4>>> ledges, walls;
		auto wall_ids = pack.wall_ids();
		for (auto &t : terrain_boxes()) {
			if (t.vid == "lab.ledge") {
				ledges.push_back({ t.oid, t.box });
			} else if (std::find(wall_ids.begin(), wall_ids.end(), t.oid) == wall_ids.end()) {
				walls.push_back({ t.oid, t.box });
			}
		}
		std::vector<std::array<double, 4>> clipped{ points[0] };
		std::vector<std::array<double, 4>> sequence(points.begin() + 1, points.end());
		if (points.size() > 1) {
			auto a = points[points.size() - 2], b = points.back();
			double span = std::max(0.001, b[0] - a[0]);
			double vx = (b[1] - a[1]) / span, vy = (b[2] - a[2]) / span;
			for (int index = 1; index < 241; index++) {
				double t = index * ARM_MOVE_STEP;
				double x = b[1] + vx * t, y = b[2] + vy * t + .5 * SPIKE_GRAVITY_MP_S2 * t * t;
				double facing = (double)py::mod((int64_t)deg(std::atan2(vy + SPIKE_GRAVITY_MP_S2 * t, vx)), (int64_t)360);
				sequence.push_back({ b[0] + t, x, y, facing });
			}
		}
		double rest = std::max(-2. * 256, std::min(12. * 256, num(recipe.get("rest_mp", 6. * 256))));
		for (auto &point : sequence) {
			auto previous = clipped.back();
			double t0 = previous[0], x0 = previous[1], y0 = previous[2];
			double t1 = point[0], x1 = point[1], y1 = point[2], facing = point[3];
			double x = x0 + half_x, y = y0 + half_y, px = x1 + half_x, py_ = y1 + half_y;
			auto contact = arm_contact(x, y, px, py_, walls, radius);
			std::optional<std::tuple<double, int64_t, std::array<double, 4>, std::array<int64_t, 2>>> landing;
			if (t1 >= SPIKE_PLATFORM_ARMING_S) {
				double start = std::max(t0, SPIKE_PLATFORM_ARMING_S);
				double fraction = t1 > t0 ? (start - t0) / (t1 - t0) : 0;
				double ax = x + (px - x) * fraction, ay = y + (py_ - y) * fraction;
				for (auto &[tid, box] : ledges) {
					if (std::max(ax, px) + radius < box[0] || std::min(ax, px) - radius > box[2] || std::max(ay, py_) + radius < box[1] ||
							std::min(ay, py_) - radius > box[3]) {
						continue;
					}
					auto hit = swept_hit(ax, ay, px, py_, box, radius);
					if (!hit) {
						continue;
					}
					double total = fraction + (1. - fraction) * *hit;
					double hx = x + (px - x) * total, hy = y + (py_ - y) * total;
					if (!landing || total < std::get<0>(*landing)) {
						landing = std::make_tuple(total, tid, box, box_normal(box, hx, hy, radius));
					}
				}
			}
			if (landing && (!contact || std::get<0>(*landing) < std::get<0>(*contact))) {
				contact = landing;
			}
			if (contact) {
				auto [fraction, tid, box, normal] = *contact;
				double hx = x + (px - x) * fraction, hy = y + (py_ - y) * fraction;
				if (normal[0]) {
					hx = (normal[0] < 0 ? box[0] : box[2]) + (double)normal[0] * rest;
				}
				if (normal[1]) {
					hy = (normal[1] < 0 ? box[1] : box[3]) + (double)normal[1] * rest;
				}
				double when = t0 + (t1 - t0) * fraction;
				clipped.push_back({ when, hx - half_x, hy - half_y, facing });
				Array hit;
				hit.push_back((int64_t)hx);
				hit.push_back((int64_t)hy);
				*anchor_box = box;
				return { clipped, dict({ { "objid", tid }, { "hit", hit } }) };
			}
			clipped.push_back(point);
		}
		return { clipped, std::nullopt };
	}

	void emit_arm(const Dictionary &event) {
		Dictionary wave = hsub(event, "wave");
		Array tendrils = harr(wave.get("tendrils", Variant()));
		if (tendrils.is_empty()) {
			return;
		}
		auto c = boss_center();
		Array first = ((Array)((Dictionary)tendrils[0])["points"])[0];
		double ox = num(first[1]), oy = num(first[2]);
		int64_t dx = (int64_t)(c[0] - ox), dy = (int64_t)(c[1] - oy);
		for (int64_t i = 0; i < tendrils.size(); i++) {
			Dictionary tendril = tendrils[i];
			int64_t objid = alloc();
			Dictionary props = normalize_props(*layouts, "Properties", tendril["props"]);
			props["xmp_"] = (int64_t)num(props.get("xmp_", ox)) + dx;
			props["ymp_"] = (int64_t)num(props.get("ymp_", oy)) + dy;
			batch.create(objid, props);
			std::vector<std::array<double, 4>> points;
			Array tp = tendril["points"];
			for (int64_t j = 0; j < tp.size(); j++) {
				Array p = tp[j];
				points.push_back({ num(p[0]), (double)((int64_t)num(p[1]) + dx), (double)((int64_t)num(p[2]) + dy), num(p[3]) });
			}
			Dictionary recipe = hsub(tendril, "landing");
			Arm arm;
			auto clipped = clip_arm(points, props, recipe, &arm.anchor_box);
			double life = std::max(num(tendril["life_s"]), clipped.first.back()[0] + 0.1);
			double start = room_time + num(tendril.get("delay_s", 0.0));
			arm.start = start;
			arm.expire = start + life;
			arm.next_move = start;
			arm.points = clipped.first;
			arm.anchor = clipped.second;
			arm.recipe = recipe;
			arm.half[0] = hnum(props, "wmp_", 6144) / 2.;
			arm.half[1] = hnum(props, "hmp_", 6144) / 2.;
			Array poses = harr(tendril.get("poses", Variant()));
			for (int64_t j = 0; j < poses.size(); j++) {
				Array p = poses[j];
				arm.poses.push_back({ num(p[0]), py::to_int(p[1]) });
			}
			arms.set(objid, arm);
		}
	}

	std::array<double, 3> arm_point(Arm &arm, double age) {
		auto &points = arm.points;
		if (age >= points.back()[0]) {
			return { points.back()[1], points.back()[2], points.back()[3] };
		}
		size_t index = arm.cursor;
		while (index > 0 && points[index][0] > age) {
			index -= 1;
		}
		while (index + 1 < points.size() && points[index + 1][0] <= age + 1e-9) {
			index += 1;
		}
		arm.cursor = index;
		auto p = points[index];
		if (index + 1 >= points.size()) {
			return { p[1], p[2], p[3] };
		}
		auto nxt = points[index + 1];
		double span = nxt[0] - p[0];
		if (span <= 0) {
			return { nxt[1], nxt[2], nxt[3] };
		}
		double fraction = (age - p[0]) / span;
		return { p[1] + (nxt[1] - p[1]) * fraction, p[2] + (nxt[2] - p[2]) * fraction, fraction >= 0.5 ? nxt[3] : p[3] };
	}

	void arm_moving_wall_contact(Arm &arm, double age, double aim) {
		if (aim <= age) {
			return;
		}
		auto a = arm_point(arm, age);
		auto b = arm_point(arm, aim);
		double x = a[0] + arm.half[0], y = a[1] + arm.half[1], tx = b[0] + arm.half[0], ty = b[1] + arm.half[1], facing = b[2];
		double radius = std::max(arm.half[0], arm.half[1]);
		std::optional<std::tuple<double, int64_t, std::array<double, 4>, std::array<int64_t, 2>>> best;
		for (int64_t oid : pack.wall_ids()) {
			Dictionary props = pack.tmpl(oid);
			auto w = motion->position(oid, room_time);
			auto e = motion->projected_position(oid, room_time + aim - age);
			std::array<double, 4> box{ w[0], w[1], w[0] + num(props["wmp"]), w[1] + num(props["hmp"]) };
			auto hit = swept_hit(x, y, tx - (e[0] - w[0]), ty - (e[1] - w[1]), box, radius);
			if (!hit || (best && *hit >= std::get<0>(*best))) {
				continue;
			}
			std::array<double, 4> live{ box[0] + (e[0] - w[0]) * *hit, box[1] + (e[1] - w[1]) * *hit, box[2] + (e[0] - w[0]) * *hit,
				box[3] + (e[1] - w[1]) * *hit };
			best = std::make_tuple(*hit, oid, live, wall_normal(props, pack.play_bounds()));
		}
		if (!best) {
			return;
		}
		auto [fraction, oid, box, normal] = *best;
		double hx = x + (tx - x) * fraction, hy = y + (ty - y) * fraction;
		double rest = std::max(-2. * 256, std::min(12. * 256, num(arm.recipe.get("rest_mp", 6. * 256))));
		if (normal[0]) {
			hx = (normal[0] < 0 ? box[0] : box[2]) + (double)normal[0] * rest;
		}
		if (normal[1]) {
			hy = (normal[1] < 0 ? box[1] : box[3]) + (double)normal[1] * rest;
		}
		double when = age + (aim - age) * fraction;
		std::vector<std::array<double, 4>> kept;
		for (auto &p : arm.points) {
			if (p[0] < when) {
				kept.push_back(p);
			}
		}
		kept.push_back({ when, hx - arm.half[0], hy - arm.half[1], facing });
		arm.points = kept;
		arm.cursor = std::min(arm.cursor, arm.points.size() - 1);
		Array hit;
		hit.push_back((int64_t)hx);
		hit.push_back((int64_t)hy);
		arm.anchor = dict({ { "objid", oid }, { "hit", hit } });
		arm.anchor_box = box;
	}

	void step_arms(double dt) {
		double lead = (double)ARM_MOVE_MS / 1000.0;
		for (int64_t objid : std::vector<int64_t>(arms.order)) {
			Arm &arm = *arms.find(objid);
			double age = room_time - arm.start;
			if (age < 0) {
				continue;
			}
			while (!arm.poses.empty() && arm.poses.front().first <= age + 1e-9) {
				batch.modify(objid, "POSE", arm.poses.front().second);
				arm.poses.erase(arm.poses.begin());
			}
			double last = arm.points.back()[0];
			if (age + 1e-9 >= last) {
				if (!arm.landed) {
					arm.landed = true;
					land_spike(objid, arm);
				}
				batch.destroy(objid, 1, "INTERNAL");
				arms.pop(objid);
				continue;
			}
			if (room_time + 1e-9 >= arm.next_move) {
				double aim = std::min(age + lead, last);
				arm_moving_wall_contact(arm, age, aim);
				last = arm.points.back()[0];
				aim = std::min(aim, last);
				auto p = arm_point(arm, aim);
				int64_t dt_ms = std::max((int64_t)1, py::round((aim - age) * 1000.0));
				batch.move_to(objid, py::round(p[0]), py::round(p[1]), dt_ms);
				batch.modify(objid, "FACING", (int64_t)p[2]);
				arm.next_move = room_time + ARM_MOVE_STEP;
			} else if (room_time >= arm.expire) {
				batch.destroy(objid, 1, "INTERNAL");
				arms.pop(objid);
			}
		}
	}

	void land_spike(int64_t arm_objid, Arm &arm) {
		if (!arm.anchor) {
			return;
		}
		Dictionary props = hsub(arm.recipe, "props");
		int64_t objid = alloc();
		Dictionary w = wire("lab.brambled");
		w["hitpoints_"] = (int64_t)hnum(props, "hitpoints", (double)ADD_HITPOINTS);
		w["lifetime_"] = (int64_t)hnum(props, "lifetime", 60000);
		for (const char *k : { "wmp", "hmp", "hitboxdamage" }) {
			if (props.get(k, Variant()).get_type() != Variant::NIL) {
				w[String(k) + "_"] = py::to_int(props[k]);
			}
		}
		double half_w = hnum(w, "wmp_", 12800) / 2.0, half_h = hnum(w, "hmp_", 12800) / 2.0;
		Array hit = (*arm.anchor)["hit"];
		int64_t left = py::round(num(hit[0]) - half_w), top = py::round(num(hit[1]) - half_h);
		w["xmp_"] = left;
		w["ymp_"] = top;
		batch.create(objid, w);
		batch.animprops(objid, 3, 396);
		int64_t anchor = py::to_int((*arm.anchor)["objid"]);
		batch.modify(objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
				dict({ { "relativeto_", dict({ { "objid_", anchor } }) },
						{ "to_", dict({ { "xmp_", (int64_t)(left - arm.anchor_box[0]) }, { "ymp_", (int64_t)(top - arm.anchor_box[1]) } }) } }));
		double hp = num(w["hitpoints_"]);
		adds.set(objid, { hp, hp, room_time + ADD_LIFETIME, anchor });
		spike_balls += 1;
	}

	void step_adds() {
		for (int64_t objid : std::vector<int64_t>(adds.order)) {
			if (room_time >= adds.find(objid)->expire) {
				batch.destroy(objid, 1, "LIFETIME");
				adds.pop(objid);
			}
		}
	}

	// ------------------------------------------------------------ seekers

	void spawn_seeker_wave(const Dictionary &event) {
		Dictionary props = hsub(event, "props").duplicate(false);
		std::optional<std::array<double, 2>> origin;
		int64_t segment = (int64_t)hnum(event, "arm_segment");
		if (segment && pack.has_template(segment)) {
			origin = motion->position(segment, room_time);
		}
		Variant claw = event.has("arm_claw") ? event["arm_claw"] : event.get("claw", Variant());
		auto claws = pack.claw_ids();
		if (!origin && claw.get_type() != Variant::NIL && std::find(claws.begin(), claws.end(), py::to_int(claw)) != claws.end()) {
			auto tip = motion->position(py::to_int(claw), room_time);
			int64_t base = (int64_t)hnum(event, "arm_base");
			if (base) {
				auto start = motion->position(base, room_time);
				double fraction = num(event.get("arm_fraction", .5));
				origin = std::array<double, 2>{ start[0] + (tip[0] - start[0]) * fraction, start[1] + (tip[1] - start[1]) * fraction };
			} else {
				origin = tip;
			}
		}
		if (origin) {
			props["xmp"] = py::round((*origin)[0]);
			props["ymp"] = py::round((*origin)[1]);
		}
		int64_t objid = alloc();
		Dictionary w = wire("lab.seeker");
		Array keys = props.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			String k = keys[i];
			if (k == "vid" || k == "ownertype" || k == "blocktype" || k == "removetype") {
				continue;
			}
			w[k + "_"] = props[keys[i]];
		}
		w["hitpoints_"] = (int64_t)hnum(props, "hitpoints", (double)SEEKER_HITPOINTS);
		w["damage_"] = (int64_t)hnum(props, "damage", (double)SBULLET_DAMAGE);
		batch.create(objid, w);
		batch.sound(objid, "lab.seekerc");
		batch.animprops(objid, 1, 792);
		double delay = hnum(event, "first_shot_delay_s", SEEKER_FIRE_DELAY);
		Seeker s;
		s.hp = s.max = num(w["hitpoints_"]);
		s.x = hnum(props, "xmp");
		s.y = hnum(props, "ymp");
		s.next_move = room_time;
		s.next_shot = room_time + delay;
		s.period = hnum(event, "shot_period_s", SEEKER_FIRE_PERIOD);
		s.wmp = hnum(w, "wmp_", 12288);
		s.hmp = hnum(w, "hmp_", 12288);
		seekers.set(objid, s);
	}

	void spawn_seeker_bullet(int64_t seeker_objid, const Seeker &seeker, double px, double py_) {
		double angle = deg(std::atan2(py_ - seeker.y, px - seeker.x));
		int64_t objid = alloc();
		Dictionary props = wire("lab.sbullet");
		props["xmp_"] = (int64_t)seeker.x;
		props["ymp_"] = (int64_t)seeker.y;
		props["facing_"] = py::mod((int64_t)angle, (int64_t)360);
		// the run's lab.sbullet template's (the Elite's 30; the normal Temple's
		// 20, tl_run), SBULLET_DAMAGE without one
		props["damage_"] = (int64_t)hnum(props, "damage_", (double)SBULLET_DAMAGE);
		batch.create(objid, props, seeker_objid);
		batch.sound(objid, "lab.bullet");
		Bullet b;
		b.x = seeker.x;
		b.y = seeker.y;
		b.vx = std::cos(rad(angle)) * SBULLET_SPED;
		b.vy = std::sin(rad(angle)) * SBULLET_SPED;
		b.born = b.next_move = room_time;
		b.lifetime = SBULLET_LIFETIME;
		bullets.set(objid, b);
		seeker_shots += 1;
	}

	void step_seekers(double dt) {
		auto bounds = pack.play_bounds();
		double margin = 1024;
		Dictionary fit = hsub(pack.seeker_policy, "fit"), recoil = hsub(pack.seeker_policy, "fire_recoil");
		bool recoil_enabled = py::truthy(recoil.get("enabled", Variant()));
		for (int64_t objid : std::vector<int64_t>(seekers.order)) {
			Seeker &s = *seekers.find(objid);
			const PlayerState *target = nearest(combat_players(), { s.x + s.wmp / 2, s.y + s.hmp / 2 });
			if (target == nullptr) {
				continue;
			}
			auto c = center_of(target);
			double px = c[0], py_ = c[1];
			double dx = px - s.x - s.wmp / 2, dy = py_ - s.y - s.hmp / 2;
			double d = py::hypot(dx, dy);
			if (d < 1.0) {
				dx = 1.0;
				dy = 0.0;
				d = 1.0;
			}
			while (room_time + 1e-9 >= s.next_shot) {
				s.next_shot += s.period;
				s.last_shot = room_time;
				batch.animprops(objid, 2, 1782);
				spawn_seeker_bullet(objid, s, px, py_);
				if (recoil_enabled) {
					auto t = lagged_center(hnum(recoil, "target_history_s", .5), target);
					std::array<double, 2> tt = t ? *t : std::array<double, 2>{ px, py_ };
					double rx = tt[0] - s.x - s.wmp / 2, ry = tt[1] - s.y - s.hmp / 2;
					double component = hnum(recoil, "component_speed_mp_s", 20000);
					s.mode = "fire_recoil";
					s.recoil_velocity = { rx >= 0 ? -component : component, ry >= 0 ? -component : component };
					s.recoil_until = room_time + hnum(recoil, "duration_s", .56);
					s.pause_until = 0.;
					s.next_move = std::min(s.next_move, room_time);
				}
			}
			double vx = 0., vy = 0.;
			if (s.mode == "fire_recoil" && room_time < s.recoil_until) {
				double remaining = std::min(dt, s.recoil_until - room_time);
				vx = s.recoil_velocity[0] * remaining;
				vy = s.recoil_velocity[1] * remaining;
			} else if (room_time >= s.pause_until) {
				if (s.mode == "retreat") {
					double step = std::min(s.retreat_left, num(fit.get("retreat_speed_mp_s", 83200)) * dt);
					vx = s.retreat_dir[0] * step;
					vy = s.retreat_dir[1] * step;
					s.retreat_left -= step;
					if (s.retreat_left <= 1 || room_time >= s.retreat_end || d >= num(fit.get("retreat_clear_mp", 300 * 256))) {
						s.mode = "pause";
						s.pause_until = room_time + num(fit.get("pause_s", .16));
					}
				} else if (d <= num(fit.get("retreat_trigger_mp", 200 * 256)) + 1) {
					s.mode = "retreat";
					s.retreat_dir = { -dx / d, -dy / d };
					s.retreat_left = num(fit.get("max_retreat_distance_mp", 150 * 256));
					s.retreat_end = room_time + num(fit.get("max_retreat_duration_s", .65));
				} else {
					s.mode = "approach";
					double speed = num(fit.get("approach_speed_mp_s", SEEKER_SPED));
					if (!recoil_enabled &&
							((s.next_shot - .10 <= room_time && room_time <= s.next_shot) || room_time - s.last_shot < num(fit.get("fire_slow_window_s", .55)))) {
						speed = num(fit.get("slow_speed_mp_s", 28000));
					}
					double step = std::min(speed * dt, std::max(0., d - num(fit.get("retreat_trigger_mp", 200 * 256))));
					vx = dx / d * step;
					vy = dy / d * step;
				}
			}
			s.x = std::min(std::max(s.x + vx, bounds[0] + margin), bounds[2] - s.wmp - margin);
			s.y = std::min(std::max(s.y + vy, bounds[1] + margin), bounds[3] - s.hmp - margin);
			for (auto &t : terrain_boxes()) {
				if (t.vid == "lab.ledge") {
					continue;
				}
				auto &box = t.box;
				double left = s.x, top = s.y, right = left + s.wmp, bottom = top + s.hmp;
				if (right <= box[0] || left >= box[2] || bottom <= box[1] || top >= box[3]) {
					continue;
				}
				std::pair<double, std::string> options[4] = { { right - box[0], "left" }, { box[2] - left, "right" }, { bottom - box[1], "top" },
					{ box[3] - top, "bottom" } };
				auto pick = *std::min_element(std::begin(options), std::end(options));
				if (pick.second == "left") {
					s.x = box[0] - s.wmp;
				} else if (pick.second == "right") {
					s.x = box[2];
				} else if (pick.second == "top") {
					s.y = box[1] - s.hmp;
				} else {
					s.y = box[3];
				}
			}
			if (room_time + 1e-9 >= s.next_move) {
				int64_t tx = (int64_t)s.x, ty = (int64_t)s.y;
				if (!s.has_sent || tx != s.sent[0] || ty != s.sent[1]) {
					batch.move_to(objid, tx, ty, 50);
					s.has_sent = true;
					s.sent[0] = tx;
					s.sent[1] = ty;
				}
				s.next_move = room_time + SEEKER_MOVE_STEP;
			}
		}
	}

	void damage_seeker(int64_t objid, double value) {
		Seeker *s = seekers.find(objid);
		if (s == nullptr) {
			return;
		}
		s->hp -= value;
		if (s->hp <= 0) {
			batch.destroy(objid, 1, "HITPOINTS");
			Seeker dead = *s;
			seekers.pop(objid);
			supplies->killed(dead.x + dead.wmp / 2., dead.y + dead.hmp / 2.);
		} else {
			batch.modify(objid, "HITPOINTS", (int64_t)s->hp);
		}
	}
	void damage_add(int64_t objid, double value) {
		Add *a = adds.find(objid);
		if (a == nullptr) {
			return;
		}
		a->hp -= value;
		if (a->hp <= 0) {
			batch.destroy(objid, 1, "HITPOINTS");
			adds.pop(objid);
		} else {
			batch.modify(objid, "HITPOINTS", (int64_t)a->hp);
		}
	}

	// ---------------------------------------------------------------- gas

	void begin_gas(const Dictionary &event) {
		Variant a = event.get("anim", Variant());
		anim(py::truthy(a) ? py::utf8(a) : "SHOOT3");
		auto c = boss_center();
		std::optional<int64_t> wall = gas_wall_choice;
		if (!wall && event.get("wall", Variant()).get_type() != Variant::NIL) {
			wall = py::to_int(event["wall"]);
		}
		Variant av = event.get("axis", Variant());
		String axis = py::truthy(av) ? (String)av : String("horizontal");
		auto walls = pack.wall_ids();
		if (wall && std::find(walls.begin(), walls.end(), *wall) != walls.end()) {
			auto n = wall_normal(pack.tmpl(*wall), pack.play_bounds());
			axis = n[0] ? "vertical" : "horizontal";
		}
		gas = Gas{ true, axis, c, hnum(event, "front_speed", 102400), hnum(event, "spawn_interval", 0.2), hnum(event, "first_offset_mp", 56576),
			hnum(event, "cell_mp", 40960), hnum(event, "gap_mp", 3328), hnum(event, "lifetime_s", 1.0), {} };
	}

	void emit_gas_wave(const Dictionary &event) {
		if (!gas) {
			begin_gas(event);
		}
		auto origin = boss_center();
		gas->origin = origin;
		Array trail = harr(pack.line_gas.get("trail", Variant()));
		if (trail.is_empty()) {
			trail.push_back(dict({ { "delay_s", .204 }, { "offset_mp", (int64_t)56576 } }));
		}
		double first_delay = num(((Dictionary)trail[0])["delay_s"]);
		for (int64_t direction : { -1, 1 }) {
			double core_offset = (double)direction * hnum(pack.line_gas, "first_core_offset_mp", 36096);
			double cx = origin[0] + (gas->axis == "horizontal" ? core_offset : 0);
			double cy = origin[1] + (gas->axis == "vertical" ? core_offset : 0);
			int64_t core = spawn_blaser(cx - 20480, cy - 20480, std::nullopt, first_delay, pack.boss_objid());
			gas_cores.set(core, room_time + first_delay);
			gas->fronts.push_back({ origin, direction, room_time, 0, trail, true });
		}
	}

	int64_t spawn_blaser(double x, double y, std::optional<int64_t> damage, double lifetime, int64_t creator = 0) {
		int64_t objid = alloc();
		Dictionary props = wire("lab.blaser");
		props["xmp_"] = py::round(x);
		props["ymp_"] = py::round(y);
		props["wmp_"] = (int64_t)40960;
		props["hmp_"] = (int64_t)40960;
		props["ownertype_"] = (int64_t)2;
		if (!damage) {
			props.erase("damage_");
			props.erase("lifetime_");
			props.erase("ownertype_");
		} else {
			props["damage_"] = *damage;
			props["lifetime_"] = (int64_t)std::max(1., lifetime * 1000);
		}
		batch.create(objid, props, creator);
		blasers.set(objid, room_time + lifetime);
		return objid;
	}

	void step_gas() {
		if (!gas || !gas->active) {
			return;
		}
		auto bounds = pack.play_bounds();
		double half = gas->cell_mp / 2.0;
		std::vector<Front> keep;
		for (Front front : gas->fronts) {
			double ox = front.origin[0], oy = front.origin[1];
			bool done = false;
			while (true) {
				int64_t i = front.index;
				double delay, offset_mp;
				if (i < front.trail.size()) {
					Dictionary e = front.trail[i];
					delay = num(e["delay_s"]);
					offset_mp = num(e["offset_mp"]);
				} else {
					Dictionary last = front.trail[front.trail.size() - 1];
					int64_t k = i - front.trail.size() + 1;
					delay = num(last["delay_s"]) + (double)k * .225;
					offset_mp = num(last["offset_mp"]) + (double)k * 20480;
				}
				if (front.born + delay > room_time + 1e-9) {
					break;
				}
				double offset = (double)front.dir * offset_mp;
				double x, y;
				if (gas->axis == "horizontal") {
					x = ox + offset - half;
					y = oy - half;
				} else {
					x = ox - half;
					y = oy + offset - half;
				}
				int64_t objid = spawn_blaser(x, y, (int64_t)30, gas->lifetime_s);
				if (front.sound) {
					batch.sound(objid, "lab.blaser");
					front.sound = false;
				}
				front.index += 1;
				bool outside = gas->axis == "horizontal" ? !(bounds[0] - half <= x && x <= bounds[2] + half) : !(bounds[1] - half <= y && y <= bounds[3] + half);
				if (outside) {
					done = true;
					break;
				}
			}
			if (!done) {
				keep.push_back(front);
			}
		}
		gas->fronts = keep;
	}

	void spawn_special_gas_core(double life_s) {
		auto c = boss_center();
		special_gas_origin = c;
		int64_t objid = spawn_blaser(c[0] - 20480, c[1] - 20480, std::nullopt, life_s, pack.boss_objid());
		gas_cores.set(objid, room_time + life_s);
	}
	void spawn_special_gas_ring(const Dictionary &event) {
		auto origin = special_gas_origin ? *special_gas_origin : boss_center();
		Array offsets = harr(event.get("offsets", Variant()));
		for (int64_t i = 0; i < offsets.size(); i++) {
			Array o = offsets[i];
			int64_t objid = spawn_blaser(origin[0] + num(o[0]) - 20480, origin[1] + num(o[1]) - 20480, (int64_t)30, 1.0);
			if (i == 0 && py::truthy(event.get("sound", Variant()))) {
				batch.sound(objid, event["sound"]);
			}
		}
	}
	void step_blasers() {
		for (int64_t objid : std::vector<int64_t>(blasers.order)) {
			if (room_time >= *blasers.find(objid)) {
				batch.destroy(objid, 1, gas_cores.has(objid) ? "INTERNAL" : "LIFETIME");
				blasers.pop(objid);
				gas_cores.pop(objid);
			}
		}
	}

	// ---------------------------------------------------------- wall pulls

	bool wall_claw_idle(int64_t claw) {
		if (claw_states.has(claw) || (claw_busy.count(claw) ? claw_busy[claw] : 0) > room_time) {
			return false;
		}
		Dictionary home = hsub(pack.tmpl(claw), "move");
		Variant root = hsub(home, "relativeto").get("objid", Variant());
		if (root.get_type() == Variant::NIL) {
			return false;
		}
		auto t = motion->tracks.find(claw);
		Dictionary move = t != motion->tracks.end() ? t->second.move : home;
		if (!py::eq(hsub(move, "relativeto").get("objid", Variant()), root)) {
			return false;
		}
		if (hnum(hsub(move, "to"), "dt") > 0) {
			return false;
		}
		auto r = motion->position(py::to_int(root), room_time);
		Dictionary offset = hsub(home, "to");
		return dist(motion->position(claw, room_time), { r[0] + hnum(offset, "xmp"), r[1] + hnum(offset, "ymp") }) <= 5 * 256;
	}
	std::vector<int64_t> idle_wall_claws() {
		std::vector<int64_t> out;
		WallPullClock &clock = controller->wall_clock;
		for (auto &[wall, base] : clock.layout.walls) {
			auto c = clock.layout.claws.find(base);
			if (c != clock.layout.claws.end() && wall_claw_idle(c->second)) {
				out.push_back(c->second);
			}
		}
		return out;
	}
	bool wall_pull_waiting_for(int64_t claw) {
		if (!controller) {
			return false;
		}
		WallPullClock &clock = controller->wall_clock;
		bool pull = false;
		for (auto &[wall, base] : clock.layout.walls) {
			auto c = clock.layout.claws.find(base);
			pull = pull || (c != clock.layout.claws.end() && c->second == claw);
		}
		return pull && (clock.waiting_for_claws || pending_wall_groups.size() > 0);
	}
	void step_pending_wall_groups() {
		for (const String &key : std::vector<String>(pending_wall_groups.order)) {
			std::vector<Dictionary> rows = *pending_wall_groups.find(key);
			Array gw = harr(rows[0].get("group_walls", Variant()));
			if (gw.is_empty()) {
				gw = harr(rows[0].get("walls", Variant()));
			}
			size_t expected = gw.is_empty() ? 1 : (size_t)gw.size();
			bool idle = true;
			for (auto &row : rows) {
				idle = idle && wall_claw_idle(py::to_int(row["claw"]));
			}
			if (rows.size() != expected || !idle) {
				continue;
			}
			pending_wall_groups.pop(key);
			for (auto &row : rows) {
				emit_wall_pull(row);
			}
		}
	}

	void queue_shake(double when, int64_t magnitude, const Variant &duration) { pending_shakes.push_back({ when, magnitude, duration }); }

	void emit_wall_pull(const Dictionary &event) {
		if (!py::truthy(event.get("moves", Variant()))) {
			Array walls = harr(event.get("walls", Variant()));
			for (int64_t i = 0; i < walls.size(); i++) {
				int64_t objid = py::to_int(walls[i]);
				Dictionary home = pack.tmpl(objid);
				auto n = wall_normal(home, pack.play_bounds());
				double depth = hnum(event, "depth", WALL_PULL_DEPTH);
				motion->schedule(room_time, objid, dict({ { "to", dict({ { "xmp", (int64_t)(num(home["xmp"]) + (double)n[0] * depth) },
																   { "ymp", (int64_t)(num(home["ymp"]) + (double)n[1] * depth) }, { "dt", WALL_MOVE_MS } }) } }));
				double hold = room_time + hnum(event, "hold_s", WALL_HOLD_SECONDS);
				motion->schedule(hold, objid, dict({ { "to", dict({ { "xmp", home["xmp"] }, { "ymp", home["ymp"] }, { "dt", WALL_MOVE_MS } }) } }));
				double body_release_at = phase_index() == 1 ? room_time + (double)WALL_MOVE_MS / 1000.0 : hold;
				wall_pull_busy_until = std::max(wall_pull_busy_until, body_release_at);
				wall_hold_until = std::max(wall_hold_until, hold);
			}
			return;
		}
		int64_t claw = py::to_int(event["claw"]), wall = py::to_int(event["wall"]);
		Dictionary claw_home = hsub(event, "claw_home");
		int64_t root = (int64_t)hnum(hsub(claw_home, "relativeto"), "objid");
		Dictionary home = pack.tmpl(wall);
		auto wp = motion->position(wall, room_time);
		double wall_x = wp[0], wall_y = wp[1];
		auto n = wall_normal(home, pack.play_bounds());
		double nx = (double)n[0], ny = (double)n[1];
		auto c0 = motion->position(claw, room_time);
		int64_t cx0 = py::round(c0[0]), cy0 = py::round(c0[1]);
		double hw = num(home["wmp"]), hh = num(home["hmp"]);
		std::array<double, 2> attach;
		if (nx) {
			attach = { (double)(int64_t)(wall_x + (nx > 0 ? hw : 0)), (double)cy0 };
		} else {
			attach = { (double)cx0, (double)(int64_t)(wall_y + (ny > 0 ? hh : 0)) };
		}
		Dictionary boss = pack.tmpl(pack.boss_objid());
		double edge_x = boss_pos[0] + (nx < 0 ? num(boss["wmp"]) : 0), edge_y = boss_pos[1] + (ny < 0 ? num(boss["hmp"]) : 0);
		double face = nx ? wall_x + (nx > 0 ? hw : 0) : wall_y + (ny > 0 ? hh : 0);
		double edge = nx ? edge_x : edge_y;
		double sign = nx ? nx : ny;
		double initial_gap = (edge - face) * sign;
		double measured = hnum(event, "measured_gap_mp", 280 * 256);
		bool near = 0 < initial_gap && initial_gap <= WALL_NEAR_RANGE_PX * 256;
		double minimum = near ? WALL_NEAR_GAP_PX : WALL_MIN_GAP_PX;
		double gap = std::max(minimum * 256, std::min(measured, WALL_FAR_GAP_CAP_PX * 256));
		double depth = (edge - face) * sign - gap;
		std::array<double, 2> pull = nx ? std::array<double, 2>{ attach[0] + (double)py::round(depth * nx), attach[1] }
										: std::array<double, 2>{ attach[0], attach[1] + (double)py::round(depth * ny) };
		double drag_distance = std::fabs(depth);
		auto cc = motion->position(claw, room_time);
		double reach_distance = py::hypot(attach[0] - cc[0], attach[1] - cc[1]);
		auto bpos = root ? motion->position(root, room_time) : motion->position(claw, room_time);
		Dictionary rest_to = hsub(claw_home, "to");
		double rest_x = bpos[0] + (double)(int64_t)hnum(rest_to, "xmp"), rest_y = bpos[1] + (double)(int64_t)hnum(rest_to, "ymp");
		double start = room_time + hnum(event, "anim_lead_s", CLAW_TELEGRAPH_S);
		double reach_duration = std::max(WALL_MIN_MOVE_S, reach_distance / CLAW_REACH_MP_S);
		double drag_duration = std::max(WALL_MIN_MOVE_S, drag_distance / CLAW_DRAG_MP_S);
		double link_at = start + reach_duration + WALL_LINK_DELAY_S;
		double drag_done = link_at + drag_duration;
		double retract_duration = std::max(WALL_MIN_MOVE_S, py::hypot(rest_x - pull[0], rest_y - pull[1]) / CLAW_SPED_MP_S);
		double retract_done = drag_done + retract_duration;
		String group_key = key_of({ event.get("phase_index", Variant()), event.has("wall_group") ? event["wall_group"] : event.get("group_at", Variant()),
				event.get("loop", (int64_t)0) });
		auto gf = wall_groups.find(group_key);
		if (gf == wall_groups.end()) {
			WallGroup g;
			g.start = room_time;
			g.home_at = py::truthy(event.get("interactive", Variant())) ? 0. : room_time + hnum(event, "group_duration_s", 22.0);
			gf = wall_groups.emplace(group_key, g).first;
		}
		WallGroup &group = gf->second;
		double previous_home = group.home_at;
		double wall_home_at = std::max(previous_home, retract_done + (py::truthy(event.get("interactive", Variant())) ? hnum(event, "hold_after_hands_home_s") : 0.));
		if (wall_home_at > previous_home) {
			group.home_at = wall_home_at;
			for (auto &member : group.members) {
				double shift = wall_home_at - member.home_at;
				motion->retime(member.wall, member.home_at, wall_home_at);
				double old = member.home_at;
				for (auto &s : pending_shakes) {
					if (std::fabs(std::get<0>(s) - old) < 1e-8 && std::get<1>(s) == 6) {
						std::get<0>(s) += shift;
					}
				}
				member.home_at = wall_home_at;
				member.home_done += shift;
			}
		}
		double wall_home_duration = std::max(WALL_MIN_MOVE_S, py::hypot(wall_x + depth * nx - num(home["xmp"]), wall_y + depth * ny - num(home["ymp"])) / WALL_RETURN_SPED_MP_S);
		double wall_home_done = wall_home_at + wall_home_duration;
		std::vector<ClawStep> ks;
		for (auto &r : claw_steps) {
			if (r.claw != claw) {
				ks.push_back(r);
			}
		}
		claw_steps = ks;
		std::vector<std::tuple<double, int64_t, int64_t>> kf;
		for (auto &r : claw_facings) {
			if (std::get<1>(r) != claw) {
				kf.push_back(r);
			}
		}
		claw_facings = kf;
		motion->cancel(claw);
		motion->cancel(wall);
		claw_busy[claw] = retract_done + 0.05;
		claw_ready[claw] = retract_done + num(claw_policy.get("cooldown_s", 4.1));
		int64_t pi = phase_index();
		double body_release_at = pi == 1 ? drag_done : wall_home_at;
		wall_pull_busy_until = std::max(wall_pull_busy_until, body_release_at);
		double park = std::max(wall_return_park_until, wall_home_done);
		for (auto &m : group.members) {
			park = std::max(park, m.home_done);
		}
		wall_return_park_until = park;
		wall_hold_until = std::max(wall_hold_until, wall_home_done);
		int64_t facing = py::mod(py::round(deg(std::atan2(attach[1] - (double)cy0, attach[0] - (double)cx0))), (int64_t)360);
		batch.animprops(claw, 1, 1122);
		claw_facings.push_back({ room_time, claw, py::mod(facing, (int64_t)360) });
		Variant rf = pack.tmpl(claw).get("facing", Variant());
		int64_t rest_facing = rf.get_type() == Variant::NIL ? 0 : py::to_int(rf);
		claw_facings.push_back({ retract_done, claw, py::mod(rest_facing, (int64_t)360) });
		auto to = [](double x, double y, double dur) { return dict({ { "to", dict({ { "xmp", (int64_t)x }, { "ymp", (int64_t)y }, { "dt", py::round(dur * 1000.0) } }) } }); };
		motion->schedule(start, claw, to(attach[0], attach[1], reach_duration));
		motion->schedule(link_at, wall, to((double)py::round(wall_x + depth * nx), (double)py::round(wall_y + depth * ny), drag_duration));
		motion->schedule(link_at, claw, to(pull[0], pull[1], drag_duration));
		motion->schedule(drag_done, claw,
				dict({ { "relativeto", dict({ { "objid", root } }) },
						{ "to", dict({ { "xmp", (int64_t)hnum(rest_to, "xmp") }, { "ymp", (int64_t)hnum(rest_to, "ymp") }, { "dt", py::round(retract_duration * 1000.0) } }) } }));
		motion->schedule(retract_done, claw, pack.tmpl(claw)["move"]);
		motion->schedule(wall_home_at, wall, to(num(home["xmp"]), num(home["ymp"]), wall_home_duration));
		queue_shake(link_at, 16, (int64_t)500);
		queue_shake(link_at, 3, py::round(drag_duration * 1000.0));
		queue_shake(wall_home_at, 6, (int64_t)1000);
		if (controller) {
			controller->note_wall_hold(wall_home_done - fight_room_start, wall_home_at - fight_room_start);
			Dictionary live_plan = with(event, { { "attach_at", link_at - fight_room_start }, { "drag_at", link_at - fight_room_start },
														{ "freeze_at", drag_done - fight_room_start }, { "home_at", wall_home_at - fight_room_start } });
			controller->gas.note_wall_pull(live_plan, pi);
			controller->special_gas.note_wall_pull(live_plan, pi);
			controller->rings.note_wall_pull(live_plan, pi);
		}
		Array birth_rows = harr(event.get("seekers", Variant()));
		double first_birth = 0, batch_span = 0;
		for (int64_t i = 0; i < birth_rows.size(); i++) {
			double d = hnum(birth_rows[i], "delay_s");
			first_birth = i == 0 ? d : std::min(first_birth, d);
		}
		for (int64_t i = 0; i < birth_rows.size(); i++) {
			double d = hnum(birth_rows[i], "delay_s") - first_birth;
			batch_span = i == 0 ? d : std::max(batch_span, d);
		}
		double birth_scale = batch_span > 0 ? std::min(1., drag_duration / batch_span) : 1.;
		for (int64_t i = 0; i < birth_rows.size(); i++) {
			Dictionary seeker = birth_rows[i];
			double delay = hnum(seeker, "delay_s") - first_birth;
			double when = link_at + delay * birth_scale;
			pending_seekers.push_back({ std::max(link_at, when), with(seeker, { { "arm_base", root }, { "arm_claw", claw }, { "arm_segment", (int64_t)0 } }) });
		}
		group.members.push_back({ wall, wall_home_at, wall_home_done });
	}

	// --------------------------------------------------------------- claws

	double claw_move(int64_t claw, std::array<double, 2> target_center, bool face) {
		Dictionary props = pack.tmpl(claw);
		double half_w = hnum(props, "wmp") / 2.0, half_h = hnum(props, "hmp") / 2.0;
		auto origin = motion->position(claw, room_time);
		double dx = target_center[0] - (origin[0] + half_w), dy = target_center[1] - (origin[1] + half_h);
		if (face && (std::fabs(dx) > 1 || std::fabs(dy) > 1)) {
			batch.modify(claw, "FACING", py::mod(py::round(deg(std::atan2(dy, dx))), (int64_t)360));
		}
		std::array<double, 2> top{ target_center[0] - half_w, target_center[1] - half_h };
		double seconds = std::max(.001, py::hypot(top[0] - origin[0], top[1] - origin[1]) / CLAW_SPED_MP_S);
		motion->schedule(room_time, claw, dict({ { "to", dict({ { "xmp", py::round(top[0]) }, { "ymp", py::round(top[1]) }, { "dt", py::round(seconds * 1000) } }) } }));
		return room_time + seconds;
	}

	void claw_attacks_step() {
		if (!claws_enabled || player == nullptr) {
			return;
		}
		double now = room_time;
		if (!claw_started) {
			claw_started = now;
		}
		for (int64_t claw : std::vector<int64_t>(claw_states.order)) {
			ClawState &state = *claw_states.find(claw);
			if (now + 1e-9 < state.due) {
				continue;
			}
			if (state.mode == "warning") {
				state.mode = "out";
				state.due = claw_move(claw, state.target, true);
				continue;
			}
			Dictionary props = pack.tmpl(claw);
			Dictionary home = props["move"];
			int64_t root = py::to_int(((Dictionary)home["relativeto"])["objid"]);
			auto r = motion->position(root, now);
			Dictionary to = hsub(home, "to");
			double half_w = hnum(props, "wmp") / 2.0, half_h = hnum(props, "hmp") / 2.0;
			std::array<double, 2> top{ r[0] + hnum(to, "xmp"), r[1] + hnum(to, "ymp") };
			auto origin = motion->position(claw, now);
			if (py::hypot(origin[0] - top[0], origin[1] - top[1]) <= 5 * 256) {
				Dictionary persistent = to.duplicate(false);
				persistent.erase("dt");
				motion->schedule(now, claw, with(home, { { "to", persistent } }));
				batch.modify(claw, "FACING", (int64_t)hnum(props, "facing"));
				claw_ready[claw] = now + num(claw_policy.get("cooldown_s", 4.1));
				claw_busy[claw] = now;
				claw_states.pop(claw);
			} else {
				double arrival = claw_move(claw, { top[0] + half_w, top[1] + half_h }, false);
				state.mode = "back";
				state.due = std::min(arrival, now + num(claw_policy.get("return_scan_interval_s", .15)));
			}
		}
		if (now < claw_scan_at) {
			return;
		}
		claw_scan_at = now + num(claw_policy.get("scan_interval_s", .05));
		if (now - *claw_started < num(claw_policy.get("initial_delay_s", 2.52))) {
			return;
		}
		double reach = num(claw_policy.get("max_reach_mp", (int64_t)140000));
		double lag = num(claw_policy.get("target_history_s", .3));
		double half_angle = num(claw_policy.get("telegraph_half_angle_deg", 70.));
		auto players = combat_players();
		Array ids = harr(claw_policy.get("claw_ids", Variant()));
		for (int64_t i = 0; i < ids.size(); i++) {
			int64_t claw = py::to_int(ids[i]);
			if (wall_pull_waiting_for(claw)) {
				continue;
			}
			if (claw_states.has(claw) || (claw_ready.count(claw) ? claw_ready[claw] : 0) > now || (claw_busy.count(claw) ? claw_busy[claw] : 0) > now) {
				continue;
			}
			Dictionary props = pack.tmpl(claw);
			Variant root = hsub(hsub(props, "move"), "relativeto").get("objid", Variant());
			if (root.get_type() == Variant::NIL) {
				continue;
			}
			auto r = motion->position(py::to_int(root), now);
			double rx = r[0] + hnum(props, "wmp") / 2., ry = r[1] + hnum(props, "hmp") / 2.;
			double rest = hnum(props, "facing");
			std::vector<const PlayerState *> eligible;
			for (auto *p : players) {
				auto point = lagged_center(lag, p);
				if (!point || dist(*point, boss_center()) > reach) {
					continue;
				}
				double bearing = py::mod(deg(std::atan2((*point)[1] - ry, (*point)[0] - rx)), 360.);
				double err = py::mod(bearing - rest + 180, 360.) - 180;
				if (py::to_int(root) == 143 || std::fabs(err) <= half_angle) {
					eligible.push_back(p);
				}
			}
			const PlayerState *p = nearest(eligible, { rx, ry });
			if (p == nullptr) {
				continue;
			}
			auto target = *lagged_center(lag, p);
			double angle = py::mod(deg(std::atan2(target[1] - ry, target[0] - rx)), 360.);
			double delta = py::mod(angle - rest + 180, 360.) - 180;
			if (py::to_int(root) != 143 && std::fabs(delta) > half_angle) {
				continue;
			}
			motion->cancel(claw);
			batch.modify(claw, "FACING", py::mod(py::round(angle), (int64_t)360));
			batch.animprops(claw, 1, 1122);
			claw_states.set(claw, { "warning", target, now + num(claw_policy.get("telegraph_s", 1.025)) });
			claw_busy[claw] = HARD_INF;
		}
	}

	void step_motion() {
		double now = room_time;
		std::vector<ClawStep> due, keep;
		for (auto &r : claw_steps) {
			if (r.at <= now + 1e-9 && now - r.at <= 0.25) {
				due.push_back(r);
			}
			if (r.at > now) {
				keep.push_back(r);
			}
		}
		claw_steps = keep;
		for (auto &r : due) {
			double tx = (double)(int64_t)(boss_pos[0] + r.rest[0] + r.dx), ty = (double)(int64_t)(boss_pos[1] + r.rest[1] + r.dy);
			auto c = motion->position(r.claw, now);
			int64_t dt_ms = std::max((int64_t)1, py::round(py::hypot(tx - c[0], ty - c[1]) / CLAW_SPED_MP_S * 1000.0));
			motion->schedule(now, r.claw, dict({ { "to", dict({ { "xmp", (int64_t)tx }, { "ymp", (int64_t)ty }, { "dt", dt_ms } }) } }));
			if (r.facing) {
				batch.modify(r.claw, "FACING", *r.facing);
			}
		}
		std::vector<std::tuple<double, int64_t, int64_t>> due_f, keep_f;
		for (auto &r : claw_facings) {
			if (std::get<0>(r) <= now + 1e-9 && now - std::get<0>(r) <= 0.25) {
				due_f.push_back(r);
			}
			if (std::get<0>(r) > now) {
				keep_f.push_back(r);
			}
		}
		claw_facings = keep_f;
		for (auto &[at, claw, facing] : due_f) {
			batch.modify(claw, "FACING", facing);
		}
		for (auto &[objid, move] : motion->due(room_time)) {
			if (!move) {
				batch.modify(objid, "MOVE");
			} else {
				batch.modify(objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", normalize_props(*layouts, "Properties_Move", *move));
			}
		}
		std::vector<std::pair<double, Dictionary>> kept;
		auto list = pending_seekers;
		pending_seekers.clear();
		for (auto &[when, event] : list) {
			if (when <= now + 1e-9) {
				spawn_seeker_wave(event);
			} else {
				kept.push_back({ when, event });
			}
		}
		for (auto &k : pending_seekers) {
			kept.push_back(k);
		}
		pending_seekers = kept;
	}

	// ---------------------------------------------------------------- boss

	bool clamp_boss_to_walls() {
		auto pb = pack.play_bounds();
		std::array<double, 4> bounds = pb;
		for (int64_t wall : pack.object_ids("lab.wall")) {
			Dictionary p = pack.tmpl(wall);
			auto n = wall_normal(p, pb);
			if (n[0] > 0) {
				bounds[0] = std::max(bounds[0], num(p["xmp"]) + num(p["wmp"]));
			} else if (n[0] < 0) {
				bounds[2] = std::min(bounds[2], num(p["xmp"]));
			} else if (n[1] > 0) {
				bounds[1] = std::max(bounds[1], num(p["ymp"]) + num(p["hmp"]));
			} else {
				bounds[3] = std::min(bounds[3], num(p["ymp"]));
			}
		}
		double until = room_time + (double)BOSS_MOVE_MS / 1000.0;
		for (int64_t wall : pack.wall_ids()) {
			Dictionary p = pack.tmpl(wall);
			auto n = wall_normal(p, pb);
			std::set<double> times{ room_time, until };
			for (auto &l : motion->queue) {
				if (l.objid != wall) {
					continue;
				}
				double end = l.when + hnum(hsub(l.move, "to"), "dt") / 1000.0;
				for (double t : { l.when, end }) {
					if (room_time <= t && t <= until) {
						times.insert(t);
					}
				}
			}
			for (double when : times) {
				auto pos = motion->projected_position(wall, when);
				if (n[0] > 0) {
					bounds[0] = std::max(bounds[0], pos[0] + num(p["wmp"]));
				} else if (n[0] < 0) {
					bounds[2] = std::min(bounds[2], pos[0]);
				} else if (n[1] > 0) {
					bounds[1] = std::max(bounds[1], pos[1] + num(p["hmp"]));
				} else {
					bounds[3] = std::min(bounds[3], pos[1]);
				}
			}
		}
		Dictionary body = pack.tmpl(pack.boss_objid());
		bool changed = false;
		double sizes[2] = { num(body["wmp"]), num(body["hmp"]) };
		for (int axis = 0; axis < 2; axis++) {
			double lower = std::ceil(bounds[axis]), upper = std::floor(bounds[axis + 2] - sizes[axis]);
			double clipped = std::max(lower, std::min(upper, boss_pos[axis]));
			if (clipped != boss_pos[axis]) {
				boss_vel[axis] = 0.0;
				changed = true;
			}
			boss_pos[axis] = clipped;
		}
		return changed;
	}

	double boss_speed(int64_t index) {
		Array specs = harr(pack.phase_doc.get("phases", Variant()));
		if (0 <= index && index < specs.size()) {
			return hnum(hsub(specs[index], "boss_speed"), "median_mp_s");
		}
		return BOSS_SPEED[std::min(std::max(index, (int64_t)0), (int64_t)4)];
	}

	void step_boss(double dt) {
		int64_t ph = controller->machine.index;
		if (ph <= 0) {
			boss_vel = { 0.0, 0.0 };
			return;
		}
		if (player == nullptr) {
			return;
		}
		Array rows = harr(pack.boss_movement.get("phases", Variant()));
		Dictionary row = 0 <= ph && ph < rows.size() ? (Dictionary)rows[ph] : Dictionary();
		double speed = hnum(row, "speed_mp_s", boss_speed(ph));
		bool blocked = room_time < wall_pull_busy_until;
		if (blocked) {
			boss_vel = { 0., 0. };
			bool corrected = clamp_boss_to_walls();
			if (corrected || !boss_pull_stopped) {
				batch.move_to(pack.boss_objid(), (int64_t)boss_pos[0], (int64_t)boss_pos[1], BOSS_MOVE_MS);
				boss_pull_stopped = true;
			}
			return;
		}
		bool resuming = boss_pull_stopped;
		boss_pull_stopped = false;
		bool allowed = ph > 0;
		double target_speed = allowed ? speed * 1.10 : 0.0;
		Dictionary pursuit = hsub(pack.attack_policy, "pursuit");
		Array fits = harr(pursuit.get("phases", Variant()));
		std::optional<Dictionary> fit;
		if (py::truthy(pursuit.get("enabled", Variant())) && 0 < ph && ph <= fits.size()) {
			fit = (Dictionary)fits[ph - 1];
		}
		double lag = fit ? num((*fit)["target_history_s"]) : BOSS_PURSUIT_LAG_S;
		auto target = lagged_center(lag);
		if (!target) {
			return;
		}
		Dictionary t = pack.tmpl(pack.boss_objid());
		double cx = boss_pos[0] + hnum(t, "wmp") / 2.0, cy = boss_pos[1] + hnum(t, "hmp") / 2.0;
		double dx = (*target)[0] - cx, dy = (*target)[1] - cy;
		double distance = py::hypot(dx, dy);
		if (!distance) {
			distance = 1.0;
		}
		double ux = dx / distance, uy = dy / distance;
		if (resuming && allowed) {
			auto live = center_of(player);
			double lx = live[0] - cx, ly = live[1] - cy, length = py::hypot(lx, ly);
			if (length > 1.0) {
				ux = lx / length;
				uy = ly / length;
			}
			boss_vel = { ux * target_speed, uy * target_speed };
			boss_move_due = room_time;
		}
		double speed_limit;
		if (fit) {
			double spring = num((*fit)["spring_s2"]), drag = num((*fit)["drag_s1"]);
			boss_vel[0] += (spring * dx - drag * boss_vel[0]) * dt;
			boss_vel[1] += (spring * dy - drag * boss_vel[1]) * dt;
			double live_cap = hnum(*fit, "live_cap_mp_s", 0.0);
			speed_limit = live_cap ? live_cap : std::min(num((*fit)["speed_limit_mp_s"]), speed * 1.20);
		} else {
			double alpha = 1.0 - std::exp(-dt / BOSS_INERTIA_TAU);
			boss_vel[0] += (ux * target_speed - boss_vel[0]) * alpha;
			boss_vel[1] += (uy * target_speed - boss_vel[1]) * alpha;
			speed_limit = std::max(target_speed, speed) * 1.20;
		}
		double current = py::hypot(boss_vel[0], boss_vel[1]);
		if (current > speed_limit && current > 0) {
			boss_vel[0] *= speed_limit / current;
			boss_vel[1] *= speed_limit / current;
		}
		double sx = boss_vel[0] * dt, sy = boss_vel[1] * dt;
		double displacement = py::hypot(sx, sy), budget = speed_limit * dt;
		if (displacement > budget && displacement > 0) {
			sx *= budget / displacement;
			sy *= budget / displacement;
		}
		boss_pos[0] += sx;
		boss_pos[1] += sy;
		clamp_boss_to_walls();
		if (room_time + 1e-9 >= boss_move_due) {
			batch.move_to(pack.boss_objid(), (int64_t)boss_pos[0], (int64_t)boss_pos[1], BOSS_MOVE_MS);
			boss_move_due = room_time + BOSS_MOVE_STEP;
		}
	}

	// --------------------------------------------------------------- death

	void begin_death() {
		if (phase == "death" || phase == "done") {
			return;
		}
		phase = "death";
		phase_time = death_time = 0.0;
		death_bursts = 0;
		corpse_done = loot_done = false;
		anim("INTERACT2");
		batch.modify(pack.boss_objid(), "DAMAGE", (int64_t)0);
		batch.shake(12);
		motion->queue.clear();
		pending_seekers.clear();
		claw_steps.clear();
		claw_facings.clear();
		boss_vel = { 0., 0. };
		pending_shakes.clear();
		for (int64_t oid : pack.wall_ids()) {
			Dictionary p = pack.tmpl(oid);
			auto pos = motion->position(oid, room_time);
			int64_t duration = std::max((int64_t)1, py::round(py::hypot(num(p["xmp"]) - pos[0], num(p["ymp"]) - pos[1]) / WALL_RETURN_SPED_MP_S * 1000));
			motion->schedule(room_time, oid, dict({ { "to", dict({ { "xmp", p["xmp"] }, { "ymp", p["ymp"] }, { "dt", duration } }) } }));
		}
		for (int64_t oid : pack.claw_ids()) {
			auto pos = motion->position(oid, room_time);
			Dictionary home = pack.tmpl(oid)["move"];
			auto r = motion->position(py::to_int(((Dictionary)home["relativeto"])["objid"]), room_time);
			Dictionary target = hsub(home, "to");
			int64_t duration = std::max((int64_t)1, py::round(py::hypot(r[0] + hnum(target, "xmp") - pos[0], r[1] + hnum(target, "ymp") - pos[1]) / CLAW_SPED_MP_S * 1000));
			motion->schedule(room_time, oid, with(home, { { "to", with(target, { { "dt", duration } }) } }));
			motion->schedule(room_time + (double)duration / 1000., oid, home);
		}
		for (auto *map : { &bullets.order }) {
			(void)map;
		}
		for (int64_t oid : std::vector<int64_t>(bullets.order)) {
			batch.destroy(oid, 1, "CANCEL");
		}
		bullets = OrderedMap<int64_t, Bullet>();
		for (int64_t oid : std::vector<int64_t>(adds.order)) {
			batch.destroy(oid, 1, "CANCEL");
		}
		adds = OrderedMap<int64_t, Add>();
		for (int64_t oid : std::vector<int64_t>(seekers.order)) {
			batch.destroy(oid, 1, "CANCEL");
		}
		seekers = OrderedMap<int64_t, Seeker>();
		for (int64_t oid : std::vector<int64_t>(arms.order)) {
			batch.destroy(oid, 1, "CANCEL");
		}
		arms = OrderedMap<int64_t, Arm>();
		for (int64_t oid : std::vector<int64_t>(blasers.order)) {
			batch.destroy(oid, 1, "CANCEL");
		}
		blasers = OrderedMap<int64_t, double>();
		gas_cores = OrderedMap<int64_t, double>();
		special_gas_origin.reset();
		gas.reset();
	}

	void spawn_burst() {
		int64_t objid = alloc();
		Dictionary props = wire("lab.bossx");
		double angle = rng.random() * PI * 2;
		double distance = (15.0 + std::sqrt(rng.random()) * 155.0) * 256.0;
		double cx = boss_pos[0] + 128 * 256, cy = boss_pos[1] + 128 * 256;
		props["xmp_"] = (int64_t)(cx + std::cos(angle) * distance);
		props["ymp_"] = (int64_t)(cy + std::sin(angle) * distance);
		batch.create(objid, props);
		batch.sound(objid, "lab.bossx");
		death_fx.set(objid, room_time + num(props.get("lifetime_", (int64_t)540)) / 1000.0);
	}
	void step_death_fx() {
		for (int64_t oid : std::vector<int64_t>(death_fx.order)) {
			if (room_time + 1e-9 >= *death_fx.find(oid)) {
				batch.destroy(oid, 1, "LIFETIME");
				death_fx.pop(oid);
			}
		}
	}
	void destroy_boss_parts() {
		if (boss_parts_removed) {
			return;
		}
		boss_parts_removed = true;
		std::vector<int64_t> parts = pack.claw_ids();
		for (int64_t s : pack.object_ids("lab.barmsegment")) {
			parts.push_back(s);
		}
		for (int64_t oid : parts) {
			batch.destroy(oid, 1, "INTERNAL");
		}
	}
	void step_death(double dt) {
		death_time += dt;
		Dictionary doc = pack.death_sequence;
		bool explosions = py::truthy(doc.get("explosions_enabled", true)), corpse = py::truthy(doc.get("corpse_enabled", true)),
			 loot = py::truthy(doc.get("loot_enabled", true));
		Variant end_delay = doc.get("end_delay_s", Variant());
		if (explosions) {
			Array schedule = harr(doc.get("burst_offsets_s", Variant()));
			if (!schedule.is_empty()) {
				while (death_bursts < schedule.size() && death_time >= num(schedule[death_bursts])) {
					spawn_burst();
					death_bursts += 1;
				}
			} else {
				double cadence = DEATH_BURST_SECONDS / (double)DEATH_BURSTS;
				while (death_bursts < DEATH_BURSTS && death_time >= (double)death_bursts * cadence) {
					spawn_burst();
					death_bursts += 1;
				}
			}
		} else {
			death_bursts = 0;
		}
		Variant cd = doc.get("corpse_delay_s", Variant()), ld = doc.get("loot_delay_s", Variant());
		double corpse_delay = cd.get_type() != Variant::NIL ? num(cd) : DEATH_CORPSE_DELAY;
		double loot_delay = ld.get_type() != Variant::NIL ? num(ld) : DEATH_LOOT_DELAY;
		if (!boss_destroyed) {
			if (corpse && !corpse_done && death_time >= corpse_delay) {
				corpse_done = true;
				destroy_boss_parts();
				batch.destroy(pack.boss_objid(), 1, "INTERNAL");
				int64_t objid = alloc();
				Dictionary props = wire("lab.bosscorpse");
				props["xmp_"] = (int64_t)boss_pos[0] + 22570;
				props["ymp_"] = (int64_t)boss_pos[1] + 25023;
				batch.create(objid, props);
				boss_destroyed = true;
			} else if (!corpse) {
				double destroy_at = end_delay.get_type() != Variant::NIL ? num(end_delay) : corpse_delay;
				if (death_time >= destroy_at) {
					destroy_boss_parts();
					batch.destroy(pack.boss_objid(), 1, "HITPOINTS");
					boss_destroyed = corpse_done = true;
				}
			}
		}
		if (loot) {
			if (!loot_done && death_time >= loot_delay) {
				loot_done = true;
				int64_t placed = 0;
				for (int64_t item : { 206, 18, 21 }) {
					alloc();
					double x = boss_pos[0] + (double)((placed - 1) * 40 * 1024), y = boss_pos[1] + 24 * 1024;
					Array items;
					items.push_back(dict({ { "type_", item } }));
					pending_loot.push_back(dict({ { "props_", dict({ { "xmp_", (int64_t)x }, { "ymp_", (int64_t)y } }) }, { "itemprops_", items } }));
					placed += 1;
				}
			}
		} else {
			loot_done = true;
		}
		double end_at = end_delay.get_type() != Variant::NIL && !corpse ? num(end_delay) : DEATH_END;
		if (boss_destroyed && death_time >= end_at) {
			phase = "done";
		}
	}

	// ---------------------------------------------------------------- step

	void step(double dt) override {
		sync_player();
		track_player();
		room_time += dt;
		phase_time += dt;
		if (phase == "waiting" && player != nullptr) {
			phase = "fighting";
			phase_time = 0.0;
			fight_room_start = room_time;
			controller = std::make_unique<BossController>(pack, &rng);
			controller->wall_clock.available_claws = [this]() { return idle_wall_claws(); };
			Array initial = controller->events.duplicate();
			for (int64_t i = 0; i < initial.size(); i++) {
				handle_event(initial[i]);
			}
			publish_boss_hp();
		}
		if (phase == "fighting") {
			Array events = controller->step(dt, aim_deg());
			for (int64_t i = 0; i < events.size(); i++) {
				handle_event(events[i]);
				if (phase != "fighting") {
					break;
				}
			}
			if (phase == "fighting") {
				step_pending_wall_groups();
				step_boss(dt);
				claw_attacks_step();
				step_motion();
				step_bullets(dt);
				step_arms(dt);
				step_adds();
				step_seekers(dt);
				step_gas();
				step_blasers();
			}
		} else if (phase == "death") {
			step_bullets(dt);
			step_blasers();
			step_motion();
			step_death(dt);
		}
		if (!pending_shakes.empty()) {
			std::vector<std::tuple<double, int64_t, Variant>> keep;
			for (auto &s : pending_shakes) {
				if (std::get<0>(s) <= room_time + 1e-9) {
					batch.shake(std::get<1>(s), std::get<2>(s));
				} else {
					keep.push_back(s);
				}
			}
			pending_shakes = keep;
		}
		step_death_fx();
		sync_boss_guard();
		std::string err;
		if (!pending_loot.empty()) {
			Dictionary delta;
			delta["createloot_"] = pending_loot.front();
			pending_loot.pop_front();
			server->send_delta(layouts->encode("Delta", delta, &err));
		}
		wire_time_ms += dt * 1000.0;
		int64_t target_ms = py::round(wire_time_ms);
		batch.dt = target_ms - sent_time_ms;
		sent_time_ms = target_ms;
		server->send_delta(batch.encode(&err));
		frames += 1;
		batch.clear();
		batch.dt = 0;
		supplies->flush();
	}

	Dictionary status() override {
		Dictionary info;
		info["map"] = "lab_hard";
		info["phase"] = py::str(phase);
		info["time"] = hround(room_time, 3);
		info["refusing"] = guard.list({ pack.boss_objid() });
		info["bullets"] = (int64_t)bullets.size();
		info["adds"] = (int64_t)adds.size();
		info["arms"] = (int64_t)arms.size();
		info["boss_damage"] = total_boss_damage;
		info["spike_balls"] = spike_balls;
		info["seekers"] = (int64_t)seekers.size();
		info["seeker_shots"] = seeker_shots;
		info["blasers"] = (int64_t)blasers.size();
		info["gas_active"] = gas && gas->active;
		info["frames"] = frames;
		if (controller) {
			info["boss"] = controller->status();
		}
		if (player != nullptr) {
			info["player"] = dict({ { "x", player->xmp }, { "y", player->ymp }, { "hp", player->hp } });
		}
		return info;
	}

	// run_generation.runtime_terrain_ids: pack.scene without its inventory
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		Array keys = pack.scene.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (keys[i] == Variant("inventory")) {
				continue;
			}
			String key = keys[i];
			Variant value = pack.scene[keys[i]];
			if (key.ends_with("_id") && value.get_type() == Variant::INT && terrain.count((int64_t)value)) {
				out.insert((int64_t)value);
			}
			terrain_visit(value, terrain, out);
		}
	}
};

} // namespace

std::unique_ptr<Runtime> boss_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &recipe, int64_t seed, std::string *error, bool live_hp) {
	auto session = std::make_unique<Session>(server, bridge, archive, recipe, seed);
	session->live_hp = live_hp;
	if (session->pack.boss_objid() != 2) {
		*error = "ETL compiled Boss no longer matches zomputerc2";
	}
	session->next_objid = std::max(session->next_objid, gen::max_key(recipe["objects"]) + 1000);
	return session;
}

} // namespace lab
} // namespace fullrun
