#include "owner_passphrase.h"

#include "../client/updater/bs_crypto.h"

#include <godot_cpp/core/class_db.hpp>

#include <vector>

using namespace godot;

namespace {

void hmac_sha256(const std::string &key, const uint8_t *message, size_t size, uint8_t out[32]) {
	uint8_t block[64] = {};
	if (key.size() > 64) {
		bs_crypto::Sha256 k;
		k.update(key.data(), key.size());
		k.finish(block);
	} else {
		memcpy(block, key.data(), key.size());
	}
	uint8_t inner_pad[64], outer_pad[64];
	for (int i = 0; i < 64; ++i) {
		inner_pad[i] = uint8_t(block[i] ^ 0x36);
		outer_pad[i] = uint8_t(block[i] ^ 0x5c);
	}
	uint8_t inner[32];
	bs_crypto::Sha256 a;
	a.update(inner_pad, 64);
	a.update(message, size);
	a.finish(inner);
	bs_crypto::Sha256 b;
	b.update(outer_pad, 64);
	b.update(inner, 32);
	b.finish(out);
}

std::vector<std::string> split(const std::string &text, char separator) {
	std::vector<std::string> parts;
	size_t start = 0;
	for (;;) {
		size_t at = text.find(separator, start);
		parts.push_back(text.substr(start, at == std::string::npos ? std::string::npos : at - start));
		if (at == std::string::npos) return parts;
		start = at + 1;
	}
}

bool parse_rounds(const std::string &text, int64_t &rounds) {
	if (text.empty() || text.size() > 7) return false;
	rounds = 0;
	for (char c : text) {
		if (c < '0' || c > '9') return false;
		rounds = rounds * 10 + (c - '0');
	}
	return rounds >= OwnerPassphrase::MIN_ROUNDS && rounds <= OwnerPassphrase::MAX_ROUNDS;
}

bool parse_salt(const std::string &hex, std::string &salt) {
	if (hex.size() < 16 || hex.size() > 128 || hex.size() % 2) return false;
	std::vector<uint8_t> bytes(hex.size() / 2);
	if (!bs_crypto::unhex(hex, bytes.data(), bytes.size())) return false;
	salt.assign(reinterpret_cast<const char *>(bytes.data()), bytes.size());
	return true;
}

// Parsed digest line; false when malformed.
bool parse(const std::string &stored, int64_t &rounds, std::string &salt, uint8_t digest[32]) {
	auto parts = split(stored, ':');
	return parts.size() == 4 && parts[0] == "pbkdf2-sha256" && parse_rounds(parts[1], rounds) && parse_salt(parts[2], salt)
		&& parts[3].size() == 64 && bs_crypto::unhex(parts[3], digest, 32);
}

} // namespace

std::string OwnerPassphrase::pbkdf2_hex(const std::string &passphrase, const std::string &salt, int64_t rounds) {
	std::string first = salt;
	first.append("\x00\x00\x00\x01", 4); // block index 1 (one 32-byte block)
	uint8_t u[32], t[32];
	hmac_sha256(passphrase, reinterpret_cast<const uint8_t *>(first.data()), first.size(), u);
	memcpy(t, u, 32);
	for (int64_t i = 1; i < rounds; ++i) {
		hmac_sha256(passphrase, u, 32, u);
		for (int k = 0; k < 32; ++k) t[k] ^= u[k];
	}
	return bs_crypto::hex(t, 32);
}

String OwnerPassphrase::make(const String &passphrase, const String &salt_hex, int64_t rounds) {
	std::string salt;
	CharString hex = salt_hex.utf8();
	if (rounds < MIN_ROUNDS || rounds > MAX_ROUNDS || !parse_salt(std::string(hex.get_data()), salt)) return String();
	CharString secret = passphrase.utf8();
	std::string digest = pbkdf2_hex(std::string(secret.get_data(), secret.length()), salt, rounds);
	return String("pbkdf2-sha256:") + String::num_int64(rounds) + ":" + salt_hex.to_lower() + ":" + String(digest.c_str());
}

bool OwnerPassphrase::well_formed(const String &stored) {
	int64_t rounds = 0;
	std::string salt;
	uint8_t digest[32];
	CharString text = stored.strip_edges().utf8();
	return parse(std::string(text.get_data()), rounds, salt, digest);
}

bool OwnerPassphrase::verify(const String &passphrase, const String &stored) {
	int64_t rounds = 0;
	std::string salt;
	uint8_t expected[32];
	CharString text = stored.strip_edges().utf8();
	if (passphrase.is_empty() || !parse(std::string(text.get_data()), rounds, salt, expected)) return false;
	CharString secret = passphrase.utf8();
	uint8_t got[32];
	if (!bs_crypto::unhex(pbkdf2_hex(std::string(secret.get_data(), secret.length()), salt, rounds), got, 32)) return false;
	unsigned difference = 0;
	for (int i = 0; i < 32; ++i) difference |= unsigned(got[i] ^ expected[i]);
	return difference == 0;
}

void OwnerPassphrase::_bind_methods() {
	ClassDB::bind_static_method("OwnerPassphrase", D_METHOD("make", "passphrase", "salt_hex", "rounds"), &OwnerPassphrase::make);
	ClassDB::bind_static_method("OwnerPassphrase", D_METHOD("well_formed", "stored"), &OwnerPassphrase::well_formed);
	ClassDB::bind_static_method("OwnerPassphrase", D_METHOD("verify", "passphrase", "stored"), &OwnerPassphrase::verify);
}
