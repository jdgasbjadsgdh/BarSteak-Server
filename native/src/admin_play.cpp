#include "admin_play.h"

#include "command_rules.h"
#include "death_play.h"
#include "key_depository_rules.h"
#include "room_calls.h"
#include "run_route.h"
#include "shell_fate.h"
#include "skin_shop.h"
#include "social_route.h"
#include "spots_beside.h"
#include "text_route.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>

using namespace godot;

namespace {

String num(int64_t n) { return String::num_int64(n); }
bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool is_list(const Variant &v) { return v.get_type() == Variant::ARRAY; }
bool is_text(const Variant &v) { return v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME; }
bool is_num(const Variant &v) { return v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT; }
int64_t as_int(const Variant &v) {
	if (v.get_type() == Variant::FLOAT) return int64_t(double(v));
	if (v.get_type() == Variant::BOOL) return bool(v) ? 1 : 0;
	if (is_text(v)) return String(v).to_int();
	return v.get_type() == Variant::INT ? int64_t(v) : 0;
}
bool truthy(const Variant &v) { return v.booleanize(); }
Dictionary dict(const Dictionary &d, const char *key) { return d.has(key) && is_dict(d[key]) ? Dictionary(d[key]) : Dictionary(); }
Array list(const Dictionary &d, const char *key) { return d.has(key) && is_list(d[key]) ? Array(d[key]) : Array(); }
String text_of(const Variant &v) { return is_text(v) ? String(v) : String(); }
// Godot's print of a Vector2i: "(x, y)" (Vector2i(v.round()))
String vec_i(const Vector2 &v) {
	return String("(") + num(int64_t(std::round(v.x))) + String(", ") + num(int64_t(std::round(v.y))) + String(")");
}
String ids_text(const Array &ids) {
	PackedStringArray parts;
	for (int64_t i = 0; i < ids.size(); ++i) parts.append(num(as_int(ids[i])));
	return String("[") + String(", ").join(parts) + String("]");
}

// retail_game.gd _command_word
String command_word(const String &text) { return text.strip_edges().trim_prefix("/").get_slice(" ", 0).to_lower(); }

// a room key's mission instance ("hive#3" -> 3), retail_game.gd _instance_of
int64_t instance_of(const String &key) { return key.contains("#") ? key.get_slice("#", 1).to_int() : 0; }
// whose Home a room key is ("home:5" -> 5), _room_owner
int64_t room_owner(const String &key) {
	const String base = key.get_slice("#", 0);
	return base.begins_with("home:") ? base.get_slice(":", 1).to_int() : 0;
}

struct Run {
	Dictionary books, tables, ctx;
	int64_t id = 0;
	Array actions;
	bool needs_roles = false;

	void act(const Array &a) { actions.append(a); }
	void chat(const Variant &to, const String &line, bool error = false) { act(Array::make(String("chat"), to, line, error)); }
	void log(const String &line) { act(Array::make(String("log"), line)); }

	Dictionary locations() const { return dict(ctx, "locations"); }
	Dictionary rooms() const { return dict(ctx, "rooms"); }
	Dictionary names() const { return dict(ctx, "names"); }
	Array online() const { return list(ctx, "online"); }
	Dictionary remote_locations() const { return dict(ctx, "remote_locations"); }
	bool portal_keys() const { return truthy(ctx.get("portal_keys", false)); }
	Dictionary hidden() {
		if (!is_dict(books.get("hidden", Variant()))) books["hidden"] = Dictionary();
		return books["hidden"];
	}
	Dictionary book(const char *key) {
		if (!is_dict(books.get(key, Variant()))) books[key] = Dictionary();
		return books[key];
	}
	// RetailSocial._name
	String name(const Variant &who) const { return text_of(names().get(who, String())); }
	// where `who` is ("" for nowhere)
	String location(const Variant &who) const { return text_of(locations().get(who, String())); }
	// _placed: a stand-in, in a room
	bool placed(const Variant &who) const { return dict(ctx, "placed").has(who) && rooms().has(location(who)); }
	Dictionary room(const String &key) const { return dict(rooms(), key.utf8().get_data()); }
	Vector2 feet(const Variant &who) const {
		const Variant v = dict(ctx, "feet").get(who, Vector2());
		return v.get_type() == Variant::VECTOR2 ? Vector2(v) : Vector2();
	}
	// _spots_beside(record, feet, count)
	Array spots(const String &key, const Vector2 &at, int64_t count) const {
		Dictionary record;
		record["objects"] = dict(room(key), "objects");
		const Variant got = SpotsBeside::spots_beside(record, at, count);
		if (is_list(got)) return got;
		Array out;
		for (int64_t i = 0; i < count; ++i) out.append(at);
		return out;
	}
	void travel_at(const Variant &who, const String &key, const Vector2 &at, int64_t fail_to, const String &fail_line) {
		act(Array::make(String("travel_at"), who, text_of(room(key).get("map", String())), instance_of(key), at, room_owner(key), fail_to, fail_line));
	}
};

// --- the handlers, in _run_route's order -----------------------------------

void roomlock(Run &r, const String &text) {
	const String key = r.location(r.id);
	String notice;
	if (!r.locations().has(r.id) || !r.rooms().has(key)) notice = "You are not in a room yet.";
	else {
		Dictionary locked = r.book("locked");
		const Array answer = CommandRules::roomlock_command(text, locked.has(key));
		notice = String(answer[0]);
		if (as_int(answer[1]) >= 0) {
			const bool want = as_int(answer[1]) == 1;
			if (want) locked[key] = true;
			else locked.erase(key);
			r.log(String("RETAIL_ROOMLOCK ") + num(r.id) + String(" ") + r.name(r.id) + String(" ") + key + String(" ") + (want ? "on" : "off"));
			const Dictionary at = r.locations();
			const Array everyone = at.keys();
			for (int64_t i = 0; i < everyone.size(); ++i)
				if (as_int(everyone[i]) != r.id && text_of(at[everyone[i]]) == key) r.chat(everyone[i], notice);
		}
	}
	r.chat(r.id, notice);
}

// _bot_command with no AI teammates to be had (bots stay GDScript: a bot's
// start fails, as RetailBot.start does with nothing to run it)
PackedStringArray bot_lines(Run &r, const String &text) {
	const int64_t limit = r.tables.has("bot_limit") ? as_int(r.tables["bot_limit"]) : AdminPlay::BOT_LIMIT;
	const auto list_lines = [&]() {
		return PackedStringArray({ String("No AI teammates. /bot add [count] brings Ironclad AIs into your room (up to ") + num(limit) + String(").") });
	};
	if (!truthy(r.ctx.get("shared_server", false)))
		return PackedStringArray({ String("AI teammates join a multiplayer server; this game has room for one player.") });
	const PackedStringArray words = text.strip_edges().to_lower().split(" ", false);
	const String option = words.size() > 1 ? words[1] : String("list");
	const String amount = words.size() > 2 ? words[2] : String();
	const PackedStringArray usage({ String("Usage: /bot add [count], /bot remove [count|all], /bot [list], /bot <count>, /bot off") });
	if (words.size() > 3) return usage;
	const int64_t mine = 0;
	int64_t wanted = mine;
	if ((option == String("list") || option == String("status")) && amount.is_empty()) return list_lines();
	else if ((option == String("off") || option == String("stop")) && amount.is_empty()) wanted = 0;
	else if (option == String("on") && amount.is_empty()) wanted = 1;
	else if (option == String("add")) {
		if (!amount.is_empty() && (!amount.is_valid_int() || amount.to_int() <= 0)) return usage;
		wanted = mine + (!amount.is_empty() ? amount.to_int() : 1);
	} else if (option == String("remove")) {
		if (amount.is_empty() || amount == String("all")) wanted = 0;
		else if (amount.is_valid_int() && amount.to_int() > 0) wanted = 0;
		else return usage;
	} else if (option.is_valid_int() && amount.is_empty() && option.to_int() >= 0) wanted = option.to_int();
	else return usage;
	if (wanted > limit) return PackedStringArray({ String("At most ") + num(limit) + String(" AI teammates (") + num(mine) + String(" now).") });
	if (wanted > mine && !r.placed(r.id)) return PackedStringArray({ String("Wait until you are in a room, then use /bot add.") });
	// _bot_spawn: none starts; nothing to remove
	return list_lines();
}

// the roles /map needs for `base` (ctx.roles); flags a missing one
bool roles_for(Run &r, const String &base, Array &out) {
	const Dictionary roles = dict(r.ctx, "roles");
	if (!roles.has(base)) {
		if (!r.needs_roles) {
			r.needs_roles = true;
			r.actions = Array();
			r.act(Array::make(String("need_roles"), base));
		}
		return false;
	}
	out = is_list(roles[base]) ? Array(roles[base]) : Array();
	return true;
}

// _map_destination's script reference (where the native answers null)
Dictionary map_destination_script(Run &r, const String &args, bool &ok) {
	ok = true;
	const PackedStringArray words = args.strip_edges().to_lower().split(" ", false);
	Dictionary out;
	if (words.is_empty()) {
		out["ok"] = false;
		out["message"] = "Usage: /map <map> [room]. Type /maps.";
		return out;
	}
	const String base = text_of(dict(r.tables, "map_names").get(words[0], String()));
	PackedStringArray rest;
	for (int64_t i = 1; i < words.size(); ++i) rest.append(words[i]);
	String room = String("_").join(rest);
	out["ok"] = true;
	if (base.is_empty()) {
		out["destination"] = room.is_empty() ? args.strip_edges() : words[0] + String("@") + room;
		return out;
	}
	const bool start = room == String("start") || room == String("entry") || room == String("first") || room == String("floor1") || room == String("floor_1");
	if (base == String("eschaton") || base == String("home") || base == String("hive") || base == String("hive_elite") || base == String("hulk_normal")) {
		if (room.is_empty() || room == String("boss")) out["destination"] = base;
		else {
			out["ok"] = false;
			out["message"] = words[0] + String(" has no rooms to pick. Type /maps.");
		}
		return out;
	}
	if (base == String("derelict_run") && room.is_empty()) {
		out["destination"] = base;
		return out;
	}
	if (room.is_empty() || room == String("boss")) {
		out["destination"] = RunRoute::boss_destination(base);
		return out;
	}
	if (start) {
		out["destination"] = base;
		return out;
	}
	if (base == String("sc_run") || base == String("esc_run")) {
		if (room == String("mid")) {
			out["ok"] = false;
			out["message"] = String("The Star Cathedral has four mids: /map ") + words[0] + String(" patriarch | bonesaw | hive | jump");
			return out;
		}
		room = text_of(dict(r.tables, "sc_mids").get(room, room));
	}
	Array roles;
	if (!roles_for(r, base, roles)) {
		ok = false;
		return out;
	}
	if (!roles.is_empty() && !roles.has(room)) {
		for (int64_t i = 0; i < roles.size(); ++i) {
			if (String(roles[i]).ends_with(String("_") + room)) {
				room = String(roles[i]);
				break;
			}
		}
	}
	out["destination"] = base + String("@") + room;
	return out;
}

// retail_game.gd _map_destination: false while roles are missing
bool map_destination(Run &r, const String &args, Dictionary &out) {
	const Variant named = CommandRules::map_destination(args, dict(r.tables, "map_names"), dict(r.tables, "sc_mids"));
	if (is_dict(named) && Dictionary(named).has("ok")) {
		out = named;
		return true;
	}
	if (is_dict(named)) {
		const Dictionary n = named;
		Array roles;
		if (!roles_for(r, text_of(n.get("base", String())), roles)) return false;
		const Variant answer = CommandRules::map_room(text_of(n.get("base", String())), text_of(n.get("room", String())), roles);
		if (is_dict(answer)) {
			out = answer;
			return true;
		}
	}
	bool ok = true;
	out = map_destination_script(r, args, ok);
	return ok;
}

void map_route(Run &r, const String &text) {
	Dictionary named;
	if (!map_destination(r, text.trim_prefix("/map "), named)) return;
	if (!truthy(named.get("ok", false))) {
		r.chat(r.id, text_of(named.get("message", String())), true);
		return;
	}
	String destination = text_of(named.get("destination", String()));
	// WorldRunState.map_command: a full run's room its layout lacks
	if (RunRoute::map_needs_roles(destination)) {
		Array roles;
		if (!roles_for(r, RunRoute::base_map(destination), roles)) return;
		const Dictionary trip = RunRoute::map_answer(destination, roles);
		if (!truthy(trip.get("ok", false))) {
			r.chat(r.id, text_of(trip.get("message", String())), true);
			return;
		}
		destination = text_of(trip.get("destination", destination));
	}
	// a map this server was deployed without (the Derelict graybox) is unknown
	const String base = destination.get_slice("@", 0); // WorldMissions.base_map
	const bool unbuilt = base == String("derelict_run") && !truthy(r.ctx.get("derelict_ready", false));
	const bool hub = destination == String("eschaton") || destination == String("home") || destination == String("hive") || destination == String("hive_elite");
	if (!unbuilt && (hub || list(r.tables, "missions").has(base))) {
		r.act(Array::make(String("travel"), r.id, destination));
		return;
	}
	r.chat(r.id, String("Unknown map '") + destination + String("'. Type /maps."), true);
}

// retail_game.gd _skin_command
void skin(Run &r, const String &text) {
	const PackedStringArray words = text.strip_edges().to_lower().split(" ", false);
	const Dictionary characters = dict(r.ctx, "characters");
	const Dictionary mine = is_dict(characters.get(r.id, Variant())) ? Dictionary(characters[r.id]) : Dictionary();
	const Array owned = SkinShop::owned(mine);
	PackedStringArray names;
	for (int64_t i = 0; i < owned.size(); ++i) names.append(String(owned[i]));
	const String joined = String(", ").join(names);
	if (words.size() == 1) {
		r.chat(r.id, String("Your skins: ") + (!owned.is_empty() ? joined : String("none (the EC shop sells them)")) +
				String(". /skin <name> wears one, /skin default the default look."));
		return;
	}
	const String map = words[1] == String("default") || words[1] == String("off") || words[1] == String("none") ? String() : words[1];
	const Dictionary done = SkinShop::wear(mine, map);
	const String why = text_of(done.get("why", String()));
	const bool ok = truthy(done.get("ok", false));
	String answer;
	if (ok) {
		r.act(Array::make(String("save_character"), r.id, done["character"], false));
		Dictionary delta;
		delta["statboost"] = done["boost"];
		r.act(Array::make(String("delta"), r.id, delta));
		r.act(Array::make(String("save_now"), r.id));
		answer = map.is_empty() ? String("Wearing the default look.") : String("Wearing the ") + map + String(" skin.");
	} else if (why == String("spark")) answer = "A Spark has no skin.";
	else if (why == String("unknown")) answer = String("No skin is called '") + map + String("'. Your skins: ") + (!owned.is_empty() ? joined : String("none")) + String(".");
	else if (why == String("shell")) answer = "That skin is for another shell.";
	else if (why == String("unowned")) answer = String("You don't own the ") + map + String(" skin yet: the EC shop sells it.");
	else if (why == String("worn")) answer = "You're already wearing that.";
	else if (why == String("loading")) answer = "Your character is still loading.";
	else answer = why;
	r.chat(r.id, answer, !ok);
	r.log(String("RETAIL_SKIN_WEAR ") + num(r.id) + String(" map=") + map + String(" result=") + (ok ? String("worn") : why));
}

// quick_start(id) on a multiplayer server: the player's own /quick, else the server's
bool quick_start(Run &r) {
	const bool server_quick = truthy(r.books.get("server_quick", true));
	if (r.portal_keys()) return truthy(r.book("player_quick").get(r.id, server_quick));
	return false;
}

void quick(Run &r, const String &text) {
	const Array answer = CommandRules::quick_command(text, quick_start(r));
	const String line = String(answer[1]);
	if (!truthy(answer[0])) {
		r.chat(r.id, line, true);
		return;
	}
	const bool want = truthy(answer[2]);
	r.book("player_quick")[r.id] = want;
	r.log(String("RETAIL_QUICK_PLAYER ") + (want ? "on" : "off") + String(" by ") + num(r.id));
	r.chat(r.id, line);
}

void quickserv(Run &r, const String &text) {
	const bool current = truthy(r.books.get("server_quick", true));
	const Array answer = CommandRules::quickserv_command(text, current, text_of(r.tables.get("quick_on_text", String())),
			text_of(r.tables.get("quick_off_text", String())));
	const String line = String(answer[1]);
	if (!truthy(answer[0])) {
		r.chat(r.id, line, true);
		return;
	}
	if (!truthy(answer[3])) {
		r.chat(r.id, line);
		return;
	}
	const bool want = truthy(answer[2]);
	r.books["server_quick"] = want;
	r.log(String("RETAIL_QUICK ") + (want ? "on" : "off") + String(" by ") + num(r.id));
	const Array everyone = r.online();
	for (int64_t i = 0; i < everyone.size(); ++i) r.act(Array::make(String("announce"), everyone[i], line));
}

// _revive_all (the native branch: RoomCalls)
String revive_all(Run &r) {
	const String key = r.location(r.id);
	Dictionary death = dict(r.ctx, "death");
	const Dictionary players = dict(death, "players");
	if (!r.locations().has(r.id) || !players.has(r.id) || !r.rooms().has(key)) return "You are not in a room yet.";
	const String map = text_of(r.room(key).get("map", String()));
	const int64_t instance = instance_of(key);
	const bool keys = r.portal_keys();
	const Dictionary locations = r.locations();
	Dictionary revivable;
	const Array ids = locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const int64_t other = as_int(ids[i]);
		if (other != r.id && text_of(locations[ids[i]]) == key && players.has(other) && DeathPlay::can_revive_lost(death, other, keys)) revivable[other] = true;
	}
	const Variant found = RoomCalls::fallen(r.id, key, locations, players, revivable, dict(death, "downed"));
	const Array fallen = is_list(found) ? Array(found) : Array();
	const Dictionary boss_tables = dict(r.tables, "boss_tables");
	// (downed.has(admin) or can_revive_lost(admin)) and revive(admin)
	bool self_revived = false;
	if (dict(death, "downed").has(r.id) || DeathPlay::can_revive_lost(death, r.id, keys)) {
		Dictionary rctx;
		rctx["id"] = r.id;
		rctx["portal_keys"] = keys;
		const Variant done = DeathPlay::revive(death, boss_tables, rctx);
		if (is_dict(done)) {
			const Array acts = Dictionary(done).get("actions", Array());
			for (int64_t i = 0; i < acts.size(); ++i) r.act(acts[i]);
			self_revived = truthy(Dictionary(done).get("result", false));
		}
	}
	const Vector2 at = r.feet(r.id);
	const Array spots = r.spots(key, at, fallen.size());
	const String who = r.name(r.id);
	Array moved;
	Dictionary characters = dict(death, "characters");
	for (int64_t i = 0; i < fallen.size(); ++i) {
		const int64_t id = as_int(fallen[i]);
		// _revive_lost(id, false): the arrival carries the shell back
		if (DeathPlay::can_revive_lost(death, id, keys)) {
			Dictionary character = is_dict(characters.get(id, Variant())) ? Dictionary(characters[id]).duplicate(true) : Dictionary();
			const Variant done = ShellFate::revive_lost(character);
			if (!truthy(done)) continue;
			characters[id] = character;
			r.act(Array::make(String("save_character"), id, character.duplicate(true), false));
			r.act(Array::make(String("downed"), id, false));
			if (is_dict(players.get(id, Variant()))) Dictionary(players[id]).erase("downed");
			r.log(String("RETAIL_REVIVED ") + num(id));
		}
		r.chat(id, (!who.is_empty() ? who : String("An admin")) + String(" revived you and brought you to them."));
		r.travel_at(id, key, spots[i], -1, String());
		moved.append(id);
	}
	PackedStringArray at_text;
	for (int64_t i = 0; i < moved.size(); ++i) at_text.append(vec_i(spots[i]));
	r.log(String("RETAIL_REVIVE_ALL ") + num(r.id) + String(" ") + key + String(" feet=") + vec_i(at) + String(" self=") + (self_revived ? "true" : "false") +
			String(" moved=") + ids_text(moved) + String(" at=[") + String(", ").join(at_text) + String("]"));
	(void)map;
	(void)instance;
	return RoomCalls::revive_answer(moved.size(), self_revived);
}

void stop_kill(Run &r, const String &key, const String &reason) {
	Dictionary kills = r.book("kills");
	const Dictionary record = dict(kills, key.utf8().get_data());
	const int64_t now = as_int(r.ctx.get("now", (int64_t)0));
	r.log(String("RETAIL_KILL_END ") + key + String(" ") + reason + String(" after ") + num(now - as_int(record.get("kill_started", (int64_t)0))) + String(" ms"));
	kills.erase(key);
}

// _kill_command
void kill(Run &r, bool off) {
	const String key = r.location(r.id);
	if (!r.locations().has(r.id) || !r.rooms().has(key)) {
		r.chat(r.id, "Nothing here to kill.");
		return;
	}
	if (off) {
		if (!r.book("kills").has(key)) r.chat(r.id, "/kill is not running here.");
		else {
			stop_kill(r, key, "off");
			r.chat(r.id, "/kill stopped.");
		}
		return;
	}
	const Dictionary room = r.room(key);
	const bool keep = truthy(room.get("in_mission", false)) && !truthy(room.get("boss_defeated", false));
	// the strike, its log line and CommandRules.kill_line's answer: the hub's
	r.act(Array::make(String("kill"), r.id, key, keep, true));
	if (keep) {
		Dictionary record;
		record["kill_by"] = r.id;
		record["kill_started"] = as_int(r.ctx.get("now", (int64_t)0));
		r.book("kills")[key] = record;
	}
}

void scboss(Run &r, const String &rest) {
	const String key = r.location(r.id);
	const Dictionary fights = dict(r.ctx, "sc_boss");
	if (!fights.has(key) || !r.rooms().has(key)) {
		r.chat(r.id, "/scboss works in the Star Cathedral run's boss room once its fight has begun.");
		return;
	}
	const Variant answer = CommandRules::scboss(fights[key], rest, text_of(r.tables.get("scboss_usage", String())));
	if (!is_list(answer) || Array(answer).size() < 3) {
		r.chat(r.id, String());
		return;
	}
	const Array a = answer;
	if (!String(a[1]).is_empty()) {
		r.act(Array::make(String("scboss_skip"), key, String(a[1])));
		r.log(String("RETAIL_SCBOSS by ") + num(r.id) + String(" in ") + key + String(" to ") + String(a[1]) + String(" from ") + String(a[2]));
	}
	r.chat(r.id, String(a[0]));
}

void spawn_toaster(Run &r) {
	if (!r.placed(r.id)) {
		r.chat(r.id, "You are not in a room yet.", true);
		return;
	}
	r.act(Array::make(String("spawn_dispenser"), r.id,
			String("A Toaster dispenser is here for everyone in this room: a Spark that uses it becomes a Toaster (once each)."),
			String("No clear floor near enough for a dispenser here.")));
}

void hub_only(Run &r, const String &word) {
	const Dictionary done = AdminPlay::cathedral(dict(r.ctx, "depository"), word);
	const bool ok = truthy(done["ok"]);
	const String event = text_of(done.get("event", String()));
	if (word == String("closesc") && ok) r.act(Array::make(String("closesc"), r.id, done["until"]));
	if (!event.is_empty()) {
		const Dictionary dep = dict(r.ctx, "depository");
		const double now_s = double(dep.get("now_s", 0.0));
		const double until = double(done.get("until", 0.0));
		r.log(String("RETAIL_OPENSC by ") + num(r.id) + String(" ") + event + String(" open ") + num(int64_t(std::max(0.0, std::ceil(until - now_s)))) + String(" s"));
		r.act(Array::make(String("opensc"), r.id, event));
	}
	r.chat(r.id, text_of(done["line"]), !ok);
	r.log(String("RETAIL_CATHEDRAL_REMOTE ") + num(r.id) + String(" /") + word + String(" ok=") + (ok ? "true" : "false"));
}

void players_route(Run &r) {
	const Variant lines = CommandRules::players_lines(r.id, truthy(r.ctx.get("admin", false)), list(r.ctx, "stats_rows"), r.hidden(), r.remote_locations());
	if (lines.get_type() != Variant::PACKED_STRING_ARRAY) return;
	const PackedStringArray l = lines;
	for (int64_t i = 0; i < l.size(); ++i) r.chat(r.id, l[i]);
}

// --- the teleports (_teleport_command, native branch) ------------------------

void teleport_remote(Run &r, const Variant &mover, const Variant &anchor, int64_t fail_to, const String &fail_line) {
	r.act(Array::make(String("teleport_remote"), mover, anchor, fail_to, fail_line));
}

void tpall(Run &r) {
	const Dictionary remote = r.remote_locations();
	if (!r.placed(r.id) && !remote.has(r.id)) {
		r.chat(r.id, "You are still loading.", true);
		return;
	}
	const Array everyone = r.online();
	Dictionary placed;
	for (int64_t i = 0; i < everyone.size(); ++i)
		if (r.placed(everyone[i])) placed[as_int(everyone[i])] = true;
	const Variant found = RoomCalls::tpall_movers(r.id, everyone, placed, remote);
	const Array movers = is_list(found) ? Array(found) : Array();
	r.chat(r.id, RoomCalls::tpall_line(movers.size()));
	for (int64_t i = 0; i < movers.size(); ++i) r.chat(movers[i], r.name(r.id) + String(" brought you to them."));
	Array local;
	for (int64_t i = 0; i < movers.size(); ++i)
		if (r.placed(r.id) && r.placed(movers[i])) local.append(movers[i]);
	if (!local.is_empty()) {
		const String key = r.location(r.id);
		const Array spots = r.spots(key, r.feet(r.id), local.size());
		for (int64_t i = 0; i < local.size(); ++i) r.travel_at(local[i], key, spots[i], -1, String());
	}
	for (int64_t i = 0; i < movers.size(); ++i)
		if (!local.has(movers[i])) teleport_remote(r, movers[i], r.id, -1, String());
	const String where = r.locations().has(r.id) ? r.location(r.id) : text_of(remote.get(r.id, String()));
	r.log(String("RETAIL_TPALL ") + num(r.id) + String(" ") + where + String(" moved=") + ids_text(movers) + String(" here=") + ids_text(local));
}

void invisible(Run &r, const String &arg) {
	Dictionary hidden = r.hidden();
	const Array answer = CommandRules::invisible_command(arg, hidden.has(r.id));
	const String line = String(answer[1]);
	if (!truthy(answer[0])) {
		r.chat(r.id, line, true);
		return;
	}
	const bool on = truthy(answer[2]);
	if (on) hidden[r.id] = true;
	else hidden.erase(r.id);
	r.act(Array::make(String("hidden"), r.id, on));
	r.log(String("RETAIL_HIDDEN ") + num(r.id) + String(" ") + (on ? "true" : "false"));
	if (truthy(r.ctx.get("host_mode", false))) {
		Dictionary event;
		event["type"] = "hidden";
		event["id"] = r.id;
		event["on"] = on;
		r.act(Array::make(String("hub_event"), event));
	}
	r.chat(r.id, line);
}

// true when the line was a teleport (handled)
bool teleport(Run &r, const String &text) {
	const Array words = CommandRules::teleport_words(text);
	switch (as_int(words[0])) {
		case 0: return false;
		case 1: tpall(r); return true;
		case 2: invisible(r, String(words[2])); return true;
		default: break;
	}
	const String command = String(words[1]);
	const String who = String(words[2]);
	Dictionary names_online;
	const Array everyone = r.online();
	for (int64_t i = 0; i < everyone.size(); ++i) names_online[everyone[i]] = r.name(everyone[i]);
	const int64_t other = !who.is_empty() ? SocialRoute::online(who, names_online) : -1;
	const bool known = other >= 0 && other != r.id;
	const Dictionary remote = r.remote_locations();
	const Dictionary plan = CommandRules::teleport_plan(command, who, r.id, other, truthy(r.ctx.get("hosts", false)), remote.has(r.id), remote.has(other),
			r.placed(r.id), r.placed(other), known ? r.name(r.id) : String(), known ? r.name(other) : String());
	const String line = text_of(plan["line"]);
	const int64_t move = as_int(plan["move"]);
	if (move == 0) {
		r.chat(r.id, line, true);
		return true;
	}
	r.chat(r.id, line);
	if (command != String("/tp")) r.chat(other, text_of(plan["told"]));
	const int64_t mover = as_int(plan["mover"]), anchor = as_int(plan["anchor"]);
	if (move == 2) {
		teleport_remote(r, mover, anchor, r.id, text_of(plan["fail"]));
		return true;
	}
	// _teleport(mover, anchor)
	const String key = r.location(anchor);
	const Vector2 spot = r.spots(key, r.feet(anchor), 1)[0];
	r.travel_at(mover, key, spot, r.id, text_of(plan["fail"]));
	r.log(String("RETAIL_TELEPORT ") + num(mover) + String(" to ") + num(anchor) + String(" ") + key + String(" at=") + vec_i(spot));
	return true;
}

void route(Run &r, const String &text, const String &which) {
	if (which == String("roomlock")) roomlock(r, text);
	else if (which == String("bot")) {
		const PackedStringArray lines = bot_lines(r, text);
		for (int64_t i = 0; i < lines.size(); ++i) r.chat(r.id, lines[i]);
	} else if (which == String("map")) map_route(r, text);
	else if (which == String("maps")) {
		const Array lines = list(r.tables, "maps_help");
		for (int64_t i = 0; i < lines.size(); ++i) r.chat(r.id, text_of(lines[i]));
	} else if (which == String("lobby")) r.act(Array::make(String("travel"), r.id, String("eschaton")));
	else if (which == String("home")) r.act(Array::make(String("travel"), r.id, String("home")));
	else if (which == String("skin")) skin(r, text);
	else if (which == String("quick")) quick(r, text);
	else if (which == String("quickserv")) quickserv(r, text);
	else if (which == String("revive_all")) r.chat(r.id, revive_all(r));
	else if (which == String("kill") || which == String("kill_off")) kill(r, text.strip_edges().to_lower() == String("/kill off"));
	else if (which == String("scboss")) scboss(r, text.strip_edges().substr(7));
	else if (which == String("spawn_toaster")) spawn_toaster(r);
	else if (which == String("hub_only")) hub_only(r, command_word(text));
	else if (which == String("players")) players_route(r);
	else r.act(Array::make(String("commands"), r.id, text));
}

bool ctx_ok(const Dictionary &ctx) { return ctx.has("id") && is_num(ctx["id"]); }

} // namespace

Variant AdminPlay::run_text(Dictionary books, const Dictionary &tables, const Dictionary &ctx, const String &text) {
	if (!ctx_ok(ctx)) return Variant();
	Run r;
	r.books = books;
	r.tables = tables;
	r.ctx = ctx;
	r.id = as_int(ctx["id"]);
	const String denied = text_of(ctx.get("denied", String()));
	if (!denied.is_empty()) {
		r.chat(r.id, denied, true);
		return r.actions;
	}
	const Array hub_only = list(tables, "hub_only");
	const bool remote = r.remote_locations().has(r.id) || truthy(ctx.get("remote", false));
	String which = TextRoute::run_route(text, r.portal_keys(), remote, hub_only, false);
	if (which == String("teleport")) {
		if (teleport(r, text)) return r.actions;
		which = TextRoute::run_route(text, r.portal_keys(), remote, hub_only, true);
	}
	route(r, text, which);
	return r.actions;
}

Variant AdminPlay::kill_tick(Dictionary books, const Dictionary &ctx) {
	Run r;
	r.books = books;
	r.ctx = ctx;
	Array out;
	const int64_t now = as_int(ctx.get("now", (int64_t)0));
	if (now - as_int(books.get("kill_checked", (int64_t)0)) < KILL_EVERY_MS) return out;
	books["kill_checked"] = now;
	Dictionary kills = r.book("kills");
	const Dictionary locations = r.locations();
	// retail_game.gd iterates its rooms (a closed room's record is gone)
	const Array keys = r.rooms().keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const String key = keys[i];
		if (!kills.has(key)) continue;
		Dictionary record = dict(kills, key.utf8().get_data()).duplicate();
		if (truthy(dict(r.rooms(), key.utf8().get_data()).get("boss_defeated", false))) record["boss_defeated_at"] = true;
		const Variant due = CommandRules::kill_repeat(record, key, locations, now);
		if (!is_list(due) || Array(due).is_empty()) continue;
		const Array d = due;
		if (String(d[1]).is_empty()) r.act(Array::make(String("kill"), d[0], key, false, false));
		else stop_kill(r, key, String(d[1]));
	}
	return r.actions;
}

bool AdminPlay::room_locked(const Dictionary &books, const String &key) {
	return dict(books, "locked").has(key);
}

void AdminPlay::room_closed(Dictionary books, const String &key) {
	if (is_dict(books.get("locked", Variant()))) Dictionary(books["locked"]).erase(key);
	if (is_dict(books.get("kills", Variant()))) Dictionary(books["kills"]).erase(key);
}

Dictionary AdminPlay::cathedral(const Dictionary &depository, const String &word) {
	const bool always_open = truthy(depository.get("always_open", false));
	const bool shared = truthy(depository.get("shared", false));
	const Variant until = depository.get("until", 0.0);
	const double now_s = double(depository.get("now_s", 0.0));
	const bool open = KeyDepositoryRules::sc_open(shared, always_open, until, now_s);
	Dictionary out;
	out["ok"] = true;
	out["event"] = String();
	out["until"] = Variant();
	if (word == String("closesc")) {
		if (always_open) {
			out["ok"] = false;
			out["line"] = "The Star Cathedral is always open here.";
			return out;
		}
		const Variant shut = KeyDepositoryRules::shut(true, always_open, shared, open);
		if (shut.get_type() == Variant::BOOL) {
			out["ok"] = false;
			out["line"] = "The Star Cathedral is not open.";
			return out;
		}
		out["until"] = shut;
		out["line"] = "The Star Cathedral is shut; its pillars are empty and take keys again.";
		return out;
	}
	if (open) {
		const int64_t left = KeyDepositoryRules::sc_seconds_left(shared, always_open, until, now_s);
		out["line"] = String("The Star Cathedral is already open") + (left >= 0 ? String(" (") + num(left) + String(" s more)") : String()) + String(".");
		return out;
	}
	const Variant counts = depository.has("counts") ? Variant(Dictionary(depository["counts"]).duplicate(true)) : Variant();
	const Array done = KeyDepositoryRules::fill_all(open, shared, counts, now_s);
	const String event = done.size() > 0 ? text_of(done[0]) : String();
	if (event.is_empty()) {
		out["ok"] = false;
		out["line"] = "The Star Cathedral cannot be opened from here.";
		return out;
	}
	out["event"] = event;
	if (done.size() > 1) out["until"] = done[1];
	const int64_t minutes = int64_t(double(as_int(KeyDepositoryRules::tables().get("sc_open_seconds", (int64_t)1200))) / 60.0);
	out["line"] = String("Every key pillar is full: the Star Cathedral is open for ") + num(minutes) + String(" minutes.");
	return out;
}

bool AdminPlay::tables_ok(const Dictionary &tables) {
	return is_dict(tables.get("map_names", Variant())) && is_dict(tables.get("sc_mids", Variant())) && is_list(tables.get("maps_help", Variant())) &&
			is_list(tables.get("missions", Variant())) && is_list(tables.get("hub_only", Variant()));
}

Dictionary AdminPlay::books() {
	Dictionary out;
	out["locked"] = Dictionary();
	out["kills"] = Dictionary();
	out["kill_checked"] = (int64_t)0;
	out["hidden"] = Dictionary();
	out["player_quick"] = Dictionary();
	out["server_quick"] = true;
	return out;
}

void AdminPlay::_bind_methods() {
	ClassDB::bind_static_method("AdminPlay", D_METHOD("run_text", "books", "tables", "ctx", "text"), &AdminPlay::run_text);
	ClassDB::bind_static_method("AdminPlay", D_METHOD("kill_tick", "books", "ctx"), &AdminPlay::kill_tick);
	ClassDB::bind_static_method("AdminPlay", D_METHOD("room_locked", "books", "key"), &AdminPlay::room_locked);
	ClassDB::bind_static_method("AdminPlay", D_METHOD("room_closed", "books", "key"), &AdminPlay::room_closed);
	ClassDB::bind_static_method("AdminPlay", D_METHOD("cathedral", "depository", "word"), &AdminPlay::cathedral);
	ClassDB::bind_static_method("AdminPlay", D_METHOD("tables_ok", "tables"), &AdminPlay::tables_ok);
	ClassDB::bind_static_method("AdminPlay", D_METHOD("books"), &AdminPlay::books);
}
