// The standalone hub's rights (hub_rights.hpp): retail_social.gd's
// permissions, line for line.

#include "hub_rights.hpp"

#include "owner_passphrase.h"
#include "social_route.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cstdio>

using namespace godot;

namespace standalone {

namespace {

Dictionary &table_store() {
	static Dictionary t;
	return t;
}

Array list(const char *key) {
	return HubRights::tables().get(key, Array());
}

bool listed(const char *key, const String &word) {
	return list(key).has(word);
}

bool loopback(const String &address) {
	return address == "127.0.0.1" || address == "::1" || address == "::ffff:127.0.0.1";
}

// options' comma list into a set: each entry stripped, `lower` lowercased
void read_set(Dictionary &out, const Dictionary &options, const char *key, bool lower) {
	const PackedStringArray parts = String(options.get(key, "")).split(",", false);
	for (int64_t i = 0; i < parts.size(); ++i) {
		const String entry = parts[i].strip_edges();
		if (!entry.is_empty()) out[lower ? entry.to_lower() : entry] = true;
	}
}

// RetailSocial._command
String command_of(const String &text) {
	const String body = text.strip_edges().trim_prefix("/");
	return body.get_slice(" ", 0).to_lower();
}

bool hex_digits(const String &n) {
	// String.is_valid_hex_number(false): an optional sign, then hex digits
	const int64_t len = n.length();
	if (len == 0) return false;
	int64_t from = 0;
	if (len != 1 && (n[0] == '+' || n[0] == '-')) ++from;
	if (from >= len) return false;
	for (int64_t i = from; i < len; ++i) {
		const char32_t c = n[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
	}
	return true;
}

// String.is_valid_ip_address (Godot 4)
bool valid_ip(const String &s) {
	if (s.find(":") >= 0) {
		const PackedStringArray ip = s.split(":");
		for (int64_t i = 0; i < ip.size(); ++i) {
			const String n = ip[i];
			if (n.is_empty()) continue;
			if (hex_digits(n)) {
				const int64_t value = n.hex_to_int();
				if (value < 0 || value > 0xffff) return false;
				continue;
			}
			if (!valid_ip(n)) return false;
		}
		return true;
	}
	const PackedStringArray ip = s.split(".");
	if (ip.size() != 4) return false;
	for (int64_t i = 0; i < ip.size(); ++i) {
		const String n = ip[i];
		if (!n.is_valid_int()) return false;
		const int64_t value = n.to_int();
		if (value < 0 || value > 255) return false;
	}
	return true;
}

String num(int64_t value) {
	return String::num_int64(value);
}

Array chat(int64_t id, const String &text, bool error) {
	Array a;
	a.append("chat");
	a.append(id);
	a.append(text);
	a.append(error);
	return a;
}

Array log_line(const String &line) {
	Array a;
	a.append("log");
	a.append(line);
	return a;
}

String join(const Array &items, const String &with) {
	PackedStringArray parts;
	for (int64_t i = 0; i < items.size(); ++i) parts.push_back(String(items[i]));
	return with.join(parts);
}

// a GDScript Array printed with print(): [a, b]
String printed(const Array &items) {
	PackedStringArray parts;
	for (int64_t i = 0; i < items.size(); ++i) parts.push_back(String(items[i]));
	return "[" + String(", ").join(parts) + "]";
}

void write_atomic(const String &path, const String &text) {
	const String temporary = path + ".tmp";
	Ref<FileAccess> file = FileAccess::open(temporary, FileAccess::WRITE);
	if (file.is_null()) {
		UtilityFunctions::push_error("Could not write " + path);
		return;
	}
	file->store_string(text);
	file->close();
	DirAccess::rename_absolute(temporary, path);
}

Dictionary names_of(const std::vector<RightsClient> &online) {
	Dictionary out;
	for (const RightsClient &c : online) out[c.id] = c.name;
	return out;
}

const RightsClient *by_id(const std::vector<RightsClient> &online, int64_t id) {
	for (const RightsClient &c : online)
		if (c.id == id) return &c;
	return nullptr;
}

} // namespace

bool HubRights::load_tables(const String &path, std::string *r_error) {
	const Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(path));
	if (parsed.get_type() != Variant::DICTIONARY || !Dictionary(parsed).has("player_commands")) {
		if (r_error) *r_error = "Could not read " + std::string(path.utf8().get_data());
		return false;
	}
	table_store() = parsed;
	return true;
}

const Dictionary &HubRights::tables() { return table_store(); }

bool HubRights::take_option(const std::string &key, const std::string &value, Dictionary &options, std::string *r_error) {
	static const char *const TEXT[] = { "admins", "admin-accounts", "admin-ips", "semi-admins", "factions", "owner-ips", "owner-accounts",
		"owner-passphrase", "profile", "profiles" };
	for (const char *name : TEXT) {
		if (key == name) {
			options[String(name)] = String::bs_from_utf8(value);
			return true;
		}
	}
	if (key == "max-per-ip") {
		if (value.empty()) return true;
		const String text = String::bs_from_utf8(value);
		if (!text.is_valid_int()) {
			if (r_error) *r_error = "Invalid integer: --max-per-ip=" + value;
			return true;
		}
		options["max_per_ip"] = text.to_int();
		return true;
	}
	if (key == "count-local") {
		options["count_local"] = value == "1" || value == "true";
		return true;
	}
	return false;
}

String HubRights::store_path_for(const Dictionary &options, bool no_persistence) {
	String store = options.get("factions", "");
	if (!store.is_empty()) return store;
	const String profile = options.get("profile", "");
	const String profiles = String(options.get("profiles", "")).trim_suffix("/");
	if (!profile.is_empty()) return profile.get_base_dir().path_join("factions.json");
	if (!profiles.is_empty()) return profiles.get_base_dir().path_join("factions.json");
	if (!no_persistence) return "user://server-factions.json";
	return String();
}

PackedStringArray HubRights::setup(const Dictionary &options, const String &store_path) {
	PackedStringArray lines;
	shared_server = int64_t(double(options.get("max_clients", int64_t(20)))) > 1;
	read_set(admins, options, "admins", true);
	read_set(owner_ips, options, "owner-ips", false);
	owner_ips_configured = owner_ips.duplicate();
	owner_passphrase = String(options.get("owner-passphrase", "")).strip_edges();
	read_set(owner_accounts, options, "owner-accounts", true);
	read_set(admin_accounts, options, "admin-accounts", true);
	read_set(admin_ips, options, "admin-ips", false);
	read_set(semi_admins, options, "semi-admins", true);
	if (store_path.is_empty()) return lines;
	// _load_semi_admins
	semi_store_path = store_path.get_base_dir().path_join("semi-admins.json");
	if (FileAccess::file_exists(semi_store_path)) {
		const Variant data = JSON::parse_string(FileAccess::get_file_as_string(semi_store_path));
		if (data.get_type() == Variant::DICTIONARY) {
			const Array granted = Dictionary(data).get("granted", Array());
			for (int64_t i = 0; i < granted.size(); ++i) semi_granted[String(granted[i])] = true;
			const Array revoked = Dictionary(data).get("revoked", Array());
			for (int64_t i = 0; i < revoked.size(); ++i) semi_revoked[String(revoked[i])] = true;
		}
	}
	lines.push_back("RETAIL_SEMI_ADMINS " + num(semi_admins.size()) + " named, " + num(semi_granted.size()) + " given, " + num(semi_revoked.size()) +
			" taken away (" + semi_store_path + ")");
	// _load_owner_claim
	owner_claim_path = store_path.get_base_dir().path_join("owner-claim.json");
	if (FileAccess::file_exists(owner_claim_path)) {
		const Variant data = JSON::parse_string(FileAccess::get_file_as_string(owner_claim_path));
		if (data.get_type() == Variant::DICTIONARY && !String(Dictionary(data).get("address", "")).is_empty()) {
			owner_claimed = String(Dictionary(data)["address"]);
			owner_ips[owner_claimed] = true;
		}
	}
	const bool usable = !owner_passphrase.is_empty() && OwnerPassphrase::well_formed(owner_passphrase);
	lines.push_back(String("RETAIL_OWNER_CLAIM passphrase=") + (usable ? "set" : (!owner_passphrase.is_empty() ? "unusable" : "none")) +
			" claimed=" + (!owner_claimed.is_empty() ? "yes" : "no"));
	return lines;
}

// ------------------------------------------------------------------ ranks

bool HubRights::is_owner(const RightsClient &c) const {
	if (c.bot) return false;
	if (c.owner_handed >= 0) return c.owner_handed == 1;
	if (owner_ips.has(c.address)) return true;
	return loopback(c.address) && !owner_accounts.is_empty() &&
			(owner_accounts.has(c.account.to_lower()) || owner_accounts.has(c.save_key.to_lower()));
}

bool HubRights::admin_ip(const RightsClient &c) const {
	if (admin_ips.is_empty() || c.bot) return false;
	if (loopback(c.address)) return false;
	return admin_ips.has(c.address);
}

bool HubRights::admin_account(const RightsClient &c) const {
	if (admin_accounts.is_empty() || c.bot) return false;
	if (!loopback(c.address)) return false;
	return admin_accounts.has(c.account.to_lower()) || admin_accounts.has(c.save_key.to_lower());
}

bool HubRights::is_admin(const RightsClient &c) const {
	if (!shared_server || admins.has("*") || is_owner(c)) return true;
	if (c.admin_handed == 1) return true;
	const String save = c.save_key.to_lower();
	return admins.has(c.name.to_lower()) || (!save.is_empty() && admins.has(save)) || admin_account(c) || admin_ip(c);
}

Array HubRights::semi_keys(const RightsClient &c) const {
	Array keys;
	for (const String &key : { c.save_key.to_lower(), c.name.to_lower() }) {
		if (!key.is_empty() && !keys.has(key)) keys.append(key);
	}
	if (loopback(c.address)) {
		const String account = c.account.to_lower();
		if (!account.is_empty() && !keys.has(account)) keys.append(account);
	} else if (!c.address.is_empty()) {
		keys.append(c.address);
	}
	return keys;
}

bool HubRights::is_semi_admin(const RightsClient &c) const {
	if (semi_admins.is_empty() && semi_granted.is_empty()) return false;
	if (c.bot) return false;
	if (c.semi_handed >= 0) return c.semi_handed == 1;
	const Array keys = semi_keys(c);
	for (int64_t i = 0; i < keys.size(); ++i)
		if (semi_revoked.has(keys[i])) return false;
	for (int64_t i = 0; i < keys.size(); ++i)
		if (semi_admins.has(keys[i]) || semi_granted.has(keys[i])) return true;
	return false;
}

bool HubRights::semi_admin_may(const String &text) {
	const PackedStringArray words = text.strip_edges().trim_prefix("/").to_lower().split(" ", false);
	if (words.is_empty()) return false;
	if (listed("semi_admin_commands", words[0])) return true;
	const Dictionary subs = tables().get("semi_admin_subcommands", Dictionary());
	return subs.has(words[0]) && words.size() > 1 && Array(subs[words[0]]).has(words[1]);
}

String HubRights::faction_of(const Dictionary &factions, const String &name) {
	if (name.is_empty()) return String();
	const Array keys = factions.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Array members = Dictionary(factions[keys[i]]).get("members", Array());
		for (int64_t j = 0; j < members.size(); ++j)
			if (String(Dictionary(members[j]).get("name", "")).to_lower() == name.to_lower()) return keys[i];
	}
	return String();
}

String HubRights::semi_tp_denied(const RightsClient &c, const String &text, const DeniedContext &ctx) const {
	const String body = text.strip_edges();
	const String who = body.contains(" ") ? body.substr(body.find(" ") + 1).strip_edges() : String();
	const int64_t other = !who.is_empty() ? SocialRoute::online(who, names_of(ctx.online)) : int64_t(-1);
	if (other < 0 || other == c.id) return String();
	const String mine = faction_of(ctx.factions, c.name);
	if (mine.is_empty()) return "You can only teleport within your faction, and you are not in one.";
	const RightsClient *them = by_id(ctx.online, other);
	const String their_name = them ? them->name : String();
	if (faction_of(ctx.factions, their_name) != mine) return their_name + " is not in your faction.";
	return String();
}

String HubRights::command_denied(const RightsClient &c, const String &text, const DeniedContext &ctx) const {
	const String command = command_of(text);
	if (command == "bot" && shared_server && !is_owner(c)) return "Unknown command '/bot'. Type /help.";
	if (command == "semiadmin" && shared_server && !is_owner(c)) return "Unknown command '/semiadmin'. Type /help.";
	if (command == "roomlock" && shared_server && !is_admin(c)) return "Unknown command '/roomlock'. Type /help.";
	if (listed("room_locked_commands", command) && ctx.room_locked &&
			(listed("player_commands", command) || is_admin(c) || (is_semi_admin(c) && semi_admin_may(text))))
		return "/" + command + " is turned off in this room.";
	if (listed("player_commands", command) || listed("social_commands", command) || is_admin(c)) return String();
	if (is_semi_admin(c)) {
		if (semi_admin_may(text)) return String();
		if (listed("semi_admin_tp", command)) return semi_tp_denied(c, text, ctx);
	}
	return "Unknown command '/" + command + "'. Type /help.";
}

// --------------------------------------------------------------- commands

Array HubRights::owner_command(const RightsClient &c, const String &rest, int64_t now_ms) {
	Array out;
	if (!shared_server) {
		out.append(chat(c.id, "You are already the owner here.", true));
		return out;
	}
	if (owner_passphrase.is_empty() || !OwnerPassphrase::well_formed(owner_passphrase)) {
		out.append(chat(c.id, "Unknown command '/owner'. Type /help.", true));
		return out;
	}
	const String address = c.address;
	if (c.bot || address.is_empty() || loopback(address)) {
		out.append(chat(c.id, "/owner works from the desktop client only.", true));
		return out;
	}
	if (rest.is_empty()) {
		out.append(chat(c.id, "Usage: /owner <passphrase>", true));
		return out;
	}
	const int64_t window = int64_t(double(tables().get("owner_try_window_ms", int64_t(900000))));
	const int64_t limit = int64_t(double(tables().get("owner_tries", int64_t(5))));
	Array tries;
	const Array before = owner_failures.get(address, Array());
	for (int64_t i = 0; i < before.size(); ++i)
		if (now_ms - int64_t(before[i]) < window) tries.append(before[i]);
	owner_failures[address] = tries;
	if (tries.size() >= limit) {
		out.append(log_line("RETAIL_OWNER_CLAIM locked " + num(c.id) + " from " + address));
		out.append(chat(c.id, "Too many wrong tries. Wait 15 minutes.", true));
		return out;
	}
	if (!OwnerPassphrase::verify(rest, owner_passphrase)) {
		tries.append(now_ms);
		owner_failures[address] = tries;
		out.append(log_line("RETAIL_OWNER_CLAIM refused " + num(c.id) + " from " + address + " tries=" + num(tries.size())));
		out.append(chat(c.id, "Wrong passphrase.", true));
		return out;
	}
	owner_failures.erase(address);
	if (!owner_claimed.is_empty() && owner_claimed != address && !owner_ips_configured.has(owner_claimed)) owner_ips.erase(owner_claimed);
	const String previous = owner_claimed;
	owner_claimed = address;
	owner_ips[address] = true;
	save_owner_claim();
	out.append(log_line("RETAIL_OWNER_CLAIM " + num(c.id) + " " + c.name + " owner from " + address + " (was " + (!previous.is_empty() ? previous : String("none")) + ")"));
	out.append(chat(c.id, "You are the owner from this PC now; it is saved. Rejoin for the owner's name colour.", false));
	return out;
}

Array HubRights::semiadmin_command(const RightsClient &c, const String &rest, const std::vector<RightsClient> &online,
		const std::vector<int64_t> &located) {
	Array out;
	if (shared_server && !is_owner(c)) {
		out.append(chat(c.id, "Unknown command '/semiadmin'. Type /help.", true));
		return out;
	}
	const PackedStringArray words = rest.strip_edges().split(" ", false);
	if (words.is_empty() || words[0].to_lower() == "list") {
		Array listed_now;
		for (int64_t other : located) {
			const RightsClient *them = by_id(online, other);
			if (them && is_semi_admin(*them) && !is_admin(*them)) listed_now.append(them->name);
		}
		const int64_t given = semi_admins.size() + semi_granted.size();
		out.append(chat(c.id, "Semi-admins: " + num(given) + " names (" + num(semi_granted.size()) + " given with /semiadmin, " + num(semi_revoked.size()) +
				" taken away).", false));
		out.append(chat(c.id, "Online now: " + (!listed_now.is_empty() ? join(listed_now, ", ") : String("none")), false));
		return out;
	}
	const String first = words[0].to_lower();
	const bool remove = first == "remove" || first == "take" || first == "revoke" || first == "off";
	PackedStringArray tail;
	for (int64_t i = remove ? 1 : 0; i < words.size(); ++i) tail.push_back(words[i]);
	const String target_text = String(" ").join(tail).strip_edges();
	if (target_text.is_empty()) {
		out.append(chat(c.id, "Usage: /semiadmin <player>, /semiadmin remove <player>, /semiadmin list", true));
		return out;
	}
	const int64_t target = SocialRoute::online_prefix(target_text, names_of(online));
	const RightsClient *them = target >= 0 ? by_id(online, target) : nullptr;
	Array keys;
	if (them) keys = semi_keys(*them);
	else keys.append(target_text.to_lower());
	Array kept;
	for (int64_t i = 0; i < keys.size(); ++i)
		if (!valid_ip(String(keys[i]))) kept.append(keys[i]);
	keys = kept;
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (remove) {
			semi_granted.erase(keys[i]);
			semi_revoked[keys[i]] = true;
		} else {
			semi_revoked.erase(keys[i]);
			semi_granted[keys[i]] = true;
		}
	}
	save_semi_admins();
	const String who = them ? them->name : target_text;
	out.append(log_line("RETAIL_SEMI_ADMIN " + String(remove ? "removed" : "given") + " " + printed(keys) + " by " + String::num_int64(c.id)));
	out.append(chat(c.id, who + " " + (remove ? "is no longer a" : "is now a") + " semi-admin" + (them ? "" : " (not online: by that save name)") + ".", false));
	if (them && target != c.id)
		out.append(chat(target, remove ? "Your semi-admin commands were taken away." : "You are now a semi-admin. Type /adminhelp for your commands.", false));
	return out;
}

Array HubRights::announce_command(const RightsClient &c, const String &rest, const std::vector<RightsClient> &online) const {
	Array out;
	if (!is_admin(c)) {
		out.append(chat(c.id, "Unknown command '/announce'. Type /help.", true));
		return out;
	}
	const String message = rest.strip_edges().left(300); // RetailSocial.MAX_MESSAGE
	if (message.is_empty()) {
		out.append(chat(c.id, "Usage: /announce <message>", true));
		return out;
	}
	for (const RightsClient &other : online) {
		Array a;
		a.append("announce");
		a.append(other.id);
		a.append(message);
		out.append(a);
	}
	return out;
}

PackedStringArray HubRights::help(const RightsClient &c) const {
	PackedStringArray lines;
	const Array base = is_admin(c) ? list("command_help") : list("player_help");
	for (int64_t i = 0; i < base.size(); ++i) lines.push_back(base[i]);
	auto append = [&lines](const Array &more) {
		for (int64_t i = 0; i < more.size(); ++i) lines.push_back(more[i]);
	};
	if (shared_server) {
		PackedStringArray kept;
		for (int64_t i = 0; i < lines.size(); ++i)
			if (!lines[i].begins_with("/bot")) kept.push_back(lines[i]);
		lines = kept;
		if (is_owner(c)) {
			append(list("bot_help"));
			append(list("owner_help"));
		}
	}
	append(list("social_help"));
	if (is_admin(c)) append(list("admin_help"));
	else if (is_semi_admin(c)) append(list("semi_admin_help"));
	return lines;
}

// ------------------------------------------------------------ name colours

String HubRights::account_of(int64_t id) {
	return "barsteak-dev-" + String::num_int64(id);
}

String HubRights::owner_ids_value(const std::vector<RightsClient> &online) const {
	PackedStringArray ids;
	for (const RightsClient &c : online)
		if (c.playing && is_owner(c)) ids.push_back(account_of(c.id));
	return String(",").join(ids);
}

String HubRights::admin_ids_value(const std::vector<RightsClient> &online) const {
	if (!shared_server || admins.has("*")) return String();
	Dictionary seen;
	PackedStringArray ids;
	for (const RightsClient &c : online) {
		if (!c.playing || seen.has(c.id)) continue;
		seen[c.id] = true;
		if (!c.bot && !is_owner(c) && is_admin(c)) ids.push_back(account_of(c.id));
	}
	return String(",").join(ids);
}

PackedInt64Array HubRights::hue_due(const String &control, const String &value, const PackedInt64Array &placed, const std::vector<RightsClient> &clients) {
	Dictionary here;
	for (const RightsClient &c : clients)
		if (c.playing) here[c.id] = true;
	Dictionary told = hue_sent.get(control, Dictionary());
	const Array known = told.keys();
	for (int64_t i = 0; i < known.size(); ++i)
		if (!here.has(known[i])) told.erase(known[i]);
	PackedInt64Array out;
	if (control == String(tables().get("owner_hue", "ownerid"))) {
		// _send_owner_ids: the playing clients in the server's order, placed in a room
		for (const RightsClient &c : clients) {
			if (!c.playing || !placed.has(c.id) || (told.has(c.id) && String(told[c.id]) == value)) continue;
			told[c.id] = value;
			out.push_back(c.id);
		}
	} else {
		// NameHues.due: in the rooms' order
		for (int64_t i = 0; i < placed.size(); ++i) {
			const int64_t id = placed[i];
			if (!here.has(id) || (told.has(id) && String(told[id]) == value)) continue;
			told[id] = value;
			out.push_back(id);
		}
	}
	hue_sent[control] = told;
	return out;
}

// ------------------------------------------------------------------ stores

void HubRights::save_semi_admins() const {
	if (semi_store_path.is_empty()) return;
	Dictionary doc;
	doc["version"] = int64_t(1);
	doc["granted"] = semi_granted.keys();
	doc["revoked"] = semi_revoked.keys();
	write_atomic(semi_store_path, JSON::stringify(doc, "\t"));
}

void HubRights::save_owner_claim() const {
	if (owner_claim_path.is_empty()) return;
	Dictionary doc;
	doc["version"] = int64_t(1);
	doc["address"] = owner_claimed;
	doc["claimed_at"] = Time::get_singleton()->get_datetime_string_from_system(true);
	write_atomic(owner_claim_path, JSON::stringify(doc, "\t"));
}

Dictionary HubRights::state() const {
	Dictionary out;
	out["shared_server"] = shared_server;
	out["admins"] = admins.keys();
	out["owner_ips"] = owner_ips.keys();
	out["owner_accounts"] = owner_accounts.keys();
	out["admin_accounts"] = admin_accounts.keys();
	out["admin_ips"] = admin_ips.keys();
	out["semi_admins"] = semi_admins.keys();
	out["semi_granted"] = semi_granted.keys();
	out["semi_revoked"] = semi_revoked.keys();
	out["owner_claimed"] = owner_claimed;
	return out;
}

} // namespace standalone
