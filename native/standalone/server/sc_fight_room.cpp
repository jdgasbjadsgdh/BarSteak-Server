#include "sc_fight_room.hpp"

#include "hive_room.hpp"
#include "data/world_data.hpp"

#include <capture_rows.h>
#include <client_anim_rules.h>
#include <coop_book.h>
#include <hp_object_cap.h>
#include <publish_fixups.h>
#include <run_objects.h>
#include <run_rows.h>
#include <shot_rows.h>
#include <travel_doc.h>
#include <world_json.h>
#include <world_room_data.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <utility>

using namespace godot;

namespace standalone {
namespace {

Dictionary definitions, pattern_bank;
constexpr int64_t art_first = CaptureRows::ART_BASE;
constexpr int64_t hurt_first = CaptureRows::HURTBOX_BASE;
constexpr int64_t press_first = CaptureRows::INTERACT_BASE;

Dictionary row(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary out;
	for (const auto &field : fields) out[field.first] = field.second;
	return out;
}

int64_t mp(double p) { return int64_t(std::llround(p * 512)); }
Vector2 point(const Array &a) { return Vector2(double(a[0]), double(a[1])); }
Rect2 box(const Array &a) { return Rect2(double(a[0]), double(a[1]), double(a[2]), double(a[3])); }

Dictionary dims(const Rect2 &r) {
	return row({{"xmp", mp(r.position.x)}, {"ymp", mp(r.position.y)}, {"wmp", mp(r.size.x)}, {"hmp", mp(r.size.y)}});
}

Dictionary book(Dictionary record, const char *key) {
	if (!record.has(key)) record[key] = Dictionary();
	return record[key];
}

const char *platform_clip(float width) {
	if (width >= 736) return "scboss/ledge";
	if (width >= 368) return "scboss/ledge/half";
	if (width >= 48) return "scboss/fragment/48";
	if (width >= 32) return "scboss/fragment/32";
	return "scboss/fragment/16";
}

const Vector2 head_art_at((590.3f + (46.0f + 149.5f * .5f)), 1084.25);
const Vector2 eyes_from_head[] = {{-41.5, -266.5}, {38.5, -266.5}, {-24.5, -164.5}, {21.5, -164.5}};

} // namespace

bool ScFightRoom::hosts(const String &map, const String &role) {
	return (map == "sc" || map == "sc_boss_elite") && (role == "entry" || role == "boss");
}

bool ScFightRoom::load_data(const String &path, std::string *error) {
	std::ifstream input(path.bs_utf8(), std::ios::binary);
	if (!input) {
		if (error) *error = "cannot read the Cathedral arena fixture";
		return false;
	}
	const std::string bytes((std::istreambuf_iterator<char>(input)), {});
	const Variant parsed = WorldRoomData::ints(WorldJson::parse_utf8(bytes.data(), bytes.size(), error));
	if (parsed.get_type() != Variant::DICTIONARY) return false;
	const Dictionary all = parsed;
	const Variant bank = bs::data::WorldData::load("sc_reference", "patterns");
	if (!all.has("sc") || !all.has("sc_boss_elite") || bank.get_type() != Variant::DICTIONARY) {
		if (error) *error = "Cathedral arena rows or existing sc_reference patterns are unavailable";
		return false;
	}
	definitions = all;
	pattern_bank = bank;
	return true;
}

bool ScFightRoom::data_loaded() { return !definitions.is_empty(); }

bool ScFightRoom::open(const String &id, int64_t value, const String &role, std::string *error) {
	if (!hosts(id, role) || !data_loaded()) {
		if (error) *error = "Cathedral arena map, role, or data is unavailable";
		return false;
	}
	map = id;
	seed = value;
	definition = definitions[id];
	clips = definition["clips"];
	templates = definition["templates"];
	next_id = definition["next_id"];
	geometry_next = definition["geometry_next"];
	head_id = hurt_first + int64_t(definition["receiver"]);
	platform_links = {{1, {0, int64_t(definition["ledge_art"]), geometry_next - 1, false}}};
	actor_links.clear();
	health.clear();
	exit = 0;
	ms = 0;
	won_at = -1;
	notes = Array();
	player_feet = Array();
	previous_pools = Dictionary();
	fight = std::make_unique<sc_arena::Arena>(id == "sc_boss_elite", uint64_t(seed),
		pattern_bank, clips, definition["head_boxes"]);
	retail_record = row({{"key", map}, {"data", definition["data"]}, {"tally", map},
		{"objects", Dictionary()}, {"targets", Dictionary()}, {"walkins", Dictionary()}});
	objects_store = RunObjects::make_store(true);
	sync_terrain();
	return true;
}

Vector2 ScFightRoom::spawn_feet(const String &) const { return point(definition["spawn"]); }
String ScFightRoom::art_pvid() const { return definition["pvid"]; }
int64_t ScFightRoom::clock() const { return int64_t(ms); }
int64_t ScFightRoom::publications() const { return int64_t(retail_record.get("pub_seq", 0)); }

Dictionary ScFightRoom::player_row(int64_t id, const String &name, const Dictionary &state) {
	return HiveRoom::player_row(id, name, state);
}

void ScFightRoom::sync_terrain() {
	Array solid, ledges;
	const Array initial = definition["walls"];
	for (int64_t i = 0; i < initial.size(); ++i) solid.append(box(initial[i]));
	for (const auto &piece : fight->platforms.pieces()) (piece.one_way ? ledges : solid).append(piece.box());
	objects_store["terrain"] = row({{"solids", solid}, {"ledges", ledges}});
}

void ScFightRoom::frame(const Array &players, double dt) {
	ms += dt * 1000;
	player_feet = Array();
	std::vector<sc_arena::Target> targets;
	Array shields;
	for (int64_t i = 0; i < players.size(); ++i) {
		const Dictionary p = players[i];
		const Rect2 q = p["box"];
		const Vector2 feet(q.get_center().x, q.get_end().y);
		const bool targetable = p.get("targetable", true);
		player_feet.append(feet);
		targets.push_back({feet, targetable});
		if (targetable) shields.append_array(p.get("shield_rects", Array()));
	}
	fight->frame(dt, targets, shields);
	sync_terrain();
}

int64_t ScFightRoom::head_hp() const {
	const int phase = fight->phase.number();
	return phase == 0 || fight->complete() ? 0 :
		std::max<int64_t>(0, fight->phase.hp_for(phase) - fight->phase.damage());
}

void ScFightRoom::damage(int64_t id, int64_t dealt, int64_t) {
	if (id == head_id && !fight->complete()) {
		fight->hit_head(dealt);
		RunObjects::set_props(objects_store, id, row({{"hitpoints", head_hp()}}));
		if (!fight->complete()) return;
		won_at = ms;
		// Room._on_sc_finished: portal + 96 px, if RunChests has no
		// recorded boss chest spot for this map.
		notes.append(row({{"kind", "victory"}, {"chest_feet", Vector2(811.5f, 1120)},
			{"name", fight->elite ? "Elite Star Cathedral" : "Star Cathedral"}}));
		return;
	}
	for (const auto &entry : actor_links) {
		if (id == hurt_first + entry.second.receiver && entry.second.receiver) {
			if (const auto hp = fight->hit_actor(entry.first, dealt)) {
				RunObjects::set_props(objects_store, id, row({{"hitpoints", std::max<int64_t>(0, *hp)}}));
			}
			return;
		}
	}
}

void ScFightRoom::destroyed(int64_t id, int64_t reason) {
	if (reason == 2 && id != head_id) {
		damage(id, 0x7fffffff, 0);
		return;
	}
	if (reason != 3) return;
	for (auto &shot : fight->shots) {
		const auto link = actor_links.find(shot.serial);
		if (link == actor_links.end() || !link->second.receiver) continue;
		if (id == ShotRows::BASE + link->second.receiver * ShotRows::PER_NODE) shot.end_shield();
	}
}

void ScFightRoom::interact(int64_t id, int64_t player) {
	if (exit != 0 && id == press_first + exit) notes.append(row({{"kind", "leave"}, {"player", player}}));
}

Array ScFightRoom::take_notes() { return std::exchange(notes, Array()); }
Dictionary ScFightRoom::take_removed_reasons() {
	Dictionary result = objects_store["removed_reasons"];
	objects_store["removed_reasons"] = Dictionary();
	return result;
}

Dictionary ScFightRoom::create_world(int64_t id, const Vector2 &at, bool quick, int64_t population) {
	retail_record.erase("own_credit");
	Array feet = player_feet.duplicate();
	feet.append(at);
	Dictionary out = rows(population, clock(), feet);
	retail_record["objects"] = out;
	const Dictionary props = TravelDoc::world_props(map, seed, definition["data"], int64_t(definition["invultime"]));
	return TravelDoc::create_world(id, retail_record, out, at, props, quick);
}

Dictionary ScFightRoom::publish(int64_t population, int64_t now_ms) {
	Dictionary out = rows(population, now_ms < 0 ? clock() : now_ms, player_feet);
	retail_record["objects"] = out;
	return out;
}

Dictionary ScFightRoom::rows(int64_t population, int64_t now, const Array &feet) {
	retail_record["pub_seq"] = publications() + 1;
	previous_pools = retail_record.get("damage_pools", Dictionary());
	retail_record["damage_pools"] = Dictionary();
	if (population > 1 && !bool(retail_record.get("coop", false))) CoopBook::start(retail_record);
	const bool coop = retail_record.get("coop", false);
	if (coop) CoopBook::begin(retail_record, now, int64_t(retail_record.get("coop_low", -2)));

	Dictionary out;
	const Array initial = definition["prefix"];
	for (int64_t i = 0; i < initial.size(); ++i) {
		const Array pair = initial[i];
		if (int64_t(pair[0]) == 5 && retail_record.has("spawn")) out[1999999] = retail_record["spawn"];
		out[int64_t(pair[0])] = pair[1];
	}
	book(objects_store, "objects").clear();
	terrain_rows(out);
	art_row(out, int64_t(definition["body_art"]), Vector2(712, 1858), 0, fight->body);
	actor_rows(out, feet);
	head_rows(out, feet);
	if (fight->complete()) {
		const Dictionary template_exit = definition["exit"];
		if (exit == 0) exit = next_id++;
		const Array rows = template_exit["rows"];
		for (int64_t i = 0; i < rows.size(); ++i) {
			const Array pair = rows[i];
			const int64_t id = int64_t(pair[0]) + exit - 1;
			Dictionary props = Dictionary(pair[1]).duplicate(true);
			if (props.has("animprops")) {
				Dictionary anim = props["animprops"];
				anim["pos"] = int64_t(ms - won_at) % int64_t(anim["time"]);
			} else {
				book(retail_record, "targets")[id] = row({{"box", box(template_exit["box"])}, {"destination", "eschaton"}});
			}
			out[id] = props;
		}
		next_id = std::max(next_id, exit + rows.size());
	}
	RunRows::finish_books(retail_record, out, box(definition["bounds"]).position);
	PublishFixups::sc_native_art(out, templates,
		Array::make("vid", "animprops", "z", "facing", "rotate", "shapetype", "drawmods"),
		Array::make("scboss.bossbody", "scboss.eye", "scboss.summonsb", "scboss.srledge",
			"scboss.lrledge", "scboss.sfragment", "scboss.mfragment", "scboss.lfragment"), true);
	RunRows::hit_sounds(out, row({{"scboss.summons", "sc.wraith"}, {"scboss.hopper", "sc.vermin"}}),
		Array::make("scboss.summons", "scboss.hopper"));
	if (coop) CoopBook::end(retail_record, out, box(definition["bounds"]).position);
	HpObjectCap::cap(out, HpObjectCap::BUDGET);
	return out;
}

void ScFightRoom::terrain_rows(Dictionary out) {
	// SCPlatforms' pieces and particles share the same insertion order.
	const auto &pieces = fight->platforms.pieces();
	const auto &particles = fight->platforms.particles();
	for (size_t i = 0, j = 0; i < pieces.size() || j < particles.size();) {
		if (j < particles.size() && (i == pieces.size() || particles[j].serial < pieces[i].serial)) {
			const auto &p = particles[j++];
			auto &link = platform_links[p.serial];
			if (!link.art) link.art = next_id++;
			const String key = "scboss/particle";
			const Dictionary clip = clips[key];
			art_row(out, link.art, p.position + Vector2(2, 2) + point(clip["offset"]), -2,
				{key, fight->platform_art[p.serial]});
			continue;
		}
		const auto &p = pieces[i++];
		auto &link = platform_links[p.serial];
		if (!link.geometry) link.geometry = geometry_next++;
		if (!link.art) link.art = next_id++;
		// CollisionShape2D's transform is at the centre of its body.
		const Vector2 half = p.size * .5f;
		Dictionary shape = dims(Rect2((p.position + half) - half, p.size));
		const int64_t type = p.one_way ? 2 : 1;
		shape.merge(row({{"shapetype", int64_t(0)}, {"terraintype", type}, {"blocktype", type},
			{"draw", true}, {"decorate", false}, {"boundsworld", true}}));
		out[link.geometry] = shape;
		art_row(out, link.art, p.position + Vector2(p.size.x * .5f, p.size.y), -2,
			{platform_clip(p.size.x), fight->platform_art[p.serial]});
	}
}

void ScFightRoom::actor_rows(Dictionary out, const Array &feet) {
	struct Item { uint64_t id; int kind; size_t index; };
	std::vector<Item> order;
	for (size_t i = 0; i < fight->squids.size(); ++i) order.push_back({fight->squids[i].serial, 0, i});
	for (size_t i = 0; i < fight->hoppers.size(); ++i) order.push_back({fight->hoppers[i].serial, 1, i});
	for (size_t i = 0; i < fight->shots.size(); ++i) order.push_back({fight->shots[i].serial, 2, i});
	for (size_t i = 0; i < fight->vortices.size(); ++i) order.push_back({fight->vortices[i].serial, 3, i});
	for (size_t i = 0; i < fight->blasts.size(); ++i) order.push_back({fight->blasts[i].serial, 4, i});
	std::sort(order.begin(), order.end(), [](const Item &a, const Item &b) { return a.id < b.id; });
	auto touch = [&](int64_t id, Rect2 at, int damage) {
		if (damage <= 0) return;
		const Array hits = Array::make(Array::make(at, int64_t(damage)));
		ShotRows::box_rows(id, ShotRows::touch_boxes(hits, feet, 480), out);
	};
	for (const auto &item : order) {
		auto &link = actor_links[item.id];
		if (item.kind == 2) {
			shot_row(out, fight->shots[item.index]);
			continue;
		}
		if (item.kind == 3) {
			const auto &v = fight->vortices[item.index];
			if (!link.art) link.art = next_id++;
			const Dictionary clip = clips[v.art.key];
			art_row(out, link.art, v.position + (Vector2(24, 24) + point(clip["offset"])), -7, v.art);
			continue;
		}
		if (item.kind == 4) {
			const auto &v = fight->blasts[item.index];
			const Array hits = Array::make(Array::make(Rect2(v.position, Vector2(64,64)), int64_t(30)));
			const Array boxes = ShotRows::touch_boxes(hits, feet, 480);
			if (!boxes.is_empty() && !link.receiver) link.receiver = next_id++;
			if (!boxes.is_empty()) ShotRows::box_rows(link.receiver, boxes, out);
			if (!link.art) link.art = next_id++;
			const Dictionary clip = clips[v.art.key];
			art_row(out, link.art, v.position + (Vector2(32, 32) + point(clip["offset"])), 0, v.art);
			continue;
		}
		if (!link.receiver) link.receiver = next_id++;
		if (!link.art) link.art = next_id++;
		const int64_t id = hurt_first + link.receiver;
		if (item.kind == 0) {
			const auto &s = fight->squids[item.index];
			if (s.removed()) continue;
			if (s.state == sc_arena::Squid::State::alive && s.hp > 0) receiver(out, id, s.box(), s.hp, "scboss.summons", false);
			touch(link.receiver, s.box(), s.contact_damage());
			const Dictionary c = clips[s.state == sc_arena::Squid::State::marker ? "scboss/squid/marker" : "scboss/squid"];
			art_row(out, link.art, s.position + (Vector2(24, 24) + point(c["offset"])),
				-4, s.art, link.receiver, s.flash());
		} else {
			const auto &h = fight->hoppers[item.index];
			if (h.removed()) continue;
			if (!h.dying) receiver(out, id, h.box(), h.hp, "scboss.hopper", false);
			touch(link.receiver, h.box(), h.contact_damage());
			art_row(out, link.art, h.position + Vector2(8, 32), -5, h.art, link.receiver, h.flash(), h.facing);
		}
	}
}

void ScFightRoom::head_rows(Dictionary out, const Array &feet) {
	const int64_t link = head_id - hurt_first;
	if (!fight->complete()) {
		const int64_t hp = head_hp();
		receiver(out, head_id, fight->head_box(), hp, "scboss.bosshead", hp <= 1, fight->elite ? 75 : 50);
		Array hits;
		for (const Rect2 &r : fight->touches()) hits.append(Array::make(r, int64_t(fight->elite ? 50 : 40)));
		ShotRows::box_rows(link, ShotRows::touch_boxes(hits, feet, 480), out);
	}
	art_row(out, int64_t(definition["head_art"]), head_art_at, -1, fight->head, link, fight->flash());
	if (!fight->complete()) {
		const Array ids = definition["eye_art"];
		for (size_t i = 0; i < fight->eyes.size(); ++i) {
			art_row(out, int64_t(ids[int64_t(i)]), head_art_at + eyes_from_head[i], -1, fight->eyes[i], link);
		}
	}
}

Dictionary ScFightRoom::receiver(Dictionary out, int64_t id, Rect2 at, int64_t hp, const String &vid,
		bool gated, int64_t armor) {
	Dictionary props = dims(at);
	props.merge(row({{"draw", false}, {"ownertype", int64_t(2)}, {"removetype", int64_t(0)},
		{"boundsworld", false}, {"invulnerable", false}, {"vid", vid}}));
	if (armor > 0) props["armor"] = armor;
	if (gated) {
		Dictionary gate = previous_pools.get(id, Dictionary());
		if (gate.is_empty() || int64_t(gate["low"]) < int64_t(gate["base"])) {
			const int64_t revision = int64_t(retail_record.get("gate_revision", 0)) + 1;
			const int64_t base = int64_t(gate.get("base", 0)) == 1 ? 2 : 1;
			retail_record["gate_revision"] = revision;
			gate = row({{"gate", true}, {"base", base}, {"low", base}, {"revision", revision},
				{"seq", publications()}, {"max", 1 + revision}});
		}
		book(retail_record, "damage_pools")[id] = gate;
		props["hitpoints"] = gate["base"];
		props["maxhitpoints"] = gate["max"];
	} else {
		auto &state = health.try_emplace(id, Health{hp, hp}).first->second;
		if (hp > state.last) {
			++state.revision;
			state.max = hp;
		}
		state.last = hp;
		state.max = std::max(hp, state.max);
		int64_t visible = hp;
		if (bool(retail_record.get("coop", false))) {
			const Variant coop = CoopBook::value_core(retail_record, id, hp, clock(), clock(), nullptr);
			if (coop.get_type() != Variant::NIL) visible = int64_t(coop);
		} else {
			Dictionary own = book(retail_record, "own_credit");
			if (own.has(id)) {
				const Array credit = own[id];
				if (hp == int64_t(credit[1])) visible += int64_t(credit[0]);
				else own.erase(id);
			}
		}
		props["maxhitpoints"] = state.max + state.revision;
		props["hitpoints"] = std::min(visible, state.max + state.revision);
	}
	out[id] = props;
	Dictionary live = props.duplicate();
	live["hitpoints"] = hp;
	book(objects_store, "objects")[id] = live;
	Dictionary meta = book(objects_store, "meta");
	if (!meta.has(id)) meta[id] = Dictionary();
	Dictionary m = meta[id];
	m["encounter_hp"] = hp;
	return props;
}

void ScFightRoom::art_row(Dictionary out, int64_t id, Vector2 at, int64_t z, const sc_arena::ActorArt &state,
		int64_t link, double flash, double facing, double angle, bool *rotates, bool seek, int64_t override_state) {
	if (state.key.is_empty()) return;
	const Dictionary clip = clips.get(state.key, Dictionary());
	const Array states = clip.get("states", Array());
	const int64_t index = override_state < 0 ? int64_t(clip.get("animid", 0)) : override_state;
	if (index < 0 || index >= states.size()) return;
	const int64_t duration = int64_t(Array(states[index])[5]);
	if (duration <= 0) return;
	const Vector2 x = Vector2::from_angle(real_t(angle));
	Dictionary entry = row({{"id", id}, {"at", at}, {"anim", clip["vid"]}, {"set", "scboss"},
		{"duration", duration}, {"position", state.ms}, {"loop", clip["loop"]}, {"playing", !seek},
		{"state", index}, {"z", -z}, {"x_axis", x}, {"y_axis", Vector2(-x.y, x.x)}, {"facing", facing},
		{"turns", rotates && *rotates}, {"hat", false}, {"variants", Array()}});
	if (link) entry["receiver"] = row({{"iid", link}, {"link", link}, {"level", flash}, {"vid", clip["vid"]}});
	const Dictionary context = row({{"attack", false}, {"old_form", false}, {"shot_z", -29}, {"hat_z", 0}});
	const Variant made = CaptureRows::sprite_row(entry, context, retail_record, out);
	if (rotates && made.get_type() == Variant::ARRAY && bool(Array(made)[2])) *rotates = true;
}

void ScFightRoom::shot_row(Dictionary out, const sc_arena::Shot &shot) {
	if (shot.removed) return;
	auto &link = actor_links[shot.serial];
	if (!link.receiver) link.receiver = next_id++;
	const int64_t removal = shot.shieldable() ? 3 : 0;
	ShotRows::box_rows(link.receiver, Array::make(Array::make(shot.box(), int64_t(shot.damage()), removal)), out);
	if (shot.held) return;
	if (!link.art) link.art = next_id++;
	const String key = shot.clip();
	const Dictionary clip = clips[key];
	const Array states = clip["states"];
	double age = (shot.age - shot.pose_at) * 1000;
	int64_t index = clip["animid"];
	const bool seek = shot.kind != sc_arena::ShotKind::scream && shot.kind != sc_arena::ShotKind::bits;
	if (seek) {
		const double anim_time = std::max(1.0, double(shot.anim.get("time", 1)));
		const double elapsed = std::max(0.0, (shot.age - shot.animation_at) * 1000) + double(shot.anim.get("pos", 0));
		if (!shot.anim.is_empty() && (elapsed < anim_time || bool(shot.anim.get("loop", false)))) {
			index = int64_t(shot.anim.get("animid", shot.pose));
			if (index >= 0 && index < states.size())
				age = std::fmod(elapsed, anim_time) * double(Array(states[index])[5]) / anim_time;
		} else {
			Dictionary fallback;
			const Array pairs = definition.get("pose_fallback", Array());
			for (int64_t i = 0; i < pairs.size(); ++i) {
				const Array pair = pairs[i];
				fallback[int64_t(pair[0])] = pair[1];
			}
			const Variant chosen = ClientAnimRules::for_pose(states, ClientAnimRules::full_pose(shot.pose, shot.facing), 0,
				age, link.art, fallback);
			if (chosen.get_type() == Variant::ARRAY) {
				const Array result = chosen;
				const int64_t selected = result[0];
				index = std::max<int64_t>(0, selected);
				age = double(result[1]);
				if (selected >= 0 && selected < states.size()) {
					const double duration = Array(states[selected])[5];
					if (duration > 0) age = std::fmod(age, duration);
				}
			}
		}
	} else {
		// The deployed bits BPB has only state 0. On landing, Godot's
		// attempted switch to state 4 leaves this playback clock running.
		age = shot.art_ms;
	}
	const int facing = (shot.facing % 360 + 360) % 360;
	const double mirror = !shot.rotate && facing >= 91 && facing <= 269 ? -1 : 1;
	const double rotation = shot.rotate ? shot.facing * (3.14159265358979323846 / 180) : 0;
	const Vector2 at = shot.position + Vector2(shot.size.x * .5f, shot.size.y * (shot.rotate ? .5f : 1.0f));
	art_row(out, link.art, at, -29, {key, seek ? double(int64_t(age)) : age},
		0, 0, mirror, rotation, &link.rotates, seek, index);
}

} // namespace standalone
