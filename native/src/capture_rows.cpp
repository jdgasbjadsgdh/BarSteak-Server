#include "capture_rows.h"

#include "script_values.h"

#include <godot_cpp/variant/packed_string_array.hpp>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2i.hpp>

#include <cmath>

using namespace godot;
using namespace script_values;

namespace capture_rows {

// The script's attribute-style assignments (`props.interactreaction = ...`,
// `target.destination = ...`) add a new key as a StringName (MEASURED with
// var_to_str, Godot 4.7.1: `d.k = v` on a Dictionary without "k" keys it
// &"k"); an existing key keeps its type. The rows and targets do the same.
#define SN_KEY(name, text) \
	const StringName &name() { \
		static const StringName key(text); \
		return key; \
	}
SN_KEY(sn_interactreaction, "interactreaction")
SN_KEY(sn_native_ui, "native_ui")
SN_KEY(sn_switch_shell_slot, "switch_shell_slot")
SN_KEY(sn_create_shell, "create_shell")
SN_KEY(sn_toaster_station, "toaster_station")
SN_KEY(sn_destination, "destination")
#undef SN_KEY

// GDScript's conversions as the script references use them. MEASURED
// (Godot 4.7.1, this module): Rect2(x) takes Rect2 and Rect2i; Vector2(x)
// Vector2 and Vector2i; Dictionary(x) only a Dictionary; Array(x) an Array or
// a PackedStringArray; String/int/bool as script_values.h.
bool rect_ok(const Variant &v) { return v.get_type() == Variant::RECT2 || v.get_type() == Variant::RECT2I; }
Rect2 as_rect(const Variant &v) { return v.get_type() == Variant::RECT2I ? Rect2(Rect2i(v)) : Rect2(v); }
bool vec_ok(const Variant &v) { return v.get_type() == Variant::VECTOR2 || v.get_type() == Variant::VECTOR2I; }
Vector2 as_vec(const Variant &v) { return v.get_type() == Variant::VECTOR2I ? Vector2(Vector2i(v)) : Vector2(v); }
bool dict_ok(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool array_ok(const Variant &v) { return v.get_type() == Variant::ARRAY || v.get_type() == Variant::PACKED_STRING_ARRAY; }
Array as_array(const Variant &v) {
	if (v.get_type() == Variant::ARRAY) return v;
	Array out;
	const PackedStringArray texts = v;
	for (int64_t i = 0; i < texts.size(); ++i) out.append(texts[i]);
	return out;
}

// d[key] read as the script reads it: a missing key is an error
bool get(const Dictionary &d, const char *key, Variant &out) {
	const String k = key;
	if (!d.has(k)) return false;
	out = d[k];
	return true;
}
bool get_int(const Dictionary &d, const char *key, int64_t &out) {
	Variant v;
	if (!get(d, key, v) || !num_ok(v)) return false;
	out = as_int(v);
	return true;
}
bool get_float(const Dictionary &d, const char *key, double &out) {
	Variant v;
	if (!get(d, key, v) || !num_ok(v)) return false;
	out = as_float(v);
	return true;
}
bool get_bool(const Dictionary &d, const char *key, bool &out) {
	Variant v;
	if (!get(d, key, v) || !bool_ok(v)) return false;
	out = v.booleanize();
	return true;
}
bool get_str(const Dictionary &d, const char *key, String &out) {
	Variant v;
	if (!get(d, key, v) || !str_ok(v)) return false;
	out = v;
	return true;
}
bool get_dict(const Dictionary &d, const char *key, Dictionary &out) {
	Variant v;
	if (!get(d, key, v) || !dict_ok(v)) return false;
	out = v;
	return true;
}
bool get_rect(const Dictionary &d, const char *key, Rect2 &out) {
	Variant v;
	if (!get(d, key, v) || !rect_ok(v)) return false;
	out = as_rect(v);
	return true;
}
bool get_vec(const Dictionary &d, const char *key, Vector2 &out) {
	Variant v;
	if (!get(d, key, v) || !vec_ok(v)) return false;
	out = as_vec(v);
	return true;
}
bool get_array(const Dictionary &d, const char *key, Array &out) {
	Variant v;
	if (!get(d, key, v) || !array_ok(v)) return false;
	out = as_array(v);
	return true;
}

int64_t mp(double px) { return UtilityFunctions::roundi(px * 512.0); }

Dictionary pair(const char *k, const Variant &v) {
	Dictionary d;
	d[k] = v;
	return d;
}

} // namespace capture_rows

using namespace capture_rows;

double CaptureRows::wrapf(double value, double min, double max) {
	const double range = max - min;
	if (Math::is_zero_approx(range)) return min;
	const double result = value - (range * std::floor((value - min) / range));
	if (Math::is_equal_approx(result, max)) return min;
	return result;
}

Variant CaptureRows::interact_row(const Dictionary &entry, const Dictionary &ctx) {
	int64_t id = 0;
	if (!get_int(entry, "id", id)) return Variant();
	const int64_t oid = INTERACT_BASE + id;
	Rect2 box;
	Vector2 at;
	if (!get_rect(entry, "hover", box) || !get_vec(entry, "at", at)) return Variant();
	box.position += at;
	String prompt;
	if (!get_str(entry, "prompt", prompt)) return Variant();
	Dictionary props;
	props["xmp"] = mp(box.position.x);
	props["ymp"] = mp(box.position.y);
	props["wmp"] = mp(box.size.x);
	props["hmp"] = mp(box.size.y);
	props["draw"] = false;
	props["interact"] = (int64_t)1;
	Dictionary prompt_description;
	prompt_description["type"] = (int64_t)12;
	prompt_description["gatename"] = prompt;
	props["interactdescription"] = prompt_description;
	props["boundsworld"] = false;
	Dictionary target;
	target["box"] = box;
	target["node"] = Variant();
	Dictionary description;
	if (!get_dict(entry, "description", description)) return Variant();
	if (!description.is_empty()) props["interactdescription"] = description.duplicate(true);
	if (entry.has("chest")) {
		int64_t index = 0;
		if (!get_int(entry, "chest", index)) return Variant();
		props["interactdescription"] = pair("type", (int64_t)10);
		props[sn_interactreaction()] = pair("openstash", index);
		props["interact"] = (int64_t)3;
		target[sn_native_ui()] = true;
	}
	if (entry.has("bay")) {
		props["interactdescription"] = pair("type", (int64_t)11);
		bool reaction = false;
		int64_t slot = 0;
		if (!get_bool(ctx, "bay_reaction", reaction) || !get_int(entry, "bay", slot)) return Variant();
		if (reaction) props[sn_interactreaction()] = pair("switchcharslot", slot);
		target[sn_switch_shell_slot()] = slot;
	}
	if (entry.has("station")) {
		int64_t chartype = 0;
		if (!get_int(entry, "station", chartype)) return Variant();
		Dictionary station;
		station["type"] = (int64_t)2;
		station["chartype"] = chartype;
		station["requiredplayertype"] = (int64_t)2;
		props["interactdescription"] = station;
		target[sn_create_shell()] = chartype;
	}
	Variant screen;
	if (entry.has("toaster")) {
		target[sn_toaster_station()] = true;
		if (entry.has("screen")) {
			Dictionary s;
			Rect2 body;
			bool playing = false;
			String clip;
			int64_t time = 0;
			if (!get_dict(entry, "screen", s) || !get_rect(s, "body", body) || !get_bool(s, "playing", playing) || !get_str(s, "clip", clip) ||
					!get_int(s, "time", time))
				return Variant();
			Dictionary row;
			row["xmp"] = mp(body.position.x);
			row["ymp"] = mp(body.position.y);
			row["wmp"] = mp(body.size.x);
			row["hmp"] = mp(body.size.y);
			row["terraintype"] = (int64_t)0;
			row["blocktype"] = (int64_t)0;
			row["vid"] = clip;
			row["boundsworld"] = false;
			row["decorate"] = false;
			row["z"] = (int64_t)-2;
			Dictionary anim;
			anim["animid"] = (int64_t)(playing ? 1 : 0);
			anim["time"] = time;
			anim["pos"] = (int64_t)0;
			anim["loop"] = !playing;
			row["animprops"] = anim;
			screen = row;
		}
	}
	if (entry.has("pillar")) {
		int64_t zone = 0;
		String vid;
		if (!get_int(entry, "pillar", zone)) return Variant();
		props[sn_interactreaction()] = pair("keyuse", zone);
		if (!get_str(entry, "pillar_vid", vid)) return Variant();
		props["vid"] = vid;
	}
	if (entry.has("reaction")) {
		Dictionary reaction;
		if (!get_dict(entry, "reaction", reaction)) return Variant();
		props[sn_interactreaction()] = reaction;
	}
	if (entry.has("portal")) {
		Dictionary p;
		String map, name, vid;
		bool elite = false;
		if (!get_dict(entry, "portal", p) || !get_str(p, "map", map)) return Variant();
		target[sn_destination()] = map;
		if (!get_str(p, "name", name) || !get_bool(p, "elite", elite)) return Variant();
		Dictionary gate;
		gate["type"] = (int64_t)3;
		gate["gatename"] = name;
		// mk is the tooltip's Difficulty (1 Low .. 5 Extreme). Main's snap58
		// gives the Star Cathedral's portals Extreme (USER-STATED 2026-11-21,
		// MEASURED live: lobby.scportal mk 5): ctx.sc_portal_mk for the names
		// in ctx.sc_portal_names, when the glue passes them
		int64_t mk = elite ? 2 : 1;
		if (ctx.has("sc_portal_names") && ctx.has("sc_portal_mk") && num_ok(ctx["sc_portal_mk"])) {
			const Variant names = ctx["sc_portal_names"];
			if ((names.get_type() == Variant::ARRAY && Array(names).has(name)) || (names.get_type() == Variant::DICTIONARY && Dictionary(names).has(name)) ||
					(names.get_type() == Variant::PACKED_STRING_ARRAY && PackedStringArray(names).has(name)))
				mk = as_int(ctx["sc_portal_mk"]);
		}
		gate["mk"] = mk;
		props["interactdescription"] = gate;
		if (!get_str(p, "vid", vid)) return Variant();
		if (!vid.is_empty()) props["vid"] = vid;
		bool keys = false, eschaton = false;
		if (!get_bool(ctx, "portal_keys", keys)) return Variant();
		if (keys && !get_bool(ctx, "eschaton", eschaton)) return Variant();
		if (keys && eschaton) {
			Dictionary portals;
			String mission;
			if (!get_dict(ctx, "portals", portals) || !get_str(p, "mission", mission)) return Variant();
			const Variant open_v = portals.get(mission, Dictionary());
			if (!dict_ok(open_v)) return Variant();
			const Dictionary open = open_v;
			if (!open.is_empty()) {
				int64_t now = 0, closes_at = 0;
				if (!get_int(ctx, "now", now) || !get_int(open, "closes_at", closes_at)) return Variant();
				if (now < closes_at) {
					int64_t entered = 0, capacity = 0;
					if (!get_int(open, "entered", entered) || !get_int(p, "capacity", capacity)) return Variant();
					gate["numused"] = entered;
					gate["totaluses"] = capacity;
				}
			}
			int64_t zone = 0;
			if (!get_int(p, "zone", zone)) return Variant();
			if (zone >= 0) {
				String mission_again;
				if (!get_str(p, "mission", mission_again)) return Variant();
				if (!portals.has(mission_again)) props[sn_interactreaction()] = pair("keyuse", zone);
			}
		}
	}
	String name;
	if (!get_str(entry, "name", name)) return Variant();
	if (name == String("HomePod")) target[sn_destination()] = String("home");
	bool exit = name == String("EschatonTunnel") || name.ends_with("ExitPortal");
	if (!exit) {
		Array exits;
		if (!get_array(ctx, "exit_portals", exits)) return Variant();
		exit = exits.has(name);
	}
	if (exit) target[sn_destination()] = String("eschaton");
	Array walk_ins;
	if (!get_array(ctx, "walk_ins", walk_ins)) return Variant();
	const bool walk_in = walk_ins.has(name);
	if (walk_in) {
		props["interact"] = (int64_t)0;
		props.erase("interactdescription");
	}
	return Array::make(oid, props, target, walk_in, screen);
}

Array CaptureRows::sprite_orientation(const Vector2 &x_axis, const Vector2 &y_axis, double facing, bool turns, bool old_form) {
	// Transform2D's own steps in real_t (float), written out: the
	// Transform2D header needs the engine (no-Godot build). basis * the
	// mirror (Transform2D::operator*=: tdotx / tdoty of its columns), then
	// determinant, get_rotation (atan2 of the x column) and get_scale
	// (|x|, sign(det) * |y|).
	float c0x = x_axis.x, c0y = x_axis.y, c1x = y_axis.x, c1y = y_axis.y;
	if (facing < 0) {
		const float x0 = c0x * -1.0f + c1x * 0.0f, x1 = c0y * -1.0f + c1y * 0.0f;
		const float y0 = c0x * 0.0f + c1x * 1.0f, y1 = c0y * 0.0f + c1y * 1.0f;
		c0x = x0;
		c0y = x1;
		c1x = y0;
		c1y = y1;
	}
	const float det = c0x * c1y - c0y * c1x;
	const bool mirrored = det < 0.0f;
	const float rotation = std::atan2(c0y, c0x);
	const double angle = wrapf(UtilityFunctions::rad_to_deg(rotation), -180.0, 180.0);
	const float det_sign = det == 0.0f ? 0.0f : (det < 0.0f ? -1.0f : 1.0f);
	const Vector2 scale(std::fabs(std::sqrt(c0x * c0x + c0y * c0y)), std::fabs(det_sign * std::sqrt(c1x * c1x + c1y * c1y)));
	Dictionary out;
	const bool turning = turns && !old_form;
	bool rotates_now = false;
	if (!turning && std::fabs(angle) < 0.5) {
		out["facing"] = (int64_t)0;
		out["shapetype"] = (int64_t)(mirrored ? 3 : 0);
	} else if (!turning && std::fabs(std::fabs(angle) - 180.0) < 0.5) {
		out["facing"] = (int64_t)180;
		out["shapetype"] = (int64_t)(mirrored ? 0 : 3);
	} else {
		rotates_now = !turns; // the meta is new (the script sets it again on an old form)
		out["facing"] = UtilityFunctions::roundi(angle);
		out["rotate"] = true;
		out["shapetype"] = (int64_t)(mirrored ? 3 : 0);
	}
	if (!(UtilityFunctions::is_equal_approx(scale.x, 1.0) && UtilityFunctions::is_equal_approx(scale.y, 1.0))) {
		const int64_t sx = CLAMP(UtilityFunctions::roundi((double)scale.x * 256.0), (int64_t)1, (int64_t)4095);
		const int64_t sy = CLAMP(UtilityFunctions::roundi((double)scale.y * 256.0), (int64_t)1, (int64_t)4095);
		const int64_t tagged = ((int64_t)0xB5 << 24) | (sx << 12) | sy;
		out["armorpierce"] = tagged - ((int64_t)1 << 32); // the protobuf field is int32
	}
	return Array::make(out, rotates_now);
}

Variant CaptureRows::sprite_row(const Dictionary &entry, const Dictionary &ctx, Dictionary record, Dictionary out) {
	// read and check everything first: a deferral changes nothing
	int64_t id = 0;
	if (!get_int(entry, "id", id)) return Variant();
	const int64_t oid = ART_BASE + id;
	String vid, set_name;
	if (!get_str(entry, "anim", vid) || !get_str(entry, "set", set_name)) return Variant();
	if (set_name != String("base") && !vid.contains(".")) vid = set_name + String(".") + vid;
	int64_t duration = 0, position = 0, state_index = 0, z = 0;
	if (!get_int(entry, "duration", duration) || !get_int(entry, "position", position)) return Variant();
	duration = std::max<int64_t>(1, duration);
	position = std::max<int64_t>(0, position);
	Vector2 at;
	bool loop = false, playing = false;
	if (!get_vec(entry, "at", at) || !get_int(entry, "z", z) || !get_int(entry, "state", state_index) || !get_bool(entry, "loop", loop)) return Variant();
	if (loop && !get_bool(entry, "playing", playing)) return Variant();
	Dictionary row;
	row["xmp"] = mp(at.x);
	row["ymp"] = mp(at.y);
	row["wmp"] = (int64_t)0;
	row["hmp"] = (int64_t)0;
	row["vid"] = vid;
	row["boundsworld"] = false;
	row["decorate"] = false;
	row["z"] = -z;
	Dictionary anim;
	anim["animid"] = state_index;
	anim["time"] = duration;
	anim["pos"] = loop ? position % duration : std::min<int64_t>(position, duration - 1);
	anim["loop"] = loop && playing;
	row["animprops"] = anim;
	Vector2 x_axis, y_axis;
	double facing = 0.0;
	bool turns = false, old_form = false;
	if (!get_vec(entry, "x_axis", x_axis) || !get_vec(entry, "y_axis", y_axis) || !get_float(entry, "facing", facing) || !get_bool(entry, "turns", turns))
		return Variant();
	if (turns && !get_bool(ctx, "old_form", old_form)) return Variant();
	const Array oriented = sprite_orientation(x_axis, y_axis, facing, turns, old_form);
	row.merge(Dictionary(oriented[0]));
	const bool rotates_now = bool(oriented[1]);
	bool hat = false;
	if (!get_bool(entry, "hat", hat)) return Variant();
	if (hat) {
		int64_t hat_z = 0;
		if (!get_int(ctx, "hat_z", hat_z)) return Variant();
		row["z"] = hat_z;
	}
	// the hit flash (a receiver above the sprite): its new state, kept only
	// once every value is read
	bool flashing = false, rises = false;
	double level = 0.0;
	int64_t serial = 0;
	Dictionary flashes;
	Array flash_state;
	Variant hurtbox_meta;
	Dictionary hurtbox;
	bool name_hurtbox = false;
	Variant hurtbox_vid;
	if (entry.has("receiver")) {
		Dictionary r;
		if (!get_dict(entry, "receiver", r) || !get_float(r, "level", level)) return Variant();
		const Variant flashes_v = record.get("sprite_flash", Dictionary());
		if (!dict_ok(flashes_v)) return Variant();
		flashes = flashes_v;
		Array pair_state;
		const Variant had = flashes.get(oid, Variant());
		if (!flashes.has(oid)) {
			pair_state.append(0.0);
			pair_state.append((int64_t)0);
		} else {
			if (!array_ok(had)) return Variant();
			// a held Array is the same Array (its slots change in place); a
			// PackedStringArray becomes a new one
			pair_state = had.get_type() == Variant::ARRAY ? Array(had) : as_array(had);
		}
		const Variant hits_v = record.get("hit_receivers", Dictionary());
		if (!dict_ok(hits_v)) return Variant();
		bool credited = false;
		int64_t iid = 0;
		if (!get_int(r, "iid", iid)) return Variant();
		credited = Dictionary(hits_v).has(iid) && level > 0.0;
		if (pair_state.size() < 1 || !num_ok(pair_state[0])) return Variant();
		rises = level > as_float(pair_state[0]) + 0.05 || credited;
		if (pair_state.size() < 2 || !num_ok(pair_state[1])) return Variant();
		serial = as_int(pair_state[1]);
		if (rises) serial = (serial + 1) & 0xffff;
		int64_t link = 0;
		if (!get_int(r, "link", link)) return Variant();
		const int64_t hurtbox_link = link > 0xffff ? 0 : link;
		row["armor"] = (((int64_t)0xF1 << 24) | (hurtbox_link << 8) | (serial & 0xff)) - ((int64_t)1 << 32);
		const Variant hb = out.get(HURTBOX_BASE + link, Dictionary());
		if (!dict_ok(hb)) return Variant();
		hurtbox = hb;
		if (!hurtbox.is_empty() && !hurtbox.has("vid")) {
			name_hurtbox = true;
			if (r.has("vid")) {
				hurtbox_vid = r["vid"];
			} else {
				hurtbox_meta = vid;
				hurtbox_vid = vid;
			}
		}
		flashing = true;
		flash_state = pair_state;
	}
	bool attack = false;
	if (!get_bool(ctx, "attack", attack)) return Variant();
	if (attack) {
		int64_t shot_z = 0;
		if (!get_int(ctx, "shot_z", shot_z)) return Variant();
		row["z"] = shot_z;
	}
	Array variants;
	if (!get_array(entry, "variants", variants)) return Variant();
	if (!variants.is_empty()) row["drawmods"] = pair("imagemap", variants.duplicate());
	// every value read: the changes
	if (flashing) {
		flash_state[0] = level;
		if (rises) flash_state[1] = serial;
		flashes[oid] = flash_state;
		record["sprite_flash"] = flashes;
		if (name_hurtbox) hurtbox["vid"] = hurtbox_vid;
	}
	out[oid] = row;
	return Array::make(oid, row, rotates_now, hurtbox_meta);
}

namespace {

Variant whole(const Variant &v) {
	if (v.get_type() == Variant::FLOAT) {
		const double d = v;
		if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 9.0e15) return (int64_t)d;
		return v;
	}
	if (v.get_type() == Variant::DICTIONARY) {
		const Dictionary in = v;
		Dictionary out;
		const Array keys = in.keys();
		for (int64_t i = 0; i < keys.size(); ++i) out[keys[i]] = whole(in[keys[i]]);
		return out;
	}
	if (v.get_type() == Variant::ARRAY) {
		const Array in = v;
		Array out;
		for (int64_t i = 0; i < in.size(); ++i) out.append(whole(in[i]));
		return out;
	}
	return v;
}

bool numbers(const Variant &v, int64_t count, double *into) {
	if (v.get_type() != Variant::ARRAY) return false;
	const Array a = v;
	if (a.size() != count) return false;
	for (int64_t i = 0; i < count; ++i) {
		const Variant::Type t = a[i].get_type();
		if (t != Variant::INT && t != Variant::FLOAT) return false;
		into[i] = double(a[i]);
	}
	return true;
}

Variant vec_of(const Variant &v) {
	double n[2];
	return numbers(v, 2, n) ? Variant(Vector2(n[0], n[1])) : v;
}

Variant rect_of(const Variant &v) {
	double n[4];
	return numbers(v, 4, n) ? Variant(Rect2(n[0], n[1], n[2], n[3])) : v;
}

} // namespace

Variant CaptureRows::decode_entry(const Dictionary &entry) {
	// the JSON form (game/tools/capture_table_export.gd): vectors as [x, y],
	// rects as [x, y, w, h], every number a float. The float fields stay
	// floats; every other whole number becomes an int again.
	static const char *floats[] = { "position", "facing" };
	Dictionary out;
	const Array keys = entry.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const String key = keys[i];
		const Variant value = entry[keys[i]];
		bool is_float = false;
		for (const char *f : floats) is_float = is_float || key == String(f);
		if (key == String("at") || key == String("x_axis") || key == String("y_axis")) {
			out[key] = vec_of(value);
		} else if (key == String("hover")) {
			out[key] = rect_of(value);
		} else if (key == String("variants")) {
			out[key] = value;
		} else if (is_float) {
			out[key] = value;
		} else if (key == String("screen") && dict_ok(value)) {
			Dictionary screen = whole(value);
			if (screen.has("body")) screen["body"] = rect_of(Dictionary(value)["body"]);
			out[key] = screen;
		} else if (key == String("receiver") && dict_ok(value)) {
			const Dictionary in = value;
			Dictionary r;
			const Array rk = in.keys();
			for (int64_t j = 0; j < rk.size(); ++j) r[rk[j]] = String(rk[j]) == String("level") ? in[rk[j]] : whole(in[rk[j]]);
			out[key] = r;
		} else if (key == String("portal") && dict_ok(value)) {
			out[key] = whole(value);
		} else {
			out[key] = whole(value);
		}
	}
	return out;
}

void CaptureRows::_bind_methods() {
	ClassDB::bind_static_method("CaptureRows", D_METHOD("interact_row", "entry", "ctx"), &CaptureRows::interact_row);
	ClassDB::bind_static_method("CaptureRows", D_METHOD("sprite_row", "entry", "ctx", "record", "out"), &CaptureRows::sprite_row);
	ClassDB::bind_static_method("CaptureRows", D_METHOD("sprite_orientation", "x_axis", "y_axis", "facing", "turns", "old_form"),
			&CaptureRows::sprite_orientation);
	ClassDB::bind_static_method("CaptureRows", D_METHOD("decode_entry", "entry"), &CaptureRows::decode_entry);
	ClassDB::bind_static_method("CaptureRows", D_METHOD("wrapf", "value", "min", "max"), &CaptureRows::wrapf);
}
