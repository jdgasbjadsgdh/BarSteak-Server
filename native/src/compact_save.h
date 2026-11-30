#pragma once

// Compact saves (research/docs/COMPACT_SAVES.md): game/scripts/compact_save.gd's
// format, here for the native server's profile. A JSON-like value becomes
//   prefix + base64url(revision byte + zlib(tagged binary)), unpadded,
// in which the strings and record shapes of a frozen table cost a byte or two.
// Lossless for Dictionary, Array, String, int, float, bool and null.
// tools/compact_save_verify.tscn checks that this and the GDScript produce the
// same text for the same value and table.

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <vector>

namespace compact {

// The profile's text prefix ("BN1-") and its table revision.
extern const char *const PROFILE_PREFIX;
constexpr int64_t PROFILE_FORMAT = 1;

struct Table {
	int64_t format = 1;
	godot::PackedStringArray strings;
	godot::Array shapes; // of PackedStringArray
	godot::Dictionary index; // string -> position
	std::vector<godot::Dictionary> fields; // per shape: field -> bit
	static Table make(const godot::PackedStringArray &strings, const godot::Array &shapes, int64_t format);
};

const Table &profile_table();

// "" when `value` holds something a save cannot (an Object, a Vector2, ...).
godot::String encode(const godot::Variant &value, const godot::String &prefix, const Table &table);
// {"value": the value} or {"error": why there is none}.
godot::Dictionary decode(const godot::String &text, const godot::String &prefix, const Table &table);

// The profile kept for `path` (server-profile.json -> server-profile.sav).
godot::String compact_path(const godot::String &path);
// The profile document ({"schema", "player"}) for `path`: its compact file,
// else the JSON at `path` from before compact saves. {"value": document,
// "path": file read}, {"error": ...} when the file that is there cannot be
// read, or {} when there is none.
godot::Dictionary read_profile(const godot::String &path);
// Writes `document` to the compact file for `path` ("" on success, else the
// error). What cannot be packed is written as JSON at `path` instead.
godot::String write_profile(const godot::String &path, const godot::Dictionary &document);

} // namespace compact
