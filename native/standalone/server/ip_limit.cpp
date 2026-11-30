// --max-per-ip (ip_limit.hpp): StarBreakServer::admit line for line.

#include "ip_limit.hpp"

#include <godot_cpp/variant/packed_string_array.hpp>

using namespace godot;

namespace standalone {

namespace {
const uint64_t REJOIN_SILENT_MS = 8000;
}

void IpLimit::setup(const Dictionary &options) {
	max_per_ip = int64_t(double(options.get("max_per_ip", int64_t(2))));
	count_local = bool(options.get("count_local", false));
	owner_networks.clear();
	owner_web_accounts.clear();
	const PackedStringArray owners = String(options.get("owner-ips", "")).split(",", false);
	for (int64_t i = 0; i < owners.size(); ++i)
		if (!plain_address(owners[i]).is_empty()) owner_networks.insert(plain_address(owners[i]).utf8().get_data());
	const PackedStringArray accounts = String(options.get("owner-accounts", "")).split(",", false);
	for (int64_t i = 0; i < accounts.size(); ++i) {
		const String account = accounts[i].strip_edges().to_lower();
		if (!account.is_empty()) owner_web_accounts.insert(account.utf8().get_data());
	}
}

String IpLimit::plain_address(const String &address) {
	String plain = address.strip_edges().to_lower();
	if (plain.begins_with("::ffff:") && plain.count(".") == 3) plain = plain.substr(7);
	return plain;
}

bool IpLimit::loopback_host(const String &host) {
	return host == "127.0.0.1" || host == "::1" || host == "::ffff:127.0.0.1" || host == "0:0:0:0:0:0:0:1";
}

void IpLimit::report_139(IpSession &session, const String &text) {
	if (!loopback_host(session.host)) return;
	session.network = plain_address(text.get_slice("\n", 0));
	session.forwarded_account = text.get_slice("\n", 1).strip_edges().to_lower();
	session.forwarded = !session.network.is_empty();
}

IpLimit::Verdict IpLimit::admit(IpSession &client, const std::vector<const IpSession *> &others, uint64_t now_ms) const {
	Verdict out;
	if (!client.forwarded) client.network = plain_address(client.host);
	client.exempt = (!client.forwarded && loopback_host(client.host) && !count_local) || owner_networks.count(client.network.utf8().get_data()) ||
			(!client.forwarded_account.is_empty() && owner_web_accounts.count(client.forwarded_account.utf8().get_data()));
	if (max_per_ip <= 0 || client.exempt) return out;
	std::vector<const IpSession *> same;
	for (const IpSession *other : others) {
		if (other == &client || other->connecting || other->ended || other->exempt || other->network != client.network) continue;
		same.push_back(other);
	}
	if (int64_t(same.size()) < max_per_ip) return out;
	const IpSession *own = nullptr;
	String why;
	for (const IpSession *other : same) {
		const bool account = client.forwarded && other->forwarded && !client.forwarded_account.is_empty() && other->forwarded_account == client.forwarded_account;
		const bool silent = !other->forwarded && now_ms - other->last_read_ms > REJOIN_SILENT_MS;
		if ((account || silent) && (own == nullptr || other->last_read_ms < own->last_read_ms)) {
			own = other;
			why = account ? String("same account") : "silent " + String::num_int64(int64_t(now_ms - other->last_read_ms)) + " ms";
		}
	}
	if (own != nullptr) {
		out.replaces = own->id;
		out.log = "RETAIL_IP_LIMIT " + client.network + " " + String::num_int64(client.id) + " replaces " + String::num_int64(own->id) + " (" + why + ")";
		return out;
	}
	PackedStringArray ids;
	for (const IpSession *other : same) ids.push_back(String::num_int64(other->id));
	out.log = "RETAIL_IP_LIMIT " + client.network + " refused " + String::num_int64(client.id) + " (" + String(",").join(ids) + " playing, limit " +
			String::num_int64(max_per_ip) + ")";
	out.refusal = "Only " + String::num_int64(max_per_ip) + " players per network can be on this server at once.";
	return out;
}

} // namespace standalone
