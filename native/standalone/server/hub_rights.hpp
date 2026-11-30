#pragma once

// The standalone hub's rights (items/player lane, 2026-11-22): who is the
// server's owner, an admin or a semi-admin, and which slash commands each
// may run, as game/server/retail_social.gd decides them, without Godot.
//
//   setup            RetailSocial.setup's rights options: --max-clients (a
//                    shared server: more than one), --admins, --owner-ips,
//                    --owner-passphrase, --owner-accounts, --admin-accounts,
//                    --admin-ips, --semi-admins; then the stores beside the
//                    factions store (_load_semi_admins: semi-admins.json,
//                    _load_owner_claim: owner-claim.json)
//   is_owner         an address in --owner-ips (or the last /owner claim's),
//                    or a loopback connection (the web bridge) whose account
//                    or save is in --owner-accounts; never a bot
//   is_admin         everyone on a single-client server, "*" in --admins, the
//                    owner; else by name or save in --admins, a loopback
//                    connection's account or save in --admin-accounts, a
//                    non-loopback address in --admin-ips
//   is_semi_admin    any of the player's keys (_semi_keys: save, name, and the
//                    web account (loopback) or the address) in --semi-admins
//                    or given with /semiadmin, none taken away
//   command_denied   "" when the player may run the line; else the reason
//                    (/bot and /semiadmin the owner's, /roomlock an admin's,
//                    /heal /hurt /revive off in a locked room, the semi-admins'
//                    few, their /tp within their faction, else "Unknown
//                    command")
//   owner_command    /owner <passphrase>: the desktop client's address becomes
//                    the owner's (verified against the --owner-passphrase
//                    digest, OwnerPassphrase; 5 wrong tries in 15 minutes lock
//                    an address), saved in owner-claim.json
//   semiadmin_command  the owner's /semiadmin <player> | remove <player> | list,
//                    saved in semi-admins.json
//   announce_command /announce, /broadcast: an admin's line to everyone online
//   help             /help's lines by rank (RetailSocial.handle_text "help")
//   owner_ids_value, admin_ids_value, hue_due   the name colours: the owner's
//                    and the full admins' account ids ("barsteak-dev-<id>"),
//                    sent as the "ownerid" / "adminid" client controls to
//                    each playing client that has not had that value
//                    (_send_owner_ids, NameHues.due)
//
// The player as the hub knows it: RightsClient (the server's get_address,
// get_account_name, get_profile_name and the character's username). Room
// hosts (handed_right) do not exist here: the *_handed fields stay -1.
//
// Actions, as lane R's SocialPlay returns them: ["chat", id, text, error],
// ["log", line]. Data: native/standalone/data/rights_tables.json
// (tools/godot_export_rights.gd, --check). Held to Godot by
// tools/rights_check.py (tools/rights_dump against tools/godot_rights_record.gd,
// RetailSocial itself on a stand-in server).
//
// Threads: none of its own; call it from the hub's thread.

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <string>
#include <vector>

namespace standalone {

struct RightsClient {
	int64_t id = 0;
	godot::String name;      // the character's username (_name)
	godot::String save_key;  // the server's get_profile_name (the web account's save)
	godot::String account;   // the server's get_account_name (report 135)
	godot::String address;   // the server's get_address: the socket's host
	bool bot = false;        // retail_game.gd is_bot
	bool playing = false;    // phase 3 (the name colours go to these)
	int owner_handed = -1;   // handed_right(id, "owner"): -1 not a handed session
	int admin_handed = -1;
	int semi_handed = -1;
};

// What command_denied reads of the hub besides the player
struct DeniedContext {
	bool room_locked = false;              // retail_game.gd room_locked(id)
	godot::Dictionary factions;            // the social books' factions (key -> {name, members})
	std::vector<RightsClient> online;      // game.online_ids(), in order (semi-admins' /tp)
};

class HubRights {
public:
	// data/rights_tables.json, once for the server
	static bool load_tables(const godot::String &path, std::string *r_error);
	static const godot::Dictionary &tables();
	// RetailSocial.setup's factions store when no --factions is given:
	// beside --profile, else beside the --profiles folder, else
	// user://server-factions.json unless --no-persistence; "" for memory only
	static godot::String store_path_for(const godot::Dictionary &options, bool no_persistence);

	// One command-line option as game/server/starbreak_host.gd reads it into
	// the options (for main.cpp): --admins, --admin-accounts, --admin-ips,
	// --semi-admins, --factions, --owner-ips, --owner-accounts,
	// --owner-passphrase, --profile, --profiles as text; --max-per-ip
	// ("max_per_ip": empty skipped, the default 2; else an integer, 0 no
	// limit); --count-local ("count_local": 1 or true). False for any other
	// key; *r_error set for a bad value (Godot quits: "Invalid integer: ...").
	static bool take_option(const std::string &key, const std::string &value, godot::Dictionary &options, std::string *r_error);

	// options as starbreak_host.gd hands them (keys "max_clients", "admins",
	// "owner-ips", ...); store_path: the factions store (the stores go beside
	// it; "" keeps them in memory). Returns the lines Godot prints.
	godot::PackedStringArray setup(const godot::Dictionary &options, const godot::String &store_path);

	bool shared() const { return shared_server; }
	bool is_owner(const RightsClient &c) const;
	bool is_admin(const RightsClient &c) const;
	bool is_semi_admin(const RightsClient &c) const;
	godot::Array semi_keys(const RightsClient &c) const;
	static bool semi_admin_may(const godot::String &text);
	godot::String command_denied(const RightsClient &c, const godot::String &text, const DeniedContext &ctx) const;

	// /owner <rest> at `now_ms` (Time.get_ticks_msec): actions
	godot::Array owner_command(const RightsClient &c, const godot::String &rest, int64_t now_ms);
	// /semiadmin <rest>: `online` game.online_ids() in order, `located` the
	// ids game.locations holds (its list: online semi-admins), actions
	godot::Array semiadmin_command(const RightsClient &c, const godot::String &rest, const std::vector<RightsClient> &online,
			const std::vector<int64_t> &located);
	// /announce, /broadcast <rest> (RetailSocial._announce: an admin's):
	// ["announce", other, message] to each of `online` (a BarSteak line,
	// CHAT_ANNOUNCE: send_chat_entry), or an error chat line
	godot::Array announce_command(const RightsClient &c, const godot::String &rest, const std::vector<RightsClient> &online) const;
	// /help's lines for this player
	godot::PackedStringArray help(const RightsClient &c) const;

	// the account id the name colours use (RetailSocial._account)
	static godot::String account_of(int64_t id);
	// "ownerid": the owner's account ids among `online` (in order) that are playing
	godot::String owner_ids_value(const std::vector<RightsClient> &online) const;
	// "adminid": the full admins' who are not the owner (nor bots); "" on a
	// single-client server or with "*" in --admins
	godot::String admin_ids_value(const std::vector<RightsClient> &online) const;
	// NameHues.due: the ids in `placed` (game.locations' keys) that are
	// playing and have not had `value` of `control` yet (remembered)
	godot::PackedInt64Array hue_due(const godot::String &control, const godot::String &value, const godot::PackedInt64Array &placed,
			const std::vector<RightsClient> &clients);

	// for checks: every list as the script keeps it
	godot::Dictionary state() const;

private:
	bool admin_ip(const RightsClient &c) const;
	bool admin_account(const RightsClient &c) const;
	godot::String semi_tp_denied(const RightsClient &c, const godot::String &text, const DeniedContext &ctx) const;
	void save_semi_admins() const;
	void save_owner_claim() const;
	static godot::String faction_of(const godot::Dictionary &factions, const godot::String &name);

	bool shared_server = false;
	godot::Dictionary admins, owner_ips, owner_ips_configured, owner_accounts, admin_accounts, admin_ips, semi_admins;
	godot::Dictionary semi_granted, semi_revoked;
	godot::String owner_passphrase, owner_claimed, semi_store_path, owner_claim_path;
	godot::Dictionary owner_failures; // address -> [ms, ...]
	godot::Dictionary hue_sent;       // control -> {id: value}
};

} // namespace standalone
