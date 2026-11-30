// The Fungus Cave machines on a RunObjects store (see mb_cave_fsm_store.h).

#include "mb_cave_fsm_store.h"

#include "run_objects.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace cavefsm {

static Dictionary objects_of(const Dictionary &store) {
	return store.get("objects", Dictionary());
}

bool StoreWorld::exists(int64_t id) {
	return objects_of(store).has(id);
}

Dictionary StoreWorld::props(int64_t id) {
	const Variant p = objects_of(store).get(id, Variant());
	return p.get_type() == Variant::DICTIONARY ? Dictionary(p) : Dictionary();
}

Array StoreWorld::object_ids() {
	return objects_of(store).keys();
}

bool StoreWorld::target_valid(const Variant &key) {
	for (const Variant &k : connected) {
		if (k == key) return true;
	}
	return false;
}

bool StoreWorld::terrain_at(const Vector2 &point, bool solid_only) {
	return !RunObjects::terrain_overlaps(store, Rect2(point, Vector2(0.5, 0.5)), solid_only).is_empty();
}

void StoreWorld::create(int64_t id, const Dictionary &p) {
	Array e;
	e.push_back("create");
	e.push_back(id);
	e.push_back(p.duplicate(true));
	effects.push_back(e);
	RunObjects::create(store, id, p);
}

void StoreWorld::set_props(int64_t id, const Dictionary &values) {
	Array e;
	e.push_back("set_props");
	e.push_back(id);
	e.push_back(values.duplicate(true));
	effects.push_back(e);
	RunObjects::set_props(store, id, values);
}

void StoreWorld::move_to_mp(int64_t id, double xmp, double ymp, int64_t dt_ms) {
	Array e;
	e.push_back("move");
	e.push_back(id);
	e.push_back(xmp);
	e.push_back(ymp);
	e.push_back(dt_ms);
	effects.push_back(e);
	RunObjects::move_to_mp(store, id, xmp, ymp, dt_ms);
}

void StoreWorld::anim(int64_t id, int64_t anim_id, int64_t ms) {
	Array e;
	e.push_back("anim");
	e.push_back(id);
	e.push_back(anim_id);
	e.push_back(ms);
	effects.push_back(e);
	// WorldHost.anim: the live object's play_anim (its animprops)
	if (!exists(id)) return;
	Dictionary clip;
	clip["animid"] = anim_id;
	clip["time"] = ms > 1 ? ms : int64_t(1);
	clip["pos"] = int64_t(0);
	clip["loop"] = false;
	Dictionary values;
	values["animprops"] = clip;
	RunObjects::set_props(store, id, values);
}

void StoreWorld::destroy(int64_t id, int64_t reason) {
	Array e;
	e.push_back("destroy");
	e.push_back(id);
	e.push_back(reason);
	effects.push_back(e);
	RunObjects::destroy(store, id, reason);
}

void StoreWorld::native_destroyed(int64_t id, int64_t reason, const String &vid, const Vector2 &pos, const Vector2 &size, bool no_drop) {
	Array e;
	e.push_back("drop");
	e.push_back(id);
	e.push_back(reason);
	e.push_back(vid);
	e.push_back(pos);
	e.push_back(size);
	e.push_back(no_drop);
	effects.push_back(e);
}

void StoreRoom::populate(const Dictionary &store, const Array &objects, const Dictionary &templates, int64_t room_seed, int64_t first_id) {
	world.store = store;
	room.templates = templates;
	room.populate(objects, room_seed, first_id);
}

void StoreRoom::step(double dt, const std::vector<Target> &targets, const std::vector<Variant> &connected) {
	world.connected = connected;
	room.step(dt, targets);
}

Array StoreRoom::drain() {
	const Array out = world.effects;
	world.effects = Array();
	return out;
}

} // namespace cavefsm

CaveFsmStore::CaveFsmStore() :
		room(std::make_unique<cavefsm::StoreRoom>()) {}

void CaveFsmStore::populate(const Dictionary &store, const Array &objects, const Dictionary &templates, int64_t room_seed, int64_t first_id) {
	room->populate(store, objects, templates, room_seed, first_id);
}

void CaveFsmStore::step(double dt, const Array &players, const Array &connected) {
	std::vector<cavefsm::Target> targets;
	for (int64_t n = 0; n < players.size(); n++) {
		const Array p = players[n];
		targets.push_back({ p[0], Rect2(p[1]) });
	}
	std::vector<Variant> keys;
	for (int64_t n = 0; n < connected.size(); n++) keys.push_back(connected[n]);
	room->step(dt, targets, keys);
}

void CaveFsmStore::on_damage(int64_t id, int64_t dealt) {
	room->room.damaged(id, dealt);
}

void CaveFsmStore::on_native_destroy(int64_t id, int64_t reason) {
	room->room.native_destroy(id, reason);
}

Array CaveFsmStore::drain() {
	return room->drain();
}

Array CaveFsmStore::machine_ids() const {
	Array out;
	for (int64_t id : room->room.order) out.push_back(id);
	return out;
}

Variant CaveFsmStore::machine_view(int64_t id) const {
	return cavefsm::view(room->room.machine(id));
}

void CaveFsmStore::_bind_methods() {
	ClassDB::bind_method(D_METHOD("populate", "store", "objects", "templates", "room_seed", "first_id"), &CaveFsmStore::populate);
	ClassDB::bind_method(D_METHOD("step", "dt", "players", "connected"), &CaveFsmStore::step);
	ClassDB::bind_method(D_METHOD("on_damage", "id", "dealt"), &CaveFsmStore::on_damage);
	ClassDB::bind_method(D_METHOD("on_native_destroy", "id", "reason"), &CaveFsmStore::on_native_destroy);
	ClassDB::bind_method(D_METHOD("drain"), &CaveFsmStore::drain);
	ClassDB::bind_method(D_METHOD("machine_ids"), &CaveFsmStore::machine_ids);
	ClassDB::bind_method(D_METHOD("machine_view", "id"), &CaveFsmStore::machine_view);
	ClassDB::bind_method(D_METHOD("get_next_id"), &CaveFsmStore::get_next_id);
}
