#include "group_arrival.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <algorithm>
#include <limits>
#include <cmath>
#include <map>
#include <vector>

using namespace godot;

namespace {

const double GROUP_RADIUS = 400.0;
const double GROUND_REACH = 160.0;

// The rooms a joiner can arrive in, counted from a run's first (USER-STATED,
// group_arrival.h; MEASURED allowteleport): EFB entry, sector_1, sector_2;
// EFC entry, floor1-3; EFF entry, exploration1, rock_ascent, exploration3.
// The normal Temple (tl_run): none, so 0 -- no recorded floor (0-7) or boss
// room sets allowteleport (MEASURED 2026-11-21, the friend's tl_captures).
// The normal FF (ff_run) the same: MEASURED, its recorded floors 0-3 allow
// teleport, 4 on do not.
int join_rooms(const String &base) {
	if (base == "efb_run" || base == "fb_run") return 3;
	// the normal Underground Base: none (MEASURED, allowteleport is off in
	// all 23 of its recorded rooms; the Elite run's too)
	if (base == "ub_run") return 0;
	if (base == "efc_run" || base == "fc_run") return 4;
	// gy_run (the normal Graveyard): none, as egy_run -- MEASURED, none of the
	// friend's recorded normal Graveyard rooms carries allowteleport
	if (base == "eff_run" || base == "ff_run") return 4;
	// the normal Vanquished (vq_run): none, MEASURED (no allowteleport in any of
	// the 18 recorded rooms; research/docs/VQ_RUN_2026-11-21.md), as EVQ
	if (base == "vq_run") return 0;
	return 0;
}

// WorldRunState.base_map / map_role
String base_map(const String &map) {
	return map.get_slice("@", 0);
}

String map_role(const String &map) {
	return map.get_slice_count("@") > 1 ? map.get_slice("@", 1) : String("entry");
}

// retail_game.gd _instance_of: "efb_run@sector_2#3" -> 3, 0 outside a mission.
int64_t instance_of(const String &key) {
	return key.contains("#") ? key.get_slice("#", 1).to_int() : 0;
}

struct Room {
	bool open = false; // a joiner can arrive here
	int order = -1; // how far along its run
};

struct Context {
	Object *game = nullptr;
	Dictionary locations, rooms, players, downed, hidden;
	String base;
	int cap = 0;
	std::map<String, Room> seen;

	// retail_game.gd _in_group: a living player with a shell, and not an
	// admin who is invisible (/invis, retail_game.gd hidden): a joiner sent
	// to them, or beside them, would show where they are. A room with only
	// hidden players is a room without a group.
	bool in_group(const Variant &other) {
		if (!players.has(other) || downed.has(other) || hidden.has(other)) return false;
		if (bool(game->call("is_spark", other))) return false;
		Object *proxy = players[other];
		return proxy != nullptr && !bool(proxy->call("is_downed"));
	}

	// One of its run's first `cap` rooms, never a boss room.
	const Room &room(const String &key) {
		auto found = seen.find(key);
		if (found != seen.end()) return found->second;
		Room out;
		Dictionary record = rooms.get(key, Dictionary());
		Object *node = record.get("room", Variant());
		if (node != nullptr) {
			String map = node->get("current_map");
			if (base_map(map) == base && !bool(node->call("is_boss_map", map))) {
				Object *cache = node->call("full_run_cache");
				Object *state = cache != nullptr ? (Object *)cache->get("state") : nullptr;
				if (state != nullptr) {
					Array roles = state->call("roles");
					out.order = int(roles.find(map_role(map)));
					out.open = out.order >= 0 && out.order < cap;
				}
			}
		}
		return seen.emplace(key, out).first->second;
	}
};

} // namespace

namespace {

// A room's frame (the Star Cathedral boss room's walls, ceiling and floor are
// 1984-2096 px pieces, maps/sc_boss/templates.json 1-4; its floor lies under
// the kill strip at y 1968): never a spawn on moving ground.
bool frame_piece(const Rect2 &r) {
	return r.size.x > 1200.0 || r.size.y > 600.0;
}

// ground_under's search; `piece` gets the chosen piece's rect.
double top_under(const Dictionary &objects, const Vector2 &feet, bool skip_frame, Rect2 *piece) {
	double top = std::numeric_limits<double>::infinity();
	Array values = objects.values();
	for (int64_t i = 0; i < values.size(); i++) {
		if (values[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary p = values[i];
		int64_t terrain = p.get("terraintype", 0);
		if ((terrain != 1 && terrain != 2) || int64_t(p.get("damage", 0)) > 0 || int64_t(p.get("hitboxdamage", 0)) > 0) continue;
		Rect2 r(double(p.get("xmp", 0)) / 512.0, double(p.get("ymp", 0)) / 512.0, double(p.get("wmp", 0)) / 512.0, double(p.get("hmp", 0)) / 512.0);
		if (r.size.x <= 0.0 || r.size.y <= 0.0 || feet.x < r.position.x || feet.x > r.get_end().x) continue;
		if (skip_frame && frame_piece(r)) continue;
		double y = r.position.y;
		int64_t shape = p.get("shapetype", 0);
		if (shape == 1) y = double(r.get_end().y) - (double(feet.x) - r.position.x) / r.size.x * r.size.y;
		else if (shape == 2) y = double(r.position.y) + (double(feet.x) - r.position.x) / r.size.x * r.size.y;
		if (y >= double(feet.y) - 8.0 && y <= double(feet.y) + GROUND_REACH && y < top) {
			top = y;
			if (piece != nullptr) *piece = shape == 0 ? r : Rect2(feet.x, y, 0.0, 0.0);
		}
	}
	return top;
}

} // namespace

Vector2 GroupArrival::ground_under(const Dictionary &objects, const Vector2 &feet) {
	double top = top_under(objects, feet, false, nullptr);
	if (top == std::numeric_limits<double>::infinity()) return Vector2(INFINITY, INFINITY);
	return Vector2(feet.x, top);
}

namespace {

// The Star Cathedral's boss room, the one boss room a joiner arrives in with
// the group (USER-REQUESTED 2026-11-10: "Also for sc, players who join late
// need to spawn with the group on the platforms"): Elite, normal, or the full
// run's.
bool sc_boss(const String &map) {
	return map == "sc" || map == "sc_boss_elite" || ((base_map(map) == "sc_run" || base_map(map) == "esc_run") && map_role(map) == "boss");
}

// retail_game.gd _room_key for a mission room.
String room_key(const String &map, int64_t instance) {
	String base = base_map(map);
	String suffix = "#" + String::num_int64(instance);
	if (base.ends_with("_run")) return base + "@" + map_role(map) + suffix;
	return map + suffix;
}

// Its platforms move (up to 175 lpx/s, the kernel's MAX_PLATFORM_SPEED_PX_S
// 350 client px/s) and the client draws streamed pieces a buffer behind the
// server (~100 ms: ~18 px). The avatar starts this far above the piece's top
// and drops onto it, so feet never start inside a one-way fragment; and at
// least SC_EDGE in from the piece's ends (INFERRED margins; the sc-boss
// session's notes, sc-boss-platforms-for-group-arrival.md).
const double SC_LIFT = 24.0;
const double SC_EDGE = 16.0;

struct Anchor {
	int near;
	int64_t id;
	Vector2 feet;
};

// The living, present players in room `key` but `id`, those with the most
// others within GROUP_RADIUS first, a tie to the lower id.
std::vector<Anchor> anchors_in(Context &c, const String &key, int64_t id) {
	Array ids = c.locations.keys();
	std::vector<Anchor> out;
	for (int64_t i = 0; i < ids.size(); i++) {
		Variant other = ids[i];
		if (int64_t(other) == id || String(c.locations[other]) != key || !c.in_group(other)) continue;
		Object *proxy = c.players[other];
		if (!bool(proxy->call("is_present"))) continue;
		Vector2 feet = proxy->get("net_feet");
		int near = 0;
		for (int64_t j = 0; j < ids.size(); j++) {
			Variant mate = ids[j];
			if (mate == other || int64_t(mate) == id || String(c.locations[mate]) != key || !c.in_group(mate)) continue;
			Object *mate_proxy = c.players[mate];
			Vector2 mate_feet = mate_proxy->get("net_feet");
			if (mate_feet.distance_to(feet) <= GROUP_RADIUS) near += 1;
		}
		out.push_back({ near, int64_t(other), feet });
	}
	std::stable_sort(out.begin(), out.end(), [](const Anchor &a, const Anchor &b) {
		return a.near > b.near || (a.near == b.near && a.id < b.id);
	});
	return out;
}

// Where in `record` beside the group: the ground under the first anchor that
// stands over any; `anchor` set to it. INF with nobody over ground. On
// moving ground (`moving`, the Star Cathedral): not the room's frame, the
// feet kept SC_EDGE in from the piece's ends.
Vector2 beside(const std::vector<Anchor> &anchors, const Dictionary &objects, int64_t &anchor, bool moving = false) {
	for (const Anchor &a : anchors) {
		Rect2 piece;
		double top = top_under(objects, a.feet, moving, &piece);
		if (top == std::numeric_limits<double>::infinity()) continue;
		anchor = a.id;
		double x = a.feet.x;
		if (moving && piece.size.x > 0.0) {
			double edge = std::min(SC_EDGE, double(piece.size.x) * 0.5);
			x = std::clamp(x, double(piece.position.x) + edge, double(piece.get_end().x) - edge);
		}
		return Vector2(x, top);
	}
	return Vector2(INFINITY, INFINITY);
}

// Nobody standing over a piece (all in the air): the top of the piece nearest
// `near`, with room above it for a player (36 x 16 px clear of other pieces),
// never the void. INF in a room with no pieces.
Vector2 nearest_piece(const Dictionary &objects, const Vector2 &near) {
	std::vector<Rect2> rects;
	Array values = objects.values();
	for (int64_t i = 0; i < values.size(); i++) {
		if (values[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary p = values[i];
		int64_t terrain = p.get("terraintype", 0);
		if ((terrain != 1 && terrain != 2) || int64_t(p.get("damage", 0)) > 0 || int64_t(p.get("hitboxdamage", 0)) > 0) continue;
		Rect2 r(double(p.get("xmp", 0)) / 512.0, double(p.get("ymp", 0)) / 512.0, double(p.get("wmp", 0)) / 512.0, double(p.get("hmp", 0)) / 512.0);
		if (r.size.x > 0.0 && r.size.y > 0.0 && int64_t(p.get("shapetype", 0)) == 0) rects.push_back(r);
	}
	double best = std::numeric_limits<double>::infinity();
	Vector2 out(INFINITY, INFINITY);
	for (const Rect2 &r : rects) {
		// not the room's frame (the SC boss room's walls, ceiling and floor
		// are 1984-2096 px pieces, maps/sc_boss/templates.json 1-4)
		if (r.size.x < 16.0 || frame_piece(r)) continue;
		Vector2 top(r.position.x + r.size.x * 0.5, r.position.y);
		Rect2 body(top.x - 8.0, top.y - 36.0, 16.0, 36.0);
		bool clear = true;
		for (const Rect2 &other : rects) {
			if (&other != &r && other.intersects(body)) { clear = false; break; }
		}
		double d = top.distance_to(near);
		if (clear && d < best) { best = d; out = top; }
	}
	return out;
}

Context context(Object *game) {
	Context c;
	c.game = game;
	c.locations = game->get("locations");
	c.rooms = game->get("rooms");
	c.players = game->get("players");
	c.downed = game->get("downed");
	Variant hidden = game->get("hidden");
	if (hidden.get_type() == Variant::DICTIONARY) c.hidden = hidden;
	return c;
}

} // namespace

Dictionary GroupArrival::decide(Object *game, int64_t id, const String &destination, int64_t instance) {
	if (game == nullptr || instance <= 0) return Dictionary();
	String base = base_map(destination);
	// The Star Cathedral run's other rooms: with anyone in its boss room, a
	// joiner goes there too. Its rooms shut but the boss's once the firing
	// sequence is cancelled (FullRunSc::allows, boss_due) and the boss warp
	// moves only those already in a room, so its entrance would cut a late
	// joiner off (INFERRED from the code, fullrun_sc.cpp / full_run.gd).
	// esc_run (the Elite run) likewise: its boss room esc_run@boss (since
	// 2026-11-11; sc_boss_elite before), the same portal instance.
	bool sc = sc_boss(destination) || base == "sc_run" || base == "esc_run";
	int cap = join_rooms(base);
	if (cap <= 0 && !sc) return Dictionary();
	Context c = context(game);
	c.base = base;
	c.cap = cap;
	// already in this instance: doors, /rapid, wipes
	if (instance_of(String(c.locations.get(id, ""))) == instance) return Dictionary();
	// An admin's /map to a named room goes there; a portal's own entrance and
	// a bare mission id ("efb_run") go with the group.
	if (destination.contains("@")) {
		Dictionary portals = game->get("portals");
		Dictionary portal = portals.get(c.base, Dictionary());
		// Eschaton's rotating gates (retail_game.gd gate rotation) key their
		// portals by gate, several per mission: the one into this instance.
		if (int64_t(portal.get("instance", (int64_t)0)) != instance) {
			portal = Dictionary();
			Array open = portals.values();
			for (int64_t i = 0; i < open.size(); i++) {
				Dictionary each = open[i];
				if (int64_t(each.get("instance", (int64_t)0)) == instance) { portal = each; break; }
			}
		}
		if (destination != String(portal.get("entrance", ""))) return Dictionary();
	}
	Array ids = c.locations.keys();

	if (sc) {
		// The fight's own room, with whoever is in it, platforms and all.
		String fight = base == "sc_run" ? String("sc_run@boss@default") : base == "esc_run" ? String("esc_run@boss@default") : destination;
		String key = room_key(fight, instance);
		if (!c.rooms.has(key)) return Dictionary();
		std::vector<Anchor> anchors = anchors_in(c, key, id);
		bool anyone = false;
		for (int64_t i = 0; i < ids.size() && !anyone; i++) {
			Variant other = ids[i];
			anyone = int64_t(other) != id && String(c.locations[other]) == key && c.in_group(other);
		}
		if (!anyone) return Dictionary();
		Dictionary record = c.rooms[key];
		int64_t anchor = 0;
		Vector2 spawn = beside(anchors, record.get("objects", Dictionary()), anchor, true);
		if (spawn.is_finite()) spawn.y -= SC_LIFT;
		Dictionary out;
		out["destination"] = fight;
		out["spawn"] = spawn;
		out["anchor"] = anchor;
		// chosen again as the CreatePlayer goes out (respawn)
		out["follow"] = true;
		return out;
	}

	std::map<String, int> counts;
	std::vector<String> order; // first seen first, as a GDScript dictionary
	for (int64_t i = 0; i < ids.size(); i++) {
		Variant other = ids[i];
		if (int64_t(other) == id) continue;
		String at = c.locations[other];
		if (instance_of(at) != instance || !c.rooms.has(at) || !c.in_group(other)) continue;
		if (!c.room(at).open) continue;
		if (counts.find(at) == counts.end()) order.push_back(at);
		counts[at] += 1;
	}
	String best;
	for (const String &at : order) {
		if (best.is_empty() || counts[at] > counts[best] || (counts[at] == counts[best] && c.room(at).order > c.room(best).order)) best = at;
	}
	if (best.is_empty()) return Dictionary();

	Dictionary record = c.rooms[best];
	Object *node = record.get("room", Variant());
	// the destination's own room keeps its name ("efb_run", not "efb_run@entry@default")
	String own_key = c.base + "@" + map_role(destination) + "#" + String::num_int64(instance);
	String map = own_key == best ? destination : String(node->get("current_map"));
	int64_t anchor = 0;
	Vector2 spawn = beside(anchors_in(c, best, id), record.get("objects", Dictionary()), anchor);
	Dictionary out;
	out["destination"] = map;
	out["spawn"] = spawn;
	out["anchor"] = anchor;
	return out;
}

Vector2 GroupArrival::respawn(Object *game, int64_t id) {
	if (game == nullptr) return Vector2(INFINITY, INFINITY);
	Context c = context(game);
	String key = c.locations.get(id, "");
	if (!c.rooms.has(key)) return Vector2(INFINITY, INFINITY);
	Dictionary record = c.rooms[key];
	Dictionary objects = record.get("objects", Dictionary());
	std::vector<Anchor> anchors = anchors_in(c, key, id);
	int64_t anchor = 0;
	Vector2 spawn = beside(anchors, objects, anchor, true);
	if (!spawn.is_finite()) {
		// all in the air: the piece nearest the group (or the spawn it had)
		Vector2 centre;
		for (const Anchor &a : anchors) centre += a.feet;
		if (!anchors.empty()) centre /= real_t(anchors.size());
		else {
			Dictionary marker = record.get("spawn", Dictionary());
			centre = Vector2(double(marker.get("xmp", 0)) / 512.0, double(marker.get("ymp", 0)) / 512.0);
		}
		spawn = nearest_piece(objects, centre);
	}
	if (spawn.is_finite()) spawn.y -= SC_LIFT;
	return spawn;
}

Dictionary GroupArrival::rejoin(Object *game, int64_t id, const String &key) {
	if (game == nullptr || key.is_empty() || key == "eschaton") return Dictionary();
	Dictionary out;
	out["spawn"] = Vector2(INFINITY, INFINITY);
	out["anchor"] = 0;
	// a Home is its owner's (home:<client id>, a new id each connection)
	if (key.begins_with("home:")) {
		out["destination"] = "home";
		out["instance"] = 0;
		return out;
	}
	Context c = context(game);
	if (!c.rooms.has(key)) return Dictionary();
	Dictionary record = c.rooms[key];
	Object *node = record.get("room", Variant());
	if (node == nullptr) return Dictionary();
	String map = node->get("current_map");
	int64_t instance = instance_of(key);
	out["destination"] = map;
	out["instance"] = instance;
	if (instance <= 0) return out;
	c.base = base_map(map);
	c.cap = join_rooms(c.base);
	Dictionary objects = record.get("objects", Dictionary());
	int64_t anchor = 0;
	if (sc_boss(map)) {
		Vector2 spawn = beside(anchors_in(c, key, id), objects, anchor, true);
		if (spawn.is_finite()) spawn.y -= SC_LIFT;
		out["spawn"] = spawn;
		out["anchor"] = anchor;
		out["follow"] = true;
	} else if (c.cap > 0 && c.room(key).open) {
		out["spawn"] = beside(anchors_in(c, key, id), objects, anchor);
		out["anchor"] = anchor;
	}
	return out;
}

void GroupArrival::_bind_methods() {
	ClassDB::bind_static_method("GroupArrival", D_METHOD("decide", "game", "id", "destination", "instance"), &GroupArrival::decide);
	ClassDB::bind_static_method("GroupArrival", D_METHOD("respawn", "game", "id"), &GroupArrival::respawn);
	ClassDB::bind_static_method("GroupArrival", D_METHOD("rejoin", "game", "id", "key"), &GroupArrival::rejoin);
	ClassDB::bind_static_method("GroupArrival", D_METHOD("ground_under", "objects", "feet"), &GroupArrival::ground_under);
}
