// barsteak_web_bridge: game/server/web_bridge.gd without Godot.
//
// The official StarBreak web client (www.starbreak.com, 1.14.6 webgl) on the
// original-client server. The browser speaks the desktop client's byte
// stream over a WebSocket (Emscripten sockets, subprotocol "binary"); this
// bridge answers the title's sign-in itself (Connect{login_}, {reg_},
// {changepassword_}: LoginResponse 4, RegisterResponse 5,
// ChangePasswordResponse 6) from the web accounts store (web_accounts.cpp),
// and relays PLAY's Connect{join_} to the game server: it checks the
// account's token, adds enckey_, does the RC4 toward the server
// (StarBreakProtocol as a client) and reports the account's name (135) when
// the server asks. "/single" starts a private server (barsteak_server, where
// the Godot bridge started a headless Godot) for a signed-in PLAY.
// Everything else the script does is here too, in its order; see
// web_bridge.gd for the history behind each rule (the comments here keep
// the why, not the dates).
//
//   barsteak_web_bridge --path=<game dir> --port=24700 --bind=127.0.0.1 \
//     --target=127.0.0.1:2048 --public=<host>:443 --accounts=<dir> \
//     [--admin-accounts=a,b] [--owner-accounts=...] [--admins=...] \
//     [--name=BarSteak] [--singleplayer-map=eschaton] [--server-binary=<path>]
//
// --path is the game folder (Godot's --path: res://runtime/reference.zip is
// the protocol); --server-binary the private servers' program (default:
// barsteak_server beside this program). Every other option is the script's.

#include "web_accounts.hpp"
#include "web_net.hpp"

#include <starbreak_protocol.h>

#include <bs_compat/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <poll.h>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#if defined(__linux__) && __has_include(<sys/prctl.h>)
#include <sys/prctl.h>
#define BS_HAVE_PRCTL 1
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

using namespace godot;

namespace bs::web {

namespace {

constexpr int64_t RC_SUCCESS = 0;
constexpr int64_t RC_INVALID_USERNAME = 4;
constexpr int64_t RC_INVALID_PASSWORD = 5;
constexpr int64_t RC_INVALID_CREDENTIALS = 6;
constexpr int64_t RC_EMAIL_IN_USE = 7;
constexpr int64_t RC_USERNAME_IN_USE = 8;
constexpr int64_t RC_TOO_MANY_LOGIN_FAILURES = 25;
constexpr int64_t RC_NOT_ALLOWED = 31;
constexpr int64_t CONTROL_SUBTYPE = 0x4253;
constexpr size_t MAX_SESSIONS = 64;
// Private servers at once (the VM has one core: two busy Singleplayer games
// plus the shared server, the Oracle session measured).
constexpr size_t MAX_SINGLEPLAYER = 2;
constexpr int64_t SINGLEPLAYER_PORT_FIRST = 24800, SINGLEPLAYER_PORT_LAST = 24899;
const char *const SINGLEPLAYER_PATH = "/single";
// inject.js's RUNTIME (web_bridge.gd CURRENT_RUNTIME: 17, extension 1.17.0)
constexpr int64_t CURRENT_RUNTIME = 17;
// The inject.js players are actually given, when the bridge can read it: an
// extension is "old" only next to what is served.
const char *const SERVED_INJECT = "/srv/barsteak/play/inject.js";
constexpr uint64_t SINGLEPLAYER_BOOT_MS = 60000;
// In pieces of at most READ_BYTES: StarBreakProtocol holds at most two
// frames' worth (2 MB), and a big room (EGY: 1300 objects) arrives at once.
constexpr int64_t READ_BYTES = 256 * 1024;
constexpr int64_t CLIENT_LOG = 138;
constexpr int64_t DEVICE = 137;
constexpr int64_t OFFICIAL_NAME = 144;
const char *const ADMIN_NEW_NETWORK = "This is an admin account, signing in from a network it has not used before: choose LOGIN and type the e-mail it registered with and its BarSteak password once to allow this network.";

volatile std::sig_atomic_t stopping = 0;
void on_signal(int) { stopping = 1; }

void print_line(const String &p_line) {
	std::string text = p_line.bs_utf8();
	std::fwrite(text.data(), 1, text.size(), stdout);
	std::fputc('\n', stdout);
	std::fflush(stdout);
}
void print_error(const String &p_line) {
	std::string text = p_line.bs_utf8();
	std::fwrite(text.data(), 1, text.size(), stderr);
	std::fputc('\n', stderr);
	std::fflush(stderr);
}
String fmt(const char *p_format, const Array &p_args) { return String(p_format) % Variant(p_args); }

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> p_items) {
	Dictionary out;
	for (const auto &item : p_items) out[String(item.first)] = item.second;
	return out;
}

PackedByteArray bytes_of(std::initializer_list<int64_t> p_values) {
	PackedByteArray out;
	for (int64_t v : p_values) out.push_back(uint8_t(v));
	return out;
}

String error_string(int p_error) {
	switch (p_error) {
		case OK: return "OK";
		case FAILED: return "Failed";
		case ERR_OUT_OF_MEMORY: return "Out of memory";
		default: return "Error " + itos(p_error);
	}
}

bool process_running(pid_t p_pid) {
	int status = 0;
	return ::waitpid(p_pid, &status, WNOHANG) == 0;
}

void kill_process(pid_t p_pid) {
	// OS.kill: SIGKILL, then waited for (no zombie)
	if (::kill(p_pid, SIGKILL) == 0) {
		int status;
		::waitpid(p_pid, &status, 0);
	}
}

std::string executable_dir() {
	char buffer[4096] = {};
#ifdef __APPLE__
	uint32_t size = sizeof(buffer);
	if (_NSGetExecutablePath(buffer, &size) != 0) return ".";
	char resolved[4096];
	if (::realpath(buffer, resolved)) std::strncpy(buffer, resolved, sizeof(buffer) - 1);
#else
	ssize_t n = ::readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
	if (n <= 0) return ".";
	buffer[n] = 0;
#endif
	std::string path = buffer;
	size_t slash = path.rfind('/');
	return slash == std::string::npos ? "." : path.substr(0, slash);
}

// user:// as Godot gave it to this project (only for the default
// --accounts=user://bridge-accounts): app_userdata/<config/name>. The name was
// game/project.godot's config/name (removed with the Godot project, 2026-11-29);
// it has none of the characters Godot replaces (\/:*?"<>|), so the folder is the
// one the Godot bridge and earlier C++ bridges used.
std::string godot_user_dir(const std::string &p_game_dir) {
	const std::string name = "Starbreak Movement, Blast, and Inventory Study";
	const char *home = std::getenv("HOME");
	std::string base = home ? home : ".";
#ifdef __APPLE__
	base += "/Library/Application Support/Godot";
#else
	const char *xdg = std::getenv("XDG_DATA_HOME");
	base = xdg && *xdg ? std::string(xdg) + "/godot" : base + "/.local/share/godot";
#endif
	return base + "/app_userdata/" + name;
}

// [?&]<key>=([...]+): every match left to right (RegEx.search_all), as the
// characters `allowed` takes
std::vector<String> query_values(const String &p_url, const String &p_key, bool (*p_allowed)(char32_t)) {
	std::vector<String> out;
	String marker = p_key + "=";
	int64_t n = p_url.length();
	for (int64_t i = 0; i < n;) {
		char32_t c = p_url[i];
		if ((c == U'?' || c == U'&') && p_url.substr(i + 1, marker.length()) == marker) {
			int64_t from = i + 1 + marker.length(), to = from;
			while (to < n && p_allowed(p_url[to])) ++to;
			if (to > from) {
				out.push_back(p_url.substr(from, to - from));
				i = to;
				continue;
			}
		}
		++i;
	}
	return out;
}
bool address_char(char32_t c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') || c == '.' || c == ':'; }
bool digit_char(char32_t c) { return c >= '0' && c <= '9'; }

// A protobuf message's top-level fields, as web_bridge.gd's fields() reads
// them (including its leniency with a cut-off varint).
struct Field {
	int64_t number = 0;
	int wire = 0;
	int64_t value = 0;
	PackedByteArray bytes;
};

int64_t varint(const PackedByteArray &p_data, int64_t &r_at) {
	int64_t value = 0;
	int64_t shift = 0;
	while (r_at < p_data.size()) {
		uint8_t byte = p_data[r_at];
		r_at += 1;
		value |= int64_t(uint64_t(byte & 0x7f) << (shift & 63));
		shift += 7;
		if ((byte & 0x80) == 0) return value;
	}
	r_at = -1;
	return 0;
}

std::vector<Field> fields(const PackedByteArray &p_data) {
	std::vector<Field> out;
	int64_t at = 0;
	while (at >= 0 && at < p_data.size()) {
		int64_t tag = varint(p_data, at);
		if (at < 0) break;
		int wire = int(tag & 7);
		Field field;
		field.number = tag >> 3;
		field.wire = wire;
		if (wire == 0) {
			field.value = varint(p_data, at);
			out.push_back(field);
		} else if (wire == 1) {
			at += 8;
		} else if (wire == 2) {
			int64_t size = varint(p_data, at);
			if (at < 0 || at + size > p_data.size()) break;
			field.bytes = p_data.slice(at, at + size);
			out.push_back(field);
			at += size;
		} else if (wire == 5) {
			at += 4;
		} else {
			break;
		}
	}
	return out;
}

// A control Delta's action ("sync", "accountname", ...): its StatBoost's
// subtypestr (#6) is "action\nargument". false for any other Delta.
bool control_action(const PackedByteArray &p_delta, String &r_action) {
	for (const Field &field : fields(p_delta)) {
		if (field.number == 6 && field.wire == 2) {
			std::vector<Field> inner = fields(field.bytes);
			bool control = false;
			for (const Field &f : inner) {
				if (f.number == 5 && f.wire == 0 && f.value == CONTROL_SUBTYPE) control = true;
			}
			if (!control) return false;
			for (const Field &f : inner) {
				if (f.number == 6 && f.wire == 2) {
					r_action = f.bytes.get_string_from_utf8().get_slice("\n", 0);
					return true;
				}
			}
			r_action = String();
			return true;
		}
	}
	return false;
}

// Plain frame for the browser: type, big-endian length, payload.
PackedByteArray plain_frame(int64_t p_type, const PackedByteArray &p_payload) {
	int64_t n = p_payload.size();
	PackedByteArray out = bytes_of({ p_type, (n >> 24) & 255, (n >> 16) & 255, (n >> 8) & 255, n & 255 });
	out.append_array(p_payload);
	return out;
}

int64_t code_of(const String &p_error) {
	if (p_error.contains("e-mail")) return RC_EMAIL_IN_USE;
	if (p_error.contains("taken")) return RC_USERNAME_IN_USE;
	if (p_error.contains("Passwords")) return RC_INVALID_PASSWORD;
	if (p_error.contains("Names")) return RC_INVALID_USERNAME;
	if (p_error.contains("Too many")) return RC_TOO_MANY_LOGIN_FAILURES;
	return RC_INVALID_CREDENTIALS;
}

} // namespace

class Session;

class Bridge {
public:
	TcpListener listener;
	std::vector<std::shared_ptr<Session>> sessions;
	WebAccounts accounts;
	Ref<StarBreakProtocol> codec;
	String target_host = "127.0.0.1";
	int64_t target_port = 2048;
	String public_host = "127.0.0.1";
	int64_t public_port = 24700;
	String cluster_name = "BarSteak";
	Dictionary privileged_names;
	String accounts_dir;
	Dictionary banned;
	int64_t banned_mtime = -1;
	String singleplayer_map = "eschaton";
	PackedByteArray hello_payload;
	std::map<int64_t, pid_t> private_servers; // port -> pid of a running private server
	std::string game_dir;
	std::string server_binary;
	// TCP_NODELAY on both of a session's sockets (BARSTEAK_BRIDGE_NODELAY=0: off)
	bool no_delay = true;
	int64_t served_runtime = -1;
	uint64_t served_checked = 0;
	int64_t served_modified = -1;
	uint64_t next_reap = 0;

	// _learn_hello's probe (a coroutine in the script: retried for a minute)
	std::unique_ptr<TcpStream> probe;
	Ref<StarBreakProtocol> reader;
	bool learning = false;
	uint64_t learn_until = 0, learn_next = 0;

	bool ready(const std::map<std::string, std::string> &p_options);
	void frame();
	void learn_hello_step();
	int64_t wanted_runtime();
	bool privileged(const String &p_account);
	String banned_path() const { return accounts_dir.path_join("banned.json"); }
	void load_banned();
	bool is_banned(const String &p_account, const String &p_device);
	void ban_device(const String &p_device);
	PackedByteArray login_refusal(int64_t p_code = RC_INVALID_CREDENTIALS, const String &p_words = "Wrong name or password.");
	PackedByteArray singleplayer_hello();
	bool start_private(const String &p_key, int64_t &r_port);
	void stop_private(int64_t p_port);
	static String browser_address(const String &p_url);
	static String host_of(const String &p_url, const String &p_fallback);
	void collect_fds(std::vector<pollfd> &r_fds);
};

class Session : public std::enable_shared_from_this<Session> {
public:
	Bridge *bridge = nullptr;
	WsPeer ws;
	std::unique_ptr<TcpStream> server = std::make_unique<TcpStream>();
	Ref<StarBreakProtocol> from_browser;
	Ref<StarBreakProtocol> to_server;
	// "" until the first Connect; "login" (answered here) or "play" (relayed)
	String mode;
	String account;
	bool waiting = false;
	bool done = false;
	int64_t held_back = 0;
	uint64_t opened_at = ticks_msec();
	// a Singleplayer socket ("/single"): its own server, started on PLAY
	bool singleplayer = false;
	bool checked_path = false;
	int64_t private_port = -1;
	uint64_t private_since = 0;
	PackedByteArray pending_connect;
	uint64_t last_attempt = 0;
	// the extension's runtime is in this client: control messages go through
	bool runtime = false;
	// The browser's own address (browser_address), "" for one on this machine.
	String network;
	// its version (the socket's "bs="; 0 without one)
	int64_t runtime_version = 0;
	// The name the account's character is saved under (WebAccounts.profile_of).
	String profile;
	// the library's reports this client sent (type -> count), for the log
	Dictionary reports;
	String last_from_browser = "nothing";
	int64_t client_lines = 0;
	String device;
	String official;

	Session(Bridge *p_bridge, int p_fd);
	void close(String p_why = String());
	String runtime_words();
	void poll();
	void from_server();
	void from_client(int64_t p_type, const PackedByteArray &p_payload);
	String who(const String &p_guid, const String &p_accountid);
	String own_guest();
	void adopt_official_name();
	void join(const Dictionary &p_join, const PackedByteArray &p_payload);
	void joined_as(const AccountResult &p_result, const String &p_who, const PackedByteArray &p_payload);
	void finish_private_join();
	void send_connect(const PackedByteArray &p_payload);
	void sign_in(const Dictionary &p_connect);
	bool new_network_for_admin(const String &p_name);
	void answer_login(const AccountResult &p_result, bool p_created);
	Dictionary clusters();
};

// ---- the bridge ------------------------------------------------------------------------

// The version to ask for: what is served, else this checkout's. Read again
// when the file changes (looked at no more than every 10 s).
int64_t Bridge::wanted_runtime() {
	uint64_t now = ticks_msec();
	if (served_checked == 0 || now - served_checked > 10000) {
		served_checked = now;
		if (FileAccess::file_exists(SERVED_INJECT)) {
			int64_t modified = int64_t(FileAccess::get_modified_time(SERVED_INJECT));
			if (modified != served_modified) {
				served_modified = modified;
				// RegEx "const RUNTIME = (\d+);", the first match
				String text = FileAccess::get_file_as_string(SERVED_INJECT);
				String marker = "const RUNTIME = ";
				served_runtime = -1;
				for (int64_t at = text.find(marker); at >= 0; at = text.find(marker, at + 1)) {
					int64_t from = at + marker.length(), to = from;
					while (to < text.length() && digit_char(text[to])) ++to;
					if (to > from && to < text.length() && text[to] == U';') {
						served_runtime = text.substr(from, to - from).to_int();
						break;
					}
				}
			}
		} else {
			served_runtime = -1;
		}
	}
	return served_runtime > 0 ? served_runtime : CURRENT_RUNTIME;
}

// The browser's own address, for the game server's --max-per-ip: Caddy adds
// it to the socket's URL as bsip=, after anything the browser put there
// itself: the last counts. "" without one.
String Bridge::browser_address(const String &p_url) {
	std::vector<String> found = query_values(p_url, "bsip", address_char);
	return found.empty() ? String() : found.back();
}

// The host name a browser reached the bridge on (its socket's Host header),
// else `fallback` (--public): PLAY in the title's server list goes there.
String Bridge::host_of(const String &p_url, const String &p_fallback) {
	if (!p_url.contains("://")) return p_fallback;
	String host = p_url.get_slice("://", 1).get_slice("/", 0).get_slice("?", 0).get_slice(":", 0).to_lower();
	if (host.length() > 253) return p_fallback;
	// ^[a-z0-9]([a-z0-9-]*[a-z0-9])?(\.[a-z0-9]([a-z0-9-]*[a-z0-9])?)*$
	int64_t n;
	pcre_end_ok(host, n);
	auto alnum = [](char32_t c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
	bool ok = n > 0;
	int64_t label_start = 0;
	for (int64_t i = 0; ok && i <= n; ++i) {
		if (i == n || host[i] == U'.') {
			if (i == label_start || !alnum(host[label_start]) || !alnum(host[i - 1])) ok = false;
			label_start = i + 1;
		} else if (!alnum(host[i]) && host[i] != U'-') {
			ok = false;
		}
	}
	return ok ? host : p_fallback;
}

// Admin and owner web accounts: a saved login of one from a network it has
// not signed in from with its password needs the password again.
bool Bridge::privileged(const String &p_account) {
	String key = p_account.strip_edges().to_lower();
	if (privileged_names.is_empty() || key.is_empty()) return false;
	return privileged_names.has(key) || privileged_names.has(String(accounts.profile_of(key)).to_lower());
}

// Banned players: <accounts>/banned.json, {"names": [...], "profiles": [...],
// "devices": [...]} (lower case), read again whenever it changes.
void Bridge::load_banned() {
	String path = banned_path();
	int64_t mtime = FileAccess::file_exists(path) ? int64_t(FileAccess::get_modified_time(path)) : 0;
	if (mtime == banned_mtime) return;
	banned_mtime = mtime;
	banned = dict({ { "names", Dictionary() }, { "profiles", Dictionary() }, { "devices", Dictionary() } });
	Variant data = mtime > 0 ? JSON::parse_string(FileAccess::get_file_as_string(path)) : Variant();
	if (data.get_type() == Variant::DICTIONARY) {
		Dictionary lists = data;
		Array names = banned.keys();
		for (int64_t i = 0; i < names.size(); ++i) {
			Variant entries = lists.get(names[i], Array());
			if (entries.get_type() != Variant::ARRAY) continue;
			Array list = entries;
			Dictionary into = banned[names[i]];
			for (int64_t j = 0; j < list.size(); ++j) {
				String entry = String(list[j]).strip_edges();
				if (!entry.is_empty()) into[entry.to_lower()] = true;
			}
		}
	}
	print_line(fmt("BRIDGE BANNED list: %d names, %d saves, %d browsers", Array::make(Dictionary(banned["names"]).size(),
																				   Dictionary(banned["profiles"]).size(), Dictionary(banned["devices"]).size())));
}

bool Bridge::is_banned(const String &p_account, const String &p_device) {
	load_banned();
	String key = p_account.strip_edges().to_lower();
	if (!key.is_empty() && (Dictionary(banned["names"]).has(key) || Dictionary(banned["profiles"]).has(String(accounts.profile_of(key)).to_lower()))) return true;
	return !p_device.is_empty() && Dictionary(banned["devices"]).has(p_device.to_lower());
}

void Bridge::ban_device(const String &p_device) {
	Dictionary devices = banned["devices"];
	if (p_device.is_empty() || devices.has(p_device.to_lower())) return;
	devices[p_device.to_lower()] = true;
	String temporary = banned_path() + ".tmp";
	FILE *file = std::fopen(globalize(temporary).c_str(), "wb");
	if (!file) return;
	String text = JSON::stringify(dict({ { "names", Dictionary(banned["names"]).keys() }, { "profiles", Dictionary(banned["profiles"]).keys() },
										  { "devices", devices.keys() } }),
			"\t");
	CharString utf8 = text.utf8();
	std::fwrite(utf8.get_data(), 1, size_t(utf8.length()), file);
	std::fclose(file);
	std::rename(globalize(temporary).c_str(), globalize(banned_path()).c_str());
	banned_mtime = int64_t(FileAccess::get_modified_time(banned_path()));
}

// A refused sign-in. The client's LoginResponse has required fields: a bare
// code fails to parse there and reads as a lost connection, not a refusal.
PackedByteArray Bridge::login_refusal(int64_t p_code, const String &p_words) {
	return codec->encode("LoginResponse", dict({ { "code", p_code }, { "guid", "" }, { "secret", "" }, { "accountid", "" },
												 { "username", "" }, { "isprod", true }, { "created", false }, { "error", p_words } }));
}

// A Hello for a Singleplayer socket: the shared server's, with a new challenge.
PackedByteArray Bridge::singleplayer_hello() {
	if (hello_payload.size() < 5 || hello_payload[0] != 0x0d) return PackedByteArray();
	PackedByteArray payload = hello_payload.duplicate();
	int64_t hid = int64_t(randi());
	for (int i = 0; i < 4; ++i) payload.set(1 + i, uint8_t((hid >> (8 * i)) & 255));
	return payload;
}

// A private server for `key` on a free port; false when full.
bool Bridge::start_private(const String &p_key, int64_t &r_port) {
	for (auto it = private_servers.begin(); it != private_servers.end();) {
		if (!process_running(it->second)) it = private_servers.erase(it);
		else ++it;
	}
	if (private_servers.size() >= MAX_SINGLEPLAYER) return false;
	int64_t port = -1;
	for (int64_t candidate = SINGLEPLAYER_PORT_FIRST; candidate <= SINGLEPLAYER_PORT_LAST; ++candidate) {
		if (!private_servers.count(candidate)) {
			port = candidate;
			break;
		}
	}
	if (port < 0) return false;
	String folder = accounts_dir.path_join("singleplayer");
	make_dir_recursive(folder);
	// starbreak_server.tscn's options, as the Godot bridge passed them
	// (--headless and the scene path were Godot's own)
	std::vector<std::string> args = { server_binary, "--path=" + game_dir, "--no-persistence", "--port=" + std::to_string(port),
		"--bind=127.0.0.1", "--max-clients=1", "--profile=" + folder.path_join(p_key + ".json").bs_utf8(),
		"--parent-pid=" + std::to_string(int64_t(::getpid())), "--map=" + singleplayer_map.bs_utf8() };
	std::vector<char *> argv;
	for (std::string &arg : args) argv.push_back(arg.data());
	argv.push_back(nullptr);
	pid_t parent = ::getpid();
	pid_t pid = ::fork();
	if (pid == 0) {
#ifdef BS_HAVE_PRCTL
		// --parent-pid's promise (the server ends with the bridge), kept by the
		// kernel too
		::prctl(PR_SET_PDEATHSIG, SIGTERM);
		if (::getppid() != parent) ::_exit(1);
#endif
		(void)parent;
		::execv(argv[0], argv.data());
		::_exit(127);
	}
	if (pid <= 0) return false;
	private_servers[port] = pid;
	print_line(fmt("BRIDGE singleplayer for %s: port %d (pid %d)", Array::make(p_key, port, int64_t(pid))));
	r_port = port;
	return true;
}

void Bridge::stop_private(int64_t p_port) {
	auto found = private_servers.find(p_port);
	if (found == private_servers.end()) return;
	pid_t pid = found->second;
	if (process_running(pid)) kill_process(pid);
	private_servers.erase(found);
}

bool Bridge::ready(const std::map<std::string, std::string> &p_options) {
	auto option = [&p_options](const char *p_name, const String &p_default) -> String {
		auto found = p_options.find(p_name);
		return found == p_options.end() ? p_default : String::bs_from_utf8(found->second);
	};
	const char *nodelay = std::getenv("BARSTEAK_BRIDGE_NODELAY");
	no_delay = !(nodelay && std::string(nodelay) == "0");
	int64_t port = option("port", "24700").to_int();
	String bind = option("bind", "127.0.0.1");
	String target = option("target", "127.0.0.1:2048");
	target_host = target.get_slice(":", 0);
	target_port = target.get_slice(":", 1).to_int();
	String publics = option("public", "127.0.0.1:" + itos(port));
	public_host = publics.get_slice(":", 0);
	public_port = publics.get_slice(":", 1).to_int();
	cluster_name = option("name", cluster_name);
	singleplayer_map = option("singleplayer-map", singleplayer_map);
	codec.instantiate();
	if (!codec->open()) {
		print_error("BRIDGE protocol layouts: " + codec->get_error());
		return false;
	}
	accounts_dir = option("accounts", "user://bridge-accounts");
	for (const char *list_name : { "admin-accounts", "owner-accounts", "admins" }) {
		PackedStringArray entries = option(list_name, "").split(",", false);
		for (int64_t i = 0; i < entries.size(); ++i) {
			if (!entries[i].strip_edges().is_empty()) privileged_names[entries[i].strip_edges().to_lower()] = true;
		}
	}
	String problem = accounts.open(accounts_dir);
	if (!problem.is_empty()) {
		print_error("BRIDGE accounts: " + problem);
		return false;
	}
	if (!listener.listen(int(port), bind.bs_utf8())) {
		print_error(fmt("BRIDGE cannot listen on %s:%d", Array::make(bind, port)));
		return false;
	}
	print_line(fmt("BRIDGE listening %s:%d -> %s; PLAY at %s:%d; %d accounts", Array::make(bind, port, target, public_host, public_port, accounts.accounts.size())));
	// _learn_hello: the shared server's Hello (game version and data version),
	// once, retried for a minute: the bridge may start before the server.
	reader.instantiate();
	reader->open();
	probe = std::make_unique<TcpStream>();
	learning = true;
	learn_until = ticks_msec() + 60000;
	learn_next = 0;
	learn_hello_step();
	return true;
}

void Bridge::learn_hello_step() {
	if (!learning || ticks_msec() < learn_next) return;
	if (!(ticks_msec() < learn_until && hello_payload.is_empty())) {
		probe->disconnect_from_host();
		learning = false;
		print_line(String("BRIDGE singleplayer ") + (!hello_payload.is_empty() ? "ready" : "unavailable (no Hello from the shared server)"));
		return;
	}
	probe->poll();
	TcpStream::Status status = probe->get_status();
	if (status == TcpStream::STATUS_NONE || status == TcpStream::STATUS_ERROR) {
		probe = std::make_unique<TcpStream>();
		probe->connect_to_host(target_host.bs_utf8(), int(target_port));
		learn_next = ticks_msec() + 500;
		return;
	}
	if (status == TcpStream::STATUS_CONNECTED && probe->get_available_bytes() > 0) {
		PackedByteArray got = probe->get_data(probe->get_available_bytes());
		reader->feed(got);
		Dictionary hello = reader->take_frame();
		if (!hello.is_empty() && int64_t(hello["type"]) == 1) hello_payload = hello["payload"];
	}
	learn_next = ticks_msec() + 100;
}

void Bridge::frame() {
	for (;;) {
		int fd = listener.take_connection();
		if (fd < 0) break;
		if (sessions.size() >= MAX_SESSIONS) {
			::close(fd);
			continue;
		}
		sessions.push_back(std::make_shared<Session>(this, fd));
	}
	std::vector<std::shared_ptr<Session>> polling = sessions;
	for (const auto &session : polling) {
		session->poll();
		if (session->done) sessions.erase(std::remove(sessions.begin(), sessions.end(), session), sessions.end());
	}
	// A Singleplayer server that has ended stays a zombie until asked for its
	// exit: every 5 s.
	if (!private_servers.empty() && ticks_msec() >= next_reap) {
		next_reap = ticks_msec() + 5000;
		for (auto it = private_servers.begin(); it != private_servers.end();) {
			if (!process_running(it->second)) it = private_servers.erase(it);
			else ++it;
		}
	}
	learn_hello_step();
	// the hashes that finished (Godot's call_deferred, after the frame)
	accounts.run_finished();
}

void Bridge::collect_fds(std::vector<pollfd> &r_fds) {
	r_fds.clear();
	r_fds.push_back({ listener.fd(), POLLIN, 0 });
	r_fds.push_back({ accounts.wake_fd(), POLLIN, 0 });
	if (learning && hello_payload.is_empty() && probe && probe->fd() >= 0) r_fds.push_back({ probe->fd(), short(POLLIN | (probe->wants_write() ? POLLOUT : 0)), 0 });
	for (const auto &session : sessions) {
		if (session->ws.fd() >= 0) r_fds.push_back({ session->ws.fd(), short(POLLIN | (session->ws.wants_write() ? POLLOUT : 0)), 0 });
		bool serviced = !session->pending_connect.is_empty() || (session->mode != "login" && (session->mode == "play" || !session->singleplayer));
		if (serviced && session->server->fd() >= 0) r_fds.push_back({ session->server->fd(), short(POLLIN | (session->server->wants_write() ? POLLOUT : 0)), 0 });
	}
}

// ---- a browser's socket ------------------------------------------------------------------

Session::Session(Bridge *p_bridge, int p_fd) :
		bridge(p_bridge) {
	ws.supported_protocols = { "binary" };
	// the client answers each state request with its whole world (143 KB in
	// egy_run@boss), and the server keeps up to six requests in flight
	ws.inbound_buffer_size = 4 << 20;
	ws.outbound_buffer_size = 8 << 20;
	ws.max_queued_packets = 4096;
	ws.accept_stream(p_fd, bridge->no_delay);
	from_browser.instantiate();
	to_server.instantiate();
	from_browser->open();
	to_server->open();
}

void Session::close(String p_why) {
	if (done) return;
	done = true;
	if (p_why.is_empty()) {
		p_why = ws.get_ready_state() == WsPeer::STATE_CLOSED ? fmt("browser closed (code %d %s)", Array::make(int64_t(ws.get_close_code()), ws.get_close_reason())) : String("bridge closed");
	}
	server->disconnect_from_host();
	ws.close();
	if (private_port > 0) bridge->stop_private(private_port);
	if (!account.is_empty()) {
		print_line(fmt("BRIDGE %s left: %s (%s; reports %s; %d control messages held back)", Array::make(account, p_why, runtime_words(), reports, held_back)));
	}
}

String Session::runtime_words() {
	if (!runtime) return "no runtime";
	int64_t wanted = bridge->wanted_runtime();
	return fmt("runtime %d%s", Array::make(runtime_version, runtime_version >= wanted ? String() : fmt(", OLD (current is %d)", Array::make(wanted))));
}

void Session::poll() {
	ws.poll();
	WsPeer::State state = ws.get_ready_state();
	if (state == WsPeer::STATE_CLOSED) {
		close();
		return;
	}
	if (state != WsPeer::STATE_OPEN) {
		if (ticks_msec() - opened_at > 15000) close();
		return;
	}
	if (!checked_path) {
		checked_path = true;
		network = Bridge::browser_address(ws.get_requested_url());
		singleplayer = ws.get_requested_url().contains(SINGLEPLAYER_PATH);
		std::vector<String> said = query_values(ws.get_requested_url(), "bs", digit_char);
		runtime_version = !said.empty() ? said.front().to_int() : 0;
		runtime = runtime_version >= 2;
		if (singleplayer) {
			PackedByteArray hello = bridge->singleplayer_hello();
			if (hello.is_empty()) {
				close();
				return;
			}
			ws.send(plain_frame(1, hello));
		} else {
			server->connect_to_host(bridge->target_host.bs_utf8(), int(bridge->target_port));
			if (bridge->no_delay) server->set_no_delay(true);
		}
	}
	if (!pending_connect.is_empty()) {
		finish_private_join();
		return;
	}
	if (mode != "login" && (mode == "play" || !singleplayer)) {
		server->poll();
		TcpStream::Status status = server->get_status();
		if (status == TcpStream::STATUS_ERROR || (status == TcpStream::STATUS_NONE && mode == "play")) {
			close(String("server connection ") + (status == TcpStream::STATUS_ERROR ? "failed" : "closed"));
			return;
		}
		if (status == TcpStream::STATUS_CONNECTED) from_server();
	}
	while (ws.get_available_packet_count() > 0 && !done) {
		PackedByteArray packet = ws.get_packet();
		from_browser->feed(packet);
		while (!waiting && !done) {
			Dictionary frame = from_browser->take_frame();
			if (frame.is_empty()) break;
			PackedByteArray payload = frame["payload"];
			last_from_browser = fmt("%d (%d bytes)", Array::make(int64_t(frame["type"]), payload.size()));
			from_client(int64_t(frame["type"]), payload);
		}
		if (!from_browser->get_error().is_empty()) {
			close(fmt("browser stream: %s after %s; packet of %d bytes starts %s",
					Array::make(from_browser->get_error(), last_from_browser, packet.size(), packet.slice(0, 24).hex_encode())));
		}
	}
}

void Session::from_server() {
	while (!done) {
		int64_t available = std::min(server->get_available_bytes(), READ_BYTES);
		if (available <= 0) return;
		bool ok = false;
		PackedByteArray got = server->get_data(available, &ok);
		if (!ok) return;
		to_server->feed(got);
		for (;;) {
			Dictionary frame = to_server->take_frame();
			if (frame.is_empty()) break;
			PackedByteArray payload = frame["payload"];
			int64_t type = int64_t(frame["type"]);
			if (type == 8 && !account.is_empty()) {
				// Joined says who the player is: the account here, not the
				// server's own numbering (the client keeps it as its login)
				Dictionary joined = bridge->codec->decode("Joined", payload);
				if (bridge->codec->get_error().is_empty()) {
					String key = account.to_lower();
					payload = bridge->codec->encode("Joined", dict({ { "guid", bridge->accounts.is_guest(key) && !device.is_empty() ? String() : key },
																	 { "accountid", key }, { "username", account }, { "isadmin", bool(joined.get("isadmin_", false)) } }));
				} else {
					bridge->codec->reset();
				}
			}
			if (type == 12) {
				String action;
				if (control_action(payload, action)) {
					// the account's name when the server asks (never before the
					// player is in the game)
					if (action == "accountname" && !account.is_empty()) {
						// The server keeps saves by the first name it hears (135)
						// and knows the player by the last: an account made from a
						// guest says the guest's name first, for its character.
						if (profile != account.to_lower() && !profile.is_empty()) {
							server->put_data(to_server->frame(135, bridge->codec->encode("PlayerText", dict({ { "text", profile } }))));
						}
						server->put_data(to_server->frame(135, bridge->codec->encode("PlayerText", dict({ { "text", account } }))));
						print_line(fmt("BRIDGE %s: account name sent on the server's request%s", Array::make(account,
																									  profile == account.to_lower() ? String() : fmt(" (character of %s)", Array::make(profile)))));
					}
					// the game refused the name (another player's): a guest named
					// by a StarBreak name goes back to its Spark name
					if (action == "nametaken" && bridge->accounts.is_guest(account.to_lower())) {
						String spark = bridge->accounts.unname_guest(account);
						if (!spark.is_empty()) {
							print_line(fmt("BRIDGE GUEST %s: the game has the name for someone else; back to %s", Array::make(account, spark)));
							account = spark;
						}
					}
					if (!runtime) {
						held_back += 1;
						continue;
					}
				}
			}
			int sent = ws.send(plain_frame(type, payload));
			if (sent != OK) {
				close(fmt("could not pass %d bytes on to the browser (%s)", Array::make(payload.size(), error_string(sent))));
				return;
			}
		}
		if (!to_server->get_error().is_empty()) {
			close("server stream: " + to_server->get_error());
			return;
		}
	}
}

void Session::from_client(int64_t p_type, const PackedByteArray &p_payload) {
	if (p_type == DEVICE) {
		// This browser's own key (message 137, first on every socket of the
		// extension's runtime): its guest account comes back to it.
		String said = p_payload.slice(0, 64).get_string_from_utf8();
		if (WebAccounts::valid_device(said)) device = said;
		return;
	}
	if (p_type == OFFICIAL_NAME) {
		// The player's own StarBreak name (144): a suggestion only, for a
		// guest; it signs in as no one.
		String named = p_payload.slice(0, 32).get_string_from_utf8().strip_edges();
		if (WebAccounts::valid_name(named)) official = named;
		return;
	}
	if (p_type == CLIENT_LOG) {
		// What the extension's runtime saw go wrong in the page: logged here,
		// never sent on.
		client_lines += 1;
		if (client_lines <= 80) {
			print_line(fmt("BRIDGE %s client: %s", Array::make(!account.is_empty() ? account : String("(signing in)"),
															   p_payload.slice(0, 600).get_string_from_utf8().replace("\n", " | "))));
		}
		return;
	}
	if (mode == "play") {
		if (p_type >= 128) reports[p_type] = int64_t(reports.get(p_type, int64_t(0))) + 1;
		if (p_type >= 140 && p_type <= 143) {
			// an empty bay (the desktop library sends an empty CharacterProperties)
			server->put_data(to_server->frame(132, bridge->codec->encode("CharacterProperties", dict({ { "charslotid", p_type - 140 } }))));
			return;
		}
		server->put_data(to_server->frame(p_type, p_payload));
		return;
	}
	if (p_type != 3) return;
	Dictionary connect = bridge->codec->decode("Connect", p_payload);
	if (!bridge->codec->get_error().is_empty()) {
		bridge->codec->reset();
		close();
		return;
	}
	if (connect.has("join_")) {
		Variant join_value = connect.get("join_", Dictionary());
		join(join_value.get_type() == Variant::DICTIONARY ? Dictionary(join_value) : Dictionary(), p_payload);
	} else {
		sign_in(connect);
	}
}

// The account a login or a join names: accountid_ (ours is the account's
// lower-case name), else guid_ (a username or the e-mail signed up with).
String Session::who(const String &p_guid, const String &p_accountid) {
	String id = p_accountid.strip_edges().to_lower();
	if (WebAccounts::valid_name(id) && bridge->accounts.accounts.has(id)) return id;
	return bridge->accounts.resolve(p_guid);
}

// The guest this browser plays (its lower-case name), by the browser's key.
String Session::own_guest() {
	adopt_official_name();
	return bridge->accounts.device_guest(device);
}

// This browser's guest, while it still has a made-up Spark name, takes the
// player's own StarBreak name (144) when nobody has it.
void Session::adopt_official_name() {
	if (official.is_empty() || device.is_empty()) return;
	String guest = bridge->accounts.device_guest(device);
	if (guest.is_empty() || !WebAccounts::spark_name(String(Dictionary(bridge->accounts.accounts[guest]).get("name", guest)))) return;
	String why = bridge->accounts.rename_guest(guest, official);
	print_line(fmt("BRIDGE GUEST %s %s", Array::make(guest, why.is_empty() ? "is now " + official : "keeps its name: " + why)));
	official = !why.is_empty() ? String() : official;
}

namespace {
String text_of(const Dictionary &p_from, const char *p_key) { return String(p_from.get(p_key, "")); }
Dictionary dict_of(const Dictionary &p_from, const char *p_key) {
	Variant v = p_from.get(p_key, Dictionary());
	return v.get_type() == Variant::DICTIONARY ? Dictionary(v) : Dictionary();
}
} // namespace

// PLAY: the account's token, then on to the server.
void Session::join(const Dictionary &p_join, const PackedByteArray &p_payload) {
	String whom = who(text_of(p_join, "guid_"), text_of(p_join, "accountid_"));
	if (whom.is_empty() && !own_guest().is_empty()) {
		// (the script's argument order: known(_own_guest()), then _own_guest())
		AccountResult result = bridge->accounts.known(own_guest());
		String guest = own_guest();
		joined_as(result, guest, p_payload);
		return;
	}
	if (whom.is_empty() && !device.is_empty()) {
		// this browser's first game: its guest (named by the player's own
		// StarBreak name when nobody has it)
		AccountResult made = bridge->accounts.guest(official);
		print_line(fmt("BRIDGE LOGIN %s: a new guest for this browser", Array::make(made.name)));
		joined_as(made, made.name.to_lower(), p_payload);
		return;
	}
	waiting = true;
	auto self = shared_from_this();
	PackedByteArray payload = p_payload;
	bridge->accounts.request("token", whom, text_of(p_join, "secret_"), [self, whom, payload](const AccountResult &result) {
		self->waiting = false;
		if (self->done) return;
		if (result.ok && self->new_network_for_admin(result.name)) {
			self->ws.send(plain_frame(4, self->bridge->login_refusal(RC_INVALID_CREDENTIALS, ADMIN_NEW_NETWORK)));
			self->close();
			return;
		}
		self->joined_as(result, whom, payload);
	});
}

void Session::joined_as(const AccountResult &p_result, const String &p_who, const PackedByteArray &p_payload) {
	if (!p_result.ok) {
		print_line(fmt("BRIDGE PLAY refused for \"%s\": %s", Array::make(p_who.left(24), p_result.error)));
		ws.send(plain_frame(4, bridge->login_refusal()));
		close();
		return;
	}
	if (bridge->is_banned(p_result.name, device)) {
		print_line(fmt("BRIDGE BANNED PLAY refused for %s%s", Array::make(p_result.name, !network.is_empty() ? " from " + network : String())));
		bridge->ban_device(device);
		ws.send(plain_frame(4, bridge->login_refusal(RC_INVALID_CREDENTIALS, "This account is banned from BarSteak.")));
		close();
		return;
	}
	account = p_result.name;
	profile = bridge->accounts.profile_of(account);
	bridge->accounts.bind_device(account, device);
	if (singleplayer) {
		int64_t port = -1;
		if (!bridge->start_private(profile, port)) {
			print_line("BRIDGE singleplayer full");
			close();
			return;
		}
		private_port = port;
		private_since = ticks_msec();
		pending_connect = p_payload.duplicate();
		return;
	}
	send_connect(p_payload);
}

// The private server is up: its Hello's challenge goes into the Connect.
void Session::finish_private_join() {
	if (ticks_msec() - private_since > SINGLEPLAYER_BOOT_MS) {
		print_line("BRIDGE singleplayer server did not start");
		close();
		return;
	}
	TcpStream::Status status = server->get_status();
	if (status == TcpStream::STATUS_NONE || status == TcpStream::STATUS_ERROR) {
		// booting: try again every quarter second
		if (ticks_msec() - last_attempt < 250) return;
		last_attempt = ticks_msec();
		server = std::make_unique<TcpStream>();
		server->connect_to_host("127.0.0.1", int(private_port));
		if (bridge->no_delay) server->set_no_delay(true);
		return;
	}
	server->poll();
	if (server->get_status() != TcpStream::STATUS_CONNECTED || server->get_available_bytes() <= 0) return;
	PackedByteArray got = server->get_data(server->get_available_bytes());
	to_server->feed(got);
	Dictionary hello = to_server->take_frame();
	if (hello.is_empty()) return;
	PackedByteArray server_hello = hello["payload"];
	PackedByteArray connect = pending_connect;
	pending_connect = PackedByteArray();
	if (connect.size() >= 5 && connect[0] == 0x0d && server_hello.size() >= 5 && server_hello[0] == 0x0d) {
		for (int i = 0; i < 4; ++i) connect.set(1 + i, server_hello[1 + i]);
	}
	send_connect(connect);
}

// Connect with enckey_ (the browser sends none), then RC4 toward the server.
void Session::send_connect(const PackedByteArray &p_payload) {
	int64_t seed = int64_t(randi());
	PackedByteArray connect = p_payload.duplicate();
	connect.append_array(bytes_of({ 0x15, seed & 255, (seed >> 8) & 255, (seed >> 16) & 255, (seed >> 24) & 255 }));
	// the browser this is for, before its Connect: the server counts players
	// per network by it (report 139)
	if (!network.is_empty()) server->put_data(to_server->frame(139, (network + "\n" + account).to_utf8_buffer()));
	server->put_data(to_server->frame(3, connect));
	to_server->enable_cipher(seed);
	// the account's name goes when the server asks for it ("accountname",
	// from_server): sent before the player was in the game, the server took
	// it for a new account and overwrote its save
	mode = "play";
	print_line(fmt("BRIDGE PLAY as %s%s (%s)", Array::make(account, singleplayer ? String(" (singleplayer)") : String(), runtime_words())));
	// frames that came in behind the Connect
	for (;;) {
		Dictionary frame = from_browser->take_frame();
		if (frame.is_empty()) break;
		from_client(int64_t(frame["type"]), frame["payload"]);
	}
}

// The title's sign-in, answered here.
void Session::sign_in(const Dictionary &p_connect) {
	if (mode != "login") {
		mode = "login";
		server->disconnect_from_host();
	}
	auto self = shared_from_this();
	if (p_connect.has("reg_")) {
		// REGISTER: the guest this browser plays becomes the account
		Dictionary reg = dict_of(p_connect, "reg_");
		// whose guest: this browser's own, or the one whose login it sent
		String guest = own_guest();
		if (guest.is_empty()) {
			String named = who(text_of(reg, "guid_"), text_of(reg, "accountid_"));
			if (bridge->accounts.is_guest(named) && bridge->accounts.token_ok(named, text_of(reg, "secret_"))) guest = named;
		}
		bool was_guest = !guest.is_empty();
		waiting = true;
		bridge->accounts.sign_up(text_of(reg, "newusername_"), text_of(reg, "newpassword_"), text_of(reg, "newguid_"), guest,
				[self, reg, guest, was_guest](const AccountResult &result) {
					self->waiting = false;
					if (self->done) return;
					int64_t code = result.ok ? RC_SUCCESS : code_of(result.error);
					if (result.ok) self->bridge->accounts.remember_network(result.name, self->network);
					bool kept = result.ok && was_guest && self->bridge->accounts.profile_of(result.name) == guest;
					print_line(fmt("BRIDGE REGISTER %s: %s%s", Array::make(reg.get("newusername_", ""), result.ok ? String("ok") : result.error,
																	   kept ? fmt(" (was guest %s; its character stays)", Array::make(guest)) : String())));
					self->ws.send(plain_frame(5, self->bridge->codec->encode("RegisterResponse", dict({ { "code", code }, { "accountid", result.name.to_lower() }, { "secret", result.token }, { "username", result.name }, { "created", result.ok } }))));
				});
		return;
	}
	if (p_connect.has("changepassword_")) {
		Dictionary change = dict_of(p_connect, "changepassword_");
		String whose = bridge->accounts.resolve(text_of(change, "guid_"));
		waiting = true;
		bridge->accounts.change_password(whose, text_of(change, "password_"), text_of(change, "newpassword_"), [self, change, whose](const AccountResult &result) {
			self->waiting = false;
			if (self->done) return;
			if (result.ok) self->bridge->accounts.adopt_email(result.name, text_of(change, "guid_"));
			print_line(fmt("BRIDGE CHANGE PASSWORD %s: %s", Array::make(whose, result.ok ? String("ok") : result.error)));
			self->ws.send(plain_frame(6, self->bridge->codec->encode("ChangePasswordResponse", dict({ { "code", result.ok ? RC_SUCCESS : code_of(result.error) }, { "secret", result.token } }))));
		});
		return;
	}
	if (!p_connect.has("login_")) {
		// "Forgot Password?", a name change, an account import: nothing here
		// sends mail or does those; the client is told no
		ws.send(plain_frame(7, bridge->codec->encode("GeneralResponse", dict({ { "code", RC_NOT_ALLOWED } }))));
		return;
	}
	Dictionary login = dict_of(p_connect, "login_");
	String guid = text_of(login, "guid_");
	String secret = text_of(login, "secret_");
	String password = text_of(login, "password_");
	String whom = !secret.is_empty() && password.is_empty() ? who(guid, text_of(login, "accountid_")) : bridge->accounts.resolve(guid);
	// Nobody named (a new player, or a guest: its client keeps no login of
	// ours), or a remembered login that names no account here.
	if (password.is_empty() && (secret.is_empty() || whom.is_empty())) {
		// "New Spark": this browser's own guest again when it has one
		adopt_official_name();
		AccountResult again = bridge->accounts.guest_for_device(device);
		if (!again.empty) {
			print_line(fmt("BRIDGE LOGIN %s: this browser's guest, signed in again", Array::make(again.name)));
			answer_login(again, false);
			return;
		}
		if (!device.is_empty()) {
			// nobody yet: the guest is made when this browser first plays
			// (join), not for every visitor of the title
			ws.send(plain_frame(4, bridge->codec->encode("LoginResponse", dict({ { "code", RC_SUCCESS }, { "guid", "" }, { "secret", "" }, { "accountid", "" }, { "username", "" }, { "isprod", true }, { "created", false }, { "clusterinfo", clusters() } }))));
			return;
		}
		answer_login(bridge->accounts.guest(official), true);
		return;
	}
	// A password for a name or e-mail no BarSteak account has: most likely an
	// official StarBreak login. Said plainly; what was typed is not logged,
	// and the password goes nowhere.
	if (whom.is_empty() && !password.is_empty()) {
		print_line("BRIDGE LOGIN (no such account): refused");
		ws.send(plain_frame(4, bridge->login_refusal(RC_INVALID_CREDENTIALS, "No BarSteak account has that name or e-mail. BarSteak accounts are separate from official StarBreak ones, so an official login does not work here: choose REGISTER to make one.")));
		return;
	}
	waiting = true;
	// a typed password is checked as one (the client may send a made-up
	// secret beside it); a remembered login is its token
	bool by_token = password.is_empty();
	bridge->accounts.request(by_token ? "token" : "login", whom, by_token ? secret : password, [self, by_token, guid](const AccountResult &result) {
		self->waiting = false;
		if (self->done) return;
		if (result.ok && by_token && self->new_network_for_admin(result.name)) {
			self->ws.send(plain_frame(4, self->bridge->login_refusal(RC_INVALID_CREDENTIALS, ADMIN_NEW_NETWORK)));
			return;
		}
		if (result.ok && !by_token) {
			// an account from before e-mail logins keeps the address typed now
			self->bridge->accounts.adopt_email(result.name, guid);
			self->bridge->accounts.remember_network(result.name, self->network);
		}
		self->answer_login(result, false);
	});
}

// An admin or owner account's remembered login from a network it has not
// signed in from with its password (logged; the caller refuses it).
bool Session::new_network_for_admin(const String &p_name) {
	if (network.is_empty() || !bridge->privileged(p_name) || bridge->accounts.network_known(p_name, network)) return false;
	print_line(fmt("BRIDGE LOGIN %s: a remembered login from a new network, refused: an admin account needs its password there (from %s)", Array::make(p_name, network)));
	return true;
}

void Session::answer_login(const AccountResult &p_result, bool p_created) {
	// the network it came from beside it (an owner can see an account used
	// from somewhere new; nothing is refused for it)
	print_line(fmt("BRIDGE LOGIN %s: %s%s", Array::make(p_result.name, p_result.ok ? String("ok") : p_result.error, !network.is_empty() ? " from " + network : String())));
	if (!p_result.ok) {
		ws.send(plain_frame(4, bridge->login_refusal(code_of(p_result.error), p_result.error)));
		return;
	}
	if (bridge->is_banned(p_result.name, device)) {
		print_line(fmt("BRIDGE BANNED LOGIN refused for %s", Array::make(p_result.name)));
		bridge->ban_device(device);
		ws.send(plain_frame(4, bridge->login_refusal(RC_INVALID_CREDENTIALS, "This account is banned from BarSteak.")));
		return;
	}
	String key = p_result.name.to_lower();
	bridge->accounts.bind_device(key, device);
	// A guest has no guid_, as on the official servers: the title then offers
	// REGISTER and LOGIN beside PLAY. Only for a browser with a key.
	String guid = bridge->accounts.is_guest(key) && !device.is_empty() ? String() : key;
	ws.send(plain_frame(4, bridge->codec->encode("LoginResponse", dict({ { "code", RC_SUCCESS }, { "guid", guid }, { "secret", p_result.token }, { "accountid", key }, { "username", p_result.name }, { "isprod", true }, { "created", p_created }, { "clusterinfo", clusters() } }))));
}

// The title's server list: everyone together, and a game of one's own. A
// Cluster's latitude and longitude are required (Cluster::IsInitialized).
Dictionary Session::clusters() {
	// an old extension says so where its player looks: "SERVER: ..."
	String old = runtime && runtime_version < bridge->wanted_runtime() ? String(" - UPDATE YOUR EXTENSION") : String();
	String host = Bridge::host_of(ws.get_requested_url(), bridge->public_host);
	Array list;
	list.append(dict({ { "name", bridge->cluster_name + old }, { "recommended", true }, { "latitude", 0.0 }, { "longitude", 0.0 },
			{ "location", dict({ { "hostname", host }, { "rawsocketport", int64_t(2048) }, { "websocketport", bridge->public_port } }) } }));
	list.append(dict({ { "name", "Singleplayer" + old }, { "recommended", false }, { "latitude", 0.0 }, { "longitude", 0.0 },
			{ "location", dict({ { "hostname", host + SINGLEPLAYER_PATH }, { "rawsocketport", int64_t(2048) }, { "websocketport", bridge->public_port } }) } }));
	return dict({ { "clusters", list } });
}

} // namespace bs::web

int main(int argc, char **argv) {
	using namespace bs::web;
	std::signal(SIGPIPE, SIG_IGN);
	std::signal(SIGINT, on_signal);
	std::signal(SIGTERM, on_signal);
	bs::compat::set_cmdline(argc, argv);
	// the script's options: every --key=value (a "--" separator and the
	// Godot-only flags are skipped)
	std::map<std::string, std::string> options;
	std::string game_dir = ".";
	for (int i = 1; i < argc; ++i) {
		std::string arg = argv[i];
		if (arg == "--path" && i + 1 < argc) {
			game_dir = argv[++i];
			continue;
		}
		if (arg.rfind("--", 0) == 0 && arg.find('=') != std::string::npos) {
			size_t eq = arg.find('=');
			options[arg.substr(2, eq - 2)] = arg.substr(eq + 1);
		}
	}
	if (options.count("path")) game_dir = options["path"];
	char resolved[4096];
	if (::realpath(game_dir.c_str(), resolved)) game_dir = resolved;
	bs::compat::set_project_dir(game_dir);
	bs::compat::set_user_dir(godot_user_dir(game_dir));

	Bridge bridge;
	bridge.game_dir = game_dir;
	bridge.server_binary = options.count("server-binary") ? options["server-binary"] : executable_dir() + "/barsteak_server";
	if (!bridge.ready(options)) return 1;

	std::vector<pollfd> fds;
	while (!stopping) {
		bridge.collect_fds(fds);
		// Readiness wakes the loop at once (the Godot bridge looked every
		// frame, BRIDGE_SLEEP_US apart); the rest (time limits, retries,
		// the Hello probe) is looked at least every 20 ms.
		int timeout = 20;
		if (::poll(fds.data(), nfds_t(fds.size()), timeout) < 0 && errno != EINTR) {
			std::perror("poll");
			return 1;
		}
		bridge.frame();
	}
	return 0;
}
