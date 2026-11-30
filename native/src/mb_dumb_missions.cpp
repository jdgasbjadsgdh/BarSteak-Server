// The Elite Underground Base missions' own rules (see mb_dumb_missions.h).
// Each method is the script's of the same name, statement for statement.

#include "mb_dumb_missions.h"

#include "mb_sort.h"
#include "run_objects.h"
#include "world_room_data.h"

#include "../standalone/data/world_data.hpp"

#include <cmath>

using namespace godot;

namespace dumbmission {

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool truthy(const Variant &v) { return v.booleanize(); }
inline Dictionary dict(const Variant &v) { return Dictionary(v); }
inline Variant at(const Variant &a, int64_t i) { return Array(a)[i]; }
inline void put(Dictionary d, const Variant &k, const Variant &v) { d[k] = v; }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }

Dictionary d1(const char *k, const Variant &v) {
	Dictionary d;
	d[k] = v;
	return d;
}

void bump(Dictionary counts, const char *k) {
	counts[k] = int64_t(counts.get(k, int64_t(0))) + 1;
}

bool in(const Variant &v, std::initializer_list<const char *> list) {
	if (v.get_type() != Variant::STRING) return false;
	const String s = v;
	for (const char *e : list) {
		if (s == e) return true;
	}
	return false;
}

// WorldData.load (the standalone server's)
Variant load(const String &map, const String &file) {
	return bs::data::WorldData::load(map, file);
}

#include "mb_dumb_boss_b.inc"

// DumbRoom.PROPERTY_BY_NUMBER
const char *property_name(int64_t number) {
	switch (number) {
		case 41: return "MOVE";
		case 49: return "ANIMPROPS";
		case 43: return "VID";
		case 28: return "DRAW";
		case 11: return "Z";
		case 31: return "INVULNERABLE";
		case 25: return "INTERACT";
		case 27: return "TRIGGER";
		case 17: return "DAMAGE";
		case 18: return "HITBOXDAMAGE";
		case 34: return "ARMOR";
		case 46: return "POSE";
		case 13: return "FACING";
		case 14: return "LIFETIME";
		case 24: return "TERRAINTYPE";
		case 15: return "BLOCKTYPE";
		case 21: return "REMOVETYPE";
		default: return nullptr;
	}
}

// the queue's order: (at, sequence)
bool queue_less(const Variant &a, const Variant &b) {
	const Array x = a, y = b;
	return F(x[0]) < F(y[0]) || (F(x[0]) == F(y[0]) && I(x[1]) < I(y[1]));
}

} // namespace

// ------------------------------------------------------------------ hosts

void Host::npc_died(int64_t oid) {
	if (mission != nullptr) mission->controller_npc_died(oid);
}

bool StoreHost::object_place(int64_t oid, double &x, double &y) {
	const Dictionary objects = store.get("objects", Dictionary());
	if (!objects.has(oid)) return false;
	const Dictionary props = objects[oid];
	x = double(int64_t(props.get("xmp", 0)));
	y = double(int64_t(props.get("ymp", 0)));
	return true;
}

// DumbRoom._w_create: created, then WorldHost.create of the client's defaults
void StoreHost::create(int64_t oid, const Dictionary &props) {
	if (mission != nullptr) mission->created[oid] = true;
	RunObjects::create(store, oid, WorldRoomData::with_defaults(Dictionary(WorldRoomData::ints(props.duplicate(true)))));
}

void StoreHost::set_props(int64_t oid, const Dictionary &values) {
	RunObjects::set_props(store, oid, values);
}

void StoreHost::move_to_mp(int64_t oid, double x, double y, int64_t dt_ms) {
	RunObjects::move_to_mp(store, oid, x, y, dt_ms);
}

void StoreHost::sound(int64_t oid, const String &name) {
	Array e;
	e.push_back("sound");
	e.push_back(oid);
	e.push_back(name);
	effects.push_back(e);
}

// WorldHost.anim: the live object's play_anim
void StoreHost::anim(int64_t oid, int64_t anim_id, int64_t time_ms) {
	if (!Dictionary(store.get("objects", Dictionary())).has(oid)) return;
	Dictionary clip;
	clip["animid"] = anim_id;
	clip["time"] = time_ms > 1 ? time_ms : int64_t(1);
	clip["pos"] = int64_t(0);
	clip["loop"] = false;
	RunObjects::set_props(store, oid, d1("animprops", clip));
}

void StoreHost::destroy(int64_t oid, int64_t reason) {
	RunObjects::destroy(store, oid, reason);
}

void StoreHost::drop_supply(const String &map, const Vector2 &feet_cpx) {
	Dictionary note;
	note["kind"] = "drop_supply";
	note["map"] = map;
	note["feet"] = feet_cpx;
	notes.push_back(note);
}

void StoreHost::title(const String &text) {
	Array e;
	e.push_back("title");
	e.push_back(text);
	e.push_back(50.0);
	e.push_back(20.0);
	effects.push_back(e);
}

// WorldHost.declare_victory: once (its chest, _victory_chest, is the hub's)
void StoreHost::victory() {
	if (won) return;
	won = true;
	notes.push_back(d1("kind", "victory"));
}

void StoreHost::set_refusing(int64_t oid, bool refusing) {
	Dictionary metas = store.get("meta", Dictionary());
	if (!Dictionary(store.get("objects", Dictionary())).has(oid) || !metas.has(oid)) return;
	put(dict(metas[oid]), "refusing", refusing);
}

void StoreHost::leave() {
	notes.push_back(d1("kind", "leave"));
}

// ------------------------------------------------------------------ Mission

Mission::Mission(const String &map, int64_t room_seed) :
		map_id(map), seed_value(room_seed) {
	room.rng.instantiate();
	room.map_id = map;
	room.counts = Dictionary();
	for (const char *k : { "spawns", "npcs", "shots", "native_damage", "native_destroy", "splits", "cap_skips", "wall_hits", "lifetime" })
		room.counts[k] = int64_t(0);
}

std::unique_ptr<Mission> Mission::make(const String &map, int64_t room_seed) {
	if (map == "dumb_wave" || map == "dumb_normal_wave") return std::make_unique<Wave>(room_seed, map);
	if (map == "dumb_mid") return std::make_unique<Mid>(room_seed);
	if (map == "dumb_boss") return std::make_unique<Boss>(room_seed);
	return nullptr;
}

void Mission::bind(Host *p_host) {
	host = p_host;
	host->mission = this;
	room.host = p_host;
}

bool Mission::load_pack(std::string *r_error) {
	(void)r_error;
	return true;
}

// WorldData.objects_from_templates
Array Mission::objects() {
	return WorldRoomData::template_rows(templates);
}

Array Mission::dynamic_ids() {
	return Array();
}

int64_t Mission::spawn_id() {
	return I(scene.get("spawn_obj", int64_t(-1)));
}

int64_t Mission::exit_id() {
	return -1;
}

// MissionAdapter.slice_count: 1/60 s slices
int64_t Mission::slice_count(double dt) {
	return std::max<int64_t>(1, int64_t(std::ceil(dt * 60.0 - 1e-6)));
}

// DumbRoom._refresh_players: each player's hurt box in mPixels
void Mission::refresh_players(const Array &players) {
	Array rows;
	for (int64_t i = 0; i < players.size(); i++) {
		const Dictionary p = players[i];
		const Rect2 box = p.get("box", Rect2());
		Dictionary row;
		row["key"] = p.get("objid", Variant());
		row["xmp"] = double(box.position.x) * 512.0;
		row["ymp"] = double(box.position.y) * 512.0;
		row["wmp"] = double(box.size.x) * 512.0;
		row["hmp"] = double(box.size.y) * 512.0;
		const Vector2 center = box.get_center();
		row["center"] = mb::pair(double(center.x) * 512.0, double(center.y) * 512.0);
		rows.push_back(row);
	}
	room.players = rows;
}

void Mission::enqueue(double at_s, const String &kind, const Dictionary &values) {
	sequence += 1;
	Dictionary e;
	e["kind"] = kind;
	e.merge(values, true);
	Array item;
	item.push_back(at_s);
	item.push_back(sequence);
	item.push_back(e);
	queue.push_back(item);
	mb::sort_custom(queue, &queue_less);
}

void Mission::w_create(int64_t oid, const Dictionary &props) {
	host->create(oid, props);
}

Variant Mission::spawn_npc(const String &species_name, double at_s, const Variant &position) {
	const Variant found = species_props(species_name);
	if (found.get_type() == Variant::NIL) return Variant();
	Dictionary props = found;
	if (position.get_type() != Variant::NIL) {
		props["xmp"] = roundi(F(at(position, 0)));
		props["ymp"] = roundi(F(at(position, 1)));
	}
	const Variant hp = props.get("hitpoints", Variant());
	const Dictionary spec = dict(room.NPC["SPECIES"]).get(species_name, Dictionary());
	Dictionary ai;
	ai["species"] = species_name;
	ai["dir"] = room.rng->randf() < 0.5 ? 1 : -1;
	ai["next_shot_at"] = at_s + room.rng->randf_range(0.2, F(spec.get("cadence_s", 1.0)));
	ai["min_x"] = F(props.get("xmp", 0)) - 24576.0;
	ai["max_x"] = F(props.get("xmp", 0)) + 24576.0;
	const Variant region = region_of(F(props.get("xmp", 0)), F(props.get("ymp", 0)) + F(props.get("hmp", 0)));
	if (region.get_type() != Variant::NIL) {
		const Array rect = dict(npc_regions[region])["rect"];
		ai["min_x"] = mb::maxf(F(rect[0]), F(ai["min_x"]));
		ai["max_x"] = mb::minf(F(rect[0]) + F(rect[2]) - 16384.0, F(ai["max_x"]));
		ai["min_x"] = mb::minf(F(ai["min_x"]), F(ai["max_x"]));
	}
	room.next_id += 1;
	const int64_t objid = room.next_id;
	room.add_actor(objid, props, at_s, "npc", hp, ai);
	w_create(objid, props);
	bump(room.counts, "spawns");
	bump(room.counts, "npcs");
	return objid;
}

Variant Mission::region_of(double x, double surface) {
	const Array names = npc_regions.keys();
	for (int64_t i = 0; i < names.size(); i++) {
		const Array rect = dict(npc_regions[names[i]])["rect"];
		if (F(rect[0]) - 8192.0 <= x && x <= F(rect[0]) + F(rect[2]) + 8192.0 && std::fabs(surface - F(rect[1])) <= 4096.0) return names[i];
	}
	return Variant();
}

Array Mission::solid_rects() {
	Array rows;
	const Array values = templates.values();
	for (int64_t i = 0; i < values.size(); i++) {
		const Dictionary p = values[i];
		const int64_t t = I(p.get("terraintype", 0));
		if (t == 1 || t == 2) {
			Array r;
			r.push_back(F(p.get("xmp", 0)));
			r.push_back(F(p.get("ymp", 0)));
			r.push_back(F(p.get("wmp", 0)));
			r.push_back(F(p.get("hmp", 0)));
			r.push_back(t);
			rows.push_back(r);
		}
	}
	return rows;
}

void Mission::make_telepads(const Array &pairs) {
	for (int64_t i = 0; i < pairs.size(); i++) {
		const int64_t source = I(dict(pairs[i])["source"]);
		Dictionary values;
		values["INTERACT"] = int64_t(1);
		values["INTERACTLABEL"] = "Teleport";
		host->set_props(source, values);
	}
	const Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		const Dictionary t = templates[keys[i]];
		if (String(t.get("vid", "")).is_empty() && !truthy(t.get("draw", true)) && truthy(t.get("isinternal", false)) && I(t.get("interact", 0)) != 0 &&
				I(t.get("trigger", 0)) != 0)
			host->set_props(String(keys[i]).to_int(), d1("INTERACT", int64_t(0)));
	}
}

void Mission::open_doors(const Array &door_ids) {
	if (doors_open) return;
	doors_open = true;
	for (int64_t i = 0; i < door_ids.size(); i++) {
		const int64_t identity = I(door_ids[i]);
		if (room.actors.has(identity)) {
			Dictionary row = room.actors[identity];
			row["vid"] = "dumb.nextDoor";
			put(dict(row["props"]), "vid", "dumb.nextDoor");
		}
		Dictionary values;
		values["VID"] = "dumb.nextDoor";
		values["INTERACT"] = int64_t(1);
		host->set_props(identity, values);
		host->anim(identity, 0, 660);
	}
	phase = "done";
	host->title("Complete");
	host->victory();
}

// DumbRoom._command: a recorded server command
void Mission::command(int64_t objid, const Dictionary &cmd, double at_s) {
	if (!room.actors.has(objid)) return;
	Dictionary row = room.actors[objid];
	const Variant change_v = cmd.get("modifyprops", Variant());
	if (change_v.get_type() == Variant::DICTIONARY) {
		const Dictionary change = change_v;
		const int64_t prop = I(change["property"]);
		if (prop == 19 || prop == 20) return;
		Variant value = change.get("intval", change.get("boolval", change.get("stringval", Variant())));
		if ((prop == 41 || prop == 49) && change.has("decoded")) {
			value = change["decoded"];
			if (prop == 41) move(objid, value, at_s);
		}
		if (prop == 49 && value.get_type() == Variant::DICTIONARY) {
			host->anim(objid, I(dict(value).get("animid", 0)), I(dict(value).get("time", 1)));
		} else if (property_name(prop) != nullptr) {
			host->set_props(objid, d1(property_name(prop), value));
		}
		if (prop == 43) row["vid"] = String(change.get("stringval", ""));
		if (prop == 28) put(dict(row["props"]), "draw", truthy(value));
	}
	if (cmd.get("playsound", Variant()).get_type() == Variant::DICTIONARY) host->sound(objid, String(dict(cmd["playsound"])["soundname"]));
	if (cmd.has("movetoxmp") || cmd.has("movetoymp")) {
		const Array pos = room.position_of(objid);
		const double tx = F(cmd.get("movetoxmp", pos[0]));
		const double ty = F(cmd.get("movetoymp", pos[1]));
		const int64_t duration = mb::maxi(1, I(cmd.get("movetodt", 50)));
		host->move_to_mp(objid, tx, ty, duration);
		Dictionary to;
		to["xmp"] = tx;
		to["ymp"] = ty;
		to["dt"] = duration;
		move(objid, d1("to", to), at_s);
	}
}

void Mission::move(int64_t objid, const Dictionary &law, double at_s) {
	Dictionary row = room.actors[objid];
	row["start"] = room.position_of(objid);
	row["move"] = law.duplicate(true);
	row["epoch"] = at_s;
}

// ------------------------------------------------------------------ Wave

Wave::Wave(int64_t room_seed, const String &map) :
		Mission(map, room_seed) {
	room.rng->set_seed(uint64_t(room_seed));
}

Variant Wave::species_props(const String &name) {
	if (!species.has(name)) return Variant();
	Dictionary props = Dictionary(species[name]).duplicate(true);
	if (hp_factor != 1.0 && I(props.get("hitpoints", 0)) > 0) {
		const int64_t hp = I(props["hitpoints"]);
		props["hitpoints"] = mb::maxi(1, roundi(double(hp) * hp_factor));
		props["maxhitpoints"] = mb::maxi(1, roundi(double(I(props.get("maxhitpoints", hp))) * hp_factor));
	}
	return props;
}

bool Wave::load_pack(std::string *r_error) {
	const Variant s = load(map_id, "scene"), t = load(map_id, "templates"), w = load(map_id, "waves"), sp = load(map_id, "species"),
				  a = load(map_id, "archetypes"), e = load(map_id, "effects"), anim = load(map_id, "animation-points");
	if (s.get_type() != Variant::DICTIONARY || t.get_type() != Variant::DICTIONARY || w.get_type() != Variant::DICTIONARY) {
		*r_error = "the mission's pack is missing";
		return false;
	}
	scene = WorldRoomData::ints(s);
	templates = WorldRoomData::ints(t);
	waves = w;
	species = WorldRoomData::ints(sp);
	room.archetypes = WorldRoomData::ints(a);
	effects = WorldRoomData::ints(e);
	room.animations = Dictionary(anim).get("vids", Dictionary());
	return true;
}

Array Wave::dynamic_ids() {
	Array out = Array(scene.get("doors", Array())).duplicate();
	const Array pads = scene.get("telepads", Array());
	for (int64_t i = 0; i < pads.size(); i++) out.push_back(I(dict(pads[i])["source"]));
	return out;
}

int64_t Wave::exit_id() {
	const Array doors = scene.get("doors", Array());
	return !doors.is_empty() ? I(doors[doors.size() - 1]) : -1;
}

void Wave::on_interact(int64_t id) {
	if (Array(scene.get("doors", Array())).has(id) && doors_open) {
		host->leave();
		return;
	}
	// The Endless Wave's way out: the orange pad it is entered on. It never
	// completes (no doors, unlike the twenty-wave room), and its recorded
	// spawn (scene spawn_obj 35) is that pad's anchor with a teleport use
	// mark (interact 1, interactdescription type 6, under
	// dumb.stelepadtrigger: MEASURED data/world/dumb_wave) and no reaction,
	// so the original client sends its press to the server, as for the Elite
	// run's orange pad that leads in (fullrun_eub_gen.cpp add_wave_telepad).
	// Nothing answered it, and the room had no other way out than /lobby or
	// [H] (whose countdown the waves' damage cancels). USER-REPORTED
	// 2026-11-29: "players can't leave infinite waves". INFERRED: the pad
	// takes the one who pressed it out, as the room's doors would
	// (leave_mission: retail_room.gd retail_leave, to Eschaton).
	if (map_id == "dumb_wave" && id == spawn_id() && id >= 0) {
		host->leave();
		return;
	}
	const Array pads = scene.get("telepads", Array());
	for (int64_t i = 0; i < pads.size(); i++) {
		const Dictionary pair = pads[i];
		if (I(pair["source"]) == id) {
			teleport(I(pair["source"]), I(pair["destination"]));
			return;
		}
	}
}

// _teleport: use_telepad (the original client's server: the pad's reaction
// moves its player; nothing more here), the pads' trigger art, their reset
void Wave::teleport(int64_t source, int64_t destination) {
	const Dictionary d = templates.get(String::num_int64(destination), Dictionary());
	if (d.is_empty()) return;
	host->set_props(source, d1("VID", "dumb.telepadtrigger"));
	host->set_props(destination, d1("VID", "dumb.telepadtrigger"));
	enqueue(room_time + 0.264, "pad_reset", d1("objid", source));
	enqueue(room_time + 0.264, "pad_reset", d1("objid", destination));
}

void Wave::prepare() {
	prepared = true;
	room.next_id = 0;
	const Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) room.next_id = mb::maxi(room.next_id, String(keys[i]).to_int());
	room.next_id += 1000;
	npc_regions = Dictionary();
	const Dictionary regions = scene.get("regions", Dictionary());
	const Array names = regions.keys();
	for (int64_t i = 0; i < names.size(); i++) npc_regions[names[i]] = d1("rect", dict(regions[names[i]])["rect_mp"]);
	room.npc_ceiling = F(at(scene["playable_bounds_mp"], 1));
	for (int64_t i = 0; i < keys.size(); i++) room.add_actor(String(keys[i]).to_int(), templates[keys[i]], 0.0);
	solids = solid_rects();
	room.walls = Array();
	for (int64_t i = 0; i < solids.size(); i++)
		if (I(at(solids[i], 4)) == 1) room.walls.push_back(solids[i]);
	const Array b = scene["bounds_mp"];
	room.bounds = mb::quad(F(b[0]), F(b[1]), F(b[2]), F(b[3]));
	if (map_id == "dumb_normal_wave" || map_id == "dumb_wave") make_telepads(scene.get("telepads", Array()));
}

void Wave::make_controller() {
	ctl.instantiate();
	ctl->setup(waves, seed_value);
	room_time = 0.0;
	const Array events = ctl->begin();
	for (int64_t i = 0; i < events.size(); i++) controller_event(events[i]);
}

void Wave::step(double dt, const Array &players) {
	if (!prepared) prepare();
	refresh_players(players);
	if (ctl.is_null() && !room.players.is_empty()) {
		make_controller();
		phase = "countdown";
	}
	if (ctl.is_null()) return;
	const int64_t slices = slice_count(dt);
	for (int64_t i = 0; i < slices; i++) wave_slice(dt / double(slices));
}

void Wave::wave_slice(double dt) {
	const double start = room_time;
	const double end = room_time + dt;
	const Array events = ctl->step(dt);
	for (int64_t i = 0; i < events.size(); i++) enqueue(F(dict(events[i])["at"]), "controller", d1("event", events[i]));
	while (!queue.is_empty() && F(at(queue[0], 0)) <= end + 1e-9) {
		const Array item = queue.pop_front();
		const double at_s = item[0];
		const Dictionary event = item[2];
		const String kind = event["kind"];
		if (kind == "controller") {
			controller_event(event["event"]);
		} else if (kind == "npc_spawn") {
			const Variant oid = spawn_npc(String(event["species"]), at_s, event["position"]);
			if (oid.get_type() != Variant::NIL) ctl->npc_created(I(oid));
		} else if (kind == "pad_reset") {
			const int64_t pid = I(event["objid"]);
			if (room.actors.has(pid)) put(dict(room.actors[pid]), "vid", "dumb.telepad");
			host->set_props(pid, d1("VID", "dumb.telepad"));
		}
	}
	room.step_dynamics(start, end);
	room_time = end;
	if (phase != "done") phase = ctl->state;
}

void Wave::controller_npc_died(int64_t objid) {
	if (ctl.is_valid()) ctl->npc_died(objid);
}

Dictionary Wave::available_spawn_species(const Dictionary &spec) {
	if (map_id == "dumb_normal_wave") {
		Dictionary c;
		for (int64_t i = 0; i < roster.size(); i++) c[roster[i]] = I(c.get(roster[i], int64_t(0))) + 1;
		return c;
	}
	return spec["species_weights"];
}

Variant Wave::weighted(const Array &names, const Array &weights) {
	double total = 0.0;
	for (int64_t i = 0; i < weights.size(); i++) total += F(weights[i]);
	double pick = room.rng->randf() * total;
	for (int64_t i = 0; i < names.size(); i++) {
		pick -= F(weights[i]);
		if (pick < 0.0) return names[i];
	}
	return names[names.size() - 1];
}

String Wave::choose_spawn_species(const Dictionary &spec, const Variant &allowed) {
	const bool any = allowed.get_type() == Variant::NIL;
	if (map_id == "dumb_normal_wave") {
		Array candidates;
		for (int64_t i = 0; i < roster.size(); i++)
			if (any || Array(allowed).has(roster[i])) candidates.push_back(roster[i]);
		if (any) {
			Array exclusive;
			for (int64_t i = 0; i < candidates.size(); i++)
				if (in(candidates[i], { "heavy", "sniper" })) exclusive.push_back(candidates[i]);
			if (!exclusive.is_empty()) candidates = exclusive;
		}
		if (candidates.is_empty()) return !roster.is_empty() ? String(roster[0]) : String("trooper");
		const String name = candidates[room.rng->randi_range(0, candidates.size() - 1)];
		roster.erase(name);
		return name;
	}
	Array names, weights;
	const Dictionary w = spec["species_weights"];
	const Array keys = w.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		if (any || Array(allowed).has(keys[i])) {
			names.push_back(keys[i]);
			weights.push_back(w[keys[i]]);
		}
	}
	return String(weighted(names, weights));
}

Variant Wave::batch_region(const Dictionary &spec, int64_t count) {
	if (count <= 1 || String(spec.get("kind", "")) != "mixed") return Variant();
	const Dictionary available = available_spawn_species(spec);
	const double floor_y = F(at(scene["playable_bounds_mp"], 3));
	Array eligible;
	const Dictionary regions = scene["regions"];
	const Array identities = regions.keys();
	const Dictionary region_species = spec["region_species"];
	for (int64_t i = 0; i < identities.size(); i++) {
		const Dictionary r = regions[identities[i]];
		const Dictionary pool = region_species.get(identities[i], r["species"]);
		Array allowed;
		double weight = 0.0;
		const Array names = pool.keys();
		for (int64_t k = 0; k < names.size(); k++) {
			if (!in(names[k], { "heavy", "sniper" }) && I(available.get(names[k], 0)) > 0) {
				allowed.push_back(names[k]);
				weight += F(pool[names[k]]);
			}
		}
		if (allowed.is_empty()) continue;
		if (map_id == "dumb_normal_wave") {
			int64_t have = 0;
			for (int64_t k = 0; k < allowed.size(); k++) have += I(available.get(allowed[k], 0));
			if (have < count) continue;
		}
		const Array rect = r["rect_mp"];
		if (count >= 4 && (std::fabs(F(rect[1]) - floor_y) > 256.0 || F(rect[2]) < 100000.0)) continue;
		Array e;
		e.push_back(identities[i]);
		e.push_back(r);
		e.push_back(allowed);
		e.push_back(weight);
		eligible.push_back(e);
	}
	if (eligible.is_empty()) return Variant();
	Array ws;
	for (int64_t i = 0; i < eligible.size(); i++) ws.push_back(at(eligible[i], 3));
	return weighted(eligible, ws);
}

void Wave::spawn_batch(const Dictionary &event) {
	const int64_t pattern = I(event.get("pattern_wave", mb::mini(I(event["wave"]), I(waves["wave_count"]))));
	const Dictionary spec = Array(waves["waves"])[pattern - 1];
	const Variant grouped = batch_region(spec, I(event["count"]));
	const Dictionary regions = scene["regions"];
	const Array identities = regions.keys();
	const Dictionary region_species = spec["region_species"];
	const int64_t count = I(event["count"]);
	for (int64_t n = 0; n < count; n++) {
		const String name = choose_spawn_species(spec, grouped.get_type() != Variant::NIL ? at(grouped, 2) : Variant());
		Array eligible;
		for (int64_t i = 0; i < identities.size(); i++) {
			const Dictionary observed = region_species.get(identities[i], Dictionary());
			if (I(observed.get(name, 0)) > 0) {
				Array e;
				e.push_back(identities[i]);
				e.push_back(regions[identities[i]]);
				e.push_back(F(observed[name]));
				eligible.push_back(e);
			}
		}
		if (eligible.is_empty()) {
			for (int64_t i = 0; i < identities.size(); i++) {
				const Dictionary r = regions[identities[i]];
				const Dictionary own = r["species"];
				if (I(own.get(name, 0)) > 0) {
					Array e;
					e.push_back(identities[i]);
					e.push_back(r);
					e.push_back(F(own[name]));
					eligible.push_back(e);
				}
			}
		}
		Variant region;
		if (grouped.get_type() != Variant::NIL) {
			Array g;
			g.push_back(at(grouped, 0));
			g.push_back(at(grouped, 1));
			g.push_back(1.0);
			region = g;
		} else if (!eligible.is_empty()) {
			Array ws;
			for (int64_t i = 0; i < eligible.size(); i++) ws.push_back(at(eligible[i], 2));
			region = weighted(eligible, ws);
		} else {
			continue;
		}
		const String identity = at(region, 0);
		const Array rect = dict(at(region, 1))["rect_mp"];
		const Variant found = species_props(name);
		if (found.get_type() == Variant::NIL) continue;
		const Dictionary props = found;
		const double center = room.rng->randf_range(F(rect[0]), F(rect[0]) + F(rect[2]));
		const double lo = F(at(scene["playable_bounds_mp"], 0));
		const double hi = F(at(scene["playable_bounds_mp"], 2));
		const double x = mb::maxf(lo, mb::minf(hi - F(props["wmp"]), center - F(props["wmp"]) / 2.0));
		const double feet = F(rect[1]);
		const double y = feet - F(props["hmp"]);
		const String vid = name == "heavy" ? "dumb.largeteleportfxenemy" : "dumb.teleportfxenemy";
		Dictionary fx = Dictionary(effects[vid]).duplicate(true);
		fx["xmp"] = roundi(x + F(props["wmp"]) / 2.0 - F(fx["wmp"]) / 2.0);
		fx["ymp"] = roundi(feet - F(fx["hmp"]));
		room.next_id += 1;
		Dictionary row = room.add_actor(room.next_id, fx, F(event["at"]), "fx");
		row["expire"] = F(event["at"]) + F(fx["lifetime"]) / 1000.0;
		w_create(room.next_id, fx);
		host->sound(identity.to_int(), "dumb.teleportenemy");
		Dictionary values;
		values["species"] = name;
		values["position"] = mb::pair(x, y);
		enqueue(F(event["at"]) + F(waves["spawn_delay_s"]), "npc_spawn", values);
	}
}

void Wave::controller_event(const Dictionary &event) {
	const String kind = event["kind"];
	if (kind == "wave_start" && map_id == "dumb_normal_wave") {
		const Dictionary counts_by = dict(Array(waves["waves"])[I(event["wave"]) - 1])["species_counts"];
		roster = Array();
		const Array names = counts_by.keys();
		for (int64_t i = 0; i < names.size(); i++)
			for (int64_t k = 0; k < I(counts_by[names[i]]); k++) roster.push_back(names[i]);
		for (int64_t i = roster.size() - 1; i > 0; i--) {
			const int64_t j = room.rng->randi_range(0, i);
			const Variant t = roster[i];
			roster[i] = roster[j];
			roster[j] = t;
		}
	}
	if (kind == "title") {
		host->title(String(event["text"]));
	} else if (kind == "spawn_batch") {
		spawn_batch(event);
	} else if (kind == "complete") {
		if (map_id == "dumb_normal_wave") open_doors(scene.get("doors", Array()));
	}
}

void Wave::on_damage(int64_t id, int64_t dealt) {
	if (!room.actors.has(id) || dealt <= 0) return;
	Dictionary row = room.actors[id];
	if (!in(row["kind"], { "npc", "projectile", "fx" }) || row["hp"].get_type() == Variant::NIL) return;
	// _note_npc_damage
	if (row["kind"] == Variant("npc") && row["ai"].get_type() == Variant::DICTIONARY) {
		Dictionary ai = row["ai"];
		ai["alert_until"] = mb::maxf(F(ai.get("alert_until", 0.0)), room_time + 3.0);
	}
	bump(room.counts, "native_damage");
	row["hp"] = I(row["hp"]) - dealt;
	if (I(row["hp"]) <= 0) room.retire(id, dumbroom::DESTROY_HITPOINTS, room_time);
	else host->set_props(id, d1("HITPOINTS", I(row["hp"])));
}

void Wave::on_native_destroy(int64_t id, int64_t reason) {
	if (!room.actors.has(id)) return;
	const Dictionary row = room.actors[id];
	if (!in(row["kind"], { "npc", "projectile", "fx" })) return;
	if (row["vid"] == Variant("dumb.drone") && reason == dumbroom::DESTROY_LIFETIME && row["expire"].get_type() == Variant::NIL) return;
	bump(room.counts, "native_destroy");
	room.retire(id, reason, room_time, true);
}

// ------------------------------------------------------------------ Mid

Mid::Mid(int64_t room_seed) :
		Wave(room_seed, "dumb_mid") {
	room.floor_rule = dumbroom::FLOOR_WALLS;
}

bool Mid::load_pack(std::string *r_error) {
	if (!Wave::load_pack(r_error)) return false;
	const Variant b = load(map_id, "betty");
	if (b.get_type() != Variant::DICTIONARY) {
		*r_error = "the mid's betty data is missing";
		return false;
	}
	betty = WorldRoomData::ints(b);
	return true;
}

Array Mid::dynamic_ids() {
	Array out = Array(scene.get("doors", Array())).duplicate();
	out.append_array(scene.get("elevators", Array()));
	return out;
}

void Mid::prepare() {
	Wave::prepare();
	room.next_id = 10000;
}

void Mid::step(double dt, const Array &players) {
	if (!prepared) prepare();
	refresh_players(players);
	if (mctl.is_null() && !room.players.is_empty()) {
		mctl.instantiate();
		mctl->setup(betty, scene["playable_bounds_mp"], seed_value);
		room_time = 0.0;
		phase = "assembling";
		const Array events = mctl->begin();
		for (int64_t i = 0; i < events.size(); i++) mid_event(events[i]);
	}
	if (mctl.is_null()) return;
	const int64_t slices = slice_count(dt);
	for (int64_t i = 0; i < slices; i++) mid_slice(dt / double(slices));
}

void Mid::mid_slice(double dt) {
	const double end = room_time + dt;
	room.step_elevators(room_time, end, scene["elevator"], scene["elevators"]);
	Array geometry;
	const Array rows = room.actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		const Dictionary row = rows[i];
		const Dictionary p = row["props"];
		const int64_t t = I(p.get("terraintype", 0));
		if (t == 1 || t == 2) {
			const Array pos = room.position_of(I(row["objid"]));
			geometry.push_back(mb::quad(F(pos[0]), F(pos[1]), F(p["wmp"]), F(p["hmp"])));
		}
	}
	const Variant target = !room.players.is_empty() ? dict(room.players[0])["center"] : Variant();
	const Array events = mctl->step(dt, target, geometry);
	for (int64_t i = 0; i < events.size(); i++) mid_event(events[i]);
	const Dictionary parts = mctl->parts;
	const Array identities = parts.keys();
	for (int64_t i = 0; i < identities.size(); i++) {
		const Dictionary part = parts[identities[i]];
		const int64_t identity = I(identities[i]);
		if (!room.actors.has(identity)) continue;
		Dictionary row2 = room.actors[identity];
		row2["pos"] = Array(part["pos"]).duplicate();
		room.pose(identity, I(part["pose"]));
		if (end >= F(row2.get("native_path_until", 0.0))) room.sync_actor(row2, end);
	}
	room.step_projectiles(room_time, end);
	room_time = end;
	if (phase != "done") phase = mctl->state;
}

void Mid::mid_event(const Dictionary &event) {
	const String kind = event["kind"];
	const double at_s = event["at"];
	const int64_t identity = I(event.get("identity", int64_t(0)));
	if (kind == "create_piece") {
		static const char *VIDS[] = { "dumb.bouncingbetty", "dumb.smallbetty", "dumb.minibetty" };
		const String vid = VIDS[I(event["tier"])];
		Dictionary props = Dictionary(dict(betty["templates"])[vid]).duplicate(true);
		Dictionary merged;
		merged["xmp"] = roundi(F(at(event["pos"], 0)));
		merged["ymp"] = roundi(F(at(event["pos"], 1)));
		merged["invulnerable"] = event["invulnerable"];
		merged["pose"] = int64_t(1);
		props.merge(merged, true);
		room.add_actor(identity, props, at_s, "betty", event["hp"]);
		w_create(identity, props);
		if (I(event["tier"]) == 0) {
			const int64_t shield_id = identity + 4;
			shields[identity] = shield_id;
			Dictionary shield = Dictionary(dict(betty["templates"])["dumb.forcefieldbetty"]).duplicate(true);
			Dictionary rel;
			rel["relativeto"] = d1("objid", identity);
			Dictionary to;
			to["xmp"] = int64_t(0);
			to["ymp"] = int64_t(0);
			rel["to"] = to;
			Dictionary m2;
			m2["xmp"] = props["xmp"];
			m2["ymp"] = props["ymp"];
			m2["draw"] = event["invulnerable"];
			m2["move"] = rel;
			shield.merge(m2, true);
			room.add_actor(shield_id, shield, at_s);
			w_create(shield_id, shield);
			host->anim(shield_id, 1, 396);
		}
	} else if (kind == "shield") {
		if (room.actors.has(identity)) {
			put(dict(dict(room.actors[identity])["props"]), "invulnerable", event["enabled"]);
			host->set_props(identity, d1("INVULNERABLE", event["enabled"]));
			const Variant s = shields.get(identity, Variant());
			if (s.get_type() != Variant::NIL && room.actors.has(I(s))) host->set_props(I(s), d1("DRAW", event["enabled"]));
		}
	} else if (kind == "hp") {
		if (room.actors.has(identity)) {
			put(dict(room.actors[identity]), "hp", event["value"]);
			host->set_props(identity, d1("HITPOINTS", I(event["value"])));
		}
	} else if (kind == "destroy_piece") {
		const Variant s2 = shields.get(identity, Variant());
		shields.erase(identity);
		if (s2.get_type() != Variant::NIL) room.retire(I(s2), 1, at_s);
		room.retire(identity, 2, at_s);
	} else if (kind == "balls") {
		const int64_t count = I(event["count"]);
		for (int64_t n = 0; n < count; n++) {
			const double x = room.rng->randf_range(F(event["x"]), F(event["x"]) + F(event["width"]) - 8192.0);
			Dictionary bp = room.projectile_props("munitions");
			Dictionary merged;
			merged["xmp"] = roundi(x);
			merged["ymp"] = roundi(F(event["y"]));
			merged["wmp"] = int64_t(8192);
			merged["hmp"] = int64_t(8192);
			merged["lifetime"] = I(betty["ball_lifetime_ms"]);
			merged["damage"] = int64_t(30);
			merged["ownertype"] = int64_t(2);
			merged["blocktype"] = int64_t(2);
			merged["removetype"] = int64_t(3);
			merged["vid"] = "dumb.munitions";
			merged["pose"] = int64_t(3);
			bp.merge(merged, true);
			room.next_id += 1;
			Dictionary row = room.add_actor(room.next_id, bp, at_s, "projectile");
			row["bounce"] = true;
			row["expire"] = at_s + F(bp["lifetime"]) / 1000.0;
			w_create(room.next_id, bp);
			host->sound(room.next_id, "dumb.grenadegen");
			bump(room.counts, "shots");
		}
	} else if (kind == "triangle_path" || kind == "shake_path" || kind == "assembly_path") {
		Array members = event.get("members", Variant());
		if (!event.has("members")) {
			members = Array();
			members.push_back(identity);
		}
		Array offsets = event.get("offsets", Variant());
		if (!event.has("offsets")) {
			offsets = Array();
			offsets.push_back(mb::pair(0.0, 0.0));
			Array zero;
			zero.push_back(int64_t(0));
			zero.push_back(int64_t(0));
			offsets[0] = zero;
		}
		const int64_t n = mb::mini(members.size(), offsets.size());
		for (int64_t k = 0; k < n; k++) {
			const int64_t member = I(members[k]);
			if (!room.actors.has(member)) continue;
			const Array shift = offsets[k];
			Array points;
			const Array source = event["points"];
			for (int64_t p = 0; p < source.size(); p++) {
				const Dictionary pt = source[p];
				Dictionary q;
				q["xmp"] = I(pt["xmp"]) + I(shift[0]);
				q["ymp"] = I(pt["ymp"]) + I(shift[1]);
				q["dt"] = I(pt["dt"]);
				points.push_back(q);
			}
			Dictionary move;
			if (kind == "assembly_path") {
				Dictionary t = Dictionary(points[0]).duplicate();
				t["pos"] = int64_t(0);
				Dictionary start;
				start["xmp"] = roundi(F(at(event["start"], 0)));
				start["ymp"] = roundi(F(at(event["start"], 1)));
				t["start"] = start;
				move = d1("to", t);
			} else {
				move = d1("waypoint", d1("points", points));
			}
			host->set_props(member, d1("MOVE", move));
			double total = 0.0;
			for (int64_t p = 0; p < points.size(); p++) total += F(dict(points[p])["dt"]);
			Dictionary row2 = room.actors[member];
			row2["native_path_until"] = at_s + total / 1000.0;
			const Dictionary last = points[points.size() - 1];
			row2["sent"] = mb::pair(F(last["xmp"]), F(last["ymp"]));
			row2["sent_at"] = row2["native_path_until"];
			row2["send_at"] = row2["native_path_until"];
		}
	} else if (kind == "sound") {
		int64_t source = 19;
		const Array parts = Dictionary(mctl->parts).keys();
		if (!parts.is_empty()) source = I(parts[0]);
		host->sound(source, String(event["name"]));
	} else if (kind == "piece_killed") {
		if (host->present()) {
			const Array pos = event["position"];
			const double size = F(event["size"]);
			host->drop_supply(map_id, Vector2(real_t((F(pos[0]) + size / 2.0) / 256.0), real_t((F(pos[1]) + size / 2.0) / 256.0)));
		}
	} else if (kind == "complete") {
		open_doors(scene.get("doors", Array()));
	}
}

void Mid::on_damage(int64_t id, int64_t dealt) {
	if (mctl.is_valid() && Dictionary(mctl->parts).has(id)) {
		mctl->damage_piece(id, dealt);
		const Array events = mctl->take_events();
		for (int64_t i = 0; i < events.size(); i++) mid_event(events[i]);
		return;
	}
	if (room.actors.has(id) && in(dict(room.actors[id])["kind"], { "projectile", "fx" })) Wave::on_damage(id, dealt);
}

void Mid::on_native_destroy(int64_t id, int64_t reason) {
	if (mctl.is_valid() && Dictionary(mctl->parts).has(id)) {
		const Dictionary p = Dictionary(mctl->parts)[id];
		if (!truthy(p["invulnerable"]) && !Array(mctl->group).has(id) && (reason == 1 || reason == 2)) mctl->damage_piece(id, I(p["hp"]));
		const Array events = mctl->take_events();
		for (int64_t i = 0; i < events.size(); i++) mid_event(events[i]);
		return;
	}
	if (room.actors.has(id) && in(dict(room.actors[id])["kind"], { "projectile", "fx" })) Wave::on_native_destroy(id, reason);
}

// ------------------------------------------------------------------ Boss

Boss::Boss(int64_t room_seed) :
		Mission("dumb_boss", room_seed), B(boss_table()) {
	room.rng->set_seed(uint64_t(room_seed));
}

// objects(world): the pack
bool Boss::load_pack(std::string *r_error) {
	const Variant s = load(map_id, "scene"), t = load(map_id, "templates"), e = load(map_id, "entities"), p = load(map_id, "programs"),
				  a = load(map_id, "archetypes"), anim = load(map_id, "animation-points");
	if (s.get_type() != Variant::DICTIONARY || t.get_type() != Variant::DICTIONARY || p.get_type() != Variant::DICTIONARY) {
		*r_error = "the boss's pack is missing";
		return false;
	}
	scene = WorldRoomData::ints(s);
	templates = WorldRoomData::ints(t);
	entities = WorldRoomData::ints(e);
	programs = WorldRoomData::ints(p);
	room.archetypes = WorldRoomData::ints(a);
	room.animations = Dictionary(anim).get("vids", Dictionary());
	const Variant b = load(map_id, "rules/behaviour");
	behaviour = b.get_type() == Variant::DICTIONARY ? Dictionary(b) : Dictionary();
	const Variant w = load(map_id, "rules/wave-timing");
	wave_timing = w.get_type() == Variant::DICTIONARY ? Dictionary(w) : Dictionary();
	boss_id = I(scene["boss_id"]);
	return true;
}

// r4's species_props: archetypes first, else a recorded NPC profile
Variant Boss::species_props(const String &name) {
	const String key = name.replace("dumb.", "");
	if (species_cache.has(key)) return Dictionary(species_cache[key]).duplicate(true);
	if (room.archetypes.has("dumb." + key)) return Dictionary(room.archetypes["dumb." + key]).duplicate(true);
	Variant found;
	const Array profiles = Dictionary(programs.get("profiles", Dictionary())).values();
	for (int64_t i = 0; i < profiles.size(); i++) {
		const Dictionary profile = profiles[i];
		const Dictionary props = profile.get("props", Dictionary());
		if (String(props.get("vid", "")) != "dumb." + key || !truthy(profile.get("npc", false))) continue;
		found = props;
		if (key == "heavy") break;
	}
	if (found.get_type() == Variant::NIL) return Variant();
	Dictionary out = Dictionary(found).duplicate(true);
	out.erase("move");
	out.erase("lifetime");
	species_cache[key] = out;
	return out.duplicate(true);
}

Array Boss::dynamic_ids() {
	Array out;
	const Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		const Dictionary p = templates[keys[i]];
		if (in(p.get("vid", ""), { "dumb.door", "dumb.bossdoor", "dumb.heavy", "dumb.elevator", "lobbyportal", "dumb.telepad" }))
			out.push_back(String(keys[i]).to_int());
	}
	return out;
}

int64_t Boss::spawn_id() {
	return I(scene["spawn_id"]);
}

int64_t Boss::exit_id() {
	const Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++)
		if (String(dict(templates[keys[i]]).get("vid", "")) == "lobbyportal") return String(keys[i]).to_int();
	return -1;
}

// on_interact: the way home; a pad (use_telepad: the original client's
// server's pad reaction moves the player, nothing more here)
void Boss::on_interact(int64_t id) {
	if (id == exit_id()) host->leave();
}

void Boss::prepare() {
	prepared = true;
	npc_regions = B["REGIONS"];
	room.next_id = 0;
	const Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) room.next_id = mb::maxi(room.next_id, String(keys[i]).to_int());
	room.next_id += 1000;
	solids = solid_rects();
	room.walls = Array();
	for (int64_t i = 0; i < solids.size(); i++)
		if (I(at(solids[i], 4)) == 1) room.walls.push_back(solids[i]);
	const Array sb = scene.get("bounds_mp", mb::quad(-16384, -16384, 663552, 294912));
	room.bounds = mb::quad(F(sb[0]), F(sb[1]), F(sb[2]), F(sb[3]));
	for (int64_t i = 0; i < keys.size(); i++) room.add_actor(String(keys[i]).to_int(), templates[keys[i]], 0.0);
	Array pads;
	const Array telepads = scene.get("telepads", Array());
	for (int64_t i = 0; i < telepads.size(); i++) pads.push_back(d1("source", I(dict(telepads[i])["pad"])));
	make_telepads(pads);
}

void Boss::step(double dt, const Array &players) {
	if (!prepared) prepare();
	refresh_players(players);
	if (ctl.is_null() && !room.players.is_empty()) {
		ctl.instantiate();
		const Callable pick([this](const Variant **args, int count) -> Variant {
			return weighted_pick(count > 0 ? Array(*args[0]) : Array(), count > 1 ? Array(*args[1]) : Array());
		});
		ctl->setup(B, behaviour, wave_timing, programs, room.animations, boss_id, seed_value, pick);
		room_time = 0.0;
		phase = "intro";
		const Array events = ctl->begin();
		for (int64_t i = 0; i < events.size(); i++) controller_event(events[i]);
	}
	if (ctl.is_null()) return;
	const int64_t slices = slice_count(dt);
	for (int64_t i = 0; i < slices; i++) boss_slice(dt / double(slices));
}

void Boss::boss_slice(double dt) {
	const double start = room_time;
	const double end = room_time + dt;
	const Array events = ctl->step(dt);
	for (int64_t i = 0; i < events.size(); i++) enqueue(F(dict(events[i])["at"]), "controller", d1("event", events[i]));
	while (!queue.is_empty() && F(at(queue[0], 0)) <= end + 1e-9) {
		const Array item = queue.pop_front();
		const double at_s = item[0];
		const Dictionary action = item[2];
		const String kind = action["kind"];
		if (kind == "controller") {
			controller_event(action["event"]);
		} else if (kind == "npc_spawn") {
			spawn_npc(String(action["species"]), at_s, mb::pair(F(action["x"]), F(action["y"])));
		} else if (kind == "boss_eye") {
			boss_eye_show(String(action["frame"]));
		} else if (kind == "boss_eye_hide") {
			boss_eye_hide();
		} else if (kind == "script_command") {
			const Dictionary cmd = action["command"];
			command(I(cmd["objid"]), cmd, at_s);
		} else if (kind == "death_script") {
			const Dictionary ev = action["event"];
			if (ev["kind"] == Variant("command")) {
				command(I(ev["objid"]), ev, at_s);
			} else if (ev["kind"] == Variant("spawn")) {
				const Dictionary profile = dict(programs["profiles"])[String(ev["profile"])];
				const Dictionary props = Dictionary(profile["props"]).duplicate(true);
				room.next_id += 1;
				Dictionary row = room.add_actor(room.next_id, props, at_s, "fx");
				row["expire"] = at_s + F(props.get("lifetime", 500)) / 1000.0;
				w_create(room.next_id, props);
			}
		}
	}
	room.step_dynamics(start, end);
	room.step_elevators(start, end, entities["elevator"], scene["elevators"]);
	sync_boss_guard();
	room_time = end;
	if (phase != "done") {
		phase = ctl->state;
		if (ctl->finished) {
			phase = "done";
			host->victory();
		}
	}
}

void Boss::controller_npc_died(int64_t objid) {
	if (ctl.is_valid()) ctl->npc_died(objid);
}

// Activate the room's own heavy (never create one)
Variant Boss::spawn_heavy(double) {
	Variant objid;
	const Array ids = room.actors.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		const Dictionary row = room.actors[ids[i]];
		if (String(dict(row["props"]).get("vid", "")) == "dumb.heavy" && row["kind"] == Variant("static")) {
			objid = I(ids[i]);
			break;
		}
	}
	if (objid.get_type() == Variant::NIL) return Variant();
	Dictionary row2 = room.actors[objid];
	Dictionary props = row2["props"];
	row2["kind"] = "npc";
	row2["npc"] = true;
	row2["hp"] = props.get("hitpoints", Variant());
	const Array target = B["ARENA_CENTER_HEAVY"];
	if (I(props.get("xmp", target[0])) != I(target[0])) {
		props["xmp"] = target[0];
		row2["pos"] = mb::pair(F(target[0]), F(target[1]));
		row2["start"] = mb::pair(F(target[0]), F(target[1]));
		row2["sent"] = mb::pair(F(target[0]), F(target[1]));
		host->move_to_mp(I(objid), F(target[0]), F(target[1]), 1);
	}
	Dictionary ai;
	ai["species"] = "heavy";
	ai["dir"] = int64_t(-1);
	ai["next_shot_at"] = room_time + 1.2;
	ai["min_x"] = F(props.get("xmp", 0)) - 24576.0;
	ai["max_x"] = F(props.get("xmp", 0)) + 24576.0;
	row2["ai"] = ai;
	if (ctl.is_valid()) ctl->heavy_id = objid;
	return objid;
}

void Boss::create_boss(double at_s) {
	boss_parts = Array();
	const Array intro = programs.get("intro", Array());
	for (int64_t i = 0; i < intro.size(); i++) {
		const Dictionary item = intro[i];
		Dictionary props = Dictionary(item["props"]).duplicate(true);
		const int64_t oid = I(item["objid"]);
		if (oid == boss_id) {
			props["hitpoints"] = boss_hitpoints();
			props["maxhitpoints"] = boss_max();
		}
		room.add_actor(oid, props, at_s, oid == boss_id ? "boss" : "part");
		w_create(oid, props);
		if (oid != boss_id) boss_parts.push_back(oid);
	}
	boss_eye = Variant();
	for (int64_t i = 0; i < boss_parts.size(); i++) {
		const Dictionary p = dict(room.actors[boss_parts[i]])["props"];
		if (I(p.get("wmp", 0)) == 37120 && String(p.get("vid", "")).is_empty()) {
			boss_eye = boss_parts[i];
			break;
		}
	}
}

void Boss::wave_spawn(const String &region, double at_s) {
	const Dictionary spec = dict(B["REGIONS"]).get(region, Dictionary());
	if (spec.is_empty()) return;
	const Array weights = species_weights(region, spec["allowed"]);
	Array names, ws;
	for (int64_t i = 0; i < weights.size(); i++) {
		names.push_back(at(weights[i], 0));
		ws.push_back(at(weights[i], 1));
	}
	const String species_name = weighted_pick(names, ws);
	Variant found = species_props(species_name);
	if (found.get_type() == Variant::NIL) found = Dictionary();
	const Dictionary props = found;
	const Array rect = spec["rect"];
	const double lo = mb::maxf(F(room.bounds[0]) + 8192.0, F(rect[0]) + 2048.0);
	const double hi = mb::minf(F(room.bounds[2]) - 8192.0 - F(props.get("wmp", 0)), F(rect[0]) + F(rect[2]) - F(props.get("wmp", 0)));
	const double width = mb::maxf(0.0, hi - lo);
	const double x = lo + double(int64_t(room.rng->randf() * mb::maxf(1.0, width)));
	const double surface = F(rect[1]);
	const double npc_y = surface - F(props.get("hmp", 0));
	const Dictionary fx = B["TELEPORT_FX"];
	const bool large = species_name == "heavy";
	const double fx_w = large ? F(props.get("wmp", 0)) : F(fx["wmp"]);
	const double fx_h = large ? F(props.get("hmp", 0)) : F(fx["hmp"]);
	Dictionary fx_props;
	fx_props["xmp"] = int64_t(x + (F(props.get("wmp", 0)) - fx_w) / 2.0);
	fx_props["ymp"] = int64_t(surface - fx_h);
	fx_props["wmp"] = int64_t(fx_w);
	fx_props["hmp"] = int64_t(fx_h);
	fx_props["z"] = int64_t(-5);
	fx_props["lifetime"] = fx["lifetime_ms"];
	fx_props["vid"] = large ? Variant("dumb.largeteleportfxenemy") : fx["vid"];
	room.next_id += 1;
	Dictionary row = room.add_actor(room.next_id, fx_props, at_s, "fx");
	row["expire"] = at_s + F(fx["lifetime_ms"]) / 1000.0;
	w_create(room.next_id, fx_props);
	host->sound(room.next_id, "dumb.teleportenemy");
	Dictionary values;
	values["species"] = species_name;
	values["x"] = x;
	values["y"] = npc_y;
	enqueue(at_s + F(fx["delay_s"]), "npc_spawn", values);
}

Array Boss::species_weights(const String &region, const Array &allowed) {
	const Dictionary spec = dict(behaviour.get("regions", Dictionary())).get(region, Dictionary());
	const Dictionary weights = spec.get("weights", Dictionary());
	Array rows;
	double total = 0.0;
	for (int64_t i = 0; i < allowed.size(); i++) {
		double w = F(weights.get(allowed[i], 1.0));
		if (w == 0.0) w = 1.0;
		Array r;
		r.push_back(allowed[i]);
		r.push_back(w);
		rows.push_back(r);
		total += w;
	}
	if (total == 0.0) total = 1.0;
	Array out;
	for (int64_t i = 0; i < rows.size(); i++) {
		Array r;
		r.push_back(at(rows[i], 0));
		r.push_back(F(at(rows[i], 1)) / total);
		out.push_back(r);
	}
	return out;
}

Variant Boss::weighted_pick(const Array &names, const Array &weights) {
	double total = 0.0;
	for (int64_t i = 0; i < weights.size(); i++) total += F(weights[i]);
	double pick = room.rng->randf() * total;
	for (int64_t i = 0; i < names.size(); i++) {
		pick -= F(weights[i]);
		if (pick < 0.0) return names[i];
	}
	return names[names.size() - 1];
}

void Boss::controller_event(const Dictionary &event) {
	const String kind = event["kind"];
	const double at_s = event["at"];
	if (kind == "heavy_create") {
		spawn_heavy(at_s);
	} else if (kind == "boss_create") {
		create_boss(at_s);
	} else if (kind == "boss_move") {
		const Dictionary decoded = event.has("move") ? Dictionary(event["move"]) : d1("to", event["to"]);
		Dictionary change;
		change["property"] = int64_t(41);
		change["decoded"] = decoded;
		command(boss_id, d1("modifyprops", change), at_s);
		if (truthy(event.get("eye", false))) boss_eye_plan(decoded, at_s);
	} else if (kind == "boss_attack") {
		boss_attack(String(event["attack"]), at_s, event.get("slot", Variant()));
	} else if (kind == "boss_charge") {
		boss_charge(event, at_s);
	} else if (kind == "boss_hide") {
		boss_pose(true, at_s);
	} else if (kind == "stage_end") {
		Dictionary values;
		values["HITPOINTS"] = boss_hitpoints();
		values["MAXHITPOINTS"] = boss_max();
		host->set_props(boss_id, values);
	} else if (kind == "boss_show") {
		boss_pose(false, at_s);
		Dictionary values;
		values["HITPOINTS"] = boss_hitpoints();
		values["MAXHITPOINTS"] = boss_max();
		host->set_props(boss_id, values);
	} else if (kind == "boss_eye_show") {
		boss_eye_show(String(event["frame"]));
	} else if (kind == "wave_spawn") {
		wave_spawn(String(event["region"]), at_s);
	} else if (kind == "stage") {
		apply_stage(I(event["index"]), truthy(event["armor"]), at_s);
	} else if (kind == "boss_defeated") {
		boss_defeated(at_s);
	} else if (kind == "curtain_open") {
		const Array opening = programs.get("opening", Array());
		double origin = mb::INF;
		for (int64_t i = 0; i < opening.size(); i++) origin = mb::minf(origin, F(dict(opening[i])["t"]));
		if (origin == mb::INF) origin = 0.0;
		for (int64_t i = 0; i < opening.size(); i++) enqueue(at_s + F(dict(opening[i])["t"]) - origin, "script_command", d1("command", opening[i]));
	}
}

void Boss::apply_stage(int64_t stage, bool armor, double at_s) {
	if (!room.actors.has(boss_id)) return;
	Dictionary boss = room.actors[boss_id];
	host->set_props(boss_id, d1("ARMOR", armor ? I(B["BOSS_ARMOR"]) : int64_t(0)));
	put(dict(boss["props"]), "armor", armor ? I(B["BOSS_ARMOR"]) : int64_t(0));
	const String vid = armor ? "dumb.bossshield" : "dumb.boss";
	if (boss["vid"] != Variant(vid)) {
		Dictionary change;
		change["property"] = int64_t(43);
		change["stringval"] = vid;
		command(boss_id, d1("modifyprops", change), at_s);
	}
	if (!armor && stage == 3) {
		host->sound(boss_id, "dumb.bossreveal");
		host->anim(boss_id, 9, 396);
	}
}

// Wave/attack transition: back sprite + hidden hardware
void Boss::boss_pose(bool hidden, double at_s) {
	if (!room.actors.has(boss_id)) return;
	const Dictionary boss = room.actors[boss_id];
	int64_t stage = ctl.is_valid() ? ctl->stage : 1;
	if (ctl.is_valid() && ctl->pending_stage && ctl->state == "descend") stage = ctl->cycle_stage;
	String vid;
	int64_t z;
	bool draw;
	if (hidden) {
		const bool armored = (ctl.is_valid() ? ctl->cycle_stage : stage) <= 2;
		vid = armored ? "dumb.bossshieldback" : "dumb.bossback";
		z = I(B["BOSS_PROP11_HIDDEN"]);
		draw = false;
	} else {
		vid = stage >= 3 ? "dumb.boss" : "dumb.bossshield";
		z = I(B["BOSS_PROP11_ACTIVE"]);
		draw = true;
	}
	if (boss["vid"] != Variant(vid)) {
		Dictionary change;
		change["property"] = int64_t(43);
		change["stringval"] = vid;
		command(boss_id, d1("modifyprops", change), at_s);
	}
	host->set_props(boss_id, d1("Z", z));
	if (hidden) boss_eye_hide();
	for (int64_t part : { 86, 87, 88, 89, 90 }) {
		if (room.actors.has(part)) {
			put(dict(dict(room.actors[part])["props"]), "draw", draw);
			host->set_props(part, d1("DRAW", draw));
		}
	}
}

void Boss::boss_eye_plan(const Dictionary &decoded, double at_s) {
	if (boss_eye.get_type() == Variant::NIL || !room.actors.has(I(boss_eye))) return;
	if ((ctl.is_valid() ? ctl->stage : 1) < 3) return;
	const Array points = dict(decoded.get("waypoint", Dictionary())).get("points", Array());
	const Dictionary to = decoded.get("to", Dictionary());
	double dx = 0.0, dy = 0.0, duration = 0.0;
	const Array bpos = room.position_of(boss_id);
	if (points.size() >= 2) {
		const Dictionary last = points[points.size() - 1], before = points[points.size() - 2];
		dx = F(last.get("xmp", 0)) - F(before.get("xmp", 0));
		dy = F(last.get("ymp", 0)) - F(before.get("ymp", 0));
		for (int64_t i = 0; i < points.size(); i++) duration += F(dict(points[i]).get("dt", 0)) / 1000.0;
	} else if (points.size() == 1) {
		const Dictionary p0 = points[0];
		dx = F(p0.get("xmp", bpos[0])) - F(bpos[0]);
		dy = F(p0.get("ymp", bpos[1])) - F(bpos[1]);
		duration = F(p0.get("dt", 0)) / 1000.0;
	} else if (to.has("xmp")) {
		dx = F(to["xmp"]) - F(bpos[0]);
		dy = F(to["ymp"]) - F(bpos[1]);
		duration = F(to.get("dt", 0)) / 1000.0;
	} else {
		return;
	}
	const Variant frame = DumbBossController::boss_eye_frame(B, dx, dy);
	if (frame.get_type() == Variant::NIL) return;
	const double show_at = mb::maxf(room_time, at_s - F(B["BOSS_EYE_LEAD_S"]));
	if (show_at <= at_s + 1e-9) boss_eye_show(String(frame));
	else enqueue(show_at, "boss_eye", d1("frame", frame));
	enqueue(at_s + duration + F(B["BOSS_EYE_HOLD_S"]), "boss_eye_hide");
}

void Boss::boss_eye_show(const String &frame) {
	if (boss_eye.get_type() == Variant::NIL || !room.actors.has(I(boss_eye))) return;
	Dictionary row = room.actors[I(boss_eye)];
	if (row["vid"] != Variant(frame)) {
		Dictionary change;
		change["property"] = int64_t(43);
		change["stringval"] = frame;
		command(I(boss_eye), d1("modifyprops", change), room_time);
	}
	host->set_props(I(boss_eye), d1("DRAW", true));
	put(dict(row["props"]), "draw", true);
}

void Boss::boss_eye_hide() {
	if (boss_eye.get_type() == Variant::NIL || !room.actors.has(I(boss_eye))) return;
	Dictionary row = room.actors[I(boss_eye)];
	if (!truthy(dict(row["props"]).get("draw", false))) return;
	host->set_props(I(boss_eye), d1("DRAW", false));
	put(dict(row["props"]), "draw", false);
}

Array Boss::parts(const String &vid) {
	Array out;
	const Array rows = room.actors.values();
	for (int64_t i = 0; i < rows.size(); i++) {
		const Dictionary row = rows[i];
		if (row["kind"] == Variant("part") && String(dict(row["props"]).get("vid", "")) == vid) out.push_back(I(row["objid"]));
	}
	return out;
}

void Boss::boss_charge(const Dictionary &event, double) {
	const String attack = String(event.get("attack", ""));
	const int64_t animid = I(event.get("anim", 0));
	const int64_t time_ms = I(event.get("time_ms", 0));
	const Variant slot = event.get("slot", Variant());
	if (attack == "laser") {
		if (event.get("sound", Variant()).get_type() != Variant::NIL) host->sound(boss_id, String(event["sound"]));
		if (animid != 0) host->anim(boss_id, slot.get_type() != Variant::NIL ? I(slot) : animid, time_ms);
	} else if (attack == "drop") {
		const Array launchers = parts("dumb.launcher");
		for (int64_t i = 0; i < launchers.size(); i++) host->anim(I(launchers[i]), animid != 0 ? animid : 3, time_ms != 0 ? time_ms : 1980);
	}
}

void Boss::boss_attack(const String &attack, double at_s, const Variant &slot) {
	if (!room.actors.has(boss_id)) return;
	const Dictionary boss = room.actors[boss_id];
	const Array bpos = room.position_of(boss_id);
	const Dictionary bprops = boss["props"];
	const double bw = F(bprops.get("wmp", 98304));
	const double bh = F(bprops.get("hmp", 81920));
	const Dictionary projectiles = room.NPC["PROJECTILES"];
	if (attack == "laser") {
		const Dictionary templ = projectiles["laserbullet"];
		const String vid = boss["vid"];
		const int64_t s = slot.get_type() != Variant::NIL ? I(slot) : (vid == "dumb.bossshield" ? 1 : 6);
		Array points = room.emit_points(vid, s, bpos, mb::pair(bw, bh), 0);
		if (points.is_empty()) {
			const double bx = F(bpos[0]) + bw / 2.0, by = F(bpos[1]) + bh;
			const double xs[] = { -214.0, -212.0, 197.0, 196.0 }, ys[] = { -239.0, -123.0, -239.0, -123.0 }, as[] = { 180.0, 180.0, 0.0, 0.0 };
			for (int k = 0; k < 4; k++) {
				Dictionary p;
				p["x"] = bx + xs[k] * 256.0;
				p["y"] = by + ys[k] * 256.0;
				p["angle"] = as[k];
				points.push_back(p);
			}
		}
		host->anim(boss_id, s, vid == "dumb.bossshield" ? 100 : 75);
		for (int64_t i = 0; i < points.size(); i++) {
			const Dictionary point = points[i];
			const int64_t facing = I(point.get("angle", 0));
			const double vel = facing == 0 ? F(B["LASER_SPED_MP_S"]) : -F(B["LASER_SPED_MP_S"]);
			const Variant objid = room.spawn_shot("laserbullet", boss_id, at_s,
					mb::pair(F(point["x"]) - F(templ["wmp"]) / 2.0, F(point["y"]) - F(templ["hmp"]) / 2.0), mb::pair(vel, 0.0));
			if (objid.get_type() != Variant::NIL) {
				host->sound(I(objid), "dumb.lasergen");
				Dictionary values;
				values["POSE"] = int64_t(2);
				values["FACING"] = facing;
				host->set_props(I(objid), values);
			}
		}
	} else if (attack == "drop") {
		const Array launchers = parts("dumb.launcher");
		for (int64_t i = 0; i < launchers.size(); i++) {
			const int64_t part = I(launchers[i]);
			const Dictionary row = room.actors[part];
			const Array ppos = room.position_of(part);
			const double pw = F(dict(row["props"]).get("wmp", 0));
			const double ph = F(dict(row["props"]).get("hmp", 0));
			host->anim(part, 0, 594);
			const Array mouths = B["DROP_MOUTHS_MP"];
			for (int64_t k = 0; k < mouths.size(); k++) {
				const Variant shot = room.spawn_shot("munitions", part, at_s,
						mb::pair(F(ppos[0]) + pw / 2.0 + F(mouths[k]) - 4096.0, F(ppos[1]) + ph / 2.0 - 4096.0), mb::pair(0.0, F(B["MUNITIONS_DROP_SPED"])));
				if (shot.get_type() != Variant::NIL) put(dict(room.actors[shot]), "bounce", true);
			}
		}
	} else if (attack == "lob") {
		const Dictionary templ2 = projectiles["tankmunitions"];
		const Array lobbers = parts("dumb.lobber");
		for (int64_t i = 0; i < lobbers.size(); i++) {
			const int64_t part2 = I(lobbers[i]);
			const Dictionary row2 = room.actors[part2];
			const Array ppos2 = room.position_of(part2);
			const double pw2 = F(dict(row2["props"]).get("wmp", 0));
			const double ph2 = F(dict(row2["props"]).get("hmp", 0));
			host->anim(part2, 0, 462);
			const Array lvx = B["LOB_VX_UNITS"], lvy = B["LOB_VY_UNITS"], lacc = B["LOB_ACCEL_UNITS"];
			double vx = room.rng->randf_range(F(lvx[0]), F(lvx[1]));
			if (room.rng->randf() < 0.5) vx = -vx;
			const double vy = -room.rng->randf_range(F(lvy[0]), F(lvy[1]));
			const double accel = room.rng->randf_range(F(lacc[0]), F(lacc[1]));
			room.spawn_shot("tankmunitions", part2, at_s, mb::pair(F(ppos2[0]) + pw2 / 2.0 - F(templ2["wmp"]) / 2.0, F(ppos2[1]) + ph2 / 2.0 - F(templ2["hmp"]) / 2.0),
					mb::pair(vx * F(B["LOB_VELOCITY_MP"]), vy * F(B["LOB_VELOCITY_MP"])), mb::pair(0.0, accel * F(B["LOB_ACCEL_MP"])));
		}
	}
}

int64_t Boss::boss_hitpoints() {
	if (ctl.is_null()) return I(Array(B["STAGE_GATES"])[0]);
	if (ctl->final_stage_cleared) return 0;
	return mb::maxi(1, roundi(ctl->gate() - mb::minf(ctl->stage_damage, ctl->gate())));
}

int64_t Boss::boss_max() {
	return ctl.is_valid() ? int64_t(ctl->gate()) : I(Array(B["STAGE_GATES"])[0]);
}

// boss_guard.gd: refuses(active, damageable, spent)
void Boss::sync_boss_guard() {
	const bool active = ctl.is_valid() && ctl->boss_spawned && !ctl->final_stage_cleared && created.has(boss_id);
	const bool damageable = active && ctl->vulnerable();
	const bool spent_now = active && ctl->stage_damage + 1e-9 >= ctl->gate();
	const bool refusing = active && (!damageable || spent_now);
	host->set_refusing(boss_id, refusing);
}

void Boss::boss_defeated(double at_s) {
	host->set_props(boss_id, d1("HITPOINTS", int64_t(0)));
	boss_eye_hide();
	const Dictionary program = dict(programs.get("programs", Dictionary())).get("death", Dictionary());
	const Array events = program.get("events", Array());
	for (int64_t i = 0; i < events.size(); i++) enqueue(at_s + F(dict(events[i])["t"]), "death_script", d1("event", events[i]));
	host->victory();
}

void Boss::on_damage(int64_t id, int64_t dealt) {
	if (!room.actors.has(id) || dealt <= 0) return;
	Dictionary row = room.actors[id];
	bump(room.counts, "native_damage");
	if (id == boss_id && ctl.is_valid()) {
		ctl->add_damage(double(dealt), id);
		host->set_props(id, d1("HITPOINTS", boss_hitpoints()));
		sync_boss_guard();
	} else if (row["hp"].get_type() != Variant::NIL) {
		if (row["kind"] == Variant("npc") && row["ai"].get_type() == Variant::DICTIONARY) {
			Dictionary ai = row["ai"];
			ai["alert_until"] = mb::maxf(F(ai.get("alert_until", 0.0)), room_time + 3.0);
		}
		row["hp"] = I(row["hp"]) - dealt;
		if (I(row["hp"]) <= 0) room.retire(id, dumbroom::DESTROY_HITPOINTS, room_time);
		else host->set_props(id, d1("HITPOINTS", I(row["hp"])));
	}
}

void Boss::on_native_destroy(int64_t id, int64_t reason) {
	if (!room.actors.has(id)) return;
	const Dictionary row = room.actors[id];
	if (row["vid"] == Variant("dumb.drone") && reason == dumbroom::DESTROY_LIFETIME && row["expire"].get_type() == Variant::NIL) return;
	bump(room.counts, "native_destroy");
	if (in(row["kind"], { "npc", "projectile", "fx" })) room.retire(id, reason, room_time, true);
}

} // namespace dumbmission
