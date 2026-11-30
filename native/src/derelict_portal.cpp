#include "derelict_portal.h"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <cmath>

using namespace godot;

namespace {

const char *const MISSION = "derelict_run";
// enumNames::zoneNames[15] "Unknown" (DECOMPILED, KeyDepository.ZONE_NAMES).
// USER-STATED 2026-11-13: "the derilict shold be opened with unknown keys".
const int64_t UNKNOWN_KEY = 15;
const char *const SWITCH = "BARSTEAK_DERELICT_PORTAL";
// The canvas about the feet, logical px (header: the gates' door, MEASURED;
// research/tools/derelict/build_portal_v4.py): 156 x 246 native.
const double ART_LEFT = -39.0, ART_TOP = -95.5, ART_W = 78.0, ART_H = 123.0;
// A live gate's body (GateRotation's Create, MEASURED 55 x 80).
const double BODY_W = 55.0, BODY_H = 80.0;
const char *const ART_CLOSED = "portal-derelict-closed-v4";
const char *const ART_OPEN = "portal-derelict-open-v4";
// The gates' own animation with the Derelict's door (client add-on overlay,
// research/tools/client_addons/build_derelict_portal_clip.py): one clip,
// nucaveportal's states (0 the shut, covered idle) then caveportal's (2 the
// open idle), frame for frame; each idle 21 frames over 1386 ms (MEASURED,
// base.m.bpb).
const char *const CLIP = "derelictportal";
const int64_t CLIP_SHUT_STATE = 0, CLIP_OPEN_STATE = 2;
const int64_t CLIP_IDLE_MS = 1386;
const int64_t ART_ID = 6800000, TARGET_ID = 6800001;
// The gate card (USER-REQUESTED 2026-11-15, relayed: "can u give the derelict
// key its description page and make it look like it is interactable, just
// make it not interactable. BTW, it will take an unknown key to open. give it
// a description also"). The client's own card (GateInteractElement::create,
// DECOMPILED Mac 1.14.6 0x1000b6680): "MISSION", the gatename, the
// description its own descriptionMap holds for that name (none for a name it
// does not know: the compatibility module adds this one, control
// "gatedesc"), the yellow elite line (never here), "Difficulty: " +
// _difficultyMap[mk] (1 Low .. 5 Extreme), then the key line from the
// keyuse reaction ("Use a " + zoneNames[15] + " key", the client's own words).
// The description is ours, written in the client's own voice: two sentences
// of its length, two spaces after the first full stop (as every description
// in its table). Difficulty 5 "Extreme": the Derelict's design target is above
// the Elite Graveyard and Temple of the Lost (DERELICT_GRAYBOX.md), whose gates
// are 5 (PORTAL_ROTATION.md, MEASURED). Both are the user's to change.
const char *const GATE_NAME = "The Derelict";
const char *const DESCRIPTION = "An abandoned security ship drifts through the void, its crew long gone.  "
	"Its machines still guard the decks, and something waits on the bridge.";
const int64_t DIFFICULTY = 5;
// A press on the sealed portal (art and card only): this line, privately.
const char *const SEALED_LINE = "The Derelict's portal is sealed for now.";
constexpr double MP = 512.0;

void set_rect(Dictionary &p, const Rect2 &r) {
	p["xmp"] = int64_t(std::llround(r.position.x * MP));
	p["ymp"] = int64_t(std::llround(r.position.y * MP));
	p["wmp"] = int64_t(std::llround(r.size.x * MP));
	p["hmp"] = int64_t(std::llround(r.size.y * MP));
}

} // namespace

String DerelictPortal::mission() { return MISSION; }

bool DerelictPortal::is_mission(const String &map_id) {
	return map_id.get_slice("@", 0).get_slice("#", 0) == MISSION;
}

int64_t DerelictPortal::key_zone() { return UNKNOWN_KEY; }

bool DerelictPortal::interactable() {
	return OS::get_singleton() != nullptr && OS::get_singleton()->get_environment(SWITCH) == "1";
}

int64_t DerelictPortal::portal_zone() { return interactable() ? UNKNOWN_KEY : -1; }

bool DerelictPortal::announced() { return interactable(); }

String DerelictPortal::zone_name() { return "Derelict"; }

String DerelictPortal::gate_name() { return GATE_NAME; }
String DerelictPortal::description() { return DESCRIPTION; }
int64_t DerelictPortal::difficulty() { return DIFFICULTY; }
String DerelictPortal::sealed_line() { return SEALED_LINE; }

Rect2 DerelictPortal::art_rect(const Vector2 &at) {
	return Rect2(at.x + ART_LEFT, at.y + ART_TOP, ART_W, ART_H);
}

Rect2 DerelictPortal::body(const Vector2 &at) {
	return Rect2(at.x - BODY_W * 0.5, at.y - BODY_H, BODY_W, BODY_H);
}

String DerelictPortal::art_vid(bool open) {
	return String("barsteak.derelict:") + (open ? ART_OPEN : ART_CLOSED) + ":" + String::num_int64(int64_t(ART_W * 2)) + ":" +
		String::num_int64(int64_t(ART_H * 2)) + ":0";
}

String DerelictPortal::art_file(bool open) { return String(open ? ART_OPEN : ART_CLOSED) + ".png"; }

int64_t DerelictPortal::art_object_id() { return ART_ID; }
int64_t DerelictPortal::target_object_id() { return TARGET_ID; }

Dictionary DerelictPortal::art_props(const Vector2 &at, bool open) {
	Dictionary p;
	set_rect(p, art_rect(at));
	p["vid"] = art_vid(open);
	p["draw"] = true;
	p["decorate"] = false;
	p["boundsworld"] = false;
	p["terraintype"] = 0;
	p["interact"] = 0;
	p["invulnerable"] = true;
	p["removetype"] = 0;
	p["z"] = 0;
	return p;
}

String DerelictPortal::clip_vid() { return CLIP; }

Dictionary DerelictPortal::clip_props(const Vector2 &at, bool open) {
	// A live gate's fields (GateRotation props_of, MEASURED): its 55 x 80
	// body, z 0, pose 1, draw, decorate, boundsworld; the clip's idle looping.
	Dictionary p;
	set_rect(p, body(at));
	p["vid"] = clip_vid();
	p["z"] = 0;
	p["pose"] = 1;
	p["draw"] = true;
	p["decorate"] = true;
	p["boundsworld"] = true;
	p["terraintype"] = 0;
	p["interact"] = 0;
	Dictionary anim;
	anim["animid"] = open ? CLIP_OPEN_STATE : CLIP_SHUT_STATE;
	anim["time"] = CLIP_IDLE_MS;
	anim["pos"] = 0;
	anim["loop"] = true;
	p["animprops"] = anim;
	return p;
}

Dictionary DerelictPortal::target_props(const Vector2 &at, bool keyed) {
	Dictionary p;
	set_rect(p, body(at));
	p["draw"] = false;
	p["boundsworld"] = false;
	p["interact"] = 1;
	// The client's MISSION card (type 3, as Eschaton's gates), its
	// difficulty line from mk (header).
	Dictionary description;
	description["type"] = 3;
	description["gatename"] = GATE_NAME;
	description["mk"] = DIFFICULTY;
	p["interactdescription"] = description;
	if (keyed) {
		Dictionary reaction;
		reaction["keyuse"] = UNKNOWN_KEY;
		p["interactreaction"] = reaction;
	}
	return p;
}

void DerelictPortal::_bind_methods() {
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("mission"), &DerelictPortal::mission);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("is_mission", "map_id"), &DerelictPortal::is_mission);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("key_zone"), &DerelictPortal::key_zone);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("interactable"), &DerelictPortal::interactable);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("portal_zone"), &DerelictPortal::portal_zone);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("announced"), &DerelictPortal::announced);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("zone_name"), &DerelictPortal::zone_name);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("gate_name"), &DerelictPortal::gate_name);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("description"), &DerelictPortal::description);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("difficulty"), &DerelictPortal::difficulty);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("sealed_line"), &DerelictPortal::sealed_line);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("art_rect", "at"), &DerelictPortal::art_rect);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("body", "at"), &DerelictPortal::body);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("art_vid", "open"), &DerelictPortal::art_vid);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("art_file", "open"), &DerelictPortal::art_file);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("art_object_id"), &DerelictPortal::art_object_id);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("target_object_id"), &DerelictPortal::target_object_id);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("art_props", "at", "open"), &DerelictPortal::art_props);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("target_props", "at", "keyed"), &DerelictPortal::target_props);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("clip_vid"), &DerelictPortal::clip_vid);
	ClassDB::bind_static_method("DerelictPortal", D_METHOD("clip_props", "at", "open"), &DerelictPortal::clip_props);
}
