// Route pressure (research/docs/DERELICT_DESIGN.md stage 4). Included inside
// DerelictRun by fullrun_derelict.cpp. Hook: seed_mobs calls route_extra_mobs
// once per piece, after the piece's original two or three robots.
//
// MEASURED (derelict_difficulty_verify, 16 seeds): the route held 115 robots,
// 300 k effective HP, 4.2 robots per 1000 lpx, and the approach alone 52 % of
// it. EGY's route holds ~310 k EHP (12.7 enemies / 1000 lpx), ETL's ~865 k
// (29.2; egy-profile.md, etl-profile.md). The budget now rises room by room:
// ROUTE_PER_PIECE robots per piece (the original count first, then extras in
// clear cells that touch no other robot), so the approach kept its exact
// "three times the previous roster" (42-45) and no longer holds half the route.
// Species HP is raised in the combat file's mob_hp table (x1.8).

// robots per piece by room tier: entry, cargo, reactor, catwalks, assembly,
// hull, approach (unchanged: its triple rule counts its own pieces)
static constexpr int ROUTE_PER_PIECE[7] = {4, 5, 6, 6, 7, 7, 3};

bool route_overlaps_robot(const Room &room, const Box &candidate, double gap) const {
	for (const Drone &other : room.drones) {
		if (other.dead) continue;
		int ow = other.species == 4 ? 56 : 32, oh = other.species == 4 ? 64 : other.species == 1 ? 48 : 32;
		if (overlaps_box(candidate, {other.x - ow / 2., other.y - oh / 2., double(ow), double(oh)}, gap)) return true;
	}
	return false;
}

// Adds the piece's extra robots: species from the room's own roster cycle,
// spread across the piece, alternating the low and middle bands; the nearest
// navigable cell to each wanted spot that is clear of terrain and of every
// other robot. Grounded species (Warden, Bulwark) settle on the floor below.
void route_extra_mobs(Room &room, Array &events, int tier, int piece, int already, double left, double w, double width,
		const int (&roster)[4]) {
	if (tier >= 5) return; // the hull and the approach spread theirs (stage 8)
	int want = ROUTE_PER_PIECE[std::min(tier, 6)];
	for (int k = already; k < want; ++k) {
		int species = roster[(piece + k) % 4];
		double wx = left + 72 + (w - 144) * (k - already + .5) / std::max(1, want - already);
		double wy = floor_level() - (k % 2 ? 256 : 128);
		Drone probe; probe.species = species;
		int w_px = species == 4 ? 56 : 32, h_px = species == 4 ? 64 : species == 1 ? 48 : 32;
		double best = 1e30, bx = 0, by = 0; bool found = false;
		for (int cell = 0; cell < int(room.nav.size()); ++cell) {
			if (!room.nav[cell]) continue;
			double x = (cell % room.nx) * 32 + 16, y = (cell / room.nx) * 32 + 16;
			if (x < left + 72 || x > left + w - 72) continue;
			if (species == 1 || species == 4) y = floor_below(room, x, y + h_px / 2) - h_px / 2;
			if (!mob_clear(room, probe, x, y)) continue;
			if (route_overlaps_robot(room, {x - w_px / 2., y - h_px / 2., double(w_px), double(h_px)}, 24)) continue;
			double score = std::hypot(x - wx, (y - wy) * 1.5);
			if (score < best) { best = score; bx = x; by = y; found = true; }
		}
		if (found) spawn_mob(room, events, species, bx, by, std::max(288., left - 256), std::min(width - 288, left + w + 256), true);
	}
}

// --- stage 8: the open pre-boss rooms ------------------------------------------
// "make the pre boss rooms more open, with more turrets and more mobs. It
// should be quite open, with the main obstacle being the enemies." MEASURED
// references (research/docs/DERELICT_DESIGN.md stage 8): open real combat
// rooms hold 14-20 enemies per 1000 lpx (EGY median 13.9, green 18.2; ETL
// post-mid 21.3-21.8), spaced >= 95 lpx apart on average (EGY 102, SC 110), on
// >= 3 heights; turret batteries 5-6 per 1000 lpx (EFB sector_2 5.5, EGY's
// boss 5.6), >= 130 lpx apart on a surface, destructible before the boss.
// The approach swaps its low passages and chicane for the most open modules
// (broken-span .98, crane-bay .96 open air against low-passage .71 and
// bulkhead-chicane .73) and borrows their scene art until the approach's own
// exists; the hull is already open (.94-.95). V7's "three times the previous
// roster" (42-45 clumped within 64 lpx of each original) becomes 12 robots a
// piece spread >= 95 apart (~58, 16 per 1000 lpx); the hull gets 11 a piece.
static constexpr int PREBOSS_PER_PIECE_APPROACH = 11, PREBOSS_PER_PIECE_HULL = 11; // approach 12 -> 11: keeps T6 (largest room <= 30 %) after the open rooms (stage 9)
static constexpr double PREBOSS_SPACING = 95.;
bool preboss_role(const String &role) const { return role == "approach" || role == "hull"; }

// The scene image a room piece wears: its own, else the room that owns the
// module's art (the approach's open modules come from the catwalks and cargo).
String scene_art_role(const String &role, const String &part) const {
	if (derelict_art_ready("scene-" + role + "-" + part + "-v3")) return role;
	for (const char *other : {"catwalks", "cargo", "reactor", "assembly", "hull", "entry", "salvage", "approach"})
		if (derelict_art_ready("scene-" + String(other) + "-" + part + "-v3")) return String(other);
	return role;
}

void preboss_spread_mobs(Room &room, Array &events, const String &role, double width, const int (&roster)[4]) {
	int want = role == "approach" ? PREBOSS_PER_PIECE_APPROACH : PREBOSS_PER_PIECE_HULL;
	Array parts = room.recipe["pieces"];
	for (int i = 0; i < parts.size(); ++i) {
		Dictionary part = parts[i]; double left = part["x"], w = part["width"];
		int already = 0;
		for (const Drone &bot : room.drones) if (!bot.dead && bot.x >= left && bot.x < left + w) ++already;
		for (int k = already; k < want; ++k) {
			int species = roster[(i + k) % 4];
			double wx = left + 72 + (w - 144) * (k + .5) / want, wy = floor_level() - 128 - (k % 3) * 128; // three heights
			Drone probe; probe.species = species;
			int w_px = species == 4 ? 56 : 32, h_px = species == 4 ? 64 : species == 1 ? 48 : 32;
			double best = 1e30, bx = 0, by = 0; bool found = false;
			for (int cell = 0; cell < int(room.nav.size()); ++cell) {
				if (!room.nav[cell]) continue;
				double x = (cell % room.nx) * 32 + 16, y = (cell / room.nx) * 32 + 16;
				if (x < left + 48 || x > left + w - 48) continue;
				if (species == 1 || species == 4) y = floor_below(room, x, y + h_px / 2) - h_px / 2;
				if (!mob_clear(room, probe, x, y)) continue;
				bool spaced = true;
				for (const Drone &other : room.drones) if (!other.dead && std::hypot(other.x - x, other.y - y) < PREBOSS_SPACING) { spaced = false; break; }
				if (!spaced) continue;
				double score = std::hypot(x - wx, (y - wy) * 1.5);
				if (score < best) { best = score; bx = x; by = y; found = true; }
			}
			if (found) spawn_mob(room, events, species, bx, by, std::max(288., left - 256), std::min(width - 288, left + w + 256), true);
		}
	}
}
// More guns: the approach keeps V7's twelve and adds five on the ceiling and
// two in each side column, the floor left to the robots (~21, 5.7 per 1000
// lpx); the hull, which
// had none, gets eight a row and two a side wall where the mounts are clear.
void preboss_turrets(Room &room, const String &role, double width) {
	Rng rng{role_seed(seed, role) ^ UINT64_C(0x0be2a7e)};
	int index = 0;
	for (const Trap &t : room.traps) if (t.kind == "wallturret") index = std::max(index, int((t.mount - 90000) / 8) + 1);
	if (role == "approach") {
		// the floor stays the robots': the new guns go on the ceiling and the side walls
		for (int k = 0; k < 5; ++k) add_wall_gun(room, index++, 1, 256 + (width - 512) * (k + .5) / 5 - 160, width, rng, false);
		for (int dir : {0, 2}) for (double y : {416., 592.}) add_wall_gun(room, index++, dir, y, width, rng, false);
	} else {
		for (int dir : {1, 3}) for (int k = 0; k < 8; ++k) add_wall_gun(room, index++, dir, 256 + (width - 512) * (k + 1) / 9, width, rng, false);
		for (int dir : {0, 2}) for (double y : {floor_level() - 160, floor_level() - 320}) add_wall_gun(room, index++, dir, y, width, rng, false);
	}
	int guns = 0; for (const Trap &t : room.traps) if (t.kind == "wallturret") ++guns;
	Dictionary meta = room.recipe["metadata"]; meta["fixed_wall_turret_count"] = guns;
}

// --- stage 4b: assemblers (production) and lockdown shutters --------------------
// Art behind the swap point (fullrun_derelict_boss.inc derelict_art_ready;
// spec in DERELICT_DESIGN.md section 5, items 2-4). MEASURED references:
// EGY's spawn bays release a robot every 4.0-7.1 s (EGY_BOSS_MEASURED.md);
// clip budgets from dumb.teleportspawner (idle 15/990, death 11/726),
// forest.goblinhive (build 16/2000) and sc.spiritspawner (release 12/1320,
// the robot leaves at 792 ms). The assembler: 4,000 HP, armor 50, a Skimmer or
// a Lancer every 6-8 s (the build clip is its 2 s telegraph) while a player is
// within 600 lpx, at most 3 of its own alive; one a room from the cargo hold
// on (T12: a producer in >= 5 of the 7 route rooms). The shutter (EGY's
// force-field role): a 32 x 504 bulkhead across the room's middle seam,
// hulk.fgen's 3,000 HP and armor 75 (r4), no fire; it opens when destroyed.
static constexpr int ASSEMBLER_HP = 2400, ASSEMBLER_ARMOR = 50, ASSEMBLER_CAP = 3, SHUTTER_HP = 1800, SHUTTER_ARMOR = 75; // 60 % (stage 11)
static constexpr double ASSEMBLER_RANGE = 600, ASSEMBLER_BUILD = 2.0, ASSEMBLER_RELEASE = 1.32, ASSEMBLER_HANDOFF = .792;
struct Assembler { int64_t id = 0, art = 0, lamp = 0; double x = 0, floor = 0, timer = 0, clock = 0; int hp = ASSEMBLER_HP, phase = 0, frame = -1, built = 0; bool dead = false; std::vector<int64_t> children; String clip; };
struct Shutter { int64_t id = 0, art = 0; Box box; int hp = SHUTTER_HP; bool dead = false; };
std::map<const Room *, std::vector<Assembler>> assemblers;
std::map<const Room *, std::vector<Shutter>> shutters;

bool production_role(const String &role) const { return role == "cargo" || role == "reactor" || role == "catwalks" || role == "assembly" || role == "hull" || role == "approach"; }
bool shutter_role(const String &role) const { return role == "reactor" || role == "catwalks" || role == "assembly" || role == "hull" || role == "approach"; }
bool box_clear_of_room(const Room &room, const Box &b) const {
	for (const Drone &bot : room.drones) {
		if (bot.dead) continue;
		double w = bot.species == 4 ? 56 : 32, h = bot.species == 4 ? 64 : bot.species == 1 ? 48 : 32;
		if (overlaps_box(b, {bot.x - w / 2, bot.y - h / 2, w, h}, 4)) return false;
	}
	for (const Trap &t : room.traps) if (overlaps_box(b, t.area, 16)) return false;
	return true;
}
int robots_in(const Room &room, const Box &b) const {
	int n = 0;
	for (const Drone &bot : room.drones) {
		if (bot.dead) continue;
		double w = bot.species == 4 ? 56 : 32, h = bot.species == 4 ? 64 : bot.species == 1 ? 48 : 32;
		if (overlaps_box(b, {bot.x - w / 2, bot.y - h / 2, w, h}, 4)) ++n;
	}
	return n;
}
bool traps_clear(const Room &room, const Box &b) const { for (const Trap &t : room.traps) if (overlaps_box(b, t.area, 16)) return false; return true; }
// Takes back an initial robot (one standing where an assembler must go).
void unseed_mob(Room &room, Drone &bot) {
	bot.dead = true; bot.state = "dead"; room.live.erase(bot.id);
	Array objects = Dictionary(room.recipe["world"])["objects"];
	for (int i = objects.size() - 1; i >= 0; --i) if (int64_t(Array(objects[i])[0]) == bot.id) objects.remove_at(i);
	for (const char *key : {"enemy_ids", "dynamic_ids"}) { Array ids = room.recipe[key]; int at = ids.find(bot.id); if (at >= 0) ids.remove_at(at); }
}
String assembler_vid(const Assembler &a, const String &clip, int frames, int frame) { return image_vid("sheet-assembler-" + clip + "-" + String::num_int64(frames) + "-v3", 256, 192, frame); }
bool assembler_art() const { return derelict_art_ready("sheet-assembler-idle-15-v3"); }
bool shutter_art() const { return derelict_art_ready("sheet-shutterfield-idle-15-v3"); }

void production_seed(Room &room, const String &role, double width) {
	Array events, parts = room.recipe["pieces"];
	if (production_role(role)) {
		// the middle piece first, then outward; spots every 48 lpx across each
		int n = parts.size(); bool placed = false;
		// the dense pre-boss rooms: the clearest floor spot, taking back the
		// one or two extra robots standing on it
		int fewest = 1 << 30; Box spot; double spot_x = 0, spot_floor = 0;
		for (int k = 1; k < n; ++k) {
			Dictionary part = parts[k]; double left = part["x"], w = part["width"], x = 0, fy = 0;
			for (double want = left + 80; want <= left + w - 80; want += 48) {
				if (!trap_surface(room, want, left, left + w, 96, x, fy)) continue;
				Box b{x - 48, fy - 64, 96, 64};
				if (!traps_clear(room, b)) continue;
				int crowd = robots_in(room, b);
				if (crowd < fewest) { fewest = crowd; spot = b; spot_x = x; spot_floor = fy; }
			}
		}
		if (fewest <= 2) {
			for (Drone &bot : room.drones) {
				if (bot.dead) continue;
				double w = bot.species == 4 ? 56 : 32, h = bot.species == 4 ? 64 : bot.species == 1 ? 48 : 32;
				if (overlaps_box(spot, {bot.x - w / 2, bot.y - h / 2, w, h}, 4)) unseed_mob(room, bot);
			}
		}
		for (int step = 0; step < n && !placed; ++step) {
			int k = n / 2 + (step % 2 ? -(step + 1) / 2 : step / 2);
			if (k < 1 || k >= n) continue;
			Dictionary part = parts[k]; double left = part["x"], w = part["width"], x = 0, fy = 0;
			bool found = false; Box b;
			for (double want = left + 80; want <= left + w - 80 && !found; want += 48) {
				if (!trap_surface(room, want, left, left + w, 96, x, fy)) continue;
				b = {x - 48, fy - 64, 96, 64};
				found = box_clear_of_room(room, b);
			}
			if (!found) continue;
			placed = true;
			Assembler a; a.id = 76000 + int64_t(assemblers[&room].size()) * 8; a.art = a.id + 2; a.lamp = a.id + 4; a.x = x; a.floor = fy;
			a.timer = 3.0 + double(role_seed(seed, role) % 3);
			Dictionary p = shape(b, SOLID);
			p.merge(d({{"ownertype", 2}, {"hitpoints", a.hp}, {"maxhitpoints", a.hp}, {"armor", ASSEMBLER_ARMOR}, {"invulnerable", false},
				{"terraintype", 1}, {"blocktype", 1}, {"soundprefix", "dumb.inorg"}, {"z", 12}}), true);
			if (assembler_art()) p["vid"] = ""; else p["vid"] = image_vid("trap-turret-v3", 192, 128); // placeholder: the trap turret's body
			add_live(room, events, a.id, p, true);
			if (assembler_art()) { Dictionary art = shape({x - 16, fy - 48 - 16, 32, 32}, SOLID); art.merge(d({{"vid", assembler_vid(a, "idle", 15, 0)}, {"ownertype", 0}, {"z", 12}}), true); add_live(room, events, a.art, art, true); }
			Dictionary lamp = shape({x - 6, fy - 72, 12, 6}, WARNING); lamp["draw"] = false; lamp["z"] = 13; add_live(room, events, a.lamp, lamp, true);
			assemblers[&room].push_back(a);
			break;
		}
	}
	if (shutter_role(role) && parts.size() >= 3) {
		Dictionary part = parts[parts.size() / 2]; double seam = part["x"];
		double top = -1, bottom = -1;
		for (double y = 96; y < floor_level() + 8; y += 2) { bool solid = solid_at(room, seam, y); if (!solid && top < 0) top = y; if (top >= 0 && solid) { bottom = y; break; } }
		if (top > 0 && bottom - top >= 160) {
			Shutter s; s.id = 77000 + int64_t(shutters[&room].size()) * 4; s.art = s.id + 2; s.box = {seam - 16, top, 32, bottom - top};
			Dictionary p = shape(s.box, WARNING);
			p.merge(d({{"ownertype", 2}, {"hitpoints", s.hp}, {"maxhitpoints", s.hp}, {"armor", SHUTTER_ARMOR}, {"invulnerable", false},
				{"terraintype", 1}, {"blocktype", 1}, {"soundprefix", "dumb.inorg"}, {"z", 12}}), true);
			if (shutter_art()) p["vid"] = image_vid("sheet-shutterfield-idle-15-v3", 64, int(s.box.h * 2), 0);
			add_live(room, events, s.id, p, true);
			// robots do not fly through it
			for (int cell = 0; cell < int(room.nav.size()); ++cell) { double cx = (cell % room.nx) * 32 + 16, cy = (cell / room.nx) * 32 + 16; if (overlaps_box({cx - 16, cy - 16, 32, 32}, s.box, 8)) room.nav[cell] = 0; }
			shutters[&room].push_back(s);
		}
	}
	Dictionary meta = room.recipe["metadata"];
	meta["assemblers"] = int64_t(assemblers[&room].size()); meta["shutters"] = int64_t(shutters[&room].size());
}
// Hook in the step's feedback loop.
void production_feedback(Room &room, Array &events, const Dictionary &f) {
	int64_t id = f.get("victim", f.get("objid", 0)); String kind = f.get("kind", "");
	for (Assembler &a : assemblers[&room]) if (!a.dead && a.id == id) {
		if (kind == "damage") a.hp -= std::max(0, int(f.get("value", 0)));
		if (a.hp <= 0 || (kind == "destroy" && int(f.get("reason", 0)) == 2)) {
			a.dead = true; a.hp = 0;
			Drone ghost; ghost.id = a.id; ghost.species = 4; death_fx(room, events, ghost);
			remove(room, events, a.id, 1); remove(room, events, a.art, 1); remove(room, events, a.lamp, 1);
		} else if (kind == "damage") props(room, events, a.id, d({{"hitpoints", a.hp}}));
	}
	for (Shutter &s : shutters[&room]) if (!s.dead && s.id == id) {
		if (kind == "damage") s.hp -= std::max(0, int(f.get("value", 0)));
		if (s.hp <= 0 || (kind == "destroy" && int(f.get("reason", 0)) == 2)) {
			s.dead = true; s.hp = 0; remove(room, events, s.id, 1);
			for (int cell = 0; cell < int(room.nav.size()); ++cell) { double cx = (cell % room.nx) * 32 + 16, cy = (cell / room.nx) * 32 + 16; if (overlaps_box({cx - 16, cy - 16, 32, 32}, s.box, 8)) room.nav[cell] = body_clear(room, cx, cy); }
			events.push_back(d({{"kind", "screenshake"}, {"magnitude", 4}, {"duration", 240}}));
		} else if (kind == "damage") props(room, events, s.id, d({{"hitpoints", s.hp}}));
	}
}
// Hook after mobs_step: the assemblers' build cycle.
void production_step(Room &room, Array &events, const Array &players, double dt) {
	for (Assembler &a : assemblers[&room]) {
		if (a.dead) continue;
		bool near = false;
		for (int i = 0; i < players.size(); ++i) { Dictionary p = players[i]; auto at = chase_centre(p); if (std::hypot(at[0] - a.x, at[1] - a.floor) < ASSEMBLER_RANGE) near = true; }
		a.children.erase(std::remove_if(a.children.begin(), a.children.end(), [&](int64_t c) { for (const Drone &bot : room.drones) if (bot.id == c) return bot.dead; return true; }), a.children.end());
		if (a.phase == 0) {
			if (near) a.timer -= dt;
			if (a.timer <= 0 && int(a.children.size()) < ASSEMBLER_CAP) { a.phase = 1; a.clock = 0; show(room, events, a.lamp, true); }
		} else {
			a.clock += dt;
			if (a.phase == 1 && a.clock >= ASSEMBLER_BUILD) { a.phase = 2; a.clock = 0; show(room, events, a.lamp, false); }
			if (a.phase == 2 && a.clock >= ASSEMBLER_HANDOFF && a.built == 0) {
				int species = (room.drones.size() + a.children.size()) % 2 ? 2 : 0; // a Lancer or a Skimmer
				size_t before = room.drones.size();
				if (spawn_mob(room, events, species, a.x, a.floor - 96, std::max(288., a.x - 640), std::min(double(room.recipe.get("width", 3584)) - 288, a.x + 640)) && room.drones.size() > before)
					a.children.push_back(room.drones.back().id);
				a.built = 1;
			}
			if (a.phase == 2 && a.clock >= ASSEMBLER_RELEASE) { a.phase = 0; a.built = 0; a.timer = 8.0 - ASSEMBLER_BUILD - ASSEMBLER_RELEASE + 2.0 * double((a.id / 8 + int64_t(room.time)) % 3) / 2.0; /* a robot each 8-10 s (was 6-8): stage 11 */ }
		}
		if (assembler_art()) {
			String clip = a.phase == 1 ? "build" : a.phase == 2 ? "release" : a.hp < ASSEMBLER_HP * .4 ? "damaged" : "idle";
			int frames = clip == "build" ? 16 : clip == "release" ? 12 : 15, ms = clip == "build" ? 2000 : clip == "release" ? 1320 : 990;
			double t = a.phase ? a.clock : std::fmod(room.time, ms / 1000.);
			int frame = std::min(frames - 1, int(t * 1000 * frames / ms));
			if (frame != a.frame || clip != a.clip) { props(room, events, a.art, d({{"vid", assembler_vid(a, clip, frames, frame)}})); a.frame = frame; a.clip = clip; }
		}
	}
}

// --- doubled platforms (2026-11-15, "some of the platforms are two platforms") --
// The surface manifest (research/tools/derelict/platform_layout.py) made a
// ledge that is both a legacy hover and attached to structure into TWO
// platforms: an attached fixed shelf where the ledge was AND a hover deck moved
// 16-96 lpx off it, the same width. A ledge is now one or the other: the
// attached shelf stays, its hover copy is not emitted. Separately, the
// manifest's skip_ledges never matched (Array::has compared the int index with
// JSON's floats), so every replaced ledge also stayed as an invisible collider
// under its art. Checked by game/tools/derelict_platform_verify.tscn.
bool skip_ledge(const Array &skip, int index) const {
	for (int i = 0; i < skip.size(); ++i) if (int(double(skip[i])) == index) return true;
	return false;
}
// A collision ledge where the art already has a platform (a fixed shelf, a
// hover deck, or the spot a deck was moved off) is not emitted: it would be an
// invisible second platform. Module coordinates, before mirroring.
bool ledge_under_art(const Dictionary &art, const Box &ledge) const {
	auto near = [&](const Box &b) { return std::min(ledge.x + ledge.w, b.x + b.w) - std::max(ledge.x, b.x) > 0 && std::fabs(ledge.y - b.y) <= 12; };
	Array fixed = art.get("fixed", Array()), hover = art.get("hover", Array());
	for (int i = 0; i < fixed.size(); ++i) if (near(box(Dictionary(fixed[i])["box"]))) return true;
	for (int i = 0; i < hover.size(); ++i) {
		Dictionary h = hover[i];
		if (near(box(h["box"])) || (h.has("source_box") && near(box(h["source_box"])))) return true;
	}
	return false;
}
bool hover_copies_shelf(const Dictionary &hover, const Array &fixed) const {
	if (!hover.has("source_box")) return false;
	Box source = box(hover["source_box"]);
	for (int i = 0; i < fixed.size(); ++i) {
		Box shelf = box(Dictionary(fixed[i])["box"]);
		if (std::fabs(shelf.x - source.x) <= 8 && std::fabs(shelf.y - source.y) <= 8 && std::fabs(shelf.w - source.w) <= 16) return true;
	}
	return false;
}

// --- stage 10: fire more often; only the big ones are walls --------------------
// "make the enemies in the derlict shoot more often. Also, only make the big
// enemies walls, and make the smaller ones not walls." MEASURED, real regular
// enemies (retail captures: EGY drones and lizards, EVQ, EUB, ETL, EFB):
// small ones fire every ~2.1 s (q25 1.97, fastest 1.28 dumb.trooper, 1.52
// robosweeper, 1.62 lizard commando) after a 0.25-0.77 s windup; heavy ones
// every ~4 s (fastest 2.09) after 0.8-2 s; turrets 3.0-3.35 s (ETL turretv/
// turreth, EFB iturret). The Derelict's small robots waited 1.122 s and
// cycled ~2.4 s; now 0.66 s (the lizards' 0.66-0.72) and 1.6 s, the faster end;
// their attack clips play faster to land the shot on the same frame, every
// frame kept (V7's death-speed rule). The Bulwark (the Foreman's body) keeps
// its 1.122 s windup and 5.5 s clip: it already fans every 0.25 s through its
// recovery. Wall guns and the midboss pylons cycle 3.0 s (was 5.8), floor
// trap guns 3.2 s; the bridge's battery keeps EGY's measured law.
// Solidity: no moving enemy is solid in real StarBreak (only static
// structures are terraintype 1); by the user's rule the big bodies are walls
// (the Bulwark class: Bulwark, Foreman) and the rest pass through.
// Stage 11 ("derelict is too hard. make enemies shoot slower, have 60% health,
// and their bullets be slower too"): back to the pre-stage-10 cadence (1.122 s
// windup, ~2.4 s; wall guns 5.8 s), every shot at 75 % speed with the same
// reach (bolt()), 60 % health throughout. DERELICT_DESIGN.md stage 11.
static constexpr double SMALL_WINDUP = 1.122, SMALL_INTERVAL = 2.372, HEAVY_WINDUP = 1.122, WALL_CYCLE = 5.8, SHOT_SPEED = .75;
double mob_windup(int species) const { return species == 4 ? HEAVY_WINDUP : SMALL_WINDUP; }
double mob_cooldown(int species) const { return species == 4 ? 1.1 : SMALL_INTERVAL - SMALL_WINDUP; }
int attack_play_ms(int species) const { return species == 4 ? attack_ms[4] : int(std::lround(attack_ms[species] * SMALL_WINDUP / 1.122)); }
bool mob_solid(int species) const { return species == 4; }
double trap_period(const Trap &t) const { return 5.8 + t.slot * .25; } // trap guns back to 5.8 s (stage 11)
