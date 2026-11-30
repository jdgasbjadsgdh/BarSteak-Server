#include "retail_command_rules.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;
using namespace script_values;

Variant RetailCommandRules::heal(const Dictionary &live, const PackedStringArray &tokens) {
	const Variant hp_v = live.get("hitpoints_", 0);
	if (!num_ok(hp_v)) return Variant();
	const int64_t hp = as_int(hp_v);
	const Variant most = live.get("maxhitpoints_", hp);
	if (!num_ok(most)) return Variant();
	const int64_t max_hp = std::max<int64_t>(hp, as_int(most));
	const int64_t missing = std::max<int64_t>(max_hp - hp, 0);
	int64_t amount = missing;
	if (tokens.size() > 1) {
		const String wanted = tokens[1];
		if (!wanted.is_valid_int() || wanted.to_int() < 0) return Array::make(false, String("/heal takes a whole number of HP, 0 or more."), 0, hp);
		amount = wanted.to_int();
	}
	const int64_t healed = std::min<int64_t>(amount, missing);
	const String text = healed < amount
			? String("Healed ") + num(healed) + String(" -- that is max HP. ") + num(hp + healed) + String(" / ") + num(max_hp) + String(".")
			: String("Healed ") + num(healed) + String(". ") + num(hp + healed) + String(" / ") + num(max_hp) + String(" HP.");
	return Array::make(true, text, healed, hp + healed);
}

int64_t RetailCommandRules::hurt(const PackedStringArray &tokens) {
	if (tokens.size() > 2 || (tokens.size() == 2 && !String(tokens[1]).is_valid_int())) return -1;
	return tokens.size() == 2 ? std::max<int64_t>(0, String(tokens[1]).to_int()) : 10;
}

Variant RetailCommandRules::mark_answer(const Dictionary &done, int64_t mark) {
	static const char *const ROMAN[] = { "I", "II", "III", "IV", "V", "VI" };
	if (!done.has("ok") || !bool_ok(done["ok"])) return Variant();
	if (!bool(done["ok"])) {
		if (!done.has("why") || !str_ok(done["why"])) return Variant();
		if (String(done["why"]) == String("same")) return Array::make(1, String("You are already MK ") + String(ROMAN[std::clamp<int64_t>(mark - 1, 0, 5)]) + String("."));
		if (!done.has("max") || !num_ok(done["max"])) return Variant();
		return Array::make(0, String("MK runs from 1 to ") + num(as_int(done["max"])) + String("."));
	}
	// `roman[mark - 1]`: -6..5 index it (a negative one from the end)
	if (mark - 1 < -6 || mark - 1 > 5) return Variant();
	return Array::make(2, String("MK set to ") + String(ROMAN[mark - 1 < 0 ? mark - 1 + 6 : mark - 1]) + String("."));
}

String RetailCommandRules::unbound_line(int64_t amount, int64_t held) {
	return String("You got ") + num(amount) + String(" Unbound Key") + String(amount == 1 ? "" : "s") + String(" (") + num(held) + String(" held).");
}

Variant RetailCommandRules::chest_line(const String &first_message, const Array &names) {
	// "Spawned a chest: <the model's items>." / "Spawned a chest (empty)."
	const String said = first_message.trim_suffix(".").trim_prefix("Spawned a chest").trim_prefix(": ");
	PackedStringArray all;
	if (said != String(" (empty)")) all.push_back(said);
	for (int64_t i = 0; i < names.size(); ++i) {
		if (!str_ok(names[i])) return Variant();
		all.push_back(String(names[i]));
	}
	return String("Spawned a chest: ") + String(", ").join(all) + String(".");
}

bool RetailCommandRules::shell_changed(const Dictionary &before, const Dictionary &after) {
	Dictionary a = before.duplicate(true), b = after.duplicate(true);
	// a hat is only the image map: the Toaster's own art draws its kept hats
	for (const char *field : { "hitpoints", "imagemap" }) {
		a.erase(field);
		b.erase(field);
	}
	return a != b;
}

Dictionary RetailCommandRules::loot_props(const Vector2 &feet, double lift) {
	Dictionary props;
	props["xmp"] = int64_t(std::round(double(feet.x) * 512.0));
	props["ymp"] = int64_t(std::round((double(feet.y) - lift) * 512.0));
	return props;
}

Variant RetailCommandRules::netinfo_lines(int64_t clients, const Variant &wire_deltas, const Variant &map, const Variant &last_disconnect) {
	if (wire_deltas.get_type() != Variant::INT && wire_deltas.get_type() != Variant::FLOAT) return Variant();
	if (!str_ok(last_disconnect)) return Variant();
	return Array::make(String("Native server: ") + num(clients) + String(" clients, ") + num(int64_t(wire_deltas)) + String(" world updates; map ") + map.stringify() + String("."),
			String("Last disconnect: ") + String(last_disconnect));
}

void RetailCommandRules::_bind_methods() {
	ClassDB::bind_static_method("RetailCommandRules", D_METHOD("heal", "live", "tokens"), &RetailCommandRules::heal);
	ClassDB::bind_static_method("RetailCommandRules", D_METHOD("hurt", "tokens"), &RetailCommandRules::hurt);
	ClassDB::bind_static_method("RetailCommandRules", D_METHOD("mark_answer", "done", "mark"), &RetailCommandRules::mark_answer);
	ClassDB::bind_static_method("RetailCommandRules", D_METHOD("unbound_line", "amount", "held"), &RetailCommandRules::unbound_line);
	ClassDB::bind_static_method("RetailCommandRules", D_METHOD("chest_line", "first_message", "names"), &RetailCommandRules::chest_line);
	ClassDB::bind_static_method("RetailCommandRules", D_METHOD("shell_changed", "before", "after"), &RetailCommandRules::shell_changed);
	ClassDB::bind_static_method("RetailCommandRules", D_METHOD("loot_props", "feet", "lift"), &RetailCommandRules::loot_props);
	ClassDB::bind_static_method("RetailCommandRules", D_METHOD("netinfo_lines", "clients", "wire_deltas", "map", "last_disconnect"), &RetailCommandRules::netinfo_lines);
}
