#pragma once

// JSON straight from UTF-8 bytes to Variant with Godot's semantics
// (JSON.parse_string of get_string_from_utf8()): every number a float parsed
// by Godot's own strtod (godot_strtod.h), objects in key order (a repeated
// key keeps its first position, the last value), any char <= 32 skipped as
// whitespace, a trailing comma accepted, the text cut at its first NUL. WorldData.load's parse
// (scripts/world/world_data.gd; BARSTEAK_GLUE_NATIVE=0 keeps the script).
// Checked equal to Godot 4.7.1 on every game/data/world/*/*.json.gz.
// Engine-free apart from PackedByteArray::decompress_dynamic, which the
// standalone compat layer provides too.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <string>

class WorldJson : public godot::RefCounted {
	GDCLASS(WorldJson, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// null on a syntax error (r_error says why)
	static godot::Variant parse_utf8(const char *p_text, size_t p_size, std::string *r_error = nullptr);
	static godot::Variant parse(const godot::PackedByteArray &p_utf8);
	// a map pack file's bytes: gunzipped, then parsed
	static godot::Variant parse_gz(const godot::PackedByteArray &p_gzip);
};
