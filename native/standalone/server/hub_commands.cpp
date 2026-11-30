// The standalone hub's slash commands behind the rights (hub_commands.hpp):
// retail_game.gd run_text and _run_route, line for line where the answer is
// the script's own; the rest come back as actions.

#include "hub_commands.hpp"

#include "command_rules.h"
#include "skin_shop.h"
#include "social_route.h"
#include "text_route.h"

using namespace godot;

namespace standalone {

namespace {

Array make(std::initializer_list<Variant> items) {
	Array a;
	for (const Variant &v : items) a.append(v);
	return a;
}

Array chat(int64_t id, const String &text, bool error = false) {
	return make({ "chat", id, text, error });
}

Variant table(const char *key) {
	return HubRights::tables().get(key, Variant());
}

String command_word(const String &text) {
	return text.strip_edges().trim_prefix("/").get_slice(" ", 0).to_lower();
}

struct Result {
	bool ok = true;
	Array messages, actions;
	String route;
	Dictionary done() const {
		Dictionary out;
		out["ok"] = ok;
		out["messages"] = messages;
		out["route"] = route;
		out["actions"] = actions;
		return out;
	}
	// server.send_chat(id, line, error) and the result's message
	void say(int64_t id, const String &line, bool error = false) {
		actions.append(chat(id, line, error));
		messages.append(line);
	}
};

// WorldRunState._map_command_script: a run's room the run lacks
Dictionary map_command(const String &destination, const CommandContext &ctx) {
	Dictionary ok;
	ok["ok"] = true;
	ok["destination"] = destination;
	const String base = destination.get_slice("@", 0);
	if (!Array(table("runs")).has(base) || destination.get_slice_count("@") < 2) return ok;
	const String role = destination.get_slice("@", 1);
	const Array roles = ctx.roles_for ? ctx.roles_for(base) : Array();
	if (roles.is_empty() || roles.has(role)) return ok;
	PackedStringArray names;
	for (int64_t i = 0; i < roles.size(); ++i) names.push_back(String(roles[i]));
	Dictionary refused;
	refused["ok"] = false;
	refused["message"] = base + " has no room '" + role + "'. Its rooms: " + String(", ").join(names) + ".";
	return refused;
}

void map_route(Result &r, const RightsClient &c, const String &text, const CommandContext &ctx) {
	const String args = text.trim_prefix("/map ");
	const Variant named_v = CommandRules::map_destination(args, table("map_names"), table("sc_mids"));
	Dictionary named = named_v.get_type() == Variant::DICTIONARY ? Dictionary(named_v) : Dictionary();
	if (!named.has("ok")) {
		const String base = named.get("base", "");
		const Variant room = CommandRules::map_room(base, named.get("room", ""), ctx.roles_for ? ctx.roles_for(base) : Array());
		named = room.get_type() == Variant::DICTIONARY ? Dictionary(room) : Dictionary();
	}
	if (!bool(named.get("ok", false))) {
		r.ok = false;
		r.say(c.id, named.get("message", ""), true);
		return;
	}
	String destination = named.get("destination", "");
	const Dictionary trip = map_command(destination, ctx);
	if (!bool(trip.get("ok", false))) {
		r.ok = false;
		r.say(c.id, trip.get("message", ""), true);
		return;
	}
	destination = trip["destination"];
	const String base = destination.get_slice("@", 0);
	const bool unbuilt = base == "derelict_run" && !bool(table("derelict_ready"));
	const bool hub = destination == "eschaton" || destination == "home" || destination == "hive" || destination == "hive_elite";
	if (!unbuilt && (hub || Array(table("missions")).has(base))) {
		r.actions.append(make({ "travel", c.id, destination }));
		return;
	}
	r.ok = false;
	r.say(c.id, "Unknown map '" + destination + "'. Type /maps.", true);
}

void skin_route(Result &r, const RightsClient &c, const String &text, const CommandContext &ctx) {
	const PackedStringArray words = text.strip_edges().to_lower().split(" ", false);
	const Array owned = SkinShop::owned(ctx.character);
	PackedStringArray owned_names;
	for (int64_t i = 0; i < owned.size(); ++i) owned_names.push_back(String(owned[i]));
	const String listing = String(", ").join(owned_names);
	if (words.size() == 1) {
		r.say(c.id, "Your skins: " + (!owned.is_empty() ? listing : String("none (the EC shop sells them)")) +
				". /skin <name> wears one, /skin default the default look.");
		return;
	}
	const String map = (words[1] == "default" || words[1] == "off" || words[1] == "none") ? String() : words[1];
	const Dictionary done = SkinShop::wear(ctx.character, map);
	const String why = done.get("why", "");
	String answer;
	const bool ok = bool(done.get("ok", false));
	if (ok) {
		r.actions.append(make({ "save_character", c.id, done["character"], false }));
		Dictionary delta;
		delta["statboost"] = done["boost"];
		r.actions.append(make({ "delta", c.id, delta }));
		r.actions.append(make({ "save_now", c.id }));
		answer = map.is_empty() ? String("Wearing the default look.") : "Wearing the " + map + " skin.";
	} else if (why == "spark") answer = "A Spark has no skin.";
	else if (why == "unknown") answer = "No skin is called '" + map + "'. Your skins: " + (!owned.is_empty() ? listing : String("none")) + ".";
	else if (why == "shell") answer = "That skin is for another shell.";
	else if (why == "unowned") answer = "You don't own the " + map + " skin yet: the EC shop sells it.";
	else if (why == "worn") answer = "You're already wearing that.";
	else if (why == "loading") answer = "Your character is still loading.";
	else answer = why;
	r.ok = ok;
	r.say(c.id, answer, !ok);
	r.actions.append(make({ "log", "RETAIL_SKIN_WEAR " + String::num_int64(c.id) + " map=" + map + " result=" + (ok ? String("worn") : why) }));
}

// _teleport_command: {} when the line is none of these (false)
bool teleport_route(Result &r, const HubRights &rights, const RightsClient &c, const String &text, const CommandContext &ctx) {
	const Array words = CommandRules::teleport_words(text);
	const int64_t kind = words[0];
	if (kind == 0) return false;
	r.route = "teleport";
	if (kind == 1) {
		// _tpall: the hub (RoomCalls.tpall_movers, the lines, the moves)
		const bool placed = ctx.placed && ctx.placed(c.id);
		if (!placed) {
			r.ok = false;
			r.say(c.id, "You are still loading.", true);
			return true;
		}
		r.actions.append(make({ "tpall", c.id }));
		return true;
	}
	if (kind == 2) {
		const Array answer = CommandRules::invisible_command(words[2], ctx.hidden.has(c.id));
		const String line = answer[1];
		if (!bool(answer[0])) {
			r.ok = false;
			r.say(c.id, line, true);
			return true;
		}
		r.actions.append(make({ "hidden", c.id, bool(answer[2]) }));
		r.say(c.id, line);
		return true;
	}
	const String command = words[1];
	const String who = words[2];
	Dictionary names;
	for (const RightsClient &o : ctx.denied.online) names[o.id] = o.name;
	const int64_t other = !who.is_empty() ? SocialRoute::online(who, names) : int64_t(-1);
	const bool known = other >= 0 && other != c.id;
	const String other_name = known ? String(names[other]) : String();
	const bool placed_id = ctx.placed && ctx.placed(c.id), placed_other = other >= 0 && ctx.placed && ctx.placed(other);
	const Dictionary plan = CommandRules::teleport_plan(command, who, c.id, other, false, false, false, placed_id, placed_other,
			known ? c.name : String(), other_name);
	const String line = plan.get("line", "");
	if (int64_t(plan.get("move", 0)) == 0) {
		r.ok = false;
		r.say(c.id, line, true);
		return true;
	}
	r.say(c.id, line);
	if (command != "/tp") r.actions.append(chat(other, plan.get("told", "")));
	// the hub moves the mover beside the anchor (_teleport); if it cannot:
	// plan "fail" to the caller as an error, ok false
	r.actions.append(make({ "teleport", plan.get("mover", 0), plan.get("anchor", 0), plan.get("fail", ""), c.id }));
	return true;
}

} // namespace

bool HubCommands::quick_start(const CommandContext &ctx, int64_t id) {
	return bool(ctx.player_quick.get(id, ctx.server_quick));
}

Dictionary HubCommands::run(const HubRights &rights, const RightsClient &c, const String &text, const CommandContext &ctx) {
	Result r;
	const String denied = rights.command_denied(c, text, ctx.denied);
	if (!denied.is_empty()) {
		r.ok = false;
		r.route = "denied";
		r.say(c.id, denied, true);
		return r.done();
	}
	const Array hub_only = table("hub_only");
	String route = TextRoute::run_route(text, ctx.portal_keys, false, hub_only, false);
	if (route == "teleport") {
		if (teleport_route(r, rights, c, text, ctx)) return r.done();
		route = TextRoute::run_route(text, ctx.portal_keys, false, hub_only, true);
	}
	r.route = route;
	if (route == "roomlock") {
		if (!ctx.in_room) {
			r.say(c.id, "You are not in a room yet.");
			return r.done();
		}
		const Array answer = CommandRules::roomlock_command(text, ctx.denied.room_locked);
		const String notice = answer[0];
		const int64_t change = answer[1];
		if (change >= 0) {
			r.actions.append(make({ "room_lock", c.id, change == 1 }));
			r.actions.append(make({ "log", "RETAIL_ROOMLOCK " + String::num_int64(c.id) + " " + c.name + " <room> " + (change == 1 ? "on" : "off") }));
			for (int64_t other : ctx.room_others) r.actions.append(chat(other, notice));
		}
		r.say(c.id, notice);
	} else if (route == "bot") {
		r.say(c.id, "AI teammates need this server's native library rebuilt (RetailBot).");
	} else if (route == "map") {
		map_route(r, c, text, ctx);
	} else if (route == "maps") {
		const Array lines = table("maps_help");
		for (int64_t i = 0; i < lines.size(); ++i) r.say(c.id, lines[i]);
	} else if (route == "lobby") {
		r.actions.append(make({ "travel", c.id, "eschaton" }));
	} else if (route == "home") {
		r.actions.append(make({ "travel", c.id, "home" }));
	} else if (route == "skin") {
		skin_route(r, c, text, ctx);
	} else if (route == "quick") {
		const Array answer = CommandRules::quick_command(text, quick_start(ctx, c.id));
		const String line = answer[1];
		if (!bool(answer[0])) {
			r.ok = false;
			r.say(c.id, line, true);
		} else {
			r.actions.append(make({ "player_quick", c.id, bool(answer[2]) }));
			r.actions.append(make({ "log", "RETAIL_QUICK_PLAYER " + String(bool(answer[2]) ? "on" : "off") + " by " + String::num_int64(c.id) }));
			r.say(c.id, line);
		}
	} else if (route == "quickserv") {
		const Array answer = CommandRules::quickserv_command(text, ctx.server_quick, table("quick_on_text"), table("quick_off_text"));
		const String line = answer[1];
		if (!bool(answer[0])) {
			r.ok = false;
			r.say(c.id, line, true);
		} else if (!bool(answer[3])) {
			r.say(c.id, line);
		} else {
			r.actions.append(make({ "server_quick", bool(answer[2]) }));
			r.actions.append(make({ "log", "RETAIL_QUICK " + String(bool(answer[2]) ? "on" : "off") + " by " + String::num_int64(c.id) }));
			for (const RightsClient &o : ctx.denied.online) r.actions.append(make({ "announce", o.id, line }));
			r.messages.append(line);
		}
	} else if (route == "revive_all") {
		r.actions.append(make({ "revive_all", c.id }));
	} else if (route == "kill" || route == "kill_off") {
		r.actions.append(make({ "kill", c.id, route == "kill_off" }));
	} else if (route == "scboss") {
		r.actions.append(make({ "scboss", c.id, text.strip_edges().substr(7) }));
	} else if (route == "spawn_toaster") {
		r.actions.append(make({ "spawn_toaster", c.id }));
	} else if (route == "players") {
		const Variant lines = CommandRules::players_lines(c.id, rights.is_admin(c), ctx.stats_rows, ctx.hidden, Dictionary());
		if (lines.get_type() == Variant::PACKED_STRING_ARRAY) {
			const PackedStringArray l = lines;
			for (int64_t i = 0; i < l.size(); ++i) r.say(c.id, l[i]);
		}
	} else {
		r.route = "commands";
		r.actions.append(make({ "command_model", c.id, text }));
	}
	return r.done();
}

} // namespace standalone
