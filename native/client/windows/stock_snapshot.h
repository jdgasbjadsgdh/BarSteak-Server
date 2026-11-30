// BarSteak's copy of StarBreak's original textures (USER-REQUESTED 2026-11-10:
// "just force them to use default textures"). A texture pack replaces files
// in the game's data\texture folder; BarSteak keeps its own copy of the
// original set (stock_textures.h) in <BarSteak folder>\stock-textures and the
// module reads a world's art from there in BarSteak sessions (SINGLEPLAYER
// and MULTIPLAYER; official PLAY keeps the game's files; barsteak_client.cpp,
// stock redirect). The copy is made only from the player's own install and only of
// files that match the original SHA-256; the game folder is never written.
// Off unless barsteak.ini says stock_textures=1 (paused 2026-11-10).
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include "../stock_textures.h"
#include "../updater/bs_crypto.h"

namespace stock_snapshot {

struct Result {
	bool complete = false;            // every original file is in the snapshot
	int copied = 0;                   // files copied this time
	std::vector<std::string> changed; // in the game folder, but not the original
	std::vector<std::string> missing; // not in the game folder at all
};

inline std::wstring widen(const char *s) {
	std::wstring out;
	for (; *s; ++s) out += wchar_t(static_cast<unsigned char>(*s)); // the names are ASCII
	return out;
}

inline bool file_size(const std::wstring &path, uint64_t &size) {
	WIN32_FILE_ATTRIBUTE_DATA data;
	if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) || (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
	size = (uint64_t(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
	return true;
}

// Reads the whole file and checks its SHA-256; true when it is the original.
inline bool read_original(const std::wstring &path, const stock_textures::File &file, std::string &bytes) {
	uint64_t size = 0;
	if (!file_size(path, size) || size != file.size) return false;
	HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE) return false;
	bytes.resize(size_t(size));
	DWORD got = 0; size_t at = 0; bool ok = true;
	while (at < bytes.size()) {
		DWORD want = DWORD(std::min<size_t>(bytes.size() - at, 1u << 20));
		if (!ReadFile(h, &bytes[at], want, &got, nullptr) || got == 0) { ok = false; break; }
		at += got;
	}
	CloseHandle(h);
	if (!ok) return false;
	bs_crypto::Sha256 sha;
	sha.update(bytes.data(), bytes.size());
	uint8_t digest[32];
	sha.finish(digest);
	return bs_crypto::hex(digest, 32) == file.sha256;
}

inline bool write_file(const std::wstring &path, const std::string &bytes) {
	std::wstring temporary = path + L".tmp";
	HANDLE h = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE) return false;
	DWORD wrote = 0; size_t at = 0; bool ok = true;
	while (at < bytes.size()) {
		DWORD want = DWORD(std::min<size_t>(bytes.size() - at, 1u << 20));
		if (!WriteFile(h, bytes.data() + at, want, &wrote, nullptr) || wrote == 0) { ok = false; break; }
		at += wrote;
	}
	ok = FlushFileBuffers(h) && ok;
	CloseHandle(h);
	if (ok && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
	DeleteFileW(temporary.c_str());
	return false;
}

// Whether the snapshot holds every original file (by name and size; each was
// checked by SHA-256 when it was copied).
inline bool is_complete(const std::wstring &snapshot) {
	for (const auto &file : stock_textures::files) {
		uint64_t size = 0;
		if (!file_size(snapshot + L"\\" + widen(file.name), size) || size != file.size) return false;
	}
	return true;
}

// Copies every original file the snapshot lacks from the game's data\texture
// folder (game_textures), when the game's copy is the original.
inline Result ensure(const std::wstring &game_textures, const std::wstring &snapshot) {
	Result result;
	CreateDirectoryW(snapshot.c_str(), nullptr);
	std::string bytes;
	bool all = true;
	for (const auto &file : stock_textures::files) {
		std::wstring name = widen(file.name), target = snapshot + L"\\" + name;
		uint64_t size = 0;
		if (file_size(target, size) && size == file.size) continue;
		std::wstring source = game_textures + L"\\" + name;
		if (!file_size(source, size)) { result.missing.push_back(file.name); all = false; continue; }
		if (!read_original(source, file, bytes)) { result.changed.push_back(file.name); all = false; continue; }
		if (write_file(target, bytes)) ++result.copied;
		else all = false;
	}
	result.complete = all && is_complete(snapshot);
	return result;
}

} // namespace stock_snapshot
