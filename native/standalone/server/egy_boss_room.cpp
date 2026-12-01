// The Graveyard runs' boss arena on the standalone server (see
// egy_boss_room.hpp).

#include "egy_boss_room.hpp"
#include "room_books.hpp"

#include <capture_rows.h>
#include <fullrun_step60.h>
#include <egy_mobs.h>
#include <ma_egy_fight.h>
#include <ma_egy_ship.h>
#include <run_rows.h>
#include <shot_rows.h>

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <bs_compat/engine.hpp>

#include <cmath>
#include <random>

using namespace godot;

namespace standalone {

namespace {

const int64_t HURTBOX_BASE = 3500000;
const int64_t SPAWN_ID = 1999999;
const int64_t BEACON_ID = 1999997;
const double HURT_BOX_REACH = 480.0;
const int64_t FLASH_IID = 0x40000000;

inline int64_t I(const Variant &v) { return int64_t(double(v)); }
inline double F(const Variant &v) { return double(v); }
// retail_geometry.gd capture's box of a body's RectangleShape2D placed at its
// size / 2: shape.global_transform * shape.get_rect(), as Godot sums it in
// float (the shape's origin, the body's plus half the size, then back by
// half: Transform2D::xform(Rect2), expand_to), not the body's corner itself
inline Rect2 shape_box(const Rect2 &body) {
	const Vector2 half = body.size * real_t(0.5);
	const Vector2 origin = body.position + half;
	const Vector2 pos(-half.x + origin.x, -half.y + origin.y);
	Rect2 r(pos, Vector2());
	r.expand_to(pos + Vector2(body.size.x, 0));
	r.expand_to(pos + Vector2(0, body.size.y));
	r.expand_to(pos + Vector2(body.size.x, 0) + Vector2(0, body.size.y));
	return r;
}

// a rect as the export's JSON keeps one: [x, y, w, h]
inline Rect2 rect_of(const Variant &v) {
	if (v.get_type() != Variant::ARRAY) return Rect2();
	const Array a = v;
	if (a.size() != 4) return Rect2();
	return Rect2(real_t(double(a[0])), real_t(double(a[1])), real_t(double(a[2])), real_t(double(a[3])));
}
inline Dictionary D(const Variant &v) { return v.get_type() == Variant::DICTIONARY ? Dictionary(v) : Dictionary(); }
inline Array A(const Variant &v) { return v.get_type() == Variant::ARRAY ? Array(v) : Array(); }

Dictionary obj(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (const auto &p : kv) d[p.first] = p.second;
	return d;
}

Dictionary sub_of(Dictionary record, const char *name) {
	if (!record.has(name)) record[name] = Dictionary();
	return record[name];
}

// Transform2D.xform(Rect2) for a translation (lane W's xform_rect)
Rect2 xform_rect(const Vector2 &origin, const Rect2 &r) {
	const Vector2 pos = r.position + origin;
	Rect2 out(pos, Vector2());
	const Vector2 x(r.size.x, 0.0f), y(0.0f, r.size.y);
	out.expand_to(pos + x);
	out.expand_to(pos + y);
	out.expand_to(pos + x + y);
	return out;
}

// server_glue_rows.cpp unechoed / receiver_max_hp (as lane W's egy_unechoed, egy_max_hp)
int64_t unechoed(Dictionary record, const Variant &oid, int64_t hp) {
	Dictionary own = sub_of(record, "own_credit");
	int64_t value = hp;
	if (own.has(oid)) {
		const Array entry = own[oid];
		if (hp != int64_t(entry[1])) {
			own.erase(oid);
			if (hp > int64_t(entry[1])) sub_of(record, "rearm")[oid] = true;
		} else {
			value = hp + int64_t(entry[0]);
		}
	}
	Dictionary r = sub_of(record, "rearm");
	if (r.has(oid)) {
		r.erase(oid);
		const Dictionary objects = sub_of(record, "objects");
		const Dictionary last = objects.get(oid, Dictionary());
		if (value == int64_t(last.get("hitpoints", value - 1))) value += 1;
	}
	return value;
}

int64_t max_hp(Dictionary record, const Variant &oid, int64_t hp) {
	Dictionary revisions = sub_of(record, "receiver_revisions");
	Dictionary entry = revisions.get(oid, Dictionary());
	if (!revisions.has(oid)) {
		entry["max"] = hp;
		entry["last"] = hp;
		entry["revision"] = int64_t(0);
	}
	if (hp > int64_t(entry["last"])) {
		entry["revision"] = int64_t(entry["revision"]) + 1;
		entry["max"] = hp;
	}
	entry["max"] = MAX(int64_t(entry["max"]), hp);
	entry["last"] = hp;
	revisions[oid] = entry;
	return int64_t(entry["max"]) + int64_t(entry["revision"]);
}

// HitFlash.level of a part hit `since_ms` ago (-1: none)
double flash_level(double since_ms, double duration) {
	if (since_ms < 0.0 || since_ms >= duration) return 0.0;
	return (duration - since_ms) / duration;
}

// the exported data
struct ArenaData {
	bool loaded = false;
	Dictionary variants;
	Dictionary sprite_ctx;
	Dictionary portal; // the victory portal (egy_arena_export: as placed)
	std::map<String, egymob::Clip> clips;
};
ArenaData &data() {
	static ArenaData d;
	return d;
}

egymob::Clip clip_of(const String &name, const Array &states) {
	egymob::Clip c;
	c.name = name;
	for (int64_t i = 0; i < states.size(); ++i) {
		const Dictionary s = states[i];
		egymob::State st;
		st.index = I(s.get("index", i));
		st.flags = I(s.get("flags", -1));
		st.prev_pose = I(s.get("prev_pose", -1));
		st.param = I(s.get("param", -1));
		st.duration_ms = I(s.get("duration_ms", 0));
		st.name = String(s.get("name", ""));
		const Array frames = A(s.get("frames", Array()));
		for (int64_t f = 0; f < frames.size(); ++f) st.frames.push_back(I(frames[f]));
		c.states.push_back(st);
	}
	return c;
}

const egymob::Clip *find_clip(const String &name) {
	auto it = data().clips.find(name);
	return it == data().clips.end() ? nullptr : &it->second;
}

String run_of(const String &map_id) { return map_id.get_slice("@", 0); }

// room.gd is_egy_map / is_normal_egy_map: hulk_normal, r4's normal Graveyard
// boss room on its own (an admin's /map hulk_normal; its portal opens gy_run),
// is the normal run's arena with no run around it. ensure_room builds it as
// the run's boss room (EgyDecor normal, the bodies, EgyFight.normal) without
// FullRunReturn, which the export's gy_run variant has no rows of either
// (INFERRED from egy_arena_export.gd: the variant's rows are the scene, the
// decor's six sprites, 8 walls and the beacon; legacy arenas lane, 2026-11-28).
const char *const LEGACY_NORMAL = "hulk_normal";
String variant_of(const String &map) { return map == LEGACY_NORMAL ? String("gy_run") : map; }

} // namespace

int64_t EgyBossRoom::fight_seed = -1;

bool EgyBossRoom::load_data(const String &dir, std::string *r_error) {
	ArenaData &d = data();
	if (d.loaded) return true;
	if (!egymob::loaded()) {
		String err;
		if (!egymob::load_file(dir + "/egy_tables.json", &err)) {
			*r_error = "egy_tables.json: " + std::string(err.utf8().get_data());
			return false;
		}
	}
	const String text = FileAccess::get_file_as_string(dir + "/egy_arena.json");
	const Variant parsed = JSON::parse_string(text);
	if (parsed.get_type() != Variant::DICTIONARY) {
		*r_error = "Could not read egy_arena.json";
		return false;
	}
	const Dictionary doc = parsed;
	d.variants = D(doc.get("variants", Dictionary()));
	d.sprite_ctx = D(doc.get("sprite_ctx", Dictionary()));
	d.portal = D(doc.get("victory_portal", Dictionary()));
	const Dictionary clips = D(doc.get("clips", Dictionary()));
	const Array names = clips.keys();
	for (int64_t i = 0; i < names.size(); ++i) d.clips[String(names[i])] = clip_of(names[i], A(clips[names[i]]));
	d.loaded = !d.variants.is_empty();
	if (!d.loaded) *r_error = "egy_arena.json has no rooms";
	return d.loaded;
}

bool EgyBossRoom::data_loaded() { return data().loaded; }

bool EgyBossRoom::hosts(const String &map_id, const String &role) {
	if (!data().loaded) return false;
	// hulk_normal is a mission room (its role "entry"; Godot's /map takes "boss" too)
	if (run_of(map_id) == LEGACY_NORMAL) return (role == "entry" || role == "boss") && data().variants.has(variant_of(LEGACY_NORMAL));
	return role == "boss" && data().variants.has(run_of(map_id));
}

EgyBossRoom::EgyBossRoom() {}
EgyBossRoom::~EgyBossRoom() {}
::egymob::Room *EgyBossRoom::egy_room() const { return fight.get(); }

String EgyBossRoom::phase() const {
	if (!fight) return "waiting";
	switch (fight->stage) {
		case maegy::BossFight::OPENING: return "opening";
		case maegy::BossFight::ENTRY: return "entry";
		case maegy::BossFight::FIGHT: return "fighting";
		case maegy::BossFight::CRASH: return "crash";
		default: return "done";
	}
}

bool EgyBossRoom::open(const String &map_id, int64_t seed, const String &role, std::string *r_error, bool rapid, const Dictionary &turrets) {
	map = run_of(map_id);
	room_role = role;
	if (!hosts(map, role)) {
		*r_error = "not a Graveyard boss arena";
		has_failed = true;
		failure = *r_error;
		return false;
	}
	const Dictionary v = data().variants[variant_of(map)];
	normal = bool(v.get("normal", false));
	// ensure_room's record (the walk's ids, receivers, geometry from 5000000)
	// (hulk_normal's room is the map itself: _travel's destination, no run address)
	const String key = map == LEGACY_NORMAL ? map : map + "@boss@default";
	retail_record = obj({ { "key", key }, { "data", D(v.get("data", Dictionary())).duplicate(true) }, { "objects", Dictionary() }, { "targets", Dictionary() },
			{ "receivers", Dictionary() }, { "shake", int64_t(-1) }, { "tally", key } });
	room_recipe = obj({ { "source_seed", seed }, { "map", map }, { "role", role } });
	objects_store = obj({ { "objects", Dictionary() } });
	const Array e = A(v.get("entrance", Array()));
	arrival = e.size() >= 2 ? Vector2(real_t(F(e[0])), real_t(F(e[1]))) : Vector2();
	next_small = I(v.get("ids_next", int64_t(1)));
	fixed_ids = Dictionary();
	{
		const Array rows = A(v.get("rows", Array()));
		for (int64_t i = 0; i < rows.size(); ++i)
			if (I(Array(rows[i])[0]) >= 6000000) fixed_ids[I(Array(rows[i])[0])] = true;
	}
	geometry_next = I(v.get("geometry_next", int64_t(5000000)));
	// the decor's sprites keep their walk ids (the export's 1..6)
	const Array entries = A(v.get("entries", Array()));
	for (int64_t i = 0; i < entries.size(); ++i) {
		const Dictionary entry = D(Dictionary(entries[i]).get("entry", Dictionary()));
		small["decor" + std::to_string(i)] = I(entry.get("id", i + 1));
	}
	// room.gd _spawn_egy_fight: EgyFight (seeded by the tools)
	fight = std::make_unique<maegy::BossFight>();
	fight->add_statics();
	if (fight_seed >= 0) {
		fight->global.seed(uint64_t(fight_seed * 31 + 7));
	} else {
		std::random_device rd;
		fight->global.seed((uint64_t(rd()) << 32) ^ uint64_t(rd()));
	}
	fight->open(fight_seed, normal, rapid, turrets);
	if (!turrets.is_empty()) retail_record["rapid_turrets"] = turrets;
	return true;
}

Vector2 EgyBossRoom::spawn_feet(const String &) const { return arrival; }

Dictionary EgyBossRoom::player_row(int64_t objid, const String &name, const Dictionary &state) {
	// retail_player.gd update_native: its box from the client's report
	const Vector2 size = Vector2(real_t(F(state.get("wmp_", int64_t(7680)))), real_t(F(state.get("hmp_", int64_t(17920))))) / real_t(512.0);
	const Vector2 feet = Vector2(real_t(F(state.get("xmp_", int64_t(0)))), real_t(F(state.get("ymp_", int64_t(0))))) / real_t(512.0) +
			Vector2(size.x * real_t(0.5), size.y);
	const int64_t facing_in = I(state.get("facing_", int64_t(0)));
	return obj({ { "objid", objid }, { "worldid", int64_t(2) }, { "name", name },
			{ "xmp", int64_t(UtilityFunctions::roundi(double((feet.x - size.x * real_t(0.5)) * real_t(512.0)))) },
			{ "ymp", int64_t(UtilityFunctions::roundi(double((feet.y - size.y) * real_t(512.0)))) },
			{ "wmp", int64_t(UtilityFunctions::roundi(double(size.x * real_t(512.0)))) },
			{ "hmp", int64_t(UtilityFunctions::roundi(double(size.y * real_t(512.0)))) },
			{ "facing", int64_t(facing_in > 90 && facing_in < 270 ? 180 : 0) }, { "hp", I(state.get("hitpoints_", int64_t(150))) },
			{ "maxhp", I(state.get("maxhitpoints_", int64_t(150))) }, { "alive", true } });
}

// NetCapture.Ids.of
int64_t EgyBossRoom::of(const std::string &key) {
	auto it = small.find(key);
	int64_t id;
	if (it == small.end()) {
		id = next_small++;
		small[key] = id;
	} else {
		id = it->second;
	}
	seen.insert(key);
	return id;
}

void EgyBossRoom::end_pass() {
	for (auto it = small.begin(); it != small.end();) {
		if (!seen.count(it->first)) {
			retire(it->first, it->second);
			it = small.erase(it);
		} else ++it;
	}
	seen.clear();
}

// NetCapture.Ids hands a new id to a key it sees again, so what a retired
// id's books held is never read again. Kept, they grew with every mech,
// drone and shot of the room's life. (A node's own clock and turn are kept
// while the node lives: forget_gone_clocks.)
void EgyBossRoom::retire(const std::string &key, int64_t id) {
	hurtbox_vid.erase(id);
	const int64_t oid = HURTBOX_BASE + id, art = CaptureRows::ART_BASE + id;
	for (const char *name : { "receiver_revisions", "own_credit", "rearm" }) {
		if (!retail_record.has(name)) continue;
		Dictionary book = retail_record[name];
		if (book.has(oid)) book.erase(oid);
	}
	if (retail_record.has("sprite_flash")) {
		Dictionary flashes = retail_record["sprite_flash"];
		if (flashes.has(art)) flashes.erase(art);
	}
	if (retail_record.has("slow_deaths")) {
		Dictionary slow = retail_record["slow_deaths"];
		if (slow.has(id)) slow.erase(id);
	}
}

Dictionary EgyBossRoom::kept_row(int64_t oid, const Dictionary &source) {
	const Variant kept = kept_rows.get(oid, Variant());
	if (kept.get_type() == Variant::DICTIONARY) return kept;
	const Dictionary copy = source.duplicate(true);
	kept_rows[oid] = copy;
	return copy;
}

// a part's BpbSprite clock, kept in step with lane MA's Sprite (its clip, the
// state it last played, a restart)
EgyBossRoom::Clock &EgyBossRoom::part_clock(const std::string &key, const maegy::Sprite &s) {
	Clock &c = clocks[key];
	if (c.anim != s.animation_name) {
		// BpbSprite._resolve: the state of the same name and flags in the new clip
		c.anim = s.animation_name;
		c.clip = find_clip(s.animation_name);
		if (c.state >= 0) c.state = c.clip != nullptr ? c.clip->find_state(c.state_name, c.state_flags) : -1;
		if (c.clip == nullptr) c.state = -1;
	}
	c.loop = s.loop;
	if (c.plays != s.plays) {
		c.plays = s.plays;
		int target = int(s.state);
		if (s.param >= 0 && c.clip != nullptr) {
			target = -1;
			for (size_t i = 0; i < c.clip->states.size(); ++i)
				if (c.clip->states[i].param == s.param) {
					target = int(i);
					break;
				}
		}
		if (c.clip != nullptr && target >= 0 && target < int(c.clip->states.size()) && (target != c.state || s.restart || s.param >= 0)) {
			c.state = target;
			c.state_name = c.clip->states[target].name;
			c.state_flags = c.clip->states[target].flags;
			c.time_ms = 0.0;
		}
	}
	return c;
}

// every BpbSprite's clock (BpbSpriteClock: after the publication)
void EgyBossRoom::tick_clocks(double delta) {
	for (const egymob::Room::Actor &a : fight->actors) {
		if (a.mob != nullptr && !a.mob->freed) a.mob->art.process(delta);
		if (a.drone != nullptr && !a.drone->freed) a.drone->art.process(delta);
	}
	for (const auto &s : fight->shots) {
		if (!s->freed && s->has_art) s->art.process(delta);
		if (!s->freed) s->after_process();
	}
	for (auto &kv : clocks) {
		Clock &c = kv.second;
		if (c.clip == nullptr || c.state < 0 || c.state >= int(c.clip->states.size())) continue;
		const egymob::State &st = c.clip->states[c.state];
		if (c.playing && st.duration_ms > 0) {
			c.time_ms += delta * 1000.0;
			if (!c.loop && c.time_ms >= double(st.duration_ms)) c.time_ms = double(st.duration_ms);
		}
	}
}

// the wreck's art (EgyFight._on_crashed: hulk.dropshipruin, played once)
static maegy::Sprite ruin_sprite() {
	maegy::Sprite ruin;
	ruin.animation_name = "hulk.dropshipruin";
	ruin.plays = 1;
	ruin.restart = true;
	return ruin;
}

// the victory portal's art (room.gd _place_exit_portal_art: its clip from its
// state, restarted)
static maegy::Sprite portal_sprite() {
	const Dictionary art = D(data().portal.get("art", Dictionary()));
	maegy::Sprite s;
	s.animation_name = art.get("clip", "");
	s.state = I(art.get("state", int64_t(0)));
	s.loop = bool(art.get("loop", true));
	s.plays = 1;
	s.restart = true;
	return s;
}

// every part's clock follows its art as the fight leaves it, each frame (a
// BpbSprite's play_state_index resets its time when it is called, not when
// it is next published): the barrels', a bay spawn's cover and ghost, the
// Dropship's parts, the wreck's
void EgyBossRoom::sync_clocks() {
	if (!fight) return;
#ifdef MB_EGY_BARREL
	for (const auto &child : fight->layer) {
		if (child.kind != maegy::BossFight::BARREL) continue;
		const egybarrel::Barrel *bp = fight->barrel(child.id);
		if (bp == nullptr || bp->freed) continue;
		const egybarrel::Barrel &b = *bp;
		Clock &c = clocks["ba" + std::to_string(b.id)];
		if (c.anim != b.animation) {
			c.anim = b.animation;
			c.clip = find_clip(b.animation);
		}
		if (c.plays != b.art_restarts) {
			c.plays = b.art_restarts;
			c.state = int(b.art_state);
			c.time_ms = 0.0;
		}
		c.loop = true;
	}
#endif
	for (const maegy::BossFight::Ghost &g : fight->ghosts) {
		if (g.cover_alive) part_clock("c" + std::to_string(g.id), g.cover);
		part_clock("g" + std::to_string(g.id), g.ghost);
	}
	if (fight->ship_alive) {
		maegy::Ship &ship = fight->ship;
		part_clock("hull", ship.hull);
		for (size_t i = 0; i < ship.bays.size(); ++i) part_clock("bay" + std::to_string(i), ship.bays[i]);
		for (size_t i = 0; i < ship.ledges.size(); ++i) part_clock("ledge" + std::to_string(i), ship.ledges[i].art);
		for (size_t i = 0; i < ship.weakspots.size(); ++i) {
			part_clock("wsa" + std::to_string(i), ship.weakspots[i].art);
			part_clock("pna" + std::to_string(i), ship.panels[i].art);
		}
		for (const maegy::Turret &t : ship.turrets) part_clock("t" + std::to_string(t.id), t.art);
	}
	if (fight->ruin) part_clock("ruin", ruin_sprite());
	if (portal_open) part_clock("vpa", portal_sprite());
}

void EgyBossRoom::frame(const Array &players, double dt) {
	if (!fight) return;
	// the clocks' tick of the last process frame (BpbSpriteClock: after the
	// publication; the arrival's CreateWorld is followed by one too)
	tick_clocks(ticks ? tick_dt : dt);
	ticks = true;
	tick_dt = dt;
	// the hit receivers' clock is Godot's process frame (60 fps), not the
	// world tick: a hit is forgotten one 60 Hz frame after the publication
	// that showed it, so it bumps one flash, as at 60 Hz (at a 20 Hz tick one
	// frame a tick kept it for two publications: two flashes a hit)
	frames += fullrun::step60::count(dt);
	clock_ms += dt * 1000.0;
	last_players = players;
	// the room's players as EgyFight sees them (retail players)
	std::vector<egymob::PlayerView> views;
	for (int64_t i = 0; i < players.size(); ++i) {
		const Dictionary row = players[i];
		egymob::PlayerView v;
		v.id = I(row.get("objid", int64_t(0)));
		v.size = Vector2(real_t(F(row.get("wmp", 7680))), real_t(F(row.get("hmp", 17920)))) / real_t(512.0);
		if (row.has("feet")) v.feet = row["feet"];
		else v.feet = Vector2(real_t(F(row.get("xmp", 0))), real_t(F(row.get("ymp", 0)))) / real_t(512.0) + Vector2(v.size.x * real_t(0.5), v.size.y);
		v.targetable = bool(row.get("alive", true)) && I(row.get("hp", int64_t(1))) > 0 && bool(row.get("targetable", true));
		// MEASURED: a retail player never sets `flags`: always airborne
		v.airborne = bool(row.get("airborne", true));
		v.view_s = F(row.get("view_s", -1.0));
		views.push_back(v);
	}
	fight->step_fight(dt, views);
	fight->space.step(real_t(dt));
	for (const auto &m : fight->mob_store) m->body.synced();
	fight->end_frame_fight();
	drain();
}

// the fight's notes, sounds and drops for the hub
void EgyBossRoom::drain() {
	const Array made = fight->notes;
	fight->notes = Array();
	for (int64_t i = 0; i < made.size(); ++i) {
		const Dictionary n = made[i];
		if (String(n.get("kind", "")) != "defeated" || victory_noted) continue;
		victory_noted = true;
		// room.gd _on_egy_defeated: the way home opens where the fight says
		if (n.get("portal_feet", Variant()).get_type() == Variant::VECTOR2) {
			portal_open = true;
			portal_feet = n["portal_feet"];
		}
		Dictionary win = obj({ { "kind", "victory" } });
		if (n.has("portal_feet")) win["portal_feet"] = n["portal_feet"];
		if (n.has("chest_feet")) win["chest_feet"] = n["chest_feet"];
		notes.append(win);
	}
	const Array sounds = fight->take_sounds();
	for (int64_t i = 0; i < sounds.size(); ++i) {
		Array e;
		e.append("egy_sound");
		e.append_array(A(sounds[i]));
		effects.append(e);
	}
	for (int64_t i = 0; i < fight->drops.size(); ++i) {
		Dictionary note = Dictionary(fight->drops[i]).duplicate();
		note["kind"] = "egy_drop";
		notes.append(note);
	}
	fight->drops.clear();
	fight->feedback.clear();
	sync_clocks();
}

Dictionary EgyBossRoom::create_world(int64_t world_id, const Vector2 &spawn, bool quick, int64_t, int64_t now_ms) {
	retail_record.erase("own_credit");
	Dictionary objects = objects_rows(now_ms < 0 ? clock() : now_ms, true);
	retail_record["objects"] = objects;
	objects[SPAWN_ID] = obj({ { "xmp", int64_t(UtilityFunctions::roundi(double(spawn.x) * 512)) }, { "ymp", int64_t(UtilityFunctions::roundi(double(spawn.y) * 512)) },
			{ "wmp", int64_t(0) }, { "hmp", int64_t(0) }, { "draw", false }, { "spawn", true }, { "invulnerable", true }, { "removetype", int64_t(0) } });
	retail_record["spawn"] = Dictionary(objects[SPAWN_ID]).duplicate(true);
	Array rows;
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) rows.append(obj({ { "objid", I(ids[i]) }, { "props", objects[ids[i]] } }));
	const Dictionary room_data = retail_record["data"];
	const Dictionary v = data().variants[variant_of(map)];
	Dictionary props = obj({ { "zoneid", int64_t(1) }, { "gameid", int64_t(1) }, { "zone", retail_record["key"] }, { "floor", int64_t(0) }, { "gdv", int64_t(0) },
			{ "seed", I(room_recipe.get("source_seed", int64_t(0))) }, { "safe", false } });
	props.merge(D(room_data.get("props", Dictionary())), true);
	const Dictionary decoration = D(room_data.get("decoration", Dictionary()));
	if (decoration.has("name")) props["decoration"] = decoration;
	else props.erase("decoration");
	props["invultime"] = quick ? int64_t(0) : I(v.get("invultime", int64_t(5000)));
	arriving = true;
	return obj({ { "worldid", world_id }, { "worldprops", props }, { "spawnobj", obj({ { "worldid", int64_t(1) }, { "objid", SPAWN_ID } }) },
			{ "worldstate", obj({ { "serverworld", obj({ { "ownerid", int64_t(1) }, { "obj", rows } }) }, { "clientworld", Array() } }) } });
}

Dictionary EgyBossRoom::publish(int64_t, int64_t now_ms) {
	Dictionary objects = objects_rows(now_ms < 0 ? clock() : now_ms, false);
	retail_record["objects"] = objects;
	return objects;
}

// retail_game.gd _objects for this room, then _cap_hp_objects (nothing to cap)
Dictionary EgyBossRoom::objects_rows(int64_t now_ms, bool with_fixed) {
	Dictionary out;
	if (!fight) return out;
	pub_seq += 1;
	retail_record["pub_seq"] = pub_seq;
	const Dictionary v = data().variants[variant_of(map)];
	const Array rows = A(v.get("rows", Array()));
	// the scene's rows (record.scene: the CreateWorld's only), the spawn
	for (int64_t i = 0; with_fixed && i < rows.size(); ++i) {
		const Array r = rows[i];
		if (I(r[0]) >= 6000000) out[I(r[0])] = kept_row(I(r[0]), r[1]);
	}
	if (retail_record.has("spawn")) {
		const Dictionary spawn = retail_record["spawn"];
		if (!UtilityFunctions::is_same(spawn, spawn_source)) {
			spawn_source = spawn;
			spawn_copy = spawn.duplicate(true);
		}
		out[SPAWN_ID] = spawn_copy;
	}
	RunRows::keep_target_boxes(retail_record, now_ms, 2000); // retail_game.gd PRESS_HISTORY_MS
	retail_record["targets"] = Dictionary();
	retail_record["targets_at"] = now_ms;
	retail_record["walkins"] = Dictionary();
	retail_record["receivers"] = Dictionary();
	retail_record["bodies"] = Dictionary();
	objects_store["objects"] = Dictionary();
	views = Dictionary();
	interact_keys = Dictionary();
	// record.hurt_feet: the room's players' feet (the arrival's before any)
	Array feet;
	for (int64_t i = 0; i < last_players.size(); ++i) {
		const Dictionary row = last_players[i];
		if (row.has("feet")) {
			feet.append(row["feet"]);
		} else {
			const Vector2 size = Vector2(real_t(F(row.get("wmp", 7680))), real_t(F(row.get("hmp", 17920)))) / real_t(512.0);
			feet.append(Vector2(real_t(F(row.get("xmp", 0))), real_t(F(row.get("ymp", 0)))) / real_t(512.0) + Vector2(size.x * real_t(0.5), size.y));
		}
	}
	if (arriving && feet.is_empty()) feet.append(arrival);
	arriving = false;
	retail_record["hurt_feet"] = feet;
	walk(out);
	// the gate beacon (_gate_beacon: its hit points the publication's count)
	for (int64_t i = 0; i < rows.size(); ++i) {
		const Array r = rows[i];
		if (I(r[0]) != BEACON_ID) continue;
		Dictionary beacon = Dictionary(r[1]).duplicate(true);
		beacon["hitpoints"] = pub_seq;
		out[BEACON_ID] = beacon;
	}
	// the hit receivers older than the last frame forgotten
	Dictionary hits = sub_of(retail_record, "hit_receivers");
	const Array hit_keys = hits.keys();
	for (int64_t i = 0; i < hit_keys.size(); ++i)
		if (I(hits[hit_keys[i]]) < frames - 1) hits.erase(hit_keys[i]);
	if (room_books_every() > 0 && pub_seq % room_books_every() == 0)
		UtilityFunctions::print(String::utf8(("ROOM_BOOKS egy_boss " + std::string(String(retail_record.get("key", "")).utf8().get_data()) + " pub=" + std::to_string(pub_seq) +
				" out=" + std::to_string(out.size()) + " clocks=" + std::to_string(clocks.size()) + " hurtbox_vid=" + std::to_string(hurtbox_vid.size()) +
				" small=" + std::to_string(small.size()) + " next_small=" + std::to_string(next_small) + " geometry=" + std::to_string(geometry_ids.size()) +
				" layer=" + std::to_string(fight->layer.size()) + " ghosts=" + std::to_string(fight->ghosts.size()) + " shots=" + std::to_string(fight->shots.size()) +
				" actors=" + std::to_string(fight->actors.size()) + " mob_store=" + std::to_string(fight->mob_store.size()) + " history=" + std::to_string(fight->history.size()) +
				" store=" + std::to_string(Dictionary(objects_store.get("objects", Dictionary())).size()) + " |" + record_sizes(retail_record)).c_str()));
	return out;
}

void EgyBossRoom::sprite_row(Dictionary &out, const std::string &key, const String &anim, const Clock *clock, const egymob::Art *art, const Vector2 &at,
		int64_t z, double rotation, double facing, bool attack, int64_t receiver_small, double level, const String &set) {
	const egymob::State *st = nullptr;
	double time = 0.0;
	bool loop = true, playing = true;
	int state_index = -1;
	if (art != nullptr) {
		st = art->current_state();
		time = art->time_ms;
		loop = art->loop;
		playing = art->playing;
		state_index = art->state;
	} else if (clock != nullptr && clock->clip != nullptr && clock->state >= 0 && clock->state < int(clock->clip->states.size())) {
		st = &clock->clip->states[clock->state];
		time = clock->time_ms;
		loop = clock->loop;
		playing = clock->playing;
		state_index = clock->state;
	}
	if (st == nullptr || st->frames.empty()) return;
	const int64_t id = of(key);
	Dictionary entry;
	entry["id"] = id;
	entry["at"] = at;
	entry["anim"] = anim;
	entry["set"] = set;
	entry["duration"] = st->duration_ms;
	entry["position"] = time;
	entry["loop"] = loop;
	entry["playing"] = playing;
	entry["state"] = int64_t(state_index);
	entry["z"] = z;
	const real_t c = std::cos(real_t(rotation)), s = std::sin(real_t(rotation));
	entry["x_axis"] = rotation != 0.0 ? Vector2(c, s) : Vector2(1, 0);
	entry["y_axis"] = rotation != 0.0 ? Vector2(-s, c) : Vector2(0, 1);
	entry["facing"] = facing;
	auto turns = clocks.find("turns:" + key);
	entry["turns"] = turns != clocks.end() && turns->second.turns;
	entry["hat"] = false;
	entry["variants"] = Array();
	if (receiver_small > 0) {
		Dictionary drawn;
		drawn["iid"] = int64_t(0);
		drawn["link"] = receiver_small;
		drawn["level"] = level;
		auto vid = hurtbox_vid.find(receiver_small);
		if (vid != hurtbox_vid.end()) drawn["vid"] = vid->second;
		entry["receiver"] = drawn;
	}
	Dictionary ctx = data().sprite_ctx.duplicate();
	ctx["attack"] = attack;
	const Variant made = CaptureRows::sprite_row(entry, ctx, retail_record, out);
	if (made.get_type() != Variant::ARRAY) return;
	const Array m = made;
	if (bool(m[2])) clocks["turns:" + key].turns = true;
	if (receiver_small > 0 && m[3].get_type() != Variant::NIL) hurtbox_vid[receiver_small] = m[3];
}

void EgyBossRoom::receiver_row(Dictionary &out, const std::string &key, int64_t small_id, int64_t hp, const Rect2 &box, bool mortal, int64_t armor,
		const String &prefix, int64_t death_delay, bool invulnerable) {
	if (hp < 0 || hp == 0 || !box.has_area()) return;
	const int64_t oid = HURTBOX_BASE + small_id;
	Dictionary row;
	row["xmp"] = int64_t(UtilityFunctions::roundi(double(box.position.x) * 512));
	row["ymp"] = int64_t(UtilityFunctions::roundi(double(box.position.y) * 512));
	row["wmp"] = int64_t(UtilityFunctions::roundi(double(box.size.x) * 512));
	row["hmp"] = int64_t(UtilityFunctions::roundi(double(box.size.y) * 512));
	row["draw"] = false;
	row["ownertype"] = int64_t(2);
	const int64_t maximum = max_hp(retail_record, oid, hp);
	if (retail_record.has("own_credit") && !sub_of(retail_record, "objects").has(oid)) sub_of(retail_record, "own_credit").erase(oid);
	Dictionary slow = sub_of(retail_record, "slow_deaths");
	if (!mortal && small_id <= 0xffff && death_delay > 0 && !slow.has(small_id)) slow[small_id] = death_delay;
	const int64_t value = unechoed(retail_record, oid, hp);
	row["hitpoints"] = MIN(value, maximum);
	row["maxhitpoints"] = maximum;
	row["removetype"] = int64_t(mortal);
	row["boundsworld"] = false;
	row["invulnerable"] = invulnerable;
	out[oid] = row;
	auto vid = hurtbox_vid.find(small_id);
	if (vid != hurtbox_vid.end()) row["vid"] = vid->second;
	if (armor > 0) row["armor"] = armor;
	if (!prefix.is_empty()) row["soundprefix"] = prefix;
	// the play loop's view of this receiver (as lane W's Graveyard rooms')
	Dictionary view;
	view["kind"] = "godot";
	view["key"] = String(key.c_str());
	view["props"] = obj({ { "hitpoints", hp }, { "removetype", int64_t(mortal) } });
	view["meta"] = Dictionary();
	view["alive"] = true;
	view["host"] = true;
	sub_of(retail_record, "receivers")[oid] = view;
	views[oid] = view;
}

// retail_geometry.gd capture: a body's collision shape on layers 1, 2 or 32
void EgyBossRoom::geometry_row(Dictionary &out, const std::string &key, const Rect2 &box, bool one_way, bool terrain) {
	std::vector<int64_t> &ids = geometry_ids[key];
	if (ids.empty()) ids.push_back(geometry_next++);
	if (!box.has_area()) return;
	out[ids[0]] = obj({ { "xmp", int64_t(UtilityFunctions::roundi(double(box.position.x) * 512)) },
			{ "ymp", int64_t(UtilityFunctions::roundi(double(box.position.y) * 512)) }, { "wmp", int64_t(UtilityFunctions::roundi(double(box.size.x) * 512)) },
			{ "hmp", int64_t(UtilityFunctions::roundi(double(box.size.y) * 512)) }, { "shapetype", int64_t(0) }, { "blocktype", int64_t(one_way ? 2 : 1) },
			{ "terraintype", int64_t(terrain ? (one_way ? 2 : 1) : 0) }, { "draw", terrain }, { "decorate", false }, { "boundsworld", terrain } });
	if (terrain) sub_of(objects_store, "objects")[ids[0]] = out[ids[0]];
}

// CaptureRows.interact_row (retail_game.gd _interact_rule)
void EgyBossRoom::interact_row(Dictionary &out, const std::string &key, const Vector2 &at, const Rect2 &hover, const Dictionary &description,
		const String &prompt, const String &name) {
	const int64_t id = of(key);
	Dictionary entry = obj({ { "id", id }, { "at", at }, { "hover", hover },
			{ "prompt", !prompt.is_empty() ? prompt : key.rfind("pn", 0) == 0 ? String("Open Door") : String() }, { "description", description },
			{ "name", !name.is_empty() ? name : String(key.c_str()) }, { "kind", "node" } });
	// room.gd EXIT_PORTALS (the victory portal's a way home)
	static const Array exits = Array::make("HiveExitPortal", "EgyVictoryPortal", "SCExitPortal", "WorldExitPortal");
	const Dictionary ctx = obj({ { "exit_portals", exits }, { "walk_ins", Array() }, { "bay_reaction", false } });
	const Variant made = CaptureRows::interact_row(entry, ctx);
	if (made.get_type() != Variant::ARRAY) return;
	const Array m = made;
	const int64_t oid = I(m[0]);
	Dictionary target = m[2];
	target["kind"] = "world_object";
	if (m.size() > 4 && m[4].get_type() != Variant::NIL) out[oid - 2000000 + 3000000] = m[4];
	out[oid] = m[1];
	if (m.size() > 3 && bool(m[3])) sub_of(retail_record, "walkins")[oid] = target;
	else sub_of(retail_record, "targets")[oid] = target;
	interact_keys[oid] = String(key.c_str());
}

// _capture_children over the room: the decor, the arena's bodies, then the
// EgyFight (its _mobs, _projectiles, Dropship, the wreck)
void EgyBossRoom::walk(Dictionary &out) {
	sync_clocks();
	const Dictionary v = data().variants[variant_of(map)];
	const maegy::Arena &ar = maegy::Arena::get();
	// EgyDecor: the gate, the right wall's pieces, the door's (DoorUpper,
	// DoorLower: set_door), each sprite's clock from the room's start
	const Array entries = A(v.get("entries", Array()));
	const Vector2 tops = fight->door_tops();
	for (int64_t i = 0; i < entries.size(); ++i) {
		const Dictionary e = D(Dictionary(entries[i]).get("entry", Dictionary()));
		const std::string key = "decor" + std::to_string(i);
		Clock &c = clocks[key];
		if (c.clip == nullptr) {
			c.anim = String(e.get("anim", ""));
			c.clip = find_clip(c.anim);
			c.state = int(I(e.get("state", 0)));
			c.loop = bool(e.get("loop", false));
			c.playing = bool(e.get("playing", true));
			c.plays = 0;
		}
		Dictionary entry = e.duplicate(true);
		entry["id"] = of(key);
		const Array at = A(e.get("at", Array()));
		Vector2 p(real_t(F(at[0])), real_t(F(at[1])));
		if (i == 4) p.y = real_t(double(tops.x) + 224.0); // DoorUpper
		if (i == 5) p.y = real_t(double(tops.y) + 224.0); // DoorLower
		entry["at"] = p;
		entry["position"] = c.time_ms;
		const Array xa = A(e.get("x_axis", Array())), ya = A(e.get("y_axis", Array()));
		entry["x_axis"] = Vector2(real_t(F(xa[0])), real_t(F(xa[1])));
		entry["y_axis"] = Vector2(real_t(F(ya[0])), real_t(F(ya[1])));
		CaptureRows::sprite_row(entry, data().sprite_ctx, retail_record, out);
	}
	// the arena's bodies (room.gd _add_rect_body): their geometry rows
	const Array rows = A(v.get("rows", Array()));
	for (int64_t i = 0; i < rows.size(); ++i) {
		const Array r = rows[i];
		const int64_t oid = I(r[0]);
		if (oid >= 5000000 && oid < 6000000) {
			const Dictionary props = r[1];
			out[oid] = kept_row(oid, props);
			if (I(props.get("terraintype", int64_t(0))) > 0) sub_of(objects_store, "objects")[oid] = props;
		}
	}
	const Array feet = A(retail_record.get("hurt_feet", Array()));
	Dictionary bodies = sub_of(retail_record, "bodies");
	// EgyFight._mobs' children
	for (const maegy::BossFight::Child &child : fight->layer) {
		if (child.kind == maegy::BossFight::MOB) {
			const egymob::Mob *mp = fight->mob(child.id);
			if (mp == nullptr || mp->freed) continue;
			const egymob::Mob &m = *mp;
			const std::string key = "m" + std::to_string(m.id);
			const int64_t s = of(key);
			bodies[s] = String(key.c_str());
			if (m.hurtbox && m.hurtbox_on && m.is_alive()) {
				const Vector2 size = m._size;
				const Rect2 box = xform_rect(m.body.position + Vector2(0.0f, real_t(-double(size.y) * 0.5)), Rect2(-size * real_t(0.5), size));
				const String prefix = m.sound_prefix();
				receiver_row(out, key, s, m.hitpoints, box, m.dies_at_zero_hp(), m.readout_armor(), prefix.is_empty() ? String() : String("hulk.") + prefix,
						m.native_death_delay_ms(), false);
			}
			Array hits;
			for (const auto &h : m.net_hurt_boxes()) {
				Array hit;
				hit.append(h.box);
				hit.append(h.damage);
				hits.append(hit);
			}
			const Variant touches = ShotRows::touch_boxes(hits, feet, HURT_BOX_REACH);
			if (touches.get_type() == Variant::ARRAY && !Array(touches).is_empty()) ShotRows::box_rows(s, touches, out);
			sprite_row(out, "a" + std::to_string(m.id), m.art.animation_name, nullptr, &m.art, m.body.position, m.berserker ? -5 : 0, 0.0, m.art.facing,
					false, s, m.flash);
		} else if (child.kind == maegy::BossFight::DRONE) {
			const egymob::Drone *dp = fight->drone(child.id);
			if (dp == nullptr || dp->freed) continue;
			const egymob::Drone &d = *dp;
			const std::string key = "d" + std::to_string(d.id);
			const int64_t s = of(key);
			bodies[s] = String(key.c_str());
			const Vector2 size = egymob::Drone::size();
			if (d.hurtbox && d.is_alive())
				receiver_row(out, key, s, d.hitpoints, xform_rect(d.position + size * real_t(0.5), Rect2(-size * real_t(0.5), size)), true, 50, String(), 0,
						false);
			sprite_row(out, "da" + std::to_string(d.id), d.art.animation_name, nullptr, &d.art, d.position + Vector2(size.x * real_t(0.5), size.y), 0, 0.0,
					d.art.facing, false, s, d.flash);
		} else if (child.kind == maegy::BossFight::BARREL) {
#ifdef MB_EGY_BARREL
			const egybarrel::Barrel *bp = fight->barrel(child.id);
			if (bp == nullptr || bp->freed) continue;
			const egybarrel::Barrel &b = *bp;
			const std::string key = "b" + std::to_string(b.id);
			const int64_t s = of(key);
			bodies[s] = String(key.c_str());
			// ServerGlue.capture_receiver: its hurtbox's shape (layer 5), its
			// hit points; mortal while it stands
			receiver_row(out, key, s, b.hitpoints, Rect2(b.position, Vector2(egybarrel::Barrel::W, egybarrel::Barrel::H)), b.dies_at_zero_hp(), 0, String(),
					0, false);
			// its body's shape: a one-way ledge while it stands (layer 2)
			if (!b.rolling) geometry_row(out, "bshape" + std::to_string(b.id), shape_box(b.rect()), true, true);
			Clock &c = clocks["ba" + std::to_string(b.id)];
			sprite_row(out, "ba" + std::to_string(b.id), b.animation, &c, nullptr, b.position + b.art_position(), 0, 0.0, b.art_facing, false, s, 0.0);
			if (b.usable())
				interact_row(out, "bu" + std::to_string(b.id), b.position, Rect2(Vector2(), Vector2(egybarrel::Barrel::W, egybarrel::Barrel::H)), Dictionary());
#endif
		} else if (child.kind == maegy::BossFight::COVER || child.kind == maegy::BossFight::GHOST) {
			for (const maegy::BossFight::Ghost &g : fight->ghosts) {
				if (g.id != child.id) continue;
				const bool cover = child.kind == maegy::BossFight::COVER;
				if (cover && !g.cover_alive) break;
				const maegy::Sprite &sp = cover ? g.cover : g.ghost;
				const std::string key = (cover ? "c" : "g") + std::to_string(g.id);
				Clock &c = part_clock(key, sp);
				if (sp.visible) sprite_row(out, key, sp.animation_name, &c, nullptr, cover ? g.cover_at : g.ghost_at, cover ? -48 : -49, 0.0, sp.facing, false, 0, 0.0);
				break;
			}
		}
	}
	// _projectiles' children
	Dictionary attack_ctx;
	for (const auto &sp : fight->shots) {
		const egymob::Shot &s = *sp;
		if (s.freed) continue;
		const std::string key = "s" + std::to_string(s.id);
		// NetBullets.is_bullet: a player-owned one (a barrel's blast) is not a
		// shot the clients fly: no boxes, no name, its art at its own z
		if (s.player_owned) {
			if (s.has_art && !s.shield_meta)
				sprite_row(out, "sa" + std::to_string(s.id), s.art.animation_name, nullptr, &s.art, s.position + Vector2(s._size.x * real_t(0.5), s._size.y),
						0, s.art_rotation, s.art.facing, false, 0, 0.0);
			continue;
		}
		const egymob::Shot::Net net = s.net_bullet();
		Dictionary info;
		Array boxes;
		for (const auto &b : net.boxes) {
			Array row;
			row.append(b.first);
			row.append(b.second);
			row.append(false);
			boxes.append(row);
		}
		info["boxes"] = boxes;
		info["stop"] = net.stop;
		info["shield"] = net.shield;
		if (net.has_velocity) info["velocity"] = net.velocity;
		const Variant shot_boxes = ShotRows::shot_boxes(info, s.shield_meta);
		const int64_t si = of(key);
		if (shot_boxes.get_type() == Variant::ARRAY && !Array(shot_boxes).is_empty()) ShotRows::box_rows(si, shot_boxes, out);
		if (s.has_art && !s.shield_meta) {
			const bool rotating = s.art_rotation != 0.0 || s.kind == egymob::consts().kind("CSBULLET") || s.kind == egymob::consts().kind("FLAME");
			const Vector2 at = rotating ? s.position + s._size * real_t(0.5) : s.position + Vector2(s._size.x * real_t(0.5), s._size.y);
			sprite_row(out, "sa" + std::to_string(s.id), s.art.animation_name, nullptr, &s.art, at, s.kind == egymob::consts().kind("BOSSX") ? -40 : 0,
					s.art_rotation, s.art.facing, true, 0, 0.0);
		}
	}
	// the Dropship (EgyShip): its hull, bays, ledges, generators and panels, turrets
	if (fight->ship_alive) {
		maegy::Ship &ship = fight->ship;
		const Vector2 at = ship.position;
		{
			Clock &c = part_clock("hull", ship.hull);
			if (ship.hull.visible)
				sprite_row(out, "hull", ship.hull.animation_name, &c, nullptr, at + Vector2(ar.ship_size.x * real_t(0.5), ar.ship_size.y), ship.z, 0.0,
						ship.hull.facing, false, 0, 0.0);
		}
		for (size_t i = 0; i < ship.bays.size(); ++i) {
			const std::string key = "bay" + std::to_string(i);
			Clock &c = part_clock(key, ship.bays[i]);
			if (ship.bays[i].visible)
				sprite_row(out, key, ship.bays[i].animation_name, &c, nullptr,
						at + ar.portals[i] + Vector2(ar.portal_size.x * real_t(0.5), ar.portal_size.y), -51, 0.0, ship.bays[i].facing, false, 0, 0.0);
		}
		for (size_t i = 0; i < ship.ledges.size(); ++i) {
			const maegy::Ledge &l = ship.ledges[i];
			const std::string key = "ledge" + std::to_string(i);
			Clock &c = part_clock(key, l.art);
			// its body's shape (layer 2 while solid), then its art (the ledge
			// node is hidden while retracted)
			if (l.solid) geometry_row(out, "lshape" + std::to_string(i), shape_box(ship.ledge_rect(int64_t(i))), true, true);
			if (l.art.visible)
				sprite_row(out, key, l.art.animation_name, &c, nullptr, at + l.position + Vector2(ar.ledge_size.x * real_t(0.5), ar.ledge_size.y), -50, 0.0,
						l.art.facing, false, 0, 0.0);
		}
		for (size_t i = 0; i < ship.weakspots.size(); ++i) {
			const maegy::Weakspot &w = ship.weakspots[i];
			const std::string key = "ws" + std::to_string(i);
			const int64_t s = of(key);
			bodies[s] = String(key.c_str());
			// ServerGlue.capture_receiver (weakspot): none while not damageable
			if (w.damageable && w.state != "destroyed")
				receiver_row(out, key, s, w.hitpoints, ship.weakspot_rect(int64_t(i)), false, 0, "hulk.panel", 0, false);
			// its body's shape: layers 1 and 6 (32) while damageable
			// (EgyShip.Weakspot._set_damageable): terrain, solid
			if (w.damageable) geometry_row(out, "wshape" + std::to_string(i), shape_box(ship.weakspot_rect(int64_t(i))), false, true);
			Clock &c = part_clock("wsa" + std::to_string(i), w.art);
			if (w.art.visible)
				sprite_row(out, "wsa" + std::to_string(i), w.art.animation_name, &c, nullptr,
						at + w.position + Vector2(ar.weakspot_size.x * real_t(0.5), ar.weakspot_size.y), -35, 0.0, w.art.facing, false, s,
						flash_level(w.since_damage_ms, ar.flash_ms));
			// its panel (an Interactable while lit), then the panel's art
			const maegy::Panel &p = ship.panels[i];
			if (p.enabled) interact_row(out, "pn" + std::to_string(i), at + p.position, Rect2(Vector2(), ar.panel_size), Dictionary());
			Clock &pc = part_clock("pna" + std::to_string(i), p.art);
			if (p.art.visible)
				sprite_row(out, "pna" + std::to_string(i), p.art.animation_name, &pc, nullptr,
						at + p.position + Vector2(ar.panel_size.x * real_t(0.5), ar.panel_size.y), -35, 0.0, p.art.facing, false, 0, 0.0);
		}
		for (const maegy::Turret &t : ship.turrets) {
			const std::string key = "t" + std::to_string(t.id);
			Clock &c = part_clock(key, t.art);
			if (t.visible && t.art.visible)
				sprite_row(out, key, t.art.animation_name, &c, nullptr, at + t.position + ar.turret_size * real_t(0.5), -12, t.art.rotation, t.art.facing,
						false, 0, 0.0);
		}
	}
	// the wreck (EgyFight._on_crashed: hulk.dropshipruin, facing 180, z -61)
	if (fight->ruin) {
		const maegy::Sprite ruin = ruin_sprite();
		Clock &c = part_clock("ruin", ruin);
		sprite_row(out, "ruin", ruin.animation_name, &c, nullptr, fight->ruin_feet, -61, 0.0, -1.0, false, 0, 0.0);
	}
	// the victory portal (a room child after the EgyFight): its Interactable,
	// an exit (RoomInteractables: room.EXIT_PORTALS), then its art
	if (portal_open) {
		const Dictionary p = data().portal;
		const Dictionary art = D(p.get("art", Dictionary()));
		interact_row(out, "vp", portal_feet, rect_of(p.get("hover", Array())), D(p.get("description", Dictionary())), p.get("prompt", ""),
				p.get("name", "EgyVictoryPortal"));
		const maegy::Sprite ps = portal_sprite();
		Clock &c = part_clock("vpa", ps);
		const Array offset = A(art.get("offset", Array()));
		const Vector2 at = portal_feet + (offset.size() == 2 ? Vector2(real_t(F(offset[0])), real_t(F(offset[1]))) : Vector2());
		sprite_row(out, "vpa", ps.animation_name, &c, nullptr, at, I(art.get("z", int64_t(0))), 0.0, F(art.get("facing", 1.0)), false, 0, 0.0,
				art.get("set", "base"));
	}
	if (++walks % 100 == 0) forget_gone_clocks();
	end_pass();
}

// The clocks (and net_rotates turns) of the fight's nodes that are gone: a
// mech's art (a<id>), a drone's (da<id>), a shot's (sa<id>), a bay spawn's
// cover and ghost (c<id>, g<id>), a barrel's (ba<id>). Kept, tick_clocks
// walked every one the room ever had, each frame.
void EgyBossRoom::forget_gone_clocks() {
	std::set<std::string> live;
	for (const egymob::Room::Actor &a : fight->actors) {
		if (a.mob != nullptr && !a.mob->freed) live.insert("a" + std::to_string(a.mob->id));
		if (a.drone != nullptr && !a.drone->freed) live.insert("da" + std::to_string(a.drone->id));
	}
	for (const auto &s : fight->shots)
		if (!s->freed) live.insert("sa" + std::to_string(s->id));
	for (const maegy::BossFight::Ghost &g : fight->ghosts) {
		live.insert("c" + std::to_string(g.id));
		live.insert("g" + std::to_string(g.id));
	}
#ifdef MB_EGY_BARREL
	for (const maegy::BossFight::Child &child : fight->layer) {
		if (child.kind != maegy::BossFight::BARREL) continue;
		const egybarrel::Barrel *b = fight->barrel(child.id);
		if (b != nullptr && !b->freed) live.insert("ba" + std::to_string(b->id));
	}
#endif
	auto dynamic = [](const std::string &key) {
		size_t digits = key.find_first_of("0123456789");
		if (digits == std::string::npos || digits == 0 || key.find_first_not_of("0123456789", digits) != std::string::npos) return false;
		const std::string prefix = key.substr(0, digits);
		return prefix == "a" || prefix == "da" || prefix == "sa" || prefix == "c" || prefix == "g" || prefix == "ba";
	};
	for (auto it = clocks.begin(); it != clocks.end();) {
		const std::string node = it->first.rfind("turns:", 0) == 0 ? it->first.substr(6) : it->first;
		if (dynamic(node) && !live.count(node)) it = clocks.erase(it);
		else ++it;
	}
}

void EgyBossRoom::arrived(int64_t) { arriving = true; }

// a client's hit on a receiver (retail_game.gd _credit_hit's receiver.take_damage)
void EgyBossRoom::set_kill_latency(int64_t player_objid, double seconds) { kill_latency_of[player_objid] = seconds; }

void EgyBossRoom::damage(int64_t id, int64_t dealt, int64_t player_objid) {
	if (!fight || !views.has(id)) return;
	const String key = Dictionary(views[id]).get("key", "");
	Dictionary hit_receivers = sub_of(retail_record, "hit_receivers");
	if (key.begins_with("ws")) {
		fight->damage_generator(key.substr(2).to_int(), double(dealt));
	} else if (key.begins_with("b")) {
		fight->damage_barrel(key.substr(1).to_int(), double(dealt));
	} else if (key.begins_with("m")) {
		egymob::Mob *m = fight->mob(key.substr(1).to_int());
		if (m == nullptr || m->freed) return;
		hit_receivers[FLASH_IID + m->id] = frames;
		// EgyEnemy.apply_hit's DamageNumber draws the global randi()
		if (m->is_alive() && !(m->_template == egymob::ROVER && !m->_armed) && dealt >= 1) fight->global.rand();
		// _credit_hit: `receiver.kill_latency = kill_latency` before the hit,
		// so a mech waits out only what its killer's connection leaves of
		// MECH_DEATH_DELAY (egy_enemy.gd). Without it every mech here stood
		// the whole 0.21..0.32 s more and its berserker came that much later
		// (egy-bugs 2026-11-29; USER-REPORTED "the lizards that come out of
		// mechs are a little weird", as 2026-11-10's "a bit of a delay when u
		// kill a mech ... and when its lizard comes out")
		auto latency = kill_latency_of.find(player_objid);
		if (latency != kill_latency_of.end()) m->kill_latency = latency->second;
		m->take_damage(double(dealt), false, 100);
	} else if (key.begins_with("d")) {
		egymob::Drone *d = fight->drone(key.substr(1).to_int());
		if (d == nullptr || d->freed) return;
		hit_receivers[FLASH_IID + d->id] = frames;
		if (d->is_alive() && dealt >= 1) fight->global.rand();
		d->take_damage(double(dealt), false, 100);
	}
	drain();
}

void EgyBossRoom::destroyed(int64_t, int64_t) {}

PackedStringArray EgyBossRoom::turret_command(const String &text) {
	const PackedStringArray words = text.strip_edges().to_lower().split(" ", false);
	if (!fight || words.size() < 3) return {};
	const String field = words[1];
	auto number = [](int64_t n) { return String::num_int64(n); };
	auto rows = [&number](const Vector4i &c) {
		return number(c.x) + " on the left side, " + number(c.y) + " on top, " + number(c.z) + " on the bottom" +
				(c.w > 0 ? ", " + number(c.w) + " on the right side" : String());
	};
	const bool can_set = fight->can_set_turrets();
	const bool queued = !can_set && bool(retail_record.get("rapid", false));
	const PackedStringArray late = { "Too late: the turrets can only be set before the last opening mech is destroyed.",
		"With /rapid on, a change applies from the next round." };
	Dictionary saved = retail_record.get("rapid_turrets", Dictionary());
	Vector4i current = fight->turret_counts();
	const Array prior = saved.get("counts", Array());
	if (queued && prior.size() == 4) current = Vector4i(int64_t(prior[0]), int64_t(prior[1]), int64_t(prior[2]), int64_t(prior[3]));
	auto remember = [&](const Vector4i &counts, const char *weapon, int64_t amount) {
		saved["counts"] = Array::make(int64_t(counts.x), int64_t(counts.y), int64_t(counts.z), int64_t(counts.w));
		if (weapon) saved[weapon] = amount;
		retail_record["rapid_turrets"] = saved;
	};
	if ((field == "turrets" || field == "turret") && (words.size() == 5 || words.size() == 6)) {
		const Vector4i counts(words[2].to_int(), words[3].to_int(), words[4].to_int(), words.size() == 6 ? words[5].to_int() : 0);
		if (!maegy::turret_counts_valid(counts, fight->normal())) {
			const Vector4i least = maegy::turret_counts_min(fight->normal());
			const Vector4i most = maegy::Arena::get().turret_set_max;
			return { String("That turret layout is not possible. Left ") + number(least.x) + "-" + number(most.x) + ", top " +
				number(least.y) + "-" + number(most.y) + ", bottom " + number(least.z) + "-" + number(most.z) + ", right 0-" + number(most.w) + "." };
		}
		if (queued) {
			remember(counts, nullptr, 0);
			return { "Turrets set from the next round: " + rows(counts) + "." };
		}
		if (!can_set) return late;
		fight->set_turret_counts(counts);
		remember(counts, nullptr, 0);
		int64_t seeking = 0, shotgun = 0;
		for (const auto &turret : fight->turret_layout) {
			seeking += turret.weapon == maegy::MISSILE;
			shotgun += turret.weapon == maegy::SCATTER;
		}
		return { "Turrets set: " + rows(counts) + " (" + number(shotgun) + " shotgun, " + number(seeking) + " seeking)." };
	}
	const int64_t count = words[2].to_int();
	if (field == "seeking" || field == "seekers") {
		if (count < 0 || count > current.y + current.z)
			return { number(count) + " seeking turrets is not possible: this ship has " + number(current.y) + " on top and " + number(current.z) +
				" on the bottom (0 to " + number(current.y + current.z) + ")." };
		if (!queued && !can_set) return late;
		remember(current, "seeking", count);
		if (queued) return { "Seeking turrets set from the next round: " + number(count) + " of the " + number(current.y + current.z) + " on top and bottom." };
		fight->set_seeking(count);
		return { "Seeking turrets set: " + number(count) + " of the " + number(current.y + current.z) + " on top and bottom fire homing missiles." };
	}
	if (count < 0 || count > current.x + current.w)
		return { number(count) + " shotgun turrets is not possible: this ship has " + number(current.x + current.w) +
			" side turrets (0 to " + number(current.x + current.w) + ")." };
	if (!queued && !can_set) return late;
	remember(current, "shotgun", count);
	if (queued) return { "Shotgun turrets set from the next round: " + number(count) + " of the " + number(current.x + current.w) + " side turrets." };
	fight->set_shotgun(count);
	return { "Shotgun turrets set: " + number(count) + " of the " + number(current.x + current.w) + " side turrets fire the scattershot." };
}

// a use: a barrel's (kicked the way the player faces) or a lit panel's
void EgyBossRoom::interact(int64_t id, int64_t player_objid) {
	if (!fight || !interact_keys.has(id)) return;
	const String key = interact_keys[id];
	if (key.begins_with("bu")) {
		int direction = 1;
		for (int64_t i = 0; i < last_players.size(); ++i) {
			const Dictionary row = last_players[i];
			if (I(row.get("objid", int64_t(0))) == player_objid) direction = I(row.get("facing", int64_t(0))) == 180 ? -1 : 1;
		}
		fight->kick_barrel(key.substr(2).to_int(), direction);
	} else if (key.begins_with("pn")) {
		fight->use_panel(key.substr(2).to_int());
	} else if (key == "vp") {
		// retail_game.gd _press_dispatch: its target's destination, Eschaton
		// (RetailRunRoom's mission travel note and GodotRunRoom's link both)
		notes.append(obj({ { "kind", "travel" }, { "destination", "eschaton" }, { "mission", true },
				{ "link", obj({ { "destination", "eschaton" } }) }, { "player", player_objid } }));
	}
	drain();
}

Array EgyBossRoom::take_effects() {
	Array out = effects;
	effects = Array();
	return out;
}

Array EgyBossRoom::take_commands() {
	Array out = commands;
	commands = Array();
	return out;
}

Array EgyBossRoom::take_notes() {
	Array out = notes;
	notes = Array();
	return out;
}

Dictionary EgyBossRoom::take_removed_reasons() {
	Dictionary out = removed_reasons;
	removed_reasons = Dictionary();
	return out;
}

} // namespace standalone
