#include "friend_book.h"

#include "script_values.h"
#include "social_route.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string_name.hpp>

using namespace godot;
using namespace script_values;

namespace friend_book {

struct World {
	Dictionary players;
	Dictionary names;
	Array online;
	Dictionary profiles;
	Array out;
};

String name_of(const World &w, const Variant &id) { return w.names.has(id) ? String(w.names[id]) : String(); }

int64_t find_online(const World &w, const String &name) {
	const String lower = name.strip_edges().to_lower();
	if (lower.is_empty()) return -1;
	for (int64_t i = 0; i < w.online.size(); ++i)
		if (name_of(w, w.online[i]).to_lower() == lower) return as_int(w.online[i]);
	return -1;
}

Array list_of(const World &w, const String &name, const char *key) {
	if (name.is_empty() || !w.players.has(name.to_lower())) return Array();
	return Dictionary(w.players[name.to_lower()]).get(key, Array());
}
Array friends_of(const World &w, const String &name) { return list_of(w, name, "friends"); }
Array ignores_of(const World &w, const String &name) { return list_of(w, name, "ignores"); }

// the owner's entry with `key` (friends or ignores) set to `list`; an entry
// with neither list left goes from the store
void set_list(World &w, const String &owner, const char *key, const Array &list) {
	const String lower = owner.to_lower();
	Dictionary entry = w.players.has(lower) ? Dictionary(w.players[lower]) : Dictionary();
	entry["name"] = owner;
	if (list.is_empty()) entry.erase(key);
	else entry[key] = list;
	if (Array(entry.get("friends", Array())).is_empty() && Array(entry.get("ignores", Array())).is_empty()) w.players.erase(lower);
	else w.players[lower] = entry;
}

int64_t index_of(const Array &list, const String &name) {
	const String lower = name.strip_edges().to_lower();
	for (int64_t i = 0; i < list.size(); ++i)
		if (String(list[i]).to_lower() == lower) return i;
	return -1;
}

// an account the server has seen: a save in --profiles, or a list of its own
bool known_offline(const World &w, const String &name) {
	const String lower = name.strip_edges().to_lower();
	if (w.players.has(lower)) return true;
	if (lower.is_empty()) return false;
	return w.profiles.has(FriendBook::profile_stem(name));
}

void info(World &w, int64_t id, const String &text, bool error = false) { w.out.append(Array::make(String("chat"), id, text, error)); }

void friend_line(World &w, int64_t id, const String &text) {
	Dictionary line;
	line["message"] = text;
	line["chattype"] = FriendBook::CHAT_FRIEND;
	w.out.append(Array::make(String("friend_line"), id, line));
}

void save(World &w) { w.out.append(Array::make(String("save"))); }

// the online account ids of a list's players
Array online_accounts(const World &w, const Array &list) {
	Array accounts;
	for (int64_t i = 0; i < list.size(); ++i) {
		const int64_t other = find_online(w, list[i]);
		if (other >= 0) accounts.append(String("barsteak-dev-") + num(other));
	}
	return accounts;
}

// UserLinksMessage (0x2B): the whole lists, online friends' and ignored
// players' account ids (MEASURED: UserLinks::update ORs ignoreid 1 and
// friendid 2 into each account's bits)
void send_links(World &w, int64_t id) {
	const String me = name_of(w, id);
	Dictionary links;
	links["friendid"] = online_accounts(w, friends_of(w, me));
	links["ignoreid"] = online_accounts(w, ignores_of(w, me));
	w.out.append(Array::make(String("links"), id, links));
}

// the online friends' names (not the player)
PackedStringArray friends_awake(const World &w, int64_t id) {
	const Array list = friends_of(w, name_of(w, id));
	PackedStringArray awake;
	for (int64_t i = 0; i < list.size(); ++i) {
		const int64_t other = find_online(w, list[i]);
		if (other >= 0 && other != id) awake.append(name_of(w, other));
	}
	return awake;
}

// MEASURED for one ("1 friend online: Venum", CHAT_FRIEND, no username)
String awake_line(const PackedStringArray &awake) {
	return num(awake.size()) + (awake.size() == 1 ? String(" friend online: ") : String(" friends online: ")) + String(", ").join(awake);
}

void add(World &w, int64_t id, const String &p_name) {
	const String owner = name_of(w, id);
	String name = p_name.strip_edges();
	if (owner.is_empty()) {
		info(w, id, "Your name is not known yet; try again in a moment.", true);
		return;
	}
	if (name.is_empty()) {
		info(w, id, "Usage: /friend <name>", true);
		return;
	}
	// RC_IS_SELF
	if (name.to_lower() == owner.to_lower()) {
		info(w, id, "You can not add yourself as a friend.", true);
		return;
	}
	const int64_t target = find_online(w, name);
	if (target >= 0) name = name_of(w, target);
	// RC_UNKNOWN_USERNAME: an online player, or one with an account here
	else if (!known_offline(w, name)) {
		info(w, id, String("No player named ") + name + String("."), true);
		return;
	}
	Array list = friends_of(w, owner);
	// RC_IS_ALREADY
	const int64_t at = index_of(list, name);
	if (at >= 0) {
		info(w, id, String(list[at]) + String(" is already your friend."), true);
		return;
	}
	if (list.size() >= FriendBook::MAX_FRIENDS) {
		info(w, id, String("You have ") + num(FriendBook::MAX_FRIENDS) + String(" friends already."), true);
		return;
	}
	list.append(name);
	set_list(w, owner, "friends", list);
	save(w);
	info(w, id, name + String(" is now your friend."));
	send_links(w, id);
}

void remove(World &w, int64_t id, const String &p_name) {
	const String owner = name_of(w, id);
	String name = p_name.strip_edges();
	if (name.is_empty()) {
		info(w, id, "Usage: /unfriend <name>", true);
		return;
	}
	Array list = friends_of(w, owner);
	const int64_t at = index_of(list, name);
	// RC_IS_NOT
	if (at < 0) {
		info(w, id, name + String(" is not your friend."), true);
		return;
	}
	name = String(list[at]);
	list.remove_at(at);
	set_list(w, owner, "friends", list);
	save(w);
	info(w, id, name + String(" is no longer your friend."));
	send_links(w, id);
}

void list(World &w, int64_t id) {
	const Array list = friends_of(w, name_of(w, id));
	if (list.is_empty()) {
		info(w, id, "You have no friends listed. /friend <name> adds one.");
		return;
	}
	PackedStringArray shown;
	int64_t awake = 0;
	for (int64_t i = 0; i < list.size(); ++i) {
		const bool on = find_online(w, list[i]) >= 0;
		awake += on ? 1 : 0;
		shown.append(String(list[i]) + (on ? String(" (online)") : String()));
	}
	info(w, id, String("Friends (") + num(list.size()) + String(", ") + num(awake) + String(" online): ") + String(", ").join(shown));
	info(w, id, "/friend <name> adds, /unfriend <name> removes.");
}

// /friends ("List online friends", the original /help): the login line's
// words (INFERRED for the command; none online: INFERRED), as a command's
// reply (white since 2026-11-30, not the login line's friend green)
void online_friends(World &w, int64_t id) {
	const PackedStringArray awake = friends_awake(w, id);
	info(w, id, awake.is_empty() ? String("No friends online.") : awake_line(awake));
}

// /ignore <name> ("Ignore a player", the original /help). The replies'
// words are INFERRED; the client's ResponseCode enum has RC_UNKNOWN_USERNAME,
// RC_IS_ALREADY, RC_IS_NOT and RC_IS_SELF (MEASURED that they existed)
void list_ignores(World &w, int64_t id) {
	const Array list = ignores_of(w, name_of(w, id));
	if (list.is_empty()) {
		info(w, id, "You are not ignoring anyone. /ignore <name> ignores a player.");
		return;
	}
	PackedStringArray shown;
	for (int64_t i = 0; i < list.size(); ++i) shown.append(String(list[i]));
	info(w, id, String("Ignoring (") + num(list.size()) + String("): ") + String(", ").join(shown));
}

void ignore(World &w, int64_t id, const String &p_name) {
	const String owner = name_of(w, id);
	String name = p_name.strip_edges();
	if (owner.is_empty()) {
		info(w, id, "Your name is not known yet; try again in a moment.", true);
		return;
	}
	if (name.is_empty()) {
		list_ignores(w, id);
		return;
	}
	if (name.to_lower() == owner.to_lower()) {
		info(w, id, "You can not ignore yourself.", true);
		return;
	}
	const int64_t target = find_online(w, name);
	if (target >= 0) name = name_of(w, target);
	else if (!known_offline(w, name)) {
		info(w, id, String("No player named ") + name + String("."), true);
		return;
	}
	Array list = ignores_of(w, owner);
	const int64_t at = index_of(list, name);
	if (at >= 0) {
		info(w, id, String("You are already ignoring ") + String(list[at]) + String("."), true);
		return;
	}
	if (list.size() >= FriendBook::MAX_IGNORES) {
		info(w, id, String("You are ignoring ") + num(FriendBook::MAX_IGNORES) + String(" players already."), true);
		return;
	}
	list.append(name);
	set_list(w, owner, "ignores", list);
	save(w);
	info(w, id, String("You are now ignoring ") + name + String("."));
	send_links(w, id);
}

void unignore(World &w, int64_t id, const String &p_name) {
	const String owner = name_of(w, id);
	String name = p_name.strip_edges();
	if (name.is_empty()) {
		info(w, id, "Usage: /unignore <name>", true);
		return;
	}
	Array list = ignores_of(w, owner);
	const int64_t at = index_of(list, name);
	if (at < 0) {
		info(w, id, String("You are not ignoring ") + name + String("."), true);
		return;
	}
	name = String(list[at]);
	list.remove_at(at);
	set_list(w, owner, "ignores", list);
	save(w);
	info(w, id, String("You are no longer ignoring ") + name + String("."));
	send_links(w, id);
}

bool world_ok(const Dictionary &players, const Dictionary &names, const Array &online) {
	const Array rows = players.values();
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (rows[i].get_type() != Variant::DICTIONARY) return false;
		for (const char *key : { "friends", "ignores" }) {
			const Variant listed = Dictionary(rows[i]).get(key, Array());
			if (listed.get_type() != Variant::ARRAY) return false;
			const Array list = listed;
			for (int64_t j = 0; j < list.size(); ++j)
				if (!str_ok(list[j])) return false;
		}
	}
	const Array ids = names.values();
	for (int64_t i = 0; i < ids.size(); ++i)
		if (!str_ok(ids[i])) return false;
	for (int64_t i = 0; i < online.size(); ++i)
		if (!num_ok(online[i])) return false;
	return true;
}

} // namespace friend_book

using namespace friend_book;

String FriendBook::profile_stem(const String &name) {
	// (as StarBreakServer::attach_profile names a save)
	const String lower = name.strip_edges().to_lower();
	String stem;
	for (int64_t i = 0; i < lower.length(); ++i) {
		const char32_t c = lower[i];
		stem += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ? String::chr(c) : String("_");
	}
	return stem;
}

bool FriendBook::default_player_name(const String &name) {
	// StarBreakServer::default_player_name: a name the server gives a session
	return name.is_empty() || name == String("Player") || name.begins_with("Tester ");
}

Array FriendBook::command(Dictionary players, const Dictionary &names, const Array &online, const Dictionary &profiles, int64_t id,
		const String &p_command, const String &p_rest) {
	if (!world_ok(players, names, online)) return Array();
	World w{ players, names, online, profiles, Array() };
	const String command = p_command.to_lower();
	const String rest = p_rest.strip_edges();
	const String word = rest.get_slice(" ", 0).to_lower();
	const String after = rest.contains(" ") ? rest.substr(rest.find(" ") + 1).strip_edges() : String();
	bool handled = true;
	if (command == String("friends")) online_friends(w, id);
	else if (command == String("unfriend")) remove(w, id, rest);
	else if (command == String("ignore")) ignore(w, id, rest);
	else if (command == String("unignore")) unignore(w, id, rest);
	else if (command != String("friend")) handled = false;
	else if (rest.is_empty() || word == String("list")) list(w, id);
	else if (word == String("add") && !after.is_empty()) add(w, id, after);
	else if ((word == String("remove") || word == String("delete")) && !after.is_empty()) remove(w, id, after);
	else add(w, id, rest);
	return Array::make(handled, w.out);
}

Array FriendBook::online(Dictionary players, const Dictionary &names, const Array &p_online, int64_t id, const String &previous) {
	if (!world_ok(players, names, p_online)) return Array();
	World w{ players, names, p_online, Dictionary(), Array() };
	const String name = name_of(w, id);
	if (name.is_empty()) return w.out;
	const String key = name.to_lower(), old = previous.to_lower();
	if (!old.is_empty() && old != key && players.has(old) && !players.has(key)) {
		Dictionary entry = players[old];
		entry["name"] = name;
		players.erase(old);
		players[key] = entry;
		save(w);
	}
	// others' lists name this player too (a /set name rename keeps them; a
	// name the server gives each session is not a player's own)
	if (!old.is_empty() && old != key && !default_player_name(previous)) {
		bool changed = false;
		const Array keys = players.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			Dictionary entry = players[keys[i]];
			for (const char *field : { "friends", "ignores" }) {
				Array list = entry.get(field, Array());
				const int64_t at = index_of(list, previous);
				if (at < 0 || index_of(list, name) >= 0) continue;
				list[at] = name;
				entry[field] = list;
				changed = true;
			}
			players[keys[i]] = entry;
		}
		if (changed) save(w);
	}
	// MEASURED for one ("1 friend online: Venum", CHAT_FRIEND, no username)
	const PackedStringArray awake = friends_awake(w, id);
	if (!awake.is_empty()) friend_line(w, id, awake_line(awake));
	send_links(w, id);
	// those who marked this player: a notice and the new account id; those
	// ignoring them: the new account id
	for (int64_t i = 0; i < p_online.size(); ++i) {
		const int64_t other = as_int(p_online[i]);
		if (other == id) continue;
		const bool marked = index_of(friends_of(w, name_of(w, other)), name) >= 0;
		const bool ignoring = index_of(ignores_of(w, name_of(w, other)), name) >= 0;
		if (marked) friend_line(w, other, name + String(" is online."));
		if (marked || ignoring) send_links(w, other);
	}
	return w.out;
}

bool FriendBook::ignoring(const Dictionary &players, const String &who, const String &speaker) {
	if (who.is_empty() || speaker.is_empty() || !players.has(who.to_lower())) return false;
	const Variant listed = Dictionary(players[who.to_lower()]).get("ignores", Array());
	return listed.get_type() == Variant::ARRAY && index_of(Array(listed), speaker) >= 0;
}

Dictionary FriendBook::lists(const Dictionary &players) {
	Dictionary out;
	const Array keys = players.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary entry = players[keys[i]];
		out[entry.get("name", keys[i])] = Array(entry.get("friends", Array())).duplicate();
	}
	return out;
}

// {"version": 1, "players": [{"name": "Alice", "friends": ["Bob"]}]}
Dictionary FriendBook::store_data(const Dictionary &players) {
	Dictionary data;
	data["version"] = (int64_t)1;
	data["players"] = players.values();
	return data;
}

Dictionary FriendBook::load_data(const Variant &parsed) {
	Dictionary players;
	if (parsed.get_type() != Variant::DICTIONARY) return players;
	const Variant rows_v = Dictionary(parsed).get("players", Array());
	if (rows_v.get_type() != Variant::ARRAY) return players;
	const Array rows = rows_v;
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (rows[i].get_type() != Variant::DICTIONARY) continue;
		const Dictionary row = rows[i];
		const String name = row.get("name", "");
		Array list;
		const Variant stored_v = row.get("friends", Array());
		const Array stored = stored_v.get_type() == Variant::ARRAY ? Array(stored_v) : Array();
		for (int64_t j = 0; j < stored.size(); ++j)
			if (!String(stored[j]).strip_edges().is_empty() && index_of(list, stored[j]) < 0) list.append(String(stored[j]).strip_edges());
		Array ignores;
		const Variant ignored_v = row.get("ignores", Array());
		const Array ignored = ignored_v.get_type() == Variant::ARRAY ? Array(ignored_v) : Array();
		for (int64_t j = 0; j < ignored.size(); ++j)
			if (!String(ignored[j]).strip_edges().is_empty() && index_of(ignores, ignored[j]) < 0) ignores.append(String(ignored[j]).strip_edges());
		if (name.strip_edges().is_empty() || (list.is_empty() && ignores.is_empty())) continue;
		Dictionary entry;
		entry["name"] = name.strip_edges();
		if (!list.is_empty()) entry["friends"] = list;
		if (!ignores.is_empty()) entry["ignores"] = ignores;
		players[name.strip_edges().to_lower()] = entry;
	}
	return players;
}

void FriendBook::_bind_methods() {
	ClassDB::bind_static_method("FriendBook", D_METHOD("command", "players", "names", "online", "profiles", "id", "command", "rest"), &FriendBook::command);
	ClassDB::bind_static_method("FriendBook", D_METHOD("online", "players", "names", "online", "id", "previous"), &FriendBook::online);
	ClassDB::bind_static_method("FriendBook", D_METHOD("lists", "players"), &FriendBook::lists);
	ClassDB::bind_static_method("FriendBook", D_METHOD("store_data", "players"), &FriendBook::store_data);
	ClassDB::bind_static_method("FriendBook", D_METHOD("load_data", "parsed"), &FriendBook::load_data);
	ClassDB::bind_static_method("FriendBook", D_METHOD("profile_stem", "name"), &FriendBook::profile_stem);
	ClassDB::bind_static_method("FriendBook", D_METHOD("default_player_name", "name"), &FriendBook::default_player_name);
}

// ------------------------------------------------------- the name check

Variant SocialTick::tick(Dictionary state, const Array &online, const Array &here, const Dictionary &usernames, Dictionary factions, bool host_mode) {
	for (const char *k : { "names", "invites", "reply_to" })
		if (!state.has(k) || state[k].get_type() != Variant::DICTIONARY) return Variant();
	Dictionary names = state["names"];
	Dictionary invites = state["invites"];
	Dictionary reply_to = state["reply_to"];
	// the faction books and every name, read before anything changes
	if (SocialRoute::faction_of(String::chr(1), factions).get_type() == Variant::NIL) return Variant();
	for (int64_t i = 0; i < here.size(); ++i) {
		if (usernames.has(here[i]) && !str_ok(usernames[here[i]])) return Variant();
		if (names.has(here[i]) && !str_ok(names[here[i]])) return Variant();
	}
	const Array fkeys = factions.keys();
	for (int64_t i = 0; i < fkeys.size(); ++i) {
		const Dictionary f = factions[fkeys[i]];
		if (!f.has("name") || !str_ok(f["name"])) return Variant();
	}
	Array actions;
	// forget a player once they leave the server, not on a trip to a room
	// host (snap58: online_ids, not locations)
	const Array known = names.keys();
	for (int64_t i = 0; i < known.size(); ++i) {
		if (online.has(known[i])) continue;
		names.erase(known[i]);
		invites.erase(known[i]);
		reply_to.erase(known[i]);
	}
	for (int64_t i = 0; i < here.size(); ++i) {
		const Variant id = here[i];
		const String name = usernames.has(id) ? String(usernames[id]) : String();
		const String was = names.has(id) ? String(names[id]) : String();
		if (name.is_empty() || was == name) continue;
		names[id] = name;
		// only the hub announces arrivals
		if (!host_mode) actions.append(Array::make(String("friends_online"), id, was));
		actions.append(Array::make(String("chatname"), id, name));
		const String old_key = was.is_empty() ? String() : String(SocialRoute::faction_of(was, factions));
		if (!old_key.is_empty() && String(SocialRoute::faction_of(name, factions)).is_empty()) {
			Dictionary member = SocialRoute::member_of(factions, old_key, was);
			if (member.has("name")) member["name"] = name;
			else member[StringName("name")] = name;
			actions.append(Array::make(String("faction_rename"), old_key, was, name));
			actions.append(Array::make(String("save_factions")));
		}
		const String key = SocialRoute::faction_of(name, factions);
		const String expected = key.is_empty() ? String() : String(Dictionary(factions[key])["name"]);
		actions.append(Array::make(String("faction_check"), id, key, expected));
	}
	return actions;
}

void SocialTick::_bind_methods() {
	ClassDB::bind_static_method("SocialTick", D_METHOD("tick", "state", "online", "here", "usernames", "factions", "host_mode"),
			&SocialTick::tick);
}
