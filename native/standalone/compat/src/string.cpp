// godot::String standalone implementation. Behaviour follows Godot 4.7.1;
// the rules marked MEASURED were probed with headless Godot 4.7.1 on
// 2026-11-21 (native/standalone/tools/godot_semantics_probe.gd).

#include <bs_compat/engine.hpp>
#include <bs_compat/godot_strtod.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>

namespace godot {

namespace {

bool is_digit(char32_t c) { return c >= '0' && c <= '9'; }

// Lower/upper case for ASCII, Latin-1, Latin Extended-A, Greek and Cyrillic.
// INFERRED approximation of Godot's full Unicode tables: exact for those
// blocks, identity elsewhere.
char32_t lower(char32_t c) {
	if (c >= 'A' && c <= 'Z') return c + 32;
	if ((c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32;
	if (c >= 0x100 && c <= 0x17F && c != 0x130 && c != 0x131 && c != 0x138 && c != 0x149 && c != 0x17F) {
		bool odd_upper = (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E);
		if (odd_upper ? (c & 1) : !(c & 1)) return c + 1;
		return c;
	}
	if (c >= 0x391 && c <= 0x3AB && c != 0x3A2) return c + 32;
	if (c >= 0x410 && c <= 0x42F) return c + 32;
	if (c >= 0x400 && c <= 0x40F) return c + 80;
	return c;
}
char32_t upper(char32_t c) {
	if (c >= 'a' && c <= 'z') return c - 32;
	if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32;
	if (c >= 0x100 && c <= 0x17F && c != 0x130 && c != 0x131 && c != 0x138 && c != 0x149 && c != 0x17F) {
		bool odd_upper = (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E);
		if (odd_upper ? !(c & 1) : (c & 1)) return c - 1;
		return c;
	}
	if (c >= 0x3B1 && c <= 0x3CB && c != 0x3C2) return c - 32;
	if (c >= 0x430 && c <= 0x44F) return c - 32;
	if (c >= 0x450 && c <= 0x45F) return c - 80;
	return c;
}

void put_utf8(std::string &out, char32_t c) {
	if (c < 0x80) out += char(c);
	else if (c < 0x800) {
		out += char(0xC0 | (c >> 6));
		out += char(0x80 | (c & 0x3F));
	} else if (c < 0x10000) {
		out += char(0xE0 | (c >> 12));
		out += char(0x80 | ((c >> 6) & 0x3F));
		out += char(0x80 | (c & 0x3F));
	} else {
		out += char(0xF0 | (c >> 18));
		out += char(0x80 | ((c >> 12) & 0x3F));
		out += char(0x80 | ((c >> 6) & 0x3F));
		out += char(0x80 | (c & 0x3F));
	}
}

// Godot's parse_utf8: stops at NUL, invalid sequences become U+FFFD.
std::u32string decode_utf8(const char *p, int64_t n) {
	std::u32string out;
	if (!p) return out;
	if (n < 0) n = int64_t(std::strlen(p));
	out.reserve(size_t(n));
	const unsigned char *s = reinterpret_cast<const unsigned char *>(p), *e = s + n;
	while (s < e && *s) {
		unsigned char b = *s;
		if (b < 0x80) {
			out += char32_t(b);
			++s;
			continue;
		}
		int extra = (b & 0xE0) == 0xC0 ? 1 : (b & 0xF0) == 0xE0 ? 2 : (b & 0xF8) == 0xF0 ? 3 : -1;
		if (extra < 0 || e - s <= extra) {
			out += char32_t(0xFFFD);
			++s;
			continue;
		}
		char32_t c = b & (0x3F >> extra);
		bool ok = true;
		for (int i = 1; i <= extra; ++i) {
			if ((s[i] & 0xC0) != 0x80) {
				ok = false;
				break;
			}
			c = (c << 6) | (s[i] & 0x3F);
		}
		if (!ok || (extra == 1 && c < 0x80) || (extra == 2 && c < 0x800) || (extra == 3 && (c < 0x10000 || c > 0x10FFFF))) {
			out += char32_t(0xFFFD);
			++s;
			continue;
		}
		out += c;
		s += extra + 1;
	}
	return out;
}

// "%.*f" with Godot's trailing-zero rule: strip zeros, keep one after '.'.
std::string fixed(double x, int decimals, bool keep_point) {
	char buffer[512];
	std::snprintf(buffer, sizeof buffer, "%.*f", decimals, x);
	std::string s(buffer);
	if (s.find('.') != std::string::npos) {
		while (!s.empty() && s.back() == '0') s.pop_back();
		if (!s.empty() && s.back() == '.') s += keep_point ? "0" : "";
		if (!keep_point && !s.empty() && s.back() == '.') s.pop_back();
	}
	return s;
}

std::string ascii_of(const std::u32string &s) {
	std::string out;
	out.reserve(s.size());
	for (char32_t c : s) out += char(c < 0x100 ? c : '?');
	return out;
}

} // namespace

const std::u32string &String::empty_text() {
	static const std::u32string empty;
	return empty;
}

std::u32string &String::w() {
	if (!text) text = std::make_shared<BsSharedText>();
	else if (text.use_count() > 1) text = std::make_shared<BsSharedText>(*text);
	else text->cached_hash.store(0, std::memory_order_relaxed);
	return *text;
}

String::String(std::u32string p_text) {
	if (!p_text.empty()) text = std::make_shared<BsSharedText>(std::move(p_text));
}

// String(const char *): most callers pass a literal key ("xmp", pget(d,
// "hp")), so each thread keeps the text it made per pointer (direct-mapped
// slots) and hands the same shared text out again while the bytes there are
// unchanged (strcmp: a reused buffer with other bytes is made anew). The
// shared text is never changed in place: w() copies whatever a slot also
// holds. A shared text also keeps its hash (BsSharedText), so a literal key
// is hashed once.
// (MEASURED 2026-11-22, tools/room_profile.py, eff_run@entry: this
// constructor, its char-by-char growth and the frees after it, then the key
// hashing in Dictionary lookups, were the hottest code of a room's frame.)
namespace {
struct LiteralSlot {
	const char *ptr = nullptr;
	std::string bytes;
	std::shared_ptr<BsSharedText> text;
};
constexpr size_t LITERAL_SLOTS = 4096;
thread_local LiteralSlot literal_slots[LITERAL_SLOTS];
} // namespace

String::String(const char *p_from) {
	if (!p_from || !*p_from) return;
	LiteralSlot &slot = literal_slots[(reinterpret_cast<uintptr_t>(p_from) >> 2) & (LITERAL_SLOTS - 1)];
	if (slot.ptr == p_from && std::strcmp(slot.bytes.c_str(), p_from) == 0) {
		text = slot.text;
		return;
	}
	const size_t n = std::strlen(p_from);
	auto made = std::make_shared<BsSharedText>(n, U'\0');
	for (size_t i = 0; i < n; ++i) (*made)[i] = char32_t(static_cast<unsigned char>(p_from[i]));
	text = made;
	slot.ptr = p_from;
	slot.bytes.assign(p_from, n);
	slot.text = std::move(made);
}

String::String(const wchar_t *p_from) {
	if (!p_from || !*p_from) return;
	std::u32string s;
	for (; *p_from; ++p_from) s += char32_t(*p_from);
	text = std::make_shared<BsSharedText>(std::move(s));
}

String::String(const char16_t *p_from) {
	if (!p_from || !*p_from) return;
	std::u32string s;
	for (; *p_from; ++p_from) {
		char32_t c = *p_from;
		if (c >= 0xD800 && c <= 0xDBFF && p_from[1] >= 0xDC00 && p_from[1] <= 0xDFFF) {
			c = 0x10000 + ((c - 0xD800) << 10) + (char32_t(p_from[1]) - 0xDC00);
			++p_from;
		}
		s += c;
	}
	text = std::make_shared<BsSharedText>(std::move(s));
}

String::String(const char32_t *p_from) {
	if (p_from && *p_from) text = std::make_shared<BsSharedText>(p_from);
}

std::string String::bs_utf8() const {
	std::string out;
	out.reserve(r().size());
	for (char32_t c : r()) put_utf8(out, c);
	return out;
}

CharString String::utf8() const { return CharString(bs_utf8()); }
CharString String::ascii() const { return CharString(ascii_of(r())); }

Error String::parse_utf8(const char *p_from, int64_t p_len) {
	std::u32string s = decode_utf8(p_from, p_len);
	text = s.empty() ? nullptr : std::make_shared<BsSharedText>(std::move(s));
	return OK;
}

String String::utf8(const char *p_from, int64_t p_len) {
	String out;
	out.parse_utf8(p_from, p_len);
	return out;
}

int64_t String::casecmp_to(const String &p_to) const {
	int c = r().compare(p_to.r());
	return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

int64_t String::nocasecmp_to(const String &p_to) const { return to_lower().casecmp_to(p_to.to_lower()); }

String String::substr(int64_t p_from, int64_t p_chars) const {
	int64_t n = length();
	if (p_chars == -1) p_chars = n - p_from;
	if (n == 0 || p_from < 0 || p_from >= n || p_chars <= 0) return String();
	if (p_from + p_chars > n) p_chars = n - p_from;
	if (p_from == 0 && p_chars >= n) return *this;
	return String(r().substr(size_t(p_from), size_t(p_chars)));
}

String String::get_slice(const String &p_splitter, int64_t p_slice) const {
	if (is_empty() || p_splitter.is_empty() || p_slice < 0) return String();
	int64_t pos = 0, prev = 0;
	if (find(p_splitter) == -1) return *this; // MEASURED: "a".get_slice("/", 1) == "a"
	for (int64_t i = 0;; ++i) {
		pos = find(p_splitter, pos);
		if (pos == -1) pos = length();
		if (p_slice == i) return substr(prev, pos - prev);
		if (pos == length()) break;
		pos += p_splitter.length();
		prev = pos;
	}
	return String();
}

int64_t String::get_slice_count(const String &p_splitter) const {
	if (is_empty() || p_splitter.is_empty()) return 0;
	int64_t pos = 0, slices = 1;
	while ((pos = find(p_splitter, pos)) >= 0) {
		++slices;
		pos += p_splitter.length();
	}
	return slices;
}

int64_t String::find(const String &p_what, int64_t p_from) const {
	if (p_from < 0 || p_what.is_empty()) return -1; // MEASURED: "abc".find("") == -1
	size_t at = r().find(p_what.r(), size_t(p_from));
	return at == std::u32string::npos ? -1 : int64_t(at);
}

int64_t String::findn(const String &p_what, int64_t p_from) const { return to_lower().find(p_what.to_lower(), p_from); }

int64_t String::rfind(const String &p_what, int64_t p_from) const {
	int64_t n = length(), m = p_what.length();
	if (m == 0 || n == 0) return -1;
	if (p_from < 0) p_from = n - m;
	if (p_from < 0) return -1;
	size_t at = r().rfind(p_what.r(), size_t(p_from));
	return at == std::u32string::npos ? -1 : int64_t(at);
}

int64_t String::count(const String &p_what, int64_t p_from, int64_t p_to) const {
	if (p_what.is_empty()) return 0;
	int64_t end = p_to <= 0 ? length() : std::min(p_to, length());
	int64_t total = 0;
	for (int64_t at = find(p_what, std::max<int64_t>(0, p_from)); at >= 0 && at + p_what.length() <= end; at = find(p_what, at + p_what.length())) ++total;
	return total;
}

bool String::begins_with(const String &p_text) const {
	const auto &a = r(), &b = p_text.r();
	return b.size() <= a.size() && a.compare(0, b.size(), b) == 0;
}

bool String::ends_with(const String &p_text) const {
	const auto &a = r(), &b = p_text.r();
	return b.size() <= a.size() && a.compare(a.size() - b.size(), b.size(), b) == 0;
}

String String::replace(const String &p_what, const String &p_forwhat) const {
	if (p_what.is_empty() || is_empty()) return *this;
	const auto &s = r(), &k = p_what.r(), &v = p_forwhat.r();
	std::u32string out;
	size_t at = 0, hit;
	bool any = false;
	while ((hit = s.find(k, at)) != std::u32string::npos) {
		out.append(s, at, hit - at);
		out += v;
		at = hit + k.size();
		any = true;
	}
	if (!any) return *this;
	out.append(s, at, std::u32string::npos);
	return String(std::move(out));
}

String String::repeat(int64_t p_count) const {
	std::u32string out;
	for (int64_t i = 0; i < p_count; ++i) out += r();
	return String(std::move(out));
}

String String::reverse() const { return String(std::u32string(r().rbegin(), r().rend())); }

String String::insert(int64_t p_position, const String &p_what) const {
	if (p_position < 0) return *this;
	std::u32string s = r();
	s.insert(size_t(std::min<int64_t>(p_position, length())), p_what.r());
	return String(std::move(s));
}

String String::erase(int64_t p_position, int64_t p_chars) const {
	if (p_position < 0 || p_position >= length() || p_chars <= 0) return *this;
	std::u32string s = r();
	s.erase(size_t(p_position), size_t(p_chars));
	return String(std::move(s));
}

String String::capitalize() const {
	// INFERRED subset of Godot's capitalize: snake_case/space words to "Title Case".
	std::u32string out;
	bool start = true;
	for (char32_t c : r()) {
		if (c == '_' || c == ' ') {
			if (!out.empty() && out.back() != ' ') out += ' ';
			start = true;
			continue;
		}
		out += start ? upper(c) : lower(c);
		start = false;
	}
	while (!out.empty() && out.back() == ' ') out.pop_back();
	return String(std::move(out));
}

String String::to_lower() const {
	std::u32string s = r();
	for (auto &c : s) c = lower(c);
	return String(std::move(s));
}

String String::to_upper() const {
	std::u32string s = r();
	for (auto &c : s) c = upper(c);
	return String(std::move(s));
}

String String::left(int64_t p_length) const {
	if (p_length < 0) p_length = std::max<int64_t>(0, length() + p_length);
	return substr(0, p_length);
}

String String::right(int64_t p_length) const {
	if (p_length < 0) p_length = std::max<int64_t>(0, length() + p_length);
	return p_length >= length() ? *this : substr(length() - p_length, p_length);
}

String String::strip_edges(bool p_left, bool p_right) const {
	const auto &s = r();
	size_t b = 0, e = s.size();
	if (p_left) while (b < e && s[b] <= 32) ++b;
	if (p_right) while (e > b && s[e - 1] <= 32) --e;
	if (b == 0 && e == s.size()) return *this;
	return String(s.substr(b, e - b));
}

String String::lstrip(const String &p_chars) const {
	const auto &s = r();
	size_t b = 0;
	while (b < s.size() && p_chars.r().find(s[b]) != std::u32string::npos) ++b;
	return String(s.substr(b));
}

String String::rstrip(const String &p_chars) const {
	const auto &s = r();
	size_t e = s.size();
	while (e > 0 && p_chars.r().find(s[e - 1]) != std::u32string::npos) --e;
	return String(s.substr(0, e));
}

String String::trim_prefix(const String &p_prefix) const { return begins_with(p_prefix) ? substr(p_prefix.length()) : *this; }
String String::trim_suffix(const String &p_suffix) const { return ends_with(p_suffix) ? substr(0, length() - p_suffix.length()) : *this; }

String String::lpad(int64_t p_min_length, const String &p_character) const {
	String out = *this;
	while (out.length() < p_min_length) out = p_character + out;
	return out;
}

String String::rpad(int64_t p_min_length, const String &p_character) const {
	String out = *this;
	while (out.length() < p_min_length) out += p_character;
	return out;
}

String String::pad_zeros(int64_t p_digits) const {
	std::u32string s = r();
	size_t end = s.find('.');
	if (end == std::u32string::npos) end = s.size();
	if (end == 0) return *this;
	size_t begin = 0;
	while (begin < end && !is_digit(s[begin])) ++begin;
	if (begin >= end) return *this;
	while (int64_t(end - begin) < p_digits) {
		s.insert(begin, 1, U'0');
		++end;
	}
	return String(std::move(s));
}

String String::get_extension() const {
	int64_t dot = rfind(".");
	int64_t slash = std::max(rfind("/"), rfind("\\"));
	if (dot < 0 || dot < slash) return String();
	return substr(dot + 1);
}

String String::get_basename() const {
	int64_t dot = rfind(".");
	int64_t slash = std::max(rfind("/"), rfind("\\"));
	if (dot < 0 || dot < slash) return *this;
	return substr(0, dot);
}

String String::get_file() const {
	int64_t slash = std::max(rfind("/"), rfind("\\"));
	return slash < 0 ? *this : substr(slash + 1);
}

String String::get_base_dir() const {
	int64_t scheme = find("://");
	String prefix, rest = *this;
	if (scheme >= 0) {
		prefix = substr(0, scheme + 3);
		rest = substr(scheme + 3);
	} else if (begins_with("/")) {
		prefix = "/";
		rest = substr(1);
	}
	int64_t slash = std::max(rest.rfind("/"), rest.rfind("\\"));
	return slash < 0 ? prefix : prefix + rest.substr(0, slash);
}

String String::path_join(const String &p_path) const {
	if (is_empty()) return p_path;
	if (r().back() == '/' || (!p_path.is_empty() && p_path.r().front() == '/')) return *this + p_path;
	return *this + "/" + p_path;
}

String String::json_escape() const {
	std::u32string out;
	for (char32_t c : r()) {
		switch (c) {
			case '\\': out += U"\\\\"; break;
			case '"': out += U"\\\""; break;
			case '\b': out += U"\\b"; break;
			case '\f': out += U"\\f"; break;
			case '\n': out += U"\\n"; break;
			case '\r': out += U"\\r"; break;
			case '\t': out += U"\\t"; break;
			case '\v': out += U"\\v"; break;
			default: out += c;
		}
	}
	return String(std::move(out));
}

String String::c_escape() const { return json_escape().replace("'", "\\'").replace("?", "\\?").replace("\a", "\\a"); }

PackedStringArray String::split(const String &p_splitter, bool p_allow_empty, int64_t p_maxsplit) const {
	PackedStringArray out;
	if (is_empty()) {
		if (p_allow_empty) out.push_back(String());
		return out;
	}
	int64_t from = 0, n = length();
	while (true) {
		int64_t end = p_splitter.is_empty() ? from + 1 : find(p_splitter, from);
		if (end < 0) end = n;
		if (p_allow_empty || end > from) {
			if (p_maxsplit <= 0) out.push_back(substr(from, end - from));
			else if (p_maxsplit == out.size()) {
				out.push_back(substr(from, n));
				break;
			} else out.push_back(substr(from, end - from));
		}
		if (end == n) break;
		from = end + p_splitter.length();
	}
	return out;
}

String String::join(const PackedStringArray &p_parts) const {
	std::u32string out;
	for (int64_t i = 0; i < p_parts.size(); ++i) {
		if (i) out += r();
		out += p_parts[i].r();
	}
	return String(std::move(out));
}

int64_t String::unicode_at(int64_t p_at) const { return p_at >= 0 && p_at < length() ? int64_t(r()[size_t(p_at)]) : 0; }

int64_t String::hash() const {
	// Godot's String::hash (djb2 over code points), as a uint32; kept with
	// the shared text once worked out (BsSharedText)
	if (!text) return int64_t(uint32_t(5381));
	const uint64_t known = text->cached_hash.load(std::memory_order_relaxed);
	if (known >> 32) return int64_t(uint32_t(known));
	uint32_t h = 5381;
	for (char32_t c : *text) h = ((h << 5) + h) + uint32_t(c);
	text->cached_hash.store((uint64_t(1) << 32) | h, std::memory_order_relaxed);
	return int64_t(h);
}

bool String::is_valid_int() const {
	const auto &s = r();
	if (s.empty()) return false;
	size_t i = (s[0] == '+' || s[0] == '-') ? 1 : 0;
	if (i == s.size()) return false;
	for (; i < s.size(); ++i)
		if (!is_digit(s[i])) return false;
	return true;
}

bool String::is_valid_float() const {
	const auto &s = r();
	size_t i = 0, n = s.size();
	if (i < n && (s[i] == '+' || s[i] == '-')) ++i;
	bool digits = false, exponent_digits = true;
	while (i < n && is_digit(s[i])) ++i, digits = true;
	if (i < n && s[i] == '.') {
		++i;
		while (i < n && is_digit(s[i])) ++i, digits = true;
	}
	if (!digits) return false;
	if (i < n && (s[i] == 'e' || s[i] == 'E')) {
		++i;
		if (i < n && (s[i] == '+' || s[i] == '-')) ++i;
		exponent_digits = false;
		while (i < n && is_digit(s[i])) ++i, exponent_digits = true;
	}
	return i == n && exponent_digits;
}

bool String::is_valid_hex_number(bool p_with_prefix) const {
	String s = *this;
	if (s.begins_with("-") || s.begins_with("+")) s = s.substr(1);
	if (p_with_prefix) {
		if (!s.begins_with("0x")) return false;
		s = s.substr(2);
	}
	if (s.is_empty()) return false;
	for (char32_t c : s.r())
		if (!(is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
	return true;
}

int64_t String::to_int() const {
	// MEASURED rules: digits before the first '.', other characters ignored,
	// '-' flips the sign only before the first digit ("--5" -> 5, "1-2" -> 12).
	const auto &s = r();
	size_t to = s.find('.');
	if (to == std::u32string::npos) to = s.size();
	int64_t integer = 0, sign = 1;
	for (size_t i = 0; i < to; ++i) {
		char32_t c = s[i];
		if (is_digit(c)) {
			bool overflow = (integer > INT64_MAX / 10) || (integer == INT64_MAX / 10 && ((sign == 1 && c > '7') || (sign == -1 && c > '8')));
			if (overflow) return sign == 1 ? INT64_MAX : INT64_MIN;
			integer = integer * 10 + int64_t(c - '0');
		} else if (integer == 0 && c == '-') sign = -sign;
	}
	return integer * sign;
}

double String::to_float() const {
	// Godot's own (not correctly rounded) strtod; MEASURED: leading blanks
	// skipped, no hex ("0x1F" -> 0), stops where a number cannot continue.
	if (is_empty()) return 0.0;
	return bs::compat::godot_strtod<char32_t>(ptr());
}

int64_t String::hex_to_int() const {
	String s = *this;
	int64_t sign = 1;
	if (s.begins_with("-")) {
		sign = -1;
		s = s.substr(1);
	}
	s = s.trim_prefix("0x");
	int64_t v = 0;
	for (char32_t c : s.r()) {
		int d = is_digit(c) ? int(c - '0') : (c >= 'a' && c <= 'f') ? int(c - 'a' + 10) : (c >= 'A' && c <= 'F') ? int(c - 'A' + 10) : -1;
		if (d < 0) return 0;
		v = v * 16 + d;
	}
	return v * sign;
}

PackedByteArray String::to_utf8_buffer() const {
	std::string u = bs_utf8();
	return PackedByteArray(std::vector<uint8_t>(u.begin(), u.end()));
}

PackedByteArray String::to_ascii_buffer() const {
	std::string a = ascii_of(r());
	return PackedByteArray(std::vector<uint8_t>(a.begin(), a.end()));
}

Error String::resize(int64_t p_size) {
	if (p_size < 0) return ERR_INVALID_PARAMETER;
	// Godot's size counts the terminator
	w().resize(size_t(p_size > 0 ? p_size - 1 : 0));
	return OK;
}

String String::num(double p_num, int64_t p_decimals) {
	// MEASURED (4.7.1): adaptive precision is 14 decimals, minus floor(log10)
	// for |x| > 10, at least one decimal; trailing zeros stripped keeping one.
	// An explicit 0 prints no point.
	if (std::isnan(p_num)) return "nan";
	if (std::isinf(p_num)) return std::signbit(p_num) ? "-inf" : "inf";
	if (p_decimals < 0) {
		p_decimals = 14;
		double a = std::fabs(p_num);
		if (a > 10) p_decimals -= int64_t(std::floor(std::log10(a)));
		if (p_decimals < 1) p_decimals = 1;
	}
	if (p_decimals > 32) p_decimals = 32;
	return String(fixed(p_num, int(p_decimals), p_decimals > 0).c_str());
}

String String::num_real(double p_num, bool p_trailing) {
	// godot-cpp's own num_real (char_string.cpp), float real_t (6 decimals)
	if (std::fabs(p_num) < 9.2e18 && p_num == double(int64_t(p_num))) return num_int64(int64_t(p_num)) + (p_trailing ? ".0" : "");
	int decimals = 6;
	if (p_num > 10) decimals -= int(std::floor(std::log10(p_num)));
	return num(p_num, decimals);
}

String String::num_int64(int64_t p_num, int64_t p_base, bool p_capitalize_hex) {
	if (p_base == 10) return String(std::to_string(p_num).c_str());
	bool negative = p_num < 0;
	uint64_t v = negative ? uint64_t(0) - uint64_t(p_num) : uint64_t(p_num);
	String out = num_uint64(v, p_base, p_capitalize_hex);
	return negative ? "-" + out : out;
}

String String::num_uint64(uint64_t p_num, int64_t p_base, bool p_capitalize_hex) {
	if (p_base < 2 || p_base > 36) p_base = 10;
	std::string out;
	do {
		int d = int(p_num % uint64_t(p_base));
		out += char(d < 10 ? '0' + d : (p_capitalize_hex ? 'A' : 'a') + d - 10);
		p_num /= uint64_t(p_base);
	} while (p_num);
	std::reverse(out.begin(), out.end());
	return String(out.c_str());
}

String String::num_scientific(double p_num) {
	if (std::isnan(p_num)) return "nan";
	if (std::isinf(p_num)) return std::signbit(p_num) ? "-inf" : "inf";
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.17g", p_num);
	return String(buffer);
}

String String::chr(int64_t p_code) {
	std::u32string s(1, char32_t(p_code));
	return String(std::move(s));
}

bool String::operator==(const char *p_str) const {
	const auto &s = r();
	size_t i = 0;
	for (; p_str && p_str[i]; ++i)
		if (i >= s.size() || s[i] != char32_t(static_cast<unsigned char>(p_str[i]))) return false;
	return i == s.size();
}

bool String::operator==(const char32_t *p_str) const { return r() == (p_str ? std::u32string(p_str) : std::u32string()); }
bool String::operator==(const Variant &p_other) const { return Variant(*this) == p_other; }
bool String::operator!=(const Variant &p_other) const { return !(Variant(*this) == p_other); }
bool StringName::operator==(const Variant &p_other) const { return Variant(*this) == p_other; }
bool StringName::operator!=(const Variant &p_other) const { return !(Variant(*this) == p_other); }

String String::operator+(const String &p_other) const {
	if (is_empty()) return p_other;
	if (p_other.is_empty()) return *this;
	std::u32string s;
	s.reserve(r().size() + p_other.r().size());
	s += r();
	s += p_other.r();
	return String(std::move(s));
}

String String::operator+(char32_t p_char) const {
	std::u32string s = r();
	s += p_char;
	return String(std::move(s));
}

String &String::operator+=(const String &p_str) {
	if (!p_str.is_empty()) w() += p_str.r();
	return *this;
}

String &String::operator+=(char32_t p_char) {
	w() += p_char;
	return *this;
}

String String::operator%(const Variant &p_other) const {
	// GDScript formatting subset: %s %d %f %.Nf %x %X %%.
	Array args = p_other.get_type() == Variant::ARRAY ? Array(p_other) : Array::make(p_other);
	const auto &s = r();
	std::u32string out;
	int64_t next = 0;
	for (size_t i = 0; i < s.size(); ++i) {
		if (s[i] != '%' || i + 1 >= s.size()) {
			out += s[i];
			continue;
		}
		size_t j = i + 1;
		if (s[j] == '%') {
			out += '%';
			i = j;
			continue;
		}
		int decimals = -1;
		if (s[j] == '.') {
			decimals = 0;
			++j;
			while (j < s.size() && is_digit(s[j])) decimals = decimals * 10 + int(s[j++] - '0');
		}
		if (j >= s.size() || next >= args.size()) {
			out += s[i];
			continue;
		}
		const Variant &a = args[next++];
		String piece;
		switch (s[j]) {
			case 's': piece = a.stringify(); break;
			case 'd': piece = num_int64(int64_t(a)); break;
			case 'x': piece = num_int64(int64_t(a), 16); break;
			case 'X': piece = num_int64(int64_t(a), 16, true); break;
			case 'f': {
				char buffer[512];
				std::snprintf(buffer, sizeof buffer, "%.*f", decimals < 0 ? 6 : decimals, double(a));
				piece = buffer;
				break;
			}
			default: piece = String("%") + String(std::u32string(s.begin() + int64_t(i) + 1, s.begin() + int64_t(j) + 1));
		}
		out += piece.r();
		i = j;
	}
	return String(std::move(out));
}

bool operator==(const char *p_chr, const String &p_str) { return p_str == p_chr; }
bool operator!=(const char *p_chr, const String &p_str) { return !(p_str == p_chr); }
String operator+(const char *p_chr, const String &p_str) { return String(p_chr) + p_str; }
String operator+(const char32_t *p_chr, const String &p_str) { return String(p_chr) + p_str; }
String operator+(char32_t p_char, const String &p_str) { return String(std::u32string(1, p_char)) + p_str; }

String itos(int64_t p_val) { return String::num_int64(p_val); }
String uitos(uint64_t p_val) { return String::num_uint64(p_val); }
String rtos(double p_val) { return String::num(p_val); }
String rtoss(double p_val) { return String::num_scientific(p_val); }

} // namespace godot
