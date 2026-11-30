// Lane W module G4: see egy_room.h. Each function names the full_run_egy.gd /
// EgyFight one it follows.
#include "egy_room.h"

#include <algorithm>
#include <cmath>

namespace egymob {

namespace {
const double MP = 512.0;
const double MISSILE_VIEW_DELAY = 0.275;
const double VIEW_LEAD_MAX = 0.2;
const double VIEW_LEAD_WINDOW = 0.15;
const double VIEW_LEAD_SPEED = 400.0;
const double VIEW_LEAD_JUMP = 800.0;
const int64_t STATIC_IDS = 900000000;
const Vector2 VINF = Vector2(INFINITY, INFINITY);
inline bool finite(const Vector2 &v) { return std::isfinite(v.x) && std::isfinite(v.y); }
inline double lerp(double a, double b, double w) { return a + (b - a) * w; }
double arena(const char *key) { return double(consts().arena.get(key, 0.0)); }
} // namespace

void Room::setup(int64_t source_seed, bool normal, const Rect2 &bounds) {
	is_normal = normal;
	world_bounds = bounds;
	rng.instantiate();
	drop_rng.instantiate();
	rng->set_seed(uint64_t(source_seed));
	drop_rng->set_seed(uint64_t(source_seed ^ 0x10a7));
	// (Godot randomizes its global generator at start: any seed will do)
	global.seed(uint64_t(source_seed) ^ 0x5eedULL);
}

void Room::set_static(const Array &solid_rects, const Array &ledge_rects) {
	int64_t n = 0;
	for (int64_t i = 0; i < solid_rects.size(); i++) {
		const Rect2 r = solid_rects[i];
		space.add(STATIC_IDS + n++, egyphys::Shape::rectangle(r.size * 0.5f), Vector2(), r.position + r.size * 0.5f, 1, false, 0.0f, false);
	}
	for (int64_t i = 0; i < ledge_rects.size(); i++) {
		const Rect2 r = ledge_rects[i];
		space.add(STATIC_IDS + n++, egyphys::Shape::rectangle(r.size * 0.5f), Vector2(), r.position + r.size * 0.5f, 2, true, 3.0f, false);
	}
}

// WorldObject._refresh_body (and its moves: the body's global position)
void Room::sync_terrain(int64_t id, const Dictionary &props, bool alive) {
	const int64_t terrain = int64_t(props.get("terraintype", 0));
	const int index = space.find(id);
	if (!alive || (terrain != 1 && terrain != 2)) {
		if (index >= 0) space.remove(id);
		return;
	}
	const Vector2 at = Vector2(float(int64_t(props.get("xmp", 0))), float(int64_t(props.get("ymp", 0)))) / float(MP);
	const Vector2 size = Vector2(float(int64_t(props.get("wmp", 0))), float(int64_t(props.get("hmp", 0)))) / float(MP);
	const int64_t shape_kind = int64_t(props.get("shapetype", 0));
	const uint32_t layer = uint32_t(1) << (terrain - 1);
	egyphys::Shape shape;
	Vector2 offset;
	if (shape_kind >= 1 && shape_kind <= 4) {
		// WorldRoom.shape_polygon(Rect2(0, size), kind)
		const Vector2 a(0, 0), b(size.x, 0), c = size, d(0, size.y);
		std::vector<Vector2> pts;
		if (shape_kind == 1) pts = { b, c, d };
		else if (shape_kind == 2) pts = { a, c, d };
		else if (shape_kind == 3) pts = { a, b, d };
		else pts = { a, b, c };
		shape = egyphys::Shape::convex(pts);
	} else {
		shape = egyphys::Shape::rectangle(size * 0.5f);
		offset = size * 0.5f;
	}
	if (index >= 0) {
		const egyphys::Collider &c = space.colliders[index];
		const bool same_shape = c.shape.type == shape.type && c.shape.half_extents == shape.half_extents && c.shape.points == shape.points
				&& c.origin - c.body_origin == offset;
		if (same_shape && c.layer == layer) {
			const Vector2 now = c.pending ? c.pending_body_origin : c.body_origin;
			if (now != at) space.set_kinematic(id, at);
			return;
		}
		space.remove(id);
	}
	space.add(id, shape, at, offset, layer, terrain == 2, 3.0f, true);
}

Mob *Room::add_mob(const String &vid, const Vector2 &feet, bool berserker) {
	auto m = std::make_unique<Mob>();
	m->id = next_local++;
	Mob *raw = m.get();
	mob_store.push_back(std::move(m));
	actors.push_back({ raw, nullptr });
	group.push_back(raw);
	raw->ready(this, &space, &group, vid, feet, berserker);
	return raw;
}

Drone *Room::add_drone(const String &vid, const Vector2 &feet, Mob *maker, int64_t with_seed) {
	auto d = std::make_unique<Drone>();
	d->id = next_local++;
	Drone *raw = d.get();
	drone_store.push_back(std::move(d));
	actors.push_back({ nullptr, raw });
	raw->ready(this, vid, feet, maker != nullptr ? maker->id : 0, maker != nullptr ? maker->_facing : 0.0, with_seed);
	return raw;
}

Mob *Room::mob(int64_t local_id) const {
	for (const auto &m : mob_store)
		if (m->id == local_id) return m.get();
	return nullptr;
}

Drone *Room::drone(int64_t local_id) const {
	for (const auto &d : drone_store)
		if (d->id == local_id) return d.get();
	return nullptr;
}

void Room::populate(const Array &rows) {
	const Consts &c = consts();
	for (int64_t i = 0; i < rows.size(); i++) {
		const Array row = rows[i];
		const int64_t oid = row[0];
		const Dictionary p = row[1];
		const String vid = p.get("vid", "");
		const Vector2 at = Vector2(float(double(p.get("xmp", 0))), float(double(p.get("ymp", 0)))) / float(MP);
		if (c.variants.has(vid)) {
			const Vector2 size = Array(c.variants[vid])[3];
			Mob *m = add_mob(vid, at + Vector2(size.x * 0.5f, size.y));
			if (vid.begins_with("hulk.scavengerwaller")) {
				m->is_waller = true;
				wallers[m->id] = Waller();
			}
			native_enemies[oid] = m->id;
			m->kernel_id = oid;
			if (p.has("hitpoints")) m->hitpoints = int64_t(p["hitpoints"]);
			if (vid == "hulk.scavengerengineer") engineers[m->id] = { 0, clock + 2.0 };
		} else if (vid == "hulk.sdrone" || vid == "hulk.bdrone") {
			const Vector2 sz = Drone::size();
			Drone *d = add_drone(vid, at + Vector2(sz.x * 0.5f, real_t(double(sz.y) + double(c.drone.get("MADE_ABOVE", 0.0)))), nullptr);
			native_enemies[oid] = d->id;
			d->kernel_id = oid;
		}
	}
}

void Room::step(double delta, const std::vector<PlayerView> &p_players) {
	players = p_players;
	clock += delta;
	record_target();
	step_engineers();
	const size_t n = actors.size();
	for (size_t i = 0; i < n; i++) {
		const Actor a = actors[i];
		if (a.mob != nullptr) {
			if (a.mob->freed) continue;
			a.mob->step(delta);
			if (a.mob->is_waller) step_waller(*a.mob);
		} else if (a.drone != nullptr) {
			if (a.drone->freed) continue;
			a.drone->step(delta);
		}
	}
	const size_t m = shots.size();
	for (size_t i = 0; i < m; i++) shots[i]->step(delta);
	// the minis on their own steps (full_run_egy.gd: HulkMidMission.HZ)
	if (minis != nullptr) minis->step(clock - delta, clock, players);
}

void Room::end_frame() {
	// the deferred berserkers (EgyFight._spawn_berserker)
	for (size_t i = 0; i < deferred_berserkers.size(); i++) {
		Mob *b = add_mob(deferred_berserkers[i].first, deferred_berserkers[i].second - Vector2(0.0f, real_t(arena("BERSERKER_EMERGE_ABOVE"))), true);
		b->emerge(deferred_facing[i]);
	}
	deferred_berserkers.clear();
	deferred_facing.clear();
	// queue_free: gone at the frame's end
	actors.erase(std::remove_if(actors.begin(), actors.end(),
						 [](const Actor &a) { return (a.mob != nullptr && a.mob->freed) || (a.drone != nullptr && a.drone->freed); }),
			actors.end());
	group.erase(std::remove_if(group.begin(), group.end(), [](Mob *x) { return x->freed; }), group.end());
	mob_store.erase(std::remove_if(mob_store.begin(), mob_store.end(), [](const std::unique_ptr<Mob> &x) { return x->freed; }), mob_store.end());
	drone_store.erase(std::remove_if(drone_store.begin(), drone_store.end(), [](const std::unique_ptr<Drone> &x) { return x->freed; }),
			drone_store.end());
	shots.erase(std::remove_if(shots.begin(), shots.end(), [](const std::unique_ptr<Shot> &x) { return x->freed; }), shots.end());
	// the bodies of the mobs synced at the space's step (the caller steps it)
}

// --- the players: EgyFight's views ------------------------------------------------

const PlayerView *Room::target_player(const Vector2 &from) const {
	// no local player on a server: remotes only
	if (players.empty() || !finite(from)) return nullptr;
	const PlayerView *best = nullptr;
	double best_distance = INFINITY;
	for (const PlayerView &p : players) {
		if (!p.targetable) continue;
		const double distance = p.feet.distance_squared_to(from);
		if (distance < best_distance) {
			best = &p;
			best_distance = distance;
		}
	}
	return best;
}

Vector2 Room::target_feet(const Vector2 &from) {
	const PlayerView *p = target_player(from);
	if (p == nullptr || !p->targetable) return VINF;
	return p->feet - origin();
}

bool Room::target_airborne(const Vector2 &from) {
	const PlayerView *p = target_player(from);
	if (p == nullptr) return false;
	return finite(target_feet(from)) && p->airborne;
}

Vector2 Room::target_centre(const Vector2 &from) const {
	const PlayerView *p = target_player(from);
	if (p == nullptr || !p->targetable) return VINF;
	const Vector2 f = p->feet - Vector2();
	return f - Vector2(0.0f, real_t(double(p->size.y) * 0.5));
}

double Room::view_delay(double delay, const PlayerView *p) const {
	if (p == nullptr || p->view_s < 0.0) return delay;
	return std::min(std::max(delay - p->view_s, -VIEW_LEAD_MAX), delay);
}

void Room::record_target() {
	std::map<int64_t, bool> seen;
	for (const PlayerView &p : players) {
		seen[p.id] = true;
		auto &h = histories[p.id];
		const Vector2 centre = p.targetable ? p.feet - Vector2(0.0f, real_t(double(p.size.y) * 0.5)) : VINF;
		h.push_back({ clock, centre });
		while (h.size() > 2 && h[1].first < clock - MISSILE_VIEW_DELAY) h.erase(h.begin());
	}
	for (auto it = histories.begin(); it != histories.end();) {
		if (!seen.count(it->first)) it = histories.erase(it);
		else ++it;
	}
}

Vector2 Room::centre_ago(double delay, const Vector2 &from) const {
	if (delay < 0.0) {
		const Vector2 now = centre_ago(0.0, from);
		const Vector2 before = centre_ago(VIEW_LEAD_WINDOW, from);
		if (!finite(now) || !finite(before)) return now;
		const Vector2 speed = (now - before) / real_t(VIEW_LEAD_WINDOW);
		if (double(speed.length()) > VIEW_LEAD_JUMP) return now;
		return now + speed.limit_length(real_t(VIEW_LEAD_SPEED)) * real_t(-delay);
	}
	const double at = clock - delay;
	const PlayerView *p = target_player(from);
	if (p == nullptr) return VINF;
	auto it = histories.find(p->id);
	if (it == histories.end() || it->second.empty()) return target_centre(from);
	const auto &h = it->second;
	std::pair<double, Vector2> older = h[0];
	if (older.first >= at) return older.second;
	for (size_t i = 1; i < h.size(); i++) {
		const auto &newer = h[i];
		if (newer.first >= at) {
			const Vector2 a = older.second;
			const Vector2 b = newer.second;
			if (!finite(a) || !finite(b)) return b;
			const double span = newer.first - older.first;
			return a.lerp(b, real_t(span > 0.0 ? (at - older.first) / span : 1.0));
		}
		older = newer;
	}
	return older.second;
}

Vector2 Room::lizard_view(const Vector2 &from) {
	const PlayerView *p = target_player(from);
	if (p == nullptr) return VINF;
	const double delay = view_delay(MISSILE_VIEW_DELAY, p);
	auto it = histories.find(p->id);
	if (it == histories.end() || it->second.empty() || it->second[0].first > clock - delay + 0.0001) return VINF;
	return feet_ago(delay, from);
}

Vector2 Room::view_feet(double delay, const Vector2 &from) { return feet_ago(view_delay(delay, target_player(from)), from); }

Vector2 Room::missile_target(const Vector2 &from) { return centre_ago(view_delay(MISSILE_VIEW_DELAY, target_player(from)), from); }

Vector2 Room::feet_ago(double delay, const Vector2 &from) const {
	const PlayerView *p = target_player(from);
	if (p == nullptr || !p->targetable) return VINF;
	const Vector2 feet = p->feet;
	const Vector2 centre = target_centre(from);
	if (!finite(centre)) return feet;
	const Vector2 late = centre_ago(delay, from);
	if (!finite(late)) return feet;
	return late + (feet - centre);
}

int64_t Room::next_entity_seed() {
	entity_counter += 1;
	return seed_initial + entity_counter * 1009;
}

// --- what the actors make ------------------------------------------------------------

void Room::make_shot(const ShotOut &s) {
	auto shot = std::make_unique<Shot>();
	shot->id = next_local++;
	const Vector2 top_left = (s.centre - origin()) - consts().shot_size(s.kind) * 0.5f;
	Shot *raw = shot.get();
	shots.push_back(std::move(shot));
	raw->ready(this, &space, s.kind, top_left, s.vel);
}

void Room::shot(const ShotOut &s, Mob &) { make_shot(s); }
void Room::child_shot(const ShotOut &s, Shot &) { make_shot(s); }
void Room::drone_shot(const ShotOut &s, Drone &) { make_shot(s); }

void Room::sfx(const String &name, Mob &m) {
	Array row;
	row.append(name);
	row.append(m.centre());
	sounds.append(row);
}

void Room::shot_sfx(const String &name, Shot &s) {
	Array row;
	row.append(name);
	row.append(s.centre());
	sounds.append(row);
}

void Room::drone_sfx(const String &name, Drone &d) {
	Array row;
	row.append(name);
	row.append(d.centre());
	sounds.append(row);
}

bool Room::mob_alive(int64_t id) {
	Mob *m = mob(id);
	return m != nullptr && !m->freed && m->is_alive();
}

// full_run_egy.gd enemy_died, then EgyFight.enemy_died
void Room::enemy_died(Mob &m) {
	if (m.kernel_id > 0) {
		Dictionary f;
		f["kind"] = "destroy";
		f["ownerid"] = int64_t(1);
		f["victim"] = m.kernel_id;
		f["objid"] = m.kernel_id;
		f["reason"] = int64_t(2);
		feedback.append(f);
	}
	maybe_drop(m.body.position - Vector2(0.0f, real_t(double(m._size.y) * 0.5)), std::max<int64_t>(m.killer_peer, 1));
	// bay_enemy_died: no bays in a run room
	if (m.is_mech()) {
		const String v = rng->randf() < arena("BERSERKER_ENERGY_CHANCE") ? "hulk.scavengershredderenergy" : "hulk.scavengershredder";
		deferred_berserkers.push_back({ v, m.body.position });
		deferred_facing.push_back(m._facing);
	}
	auto it = engineers.find(m.id);
	if (it != engineers.end()) {
		Drone *d = it->second.drone != 0 ? drone(it->second.drone) : nullptr;
		if (d != nullptr && !d->freed) d->engineer_died();
		engineers.erase(it);
	}
}

void Room::drone_died(Drone &d) {
	for (auto &e : engineers) {
		if (e.second.drone == d.id) {
			e.second.drone = 0;
			e.second.next = clock + draw_quantile(consts().arena.get("DRONE_REPLACE", Array()));
		}
	}
}

double Room::draw_quantile(const Array &q) {
	const double u = rng->randf();
	for (int64_t i = 1; i < q.size(); i++) {
		const Array b = q[i];
		if (u <= double(b[0])) {
			const Array a = q[i - 1];
			return lerp(double(a[1]), double(b[1]), (u - double(a[0])) / std::max(double(b[0]) - double(a[0]), 1e-6));
		}
	}
	return double(Array(q[q.size() - 1])[1]);
}

void Room::step_engineers() {
	std::vector<int64_t> keys;
	for (const auto &e : engineers) keys.push_back(e.first);
	for (int64_t key : keys) {
		Engineer &rec = engineers[key];
		Mob *eng = mob(key);
		if (eng == nullptr || eng->freed || !eng->is_alive()) {
			engineers.erase(key);
			continue;
		}
		if (rec.drone == 0 && clock >= rec.next) {
			const String v = rng->randf() < 0.5 ? "hulk.bdrone" : "hulk.sdrone";
			Drone *d = add_drone(v, eng->body.position, eng, -1);
			rec.drone = d->id;
			rec.next = INFINITY;
		}
	}
}

// EgyFight._maybe_drop (roll_drop, roll_extra)
void Room::maybe_drop(const Vector2 &feet, int64_t killer) {
	const Consts &c = consts();
	const Dictionary kinds = c.misc.get("PICKUP_KIND", Dictionary());
	const double health = arena("HEALTH_DROP_CHANCE"), ammo = arena("AMMO_DROP_CHANCE");
	Dictionary spec;
	const double r = drop_rng->randf();
	if (r < health) spec["kind"] = kinds["HEALTH"];
	else if (r < health + ammo) spec["kind"] = kinds["AMMO"];
	else {
		const double supply = health + ammo;
		const double x = drop_rng->randf();
		const double ec_chance = supply * 25.0 / 60.0;
		const double boost_chance = 0.05;
		const int64_t tier = int64_t(c.misc.get("DROP_TIER", 4));
		if (x < ec_chance) {
			// _pick_rng({"ec1": 3, "ec5": 11, "ec10": 4, "ec25": 4})
			const char *names[4] = { "ec1", "ec5", "ec10", "ec25" };
			const double weights[4] = { 3, 11, 4, 4 };
			double w = drop_rng->randf() * 22.0;
			String pick = "ec25";
			for (int i = 0; i < 4; i++) {
				w -= weights[i];
				if (w < 0.0) {
					pick = names[i];
					break;
				}
			}
			spec["kind"] = kinds["EC"];
			spec["amount"] = Dictionary(c.misc.get("DROP_EC", Dictionary())).get(pick, 1);
		} else if (x < ec_chance + boost_chance) {
			const Array stats = c.misc.get("DROP_STATS", Array());
			const String stat = stats[drop_rng->randi_range(0, int32_t(stats.size() - 1))];
			spec["kind"] = kinds["BOOST"];
			spec["key"] = stat;
			spec["tier"] = tier;
		} else {
			return;
		}
	}
	Dictionary drop;
	drop["spec"] = spec;
	drop["feet"] = feet;
	drop["killer"] = killer;
	drops.append(drop);
}

// full_run_egy_waller.gd step (after EgyEnemy.step)
void Room::step_waller(Mob &m) {
	if (!m.is_alive() || !m._aggro || !m.body.on_floor || !m._action.is_empty() || host == nullptr) return;
	const Dictionary &policy = egy_policy;
	const Vector2 target = target_feet(m.body.position);
	if (!finite(target) || double(target.distance_to(m.body.position)) > 300.0) return;
	Waller &w = wallers[m.id];
	if (clock < w.next_wall) return;
	w.owned.erase(std::remove_if(w.owned.begin(), w.owned.end(), [this](int64_t id) { return !host->object_exists(id); }), w.owned.end());
	if (int64_t(w.owned.size()) >= int64_t(policy.get("wall_per_owner", 0))) return;
	if (host->wall_count() >= int64_t(policy.get("wall_total_cap", 0))) return;
	Dictionary props = wall_template.duplicate(true);
	props["hitpoints"] = int64_t(policy.get("wall_hp", 0));
	props["lifetime"] = int64_t(std::llround(double(policy.get("wall_lifetime_s", 0.0)) * 1000.0));
	const Vector2 size = Vector2(float(double(props.get("wmp", 0))), float(double(props.get("hmp", 0)))) / float(MP);
	const Vector2 centre = m.body.position + Vector2(real_t(m._facing * double(policy.get("wall_offset_px", 0.0)) * 0.5), 0.0f);
	const Vector2 at = centre - Vector2(real_t(double(size.x) * 0.5), size.y);
	if (host->terrain_overlaps(Rect2(at, size).grow(-0.1f), true)) return;
	props["xmp"] = int64_t(std::llround(double(at.x) * MP));
	props["ymp"] = int64_t(std::llround(double(at.y) * MP));
	const int64_t oid = ++wall_id;
	w.owned.push_back(oid);
	host->create_object(oid, props);
	host->anim_object(oid, 2, 528);
	m.begin_action("build", 9, double(policy.get("wall_build_s", 0.0)));
	w.next_wall = clock + double(policy.get("wall_build_cooldown_s", 0.0));
}

} // namespace egymob
