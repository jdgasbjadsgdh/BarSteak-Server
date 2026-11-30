#include "gate_rotation.h"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace {

struct Spec {
	const char *name, *shut_vid, *open_vid;
	int64_t mk, deed, keyuse;
	const char *boss_map;
};

// MEASURED (KEY captures 2026-11-06/07): gatename, the unopened and opened
// vids, mk, an unopened gate's requireddeed and its keyuse. Labportal and
// jungleportal (the normal Temple's and Strands' opened vids) are the only
// ones no capture shows opened: INFERRED from the others' pattern (the
// September snapshot has jungleportal standing). The r4 boss map is this
// build's (WorldMissions): the gate leads to its entrance (the full run where
// it is built); "" is a zone this server cannot play.
const Spec SPECS[] = {
	{"Frozen Blight", "nuiceportal", "iceportal", 1, -1, -1, ""},
	{"Fire Forest", "nuforestportal", "forestportal", 1, -1, -1, ""},
	{"Fungus Cave", "nucaveportal", "caveportal", 2, -1, 2, ""},
	{"Vanquished", "nucityportal", "cityportal", 2, -1, 7, ""},
	{"Underground Base", "nudumbportal", "dumbportal", 3, -1, 3, ""},
	{"Strands", "nujungleportal", "jungleportal", 3, -1, 5, ""},
	{"Graveyard", "nuhulkportal", "hulkportal", 4, -1, 4, "hulk_normal"},
	{"Temple of the Lost", "nulabportal", "labportal", 4, -1, 6, ""},
	{"Elite Frozen Blight", "nueiceportal", "eiceportal", 2, -1, -1, "ice_boss"},
	{"Elite Fire Forest", "nueforestportal", "eforestportal", 2, 1, -1, "forest_boss"},
	{"Elite Fungus Cave", "nuecaveportal", "ecaveportal", 3, 2, 2, "cave_boss"},
	{"Elite Vanquished", "nuecityportal", "ecityportal", 3, 7, 7, "city_boss"},
	{"Elite Underground Base", "nuedumbportal", "edumbportal", 4, 3, 3, "dumb_boss"},
	{"Elite Strands", "nuejungleportal", "ejungleportal", 4, 5, 5, "jungle_boss"},
	{"Elite Graveyard", "nuehulkportal", "ehulkportal", 5, 4, 4, "egy"},
	{"Elite Temple of the Lost", "nuelabportal", "elabportal", 5, 6, 6, "lab_hard"},
};
constexpr int SPEC_COUNT = int(sizeof(SPECS) / sizeof(SPECS[0]));

int64_t mp(double v) { return int64_t(std::llround(v * 512.0)); }

} // namespace

Array GateRotation::gates() {
	Array out;
	for (const Spec &s : SPECS) {
		Array row;
		row.push_back(String(s.name));
		row.push_back(String(s.shut_vid));
		row.push_back(String(s.open_vid));
		row.push_back(s.mk);
		row.push_back(s.deed);
		row.push_back(s.keyuse);
		row.push_back(String(s.boss_map));
		out.push_back(row);
	}
	return out;
}

// MEASURED: live slots (client xmp/ymp 67840/-49152 and 1001728/-98304 ...)
// that the September snapshot does not have, plus EschatonMap.SHIFT
// (192, 1472). Size 55 x 80 like every gate.
Array GateRotation::extra_slots() {
	Array out;
	out.push_back(Rect2(324.5, 992.0, 55.0, 80.0));
	out.push_back(Rect2(1956.5, 1280.0, 55.0, 80.0));
	return out;
}

int64_t GateRotation::scaled(int64_t ms) const {
	return std::max<int64_t>(1, int64_t(std::llround(double(ms) / speed)));
}

int64_t GateRotation::open_ms() const { return scaled(OPEN_MS); }

int64_t GateRotation::refill_delay() {
	std::uniform_int_distribution<int64_t> pick(scaled(REFILL_MIN_MS), scaled(REFILL_MAX_MS));
	return pick(rng);
}

void GateRotation::fill(Slot &slot, int64_t now, int64_t age) {
	const std::vector<int> &listed = slot.restricted ? slot.allowed : playable;
	if (listed.empty()) return;
	// the normal-zone cap (set_normal_cap): every other slot's standing gate,
	// and an empty one-gate slot held for its gate
	std::vector<int> all;
	if (normal_cap > 0 && listed.size() > 1) {
		std::vector<int64_t> standing(SPEC_COUNT, 0);
		for (const Slot &other : slots) {
			if (&other == &slot) continue;
			if (other.gate.oid != 0 && other.gate.spec >= 0) standing[other.gate.spec]++;
			else if (other.restricted && other.allowed.size() == 1) standing[other.allowed[0]]++;
		}
		for (int spec : listed) {
			if (String(SPECS[spec].name).begins_with("Elite ") || standing[spec] < normal_cap) all.push_back(spec);
		}
		if (all.empty()) return; // (every gate it may hold is capped: it waits)
	} else {
		all = listed;
	}
	// an Elite share (set_slot_elite_share): Elite or not first, then alike
	std::vector<int> elite, other;
	if (slot.elite_share >= 0.0) {
		for (int spec : all) (String(SPECS[spec].name).begins_with("Elite ") ? elite : other).push_back(spec);
	}
	const std::vector<int> *pool = &all;
	if (!elite.empty() && !other.empty()) {
		std::uniform_real_distribution<double> roll(0.0, 1.0);
		pool = roll(rng) < slot.elite_share ? &elite : &other;
	}
	std::uniform_int_distribution<size_t> pick(0, pool->size() - 1);
	Gate gate;
	gate.spec = (*pool)[pick(rng)];
	gate.oid = OBJECT_BASE + serial % OBJECT_SPAN;
	serial++;
	gate.born = now - age;
	slot.gate = gate;
	slot.refill_at = 0;
}

GateRotation::Slot *GateRotation::find(int64_t oid) {
	for (Slot &slot : slots) if (slot.gate.oid == oid && oid != 0) return &slot;
	return nullptr;
}

const GateRotation::Slot *GateRotation::find(int64_t oid) const {
	for (const Slot &slot : slots) if (slot.gate.oid == oid && oid != 0) return &slot;
	return nullptr;
}

void GateRotation::setup(const Array &slot_boxes, const Dictionary &destinations, int64_t seed, int64_t now, int64_t uses) {
	String clock = OS::get_singleton()->get_environment("BARSTEAK_GATE_CLOCK");
	speed = clock.is_valid_float() && clock.to_float() > 0.0 ? clock.to_float() : 1.0;
	rng.seed(uint64_t(seed));
	total_uses = uses > 0 ? uses : TOTAL_USES;
	routes = destinations.duplicate(true);
	playable.clear();
	for (int i = 0; i < SPEC_COUNT; i++) if (routes.has(String(SPECS[i].name))) playable.push_back(i);
	slots.clear();
	destroyed.clear();
	for (int64_t i = 0; i < slot_boxes.size(); i++) {
		Slot slot;
		slot.box = slot_boxes[i];
		Array names = i < slot_gate_names.size() ? Array(slot_gate_names[i]) : Array();
		if (!names.is_empty()) {
			slot.restricted = true;
			for (int spec : playable) if (names.has(String(SPECS[spec].name))) slot.allowed.push_back(spec);
		}
		if (i < slot_elite_share.size()) slot.elite_share = double(slot_elite_share[i]);
		slots.push_back(slot);
	}
	// INFERRED: a server that has been up a while has gates of every age
	std::uniform_int_distribution<int64_t> age(0, scaled(SHUT_MS) - 1);
	for (Slot &slot : slots) {
		fill(slot, now, age(rng));
		// (a slot left empty at the start, its every gate capped, tries again)
		if (slot.gate.oid == 0) slot.refill_at = std::max<int64_t>(1, now);
	}
}

void GateRotation::set_slot_gates(const Array &per_slot) {
	slot_gate_names = per_slot.duplicate(true);
}

void GateRotation::set_slot_elite_share(const Array &per_slot) {
	slot_elite_share = per_slot.duplicate(true);
}

void GateRotation::set_normal_cap(int64_t cap) {
	normal_cap = std::max<int64_t>(0, cap);
}

Array GateRotation::tick(int64_t now) {
	Array events;
	auto event = [&events](const char *what, int64_t oid, int64_t slot, const char *name) {
		Dictionary e;
		e["event"] = String(what);
		e["oid"] = oid;
		e["slot"] = slot;
		e["gate"] = String(name);
		events.push_back(e);
	};
	for (size_t i = 0; i < slots.size(); i++) {
		Slot &slot = slots[i];
		if (slot.gate.oid == 0) {
			if (slot.refill_at > 0 && now >= slot.refill_at) {
				fill(slot, now, 0);
				if (slot.gate.oid != 0) event("new", slot.gate.oid, int64_t(i), SPECS[slot.gate.spec].name);
			}
			continue;
		}
		Gate &gate = slot.gate;
		if (gate.open) continue; // its portal's record closes it (close)
		int64_t age = now - gate.born;
		if (age >= scaled(GONE_MS)) {
			event("gone", gate.oid, int64_t(i), SPECS[gate.spec].name);
			destroyed[gate.oid] = String("INTERNAL");
			slot.gate = Gate();
			slot.refill_at = now + refill_delay();
		}
	}
	return events;
}

Dictionary GateRotation::props_of(const Slot &slot, int64_t now) const {
	const Gate &gate = slot.gate;
	const Spec &spec = SPECS[gate.spec];
	Dictionary route = routes.get(String(spec.name), Dictionary());
	Dictionary p;
	p["xmp"] = mp(slot.box.position.x);
	p["ymp"] = mp(slot.box.position.y);
	p["wmp"] = mp(slot.box.size.x);
	p["hmp"] = mp(slot.box.size.y);
	// How it draws, as every live portal does (MEASURED: the September
	// snapshot's 34 portals, open and unopened alike). z above all: an object
	// whose Properties never set z draws at 40 (DECOMPILED WorldView::
	// getObjectZ, research/docs/ESCHATON_CAPTURE.md), behind scenery under 40
	// (USER-REPORTED 2026-11-11: a gate on the spire "is layered wrong its
	// layerede bellow the background"); pose 1 picks the clip's POSE_AIR state.
	p["z"] = (int64_t)0;
	p["pose"] = (int64_t)1;
	p["draw"] = true;
	p["decorate"] = true;
	p["boundsworld"] = true;
	p["recommend"] = (int64_t)1;
	p["vid"] = String(gate.open ? spec.open_vid : spec.shut_vid);
	Dictionary description;
	description["type"] = (int64_t)3;
	description["gatename"] = String(spec.name);
	description["requireddeed"] = REQUIRE_DEEDS && !gate.open ? spec.deed : (int64_t)-1;
	description["mk"] = spec.mk;
	description["numused"] = gate.used;
	description["totaluses"] = total_uses;
	p["interactdescription"] = description;
	if (gate.open) {
		p["interact"] = INTERACT_OPEN;
		if (!gate.cut) p["lifetime"] = std::max<int64_t>(1, gate.closes_at - now);
	} else {
		p["interact"] = now - gate.born >= scaled(SHUT_MS) ? (int64_t)0 : INTERACT_SHUT;
		int64_t keyuse = route.get("keyuse", (int64_t)-1);
		if (keyuse >= 0) {
			Dictionary reaction;
			reaction["keyuse"] = keyuse;
			p["interactreaction"] = reaction;
		}
	}
	return p;
}

// A gate's row is the same Dictionary from one call to the next while what
// props_of reads is unchanged (every shut gate between its press window's end
// and its going; an open one's lifetime changes every call): the publication
// then skips it as unchanged (StarBreakServer property_changes, PublishRows.
// hub_rows_since) instead of building and diffing it again. MEASURED
// 2026-11-14 (Eschaton, 7 players): ~45 gate rows a publication, all equal to
// the last; objects() 6 ms a second. The publisher may add its own fields
// (hub_rows: invulnerable, removetype, ownertype) to the row it was given,
// the same each time.
Dictionary GateRotation::objects(int64_t now) {
	Dictionary out;
	for (Slot &slot : slots) {
		if (slot.gate.oid == 0) continue;
		const Gate &gate = slot.gate;
		Made made;
		made.oid = gate.oid;
		made.spec = gate.spec;
		made.used = gate.used;
		made.total_uses = total_uses;
		made.open = gate.open;
		made.box = slot.box;
		if (gate.open) {
			made.interact = INTERACT_OPEN;
			if (!gate.cut) made.lifetime = std::max<int64_t>(1, gate.closes_at - now);
		} else {
			made.interact = now - gate.born >= scaled(SHUT_MS) ? (int64_t)0 : INTERACT_SHUT;
			Dictionary route = routes.get(String(SPECS[gate.spec].name), Dictionary());
			made.keyuse = route.get("keyuse", (int64_t)-1);
		}
		if (slot.row.is_empty() || !(made == slot.made)) {
			slot.row = props_of(slot, now);
			slot.made = made;
		}
		out[gate.oid] = slot.row;
		slot.gate.cut = false;
	}
	return out;
}

Dictionary GateRotation::gate(int64_t oid, int64_t now) const {
	const Slot *slot = find(oid);
	if (slot == nullptr) return Dictionary();
	const Gate &g = slot->gate;
	Dictionary route = routes.get(String(SPECS[g.spec].name), Dictionary());
	Dictionary out;
	out["box"] = slot->box;
	out["destination"] = route.get("map", String());
	out["gate"] = String(SPECS[g.spec].name);
	out["open"] = g.open;
	out["pressable"] = g.open || now - g.born < scaled(SHUT_MS);
	out["slot"] = int64_t(slot - slots.data());
	out["numused"] = g.used;
	return out;
}

Dictionary GateRotation::targets(int64_t now) const {
	Dictionary out;
	for (const Slot &slot : slots) if (slot.gate.oid != 0) out[slot.gate.oid] = gate(slot.gate.oid, now);
	return out;
}

bool GateRotation::open(int64_t oid, int64_t now, int64_t closes_at) {
	Slot *slot = find(oid);
	if (slot == nullptr || slot->gate.open || now - slot->gate.born >= scaled(SHUT_MS)) return false;
	slot->gate.open = true;
	slot->gate.closes_at = closes_at;
	slot->gate.used = 0;
	return true;
}

void GateRotation::set_used(int64_t oid, int64_t used) {
	Slot *slot = find(oid);
	if (slot != nullptr) slot->gate.used = used;
}

void GateRotation::set_closes(int64_t oid, int64_t closes_at) {
	Slot *slot = find(oid);
	if (slot == nullptr || !slot->gate.open || closes_at >= slot->gate.closes_at) return;
	slot->gate.closes_at = closes_at;
	slot->gate.cut = true;
}

bool GateRotation::close(int64_t oid, const String &reason, int64_t now) {
	Slot *slot = find(oid);
	if (slot == nullptr) return false;
	destroyed[oid] = reason;
	slot->gate = Gate();
	slot->refill_at = now + refill_delay();
	return true;
}

Dictionary GateRotation::take_destroyed() {
	Dictionary out = destroyed;
	destroyed = Dictionary();
	return out;
}

Array GateRotation::open_gates() const {
	Array out;
	for (const Slot &slot : slots) if (slot.gate.oid != 0 && slot.gate.open) out.push_back(slot.gate.oid);
	return out;
}

void GateRotation::_bind_methods() {
	ClassDB::bind_static_method("GateRotation", D_METHOD("gates"), &GateRotation::gates);
	ClassDB::bind_static_method("GateRotation", D_METHOD("extra_slots"), &GateRotation::extra_slots);
	ClassDB::bind_static_method("GateRotation", D_METHOD("open_ms_measured"), &GateRotation::open_ms_measured);
	ClassDB::bind_method(D_METHOD("setup", "slot_boxes", "destinations", "seed", "now", "uses"), &GateRotation::setup);
	ClassDB::bind_method(D_METHOD("tick", "now"), &GateRotation::tick);
	ClassDB::bind_method(D_METHOD("set_slot_gates", "per_slot"), &GateRotation::set_slot_gates);
	ClassDB::bind_method(D_METHOD("set_slot_elite_share", "per_slot"), &GateRotation::set_slot_elite_share);
	ClassDB::bind_method(D_METHOD("set_normal_cap", "cap"), &GateRotation::set_normal_cap);
	ClassDB::bind_method(D_METHOD("objects", "now"), &GateRotation::objects);
	ClassDB::bind_method(D_METHOD("targets", "now"), &GateRotation::targets);
	ClassDB::bind_method(D_METHOD("gate", "oid", "now"), &GateRotation::gate);
	ClassDB::bind_method(D_METHOD("open", "oid", "now", "closes_at"), &GateRotation::open);
	ClassDB::bind_method(D_METHOD("set_used", "oid", "used"), &GateRotation::set_used);
	ClassDB::bind_method(D_METHOD("set_closes", "oid", "closes_at"), &GateRotation::set_closes);
	ClassDB::bind_method(D_METHOD("close", "oid", "reason", "now"), &GateRotation::close);
	ClassDB::bind_method(D_METHOD("take_destroyed"), &GateRotation::take_destroyed);
	ClassDB::bind_method(D_METHOD("open_gates"), &GateRotation::open_gates);
	ClassDB::bind_method(D_METHOD("open_ms"), &GateRotation::open_ms);
	ClassDB::bind_method(D_METHOD("slot_count"), &GateRotation::slot_count);
	ClassDB::bind_method(D_METHOD("clock_speed"), &GateRotation::clock_speed);
}
