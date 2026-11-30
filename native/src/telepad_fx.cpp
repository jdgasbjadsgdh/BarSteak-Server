#include "telepad_fx.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <utility>
#include <vector>

using namespace godot;
using namespace script_values;

Variant TelepadFx::present(Dictionary record, Dictionary out, const String &key, const Dictionary &locations, const Dictionary &feet_of, int64_t now,
		int64_t fx_next) {
	// --- read and check everything first: a deferral changes nothing ---
	// anchor -> its partner anchor, in publication order
	std::vector<std::pair<int64_t, int64_t>> partner;
	const Array oids = out.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		const Variant oid = oids[i];
		if (out[oid].get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary row = out[oid];
		Variant target;
		const Variant reaction = row.get("interactreaction", Variant());
		if (reaction.get_type() == Variant::DICTIONARY) {
			const Variant teleport = Dictionary(reaction).get("teleport", Dictionary());
			if (teleport.get_type() != Variant::DICTIONARY) return Variant();
			target = Dictionary(teleport).get("objid", Variant());
		}
		if (target.get_type() == Variant::NIL) continue;
		if (oid.get_type() != Variant::INT) return Variant(); // (published rows are keyed by int ids)
		const int64_t anchor = oid;
		if (!out.has(anchor + 1)) continue;
		if (out[anchor + 1].get_type() != Variant::DICTIONARY) return Variant();
		const Variant vid = Dictionary(out[anchor + 1]).get("vid", String());
		if (!str_ok(vid)) return Variant();
		if (!String(vid).begins_with("dumb.telepad")) continue;
		if (!num_ok(target)) return Variant();
		partner.push_back({ anchor, as_int(target) });
	}
	if (partner.empty()) return Dictionary();
	const auto partner_of = [&partner](int64_t anchor) -> int64_t {
		for (const auto &pair : partner) {
			if (pair.first == anchor) return pair.second;
		}
		return -2;
	};

	const Variant previous_v = record.get("pad_prev", Dictionary());
	if (previous_v.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary previous = previous_v;
	Dictionary previous_new = previous.duplicate();
	std::vector<std::pair<std::pair<int64_t, int64_t>, int64_t>> uses; // ((from, to), client)
	const Array ids = locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Variant id = ids[i];
		const Variant at = locations[id];
		if (!str_ok(at)) return Variant();
		if (String(at) != key || !feet_of.has(id)) continue;
		if (feet_of[id].get_type() != Variant::VECTOR2) return Variant();
		const Vector2 feet = feet_of[id];
		int64_t on = -1;
		for (const auto &pair : partner) {
			const Dictionary row = out[pair.first];
			const Variant x = row.get("xmp", 0);
			if (!num_ok(x)) return Variant();
			const Variant y = row.get("ymp", 0);
			if (!num_ok(y)) return Variant();
			const Variant w = row.get("wmp", 0);
			if (!num_ok(w)) return Variant();
			const double ax = as_float(x) / 512.0, ay = as_float(y) / 512.0, width = as_float(w) / 512.0;
			const double aw = width > 16.0 ? width : 16.0; // maxf
			if (double(feet.x) >= ax - 4.0 && double(feet.x) <= ax + aw + 4.0 && std::fabs(double(feet.y) - ay) <= 12.0) {
				on = pair.first;
				break;
			}
		}
		const Variant before_v = previous_new.get(id, Dictionary());
		if (before_v.get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary before = before_v;
		if (on >= 0) {
			const Variant was = before.get("anchor", -1);
			if (!num_ok(was)) return Variant();
			if (as_int(was) >= 0 && partner_of(as_int(was)) == on) {
				const Variant was_at = before.get("feet", feet);
				if (was_at.get_type() != Variant::VECTOR2) return Variant();
				if (double(feet.distance_to(Vector2(was_at))) > JUMP_PX) {
					if (!num_ok(id)) return Variant();
					uses.push_back({ { as_int(was), on }, as_int(id) });
				}
			}
		}
		Dictionary stands;
		stands["anchor"] = on;
		stands["feet"] = feet;
		previous_new[id] = stands;
	}
	const Array known = previous_new.keys();
	for (int64_t i = 0; i < known.size(); ++i) {
		const Variant at = locations.get(known[i], String());
		if (!str_ok(at)) return Variant();
		if (String(at) != key) previous_new.erase(known[i]);
	}

	const Variant lit_v = record.get("pad_lit_until", Dictionary());
	if (lit_v.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary lit = lit_v;
	Dictionary lit_new = lit.duplicate();
	for (const auto &use : uses) {
		lit_new[use.first.first] = now + LIT_MS;
		lit_new[use.first.second] = now + LIT_MS;
	}
	const Array lit_keys = lit_new.keys();
	for (int64_t i = 0; i < lit_keys.size(); ++i) {
		const Variant until = lit_new[lit_keys[i]];
		if (!num_ok(until)) return Variant();
		if (as_int(until) <= now) lit_new.erase(lit_keys[i]);
	}
	std::vector<std::pair<int64_t, Dictionary>> lit_pads; // (the pad's id, its lit row)
	for (const auto &pair : partner) {
		if (!lit_new.has(pair.first)) continue;
		Dictionary pad = Dictionary(out[pair.first + 1]).duplicate(true);
		pad["vid"] = String("dumb.telepadtrigger");
		lit_pads.push_back({ pair.first + 1, pad });
	}
	Array use_rows, creates, ends;
	for (const auto &use : uses) {
		Array pair_creates;
		for (const int64_t anchor : { use.first.first, use.first.second }) {
			const Dictionary pad = out[anchor + 1];
			const Variant x = pad.get("xmp", 0), y = pad.get("ymp", 0);
			if (!num_ok(x) || !num_ok(y)) return Variant();
			fx_next += 1;
			ends.append(Array::make(now + FX_MS, key, FX_IDS + fx_next));
			Dictionary props;
			props["xmp"] = as_int(x) + 13 * 256;
			props["ymp"] = as_int(y) + 13 * 256;
			props["wmp"] = 70 * 256;
			props["hmp"] = 150 * 256;
			props["lifetime"] = 594;
			props["z"] = -5;
			props["vid"] = String("dumb.teleportfx");
			props["draw"] = true;
			Dictionary create;
			create["objid"] = FX_IDS + fx_next;
			create["props"] = props;
			Dictionary update;
			update["create"] = create;
			pair_creates.append(update);
		}
		use_rows.append(Array::make(use.first.first, use.first.second, use.second));
		creates.append(pair_creates);
	}

	// --- all read: change the record and the publication ---
	const auto refill = [](Dictionary &into, const Dictionary &from) {
		into.clear();
		const Array keys = from.keys();
		for (int64_t i = 0; i < keys.size(); ++i) into[keys[i]] = from[keys[i]];
	};
	refill(previous, previous_new);
	record["pad_prev"] = previous;
	refill(lit, lit_new);
	record["pad_lit_until"] = lit;
	for (const auto &pad : lit_pads) out[pad.first] = pad.second;
	Dictionary shown;
	shown["uses"] = use_rows;
	shown["creates"] = creates;
	shown["ends"] = ends;
	shown["fx_next"] = fx_next;
	return shown;
}

Variant TelepadFx::fx_due(const Array &ends, const String &key, int64_t now) {
	Array due, keep;
	for (int64_t i = 0; i < ends.size(); ++i) {
		if (ends[i].get_type() != Variant::ARRAY) return Variant();
		const Array row = ends[i];
		if (row.size() < 2 || !str_ok(row[1]) || !num_ok(row[0])) return Variant();
		if (String(row[1]) == key && as_int(row[0]) <= now) {
			if (row.size() < 3 || !num_ok(row[2])) return Variant();
			Dictionary destroy;
			destroy["ownerid"] = 1;
			destroy["objid"] = as_int(row[2]);
			destroy["reason"] = 6;
			Dictionary update;
			update["destroy"] = destroy;
			due.append(update);
		} else if (now - as_int(row[0]) < 60000) { // a closed room's are dropped after a minute
			keep.append(row);
		}
	}
	return Array::make(due, keep);
}

Array TelepadFx::constants() { return Array::make(FX_IDS, JUMP_PX, LIT_MS, FX_MS); }

void TelepadFx::_bind_methods() {
	ClassDB::bind_static_method("TelepadFx", D_METHOD("present", "record", "out", "key", "locations", "feet", "now", "fx_next"), &TelepadFx::present);
	ClassDB::bind_static_method("TelepadFx", D_METHOD("fx_due", "ends", "key", "now"), &TelepadFx::fx_due);
	ClassDB::bind_static_method("TelepadFx", D_METHOD("constants"), &TelepadFx::constants);
}
