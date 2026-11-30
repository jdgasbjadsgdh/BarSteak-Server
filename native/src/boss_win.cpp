#include "boss_win.h"

#include "callout_book.h"
#include "elite_key.h"
#include "faction_book.h"
#include "key_reward.h"
#include "kill_drops.h"
#include "mission_rewards.h"
#include "mission_score_native.h"
#include "play_rules.h"
#include "portal_book.h"
#include "room_calls.h"
#include "room_travel.h"
#include "social_route.h"
#include "world_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

using namespace godot;

namespace {

constexpr int64_t STAT_DEED = 15;
constexpr int64_t STAT_TOTALSCORE = 64;
constexpr int64_t STAT_UC = 26;
constexpr int64_t STAT_CHARSTAT = 59;
constexpr int64_t STAT_KEY = 44;
constexpr int64_t CHARSTAT_CALLOUTS = 8;
constexpr int64_t CHAT_ANNOUNCE = 3;
constexpr int64_t CHAT_ZONEANNOUNCE = 5;

String num(int64_t n) { return String::num_int64(n); }
bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool is_list(const Variant &v) { return v.get_type() == Variant::ARRAY; }
Dictionary dict(const Dictionary &d, const char *key) { return d.has(key) && is_dict(d[key]) ? Dictionary(d[key]) : Dictionary(); }
Array list(const Dictionary &d, const char *key) { return d.has(key) && is_list(d[key]) ? Array(d[key]) : Array(); }
String text_of(const Variant &v) { return v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME ? String(v) : String(); }

// GDScript's str() of a few values the script prints
String str_of(const Variant &v) { return UtilityFunctions::str(v); }

Dictionary boost(int64_t stat, int64_t val, const Variant &subtype = Variant()) {
	Dictionary b;
	b["stat"] = stat;
	b["val"] = val;
	if (subtype.get_type() != Variant::NIL) b["subtype"] = subtype;
	Dictionary d;
	d["statboost"] = b;
	return d;
}

struct Win {
	Dictionary hub, tables, ctx;
	Array actions;
	Dictionary chars; // the characters as the script's server holds them now

	Dictionary locations() const { return dict(ctx, "locations"); }
	Dictionary character(const Variant &id) const {
		const Variant c = chars.get(id, Dictionary());
		return is_dict(c) ? Dictionary(c) : Dictionary();
	}
	void save(const Variant &id, const Dictionary &character, bool create) {
		chars[id] = character;
		// as it is when saved (the callout changes the same character later)
		actions.append(Array::make(String("save_character"), id, character.duplicate(true), create));
	}
	void delta(const Variant &id, const Dictionary &d) { actions.append(Array::make(String("delta"), id, d)); }
	void chat(const Variant &id, const String &text) { actions.append(Array::make(String("chat"), id, text, false)); }
	void log(const String &line) { actions.append(Array::make(String("log"), line)); }
	// _chat_everyone: a host hands it to the hub
	void everyone(const Dictionary &entry) {
		if (Variant(ctx.get("host_mode", false)).booleanize()) {
			Dictionary event;
			event["type"] = String("chat_all");
			event["entry"] = entry;
			actions.append(Array::make(String("hub_event"), event));
			return;
		}
		// online_ids(): the hub's rooms, then those its room hosts play
		Array online = locations().keys();
		online.append_array(dict(ctx, "remote_locations").keys());
		for (int64_t i = 0; i < online.size(); ++i) actions.append(Array::make(String("entry"), online[i], entry.duplicate()));
	}
	String name(const Variant &id) const { return text_of(dict(ctx, "names").get(id, String())); }
};

String mission_key(const Dictionary &tables, const String &map_id) { return MissionScoreNative::mission_key(map_id, dict(tables, "map_mission")); }

// MissionChests.roll_keys(map_id, true, rng)
Array roll_zones(const Dictionary &tables, const String &map_id, const Ref<RandomNumberGenerator> &rng) {
	const String family = KillDrops::mission_family(map_id, dict(tables, "roll_tables"));
	const Dictionary mixes = dict(tables, "key_mix");
	const Dictionary mix = mixes.has(family) ? Dictionary(mixes[family]) : Dictionary(mixes.get("sc", Dictionary()));
	const Variant elite = WorldRules::is_elite(map_id, dict(tables, "world_missions"), dict(tables, "roll_tables"));
	const Array count = elite.booleanize() ? list(tables, "key_count_elite") : list(tables, "key_count_regular");
	const Array specs = KillDrops::roll_chest_keys(mix, count, rng, int64_t(tables.get("key_kind", (int64_t)5)));
	Array zones;
	for (int64_t i = 0; i < specs.size(); ++i) zones.append(int64_t(Dictionary(specs[i])["zone"]));
	return zones;
}

// _announce_level_uc (not pushed)
void announce_level_uc(Win &w, const Variant &id, int64_t uc, int64_t xp_after) {
	if (uc <= 0) return;
	w.delta(id, boost(STAT_UC, uc));
	w.actions.append(Array::make(String("save_now"), id));
	const Array levels = dict(w.tables, "score_tables").get("levels", Array());
	const int64_t level = MissionScoreNative::level_for(xp_after, levels);
	const int64_t total = int64_t(Dictionary(Dictionary(w.character(id).get("accountprops", Dictionary())).get("progress", Dictionary())).get("uc", (int64_t)0));
	w.chat(id, String("Level ") + num(level) + String("! +") + num(uc) + String(" UC. You have ") + num(total) + String(" UC."));
	w.log(String("RETAIL_LEVEL_UC ") + str_of(id) + String(" level=") + num(level) + String(" uc=+") + num(uc) + String(" total=") + num(total));
}

// _complete_mission: the rows each award made, or null
Variant complete_mission(Win &w) {
	const String map_id = w.ctx["map_id"];
	const String key = w.ctx["key"];
	const String mission = mission_key(w.tables, map_id);
	const int64_t zone = BossWin::completion_zone(w.tables, mission);
	if (mission.is_empty() || zone < 0) return Array();
	const Dictionary score_tables = dict(w.tables, "score_tables");
	const Dictionary zone_score = dict(score_tables, "zone_score");
	Array info;
	if (zone_score.has(zone)) info = zone_score[zone];
	else {
		const Array row = dict(w.tables, "score_missions").get(mission, Array());
		info = Array::make(row[1], row[2]);
	}
	Array entries;
	const Dictionary locations = w.locations();
	const Array ids = locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		if (text_of(locations[ids[i]]) != key || dict(w.ctx, "downed").has(ids[i]) || dict(w.ctx, "bots").has(ids[i])) continue;
		const Dictionary character = w.character(ids[i]);
		if (character.is_empty() || int64_t(Dictionary(character.get("charprops", Dictionary())).get("type", (int64_t)0)) == 0) continue;
		entries.append(Array::make(ids[i], character));
	}
	const Variant awards_v = MissionRewards::award_all(entries, mission, zone, int64_t(info[0]), int64_t(info[1]), score_tables);
	if (!is_list(awards_v)) return Variant();
	const Array awards = awards_v;
	Array out;
	for (int64_t n = 0; n < entries.size(); ++n) {
		const Variant id = Array(entries[n])[0];
		const Dictionary award = awards[n];
		const Dictionary row = award["row"];
		w.save(id, Array(entries[n])[1], false);
		w.delta(id, boost(STAT_DEED, zone));
		announce_level_uc(w, id, int64_t(award.get("level_uc", (int64_t)0)), int64_t(row["after"]));
		out.append(row);
	}
	return out;
}

// _grant_keys
void grant_keys(Win &w, const String &tally_key, const Dictionary &damage) {
	const String map_id = w.ctx["map_id"];
	const String key = w.ctx["key"];
	if (Variant(w.ctx.get("rapid", false)).booleanize()) return;
	const String base = RoomTravel::base_map(map_id); // WorldRunState.base_map, or the map before "@"
	if (WorldRules::midboss(base) || RoomTravel::is_hive_map(base)) {
		w.log(String("RETAIL_KEY_NONE ") + key + String(" midboss"));
		return;
	}
	const String mission = mission_key(w.tables, base);
	const int64_t minimum = KeyReward::minimum_damage(mission);
	Ref<RandomNumberGenerator> rng;
	rng.instantiate();
	rng->set_seed((uint64_t)int64_t(w.ctx.get("key_seed", (int64_t)0)));
	PackedStringArray names;
	Dictionary pending;
	const PackedInt64Array winners = KeyReward::winners(damage, minimum);
	for (int64_t i = 0; i < winners.size(); ++i) {
		const int64_t id = winners[i];
		if (w.character(id).is_empty()) continue;
		const Array zones = roll_zones(w.tables, map_id, rng);
		if (zones.is_empty()) continue;
		pending[id] = zones;
		const String who = w.name(id).strip_edges();
		names.append(who.is_empty() ? String("A New Spark") : who);
		w.log(String("RETAIL_KEY_REWARD ") + num(id) + String(" ") + key + String(" zones=") + str_of(zones) + String(" damage=") +
				num(int64_t(damage.get(id, (int64_t)0))));
	}
	// thrown out of this room's boss chest when it opens (_throw_chest_keys)
	Dictionary room = dict(w.hub, "room");
	room["chest_keys"] = pending;
	w.actions.append(Array::make(String("chest_keys"), key, pending));
	const String text = KeyReward::announcement(names);
	w.log(String("RETAIL_KEY_WINNERS ") + key + String(" over=") + num(minimum) + String(" ranking=") + str_of(KeyReward::ranking(damage)) +
			String(" damage=") + str_of(damage) + String(" : ") + text);
	if (text.is_empty()) return;
	const Dictionary locations = w.locations();
	const Dictionary tallies = dict(w.ctx, "tallies");
	const Array ids = locations.keys();
	Dictionary line;
	line["message"] = text;
	line["chattype"] = CHAT_ZONEANNOUNCE;
	for (int64_t i = 0; i < ids.size(); ++i) {
		const String at = text_of(locations[ids[i]]);
		if (tallies.has(at) && text_of(tallies[at]) == tally_key) w.actions.append(Array::make(String("entry"), ids[i], line.duplicate()));
	}
}

// _call_out
bool call_out(Win &w) {
	const String map_id = w.ctx["map_id"];
	const String key = w.ctx["key"];
	const String zone = BossWin::callout_zone(w.tables, map_id, text_of(w.ctx.get("mission_name", String())));
	if (zone.is_empty()) return true;
	const Dictionary tallies = dict(w.ctx, "tallies");
	Dictionary mission_damage = dict(w.hub, "mission_damage");
	const Dictionary hidden = dict(w.ctx, "hidden"), bots = dict(w.ctx, "bots"), downed = dict(w.ctx, "downed");
	const Variant asks = CalloutBook::spark_reads(mission_damage, tallies, key, w.locations(), hidden, bots, downed);
	if (!is_list(asks)) return false;
	Dictionary sparks;
	const Array a = asks;
	for (int64_t i = 0; i < a.size(); ++i)
		if (int64_t(Dictionary(w.character(a[i]).get("charprops", Dictionary())).get("type", (int64_t)0)) == 0) sparks[a[i]] = true;
	const Variant opened_v = CalloutBook::open(mission_damage, tallies, key, w.locations(), hidden, bots, downed, sparks);
	if (!is_list(opened_v)) return false;
	const Array opened = opened_v;
	if (opened.is_empty()) return true; // one a mission
	const String tally_key = opened[0];
	const Dictionary damage = opened[1];
	// its line comes first
	grant_keys(w, tally_key, damage);
	const int64_t performer = MissionRewards::callout_pick(damage, double(w.ctx.get("callout_roll", 0.0)));
	if (performer == 0) {
		const String bare = String("The ") + zone + String(" has been defeated!");
		w.log(String("RETAIL_CALLOUT ") + key + String(" performer=0 damage=") + str_of(damage) + String(" : ") + bare);
		Dictionary entry;
		entry["message"] = bare;
		entry["chattype"] = CHAT_ANNOUNCE;
		w.everyone(entry);
		return true;
	}
	const String player_name = w.name(performer);
	const Dictionary factions = dict(w.ctx, "factions");
	const Variant fkey = SocialRoute::faction_of(player_name, factions);
	const String faction_key = fkey.get_type() == Variant::NIL ? FactionBook::faction_of(factions, player_name) : String(fkey);
	const String faction = factions.has(faction_key) ? text_of(Dictionary(factions[faction_key]).get("name", String())) : String();
	String who = player_name.strip_edges();
	if (who.is_empty()) who = "A New Spark";
	if (!faction.strip_edges().is_empty()) who += String(" of ") + faction.strip_edges();
	const String text = String("The ") + zone + String(" has been defeated!  ") + who + String(" gave an impressive performance!");
	w.log(String("RETAIL_CALLOUT ") + key + String(" performer=") + num(performer) + String(" damage=") + str_of(damage) + String(" : ") + text);
	Dictionary entry;
	entry["message"] = text;
	entry["chattype"] = CHAT_ANNOUNCE;
	w.everyone(entry);
	const bool performer_downed = downed.has(performer);
	Dictionary character = w.character(performer);
	if (!character.is_empty()) {
		if (CalloutBook::performer_stats(character, performer_downed).get_type() == Variant::NIL) return false;
		w.save(performer, character, false);
	}
	if (!performer_downed) {
		w.delta(performer, boost(STAT_CHARSTAT, 1, CHARSTAT_CALLOUTS));
	}
	// the Star Cathedral's callout: an Unbound Key
	if (zone == String("Star Cathedral")) {
		const Dictionary holder = EliteKey::add_unbound(w.character(performer), 1);
		w.save(performer, holder, false);
		w.delta(performer, boost(STAT_KEY, 1, EliteKey::unbound_zone()));
		w.chat(performer, String("You got an Unbound Key for your callout (") + num(EliteKey::unbound(holder)) + String(" held)."));
		w.log(String("RETAIL_UNBOUND_KEY ") + num(performer) + String(" ") + key + String(" held ") + num(EliteKey::unbound(holder)));
	}
	return true;
}

// _close_boss_portal
void close_boss_portal(Win &w) {
	const String map_id = w.ctx["map_id"];
	const String key = w.ctx["key"];
	const int64_t instance = key.contains("#") ? key.get_slice("#", 1).to_int() : 0;
	if (instance <= 0 || !WorldRules::final_boss(map_id)) return;
	if (Variant(w.ctx.get("host_mode", false)).booleanize()) {
		Dictionary event;
		event["type"] = String("boss_portal");
		event["instance"] = instance;
		event["map"] = map_id;
		w.actions.append(Array::make(String("hub_event"), event));
	}
	Dictionary portals = dict(w.hub, "portals");
	const Variant keys = PortalBook::instance_portals(portals, instance);
	if (!is_list(keys)) return;
	const Array k = keys;
	for (int64_t i = 0; i < k.size(); ++i)
		w.actions.append_array(PlayRules::close_portal(portals, String(k[i]), "boss", Variant(w.ctx.get("gates_on", false)).booleanize(),
				int64_t(w.ctx.get("now", (int64_t)0))));
}

} // namespace

int64_t BossWin::completion_zone(const Dictionary &tables, const String &mission) {
	const Dictionary score = dict(tables, "score_tables");
	const Dictionary zones = dict(score, "zones");
	if (zones.has(mission)) return int64_t(zones[mission]);
	return int64_t(dict(score, "custom").get(mission, (int64_t)-1));
}

String BossWin::callout_zone(const Dictionary &tables, const String &map_id, const String &mission_name) {
	if (!WorldRules::final_boss(map_id)) return String();
	const String mission = mission_key(tables, map_id);
	if (!mission.is_empty()) return String(Array(dict(tables, "score_missions").get(mission, Array::make(String())))[0]);
	return RoomTravel::is_hive_map(map_id.get_slice("@", 0)) ? mission_name : String();
}

Array BossWin::roll_keys(const Dictionary &tables, const String &map_id, int64_t seed) {
	Ref<RandomNumberGenerator> rng;
	rng.instantiate();
	rng->set_seed((uint64_t)seed);
	return roll_zones(tables, map_id, rng);
}

Variant BossWin::defeated(Dictionary hub, const Dictionary &tables, const Dictionary &ctx) {
	for (const char *k : { "map_id", "key" })
		if (!ctx.has(k) || ctx[k].get_type() != Variant::STRING) return Variant();
	Win w;
	w.hub = hub;
	w.tables = tables;
	w.ctx = ctx;
	w.chars = dict(ctx, "characters").duplicate();
	if (!hub.has("room") || !is_dict(hub["room"])) hub["room"] = Dictionary();
	if (!hub.has("mission_damage") || !is_dict(hub["mission_damage"])) hub["mission_damage"] = Dictionary();
	if (!hub.has("portals") || !is_dict(hub["portals"])) hub["portals"] = Dictionary();
	const String map_id = ctx["map_id"];
	const String key = ctx["key"];
	Dictionary room = hub["room"];
	room["boss_defeated_at"] = int64_t(ctx.get("now", (int64_t)0));
	w.log(String("RETAIL_BOSS_DEFEATED ") + map_id + String(" ") + key);
	if (map_id.get_slice("@", 0) == String("derelict_run")) {
		const Dictionary locations = w.locations();
		const Array ids = locations.keys();
		for (int64_t i = 0; i < ids.size(); ++i)
			if (text_of(locations[ids[i]]) == key) w.actions.append(Array::make(String("control"), ids[i], String("derelict-complete"), String()));
	}
	const Variant completed_v = complete_mission(w);
	if (!is_list(completed_v)) return Variant();
	if (!call_out(w)) return Variant();
	close_boss_portal(w);
	const Array completed = completed_v;
	const Dictionary custom = dict(dict(tables, "score_tables"), "custom");
	for (int64_t i = 0; i < completed.size(); ++i) {
		const Dictionary done = completed[i];
		const Variant id = done["id"];
		const Variant made = RoomCalls::zone_complete(done);
		if (!is_list(made)) return Variant();
		w.delta(id, Array(made)[0]);
		// the Derelict shows its own dialog (control "derelict-complete")
		if (!custom.has(done.get("mission", String()))) w.actions.append(Array::make(String("zone_complete"), id, Array(made)[1]));
		w.log(String("RETAIL_MISSION_SCORE ") + str_of(id) + String(" ") + str_of(done["mission"]) + String(" zone=") + num(int64_t(done["zone"])) +
				String(" shell_wins=") + num(int64_t(done["previous"]) + 1) + String(" cap=") + num(int64_t(done["cap"])) + String(" gain=") +
				num(int64_t(done["gain"])) + String(" total=") + num(int64_t(done["after"])) + String(" deeds=") + num(int64_t(done["deeds"])));
	}
	return w.actions;
}

void BossWin::_bind_methods() {
	ClassDB::bind_static_method("BossWin", D_METHOD("defeated", "hub", "tables", "ctx"), &BossWin::defeated);
	ClassDB::bind_static_method("BossWin", D_METHOD("roll_keys", "tables", "map_id", "seed"), &BossWin::roll_keys);
	ClassDB::bind_static_method("BossWin", D_METHOD("callout_zone", "tables", "map_id", "mission_name"), &BossWin::callout_zone);
	ClassDB::bind_static_method("BossWin", D_METHOD("completion_zone", "tables", "mission"), &BossWin::completion_zone);
}
