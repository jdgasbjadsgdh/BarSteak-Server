// cave_fsm.gd's machines and full_run_efc.gd's driving in native code: lane
// MB module MB13. See mb_cave_fsm.h. Each function follows the script's of
// the same name, statement for statement. GDScript's float is a double and a
// Vector2 part a float: parts are read as double (D) before any arithmetic,
// and stored back as float, as the script stores them.

#include "mb_cave_fsm.h"

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace cavefsm {

namespace {

inline double D(real_t v) { return double(v); }
inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }
inline double signf(double v) { return v > 0.0 ? 1.0 : (v < 0.0 ? -1.0 : 0.0); }

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}

// spawn's velocity law {"move": {"vel": {...}}}
Dictionary vel_move(std::initializer_list<std::pair<const char *, Variant>> vel) {
	return kv({ { "move", kv({ { "vel", kv(vel) } }) } });
}

// WorldObject.facing_left
bool facing_left(const Dictionary &props) {
	if (props.has("facing")) {
		const int64_t f = I(props["facing"]) % 360;
		return f - 91 >= 0 && f - 91 < 179;
	}
	const int64_t shape = I(props.get("shapetype", (int64_t)0));
	return shape == 2 || shape == 3;
}

} // namespace

World &Machine::world() const {
	return *room->world;
}

// ------------------------------------------------------------------ room

Kind Room::kind_of(const String &vid) {
	if (vid == "cave.drillbat") return DRILL_BAT;
	if (vid == "cave.rangednative" || vid == "cave.flingernative") return THROWER;
	if (vid == "cave.meleenative" || vid == "cave.smallslime") return PATROLLER;
	if (vid == "cave.nativeswarmer") return SWARMER;
	if (vid == "cave.munchroom" || vid == "cave.lungeroom") return HOPPER;
	if (vid == "cave.lworm") return DARTER;
	if (vid == "cave.bworm") return ROLL_WORM;
	if (vid == "cave.hostileshroom") return SPORE_SHROOM;
	if (vid == "cave.sporespawner" || vid == "cave.sporespawnerup" || vid == "cave.sporespawnerdown" || vid == "cave.darterspawner" ||
			vid == "cave.darterspawnerup" || vid == "cave.darterspawnerdown") {
		return SPAWNER;
	}
	if (vid == "cave.energyglobe") return GLOBE;
	if (vid == "cave.dripslime") return DRIP_SLIME;
	if (vid == "cave.slime") return SLIME;
	if (vid == "cave.slimedroplet") return DROPLET;
	if (vid == "cave.kingnative") return KING_NATIVE;
	if (vid == "cave.tworm") return WALL_WORM;
	if (vid == "cave.shutter") return SHUTTER;
	return NONE;
}

Machine *Room::make(const String &vid, int64_t oid) {
	const Kind kind = kind_of(vid);
	if (kind == NONE) {
		return nullptr;
	}
	auto m = std::make_unique<Machine>();
	m->room = this;
	m->kind = kind;
	if (kind == THROWER) m->spears = vid == "cave.flingernative" ? 2 : 1;
	if (kind == PATROLLER) m->speed = vid == "cave.meleenative" ? 96.0 : 58.0;
	if (kind == SLIME) m->speed = 38.0;
	if (kind == HOPPER) m->lunge = vid == "cave.lungeroom";
	if (kind == SPAWNER) m->darter = vid.begins_with("cave.darterspawner");
	Machine *raw = m.get();
	// (CaveFsm.make sets up before the room keeps it: setup's start() may
	// spawn, and the spawned machine comes after this one)
	raw->setup(oid, vid);
	if (by_id.count(oid) == 0) {
		order.push_back(oid);
	}
	by_id[oid] = std::move(m);
	return raw;
}

void Room::erase(int64_t oid) {
	if (by_id.erase(oid)) {
		order.erase(std::find(order.begin(), order.end(), oid));
	}
}

Machine *Room::release(int64_t oid) {
	auto it = by_id.find(oid);
	if (it == by_id.end()) {
		return nullptr;
	}
	dead.push_back(std::move(it->second));
	erase(oid);
	return dead.back().get();
}

Machine *Room::machine(int64_t oid) const {
	auto it = by_id.find(oid);
	return it == by_id.end() ? nullptr : it->second.get();
}

void Room::populate(const Array &objects, int64_t room_seed, int64_t first_id) {
	static const char *const TRANSIENT[] = { "cave.slimedrip", "cave.slimedriptele", "cave.slimedroplet", "cave.mushroomspore", "cave.nativespear",
		"cave.energyglobe", "cave.kingscream", "cave.wave1", "cave.pierce", "cave.normal", "cave.bouncy", "cave.drip", "cave.acidpool",
		"cave.acidspray" };
	seed = room_seed;
	next_id = first_id;
	populating = true;
	for (int64_t n = 0; n < objects.size(); n++) {
		const Array row = objects[n];
		const int64_t oid = I(row[0]);
		if (!world->exists(oid)) {
			continue;
		}
		const String vid = Dictionary(row[1]).get("vid", "");
		bool transient = false;
		for (const char *t : TRANSIENT) {
			if (vid == t) {
				transient = true;
			}
		}
		if (transient) {
			world->destroy(oid, REASON_INTERNAL);
			continue;
		}
		make(vid, oid);
	}
	populating = false;
	const std::vector<int64_t> snapshot = order;
	for (int64_t oid : snapshot) {
		Machine *m = machine(oid);
		if (m != nullptr && m->kind == SPORE_SHROOM) {
			m->claim_lids();
		}
	}
}

void Room::step(double dt, const std::vector<Target> &targets) {
	dead.clear();
	time_ms += dt * 1000.0;
	const std::vector<int64_t> snapshot = order;
	for (int64_t oid : snapshot) {
		Machine *m = machine(oid);
		if (m == nullptr) {
			continue;
		}
		if (!world->exists(oid)) {
			release(oid)->gone();
			continue;
		}
		m->tick(dt * 1000.0, targets);
	}
}

void Room::damaged(int64_t oid, int64_t dealt) {
	Machine *m = machine(oid);
	if (m != nullptr) {
		m->damaged(dealt);
	}
}

void Room::native_destroy(int64_t oid, int64_t reason) {
	Machine *m = release(oid);
	if (m == nullptr) {
		return;
	}
	m->destroyed(reason);
	world->native_destroyed(oid, reason, m->vid, m->pos, m->size, m->no_drop);
}

int64_t Room::spawn(const String &vid, const Vector2 &at, const Dictionary &extra) {
	// WorldData.with_defaults(WorldData.ints(templates[vid] copy))
	Dictionary p = mb::ints(Dictionary(templates.get(vid, Dictionary())).duplicate(true));
	static const char *const KEYS[] = { "draw", "decorate", "boundsworld", "knockback", "removetype", "pose", "isinternal" };
	const Variant VALUES[] = { true, true, true, true, (int64_t)1, (int64_t)1, false };
	for (int n = 0; n < 7; n++) {
		if (!p.has(KEYS[n])) {
			p[KEYS[n]] = VALUES[n];
		}
	}
	if (!vid.is_empty()) {
		p["vid"] = vid;
	}
	p["xmp"] = roundi(D(at.x) * MP);
	p["ymp"] = roundi(D(at.y) * MP);
	p.merge(extra, true);
	next_id += 1;
	const int64_t id = next_id;
	world->create(id, p);
	make(vid, id);
	return id;
}

bool Room::clear_line(const Vector2 &a, const Vector2 &b) {
	const int64_t steps = mb::maxi(1, int64_t(std::ceil(D(a.distance_to(b)) / 8.0)));
	for (int64_t i = 1; i < steps; i++) {
		if (solid_at(a.lerp(b, real_t(double(i) / double(steps))))) {
			return false;
		}
	}
	return true;
}

// ------------------------------------------------------------------ machine

void Machine::setup(int64_t id, const String &kind_vid) {
	oid = id;
	vid = kind_vid;
	rng.instantiate();
	Array key;
	key.push_back(room->seed);
	key.push_back(id);
	rng->set_seed(uint64_t(Variant(key).hash()));
	const Dictionary p = world().props(id);
	pos = Vector2(real_t(F(p.get("xmp", (int64_t)0))), real_t(F(p.get("ymp", (int64_t)0)))) / real_t(MP);
	size = Vector2(real_t(F(p.get("wmp", (int64_t)0))), real_t(F(p.get("hmp", (int64_t)0)))) / real_t(MP);
	home = pos;
	facing = facing_left(p) ? 180 : 0;
	sent = pos;
	placed = room->populating;
	start();
}

void Machine::start() {
	switch (kind) {
		case DRILL_BAT: enter("hang", rng->randf_range(0.0, LOOK_MAX)); break;
		case THROWER:
			pose(4);
			enter("watch", rng->randf_range(0.0, LOOK_MAX));
			break;
		case PATROLLER:
		case SLIME:
			settle();
			enter("walk", rng->randf_range(0.0, 300.0));
			break;
		case SWARMER:
			pose(4);
			settle();
			enter("look", rng->randf_range(0.0, LOOK_MAX));
			break;
		case HOPPER:
			pose(4);
			settle();
			enter("walk", rng->randf_range(0.0, 3000.0));
			break;
		case DARTER: {
			const Dictionary p = world().props(oid);
			const int64_t f = world().exists(oid) ? I(p.get("facing", (int64_t)0)) : 0;
			heading = f == 90 ? Vector2(0, 1) : f == 270 ? Vector2(0, -1) : f == 180 ? Vector2(-1, 0) : Vector2(1, 0);
			if (placed) {
				enter("sleep", rng->randf_range(0.0, LOOK_MAX));
			} else {
				enter("rest", rng->randf_range(0.0, 600.0));
			}
			break;
		}
		case ROLL_WORM:
			pose(4);
			settle();
			enter("sleep", rng->randf_range(0.0, LOOK_MAX));
			break;
		case SPORE_SHROOM: enter("closed", rng->randf_range(0.0, 2690.0)); break;
		case SPAWNER: enter("closed", rng->randf_range(0.0, 3000.0)); break;
		case GLOBE:
			pose(3);
			enter("drift");
			break;
		case DRIP_SLIME:
			pose(1);
			face(180);
			left = rng->randf_range(16.0, 32.0);
			enter("shift");
			drip_ms = rng->randf_range(0.0, 1200.0);
			break;
		case DROPLET: no_drop = true; break;
		case KING_NATIVE:
			pose(4);
			settle();
			enter("wait", rng->randf_range(0.0, LOOK_MAX));
			break;
		case WALL_WORM: enter("wait", rng->randf_range(1000.0, 3000.0)); break;
		case SHUTTER:
			no_drop = true;
			enter("wait", rng->randf_range(0.0, 2600.0));
			break;
		default: break;
	}
}

void Machine::tick(double dt_ms, const std::vector<Target> &targets) {
	acc += dt_ms;
	while (acc >= TICK) {
		acc -= TICK;
		if (!awake(targets)) {
			continue;
		}
		state_ms += TICK;
		sleep_ms -= TICK;
		clock += TICK;
		think(targets);
		if (!world().exists(oid)) {
			return;
		}
	}
}

bool Machine::awake(const std::vector<Target> &targets) const {
	if (kind == DROPLET || kind == SHUTTER) {
		return true;
	}
	const Vector2 c = centre();
	for (const Target &t : targets) {
		if (D(t.box.get_center().distance_to(c)) <= WAKE_RANGE) {
			return true;
		}
	}
	return false;
}

void Machine::think(const std::vector<Target> &targets) {
	switch (kind) {
		case DRILL_BAT: think_drill_bat(targets); break;
		case THROWER: think_thrower(targets); break;
		case PATROLLER: think_patroller(); break;
		case SWARMER: think_swarmer(targets); break;
		case HOPPER: think_hopper(); break;
		case DARTER: think_darter(targets); break;
		case ROLL_WORM: think_roll_worm(targets); break;
		case SPORE_SHROOM: think_spore_shroom(); break;
		case SPAWNER: think_spawner(targets); break;
		case GLOBE: think_globe(); break;
		case DRIP_SLIME: think_drip_slime(targets); break;
		case SLIME: think_slime(targets); break;
		case DROPLET: think_droplet(); break;
		case KING_NATIVE: think_king(targets); break;
		case WALL_WORM: think_wall_worm(targets); break;
		case SHUTTER: think_shutter(); break;
		default: break;
	}
}

void Machine::damaged(int64_t dealt) {
	if (kind != SLIME) {
		return;
	}
	lost += dealt;
	while (lost >= 16) {
		lost -= 16;
		droplet();
	}
}

void Machine::destroyed(int64_t reason) {
	if (kind == SPORE_SHROOM) {
		for (const Lid &lid : lids) {
			world().destroy(lid.id, REASON_INTERNAL);
		}
	} else if (kind == DROPLET) {
		if (reason != REASON_BLOCKED) {
			return;
		}
		Vector2 at = pos;
		for (int64_t lift = 0; lift < 48; lift += 2) {
			if (!room->solid_at(Vector2(real_t(D(at.x) + D(size.x) * 0.5), real_t(D(at.y) + D(size.y) - double(lift) - 1.0)))) {
				at.y = real_t(D(at.y) - double(lift));
				break;
			}
		}
		room->spawn("cave.smallslime", at, kv({ { "ownertype", (int64_t)2 }, { "pose", (int64_t)5 } }));
	}
}

void Machine::gone() {
	if (kind == SPORE_SHROOM) {
		destroyed(REASON_INTERNAL);
	}
}

void Machine::claim_lids() {
	const Array ids = world().object_ids();
	for (int64_t n = 0; n < ids.size(); n++) {
		const int64_t id = ids[n];
		if (!world().exists(id)) {
			continue;
		}
		const Dictionary p = world().props(id);
		if (String(p.get("vid", "")) != "cave.shutter") {
			continue;
		}
		// WorldObject.rect_logical
		const Vector2 rp = Vector2(real_t(I(p.get("xmp", (int64_t)0))), real_t(I(p.get("ymp", (int64_t)0)))) / real_t(MP);
		if (std::fabs(D(rp.y) - (D(pos.y) - 4.0)) > 12.0 || D(rp.x) < D(pos.x) - 8.0 || D(rp.x) > D(pos.x) + D(size.x)) {
			continue;
		}
		lids.push_back({ id, rp, facing_left(p) ? -1.0 : 1.0 });
		room->erase(id);
	}
}

void Machine::enter(const String &next, double sleep) {
	state = next;
	state_ms = 0.0;
	sleep_ms = sleep;
}

void Machine::push() {
	if (D(pos.distance_squared_to(sent)) < 0.0001) {
		return;
	}
	sent = pos;
	world().move_to_mp(oid, D(pos.x) * MP, D(pos.y) * MP, int64_t(TICK));
}

void Machine::face(int64_t f) {
	if (f == facing) {
		return;
	}
	facing = f;
	world().set_props(oid, kv({ { "facing", f } }));
}

bool Machine::turn_back() {
	if (clock - turned_ms < 300.0) {
		return false;
	}
	turned_ms = clock;
	face(facing != 180 ? 180 : 0);
	return true;
}

void Machine::look_again() {
	sleep_ms = rng->randf_range(LOOK_MIN, LOOK_MAX);
}

void Machine::face_point(double x) {
	face(x < D(centre().x) ? 180 : 0);
}

void Machine::pose(int64_t p) {
	if (world().exists(oid) && I(world().props(oid).get("pose", (int64_t)1)) != p) {
		world().set_props(oid, kv({ { "pose", p } }));
	}
}

void Machine::anim(int64_t id, int64_t ms) {
	world().anim(oid, id, ms);
}

void Machine::props(const Dictionary &values) {
	world().set_props(oid, values);
}

int64_t Machine::spawn_at(const String &child, const Vector2 &offset, const Vector2 &child_size, const Dictionary &extra) {
	const double x = facing != 180 ? D(offset.x) : D(size.x) - D(child_size.x) - D(offset.x);
	return room->spawn(child, pos + Vector2(real_t(x), offset.y), extra);
}

const Target *Machine::nearest(const std::vector<Target> &targets) const {
	const Target *best = nullptr;
	double best_d = mb::INF;
	for (const Target &t : targets) {
		const double d = D(t.box.get_center().distance_to(centre()));
		if (d < best_d) {
			best_d = d;
			best = &t;
		}
	}
	return best;
}

bool Machine::sees(const Target &t) const {
	return room->clear_line(centre(), t.box.get_center());
}

double Machine::surface(double x, double y_from, double depth) {
	const double at = D(pos.y) + D(size.y);
	if (at >= y_from && at <= y_from + depth && room->ground_at(Vector2(real_t(x), real_t(at))) &&
			!room->ground_at(Vector2(real_t(x), real_t(at - 1.0)))) {
		return at;
	}
	if (room->ground_at(Vector2(real_t(x), real_t(y_from)))) {
		double y = y_from;
		while (y > y_from - STEP && room->ground_at(Vector2(real_t(x), real_t(y - 1.0)))) {
			y -= 1.0;
		}
		return y;
	}
	double y = y_from + 1.0;
	while (y <= y_from + depth) {
		if (room->ground_at(Vector2(real_t(x), real_t(y)))) {
			return y;
		}
		y += 1.0;
	}
	return mb::INF;
}

bool Machine::wall_at(double x) {
	const double top = D(pos.y) + 1.0;
	const double bottom = D(pos.y) + D(size.y) - STEP - 1.0;
	double y = top;
	while (y <= bottom) {
		if (room->solid_at(Vector2(real_t(x), real_t(y)))) {
			return true;
		}
		y += mb::maxf(4.0, (bottom - top) / 3.0);
	}
	return room->solid_at(Vector2(real_t(x), real_t(bottom)));
}

bool Machine::edge_ahead() {
	const double x = facing != 180 ? D(pos.x) + D(size.x) + 1.0 : D(pos.x) - 1.0;
	return surface(x, D(pos.y) + D(size.y) - STEP, STEP * 2.0) == mb::INF;
}

bool Machine::wall_ahead() {
	return wall_at(facing != 180 ? D(pos.x) + D(size.x) + 1.0 : D(pos.x) - 1.0);
}

String Machine::walk(double dt) {
	const Vector2 before = pos;
	const String event = walk_inner(dt);
	if (room->solid_at(centre())) {
		pos = before;
		vel = Vector2();
		settle();
	}
	return event;
}

String Machine::walk_inner(double dt) {
	String event;
	if (vel.x != 0.0f) {
		const double nx = D(pos.x) + D(vel.x) * dt;
		const double front = vel.x > 0.0f ? nx + D(size.x) : nx;
		if (wall_at(front)) {
			event = "wall";
			vel.x = 0.0f;
		} else {
			pos.x = real_t(nx);
		}
	}
	const double x = D(pos.x) + D(size.x) * 0.5;
	if (on_ground && vel.y >= 0.0f) {
		const double top = surface(x, D(pos.y) + D(size.y) - STEP, STEP * 2.0);
		if (top == mb::INF) {
			on_ground = false;
			vel.y = 0.0f;
			if (event.is_empty()) {
				event = "left";
			}
		} else {
			pos.y = real_t(top - D(size.y));
			vel.y = 0.0f;
		}
	} else {
		on_ground = false;
		vel.y = real_t(mb::minf(D(vel.y) + GRAVITY * dt, FALL_MAX));
		const double dy = D(vel.y) * dt;
		if (dy > 0.0) {
			const double top = surface(x, D(pos.y) + D(size.y), dy + 1.0);
			if (top != mb::INF) {
				pos.y = real_t(top - D(size.y));
				vel.y = 0.0f;
				on_ground = true;
				event = "landed";
			} else {
				pos.y = real_t(D(pos.y) + dy);
			}
		} else if (room->solid_at(Vector2(real_t(x), real_t(D(pos.y) + dy)))) {
			vel.y = 0.0f;
		} else {
			pos.y = real_t(D(pos.y) + dy);
		}
	}
	return event;
}

void Machine::settle() {
	const double top = surface(D(pos.x) + D(size.x) * 0.5, D(pos.y) + D(size.y) - STEP, STEP * 2.0);
	on_ground = top != mb::INF;
	if (on_ground) {
		pos.y = real_t(top - D(size.y));
	}
}

bool Machine::kill_if_spent() {
	if (!world().exists(oid) || I(world().props(oid).get("hitpoints", (int64_t)1)) >= 1) {
		return false;
	}
	room->native_destroy(oid, REASON_HITPOINTS);
	world().destroy(oid, REASON_HITPOINTS);
	return true;
}

// ------------------------------------------------------------------ species

void Machine::think_drill_bat(const std::vector<Target> &targets) {
	const double dt = TICK / 1000.0;
	if (state == "hang") {
		if (sleep_ms > 0.0) return;
		for (const Target &t : targets) {
			const Vector2 d = offset_to(t);
			if (std::fabs(D(d.x)) <= 128.0 && D(d.y) >= -40.0 && D(d.y) <= 120.0) {
				vel = Vector2(real_t(std::fabs(D(d.x)) < 2.0 ? 0.0 : signf(D(d.x)) * 19.0), 0.0f);
				enter("fall");
				return;
			}
		}
		look_again();
	} else if (state == "fall") {
		if (state_ms > 8000.0) {
			world().destroy(oid, REASON_INTERNAL);
			return;
		}
		vel.y = real_t(mb::minf(D(vel.y) + GRAVITY * dt, FALL_MAX));
		const double nx = D(pos.x) + D(vel.x) * dt;
		if (!wall_at(nx + (vel.x > 0.0f ? D(size.x) : 0.0))) pos.x = real_t(nx);
		const double top = surface(D(pos.x) + D(size.x) * 0.5, D(pos.y) + D(size.y), D(vel.y) * dt + 1.0);
		if (top != mb::INF) {
			pos.y = real_t(top - D(size.y));
			push();
			props(kv({ { "vid", "cave.drillbatground" }, { "damage", (int64_t)0 }, { "hitpoints", (int64_t)0 }, { "pose", (int64_t)5 } }));
			anim(0, 660);
			enter("ground", 1030.0);
			return;
		}
		pos.y = real_t(D(pos.y) + D(vel.y) * dt);
		push();
	} else if (state == "ground") {
		if (state_ms == TICK) pose(4);
		if (sleep_ms <= 0.0) {
			props(kv({ { "vid", "cave.drillbat" } }));
			anim(3, 594);
			enter("wake", 565.0);
		}
	} else if (state == "wake") {
		if (sleep_ms <= 0.0) {
			const Dictionary armed = room->templates.get("cave.drillbat", Dictionary());
			props(kv({ { "damage", I(armed.get("damage", (int64_t)20)) }, { "hitpoints", I(armed.get("hitpoints", (int64_t)5)) }, { "pose", (int64_t)5 } }));
			vel.y = -135.0f;
			enter("rise");
		}
	} else if (state == "rise") {
		if (state_ms == TICK) pose(3);
		const double nx = D(pos.x) + D(vel.x) * dt;
		if (!wall_at(nx + (vel.x > 0.0f ? D(size.x) : 0.0))) pos.x = real_t(nx);
		const double ny = D(pos.y) + D(vel.y) * dt;
		if (ny <= D(home.y) || room->solid_at(Vector2(real_t(D(pos.x) + D(size.x) * 0.5), real_t(ny - 1.0)))) {
			pos.y = ny <= D(home.y) ? real_t(mb::maxf(ny, D(home.y))) : pos.y;
			push();
			vel = Vector2();
			pose(1);
			enter("hang", 500.0);
			return;
		}
		pos.y = real_t(ny);
		push();
	}
}

void Machine::think_thrower(const std::vector<Target> &targets) {
	if (state == "watch") {
		if (sleep_ms > 0.0) return;
		for (const Target &t : targets) {
			if (D(offset_to(t).length()) <= 272.0) {
				has_target = true;
				target_key = t.key;
				face_point(D(t.box.get_center().x));
				enter("aim", TICK);
				return;
			}
		}
		look_again();
	} else if (state == "aim") {
		if (sleep_ms <= 0.0) {
			anim(0, 3960);
			enter("throw", 1125.0);
		}
	} else if (state == "throw") {
		if (sleep_ms <= 0.0) {
			release();
			enter("watch", 3960.0 - 1125.0 + 205.0);
		}
	}
}

void Machine::release() {
	if (!has_target || !world().target_valid(target_key)) return;
	std::vector<Vector2> muzzles;
	if (spears == 1) {
		muzzles = { Vector2(10, 9) };
	} else {
		muzzles = { Vector2(21, 8), Vector2(21, 10) };
	}
	for (const Vector2 &muzzle : muzzles) {
		const double x = facing != 180 ? D(muzzle.x) : D(size.x) - 16.0 - D(muzzle.x);
		const Vector2 at = pos + Vector2(real_t(x), muzzle.y);
		const int64_t xvel = rng->randi_range(3000, 35000) * int64_t(dir());
		const int64_t yvel = -int64_t(rng->randi_range(3000, 35000));
		room->spawn("cave.nativespear", at,
				kv({ { "facing", facing }, { "move", kv({ { "vel", kv({ { "xvel", xvel }, { "yvel", yvel }, { "yaccel", (int64_t)60 } }) } }) } }));
	}
}

void Machine::think_patroller() {
	if (sleep_ms > 0.0) return;
	pose(5);
	bool stuck = false;
	if (on_ground && (wall_ahead() || edge_ahead())) {
		stuck = !turn_back() || wall_ahead() || edge_ahead();
	}
	vel.x = on_ground ? real_t(stuck ? 0.0 : speed * dir()) : vel.x;
	const String event = walk(TICK / 1000.0);
	if (event == "wall") turn_back();
	push();
}

void Machine::think_swarmer(const std::vector<Target> &targets) {
	const double dt = TICK / 1000.0;
	const Target *t = nearest(targets);
	if (state == "look") {
		if (sleep_ms > 0.0) return;
		for (const Target &p : targets) {
			const Vector2 d = offset_to(p);
			if (std::fabs(D(d.x)) <= 250.0 && std::fabs(D(d.y)) <= 48.0 && (D(d.x) >= 0.0) == (facing != 180)) {
				pose(5);
				enter("chase");
				return;
			}
		}
		face(facing != 180 ? 180 : 0);
		look_again();
	} else if (state == "chase") {
		if (t == nullptr) {
			enter("look", 515.0);
			return;
		}
		const Vector2 d = offset_to(*t);
		if (std::fabs(D(d.x)) > 520.0 || std::fabs(D(d.y)) > 320.0) {
			if (state_ms > 3000.0) {
				vel.x = 0.0f;
				pose(4);
				enter("look", 515.0);
				return;
			}
		} else {
			state_ms = mb::minf(state_ms, TICK);
		}
		if (on_ground) {
			if (std::fabs(D(d.x)) > 12.0) face(D(d.x) > 0.0 ? 0 : 180);
			vel.x = real_t(mb::clampf(D(vel.x) + 720.0 * dt * dir(), -190.0, 190.0));
			if (signf(D(vel.x)) != dir()) vel.x = real_t(36.0 * dir());
			if (wall_ahead() || edge_ahead() || (D(d.y) < -48.0 && std::fabs(D(d.x)) < 96.0)) {
				vel.y = -230.0f;
				on_ground = false;
				pose(3);
			}
		}
		const String event = walk(dt);
		if (!on_ground && vel.y > 0.0f) pose(1);
		if (event == "landed") pose(5);
		push();
	}
}

void Machine::think_hopper() {
	const double dt = TICK / 1000.0;
	if (state_ms == TICK) pose(5);
	if (on_ground) {
		vel.x = real_t((lunge ? rng->randf_range(84.0, 150.0) : 115.0) * dir());
		if (sleep_ms <= 0.0) {
			if (lunge) {
				vel.y = real_t(-rng->randf_range(160.0, 324.0));
				vel.x = real_t(rng->randf() < 0.6 ? 0.0 : rng->randf_range(199.0, 279.0) * dir());
			} else {
				vel.y = -307.0f;
			}
			on_ground = false;
			pose(3);
			sleep_ms = rng->randf_range(50.0, 3000.0);
		}
	}
	const String event = walk(dt);
	if (event == "wall") {
		turn_back();
	} else if (event == "left") {
		pose(1);
	} else if (event == "landed") {
		pose(5);
		sleep_ms = rng->randf_range(50.0, 3000.0);
	}
	if (!on_ground && vel.y > 0.0f) pose(1);
	push();
}

void Machine::think_darter(const std::vector<Target> &targets) {
	const double dt = TICK / 1000.0;
	if (state == "sleep") {
		if (sleep_ms > 0.0) return;
		for (const Target &t : targets) {
			const Vector2 d = offset_to(t);
			if (std::fabs(D(d.x)) <= 512.0 && std::fabs(D(d.y)) <= 512.0) {
				enter("rest");
				return;
			}
		}
		look_again();
	} else if (state == "rest") {
		if (sleep_ms > 0.0) return;
		const Target *t = nearest(targets);
		if (t != nullptr && D(offset_to(*t).length()) <= 256.0 && sees(*t)) {
			heading = offset_to(*t).normalized();
			speed = 300.0;
		} else {
			if (state_ms > TICK * 2.0 || heading.y != 0.0f) {
				heading = (heading.x > 0.0f || (heading.x == 0.0f && facing != 180)) ? Vector2(-1, 0) : Vector2(1, 0);
			}
			speed = 225.0;
		}
		if (std::fabs(D(heading.x)) > 0.01) face(heading.x > 0.0f ? 0 : 180);
		enter("dart");
	} else if (state == "dart") {
		const Vector2 step = heading * real_t(speed) * real_t(dt);
		const Vector2 front = centre() + heading * real_t(D(size.length()) * 0.5) + step;
		if (room->solid_at(front)) {
			speed = 0.0;
		} else {
			pos += step;
			push();
		}
		speed = mb::maxf(0.0, speed - 240.0 * dt);
		if (speed <= 0.0) {
			enter("rest", rng->randf_range(576.0, 615.0));
		}
	}
}

void Machine::think_roll_worm(const std::vector<Target> &targets) {
	const double dt = TICK / 1000.0;
	if (state == "sleep") {
		if (sleep_ms > 0.0) return;
		const Target *t = nullptr;
		for (const Target &p : targets) {
			const Vector2 d = offset_to(p);
			if (std::fabs(D(d.x)) <= 256.0 && std::fabs(D(d.y)) <= 96.0) t = &p;
		}
		if (t == nullptr) {
			look_again();
			return;
		}
		face_point(D(t->box.get_center().x));
		props(kv({ { "invulnerable", true }, { "pose", (int64_t)5 } }));
		anim(8, 1320);
		enter("rear", 1305.0);
	} else if (state == "rear") {
		if (sleep_ms <= 0.0) {
			anim(9, 528);
			enter("curl", 500.0);
		}
	} else if (state == "curl") {
		if (sleep_ms <= 0.0) {
			anim(0, 396);
			const Target *t = nearest(targets);
			if (t != nullptr) face_point(D(t->box.get_center().x));
			vel.x = real_t(300.0 * dir());
			enter("roll");
		}
	} else if (state == "roll") {
		if (on_ground) vel.x = real_t(signf(D(vel.x)) * mb::maxf(0.0, std::fabs(D(vel.x)) - 420.0 * dt));
		const String event = walk(dt);
		push();
		if (on_ground && (std::fabs(D(vel.x)) < 1.0 || event == "wall")) {
			vel.x = 0.0f;
			props(kv({ { "pose", (int64_t)4 } }));
			anim(6, 3432);
			enter("stunned", 610.0);
		}
	} else if (state == "stunned") {
		if (sleep_ms <= 0.0 && state_ms <= 700.0) {
			props(kv({ { "invulnerable", false } }));
			sleep_ms = 1200.0;
		} else if (sleep_ms <= 0.0) {
			anim(10, 2640);
			enter("burrow", 2640.0);
		}
	} else if (state == "burrow") {
		if (sleep_ms <= 0.0) enter("sleep", 1000.0);
	}
}

void Machine::think_spore_shroom() {
	if (state == "closed") {
		if (sleep_ms > 0.0) return;
		set_lids(true);
		puffed = false;
		shut = false;
		enter("open", rng->randf_range(2675.0, 2717.0));
	} else if (state == "open") {
		if (!puffed && state_ms >= 975.0) {
			puffed = true;
			const int64_t count = rng->randi_range(10, 20);
			for (int64_t i = 0; i < count; i++) {
				const Vector2 at = pos + Vector2(real_t(rng->randf_range(0.0, D(size.x))), -5.0f);
				const int64_t xvel = roundi(rng->randf_range(-57.0, 57.0) * WIRE);
				const int64_t yvel = roundi(-rng->randf_range(153.0, 191.0) * WIRE);
				room->spawn("cave.mushroomspore", at, vel_move({ { "xvel", xvel }, { "yvel", yvel }, { "yaccel", (int64_t)20 } }));
			}
		}
		if (!shut && state_ms >= 1145.0) {
			shut = true;
			set_lids(false);
		}
		if (sleep_ms <= 0.0) enter("closed");
	}
}

void Machine::set_lids(bool open) {
	for (const Lid &lid : lids) {
		const double x = D(lid.home.x) + (open ? 16.0 * lid.sign : 0.0);
		world().move_to_mp(lid.id, x * MP, D(lid.home.y) * MP, 1000);
	}
}

void Machine::think_spawner(const std::vector<Target> &targets) {
	if (darter && kill_if_spent()) return;
	if (state == "closed") {
		if (sleep_ms > 0.0) return;
		const Target *t = nearest(targets);
		if (t == nullptr) return;
		const Vector2 d = offset_to(*t);
		if (darter && (std::fabs(D(d.x)) > 500.0 || std::fabs(D(d.y)) > 600.0)) return;
		if (!darter && (std::fabs(D(d.x)) > 600.0 || std::fabs(D(d.y)) > 1000.0)) return;
		anim(0, darter ? 1716 : 1452);
		enter("open", darter ? 1344.0 : 1215.0);
	} else if (state == "open") {
		if (sleep_ms > 0.0) return;
		const String child = darter ? "cave.lworm" : "cave.energyglobe";
		const Vector2 child_size = darter ? Vector2(24, 15) : Vector2(10, 10);
		Vector2 offset = darter ? Vector2(24, 4) : Vector2(30, 0);
		const bool up = vid.ends_with("up"), down = vid.ends_with("down");
		if (up) offset = darter ? Vector2(2, -14) : Vector2(-2, -26);
		else if (down) offset = darter ? Vector2(2, 25) : Vector2(3, 26);
		Dictionary extra;
		if (darter) {
			extra["facing"] = (!up && !down) ? facing : (rng->randf() < 0.5 ? (int64_t)0 : (int64_t)180);
		}
		spawn_at(child, offset, child_size, extra);
		enter("closed", darter ? (rng->randf_range(5100.0, 10500.0) - 1344.0) : (rng->randf_range(2955.0, 3094.0) - 1215.0));
	}
}

void Machine::think_globe() {
	if (state_ms == TICK * 2.0) pose(2);
	if (sleep_ms <= 0.0) {
		const double angle = rng->randf() * Math::TAU;
		vel = Vector2::from_angle(real_t(angle)) * real_t(rng->randf_range(25.0, 41.0));
		sleep_ms = rng->randf_range(100.0, 930.0);
	}
	pos += vel * real_t(TICK) / real_t(1000.0);
	push();
}

void Machine::think_drip_slime(const std::vector<Target> &targets) {
	const double dt = TICK / 1000.0;
	if (state == "shift") {
		if (state_ms == TICK) pose(2);
		const double step = mb::minf(77.0 * dt, left);
		if (step <= 0.0 || !ceiling_ahead(step)) {
			pose(1);
			enter("hang", rng->randf_range(920.0, 1100.0));
		} else {
			pos.x = real_t(D(pos.x) + step * dir());
			left -= step;
			push();
		}
	} else if (state == "hang") {
		if (sleep_ms > 0.0) return;
		sleep_ms = TICK * 4.0;
		const Target *t = nearest(targets);
		if (t == nullptr) return;
		const Vector2 d = offset_to(*t);
		if (D(d.y) > 0.0 && D(d.y) <= 260.0 && std::fabs(D(d.x)) > 8.0 && std::fabs(D(d.x)) <= 250.0 && sees(*t)) {
			face(D(d.x) > 0.0 ? 0 : 180);
			left = mb::minf(24.0, std::fabs(D(d.x)));
			enter("shift");
		}
	}
	drip();
}

bool Machine::ceiling_ahead(double step) {
	const double x = facing != 180 ? (D(pos.x) + D(size.x) + step) : (D(pos.x) - step);
	if (room->solid_at(Vector2(real_t(x), real_t(D(pos.y) + D(size.y) * 0.5)))) return false;
	for (int64_t up = 1; up < 9; up++) {
		if (room->ground_at(Vector2(real_t(x), real_t(D(pos.y) - double(up))))) return true;
	}
	return false;
}

void Machine::drip() {
	const Dictionary fall = kv({ { "vel", kv({ { "xvel", (int64_t)0 }, { "yvel", (int64_t)0 }, { "yaccel", (int64_t)86 }, { "maxyvel", roundi(FALL_MAX * WIRE) } }) } });
	drip_ms -= TICK;
	if (drip_ms <= 0.0) {
		const double x = rng->randf_range(0.0, D(size.x) - 8.0);
		room->spawn("cave.slimedrip", pos + Vector2(real_t(x), size.y), kv({ { "move", fall.duplicate(true) } }));
		drip_ms = rng->randf_range(1143.0, 1304.0);
	}
	warn_ms -= TICK;
	if (warn_ms <= 0.0) {
		const double x = rng->randf_range(0.0, D(size.x) - 4.0);
		room->spawn("cave.slimedriptele", pos + Vector2(real_t(x), size.y), kv({ { "move", fall.duplicate(true) } }));
		warn_ms = rng->randf_range(242.0, 303.0);
	}
}

void Machine::think_slime(const std::vector<Target> &targets) {
	if (world().exists(oid) && I(world().props(oid).get("hitpoints", (int64_t)1)) < 1) {
		const int64_t count = rng->randi_range(13, 32);
		for (int64_t i = 0; i < count; i++) droplet();
		kill_if_spent();
		return;
	}
	think_patroller();
}

void Machine::droplet() {
	const Vector2 at = pos + Vector2(real_t(rng->randf_range(-12.0, D(size.x) - 25.0)), 14.0f);
	const int64_t xvel = roundi(rng->randf_range(-57.0, 57.0) * WIRE);
	const int64_t yvel = roundi(-rng->randf_range(19.0, 38.0) * WIRE);
	room->spawn("cave.slimedroplet", at, vel_move({ { "xvel", xvel }, { "yvel", yvel }, { "yaccel", (int64_t)20 } }));
}

void Machine::think_droplet() {
	if (world().exists(oid)) {
		const Dictionary p = world().props(oid);
		pos = Vector2(real_t(F(p.get("xmp", (int64_t)0))), real_t(F(p.get("ymp", (int64_t)0)))) / real_t(MP);
	}
}

void Machine::think_king(const std::vector<Target> &targets) {
	const double dt = TICK / 1000.0;
	const Target *t = nearest(targets);
	auto clip = [](int64_t a) -> int64_t { return a == 4 ? 1188 : a == 2 ? 1500 : a == 5 ? 1650 : 2112; };
	if (state == "wait") {
		if (sleep_ms > 0.0) return;
		if (t != nullptr && D(offset_to(*t).length()) <= 576.0) {
			pose(5);
			enter("walk", rng->randf_range(2000.0, 4000.0));
		} else {
			look_again();
		}
	} else if (state == "walk") {
		if (t != nullptr) face_point(D(t->box.get_center().x));
		vel.x = !(edge_ahead() || wall_ahead()) ? real_t(39.0 * dir()) : 0.0f;
		walk(dt);
		push();
		if (sleep_ms <= 0.0) {
			const int64_t roll = rng->randi_range(1, 33);
			act = roll <= 11 ? 4 : roll <= 21 ? 2 : roll <= 31 ? 5 : 7;
			anim(act, clip(act));
			fired = 0;
			enter("act", double(clip(act)));
		}
	} else if (state == "act") {
		if (act == 4 && fired < 8 && state_ms >= 460.0 + 152.0 * double(fired)) {
			fired += 1;
			const int64_t yvel = roundi(rng->randf_range(-27.0, 25.0) * WIRE);
			spawn_at("cave.kingscream", Vector2(23, 4), Vector2(4, 64),
					kv({ { "facing", facing }, { "move", kv({ { "vel", kv({ { "xvel", roundi(135.0 * dir() * WIRE) }, { "yvel", yvel } }) } }) } }));
		}
		if (act == 7 && fired < 5 && state_ms >= 1079.0 + 50.0 * double(fired)) {
			fired += 1;
			const Dictionary wave = room->templates.get("cave.wave1", Dictionary());
			spawn_at("", Vector2(0, 83), Vector2(18, 12),
					kv({ { "vid", "cave.wave1" }, { "wmp", (int64_t)9216 }, { "hmp", (int64_t)6144 }, { "blocktype", (int64_t)2 }, { "ownertype", (int64_t)2 },
							{ "damage", I(wave.get("damage", (int64_t)50)) }, { "facing", facing }, { "pose", (int64_t)5 }, { "lifetime", (int64_t)50 } }));
		}
		if (sleep_ms <= 0.0) {
			enter("walk", rng->randf_range(5100.0, 5760.0) - double(clip(act)));
		}
	}
}

void Machine::think_wall_worm(const std::vector<Target> &targets) {
	if (kill_if_spent()) {
		const Array ids = world().object_ids();
		for (int64_t n = 0; n < ids.size(); n++) {
			const int64_t id = ids[n];
			if (!world().exists(id)) continue;
			const Dictionary p = world().props(id);
			if (String(p.get("soundprefix", "")) == "cave.tworm" || String(p.get("vid", "")).begins_with("cave.wormarm")) {
				world().destroy(id, REASON_HITPOINTS);
			}
		}
		return;
	}
	if (state == "wait") {
		if (sleep_ms > 0.0) return;
		const Target *t = nearest(targets);
		if (t == nullptr || D(offset_to(*t).length()) > 1700.0) return;
		const int64_t roll = rng->randi_range(1, 15);
		act = roll <= 8 ? 3 : roll <= 12 ? 1 : 5;
		anim(act, act == 1 ? 3000 : 2508);
		spat = false;
		enter("act", act == 1 ? 3000.0 : 2508.0);
	} else if (state == "act") {
		if (act == 3 && !spat && state_ms >= 1750.0) {
			spat = true;
			spawn_at("cave.pierce", Vector2(128, 60), Vector2(48, 16),
					kv({ { "facing", facing }, { "move", kv({ { "vel", kv({ { "xvel", roundi(152.0 * dir() * WIRE) }, { "yvel", (int64_t)0 } }) } }) } }));
		}
		if (sleep_ms <= 0.0) enter("wait", rng->randf_range(0.0, 1660.0));
	}
}

void Machine::think_shutter() {
	if (sleep_ms > 0.0) return;
	out = !out;
	const double x = out ? D(home.x) - 16.0 * (facing == 180 ? 1.0 : -1.0) : D(home.x);
	world().move_to_mp(oid, x * MP, D(home.y) * MP, 1000);
	sleep_ms = 1000.0 + (out ? rng->randf_range(120.0, 195.0) : rng->randf_range(500.0, 550.0));
}

} // namespace cavefsm

Variant cavefsm::view(const Machine *m) {
	if (m == nullptr) return Variant();
	Dictionary d;
	d["vid"] = m->vid;
	d["state"] = m->state;
	d["pos"] = m->pos;
	d["size"] = m->size;
	d["vel"] = m->vel;
	d["facing"] = m->facing;
	d["state_ms"] = m->state_ms;
	d["sleep_ms"] = m->sleep_ms;
	d["on_ground"] = m->on_ground;
	d["no_drop"] = m->no_drop;
	d["rng_state"] = int64_t(m->rng->get_state());
	return d;
}

