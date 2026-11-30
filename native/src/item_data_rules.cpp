#include "item_data_rules.h"

#include "ip_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/templates/sort_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <vector>

using namespace godot;

namespace {

// item_data.gd's constants
const int64_t MAX_APPLIED_MODIFIERS = 4;
const char *const MODIFIER_TIER_PREFIX[] = { "", "Modified", "Custom", "Experimental", "Prototype" };
const char *const COUNT_MODIFIER_PROPERTIES[] = { "blasts", "air_blasts", "shots", "bounces", "bombs", "simultaneous", "plinks",
	"blockers" };
const char *const TOOLTIP_ROW_PROPERTIES[] = { "damage_min", "damage_max", "speed", "lifetime_ms", "range_px", "shots", "accel",
	"explosion_damage_min", "explosion_damage_max", "plinks", "spin_time_ms", "bounces", "bombs", "blasts", "air_blasts", "armor",
	"movement_speed", "jump_height", "damage_bonus", "critical_chance", "critical_damage", "air_jumps", "ammo", "ammo_multiplier",
	"blockers", "cycle_time_ms", "gravity_percent" };
const char *const ACTION_SPEED_PROPERTIES[] = { "quick_shot", "hammer_speed_bonus" };
const char *const MOVEMENT_PROPERTIES[] = { "movement_speed", "jump_height", "air_jumps", "air_dashes", "air_blasts", "air_warps" };
// Armor, and the ammo boosts beside it: the Prototype Proxies tooltip
// (MEASURED, 2026-09-26) lists "Max Ammo: +2" above Armor Piercing.
const char *const ARMOR_PROPERTIES[] = { "armor", "ammo", "ammo_multiplier" };
const char *const DAMAGE_PROPERTIES[] = { "damage_min", "damage_max", "damage_bonus", "critical_chance", "critical_damage",
	"armor_pierce", "penetrating", "explosive" };
const char *const MODIFIER_ORDER_OVERRIDE[] = { "Armor Piercing", "Penetrating", "Explosive Ammo", "Leech", "Extra Hit" };
const int64_t QUICK_SHOT_ANIM_SPEED_BOOST = 24;
// SlotType MAIN..IMPLANT
const char *const SLOT_KEYS[] = { "main", "second", "special", "mobility", "body", "implant" };
const char *const SLOT_LABELS[] = { "Main", "Second", "Special", "Mobility", "Body", "Implant" };
const int64_t SLOT_SECOND = 1;

template <size_t N>
int64_t find_in(const char *const (&list)[N], const String &name) {
	for (size_t i = 0; i < N; ++i) {
		if (name == list[i]) return int64_t(i);
	}
	return -1;
}

template <size_t N>
Array as_array(const char *const (&list)[N]) {
	Array out;
	for (const char *name : list) out.append(name);
	return out;
}

// ItemData.new()'s @export properties, in declaration order
Dictionary build_defaults() {
	Dictionary d;
	d["fabricator_range_bonus"] = 0.0;
	d["fabricator_secondary_subs"] = int64_t(0);
	d["fabricator_armor"] = 0.0;
	d["fabricator_fire_speed"] = 0.0;
	d["fabricator_shielded"] = false;
	d["blockers"] = int64_t(0);
	d["cycle_time_ms"] = 0.0;
	d["fabricator_behavior"] = String("");
	d["native_data"] = Dictionary();
	d["id"] = String("");
	d["display_name"] = String("");
	d["slot_type"] = int64_t(0);
	d["description"] = String("");
	d["tooltip_stat_lines"] = PackedStringArray();
	d["show_usable_by"] = true;
	d["command_aliases"] = PackedStringArray();
	d["combat_ready"] = true;
	d["placeholder"] = false;
	{
		PackedStringArray v;
		v.append("Wildfire");
		d["usable_by"] = v;
	}
	d["icon_key"] = String("");
	d["ground_key"] = String("");
	d["character_map"] = String("");
	d["action_animation_family"] = String("generic");
	d["damage_min"] = 0.0;
	d["damage_max"] = 0.0;
	d["damage_bonus"] = 0.0;
	d["critical_chance"] = 0.0;
	d["critical_damage"] = 0.0;
	d["armor_pierce"] = 0.0;
	d["quick_shot"] = false;
	d["cooldown_ms"] = 0.0;
	d["weapon_emit_delay_ms"] = -1.0;
	d["melee_family"] = String("");
	d["hammer_speed_bonus"] = 0.0;
	d["plinks"] = int64_t(0);
	d["hammer_sound"] = String("sledge");
	d["spin_time_ms"] = 0.0;
	d["leech"] = int64_t(0);
	d["extra_hit"] = int64_t(0);
	d["melee_hits"] = int64_t(1);
	d["residue_damage_min"] = 0.0;
	d["residue_damage_max"] = 0.0;
	d["residue_lifetime_ms"] = 0.0;
	d["residue_cooldown_ms"] = 0.0;
	d["residue_size_px"] = Vector2();
	d["residue_visual_key"] = String("");
	d["melee_impact_key"] = String("");
	d["speed"] = 0.0;
	d["lifetime_ms"] = 0.0;
	d["range_px"] = 0.0;
	d["shots"] = int64_t(0);
	d["projectile_angle_step_deg"] = 0.0;
	d["projectile_jitter_deg"] = int64_t(0);
	d["projectile_speed_jitter"] = int64_t(0);
	d["projectile_box_px"] = Vector2();
	d["bounces"] = int64_t(0);
	d["precision"] = 0.0;
	d["penetrating"] = false;
	d["explosive"] = false;
	d["projectile_behavior"] = int64_t(0);
	d["projectile_time_based"] = false;
	d["projectile_wave_period_px"] = 0.0;
	d["projectile_wave_amplitude_px"] = 0.0;
	d["projectile_explosion_radius_px"] = 0.0;
	d["projectile_explosion_lifetime_ms"] = 0.0;
	d["projectile_explosion_key"] = String("");
	d["projectile_explosion_trisected"] = false;
	d["projectile_key"] = String("");
	d["accel"] = 0.0;
	d["move_time_ms"] = 0.0;
	d["explosion_damage_min"] = 0.0;
	d["explosion_damage_max"] = 0.0;
	d["explosion_sound"] = String("");
	d["jitter"] = int64_t(0);
	d["seeking"] = false;
	d["reflect"] = false;
	d["booster_time_ms"] = 0.0;
	d["booster_accel"] = int64_t(0);
	d["booster_speed"] = int64_t(0);
	d["muzzle_effect_key"] = String("");
	d["muzzle_effect_forward_offset"] = 0.0;
	d["impact_keys"] = PackedStringArray();
	d["fizzle_key"] = String("");
	d["charges"] = int64_t(0);
	d["simultaneous"] = int64_t(1);
	d["fuse_ms"] = 0.0;
	d["explosion_box_size"] = Vector2();
	d["explosion_damage_ms"] = 0.0;
	d["bounce_restitution"] = 0.0;
	d["explosion_key"] = String("");
	d["bombs"] = int64_t(0);
	d["ammo"] = int64_t(0);
	d["ammo_multiplier"] = int64_t(0);
	d["incendiary"] = false;
	d["barbed"] = false;
	d["sticky"] = false;
	d["blasts"] = int64_t(0);
	d["air_blasts"] = int64_t(0);
	d["air_warps"] = int64_t(0);
	d["trisected"] = false;
	d["forms"] = Dictionary();
	d["blast_recoil_speed"] = 0.0;
	d["blast_side_recoil_speed"] = 0.0;
	d["blast_side_hop_speed"] = 0.0;
	d["blast_box_px"] = 0.0;
	d["blast_sound"] = String("");
	d["max_health"] = int64_t(0);
	d["armor"] = int64_t(0);
	d["knockback_resistance"] = 0.0;
	d["movement_speed"] = 0.0;
	d["jump_height"] = 0.0;
	d["air_jumps"] = int64_t(0);
	d["gravity_percent"] = 0.0;
	d["modifier_specs"] = Dictionary();
	d["applied_modifiers"] = Dictionary();
	d["modifier_base_values"] = Dictionary();
	return d;
}

// built once, never freed (no godot value may outlive the library at exit)
Dictionary *g_defaults = nullptr;
const Dictionary &defaults_table() {
	if (g_defaults == nullptr) g_defaults = new Dictionary(build_defaults());
	return *g_defaults;
}

// An item as the script reads its own properties
struct View {
	Object *obj = nullptr;
	Dictionary fields;

	Variant get(const String &name) const {
		if (fields.has(name)) return fields[name];
		return defaults_table().get(name, Variant());
	}
	bool dict(const char *name, Dictionary &r_out) const {
		const Variant value = get(name);
		if (!ipv::is_dict(value)) return false;
		r_out = value;
		return true;
	}
	// a number the script compares or formats (int or float)
	bool number(const char *name, double &r_out) const {
		const Variant value = get(name);
		if (!psv::is_number(value)) return false;
		r_out = double(value);
		return true;
	}
	// int(x) of a number property
	bool integer(const char *name, int64_t &r_out) const {
		const Variant value = get(name);
		if (!psv::is_number(value)) return false;
		r_out = int64_t(value);
		return true;
	}
};

bool view_of(const Variant &item, View &r_view) {
	if (item.get_type() == Variant::DICTIONARY) {
		r_view.fields = item;
		return true;
	}
	return false;
}

bool text_of(const Variant &value, String &r_out) {
	if (!psv::string_ok(value)) return false;
	r_out = psv::as_string(value);
	return true;
}

// String(raw) of each value `for raw in v` gives; false where the script stops
bool names_of(const Variant &v, std::vector<String> &r_names) {
	Array values;
	if (!ipv::iterate(v, values)) return false;
	r_names.clear();
	for (int64_t i = 0; i < values.size(); ++i) {
		String name;
		if (!text_of(values[i], name)) return false;
		r_names.push_back(name);
	}
	return true;
}

// String(spec.get("kind", "number")) == "flag": 1 flag, 0 not, -1 the script stops
int flag_kind(const Dictionary &spec) {
	String kind;
	if (!text_of(spec.get("kind", "number"), kind)) return -1;
	return kind == "flag" ? 1 : 0;
}

// ItemData.is_count_modifier: 1, 0, or -1 where the script stops
int count_modifier(const Dictionary &spec) {
	const int flag = flag_kind(spec);
	if (flag != 0) return flag < 0 ? -1 : 0;
	const Variant each = spec.get("count_each_rank", false);
	if (!psv::bool_ok(each)) return -1;
	if (bool(each)) return 1;
	std::vector<String> properties;
	if (!names_of(spec.get("properties", Array()), properties)) return -1;
	for (const String &name : properties) {
		if (find_in(COUNT_MODIFIER_PROPERTIES, name) >= 0) return 1;
	}
	return 0;
}

bool get_bool(const Dictionary &spec, const char *key, bool fallback, bool &r_out) {
	const Variant value = spec.get(key, fallback);
	if (!psv::bool_ok(value)) return false;
	r_out = bool(value);
	return true;
}

bool get_float(const Dictionary &spec, const char *key, double fallback, double &r_out) {
	const Variant value = spec.get(key, fallback);
	if (!psv::num_ok(value)) return false;
	r_out = psv::as_float(value);
	return true;
}

bool get_int(const Dictionary &spec, const char *key, int64_t fallback, int64_t &r_out) {
	const Variant value = spec.get(key, fallback);
	if (!psv::num_ok(value)) return false;
	r_out = psv::as_int(value);
	return true;
}

// _has_at_stock(property): the stock value (before modifiers) is set
int at_stock(const View &v, const Dictionary &base, const char *name) {
	const Variant value = base.get(name, v.get(name));
	if (value.get_type() == Variant::BOOL) return bool(value) ? 1 : 0;
	if (!psv::num_ok(value)) return -1;
	return std::fabs(psv::as_float(value)) > 0.0001 ? 1 : 0;
}

// _tooltip_properties_modified(properties): 1, 0, -1
template <size_t N>
int properties_modified(const Dictionary &applied, const Dictionary &specs, const char *const (&properties)[N]) {
	const Array keys = applied.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant spec_v = specs.get(keys[i], Dictionary());
		if (!ipv::is_dict(spec_v)) return -1;
		std::vector<String> names;
		if (!names_of(Dictionary(spec_v).get("properties", Array()), names)) return -1;
		for (const String &name : names) {
			if (find_in(properties, name) >= 0) return 1;
		}
	}
	return 0;
}

// _modifier_has_inline_tooltip_property(spec): 1, 0, -1
int inline_tooltip_property(const View &v, const Dictionary &base, const Dictionary &spec) {
	const int flag = flag_kind(spec);
	if (flag < 0) return -1;
	if (flag == 1) return 0;
	bool qualitative = false;
	if (!get_bool(spec, "qualitative", false, qualitative)) return -1;
	if (qualitative) return 0;
	std::vector<String> names;
	if (!names_of(spec.get("properties", Array()), names)) return -1;
	for (const String &name : names) {
		if (find_in(TOOLTIP_ROW_PROPERTIES, name) < 0) continue;
		const Variant stock = base.get(name, v.get(name));
		if (stock.get_type() == Variant::BOOL) {
			if (bool(stock)) return 1;
		} else {
			if (!psv::num_ok(stock)) return -1;
			if (std::fabs(psv::as_float(stock)) > 0.0001) return 1;
		}
	}
	return 0;
}

// _modifier_sort_rank(spec): 0..3, -1
int sort_rank(const Dictionary &spec) {
	std::vector<String> names;
	if (!names_of(spec.get("properties", Array()), names)) return -1;
	for (const String &name : names) {
		if (find_in(ACTION_SPEED_PROPERTIES, name) >= 0) return 0;
	}
	for (const String &name : names) {
		if (find_in(MOVEMENT_PROPERTIES, name) >= 0) return 0;
	}
	for (const String &name : names) {
		if (find_in(ARMOR_PROPERTIES, name) >= 0) return 1;
	}
	for (const String &name : names) {
		if (find_in(DAMAGE_PROPERTIES, name) >= 0) return 2;
	}
	return 3;
}

struct Line {
	int64_t rank = 0;
	String label;
	String text;
};

// the script's sort_custom comparison: rank, then the stated order, then the label
struct LineOrder {
	bool operator()(const Line &a, const Line &b) const {
		if (a.rank != b.rank) return a.rank < b.rank;
		const int64_t stated_a = find_in(MODIFIER_ORDER_OVERRIDE, a.label);
		const int64_t stated_b = find_in(MODIFIER_ORDER_OVERRIDE, b.label);
		const int64_t override_size = int64_t(sizeof(MODIFIER_ORDER_OVERRIDE) / sizeof(MODIFIER_ORDER_OVERRIDE[0]));
		const int64_t ka = stated_a < 0 ? override_size : stated_a;
		const int64_t kb = stated_b < 0 ? override_size : stated_b;
		if (ka != kb) return ka < kb;
		const String la = stated_a < 0 ? a.label : String();
		const String lb = stated_b < 0 ? b.label : String();
		return la < lb;
	}
};

// modifier_tooltip_lines; false where the script stops
bool modifier_lines(const View &v, PackedStringArray &r_lines) {
	Dictionary applied, specs, base;
	if (!v.dict("applied_modifiers", applied) || !v.dict("modifier_specs", specs) || !v.dict("modifier_base_values", base))
		return false;
	std::vector<Line> entries;
	const Array keys = applied.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant key = keys[i];
		const Variant spec_v = specs.get(key, Dictionary());
		if (!ipv::is_dict(spec_v)) return false;
		const Dictionary spec = spec_v;
		const int inline_property = inline_tooltip_property(v, base, spec);
		if (inline_property < 0) return false;
		if (inline_property == 1) continue;
		// String(spec.get("display", _title_from_key(String(key)))): the default first
		String key_text;
		if (!text_of(key, key_text)) return false;
		String label;
		if (!text_of(spec.get("display", ItemDataRules::title_from_key(key_text)), label)) return false;
		String text = label;
		int64_t lines = 1;
		const int flag = flag_kind(spec);
		if (flag < 0) return false;
		bool qualitative = false;
		if (flag == 0 && !get_bool(spec, "qualitative", false, qualitative)) return false;
		if (!(flag == 1 || qualitative)) {
			const Variant rank_v = applied[key];
			if (!psv::num_ok(rank_v)) return false;
			int64_t rank = psv::as_int(rank_v);
			const int count = count_modifier(spec);
			if (count < 0) return false;
			bool separate = false;
			if (count == 0 && !get_bool(spec, "separate_boosts", false, separate)) return false;
			if (count == 1 || separate) {
				lines = rank > 1 ? rank : 1;
				rank = 1;
			}
			double step = 1.0;
			if (!get_float(spec, "step", 1.0, step)) return false;
			const double amount = step * double(rank);
			String suffix;
			if (!text_of(spec.get("suffix", ""), suffix)) return false;
			bool percent = false;
			if (!get_bool(spec, "percent", false, percent)) return false;
			if (percent) {
				text = label + String(": +") + ItemDataRules::trim_number(amount * 100.0) + String("%");
			} else if (ipv::is_equal_approx(amount, std::round(amount))) {
				text = label + String(": +") + String::num_int64(ipv::roundi(amount)) + suffix;
			} else {
				text = label + String(": +") + ItemDataRules::trim_number(amount) + suffix;
			}
		}
		if (lines > 4096) return false;
		const int rank_of = sort_rank(spec);
		if (rank_of < 0) return false;
		for (int64_t roll = 0; roll < lines; ++roll) {
			Line line;
			line.rank = rank_of;
			line.label = label;
			line.text = text;
			entries.push_back(line);
		}
	}
	if (entries.size() > 1) {
		SortArray<Line, LineOrder, true> sorter;
		sorter.sort(entries.data(), int64_t(entries.size()));
	}
	r_lines = PackedStringArray();
	for (const Line &line : entries) r_lines.append(line.text);
	return true;
}

Dictionary tooltip_row(const String &text, bool modified) {
	Dictionary row;
	row["text"] = text;
	row["modified"] = modified;
	return row;
}

String fmt_int(int64_t n) { return String::num_int64(n); }

// tooltip_rows; false where the script stops
bool tooltip(const View &v, TypedArray<Dictionary> &rows) {
	Dictionary applied, specs, base;
	if (!v.dict("applied_modifiers", applied) || !v.dict("modifier_specs", specs) || !v.dict("modifier_base_values", base))
		return false;
	const Variant slot = v.get("slot_type");
	String label = "Main";
	if (slot.get_type() == Variant::INT && int64_t(slot) >= 0 && int64_t(slot) < 6) label = SLOT_LABELS[int64_t(slot)];
	rows.append(tooltip_row(String("Slot: ") + label, false));
	const Variant stat_lines = v.get("tooltip_stat_lines");
	if (stat_lines.get_type() != Variant::PACKED_STRING_ARRAY) return false;
	const PackedStringArray stated = stat_lines;
	if (!stated.is_empty()) {
		for (int64_t i = 0; i < stated.size(); ++i) rows.append(tooltip_row(stated[i], false));
		return true;
	}
	// modified flags, read lazily as the script does
	#define MODIFIED(...) ([&]() { static const char *const props_[] = { __VA_ARGS__ }; return properties_modified(applied, specs, props_); }())
	PackedStringArray mod_lines;
	const Variant family = v.get("melee_family");
	if (!psv::is_text(family)) return false;
	double dmin = 0, dmax = 0;
	if (String(family) == "quaestor") {
		if (!v.number("damage_min", dmin) || !v.number("damage_max", dmax)) return false;
		const int m1 = MODIFIED("damage_min", "damage_max");
		if (m1 < 0) return false;
		rows.append(tooltip_row(String("Damage: ") + fmt_int(int64_t(dmin)) + String(" - ") + fmt_int(int64_t(dmax)), m1 == 1));
		int64_t plinks = 0;
		if (!v.integer("plinks", plinks)) return false;
		const int m2 = MODIFIED("plinks");
		if (m2 < 0) return false;
		rows.append(tooltip_row(String("Plinks: ") + fmt_int(plinks), m2 == 1));
		if (!modifier_lines(v, mod_lines)) return false;
		for (int64_t i = 0; i < mod_lines.size(); ++i) rows.append(tooltip_row(mod_lines[i], true));
		return true;
	}
	double accel = 0, edmax = 0;
	if (!v.number("accel", accel)) return false;
	// is_rocket(): accel > 0.0 and explosion_damage_max > 0.0 and slot_type == SECOND
	bool rocket = false;
	if (accel > 0.0) {
		if (!v.number("explosion_damage_max", edmax)) return false;
		if (edmax > 0.0) {
			if (!psv::is_number(slot)) return false;
			rocket = double(slot) == double(SLOT_SECOND);
		}
	}
	if (rocket) {
		double edmin = 0;
		if (!v.number("damage_min", dmin) || !v.number("damage_max", dmax) || !v.number("explosion_damage_min", edmin)) return false;
		int m = MODIFIED("damage_min", "damage_max");
		if (m < 0) return false;
		rows.append(tooltip_row(String("Hit Damage: ") + fmt_int(int64_t(dmin)) + String(" - ") + fmt_int(int64_t(dmax)), m == 1));
		m = MODIFIED("explosion_damage_min", "explosion_damage_max");
		if (m < 0) return false;
		rows.append(tooltip_row(String("Explosion Damage: ") + fmt_int(int64_t(edmin)) + String(" - ") + fmt_int(int64_t(edmax)), m == 1));
		m = MODIFIED("accel");
		if (m < 0) return false;
		rows.append(tooltip_row(String("Acceleration: ") + fmt_int(int64_t(accel)), m == 1));
		int64_t shots = 0;
		if (!v.integer("shots", shots)) return false;
		m = MODIFIED("shots");
		if (m < 0) return false;
		// shots > 1 or _tooltip_properties_modified(["shots"]): the second
		// only when the first is false (it is the same call either way)
		if (shots > 1 || m == 1) rows.append(tooltip_row(String("Missiles: ") + fmt_int(shots), m == 1));
		if (!modifier_lines(v, mod_lines)) return false;
		for (int64_t i = 0; i < mod_lines.size(); ++i) rows.append(tooltip_row(mod_lines[i], true));
		return true;
	}
	int s = 0, m = 0;
	#define STOCK(name) ((s = at_stock(v, base, name)) < 0 ? false : true)
	#define ROW(text, ...) do { m = MODIFIED(__VA_ARGS__); if (m < 0) return false; rows.append(tooltip_row(text, m == 1)); } while (0)
	double f = 0;
	int64_t n = 0;
	if (!STOCK("damage_max")) return false;
	if (s == 1) {
		if (!v.number("damage_min", dmin) || !v.number("damage_max", dmax)) return false;
		ROW(String("Damage: ") + fmt_int(int64_t(dmin)) + String(" - ") + fmt_int(int64_t(dmax)), "damage_min", "damage_max");
	}
	if (!STOCK("spin_time_ms")) return false;
	if (s == 1) {
		if (!v.number("spin_time_ms", f)) return false;
		ROW(String("Spin Time: ") + fmt_int(int64_t(f)), "spin_time_ms");
	}
	if (!STOCK("speed")) return false;
	if (s == 1) {
		if (!v.number("speed", f)) return false;
		ROW(String("Speed: ") + fmt_int(int64_t(f)), "speed");
	}
	if (!v.number("move_time_ms", f)) return false;
	if (f > 0.0) ROW(String("Acceleration: ") + fmt_int(int64_t(accel)), "accel");
	if (!STOCK("lifetime_ms")) return false;
	if (s == 1) {
		if (!v.number("lifetime_ms", f)) return false;
		ROW(String("Lifetime: ") + fmt_int(int64_t(f)), "lifetime_ms");
	}
	if (!STOCK("range_px")) return false;
	if (s == 1) {
		if (!v.number("range_px", f)) return false;
		ROW(String("Range: ") + fmt_int(int64_t(f)), "range_px");
	}
	if (!STOCK("cycle_time_ms")) return false;
	if (s == 1) {
		if (!v.number("cycle_time_ms", f)) return false;
		ROW(String("Cycle Time: ") + fmt_int(int64_t(f)), "cycle_time_ms");
	}
	if (!v.integer("shots", n)) return false;
	if (n > 1) {
		if (!STOCK("shots")) return false;
		if (s == 1) ROW(String("Shots: ") + fmt_int(n), "shots");
	}
	struct Count {
		const char *name;
		const char *label;
	};
	static const Count counts[] = { { "blockers", "Blockers: " }, { "bounces", "Bounce: " }, { "bombs", "Bombs: " },
		{ "blasts", "Blasts: " }, { "air_blasts", "Air Blast: " } };
	for (const Count &c : counts) {
		if (!STOCK(c.name)) return false;
		if (s != 1) continue;
		if (!v.integer(c.name, n)) return false;
		m = 0;
		{
			const char *const props[] = { c.name };
			m = properties_modified(applied, specs, props);
		}
		if (m < 0) return false;
		rows.append(tooltip_row(String(c.label) + fmt_int(n), m == 1));
	}
	if (!STOCK("damage_bonus")) return false;
	if (s == 1) {
		if (!v.number("damage_bonus", f)) return false;
		ROW(String("Damage: ") + ItemDataRules::signed_percent(f), "damage_bonus");
	}
	if (!STOCK("armor")) return false;
	if (s == 1) {
		if (!v.integer("armor", n)) return false;
		ROW(String("Armor: ") + fmt_int(n), "armor");
	}
	if (!STOCK("movement_speed")) return false;
	if (s == 1) {
		if (!v.number("movement_speed", f)) return false;
		ROW(String("Movement Speed: ") + fmt_int(int64_t(f)), "movement_speed");
	}
	if (!STOCK("jump_height")) return false;
	if (s == 1) {
		if (!v.number("jump_height", f)) return false;
		ROW(String("Jump: ") + fmt_int(int64_t(f)), "jump_height");
	}
	if (!STOCK("air_jumps")) return false;
	if (s == 1) {
		if (!v.integer("air_jumps", n)) return false;
		ROW(String("Air Jumps: ") + fmt_int(n), "air_jumps");
	}
	if (!STOCK("gravity_percent")) return false;
	if (s == 1) {
		if (!v.number("gravity_percent", f)) return false;
		const int64_t g = ipv::roundi(f);
		ROW(String("Gravity: ") + (g >= 0 ? String("+") : String()) + fmt_int(g) + String("%"), "gravity_percent");
	}
	if (!STOCK("ammo_multiplier")) return false;
	if (s == 1) {
		if (!v.integer("ammo_multiplier", n)) return false;
		ROW(String("Ammo Multiplier: +") + fmt_int(n) + String("x"), "ammo_multiplier");
	}
	if (!STOCK("ammo")) return false;
	if (s == 1) {
		if (!v.integer("ammo", n)) return false;
		ROW(String("Max Ammo: ") + String(n > 0 ? "+" : "-") + fmt_int(n < 0 ? -n : n), "ammo");
	}
	if (!STOCK("critical_chance")) return false;
	if (s == 1) {
		if (!v.number("critical_chance", f)) return false;
		ROW(String("Base Crit Chance: ") + ItemDataRules::signed_percent(f), "critical_chance");
	}
	if (!STOCK("critical_damage")) return false;
	if (s == 1) {
		if (!v.number("critical_damage", f)) return false;
		ROW(String("Base Crit Damage: ") + String(f > 0.0 ? "+" : "-") + String::num(std::fabs(f), 1) + String("x"),
				"critical_damage");
	}
	#undef STOCK
	#undef ROW
	#undef MODIFIED
	if (!modifier_lines(v, mod_lines)) return false;
	for (int64_t i = 0; i < mod_lines.size(); ++i) rows.append(tooltip_row(mod_lines[i], true));
	return true;
}

} // namespace

Dictionary ItemDataRules::defaults() { return defaults_table().duplicate(true); }

Dictionary ItemDataRules::tables() {
	Dictionary slot_keys, slot_labels;
	for (int64_t i = 0; i < 6; ++i) {
		slot_keys[i] = SLOT_KEYS[i];
		slot_labels[i] = SLOT_LABELS[i];
	}
	Dictionary out;
	out["slot_keys"] = slot_keys;
	out["slot_labels"] = slot_labels;
	out["max_applied_modifiers"] = MAX_APPLIED_MODIFIERS;
	out["modifier_tier_prefix"] = as_array(MODIFIER_TIER_PREFIX);
	out["count_modifier_properties"] = as_array(COUNT_MODIFIER_PROPERTIES);
	out["tooltip_row_properties"] = as_array(TOOLTIP_ROW_PROPERTIES);
	out["action_speed_properties"] = as_array(ACTION_SPEED_PROPERTIES);
	out["movement_properties"] = as_array(MOVEMENT_PROPERTIES);
	out["armor_properties"] = as_array(ARMOR_PROPERTIES);
	out["damage_properties"] = as_array(DAMAGE_PROPERTIES);
	out["modifier_order_override"] = as_array(MODIFIER_ORDER_OVERRIDE);
	out["quick_shot_anim_speed_boost"] = QUICK_SHOT_ANIM_SPEED_BOOST;
	return out;
}

Variant ItemDataRules::with_modifiers(const Variant &item, const Dictionary &requested) {
	View v;
	if (!view_of(item, v)) return Variant();
	Dictionary specs;
	if (!v.dict("modifier_specs", specs)) return Variant();
	const Variant base_name_v = v.get("display_name");
	if (!psv::is_text(base_name_v)) return Variant();
	const String base_name = base_name_v;
	// the instance's properties as the modifiers change them
	Dictionary values, applied, base;
	auto current = [&](const String &name) { return values.has(name) ? values[name] : v.get(name); };
	int64_t carried = 0;
	const Array keys = requested.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		String key;
		if (!text_of(keys[i], key)) return Variant();
		if (!specs.has(key)) continue;
		const Variant spec_v = specs[key];
		if (!ipv::is_dict(spec_v)) return Variant();
		const Dictionary spec = spec_v;
		const int flag = flag_kind(spec);
		if (flag < 0) return Variant();
		const Variant wanted = requested[keys[i]];
		if (flag == 1) {
			if (!psv::bool_ok(wanted)) return Variant();
			if (!bool(wanted)) continue;
			if (carried + 1 > MAX_APPLIED_MODIFIERS) break;
			// _apply_flag_modifier
			Array raw;
			if (!ipv::iterate(spec.get("properties", Array()), raw)) return Variant();
			for (int64_t p = 0; p < raw.size(); ++p) {
				if (!psv::is_text(raw[p])) return Variant();
				const String name = raw[p];
				const Variant now = current(name);
				if (!base.has(name)) base[name] = now;
				// set(name, true). MEASURED (Godot 4.7.1): a typed member
				// converts it without an error (a float 1.0, an int 1) or keeps
				// its value (a String, a vector, a container); an unknown name
				// is ignored.
				switch (now.get_type()) {
					case Variant::BOOL:
						values[name] = true;
						break;
					case Variant::FLOAT:
						values[name] = 1.0;
						break;
					case Variant::INT:
						values[name] = int64_t(1);
						break;
					default:
						break;
				}
			}
			applied[key] = true;
			carried += 1;
			continue;
		}
		if (!psv::num_ok(wanted)) return Variant();
		int64_t max_rank = 1;
		if (!get_int(spec, "max_rank", 1, max_rank)) return Variant();
		int64_t rank = ipv::clampi(psv::as_int(wanted), 0, max_rank);
		if (rank <= 0) continue;
		const int count = count_modifier(spec);
		if (count < 0) return Variant();
		int64_t weight = count == 1 ? (rank > 1 ? rank : 1) : 1;
		if (carried + weight > MAX_APPLIED_MODIFIERS) {
			// a count field's steps are separate modifiers: the ones that fit stay
			if (count != 1 || carried >= MAX_APPLIED_MODIFIERS) break;
			rank = MAX_APPLIED_MODIFIERS - carried;
			weight = rank;
		}
		// _apply_numeric_modifier
		double step = 1.0;
		if (!get_float(spec, "step", 1.0, step)) return Variant();
		const double amount = step * double(rank);
		Array raw;
		if (!ipv::iterate(spec.get("properties", Array()), raw)) return Variant();
		for (int64_t p = 0; p < raw.size(); ++p) {
			if (!psv::is_text(raw[p])) return Variant();
			const String name = raw[p];
			const Variant now = current(name);
			if (!base.has(name)) base[name] = now;
			if (now.get_type() == Variant::INT) {
				values[name] = int64_t(uint64_t(int64_t(now)) + uint64_t(ipv::roundi(amount)));
			} else if (now.get_type() == Variant::FLOAT) {
				values[name] = double(now) + amount;
			}
		}
		applied[key] = rank;
		carried += weight;
	}
	Dictionary plan;
	plan["applied"] = applied;
	plan["base"] = base;
	plan["set"] = values;
	plan["display_name"] = carried > 0 ? String(MODIFIER_TIER_PREFIX[carried]) + String(" ") + base_name : base_name;
	return plan;
}

Variant ItemDataRules::modifier_count(const Variant &item) {
	View v;
	Dictionary applied, specs;
	if (!view_of(item, v) || !v.dict("applied_modifiers", applied) || !v.dict("modifier_specs", specs)) return Variant();
	int64_t total = 0;
	const Array keys = applied.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant spec_v = specs.get(keys[i], Dictionary());
		if (!ipv::is_dict(spec_v)) return Variant();
		const Variant rank_v = applied[keys[i]];
		if (!psv::num_ok(rank_v)) return Variant();
		const int count = count_modifier(spec_v);
		if (count < 0) return Variant();
		const int64_t rank = psv::as_int(rank_v);
		total += count == 1 ? (rank > 1 ? rank : 1) : 1;
	}
	return total;
}

Variant ItemDataRules::is_count_modifier(const Variant &spec) {
	if (!ipv::is_dict(spec)) return Variant();
	const int count = count_modifier(spec);
	if (count < 0) return Variant();
	return count == 1;
}

Variant ItemDataRules::modifier_weight(const Variant &spec, int64_t rank) {
	if (!ipv::is_dict(spec)) return Variant();
	const int count = count_modifier(spec);
	if (count < 0) return Variant();
	return count == 1 ? (rank > 1 ? rank : int64_t(1)) : int64_t(1);
}

Variant ItemDataRules::modifier_key(const Variant &item, const String &alias) {
	View v;
	Dictionary specs;
	if (!view_of(item, v) || !v.dict("modifier_specs", specs)) return Variant();
	const String wanted = normalize_key(alias);
	const Array keys = specs.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		String key;
		if (!text_of(keys[i], key)) return Variant();
		if (normalize_key(key) == wanted) return key;
		const Variant spec_v = specs[keys[i]];
		if (!ipv::is_dict(spec_v)) return Variant();
		const Dictionary spec = spec_v;
		String display;
		if (!text_of(spec.get("display", ""), display)) return Variant();
		if (normalize_key(display) == wanted) return key;
		Array extras;
		if (!ipv::iterate(spec.get("aliases", PackedStringArray()), extras)) return Variant();
		for (int64_t e = 0; e < extras.size(); ++e) {
			String extra;
			if (!text_of(extras[e], extra)) return Variant();
			if (normalize_key(extra) == wanted) return key;
		}
	}
	return String();
}

Variant ItemDataRules::modifier_names(const Variant &item) {
	View v;
	Dictionary specs;
	if (!view_of(item, v) || !v.dict("modifier_specs", specs)) return Variant();
	PackedStringArray names;
	const Array keys = specs.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant spec_v = specs[keys[i]];
		if (!ipv::is_dict(spec_v)) return Variant();
		String key;
		if (!text_of(keys[i], key)) return Variant();
		String display;
		if (!text_of(Dictionary(spec_v).get("display", title_from_key(key)), display)) return Variant();
		names.append(display);
	}
	names.sort();
	return names;
}

Variant ItemDataRules::modifier_input_to_rank(const Variant &item, const String &key, int64_t value) {
	View v;
	Dictionary specs;
	if (!view_of(item, v) || !v.dict("modifier_specs", specs)) return Variant();
	const Variant spec_v = specs.get(key, Dictionary());
	if (!ipv::is_dict(spec_v)) return Variant();
	const Dictionary spec = spec_v;
	int64_t maximum = 1;
	if (!get_int(spec, "max_rank", 1, maximum)) return Variant();
	String input;
	if (!text_of(spec.get("input", "rank"), input)) return Variant();
	if (input != "total") return ipv::clampi(value, 0, maximum);
	// var properties: Array = spec.get("properties", [])
	const Variant props_v = spec.get("properties", Array());
	if (!ipv::is_array(props_v) && !ipv::is_packed(props_v)) return Variant();
	const Array properties = props_v;
	if (properties.is_empty()) return ipv::clampi(value, 0, maximum);
	if (!psv::is_text(properties[0])) return Variant();
	const Variant stock = v.get(String(properties[0]));
	if (!psv::num_ok(stock)) return Variant();
	const double base_value = psv::as_float(stock);
	double step = 1.0;
	if (!get_float(spec, "step", 1.0, step)) return Variant();
	step = step > 0.000001 ? step : 0.000001;
	return ipv::clampi(ipv::roundi((double(value) - base_value) / step), 0, maximum);
}

Variant ItemDataRules::tooltip_rows(const Variant &item) {
	View v;
	if (!view_of(item, v)) return Variant();
	TypedArray<Dictionary> rows;
	if (!tooltip(v, rows)) return Variant();
	return rows;
}

Variant ItemDataRules::tooltip_lines(const Variant &item) {
	View v;
	if (!view_of(item, v)) return Variant();
	TypedArray<Dictionary> rows;
	if (!tooltip(v, rows)) return Variant();
	PackedStringArray lines;
	for (int64_t i = 0; i < rows.size(); ++i) lines.append(String(Dictionary(rows[i])["text"]));
	return lines;
}

Variant ItemDataRules::modifier_tooltip_lines(const Variant &item) {
	View v;
	if (!view_of(item, v)) return Variant();
	PackedStringArray lines;
	if (!modifier_lines(v, lines)) return Variant();
	return lines;
}

String ItemDataRules::trim_number(double value) {
	if (ipv::is_equal_approx(value, std::round(value))) return String::num_int64(ipv::roundi(value));
	String text = String::num(value, 3);
	while (text.ends_with("0")) text = text.substr(0, text.length() - 1);
	if (text.ends_with(".")) text = text.substr(0, text.length() - 1);
	return text;
}

String ItemDataRules::signed_percent(double fraction) {
	const double value = fraction * 100.0;
	const double magnitude = std::fabs(value);
	const String text = ipv::is_equal_approx(magnitude, std::round(magnitude)) ? String::num_int64(ipv::roundi(magnitude))
																				  : String::num(magnitude, 1);
	return String(value < 0.0 ? "-" : "+") + text + String("%");
}

String ItemDataRules::normalize_key(const String &value) {
	return value.strip_edges().to_lower().replace("-", "_").replace(" ", "_");
}

String ItemDataRules::title_from_key(const String &value) {
	const PackedStringArray words = value.replace("_", " ").split(" ", false);
	PackedStringArray out;
	for (int64_t i = 0; i < words.size(); ++i) out.append(words[i].capitalize());
	return String(" ").join(out);
}

void ItemDataRules::_bind_methods() {
	const char *cls = "ItemDataRules";
	ClassDB::bind_static_method(cls, D_METHOD("defaults"), &ItemDataRules::defaults);
	ClassDB::bind_static_method(cls, D_METHOD("tables"), &ItemDataRules::tables);
	ClassDB::bind_static_method(cls, D_METHOD("with_modifiers", "item", "requested"), &ItemDataRules::with_modifiers);
	ClassDB::bind_static_method(cls, D_METHOD("modifier_count", "item"), &ItemDataRules::modifier_count);
	ClassDB::bind_static_method(cls, D_METHOD("is_count_modifier", "spec"), &ItemDataRules::is_count_modifier);
	ClassDB::bind_static_method(cls, D_METHOD("modifier_weight", "spec", "rank"), &ItemDataRules::modifier_weight);
	ClassDB::bind_static_method(cls, D_METHOD("modifier_key", "item", "alias"), &ItemDataRules::modifier_key);
	ClassDB::bind_static_method(cls, D_METHOD("modifier_names", "item"), &ItemDataRules::modifier_names);
	ClassDB::bind_static_method(cls, D_METHOD("modifier_input_to_rank", "item", "key", "value"),
			&ItemDataRules::modifier_input_to_rank);
	ClassDB::bind_static_method(cls, D_METHOD("tooltip_rows", "item"), &ItemDataRules::tooltip_rows);
	ClassDB::bind_static_method(cls, D_METHOD("tooltip_lines", "item"), &ItemDataRules::tooltip_lines);
	ClassDB::bind_static_method(cls, D_METHOD("modifier_tooltip_lines", "item"), &ItemDataRules::modifier_tooltip_lines);
	ClassDB::bind_static_method(cls, D_METHOD("trim_number", "value"), &ItemDataRules::trim_number);
	ClassDB::bind_static_method(cls, D_METHOD("signed_percent", "fraction"), &ItemDataRules::signed_percent);
	ClassDB::bind_static_method(cls, D_METHOD("normalize_key", "value"), &ItemDataRules::normalize_key);
	ClassDB::bind_static_method(cls, D_METHOD("title_from_key", "value"), &ItemDataRules::title_from_key);
}
