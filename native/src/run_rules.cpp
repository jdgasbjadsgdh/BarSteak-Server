#include "run_rules.h"

#include <godot_cpp/core/class_db.hpp>

#include <limits>

using namespace godot;

namespace {

// WorldRunState's SC_RUNS, GRAVEYARD_RUNS, FOREST_RUNS
// (tools/run_rules_native_verify checks they still match)
const Array &sc_runs() {
	static const Array runs = Array::make("sc_run", "esc_run");
	return runs;
}
const Array &graveyard_runs() {
	static const Array runs = Array::make("egy_run", "gy_run");
	return runs;
}
const Array &forest_runs() {
	static const Array runs = Array::make("eff_run", "ff_run");
	return runs;
}

// room(role).flags, when the record exists (role "" is the cursor's room)
bool room_flags(const Dictionary &rooms, const String &role, const String &current, Dictionary &r_flags) {
	const String key = role.is_empty() ? current : role;
	if (!rooms.has(key)) return false;
	r_flags = Dictionary(rooms[key])["flags"];
	return true;
}

// GDScript `x == "text"` without an error (null, String, StringName)
bool eq_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::NIL || t == Variant::STRING || t == Variant::STRING_NAME;
}
// GDScript String(x) without an error
bool str_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME || t == Variant::NODE_PATH;
}

// GDScript float(x) / int(x) without an error (MEASURED, Godot 4.7.1)
bool num_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::INT || t == Variant::FLOAT || t == Variant::BOOL || t == Variant::STRING || t == Variant::STRING_NAME;
}
// as GDScript converts: a StringName through String (int(&"7") is 7)
double as_float(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME ? String(v).to_float() : double(v);
}
int64_t as_int(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME ? String(v).to_int() : int64_t(v);
}

constexpr double MP = 512.0; // WorldRoom.MP

} // namespace

Variant RunRules::boundary_rect(const Dictionary &props) {
	const Variant x = props.get("xmp", 0), y = props.get("ymp", 0), w = props.get("wmp", 0), h = props.get("hmp", 0);
	if (!num_ok(x) || !num_ok(y) || !num_ok(w) || !num_ok(h)) return Variant();
	// Vector2(float(...), float(...)) / WorldRoom.MP: real_t components, as the script's
	const Rect2 rect(Vector2(as_float(x), as_float(y)) / real_t(MP), Vector2(as_float(w), as_float(h)) / real_t(MP));
	const Variant vid_value = props.get("vid", "");
	if (!str_ok(vid_value)) return Variant();
	const String vid = String(vid_value).to_lower();
	if (!(vid.contains("door") || vid.contains("gate"))) return rect;
	const double half = double(rect.size.x) * 0.5;
	const Variant facing = props.get("facing", 0);
	if (!num_ok(facing)) return Variant();
	const bool left = as_int(facing) == 180 || vid.contains("prev");
	return Rect2(Vector2(left ? double(rect.position.x) : double(rect.position.x) + half, rect.position.y), Vector2(half, rect.size.y));
}

int64_t RunRules::allows(const String &map_id, const Dictionary &progress, const Dictionary &activated, const Dictionary &defeated,
		const Array &roles, const String &current, const Dictionary &rooms, const Dictionary &link, const String &role) {
	const Variant destination = link.get("destination", Variant());
	if (sc_runs().has(map_id)) {
		const Dictionary sc = progress.get("sc", Dictionary());
		if (bool(sc.get("boss_due", false)) && !Array::make("boss", "home", "lobby").has(destination)) return REFUSED;
		if (!eq_ok(destination)) return SCRIPT_ERROR;
		if (destination == Variant("boss")) {
			const Variant generators = sc.get("generators", Array());
			if (generators.get_type() == Variant::ARRAY) return Array(generators).size() == 4 ? ALLOWED : REFUSED;
			if (generators.get_type() == Variant::DICTIONARY) return Dictionary(generators).size() == 4 ? ALLOWED : REFUSED;
			return SCRIPT_ERROR;
		}
		if (!eq_ok(link.get("requires", Variant()))) return SCRIPT_ERROR;
		if (link.get("requires", Variant()) == Variant("mid_cleared")) {
			Dictionary flags;
			if (!room_flags(rooms, role, current, flags)) return NEEDS_ROOM;
			return bool(flags.get("mid_cleared", false)) ? ALLOWED : REFUSED;
		}
	}
	if (graveyard_runs().has(map_id)) {
		const Variant requirement = link.get("requires", Variant());
		if (requirement.get_type() != Variant::NIL && !str_ok(requirement)) return SCRIPT_ERROR;
		const String required = requirement.get_type() == Variant::NIL ? String() : String(requirement);
		if (activated.has(required) && !bool(activated[required])) return REFUSED;
		const bool boss_open = bool(activated.get("green", Variant())) && bool(activated.get("purple", Variant())) && bool(activated.get("yellow", Variant()));
		if (required != "boss" && !eq_ok(destination)) return SCRIPT_ERROR;
		if ((required == "boss" || destination == Variant("boss")) && !boss_open) return REFUSED;
		if (required == "mid" && !bool(progress.get("mid_defeated", false))) return REFUSED;
		return ALLOWED;
	}
	const Variant trigger = link.get("trigger", link.get("interaction", ""));
	if (!eq_ok(trigger)) return SCRIPT_ERROR;
	if (trigger == Variant("disabled")) return REFUSED;
	// USER-STATED (2026-10-21): no going back into the Fire Forest midboss room
	if (forest_runs().has(map_id)) {
		const Variant to = link.get("destination", "");
		if (!str_ok(to)) return SCRIPT_ERROR;
		if (String(to) == "mid" && roles.find(role.is_empty() ? current : role) > roles.find("mid")) return REFUSED;
	}
	const Variant required = link.get("requires", Variant());
	if (required.get_type() == Variant::NIL) return ALLOWED;
	if (required.get_type() == Variant::BOOL) return !bool(required) ? ALLOWED : REFUSED;
	if (required.get_type() == Variant::STRING && String(required).is_empty()) return ALLOWED;
	const Array requirements = required.get_type() == Variant::ARRAY ? Array(required) : Array::make(required);
	for (int64_t i = 0; i < requirements.size(); ++i) {
		if (!str_ok(requirements[i])) return SCRIPT_ERROR;
		const String key = requirements[i];
		bool passed = false;
		if (key.begins_with("encounter:")) {
			passed = defeated.has(key.get_slice(":", 1));
			if (!passed) {
				Dictionary flags;
				if (!room_flags(rooms, role, current, flags)) return NEEDS_ROOM;
				passed = bool(flags.get(key, false));
			}
		} else if (key.ends_with("_defeated") || key.ends_with("_cleared")) {
			passed = defeated.has(key.left(key.rfind("_")));
		} else {
			Dictionary flags;
			if (!room_flags(rooms, role, current, flags)) return NEEDS_ROOM;
			passed = bool(flags.get(key, false));
		}
		if (!passed) return REFUSED;
	}
	return ALLOWED;
}

Array RunRules::families() { return Array::make(sc_runs(), graveyard_runs(), forest_runs()); }

Variant RunRules::generated_plan(const Dictionary &descriptor, int64_t seed) {
	const Variant roles_value = descriptor.get("roles", Variant());
	if (roles_value.get_type() != Variant::ARRAY) return Variant();
	const Array roles = roles_value;
	Dictionary rooms;
	for (int64_t i = 0; i < roles.size(); ++i) rooms[roles[i]] = roles[i];
	Dictionary plan;
	plan["seed"] = seed;
	plan["roles"] = roles;
	plan["rooms"] = rooms;
	plan["typed_route"] = descriptor.get("typed_route", Variant());
	plan["procedural"] = true;
	return plan;
}

Variant RunRules::basket_plan(const Dictionary &manifest, int64_t seed, const Callable &role_hash) {
	const Variant roles_value = manifest.get("roles", Variant());
	const Variant baskets_value = manifest.get("baskets", Variant());
	if (roles_value.get_type() != Variant::ARRAY || baskets_value.get_type() != Variant::DICTIONARY) return Variant();
	const Array roles = roles_value;
	const Dictionary baskets = baskets_value;
	Dictionary rooms;
	for (int64_t i = 0; i < roles.size(); ++i) {
		const Variant &role = roles[i];
		const Variant value = baskets.get(role, Array());
		if (value.get_type() != Variant::ARRAY) return Variant();
		const Array basket = value;
		if (basket.is_empty()) continue;
		if (!str_ok(role)) return Variant();
		// GDScript's hash([seed, role]) chooses each role independently
		// (USER-STATED 2026-10-21). The caller supplies that exact hash.
		const Variant hash = role_hash.call(seed, String(role));
		if (hash.get_type() != Variant::INT) return Variant();
		const int64_t remainder = int64_t(hash) % basket.size();
		rooms[role] = basket[remainder >= 0 ? remainder : remainder + basket.size()];
	}
	Dictionary plan;
	plan["roles"] = roles;
	plan["rooms"] = rooms;
	plan["seed"] = seed;
	plan["basket"] = true;
	return plan;
}

Variant RunRules::compiled_plan(const Dictionary &manifest, int64_t seed, const Callable &role_hash) {
	const Variant plans_value = manifest.get("plans", Variant());
	if (plans_value.get_type() != Variant::ARRAY) return Variant();
	const Array plans = plans_value;
	if (plans.is_empty()) return Variant();
	const int64_t remainder = seed % plans.size();
	const int64_t index = remainder >= 0 ? remainder : remainder + plans.size();
	Variant plan = plans[index];
	if (plan.get_type() != Variant::DICTIONARY) return Variant();
	if (manifest.has("baskets")) plan = basket_plan(manifest, seed, role_hash);
	if (plan.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary out;
	out["index"] = index;
	out["plan"] = plan;
	return out;
}

Variant RunRules::graveyard_policy(const Dictionary &descriptor, const Dictionary &compiled) {
	if (!compiled.has("egy_policy")) return descriptor;
	const Variant base_templates = compiled.get("dynamic_templates", Dictionary());
	const Variant new_templates = descriptor.get("dynamic_templates", Dictionary());
	if (base_templates.get_type() != Variant::DICTIONARY || new_templates.get_type() != Variant::DICTIONARY) return Variant();
	Dictionary out = descriptor.duplicate();
	out["egy_policy"] = compiled["egy_policy"];
	Dictionary templates = Dictionary(base_templates).duplicate();
	templates.merge(new_templates, true);
	out["dynamic_templates"] = templates;
	return out;
}

Variant RunRules::entry_feet(const Dictionary &recipe, const String &entry) {
	const Variant entries_value = recipe.get("entries", recipe.get("anchors", Dictionary()));
	// GDScript evaluates recipe.spawn even when the requested entry exists.
	if (!recipe.has("spawn") || entries_value.get_type() != Variant::DICTIONARY) return Variant();
	const Dictionary entries = entries_value;
	Variant point = entries.get(entry, entries.get("default", recipe["spawn"]));
	if (point.get_type() == Variant::DICTIONARY) {
		const Dictionary position = point;
		point = position.get("spawn", position.get("position", position.get("pos", Variant())));
	}
	const Array coords = point.get_type() == Variant::ARRAY ? Array(point) : Array();
	if (coords.size() != 2) {
		const real_t infinity = std::numeric_limits<real_t>::infinity();
		return Vector2(infinity, infinity);
	}
	const Variant meta_value = recipe.get("metadata", Variant());
	if (meta_value.get_type() != Variant::DICTIONARY) return Variant();
	const Variant footprint_value = Dictionary(meta_value).get("spawn_footprint_mp", Array::make(10240, 20480));
	if (footprint_value.get_type() != Variant::ARRAY) return Variant();
	const Array footprint = footprint_value;
	if (footprint.size() < 2 || !num_ok(coords[0]) || !num_ok(coords[1]) || !num_ok(footprint[0]) || !num_ok(footprint[1])) return Variant();
	// Source anchors are top-left in native mPixels, while Godot uses feet.
	return Vector2(as_float(coords[0]) + as_float(footprint[0]) * 0.5,
			as_float(coords[1]) + as_float(footprint[1])) / real_t(MP);
}

void RunRules::_bind_methods() {
	ClassDB::bind_static_method("RunRules", D_METHOD("generated_plan", "descriptor", "seed"), &RunRules::generated_plan);
	ClassDB::bind_static_method("RunRules", D_METHOD("compiled_plan", "manifest", "seed", "role_hash"), &RunRules::compiled_plan);
	ClassDB::bind_static_method("RunRules", D_METHOD("basket_plan", "manifest", "seed", "role_hash"), &RunRules::basket_plan);
	ClassDB::bind_static_method("RunRules", D_METHOD("graveyard_policy", "descriptor", "compiled"), &RunRules::graveyard_policy);
	ClassDB::bind_static_method("RunRules", D_METHOD("entry_feet", "recipe", "entry"), &RunRules::entry_feet);
	ClassDB::bind_static_method("RunRules", D_METHOD("allows", "map_id", "progress", "activated", "defeated", "roles", "current", "rooms", "link", "role"), &RunRules::allows);
	ClassDB::bind_static_method("RunRules", D_METHOD("families"), &RunRules::families);
	ClassDB::bind_static_method("RunRules", D_METHOD("boundary_rect", "props"), &RunRules::boundary_rect);
}
