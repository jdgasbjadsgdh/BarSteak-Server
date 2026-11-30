#pragma once

// --max-per-ip for the standalone hub (items/player lane, 2026-11-22):
// native/src/starbreak_server.cpp StarBreakServer::admit, plain_address,
// loopback_host and its report 139, line for line, without Godot's sockets.
//
// What is refused, and how (research notes: ip-limit.md):
//  * At the Connect (type 3), a session whose network already has
//    max_per_ip sessions in (default 2; 0: no limit) is refused: the hub
//    sends FATAL_ERROR (type 2, ErrorMessage) {description: the refusal,
//    code 12 RC_SERVER_FULL} and ends the session ("Refused: <refusal>").
//    The original client shows its own "SERVER FULL" text for code 12.
//  * No one already in is dropped, except the newcomer's own old session (a
//    rejoin), which ends ("Replaced by a rejoin from the same network"):
//    a web session of the same verified account (the bridge's report 139),
//    or a desktop session from that network silent for 8 s or more.
//  * Network: a desktop client's socket address (IPv4-mapped IPv6 as plain
//    IPv4, lower case); a web player's browser address, from report 139
//    ("address\naccount", believed from this machine only), so desktop and
//    web from one address count together.
//  * Never counted nor refused: this machine's own sessions that name no
//    browser (bots, tools) unless count_local (tests); the owner's networks
//    (--owner-ips) and web accounts (--owner-accounts).
//  * Counted against: the network's other sessions past the Connect, not
//    ended, not exempt.
// Logged: RETAIL_IP_LIMIT <network> refused <id> (<ids> playing, limit N)
// and RETAIL_IP_LIMIT <network> <id> replaces <id> (<why>).

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace standalone {

// What admit reads of a session (StarBreakServer::Client's fields)
struct IpSession {
	int64_t id = 0;
	godot::String host;               // the socket's connected host
	bool connecting = true;           // phase CONNECT (before its Connect)
	bool ended = false;               // an error set (closing)
	uint64_t last_read_ms = 0;        // when it last sent anything
	// set by report 139 and admit
	bool forwarded = false;
	godot::String forwarded_account;
	godot::String network;
	bool exempt = false;
};

class IpLimit {
public:
	// the server's options: "max_per_ip" (default 2), "count_local",
	// "owner-ips", "owner-accounts"
	void setup(const godot::Dictionary &options);
	static godot::String plain_address(const godot::String &address);
	static bool loopback_host(const godot::String &host);
	// report 139 before the Connect: the bridge names the browser ("address\naccount")
	static void report_139(IpSession &session, const godot::String &text);

	struct Verdict {
		godot::String refusal;   // "" admitted; else the ErrorMessage description (code 12)
		int64_t replaces = -1;   // an old session of the newcomer's to end
		godot::String log;       // the RETAIL_IP_LIMIT line ("" for none)
	};
	// at the Connect of `session`; `others` every other session of the server
	Verdict admit(IpSession &session, const std::vector<const IpSession *> &others, uint64_t now_ms) const;

	int64_t max_per_ip = 2;
	bool count_local = false;

private:
	std::set<std::string> owner_networks, owner_web_accounts;
};

} // namespace standalone
