#include "faction_book.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace {

Array effect(const char *kind) { return Array::make(String(kind)); }
Array error(int64_t id, const String &text) { return Array::make(String("error"), id, text); }
Array info(int64_t id, const String &line) { return Array::make(String("info"), id, Array::make(line)); }
Array notice(const String &key, const String &text) { return Array::make(String("notice"), key, text); }
Array apply(int64_t id) { return Array::make(String("apply"), id); }

String rank_name(int64_t rank) {
	if (rank == FactionBook::RANK_OWNER) return "Owner";
	if (rank == FactionBook::RANK_OFFICER) return "Officer";
	return "Member"; // RANK_NAMES has only the three ranks
}

Array members_of(const Dictionary &factions, const String &key) { return Dictionary(factions[key])["members"]; }
String name_of(const Dictionary &faction) { return faction["name"]; }

// _online_prefix: the longest online name `text` starts with (as a word)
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

// _online: the online id of `name`, else -1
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

} // namespace

String FactionBook::faction_of(const Dictionary &factions, const String &name) {
	if (name.is_empty()) return "";
	const String lower = name.to_lower();
	const Array keys = factions.keys();
	for (int64_t k = 0; k < keys.size(); ++k) {
		const Array members = Dictionary(factions[keys[k]])["members"];
		for (int64_t i = 0; i < members.size(); ++i)
			if (String(Dictionary(members[i])["name"]).to_lower() == lower) return keys[k];
	}
	return "";
}

Dictionary FactionBook::member(const Dictionary &factions, const String &key, const String &name) {
	const Array members = Dictionary(factions.get(key, Dictionary())).get("members", Array());
	const String lower = name.strip_edges().to_lower();
	for (int64_t i = 0; i < members.size(); ++i) {
		const Dictionary m = members[i];
		if (String(m["name"]).to_lower() == lower) return m;
	}
	return Dictionary();
}

int64_t FactionBook::rank(const Dictionary &factions, const String &key, const String &name) {
	const Dictionary m = member(factions, key, name);
	return !m.is_empty() ? int64_t(m["rank"]) : -1;
}

void FactionBook::remove(const Dictionary &factions, const String &key, const String &name) {
	Array members = members_of(factions, key);
	const String lower = name.to_lower();
	for (int64_t i = members.size() - 1; i >= 0; --i)
		if (String(Dictionary(members[i])["name"]).to_lower() == lower) members.remove_at(i);
}

String FactionBook::name_problem(const String &name) {
	if (name.is_empty()) return "Faction name can not be empty.";
	if (name.length() < FACTION_NAME_MIN || name.length() > FACTION_NAME_MAX)
		return "A faction name is " + String::num_int64(FACTION_NAME_MIN) + String(" to ") + String::num_int64(FACTION_NAME_MAX) + String(" characters.");
	for (int64_t i = 0; i < name.length(); ++i) {
		const char32_t c = name[i];
		if (!(c == ' ' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
			return "A faction name uses letters, digits and spaces.";
	}
	if (name.contains("  ")) return "A faction name has single spaces.";
	return "";
}

Array FactionBook::register_faction(const Dictionary &factions, const Dictionary &invites, int64_t id, const String &me, const String &requested,
		const Dictionary &character, int64_t price) {
	Array out;
	Dictionary f = factions, inv = invites;
	const String name = requested.strip_edges();
	if (!faction_of(f, me).is_empty()) return Array::make(error(id, "You are already in a faction. /leave first."));
	const String problem = name_problem(name);
	if (!problem.is_empty()) return Array::make(error(id, problem));
	if (f.has(name.to_lower())) return Array::make(error(id, "The faction name " + name + String(" is taken.")));
	Dictionary ch = character;
	Dictionary account = ch.get("accountprops", Dictionary());
	if (int64_t(account.get("ec", 0)) < price) return Array::make(error(id, "Registering a faction costs " + String::num_int64(price) + String(" EC.")));
	account["ec"] = int64_t(account.get("ec", 0)) - price;
	ch["accountprops"] = account;
	Dictionary owner;
	owner["name"] = me;
	owner["rank"] = RANK_OWNER;
	Dictionary faction;
	faction["name"] = name;
	faction["members"] = Array::make(owner);
	f[name.to_lower()] = faction;
	inv.erase(id);
	out.append(effect("save"));
	out.append(Array::make(String("apply"), id, ch));
	out.append(notice(name.to_lower(), me + String(" registered the faction ") + name + String(".")));
	return out;
}

Array FactionBook::invite(const Dictionary &factions, const Dictionary &invites, int64_t id, const String &me, const String &rest, const Array &online) {
	Dictionary inv = invites;
	const String key = faction_of(factions, me);
	if (key.is_empty()) return Array::make(error(id, "You are not in a faction."));
	if (rank(factions, key, me) < RANK_OFFICER) return Array::make(error(id, "Only the owner and officers can invite."));
	const int64_t target = online_prefix(online, rest);
	if (target < 0) return Array::make(error(id, "Usage: /invite <name> (the player must be online)."));
	if (target == id) return Array::make(error(id, "That is you."));
	const String target_name = name_for(online, target);
	if (!faction_of(factions, target_name).is_empty()) return Array::make(error(id, target_name + String(" is already in a faction.")));
	const Dictionary faction = factions[key];
	if (members_of(factions, key).size() >= MAX_MEMBERS)
		return Array::make(error(id, name_of(faction) + String(" is full (") + String::num_int64(MAX_MEMBERS) + String(" members).")));
	inv[target] = key;
	Array out;
	out.append(info(target, me + String(" invited you to the faction ") + name_of(faction) + String(". Type /join ") + name_of(faction) + String(" to join.")));
	out.append(info(id, "Invited " + target_name + String(" to ") + name_of(faction) + String(".")));
	return out;
}

Array FactionBook::accept(const Dictionary &factions, const Dictionary &invites, int64_t id, const String &me) {
	Dictionary inv = invites;
	const String key = inv.get(id, "");
	inv.erase(id);
	if (key.is_empty() || !factions.has(key)) return Array::make(error(id, "You have no faction invite."));
	if (!faction_of(factions, me).is_empty()) return Array::make(error(id, "You are already in a faction."));
	if (members_of(factions, key).size() >= MAX_MEMBERS) return Array::make(error(id, name_of(factions[key]) + String(" is full.")));
	Dictionary m;
	m["name"] = me;
	m["rank"] = RANK_MEMBER;
	members_of(factions, key).append(m);
	return Array::make(effect("save"), apply(id), notice(key, me + String(" joined the faction.")));
}

// /join <faction name> ("Join a faction", the original /help): the faction
// that invited you (INFERRED: an invite is needed, as /accept; the replies
// are ours)
Array FactionBook::join(const Dictionary &factions, const Dictionary &invites, int64_t id, const String &me, const String &rest) {
	const String wanted = rest.strip_edges();
	if (wanted.is_empty()) return Array::make(error(id, "Usage: /join <faction name>"));
	if (!faction_of(factions, me).is_empty()) return Array::make(error(id, "You are already in a faction. /leave first."));
	const String key = wanted.to_lower();
	if (!factions.has(key)) return Array::make(error(id, "No faction is named " + wanted + String(".")));
	if (String(invites.get(id, "")) != key) return Array::make(error(id, "You have not been invited to " + name_of(factions[key]) + String(".")));
	return accept(factions, invites, id, me);
}

// /flogin <message> ("Set login message for faction", the original /help):
// each member sees it in faction chat when they log in (USER-STATED
// 2026-11-30: "a message that shows up in blue whenever u log in"). Who may
// set it, the limit and that an empty one clears it: INFERRED
Array FactionBook::set_login(const Dictionary &factions, int64_t id, const String &me, const String &rest) {
	const String key = faction_of(factions, me);
	if (key.is_empty()) return Array::make(error(id, "You are not in a faction."));
	if (rank(factions, key, me) < RANK_OFFICER) return Array::make(error(id, "Only the owner and officers can set the login message."));
	Dictionary faction = factions[key];
	const String message = rest.strip_edges().left(MAX_LOGIN);
	if (message.is_empty()) {
		if (!faction.has("login")) return Array::make(error(id, "Usage: /flogin <message>"));
		faction.erase("login");
		return Array::make(effect("save"), notice(key, me + String(" cleared the faction login message.")));
	}
	faction["login"] = message;
	return Array::make(effect("save"), notice(key, me + String(" set the faction login message: ") + message));
}

String FactionBook::login_message(const Dictionary &factions, const String &name) {
	const String key = faction_of(factions, name);
	if (key.is_empty()) return "";
	const Variant login = Dictionary(factions[key]).get("login", String());
	return login.get_type() == Variant::STRING ? String(login) : String();
}

Array FactionBook::leave(const Dictionary &factions, int64_t id, const String &me) {
	Dictionary f = factions;
	const String key = faction_of(f, me);
	if (key.is_empty()) return Array::make(error(id, "You are not in a faction."));
	const Dictionary faction = f[key];
	const bool was_owner = rank(f, key, me) == RANK_OWNER;
	remove(f, key, me);
	Array out;
	out.append(apply(id));
	out.append(info(id, "You left " + name_of(faction) + String(".")));
	const Array members = faction["members"];
	if (members.is_empty()) {
		out.append(info(id, name_of(faction) + String(" had no other members and is disbanded.")));
		f.erase(key);
		out.append(effect("save"));
		return out;
	}
	if (was_owner) {
		Dictionary heir = members[0];
		for (int64_t i = 0; i < members.size(); ++i) {
			const Dictionary m = members[i];
			if (int64_t(m["rank"]) > int64_t(heir["rank"])) heir = m;
		}
		heir["rank"] = RANK_OWNER;
		out.append(notice(key, me + String(" left; ") + String(heir["name"]) + String(" now owns the faction.")));
	} else {
		out.append(notice(key, me + String(" left the faction.")));
	}
	out.append(effect("save"));
	return out;
}

Array FactionBook::kick(const Dictionary &factions, int64_t id, const String &me, const String &rest, const Array &online) {
	const String key = faction_of(factions, me);
	if (key.is_empty()) return Array::make(error(id, "You are not in a faction."));
	const Dictionary m = member(factions, key, rest);
	if (m.is_empty()) return Array::make(error(id, "Usage: /remove <member name>"));
	if (String(m["name"]) == me) return Array::make(error(id, "Use /leave to leave."));
	const int64_t mine = rank(factions, key, me);
	if (mine < RANK_OFFICER || int64_t(m["rank"]) >= mine) return Array::make(error(id, "You can only remove lower-ranked members."));
	const String removed = m["name"];
	remove(factions, key, removed);
	Array out;
	out.append(effect("save"));
	const int64_t target = online_id(online, removed);
	if (target >= 0) {
		out.append(apply(target));
		out.append(info(target, "You were removed from " + name_of(factions[key]) + String(".")));
	}
	out.append(notice(key, me + String(" removed ") + removed + String(" from the faction.")));
	return out;
}

Array FactionBook::set_rank(const Dictionary &factions, int64_t id, const String &me, const String &rest, int64_t to_rank) {
	const String key = faction_of(factions, me);
	if (key.is_empty()) return Array::make(error(id, "You are not in a faction."));
	if (rank(factions, key, me) != RANK_OWNER) return Array::make(error(id, "Only the owner can change ranks."));
	Dictionary m = member(factions, key, rest);
	if (m.is_empty()) return Array::make(error(id, String("Usage: /") + (to_rank == RANK_OFFICER ? "promote" : "demote") + String(" <member name>")));
	if (int64_t(m["rank"]) == RANK_OWNER) return Array::make(error(id, "Use /fowner to hand over ownership."));
	if (int64_t(m["rank"]) == to_rank) return Array::make(error(id, String(m["name"]) + String(" is already ") + rank_name(to_rank) + String(".")));
	m["rank"] = to_rank;
	return Array::make(effect("save"), notice(key, String(m["name"]) + String(" is now ") + rank_name(to_rank) + String(".")));
}

Array FactionBook::set_owner(const Dictionary &factions, int64_t id, const String &me, const String &rest) {
	const String key = faction_of(factions, me);
	if (key.is_empty()) return Array::make(error(id, "You are not in a faction."));
	if (rank(factions, key, me) != RANK_OWNER) return Array::make(error(id, "Only the owner can hand over the faction."));
	Dictionary m = member(factions, key, rest);
	if (m.is_empty() || String(m["name"]) == me) return Array::make(error(id, "Usage: /fowner <member name>"));
	m["rank"] = RANK_OWNER;
	Dictionary(member(factions, key, me))["rank"] = RANK_OFFICER;
	return Array::make(effect("save"), notice(key, String(m["name"]) + String(" now owns the faction; ") + me + String(" is an Officer.")));
}

void FactionBook::_bind_methods() {
	ClassDB::bind_static_method("FactionBook", D_METHOD("faction_of", "factions", "name"), &FactionBook::faction_of);
	ClassDB::bind_static_method("FactionBook", D_METHOD("member", "factions", "key", "name"), &FactionBook::member);
	ClassDB::bind_static_method("FactionBook", D_METHOD("rank", "factions", "key", "name"), &FactionBook::rank);
	ClassDB::bind_static_method("FactionBook", D_METHOD("remove", "factions", "key", "name"), &FactionBook::remove);
	ClassDB::bind_static_method("FactionBook", D_METHOD("name_problem", "name"), &FactionBook::name_problem);
	ClassDB::bind_static_method("FactionBook", D_METHOD("register_faction", "factions", "invites", "id", "me", "requested", "character", "price"), &FactionBook::register_faction);
	ClassDB::bind_static_method("FactionBook", D_METHOD("invite", "factions", "invites", "id", "me", "rest", "online"), &FactionBook::invite);
	ClassDB::bind_static_method("FactionBook", D_METHOD("accept", "factions", "invites", "id", "me"), &FactionBook::accept);
	ClassDB::bind_static_method("FactionBook", D_METHOD("join", "factions", "invites", "id", "me", "rest"), &FactionBook::join);
	ClassDB::bind_static_method("FactionBook", D_METHOD("set_login", "factions", "id", "me", "rest"), &FactionBook::set_login);
	ClassDB::bind_static_method("FactionBook", D_METHOD("login_message", "factions", "name"), &FactionBook::login_message);
	ClassDB::bind_static_method("FactionBook", D_METHOD("leave", "factions", "id", "me"), &FactionBook::leave);
	ClassDB::bind_static_method("FactionBook", D_METHOD("kick", "factions", "id", "me", "rest", "online"), &FactionBook::kick);
	ClassDB::bind_static_method("FactionBook", D_METHOD("set_rank", "factions", "id", "me", "rest", "to_rank"), &FactionBook::set_rank);
	ClassDB::bind_static_method("FactionBook", D_METHOD("set_owner", "factions", "id", "me", "rest"), &FactionBook::set_owner);
}
