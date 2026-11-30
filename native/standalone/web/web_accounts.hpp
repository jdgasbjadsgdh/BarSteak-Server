#pragma once

// game/scripts/web_accounts.gd in C++ (the web accounts store the StarBreak
// web client bridge answers sign-ins from). Port of the logic only: the same
// directory, the same two files (<dir>/accounts.json, <dir>/accounts.jsonl),
// byte for byte, so the live store works unchanged with either bridge. The
// records are kept as Variant trees (compat Dictionary/Array), as GDScript
// keeps them: a number read back from accounts.json is a float and one set
// here an int, and JSON.stringify prints the two differently (1.0 / 1).
//
// Nothing is written anywhere but those two files (and <dir>/saves for the
// Net server role's characters, as before): no logs, copies or caches of
// passwords or tokens (AGENTS.md: the plaintext storage must not spread).

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace bs::web {

// {"ok", "error", "name", "token"} as request() gives; `empty` is the `{}` of
// guest_for_device for a browser without a guest.
struct AccountResult {
	bool ok = false;
	godot::String error;
	godot::String name;
	godot::String token;
	bool empty = false;
};
using AccountDone = std::function<void(const AccountResult &)>;

// Godot's sources of randomness, as the scripts use them: randi() (the
// global RNG, a uniform 32-bit value) and Crypto.generate_random_bytes.
uint32_t randi();
godot::PackedByteArray random_bytes(int64_t p_count);
// HashingContext SHA-256, hex (lower case): String.sha256_text() too.
godot::String sha256_hex(const godot::String &p_text);
// int(Time.get_unix_time_from_system())
int64_t unix_now();
// The regular expressions of the scripts, by hand. PCRE's `$` (no
// multiline) also matches before a final "\n", which these keep.
bool pcre_end_ok(const godot::String &p_text, int64_t &r_length);

class WebAccounts {
public:
	static constexpr int64_t ITERATIONS = 100000;
	static constexpr int64_t TOKEN_DAYS = 30;
	static constexpr int64_t MAX_TOKENS = 5;
	static constexpr int64_t MIN_PASSWORD = 8;
	static constexpr int64_t MAX_PASSWORD = 128;
	static constexpr int64_t FAIL_LIMIT = 5;
	static constexpr int64_t FAIL_WINDOW_S = 600;
	static constexpr int64_t REGISTER_LIMIT = 20;
	static constexpr int64_t REGISTER_WINDOW_S = 600;
	static constexpr int64_t MAX_NETWORKS = 32;
	static constexpr int64_t MAX_DEVICES = 3;
	static constexpr int64_t MAX_SAVE_BYTES = 512 * 1024;

	godot::String path;
	godot::Dictionary accounts;

	WebAccounts();
	~WebAccounts();

	godot::String open(const godot::String &p_dir);
	static bool valid_name(const godot::String &p_name);
	void request(const godot::String &p_action, const godot::String &p_name, const godot::String &p_secret, AccountDone p_done);
	AccountResult guest(const godot::String &p_wanted = godot::String());
	godot::String unname_guest(const godot::String &p_name);
	bool network_known(const godot::String &p_name, const godot::String &p_network) const;
	void remember_network(const godot::String &p_name, const godot::String &p_network);
	static bool spark_name(const godot::String &p_name);
	godot::String rename_guest(const godot::String &p_old, const godot::String &p_wanted);
	static bool valid_device(const godot::String &p_device);
	void bind_device(const godot::String &p_name, const godot::String &p_device);
	godot::String device_guest(const godot::String &p_device) const;
	AccountResult guest_for_device(const godot::String &p_device);
	AccountResult known(const godot::String &p_name) const;
	bool token_ok(const godot::String &p_name, const godot::String &p_token) const;
	static godot::String email_digest(const godot::String &p_email);
	godot::String resolve(const godot::String &p_login) const;
	void adopt_email(const godot::String &p_name, const godot::String &p_login);
	bool taken(const godot::String &p_key) const;
	godot::String profile_of(const godot::String &p_name) const;
	bool is_guest(const godot::String &p_name) const;
	void sign_up(const godot::String &p_name, const godot::String &p_password, const godot::String &p_email, const godot::String &p_guest, AccountDone p_done);
	void change_password(const godot::String &p_name, const godot::String &p_password, const godot::String &p_new_password, AccountDone p_done);
	godot::Dictionary load_profile(const godot::String &p_account_name) const;
	godot::String save_profile(const godot::String &p_account_name, const godot::Dictionary &p_data);
	godot::String display_name(const godot::String &p_key) const;

	// The deferred half of _hash_then (Godot's call_deferred after a
	// WorkerThreadPool task): the finished hashes' callbacks, on the main
	// thread. Returns how many ran.
	int run_finished();
	// Readable when a hash has finished (the bridge's poll wakes on it).
	int wake_fd() const { return wake[0]; }

private:
	struct Finished {
		uint64_t task = 0;
		godot::String key;
		std::vector<uint8_t> hash;
	};
	std::map<std::string, std::vector<int64_t>> failures;
	std::vector<int64_t> registrations;
	std::set<std::string> busy;
	std::map<uint64_t, std::function<void(const godot::PackedByteArray &)>> waiting;
	std::map<uint64_t, std::thread> threads;
	uint64_t next_task = 1;
	std::mutex finished_lock;
	std::vector<Finished> finished;
	int wake[2] = { -1, -1 };

	godot::String fresh_profile() const;
	bool locked(const godot::String &p_key, int64_t p_now);
	void hash_then(const godot::String &p_key, const godot::String &p_password, const godot::PackedByteArray &p_salt,
			std::function<void(const godot::PackedByteArray &)> p_then, int64_t p_iterations = ITERATIONS);
	AccountResult signed_in(const godot::String &p_key);
	void save();
	godot::String save_rows();
	static godot::String token_digest(const godot::String &p_token);
	static godot::String network_digest(const godot::String &p_network);
	static AccountResult fail(const godot::String &p_message);
	static bool equal(const godot::PackedByteArray &p_a, const godot::PackedByteArray &p_b);
};

// _write_atomic: written whole to <destination>.tmp (owner read/write only),
// then renamed over the destination. "" or the problem.
godot::String write_atomic(const godot::String &p_destination, const godot::String &p_text);
// DirAccess.make_dir_recursive_absolute (Godot's mode, 0777 less the umask)
bool make_dir_recursive(const godot::String &p_dir);
std::string globalize(const godot::String &p_path);

} // namespace bs::web
