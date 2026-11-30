// The Custodian fight, finished (research/docs/DERELICT_DESIGN.md stage 7).
// Included inside DerelictRun by fullrun_derelict.cpp after the combat file.
// PLACEHOLDER: filled in below once the references are measured.

// --- health (stage 7): "way less health" -----------------------------------
// Base parts 88,000 core / 44,000 head / 18,000 each arm (was 150 k / 90 k /
// 45 k / 45 k = 330 k; now 168 k, -49 %). Chosen from derelict_difficulty_verify's
// TTK sim at the measured reference damage (700 raw a player a second): a solo
// player brings each stage's part down in ~79 s, just after its 75 s gate
// opens (so a solo player is never held); parties scale +75 % a player to
// eight (was +30 % to six), so 2-8 players arrive 15-20 s before the gate
// instead of minutes after it (or, before the cut, sponging 600 s solo). The reactor and the
// meltdown now split the core evenly (the meltdown line was 30 %).
static constexpr double CUSTODIAN_MELTDOWN = .5;
double custodian_party_scale(int players) const { return 1. + std::min(7, std::max(0, players - 1)) * .75; }

// --- probe: what a test's dodge bot needs to see ---------------------------
// A step command with "probe": true adds status.probe: every live object that
// can hurt a player right now (damage > 0, drawn) and every telegraph that
// will, as [x, y, w, h, vx, vy, warn_seconds, id] in logical px. Tests only.
bool boss_probe_on = false;
void boss_probe(Room &room, Dictionary &out) {
	Array rows;
	std::map<int64_t, const Shot *> moving;
	for (const Shot &s : room.shots) moving[s.id] = &s;
	for (auto &pair : room.live) {
		const Dictionary &p = pair.second;
		if (int(p.get("damage", 0)) <= 0 || !bool(p.get("draw", true))) continue;
		if (int(p.get("ownertype", 0)) != 2) continue;
		double vx = 0, vy = 0;
		auto found = moving.find(pair.first);
		if (found != moving.end()) { vx = found->second->vx; vy = found->second->vy; }
		if (pair.first == room.boss.ids[0]) { auto c = custodian_chases.find(&room); if (c != custodian_chases.end() && c->second.on) { vx = c->second.vx; vy = c->second.vy; } }
		rows.push_back(a({double(p.get("xmp", 0)) / MP, double(p.get("ymp", 0)) / MP, double(p.get("wmp", 0)) / MP,
				double(p.get("hmp", 0)) / MP, vx, vy, 0., pair.first, int(p.get("damage", 0))}));
	}
	// telegraphs: what will hurt, and in how many seconds
	for (const BossLaser &laser : boss_lasers[&room]) if (!laser.fired)
		for (size_t n = 0; n < laser.segs.size(); ++n) {
			double at = LASER_STEP * (n + 1), cx = laser.x + std::cos(laser.angle) * at, cy = laser.y + std::sin(laser.angle) * at;
			rows.push_back(a({cx - 4, cy - 4, 8., 8., 0., 0., LASER_WARN - laser.age, laser.segs[n], LASER_DAMAGE}));
		}
	// the slam: its marker shows where the floor fans will start
	if (room.boss.attack_age >= 0 && room.boss.attack_age < 1.98 && room.boss.pattern == SLAM)
		rows.push_back(a({room.boss.aim_x - 70, floor_level() - 110, 140., 110., 0., 0., 1.98 - room.boss.attack_age, int64_t(71000), 55}));
	for (const Trap &t : room.traps) if (t.kind == "bossfloor" && t.phase == 1 && !t.disabled) {
		double cycle = std::fmod(room.boss.age, 3.4);
		rows.push_back(a({t.area.x, t.area.y, t.area.w, t.area.h, 0., 0., std::max(0., 1.2 - cycle), t.hazard, 58}));
	}
	Dictionary status = out["status"];
	status["probe"] = rows;
}

// --- moving decks (stage 7) ---------------------------------------------------
// MEASURED references (DERELICT_DESIGN.md stage 7): every boss-room mover in
// the retail captures is one-way; EGY's Dropship ledges sit in tiers 48-80 apart
// (egy_run/rooms/boss.json.gz), EFB's ice.wledge shuttles run a constant
// 71.4 px/s (efb_run/retail-floors.json.gz), SC's Hive decks bob 1000 mp a 2 s
// (sc_hive/world.json.gz); 10-14 movers per boss room (EGY 14 runs in 2336,
// Hive 12 in 1408). The bridge keeps ChatGPT's six decks and adds two a side:
// a 192 mid tier (y 616) and a 288 high tier (y 464), so every tier is 64-80
// above the last and inside the ~87 px base jump. The stacked 256/168 pair now
// moves in phase (it crossed every cycle), +-24 px instead of +-56 (it sank
// to 16 px above the floor). Speeds 48-82 px/s, inside the references.
struct BossDeck { int64_t id; Box home; int axis; double amp, period, phase; };
std::map<const Room *, std::vector<BossDeck>> boss_decks;
std::map<const Room *, double> boss_deck_at;
static constexpr int64_t BOSS_DECK_ID = 74000;

void boss_add_deck(Room &room, Array &events, int64_t id, const Box &b) {
	Dictionary p = shape(b, SOLID);
	p["vid"] = "barsteak.derelict:hover-" + String::num_int64(int64_t(b.w)) + "-v2:" + String::num_int64(int64_t(b.w * 2)) + ":40:0";
	p["terraintype"] = 2; p["z"] = 33;
	add_live(room, events, id, p, true);
	Array hovers = room.recipe["hover_platform_ids"]; hovers.push_back(id);
}
void boss_seed_decks(Room &room, double width) {
	Array events, hovers = room.recipe["hover_platform_ids"];
	std::vector<BossDeck> decks;
	// ChatGPT's six (manifest open-control): the 344s slide, the 256/168
	// stacks ride together; left and right copies run in anti-phase.
	for (int i = 0; i < hovers.size(); ++i) {
		int64_t id = hovers[i]; if (!room.live.count(id)) continue;
		Dictionary &p = room.live[id];
		Box b{double(p.get("xmp", 0)) / MP, double(p.get("ymp", 0)) / MP, double(p.get("wmp", 0)) / MP, double(p.get("hmp", 0)) / MP};
		bool left = b.x + b.w / 2 < width / 2;
		if (b.w >= 300) decks.push_back({id, b, 0, 96, 7.39, left ? 0. : 3.14159});
		else decks.push_back({id, b, 1, 24, 4.2, left ? 0. : 3.14159});
	}
	// new decks, mirrored about the centre
	const Box wanted[2] = {{800, 616, 192, 12}, {1180, 464, 288, 12}};
	int64_t id = BOSS_DECK_ID;
	for (int n = 0; n < 2; ++n) for (int side = 0; side < 2; ++side) {
		Box b = wanted[n]; if (side) b.x = width - b.x - b.w;
		boss_add_deck(room, events, id, b);
		decks.push_back({id, b, 0, n ? 80. : 64., n ? 7.0 : 5.6, (side ? 3.14159 : 0.) + (n ? 1.57 : 3.14159)});
		id += 2;
	}
	boss_decks[&room] = decks;
	Dictionary meta = room.recipe["metadata"];
	meta["boss_decks"] = int64_t(decks.size());
	// The fight's pattern table, for derelict_boss_fight_verify's gap checks
	// (kept beside the code that fires them).
	meta["custodian_patterns"] = a({
		d({{"name", "arm_fans"}, {"shape", "fan"}, {"count", 5}, {"spacing", .14}, {"speed", 240 * SHOT_SPEED}, {"telegraph", 1.98}}),
		d({{"name", "slam"}, {"shape", "fan"}, {"count", 7}, {"spacing", .08}, {"speed", 240 * SHOT_SPEED}, {"telegraph", 1.98}}),
		d({{"name", "head_fan"}, {"shape", "fan"}, {"count", 5}, {"spacing", .11}, {"speed", 230 * SHOT_SPEED}, {"telegraph", 0.}}),
		d({{"name", "gap_ring_1"}, {"shape", "ring"}, {"spokes", 20}, {"gap", 4}, {"speed", 185 * SHOT_SPEED}, {"telegraph", 1.98}}),
		d({{"name", "gap_ring_2"}, {"shape", "ring"}, {"spokes", 24}, {"gap", 4}, {"speed", 185 * SHOT_SPEED}, {"telegraph", 1.98}}),
		d({{"name", "gap_ring_3"}, {"shape", "ring"}, {"spokes", 16}, {"gap", 3}, {"speed", 185 * SHOT_SPEED}, {"telegraph", 1.98}}),
		d({{"name", "gap_ring_4"}, {"shape", "ring"}, {"spokes", 20}, {"gap", 4}, {"speed", 210 * SHOT_SPEED}, {"telegraph", 1.98}}),
		d({{"name", "chase_ring"}, {"shape", "ring"}, {"spokes", 12}, {"gap", 2}, {"speed", 160 * SHOT_SPEED}, {"telegraph", 0.}}),
		d({{"name", "sweep"}, {"shape", "wall"}, {"spacing", SWEEP_SPACING}, {"gap", SWEEP_GAP}, {"speed", SWEEP_SPEED * SHOT_SPEED}, {"telegraph", 1.98}}),
		d({{"name", "spiral"}, {"shape", "spiral"}, {"arms", 3}, {"step", .31}, {"every", .32}, {"speed", 170 * SHOT_SPEED}, {"telegraph", 1.98}}),
		d({{"name", "laser_fan"}, {"shape", "lasers"}, {"beams", 3}, {"separation", .6}, {"warn", LASER_WARN}, {"telegraph", LASER_WARN}}),
		d({{"name", "laser_cross"}, {"shape", "lasers"}, {"beams", 4}, {"separation", 1.5707963267948966}, {"warn", LASER_WARN}, {"telegraph", LASER_WARN}}),
		d({{"name", "gun_aimed"}, {"shape", "fan"}, {"count", 1}, {"spacing", 0.}, {"speed", GUN_AIMED_SPEED}, {"telegraph", GUN_CHARGE}}),
		d({{"name", "gun_scatter"}, {"shape", "fan"}, {"count", 6}, {"spacing", .2}, {"speed", GUN_SCATTER_SPEED}, {"telegraph", GUN_CHARGE}}),
		d({{"name", "floor_lanes"}, {"shape", "lanes"}, {"width", 300}, {"pitch", 320}, {"warn", 1.2}, {"armed_every", 4}, {"telegraph", 1.2}})});
}
Box boss_deck_box(const BossDeck &deck, double age) const {
	Box b = deck.home; double offset = deck.amp * std::sin(age * 6.283185307179586 / deck.period + deck.phase);
	if (deck.axis == 0) b.x += offset; else b.y += offset;
	return b;
}
// Streams the decks every 66 ms while the fight runs (as ChatGPT's code did).
void boss_decks_step(Room &room, Array &events, double age) {
	double &at = boss_deck_at[&room];
	if (room.time < at) return;
	at = room.time + .066;
	for (const BossDeck &deck : boss_decks[&room]) { Box b = boss_deck_box(deck, age); move_live(room, events, deck.id, b.x, b.y, 66); }
}

// --- art swap point (stage 7) -------------------------------------------------
// New Derelict art drops in as game/assets/derelict/scene-v3/pieces/<key>.png
// (the folder both clients and the add-on pack already read). Until a key's
// file exists the code draws its placeholder; once it exists the kernel uses
// it, with no code change (restart the server; rebuild the add-on pack).
// Animated art objects are 32 x 32 decorative boxes centred on the art, so
// both clients centre a sheet of any size the same way (the retail add-on
// centres unknown sheets on a 64-client-px box). Spec: DERELICT_DESIGN.md
// section 5, "Art spec for traps".
bool derelict_art_ready(const String &key) const {
	// one cache for every kernel, under its own lock (rooms on several threads)
	static std::map<std::string, bool> cache;
	static std::mutex cache_lock;
	std::lock_guard<std::mutex> locked(cache_lock);
	std::string name = key.utf8().get_data();
	auto found = cache.find(name);
	if (found != cache.end()) return found->second;
	bool ready = FileAccess::file_exists("res://assets/derelict/scene-v3/pieces/" + key + ".png");
	cache[name] = ready;
	return ready;
}

// --- SC line lasers (stage 7) -------------------------------------------------
// MEASURED, Star Cathedral's sc.tank / sc.flytank / Bonesaw turrets
// (native/src/fullrun_sc_enemies.cpp:1648-1722, fullrun_sc_bonesaw.cpp:317-505,
// sc_reference.zip enemies.py:954-1039): a line of segments every 32 client px
// (16 lpx), at most 50 (reach 784 lpx), ending 8 client px short of solid
// terrain (ledges do not stop it); the aim locks when the warning starts; the
// line is the warning for 1.0 s, then 8 x 8 lpx damage boxes at each segment
// centre for 1.0 s, 35 a hit (44 here: ESC's elite x1.25, INFERRED).
// Original art: a 72-angle rotation sheet per state (the add-on cannot rotate
// art; the wall gun uses the same 72-frame scheme). Placeholder until then:
// amber aim dots, then the existing bolt orbs on the damage boxes.
static constexpr double LASER_WARN = 1.0, LASER_FIRE = 1.0, LASER_STEP = 16., LASER_REACH = 784.;
static constexpr int LASER_DAMAGE = 44, LASER_ANGLES = 72;
struct BossLaser { std::vector<int64_t> segs, hits; double x = 0, y = 0, angle = 0, length = 0, age = 0; int index = 0; bool fired = false; };
std::map<const Room *, std::vector<BossLaser>> boss_lasers;

double laser_reach(const Room &room, double x, double y, double angle, double limit) const {
	double dx = std::cos(angle), dy = std::sin(angle);
	for (double d = 0; d <= limit; d += 2) if (solid_at(room, x + dx * d, y + dy * d)) return std::max(0., d - 4);
	return limit;
}
String laser_vid(const String &state, int index) {
	return image_vid("sheet-laser" + state + "-72-v3", 64, 64, index);
}
Dictionary laser_segment(Room &room, double cx, double cy, int index) {
	bool art = derelict_art_ready("sheet-laserwarn-72-v3") && derelict_art_ready("sheet-laserfire-72-v3");
	Box b = art ? Box{cx - 16, cy - 16, 32, 32} : Box{cx - 2, cy - 2, 4, 4};
	Dictionary p = shape(b, WARNING);
	if (art) p["vid"] = laser_vid("warn", index);
	p.merge(d({{"ownertype", 0}, {"damage", 0}, {"z", 8}, {"boundsworld", false}}), true);
	return p;
}
// Starts one line laser at (x, y) along `angle` (snapped to the 72 art angles).
// Returns false when the room's laser cap is reached (server cost).
bool boss_laser(Room &room, Array &events, double x, double y, double angle) {
	std::vector<BossLaser> &lasers = boss_lasers[&room];
	if (lasers.size() >= 6) return false;
	BossLaser laser;
	laser.index = (int(std::lround(angle / 6.283185307179586 * LASER_ANGLES)) % LASER_ANGLES + LASER_ANGLES) % LASER_ANGLES;
	laser.angle = laser.index * 6.283185307179586 / LASER_ANGLES;
	laser.x = x; laser.y = y;
	laser.length = laser_reach(room, x, y, laser.angle, LASER_REACH);
	for (double at = LASER_STEP; at <= laser.length; at += LASER_STEP) {
		int64_t id = room.next_id; room.next_id += 2;
		add_live(room, events, id, laser_segment(room, x + std::cos(laser.angle) * at, y + std::sin(laser.angle) * at, laser.index));
		laser.segs.push_back(id);
	}
	lasers.push_back(laser);
	return true;
}
void laser_fire(Room &room, Array &events, BossLaser &laser) {
	laser.fired = true;
	bool art = derelict_art_ready("sheet-laserwarn-72-v3") && derelict_art_ready("sheet-laserfire-72-v3");
	double reach = std::min(laser.length, laser_reach(room, laser.x, laser.y, laser.angle, laser.length)); // only shorter
	double dx = std::cos(laser.angle), dy = std::sin(laser.angle);
	for (size_t n = 0; n < laser.segs.size(); ++n) {
		double at = LASER_STEP * (n + 1);
		if (at > reach) { remove(room, events, laser.segs[n], 1); continue; }
		double cx = laser.x + dx * at, cy = laser.y + dy * at;
		if (art) {
			props(room, events, laser.segs[n], d({{"vid", laser_vid("fire", laser.index)}}));
			int64_t id = room.next_id; room.next_id += 2;
			Dictionary hit = shape({cx - 4, cy - 4, 8, 8}, ACTIVE);
			hit.merge(d({{"draw", false}, {"ownertype", 2}, {"damage", LASER_DAMAGE}, {"z", 8}, {"boundsworld", false}}), true);
			add_live(room, events, id, hit);
			laser.hits.push_back(id);
		} else {
			props(room, events, laser.segs[n], d({{"xmp", int64_t((cx - 4) * MP)}, {"ymp", int64_t((cy - 4) * MP)}, {"wmp", 4096}, {"hmp", 4096},
					{"vid", image_vid("sheet-bolt-move-9-v3", 32, 32)}, {"ownertype", 2}, {"damage", LASER_DAMAGE}}));
		}
	}
	laser.length = reach;
}
void boss_lasers_step(Room &room, Array &events, double dt) {
	std::vector<BossLaser> &lasers = boss_lasers[&room];
	for (BossLaser &laser : lasers) {
		laser.age += dt;
		if (!laser.fired && laser.age >= LASER_WARN) laser_fire(room, events, laser);
		if (laser.age >= LASER_WARN + LASER_FIRE) {
			for (int64_t id : laser.segs) remove(room, events, id, 1);
			for (int64_t id : laser.hits) remove(room, events, id, 1);
			laser.segs.clear(); laser.hits.clear();
		}
	}
	lasers.erase(std::remove_if(lasers.begin(), lasers.end(), [](const BossLaser &l) { return l.age >= LASER_WARN + LASER_FIRE; }), lasers.end());
}
void boss_lasers_clear(Room &room, Array &events) {
	for (BossLaser &laser : boss_lasers[&room]) {
		for (int64_t id : laser.segs) remove(room, events, id, 1);
		for (int64_t id : laser.hits) remove(room, events, id, 1);
	}
	boss_lasers[&room].clear();
}

// --- the post-head chase (stage 7) --------------------------------------------
// "when the head dies, it starts chasing the player like etl". MEASURED, the
// ETL Zomputer (22 boss-room recordings, 3 fights; etl_captures; r4
// participants.py / lab_hard.gd for the target rule): the body flies in 2D at
// a constant acceleration toward its target's centre as it was 0.7 s ago
// (0.6 s in the last phases), capped (150 / 162.5 / 175 / 187.5 lpx/s by phase;
// 32 lpx/s^2 early, 150 late), overshoots and swings back, ramps from rest
// after every hold, is clamped to the room (zeroing the axis that hits) and
// passes one-way decks; contact damage 60. Target: re-picked every 10 s or on
// loss; of the players who hurt it in the last 10 s, the one who dealt most
// within 281 lpx (ties: nearer), else the nearest damager, else the nearest
// player; then a 10 % chance to swap to another player within 281 lpx.
// Here: once the head breaks (stage 3, the reactor) the core tears free of its
// legs and chases at ETL's phase 2-3 law (32 lpx/s^2, 150 lpx/s); in the
// meltdown (stage 4) at its phase 4 law (150 lpx/s^2, 175 lpx/s). Like SC's
// laser tanks it stands still while it lasers (DERELICT_DESIGN.md stage 7).
static constexpr double CHASE_ACCEL[2] = {32., 150.}, CHASE_CAP[2] = {150., 175.}, CHASE_LAG[2] = {.7, .6};
static constexpr double CHASE_REPICK = 10., CHASE_REACH = 281., CHASE_CONTACT = 60;
// The core never comes lower than 64 lpx above the floor, so a player on the
// floor (42 tall) can always pass under it; it is faster than a running player
// (ETL's caps), so this is the dodge (and the decks above). INFERRED, fairness.
static constexpr double CHASE_FLOOR_GAP = 64.;
struct ChaseTrack { std::vector<std::array<double, 3>> path; double damage_at = -1e9; double damage = 0; std::vector<std::pair<double, double>> hits; };
struct CustodianChase {
	bool on = false; double x = 0, y = 0, vx = 0, vy = 0, pick_at = 0, hold_until = 0, since = 0, home_x = 0, head_x = 0;
	int64_t target = 0; std::map<int64_t, ChaseTrack> players; uint64_t rng = 0x9e3779b97f4a7c15ULL;
};
std::map<const Room *, CustodianChase> custodian_chases;

double chase_random(CustodianChase &c) { c.rng ^= c.rng << 13; c.rng ^= c.rng >> 7; c.rng ^= c.rng << 17; return double(c.rng >> 11) / double(1ULL << 53); }
// Hook in custodian_feedback: who hurt the Custodian (feedback player_id = [world, objid]).
void boss_chase_damage(Room &room, const Dictionary &feedback) {
	if (String(feedback.get("kind", "")) != "damage") return;
	Variant source = feedback.get("player_id", Variant());
	if (source.get_type() != Variant::ARRAY || Array(source).size() < 2) return;
	int64_t who = Array(source)[1];
	ChaseTrack &track = custodian_chases[&room].players[who];
	track.hits.push_back({room.time, double(int(feedback.get("value", 0)))});
}
std::array<double, 2> chase_centre(const Dictionary &p) const {
	return {(double(p.get("xmp", 0)) + double(p.get("wmp", 15360)) / 2) / MP, (double(p.get("ymp", 0)) + double(p.get("hmp", 21504)) / 2) / MP};
}
void chase_pick(Room &room, CustodianChase &c, const Array &players) {
	int64_t best = 0; double best_damage = -1, best_distance = 1e30, nearest_damager_distance = 1e30; int64_t nearest_damager = 0, nearest = 0; double nearest_distance = 1e30;
	std::vector<int64_t> close;
	for (int i = 0; i < players.size(); ++i) {
		Dictionary p = players[i]; int64_t id = p.get("objid", 0); auto at = chase_centre(p);
		double distance = std::hypot(at[0] - c.x, at[1] - c.y);
		if (distance < nearest_distance) { nearest_distance = distance; nearest = id; }
		if (distance <= CHASE_REACH) close.push_back(id);
		double damage = 0;
		auto found = c.players.find(id);
		if (found != c.players.end()) for (auto &hit : found->second.hits) if (hit.first >= room.time - 10) damage += hit.second;
		if (damage <= 0) continue;
		if (distance < nearest_damager_distance) { nearest_damager_distance = distance; nearest_damager = id; }
		if (distance <= CHASE_REACH && (damage > best_damage || (damage == best_damage && distance < best_distance))) { best = id; best_damage = damage; best_distance = distance; }
	}
	c.target = best ? best : nearest_damager ? nearest_damager : nearest;
	if (close.size() > 1 && chase_random(c) < .1) {
		std::vector<int64_t> others; for (int64_t id : close) if (id != c.target) others.push_back(id);
		if (!others.empty()) c.target = others[size_t(chase_random(c) * others.size()) % others.size()];
	}
	c.pick_at = room.time + CHASE_REPICK;
}
// The core's resting centre on its legs (boss_box part 0).
std::array<double, 2> chase_rest(const Room &room) const { Box core = boss_box(room, 0); return {core.x + core.w / 2, core.y + core.h / 2}; }
// Hook in custodian_step (replaces the reactor's floor slide): the chase itself.
void boss_chase_step(Room &room, Array &events, const Array &players, double dt) {
	Custodian &b = room.boss; if (b.stage < 3 || b.dead) return;
	CustodianChase &c = custodian_chases[&room];
	if (!c.on) {
		auto rest = chase_rest(room); c.on = true; c.x = rest[0]; c.y = rest[1]; c.home_x = b.x; c.head_x = room.live.count(b.ids[1]) ? double(room.live[b.ids[1]].get("xmp", 0)) / MP : b.x - 33; c.vx = c.vy = 0; c.since = room.time; c.pick_at = 0;
		props(room, events, b.ids[0], d({{"damage", int(CHASE_CONTACT)}}));
		boss_title(room, events, "CORE UNBOUND");
		events.push_back(d({{"kind", "screenshake"}, {"magnitude", 8}, {"duration", 480}}));
	}
	for (auto &pair : c.players) {
		auto &path = pair.second.path;
		path.erase(std::remove_if(path.begin(), path.end(), [&](const std::array<double, 3> &s) { return s[0] < room.time - 1.5; }), path.end());
		auto &hits = pair.second.hits;
		hits.erase(std::remove_if(hits.begin(), hits.end(), [&](const std::pair<double, double> &h) { return h.first < room.time - 10; }), hits.end());
	}
	bool present = false;
	for (int i = 0; i < players.size(); ++i) {
		Dictionary p = players[i]; int64_t id = p.get("objid", 0); auto at = chase_centre(p);
		c.players[id].path.push_back({room.time, at[0], at[1]});
		if (id == c.target) present = true;
	}
	if (!present || room.time >= c.pick_at) chase_pick(room, c, players);
	int late = b.stage >= 4 ? 1 : 0;
	double tx = c.x, ty = c.y; bool seen = false;
	auto &path = c.players[c.target].path;
	for (auto &s : path) if (s[0] <= room.time - CHASE_LAG[late]) { tx = s[1]; ty = s[2]; seen = true; }
	if (!seen && !path.empty()) { tx = path.front()[1]; ty = path.front()[2]; }
	double width = double(room.recipe.get("width", 3584)), top = 200, bottom = floor_level() - CHASE_FLOOR_GAP - 80;
	for (double left = dt; left > 1e-6; left -= .05) {
		double step = std::min(.05, left);
		if (room.time < c.hold_until) { c.vx = c.vy = 0; break; }
		double dx = tx - c.x, dy = ty - c.y, distance = std::hypot(dx, dy);
		if (distance > 1) { c.vx += CHASE_ACCEL[late] * dx / distance * step; c.vy += CHASE_ACCEL[late] * dy / distance * step; }
		double speed = std::hypot(c.vx, c.vy);
		if (speed > CHASE_CAP[late]) { c.vx *= CHASE_CAP[late] / speed; c.vy *= CHASE_CAP[late] / speed; }
		c.x += c.vx * step; c.y += c.vy * step;
		if (c.x < 160 || c.x > width - 160) { c.x = std::clamp(c.x, 160., width - 160); c.vx = 0; }
		if (c.y < top || c.y > bottom) { c.y = std::clamp(c.y, top, bottom); c.vy = 0; }
	}
	b.x = c.x;
}
// Hook in the rig loop, just before each part moves: where the chase puts it.
void boss_chase_pose(Room &room, int part, double &x, double &y) {
	const Custodian &b = room.boss; auto found = custodian_chases.find(&room);
	if (b.stage < 3 || found == custodian_chases.end() || !found->second.on) return;
	const CustodianChase &c = found->second; auto rest = chase_rest(room);
	if (part == 0) { Box core = boss_box(room, 0); x = c.x - core.w / 2; y = c.y - core.h / 2; return; }
	if (part == 1) { x = std::clamp(c.head_x, 24., double(room.recipe.get("width", 3584)) - 128.); y = floor_level() - 72; return; } // the broken head lies where it fell
	if ((part == 2 || part == 3) && b.hp[part] <= 0) y += c.y - rest[1]; // broken arms orbit the free core
	if (part >= 4) { Box leg = boss_box(room, part); x = c.home_x + (part == 4 ? -86 : 0); y = leg.y + (b.stage >= 4 ? 240 : 0); } // the legs stay where the core left them
}
// The core stands still while it lasers (SC's tanks stand still 2.525 s).
void boss_chase_hold(Room &room, double seconds) { CustodianChase &c = custodian_chases[&room]; c.hold_until = std::max(c.hold_until, room.time + seconds); c.vx = c.vy = 0; }

// --- the bridge's guns: invulnerable, more, and shut down at the win -----------
// "make it so u cant kill the turrets, and add in more turrets". MEASURED
// reference: EGY's hulk.bossgunturret has no hitpoints and fires until the
// encounter removes it (EGY_BOSS_MEASURED.md); EUB's dumb.flameturret and
// sc_patriarch's sc.cturret are invulnerable too. Every gun in the bridge is
// invulnerable (no HP bar; shots stop on it as on terrain) and shuts down when
// the Custodian falls: lamp out, barrel home, the shutdown clip (13/924, the
// bossgunturret's destroy budget) held on its last, unlit frame.
struct GunShutdown { int64_t id; String key; double age = 0; int last = -1; };
std::map<const Room *, std::vector<GunShutdown>> gun_shutdowns;
bool boss_gun(const Room &room, const Trap &t) const { return t.kind == "wallturret" && room.boss.cx > 0 && !is_mid_pylon(t); }
void boss_lock_gun(Room &room, Trap &t) {
	t.hp = 1 << 30;
	if (!room.live.count(t.mount)) return;
	Dictionary &p = room.live[t.mount];
	p["invulnerable"] = true; p.erase("hitpoints"); p.erase("maxhitpoints");
}
// The defeat: a chain of blasts over the parts (the Bulwark's original
// 27-frame death clip at half duration, V7's death rule) as V7's whiteout
// rises, a callout, and the battery powering down.
void boss_defeat_blasts(Room &room, Array &events) {
	const Custodian &b = room.boss; int n = 0;
	for (int part : {0, 2, 3, 1, 0}) {
		if (!room.live.count(b.ids[part])) continue;
		const Dictionary &p = room.live[b.ids[part]];
		double cx = (double(p.get("xmp", 0)) + double(p.get("wmp", 0)) / 2) / MP + (n % 2 ? 24 : -24), cy = (double(p.get("ymp", 0)) + double(p.get("hmp", 0)) / 2) / MP;
		int64_t id = room.next_id; room.next_id += 2;
		Dictionary blast = shape({cx - 28, cy - 32, 56, 64}, SOLID);
		blast.merge(d({{"vid", image_vid("sheet-bulwark-death-27-v3", 192, 192, 0)}, {"ownertype", 0}, {"z", 11}}), true);
		add_live(room, events, id, blast);
		room.fx.push_back({id, 4, 27, -1, -.12 * n, .99, "sheet-bulwark-death-27-v3", 192, 192});
		++n;
	}
	boss_title(room, events, "CUSTODIAN DESTROYED");
}
void boss_turrets_shutdown(Room &room, Array &events) {
	boss_lasers_clear(room, events);
	boss_defeat_blasts(room, events);
	std::vector<GunShutdown> &list = gun_shutdowns[&room];
	for (Trap &t : room.traps) {
		if (!boss_gun(room, t)) continue; // finish_custodian has already disabled every trap
		t.disabled = true; t.phase = 0;
		show(room, events, t.warning, false);
		String key = "sheet-wall" + String(t.seeking ? "seeker-" : "normal-") + String(wall_directions[t.direction]) + "-shutdown-13-v3";
		if (room.live.count(t.mount)) props(room, events, t.mount, d({{"vid", wall_vid(t, 0)}, {"ownertype", 0}}));
		if (t.gun && room.live.count(t.gun)) {
			int frame = (int(std::round(t.direction * 18.)) + 72) % 72;
			props(room, events, t.gun, d({{"vid", image_vid("sheet-wallgun-move-72-v3", 192, 192, frame)}}));
		}
		if (derelict_art_ready(key)) list.push_back({t.mount, key});
	}
}
void boss_shutdown_step(Room &room, Array &events, double dt) {
	for (GunShutdown &g : gun_shutdowns[&room]) {
		g.age += dt; int frame = std::min(12, int(g.age / .924 * 13));
		if (frame != g.last && room.live.count(g.id)) { props(room, events, g.id, d({{"vid", image_vid(g.key, 96, 96, frame)}})); g.last = frame; }
	}
}
// MEASURED (EGY_BOSS_MEASURED.md, the Dropship's hulk.bossgunturret): 8-18 guns
// (mean 13) in 2336 lpx = 3.4-7.7 per 1000 lpx, all invulnerable, firing on
// SHARED ship-wide timers: an aimed 45-damage shot every 4.15 s after a 1.07 s
// charge (167.8 lpx/s; the gun freezes while it charges), a 6-pellet scatter
// every 7.15 s at 122 lpx/s, a homing missile every 9.66 s (46 -> 231 lpx/s);
// none before 9.8 s; a gun joins once a player is within ~500 lpx. The bridge
// had 16 V7 guns at 480 lpx/s, ~14.6 projectiles/s; it now has 23 (6.4 per
// 1000 lpx) on the EGY law. Nine more are tried, five on the ceiling (>= 130
// lpx apart, EGY's rows) and two in each side column (64 apart, EGY's
// columns); seven fit the walls' clear mounts.
// Stage 11 ("too hard"): the battery keeps EGY's measured shot speeds (bolt()'s
// 75 % is undone for these) and fires a third less often instead.
static constexpr double GUN_AIMED_EVERY = 5.5, GUN_SCATTER_EVERY = 9.5, GUN_HOMING_EVERY = 12.8, GUN_CHARGE = 1.07, GUN_SILENT = 9.8, GUN_JOIN = 500;
static constexpr double GUN_AIMED_SPEED = 167.8, GUN_SCATTER_SPEED = 122, GUN_HOMING_SPEED = 160;
void add_wall_gun(Room &room, int index, int dir, double desired, double width, Rng &rng, bool locked = true) {
	Box site; if (!wall_site(room, dir, desired, width, site)) return;
	double spacing = dir == 0 || dir == 2 ? 64 : 130; // EGY: wall columns 30-60 apart, rows 132-308 (LIVE)
	for (const Trap &other : room.traps) if (other.kind == "wallturret" && other.direction == dir && std::hypot(other.area.x - site.x, other.area.y - site.y) < spacing) return;
	Array events;
	Trap t; t.kind = "wallturret"; t.area = site; t.direction = dir; t.seeking = rng.pick(3) == 0; t.angle = dir * 1.5707963267948966;
	t.mount = 90000 + index * 8; t.warning = t.mount + 2; t.hazard = t.mount + 4; t.gun = t.seeking ? 0 : t.mount + 6; t.slot = index; t.hp = locked ? 1 << 30 : 1440; // 60 %: stage 11
	Dictionary p = shape(site, SOLID); p.merge(d({{"vid", wall_vid(t, 0)}, {"ownertype", 2}, {"armor", 25}, {"invulnerable", locked}, {"terraintype", 1}, {"blocktype", 1}, {"soundprefix", "dumb.inorg"}, {"z", 13}}), true);
	if (!locked) { p["hitpoints"] = t.hp; p["maxhitpoints"] = t.hp; }
	add_live(room, events, t.mount, p, true);
	Dictionary indicator = shape({site.x + 21, site.y + 21, 6, 6}, WARNING); indicator["draw"] = false; indicator["z"] = 6;
	add_live(room, events, t.warning, indicator, true);
	Dictionary unused = shape({site.x, site.y, 1, 1}, 0); unused["draw"] = false; add_live(room, events, t.hazard, unused, true);
	if (t.gun) { auto pivot = wall_pivot(t); int frame = (int(std::round(t.angle / 6.283185307179586 * 72)) + 72) % 72;
		Dictionary gun = shape({pivot.first - 48, pivot.second - 48, 96, 96}, SOLID);
		gun.merge(d({{"vid", image_vid("sheet-wallgun-move-72-v3", 192, 192, frame)}, {"ownertype", 0}, {"z", 12}}), true);
		add_live(room, events, t.gun, gun, true); }
	room.traps.push_back(t);
	Array traps = room.recipe["traps"];
	Dictionary spec = d({{"kind", "wallturret"}, {"mount", t.mount}, {"gun", t.gun}, {"warning", t.warning}, {"hazard", t.hazard}, {"box", values(site)}, {"direction", dir}, {"seeking", t.seeking}, {"invulnerable", locked},
		{"bullet_speed", t.seeking ? WALL_SEEK_SPEED : WALL_NORMAL_SPEED}, {"warning_seconds", 1.1}});
	traps.push_back(spec);
	Dictionary meta = room.recipe["metadata"];
	if (meta.has("wall_turrets")) { Array mounts = meta["wall_turrets"]; mounts.push_back(spec); } else meta["wall_turrets"] = a({spec});
}
void boss_seed_turrets(Room &room, double width) {
	Rng rng{role_seed(seed, "boss") ^ UINT64_C(0x5eed6a7)};
	int index = 16;
	for (double x : {700., 1330., 1768., 2207., 2884.}) add_wall_gun(room, index++, 1, x, width, rng); // ceiling, between V7's
	for (int dir : {0, 2}) for (double y : {424., 584.}) add_wall_gun(room, index++, dir, y, width, rng); // side columns, between V7's
	int guns = 0;
	for (Trap &t : room.traps) if (boss_gun(room, t)) { boss_lock_gun(room, t); ++guns; }
	Dictionary meta = room.recipe["metadata"]; meta["boss_guns_invulnerable"] = true; meta["fixed_wall_turret_count"] = guns;
}
struct GunClock { double aimed = -1, scatter = -1, homing = -1; };
// Hook first in wall_turret_step: the bridge's guns follow the EGY battery law.
bool boss_gun_step(Room &room, Array &events, Trap &t, const Array &players, double dt) {
	if (!boss_gun(room, t)) return false;
	const Custodian &b = room.boss;
	if (!b.active || b.dead || t.disabled) return true;
	auto pivot = wall_pivot(t); double axis = t.direction * 1.5707963267948966, best = GUN_JOIN; Dictionary target;
	for (int i = 0; i < players.size(); ++i) { Dictionary p = players[i]; auto at = chase_centre(p);
		double angle = std::atan2(at[1] - pivot.second, at[0] - pivot.first), distance = std::hypot(at[0] - pivot.first, at[1] - pivot.second);
		if (distance < best && std::fabs(wrap_angle(angle - axis)) < 1.4 && sight(room, pivot.first + std::cos(axis) * 28, pivot.second + std::sin(axis) * 28, at[0], at[1])) { target = p; best = distance; } }
	// which salvo is charging now (shared clocks from the fight's start)
	double age = b.age - GUN_SILENT; int kind = -1; double into = 0;
	if (age >= 0) {
		double periods[3] = {GUN_AIMED_EVERY, GUN_SCATTER_EVERY, GUN_HOMING_EVERY};
		for (int k = 0; k < 3; ++k) { double local = std::fmod(age + (k ? 1.9 * k : 0.), periods[k]); if (local < GUN_CHARGE + .1) { kind = k; into = local; break; } }
	}
	bool charging = kind >= 0 && into < GUN_CHARGE && !target.is_empty();
	if (charging && t.phase != 1) { auto at = chase_centre(target); t.aim_x = at[0]; t.aim_y = at[1]; t.fired = 0; t.target_cursor = kind; }
	if (!charging && t.phase == 1 && t.fired == 0) {
		kind = int(t.target_cursor);
		// release: the charge just ended
		double angle = std::atan2(t.aim_y - pivot.second, t.aim_x - pivot.first);
		double x = pivot.first + std::cos(t.angle) * 40, y = pivot.second + std::sin(t.angle) * 40;
		// INFERRED (fairness): no point-blank release, a player within 160 lpx of the muzzle is spared
		if (sight(room, x, y, t.aim_x, t.aim_y) && std::hypot(t.aim_x - x, t.aim_y - y) >= 160) {
			if (t.seeking && kind == 2) bolt(room, events, x, y, angle, GUN_HOMING_SPEED / SHOT_SPEED, 42, 6. * SHOT_SPEED, int64_t(target.is_empty() ? 0 : int64_t(target.get("objid", 1))));
			else if (kind == 1) for (int j = 0; j < 6; ++j) bolt(room, events, x, y, angle + (j - 2.5) * .2, GUN_SCATTER_SPEED / SHOT_SPEED, 38, 7. * SHOT_SPEED); // 11.5 deg apart (EGY spread not measured)
			else if (kind == 0) bolt(room, events, x, y, angle, GUN_AIMED_SPEED / SHOT_SPEED, 45, 7. * SHOT_SPEED);
		}
		t.fired = 1;
	}
	int phase = charging ? 1 : 0;
	if (phase != t.phase) { show(room, events, t.warning, phase == 1); t.phase = phase; }
	if (!charging && !target.is_empty()) { auto at = chase_centre(target);
		double wanted = axis + std::clamp(wrap_angle(std::atan2(at[1] - pivot.second, at[0] - pivot.first) - axis), -1.25, 1.25);
		t.angle += std::clamp(wrap_angle(wanted - t.angle), -1.5 * dt, 1.5 * dt); }
	int pose = charging ? std::min(9, int(into / GUN_CHARGE * 10)) : int(room.time / 1.32 * 10) % 10;
	String body = wall_vid(t, pose); if (String(room.live[t.mount].get("vid", "")) != body) props(room, events, t.mount, d({{"vid", body}}));
	if (t.gun) { int frame = (int(std::round(t.angle / 6.283185307179586 * 72)) + 72) % 72; String gun = image_vid("sheet-wallgun-move-72-v3", 192, 192, frame);
		if (String(room.live[t.gun].get("vid", "")) != gun) props(room, events, t.gun, d({{"vid", gun}})); }
	return true;
}
// Hook in reply() for the bridge: the fight's state for tests and tools.
void boss_reply(Room &room, Dictionary &out) {
	Dictionary status = out["status"];
	auto c = custodian_chases.find(&room);
	Array lasers;
	for (const BossLaser &l : boss_lasers[&room]) lasers.push_back(d({{"age", l.age}, {"fired", l.fired}, {"index", l.index}, {"length", l.length}, {"segments", int64_t(l.segs.size())}}));
	int guns = 0, locked = 0;
	for (const Trap &t : room.traps) if (boss_gun(room, t)) { ++guns; if (room.live.count(t.mount) && bool(room.live[t.mount].get("invulnerable", false))) ++locked; }
	status["custodian"] = d({{"chase", c != custodian_chases.end() && c->second.on},
		{"chase_target", c != custodian_chases.end() ? c->second.target : int64_t(0)},
		{"core", c != custodian_chases.end() ? a({c->second.x, c->second.y, c->second.vx, c->second.vy}) : Array()},
		{"lasers", lasers}, {"hp", a({room.boss.hp[0], room.boss.hp[1], room.boss.hp[2], room.boss.hp[3]})}, {"guns", guns}, {"guns_locked", locked}, {"decks", int64_t(boss_decks[&room].size())}});
}

// --- the pattern director (stage 7) -------------------------------------------
// Replaces V7's attack block, keeping its rhythm and the arms' clips: each
// attack is a 1.98 s charge (the 31-pose charge clip: every pattern's
// telegraph) and a 1.98 s attack (the 30-pose clip), then a short rest. The
// patterns escalate stage by stage; once the head breaks the core chases
// between attacks and stands still to laser. Bullet speeds, sizes, spoke
// counts, gaps and caps are calibrated in DERELICT_DESIGN.md stage 7 against
// the measured SC, EGY and ETL bosses; derelict_boss_fight_verify plays every
// stage with a dodge bot (a clear move at every decision, no forced hit).
enum BossPattern { ARM_FANS, SLAM, GAP_RING, SWEEP, SPIRAL, LASER_FAN, LASER_CROSS };
static constexpr int BOSS_CYCLE[5][4] = {
	{ARM_FANS, GAP_RING, ARM_FANS, SLAM}, // (stage 0 unused)
	{ARM_FANS, GAP_RING, SLAM, SWEEP},    // stage 1: the arms
	{SPIRAL, GAP_RING, SLAM, SWEEP},      // stage 2: the exposed head
	{LASER_FAN, GAP_RING, LASER_FAN, SPIRAL}, // stage 3: the core unbound
	{LASER_CROSS, SPIRAL, LASER_FAN, SWEEP}};  // stage 4: meltdown
static constexpr double BOSS_REST[5] = {1.8, 1.8, 1.5, 1.35, .9}; // x1.5 (stage 11: slower)
static constexpr double SWEEP_SPEED = 160., SWEEP_SPACING = 30., SWEEP_GAP = 100.;
struct BossDirector { int stage = 0, slot = 0; double ring_at = 0; };
std::map<const Room *, BossDirector> boss_directors;

std::pair<double, double> boss_muzzle(Room &room, int part, double u, double v) {
	const Dictionary &p = room.live[room.boss.ids[part]];
	return {(double(p.get("xmp", 0)) + double(p.get("wmp", 0)) * u) / MP, (double(p.get("ymp", 0)) + double(p.get("hmp", 0)) * v) / MP};
}
void boss_stage_title(Room &room, Array &events, int stage) {
	static const char *titles[5] = {"", "THE CUSTODIAN", "HEAD EXPOSED", "CORE UNBOUND", "MELTDOWN"};
	if (stage >= 2 && stage <= 4 && stage != 3) { boss_title(room, events, titles[stage]); events.push_back(d({{"kind", "screenshake"}, {"magnitude", 6}, {"duration", 360}})); }
}
// A bullet wall leaving the core both ways, with a gap along the floor.
void boss_sweep(Room &room, Array &events, double x) {
	double top = 96, gap_top = floor_level() - SWEEP_GAP;
	for (int dir : {-1, 1})
		for (double y = top; y < gap_top; y += SWEEP_SPACING) bolt(room, events, x + dir * 90, y, dir > 0 ? 0. : 3.141592653589793, SWEEP_SPEED, 38, 7.);
}
void boss_patterns_step(Room &room, Array &events, const Array &players, double px, double py, double dt) {
	Custodian &b = room.boss; double f = floor_level(); BossDirector &dir = boss_directors[&room];
	if (b.stage != dir.stage) { boss_stage_title(room, events, b.stage); dir.stage = b.stage; dir.slot = 0; }
	int stage = std::clamp(b.stage, 1, 4);
	boss_lasers_step(room, events, dt);
	// while the core chases, light gap rings keep the floor busy between attacks
	if (stage >= 3 && b.attack_age < 0 && room.time >= dir.ring_at) {
		dir.ring_at = room.time + (stage == 4 ? 1.3 : 1.6);
		auto m = boss_muzzle(room, 0, .5, .5); ring(room, events, m.first, m.second, 12, room.time * .7, 160, 2, 36);
	}
	if (b.attack_age < 0 && room.time >= b.attack_at) {
		b.attack_age = 0; b.pose_at = room.time; b.pattern = BOSS_CYCLE[stage][dir.slot++ % 4]; ++b.sequence;
		b.aim_x = px; b.aim_y = py; b.shot_at = 0; b.volley = 0;
		if (b.pattern == SLAM) { move_live(room, events, 71000, b.aim_x - 60, f - 8, 1); move_live(room, events, 71001, b.aim_x - 60, f - 8, 1); show(room, events, 71000, true); }
		if (b.pattern == LASER_FAN || b.pattern == LASER_CROSS) boss_chase_hold(room, 3.0); // SC's tanks stand still to fire
	}
	if (b.attack_age < 0) return;
	double before = b.attack_age; b.attack_age += dt;
	// lasers: the warning ends as the attack clip starts (charge 0.98 s -> 1.98 s)
	if ((b.pattern == LASER_FAN || b.pattern == LASER_CROSS) && before < .98 && b.attack_age >= .98) {
		auto m = boss_muzzle(room, 0, .5, .5);
		double aim = std::atan2(py - m.second, px - m.first);
		if (b.pattern == LASER_FAN) for (double off : {-.6, 0., .6}) boss_laser(room, events, m.first, m.second, aim + off);
		else for (int k = 0; k < 4; ++k) boss_laser(room, events, m.first, m.second, aim + k * 1.5707963267948966);
	}
	if (b.attack_age >= 1.98 && b.attack_age - 1.98 >= b.shot_at) {
		if (b.pattern == SLAM) show(room, events, 71000, false);
		b.shot_at += b.pattern == SPIRAL ? .32 : .42; ++b.volley; // spiral: 6.3 (meltdown 9.4) bullets/s (stage 11; was .24)
		switch (b.pattern) {
		case ARM_FANS:
			for (int arm = 2; arm <= 3; ++arm) if (b.hp[arm] > 0) { auto m = boss_muzzle(room, arm, arm == 2 ? .5 : .75, .8); fan(room, events, m.first, m.second, b.aim_x, b.aim_y, 5, .14, 240, 42); }
			break;
		case SLAM:
			if (b.volley == 1) { fan(room, events, b.aim_x, f - 48, b.aim_x - 500, f - 160, 7, .08, 240, 55); fan(room, events, b.aim_x, f - 48, b.aim_x + 500, f - 160, 7, .08, 240, 55); }
			break;
		case GAP_RING:
			if (b.volley % 2 == 1) { auto m = boss_muzzle(room, 0, .5, .45); int spokes = stage == 1 ? 20 : stage == 2 ? 24 : stage == 3 ? 16 : 20;
				ring(room, events, m.first, m.second, spokes, b.sequence * 1.3 + b.volley * .5, stage == 4 ? 210 : 185, stage == 3 ? 3 : 4, 40); }
			break;
		case SWEEP:
			if (b.volley == 1) boss_sweep(room, events, boss_muzzle(room, 0, .5, .5).first);
			break;
		case SPIRAL: {
			// 2 arms (3 in the meltdown), a bullet an arm every 0.24 s (33 lpx open along an arm), turning 0.31 rad (17.8 deg) a shot (ETL 14.4, EVQ 26.7)
			int arms = stage == 4 ? 3 : 2; int part = stage == 2 ? 1 : 0;
			auto m = boss_muzzle(room, part, .5, .5);
			for (int k = 0; k < arms; ++k) bolt(room, events, m.first, m.second, b.volley * .31 + k * 6.283185307179586 / arms, 170, 38, 5.);
			break; }
		default: break;
		}
		if (b.stage == 2 && b.volley % 2 == 0 && b.pattern != SPIRAL) { auto m = boss_muzzle(room, 1, .5, .7); fan(room, events, m.first, m.second, px, py, 5, .11, 230, 38); } // 310 -> 230: ETL's measured 228.7 is the fastest real aimed fire
	}
	if (b.attack_age > 3.96) { b.attack_age = -1; b.attack_at = room.time + BOSS_REST[stage]; }
}

// Floor lanes (V6's eight 300-lpx vents, 20 lpx apart): V7 armed two (four
// once the head broke) ADJACENT lanes, up to a 1,260-lpx strip no player can
// leave in its 1.2 s warning. Now two lanes are armed, every fourth, in every
// stage (the chase, the lasers and the battery carry the escalation), so the
// nearest safe floor is never more than half a lane (150 lpx, 1.07 s at a
// run) away and 600+ lpx of floor between armed lanes stays clear.
bool boss_lane_chosen(const Room &room, int lane) const { return lane % 4 == 0; }
// Broken arms are debris once the core flies free: they no longer hurt.
bool boss_arm_debris(const Room &room, int part) const { return room.boss.stage >= 3 && room.boss.hp[part] <= 0; }

// --- the V8 trap sprites' switch (deploy safety) -----------------------------
// ChatGPT's V8 trap art (fullrun_derelict_trap_art.inc) turns the traps' plain
// warning/active strips into sprite sheets; a client without the new add-on
// pack draws nothing for them (no telegraph). BARSTEAK_DERELICT_TRAP_ART=0 in
// the server's environment keeps the plain strips, for a server deployed before
// its clients; unset or 1: the sprites. Read once.
bool trap_art_on() const {
	static const int on = OS::get_singleton() != nullptr && OS::get_singleton()->get_environment("BARSTEAK_DERELICT_TRAP_ART") == "0" ? 0 : 1;
	return on == 1;
}
