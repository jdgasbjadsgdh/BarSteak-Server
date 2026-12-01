#include "run_chests.hpp"

#include <chest_items.h>
#include <chest_loot.h>
#include <chest_rolls.h>
#include <kill_drops.h>
#include <new_player_tables.h>
#include <run_rewards.h>
#include <uc_exchange.h>
#include <world_room_data.h>

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace godot;

namespace standalone {

namespace {

// retail_game.gd's object id bases (_objects: an Interactable's press box,
// a BpbSprite's art)
constexpr int64_t PRESS_BASE = 2000000;
constexpr int64_t ART_BASE = 3000000;
// MEASURED (godot_run_chests_record.gd, eff_run): the chest's art row; the
// `chest` sprite's z_index 150 (mission_chest.gd _ready) is z -150 and its
// orientation (_sprite_orientation) facing 0, shapetype 0
constexpr int64_t ART_Z = -150;
// a one-way platform's margin (room.gd _add_rect_body, world_object.gd:
// one_way_collision_margin 3.0)
constexpr float ONE_WAY_MARGIN = 3.0f;

struct ChestData {
	bool loaded = false;
	// rules: map -> {"boss": rules, "mid": rules} (rule_sets resolved);
	// victory: a non-run chest map -> "boss" / "mid"
	Dictionary rules, roll_tables, implants, spots, families, victory, settings, chest;
	// mission_chest.gd SIZE, ART_FOOT, SPREAD_PX, SPREAD_MAX, LIFETIME_S;
	// retail_game.gd CHEST_BOX; EgyPickup GRAVITY, FALL_CAP
	Vector2 size = Vector2(24, 21);
	float art_foot = 2.0f;
	double spread_px = 14.0, spread_max = 96.0, lifetime_s = 45.0;
	Rect2 box = Rect2(-16, -16, 32, 16);
	float gravity = 656.1279f, fall_cap = 312.5f;
	// the `chest` clip's states ([param, duration ms] by state index) and
	// mission_chest.gd's STATE_CREATE / STATE_LOOP
	Array art_states;
	int64_t state_create = 70, state_loop = -1;
	String art_vid = "chest";
	// the catalogue (set_catalogue)
	Dictionary names, clip_types, super_types, steps;
};

ChestData &data() {
	static ChestData d;
	return d;
}

// The typed JSON godot_export_run_chests.gd writes
Variant decode(const Variant &v) {
	if (v.get_type() == Variant::ARRAY) {
		const Array source = v;
		Array out;
		for (int64_t i = 0; i < source.size(); ++i) out.append(decode(source[i]));
		return out;
	}
	if (v.get_type() != Variant::DICTIONARY) return v;
	const Dictionary d = v;
	if (d.has("i")) return int64_t(std::llround(double(d["i"])));
	if (d.has("f")) return double(d["f"]);
	if (d.has("sn")) return StringName(String(d["sn"]));
	if (d.has("v2")) {
		const Array xy = d["v2"];
		return Vector2(real_t(double(decode(xy[0]))), real_t(double(decode(xy[1]))));
	}
	if (d.has("a")) return decode(d["a"]);
	Dictionary out;
	const Array pairs = d.get("d", Array());
	for (int64_t i = 0; i < pairs.size(); ++i) {
		const Array pair = pairs[i];
		out[decode(pair[0])] = decode(pair[1]);
	}
	return out;
}

int64_t roundi(double v) { return int64_t(std::llround(v)); }

Dictionary object(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary out;
	for (const auto &f : fields) out[f.first] = f.second;
	return out;
}

// Interactable.overlap_score
int64_t overlap_score(const Rect2 &body, const Rect2 &object) {
	const int64_t bx = roundi(body.position.x * 512.0), by = roundi(body.position.y * 512.0);
	const int64_t bw = roundi(body.size.x * 512.0), bh = roundi(body.size.y * 512.0);
	const int64_t ox = roundi(object.position.x * 512.0), oy = roundi(object.position.y * 512.0);
	const int64_t ow = roundi(object.size.x * 512.0), oh = roundi(object.size.y * 512.0);
	if (ox > bx + bw || ox + ow < bx || oy > by + bh || oy + oh < by) return -1;
	const int64_t w = std::min(ox + ow, bx + bw) - std::max(ox, bx);
	const int64_t h = std::min(oy + oh, by + bh) - std::max(oy, by);
	if (w <= 0 || h <= 0) return 0;
	return (((w >> 8) * (h >> 8)) << 10) / std::max<int64_t>(1, (ow >> 8) * (oh >> 8));
}

PackedVector2Array points_of(const Variant &v) {
	if (v.get_type() == Variant::PACKED_VECTOR2_ARRAY) return v;
	PackedVector2Array out;
	if (v.get_type() != Variant::ARRAY) return out;
	const Array list = v;
	for (int64_t i = 0; i < list.size(); ++i)
		if (list[i].get_type() == Variant::VECTOR2) out.push_back(list[i]);
	return out;
}

// The terrain a falling chest meets, as straight-down surfaces: the
// highest boundary point of each piece over the chest's span [x0, x1]
struct Surfaces {
	std::vector<Rect2> solids, ledges;
	std::vector<PackedVector2Array> solid_polygons, ledge_polygons;
};

Surfaces surfaces_of(const Dictionary &store) {
	Surfaces s;
	const Dictionary terrain = store.get("terrain", Dictionary());
	const Array solids = terrain.get("solids", Array()), ledges = terrain.get("ledges", Array());
	for (int64_t i = 0; i < solids.size(); ++i) s.solids.push_back(solids[i]);
	for (int64_t i = 0; i < ledges.size(); ++i) s.ledges.push_back(ledges[i]);
	const Array sp = terrain.get("solid_polygons", Array()), lp = terrain.get("ledge_polygons", Array());
	for (int64_t i = 0; i < sp.size(); ++i) s.solid_polygons.push_back(points_of(sp[i]));
	for (int64_t i = 0; i < lp.size(); ++i) s.ledge_polygons.push_back(points_of(lp[i]));
	// the terrain objects (world_object.gd _refresh_body: terraintype 1
	// solid, 2 one-way; rect_logical, a slope's triangle)
	const Dictionary objects = store.get("objects", Dictionary());
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Dictionary props = objects[ids[i]];
		const int64_t kind = props.get("terraintype", int64_t(0));
		if (kind != 1 && kind != 2) continue;
		const Rect2 r(real_t(double(props.get("xmp", 0)) / 512.0), real_t(double(props.get("ymp", 0)) / 512.0),
				real_t(double(props.get("wmp", 0)) / 512.0), real_t(double(props.get("hmp", 0)) / 512.0));
		// a slope's body is its triangle (world_object.gd _refresh_body:
		// shapetype 1-4, WorldRoom.shape_polygon)
		const int64_t shape = props.get("shapetype", int64_t(0));
		if (shape >= 1 && shape <= 4) {
			(kind == 1 ? s.solid_polygons : s.ledge_polygons).push_back(WorldRoomData::shape_polygon(r, shape));
			continue;
		}
		(kind == 1 ? s.solids : s.ledges).push_back(r);
	}
	return s;
}

bool spans(float a0, float a1, float x0, float x1) { return a0 < x1 && a1 > x0; }

// the polygon's boundary within [x0, x1]: its points' y, in order
void boundary_ys(const PackedVector2Array &p, float x0, float x1, std::vector<float> &out) {
	const int64_t n = p.size();
	for (int64_t i = 0; i < n; ++i) {
		const Vector2 a = p[i], b = p[(i + 1) % n];
		const float lo = std::min(a.x, b.x), hi = std::max(a.x, b.x);
		if (hi <= x0 || lo >= x1) {
			if (!(lo == hi && lo > x0 && lo < x1)) continue;
		}
		if (a.x == b.x) {
			out.push_back(std::min(a.y, b.y));
			continue;
		}
		for (float x : { std::max(lo, x0), std::min(hi, x1) }) {
			const float t = (x - a.x) / (b.x - a.x);
			out.push_back(a.y + (b.y - a.y) * t);
		}
	}
}

// Geometry2D.is_point_in_polygon (even-odd)
bool inside(const PackedVector2Array &p, const Vector2 &q) {
	bool in = false;
	const int64_t n = p.size();
	for (int64_t i = 0, j = n - 1; i < n; j = i++) {
		const Vector2 a = p[i], b = p[j];
		if ((a.y > q.y) != (b.y > q.y) && q.x < (b.x - a.x) * (q.y - a.y) / (b.y - a.y) + a.x) in = !in;
	}
	return in;
}

// A chest map's entry in one of the data's per-map tables: the map's own,
// else its base's (the id before "@": every MissionChests and MissionDrops
// rule reads the base alone)
Variant per_map(const Dictionary &table, const String &map_id) {
	if (table.has(map_id)) return table[map_id];
	const String base = map_id.get_slice("@", 0);
	return table.get(base, Variant());
}

} // namespace

bool RunChests::load_data(const String &path, std::string *r_error) {
	const String text = FileAccess::get_file_as_string(path);
	const Variant parsed = JSON::parse_string(text);
	if (parsed.get_type() != Variant::DICTIONARY || String(Dictionary(parsed).get("format", "")) != "barsteak-typed-json-1") {
		if (r_error) *r_error = "Could not read " + std::string(path.utf8().get_data());
		return false;
	}
	const Dictionary d = decode(Dictionary(parsed)["data"]);
	ChestData &out = data();
	out.rules = d.get("rules", Dictionary());
	// each map's rules as an index into rule_sets (the export shares them)
	const Array rule_sets = d.get("rule_sets", Array());
	const Array maps = out.rules.keys();
	for (int64_t i = 0; i < maps.size(); ++i) {
		Dictionary by_chest = out.rules[maps[i]];
		const Array which = by_chest.keys();
		for (int64_t j = 0; j < which.size(); ++j) {
			const Variant at = by_chest[which[j]];
			if (at.get_type() != Variant::INT) continue;
			const int64_t n = at;
			by_chest[which[j]] = n >= 0 && n < rule_sets.size() ? rule_sets[n] : Variant();
		}
	}
	out.victory = d.get("victory", Dictionary());
	out.roll_tables = d.get("roll_tables", Dictionary());
	out.implants = d.get("implants", Dictionary());
	out.spots = d.get("spots", Dictionary());
	out.families = d.get("families", Dictionary());
	out.settings = d.get("settings", Dictionary());
	out.chest = d.get("chest", Dictionary());
	const Dictionary c = out.chest;
	out.size = c.get("size", out.size);
	out.art_foot = float(double(c.get("art_foot", 2.0)));
	out.spread_px = c.get("spread_px", out.spread_px);
	out.spread_max = c.get("spread_max", out.spread_max);
	out.lifetime_s = c.get("lifetime_s", out.lifetime_s);
	const Array box = c.get("box", Array());
	if (box.size() == 2) out.box = Rect2(Vector2(box[0]), Vector2(box[1]));
	out.gravity = float(double(c.get("gravity", 656.1279)));
	out.fall_cap = float(double(c.get("fall_cap", 312.5)));
	const Dictionary art = d.get("chest_art", Dictionary());
	out.art_states = art.get("states", Array());
	out.state_create = art.get("create", int64_t(70));
	out.state_loop = art.get("loop", int64_t(-1));
	out.art_vid = art.get("vid", "chest");
	out.loaded = !out.rules.is_empty() && !out.roll_tables.is_empty();
	if (bool(out.settings.get("keys_in_chests", false))) {
		// the hub turns it off (KeyReward); rolling keys in needs KEY_MIX here
		if (r_error) *r_error = "run_chests.json: keys_in_chests is on, which this server does not roll";
		out.loaded = false;
	}
	if (!out.loaded && r_error && r_error->empty()) *r_error = "run_chests.json has no rules";
	return out.loaded;
}

bool RunChests::data_loaded() { return data().loaded; }

void RunChests::set_catalogue(const Dictionary &tables) {
	ChestData &d = data();
	d.names = tables.get("names", Dictionary());
	d.clip_types = tables.get("clips", Dictionary());
	d.super_types = tables.get("super", Dictionary());
	d.steps = NewPlayerTables::roll_steps(d.names);
}

Dictionary RunChests::shared(const String &name) {
	const ChestData &d = data();
	if (name == "roll_tables") return d.roll_tables;
	if (name == "names") return d.names;
	if (name == "clips") return d.clip_types;
	if (name == "super") return d.super_types;
	return Dictionary();
}

RunChests::RunChests(const String &map_id, const String &role) : map(map_id), room_role(role) {}

RunChests::Chest *RunChests::find(int64_t n) {
	for (Chest &c : chests)
		if (c.n == n && !c.gone) return &c;
	return nullptr;
}

const RunChests::Chest *RunChests::find(int64_t n) const {
	for (const Chest &c : chests)
		if (c.n == n && !c.gone) return &c;
	return nullptr;
}

Dictionary RunChests::chest_rules(const String &map_id, bool boss) {
	const Variant by_map = per_map(data().rules, map_id);
	if (by_map.get_type() != Variant::DICTIONARY) return Dictionary();
	const Variant rules = Dictionary(by_map).get(boss ? "boss" : "mid", Variant());
	return rules.get_type() == Variant::DICTIONARY ? Dictionary(rules) : Dictionary();
}

void RunChests::note(const Dictionary &room_note) {
	// a big enemy's own chest (the Temple's vine: RetailRunRoom::vine_chest),
	// offered to each player as every mini chest is
	if (String(room_note.get("kind", "")) == "mini_chest") {
		const Variant feet = room_note.get("feet", Variant());
		const Variant contents = room_note.get("contents", Variant());
		if (feet.get_type() == Variant::VECTOR2 && contents.get_type() == Variant::ARRAY && !Array(contents).is_empty()) place(feet, contents);
		return;
	}
	if (String(room_note.get("kind", "")) != "boss_fall") return;
	// _note_boss_fall: the fallen boss's rect_logical, its bottom centre
	const Dictionary props = room_note.get("props", Dictionary());
	const double x = double(props.get("xmp", 0)) / 512.0, y = double(props.get("ymp", 0)) / 512.0;
	const double w = double(props.get("wmp", 0)) / 512.0, h = double(props.get("hmp", 0)) / 512.0;
	const Rect2 box{ real_t(x), real_t(y), real_t(w), real_t(h) };
	boss_feet = Vector2(box.get_center().x, box.get_end().y);
}

int64_t RunChests::maybe_drop(const ChestRoomView &view, int64_t seed, int64_t uc_seed) {
	const Variant due = RunRewards::chest_due(map, room_role, view.status, view.defeated, view.early_win);
	if (due.get_type() != Variant::BOOL || !bool(due)) return 0;
	// state.unlock("chest", role): once per room and run
	if (unlocked) return 0;
	unlocked = true;
	const bool boss = room_role == "boss";
	const Vector2 recorded = recorded_spot(map, boss);
	const Variant placed = RunRewards::chest_feet(map, room_role, view.status, recorded, boss_feet);
	Vector2 feet = placed.get_type() == Variant::VECTOR2 ? Vector2(placed) : Vector2(INFINITY, INFINITY);
	// The Strands boss's chest beside the room's portal home, wherever the
	// boss died. USER-STATED 2026-11-30 (relayed): "the chest for est should
	// spawn next to the portal everytime". Before, it fell where the room's
	// last destroyed object was (every kernel destroy is a boss_fall note: a
	// head hitbox, a snake, an explosion particle), anywhere along the
	// boss's sweep. No capture recorded the Strands chest (RunChests spots:
	// none for est_run / st_run), so its spot is INFERRED: 96 px right of
	// the portal's feet, as the Graveyard Dropship's (ma_egy_fight.cpp
	// crashed: chest_feet = portal + (96, 0)). On the recorded room (est_run
	// boss.json) that is on the ledge the portal stands on (jungle.ledge 112,
	// x 80..320 px, top 592; the portal's middle 129 px, its foot 592).
	if ((map == "est_run" || map == "st_run") && boss && view.portal_feet.is_finite()) feet = view.portal_feet + Vector2(96, 0);
	// outside the room (WorldHost.holds_point: the host stands at the origin)
	// (WorldRules.holds: no bounds hold every point)
	const bool holds = !view.bounds.has_area() || view.bounds.has_point(feet);
	if (feet != Vector2(INFINITY, INFINITY) && !holds) feet = Vector2(INFINITY, INFINITY);
	if (feet == Vector2(INFINITY, INFINITY)) feet = view.player_feet;
	if (feet == Vector2(INFINITY, INFINITY)) feet = Vector2();
	// (not here: the Derelict's floor probe, MissionChest.find_floor; the
	// chest falls from its reward point instead)
	return drop(feet, boss, seed, uc_seed);
}

// WorldHost._victory_chest (a mission's room, once won) and room.gd
// _drop_fight_chest (Godot's fight rooms): the map's own chest (victory()),
// at the recorded spot where there is one, else at `fallen` (the adapter's
// chest_feet, else the fallen boss's feet: a 1000+ hit point enemy's box's
// bottom centre) if the room holds it, else the first player's feet, else
// the origin. Once per room.
int64_t RunChests::victory_drop(const ChestRoomView &view, const Vector2 &fallen, int64_t seed, int64_t uc_seed) {
	const Variant which = victory(map);
	if (which.get_type() != Variant::BOOL || unlocked) return 0;
	unlocked = true;
	const bool boss = which;
	const Vector2 none(INFINITY, INFINITY);
	Vector2 feet = fallen;
	const bool holds = !view.bounds.has_area() || view.bounds.has_point(feet);
	if (feet != none && !holds) feet = none;
	if (feet == none) feet = view.player_feet;
	if (feet == none) feet = Vector2();
	const Vector2 spot = recorded_spot(map, boss);
	if (spot != none) feet = spot;
	return drop(feet, boss, seed, uc_seed);
}

bool RunChests::has_rules(const String &map_id) {
	return per_map(data().rules, map_id).get_type() == Variant::DICTIONARY;
}

Variant RunChests::victory(const String &map_id) {
	const Variant which = per_map(data().victory, map_id);
	if (which.get_type() != Variant::STRING) return Variant();
	return String(which) == "boss";
}

Vector2 RunChests::recorded_spot(const String &map_id, bool boss) {
	const Variant by_chest = per_map(data().spots, map_id);
	if (by_chest.get_type() != Variant::DICTIONARY) return Vector2(INFINITY, INFINITY);
	const Variant spot = Dictionary(by_chest).get(boss ? "boss" : "mid", Variant());
	if (spot.get_type() == Variant::ARRAY && Array(spot).size() == 2)
		return Vector2(real_t(double(Array(spot)[0])), real_t(double(Array(spot)[1])));
	return Vector2(INFINITY, INFINITY);
}

int64_t RunChests::drop(const Vector2 &feet, bool boss, int64_t seed, int64_t uc_seed) {
	const ChestData &d = data();
	const Variant by_map = per_map(d.rules, map);
	const Variant rules = by_map.get_type() == Variant::DICTIONARY ? Dictionary(by_map).get(boss ? "boss" : "mid", Variant()) : Variant();
	if (rules.get_type() != Variant::DICTIONARY) {
		failure = "no chest rules for " + std::string(map.utf8().get_data());
		return 0;
	}
	Ref<RandomNumberGenerator> rng;
	rng.instantiate();
	rng->set_seed(uint64_t(seed));
	// MissionChests.roll: roll_contents, (no keys: keys_in_chests off), _shuffle
	Array contents = ChestRolls::roll_contents(rng, rules, d.roll_tables, d.implants);
	KillDrops::shuffle_specs(contents, rng);
	Chest chest;
	chest.n = next_n++;
	chest.feet = feet;
	chest.map_id = map;
	chest.boss = boss;
	chest.contents = contents;
	chest.uc_seed = uc_seed;
	chests.push_back(chest);
	return chests.back().n;
}

int64_t RunChests::place(const Vector2 &feet, const Array &contents, const Dictionary &shell_items) {
	Chest chest;
	chest.n = next_n++;
	chest.feet = feet;
	chest.contents = contents.duplicate(true);
	chest.shell_items = shell_items;
	chests.push_back(chest);
	return chests.back().n;
}

void RunChests::set_chest_keys(const Dictionary &keys) {
	chest_keys = keys.duplicate(true);
}

// MissionChest._physics_process: velocity.y += GRAVITY * delta (capped),
// move_and_slide onto layers 1 and 2 (the room's solids and one-way
// ledges, and its terrain objects), landed once on the floor
void RunChests::fall(Chest &chest, const Dictionary &store, double dt) {
	++chest.frames;
	if (fall_step(store, chest.feet, chest.velocity, data().size, dt)) chest.landed = true;
}

bool RunChests::fall_step(const Dictionary &store, Vector2 &feet, float &velocity, const Vector2 &size, double dt) {
	const ChestData &d = data();
	const Surfaces s = surfaces_of(store);
	const float half = size.x * 0.5f, height = size.y;
	const float x0 = feet.x - half, x1 = feet.x + half;
	const float y = feet.y;
	// started inside a solid: out along the shortest way (recovery); up is a
	// landing
	for (const Rect2 &r : s.solids) {
		if (!spans(r.position.x, r.position.x + r.size.x, x0, x1)) continue;
		if (!(r.position.y < y && r.position.y + r.size.y > y - height)) continue;
		const float up = y - r.position.y, down = r.position.y + r.size.y - (y - height);
		const float left = x1 - r.position.x, right = r.position.x + r.size.x - x0;
		const float least = std::min(std::min(up, down), std::min(left, right));
		if (least == up) {
			feet.y = r.position.y;
			return true;
		}
		if (least == left) feet.x -= left;
		else if (least == right) feet.x += right;
		else feet.y += down;
		return false;
	}
	for (const PackedVector2Array &p : s.solid_polygons) {
		std::vector<float> ys;
		boundary_ys(p, x0, x1, ys);
		bool in = inside(p, Vector2(feet.x, y - 0.001f));
		for (float v : ys) in = in || (v > y - height && v < y);
		if (!in || ys.empty()) continue;
		feet.y = *std::min_element(ys.begin(), ys.end());
		return true;
	}
	velocity = std::min(velocity + float(d.gravity * dt), d.fall_cap);
	const float motion = velocity * float(dt);
	float best = INFINITY;
	const float eps = 0.001f;
	for (const Rect2 &r : s.solids)
		if (spans(r.position.x, r.position.x + r.size.x, x0, x1) && r.position.y >= y - eps && r.position.y <= y + motion) best = std::min(best, r.position.y);
	for (const Rect2 &r : s.ledges)
		if (spans(r.position.x, r.position.x + r.size.x, x0, x1) && r.position.y >= y - ONE_WAY_MARGIN && r.position.y <= y + motion) best = std::min(best, r.position.y);
	for (int pass = 0; pass < 2; ++pass) {
		const std::vector<PackedVector2Array> &list = pass == 0 ? s.solid_polygons : s.ledge_polygons;
		const float reach = pass == 0 ? eps : ONE_WAY_MARGIN;
		for (const PackedVector2Array &p : list) {
			std::vector<float> ys;
			boundary_ys(p, x0, x1, ys);
			for (float v : ys)
				if (v >= y - reach && v <= y + motion) best = std::min(best, v);
		}
	}
	if (std::isfinite(best)) {
		feet.y = best;
		velocity = 0.0f;
		return true;
	}
	feet.y = y + motion;
	return false;
}

Vector2 RunChests::find_floor(const Dictionary &store, const Vector2 &near) {
	const Surfaces s = surfaces_of(store);
	const Vector2 size = data().size;
	const Vector2 none(INFINITY, INFINITY);
	// the first surface a downward ray at `x` from `y0` to `y1` meets (not one
	// it starts in): its y and the up-component of its normal
	auto ray = [&s](float x, float y0, float y1, float &r_y, float &r_ny) -> bool {
		float best = INFINITY, normal = 0.0f;
		auto rect_hit = [&](const Rect2 &r) {
			if (!(r.position.x <= x && x <= r.position.x + r.size.x)) return;
			if (r.position.y < y0 && y0 < r.position.y + r.size.y) return; // starts inside
			if (r.position.y >= y0 && r.position.y <= y1 && r.position.y < best) {
				best = r.position.y;
				normal = -1.0f;
			}
		};
		for (const Rect2 &r : s.solids) rect_hit(r);
		for (const Rect2 &r : s.ledges) rect_hit(r);
		for (const std::vector<PackedVector2Array> *list : { &s.solid_polygons, &s.ledge_polygons }) {
			for (const PackedVector2Array &p : *list) {
				if (inside(p, Vector2(x, y0))) continue; // starts inside
				const int64_t n = p.size();
				for (int64_t i = 0; i < n; ++i) {
					const Vector2 a = p[i], b = p[(i + 1) % n];
					if (a.x == b.x || x < std::min(a.x, b.x) || x > std::max(a.x, b.x)) continue;
					const float y = a.y + (b.y - a.y) * (x - a.x) / (b.x - a.x);
					if (y < y0 || y > y1 || y >= best) continue;
					// the edge's outward normal (away from the polygon)
					Vector2 nrm = Vector2(-(b.y - a.y), b.x - a.x).normalized();
					const Vector2 mid = (a + b) * 0.5f;
					if (inside(p, mid + nrm * 0.01f)) nrm = -nrm;
					best = y;
					normal = nrm.y;
				}
			}
		}
		if (!std::isfinite(best)) return false;
		r_y = best;
		r_ny = normal;
		return true;
	};
	// the chest's box (SIZE less 2 px) at `at` overlaps no terrain
	auto clear = [&s, &size](const Vector2 &at) -> bool {
		const Rect2 box(at.x - (size.x - 2.0f) * 0.5f, at.y - size.y * 0.5f - 1.0f - (size.y - 2.0f) * 0.5f, size.x - 2.0f, size.y - 2.0f);
		for (const std::vector<Rect2> *list : { &s.solids, &s.ledges })
			for (const Rect2 &r : *list)
				if (r.intersects(box)) return false;
		for (const std::vector<PackedVector2Array> *list : { &s.solid_polygons, &s.ledge_polygons }) {
			for (const PackedVector2Array &p : *list) {
				if (inside(p, box.get_center())) return false;
				for (int64_t i = 0; i < p.size(); ++i)
					if (box.has_point(p[i])) return false;
				std::vector<float> ys;
				boundary_ys(p, box.position.x, box.position.x + box.size.x, ys);
				for (float y : ys)
					if (y > box.position.y && y < box.position.y + box.size.y) return false;
			}
		}
		return true;
	};
	for (int64_t step = 0; float(step) * 16.0f <= 320.0f; ++step) {
		for (int side = 0; side < (step == 0 ? 1 : 2); ++side) {
			const float x = near.x + (side == 0 ? 1.0f : -1.0f) * float(step) * 16.0f;
			float y = 0.0f, ny = 0.0f;
			if (!ray(x, near.y - size.y, near.y + 400.0f, y, ny) || ny > -0.7f) continue;
			const Vector2 at(x, y);
			if (clear(at)) return at;
		}
	}
	return none;
}

void RunChests::frame(const Dictionary &store, double dt) {
	for (Chest &chest : chests) {
		if (chest.gone) continue;
		if (!chest.landed) fall(chest, store, dt);
		// LIFETIME_S from when it appears, opened or not
		chest.age += dt;
		if (chest.age >= data().lifetime_s) chest.gone = true;
	}
	chests.erase(std::remove_if(chests.begin(), chests.end(), [](const Chest &c) { return c.gone; }), chests.end());
}

void RunChests::ensure_items(Chest &chest) {
	if (chest.has_items) return;
	chest.has_items = true;
	const ChestData &d = data();
	const Variant items = ChestItems::chest_items(chest.contents, d.names, d.clip_types, d.steps);
	if (items.get_type() == Variant::ARRAY) chest.items = items;
	else UtilityFunctions::print("STANDALONE_CHEST_ITEMS_ERROR ", map, " #", chest.n);
}

// _chest_key_items: a winner's keys, once
Array RunChests::key_items(int64_t id) {
	if (!chest_keys.has(id)) return Array();
	const ChestData &d = data();
	const Variant keys = ChestItems::key_items(chest_keys[id], d.names, d.clip_types);
	chest_keys.erase(id);
	return keys.get_type() == Variant::ARRAY ? Array(keys) : Array();
}

// _chest_uc_items: the chest's UC pieces (rolled once), once per account
Array RunChests::uc_items(Chest &chest, const ChestClient &client) {
	if (client.bot) return Array();
	if (!chest.uc_rolled) {
		chest.uc_rolled = true;
		const String family = KillDrops::mission_family(chest.map_id, data().roll_tables);
		// randi(): the hub's generator; here the chest's uc_seed
		Ref<RandomNumberGenerator> rng;
		rng.instantiate();
		rng->set_seed(uint64_t(chest.uc_seed));
		chest.uc_amounts = UcExchange::chest_uc_roll(family, chest.boss, int64_t(rng->randi()));
	}
	if (chest.uc_amounts.is_empty()) return Array();
	const Variant got = ChestLoot::uc_items(chest.uc_amounts, chest.uc_sent, client.id, client.account);
	if (got.get_type() != Variant::ARRAY || Array(got).size() < 3) return Array();
	const Array result = got;
	if (int64_t(result[0]) == 1) return Array();
	return result[2];
}

// _items_for: each Super Stat as the client's MK's, the next MK after it
Array RunChests::items_for(int64_t mark, const Array &own) const {
	Array out;
	for (int64_t i = 0; i < own.size(); ++i) {
		const Dictionary item = own[i];
		if (item.get("super", false).booleanize()) {
			const int64_t type = data().super_types.get(std::clamp<int64_t>(mark, 1, 5), int64_t(0));
			++mark;
			if (type > 0) out.append(object({ { "type", type } }));
		} else {
			out.append(item);
		}
	}
	return out;
}

void RunChests::send(int64_t id, const Dictionary &delta) {
	sends.append(Array::make(id, delta));
}

void RunChests::offer(const std::vector<ChestClient> &here) {
	for (Chest &chest : chests) {
		ensure_items(chest);
		if (chest.items.size() < 2 || !chest.landed) continue;
		for (const ChestClient &client : here) {
			if (chest.sent.has(client.id)) continue;
			chest.sent[client.id] = true;
			Array own = chest.items.duplicate();
			if (!chest.shell_items.is_empty())
				own = Array(chest.shell_items.get(client.shell_type, chest.shell_items.get(int64_t(0), Array()))).duplicate();
			// a boss-kill winner's own copy carries their keys too
			own.append_array(key_items(client.id));
			own.append_array(uc_items(chest, client));
			const Array items = items_for(client.mark, own);
			send(client.id, object({ { "createloot", object({ { "props", object({ { "xmp", roundi(double(chest.feet.x) * 512.0) }, { "ymp", roundi(double(chest.feet.y) * 512.0) } }) },
														{ "itemprops", items } }) } }));
		}
	}
}

void RunChests::assign_ids(Chest &chest) {
	if (chest.id != 0) return;
	chest.id = next_id;
	next_id += 2; // the chest, then its art (the walk reaches it next)
}

Rect2 RunChests::box_of(const Chest &chest) const {
	const Rect2 &b = data().box;
	return Rect2(chest.feet + b.position, b.size);
}

Dictionary RunChests::rows() {
	const ChestData &d = data();
	Dictionary out;
	for (Chest &chest : chests) {
		ensure_items(chest);
		if (chest.items.size() >= 2) continue; // each client's own CreateLoot
		assign_ids(chest);
		const Rect2 box = box_of(chest);
		out[PRESS_BASE + chest.id] = object({ { "xmp", roundi(double(box.position.x) * 512.0) }, { "ymp", roundi(double(box.position.y) * 512.0) },
				{ "wmp", roundi(double(box.size.x) * 512.0) }, { "hmp", roundi(double(box.size.y) * 512.0) }, { "draw", false }, { "interact", int64_t(1) },
				{ "interactdescription", object({ { "type", int64_t(5) } }) }, { "boundsworld", false } });
		// the art: `chest`'s pop-in (STATE_CREATE) once, then its loop
		// (mission_chest.gd _play); retail_game.gd's BpbSprite row
		int64_t create_index = 0, loop_index = 0, create_ms = 1, loop_ms = 1;
		for (int64_t i = 0; i < d.art_states.size(); ++i) {
			const Array state = d.art_states[i];
			if (int64_t(state[0]) == d.state_create) {
				create_index = i;
				create_ms = std::max<int64_t>(1, int64_t(state[1]));
			}
			if (int64_t(state[0]) == d.state_loop) {
				loop_index = i;
				loop_ms = std::max<int64_t>(1, int64_t(state[1]));
			}
		}
		const int64_t elapsed = std::max<int64_t>(0, int64_t(chest.age * 1000.0));
		Dictionary anim;
		if (elapsed < create_ms) {
			anim = object({ { "animid", create_index }, { "time", create_ms }, { "pos", std::min(elapsed, create_ms - 1) }, { "loop", false } });
		} else {
			anim = object({ { "animid", loop_index }, { "time", loop_ms }, { "pos", (elapsed - create_ms) % loop_ms }, { "loop", true } });
		}
		const Vector2 art = chest.feet + Vector2(0, -d.art_foot);
		out[ART_BASE + chest.id + 1] = object({ { "xmp", roundi(double(art.x) * 512.0) }, { "ymp", roundi(double(art.y) * 512.0) }, { "wmp", int64_t(0) },
				{ "hmp", int64_t(0) }, { "vid", d.art_vid }, { "boundsworld", false }, { "decorate", false }, { "z", ART_Z }, { "animprops", anim },
				{ "facing", int64_t(0) }, { "shapetype", int64_t(0) } });
	}
	return out;
}

int64_t RunChests::target(int64_t id, const Rect2 &body, int64_t *r_score) const {
	int64_t best = -1, score = -1;
	for (const Chest &chest : chests) {
		if (chest.id == 0 || chest.items.size() >= 2) continue; // not published
		if (chest.opened_ids.has(id)) continue;                  // not_for
		const int64_t value = overlap_score(body, box_of(chest));
		if (value > score) {
			best = PRESS_BASE + chest.id;
			score = value;
		}
	}
	if (r_score) *r_score = score;
	return best;
}

void RunChests::open(const ChestClient &client, int64_t oid) {
	Chest *found = nullptr;
	for (Chest &c : chests)
		if (c.id != 0 && PRESS_BASE + c.id == oid) found = &c;
	if (!found) return;
	Chest &chest = *found;
	ensure_items(chest);
	const String who = ChestLoot::who(client.account, client.id);
	if (chest.opened_by.has(who)) {
		UtilityFunctions::print("RETAIL_CHEST_ALREADY ", client.id, " ", map, " ", who);
		return;
	}
	chest.opened_by[who] = true;
	const ChestData &d = data();
	const Vector2 at = chest.feet;
	Array sound;
	sound.append(object({ { "playsound", object({ { "soundname", "interact.chest" }, { "wx", roundi(double(at.x) * 2.0) },
										 { "wy", roundi((double(at.y) - double(d.size.y) * 0.5) * 2.0) } }) } }));
	send(client.id, object({ { "worldupdate", object({ { "worldid", int64_t(1) }, { "generalupdates", sound } }) } }));
	// _chest_opened_for: the opener's copy shows it open and is no longer offered
	chest.opened_ids[client.id] = true;
	assign_ids(chest);
	Array changes;
	changes.append(object({ { "objid", PRESS_BASE + chest.id }, { "modifyprops", object({ { "property", int64_t(25) }, { "intval", int64_t(0) } }) } }));
	changes.append(object({ { "objid", ART_BASE + chest.id + 1 }, { "modifyprops", object({ { "property", int64_t(43) }, { "stringval", "chestopen" } }) } }));
	send(client.id, object({ { "worldupdate", object({ { "worldid", int64_t(1) }, { "objectupdates", changes } }) } }));
	Array own = chest.items.duplicate();
	own.append_array(key_items(client.id));
	own.append_array(uc_items(chest, client));
	const Array items = items_for(client.mark, own);
	for (int64_t i = 0; i < items.size(); ++i) {
		const Vector2 spot = ChestLoot::throw_spot(at, i, -1.0, d.spread_px, d.spread_max, d.size.y);
		Array one;
		one.append(items[i]);
		send(client.id, object({ { "createloot", object({ { "props", object({ { "xmp", roundi(double(spot.x) * 512.0) }, { "ymp", roundi(double(spot.y) * 512.0) } }) },
														{ "itemprops", one } }) } }));
	}
	UtilityFunctions::print("RETAIL_CHEST_OPENED ", client.id, " ", map, " ", who, " items=", items.size());
}

bool RunChests::press(const ChestClient &client, const Rect2 &body) {
	int64_t score = -1;
	const int64_t oid = target(client.id, body, &score);
	if (oid < 0) return false;
	open(client, oid);
	return true;
}

Array RunChests::take_sends() {
	Array out = sends;
	sends = Array();
	return out;
}

void RunChests::remove(int64_t n) {
	chests.erase(std::remove_if(chests.begin(), chests.end(), [n](const Chest &c) { return c.n == n; }), chests.end());
}

Dictionary RunChests::chest_state(int64_t n) const {
	const Chest *c = find(n);
	if (!c) return Dictionary();
	Array at;
	at.append(double(c->feet.x));
	at.append(double(c->feet.y));
	return object({ { "n", c->n }, { "at_xy", at }, { "landed", c->landed }, { "frames", c->frames }, { "age", c->age }, { "contents", c->contents },
			{ "items", c->items }, { "sent", c->sent }, { "opened_by", c->opened_by }, { "not_for", c->opened_ids }, { "ids", c->id } });
}

} // namespace standalone
