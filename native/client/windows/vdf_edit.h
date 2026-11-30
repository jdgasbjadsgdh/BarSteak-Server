// Token-level edit of Steam's localconfig.vdf: set or restore one app's
// LaunchOptions without reformatting anything else (portable C++17; tested on
// macOS against copies of real localconfig.vdf files, see test_vdf_edit.cpp).
#pragma once
#include <cctype>
#include <string>
#include <vector>

namespace vdf {
struct Token { size_t begin, end; char kind; }; // kind: 's' string (quotes included), '{', '}'
inline bool tokenize(const std::string &t, std::vector<Token> &out) {
	for (size_t i = 0; i < t.size();) {
		char c = t[i];
		if (c == '"') {
			size_t j = i + 1;
			while (j < t.size() && t[j] != '"') j += t[j] == '\\' ? 2 : 1;
			if (j >= t.size()) return false;
			out.push_back({i, j + 1, 's'}); i = j + 1;
		} else if (c == '{' || c == '}') { out.push_back({i, i + 1, c}); ++i; }
		else if (c == '/' && i + 1 < t.size() && t[i + 1] == '/') { while (i < t.size() && t[i] != '\n') ++i; }
		else if (isspace(static_cast<unsigned char>(c))) ++i;
		else return false; // unquoted tokens do not occur in localconfig.vdf
	}
	return true;
}
inline std::string unquote(const std::string &t, const Token &k) {
	std::string s;
	for (size_t i = k.begin + 1; i + 1 < k.end; ++i) { if (t[i] == '\\' && i + 2 < k.end) ++i; s += t[i]; }
	return s;
}
inline std::string quote(const std::string &s) {
	std::string q = "\"";
	for (char c : s) { if (c == '"' || c == '\\') q += '\\'; q += c; }
	return q + "\"";
}
inline bool iequal(const std::string &a, const char *b) {
	size_t n = 0;
	for (; b[n]; ++n) if (n >= a.size() || tolower(static_cast<unsigned char>(a[n])) != tolower(static_cast<unsigned char>(b[n]))) return false;
	return n == a.size();
}
// Index of the '{' that opens key `name` inside the block opened at `open`
// (-1 = top level), or -1; `close` receives the matching '}'.
inline long child_block(const std::string &t, const std::vector<Token> &k, long open, const char *name, long &close) {
	long i = open + 1, end = long(k.size());
	if (open >= 0) {
		// find the end of the parent block
		int depth = 0;
		for (long j = open; j < long(k.size()); ++j) {
			if (k[j].kind == '{') ++depth;
			else if (k[j].kind == '}' && --depth == 0) { end = j; break; }
		}
	}
	while (i < end) {
		if (k[i].kind != 's') return -1;
		if (i + 1 >= end) return -1;
		if (k[i + 1].kind == 's') { i += 2; continue; }       // key value
		if (k[i + 1].kind != '{') return -1;
		long j = i + 1; int depth = 0;
		for (; j < end; ++j) {
			if (k[j].kind == '{') ++depth;
			else if (k[j].kind == '}' && --depth == 0) break;
		}
		if (iequal(unquote(t, k[i]), name)) { close = j; return i + 1; }
		i = j + 1;
	}
	return -1;
}
inline std::string indent_before(const std::string &t, size_t pos) {
	size_t line = t.rfind('\n', pos == 0 ? 0 : pos - 1);
	line = line == std::string::npos ? 0 : line + 1;
	size_t e = line;
	while (e < t.size() && (t[e] == '\t' || t[e] == ' ')) ++e;
	return t.substr(line, e - line);
}
// Locate apps/<app>; with create, add an empty app block when it is missing.
inline bool find_app(std::string &t, const std::string &app, long &open, long &close, std::vector<Token> &k, bool create = false) {
	k.clear();
	if (!tokenize(t, k)) return false;
	long c = 0;
	long root = child_block(t, k, -1, "UserLocalConfigStore", c);
	long software = root >= 0 ? child_block(t, k, root, "Software", c) : -1;
	long valve = software >= 0 ? child_block(t, k, software, "Valve", c) : -1;
	long steam = valve >= 0 ? child_block(t, k, valve, "Steam", c) : -1;
	long apps_close = 0;
	long apps = steam >= 0 ? child_block(t, k, steam, "apps", apps_close) : -1;
	if (apps < 0) return false;
	open = child_block(t, k, apps, app.c_str(), close);
	if (open >= 0 || !create) return open >= 0;
	std::string inner = indent_before(t, k[apps_close].begin);
	size_t at = t.rfind('\n', k[apps_close].begin);
	t.insert(at == std::string::npos ? k[apps_close].begin : at + 1, inner + "\t" + quote(app) + "\n" + inner + "\t{\n" + inner + "\t}\n");
	k.clear(); tokenize(t, k);
	steam = child_block(t, k, child_block(t, k, child_block(t, k, child_block(t, k, -1, "UserLocalConfigStore", c), "Software", c), "Valve", c), "Steam", c);
	apps = steam >= 0 ? child_block(t, k, steam, "apps", apps_close) : -1;
	open = apps >= 0 ? child_block(t, k, apps, app.c_str(), close) : -1;
	return open >= 0;
}
// Value index of key inside block [open, close], or -1.
inline long find_value(const std::string &t, const std::vector<Token> &k, long open, long close, const char *key) {
	int depth = 0;
	for (long i = open; i < close; ++i) {
		if (k[i].kind == '{') { ++depth; continue; }
		if (k[i].kind == '}') { --depth; continue; }
		if (depth == 1 && k[i].kind == 's' && i + 1 < close && k[i + 1].kind == 's') {
			if (iequal(unquote(t, k[i]), key)) return i + 1;
			++i;
		}
	}
	return -1;
}
// Set apps/<app>/LaunchOptions = value. previous: the old value ("" if none).
inline bool set_launch_options(std::string &t, const std::string &app, const std::string &value, std::string &previous, bool &existed, bool create = false) {
	std::vector<Token> k; long open = 0, close = 0;
	if (!find_app(t, app, open, close, k, create)) return false;
	long v = find_value(t, k, open, close, "LaunchOptions");
	existed = v >= 0;
	if (v >= 0) {
		previous = unquote(t, k[v]);
		t.replace(k[v].begin, k[v].end - k[v].begin, quote(value));
		return true;
	}
	previous.clear();
	std::string inner = indent_before(t, k[close].begin);
	size_t at = t.rfind('\n', k[close].begin);
	t.insert(at == std::string::npos ? k[close].begin : at + 1, inner + "\t\"LaunchOptions\"\t\t" + quote(value) + "\n");
	return true;
}
// Undo set_launch_options, only while the value is still ours.
inline bool restore_launch_options(std::string &t, const std::string &app, const std::string &ours, const std::string &previous, bool existed) {
	std::vector<Token> k;
	if (!tokenize(t, k)) return false;
	long c = 0, apps_close = 0, close = 0;
	long apps = child_block(t, k, child_block(t, k, child_block(t, k, child_block(t, k, child_block(t, k, -1, "UserLocalConfigStore", c), "Software", c), "Valve", c), "Steam", c), "apps", apps_close);
	long open = apps >= 0 ? child_block(t, k, apps, app.c_str(), close) : -1;
	if (open < 0) return false;
	long v = find_value(t, k, open, close, "LaunchOptions");
	if (v < 0 || unquote(t, k[v]) != ours) return false;
	if (existed) { t.replace(k[v].begin, k[v].end - k[v].begin, quote(previous)); return true; }
	size_t line = t.rfind('\n', k[v - 1].begin);
	size_t end = t.find('\n', k[v].end);
	t.erase(line + 1, (end == std::string::npos ? t.size() : end + 1) - (line + 1));
	return true;
}
}
