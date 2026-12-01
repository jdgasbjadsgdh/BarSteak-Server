#pragma once

// The reference's protobuf codec (localserver/pb_layout.py), for the full-run
// port: messages as Python-shaped values (Dictionary in key order, Array,
// int, float, bool, String), encoded and decoded exactly as Layouts does --
// key order on the wire, float32 rounding, signed 32-bit wraps, zigzag,
// the wire-type overrides, raw strings. Driven by the archive's
// plugins/runtime_pb_layouts.json, signed_wire_overrides.json and
// wire_overrides.json. Checked by tools/pb_layout_verify against Python's own
// encodes and decodes recorded from the worker.

#include "fullrun_py.h"

#include <godot_cpp/variant/packed_byte_array.hpp>

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace fullrun {

class Layouts {
public:
	enum Kind {
		UINT32,
		INT32,
		SINT32,
		BOOL,
		FLOAT,
		DOUBLE,
		STRING_POINTER,
		MESSAGE_POINTER,
		REPEATED_STRING,
		REPEATED_MESSAGE,
		REPEATED_SCALAR,
		UNKNOWN,
	};
	struct Field {
		String name;
		int number = 0;
		Kind kind = UNKNOWN;
		std::string item; // message type, or the repeated scalar's kind
		int wire_override = 0; // 5 or 1 for a varint kind sent fixed
	};
	struct Type {
		std::map<int, Field> by_number;
		std::unordered_map<std::string, int> by_name; // name and name.rstrip('_'), first wins
		std::vector<int> order; // the layout's field order
	};

	// default_layouts() for one archive
	static std::shared_ptr<Layouts> load(Archive &archive);

	const Type *type(const std::string &name) const;
	const Field *resolve(const Type &t, const Variant &key) const;
	// layouts.enums
	Dictionary enums;
	// layouts.types (the layout document's own)
	Dictionary types;

	godot::PackedByteArray encode(const std::string &type_name, const Variant &values, std::string *error) const;
	Dictionary decode(const std::string &type_name, const godot::PackedByteArray &data, bool raw_strings,
			std::string *error) const;
	// A repeated message field's elements by their bytes (heavy-rooms,
	// 2026-11-30): decode_rows looks each element of the fields named
	// `field` up in `previous` (the same bytes decode to the same value, so
	// a row a client sends again unchanged is not decoded again) and keeps
	// every one in `next`. The result equals decode's; a reused row is the
	// same Dictionary as before, so it must not be changed in place.
	struct RowCache {
		std::unordered_map<std::string, Variant> rows;
	};
	Dictionary decode_rows(const std::string &type_name, const godot::PackedByteArray &data, bool raw_strings, std::string *error,
			const RowCache *previous, RowCache *next, const godot::String &field) const;

private:
	std::unordered_map<std::string, Type> type_map;
	void encode_into(std::vector<uint8_t> &out, const std::string &type_name, const Variant &values, std::string *error) const;
	void encode_field(std::vector<uint8_t> &out, const Field &spec, const Variant &value, std::string *error) const;
	Dictionary decode_bytes(const std::string &type_name, const uint8_t *data, size_t size, bool raw_strings,
			std::string *error) const;
};

namespace py {
// str(value) as Python prints it (True, None, 1.5, 1e-05 ...)
String to_str(const Variant &v);
// repr(float)
std::string float_repr(double x);
String b64encode(const uint8_t *data, size_t size);
std::vector<uint8_t> b64decode(const String &text);
} // namespace py

} // namespace fullrun
