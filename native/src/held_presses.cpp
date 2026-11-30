#include "held_presses.h"

#include "loot_press.h"
#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/rect2i.hpp>

#include <algorithm>
#include <vector>

using namespace godot;
using namespace script_values;

namespace held_presses {

bool dict_ok(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
// a typed Array parameter or local: an Array or a PackedStringArray
bool array_ok(const Variant &v) { return v.get_type() == Variant::ARRAY || v.get_type() == Variant::PACKED_STRING_ARRAY; }
Array as_array(const Variant &v) {
	if (v.get_type() == Variant::ARRAY) return v;
	Array out;
	const PackedStringArray texts = v;
	for (int64_t i = 0; i < texts.size(); ++i) out.append(texts[i]);
	return out;
}
bool rect_ok(const Variant &v) { return v.get_type() == Variant::RECT2 || v.get_type() == Variant::RECT2I; }
// press.<key> read as a number (a missing key is an error)
bool field_num(const Dictionary &d, const char *key, int64_t &out) {
	if (!d.has(key) || !num_ok(d[key])) return false;
	out = as_int(d[key]);
	return true;
}

} // namespace held_presses

using namespace held_presses;

Variant HeldPresses::hold(Array held, int64_t spot, const String &room, const Rect2 &body, int64_t span, int64_t now, const Array &kit, int64_t wait_ms) {
	if (spot < 0 && held.is_empty()) return false;
	Dictionary press;
	press["room"] = room;
	press["body"] = body;
	press["span"] = span;
	press["at"] = now;
	press["until"] = now + wait_ms;
	press["kit"] = kit;
	press["spot"] = spot;
	press["replies"] = (int64_t)0;
	held.append(press);
	return true;
}

Variant HeldPresses::count_replies(const Array &held, const Dictionary &snapshot, int64_t now, int64_t report_ms) {
	const Variant rtt_v = snapshot.get("rtt_ms", (int64_t)-1);
	if (!num_ok(rtt_v)) return Variant();
	const int64_t rtt = as_int(rtt_v);
	if (rtt < 0) return true;
	const int64_t sent = now - rtt;
	// read and check every press first: a deferral changes nothing
	std::vector<int64_t> next;
	for (int64_t i = 0; i < held.size(); ++i) {
		if (!dict_ok(held[i])) return Variant();
		const Dictionary press = held[i];
		int64_t at = 0, replies = 0;
		if (!field_num(press, "at", at)) return Variant();
		if (sent >= at + report_ms) {
			if (!field_num(press, "replies", replies)) return Variant();
			next.push_back(replies + 1);
		} else {
			next.push_back(-1);
		}
	}
	for (int64_t i = 0; i < held.size(); ++i) {
		if (next[i] < 0) continue;
		Dictionary press = held[i];
		press["replies"] = next[i];
	}
	return true;
}

Variant HeldPresses::settle_next(Array held, const Variant &room, const Array &kit, int64_t now, int64_t replies, int64_t history_ms) {
	if (held.is_empty() || !dict_ok(held[0])) return Variant();
	const Dictionary press = held[0];
	// gone on: the press went with the room
	if (room.get_type() == Variant::NIL) {
		held.clear();
		return Array::make(String("gone"));
	}
	if (!str_ok(room) || !press.has("room") || !str_ok(press["room"])) return Variant();
	if (String(room) != String(press["room"])) {
		held.clear();
		return Array::make(String("gone"));
	}
	if (!press.has("kit") || !array_ok(press["kit"])) return Variant();
	if (LootPress::kit_gained(as_array(press["kit"]), kit)) {
		// the pickup was this press's; a later held press counts from here
		// (the script then reads the press's body and time for its log)
		int64_t at = 0;
		if (!field_num(press, "at", at) || !press.has("body") || !rect_ok(press["body"])) return Variant();
		for (int64_t i = 1; i < held.size(); ++i)
			if (!dict_ok(held[i])) return Variant();
		held.pop_front();
		// (`later.kit = kit`: a new key is a StringName, an old one keeps its own)
		static const StringName kit_key("kit");
		for (int64_t i = 0; i < held.size(); ++i) {
			Dictionary later = held[i];
			later[kit_key] = kit;
		}
		return Array::make(String("pickup"), press);
	}
	int64_t got = 0, until = 0, span = 0, at = 0;
	if (!field_num(press, "replies", got)) return Variant();
	if (got < replies) {
		if (!field_num(press, "until", until)) return Variant();
		if (now < until) return Array::make(String("wait"));
	}
	if (!field_num(press, "at", at) || !press.has("body") || !rect_ok(press["body"]) || !field_num(press, "span", span)) return Variant();
	held.pop_front();
	return Array::make(String("resume"), press, span >= 0 ? std::min<int64_t>(history_ms, span + now - at) : (int64_t)-1);
}

Variant HeldPresses::drop_due(const Dictionary &peer, int64_t only, const Dictionary &bots, const Dictionary &locations, const Dictionary &players,
		const Dictionary &kit_reports) {
	const Variant id_v = peer.get("id", (int64_t)0);
	if (!num_ok(id_v)) return Variant();
	const int64_t id = as_int(id_v);
	if (only != 0 && id != only) return Array();
	if (bots.has(id) || !locations.has(id) || !players.has(id)) return Array();
	const Variant phase = peer.get("phase", (int64_t)0);
	if (!num_ok(phase)) return Variant();
	if (as_int(phase) != 3) return Array();
	const Variant reports_v = peer.get("character_reports", (int64_t)0);
	if (!num_ok(reports_v)) return Variant();
	const int64_t reports = as_int(reports_v);
	const Variant seen_v = kit_reports.get(id, Array());
	if (!array_ok(seen_v)) return Variant();
	const Array seen = as_array(seen_v);
	if (!seen.is_empty()) {
		if (!num_ok(seen[0])) return Variant();
		if (as_int(seen[0]) == reports) {
			if (seen.size() < 4 || !str_ok(seen[3]) || !str_ok(locations[id])) return Variant();
			if (String(seen[3]) == String(locations[id])) return Array();
		}
	}
	return Array::make(id, reports);
}

Variant HeldPresses::drop_seen(const Array &seen, int64_t reports, int64_t shell, const Array &kit, const String &room, int64_t frame) {
	Array lost;
	if (!seen.is_empty()) {
		if (seen.size() < 2 || !num_ok(seen[1])) return Variant();
		if (as_int(seen[1]) == shell) {
			if (seen.size() < 4 || !str_ok(seen[3])) return Variant();
			if (String(seen[3]) == room) {
				if (!array_ok(seen[2])) return Variant();
				lost = LootPress::kit_lost(as_array(seen[2]), kit);
			}
		}
	}
	return Array::make(lost, Array::make(reports, shell, kit, room, frame));
}

void HeldPresses::_bind_methods() {
	ClassDB::bind_static_method("HeldPresses", D_METHOD("hold", "held", "spot", "room", "body", "span", "now", "kit", "wait_ms"), &HeldPresses::hold);
	ClassDB::bind_static_method("HeldPresses", D_METHOD("count_replies", "held", "snapshot", "now", "report_ms"), &HeldPresses::count_replies);
	ClassDB::bind_static_method("HeldPresses", D_METHOD("settle_next", "held", "room", "kit", "now", "replies", "history_ms"), &HeldPresses::settle_next);
	ClassDB::bind_static_method("HeldPresses", D_METHOD("drop_due", "peer", "only", "bots", "locations", "players", "kit_reports"), &HeldPresses::drop_due);
	ClassDB::bind_static_method("HeldPresses", D_METHOD("drop_seen", "seen", "reports", "shell", "kit", "room", "frame"), &HeldPresses::drop_seen);
}
