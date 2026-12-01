#include "retail_play.hpp"

#include "run_room.hpp"

#include <play_rules.h>
#include <portal_rules.h>
#include <boss_win.h>
#include <death_play.h>
#include <social_play.h>
#include <trip_facts.h>
#include <world_json.h>

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector2i.hpp>

using namespace godot;

namespace standalone {

void RetailPlay::store_receivers(Dictionary record, Dictionary store) {
	Dictionary receivers;
	const Dictionary objects = store.get("objects", Dictionary());
	if (!store.has("meta") || store["meta"].get_type() != Variant::DICTIONARY) store["meta"] = Dictionary();
	Dictionary metas = store["meta"];
	const Dictionary published = record.get("objects", Dictionary());
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		if (!published.has(ids[i]) || objects[ids[i]].get_type() != Variant::DICTIONARY) continue;
		if (!metas.has(ids[i]) || metas[ids[i]].get_type() != Variant::DICTIONARY) metas[ids[i]] = Dictionary();
		Dictionary view;
		view["props"] = objects[ids[i]];
		view["meta"] = metas[ids[i]];
		view["alive"] = true;
		view["host"] = true;
		receivers[ids[i]] = view;
	}
	// a hub's own receivers (the dummy) stay
	const Dictionary was = record.get("receivers", Dictionary());
	const Array kept = was.keys();
	for (int64_t i = 0; i < kept.size(); ++i) {
		if (was[kept[i]].get_type() != Variant::DICTIONARY) continue;
		if (String(Dictionary(was[kept[i]]).get("kind", String())) == String("dummy")) receivers[kept[i]] = was[kept[i]];
	}
	record["receivers"] = receivers;
}

void RetailPlay::dummy_receiver(Dictionary record, int64_t oid) {
	if (!record.has("receivers") || record["receivers"].get_type() != Variant::DICTIONARY) record["receivers"] = Dictionary();
	Dictionary receivers = record["receivers"];
	Dictionary view;
	view["kind"] = String("dummy");
	receivers[oid] = view;
}

static RetailPlay::Result result_of(const Variant &out, bool reply) {
	RetailPlay::Result r;
	if (out.get_type() == Variant::NIL) return r;
	r.ok = true;
	if (!reply) {
		r.actions = out;
		return r;
	}
	const Dictionary d = out;
	r.actions = d.get("actions", Array());
	r.kill_pending = Variant(d.get("kill_pending", false)).booleanize();
	r.credit_local = Variant(d.get("credit_local", false)).booleanize();
	return r;
}

namespace {
struct CreditCheck {
	int64_t replies = 0, mismatches = 0, decodes = 0, decode_mismatches = 0, told = 0;
};
CreditCheck &credit_counts() {
	static CreditCheck counts;
	return counts;
}
// the first key path where two values differ ("" when equal)
String first_difference(const Variant &a, const Variant &b, const String &at, int depth = 0) {
	if (a.get_type() != b.get_type()) return at + " (type " + String::num_int64(a.get_type()) + " vs " + String::num_int64(b.get_type()) + ")";
	if (a.get_type() == Variant::DICTIONARY && depth < 12) {
		const Dictionary x = a, y = b;
		const Array keys = x.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			if (!y.has(keys[i])) return at + "/" + String(Variant(keys[i])) + " (only before)";
			const String d = first_difference(x[keys[i]], y[keys[i]], at + "/" + String(Variant(keys[i])), depth + 1);
			if (!d.is_empty()) return d;
		}
		const Array others = y.keys();
		for (int64_t i = 0; i < others.size(); ++i)
			if (!x.has(others[i])) return at + "/" + String(Variant(others[i])) + " (only after)";
		return String();
	}
	if (a.get_type() == Variant::ARRAY && depth < 12) {
		const Array x = a, y = b;
		if (x.size() != y.size()) return at + " (size " + String::num_int64(x.size()) + " vs " + String::num_int64(y.size()) + ")";
		for (int64_t i = 0; i < x.size(); ++i) {
			const String d = first_difference(x[i], y[i], at + "[" + String::num_int64(i) + "]", depth + 1);
			if (!d.is_empty()) return d;
		}
		return String();
	}
	return a == b ? String() : at + " (" + a.stringify().substr(0, 80) + " vs " + b.stringify().substr(0, 80) + ")";
}
} // namespace

bool RetailPlay::credit_check() {
	static const bool on = std::getenv("BARSTEAK_CREDIT_CHECK") != nullptr;
	return on;
}

String RetailPlay::credit_check_line() {
	const CreditCheck &c = credit_counts();
	return "replies=" + String::num_int64(c.replies) + " mismatches=" + String::num_int64(c.mismatches) + " decodes=" + String::num_int64(c.decodes) +
			" decode_mismatches=" + String::num_int64(c.decode_mismatches) + " rows_passed=" + String::num_int64(PlayRules::rows_passed()) +
			" rows_whole=" + String::num_int64(PlayRules::rows_whole());
}

void RetailPlay::credit_check_decode(bool same, const String &detail) {
	CreditCheck &c = credit_counts();
	++c.decodes;
	if (same) return;
	++c.decode_mismatches;
	if (c.told++ < 10) UtilityFunctions::print("CREDIT_CHECK_MISMATCH decode ", detail);
}

RetailPlay::Result RetailPlay::state_reply(Dictionary record, Dictionary client, const Dictionary &snapshot, const Dictionary &ctx) {
	if (!credit_check()) return result_of(PlayRules::state_reply(record, client, snapshot, ctx), true);
	// the whole way, on copies (the rows as a fresh decode would make them)
	Dictionary record_was = record.duplicate(true), client_was = client.duplicate(true), ctx_was = ctx.duplicate(true);
	const bool fast = PlayRules::fast_rows();
	PlayRules::fast_rows() = false;
	const Variant whole = PlayRules::state_reply(record_was, client_was, snapshot.duplicate(true), ctx_was);
	PlayRules::fast_rows() = fast;
	const Variant made = PlayRules::state_reply(record, client, snapshot, ctx);
	CreditCheck &c = credit_counts();
	++c.replies;
	String diff = first_difference(whole, made, "result");
	if (diff.is_empty()) diff = first_difference(record_was, record, "record");
	if (diff.is_empty()) diff = first_difference(client_was, client, "client");
	if (diff.is_empty()) diff = first_difference(ctx_was.get("mission_damage", Variant()), ctx.get("mission_damage", Variant()), "mission_damage");
	if (!diff.is_empty()) {
		++c.mismatches;
		if (c.told++ < 10) UtilityFunctions::print("CREDIT_CHECK_MISMATCH ", ctx.get("id", Variant()), " ", diff);
	}
	return result_of(made, true);
}

RetailPlay::Result RetailPlay::input(Dictionary record, Dictionary client, const Dictionary &input, const Dictionary &ctx) {
	return result_of(PlayRules::input(record, client, input, ctx), false);
}

RetailPlay::Result RetailPlay::state_extras(const Dictionary &record, Dictionary client, const Dictionary &props, const Dictionary &ctx) {
	return result_of(PlayRules::state_extras(record, client, props, ctx), false);
}

RetailPlay::Result RetailPlay::combo_claim(Dictionary client, const String &source, const Dictionary &ctx) {
	return result_of(PlayRules::combo_claim(client, source, ctx), false);
}

RetailPlay::Result RetailPlay::start_homing(Dictionary homing, const Dictionary &ctx) {
	return result_of(PlayRules::start_homing(homing, ctx), false);
}

Array RetailPlay::cancel_homing(Dictionary homing, int64_t id, const String &why) { return PlayRules::cancel_homing(homing, id, why); }

RetailPlay::Result RetailPlay::homing_due(Dictionary homing, const Dictionary &locations, int64_t now) {
	return result_of(PlayRules::homing_due(homing, locations, now), false);
}

RetailPlay::Result RetailPlay::quick_command(Dictionary player_quick, const Dictionary &ctx) {
	return result_of(PlayRules::quick_command(player_quick, ctx), false);
}

RetailPlay::Result RetailPlay::show_score(const Dictionary &character, const Dictionary &boss_tables, Dictionary ctx,
		const std::function<int64_t(int64_t type)> &tier_of) {
	if (!ctx.has("tiers") && tier_of) {
		const Dictionary given = ctx.get("charprops", Dictionary());
		const Dictionary props = given.is_empty() ? Dictionary(character.get("charprops", Dictionary())) : given;
		const Array items = props.get("items", Array());
		Array tiers;
		for (int64_t i = 0; i < items.size(); ++i)
			tiers.append(items[i].get_type() == Variant::DICTIONARY ? tier_of(int64_t(Dictionary(items[i]).get("type", (int64_t)0))) : (int64_t)0);
		ctx["tiers"] = tiers;
	}
	const Variant out = PlayRules::show_score(character, boss_tables, ctx);
	Result r;
	if (out.get_type() != Variant::DICTIONARY) return r;
	r.ok = true;
	r.actions = Dictionary(out).get("actions", Array());
	return r;
}

bool RetailPlay::held_replies(Dictionary client, const Dictionary &snapshot, int64_t now) {
	return PlayRules::held_replies(client, snapshot, now).get_type() != Variant::NIL;
}

RetailPlay::Result RetailPlay::settle(Dictionary record, Dictionary client, const Dictionary &ctx) {
	return result_of(PlayRules::settle(record, client, ctx), false);
}

void RetailPlay::apply(RetailRunRoom &room, const Array &actions) {
	for (int64_t i = 0; i < actions.size(); ++i) {
		if (actions[i].get_type() != Variant::ARRAY) continue;
		const Array a = actions[i];
		if (a.is_empty()) continue;
		const String what = a[0];
		if (what == String("damage") && a.size() >= 4) room.damage(int64_t(a[1]), int64_t(a[2]), int64_t(a[3]));
		else if (what == String("destroyed") && a.size() >= 3) room.destroyed(int64_t(a[1]), int64_t(a[2]));
		else if (what == String("interact") && a.size() >= 3) room.interact(int64_t(a[1]), int64_t(a[2]));
	}
}

RetailPlay::Trip RetailPlay::portal_trip(Dictionary book, Dictionary ctx, const std::function<bool(int64_t id, int64_t zone)> &take_key_drop) {
	Trip trip;
	ctx = ctx.duplicate(); // the caller's stays as given (its character is changed in place, as the server's)
	ctx.erase("paid");
	for (int pass = 0; pass < 2; ++pass) {
		const Variant out = PlayRules::travel(book, ctx);
		if (out.get_type() != Variant::DICTIONARY) return Trip();
		const Dictionary d = out;
		const Array actions = d.get("actions", Array());
		trip.actions.append_array(actions);
		const Array result = d.get("result", Array());
		if (!result.is_empty() && String(result[0]) == String("need_paid") && pass == 0) {
			ctx["paid"] = take_key_drop ? take_key_drop(int64_t(ctx.get("id", (int64_t)0)), int64_t(result[1])) : false;
			continue;
		}
		if (result.is_empty() || String(result[0]) == String("need_paid")) return Trip();
		trip.result = result;
		trip.ok = true;
		return trip;
	}
	return Trip();
}

RetailPlay::Trip RetailPlay::press_trip(Dictionary book, const Array &press, int64_t now,
		const std::function<String(const String &run)> &run_entrance,
		const std::function<Dictionary(const String &destination, const String &pressed_gate)> &trip_ctx,
		const std::function<bool(int64_t id, int64_t zone)> &take_key_drop, int64_t capacity_override) {
	if (press.size() < 4 || String(press[0]) != String("travel") || !trip_ctx) return Trip();
	String destination = press[1];
	const String pressed_gate = press[2];
	if (Variant(press[3]).booleanize()) {
		// run_entrance: the open portal's own entrance while it takes players
		const String open = PlayRules::entrance(book, destination, pressed_gate, now,
				capacity_override > 0 ? capacity_override : PortalRules::capacity(destination));
		if (!open.is_empty()) destination = open;
		else if (run_entrance) destination = run_entrance(destination);
	}
	if (destination == String("lobby")) destination = String("eschaton");
	Dictionary ctx = trip_ctx(destination, pressed_gate);
	ctx["destination"] = destination;
	ctx["pressed_gate"] = pressed_gate;
	if (!ctx.has("now")) ctx["now"] = now;
	if (capacity_override > 0 && !ctx.has("capacity")) ctx["capacity"] = capacity_override;
	return portal_trip(book, ctx, take_key_drop);
}

Dictionary RetailPlay::load_trip_tables(const std::string &path, std::string *error) {
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		if (error) *error = "cannot read " + path;
		return Dictionary();
	}
	std::stringstream buffer;
	buffer << in.rdbuf();
	const std::string text = buffer.str();
	std::string why;
	const Variant parsed = WorldJson::parse_utf8(text.data(), text.size(), &why);
	if (parsed.get_type() != Variant::DICTIONARY || !Dictionary(parsed).has("missions")) {
		if (error) *error = path + ": not the trip tables (" + why + ")";
		return Dictionary();
	}
	Dictionary tables = parsed;
	tables["derelict_zone"] = (int64_t)double(tables.get("derelict_zone", -1.0));
	return tables;
}

// {"f": hex}: a float's tagged form
static Dictionary object_f(const Variant &hex) {
	Dictionary f;
	f["f"] = hex;
	return f;
}

Variant RetailPlay::untag(const Variant &t) {
	if (t.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary d = t;
	if (d.has("z")) return Variant();
	if (d.has("b")) return Variant(d["b"]).booleanize();
	if (d.has("i")) return String(d["i"]).to_int();
	if (d.has("f")) {
		const std::string h = std::string(String(d["f"]).utf8().get_data());
		uint8_t bytes[8] = { 0 };
		for (int i = 0; i < 8 && i * 2 + 1 < (int)h.size(); ++i) bytes[i] = (uint8_t)std::stoi(h.substr(i * 2, 2), nullptr, 16);
		double x = 0.0;
		std::memcpy(&x, bytes, 8);
		return x;
	}
	if (d.has("s")) return String(d["s"]);
	if (d.has("n")) return StringName(String(d["n"]));
	auto bits = [](const Variant &hex) { return double(untag(object_f(hex))); };
	if (d.has("v2")) {
		const Array a = d["v2"];
		return Vector2((real_t)bits(a[0]), (real_t)bits(a[1]));
	}
	if (d.has("v2i")) {
		const Array a = d["v2i"];
		return Vector2i((int32_t)String(a[0]).to_int(), (int32_t)String(a[1]).to_int());
	}
	if (d.has("r2")) {
		const Array a = d["r2"];
		return Rect2((real_t)bits(a[0]), (real_t)bits(a[1]), (real_t)bits(a[2]), (real_t)bits(a[3]));
	}
	if (d.has("a")) {
		Array out;
		const Array a = d["a"];
		for (int64_t i = 0; i < a.size(); ++i) out.append(untag(a[i]));
		return out;
	}
	if (d.has("d")) {
		Dictionary out;
		const Array pairs = d["d"];
		for (int64_t i = 0; i < pairs.size(); ++i) {
			const Array kv = pairs[i];
			out[untag(kv[0])] = untag(kv[1]);
		}
		return out;
	}
	if (d.has("ps")) {
		PackedStringArray out;
		const Array a = d["ps"];
		for (int64_t i = 0; i < a.size(); ++i) out.append(String(a[i]));
		return out;
	}
	if (d.has("pf32")) {
		PackedFloat32Array out;
		const Array a = d["pf32"];
		for (int64_t i = 0; i < a.size(); ++i) out.append((float)bits(a[i]));
		return out;
	}
	return Variant();
}

Dictionary RetailPlay::load_boss_tables(const std::string &path, std::string *error) {
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		if (error) *error = "cannot read " + path;
		return Dictionary();
	}
	std::stringstream buffer;
	buffer << in.rdbuf();
	const std::string text = buffer.str();
	std::string why;
	const Variant tables = untag(WorldJson::parse_utf8(text.data(), text.size(), &why));
	if (tables.get_type() != Variant::DICTIONARY || !Dictionary(tables).has("score_tables")) {
		if (error) *error = path + ": not the boss tables (" + why + ")";
		return Dictionary();
	}
	return tables;
}

namespace {
standalone::RetailPlay::Death death_of(const Variant &out) {
	standalone::RetailPlay::Death d;
	if (out.get_type() == Variant::ARRAY) {
		d.ok = true;
		d.actions = out;
	} else if (out.get_type() == Variant::DICTIONARY) {
		d.ok = true;
		d.actions = Dictionary(out).get("actions", Array());
		d.result = Variant(Dictionary(out).get("result", false)).booleanize();
	}
	return d;
}
} // namespace

RetailPlay::Death RetailPlay::died(Dictionary hub, const Dictionary &boss_tables, Dictionary ctx, const std::function<int64_t(int64_t type)> &tier_of) {
	if (!ctx.has("tiers") && tier_of && ctx.has("id")) {
		// show_score's tiers: each item of the fallen shell, by the catalogue
		const Dictionary characters = hub.get("characters", Dictionary());
		const Variant c = characters.get(ctx["id"], Dictionary());
		const Variant props = c.get_type() == Variant::DICTIONARY ? Dictionary(c).get("charprops", Dictionary()) : Variant(Dictionary());
		const Array items = props.get_type() == Variant::DICTIONARY ? Array(Dictionary(props).get("items", Array())) : Array();
		Array tiers;
		for (int64_t i = 0; i < items.size(); ++i)
			tiers.append(items[i].get_type() == Variant::DICTIONARY ? tier_of(int64_t(Dictionary(items[i]).get("type", (int64_t)0))) : (int64_t)0);
		ctx["tiers"] = tiers;
	}
	return death_of(DeathPlay::died(hub, boss_tables, ctx));
}

RetailPlay::Death RetailPlay::revive(Dictionary hub, const Dictionary &boss_tables, const Dictionary &ctx) {
	return death_of(DeathPlay::revive(hub, boss_tables, ctx));
}

RetailPlay::Death RetailPlay::revive_command(Dictionary hub, const Dictionary &boss_tables, const Dictionary &ctx) {
	return death_of(DeathPlay::revive_command(hub, boss_tables, ctx));
}

RetailPlay::Death RetailPlay::arrival(Dictionary hub, const Dictionary &ctx) {
	return death_of(DeathPlay::arrival(hub, ctx));
}

Dictionary RetailPlay::load_shield_tables(const std::string &path, std::string *error) {
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		if (error) *error = "cannot read " + path;
		return Dictionary();
	}
	std::stringstream buffer;
	buffer << in.rdbuf();
	const std::string text = buffer.str();
	std::string why;
	const Variant tables = untag(WorldJson::parse_utf8(text.data(), text.size(), &why));
	if (tables.get_type() != Variant::DICTIONARY || !Dictionary(tables).has("boxes")) {
		if (error) *error = path + ": not the shield tables (" + why + ")";
		return Dictionary();
	}
	return tables;
}

RetailPlay::Result RetailPlay::boss_defeated(Dictionary hub, const Dictionary &tables, const Dictionary &ctx) {
	return result_of(BossWin::defeated(hub, tables, ctx), false);
}

Dictionary RetailPlay::load_social_tables(const std::string &path, std::string *error) {
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		if (error) *error = "cannot read " + path;
		return Dictionary();
	}
	std::stringstream buffer;
	buffer << in.rdbuf();
	const std::string text = buffer.str();
	std::string why;
	const Variant parsed = WorldJson::parse_utf8(text.data(), text.size(), &why);
	if (parsed.get_type() != Variant::DICTIONARY || !Dictionary(parsed).has("player_commands")) {
		if (error) *error = path + ": not the social tables (" + why + ")";
		return Dictionary();
	}
	Dictionary tables = parsed;
	tables["registry_price"] = (int64_t)double(tables.get("registry_price", 50000.0));
	return tables;
}

RetailPlay::Result RetailPlay::social_text(Dictionary social, const Dictionary &tables, const Dictionary &ctx, const String &text) {
	return result_of(SocialPlay::text(social, tables, ctx, text), false);
}

RetailPlay::Result RetailPlay::faction_request(Dictionary social, const Dictionary &tables, const Dictionary &ctx, int64_t action, const String &name) {
	return result_of(SocialPlay::faction_request(social, tables, ctx, action, name), false);
}

RetailPlay::Result RetailPlay::social_tick(Dictionary social, const Dictionary &tables, const Dictionary &ctx) {
	return result_of(SocialPlay::tick(social, tables, ctx), false);
}

Dictionary RetailPlay::trip_ctx(const Dictionary &tables, const String &destination, const String &here, const String &here_map) {
	return TripFacts::trip_ctx(tables, destination, here, here_map);
}

String RetailPlay::run_entrance_rest(const Dictionary &tables, const String &run, bool quick, int64_t elite_held, bool *elite_trip) {
	const Array rest = TripFacts::run_entrance_rest(tables, run, quick, elite_held);
	if (elite_trip) *elite_trip = Variant(rest[1]).booleanize();
	return rest[0];
}

} // namespace standalone
