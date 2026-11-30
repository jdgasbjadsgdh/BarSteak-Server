#include "admin_model.h"

#include "admin_play.h"
#include "chest_items.h"
#include "compact_save.h"
#include "death_play.h"
#include "elite_key.h"
#include "extra_shells.h"
#include "item_catalogue.h"
#include "item_data_rules.h"
#include "key_depository_rules.h"
#include "new_player_tables.h"
#include "player_boost_stats.h"
#include "player_save_items.h"
#include "retail_character_write.h"
#include "retail_command_rules.h"
#include "retail_model.h"
#include "retail_shell_stats.h"
#include "room_travel.h"
#include "social_play.h"

#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/marshalls.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>

using namespace godot;

namespace {

String num(int64_t n) { return String::num_int64(n); }
bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool is_list(const Variant &v) { return v.get_type() == Variant::ARRAY; }
bool is_text(const Variant &v) { return v.get_type() == Variant::STRING || v.get_type() == Variant::STRING_NAME; }
bool is_num(const Variant &v) { return v.get_type() == Variant::INT || v.get_type() == Variant::FLOAT; }
int64_t as_int(const Variant &v) {
	if (v.get_type() == Variant::FLOAT) return int64_t(double(v));
	if (v.get_type() == Variant::BOOL) return bool(v) ? 1 : 0;
	if (is_text(v)) return String(v).to_int();
	return v.get_type() == Variant::INT ? int64_t(v) : 0;
}
bool truthy(const Variant &v) { return v.booleanize(); }
Dictionary dict(const Dictionary &d, const char *key) { return d.has(key) && is_dict(d[key]) ? Dictionary(d[key]) : Dictionary(); }
Array list(const Dictionary &d, const char *key) { return d.has(key) && is_list(d[key]) ? Array(d[key]) : Array(); }
String text_of(const Variant &v) { return is_text(v) ? String(v) : String(); }
String key_of(const String &v) { return ItemDataRules::normalize_key(v); }
String join(const PackedStringArray &parts, const char *sep) { return String(sep).join(parts); }
PackedStringArray slice(const PackedStringArray &tokens, int64_t from, int64_t to = -1) {
	PackedStringArray out;
	const int64_t end = to < 0 ? tokens.size() : std::min<int64_t>(to, tokens.size());
	for (int64_t i = from; i < end; ++i) out.append(tokens[i]);
	return out;
}
// str(x) as GDScript prints it
String str(const Variant &v) { return v.stringify(); }

// every catalogue item's fields (Items._items), built once
const Dictionary &catalogue_items() {
	static Dictionary *items = nullptr;
	if (items == nullptr) {
		items = new Dictionary();
		const Array ids = ItemCatalogue::ids();
		for (int64_t i = 0; i < ids.size(); ++i) (*items)[ids[i]] = ItemCatalogue::item(ids[i]);
	}
	return *items;
}

// --- the command model on a plain RetailModel state -------------------------

struct Model {
	Dictionary s; // the RetailModel state, changed in place
	Dictionary t; // NewPlayerTables.model_tables()

	bool combat(const String &shell) const { return Array(t["combat_shells"]).has(shell); }
	String shell() const { return text_of(s.get("shell", String())); }
	String loadout_shell() const { return combat(shell()) ? shell() : text_of(s.get("_last_combat_shell", String())); }
	Array config() const {
		const String boost_shell = loadout_shell();
		const Dictionary configs = t["configs"];
		return configs.has(boost_shell) ? Array(configs[boost_shell]) : Array(configs["Wildfire"]);
	}
	// _recompute_from_boosts
	bool recompute() {
		const Variant v_v = PlayerBoostStats::recompute(s["boost_filled"], config(), s["equipment"]);
		if (!is_list(v_v)) return false;
		const Array v = v_v;
		static const char *roman[] = { "I", "II", "III", "IV", "V", "VI" };
		s["_base_max_health"] = v[0];
		s["max_health"] = v[1];
		s["health"] = v[1];
		s["max_energy"] = v[2];
		s["_second_ammo_multiple"] = v[3];
		s["energy"] = v[2];
		s["damage_bonus"] = v[4];
		s["armor"] = std::max<int64_t>(as_int(v[5]), 0);
		s["movement_speed"] = v[6];
		s["jump_height"] = v[7];
		s["critical_chance"] = v[8];
		s["critical_damage"] = v[9];
		s["mark"] = roman[std::clamp<int64_t>(as_int(v[10]), 0, 5)];
		return true;
	}
	int64_t current_mark() const { return RetailShellStats::mark(s["boost_filled"], config()); }
	void set_mark_target(int64_t mark) {
		Dictionary filled = s["boost_filled"];
		if (PlayerBoostStats::set_mark(filled, config(), mark).get_type() == Variant::NIL) {
			const int64_t level = std::clamp<int64_t>(mark - 1, 0, 5);
			const Array config_rows = config();
			for (int64_t i = 0; i < config_rows.size(); ++i) {
				const Dictionary row = config_rows[i];
				filled[row["key"]] = level * as_int(row["slots"]);
			}
		}
		recompute();
	}
	bool set_shell_cosmetic(const String &value) {
		if (text_of(s.get("shell_cosmetic", String())) == value) return false;
		s["shell_cosmetic"] = value;
		if (combat(loadout_shell())) {
			Dictionary cosmetics = s["shell_cosmetics"];
			cosmetics[loadout_shell()] = value;
		}
		return true;
	}
	bool unlock_implant_slot() {
		if (truthy(s.get("implant_slot_unlocked", false))) return false;
		s["implant_slot_unlocked"] = true;
		return true;
	}
	Dictionary keys() {
		if (!is_dict(s.get("keys", Variant()))) s["keys"] = Dictionary();
		return s["keys"];
	}
};

// --- the command's answer (AdminCommands._result and its extras) -------------

struct Res {
	bool ok = true;
	PackedStringArray messages;
	bool empty = false; // `{}`: a script error, no answer
	Dictionary extra;
};

Res result(bool ok, const PackedStringArray &messages) {
	Res r;
	r.ok = ok;
	r.messages = messages;
	return r;
}
Res fail(const String &line) { return result(false, PackedStringArray({ line })); }
Res done(const String &line) { return result(true, PackedStringArray({ line })); }

String unknown(const String &command) { return String("Unknown command '/") + command + String("'. Type /help."); }

struct Run {
	Dictionary books, tables, ctx;
	Dictionary model_tables; // tables.model
	int64_t id = 0;
	Array actions;
	Model m;
	bool restart = false;

	void act(const Array &a) { actions.append(a); }
	void chat(const String &line, bool error) { act(Array::make(String("chat"), id, line, error)); }
	void log(const String &line) { act(Array::make(String("log"), line)); }
	Dictionary character() const { return dict(ctx, "character"); }
	Dictionary room() const { return dict(ctx, "room"); }
	bool in_mission() const { return truthy(room().get("in_mission", false)); }
	Vector2 feet() const {
		const Variant v = ctx.get("feet", Vector2());
		return v.get_type() == Variant::VECTOR2 ? Vector2(v) : Vector2();
	}
	Dictionary names() const { return dict(ctx, "names"); }
	Dictionary steps() const { return dict(ctx, "steps"); }
	Array mt_list(const char *key) const { return list(model_tables, key); }
	int64_t mt_int(const char *key, int64_t fallback) const { return model_tables.has(key) ? as_int(model_tables[key]) : fallback; }
	String mt_text(const char *key) const { return text_of(model_tables.get(key, String())); }
	Dictionary room_tables() const { return dict(model_tables, "room_tables"); }
};

// createloot of one item at the caller's feet (RetailCommands)
void createloot(Run &r, const Dictionary &itemprops) {
	Dictionary loot;
	loot["props"] = RetailCommandRules::loot_props(r.feet(), 20.0);
	loot["itemprops"] = Array::make(itemprops);
	Dictionary delta;
	delta["createloot"] = loot;
	r.act(Array::make(String("delta"), r.id, delta));
}
void note_loot(Run &r, int64_t type) { r.act(Array::make(String("note_loot"), r.id, r.feet() - Vector2(0, 20), type)); }

// --- the item commands (/give, /spawn chest) ----------------------------------

Dictionary specs_of(const Dictionary &item) { return dict(item, "modifier_specs"); }
Dictionary spec_of(const Dictionary &item, const String &key) {
	const Dictionary specs = specs_of(item);
	return is_dict(specs.get(key, Variant())) ? Dictionary(specs[key]) : Dictionary();
}
bool flag(const Dictionary &spec) { return text_of(spec.get("kind", String("number"))) == String("flag"); }
bool count_modifier(const Dictionary &spec) { return truthy(ItemDataRules::is_count_modifier(spec)); }
String modifier_key(const Dictionary &item, const String &alias) { return text_of(ItemDataRules::modifier_key(item, alias)); }
String modifier_names_text(const Dictionary &item) {
	const Variant names = ItemDataRules::modifier_names(item);
	PackedStringArray out;
	if (names.get_type() == Variant::PACKED_STRING_ARRAY) out = names;
	else if (is_list(names)) {
		const Array a = names;
		for (int64_t i = 0; i < a.size(); ++i) out.append(text_of(a[i]));
	}
	return join(out, ", ");
}
Variant modifier_value(const Dictionary &item, const String &key, int64_t amount) {
	if (flag(spec_of(item, key))) return amount != 0;
	return ItemDataRules::modifier_input_to_rank(item, key, amount);
}
Variant bare_value(const Dictionary &spec) {
	if (flag(spec)) return true;
	if (count_modifier(spec)) return (int64_t)1;
	return as_int(spec.get("max_rank", (int64_t)1));
}
// {key, consumed} or {}
Dictionary match_modifier(const Dictionary &item, const PackedStringArray &tokens, int64_t start) {
	const int64_t maximum = std::min<int64_t>(tokens.size(), start + 3);
	for (int64_t finish = maximum; finish > start; --finish) {
		const String key = modifier_key(item, join(slice(tokens, start, finish), " "));
		if (!key.is_empty()) {
			Dictionary out;
			out["key"] = key;
			out["consumed"] = finish - start;
			return out;
		}
	}
	return Dictionary();
}
// _parse_modifier: {key, value, consumed[, bare]} or {}
Dictionary parse_modifier(const Dictionary &item, const PackedStringArray &tokens, int64_t start) {
	const String token = tokens[start];
	int64_t sep = token.find("=");
	if (sep < 0) sep = token.find(":");
	Dictionary out;
	if (sep > 0) {
		const String raw_key = token.substr(0, sep);
		const String raw_value = token.substr(sep + 1);
		const String key = modifier_key(item, raw_key);
		if (key.is_empty() || !raw_value.is_valid_int()) return Dictionary();
		out["key"] = key;
		out["value"] = modifier_value(item, key, raw_value.to_int());
		out["consumed"] = (int64_t)1;
		return out;
	}
	if (token.is_valid_int() && start + 1 < tokens.size()) {
		const Dictionary after = match_modifier(item, tokens, start + 1);
		if (!after.is_empty()) {
			const String key = after["key"];
			out["key"] = key;
			out["value"] = modifier_value(item, key, token.to_int());
			out["consumed"] = 1 + as_int(after["consumed"]);
			return out;
		}
	}
	const Dictionary matched = match_modifier(item, tokens, start);
	if (matched.is_empty()) return Dictionary();
	const String key = matched["key"];
	const int64_t consumed = as_int(matched["consumed"]);
	if (start + consumed < tokens.size() && String(tokens[start + consumed]).is_valid_int()) {
		out["key"] = key;
		out["value"] = modifier_value(item, key, String(tokens[start + consumed]).to_int());
		out["consumed"] = consumed + 1;
		return out;
	}
	out["key"] = key;
	out["value"] = bare_value(spec_of(item, key));
	out["consumed"] = consumed;
	out["bare"] = true;
	return out;
}
String modifier_summary(const Dictionary &item) {
	PackedStringArray out;
	const Dictionary applied = dict(item, "applied_modifiers");
	const Array keys = applied.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const String key = keys[i];
		const Dictionary spec = spec_of(item, key);
		const String display = text_of(spec.get("display", key));
		if (flag(spec)) {
			out.append(display);
			continue;
		}
		if (text_of(spec.get("input", String("rank"))) == String("total")) {
			const Array properties = spec.get("properties", Array());
			if (!properties.is_empty()) {
				out.append(display + String(" ") + str(item.get(properties[0], Variant())));
				continue;
			}
		}
		if (count_modifier(spec) || truthy(spec.get("separate_boosts", false))) {
			for (int64_t n = 0; n < std::max<int64_t>(as_int(applied[key]), 1); ++n) out.append(display);
			continue;
		}
		out.append(display + String(" rank ") + num(as_int(applied[key])));
	}
	return join(out, ", ");
}
PackedStringArray repeat_notes(const Dictionary &base, const Dictionary &named, const Dictionary &requested) {
	PackedStringArray notes;
	const Array keys = named.keys();
	const String name = text_of(base.get("display_name", String()));
	for (int64_t i = 0; i < keys.size(); ++i) {
		const String key = keys[i];
		if (as_int(named[key]) < 2) continue;
		const Dictionary spec = spec_of(base, key);
		const String label = text_of(spec.get("display", key));
		const int64_t limit = as_int(spec.get("max_rank", (int64_t)1));
		if (flag(spec) || !count_modifier(spec) || limit <= 1)
			notes.append(label + String(" rolls once on ") + name + String("; the repeat was ignored."));
		else if (as_int(requested.get(key, (int64_t)0)) > limit)
			notes.append(label + String(" rolls at most ") + num(limit) + String(" times on ") + name + String("; the extra ") +
					(as_int(requested[key]) - limit == 1 ? "was" : "were") + String(" ignored."));
	}
	return notes;
}
int64_t requested_count(const Dictionary &item, const Dictionary &requested) {
	int64_t total = 0;
	const Array keys = requested.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary spec = spec_of(item, keys[i]);
		if (flag(spec)) {
			total += truthy(requested[keys[i]]) ? 1 : 0;
			continue;
		}
		const int64_t rank = std::clamp<int64_t>(as_int(requested[keys[i]]), 0, as_int(spec.get("max_rank", (int64_t)1)));
		if (rank > 0) total += as_int(ItemDataRules::modifier_weight(spec, rank));
	}
	return total;
}
String shortest_alias(const Dictionary &item) {
	const String id = text_of(item.get("id", String()));
	if (id.find("_") < 0) return id;
	String best;
	const Variant aliases_v = item.get("command_aliases", Array());
	Array aliases;
	if (aliases_v.get_type() == Variant::PACKED_STRING_ARRAY) {
		const PackedStringArray p = aliases_v;
		for (int64_t i = 0; i < p.size(); ++i) aliases.append(p[i]);
	} else if (is_list(aliases_v)) aliases = aliases_v;
	for (int64_t i = 0; i < aliases.size(); ++i) {
		const String text = text_of(aliases[i]);
		if (text.find(" ") < 0 && text.length() > best.length()) best = text;
	}
	return !best.is_empty() ? best : id;
}
Array form_numbers(const Dictionary &item) {
	Array numbers;
	const Array keys = dict(item, "forms").keys();
	for (int64_t i = 0; i < keys.size(); ++i) numbers.append(as_int(keys[i]));
	numbers.sort();
	return numbers;
}
bool has_form(const Dictionary &item, int64_t form) {
	const Dictionary forms = dict(item, "forms");
	const Array keys = forms.keys();
	for (int64_t i = 0; i < keys.size(); ++i)
		if (as_int(keys[i]) == form) return true;
	return false;
}

// RetailCommands.not_in_real_game: "" when the real game had it all
String not_in_real_game(const Dictionary &item) {
	if (item.is_empty()) return String();
	const String name = text_of(item.get("display_name", String()));
	if (text_of(item.get("id", String())).begins_with("superior_")) return name;
	const Dictionary applied = dict(item, "applied_modifiers");
	const Array keys = applied.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary spec = spec_of(item, keys[i]);
		if (truthy(spec.get("command_only", false))) return text_of(spec.get("display", keys[i])) + String(" on ") + name;
		if (spec.has("roll_max_rank") && as_int(applied[keys[i]]) > as_int(spec["roll_max_rank"]))
			return num(as_int(applied[keys[i]])) + String(" ") + text_of(spec.get("display", keys[i])) + String(" modifiers on ") + name;
	}
	return String();
}

Dictionary kind_spec(Run &r, const char *kind) {
	Dictionary out;
	out["kind"] = as_int(dict(r.model_tables, "pickup_kinds").get(kind, (int64_t)-1));
	return out;
}
Dictionary super_stat_spec(Run &r) {
	Dictionary out = kind_spec(r, "BOOST");
	out["key"] = r.mt_text("super_stat");
	out["tier"] = (int64_t)5;
	return out;
}
Dictionary implant_slot_spec(Run &r) { return kind_spec(r, "SLOT"); }
Dictionary key_spec(Run &r, int64_t zone) {
	Dictionary out = kind_spec(r, "KEY");
	out["zone"] = zone;
	return out;
}
Array ec_specs(Run &r, int64_t amount) {
	Array out;
	int64_t left = amount;
	const Array pieces = r.mt_list("ec_pieces");
	for (int64_t i = 0; i < pieces.size(); ++i) {
		const int64_t piece = as_int(pieces[i]);
		while (left >= piece) {
			Dictionary spec = kind_spec(r, "EC");
			spec["amount"] = piece;
			out.append(spec);
			left -= piece;
		}
	}
	return out;
}
// _key_zone_at: [zone, tokens used] or [-1, 0]
Array key_zone_at(const PackedStringArray &tokens, int64_t start, int64_t stop) {
	const Array pillars = KeyDepositoryRules::pillar_zones();
	const int64_t elite = EliteKey::zone();
	for (int64_t end = stop; end > start; --end) {
		const int64_t zone = KeyDepositoryRules::zone_from_text(join(slice(tokens, start, end), " "));
		if (zone >= 0 && (pillars.has(zone) || zone == elite)) return Array::make(zone, end - start);
	}
	return Array::make((int64_t)-1, (int64_t)0);
}

Res give_key(Run &r, const PackedStringArray &tokens) {
	const int64_t max = r.mt_int("key_drop_max", 20);
	if (tokens.size() >= 3 && key_of(tokens[2]) == String("unbound")) {
		int64_t amount = 1;
		if (tokens.size() == 4 && String(tokens[3]).is_valid_int()) amount = std::clamp<int64_t>(String(tokens[3]).to_int(), 1, max);
		else if (tokens.size() != 3) return fail(String("Usage: /give key unbound [1-") + num(max) + String("]"));
		// RetailCommands._give_unbound_command
		const int64_t held = EliteKey::unbound(r.character()) + amount;
		Res out = done(RetailCommandRules::unbound_line(amount, held));
		out.extra["unbound_keys"] = amount;
		return out;
	}
	const Array pillars = KeyDepositoryRules::pillar_zones();
	PackedStringArray zone_names;
	for (int64_t i = 0; i < pillars.size(); ++i) zone_names.append(KeyDepositoryRules::zone_name(as_int(pillars[i])).to_lower());
	const String usage = String("Usage: /give key <zone> [1-") + num(max) + String("]  (zone: ") + join(zone_names, ", ") + String(")");
	int64_t stop = tokens.size();
	int64_t count = 1;
	if (stop > 3 && String(tokens[stop - 1]).is_valid_int()) {
		count = std::clamp<int64_t>(String(tokens[stop - 1]).to_int(), 1, max);
		stop -= 1;
	}
	const Array found = key_zone_at(tokens, 2, stop);
	if (as_int(found[0]) < 0 || 2 + as_int(found[1]) != stop) return fail(usage);
	Array drops;
	for (int64_t i = 0; i < count; ++i) drops.append(key_spec(r, as_int(found[0])));
	Res out = done(String("Dropped ") + num(count) + String(" ") + KeyDepositoryRules::zone_name(as_int(found[0])) + String(" key") +
			(count == 1 ? "" : "s") + String("."));
	out.extra["spawn_drops"] = drops;
	return out;
}

Res give_super_stat(Run &r, const PackedStringArray &tokens) {
	int64_t count = 1;
	const String last = tokens[tokens.size() - 1];
	if (tokens.size() >= 3 && last.is_valid_int()) count = std::clamp<int64_t>(last.to_int(), 1, 6);
	Array drops;
	for (int64_t i = 0; i < count; ++i) drops.append(super_stat_spec(r));
	Res out = done(String("Dropped ") + num(count) + String(" Super Stat") + (count == 1 ? "" : "s") + String("."));
	out.extra["spawn_drops"] = drops;
	return out;
}

Res give(Run &r, const PackedStringArray &tokens) {
	if (tokens.size() < 2) return fail("Usage: /give [wildfire] <item> [modifiers]  or  /give key <zone> [count]");
	if (key_of(tokens[1]) == String("key")) return give_key(r, tokens);
	if (key_of(tokens[1]) == String("superstat") || key_of(tokens[1]) == String("super")) return give_super_stat(r, tokens);
	int64_t cursor = 1;
	if (r.mt_list("shell_names").has(key_of(tokens[cursor]))) cursor += 1;
	if (cursor >= tokens.size()) return fail("Choose an item. Use /items to list equipment.");
	if (cursor + 1 == tokens.size() && key_of(tokens[cursor]) == String("santa"))
		return done(r.m.set_shell_cosmetic("xmas") ? "Santa hat equipped." : "Santa hat is already equipped.");
	if (cursor + 2 == tokens.size() && key_of(tokens[cursor]) == String("implant") && key_of(tokens[cursor + 1]) == String("slot"))
		return done(r.m.unlock_implant_slot() ? "Implant slot unlocked." : "Implant slot is already unlocked.");
	const Dictionary match = ItemCatalogue::match_tokens(tokens, cursor);
	if (match.is_empty()) return fail("Unknown item. Use /items to list them.");
	const String item_id = match["id"];
	const Dictionary base = ItemCatalogue::item(item_id);
	cursor += as_int(match["consumed"]);
	const String base_name = text_of(base.get("display_name", String()));
	if (!dict(base, "forms").is_empty()) {
		const Array numbers = form_numbers(base);
		PackedStringArray forms_text;
		for (int64_t i = 0; i < numbers.size(); ++i) forms_text.append(num(as_int(numbers[i])));
		if (cursor >= tokens.size())
			return fail(base_name + String(" comes in forms ") + join(forms_text, ", ") + String(". Try /give ") + shortest_alias(base) + String(" 1."));
		const String form_token = tokens[cursor];
		if (cursor + 1 != tokens.size() || !form_token.is_valid_int() || !has_form(base, form_token.to_int()))
			return fail(base_name + String(" takes a form number and nothing else. Forms: ") + join(forms_text, ", ") + String("."));
		const Variant formed = ItemCatalogue::create_form(item_id, form_token.to_int());
		if (!is_dict(formed)) return fail(String("Could not create item '") + item_id + String("'."));
		const Dictionary f = formed;
		Res out = done(String("Spawned ") + text_of(f.get("display_name", String())) + String(" (") + modifier_summary(f) + String(")."));
		out.extra["spawn_item"] = f;
		return out;
	}
	Dictionary requested, named;
	while (cursor < tokens.size()) {
		const Dictionary parsed = parse_modifier(base, tokens, cursor);
		if (parsed.is_empty())
			return fail(String("Unknown modifier near '") + String(tokens[cursor]) + String("'. Allowed: ") + modifier_names_text(base));
		const String key = parsed["key"];
		named[key] = as_int(named.get(key, (int64_t)0)) + 1;
		if (truthy(parsed.get("bare", false)) && requested.has(key) && count_modifier(spec_of(base, key))) requested[key] = as_int(requested[key]) + 1;
		else requested[key] = parsed["value"];
		cursor += as_int(parsed["consumed"]);
	}
	const Variant made = ItemCatalogue::create_item(item_id, requested);
	if (!is_dict(made)) return fail(String("Could not create item '") + item_id + String("'."));
	const Dictionary instance = made;
	const String modifier_text = modifier_summary(instance);
	String message = String("Spawned ") + text_of(instance.get("display_name", String()));
	if (!modifier_text.is_empty()) message += String(" (") + modifier_text + String(")");
	if (truthy(instance.get("placeholder", false))) message += " [placeholder]";
	PackedStringArray messages({ message + String(".") });
	messages.append_array(repeat_notes(base, named, requested));
	const int64_t dropped = requested_count(base, requested) - as_int(ItemDataRules::modifier_count(instance));
	if (dropped > 0)
		messages.append(String("A weapon cannot carry more than ") + num(r.mt_int("max_applied_modifiers", 4)) + String(" modifiers; the last ") + num(dropped) +
				String(" requested ") + (dropped == 1 ? "was" : "were") + String(" ignored."));
	Res out = result(true, messages);
	out.extra["spawn_item"] = instance;
	return out;
}

// AdminCommands.preset_gear: the old default save's gear for `shell`
Array preset_gear(Run &r, const String &shell) {
	Array items;
	const Dictionary loadout = dict(dict(r.model_tables, "preset_loadouts"), shell.utf8().get_data());
	Array entries = dict(loadout, "equipment").values();
	entries.append_array(list(loadout, "inventory"));
	entries.append_array(list(dict(r.model_tables, "perf_extra_gear"), shell.utf8().get_data()));
	for (int64_t i = 0; i < entries.size(); ++i) {
		if (entries[i].get_type() == Variant::NIL) continue;
		const Variant choice = PlayerSaveItems::from_save(entries[i], catalogue_items());
		if (!is_dict(choice) || !Dictionary(choice).has("id")) continue;
		const Dictionary c = choice;
		const Variant item = c.has("form") ? ItemCatalogue::create_form(c["id"], as_int(c["form"])) : ItemCatalogue::create_item(c["id"], dict(c, "mods"));
		if (is_dict(item)) items.append(item);
	}
	return items;
}

Res preset_chest(Run &r) {
	const String shell = r.m.shell();
	const bool toaster = shell == String("Toaster");
	if (!(shell == String("Wildfire") || shell == String("Duskwing") || shell == String("Ironclad") || shell == String("Fabricator")) && !toaster)
		return fail("Equip a shell first (Wildfire, Duskwing, Ironclad, Fabricator or Toaster).");
	Array items = toaster ? Array() : preset_gear(r, shell);
	if (items.is_empty() && !toaster) return fail(String("The default save has no ") + shell + String(" gear."));
	const int64_t supers = r.mt_int("perf_super_stats", 6);
	for (int64_t i = 0; i < supers; ++i) items.append(super_stat_spec(r));
	items.append(implant_slot_spec(r));
	const int64_t gear_count = items.size() - supers - 1;
	const int64_t each = r.mt_int("perf_keys_each", 5);
	const Array pillars = KeyDepositoryRules::pillar_zones();
	for (int64_t z = 0; z < pillars.size(); ++z)
		for (int64_t i = 0; i < each; ++i) items.append(key_spec(r, as_int(pillars[z])));
	const String what = toaster ? String("the Toaster's Amethyst Kick (all four modifiers), Amethyst Star and Teleport and the shells' body, mobility and implant gear")
								: String("the default save's ") + shell + String(" gear (") + num(gear_count) + String(" items)");
	Res out = done(String("Spawned a chest with ") + what + String(", ") + num(supers) + String(" Super Stats, an Implant Slot and ") + num(each) +
			String(" of each key."));
	out.extra["spawn_chest"] = items;
	out.extra["preset_chest"] = "perf";
	return out;
}

bool is_spec(const Variant &v) { return is_dict(v) && !Dictionary(v).has("display_name"); }

Res spawn(Run &r, const PackedStringArray &tokens) {
	if (tokens.size() < 2 || key_of(tokens[1]) != String("chest"))
		return fail("Usage: /spawn chest [item [modifiers] | key <zone> | ec [amount] | superstat | implant slot]...  or  /spawn chest perf");
	if (tokens.size() == 3 && (key_of(tokens[2]) == String("perf") || key_of(tokens[2]) == String("preset"))) return preset_chest(r);
	Array items;
	int64_t cursor = 2;
	int64_t ec_total = 0;
	const int64_t ec_max = r.mt_int("chest_ec_max", 1000);
	const auto ends_item = [](const String &w) {
		return w == String("key") || w == String("ec") || w == String("superstat") || w == String("super") || w == String("implantslot") || w == String("implant");
	};
	while (cursor < tokens.size()) {
		const String word = key_of(tokens[cursor]);
		if (word == String("ec")) {
			int64_t amount = 1;
			if (cursor + 1 < tokens.size() && String(tokens[cursor + 1]).is_valid_int()) {
				amount = String(tokens[cursor + 1]).to_int();
				cursor += 1;
			}
			cursor += 1;
			ec_total += amount;
			if (amount < 1 || ec_total > ec_max) return fail(String("EC in a chest: 1 to ") + num(ec_max) + String(" in all."));
			items.append_array(ec_specs(r, amount));
			continue;
		}
		if (word == String("superstat") || (word == String("super") && cursor + 1 < tokens.size() && key_of(tokens[cursor + 1]) == String("stat"))) {
			items.append(super_stat_spec(r));
			cursor += word == String("superstat") ? 1 : 2;
			continue;
		}
		if (word == String("implantslot") || (word == String("implant") && cursor + 1 < tokens.size() && key_of(tokens[cursor + 1]) == String("slot"))) {
			items.append(implant_slot_spec(r));
			cursor += word == String("implantslot") ? 1 : 2;
			continue;
		}
		if (word == String("key")) {
			const Array found = key_zone_at(tokens, cursor + 1, tokens.size());
			if (as_int(found[0]) < 0) return fail("Name the key's zone after 'key' (graveyard, fungus cave, mysterious, ...).");
			items.append(key_spec(r, as_int(found[0])));
			cursor += 1 + as_int(found[1]);
			continue;
		}
		const Dictionary match = ItemCatalogue::match_tokens(tokens, cursor);
		if (match.is_empty()) return fail(String("Unknown item near '") + String(tokens[cursor]) + String("'. Use /items to list them."));
		const String item_id = match["id"];
		const Dictionary base = ItemCatalogue::item(item_id);
		cursor += as_int(match["consumed"]);
		if (!dict(base, "forms").is_empty()) {
			int64_t form = 0;
			if (cursor < tokens.size() && String(tokens[cursor]).is_valid_int() && has_form(base, String(tokens[cursor]).to_int())) {
				form = String(tokens[cursor]).to_int();
				cursor += 1;
			} else form = as_int(form_numbers(base)[0]);
			// (Items.create_form's null goes in as it is: the script appends it)
			items.append(ItemCatalogue::create_form(item_id, form));
			continue;
		}
		Dictionary mods;
		while (cursor < tokens.size()) {
			if (ends_item(key_of(tokens[cursor])) && parse_modifier(base, tokens, cursor).is_empty()) break;
			if (!ItemCatalogue::match_tokens(tokens, cursor).is_empty() && parse_modifier(base, tokens, cursor).is_empty()) break;
			const Dictionary parsed = parse_modifier(base, tokens, cursor);
			if (parsed.is_empty())
				return fail(String("Unknown modifier '") + String(tokens[cursor]) + String("' for ") + text_of(base.get("display_name", String())) +
						String(". Allowed: ") + modifier_names_text(base));
			const String key = parsed["key"];
			if (truthy(parsed.get("bare", false)) && mods.has(key) && count_modifier(spec_of(base, key))) mods[key] = as_int(mods[key]) + 1;
			else mods[key] = parsed["value"];
			cursor += as_int(parsed["consumed"]);
		}
		const Variant made = ItemCatalogue::create_item(item_id, mods);
		if (!is_dict(made)) return fail(String("Could not create item '") + item_id + String("'."));
		items.append(made);
	}
	PackedStringArray names;
	int64_t ec_pieces = 0;
	const Dictionary kinds = dict(r.model_tables, "pickup_kinds");
	for (int64_t i = 0; i < items.size(); ++i) {
		const Variant item = items[i];
		if (is_spec(item)) {
			const Dictionary spec = item;
			const int64_t kind = as_int(spec.get("kind", (int64_t)-1));
			if (kind == as_int(kinds.get("EC", (int64_t)-2))) {
				ec_pieces += 1;
				continue;
			}
			if (text_of(spec.get("key", String())) == r.mt_text("super_stat")) names.append("Super Stat");
			else if (kind == as_int(kinds.get("SLOT", (int64_t)-2))) names.append("Implant Slot");
			else names.append(KeyDepositoryRules::zone_name(as_int(spec.get("zone", (int64_t)0))) + String(" Key"));
			continue;
		}
		const Dictionary f = is_dict(item) ? Dictionary(item) : Dictionary();
		const String text = text_of(f.get("display_name", String()));
		const String mod_text = modifier_summary(f);
		names.append(text + (!mod_text.is_empty() ? String(" (") + mod_text + String(")") : String()));
	}
	if (ec_pieces > 0) names.append(num(ec_total) + String(" EC (") + num(ec_pieces) + String(" piece") + (ec_pieces == 1 ? "" : "s") + String(")"));
	Res out = done(String("Spawned a chest") + (!names.is_empty() ? String(": ") + join(names, ", ") : String(" (empty)")) + String("."));
	out.extra["spawn_chest"] = items;
	return out;
}

// --- the other commands ----------------------------------------------------------

Res set_currency(Run &r, const String &currency, const PackedStringArray &values) {
	const int64_t max = r.mt_int("max_currency", 2147483647);
	const String usage = String("Usage: /") + currency + String(" <amount> (a whole number from 0 to ") + num(max) + String(")");
	if (values.size() != 1 || !String(values[0]).is_valid_int()) return fail(usage);
	const int64_t amount = String(values[0]).to_int();
	if (amount < 0 || amount > max) return fail(usage);
	r.m.s[currency] = amount;
	return done(currency.to_upper() + String(" set to ") + num(amount) + String("."));
}

Res set_level(Run &r, const PackedStringArray &tokens) {
	if (tokens.size() != 3 || !String(tokens[2]).is_valid_int()) return fail("Usage: /set level <1-20>");
	const int64_t requested = String(tokens[2]).to_int();
	const int64_t max_level = r.mt_int("max_level", 20);
	if (requested < 1 || requested > max_level) return fail(String("Level must be from 1 to ") + num(max_level) + String("."));
	// set_level: the level, and the experience its floor
	const Array xp = r.mt_list("level_xp");
	const int64_t level = std::clamp<int64_t>(requested, 1, max_level);
	r.m.s["level"] = level;
	if (!xp.is_empty()) {
		r.m.s["experience"] = as_int(xp[std::clamp<int64_t>(level - 1, 0, xp.size() - 1)]);
		r.m.s["experience_to_next_level"] = as_int(xp[std::clamp<int64_t>(level, 0, xp.size() - 1)]) - as_int(xp[std::clamp<int64_t>(level - 1, 0, xp.size() - 1)]);
	}
	return done(String("Level set to ") + num(level) + String("."));
}

Res set_mark(Run &r, const PackedStringArray &tokens) {
	if (tokens.size() != 3 || !String(tokens[2]).is_valid_int()) return fail("Usage: /set mk [1-6]");
	const int64_t mark = String(tokens[2]).to_int();
	if (mark < 1 || mark > 6) return fail("MK runs from 1 to 6.");
	static const char *roman[] = { "I", "II", "III", "IV", "V", "VI" };
	if (r.m.current_mark() == mark) return done(String("You are already MK ") + roman[mark - 1] + String("."));
	r.m.set_mark_target(mark);
	return done(String("MK set to ") + roman[mark - 1] + String("."));
}

Res egy_setting(Run &r, const PackedStringArray &tokens, const String &kind, const String &text) {
	const String turrets = r.mt_text("turrets_usage"), seeking = r.mt_text("seeking_usage"), shotgun = r.mt_text("shotgun_usage");
	if (kind == String("turrets")) {
		if (tokens.size() != 5 && tokens.size() != 6) return result(false, PackedStringArray({ turrets, String("Example: /set turrets 4 7 7 4") }));
		for (int64_t i = 2; i < tokens.size(); ++i)
			if (!String(tokens[i]).is_valid_int()) return result(false, PackedStringArray({ turrets, String("Example: /set turrets 4 7 7 4") }));
	} else if (tokens.size() != 3 || !String(tokens[2]).is_valid_int()) {
		if (kind == String("seeking")) return result(false, PackedStringArray({ seeking, String("Example: /set seeking 4") }));
		return result(false, PackedStringArray({ shotgun, String("Example: /set shotgun 2") }));
	}
	const Dictionary room = r.room();
	const bool egy_map = !room.is_empty() && RoomTravel::is_egy_map(text_of(room.get("map", String())));
	if (room.is_empty() || !egy_map || !r.ctx.has("egy")) {
		if (kind == String("turrets")) return fail("Turrets can only be set in the Graveyard (normal or Elite).");
		if (kind == String("seeking")) return fail("Seeking turrets can only be set in the Graveyard (normal or Elite).");
		return fail("Shotgun turrets can only be set in the Graveyard (normal or Elite).");
	}
	Res out = result(true, PackedStringArray());
	out.extra["egy_command"] = text;
	return out;
}

Res set_command(Run &r, const PackedStringArray &tokens, const String &text) {
	const String field = tokens.size() > 1 ? key_of(tokens[1]) : String();
	if (field == String("ec") || field == String("uc")) return set_currency(r, field, slice(tokens, 2));
	if (field == String("level")) return set_level(r, tokens);
	if (field == String("mk") || field == String("mark")) return set_mark(r, tokens);
	if (field == String("turrets") || field == String("turret")) return egy_setting(r, tokens, "turrets", text);
	if (field == String("seeking") || field == String("seekers")) return egy_setting(r, tokens, "seeking", text);
	if (field == String("shotgun") || field == String("shotguns") || field == String("scatter") || field == String("scattershot"))
		return egy_setting(r, tokens, "shotgun", text);
	if (tokens.size() < 3 || field != String("name")) {
		return result(false, PackedStringArray({ String("Usage: /set name [NAME]"), String("Usage: /set mk [1-6]"), String("Usage: /set level <1-20>"),
									 String("Usage: /set ec <amount>"), String("Usage: /set uc <amount>"), r.mt_text("turrets_usage"),
									 r.mt_text("seeking_usage"), r.mt_text("shotgun_usage") }));
	}
	const String requested = join(slice(tokens, 2), " ").strip_edges();
	if (requested.is_empty()) return fail("Choose a non-empty player name.");
	// set_player_name
	const String clean = requested.strip_edges();
	if (clean != text_of(r.m.s.get("player_name", String()))) {
		r.m.s["player_name"] = clean;
		return done(String("Name set to ") + clean + String("."));
	}
	return done(String("Your name is already ") + clean + String("."));
}

Res keys_command(Run &r, const PackedStringArray &tokens) {
	const Dictionary dep_tables = KeyDepositoryRules::tables();
	const int64_t max_held = as_int(dep_tables.get("max_held", (int64_t)20));
	const String usage = String("Usage: /keys [<zone>|all <0-") + num(max_held) + String(">]  (zone: graveyard, mysterious, fungus cave, ...)");
	const Dictionary dep = dict(r.ctx, "depository");
	const bool shared = truthy(dep.get("shared", false)), always_open = truthy(dep.get("always_open", false));
	const Variant until = dep.get("until", 0.0);
	const double now_s = double(dep.get("now_s", 0.0));
	const Variant counts = dep.get("counts", Dictionary());
	if (tokens.size() == 1) {
		const Array pillars = dep_tables.get("pillars", Array());
		const bool open = KeyDepositoryRules::sc_open(shared, always_open, until, now_s);
		String head = String("Star Cathedral depository (") + num(as_int(KeyDepositoryRules::filled_count(shared, counts))) + String(" / ") + num(pillars.size()) +
				String(" pillars full");
		if (open) head += String(", Cathedral open ") + num(KeyDepositoryRules::sc_seconds_left(shared, always_open, until, now_s)) + String(" s more");
		PackedStringArray lines({ head + String("):") });
		const Dictionary held = r.m.keys();
		const int64_t total = as_int(dep_tables.get("total_uses", (int64_t)250));
		for (int64_t i = 0; i < pillars.size(); ++i) {
			const Array entry = pillars[i];
			const int64_t zone = as_int(entry[1]);
			lines.append(String("  ") + KeyDepositoryRules::zone_name(zone) + String(": ") + num(as_int(KeyDepositoryRules::numused(as_int(entry[0]), shared, counts))) +
					String(" / ") + num(total) + String(", ") + num(as_int(held.get(zone, (int64_t)0))) + String(" held"));
		}
		const int64_t elite = EliteKey::zone();
		if (elite >= 0)
			lines.append(String("  Elite key (the client's Star Cathedral key): ") + num(as_int(held.get(elite, (int64_t)0))) +
					String(" held -- the Star Cathedral portal takes you to the Elite Star Cathedral and uses it up"));
		const int64_t unbound = EliteKey::unbound(r.character());
		if (unbound >= 0) lines.append(String("  Unbound keys: ") + num(unbound));
		return result(true, lines);
	}
	if (tokens.size() < 3 || !String(tokens[tokens.size() - 1]).is_valid_int()) return fail(usage);
	const int64_t count = std::clamp<int64_t>(String(tokens[tokens.size() - 1]).to_int(), 0, max_held);
	const String zone_text = join(slice(tokens, 1, tokens.size() - 1), " ");
	Array zones;
	if (zone_text.to_lower() == String("all")) zones = KeyDepositoryRules::pillar_zones();
	else zones.append(KeyDepositoryRules::zone_from_text(zone_text));
	if (as_int(zones[0]) < 0) return result(false, PackedStringArray({ String("No key type '") + zone_text + String("'."), usage }));
	Dictionary held = r.m.keys();
	for (int64_t i = 0; i < zones.size(); ++i) held[as_int(zones[i])] = count;
	const String named = zones.size() > 1 ? String("every pillar's") : KeyDepositoryRules::zone_name(as_int(zones[0]));
	return done(String("You hold ") + num(count) + String(" ") + named + String(" keys."));
}

Res toggle(const PackedStringArray &tokens, bool current, const char *usage, bool &want) {
	want = !current;
	if (tokens.size() > 2) return fail(usage);
	if (tokens.size() == 2) {
		const String arg = String(tokens[1]).to_lower();
		if (arg == String("on") || arg == String("1") || arg == String("true") || arg == String("yes")) want = true;
		else if (arg == String("off") || arg == String("0") || arg == String("false") || arg == String("no")) want = false;
		else return fail(usage);
	}
	Res ok;
	ok.ok = true;
	return ok;
}

Res rapid(Run &r, const PackedStringArray &tokens) {
	const Dictionary room = r.room();
	if (room.is_empty()) return fail("No game is running.");
	bool want = false;
	const Res parsed = toggle(tokens, truthy(room.get("rapid", false)), "Usage: /rapid [on|off]", want);
	if (!parsed.ok) return parsed;
	Res out;
	out.extra["room_setting"] = Array::make(text_of(room.get("key", String())), String("rapid"), want);
	if (!want) {
		out.messages.append("Rapid mode off: dying sends you back to Eschaton.");
		return out;
	}
	const String map = text_of(room.get("map", String()));
	const Dictionary tables = r.room_tables();
	if (!RoomTravel::is_rapid_map(map, tables)) {
		out.messages.append(String("Rapid mode on, but ") + (map == String("home") ? "Home" : "Eschaton") +
				String(" has no fight to restart: a death here already keeps you here."));
		out.messages.append("It stays with this room; turn it on in a mission's room to restart that room.");
	} else if (!RoomTravel::is_boss_map(map, tables))
		out.messages.append("Rapid mode on: when you die, or take this room's way out to Eschaton, this room starts again from where you came in.");
	else if (!RoomTravel::is_egy_map(map))
		out.messages.append("Rapid mode on: when you die, or take the way out after a win, the fight starts again from the beginning.");
	else {
		out.messages.append("Rapid mode on: when you die you start again at the left side, the opening mechs dead and the ship all the way in.");
		out.messages.append("Turrets are random each round unless you set them; a change applies from the next round.");
	}
	return out;
}

Res nohit(Run &r, const PackedStringArray &tokens) {
	const Dictionary room = r.room();
	if (room.is_empty() || !RoomTravel::is_boss_map(text_of(room.get("map", String())), r.room_tables()))
		return fail("No-hit mode is for boss rooms: the Graveyard, Hive, the Cathedral and the other bosses.");
	bool want = false;
	const Res parsed = toggle(tokens, truthy(room.get("no_hit", false)), "Usage: /nohit [on|off]", want);
	if (!parsed.ok) return parsed;
	Res out;
	out.extra["room_setting"] = Array::make(text_of(room.get("key", String())), String("no_hit"), want);
	if (!want) {
		out.messages.append("No-hit mode off: hits do their usual damage.");
		return out;
	}
	out.messages.append("No-hit mode on: one hit kills you.");
	if (truthy(room.get("rapid", false))) out.messages.append("With /rapid on, the fight starts again.");
	else out.messages.append("Turn /rapid on to start the fight again instead of going back to Eschaton.");
	return out;
}

Res quick_model(Run &r, const PackedStringArray &tokens) {
	bool want = false;
	const Res parsed = toggle(tokens, truthy(r.m.s.get("quick_mode", false)), "Usage: /quick [on|off]", want);
	if (!parsed.ok) return parsed;
	r.m.s["quick_mode"] = want;
	return done(want ? "Quick mode on: mission portals go straight to the boss." : "Quick mode off: mission portals start at the first room.");
}

Res godmode(Run &r, const PackedStringArray &tokens) {
	bool enabled = !truthy(r.m.s.get("godmode", false));
	if (tokens.size() > 1) {
		const String word = key_of(tokens[1]);
		if (word == String("on") || word == String("1") || word == String("true") || word == String("enable") || word == String("enabled") || word == String("yes"))
			enabled = true;
		else if (word == String("off") || word == String("0") || word == String("false") || word == String("disable") || word == String("disabled") ||
				word == String("no"))
			enabled = false;
		else return fail("Usage: /godmode [on|off]");
	}
	r.m.s["godmode"] = enabled;
	return done(enabled ? "God mode ON -- immune to damage, knockback and hitstun." : "God mode OFF -- damage and knockback restored.");
}

compact::Table save_table(Run &r) {
	const Dictionary st = dict(r.model_tables, "save_table");
	PackedStringArray strings;
	const Array raw = list(st, "strings");
	for (int64_t i = 0; i < raw.size(); ++i) strings.append(text_of(raw[i]));
	Array shapes;
	const Array raw_shapes = list(st, "shapes");
	for (int64_t i = 0; i < raw_shapes.size(); ++i) {
		PackedStringArray shape;
		const Array fields = is_list(raw_shapes[i]) ? Array(raw_shapes[i]) : Array();
		for (int64_t k = 0; k < fields.size(); ++k) shape.append(text_of(fields[k]));
		shapes.append(shape);
	}
	return compact::Table::make(strings, shapes, as_int(st.get("format", (int64_t)1)));
}

// SaveCode.encode
String encode_code(Run &r, const Dictionary &data) {
	const Dictionary st = dict(r.model_tables, "save_table");
	const String code = compact::encode(data, text_of(st.get("prefix", String("BS2-"))), save_table(r));
	if (!code.is_empty()) return code;
	const PackedByteArray raw = JSON::stringify(data).to_utf8_buffer();
	return String("BS1-") + Marshalls::get_singleton()->raw_to_base64(raw.compress(3)); // FileAccess.COMPRESSION_GZIP
}

// SaveCode.decode: the save, or a String saying why there is none
Variant decode_code(Run &r, const String &code) {
	const Dictionary st = dict(r.model_tables, "save_table");
	const String prefix = text_of(st.get("prefix", String("BS2-")));
	const String text = code.strip_edges();
	if (!text.begins_with(prefix) && !text.begins_with("BS1-")) return String("That is not a save code (it should start with ") + prefix + String(").");
	if (text.length() > 16384) return String("That save code is too long.");
	const String damaged = "That save code is damaged; copy all of it.";
	if (text.begins_with(prefix)) {
		const Dictionary got = compact::decode(text, prefix, save_table(r));
		return got.has("value") && is_dict(got["value"]) ? got["value"] : Variant(damaged);
	}
	const PackedByteArray packed = Marshalls::get_singleton()->base64_to_raw(text.substr(4));
	if (packed.is_empty()) return damaged;
	const PackedByteArray raw = packed.decompress_dynamic(1024 * 1024, 3);
	if (raw.is_empty()) return damaged;
	const Variant parsed = JSON::parse_string(raw.get_string_from_utf8());
	return is_dict(parsed) ? parsed : Variant(damaged);
}

// RetailCharacter.split_character_rolls
Dictionary split_character_rolls(const Dictionary &character, const Dictionary &steps) {
	Dictionary out = character.duplicate(true);
	const auto split = [&](const Variant &items) -> Variant {
		if (!is_list(items)) return items;
		Array a = Array(items).duplicate();
		for (int64_t i = 0; i < a.size(); ++i)
			if (is_dict(a[i])) a[i] = RetailCharacterWrite::split_rolls(a[i], steps);
		return a;
	};
	if (is_dict(out.get("charprops", Variant())) && Dictionary(out["charprops"]).has("items")) {
		Dictionary props = out["charprops"];
		props["items"] = split(props["items"]);
	}
	if (is_list(out.get("slottedcharprops", Variant()))) {
		const Array stored = out["slottedcharprops"];
		for (int64_t i = 0; i < stored.size(); ++i)
			if (is_dict(stored[i]) && Dictionary(stored[i]).has("items")) {
				Dictionary one = stored[i];
				one["items"] = split(one["items"]);
			}
	}
	if (is_dict(out.get("accountprops", Variant()))) {
		const Variant progress = Dictionary(out["accountprops"]).get("progress", Variant());
		if (is_dict(progress) && Dictionary(progress).has("stash")) {
			Dictionary p = progress;
			p["stash"] = split(p["stash"]);
		}
	}
	if (is_dict(out.get("_simulator", Variant()))) {
		const Variant fallen = Dictionary(out["_simulator"]).get("fallen_charprops", Variant());
		if (is_dict(fallen) && Dictionary(fallen).has("items")) {
			Dictionary f = fallen;
			f["items"] = split(f["items"]);
		}
	}
	return out;
}

// PlayerStats.reset_to_new_player on the model (RetailCharacter: the starting
// profile, as a new player of a model without stock_only)
bool reset_model(Run &r) {
	Dictionary fresh = RetailModel::fresh();
	Dictionary &s = r.m.s;
	const Dictionary document = s.get("document", Dictionary());
	const Variant quick = s.get("quick_mode", false);
	const Variant godmode = s.get("godmode", false);
	s = fresh;
	s["document"] = document;
	s["quick_mode"] = quick;
	s["godmode"] = godmode;
	s["_starting_profile_revision"] = "";
	s["_fabricator_joined"] = true;
	s["owned_skins"] = PackedStringArray();
	s["mission_completions"] = Dictionary();
	s["experience_to_next_level"] = (int64_t)50;
	Array storage;
	const Array defaults = r.mt_list("default_shell_storage");
	for (int64_t i = 0; i < defaults.size(); ++i) storage.append(defaults[i]);
	while (storage.size() < as_int(r.m.t.get("bays", (int64_t)5))) storage.append(String());
	s["shell_storage"] = storage;
	Dictionary keys;
	const Array pillars = KeyDepositoryRules::pillar_zones();
	for (int64_t i = 0; i < pillars.size(); ++i) keys[as_int(pillars[i])] = r.mt_int("new_player_keys", 5);
	s["keys"] = keys;
	r.m.recompute();
	// grant_starting_profile: the profile's keys over this save, then applied
	const Dictionary profile = dict(r.model_tables, "starting_profile");
	if (profile.is_empty()) return true;
	const Variant saved = RetailModel::save_data(s);
	if (!is_dict(saved)) return false;
	Dictionary data = saved;
	const Array profile_keys = r.mt_list("starting_profile_keys");
	for (int64_t i = 0; i < profile_keys.size(); ++i)
		if (profile.has(profile_keys[i])) data[profile_keys[i]] = Variant(profile[profile_keys[i]]).duplicate(true);
	data["ironclad_joined"] = true;
	data["fabricator_joined"] = true;
	data["starting_profile_revision"] = r.mt_text("starting_profile_revision");
	const Variant applied = RetailModel::apply_save(s, data);
	if (!is_list(applied) || Array(applied).size() < 2) return false;
	s = Dictionary(Array(applied)[1]);
	return true;
}

// AdminCommands.execute (RetailCommands' overrides in place)
Res execute(Run &r, const String &raw) {
	const String source = raw.strip_edges();
	if (!source.begins_with("/")) return fail("Admin commands must begin with /.");
	const PackedStringArray tokens = SocialPlay::tokenize(source.substr(1));
	const String command = tokens.is_empty() ? String() : String(tokens[0]).to_lower();
	const Dictionary items = dict(r.model_tables, "items");
	if (tokens.is_empty() || command == String("help") || command == String("?")) {
		PackedStringArray lines;
		const Array help = r.mt_list("help_lines");
		for (int64_t i = 0; i < help.size(); ++i) lines.append(text_of(help[i]));
		return result(true, lines);
	}
	if (command == String("clear")) {
		Res out;
		out.extra["clear_chat"] = true;
		return out;
	}
	if (command == String("items")) {
		const String requested = tokens.size() > 1 ? key_of(tokens[1]) : String();
		if (!requested.is_empty() && !list(items, "slot_keys").has(requested)) return fail(String("Unknown slot '") + requested + String("'."));
		PackedStringArray lines;
		const Array shells = list(items, "listed_shells");
		for (int64_t i = 0; i < shells.size(); ++i) {
			const Array part = dict(items, "shell_lines").get(String(shells[i]) + String("|") + requested, Array());
			for (int64_t k = 0; k < part.size(); ++k) lines.append(text_of(part[k]));
		}
		return result(true, lines);
	}
	if (command == String("wildfire") || command == String("duskwing") || command == String("ironclad") || command == String("fabricator")) {
		const String what = tokens.size() > 1 ? key_of(tokens[1]) : String();
		if (what != String("items") && what != String("item"))
			return fail(String("Usage: /") + command + String(" items [main|second|special|mobility|body|implant]"));
		const String requested = tokens.size() > 2 ? key_of(tokens[2]) : String();
		if (!requested.is_empty() && !list(items, "slot_keys").has(requested)) return fail(String("Unknown slot '") + requested + String("'."));
		PackedStringArray lines;
		const Array part = dict(items, "shell_lines").get(command.capitalize() + String("|") + requested, Array());
		for (int64_t k = 0; k < part.size(); ++k) lines.append(text_of(part[k]));
		return result(true, lines);
	}
	if (command == String("item")) {
		if (tokens.size() < 2) return fail("Usage: /item <Wildfire item>");
		const Dictionary match = ItemCatalogue::match_tokens(tokens, 1);
		if (match.is_empty()) return fail("Unknown item. Use /items to list them.");
		PackedStringArray lines;
		const Array part = dict(items, "item_lines").get(match["id"], Array());
		for (int64_t k = 0; k < part.size(); ++k) lines.append(text_of(part[k]));
		return result(true, lines);
	}
	if (command == String("give")) return give(r, tokens);
	if (command == String("spawn")) return spawn(r, tokens);
	if (command == String("set")) return set_command(r, tokens, source);
	if (command == String("ec") || command == String("uc")) return set_currency(r, command, slice(tokens, 1));
	if (command == String("keys") || command == String("key")) return keys_command(r, tokens);
	if (command == String("opensc") || command == String("fillkeys") || command == String("closesc")) {
		const Dictionary c = AdminPlay::cathedral(dict(r.ctx, "depository"), command == String("closesc") ? String("closesc") : String("opensc"));
		Res out = result(truthy(c["ok"]), PackedStringArray({ text_of(c["line"]) }));
		if (!text_of(c.get("event", String())).is_empty()) out.extra["eschaton_event"] = c["event"];
		if (command == String("closesc") && truthy(c["ok"])) out.extra["closesc"] = c["until"];
		if (!text_of(c.get("event", String())).is_empty()) out.extra["open_until"] = c["until"];
		return out;
	}
	if (command == String("hurt")) {
		const int64_t amount = RetailCommandRules::hurt(tokens);
		if (amount < 0) return fail("/hurt takes a whole number of damage.");
		Res out;
		out.extra["client_action"] = Array::make(String("hurt"), num(amount));
		return out;
	}
	if (command == String("heal")) {
		const Dictionary live = dict(r.ctx, "live");
		if (live.is_empty()) return fail("Nothing to heal right now.");
		const Variant answer = RetailCommandRules::heal(live, tokens);
		if (!is_list(answer) || Array(answer).size() < 4) {
			Res none;
			none.empty = true;
			return none;
		}
		const Array a = answer;
		if (!truthy(a[0])) return fail(text_of(a[1]));
		r.m.s["health"] = as_int(a[3]);
		Res out = done(text_of(a[1]));
		out.extra["client_action"] = Array::make(String("heal"), num(as_int(a[2])));
		return out;
	}
	if (command == String("godmode") || command == String("god")) return godmode(r, tokens);
	if (command == String("numbers") || command == String("number")) return fail("Health numbers come from SBPE in the original client; load SBPE to show them.");
	if (command == String("rapid")) return rapid(r, tokens);
	if (command == String("quick")) return quick_model(r, tokens);
	if (command == String("nohit")) return nohit(r, tokens);
	if (command == String("reset")) {
		if (!reset_model(r)) {
			Res none;
			none.empty = true;
			return none;
		}
		return result(true, PackedStringArray({ String("Reset to a new player. Gear, inventory, stash and MK cleared; starting gear restored."),
									 String("(/savecode first keeps a copy of a character you may want back.)") }));
	}
	if (command == String("savecode")) {
		const Variant saved = RetailModel::save_data(r.m.s);
		if (!is_dict(saved)) {
			Res none;
			none.empty = true;
			return none;
		}
		Dictionary data = saved;
		data["retail_native"] = Dictionary(r.m.s.get("document", Dictionary())).duplicate(true);
		Res out;
		out.messages.append("Keep the code somewhere safe. Restore it with /loadcode <code>.");
		out.extra["client_action"] = Array::make(String("clipboard"), encode_code(r, data));
		return out;
	}
	if (command == String("loadcode")) {
		if (tokens.size() != 2) return fail("Usage: /loadcode <code>");
		if (r.in_mission()) return fail("Load a save code outside a mission (Eschaton or your Home).");
		const Variant decoded = decode_code(r, tokens[1]);
		if (is_text(decoded)) return fail(String(decoded));
		const Variant applied = RetailModel::apply_save(r.m.s, decoded);
		if (!is_list(applied) || Array(applied).size() < 2 || !truthy(Array(applied)[0]))
			return fail("That save code is damaged or from a different version.");
		r.m.s = Dictionary(Array(applied)[1]);
		Res out = done("Character loaded from the save code.");
		const Variant native = Dictionary(decoded).get("retail_native", Variant());
		if (is_dict(native)) out.extra["loaded_native"] = split_character_rolls(native, r.steps());
		return out;
	}
	if (command == String("host") || command == String("hostweb") || command == String("copyjoin") || command == String("join") || command == String("connect"))
		return fail("Multiplayer is coming soon: StarBreak-style servers are being built.");
	if (command == String("leave") || command == String("disconnect")) {
		Res out;
		out.extra["client_action"] = Array::make(String("leave"), String());
		return out;
	}
	if (command == String("bot")) return fail("Trained /bot teammates still need their native-server port; the Godot companion cannot join this protocol yet.");
	if (command == String("sbpe")) return fail("The Mac SBPE mirror is available in editor runs only.");
	if (command == String("version") || command == String("build")) {
		PackedStringArray lines;
		const Array v = list(r.ctx, "version_lines");
		for (int64_t i = 0; i < v.size(); ++i) lines.append(text_of(v[i]));
		return result(true, lines);
	}
	if (command == String("netinfo")) {
		const Dictionary n = dict(r.ctx, "netinfo");
		const Variant lines = RetailCommandRules::netinfo_lines(as_int(n.get("clients", (int64_t)0)), n.get("wire_deltas", (int64_t)0), n.get("map", String("loading")),
				n.get("last_disconnect", String()));
		PackedStringArray out;
		if (is_list(lines)) {
			const Array a = lines;
			for (int64_t i = 0; i < a.size(); ++i) out.append(text_of(a[i]));
		}
		return result(true, out);
	}
	if (command == String("maps")) {
		PackedStringArray lines({ String("Additional maps available in this copy:") });
		const Array ready = r.mt_list("ready_maps");
		for (int64_t i = 0; i < ready.size(); ++i) lines.append(text_of(ready[i]));
		return result(true, lines);
	}
	return fail(unknown(command));
}

bool ctx_ok(const Dictionary &ctx) { return ctx.has("id") && is_num(ctx["id"]); }

// RetailCommands.run
void run_commands(Run &r, const String &text) {
	const Dictionary character = r.character();
	if (character.is_empty()) {
		r.chat("The character is still loading.", true);
		return;
	}
	const PackedStringArray words = SocialPlay::tokenize(text.trim_prefix("/"));
	const String first = words.is_empty() ? String() : String(words[0]).to_lower();
	const Dictionary props = dict(character, "charprops");
	const int64_t active_type = as_int(props.get("type", (int64_t)0));
	// _extra_shell_mark: /set mk on a Toaster or the Ancient
	if (words.size() >= 2 && first == String("set") && key_of(words[1]) == String("mk") && ExtraShells::is_extra(active_type)) {
		if (words.size() != 3 || !String(words[2]).is_valid_int()) {
			r.chat("Usage: /set mk [1-6]", true);
			return;
		}
		const int64_t mark = String(words[2]).to_int();
		const Dictionary marked = ExtraShells::set_mark(props, mark);
		const Variant answer = RetailCommandRules::mark_answer(marked, mark);
		// (a script error: no answer, and the line goes on as any other)
		if (is_list(answer) && Array(answer).size() >= 2) {
			const Array a = answer;
			if (as_int(a[0]) < 2) {
				r.chat(text_of(a[1]), as_int(a[0]) != 1);
				return;
			}
			Dictionary next = character.duplicate(true);
			next["charprops"] = marked["charprops"];
			r.act(Array::make(String("save_character"), r.id, next, true));
			r.chat(text_of(a[1]), false);
			return;
		}
	}
	// _extra_shell_give: /give <Toaster gear>
	if (words.size() >= 2 && first == String("give")) {
		const Dictionary given = ExtraShells::give_gear(join(slice(words, 1), " "));
		const int64_t type = as_int(given.get("type", (int64_t)0));
		if (type > 0) {
			if (!text_of(given.get("error", String())).is_empty()) {
				r.chat(text_of(given["error"]), true);
				return;
			}
			createloot(r, given["item"]);
			note_loot(r, type);
			const Array named = given.get("named", Array());
			PackedStringArray parts;
			for (int64_t i = 0; i < named.size(); ++i) parts.append(text_of(named[i]));
			r.chat(String("Spawned ") + text_of(given.get("name", String())) + (named.is_empty() ? String() : String(" (") + join(parts, ", ") + String(")")) +
							String("."),
					false);
			return;
		}
	}
	// _extra_shell_items: /toaster items [slot] (the server's catalogue)
	if (!words.is_empty() && first == String("toaster")) {
		const String what = words.size() > 1 ? key_of(words[1]) : String();
		if (what != String("items") && what != String("item")) {
			r.chat("Usage: /toaster items [main|second|special|mobility|body|implant|hats]", true);
			return;
		}
		r.act(Array::make(String("model_command"), r.id, text));
		return;
	}
	// model.read_native(character, live): the client's own model, kept
	Dictionary models = dict(r.books, "models");
	if (!is_dict(r.books.get("models", Variant()))) r.books["models"] = models;
	const Dictionary prior = is_dict(models.get(r.id, Variant())) ? Dictionary(models[r.id]) : RetailModel::fresh();
	const Variant read = RetailModel::read(character, dict(r.ctx, "live"), prior, r.names());
	if (!is_dict(read)) return;
	r.m.s = read;
	r.m.t = NewPlayerTables::model_tables();
	const auto keep = [&]() { Dictionary(r.books["models"])[r.id] = r.m.s; };
	keep();
	const Variant before_v = RetailModel::save_data(r.m.s);
	if (!is_dict(before_v)) return;
	Dictionary before = before_v;
	before["_health"] = r.m.s.get("health", Variant());
	before["_godmode"] = r.m.s.get("godmode", Variant());
	// /revive: _revive_command and game.revive (DeathPlay)
	if (first == String("revive")) {
		Dictionary dctx;
		dctx["id"] = r.id;
		dctx["portal_keys"] = truthy(r.ctx.get("portal_keys", false));
		dctx["text"] = text;
		Dictionary death = dict(r.ctx, "death");
		const Variant done_v = DeathPlay::revive_command(death, dict(r.tables, "boss_tables"), dctx);
		if (is_dict(done_v)) {
			const Array acts = Dictionary(done_v).get("actions", Array());
			for (int64_t i = 0; i < acts.size(); ++i) r.act(acts[i]);
		}
		return;
	}
	// /spawn chest with Toaster gear in it (ExtraShells.chest_spawn_split)
	const Dictionary toaster_chest = ExtraShells::chest_spawn_split(text);
	if (!text_of(toaster_chest.get("error", String())).is_empty()) {
		r.chat(text_of(toaster_chest["error"]), true);
		return;
	}
	const Array chest_gear = toaster_chest.get("gear", Array());
	Res res = execute(r, !chest_gear.is_empty() ? text_of(toaster_chest.get("rest", String())) : text);
	keep();
	if (res.empty) return;
	const auto say = [&](const Res &x) {
		for (int64_t i = 0; i < x.messages.size(); ++i) r.chat(x.messages[i], !x.ok);
	};
	if (!res.ok) {
		say(res);
		return;
	}
	if (!chest_gear.is_empty() && res.extra.has("spawn_chest")) {
		Array chest = res.extra["spawn_chest"];
		for (int64_t i = 0; i < chest_gear.size(); ++i) {
			Dictionary native;
			native["native"] = chest_gear[i];
			chest.append(native);
		}
		const Variant line = RetailCommandRules::chest_line(res.messages.is_empty() ? String() : String(res.messages[0]), toaster_chest.get("names", Array()));
		res.messages = PackedStringArray({ text_of(line) });
	}
	// items the real game never had: the admins' alone
	if (!truthy(r.ctx.get("admin", false))) {
		Array spawned;
		spawned.append(res.extra.get("spawn_item", Variant()));
		spawned.append_array(res.extra.get("spawn_chest", Array()));
		for (int64_t i = 0; i < spawned.size(); ++i) {
			if (!is_dict(spawned[i]) || is_spec(spawned[i])) continue;
			const String invented = not_in_real_game(spawned[i]);
			if (!invented.is_empty()) {
				r.chat(String("Only admins can spawn ") + invented + String(": it is not in the real game."), true);
				return;
			}
		}
	}
	// /set name: a name another player has is refused before it is applied
	if (words.size() >= 3 && first == String("set") && key_of(words[1]) == String("name")) {
		const String wanted = text_of(r.m.s.get("player_name", String()));
		const Dictionary taken = dict(r.ctx, "name_taken");
		if (!taken.has(wanted)) {
			r.restart = true;
			r.actions = Array::make(Array::make(String("need_name"), wanted));
			return;
		}
		const String why = text_of(taken[wanted]);
		if (!why.is_empty()) {
			r.chat(String("The name ") + wanted + String(" is taken: ") + why + String("."), true);
			return;
		}
	}
	// the spawned item at the caller's feet
	if (res.extra.has("spawn_item")) {
		const Dictionary item = res.extra["spawn_item"];
		const Variant native_v = RetailCharacterWrite::plain_item(item, -1, r.names(), r.steps(), r.m.t);
		const Dictionary native = is_dict(native_v) ? Dictionary(native_v) : Dictionary();
		if (native.is_empty()) {
			r.chat(String("No native item description is available for ") + text_of(item.get("display_name", String())) + String("."), true);
			return;
		}
		createloot(r, native);
		note_loot(r, as_int(native.get("type", (int64_t)0)));
	}
	if (res.extra.has("spawn_drops")) {
		const Array drops = res.extra["spawn_drops"];
		int64_t supers = 0;
		const int64_t mark = std::max<int64_t>(1, active_type == 0 ? 1 : (ExtraShells::is_extra(active_type) ? ExtraShells::mark(props) : r.m.current_mark()));
		for (int64_t i = 0; i < drops.size(); ++i) {
			const Dictionary spec = drops[i];
			const Variant clip = ChestItems::pickup_clip(spec);
			int64_t type = ChestItems::clip_type(text_of(clip), r.names(), dict(r.ctx, "clip_types"));
			if (as_int(spec.get("kind", (int64_t)-1)) == as_int(dict(r.model_tables, "pickup_kinds").get("BOOST", (int64_t)-2)) &&
					text_of(spec.get("key", String())) == r.mt_text("super_stat")) {
				type = as_int(dict(r.ctx, "super_types").get(std::clamp<int64_t>(mark + supers, 1, 5), (int64_t)0));
				supers += 1;
			}
			if (type <= 0) {
				r.chat("The original client has no item for that drop.", true);
				return;
			}
			Dictionary itemprops;
			itemprops["type"] = type;
			createloot(r, itemprops);
			note_loot(r, type);
		}
	}
	if (res.extra.has("spawn_chest")) {
		Array contents;
		const Array chest = res.extra["spawn_chest"];
		for (int64_t i = 0; i < chest.size(); ++i) {
			if (is_spec(chest[i]) && !Dictionary(chest[i]).has("native")) contents.append(chest[i]);
			else if (is_dict(chest[i]) && Dictionary(chest[i]).has("native")) contents.append(chest[i]);
			else {
				Dictionary gear;
				gear["gear"] = chest[i];
				contents.append(gear);
			}
		}
		r.act(Array::make(String("spawn_chest"), r.id, contents, text_of(res.extra.get("preset_chest", String())), String("No floor near enough for a chest here.")));
	}
	if (truthy(res.extra.get("clear_chat", false))) r.act(Array::make(String("control"), r.id, String("clear"), String()));
	if (res.extra.has("eschaton_event")) {
		const String event = res.extra["eschaton_event"];
		const Dictionary dep = dict(r.ctx, "depository");
		const double left = std::max(0.0, double(res.extra.get("open_until", 0.0)) - double(dep.get("now_s", 0.0)));
		r.log(String("RETAIL_OPENSC by ") + num(r.id) + String(" ") + event + String(" open ") + num(int64_t(std::ceil(left))) + String(" s"));
		r.act(Array::make(String("opensc"), r.id, event));
	}
	if (res.extra.has("closesc")) r.act(Array::make(String("closesc"), r.id, res.extra["closesc"]));
	if (res.extra.has("room_setting")) {
		const Array set = res.extra["room_setting"];
		r.act(Array::make(String("room_setting"), set[0], set[1], set[2]));
	}
	if (res.extra.has("egy_command")) r.act(Array::make(String("egy_command"), r.id, text_of(r.room().get("key", String())), res.extra["egy_command"]));
	if (res.extra.has("client_action")) {
		const Array a = res.extra["client_action"];
		r.act(Array::make(String("control"), r.id, a[0], a[1]));
	}
	const String command = words.is_empty() ? String("help") : first;
	const bool replace = command == String("reset") || command == String("loadcode");
	const Variant next_v = RetailModel::write_native(r.m.s, before, replace, r.names());
	if (!is_dict(next_v)) return;
	Dictionary next = next_v;
	if (command == String("godmode") || command == String("god")) {
		if (!is_dict(next.get("_simulator", Variant()))) next["_simulator"] = Dictionary();
		Dictionary simulator = next["_simulator"];
		simulator["godmode_explicit"] = true;
	}
	if (res.extra.has("loaded_native")) next = res.extra["loaded_native"];
	if (ExtraShells::is_extra(active_type) && !replace && RetailCommandRules::shell_changed(props, dict(next, "charprops"))) {
		r.chat(String("/") + command + String(" does not work on the ") + ExtraShells::name(active_type) + String(" yet."), true);
		return;
	}
	Dictionary now = character;
	if (next != character) {
		Dictionary old_wire = character.duplicate(true);
		old_wire.erase("_simulator");
		Dictionary new_wire = next.duplicate(true);
		new_wire.erase("_simulator");
		r.act(Array::make(String("save_character"), r.id, next, old_wire != new_wire && command != String("heal")));
		now = next;
	}
	if (res.extra.has("unbound_keys")) {
		const int64_t n = as_int(res.extra["unbound_keys"]);
		r.act(Array::make(String("save_character"), r.id, EliteKey::add_unbound(now, n), false));
		Dictionary boost;
		boost["stat"] = (int64_t)44;
		boost["val"] = n;
		boost["subtype"] = EliteKey::unbound_zone();
		Dictionary delta;
		delta["statboost"] = boost;
		r.act(Array::make(String("delta"), r.id, delta));
	}
	say(res);
}

} // namespace

Variant AdminModel::run(Dictionary books, const Dictionary &tables, const Dictionary &ctx, const String &text) {
	if (!ctx_ok(ctx)) return Variant();
	Run r;
	r.books = books;
	r.tables = tables;
	r.ctx = ctx;
	r.model_tables = dict(tables, "model");
	r.id = as_int(ctx["id"]);
	// a need_name restart leaves the kept model as it was
	const Variant kept = is_dict(books.get("models", Variant())) ? Dictionary(books["models"]).get(r.id, Variant()) : Variant();
	const Variant kept_copy = is_dict(kept) ? Variant(Dictionary(kept).duplicate(true)) : Variant();
	run_commands(r, text);
	if (r.restart && is_dict(books.get("models", Variant()))) {
		Dictionary models = books["models"];
		if (kept_copy.get_type() == Variant::NIL) models.erase(r.id);
		else models[r.id] = kept_copy;
	}
	return r.actions;
}

bool AdminModel::tables_ok(const Dictionary &tables) {
	const Dictionary m = dict(tables, "model");
	return is_list(m.get("shell_names", Variant())) && is_dict(m.get("items", Variant())) && is_dict(m.get("save_table", Variant())) &&
			is_dict(m.get("pickup_kinds", Variant())) && is_dict(m.get("room_tables", Variant()));
}

Dictionary AdminModel::perf_chest_items(const Dictionary &tables, const Dictionary &catalogue, const Dictionary &steps) {
	Run r;
	r.model_tables = dict(tables, "model");
	const Dictionary names = dict(catalogue, "names"), clips = dict(catalogue, "clips");
	Array common;
	for (int64_t i = 0; i < r.mt_int("perf_super_stats", 6); ++i) common.append(super_stat_spec(r));
	common.append(implant_slot_spec(r));
	const Array zones = KeyDepositoryRules::pillar_zones();
	for (int64_t z = 0; z < zones.size(); ++z)
		for (int64_t i = 0; i < r.mt_int("perf_keys_each", 5); ++i) common.append(key_spec(r, as_int(zones[z])));
	const Array shared = ChestItems::chest_items(common, names, clips, steps);
	Dictionary by_shell;
	by_shell[int64_t(0)] = shared;
	Array toaster = ExtraShells::perf_gear(ExtraShells::toaster_type());
	const char *shells[] = { "Wildfire", "Duskwing", "Ironclad", "Fabricator" };
	constexpr int64_t shell_types[] = { 1, 2, 3, 5 };
	for (int64_t i = 0; i < 4; ++i) {
		const Array gear = preset_gear(r, shells[i]);
		Array own;
		for (int64_t j = 0; j < gear.size(); ++j) {
			Dictionary spec;
			spec["gear"] = gear[j];
			const Array item = ChestItems::chest_items(Array::make(spec), names, clips, steps);
			if (item.is_empty()) continue;
			own.append(item[0]);
			const int64_t slot = as_int(Dictionary(gear[j]).get("slot_type", int64_t(-1)));
			if ((slot == 3 || slot == 4 || slot == 5) && !toaster.has(item[0])) toaster.append(item[0]);
		}
		own.append_array(shared);
		by_shell[shell_types[i]] = own;
	}
	toaster.append_array(shared);
	by_shell[ExtraShells::toaster_type()] = toaster;
	return by_shell;
}

void AdminModel::_bind_methods() {
	ClassDB::bind_static_method("AdminModel", D_METHOD("run", "books", "tables", "ctx", "text"), &AdminModel::run);
	ClassDB::bind_static_method("AdminModel", D_METHOD("tables_ok", "tables"), &AdminModel::tables_ok);
}
