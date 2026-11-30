#include "chest_loot.h"

#include "script_values.h"
#include "uc_exchange.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>

using namespace godot;
using namespace script_values;

String ChestLoot::who(const String &account, int64_t id) {
	return !account.is_empty() ? String("account:") + account.to_lower() : String("client:") + num(id);
}

Variant ChestLoot::playing_here(const Array &clients, const Dictionary &locations, const Dictionary &record, const Dictionary &skip, bool skip_has) {
	Array out;
	for (int64_t i = 0; i < clients.size(); ++i) {
		// `for peer: Dictionary in ...`
		if (clients[i].get_type() != Variant::DICTIONARY) return Variant();
		const Dictionary peer = clients[i];
		const Variant id_v = peer.get("id", 0);
		if (!num_ok(id_v)) return Variant();
		const int64_t id = as_int(id_v);
		if (skip.has(id) == skip_has) continue;
		// `locations.get(id, "") != record["key"]`: two texts (anything else: the script's own rules)
		if (!record.has("key")) return Variant();
		const Variant key = record["key"], at = locations.get(id, String());
		const auto text = [](const Variant &v) { return v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME; };
		const bool no_key = key.get_type() == Variant::NIL, nowhere = at.get_type() == Variant::NIL;
		if (no_key != nowhere) continue; // null differs from anything else
		if (no_key) return Variant(); // (both null: String(null) below is the script's error)
		if (!text(key) || !text(at)) return Variant();
		if (String(at) != String(key)) continue;
		const Variant phase = peer.get("phase", 0), world = peer.get("world", String());
		if (!num_ok(phase)) return Variant();
		if (as_int(phase) != 3) continue;
		if (!str_ok(world)) return Variant();
		if (String(world) != String(key)) continue;
		out.append(id);
	}
	return out;
}

Vector2 ChestLoot::throw_spot(const Vector2 &feet, int64_t index, double first_side, double spread_px, double spread_max, double height) {
	const double side = index % 2 == 0 ? first_side : -first_side;
	// clampf(side * SPREAD_PX * float(index / 2 + 1), -SPREAD_MAX, SPREAD_MAX), -SIZE.y * 0.5
	const double x = std::clamp(side * spread_px * double(index / 2 + 1), -spread_max, spread_max);
	return feet + Vector2(real_t(x), real_t(-height * 0.5));
}

Variant ChestLoot::uc_items(const Array &amounts, Dictionary sent, int64_t id, const String &account) {
	const String key = who(account, id);
	if (sent.has(key)) {
		sent[id] = true;
		return Array::make(1, key, Array());
	}
	// (the script reads the amounts only now: a bad one is its error)
	for (int64_t i = 0; i < amounts.size(); ++i) {
		if (!num_ok(amounts[i])) return Variant();
	}
	sent[key] = true;
	sent[id] = true;
	Array out;
	for (int64_t i = 0; i < amounts.size(); ++i) {
		const int64_t type = UcExchange::uc_item_type(as_int(amounts[i]));
		if (type <= 0) continue;
		Dictionary item;
		item["type"] = type;
		out.append(item);
	}
	return Array::make(2, key, out);
}

Variant ChestLoot::uc_throws(const Array &amounts, Dictionary sent, const Vector2 &feet, const Array &ids, const Dictionary &accounts, double spread_px,
		double spread_max, double height) {
	for (int64_t i = 0; i < ids.size(); ++i) {
		if (ids[i].get_type() != Variant::INT || !str_ok(accounts.get(ids[i], String()))) return Variant();
	}
	bool amounts_ok = true;
	for (int64_t i = 0; i < amounts.size(); ++i) amounts_ok = amounts_ok && num_ok(amounts[i]);
	// on a copy first: a deferral leaves the chest's ledger as it was
	Dictionary ledger = sent.duplicate();
	Array effects;
	for (int64_t i = 0; i < ids.size(); ++i) {
		const int64_t id = ids[i];
		const String key = who(accounts.get(id, String()), id);
		if (ledger.has(key)) {
			// logged once per other client of an account that already had
			// this chest's UC (the client it went to is in `sent` too)
			if (!ledger.has(id)) {
				ledger[id] = true;
				effects.append(Array::make(String("already"), id, key));
			}
			continue;
		}
		// (the script reads the amounts only now: a bad one is its error)
		if (!amounts_ok) return Variant();
		ledger[key] = true;
		ledger[id] = true;
		Array types;
		for (int64_t index = 0; index < amounts.size(); ++index) {
			const int64_t type = UcExchange::uc_item_type(as_int(amounts[index]));
			if (type <= 0) continue;
			// the other side of the chest from its keys' first throw
			effects.append(Array::make(String("loot"), id, throw_spot(feet, index, 1.0, spread_px, spread_max, height), type));
			types.append(type);
		}
		effects.append(Array::make(String("sent"), id, key, types));
	}
	const Array keys = ledger.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (!sent.has(keys[i])) sent[keys[i]] = ledger[keys[i]];
	}
	return effects;
}

void ChestLoot::_bind_methods() {
	ClassDB::bind_static_method("ChestLoot", D_METHOD("who", "account", "id"), &ChestLoot::who);
	ClassDB::bind_static_method("ChestLoot", D_METHOD("playing_here", "clients", "locations", "record", "skip", "skip_has"), &ChestLoot::playing_here);
	ClassDB::bind_static_method("ChestLoot", D_METHOD("throw_spot", "feet", "index", "first_side", "spread_px", "spread_max", "height"), &ChestLoot::throw_spot);
	ClassDB::bind_static_method("ChestLoot", D_METHOD("uc_items", "amounts", "sent", "id", "account"), &ChestLoot::uc_items);
	ClassDB::bind_static_method("ChestLoot", D_METHOD("uc_throws", "amounts", "sent", "feet", "ids", "accounts", "spread_px", "spread_max", "height"),
			&ChestLoot::uc_throws);
}
