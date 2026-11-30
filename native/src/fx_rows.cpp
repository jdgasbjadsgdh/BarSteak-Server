#include "fx_rows.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2i.hpp>

using namespace godot;
using namespace script_values;

namespace fx_rows {

int64_t mp(double px) { return UtilityFunctions::roundi(px * 512.0); }
Dictionary pair(const char *k, const Variant &v) {
	Dictionary d;
	d[k] = v;
	return d;
}
bool field(const Dictionary &d, const char *key, Variant &out) {
	if (!d.has(key)) return false;
	out = d[key];
	return true;
}

} // namespace fx_rows

using namespace fx_rows;

Dictionary FxRows::firework(const Rect2 &rect, int64_t n, int64_t xvel, int64_t yvel, int64_t base) {
	if (rect.size == Vector2()) return Dictionary();
	// (the script's doubles, then its Vector2's floats)
	const Vector2 at((double)rect.position.x + (double)rect.size.x * 0.5 - 4.0, (double)rect.position.y + 20.0);
	Dictionary vel;
	vel["xvel"] = xvel;
	vel["yvel"] = yvel;
	vel["yaccel"] = (int64_t)55;
	Dictionary props;
	props["xmp"] = mp(at.x);
	props["ymp"] = mp(at.y);
	props["wmp"] = (int64_t)(8 * 512);
	props["hmp"] = (int64_t)(8 * 512);
	props["lifetime"] = (int64_t)1000;
	props["vid"] = String("lobby.firework");
	props["z"] = (int64_t)-29998;
	props["move"] = pair("vel", vel);
	Dictionary create;
	create["objid"] = base + n;
	create["props"] = props;
	Dictionary update;
	update["worldid"] = (int64_t)1;
	update["generalupdates"] = Array::make(pair("create", create));
	return pair("worldupdate", update);
}

Variant FxRows::dispenser_creates(const Vector2 &feet, const Rect2 &box, int64_t art, const Dictionary &look, const Dictionary &description) {
	Variant vid, state, duration;
	if (!field(look, "vid", vid) || !str_ok(vid) || !field(look, "state", state) || !num_ok(state) || !field(look, "duration", duration) ||
			!num_ok(duration))
		return Variant();
	Dictionary anim;
	anim["animid"] = as_int(state);
	anim["time"] = as_int(duration);
	anim["pos"] = (int64_t)0;
	anim["loop"] = true;
	Dictionary art_props;
	art_props["xmp"] = mp(feet.x);
	art_props["ymp"] = mp(feet.y);
	art_props["wmp"] = (int64_t)0;
	art_props["hmp"] = (int64_t)0;
	art_props["vid"] = String(vid);
	art_props["boundsworld"] = false;
	art_props["decorate"] = false;
	art_props["animprops"] = anim;
	Dictionary box_props;
	box_props["xmp"] = mp(box.position.x);
	box_props["ymp"] = mp(box.position.y);
	box_props["wmp"] = mp(box.size.x);
	box_props["hmp"] = mp(box.size.y);
	box_props["draw"] = false;
	box_props["interact"] = (int64_t)1;
	box_props["interactdescription"] = description.duplicate();
	box_props["boundsworld"] = false;
	Dictionary art_create, box_create;
	art_create["objid"] = art;
	art_create["props"] = art_props;
	box_create["objid"] = art + 1;
	box_create["props"] = box_props;
	return Array::make(pair("create", art_create), pair("create", box_create));
}

Variant FxRows::host_sounds(const Array &queued, const Dictionary &sent, int64_t now, const Dictionary &objects) {
	Dictionary seen;
	Array on_objects, placed;
	for (int64_t i = 0; i < queued.size(); ++i) {
		if (queued[i].get_type() != Variant::ARRAY) return Variant();
		const Array row = queued[i];
		if (row.size() < 2 || !str_ok(row[1])) return Variant();
		const String sound = row[1];
		if (seen.has(sound)) continue;
		const Variant last = sent.get(sound, (int64_t)-100000);
		if (!num_ok(last)) return Variant();
		// the same sound again within 100 ms: once
		if (now - as_int(last) < 100) continue;
		seen[sound] = true;
		if (!num_ok(row[0])) return Variant();
		const int64_t oid = as_int(row[0]);
		if (oid > 0 && objects.has(oid)) {
			Dictionary entry;
			entry["objid"] = oid;
			entry["playsound"] = pair("soundname", sound);
			on_objects.append(entry);
			continue;
		}
		if (row.size() < 4 || !bool_ok(row[3])) return Variant();
		if (row[3].booleanize()) {
			if (row[2].get_type() != Variant::VECTOR2 && row[2].get_type() != Variant::VECTOR2I) return Variant();
			const Vector2 at = row[2].get_type() == Variant::VECTOR2I ? Vector2(Vector2i(row[2])) : Vector2(row[2]);
			Dictionary sound_at;
			sound_at["soundname"] = sound;
			sound_at["wx"] = UtilityFunctions::roundi((double)at.x * 2.0);
			sound_at["wy"] = UtilityFunctions::roundi((double)at.y * 2.0);
			placed.append(pair("playsound", sound_at));
		} else {
			placed.append(pair("playsound", pair("soundname", sound)));
		}
	}
	if (on_objects.is_empty() && placed.is_empty()) return Array::make(Dictionary(), seen.keys());
	Dictionary update;
	update["worldid"] = (int64_t)1;
	if (!on_objects.is_empty()) update["objectupdates"] = on_objects;
	if (!placed.is_empty()) update["generalupdates"] = placed;
	return Array::make(update, seen.keys());
}

void FxRows::_bind_methods() {
	ClassDB::bind_static_method("FxRows", D_METHOD("firework", "rect", "n", "xvel", "yvel", "base"), &FxRows::firework);
	ClassDB::bind_static_method("FxRows", D_METHOD("dispenser_creates", "feet", "box", "art", "look", "description"), &FxRows::dispenser_creates);
	ClassDB::bind_static_method("FxRows", D_METHOD("host_sounds", "queued", "sent", "now", "objects"), &FxRows::host_sounds);
}
