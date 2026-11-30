#include "fullrun_py.h"

#include "fullrun_pb.h"
#include "fullrun_py_random.h"

#include <godot_cpp/variant/packed_string_array.hpp>

#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <cerrno>
#include <cstring>

using namespace godot;

namespace fullrun {
namespace py {

// Objects/floatobject.c float___round___impl, no digits
int64_t round(double x) {
	double rounded = std::round(x);
	if (std::fabs(x - rounded) == 0.5) {
		rounded = 2.0 * std::round(x / 2.0);
	}
	return (int64_t)rounded;
}

// Objects/floatobject.c _float_div_mod
static void float_divmod(double vx, double wx, double *floordiv, double *mod) {
	double m = std::fmod(vx, wx);
	double div = (vx - m) / wx;
	if (m != 0.0) {
		if ((wx < 0) != (m < 0)) {
			m += wx;
			div -= 1.0;
		}
	} else {
		m = std::copysign(0.0, wx);
	}
	double fd;
	if (div != 0.0) {
		fd = std::floor(div);
		if (div - fd > 0.5) {
			fd += 1.0;
		}
	} else {
		fd = std::copysign(0.0, vx / wx);
	}
	*floordiv = fd;
	*mod = m;
}

double floordiv(double a, double b) {
	double q, r;
	float_divmod(a, b, &q, &r);
	return q;
}

double mod(double a, double b) {
	double q, r;
	float_divmod(a, b, &q, &r);
	return r;
}

// Modules/mathmodule.c vector_norm (3.12), for math.hypot / math.dist
namespace {
struct DoubleLength {
	double hi, lo;
};
inline DoubleLength dl_fast_sum(double a, double b) {
	double x = a + b;
	double z = x - a;
	double y = b - z;
	return { x, y };
}
inline DoubleLength dl_mul(double x, double y) {
	double z = x * y;
	double zz = std::fma(x, y, -z);
	return { z, zz };
}
double vector_norm(int n, double *vec, double max, bool found_nan) {
	if (std::isinf(max)) {
		return max;
	}
	if (found_nan) {
		return NAN;
	}
	if (max == 0.0 || n <= 1) {
		return max;
	}
	int max_e;
	std::frexp(max, &max_e);
	if (max_e < -1023) {
		for (int i = 0; i < n; i++) {
			vec[i] /= DBL_MIN;
		}
		return DBL_MIN * vector_norm(n, vec, max / DBL_MIN, found_nan);
	}
	double scale = std::ldexp(1.0, -max_e);
	double csum = 1.0, frac1 = 0.0, frac2 = 0.0;
	for (int i = 0; i < n; i++) {
		double x = vec[i] * scale;
		DoubleLength pr = dl_mul(x, x);
		DoubleLength sm = dl_fast_sum(csum, pr.hi);
		csum = sm.hi;
		frac1 += pr.lo;
		frac2 += sm.lo;
	}
	double h = std::sqrt(csum - 1.0 + (frac1 + frac2));
	DoubleLength pr = dl_mul(-h, h);
	DoubleLength sm = dl_fast_sum(csum, pr.hi);
	csum = sm.hi;
	frac1 += pr.lo;
	frac2 += sm.lo;
	double x = csum - 1.0 + (frac1 + frac2);
	h += x / (2.0 * h);
	return h / scale;
}
} // namespace

double hypot(double x, double y) {
	double vec[2] = { std::fabs(x), std::fabs(y) };
	bool found_nan = std::isnan(vec[0]) || std::isnan(vec[1]);
	double max = std::max(vec[0], vec[1]);
	return vector_norm(2, vec, max, found_nan);
}

// --- json.loads ----------------------------------------------------------------------

namespace {

struct Parser {
	const char *p;
	const char *end;
	std::string *error;

	void fail(const char *what) {
		if (error != nullptr && error->empty()) {
			*error = what;
		}
		p = end;
	}
	void ws() {
		while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
			p++;
		}
	}
	bool lit(const char *s) {
		size_t n = strlen(s);
		if ((size_t)(end - p) >= n && memcmp(p, s, n) == 0) {
			p += n;
			return true;
		}
		return false;
	}
	static void put_utf8(std::string &out, uint32_t c) {
		if (c < 0x80) {
			out += (char)c;
		} else if (c < 0x800) {
			out += (char)(0xC0 | (c >> 6));
			out += (char)(0x80 | (c & 0x3F));
		} else if (c < 0x10000) {
			out += (char)(0xE0 | (c >> 12));
			out += (char)(0x80 | ((c >> 6) & 0x3F));
			out += (char)(0x80 | (c & 0x3F));
		} else {
			out += (char)(0xF0 | (c >> 18));
			out += (char)(0x80 | ((c >> 12) & 0x3F));
			out += (char)(0x80 | ((c >> 6) & 0x3F));
			out += (char)(0x80 | (c & 0x3F));
		}
	}
	uint32_t hex4() {
		if (end - p < 4) {
			fail("bad \\u escape");
			return 0;
		}
		uint32_t v = 0;
		for (int i = 0; i < 4; i++) {
			char c = *p++;
			v <<= 4;
			if (c >= '0' && c <= '9') {
				v |= (uint32_t)(c - '0');
			} else if (c >= 'a' && c <= 'f') {
				v |= (uint32_t)(c - 'a' + 10);
			} else if (c >= 'A' && c <= 'F') {
				v |= (uint32_t)(c - 'A' + 10);
			} else {
				fail("bad \\u escape");
				return 0;
			}
		}
		return v;
	}
	std::string string_raw() {
		std::string out;
		p++; // opening quote
		while (p < end && *p != '"') {
			if (*p == '\\') {
				p++;
				if (p >= end) {
					break;
				}
				char c = *p++;
				switch (c) {
					case '"': out += '"'; break;
					case '\\': out += '\\'; break;
					case '/': out += '/'; break;
					case 'b': out += '\b'; break;
					case 'f': out += '\f'; break;
					case 'n': out += '\n'; break;
					case 'r': out += '\r'; break;
					case 't': out += '\t'; break;
					case 'u': {
						uint32_t c1 = hex4();
						if (c1 >= 0xD800 && c1 < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
							const char *save = p;
							p += 2;
							uint32_t c2 = hex4();
							if (c2 >= 0xDC00 && c2 < 0xE000) {
								c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
							} else {
								p = save;
							}
						}
						put_utf8(out, c1);
						break;
					}
					default: fail("bad escape"); return out;
				}
			} else {
				out += *p++;
			}
		}
		if (p >= end) {
			fail("unterminated string");
			return out;
		}
		p++; // closing quote
		return out;
	}
	Variant number() {
		const char *start = p;
		bool is_float = false;
		if (*p == '-') {
			p++;
		}
		if (lit("Infinity")) {
			return start[0] == '-' ? -INFINITY : INFINITY;
		}
		while (p < end && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' || *p == '+' || *p == '-')) {
			if (*p == '.' || *p == 'e' || *p == 'E') {
				is_float = true;
			}
			p++;
		}
		std::string text(start, (size_t)(p - start));
		if (is_float) {
			return std::strtod(text.c_str(), nullptr);
		}
		errno = 0;
		long long v = std::strtoll(text.c_str(), nullptr, 10);
		if (errno == ERANGE) {
			// a Python int past 64 bits: kept as the nearest float
			return std::strtod(text.c_str(), nullptr);
		}
		return (int64_t)v;
	}
	Variant value() {
		ws();
		if (p >= end) {
			fail("unexpected end");
			return Variant();
		}
		char c = *p;
		if (c == '{') {
			p++;
			Dictionary d;
			ws();
			if (p < end && *p == '}') {
				p++;
				return d;
			}
			while (p < end) {
				ws();
				if (p >= end || *p != '"') {
					fail("expected key");
					return Variant();
				}
				std::string key = string_raw();
				ws();
				if (p >= end || *p != ':') {
					fail("expected :");
					return Variant();
				}
				p++;
				Variant v = value();
				d[str(key)] = v;
				ws();
				if (p < end && *p == ',') {
					p++;
					continue;
				}
				if (p < end && *p == '}') {
					p++;
					return d;
				}
				fail("expected , or }");
				return Variant();
			}
			return d;
		}
		if (c == '[') {
			p++;
			Array a;
			ws();
			if (p < end && *p == ']') {
				p++;
				return a;
			}
			while (p < end) {
				a.push_back(value());
				ws();
				if (p < end && *p == ',') {
					p++;
					continue;
				}
				if (p < end && *p == ']') {
					p++;
					return a;
				}
				fail("expected , or ]");
				return Variant();
			}
			return a;
		}
		if (c == '"') {
			return str(string_raw());
		}
		if (lit("true")) {
			return true;
		}
		if (lit("false")) {
			return false;
		}
		if (lit("null")) {
			return Variant();
		}
		if (lit("NaN")) {
			return NAN;
		}
		if (c == '-' || (c >= '0' && c <= '9') || c == 'I') {
			if (c == 'I' && lit("Infinity")) {
				return INFINITY;
			}
			return number();
		}
		fail("unexpected character");
		return Variant();
	}
};

} // namespace

Variant json_loads(const char *text, size_t size, std::string *error) {
	Parser parser{ text, text + size, error };
	Variant v = parser.value();
	return v;
}

Variant json_loads(const PackedByteArray &bytes, std::string *error) {
	return json_loads((const char *)bytes.ptr(), (size_t)bytes.size(), error);
}

namespace {

void dump_string(std::string &out, const String &s) {
	out += '"';
	std::string u = utf8(s);
	const unsigned char *p = (const unsigned char *)u.data();
	size_t n = u.size();
	for (size_t i = 0; i < n;) {
		uint32_t c = p[i];
		size_t len = 1;
		if (c >= 0xF0 && i + 3 < n + 0) {
			c = ((c & 0x07) << 18) | ((p[i + 1] & 0x3F) << 12) | ((p[i + 2] & 0x3F) << 6) | (p[i + 3] & 0x3F);
			len = 4;
		} else if (c >= 0xE0) {
			c = ((c & 0x0F) << 12) | ((p[i + 1] & 0x3F) << 6) | (p[i + 2] & 0x3F);
			len = 3;
		} else if (c >= 0xC0) {
			c = ((c & 0x1F) << 6) | (p[i + 1] & 0x3F);
			len = 2;
		}
		i += len;
		char buf[16];
		switch (c) {
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			case '\b': out += "\\b"; break;
			case '\f': out += "\\f"; break;
			default:
				if (c < 0x20 || (c >= 0x7F && c < 0x10000)) {
					snprintf(buf, sizeof(buf), "\\u%04x", c);
					out += buf;
				} else if (c >= 0x10000) {
					uint32_t v = c - 0x10000;
					snprintf(buf, sizeof(buf), "\\u%04x\\u%04x", 0xD800 + (v >> 10), 0xDC00 + (v & 0x3FF));
					out += buf;
				} else {
					out += (char)c;
				}
		}
	}
	out += '"';
}

std::string float_text(double x) {
	if (std::isnan(x)) {
		return "NaN";
	}
	if (std::isinf(x)) {
		return x < 0 ? "-Infinity" : "Infinity";
	}
	return float_repr(x);
}

void dump(std::string &out, const Variant &v, bool sort_keys, bool compact) {
	const char *item_sep = compact ? "," : ", ";
	const char *key_sep = compact ? ":" : ": ";
	switch (v.get_type()) {
		case Variant::NIL: out += "null"; return;
		case Variant::BOOL: out += (bool)v ? "true" : "false"; return;
		case Variant::INT: out += std::to_string((int64_t)v); return;
		case Variant::FLOAT: out += float_text((double)v); return;
		case Variant::STRING:
		case Variant::STRING_NAME: dump_string(out, (String)v); return;
		case Variant::ARRAY: {
			const Array &a = v;
			out += '[';
			for (int64_t i = 0; i < a.size(); i++) {
				if (i) out += item_sep;
				dump(out, a[i], sort_keys, compact);
			}
			out += ']';
			return;
		}
		case Variant::DICTIONARY: {
			const Dictionary &d = v;
			Array keys = d.keys();
			std::vector<std::pair<std::string, Variant>> rows;
			for (int64_t i = 0; i < keys.size(); i++) {
				// json.dumps writes an int, float, bool or None key as its JSON text
				Variant k = keys[i];
				std::string text;
				if (k.get_type() == Variant::STRING || k.get_type() == Variant::STRING_NAME) {
					text = utf8((String)k);
				} else if (k.get_type() == Variant::BOOL) {
					text = (bool)k ? "true" : "false";
				} else if (k.get_type() == Variant::NIL) {
					text = "null";
				} else if (k.get_type() == Variant::FLOAT) {
					text = float_text((double)k);
				} else {
					text = std::to_string((int64_t)k);
				}
				rows.emplace_back(text, d[k]);
			}
			if (sort_keys) {
				std::stable_sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
			}
			out += '{';
			for (size_t i = 0; i < rows.size(); i++) {
				if (i) out += item_sep;
				dump_string(out, str(rows[i].first));
				out += key_sep;
				dump(out, rows[i].second, sort_keys, compact);
			}
			out += '}';
			return;
		}
		default: dump_string(out, v.stringify()); return;
	}
}

} // namespace

std::string json_dumps(const Variant &value, bool sort_keys, bool compact) {
	std::string out;
	dump(out, value, sort_keys, compact);
	return out;
}

std::string sha256_hex(const std::string &text) {
	auto d = sha256((const uint8_t *)text.data(), text.size());
	static const char *hex = "0123456789abcdef";
	std::string out;
	for (uint8_t b : d) {
		out += hex[b >> 4];
		out += hex[b & 15];
	}
	return out;
}

Variant deepcopy(const Variant &value) {
	switch (value.get_type()) {
		case Variant::DICTIONARY:
			return ((const Dictionary &)value).duplicate(true);
		case Variant::ARRAY:
			return ((const Array &)value).duplicate(true);
		default:
			return value;
	}
}

std::string utf8(const String &s) {
	// ASCII (vids, keys, ops: nearly every call): the bytes are the characters,
	// copied straight from the String, with no CharString on Godot's heap
	// (MEASURED 2026-11-10: ~8 % of a Cathedral room's kernel step, SC lag
	// session). Anything else goes through String::utf8 as before.
	const int64_t n = s.length();
	if (n == 0) {
		return std::string();
	}
	const char32_t *p = s.ptr();
	std::string out((size_t)n, '\0');
	for (int64_t i = 0; i < n; i++) {
		const char32_t c = p[i];
		if (c == 0 || c >= 0x80) {
			CharString cs = s.utf8();
			return std::string(cs.get_data(), (size_t)cs.length());
		}
		out[(size_t)i] = (char)c;
	}
	return out;
}

bool truthy(const Variant &v) {
	switch (v.get_type()) {
		case Variant::NIL: return false;
		case Variant::BOOL: return (bool)v;
		case Variant::INT: return (int64_t)v != 0;
		case Variant::FLOAT: return (double)v != 0.0;
		case Variant::STRING: return !((String)v).is_empty();
		case Variant::DICTIONARY: return !((Dictionary)v).is_empty();
		case Variant::ARRAY: return !((Array)v).is_empty();
		default: return v.booleanize();
	}
}

bool less(const Variant &a, const Variant &b) {
	Variant::Type ta = a.get_type(), tb = b.get_type();
	bool na = ta == Variant::INT || ta == Variant::FLOAT || ta == Variant::BOOL;
	bool nb = tb == Variant::INT || tb == Variant::FLOAT || tb == Variant::BOOL;
	if (na && nb) {
		if (ta != Variant::FLOAT && tb != Variant::FLOAT) {
			return (int64_t)a < (int64_t)b;
		}
		return (double)a < (double)b;
	}
	if (ta == Variant::STRING && tb == Variant::STRING) {
		// code point order, as Python compares str
		return utf8((String)a) < utf8((String)b);
	}
	if (ta == Variant::ARRAY && tb == Variant::ARRAY) {
		const Array &x = a;
		const Array &y = b;
		int64_t n = std::min(x.size(), y.size());
		for (int64_t i = 0; i < n; i++) {
			if (less(x[i], y[i])) {
				return true;
			}
			if (less(y[i], x[i])) {
				return false;
			}
		}
		return x.size() < y.size();
	}
	return false;
}

Array sorted(const Array &values) {
	std::vector<Variant> v;
	for (int64_t i = 0; i < values.size(); i++) {
		v.push_back(values[i]);
	}
	std::stable_sort(v.begin(), v.end(), [](const Variant &a, const Variant &b) { return less(a, b); });
	Array out;
	for (const Variant &x : v) {
		out.push_back(x);
	}
	return out;
}

Array sorted_keys(const Dictionary &d) {
	return sorted(d.keys());
}

} // namespace py

// --- the reference archive -----------------------------------------------------------

// the open archives' tables, read and filled from the kernel thread and the
// main thread (StarBreakProtocol::open)
static std::mutex &archives_lock() {
	static std::mutex *lock = new std::mutex();
	return *lock;
}

std::shared_ptr<Archive> Archive::open(const std::string &name) {
	std::lock_guard<std::mutex> locked(archives_lock());
	static std::map<std::string, std::weak_ptr<Archive>> open_archives;
	auto found = open_archives.find(name);
	if (found != open_archives.end()) {
		if (auto alive = found->second.lock()) {
			return alive;
		}
	}
	auto archive = std::make_shared<Archive>();
	archive->zip.instantiate();
	String path = String("res://runtime/") + py::str(name);
	if (archive->zip->open(path) != OK) {
		archive->error = "Could not open the reference archive " + name;
		return archive;
	}
	PackedStringArray names = archive->zip->get_files();
	for (int64_t i = 0; i < names.size(); i++) {
		std::string entry = py::utf8(names[i]);
		archive->files[entry] = entry;
	}
	open_archives[name] = archive;
	return archive;
}

std::shared_ptr<Archive> Archive::open_variant(const std::string &name, const std::string &key, Transform transform,
		ReadTransform read_transform) {
	std::lock_guard<std::mutex> locked(archives_lock());
	static std::map<std::string, std::weak_ptr<Archive>> variants;
	std::string id = name + "#" + key;
	auto found = variants.find(id);
	if (found != variants.end()) {
		if (auto alive = found->second.lock()) {
			return alive;
		}
	}
	auto archive = std::make_shared<Archive>();
	archive->zip.instantiate();
	String path = String("res://runtime/") + py::str(name);
	if (archive->zip->open(path) != OK) {
		archive->error = "Could not open the reference archive " + name;
		return archive;
	}
	PackedStringArray names = archive->zip->get_files();
	for (int64_t i = 0; i < names.size(); i++) {
		std::string entry = py::utf8(names[i]);
		archive->files[entry] = entry;
	}
	archive->transform = std::move(transform);
	archive->read_transform = std::move(read_transform);
	variants[id] = archive;
	return archive;
}

bool Archive::has(const std::string &path) const {
	return files.count(path) > 0;
}

PackedByteArray Archive::read(const std::string &path) const {
	if (!has(path) || zip.is_null()) {
		return PackedByteArray();
	}
	std::lock_guard<std::mutex> locked(lock);
	PackedByteArray bytes = zip->read_file(py::str(path));
	if (read_transform) {
		read_transform(bytes, path);
	}
	return bytes;
}

const Variant &Archive::json(const std::string &path) {
	std::lock_guard<std::mutex> locked(lock);
	auto found = cache.find(path);
	if (found != cache.end()) {
		return found->second;
	}
	std::string parse_error;
	PackedByteArray bytes = has(path) && zip.is_valid() ? zip->read_file(py::str(path)) : PackedByteArray();
	Variant value = py::json_loads(bytes, &parse_error);
	if (!parse_error.empty() && error.empty()) {
		error = path + ": " + parse_error;
	}
	if (transform && parse_error.empty()) {
		transform(value, path);
	}
	return cache.emplace(path, value).first->second;
}

std::vector<std::string> Archive::list(const std::string &directory) const {
	std::vector<std::string> out;
	std::string prefix = directory.empty() || directory.back() == '/' ? directory : directory + "/";
	for (const auto &entry : files) {
		if (entry.first.compare(0, prefix.size(), prefix) == 0 && entry.first.size() > prefix.size()
				&& entry.first.back() != '/') {
			out.push_back(entry.first);
		}
	}
	return out;
}

} // namespace fullrun
