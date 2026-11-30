#include "fullrun_wire.h"

#include "fullrun_snapshot.h"

#include <algorithm>
#include <map>

using namespace godot;

namespace fullrun {

namespace {

const std::map<std::string, int64_t> &property_numbers() {
	static const std::map<std::string, int64_t> numbers = {
		{ "XMP", 1 }, { "YMP", 4 }, { "WMP", 7 }, { "HMP", 9 }, { "Z", 11 }, { "FACING", 13 }, { "LIFETIME", 14 },
		{ "BLOCKTYPE", 15 }, { "OWNERTYPE", 16 }, { "DAMAGE", 17 }, { "HITBOXDAMAGE", 18 },
		{ "HITPOINTS", 19 }, { "MAXHITPOINTS", 20 }, { "REMOVETYPE", 21 },
		// TRIGGER: a spent trap box (fullrun_trap_triggers.h); it was missing, so
		// a native "trigger" change went out as PROPERTY_INVALID (0)
		{ "PLAYERDATA", 23 }, { "TERRAINTYPE", 24 }, { "INTERACT", 25 }, { "TRIGGER", 27 }, { "DRAW", 28 },
		{ "DECORATE", 29 }, { "INVULNERABLE", 31 }, { "ARMOR", 34 }, { "MOVE", 41 },
		{ "MOVE_TO", 42 }, { "VID", 43 }, { "DRAWMODS", 44 }, { "ROTATE", 45 }, { "POSE", 46 },
		{ "POSETIME", 47 }, { "ANIMPROPS", 49 }, { "SOUNDPREFIX", 51 },
	};
	return numbers;
}

std::string upper(std::string s) {
	for (char &c : s) {
		c = (char)toupper((unsigned char)c);
	}
	return s;
}

std::string remove_all(std::string s, const std::string &what) {
	size_t at = s.find(what);
	while (at != std::string::npos) {
		s.erase(at, what.size());
		at = s.find(what);
	}
	return s;
}

} // namespace

// wire._property
int64_t wire_property(const Variant &name) {
	if (name.get_type() == Variant::INT) {
		return (int64_t)name;
	}
	std::string key = remove_all(upper(py::utf8(py::to_str(name))), "PROPERTY_");
	auto found = property_numbers().find(key);
	return found == property_numbers().end() ? 0 : found->second;
}

// A ModifyProps with no value the client applies without aborting.
// DISASSEMBLED (Mac 1.14.6, ForeignObject::handleModifyProps 0x100030440):
// it switches on the property's type (SharedPropertyList::propertyDescs_):
// an int, bool or string one without its value goes to
// WorldObject::clearProperty, which aborts for anything not listed below
// ("Can not clear property 35"); a MESSAGE one goes to
// WorldObject::setMessageProperty (0x100057d30) with no message, never to
// clearProperty. ANIMPROPS is a message property (type 3, "animProps",
// SharedPropertyList init 0x10005ce79); setMessageProperty(49, NULL) calls
// AnimationProperties::Clear and drops its has-bit (0x100058145). MEASURED
// live (capture 2026-11-06): a player's looped clip ends exactly so, e.g. a
// Duskwing spin (ANIMPROPS {animid 29, time 2178, loop true}) is followed by
// ModifyProps 49 with no value. Dropping that clear left every watcher
// playing the loop. USER-REPORTED 2026-11-14: "sometimes when duskwings spin
// o the multiplayer others see them as spinning forever".
bool client_can_clear(int64_t property) {
	switch (property) {
		case 11: // Z
		case 13: // FACING
		case 14: // LIFETIME
		case 17: // DAMAGE
		case 18: // HITBOXDAMAGE
		case 19: // HITPOINTS
		case 20: // MAXHITPOINTS
		case 26: // IDESCRIPTION
		case 41: // MOVE
		case 42: // MOVE_TO
		case 44: // DRAWMODS
		case 49: // ANIMPROPS (a message: setMessageProperty, above)
		case 50: // MOVETRAIL
		case 51: // SOUNDPREFIX
		case 52: // IREACTION
		case 53: // TREACTION
			return true;
		default:
			return false;
	}
}

// wire._reason
int64_t wire_reason(const Variant &reason) {
	if (reason.get_type() == Variant::INT) {
		return (int64_t)reason;
	}
	static const std::map<std::string, int64_t> reasons = {
		{ "INTERNAL", 1 }, { "HITPOINTS", 2 }, { "SHIELD", 3 }, { "DAMAGES", 4 }, { "BLOCKED", 5 },
		{ "LIFETIME", 6 }, { "CANCEL", 7 },
	};
	std::string key = remove_all(upper(py::utf8(py::to_str(reason))), "DESTROYREASON_");
	auto found = reasons.find(key);
	return found == reasons.end() ? 6 : found->second;
}

Dictionary DeltaBatch::create(int64_t objid, const Dictionary &props, int64_t creatorid, int64_t offset, const Variant &t) {
	Dictionary create;
	create["objid_"] = objid;
	create["props_"] = props.duplicate(false);
	Dictionary update;
	update["offset_"] = offset;
	update["create_"] = create;
	if (creatorid) {
		create["creatorid_"] = creatorid;
	}
	if (t.get_type() != Variant::NIL) {
		update["t_"] = (int64_t)t;
	}
	general.push_back(update);
	return update;
}

void DeltaBatch::destroy(int64_t objid, int64_t ownerid, const Variant &reason, int64_t offset) {
	Dictionary d;
	d["objid_"] = objid;
	d["ownerid_"] = ownerid;
	d["reason_"] = wire_reason(reason);
	Dictionary update;
	update["offset_"] = offset;
	update["destroy_"] = d;
	general.push_back(update);
}

void DeltaBatch::damage(int64_t ownerid, int64_t objid, int64_t value, bool iscrit, bool mitigated, int64_t x, int64_t y,
		const Variant &fx, int64_t offset) {
	Dictionary damage;
	damage["ownerid_"] = ownerid;
	damage["objid_"] = objid;
	damage["val_"] = value;
	if (iscrit) {
		damage["iscrit_"] = true;
	}
	if (mitigated) {
		damage["armormitigated_"] = true;
	}
	if (x || y) {
		damage["x_"] = x;
		damage["y_"] = y;
	}
	if (py::truthy(fx)) {
		damage["damagefxvid_"] = py::to_str(fx);
	}
	Dictionary message;
	message["offset_"] = offset;
	message["damage_"] = damage;
	general.push_back(message);
}

void DeltaBatch::shake(int64_t magnitude, const Variant &duration, int64_t offset) {
	Dictionary payload;
	payload["magnitude_"] = magnitude;
	if (duration.get_type() != Variant::NIL) {
		payload["duration_"] = (int64_t)duration;
	}
	Dictionary update;
	update["offset_"] = offset;
	update["screenshake_"] = payload;
	general.push_back(update);
}

void DeltaBatch::sound(int64_t objid, const String &name, int64_t offset) {
	Dictionary sound;
	sound["soundname_"] = name;
	Dictionary update;
	update["objid_"] = objid;
	update["offset_"] = offset;
	update["playsound_"] = sound;
	objects.push_back(update);
}

void DeltaBatch::world_sound(const String &name, int64_t offset) {
	Dictionary sound;
	sound["soundname_"] = name;
	Dictionary update;
	update["offset_"] = offset;
	update["playsound_"] = sound;
	general.push_back(update);
}

Dictionary DeltaBatch::modify(int64_t objid, const Variant &prop, const Variant &intval, const Variant &boolval,
		const Variant &stringval, const String &message_type, const Variant &message, int64_t offset) {
	Dictionary modify;
	modify["property_"] = wire_property(prop);
	// A clear (no value) the client cannot do aborts it (client_can_clear):
	// never sent. USER-REPORTED 2026-11-13 (relayed): the client died with
	// "F WorldObject.cc:313] Can not clear property 35" when a Home bay's
	// figure lost its armorpierce. Whatever asked for one keeps its old value
	// on the client, as before the clear.
	if (intval.get_type() == Variant::NIL && boolval.get_type() == Variant::NIL && stringval.get_type() == Variant::NIL
			&& message.get_type() == Variant::NIL && message_type.is_empty() && !client_can_clear(modify["property_"])) {
		return Dictionary();
	}
	if (intval.get_type() != Variant::NIL) {
		modify["intval_"] = intval.get_type() == Variant::FLOAT ? (int64_t)(double)intval : (int64_t)intval;
	}
	if (boolval.get_type() != Variant::NIL) {
		modify["boolval_"] = py::truthy(boolval);
	}
	if (stringval.get_type() != Variant::NIL) {
		modify["stringval_"] = py::to_str(stringval);
	}
	if (message.get_type() != Variant::NIL || !message_type.is_empty()) {
		PackedByteArray blob;
		if (message.get_type() == Variant::PACKED_BYTE_ARRAY) {
			blob = message;
		} else {
			std::string error;
			blob = layouts->encode(py::utf8(message_type), message, &error);
		}
		Dictionary raw;
		raw["raw"] = py::b64encode(blob.ptr(), (size_t)blob.size());
		modify["messageval_"] = raw;
	}
	Dictionary update;
	update["objid_"] = objid;
	update["offset_"] = offset;
	update["modifyprops_"] = modify;
	objects.push_back(update);
	return modify;
}

Dictionary DeltaBatch::animprops(int64_t objid, int64_t animid, int64_t time_ms, bool loop, int64_t offset) {
	Dictionary params;
	params["animid_"] = animid;
	params["time_"] = time_ms;
	if (loop) {
		params["loop_"] = true;
	}
	return modify(objid, "ANIMPROPS", Variant(), Variant(), Variant(), "AnimationProperties", params, offset);
}

void DeltaBatch::move_to(int64_t objid, const Variant &xmp, const Variant &ymp, const Variant &move_dt, int64_t offset) {
	Dictionary update;
	update["objid_"] = objid;
	update["offset_"] = offset;
	if (xmp.get_type() != Variant::NIL) {
		update["movetoxmp_"] = (int64_t)xmp;
	}
	if (ymp.get_type() != Variant::NIL) {
		update["movetoymp_"] = (int64_t)ymp;
	}
	if (move_dt.get_type() != Variant::NIL) {
		update["movetodt_"] = (int64_t)move_dt;
	}
	objects.push_back(update);
}

Dictionary DeltaBatch::linear_motion(int64_t objid, Vec2i start, Vec2i end, double duration_ms, int64_t offset) {
	Dictionary s;
	s["xmp_"] = start.x;
	s["ymp_"] = start.y;
	Dictionary to;
	to["xmp_"] = end.x;
	to["ymp_"] = end.y;
	to["dt_"] = std::max((int64_t)1, (int64_t)duration_ms);
	to["pos_"] = (int64_t)0;
	to["start_"] = s;
	Dictionary move;
	move["to_"] = to;
	return modify(objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", move, offset);
}

void DeltaBatch::props(int64_t objid, const Dictionary &values, int64_t offset) {
	Array keys = values.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant value = values[keys[i]];
		switch (value.get_type()) {
			case Variant::BOOL: modify(objid, keys[i], Variant(), value, Variant(), String(), Variant(), offset); break;
			case Variant::INT: modify(objid, keys[i], value, Variant(), Variant(), String(), Variant(), offset); break;
			case Variant::STRING: modify(objid, keys[i], Variant(), Variant(), value, String(), Variant(), offset); break;
			default: {
				// a (type, values) pair
				Array pair = value;
				modify(objid, keys[i], Variant(), Variant(), Variant(), pair[0], pair[1], offset);
			}
		}
	}
}

Dictionary DeltaBatch::message() const {
	Dictionary world;
	world["worldid_"] = worldid;
	if (dt) {
		world["dt_"] = dt;
	}
	if (!general.is_empty()) {
		world["generalupdates_"] = general;
	}
	if (!objects.is_empty()) {
		world["objectupdates_"] = objects;
	}
	Dictionary message = extra.duplicate(false);
	message["worldupdate_"] = world;
	return message;
}

PackedByteArray DeltaBatch::encode(std::string *error) const {
	return layouts->encode("Delta", message(), error);
}

void DeltaBatch::clear() {
	general = Array();
	objects = Array();
	extra = Dictionary();
}

Variant strip(const Variant &value) {
	return plain(value);
}

// --- Transport._send_raw ---------------------------------------------------------------

Array delta_events(const Layouts &layouts, Dictionary &message, std::string *error) {
	const auto &message_fields = WorldSnapshot::message_fields();
	Dictionary world = message.get("worldupdate_", Dictionary());
	Array object_updates = world.get("objectupdates_", Array());
	std::vector<bool> cleared((size_t)object_updates.size(), false);
	for (int64_t i = 0; i < object_updates.size(); i++) {
		Dictionary update = object_updates[i];
		Dictionary mod = update.get("modifyprops_", Dictionary());
		if (!mod.is_empty() && !mod.has("messageval_") && !mod.has("intval_") && !mod.has("boolval_") && !mod.has("stringval_")) {
			cleared[(size_t)i] = true;
		}
		int64_t number = (int64_t)mod.get("property_", (int64_t)-1);
		if (!mod.is_empty() && message_fields.count(number) && !mod.has("messageval_")) {
			bool other = false;
			Array keys = mod.keys();
			for (int64_t k = 0; k < keys.size(); k++) {
				String key = keys[k];
				if (key != "property_" && key != "intval_") {
					other = true;
				}
			}
			if (other || (int64_t)mod.get("intval_", (int64_t)0) != 0) {
				if (error != nullptr && error->empty()) {
					*error = "Unsupported message-property scalar";
				}
				return Array();
			}
			Dictionary raw;
			raw["raw"] = "";
			mod["messageval_"] = raw;
		}
	}
	// names: SharedProperty number -> its field, as WorldSnapshot names it
	static const std::map<std::string, std::string> aliases = {
		{ "DISPLAY_NAME", "displayname" }, { "IDESCRIPTION", "interactdescription" },
		{ "IREACTION", "interactreaction" }, { "TREACTION", "triggerreaction" }
	};
	std::map<int64_t, String> names;
	Dictionary shared = layouts.enums.get("SharedProperty", Dictionary());
	Array enum_names = shared.keys();
	for (int64_t i = 0; i < enum_names.size(); i++) {
		std::string stem = remove_all(py::utf8(enum_names[i]), "PROPERTY_");
		auto alias = aliases.find(stem);
		std::string field = alias != aliases.end() ? alias->second : stem;
		if (alias == aliases.end()) {
			for (char &c : field) {
				c = (char)tolower((unsigned char)c);
			}
		}
		names[(int64_t)shared[enum_names[i]]] = py::str(field);
	}
	struct Event {
		double offset;
		Dictionary value;
	};
	std::vector<Event> events;
	auto offset_of = [](const Dictionary &d) { return d.has("offset") ? (double)d["offset"] : 0.0; };
	Array general = world.get("generalupdates_", Array());
	for (int64_t i = 0; i < general.size(); i++) {
		Dictionary update = general[i];
		Variant offset = update.get("offset_", (int64_t)0);
		Array keys = update.keys();
		for (int64_t k = 0; k < keys.size(); k++) {
			Variant value = update[keys[k]];
			if (value.get_type() != Variant::DICTIONARY) {
				continue;
			}
			String kind = keys[k];
			while (kind.ends_with("_")) {
				kind = kind.substr(0, kind.length() - 1);
			}
			Dictionary event;
			event["kind"] = kind;
			event["offset"] = offset;
			Dictionary stripped = strip(value);
			event.merge(stripped, true);
			events.push_back({ offset_of(event), event });
		}
	}
	for (int64_t i = 0; i < object_updates.size(); i++) {
		Dictionary update = object_updates[i];
		Variant oid = update["objid_"];
		Variant offset = update.get("offset_", (int64_t)0);
		if (update.has("modifyprops_")) {
			Dictionary mod = update["modifyprops_"];
			int64_t number = (int64_t)mod["property_"];
			auto mf = message_fields.find(number);
			if (cleared[(size_t)i]) {
				String field;
				if (mf != message_fields.end()) {
					field = String(mf->second.first);
					while (field.ends_with("_")) {
						field = field.substr(0, field.length() - 1);
					}
				} else if (names.count(number)) {
					field = names[number];
				}
				if (number == 42) {
					field = "move";
				}
				if (!field.is_empty()) {
					Dictionary event;
					event["kind"] = "clear_props";
					event["id"] = oid;
					Array fields;
					fields.push_back(field);
					event["fields"] = fields;
					event["offset"] = offset;
					events.push_back({ offset_of(event), event });
				}
				continue;
			}
			String field;
			Variant value;
			if (mf != message_fields.end()) {
				field = mf->second.first;
				Variant raw = ((Dictionary)mod["messageval_"])["raw"];
				std::vector<uint8_t> bytes = py::b64decode(raw);
				PackedByteArray blob;
				blob.resize((int64_t)bytes.size());
				if (!bytes.empty()) {
					memcpy(blob.ptrw(), bytes.data(), bytes.size());
				}
				value = strip(layouts.decode(mf->second.second, blob, false, error));
				if (number == 42) {
					Dictionary wrapped;
					wrapped["to"] = value;
					value = wrapped;
					field = "move";
				}
				while (field.ends_with("_")) {
					field = field.substr(0, field.length() - 1);
				}
			} else {
				field = names.count(number) ? names[number] : String();
				for (const char *payload : { "intval_", "boolval_", "stringval_" }) {
					if (mod.has(payload)) {
						value = mod[payload];
						break;
					}
				}
			}
			if (!field.is_empty()) {
				Dictionary values;
				values[field] = value;
				Dictionary event;
				event["kind"] = "props";
				event["id"] = oid;
				event["offset"] = offset;
				event["values"] = values;
				events.push_back({ offset_of(event), event });
			}
		}
		if (update.has("movetoxmp_") || update.has("movetoymp_")) {
			Dictionary event;
			event["kind"] = "move";
			event["id"] = oid;
			event["offset"] = offset;
			event["x"] = update.get("movetoxmp_", Variant());
			event["y"] = update.get("movetoymp_", Variant());
			event["dt"] = update.get("movetodt_", (int64_t)50);
			events.push_back({ offset_of(event), event });
		}
		if (update.has("playsound_")) {
			Dictionary event;
			event["kind"] = "playsound";
			event["id"] = oid;
			event["offset"] = offset;
			event.merge((Dictionary)strip(update["playsound_"]), true);
			events.push_back({ offset_of(event), event });
		}
	}
	Array message_keys = message.keys();
	for (int64_t i = 0; i < message_keys.size(); i++) {
		String key = message_keys[i];
		if (key == "worldupdate_") {
			continue;
		}
		String kind = key;
		while (kind.ends_with("_")) {
			kind = kind.substr(0, kind.length() - 1);
		}
		Dictionary event;
		event["kind"] = kind;
		event.merge((Dictionary)strip(message[key]), true);
		events.push_back({ offset_of(event), event });
	}
	std::stable_sort(events.begin(), events.end(), [](const Event &a, const Event &b) { return a.offset < b.offset; });
	Array out;
	for (const Event &e : events) {
		out.push_back(e.value);
	}
	return out;
}

} // namespace fullrun
