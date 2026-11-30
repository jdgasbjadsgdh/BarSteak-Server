#include "death_play.h"

#include "fate_rules.h"
#include "mission_rewards.h"
#include "mission_score_native.h"
#include "play_rules.h"
#include "portal_book.h"
#include "shell_fate.h"
#include "social_play.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

using namespace godot;

namespace {

String num(int64_t n) { return String::num_int64(n); }
bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool is_list(const Variant &v) { return v.get_type() == Variant::ARRAY; }
bool is_text(const Variant &v) { return v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME; }
bool num_ok(const Variant &v) { return v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT || v.get_type() == Variant::BOOL; }
int64_t as_int(const Variant &v) {
	if (v.get_type() == Variant::FLOAT) return int64_t(double(v));
	if (v.get_type() == Variant::BOOL) return bool(v) ? 1 : 0;
	return v.get_type() == Variant::INT ? int64_t(v) : 0;
}
Dictionary dict(const Dictionary &d, const char *key) { return d.has(key) && is_dict(d[key]) ? Dictionary(d[key]) : Dictionary(); }
Array list(const Dictionary &d, const char *key) { return d.has(key) && is_list(d[key]) ? Array(d[key]) : Array(); }
String yes(bool b) { return b ? String("true") : String("false"); }

// The hub's books and the actions a death makes, as retail_game.gd's server
// calls and node marks
struct Fall {
	Dictionary hub, tables, ctx;
	Array actions;
	Dictionary locations, characters, downed, homing, portals, bots, players;
	bool portal_keys = false;

	bool open(const Dictionary &h) {
		hub = h;
		static const char *const BOOKS[] = { "locations", "characters", "downed", "homing", "portals", "bots", "players" };
		for (const char *key : BOOKS)
			if (h.has(key) && !is_dict(h[key])) return false;
		// (the books the script changes in place: the hub's own)
		for (const char *key : BOOKS)
			if (!hub.has(key)) hub[key] = Dictionary();
		locations = hub["locations"];
		characters = hub["characters"];
		downed = hub["downed"];
		homing = hub["homing"];
		portals = hub["portals"];
		bots = hub["bots"];
		players = hub["players"];
		return true;
	}

	// server.get_character: a copy of the stored record ({} for none)
	Dictionary character(const Variant &id) const {
		const Variant c = characters.get(id, Dictionary());
		return is_dict(c) ? Dictionary(c).duplicate(true) : Dictionary();
	}
	// is_spark: int(get_character(id).charprops.type) == 0
	bool spark(const Variant &id) const {
		const Variant c = characters.get(id, Dictionary());
		if (!is_dict(c)) return true;
		const Variant props = Dictionary(c).get("charprops", Dictionary());
		return !is_dict(props) || as_int(Dictionary(props).get("type", (int64_t)0)) == 0;
	}
	Dictionary stand_in(const Variant &id) const { return is_dict(players.get(id, Variant())) ? Dictionary(players[id]) : Dictionary(); }
	bool has_player(const Variant &id) const { return is_dict(players.get(id, Variant())); }

	void log(const String &line) { actions.append(Array::make(String("log"), line)); }
	void chat(const Variant &id, const String &text, bool error = false) { actions.append(Array::make(String("chat"), id, text, error)); }
	void save(const Variant &id, const Dictionary &c, bool refresh) {
		characters[id] = c.duplicate(true);
		actions.append(Array::make(String("save_character"), id, c.duplicate(true), refresh));
	}
	// the stand-in's "downed" meta (set_meta / remove_meta)
	void mark(const Variant &id, bool on) {
		if (!has_player(id)) return;
		Dictionary p = players[id];
		const bool was = Variant(p.get("downed", false)).booleanize();
		if (was == on) return;
		if (on) p["downed"] = true;
		else p.erase("downed");
		actions.append(Array::make(String("downed"), id, on));
	}
	int64_t player_max(const Variant &id) const { return as_int(stand_in(id).get("max_health", (int64_t)0)); }

	static int64_t instance_of(const Variant &key) { return is_text(key) ? PortalBook::instance_of(String(key)) : 0; }
	String portal_mission(const Variant &key) const {
		const Variant p = portals.get(key, Dictionary());
		return is_dict(p) && Dictionary(p).has("mission") ? String(Dictionary(p)["mission"]) : String(key);
	}
};

// _restore_shell(id, refresh): true when saved; null on a record not of the
// script's shapes (nothing changed)
Variant restore_shell(Fall &f, const Variant &id, bool refresh) {
	Dictionary c = f.character(id);
	if (c.is_empty()) return false;
	if (!is_dict(c.get("_simulator", Dictionary()))) return Variant();
	const bool was_down = f.downed.has(id);
	f.downed.erase(id);
	f.mark(id, false);
	const int64_t most = f.has_player(id) ? f.player_max(id) : 0;
	const Variant done = ShellFate::restore_shell(c, was_down, refresh, most);
	if (done.get_type() == Variant::NIL) return Variant();
	if (!bool(done)) return false;
	f.save(id, c, refresh);
	return true;
}

// _max_health: the avatar's, unless it is a downed one
Variant max_health(Fall &f, const Variant &id, const Dictionary &c) {
	const Dictionary p = f.stand_in(id);
	const int64_t most = !p.is_empty() && !Variant(p.get("downed", false)).booleanize() ? as_int(p.get("max_health", (int64_t)0)) : 0;
	return ShellFate::max_health(c, most);
}

// _announce_level_uc (pushed: the character went out in a CreatePlayer)
void announce_level_uc(Fall &f, const Variant &id, int64_t uc, int64_t xp_after) {
	if (uc <= 0) return;
	f.actions.append(Array::make(String("save_now"), id));
	const int64_t level = MissionScoreNative::level_for(xp_after, list(dict(f.tables, "score_tables"), "levels"));
	const Dictionary saved = f.character(id);
	const int64_t total = as_int(dict(dict(saved, "accountprops"), "progress").get("uc", (int64_t)0));
	f.chat(id, String("Level ") + num(level) + String("! +") + num(uc) + String(" UC. You have ") + num(total) + String(" UC."));
	f.log(String("RETAIL_LEVEL_UC ") + num(as_int(id)) + String(" level=") + num(level) + String(" uc=+") + num(uc) + String(" total=") + num(total));
}

// _mark_wipe: everyone in this player's mission instance has fallen
void mark_wipe(Fall &f, const Variant &id) {
	const int64_t instance = Fall::instance_of(f.locations.get(id, String()));
	if (instance <= 0) return;
	const Array others = f.locations.keys();
	for (int64_t i = 0; i < others.size(); ++i)
		if (Fall::instance_of(f.locations[others[i]]) == instance && !f.spark(others[i]) && !f.bots.has(others[i])) return;
	const Variant marked_v = PortalBook::mark_wiped(f.portals, instance);
	const Array marked = is_list(marked_v) ? Array(marked_v) : Array();
	for (int64_t i = 0; i < marked.size(); ++i) f.log(String("RETAIL_PORTAL_WIPED ") + f.portal_mission(marked[i]) + String(" #") + num(instance));
	if (Variant(f.ctx.get("host_mode", false)).booleanize()) {
		Dictionary event;
		event["type"] = "wiped";
		event["instance"] = instance;
		f.actions.append(Array::make(String("hub_event"), event));
	}
}

// _shell_lost: false where the inputs are not the script's shapes
bool shell_lost(Fall &f, const Variant &id) {
	Dictionary c = f.character(id);
	if (c.is_empty()) return true;
	if (!is_dict(c.get("charprops", Dictionary()))) return false;
	const Dictionary props = c.get("charprops", Dictionary());
	if (!num_ok(props.get("type", (int64_t)0))) return false;
	if (as_int(props.get("type", (int64_t)0)) == 0) return true;
	if (!is_dict(c.get("_simulator", Dictionary()))) return false;
	// show_score(id, true, character.charprops, true): the fallen shell's
	// FINAL SCORE, its death XP awarded
	Dictionary score_ctx;
	score_ctx["id"] = id;
	score_ctx["fallen"] = true;
	score_ctx["charprops"] = props;
	score_ctx["award"] = true;
	score_ctx["tiers"] = f.ctx.get("tiers", Array());
	score_ctx["name"] = String(f.character(id).get("username", String()));
	const Variant scored_v = PlayRules::show_score(f.character(id), f.tables, score_ctx);
	if (!is_dict(scored_v)) return false;
	const Dictionary scored = dict(Dictionary(scored_v), "result");
	f.actions.append_array(list(Dictionary(scored_v), "actions"));
	const Dictionary p = f.stand_in(id);
	const bool has = !p.is_empty();
	const int64_t most = has ? as_int(p.get("max_health", (int64_t)0)) : 0;
	const Vector2 feet = has && p.get("feet", Vector2()).get_type() == Variant::VECTOR2 ? Vector2(p["feet"]) : Vector2();
	const Vector2 body = has && p.get("size", Vector2()).get_type() == Variant::VECTOR2 ? Vector2(p["size"]) : Vector2();
	const Variant fate = ShellFate::shell_lost(c, has, most, feet, body, DeathPlay::NEW_SHELL_DEFAULT);
	if (!is_dict(fate)) return false;
	Dictionary simulator = fate;
	if (!simulator.has("lost_shell")) return true;
	f.mark(id, true);
	const Dictionary lost_shell = simulator["lost_shell"];
	if (!scored.is_empty()) {
		// the death XP; the Spark's CreatePlayer carries the new total (its level)
		const int64_t total = as_int(scored["after"]);
		const Dictionary score_tables = dict(f.tables, "score_tables");
		const Variant uc_v = MissionRewards::level_uc(c, as_int(scored["before"]), total, score_tables);
		if (!num_ok(uc_v)) return false;
		const int64_t level_uc = as_int(uc_v);
		if (level_uc > 0) simulator["level_uc_pending"] = Array::make(level_uc, total);
		simulator["experience"] = total;
		simulator["level"] = MissionScoreNative::level_for(total, list(score_tables, "levels"));
		MissionRewards::death_xp_paid(simulator, lost_shell, as_int(scored["final"]));
		const Variant deeds_v = MissionRewards::deeds(dict(simulator, "mission_completions"), score_tables);
		if (!num_ok(deeds_v)) return false;
		const int64_t deeds = as_int(deeds_v);
		if (ShellFate::put_account_score(c, total, deeds).get_type() == Variant::NIL) {
			// _put_account_score_script
			Dictionary account = dict(c, "accountprops");
			Dictionary progress = dict(account, "progress");
			progress["totalscore"] = total;
			progress["deeds"] = deeds;
			account["progress"] = progress;
			c["accountprops"] = account;
		}
		f.log(String("RETAIL_DEATH_XP ") + num(as_int(id)) + String(" final=") + num(as_int(scored["final"])) + String(" xp=") +
				num(as_int(scored["before"])) + String("->") + num(total));
	}
	const Variant pending_v = simulator.get("level_uc_pending", Array());
	const Array pending_uc = is_list(pending_v) ? Array(pending_v) : Array();
	simulator.erase("level_uc_pending");
	c["_simulator"] = simulator;
	f.save(id, c, true);
	if (pending_uc.size() == 2) announce_level_uc(f, id, as_int(pending_uc[0]), as_int(pending_uc[1]));
	f.chat(id,
			"Your shell was destroyed with everything on it. Return Home (H): take a stored shell from a bay, or make a new one at the creation station below them.",
			true);
	mark_wipe(f, id);
	f.log(String("RETAIL_SHELL_LOST ") + num(as_int(id)));
	return true;
}

// _become_spark
bool become_spark(Fall &f, const Variant &id) {
	Dictionary c = f.character(id);
	if (c.is_empty()) return true;
	const Dictionary p = f.stand_in(id);
	const bool has = !p.is_empty();
	const int64_t most = has ? as_int(p.get("max_health", (int64_t)0)) : 0;
	const Vector2 feet = has && p.get("feet", Vector2()).get_type() == Variant::VECTOR2 ? Vector2(p["feet"]) : Vector2();
	const Vector2 body = has && p.get("size", Vector2()).get_type() == Variant::VECTOR2 ? Vector2(p["size"]) : Vector2();
	const Variant done = ShellFate::become_spark(c, has, most, feet, body);
	if (done.get_type() == Variant::NIL) return false;
	if (!bool(done)) return true;
	f.mark(id, true);
	f.downed[id] = true;
	f.save(id, c, true);
	f.chat(id, "Your shell was destroyed: you are a Spark until everyone in the mission falls or the room changes. /revive brings it back here.");
	return true;
}

// _party_fell: everyone in the room back in their shells, then Eschaton or
// /rapid's next round
bool party_fell(Fall &f, const String &key) {
	Array members;
	const Array ids = f.locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i)
		if (is_text(f.locations[ids[i]]) && String(f.locations[ids[i]]) == key) members.append(ids[i]);
	for (int64_t i = 0; i < members.size(); ++i) {
		if (restore_shell(f, members[i], false).get_type() == Variant::NIL) return false;
		// Godot's PlayerStats.refill_health_and_second_charges.
		Dictionary c = f.character(members[i]);
		if (c.is_empty()) continue;
		if (!is_dict(c.get("charprops", Variant()))) return false;
		const Variant most = max_health(f, members[i], c);
		if (!num_ok(most)) return false;
		Dictionary props = c["charprops"];
		props["hitpoints"] = as_int(most);
		f.save(members[i], c, false);
	}
	if (members.size() > 1)
		for (int64_t i = 0; i < members.size(); ++i) f.chat(members[i], "Everyone has fallen.");
	if (Variant(f.ctx.get("rapid", false)).booleanize()) {
		f.actions.append(Array::make(String("rapid_restart"), key));
		return true;
	}
	for (int64_t i = 0; i < members.size(); ++i) f.actions.append(Array::make(String("travel"), members[i], String("eschaton")));
	return true;
}

// _revive_lost(id, refresh)
Variant revive_lost(Fall &f, const Variant &id, bool refresh) {
	Dictionary c = f.character(id);
	const Variant done = ShellFate::revive_lost(c);
	if (done.get_type() == Variant::NIL) return Variant();
	if (!bool(done)) return false;
	f.save(id, c, refresh);
	f.mark(id, false);
	f.log(String("RETAIL_REVIVED ") + num(as_int(id)));
	return true;
}

bool can_revive(const Fall &f, const Variant &id) {
	if (!f.portal_keys || !f.spark(id)) return false;
	const Variant c = f.characters.get(id, Dictionary());
	return is_dict(c) && dict(Dictionary(c), "_simulator").has("lost_shell");
}

// game.revive
Variant revive(Fall &f, const Variant &id) {
	if (can_revive(f, id)) return revive_lost(f, id, true);
	if (!f.downed.has(id)) return false;
	return restore_shell(f, id, true);
}

bool id_ok(const Dictionary &ctx) { return ctx.has("id") && ctx["id"].get_type() == Variant::INT; }

Dictionary outcome(const Fall &f, const Variant &result) {
	Dictionary out;
	out["actions"] = f.actions;
	out["result"] = result;
	return out;
}

} // namespace

bool DeathPlay::can_revive_lost(const Dictionary &hub, int64_t id, bool portal_keys) {
	Fall f;
	if (!f.open(hub.duplicate())) return false;
	f.portal_keys = portal_keys;
	return can_revive(f, id);
}

Variant DeathPlay::died(Dictionary hub, const Dictionary &tables, const Dictionary &ctx) {
	Fall f;
	if (!id_ok(ctx) || !f.open(hub)) return Variant();
	f.tables = tables;
	f.ctx = ctx;
	f.portal_keys = Variant(ctx.get("portal_keys", false)).booleanize();
	const Variant id = ctx["id"];
	if (!f.locations.has(id)) return f.actions;
	// every room key a text (FateRules.death_plan reads them): checked first
	const Array ids = f.locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i)
		if (!is_text(f.locations[ids[i]]) && f.locations[ids[i]].get_type() != Variant::NIL) return Variant();
	const String key = f.locations[id];
	f.homing.erase(id); // the fallen avatar's HomeAction went with it
	f.log(String("NATIVE_DEATH ") + num(as_int(id)) + String(" ") + String(ctx.get("map", String())) + String(" downed=") + num(f.downed.size()));
	const bool bot = f.bots.has(id);
	const bool rapid = !bot && Variant(ctx.get("rapid", false)).booleanize();
	const bool mission = !bot && !(f.portal_keys && !rapid) && Variant(ctx.get("in_mission", false)).booleanize();
	Dictionary sparks;
	if (rapid)
		for (int64_t i = 0; i < ids.size(); ++i) {
			const Variant other = ids[i];
			if (other != id && is_text(f.locations[other]) && String(f.locations[other]) == key && !f.downed.has(other) && f.spark(other)) sparks[other] = true;
		}
	const Variant plan = FateRules::death_plan(id, key, bot, f.portal_keys, rapid, mission, f.locations, f.downed, sparks);
	const String what = is_text(plan) ? String(plan) : String();
	bool ok = true;
	if (what == String("bot")) f.actions.append(Array::make(String("bot_down"), id));
	else if (what == String("shell_lost")) ok = shell_lost(f, id);
	else if (what == String("restore")) ok = restore_shell(f, id, true).get_type() != Variant::NIL;
	else if (what == String("spark")) ok = become_spark(f, id);
	else if (what == String("party_fell")) ok = party_fell(f, key);
	else ok = false;
	return ok ? Variant(f.actions) : Variant();
}

Variant DeathPlay::revive(Dictionary hub, const Dictionary &tables, const Dictionary &ctx) {
	Fall f;
	if (!id_ok(ctx) || !f.open(hub)) return Variant();
	f.tables = tables;
	f.ctx = ctx;
	f.portal_keys = Variant(ctx.get("portal_keys", false)).booleanize();
	const Variant done = ::revive(f, ctx["id"]);
	if (done.get_type() == Variant::NIL) return Variant();
	return outcome(f, bool(done));
}

Variant DeathPlay::revive_command(Dictionary hub, const Dictionary &tables, const Dictionary &ctx) {
	Fall f;
	if (!id_ok(ctx) || !f.open(hub) || !is_text(ctx.get("text", Variant()))) return Variant();
	f.tables = tables;
	f.ctx = ctx;
	f.portal_keys = Variant(ctx.get("portal_keys", false)).booleanize();
	const Variant id = ctx["id"];
	const String text = ctx["text"];
	// the admins' /revive all (_revive_all): not here
	if (text.strip_edges().to_lower() == String("/revive all")) return Variant();
	const String source = text.strip_edges();
	if (!source.begins_with("/")) return Variant();
	const PackedStringArray words = SocialPlay::tokenize(source.substr(1));
	if (words.is_empty() || words[0].to_lower() != String("revive")) return Variant();
	// RetailCommands.run: the character first
	if (f.character(id).is_empty()) {
		f.chat(id, "The character is still loading.", true);
		return outcome(f, false);
	}
	// _revive_command
	if (!f.downed.has(id) && !can_revive(f, id)) {
		f.chat(id, "Only a Spark whose shell fell can /revive.", true);
		return outcome(f, false);
	}
	if (::revive(f, id).get_type() == Variant::NIL) return Variant();
	f.chat(id, "You are back in your shell.");
	return outcome(f, true);
}

Variant DeathPlay::arrival(Dictionary hub, const Dictionary &ctx) {
	Fall f;
	if (!id_ok(ctx) || !f.open(hub) || !is_text(ctx.get("key", Variant()))) return Variant();
	f.ctx = ctx;
	f.portal_keys = Variant(ctx.get("portal_keys", false)).booleanize();
	const Variant id = ctx["id"];
	// dead as they go: a trip out of the mission is then the way back to a
	// shell, not leaving it (_left_mission)
	const bool dead_out = f.downed.has(id) || f.spark(id);
	// A Spark's fallen shell comes back when the party moves on (Godot Net).
	if (restore_shell(f, id, false).get_type() == Variant::NIL) return Variant();
	// the stand-in goes with the old room: a new one has no "downed" mark
	f.mark(id, false);
	// a shell coming into a wiped instance keeps its portal open again
	const int64_t instance = PortalBook::instance_of(String(ctx["key"]));
	if (instance > 0 && !f.spark(id) && !f.bots.has(id)) PortalBook::clear_wiped(f.portals, instance);
	return outcome(f, dead_out);
}

void DeathPlay::_bind_methods() {
	ClassDB::bind_static_method("DeathPlay", D_METHOD("died", "hub", "tables", "ctx"), &DeathPlay::died);
	ClassDB::bind_static_method("DeathPlay", D_METHOD("revive", "hub", "tables", "ctx"), &DeathPlay::revive);
	ClassDB::bind_static_method("DeathPlay", D_METHOD("revive_command", "hub", "tables", "ctx"), &DeathPlay::revive_command);
	ClassDB::bind_static_method("DeathPlay", D_METHOD("arrival", "hub", "ctx"), &DeathPlay::arrival);
	ClassDB::bind_static_method("DeathPlay", D_METHOD("can_revive_lost", "hub", "id", "portal_keys"), &DeathPlay::can_revive_lost);
}
