#include "fullrun_actors.h"

#include "fullrun_gen.h"
#include "fullrun_snapshot.h"
#include "fullrun_step60.h"
#include "names.h"

#include <godot_cpp/classes/os.hpp>

#include <algorithm>
#include <cmath>
#include <random>

using namespace godot;

namespace fullrun {

namespace py {

// a == b for Python values (bool is an int; 1 == 1.0; containers by value)
bool eq(const Variant &a, const Variant &b) {
	auto numeric = [](const Variant &v) {
		return v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT || v.get_type() == Variant::BOOL;
	};
	if (numeric(a) && numeric(b)) {
		if (a.get_type() == Variant::FLOAT || b.get_type() == Variant::FLOAT) {
			return gen::num(a) == gen::num(b);
		}
		int64_t x = a.get_type() == Variant::BOOL ? ((bool)a ? 1 : 0) : (int64_t)a;
		int64_t y = b.get_type() == Variant::BOOL ? ((bool)b ? 1 : 0) : (int64_t)b;
		return x == y;
	}
	if (a.get_type() == Variant::DICTIONARY && b.get_type() == Variant::DICTIONARY) {
		Dictionary x = a, y = b;
		if (x.size() != y.size()) {
			return false;
		}
		Array keys = x.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (!y.has(keys[i]) || !eq(x[keys[i]], y[keys[i]])) {
				return false;
			}
		}
		return true;
	}
	if (a.get_type() == Variant::ARRAY && b.get_type() == Variant::ARRAY) {
		Array x = a, y = b;
		if (x.size() != y.size()) {
			return false;
		}
		for (int64_t i = 0; i < x.size(); i++) {
			if (!eq(x[i], y[i])) {
				return false;
			}
		}
		return true;
	}
	if (a.get_type() != b.get_type()) {
		return false;
	}
	return a == b;
}

int64_t to_int(const Variant &v) {
	switch (v.get_type()) {
		case Variant::INT: return (int64_t)v;
		case Variant::FLOAT: return (int64_t)(double)v;
		case Variant::BOOL: return (bool)v ? 1 : 0;
		case Variant::STRING: return String(v).to_int();
		default: return 0;
	}
}

} // namespace py

// ---------------------------------------------------------------- bridge

PlayerState PlayerState::from(const Dictionary &values) {
	PlayerState p;
	auto value_or = [&](const char *key, int64_t fallback) {
		Variant v = values.get(key, Variant());
		return py::truthy(v) ? py::to_int(v) : fallback;
	};
	p.objid = value_or("objid", 0);
	p.worldid = value_or("worldid", 0);
	p.xmp = value_or("xmp", 0);
	p.ymp = value_or("ymp", 0);
	p.wmp = value_or("wmp", 10 * 1024);
	p.hmp = value_or("hmp", 20 * 1024);
	p.hp = value_or("hp", 0);
	p.maxhp = value_or("maxhp", 0);
	p.facing = py::to_int(values.get("facing", (int64_t)1));
	p.alive = py::truthy(values.get("alive", true));
	p.raw = values.duplicate(false);
	return p;
}

const PlayerState *Bridge::player() const {
	if (focus >= 0) {
		const PlayerState *p = players.find(focus);
		if (p != nullptr) {
			return p;
		}
	}
	return players.order.empty() ? nullptr : players.find(players.order.front());
}

int64_t Bridge::request_player_teleport(int64_t oid, int64_t player_id, const Array &point) {
	serial += 1;
	Dictionary command;
	command["kind"] = "teleport";
	command["id"] = oid;
	command["player"] = player_id;
	command["point"] = point.duplicate(false);
	command["token"] = serial;
	commands.push_back(command);
	Dictionary event;
	event["kind"] = "player_teleport_result";
	event["objid"] = oid;
	event["source_oid"] = oid;
	event["command_id"] = serial;
	event["token"] = serial;
	event["success"] = true;
	event["ok"] = true;
	event["applied"] = true;
	events.push_back(event);
	return serial;
}

Array Bridge::poll_events() {
	Array out = events;
	events = Array();
	return out;
}

void Transport::send_delta(const PackedByteArray &payload) {
	std::string err;
	Dictionary message = decode_delta(*layouts, payload, &err);
	if (!err.empty()) {
		error = err;
		return;
	}
	// Transport._send_raw: the cleared-message mutation, the snapshot, then
	// the events (which read only the message)
	Array events = delta_events(*layouts, message, &err);
	if (!err.empty()) {
		error = err;
		return;
	}
	if (instance != nullptr && instance->snapshot) {
		instance->snapshot->apply(message);
		if (!instance->snapshot->error.empty() && error.empty()) {
			error = instance->snapshot->error;
		}
	}
	for (int64_t i = 0; i < events.size(); i++) {
		output.push_back(events[i]);
	}
	if (wire_sink && error.empty()) wire_sink(12, payload);
}

void Transport::send_chat(const String &speaker, const String &text) {
	Dictionary event;
	event["kind"] = "npc_say";
	event["speaker"] = speaker;
	event["text"] = text;
	output.push_back(event);
	if (wire_sink) {
		Dictionary chat;
		chat["username_"] = speaker;
		chat["message_"] = text;
		chat["chattype_"] = (int64_t)2; // native CHAT_ENEMY
		std::string err;
		auto payload = layouts->encode("Chat", chat, &err);
		if (err.empty()) wire_sink(20, payload);
		else error = err;
	}
}

// The library's own "wmp"/"hmp" keys (names.h): no String built per read
// (MEASURED 2026-11-10, SC lag session: these two reads were 13 % of the
// server's main thread in two Cathedral rooms). Same lookup.
double Actor::w() const { return gen::num(props.get(N().wmp, (int64_t)0)); }
double Actor::h() const { return gen::num(props.get(N().hmp, (int64_t)0)); }

// ---------------------------------------------------------------- supply

// game_settings.supply_rates(defaults, map_id)
std::pair<double, std::vector<std::pair<int64_t, double>>> SupplyDrops::rates(const std::string &map_id) {
	static const std::set<std::string> hulk = { "egy_hulk", "hulk_normal", "hulk_mid", "egy_run" };
	static const std::set<std::string> elite = { "egy_hulk", "hulk_mid", "cave_boss", "dumb_boss", "jungle_mid",
		"jungle_boss", "lab_mid", "lab_hard" };
	double health, ammo, ec;
	if (hulk.count(map_id)) {
		health = ammo = ec = 5.;
	} else if (map_id == "lab_mid") {
		health = ammo = ec = 1.;
	} else {
		health = ammo = elite.count(map_id) ? 2. : 1.;
		ec = 0.;
	}
	double total = health + ammo + ec;
	std::vector<std::pair<int64_t, double>> table;
	if (total <= 0) {
		return { 0.0, table };
	}
	table.push_back({ 18, health });
	table.push_back({ 21, ammo });
	std::vector<std::pair<int64_t, double>> weights;
	if (hulk.count(map_id)) {
		weights = { { 49, 3. }, { 96, 11. }, { 50, 4. }, { 97, 4. } };
	} else if (map_id == "lab_mid") {
		weights = { { 49, 10. }, { 96, 8. }, { 50, 3. } };
	} else {
		weights = { { 49, 1. }, { 96, 1. }, { 50, 1. } };
	}
	double weight_total = 0;
	for (auto &w : weights) {
		weight_total += w.second;
	}
	if (ec > 0) {
		for (auto &w : weights) {
			table.push_back({ w.first, ec * w.second / weight_total });
		}
	}
	return { std::min(1., total / 100.), table };
}

std::vector<std::pair<int64_t, double>> SupplyDrops::outcomes(const std::vector<std::pair<int64_t, double>> &extra) const {
	auto [chance, table] = rates_hook ? rates_hook() : rates(map_id);
	double total = 0;
	for (auto &row : table) {
		total += row.second;
	}
	std::vector<std::pair<int64_t, double>> rows;
	if (total > 0) {
		for (auto &row : table) {
			rows.push_back({ row.first, chance * row.second / total });
		}
	}
	double extra_total = 0;
	for (auto &row : extra) {
		extra_total += row.second;
	}
	double scale = extra_total > 0 ? std::min(1., std::max(0., 1. - chance) / extra_total) : 0.;
	for (auto &row : extra) {
		rows.push_back({ row.first, row.second * scale });
	}
	return rows;
}

PyRandom SupplyDrops::os_random() {
	std::random_device device;
	return PyRandom(((int64_t)device() << 31) ^ (int64_t)device());
}

Variant SupplyDrops::killed(double x, double y, const std::vector<std::pair<int64_t, double>> &extra) {
	auto table = outcomes(extra);
	bool any = false;
	for (auto &row : table) {
		any = any || row.second > 0;
	}
	if (!any) {
		return Variant();
	}
	double roll = rng.random(), cumulative = 0.;
	for (auto &row : table) {
		cumulative += row.second;
		if (roll >= cumulative) {
			continue;
		}
		Dictionary props;
		props["xmp_"] = py::round(x);
		props["ymp_"] = py::round(y);
		Dictionary item;
		item["type_"] = row.first;
		Array items;
		items.push_back(item);
		Dictionary loot;
		loot["props_"] = props;
		loot["itemprops_"] = items;
		pending.push_back(loot);
		return row.first;
	}
	return Variant();
}

void SupplyDrops::flush() {
	while (!pending.is_empty()) {
		Dictionary delta;
		delta["createloot_"] = pending[0];
		std::string err;
		PackedByteArray payload = server->layouts->encode("Delta", delta, &err);
		if (!err.empty()) {
			if (error->empty()) {
				*error = err;
			}
			return;
		}
		server->send_delta(payload);
		pending.remove_at(0);
	}
}

// ---------------------------------------------------------------- session

ActorSession::ActorSession(Transport *p_server, RoomInstance *p_instance, Bridge *p_bridge, Pack *p_pack, std::string p_map,
		const Factory &enemies_factory, const Factory &mechanics_factory, const PresentationFactory &presentation_factory) :
		server(p_server), instance(p_instance), bridge(p_bridge), pack(p_pack), recipe(p_instance->recipe),
		map_id(std::move(p_map)), layouts(p_server->layouts), batch(p_server->layouts, 1), rng(p_instance->seed) {
	Dictionary creators = recipe.get("creators", Dictionary());
	for (const ObjKey &key : instance->snapshot->objects.order) {
		if (key.first != 1) {
			continue;
		}
		const WorldSnapshot::Object *obj = instance->snapshot->objects.find(key);
		Dictionary props = plain(py::deepcopy(obj->props));
		int64_t oid = key.second;
		Actor row;
		row.id = oid;
		row.vid = props.get("vid", "");
		row.props = props;
		for (int i = 0; i < 2; i++) {
			Variant v = props.get(i == 0 ? "xmp" : "ymp", (int64_t)0);
			row.pos[i] = gen::num(v);
			row.pos_int[i] = v.get_type() == Variant::INT;
		}
		row.hp = props.get("hitpoints", Variant());
		Variant creator = creators.has(oid) ? creators[oid] : creators.get(String::num_int64(oid), (int64_t)0);
		if (py::truthy(creator)) {
			row.has_creator = true;
			row.creator = py::to_int(creator);
		}
		actors.set(oid, row);
		set_wire_birth(oid, 0);
	}
	int64_t top = 0;
	for (int64_t oid : actors.order) {
		top = std::max(top, oid);
	}
	next_id = top + 1000;
	supplies = std::make_unique<SupplyDrops>(server, &error, map_id, PyRandom(p_instance->seed ^ 0x10a7));
	presentation = presentation_factory(this);
	for (int64_t oid : std::vector<int64_t>(actors.order)) {
		presentation->body_created(oid);
	}
	enemies = enemies_factory(this);
	mechanics = mechanics_factory(this);
	enemies->prepare();
	mechanics->prepare();
}

Dictionary ActorSession::normalize(const String &type, const Variant &value) {
	std::string err;
	Variant out = gen::normalize(*layouts, type, value, &err);
	if (!err.empty() && error.empty()) {
		error = err;
	}
	return out;
}

Dictionary ActorSession::template_props(const String &vid) {
	if (vid.is_empty() && map_id == "sc_run") {
		return Dictionary(); // sc_run ScRunPack.props(''): the laser's damage volumes
	}
	Dictionary templates = pack->dynamic_templates();
	if (!templates.has(vid)) {
		if (error.empty()) {
			error = map_id + " dynamic template missing: " + py::utf8(vid);
		}
		return Dictionary();
	}
	return py::deepcopy(templates[vid]);
}

int64_t ActorSession::create(const String &vid, double x, double y, int64_t creator, const Dictionary &changes) {
	Dictionary props = template_props(vid);
	Array keys = changes.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		props[keys[i]] = changes[keys[i]];
	}
	props["vid"] = vid;
	props["xmp"] = py::round(x);
	props["ymp"] = py::round(y);
	next_id += 1;
	int64_t oid = next_id;
	Actor row;
	row.id = oid;
	row.vid = props.get("vid", "");
	row.props = props;
	row.pos[0] = gen::num(props["xmp"]);
	row.pos[1] = gen::num(props["ymp"]);
	row.pos_int[0] = row.pos_int[1] = true;
	row.hp = props.get("hitpoints", Variant());
	row.has_creator = true;
	row.creator = creator;
	actors.set(oid, row);
	set_wire_birth(oid, sent_ms);
	pending_creates[oid] = batch.create(oid, normalize("Properties", props), creator, 0);
	pending_order.push_back(oid);
	presentation->body_created(oid);
	return oid;
}

void ActorSession::set_wire_birth(int64_t oid, int64_t born_ms) {
	Actor *row = actor(oid);
	row->wire_born_ms = born_ms;
	row->born = (double)born_ms / 1000.;
	Variant lifetime = row->props.get("lifetime", (int64_t)0);
	if (py::truthy(lifetime) && gen::num(lifetime) > 0) {
		lifetimes.set(oid, born_ms + py::to_int(lifetime));
	} else {
		lifetimes.pop(oid);
	}
}

void ActorSession::created_at_end(int64_t oid) {
	auto found = pending_creates.find(oid);
	if (found == pending_creates.end() || !in_step || room_time <= frame_start) {
		return;
	}
	found->second["offset_"] = slice_ms;
	set_wire_birth(oid, wire_end_ms);
}

int ActorSession::wire_lifetime_due(int64_t oid) const {
	const int64_t *deadline = lifetimes.find(oid);
	if (deadline == nullptr) {
		return -1;
	}
	return wire_end_ms >= *deadline ? 1 : 0;
}

void ActorSession::finalize_birth_offsets() {
	std::vector<std::pair<int64_t, int64_t>> offsets;
	std::map<int64_t, int64_t> offset_of;
	for (int64_t oid : pending_order) {
		auto f = pending_creates.find(oid);
		if (f == pending_creates.end()) {
			continue;
		}
		int64_t offset = py::to_int(f->second["offset_"]);
		if (offset > 0) {
			offsets.push_back({ oid, offset });
			offset_of[oid] = offset;
		}
	}
	std::map<int64_t, int64_t> creators;
	for (auto &[oid, offset] : offsets) {
		Dictionary create = pending_creates[oid]["create_"];
		int64_t creator = py::to_int(create.get("creatorid_", (int64_t)0));
		if (creator) {
			creators[creator] = std::max(creators.count(creator) ? creators[creator] : (int64_t)0, offset);
		}
	}
	for (int64_t i = 0; i < batch.objects.size(); i++) {
		Dictionary update = batch.objects[i];
		auto born = offset_of.find(py::to_int(update["objid_"]));
		if (born != offset_of.end()) {
			update["offset_"] = std::max(py::to_int(update.get("offset_", (int64_t)0)), born->second);
		}
	}
	for (int64_t i = 0; i < batch.general.size(); i++) {
		Dictionary update = batch.general[i];
		Variant destroy = update.get("destroy_", Variant());
		if (!py::truthy(destroy)) {
			continue;
		}
		int64_t objid = py::to_int(((Dictionary)destroy)["objid_"]);
		auto born = offset_of.find(objid);
		if (born != offset_of.end()) {
			update["offset_"] = std::max(py::to_int(update.get("offset_", (int64_t)0)), born->second);
		}
		auto made = creators.find(objid);
		if (made != creators.end()) {
			update["offset_"] = std::max(py::to_int(update.get("offset_", (int64_t)0)), made->second);
		}
	}
}

void ActorSession::expire_lifetimes() {
	std::vector<std::pair<int64_t, int64_t>> rows;
	for (int64_t oid : lifetimes.order) {
		rows.push_back({ oid, *lifetimes.find(oid) });
	}
	for (auto &[oid, deadline] : rows) {
		if (wire_end_ms < deadline || !actors.has(oid)) {
			continue;
		}
		expire_actor(oid);
	}
}

void ActorSession::expire_actor(int64_t oid) {
	if (enemies->expire(oid) || mechanics->expire(oid)) {
		return;
	}
	retire(oid, "LIFETIME");
}

bool ActorSession::unlock(const String &key_in) {
	String key = key_in;
	Dictionary metadata = recipe.get("metadata", Dictionary());
	if (key == "encounter:" + py::to_str(metadata.get("encounter_kind", Variant())) && py::truthy(metadata.get("encounter_key", Variant()))) {
		key = metadata["encounter_key"];
	}
	if (instance->flags.has(key)) {
		return false;
	}
	instance->flags[key] = true;
	return true;
}

void ActorSession::retire(int64_t oid, const Variant &reason, bool native) {
	if (retired.count(oid)) {
		return;
	}
	retired.insert(oid);
	lifetimes.pop(oid);
	actors.pop(oid);
	bool lifetime = (reason.get_type() == Variant::STRING && (String)reason == "LIFETIME") ||
			(reason.get_type() == Variant::INT && (int64_t)reason == 6);
	int64_t offset = (in_step && lifetime && room_time > frame_start) ? slice_ms : 0;
	batch.destroy(oid, 1, reason, offset);
}

void ActorSession::feedback(const Dictionary &event) {
	if (event.get("kind", Variant()) == Variant("player_teleport_result")) {
		if (mechanics->has_teleport_feedback()) {
			mechanics->teleport_feedback(event);
		}
		return;
	}
	if (event.get("ownerid", Variant()).get_type() != Variant::NIL && py::to_int(event["ownerid"]) != 1) {
		return;
	}
	if (enemies->feedback(event) || mechanics->feedback(event)) {
		return;
	}
	Variant victim = event.has("victim") ? event["victim"] : event.get("objid", (int64_t)0);
	int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
	Actor *row = actor(oid);
	if (row == nullptr || py::truthy(row->props.get("invulnerable", Variant()))) {
		return;
	}
	String kind = py::to_str(event.get("kind", Variant()));
	if (kind == "damage" && row->hp.get_type() != Variant::NIL) {
		int64_t value = std::max((int64_t)0, py::to_int(event.get("value", (int64_t)0)));
		int64_t hp = py::to_int(row->hp) - value;
		row->hp = hp;
		row->props["hitpoints"] = std::max((int64_t)0, hp);
		batch.modify(oid, "HITPOINTS", std::max((int64_t)0, hp));
		if (hp <= 0) {
			retire(oid, "HITPOINTS");
		}
	} else if (kind == "destroy" && row->hp.get_type() != Variant::NIL) {
		retire(oid, event.get("reason", "INTERNAL"), true);
	}
}

void ActorSession::step(double dt) {
	frame_start = room_time;
	in_step = true;
	wire_ms += dt * 1000;
	wire_end_ms = py::round(wire_ms);
	slice_ms = wire_end_ms - sent_ms;
	player = bridge->player();
	players.clear();
	for (int64_t key : bridge->players.order) {
		players.push_back(bridge->players.find(key));
	}
	Array events = bridge->poll_events();
	for (int64_t i = 0; i < events.size(); i++) {
		feedback(events[i]);
	}
	room_time += dt;
	enemies->step(dt);
	mechanics->step(dt);
	expire_lifetimes();
	finalize_birth_offsets();
	batch.dt = slice_ms;
	sent_ms = wire_end_ms;
	std::string err;
	PackedByteArray payload = batch.encode(&err);
	if (!err.empty() && error.empty()) {
		error = err;
	}
	server->send_delta(payload);
	batch.clear();
	pending_creates.clear();
	pending_order.clear();
	in_step = false;
	supplies->flush();
	frames += 1;
}

Dictionary ActorSession::status() {
	Dictionary out;
	out["phase"] = phase;
	out["time"] = room_time;
	out["actors"] = (int64_t)actors.size();
	out["frames"] = frames;
	out["enemies"] = enemies->status();
	out["mechanics"] = mechanics->status();
	return out;
}

void ActorSession::actor_prop(int64_t oid, const String &field, const Variant &value) {
	Actor *row = actor(oid);
	if (row == nullptr) {
		return;
	}
	row->props[field] = value;
	if (field == "vid") {
		row->vid = value;
	}
}

// set around activate and read inside it (sc_boss): per thread, as
// retail_floors (main session, 2026-11-22)
thread_local bool generating_room = false;

// ---------------------------------------------------------------- progress

void change(RoomInstance *instance, int64_t oid, const String &field, const Variant &value, bool emit) {
	ObjKey key{ 1, oid };
	WorldSnapshot::Object *obj = instance->snapshot->objects.find(key);
	if (obj == nullptr) {
		return;
	}
	String name = field + String("_");
	bool changed = !py::eq(obj->props.get(name, Variant()), value);
	obj->props[name] = value;
	Runtime *runtime = instance->runtime.get();
	if (runtime == nullptr) {
		return;
	}
	runtime->actor_prop(oid, field, value);
	DeltaBatch *batch = runtime->delta_batch();
	if (changed && emit && batch != nullptr) {
		String upper = field.to_upper();
		if (value.get_type() == Variant::BOOL) {
			batch->modify(oid, upper, Variant(), value);
		} else if (value.get_type() == Variant::STRING) {
			batch->modify(oid, upper, Variant(), Variant(), value);
		} else {
			batch->modify(oid, upper, value);
		}
	}
}

// A door the player walks through (the run's boundary links). MEASURED in the
// friend's 2026-11-21 retail captures (builds/map-captures-20261121): every
// ice, cave, lab and forest next/prev door and the ice/cave/forest boss gates
// are art with no INTERACT, plus an undrawn TRIGGER box over the opening
// (trigger 1 forward, 255 back); the client draws no prompt there.
// USER-REPORTED 2026-11-21 (Lab room screenshot): "there shouldn't be an
// option to interact with ANY intra room doors anywhere". The gate stays the
// server's (allows() in the boundary check); the door itself never prompts.
static bool walk_in_link(const Dictionary &link) {
	Variant kind = link.get("trigger", link.get("interaction", Variant()));
	return kind == Variant("boundary") || kind == Variant("native-door-boundary");
}

static void quiet_door(RoomInstance *instance, int64_t oid, bool emit) {
	WorldSnapshot::Object *obj = instance->snapshot->objects.find(ObjKey{ 1, oid });
	if (obj == nullptr) {
		return;
	}
	Variant interact = obj->props.get("interact_", Variant());
	if (interact.get_type() != Variant::NIL && py::to_int(interact) != 0) {
		change(instance, oid, "interact", (int64_t)0, emit);
	}
	obj->props.erase("interactdescription_");
}

void apply_progress(LevelRun *run, RoomInstance *instance, bool emit) {
	Dictionary links = instance->recipe.get("links", Dictionary());
	Array ids = links.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary link = links[ids[i]];
		bool walk_in = walk_in_link(link);
		if (walk_in) {
			quiet_door(instance, py::to_int(ids[i]), emit);
		}
		if (!py::truthy(link.get("requires", Variant()))) {
			continue;
		}
		bool enabled = run->allows(link, instance->role);
		int64_t oid = py::to_int(ids[i]);
		if (!walk_in) {
			change(instance, oid, "interact", enabled ? (int64_t)1 : (int64_t)0, emit);
		}
		Variant destination = link.get("destination", Variant());
		if (py::truthy(link.get("external", Variant())) || destination == Variant("home") || destination == Variant("lobby")) {
			change(instance, oid, "draw", enabled, emit);
		}
	}
}

bool initial_snapshot(const std::shared_ptr<Layouts> &layouts, LevelRun *run, RoomInstance *instance, std::string *error,
		const std::function<void(Dictionary &)> &prepare_document) {
	if (!instance->snapshot) {
		Dictionary document = py::deepcopy(instance->recipe["world"]);
		Dictionary chosen = instance->recipe["objects"];
		Array ids = py::sorted(chosen.keys());
		Array rows;
		for (int64_t i = 0; i < ids.size(); i++) {
			Dictionary row;
			row["objid_"] = py::to_int(ids[i]);
			std::string err;
			row["props_"] = gen::normalize(*layouts, "Properties", chosen[ids[i]], &err);
			if (!err.empty()) {
				*error = err;
				return false;
			}
			rows.push_back(row);
		}
		Dictionary worldstate = document["worldstate_"];
		Dictionary serverworld = worldstate["serverworld_"];
		serverworld["obj_"] = rows;
		Dictionary spawn;
		spawn["worldid_"] = (int64_t)1;
		spawn["objid_"] = ((Dictionary)instance->recipe["metadata"])["spawn_marker_id"];
		document["spawnobj_"] = spawn;
		document["worldid_"] = (int64_t)2;
		serverworld["ownerid_"] = (int64_t)1;
		worldstate["clientworld_"] = Array();
		if (prepare_document) {
			prepare_document(document);
		}
		instance->snapshot = std::make_unique<WorldSnapshot>(layouts, document);
		if (!instance->snapshot->error.empty()) {
			*error = instance->snapshot->error;
			return false;
		}
	}
	apply_progress(run, instance, false);
	return true;
}

void terrain_visit(const Variant &value, const std::set<int64_t> &terrain, std::set<int64_t> &out) {
	auto is_int = [](const Variant &v) { return v.get_type() == Variant::INT || v.get_type() == Variant::BOOL; };
	auto add = [&](const Variant &v) {
		int64_t n = v.get_type() == Variant::BOOL ? ((bool)v ? 1 : 0) : (int64_t)v;
		if (terrain.count(n)) {
			out.insert(n);
		}
	};
	if (value.get_type() == Variant::DICTIONARY) {
		Dictionary d = value;
		Array keys = d.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant key = keys[i];
			String text = py::to_str(key);
			bool digits = !text.is_empty();
			for (int64_t c = 0; c < text.length(); c++) {
				digits = digits && text[c] >= '0' && text[c] <= '9';
			}
			if (digits) {
				add(text.to_int());
			}
			Variant child = d[key];
			if ((text.ends_with("_id") || text == "objid" || text == "id") && is_int(child)) {
				add(child);
			}
			terrain_visit(child, terrain, out);
		}
	} else if (value.get_type() == Variant::ARRAY) {
		Array a = value;
		for (int64_t i = 0; i < a.size(); i++) {
			if (is_int(a[i])) {
				add(a[i]);
			}
			terrain_visit(a[i], terrain, out);
		}
	}
}

std::set<int64_t> recipe_terrain(const Dictionary &recipe) {
	std::set<int64_t> out;
	Dictionary objects = recipe["objects"];
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		Variant kind = ((Dictionary)objects[ids[i]]).get("terraintype", Variant());
		if (py::eq(kind, (int64_t)1) || py::eq(kind, (int64_t)2)) {
			out.insert(py::to_int(ids[i]));
		}
	}
	return out;
}

// ---------------------------------------------------------------- worker

Worker::Worker(std::string p_map, std::shared_ptr<Archive> p_archive, std::unique_ptr<Pack> pack, int64_t seed) :
		map_id(std::move(p_map)), archive(std::move(p_archive)), layouts(Layouts::load(*archive)),
		run(std::make_unique<LevelRun>(std::move(pack), seed)), server(layouts) {
	bridges["entry"] = std::make_unique<Bridge>();
	bridge = bridges["entry"].get();
}

Array Worker::dynamic_ids(RoomInstance *instance) {
	std::set<int64_t> found;
	if (instance->runtime) {
		instance->runtime->terrain_ids(recipe_terrain(instance->recipe), found);
	}
	Array out;
	for (int64_t oid : found) {
		out.push_back(oid);
	}
	return out;
}

Dictionary Worker::activate(const String &role_in, bool want_reply, bool resume) {
	if (!run->pack->room_names().has(role_in)) {
		return failure("ValueError: Unknown room: " + role_in);
	}
	std::string r = py::utf8(role_in);
	role = r;
	run->current = r;
	std::unique_ptr<Bridge> &slot = bridges[r];
	if (!slot) {
		slot = std::make_unique<Bridge>();
	}
	bridge = slot.get();
	RoomInstance *instance = run->room(r);
	if (instance == nullptr) {
		return failure(py::str(run->error));
	}
	server.instance = instance;
	if (!instance->runtime) {
		std::string err;
		if (!initial_snapshot(layouts, run.get(), instance, &err, [this, instance](Dictionary &document) { prepare_document(instance, document); })) {
			return failure(py::str(err));
		}
		instance->runtime = create_runtime(instance);
		if (!error.empty()) {
			return failure(py::str(error));
		}
		wrappers.insert(r);
	}
	progress(instance, true);
	return want_reply ? reply(true) : Dictionary();
}

Dictionary Worker::step(const Dictionary &command) {
	String r = command.get("role", py::str(role));
	if (py::utf8(r) != role) {
		Dictionary activated = activate(r, false, false);
		if (activated.has("ok") && !(bool)activated["ok"]) {
			return activated;
		}
	}
	RoomInstance *instance = run->room(role);
	Runtime *runtime = instance->runtime.get();
	// set_players
	bridge->players = OrderedMap<int64_t, PlayerState>();
	Array rows = command.get("players", Array());
	for (int64_t i = 0; i < rows.size(); i++) {
		PlayerState p = PlayerState::from(rows[i]);
		bridge->players.set(py::to_int(((Dictionary)rows[i])["objid"]), p);
	}
	runtime->set_bridge(bridge);
	Array feedback = command.get("feedback", Array());
	for (int64_t i = 0; i < feedback.size(); i++) {
		Dictionary event = ((Dictionary)feedback[i]).duplicate(false);
		Variant who = event.get("player_id", Variant());
		if (who.get_type() == Variant::INT || who.get_type() == Variant::BOOL) {
			Array pair;
			pair.push_back((int64_t)2);
			pair.push_back(who);
			event["player_id"] = pair;
		}
		bridge->events.push_back(event);
	}
	bridge->interact_key = false;
	Controller *mechanics = runtime->mechanics_controller();
	if (mechanics != nullptr && mechanics->has_teleport_press()) {
		for (int64_t key : bridge->players.order) {
			const PlayerState *p = bridge->players.find(key);
			bridge->focus = p->objid;
			mechanics->teleport_press(p);
		}
	}
	Array interactions = command.get("interact", Array());
	for (int64_t i = 0; i < interactions.size(); i++) {
		Dictionary interaction = interactions[i];
		const PlayerState *p = bridge->players.find(py::to_int(interaction.get("player", (int64_t)0)));
		if (mechanics != nullptr && p != nullptr) {
			bridge->focus = p->objid;
			bridge->interact_key = true;
			mechanics->interact(py::to_int(interaction["id"]), p);
		}
	}
	bridge->focus = -1;
	double dt = gen::num(command.get("dt", 1.0 / 60.0));
	if (!(0 <= dt && dt <= .25)) {
		return failure("ValueError: Invalid simulation time slice");
	}
	// At a 20 Hz world tick (retail_game.gd _host_world_hz) a room whose runtime
	// was written for 1/60 s steps (steps60: eub_run's rooms, eff_run's and
	// efb_run's exploration) runs the 50 ms command as three of them: its
	// landings, edges, rebounds, wall turns and timers re-armed from the step
	// that saw them due are the 60 Hz world's (research/docs/WORLD_HZ_20.md:
	// one 50 ms step left an EFB ball hopping over its rest speed, EUB shells
	// bursting 13-20 px back, EFF walkers dithering at edges). Each step sends
	// its own Delta; the reply reaches the room at once, so a later step's
	// events count from the command's start (offset, and a move's interval:
	// the object arrives when it did at 60 Hz). 1 at 60 Hz: unchanged.
	// BARSTEAK_KERNEL_STEP60=0: the whole slice in one step, as before.
	static const bool whole_steps = OS::get_singleton()->get_environment("BARSTEAK_KERNEL_STEP60") == "0";
	const int substeps = steps60(instance) && !whole_steps ? step60::count(dt) : 1;
	if (substeps == 1) {
		runtime->step(dt);
	} else {
		const double sub = dt / substeps;
		for (int k = 0; k < substeps && error.empty() && server.error.empty(); k++) {
			const int64_t first = server.output.size();
			runtime->step(sub);
			const int64_t lead = py::round(sub * k * 1000);
			for (int64_t i = first; lead > 0 && i < server.output.size(); i++) {
				Dictionary event = server.output[i];
				if (event.has("offset")) {
					event["offset"] = py::to_int(event["offset"]) + lead;
				}
				if (py::to_str(event.get("kind", "")) == "move") {
					event["dt"] = py::to_int(event.get("dt", (int64_t)50)) + lead;
				}
			}
		}
	}
	if (!error.empty()) {
		return failure(py::str(error));
	}
	if (!server.error.empty()) {
		return failure(py::str(server.error));
	}
	if (encounter_finished(instance) || py::truthy(instance->flags.get(py::str("encounter:" + role), Variant()))) {
		run->mark_defeated(role);
	}
	after_runtime_step(instance);
	progress(instance, true);
	after_progress(instance);
	if (!server.error.empty()) {
		return failure(py::str(server.error));
	}
	sequence += 1;
	return reply(false);
}

Dictionary Worker::reply(bool initial) {
	RoomInstance *instance = run->room(role);
	Array events = server.output;
	server.output = Array();
	Array commands = bridge->commands;
	bridge->commands = Array();
	Dictionary result;
	Dictionary extra;
	decorate_reply(extra, commands, instance, initial);
	result["ok"] = true;
	result["role"] = py::str(role);
	result["sequence"] = sequence;
	result["events"] = events;
	result["commands"] = commands;
	result["flags"] = instance->flags.duplicate(true);
	result["defeated"] = run->defeated_list();
	result["completed"] = run->completed;
	result["status"] = instance->runtime->status();
	Array ek = extra.keys();
	for (int64_t i = 0; i < ek.size(); i++) {
		result[ek[i]] = extra[ek[i]];
	}
	if (initial) {
		Array objects;
		for (const ObjKey &key : instance->snapshot->objects.order) {
			if (key.first != 1) {
				continue;
			}
			Array row;
			row.push_back(key.second);
			row.push_back(strip(instance->snapshot->objects.find(key)->props));
			objects.push_back(row);
		}
		result["objects"] = objects;
	}
	return result;
}

} // namespace fullrun
