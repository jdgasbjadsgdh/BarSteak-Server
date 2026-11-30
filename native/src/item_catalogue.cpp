#include "item_catalogue.h"

#include "ip_values.h"
#include "item_data_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <initializer_list>
#include <utility>

using namespace godot;

namespace ic {

// The generated table's value builders
inline Variant s(const char *text) { return String::utf8(text); }
inline Variant sn(const char *text) { return StringName(String::utf8(text)); }
inline Variant i(int64_t n) { return n; }
inline Variant f(double x) { return x; }
inline Variant b(bool x) { return x; }
inline Variant v2(double x, double y) { return Vector2(real_t(x), real_t(y)); }
inline Variant psa(std::initializer_list<const char *> items) {
	PackedStringArray out;
	for (const char *item : items) out.append(String::utf8(item));
	return out;
}
inline Variant a(std::initializer_list<Variant> items) {
	Array out;
	for (const Variant &item : items) out.append(item);
	return out;
}
inline Dictionary d(std::initializer_list<std::pair<Variant, Variant>> entries) {
	Dictionary out;
	for (const std::pair<Variant, Variant> &entry : entries) out[entry.first] = entry.second;
	return out;
}

} // namespace ic

namespace {

#include "item_catalogue_table.inc"

const int64_t ITEM_COUNT = int64_t(sizeof(IC_ITEMS) / sizeof(IC_ITEMS[0]));
const int64_t ALIAS_COUNT = int64_t(sizeof(IC_ALIASES) / sizeof(IC_ALIASES[0]));
const int64_t LOOT_CLIP_COUNT = int64_t(sizeof(IC_LOOT_CLIPS) / sizeof(IC_LOOT_CLIPS[0]));

// built once, never freed (no godot value may outlive the library at exit)
struct Table {
	Dictionary items; // id -> its fields away from the defaults, in order
	Dictionary aliases;
	Dictionary loot_clips;
};
Table *g_table = nullptr;

const Table &table() {
	if (g_table == nullptr) {
		g_table = new Table();
		for (int64_t n = 0; n < ITEM_COUNT; ++n) {
			const Dictionary fields = IC_ITEMS[n]();
			g_table->items[fields.get("id", String())] = fields;
		}
		for (int64_t n = 0; n < ALIAS_COUNT; ++n) g_table->aliases[String::utf8(IC_ALIASES[n][0])] = String::utf8(IC_ALIASES[n][1]);
		for (int64_t n = 0; n < LOOT_CLIP_COUNT; ++n)
			g_table->loot_clips[String::utf8(IC_LOOT_CLIPS[n][0])] = String::utf8(IC_LOOT_CLIPS[n][1]);
	}
	return *g_table;
}

// ItemData's defaults with the item's own fields over them, deep copied
Dictionary whole(const Dictionary &fields) {
	Dictionary out = ItemDataRules::defaults();
	const Array keys = fields.keys();
	for (int64_t n = 0; n < keys.size(); ++n) out[keys[n]] = fields[keys[n]].duplicate(true);
	return out;
}

// with_modifiers' plan applied to an instance's fields (item_data.gd _with_plan)
Dictionary apply_plan(Dictionary out, const Dictionary &plan) {
	const Dictionary values = plan["set"];
	const Array keys = values.keys();
	for (int64_t n = 0; n < keys.size(); ++n) out[keys[n]] = values[keys[n]];
	out["applied_modifiers"] = plan["applied"];
	Dictionary base = plan["base"];
	out["modifier_base_values"] = base;
	// a container's stock value is the instance's own, as the script's is
	const Array names = base.keys();
	for (int64_t n = 0; n < names.size(); ++n) {
		const Variant::Type type = base[names[n]].get_type();
		if (type == Variant::DICTIONARY || type == Variant::ARRAY) base[names[n]] = out.get(names[n], Variant());
	}
	out["display_name"] = plan["display_name"];
	return out;
}

// " ".join(tokens[start..finish)): false where an index is out of range
// (GDScript reads tokens[-k] from the end)
bool joined(const PackedStringArray &tokens, int64_t start, int64_t finish, String &r_text) {
	PackedStringArray words;
	const int64_t count = tokens.size();
	for (int64_t index = start; index < finish; ++index) {
		if (index < -count || index >= count) return false;
		words.append(tokens[index < 0 ? index + count : index]);
	}
	r_text = String(" ").join(words);
	return true;
}

// match_tokens over an alias table: {} for none, null where the script stops
Variant match_in(const Dictionary &aliases, const PackedStringArray &tokens, int64_t start) {
	for (int64_t finish = tokens.size(); finish > start; --finish) {
		String text;
		if (!joined(tokens, start, finish, text)) return Variant();
		// resolve_alias: String(_aliases.get(normalize_key(alias), ""))
		const Variant id_v = aliases.get(ItemDataRules::normalize_key(text), String());
		if (!psv::string_ok(id_v)) return Variant();
		const String id = psv::as_string(id_v);
		if (!id.is_empty()) {
			Dictionary out;
			out["id"] = id;
			out["consumed"] = finish - start;
			return out;
		}
	}
	return Dictionary();
}

} // namespace

int64_t ItemCatalogue::size() { return table().items.size(); }

Array ItemCatalogue::order() { return table().items.keys(); }

Array ItemCatalogue::ids() {
	Array out = table().items.keys();
	out.sort();
	return out;
}

bool ItemCatalogue::has_item(const String &id) { return table().items.has(ItemDataRules::normalize_key(id)); }

Variant ItemCatalogue::fields(const String &id) {
	const Variant found = table().items.get(ItemDataRules::normalize_key(id), Variant());
	if (found.get_type() != Variant::DICTIONARY) return Variant();
	return Dictionary(found).duplicate(true);
}

Variant ItemCatalogue::item(const String &id) {
	const Variant found = table().items.get(ItemDataRules::normalize_key(id), Variant());
	if (found.get_type() != Variant::DICTIONARY) return Variant();
	return whole(found);
}

Dictionary ItemCatalogue::aliases() { return table().aliases.duplicate(); }

String ItemCatalogue::loot_clip(const String &id) {
	return table().loot_clips.get(ItemDataRules::normalize_key(id), String());
}

String ItemCatalogue::resolve_alias(const String &alias) {
	return table().aliases.get(ItemDataRules::normalize_key(alias), String());
}

Dictionary ItemCatalogue::match_tokens(const PackedStringArray &tokens, int64_t start) {
	const Variant found = match_in(table().aliases, tokens, start);
	return found.get_type() == Variant::DICTIONARY ? Dictionary(found) : Dictionary();
}

Array ItemCatalogue::items_for_slot(int64_t slot) {
	Array out;
	const Array sorted = ids();
	for (int64_t n = 0; n < sorted.size(); ++n) {
		const Dictionary fields = table().items[sorted[n]];
		if (int64_t(fields.get("slot_type", int64_t(0))) == slot) out.append(whole(fields));
	}
	return out;
}

PackedStringArray ItemCatalogue::display_names_for_slot(int64_t slot) {
	PackedStringArray names;
	const Array sorted = ids();
	for (int64_t n = 0; n < sorted.size(); ++n) {
		const Dictionary fields = table().items[sorted[n]];
		if (int64_t(fields.get("slot_type", int64_t(0))) == slot) names.append(fields.get("display_name", String()));
	}
	return names;
}

Variant ItemCatalogue::create_item(const String &id, const Dictionary &modifiers) {
	const Variant base_v = item(id);
	if (base_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary base = base_v;
	// a form-locked item takes no modifiers of its own
	if (!Dictionary(base.get("forms", Dictionary())).is_empty() && !modifiers.is_empty()) return Variant();
	const Variant plan = ItemDataRules::with_modifiers(base, modifiers);
	if (plan.get_type() != Variant::DICTIONARY) return Variant();
	return apply_plan(base, plan);
}

Variant ItemCatalogue::instance(const String &id, const Dictionary &modifiers) {
	const Variant base_v = item(id);
	if (base_v.get_type() != Variant::DICTIONARY) return Variant();
	const Variant plan = ItemDataRules::with_modifiers(base_v, modifiers);
	if (plan.get_type() != Variant::DICTIONARY) return Variant();
	return apply_plan(base_v, plan);
}

Variant ItemCatalogue::create_form(const String &id, int64_t form) {
	const Variant base_v = item(id);
	if (base_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary base = base_v;
	const Dictionary forms = base.get("forms", Dictionary());
	if (!forms.has(form)) return Variant();
	const Variant requested = forms[form];
	if (requested.get_type() != Variant::DICTIONARY) return Variant();
	const Variant plan = ItemDataRules::with_modifiers(base, requested);
	if (plan.get_type() != Variant::DICTIONARY) return Variant();
	return apply_plan(base, plan);
}

Variant ItemCatalogue::register_alias(Dictionary aliases, const String &alias, const String &id) {
	const String normalized = ItemDataRules::normalize_key(alias);
	if (normalized.is_empty()) return String();
	if (aliases.has(normalized)) {
		const Variant owner = aliases[normalized];
		// _aliases[normalized] != id: a String or StringName compares; null never equals
		if (!psv::is_text(owner) && owner.get_type() != Variant::NIL) return Variant();
		if (owner.get_type() == Variant::NIL || String(owner) != id) {
			// push_warning("ItemDatabase: alias '%s' already belongs to %s" % [alias, owner])
			return String("ItemDatabase: alias '") + alias + String("' already belongs to ") +
					(owner.get_type() == Variant::NIL ? String("<null>") : String(owner));
		}
	}
	aliases[normalized] = id;
	return String();
}

Variant ItemCatalogue::match_tokens_in(const Dictionary &aliases, const PackedStringArray &tokens, int64_t start) {
	return match_in(aliases, tokens, start);
}

Array ItemCatalogue::ids_in(const Dictionary &items) {
	Array out = items.keys();
	out.sort();
	return out;
}

Variant ItemCatalogue::items_for_slot_in(const Dictionary &items, int64_t slot) {
	(void)items;
	(void)slot;
	return Variant();
}

Variant ItemCatalogue::display_names_for_slot_in(const Dictionary &items, int64_t slot) {
	(void)items;
	(void)slot;
	return Variant();
}

void ItemCatalogue::_bind_methods() {
	const char *cls = "ItemCatalogue";
	ClassDB::bind_static_method(cls, D_METHOD("size"), &ItemCatalogue::size);
	ClassDB::bind_static_method(cls, D_METHOD("order"), &ItemCatalogue::order);
	ClassDB::bind_static_method(cls, D_METHOD("ids"), &ItemCatalogue::ids);
	ClassDB::bind_static_method(cls, D_METHOD("has_item", "id"), &ItemCatalogue::has_item);
	ClassDB::bind_static_method(cls, D_METHOD("fields", "id"), &ItemCatalogue::fields);
	ClassDB::bind_static_method(cls, D_METHOD("item", "id"), &ItemCatalogue::item);
	ClassDB::bind_static_method(cls, D_METHOD("aliases"), &ItemCatalogue::aliases);
	ClassDB::bind_static_method(cls, D_METHOD("resolve_alias", "alias"), &ItemCatalogue::resolve_alias);
	ClassDB::bind_static_method(cls, D_METHOD("loot_clip", "id"), &ItemCatalogue::loot_clip);
	ClassDB::bind_static_method(cls, D_METHOD("match_tokens", "tokens", "start"), &ItemCatalogue::match_tokens);
	ClassDB::bind_static_method(cls, D_METHOD("items_for_slot", "slot"), &ItemCatalogue::items_for_slot);
	ClassDB::bind_static_method(cls, D_METHOD("display_names_for_slot", "slot"), &ItemCatalogue::display_names_for_slot);
	ClassDB::bind_static_method(cls, D_METHOD("create_item", "id", "modifiers"), &ItemCatalogue::create_item);
	ClassDB::bind_static_method(cls, D_METHOD("create_form", "id", "form"), &ItemCatalogue::create_form);
	ClassDB::bind_static_method(cls, D_METHOD("instance", "id", "modifiers"), &ItemCatalogue::instance);
	ClassDB::bind_static_method(cls, D_METHOD("register_alias", "aliases", "alias", "id"), &ItemCatalogue::register_alias);
	ClassDB::bind_static_method(cls, D_METHOD("match_tokens_in", "aliases", "tokens", "start"), &ItemCatalogue::match_tokens_in);
	ClassDB::bind_static_method(cls, D_METHOD("ids_in", "items"), &ItemCatalogue::ids_in);
	ClassDB::bind_static_method(cls, D_METHOD("items_for_slot_in", "items", "slot"), &ItemCatalogue::items_for_slot_in);
	ClassDB::bind_static_method(cls, D_METHOD("display_names_for_slot_in", "items", "slot"),
			&ItemCatalogue::display_names_for_slot_in);
}
