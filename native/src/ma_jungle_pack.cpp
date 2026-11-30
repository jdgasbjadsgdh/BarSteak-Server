#include "ma_jungle_pack.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/templates/sort_array.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace godot;

// jungle_mid.gd's and jungle_boss.gd's objects() rolls and their helpers,
// statement for statement.

namespace {

inline int64_t mini(int64_t a, int64_t b) { return a < b ? a : b; }
inline int64_t maxi(int64_t a, int64_t b) { return a > b ? a : b; }
inline int64_t roundi(double x) { return (int64_t)std::round(x); }
inline Array A4(int64_t a, int64_t b, int64_t c, int64_t d) {
	Array r;
	r.push_back(a);
	r.push_back(b);
	r.push_back(c);
	r.push_back(d);
	return r;
}

// JungleRoom.slab_key
String slab_key(const Array &p) {
	return String::num_int64((int64_t)p[0]) + "," + String::num_int64((int64_t)p[1]) + "," +
			String::num_int64((int64_t)p[2]) + "," + String::num_int64((int64_t)p[3]);
}

// JungleRoom._sample: a Fisher-Yates pass, then the first k
Array sample(const Ref<RandomNumberGenerator> &rng, const Array &list, int64_t k) {
	Array pool = list.duplicate();
	for (int64_t i = pool.size() - 1; i > 0; i--) {
		int64_t j = rng->randi_range(0, i);
		Variant t = pool[i];
		pool[i] = pool[j];
		pool[j] = t;
	}
	return pool.slice(0, mini(k, pool.size()));
}

// JungleBossMission._shuffle
void shuffle(const Ref<RandomNumberGenerator> &rng, Array &list) {
	for (int64_t i = list.size() - 1; i > 0; i--) {
		int64_t j = rng->randi_range(0, i);
		Variant t = list[i];
		list[i] = list[j];
		list[j] = t;
	}
}

// the boss room's platform sort: y, then x
struct HigherThenLeft {
	bool operator()(const Array &a, const Array &b) const {
		int64_t a0 = a[0], a1 = a[1], b0 = b[0], b1 = b[1];
		return a1 < b1 || (a1 == b1 && a0 < b0);
	}
};

Ref<RandomNumberGenerator> seeded(int64_t seed_value) {
	Ref<RandomNumberGenerator> r;
	r.instantiate();
	r->set_seed(seed_value);
	return r;
}

} // namespace

void JunglePack::_bind_methods() {
	ClassDB::bind_static_method("JunglePack", D_METHOD("platform_slabs", "objects_by_id", "vid"), &JunglePack::platform_slabs);
	ClassDB::bind_static_method("JunglePack",
			D_METHOD("mid_roll", "scene", "entities", "templates", "dynamic", "seed_value", "rolled_vids"),
			&JunglePack::mid_roll);
	ClassDB::bind_static_method("JunglePack",
			D_METHOD("boss_roll", "items", "templates", "P", "fauna", "seed_value", "room_vids"), &JunglePack::boss_roll);
}

Array JunglePack::platform_slabs(const Dictionary &objects_by_id, const String &vid) {
	std::vector<std::array<int64_t, 4>> rows;
	Array values = objects_by_id.values();
	for (int64_t i = 0; i < values.size(); i++) {
		Dictionary p = values[i];
		if (String(p.get("vid", "")) == vid) {
			rows.push_back({ (int64_t)p.get("ymp", 0), (int64_t)p.get("hmp", 0), (int64_t)p.get("xmp", 0), (int64_t)p.get("wmp", 0) });
		}
	}
	// Array.sort over [y, h, x, w] rows: lexicographic (equal rows are alike)
	std::sort(rows.begin(), rows.end());
	Array slabs;
	for (const auto &r : rows) {
		int64_t y = r[0], h = r[1], x = r[2], w = r[3];
		if (!slabs.is_empty()) {
			Array last = slabs[slabs.size() - 1];
			int64_t l0 = last[0], l1 = last[1], l2 = last[2], l3 = last[3];
			if (l1 == y && l3 == h && x <= l0 + l2) {
				slabs[slabs.size() - 1] = A4(l0, y, maxi(l0 + l2, x + w) - l0, h);
				continue;
			}
		}
		slabs.push_back(A4(x, y, w, h));
	}
	return slabs;
}

Dictionary JunglePack::mid_roll(const Dictionary &scene, const Dictionary &entities, const Dictionary &templates,
		const Dictionary &dynamic, int64_t seed_value, const Array &rolled_vids) {
	Ref<RandomNumberGenerator> roll = seeded(seed_value);
	Dictionary run_objects;
	int64_t max_id = 0;
	Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		int64_t k = String(keys[i]).to_int();
		max_id = maxi(max_id, k);
		Dictionary p = templates[keys[i]];
		if (!rolled_vids.has(String(p.get("vid", "")))) run_objects[k] = p.duplicate(true);
	}
	Dictionary layers = entities["layers"];
	Array rvalues = run_objects.values();
	for (int64_t i = 0; i < rvalues.size(); i++) {
		Dictionary p = rvalues[i];
		if (String(p.get("vid", "")) == "jungle.ledge") p["z"] = (int64_t)layers["platform_z"];
	}
	// _entrance_platforms
	Dictionary protected_platforms;
	{
		Dictionary door = templates[String::num_int64((int64_t)scene["spawn_id"])];
		double center = (double)door["xmp"] + (double)door["wmp"] / 2.0;
		double feet = (double)door["ymp"] + (double)door["hmp"];
		Array slabs = platform_slabs(templates, "jungle.ledge");
		Array below;
		for (int64_t i = 0; i < slabs.size(); i++) {
			Array p = slabs[i];
			if ((double)(int64_t)p[0] <= center && center <= (double)((int64_t)p[0] + (int64_t)p[2]) && (double)(int64_t)p[1] >= feet - 256.0) {
				below.push_back(p);
			}
		}
		Array result;
		if (!below.is_empty()) {
			Array entry = below[0];
			for (int64_t i = 0; i < below.size(); i++) {
				if ((int64_t)Array(below[i])[1] < (int64_t)entry[1]) entry = below[i];
			}
			result.push_back(entry);
			int64_t e0 = entry[0], e1 = entry[1], e2 = entry[2];
			String ekey = slab_key(entry);
			for (int64_t i = 0; i < slabs.size(); i++) {
				Array slab = slabs[i];
				int64_t s0 = slab[0], s1 = slab[1];
				if (e0 + e2 <= s0 && s0 <= e0 + e2 + 128 * 256 && 0 <= s1 - e1 && s1 - e1 <= 64 * 256 && slab_key(slab) != ekey) {
					result.push_back(slab);
				}
			}
		}
		for (int64_t i = 0; i < result.size(); i++) protected_platforms[slab_key(result[i])] = true;
	}
	Array plats;
	Array all = platform_slabs(run_objects, "jungle.ledge");
	for (int64_t i = 0; i < all.size(); i++) {
		if (!protected_platforms.has(slab_key(all[i]))) plats.push_back(all[i]);
	}
	Array wide;
	Array pusher_platforms;
	for (int64_t i = 0; i < plats.size(); i++) {
		int64_t w = Array(plats[i])[2];
		if (w >= 32768) wide.push_back(plats[i]);
		if (w >= 40960) pusher_platforms.push_back(plats[i]);
	}
	int64_t nid = max_id + 1;
	auto species_props = [&](const String &vid) -> Dictionary {
		if (dynamic.has(vid)) return Dictionary(dynamic[vid]).duplicate(true);
		Array tv = templates.values();
		for (int64_t i = 0; i < tv.size(); i++) {
			Dictionary p = tv[i];
			if (String(p.get("vid", "")) == vid) return p.duplicate(true);
		}
		return Dictionary();
	};
	auto add = [&](const String &vid, const Dictionary &changes) -> int64_t {
		int64_t oid = nid;
		nid += 1;
		Dictionary props = species_props(vid);
		props["vid"] = vid;
		props.merge(changes, true);
		run_objects[oid] = props;
		return oid;
	};
	int64_t mech_z = layers["mechanism_z"];
	Array pack_pincers;
	Array picks = sample(roll, wide, roll->randi_range(1, 12));
	for (int64_t i = 0; i < picks.size(); i++) {
		Array plat = picks[i];
		int64_t x = plat[0], y = plat[1], w = plat[2], h = plat[3];
		Dictionary anim;
		anim["animid"] = (int64_t)1;
		anim["time"] = (int64_t)660;
		Dictionary lc;
		lc["xmp"] = x;
		lc["ymp"] = y - 34560;
		lc["facing"] = (int64_t)0;
		lc["z"] = mech_z;
		lc["pose"] = (int64_t)1;
		lc["animprops"] = anim;
		int64_t left = add("jungle.pincer", lc);
		Dictionary rc;
		rc["xmp"] = x + w - 34560;
		rc["ymp"] = y - 34560;
		rc["facing"] = (int64_t)180;
		rc["z"] = mech_z;
		rc["pose"] = (int64_t)1;
		rc["animprops"] = anim.duplicate(true);
		int64_t right = add("jungle.pincer", rc);
		Dictionary pair;
		pair["left"] = left;
		pair["right"] = right;
		pair["platform"] = A4(x, y, w, h);
		pack_pincers.push_back(pair);
	}
	Array pushers;
	picks = sample(roll, pusher_platforms, roll->randi_range(8, 27));
	for (int64_t i = 0; i < picks.size(); i++) {
		Array plat = picks[i];
		int64_t span = mini(roll->randi_range(107, 140) * 256, (int64_t)plat[2] - 8192);
		int64_t lo = (int64_t)plat[0] + roll->randi_range(0, maxi(0, (int64_t)plat[2] - 8192 - span));
		double ph = roll->randf() * 2.0;
		double x2 = (double)lo + (double)span * (ph <= 1.0 ? ph : 2.0 - ph);
		Dictionary c;
		c["xmp"] = roundi(x2);
		c["ymp"] = (int64_t)plat[1] - 12288;
		c["z"] = mech_z;
		int64_t oid = add("jungle.stonepusher", c);
		Dictionary pusher;
		pusher["objid"] = oid;
		pusher["lo"] = lo;
		pusher["hi"] = lo + span;
		pusher["phase"] = ph;
		pushers.push_back(pusher);
	}
	Array pack_hives;
	picks = sample(roll, wide, 5);
	for (int64_t i = 0; i < picks.size(); i++) {
		Array plat = picks[i];
		int64_t hx = (int64_t)plat[0] + roll->randi_range(0, (int64_t)plat[2] - 24576);
		Dictionary c;
		c["xmp"] = hx;
		c["ymp"] = (int64_t)plat[1] + (int64_t)plat[3];
		c["hitpoints"] = (int64_t)1125;
		pack_hives.push_back(add("jungle.hopperhive", c));
	}
	Array pack_skitters;
	picks = sample(roll, wide, roll->randi_range(6, 16));
	for (int64_t i = 0; i < picks.size(); i++) {
		Array plat = picks[i];
		Dictionary c;
		c["xmp"] = (int64_t)plat[0] + (int64_t)plat[2] / 2 - 7680;
		c["ymp"] = (int64_t)plat[1] - 12288;
		c["hitpoints"] = (int64_t)75;
		pack_skitters.push_back(add("jungle.skitterup", c));
	}
	Dictionary out;
	out["run_objects"] = run_objects;
	out["protected_platforms"] = protected_platforms;
	out["pack_pincers"] = pack_pincers;
	out["pushers"] = pushers;
	out["pack_hives"] = pack_hives;
	out["pack_skitters"] = pack_skitters;
	return out;
}

Dictionary JunglePack::boss_roll(const Array &items, const Dictionary &templates, const Dictionary &P,
		const Dictionary &fauna, int64_t seed_value, const Array &room_vids) {
	Dictionary run_objects;
	Dictionary vid_templates;
	int64_t nid = 0;
	for (int64_t i = 0; i < items.size(); i++) {
		Dictionary item = items[i];
		nid = maxi(nid, (int64_t)item["id"]);
		Dictionary props = item["props"];
		String vid = String(props.get("vid", ""));
		if (room_vids.has(vid)) {
			if (!vid_templates.has(vid)) vid_templates[vid] = props.duplicate(true);
		} else {
			run_objects[(int64_t)item["id"]] = props;
		}
	}
	nid += 1;
	Ref<RandomNumberGenerator> roll = seeded(seed_value);
	auto add = [&](const String &vid, const Dictionary &props) -> int64_t {
		int64_t oid = nid;
		nid += 1;
		Dictionary body = Dictionary(vid_templates.get(vid, Dictionary())).duplicate(true);
		body.merge(props, true);
		body["vid"] = vid;
		run_objects[oid] = body;
		return oid;
	};
	Dictionary plats;
	Array tv = templates.values();
	for (int64_t i = 0; i < tv.size(); i++) {
		Dictionary p = tv[i];
		if (String(p.get("vid", "")) == "jungle.ledge") {
			Array r = A4(p.get("xmp", 0), p.get("ymp", 0), p.get("wmp", 0), p.get("hmp", 0));
			plats[slab_key(r)] = r;
		}
	}
	std::vector<Array> sorted;
	Array pv = plats.values();
	for (int64_t i = 0; i < pv.size(); i++) sorted.push_back(pv[i]);
	if (!sorted.empty()) {
		SortArray<Array, HigherThenLeft> sorter;
		sorter.sort(sorted.data(), (int64_t)sorted.size());
	}
	Array plat_list;
	for (const Array &a : sorted) plat_list.push_back(a);
	Dictionary pin_t = vid_templates.get("jungle.pincer", Dictionary());
	int64_t pw_mp = pin_t.get("wmp", P["PINCER_SPRITE_W_MP"]);
	int64_t ph_mp = pin_t.get("hmp", P["PINCER_SPRITE_H_MP"]);
	Array pr = P["PINCER_COUNT_RANGE"];
	Array run_pincers;
	Array picks = sample(roll, plat_list, roll->randi_range((int64_t)pr[0], mini((int64_t)pr[1], plat_list.size())));
	for (int64_t i = 0; i < picks.size(); i++) {
		Array platform = picks[i];
		int64_t px = platform[0], py = platform[1], pw = platform[2];
		Dictionary lc;
		lc["xmp"] = px;
		lc["ymp"] = py - ph_mp;
		lc["z"] = P["PINCER_Z"];
		lc["facing"] = P["PINCER_LEFT_FACING"];
		int64_t left = add("jungle.pincer", lc);
		Dictionary rc;
		rc["xmp"] = px + pw - pw_mp;
		rc["ymp"] = py - ph_mp;
		rc["z"] = P["PINCER_Z"];
		rc["facing"] = P["PINCER_RIGHT_FACING"];
		int64_t right = add("jungle.pincer", rc);
		Dictionary pair;
		pair["left"] = left;
		pair["right"] = right;
		pair["platform"] = platform.duplicate();
		pair["center_x"] = (double)(px + px + pw - pw_mp) / 2.0;
		pair["y"] = py - ph_mp;
		pair["gap"] = pw - pw_mp;
		run_pincers.push_back(pair);
	}
	Array hr = P["HIVE_PLATFORM_RANGE"];
	Array run_hives;
	picks = sample(roll, plat_list, roll->randi_range((int64_t)hr[0], mini((int64_t)hr[1], plat_list.size())));
	Array per = P["HIVE_COUNT_PER_PLATFORM"];
	for (int64_t i = 0; i < picks.size(); i++) {
		Array platform = picks[i];
		// _hive_positions
		int64_t px = platform[0], py = platform[1], pw = platform[2], ph = platform[3];
		int64_t width = 24576;
		int64_t maximum = mini((int64_t)per[1], pw / width);
		int64_t n = roll->randi_range((int64_t)per[0], maxi(1, maximum));
		int64_t spare = maxi(0, pw - n * width);
		std::vector<double> offs;
		for (int64_t k = 0; k < n; k++) offs.push_back(roll->randf_range(0.0, (double)spare));
		std::sort(offs.begin(), offs.end());
		for (int64_t k = 0; k < n; k++) {
			Dictionary c;
			c["xmp"] = (int64_t)((double)(px + k * width) + offs[k]);
			c["ymp"] = py + ph;
			c["hitpoints"] = P["HIVE_HP"];
			run_hives.push_back(add("jungle.hopperhive", c));
		}
	}
	int64_t count = 0;
	if (!run_hives.is_empty()) {
		Array sr = P["SKITTER_INIT_RANGE"];
		count = roll->randi_range((int64_t)sr[0], mini((int64_t)sr[1], plat_list.size()));
	}
	Array run_skitters;
	picks = sample(roll, plat_list, count);
	for (int64_t i = 0; i < picks.size(); i++) {
		Array p3 = picks[i];
		Dictionary c;
		c["xmp"] = (int64_t)p3[0] + (int64_t)p3[2] / 2 - 7680;
		c["ymp"] = (int64_t)p3[1] - 12288;
		c["hitpoints"] = fauna["SKITTER_HP"];
		run_skitters.push_back(add("jungle.skitterup", c));
	}
	Array slots = Array(P["SNAKE_SLOT_MP"]).duplicate(true);
	shuffle(roll, slots);
	Array wr = P["SNAKE_INIT_RANGE"];
	Array run_worms;
	Array chosen = slots.slice(0, roll->randi_range((int64_t)wr[0], mini((int64_t)wr[1], slots.size())));
	int64_t link = (int64_t)P["SNAKE_LINK_MP"] / 256;
	for (int64_t i = 0; i < chosen.size(); i++) {
		Array slot = chosen[i];
		int64_t x = slot[0], y = slot[1];
		Dictionary hc;
		hc["xmp"] = x;
		hc["ymp"] = y;
		int64_t head = add("jungle.snakehead", hc);
		Array body;
		int64_t parent = head;
		for (int64_t k = 0; k < (int64_t)P["SNAKE_BODY_COUNT"]; k++) {
			Dictionary c;
			c["xmp"] = x;
			c["ymp"] = y;
			Dictionary move;
			Dictionary rel;
			rel["objid"] = parent;
			move["relativeto"] = rel;
			Dictionary follow;
			follow["maxdist"] = link;
			move["follow"] = follow;
			c["move"] = move;
			int64_t oid = add("jungle.snakebody", c);
			body.push_back(oid);
			parent = oid;
		}
		Dictionary tc;
		tc["xmp"] = x;
		tc["ymp"] = y;
		Dictionary move;
		Dictionary rel;
		rel["objid"] = parent;
		move["relativeto"] = rel;
		Dictionary follow;
		follow["maxdist"] = link;
		move["follow"] = follow;
		tc["move"] = move;
		int64_t tail = add("jungle.snaketail", tc);
		Dictionary worm;
		worm["head"] = head;
		worm["body"] = body;
		worm["tail"] = tail;
		run_worms.push_back(worm);
	}
	Dictionary out;
	out["run_objects"] = run_objects;
	out["run_pincers"] = run_pincers;
	out["run_hives"] = run_hives;
	out["run_skitters"] = run_skitters;
	out["run_worms"] = run_worms;
	return out;
}
