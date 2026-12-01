#include "social_play.h"

#include "command_rules.h"
#include "faction_book.h"
#include "friend_book.h"
#include "key_master.h"
#include "skin_shop.h"
#include "social_chat.h"
#include "social_route.h"
#include "text_route.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace godot;

namespace {

constexpr int64_t CHAT_PLAYER = 0, CHAT_FACTION = 9;
constexpr int64_t MAX_CHAT = 300;

String num(int64_t n) { return String::num_int64(n); }
bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool is_list(const Variant &v) { return v.get_type() == Variant::ARRAY; }
Dictionary dict(const Dictionary &d, const char *key) { return d.has(key) && is_dict(d[key]) ? Dictionary(d[key]) : Dictionary(); }
Array list(const Dictionary &d, const char *key) { return d.has(key) && is_list(d[key]) ? Array(d[key]) : Array(); }
// a social book: its own Dictionary, made when it has none
Dictionary book(Dictionary social, const char *key) {
	if (!social.has(key) || !is_dict(social[key])) social[key] = Dictionary();
	return social[key];
}
String text_of(const Variant &v) { return v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME ? String(v) : String(); }

struct Hub {
	Dictionary social, tables, ctx;
	int64_t id = 0;
	Array actions;

	String name(const Variant &who) const { return text_of(dict(ctx, "names").get(who, String())); }
	Dictionary factions() { return book(social, "factions"); }
	Dictionary invites() { return book(social, "invites"); }
	Dictionary reply_to() { return book(social, "reply_to"); }
	// [[id, name]] in game.online_ids() / game.locations order
	Array pairs(const Array &ids) const {
		Array out;
		for (int64_t i = 0; i < ids.size(); ++i) out.append(Array::make(ids[i], name(ids[i])));
		return out;
	}
	Array online_ids() const { return list(ctx, "online"); }
	Array located_ids() const { return dict(ctx, "locations").keys(); }
	Array online_list() const { return pairs(online_ids()); }
	Array located_list() const { return pairs(located_ids()); }
	Dictionary names_of(const Array &ids) const {
		Dictionary out;
		for (int64_t i = 0; i < ids.size(); ++i) out[ids[i]] = name(ids[i]);
		return out;
	}
	String faction_of(const String &who) {
		const Variant key = SocialRoute::faction_of(who, factions());
		return key.get_type() == Variant::NIL ? FactionBook::faction_of(factions(), who) : String(key);
	}
	Dictionary character_of(const Variant &who) const {
		const Variant c = dict(ctx, "characters").get(who, Dictionary());
		return is_dict(c) ? Dictionary(c) : Dictionary();
	}

	void chat(int64_t to, const String &text, bool error) { actions.append(Array::make(String("chat"), to, text, error)); }
	void info(int64_t to, const Variant &lines) {
		if (lines.get_type() == Variant::PACKED_STRING_ARRAY) {
			const PackedStringArray l = lines;
			for (int64_t i = 0; i < l.size(); ++i) chat(to, l[i], false);
		} else if (is_list(lines)) {
			const Array l = lines;
			for (int64_t i = 0; i < l.size(); ++i) chat(to, String(l[i]), false);
		}
	}
	void log(const String &line) { actions.append(Array::make(String("log"), line)); }

	// RetailSocial._apply / _apply_key: the character's factionname, and a
	// CreatePlayer where the map is safe
	void apply_key(int64_t who, Dictionary character, const String &key) {
		if (character.is_empty()) return;
		if (key.is_empty()) character.erase("factionname");
		else character["factionname"] = Dictionary(factions().get(key, Dictionary())).get("name", String());
		const String map = text_of(dict(ctx, "maps").get(who, String()));
		const bool create = list(tables, "safe_maps").has(map) && !dict(ctx, "downed").has(who);
		actions.append(Array::make(String("save_character"), who, character, create));
	}
	void apply(int64_t who, Dictionary character) {
		if (character.is_empty()) character = character_of(who);
		if (character.is_empty()) return;
		apply_key(who, character, faction_of(name(who)));
	}
	void notice(const String &key, const String &text) {
		Variant members = SocialRoute::online_members(factions(), key, names_of(located_ids()));
		if (!is_list(members)) {
			Array out;
			const Array here = located_ids();
			for (int64_t i = 0; i < here.size(); ++i)
				if (faction_of(name(here[i])) == key) out.append(here[i]);
			members = out;
		}
		const Array m = members;
		Dictionary line;
		line["message"] = text;
		line["chattype"] = CHAT_FACTION;
		for (int64_t i = 0; i < m.size(); ++i) actions.append(Array::make(String("entry"), m[i], line.duplicate()));
	}
	// RetailSocial._faction_effects
	void effects(const Array &effects) {
		for (int64_t i = 0; i < effects.size(); ++i) {
			if (!is_list(effects[i])) continue;
			const Array e = effects[i];
			const String what = e[0];
			if (what == String("error")) chat(int64_t(e[1]), String(e[2]), true);
			else if (what == String("info")) info(int64_t(e[1]), e[2]);
			else if (what == String("notice")) notice(String(e[1]), String(e[2]));
			else if (what == String("save")) actions.append(Array::make(String("save_factions")));
			else if (what == String("apply")) apply(int64_t(e[1]), e.size() > 2 && is_dict(e[2]) ? Dictionary(e[2]) : Dictionary());
			else if (what == String("entry")) actions.append(Array::make(String("entry"), e[1], e[2]));
			else if (what == String("roster")) actions.append(Array::make(String("roster"), e[1], e[2]));
		}
	}
	// FriendBook's messages
	void friend_messages(const Array &messages) {
		for (int64_t i = 0; i < messages.size(); ++i) {
			if (!is_list(messages[i])) continue;
			const Array m = messages[i];
			const String what = m[0];
			if (what == String("chat")) chat(int64_t(m[1]), String(m[2]), m.size() > 3 && Variant(m[3]).booleanize());
			else if (what == String("friend_line")) actions.append(Array::make(String("entry"), m[1], m[2]));
			else if (what == String("links")) actions.append(Array::make(String("links"), m[1], m[2]));
			else if (what == String("save")) actions.append(Array::make(String("save_friends")));
		}
	}
	// /ignore: does `who` ignore `speaker`
	bool ignores(const Variant &who, const Variant &speaker) {
		return FriendBook::ignoring(book(social, "friends"), name(who), name(speaker));
	}
	// a tell or a faction line: an ignoring player hears nothing from the
	// speaker (INFERRED: the speaker is not told); `dropped` gets their ids
	Array heard(const Array &sent, Array *dropped = nullptr) {
		Array out;
		for (int64_t i = 0; i < sent.size(); ++i) {
			if (is_list(sent[i])) {
				const Array e = sent[i];
				if (e.size() >= 2 && String(e[0]) == String("entry") && int64_t(e[1]) != id && ignores(e[1], id)) {
					if (dropped) dropped->append(e[1]);
					continue;
				}
			}
			out.append(sent[i]);
		}
		return out;
	}
	// a tell: an ignoring target's /reply keeps the target it had
	void told(const Array &sent, const Dictionary &replies_before) {
		Array dropped;
		const Array kept = heard(sent, &dropped);
		Dictionary replies = reply_to();
		for (int64_t i = 0; i < dropped.size(); ++i) {
			if (replies_before.has(dropped[i])) replies[dropped[i]] = replies_before[dropped[i]];
			else replies.erase(dropped[i]);
		}
		effects(kept);
	}
	void tell_command(const String &rest) {
		const Dictionary before = reply_to().duplicate();
		told(SocialChat::tell_command(id, name(id), rest, online_list(), reply_to()), before);
	}
	void tell(const String &target, const String &message) {
		const Dictionary before = reply_to().duplicate();
		told(SocialChat::tell(id, name(id), target, message, online_list(), reply_to()), before);
	}
	// located, without the invisible admins (but the speaker)
	Array visible_located() const {
		const Dictionary hidden = dict(ctx, "hidden");
		Array out;
		const Array all = located_list();
		for (int64_t i = 0; i < all.size(); ++i) {
			const Array row = all[i];
			if (int64_t(row[0]) == id || !hidden.has(row[0])) out.append(row);
		}
		return out;
	}
};

// /help: the original game's list (MEASURED 2026-11-30: the user's
// screenshot of the official client after /help). One chat entry: its 20
// rows are evenly spaced, with no entry gap between them, and the live chat
// shows them with 3 earlier entries though it shows 10 entries at most
// (ChatWindow::redraw), so the server sent one message with its lines
// separated by newlines. Its body is white, as a player's line (types 0 and
// 2 are white in the client's colour table; 0 is INFERRED), with no name.
void retail_help(Hub &h) {
	const Array rows = list(h.tables, "retail_help");
	PackedStringArray lines;
	for (int64_t i = 0; i < rows.size(); ++i) lines.append(String(rows[i]));
	Dictionary line;
	line["message"] = String("\n").join(lines);
	line["chattype"] = CHAT_PLAYER;
	h.actions.append(Array::make(String("entry"), h.id, line));
}

// /who ("List players on this map", the original /help), as retail answers it
// (MEASURED 2026-11-30, the user's screenshot of the official client):
// "32 other players on this map: 20xs, ArthurLu, ..., thenoobs21 and 5 New
// Sparks". One white line, no name; the count leaves the asker out; the
// names in byte order (digits, then capitals, then lower case); the players
// with no name of their own counted at the end as New Sparks. "This map" is
// the asker's room, the room chat's listeners; invisible admins are left out.
// Nobody else: "No other players on this map" (MEASURED 2026-11-30, a second
// screenshot: no count, no full stop). INFERRED: "1 other player" / "1 New
// Spark" in the singular; with no Sparks the last name joined by " and "
// too; no cap.
void who(Hub &h) {
	const Dictionary locations = dict(h.ctx, "locations");
	const Dictionary hidden = dict(h.ctx, "hidden");
	const String here = text_of(locations.get(h.id, String()));
	const Array ids = h.located_ids();
	std::vector<std::string> names;
	int64_t sparks = 0;
	for (int64_t i = 0; i < ids.size(); ++i) {
		if (int64_t(ids[i]) == h.id || text_of(locations[ids[i]]) != here || hidden.has(ids[i])) continue;
		const String name = h.name(ids[i]).strip_edges();
		if (FriendBook::default_player_name(name)) ++sparks;
		else names.push_back(name.bs_utf8());
	}
	std::sort(names.begin(), names.end()); // UTF-8 bytes: code point order
	PackedStringArray parts;
	for (const std::string &name : names) parts.append(String::bs_from_utf8(name));
	if (sparks > 0) parts.append(num(sparks) + (sparks == 1 ? String(" New Spark") : String(" New Sparks")));
	const int64_t others = int64_t(names.size()) + sparks;
	String text = num(others) + (others == 1 ? String(" other player on this map") : String(" other players on this map"));
	if (parts.is_empty()) text = "No other players on this map";
	else if (parts.size() == 1) text += String(": ") + parts[0];
	else {
		PackedStringArray first;
		for (int64_t i = 0; i + 1 < parts.size(); ++i) first.append(parts[i]);
		text += String(": ") + String(", ").join(first) + String(" and ") + parts[parts.size() - 1];
	}
	Dictionary line;
	line["message"] = text;
	line["chattype"] = CHAT_PLAYER;
	h.actions.append(Array::make(String("entry"), h.id, line));
}

String unknown(const String &command) { return String("Unknown command '/") + command + String("'. Type /help."); }

// RetailSocial._command / retail_game.gd _command_word
String command_word(const String &text) { return text.strip_edges().trim_prefix("/").get_slice(" ", 0).to_lower(); }

// ItemData.normalize_key
String normalize_key(const String &value) { return value.strip_edges().to_lower().replace("-", "_").replace(" ", "_"); }

// retail_game.gd _key_master_text: true when the line was the key master's
bool key_master_text(Hub &h, const String &text) {
	if (!Variant(h.ctx.get("key_master_ready", false)).booleanize() || !text.begins_with("/")) return false;
	if (text.begins_with("/__barsteak")) {
		// the module's reserved replies; never shown, never a command
		Dictionary seen = book(h.social, "km_window");
		if (text.strip_edges() == String("/__barsteak keymaster-window") && !Variant(seen.get(h.id, false)).booleanize()) {
			seen[h.id] = true;
			h.log(String("RETAIL_KEY_MASTER_CLIENT_WINDOW ") + num(h.id));
		}
		return true;
	}
	const String line = text.strip_edges();
	const String command = line.trim_prefix("/").get_slice(" ", 0).to_lower();
	const String rest = line.contains(" ") ? line.substr(line.find(" ") + 1).strip_edges() : String();
	if (command != String("buy")) return false;
	const Dictionary character = h.character_of(h.id);
	if (character.is_empty()) return true;
	if (!Variant(h.ctx.get("near_key_master", false)).booleanize()) {
		h.chat(h.id, "The Key Master sits on the bench at the west end of Eschaton. Buy from him there.", true);
		return true;
	}
	const String key = h.faction_of(h.name(h.id));
	const String faction = key.is_empty() ? String() : String(Dictionary(h.factions().get(key, Dictionary())).get("name", String()));
	const Dictionary done = KeyMaster::buy(character, rest, faction);
	const bool ok = Variant(done.get("ok", false)).booleanize();
	const Array lines = done.get("lines", Array());
	for (int64_t i = 0; i < lines.size(); ++i) h.chat(h.id, String(lines[i]), !ok);
	h.log(String("RETAIL_KEY_MASTER_BUY ") + num(h.id) + String(" ") + rest + String(" ok=") + (ok ? "true" : "false") + String(" faction=") + faction);
	if (ok) h.actions.append(Array::make(String("save_character"), h.id, done["character"], true));
	return true;
}

// RetailSocial.handle_text for a player without rights: true when handled
bool handle_text(Hub &h, const String &text) {
	const Array routed = SocialRoute::route(text, dict(h.tables, "faction_aliases"), dict(h.tables, "faction_subcommands"));
	if (routed.size() < 2) return false;
	const String command = routed[0];
	const String rest = routed[1];
	const int64_t id = h.id;
	const String me = h.name(id);
	if (command == String("score")) h.actions.append(Array::make(String("show_score"), id));
	else if (command == String("help") || command == String("?")) retail_help(h);
	else if (command == String("who")) who(h);
	else if (command == String("announce") || command == String("broadcast")) h.chat(id, unknown("announce"), true);
	else if (command == String("semiadmin")) h.chat(id, unknown("semiadmin"), true);
	else if (command == String("owner")) h.actions.append(Array::make(String("owner"), id, rest));
	else if (command == String("t") || command == String("tell")) h.tell_command(rest);
	else if (command == String("r") || command == String("reply")) {
		if (!h.reply_to().has(id)) h.chat(id, "Nobody to reply to yet. Use /tell <name> <message>.", true);
		else h.tell(String(h.reply_to()[id]), rest);
	} else if (command == String("f")) h.effects(h.heard(SocialChat::faction_chat(id, me, rest, h.factions(), h.located_list())));
	else if (command == String("faction")) h.effects(SocialChat::online_faction(id, me, h.factions(), h.invites(), h.visible_located()));
	else if (command == String("fjoin")) h.effects(FactionBook::join(h.factions(), h.invites(), id, me, rest));
	else if (command == String("flogin")) h.effects(FactionBook::set_login(h.factions(), id, me, rest));
	else if (command == String("froster")) h.info(id, SocialChat::roster_lines(h.faction_of(me), h.factions(), h.online_list()));
	else if (command == String("finvite")) h.effects(FactionBook::invite(h.factions(), h.invites(), id, me, rest, h.online_list()));
	else if (command == String("faccept")) h.effects(FactionBook::accept(h.factions(), h.invites(), id, me));
	else if (command == String("fdecline")) {
		if (h.invites().erase(id)) h.info(id, Array::make(String("Invite declined.")));
		else h.chat(id, "You have no faction invite.", true);
	} else if (command == String("fleave")) h.effects(FactionBook::leave(h.factions(), id, me));
	else if (command == String("fkick")) h.effects(FactionBook::kick(h.factions(), id, me, rest, h.online_list()));
	else if (command == String("fpromote")) h.effects(FactionBook::set_rank(h.factions(), id, me, rest, FactionBook::RANK_OFFICER));
	else if (command == String("fdemote")) h.effects(FactionBook::set_rank(h.factions(), id, me, rest, FactionBook::RANK_MEMBER));
	else if (command == String("fowner")) h.effects(FactionBook::set_owner(h.factions(), id, me, rest));
	else if (command == String("friend") || command == String("friends") || command == String("unfriend") || command == String("ignore") ||
			command == String("unignore")) {
		const Array done = FriendBook::command(book(h.social, "friends"), dict(h.ctx, "names"), h.online_ids(), dict(h.social, "profiles"), id, command, rest);
		if (done.size() >= 2) h.friend_messages(done[1]);
	} else if (command == String("link")) h.actions.append(Array::make(String("link"), id, rest));
	else if (command == String("unlink")) h.actions.append(Array::make(String("unlink"), id));
	else return false;
	return true;
}

// retail_game.gd _skin_command
void skin_command(Hub &h, const String &text) {
	const PackedStringArray words = text.strip_edges().to_lower().split(" ", false);
	const Dictionary character = h.character_of(h.id);
	const Array owned = SkinShop::owned(character);
	PackedStringArray names;
	for (int64_t i = 0; i < owned.size(); ++i) names.append(String(owned[i]));
	const String joined = String(", ").join(names);
	if (words.size() == 1) {
		h.chat(h.id, String("Your skins: ") + (owned.is_empty() ? String("none (the EC shop sells them)") : joined) +
				String(". /skin <name> wears one, /skin default the default look."), false);
		return;
	}
	const String map = words[1] == String("default") || words[1] == String("off") || words[1] == String("none") ? String() : words[1];
	const Dictionary done = SkinShop::wear(character, map);
	const String why = text_of(done.get("why", String()));
	const bool ok = Variant(done.get("ok", false)).booleanize();
	String answer;
	if (ok) {
		h.actions.append(Array::make(String("save_character"), h.id, done["character"], false));
		Dictionary delta;
		delta["statboost"] = done["boost"];
		h.actions.append(Array::make(String("delta"), h.id, delta));
		h.actions.append(Array::make(String("save_now"), h.id));
		answer = map.is_empty() ? String("Wearing the default look.") : String("Wearing the ") + map + String(" skin.");
	} else if (why == String("spark")) answer = "A Spark has no skin.";
	else if (why == String("unknown")) answer = String("No skin is called '") + map + String("'. Your skins: ") + (owned.is_empty() ? String("none") : joined) + String(".");
	else if (why == String("shell")) answer = "That skin is for another shell.";
	else if (why == String("unowned")) answer = String("You don't own the ") + map + String(" skin yet: the EC shop sells it.");
	else if (why == String("worn")) answer = "You're already wearing that.";
	else if (why == String("loading")) answer = "Your character is still loading.";
	else answer = why;
	h.chat(h.id, answer, !ok);
	h.log(String("RETAIL_SKIN_WEAR ") + num(h.id) + String(" map=") + map + String(" result=") + (ok ? String("worn") : why));
}

// RetailCommands.run for a player without rights: the shared command
// model's player commands (AdminCommands.execute)
void model_command(Hub &h, const String &text) {
	if (h.character_of(h.id).is_empty()) {
		h.chat(h.id, "The character is still loading.", true);
		return;
	}
	const PackedStringArray words = SocialPlay::tokenize(text.trim_prefix("/"));
	const String command = words.is_empty() ? String("help") : words[0].to_lower();
	const Dictionary items = dict(h.tables, "items");
	// _extra_shell_items: /toaster items [slot] (ExtraShells.item_lines)
	if (!words.is_empty() && command == String("toaster")) {
		const String what = words.size() > 1 ? normalize_key(words[1]) : String();
		if (what != String("items") && what != String("item")) {
			h.chat(h.id, "Usage: /toaster items [main|second|special|mobility|body|implant|hats]", true);
			return;
		}
		h.actions.append(Array::make(String("model_command"), h.id, text));
		return;
	}
	if (command == String("clear")) h.actions.append(Array::make(String("control"), h.id, String("clear"), String()));
	else if (command == String("numbers") || command == String("number"))
		h.chat(h.id, "Health numbers come from SBPE in the original client; load SBPE to show them.", true);
	else if (command == String("disconnect")) h.actions.append(Array::make(String("control"), h.id, String("leave"), String()));
	else if (command == String("version") || command == String("build")) h.info(h.id, list(h.ctx, "version_lines"));
	else if (command == String("wildfire") || command == String("duskwing") || command == String("ironclad") || command == String("fabricator")) {
		// _shell_command
		const String what = words.size() > 1 ? normalize_key(words[1]) : String();
		if (what != String("items") && what != String("item")) {
			h.chat(h.id, String("Usage: /") + command + String(" items [main|second|special|mobility|body|implant]"), true);
			return;
		}
		const String requested = words.size() > 2 ? normalize_key(words[2]) : String();
		if (!requested.is_empty() && !list(items, "slot_keys").has(requested)) {
			h.chat(h.id, String("Unknown slot '") + requested + String("'."), true);
			return;
		}
		h.info(h.id, dict(items, "shell_lines").get(command.capitalize() + String("|") + requested, Array()));
	} else if (command == String("items")) {
		// _items_command
		const String requested = words.size() > 1 ? normalize_key(words[1]) : String();
		if (!requested.is_empty() && !list(items, "slot_keys").has(requested)) {
			h.chat(h.id, String("Unknown slot '") + requested + String("'."), true);
			return;
		}
		const Array shells = list(items, "listed_shells");
		for (int64_t i = 0; i < shells.size(); ++i) h.info(h.id, dict(items, "shell_lines").get(String(shells[i]) + String("|") + requested, Array()));
	} else if (command == String("item")) {
		// _item_command: the longest run of words from the second that names
		// an item (ItemDatabase.match_tokens)
		if (words.size() < 2) {
			h.chat(h.id, "Usage: /item <Wildfire item>", true);
			return;
		}
		const Dictionary aliases = dict(items, "aliases");
		String id;
		for (int64_t finish = words.size(); finish > 1 && id.is_empty(); --finish) {
			PackedStringArray run;
			for (int64_t k = 1; k < finish; ++k) run.append(words[k]);
			id = text_of(aliases.get(normalize_key(String(" ").join(run)), String()));
		}
		if (id.is_empty()) {
			h.chat(h.id, "Unknown item. Use /items to list them.", true);
			return;
		}
		h.info(h.id, dict(items, "item_lines").get(id, Array()));
	} else h.chat(h.id, unknown(command), true);
}

// run_text for a player without rights
void run_text(Hub &h, const String &text) {
	const String denied = SocialPlay::denied(h.tables, text);
	if (!denied.is_empty()) {
		h.chat(h.id, denied, true);
		return;
	}
	const Array hub_only = list(h.tables, "hub_only");
	const bool portal_keys = Variant(h.ctx.get("portal_keys", false)).booleanize();
	const bool remote = Variant(h.ctx.get("remote", false)).booleanize();
	String route = TextRoute::run_route(text, portal_keys, remote, hub_only, false);
	// (_teleport_command answers only /tp, /tphere, /bring, /tpall: an admin's)
	if (route == String("teleport")) route = TextRoute::run_route(text, portal_keys, remote, hub_only, true);
	if (route == String("lobby")) h.actions.append(Array::make(String("travel"), h.id, String("eschaton")));
	else if (route == String("skin")) skin_command(h, text);
	else if (route == String("players")) {
		const Variant lines = CommandRules::players_lines(h.id, false, list(h.ctx, "stats_rows"), dict(h.ctx, "hidden"), dict(h.ctx, "remote_locations"));
		h.info(h.id, lines);
	} else if (route == String("commands")) model_command(h, text);
	// every other route is a command a player without rights is refused above
}

bool hub_ok(const Dictionary &ctx) {
	return ctx.has("id") && (ctx["id"].get_type() == Variant::INT || ctx["id"].get_type() == Variant::FLOAT);
}

} // namespace

PackedStringArray SocialPlay::tokenize(const String &source) {
	PackedStringArray tokens;
	String current, quote;
	for (int64_t i = 0; i < source.length(); ++i) {
		const String c = source.substr(i, 1);
		if (!quote.is_empty()) {
			if (c == quote) quote = String();
			else current += c;
			continue;
		}
		if (c == String("\"") || c == String("'")) quote = c;
		else if (c == String(" ") || c == String("\t")) {
			if (!current.is_empty()) {
				tokens.append(current);
				current = String();
			}
		} else current += c;
	}
	if (!current.is_empty()) tokens.append(current);
	return tokens;
}

String SocialPlay::denied(const Dictionary &tables, const String &text) {
	// RetailSocial.command_denied: /bot and /semiadmin are the owner's,
	// /roomlock the admins'; /heal, /hurt and /revive (turned off in a
	// locked room) are not a player's either
	const String command = command_word(text);
	if (list(tables, "player_commands").has(command) || list(tables, "social_commands").has(command)) return String();
	return unknown(command);
}

Variant SocialPlay::text(Dictionary social, const Dictionary &tables, const Dictionary &ctx, const String &text) {
	if (!hub_ok(ctx)) return Variant();
	Hub h;
	h.social = social;
	h.tables = tables;
	h.ctx = ctx;
	h.id = int64_t(ctx["id"]);
	// _text: the finisher's line, a room host's hub commands
	const String first = TextRoute::text_first(text, Variant(ctx.get("host_mode", false)).booleanize(), text_of(tables.get("finisher_text", String())),
			dict(tables, "faction_aliases"), list(tables, "hub_commands"), list(tables, "hub_only"));
	if (first == String("finisher")) {
		h.actions.append(Array::make(String("combo_claim"), String("module")));
		return h.actions;
	}
	if (first == String("to_hub")) {
		h.actions.append(Array::make(String("to_hub"), text));
		return h.actions;
	}
	if (first == String("set_name_here")) {
		h.chat(h.id, "That command works in Eschaton.", true);
		return h.actions;
	}
	if (key_master_text(h, text)) return h.actions;
	if (handle_text(h, text)) return h.actions;
	if (text.begins_with("/")) {
		if (Variant(ctx.get("external_commands", false)).booleanize()) h.actions.append(Array::make(String("run_command"), h.id, text));
		else run_text(h, text);
		return h.actions;
	}
	// a room line: the speaker's name and the message (CHAT_PLAYER)
	const Variant listeners = TextRoute::chat_targets(dict(ctx, "locations"), ctx["id"]);
	if (!is_list(listeners)) return Variant();
	const Array to = listeners;
	for (int64_t i = 0; i < to.size(); ++i)
		if (!h.ignores(to[i], h.id)) h.actions.append(Array::make(String("player_chat"), to[i], h.id, text.left(MAX_CHAT)));
	return h.actions;
}

Variant SocialPlay::faction_request(Dictionary social, const Dictionary &tables, const Dictionary &ctx, int64_t action, const String &name) {
	// RetailSocial._faction_request: the registry window's roster, a registration
	if (!hub_ok(ctx)) return Variant();
	Hub h;
	h.social = social;
	h.tables = tables;
	h.ctx = ctx;
	h.id = int64_t(ctx["id"]);
	if (action == 0) h.effects(SocialChat::roster(h.id, h.name(h.id), h.factions(), h.online_list(), dict(ctx, "hidden"), false));
	else if (action == 1)
		h.effects(FactionBook::register_faction(h.factions(), h.invites(), h.id, h.name(h.id), name, h.character_of(h.id),
				int64_t(tables.get("registry_price", (int64_t)50000))));
	return h.actions;
}

Variant SocialPlay::tick(Dictionary social, const Dictionary &tables, const Dictionary &ctx) {
	// RetailSocial._name_check (the owner's and admins' name hues are not here)
	Hub h;
	h.social = social;
	h.tables = tables;
	h.ctx = ctx;
	Dictionary state;
	state["names"] = book(social, "names");
	state["invites"] = book(social, "invites");
	state["reply_to"] = book(social, "reply_to");
	const Array here = h.located_ids();
	Dictionary usernames;
	for (int64_t i = 0; i < here.size(); ++i) usernames[here[i]] = h.name(here[i]);
	const Variant steps_v = SocialTick::tick(state, h.online_ids(), here, usernames, h.factions(), Variant(ctx.get("host_mode", false)).booleanize());
	if (!is_list(steps_v)) return Variant();
	const Array steps = steps_v;
	for (int64_t i = 0; i < steps.size(); ++i) {
		if (!is_list(steps[i])) continue;
		const Array step = steps[i];
		const String what = step[0];
		if (what == String("friends_online")) {
			h.friend_messages(FriendBook::online(book(social, "friends"), dict(ctx, "names"), h.online_ids(), int64_t(step[1]), text_of(step[2])));
			// a login (not a rename): the faction's /flogin message, in
			// faction chat (USER-STATED: "shows up in blue whenever u log
			// in"; the faction colour #00ffec is INFERRED as that blue)
			if (FriendBook::default_player_name(text_of(step[2]))) {
				const String login = FactionBook::login_message(h.factions(), h.name(step[1]));
				if (!login.is_empty()) {
					Dictionary line;
					line["message"] = login;
					line["chattype"] = CHAT_FACTION;
					h.actions.append(Array::make(String("entry"), step[1], line));
				}
			}
		}
		else if (what == String("chatname")) h.actions.append(Array::make(String("control"), step[1], String("chatname"), step[2]));
		else if (what == String("save_factions")) h.actions.append(Array::make(String("save_factions")));
		else if (what == String("faction_check")) {
			const Dictionary character = h.character_of(step[1]);
			if (text_of(character.get("factionname", String())) != text_of(step[3])) h.apply_key(int64_t(step[1]), character, text_of(step[2]));
		}
	}
	return h.actions;
}

Dictionary SocialPlay::factions_data(const Dictionary &factions) {
	Array out;
	const Array keys = factions.keys();
	for (int64_t i = 0; i < keys.size(); ++i) out.append(factions[keys[i]]);
	Dictionary doc;
	doc["version"] = (int64_t)1;
	doc["factions"] = out;
	return doc;
}

Dictionary SocialPlay::load_factions(const Variant &parsed) {
	Dictionary factions;
	if (!is_dict(parsed)) return factions;
	const Variant rows_v = Dictionary(parsed).get("factions", Array());
	if (!is_list(rows_v)) return factions;
	const Array rows = rows_v;
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (!is_dict(rows[i])) continue;
		const Dictionary faction = rows[i];
		const String name = text_of(faction.get("name", String()));
		if (name.is_empty()) continue;
		Array members;
		const Variant ms = faction.get("members", Array());
		if (is_list(ms)) {
			const Array m = ms;
			for (int64_t k = 0; k < m.size(); ++k) {
				if (!is_dict(m[k])) continue;
				const Dictionary member = m[k];
				const String who = text_of(member.get("name", String()));
				if (who.is_empty()) continue;
				Dictionary row;
				row["name"] = who;
				const Variant rank = member.get("rank", FactionBook::RANK_MEMBER);
				row["rank"] = rank.get_type() == Variant::FLOAT ? (int64_t)double(rank) : int64_t(rank);
				members.append(row);
			}
		}
		if (members.is_empty()) continue;
		Dictionary row;
		row["name"] = name;
		row["members"] = members;
		const Variant login = faction.get("login", String());
		if (login.get_type() == Variant::STRING && !String(login).strip_edges().is_empty()) row["login"] = String(login);
		factions[name.to_lower()] = row;
	}
	return factions;
}

void SocialPlay::_bind_methods() {
	ClassDB::bind_static_method("SocialPlay", D_METHOD("text", "social", "tables", "ctx", "text"), &SocialPlay::text);
	ClassDB::bind_static_method("SocialPlay", D_METHOD("faction_request", "social", "tables", "ctx", "action", "name"), &SocialPlay::faction_request);
	ClassDB::bind_static_method("SocialPlay", D_METHOD("tick", "social", "tables", "ctx"), &SocialPlay::tick);
	ClassDB::bind_static_method("SocialPlay", D_METHOD("tokenize", "source"), &SocialPlay::tokenize);
	ClassDB::bind_static_method("SocialPlay", D_METHOD("denied", "tables", "text"), &SocialPlay::denied);
	ClassDB::bind_static_method("SocialPlay", D_METHOD("factions_data", "factions"), &SocialPlay::factions_data);
	ClassDB::bind_static_method("SocialPlay", D_METHOD("load_factions", "parsed"), &SocialPlay::load_factions);
}
