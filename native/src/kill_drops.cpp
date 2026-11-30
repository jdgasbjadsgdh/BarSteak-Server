#include "kill_drops.h"

#include "extra_shells.h"
#include "retail_item_codec.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>

using namespace godot;

// research/docs/KILL_DROPS_2026-11-21.md has the measurement. Kill matching:
// research/tools/efb_retail/measure_elite_drops.py's (a single-item CreateLoot
// 320 px / -150..750 ms from a kill), over the friend's 2026-11-15..18
// recordings and the older SBPE captures; 20261118-002017 is our own server
// (research/docs/ETL_RETAIL_MECHANICS_2026-11-21.md) and is left out -- every
// bramble drop in the captures is in it.

namespace {

int64_t as_int(const Variant &v) {
	switch (v.get_type()) {
		case Variant::INT: return int64_t(v);
		case Variant::FLOAT: return int64_t(double(v));
		case Variant::BOOL: return bool(v) ? 1 : 0;
		default: return 0;
	}
}

// MEASURED: species killed in the recordings that never dropped, though
// their props mark them as neither NOLEECH nor a shot: city.barricade 0 of
// 66 (EVQ 57, normal VQ 9; EVQ's 0.097), no single drop and no bundle beside
// any. (Not the goblin hives: each leaves a two-item bundle, 5 of 5 in FF,
// 10 of 10 in EFF_CAPTURE_FINDINGS.md, which single-drop matching misses.)
const char *const MEASURED_NEVER[] = { "city.barricade" };

// USER-STATED 2026-11-21: "The enemies in the mazes in sc cannot drop
// items." The Cathedral's maze (scmid03, the reference's "迷宫") holds only
// sentries: each sc.tshooter makes an sc.tshot and makes another 5-6 s after
// it is lost (fullrun_sc_mech.cpp tshooter_child), so they never run out.
// No live Cathedral floor was recorded, so the rule is the user's.
const char *const USER_NEVER[] = { "sc.tshot" };

} // namespace

String KillDrops::no_drop_reason(const Dictionary &props) {
	// MEASURED: NOLEECH objects never drop. Retail kills (no drop matched to
	// them that another kill beside them does not explain better): Lab
	// brambles (the "spikes", lab.brambled) 0 of 8,060 (ETL 7,266, normal TL
	// 794) -- the drops that fell near them lay a median 179 px away, where a
	// kill's own drop lies 36 px from its feet; Lab risers 0 of 3; the
	// Graveyard's force-field
	// generators (hulk.fgen) 0 of 34; the Fire Forest's bomb-crawler bombs
	// and yellow-jumper balls 0 of 125 (3 drops matched, each beside a
	// goblin's kill). The Cathedral's wraiths (sc.wraith: the ghosts the
	// corridor walls send across forever, USER-STATED "cannot drop stuff, and
	// they also cannot be leeched") and drop walls carry NOLEECH in the
	// Cathedral's recorded templates (sc_reference.zip maps/sc_run
	// dynamic-templates.json), so the client does not leech them either.
	if (bool(props.get("noleech", false))) return "noleech";
	// MEASURED: a shot -- an object a shield destroys (REMOVETYPE bit 2,
	// research/docs/NET_SMOOTHNESS.md) -- never drops. The Frozen Blight's
	// thrown axes and snowballs (ice.maxe, ice.throwball, removetype 3):
	// normal FB 0 of 45; Elite 341 kills, 17 drops with no other kill beside
	// them but late and far (median 349 ms / 115 px; a kill's own: 183 ms /
	// 41 px), what kills the recorder missed leave, against ~177 at EFB's
	// 0.52. The Fungus Cave's energy globes (cave.energyglobe, 7): 1 of 168
	// (EFC's 0.139 would give 23). The Lab's leaves (lab.leaf, 7): 1 of 4.
	if (as_int(props.get("removetype", 0)) & 2) return "shot";
	const String vid = props.get("vid", "");
	for (const char *v : MEASURED_NEVER) {
		if (vid == v) return "species";
	}
	for (const char *v : USER_NEVER) {
		if (vid == v) return "user";
	}
	return "";
}

bool KillDrops::can_drop(const Dictionary &props) {
	return no_drop_reason(props).is_empty();
}

namespace {

// MEASURED (research/tools/kill_drops, retail sessions only), drops a kill:
// - forest.gobling (the Goblin Mother's spawn, boss room and floors): EFF 30
//   of 189 (boss room 27/153), normal FF 10 of 61 (boss room 10/51); pooled
//   40/250 = 0.16, every one health, ammo or EC (none a stat boost); the
//   runs' own enemies 0.45 (EFF) / 0.36 (FF), the rate a gobling rolled.
// - cave.smallslime (a slime's split): EFC 7 of 1,173, normal FC 1 of 57;
//   pooled 8/1,230 = 0.0065 (the runs' enemies 0.235 / 0.20, which they
//   rolled).
struct Species {
	const char *vid;
	double chance;
	bool supplies_only;
};
const Species SPECIES[] = {
	{ "forest.gobling", 0.16, true },
	{ "cave.smallslime", 0.0065, false },
};

const Species *species_of(const String &vid) {
	for (const Species &s : SPECIES) {
		if (vid == s.vid) return &s;
	}
	return nullptr;
}

} // namespace

double KillDrops::species_chance(const String &vid, double fallback) {
	const Species *s = species_of(vid);
	return s != nullptr ? s->chance : fallback;
}

Dictionary KillDrops::species_mix(const String &vid, const Dictionary &mix) {
	const Species *s = species_of(vid);
	if (s == nullptr || !s->supplies_only) return mix;
	// MissionDrops' mix keys: "health", "ammo", "ec1".."ec25", "boost:<stat>"
	Dictionary out;
	const Array keys = mix.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		const String key = keys[i];
		if (key == "health" || key == "ammo" || key.begins_with("ec")) out[keys[i]] = mix[keys[i]];
	}
	return out.is_empty() ? mix : out;
}

// USER-STATED 2026-11-21 (relayed): "regular missions can only drop
// experimental items, not prototypes" -- a Prototype is an item with four
// modifiers, an Experimental one three (ItemData.MODIFIER_TIER_PREFIX; the
// client's enum Rank). MEASURED, the normal runs' own chests agree: no gear
// with four in any normal recording (research/docs/KILL_DROPS_2026-11-21.md,
// loot_ranks.py), and the wiki's loot tiers give a normal boss 2-3 and normal
// exotics 0-3. The rule bites on the normal Cathedral (sc_run and its
// Patriarch, Bonesaw and Hive), whose chests rolled 0-4 ("stock to
// prototype", WIKI for the retail Cathedral, which had no Elite one; ours
// has, and it alone drops Prototypes).
int64_t KillDrops::max_modifiers(bool elite_mission) {
	return elite_mission ? 4 : 3;
}

namespace {

double draw(const Ref<RandomNumberGenerator> &rng) {
	return rng.is_valid() ? double(rng->randf()) : UtilityFunctions::randf();
}

Variant choose(const Dictionary &weights, const Ref<RandomNumberGenerator> &rng) {
	const Array keys = weights.keys();
	double total = 0.0;
	for (int64_t i = 0; i < keys.size(); ++i) total += double(weights[keys[i]]);
	double roll = draw(rng) * total;
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant &key = keys[i];
		roll -= double(weights[key]);
		if (roll < 0.0) return key;
	}
	return keys.back();
}

} // namespace

String KillDrops::mission_family(const String &map_id, const Dictionary &tables) {
	const Dictionary families = tables["families"];
	const String base = map_id.get_slice("@", 0);
	if (families.has(base)) return families[base];
	return families.get(base.get_slice("_", 0), String());
}

double KillDrops::mission_chance(const String &family, const String &vid, const Dictionary &tables) {
	const Dictionary rates = tables["species_chance"];
	const Dictionary families = tables["species_family"];
	if (rates.has(vid) && String(families.get(vid.get_slice(".", 0), String())) == family) return rates[vid];
	const Dictionary profiles = tables["profiles"];
	const Dictionary profile = profiles[family];
	return profile["chance"];
}

Dictionary KillDrops::pickup_spec(const String &what, int64_t tier, const Dictionary &tables) {
	const Array kinds = tables["kinds"];
	const Dictionary ec = tables["ec"];
	Dictionary spec;
	if (what == "health") {
		spec["kind"] = kinds[0];
	} else if (what == "ammo") {
		spec["kind"] = kinds[1];
	} else if (ec.has(what)) {
		spec["kind"] = kinds[2];
		spec["amount"] = int64_t(ec[what]);
	} else {
		spec["kind"] = kinds[3];
		spec["key"] = what.trim_prefix("boost:");
		spec["tier"] = tier;
	}
	return spec;
}

Array KillDrops::roll_mission(const String &map_id, const Ref<RandomNumberGenerator> &rng,
		const String &vid, const Dictionary &tables) {
	return roll_mission_with(map_id, [&rng]() { return draw(rng); }, vid, tables);
}

Array KillDrops::roll_mission_with(const String &map_id, const std::function<double()> &next, const String &vid, const Dictionary &tables) {
	Array drops;
	const String family = mission_family(map_id, tables);
	if (family.is_empty()) return drops;
	const Dictionary overrides = tables["map_profiles"];
	const Variant own = overrides.get(map_id.get_slice("@", 0), Variant());
	const Dictionary profiles = tables["profiles"];
	const Dictionary profile = own.get_type() == Variant::NIL ? Dictionary(profiles[family]) : Dictionary(own);
	// a weighted key (choose) on `next`
	auto pick = [&next](const Dictionary &weights) -> Variant {
		const Array keys = weights.keys();
		double total = 0.0;
		for (int64_t i = 0; i < keys.size(); ++i) total += double(weights[keys[i]]);
		double roll = next() * total;
		for (int64_t i = 0; i < keys.size(); ++i) {
			roll -= double(weights[keys[i]]);
			if (roll < 0.0) return keys[i];
		}
		return keys.back();
	};
	// Preserve the draw order: the currency roll always comes first, even
	// on maps where its chance is zero.
	if (next() < double(profile.get("uc", 0.0))) {
		const Array kinds = tables["kinds"];
		Dictionary uc;
		uc["kind"] = kinds[4];
		uc["amount"] = int64_t(pick(tables["uc_mix"]));
		drops.push_back(uc);
	}
	double odds;
	if (own.get_type() == Variant::NIL) {
		odds = mission_chance(family, vid, tables);
	} else {
		const Dictionary species = profile["species"];
		odds = species.get(vid, profile["chance"]);
	}
	Dictionary mix = profile["mix"];
	if (!vid.is_empty()) {
		odds = species_chance(vid, odds);
		mix = species_mix(vid, mix);
	}
	if (next() >= odds) return drops;
	drops.push_back(pickup_spec(String(pick(mix)), profile["tier"], tables));
	return drops;
}

namespace {

int64_t roll_limit(const Dictionary &spec) {
	return std::max(int64_t(1), int64_t(spec.get("roll_max_rank", spec.get("max_rank", int64_t(1)))));
}

int64_t standard_mod_count(int64_t tier, const Ref<RandomNumberGenerator> &rng,
		const String &family, int64_t cap, const Dictionary &chances) {
	if (family == "sc") return rng->randi_range(0, cap);
	return std::min(cap, std::max(int64_t(0), tier - 1) + int64_t(draw(rng) < double(chances.get(tier, 0.33))));
}

int64_t exotic_mod_count(const Array &weights, bool elite, const Ref<RandomNumberGenerator> &rng) {
	double total = 0.0;
	for (int64_t i = 0; i < weights.size(); ++i) total += double(weights[i]);
	double roll = draw(rng) * total;
	const int64_t lower = elite ? 1 : 0;
	for (int64_t i = 0; i < weights.size(); ++i) {
		roll -= double(weights[i]);
		if (roll < 0.0) return i + lower;
	}
	return weights.size() - 1 + lower;
}

bool append_item(Array &out, const Variant &item, const char *field = "gear") {
	if (item.get_type() == Variant::NIL || (item.get_type() == Variant::OBJECT && !item.booleanize())) return false;
	Dictionary spec;
	spec[field] = item;
	out.push_back(spec);
	return true;
}

Variant roll_exotic(const String &id, const Ref<RandomNumberGenerator> &rng,
		const Dictionary &rules, const KillDrops::ChestFactory &factory) {
	if (bool(rules["prototype"])) return factory.roll_prototype(id, rng);
	const String family = rules["family"];
	const int64_t cap = rules["modifier_cap"];
	const int64_t count = family == "sc" ? rng->randi_range(0, cap) :
			std::min(cap, exotic_mod_count(rules["exotic_rolls"], rules["elite"], rng));
	return factory.roll_gear(id, rng, count);
}

void add_exotic(Array &out, const Dictionary &pool, const Ref<RandomNumberGenerator> &rng,
		const Dictionary &rules, const KillDrops::ChestFactory &factory) {
	for (int attempt = 0; attempt < 4; ++attempt) {
		const Variant pick = choose(pool, rng);
		if (pick.get_type() == Variant::INT) {
			const int64_t count = bool(rules["prototype"]) ? int64_t(rules["max_modifiers"]) :
					std::min(int64_t(rules["modifier_cap"]), exotic_mod_count(rules["exotic_rolls"], rules["elite"], rng));
			const int64_t seed = rng->randi();
			append_item(out, ExtraShells::chest_item(int64_t(pick), count, seed), "native");
			return;
		}
		const Variant item = roll_exotic(pick, rng, rules, factory);
		if (append_item(out, item)) return;
	}
}

void add_standard(Array &out, const Ref<RandomNumberGenerator> &rng,
		const Dictionary &rules, const KillDrops::ChestFactory &factory) {
	const Array pool = rules["standard_pool"];
	const bool prototype = rules["prototype"];
	const int64_t loot = rules["loot_tier"];
	const int64_t cap = rules["modifier_cap"];
	const String family = rules["family"];
	const Dictionary chances = rules["upper_roll"];
	if (bool(rules["extra_shell_gear"])) {
		const Array extra = ExtraShells::chest_lines(rules["gear_tier"]);
		const int64_t pick = rng->randi_range(0, pool.size() + extra.size() - 1);
		if (pick >= pool.size()) {
			const int64_t count = prototype ? int64_t(rules["max_modifiers"]) : standard_mod_count(loot, rng, family, cap, chances);
			const int64_t seed = rng->randi();
			append_item(out, ExtraShells::chest_item(extra[pick - pool.size()], count, seed), "native");
			return;
		}
	}
	for (int attempt = 0; attempt < 4; ++attempt) {
		const String id = pool[rng->randi_range(0, pool.size() - 1)];
		const Variant item = prototype ? factory.roll_prototype(id, rng)
									   : factory.roll_gear(id, rng, standard_mod_count(loot, rng, family, cap, chances));
		if (append_item(out, item)) return;
	}
}

} // namespace

void KillDrops::add_standard_with(Array out, const Ref<RandomNumberGenerator> &rng, const Dictionary &rules, const ChestFactory &factory) {
	add_standard(out, rng, rules, factory);
}

Dictionary KillDrops::roll_gear_modifiers(const Dictionary &specs, const Array &count_properties,
		const Ref<RandomNumberGenerator> &rng, int64_t count, bool prototype, double upper_roll) {
	const Array keys = specs.keys();
	Array candidates;
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary spec = specs[keys[i]];
		if (!bool(spec.get("command_only", false))) candidates.push_back(keys[i]);
	}
	Dictionary modifiers;
	if (candidates.is_empty()) return modifiers;
	if (!prototype && count < 0) count = 3 + int64_t(draw(rng) < upper_roll);
	for (int64_t i = 0; i < count; ++i) {
		Array open;
		for (int64_t j = 0; j < candidates.size(); ++j) {
			const Variant &key = candidates[j];
			const Dictionary spec = specs[key];
			const Variant have = modifiers.get(key, int64_t(0));
			const bool flag = String(spec.get("kind", "number")) == "flag";
			const bool count_modifier = RetailItemCodec::is_count_modifier(spec, count_properties);
			const bool stacks = count_modifier || (!prototype && !flag && bool(spec.get("separate_boosts", false)));
			if (stacks ? int64_t(have) < roll_limit(spec) : !bool(have)) open.push_back(key);
		}
		if (open.is_empty()) break;
		const Variant key = open[rng->randi_range(0, open.size() - 1)];
		const Dictionary spec = specs[key];
		if (String(spec.get("kind", "number")) == "flag") {
			modifiers[key] = true;
		} else if (bool(spec.get("separate_boosts", false)) || RetailItemCodec::is_count_modifier(spec, count_properties)) {
			modifiers[key] = int64_t(modifiers.get(key, int64_t(0))) + 1;
		} else {
			modifiers[key] = roll_limit(spec);
		}
	}
	return modifiers;
}

void KillDrops::shuffle_specs(Array specs, const Ref<RandomNumberGenerator> &rng) {
	for (int64_t i = specs.size() - 1; i > 0; --i) {
		const int64_t other = rng->randi_range(0, i);
		const Variant swap = specs[i];
		specs[i] = specs[other];
		specs[other] = swap;
	}
}

Array KillDrops::roll_chest_keys(const Dictionary &weights, const Array &count,
		const Ref<RandomNumberGenerator> &rng, int64_t kind) {
	Array out;
	const int64_t pieces = rng->randi_range(count[0], count[1]);
	for (int64_t i = 0; i < pieces; ++i) {
		Dictionary spec;
		spec["kind"] = kind;
		spec["zone"] = int64_t(choose(weights, rng));
		out.push_back(spec);
	}
	return out;
}

Array KillDrops::roll_chest_contents(const Ref<RandomNumberGenerator> &rng, const Dictionary &rules,
		const Dictionary &drop_tables, const Dictionary &gear) {
	// the script's own makers (mission_chests.gd roll_prototype, roll_gear, _inferior_only)
	const Callable prototype = gear["roll_prototype"], roll = gear["roll_gear"], inferior = gear["inferior_only"];
	ChestFactory factory;
	factory.roll_prototype = [prototype](const String &id, const Ref<RandomNumberGenerator> &r) { return prototype.call(id, r); };
	factory.roll_gear = [roll](const String &id, const Ref<RandomNumberGenerator> &r, int64_t count) { return roll.call(id, r, count); };
	factory.inferior_only = [inferior](Array out, const Ref<RandomNumberGenerator> &r) { inferior.call(out, r); };
	return roll_chest_contents_with(rng, rules, drop_tables, factory);
}

Array KillDrops::roll_chest_contents_with(const Ref<RandomNumberGenerator> &rng, const Dictionary &rules,
		const Dictionary &drop_tables, const ChestFactory &gear) {
	Array out;
	const int64_t tier = rules["tier"];
	const bool boss = rules["boss"];
	const Dictionary mix = rules["boost_mix"];
	const Dictionary ec_mix = rules["ec_mix"];
	const Dictionary standard = rules["standard"];
	const Array variants = mix.keys();
	Array boost_keys;
	for (int64_t i = 0; i < variants.size(); ++i) {
		const String key = variants[i];
		if (key.begins_with("boost:")) boost_keys.push_back(key);
	}
	if (boost_keys.is_empty()) boost_keys.push_back("boost:hp");
	for (int64_t i = 0; i < int64_t(rules["boost_count"]); ++i) {
		out.push_back(pickup_spec(boost_keys[rng->randi_range(0, boost_keys.size() - 1)], tier, drop_tables));
	}

	if (boss) {
		const Array ec_pieces = rules["ec_pieces"];
		const int64_t count = rng->randi_range(ec_pieces[0], ec_pieces[1]);
		for (int64_t i = 0; i < count; ++i) out.push_back(pickup_spec(choose(ec_mix, rng), tier, drop_tables));
		if (draw(rng) < double(rules["supply_chance"])) {
			out.push_back(pickup_spec(draw(rng) < 0.5 ? "health" : "ammo", tier, drop_tables));
		}

		Dictionary exotic_pool = rules["exotic_pool"];
		if (bool(rules["extra_shell_gear"])) {
			exotic_pool = exotic_pool.duplicate();
			exotic_pool.merge(ExtraShells::chest_exotics(rules["family"]));
		}
		for (int64_t i = 0; i < int64_t(rules["exotic_count"]); ++i) {
			add_exotic(out, exotic_pool, rng, rules, gear);
		}
		const Array guaranteed = rules["guaranteed_exotics"];
		for (int64_t i = 0; i < guaranteed.size(); ++i) {
			append_item(out, roll_exotic(guaranteed[i], rng, rules, gear));
		}
	}

	const int64_t standard_count = choose(standard, rng);
	for (int64_t i = 0; i < standard_count; ++i) {
		add_standard(out, rng, rules, gear);
	}

	if (boss) {
		if (draw(rng) < double(rules["implant_slot_chance"])) {
			Dictionary spec;
			spec["kind"] = rules["slot_kind"];
			out.push_back(spec);
		}
		if (draw(rng) < double(rules["implant_chance"])) {
			const String id = choose(rules["implant_pool"], rng);
			append_item(out, gear.roll_gear(id, rng, int64_t(0)));
		}
	} else if (draw(rng) < double(rules["supply_chance"])) {
		out.push_back(pickup_spec(draw(rng) < 0.5 ? "health" : "ammo", tier, drop_tables));
	} else {
		out.push_back(pickup_spec(choose(ec_mix, rng), tier, drop_tables));
	}

	for (int64_t i = 0; i < int64_t(rules["uc_pieces"]); ++i) {
		Dictionary spec;
		spec["kind"] = rules["uc_kind"];
		spec["amount"] = int64_t(draw(rng) < 0.25 ? 5 : 1);
		out.push_back(spec);
	}
	if (bool(rules["inferior_implants"])) {
		gear.inferior_only(out, rng);
	}
	shuffle_specs(out, rng);
	return out;
}

void KillDrops::_bind_methods() {
	ClassDB::bind_static_method("KillDrops", D_METHOD("roll_gear_modifiers", "specs", "count_properties", "rng", "count", "prototype", "upper_roll"), &KillDrops::roll_gear_modifiers);
	ClassDB::bind_static_method("KillDrops", D_METHOD("mission_family", "map_id", "tables"), &KillDrops::mission_family);
	ClassDB::bind_static_method("KillDrops", D_METHOD("mission_chance", "family", "vid", "tables"), &KillDrops::mission_chance);
	ClassDB::bind_static_method("KillDrops", D_METHOD("pickup_spec", "what", "tier", "tables"), &KillDrops::pickup_spec);
	ClassDB::bind_static_method("KillDrops", D_METHOD("roll_mission", "map_id", "rng", "vid", "tables"), &KillDrops::roll_mission);
	ClassDB::bind_static_method("KillDrops", D_METHOD("shuffle_specs", "specs", "rng"), &KillDrops::shuffle_specs);
	ClassDB::bind_static_method("KillDrops", D_METHOD("roll_chest_keys", "weights", "count", "rng", "kind"), &KillDrops::roll_chest_keys);
	ClassDB::bind_static_method("KillDrops", D_METHOD("roll_chest_contents", "rng", "rules", "drop_tables", "gear"), &KillDrops::roll_chest_contents);
	ClassDB::bind_static_method("KillDrops", D_METHOD("no_drop_reason", "props"), &KillDrops::no_drop_reason);
	ClassDB::bind_static_method("KillDrops", D_METHOD("can_drop", "props"), &KillDrops::can_drop);
	ClassDB::bind_static_method("KillDrops", D_METHOD("species_chance", "vid", "fallback"), &KillDrops::species_chance);
	ClassDB::bind_static_method("KillDrops", D_METHOD("species_mix", "vid", "mix"), &KillDrops::species_mix);
	ClassDB::bind_static_method("KillDrops", D_METHOD("max_modifiers", "elite_mission"), &KillDrops::max_modifiers);
}
