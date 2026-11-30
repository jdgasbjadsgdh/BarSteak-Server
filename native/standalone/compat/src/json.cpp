// Godot's JSON class for the standalone build. MEASURED against Godot 4.7.1
// (2026-11-21 probe): parse makes every number a float; stringify sorts keys
// by default, quotes non-JSON values' text, writes integral floats as "N.0",
// other floats with 15 significant digits in plain (non-exponent) form, NaN
// as null and +-inf as +-1e99999.

#include <bs_compat/engine.hpp>
#include <bs_compat/godot_strtod.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>

namespace godot {

namespace {

// ---- Grisu2 (Florian Loitsch; Milo Yip's formulation, as in RapidJSON) -----------
// MEASURED: Godot 4.7.1's full-precision floats are Grisu2 output (round-trip
// safe, occasionally one digit longer than the shortest form:
// 4.3980000000000246 where 4.398000000000025 would do), laid out like
// Python's repr (exponent form when the point is > 16 or < -3 places out).
#include "grisu_powers.inc"

struct DiyFp {
	uint64_t f = 0;
	int e = 0;
	DiyFp() = default;
	DiyFp(uint64_t fp, int exp) :
			f(fp), e(exp) {}
	explicit DiyFp(double d) {
		uint64_t u;
		std::memcpy(&u, &d, 8);
		int biased = int((u & 0x7FF0000000000000ULL) >> 52);
		uint64_t significand = u & 0x000FFFFFFFFFFFFFULL;
		if (biased != 0) {
			f = significand + 0x0010000000000000ULL;
			e = biased - 1075;
		} else {
			f = significand;
			e = -1074;
		}
	}
	DiyFp operator-(const DiyFp &r) const { return DiyFp(f - r.f, e); }
	DiyFp operator*(const DiyFp &r) const {
		const uint64_t M32 = 0xFFFFFFFFu;
		uint64_t a = f >> 32, b = f & M32, c = r.f >> 32, d = r.f & M32;
		uint64_t ac = a * c, bc = b * c, ad = a * d, bd = b * d;
		uint64_t tmp = (bd >> 32) + (ad & M32) + (bc & M32);
		tmp += 1U << 31;
		return DiyFp(ac + (ad >> 32) + (bc >> 32) + (tmp >> 32), e + r.e + 64);
	}
	DiyFp normalize() const {
		DiyFp res = *this;
		while (!(res.f & (uint64_t(1) << 63))) {
			res.f <<= 1;
			res.e--;
		}
		return res;
	}
	DiyFp normalize_boundary() const {
		DiyFp res = *this;
		while (!(res.f & (0x0010000000000000ULL << 1))) {
			res.f <<= 1;
			res.e--;
		}
		res.f <<= (64 - 52 - 2);
		res.e -= (64 - 52 - 2);
		return res;
	}
	void normalized_boundaries(DiyFp *minus, DiyFp *plus) const {
		DiyFp pl = DiyFp((f << 1) + 1, e - 1).normalize_boundary();
		DiyFp mi = (f == 0x0010000000000000ULL) ? DiyFp((f << 2) - 1, e - 2) : DiyFp((f << 1) - 1, e - 1);
		mi.f <<= mi.e - pl.e;
		mi.e = pl.e;
		*plus = pl;
		*minus = mi;
	}
};

DiyFp cached_power(int e, int *K) {
	double dk = (-61 - e) * 0.30102999566398114 + 347;
	int k = int(dk);
	if (dk - k > 0.0) k++;
	unsigned index = unsigned((k >> 3) + 1);
	*K = -(-348 + int(index << 3));
	return DiyFp(kCachedPowersF[index], kCachedPowersE[index]);
}

void grisu_round(char *buffer, int len, uint64_t delta, uint64_t rest, uint64_t ten_kappa, uint64_t wp_w) {
	while (rest < wp_w && delta - rest >= ten_kappa && (rest + ten_kappa < wp_w || wp_w - rest > rest + ten_kappa - wp_w)) {
		buffer[len - 1]--;
		rest += ten_kappa;
	}
}

unsigned count_digits(uint32_t n) {
	unsigned d = 1;
	while (n >= 10) {
		n /= 10;
		++d;
	}
	return d;
}

void digit_gen(const DiyFp &W, const DiyFp &Mp, uint64_t delta, char *buffer, int *len, int *K) {
	static const uint64_t kPow10[] = { 1ULL, 10ULL, 100ULL, 1000ULL, 10000ULL, 100000ULL, 1000000ULL, 10000000ULL, 100000000ULL,
		1000000000ULL, 10000000000ULL, 100000000000ULL, 1000000000000ULL, 10000000000000ULL, 100000000000000ULL,
		1000000000000000ULL, 10000000000000000ULL, 100000000000000000ULL, 1000000000000000000ULL, 10000000000000000000ULL };
	const DiyFp one(uint64_t(1) << -Mp.e, Mp.e);
	const DiyFp wp_w = Mp - W;
	uint32_t p1 = uint32_t(Mp.f >> -one.e);
	uint64_t p2 = Mp.f & (one.f - 1);
	unsigned kappa = count_digits(p1);
	*len = 0;
	while (kappa > 0) {
		uint32_t d = uint32_t(p1 / kPow10[kappa - 1]);
		p1 = uint32_t(p1 % kPow10[kappa - 1]);
		if (d || *len) buffer[(*len)++] = char('0' + d);
		kappa--;
		uint64_t tmp = (uint64_t(p1) << -one.e) + p2;
		if (tmp <= delta) {
			*K += int(kappa);
			grisu_round(buffer, *len, delta, tmp, kPow10[kappa] << -one.e, wp_w.f);
			return;
		}
	}
	for (;;) {
		p2 *= 10;
		delta *= 10;
		char d = char(p2 >> -one.e);
		if (d || *len) buffer[(*len)++] = char('0' + d);
		p2 &= one.f - 1;
		kappa--;
		if (p2 < delta) {
			*K += int(kappa);
			int index = -int(kappa);
			grisu_round(buffer, *len, delta, p2, one.f, wp_w.f * (index < 20 ? kPow10[index] : 0));
			return;
		}
	}
}

// digits and decimal exponent K: |value| = digits * 10^K
void grisu2(double value, char *buffer, int *length, int *K) {
	const DiyFp v(value);
	DiyFp w_m, w_p;
	v.normalized_boundaries(&w_m, &w_p);
	const DiyFp c_mk = cached_power(w_p.e, K);
	const DiyFp W = v.normalize() * c_mk;
	DiyFp Wp = w_p * c_mk;
	DiyFp Wm = w_m * c_mk;
	Wm.f++;
	Wp.f--;
	digit_gen(W, Wp, Wp.f - Wm.f, buffer, length, K);
}

String repr_float(double x) {
	bool negative = std::signbit(x);
	char buffer[32];
	int len = 0, K = 0;
	grisu2(std::fabs(x), buffer, &len, &K);
	std::string digits(buffer, size_t(len));
	while (digits.size() > 1 && digits.back() == '0') {
		digits.pop_back();
		++K;
	}
	int decpt = int(digits.size()) + K;
	std::string out;
	if (decpt > 16 || decpt < -3) {
		int exponent = decpt - 1;
		out = digits.substr(0, 1);
		if (digits.size() > 1) out += "." + digits.substr(1);
		char ex[16];
		std::snprintf(ex, sizeof ex, "e%c%02d", exponent < 0 ? '-' : '+', exponent < 0 ? -exponent : exponent);
		out += ex;
	} else if (decpt <= 0) {
		out = "0." + std::string(size_t(-decpt), '0') + digits;
	} else if (size_t(decpt) >= digits.size()) {
		out = digits + std::string(size_t(decpt) - digits.size(), '0') + ".0";
	} else {
		out = digits.substr(0, size_t(decpt)) + "." + digits.substr(size_t(decpt));
	}
	return String(((negative ? "-" : "") + out).c_str());
}

String json_float(double x, bool full_precision) {
	if (std::isnan(x)) return "null";
	if (std::isinf(x)) return x < 0 ? "-1e99999" : "1e99999";
	if (x == 0) return "0.0";
	if (full_precision) return repr_float(x);
	int decimals = 14 - int(std::floor(std::log10(std::fabs(x))));
	if (decimals < 1) decimals = 1;
	if (decimals > 340) decimals = 340;
	std::string s(512, '\0');
	int n = std::snprintf(s.data(), s.size(), "%.*f", decimals, x);
	if (n >= int(s.size())) {
		s.resize(size_t(n) + 1);
		std::snprintf(s.data(), s.size(), "%.*f", decimals, x);
	}
	s.resize(size_t(n));
	while (!s.empty() && s.back() == '0') s.pop_back();
	if (!s.empty() && s.back() == '.') s += '0';
	return String(s.c_str());
}

void write_json(String &out, const Variant &v, const String &indent, const String &cur, bool sort_keys, bool full, int depth) {
	if (depth > 512) {
		out += "\"...\"";
		return;
	}
	String colon = indent.is_empty() ? ":" : ": ";
	String nl = indent.is_empty() ? "" : "\n";
	switch (v.get_type()) {
		case Variant::NIL: out += "null"; return;
		case Variant::BOOL: out += bool(v) ? "true" : "false"; return;
		case Variant::INT: out += String::num_int64(int64_t(v)); return;
		case Variant::FLOAT: out += json_float(double(v), full); return;
		case Variant::DICTIONARY: {
			Dictionary d = v;
			Array keys = d.keys();
			if (sort_keys) keys.sort();
			if (keys.is_empty()) {
				out += "{}";
				return;
			}
			out += "{" + nl;
			String inner = cur + indent;
			for (int64_t i = 0; i < keys.size(); ++i) {
				if (i) out += "," + nl;
				out += inner + "\"" + keys[i].stringify().json_escape() + "\"" + colon;
				write_json(out, d[keys[i]], indent, inner, sort_keys, full, depth + 1);
			}
			out += nl + cur + "}";
			return;
		}
		default:
			if (v.get_type() >= Variant::ARRAY) {
				Array a = v;
				if (a.is_empty()) {
					out += "[]";
					return;
				}
				out += "[" + nl;
				String inner = cur + indent;
				for (int64_t i = 0; i < a.size(); ++i) {
					if (i) out += "," + nl;
					out += inner;
					write_json(out, a[i], indent, inner, sort_keys, full, depth + 1);
				}
				out += nl + cur + "]";
				return;
			}
			out += "\"" + v.stringify().json_escape() + "\"";
	}
}

struct Parser {
	const char32_t *p, *e;
	int line = 1;
	String error;

	void ws() {
		while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
			if (*p == '\n') ++line;
			++p;
		}
	}
	bool fail(const char *message) {
		if (error.is_empty()) error = message;
		return false;
	}
	bool hex4(uint32_t &out) {
		out = 0;
		for (int i = 0; i < 4; ++i, ++p) {
			if (p >= e) return false;
			char32_t c = *p;
			int d = (c >= '0' && c <= '9') ? int(c - '0') : (c >= 'a' && c <= 'f') ? int(c - 'a' + 10) : (c >= 'A' && c <= 'F') ? int(c - 'A' + 10) : -1;
			if (d < 0) return false;
			out = out * 16 + uint32_t(d);
		}
		return true;
	}
	bool string(String &out) {
		++p; // opening quote
		std::u32string s;
		while (p < e && *p != '"') {
			char32_t c = *p++;
			if (c != '\\') {
				s += c;
				continue;
			}
			if (p >= e) return fail("Unterminated string");
			char32_t k = *p++;
			switch (k) {
				case 'b': s += '\b'; break;
				case 'f': s += '\f'; break;
				case 'n': s += '\n'; break;
				case 'r': s += '\r'; break;
				case 't': s += '\t'; break;
				case '"': case '\\': case '/': s += k; break;
				case 'u': {
					uint32_t u;
					if (!hex4(u)) return fail("Malformed hex constant in string");
					if (u >= 0xD800 && u <= 0xDBFF && p + 1 < e && p[0] == '\\' && p[1] == 'u') {
						p += 2;
						uint32_t low;
						if (!hex4(low)) return fail("Malformed hex constant in string");
						u = 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00);
					}
					s += char32_t(u);
					break;
				}
				default: s += k;
			}
		}
		if (p >= e) return fail("Unterminated string");
		++p;
		out = String(std::move(s));
		return true;
	}
	bool value(Variant &out, int depth) {
		if (depth > 512) return fail("Nesting too deep");
		ws();
		if (p >= e) return fail("Expected value, got EOF.");
		char32_t c = *p;
		if (c == '{') {
			++p;
			Dictionary d;
			ws();
			if (p < e && *p == '}') {
				++p;
				out = d;
				return true;
			}
			while (true) {
				ws();
				if (p >= e || *p != '"') return fail("Expected key");
				String key;
				if (!string(key)) return false;
				ws();
				if (p >= e || *p != ':') return fail("Expected ':'");
				++p;
				Variant item;
				if (!value(item, depth + 1)) return false;
				d[key] = item;
				ws();
				if (p < e && *p == ',') {
					++p;
					ws(); // MEASURED (Godot 4.7.1): a trailing comma is accepted
					if (p < e && *p == '}') {
						++p;
						break;
					}
					continue;
				}
				if (p < e && *p == '}') {
					++p;
					break;
				}
				return fail("Expected '}' or ','");
			}
			out = d;
			return true;
		}
		if (c == '[') {
			++p;
			Array a;
			ws();
			if (p < e && *p == ']') {
				++p;
				out = a;
				return true;
			}
			while (true) {
				Variant item;
				if (!value(item, depth + 1)) return false;
				a.push_back(item);
				ws();
				if (p < e && *p == ',') {
					++p;
					ws(); // MEASURED (Godot 4.7.1): a trailing comma is accepted
					if (p < e && *p == ']') {
						++p;
						break;
					}
					continue;
				}
				if (p < e && *p == ']') {
					++p;
					break;
				}
				return fail("Expected ']' or ','");
			}
			out = a;
			return true;
		}
		if (c == '"') {
			String s;
			if (!string(s)) return false;
			out = s;
			return true;
		}
		auto word = [&](const char32_t *w, size_t n) {
			if (size_t(e - p) >= n && std::u32string_view(p, n) == std::u32string_view(w, n)) {
				p += n;
				return true;
			}
			return false;
		};
		if (word(U"true", 4)) return out = true, true;
		if (word(U"false", 5)) return out = false, true;
		if (word(U"null", 4)) return out = Variant(), true;
		if (c == '-' || (c >= '0' && c <= '9')) {
			// Godot's tokenizer: String::to_float(ptr, &end), always a float
			const char32_t *end = p;
			out = bs::compat::godot_strtod<char32_t>(p, &end);
			p = end;
			return true;
		}
		return fail("Unexpected character");
	}
};

} // namespace

String JSON::stringify(const Variant &p_data, const String &p_indent, bool p_sort_keys, bool p_full_precision) {
	String out;
	write_json(out, p_data, p_indent, String(), p_sort_keys, p_full_precision, 0);
	return out;
}

Error JSON::parse(const String &p_json_text, bool) {
	const auto &s = p_json_text.bs_u32();
	Parser parser{ s.data(), s.data() + s.size() };
	Variant result;
	bool ok = parser.value(result, 0);
	if (ok) {
		parser.ws();
		if (parser.p != parser.e) ok = parser.fail("Expected 'EOF'");
	}
	error_message = ok ? String() : parser.error;
	error_line = ok ? 0 : parser.line;
	data = ok ? result : Variant();
	return ok ? OK : ERR_PARSE_ERROR;
}

Variant JSON::parse_string(const String &p_json_string) {
	Ref<JSON> json;
	json.instantiate();
	return json->parse(p_json_string) == OK ? json->get_data() : Variant();
}

} // namespace godot
