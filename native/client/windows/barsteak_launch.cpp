// BarSteakLaunch.exe: starts the installed Windows StarBreak client with the
// BarSteak compatibility module (barsteak_client.dll, beside this program).
// Steam: Properties > Launch Options:  "<path>\BarSteakLaunch.exe" %command%
// Without arguments it starts the game named in barsteak.ini (game=...) or the
// default Steam location. Nothing in the game folder is written: the module is
// loaded into the new process before its first instruction, then the game runs.
// If anything fails, the game still starts, unmodified.
//
// Setup modes (used by INSTALL.cmd / UNINSTALL.cmd; Steam must be closed):
//   --steam-setup  sets StarBreak's Launch Options to this program for every
//                  local Steam account that has played StarBreak (backups kept)
//   --steam-undo   restores what --steam-setup replaced, where it is unchanged
// Exit codes: 0 done, 2 nothing to change, 3 Steam is running, 4 error.
// A summary is written to %LOCALAPPDATA%\BarSteak\steam-setup.txt.
//
// Automatic updates (research/docs/CLIENT_UPDATES.md). The same program has
// two roles:
//   bootstrap  %LOCALAPPDATA%\BarSteak\BarSteakLaunch.exe, which Steam starts:
//              checks our server for a signed update (seconds at most; none
//              offline), installs small ones now and downloads large ones
//              while the game runs, then starts versions\<serial>\BarSteakLaunch.exe
//              with BARSTEAK_ROOT set and waits for it. A version on trial
//              that fails to start the game or load the module is rolled back
//              (and, if the game never started, the previous version is
//              started at once). It replaces itself only after the new copy's
//              --self-test passes.
//   launcher   versions\<serial>\BarSteakLaunch.exe (BARSTEAK_ROOT set): starts
//              the game with that version's barsteak_client.dll and server\,
//              reading settings from the BarSteak folder; reports progress to
//              BARSTEAK_HEALTH_FILE.
// A folder without update\state (a package before automatic updates, or a
// developer build) runs as before: launcher with everything beside it.
//   --self-test <file>   writes the updater's self-test line (bootstrap check)
//   --update-only        checks for and installs an update, nothing else (SBPE plugin)
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "vdf_edit.h"
#include "../updater/bs_update.h"
#include "stock_snapshot.h"

namespace {
std::wstring self_path() {
	wchar_t path[MAX_PATH]{};
	GetModuleFileNameW(nullptr, path, MAX_PATH);
	return path;
}
std::wstring self_dir() {
	std::wstring s = self_path();
	return s.substr(0, s.find_last_of(L"\\/") + 1);
}
// The BarSteak folder (settings, saves, logs) and this version's folder
// (module, server), each with a trailing backslash. Both are self_dir()
// unless the bootstrap started this copy from versions\<serial>\.
std::wstring g_root, g_app;
std::wstring g_health; // BARSTEAK_HEALTH_FILE: progress lines for the bootstrap
void health(const std::wstring &line) {
	if (g_health.empty()) return;
	FILE *f = _wfopen(g_health.c_str(), L"abN");
	if (!f) return;
	std::string text; // ASCII lines (numbers and keywords)
	for (wchar_t c : line) text += c < 128 ? char(c) : '?';
	text += '\n';
	fwrite(text.data(), 1, text.size(), f);
	fclose(f);
}
FILE *log_file = nullptr;
// Logs and saves: the install folder of an auto-updated install (set in
// wWinMain), else %LOCALAPPDATA%\BarSteak as before.
std::wstring g_data;
void logf(const wchar_t *format, ...) {
	if (!log_file) {
		wchar_t base[MAX_PATH]{};
		std::wstring dir = g_data;
		if (dir.empty()) {
			if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return;
			dir = std::wstring(base) + L"\\BarSteak";
		}
		CreateDirectoryW(dir.c_str(), nullptr);
		log_file = _wfopen((dir + L"\\launcher.log").c_str(), L"aN"); // N: not inherited by the server
		if (!log_file) return;
	}
	SYSTEMTIME t; GetLocalTime(&t);
	fwprintf(log_file, L"%04d-%02d-%02d %02d:%02d:%02d [BarSteakLaunch] ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	va_list args; va_start(args, format); vfwprintf(log_file, format, args); va_end(args);
	fputwc(L'\n', log_file); fflush(log_file);
}
std::wstring ini_value(const std::wstring &key) {
	wchar_t value[1024]{};
	GetPrivateProfileStringW(L"barsteak", key.c_str(), L"", value, 1024, (g_root + L"barsteak.ini").c_str());
	return value;
}
// The command line after this program's own path (what Steam's %command% became).
std::wstring rest_of_command_line() {
	const wchar_t *line = GetCommandLineW();
	if (*line == L'"') { ++line; while (*line && *line != L'"') ++line; if (*line) ++line; }
	else while (*line && *line != L' ' && *line != L'\t') ++line;
	while (*line == L' ' || *line == L'\t') ++line;
	return line;
}
std::wstring first_token(const std::wstring &line) {
	if (line.empty()) return L"";
	if (line[0] == L'"') { auto end = line.find(L'"', 1); return line.substr(1, end == std::wstring::npos ? std::wstring::npos : end - 1); }
	auto end = line.find_first_of(L" \t");
	return line.substr(0, end);
}
bool ends_with_icase(const std::wstring &s, const wchar_t *suffix) {
	size_t n = wcslen(suffix);
	return s.size() >= n && _wcsicmp(s.c_str() + s.size() - n, suffix) == 0;
}
// LoadLibraryW in the suspended game, then barsteak_init() there. *init gets
// barsteak_init's result (1 ready, 2 already loaded, -1 unsupported game)
// when it ran; false with *init untouched means the module itself failed.
bool inject(HANDLE process, const std::wstring &dll, long *init_result) {
	size_t bytes = (dll.size() + 1) * sizeof(wchar_t);
	void *remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!remote || !WriteProcessMemory(process, remote, dll.c_str(), bytes, nullptr)) { logf(L"Could not write the module path (%lu)", GetLastError()); return false; }
	auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
	HANDLE thread = CreateRemoteThread(process, nullptr, 0, load, remote, 0, nullptr);
	if (!thread) { logf(L"Could not start the loader thread (%lu)", GetLastError()); return false; }
	WaitForSingleObject(thread, 60000);
	DWORD module = 0; GetExitCodeThread(thread, &module); CloseHandle(thread);
	VirtualFreeEx(process, remote, 0, MEM_RELEASE);
	if (!module) { logf(L"The game could not load %ls", dll.c_str()); return false; }
	// barsteak_init's offset from this process's copy of the same file.
	HMODULE local = LoadLibraryExW(dll.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
	if (!local) { logf(L"Could not read %ls (%lu)", dll.c_str(), GetLastError()); return false; }
	FARPROC init = GetProcAddress(local, "barsteak_start");
	uintptr_t offset = init ? uintptr_t(init) - uintptr_t(local) : 0;
	FreeLibrary(local);
	if (!offset) { logf(L"barsteak_start missing from %ls", dll.c_str()); return false; }
	thread = CreateRemoteThread(process, nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(uintptr_t(module) + offset), nullptr, 0, nullptr);
	if (!thread) { logf(L"Could not start barsteak_start (%lu)", GetLastError()); return false; }
	WaitForSingleObject(thread, 60000);
	DWORD result = 0; GetExitCodeThread(thread, &result); CloseHandle(thread);
	logf(L"barsteak_init returned %ld (1 = ready; see client.log)", long(result));
	if (init_result) *init_result = long(int(result));
	return int(result) == 1;
}

// ---- Steam Launch Options setup -------------------------------------------
std::string utf8(const std::wstring &w) {
	if (w.empty()) return {};
	int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
	std::string s(n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), &s[0], n, nullptr, nullptr);
	return s;
}
std::wstring wide(const std::string &s) {
	if (s.empty()) return {};
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
	std::wstring w(n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), &w[0], n);
	return w;
}
bool read_file(const std::wstring &path, std::string &out) {
	FILE *f = _wfopen(path.c_str(), L"rb");
	if (!f) return false;
	char buffer[65536]; size_t n;
	out.clear();
	while ((n = fread(buffer, 1, sizeof buffer, f)) > 0) out.append(buffer, n);
	fclose(f);
	return true;
}
bool write_file(const std::wstring &path, const std::string &data) {
	std::wstring temporary = path + L".barsteak-new";
	FILE *f = _wfopen(temporary.c_str(), L"wb");
	if (!f) return false;
	bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
	ok = fclose(f) == 0 && ok;
	return ok && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
bool process_running(const wchar_t *name) {
	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) return false;
	PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
	bool found = false;
	for (BOOL ok = Process32FirstW(snapshot, &entry); ok && !found; ok = Process32NextW(snapshot, &entry)) found = _wcsicmp(entry.szExeFile, name) == 0;
	CloseHandle(snapshot);
	return found;
}
std::wstring steam_path() {
	wchar_t value[MAX_PATH]{}; DWORD size = sizeof(value);
	if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, value, &size) != ERROR_SUCCESS) return L"";
	std::wstring path(value);
	for (auto &c : path) if (c == L'/') c = L'\\';
	return path;
}
std::wstring app_data_dir() {
	wchar_t base[MAX_PATH]{};
	GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
	std::wstring dir = g_data.empty() ? std::wstring(base) + L"\\BarSteak" : g_data;
	CreateDirectoryW(dir.c_str(), nullptr);
	return dir;
}
std::vector<std::wstring> account_configs(const std::wstring &steam) {
	std::vector<std::wstring> out;
	WIN32_FIND_DATAW found{};
	HANDLE h = FindFirstFileW((steam + L"\\userdata\\*").c_str(), &found);
	if (h == INVALID_HANDLE_VALUE) return out;
	do {
		if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || found.cFileName[0] == L'.') continue;
		std::wstring config = steam + L"\\userdata\\" + found.cFileName + L"\\config\\localconfig.vdf";
		if (GetFileAttributesW(config.c_str()) != INVALID_FILE_ATTRIBUTES) out.push_back(config);
	} while (FindNextFileW(h, &found));
	FindClose(h);
	return out;
}
int steam_setup(bool undo) {
	std::wstring dir = app_data_dir();
	std::string summary;
	auto finish = [&](int code) {
		write_file(dir + L"\\steam-setup.txt", summary);
		logf(L"Steam %ls: %ls", undo ? L"undo" : L"setup", wide(summary).c_str());
		return code;
	};
	if (process_running(L"steam.exe")) { summary = "Steam is running. Quit Steam (Steam > Exit) and run this again.\r\n"; return finish(3); }
	std::wstring steam = steam_path();
	if (steam.empty()) { summary = "Steam was not found (no HKCU\\Software\\Valve\\Steam\\SteamPath).\r\n"; return finish(4); }
	const std::string app = "420790";
	const std::string ours = "\"" + utf8(self_dir()) + "BarSteakLaunch.exe\" %command%";
	const std::wstring undo_file = dir + L"\\steam-launch-undo.txt";
	std::string undo_text, new_undo;
	read_file(undo_file, undo_text);
	int changed = 0, already = 0;
	SYSTEMTIME t; GetLocalTime(&t);
	wchar_t stamp[32]; swprintf(stamp, 32, L"%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	for (const auto &config : account_configs(steam)) {
		std::string text;
		if (!read_file(config, text)) continue;
		std::string account = utf8(config.substr(steam.size() + 10, config.find(L'\\', steam.size() + 10) - steam.size() - 10));
		std::string edited = text;
		if (!undo) {
			std::string previous; bool existed = false;
			if (!vdf::set_launch_options(edited, app, ours, previous, existed)) { summary += "Account " + account + ": StarBreak not played there; unchanged.\r\n"; continue; }
			if (edited == text) { summary += "Account " + account + ": already set.\r\n"; ++already; continue; }
			if (!CopyFileW(config.c_str(), (config + L".barsteak-" + stamp).c_str(), FALSE) || !write_file(config, edited)) { summary += "Account " + account + ": could not write.\r\n"; continue; }
			// account <TAB> existed <TAB> previous (quoted VDF string)
			new_undo += account + "\t" + (existed ? "1" : "0") + "\t" + vdf::quote(previous) + "\n";
			summary += "Account " + account + ": Launch Options set" + (existed && !previous.empty() ? " (was: " + previous + ")" : "") + ".\r\n";
			++changed;
		} else {
			std::istringstream lines(undo_text);
			std::string line;
			while (std::getline(lines, line)) {
				auto a = line.find('\t'), b = line.find('\t', a + 1);
				if (a == std::string::npos || b == std::string::npos || line.substr(0, a) != account) continue;
				std::vector<vdf::Token> k; std::string quoted = line.substr(b + 1);
				vdf::tokenize(quoted, k);
				std::string previous = k.empty() ? "" : vdf::unquote(quoted, k[0]);
				if (!vdf::restore_launch_options(edited, app, ours, previous, line[a + 1] == '1')) { summary += "Account " + account + ": Launch Options changed since setup; left as is.\r\n"; continue; }
				if (!CopyFileW(config.c_str(), (config + L".barsteak-" + stamp).c_str(), FALSE) || !write_file(config, edited)) { summary += "Account " + account + ": could not write.\r\n"; continue; }
				summary += "Account " + account + ": Launch Options restored.\r\n";
				++changed;
			}
		}
	}
	if (!undo && changed) {
		// keep the oldest record per account: it holds the user's own value
		std::string merged = undo_text;
		std::istringstream lines(new_undo); std::string line;
		while (std::getline(lines, line)) {
			std::string account = line.substr(0, line.find('\t'));
			if (undo_text.find(account + "\t") != 0 && undo_text.find("\n" + account + "\t") == std::string::npos) merged += line + "\n";
		}
		write_file(undo_file, merged);
	}
	if (undo && changed) DeleteFileW(undo_file.c_str());
	if (summary.empty()) summary = "No Steam accounts with StarBreak were found.\r\n";
	return finish(changed || already ? 0 : 2);
}

// ---- Singleplayer: the local BarSteak server (server\BarSteakServer.exe) ---
// As the Mac launcher: one owned server per game, on a free loopback port,
// tied to the game's process ID (it exits with the game) and restarted up to
// five times if it stops while the game is open. Log: server.log.
struct LocalServer { std::wstring exe; unsigned short port = 0; DWORD game_pid = 0; HANDLE process = nullptr; int restarts = 0; };
unsigned short free_port() {
	WSADATA data;
	if (WSAStartup(MAKEWORD(2, 2), &data)) return 0;
	unsigned short port = 0;
	SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (s != INVALID_SOCKET) {
		sockaddr_in address{}; address.sin_family = AF_INET; address.sin_addr.s_addr = htonl(INADDR_LOOPBACK); address.sin_port = 0;
		int length = sizeof(address);
		if (!bind(s, reinterpret_cast<sockaddr *>(&address), sizeof(address)) && !getsockname(s, reinterpret_cast<sockaddr *>(&address), &length))
			port = ntohs(address.sin_port);
		closesocket(s);
	}
	WSACleanup();
	return port;
}
bool start_server(LocalServer &server) {
	std::wstring data = app_data_dir();
	CreateDirectoryW((data + L"\\saves").c_str(), nullptr);
	SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
	HANDLE log = CreateFileW((data + L"\\server.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		&inherit, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	std::wstring command = L"\"" + server.exe + L"\" --headless --no-persistence -- --port=" + std::to_wstring(server.port) +
		L" --max-clients=1 \"--profile=" + data + L"\\saves\\server-profile.json\" --parent-pid=" + std::to_wstring(server.game_pid) + L" --map=eschaton";
	STARTUPINFOW startup{}; startup.cb = sizeof(startup);
	if (log != INVALID_HANDLE_VALUE) { startup.dwFlags = STARTF_USESTDHANDLES; startup.hStdOutput = log; startup.hStdError = log; startup.hStdInput = nullptr; }
	PROCESS_INFORMATION info{};
	std::wstring directory = server.exe.substr(0, server.exe.find_last_of(L"\\/"));
	BOOL ok = CreateProcessW(server.exe.c_str(), &command[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
		nullptr, directory.c_str(), &startup, &info);
	if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
	if (!ok) { logf(L"Could not start the local server (%lu)", GetLastError()); return false; }
	CloseHandle(info.hThread);
	server.process = info.hProcess;
	logf(L"Local server started on port %u (pid %lu)", unsigned(server.port), info.dwProcessId);
	return true;
}

// ---- Original textures (stock_snapshot.h) ----------------------------------
// Before the game starts: complete BarSteak's copy of the original textures
// from the game's own data\texture folder (the module draws BarSteak sessions,
// SINGLEPLAYER and MULTIPLAYER, from it; official PLAY keeps the game's files). When a texture pack has already
// changed some of them, say so once and offer Steam's own repair. Returns
// false when the player chose the repair (the game does not start this time).
bool prepare_stock_textures(const std::wstring &game_dir) {
	// Off unless barsteak.ini says stock_textures=1 (paused 2026-11-10; see
	// barsteak_client.cpp prepare_stock_textures).
	if (ini_value(L"stock_textures") != L"1") { logf(L"Original textures: off (stock_textures=1 turns them on)"); return true; }
	std::wstring snapshot = g_root + L"stock-textures";
	stock_snapshot::Result result = stock_snapshot::ensure(game_dir + L"\\data\\texture", snapshot);
	logf(L"Original textures: copy %ls (%d copied, %u changed, %u missing)", result.complete ? L"complete" : L"incomplete", result.copied,
		unsigned(result.changed.size()), unsigned(result.missing.size()));
	for (size_t i = 0; i < result.changed.size() && i < 5; ++i) logf(L"  changed in the game folder: %hs", result.changed[i].c_str());
	if (result.complete) return true;
	std::wstring notice = snapshot + L"\\notice-shown.txt";
	if (GetFileAttributesW(notice.c_str()) != INVALID_FILE_ATTRIBUTES) return true; // asked once already
	if (FILE *f = _wfopen(notice.c_str(), L"w")) { fputs("BarSteak offered Steam's verify once; delete this file to be asked again.\n", f); fclose(f); }
	const wchar_t *text =
		L"SINGLEPLAYER and MULTIPLAYER draw StarBreak's original textures, but some texture files in your StarBreak folder "
		L"have been changed (for example by a texture pack), so BarSteak can't make its copy of the originals yet.\n\n"
		L"To fix it, let Steam restore the original files: Steam > right-click StarBreak > Properties > Installed Files > "
		L"Verify integrity of game files. Click Yes to start that now.\n\n"
		L"Next time you start StarBreak, BarSteak saves a copy of the originals. Then you can install your texture pack "
		L"again: official PLAY uses your pack, SINGLEPLAYER and MULTIPLAYER use the originals.\n\n"
		L"To use your texture pack in SINGLEPLAYER and MULTIPLAYER too, add stock_textures=0 to barsteak.ini.";
	if (MessageBoxW(nullptr, text, L"BarSteak", MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND) != IDYES) {
		logf(L"Original textures: the player kept the current files");
		return true;
	}
	logf(L"Original textures: opening Steam's verify for StarBreak (420790); the game does not start this time");
	ShellExecuteW(nullptr, L"open", L"steam://validate/420790", nullptr, nullptr, SW_SHOWNORMAL);
	return false;
}

// ---- The launcher role: start the game with this version's module --------
int run_game(std::wstring command) {
	// Installs from before the server's reserved address (2026-11-10) still
	// name the old one in barsteak.ini; an automatic update moves them over
	// (the DLL, also under SBPE, reads the same file). Any other value stays.
	if (ini_value(L"multiplayer") == L"150.136.45.125:2048") {
		WritePrivateProfileStringW(L"barsteak", L"multiplayer", L"193.122.239.245:2048", (g_root + L"barsteak.ini").c_str());
		logf(L"MULTIPLAYER address updated to 193.122.239.245:2048 in barsteak.ini");
	}
	std::wstring game = first_token(command);
	if (game.empty() || !ends_with_icase(game, L"mvmmoclient.exe")) {
		// Started without Steam's %command%: use the configured or default game.
		std::wstring configured = ini_value(L"game");
		logf(L"No game on the command line; barsteak.ini game=%ls", configured.c_str());
		game = !configured.empty() ? configured : L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\StarBreak\\mvmmoclient.exe";
		command = L"\"" + game + L"\"";
	}
	std::wstring dir = game.substr(0, game.find_last_of(L"\\/"));
	if (!prepare_stock_textures(dir)) {
		// Not a failed start: the player chose Steam's verify first. The
		// bootstrap leaves a version on trial alone for this launch.
		health(L"skipped stock-textures");
		return 0;
	}
	// Singleplayer: start the bundled local server, unless barsteak.ini says
	// singleplayer=0. The game learns the port before it starts.
	LocalServer server;
	server.exe = g_app + L"server\\BarSteakServer.exe";
	bool want_server = GetFileAttributesW(server.exe.c_str()) != INVALID_FILE_ATTRIBUTES && ini_value(L"singleplayer") != L"0";
	if (want_server) {
		std::wstring configured = ini_value(L"local_port");
		server.port = configured.empty() || configured == L"0" ? free_port() : static_cast<unsigned short>(_wtoi(configured.c_str()));
		if (!server.port) want_server = false;
	}
	if (want_server) {
		SetEnvironmentVariableW(L"BARSTEAK_SINGLEPLAYER", L"1");
		SetEnvironmentVariableW(L"BARSTEAK_LOCAL_PORT", std::to_wstring(server.port).c_str());
	}
	logf(L"Starting %ls", command.c_str());
	std::wstring mutable_command = command;
	STARTUPINFOW startup{}; startup.cb = sizeof(startup);
	PROCESS_INFORMATION info{};
	if (!CreateProcessW(game.c_str(), &mutable_command[0], nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, dir.c_str(), &startup, &info)) {
		DWORD error = GetLastError();
		logf(L"Could not start the game (%lu)", error);
		std::wstring message = L"BarSteak could not start StarBreak:\n" + game + L"\n\nSet game= in barsteak.ini in " + g_root;
		MessageBoxW(nullptr, message.c_str(), L"BarSteak", MB_ICONERROR);
		return 1;
	}
	health(L"started " + std::to_wstring(info.dwProcessId));
	DWORD game_started = GetTickCount();
	long init = 0;
	bool injected = inject(info.hProcess, g_app + L"barsteak_client.dll", &init);
	if (!injected) logf(L"Continuing without BarSteak: the game runs as shipped.");
	// For the bootstrap: the module ran (its result), or it failed to load.
	health(injected || init != 0 ? L"module " + std::to_wstring(init) : L"module error");
	if (want_server) { server.game_pid = info.dwProcessId; start_server(server); }
	ResumeThread(info.hThread);
	CloseHandle(info.hThread);
	// Stay until the game exits, so Steam shows it as running; keep the
	// local server up meanwhile.
	for (;;) {
		HANDLE handles[2] = {info.hProcess, server.process};
		DWORD signalled = WaitForMultipleObjects(server.process ? 2 : 1, handles, FALSE, INFINITE);
		if (signalled != WAIT_OBJECT_0 + 1) break;               // the game exited (or the wait failed)
		DWORD code = 0; GetExitCodeProcess(server.process, &code);
		CloseHandle(server.process); server.process = nullptr;
		if (++server.restarts > 5) { logf(L"Local server stopped repeatedly (%lu); not restarting again", code); continue; }
		logf(L"Local server stopped (%lu); restart %d on port %u", code, server.restarts, unsigned(server.port));
		Sleep(500);
		start_server(server);
	}
	if (server.process) {
		// It exits by itself once the game is gone (--parent-pid); make sure.
		if (WaitForSingleObject(server.process, 5000) == WAIT_TIMEOUT) TerminateProcess(server.process, 0);
		CloseHandle(server.process);
	}
	DWORD code = 0; GetExitCodeProcess(info.hProcess, &code);
	CloseHandle(info.hProcess);
	logf(L"Game exited (%lu)", code);
	health(L"exit " + std::to_wstring(code) + L" " + std::to_wstring((GetTickCount() - game_started) / 1000));
	return int(code);
}

// ---- Updates (bootstrap role) -----------------------------------------------
bool updates_enabled() {
	wchar_t value[8]{};
	if (GetEnvironmentVariableW(L"BARSTEAK_NO_UPDATE", value, 8)) return false;
	return ini_value(L"update") != L"0";
}
// A new BarSteakLaunch.exe must run and pass its own self-test, trusting the
// same key, before it replaces this one.
bool self_test_program(const std::string &staged) {
	std::wstring out = g_root + L"update\\self-test-" + std::to_wstring(GetCurrentProcessId()) + L".txt";
	DeleteFileW(out.c_str());
	std::wstring exe = wide(staged);
	std::wstring line = L"\"" + exe + L"\" --self-test \"" + out + L"\"";
	STARTUPINFOW startup{}; startup.cb = sizeof(startup);
	PROCESS_INFORMATION info{};
	if (!CreateProcessW(exe.c_str(), &line[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info)) return false;
	CloseHandle(info.hThread);
	bool finished = WaitForSingleObject(info.hProcess, 20000) == WAIT_OBJECT_0;
	if (!finished) TerminateProcess(info.hProcess, 1);
	DWORD code = 1; GetExitCodeProcess(info.hProcess, &code);
	CloseHandle(info.hProcess);
	std::string text;
	bool ok = finished && code == 0 && read_file(out, text);
	DeleteFileW(out.c_str());
	while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
	return ok && text == bsu::self_test_line();
}
bsu::Options update_options(const std::atomic<bool> *cancel) {
	bsu::Options o;
	o.root = utf8(g_root.substr(0, g_root.size() - 1));
	o.platform = "windows";
	std::wstring url = ini_value(L"update_url");
	if (!url.empty()) { o.urls.push_back(utf8(url)); o.urls_only = ini_value(L"update_url_only") == L"1"; }
	o.self_path = utf8(self_path());
	o.self_test = self_test_program;
	o.log = [](const std::string &line) { logf(L"[update] %ls", wide(line).c_str()); };
	o.cancel = cancel;
	return o;
}
struct Background { bsu::Options options; };
DWORD WINAPI background_fetch(LPVOID data) {
	Background *b = static_cast<Background *>(data);
	bsu::Updater updater(b->options);
	bsu::Outcome outcome = updater.fetch_background();
	logf(L"[update] background download: %hs", bsu::outcome_name(outcome));
	return 0;
}
struct Health { bool started = false, module_error = false, exited = false, skipped = false; long module = 0; bool has_module = false; unsigned long exit_code = 0, seconds = 0; };
Health read_health(const std::wstring &path) {
	Health h;
	std::string text;
	if (!read_file(path, text)) return h;
	std::istringstream lines(text);
	std::string line;
	while (std::getline(lines, line)) {
		if (line.compare(0, 8, "started ") == 0) h.started = true;
		else if (line.compare(0, 8, "skipped ") == 0) h.skipped = true;
		else if (line == "module error") h.module_error = true;
		else if (line.compare(0, 7, "module ") == 0) { h.has_module = true; h.module = strtol(line.c_str() + 7, nullptr, 10); }
		else if (line.compare(0, 5, "exit ") == 0) { h.exited = true; sscanf(line.c_str() + 5, "%lu %lu", &h.exit_code, &h.seconds); }
	}
	return h;
}
int bootstrap(const std::wstring &command) {
	DeleteFileW((g_root + L"BarSteakLaunch.old.exe").c_str()); // left by a self-update; in use until then
	// Shared with the download thread; never freed (it may still be stopping
	// when this returns and the process exits).
	std::atomic<bool> *cancel = new std::atomic<bool>(false);
	bsu::Options options = update_options(cancel);
	bsu::Updater updater(options);
	bool background = false;
	if (updates_enabled()) {
		bsu::Outcome outcome = updater.run(true, &background);
		logf(L"[update] %hs", bsu::outcome_name(outcome));
	}
	if (!background) updater.cleanup();
	HANDLE fetcher = nullptr;
	if (background) fetcher = CreateThread(nullptr, 0, background_fetch, new Background{options}, 0, nullptr);
	int code = 0;
	for (int attempt = 0; attempt < 2; ++attempt) {
		std::string dir = updater.current_dir();
		std::wstring exe = wide(dir) + L"\\BarSteakLaunch.exe";
		if (dir.empty() || GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
			logf(L"No runnable version in %ls; starting with the files beside the bootstrap.", g_root.c_str());
			g_app = dir.empty() ? g_root : wide(dir) + L"\\";
			code = run_game(command);
			break;
		}
		uint64_t trial = 0;
		bool on_trial = updater.on_trial(&trial);
		std::wstring health_file = g_root + L"update\\health-" + std::to_wstring(GetCurrentProcessId()) + L".txt";
		DeleteFileW(health_file.c_str());
		SetEnvironmentVariableW(L"BARSTEAK_ROOT", g_root.substr(0, g_root.size() - 1).c_str());
		SetEnvironmentVariableW(L"BARSTEAK_HEALTH_FILE", health_file.c_str());
		std::wstring line = L"\"" + exe + L"\"" + (command.empty() ? L"" : L" " + command);
		STARTUPINFOW startup{}; startup.cb = sizeof(startup);
		PROCESS_INFORMATION info{};
		logf(L"Starting version %ls%ls", wide(dir).c_str(), on_trial ? L" (new: on trial)" : L"");
		if (!CreateProcessW(exe.c_str(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, wide(dir).c_str(), &startup, &info)) {
			DWORD error = GetLastError();
			logf(L"Could not start %ls (%lu)", exe.c_str(), error);
			if (on_trial && updater.fail(trial, "its launcher could not be started")) continue;
			g_app = wide(dir) + L"\\";
			code = run_game(command);
			break;
		}
		CloseHandle(info.hThread);
		// Stay until the game exits (Steam shows it running meanwhile). A
		// version on trial is kept once the module has run for 15 s.
		DWORD started = GetTickCount();
		bool decided = !on_trial;
		while (WaitForSingleObject(info.hProcess, 500) == WAIT_TIMEOUT) {
			if (decided) continue;
			Health h = read_health(health_file);
			if (h.has_module && h.module != -1 && GetTickCount() - started >= 15000) { updater.confirm(trial); decided = true; }
			else if (h.module_error) { updater.fail(trial, "the game could not load its module"); decided = true; }
		}
		DWORD exit_code = 0; GetExitCodeProcess(info.hProcess, &exit_code);
		CloseHandle(info.hProcess);
		code = int(exit_code);
		Health h = read_health(health_file);
		DeleteFileW(health_file.c_str());
		if (decided) break;
		if (h.skipped && !h.started) {
			// The version's launcher chose not to start the game this time
			// (e.g. the player chose Steam's verify): no verdict on it.
			logf(L"[update] the game was not started this time (%ls); the new version stays on trial.", L"launcher's choice");
		} else if (!h.started) {
			// The version's launcher never started the game: back to the
			// previous version and start that one now.
			if (updater.fail(trial, "its launcher exited (" + std::to_string(exit_code) + ") before starting the game")) { logf(L"Starting the previous version instead."); continue; }
		} else if (h.module_error) {
			updater.fail(trial, "the game could not load its module");
		} else if (h.has_module && h.module != -1 && h.exited && h.seconds < 15 && h.exit_code >= 0xC0000000UL) {
			updater.fail(trial, "the game crashed after " + std::to_string(h.seconds) + " s");
		} else if (h.has_module && h.module != -1 && h.exited && h.seconds >= 15) {
			updater.confirm(trial);
		} else {
			logf(L"[update] version stays on trial (no conclusive start).");
		}
		break;
	}
	if (fetcher) {
		// The game is closed: stop downloading (the next start resumes it).
		cancel->store(true);
		WaitForSingleObject(fetcher, 10000);
		CloseHandle(fetcher);
	}
	return code;
}
bool has_update_state(const std::wstring &root) {
	return GetFileAttributesW((root + L"update\\state").c_str()) != INVALID_FILE_ATTRIBUTES;
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
	std::wstring command = rest_of_command_line();
	while (!command.empty() && iswspace(command.back())) command.pop_back();
	// A setup mode is the only argument; accept it quoted or in any case.
	std::wstring mode = first_token(command);
	if (_wcsicmp(mode.c_str(), L"--self-test") == 0) {
		std::wstring rest = command.substr(command.find(mode) + mode.size() + (command[0] == L'"' ? 1 : 0));
		while (!rest.empty() && iswspace(rest.front())) rest.erase(0, 1);
		std::wstring out = first_token(rest);
		if (out.empty() || !bsu::self_test_ok()) return 1;
		return write_file(out, bsu::self_test_line() + "\n") ? 0 : 1;
	}
	bool update_only = _wcsicmp(mode.c_str(), L"--update-only") == 0;
	wchar_t env_root[MAX_PATH]{};
	DWORD n = GetEnvironmentVariableW(L"BARSTEAK_ROOT", env_root, MAX_PATH);
	if (n && n < MAX_PATH && !update_only) {
		// Launcher role, started by the bootstrap from versions\<serial>\.
		g_root = std::wstring(env_root) + L"\\";
		g_app = self_dir();
		g_data = env_root;
		wchar_t health_file[MAX_PATH]{};
		DWORD m = GetEnvironmentVariableW(L"BARSTEAK_HEALTH_FILE", health_file, MAX_PATH);
		if (m && m < MAX_PATH) g_health = health_file;
		// Not for the game and its server.
		SetEnvironmentVariableW(L"BARSTEAK_HEALTH_FILE", nullptr);
		logf(L"Command line: %ls", GetCommandLineW());
		return run_game(command);
	}
	SetEnvironmentVariableW(L"BARSTEAK_ROOT", nullptr);
	g_root = g_app = self_dir();
	if (has_update_state(g_root)) g_data = g_root.substr(0, g_root.size() - 1);
	logf(L"Command line: %ls", GetCommandLineW());
	if (_wcsicmp(mode.c_str(), L"--steam-setup") == 0) return steam_setup(false);
	if (_wcsicmp(mode.c_str(), L"--steam-undo") == 0) return steam_setup(true);
	if (update_only) {
		if (!has_update_state(g_root) || !updates_enabled()) return 2;
		bsu::Updater updater(update_options(nullptr));
		bsu::Outcome outcome = updater.run(false, nullptr);
		logf(L"[update] update-only: %hs", bsu::outcome_name(outcome));
		updater.cleanup();
		return outcome == bsu::Outcome::Updated || outcome == bsu::Outcome::UpToDate ? 0 : 1;
	}
	if (mode.size() > 2 && mode[0] == L'-' && mode[1] == L'-') { logf(L"Unknown option %ls", mode.c_str()); return 4; }
	// An install with automatic updates: bootstrap. Otherwise run as before.
	if (has_update_state(g_root)) return bootstrap(command);
	return run_game(command);
}
