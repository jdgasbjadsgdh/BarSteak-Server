// game/scripts/web_accounts.gd, ported line by line (see web_accounts.hpp).
// The GDScript's comments are kept where they say why; the code follows the
// script's order of checks and writes, so the files it leaves are the same.

#include "web_accounts.hpp"

#include <fullrun_py_random.h>

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/marshalls.hpp>
#include <bs_compat/engine.hpp>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

using namespace godot;

namespace bs::web {

namespace {
const String K_NAME = "name", K_SALT = "salt", K_HASH = "hash", K_ITERATIONS = "iterations", K_CREATED = "created",
			 K_TOKENS = "tokens", K_GUEST = "guest", K_PROFILE = "profile", K_EMAIL = "email", K_EMAIL_ADDRESS = "email_address",
			 K_PASSWORD = "password", K_NETWORKS = "networks", K_DEVICES = "devices", K_DECLINED = "declined_name";

bool ascii_in(char32_t c, const char *set) {
	return c < 128 && c && std::strchr(set, int(c)) != nullptr;
}
bool name_char(char32_t c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }

void entropy(uint8_t *p_out, size_t p_count) {
	while (p_count > 0) {
		size_t n = p_count > 256 ? 256 : p_count;
		if (getentropy(p_out, n) != 0) {
			// getentropy cannot fail for n <= 256 on a working system; never
			// fall back to anything predictable
			std::perror("getentropy");
			std::abort();
		}
		p_out += n;
		p_count -= n;
	}
}

Dictionary record_of(const Dictionary &p_accounts, const String &p_key) {
	Variant v = p_accounts.get(p_key, Dictionary());
	return v.get_type() == Variant::DICTIONARY ? Dictionary(v) : Dictionary();
}
Array array_of(const Dictionary &p_record, const String &p_key) {
	Variant v = p_record.get(p_key, Array());
	return v.get_type() == Variant::ARRAY ? Array(v) : Array();
}
} // namespace

uint32_t randi() {
	uint32_t v = 0;
	entropy(reinterpret_cast<uint8_t *>(&v), sizeof(v));
	return v;
}

PackedByteArray random_bytes(int64_t p_count) {
	PackedByteArray out;
	out.resize(p_count);
	if (p_count > 0) entropy(out.ptrw(), size_t(p_count));
	return out;
}

String sha256_hex(const String &p_text) {
	CharString utf8 = p_text.utf8();
	auto digest = fullrun::sha256(reinterpret_cast<const uint8_t *>(utf8.get_data()), size_t(utf8.length()));
	static const char *hex = "0123456789abcdef";
	std::string out;
	for (uint8_t b : digest) {
		out += hex[b >> 4];
		out += hex[b & 15];
	}
	return String(out.c_str());
}

int64_t unix_now() {
	struct timeval tv;
	gettimeofday(&tv, nullptr);
	return int64_t(tv.tv_sec);
}

bool pcre_end_ok(const String &p_text, int64_t &r_length) {
	r_length = p_text.length();
	if (r_length > 0 && p_text[r_length - 1] == U'\n') --r_length;
	return true;
}

std::string globalize(const String &p_path) { return bs::compat::globalize(p_path); }

bool make_dir_recursive(const String &p_dir) {
	std::string path = globalize(p_dir);
	if (path.empty()) return false;
	for (size_t at = 1; at <= path.size(); ++at) {
		if (at == path.size() || path[at] == '/') {
			std::string part = path.substr(0, at);
			if (::mkdir(part.c_str(), 0777) != 0 && errno != EEXIST) return false;
		}
	}
	struct stat st;
	return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// Write completely before replacing either account file. Plaintext account
// files are readable/writable only by the server user on Unix systems.
String write_atomic(const String &p_destination, const String &p_text) {
	String temporary = p_destination + ".tmp";
	std::string tmp = globalize(temporary);
	int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (fd < 0) return "cannot write " + temporary;
	if (::fchmod(fd, S_IRUSR | S_IWUSR) != 0) {
		::close(fd);
		::unlink(tmp.c_str());
		return "cannot restrict permissions of " + temporary;
	}
	CharString utf8 = p_text.utf8();
	const char *p = utf8.get_data();
	size_t left = size_t(utf8.length());
	bool ok = true;
	while (left > 0) {
		ssize_t n = ::write(fd, p, left);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) {
			ok = false;
			break;
		}
		p += n;
		left -= size_t(n);
	}
	if (::close(fd) != 0) ok = false;
	if (!ok) return "cannot write " + temporary;
	if (std::rename(tmp.c_str(), globalize(p_destination).c_str()) != 0) return "cannot replace " + p_destination;
	return String();
}

WebAccounts::WebAccounts() {
	if (::pipe(wake) == 0) {
		for (int fd : wake) {
			::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
			::fcntl(fd, F_SETFD, FD_CLOEXEC);
		}
	}
}

WebAccounts::~WebAccounts() {
	for (auto &entry : threads) {
		if (entry.second.joinable()) entry.second.join();
	}
	for (int fd : wake) {
		if (fd >= 0) ::close(fd);
	}
}

// Opens (or creates) the store in `dir`; "" when ready, else the problem.
String WebAccounts::open(const String &p_dir) {
	if (!make_dir_recursive(p_dir)) return "cannot create " + p_dir;
	path = p_dir.path_join("accounts.json");
	if (!FileAccess::file_exists(path)) return save_rows();
	Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(path));
	if (parsed.get_type() != Variant::DICTIONARY) return "unreadable " + path;
	accounts = parsed;
	return save_rows();
}

bool WebAccounts::valid_name(const String &p_name) {
	int64_t n;
	pcre_end_ok(p_name, n);
	if (n < 3 || n > 16) return false;
	for (int64_t i = 0; i < n; ++i) {
		if (!name_char(p_name[i])) return false;
	}
	return true;
}

// Answers `action` ("register", "login" or "token") for `name` with `secret`
// (the password, or the token): done(result) on the main thread.
void WebAccounts::request(const String &p_action, const String &p_name, const String &p_secret, AccountDone p_done) {
	String key = p_name.strip_edges().to_lower();
	if (!valid_name(p_name.strip_edges())) {
		p_done(fail("Names are 3-16 letters, digits or _."));
		return;
	}
	if (busy.count(key.bs_utf8())) {
		p_done(fail("Please wait a moment and try again."));
		return;
	}
	int64_t now = unix_now();
	if (p_action == "register") {
		if (taken(key)) {
			p_done(fail("That name is taken."));
			return;
		}
		if (p_secret.length() < MIN_PASSWORD || p_secret.length() > MAX_PASSWORD) {
			p_done(fail("Passwords are 8-128 characters."));
			return;
		}
		std::vector<int64_t> recent;
		for (int64_t t : registrations) {
			if (now - t < REGISTER_WINDOW_S) recent.push_back(t);
		}
		registrations = recent;
		if (int64_t(registrations.size()) >= REGISTER_LIMIT) {
			p_done(fail("Too many new accounts right now. Try again in a few minutes."));
			return;
		}
		PackedByteArray salt = random_bytes(16);
		String name = p_name;
		String secret = p_secret;
		hash_then(key, p_secret, salt, [this, key, name, secret, salt, now, p_done](const PackedByteArray &hash) {
			if (accounts.has(key)) {
				p_done(fail("That name is taken."));
				return;
			}
			registrations.push_back(now);
			Dictionary record;
			record[K_NAME] = name.strip_edges();
			record[K_SALT] = Marshalls::get_singleton()->raw_to_base64(salt);
			record[K_HASH] = Marshalls::get_singleton()->raw_to_base64(hash);
			record[K_ITERATIONS] = ITERATIONS;
			record[K_CREATED] = now;
			record[K_TOKENS] = Dictionary();
			record[K_EMAIL_ADDRESS] = "";
			record[K_PASSWORD] = secret;
			accounts[key] = record;
			p_done(signed_in(key));
		});
	} else if (p_action == "login") {
		Dictionary record = record_of(accounts, key);
		if (locked(key, now)) {
			p_done(fail("Too many wrong passwords. Try again in a few minutes."));
			return;
		}
		if (record.is_empty() || p_secret.length() > MAX_PASSWORD) {
			// the same work and answer as a wrong password: no name probing
			hash_then(key, p_secret, random_bytes(16), [p_done](const PackedByteArray &) {
				p_done(fail("Wrong name or password."));
			});
			return;
		}
		String secret = p_secret;
		hash_then(
				key, p_secret, Marshalls::get_singleton()->base64_to_raw(String(record.get(K_SALT, Variant()))),
				// `record` is the one found before hashing (a reference, as the
				// script's lambda keeps it)
				[this, key, record, secret, now, p_done](const PackedByteArray &hash) {
					if (!equal(hash, Marshalls::get_singleton()->base64_to_raw(String(record.get(K_HASH, Variant()))))) {
						failures[key.bs_utf8()].push_back(now);
						p_done(fail("Wrong name or password."));
						return;
					}
					failures.erase(key.bs_utf8());
					if (!accounts.has(key)) {
						// the script's accounts[key] fails here and the lambda ends
						std::fprintf(stderr, "SCRIPT ERROR: WebAccounts: account %s went away during its login\n", key.bs_utf8().c_str());
						return;
					}
					Dictionary current = accounts[key];
					current[K_PASSWORD] = secret;
					p_done(signed_in(key));
				},
				int64_t(record.get(K_ITERATIONS, ITERATIONS)));
	} else if (p_action == "token") {
		Dictionary record = record_of(accounts, key);
		Variant tokens_v = record.get(K_TOKENS, Dictionary());
		Dictionary tokens = tokens_v.get_type() == Variant::DICTIONARY ? Dictionary(tokens_v) : Dictionary();
		String digest = token_digest(p_secret);
		if (record.is_empty() || !tokens.has(digest) || int64_t(tokens[digest]) < now) {
			p_done(fail("Please log in again."));
			return;
		}
		AccountResult ok;
		ok.ok = true;
		ok.name = String(record.get(K_NAME, Variant()));
		ok.token = p_secret;
		p_done(ok);
	} else {
		p_done(fail("Unknown request."));
	}
}


// A new guest account (the official web client's empty Login: "New Spark"):
// a Spark name nobody has, no password, a token. Named `wanted` when that is a
// valid name nobody has (the player's own StarBreak name, message 144), else
// Spark and digits. Its character is kept under its own Spark key either way
// ("profile"), never under the name: the game server keeps a desktop player's
// character by their StarBreak name, and a name a page claims is no proof.
AccountResult WebAccounts::guest(const String &p_wanted) {
	String key = fresh_profile();
	if (key.is_empty()) return fail("Please try again.");
	Dictionary record;
	record[K_NAME] = "Spark" + key.substr(5);
	record[K_SALT] = "";
	record[K_HASH] = "";
	record[K_ITERATIONS] = ITERATIONS;
	record[K_CREATED] = unix_now();
	record[K_TOKENS] = Dictionary();
	record[K_GUEST] = true;
	String named = p_wanted.strip_edges();
	if (valid_name(named) && !spark_name(named) && !taken(named.to_lower())) {
		record[K_NAME] = named;
		record[K_PROFILE] = key;
		key = named.to_lower();
	}
	accounts[key] = record;
	return signed_in(key);
}

// The game refused a guest's name (a desktop player's, another save's): the
// guest goes back to its Spark name, and is not offered that name again. Its
// new name, or "" when it had none to lose.
String WebAccounts::unname_guest(const String &p_name) {
	String key = p_name.strip_edges().to_lower();
	if (!is_guest(key)) return String();
	Dictionary record = accounts[key];
	String spark = String(record.get(K_PROFILE, key));
	if (spark == key || !spark_name(spark) || accounts.has(spark)) return String();
	record[K_DECLINED] = String(record.get(K_NAME, key));
	record[K_NAME] = "Spark" + spark.substr(5);
	accounts.erase(key);
	accounts[spark] = record;
	save();
	return String(record.get(K_NAME, Variant()));
}

// The networks an account has signed in from with its password (SHA-256; the
// address itself is not kept): an admin's saved login from a network not
// among them needs the password again.
String WebAccounts::network_digest(const String &p_network) {
	return sha256_hex("net:" + p_network.strip_edges().to_lower());
}

bool WebAccounts::network_known(const String &p_name, const String &p_network) const {
	Dictionary record = record_of(accounts, p_name.strip_edges().to_lower());
	return array_of(record, K_NETWORKS).has(network_digest(p_network));
}

void WebAccounts::remember_network(const String &p_name, const String &p_network) {
	String key = p_name.strip_edges().to_lower();
	if (p_network.strip_edges().is_empty() || !accounts.has(key)) return;
	Dictionary record = accounts[key];
	Array networks = array_of(record, K_NETWORKS);
	String digest = network_digest(p_network);
	if (networks.has(digest)) return;
	networks.append(digest);
	while (networks.size() > MAX_NETWORKS) networks.pop_front();
	record[K_NETWORKS] = networks;
	save();
}

// A Spark key nobody has as an account or a character ("" after 50 tries).
String WebAccounts::fresh_profile() const {
	for (int attempt = 0; attempt < 50; ++attempt) {
		char text[16];
		std::snprintf(text, sizeof(text), "spark%05d", int(int64_t(randi()) % 100000));
		String key = text;
		if (!taken(key)) return key;
	}
	return String();
}

// A name the server makes up for a guest: Spark and digits.
bool WebAccounts::spark_name(const String &p_name) {
	String text = p_name.strip_edges();
	int64_t n;
	pcre_end_ok(text, n);
	if (n < 6) return false;
	const char32_t *spark = U"spark";
	for (int i = 0; i < 5; ++i) {
		char32_t c = text[i];
		if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
		if (c != spark[i]) return false;
	}
	for (int64_t i = 5; i < n; ++i) {
		if (text[i] < '0' || text[i] > '9') return false;
	}
	return true;
}

// A guest (no password yet) with a made-up Spark name takes `wanted` (the
// player's own StarBreak name) when nobody has it. "" when renamed, else why
// not.
String WebAccounts::rename_guest(const String &p_old, const String &p_wanted) {
	String key = p_old.strip_edges().to_lower();
	String named = p_wanted.strip_edges();
	if (!is_guest(key) || !spark_name(String(Dictionary(accounts[key]).get(K_NAME, key)))) return "not a Spark guest";
	if (!valid_name(named) || spark_name(named)) return "not a name for an account";
	if (taken(named.to_lower())) return "the name is taken";
	if (String(Dictionary(accounts[key]).get(K_DECLINED, "")).to_lower() == named.to_lower()) return "the game refused it before";
	Dictionary record = accounts[key];
	record[K_PROFILE] = String(record.get(K_PROFILE, key));
	record[K_NAME] = named;
	accounts.erase(key);
	accounts[named.to_lower()] = record;
	save();
	return String();
}

// A guest account belongs to the browser that made it: the BarSteak
// extension makes each browser a key of its own (32+ hex digits) and sends it
// to the bridge; a guest remembers the key it signed in with (hashed, as
// tokens are), and a browser asking for a new guest gets its own one back.
bool WebAccounts::valid_device(const String &p_device) {
	int64_t n;
	pcre_end_ok(p_device, n);
	if (n < 32 || n > 64) return false;
	for (int64_t i = 0; i < n; ++i) {
		if (!ascii_in(p_device[i], "0123456789abcdef")) return false;
	}
	return true;
}

// `name` signed in from the browser with `device`: a guest remembers it.
void WebAccounts::bind_device(const String &p_name, const String &p_device) {
	String key = p_name.strip_edges().to_lower();
	if (!valid_device(p_device) || !accounts.has(key)) return;
	Dictionary record = accounts[key];
	if (!bool(record.get(K_GUEST, false))) return;
	String digest = token_digest(p_device);
	Array devices = array_of(record, K_DEVICES);
	if (devices.has(digest)) return;
	// one guest per browser: it is the newest one's now
	Array keys = accounts.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		Dictionary other = record_of(accounts, keys[i]);
		Array theirs = array_of(other, K_DEVICES);
		if (theirs.has(digest)) {
			theirs.erase(digest);
			other[K_DEVICES] = theirs;
		}
	}
	devices.append(digest);
	while (devices.size() > MAX_DEVICES) devices.pop_front();
	record[K_DEVICES] = devices;
	accounts[key] = record;
	save();
}

// The guest this browser plays (its lower-case name), or "".
String WebAccounts::device_guest(const String &p_device) const {
	if (!valid_device(p_device)) return String();
	String digest = token_digest(p_device);
	Array keys = accounts.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		Dictionary record = record_of(accounts, keys[i]);
		if (bool(record.get(K_GUEST, false)) && array_of(record, K_DEVICES).has(digest)) return String(keys[i]);
	}
	return String();
}

// The guest this browser plays, signed in again (a new token), or {}.
AccountResult WebAccounts::guest_for_device(const String &p_device) {
	String key = device_guest(p_device);
	if (!key.is_empty()) return signed_in(key);
	AccountResult none;
	none.empty = true;
	return none;
}

// `name`'s character and display name for a browser that proved it is that
// guest's own (its key), without a new token.
AccountResult WebAccounts::known(const String &p_name) const {
	String key = p_name.strip_edges().to_lower();
	if (!accounts.has(key)) return fail("Please log in again.");
	AccountResult ok;
	ok.ok = true;
	ok.name = String(record_of(accounts, key).get(K_NAME, Variant()));
	return ok;
}

// Is `token` a live login of `name`?
bool WebAccounts::token_ok(const String &p_name, const String &p_token) const {
	Dictionary record = record_of(accounts, p_name.strip_edges().to_lower());
	Variant tokens_v = record.get(K_TOKENS, Dictionary());
	Dictionary tokens = tokens_v.get_type() == Variant::DICTIONARY ? Dictionary(tokens_v) : Dictionary();
	return !p_token.is_empty() && int64_t(tokens.get(token_digest(p_token), int64_t(0))) >= unix_now();
}

// --- signing up from the StarBreak web client ---------------------------------
// The guest BECOMES the account: its character stays (the account's "profile"
// is the guest's name, which the game server keeps saves by), its Spark name
// and tokens go. Nothing is ever sent to the address. Its SHA-256 is used for
// lookup; its readable form is also kept for accounts.jsonl.

// "" for text that is not an address.
String WebAccounts::email_digest(const String &p_email) {
	String text = p_email.strip_edges().to_lower();
	if (text.length() < 3 || text.length() > 254 || !text.contains("@")) return String();
	return token_digest("email:" + text);
}

// The account `login` names: a username, or the account that signed up with
// that e-mail; "" for neither. An account with no e-mail on record is named by
// the part before the "@".
String WebAccounts::resolve(const String &p_login) const {
	String text = p_login.strip_edges();
	if (valid_name(text)) return text.to_lower();
	String digest = email_digest(text);
	if (digest.is_empty()) return String();
	Array keys = accounts.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (String(record_of(accounts, keys[i]).get(K_EMAIL, "")) == digest) return String(keys[i]);
	}
	String before = text.get_slice("@", 0).to_lower();
	if (valid_name(before) && accounts.has(before)) {
		Dictionary record = record_of(accounts, before);
		if (String(record.get(K_EMAIL, "")).is_empty() && !bool(record.get(K_GUEST, false))) return before;
	}
	return String();
}

// After a password sign-in typed as an address: keep its readable form even
// for older accounts which already have its digest. An account without a
// digest adopts it as its login. A different address cannot replace one.
void WebAccounts::adopt_email(const String &p_name, const String &p_login) {
	String key = p_name.strip_edges().to_lower();
	String digest = email_digest(p_login);
	if (digest.is_empty() || !accounts.has(key)) return;
	String previous = String(record_of(accounts, key).get(K_EMAIL, ""));
	if (!previous.is_empty() && previous != digest) return;
	Array keys = accounts.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (String(keys[i]) != key && String(record_of(accounts, keys[i]).get(K_EMAIL, "")) == digest) return;
	}
	Dictionary record = accounts[key];
	record[K_EMAIL] = digest;
	record[K_EMAIL_ADDRESS] = p_login.strip_edges();
	save();
}

// An account has this name, or keeps its character under it.
bool WebAccounts::taken(const String &p_key) const {
	if (accounts.has(p_key)) return true;
	Array keys = accounts.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (String(record_of(accounts, keys[i]).get(K_PROFILE, "")) == p_key) return true;
	}
	return false;
}

// The name the account's character is saved under.
String WebAccounts::profile_of(const String &p_name) const {
	String key = p_name.strip_edges().to_lower();
	return String(record_of(accounts, key).get(K_PROFILE, key));
}

bool WebAccounts::is_guest(const String &p_name) const {
	return bool(record_of(accounts, p_name.strip_edges().to_lower()).get(K_GUEST, false));
}

// A new account `name` with `password`, signing in by `email` too (may be
// ""). `guest` is the guest account signing up, which the caller has checked
// is this player's, or "": that guest becomes the account.
void WebAccounts::sign_up(const String &p_name, const String &p_password, const String &p_email, const String &p_guest, AccountDone p_done) {
	String key = p_name.strip_edges().to_lower();
	if (!valid_name(p_name.strip_edges())) {
		p_done(fail("Names are 3-16 letters, digits or _."));
		return;
	}
	// the browser's own guest may keep its name (a guest named by the
	// player's StarBreak name registers under it)
	bool own = p_guest.strip_edges().to_lower() == key && is_guest(key);
	if (taken(key) && !own) {
		p_done(fail("That name is taken."));
		return;
	}
	if (busy.count(key.bs_utf8())) {
		p_done(fail("Please wait a moment and try again."));
		return;
	}
	if (p_password.length() < MIN_PASSWORD || p_password.length() > MAX_PASSWORD) {
		p_done(fail("Passwords are 8-128 characters."));
		return;
	}
	String digest = email_digest(p_email);
	if (!digest.is_empty()) {
		Array keys = accounts.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			if (String(record_of(accounts, keys[i]).get(K_EMAIL, "")) == digest) {
				p_done(fail("That e-mail already has an account."));
				return;
			}
		}
	}
	int64_t now = unix_now();
	String guest_key = p_guest.strip_edges().to_lower();
	if (!is_guest(guest_key)) guest_key = String();
	if (guest_key.is_empty()) {
		std::vector<int64_t> recent;
		for (int64_t t : registrations) {
			if (now - t < REGISTER_WINDOW_S) recent.push_back(t);
		}
		registrations = recent;
		if (int64_t(registrations.size()) >= REGISTER_LIMIT) {
			p_done(fail("Too many new accounts right now. Try again in a few minutes."));
			return;
		}
	}
	PackedByteArray salt = random_bytes(16);
	String name = p_name, password = p_password, email = p_email;
	hash_then(key, p_password, salt, [this, key, own, name, password, email, digest, guest_key, salt, now, p_done](const PackedByteArray &hash) {
		if (taken(key) && !(own && is_guest(key))) {
			p_done(fail("That name is taken."));
			return;
		}
		Dictionary record;
		record[K_NAME] = name.strip_edges();
		record[K_SALT] = Marshalls::get_singleton()->raw_to_base64(salt);
		record[K_HASH] = Marshalls::get_singleton()->raw_to_base64(hash);
		record[K_ITERATIONS] = ITERATIONS;
		record[K_CREATED] = now;
		record[K_TOKENS] = Dictionary();
		record[K_EMAIL_ADDRESS] = !digest.is_empty() ? email.strip_edges() : String();
		record[K_PASSWORD] = password;
		if (!digest.is_empty()) record[K_EMAIL] = digest;
		if (!guest_key.is_empty() && accounts.has(guest_key) && bool(record_of(accounts, guest_key).get(K_GUEST, false))) {
			Dictionary guest_record = record_of(accounts, guest_key);
			record[K_CREATED] = int64_t(guest_record.get(K_CREATED, now));
			record[K_PROFILE] = String(guest_record.get(K_PROFILE, guest_key));
			accounts.erase(guest_key);
		} else {
			registrations.push_back(now);
			// Its character under a Spark key of its own, not under the name:
			// the game server keeps a desktop player's character by their
			// StarBreak name, and registering that name here took it.
			String fresh = fresh_profile();
			if (!fresh.is_empty()) record[K_PROFILE] = fresh;
		}
		accounts[key] = record;
		p_done(signed_in(key));
	});
}

// CHANGE PASSWORD: the old one checked as a login is; every remembered login
// of the account ends, and this one gets a new token.
void WebAccounts::change_password(const String &p_name, const String &p_password, const String &p_new_password, AccountDone p_done) {
	if (p_new_password.length() < MIN_PASSWORD || p_new_password.length() > MAX_PASSWORD) {
		p_done(fail("Passwords are 8-128 characters."));
		return;
	}
	String name = p_name, new_password = p_new_password;
	request("login", p_name, p_password, [this, name, new_password, p_done](const AccountResult &result) {
		if (!result.ok) {
			p_done(result);
			return;
		}
		String key = name.strip_edges().to_lower();
		PackedByteArray salt = random_bytes(16);
		hash_then(key, new_password, salt, [this, key, new_password, salt, p_done](const PackedByteArray &hash) {
			if (!accounts.has(key)) {
				p_done(fail("Wrong name or password."));
				return;
			}
			Dictionary record = accounts[key];
			record[K_SALT] = Marshalls::get_singleton()->raw_to_base64(salt);
			record[K_HASH] = Marshalls::get_singleton()->raw_to_base64(hash);
			record[K_ITERATIONS] = ITERATIONS;
			record[K_PASSWORD] = new_password;
			record[K_TOKENS] = Dictionary();
			p_done(signed_in(key));
		});
	});
}

// --- the account's character (the Net server role; the bridge does not use these)
// <dir>/saves/<lower-case name>.json, written whole then renamed over the old
// one; the previous one kept as .bak.
Dictionary WebAccounts::load_profile(const String &p_account_name) const {
	if (path.is_empty() || !valid_name(p_account_name)) return Dictionary();
	String file = path.get_base_dir().path_join("saves").path_join(p_account_name.to_lower() + ".json");
	if (!FileAccess::file_exists(file)) return Dictionary();
	Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(file));
	return parsed.get_type() == Variant::DICTIONARY ? Dictionary(parsed) : Dictionary();
}

String WebAccounts::save_profile(const String &p_account_name, const Dictionary &p_data) {
	if (path.is_empty() || !valid_name(p_account_name)) return "no such account";
	String text = JSON::stringify(p_data);
	if (text.length() > MAX_SAVE_BYTES) return "save too large (" + itos(text.length()) + " bytes)";
	String file = path.get_base_dir().path_join("saves").path_join(p_account_name.to_lower() + ".json");
	make_dir_recursive(file.get_base_dir());
	String temporary = file + ".tmp";
	std::string tmp = globalize(temporary);
	FILE *out = std::fopen(tmp.c_str(), "wb");
	if (!out) return "cannot write " + temporary;
	CharString utf8 = text.utf8();
	std::fwrite(utf8.get_data(), 1, size_t(utf8.length()), out);
	std::fclose(out);
	if (FileAccess::file_exists(file)) std::rename(globalize(file).c_str(), globalize(file + ".bak").c_str());
	std::rename(tmp.c_str(), globalize(file).c_str());
	return String();
}

// The display name for `key`, or "".
String WebAccounts::display_name(const String &p_key) const {
	return String(record_of(accounts, p_key.to_lower()).get(K_NAME, ""));
}

bool WebAccounts::locked(const String &p_key, int64_t p_now) {
	std::vector<int64_t> recent;
	for (int64_t t : failures[p_key.bs_utf8()]) {
		if (p_now - t < FAIL_WINDOW_S) recent.push_back(t);
	}
	failures[p_key.bs_utf8()] = recent;
	return int64_t(recent.size()) >= FAIL_LIMIT;
}

// PBKDF2-HMAC-SHA256 (PyRandomNative.pbkdf2_sha256, the same native code
// the Godot build calls) on a thread of its own: the bridge relays every
// player's game on its main thread. The callback runs from run_finished.
void WebAccounts::hash_then(const String &p_key, const String &p_password, const PackedByteArray &p_salt,
		std::function<void(const PackedByteArray &)> p_then, int64_t p_iterations) {
	busy.insert(p_key.bs_utf8());
	uint64_t task = next_task++;
	waiting[task] = std::move(p_then);
	CharString utf8 = p_password.utf8();
	std::vector<uint8_t> password(utf8.get_data(), utf8.get_data() + utf8.length());
	std::vector<uint8_t> salt(p_salt.ptr(), p_salt.ptr() + p_salt.size());
	String key = p_key;
	threads[task] = std::thread([this, task, key, password, salt, p_iterations]() {
		PackedByteArray pw, sa;
		pw.resize(int64_t(password.size()));
		if (!password.empty()) std::memcpy(pw.ptrw(), password.data(), password.size());
		sa.resize(int64_t(salt.size()));
		if (!salt.empty()) std::memcpy(sa.ptrw(), salt.data(), salt.size());
		PackedByteArray hash = PyRandomNative::pbkdf2_sha256(pw, sa, p_iterations);
		Finished done;
		done.task = task;
		done.key = key;
		done.hash.assign(hash.ptr(), hash.ptr() + hash.size());
		{
			std::lock_guard<std::mutex> lock(finished_lock);
			finished.push_back(std::move(done));
		}
		char byte = 1;
		ssize_t ignored = ::write(wake[1], &byte, 1);
		(void)ignored;
	});
}

int WebAccounts::run_finished() {
	char drain[64];
	while (::read(wake[0], drain, sizeof(drain)) > 0) {
	}
	std::vector<Finished> ready;
	{
		std::lock_guard<std::mutex> lock(finished_lock);
		ready.swap(finished);
	}
	for (Finished &done : ready) {
		auto thread = threads.find(done.task);
		if (thread != threads.end()) {
			if (thread->second.joinable()) thread->second.join();
			threads.erase(thread);
		}
		auto then = std::move(waiting[done.task]);
		waiting.erase(done.task);
		busy.erase(done.key.bs_utf8());
		PackedByteArray hash;
		hash.resize(int64_t(done.hash.size()));
		if (!done.hash.empty()) std::memcpy(hash.ptrw(), done.hash.data(), done.hash.size());
		if (then) then(hash);
	}
	return int(ready.size());
}

// A new token for `key` (saved hashed, at most MAX_TOKENS, oldest dropped).
AccountResult WebAccounts::signed_in(const String &p_key) {
	Dictionary record = accounts[p_key];
	int64_t now = unix_now();
	Variant tokens_v = record.get(K_TOKENS, Dictionary());
	Dictionary tokens = tokens_v.get_type() == Variant::DICTIONARY ? Dictionary(tokens_v) : Dictionary();
	Array digests = tokens.keys();
	for (int64_t i = 0; i < digests.size(); ++i) {
		if (int64_t(tokens[digests[i]]) < now) tokens.erase(digests[i]);
	}
	while (tokens.size() >= MAX_TOKENS) {
		Array keys = tokens.keys();
		Variant oldest = keys[0];
		for (int64_t i = 0; i < keys.size(); ++i) {
			if (int64_t(tokens[keys[i]]) < int64_t(tokens[oldest])) oldest = keys[i];
		}
		tokens.erase(oldest);
	}
	String token = random_bytes(32).hex_encode();
	tokens[token_digest(token)] = now + TOKEN_DAYS * 86400;
	record[K_TOKENS] = tokens;
	accounts[p_key] = record;
	save();
	AccountResult ok;
	ok.ok = true;
	ok.name = String(record.get(K_NAME, Variant()));
	ok.token = token;
	return ok;
}

String WebAccounts::token_digest(const String &p_token) { return sha256_hex(p_token); }

// Constant-time comparison.
bool WebAccounts::equal(const PackedByteArray &p_a, const PackedByteArray &p_b) {
	if (p_a.size() != p_b.size()) return false;
	uint8_t difference = 0;
	for (int64_t i = 0; i < p_a.size(); ++i) difference |= p_a[i] ^ p_b[i];
	return difference == 0;
}

AccountResult WebAccounts::fail(const String &p_message) {
	AccountResult out;
	out.error = p_message;
	return out;
}

// Written whole to a temporary file, then renamed over the old one.
void WebAccounts::save() {
	if (path.is_empty()) return;
	String problem = write_atomic(path, JSON::stringify(accounts));
	if (problem.is_empty()) problem = save_rows();
	if (!problem.is_empty()) std::fprintf(stderr, "ERROR: WebAccounts: %s\n", problem.bs_utf8().c_str());
}

// Rebuild the current account list, rather than appending duplicate logins.
// Guests and legacy records have empty fields for credentials not yet known.
String WebAccounts::save_rows() {
	if (path.is_empty()) return String();
	PackedStringArray rows;
	Array keys = accounts.keys();
	keys.sort();
	for (int64_t i = 0; i < keys.size(); ++i) {
		Dictionary record = record_of(accounts, keys[i]);
		Dictionary row;
		row["username"] = String(record.get(K_NAME, keys[i]));
		row["email"] = String(record.get(K_EMAIL_ADDRESS, ""));
		row["password"] = String(record.get(K_PASSWORD, ""));
		rows.append(JSON::stringify(row, "", false));
	}
	return write_atomic(path.get_base_dir().path_join("accounts.jsonl"), String("\n").join(rows) + (rows.is_empty() ? "" : "\n"));
}

} // namespace bs::web
