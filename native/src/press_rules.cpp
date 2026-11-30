#include "press_rules.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;
using namespace script_values;

namespace press_rules {

bool rect_ok(const Variant &v) { return v.get_type() == Variant::RECT2 || v.get_type() == Variant::RECT2I; }
Rect2 as_rect(const Variant &v) { return v.get_type() == Variant::RECT2I ? Rect2(Rect2i(v)) : Rect2(v); }
bool dict_ok(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }

// `x.has(y)` where the script calls it on a value (MEASURED: a Dictionary, an
// Array or a PackedStringArray; anything else is an error)
bool has_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::DICTIONARY || t == Variant::ARRAY || t == Variant::PACKED_STRING_ARRAY;
}
// (a PackedStringArray takes only a text: has(<int>) is an error)
bool has_arg_ok(const Variant &container, const Variant &item) {
	return container.get_type() != Variant::PACKED_STRING_ARRAY || str_ok(item);
}
bool has_in(const Variant &container, const Variant &item) {
	switch (container.get_type()) {
		case Variant::DICTIONARY: return Dictionary(container).has(item);
		case Variant::ARRAY: return Array(container).has(item);
		default: return PackedStringArray(container).has(String(item));
	}
}

int64_t floori(double v) { return (int64_t)std::floor(v); }

} // namespace press_rules

using namespace press_rules;

Variant PressRules::input_plan(int64_t hit, const Dictionary &blast, const Variant &homing) {
	// a Wildfire mid-Blast interacts with nothing (BLAST_GATE.press)
	if (blast.get("blocked", false).booleanize()) hit &= ~HIT_INTERACT;
	Array steps;
	if (hit & HIT_INTERACT) steps.append(String("bay"));
	// any key stops a countdown; a Spark's countdown takes the key with it
	if (homing.get_type() != Variant::NIL && hit != 0) {
		if (!dict_ok(homing)) return Variant();
		const Variant spark = Dictionary(homing).get("spark", false);
		if (!bool_ok(spark)) return Variant();
		steps.append(String("cancel"));
		if (spark.booleanize()) {
			steps.append(String("stop"));
			return steps;
		}
	}
	if (hit & HIT_HOME) {
		steps.append(String("home"));
		return steps;
	}
	steps.append(String((hit & HIT_INTERACT) == 0 ? "stop" : "press"));
	return steps;
}

int64_t PressRules::overlap_score(const Rect2 &body, const Rect2 &object) {
	// Interactable.overlap_score as main's snap58 has it: what [A] uses, as
	// the client chooses it (DISASSEMBLED Mac 1.14.6: MapInfo::getActivates
	// takes every interact object whose shape TOUCHES the player's box, edges
	// inclusive, and keeps the highest WorldObject::overlapPerc: the overlap
	// in whole client pixels (mPixels >> 8), x1024, over the object's own;
	// 0 when the boxes only touch, -1 when they do not), worked in mPixels
	const int64_t bx = UtilityFunctions::roundi((double)body.position.x * 512.0);
	const int64_t by = UtilityFunctions::roundi((double)body.position.y * 512.0);
	const int64_t bw = UtilityFunctions::roundi((double)body.size.x * 512.0);
	const int64_t bh = UtilityFunctions::roundi((double)body.size.y * 512.0);
	const int64_t ox = UtilityFunctions::roundi((double)object.position.x * 512.0);
	const int64_t oy = UtilityFunctions::roundi((double)object.position.y * 512.0);
	const int64_t ow = UtilityFunctions::roundi((double)object.size.x * 512.0);
	const int64_t oh = UtilityFunctions::roundi((double)object.size.y * 512.0);
	if (ox > bx + bw || ox + ow < bx || oy > by + bh || oy + oh < by) return -1;
	const int64_t w = std::min(ox + ow, bx + bw) - std::max(ox, bx);
	const int64_t h = std::min(oy + oh, by + bh) - std::max(oy, by);
	if (w <= 0 || h <= 0) return 0;
	return (((w >> 8) * (h >> 8)) << 10) / std::max<int64_t>(1, (ow >> 8) * (oh >> 8));
}

Variant PressRules::press_score(const Variant &boxes, const Rect2 &body, const Rect2 &box, int64_t span, int64_t now) {
	int64_t best = overlap_score(body, box);
	if (span < 0) return best;
	const int64_t since = now - span;
	// `for entry in boxes`: a history that is no Array iterates nothing when
	// it is empty (or a number up to 0); anything else it would iterate
	// stops the script at `entry[1]`, or is left to it
	switch (boxes.get_type()) {
		case Variant::ARRAY: break;
		case Variant::DICTIONARY:
			if (Dictionary(boxes).is_empty()) return best;
			return Variant();
		case Variant::STRING:
			if (String(boxes).is_empty()) return best;
			return Variant();
		case Variant::INT:
			if (int64_t(boxes) <= 0) return best;
			return Variant();
		case Variant::FLOAT:
			if (double(boxes) <= 0.0) return best;
			return Variant();
		default: return Variant();
	}
	const Array list = boxes;
	for (int64_t i = 0; i < list.size(); ++i) {
		if (list[i].get_type() != Variant::ARRAY) return Variant();
		const Array entry = list[i];
		if (entry.size() < 2 || !num_ok(entry[1])) return Variant();
		if (as_int(entry[1]) >= since) {
			if (entry.size() < 3 || !rect_ok(entry[2])) return Variant();
			best = std::max(best, overlap_score(body, as_rect(entry[2])));
		}
	}
	return best;
}

Variant PressRules::best_target(const Dictionary &targets, const Variant &target_boxes, const Variant &id, const Rect2 &body, int64_t span,
		int64_t now) {
	int64_t best = -1, score = -1;
	const Array oids = targets.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		const Variant target_v = targets[oids[i]];
		if (!dict_ok(target_v)) return Variant();
		const Dictionary target = target_v;
		// a target only some clients were sent (a toaster dispenser's copy)
		if (target.has("only")) {
			const Variant only = target["only"];
			if (!has_ok(only) || !has_arg_ok(only, id)) return Variant();
			if (!has_in(only, id)) continue;
		}
		// a chest this client opened is no longer offered to it (main's snap58
		// _resolve_press: _chest_opened_for; no target carries it before)
		if (target.has("not_for")) {
			const Variant not_for = target["not_for"];
			if (!has_ok(not_for) || !has_arg_ok(not_for, id)) return Variant();
			if (has_in(not_for, id)) continue;
		}
		if (!num_ok(oids[i]) || !target.has("box") || !rect_ok(target["box"])) return Variant();
		const int64_t oid = as_int(oids[i]);
		// record.get("target_boxes", {}).get(oid, []), read only for a span
		Variant boxes = Array();
		if (span >= 0) {
			if (!dict_ok(target_boxes)) return Variant();
			boxes = Dictionary(target_boxes).get(oid, Array());
		}
		const Variant value_v = press_score(boxes, body, as_rect(target["box"]), span, now);
		if (value_v.get_type() == Variant::NIL) return Variant();
		const int64_t value = value_v;
		if (value > score) {
			best = oid;
			score = value;
		}
	}
	return Array::make(best, score);
}

Variant PressRules::press_action(const Dictionary &target, const String &kind, const Dictionary &ctx) {
	if (target.has("destination")) {
		const Variant destination_v = target["destination"];
		if (!str_ok(destination_v)) return Variant();
		const String destination = destination_v;
		// Room._use_copied_exit_portal: with /rapid on, a boss room's own exit
		// portal starts the next round instead of leaving
		if (destination == String("eschaton") && ctx.get("exit_rapid", false).booleanize()) return Array::make(String("rapid"));
		String gate;
		if (target.has("gate")) {
			if (!num_ok(target["gate"])) return Variant();
			gate = String("gate:") + num(as_int(target["gate"]));
		}
		const Variant maps = ctx.get("run_maps", Array());
		const bool entrance = ctx.get("eschaton", false).booleanize() && maps.get_type() == Variant::ARRAY && Array(maps).has(destination);
		return Array::make(String("travel"), destination, gate, entrance);
	}
	if (target.has("switch_shell_slot")) {
		if (!num_ok(target["switch_shell_slot"])) return Variant();
		return Array::make(String("switch_shell"), as_int(target["switch_shell_slot"]));
	}
	if (target.has("create_shell")) {
		if (!num_ok(target["create_shell"])) return Variant();
		return Array::make(String("create_shell"), as_int(target["create_shell"]));
	}
	if (target.has("toaster_dispenser")) {
		if (!num_ok(target["toaster_dispenser"])) return Variant();
		return Array::make(String("dispenser"), as_int(target["toaster_dispenser"]));
	}
	if (target.has("toaster_station")) return Array::make(String("toaster_station"));
	if (target.get("key_master", false).booleanize()) return Array::make(String("key_master"));
	if (target.get("derelict_sealed", false).booleanize()) return Array::make(String("derelict_sealed"));
	if (target.get("native_ui", false).booleanize()) return Array::make(String("native_ui"));
	if (kind == String("pillar")) return Array::make(String("deposit"));
	if (kind == String("santa")) return Array::make(String("buy_shop"));
	if (kind == String("hat")) return Array::make(String("buy_hat"));
	if (kind == String("skin")) return Array::make(String("buy_skin"));
	if (kind == String("uc")) return Array::make(String("exchange"));
	if (kind == String("world_object")) return Array::make(String("world_object"));
	// (the last two tests read target.node: a target without one stops the script)
	if (!target.has("node")) return Variant();
	if (kind == String("chest")) return Array::make(String("open_chest"));
	if (!kind.is_empty()) return Array::make(String("activated"));
	return Array();
}

void PressRules::_bind_methods() {
	ClassDB::bind_static_method("PressRules", D_METHOD("input_plan", "hit", "blast", "homing"), &PressRules::input_plan);
	ClassDB::bind_static_method("PressRules", D_METHOD("overlap_score", "body", "object"), &PressRules::overlap_score);
	ClassDB::bind_static_method("PressRules", D_METHOD("press_score", "boxes", "body", "box", "span", "now"), &PressRules::press_score);
	ClassDB::bind_static_method("PressRules", D_METHOD("best_target", "targets", "target_boxes", "id", "body", "span", "now"), &PressRules::best_target);
	ClassDB::bind_static_method("PressRules", D_METHOD("press_action", "target", "kind", "ctx"), &PressRules::press_action);
}
