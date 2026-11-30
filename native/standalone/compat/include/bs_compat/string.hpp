#pragma once

// godot::String, CharString, StringName and NodePath without the engine.
//
// Same API shape as godot-cpp (signatures copied from
// native/godot-cpp/gen/include/godot_cpp/variant/string.hpp, so overload
// resolution in module sources is unchanged), plain C++20 underneath:
// UTF-32 text (Godot indexes Strings by code point) in a copy-on-write
// buffer (Godot's String is COW, so copies stay cheap).
//
// Formatting rules MEASURED against Godot 4.7.1 (helper probe,
// 2026-11-21; native/standalone/README.md, "Measured Godot semantics").

#include <godot_cpp/classes/global_constants.hpp> // the real generated Error enum
#include <godot_cpp/core/defs.hpp>

#include <cstdint>
#include <cstring>
#include <atomic>
#include <memory>
#include <string>
#include <string_view>

namespace godot {

class Variant;
class StringName;
class NodePath;
class PackedByteArray;
class PackedStringArray;
class Array;
class Dictionary;

class CharString {
	std::string data;

public:
	CharString() = default;
	explicit CharString(std::string text) :
			data(std::move(text)) {}
	const char *get_data() const { return data.c_str(); }
	const char *ptr() const { return data.c_str(); }
	int64_t length() const { return int64_t(data.size()); }
	// godot-cpp counts the terminator in size()
	int64_t size() const { return data.empty() ? 0 : int64_t(data.size()) + 1; }
	// compat extension (not in godot-cpp)
	const std::string &bs_std() const { return data; }
};

// A String's shared text, with its hash once asked (String::hash: djb2 over
// the code points, as Godot's). Dictionary keys hash on every lookup, and a
// literal key's text is shared (String(const char *)), so it is worked out
// once. Only w() changes a text, and it forgets the hash first.
struct BsSharedText : std::u32string {
	BsSharedText() = default;
	explicit BsSharedText(std::u32string p_text) :
			std::u32string(std::move(p_text)) {}
	explicit BsSharedText(const char32_t *p_text) :
			std::u32string(p_text) {}
	BsSharedText(size_t p_count, char32_t p_char) :
			std::u32string(p_count, p_char) {}
	BsSharedText(const BsSharedText &p_other) :
			std::u32string(p_other) {}
	mutable std::atomic<uint64_t> cached_hash{ 0 }; // (1 << 32) | hash, once known
};

class String {
	std::shared_ptr<BsSharedText> text;
	static const std::u32string &empty_text();
	const std::u32string &r() const { return text ? *text : empty_text(); }
	std::u32string &w();

public:
	String() = default;
	String(const String &) = default;
	String(String &&) noexcept = default;
	String &operator=(const String &) = default;
	String &operator=(String &&) noexcept = default;
	String(const StringName &p_from);
	String(const NodePath &p_from);
	// godot-cpp: Latin-1, one char per byte (not UTF-8; use String::utf8)
	String(const char *p_from);
	String(const wchar_t *p_from);
	String(const char16_t *p_from);
	String(const char32_t *p_from);
	// compat extensions (explicit, so they never join implicit conversions)
	explicit String(std::u32string p_text);
	static String bs_from_utf8(std::string_view p_utf8) { return utf8(p_utf8.data(), int64_t(p_utf8.size())); }
	const std::u32string &bs_u32() const { return r(); }
	std::string bs_utf8() const;

	int64_t casecmp_to(const String &p_to) const;
	int64_t nocasecmp_to(const String &p_to) const;
	int64_t length() const { return int64_t(r().size()); }
	bool is_empty() const { return r().empty(); }
	String substr(int64_t p_from, int64_t p_len = -1) const;
	String get_slice(const String &p_delimiter, int64_t p_slice) const;
	int64_t get_slice_count(const String &p_delimiter) const;
	int64_t find(const String &p_what, int64_t p_from = 0) const;
	int64_t findn(const String &p_what, int64_t p_from = 0) const;
	int64_t rfind(const String &p_what, int64_t p_from = -1) const;
	int64_t count(const String &p_what, int64_t p_from = 0, int64_t p_to = 0) const;
	bool begins_with(const String &p_text) const;
	bool ends_with(const String &p_text) const;
	bool contains(const String &p_what) const { return find(p_what) != -1; }
	bool containsn(const String &p_what) const { return findn(p_what) != -1; }
	String replace(const String &p_what, const String &p_forwhat) const;
	String repeat(int64_t p_count) const;
	String reverse() const;
	String insert(int64_t p_position, const String &p_what) const;
	String erase(int64_t p_position, int64_t p_chars = 1) const;
	String capitalize() const;
	String to_lower() const;
	String to_upper() const;
	String left(int64_t p_length) const;
	String right(int64_t p_length) const;
	String strip_edges(bool p_left = true, bool p_right = true) const;
	String lstrip(const String &p_chars) const;
	String rstrip(const String &p_chars) const;
	String trim_prefix(const String &p_prefix) const;
	String trim_suffix(const String &p_suffix) const;
	String lpad(int64_t p_min_length, const String &p_character = " ") const;
	String rpad(int64_t p_min_length, const String &p_character = " ") const;
	String pad_zeros(int64_t p_digits) const;
	String get_extension() const;
	String get_basename() const;
	String get_file() const;
	String get_base_dir() const;
	String path_join(const String &p_path) const;
	String json_escape() const;
	String c_escape() const;
	PackedStringArray split(const String &p_delimiter = String(), bool p_allow_empty = true, int64_t p_maxsplit = 0) const;
	String join(const PackedStringArray &p_parts) const;
	int64_t unicode_at(int64_t p_at) const;
	int64_t hash() const;
	bool is_valid_int() const;
	bool is_valid_float() const;
	bool is_valid_hex_number(bool p_with_prefix = false) const;
	int64_t to_int() const;
	double to_float() const;
	int64_t hex_to_int() const;
	PackedByteArray to_utf8_buffer() const;
	PackedByteArray to_ascii_buffer() const;
	CharString utf8() const;
	CharString ascii() const;
	Error resize(int64_t p_size);
	Error parse_utf8(const char *p_from, int64_t p_len = -1);
	static String utf8(const char *p_from, int64_t p_len = -1);
	static String num(double p_number, int64_t p_decimals = -1);
	static String num_int64(int64_t p_number, int64_t p_base = 10, bool p_capitalize_hex = false);
	static String num_uint64(uint64_t p_number, int64_t p_base = 10, bool p_capitalize_hex = false);
	static String num_real(double p_number, bool p_trailing = true);
	static String num_scientific(double p_number);
	static String chr(int64_t p_code);

	const char32_t *ptr() const { return r().c_str(); }
	char32_t *ptrw() { return w().data(); }
	const char32_t &operator[](int64_t p_index) const { return r()[size_t(p_index)]; }
	char32_t &operator[](int64_t p_index) { return w()[size_t(p_index)]; }

	bool operator==(const String &p_other) const { return text == p_other.text || r() == p_other.r(); }
	bool operator!=(const String &p_other) const { return !(*this == p_other); }
	bool operator<(const String &p_other) const { return r() < p_other.r(); }
	bool operator<=(const String &p_other) const { return r() <= p_other.r(); }
	bool operator>(const String &p_other) const { return r() > p_other.r(); }
	bool operator>=(const String &p_other) const { return r() >= p_other.r(); }
	bool operator==(const StringName &p_other) const;
	bool operator!=(const StringName &p_other) const;
	bool operator==(const Variant &p_other) const;
	bool operator!=(const Variant &p_other) const;
	bool operator==(const char *p_str) const;
	bool operator!=(const char *p_str) const { return !(*this == p_str); }
	bool operator==(const char32_t *p_str) const;
	bool operator!=(const char32_t *p_str) const { return !(*this == p_str); }
	bool operator!() const { return is_empty(); }
	String operator+(const String &p_other) const;
	String operator+(const StringName &p_other) const;
	String operator+(const char *p_str) const { return *this + String(p_str); }
	String operator+(const char32_t *p_str) const { return *this + String(p_str); }
	String operator+(char32_t p_char) const;
	String &operator+=(const String &p_str);
	String &operator+=(char32_t p_char);
	String &operator+=(const char *p_str) { return *this += String(p_str); }
	String &operator+=(const char32_t *p_str) { return *this += String(p_str); }
	String &operator=(const char *p_str) { return *this = String(p_str); }
	String &operator=(const char32_t *p_str) { return *this = String(p_str); }
	// GDScript's % formatting: %s %d %f %x %%, with Array or single values
	String operator%(const Variant &p_other) const;

	// range-for over code points (godot-cpp has none; harmless superset)
	const char32_t *begin() const { return ptr(); }
	const char32_t *end() const { return ptr() + length(); }
};

bool operator==(const char *p_chr, const String &p_str);
bool operator!=(const char *p_chr, const String &p_str);
String operator+(const char *p_chr, const String &p_str);
String operator+(const char32_t *p_chr, const String &p_str);
String operator+(char32_t p_char, const String &p_str);

String itos(int64_t p_val);
String uitos(uint64_t p_val);
String rtos(double p_val);
String rtoss(double p_val);

class StringName {
	String name;

public:
	StringName() = default;
	StringName(const String &p_from) :
			name(p_from) {}
	StringName(const char *p_from, bool /*p_static*/ = false) :
			name(p_from) {}
	StringName(const char32_t *p_from) :
			name(p_from) {}
	const String &bs_string() const { return name; }
	bool is_empty() const { return name.is_empty(); }
	int64_t length() const { return name.length(); }
	int64_t hash() const { return name.hash(); }
	bool operator==(const StringName &p_other) const { return name == p_other.name; }
	bool operator!=(const StringName &p_other) const { return name != p_other.name; }
	bool operator==(const String &p_other) const { return name == p_other; }
	bool operator!=(const String &p_other) const { return name != p_other; }
	bool operator==(const char *p_other) const { return name == p_other; }
	bool operator!=(const char *p_other) const { return name != p_other; }
	bool operator<(const StringName &p_other) const { return name < p_other.name; }
	String operator+(const String &p_other) const { return name + p_other; }
	bool operator==(const Variant &p_other) const;
	bool operator!=(const Variant &p_other) const;
};

inline bool String::operator==(const StringName &p_other) const { return *this == p_other.bs_string(); }
inline bool String::operator!=(const StringName &p_other) const { return !(*this == p_other.bs_string()); }
inline String String::operator+(const StringName &p_other) const { return *this + p_other.bs_string(); }
inline String::String(const StringName &p_from) :
		String(p_from.bs_string()) {}

class NodePath {
	String path;

public:
	NodePath() = default;
	NodePath(const String &p_path) :
			path(p_path) {}
	NodePath(const char *p_path) :
			path(p_path) {}
	const String &bs_string() const { return path; }
	bool is_empty() const { return path.is_empty(); }
	bool operator==(const NodePath &p_other) const { return path == p_other.path; }
	bool operator!=(const NodePath &p_other) const { return path != p_other.path; }
};

inline String::String(const NodePath &p_from) :
		String(p_from.bs_string()) {}

} // namespace godot

template <>
struct std::hash<godot::String> {
	size_t operator()(const godot::String &p_string) const { return size_t(p_string.hash()); }
};
template <>
struct std::hash<godot::StringName> {
	size_t operator()(const godot::StringName &p_string) const { return size_t(p_string.hash()); }
};
