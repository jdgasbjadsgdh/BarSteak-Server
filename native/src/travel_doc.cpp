#include "travel_doc.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;
using namespace script_values;

namespace travel_doc {

constexpr int64_t SPAWN_ID = 1999999;

} // namespace travel_doc

using namespace travel_doc;

Variant TravelDoc::world_props(const String &destination, int64_t seed, const Dictionary &data, int64_t invultime) {
	const Variant own = data.get("props", Dictionary());
	const Variant decoration = data.get("decoration", Dictionary());
	if (own.get_type() != Variant::DICTIONARY || decoration.get_type() != Variant::DICTIONARY) return Variant();
	// MEASURED WorldProperties::IsInitialized (Mac 0x10017f550):
	// zoneid/gameid/zone/floor/gdv/seed are required, even for custom rooms.
	Dictionary props;
	props["zoneid"] = (int64_t)1;
	props["gameid"] = (int64_t)1;
	props["zone"] = destination;
	props["floor"] = (int64_t)0;
	props["gdv"] = (int64_t)0;
	props["seed"] = seed;
	props["safe"] = destination == String("eschaton") || destination == String("home");
	props.merge(own, true);
	if (Dictionary(decoration).has("name")) props["decoration"] = decoration;
	else props.erase("decoration");
	props["invultime"] = invultime;
	return props;
}

Variant TravelDoc::create_world(int64_t id, Dictionary record, Dictionary objects, const Vector2 &spawn, Dictionary props, bool quick) {
	const Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); ++i)
		if (!num_ok(keys[i])) return Variant();
	Dictionary row;
	row["xmp"] = UtilityFunctions::roundi((double)spawn.x * 512.0);
	row["ymp"] = UtilityFunctions::roundi((double)spawn.y * 512.0);
	row["wmp"] = (int64_t)0;
	row["hmp"] = (int64_t)0;
	row["draw"] = false;
	row["spawn"] = true;
	row["invulnerable"] = true;
	row["removetype"] = (int64_t)0;
	objects[SPAWN_ID] = row;
	record["spawn"] = row.duplicate(true);
	Array rows;
	const Array now = objects.keys();
	for (int64_t i = 0; i < now.size(); ++i) {
		Dictionary entry;
		entry["objid"] = as_int(now[i]);
		entry["props"] = objects[now[i]];
		rows.append(entry);
	}
	// a quick arrival: no arrival window (quick_on, in a mission)
	if (quick) props["invultime"] = (int64_t)0;
	Dictionary spawnobj;
	spawnobj["worldid"] = (int64_t)1;
	spawnobj["objid"] = SPAWN_ID;
	Dictionary serverworld;
	serverworld["ownerid"] = (int64_t)1;
	serverworld["obj"] = rows;
	Dictionary state;
	state["serverworld"] = serverworld;
	state["clientworld"] = Array();
	Dictionary doc;
	doc["worldid"] = id;
	doc["worldprops"] = props;
	doc["spawnobj"] = spawnobj;
	doc["worldstate"] = state;
	return doc;
}

void TravelDoc::_bind_methods() {
	ClassDB::bind_static_method("TravelDoc", D_METHOD("world_props", "destination", "seed", "data", "invultime"), &TravelDoc::world_props);
	ClassDB::bind_static_method("TravelDoc", D_METHOD("create_world", "id", "record", "objects", "spawn", "props", "quick"), &TravelDoc::create_world);
}
