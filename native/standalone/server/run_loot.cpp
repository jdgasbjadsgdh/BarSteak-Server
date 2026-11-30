#include "run_loot.hpp"

#include "run_chests.hpp"

#include <chest_items.h>
#include <chest_rolls.h>
#include <held_presses.h>
#include <kill_drops.h>
#include <loot_press.h>

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>
#include <cstdlib>
#include <cstring>

using namespace godot;

namespace standalone {

namespace {

// WorldObject.REASON_HITPOINTS, EgyPickup.Kind
constexpr int64_t REASON_HITPOINTS = 2;
constexpr int64_t KIND_EC = 2;
constexpr int64_t KIND_BOOST = 3;
// full_run_efc.gd: the King Native
const char *const KING = "cave.kingnative";

struct LootData {
	bool loaded = false;
	Dictionary drop_chance;  // full_run_efc.gd DROP_CHANCE
	Array drop_mix, king_bundle, king_extra, normal_king_gear;
	Dictionary normal_king_ec, normal_king_ec_mix, normal_king_supply;
	String king_map = "fc_run";
	int64_t king_tier = 2;
	Dictionary king_rules;
	double reach = 48.0, chest_reach = 160.0, kit_watch = 64.0;
	int64_t spots_max = 256;
};

LootData &data() {
	static LootData d;
	return d;
}

Variant decode(const Variant &v) {
	if (v.get_type() == Variant::ARRAY) {
		const Array source = v;
		Array out;
		for (int64_t i = 0; i < source.size(); ++i) out.append(decode(source[i]));
		return out;
	}
	if (v.get_type() != Variant::DICTIONARY) return v;
	const Dictionary d = v;
	if (d.has("i")) return int64_t(std::llround(double(d["i"])));
	if (d.has("f")) return double(d["f"]);
	if (d.has("sn")) return StringName(String(d["sn"]));
	if (d.has("v2")) {
		const Array xy = d["v2"];
		return Vector2(real_t(double(decode(xy[0]))), real_t(double(decode(xy[1]))));
	}
	if (d.has("a")) return decode(d["a"]);
	Dictionary out;
	const Array pairs = d.get("d", Array());
	for (int64_t i = 0; i < pairs.size(); ++i) {
		const Array pair = pairs[i];
		out[decode(pair[0])] = decode(pair[1]);
	}
	return out;
}

Dictionary object(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary out;
	for (const auto &f : fields) out[f.first] = f.second;
	return out;
}

int64_t int_of(const Variant &v) {
	return v.get_type() == Variant::FLOAT ? int64_t(double(v)) : int64_t(v);
}

// MissionChests._pick: a weighted key
Variant pick(const Dictionary &weights, const Ref<RandomNumberGenerator> &rng) {
	double total = 0.0;
	const Array keys = weights.keys();
	for (int64_t i = 0; i < keys.size(); ++i) total += double(weights[keys[i]]);
	double r = double(rng->randf()) * total;
	for (int64_t i = 0; i < keys.size(); ++i) {
		r -= double(weights[keys[i]]);
		if (r < 0.0) return keys[i];
	}
	return keys.is_empty() ? Variant() : keys[keys.size() - 1];
}

// full_run.gd _boss_room
bool boss_room(const String &role) {
	return role == "boss" || role.begins_with("mid") || role.ends_with("_mid");
}

// WorldObject.rect_logical of a store row: its mp box over MP (512)
Rect2 rect_logical(const Dictionary &props) {
	const Vector2 position(real_t(int_of(props.get("xmp", int64_t(0)))), real_t(int_of(props.get("ymp", int64_t(0)))));
	const Vector2 size(real_t(int_of(props.get("wmp", int64_t(0)))), real_t(int_of(props.get("hmp", int64_t(0)))));
	return Rect2(position / real_t(512.0), size / real_t(512.0));
}

} // namespace

bool RunLoot::load_data(const String &path, std::string *r_error) {
	const Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(path));
	if (parsed.get_type() != Variant::DICTIONARY || String(Dictionary(parsed).get("format", "")) != "barsteak-typed-json-1") {
		if (r_error) *r_error = "Could not read " + std::string(path.utf8().get_data());
		return false;
	}
	const Dictionary d = decode(Dictionary(parsed)["data"]);
	LootData &out = data();
	const Dictionary efc = d.get("efc", Dictionary());
	out.drop_chance = efc.get("drop_chance", Dictionary());
	out.drop_mix = efc.get("drop_mix", Array());
	out.king_bundle = efc.get("king_bundle", Array());
	out.king_extra = efc.get("king_extra", Array());
	out.normal_king_gear = efc.get("normal_king_gear", Array());
	out.normal_king_ec = efc.get("normal_king_ec", Dictionary());
	out.normal_king_ec_mix = efc.get("normal_king_ec_mix", Dictionary());
	out.normal_king_supply = efc.get("normal_king_supply", Dictionary());
	const Dictionary king = d.get("king", Dictionary());
	out.king_map = king.get("map", out.king_map);
	out.king_tier = king.get("tier", out.king_tier);
	out.king_rules = king.get("rules", Dictionary());
	const Dictionary loot = d.get("loot", Dictionary());
	out.reach = loot.get("reach", out.reach);
	out.chest_reach = loot.get("chest_reach", out.chest_reach);
	out.spots_max = loot.get("spots_max", out.spots_max);
	out.kit_watch = loot.get("kit_watch", out.kit_watch);
	out.loaded = !out.drop_mix.is_empty() && !out.king_rules.is_empty();
	if (!out.loaded && r_error) *r_error = "run_loot.json is incomplete";
	return out.loaded;
}

bool RunLoot::data_loaded() { return data().loaded; }

RunLoot::RunLoot(const String &map_id, const String &role, int64_t efc_seed) : map(map_id), room_role(role) {
	efc_rng.instantiate();
	efc_rng->set_seed(uint64_t(efc_seed));
}

void RunLoot::pickup(const Dictionary &spec, const Vector2 &feet) {
	// MissionDrops.spawn / EgyPickup.make: a pickup at the feet, captured at
	// the next publication
	pickups.append(Array::make(spec, feet, 0.0, false));
}

void RunLoot::frame(const Dictionary &store, double dt) {
	// EgyPickup.step: grounded (velocity 0) once on the floor, else its
	// gravity, then move_and_slide
	static const Vector2 SIZE(24.0f, 24.0f); // egy_pickup.gd SIZES (every kind)
	for (int64_t i = 0; i < pickups.size(); ++i) {
		Array entry = pickups[i];
		if (bool(entry[3])) continue;
		Vector2 feet = entry[1];
		float velocity = float(double(entry[2]));
		const bool landed = RunChests::fall_step(store, feet, velocity, SIZE, dt);
		entry[1] = feet;
		entry[2] = double(velocity);
		entry[3] = landed;
	}
}

Dictionary RunLoot::kill(const Dictionary &store, int64_t id, int64_t reason, const Ref<RandomNumberGenerator> &rng) {
	if (reason != REASON_HITPOINTS) return Dictionary();
	const Dictionary objects = store.get("objects", Dictionary());
	const Dictionary metas = store.get("meta", Dictionary());
	if (!objects.has(id)) return Dictionary();
	const Dictionary props = objects[id];
	const Dictionary meta = metas.get(id, Dictionary());
	// RunHandlers.kill_plan: an enemy (ownertype 2) that had more than 1 hit point
	if (int_of(props.get("ownertype", int64_t(0))) != 2) return Dictionary();
	const int64_t most = int_of(meta.get("most_hitpoints", int64_t(0)));
	if (most <= 1) return Dictionary();
	// RunKillDrops.boss_fall: in a boss room, 1000 or more and at least half
	// the room's strongest enemy
	if (boss_room(room_role) && most >= 1000) {
		int64_t strongest = 0;
		const Array ids = objects.keys();
		for (int64_t i = 0; i < ids.size(); ++i) {
			const Dictionary other = objects[ids[i]];
			if (int_of(other.get("ownertype", int64_t(0))) != 2) continue;
			strongest = std::max(strongest, int_of(Dictionary(metas.get(ids[i], Dictionary())).get("most_hitpoints", int64_t(0))));
		}
		if (most * 2 >= strongest) return object({ { "kind", "boss_fall" }, { "id", id }, { "props", props.duplicate(true) } });
	}
	// never Lab brambles, shots, the Cathedral's wraiths and maze sentries...
	if (!KillDrops::can_drop(props)) return Dictionary();
	const Rect2 box = rect_logical(props);
	const Vector2 feet(box.get_center().x, box.get_end().y);
	const String vid = props.get("vid", "");
	// the Derelict's optional crew annex is its supply room: a second roll
	const int64_t rolls = map == "derelict_run" && room_role == "salvage" ? 2 : 1;
	const Dictionary tables = RunChests::shared("roll_tables");
	// MissionDrops.roll(map, null, vid): Godot's global randf (MEASURED
	// 4.7.1: one rand() as a float over UINT32_MAX as a float, widened -- not a
	// RandomNumberGenerator's randf; compat's UtilityFunctions::randf), here
	// on the hub's generator's draws
	const auto global_randf = [&rng]() { return double(float(rng->randi()) / float(4294967295u)); };
	for (int64_t n = 0; n < rolls; ++n) {
		const Array specs = KillDrops::roll_mission_with(map, global_randf, vid, tables);
		for (int64_t i = 0; i < specs.size(); ++i) pickup(specs[i], feet);
	}
	return Dictionary();
}

void RunLoot::egy_drop(const Dictionary &note) {
	const Variant spec = note.get("spec", Variant());
	const Variant feet = note.get("feet", Variant());
	if (spec.get_type() == Variant::DICTIONARY && feet.get_type() == Variant::VECTOR2) pickup(spec, feet);
}

void RunLoot::drop_note(const Dictionary &note, RunChests *chests) {
	// full_run_efc.gd _lost: never a NOLEECH object's or a shot's, only a kill
	if (String(note.get("kind", "")) != "drop") return;
	if (!Variant(note.get("can_drop", true)).booleanize()) return;
	if (int_of(note.get("reason", int64_t(0))) != REASON_HITPOINTS) return;
	drop_at(note.get("vid", ""), note.get("pos", Vector2()), note.get("size", Vector2()), Variant(note.get("no_drop", false)).booleanize(), chests);
}

void RunLoot::drop_at(const String &vid, const Vector2 &pos, const Vector2 &size, bool no_drop, RunChests *chests) {
	const LootData &d = data();
	const Ref<RandomNumberGenerator> &rng = efc_rng;
	if (size == Vector2() || no_drop) return;
	const Vector2 feet = pos + Vector2(size.x * real_t(0.5), size.y);
	const Dictionary tables = RunChests::shared("roll_tables");
	if (vid == KING && map == d.king_map) {
		// _normal_king_chest: 2-3 standard pieces, EC, a health or ammo pack
		Array contents;
		const int64_t gear = rng->randi_range(int32_t(int_of(d.normal_king_gear[0])), int32_t(int_of(d.normal_king_gear[1])));
		for (int64_t i = 0; i < gear; ++i) ChestRolls::add_standard(contents, rng, d.king_rules);
		const int64_t ec = int_of(pick(d.normal_king_ec, rng));
		for (int64_t i = 0; i < ec; ++i) contents.append(KillDrops::pickup_spec(String(pick(d.normal_king_ec_mix, rng)), d.king_tier, tables));
		contents.append(KillDrops::pickup_spec(String(pick(d.normal_king_supply, rng)), d.king_tier, tables));
		if (chests) chests->place(feet, contents);
		return;
	}
	auto egy = [this](int64_t kind, int64_t ec, const Vector2 &at) {
		// _pickup: EgyPickup.make (a kind's defaults) or an EC piece
		Dictionary spec;
		spec["kind"] = kind;
		if (kind == KIND_EC) spec["amount"] = ec;
		pickup(spec, at);
	};
	if (vid == KING) {
		for (int64_t i = 0; i < d.king_bundle.size(); ++i) {
			const Array item = d.king_bundle[i];
			egy(int_of(item[0]), int_of(item[1]), feet + Vector2(rng->randf_range(-24.0f, 24.0f), 0.0f));
		}
		double extra = double(rng->randf());
		for (int64_t i = 0; i < d.king_extra.size(); ++i) {
			const Array row = d.king_extra[i];
			extra -= double(row[2]);
			if (extra < 0.0) {
				egy(int_of(row[0]), int_of(row[1]), feet);
				break;
			}
		}
		return;
	}
	if (!d.drop_chance.has(vid) || map != "efc_run") {
		const Array specs = KillDrops::roll_mission(map, rng, vid, tables);
		for (int64_t i = 0; i < specs.size(); ++i) pickup(specs[i], feet);
		return;
	}
	if (double(rng->randf()) >= double(d.drop_chance[vid])) return;
	double roll = double(rng->randf());
	for (int64_t i = 0; i < d.drop_mix.size(); ++i) {
		const Array row = d.drop_mix[i];
		roll -= double(row[2]);
		if (roll < 0.0) {
			egy(int_of(row[0]), int_of(row[1]), feet);
			return;
		}
	}
}

void RunLoot::offer(const Array &here, int64_t first_mark) {
	if (pickups.is_empty()) return;
	const Dictionary names = RunChests::shared("names"), clips = RunChests::shared("clips"), supers = RunChests::shared("super");
	Array kept;
	for (int64_t i = 0; i < pickups.size(); ++i) {
		const Array entry = pickups[i];
		const Dictionary spec = entry[0];
		const Vector2 feet = entry[1];
		// retail_game.gd _capture_node on the EgyPickup: its clip's type; a
		// Super Stat thrown into a room by its first client's MK
		int64_t type = 0;
		if (int_of(spec.get("kind", int64_t(0))) == KIND_BOOST && String(spec.get("key", "")) == "super") {
			type = int_of(supers.get(std::clamp<int64_t>(first_mark, 1, 5), int64_t(0)));
		} else {
			const Variant clip = ChestItems::pickup_clip(spec);
			if (clip.get_type() == Variant::STRING) type = ChestItems::clip_type(clip, names, clips);
		}
		if (type <= 0) {
			kept.append(entry); // (Godot's node stays where it is never sent)
			continue;
		}
		// StarBreakServer.spawn_loot: to every client playing in the room
		if (here.is_empty()) {
			kept.append(entry);
			continue;
		}
		const Dictionary loot = object({ { "props", object({ { "xmp", int64_t(feet.x * 512) }, { "ymp", int64_t(feet.y * 512) } }) },
				{ "itemprops", Array::make(object({ { "type", type } })) } });
		for (int64_t j = 0; j < here.size(); ++j) sends.append(Array::make(here[j], object({ { "createloot", loot } })));
	}
	pickups = kept;
}

Array RunLoot::take_sends() {
	Array out = sends;
	sends = Array();
	return out;
}

// --- LootBook ------------------------------------------------------------

bool LootBook::pickup_hold() {
	const char *v = std::getenv("BARSTEAK_PRESS_PICKUP_WAIT");
	return v == nullptr || std::strcmp(v, "0") != 0;
}

void LootBook::note(int64_t id, const String &room, const Vector2 &at, int64_t type, double reach) {
	// _note_loot: not an autoapply item's (taken on touch, no press)
	if (type <= 0 || autoapply.has(type)) return;
	const LootData &d = data();
	loot_spots[id] = LootPress::note_spot(loot_spots.get(id, Dictionary()), room, at, reach < 0.0 ? d.reach : reach, d.spots_max);
}

void LootBook::note_sends(const String &room, const Array &sends) {
	for (int64_t i = 0; i < sends.size(); ++i) {
		const Array send = sends[i];
		const Dictionary delta = send[1];
		if (!delta.has("createloot")) continue;
		const Dictionary loot = delta["createloot"];
		const Dictionary props = loot.get("props", Dictionary());
		const Array items = loot.get("itemprops", Array());
		const Vector2 at(real_t(double(int_of(props.get("xmp", int64_t(0)))) / 512.0), real_t(double(int_of(props.get("ymp", int64_t(0)))) / 512.0));
		const double reach = items.size() > 1 ? data().chest_reach : data().reach;
		for (int64_t j = 0; j < items.size(); ++j) note(send[0], room, at, int_of(Dictionary(items[j]).get("type", int64_t(0))), reach);
	}
}

int64_t LootBook::loot_spot(int64_t id, const String &room, const Rect2 &body) const {
	// _loot_near
	const Dictionary entry = loot_spots.get(id, Dictionary());
	if (entry.is_empty() || String(entry.get("room", "")) != room) return -1;
	return LootPress::spot_near(entry.get("spots", Array()), body, data().reach);
}

void LootBook::pickup(int64_t id, const String &room, const Rect2 &body) {
	const int64_t spot = loot_spot(id, room, body);
	if (spot < 0) return;
	Array spots = Dictionary(loot_spots[id]).get("spots", Array());
	spots.remove_at(spot);
}

void LootBook::remember_kit(int64_t id, const String &room, const Rect2 &feet_box, const Array &kit, int64_t frame) {
	// _remember_kit: only near loot (its reach grown KIT_WATCH_PX)
	const real_t grow = real_t(data().kit_watch);
	if (loot_spot(id, room, feet_box.grow(grow)) < 0) {
		kit_seen.erase(id);
		return;
	}
	Array seen = kit_seen.get(id, Array());
	if (!seen.is_empty() && int_of(Array(seen[seen.size() - 1])[0]) == frame) return;
	seen.append(Array::make(frame, kit.duplicate()));
	if (seen.size() > 2) seen.pop_front();
	kit_seen[id] = seen;
}

Array LootBook::kit_before(int64_t id, const String &room, int64_t frame, const Array &kit_now) const {
	const Array found = LootPress::kit_before(kit_seen.get(id, Array()), kit_reports.get(id, Array()), frame, room);
	return Variant(found[0]).booleanize() ? Array(found[1]) : kit_now;
}

Array LootBook::watch_drops(int64_t id, const String &room, int64_t reports, int64_t shell, const Array &kit, const Vector2 &feet,
		int64_t frame) {
	// _watch_drop: a kit report the server took since the last look
	const Array seen = kit_reports.get(id, Array());
	if (!seen.is_empty() && int_of(seen[0]) == reports && String(seen[3]) == room) return Array();
	const Variant made = HeldPresses::drop_seen(seen, reports, shell, kit, room, frame);
	if (made.get_type() != Variant::ARRAY) return Array();
	const Array answer = made;
	const Array lost = answer[0];
	for (int64_t i = 0; i < lost.size(); ++i) note(id, room, feet, int_of(lost[i]));
	if (!lost.is_empty()) UtilityFunctions::print("RETAIL_DROP_SEEN ", id, " ", room, " types=", lost);
	kit_reports[id] = answer[1];
	return lost;
}

void LootBook::forget(int64_t id) {
	loot_spots.erase(id);
	kit_seen.erase(id);
	kit_reports.erase(id);
}

} // namespace standalone
