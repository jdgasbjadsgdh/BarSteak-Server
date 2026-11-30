#include "retail_shell_stats.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>

using namespace godot;

Dictionary RetailShellStats::decode(const Dictionary &props, const Array &config, const Dictionary &fields) {
	Dictionary filled;
	for (int64_t i = 0; i < config.size(); ++i) {
		const Dictionary row = config[i];
		const Variant key = row["key"];
		const Array wire = fields[key];
		const double base = row["base"];
		const double scale = wire[1];
		const double offset = wire[2];
		const double value = props.get(wire[0], base * scale + offset);
		const int64_t count = UtilityFunctions::roundi(((value - offset) / scale - base) / double(row["step"]));
		filled[key] = std::clamp(count, int64_t(0), int64_t(row["slots"]) * 5);
	}
	return filled;
}

Dictionary RetailShellStats::encode(const Dictionary &filled, const Array &config,
		const Dictionary &fields, bool round_before_conversion) {
	Dictionary props;
	for (int64_t i = 0; i < config.size(); ++i) {
		const Dictionary row = config[i];
		const Variant key = row["key"];
		const Array wire = fields[key];
		const double base = row["base"];
		const double step = row["step"];
		const double scale = wire[1];
		const double offset = wire[2];
		const Variant count_field = filled.get(key, int64_t(0));
		const double count = round_before_conversion ? double(int64_t(count_field)) : double(count_field);
		const double value = base + count * step;
		// The in-place boost update rounds logical stats before converting
		// units. The full loadout write rounds the final protocol field.
		if (round_before_conversion) props[wire[0]] = double(UtilityFunctions::roundi(value)) * scale + offset;
		else props[wire[0]] = UtilityFunctions::roundi(value * scale + offset);
	}
	return props;
}

int64_t RetailShellStats::mark(const Dictionary &filled, const Array &config) {
	for (int64_t column = 1; column <= 5; ++column) {
		for (int64_t i = 0; i < config.size(); ++i) {
			const Dictionary row = config[i];
			const int64_t need = column * int64_t(row["slots"]);
			if (int64_t(filled.get(row["key"], int64_t(0))) < need) return column;
		}
	}
	return 6;
}

void RetailShellStats::_bind_methods() {
	ClassDB::bind_static_method("RetailShellStats", D_METHOD("decode", "props", "config", "fields"), &RetailShellStats::decode);
	ClassDB::bind_static_method("RetailShellStats", D_METHOD("encode", "filled", "config", "fields", "round_before_conversion"),
			&RetailShellStats::encode);
	ClassDB::bind_static_method("RetailShellStats", D_METHOD("mark", "filled", "config"), &RetailShellStats::mark);
}
