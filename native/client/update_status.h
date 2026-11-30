// One line for the title screen about this client's version and updates,
// shared by the Mac (retail_menu.cpp) and Windows (barsteak_client.cpp)
// modules. It reads only local files the updater keeps
// (native/client/updater/bs_update.h, research/docs/CLIENT_UPDATES.md):
//
//   <root>/versions/<serial>/VERSION   this module's version (its own folder)
//   <root>/update/state                "current" newer than this module's
//                                      serial: installed, used next start
//   <root>/update/progress             a download or install under way
//
// so it works however the game was started (Steam launcher, SBPE plugin).
// A module outside versions/<serial>/ (a developer build) shows its VERSION
// file when it has one and no update line. Never blocks: file reads only,
// at most once a second.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace barsteak_update_status {

inline bool read_small(const std::string &path, std::string &out) {
	out.clear();
#ifdef _WIN32
	// Share delete too: the updater renames a new file over this one.
	int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
	if (n <= 0) return false;
	std::wstring w(size_t(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
	HANDLE h = CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE) return false;
	char buffer[4096]; DWORD got = 0;
	bool ok = ReadFile(h, buffer, sizeof buffer, &got, nullptr) != 0;
	CloseHandle(h);
	if (!ok) return false;
	out.assign(buffer, got);
#else
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return false;
	char buffer[4096];
	size_t got = fread(buffer, 1, sizeof buffer, f);
	fclose(f);
	out.assign(buffer, got);
#endif
	return true;
}

// The value of "key value" / "key=value" lines (update/state uses '=',
// update/progress a space).
inline std::string value(const std::string &text, const std::string &key) {
	size_t at = 0;
	while (at < text.size()) {
		size_t end = text.find('\n', at);
		if (end == std::string::npos) end = text.size();
		std::string line = text.substr(at, end - at);
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.size() > key.size() && line.compare(0, key.size(), key) == 0 && (line[key.size()] == ' ' || line[key.size()] == '='))
			return line.substr(key.size() + 1);
		at = end + 1;
	}
	return "";
}
inline uint64_t number(const std::string &s) {
	if (s.empty() || s.size() > 19) return 0;
	uint64_t v = 0;
	for (char c : s) { if (c < '0' || c > '9') return 0; v = v * 10 + uint64_t(c - '0'); }
	return v;
}
inline std::string trimmed(std::string s) {
	while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
	return s;
}
// Only plain printable ASCII reaches the game's font.
inline std::string printable(const std::string &s, size_t max = 40) {
	std::string out;
	for (char c : s) if (c >= 0x20 && c < 0x7f && out.size() < max) out += c;
	return out;
}

// The folder this module was loaded from (with a trailing separator).
inline std::string module_dir() {
#ifdef _WIN32
	HMODULE self = nullptr;
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>(&module_dir), &self)) return "";
	wchar_t w[MAX_PATH * 2];
	DWORD n = GetModuleFileNameW(self, w, DWORD(sizeof w / sizeof w[0]));
	if (!n || n >= sizeof w / sizeof w[0]) return "";
	int len = WideCharToMultiByte(CP_UTF8, 0, w, int(n), nullptr, 0, nullptr, nullptr);
	std::string path(size_t(len), '\0');
	WideCharToMultiByte(CP_UTF8, 0, w, int(n), &path[0], len, nullptr, nullptr);
	size_t cut = path.find_last_of("\\/");
#else
	Dl_info info{};
	if (!dladdr(reinterpret_cast<const void *>(&module_dir), &info) || !info.dli_fname) return "";
	std::string path = info.dli_fname;
	size_t cut = path.find_last_of('/');
#endif
	return cut == std::string::npos ? "" : path.substr(0, cut + 1);
}

class Status {
public:
	// The current line ("" until known or when there is nothing to show).
	// Rechecks the files at most once a second; *changed says whether the
	// line differs from the previous call.
	const std::string &line(bool *changed = nullptr) {
		if (changed) *changed = false;
		uint64_t now = uint64_t(time(nullptr));
		if (!started_) start();
		else if (now == checked_) return line_;
		checked_ = now;
		std::string next = compute(now);
		if (next != line_) { line_ = next; if (changed) *changed = true; }
		return line_;
	}

private:
	void start() {
		started_ = true;
		std::string dir = module_dir();
		if (dir.empty()) return;
		std::string text;
		if (read_small(dir + "VERSION", text)) version_ = printable(trimmed(text));
		// <root>/versions/<serial>/: the serial is this folder's name.
		std::string d = dir.substr(0, dir.size() - 1);
		size_t cut = d.find_last_of("\\/");
		if (cut == std::string::npos) return;
		uint64_t serial = number(d.substr(cut + 1));
		std::string parent = d.substr(0, cut);
		size_t cut2 = parent.find_last_of("\\/");
		if (!serial || cut2 == std::string::npos || parent.substr(cut2 + 1) != "versions") return;
		serial_ = serial;
		update_ = parent.substr(0, cut2 + 1) + "update" + dir.substr(dir.size() - 1);
	}
	std::string compute(uint64_t now) {
		std::string base = version_.empty() ? "" : "BarSteak " + version_;
		if (!serial_) return base;
		std::string progress;
		if (read_small(update_ + "progress", progress)) {
			uint64_t updated = number(value(progress, "updated")), serial = number(value(progress, "serial"));
			std::string phase = value(progress, "phase"), version = printable(value(progress, "version"));
			// A download renews the file each second while bytes arrive; the
			// updater gives up on a 30 s stall, so older means it is gone.
			bool fresh = updated && updated + 45 >= now && updated <= now + 60;
			if (fresh && serial > serial_ && !version.empty()) {
				if (phase == "installing") return base + " - Installing update " + version + " ...";
				uint64_t done = number(value(progress, "done")), total = number(value(progress, "total"));
				std::string pct = total ? ": " + std::to_string(done >= total ? 100 : done * 100 / total) + "%" : "";
				return base + " - Downloading update " + version + pct;
			}
		}
		std::string state;
		if (read_small(update_ + "state", state)) {
			uint64_t current = number(value(state, "current"));
			if (current > serial_) {
				std::string text, version;
				std::string sep = update_.substr(update_.size() - 1);
				std::string dir = update_.substr(0, update_.size() - 7) + "versions" + sep + std::to_string(current) + sep;
				if (read_small(dir + "VERSION", text)) version = printable(trimmed(text));
				return base + " - Update " + (version.empty() ? std::string("") : version + " ") + "ready: restart StarBreak to install";
			}
		}
		return base;
	}

	bool started_ = false;
	uint64_t checked_ = 0, serial_ = 0;
	std::string version_, update_, line_;
};

} // namespace barsteak_update_status
