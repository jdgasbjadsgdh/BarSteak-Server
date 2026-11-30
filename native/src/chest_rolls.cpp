#include "chest_rolls.h"

#include "item_catalogue.h"
#include "item_data_rules.h"
#include "kill_drops.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace {

const int64_t MAX_APPLIED_MODIFIERS = 4;

// the base item's fields, null for an id the catalogue lacks
Variant base_of(const String &id) { return ItemCatalogue::item(id); }

Variant made(const String &id, const Dictionary &mods) { return ItemCatalogue::create_item(id, mods); }

Variant rolled(const String &id, const Ref<RandomNumberGenerator> &rng, int64_t count, bool prototype, double upper_roll) {
	const Variant base_v = base_of(id);
	if (base_v.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary base = base_v;
	// a form-locked item, or one without modifiers, is made as it is
	if (!Dictionary(base.get("forms", Dictionary())).is_empty() || Dictionary(base.get("modifier_specs", Dictionary())).is_empty())
		return made(id, Dictionary());
	// mission_chests.gd _make_rolled_gear: KillDrops.roll_gear_modifiers
	const Array count_properties = ItemDataRules::tables()["count_modifier_properties"];
	const Dictionary mods = KillDrops::roll_gear_modifiers(base["modifier_specs"], count_properties, rng,
			prototype ? MAX_APPLIED_MODIFIERS : count, prototype, upper_roll);
	return made(id, mods);
}

// a weighted pick (mission_chests.gd _pick)
Variant pick(const Dictionary &weights, const Ref<RandomNumberGenerator> &rng) {
	double total = 0.0;
	const Array keys = weights.keys();
	for (int64_t i = 0; i < keys.size(); ++i) total += double(weights[keys[i]]);
	double roll = rng->randf() * total;
	for (int64_t i = 0; i < keys.size(); ++i) {
		roll -= double(weights[keys[i]]);
		if (roll < 0.0) return keys[i];
	}
	return keys.is_empty() ? Variant() : keys[keys.size() - 1];
}

} // namespace

Variant ChestRolls::roll_gear(const String &id, const Ref<RandomNumberGenerator> &rng, int64_t count, double upper_roll) {
	return rolled(id, rng, count, false, upper_roll);
}

Variant ChestRolls::roll_prototype(const String &id, const Ref<RandomNumberGenerator> &rng) {
	return rolled(id, rng, MAX_APPLIED_MODIFIERS, true, 0.0);
}

void ChestRolls::inferior_only(Array specs, const Ref<RandomNumberGenerator> &rng, const Dictionary &implants, double upper_roll) {
	const Array regular = implants.get("regular", Array());
	const Dictionary inferior = implants.get("inferior", Dictionary());
	for (int64_t i = 0; i < specs.size(); ++i) {
		if (specs[i].get_type() != Variant::DICTIONARY) continue;
		const Dictionary spec = specs[i];
		if (!spec.has("gear") || spec["gear"].get_type() != Variant::DICTIONARY) continue;
		// inferior_kind(id, rng)
		const String id = Dictionary(spec["gear"]).get("id", String());
		if (!regular.has(id)) continue;
		String kind = String("inferior_") + id;
		if (!inferior.has(kind)) kind = pick(inferior, rng);
		const Variant swapped = rolled(kind, rng, 0, false, upper_roll);
		Dictionary next;
		if (swapped.get_type() == Variant::DICTIONARY) next["gear"] = swapped;
		specs[i] = next;
	}
	for (int64_t i = specs.size() - 1; i >= 0; --i) {
		if (specs[i].get_type() == Variant::DICTIONARY && Dictionary(specs[i]).is_empty()) specs.remove_at(i);
	}
}

Array ChestRolls::roll_contents(const Ref<RandomNumberGenerator> &rng, const Dictionary &rules, const Dictionary &drop_tables,
		const Dictionary &implants) {
	// mission_chests.gd roll_gear's count when none is given: UPPER_ROLL[4]
	const double upper_roll = Dictionary(rules.get("upper_roll", Dictionary())).get(int64_t(4), 0.0);
	KillDrops::ChestFactory factory;
	factory.roll_prototype = [](const String &id, const Ref<RandomNumberGenerator> &r) { return roll_prototype(id, r); };
	factory.roll_gear = [upper_roll](const String &id, const Ref<RandomNumberGenerator> &r, int64_t count) {
		return roll_gear(id, r, count, upper_roll);
	};
	factory.inferior_only = [implants, upper_roll](Array out, const Ref<RandomNumberGenerator> &r) {
		inferior_only(out, r, implants, upper_roll);
	};
	return KillDrops::roll_chest_contents_with(rng, rules, drop_tables, factory);
}

void ChestRolls::add_standard(Array out, const Ref<RandomNumberGenerator> &rng, const Dictionary &rules) {
	const double upper_roll = Dictionary(rules.get("upper_roll", Dictionary())).get(int64_t(4), 0.0);
	KillDrops::ChestFactory factory;
	factory.roll_prototype = [](const String &id, const Ref<RandomNumberGenerator> &r) { return roll_prototype(id, r); };
	factory.roll_gear = [upper_roll](const String &id, const Ref<RandomNumberGenerator> &r, int64_t count) {
		return roll_gear(id, r, count, upper_roll);
	};
	factory.inferior_only = [](Array, const Ref<RandomNumberGenerator> &) {};
	KillDrops::add_standard_with(out, rng, rules, factory);
}

void ChestRolls::_bind_methods() {
	const char *cls = "ChestRolls";
	ClassDB::bind_static_method(cls, D_METHOD("roll_gear", "id", "rng", "count", "upper_roll"), &ChestRolls::roll_gear);
	ClassDB::bind_static_method(cls, D_METHOD("roll_prototype", "id", "rng"), &ChestRolls::roll_prototype);
	ClassDB::bind_static_method(cls, D_METHOD("inferior_only", "specs", "rng", "implants", "upper_roll"), &ChestRolls::inferior_only);
	ClassDB::bind_static_method(cls, D_METHOD("roll_contents", "rng", "rules", "drop_tables", "implants"), &ChestRolls::roll_contents);
	ClassDB::bind_static_method(cls, D_METHOD("add_standard", "out", "rng", "rules"), &ChestRolls::add_standard);
}
