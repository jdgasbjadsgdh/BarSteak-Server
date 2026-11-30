// BarSteak client updater core, shared by the Mac helper (barsteak-update,
// barsteak_update_mac.cpp) and the Windows launcher (BarSteakLaunch.exe).
// Design and operation: research/docs/CLIENT_UPDATES.md.
//
// Install root (Mac ~/Library/Application Support/BarSteak, Windows
// %LOCALAPPDATA%\BarSteak):
//   versions/<serial>/...   one complete client version per folder (module,
//                           Singleplayer server, launch logic); never changed
//                           after it is assembled
//   update/state            key=value: current, previous, trial, highest, bad,
//                           urls. Replaced atomically (temporary file + rename):
//                           changing "current" is the version swap.
//   update/cache/<sha256>   downloaded files (.part while incomplete)
//   update/*.lock           one fetch at a time; short state updates
//   update/progress         while an update downloads or installs: version,
//                           serial, phase (downloading|installing), done,
//                           total (bytes) and updated (Unix seconds, renewed
//                           about once a second). Read by the game's title
//                           screen; gone when the fetch ends either way.
//   bootstrap files         the launcher Steam starts (and on the Mac this
//                           helper), replaced in place after a self-test
//
// Server (any static HTTP(S) host; Caddy on the Oracle VM):
//   <base>/<platform>/manifest       signed text, below
//   <base>/<platform>/manifest.sig   hex Ed25519 signature of manifest's bytes
//   <base>/files/<sha256>            file contents, by SHA-256
//
// Manifest (LF lines; the path is the rest of the line and may hold spaces):
//   barsteak-update 1
//   platform mac|windows
//   serial <decimal, larger is newer (yyyymmddHHMMSS)>
//   version <display text>
//   url <base URL ending in />        (0..n; remembered as future mirrors)
//   file <sha256> <size> <mode> <path>  (in versions/<serial>/; mode 644/755)
//   boot <sha256> <size> <mode> <path>  (bootstrap files in the install root)
//
// Nothing here trusts the transport: a manifest counts only with a valid
// signature from the built-in key, and every file only with its SHA-256 and
// size from that manifest. Anything else is discarded and the installed
// version keeps running.
#pragma once
#include "bs_crypto.h"
#include "update_key.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include <curl/curl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace bsu {

static const char *const DEFAULT_URLS[] = {
	"https://193-122-239-245.sslip.io/update/",
	"http://193.122.239.245/update/",
};
static const char *const MARKER_SELF_TEST = "barsteak-update self-test ok";

typedef std::function<void(const std::string &)> LogFn;

inline int64_t now_ms() {
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline void sleep_ms(int ms) {
#ifdef _WIN32
	Sleep(DWORD(ms));
#else
	usleep(useconds_t(ms) * 1000);
#endif
}

// ---- Files (UTF-8 paths everywhere; wide only at the Windows API) ----------
#ifdef _WIN32
static const char SEP = '\\';
inline std::wstring W(const std::string &s) {
	if (s.empty()) return {};
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
	std::wstring w(size_t(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), &w[0], n);
	return w;
}
inline std::string U(const std::wstring &w) {
	if (w.empty()) return {};
	int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
	std::string s(size_t(n), '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), &s[0], n, nullptr, nullptr);
	return s;
}
inline FILE *open_file(const std::string &p, const char *mode) { return _wfopen(W(p).c_str(), W(mode).c_str()); }
inline bool exists(const std::string &p) { return GetFileAttributesW(W(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
inline bool is_dir(const std::string &p) { DWORD a = GetFileAttributesW(W(p).c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
inline bool mkdir_one(const std::string &p) { return CreateDirectoryW(W(p).c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS; }
inline bool remove_file(const std::string &p) { SetFileAttributesW(W(p).c_str(), FILE_ATTRIBUTE_NORMAL); return DeleteFileW(W(p).c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND; }
inline bool remove_dir(const std::string &p) { return RemoveDirectoryW(W(p).c_str()) != 0; }
inline bool rename_replace(const std::string &a, const std::string &b) { return MoveFileExW(W(a).c_str(), W(b).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0; }
inline bool copy_plain(const std::string &from, const std::string &to) { return CopyFileW(W(from).c_str(), W(to).c_str(), FALSE) != 0; }
inline bool link_or_copy(const std::string &from, const std::string &to) {
	if (CreateHardLinkW(W(to).c_str(), W(from).c_str(), nullptr)) return true;
	return CopyFileW(W(from).c_str(), W(to).c_str(), FALSE) != 0;
}
inline bool set_mode(const std::string &, int) { return true; }
inline bool file_size(const std::string &p, uint64_t &size) {
	WIN32_FILE_ATTRIBUTE_DATA d;
	if (!GetFileAttributesExW(W(p).c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
	size = (uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
	return true;
}
struct DirEntry { std::string name; bool dir; };
inline std::vector<DirEntry> list_dir(const std::string &p) {
	std::vector<DirEntry> out;
	WIN32_FIND_DATAW f;
	HANDLE h = FindFirstFileW(W(p + "\\*").c_str(), &f);
	if (h == INVALID_HANDLE_VALUE) return out;
	do {
		std::string name = U(f.cFileName);
		if (name == "." || name == "..") continue;
		out.push_back({name, (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 && !(f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)});
	} while (FindNextFileW(h, &f));
	FindClose(h);
	return out;
}
#else
static const char SEP = '/';
inline FILE *open_file(const std::string &p, const char *mode) { return fopen(p.c_str(), mode); }
inline bool exists(const std::string &p) { struct stat s; return lstat(p.c_str(), &s) == 0; }
inline bool is_dir(const std::string &p) { struct stat s; return lstat(p.c_str(), &s) == 0 && S_ISDIR(s.st_mode); }
inline bool mkdir_one(const std::string &p) { return mkdir(p.c_str(), 0755) == 0 || errno == EEXIST; }
inline bool remove_file(const std::string &p) { return unlink(p.c_str()) == 0 || errno == ENOENT; }
inline bool remove_dir(const std::string &p) { return rmdir(p.c_str()) == 0; }
inline bool rename_replace(const std::string &a, const std::string &b) { return rename(a.c_str(), b.c_str()) == 0; }
inline bool copy_file(const std::string &from, const std::string &to) {
	FILE *in = fopen(from.c_str(), "rb"); if (!in) return false;
	FILE *out = fopen(to.c_str(), "wb"); if (!out) { fclose(in); return false; }
	std::vector<char> buffer(1 << 20); size_t n; bool ok = true;
	while ((n = fread(buffer.data(), 1, buffer.size(), in)) > 0) if (fwrite(buffer.data(), 1, n, out) != n) { ok = false; break; }
	ok = !ferror(in) && ok; fclose(in);
	return (fclose(out) == 0) && ok;
}
inline bool link_or_copy(const std::string &from, const std::string &to) { return link(from.c_str(), to.c_str()) == 0 || copy_file(from, to); }
inline bool copy_plain(const std::string &from, const std::string &to) { return copy_file(from, to); }
inline bool set_mode(const std::string &p, int mode) { return chmod(p.c_str(), mode_t(mode)) == 0; }
inline bool file_size(const std::string &p, uint64_t &size) { struct stat s; if (stat(p.c_str(), &s) != 0 || !S_ISREG(s.st_mode)) return false; size = uint64_t(s.st_size); return true; }
struct DirEntry { std::string name; bool dir; };
inline std::vector<DirEntry> list_dir(const std::string &p) {
	std::vector<DirEntry> out;
	DIR *d = opendir(p.c_str());
	if (!d) return out;
	while (dirent *e = readdir(d)) {
		std::string name = e->d_name;
		if (name == "." || name == "..") continue;
		out.push_back({name, is_dir(p + "/" + name)});
	}
	closedir(d);
	return out;
}
#endif

inline std::string join(const std::string &a, const std::string &b) { return a.empty() ? b : (a.back() == SEP ? a + b : a + SEP + b); }
// Manifest paths use '/'; this platform's separator on disk.
inline std::string native_rel(const std::string &rel) { std::string r = rel; for (auto &c : r) if (c == '/') c = SEP; return r; }
inline bool make_dirs(const std::string &p) {
	if (p.empty() || is_dir(p)) return true;
	size_t cut = p.find_last_of("/\\");
	if (cut != std::string::npos && cut > 0) {
		std::string parent = p.substr(0, cut);
#ifdef _WIN32
		if (!(parent.size() == 2 && parent[1] == ':') && !make_dirs(parent)) return false;
#else
		if (!make_dirs(parent)) return false;
#endif
	}
	return mkdir_one(p);
}
inline bool remove_tree(const std::string &p) {
	if (!exists(p)) return true;
	if (!is_dir(p)) return remove_file(p);
	bool ok = true;
	for (const auto &e : list_dir(p)) ok = remove_tree(join(p, e.name)) && ok;
	return remove_dir(p) && ok;
}
inline bool read_file(const std::string &p, std::string &out, size_t max) {
	FILE *f = open_file(p, "rb");
	if (!f) return false;
	out.clear();
	char buffer[65536]; size_t n;
	while ((n = fread(buffer, 1, sizeof buffer, f)) > 0) {
		if (out.size() + n > max) { fclose(f); return false; }
		out.append(buffer, n);
	}
	fclose(f);
	return true;
}
// Write to <path>.tmp-<pid>, flush, then rename over path.
inline bool write_file_atomic(const std::string &p, const std::string &data) {
#ifdef _WIN32
	std::string tmp = p + ".tmp-" + std::to_string(GetCurrentProcessId());
#else
	std::string tmp = p + ".tmp-" + std::to_string(getpid());
#endif
	FILE *f = open_file(tmp, "wb");
	if (!f) return false;
	bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
	ok = fflush(f) == 0 && ok;
#ifndef _WIN32
	ok = fsync(fileno(f)) == 0 && ok;
#endif
	ok = fclose(f) == 0 && ok;
	if (!ok || !rename_replace(tmp, p)) { remove_file(tmp); return false; }
	return true;
}
inline bool sha256_file(const std::string &p, std::string &hex_out, uint64_t *size_out = nullptr) {
	FILE *f = open_file(p, "rb");
	if (!f) return false;
	bs_crypto::Sha256 h;
	std::vector<uint8_t> buffer(1 << 20);
	size_t n; uint64_t total = 0;
	while ((n = fread(buffer.data(), 1, buffer.size(), f)) > 0) { h.update(buffer.data(), n); total += n; }
	bool ok = !ferror(f);
	fclose(f);
	if (!ok) return false;
	uint8_t d[32]; h.finish(d);
	hex_out = bs_crypto::hex(d, 32);
	if (size_out) *size_out = total;
	return true;
}

// ---- Locks -------------------------------------------------------------------
class FileLock {
public:
	FileLock() = default;
	FileLock(const FileLock &) = delete;
	FileLock &operator=(const FileLock &) = delete;
	~FileLock() { release(); }
	bool try_lock(const std::string &path) {
		release();
#ifdef _WIN32
		h_ = CreateFileW(W(path).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		return h_ != INVALID_HANDLE_VALUE;
#else
		fd_ = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
		if (fd_ < 0) return false;
		if (flock(fd_, LOCK_EX | LOCK_NB) != 0) { close(fd_); fd_ = -1; return false; }
		return true;
#endif
	}
	bool lock(const std::string &path, int wait_ms) {
		int64_t until = now_ms() + wait_ms;
		for (;;) {
			if (try_lock(path)) return true;
			if (now_ms() >= until) return false;
			sleep_ms(50);
		}
	}
	void release() {
#ifdef _WIN32
		if (h_ != INVALID_HANDLE_VALUE) { CloseHandle(h_); h_ = INVALID_HANDLE_VALUE; }
#else
		if (fd_ >= 0) { flock(fd_, LOCK_UN); close(fd_); fd_ = -1; }
#endif
	}
	bool held() const {
#ifdef _WIN32
		return h_ != INVALID_HANDLE_VALUE;
#else
		return fd_ >= 0;
#endif
	}
private:
#ifdef _WIN32
	HANDLE h_ = INVALID_HANDLE_VALUE;
#else
	int fd_ = -1;
#endif
};

// ---- HTTP --------------------------------------------------------------------
// GET url. Bytes go to sink (false from sink aborts). offset > 0 asks for a
// Range; *partial tells whether the server honoured it (206) or sent it all
// (200). Only http:// and https:// URLs; no redirects are followed.
struct HttpOptions { int connect_timeout_s = 4; int total_timeout_s = 10; int stall_timeout_s = 20; bool no_cache = false; uint64_t offset = 0; };
typedef std::function<bool(const char *, size_t)> Sink;

inline bool url_allowed(const std::string &url) {
	if (url.compare(0, 8, "https://") != 0 && url.compare(0, 7, "http://") != 0) return false;
	for (char c : url) if (c <= ' ' || c == '"' || c == '\\' || c == 127) return false;
	return true;
}

#ifdef _WIN32
inline bool http_get(const std::string &url, const HttpOptions &o, const Sink &sink, bool *partial, std::string &error) {
	if (!url_allowed(url)) { error = "URL not allowed"; return false; }
	std::wstring wurl = W(url);
	URL_COMPONENTS parts{}; parts.dwStructSize = sizeof(parts);
	wchar_t host[256]{}, path[2048]{};
	parts.lpszHostName = host; parts.dwHostNameLength = 256;
	parts.lpszUrlPath = path; parts.dwUrlPathLength = 2048;
	if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &parts)) { error = "bad URL"; return false; }
	bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
	HINTERNET session = WinHttpOpen(L"BarSteak-Updater/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!session) { error = "WinHttpOpen " + std::to_string(GetLastError()); return false; }
	int connect_ms = o.connect_timeout_s * 1000, stall_ms = o.stall_timeout_s * 1000;
	WinHttpSetTimeouts(session, connect_ms, connect_ms, stall_ms, stall_ms);
	DWORD protocols = 0x00000800 | 0x00002000; // TLS 1.2 | TLS 1.3
	WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
	HINTERNET connection = WinHttpConnect(session, host, parts.nPort, 0);
	HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0) : nullptr;
	bool ok = false;
	int64_t start = now_ms();
	if (!request) { error = "WinHttpOpenRequest " + std::to_string(GetLastError()); goto done; }
	{
		DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
		WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects));
		std::wstring headers;
		if (o.no_cache) headers += L"Cache-Control: no-cache\r\n";
		if (o.offset) headers += L"Range: bytes=" + std::to_wstring(o.offset) + L"-\r\n";
		if (!WinHttpSendRequest(request, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(), headers.empty() ? 0 : DWORD(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
			|| !WinHttpReceiveResponse(request, nullptr)) { error = "request failed (" + std::to_string(GetLastError()) + ")"; goto done; }
		DWORD status = 0, size = sizeof(status);
		WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
		if (status == 206 && o.offset) { if (partial) *partial = true; }
		else if (status == 200) { if (partial) *partial = false; }
		else { error = "HTTP " + std::to_string(status); goto done; }
		std::vector<char> buffer(1 << 16);
		for (;;) {
			DWORD got = 0;
			if (!WinHttpReadData(request, buffer.data(), DWORD(buffer.size()), &got)) { error = "read failed (" + std::to_string(GetLastError()) + ")"; goto done; }
			if (!got) break;
			if (!sink(buffer.data(), got)) { error = "aborted"; goto done; }
			if (o.total_timeout_s && now_ms() - start > int64_t(o.total_timeout_s) * 1000) { error = "timed out"; goto done; }
		}
		ok = true;
	}
done:
	if (request) WinHttpCloseHandle(request);
	if (connection) WinHttpCloseHandle(connection);
	WinHttpCloseHandle(session);
	return ok;
}
#else
struct CurlState { const Sink *sink; CURL *curl; uint64_t offset; bool *partial; bool checked; bool bad_status; long status; };
inline size_t curl_write(char *data, size_t size, size_t count, void *user) {
	CurlState *s = static_cast<CurlState *>(user);
	if (!s->checked) {
		s->checked = true;
		curl_easy_getinfo(s->curl, CURLINFO_RESPONSE_CODE, &s->status);
		if (s->status == 206 && s->offset) { if (s->partial) *s->partial = true; }
		else if (s->status == 200) { if (s->partial) *s->partial = false; }
		else { s->bad_status = true; return 0; }
	}
	return (*s->sink)(data, size * count) ? size * count : 0;
}
inline bool http_get(const std::string &url, const HttpOptions &o, const Sink &sink, bool *partial, std::string &error) {
	if (!url_allowed(url)) { error = "URL not allowed"; return false; }
	static bool initialized = (curl_global_init(CURL_GLOBAL_DEFAULT), true);
	(void)initialized;
	CURL *curl = curl_easy_init();
	if (!curl) { error = "curl_easy_init"; return false; }
	CurlState state{&sink, curl, o.offset, partial, false, false, 0};
	curl_slist *headers = nullptr;
	if (o.no_cache) headers = curl_slist_append(headers, "Cache-Control: no-cache");
	std::string range = std::to_string(o.offset) + "-";
	curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "BarSteak-Updater/1");
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, long(o.connect_timeout_s));
	if (o.total_timeout_s) curl_easy_setopt(curl, CURLOPT_TIMEOUT, long(o.total_timeout_s));
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, long(o.stall_timeout_s));
	if (headers) curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
	if (o.offset) curl_easy_setopt(curl, CURLOPT_RANGE, range.c_str());
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &state);
	CURLcode code = curl_easy_perform(curl);
	if (!state.checked) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &state.status);
	curl_easy_cleanup(curl);
	if (headers) curl_slist_free_all(headers);
	if (state.bad_status || (code == CURLE_OK && state.status != 200 && state.status != 206)) { error = "HTTP " + std::to_string(state.status); return false; }
	// An empty body never reaches curl_write: accept a plain 200.
	if (code == CURLE_OK && !state.checked && state.status == 200 && partial) *partial = false;
	if (code != CURLE_OK) { error = curl_easy_strerror(code); return false; }
	return true;
}
#endif

inline bool http_get_text(const std::string &url, size_t max, const HttpOptions &o, std::string &body, std::string &error) {
	body.clear();
	bool partial = false;
	return http_get(url, o, [&](const char *d, size_t n) { if (body.size() + n > max) return false; body.append(d, n); return true; }, &partial, error);
}

// ---- Manifest ------------------------------------------------------------------
struct Entry { std::string sha; uint64_t size = 0; int mode = 0644; std::string path; };
struct Manifest {
	std::string text, sig, platform, version;
	uint64_t serial = 0;
	std::vector<std::string> urls;
	std::vector<Entry> files, boot;
};
// A relative path of plain names: no empty, "." or ".." parts, no drive or
// absolute paths, no backslashes or control characters.
inline bool rel_path_ok(const std::string &p) {
	if (p.empty() || p.size() > 400 || p[0] == '/') return false;
	size_t start = 0;
	for (;;) {
		size_t end = p.find('/', start);
		std::string part = p.substr(start, end == std::string::npos ? std::string::npos : end - start);
		if (part.empty() || part == "." || part == "..") return false;
		if (part.back() == ' ' || part.back() == '.') return false; // Windows drops them
		for (unsigned char c : part) if (c < 32 || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' || c == 127) return false;
		if (end == std::string::npos) break;
		start = end + 1;
	}
	return true;
}
inline bool parse_u64(const std::string &s, uint64_t &v) {
	if (s.empty() || s.size() > 19) return false;
	v = 0;
	for (char c : s) { if (c < '0' || c > '9') return false; v = v * 10 + uint64_t(c - '0'); }
	return true;
}
inline bool parse_manifest(const std::string &text, Manifest &m, std::string &error) {
	m = Manifest();
	m.text = text;
	std::istringstream in(text);
	std::string line;
	int line_no = 0;
	bool header = false;
	std::set<std::string> paths, boot_paths;
	while (std::getline(in, line)) {
		++line_no;
		if (!line.empty() && line.back() == '\r') { error = "CR in manifest"; return false; }
		if (line.empty() || line[0] == '#') continue;
		size_t sp = line.find(' ');
		std::string key = line.substr(0, sp), rest = sp == std::string::npos ? "" : line.substr(sp + 1);
		if (!header) {
			if (key != "barsteak-update" || rest != "1") { error = "not a format-1 manifest"; return false; }
			header = true;
			continue;
		}
		if (key == "platform") m.platform = rest;
		else if (key == "serial") { if (!parse_u64(rest, m.serial)) { error = "bad serial"; return false; } }
		else if (key == "version") m.version = rest;
		else if (key == "url") { if (!url_allowed(rest) || rest.back() != '/') { error = "bad url line"; return false; } m.urls.push_back(rest); }
		else if (key == "file" || key == "boot") {
			// <sha256> <size> <mode> <path...>
			std::string fields[3]; size_t at = 0;
			for (int i = 0; i < 3; ++i) {
				size_t next = rest.find(' ', at);
				if (next == std::string::npos) { error = "short entry on line " + std::to_string(line_no); return false; }
				fields[i] = rest.substr(at, next - at); at = next + 1;
			}
			Entry e;
			e.sha = fields[0];
			e.path = rest.substr(at);
			uint8_t digest[32];
			if (!bs_crypto::unhex(e.sha, digest, 32) || bs_crypto::hex(digest, 32) != e.sha) { error = "bad sha256 on line " + std::to_string(line_no); return false; }
			if (!parse_u64(fields[1], e.size)) { error = "bad size on line " + std::to_string(line_no); return false; }
			if (fields[2] == "644") e.mode = 0644; else if (fields[2] == "755") e.mode = 0755; else { error = "bad mode on line " + std::to_string(line_no); return false; }
			if (!rel_path_ok(e.path)) { error = "bad path on line " + std::to_string(line_no); return false; }
			std::string lower = e.path; for (auto &c : lower) c = char(tolower((unsigned char)c));
			std::set<std::string> &seen = key == "file" ? paths : boot_paths;
			if (!seen.insert(lower).second) { error = "duplicate path " + e.path; return false; }
			(key == "file" ? m.files : m.boot).push_back(e);
		}
		// Unknown keys are ignored (newer publishers may add some).
	}
	if (!header) { error = "empty manifest"; return false; }
	if (m.platform.empty() || !m.serial || m.files.empty()) { error = "manifest lacks platform, serial or files"; return false; }
	// A file and a folder of the same name cannot both exist.
	for (const auto &p : paths) if (std::any_of(paths.begin(), paths.end(), [&](const std::string &q) { return q.size() > p.size() && q.compare(0, p.size() + 1, p + "/") == 0; })) { error = "path is both file and folder: " + p; return false; }
	return true;
}
inline bool verify_manifest(const std::string &text, const std::string &sig_text) {
	std::string sig = sig_text;
	while (!sig.empty() && (sig.back() == '\n' || sig.back() == '\r' || sig.back() == ' ')) sig.pop_back();
	uint8_t s[64];
	if (!bs_crypto::unhex(sig, s, 64)) return false;
	return bs_crypto::ed25519_verify(s, text.data(), text.size(), BARSTEAK_UPDATE_PUBLIC_KEY);
}

// ---- State ---------------------------------------------------------------------
struct State {
	uint64_t current = 0, previous = 0, trial = 0, highest = 0;
	std::set<uint64_t> bad;
	std::vector<std::string> urls; // from the newest installed manifest
	std::map<std::string, std::string> other;
};
inline std::string state_path(const std::string &root) { return join(join(root, "update"), "state"); }
inline bool load_state(const std::string &root, State &s) {
	s = State();
	std::string text;
	if (!read_file(state_path(root), text, 1 << 20)) return false;
	std::istringstream in(text);
	std::string line;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		size_t eq = line.find('=');
		if (eq == std::string::npos || line[0] == '#') continue;
		std::string k = line.substr(0, eq), v = line.substr(eq + 1);
		uint64_t n = 0;
		if (k == "current") parse_u64(v, s.current);
		else if (k == "previous") parse_u64(v, s.previous);
		else if (k == "trial") parse_u64(v, s.trial);
		else if (k == "highest") parse_u64(v, s.highest);
		else if (k == "bad") { std::istringstream b(v); std::string item; while (std::getline(b, item, ',')) if (parse_u64(item, n)) s.bad.insert(n); }
		else if (k == "urls") { std::istringstream b(v); std::string item; while (b >> item) if (url_allowed(item)) s.urls.push_back(item); }
		else s.other[k] = v;
	}
	return s.current != 0;
}
inline bool save_state(const std::string &root, const State &s) {
	std::ostringstream o;
	o << "# BarSteak client updates (research/docs/CLIENT_UPDATES.md). current = the version that runs.\n";
	o << "current=" << s.current << "\n";
	if (s.previous) o << "previous=" << s.previous << "\n";
	if (s.trial) o << "trial=" << s.trial << "\n";
	o << "highest=" << std::max(s.highest, s.current) << "\n";
	if (!s.bad.empty()) { o << "bad="; bool first = true; for (auto b : s.bad) { o << (first ? "" : ",") << b; first = false; } o << "\n"; }
	if (!s.urls.empty()) { o << "urls="; for (size_t i = 0; i < s.urls.size(); ++i) o << (i ? " " : "") << s.urls[i]; o << "\n"; }
	for (const auto &kv : s.other) o << kv.first << "=" << kv.second << "\n";
	return write_file_atomic(state_path(root), o.str());
}

// ---- The updater ---------------------------------------------------------------
struct Options {
	std::string root;              // install root
	std::string platform;          // "mac" or "windows"
	std::vector<std::string> urls; // configured base URLs (tried first)
	bool urls_only = false;        // only those (tests, or a pinned mirror)
	uint64_t sync_limit = 48ull << 20; // download at most this much before starting the game
	int sync_seconds = 60;         // ... and for at most this long
	int manifest_budget_s = 6;     // all manifest attempts together
	// Boot files: the running program's own path (replaced last on Windows,
	// where a running .exe can only be renamed) and a self-test runner.
	std::string self_path;
	std::function<bool(const std::string &staged)> self_test; // true: the staged program works
	LogFn log;
	const std::atomic<bool> *cancel = nullptr; // set: stop downloading (partial files are kept)
	// Player saves (the Singleplayer profile) live in <root>/<saves>, outside
	// every version and never written by updates; each version swap first
	// copies its files to <saves>/backups/before-<serial>/ (the last 5 kept).
	std::string saves = "saves";
	int save_backups = 5;
};

enum class Outcome { NotInstalled, NoServer, UpToDate, Updated, Deferred, Rejected, Busy, Failed };
inline const char *outcome_name(Outcome o) {
	switch (o) {
	case Outcome::NotInstalled: return "not-installed";
	case Outcome::NoServer: return "no-server";
	case Outcome::UpToDate: return "up-to-date";
	case Outcome::Updated: return "updated";
	case Outcome::Deferred: return "deferred";
	case Outcome::Rejected: return "rejected";
	case Outcome::Busy: return "busy";
	case Outcome::Failed: return "failed";
	}
	return "?";
}

class Updater {
public:
	explicit Updater(Options o) : o_(std::move(o)) {}

	// The update the last run() or fetch_background() worked on: its version
	// and the bytes it still had to download (the launchers' player messages).
	std::string pending_version;
	uint64_t pending_bytes = 0;

	std::string update_dir() const { return join(o_.root, "update"); }
	std::string versions_dir() const { return join(o_.root, "versions"); }
	std::string version_dir(uint64_t serial) const { return join(versions_dir(), std::to_string(serial)); }
	std::string cache_dir() const { return join(update_dir(), "cache"); }

	// The version to run now (its folder), or "" when this is not a
	// versioned install (the caller then uses its own folder as before).
	std::string current_dir() const {
		State s;
		if (!load_state(o_.root, s)) return "";
		std::string d = version_dir(s.current);
		return is_dir(d) ? d : "";
	}

	// Startup check. With allow_defer, a download larger than sync_limit (or
	// one that runs past sync_seconds) is left for fetch_background(); the
	// result is then Deferred and *needs_background is set.
	Outcome run(bool allow_defer, bool *needs_background) {
		if (needs_background) *needs_background = false;
		State s;
		if (!load_state(o_.root, s)) return Outcome::NotInstalled;
		make_dirs(cache_dir());
		FileLock fetch;
		if (!fetch.try_lock(join(update_dir(), "fetch.lock"))) { log("Another update is in progress; starting the installed version."); return Outcome::Busy; }
		Manifest m;
		Outcome got = fetch_manifest(s, m);
		if (got != Outcome::Updated) return got;
		if (m.serial <= s.current || s.bad.count(m.serial) || m.serial < s.highest) {
			if (m.serial == s.current) update_boot(m);
			if (s.bad.count(m.serial)) log("Version " + m.version + " (" + std::to_string(m.serial) + ") failed to start earlier here; staying on " + std::to_string(s.current) + ".");
			return Outcome::UpToDate;
		}
		log("Update available: " + m.version + " (" + std::to_string(m.serial) + "), installed " + std::to_string(s.current) + ".");
		ProgressScope progress{*this};
		uint64_t need = 0;
		std::vector<Entry> missing = missing_files(s, m, &need);
		pending_version = m.version;
		pending_bytes = need;
		bool defer = allow_defer && need > o_.sync_limit;
		if (defer) {
			log("Download of " + mb(need) + " continues in the background; this start uses the installed version.");
			save_pending(m);
			if (needs_background) *needs_background = true;
			return Outcome::Deferred;
		}
		int64_t deadline = allow_defer ? now_ms() + int64_t(o_.sync_seconds) * 1000 : 0;
		Outcome d = download(m, missing, deadline);
		if (d == Outcome::Deferred) {
			save_pending(m);
			if (needs_background) *needs_background = true;
			return d;
		}
		if (d != Outcome::Updated) return d;
		Outcome i = install(m);
		if (i == Outcome::Updated) update_boot(m);
		return i;
	}

	// Background download of a manifest saved by run() (re-fetched and
	// re-verified first, so a newer one wins); installs it when complete.
	Outcome fetch_background() {
		State s;
		if (!load_state(o_.root, s)) return Outcome::NotInstalled;
		FileLock fetch;
		if (!fetch.lock(join(update_dir(), "fetch.lock"), 2000)) return Outcome::Busy;
		Manifest m;
		Outcome got = fetch_manifest(s, m);
		if (got != Outcome::Updated) {
			// Server gone meanwhile: finish the saved, already verified one.
			if (!load_pending(m)) return got;
		}
		if (m.serial <= s.current || s.bad.count(m.serial) || m.serial < s.highest) return Outcome::UpToDate;
		std::vector<Entry> missing = missing_files(s, m, &pending_bytes);
		pending_version = m.version;
		ProgressScope progress{*this};
		Outcome d = download(m, missing, 0);
		if (d != Outcome::Updated) return d;
		Outcome i = install(m);
		if (i == Outcome::Updated) update_boot(m);
		return i;
	}

	// The launch of `serial` worked: it is no longer on trial.
	bool confirm(uint64_t serial) {
		FileLock lock;
		lock.lock(join(update_dir(), "state.lock"), 5000);
		State s;
		if (!load_state(o_.root, s) || s.trial != serial) return false;
		s.trial = 0;
		bool ok = save_state(o_.root, s);
		log("Version " + std::to_string(serial) + " started fine; kept.");
		return ok;
	}
	// The launch of `serial` failed: back to the previous version, and never
	// install this serial again.
	bool fail(uint64_t serial, const std::string &why) {
		FileLock lock;
		lock.lock(join(update_dir(), "state.lock"), 5000);
		State s;
		if (!load_state(o_.root, s) || s.current != serial || !s.previous || !is_dir(version_dir(s.previous))) {
			log("Version " + std::to_string(serial) + " failed (" + why + "), but there is nothing to roll back to.");
			return false;
		}
		s.bad.insert(serial);
		s.current = s.previous;
		s.previous = 0;
		s.trial = 0;
		bool ok = save_state(o_.root, s);
		log("Version " + std::to_string(serial) + " failed to start (" + why + "): rolled back to " + std::to_string(s.current) + ".");
		return ok;
	}
	bool on_trial(uint64_t *serial) const {
		State s;
		if (!load_state(o_.root, s) || !s.trial || s.trial != s.current) return false;
		if (serial) *serial = s.trial;
		return true;
	}

	// Deletes versions other than current, previous and `keep`, leftover
	// partial folders, and cached files no longer wanted. In-use files that
	// cannot be deleted (Windows) stay until a later run.
	void cleanup(uint64_t keep = 0) {
		State s;
		if (!load_state(o_.root, s)) return;
		for (const auto &e : list_dir(versions_dir())) {
			uint64_t v = 0;
			bool numeric = parse_u64(e.name, v);
			if (numeric && (v == s.current || v == s.previous || v == s.trial || v == keep)) continue;
			if (!numeric && e.name.find(".partial") == std::string::npos && e.name.find(".old") == std::string::npos) continue;
			if (e.name.find(".partial") != std::string::npos) {
				// Only when no fetch is running (it may be assembling one).
				FileLock fetch;
				if (!fetch.try_lock(join(update_dir(), "fetch.lock"))) continue;
			}
			if (remove_tree(join(versions_dir(), e.name))) log("Removed old version " + e.name + ".");
		}
		Manifest pending;
		std::set<std::string> wanted;
		if (load_pending(pending) && pending.serial > s.current) for (const auto &f : pending.files) wanted.insert(f.sha);
		FileLock fetch;
		if (!fetch.try_lock(join(update_dir(), "fetch.lock"))) return;
		for (const auto &e : list_dir(cache_dir())) {
			std::string sha = e.name.substr(0, 64);
			if (!wanted.count(sha)) remove_tree(join(cache_dir(), e.name));
		}
	}

	void log(const std::string &line) const { if (o_.log) o_.log(line); }

private:
	Options o_;

	static std::string mb(uint64_t bytes) {
		char b[32]; snprintf(b, sizeof b, "%.1f MB", double(bytes) / 1048576.0); return b;
	}
	std::vector<std::string> url_list(const State &s) const {
		std::vector<std::string> out;
		auto add = [&](const std::string &u) {
			std::string v = u;
			if (!v.empty() && v.back() != '/') v += '/';
			if (url_allowed(v) && std::find(out.begin(), out.end(), v) == out.end()) out.push_back(v);
		};
		for (const auto &u : o_.urls) add(u);
		if (o_.urls_only && !out.empty()) return out;
		for (const auto &u : s.urls) add(u);
		for (const char *u : DEFAULT_URLS) add(u);
		return out;
	}
	// Updated: m holds a verified manifest for this platform (base_ set).
	Outcome fetch_manifest(const State &s, Manifest &m) {
		std::vector<std::string> urls = url_list(s);
		int64_t until = now_ms() + int64_t(o_.manifest_budget_s) * 1000;
		bool any_reply = false;
		for (const auto &base : urls) {
			int left_s = int((until - now_ms()) / 1000);
			if (left_s < 1) break;
			HttpOptions h; h.no_cache = true; h.connect_timeout_s = std::min(3, left_s); h.total_timeout_s = left_s; h.stall_timeout_s = left_s;
			std::string text, sig, error;
			if (!http_get_text(base + o_.platform + "/manifest", 1 << 20, h, text, error)) { log("No manifest from " + base + ": " + error); continue; }
			any_reply = true;
			if (!http_get_text(base + o_.platform + "/manifest.sig", 1024, h, sig, error)) { log("No signature from " + base + ": " + error); continue; }
			if (!verify_manifest(text, sig)) { log("REJECTED the manifest from " + base + ": bad signature."); continue; }
			std::string why;
			Manifest parsed;
			if (!parse_manifest(text, parsed, why)) { log("REJECTED the manifest from " + base + ": " + why); continue; }
			if (parsed.platform != o_.platform) { log("REJECTED the manifest from " + base + ": it is for " + parsed.platform); continue; }
			m = parsed;
			m.sig = sig;
			base_ = base;
			return Outcome::Updated;
		}
		if (!any_reply) log("Update server not reachable; starting the installed version.");
		return any_reply ? Outcome::Rejected : Outcome::NoServer;
	}
	std::string pending_path() const { return join(update_dir(), "pending-manifest"); }
	void save_pending(const Manifest &m) { write_file_atomic(pending_path() + ".sig", m.sig) && write_file_atomic(pending_path(), m.text); }
	// A manifest saved for the background download, verified again.
	bool load_pending(Manifest &m) const {
		std::string text, sig, why;
		if (!read_file(pending_path(), text, 1 << 20) || !read_file(pending_path() + ".sig", sig, 1024)) return false;
		if (!verify_manifest(text, sig) || !parse_manifest(text, m, why) || m.platform != o_.platform) return false;
		m.sig = sig;
		return true;
	}
	// Where an identical file already is on disk: an installed version that
	// lists it (by its saved manifest), checked again when used.
	std::map<std::string, std::string> local_sources(const State &s) const {
		std::map<std::string, std::string> found;
		for (uint64_t v : {s.current, s.previous}) {
			if (!v) continue;
			std::string text, why;
			Manifest old;
			if (!read_file(join(version_dir(v), ".barsteak-manifest"), text, 1 << 20) || !parse_manifest(text, old, why)) continue;
			for (const auto &f : old.files) {
				std::string p = join(version_dir(v), native_rel(f.path));
				uint64_t size = 0;
				if (!found.count(f.sha) && file_size(p, size) && size == f.size) found[f.sha] = p;
			}
		}
		return found;
	}
	std::vector<Entry> missing_files(const State &s, const Manifest &m, uint64_t *bytes) {
		auto local = local_sources(s);
		std::vector<Entry> missing;
		std::set<std::string> counted;
		uint64_t total = 0;
		for (const auto &f : m.files) {
			if (local.count(f.sha) || counted.count(f.sha)) continue;
			uint64_t size = 0;
			if (file_size(join(cache_dir(), f.sha), size) && size == f.size) continue;
			counted.insert(f.sha);
			uint64_t have = 0;
			file_size(join(cache_dir(), f.sha + ".part"), have);
			total += f.size > have ? f.size - have : 0;
			missing.push_back(f);
		}
		if (bytes) *bytes = total;
		return missing;
	}
	// One file into the cache, resuming a .part; checked by size and SHA-256.
	bool fetch_file(const Entry &f, int64_t deadline, bool *timed_out) {
		std::string done = join(cache_dir(), f.sha), part = done + ".part";
		std::vector<std::string> bases;
		bases.push_back(base_);
		State s; load_state(o_.root, s);
		for (const auto &u : url_list(s)) if (u != base_) bases.push_back(u);
		for (const auto &base : bases) {
			uint64_t have = 0;
			if (!file_size(part, have) || have > f.size) { remove_file(part); have = 0; }
			if (have == f.size && f.size) { /* complete but unchecked */ }
			else {
				FILE *out = open_file(part, have ? "ab" : "wb");
				if (!out) { log("Cannot write " + part); return false; }
				uint64_t written = have;
				bool partial = false;
				HttpOptions h;
				h.offset = have;
				h.connect_timeout_s = 5; h.stall_timeout_s = 30;
				h.total_timeout_s = 0;
				if (deadline) {
					int64_t left = (deadline - now_ms()) / 1000;
					if (left < 1) { fclose(out); if (timed_out) *timed_out = true; return false; }
					h.total_timeout_s = int(left);
				}
				std::string error;
				bool first_chunk = true;
				bool ok = http_get(base + "files/" + f.sha, h, [&](const char *d, size_t n) {
					if (first_chunk && have && !partial) {
						// Range ignored: the server sends the whole file, so start over.
						fclose(out); out = open_file(part, "wb"); written = 0;
						if (!out) return false;
						progress_total_ += have; // the resumed part is fetched again
					}
					first_chunk = false;
					if (o_.cancel && o_.cancel->load()) return false;
					if (written + n > f.size) return false; // longer than the manifest says
					if (fwrite(d, 1, n, out) != n) return false;
					written += n;
					progress_add(n);
					return true;
				}, &partial, error);
				if (out) fclose(out);
				if (!ok && o_.cancel && o_.cancel->load()) { log("Download paused; it resumes at the next start."); return false; }
				if (!ok) {
					if (deadline && now_ms() >= deadline) { if (timed_out) *timed_out = true; return false; }
					log("Download of " + f.path + " from " + base + " failed: " + error);
					continue;
				}
			}
			std::string sha;
			uint64_t size = 0;
			if (!sha256_file(part, sha, &size) || size != f.size || sha != f.sha) {
				log("REJECTED " + f.path + " from " + base + ": " + (size != f.size ? "size " + std::to_string(size) + ", expected " + std::to_string(f.size) : "SHA-256 mismatch") + ".");
				remove_file(part);
				rejected_ = true;
				continue;
			}
			if (!rename_replace(part, done)) { log("Cannot store " + done); return false; }
			return true;
		}
		return false;
	}
	Outcome download(const Manifest &m, const std::vector<Entry> &missing, int64_t deadline) {
		uint64_t total = 0;
		for (const auto &f : missing) {
			uint64_t have = 0;
			file_size(join(cache_dir(), f.sha + ".part"), have);
			total += f.size > have ? f.size - have : 0;
		}
		if (!missing.empty()) log("Downloading " + std::to_string(missing.size()) + " file(s), " + mb(total) + " to go ...");
		if (!missing.empty()) progress_begin(m, "downloading", total);
		int64_t start = now_ms();
		for (const auto &f : missing) {
			if (o_.cancel && o_.cancel->load()) return Outcome::Deferred;
			bool timed_out = false;
			if (!fetch_file(f, deadline, &timed_out)) {
				if (timed_out) { log("Download is taking long; it continues in the background."); return Outcome::Deferred; }
				if (o_.cancel && o_.cancel->load()) return Outcome::Deferred;
				log("Update " + m.version + " not installed: " + f.path + " could not be downloaded" + (rejected_ ? " intact" : "") + ".");
				return rejected_ ? Outcome::Rejected : Outcome::Failed;
			}
		}
		if (!missing.empty()) log("Downloaded in " + std::to_string((now_ms() - start) / 1000) + " s.");
		return Outcome::Updated;
	}
	// Assemble versions/<serial> from cached and already-installed files,
	// check every file, then swap it in by rewriting update/state.
	Outcome install(const Manifest &m) {
		State s;
		if (!load_state(o_.root, s)) return Outcome::NotInstalled;
		auto local = local_sources(s);
		std::string final_dir = version_dir(m.serial), dir = final_dir + ".partial";
		progress_begin(m, "installing", 0);
		remove_tree(dir);
		if (is_dir(final_dir)) remove_tree(final_dir); // an earlier unfinished swap
		if (!make_dirs(dir)) { log("Cannot create " + dir); return Outcome::Failed; }
		for (const auto &f : m.files) {
			std::string to = join(dir, native_rel(f.path));
			size_t cut = to.find_last_of(SEP);
			if (cut != std::string::npos) make_dirs(to.substr(0, cut));
			std::string from = join(cache_dir(), f.sha);
			if (!exists(from)) { auto it = local.find(f.sha); if (it != local.end()) from = it->second; }
			if (!link_or_copy(from, to)) { log("Cannot place " + f.path); remove_tree(dir); return Outcome::Failed; }
		}
		// Check the whole assembled tree, including files reused from an
		// installed version, before it can run.
		for (const auto &f : m.files) {
			std::string p = join(dir, native_rel(f.path)), sha;
			uint64_t size = 0;
			if (!sha256_file(p, sha, &size) || size != f.size || sha != f.sha) {
				log("REJECTED the assembled " + f.path + ": its contents do not match the manifest.");
				remove_tree(dir);
				remove_file(join(cache_dir(), f.sha));
				return Outcome::Rejected;
			}
			// A hard link shares its mode with the cached or installed copy;
			// all copies of one file hash carry the same mode in practice.
			set_mode(p, f.mode);
		}
		if (!write_file_atomic(join(dir, ".barsteak-manifest"), m.text)) { remove_tree(dir); return Outcome::Failed; }
		if (!rename_replace(dir, final_dir)) { log("Cannot finish " + final_dir); remove_tree(dir); return Outcome::Failed; }
		FileLock lock;
		lock.lock(join(update_dir(), "state.lock"), 5000);
		State fresh;
		if (!load_state(o_.root, fresh)) return Outcome::Failed;
		uint64_t old = fresh.current;
		fresh.previous = old;
		fresh.current = m.serial;
		fresh.trial = m.serial;
		fresh.highest = std::max(fresh.highest, m.serial);
		if (!m.urls.empty()) fresh.urls = m.urls;
		if (!save_state(o_.root, fresh)) { log("Cannot write the update state; staying on " + std::to_string(old) + "."); return Outcome::Failed; }
		lock.release();
		log("Installed " + m.version + " (" + std::to_string(m.serial) + "); previous " + std::to_string(old) + " kept for rollback.");
		backup_saves(m.serial);
		for (const auto &f : m.files) remove_file(join(cache_dir(), f.sha));
		remove_file(pending_path());
		remove_file(pending_path() + ".sig");
		return Outcome::Updated;
	}
	// Copies of the save files (plain files in <root>/<saves>), taken when a
	// new version is swapped in: a new server that misreads a save cannot
	// lose it. Real copies, not links (the server rewrites its save file).
	void backup_saves(uint64_t serial) {
		if (o_.saves.empty()) return;
		std::string saves = join(o_.root, o_.saves), backups = join(saves, "backups");
		std::vector<std::string> files;
		for (const auto &e : list_dir(saves)) if (!e.dir) files.push_back(e.name);
		if (files.empty()) return;
		std::string dir = join(backups, "before-" + std::to_string(serial));
		if (!make_dirs(dir)) { log("Could not back up the saves (" + dir + ")."); return; }
		int copied = 0;
		for (const auto &name : files) if (copy_plain(join(saves, name), join(dir, name))) ++copied;
		log("Saves backed up to " + dir + " (" + std::to_string(copied) + " file(s)).");
		std::vector<std::string> old;
		for (const auto &e : list_dir(backups)) if (e.dir && e.name.compare(0, 7, "before-") == 0) old.push_back(e.name);
		std::sort(old.begin(), old.end());
		for (size_t i = 0; i + size_t(std::max(1, o_.save_backups)) < old.size(); ++i) remove_tree(join(backups, old[i]));
	}
	// Bootstrap files in the install root (the launcher Steam starts, and on
	// the Mac this helper). Each is downloaded, checked, self-tested when it
	// is a program, then renamed into place. A running Windows .exe is first
	// renamed to <name>.old.
	void update_boot(const Manifest &m) {
		for (const auto &f : m.boot) {
			std::string target = join(o_.root, native_rel(f.path)), sha;
			if (sha256_file(target, sha) && sha == f.sha) continue;
			uint64_t size = 0;
			std::string blob = join(cache_dir(), f.sha);
			if (!(file_size(blob, size) && size == f.size) && !fetch_file(f, now_ms() + 30000, nullptr)) {
				log("Launcher file " + f.path + " not updated (download failed).");
				continue;
			}
			std::string staged = staged_name(target);
			remove_file(staged);
			if (!link_or_copy(blob, staged) || !sha256_file(staged, sha) || sha != f.sha) { remove_file(staged); log("Launcher file " + f.path + " not updated (copy failed)."); continue; }
			set_mode(staged, f.mode);
			bool is_self = same_file_name(target, o_.self_path);
			if ((is_self || f.mode == 0755) && o_.self_test && !o_.self_test(staged)) {
				log("REJECTED the new " + f.path + ": its self-test failed.");
				remove_file(staged);
				continue;
			}
#ifdef _WIN32
			if (is_self) {
				std::string old = target.substr(0, target.size() - 4) + ".old.exe";
				remove_file(old);
				if (!rename_replace(target, old)) { log("Cannot move the running " + f.path + " aside."); remove_file(staged); continue; }
				if (!rename_replace(staged, target)) { rename_replace(old, target); log("Cannot place the new " + f.path + "."); remove_file(staged); continue; }
				log("Updated launcher file " + f.path + " (takes effect next start).");
				continue;
			}
#endif
			if (!rename_replace(staged, target)) { remove_file(staged); log("Cannot place the new " + f.path + "."); continue; }
			log("Updated launcher file " + f.path + ".");
			remove_file(blob);
		}
	}
	// <name>.new, before the extension on Windows (BarSteakLaunch.new.exe).
	static std::string staged_name(const std::string &target) {
#ifdef _WIN32
		size_t dot = target.find_last_of('.'), cut = target.find_last_of("/\\");
		if (dot != std::string::npos && (cut == std::string::npos || dot > cut)) return target.substr(0, dot) + ".new" + target.substr(dot);
#endif
		return target + ".new";
	}
	static bool same_file_name(const std::string &a, const std::string &b) {
		if (a.size() != b.size() || b.empty()) return false;
		for (size_t i = 0; i < a.size(); ++i) {
			char x = a[i], y = b[i];
			if (x == '/' || x == '\\') x = SEP;
			if (y == '/' || y == '\\') y = SEP;
#ifdef _WIN32
			x = char(tolower((unsigned char)x)); y = char(tolower((unsigned char)y));
#endif
			if (x != y) return false;
		}
		return true;
	}

	// update/progress for the game's title screen (see the top of this file).
	// Plain temporary file + rename, no fsync: it is only a display hint.
	std::string progress_path() const { return join(update_dir(), "progress"); }
	void progress_begin(const Manifest &m, const char *phase, uint64_t total) {
		progress_version_ = m.version; progress_serial_ = m.serial; progress_phase_ = phase;
		progress_total_ = total; progress_done_ = 0; progress_written_ms_ = 0;
		progress_write(true);
	}
	void progress_add(uint64_t n) { progress_done_ += n; progress_write(false); }
	void progress_write(bool now) {
		if (!progress_serial_) return;
		int64_t t = now_ms();
		if (!now && t - progress_written_ms_ < 1000) return;
		progress_written_ms_ = t;
		std::ostringstream o;
		o << "version " << progress_version_ << "\nserial " << progress_serial_ << "\nphase " << progress_phase_
		  << "\ndone " << std::min(progress_done_, progress_total_) << "\ntotal " << progress_total_
		  << "\nupdated " << uint64_t(time(nullptr)) << "\n";
		std::string p = progress_path(), tmp = p + ".tmp";
		FILE *f = open_file(tmp, "wb");
		if (!f) return;
		std::string text = o.str();
		bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
		ok = fclose(f) == 0 && ok;
		if (!ok || !rename_replace(tmp, p)) remove_file(tmp);
	}
	void progress_end() { progress_serial_ = 0; remove_file(progress_path()); }
	struct ProgressScope {
		Updater &u;
		~ProgressScope() { u.progress_end(); }
	};

	std::string base_;
	bool rejected_ = false;
	std::string progress_version_, progress_phase_;
	uint64_t progress_serial_ = 0, progress_total_ = 0, progress_done_ = 0;
	int64_t progress_written_ms_ = 0;
};

// For --self-test: the crypto in this build works and which key it trusts.
inline bool self_test_ok() {
	static const char *pub = "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a";
	static const char *sig = "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b";
	uint8_t p[32], s[64];
	if (!bs_crypto::unhex(pub, p, 32) || !bs_crypto::unhex(sig, s, 64)) return false;
	if (!bs_crypto::ed25519_verify(s, "", 0, p)) return false;
	s[10] ^= 1;
	if (bs_crypto::ed25519_verify(s, "", 0, p)) return false;
	bs_crypto::Sha256 h; h.update("abc", 3); uint8_t d[32]; h.finish(d);
	return bs_crypto::hex(d, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
}
inline std::string self_test_line() { return std::string(MARKER_SELF_TEST) + " " + BARSTEAK_UPDATE_KEY_ID; }

} // namespace bsu
