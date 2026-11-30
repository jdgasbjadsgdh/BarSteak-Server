#include "efc_floor.h"

#include "rw_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2i.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace godot;

namespace efc_floor {

const int64_t MP = 512;
const int64_t FOOT_W = 10240;
const int64_t FOOT_H = 20480;

struct Port {
	Variant side; // compared raw, as the script does (ports[m].side == OPPOSITE[port.side])
	String side_text;
	int64_t seam = 0, lo = 0, hi = 0, width = 0;
};

struct Part {
	String sig;
	bool entrance = false, exit = false;
	std::vector<Port> ports;
	std::vector<Vector2i> cells;
	Array objects;
};

struct Placed {
	int part = 0;
	Vector2i at;
	std::vector<bool> used;
	int64_t index = 0;
};

int64_t key(const Vector2i &c) {
	return (int64_t(c.x) << 32) ^ int64_t(uint32_t(c.y));
}

String opposite(const String &side) {
	if (side == "left") return "right";
	if (side == "right") return "left";
	if (side == "up") return "down";
	if (side == "down") return "up";
	return String();
}

// int(x) of a Dictionary's value with a default
bool int_of(const Dictionary &d, const char *name, int64_t fallback, int64_t &out) {
	const Variant v = d.get(name, fallback);
	if (!rw::num_ok(v)) return false;
	out = rw::as_int(v);
	return true;
}

struct Builder {
	Dictionary data;
	Dictionary parts_data;
	Dictionary index_of; // sig -> parts index
	std::vector<Part> parts;
	Ref<RandomNumberGenerator> rng;
	std::vector<Placed> placed;
	std::unordered_set<int64_t> taken;
	std::unordered_map<int64_t, std::pair<int64_t, int64_t>> reserved;
	bool error = false;

	// parts[sig] read whole; false where it cannot be read (left to the script)
	bool part_of(const Variant &sig, int &out) {
		if (!rw::is_text(sig)) return false;
		if (index_of.has(sig)) {
			out = int(int64_t(index_of[sig]));
			return true;
		}
		if (!parts_data.has(sig) || !rw::is_dict(parts_data[sig])) return false;
		const Dictionary p = parts_data[sig];
		Variant entrance, exit, ports, cells, objects;
		if (!rw::member(p, "entrance", entrance) || !rw::member(p, "exit", exit) || !rw::member(p, "ports", ports) ||
				!rw::member(p, "cells", cells) || !rw::member(p, "objects", objects))
			return false;
		if (ports.get_type() != Variant::ARRAY || cells.get_type() != Variant::ARRAY || objects.get_type() != Variant::ARRAY) return false;
		Part part;
		part.sig = sig;
		part.entrance = entrance.booleanize();
		part.exit = exit.booleanize();
		const Array port_rows = ports;
		for (int64_t i = 0; i < port_rows.size(); ++i) {
			if (!rw::is_dict(port_rows[i])) return false;
			const Dictionary row = port_rows[i];
			Port port;
			Variant seam, lo, hi, width;
			if (!rw::member(row, "side", port.side) || !rw::str_ok(port.side) || !rw::member(row, "seam", seam) || !rw::member(row, "lo", lo) ||
					!rw::member(row, "hi", hi) || !rw::member(row, "width", width))
				return false;
			if (!rw::num_ok(seam) || !rw::num_ok(lo) || !rw::num_ok(hi) || !rw::num_ok(width)) return false;
			port.side_text = String(port.side);
			if (opposite(port.side_text).is_empty()) return false; // OPPOSITE[port.side] would stop the script
			port.seam = rw::as_int(seam);
			port.lo = rw::as_int(lo);
			port.hi = rw::as_int(hi);
			port.width = rw::as_int(width);
			part.ports.push_back(port);
		}
		const Array cell_rows = cells;
		for (int64_t i = 0; i < cell_rows.size(); ++i) {
			Variant x, y;
			if (!rw::row_at(cell_rows[i], 0, x) || !rw::row_at(cell_rows[i], 1, y) || !rw::num_ok(x) || !rw::num_ok(y)) return false;
			part.cells.push_back(Vector2i(int32_t(rw::as_int(x)), int32_t(rw::as_int(y))));
		}
		part.objects = objects;
		for (int64_t i = 0; i < part.objects.size(); ++i)
			if (!rw::is_dict(part.objects[i])) return false;
		out = int(parts.size());
		index_of[sig] = int64_t(out);
		parts.push_back(part);
		return true;
	}

	// the cells just beyond a transition (its span and one cell either side)
	std::vector<Vector2i> outside(const Vector2i &at, const Port &port) const {
		std::vector<Vector2i> out;
		for (int64_t t = port.lo - 1; t < port.hi + 2; ++t) {
			if (port.side_text == "right") out.push_back(Vector2i(int32_t(at.x + port.seam), int32_t(at.y + t)));
			else if (port.side_text == "left") out.push_back(Vector2i(int32_t(at.x + port.seam - 1), int32_t(at.y + t)));
			else if (port.side_text == "down") out.push_back(Vector2i(int32_t(at.x + t), int32_t(at.y + port.seam)));
			else if (port.side_text == "up") out.push_back(Vector2i(int32_t(at.x + t), int32_t(at.y + port.seam - 1)));
		}
		return out;
	}

	int64_t put(int part, const Vector2i &at, int64_t port) {
		Placed entry;
		entry.part = part;
		entry.at = at;
		entry.index = int64_t(placed.size());
		entry.used.assign(parts[part].ports.size(), false);
		if (port >= 0) entry.used[port] = true;
		for (const Vector2i &c : parts[part].cells) taken.insert(key(c + at));
		const std::vector<Port> &ports = parts[part].ports;
		for (int64_t n = 0; n < int64_t(ports.size()); ++n) {
			if (n == port) continue;
			for (const Vector2i &cell : outside(at, ports[n])) reserved[key(cell)] = { entry.index, n };
		}
		placed.push_back(entry);
		return entry.index;
	}

	std::vector<std::pair<int64_t, int64_t>> open_ports() const {
		std::vector<std::pair<int64_t, int64_t>> out;
		for (const Placed &p : placed)
			for (int64_t n = 0; n < int64_t(p.used.size()); ++n)
				if (!p.used[n]) out.push_back({ p.index, n });
		return out;
	}

	template <typename T>
	void shuffle(std::vector<T> &items) {
		for (int64_t i = int64_t(items.size()) - 1; i > 0; --i) {
			const int64_t j = rng->randi_range(0, int32_t(i));
			std::swap(items[i], items[j]);
		}
	}

	Vector2i join(const Vector2i &at, const Port &at_port, const Port &port) const {
		if (at_port.side_text == "left" || at_port.side_text == "right")
			return Vector2i(int32_t(at.x + at_port.seam - port.seam), int32_t(at.y + at_port.lo - port.lo));
		return Vector2i(int32_t(at.x + at_port.lo - port.lo), int32_t(at.y + at_port.seam - port.seam));
	}

	int64_t try_part(const std::vector<int> &choices, int64_t at, int64_t n) {
		const Port port = parts[placed[at].part].ports[n];
		const String wanted = opposite(port.side_text);
		std::vector<std::pair<int, int64_t>> options;
		for (int sig : choices) {
			const std::vector<Port> &ports = parts[sig].ports;
			for (int64_t m = 0; m < int64_t(ports.size()); ++m)
				if (rw::is_text(ports[m].side) && String(ports[m].side) == wanted && ports[m].width == port.width) options.push_back({ sig, m });
		}
		shuffle(options);
		const std::pair<int64_t, int64_t> mine = { placed[at].index, n };
		for (const std::pair<int, int64_t> &option : options) {
			const Part &part = parts[option.first];
			const Vector2i origin = join(placed[at].at, port, part.ports[option.second]);
			bool clear = true;
			for (const Vector2i &c : part.cells) {
				const int64_t cell = key(c + origin);
				if (taken.count(cell)) {
					clear = false;
					break;
				}
				auto found = reserved.find(cell);
				if (found != reserved.end() && found->second != mine) {
					clear = false;
					break;
				}
			}
			// its own open transitions need their outside strips free as well
			for (int64_t m = 0; m < int64_t(part.ports.size()) && clear; ++m) {
				if (m == option.second) continue;
				for (const Vector2i &cell : outside(origin, part.ports[m]))
					if (taken.count(key(cell))) {
						clear = false;
						break;
					}
			}
			if (!clear) continue;
			placed[at].used[n] = true;
			return put(option.first, origin, option.second);
		}
		return -1;
	}

	int64_t attach_from(const std::vector<int> &choices, int64_t from, bool onward) {
		std::vector<std::pair<int64_t, int64_t>> open, rest;
		for (const std::pair<int64_t, int64_t> &item : open_ports()) (item.first == from && onward ? open : rest).push_back(item);
		shuffle(open);
		shuffle(rest);
		open.insert(open.end(), rest.begin(), rest.end());
		for (const std::pair<int64_t, int64_t> &item : open) {
			const int64_t made = try_part(choices, item.first, item.second);
			if (made >= 0) return made;
		}
		return -1;
	}

	void branch(int64_t at, int64_t n, const std::vector<int> &mids, const std::vector<int> &ends) {
		const int64_t depth = rng->randi_range(0, 2);
		for (int64_t d = 0; d < depth; ++d) {
			const int64_t made = try_part(mids, at, n);
			if (made < 0) break;
			std::vector<int64_t> free;
			for (int64_t m = 0; m < int64_t(placed[made].used.size()); ++m)
				if (!placed[made].used[m]) free.push_back(m);
			if (free.empty()) return;
			at = made;
			n = free[int64_t(rng->randi()) % int64_t(free.size())];
		}
		try_part(ends, at, n);
	}

	// one assembly; false on a dead end (the script's []), `error` where it stops
	bool assemble(const String &role) {
		placed.clear();
		taken.clear();
		reserved.clear();
		Variant baskets_v, lengths_table;
		if (!rw::member(data, "baskets", baskets_v) || !rw::is_dict(baskets_v)) return !(error = true);
		const Dictionary baskets = baskets_v;
		if (!baskets.has(role) || baskets[role].get_type() != Variant::ARRAY) return !(error = true);
		const Array basket = baskets[role];
		std::vector<int> entrances, exits, mids, ends, whole;
		for (int64_t i = 0; i < basket.size(); ++i) {
			int part = 0;
			if (!part_of(basket[i], part)) return !(error = true);
			const Part &p = parts[part];
			if (p.entrance && p.exit) whole.push_back(part);
			else if (p.entrance) entrances.push_back(part);
			else if (p.exit) exits.push_back(part);
			else if (p.ports.size() >= 2) mids.push_back(part);
			else if (p.ports.size() == 1) ends.push_back(part);
		}
		if (!rw::member(data, "lengths", lengths_table) || !rw::is_dict(lengths_table)) return !(error = true);
		Array fallback;
		fallback.append(int64_t(1));
		fallback.append(int64_t(1));
		const Variant lengths_v = Dictionary(lengths_table).get(role, fallback);
		Variant low, high;
		if (!rw::row_at(lengths_v, 0, low) || !rw::row_at(lengths_v, 1, high) || !rw::num_ok(low) || !rw::num_ok(high)) return !(error = true);
		const int64_t total = rng->randi_range(int32_t(rw::as_int(low)), int32_t(rw::as_int(high)));
		bool pick_whole = entrances.empty();
		if (!pick_whole && !whole.empty()) pick_whole = double(rng->randf()) < double(whole.size()) / double(whole.size() + entrances.size());
		const std::vector<int> &first = pick_whole ? whole : entrances;
		const int64_t roll = int64_t(rng->randi());
		if (first.empty()) return !(error = true); // `rng.randi() % 0`
		put(first[roll % int64_t(first.size())], Vector2i(), -1);
		if (!pick_whole) {
			const int64_t main = std::max<int64_t>(1, int64_t(std::round(double(total) * 0.6)) - 1);
			int64_t tip = 0;
			for (int64_t step = 0; step < main; ++step) {
				const int64_t made = attach_from(mids, tip, true);
				if (made < 0) return false;
				tip = made;
			}
			if (attach_from(exits, tip, false) < 0) return false;
		}
		// side branches until the floor is as big as a recorded one
		int64_t guard = 0;
		while (int64_t(placed.size()) < total && guard < 40) {
			guard += 1;
			const std::vector<std::pair<int64_t, int64_t>> open = open_ports();
			if (open.empty()) break;
			const std::pair<int64_t, int64_t> at = open[int64_t(rng->randi()) % int64_t(open.size())];
			branch(at.first, at.second, mids, ends);
		}
		return true;
	}
};

Array rect_of(const Dictionary &p, bool &ok) {
	Array r;
	for (const char *name : { "xmp", "ymp", "wmp", "hmp" }) {
		int64_t v = 0;
		if (!int_of(p, name, 0, v)) ok = false;
		r.append(v);
	}
	return r;
}

struct Rect4 {
	int64_t x = 0, y = 0, w = 0, h = 0;
};

bool rect(const Dictionary &p, Rect4 &out) {
	return int_of(p, "xmp", 0, out.x) && int_of(p, "ymp", 0, out.y) && int_of(p, "wmp", 0, out.w) && int_of(p, "hmp", 0, out.h);
}

bool overlaps(const Rect4 &a, const Rect4 &b, int64_t slack) {
	return a.x - slack < b.x + b.w && b.x - slack < a.x + a.w && a.y - slack < b.y + b.h && b.y - slack < a.y + a.h;
}

Array arrival(const Rect4 &r) {
	Array out;
	out.append(r.x + r.w / 2 - FOOT_W / 2);
	out.append(r.y + r.h - FOOT_H);
	return out;
}

Dictionary link(const String &destination, const char *entry, int64_t door) {
	Dictionary out;
	out["destination"] = destination;
	out["entry"] = entry;
	out["trigger"] = "native-door-boundary";
	out["interaction"] = "native-door-boundary";
	out["door"] = door;
	return out;
}

// _trigger_at: the trigger meeting the door whose bottom is nearest its own
bool trigger_at(const Dictionary &props, const std::vector<int64_t> &triggers, int64_t door, int64_t &best) {
	Rect4 d;
	if (!rect(props[door], d)) return false;
	best = -1;
	double best_gap = std::numeric_limits<double>::infinity();
	for (int64_t t : triggers) {
		Rect4 r;
		if (!rect(props[t], r)) return false;
		if (!overlaps(r, d, 512)) continue;
		const double gap = std::fabs(double(r.y + r.h - d.y - d.h));
		if (gap < best_gap) {
			best_gap = gap;
			best = t;
		}
	}
	return true;
}

} // namespace efc_floor

using namespace efc_floor;

Variant EfcFloor::doors(const Array &objects, const String &prev_role, const String &next_role) {
	Dictionary by_vid;
	std::vector<int64_t> triggers;
	Dictionary props;
	for (int64_t i = 0; i < objects.size(); ++i) {
		Variant id_v, p_v;
		if (!rw::row_at(objects[i], 0, id_v) || !rw::row_at(objects[i], 1, p_v) || !rw::num_ok(id_v) || !rw::is_dict(p_v)) return Variant();
		const int64_t id = rw::as_int(id_v);
		const Dictionary p = p_v;
		props[id] = p;
		const Variant vid_v = p.get("vid", "");
		int64_t trigger = 0;
		if (!rw::str_ok(vid_v) || !int_of(p, "trigger", 0, trigger)) return Variant();
		const String vid = vid_v;
		Array ids = by_vid.get(vid, Array()).duplicate();
		ids.append(id);
		by_vid[vid] = ids;
		if (trigger != 0 && vid.is_empty()) triggers.push_back(id);
	}
	Dictionary links, entries;
	const Array next_doors = by_vid.get("cave.nextDoor", Array());
	const Array keys = props.keys();
	for (int64_t i = 0; i < next_doors.size(); ++i) {
		const int64_t door = next_doors[i];
		int64_t t = -1;
		if (!trigger_at(props, triggers, door, t)) return Variant();
		if (t >= 0 && !next_role.is_empty()) links[String::num_int64(t)] = link(next_role, "default", door);
		Rect4 d;
		if (!rect(props[door], d)) return Variant();
		for (int64_t k = 0; k < keys.size(); ++k) {
			const Dictionary p = props[keys[k]];
			const Variant vid = p.get("vid", "");
			if (!rw::str_ok(vid)) return Variant();
			if (!String(vid).is_empty()) continue;
			int64_t trigger = 0;
			if (!int_of(p, "trigger", 0, trigger)) return Variant();
			if (trigger != 0) continue;
			const Variant spawn = p.get("spawn", false);
			if (!rw::bool_ok(spawn)) return Variant();
			if (rw::as_bool(spawn)) continue;
			int64_t w = 0;
			if (!int_of(p, "wmp", 0, w)) return Variant();
			if (w != 0) continue;
			Rect4 point;
			if (!int_of(p, "xmp", 0, point.x) || !int_of(p, "ymp", 0, point.y)) return Variant();
			point.w = 1;
			point.h = 1;
			if (!overlaps(point, d, 1024)) continue;
			Rect4 r;
			if (!rect(p, r)) return Variant();
			entries["next"] = arrival(r);
		}
	}
	const Array prev_doors = by_vid.get("cave.prevDoor", Array());
	for (int64_t i = 0; i < prev_doors.size(); ++i) {
		const int64_t door = prev_doors[i];
		int64_t t = -1;
		if (!trigger_at(props, triggers, door, t)) return Variant();
		if (t >= 0 && !prev_role.is_empty()) links[String::num_int64(t)] = link(prev_role, "next", door);
	}
	const Array gates = by_vid.get("cave.bossgate", Array());
	for (int64_t i = 0; i < gates.size(); ++i) {
		const int64_t gate = gates[i];
		Rect4 g;
		if (!rect(props[gate], g)) return Variant();
		for (int64_t t : triggers) {
			Rect4 r;
			if (!rect(props[t], r)) return Variant();
			if (overlaps(r, g, 512) && r.y >= g.y + g.h / 2) {
				links[String::num_int64(t)] = link("boss", "default", gate);
				break;
			}
		}
	}
	const Array portals = by_vid.get("lobbyportal", Array());
	for (int64_t i = 0; i < portals.size(); ++i) {
		Dictionary home;
		home["destination"] = "home";
		home["entry"] = "default";
		home["external"] = true;
		home["interaction"] = "interact";
		links[String::num_int64(int64_t(portals[i]))] = home;
	}
	int64_t spawn = -1;
	for (int64_t k = 0; k < keys.size(); ++k) {
		const Variant marker = Dictionary(props[keys[k]]).get("spawn", false);
		if (!rw::bool_ok(marker)) return Variant();
		if (rw::as_bool(marker)) {
			spawn = keys[k];
			break;
		}
	}
	if (spawn >= 0) {
		Rect4 r;
		if (!rect(props[spawn], r)) return Variant();
		entries["default"] = arrival(r);
	} else {
		Array origin;
		origin.append(int64_t(0));
		origin.append(int64_t(0));
		entries["default"] = origin;
	}
	entries["arrival"] = entries["default"];
	if (!entries.has("next")) entries["next"] = entries["default"];
	Array foot;
	foot.append(FOOT_W);
	foot.append(FOOT_H);
	Dictionary metadata;
	metadata["spawn_marker_id"] = spawn;
	metadata["spawn_footprint_mp"] = foot;
	Dictionary out;
	out["links"] = links;
	out["entries"] = entries;
	out["anchors"] = entries;
	out["spawn"] = entries["default"];
	out["metadata"] = metadata;
	return out;
}

Variant EfcFloor::build(const String &role, int64_t run_seed, const String &prev_role, const String &next_role, const Dictionary &data) {
	Builder b;
	b.data = data;
	Variant parts_v;
	if (!rw::member(data, "parts", parts_v) || !rw::is_dict(parts_v)) return Variant();
	b.parts_data = parts_v;
	b.rng.instantiate();
	Array seed_key;
	seed_key.append("efc-floor");
	seed_key.append(run_seed);
	seed_key.append(role);
	b.rng->set_seed(uint64_t(UtilityFunctions::hash(seed_key)));
	bool assembled = false;
	for (int attempt = 0; attempt < 64 && !assembled; ++attempt) {
		assembled = b.assemble(role);
		if (b.error) return Variant();
	}
	// no floor in 64 tries: the script's push_error (left to it)
	if (!assembled) return Variant();

	// the recipe
	int64_t cell = 16;
	if (!int_of(data, "cell", 16, cell)) return Variant();
	cell *= MP;
	Array objects;
	int64_t next_id = 0;
	for (const Placed &p : b.placed) {
		const Part &part = b.parts[p.part];
		const Vector2i shift(int32_t(int64_t(p.at.x) * cell), int32_t(int64_t(p.at.y) * cell));
		for (int64_t i = 0; i < part.objects.size(); ++i) {
			Dictionary q = Dictionary(part.objects[i]).duplicate(true);
			int64_t x = 0, y = 0;
			if (!int_of(q, "xmp", 0, x)) return Variant();
			q["xmp"] = x + shift.x;
			if (!int_of(q, "ymp", 0, y)) return Variant();
			q["ymp"] = y + shift.y;
			next_id += 1;
			Array row;
			row.append(next_id);
			row.append(q);
			objects.append(row);
		}
		// a transition nothing joined is walled across just outside the part
		for (int64_t n = 0; n < int64_t(part.ports.size()); ++n) {
			if (p.used[n]) continue;
			const Port &port = part.ports[n];
			const std::vector<Vector2i> strip = b.outside(p.at, port);
			if (strip.empty()) return Variant(); // strip[0]
			const Vector2i first = strip[0];
			const int64_t span = int64_t(strip.size()) * cell;
			Dictionary wall;
			wall["vid"] = "cave.wall";
			wall["terraintype"] = int64_t(1);
			wall["xmp"] = int64_t(first.x) * cell;
			wall["ymp"] = int64_t(first.y) * cell;
			const bool across = port.side_text == "left" || port.side_text == "right";
			wall["wmp"] = across ? cell : span;
			wall["hmp"] = across ? span : cell;
			next_id += 1;
			Array row;
			row.append(next_id);
			row.append(wall);
			objects.append(row);
		}
	}
	Variant worlds_table;
	if (!rw::member(data, "worlds", worlds_table) || !rw::is_dict(worlds_table)) return Variant();
	const Variant worlds_v = Dictionary(worlds_table).get(role, Array());
	if (worlds_v.get_type() != Variant::ARRAY) return Variant();
	const Array worlds = worlds_v;
	Dictionary dress;
	if (!worlds.is_empty()) {
		const Variant picked = worlds[int64_t(b.rng->randi()) % worlds.size()];
		if (!rw::is_dict(picked)) return Variant();
		dress = picked;
	}
	const Variant props_v = dress.get("props", Dictionary());
	if (!rw::is_dict(props_v)) return Variant();
	Dictionary props = Dictionary(props_v).duplicate(true);
	Array props_key;
	props_key.append(run_seed);
	props_key.append(role);
	props["seed"] = UtilityFunctions::posmod(UtilityFunctions::hash(props_key), 0x7fffffff);
	const Variant door_rows = doors(objects, prev_role, next_role);
	if (door_rows.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary out = door_rows;
	Dictionary metadata = out["metadata"];
	Dictionary world;
	world["map"] = "efc_run";
	world["props"] = props;
	world["decoration"] = dress.get("decoration", Dictionary());
	world["spawn"] = metadata["spawn_marker_id"];
	world["objects"] = objects;
	out["role"] = role;
	out["source_seed"] = rw::as_int(props["seed"]);
	out["sample"] = "parts";
	out["variant"] = role + String("-parts-") + String::num_int64(run_seed);
	out["world"] = world;
	out["dynamic_ids"] = Array();
	out["creators"] = Dictionary();
	out["gate_pairs"] = Dictionary();
	out["switches"] = Dictionary();
	Array placed_rows;
	for (const Placed &p : b.placed) {
		Array row;
		row.append(b.parts[p.part].sig);
		row.append(int64_t(p.at.x));
		row.append(int64_t(p.at.y));
		placed_rows.append(row);
	}
	metadata["dynamic_id_start"] = next_id + 1000;
	metadata["max_objid"] = next_id;
	metadata["layout_kind"] = "efc-parts";
	metadata["parts"] = placed_rows;
	return out;
}

void EfcFloor::_bind_methods() {
	ClassDB::bind_static_method("EfcFloor", D_METHOD("build", "role", "run_seed", "prev_role", "next_role", "data"), &EfcFloor::build);
	ClassDB::bind_static_method("EfcFloor", D_METHOD("doors", "objects", "prev_role", "next_role"), &EfcFloor::doors);
}
