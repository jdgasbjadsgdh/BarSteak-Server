// BarSteak crash reports, shared by the Windows (windows/barsteak_client.cpp)
// and Mac (retail_menu.cpp) modules. USER-REQUESTED 2026-11-18 (relayed): a
// player's Windows client crashed in a Star Cathedral chest room, the server
// logged nothing, and the cause was only in that player's own client.log;
// the owner wants such causes without asking players for files.
//
// Disclosed and limited to BarSteak's own crash data (the title screen says
// it is on and how to turn it off; README.txt / READ ME FIRST.txt explain it):
//
//   * When the game crashes, the module writes a crash record into the
//     BarSteak folder's crash/pending.txt: the exception (code or signal),
//     its address as module+offset, the frame addresses, the BarSteak module
//     version, the time, and (kept local) where its own client.log ended.
//   * On the next start the module reads that record and the last 200 lines
//     / 32 KB of BarSteak's own client.log before the crash, scrubs them
//     (build_report) and holds the text. Nothing is read from anywhere else.
//   * On the next MULTIPLAYER connection, after the account report (135), it
//     sends that text once as report 145 (PlayerText) over the game's own
//     connection and writes it to sent.txt (what was sent stays readable by
//     the player). The server answers with the "crashreport" control; only
//     then is pending.txt removed (a server without report 145 ignores it,
//     and the next start sends it again). Never to the singleplayer server,
//     never anywhere but the BarSteak server the player chose.
//   * Off (barsteak.ini crash_reports=0 on Windows, BARSTEAK_CRASH_REPORTS=0
//     on the Mac): nothing is sent; a record is renamed to not-sent.txt.
//
// The server (StarBreakServer, native/src/starbreak_server.cpp) stores it
// under crash-reports/ beside its --profiles folder with the account name and
// time, and logs CLIENT_CRASH_REPORT <account> <module version> <exception>
// <address>.
//
// Only BarSteak's own lines and the game's own log lines are kept (keep_line):
// on the Mac the run's client.log is the game's whole stderr, and other
// programs' output there named the player's Steam ID (MEASURED 2026-11-18:
// steam_api's "Steam_SetMinidumpSteamID: Caching Steam ID: <17 digits>").
// Scrubbing (scrub_line): anything after password / passphrase / token /
// secret / cookie / api key / login key / enckey / credential / bearer /
// authorization / steam id on a line, any word like an e-mail address
// (name@host.domain), any 32+ character run of key-like characters and any 12+ digit
// number become [redacted]; the folder after \Users\, /Users/ or /home/ (the
// player's account name) becomes <user>; bytes other than printable ASCII
// become '?'.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace barsteak_crash {

constexpr int REPORT_TYPE = 145;           // client -> server message type (PlayerText)
constexpr size_t TAIL_LINES = 200;         // client.log lines before the crash
constexpr size_t TAIL_BYTES = 32 * 1024;   // and at most this much of them
constexpr size_t REPORT_BYTES = 40 * 1024; // the whole report, record included
constexpr double SURVIVED_SECONDS = 10.0;  // a normal exit this long after the exception: not a crash

inline char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }
inline std::string lowered(const std::string &s) { std::string out(s); for (char &c : out) c = lower(c); return out; }

// One value for the first line: no spaces, printable ASCII, at most 64 chars.
inline std::string word(const std::string &s) {
	std::string out;
	for (char c : s) {
		if (out.size() >= 64) break;
		out += (c > 0x20 && c < 0x7f) ? c : '_';
	}
	return out.empty() ? "?" : out;
}

inline bool key_char(char c) {
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '+' || c == '/' || c == '=' || c == '_' || c == '-';
}

// The player's account folder in a path: \Users\<name>, /Users/<name>, /home/<name>.
inline std::string hide_user_folders(const std::string &line) {
	static const char *const roots[] = {"\\users\\", "/users/", "/home/"};
	std::string out(line), low = lowered(line);
	for (const char *root : roots) {
		std::string r(root);
		size_t at = 0;
		while ((at = low.find(r, at)) != std::string::npos) {
			size_t start = at + r.size(), end = start;
			while (end < out.size() && out[end] != '\\' && out[end] != '/' && out[end] != ' ' && out[end] != '"' && out[end] != '\'') ++end;
			if (end > start && out.compare(start, end - start, "<user>") != 0) {
				out.replace(start, end - start, "<user>");
				low = lowered(out);
			}
			at = start;
		}
	}
	return out;
}

inline std::string scrub_line(const std::string &raw) {
	std::string line;
	line.reserve(raw.size());
	for (char c : raw) line += (c == '\t' || (c >= 0x20 && c < 0x7f)) ? c : '?';
	line = hide_user_folders(line);
	// The rest of the line after a secret's name.
	static const char *const secrets[] = {"password", "passwd", "passphrase", "token", "secret", "cookie", "apikey", "api_key", "api-key", "api key",
		"loginkey", "login_key", "login-key", "login key", "enckey", "credential", "bearer", "authorization", "steamid", "steam id", "steam_id"};
	std::string low = lowered(line);
	size_t cut = std::string::npos;
	for (const char *secret : secrets) {
		size_t at = low.find(secret);
		if (at != std::string::npos) cut = std::min(cut, at + std::string(secret).size());
	}
	if (cut != std::string::npos && cut < line.size()) line = line.substr(0, cut) + " [redacted]";
	// Words with an '@' and long key-like runs.
	std::string out;
	size_t i = 0;
	while (i < line.size()) {
		if (line[i] == ' ' || line[i] == '\t') { out += line[i++]; continue; }
		size_t end = i;
		while (end < line.size() && line[end] != ' ' && line[end] != '\t') ++end;
		std::string w = line.substr(i, end - i);
		size_t at_sign = w.find('@');
		bool mail = at_sign != std::string::npos && at_sign > 0 && isalnum(static_cast<unsigned char>(w[at_sign - 1])) && w.find('.', at_sign) != std::string::npos;
		if (mail) w = "[redacted]";
		else {
			std::string kept;
			size_t j = 0;
			while (j < w.size()) {
				size_t run = j;
				while (run < w.size() && key_char(w[run])) ++run;
				if (run - j >= 32) kept += "[redacted]";
				else kept.append(w, j, run - j);
				if (run < w.size()) kept += w[run++];
				j = run;
			}
			// long numbers (account ids)
			w.clear();
			for (size_t k = 0; k < kept.size();) {
				size_t digits = k;
				while (digits < kept.size() && kept[digits] >= '0' && kept[digits] <= '9') ++digits;
				if (digits - k >= 12) { w += "[redacted]"; k = digits; }
				else if (digits > k) { w.append(kept, k, digits - k); k = digits; }
				else w += kept[k++];
			}
		}
		out += w;
		i = end;
	}
	return out;
}

// BarSteak's own lines ("[BarSteak] ..."; every line of the Windows module's
// client.log) and the game's own: its glog lines ("I1118 19:36:01.779645
// 83812864 TextureLoader.cc:136] ...") and glog's crash trace ("*** ...",
// "PC: @ ...", "    @ ..."). Not other programs' output.
inline bool keep_line(const std::string &line) {
	if (line.find("[BarSteak]") != std::string::npos) return true;
	if (!line.compare(0, 4, "*** ") || !line.compare(0, 5, "PC: @") || !line.compare(0, 6, "    @ ")) return true;
	// glog: [IWEF]mmdd hh:mm:ss.uuuuuu thread file:line]
	if (line.size() < 22 || (line[0] != 'I' && line[0] != 'W' && line[0] != 'E' && line[0] != 'F')) return false;
	for (size_t i = 1; i <= 4; ++i) if (line[i] < '0' || line[i] > '9') return false;
	if (line[5] != ' ' || line[8] != ':' || line[11] != ':' || line[14] != '.') return false;
	size_t close = line.find("] ");
	return close != std::string::npos && close < 120 && line.find(".cc:") < close;
}

// The last lines of a log excerpt that ended where the crash record says,
// scrubbed, at most max_lines and max_bytes. `whole` is true when the
// excerpt starts at the file's start (else its first, partial line is dropped).
inline std::string tail(const std::string &excerpt, bool whole, size_t max_lines = TAIL_LINES, size_t max_bytes = TAIL_BYTES) {
	std::vector<std::string> lines;
	size_t at = 0;
	if (!whole) {
		size_t first = excerpt.find('\n');
		at = first == std::string::npos ? excerpt.size() : first + 1;
	}
	while (at < excerpt.size()) {
		size_t end = excerpt.find('\n', at);
		if (end == std::string::npos) end = excerpt.size();
		std::string line = excerpt.substr(at, end - at);
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (keep_line(line)) lines.push_back(line);
		at = end + 1;
	}
	size_t first = lines.size() > max_lines ? lines.size() - max_lines : 0;
	std::vector<std::string> kept;
	size_t bytes = 0;
	for (size_t n = lines.size(); n > first; --n) {
		std::string line = scrub_line(lines[n - 1]);
		if (line.size() > 400) line = line.substr(0, 400) + "...";
		if (bytes + line.size() + 1 > max_bytes) break;
		bytes += line.size() + 1;
		kept.push_back(line);
	}
	std::string out;
	for (size_t n = kept.size(); n > 0; --n) { out += kept[n - 1]; out += '\n'; }
	return out;
}

// The record file: "key value" lines, a blank line, then the crash lines.
struct Record {
	std::string platform, module, exception, address, crashed, log; // log: local only, never sent
	uint64_t log_offset = 0;                                         // local only
	bool exited = false;                                             // the game exited normally after it
	double exited_after = 0;
	std::vector<std::string> lines;
};
inline Record parse_record(const std::string &text) {
	Record r;
	size_t at = 0;
	bool header = true;
	while (at < text.size()) {
		size_t end = text.find('\n', at);
		if (end == std::string::npos) end = text.size();
		std::string line = text.substr(at, end - at);
		if (!line.empty() && line.back() == '\r') line.pop_back();
		at = end + 1;
		if (header) {
			if (line.empty()) { header = false; continue; }
			size_t space = line.find(' ');
			std::string key = line.substr(0, space), value = space == std::string::npos ? "" : line.substr(space + 1);
			if (key == "platform") r.platform = value;
			else if (key == "module") r.module = value;
			else if (key == "exception") r.exception = value;
			else if (key == "address") r.address = value;
			else if (key == "crashed") r.crashed = value;
			else if (key == "log") r.log = value;
			else if (key == "log_offset") r.log_offset = strtoull(value.c_str(), nullptr, 10);
			else if (key == "exited") { r.exited = true; r.exited_after = strtod(value.c_str(), nullptr); }
		} else if (!line.compare(0, 7, "exited ")) {
			// appended by the module when the game exited normally afterwards
			r.exited = true; r.exited_after = strtod(line.c_str() + 7, nullptr);
		} else if (!line.empty() && r.lines.size() < 64) {
			r.lines.push_back(line);
		}
	}
	return r;
}

// What is sent: the first line is what the server logs.
inline std::string build_report(const Record &r, const std::string &log_tail) {
	std::string out = "BARSTEAK_CRASH 1 module=" + word(r.module) + " exception=" + word(r.exception) + " address=" + word(r.address) + "\n";
	out += "platform " + word(r.platform) + "\n";
	out += "crashed " + word(r.crashed) + "\n";
	if (r.exited) {
		char text[64];
		snprintf(text, sizeof text, "exited normally %.1f s after the exception\n", r.exited_after);
		out += text;
	}
	out += "--- crash record ---\n";
	for (const std::string &line : r.lines) { out += scrub_line(line).substr(0, 400); out += '\n'; }
	out += "--- client.log before the crash ---\n";
	size_t room = out.size() < REPORT_BYTES ? REPORT_BYTES - out.size() : 0;
	if (log_tail.size() <= room) out += log_tail;
	else {
		// whole lines from the end
		size_t from = log_tail.size() - room;
		size_t line = log_tail.find('\n', from);
		if (line != std::string::npos) out += log_tail.substr(line + 1);
	}
	return out;
}

// A small hex number without the C library (safe in a signal handler).
inline size_t hex(char *out, uint64_t value) {
	char digits[16]; size_t n = 0;
	do { digits[n++] = "0123456789abcdef"[value & 15]; value >>= 4; } while (value && n < 16);
	out[0] = '0'; out[1] = 'x';
	for (size_t i = 0; i < n; ++i) out[2 + i] = digits[n - 1 - i];
	return n + 2;
}
inline size_t dec(char *out, uint64_t value) {
	char digits[20]; size_t n = 0;
	do { digits[n++] = char('0' + value % 10); value /= 10; } while (value && n < 20);
	for (size_t i = 0; i < n; ++i) out[i] = digits[n - 1 - i];
	return n;
}

} // namespace barsteak_crash
