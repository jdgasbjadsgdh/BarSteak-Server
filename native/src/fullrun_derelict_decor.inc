// Rear-wall props (research/docs/DERELICT_DESIGN.md, wall decor). Included
// inside DerelictRun by fullrun_derelict.cpp; hook: get() after door_locks_seed.
// USER-REQUESTED 2026-11-15: "create art to go on the walls as well to make
// the map look more filled up." The rooms are open now (stage 9), so props go
// on the rear wall of every route room, the midboss arena and the bridge.
//
// Rules from the art pass (DERELICT_ART_PASS_V3.md; sizes from its ETL lab
// scenery calibration: lab.box, pipe3, pipe, panel1/wall1): equipment meets a
// floor or ceiling support edge; major wall elements sit >= 300 native px
// (150 lpx) apart; candidates on the 160-lpx rear grid. Props are scenery:
// behind play (z 600, in front of the room's backdrop at 650), no collision,
// never over a door, platform (with its motion), trap, gun, robot, assembler,
// shutter, boss part or arrival point (8 lpx clear). A panel carries a status
// light. Variety is seeded per room.
//
// Swap point: a prop is placed only when its PNG is in scene-v3/pieces
// (derelict_art_ready), so the pass is safe to ship before the art exists.
// BARSTEAK_DERELICT_DECOR_PREVIEW=1 (tests only) places them as if the art were
// there, so derelict_decor_verify can check the layout without the files.
struct DecorKind { const char *key; double w, h; int anchor; bool major; int variants; };
// anchor: 0 floor (stands on its bottom edge), 1 ceiling (hangs from its top
// edge), 2 wall (centred at a height)
static constexpr DecorKind DECOR_KINDS[] = {
	{"decor-fusebox", 40, 52, 0, false, 3}, {"decor-panel", 48, 80, 0, true, 3}, {"decor-pipes", 64, 102, 0, true, 2},
	{"decor-conduit-tall", 75, 319, 0, true, 1}, {"decor-vent", 48, 32, 2, false, 1}, {"decor-cables", 160, 32, 1, false, 1},
	{"decor-machinebank", 208, 256, 0, true, 2}, {"decor-hazardsign", 32, 32, 2, false, 1}};
static constexpr int DECOR_WEIGHTS[] = {5, 4, 4, 1, 3, 2, 2, 2};
static constexpr int64_t DECOR_ID = 79000;
static constexpr double DECOR_GRID = 160., DECOR_MAJOR_GAP = 150., DECOR_MINOR_GAP = 64., DECOR_CLEAR = 8.;

bool decor_preview() const {
	static const int on = OS::get_singleton() != nullptr && OS::get_singleton()->get_environment("BARSTEAK_DERELICT_DECOR_PREVIEW") == "1" ? 1 : 0;
	return on == 1;
}
bool decor_art(const String &key) const { return decor_preview() || derelict_art_ready(key); }
String decor_key(const DecorKind &k, int variant) const {
	return k.variants > 1 ? String(k.key) + "-" + String::num_int64(variant + 1) + "-v3" : String(k.key) + "-v3";
}
// Everything a prop must stay clear of, in lpx.
std::vector<Box> decor_blockers(Room &room) {
	std::vector<Box> out;
	for (auto &row : room.live) {
		const Dictionary &p = row.second; int64_t id = row.first;
		bool door = id >= 2 && id <= 4;
		bool platform = int(p.get("terraintype", 0)) == 2;
		bool actor = int(p.get("ownertype", 0)) == 2 && (int(p.get("terraintype", 0)) == 1 || p.has("hitpoints") || bool(p.get("invulnerable", false)));
		bool boss = id >= 70000 && id <= 70011;
		bool lock = id >= DOOR_LOCK_ID && id < DOOR_LOCK_ID + 100;
		if (!(door || platform || actor || boss || lock)) continue;
		Box b{double(p.get("xmp", 0)) / MP, double(p.get("ymp", 0)) / MP, double(p.get("wmp", 0)) / MP, double(p.get("hmp", 0)) / MP};
		if (door) b = {b.x - 24, b.y - 24, b.w + 48, b.h + 24}; // a doorway's surround
		out.push_back(b);
	}
	for (const Trap &t : room.traps) out.push_back({t.area.x - 8, t.area.y - 8, t.area.w + 16, t.area.h + 16});
	for (const Drone &bot : room.drones) if (!bot.dead) out.push_back({bot.x - 32, bot.y - 36, 64, 72});
	auto decks = boss_decks.find(&room);
	if (decks != boss_decks.end()) for (const BossDeck &deck : decks->second) {
		Box b = deck.home; if (deck.axis == 0) { b.x -= deck.amp; b.w += 2 * deck.amp; } else { b.y -= deck.amp; b.h += 2 * deck.amp; }
		out.push_back({b.x, b.y - 48, b.w, b.h + 48}); // a deck and a player standing on it
	}
	Dictionary entries = room.recipe["entries"]; Array names = entries.keys();
	for (int i = 0; i < names.size(); ++i) { Array at = entries[names[i]]; if (at.size() >= 2) out.push_back({double(at[0]) / MP - 16, double(at[1]) / MP - 24, 62, 90}); }
	return out;
}
// The underside of the ceiling above (x, y), or -1.
double ceiling_above(const Room &room, double x, double y) const {
	for (double py = y; py > 24; py -= 2) if (solid_at(room, x, py)) return py + 2;
	return -1;
}
void decor_seed(Room &room) {
	if (!scene_textured) return;
	String role = room.recipe["role"];
	Array pieces = room.recipe["pieces"]; if (pieces.is_empty()) return;
	double left = double(Dictionary(pieces[0])["x"]) + 64, right = double(Dictionary(pieces[pieces.size() - 1])["x"]) + double(Dictionary(pieces[pieces.size() - 1])["width"]) - 64;
	std::vector<Box> blockers = decor_blockers(room), placed;
	std::vector<bool> major;
	Rng rng{role_seed(seed, role) ^ UINT64_C(0xdec0de)};
	int total = 0; for (int w : DECOR_WEIGHTS) total += w;
	Array events, keys; int64_t id = DECOR_ID; int lights = 0;
	auto clear_of = [&](const Box &b, bool is_major) {
		for (const Box &x : blockers) if (overlaps_box(b, x, DECOR_CLEAR)) return false;
		for (size_t i = 0; i < placed.size(); ++i) {
			double gap = (is_major && major[i]) ? DECOR_MAJOR_GAP : DECOR_MINOR_GAP;
			double dx = std::max(0., std::max(placed[i].x - (b.x + b.w), b.x - (placed[i].x + placed[i].w)));
			double dy = std::max(0., std::max(placed[i].y - (b.y + b.h), b.y - (placed[i].y + placed[i].h)));
			if (std::hypot(dx, dy) < gap) return false;
		}
		return true;
	};
	for (double gx = left + DECOR_GRID / 2; gx < right; gx += DECOR_GRID) {
		// up to three tries a grid cell, by weight
		for (int attempt = 0; attempt < 3; ++attempt) {
			int roll = int(rng.pick(total)), k = 0; while (roll >= DECOR_WEIGHTS[k]) roll -= DECOR_WEIGHTS[k++];
			const DecorKind &kind = DECOR_KINDS[k];
			int variant = int(rng.pick(kind.variants));
			String key = decor_key(kind, variant);
			if (!decor_art(key)) continue;
			double x = gx - kind.w / 2, y = 0;
			if (kind.anchor == 0) {
				double fx = 0, fy = 0;
				if (!trap_surface(room, gx, gx - kind.w, gx + kind.w, kind.w, fx, fy)) continue;
				x = fx - kind.w / 2; y = fy - kind.h;
			} else if (kind.anchor == 1) {
				double top = ceiling_above(room, gx, floor_level() - 200); if (top < 0) continue;
				if (solid_at(room, gx - kind.w / 2 + 2, top - 3) == false || solid_at(room, gx + kind.w / 2 - 2, top - 3) == false) continue;
				y = top;
			} else {
				double top = ceiling_above(room, gx, floor_level() - 200); if (top < 0) continue;
				y = top + (floor_level() - top) * .3 - kind.h / 2;
			}
			Box b{x, y, kind.w, kind.h};
			if (b.x < left || b.x + b.w > right || b.y < 24) continue;
			// in the air in front of the rear wall, not sunk into terrain
			int solid = 0, samples = 0;
			for (double sy = b.y + 4; sy < b.y + b.h - 2; sy += 16) for (double sx = b.x + 4; sx < b.x + b.w - 2; sx += 16) { ++samples; solid += solid_at(room, sx, sy); }
			if (samples && solid * 10 > samples) continue;
			if (!clear_of(b, kind.major)) continue;
			Dictionary p = shape(b, BACK);
			p.merge(d({{"vid", image_vid(key, int(kind.w * 2), int(kind.h * 2))}, {"ownertype", 0}, {"z", 600}, {"boundsworld", false}}), true);
			add_live(room, events, id, p, true); id += 2;
			placed.push_back(b); major.push_back(kind.major); if (!keys.has(key)) keys.push_back(key);
			if (String(kind.key) == "decor-panel" && decor_art("sheet-decor-statuslight-4-v3")) {
				Dictionary l = shape({b.x + b.w - 26, b.y + 2, 32, 32}, BACK);
				l.merge(d({{"vid", image_vid("sheet-decor-statuslight-4-v3", 32, 32, int(rng.pick(4)))}, {"ownertype", 0}, {"z", 599}, {"boundsworld", false}}), true);
				add_live(room, events, id, l, true); id += 2; ++lights;
				if (!keys.has("sheet-decor-statuslight-4-v3")) keys.push_back("sheet-decor-statuslight-4-v3");
			}
			break;
		}
	}
	Dictionary meta = room.recipe["metadata"];
	meta["decor"] = int64_t(placed.size()); meta["decor_lights"] = lights; meta["decor_keys"] = keys;
	Array boxes; for (const Box &b : placed) boxes.push_back(values(b));
	meta["decor_boxes"] = boxes;
}
// The status lights blink: 4 frames, 528 ms (a frame each 132 ms), every
// light in step, only while players are in the room.
void decor_step(Room &room, Array &events) {
	int frame = int(room.time / .132) % 4;
	for (int64_t id = DECOR_ID; room.live.count(id); id += 2) {
		Dictionary &p = room.live[id]; String vid = p.get("vid", "");
		if (!vid.contains("sheet-decor-statuslight-4-v3")) continue;
		String want = image_vid("sheet-decor-statuslight-4-v3", 32, 32, frame);
		if (vid != want) props(room, events, id, d({{"vid", want}}));
	}
}
