#include "social_route.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;
using namespace script_values;

namespace social_route {

bool dict_ok(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }

// factions[key].members: a record with an Array of member records (the
// script stops on anything else); `member_ok` a member with a text name
bool members_list(const Variant &faction, Array &out) {
	if (!dict_ok(faction) || !Dictionary(faction).has("members")) return false;
	const Variant members = Dictionary(faction)["members"];
	if (members.get_type() != Variant::ARRAY) return false;
	out = members;
	return true;
}
bool member_ok(const Variant &m) { return dict_ok(m) && Dictionary(m).has("name") && str_ok(Dictionary(m)["name"]); }
bool members_of(const Variant &faction, Array &out) {
	if (!members_list(faction, out)) return false;
	for (int64_t i = 0; i < out.size(); ++i)
		if (!member_ok(out[i])) return false;
	return true;
}

String member_name(const Variant &member) { return String(Dictionary(member)["name"]); }

} // namespace social_route

using namespace social_route;

Array SocialRoute::route(const String &text, const Dictionary &aliases, const Dictionary &subcommands) {
	if (!text.begins_with("/")) return Array();
	String command = text.strip_edges().trim_prefix("/").get_slice(" ", 0).to_lower();
	String rest = text.contains(" ") ? text.substr(text.find(" ") + 1).strip_edges() : String();
	command = String(aliases.get(command, command));
	const String first = rest.get_slice(" ", 0).to_lower();
	if (command == String("faction") && subcommands.has(first)) {
		command = String(subcommands[first]);
		rest = rest.contains(" ") ? rest.substr(rest.find(" ") + 1).strip_edges() : String();
	}
	return Array::make(command, rest);
}

int64_t SocialRoute::online(const String &name, const Dictionary &names) {
	const String wanted = name.to_lower();
	const Array ids = names.keys();
	for (int64_t i = 0; i < ids.size(); ++i)
		if (String(names[ids[i]]).to_lower() == wanted) return int64_t(ids[i]);
	return -1;
}

int64_t SocialRoute::online_prefix(const String &text, const Dictionary &names) {
	// names may contain spaces: the longest match wins
	int64_t best = -1;
	int64_t best_length = 0;
	const String lower = text.strip_edges().to_lower();
	const Array ids = names.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const String name = String(names[ids[i]]).to_lower();
		if (name.is_empty() || !(lower == name || lower.begins_with(name + String(" ")))) continue;
		if (best < 0 || name.length() > best_length) {
			best = int64_t(ids[i]);
			best_length = String(names[ids[i]]).length();
		}
	}
	return best;
}

String SocialRoute::name_problem(const String &name, int64_t min, int64_t max) {
	if (name.is_empty()) return "Faction name can not be empty.";
	if (name.length() < min || name.length() > max)
		return String("A faction name is ") + num(min) + String(" to ") + num(max) + String(" characters.");
	for (int64_t i = 0; i < name.length(); ++i) {
		const char32_t c = name[i];
		if (!(c == ' ' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return "A faction name uses letters, digits and spaces.";
	}
	if (name.contains("  ")) return "A faction name has single spaces.";
	return String();
}

Variant SocialRoute::faction_of(const String &name, const Dictionary &factions) {
	if (name.is_empty()) return String();
	const String wanted = name.to_lower();
	const Array keys = factions.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		Array members;
		if (!members_list(factions[keys[i]], members)) return Variant();
		for (int64_t j = 0; j < members.size(); ++j) {
			if (!member_ok(members[j])) return Variant();
			if (member_name(members[j]).to_lower() == wanted) return keys[i];
		}
	}
	return String();
}

Variant SocialRoute::member_of(const Dictionary &factions, const String &key, const String &name) {
	const Variant faction = factions.get(key, Dictionary());
	if (!dict_ok(faction)) return Variant();
	if (!Dictionary(faction).has("members")) return Dictionary();
	Array members;
	if (!members_list(faction, members)) return Variant();
	const String wanted = name.strip_edges().to_lower();
	for (int64_t j = 0; j < members.size(); ++j) {
		if (!member_ok(members[j])) return Variant();
		if (member_name(members[j]).to_lower() == wanted) return members[j];
	}
	return Dictionary();
}

Variant SocialRoute::rank_of(const Dictionary &factions, const String &key, const String &name) {
	const Variant member = member_of(factions, key, name);
	if (member.get_type() == Variant::NIL) return Variant();
	if (Dictionary(member).is_empty()) return (int64_t)-1;
	if (!Dictionary(member).has("rank") || !num_ok(Dictionary(member)["rank"])) return Variant();
	return as_int(Dictionary(member)["rank"]);
}

Variant SocialRoute::remove_member(Dictionary factions, const String &key, const String &name) {
	if (!factions.has(key)) return Variant();
	Array members;
	if (!members_of(factions[key], members)) return Variant();
	const String wanted = name.to_lower();
	int64_t removed = 0;
	for (int64_t i = members.size() - 1; i >= 0; --i) {
		if (member_name(members[i]).to_lower() == wanted) {
			members.remove_at(i);
			removed += 1;
		}
	}
	return removed;
}

Variant SocialRoute::online_members(const Dictionary &factions, const String &key, const Dictionary &names) {
	Array out;
	const Array ids = names.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Variant of = faction_of(String(names[ids[i]]), factions);
		if (of.get_type() == Variant::NIL) return Variant();
		if (String(of) == key) out.append(ids[i]);
	}
	return out;
}

Array SocialRoute::stale_ids(const Dictionary &names, const Dictionary &locations) {
	Array out;
	const Array ids = names.keys();
	for (int64_t i = 0; i < ids.size(); ++i)
		if (!locations.has(ids[i])) out.append(ids[i]);
	return out;
}

void SocialRoute::_bind_methods() {
	ClassDB::bind_static_method("SocialRoute", D_METHOD("route", "text", "aliases", "subcommands"), &SocialRoute::route);
	ClassDB::bind_static_method("SocialRoute", D_METHOD("online", "name", "names"), &SocialRoute::online);
	ClassDB::bind_static_method("SocialRoute", D_METHOD("online_prefix", "text", "names"), &SocialRoute::online_prefix);
	ClassDB::bind_static_method("SocialRoute", D_METHOD("name_problem", "name", "min", "max"), &SocialRoute::name_problem);
	ClassDB::bind_static_method("SocialRoute", D_METHOD("faction_of", "name", "factions"), &SocialRoute::faction_of);
	ClassDB::bind_static_method("SocialRoute", D_METHOD("member_of", "factions", "key", "name"), &SocialRoute::member_of);
	ClassDB::bind_static_method("SocialRoute", D_METHOD("rank_of", "factions", "key", "name"), &SocialRoute::rank_of);
	ClassDB::bind_static_method("SocialRoute", D_METHOD("remove_member", "factions", "key", "name"), &SocialRoute::remove_member);
	ClassDB::bind_static_method("SocialRoute", D_METHOD("online_members", "factions", "key", "names"), &SocialRoute::online_members);
	ClassDB::bind_static_method("SocialRoute", D_METHOD("stale_ids", "names", "locations"), &SocialRoute::stale_ids);
}
