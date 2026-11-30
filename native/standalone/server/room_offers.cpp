#include "room_offers.hpp"

#include "run_chests.hpp"

#include <extra_shells.h>
#include <fx_rows.h>

#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>
#include <cstdlib>
#include <cstring>

using namespace godot;

namespace standalone {

namespace {

// retail_game.gd DISPENSER_BASE
constexpr int64_t DISPENSER_BASE = 6300000;
// retail_game.gd LODGE_LOOK_MS
constexpr int64_t LODGE_LOOK_MS = 500;

Dictionary object(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary out;
	for (const auto &f : fields) out[f.first] = f.second;
	return out;
}

int64_t roundi(double v) { return int64_t(std::llround(v)); }

Dictionary dispenser_info() {
	return ExtraShells::dispenser(ExtraShells::toaster_type());
}

} // namespace

int64_t ToasterDispensers::made = 0;

Vector2 ToasterDispensers::spot(const Dictionary &store, const Vector2 &near, const Array &targets) {
	const Rect2 box = dispenser_info().get("spawner_box", Rect2());
	for (const float dx : { 0.0f, 96.0f, -96.0f, 192.0f, -192.0f, 288.0f, -288.0f, 384.0f, -384.0f }) {
		const Vector2 probe = near + Vector2(dx, 0.0f);
		const Vector2 feet = RunChests::find_floor(store, probe);
		if (!feet.is_finite() || std::fabs(feet.x - probe.x) > 48.0f) continue;
		const Rect2 mine(box.position + feet, box.size);
		bool clear = true;
		for (int64_t i = 0; i < targets.size() && clear; ++i)
			if (targets[i].get_type() == Variant::RECT2 && Rect2(targets[i]).intersects(mine)) clear = false;
		if (clear) return feet;
	}
	return Vector2(INFINITY, INFINITY);
}

int64_t ToasterDispensers::spawn(const Vector2 &feet) {
	Entry entry;
	entry.n = ++made;
	entry.feet = feet;
	entries.push_back(entry);
	UtilityFunctions::print("RETAIL_TOASTER_DISPENSER spawned #", entry.n, " at ", Vector2i(feet.round()), " objids ", DISPENSER_BASE + 2 * entry.n, "/",
			DISPENSER_BASE + 2 * entry.n + 1);
	return entry.n;
}

Dictionary ToasterDispensers::offer(const std::vector<OfferClient> &here) {
	Dictionary targets;
	if (entries.empty()) return targets;
	const Dictionary info = dispenser_info();
	for (Entry &entry : entries) {
		Rect2 box = info.get("spawner_box", Rect2());
		box.position += entry.feet;
		const int64_t art = DISPENSER_BASE + 2 * entry.n;
		Dictionary holders;
		for (const OfferClient &client : here) {
			if (!entry.sent.has(client.id)) {
				// only a client already playing in this room (as _offer_chest)
				if (!client.playing) continue;
				entry.sent[client.id] = client.arrival;
				// its art: the add-on's spawner where report 136 has it, else a stock clip
				const Dictionary look = ExtraShells::dispenser_art(client.module_info, in_home);
				const Variant creates = FxRows::dispenser_creates(entry.feet, box, art, look, info.get("interactdescription", Dictionary()));
				Array updates;
				if (creates.get_type() == Variant::ARRAY) {
					updates = creates;
				} else {
					updates.append(object({ { "create", object({ { "objid", art }, { "props", object({ { "xmp", roundi(double(entry.feet.x) * 512.0) },
																					 { "ymp", roundi(double(entry.feet.y) * 512.0) }, { "wmp", int64_t(0) }, { "hmp", int64_t(0) },
																					 { "vid", look.get("vid", "") }, { "boundsworld", false }, { "decorate", false },
																					 { "animprops", object({ { "animid", look.get("state", 0) }, { "time", look.get("duration", 0) },
																											  { "pos", int64_t(0) }, { "loop", true } }) } }) } }) } }));
					updates.append(object({ { "create", object({ { "objid", art + 1 }, { "props", object({ { "xmp", roundi(double(box.position.x) * 512.0) },
																						 { "ymp", roundi(double(box.position.y) * 512.0) },
																						 { "wmp", roundi(double(box.size.x) * 512.0) },
																						 { "hmp", roundi(double(box.size.y) * 512.0) }, { "draw", false },
																						 { "interact", int64_t(1) },
																						 { "interactdescription", Dictionary(info.get("interactdescription", Dictionary())).duplicate() },
																						 { "boundsworld", false } }) } }) } }));
				}
				sends.append(Array::make(client.id, object({ { "worldupdate", object({ { "worldid", int64_t(1) }, { "generalupdates", updates } }) } })));
				UtilityFunctions::print("RETAIL_TOASTER_DISPENSER sent #", entry.n, " to ", client.id, " ", look.get("vid", ""));
			}
			if (int64_t(entry.sent[client.id]) == client.arrival && !entry.used.has(client.id)) holders[client.id] = true;
		}
		if (!holders.is_empty()) targets[art + 1] = object({ { "box", box }, { "toaster_dispenser", entry.n }, { "only", holders } });
	}
	return targets;
}

Array ToasterDispensers::use(const HubClient &client, int64_t arrival, int64_t n, int64_t charid) {
	Array out;
	Entry *found = nullptr;
	for (Entry &entry : entries)
		if (entry.n == n) found = &entry;
	if (!found || found->used.has(client.id)) return out;
	bool ok = false;
	out = HubShops::become_toaster(client, charid, &ok);
	if (!ok) return out;
	found->used[client.id] = true;
	const int64_t art = DISPENSER_BASE + 2 * n;
	Array updates;
	updates.append(object({ { "destroy", object({ { "ownerid", int64_t(1) }, { "objid", art }, { "reason", int64_t(1) } }) } }));
	updates.append(object({ { "destroy", object({ { "ownerid", int64_t(1) }, { "objid", art + 1 }, { "reason", int64_t(1) } }) } }));
	out.append(Array::make("delta", client.id, object({ { "worldupdate", object({ { "worldid", int64_t(1) }, { "generalupdates", updates } }) } })));
	return out;
}

Array ToasterDispensers::take_sends() {
	Array out = sends;
	sends = Array();
	return out;
}

bool EschatonLodge::enabled() {
	const char *v = std::getenv("BARSTEAK_ESCHATON_WINGS");
	return v != nullptr && std::strcmp(v, "1") == 0;
}

Array EschatonLodge::offer(const std::vector<OfferClient> &here, int64_t now_ms) {
	Array out;
	if (!enabled() || now_ms < next_ms) return out;
	next_ms = now_ms + LODGE_LOOK_MS;
	const Dictionary lodge = HubShops::lodge();
	const String clip = lodge.get("clip", "eschatonlodge");
	const Array envelope = lodge.get("envelope", Array());
	if (envelope.size() < 2) return out;
	const Vector2 feet = lodge.get("feet", Vector2());
	const Rect2 body(feet + Vector2(envelope[0]), Vector2(envelope[1]));
	for (const OfferClient &client : here) {
		if (!client.playing) continue;
		if (sent.has(client.id) && int64_t(sent[client.id]) == client.arrival) continue;
		if (!ExtraShells::has_addon_clip(client.module_info, clip)) continue;
		sent[client.id] = client.arrival;
		Array updates;
		updates.append(object({ { "create", object({ { "objid", lodge.get("id", int64_t(6890000)) },
													  { "props", object({ { "xmp", roundi(double(body.position.x) * 512.0) }, { "ymp", roundi(double(body.position.y) * 512.0) },
																		 { "wmp", roundi(double(body.size.x) * 512.0) }, { "hmp", roundi(double(body.size.y) * 512.0) },
																		 { "vid", clip }, { "z", int64_t(0) }, { "terraintype", int64_t(0) }, { "blocktype", int64_t(0) },
																		 { "boundsworld", false }, { "decorate", false },
																		 { "animprops", object({ { "animid", int64_t(0) }, { "time", lodge.get("ms", int64_t(1914)) },
																								  { "pos", int64_t(0) }, { "loop", true } }) } }) } }) } }));
		out.append(Array::make(client.id, object({ { "worldupdate", object({ { "worldid", int64_t(1) }, { "generalupdates", updates } }) } })));
		UtilityFunctions::print("RETAIL_LODGE sent to ", client.id);
	}
	return out;
}

} // namespace standalone
