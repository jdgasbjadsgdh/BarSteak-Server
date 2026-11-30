#include "world_json.h"

#include "godot_strtod.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <string_view>

using godot::Array;
using godot::Dictionary;
using godot::String;
using godot::Variant;

namespace {

struct Reader {
	const char *p, *e;
	std::string error;
	std::string scratch;

	bool fail(const char *message) {
		if (error.empty()) error = message;
		return false;
	}
	void ws() {
		while (p < e && (unsigned char)*p <= 32) ++p; // Godot skips any char <= 32
	}
	static int hex(char c) {
		return (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
	}
	static void put(std::string &out, uint32_t c) {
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
	bool string(String &out) {
		++p;
		const char *start = p;
		while (p < e && *p != '"' && *p != '\\') ++p;
		if (p < e && *p == '"') { // no escapes: decode in place
			out = String::utf8(start, int64_t(p - start));
			++p;
			return true;
		}
		scratch.assign(start, size_t(p - start));
		while (p < e && *p != '"') {
			char c = *p++;
			if (c != '\\') {
				scratch += c;
				continue;
			}
			if (p >= e) return fail("Unterminated string");
			char k = *p++;
			switch (k) {
				case 'b': scratch += '\b'; break;
				case 'f': scratch += '\f'; break;
				case 'n': scratch += '\n'; break;
				case 'r': scratch += '\r'; break;
				case 't': scratch += '\t'; break;
				case 'u': {
					auto four = [&](uint32_t &v) {
						v = 0;
						for (int i = 0; i < 4; ++i) {
							if (p >= e || hex(*p) < 0) return false;
							v = v * 16 + uint32_t(hex(*p++));
						}
						return true;
					};
					uint32_t u;
					if (!four(u)) return fail("Malformed hex constant in string");
					if (u >= 0xD800 && u <= 0xDBFF && e - p >= 2 && p[0] == '\\' && p[1] == 'u') {
						p += 2;
						uint32_t low;
						if (!four(low)) return fail("Malformed hex constant in string");
						u = 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00);
					}
					put(scratch, u);
					break;
				}
				default: scratch += k;
			}
		}
		if (p >= e) return fail("Unterminated string");
		++p;
		out = String::utf8(scratch.data(), int64_t(scratch.size()));
		return true;
	}
	bool value(Variant &out, int depth) {
		if (depth > 512) return fail("Nesting too deep");
		ws();
		if (p >= e) return fail("Expected value, got EOF.");
		switch (*p) {
			case '{': {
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
					d[key] = std::move(item);
					ws();
					if (p < e && *p == ',') {
						++p;
						// MEASURED (Godot 4.7.1): a trailing comma is accepted ({"a": 1,})
						ws();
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
			case '[': {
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
						// MEASURED (Godot 4.7.1): a trailing comma is accepted ([1,])
						ws();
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
			case '"': {
				String s;
				if (!string(s)) return false;
				out = s;
				return true;
			}
			case 't':
				if (e - p >= 4 && std::string_view(p, 4) == "true") return p += 4, out = true, true;
				return fail("Unexpected identifier");
			case 'f':
				if (e - p >= 5 && std::string_view(p, 5) == "false") return p += 5, out = false, true;
				return fail("Unexpected identifier");
			case 'n':
				if (e - p >= 4 && std::string_view(p, 4) == "null") return p += 4, out = Variant(), true;
				return fail("Unexpected identifier");
			default:
				if (*p == '-' || (*p >= '0' && *p <= '9')) {
					// The text is not NUL-terminated at the number; copy the token.
					const char *q = p;
					while (q < e && (*q == '-' || *q == '+' || *q == '.' || *q == 'e' || *q == 'E' || (*q >= '0' && *q <= '9'))) ++q;
					scratch.assign(p, size_t(q - p));
					const char *end = scratch.c_str();
					out = barsteak::godot_strtod<char>(scratch.c_str(), &end);
					p += end - scratch.c_str();
					return true;
				}
				return fail("Unexpected character");
		}
	}
};

} // namespace

Variant WorldJson::parse_utf8(const char *p_text, size_t p_size, std::string *r_error) {
	// get_string_from_utf8 stops at the first NUL
	size_t n = 0;
	while (n < p_size && p_text[n]) ++n;
	Reader reader{ p_text, p_text + n };
	Variant out;
	bool ok = reader.value(out, 0);
	if (ok) {
		reader.ws();
		if (reader.p != reader.e) ok = reader.fail("Expected 'EOF'");
	}
	if (r_error) *r_error = ok ? std::string() : reader.error;
	return ok ? out : Variant();
}

Variant WorldJson::parse(const godot::PackedByteArray &p_utf8) {
	return parse_utf8(reinterpret_cast<const char *>(p_utf8.ptr()), size_t(p_utf8.size()));
}

Variant WorldJson::parse_gz(const godot::PackedByteArray &p_gzip) {
	const godot::PackedByteArray raw = p_gzip.decompress_dynamic(-1, godot::FileAccess::COMPRESSION_GZIP);
	return parse(raw);
}

void WorldJson::_bind_methods() {
	godot::ClassDB::bind_static_method("WorldJson", godot::D_METHOD("parse", "utf8"), &WorldJson::parse);
	godot::ClassDB::bind_static_method("WorldJson", godot::D_METHOD("parse_gz", "gzip"), &WorldJson::parse_gz);
}
