#include "compact_save.h"

#include "fullrun_py.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/marshalls.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <cmath>
#include <cstring>

using namespace godot;

namespace compact {

const char *const PROFILE_PREFIX = "BN1-";

namespace {

constexpr int MAX_DEPTH = 64;
constexpr int64_t MAX_TEXT_CHARS = 262144;
constexpr int64_t MAX_PACKED_BYTES = 1 << 20;
constexpr int MAX_SHAPE_FIELDS = 62;

// Tags: see game/scripts/compact_save.gd.
enum : uint8_t {
	T_NULL = 0x00,
	T_FALSE = 0x01,
	T_TRUE = 0x02,
	T_INT = 0x03,
	T_WHOLE_FLOAT = 0x04,
	T_FLOAT = 0x05,
	T_TABLE_STRING = 0x06,
	T_STRING = 0x07,
	T_ARRAY = 0x08,
	T_DICT = 0x09,
	T_RECORD = 0x0A,
	T_RECORDS = 0x0B,
	T_SMALL_INT = 0x10,
	T_INLINE_STRING = 0x80,
};
constexpr int64_t SMALL_MIN = -16, SMALL_MAX = 95, INLINE_STRINGS = 128;

// The profile's strings, most frequent first (the first 128 cost one byte).
// APPEND-ONLY: saves refer to strings and shapes by position. Append, then
// raise PROFILE_FORMAT.
const char *const PROFILE_STRINGS[] = {
	"", "type", "slotpos", "statboosts", "stat", "val", "items", "charprops", "charid",
	"hitpoints", "maxhitpoints", "ammo", "maxammo", "mainslots", "secslots", "invslots",
	"impslots", "charslotid", "damagebonus", "armor", "walkspeed", "jumpspeed", "critchance",
	"critmult", "imagemap", "stats", "xmas", "schema", "player", "accountid", "accountprops", "ec",
	"progress", "deeds", "stash", "numstash", "numcharslots", "uc", "keys", "zone", "count",
	"totalstats", "playertype", "username", "slottedcharprops", "pos", "xmp", "ymp", "wmp", "hmp",
	"admininvul", "_simulator", "invulnerability_schema", "level", "experience",
	"mission_completions", "quick_mode", "health_numbers", "godmode_explicit", "profile_origin",
	"fallen_charprops", "fallen_max_health", "name", "value", "Player",
	"godot-starting-profile-20261016", "Localplayer", "local-account-0001",
	"efb", "eff", "efc", "evq", "eub", "est", "hulk_normal", "egy", "etl", "sc", "sc_elite",
	"CHARACTER_WILDFIRE", "STAT_ACCEL", "STAT_ANIMSPEED", "STAT_ARMOR", "STAT_ARMORPIERCE",
	"STAT_BOUNCE", "STAT_COOLDOWN", "STAT_CRITCHANCE", "STAT_CRITMULT", "STAT_DAMAGEBONUS",
	"STAT_EXPLOSIVE", "STAT_EXTRAHIT", "STAT_INCENDIARY", "STAT_ITEMARMOR", "STAT_ITEMCRITCHANCE",
	"STAT_ITEMCRITMULT", "STAT_JUMPSPEED", "STAT_KNOCKBACKRESIST", "STAT_LEECH", "STAT_LIFETIME",
	"STAT_MAXAIRDASH", "STAT_MAXAMMO", "STAT_MOVETIME", "STAT_NUMSUBS", "STAT_PENETRATING",
	"STAT_RANGE", "STAT_REFLECT", "STAT_SHIELDED", "STAT_SIMULTANEOUS", "STAT_SPEED",
	"STAT_TRISECTED", "STAT_WALKSPEED",
};

// Record shapes (the first one holding every key of a Dictionary is used).
// APPEND-ONLY, as above.
const std::vector<std::vector<const char *>> PROFILE_SHAPES = {
	{"type", "slotpos", "statboosts"},
	{"stat", "val"},
	{"zone", "count"},
	{"xmp", "ymp", "wmp", "hmp"},
	{"name", "value"},
	{"charid", "type", "hitpoints", "maxhitpoints", "ammo", "maxammo", "mainslots", "secslots",
			"invslots", "charslotid", "impslots", "damagebonus", "armor", "walkspeed", "jumpspeed",
			"critchance", "critmult", "imagemap", "items", "stats"},
	{"deeds", "stash", "numstash", "numcharslots", "uc", "keys"},
	{"ec", "progress", "totalstats"},
	{"accountid", "accountprops", "playertype", "username", "charprops", "slottedcharprops", "pos",
			"admininvul", "_simulator"},
	{"invulnerability_schema", "level", "experience", "mission_completions", "quick_mode",
			"health_numbers", "godmode_explicit", "profile_origin", "fallen_charprops",
			"fallen_max_health"},
	{"efb", "eff", "efc", "evq", "eub", "est", "hulk_normal", "egy", "etl", "sc", "sc_elite"},
	{"schema", "player"},
};

// A Dictionary's keys as Strings, or empty when one is not a String or
// StringName, or two would be the same String.
Array string_keys(const Dictionary &d) {
	Array keys = d.keys(), out;
	Dictionary seen;
	for (int64_t i = 0; i < keys.size(); ++i) {
		Variant::Type type = keys[i].get_type();
		if (type != Variant::STRING && type != Variant::STRING_NAME) return Array();
		String text = keys[i];
		if (seen.has(text)) return Array();
		seen[text] = true;
		out.push_back(text);
	}
	return out;
}

int64_t cover(const Table &table, const Array &keys) {
	for (size_t shape = 0; shape < table.fields.size(); ++shape) {
		bool all = true;
		for (int64_t i = 0; i < keys.size() && all; ++i) all = table.fields[shape].has(keys[i]);
		if (all) return int64_t(shape);
	}
	return -1;
}

struct Writer {
	const Table &table;
	std::vector<uint8_t> out;
	bool ok = true;

	explicit Writer(const Table &with) : table(with) {}

	void varint(uint64_t v) {
		while (v >= 0x80) {
			out.push_back(uint8_t(v) | 0x80);
			v >>= 7;
		}
		out.push_back(uint8_t(v));
	}
	static uint64_t zigzag(int64_t n) { return (uint64_t(n) << 1) ^ uint64_t(n >> 63); }

	void value(const Variant &v, int depth) {
		if (!ok) return;
		if (depth > MAX_DEPTH) { ok = false; return; }
		switch (v.get_type()) {
			case Variant::NIL: out.push_back(T_NULL); break;
			case Variant::BOOL: out.push_back(bool(v) ? T_TRUE : T_FALSE); break;
			case Variant::INT: {
				int64_t n = v;
				if (n >= SMALL_MIN && n <= SMALL_MAX) out.push_back(uint8_t(T_SMALL_INT + n - SMALL_MIN));
				else { out.push_back(T_INT); varint(zigzag(n)); }
				break;
			}
			case Variant::FLOAT: {
				double f = v;
				if (std::isfinite(f) && f == std::floor(f) && std::fabs(f) <= 9007199254740992.0 && !(f == 0.0 && std::signbit(f))) {
					out.push_back(T_WHOLE_FLOAT);
					varint(zigzag(int64_t(f)));
				} else {
					out.push_back(T_FLOAT);
					uint64_t bits;
					std::memcpy(&bits, &f, 8);
					for (int i = 0; i < 8; ++i) out.push_back(uint8_t(bits >> (8 * i)));
				}
				break;
			}
			case Variant::STRING:
			case Variant::STRING_NAME: string(v); break;
			case Variant::DICTIONARY: dictionary(v, depth); break;
			case Variant::ARRAY: array(v, depth, true); break;
			case Variant::PACKED_BYTE_ARRAY: array(Array(PackedByteArray(v)), depth, false); break;
			case Variant::PACKED_INT32_ARRAY: array(Array(PackedInt32Array(v)), depth, false); break;
			case Variant::PACKED_INT64_ARRAY: array(Array(PackedInt64Array(v)), depth, false); break;
			case Variant::PACKED_FLOAT32_ARRAY: array(Array(PackedFloat32Array(v)), depth, false); break;
			case Variant::PACKED_FLOAT64_ARRAY: array(Array(PackedFloat64Array(v)), depth, false); break;
			case Variant::PACKED_STRING_ARRAY: array(Array(PackedStringArray(v)), depth, false); break;
			default: ok = false;
		}
	}

	void string(const String &text) {
		int64_t i = table.index.get(text, -1);
		if (i >= 0 && i < INLINE_STRINGS) out.push_back(uint8_t(T_INLINE_STRING + i));
		else if (i >= INLINE_STRINGS) { out.push_back(T_TABLE_STRING); varint(uint64_t(i - INLINE_STRINGS)); }
		else {
			CharString bytes = text.utf8();
			out.push_back(T_STRING);
			varint(uint64_t(bytes.length()));
			out.insert(out.end(), bytes.get_data(), bytes.get_data() + bytes.length());
		}
	}

	void dictionary(const Dictionary &d, int depth) {
		Array keys = d.is_empty() ? Array() : string_keys(d);
		int64_t shape = keys.is_empty() ? -1 : cover(table, keys);
		if (shape >= 0) {
			out.push_back(T_RECORD);
			varint(uint64_t(shape));
			fields(shape, d, depth, false);
			return;
		}
		out.push_back(T_DICT);
		varint(uint64_t(d.size()));
		Array all = d.keys();
		for (int64_t i = 0; i < all.size(); ++i) {
			value(all[i], depth + 1);
			value(d[all[i]], depth + 1);
		}
	}

	void fields(int64_t shape, const Dictionary &d, int depth, bool row) {
		Dictionary by_name;
		Array keys = d.keys();
		for (int64_t i = 0; i < keys.size(); ++i) by_name[String(keys[i])] = d[keys[i]];
		PackedStringArray names = table.shapes[shape];
		uint64_t mask = 0;
		for (int64_t i = 0; i < names.size(); ++i) if (by_name.has(names[i])) mask |= uint64_t(1) << i;
		varint(row ? mask * 2 + 1 : mask);
		for (int64_t i = 0; i < names.size(); ++i) if (mask & (uint64_t(1) << i)) value(by_name[names[i]], depth + 1);
	}

	// Rows of records apply to a real Array only, as in the GDScript.
	void array(const Array &a, int depth, bool records) {
		int64_t shape = records ? records_shape(a) : -1;
		if (shape >= 0) {
			out.push_back(T_RECORDS);
			varint(uint64_t(shape));
			varint(uint64_t(a.size()));
			for (int64_t i = 0; i < a.size(); ++i) {
				if (a[i].get_type() == Variant::NIL) varint(0);
				else fields(shape, a[i], depth, true);
			}
			return;
		}
		out.push_back(T_ARRAY);
		varint(uint64_t(a.size()));
		for (int64_t i = 0; i < a.size(); ++i) value(a[i], depth + 1);
	}

	int64_t records_shape(const Array &a) const {
		if (a.is_empty()) return -1;
		Dictionary seen;
		Array all;
		for (int64_t i = 0; i < a.size(); ++i) {
			Variant::Type type = a[i].get_type();
			if (type == Variant::NIL) continue;
			if (type != Variant::DICTIONARY) return -1;
			Dictionary row = a[i];
			if (row.is_empty()) continue;
			Array keys = string_keys(row);
			if (keys.is_empty()) return -1;
			for (int64_t k = 0; k < keys.size(); ++k) if (!seen.has(keys[k])) { seen[keys[k]] = true; all.push_back(keys[k]); }
		}
		return all.is_empty() ? -1 : cover(table, all);
	}
};

struct Reader {
	const Table &table;
	const uint8_t *data;
	size_t size, pos = 0;
	String error;

	Reader(const Table &with, const PackedByteArray &bytes) : table(with), data(bytes.ptr()), size(size_t(bytes.size())) {}

	Variant fail(const String &message) {
		if (error.is_empty()) error = message + String(" at byte ") + String::num_int64(int64_t(pos));
		return Variant();
	}

	uint64_t varint() {
		uint64_t result = 0;
		for (int shift = 0; shift <= 63; shift += 7) {
			if (pos >= size) { fail("cut off"); return 0; }
			uint8_t b = data[pos++];
			if (shift == 63 && b > 1) { fail("varint too long"); return 0; }
			result |= uint64_t(b & 0x7F) << shift;
			if (b < 0x80) return result;
		}
		fail("varint too long");
		return 0;
	}
	static int64_t unzigzag(uint64_t u) { return int64_t(u >> 1) ^ -int64_t(u & 1); }

	// A count the remaining bytes could hold (`each` bytes per element).
	uint64_t count(uint64_t each) {
		uint64_t n = varint();
		if (error.is_empty() && n > (size - pos) / each) { fail("count past the end"); return 0; }
		return n;
	}

	Variant string_at(uint64_t i) {
		if (i >= uint64_t(table.strings.size())) return fail("unknown string");
		return table.strings[int64_t(i)];
	}

	Variant value(int depth) {
		if (depth > MAX_DEPTH) return fail("nested too deeply");
		if (pos >= size) return fail("cut off");
		uint8_t tag = data[pos++];
		if (tag >= T_INLINE_STRING) return string_at(tag - T_INLINE_STRING);
		if (tag >= T_SMALL_INT) return int64_t(tag) - T_SMALL_INT + SMALL_MIN;
		switch (tag) {
			case T_NULL: return Variant();
			case T_FALSE: return false;
			case T_TRUE: return true;
			case T_INT: return unzigzag(varint());
			case T_WHOLE_FLOAT: return double(unzigzag(varint()));
			case T_FLOAT: {
				if (size - pos < 8) return fail("cut off");
				uint64_t bits = 0;
				for (int i = 0; i < 8; ++i) bits |= uint64_t(data[pos + i]) << (8 * i);
				pos += 8;
				double f;
				std::memcpy(&f, &bits, 8);
				return f;
			}
			case T_TABLE_STRING: {
				uint64_t i = varint();
				if (!error.is_empty() || i >= uint64_t(table.strings.size())) return fail("unknown string");
				return string_at(i + INLINE_STRINGS);
			}
			case T_STRING: {
				uint64_t n = count(1);
				if (!error.is_empty()) return Variant();
				String text = String::utf8(reinterpret_cast<const char *>(data + pos), int64_t(n));
				CharString back = text.utf8();
				if (uint64_t(back.length()) != n || std::memcmp(back.get_data(), data + pos, n) != 0) return fail("not UTF-8");
				pos += n;
				return text;
			}
			case T_ARRAY: {
				uint64_t n = count(1);
				Array a;
				for (uint64_t i = 0; i < n && error.is_empty(); ++i) a.push_back(value(depth + 1));
				return error.is_empty() ? Variant(a) : Variant();
			}
			case T_DICT: {
				uint64_t n = count(2);
				Dictionary d;
				for (uint64_t i = 0; i < n && error.is_empty(); ++i) {
					Variant key = value(depth + 1);
					Variant item = value(depth + 1);
					if (error.is_empty()) d[key] = item;
				}
				return error.is_empty() ? Variant(d) : Variant();
			}
			case T_RECORD: {
				int64_t shape = shape_at(varint());
				if (shape < 0) return Variant();
				return fields(shape, varint(), depth);
			}
			case T_RECORDS: {
				int64_t shape = shape_at(varint());
				if (shape < 0) return Variant();
				uint64_t n = count(1);
				Array rows;
				for (uint64_t i = 0; i < n && error.is_empty(); ++i) {
					uint64_t head = varint();
					if (!error.is_empty()) break;
					if (head == 0) rows.push_back(Variant());
					else if (head & 1) rows.push_back(fields(shape, head >> 1, depth));
					else return fail("bad record row");
				}
				return error.is_empty() ? Variant(rows) : Variant();
			}
		}
		return fail(String("unknown tag ") + String::num_int64(tag));
	}

	int64_t shape_at(uint64_t i) {
		if (!error.is_empty()) return -1;
		if (i >= uint64_t(table.shapes.size())) { fail("unknown shape"); return -1; }
		return int64_t(i);
	}

	Variant fields(int64_t shape, uint64_t mask, int depth) {
		if (!error.is_empty()) return Variant();
		PackedStringArray names = table.shapes[shape];
		if (mask >= (uint64_t(1) << names.size())) return fail("bad field mask");
		Dictionary d;
		for (int64_t i = 0; i < names.size(); ++i) {
			if (!(mask & (uint64_t(1) << i))) continue;
			Variant item = value(depth + 1);
			if (!error.is_empty()) return Variant();
			d[names[i]] = item;
		}
		return d;
	}
};

String to_base64url(const PackedByteArray &bytes) {
	return Marshalls::get_singleton()->raw_to_base64(bytes).replace("+", "-").replace("/", "_").replace("=", "");
}

PackedByteArray from_base64url(const String &text) {
	if (text.length() % 4 == 1) return PackedByteArray();
	for (int64_t i = 0; i < text.length(); ++i) {
		char32_t c = text[i];
		if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return PackedByteArray();
	}
	String standard = text.replace("-", "+").replace("_", "/");
	while (standard.length() % 4 != 0) standard += "=";
	return Marshalls::get_singleton()->base64_to_raw(standard);
}

Dictionary result_error(const String &message) {
	Dictionary out;
	out["error"] = message;
	return out;
}

} // namespace

Table Table::make(const PackedStringArray &strings, const Array &shapes, int64_t format) {
	Table table;
	table.format = format;
	table.strings = strings;
	table.shapes = shapes;
	for (int64_t i = 0; i < strings.size(); ++i) table.index[strings[i]] = i;
	for (int64_t s = 0; s < shapes.size(); ++s) {
		PackedStringArray names = shapes[s];
		Dictionary bits;
		for (int64_t i = 0; i < names.size() && i < MAX_SHAPE_FIELDS; ++i) bits[names[i]] = i;
		table.fields.push_back(bits);
	}
	return table;
}

const Table &profile_table() {
	static const Table table = [] {
		PackedStringArray strings;
		for (const char *text : PROFILE_STRINGS) strings.push_back(String(text));
		Array shapes;
		for (const auto &shape : PROFILE_SHAPES) {
			PackedStringArray names;
			for (const char *name : shape) names.push_back(String(name));
			shapes.push_back(names);
		}
		return Table::make(strings, shapes, PROFILE_FORMAT);
	}();
	return table;
}

String encode(const Variant &value, const String &prefix, const Table &table) {
	Writer writer(table);
	writer.value(value, 0);
	if (!writer.ok) return String();
	PackedByteArray packed;
	packed.resize(int64_t(writer.out.size()));
	std::memcpy(packed.ptrw(), writer.out.data(), writer.out.size());
	PackedByteArray payload;
	payload.push_back(uint8_t(table.format));
	payload.append_array(packed.compress(FileAccess::COMPRESSION_DEFLATE));
	return prefix + to_base64url(payload);
}

Dictionary decode(const String &text, const String &prefix, const Table &table) {
	String line = text.strip_edges();
	if (!line.begins_with(prefix)) return result_error(String("not a ") + prefix + String(" text"));
	if (line.length() > MAX_TEXT_CHARS) return result_error("too long");
	PackedByteArray payload = from_base64url(line.substr(prefix.length()));
	if (payload.size() < 3) return result_error("not base64url");
	int64_t revision = payload[0];
	if (revision < 1 || revision > table.format)
		return result_error(String("table revision ") + String::num_int64(revision) + String(" is newer than this build's ") + String::num_int64(table.format));
	PackedByteArray packed = payload.slice(1).decompress_dynamic(MAX_PACKED_BYTES, FileAccess::COMPRESSION_DEFLATE);
	if (packed.is_empty()) return result_error("damaged (zlib)");
	Reader reader(table, packed);
	Variant value = reader.value(0);
	if (reader.error.is_empty() && reader.pos != reader.size) reader.error = "trailing bytes";
	if (!reader.error.is_empty()) return result_error(reader.error);
	Dictionary out;
	out["value"] = value;
	return out;
}

String compact_path(const String &path) {
	return path.get_basename() + ".sav";
}

Dictionary read_profile(const String &path) {
	String compact = compact_path(path);
	// The compact file decides when it is there: an unreadable one is an
	// error (the server refuses to start rather than overwrite it).
	String chosen = FileAccess::file_exists(compact) ? compact : (FileAccess::file_exists(path) ? path : String());
	if (chosen.is_empty()) return Dictionary();
	String text = FileAccess::get_file_as_string(chosen).strip_edges();
	Variant parsed;
	if (text.begins_with("{")) {
		std::string err;
		std::string content = fullrun::py::utf8(text);
		parsed = fullrun::py::json_loads(content.data(), content.size(), &err);
		if (!err.empty()) return result_error(chosen + String(": ") + fullrun::py::str(err));
	} else if (text.begins_with(PROFILE_PREFIX)) {
		Dictionary decoded = decode(text, PROFILE_PREFIX, profile_table());
		if (decoded.has("error")) return result_error(chosen + String(": ") + String(decoded["error"]));
		parsed = decoded["value"];
	}
	if (parsed.get_type() != Variant::DICTIONARY) return result_error(chosen + ": not a profile");
	Dictionary out;
	out["value"] = parsed;
	out["path"] = chosen;
	return out;
}

// True only where json_dumps(a, true) == json_dumps(b, true) for certain: the
// same types (a String and a StringName alike), equal values (a float's bits),
// and every Dictionary's keys in the same order. Anything else is "not sure",
// and write_profile compares the JSON as before. The two JSON texts of a
// character with a full stash were over a third of each save (MEASURED
// 2026-11-16, ESC run, 8 players: a save every second per player).
static bool same_dump(const Variant &a, const Variant &b) {
	Variant::Type ta = a.get_type(), tb = b.get_type();
	bool sa = ta == Variant::STRING || ta == Variant::STRING_NAME, sb = tb == Variant::STRING || tb == Variant::STRING_NAME;
	if (sa || sb) return sa && sb && String(a) == String(b);
	if (ta != tb) return false;
	switch (ta) {
		case Variant::NIL: return true;
		case Variant::BOOL: return bool(a) == bool(b);
		case Variant::INT: return int64_t(a) == int64_t(b);
		case Variant::FLOAT: {
			double x = a, y = b;
			return std::memcmp(&x, &y, sizeof(double)) == 0;
		}
		case Variant::ARRAY: {
			Array x = a, y = b;
			if (x.size() != y.size()) return false;
			for (int64_t i = 0; i < x.size(); i++)
				if (!same_dump(x[i], y[i])) return false;
			return true;
		}
		case Variant::DICTIONARY: {
			Dictionary x = a, y = b;
			if (x.size() != y.size()) return false;
			Array kx = x.keys(), ky = y.keys();
			for (int64_t i = 0; i < kx.size(); i++) {
				Variant::Type ka = Variant(kx[i]).get_type(), kb = Variant(ky[i]).get_type();
				if (ka != kb || !same_dump(kx[i], ky[i]) || !same_dump(x[kx[i]], y[ky[i]])) return false;
			}
			return true;
		}
		default: return false;
	}
}

String write_profile(const String &path, const Dictionary &document) {
	String text = encode(document, PROFILE_PREFIX, profile_table());
	// Never write a profile that does not read back as the same document.
	if (!text.is_empty()) {
		Dictionary back = decode(text, PROFILE_PREFIX, profile_table());
		if (!back.has("value") || !(same_dump(back["value"], document)
				|| fullrun::py::json_dumps(back["value"], true) == fullrun::py::json_dumps(document, true))) text = String();
	}
	String target = compact_path(path);
	bool fallback = text.is_empty();
	if (fallback) {
		text = fullrun::py::str(fullrun::py::json_dumps(document));
		target = path;
	}
	Ref<FileAccess> file = FileAccess::open(target + ".tmp", FileAccess::WRITE);
	if (file.is_null()) return "Could not save local profile";
	file->store_string(text);
	file.unref();
	if (DirAccess::rename_absolute(target + ".tmp", target) != OK) return "Could not replace local profile";
	// The JSON is read only without a compact file.
	if (fallback && compact_path(path) != path && FileAccess::file_exists(compact_path(path)))
		DirAccess::remove_absolute(compact_path(path));
	return String();
}

} // namespace compact
