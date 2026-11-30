#include "retail_item_codec.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>

using namespace godot;

namespace {

int64_t stat_number(const String &key, int64_t slot, const Dictionary &stat_ids) {
	const bool weapon = slot >= 0 && slot <= 2;
	if (key == "critical_chance") return weapon ? 24 : 23;
	if (key == "critical_damage") return weapon ? 25 : 20;
	return stat_ids.get(key, int64_t(0));
}

bool is_flag(const Dictionary &spec) {
	return String(spec.get("kind", "number")) == "flag";
}

double stat_step(const Dictionary &spec, const String &key) {
	double step = spec.get("step", 1.0);
	if (key == "damage_bonus" || key == "critical_damage" || key == "armor_pierce" ||
			key == "knockback_resistance" || key == "hammer_speed_bonus") {
		step *= 100.0;
	}
	if (key == "critical_chance") step *= 10000.0;
	if (key == "quick_shot") step = is_flag(spec) ? 20.0 : step * 100.0;
	return step;
}

} // namespace

bool RetailItemCodec::is_count_modifier(const Dictionary &spec, const Array &count_properties) {
	if (is_flag(spec)) return false;
	if (bool(spec.get("count_each_rank", false))) return true;
	const Array properties = spec.get("properties", Array());
	for (int64_t i = 0; i < properties.size(); ++i) {
		if (count_properties.has(String(properties[i]))) return true;
	}
	return false;
}

namespace {

bool split_by_rank(const Dictionary &spec, const Array &count_properties) {
	return bool(spec.get("separate_boosts", false)) || RetailItemCodec::is_count_modifier(spec, count_properties);
}

Dictionary boost_row(int64_t stat, int64_t value) {
	Dictionary row;
	row["stat"] = stat;
	// ItemToolTip::addModLabel prints the bare name when val is unset.
	if (value != 0) row["val"] = value;
	return row;
}

int64_t boost_stat(const Dictionary &boost) {
	const Variant stat = boost.get("stat", int64_t(0));
	return stat.get_type() == Variant::DICTIONARY ? int64_t(Dictionary(stat).get("value", int64_t(0))) : int64_t(stat);
}

} // namespace

void RetailItemCodec::_bind_methods() {
	ClassDB::bind_static_method("RetailItemCodec", D_METHOD("encode", "applied", "specs", "slot", "stat_ids", "count_properties"),
			&RetailItemCodec::encode);
	ClassDB::bind_static_method("RetailItemCodec", D_METHOD("decode", "boosts", "specs", "slot", "stat_ids"), &RetailItemCodec::decode);
	ClassDB::bind_static_method("RetailItemCodec", D_METHOD("roll_steps", "specs", "slot", "stat_ids", "count_properties"),
			&RetailItemCodec::roll_steps);
	ClassDB::bind_static_method("RetailItemCodec", D_METHOD("unset_zero_vals", "boosts"), &RetailItemCodec::unset_zero_vals);
}

Array RetailItemCodec::encode(const Dictionary &applied, const Dictionary &specs,
		int64_t slot, const Dictionary &stat_ids, const Array &count_properties) {
	Array boosts;
	const Array keys = applied.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant &field = keys[i];
		const String key = field;
		const int64_t stat = stat_number(key, slot, stat_ids);
		if (stat == 0) continue;
		const Dictionary spec = specs[field];
		const double step = stat_step(spec, key);
		// MEASURED (DUPLICATE_MODIFIERS.md): count modifiers and designated
		// separate rolls put one StatBoost per roll on the wire.
		if (split_by_rank(spec, count_properties)) {
			const int64_t count = std::max(int64_t(applied[field]), int64_t(1));
			const int64_t value = UtilityFunctions::roundi(step);
			for (int64_t rank = 0; rank < count; ++rank) boosts.push_back(boost_row(stat, value));
		} else {
			const int64_t value = is_flag(spec) && key != "quick_shot" ? 0 : UtilityFunctions::roundi(step * double(applied[field]));
			boosts.push_back(boost_row(stat, value));
		}
	}
	return boosts;
}

Dictionary RetailItemCodec::decode(const Array &boosts, const Dictionary &specs, int64_t slot, const Dictionary &stat_ids) {
	Dictionary modifiers;
	const Array keys = specs.keys();
	for (int64_t i = 0; i < boosts.size(); ++i) {
		const Dictionary boost = boosts[i];
		const int64_t stat = boost_stat(boost);
		for (int64_t j = 0; j < keys.size(); ++j) {
			const Variant &field = keys[j];
			const String key = field;
			if (stat_number(key, slot, stat_ids) != stat) continue;
			const Dictionary spec = specs[field];
			if (is_flag(spec)) {
				modifiers[field] = true;
			} else {
				const double value = boost.get("val", int64_t(0));
				modifiers[field] = int64_t(modifiers.get(field, int64_t(0))) +
						UtilityFunctions::roundi(value / stat_step(spec, key));
			}
		}
	}
	return modifiers;
}

Dictionary RetailItemCodec::roll_steps(const Dictionary &specs, int64_t slot,
		const Dictionary &stat_ids, const Array &count_properties) {
	Dictionary steps;
	Dictionary spec_count;
	const Array keys = specs.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant &field = keys[i];
		const Dictionary spec = specs[field];
		if (is_flag(spec)) continue;
		const String key = field;
		const int64_t stat = stat_number(key, slot, stat_ids);
		if (stat == 0) continue;
		spec_count[stat] = int64_t(spec_count.get(stat, int64_t(0))) + 1;
		if (split_by_rank(spec, count_properties)) {
			const int64_t step = UtilityFunctions::roundi(stat_step(spec, key));
			if (step != 0) steps[stat] = step;
		}
	}
	const Array stats = steps.keys();
	for (int64_t i = 0; i < stats.size(); ++i) {
		if (int64_t(spec_count[stats[i]]) > 1) steps.erase(stats[i]);
	}
	return steps;
}

Array RetailItemCodec::unset_zero_vals(const Array &boosts) {
	Array out;
	for (int64_t i = 0; i < boosts.size(); ++i) {
		Variant boost = boosts[i];
		if (boost.get_type() == Variant::DICTIONARY) {
			const Dictionary row = boost;
			if (row.has("val") && int64_t(row["val"]) == 0) {
				Dictionary copy = row.duplicate();
				copy.erase("val");
				boost = copy;
			}
		}
		out.push_back(boost);
	}
	return out;
}
