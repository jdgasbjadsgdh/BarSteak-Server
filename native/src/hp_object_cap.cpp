#include "hp_object_cap.h"

#include "zombie_interest.h"

#include <algorithm>
#include <utility>
#include <vector>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/char_string.hpp>
#include <godot_cpp/variant/string.hpp>

using namespace godot;

namespace {

bool has_hp(const Variant &value) {
	if (value.get_type() != Variant::DICTIONARY) return false;
	Dictionary props = value;
	if (!props.has("hitpoints")) return false;
	return int64_t(props["hitpoints"]) != -1;
}

// A row this cap governs: hit points, and not a crowd's (zombie_interest:
// those are budgeted per client by StarBreakServer publish_world, nearest
// first, in what this cap leaves of the budget).
bool capped_row(const Variant &value) {
	return has_hp(value) && !zombie_interest::budgeted(Dictionary(value).get("vid", Variant()));
}

bool is_player(const Dictionary &props) {
	return int64_t(props.get("ownertype", 0)) == 1;
}

int64_t varint(uint64_t v) {
	int64_t n = 1;
	while (v >= 0x80) {
		v >>= 7;
		++n;
	}
	return n;
}

// Every field's tag counted as 2 bytes (field numbers up to 2047; the ones
// under 16 take 1), so the estimate errs high.
constexpr int64_t TAG = 2;

int64_t value_size(const Variant &v);

int64_t message_size(const Dictionary &d) {
	int64_t n = 0;
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		// a steered law's origin (server_glue_rows.cpp) is the server's own:
		// never published, never in the client's reply
		if (keys[i] == Variant("law_origin")) continue;
		Variant v = d[keys[i]];
		if (v.get_type() == Variant::ARRAY) {
			// a repeated field: a tag per element
			Array items = v;
			for (int64_t j = 0; j < items.size(); ++j) n += TAG + value_size(items[j]);
		} else if (v.get_type() != Variant::NIL) {
			n += TAG + value_size(v);
		}
	}
	return n;
}

int64_t value_size(const Variant &v) {
	switch (v.get_type()) {
		case Variant::BOOL:
			return 1;
		case Variant::INT:
			// int32/int64 fields: a negative value is a 10-byte varint
			return varint(uint64_t(int64_t(v)));
		case Variant::FLOAT:
			return 8;
		case Variant::STRING:
		case Variant::STRING_NAME: {
			int64_t length = String(v).utf8().length();
			return varint(uint64_t(length)) + length;
		}
		case Variant::DICTIONARY: {
			int64_t inner = message_size(Dictionary(v));
			return varint(uint64_t(inner)) + inner;
		}
		default:
			return 8;
	}
}

} // namespace

int64_t HpObjectCap::estimate_row(int64_t objid, const Dictionary &props) {
	// WorldState_World_Obj {props_ = 1: Properties, objid_ = 2: uint32}, as an
	// element of WorldState_World.obj_
	int64_t inner = message_size(props);
	int64_t row = 1 + varint(uint64_t(inner)) + inner + 1 + varint(uint64_t(objid));
	return TAG + varint(uint64_t(row)) + row;
}

int64_t HpObjectCap::estimate_compact_row(int64_t objid, const Dictionary &props) {
	// a "compact-rows=1" module's row: the Properties cut to hitpoints and
	// maxhitpoints. The hit points as the client may write them: an int32
	// below 0 is a 10-byte varint, whatever the published value.
	int64_t inner = TAG + 10;
	if (props.has("maxhitpoints") && props["maxhitpoints"].get_type() != Variant::NIL) inner += TAG + value_size(props["maxhitpoints"]);
	int64_t row = 1 + varint(uint64_t(inner)) + inner + 1 + varint(uint64_t(objid));
	return TAG + varint(uint64_t(row)) + row;
}

int64_t HpObjectCap::count(const Dictionary &objects) {
	int64_t n = 0;
	Array values = objects.values();
	for (int64_t i = 0; i < values.size(); ++i)
		if (capped_row(values[i])) ++n;
	return n;
}

int64_t HpObjectCap::bytes(const Dictionary &objects) {
	int64_t n = 0;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		Variant value = objects[keys[i]];
		if (capped_row(value)) n += estimate_row(keys[i].get_type() == Variant::INT ? int64_t(keys[i]) : 0, value);
	}
	return n;
}

PackedInt64Array HpObjectCap::cap(Dictionary objects, int64_t budget) {
	PackedInt64Array muted;
	if (budget < 0) return muted;
	Array keys = objects.keys();
	// players' rows first (never muted), then by object id
	std::vector<std::pair<int64_t, int64_t>> rows; // (id, estimated bytes)
	int64_t used = 0;
	for (int64_t i = 0; i < keys.size(); ++i) {
		Variant value = objects[keys[i]];
		if (!capped_row(value)) continue;
		int64_t id = keys[i].get_type() == Variant::INT ? int64_t(keys[i]) : 0;
		int64_t size = estimate_row(id, value);
		if (keys[i].get_type() != Variant::INT || is_player(value)) used += size;
		else rows.emplace_back(id, size);
	}
	std::sort(rows.begin(), rows.end());
	for (const auto &row : rows) {
		if (used + row.second <= budget) {
			used += row.second;
			continue;
		}
		Dictionary copy = Dictionary(objects[row.first]).duplicate(false);
		copy["hitpoints"] = -1;
		objects[row.first] = copy;
		muted.append(row.first);
	}
	return muted;
}

void HpObjectCap::_bind_methods() {
	ClassDB::bind_static_method("HpObjectCap", D_METHOD("budget"), &HpObjectCap::budget);
	ClassDB::bind_static_method("HpObjectCap", D_METHOD("count", "objects"), &HpObjectCap::count);
	ClassDB::bind_static_method("HpObjectCap", D_METHOD("bytes", "objects"), &HpObjectCap::bytes);
	ClassDB::bind_static_method("HpObjectCap", D_METHOD("estimate_row", "objid", "props"), &HpObjectCap::estimate_row);
	ClassDB::bind_static_method("HpObjectCap", D_METHOD("cap", "objects", "budget"), &HpObjectCap::cap);
}
