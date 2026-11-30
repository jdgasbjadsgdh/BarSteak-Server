#pragma once

// The small part of the engine API that the server's pure modules use, with
// plain POSIX/zlib underneath: ClassDB registration (no-ops: nothing calls
// script bindings standalone), UtilityFunctions printing, FileAccess /
// DirAccess / ZIPReader over the project folder, Time, OS, JSON, Engine.
//
// res:// and user:// resolve against bs::compat::set_project_dir /
// set_user_dir (like Godot's --path and user data dir).

#include "core.hpp"
#include "random.hpp"

#include <cstdio>
#include <map>
#include <string>

namespace bs::compat {
void set_project_dir(const std::string &p_dir); // what res:// maps to
void set_user_dir(const std::string &p_dir); // what user:// maps to
const std::string &project_dir();
std::string globalize(const godot::String &p_path);
// the process's command line, for OS::get_cmdline_args / _user_args
void set_cmdline(int argc, char **argv);
} // namespace bs::compat

namespace godot {

// ---- ClassDB / GDCLASS: registration is a no-op standalone ---------------------
struct MethodDefinition {
	const char *name = "";
};
template <typename... Args>
MethodDefinition D_METHOD(const char *p_name, Args...) {
	return MethodDefinition{ p_name };
}
inline MethodDefinition D_METHOD(const StringName &) { return MethodDefinition{}; }
#define DEFVAL(m_defval) (::godot::Variant(m_defval))

struct PropertyInfo {
	template <typename... Args>
	PropertyInfo(Args &&...) {}
};
struct MethodInfo {
	template <typename... Args>
	MethodInfo(Args &&...) {}
};

class ClassDB {
public:
	template <typename M, typename... Args>
	static void bind_method(const MethodDefinition &, M, Args &&...) {}
	template <typename M, typename... Args>
	static void bind_static_method(const StringName &, const MethodDefinition &, M, Args &&...) {}
	template <typename M>
	static void bind_vararg_method(uint32_t, const StringName &, M, const MethodInfo & = MethodInfo(), ...) {}
	template <typename T, bool = false>
	static void register_class(bool = false) {}
	template <typename T>
	static void register_abstract_class() {}
	template <typename T>
	static void register_runtime_class() {}
	static void add_property(const StringName &, const PropertyInfo &, const StringName &, const StringName &, int = -1) {}
	static void add_signal(const StringName &, const MethodInfo &) {}
	static void bind_integer_constant(const StringName &, const StringName &, const StringName &, int64_t, bool = false) {}
};

#define GDCLASS(m_class, m_inherits)                                                                       \
public:                                                                                                    \
	using self_type = m_class;                                                                             \
	using parent_type = m_inherits;                                                                        \
	static const char *get_class_static() { return #m_class; }                                             \
	::godot::String get_class() const override { return #m_class; }                                       \
	bool is_class(const ::godot::String &p_class) const override {                                         \
		return p_class == #m_class || m_inherits::is_class(p_class);                                       \
	}                                                                                                      \
                                                                                                           \
private:
#define ADD_PROPERTY(m_property, m_setter, m_getter)
#define ADD_SIGNAL(m_signal)
#define BIND_ENUM_CONSTANT(m_constant)
#define BIND_CONSTANT(m_constant)

// ---- printing -----------------------------------------------------------------
class UtilityFunctions {
	static void line(FILE *p_to, const String &p_text);
	template <typename... Args>
	static String concat(const Args &...p_args) {
		String out;
		((out += Variant(p_args).stringify()), ...);
		return out;
	}

public:
	template <typename... Args>
	static void print(const Args &...p_args) { line(stdout, concat(p_args...)); }
	template <typename... Args>
	static void print_verbose(const Args &...) {}
	template <typename... Args>
	static void print_rich(const Args &...p_args) { line(stdout, concat(p_args...)); }
	template <typename... Args>
	static void printerr(const Args &...p_args) { line(stderr, concat(p_args...)); }
	template <typename... Args>
	static void prints(const Args &...p_args) {
		String out;
		bool first = true;
		((out += (first ? String() : String(" ")) + Variant(p_args).stringify(), first = false), ...);
		line(stdout, out);
	}
	template <typename... Args>
	static void push_error(const Args &...p_args) { line(stderr, "ERROR: " + concat(p_args...)); }
	template <typename... Args>
	static void push_warning(const Args &...p_args) { line(stderr, "WARNING: " + concat(p_args...)); }
	template <typename... Args>
	static String str(const Args &...p_args) { return concat(p_args...); }
	static bool is_instance_valid(const Variant &p_instance) { return p_instance.get_type() == Variant::OBJECT && p_instance.operator Object *() != nullptr; }
	static double snappedf(double p_x, double p_step) { return p_step != 0 ? Math::floor(p_x / p_step + 0.5) * p_step : p_x; }
	static int64_t snappedi(double p_x, int64_t p_step) { return p_step != 0 ? int64_t(Math::floor(p_x / double(p_step) + 0.5)) * p_step : int64_t(p_x); }
	static double clampf(double p_value, double p_min, double p_max) { return p_value < p_min ? p_min : (p_value > p_max ? p_max : p_value); }
	static int64_t clampi(int64_t p_value, int64_t p_min, int64_t p_max) { return p_value < p_min ? p_min : (p_value > p_max ? p_max : p_value); }
	static double absf(double p_x) { return std::fabs(p_x); }
	static int64_t absi(int64_t p_x) { return p_x < 0 ? -p_x : p_x; }
	static double floorf(double p_x) { return std::floor(p_x); }
	static double ceilf(double p_x) { return std::ceil(p_x); }
	static double roundf(double p_x) { return std::round(p_x); }
	static int64_t roundi(double p_x) { return int64_t(std::round(p_x)); }
	static int64_t floori(double p_x) { return int64_t(std::floor(p_x)); }
	static int64_t ceili(double p_x) { return int64_t(std::ceil(p_x)); }
	// Godot's is_same: identity for containers/objects, equality for values
	static bool is_same(const Variant &p_a, const Variant &p_b) {
		if (p_a.get_type() != p_b.get_type()) return false;
		if (const Dictionary *d = p_a.bs_get_if<Dictionary>()) return d->bs_same(*p_b.bs_get_if<Dictionary>());
		if (const Array *a = p_a.bs_get_if<Array>()) return a->bs_same(*p_b.bs_get_if<Array>());
		return p_a.hash_compare(p_b);
	}
	static double signf(double p_x) { return p_x > 0 ? 1.0 : (p_x < 0 ? -1.0 : 0.0); }
	static int64_t signi(int64_t p_x) { return p_x > 0 ? 1 : (p_x < 0 ? -1 : 0); }
	static double fmod(double p_x, double p_y) { return std::fmod(p_x, p_y); }
	static double fposmod(double p_x, double p_y) {
		double v = std::fmod(p_x, p_y);
		return (v < 0 && p_y > 0) || (v > 0 && p_y < 0) ? v + p_y : v;
	}
	static int64_t posmod(int64_t p_x, int64_t p_y) {
		int64_t v = p_x % p_y;
		return (v < 0 && p_y > 0) || (v > 0 && p_y < 0) ? v + p_y : v;
	}
	static double lerpf(double p_from, double p_to, double p_weight) { return p_from + (p_to - p_from) * p_weight; }
	static double deg_to_rad(double p_deg) { return p_deg * (Math::PI / 180.0); }
	static double rad_to_deg(double p_rad) { return p_rad * (180.0 / Math::PI); }
	static double sqrt(double p_x) { return std::sqrt(p_x); }
	static double pow(double p_base, double p_exp) { return std::pow(p_base, p_exp); }
	static bool is_equal_approx(double p_a, double p_b) { return Math::is_equal_approx(p_a, p_b); }
	static bool is_zero_approx(double p_x) { return Math::is_zero_approx(p_x); }
	static double maxf(double p_a, double p_b) { return p_a > p_b ? p_a : p_b; }
	static double minf(double p_a, double p_b) { return p_a < p_b ? p_a : p_b; }
	static int64_t maxi(int64_t p_a, int64_t p_b) { return p_a > p_b ? p_a : p_b; }
	static int64_t mini(int64_t p_a, int64_t p_b) { return p_a < p_b ? p_a : p_b; }
	static Variant str_to_var(const String &p_string);
	static String var_to_str(const Variant &p_variable);
	static int64_t hash(const Variant &p_variable) { return int64_t(p_variable.hash()); }
	// the global generator (Godot's Math::default_rand, randomized at startup)
	static void randomize() { bs::compat::global_rand().randomize(); }
	static void seed(int64_t p_seed) { bs::compat::global_rand().seed(uint64_t(p_seed)); }
	static int64_t randi() { return bs::compat::global_rand().rand(); }
	// MEASURED (4.7.1, tools/godot_rng_probe.gd): the global randf is one 32-bit
	// draw over RANDOM_MAX, both as float (Math::randf), not RandomPCG::randf
	static double randf() { return float(bs::compat::global_rand().rand()) / float(4294967295u); }
	static int64_t randi_range(int64_t p_from, int64_t p_to) { return bs::compat::global_rand().random(int32_t(p_from), int32_t(p_to)); }
	static double randf_range(double p_from, double p_to) { return bs::compat::global_rand().random(p_from, p_to); }
	static double randfn(double p_mean, double p_deviation) { return bs::compat::global_rand().randfn(p_mean, p_deviation); }
	static Object *instance_from_id(int64_t) { return nullptr; }
};

// ---- files ----------------------------------------------------------------------
class FileAccess : public RefCounted {
	GDCLASS(FileAccess, RefCounted)
	FILE *file = nullptr;
	bool eof = false;
	static Error &last_error();

public:
	enum ModeFlags { READ = 1, WRITE = 2, READ_WRITE = 3, WRITE_READ = 7 };
	enum CompressionMode { COMPRESSION_FASTLZ = 0, COMPRESSION_DEFLATE = 1, COMPRESSION_ZSTD = 2, COMPRESSION_GZIP = 3, COMPRESSION_BROTLI = 4 };
	FileAccess() = default;
	~FileAccess() override;
	static Ref<FileAccess> open(const String &p_path, ModeFlags p_flags);
	static Error get_open_error() { return last_error(); }
	static PackedByteArray get_file_as_bytes(const String &p_path);
	static String get_file_as_string(const String &p_path);
	static bool file_exists(const String &p_path);
	static uint64_t get_modified_time(const String &p_file);
	bool is_open() const { return file != nullptr; }
	void close();
	void flush();
	uint64_t get_length() const;
	uint64_t get_position() const;
	void seek(uint64_t p_position);
	void seek_end(int64_t p_position = 0);
	bool eof_reached() const { return eof; }
	PackedByteArray get_buffer(int64_t p_length);
	String get_as_text(bool p_skip_cr = false);
	String get_line();
	uint8_t get_8();
	uint16_t get_16();
	uint32_t get_32();
	uint64_t get_64();
	bool store_buffer(const PackedByteArray &p_buffer);
	bool store_string(const String &p_string);
	bool store_line(const String &p_line);
	bool store_8(uint8_t p_value);
	bool store_16(uint16_t p_value);
	bool store_32(uint32_t p_value);
	bool store_64(uint64_t p_value);
	Error get_error() const { return OK; }
};

class DirAccess : public RefCounted {
	GDCLASS(DirAccess, RefCounted)
public:
	static PackedStringArray get_files_at(const String &p_path);
	static PackedStringArray get_directories_at(const String &p_path);
	static bool dir_exists_absolute(const String &p_path);
	static Error make_dir_absolute(const String &p_path);
	static Error make_dir_recursive_absolute(const String &p_path);
	static Error remove_absolute(const String &p_path);
	static Error rename_absolute(const String &p_from, const String &p_to);
};

class ZIPReader : public RefCounted {
	GDCLASS(ZIPReader, RefCounted)
	struct Entry {
		uint32_t offset = 0, compressed = 0, size = 0;
		uint16_t method = 0;
	};
	std::vector<uint8_t> archive;
	std::map<std::string, Entry> entries;
	std::vector<std::string> order;

public:
	Error open(const String &p_path);
	Error close();
	PackedStringArray get_files();
	PackedByteArray read_file(const String &p_path, bool p_case_sensitive = true);
	bool file_exists(const String &p_path, bool p_case_sensitive = true);
};

// ---- time, OS, engine --------------------------------------------------------------
class Time : public Object {
public:
	static Time *get_singleton();
	uint64_t get_ticks_msec() const;
	uint64_t get_ticks_usec() const;
	double get_unix_time_from_system() const;
	String get_datetime_string_from_system(bool p_utc = false, bool p_use_space = false) const;
	String get_date_string_from_system(bool p_utc = false) const;
	String get_time_string_from_system(bool p_utc = false) const;
	Dictionary get_datetime_dict_from_system(bool p_utc = false) const;
};

class OS : public Object {
public:
	static OS *get_singleton();
	String get_environment(const String &p_variable) const;
	bool has_environment(const String &p_variable) const;
	void set_environment(const String &p_variable, const String &p_value) const;
	PackedStringArray get_cmdline_args();
	PackedStringArray get_cmdline_user_args();
	int32_t get_process_id() const;
	String get_name() const;
	String get_executable_path() const;
	void delay_msec(int32_t p_msec) const;
	void delay_usec(int32_t p_usec) const;
	bool is_debug_build() const { return true; }
	uint64_t get_static_memory_usage() const;
	uint64_t get_static_memory_peak_usage() const;
	String get_user_data_dir() const;
	int32_t get_processor_count() const;
};

class Engine : public Object {
public:
	static Engine *get_singleton();
	bool is_editor_hint() const { return false; }
	uint64_t get_physics_frames() const { return physics_frames; }
	uint64_t get_process_frames() const { return process_frames; }
	int32_t get_physics_ticks_per_second() const { return physics_ticks; }
	double get_frames_per_second() const { return 0; }
	// the standalone main loop advances these
	uint64_t physics_frames = 0, process_frames = 0;
	int32_t physics_ticks = 60;
};

class RandomNumberGenerator : public RefCounted {
	GDCLASS(RandomNumberGenerator, RefCounted)
	bs::compat::RandomPCG base;

public:
	// a new generator is randomized, as Godot's
	RandomNumberGenerator() { base.randomize(); }
	void set_seed(uint64_t p_seed) { base.seed(p_seed); }
	uint64_t get_seed() const { return base.current_seed; }
	void set_state(uint64_t p_state) { base.state = p_state; }
	uint64_t get_state() const { return base.state; }
	void randomize() { base.randomize(); }
	uint32_t randi() { return base.rand(); }
	float randf() { return base.randf(); }
	float randf_range(float p_from, float p_to) { return base.random(p_from, p_to); }
	float randfn(float p_mean = 0.0f, float p_deviation = 1.0f) { return base.randfn(p_mean, p_deviation); }
	int32_t randi_range(int32_t p_from, int32_t p_to) { return base.random(p_from, p_to); }
	int64_t rand_weighted(const PackedFloat32Array &p_weights) { return base.rand_weighted(p_weights.ptr(), p_weights.size()); }
};

// Godot's Marshalls, the base64 half (core/io/marshalls.cpp + CryptoCore:
// standard alphabet, '=' padding; an undecodable string gives no bytes)
class Marshalls : public Object {
public:
	static Marshalls *get_singleton();
	String raw_to_base64(const PackedByteArray &p_array) const;
	PackedByteArray base64_to_raw(const String &p_base64_str) const;
};

// Godot's JSON (MEASURED 4.7.1): parse turns every number into a float;
// stringify sorts keys by default, writes floats with 15 significant digits.
class JSON : public RefCounted {
	GDCLASS(JSON, RefCounted)
	Variant data;
	String error_message;
	int32_t error_line = 0;

public:
	static String stringify(const Variant &p_data, const String &p_indent = "", bool p_sort_keys = true, bool p_full_precision = false);
	static Variant parse_string(const String &p_json_string);
	Error parse(const String &p_json_text, bool p_keep_text = false);
	Variant get_data() const { return data; }
	String get_error_message() const { return error_message; }
	int32_t get_error_line() const { return error_line; }
};

} // namespace godot

// godot-cpp's enum casts for ClassDB (binder_common.hpp): nothing to bind
// standalone (lane MA, 2026-11-22)
#ifndef VARIANT_ENUM_CAST
#define VARIANT_ENUM_CAST(m_enum)
#endif
#ifndef VARIANT_BITFIELD_CAST
#define VARIANT_BITFIELD_CAST(m_enum)
#endif
