#include "social_chat.h"

#include "faction_book.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace {

Array error(int64_t id, const String &text) { return Array::make(String("error"), id, text); }
String account(int64_t id) { return String("barsteak-dev-") + String::num_int64(id); }

String rank_name(int64_t rank) {
	if (rank == FactionBook::RANK_OWNER) return "Owner";
	if (rank == FactionBook::RANK_OFFICER) return "Officer";
	return "Member";
}

int64_t online_prefix(const Array &online, const String &text) {
	int64_t best = -1;
	String best_name;
	const String lower = text.strip_edges().to_lower();
	for (int64_t i = 0; i < online.size(); ++i) {
		const Array row = online[i];
		const String name = String(row[1]).to_lower();
		if (name.is_empty() || !(lower == name || lower.begins_with(name + String(" ")))) continue;
		if (best < 0 || name.length() > best_name.length()) {
			best = int64_t(row[0]);
			best_name = String(row[1]);
		}
	}
	return best;
}

int64_t online_id(const Array &online, const String &name) {
	const String lower = name.to_lower();
	for (int64_t i = 0; i < online.size(); ++i) {
		const Array row = online[i];
		if (String(row[1]).to_lower() == lower) return int64_t(row[0]);
	}
	return -1;
}

String name_for(const Array &online, int64_t id) {
	for (int64_t i = 0; i < online.size(); ++i) {
		const Array row = online[i];
		if (int64_t(row[0]) == id) return row[1];
	}
	return "";
}

// _online_members: the located players whose faction is `key`, in order
Array members_online(const Dictionary &factions, const String &key, const Array &located) {
	Array out;
	for (int64_t i = 0; i < located.size(); ++i) {
		const Array row = located[i];
		if (FactionBook::faction_of(factions, row[1]) == key) out.append(row[0]);
	}
	return out;
}

} // namespace

Array SocialChat::tell_command(int64_t id, const String &me, const String &rest, const Array &online, const Dictionary &reply_to) {
	const int64_t target = online_prefix(online, rest);
	if (target < 0) return Array::make(error(id, "Usage: /tell <name> <message> (the player must be online)."));
	const String target_name = name_for(online, target);
	return tell(id, me, target_name, rest.substr(target_name.length()).strip_edges(), online, reply_to);
}

Array SocialChat::tell(int64_t id, const String &me, const String &target_name, const String &message_in, const Array &online,
		const Dictionary &reply_to) {
	const String message = message_in.strip_edges().left(MAX_MESSAGE);
	const int64_t target = online_id(online, target_name);
	if (target < 0) return Array::make(error(id, target_name + String(" is not online.")));
	if (message.is_empty()) return Array::make(error(id, "Type a message after the name."));
	if (target == id) return Array::make(error(id, "That is you."));
	const String target_now = name_for(online, target);
	Dictionary line;
	line["username"] = me;
	line["accountid"] = account(id);
	line["target"] = target_now;
	line["message"] = message;
	line["chattype"] = CHAT_TELL;
	Dictionary replies = reply_to;
	replies[target] = me;
	replies[id] = target_now;
	return Array::make(Array::make(String("entry"), target, line), Array::make(String("entry"), id, line));
}

Array SocialChat::faction_chat(int64_t id, const String &me, const String &message_in, const Dictionary &factions, const Array &located) {
	const String key = FactionBook::faction_of(factions, me);
	if (key.is_empty()) return Array::make(error(id, "You are not in a faction."));
	const String message = message_in.strip_edges().left(MAX_MESSAGE);
	if (message.is_empty()) return Array::make(error(id, "Usage: /fchat <message>"));
	Dictionary line;
	line["username"] = me;
	line["accountid"] = account(id);
	line["message"] = message;
	line["chattype"] = CHAT_FACTION;
	Array out;
	const Array members = members_online(factions, key, located);
	for (int64_t i = 0; i < members.size(); ++i) out.append(Array::make(String("entry"), members[i], line));
	return out;
}

Array SocialChat::faction_summary(int64_t id, const String &me, const Dictionary &factions, const Dictionary &invites, const Array &located,
		const Array &help) {
	const String key = FactionBook::faction_of(factions, me);
	Array lines;
	if (key.is_empty()) lines.append(String("You are not in a faction."));
	else {
		const Dictionary faction = factions[key];
		lines.append(String(faction["name"]) + String(": ") + rank_name(FactionBook::rank(factions, key, me)) + String(", ") +
				String::num_int64(Array(faction["members"]).size()) + String(" member(s), ") +
				String::num_int64(members_online(factions, key, located).size()) + String(" online."));
	}
	if (invites.has(id) && factions.has(invites[id]))
		lines.append(String("Invite pending from ") + String(Dictionary(factions[invites[id]])["name"]) + String(": /accept or /decline."));
	lines.append_array(help);
	return Array::make(Array::make(String("info"), id, lines));
}

// /faction ("List online faction members", the original /help); the words
// are INFERRED. `located` without the invisible admins
Array SocialChat::online_faction(int64_t id, const String &me, const Dictionary &factions, const Dictionary &invites, const Array &located) {
	const String key = FactionBook::faction_of(factions, me);
	Array lines;
	if (key.is_empty()) lines.append(String("You are not in a faction."));
	else {
		const Dictionary faction = factions[key];
		const Array members = members_online(factions, key, located);
		PackedStringArray names;
		for (int64_t i = 0; i < members.size(); ++i) names.append(name_for(located, members[i]));
		lines.append(String(faction["name"]) + String(": ") + String::num_int64(names.size()) +
				(names.size() == 1 ? String(" member online: ") : String(" members online: ")) + String(", ").join(names));
	}
	if (invites.has(id) && factions.has(invites[id])) {
		const String invited = Dictionary(factions[invites[id]])["name"];
		lines.append(String("Invite pending from ") + invited + String(": /join ") + invited);
	}
	return Array::make(Array::make(String("info"), id, lines));
}

PackedStringArray SocialChat::roster_lines(const String &key, const Dictionary &factions, const Array &online) {
	PackedStringArray lines;
	if (key.is_empty()) {
		lines.push_back("You are not in a faction.");
		return lines;
	}
	const Dictionary faction = factions[key];
	const Array members = faction["members"];
	lines.push_back(String(faction["name"]) + String(" (") + String::num_int64(members.size()) + String("):"));
	for (int64_t rank : { FactionBook::RANK_OWNER, FactionBook::RANK_OFFICER, FactionBook::RANK_MEMBER }) {
		for (int64_t i = 0; i < members.size(); ++i) {
			const Dictionary m = members[i];
			if (int64_t(m["rank"]) != rank) continue;
			lines.push_back(String(m["name"]) + String(" - ") + rank_name(rank) + (online_id(online, m["name"]) < 0 ? String() : String(" (online)")));
		}
	}
	return lines;
}

Array SocialChat::roster(int64_t id, const String &me, const Dictionary &factions, const Array &online, const Dictionary &hidden, bool admin) {
	const String key = FactionBook::faction_of(factions, me);
	Dictionary data;
	if (key.is_empty()) {
		data["code"] = RC_NOT_IN_FACTION;
		return Array::make(Array::make(String("roster"), id, data));
	}
	Array members;
	const Array listed = Dictionary(factions[key])["members"];
	for (int64_t i = 0; i < listed.size(); ++i) {
		const Dictionary m = listed[i];
		int64_t at = online_id(online, m["name"]);
		// an invisible admin (retail_game.gd set_hidden) is offline to others
		if (at >= 0 && at != id && hidden.has(at) && !admin) at = -1;
		Dictionary row;
		row["username"] = m["name"];
		row["rank"] = int64_t(m["rank"]);
		row["online"] = at >= 0;
		if (at >= 0) row["accountid"] = account(at);
		members.append(row);
	}
	Dictionary listing;
	listing["name"] = Dictionary(factions[key])["name"];
	listing["member"] = members;
	data["code"] = int64_t(0);
	data["roster"] = listing;
	return Array::make(Array::make(String("roster"), id, data));
}

void SocialChat::_bind_methods() {
	ClassDB::bind_static_method("SocialChat", D_METHOD("tell_command", "id", "me", "rest", "online", "reply_to"), &SocialChat::tell_command);
	ClassDB::bind_static_method("SocialChat", D_METHOD("tell", "id", "me", "target_name", "message", "online", "reply_to"), &SocialChat::tell);
	ClassDB::bind_static_method("SocialChat", D_METHOD("faction_chat", "id", "me", "message", "factions", "located"), &SocialChat::faction_chat);
	ClassDB::bind_static_method("SocialChat", D_METHOD("faction_summary", "id", "me", "factions", "invites", "located", "help"), &SocialChat::faction_summary);
	ClassDB::bind_static_method("SocialChat", D_METHOD("roster_lines", "key", "factions", "online"), &SocialChat::roster_lines);
	ClassDB::bind_static_method("SocialChat", D_METHOD("online_faction", "id", "me", "factions", "invites", "located"), &SocialChat::online_faction);
	ClassDB::bind_static_method("SocialChat", D_METHOD("roster", "id", "me", "factions", "online", "hidden", "admin"), &SocialChat::roster);
}
