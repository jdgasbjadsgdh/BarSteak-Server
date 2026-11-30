// The Elite Fire Forest's rooms in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// eff_run/scene.py EffRunPack.room and the generators it enables, held to the
// worker's generate_room replies.

#include "fullrun_eff_gen.h"
#include "fullrun_eff_parts.h"

#include "fullrun_actors.h"

#include "fullrun_gen.h"
#include "fullrun_kernel.h"
#include "fullrun_py_random.h"

#include <godot_cpp/classes/file_access.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <tuple>

using namespace godot;

namespace fullrun {
namespace eff {

namespace {

const std::string ROOT = "maps/eff_run/";
constexpr int64_t TILE = 8192;

Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double n(const Variant &v) { return gen::num(v); }
int64_t i64(const Variant &v) { return v.get_type() == Variant::FLOAT ? (int64_t)(double)v : (int64_t)v; }

struct R {
	double x, y, w, h;
};
R rect(const Dictionary &p) { return { n(pget(p, "xmp")), n(pget(p, "ymp")), n(pget(p, "wmp")), n(pget(p, "hmp")) }; }
bool overlap(R a, R b) { return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y; }
bool touches(R a, R b) { return a.x <= b.x + b.w && a.x + a.w >= b.x && a.y <= b.y + b.h && a.y + a.h >= b.y; }
bool terrain(const Dictionary &p) {
	Variant t = pget(p, "terraintype", Variant());
	return py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2);
}
bool solid(const Dictionary &p) { return py::eq(pget(p, "terraintype", Variant()), (int64_t)1); }

std::string sha_hex(const PackedByteArray &bytes) {
	auto d = sha256(bytes.ptr(), (size_t)bytes.size());
	static const char *hex = "0123456789abcdef";
	std::string out;
	for (uint8_t b : d) {
		out += hex[b >> 4];
		out += hex[b & 15];
	}
	return out;
}

int64_t max_id(const Dictionary &objects) { return gen::max_key(objects); }

// eff_run/generator.refs: objid values that are set
void refs(const Variant &value, std::vector<int64_t> &out) {
	if (value.get_type() == Variant::ARRAY) {
		Array a = value;
		for (int64_t i = 0; i < a.size(); i++) {
			refs(a[i], out);
		}
		return;
	}
	if (value.get_type() != Variant::DICTIONARY) {
		return;
	}
	Dictionary d = value;
	if (py::truthy(pget(d, "objid", Variant()))) {
		out.push_back(py::to_int(d["objid"]));
	}
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		refs(d[keys[i]], out);
	}
}

// eff_run/generator.relocate
void relocate_walk(Variant &value, bool absolute, const String &field, int64_t dx, int64_t dy, const std::map<int64_t, int64_t> &mapping,
		std::string *error) {
	if (value.get_type() == Variant::ARRAY) {
		Array a = value;
		for (int64_t i = 0; i < a.size(); i++) {
			Variant item = a[i];
			relocate_walk(item, absolute, field, dx, dy, mapping, error);
			a[i] = item;
		}
		return;
	}
	if (value.get_type() != Variant::DICTIONARY) {
		return;
	}
	Dictionary d = value;
	absolute = absolute && !d.has("relativeto");
	if (absolute && (field == "properties" || field == "to" || field == "start" || field == "sin" || field == "elliptical" ||
							field == "points" || d.has("xmp") || d.has("ymp"))) {
		if (dx && !d.has("xmp")) {
			d["xmp"] = (int64_t)0;
		}
		if (dy && !d.has("ymp")) {
			d["ymp"] = (int64_t)0;
		}
	}
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		String key = keys[i];
		Variant q = d[key];
		if (key == "objid" && py::truthy(q)) {
			auto found = mapping.find(py::to_int(q));
			if (!py::eq(pget(d, "worldid", (int64_t)1), (int64_t)1) || found == mapping.end()) {
				if (error->empty()) {
					*error = "EFF outside-world/outside-family reference";
				}
				return;
			}
			d[key] = found->second;
		} else if ((key == "xmp" || key == "ymp") && absolute) {
			d[key] = py::to_int(q) + (key == "xmp" ? dx : dy);
		} else {
			relocate_walk(q, absolute, key, dx, dy, mapping, error);
			d[key] = q;
		}
	}
}
Dictionary relocate(const Dictionary &props, int64_t dx, int64_t dy, const std::map<int64_t, int64_t> &mapping, std::string *error) {
	Variant result = py::deepcopy(props);
	relocate_walk(result, true, "properties", dx, dy, mapping, error);
	return result;
}

Dictionary pick(const Dictionary &room, std::initializer_list<const char *> keys) {
	Dictionary d;
	for (const char *k : keys) {
		d[k] = pget(room, k, Variant());
	}
	return d;
}

std::string source_signature(const Dictionary &room) {
	return gen::digest(pick(room, { "role", "objects", "creators", "spawn", "entries", "anchors", "links", "switches", "gate_pairs" }));
}

Array rect_array(const Dictionary &p) { return gen::rect(p); }

std::string geometry_sha(const Dictionary &objects) {
	Array rows;
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		if (!terrain(p)) {
			continue;
		}
		Array row;
		row.push_back(pget(p, "vid", ""));
		Array r = rect_array(p);
		for (int64_t j = 0; j < 4; j++) {
			row.push_back(r[j]);
		}
		row.push_back(pget(p, "terraintype", Variant()));
		row.push_back(pget(p, "shapetype", (int64_t)0));
		row.push_back(pget(p, "z", (int64_t)0));
		rows.push_back(row);
	}
	return gen::digest(py::sorted(rows));
}

// eff_run/generator.closure: undirected dependency closure
std::set<int64_t> closure(const Dictionary &objects, const Dictionary &creators, const std::set<int64_t> &seeds, std::string *error) {
	std::set<int64_t> result = seeds, all;
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		all.insert(py::to_int(ids[i]));
	}
	bool changed = true;
	while (changed) {
		changed = false;
		for (int64_t i = 0; i < ids.size(); i++) {
			int64_t oid = py::to_int(ids[i]);
			std::vector<int64_t> found;
			refs(objects[ids[i]], found);
			std::set<int64_t> links(found.begin(), found.end());
			if (creators.has(oid) && py::truthy(creators[oid])) {
				links.insert(py::to_int(creators[oid]));
			}
			bool touches_result = result.count(oid) > 0;
			for (int64_t l : links) {
				touches_result = touches_result || result.count(l) > 0;
			}
			if (!touches_result) {
				continue;
			}
			links.insert(oid);
			for (int64_t l : links) {
				if (!all.count(l)) {
					*error = "EFF missing object in dependency closure";
					return result;
				}
			}
			for (int64_t l : links) {
				if (!result.count(l)) {
					result.insert(l);
					changed = true;
				}
			}
		}
	}
	return result;
}

// eff_run/generator.placement_check
std::string placement_check(const Dictionary &room, const Dictionary &slot, const Dictionary &module, int64_t dx, int64_t dy, std::string *error) {
	Dictionary objects = room["objects"];
	Array remove_list = slot["remove_ids"];
	std::set<int64_t> remove;
	for (int64_t i = 0; i < remove_list.size(); i++) {
		remove.insert(py::to_int(remove_list[i]));
	}
	// protected(room)
	std::set<int64_t> ids;
	Dictionary links = room["links"];
	Array lk = links.keys();
	for (int64_t i = 0; i < lk.size(); i++) {
		ids.insert(py::to_int(lk[i]));
	}
	Dictionary switches = pget(room, "switches", Dictionary());
	Array sk = switches.keys();
	for (int64_t i = 0; i < sk.size(); i++) {
		ids.insert(py::to_int(sk[i]));
	}
	Dictionary metadata = room["metadata"];
	ids.insert(py::to_int(metadata["spawn_marker_id"]));
	ids.insert(py::to_int(metadata["original_spawn_objid"]));
	const double padding = 512 * 256;
	std::vector<R> areas;
	for (int64_t oid : ids) {
		R r = rect(objects[oid]);
		areas.push_back({ r.x - padding, r.y - padding, r.w + 2 * padding, r.h + 2 * padding });
	}
	Dictionary entries = room["entries"];
	Array ek = entries.keys();
	for (int64_t i = 0; i < ek.size(); i++) {
		Array point = entries[ek[i]];
		areas.push_back({ n(point[0]) - padding, n(point[1]) - padding, 60 * 256 + 2 * padding, 84 * 256 + 2 * padding });
	}
	for (int64_t r : remove) {
		if (ids.count(r)) {
			return "protected-reference";
		}
	}
	if (closure(objects, pget(room, "creators", Dictionary()), remove, error) != remove) {
		return "reference-closure";
	}
	Dictionary original = objects[py::to_int(slot["support_id"])];
	Dictionary donor = ((Dictionary)module["objects"])[py::to_str(module["support_id"])];
	R o = rect(original), d = rect(donor);
	R now{ d.x + dx, d.y + dy, d.w, d.h };
	if (!(pget(donor, "vid", Variant()) == pget(original, "vid", Variant()) && py::eq(pget(donor, "terraintype", Variant()), pget(original, "terraintype", Variant())) &&
				py::eq(pget(donor, "shapetype", (int64_t)0), pget(original, "shapetype", (int64_t)0)) && d.h == o.h)) {
		return "material-or-plane";
	}
	if (now.y != o.y || now.x > o.x || now.x + now.w < o.x + o.w || now.w <= o.w) {
		return "old-standing-interval";
	}
	bool any = false;
	double b0 = 0, b1 = 0, b2 = 0, b3 = 0;
	Array oids = objects.keys();
	for (int64_t i = 0; i < oids.size(); i++) {
		Dictionary p = objects[oids[i]];
		if (!terrain(p) || !py::truthy(pget(p, "boundsworld", true))) {
			continue;
		}
		R q = rect(p);
		if (!any) {
			b0 = q.x;
			b1 = q.y;
			b2 = q.x + q.w;
			b3 = q.y + q.h;
			any = true;
		} else {
			b0 = std::min(b0, q.x);
			b1 = std::min(b1, q.y);
			b2 = std::max(b2, q.x + q.w);
			b3 = std::max(b3, q.y + q.h);
		}
	}
	if (now.x < b0 || now.y < b1 || now.x + now.w > b2 || now.y + now.h > b3) {
		return "native-camera-boundary";
	}
	for (const R &a : areas) {
		if (overlap(now, a)) {
			return "protected-anchor-corridor";
		}
	}
	for (int64_t i = 0; i < oids.size(); i++) {
		int64_t oid = py::to_int(oids[i]);
		Dictionary p = objects[oids[i]];
		if (remove.count(oid) || !terrain(p)) {
			continue;
		}
		R q = rect(p);
		if (touches(now, q) && !touches(o, q)) {
			return "new-native-terrain-contact";
		}
		if (overlap(now, q) && !overlap(o, q)) {
			return "new-terrain-overlap";
		}
	}
	Dictionary mobjects = module["objects"];
	Array mk = mobjects.keys();
	for (int64_t i = 0; i < mk.size(); i++) {
		Dictionary p = mobjects[mk[i]];
		if (py::to_int(mk[i]) == py::to_int(module["support_id"]) || !py::truthy(pget(p, "vid", Variant())) || !py::truthy(pget(p, "hitpoints", (int64_t)0))) {
			continue;
		}
		R r = rect(p);
		R body{ r.x + dx, r.y + dy, r.w, r.h };
		for (int64_t j = 0; j < oids.size(); j++) {
			if (remove.count(py::to_int(oids[j]))) {
				continue;
			}
			Dictionary q = objects[oids[j]];
			if (solid(q) && overlap(body, rect(q))) {
				return "native-family-body-overlap";
			}
		}
	}
	return "";
}

// ---------------------------------------------------------------- generators

class ModuleGenerator {
public:
	Dictionary pool;
	Dictionary component_versions;

	bool load(Archive &archive, std::string *error) {
		pool = archive.json(ROOT + "modules/pool.json");
		Dictionary rest = pool.duplicate(false);
		rest.erase("content_version");
		if (py::str(gen::digest(rest)) != (String)pool["content_version"]) {
			*error = "EFF module pool fingerprint mismatch";
			return false;
		}
		component_versions["pool"] = pool["content_version"];
		component_versions["generator"] = py::str(gen::sha256_file(archive, "localserver/maps/eff_run/generator.py"));
		component_versions["scene_adapter"] = py::str(gen::sha256_file(archive, "localserver/maps/eff_run/scene.py"));
		return true;
	}

	Dictionary generate(const Dictionary &source, int64_t seed, std::string *error) {
		Dictionary room = py::deepcopy(source);
		String role = room["role"];
		Dictionary components = component_versions.duplicate(false);
		components["source_recipe"] = py::str(source_signature(room));
		String content_version = py::str(gen::digest(components));
		Dictionary metadata = room["metadata"];
		if (role == "rock_ascent" || role == "mid" || role == "boss") {
			Dictionary g;
			g["mode"] = role == "rock_ascent" ? "protected-fixed-mode" : "protected-fixed-encounter";
			g["geometry_changed"] = false;
			g["content_version"] = content_version;
			g["component_versions"] = components;
			g["pool_version"] = pool["content_version"];
			metadata["generation"] = g;
			return room;
		}
		if (py::str(source_signature(room)) != (String)((Dictionary)pool["source_signatures"])[role]) {
			*error = "EFF native source recipe changed: " + py::utf8(role);
			return room;
		}
		std::string before = geometry_sha(room["objects"]);
		PyRandom rng;
		rng.seed_bytes("eff-native-support-v1:" + py::utf8(role) + ":" + std::to_string(seed & 0xffffffffLL));
		Array slots = ((Dictionary)pool["slots"]).get(role, Array()).duplicate(false);
		std::vector<int64_t> order((size_t)slots.size());
		for (size_t i = 0; i < order.size(); i++) {
			order[i] = (int64_t)i;
		}
		rng.shuffle(order);
		std::set<int64_t> used;
		Array changes, rejections;
		std::vector<R> envelopes, extensions;
		Dictionary objects = room["objects"];
		Dictionary creators = room["creators"];
		for (int64_t si : order) {
			Dictionary slot = slots[si];
			if (changes.size() >= 4) {
				break;
			}
			Array remove_ids = slot["remove_ids"];
			bool clash = false;
			for (int64_t i = 0; i < remove_ids.size(); i++) {
				clash = clash || used.count(py::to_int(remove_ids[i]));
			}
			if (clash) {
				continue;
			}
			if (!changes.is_empty() && rng.random() < .35) {
				continue;
			}
			Array choices = slot["choices"];
			std::vector<int64_t> corder((size_t)choices.size());
			for (size_t i = 0; i < corder.size(); i++) {
				corder[i] = (int64_t)i;
			}
			rng.shuffle(corder);
			for (int64_t ci : corder) {
				Dictionary choice = choices[ci];
				Dictionary module = ((Dictionary)pool["modules"])[choice["module"]];
				Array translation = choice["translation_mp"];
				int64_t dx = py::to_int(translation[0]), dy = py::to_int(translation[1]);
				std::string reason = placement_check(room, slot, module, dx, dy, error);
				if (!error->empty()) {
					return room;
				}
				R o = rect(objects[py::to_int(slot["support_id"])]);
				R d = rect(((Dictionary)module["objects"])[py::to_str(module["support_id"])]);
				double nx = d.x + dx, ny = d.y + dy, nw = d.w, nh = d.h;
				std::vector<R> extra;
				if (nx < o.x) {
					extra.push_back({ nx, ny, o.x - nx, nh });
				}
				if (nx + nw > o.x + o.w) {
					extra.push_back({ o.x + o.w, ny, nx + nw - o.x - o.w, nh });
				}
				Array planned = ((Dictionary)choice["proof"])["witness_envelopes_mp"];
				std::vector<R> planned_r;
				for (int64_t i = 0; i < planned.size(); i++) {
					Array e = planned[i];
					planned_r.push_back({ n(e[0]), n(e[1]), n(e[2]), n(e[3]) });
				}
				if (reason.empty()) {
					bool hit = false;
					for (const R &e : extra) {
						for (const R &b : envelopes) {
							hit = hit || overlap(e, b);
						}
					}
					for (const R &e : extensions) {
						for (const R &b : planned_r) {
							hit = hit || overlap(e, b);
						}
					}
					if (hit) {
						reason = "combined-directed-witness-overlap";
					}
				}
				if (!reason.empty()) {
					Dictionary rejection;
					rejection["support"] = slot["support_id"];
					rejection["module"] = choice["module"];
					rejection["reason"] = py::str(reason);
					rejections.push_back(rejection);
					continue;
				}
				int64_t start = max_id(objects) + 1000;
				Dictionary mobjects = module["objects"];
				std::vector<int64_t> keys;
				Array mk = mobjects.keys();
				for (int64_t i = 0; i < mk.size(); i++) {
					keys.push_back(py::to_int(mk[i]));
				}
				std::sort(keys.begin(), keys.end());
				std::map<int64_t, int64_t> mapping;
				Dictionary mapping_out;
				Array added;
				for (size_t i = 0; i < keys.size(); i++) {
					mapping[keys[i]] = start + (int64_t)i + 1;
					mapping_out[keys[i]] = start + (int64_t)i + 1;
					added.push_back(start + (int64_t)i + 1);
				}
				for (int64_t i = 0; i < remove_ids.size(); i++) {
					objects.erase(py::to_int(remove_ids[i]));
					creators.erase(py::to_int(remove_ids[i]));
				}
				for (int64_t i = 0; i < mk.size(); i++) {
					objects[mapping[py::to_int(mk[i])]] = relocate(mobjects[mk[i]], dx, dy, mapping, error);
				}
				Dictionary mcreators = pget(module, "creators", Dictionary());
				Array ck = mcreators.keys();
				for (int64_t i = 0; i < ck.size(); i++) {
					creators[mapping[py::to_int(ck[i])]] = mapping[py::to_int(mcreators[ck[i]])];
				}
				for (int64_t i = 0; i < remove_ids.size(); i++) {
					used.insert(py::to_int(remove_ids[i]));
				}
				extensions.insert(extensions.end(), extra.begin(), extra.end());
				envelopes.insert(envelopes.end(), planned_r.begin(), planned_r.end());
				Dictionary change;
				change["support"] = slot["support_id"];
				change["module"] = choice["module"];
				change["removed_ids"] = remove_ids;
				change["added_ids"] = added;
				change["id_mapping"] = mapping_out;
				Array t;
				t.push_back(dx);
				t.push_back(dy);
				change["translation_mp"] = t;
				change["proof"] = choice["proof"];
				changes.push_back(change);
				break;
			}
		}
		std::string after = geometry_sha(objects);
		metadata["max_objid"] = max_id(objects);
		metadata["dynamic_id_start"] = max_id(objects) + 1000;
		Dictionary g;
		g["mode"] = "native-support-family-combination";
		g["content_version"] = content_version;
		g["component_versions"] = components;
		g["pool_version"] = pool["content_version"];
		g["seed"] = (int64_t)(seed & 0xffffffffLL);
		g["before_geometry_sha"] = py::str(before);
		g["geometry_sha"] = py::str(after);
		g["geometry_changed"] = before != after;
		g["replacements"] = changes;
		g["rejections"] = rejections;
		g["unchanged_reason"] = changes.is_empty() ? Variant("No compiled compatible complete native family for this source; original retained explicitly") : Variant();
		g["evidence"] = "D full native platform/Props and closed parent/reference family; FIT support assignment; SIM grammar/weights";
		g["limits"] = "Local retained support and directed fitted jump tests; no whole-route, dynamic combat or native four-class posterior";
		metadata["generation"] = g;
		return room;
	}
};

class ThirdGenerator {
public:
	Dictionary data;
	OrderedMap<std::string, Dictionary> modes;
	String adapter_version;

	bool load(Archive &archive, std::string *error) {
		data = archive.json(ROOT + "fixed-third/modes.json");
		Dictionary rest = data.duplicate(false);
		rest.erase("content_version");
		if (py::str(gen::digest(rest)) != (String)data["content_version"]) {
			*error = "EFF third-mode pool fingerprint mismatch";
			return false;
		}
		Array list = data["modes"];
		for (int64_t i = 0; i < list.size(); i++) {
			Dictionary m = list[i];
			modes.set(py::utf8(m["key"]), m);
		}
		adapter_version = py::str(gen::sha256_file(archive, "localserver/maps/eff_run/third_generator.py"));
		return true;
	}

	Dictionary generate(Archive &archive, const Dictionary &base, int64_t seed, std::string *error) {
		PyRandom rng;
		rng.seed_bytes("eff-fixed-third-v1:" + std::to_string(seed & 0x7fffffffLL));
		std::string mode = modes.order[(size_t)rng.choice_index((int64_t)modes.order.size())];
		Dictionary selected = *modes.find(mode);
		PackedByteArray raw = archive.read(ROOT + py::utf8(selected["recipe_file"]));
		if (py::str(sha_hex(raw)) != (String)selected["recipe_sha256"]) {
			*error = "EFF third native recipe fingerprint mismatch";
			return base;
		}
		Dictionary room = py::json_loads(raw);
		for (const char *field : { "objects", "creators", "links", "gate_pairs" }) {
			room[field] = gen::int_keys(pget(room, field, Dictionary()));
		}
		Dictionary previous = pget((Dictionary)base["metadata"], "generation", Dictionary());
		Dictionary components;
		components["ordinary_modules"] = pget(previous, "content_version", Variant());
		components["fixed_modes"] = data["content_version"];
		components["selector"] = adapter_version;
		components["native_recipe"] = selected["recipe_sha256"];
		Dictionary metadata = room["metadata"];
		Dictionary fixed;
		fixed["key"] = py::str(mode);
		fixed["source_objects"] = selected["source_objects"];
		fixed["rockspawners"] = selected["rockspawners"];
		fixed["confirmed_original"] = true;
		fixed["selection"] = "SIM deterministic equal choice; original probabilities unknown";
		fixed["initialization"] = selected["initialization"];
		fixed["source"] = py::deepcopy(selected["source"]);
		metadata["fixed_third_mode"] = fixed;
		Dictionary g;
		g["mode"] = "confirmed-fixed-mode-selection";
		g["seed"] = (int64_t)(seed & 0x7fffffffLL);
		g["fixed_mode"] = py::str(mode);
		g["mode_count"] = (int64_t)modes.size();
		g["geometry_changed"] = mode != "two-spawners";
		g["content_version"] = py::str(gen::digest(components));
		g["component_versions"] = components;
		g["evidence"] = "D complete native CW prefabs + USER original-server confirmation; selection SIM";
		g["limits"] = "Fixed third-room choice, not exploration module assembly. Oct6 late Init absent; no later rocks baked into initial room.";
		metadata["generation"] = g;
		return room;
	}
};

// fifth_generator.physical_geometry_sha
std::string physical_geometry_sha(const Dictionary &objects) {
	std::set<std::tuple<int64_t, int64_t, std::string>> cells;
	Array other;
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		if (!terrain(p)) {
			continue;
		}
		Dictionary material_props;
		Array keys = p.keys();
		for (int64_t k = 0; k < keys.size(); k++) {
			String key = keys[k];
			if (key != "xmp" && key != "ymp" && key != "wmp" && key != "hmp") {
				material_props[key] = p[key];
			}
		}
		std::string material = gen::digest(material_props);
		int64_t x = py::to_int(pget(p, "xmp")), y = py::to_int(pget(p, "ymp")), w = py::to_int(pget(p, "wmp")), h = py::to_int(pget(p, "hmp"));
		if (!py::truthy(pget(p, "shapetype", (int64_t)0)) && py::mod(x, TILE) == 0 && py::mod(y, TILE) == 0 && py::mod(w, TILE) == 0 &&
				py::mod(h, TILE) == 0) {
			for (int64_t a = py::floordiv(x, TILE); a < py::floordiv(x + w, TILE); a++) {
				for (int64_t b = py::floordiv(y, TILE); b < py::floordiv(y + h, TILE); b++) {
					cells.insert({ a, b, material });
				}
			}
		} else {
			Array row;
			row.push_back(x);
			row.push_back(y);
			row.push_back(w);
			row.push_back(h);
			row.push_back(py::str(material));
			other.push_back(row);
		}
	}
	Array cell_rows;
	for (auto &[a, b, m] : cells) {
		Array row;
		row.push_back(a);
		row.push_back(b);
		row.push_back(py::str(m));
		cell_rows.push_back(row);
	}
	Dictionary d;
	d["cells"] = cell_rows;
	d["nonrect_or_nongrid"] = py::sorted(other);
	return gen::digest(d);
}

class FifthGenerator {
public:
	Dictionary data;
	bool default_enabled = false;
	Dictionary versions;

	bool load(Archive &archive, std::string *error) {
		data = archive.json(ROOT + "fifth-modules/pool.json");
		Dictionary rest = data.duplicate(false);
		rest.erase("content_version");
		if (py::str(gen::digest(rest)) != (String)data["content_version"]) {
			*error = "Fifth pool fingerprint differs";
			return false;
		}
		Dictionary config = archive.json(ROOT + "fifth-modules/enabled.json");
		if (!py::eq(pget(config, "content_version", Variant()), data["content_version"])) {
			*error = "Fifth enabled/pool version differs";
			return false;
		}
		default_enabled = pget(config, "enabled", Variant()).get_type() == Variant::BOOL && (bool)config["enabled"];
		versions["pool"] = data["content_version"];
		versions["adapter"] = py::str(gen::sha256_file(archive, "localserver/maps/eff_run/fifth_generator.py"));
		versions["activation_config"] = py::str(gen::sha256_file(archive, ROOT + "fifth-modules/enabled.json"));
		versions["scene"] = py::str(gen::sha256_file(archive, "localserver/maps/eff_run/scene.py"));
		versions["geometry_helper"] = py::str(gen::sha256_file(archive, "localserver/maps/eff_run/generator.py"));
		return true;
	}

	static std::string signature(const Dictionary &room) {
		Dictionary world = room["world"];
		Dictionary wp = py::deepcopy(world["worldprops_"]);
		wp.erase("seed_");
		Dictionary d;
		d["worldprops"] = wp;
		Dictionary picked = pick(room, { "role", "objects", "creators", "spawn", "entries", "anchors", "links", "switches", "gate_pairs" });
		Array keys = picked.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			d[keys[i]] = picked[keys[i]];
		}
		d["entry_support"] = pget((Dictionary)room["metadata"], "entry_support", Variant());
		return gen::digest(d);
	}

	Dictionary generate(const Dictionary &source, int64_t seed_in, std::string *error);
};

// EffRunPack._set_objects (the object rows a CreateWorld would carry are
// rebuilt by initial_snapshot; only the document's shape is kept here)
void set_objects(Dictionary &room) {
	Dictionary world = room["world"];
	Dictionary state = world["worldstate_"];
	state.erase("clientworld_");
	Dictionary server = state["serverworld_"];
	server["obj_"] = Array();
	server["ownerid_"] = (int64_t)1;
	world["worldid_"] = (int64_t)2;
	Dictionary spawn;
	spawn["worldid_"] = (int64_t)1;
	spawn["objid_"] = ((Dictionary)room["metadata"])["spawn_marker_id"];
	world["spawnobj_"] = spawn;
}

Dictionary FifthGenerator::generate(const Dictionary &source, int64_t seed_in, std::string *error) {
	Dictionary original = py::deepcopy(source);
	if (source["role"] != Variant("exploration5") || py::str(signature(source)) != (String)data["source_signature"]) {
		*error = "Fifth requires exact original room5 source";
		return source;
	}
	Array allowed = data["allowed_orders"];
	int64_t seed = seed_in & 0x7fffffffLL;
	PyRandom rng;
	rng.seed_bytes("eff-fifth-path-v1:" + std::to_string(seed));
	Array order = ((Array)allowed[rng.choice_index(allowed.size())]).duplicate(false);
	Dictionary room = py::deepcopy(source);
	Dictionary objects, creators;
	Dictionary fixed = data["fixed_objects"];
	Array fk = fixed.keys();
	for (int64_t i = 0; i < fk.size(); i++) {
		objects[py::to_int(fk[i])] = py::deepcopy(fixed[fk[i]]);
	}
	Dictionary fixed_creators = data["fixed_creators"];
	Array fck = fixed_creators.keys();
	for (int64_t i = 0; i < fck.size(); i++) {
		creators[py::to_int(fck[i])] = py::to_int(fixed_creators[fck[i]]);
	}
	int64_t next_id = max_id(original["objects"]) + 1000;
	Array records, ports;
	Array region = data["region"];
	int64_t cursor = py::to_int(region[0]), foot = py::to_int(data["entry_foot_y"]);
	auto port = [&]() {
		Array p;
		p.push_back(cursor);
		p.push_back(foot);
		ports.push_back(p);
	};
	port();
	Dictionary modules = data["modules"];
	for (int64_t k = 0; k < order.size(); k++) {
		Dictionary module = modules[order[k]];
		Dictionary mobjects = module["objects"];
		Array mk = mobjects.keys();
		std::vector<int64_t> keys;
		for (int64_t i = 0; i < mk.size(); i++) {
			keys.push_back(py::to_int(mk[i]));
		}
		std::sort(keys.begin(), keys.end());
		std::map<int64_t, int64_t> mapping;
		Dictionary mapping_out;
		for (size_t i = 0; i < keys.size(); i++) {
			mapping[keys[i]] = next_id + (int64_t)i;
			mapping_out[keys[i]] = next_id + (int64_t)i;
		}
		next_id += (int64_t)keys.size();
		int64_t dx = cursor - py::to_int(module["left_x"]), dy = foot - py::to_int(module["left_foot_y"]);
		for (int64_t i = 0; i < mk.size(); i++) {
			objects[mapping[py::to_int(mk[i])]] = relocate(mobjects[mk[i]], dx, dy, mapping, error);
		}
		Dictionary mcreators = module["creators"];
		Array ck = mcreators.keys();
		for (int64_t i = 0; i < ck.size(); i++) {
			creators[mapping[py::to_int(ck[i])]] = mapping[py::to_int(mcreators[ck[i]])];
		}
		Dictionary record;
		record["module"] = order[k];
		Array t;
		t.push_back(dx);
		t.push_back(dy);
		record["translation_mp"] = t;
		record["object_id_map"] = mapping_out;
		record["source_ids"] = module["source_ids"];
		record["compiled_fragment_ids"] = module["compiled_source_ids"];
		record["object_origin"] = module["object_origin"];
		record["hive_ids"] = module["hive_ids"];
		record["npc_ids"] = module["npc_ids"];
		records.push_back(record);
		cursor += py::to_int(module["width"]);
		foot += py::to_int(module["delta_y"]);
		port();
	}
	if (cursor != py::to_int(region[1]) || foot != py::to_int(data["exit_foot_y"])) {
		*error = "Fifth sum width/dy breaks fixed exit";
		return source;
	}
	room["objects"] = objects;
	room["creators"] = creators;
	// validate / validate_parts: every allowed order is a compiled, checked
	// interface; they only ever raise
	set_objects(room);
	((Dictionary)((Dictionary)room["world"])["worldprops_"])["seed_"] = seed;
	Dictionary metadata = room["metadata"];
	metadata["runtime_seed"] = seed;
	metadata["max_objid"] = max_id(objects);
	metadata["dynamic_id_start"] = max_id(objects) + 1000;
	metadata["object_count"] = (int64_t)objects.size();
	Dictionary v = versions.duplicate(false);
	v["source_recipe"] = py::str(signature(original));
	std::string geometry = physical_geometry_sha(objects);
	Dictionary g;
	g["mode"] = "candidate-native-fifth-path-composition";
	g["seed"] = seed;
	g["order"] = order;
	g["modules"] = records;
	g["ports_mp"] = ports;
	g["geometry_sha"] = py::str(geometry);
	g["geometry_changed"] = geometry != physical_geometry_sha(original["objects"]);
	g["primitive_geometry_sha"] = py::str(geometry_sha(objects));
	g["geometry_hash_scope"] = "Actual tile occupation/material union + full triangles; partition-only source order stays unchanged";
	g["content_version"] = py::str(gen::digest(v));
	g["component_versions"] = v;
	g["pool_version"] = data["content_version"];
	g["source_object_count"] = (int64_t)((Dictionary)original["objects"]).size();
	g["tile_partition"] = data["tile_partition"];
	g["default_enabled"] = default_enabled;
	g["native_verified"] = false;
	g["manual_verification_pending"] = true;
	g["evidence"] = "D native path/Props/doors and observed internal joints; FIT32px exact-union cut and undersidehive; SIM ordering";
	g["limits"] = "Source-backed full local paths with necessary four-class body/mobility checks; dynamic combat/native tiles/normal compulsory route not yet proved";
	metadata["generation"] = g;
	room["variant"] = (String)original["variant"] + "-fifth-" + py::str(geometry.substr(0, 12));
	return room;
}

// ---------------------------------------------------------------- collar

using Cell = std::pair<int64_t, int64_t>;

std::set<Cell> cells_of(const Dictionary &p) {
	std::set<Cell> out;
	double x = n(pget(p, "xmp")), y = n(pget(p, "ymp")), w = n(pget(p, "wmp")), h = n(pget(p, "hmp"));
	if (!(w > 0 && h > 0)) {
		return out;
	}
	for (int64_t a = (int64_t)std::floor(x / TILE); a < (int64_t)std::ceil((x + w) / TILE); a++) {
		for (int64_t b = (int64_t)std::floor(y / TILE); b < (int64_t)std::ceil((y + h) / TILE); b++) {
			out.insert({ a, b });
		}
	}
	return out;
}

// wall_backing._rectangles
std::vector<std::array<int64_t, 4>> rectangles(const std::set<Cell> &cells, int64_t tile) {
	std::map<int64_t, std::vector<int64_t>> rows;
	for (auto &[x, y] : cells) {
		rows[y].push_back(x);
	}
	using Key = std::pair<int64_t, int64_t>;
	std::vector<std::pair<Key, std::array<int64_t, 4>>> active;
	std::vector<std::array<int64_t, 4>> done;
	bool has_last = false;
	int64_t last = 0;
	for (auto &[y, xs_in] : rows) {
		std::vector<int64_t> xs = xs_in;
		std::sort(xs.begin(), xs.end());
		if (has_last && y != last + 1) {
			for (auto &a : active) {
				done.push_back(a.second);
			}
			active.clear();
		}
		std::vector<std::pair<int64_t, int64_t>> runs;
		for (int64_t x : xs) {
			if (!runs.empty() && x == runs.back().second + 1) {
				runs.back().second = x;
			} else {
				runs.push_back({ x, x });
			}
		}
		std::vector<std::pair<Key, std::array<int64_t, 4>>> following;
		for (auto &[l, r] : runs) {
			Key key{ l, r };
			std::array<int64_t, 4> rect{ l, y, r - l + 1, 0 };
			for (size_t i = 0; i < active.size(); i++) {
				if (active[i].first == key) {
					rect = active[i].second;
					active.erase(active.begin() + (std::ptrdiff_t)i);
					break;
				}
			}
			rect[3] += 1;
			following.push_back({ key, rect });
		}
		for (auto &a : active) {
			done.push_back(a.second);
		}
		active = following;
		last = y;
		has_last = true;
	}
	for (auto &a : active) {
		done.push_back(a.second);
	}
	std::vector<std::array<int64_t, 4>> out;
	for (auto &r : done) {
		out.push_back({ r[0] * tile, r[1] * tile, r[2] * tile, r[3] * tile });
	}
	return out;
}

const std::set<std::string> &structure_vids() {
	static const std::set<std::string> s = { "forest.ground", "forest.underground" };
	return s;
}
const std::set<std::string> &tile_vids() {
	static const std::set<std::string> s = { "forest.ground", "forest.underground", "forest.rockspawner", "forest.ledge", "forest.sslopeu",
		"forest.sslopeg", "forest.slope", "forest.midgroundtop", "forest.midgroundmid", "forest.midgroundbot", "forest.imid", "forest.transition" };
	return s;
}

Dictionary collar_props(const String &vid, const std::array<int64_t, 4> &r) {
	Dictionary p;
	p["vid"] = vid;
	p["xmp"] = r[0];
	p["ymp"] = r[1];
	p["wmp"] = r[2];
	p["hmp"] = r[3];
	p["terraintype"] = (int64_t)1;
	p["draw"] = true;
	p["decorate"] = true;
	p["z"] = (int64_t)60;
	p["isinternal"] = false;
	p["boundsworld"] = false;
	p["invulnerable"] = true;
	p["removetype"] = (int64_t)0;
	p["knockback"] = false;
	p["noleech"] = true;
	p["lifetime"] = (int64_t)-1;
	return p;
}

// walls.collar. The frontiers' order cannot matter: no cell is reachable
// from two structure vids within the depth (MEASURED 2026-11-03,
// research/tools/collar_conflicts.py: 0 in 300 generated exploration5/boss
// rooms), so the set iteration Python uses is not reproduced.
std::pair<Dictionary, Dictionary> collar(const Dictionary &objects, const std::vector<std::pair<double, double>> &anchors, const std::set<Cell> *focus,
		std::string *error, int64_t depth = 2) {
	Dictionary result = py::deepcopy(objects);
	std::set<Cell> solid, paint, beds;
	std::map<Cell, std::string> structure;
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		std::set<Cell> c = cells_of(p);
		if (py::eq(pget(p, "terraintype", Variant()), (int64_t)1) && !py::truthy(pget(p, "move", Variant()))) {
			solid.insert(c.begin(), c.end());
		}
		std::string vid = py::utf8(py::to_str(pget(p, "vid", Variant())));
		if (pget(p, "vid", Variant()).get_type() == Variant::STRING && tile_vids().count(vid)) {
			paint.insert(c.begin(), c.end());
			if (structure_vids().count(vid)) {
				for (const Cell &point : c) {
					structure[point] = vid;
				}
			}
			if (vid == "forest.rockspawner") {
				beds.insert(c.begin(), c.end());
			}
		}
	}
	if (structure.empty()) {
		Dictionary meta;
		meta["added_ids"] = Array();
		meta["protected_air_cells"] = (int64_t)0;
		return { result, meta };
	}
	std::set<Cell> occupied = solid;
	occupied.insert(paint.begin(), paint.end());
	int64_t xmin = INT64_MAX, xmax = INT64_MIN, ymin = INT64_MAX, ymax = INT64_MIN;
	for (auto &[x, y] : occupied) {
		xmin = std::min(xmin, x);
		xmax = std::max(xmax, x);
		ymin = std::min(ymin, y);
		ymax = std::max(ymax, y);
	}
	xmin -= depth + 2;
	xmax += depth + 2;
	ymin -= depth + 2;
	ymax += depth + 2;
	std::set<Cell> protected_cells;
	std::deque<Cell> queue;
	for (auto &[x, y] : anchors) {
		Cell point{ (int64_t)std::floor(x / TILE), (int64_t)std::floor(y / TILE) };
		if (!solid.count(point) && !protected_cells.count(point)) {
			protected_cells.insert(point);
			queue.push_back(point);
		}
	}
	if (queue.empty()) {
		*error = "EFF collar requires an anchor in native free air";
		return { result, Dictionary() };
	}
	while (!queue.empty()) {
		auto [x, y] = queue.front();
		queue.pop_front();
		for (Cell point : { Cell{ x - 1, y }, Cell{ x + 1, y }, Cell{ x, y - 1 }, Cell{ x, y + 1 } }) {
			if (xmin <= point.first && point.first <= xmax && ymin <= point.second && point.second <= ymax && !solid.count(point) &&
					!protected_cells.count(point)) {
				protected_cells.insert(point);
				queue.push_back(point);
			}
		}
	}
	std::map<Cell, std::string> assigned = structure;
	for (const Cell &point : beds) {
		assigned[point] = "forest.ground";
	}
	std::map<Cell, std::string> frontier;
	if (focus == nullptr) {
		frontier = assigned;
	} else {
		for (const Cell &point : *focus) {
			auto f = assigned.find(point);
			if (f != assigned.end()) {
				frontier[point] = f->second;
			}
		}
	}
	std::map<Cell, std::string> added;
	for (int64_t round = 0; round < depth; round++) {
		std::map<Cell, std::string> following;
		for (auto &[cell, vid] : frontier) {
			for (int64_t dx = -1; dx <= 1; dx++) {
				for (int64_t dy = -1; dy <= 1; dy++) {
					Cell point{ cell.first + dx, cell.second + dy };
					if (assigned.count(point) || paint.count(point) || protected_cells.count(point) ||
							!(xmin <= point.first && point.first <= xmax && ymin <= point.second && point.second <= ymax)) {
						continue;
					}
					following[point] = vid;
				}
			}
		}
		for (auto &f : following) {
			assigned[f.first] = f.second;
			added[f.first] = f.second;
		}
		frontier = following;
	}
	std::set<Cell> overlay;
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		if (pget(p, "vid", Variant()) != Variant("forest.rockspawner")) {
			continue;
		}
		std::set<Cell> c = cells_of(p);
		if (c.empty()) {
			continue;
		}
		int64_t left = INT64_MAX, right = INT64_MIN;
		for (auto &[x, y] : c) {
			left = std::min(left, x);
			right = std::max(right, x);
		}
		for (auto &point : c) {
			if (point.first == left || point.first == right) {
				overlay.insert(point);
			}
		}
	}
	int64_t oid = (result.is_empty() ? 0 : max_id(result)) + 1;
	Array all_ids, deep_ids, overlay_ids;
	std::set<std::string> vids;
	for (auto &a : added) {
		vids.insert(a.second);
	}
	for (const std::string &vid : vids) {
		std::set<Cell> mine;
		for (auto &a : added) {
			if (a.second == vid) {
				mine.insert(a.first);
			}
		}
		for (auto &r : rectangles(mine, TILE)) {
			result[oid] = collar_props(py::str(vid), r);
			all_ids.push_back(oid);
			deep_ids.push_back(oid);
			oid++;
		}
	}
	for (auto &r : rectangles(overlay, TILE)) {
		result[oid] = collar_props("forest.ground", r);
		all_ids.push_back(oid);
		overlay_ids.push_back(oid);
		oid++;
	}
	bool within = true;
	for (const Cell &c : overlay) {
		within = within && beds.count(c);
	}
	Dictionary meta;
	meta["policy"] = "SIM native Forest two-cell closed-deep-side collar; no play-facing source change";
	meta["tile_size_mp"] = TILE;
	meta["depth_tiles"] = depth;
	meta["added_ids"] = all_ids;
	meta["added_cells"] = (int64_t)added.size();
	meta["protected_air_cells"] = (int64_t)protected_cells.size();
	meta["source_visible_cells"] = (int64_t)paint.size();
	if (focus != nullptr) {
		Array f;
		for (const Cell &c : *focus) {
			Array pair;
			pair.push_back(c.first);
			pair.push_back(c.second);
			f.push_back(pair);
		}
		meta["focus_cells"] = f;
	} else {
		meta["focus_cells"] = Variant();
	}
	meta["original_properties_preserved"] = true;
	meta["original_tile_cells_overlaid"] = (int64_t)overlay.size();
	meta["deep_collar_ids"] = deep_ids;
	meta["bed_overlay_ids"] = overlay_ids;
	meta["bed_overlay_cells"] = (int64_t)overlay.size();
	meta["bed_overlay_physical_union_unchanged"] = within;
	meta["boundsworld"] = false;
	meta["free_space_flood_is_not_jump_proof"] = true;
	return { result, meta };
}

} // namespace

// ---------------------------------------------------------------- arenas

Dictionary ForestPack::props(const String &vid) const { return py::deepcopy(dynamic_templates[vid]); }

namespace {

// fireforest/scene.generate
struct ArenaBuilder {
	PyRandom rng, profile_rng;
	bool strips = false;
	Dictionary assets;
	Dictionary templates;
	int64_t next_id = 100;

	static Array arr(std::initializer_list<Variant> values) {
		Array a;
		for (const Variant &v : values) {
			a.push_back(v);
		}
		return a;
	}
	static int64_t mp(const Variant &v) { return py::round(n(v) * 256); }

	// put(vid, rect, **props): props in their keyword order
	int64_t put(const String &vid, const Array &r, const std::vector<std::pair<const char *, Variant>> &props) {
		Dictionary p = py::deepcopy(assets.get(vid, Dictionary()));
		for (const char *k : { "move", "animprops", "posetime", "prevpose" }) {
			p.erase(k);
		}
		p["vid"] = vid;
		p["xmp"] = mp(r[0]);
		p["ymp"] = mp(r[1]);
		p["wmp"] = mp(r[2]);
		p["hmp"] = mp(r[3]);
		for (auto &kv : props) {
			p[kv.first] = kv.second;
		}
		templates[String::num_int64(next_id)] = p;
		next_id += 1;
		return next_id - 1;
	}
	int64_t wall(const Array &r, const String &vid = "forest.ground") {
		return put(vid, r, { { "terraintype", (int64_t)1 }, { "isinternal", false }, { "boundsworld", true }, { "draw", true },
						{ "decorate", true }, { "z", (int64_t)60 }, { "ownertype", (int64_t)0 }, { "hitpoints", (int64_t)-1 },
						{ "damage", (int64_t)0 }, { "hitboxdamage", (int64_t)0 } });
	}
	int64_t portal(const Array &r) { return put("lobbyportal", r, { { "interact", (int64_t)0 } }); }

	static Array rect_px(const Dictionary &p) {
		return arr({ n(pget(p, "xmp")) / 256, n(pget(p, "ymp")) / 256, n(pget(p, "wmp")) / 256, n(pget(p, "hmp")) / 256 });
	}

	template <typename T>
	T pick(const std::vector<T> &values) { return values[(size_t)rng.choice_index((int64_t)values.size())]; }
	template <typename T>
	T pick_profile(const std::vector<T> &values) { return values[(size_t)profile_rng.choice_index((int64_t)values.size())]; }

	Dictionary mid() {
		bool underground = rng.random() < .5;
		String vid = underground ? "forest.underground" : "forest.ground";
		int64_t right = 1888, bottom = 1440;
		int64_t entrance = pick<int64_t>({ 832, 864, 896 });
		int64_t approach_base = entrance - pick<int64_t>({ 64, 96, 128 });
		int64_t boss_top = approach_base - 128;
		int64_t cliff_x = pick<int64_t>({ 1344, 1376, 1408 });
		Array floor;
		for (int64_t i = 0; i < 19; i++) {
			int64_t x = 224 + i * 64;
			if (x >= cliff_x) {
				break;
			}
			int64_t y;
			if (i < 3) {
				y = entrance;
			} else if (i < 12) {
				y = entrance + 32 * py::round(2 * std::sin((double)(i - 3) / 9 * 3.141592653589793));
				y += pick<int64_t>({ 0, 0, 32 });
			} else {
				double f = std::min(1.0, (double)(i - 11) / 4);
				y = entrance - py::round((double)(entrance - approach_base) * f / 32) * 32;
			}
			Array row = arr({ x, y, std::min((int64_t)64, cliff_x - x), bottom - y });
			floor.push_back(row);
			wall(row, vid);
		}
		Array plateau = arr({ cliff_x, boss_top, right - cliff_x, bottom - boss_top });
		wall(plateau, vid);
		wall(arr({ 192, -448, 32, bottom + 448 }), vid);
		wall(arr({ right, -448, 32, bottom + 448 }), vid);
		if (underground) {
			for (int64_t i = 0; i < 27; i++) {
				int64_t y = 64 - py::round(192 * std::sin((double)i / 26 * 3.141592653589793) / 32) * 32;
				wall(arr({ 192 + i * 64, -480, 64, y + 480 }), vid);
			}
		} else {
			wall(arr({ 192, -480, right - 192 + 32, 32 }), vid);
		}
		int64_t boss = put("forest.egoblinmaster", arr({ cliff_x - 32, boss_top - 160, 256, 160 }),
				{ { "pose", (int64_t)1 }, { "hitpoints", (int64_t)1000 }, { "removetype", (int64_t)0 } });
		int64_t spawn = put("", arr({ 400, entrance, 0, 0 }), { { "spawn", true }, { "draw", false } });
		put(underground ? "forest.ucloseddoor" : "forest.closeddoor", arr({ 224, entrance - 200, 200, 200 }), { { "facing", (int64_t)180 } });
		int64_t gate = put("forest.vgate288", arr({ 1632, boss_top - 288, 32, 288 }), { { "terraintype", (int64_t)1 }, { "z", (int64_t)61 } });
		Array exit_roof = arr({ 1632, -480, right + 32 - 1632, boss_top - 288 + 480 });
		wall(exit_roof, vid);
		int64_t exit_id = portal(arr({ 1776, boss_top - 160, 110, 160 }));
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
		scene["bounds"] = arr({ 192, -480, 1728, 1920 });
		scene["floor_steps"] = floor;
		scene["pillars"] = Array();
		scene["exit_roof"] = exit_roof;
		scene["plateau"] = plateau;
		Dictionary cliff;
		cliff["x"] = cliff_x;
		cliff["top"] = boss_top;
		cliff["base"] = ((Array)floor[floor.size() - 1])[1];
		scene["cliff"] = cliff;
		return scene;
	}

	std::map<std::pair<int64_t, int64_t>, bool> finish_cache;
	std::map<int64_t, int64_t> high_tops;
	const std::vector<int64_t> heights = { 480, 576, 608, 672, 704, 736, 832, 896, 960, 1024, 1088, 1248 };
	bool can_finish(int64_t index, bool has_previous, int64_t previous) {
		if (index == 4) {
			return true;
		}
		auto key = std::make_pair(index, has_previous ? previous : INT64_MIN);
		auto f = finish_cache.find(key);
		if (f != finish_cache.end()) {
			return f->second;
		}
		std::vector<int64_t> choices = high_tops.count(index) ? std::vector<int64_t>{ high_tops[index] } : heights;
		bool any = false;
		for (int64_t y : choices) {
			if ((!has_previous || std::llabs(y - previous) <= 320) && can_finish(index + 1, true, y)) {
				any = true;
				break;
			}
		}
		finish_cache[key] = any;
		return any;
	}

	Array spawner_ids, profiles;
	void spawner(const Array &r) {
		spawner_ids.push_back(put("forest.rockspawner", r, { { "terraintype", (int64_t)1 }, { "decorate", false }, { "isinternal", false },
															{ "boundsworld", true }, { "draw", true }, { "z", (int64_t)60 } }));
		wall(arr({ r[0], py::to_int(r[1]) + py::to_int(r[3]), r[2], 32 }));
	}
	void column_segment(int64_t px, int64_t py_, int64_t pw, int64_t end) {
		std::vector<std::array<int64_t, 4>> rows;
		int64_t left_inset = pick_profile<int64_t>({ 0, 0, 32 }), right_inset = pick_profile<int64_t>({ 0, 0, 32 });
		int64_t remaining_l = pick_profile<int64_t>({ 64, 96, 128, 160 });
		int64_t remaining_r = pick_profile<int64_t>({ 64, 96, 128, 160 });
		for (int64_t cy = py_; cy < end; cy += 32) {
			int64_t li, ri;
			if (cy == py_ || cy == end - 32) {
				li = ri = 0;
			} else {
				if (remaining_l <= 0) {
					left_inset = left_inset == 0 ? 32 : pick_profile<int64_t>({ 0, 0, 0, 0, 0, 64 });
					remaining_l = pick_profile<int64_t>({ 64, 96, 128, 160 });
				}
				if (remaining_r <= 0) {
					right_inset = right_inset == 0 ? 32 : pick_profile<int64_t>({ 0, 0, 0, 0, 0, 64 });
					remaining_r = pick_profile<int64_t>({ 64, 96, 128, 160 });
				}
				li = left_inset;
				ri = right_inset;
				if (li + ri > pw - 96) {
					ri = std::max((int64_t)0, pw - 96 - li);
				}
				remaining_l -= 32;
				remaining_r -= 32;
			}
			rows.push_back({ px + li, cy, pw - li - ri, 32 });
		}
		std::vector<std::array<int64_t, 4>> rects;
		for (auto &row : rows) {
			if (!rects.empty() && row[0] == rects.back()[0] && row[2] == rects.back()[2] && row[1] == rects.back()[1] + rects.back()[3]) {
				rects.back()[3] += 32;
			} else {
				rects.push_back(row);
			}
		}
		Array solids;
		for (auto &r : rects) {
			Array a = arr({ r[0], r[1], r[2], r[3] });
			wall(a);
			solids.push_back(a);
		}
		Dictionary profile;
		profile["bounds"] = arr({ px, py_, pw, end - py_ });
		profile["solids"] = solids;
		profiles.push_back(profile);
	}

	Dictionary boss() {
		int64_t left = -128, bottom = 1504;
		int64_t x = 512;
		std::vector<std::array<int64_t, 3>> tops;
		Array flats;
		std::vector<int64_t> sample = rng.sample_indices(4, 2);
		for (int64_t i : sample) {
			high_tops[i] = pick<int64_t>({ 480, 576, 608 });
		}
		bool has_previous = false;
		int64_t previous = 0;
		for (int64_t i = 0; i < 4; i++) {
			std::vector<int64_t> options;
			for (int64_t y : heights) {
				if ((!has_previous || std::llabs(y - previous) <= 320) && can_finish(i + 1, true, y)) {
					options.push_back(y);
				}
			}
			int64_t y = high_tops.count(i) ? high_tops[i] : pick(options);
			previous = y;
			has_previous = true;
			tops.push_back({ x, y, 192 });
			x += 192 + pick<int64_t>({ 192, 224, 256 });
		}
		std::vector<int64_t> perch_options;
		for (int64_t y : { 608, 704, 832, 960, 1088 }) {
			if (std::llabs(y - previous) <= 320) {
				perch_options.push_back(y);
			}
		}
		std::array<int64_t, 3> perch{ x, pick(perch_options), 192 };
		int64_t right = x + 576;
		wall(arr({ -160, -1600, 32, bottom + 1632 }));
		wall(arr({ -160, -1632, right + 352, 32 }));
		wall(arr({ -128, 768, 352, bottom + 32 - 768 }));
		int64_t spawn = put("", arr({ 100, 768, 0, 0 }), { { "spawn", true }, { "draw", false } });
		put("forest.bossgateclosed", arr({ -128, 383, 240, 385 }), { { "facing", (int64_t)180 } });
		int64_t last = 224;
		std::vector<std::array<int64_t, 3>> supports = tops;
		supports.push_back(perch);
		for (auto &[px, py_, pw] : supports) {
			Array flat = arr({ last, 1408, px - last, 96 });
			flats.push_back(flat);
			spawner(flat);
			bool cut = py_ <= 1024 && rng.random() < .45;
			if (cut) {
				int64_t gap_top = py_ + 128;
				int64_t gap_bottom = std::min((int64_t)1280, gap_top + pick<int64_t>({ 192, 256 }));
				column_segment(px, py_, pw, gap_top);
				column_segment(px, gap_bottom, pw, bottom + 32);
				wall(arr({ px, gap_top - 32, pw, 32 }), "forest.underground");
				wall(arr({ px, gap_bottom, pw, 32 }), "forest.underground");
				int64_t height = gap_bottom - gap_top;
				int64_t top_height = std::min((int64_t)64, height - 96);
				put("forest.midgroundtop", arr({ px, gap_top, pw, top_height }), { { "draw", true }, { "terraintype", (int64_t)0 }, { "z", (int64_t)100 } });
				put("forest.midgroundmid", arr({ px, gap_top + top_height, pw, height - top_height - 64 }),
						{ { "draw", true }, { "terraintype", (int64_t)0 }, { "z", (int64_t)100 } });
				put("forest.midgroundbot", arr({ px, gap_bottom - 64, pw, 64 }), { { "draw", true }, { "terraintype", (int64_t)0 }, { "z", (int64_t)100 } });
			} else {
				column_segment(px, py_, pw, bottom + 32);
			}
			last = px + pw;
		}
		Array exit_bay = arr({ last, 1408, right - last, 96 });
		spawner(exit_bay);
		wall(arr({ right, 512, 32, bottom + 32 - 512 }));
		wall(arr({ right, -1600, 32, 1824 }));
		wall(arr({ right + 32, 192, 576, 32 }));
		wall(arr({ right + 32, 512, 576, 1024 }));
		wall(arr({ right + 608, 192, 32, 352 }));
		int64_t gate = put("forest.vgate288", arr({ right, 224, 32, 288 }), { { "terraintype", (int64_t)1 }, { "z", (int64_t)61 } });
		int64_t exit_id = portal(arr({ right + 384, 352, 110, 160 }));
		int64_t index = pick<int64_t>({ 3, 4 });
		auto [bx, by, bw] = supports[(size_t)index];
		int64_t boss_id = put("forest.goblinmother", arr({ bx - 64, by - 320, 320, 320 }),
				{ { "pose", (int64_t)4 }, { "hitpoints", (int64_t)1000 }, { "armor", (int64_t)50 }, { "removetype", (int64_t)0 } });
		Array pillars, central, tall;
		for (auto &s : supports) {
			pillars.push_back(arr({ s[0], s[1], s[2] }));
		}
		for (size_t i = 0; i < tops.size(); i++) {
			central.push_back(arr({ tops[i][0], tops[i][1], tops[i][2] }));
			if (1408 - tops[i][1] >= 800) {
				tall.push_back((int64_t)i);
			}
		}
		Dictionary scene;
		scene["boss_id"] = boss_id;
		scene["spawn_id"] = spawn;
		scene["gate_id"] = gate;
		scene["portal_id"] = exit_id;
		scene["left"] = left;
		scene["right"] = right;
		scene["floor"] = bottom;
		scene["kind"] = "boss";
		scene["pillars"] = pillars;
		scene["central_pillars"] = central;
		scene["flats"] = flats;
		scene["boss_pillar"] = index;
		scene["tall_pillar_indices"] = tall;
		scene["tall_pillar_min_height"] = (int64_t)800;
		scene["bounds"] = arr({ -160, -1632, right + 800, 3168 });
		scene["column_profiles"] = profiles;
		scene["spawner_ids"] = spawner_ids;
		Array regions = flats.duplicate(false);
		regions.push_back(exit_bay);
		scene["spawn_regions"] = regions;
		return scene;
	}

	void finish(Dictionary &scene) {
		Array collision;
		Array keys = templates.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = templates[keys[i]];
			if (solid(p)) {
				collision.push_back(rect_px(p));
			}
		}
		scene["collision_solids"] = collision;
		std::vector<String> terrain_ids;
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = templates[keys[i]];
			Variant vid = pget(p, "vid", Variant());
			if (vid == Variant("forest.ground") || vid == Variant("forest.underground")) {
				terrain_ids.push_back(keys[i]);
			}
		}
		Array solid_ids;
		for (const String &k : terrain_ids) {
			solid_ids.push_back(put("", rect_px(templates[k]), { { "terraintype", (int64_t)1 }, { "shapetype", (int64_t)0 }, { "draw", false },
																{ "decorate", false }, { "isinternal", false }, { "boundsworld", false },
																{ "ownertype", (int64_t)0 }, { "hitpoints", (int64_t)-1 } }));
		}
		scene["solid_ids"] = solid_ids;
		std::map<Cell, String> cells;
		auto cell_range = [](double v) { return py::round(v / 32); };
		for (const String &k : terrain_ids) {
			Dictionary p = templates[k];
			Array r = rect_px(p);
			double x = n(r[0]), y = n(r[1]), w = n(r[2]), h = n(r[3]);
			for (int64_t tx = cell_range(x); tx < cell_range(x + w); tx++) {
				for (int64_t ty = cell_range(y); ty < cell_range(y + h); ty++) {
					cells[{ tx, ty }] = p["vid"];
				}
			}
		}
		std::set<Cell> occupied;
		for (auto &c : cells) {
			occupied.insert(c.first);
		}
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = templates[keys[i]];
			if (pget(p, "vid", Variant()) == Variant("forest.rockspawner")) {
				Array r = rect_px(p);
				double x = n(r[0]), y = n(r[1]), w = n(r[2]), h = n(r[3]);
				for (int64_t tx = cell_range(x); tx < cell_range(x + w); tx++) {
					for (int64_t ty = cell_range(y); ty < cell_range(y + h); ty++) {
						occupied.insert({ tx, ty });
					}
				}
			}
		}
		std::map<Cell, String> edge;
		for (auto &[cell, vid] : cells) {
			bool open = false;
			for (int64_t dx = -1; dx <= 1 && !open; dx++) {
				for (int64_t dy = -1; dy <= 1 && !open; dy++) {
					if ((dx || dy) && !occupied.count({ cell.first + dx, cell.second + dy })) {
						open = true;
					}
				}
			}
			if (open) {
				edge[cell] = vid;
			}
		}
		for (const String &k : terrain_ids) {
			templates.erase(k);
		}
		std::set<int64_t> rows;
		for (auto &e : edge) {
			rows.insert(e.first.second);
		}
		// In game only (retail_floors; the worker transcripts never send it):
		// MEASURED (research/docs/references/eff_enemy_20261021, room-0008 of
		// each run) retail's boss arena carries 102-131 terrain strips where
		// this shell gave 480-510 pieces, almost all single 32 px cells
		// stacked down every vertical edge. Runs of the same span and vid in
		// consecutive rows become one strip: the same cells, so the same
		// collision and art (research/docs/FULL_RUN_IMPROVEMENTS_2026-11-09.md).
		struct Run {
			int64_t first, last, top, height;
			String vid;
		};
		std::vector<Run> open_runs, merged;
		for (int64_t ty : rows) {
			std::vector<int64_t> xs;
			for (auto &e : edge) {
				if (e.first.second == ty) {
					xs.push_back(e.first.first);
				}
			}
			std::sort(xs.begin(), xs.end());
			std::vector<Run> row_runs;
			size_t i = 0;
			while (i < xs.size()) {
				int64_t first = xs[i], last = xs[i];
				String vid = edge[{ first, ty }];
				i++;
				while (i < xs.size() && xs[i] == last + 1 && edge[{ xs[i], ty }] == vid) {
					last = xs[i];
					i++;
				}
				if (!strips) {
					wall(arr({ first * 32, ty * 32, (last - first + 1) * 32, 32 }), vid);
					continue;
				}
				row_runs.push_back({ first, last, ty, 1, vid });
			}
			if (!strips) {
				continue;
			}
			std::vector<Run> following;
			for (Run &run : row_runs) {
				bool extended = false;
				for (size_t j = 0; j < open_runs.size(); j++) {
					Run &o = open_runs[j];
					if (o.first == run.first && o.last == run.last && o.vid == run.vid && o.top + o.height == ty) {
						o.height += 1;
						following.push_back(o);
						open_runs.erase(open_runs.begin() + (std::ptrdiff_t)j);
						extended = true;
						break;
					}
				}
				if (!extended) {
					following.push_back(run);
				}
			}
			merged.insert(merged.end(), open_runs.begin(), open_runs.end());
			open_runs = following;
		}
		merged.insert(merged.end(), open_runs.begin(), open_runs.end());
		std::sort(merged.begin(), merged.end(), [](const Run &a, const Run &b) { return std::make_pair(a.top, a.first) < std::make_pair(b.top, b.first); });
		for (const Run &s : merged) {
			wall(arr({ s.first * 32, s.top * 32, (s.last - s.first + 1) * 32, s.height * 32 }), s.vid);
		}
		if (strips) {
			scene["wall_shell_strips"] = (int64_t)merged.size();
		}
		scene["wall_shell_cells"] = (int64_t)edge.size();
		scene["deep_fill_cells"] = (int64_t)(cells.size() - edge.size());
		keys = templates.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = templates[keys[i]];
			if (!py::eq(pget(p, "ownertype", (int64_t)0), (int64_t)2)) {
				for (const char *field : { "hitpoints", "maxhitpoints", "damage", "hitboxdamage" }) {
					p.erase(field);
				}
				p["invulnerable"] = true;
				p["removetype"] = (int64_t)0;
				p["knockback"] = false;
				p["noleech"] = true;
				p["lifetime"] = (int64_t)-1;
			}
		}
	}
};

} // namespace

ForestPack ForestPack::make(Archive &archive, const std::string &root, const std::string &kind, int64_t seed, std::string *error,
		bool strips) {
	ForestPack pack;
	pack.kind = kind;
	pack.entities = py::deepcopy(archive.json(root + "entities.json"));
	pack.dynamic_templates = py::deepcopy(archive.json(root + "dynamic-templates.json"));
	ArenaBuilder b;
	b.strips = strips;
	b.rng = PyRandom(seed);
	b.profile_rng = PyRandom(seed ^ 0x465246);
	b.assets = pack.dynamic_templates;
	Dictionary scene = kind == "mid" ? b.mid() : b.boss();
	b.finish(scene);
	pack.templates = b.templates;
	pack.scene = scene;
	if (!archive.error.empty()) {
		*error = archive.error;
	}
	return pack;
}

// ---------------------------------------------------------------- pack

namespace {

class EffRunPack : public Pack {
public:
	Dictionary manifest, templates, variants;
	std::map<std::string, Dictionary> rooms;
	Array names;
	ModuleGenerator generator;
	ThirdGenerator third;
	FifthGenerator fifth;
	bool has_generator = false, has_fifth = false;
	std::string error;

	EffRunPack(std::shared_ptr<Archive> a, std::string *err) {
		archive = std::move(a);
		manifest = archive->json(ROOT + "content.json");
		// Live ambushes and enemies add templates to this pack. Keep those
		// additions local so another run's descriptor sees the archive as read.
		templates = py::deepcopy(archive->json(ROOT + "dynamic-templates.json"));
		variants = archive->json(ROOT + "dynamic-template-variants.json");
		Dictionary r = manifest["rooms"];
		Array roles = r.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			rooms[py::utf8(roles[i])] = archive->json(ROOT + py::utf8(r[roles[i]]));
			names.push_back(roles[i]);
		}
		Dictionary config = archive->has(ROOT + "modules/enabled.json") ? (Dictionary)archive->json(ROOT + "modules/enabled.json") : Dictionary();
		bool enabled = pget(config, "enabled", Variant()).get_type() == Variant::BOOL && (bool)config["enabled"];
		if (enabled) {
			has_generator = generator.load(*archive, err);
			if (has_generator && !py::eq(pget(config, "content_version", Variant()), generator.pool["content_version"])) {
				*err = "Forest module enabled/pool version differs";
			}
			if (err->empty()) {
				third.load(*archive, err);
			}
			if (err->empty() && archive->has(ROOT + "fifth-modules/enabled.json")) {
				Dictionary fifth_config = archive->json(ROOT + "fifth-modules/enabled.json");
				if (pget(fifth_config, "enabled", Variant()).get_type() == Variant::BOOL && (bool)fifth_config["enabled"]) {
					has_fifth = fifth.load(*archive, err);
				}
			}
		}
		if (retail_floors && err->empty()) {
			add_retail_approach(err);
		}
		// USER-CHOSEN (2026-11-11): "Parts library" -- in game only
		// (retail_floors), entry and explorations 1/3/5 are built from
		// recorded parts (fullrun_eff_parts.h); the worker transcripts never
		// send the flag, so they replay the reference unchanged
		if (retail_floors && err->empty() && parts.load(err)) {
			parts_enabled = true;
		}
		// the kernel holds retail_floors only while the run is made; the
		// arenas are built later, when their room is
		arena_strips = retail_floors;
	}
	bool arena_strips = false;
	PartsLibrary parts;
	bool parts_enabled = false;

	// USER-RECORDED retail Trooper rooms for floor 6 (`approach`), in the
	// game only (retail_floors: the worker transcripts never send it, so
	// full_run_native_verify replays the reference unchanged).
	// MEASURED (research/docs/references/eff_enemy_20261021): floor 6 was a
	// Trooper room in 5 of the 7 recorded floor-6 rooms (6 user runs + the
	// reference approach, gameId 7500, which is the goblin kind). The 4 fresh
	// ones are the pool (research/tools/eff_retail/export_trooper_rooms.py);
	// the file carries the observed weight. With the flag, `approach` is a
	// Trooper room with that probability, else the reference room through the
	// module generator as before.
	std::vector<Dictionary> retail_approach;
	int64_t trooper_weight[2] = { 0, 1 };
	void add_retail_approach(std::string *err) {
		const String path = "res://data/world/eff_run/retail-approach.json.gz";
		if (!FileAccess::file_exists(path)) {
			return;
		}
		PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
		std::string parse_error;
		Variant data = py::json_loads(raw, &parse_error);
		if (!parse_error.empty() || data.get_type() != Variant::DICTIONARY) {
			*err = "eff_run retail approach: " + (parse_error.empty() ? std::string("not an object") : parse_error);
			return;
		}
		Array weight = ((Dictionary)data).get("trooper_weight", Array());
		if (weight.size() == 2 && py::to_int(weight[1]) > 0) {
			trooper_weight[0] = py::to_int(weight[0]);
			trooper_weight[1] = py::to_int(weight[1]);
		}
		Array list = ((Dictionary)((Dictionary)data).get("rooms", Dictionary())).get("approach", Array());
		for (int64_t i = 0; i < list.size(); i++) {
			retail_approach.push_back(list[i]);
		}
	}

	// the retail room for this seed's approach, or an empty Dictionary
	Dictionary retail_room(const std::string &role, int64_t seed) {
		if (role != "approach" || retail_approach.empty()) {
			return Dictionary();
		}
		PyRandom rng;
		rng.seed_bytes("eff-retail-approach-v1:" + std::to_string(seed & 0x7fffffffLL));
		if ((int64_t)rng.randbelow((uint64_t)trooper_weight[1]) >= trooper_weight[0]) {
			return Dictionary();
		}
		Dictionary room = py::deepcopy(retail_approach[(size_t)rng.randbelow((uint64_t)retail_approach.size())]);
		for (const char *field : { "objects", "creators", "links", "gate_pairs", "switches" }) {
			room[field] = gen::int_keys(pget(room, field, Dictionary()));
		}
		int64_t masked = seed & 0x7fffffffLL;
		((Dictionary)((Dictionary)room["world"])["worldprops_"])["seed_"] = masked;
		((Dictionary)room["metadata"])["runtime_seed"] = masked;
		set_objects(room);
		return room;
	}

	Array room_names() const override { return names; }
	Variant dynamic_templates() const override { return templates; }

	Dictionary room(const std::string &role, int64_t seed, std::string *err) override {
		if (parts_enabled && parts.has(role)) {
			Dictionary built = parts.build(role, rooms[role], seed, err);
			if (!err->empty()) {
				return Dictionary();
			}
			if (!built.is_empty()) {
				return built;
			}
		}
		Dictionary retail = retail_room(role, seed);
		if (!retail.is_empty()) {
			return retail;
		}
		Dictionary room = py::deepcopy(rooms[role]);
		for (const char *field : { "objects", "creators", "links", "gate_pairs" }) {
			room[field] = gen::int_keys(pget(room, field, Dictionary()));
		}
		if (has_generator) {
			room = generator.generate(room, seed, err);
			if (!err->empty()) {
				return Dictionary();
			}
		}
		if (role == "rock_ascent" && has_generator) {
			room = third.generate(*archive, room, seed, err);
			if (!err->empty()) {
				return Dictionary();
			}
		}
		Dictionary metadata = room["metadata"];
		if (role == "mid" || role == "boss") {
			ForestPack pack = ForestPack::make(*archive, ROOT + "encounters/" + role + "/", role, seed, err, arena_strips);
			if (!err->empty()) {
				return Dictionary();
			}
			Dictionary objects;
			Array keys = pack.templates.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				objects[py::to_int(keys[i])] = py::deepcopy(pack.templates[keys[i]]);
			}
			room["objects"] = objects;
			int64_t native_spawn = py::to_int(pack.scene["spawn_id"]);
			Dictionary p = objects[native_spawn];
			Array footprint = metadata["spawn_footprint_mp"];
			int64_t w = py::to_int(footprint[0]), h = py::to_int(footprint[1]);
			Array spawn;
			spawn.push_back(py::to_int(p["xmp"]) - py::floordiv(w, (int64_t)2));
			spawn.push_back(py::to_int(p["ymp"]) - h);
			room["spawn"] = spawn;
			Dictionary entries = room["entries"];
			Array ek = entries.keys();
			Dictionary new_entries;
			for (int64_t i = 0; i < ek.size(); i++) {
				new_entries[ek[i]] = spawn.duplicate(false);
			}
			room["entries"] = new_entries;
			room["anchors"] = py::deepcopy(new_entries);
			int64_t marker = max_id(objects) + 1;
			Dictionary marker_props;
			marker_props["xmp"] = p["xmp"];
			marker_props["ymp"] = p["ymp"];
			marker_props["draw"] = false;
			marker_props["spawn"] = true;
			marker_props["wmp"] = (int64_t)0;
			marker_props["hmp"] = (int64_t)0;
			objects[marker] = marker_props;
			metadata["spawn_marker_id"] = marker;
			metadata["max_objid"] = marker;
			metadata["dynamic_id_start"] = marker + 1000;
			Dictionary link;
			link["destination"] = role == "boss" ? "home" : "exploration5";
			link["entry"] = "default";
			link["interaction"] = "interact";
			link["requires"] = py::str(role + "_defeated");
			link["external"] = role == "boss";
			link["evidence"] = "SIM adapter to existing Forest victory portal";
			Dictionary links;
			links[py::to_int(pack.scene["portal_id"])] = link;
			room["links"] = links;
			metadata["encounter_scene"] = py::deepcopy(pack.scene);
		}
		int64_t masked = seed & 0x7fffffffLL;
		((Dictionary)((Dictionary)room["world"])["worldprops_"])["seed_"] = masked;
		metadata["runtime_seed"] = masked;
		if (role == "exploration5" || role == "boss") {
			Array footprint = metadata["spawn_footprint_mp"];
			double w = n(footprint[0]), h = n(footprint[1]);
			std::vector<std::pair<double, double>> anchors;
			Dictionary entries = room["entries"];
			Array ek = entries.keys();
			for (int64_t i = 0; i < ek.size(); i++) {
				Array point = entries[ek[i]];
				anchors.push_back({ n(point[0]) + w / 2, n(point[1]) + h / 2 });
			}
			Array spawn = room["spawn"];
			anchors.push_back({ n(spawn[0]) + w / 2, n(spawn[1]) + h / 2 });
			Dictionary objects = room["objects"];
			Dictionary links = room["links"];
			Array ok = objects.keys();
			for (int64_t i = 0; i < ok.size(); i++) {
				if (!links.has(ok[i])) {
					continue;
				}
				Dictionary p = objects[ok[i]];
				anchors.push_back({ n(pget(p, "xmp")) + n(pget(p, "wmp")) / 2, n(pget(p, "ymp")) + n(pget(p, "hmp")) / 2 });
			}
			std::set<Cell> focus;
			if (role == "exploration5") {
				for (int64_t i = 0; i < ok.size(); i++) {
					int64_t oid = py::to_int(ok[i]);
					if (oid != 25 && oid != 190) {
						continue;
					}
					Dictionary p = objects[ok[i]];
					int64_t right = py::trunc(n(p["xmp"]) + n(p["wmp"]));
					focus.insert({ py::floordiv(right, TILE) - 1, py::floordiv(py::trunc(n(p["ymp"])), TILE) });
				}
			} else {
				bool has_roof = false;
				Dictionary roof;
				for (int64_t i = 0; i < ok.size(); i++) {
					Dictionary p = objects[ok[i]];
					if (pget(p, "vid", Variant()) == Variant("forest.rockspawner")) {
						std::set<Cell> c = cells_of(p);
						focus.insert(c.begin(), c.end());
					}
					if (pget(p, "vid", Variant()) == Variant("forest.ground") && py::eq(pget(p, "hmp", Variant()), TILE)) {
						if (!has_roof || std::make_pair(n(p["ymp"]), -n(p["wmp"])) < std::make_pair(n(roof["ymp"]), -n(roof["wmp"]))) {
							roof = p;
							has_roof = true;
						}
					}
				}
				focus.insert({ py::floordiv(py::to_int(roof["xmp"]) + py::to_int(roof["wmp"]), TILE) - 1, py::floordiv(py::to_int(roof["ymp"]), TILE) });
			}
			auto [result, meta] = collar(objects, anchors, &focus, err);
			if (!err->empty()) {
				return Dictionary();
			}
			room["objects"] = result;
			metadata["native_seam_collar"] = meta;
			metadata["max_objid"] = max_id(result);
			metadata["dynamic_id_start"] = max_id(result) + 1000;
		}
		if (role == "exploration5" && has_fifth && fifth.default_enabled) {
			room = fifth.generate(room, seed, err);
			if (!err->empty()) {
				return Dictionary();
			}
		}
		set_objects(room);
		return room;
	}
};

} // namespace

std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, std::string *error) {
	return std::make_unique<EffRunPack>(std::move(archive), error);
}

} // namespace eff
} // namespace fullrun
