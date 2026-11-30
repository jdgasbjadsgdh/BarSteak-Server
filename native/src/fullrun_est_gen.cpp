// The Elite Jungle's rooms in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/est_run/scene.py EstRunPack (with prune_rolled_anchors and
// the Compiled encounter packs), generator.py EstOpenModuleGenerator, and the
// rolled encounter worlds of jungle_mid/scene.py JungleMidPack.rolled_world and
// jungle_boss/scene.py JungleBossPack.rolled_world. A rolled world goes
// through the CreateWorld encoder and decoder exactly as the Python's hex does.

#include "fullrun_est_gen.h"

#include "fullrun_actors.h"
#include "fullrun_dumb.h"
#include "fullrun_gen.h"
#include "fullrun_py_random.h"
#include "fullrun_pylit.h"

#include <algorithm>
#include <cmath>
#include <set>

using namespace godot;

namespace fullrun {
namespace est {

namespace {

const std::string ROOT = "maps/est_run/";

using gen::num;

Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

bool is_int(const Variant &v) { return v.get_type() == Variant::INT || v.get_type() == Variant::BOOL; }
// Python arithmetic on ints stays int
Variant vadd(const Variant &a, const Variant &b) { return is_int(a) && is_int(b) ? Variant((int64_t)a + (int64_t)b) : Variant(num(a) + num(b)); }
Variant vsub(const Variant &a, const Variant &b) { return is_int(a) && is_int(b) ? Variant((int64_t)a - (int64_t)b) : Variant(num(a) - num(b)); }
// max(a, b) / min(a, b): the first of equals
Variant vmax(const Variant &a, const Variant &b) { return num(b) > num(a) ? b : a; }
Variant vmin(const Variant &a, const Variant &b) { return num(b) < num(a) ? b : a; }
// int(x): toward zero
int64_t trunc_int(const Variant &v) { return is_int(v) ? (int64_t)v : (int64_t)num(v); }

bool fail(std::string *error, const std::string &message) {
	if (error != nullptr && error->empty()) {
		*error = message;
	}
	return false;
}

// Python ==: numbers by value, containers by content
bool py_equal(const Variant &a, const Variant &b) {
	Variant::Type ta = a.get_type(), tb = b.get_type();
	bool na = ta == Variant::INT || ta == Variant::FLOAT || ta == Variant::BOOL;
	bool nb = tb == Variant::INT || tb == Variant::FLOAT || tb == Variant::BOOL;
	if (na && nb) {
		return num(a) == num(b);
	}
	if (ta == Variant::DICTIONARY && tb == Variant::DICTIONARY) {
		Dictionary x = a, y = b;
		if (x.size() != y.size()) {
			return false;
		}
		Array keys = x.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (!y.has(keys[i]) || !py_equal(x[keys[i]], y[keys[i]])) {
				return false;
			}
		}
		return true;
	}
	if (ta == Variant::ARRAY && tb == Variant::ARRAY) {
		Array x = a, y = b;
		if (x.size() != y.size()) {
			return false;
		}
		for (int64_t i = 0; i < x.size(); i++) {
			if (!py_equal(x[i], y[i])) {
				return false;
			}
		}
		return true;
	}
	return ta == tb && a == b;
}

std::vector<uint8_t> unhex(const String &text) {
	std::string s = py::utf8(text);
	std::vector<uint8_t> out;
	int hi = -1;
	for (char c : s) {
		int v;
		if (c >= '0' && c <= '9') {
			v = c - '0';
		} else if (c >= 'a' && c <= 'f') {
			v = c - 'a' + 10;
		} else if (c >= 'A' && c <= 'F') {
			v = c - 'A' + 10;
		} else {
			continue; // .strip()
		}
		if (hi < 0) {
			hi = v;
		} else {
			out.push_back((uint8_t)(hi * 16 + v));
			hi = -1;
		}
	}
	return out;
}

// est_run/scene.reference_ids
void reference_ids(const Variant &value, std::vector<int64_t> &out) {
	if (value.get_type() == Variant::ARRAY) {
		Array a = value;
		for (int64_t i = 0; i < a.size(); i++) {
			reference_ids(a[i], out);
		}
		return;
	}
	if (value.get_type() != Variant::DICTIONARY) {
		return;
	}
	Dictionary d = value;
	if (d.has("objid")) {
		out.push_back(trunc_int(d["objid"]));
	}
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		reference_ids(d[keys[i]], out);
	}
}

// geometry_signature / geometry_sha
std::string geometry_sha(const Dictionary &objects) {
	Array rows;
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		Variant t = p.get("terraintype", Variant());
		if (!(py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2))) {
			continue;
		}
		Array row;
		row.push_back(ids[i]);
		row.push_back(pget(p, "vid", String("")));
		for (const char *k : { "xmp", "ymp", "wmp", "hmp", "terraintype", "shapetype" }) {
			row.push_back(pget(p, k));
		}
		rows.push_back(row);
	}
	return py::sha256_hex(py::json_dumps(py::sorted(rows), false, true));
}

std::array<Variant, 4> rectangle(const Dictionary &p) { return { pget(p, "xmp"), pget(p, "ymp"), pget(p, "wmp"), pget(p, "hmp") }; }
Array rect_array(const std::array<Variant, 4> &r) {
	Array a;
	for (auto &v : r) {
		a.push_back(v);
	}
	return a;
}
bool overlap(const std::array<double, 4> &a, const std::array<double, 4> &b) {
	return a[0] < b[0] + b[2] && a[0] + a[2] > b[0] && a[1] < b[1] + b[3] && a[1] + a[3] > b[1];
}
std::array<double, 4> dbl(const std::array<Variant, 4> &r) { return { num(r[0]), num(r[1]), num(r[2]), num(r[3]) }; }
std::array<double, 4> dbl(const Array &r) { return { num(r[0]), num(r[1]), num(r[2]), num(r[3]) }; }

bool terrain12(const Dictionary &p) {
	Variant t = p.get("terraintype", Variant());
	return py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2);
}

// generator.expansion_valid
bool expansion_valid(const Dictionary &objects, int64_t old_id, const Dictionary &new_props, const std::set<int64_t> &protected_ids, String *reason) {
	Dictionary old = objects[old_id];
	auto o = dbl(rectangle(old));
	auto n = dbl(rectangle(new_props));
	double x = o[0], y = o[1], w = o[2], h = o[3], nx = n[0], ny = n[1], nw = n[2], nh = n[3];
	if (old.get("vid", Variant()) != Variant("jungle.ledge") || new_props.get("vid", Variant()) != Variant("jungle.ledge")) {
		*reason = "not native ledge family";
		return false;
	}
	if (!py::eq(old.get("terraintype", Variant()), (int64_t)2) || !py::eq(new_props.get("terraintype", Variant()), (int64_t)2) || y != ny || h != nh) {
		*reason = "support height/type changed";
		return false;
	}
	if (!(nx <= x && x < x + w && x + w <= nx + nw) || nw <= w) {
		*reason = "old support is not strictly contained";
		return false;
	}
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		int64_t oid = ids[i];
		if (oid == old_id) {
			continue;
		}
		Dictionary p = objects[ids[i]];
		auto r = dbl(rectangle(p));
		if (terrain12(p) && overlap(n, r)) {
			*reason = "expanded ledge overlaps native terrain: " + String::num_int64(oid);
			return false;
		}
		if (terrain12(p)) {
			double px = r[0], py_ = r[1], pw = r[2], ph = r[3];
			bool new_contact = nx <= px + pw && nx + nw >= px && ny <= py_ + ph && ny + nh >= py_;
			bool old_contact = x <= px + pw && x + w >= px && y <= py_ + ph && y + h >= py_;
			if (new_contact && !old_contact) {
				*reason = "new native tile contact: " + String::num_int64(oid);
				return false;
			}
		}
		if (protected_ids.count(oid)) {
			double px = r[0], py_ = r[1], pw = r[2], ph = r[3];
			if (pw && ph && overlap(n, { px - 128 * 256, py_ - 128 * 256, pw + 256 * 256, ph + 256 * 256 })) {
				*reason = "expanded ledge enters protected navigation collar: " + String::num_int64(oid);
				return false;
			}
		}
	}
	return true;
}

// generator.interface_envelope
Dictionary interface_envelope(const Dictionary &objects, int64_t support, const Dictionary &candidate, const Array &profiles, double radius) {
	Dictionary origin = objects[support];
	auto o = dbl(rectangle(origin));
	double x = o[0], y = o[1], w = o[2];
	std::vector<int64_t> ids;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		if (p.get("vid", Variant()) != Variant("jungle.ledge")) {
			continue;
		}
		if (std::fabs(num(pget(p, "xmp")) + num(pget(p, "wmp")) / 2 - (x + w / 2)) <= radius && std::fabs(num(pget(p, "ymp")) - y) <= radius) {
			ids.push_back(keys[i]);
		}
	}
	std::vector<Dictionary> terrain;
	for (int64_t oid : ids) {
		terrain.push_back(objects[oid]);
	}
	terrain.push_back(candidate);
	Variant left, right, top_min, bottom;
	for (size_t i = 0; i < terrain.size(); i++) {
		Variant tx = pget(terrain[i], "xmp"), tr = vadd(pget(terrain[i], "xmp"), pget(terrain[i], "wmp")), ty = pget(terrain[i], "ymp");
		left = i == 0 ? tx : vmin(left, tx);
		right = i == 0 ? tr : vmax(right, tr);
		top_min = i == 0 ? ty : vmin(top_min, ty);
		bottom = i == 0 ? ty : vmax(bottom, ty);
	}
	left = vsub(left, (int64_t)1);
	right = vadd(right, (int64_t)1);
	double rise = 0, height = 0;
	Variant height_v;
	for (int64_t i = 0; i < profiles.size(); i++) {
		Dictionary p = profiles[i];
		double jump = num(p["jump_mp_s"]);
		double r = jump * jump / (2 * num(p["gravity_mp_s2"]));
		rise = i == 0 ? r : std::max(rise, r);
		height_v = i == 0 ? p["height_mp"] : vmax(height_v, p["height_mp"]);
	}
	height = num(height_v);
	double top = num(top_min) - rise - height - 1;
	bottom = vadd(bottom, (int64_t)1);
	std::sort(ids.begin(), ids.end());
	Array nodes;
	for (int64_t oid : ids) {
		nodes.push_back(oid);
	}
	Array rect;
	rect.push_back(left);
	rect.push_back(top);
	rect.push_back(vsub(right, left));
	rect.push_back(num(bottom) - top);
	return dict({ { "nodes", nodes }, { "rect", rect } });
}

// generator.EstOpenModuleGenerator
class Generator {
public:
	Dictionary data, modules, versions;
	int64_t max_replacements = 1;

	bool load(Archive &archive, const String &pool_file, std::string *error) {
		data = py::deepcopy(archive.json(ROOT + "modules/" + py::utf8(pool_file)));
		if (data.get("schema", Variant()) != Variant("est-native-open-modules-v1")) {
			return fail(error, "unsupported EST open-module schema");
		}
		modules = data["modules"];
		Dictionary config = archive.has(ROOT + "modules/enabled.json") ? (Dictionary)archive.json(ROOT + "modules/enabled.json") : Dictionary();
		Variant mr = config.get("max_replacements", (int64_t)1);
		if (mr.get_type() != Variant::INT || (int64_t)mr < 1 || (int64_t)mr > 2) {
			return fail(error, "EST preview permits one or two independent replacements");
		}
		max_replacements = mr;
		versions["pool"] = data["content_version"];
		versions["adapter"] = py::str(gen::sha256_file(archive, "localserver/maps/est_run/generator.py"));
		versions["activation_config"] = archive.has(ROOT + "modules/enabled.json") ? Variant(py::str(gen::sha256_file(archive, ROOT + "modules/enabled.json"))) : Variant();
		return true;
	}

	Dictionary generate(const Dictionary &room_in, int64_t seed, std::string *error) {
		Dictionary room = py::deepcopy(room_in);
		String role = room["role"];
		if (role == "mid" || role == "boss") {
			return room;
		}
		seed = seed & 0x7fffffff;
		Variant recipes_v = ((Dictionary)data["recipes"]).get(role, Variant());
		if (!py::truthy(recipes_v)) {
			fail(error, "no verified EST open-module recipe for " + py::utf8(role));
			return Dictionary();
		}
		Array recipes = recipes_v;
		Dictionary objects = room["objects"];
		Dictionary original_objects = py::deepcopy(objects);
		Dictionary creators = pget(room, "creators", Dictionary());
		std::set<int64_t> protected_ids;
		Array pr = ((Dictionary)data["protected_ids"])[role];
		for (int64_t i = 0; i < pr.size(); i++) {
			protected_ids.insert(py::to_int(pr[i]));
		}
		PyRandom rng;
		rng.seed_bytes("est-open-modules-v1:" + py::utf8(role) + ":" + std::to_string(seed));
		std::vector<std::pair<Dictionary, Dictionary>> choices;
		for (int64_t i = 0; i < recipes.size(); i++) {
			Dictionary recipe = recipes[i];
			Array cs = recipe["choices"];
			for (int64_t j = 0; j < cs.size(); j++) {
				choices.push_back({ recipe, cs[j] });
			}
		}
		rng.shuffle(choices);
		Array attempts, replacements, interfaces;
		std::set<int64_t> used;
		std::string original_geometry = geometry_sha(objects);
		Array profiles = data["profiles"];
		for (auto &rc : choices) {
			Dictionary recipe = rc.first, choice = rc.second;
			std::set<int64_t> removed;
			Array rids = recipe["remove_ids"];
			for (int64_t i = 0; i < rids.size(); i++) {
				removed.insert(py::to_int(rids[i]));
			}
			bool clash = false;
			for (int64_t r : removed) {
				clash = clash || used.count(r);
			}
			if (clash) {
				continue;
			}
			for (int64_t r : removed) {
				if (protected_ids.count(r)) {
					fail(error, "compiled EST module modifies protected progress objects");
					return Dictionary();
				}
			}
			Dictionary expected = recipe["expected_objects"];
			Array ek = expected.keys();
			for (int64_t i = 0; i < ek.size(); i++) {
				int64_t k = py::to_int(String(ek[i]).to_int());
				if (!original_objects.has(k) || !py_equal(original_objects[k], expected[ek[i]])) {
					fail(error, "EST base differs from compiled native module source");
					return Dictionary();
				}
			}
			Array oids = objects.keys();
			for (int64_t i = 0; i < oids.size(); i++) {
				if (removed.count((int64_t)oids[i])) {
					continue;
				}
				for (int64_t ref : gen::refs(objects[oids[i]])) {
					if (removed.count(ref)) {
						fail(error, "EST removal has an external reference");
						return Dictionary();
					}
				}
			}
			Array cks = creators.keys();
			for (int64_t i = 0; i < cks.size(); i++) {
				if ((bool)removed.count(py::to_int(cks[i])) != (bool)removed.count(py::to_int(creators[cks[i]]))) {
					fail(error, "EST removal crosses creator ownership");
					return Dictionary();
				}
			}
			Dictionary module = modules[choice["module"]];
			Dictionary native = gen::int_keys(module["objects"]);
			int64_t support = py::to_int(recipe["support_id"]);
			Dictionary mapping;
			mapping[py::to_int(module["support_id"])] = support;
			int64_t next_id = gen::max_key(objects) + 1000;
			Array native_ids = py::sorted(native.keys());
			for (int64_t i = 0; i < native_ids.size(); i++) {
				if (!mapping.has(native_ids[i])) {
					mapping[native_ids[i]] = next_id;
					next_id += 1;
				}
			}
			Array translation = choice["translation_mp"];
			int64_t dx = py::to_int(translation[0]), dy = py::to_int(translation[1]);
			Dictionary added;
			Array nk = native.keys();
			for (int64_t i = 0; i < nk.size(); i++) {
				added[mapping[nk[i]]] = gen::relocate(native[nk[i]], dx, dy, mapping, error);
			}
			String reason;
			if (!expansion_valid(objects, support, added[support], protected_ids, &reason)) {
				attempts.push_back(dict({ { "recipe", recipe["id"] }, { "module", choice["module"] }, { "rejected", reason } }));
				continue;
			}
			double radius = num(((Dictionary)((Dictionary)choice["interface_proof"])["local_directed_jump_check"])["radius_mp"]);
			Dictionary envelope = interface_envelope(original_objects, support, added[support], profiles, radius);
			auto new_rect = rectangle(added[support]);
			bool interacts = false;
			for (int64_t i = 0; i < interfaces.size(); i++) {
				Dictionary old = interfaces[i];
				Dictionary old_env = old["envelope"];
				Array old_nodes = old_env["nodes"], nodes = envelope["nodes"];
				if (old_nodes.has(support) || nodes.has(old["support"]) || overlap(dbl(new_rect), dbl((Array)old_env["rect"])) ||
						overlap(dbl((Array)old["new_rect"]), dbl((Array)envelope["rect"]))) {
					interacts = true;
					break;
				}
			}
			if (interacts) {
				attempts.push_back(dict({ { "recipe", recipe["id"] }, { "module", choice["module"] }, { "rejected", "interacts with an already selected static interface" } }));
				continue;
			}
			for (int64_t r : removed) {
				objects.erase(r);
				creators.erase(r);
			}
			Array ak = added.keys();
			for (int64_t i = 0; i < ak.size(); i++) {
				objects[ak[i]] = added[ak[i]];
			}
			Dictionary mc = pget(module, "creators", Dictionary());
			Array mck = mc.keys();
			for (int64_t i = 0; i < mck.size(); i++) {
				creators[mapping[py::to_int(String(mck[i]).to_int())]] = mapping[py::to_int(mc[mck[i]])];
			}
			Array all = objects.keys();
			for (int64_t i = 0; i < all.size(); i++) {
				for (int64_t ref : gen::refs(objects[all[i]])) {
					if (!objects.has(ref)) {
						fail(error, "EST generated dangling native object reference");
						return Dictionary();
					}
				}
			}
			used.insert(removed.begin(), removed.end());
			interfaces.push_back(dict({ { "support", support }, { "envelope", envelope }, { "new_rect", rect_array(new_rect) } }));
			std::vector<int64_t> rs(removed.begin(), removed.end());
			Array removed_ids, added_ids = py::sorted(added.keys());
			for (int64_t r : rs) {
				removed_ids.push_back(r);
			}
			Array dxy;
			dxy.push_back(translation[0]);
			dxy.push_back(translation[1]);
			replacements.push_back(dict({ { "recipe", recipe["id"] }, { "module", choice["module"] }, { "source", module["source"] }, { "object_id_map", mapping },
					{ "translation_mp", dxy }, { "removed_ids", removed_ids }, { "added_ids", added_ids }, { "support_id", support },
					{ "interface_proof", choice["interface_proof"] } }));
			if (replacements.size() < max_replacements) {
				continue;
			}
			break;
		}
		if (replacements.is_empty()) {
			fail(error, "EST open-module composition rejected every choice: " + py::utf8(py::to_str(attempts)));
			return Dictionary();
		}
		std::string final_geometry = geometry_sha(objects);
		if (final_geometry == original_geometry) {
			fail(error, "EST module grammar promised geometry change but changed none");
			return Dictionary();
		}
		room["objects"] = objects;
		room["creators"] = creators;
		Dictionary metadata = room["metadata"];
		int64_t top = gen::max_key(objects);
		metadata["max_objid"] = top;
		metadata["dynamic_id_start"] = top + 1000;
		Dictionary world = room["world"];
		Variant wp = world.get("worldprops_", Variant());
		Variant original_seed = wp.get_type() == Variant::DICTIONARY ? ((Dictionary)wp).get("seed_", Variant()) : Variant();
		if (!world.has("worldprops_")) {
			world["worldprops_"] = Dictionary();
		}
		((Dictionary)world["worldprops_"])["seed_"] = seed;
		Dictionary g;
		g["mode"] = "native-open-support-module";
		g["seed"] = seed;
		g["original_native_seed"] = original_seed;
		g["content_version"] = py::str(py::sha256_hex(py::json_dumps(versions, true, true)));
		g["component_versions"] = versions.duplicate(true);
		g["pool_version"] = data["content_version"];
		g["base_variant"] = room["variant"];
		g["geometry_changed"] = true;
		g["base_geometry_sha"] = py::str(original_geometry);
		g["geometry_sha"] = py::str(final_geometry);
		g["replacements"] = replacements;
		g["rejected_attempts"] = attempts;
		g["joint_interface_proof"] = dict({ { "method", "Each changed support lies outside every other selected local static arc envelope" },
				{ "interfaces", interfaces },
				{ "limits", "D/FIT compiled collider and jump profiles; not live combat, dynamic movers, or full-room reachability" } });
		g["evidence"] = "D full native module Properties; FIT support closure; SIM uniform bounded grammar";
		g["limits"] = data["limits"];
		metadata["generation"] = g;
		room["variant"] = (String)room["variant"] + "-open-generated-" + py::str(final_geometry.substr(0, 12));
		return room;
	}
};

class EstRunPack : public EstPack {
public:
	Dictionary manifest;
	Variant templates, variants;
	OrderedMap<std::string, Dictionary> rooms;
	EncounterPack mid, boss;
	Dictionary boss_params;
	bool generation_enabled = false;
	Generator generator;
	std::shared_ptr<Layouts> layouts_;
	std::string load_error;

	EstRunPack(std::shared_ptr<Archive> a, std::string *error) {
		archive = std::move(a);
		layouts_ = Layouts::load(*archive);
		manifest = archive->json(ROOT + "content.json");
		templates = archive->json(ROOT + "dynamic-templates.json");
		variants = archive->json(ROOT + "dynamic-template-variants.json");
		Dictionary r = manifest["rooms"];
		Array roles = r.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			rooms.set(py::utf8(roles[i]), archive->json(ROOT + py::utf8(r[roles[i]])));
		}
		mid.root = ROOT + "encounters/mid/";
		mid.data = archive->json(mid.root + "pack.json");
		boss.root = ROOT + "encounters/boss/";
		boss.data = archive->json(boss.root + "pack.json");
		PackedByteArray text = archive->read("localserver/maps/jungle_boss/params.py");
		boss_params = py_literals(std::string((const char *)text.ptr(), (size_t)text.size()));
		Dictionary config = archive->has(ROOT + "modules/enabled.json") ? (Dictionary)archive->json(ROOT + "modules/enabled.json") : Dictionary();
		generation_enabled = py::truthy(config.get("enabled", false));
		if (generation_enabled) {
			if (!generator.load(*archive, config.get("pool_file", "pool.json"), error)) {
				return;
			}
			Variant cv = config.get("content_version", Variant());
			if (py::truthy(cv) && !py::eq(cv, generator.data["content_version"])) {
				fail(error, "EST published module config and content versions differ");
			}
		}
	}

	Array room_names() const override {
		Array out;
		for (auto &k : rooms.order) {
			out.push_back(py::str(k));
		}
		return out;
	}
	Variant dynamic_templates() const override { return templates; }
	EncounterPack *encounter_pack(const std::string &role) override { return role == "mid" ? &mid : role == "boss" ? &boss : nullptr; }
	std::shared_ptr<Layouts> layouts() override { return layouts_; }

	// the hex's round trip: encode, decode
	bool round_trip(const Dictionary &message, Dictionary &out, std::string *error) {
		PackedByteArray raw = layouts_->encode("CreateWorld", message, error);
		if (!error->empty()) {
			return false;
		}
		out = layouts_->decode("CreateWorld", raw, false, error);
		return error->empty();
	}

	bool base_world(const EncounterPack &pack, Dictionary &out, std::string *error) {
		PackedByteArray text = archive->read(pack.root + "baseline.hex");
		std::vector<uint8_t> blob = unhex(String::utf8((const char *)text.ptr(), text.size()));
		if (blob.size() < 4) {
			return fail(error, "short CreateWorld blob");
		}
		size_t size = ((size_t)blob[0] << 24) | ((size_t)blob[1] << 16) | ((size_t)blob[2] << 8) | (size_t)blob[3];
		std::vector<uint8_t> raw;
		if (!lz4_block(blob.data() + 4, blob.size() - 4, size, raw, error)) {
			return false;
		}
		PackedByteArray bytes;
		bytes.resize((int64_t)raw.size());
		memcpy(bytes.ptrw(), raw.data(), raw.size());
		out = layouts_->decode("CreateWorld", bytes, false, error);
		return error->empty();
	}

	Dictionary wire_props(const Dictionary &p, std::string *error) { return dumb_normalize(*layouts_, "Properties", py::deepcopy(p), error); }

	// jungle_mid/scene.JungleMidPack.species_props
	Dictionary mid_species(const String &vid) {
		Dictionary dynamic = mid.data["dynamic"];
		if (dynamic.has(vid)) {
			return py::deepcopy(dynamic[vid]);
		}
		Dictionary t = mid.data["templates"];
		Array keys = t.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = t[keys[i]];
			if (p.get("vid", Variant()) == Variant(vid)) {
				return py::deepcopy(p);
			}
		}
		return Dictionary();
	}

	static bool slab_eq(const std::array<Variant, 4> &a, const std::array<Variant, 4> &b) {
		for (int i = 0; i < 4; i++) {
			if (num(a[i]) != num(b[i])) {
				return false;
			}
		}
		return true;
	}

	// JungleMidPack.entrance_platforms
	std::vector<std::array<Variant, 4>> entrance_platforms() {
		Dictionary t = mid.data["templates"];
		Dictionary door = t[py::to_str(((Dictionary)mid.data["scene"])["spawn_id"])];
		double center = num(door["xmp"]) + num(door["wmp"]) / 2;
		double feet = num(door["ymp"]) + num(door["hmp"]);
		auto slabs = platform_slabs(t);
		std::vector<std::array<Variant, 4>> below;
		for (auto &p : slabs) {
			if (num(p[0]) <= center && center <= num(p[0]) + num(p[2]) && num(p[1]) >= feet - 256) {
				below.push_back(p);
			}
		}
		if (below.empty()) {
			return {};
		}
		std::array<Variant, 4> entry = below[0];
		for (auto &p : below) {
			if (num(p[1]) < num(entry[1])) {
				entry = p;
			}
		}
		std::vector<std::array<Variant, 4>> result{ entry };
		for (auto &slab : slabs) {
			double er = num(entry[0]) + num(entry[2]);
			if (er <= num(slab[0]) && num(slab[0]) <= er + 128 * 256 && 0 <= num(slab[1]) - num(entry[1]) && num(slab[1]) - num(entry[1]) <= 64 * 256) {
				bool have = false;
				for (auto &r : result) {
					have = have || slab_eq(r, slab);
				}
				if (!have) {
					result.push_back(slab);
				}
			}
		}
		return result;
	}

	// JungleMidPack.rolled_world, as a decoded message
	bool mid_rolled(int64_t seed, Dictionary &message, std::string *error) {
		PyRandom rng(seed);
		static const char *ROLLED[] = { "jungle.stonepusher", "jungle.pincer", "jungle.hopperhive", "jungle.skitterup", "jungle.skitterdown" };
		Dictionary t = mid.data["templates"];
		OrderedMap<int64_t, Dictionary> objects;
		Array tk = t.keys();
		int64_t nid = 0;
		for (int64_t i = 0; i < tk.size(); i++) {
			Dictionary p = t[tk[i]];
			int64_t oid = String(tk[i]).to_int();
			nid = i == 0 ? oid : std::max(nid, oid);
			Variant vid = p.get("vid", Variant());
			bool rolled = false;
			for (const char *r : ROLLED) {
				rolled = rolled || vid == Variant(r);
			}
			if (!rolled) {
				objects.set(oid, py::deepcopy(p));
			}
		}
		nid += 1;
		Dictionary layers = ((Dictionary)mid.data["entities"])["layers"];
		Dictionary objects_dict;
		for (int64_t oid : objects.order) {
			Dictionary &p = *objects.find(oid);
			if (p.get("vid", Variant()) == Variant("jungle.ledge")) {
				p["z"] = layers["platform_z"];
			}
			objects_dict[oid] = p;
		}
		auto prot = entrance_platforms();
		mid.protected_platforms = Array();
		for (auto &s : prot) {
			mid.protected_platforms.push_back(rect_array(s));
		}
		std::vector<std::array<Variant, 4>> platforms; // x, y, w, h
		for (auto &slab : platform_slabs(objects_dict)) {
			bool p = false;
			for (auto &q : prot) {
				p = p || slab_eq(q, slab);
			}
			if (!p) {
				platforms.push_back(slab);
			}
		}
		std::vector<std::array<Variant, 4>> wide, pusher_platforms;
		for (auto &p : platforms) {
			if (num(p[2]) >= 32768) {
				wide.push_back(p);
			}
			if (num(p[2]) >= 40960) {
				pusher_platforms.push_back(p);
			}
		}
		auto add = [&](const String &vid, Dictionary changes) {
			int64_t oid = nid++;
			Dictionary props = mid_species(vid);
			props["vid"] = vid;
			Array ck = changes.keys();
			for (int64_t i = 0; i < ck.size(); i++) {
				props[ck[i]] = changes[ck[i]];
			}
			objects.set(oid, props);
			return oid;
		};
		auto sample = [&](const std::vector<std::array<Variant, 4>> &from, int64_t k, std::vector<std::array<Variant, 4>> &out) {
			if (k < 0 || k > (int64_t)from.size()) {
				return fail(error, "Sample larger than population or is negative");
			}
			out.clear();
			for (int64_t i : rng.sample_indices((int64_t)from.size(), k)) {
				out.push_back(from[(size_t)i]);
			}
			return true;
		};
		mid.pincers = Array();
		mid.pushers = Array();
		mid.hives = Array();
		mid.skitters = Array();
		std::vector<std::array<Variant, 4>> picked;
		Variant mech_z = layers["mechanism_z"];
		if (!sample(wide, rng.randint(1, 12), picked)) {
			return false;
		}
		for (auto &plat : picked) {
			Variant x = plat[0], y = plat[1], w = plat[2], h = plat[3];
			int64_t left = add("jungle.pincer", dict({ { "xmp", x }, { "ymp", vsub(y, (int64_t)34560) }, { "facing", (int64_t)0 }, { "z", mech_z }, { "pose", (int64_t)1 },
														{ "animprops", dict({ { "animid", (int64_t)1 }, { "time", (int64_t)660 } }) } }));
			int64_t right = add("jungle.pincer", dict({ { "xmp", vsub(vadd(x, w), (int64_t)34560) }, { "ymp", vsub(y, (int64_t)34560) }, { "facing", (int64_t)180 },
														 { "z", mech_z }, { "pose", (int64_t)1 }, { "animprops", dict({ { "animid", (int64_t)1 }, { "time", (int64_t)660 } }) } }));
			Array platform;
			for (auto &v : plat) {
				platform.push_back(v);
			}
			mid.pincers.push_back(dict({ { "left", left }, { "right", right }, { "platform", platform } }));
		}
		if (!sample(pusher_platforms, rng.randint(8, 27), picked)) {
			return false;
		}
		for (auto &plat : picked) {
			int64_t pw = trunc_int(plat[2]);
			int64_t span = std::min(rng.randint(107, 140) * 256, pw - 8192);
			int64_t lo = trunc_int(plat[0]) + rng.randint(0, std::max((int64_t)0, pw - 8192 - span));
			double phase = rng.random() * 2;
			double x = (double)lo + (double)span * (phase <= 1 ? phase : 2 - phase);
			int64_t oid = add("jungle.stonepusher", dict({ { "xmp", py::round(x) }, { "ymp", vsub(plat[1], (int64_t)12288) }, { "z", mech_z } }));
			mid.pushers.push_back(dict({ { "objid", oid }, { "lo", lo }, { "hi", lo + span }, { "phase", phase } }));
		}
		if (!sample(wide, 5, picked)) {
			return false;
		}
		for (auto &plat : picked) {
			int64_t x = trunc_int(plat[0]) + rng.randint(0, trunc_int(plat[2]) - 24576);
			mid.hives.push_back(add("jungle.hopperhive", dict({ { "xmp", x }, { "ymp", vadd(plat[1], plat[3]) }, { "hitpoints", (int64_t)1125 } })));
		}
		if (!sample(wide, rng.randint(6, 16), picked)) {
			return false;
		}
		for (auto &plat : picked) {
			Variant half = is_int(plat[2]) ? Variant(py::floordiv((int64_t)plat[2], (int64_t)2)) : Variant(py::floordiv(num(plat[2]), 2.));
			mid.skitters.push_back(add("jungle.skitterup", dict({ { "xmp", vsub(vadd(plat[0], half), (int64_t)7680) }, { "ymp", vsub(plat[1], (int64_t)12288) },
																	  { "hitpoints", (int64_t)75 } })));
		}
		Dictionary run_objects;
		for (int64_t oid : objects.order) {
			run_objects[oid] = *objects.find(oid);
		}
		mid.run_objects = run_objects;
		if (!base_world(mid, message, error)) {
			return false;
		}
		Array rows;
		for (int64_t oid : objects.order) {
			rows.push_back(dict({ { "objid_", oid }, { "props_", wire_props(*objects.find(oid), error) } }));
		}
		((Dictionary)((Dictionary)message["worldstate_"])["serverworld_"])["obj_"] = rows;
		Dictionary decoded;
		if (!round_trip(message, decoded, error)) {
			return false;
		}
		message = decoded;
		return true;
	}

	// JungleBossPack.rolled_world, as a decoded message
	bool boss_rolled(int64_t seed, Dictionary &message, std::string *error) {
		static const char *ROOM_VIDS[] = { "jungle.pincer", "jungle.hopperhive", "jungle.skitterup", "jungle.skitterdown", "jungle.snakehead", "jungle.snakebody",
			"jungle.snaketail" };
		if (!base_world(boss, message, error)) {
			return false;
		}
		Dictionary state = message.get("worldstate_", Dictionary());
		Dictionary world = state.get("serverworld_", Dictionary());
		Array items = world.get("obj_", Array());
		Dictionary templates;
		Array keep, extra;
		int64_t nid = 0;
		for (int64_t i = 0; i < items.size(); i++) {
			Dictionary item = items[i];
			Variant o = item.get("objid_", Variant());
			nid = std::max(nid, py::truthy(o) ? py::to_int(o) : (int64_t)0);
			Dictionary props = ((Dictionary)item.get("props_", Dictionary())).duplicate(false);
			Variant vid = props.get("vid_", Variant());
			bool room_vid = false;
			for (const char *r : ROOM_VIDS) {
				room_vid = room_vid || vid == Variant(r);
			}
			if (!room_vid) {
				keep.push_back(item);
				continue;
			}
			if (!templates.has(vid)) {
				templates[vid] = props;
			}
		}
		if (templates.is_empty()) {
			return fail(error, "existing encounter roll failed: boss");
		}
		PyRandom rng(seed);
		if (!message.has("worldprops_")) {
			message["worldprops_"] = Dictionary();
		}
		((Dictionary)message["worldprops_"])["seed_"] = seed;
		nid += 1;
		auto add = [&](const String &vid, const Dictionary &props) {
			int64_t oid = nid++;
			Dictionary body = templates.has(vid) ? ((Dictionary)templates[vid]).duplicate(false) : Dictionary();
			Array k = props.keys();
			for (int64_t i = 0; i < k.size(); i++) {
				body[k[i]] = props[k[i]];
			}
			body["vid_"] = vid;
			extra.push_back(dict({ { "objid_", oid }, { "props_", body } }));
			return oid;
		};
		std::vector<std::array<Variant, 4>> platforms;
		Dictionary bt = boss.data["templates"];
		Array bk = bt.keys();
		for (int64_t i = 0; i < bk.size(); i++) {
			Dictionary p = bt[bk[i]];
			if (p.get("vid", Variant()) != Variant("jungle.ledge")) {
				continue;
			}
			std::array<Variant, 4> r = rectangle(p);
			bool have = false;
			for (auto &q : platforms) {
				have = have || slab_eq(q, r);
			}
			if (!have) {
				platforms.push_back(r);
			}
		}
		std::stable_sort(platforms.begin(), platforms.end(), [](const std::array<Variant, 4> &a, const std::array<Variant, 4> &b) {
			if (num(a[1]) != num(b[1])) {
				return num(a[1]) < num(b[1]);
			}
			return num(a[0]) < num(b[0]);
		});
		if (platforms.empty()) {
			return fail(error, "existing encounter roll failed: boss");
		}
		const Dictionary &P = boss_params;
		auto pint = [&](const char *name, int64_t i) { return py::to_int(((Array)P[name])[i]); };
		auto sample = [&](int64_t k, std::vector<std::array<Variant, 4>> &out) {
			if (k < 0 || k > (int64_t)platforms.size()) {
				return fail(error, "Sample larger than population or is negative");
			}
			out.clear();
			for (int64_t i : rng.sample_indices((int64_t)platforms.size(), k)) {
				out.push_back(platforms[(size_t)i]);
			}
			return true;
		};
		int64_t n = (int64_t)platforms.size();
		std::vector<std::array<Variant, 4>> picked;
		boss.run_pincers = Array();
		boss.run_hives = Array();
		boss.run_skitters = Array();
		boss.run_worms = Array();
		Dictionary pincer_t = templates.get("jungle.pincer", Dictionary());
		if (!sample(rng.randint(pint("PINCER_COUNT_RANGE", 0), std::min(pint("PINCER_COUNT_RANGE", 1), n)), picked)) {
			return false;
		}
		for (auto &plat : picked) {
			Variant wv = pincer_t.get("wmp_", Variant()), hv = pincer_t.get("hmp_", Variant());
			int64_t width = py::truthy(wv) ? trunc_int(wv) : py::to_int(P["PINCER_SPRITE_W_MP"]);
			int64_t height = py::truthy(hv) ? trunc_int(hv) : py::to_int(P["PINCER_SPRITE_H_MP"]);
			double px = num(plat[0]), py_ = num(plat[1]), pw = num(plat[2]);
			int64_t left = add("jungle.pincer", dict({ { "xmp_", (int64_t)px }, { "ymp_", (int64_t)(py_ - height) }, { "z_", P["PINCER_Z"] }, { "facing_", P["PINCER_LEFT_FACING"] } }));
			int64_t right = add("jungle.pincer",
					dict({ { "xmp_", (int64_t)(px + pw - width) }, { "ymp_", (int64_t)(py_ - height) }, { "z_", P["PINCER_Z"] }, { "facing_", P["PINCER_RIGHT_FACING"] } }));
			Array platform;
			for (auto &v : plat) {
				platform.push_back(trunc_int(v));
			}
			boss.run_pincers.push_back(dict({ { "left", left }, { "right", right }, { "platform", platform }, { "center_x", (px + px + pw - width) / 2. },
					{ "y", vsub(plat[1], height) }, { "gap", vsub(plat[2], width) } }));
		}
		Variant hh = ((Dictionary)templates.get("jungle.hopperhive", Dictionary())).get("hmp_", Variant());
		if (!sample(rng.randint(pint("HIVE_PLATFORM_RANGE", 0), std::min(pint("HIVE_PLATFORM_RANGE", 1), n)), picked)) {
			return false;
		}
		for (auto &plat : picked) {
			// JungleBossPack.hive_positions
			double px = num(plat[0]), py_ = num(plat[1]), pw = num(plat[2]), ph = num(plat[3]);
			int64_t width = 24576;
			int64_t maximum = std::min(pint("HIVE_COUNT_PER_PLATFORM", 1), (int64_t)std::floor(pw / width));
			int64_t count = rng.randint(pint("HIVE_COUNT_PER_PLATFORM", 0), std::max((int64_t)1, maximum));
			double spare = std::max(0., pw - (double)(count * width));
			std::vector<double> offsets;
			for (int64_t i = 0; i < count; i++) {
				offsets.push_back(rng.uniform(0, spare));
			}
			std::sort(offsets.begin(), offsets.end());
			for (int64_t i = 0; i < count; i++) {
				int64_t hx = (int64_t)(px + (double)(i * width) + offsets[(size_t)i]);
				int64_t hy = (int64_t)(py_ + ph);
				boss.run_hives.push_back(add("jungle.hopperhive", dict({ { "xmp_", hx }, { "ymp_", hy }, { "hitpoints_", P["HIVE_HP"] } })));
			}
		}
		(void)hh;
		int64_t count = 0;
		if (!boss.run_hives.is_empty()) {
			count = rng.randint(pint("SKITTER_INIT_RANGE", 0), std::min(pint("SKITTER_INIT_RANGE", 1), n));
		}
		if (!sample(count, picked)) {
			return false;
		}
		for (auto &plat : picked) {
			double px = num(plat[0]), py_ = num(plat[1]), pw = num(plat[2]);
			boss.run_skitters.push_back(add("jungle.skitterup", dict({ { "xmp_", (int64_t)(px + pw / 2 - 7680) }, { "ymp_", (int64_t)(py_ - 12288) },
																		   { "hitpoints_", P["SKITTER_HP"] } })));
		}
		Array slot_rows = P["SNAKE_SLOT_MP"];
		std::vector<Array> slots;
		for (int64_t i = 0; i < slot_rows.size(); i++) {
			slots.push_back(slot_rows[i]);
		}
		rng.shuffle(slots);
		int64_t worms = rng.randint(pint("SNAKE_INIT_RANGE", 0), std::min(pint("SNAKE_INIT_RANGE", 1), (int64_t)slots.size()));
		int64_t maxdist = (int64_t)(num(P["SNAKE_LINK_MP"]) / 256);
		for (int64_t s = 0; s < worms && s < (int64_t)slots.size(); s++) {
			int64_t x = trunc_int(slots[(size_t)s][0]), y = trunc_int(slots[(size_t)s][1]);
			int64_t head = add("jungle.snakehead", dict({ { "xmp_", x }, { "ymp_", y } }));
			Array body;
			int64_t parent = head;
			for (int64_t i = 0; i < py::to_int(P["SNAKE_BODY_COUNT"]); i++) {
				int64_t oid = add("jungle.snakebody", dict({ { "xmp_", x }, { "ymp_", y },
															  { "move_", dict({ { "relativeto", dict({ { "objid", parent } }) },
																				 { "follow", dict({ { "maxdist", maxdist } }) } }) } }));
				body.push_back(oid);
				parent = oid;
			}
			int64_t tail = add("jungle.snaketail", dict({ { "xmp_", x }, { "ymp_", y },
														   { "move_", dict({ { "relativeto", dict({ { "objid", parent } }) }, { "follow", dict({ { "maxdist", maxdist } }) } }) } }));
			boss.run_worms.push_back(dict({ { "head", head }, { "body", body }, { "tail", tail } }));
		}
		Array all = keep.duplicate(false);
		all.append_array(extra);
		world["obj_"] = all;
		Dictionary decoded;
		if (!round_trip(message, decoded, error)) {
			return false;
		}
		message = decoded;
		Dictionary run_objects;
		Array rows = ((Dictionary)((Dictionary)message["worldstate_"])["serverworld_"])["obj_"];
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary item = rows[i];
			run_objects[py::to_int(item["objid_"])] = strip_underscores(item.get("props_", Dictionary()));
		}
		boss.run_objects = run_objects;
		return true;
	}

	// est_run/scene.prune_rolled_anchors over a rolled message
	bool prune(EncounterPack &pack, Dictionary &message, std::string *error) {
		Dictionary server = ((Dictionary)message["worldstate_"])["serverworld_"];
		Array rows = server.get("obj_", Array());
		Dictionary objects;
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary item = rows[i];
			objects[py::to_int(item["objid_"])] = strip_underscores(item.get("props_", Dictionary()));
		}
		Array removed;
		while (true) {
			std::vector<int64_t> bad;
			Array keys = objects.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				std::vector<int64_t> refs;
				reference_ids(objects[keys[i]], refs);
				for (int64_t r : refs) {
					if (!objects.has(r)) {
						bad.push_back(keys[i]);
						break;
					}
				}
			}
			if (bad.empty()) {
				break;
			}
			for (int64_t oid : bad) {
				Dictionary p = objects[oid];
				if (py::truthy(p.get("vid", Variant())) || py::truthy(p.get("draw", true))) {
					return fail(error, "named encounter object has dangling native reference: " + std::to_string(oid));
				}
				removed.push_back(oid);
				objects.erase(oid);
			}
		}
		Array ids = py::sorted(objects.keys()), out;
		for (int64_t i = 0; i < ids.size(); i++) {
			out.push_back(dict({ { "objid_", ids[i] }, { "props_", wire_props(objects[ids[i]], error) } }));
		}
		server["obj_"] = out;
		pack.run_objects = py::deepcopy(objects);
		pack.orphaned_anchors = removed;
		Dictionary decoded;
		if (!round_trip(message, decoded, error)) {
			return false;
		}
		message = decoded;
		return true;
	}

	bool roll(const std::string &role, int64_t seed, std::string *error) override {
		Dictionary message;
		if (!(role == "mid" ? mid_rolled(seed, message, error) : boss_rolled(seed, message, error))) {
			return false;
		}
		return prune(role == "mid" ? mid : boss, message, error);
	}

	// EstRunPack._set_objects (the document's shape; initial_snapshot rebuilds
	// the object rows)
	static void set_objects(Dictionary &room) {
		Dictionary world = room["world"];
		Dictionary state = world["worldstate_"];
		state.erase("clientworld_");
		Dictionary server = state["serverworld_"];
		server["obj_"] = Array();
		server["ownerid_"] = (int64_t)1;
		world["worldid_"] = (int64_t)2;
		world["spawnobj_"] = dict({ { "worldid_", (int64_t)1 }, { "objid_", ((Dictionary)room["metadata"])["spawn_marker_id"] } });
	}

	Dictionary room(const std::string &role, int64_t seed, std::string *error) override {
		Dictionary *base = rooms.find(role);
		if (base == nullptr) {
			fail(error, "unknown EST room " + role);
			return Dictionary();
		}
		Dictionary result = py::deepcopy(*base);
		for (const char *field : { "objects", "links", "creators", "gate_pairs" }) {
			result[field] = gen::int_keys(pget(result, field, Dictionary()));
		}
		if (role == "mid" || role == "boss") {
			EncounterPack &pack = role == "mid" ? mid : boss;
			int64_t roll = seed & 0x7fffffff;
			Dictionary message;
			if (!(role == "mid" ? mid_rolled(roll, message, error) : boss_rolled(roll, message, error))) {
				return Dictionary();
			}
			if (!prune(pack, message, error)) {
				return Dictionary();
			}
			Dictionary objects;
			Array rows = ((Dictionary)((Dictionary)message["worldstate_"])["serverworld_"])["obj_"];
			for (int64_t i = 0; i < rows.size(); i++) {
				Dictionary item = rows[i];
				objects[py::to_int(item["objid_"])] = strip_underscores(item["props_"]);
			}
			int64_t marker = gen::max_key(objects) + 1;
			Dictionary metadata = result["metadata"];
			Array footprint = metadata["spawn_footprint_mp"], spawn = result["spawn"];
			int64_t width = py::to_int(footprint[0]), height = py::to_int(footprint[1]);
			objects[marker] = dict({ { "xmp", vadd(spawn[0], py::floordiv(width, (int64_t)2)) }, { "ymp", vadd(spawn[1], height) }, { "wmp", (int64_t)0 },
					{ "hmp", (int64_t)0 }, { "draw", false }, { "spawn", true } });
			result["objects"] = objects;
			metadata["spawn_marker_id"] = marker;
			metadata["max_objid"] = marker;
			metadata["dynamic_id_start"] = marker + 1000;
			metadata["encounter_roll_seed"] = roll;
			metadata["orphaned_rolled_anchor_ids"] = pack.orphaned_anchors;
			result["world"] = message;
			set_objects(result);
		} else if (generation_enabled) {
			result = generator.generate(result, seed, error);
			if (!error->empty()) {
				return Dictionary();
			}
			Dictionary g = ((Dictionary)result["metadata"])["generation"];
			g["native_verified"] = false;
			g["manual_verification_pending"] = true;
			set_objects(result);
		}
		return result;
	}
};

} // namespace

bool lz4_block(const uint8_t *data, size_t total, size_t expected, std::vector<uint8_t> &out, std::string *error) {
	out.clear();
	out.reserve(expected);
	size_t index = 0;
	while (index < total) {
		uint8_t token = data[index++];
		size_t literals = token >> 4;
		if (literals == 15) {
			while (true) {
				if (index >= total) {
					return fail(error, "lz4: truncated literal length");
				}
				uint8_t extra = data[index++];
				literals += extra;
				if (extra != 255) {
					break;
				}
			}
		}
		if (index + literals > total) {
			return fail(error, "lz4: truncated literals");
		}
		out.insert(out.end(), data + index, data + index + literals);
		index += literals;
		if (index >= total) {
			break;
		}
		if (index + 2 > total) {
			return fail(error, "lz4: truncated offset");
		}
		size_t offset = (size_t)data[index] | ((size_t)data[index + 1] << 8);
		index += 2;
		if (offset == 0 || offset > out.size()) {
			return fail(error, "lz4: bad match offset");
		}
		size_t length = (token & 15);
		if (length == 15) {
			while (true) {
				if (index >= total) {
					return fail(error, "lz4: truncated match length");
				}
				uint8_t extra = data[index++];
				length += extra;
				if (extra != 255) {
					break;
				}
			}
		}
		length += 4;
		size_t start = out.size() - offset;
		for (size_t i = 0; i < length; i++) {
			out.push_back(out[start + i]);
		}
	}
	if (expected && out.size() != expected) {
		return fail(error, "lz4: decoded size differs");
	}
	return true;
}

Variant strip_underscores(const Variant &value) {
	if (value.get_type() == Variant::DICTIONARY) {
		Dictionary in = value, out;
		Array keys = in.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant k = keys[i];
			if (k.get_type() == Variant::STRING && String(k).ends_with("_")) {
				String s = k;
				k = s.substr(0, s.length() - 1);
			}
			out[k] = strip_underscores(in[keys[i]]);
		}
		return out;
	}
	if (value.get_type() == Variant::ARRAY) {
		Array in = value, out;
		for (int64_t i = 0; i < in.size(); i++) {
			out.push_back(strip_underscores(in[i]));
		}
		return out;
	}
	return value;
}

std::vector<std::array<Variant, 4>> platform_slabs(const Dictionary &objects, const String &vid) {
	struct Row {
		Variant y, h, x, w;
	};
	std::vector<Row> rows;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		if (p.get("vid", Variant()) == Variant(vid)) {
			rows.push_back({ p["ymp"], p["hmp"], p["xmp"], p["wmp"] });
		}
	}
	std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
		double av[4] = { num(a.y), num(a.h), num(a.x), num(a.w) }, bv[4] = { num(b.y), num(b.h), num(b.x), num(b.w) };
		for (int i = 0; i < 4; i++) {
			if (av[i] != bv[i]) {
				return av[i] < bv[i];
			}
		}
		return false;
	});
	std::vector<std::array<Variant, 4>> slabs;
	for (auto &r : rows) {
		if (!slabs.empty()) {
			auto &last = slabs.back();
			if (num(last[1]) == num(r.y) && num(last[3]) == num(r.h) && num(r.x) <= num(last[0]) + num(last[2])) {
				Variant old_x = last[0], old_w = last[2];
				last = { old_x, r.y, vsub(vmax(vadd(old_x, old_w), vadd(r.x, r.w)), old_x), r.h };
				continue;
			}
		}
		slabs.push_back({ r.x, r.y, r.w, r.h });
	}
	return slabs;
}

std::unique_ptr<EstPack> make_pack(std::shared_ptr<Archive> archive, std::string *error) { return std::make_unique<EstRunPack>(std::move(archive), error); }

} // namespace est
} // namespace fullrun
