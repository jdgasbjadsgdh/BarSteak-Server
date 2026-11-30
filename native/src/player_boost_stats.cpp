#include "player_boost_stats.h"

#include "player_stats_values.h"
#include "retail_shell_stats.h"

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace godot;

namespace {

struct Row {
	Variant key; // as authored: set_mark_target writes it back as it is
	String name;
	int64_t slots = 0;
	double base = 0.0, step = 0.0;
};

// The boost table's rows; false when it is not the authored shape.
bool read_config(const Array &config, std::vector<Row> &rows) {
	rows.reserve(size_t(config.size()));
	for (int64_t i = 0; i < config.size(); ++i) {
		if (config[i].get_type() != Variant::DICTIONARY) return false;
		const Dictionary source = config[i];
		if (!source.has("key") || !source.has("slots") || !source.has("base") || !source.has("step")) return false;
		Row row;
		row.key = source["key"];
		const Variant slots = source["slots"], base = source["base"], step = source["step"];
		if (!psv::string_ok(row.key) || !psv::num_ok(slots) || !psv::num_ok(base) || !psv::num_ok(step)) return false;
		row.name = psv::as_string(row.key);
		row.slots = psv::as_int(slots);
		row.base = psv::as_float(base);
		row.step = psv::as_float(step);
		rows.push_back(row);
	}
	return true;
}

// GDScript roundi(x) and int(round(x))
int64_t roundi(double x) { return int64_t(std::round(x)); }

double boost_value(const std::vector<Row> &rows, const String &key, int64_t filled) {
	for (const Row &row : rows) {
		if (row.name == key) return row.base + double(filled) * row.step;
	}
	return 0.0;
}

int64_t boost_capacity(const std::vector<Row> &rows, const String &key) {
	for (const Row &row : rows) {
		if (row.name == key) return row.slots * 5;
	}
	return 0;
}

double sum(const Dictionary &equipment, const StringName &property, const Array &slots) {
	double total = 0.0;
	const bool every = slots.is_empty();
	const String property_text = property;
	const Array keys = equipment.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (!every && !slots.has(keys[i])) continue;
		const Variant item = equipment[keys[i]];
		Variant value;
		if (item.get_type() == Variant::OBJECT) {
			// `item == null`: a null or freed object (the engine's booleanize)
			if (!item.booleanize()) continue;
			Object *object = item;
			if (object == nullptr) continue;
			value = object->get(property);
		} else if (item.get_type() == Variant::DICTIONARY) {
			value = Dictionary(item).get(property_text, 0.0);
		} else {
			continue;
		}
		if (psv::is_number(value)) total += double(value);
	}
	return total;
}

int64_t multiplier(const Dictionary &equipment) {
	return std::max(int64_t(1) + roundi(sum(equipment, StringName("ammo_multiplier"), Array())), int64_t(1));
}

int64_t charges(const std::vector<Row> &rows, const Dictionary &equipment, int64_t boost_ammo) {
	const int64_t base = roundi(boost_value(rows, "ammo", boost_ammo));
	return std::max(base + roundi(sum(equipment, StringName("ammo"), Array())), int64_t(0)) * multiplier(equipment);
}

} // namespace

Variant PlayerBoostStats::capacity(const Array &config, const String &key) {
	std::vector<Row> rows;
	if (!read_config(config, rows)) return Variant();
	return boost_capacity(rows, key);
}

Variant PlayerBoostStats::value(const Array &config, const String &key, int64_t filled) {
	std::vector<Row> rows;
	if (!read_config(config, rows)) return Variant();
	return boost_value(rows, key, filled);
}

Variant PlayerBoostStats::sum_equipment(const Dictionary &equipment, const StringName &property, const Array &slots) {
	return sum(equipment, property, slots);
}

Variant PlayerBoostStats::ammo_multiplier(const Dictionary &equipment) { return multiplier(equipment); }

Variant PlayerBoostStats::charge_total(const Array &config, const Dictionary &equipment, int64_t boost_ammo) {
	std::vector<Row> rows;
	if (!read_config(config, rows)) return Variant();
	return charges(rows, equipment, boost_ammo);
}

Variant PlayerBoostStats::recompute(const Dictionary &filled, const Array &config, const Dictionary &equipment) {
	std::vector<Row> rows;
	if (!read_config(config, rows)) return Variant();
	static const char *const KEYS[8] = { "hp", "ammo", "damage", "armor", "speed", "jump", "crit_chance", "crit_damage" };
	int64_t count[8];
	for (int i = 0; i < 8; ++i) {
		const Variant stored = filled.get(String(KEYS[i]), int64_t(0));
		if (!psv::num_ok(stored)) return Variant();
		count[i] = psv::as_int(stored);
	}
	const int64_t base_max_health = roundi(boost_value(rows, "hp", count[0]));
	const int64_t max_health = base_max_health + roundi(sum(equipment, StringName("max_health"), Array()));
	const int64_t max_energy = charges(rows, equipment, count[1]);
	const int64_t mark = std::clamp(RetailShellStats::mark(filled, config) - 1, int64_t(0), int64_t(5));
	Array out;
	out.append(base_max_health);
	out.append(max_health);
	out.append(max_energy);
	out.append(multiplier(equipment));
	out.append(boost_value(rows, "damage", count[2]) / 100.0);
	out.append(roundi(boost_value(rows, "armor", count[3])));
	out.append(boost_value(rows, "speed", count[4]));
	out.append(boost_value(rows, "jump", count[5]));
	out.append(boost_value(rows, "crit_chance", count[6]) / 100.0);
	out.append(boost_value(rows, "crit_damage", count[7]));
	out.append(mark);
	return out;
}

Variant PlayerBoostStats::set_filled(const Dictionary &filled, const Array &config, const String &key, int64_t value) {
	std::vector<Row> rows;
	if (!read_config(config, rows)) return Variant();
	const int64_t limit = boost_capacity(rows, key);
	if (limit <= 0) return false;
	const int64_t clamped = std::clamp(value, int64_t(0), limit);
	const Variant stored = filled.get(key, int64_t(0));
	if (!psv::num_ok(stored)) return Variant();
	if (psv::as_int(stored) == clamped) return false;
	Dictionary counts = filled;
	counts[key] = clamped;
	return true;
}

Variant PlayerBoostStats::adjust_all(const Dictionary &filled, const Array &config, int64_t delta) {
	std::vector<Row> rows;
	if (!read_config(config, rows)) return Variant();
	std::vector<int64_t> stored;
	for (const Row &row : rows) {
		const Variant value = filled.get(row.name, int64_t(0));
		if (!psv::num_ok(value)) return Variant();
		stored.push_back(psv::as_int(value));
	}
	// the script reads each count as it goes; a table naming a stat twice
	// would see its own change
	for (size_t i = 0; i < rows.size(); ++i) {
		for (size_t j = 0; j < i; ++j) {
			if (rows[i].name == rows[j].name) return Variant();
		}
	}
	Dictionary counts = filled;
	bool changed = false;
	for (size_t i = 0; i < rows.size(); ++i) {
		const int64_t next = std::clamp(stored[i] + delta, int64_t(0), rows[i].slots * 5);
		if (next != stored[i]) {
			counts[rows[i].name] = next;
			changed = true;
		}
	}
	return changed;
}

Variant PlayerBoostStats::set_mark(const Dictionary &filled, const Array &config, int64_t target_mark) {
	std::vector<Row> rows;
	if (!read_config(config, rows)) return Variant();
	const int64_t level = std::clamp(target_mark - 1, int64_t(0), int64_t(5));
	Dictionary counts = filled;
	for (const Row &row : rows) counts[row.key] = level * row.slots;
	return true;
}

Variant PlayerBoostStats::usable(const Dictionary &filled, const Array &config, const String &key, int64_t tier) {
	std::vector<Row> rows;
	if (!read_config(config, rows)) return Variant();
	const int64_t slots = boost_capacity(rows, key) / 5;
	if (slots <= 0 || tier < 1 || tier > 5) return false;
	const Variant stored = filled.get(key, int64_t(0));
	if (!psv::num_ok(stored)) return Variant();
	return psv::as_int(stored) < tier * slots;
}

void PlayerBoostStats::_bind_methods() {
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("capacity", "config", "key"), &PlayerBoostStats::capacity);
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("value", "config", "key", "filled"), &PlayerBoostStats::value);
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("sum_equipment", "equipment", "property", "slots"), &PlayerBoostStats::sum_equipment);
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("ammo_multiplier", "equipment"), &PlayerBoostStats::ammo_multiplier);
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("charge_total", "config", "equipment", "boost_ammo"), &PlayerBoostStats::charge_total);
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("recompute", "filled", "config", "equipment"), &PlayerBoostStats::recompute);
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("set_filled", "filled", "config", "key", "value"), &PlayerBoostStats::set_filled);
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("adjust_all", "filled", "config", "delta"), &PlayerBoostStats::adjust_all);
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("set_mark", "filled", "config", "target_mark"), &PlayerBoostStats::set_mark);
	ClassDB::bind_static_method("PlayerBoostStats", D_METHOD("usable", "filled", "config", "key", "tier"), &PlayerBoostStats::usable);
}
