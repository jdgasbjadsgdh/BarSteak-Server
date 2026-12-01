#include "home_room.hpp"

#include "retail_play.hpp"

#include <capture_rows.h>
#include <extra_shells.h>
#include <run_rows.h>
#include <travel_doc.h>
#include <world_json.h>

#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>
#include <fstream>
#include <sstream>

using namespace godot;

namespace standalone {

namespace {

Dictionary tables;
bool loaded = false;

constexpr int64_t SPAWN_ID = 1999999;
constexpr int64_t PRESS_HISTORY_MS = 2000; // retail_game.gd PRESS_HISTORY_MS
constexpr int BAYS = 5;                    // retail_character.gd BAYS
constexpr int CHESTS = 10;
constexpr int STASH_KEYS = 16;             // retail_character.gd STASH_KEYS' size
constexpr int MAIN_SLOT = 256;             // SLOTS: main
// HomeDecor.play_dispenser and the base BPB's ANIM_INTERACT state.
constexpr const char *SCREENS[] = { "home.bd1", "home.bd2", "home.bd3", "home.bd5" };
constexpr int64_t STATION_INTERACT_MS = 2112;

bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool is_list(const Variant &v) { return v.get_type() == Variant::ARRAY; }
Dictionary dict(const Dictionary &d, const char *key) { return d.has(key) && is_dict(d[key]) ? Dictionary(d[key]) : Dictionary(); }
Array list(const Dictionary &d, const char *key) { return d.has(key) && is_list(d[key]) ? Array(d[key]) : Array(); }
int64_t I(const Variant &v) { return v.get_type() == Variant::FLOAT ? (int64_t)double(v) : int64_t(v); }

// PublishRows.hub_rows: Home's rows are fixtures (no dummy)
void hub_row(Dictionary row) {
	row["invulnerable"] = true;
	row["removetype"] = (int64_t)0;
	row.erase("hitpoints");
	row.erase("maxhitpoints");
	row.erase("damage");
	row.erase("hitboxdamage");
	row["ownertype"] = (int64_t)0;
}

} // namespace

bool HomeRoom::load_data(const std::string &path, std::string *r_error) {
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		if (r_error) *r_error = "cannot read " + path;
		return false;
	}
	std::stringstream buffer;
	buffer << in.rdbuf();
	const std::string text = buffer.str();
	std::string why;
	const Variant parsed = RetailPlay::untag(WorldJson::parse_utf8(text.data(), text.size(), &why));
	if (!is_dict(parsed) || !Dictionary(parsed).has("walk") || !Dictionary(parsed).has("scene")) {
		if (r_error) *r_error = path + ": not the Home's tables (" + why + ")";
		return false;
	}
	tables = parsed;
	loaded = true;
	return true;
}

bool HomeRoom::data_loaded() { return loaded; }

Vector2 HomeRoom::hub_arrival_from_home() {
	const Variant at = dict(tables, "arrival").get("eschaton", Vector2());
	return at.get_type() == Variant::VECTOR2 ? Vector2(at) : Vector2();
}

bool HomeRoom::open(int64_t owner, bool portal_keys) {
	if (!loaded) return false;
	room_owner = owner;
	multiplayer = portal_keys;
	retail_record = Dictionary();
	retail_record["key"] = key();
	retail_record["data"] = dict(tables, "data").duplicate(true);
	retail_record["objects"] = Dictionary();
	retail_record["targets"] = Dictionary();
	retail_record["walkins"] = Dictionary();
	retail_record["sprite_flash"] = Dictionary();
	retail_record["tally"] = key();
	ids = Dictionary();
	next_id = 1;
	clock_ms = 0.0;
	signature = String();
	synced = false;
	bays.assign(BAYS, Bay());
	chest_marks.assign(CHESTS, std::vector<bool>(6, false));
	screen = false;
	interact_until = 0;
	station_started.fill(-1.0);
	notes = Array();
	return true;
}

String HomeRoom::key() const { return String("home:") + String::num_int64(room_owner); }

Vector2 HomeRoom::spawn_feet(const String &from_map) const {
	// room._arrival_point("home", from): the pad, whoever comes in
	const Variant at = dict(tables, "arrival").get("home", Vector2());
	return at.get_type() == Variant::VECTOR2 ? Vector2(at) : Vector2();
}

void HomeRoom::toaster_used(int64_t now_ms) {
	interact_until = now_ms + I(dict(tables, "toaster").get("interact_ms", (int64_t)2112));
}

void HomeRoom::station_used(int64_t index) {
	if (index >= 0 && index < int64_t(station_started.size())) station_started[index] = clock_ms;
}

void HomeRoom::sync(const Dictionary &character, const String &module_info) {
	// _interact_entry reads the owner's module string at every publication
	const Dictionary toaster = dict(tables, "toaster");
	screen = room_owner > 0 && ExtraShells::has_addon_clip(module_info, String(toaster.get("clip", String())));
	// _sync_home
	if (character.is_empty()) return;
	const Dictionary charprops = dict(character, "charprops");
	const Dictionary account = dict(character, "accountprops");
	const Dictionary progress = dict(account, "progress");
	const String now = JSON::stringify(Array::make(charprops.get("items", Array()), character.get("slottedcharprops", Array()), progress.get("stash", Array())));
	if (synced && now == signature) return;
	synced = true;
	signature = now;
	const Dictionary shells = dict(tables, "shells");
	const Dictionary types = dict(shells, "types");
	const Dictionary items = dict(tables, "items");
	// Each bay's figure from its own stored character (by charslotid): its
	// main weapon and its skin. The live client draws a bay this way
	// (foreignclass 5 SlottedChar, 0x1000308a0: vid and
	// characterUtil::getDrawMods of that stored character's own
	// description; DECOMPILED Steam Mac 1.14.6, 2026-11-10).
	// Until 2026-11-30 this followed the Godot command model's read
	// (retail_character.gd _read_native_script), which kept one loadout per
	// shell class: the last record of a class gave every bay of that class
	// its look. USER-REPORTED 2026-11-30: with two Wildfires stored, "one of
	// the storage will show the wrong one ... it shows two of the same
	// wildfire even though one is different". The standalone keeps every
	// stored character whole (ShellStationNative::switch_bay swaps records),
	// so its own record is the truth.
	const Array slotted = list(character, "slottedcharprops");
	std::vector<String> storage(BAYS, String());
	std::vector<Variant> main_of(BAYS);
	std::vector<String> cosmetic_of(BAYS);
	Dictionary charids;
	for (int64_t i = 0; i < slotted.size(); ++i) {
		if (!is_dict(slotted[i])) continue;
		const Dictionary stored = slotted[i];
		const int64_t index = I(stored.get("charslotid", (int64_t)-1));
		charids[index] = I(stored.get("charid", (int64_t)0));
		if (index < 0 || index >= BAYS) continue;
		storage[index] = types.get(I(stored.get("type", (int64_t)0)), String());
		Variant main;
		const Array gear = list(stored, "items");
		for (int64_t g = 0; g < gear.size(); ++g) {
			if (!is_dict(gear[g])) continue;
			const Dictionary entry = gear[g];
			if (I(entry.get("slotpos", (int64_t)-1)) != MAIN_SLOT) continue;
			const int64_t type = I(entry.get("type", (int64_t)0));
			main = items.has(type) ? Variant(type) : Variant(); // godot_item: null for a type the model lacks
		}
		main_of[index] = main;
		cosmetic_of[index] = String(stored.get("imagemap", String()));
	}
	const Dictionary animations = dict(shells, "animations");
	const Array combat = list(shells, "combat");
	const Dictionary cases = dict(tables, "cases");
	for (int b = 0; b < BAYS; ++b) {
		Bay &bay = bays[b];
		// ShellStorage._refresh
		const String stored = storage[b];
		const bool occupied = !stored.is_empty();
		// content_key (charid meta or class): what makes the case flash. The
		// look (gear, skin) is refreshed below whether or not this changes.
		const String content = (charids.has(b) ? String::num_int64(I(charids[b])) : String()) + String("|") + stored;
		const bool changed = !bay.first && content != bay.shown_key;
		const bool first = bay.first;
		bay.first = false;
		bay.shown_key = content;
		const String clip = occupied ? String("home.charslot") : String("home.charslote");
		if (changed) {
			bay.case_clip = clip;
			// HomeDecor.play_once(_case, ANIM_USED): its "used" state once, then state 0 again
			const int64_t used = I(dict(cases, clip.utf8().get_data()).get("used", (int64_t)-1));
			if (used > 0) {
				bay.case_state = used;
				bay.case_loop = false;
			} else {
				bay.case_state = 0;
				bay.case_loop = true;
			}
			bay.case_started = clock_ms;
		} else if (first || bay.case_clip != clip) {
			bay.case_clip = clip;
			bay.case_state = 0;
			bay.case_loop = true;
			bay.case_started = clock_ms;
		}
		bay.occupied = occupied;
		if (!occupied) continue;
		// _apply_preview: the class's clip, its main weapon's character map
		// (one this class can use) or "empty", its skin
		bay.preview_anim = animations.get(stored, String());
		if (bay.preview_anim.is_empty()) {
			bay.occupied = false;
			continue;
		}
		String loadout = "empty";
		const Variant main = main_of[b];
		if (main.get_type() != Variant::NIL) {
			const Array known = items[main];
			if (Array(known[1]).has(stored) && !String(known[0]).is_empty()) loadout = known[0];
		}
		bay.preview_variants = Array::make(loadout);
		bay.toaster = stored == String("Toaster");
		const String cosmetic = cosmetic_of[b];
		if ((combat.has(stored) || bay.toaster) && !cosmetic.is_empty()) bay.preview_variants.append(cosmetic);
		bay.preview_started = clock_ms;
	}
	// the chests (RetailCharacter's stash: slotpos >> 8 - 16 the chest, & 255
	// the slot; a type the model lacks is no item)
	for (auto &marks : chest_marks) marks.assign(6, false);
	const Array stash = list(progress, "stash");
	for (int64_t i = 0; i < stash.size(); ++i) {
		if (!is_dict(stash[i])) continue;
		const Dictionary entry = stash[i];
		const int64_t slot = I(entry.get("slotpos", (int64_t)-1));
		const int64_t chest = (slot >> 8) - 16, index = slot & 255;
		if (chest < 0 || chest >= STASH_KEYS || index >= 6) continue;
		if (chest < CHESTS) chest_marks[chest][index] = items.has(I(entry.get("type", (int64_t)0)));
	}
}

void HomeRoom::frame(double dt) {
	clock_ms += dt * 1000.0;
	// a "used" case clip ends: state 0 again, looped (play_once's timer)
	const Dictionary cases = dict(tables, "cases");
	for (Bay &bay : bays) {
		if (bay.case_loop) continue;
		const Array durations = list(dict(cases, bay.case_clip.utf8().get_data()), "durations");
		const double duration = bay.case_state < durations.size() ? double(I(durations[bay.case_state])) : 0.0;
		if (clock_ms - bay.case_started >= duration) {
			bay.case_started += duration;
			bay.case_state = 0;
			bay.case_loop = true;
		}
	}
}

int64_t HomeRoom::id_of(int64_t index) {
	// NetCapture.Ids.of: each node its own small id on first sight, kept
	if (!ids.has(index)) ids[index] = next_id++;
	return I(ids[index]);
}

double HomeRoom::position(double started, int64_t duration, bool loop) const {
	// INFERRED: a clip's playback time on the room's clock (BpbSprite)
	const double t = std::max(0.0, clock_ms - started);
	if (duration <= 0) return 0.0;
	return loop ? std::fmod(t, double(duration)) : std::min(t, double(duration));
}

Dictionary HomeRoom::sprite_entry(const Dictionary &item, int64_t index) {
	Dictionary entry = Dictionary(item["entry"]).duplicate(true);
	entry["id"] = id_of(index);
	const String what = item.get("what", String());
	if (what == String("preview")) {
		const Bay &bay = bays[I(item["bay"])];
		const Dictionary shells = dict(tables, "shells");
		const int64_t duration = I(dict(shells, "durations").get(bay.preview_anim, (int64_t)0));
		entry["anim"] = bay.preview_anim;
		entry["duration"] = duration;
		entry["position"] = position(bay.preview_started, duration, true);
		entry["variants"] = bay.preview_variants.duplicate();
		if (bay.toaster) entry["at"] = Vector2(entry["at"]) + Vector2(shells["toaster_feet"]);
		return entry;
	}
	if (what == String("case")) {
		const Bay &bay = bays[I(item["bay"])];
		const Array durations = list(dict(dict(tables, "cases"), bay.case_clip.utf8().get_data()), "durations");
		const int64_t duration = bay.case_state < durations.size() ? I(durations[bay.case_state]) : 0;
		entry["anim"] = bay.case_clip;
		entry["duration"] = duration;
		entry["state"] = bay.case_state;
		entry["loop"] = bay.case_loop;
		entry["playing"] = bay.case_loop || clock_ms - bay.case_started < double(duration);
		entry["position"] = position(bay.case_started, duration, bay.case_loop);
		return entry;
	}
	const String clip = entry.get("anim", "");
	for (size_t i = 0; i < station_started.size(); ++i) {
		const double started = station_started[i];
		if (clip != SCREENS[i] || started < 0.0 || clock_ms - started >= STATION_INTERACT_MS) continue;
		entry["state"] = int64_t(1);
		entry["duration"] = STATION_INTERACT_MS;
		entry["position"] = position(started, STATION_INTERACT_MS, false);
		entry["loop"] = false;
		entry["playing"] = true;
		return entry;
	}
	entry["position"] = position(0.0, I(entry.get("duration", (int64_t)0)), Variant(entry.get("loop", true)).booleanize());
	return entry;
}

Dictionary HomeRoom::objects(bool fresh, int64_t now_ms) {
	// retail_game.gd _objects for Home
	Dictionary out;
	const Dictionary scene_rows = dict(tables, "scene");
	const Array scene_ids = scene_rows.keys();
	for (int64_t i = 0; i < scene_ids.size(); ++i) out[scene_ids[i]] = Dictionary(scene_rows[scene_ids[i]]).duplicate();
	if (retail_record.has("spawn")) out[SPAWN_ID] = Dictionary(retail_record["spawn"]).duplicate(true);
	RunRows::keep_target_boxes(retail_record, now_ms, PRESS_HISTORY_MS);
	retail_record["targets"] = Dictionary();
	retail_record["targets_at"] = now_ms;
	retail_record["walkins"] = Dictionary();
	Dictionary targets = retail_record["targets"], walkins = retail_record["walkins"];
	Dictionary ctx = dict(tables, "ctx").duplicate();
	ctx["portal_keys"] = multiplayer;
	const Dictionary sprite_ctx = dict(tables, "sprite_ctx");
	const Dictionary toaster = dict(tables, "toaster");
	const Array walk = list(tables, "walk");
	for (int64_t index = 0; index < walk.size(); ++index) {
		const Dictionary item = walk[index];
		if (item.has("row")) {
			out[item["row"]] = Dictionary(item["props"]).duplicate();
			continue;
		}
		const String what = item.get("what", String());
		// ensure_room: the shell creation stations only on a multiplayer server
		if (what == String("station") && !multiplayer) continue;
		if (String(item.get("rule", String())) == String("interact")) {
			Dictionary entry = Dictionary(item["entry"]).duplicate(true);
			entry["id"] = id_of(index);
			if (what == String("toaster") && screen) {
				// its screen: the owner's client has the add-on clip
				const bool playing = now_ms < interact_until;
				const Rect2 reach = toaster["reach"];
				Dictionary shown;
				shown["body"] = Rect2(Vector2(entry["at"]) + reach.position, reach.size);
				shown["playing"] = playing;
				shown["clip"] = toaster["clip"];
				shown["time"] = playing ? I(toaster["interact_ms"]) : I(toaster["idle_ms"]);
				entry["screen"] = shown;
			}
			const Variant made_v = CaptureRows::interact_row(entry, ctx);
			if (!is_list(made_v)) continue;
			const Array made = made_v;
			const int64_t oid = I(made[0]);
			if (made[4].get_type() != Variant::NIL) out[oid - CaptureRows::INTERACT_BASE + CaptureRows::ART_BASE] = made[4];
			out[oid] = made[1];
			// the press target as data (the script puts the node in it: none here)
			Dictionary target = made[2];
			target.erase("node");
			if (Variant(made[3]).booleanize()) walkins[oid] = target;
			else targets[oid] = target;
			continue;
		}
		// a sprite shown (BpbSprite.is_visible_in_tree)
		bool shown = true;
		if (what == String("mark")) shown = chest_marks[I(item["chest"])][I(item["slot"])];
		else if (what == String("preview")) shown = bays[I(item["bay"])].occupied;
		if (!shown) {
			// A hidden sprite still takes its id in walk order. The original
			// client draws equal z by object id (WorldView::Drawable::compare,
			// research/docs/SKIN_SHOP.md), and a bay's figure and its glass
			// case are both z -2, the figure first in the walk (Godot draws
			// it behind the glass, tree order). Ids on first visible sight
			// (NetCapture.Ids.of as retail_game.gd _sprite_entry calls it)
			// gave a bay that was empty at the Home's first publication its
			// figure's id after the case's: a shell stored there later was
			// drawn over the glass. USER-REPORTED 2026-11-29: "putting a
			// shell into a shell storage after switching once makes the shell
			// u put in the storage look wrong, like it's over the shell
			// storage texture". The GDScript has the same rule (INFERRED,
			// read, not run: no Godot on this PC); this keeps every id in
			// walk order whatever the owner's bays and chests hold.
			id_of(index);
			continue;
		}
		CaptureRows::sprite_row(sprite_entry(item, index), sprite_ctx, retail_record, out);
	}
	// PublishRows.hub_rows: every row a fixture
	const Array oids = out.keys();
	for (int64_t i = 0; i < oids.size(); ++i) hub_row(out[oids[i]]);
	(void)fresh; // (a CreateWorld's rows are made as a publication's: nothing in a Home is kept between them)
	return out;
}

Dictionary HomeRoom::create_world(int64_t world_id, const Vector2 &spawn, int64_t now_ms) {
	Dictionary out = objects(true, now_ms);
	retail_record["objects"] = out;
	// _world_props (the room data's props over TravelDoc's, the room's
	// invultime) and TravelDoc.create_world: the spawn row last
	const int64_t seed = I(tables.get("seed", (int64_t)0));
	const Variant props = TravelDoc::world_props("home", seed, retail_record["data"], I(tables.get("invultime", (int64_t)1500)));
	if (!is_dict(props)) return Dictionary();
	const Variant doc = TravelDoc::create_world(world_id, retail_record, out, spawn, props, false);
	return is_dict(doc) ? Dictionary(doc) : Dictionary();
}

Dictionary HomeRoom::publish(int64_t now_ms) {
	Dictionary out = objects(false, now_ms);
	retail_record["objects"] = out;
	return out;
}

Array HomeRoom::take_notes() {
	Array out = notes;
	notes = Array();
	return out;
}

} // namespace standalone
