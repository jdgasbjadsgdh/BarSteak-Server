#include "hive_room.hpp"


#include <capture_rows.h>
#include <coop_book.h>
#include <hp_object_cap.h>
#include <player_pose.h>
#include <run_objects.h>
#include <run_rows.h>
#include <shot_rows.h>
#include <travel_doc.h>
#include <world_json.h>
#include <world_room_data.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <unordered_set>
#include <utility>

using namespace godot;

namespace standalone {
namespace {

Dictionary tables;
constexpr int64_t art_base = CaptureRows::ART_BASE;
constexpr int64_t hurt_base = CaptureRows::HURTBOX_BASE;
constexpr int64_t interact_base = CaptureRows::INTERACT_BASE;
constexpr int64_t terrain_base = 5000000;
constexpr int64_t shield_reason = 3; // WorldObject.REASON_SHIELD
constexpr const char *clip_names[] = {
	"hive/body", "hive/vines", "hive/mouth", "hive/mouth/fire", "hive/bullet", "hive/bullet/pop",
	"hive/shard", "hive/shard/pop", "hive/residue/appear", "hive/residue", "hive/residue/fade",
};

Dictionary row(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary out;
	for (const auto &field : fields) out[field.first] = field.second;
	return out;
}

int64_t mp(double px) { return int64_t(std::llround(px * 512.0)); }

Vector2 point(const Array &xy) {
	return Vector2(real_t(double(xy[0])), real_t(double(xy[1])));
}

Rect2 rectangle(const Array &xywh) {
	return Rect2(real_t(double(xywh[0])), real_t(double(xywh[1])),
		real_t(double(xywh[2])), real_t(double(xywh[3])));
}

std::vector<Rect2> rects(const Array &rows) {
	std::vector<Rect2> out;
	for (int64_t i = 0; i < rows.size(); ++i) out.push_back(rectangle(rows[i]));
	return out;
}

Dictionary clip(const Dictionary &definition, hive::Clip which) {
	return Dictionary(definition["clips"])[clip_names[size_t(which)]];
}

Dictionary animation(const Dictionary &desc, double ms) {
	const auto duration = int64_t(desc["time"]);
	const auto elapsed = int64_t(std::max(0.0, ms));
	const bool loop = desc["loop"];
	return row({{"animid", desc["animid"]}, {"time", duration},
		{"pos", loop ? elapsed % duration : std::min(elapsed, duration - 1)}, {"loop", loop}});
}

Dictionary animate_row(Dictionary result, double age) {
	Dictionary props = Dictionary(result["animprops"]).duplicate();
	const int64_t duration = props["time"];
	props["pos"] = int64_t(age) % duration;
	result["animprops"] = props;
	return result;
}

Dictionary ensure_book(Dictionary record, const char *key) {
	if (!record.has(key)) record[key] = Dictionary();
	return record[key];
}

} // namespace

bool HiveRoom::hosts(const String &map, const String &role) {
	return (map == "hive" || map == "hive_elite") && (role == "entry" || role == "mid");
}

bool HiveRoom::load_data(const String &path, std::string *error) {
	const std::string name = path.bs_utf8();
	std::ifstream file(name, std::ios::binary);
	if (!file) {
		if (error) *error = "cannot read " + name;
		return false;
	}
	const std::string bytes((std::istreambuf_iterator<char>(file)), {});
	const Variant parsed = WorldRoomData::ints(WorldJson::parse_utf8(bytes.data(), bytes.size(), error));
	if (parsed.get_type() != Variant::DICTIONARY) return false;
	const Dictionary data = parsed;
	for (const char *key : {"rows", "boss", "clips", "solids", "ledges", "ledge_art", "exit", "spawn", "pvid", "receiver", "next_id", "data"}) {
		if (data.has(key)) continue;
		if (error) *error = name + ": missing " + key;
		return false;
	}
	const Dictionary clips = data["clips"];
	for (const char *key : clip_names) {
		const Dictionary descriptor = clips.get(key, Dictionary());
		if (int64_t(descriptor.get("time", 0)) > 0) continue;
		if (error) *error = name + ": missing BPB clip duration for " + key;
		return false;
	}
	tables = data;
	return true;
}

bool HiveRoom::data_loaded() { return !tables.is_empty(); }

bool HiveRoom::open(const String &id, int64_t run_seed, const String &role, std::string *error) {
	if (!hosts(id, role) || !data_loaded()) {
		if (error) *error = "Hive arena map, role, or fixture is unavailable";
		return false;
	}

	map = id;
	seed = run_seed;
	definition = tables;
	hive::Fight::Durations durations{};
	for (size_t i = 0; i < durations.size(); ++i) durations[i] = int(clip(definition, hive::Clip(i))["time"]);
	fight = std::make_unique<hive::Fight>(id == "hive_elite", rects(definition["solids"]),
		rects(definition["ledges"]), durations);
	receiver_id = int64_t(tables["receiver"]);
	receiver_last = receiver_max = fight->hp();
	receiver_revision = 0;
	next_id = int64_t(tables["next_id"]);
	mouth_ids.fill(0);
	const Array boss = tables["boss"];
	for (int i = 0; i < 6; ++i) mouth_ids[i * 2] = int64_t(Array(boss[i + 1])[0]) - art_base;

	ms = exit_ms = 0;
	exit_id = 0;
	player_feet = Array();
	notes = Array();
	effects = Array();
	shot_ids.clear();
	exit_armed = Dictionary();
	retail_record = row({{"key", map}, {"data", tables["data"]}, {"tally", map},
		{"objects", Dictionary()}, {"targets", Dictionary()}, {"walkins", Dictionary()}});
	objects_store = RunObjects::make_store(true);
	Array solids;
	const Array solid_rows = tables["solids"];
	for (int64_t i = 0; i < solid_rows.size(); ++i) solids.append(rectangle(solid_rows[i]));
	objects_store["terrain"] = row({{"solids", solids}, {"ledges", Array()}});
	const Dictionary base = Array(boss[0])[1];
	Dictionary objects = objects_store["objects"];
	objects[receiver_id] = base.duplicate(true);
	sync_store();
	return true;
}

Vector2 HiveRoom::spawn_feet(const String &) const { return point(definition["spawn"]); }
String HiveRoom::art_pvid() const { return definition["pvid"]; }

Dictionary HiveRoom::player_row(int64_t id, const String &name, const Dictionary &state) {
	const Dictionary pose = PlayerPose::pose(state, 512);
	const Vector2 feet = pose.get("feet", Vector2());
	const Vector2 size = pose.get("size", Vector2(15, 35));
	const int64_t hp = pose.get("health", int64_t(150));
	return row({{"objid", id}, {"worldid", int64_t(2)}, {"name", name},
		{"box", Rect2(feet - Vector2(size.x * real_t(0.5), size.y), size)}, {"hp", hp},
		{"targetable", hp > 0 && !bool(state.get("hidden", false))}});
}

void HiveRoom::sync_store() {
	Dictionary terrain = objects_store["terrain"];
	Array ledges;
	for (const Rect2 &platform : fight->platforms()) ledges.append(platform);
	terrain["ledges"] = ledges;
	Dictionary live = objects_store["objects"];
	if (fight->alive()) {
		Dictionary props = live[receiver_id];
		props["hitpoints"] = fight->hp();
		// PlayRules' credit owns 'credited_at'; the fight owns the true HP.
		Dictionary metas = objects_store["meta"];
		if (!metas.has(receiver_id)) metas[receiver_id] = Dictionary();
		Dictionary meta = metas[receiver_id];
		meta["encounter_hp"] = fight->hp();
	} else {
		live.erase(receiver_id);
	}
}

void HiveRoom::frame(const Array &players, double dt) {
	ms += dt * 1000.0;
	std::vector<hive::Player> targets;
	Array shields;
	player_feet = Array();
	const Dictionary exit = definition["exit"];
	const Rect2 exit_box = rectangle(exit["box"]);
	for (int64_t i = 0; i < players.size(); ++i) {
		const Dictionary player = players[i];
		const Rect2 box = player["box"];
		const Vector2 feet = box.position + Vector2(box.size.x * real_t(0.5), box.size.y);
		player_feet.append(feet);
		const bool targetable = player.get("targetable", true);
		targets.push_back({feet, box.size.y, targetable});
		if (targetable) shields.append_array(player.get("shield_rects", Array()));
		// USER-REPORTED 2026-11-10: walk out without using a prompt. The
		// target arms once the player's reported box is clear of the door.
		if (exit_id == 0) continue;
		const int64_t id = player["objid"];
		if (!exit_box.intersects(box)) exit_armed[id] = true;
		else if (exit_armed.has(id)) {
			exit_armed.erase(id);
			notes.append(row({{"kind", "leave"}, {"player", id}}));
		}
	}
	fight->advance_art(dt);
	fight->step(dt, targets, shields);
	if (!fight->alive()) exit_ms += dt * 1000.0;
	sync_store();
}

void HiveRoom::damage(int64_t id, int64_t dealt, int64_t) {
	if (id != receiver_id || !fight->alive()) return;
	fight->hit(dealt);
	if (!fight->alive()) {
		// Room._on_hive_died drops a midboss chest at the boss's centre
		// (RunChests uses the recorded spot first, if the map has one).
		notes.append(row({{"kind", "victory"}, {"chest_feet", fight->boss_box().get_center()},
			{"midboss", true}, {"name", map == "hive_elite" ? "Elite Hive" : "Hive"}}));
	}
	sync_store();
}

void HiveRoom::destroyed(int64_t id, int64_t reason) {
	if (reason != shield_reason) return;
	for (const auto &entry : shot_ids) {
		if (id != ShotRows::BASE + ShotRows::PER_NODE * entry.second.body) continue;
		fight->end_shield(entry.first);
		return;
	}
}

void HiveRoom::interact(int64_t, int64_t) {
	// The HiveExitPortal publishes interact 0. Walking into it is the use.
}

int64_t HiveRoom::publications() const {
	return int64_t(retail_record.get("pub_seq", 0));
}

Dictionary HiveRoom::create_world(int64_t id, const Vector2 &spawn, bool quick, int64_t population) {
	retail_record.erase("own_credit");
	Array feet = player_feet.duplicate();
	feet.append(spawn);
	Dictionary out = rows(population, clock(), feet);
	retail_record["objects"] = out;
	const Dictionary props = TravelDoc::world_props(map, seed, definition["data"], 5000);
	return TravelDoc::create_world(id, retail_record, out, spawn, props, quick);
}

Dictionary HiveRoom::publish(int64_t population, int64_t now_ms) {
	Dictionary out = rows(population, now_ms < 0 ? clock() : now_ms, player_feet);
	retail_record["objects"] = out;
	return out;
}

Dictionary HiveRoom::rows(int64_t population, int64_t now, const Array &feet) {
	retail_record["pub_seq"] = publications() + 1;
	const Dictionary pools = retail_record.get("damage_pools", Dictionary());
	retail_record["damage_pools"] = Dictionary();
	if (population > 1 && !bool(retail_record.get("coop", false))) CoopBook::start(retail_record);
	if (bool(retail_record.get("coop", false))) CoopBook::begin(retail_record, now, int64_t(retail_record.get("coop_low", -2)));

	Dictionary out;
	const Array static_rows = definition["rows"];
	const Array ledge_art = definition["ledge_art"];
	const int64_t first_ledge = terrain_base + Array(definition["solids"]).size();
	for (int64_t i = 0; i < static_rows.size(); ++i) {
		const Array pair = static_rows[i];
		const auto id = int64_t(pair[0]);
		Dictionary props = Dictionary(pair[1]).duplicate();
		if (props.has("animprops")) props = animate_row(props, ms);
		if (id >= first_ledge && id < first_ledge + int64_t(fight->platforms().size())) {
			props["ymp"] = mp(fight->platforms()[size_t(id - first_ledge)].position.y);
		} else if (id >= art_base && id < hurt_base) {
			for (int64_t p = 0; p < ledge_art.size(); ++p) {
				const Array ledge = ledge_art[p];
				if (id != int64_t(ledge[0])) continue;
				const auto base = point(ledge[1]);
				props["ymp"] = mp(base.y + fight->platform_offset(size_t(p)));
				break;
			}
		}
		if (id == art_base + 1 && retail_record.has("spawn")) out[1999999] = retail_record["spawn"];
		out[id] = props;
	}
	if (fight->alive()) boss_rows(out, pools, now, feet);
	shot_rows(out);
	if (!fight->alive()) {
		const Dictionary exit = definition["exit"];
		if (exit_id == 0) exit_id = next_id++;
		const Array exit_rows = exit["rows"];
		for (int64_t i = 0; i < exit_rows.size(); ++i) {
			const Array pair = exit_rows[i];
			const int64_t local = pair[0];
			Dictionary props = Dictionary(pair[1]).duplicate();
			if (props.has("animprops")) props = animate_row(props, exit_ms);
			out[local + exit_id - 1] = props;
		}
	}
	RunRows::finish_books(retail_record, out, Vector2());
	if (bool(retail_record.get("coop", false))) CoopBook::end(retail_record, out, Vector2());
	HpObjectCap::cap(out, HpObjectCap::BUDGET);
	return out;
}

void HiveRoom::boss_rows(Dictionary out, const Dictionary &pools, int64_t now, const Array &feet) {
	const Array base = definition["boss"];
	Dictionary hp = Dictionary(Array(base[0])[1]).duplicate();
	const int64_t health = fight->hp();
	if (health <= 1) {
		// retail_game.gd _gate: a hurtbox at its stage floor accepts
		// overkill at a revisioned 1/2 HP value until the stage refills.
		Dictionary entry = pools.get(receiver_id, Dictionary());
		if (entry.is_empty() || int64_t(entry["low"]) < int64_t(entry["base"])) {
			const int64_t value = int64_t(entry.get("base", 0)) == 1 ? 2 : 1;
			const int64_t revision = int64_t(retail_record.get("gate_revision", 0)) + 1;
			retail_record["gate_revision"] = revision;
			entry = row({{"gate", true}, {"base", value}, {"low", value}, {"revision", revision},
				{"seq", publications()}, {"max", 1 + revision}});
		}
		Dictionary current_pools = retail_record["damage_pools"];
		current_pools[receiver_id] = entry;
		hp["hitpoints"] = entry["base"];
		hp["maxhitpoints"] = entry["max"];
	} else {
		if (health > receiver_last) {
			++receiver_revision;
			receiver_max = health;
		}
		receiver_last = health;
		receiver_max = std::max(receiver_max, health);
		int64_t value = health;
		if (bool(retail_record.get("coop", false))) {
			const Variant cooped = CoopBook::value_core(retail_record, receiver_id, health, now, now, nullptr);
			if (cooped.get_type() != Variant::NIL) value = int64_t(cooped);
		} else {
			Dictionary own = ensure_book(retail_record, "own_credit");
			if (own.has(receiver_id)) {
				const Array credit = own[receiver_id];
				if (health == int64_t(credit[1])) value += int64_t(credit[0]);
				else own.erase(receiver_id);
			}
		}
		hp["maxhitpoints"] = receiver_max + receiver_revision;
		hp["hitpoints"] = std::min(value, receiver_max + receiver_revision);
	}
	out[receiver_id] = hp;
	const Array touches = Array::make(Array::make(fight->boss_box(), int64_t(30)));
	const Variant near = ShotRows::touch_boxes(touches, feet, 480);
	if (near.get_type() == Variant::ARRAY) ShotRows::box_rows(receiver_id - hurt_base, near, out);

	const auto &mouths = fight->mouths();
	const auto &firing = fight->mouths_firing();
	Dictionary flashes = ensure_book(retail_record, "sprite_flash");
	for (int i = 0; i < 8; ++i) {
		const Array pair = base[i + 1];
		Dictionary art = Dictionary(pair[1]).duplicate();
		const hive::Animation *state;
		int64_t id = pair[0];
		if (i < 6) {
			const size_t index = size_t(i * 2 + int(firing[size_t(i)]));
			if (!mouth_ids[index]) mouth_ids[index] = next_id++;
			id = art_base + mouth_ids[index];
			state = &mouths[index];
			if (firing[size_t(i)]) art["z"] = int64_t(-10);
		} else state = i == 6 ? &fight->body() : &fight->vines();
		art["animprops"] = animation(clip(definition, state->clip), state->ms);
		const Array previous = flashes.get(id, Array::make(0.0, int64_t(0)));
		const double flash = fight->flash();
		const int64_t serial = int64_t(previous[1]) + int64_t(flash > double(previous[0]) + 0.05);
		flashes[id] = Array::make(flash, serial);
		art["armor"] = int64_t(0xF1000000) + ((receiver_id - hurt_base) << 8) + (serial & 255) - (int64_t(1) << 32);
		out[id] = art;
	}
}

void HiveRoom::shot_rows(Dictionary out) {
	std::unordered_set<uint64_t> present;
	for (const hive::Shot &shot : fight->shots()) {
		if (shot.removed) continue;
		present.insert(shot.serial);
		auto &ids = shot_ids[shot.serial];
		if (!ids.body) ids.body = next_id++;
		const int64_t damage = shot.damage(fight->scale());
		const int64_t remove = shot.held || (damage > 0 && shot.kind != hive::Shot::Kind::residue) ? 3 : 0;
		ShotRows::box_rows(ids.body, Array::make(Array::make(shot.hitbox(), damage, remove)), out);
		if (shot.held) continue;
		if (!ids.art) ids.art = next_id++;
		const Dictionary desc = clip(definition, shot.art.clip);
		const Vector2 offset = point(desc["offset"]);
		const real_t angle = shot.velocity.angle();
		const Vector2 x = Vector2::from_angle(angle), y(-x.y, x.x);
		const Vector2 at = (x * offset.x + y * offset.y) + shot.position;
		const Array orient = CaptureRows::sprite_orientation(x, y, 1.0, ids.rotates, false);
		ids.rotates = ids.rotates || bool(orient[1]);
		Dictionary art = row({{"xmp", mp(at.x)}, {"ymp", mp(at.y)}, {"wmp", int64_t(0)},
			{"hmp", int64_t(0)}, {"vid", desc["vid"]}, {"boundsworld", false}, {"decorate", false},
			{"z", int64_t(-29)}, {"animprops", animation(desc, shot.art.ms)}});
		art.merge(orient[0]);
		out[art_base + ids.art] = art;
	}
	for (auto it = shot_ids.begin(); it != shot_ids.end();) {
		if (present.count(it->first)) ++it;
		else it = shot_ids.erase(it);
	}
}

Array HiveRoom::take_notes() { return std::exchange(notes, Array()); }
Array HiveRoom::take_effects() { return std::exchange(effects, Array()); }
Dictionary HiveRoom::take_removed_reasons() {
	Dictionary removed = objects_store["removed_reasons"];
	objects_store["removed_reasons"] = Dictionary();
	return removed;
}

} // namespace standalone
