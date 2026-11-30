// OwnerPassphrase: checks the server owner's /owner passphrase.
//
// USER-REQUESTED 2026-11-13: "Can u make the owner ip automatically switch to
// whatever pc the account hashem logs into?" A desktop client reports any
// account name it likes (report 135, starbreak_server.cpp), so a name alone
// cannot make anyone the owner; the user chose a passphrase instead ("Yes,
// passphrase"). Typed once on a new PC, it makes that connection's address
// the owner's (game/server/retail_social.gd _owner_command).
//
// The server keeps only a PBKDF2-HMAC-SHA256 digest of the passphrase
// (RFC 8018 5.2, one 32-byte block), written as
//   pbkdf2-sha256:<rounds>:<salt hex>:<digest hex>
// which Python's hashlib.pbkdf2_hmac('sha256', ...) produces too
// (research/tools/oracle/owner_passphrase.py). SHA-256 is the client
// updater's, tested against FIPS 180-4 vectors (native/client/updater).
#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <string>

class OwnerPassphrase : public godot::RefCounted {
	GDCLASS(OwnerPassphrase, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t MIN_ROUNDS = 10000;
	static constexpr int64_t MAX_ROUNDS = 1000000;

	// PBKDF2-HMAC-SHA256, one 32-byte block; lower-case hex.
	static std::string pbkdf2_hex(const std::string &passphrase, const std::string &salt, int64_t rounds);
	// The stored form for `passphrase` with `salt_hex` (tools and tests).
	static godot::String make(const godot::String &passphrase, const godot::String &salt_hex, int64_t rounds);
	// Whether `stored` is a usable digest line.
	static bool well_formed(const godot::String &stored);
	// Constant-time check of `passphrase` against a stored digest line.
	static bool verify(const godot::String &passphrase, const godot::String &stored);
};
