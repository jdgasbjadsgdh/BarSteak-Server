// The Lockdown Foreman, the Derelict's midboss (research/docs/DERELICT_DESIGN.md
// stage 3). Included inside DerelictRun by fullrun_derelict.cpp. Hooks:
// seed_mobs (seed_midboss), DerelictRun::step (mid_step), the feedback loops
// (mid_pylon_hold, mid_foreman_hold) and reply (mid_reply).
//
// Structure after ETL's midboss (MEASURED, etl-profile.md: eight 9,000-HP
// shield blocks that fall one per ~15 s whatever the overkill, then a body
// phase of 45-53 s; killed at 172.6-190.1 s room age, any party): six shield
// pylons -- the arena's floor and ceiling guns -- ring a command unit that is
// invulnerable while any pylon stands. A pylon can fall only every
// MID_PYLON_EVERY s after engagement (six: >= 120 s); then the exposed Foreman
// holds at least MID_EXPOSED_MIN s. Production bays build escorts all fight.
// Parts scale with the party as the Custodian's do (+30 % a player, to six).
// Targets (DERELICT_DESIGN.md T7/T8): >= 195 s for 2-21 players, <= 300 s solo.
//
// Art: every piece is existing original Derelict art with its full clips --
// the pylons are the V7 wall guns (10 idle / 13 death frames, hulk.bossgunturret
// budgets), the Foreman the Bulwark's dumb.heavy budgets (14 / 48 / 27) at its
// native size (96 x 96 logical, comparable to ETL's 64 x 64 midboss inside
// 128 x 128 blocks and EGY's 64 x 64 Seekers; INFERRED). A dedicated Foreman
// sheet set is ChatGPT's (design doc section 5).

static constexpr int MID_PYLONS = 6, MID_PYLON_HP = 3600, MID_PYLON_ARMOR = 50; // HP, gates 60 % (stage 11)
static constexpr int MID_FOREMAN_HP = 36000, MID_FOREMAN_ARMOR = 40;
static constexpr double MID_PYLON_EVERY = 12., MID_EXPOSED_MIN = 48.;
static constexpr double MID_BUILD_SHIELDED = 12., MID_BUILD_EXPOSED = 18.; // slower (stage 11)
static constexpr int MID_ADDS_SHIELDED = 6, MID_ADDS_EXPOSED = 4;
struct MidBoss {
	bool engaged = false, exposed = false, won = false;
	double engaged_at = 0, exposed_at = 0, build_at = 0, won_at = 0, pin_sent = -1, pressed_until = -1; // pressed: the 2026-11-16 fix
	int builds = 0;
	int64_t foreman = 0;
	std::vector<int64_t> adds;
};
std::map<const Room *, MidBoss> midbosses;

bool is_mid_pylon(const Trap &t) const { return t.kind == "wallturret" && t.mount >= 91000 && t.mount < 92000; }
Drone *mid_foreman(Room &room) {
	auto found = midbosses.find(&room);
	if (found == midbosses.end()) return nullptr;
	for (Drone &bot : room.drones) if (bot.id == found->second.foreman) return &bot;
	return nullptr;
}
int mid_pylons_left(const Room &room) const {
	int left = 0;
	for (const Trap &t : room.traps) if (is_mid_pylon(t) && !t.disabled) ++left;
	return left;
}
// Pylons that may have fallen by now: one each MID_PYLON_EVERY s of the fight.
int mid_breaks_allowed(const Room &room) const {
	auto found = midbosses.find(&room);
	if (found == midbosses.end() || !found->second.engaged) return 0;
	return int((room.time - found->second.engaged_at) / MID_PYLON_EVERY);
}

void seed_midboss(Room &room, double width) {
	Array events, specs;
	MidBoss &m = midbosses[&room];
	m = MidBoss();
	for (int i = 0; i < MID_PYLONS; ++i) {
		int dir = i < 3 ? 3 : 1; // three on the floor aiming up, three on the ceiling aiming down
		double desired = 256 + (width - 512) * (i % 3 + 1) / 4.;
		Box site;
		if (!wall_site(room, dir, desired, width, site)) { error = "Derelict midboss cannot place its shield pylons"; return; }
		Trap t; t.kind = "wallturret"; t.area = site; t.direction = dir; t.seeking = i % 2 == 1;
		t.angle = dir * 1.5707963267948966; t.mount = 91000 + i * 8; t.warning = t.mount + 2; t.hazard = t.mount + 4;
		t.gun = t.seeking ? 0 : t.mount + 6; t.slot = i; t.hp = MID_PYLON_HP;
		Dictionary p = shape(site, SOLID);
		p.merge(d({{"vid", wall_vid(t, 0)}, {"ownertype", 2}, {"hitpoints", t.hp}, {"maxhitpoints", t.hp},
			{"armor", MID_PYLON_ARMOR}, {"invulnerable", false}, {"terraintype", 1}, {"blocktype", 1},
			{"soundprefix", "dumb.inorg"}, {"z", 13}}), true);
		add_live(room, events, t.mount, p, true);
		Box lamp{site.x + 21, site.y + 21, 6, 6}; Dictionary indicator = shape(lamp, WARNING);
		indicator["draw"] = false; indicator["z"] = 6; add_live(room, events, t.warning, indicator, true);
		Dictionary unused = shape({site.x, site.y, 1, 1}, 0); unused["draw"] = false; add_live(room, events, t.hazard, unused, true);
		if (t.gun) {
			auto pivot = wall_pivot(t); int frame = (int(std::round(t.angle / 6.283185307179586 * 72)) + 72) % 72;
			Dictionary gun = shape({pivot.first - 48, pivot.second - 48, 96, 96}, SOLID);
			gun.merge(d({{"vid", image_vid("sheet-wallgun-move-72-v3", 192, 192, frame)}, {"ownertype", 0}, {"z", 12}}), true);
			add_live(room, events, t.gun, gun, true);
		}
		room.traps.push_back(t);
		Dictionary spec = d({{"kind", "wallturret"}, {"role", "pylon"}, {"mount", t.mount}, {"gun", t.gun}, {"warning", t.warning},
			{"hazard", t.hazard}, {"box", values(site)}, {"direction", dir}, {"seeking", t.seeking}, {"warning_seconds", 1.1}});
		specs.push_back(spec); Array traps = room.recipe["traps"]; traps.push_back(spec);
	}
	// the Foreman on the arena's deck, nearest the middle that fits it
	bool placed = false;
	for (int shift = 0; shift <= 640 && !placed; shift += 32) for (int sign : {1, -1}) {
		double x = width / 2 + shift * sign;
		if (spawn_mob(room, events, 4, x, floor_level() - 64, 288, width - 288, true)) { placed = true; break; }
		if (!shift) break;
	}
	if (!placed) { error = "Derelict midboss cannot place the Foreman"; return; }
	Drone &f = room.drones.back();
	m.foreman = f.id; f.hp = f.maxhp = MID_FOREMAN_HP;
	Dictionary fp = room.live[f.id];
	fp["hitpoints"] = f.hp; fp["maxhitpoints"] = f.maxhp; fp["armor"] = MID_FOREMAN_ARMOR; fp["invulnerable"] = true;
	// the way back holds while the fight runs; the way on waits for the win
	Dictionary links = room.recipe["links"];
	if (links.has("2")) { Dictionary link = links["2"]; link["requires"] = "escape_allowed"; }
	if (links.has("3")) { Dictionary link = links["3"]; link["requires"] = "mid_defeated"; }
	Dictionary entries = room.recipe["entries"];
	entries["combat"] = a({int64_t((width / 2 - 420) * MP), int64_t((floor_level() - 42) * MP)});
	Dictionary meta = room.recipe["metadata"];
	meta["midboss"] = d({{"name", "Lockdown Foreman"}, {"pylons", MID_PYLONS}, {"pylon_hp", MID_PYLON_HP}, {"pylon_armor", MID_PYLON_ARMOR},
		{"foreman_hp", MID_FOREMAN_HP}, {"foreman_armor", MID_FOREMAN_ARMOR}, {"pylon_every_s", MID_PYLON_EVERY},
		{"exposed_min_s", MID_EXPOSED_MIN}, {"foreman_id", f.id}});
	Array ids; for (int n = 0; n < specs.size(); ++n) ids.push_back(Dictionary(specs[n])["mount"]);
	Dictionary mid = meta["midboss"]; mid["pylon_ids"] = ids;
	meta["enemy_roster"] = a({"Lockdown Foreman", "Skimmer", "Lancer", "Warden"}); meta["original_enemy_art"] = true;
	meta["enemy_walls"] = true; meta["boss_pending"] = false;
}

// Feedback hook (DerelictRun::step, trap branch): a pylon whose turn to fall
// has not come keeps 1 HP.
void mid_pylon_hold(Room &room, Trap &t) {
	if (!is_mid_pylon(t) || t.hp >= 1) return;
	int broken = MID_PYLONS - mid_pylons_left(room);
	if (broken >= mid_breaks_allowed(room)) t.hp = 1;
}
// Feedback hook (drone branch): the Foreman takes nothing while shielded and
// keeps 1 HP until its exposed phase has lasted MID_EXPOSED_MIN s.
void mid_foreman_hold(Room &room, Drone &bot) {
	auto found = midbosses.find(&room);
	if (found == midbosses.end() || bot.id != found->second.foreman) return;
	MidBoss &m = found->second;
	if (!m.exposed) { bot.hp = bot.maxhp; return; }
	int floor = mid_foreman_floor(room, bot);
	if (bot.hp < floor) { bot.hp = floor; m.pressed_until = room.time + 1.0; } // the party presses on its floor
}
// The exposed Foreman's floor drains with its gate (2026-11-16, "midbos cant
// seem to die"): a party fast enough to reach the old 1-HP hold watched an
// empty bar for up to the whole exposed minimum. Now the floor runs from full
// at exposure down to 1 as the gate's time runs out; while the party's damage
// presses on it the Foreman's HP follows it down, so the bar keeps moving and
// it falls the moment its time is up. A party that stops attacking sees it stop.
int mid_foreman_floor(const Room &room, const Drone &bot) const {
	auto found = midbosses.find(&room);
	if (found == midbosses.end() || !found->second.exposed) return 0;
	double left = MID_EXPOSED_MIN - (room.time - found->second.exposed_at);
	if (left <= 0) return 0;
	return std::max(1, int(std::ceil(bot.maxhp * left / MID_EXPOSED_MIN)));
}

void mid_break_pylon(Room &room, Array &events, Trap &t) {
	t.disabled = true;
	wall_death_fx(room, events, t);
	if (t.gun) remove(room, events, t.gun, 1);
	remove(room, events, t.mount, 1); show(room, events, t.warning, false); show(room, events, t.hazard, false);
}
bool mid_build(Room &room, Array &events, int species, double x, double y, double width) {
	int at = nearest_cell(room, x, y, 288, width - 288);
	if (at < 0) return false;
	return spawn_mob(room, events, species, (at % room.nx) * 32 + 16, (at / room.nx) * 32 + 16, 288, width - 288, false);
}
void mid_win(Room &room, Array &events, MidBoss &m) {
	m.won = true; m.won_at = room.time;
	for (Shot &s : room.shots) { s.remaining = 0; remove(room, events, s.id, 1); }
	room.shots.clear();
	for (Trap &t : room.traps) if (!t.disabled) {
		if (is_mid_pylon(t)) mid_break_pylon(room, events, t);
		else { t.disabled = true; show(room, events, t.warning, false); show(room, events, t.hazard, false); }
	}
	for (Drone &bot : room.drones) if (!bot.dead) { death_fx(room, events, bot); remove(room, events, bot.id, 1); bot.dead = true; bot.hp = 0; bot.state = "dead"; }
	events.push_back(d({{"kind", "screenshake"}, {"magnitude", 8}, {"duration", 480}}));
	boss_title(room, events, "LOCKDOWN LIFTED");
}

void mid_step(Room &room, Array &events, const Array &players, double dt) {
	auto found = midbosses.find(&room);
	if (found == midbosses.end()) return;
	MidBoss &m = found->second;
	if (m.won) return;
	Drone *f = mid_foreman(room);
	double width = double(Array(Dictionary(room.recipe["metadata"])["bounds"])[2]);
	if (!m.engaged) {
		for (int i = 0; i < players.size(); ++i) {
			Dictionary p = players[i];
			double x = (double(p.get("xmp", 0)) + double(p.get("wmp", 15360)) / 2) / MP;
			if (x <= 400 || x >= width - 400) continue;
			m.engaged = true; m.engaged_at = room.time; m.build_at = room.time + 4;
			double scale = 1. + std::min(5, int(players.size()) - 1) * .3;
			if (f) { f->hp = f->maxhp = int(MID_FOREMAN_HP * scale); props(room, events, f->id, d({{"hitpoints", f->hp}, {"maxhitpoints", f->maxhp}})); }
			for (Trap &t : room.traps) if (is_mid_pylon(t)) { t.hp = int(MID_PYLON_HP * scale); props(room, events, t.mount, d({{"hitpoints", t.hp}, {"maxhitpoints", t.hp}})); }
			boss_title(room, events, "LOCKDOWN FOREMAN");
			break;
		}
		if (!m.engaged) return;
	}
	// pylons whose turn has come and whose damage is done fall now
	int allowed = mid_breaks_allowed(room);
	for (Trap &t : room.traps) {
		if (!is_mid_pylon(t) || t.disabled || t.hp > 1) continue;
		if (MID_PYLONS - mid_pylons_left(room) >= allowed) break;
		mid_break_pylon(room, events, t);
	}
	if (!m.exposed && mid_pylons_left(room) == 0) {
		m.exposed = true; m.exposed_at = room.time;
		if (f) props(room, events, f->id, d({{"invulnerable", false}}));
		boss_title(room, events, "FOREMAN EXPOSED");
	}
	// while the party presses on the floor, the Foreman follows it down
	if (f && m.exposed && !f->dead && room.time < m.pressed_until) {
		int floor = std::max(1, mid_foreman_floor(room, *f));
		if (floor < f->hp) { f->hp = floor; if (room.time >= m.pin_sent + .25) { props(room, events, f->id, d({{"hitpoints", f->hp}})); m.pin_sent = room.time; } }
	}
	if (f && m.exposed && !f->dead && f->hp <= 1 && room.time - m.exposed_at >= MID_EXPOSED_MIN) {
		death_fx(room, events, *f); f->dead = true; f->hp = 0; f->state = "dead"; f->target = 0; remove(room, events, f->id, 1);
	}
	if (!f || f->dead) { mid_win(room, events, m); return; }
	// production bays, upper left and right: escorts all fight
	int alive = 0;
	for (int64_t id : m.adds) for (const Drone &bot : room.drones) if (bot.id == id && !bot.dead) ++alive;
	int cap = m.exposed ? MID_ADDS_EXPOSED : MID_ADDS_SHIELDED;
	if (room.time >= m.build_at && alive < cap) {
		static constexpr int shielded[4] = {0, 2, 0, 2}, exposed[4] = {1, 0, 2, 0};
		int species = (m.exposed ? exposed : shielded)[m.builds % 4];
		double x = m.builds % 2 ? width * .8 : width * .2;
		if (mid_build(room, events, species, x, floor_level() - 360, width)) { m.adds.push_back(room.drones.back().id); ++m.builds; }
		m.build_at = room.time + (m.exposed ? MID_BUILD_EXPOSED : MID_BUILD_SHIELDED);
	}
}

// reply hook: the room's win, its doors and the fight's state for the run.
void mid_reply(Room &room, Dictionary &out) {
	auto found = midbosses.find(&room);
	if (found == midbosses.end()) return;
	const MidBoss &m = found->second;
	Dictionary flags = out["flags"];
	flags["mid_defeated"] = m.won;
	flags["escape_allowed"] = !m.engaged || m.won;
	out["defeated"] = m.won ? a({"mid"}) : Array();
	Dictionary status = out["status"];
	status["phase"] = m.won ? "done" : m.engaged ? "midboss" : "exploring";
	Drone *f = mid_foreman(room);
	Array pylons, pylon_hp;
	for (const Trap &t : room.traps) if (is_mid_pylon(t) && !t.disabled) { pylons.push_back(t.mount); pylon_hp.push_back(t.hp); }
	double gate = 0;
	if (m.engaged && !m.won) gate = m.exposed ? std::max(0., MID_EXPOSED_MIN - (room.time - m.exposed_at))
		: std::max(0., (MID_PYLONS - int(pylons.size()) + 1) * MID_PYLON_EVERY - (room.time - m.engaged_at));
	status["mid"] = d({{"engaged", m.engaged}, {"exposed", m.exposed}, {"won", m.won}, {"pylon_ids", pylons}, {"pylon_hp", pylon_hp},
		{"foreman", m.foreman}, {"foreman_hp", f ? f->hp : 0}, {"foreman_max", f ? f->maxhp : 0}, {"gate_left", gate},
		{"fight_time", m.engaged ? (m.won ? m.won_at : room.time) - m.engaged_at : 0.}, {"builds", m.builds}});
	if (f) status["reward_feet"] = a({f->x, floor_below(room, f->x, f->y)});
}
