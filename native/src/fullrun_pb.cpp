#include "fullrun_pb.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

using namespace godot;

namespace fullrun {

// --- Python's str / repr / base64 ------------------------------------------------------

namespace py {

std::string float_repr(double x) {
	if (std::isnan(x)) {
		return "nan";
	}
	if (std::isinf(x)) {
		return x < 0 ? "-inf" : "inf";
	}
	if (x == 0.0) {
		return std::signbit(x) ? "-0.0" : "0.0";
	}
	// the shortest digits that read back as x (repr's 'r' mode)
	char buf[64];
	int prec = 1;
	for (; prec <= 17; prec++) {
		snprintf(buf, sizeof(buf), "%.*e", prec - 1, x);
		if (std::strtod(buf, nullptr) == x) {
			break;
		}
	}
	std::string s(buf);
	bool negative = s[0] == '-';
	if (negative) {
		s = s.substr(1);
	}
	size_t e = s.find('e');
	std::string mantissa = s.substr(0, e);
	int exponent = std::atoi(s.c_str() + e + 1);
	std::string digits;
	for (char c : mantissa) {
		if (c != '.') {
			digits += c;
		}
	}
	while (digits.size() > 1 && digits.back() == '0') {
		digits.pop_back();
	}
	int decpt = exponent + 1;
	std::string out;
	if (decpt <= -4 || decpt > 16) {
		out = digits.substr(0, 1);
		if (digits.size() > 1) {
			out += "." + digits.substr(1);
		}
		char eb[16];
		snprintf(eb, sizeof(eb), "e%c%02d", exponent < 0 ? '-' : '+', std::abs(exponent));
		out += eb;
	} else if (decpt <= 0) {
		out = "0." + std::string((size_t)(-decpt), '0') + digits;
	} else if ((size_t)decpt >= digits.size()) {
		out = digits + std::string((size_t)decpt - digits.size(), '0') + ".0";
	} else {
		out = digits.substr(0, (size_t)decpt) + "." + digits.substr((size_t)decpt);
	}
	return negative ? "-" + out : out;
}

String to_str(const Variant &v) {
	switch (v.get_type()) {
		case Variant::NIL: return "None";
		case Variant::BOOL: return (bool)v ? "True" : "False";
		case Variant::INT: return String::num_int64((int64_t)v);
		case Variant::FLOAT: return str(float_repr((double)v));
		case Variant::STRING: return (String)v;
		default: return v.stringify();
	}
}

static const char *B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

String b64encode(const uint8_t *data, size_t size) {
	std::string out;
	for (size_t i = 0; i < size; i += 3) {
		uint32_t n = (uint32_t)data[i] << 16;
		if (i + 1 < size) {
			n |= (uint32_t)data[i + 1] << 8;
		}
		if (i + 2 < size) {
			n |= data[i + 2];
		}
		out += B64[(n >> 18) & 63];
		out += B64[(n >> 12) & 63];
		out += i + 1 < size ? B64[(n >> 6) & 63] : '=';
		out += i + 2 < size ? B64[n & 63] : '=';
	}
	return str(out);
}

std::vector<uint8_t> b64decode(const String &text) {
	std::string s = utf8(text);
	std::vector<uint8_t> out;
	uint32_t acc = 0;
	int bits = 0;
	for (char c : s) {
		const char *at = strchr(B64, c);
		if (c == '=' || at == nullptr || c == 0) {
			continue;
		}
		acc = acc << 6 | (uint32_t)(at - B64);
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			out.push_back((uint8_t)(acc >> bits));
		}
	}
	return out;
}

} // namespace py

// --- loading ---------------------------------------------------------------------------

namespace {

Layouts::Kind kind_of(const String &k) {
	if (k == "uint32") return Layouts::UINT32;
	if (k == "int32") return Layouts::INT32;
	if (k == "sint32") return Layouts::SINT32;
	if (k == "bool") return Layouts::BOOL;
	if (k == "float") return Layouts::FLOAT;
	if (k == "double") return Layouts::DOUBLE;
	if (k == "stringPointer") return Layouts::STRING_POINTER;
	if (k == "messagePointer") return Layouts::MESSAGE_POINTER;
	if (k == "repeatedString") return Layouts::REPEATED_STRING;
	if (k == "repeatedMessage") return Layouts::REPEATED_MESSAGE;
	if (k == "repeatedScalar") return Layouts::REPEATED_SCALAR;
	return Layouts::UNKNOWN;
}

inline bool varint_kind(Layouts::Kind k) {
	return k == Layouts::UINT32 || k == Layouts::INT32 || k == Layouts::SINT32 || k == Layouts::BOOL;
}

std::string strip_trailing_underscores(const std::string &s) {
	size_t end = s.size();
	while (end > 0 && s[end - 1] == '_') {
		end--;
	}
	return s.substr(0, end);
}

} // namespace

std::shared_ptr<Layouts> Layouts::load(Archive &archive) {
	auto out = std::make_shared<Layouts>();
	Dictionary document = archive.json("plugins/runtime_pb_layouts.json");
	out->types = py::deepcopy(document.get("types", Dictionary()));
	out->enums = document.get("enums", Dictionary());
	Dictionary signed_fields;
	if (archive.has("localserver/signed_wire_overrides.json")) {
		signed_fields = py::get(archive.json("localserver/signed_wire_overrides.json"), "fields", Dictionary());
	}
	// BUILTIN_WIRE_OVERRIDES and wire_overrides.json
	std::map<std::string, int> wire;
	wire["Connect.hid_"] = 5;
	wire["Connect.enckey_"] = 5;
	wire["Connect.sessionid_"] = 5;
	// Mac 1.14.6 GeneralUpdate_ScreenFlash::MergePartialFromCodedStream
	// 0x1001534c5 requires wire 5 for field 4 (colour), not uint32 varint.
	// The retained layout knows its storage type but omitted this wire override.
	wire["GeneralUpdate_ScreenFlash.color_"] = 5;
	if (archive.has("localserver/wire_overrides.json")) {
		Dictionary overrides = archive.json("localserver/wire_overrides.json");
		Array keys = overrides.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			wire[py::utf8(keys[i])] = (int)(int64_t)overrides[keys[i]];
		}
	}
	Array names = out->types.keys();
	for (int64_t i = 0; i < names.size(); i++) {
		String type_name = names[i];
		Dictionary item = out->types[type_name];
		Array fields = item.get("fields", Array());
		Type t;
		for (int64_t j = 0; j < fields.size(); j++) {
			Dictionary f = fields[j];
			Field spec;
			spec.name = f.get("name", "");
			spec.number = (int)(int64_t)f.get("number", 0);
			spec.kind = kind_of(f.get("kind", ""));
			spec.item = py::utf8(f.get("item", ""));
			std::string full = py::utf8(type_name) + "." + py::utf8(spec.name);
			if (signed_fields.has(py::str(full))) {
				if (spec.kind == REPEATED_SCALAR) {
					spec.item = "sint32";
					f["item"] = "sint32";
				} else {
					spec.kind = SINT32;
					f["kind"] = "sint32";
				}
			}
			auto w = wire.find(full);
			if (w != wire.end()) {
				spec.wire_override = w->second;
			}
			// {number: spec}: a repeated number keeps the later spec
			t.by_number[spec.number] = spec;
			t.order.push_back(spec.number);
		}
		for (const auto &entry : t.by_number) {
			std::string name = py::utf8(entry.second.name);
			t.by_name.emplace(name, entry.first);
			t.by_name.emplace(strip_trailing_underscores(name), entry.first);
		}
		out->type_map[py::utf8(type_name)] = std::move(t);
	}
	return out;
}

const Layouts::Type *Layouts::type(const std::string &name) const {
	auto found = type_map.find(name);
	return found == type_map.end() ? nullptr : &found->second;
}

const Layouts::Field *Layouts::resolve(const Type &t, const Variant &key) const {
	if (key.get_type() == Variant::INT) {
		auto f = t.by_number.find((int)(int64_t)key);
		return f == t.by_number.end() ? nullptr : &f->second;
	}
	auto n = t.by_name.find(py::utf8(py::to_str(key)));
	if (n == t.by_name.end()) {
		return nullptr;
	}
	return &t.by_number.at(n->second);
}

// --- encode ----------------------------------------------------------------------------

namespace {

void put_varint(std::vector<uint8_t> &out, uint64_t value) {
	while (true) {
		uint8_t byte = value & 0x7f;
		value >>= 7;
		if (value) {
			out.push_back(byte | 0x80);
		} else {
			out.push_back(byte);
			return;
		}
	}
}

void put_tag(std::vector<uint8_t> &out, int number, int wire_type) {
	put_varint(out, ((uint64_t)number << 3) | (uint64_t)wire_type);
}

void put_fixed32(std::vector<uint8_t> &out, uint32_t v) {
	for (int i = 0; i < 4; i++) {
		out.push_back((uint8_t)(v >> (i * 8)));
	}
}

void put_fixed64(std::vector<uint8_t> &out, uint64_t v) {
	for (int i = 0; i < 8; i++) {
		out.push_back((uint8_t)(v >> (i * 8)));
	}
}

// int(value)
int64_t py_int(const Variant &v) {
	switch (v.get_type()) {
		case Variant::BOOL: return (bool)v ? 1 : 0;
		case Variant::INT: return (int64_t)v;
		case Variant::FLOAT: return (int64_t)(double)v;
		case Variant::STRING: return ((String)v).strip_edges().to_int();
		default: return 0;
	}
}

double py_float(const Variant &v) {
	switch (v.get_type()) {
		case Variant::BOOL: return (bool)v ? 1.0 : 0.0;
		case Variant::INT: return (double)(int64_t)v;
		case Variant::FLOAT: return (double)v;
		case Variant::STRING: return std::strtod(py::utf8((String)v).c_str(), nullptr);
		default: return 0.0;
	}
}

std::vector<uint8_t> string_bytes(const Variant &value) {
	if (value.get_type() == Variant::DICTIONARY && ((Dictionary)value).has("raw")) {
		return py::b64decode(((Dictionary)value)["raw"]);
	}
	if (value.get_type() == Variant::PACKED_BYTE_ARRAY) {
		PackedByteArray b = value;
		return std::vector<uint8_t>(b.ptr(), b.ptr() + b.size());
	}
	std::string s = py::utf8(py::to_str(value));
	return std::vector<uint8_t>(s.begin(), s.end());
}

uint32_t zigzag32(int64_t value) {
	// ((value << 1) ^ (value >> 31)) & 0xffffffff
	return (uint32_t)(((uint64_t)value << 1) ^ (uint64_t)(value >> 31));
}

} // namespace

void Layouts::encode_field(std::vector<uint8_t> &out, const Field &spec, const Variant &value_in, std::string *error) const {
	Variant value = value_in;
	if (value.get_type() == Variant::NIL) {
		return;
	}
	Kind kind = spec.kind;
	int number = spec.number;
	if (varint_kind(kind) && value.get_type() == Variant::DICTIONARY) {
		Dictionary d = value;
		if (d.has("value") && ((Variant)d["value"]).get_type() == Variant::INT) {
			value = d["value"];
		}
	}
	if (spec.wire_override == 5 && varint_kind(kind)) {
		put_tag(out, number, 5);
		put_fixed32(out, (uint32_t)(uint64_t)py_int(value));
		return;
	}
	if (spec.wire_override == 1 && varint_kind(kind)) {
		put_tag(out, number, 1);
		put_fixed64(out, (uint64_t)py_int(value));
		return;
	}
	if (varint_kind(kind)) {
		if (value.get_type() == Variant::DICTIONARY && ((Dictionary)value).has("value")) {
			value = ((Dictionary)value)["value"];
		}
		put_tag(out, number, 0);
		int64_t v = py_int(value);
		if (kind == SINT32) {
			put_varint(out, zigzag32(v));
		} else {
			put_varint(out, (uint64_t)v);
		}
		return;
	}
	if (kind == FLOAT) {
		double d = py_float(value);
		if (std::isfinite(d) && std::fabs(d) > 3.4028234663852886e38 && (float)d == INFINITY) {
			if (error != nullptr && error->empty()) {
				*error = "float too large to pack with f format";
			}
			return;
		}
		put_tag(out, number, 5);
		float f = (float)d;
		uint32_t bits;
		memcpy(&bits, &f, 4);
		put_fixed32(out, bits);
		return;
	}
	if (kind == DOUBLE) {
		put_tag(out, number, 1);
		double d = py_float(value);
		uint64_t bits;
		memcpy(&bits, &d, 8);
		put_fixed64(out, bits);
		return;
	}
	if (kind == STRING_POINTER) {
		std::vector<uint8_t> blob = string_bytes(value);
		put_tag(out, number, 2);
		put_varint(out, blob.size());
		out.insert(out.end(), blob.begin(), blob.end());
		return;
	}
	if (kind == MESSAGE_POINTER) {
		std::vector<uint8_t> blob;
		encode_into(blob, spec.item, value, error);
		put_tag(out, number, 2);
		put_varint(out, blob.size());
		out.insert(out.end(), blob.begin(), blob.end());
		return;
	}
	Array items;
	if (value.get_type() == Variant::ARRAY) {
		items = value;
	} else if (value.get_type() == Variant::STRING) {
		String s = value;
		for (int64_t i = 0; i < s.length(); i++) {
			items.push_back(s.substr(i, 1));
		}
	}
	if (kind == REPEATED_STRING) {
		for (int64_t i = 0; i < items.size(); i++) {
			std::string s = py::utf8(py::to_str(items[i]));
			put_tag(out, number, 2);
			put_varint(out, s.size());
			out.insert(out.end(), s.begin(), s.end());
		}
		return;
	}
	if (kind == REPEATED_MESSAGE) {
		for (int64_t i = 0; i < items.size(); i++) {
			std::vector<uint8_t> blob;
			encode_into(blob, spec.item, items[i], error);
			put_tag(out, number, 2);
			put_varint(out, blob.size());
			out.insert(out.end(), blob.begin(), blob.end());
		}
		return;
	}
	if (kind == REPEATED_SCALAR) {
		for (int64_t i = 0; i < items.size(); i++) {
			if (spec.item == "float") {
				put_tag(out, number, 5);
				float f = (float)py_float(items[i]);
				uint32_t bits;
				memcpy(&bits, &f, 4);
				put_fixed32(out, bits);
			} else if (spec.item == "double") {
				put_tag(out, number, 1);
				double d = py_float(items[i]);
				uint64_t bits;
				memcpy(&bits, &d, 8);
				put_fixed64(out, bits);
			} else {
				put_tag(out, number, 0);
				int64_t v = py_int(items[i]);
				put_varint(out, spec.item == "sint32" ? (uint64_t)zigzag32(v) : (uint64_t)v);
			}
		}
		return;
	}
	if (error != nullptr && error->empty()) {
		*error = "unsupported kind for field " + py::utf8(spec.name);
	}
}

void Layouts::encode_into(std::vector<uint8_t> &out, const std::string &type_name, const Variant &values, std::string *error) const {
	const Type *t = type(type_name);
	if (t == nullptr) {
		if (error != nullptr && error->empty()) {
			*error = "unknown message type: " + type_name;
		}
		return;
	}
	if (values.get_type() == Variant::NIL) {
		return;
	}
	if (values.get_type() != Variant::DICTIONARY) {
		if (error != nullptr && error->empty()) {
			*error = "message value must be a dict: " + type_name;
		}
		return;
	}
	Dictionary d = values;
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		const Field *spec = resolve(*t, keys[i]);
		if (spec == nullptr) {
			if (error != nullptr && error->empty()) {
				*error = type_name + ": unknown field " + py::utf8(py::to_str(keys[i]));
			}
			return;
		}
		encode_field(out, *spec, d[keys[i]], error);
	}
}

PackedByteArray Layouts::encode(const std::string &type_name, const Variant &values, std::string *error) const {
	std::vector<uint8_t> out;
	encode_into(out, type_name, values, error);
	PackedByteArray bytes;
	bytes.resize((int64_t)out.size());
	if (!out.empty()) {
		memcpy(bytes.ptrw(), out.data(), out.size());
	}
	return bytes;
}

// --- decode ----------------------------------------------------------------------------

namespace {

bool read_varint(const uint8_t *data, size_t size, size_t &offset, uint64_t &result, std::string *error) {
	result = 0;
	int shift = 0;
	while (true) {
		if (offset >= size) {
			if (error != nullptr && error->empty()) {
				*error = "truncated varint";
			}
			return false;
		}
		uint8_t byte = data[offset++];
		if (shift < 64) {
			result |= (uint64_t)(byte & 0x7f) << shift;
		}
		if (!(byte & 0x80)) {
			return true;
		}
		shift += 7;
		if (shift >= 70) {
			if (error != nullptr && error->empty()) {
				*error = "varint too long";
			}
			return false;
		}
	}
}

int64_t as_signed32(uint64_t value) {
	return (int64_t)(int32_t)(uint32_t)value;
}

Variant bytes_value(const uint8_t *data, size_t size) {
	PackedByteArray b;
	b.resize((int64_t)size);
	if (size) {
		memcpy(b.ptrw(), data, size);
	}
	return b;
}

Variant text_value(const uint8_t *data, size_t size, bool raw) {
	if (raw) {
		Dictionary d;
		d["raw"] = py::b64encode(data, size);
		return d;
	}
	return String::utf8((const char *)data, (int64_t)size);
}

} // namespace

// decode_rows' element cache for this thread's decode (none: decode)
namespace {
struct RowLookup {
	const Layouts::RowCache *previous = nullptr;
	Layouts::RowCache *next = nullptr;
	const String *field = nullptr;
};
thread_local RowLookup row_lookup;
} // namespace

Dictionary Layouts::decode_bytes(const std::string &type_name, const uint8_t *data, size_t size, bool raw_strings,
		std::string *error) const {
	Dictionary result;
	const Type *t = type(type_name);
	if (t == nullptr) {
		if (error != nullptr && error->empty()) {
			*error = "unknown message type: " + type_name;
		}
		return result;
	}
	size_t offset = 0;
	while (offset < size) {
		uint64_t tag;
		if (!read_varint(data, size, offset, tag, error)) {
			return result;
		}
		int number = (int)(tag >> 3);
		int wire_type = (int)(tag & 7);
		auto found = t->by_number.find(number);
		if (found == t->by_number.end()) {
			// _skip_unknown
			uint64_t skip;
			if (wire_type == 0) {
				read_varint(data, size, offset, skip, error);
			} else if (wire_type == 1) {
				offset += 8;
			} else if (wire_type == 2) {
				read_varint(data, size, offset, skip, error);
				offset += skip;
			} else if (wire_type == 5) {
				offset += 4;
			} else {
				if (error != nullptr && error->empty()) {
					*error = "unknown wire type: " + std::to_string(wire_type);
				}
				return result;
			}
			continue;
		}
		const Field &spec = found->second;
		Kind kind = spec.kind;
		Variant value;
		if (wire_type == 0) {
			uint64_t v;
			if (!read_varint(data, size, offset, v, error)) {
				return result;
			}
			if (kind == INT32) {
				value = as_signed32(v);
			} else if (kind == SINT32) {
				value = (int64_t)((v >> 1) ^ (0 - (v & 1)));
			} else if (kind == BOOL) {
				value = v != 0;
			} else {
				value = (int64_t)v;
			}
		} else if (wire_type == 1) {
			if (offset + 8 > size) {
				if (error != nullptr && error->empty()) {
					*error = "truncated fixed64";
				}
				return result;
			}
			uint64_t bits = 0;
			for (int i = 0; i < 8; i++) {
				bits |= (uint64_t)data[offset + i] << (i * 8);
			}
			if (kind == DOUBLE) {
				double d;
				memcpy(&d, &bits, 8);
				value = d;
			} else if (varint_kind(kind)) {
				value = (int64_t)bits;
			} else {
				value = bytes_value(data + offset, 8);
			}
			offset += 8;
		} else if (wire_type == 2) {
			uint64_t length;
			if (!read_varint(data, size, offset, length, error)) {
				return result;
			}
			if (offset + length > size) {
				if (error != nullptr && error->empty()) {
					*error = "truncated length-delimited field";
				}
				return result;
			}
			const uint8_t *raw = data + offset;
			offset += length;
			if (kind == STRING_POINTER || kind == REPEATED_STRING) {
				value = text_value(raw, length, raw_strings);
			} else if (kind == REPEATED_MESSAGE && row_lookup.next != nullptr && spec.name == *row_lookup.field) {
				std::string bytes(reinterpret_cast<const char *>(raw), length);
				bool known = false;
				if (row_lookup.previous != nullptr) {
					const auto found_row = row_lookup.previous->rows.find(bytes);
					if (found_row != row_lookup.previous->rows.end()) {
						value = found_row->second;
						known = true;
					}
				}
				if (!known) value = decode_bytes(spec.item, raw, length, raw_strings, error);
				row_lookup.next->rows.emplace(std::move(bytes), value);
			} else if (kind == MESSAGE_POINTER || kind == REPEATED_MESSAGE) {
				value = decode_bytes(spec.item, raw, length, raw_strings, error);
			} else if (kind == REPEATED_SCALAR) {
				Array values;
				if (spec.item == "float" || spec.item == "double") {
					size_t width = spec.item == "float" ? 4 : 8;
					for (size_t i = 0; i + width <= length; i += width) {
						if (width == 4) {
							float f;
							memcpy(&f, raw + i, 4);
							values.push_back((double)f);
						} else {
							double d;
							memcpy(&d, raw + i, 8);
							values.push_back(d);
						}
					}
				} else {
					size_t o = 0;
					while (o < length) {
						uint64_t v;
						if (!read_varint(raw, length, o, v, error)) {
							break;
						}
						values.push_back(spec.item == "sint32" ? (int64_t)((v >> 1) ^ (0 - (v & 1))) : as_signed32(v));
					}
				}
				value = values;
			} else {
				value = bytes_value(raw, length);
			}
		} else if (wire_type == 5) {
			if (offset + 4 > size) {
				if (error != nullptr && error->empty()) {
					*error = "truncated fixed32";
				}
				return result;
			}
			uint32_t bits = 0;
			for (int i = 0; i < 4; i++) {
				bits |= (uint32_t)data[offset + i] << (i * 8);
			}
			if (kind == FLOAT) {
				float f;
				memcpy(&f, &bits, 4);
				value = (double)f;
			} else if (kind == UINT32 || kind == INT32) {
				value = kind == INT32 ? as_signed32(bits) : (int64_t)bits;
			} else if (kind == BOOL) {
				value = bits != 0;
			} else {
				value = bytes_value(data + offset, 4);
			}
			offset += 4;
		} else {
			if (error != nullptr && error->empty()) {
				*error = "unsupported wire type " + std::to_string(wire_type);
			}
			return result;
		}
		// _store
		if (kind == REPEATED_SCALAR || kind == REPEATED_STRING || kind == REPEATED_MESSAGE) {
			if (!result.has(spec.name)) {
				result[spec.name] = Array();
			}
			Array list = result[spec.name];
			list.push_back(value);
		} else {
			result[spec.name] = value;
		}
	}
	return result;
}

Dictionary Layouts::decode(const std::string &type_name, const PackedByteArray &data, bool raw_strings, std::string *error) const {
	return decode_bytes(type_name, data.ptr(), (size_t)data.size(), raw_strings, error);
}

Dictionary Layouts::decode_rows(const std::string &type_name, const PackedByteArray &data, bool raw_strings, std::string *error,
		const RowCache *previous, RowCache *next, const String &field) const {
	const RowLookup outer = row_lookup;
	row_lookup = { previous, next, &field };
	Dictionary out = decode_bytes(type_name, data.ptr(), (size_t)data.size(), raw_strings, error);
	row_lookup = outer;
	return out;
}

} // namespace fullrun
