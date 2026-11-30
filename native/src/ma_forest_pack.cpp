#include "ma_forest_pack.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/vector2i.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

using namespace godot;

// Pack._generate and its helpers (forest.gd), statement for statement.

namespace {

// sin kept a lone libm call (see ma_city_controller.cpp)
double (*volatile libm_sin)(double) = ::sin;
inline double gsin(double x) { return libm_sin(x); }

constexpr double PI = 3.1415926535897932384626433833;

inline int64_t roundi(double x) { return (int64_t)std::round(x); }
inline int64_t mini(int64_t a, int64_t b) { return a < b ? a : b; }
inline int64_t maxi(int64_t a, int64_t b) { return a > b ? a : b; }
inline double minf(double a, double b) { return a < b ? a : b; }

Array A(std::initializer_list<int64_t> values) {
	Array a;
	for (int64_t v : values) a.push_back(v);
	return a;
}

struct Builder {
	Dictionary dyn;
	Dictionary templates;
	int64_t next_id = 100;
	std::map<int64_t, int64_t> high_tops;
	std::map<std::pair<int64_t, int64_t>, bool> memo;
	Ref<RandomNumberGenerator> rng, profile_rng;

	static const std::vector<int64_t> &heights() {
		static const std::vector<int64_t> h = { 480, 576, 608, 672, 704, 736, 832, 896, 960, 1024, 1088, 1248 };
		return h;
	}

	// ForestMission.rand_choice
	static int64_t choice(const Ref<RandomNumberGenerator> &r, std::initializer_list<int64_t> list) {
		std::vector<int64_t> v(list);
		return v[r->randi_range(0, (int64_t)v.size() - 1)];
	}
	static int64_t choice(const Ref<RandomNumberGenerator> &r, const std::vector<int64_t> &v) {
		return v[r->randi_range(0, (int64_t)v.size() - 1)];
	}

	// Pack.rect
	static Array rect(const Dictionary &p) {
		Array r;
		r.push_back((double)(int64_t)p.get("xmp", 0) / 256.0);
		r.push_back((double)(int64_t)p.get("ymp", 0) / 256.0);
		r.push_back((double)(int64_t)p.get("wmp", 0) / 256.0);
		r.push_back((double)(int64_t)p.get("hmp", 0) / 256.0);
		return r;
	}

	int64_t put(const String &vid, const Array &r, const Dictionary &extra) {
		Dictionary p = Dictionary(dyn.get(vid, Dictionary())).duplicate(true);
		static const char *const drop[] = { "move", "animprops", "posetime", "prevpose" };
		for (const char *key : drop) p.erase(key);
		p["vid"] = vid;
		p["xmp"] = roundi((double)r[0] * 256.0);
		p["ymp"] = roundi((double)r[1] * 256.0);
		p["wmp"] = roundi((double)r[2] * 256.0);
		p["hmp"] = roundi((double)r[3] * 256.0);
		p.merge(extra, true);
		templates[String::num_int64(next_id)] = p;
		next_id += 1;
		return next_id - 1;
	}

	int64_t wall(const Array &r, const String &vid = "forest.ground") {
		Dictionary extra;
		extra["terraintype"] = (int64_t)1;
		extra["isinternal"] = false;
		extra["boundsworld"] = true;
		extra["draw"] = true;
		extra["decorate"] = true;
		extra["z"] = (int64_t)60;
		extra["ownertype"] = (int64_t)0;
		extra["hitpoints"] = (int64_t)-1;
		extra["damage"] = (int64_t)0;
		extra["hitboxdamage"] = (int64_t)0;
		return put(vid, r, extra);
	}

	int64_t portal(const Array &r) {
		Dictionary extra;
		extra["interact"] = (int64_t)0;
		return put("lobbyportal", r, extra);
	}

	bool can_finish(int64_t index, int64_t previous_top) {
		auto key = std::make_pair(index, previous_top);
		auto it = memo.find(key);
		if (it != memo.end()) return it->second;
		bool out = false;
		if (index == 4) {
			out = true;
		} else {
			std::vector<int64_t> choices;
			auto ht = high_tops.find(index);
			if (ht != high_tops.end()) {
				choices.push_back(ht->second);
			} else {
				choices = heights();
			}
			for (int64_t y : choices) {
				if ((previous_top < 0 || std::abs(y - previous_top) <= 320) && can_finish(index + 1, y)) {
					out = true;
					break;
				}
			}
		}
		memo[key] = out;
		return out;
	}

	void spawner(const Array &r, Array &ids) {
		Dictionary extra;
		extra["terraintype"] = (int64_t)1;
		extra["decorate"] = false;
		extra["isinternal"] = false;
		extra["boundsworld"] = true;
		extra["draw"] = true;
		extra["z"] = (int64_t)60;
		ids.push_back(put("forest.rockspawner", r, extra));
		wall(A({ (int64_t)r[0], (int64_t)r[1] + (int64_t)r[3], (int64_t)r[2], 32 }));
	}

	void column_segment(int64_t px, int64_t py, int64_t pw, int64_t end, Array &profiles) {
		const Ref<RandomNumberGenerator> &pr = profile_rng;
		std::vector<std::array<int64_t, 4>> rows;
		int64_t left_inset = choice(pr, { 0, 0, 32 });
		int64_t right_inset = choice(pr, { 0, 0, 32 });
		int64_t remaining_l = choice(pr, { 64, 96, 128, 160 });
		int64_t remaining_r = choice(pr, { 64, 96, 128, 160 });
		int64_t cy = py;
		while (cy < end) {
			int64_t li = 0;
			int64_t ri = 0;
			if (cy != py && cy != end - 32) {
				if (remaining_l <= 0) {
					left_inset = left_inset == 0 ? 32 : choice(pr, { 0, 0, 0, 0, 0, 64 });
					remaining_l = choice(pr, { 64, 96, 128, 160 });
				}
				if (remaining_r <= 0) {
					right_inset = right_inset == 0 ? 32 : choice(pr, { 0, 0, 0, 0, 0, 64 });
					remaining_r = choice(pr, { 64, 96, 128, 160 });
				}
				li = left_inset;
				ri = right_inset;
				if (li + ri > pw - 96) ri = maxi(0, pw - 96 - li);
				remaining_l -= 32;
				remaining_r -= 32;
			}
			rows.push_back({ px + li, cy, pw - li - ri, 32 });
			cy += 32;
		}
		std::vector<std::array<int64_t, 4>> rects;
		for (const auto &row : rows) {
			if (!rects.empty() && row[0] == rects.back()[0] && row[2] == rects.back()[2] &&
					row[1] == rects.back()[1] + rects.back()[3]) {
				rects.back()[3] += 32;
			} else {
				rects.push_back(row);
			}
		}
		Array solids;
		for (const auto &r : rects) {
			Array ra = A({ r[0], r[1], r[2], r[3] });
			solids.push_back(ra);
		}
		for (int64_t i = 0; i < solids.size(); i++) wall(solids[i]);
		Dictionary profile;
		profile["bounds"] = A({ px, py, pw, end - py });
		profile["solids"] = solids;
		profiles.push_back(profile);
	}

	void finish_terrain(Dictionary &scene) {
		Array coll;
		Array values = templates.values();
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary p = values[i];
			if ((int64_t)p.get("terraintype", 0) == 1) coll.push_back(rect(p));
		}
		scene["collision_solids"] = coll;
		Dictionary terrain;
		Array keys = templates.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = templates[keys[i]];
			String v = String(p.get("vid", ""));
			if (v == "forest.ground" || v == "forest.underground") terrain[keys[i]] = p;
		}
		Array solid_ids;
		scene["solid_ids"] = solid_ids;
		Array tvalues = terrain.values();
		for (int64_t i = 0; i < tvalues.size(); i++) {
			Dictionary extra;
			extra["terraintype"] = (int64_t)1;
			extra["shapetype"] = (int64_t)0;
			extra["draw"] = false;
			extra["decorate"] = false;
			extra["isinternal"] = false;
			extra["boundsworld"] = false;
			extra["ownertype"] = (int64_t)0;
			extra["hitpoints"] = (int64_t)-1;
			solid_ids.push_back(put("", rect(tvalues[i]), extra));
		}
		Dictionary cells;
		for (int64_t i = 0; i < tvalues.size(); i++) {
			Dictionary p = tvalues[i];
			Array r = rect(p);
			double r0 = r[0], r1 = r[1], r2 = r[2], r3 = r[3];
			for (int64_t tx = roundi(r0 / 32.0); tx < roundi((r0 + r2) / 32.0); tx++) {
				for (int64_t ty = roundi(r1 / 32.0); ty < roundi((r1 + r3) / 32.0); ty++) {
					cells[Vector2i((int32_t)tx, (int32_t)ty)] = p["vid"];
				}
			}
		}
		Dictionary occupied = cells.duplicate();
		values = templates.values();
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary p = values[i];
			if (String(p.get("vid", "")) == "forest.rockspawner") {
				Array r = rect(p);
				double r0 = r[0], r1 = r[1], r2 = r[2], r3 = r[3];
				for (int64_t tx = roundi(r0 / 32.0); tx < roundi((r0 + r2) / 32.0); tx++) {
					for (int64_t ty = roundi(r1 / 32.0); ty < roundi((r1 + r3) / 32.0); ty++) {
						occupied[Vector2i((int32_t)tx, (int32_t)ty)] = true;
					}
				}
			}
		}
		Dictionary edge;
		Array ckeys = cells.keys();
		for (int64_t i = 0; i < ckeys.size(); i++) {
			Vector2i cell = ckeys[i];
			for (int dx = -1; dx <= 1; dx++) {
				for (int dy = -1; dy <= 1; dy++) {
					if ((dx != 0 || dy != 0) && !occupied.has(cell + Vector2i(dx, dy))) edge[cell] = cells[cell];
				}
			}
		}
		Array tkeys = terrain.keys();
		for (int64_t i = 0; i < tkeys.size(); i++) templates.erase(tkeys[i]);
		Array ekeys = edge.keys();
		std::vector<int64_t> ylist;
		for (int64_t i = 0; i < ekeys.size(); i++) {
			int64_t y = Vector2i(ekeys[i]).y;
			if (std::find(ylist.begin(), ylist.end(), y) == ylist.end()) ylist.push_back(y);
		}
		std::sort(ylist.begin(), ylist.end());
		for (int64_t ty : ylist) {
			std::vector<int64_t> xs;
			for (int64_t i = 0; i < ekeys.size(); i++) {
				Vector2i c = ekeys[i];
				if (c.y == ty) xs.push_back(c.x);
			}
			std::sort(xs.begin(), xs.end());
			size_t at = 0;
			while (at < xs.size()) {
				int64_t first = xs[at++];
				int64_t last = first;
				String vid = edge[Vector2i((int32_t)first, (int32_t)ty)];
				while (at < xs.size() && xs[at] == last + 1 && String(edge[Vector2i((int32_t)xs[at], (int32_t)ty)]) == vid) {
					last = xs[at++];
				}
				wall(A({ first * 32, ty * 32, (last - first + 1) * 32, 32 }), vid);
			}
		}
		scene["wall_shell_cells"] = edge.size();
		scene["deep_fill_cells"] = cells.size() - edge.size();
		values = templates.values();
		for (int64_t i = 0; i < values.size(); i++) {
			Dictionary p = values[i];
			if ((int64_t)p.get("ownertype", 0) != 2) {
				static const char *const fields[] = { "hitpoints", "maxhitpoints", "damage", "hitboxdamage" };
				for (const char *f : fields) p.erase(f);
				p["invulnerable"] = true;
				p["removetype"] = (int64_t)0;
				p["knockback"] = false;
				p["noleech"] = true;
				p["lifetime"] = (int64_t)-1;
			}
		}
	}

	Dictionary mid() {
		bool underground = rng->randf() < 0.5;
		String vid = underground ? "forest.underground" : "forest.ground";
		int64_t right = 1888;
		int64_t bottom = 1440;
		int64_t entrance = choice(rng, { 832, 864, 896 });
		int64_t approach_base = entrance - choice(rng, { 64, 96, 128 });
		int64_t boss_top = approach_base - 128;
		int64_t cliff_x = choice(rng, { 1344, 1376, 1408 });
		Array floor;
		for (int64_t i = 0; i < 19; i++) {
			int64_t x = 224 + i * 64;
			if (x >= cliff_x) break;
			int64_t y;
			if (i < 3) {
				y = entrance;
			} else if (i < 12) {
				y = entrance + 32 * roundi(2.0 * gsin((double)(i - 3) / 9.0 * PI)) + choice(rng, { 0, 0, 32 });
			} else {
				y = entrance - roundi((double)(entrance - approach_base) * minf(1.0, (double)(i - 11) / 4.0) / 32.0) * 32;
			}
			floor.push_back(A({ x, y, mini(64, cliff_x - x), bottom - y }));
			wall(floor[floor.size() - 1], vid);
		}
		Array plateau = A({ cliff_x, boss_top, right - cliff_x, bottom - boss_top });
		wall(plateau, vid);
		wall(A({ 192, -448, 32, bottom + 448 }), vid);
		wall(A({ right, -448, 32, bottom + 448 }), vid);
		if (underground) {
			for (int64_t i = 0; i < 27; i++) {
				int64_t y2 = 64 - roundi(192.0 * gsin((double)i / 26.0 * PI) / 32.0) * 32;
				wall(A({ 192 + i * 64, -480, 64, y2 + 480 }), vid);
			}
		} else {
			wall(A({ 192, -480, right - 192 + 32, 32 }), vid);
		}
		Dictionary bx;
		bx["pose"] = (int64_t)1;
		bx["hitpoints"] = (int64_t)1000;
		bx["removetype"] = (int64_t)0;
		int64_t boss = put("forest.egoblinmaster", A({ cliff_x - 32, boss_top - 160, 256, 160 }), bx);
		Dictionary sx;
		sx["spawn"] = true;
		sx["draw"] = false;
		int64_t spawn = put("", A({ 400, entrance, 0, 0 }), sx);
		Dictionary dx;
		dx["facing"] = (int64_t)180;
		put(underground ? "forest.ucloseddoor" : "forest.closeddoor", A({ 224, entrance - 200, 200, 200 }), dx);
		Dictionary gx;
		gx["terraintype"] = (int64_t)1;
		gx["z"] = (int64_t)61;
		int64_t gate = put("forest.vgate288", A({ 1632, boss_top - 288, 32, 288 }), gx);
		Array exit_roof = A({ 1632, -480, right + 32 - 1632, boss_top - 288 + 480 });
		wall(exit_roof, vid);
		int64_t exit_id = portal(A({ 1776, boss_top - 160, 110, 160 }));
		Dictionary scene;
		scene["boss_id"] = boss;
		scene["spawn_id"] = spawn;
		scene["gate_id"] = gate;
		scene["portal_id"] = exit_id;
		scene["left"] = (int64_t)224;
		scene["right"] = right;
		scene["floor"] = bottom;
		scene["kind"] = "mid";
		scene["underground"] = underground;
		scene["entrance"] = entrance;
		scene["boss_top"] = boss_top;
		scene["bounds"] = A({ 192, -480, 1728, 1920 });
		scene["floor_steps"] = floor;
		scene["pillars"] = Array();
		scene["exit_roof"] = exit_roof;
		scene["plateau"] = plateau;
		Dictionary cliff;
		cliff["x"] = cliff_x;
		cliff["top"] = boss_top;
		cliff["base"] = Array(floor[floor.size() - 1])[1];
		scene["cliff"] = cliff;
		return scene;
	}

	Dictionary boss_room() {
		int64_t bottom = 1504;
		int64_t x = 512;
		Array tops;
		Array flats;
		int64_t previous = -1;
		std::vector<int64_t> picks;
		std::vector<int64_t> pool = { 0, 1, 2, 3 };
		for (int k = 0; k < 2; k++) {
			int64_t j = rng->randi_range(0, (int64_t)pool.size() - 1);
			picks.push_back(pool[j]);
			pool.erase(pool.begin() + j);
		}
		for (int64_t i : picks) high_tops[i] = choice(rng, { 480, 576, 608 });
		for (int64_t i = 0; i < 4; i++) {
			std::vector<int64_t> options;
			for (int64_t y : heights()) {
				if ((previous < 0 || std::abs(y - previous) <= 320) && can_finish(i + 1, y)) options.push_back(y);
			}
			auto ht = high_tops.find(i);
			int64_t y3 = ht != high_tops.end() ? ht->second : choice(rng, options);
			previous = y3;
			tops.push_back(A({ x, y3, 192 }));
			x += 192 + choice(rng, { 192, 224, 256 });
		}
		std::vector<int64_t> perch_options;
		for (int64_t y : { 608, 704, 832, 960, 1088 }) {
			if (std::abs(y - previous) <= 320) perch_options.push_back(y);
		}
		Array perch = A({ x, choice(rng, perch_options), 192 });
		int64_t right = x + 576;
		wall(A({ -160, -1600, 32, bottom + 1632 }));
		wall(A({ -160, -1632, right + 352, 32 }));
		wall(A({ -128, 768, 352, bottom + 32 - 768 }));
		Dictionary sx;
		sx["spawn"] = true;
		sx["draw"] = false;
		int64_t spawn2 = put("", A({ 100, 768, 0, 0 }), sx);
		Dictionary fx;
		fx["facing"] = (int64_t)180;
		put("forest.bossgateclosed", A({ -128, 383, 240, 385 }), fx);
		Array profiles;
		Array spawner_ids;
		int64_t last = 224;
		Array columns = tops.duplicate();
		columns.push_back(perch);
		for (int64_t c = 0; c < columns.size(); c++) {
			Array top = columns[c];
			int64_t px = top[0], py = top[1], pw = top[2];
			flats.push_back(A({ last, 1408, px - last, 96 }));
			spawner(flats[flats.size() - 1], spawner_ids);
			bool cut = py <= 1024 && rng->randf() < 0.45;
			if (cut) {
				int64_t gap_top = py + 128;
				int64_t gap_bottom = mini(1280, gap_top + choice(rng, { 192, 256 }));
				column_segment(px, py, pw, gap_top, profiles);
				column_segment(px, gap_bottom, pw, bottom + 32, profiles);
				wall(A({ px, gap_top - 32, pw, 32 }), "forest.underground");
				wall(A({ px, gap_bottom, pw, 32 }), "forest.underground");
				int64_t height = gap_bottom - gap_top;
				int64_t top_height = mini(64, height - 96);
				const char *names[3] = { "forest.midgroundtop", "forest.midgroundmid", "forest.midgroundbot" };
				const int64_t ys[3] = { gap_top, gap_top + top_height, gap_bottom - 64 };
				const int64_t hs[3] = { top_height, height - top_height - 64, 64 };
				for (int k = 0; k < 3; k++) {
					Dictionary ex;
					ex["draw"] = true;
					ex["terraintype"] = (int64_t)0;
					ex["z"] = (int64_t)100;
					put(names[k], A({ px, ys[k], pw, hs[k] }), ex);
				}
			} else {
				column_segment(px, py, pw, bottom + 32, profiles);
			}
			last = px + pw;
		}
		Array exit_bay = A({ last, 1408, right - last, 96 });
		spawner(exit_bay, spawner_ids);
		wall(A({ right, 512, 32, bottom + 32 - 512 }));
		wall(A({ right, -1600, 32, 1824 }));
		wall(A({ right + 32, 192, 576, 32 }));
		wall(A({ right + 32, 512, 576, 1024 }));
		wall(A({ right + 608, 192, 32, 352 }));
		Dictionary gx;
		gx["terraintype"] = (int64_t)1;
		gx["z"] = (int64_t)61;
		int64_t gate2 = put("forest.vgate288", A({ right, 224, 32, 288 }), gx);
		int64_t exit2 = portal(A({ right + 384, 352, 110, 160 }));
		Array supports = tops.duplicate();
		supports.push_back(perch);
		int64_t index = choice(rng, { 3, 4 });
		Array sp = supports[index];
		Dictionary bx;
		bx["pose"] = (int64_t)4;
		bx["hitpoints"] = (int64_t)1000;
		bx["armor"] = (int64_t)50;
		bx["removetype"] = (int64_t)0;
		int64_t boss2 = put("forest.goblinmother", A({ (int64_t)sp[0] - 64, (int64_t)sp[1] - 320, 320, 320 }), bx);
		Array tall;
		for (int64_t i = 0; i < tops.size(); i++) {
			if (1408 - (int64_t)Array(tops[i])[1] >= 800) tall.push_back(i);
		}
		Dictionary scene;
		scene["boss_id"] = boss2;
		scene["spawn_id"] = spawn2;
		scene["gate_id"] = gate2;
		scene["portal_id"] = exit2;
		scene["left"] = (int64_t)-128;
		scene["right"] = right;
		scene["floor"] = bottom;
		scene["kind"] = "boss";
		scene["pillars"] = supports;
		scene["central_pillars"] = tops;
		scene["flats"] = flats;
		scene["boss_pillar"] = index;
		scene["tall_pillar_indices"] = tall;
		scene["tall_pillar_min_height"] = (int64_t)800;
		scene["bounds"] = A({ -160, -1632, right + 800, 3168 });
		scene["column_profiles"] = profiles;
		scene["spawner_ids"] = spawner_ids;
		Array regions = flats.duplicate();
		regions.push_back(exit_bay);
		scene["spawn_regions"] = regions;
		return scene;
	}
};

} // namespace

void ForestPack::_bind_methods() {
	ClassDB::bind_static_method("ForestPack", D_METHOD("generate", "kind", "seed_value", "dynamic_templates"),
			&ForestPack::generate);
}

Dictionary ForestPack::generate(const String &kind, int64_t seed_value, const Dictionary &dynamic_templates) {
	Builder b;
	b.dyn = dynamic_templates;
	b.rng.instantiate();
	b.rng->set_seed(seed_value);
	b.profile_rng.instantiate();
	b.profile_rng->set_seed(seed_value ^ 0x465246);
	Dictionary scene = kind == "mid" ? b.mid() : b.boss_room();
	b.finish_terrain(scene);
	Dictionary out;
	out["templates"] = b.templates;
	out["scene"] = scene;
	out["next_id"] = b.next_id;
	return out;
}
