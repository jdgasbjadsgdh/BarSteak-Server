// Files, zip archives, time, OS, Engine, printing, error macros and
// PackedByteArray byte helpers for the standalone (no-Godot) build.

#include <bs_compat/engine.hpp>

#include <zlib.h>

#include <chrono>
#include <cerrno>
#include <ctime>
#include <dirent.h>
#include <mutex>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <mach/mach.h>
#endif

extern char **environ;

namespace bs::compat {
namespace {
std::string &project() {
	static std::string dir = ".";
	return dir;
}
std::string &user() {
	static std::string dir = "./user";
	return dir;
}
std::vector<std::string> &cmdline() {
	static std::vector<std::string> args;
	return args;
}
} // namespace

void set_project_dir(const std::string &p_dir) { project() = p_dir; }
void set_user_dir(const std::string &p_dir) { user() = p_dir; }
const std::string &project_dir() { return project(); }
void set_cmdline(int argc, char **argv) {
	cmdline().clear();
	for (int i = 1; i < argc; ++i) cmdline().push_back(argv[i]);
}
const std::vector<std::string> &cmdline_args() { return cmdline(); }

std::string globalize(const godot::String &p_path) {
	std::string p = p_path.bs_utf8();
	if (p.rfind("res://", 0) == 0) return project() + "/" + p.substr(6);
	if (p.rfind("user://", 0) == 0) return user() + "/" + p.substr(7);
	return p;
}
} // namespace bs::compat

namespace godot {

// ---- error macros (declared by godot-cpp's error_macros.hpp) -------------------------
void _err_print_error(const char *p_function, const char *p_file, int p_line, const char *p_error, bool, bool p_is_warning) {
	std::fprintf(stderr, "%s: %s\n   at: %s (%s:%d)\n", p_is_warning ? "WARNING" : "ERROR", p_error, p_function, p_file, p_line);
}
void _err_print_error(const char *p_function, const char *p_file, int p_line, const String &p_error, bool p_editor_notify, bool p_is_warning) {
	_err_print_error(p_function, p_file, p_line, p_error.bs_utf8().c_str(), p_editor_notify, p_is_warning);
}
void _err_print_error(const char *p_function, const char *p_file, int p_line, const char *p_error, const char *p_message, bool p_editor_notify, bool p_is_warning) {
	std::string text = p_message && *p_message ? std::string(p_error) + ": " + p_message : std::string(p_error);
	_err_print_error(p_function, p_file, p_line, text.c_str(), p_editor_notify, p_is_warning);
}
void _err_print_error(const char *p_function, const char *p_file, int p_line, const String &p_error, const char *p_message, bool p_editor_notify, bool p_is_warning) {
	_err_print_error(p_function, p_file, p_line, p_error.bs_utf8().c_str(), p_message, p_editor_notify, p_is_warning);
}
void _err_print_error(const char *p_function, const char *p_file, int p_line, const char *p_error, const String &p_message, bool p_editor_notify, bool p_is_warning) {
	_err_print_error(p_function, p_file, p_line, p_error, p_message.bs_utf8().c_str(), p_editor_notify, p_is_warning);
}
void _err_print_error(const char *p_function, const char *p_file, int p_line, const String &p_error, const String &p_message, bool p_editor_notify, bool p_is_warning) {
	_err_print_error(p_function, p_file, p_line, p_error.bs_utf8().c_str(), p_message.bs_utf8().c_str(), p_editor_notify, p_is_warning);
}
void _err_print_index_error(const char *p_function, const char *p_file, int p_line, int64_t p_index, int64_t p_size, const char *p_index_str, const char *p_size_str, const char *p_message, bool p_editor_notify, bool) {
	std::string text = "Index " + std::string(p_index_str) + " = " + std::to_string(p_index) + " is out of bounds (" + p_size_str + " = " + std::to_string(p_size) + ").";
	_err_print_error(p_function, p_file, p_line, text.c_str(), p_message, p_editor_notify, false);
}
void _err_print_index_error(const char *p_function, const char *p_file, int p_line, int64_t p_index, int64_t p_size, const char *p_index_str, const char *p_size_str, const String &p_message, bool p_editor_notify, bool p_fatal) {
	_err_print_index_error(p_function, p_file, p_line, p_index, p_size, p_index_str, p_size_str, p_message.bs_utf8().c_str(), p_editor_notify, p_fatal);
}
void _err_flush_stdout() { std::fflush(stdout); }

void UtilityFunctions::line(FILE *p_to, const String &p_text) {
	static std::mutex lock;
	std::string text = p_text.bs_utf8();
	std::lock_guard<std::mutex> held(lock);
	std::fwrite(text.data(), 1, text.size(), p_to);
	std::fputc('\n', p_to);
	if (p_to == stdout) std::fflush(stdout);
}

Variant UtilityFunctions::str_to_var(const String &p_string) { return JSON::parse_string(p_string); }
String UtilityFunctions::var_to_str(const Variant &p_variable) { return p_variable.stringify(); }

// ---- PackedByteArray ---------------------------------------------------------------
String PackedByteArray::get_string_from_utf8() const { return String::utf8(reinterpret_cast<const char *>(ptr()), size()); }
String PackedByteArray::get_string_from_ascii() const {
	std::u32string s;
	for (uint8_t b : r()) {
		if (!b) break;
		s += char32_t(b);
	}
	return String(std::move(s));
}
String PackedByteArray::hex_encode() const {
	static const char digits[] = "0123456789abcdef";
	std::string out;
	for (uint8_t b : r()) {
		out += digits[b >> 4];
		out += digits[b & 15];
	}
	return String(out.c_str());
}

namespace {
template <typename T>
T load(const std::vector<uint8_t> &v, int64_t at) {
	T out{};
	if (at >= 0 && size_t(at) + sizeof(T) <= v.size()) std::memcpy(&out, v.data() + at, sizeof(T)); // little-endian hosts only
	return out;
}
template <typename T>
void store(std::vector<uint8_t> &v, int64_t at, T value) {
	if (at >= 0 && size_t(at) + sizeof(T) <= v.size()) std::memcpy(v.data() + at, &value, sizeof(T));
}
} // namespace
int64_t PackedByteArray::decode_u8(int64_t o) const { return load<uint8_t>(r(), o); }
int64_t PackedByteArray::decode_s8(int64_t o) const { return load<int8_t>(r(), o); }
int64_t PackedByteArray::decode_u16(int64_t o) const { return load<uint16_t>(r(), o); }
int64_t PackedByteArray::decode_s16(int64_t o) const { return load<int16_t>(r(), o); }
int64_t PackedByteArray::decode_u32(int64_t o) const { return load<uint32_t>(r(), o); }
int64_t PackedByteArray::decode_s32(int64_t o) const { return load<int32_t>(r(), o); }
int64_t PackedByteArray::decode_u64(int64_t o) const { return int64_t(load<uint64_t>(r(), o)); }
int64_t PackedByteArray::decode_s64(int64_t o) const { return load<int64_t>(r(), o); }
double PackedByteArray::decode_float(int64_t o) const { return load<float>(r(), o); }
double PackedByteArray::decode_double(int64_t o) const { return load<double>(r(), o); }
void PackedByteArray::encode_u8(int64_t o, int64_t v) { store(w(), o, uint8_t(v)); }
void PackedByteArray::encode_s8(int64_t o, int64_t v) { store(w(), o, int8_t(v)); }
void PackedByteArray::encode_u16(int64_t o, int64_t v) { store(w(), o, uint16_t(v)); }
void PackedByteArray::encode_s16(int64_t o, int64_t v) { store(w(), o, int16_t(v)); }
void PackedByteArray::encode_u32(int64_t o, int64_t v) { store(w(), o, uint32_t(v)); }
void PackedByteArray::encode_s32(int64_t o, int64_t v) { store(w(), o, int32_t(v)); }
void PackedByteArray::encode_u64(int64_t o, int64_t v) { store(w(), o, uint64_t(v)); }
void PackedByteArray::encode_s64(int64_t o, int64_t v) { store(w(), o, int64_t(v)); }
void PackedByteArray::encode_float(int64_t o, double v) { store(w(), o, float(v)); }
void PackedByteArray::encode_double(int64_t o, double v) { store(w(), o, v); }

namespace {
// window bits: 15 zlib (Godot DEFLATE is a zlib stream), 31 gzip, -15 raw
int window_for(int64_t mode) { return mode == FileAccess::COMPRESSION_GZIP ? 15 + 16 : 15; }

bool inflate_all(const uint8_t *in, size_t n, int window, std::vector<uint8_t> &out, size_t limit) {
	z_stream z{};
	if (inflateInit2(&z, window) != Z_OK) return false;
	z.next_in = const_cast<Bytef *>(in);
	z.avail_in = uInt(n);
	std::vector<uint8_t> chunk(1 << 16);
	int status = Z_OK;
	while (status == Z_OK) {
		z.next_out = chunk.data();
		z.avail_out = uInt(chunk.size());
		status = inflate(&z, Z_NO_FLUSH);
		if (status != Z_OK && status != Z_STREAM_END) break;
		out.insert(out.end(), chunk.data(), chunk.data() + (chunk.size() - z.avail_out));
		if (limit && out.size() > limit) {
			status = Z_BUF_ERROR;
			break;
		}
	}
	inflateEnd(&z);
	return status == Z_STREAM_END;
}
} // namespace

PackedByteArray PackedByteArray::compress(int64_t p_mode) const {
	if (p_mode != FileAccess::COMPRESSION_DEFLATE && p_mode != FileAccess::COMPRESSION_GZIP) return PackedByteArray();
	z_stream z{};
	if (deflateInit2(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, window_for(p_mode), 8, Z_DEFAULT_STRATEGY) != Z_OK) return PackedByteArray();
	std::vector<uint8_t> out(deflateBound(&z, uLong(size())) + 32);
	z.next_in = const_cast<Bytef *>(ptr());
	z.avail_in = uInt(size());
	z.next_out = out.data();
	z.avail_out = uInt(out.size());
	deflate(&z, Z_FINISH);
	out.resize(z.total_out);
	deflateEnd(&z);
	return PackedByteArray(std::move(out));
}

PackedByteArray PackedByteArray::decompress(int64_t p_buffer_size, int64_t p_mode) const {
	std::vector<uint8_t> out;
	if (!inflate_all(ptr(), size_t(size()), window_for(p_mode), out, size_t(std::max<int64_t>(0, p_buffer_size)))) return PackedByteArray();
	out.resize(size_t(std::max<int64_t>(0, p_buffer_size)));
	return PackedByteArray(std::move(out));
}

PackedByteArray PackedByteArray::decompress_dynamic(int64_t p_max_output_size, int64_t p_mode) const {
	std::vector<uint8_t> out;
	if (!inflate_all(ptr(), size_t(size()), window_for(p_mode), out, p_max_output_size < 0 ? 0 : size_t(p_max_output_size))) return PackedByteArray();
	return PackedByteArray(std::move(out));
}

// ---- FileAccess / DirAccess ------------------------------------------------------------
Error &FileAccess::last_error() {
	static thread_local Error error = OK;
	return error;
}

FileAccess::~FileAccess() { close(); }

Ref<FileAccess> FileAccess::open(const String &p_path, ModeFlags p_flags) {
	const char *mode = p_flags == READ ? "rb" : p_flags == WRITE ? "wb" : p_flags == READ_WRITE ? "r+b" : "w+b";
	FILE *f = std::fopen(bs::compat::globalize(p_path).c_str(), mode);
	if (!f) {
		last_error() = errno == ENOENT ? ERR_FILE_NOT_FOUND : ERR_FILE_CANT_OPEN;
		return Ref<FileAccess>();
	}
	last_error() = OK;
	Ref<FileAccess> out;
	out.instantiate();
	out->file = f;
	return out;
}

PackedByteArray FileAccess::get_file_as_bytes(const String &p_path) {
	FILE *f = std::fopen(bs::compat::globalize(p_path).c_str(), "rb");
	if (!f) {
		last_error() = ERR_FILE_CANT_OPEN;
		return PackedByteArray();
	}
	std::vector<uint8_t> out;
	std::fseek(f, 0, SEEK_END);
	long n = std::ftell(f);
	std::fseek(f, 0, SEEK_SET);
	if (n > 0) {
		out.resize(size_t(n));
		out.resize(std::fread(out.data(), 1, size_t(n), f));
	}
	std::fclose(f);
	last_error() = OK;
	return PackedByteArray(std::move(out));
}

String FileAccess::get_file_as_string(const String &p_path) { return get_file_as_bytes(p_path).get_string_from_utf8(); }

bool FileAccess::file_exists(const String &p_path) {
	struct stat st;
	return ::stat(bs::compat::globalize(p_path).c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

uint64_t FileAccess::get_modified_time(const String &p_file) {
	struct stat st;
	return ::stat(bs::compat::globalize(p_file).c_str(), &st) == 0 ? uint64_t(st.st_mtime) : 0;
}

void FileAccess::close() {
	if (file) std::fclose(file);
	file = nullptr;
}
void FileAccess::flush() {
	if (file) std::fflush(file);
}
uint64_t FileAccess::get_length() const {
	if (!file) return 0;
	long at = std::ftell(file);
	std::fseek(file, 0, SEEK_END);
	long n = std::ftell(file);
	std::fseek(file, at, SEEK_SET);
	return uint64_t(n);
}
uint64_t FileAccess::get_position() const { return file ? uint64_t(std::ftell(file)) : 0; }
void FileAccess::seek(uint64_t p_position) {
	if (file) std::fseek(file, long(p_position), SEEK_SET);
	eof = false;
}
void FileAccess::seek_end(int64_t p_position) {
	if (file) std::fseek(file, long(p_position), SEEK_END);
	eof = false;
}
PackedByteArray FileAccess::get_buffer(int64_t p_length) {
	std::vector<uint8_t> out(size_t(std::max<int64_t>(0, p_length)));
	size_t got = file && !out.empty() ? std::fread(out.data(), 1, out.size(), file) : 0;
	if (got < out.size()) eof = true;
	out.resize(got);
	return PackedByteArray(std::move(out));
}
String FileAccess::get_as_text(bool p_skip_cr) {
	seek(0);
	String s = get_buffer(int64_t(get_length())).get_string_from_utf8();
	return p_skip_cr ? s.replace("\r", "") : s;
}
String FileAccess::get_line() {
	std::string line;
	int c;
	while (file && (c = std::fgetc(file)) != EOF) {
		if (c == '\n') return String::bs_from_utf8(line);
		if (c != '\r') line += char(c);
	}
	eof = true;
	return String::bs_from_utf8(line);
}
uint8_t FileAccess::get_8() { return uint8_t(get_buffer(1).decode_u8(0)); }
uint16_t FileAccess::get_16() { return uint16_t(get_buffer(2).decode_u16(0)); }
uint32_t FileAccess::get_32() { return uint32_t(get_buffer(4).decode_u32(0)); }
uint64_t FileAccess::get_64() { return uint64_t(get_buffer(8).decode_u64(0)); }
bool FileAccess::store_buffer(const PackedByteArray &p_buffer) {
	return file && std::fwrite(p_buffer.ptr(), 1, size_t(p_buffer.size()), file) == size_t(p_buffer.size());
}
bool FileAccess::store_string(const String &p_string) { return store_buffer(p_string.to_utf8_buffer()); }
bool FileAccess::store_line(const String &p_line) { return store_string(p_line + "\n"); }
bool FileAccess::store_8(uint8_t v) { return file && std::fwrite(&v, 1, 1, file) == 1; }
bool FileAccess::store_16(uint16_t v) { return file && std::fwrite(&v, 2, 1, file) == 1; }
bool FileAccess::store_32(uint32_t v) { return file && std::fwrite(&v, 4, 1, file) == 1; }
bool FileAccess::store_64(uint64_t v) { return file && std::fwrite(&v, 8, 1, file) == 1; }

namespace {
PackedStringArray list_dir(const String &p_path, bool p_dirs) {
	PackedStringArray out;
	std::vector<std::string> names;
	std::string root = bs::compat::globalize(p_path);
	DIR *dir = opendir(root.c_str());
	if (!dir) return out;
	while (dirent *e = readdir(dir)) {
		std::string name = e->d_name;
		if (name == "." || name == "..") continue;
		struct stat st;
		if (::stat((root + "/" + name).c_str(), &st) != 0) continue;
		if (S_ISDIR(st.st_mode) == p_dirs) names.push_back(name);
	}
	closedir(dir);
	std::sort(names.begin(), names.end());
	for (const auto &n : names) out.push_back(String::bs_from_utf8(n));
	return out;
}
} // namespace

PackedStringArray DirAccess::get_files_at(const String &p_path) { return list_dir(p_path, false); }
PackedStringArray DirAccess::get_directories_at(const String &p_path) { return list_dir(p_path, true); }
bool DirAccess::dir_exists_absolute(const String &p_path) {
	struct stat st;
	return ::stat(bs::compat::globalize(p_path).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
Error DirAccess::make_dir_absolute(const String &p_path) {
	return ::mkdir(bs::compat::globalize(p_path).c_str(), 0755) == 0 || errno == EEXIST ? OK : ERR_CANT_CREATE;
}
Error DirAccess::make_dir_recursive_absolute(const String &p_path) {
	std::string path = bs::compat::globalize(p_path);
	for (size_t at = 1; at <= path.size(); ++at) {
		if (at == path.size() || path[at] == '/') {
			std::string part = path.substr(0, at);
			if (::mkdir(part.c_str(), 0755) != 0 && errno != EEXIST) return ERR_CANT_CREATE;
		}
	}
	return OK;
}
Error DirAccess::remove_absolute(const String &p_path) { return std::remove(bs::compat::globalize(p_path).c_str()) == 0 ? OK : FAILED; }
Error DirAccess::rename_absolute(const String &p_from, const String &p_to) {
	return std::rename(bs::compat::globalize(p_from).c_str(), bs::compat::globalize(p_to).c_str()) == 0 ? OK : FAILED;
}

// ---- ZIPReader: central-directory zip with stored/deflate entries ---------------------
namespace {
uint16_t u16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t *p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
} // namespace

Error ZIPReader::open(const String &p_path) {
	close();
	PackedByteArray bytes = FileAccess::get_file_as_bytes(p_path);
	if (bytes.is_empty()) return ERR_FILE_CANT_OPEN;
	archive = bytes.bs_vector();
	const uint8_t *z = archive.data();
	size_t n = archive.size();
	if (n < 22) return ERR_FILE_CORRUPT;
	size_t eocd = std::string::npos;
	for (size_t i = n - 22 + 1; i-- > 0 && n - i <= 22 + 65535;)
		if (u32(z + i) == 0x06054b50) {
			eocd = i;
			break;
		}
	if (eocd == std::string::npos) return ERR_FILE_CORRUPT;
	uint16_t count = u16(z + eocd + 10);
	size_t at = u32(z + eocd + 16);
	for (uint16_t k = 0; k < count; ++k) {
		if (at + 46 > n || u32(z + at) != 0x02014b50) return ERR_FILE_CORRUPT;
		Entry e;
		e.method = u16(z + at + 10);
		e.compressed = u32(z + at + 20);
		e.size = u32(z + at + 24);
		uint16_t name_len = u16(z + at + 28), extra = u16(z + at + 30), comment = u16(z + at + 32);
		e.offset = u32(z + at + 42);
		if (at + 46 + name_len > n) return ERR_FILE_CORRUPT;
		std::string name(reinterpret_cast<const char *>(z + at + 46), name_len);
		entries[name] = e;
		order.push_back(name);
		at += 46 + name_len + extra + comment;
	}
	return OK;
}

Error ZIPReader::close() {
	archive.clear();
	entries.clear();
	order.clear();
	return OK;
}

PackedStringArray ZIPReader::get_files() {
	PackedStringArray out;
	for (const auto &name : order) out.push_back(String::bs_from_utf8(name));
	return out;
}

bool ZIPReader::file_exists(const String &p_path, bool p_case_sensitive) {
	std::string name = p_path.bs_utf8();
	if (p_case_sensitive) return entries.count(name) > 0;
	String lower = p_path.to_lower();
	for (const auto &e : entries)
		if (String::bs_from_utf8(e.first).to_lower() == lower) return true;
	return false;
}

PackedByteArray ZIPReader::read_file(const String &p_path, bool p_case_sensitive) {
	std::string name = p_path.bs_utf8();
	auto found = entries.find(name);
	if (found == entries.end() && !p_case_sensitive) {
		String lower = p_path.to_lower();
		for (auto it = entries.begin(); it != entries.end(); ++it)
			if (String::bs_from_utf8(it->first).to_lower() == lower) found = it;
	}
	if (found == entries.end()) return PackedByteArray();
	const Entry &e = found->second;
	const uint8_t *z = archive.data();
	if (size_t(e.offset) + 30 > archive.size() || u32(z + e.offset) != 0x04034b50) return PackedByteArray();
	size_t data = size_t(e.offset) + 30 + u16(z + e.offset + 26) + u16(z + e.offset + 28);
	if (data + e.compressed > archive.size()) return PackedByteArray();
	if (e.method == 0) return PackedByteArray(std::vector<uint8_t>(z + data, z + data + e.compressed));
	if (e.method != 8) return PackedByteArray();
	std::vector<uint8_t> out;
	out.reserve(e.size);
	if (!inflate_all(z + data, e.compressed, -15, out, 0)) return PackedByteArray();
	return PackedByteArray(std::move(out));
}

// ---- Time, OS, Engine ------------------------------------------------------------------
namespace {
const auto started = std::chrono::steady_clock::now();
}

Time *Time::get_singleton() {
	static Time time;
	return &time;
}
uint64_t Time::get_ticks_msec() const { return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count()); }
uint64_t Time::get_ticks_usec() const { return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count()); }
double Time::get_unix_time_from_system() const {
	return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
namespace {
std::tm now_tm(bool utc) {
	std::time_t t = std::time(nullptr);
	std::tm out{};
	if (utc) gmtime_r(&t, &out);
	else localtime_r(&t, &out);
	return out;
}
String format_tm(const char *fmt, bool utc) {
	std::tm t = now_tm(utc);
	char buffer[64];
	std::strftime(buffer, sizeof buffer, fmt, &t);
	return String(buffer);
}
} // namespace
String Time::get_datetime_string_from_system(bool p_utc, bool p_use_space) const {
	return format_tm(p_use_space ? "%Y-%m-%d %H:%M:%S" : "%Y-%m-%dT%H:%M:%S", p_utc);
}
String Time::get_date_string_from_system(bool p_utc) const { return format_tm("%Y-%m-%d", p_utc); }
String Time::get_time_string_from_system(bool p_utc) const { return format_tm("%H:%M:%S", p_utc); }
Dictionary Time::get_datetime_dict_from_system(bool p_utc) const {
	std::tm t = now_tm(p_utc);
	Dictionary d;
	d["year"] = int64_t(t.tm_year + 1900);
	d["month"] = int64_t(t.tm_mon + 1);
	d["day"] = int64_t(t.tm_mday);
	d["weekday"] = int64_t(t.tm_wday);
	d["hour"] = int64_t(t.tm_hour);
	d["minute"] = int64_t(t.tm_min);
	d["second"] = int64_t(t.tm_sec);
	d["dst"] = t.tm_isdst > 0;
	return d;
}

OS *OS::get_singleton() {
	static OS os;
	return &os;
}
String OS::get_environment(const String &p_variable) const {
	const char *v = std::getenv(p_variable.bs_utf8().c_str());
	return v ? String::bs_from_utf8(v) : String();
}
bool OS::has_environment(const String &p_variable) const { return std::getenv(p_variable.bs_utf8().c_str()) != nullptr; }
void OS::set_environment(const String &p_variable, const String &p_value) const { ::setenv(p_variable.bs_utf8().c_str(), p_value.bs_utf8().c_str(), 1); }
PackedStringArray OS::get_cmdline_args() {
	// Godot's split: arguments before "--" are engine args, after are user args.
	PackedStringArray out;
	for (const auto &a : bs::compat::cmdline_args()) {
		if (a == "--") break;
		out.push_back(String::bs_from_utf8(a));
	}
	return out;
}
PackedStringArray OS::get_cmdline_user_args() {
	PackedStringArray out;
	bool user = false;
	for (const auto &a : bs::compat::cmdline_args()) {
		if (user) out.push_back(String::bs_from_utf8(a));
		else if (a == "--") user = true;
	}
	return out;
}
int32_t OS::get_process_id() const { return int32_t(::getpid()); }
String OS::get_name() const {
#if defined(__APPLE__)
	return "macOS";
#else
	return "Linux";
#endif
}
String OS::get_executable_path() const {
	char buffer[4096] = {};
#if defined(__APPLE__)
	uint32_t size = sizeof buffer;
	if (_NSGetExecutablePath(buffer, &size) != 0) return String();
#else
	ssize_t n = ::readlink("/proc/self/exe", buffer, sizeof buffer - 1);
	if (n <= 0) return String();
#endif
	return String::bs_from_utf8(buffer);
}
void OS::delay_msec(int32_t p_msec) const { std::this_thread::sleep_for(std::chrono::milliseconds(p_msec)); }
void OS::delay_usec(int32_t p_usec) const { std::this_thread::sleep_for(std::chrono::microseconds(p_usec)); }
uint64_t OS::get_static_memory_usage() const {
#if defined(__APPLE__)
	mach_task_basic_info info;
	mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
	if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) return info.resident_size;
	return 0;
#else
	long pages = 0, resident = 0;
	if (FILE *f = std::fopen("/proc/self/statm", "r")) {
		if (std::fscanf(f, "%ld %ld", &pages, &resident) != 2) resident = 0;
		std::fclose(f);
	}
	return uint64_t(resident) * uint64_t(::sysconf(_SC_PAGESIZE));
#endif
}
uint64_t OS::get_static_memory_peak_usage() const {
	rusage usage{};
	getrusage(RUSAGE_SELF, &usage);
#if defined(__APPLE__)
	return uint64_t(usage.ru_maxrss); // bytes on macOS
#else
	return uint64_t(usage.ru_maxrss) * 1024; // KiB on Linux
#endif
}
String OS::get_user_data_dir() const { return String::bs_from_utf8(bs::compat::globalize("user://")); }
int32_t OS::get_processor_count() const { return int32_t(std::max(1u, std::thread::hardware_concurrency())); }

Engine *Engine::get_singleton() {
	static Engine engine;
	return &engine;
}

} // namespace godot
