// Elite Undercity rooms built from recorded chambers (fullrun_eub_procgen.h).
// Each step mirrors research/tools/eub_gen/procgen.py build().

#include "fullrun_eub_procgen.h"

#include "fullrun_actors.h"
#include "fullrun_py.h"
#include "fullrun_py_random.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <tuple>
#include <unordered_set>
#include <vector>

using namespace godot;

namespace fullrun {
namespace eub {

namespace {

const char *PATH = "res://data/world/eub_run/chambers.json.gz";

int64_t I(const Variant &v) { return py::to_int(v); }

Variant get(const Dictionary &d, const char *k, const Variant &f = Variant()) { return d.has(k) ? d[k] : f; }

// a recorded coordinate plus a shift, keeping a float a float
Variant plus(const Variant &v, int64_t d) {
	if (v.get_type() == Variant::FLOAT) {
		return (double)v + (double)d;
	}
	return I(v) + d;
}

Dictionary shifted(const Dictionary &p, int64_t dx, int64_t dy) {
	Dictionary out = py::deepcopy(p);
	if (out.has("xmp") || out.has("ymp")) {
		out["xmp"] = plus(get(out, "xmp", (int64_t)0), dx);
		out["ymp"] = plus(get(out, "ymp", (int64_t)0), dy);
	}
	return out;
}

int64_t lookup(const std::map<int64_t, int64_t> &m, int64_t k, bool *ok) {
	auto f = m.find(k);
	if (f == m.end()) {
		*ok = false;
		return 0;
	}
	return f->second;
}

} // namespace

bool ChamberRooms::load(std::string *error) {
	data = Dictionary();
	if (!FileAccess::file_exists(PATH)) {
		return true;
	}
	PackedByteArray raw = FileAccess::get_file_as_bytes(PATH).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
	std::string parse_error;
	Variant doc = py::json_loads(raw, &parse_error);
	if (!parse_error.empty() || doc.get_type() != Variant::DICTIONARY || !((Dictionary)doc).has("roles")) {
		*error = "eub_run chambers: " + (parse_error.empty() ? std::string("not a chamber catalogue") : parse_error);
		return false;
	}
	data = doc;
	return true;
}

bool ChamberRooms::has(const std::string &role) const {
	return !data.is_empty() && ((Dictionary)data["roles"]).has(py::str(role));
}

Dictionary ChamberRooms::build(const std::string &role, int64_t seed, std::string *error) const {
	Dictionary R = ((Dictionary)data["roles"])[py::str(role)];
	Array chambers = data["chambers"];
	const int64_t cell = I(data["cell_mp"]);
	PyRandom rng;
	rng.seed_bytes("eub-chamber-room-v1:" + std::to_string(seed));

	// 1. template and chambers, redrawn until the hostiles fit and every pad
	// whose live behaviour never varies can make its hop (layout, strict)
	Array totals = R["totals"];
	const int64_t target = I(totals[rng.choice_index(totals.size())]);
	Array templates = R["templates"];
	std::vector<double> weights;
	for (int64_t i = 0; i < templates.size(); i++) {
		weights.push_back((double)I(((Dictionary)templates[i])["weight"]));
	}
	const int64_t tries = I(data["tries"]);
	const int64_t lo = I(R["lo"]), hi = I(R["hi"]);
	Dictionary catalogue = R["catalogue"], most = R["most"];
	bool ok = true;

	// 2. (procgen.py layout) place the chambers as live does: the first where
	// it was recorded; each next one, in tree order, with its in pad where live
	// put the partner of the pad that leads in, else where live put this in pad
	// from the pad that led to it, else those mirrored, else the nearest free
	// place in rings around the first; interiors overlap nothing, walls may
	// share cells. A pad whose behaviour never varies across the recorded
	// appearances of its layout (export_chambers.settled_pads) makes exactly
	// that hop, and lands in its fixed target if it has one: with strict, a
	// layout where it can't fails (the draw is redone)
	typedef std::pair<int64_t, int64_t> Cell;
	auto key = [](int64_t x, int64_t y) { return ((uint64_t)(uint32_t)x << 32) | (uint64_t)(uint32_t)y; };
	auto cells_of = [](const Array &runs) {
		std::vector<Cell> out;
		for (int64_t i = 0; i < runs.size(); i++) {
			Array r = runs[i];
			for (int64_t x = I(r[1]); x <= I(r[2]); x++) {
				out.push_back({ x, I(r[0]) });
			}
		}
		return out;
	};
	auto pad_cell = [&](const Dictionary &c, int64_t id) -> Cell {
		Array objs = c["objects"];
		for (int64_t j = 0; j < objs.size(); j++) {
			Array row = objs[j];
			if (I(row[0]) == id) {
				Dictionary p = row[1];
				int64_t h = std::max<int64_t>(I(get(p, "hmp", (int64_t)0)), 1);
				return { py::floordiv(I(p["xmp"]), (int64_t)8192), py::floordiv(I(p["ymp"]) + h - 1, (int64_t)8192) };
			}
		}
		ok = false;
		return { 0, 0 };
	};
	auto same_spot = [](const Variant &a, const Variant &b) {
		Array u = a, v = b;
		return u.size() == 2 && v.size() == 2 && I(u[0]) == I(v[0]) && I(u[1]) == I(v[1]);
	};
	// procgen.fixed_hop: 0 none, 1 *hop set, -1 the two pads disagree or a
	// fixed target is not the chamber on the other side
	auto fixed_hop = [&](const Dictionary &pc, int64_t pad, const Dictionary &c, int64_t inpad, Cell *hop) {
		Dictionary pf = pc["fixed"], cf = c["fixed"];
		String ps = py::str(std::to_string(pad)), cs = py::str(std::to_string(inpad));
		bool have = false;
		if (pf.has(ps)) {
			Dictionary f = pf[ps];
			Array h = f["hop"];
			*hop = { I(h[0]), I(h[1]) };
			have = true;
			if (f.has("target")) {
				Array tg = f["target"];
				if ((String)c["layout"] != (String)tg[0] || !same_spot(((Dictionary)c["spots"])[cs], tg[1])) {
					return -1;
				}
			}
		}
		if (cf.has(cs)) {
			Dictionary f = cf[cs];
			Array h = f["hop"];
			Cell mine = { -I(h[0]), -I(h[1]) };
			if (have && *hop != mine) {
				return -1;
			}
			*hop = mine;
			have = true;
			if (f.has("target")) {
				Array tg = f["target"];
				if ((String)pc["layout"] != (String)tg[0] || !same_spot(((Dictionary)pc["spots"])[ps], tg[1])) {
					return -1;
				}
			}
		}
		return have ? 1 : 0;
	};
	auto layout = [&](const Dictionary &tt, const std::vector<int64_t> &pk, bool strict, std::vector<int64_t> &px, std::vector<int64_t> &py_) {
		px.clear();
		py_.clear();
		Array tn = tt["nodes"];
		std::map<int64_t, Cell> parent;
		for (int64_t k = 0; k < tn.size(); k++) {
			Array children = ((Dictionary)tn[k])["children"];
			for (int64_t slot = 0; slot < children.size(); slot++) {
				parent[I(children[slot])] = { k, slot };
			}
		}
		const int64_t RING = 48;
		std::unordered_set<uint64_t> occ_i, occ_w;
		int64_t right = INT64_MIN;
		for (size_t k = 0; k < pk.size(); k++) {
			Dictionary c = chambers[pk[k]];
			auto interior = cells_of(c["interior"]);
			auto walls = cells_of(c["walls"]);
			auto free = [&](int64_t sx, int64_t sy) {
				for (auto &q : interior) {
					uint64_t kk = key(q.first + sx, q.second + sy);
					if (occ_i.count(kk) || occ_w.count(kk)) {
						return false;
					}
				}
				for (auto &q : walls) {
					if (occ_i.count(key(q.first + sx, q.second + sy))) {
						return false;
					}
				}
				return true;
			};
			std::vector<Cell> cands;
			bool fixed = false;
			auto f = parent.find((int64_t)k);
			if (f == parent.end()) {
				cands.push_back({ 0, 0 });
			} else {
				Dictionary pc = chambers[pk[(size_t)f->second.first]];
				int64_t slot = f->second.second;
				int64_t pad = I(((Array)pc["out_pads"])[slot]), inpad = I(c["in_pad"]);
				Cell o = pad_cell(pc, pad);
				o.first += px[(size_t)f->second.first];
				o.second += py_[(size_t)f->second.first];
				Cell in = pad_cell(c, inpad);
				Array a = ((Array)pc["out_offsets"])[slot], b = c["in_offset"];
				std::vector<Cell> offsets = { { I(a[0]), I(a[1]) }, { I(b[0]), I(b[1]) } };
				offsets.push_back({ -offsets[0].first, offsets[0].second });
				offsets.push_back({ -offsets[1].first, offsets[1].second });
				if (strict) {
					Cell hop;
					int r = fixed_hop(pc, pad, c, inpad, &hop);
					if (r < 0) {
						return false;
					}
					if (r > 0) {
						offsets = { hop };
						fixed = true;
					}
				}
				for (auto &d : offsets) {
					Cell sh = { o.first + d.first - in.first, o.second + d.second - in.second };
					if (std::find(cands.begin(), cands.end(), sh) == cands.end()) {
						cands.push_back(sh);
					}
				}
			}
			bool placed = false;
			Cell place;
			for (auto &sh : cands) {
				if (free(sh.first, sh.second)) {
					place = sh;
					placed = true;
					break;
				}
			}
			if (!placed && fixed) {
				return false;
			}
			for (int64_t r = 1; !placed && r <= RING; r++) {
				std::vector<Cell> ring;
				for (int64_t dx = -r; dx <= r; dx++) {
					for (int64_t dy = -r; dy <= r; dy++) {
						if (std::max(std::llabs(dx), std::llabs(dy)) == r) {
							ring.push_back({ dx, dy });
						}
					}
				}
				std::sort(ring.begin(), ring.end(), [](const Cell &u, const Cell &v) {
					// procgen.ring: (|dx| + |dy|, dx, dy)
					return std::make_tuple(std::llabs(u.first) + std::llabs(u.second), u.first, u.second)
							< std::make_tuple(std::llabs(v.first) + std::llabs(v.second), v.first, v.second);
				});
				for (auto &d : ring) {
					if (free(cands[0].first + d.first, cands[0].second + d.second)) {
						place = { cands[0].first + d.first, cands[0].second + d.second };
						placed = true;
						break;
					}
				}
			}
			if (!placed) {
				// beyond the rings: right of everything placed, level with the preferred place
				int64_t lox = INT64_MAX;
				for (auto &q : interior) {
					lox = std::min(lox, q.first);
				}
				for (auto &q : walls) {
					lox = std::min(lox, q.first);
				}
				place = { right + 2 - lox, cands[0].second };
			}
			px.push_back(place.first);
			py_.push_back(place.second);
			for (auto &q : interior) {
				occ_i.insert(key(q.first + place.first, q.second + place.second));
				right = std::max(right, q.first + place.first);
			}
			for (auto &q : walls) {
				occ_w.insert(key(q.first + place.first, q.second + place.second));
				right = std::max(right, q.first + place.first);
			}
		}
		return true;
	};

	Dictionary t;
	std::vector<int64_t> picks;
	std::vector<int64_t> px, py_;
	int64_t tries_used = 0;
	for (int64_t attempt = 0; attempt < tries; attempt++) {
		Dictionary tt = templates[rng.choices_weighted(weights, 1)[0]];
		Array tn = tt["nodes"];
		std::vector<int64_t> pk;
		for (int64_t k = 0; k < tn.size(); k++) {
			Array options = catalogue[((Dictionary)tn[k])["sig"]];
			pk.push_back(I(options[rng.choice_index(options.size())]));
		}
		std::map<std::string, int64_t> mix;
		int64_t total = 0;
		for (int64_t i : pk) {
			Dictionary m = ((Dictionary)chambers[i])["mix"];
			Array vids = m.keys();
			for (int64_t j = 0; j < vids.size(); j++) {
				mix[py::utf8(vids[j])] += I(m[vids[j]]);
				total += I(m[vids[j]]);
			}
		}
		bool fits = (std::llabs(total - target) <= std::max<int64_t>(3, target / 5) || attempt >= tries / 2) && lo <= total && total <= hi;
		for (auto &kv : mix) {
			String vid = py::str(kv.first);
			if (kv.second > (most.has(vid) ? I(most[vid]) : 0)) {
				fits = false;
			}
		}
		if (fits && layout(tt, pk, true, px, py_)) {
			t = tt;
			picks = pk;
			tries_used = attempt + 1;
			break;
		}
	}
	if (t.is_empty()) {
		// the template's own chambers: a recorded room
		t = templates[0];
		Array tn = t["nodes"];
		for (int64_t k = 0; k < tn.size(); k++) {
			picks.push_back(I(((Dictionary)tn[k])["chamber"]));
		}
		layout(t, picks, false, px, py_);
	}
	Array nodes = t["nodes"];
	std::vector<Dictionary> picked;
	for (int64_t i : picks) {
		picked.push_back(chambers[i]);
	}

	// 3. fresh ids, shifted objects, remapped switches and specs
	std::map<int64_t, Dictionary> objects;
	Dictionary switches;
	Dictionary specs;
	const char *SPEC_KEYS[] = { "spawner_specs", "laser_specs", "turret_specs" };
	for (const char *key : SPEC_KEYS) {
		specs[key] = Dictionary();
	}
	Array doors, telepads;
	std::vector<std::map<int64_t, int64_t>> maps;
	std::vector<std::vector<int64_t>> piece_ids;
	std::vector<int64_t> sdx, sdy;
	int64_t next_id = 0;
	Dictionary marker;
	for (size_t k = 0; k < picked.size(); k++) {
		Dictionary c = picked[k];
		const int64_t dx = px[k] * cell, dy = py_[k] * cell;
		sdx.push_back(dx);
		sdy.push_back(dy);
		Variant start = c["start"];
		const int64_t skip = start.get_type() == Variant::DICTIONARY ? I(((Dictionary)start)["spawn_marker"]) : INT64_MIN;
		Array objs = c["objects"];
		std::map<int64_t, int64_t> mapping;
		for (int64_t j = 0; j < objs.size(); j++) {
			int64_t oid = I(((Array)objs[j])[0]);
			if (oid != skip) {
				mapping[oid] = ++next_id;
			}
		}
		Array pieces = c["pieces"];
		std::vector<int64_t> ids;
		for (int64_t j = 0; j < pieces.size(); j++) {
			ids.push_back(++next_id);
		}
		for (int64_t j = 0; j < objs.size(); j++) {
			Array row = objs[j];
			int64_t oid = I(row[0]);
			Dictionary p = shifted(row[1], dx, dy);
			if (oid == skip) {
				marker = p;
				continue;
			}
			Variant move = get(p, "move");
			if (move.get_type() == Variant::DICTIONARY) {
				Variant rel = get((Dictionary)move, "relativeto");
				if (rel.get_type() == Variant::DICTIONARY && ((Dictionary)rel).has("objid") && mapping.count(I(((Dictionary)rel)["objid"]))) {
					((Dictionary)rel)["objid"] = mapping[I(((Dictionary)rel)["objid"])];
				}
			}
			objects[mapping[oid]] = p;
		}
		for (int64_t j = 0; j < pieces.size(); j++) {
			objects[ids[(size_t)j]] = shifted(pieces[j], dx, dy);
		}
		Dictionary sw = c["switches"];
		Array sids = sw.keys();
		for (int64_t j = 0; j < sids.size(); j++) {
			Dictionary s = py::deepcopy(sw[sids[j]]);
			int64_t id = lookup(mapping, String(sids[j]).to_int(), &ok);
			Array targets = get(s, "targets", Array()), out_targets;
			for (int64_t q = 0; q < targets.size(); q++) {
				if (mapping.count(I(targets[q]))) {
					out_targets.push_back(mapping[I(targets[q])]);
				}
			}
			s["targets"] = out_targets;
			s["flag"] = py::str("switch:" + std::to_string(id));
			Array proofs = get(s, "proofs", Array());
			for (int64_t q = 0; q < proofs.size(); q++) {
				Dictionary proof = proofs[q];
				Dictionary moves = get(proof, "door_moves", Dictionary()), out_moves;
				Array door_ids = moves.keys();
				for (int64_t m = 0; m < door_ids.size(); m++) {
					Dictionary mv = moves[door_ids[m]];
					Dictionary to = get(mv, "to", Dictionary());
					if (to.has("xmp")) {
						to["xmp"] = plus(to["xmp"], dx);
					}
					if (to.has("ymp")) {
						to["ymp"] = plus(to["ymp"], dy);
					}
					int64_t door = String(door_ids[m]).to_int();
					if (mapping.count(door)) {
						out_moves[py::str(std::to_string(mapping[door]))] = mv;
					}
				}
				proof["door_moves"] = out_moves;
			}
			switches[id] = s;
		}
		Dictionary cs = c["specs"];
		for (const char *key : SPEC_KEYS) {
			Dictionary from = cs[key], to = specs[key];
			Array keys = from.keys();
			for (int64_t j = 0; j < keys.size(); j++) {
				Dictionary v = py::deepcopy(from[keys[j]]);
				if (std::string(key) == "spawner_specs") {
					if (py::truthy(get(v, "spawn_left_range_mp"))) {
						Array range = v["spawn_left_range_mp"], moved;
						for (int64_t q = 0; q < range.size(); q++) {
							moved.push_back(plus(range[q], dx));
						}
						v["spawn_left_range_mp"] = moved;
					}
					if (get(v, "spawn_feet_mp").get_type() != Variant::NIL) {
						v["spawn_feet_mp"] = plus(v["spawn_feet_mp"], dy);
					}
				}
				to[py::str(std::to_string(lookup(mapping, String(keys[j]).to_int(), &ok)))] = v;
			}
		}
		for (const char *key : { "doors", "telepads" }) {
			Array from = c[key];
			for (int64_t j = 0; j < from.size(); j++) {
				(std::string(key) == "doors" ? doors : telepads).push_back(lookup(mapping, I(from[j]), &ok));
			}
		}
		maps.push_back(mapping);
		piece_ids.push_back(ids);
	}
	const int64_t marker_id = ++next_id;
	if (marker.is_empty() || !ok) {
		*error = "eub_run chambers: " + role + " room " + std::to_string(seed) + " lost its spawn marker or an id";
		return Dictionary();
	}
	objects[marker_id] = marker;

	// telepads: the template's tree, both ways, then each chamber's own pairs
	std::vector<std::pair<int64_t, int64_t>> pairs;
	for (size_t k = 0; k < picked.size(); k++) {
		Dictionary c = picked[k];
		Array children = ((Dictionary)nodes[(int64_t)k])["children"];
		Array out_pads = c["out_pads"];
		for (int64_t slot = 0; slot < children.size(); slot++) {
			size_t child = (size_t)I(children[slot]);
			int64_t out_pad = lookup(maps[k], I(out_pads[slot]), &ok);
			int64_t in_pad = lookup(maps[child], I(picked[child]["in_pad"]), &ok);
			pairs.push_back({ out_pad, in_pad });
			pairs.push_back({ in_pad, out_pad });
		}
		Array internal = c["internal_pairs"];
		for (int64_t j = 0; j < internal.size(); j++) {
			Array pr = internal[j];
			pairs.push_back({ lookup(maps[k], I(pr[0]), &ok), lookup(maps[k], I(pr[1]), &ok) });
		}
	}
	std::map<int64_t, int64_t> anchor_of;
	std::set<int64_t> was_linked, linked;
	for (size_t k = 0; k < picked.size(); k++) {
		Dictionary c = picked[k];
		Array objs = c["objects"];
		for (int64_t j = 0; j < objs.size(); j++) {
			Array row = objs[j];
			if (get((Dictionary)row[1], "vid") == Variant("dumb.telepad")) {
				int64_t oid = I(row[0]);
				bool found = true;
				int64_t anchor = lookup(maps[k], oid - 1, &found);
				if (found) {
					anchor_of[maps[k][oid]] = anchor;
				}
			}
		}
		Array lp = c["linked_pads"];
		for (int64_t j = 0; j < lp.size(); j++) {
			was_linked.insert(lookup(maps[k], I(lp[j]), &ok));
		}
	}
	Array telepad_pairs;
	for (auto &pr : pairs) {
		if (!anchor_of.count(pr.first) || !anchor_of.count(pr.second)) {
			ok = false;
			continue;
		}
		Dictionary &anchor = objects[anchor_of[pr.first]];
		Dictionary reaction = get(anchor, "interactreaction", Dictionary());
		Dictionary teleport;
		teleport["worldid"] = (int64_t)1;
		teleport["objid"] = anchor_of[pr.second];
		reaction["teleport"] = teleport;
		anchor["interactreaction"] = reaction;
		Dictionary tp;
		tp["destination"] = anchor_of[pr.second];
		tp["destination_pad"] = pr.second;
		tp["source"] = pr.first;
		telepad_pairs.push_back(tp);
		linked.insert(pr.first);
	}
	for (int64_t p : was_linked) {
		if (!linked.count(p)) {
			ok = false;
		}
	}
	if (!ok) {
		*error = "eub_run chambers: " + role + " room " + std::to_string(seed) + " left a telepad or an id unlinked";
		return Dictionary();
	}

	// 4. the ways in and out
	Dictionary links, entries, support;
	int64_t source_spawn = 0;
	auto remap_support = [&](size_t k, const Dictionary &from) {
		Dictionary s = py::deepcopy(from);
		if (get(s, "anchor_objid").get_type() != Variant::NIL) {
			s["anchor_objid"] = lookup(maps[k], I(s["anchor_objid"]), &ok);
		}
		if (get(s, "support_objid").get_type() != Variant::NIL) {
			bool found = true;
			int64_t id = lookup(maps[k], I(s["support_objid"]), &found);
			s["support_objid"] = found ? Variant(id) : Variant();
		}
		Array point = s["native_anchor_point_mp"], moved;
		moved.push_back(plus(point[0], sdx[k]));
		moved.push_back(plus(point[1], sdy[k]));
		s["native_anchor_point_mp"] = moved;
		s["feet_y"] = plus(s["feet_y"], sdy[k]);
		return s;
	};
	auto point = [&](size_t k, const Array &p) {
		Array out;
		out.push_back(plus(p[0], sdx[k]));
		out.push_back(plus(p[1], sdy[k]));
		return out;
	};
	for (size_t k = 0; k < picked.size(); k++) {
		Dictionary c = picked[k];
		for (int side = 0; side < 2; side++) {
			Variant dv = c[side == 0 ? "start" : "end"];
			Variant neighbour = R[side == 0 ? "previous" : "following"];
			if (dv.get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary d = dv;
			Dictionary link = py::deepcopy(d["link"]);
			if (!py::truthy(get(link, "external"))) {
				link["destination"] = neighbour;
				link["entry"] = py::str(role);
			}
			links[lookup(maps[k], I(d["door"]), &ok)] = link;
			if (get(d, "entry_key").get_type() != Variant::NIL && neighbour.get_type() != Variant::NIL) {
				entries[neighbour] = point(k, d["entry"]);
				Dictionary s = remap_support(k, d["support"]);
				if (d.has("support_piece")) {
					s["support_objid"] = piece_ids[k][(size_t)I(d["support_piece"])];
				}
				support[neighbour] = s;
			}
			if (side == 0) {
				entries["default"] = point(k, d["default"]);
				support["default"] = remap_support(k, d["default_support"]);
				source_spawn = lookup(maps[k], I(d["source_spawn"]), &ok);
			}
		}
	}
	if (!ok || !entries.has("default")) {
		*error = "eub_run chambers: " + role + " room " + std::to_string(seed) + " has no way in";
		return Dictionary();
	}

	Dictionary out_objects;
	int64_t x0 = INT64_MAX, y0 = INT64_MAX, x1 = INT64_MIN, y1 = INT64_MIN;
	Dictionary inventory_counts;
	std::map<std::string, int64_t> inventory;
	for (auto &kv : objects) {
		out_objects[kv.first] = kv.second;
		const Dictionary &p = kv.second;
		int64_t x = I(get(p, "xmp", (int64_t)0)), y = I(get(p, "ymp", (int64_t)0));
		x0 = std::min(x0, x);
		y0 = std::min(y0, y);
		x1 = std::max(x1, x + I(get(p, "wmp", (int64_t)0)));
		y1 = std::max(y1, y + I(get(p, "hmp", (int64_t)0)));
		if (py::eq(get(p, "ownertype"), (int64_t)2) && py::truthy(get(p, "vid"))) {
			inventory[py::utf8(p["vid"])] += 1;
		}
	}
	for (auto &kv : inventory) {
		inventory_counts[py::str(kv.first)] = kv.second;
	}
	Array chamber_names;
	for (auto &c : picked) {
		chamber_names.push_back(py::str(py::utf8(c["source"]) + "#" + std::to_string(I(c["chamber"]))));
	}
	Dictionary metadata = py::deepcopy(t["metadata"]);
	Array bounds;
	for (int64_t v : { x0, y0, x1, y1 }) {
		bounds.push_back(v);
	}
	metadata["bounds_mp"] = bounds;
	metadata["dynamic_id_start"] = marker_id + 1000;
	metadata["max_objid"] = marker_id;
	metadata["object_count"] = (int64_t)objects.size();
	metadata["spawn_marker_id"] = marker_id;
	metadata["source_spawn_id"] = source_spawn;
	metadata["entry_support"] = support;
	metadata["encounter_managed_initial_ids"] = Array();
	metadata["initial_npc_inventory"] = inventory_counts;
	Dictionary source;
	source["chambers"] = chamber_names;
	source["template"] = t["source"];
	metadata["source"] = source;
	Dictionary generation;
	generation["mode"] = "eub-chamber-assembly";
	generation["seed"] = seed;
	generation["template"] = t["source"];
	generation["chambers"] = chamber_names.duplicate();
	generation["tries"] = tries_used;
	generation["geometry_changed"] = true;
	generation["catalogue_version"] = data["content_version"];
	generation["evidence"] = "USER-STATED \"make sure eub is also procedurally generated\"; MEASURED live EUB rooms never repeat and are recorded chambers joined by telepads (research/tools/eub_gen)";
	metadata["generation"] = generation;
	Dictionary world = py::deepcopy(t["world"]);
	((Dictionary)world["spawnobj_"])["objid_"] = marker_id;

	Dictionary mechanics;
	mechanics["doors"] = doors;
	mechanics["elevators"] = Array();
	mechanics["laser_specs"] = specs["laser_specs"];
	mechanics["spawner_specs"] = specs["spawner_specs"];
	mechanics["telepad_pairs"] = telepad_pairs;
	mechanics["telepads"] = telepads;
	mechanics["turret_specs"] = specs["turret_specs"];
	Dictionary room;
	room["anchors"] = py::deepcopy(entries);
	room["creators"] = Dictionary();
	room["entries"] = entries;
	room["links"] = links;
	room["mechanics"] = mechanics;
	room["metadata"] = metadata;
	room["objects"] = out_objects;
	room["role"] = py::str(role);
	room["schema"] = t["schema"];
	room["spawn"] = ((Array)entries["default"]).duplicate();
	room["switches"] = switches;
	room["variant"] = py::str("eubgen-" + role + "-" + std::to_string(seed));
	room["world"] = world;
	return room;
}

} // namespace eub
} // namespace fullrun
