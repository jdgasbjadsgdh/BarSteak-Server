// Locked doors look closed (research/docs/DERELICT_DESIGN.md, door locks).
// Included inside DerelictRun by fullrun_derelict.cpp. USER-REQUESTED
// 2026-11-15: "If theres a midboss or a boss, and the player canot go in the
// next door, it should look closed." Every door whose link carries a
// requirement (the midboss room's and the bridge's: the way back while the
// fight runs, the way on until the win) gets a shutter over its doorway,
// drawn exactly while the requirement is unmet and hidden the moment it is
// met. Hooks: get() after seed_mobs (door_locks_seed), step() after the
// rooms' own steps (door_locks_step).
//
// The doorway is the dark opening MEASURED in ChatGPT's door art (120 x 200
// native px, drawn 60 x 100 lpx at the door's box): door-airlock-v3 16,24
// 36 x 70 lpx; door-bulkhead-v3 17,24 38 x 68 (door_lock_opening). Right-hand
// doors are drawn mirrored, so the opening mirrors with them.
// Art through the swap point (derelict_art_ready; spec: section 5):
//   door-shutter-closed-v3.png  120 x 200, the shutter over the opening only;
//   door-lamp-locked-v3.png     120 x 200, red lock lamps over the jamb/top;
//   sheet-doorlock-close-8-v3.png  8 frames of 120 x 200, 528 ms, played as
//   the door locks (then the still shutter holds).
// Placeholder until then, plain fills every client with the pack draws: a
// steel shutter over the opening with three dark slats, and red lamp strips
// over the jamb and the top strip.
struct DoorLock { int door = 0; Box frame; Box opening; bool mirrored = false; std::vector<int64_t> parts; int64_t art = 0, lamp = 0, anim = 0; bool shown = false; double closing = -1; int frame_shown = -1; };
std::map<const Room *, std::vector<DoorLock>> door_locks;
static constexpr int64_t DOOR_LOCK_ID = 78000;
static constexpr uint32_t SHUTTER = 0xff2b3540, SLAT = 0xff161c23, LOCK_LAMP = 0xffe0303a;

Box door_lock_opening(const String &kind) const { return kind == "airlock" ? Box{16, 24, 36, 70} : Box{17, 24, 38, 68}; }
bool door_link_open(Room &room, const String &requirement) {
	const Custodian &b = room.boss;
	if (requirement == "boss_defeated") return b.stage == 6;
	auto mid = midbosses.find(&room);
	if (requirement == "mid_defeated") return mid != midbosses.end() && mid->second.won;
	if (requirement == "escape_allowed") {
		if (mid != midbosses.end()) return !mid->second.engaged || mid->second.won;
		return !b.active || b.stage == 6;
	}
	return true;
}
void door_locks_seed(Room &room) {
	if (!scene_textured) return;
	Dictionary links = room.recipe["links"]; Array objects = Dictionary(room.recipe["world"])["objects"];
	String role = room.recipe["role"]; String kind = (role == "entry" || role == "cargo" || role == "hull") ? "airlock" : "bulkhead";
	std::vector<DoorLock> locks; int64_t id = DOOR_LOCK_ID;
	for (int door : {2, 3}) {
		String key = String::num_int64(door);
		if (!links.has(key) || !Dictionary(links[key]).has("requires") || !room.live.count(door)) continue;
		const Dictionary &d0 = room.live[door];
		DoorLock lock; lock.door = door; lock.mirrored = door != 2;
		lock.frame = {double(d0.get("xmp", 0)) / MP, double(d0.get("ymp", 0)) / MP, double(d0.get("wmp", 0)) / MP, double(d0.get("hmp", 0)) / MP};
		Box o = door_lock_opening(kind); if (lock.mirrored) o.x = lock.frame.w - o.x - o.w;
		lock.opening = {lock.frame.x + o.x, lock.frame.y + o.y, o.w, o.h};
		Array events;
		bool art = derelict_art_ready("door-shutter-closed-v3");
		if (art) {
			Dictionary p = shape(lock.frame, SHUTTER);
			p.merge(d({{"vid", "barsteak.derelict:door-shutter-closed-v3:120:200:" + String(lock.mirrored ? "1" : "0")}, {"draw", false}, {"z", 31}}), true);
			lock.art = id; add_live(room, events, id, p, true); id += 2;
			if (derelict_art_ready("door-lamp-locked-v3")) {
				Dictionary l = shape(lock.frame, LOCK_LAMP);
				l.merge(d({{"vid", "barsteak.derelict:door-lamp-locked-v3:120:200:" + String(lock.mirrored ? "1" : "0")}, {"draw", false}, {"z", 32}}), true);
				lock.lamp = id; add_live(room, events, id, l, true); id += 2;
			}
			if (derelict_art_ready("sheet-doorlock-close-8-v3")) {
				Box centre{lock.frame.x + lock.frame.w / 2 - 16, lock.frame.y + lock.frame.h / 2 - 16, 32, 32};
				Dictionary s = shape(centre, SHUTTER);
				s.merge(d({{"vid", image_vid("sheet-doorlock-close-8-v3", 120, 200, 0, lock.mirrored)}, {"draw", false}, {"z", 31}}), true);
				lock.anim = id; add_live(room, events, id, s, true); id += 2;
			}
		} else {
			// placeholder: shutter, three slats, the lamps
			std::vector<std::pair<Box, uint32_t>> rects = {{lock.opening, SHUTTER}};
			for (int k = 1; k <= 3; ++k) rects.push_back({{lock.opening.x, lock.opening.y + lock.opening.h * k / 4. - 1, lock.opening.w, 2}, SLAT});
			double jamb = lock.mirrored ? lock.frame.x + lock.frame.w - 9 : lock.frame.x + 3;
			rects.push_back({{jamb, lock.opening.y, 6, lock.opening.h}, LOCK_LAMP});
			rects.push_back({{lock.opening.x, lock.frame.y + 10, lock.opening.w, 4}, LOCK_LAMP});
			for (auto &r : rects) {
				Array rows; rect(rows, id, r.first, r.second, d({{"draw", false}, {"z", 31}, {"boundsworld", false}}));
				for (int n = 0; n < rows.size(); ++n) { Array row = rows[n]; add_live(room, events, row[0], row[1], true); }
				lock.parts.push_back(id); id += 2;
			}
		}
		// arrive to the right look: the exit is shut before the first step
		Dictionary link = links[key];
		door_lock_show(room, events, lock, !door_link_open(room, String(link.get("requires", ""))));
		locks.push_back(lock);
	}
	door_locks[&room] = locks;
	Dictionary meta = room.recipe["metadata"]; meta["door_locks"] = int64_t(locks.size());
}
void door_lock_show(Room &room, Array &events, DoorLock &lock, bool visible) {
	for (int64_t part : lock.parts) show(room, events, part, visible);
	if (lock.art) props(room, events, lock.art, d({{"draw", visible && !lock.anim}}));
	if (lock.lamp) props(room, events, lock.lamp, d({{"draw", visible}}));
	if (lock.anim) { props(room, events, lock.anim, d({{"draw", visible}})); lock.closing = visible ? 0 : -1; lock.frame_shown = -1; }
	lock.shown = visible;
}
void door_locks_step(Room &room, Array &events, double dt) {
	auto found = door_locks.find(&room);
	if (found == door_locks.end()) return;
	Dictionary links = room.recipe["links"];
	for (DoorLock &lock : found->second) {
		Dictionary link = links[String::num_int64(lock.door)];
		bool locked = !door_link_open(room, String(link.get("requires", "")));
		if (locked != lock.shown) door_lock_show(room, events, lock, locked);
		if (lock.anim && lock.closing >= 0) {
			lock.closing += dt; int frame = std::min(7, int(lock.closing / .528 * 8));
			if (frame != lock.frame_shown) { props(room, events, lock.anim, d({{"vid", image_vid("sheet-doorlock-close-8-v3", 120, 200, frame, lock.mirrored)}})); lock.frame_shown = frame; }
			if (lock.closing >= .528) { lock.closing = -1; props(room, events, lock.anim, d({{"draw", false}})); if (lock.art) props(room, events, lock.art, d({{"draw", true}})); }
		}
	}
}
// Status for tests: each locked-door overlay and whether it is drawn.
void door_locks_reply(Room &room, Dictionary &out) {
	auto found = door_locks.find(&room);
	if (found == door_locks.end()) return;
	Array rows;
	for (const DoorLock &lock : found->second) rows.push_back(d({{"door", lock.door}, {"closed", lock.shown}, {"opening", values(lock.opening)}, {"frame", values(lock.frame)}}));
	Dictionary status = out["status"]; status["door_locks"] = rows;
}
