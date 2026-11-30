#include "retail_catalogue_native.h"

#include "elite_key.h"
#include "fullrun_wire.h"
#include "item_catalogue.h"
#include "key_depository_rules.h"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace godot;

namespace {

// --- the tables -------------------------------------------------------------------

// retail_catalogue.gd FAMILIES, in its order (an item's type is 10001 + its
// index): the recorded family whose row a starter item without one borrows
const char *const FAMILIES[][2] = { { "shotgun", "Arblast" }, { "repeater", "Kantikoy Repeater" },
	{ "needlebow", "Stonebow" }, { "frag", "Improved Frag" }, { "blast", "Empowered Blast" },
	{ "zealous_blast", "Furious Blast" }, { "skein", "Nacre Skein" }, { "sledge", "Cruel Sledge" },
	{ "kyeser", "Irascent Kyeser" }, { "warp", "Acrotic Warp" }, { "mirrored_warp", "Acrotic Warp" },
	{ "mantlet", "Relentless Mantlet" }, { "dancer", "Deepfire Dancer" }, { "macron", "Protracted Macron" },
	{ "reinforced_plating", "Augmented Plating" }, { "bellites", "Inferior Bellites" },
	{ "calites", "Inferior Bellites" }, { "inferior_calites", "Inferior Bellites" },
	{ "inferior_delites", "Delites" }, { "emites", "Inferior Emites" }, { "velites", "Inferior Velites" } };
// Each FAMILIES item's own loot clip (retail_catalogue.gd own_lootvid: its
// ground art when that is base-pack art; MEASURED from BpbContent, held to it
// by the verifier)
const char *const FAMILY_ART[][2] = { { "shotgun", "loot-shotgun" }, { "repeater", "loot-repeater" },
	{ "needlebow", "loot-nbow" }, { "frag", "loot-frag" }, { "blast", "loot-blast" }, { "zealous_blast", "loot-blast4" },
	{ "skein", "loot-skein" }, { "sledge", "loot-sledge" }, { "kyeser", "loot-kyeser" }, { "warp", "loot-warp" },
	{ "mirrored_warp", "loot-mwarp" }, { "mantlet", "loot-mantlet" }, { "dancer", "loot-dancer" },
	{ "macron", "loot-macron" }, { "reinforced_plating", "loot-icbody4" }, { "bellites", "loot-bellites" },
	{ "calites", "loot-calites" }, { "inferior_calites", "loot-icalites" }, { "inferior_delites", "loot-idelites" },
	{ "emites", "loot-emites" }, { "velites", "loot-velites" } };
// EgyPickup.KEY_CLIPS (scripts/egy_pickup.gd), its ELITE_KEY_CLIP and that
// clip's borrowed art (CLIP_ART)
const struct {
	int64_t zone;
	const char *clip;
} KEY_CLIPS[] = { { 2, "loot-cavekey" }, { 3, "loot-dumbkey" }, { 4, "loot-hulkkey" }, { 5, "loot-junglekey" },
	{ 6, "loot-labkey" }, { 7, "loot-citykey" }, { 15, "loot-unknownkey" }, { 16, "loot-mysteriouskey" } };
const char *const ELITE_KEY_CLIP = "loot-elitekey";
const char *const ELITE_KEY_ART = "loot-mysteriouskey";
// max HP, max ammo, armor, speed, jump, damage, crit chance, crit damage
const int64_t SUPER_STATS[] = { 2, 4, 10, 11, 12, 18, 23, 20 };
const struct {
	const char *clip;
	int64_t type;
	const char *sibling;
	const char *name;
} TIER2_BOOSTS[] = { { "loot-maxhealth2", 20, "loot-maxhealth1", "Max Health Boost 2" },
	{ "loot-maxammo2", 23, "loot-maxammo1", "Max Ammo Boost 2" },
	{ "loot-mspeed2", 125, "loot-mspeed1", "Movement Speed Boost 2" },
	{ "loot-critchance2", 137, "loot-critchance1", "Crit Chance Boost 2" },
	{ "loot-critmult2", 141, "loot-critmult1", "Crit Damage Boost 2" } };
const struct {
	const char *field;
	int64_t stat;
	double scale;
} IMPLANT_STATS[] = { { "max_health", 2, 1.0 }, { "ammo", 4, 1.0 }, { "air_jumps", 8, 1.0 }, { "armor", 10, 1.0 },
	{ "movement_speed", 11, 1.0 }, { "jump_height", 12, 1.0 }, { "damage_bonus", 18, 100.0 },
	{ "critical_damage", 20, 100.0 }, { "knockback_resistance", 22, 100.0 }, { "critical_chance", 23, 10000.0 } },
  GEAR_STATS[] = { { "damage_bonus", 18, 100.0 }, { "ammo", 4, 1.0 }, { "critical_chance", 23, 10000.0 },
	  { "jump_height", 12, 1.0 }, { "movement_speed", 11, 1.0 }, { "armor", 10, 1.0 } };
const int64_t SUPERIOR_BASE_TYPE = 10500;
// item_database.gd SUPERIOR_IMPLANTS
const char *const SUPERIOR_IMPLANTS[] = { "armites", "bellites", "calites", "delites", "emites", "exites", "firites",
	"salites", "velites", "ultrites" };
const int64_t SPECIAL_SLOT = 2; // ItemData.SlotType.SPECIAL

template <typename T, size_t N>
Dictionary stat_table(const T (&rows)[N]) {
	Dictionary out;
	for (const T &row : rows) {
		Array entry;
		entry.append(row.stat);
		entry.append(row.scale);
		out[row.field] = entry;
	}
	return out;
}

// --- the book and the items ------------------------------------------------------

// A catalogue: an item's type by name (StarBreakServer::item_type), its
// stored description, adding one (register_item_description)
struct Book {
	virtual ~Book() {}
	virtual int64_t item_type(const String &name) const = 0;
	virtual Dictionary item_description(int64_t type) const = 0;
	virtual bool add(const Dictionary &raw) = 0;
	virtual void error(const String &text) = 0;
	Array order; // the types added
	bool register_item(const Dictionary &raw) {
		if (!add(raw)) return false;
		order.append(raw.get("type", int64_t(0)));
		return true;
	}
};

// StarBreakServer's own rules, on plain descriptions: the bundled ones are
// found by name and by loot clip, the added ones by name; an added
// description needs a type no other has and a name
struct PlainBook : Book {
	Dictionary descriptions; // type -> the stripped description
	Dictionary names;
	Array added;
	Array errors;
	static String key(const String &name) { return name.to_lower().replace(" ", "_"); }
	void bundle(const Variant &description) {
		const Dictionary value = fullrun::strip(description);
		const int64_t type = value.get("type", int64_t(0));
		const String name = value.get("name", String()), vid = value.get("lootvid", String());
		descriptions[type] = value;
		names[key(name)] = type;
		if (!vid.is_empty()) names[vid] = type;
	}
	int64_t item_type(const String &name) const override { return names.get(key(name), int64_t(0)); }
	Dictionary item_description(int64_t type) const override { return descriptions.get(type, Dictionary()); }
	bool add(const Dictionary &raw) override {
		const Dictionary value = fullrun::strip(raw);
		const int64_t type = value.get("type", int64_t(0));
		const String name = value.get("name", String());
		if (type <= 0 || name.is_empty() || descriptions.has(type)) return false;
		descriptions[type] = value;
		names[key(name)] = type;
		added.append(value);
		return true;
	}
	void error(const String &text) override { errors.append(text); }
};

// A catalogue item as install reads it: an ItemData (Object::get) or an
// item's fields (ItemCatalogue.item)
struct ItemRef {
	Variant resource;
	String id;
	bool valid() const { return resource.get_type() == Variant::DICTIONARY || resource.get_type() == Variant::OBJECT; }
	Variant get(const char *name) const {
		if (resource.get_type() == Variant::DICTIONARY) return Dictionary(resource).get(name, Variant());
		return Variant();
	}
};

struct Sources {
	std::function<ItemRef(const String &)> item;
	std::function<String(const ItemRef &)> art;
	std::function<String(int64_t)> zone_name;
};

Dictionary boost(int64_t stat, int64_t value) {
	Dictionary row;
	row["stat"] = stat;
	row["val"] = value;
	return row;
}

// Math::is_zero_approx: |x| < CMP_EPSILON
bool zero_approx(double x) { return std::fabs(x) < 0.00001; }
int64_t roundi(double x) { return int64_t(std::round(x)); }

// --- install's parts, retail_catalogue.gd's _install_* in order ---------------------

void install_keys(Book &book, const Dictionary &tables, const Sources &sources, Dictionary types) {
	const Dictionary recorded = book.item_description(book.item_type("loot-labkey"));
	if (recorded.is_empty()) return;
	const Dictionary clips = tables["key_clips"];
	const Array zones = clips.keys();
	for (int64_t i = 0; i < zones.size(); ++i) {
		const int64_t zone = zones[i];
		const String clip = clips[zone];
		if (book.item_type(clip) > 0) continue;
		Dictionary raw = recorded.duplicate(true);
		const int64_t type = 10200 + zone;
		raw["type"] = type;
		raw["name"] = sources.zone_name(zone) + String(" Key");
		raw["lootvid"] = clip;
		Dictionary effect = boost(44, 1);
		effect["subtype"] = zone;
		raw["statboosts"] = Array::make(effect);
		if (book.register_item(raw)) types[clip] = type;
		else book.error("Could not register native key item: " + clip);
	}
	const String elite_clip = tables["elite_key_clip"];
	if (book.item_type(elite_clip) > 0) return;
	Dictionary elite = recorded.duplicate(true);
	const int64_t type = EliteKey::item_type();
	elite["type"] = type;
	elite["name"] = "Elite Key";
	elite["lootvid"] = tables["elite_key_art"];
	Dictionary effect = boost(44, 1);
	effect["subtype"] = int64_t(EliteKey::zone());
	elite["statboosts"] = Array::make(effect);
	if (book.register_item(elite)) types[elite_clip] = type;
	else book.error("Could not register the Elite Key item");
}

void install_super_stats(Book &book, const Array &stats, Dictionary types) {
	const Dictionary recorded = book.item_description(book.item_type("loot-maxhealth5"));
	if (recorded.is_empty()) return;
	const char *roman[] = { "I", "II", "III", "IV", "V" };
	for (int64_t level = 1; level <= 5; ++level) {
		const int64_t type = 10300 + level;
		Dictionary raw = recorded.duplicate(true);
		raw["type"] = type;
		// The client's catalogue requires one distinct name per type.
		raw["name"] = String("Super Stat ") + roman[level - 1];
		Array effects;
		for (int64_t i = 0; i < stats.size(); ++i) {
			Dictionary effect = boost(stats[i], 100000);
			effect["level"] = level;
			effects.push_back(effect);
		}
		raw["statboosts"] = effects;
		if (book.register_item(raw)) types[level] = type;
		else book.error("Could not register Super Stat " + String::num_int64(level));
	}
}

void install_tier2_boosts(Book &book, const Dictionary &boosts, Dictionary types) {
	const Array clips = boosts.keys();
	for (int64_t i = 0; i < clips.size(); ++i) {
		const String clip = clips[i];
		if (book.item_type(clip) > 0) continue;
		const Array row = boosts[clip];
		const Dictionary sibling = book.item_description(book.item_type(row[1]));
		if (sibling.is_empty()) continue;
		Dictionary raw = sibling.duplicate(true);
		const int64_t type = row[0];
		raw["type"] = type;
		raw["name"] = row[2];
		raw["lootvid"] = clip;
		raw["price"] = int64_t(4000);
		const Array effects = raw.get("statboosts", Array());
		for (int64_t j = 0; j < effects.size(); ++j) {
			Dictionary effect = effects[j];
			effect["level"] = int64_t(2);
		}
		if (book.register_item(raw)) types[clip] = type;
		else book.error("Could not register " + String(row[2]));
	}
}

Array stat_boosts(const ItemRef &item, const Dictionary &stats, bool skip_near_zero) {
	Array effects;
	const Array keys = stats.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const String key = keys[i];
		const double value = item.get(key.utf8().get_data());
		if (skip_near_zero ? zero_approx(value) : value == 0.0) continue;
		const Array entry = stats[keys[i]];
		effects.push_back(boost(entry[0], roundi(value * double(entry[1]))));
	}
	return effects;
}

void install_superior_implants(Book &book, const Dictionary &tables, const Sources &sources, Dictionary types) {
	const Dictionary fallback = book.item_description(book.item_type("Inferior Bellites"));
	const Array names = tables["superior_implants"];
	const Dictionary stats = tables["implant_stats"];
	const int64_t base_type = tables["superior_base_type"];
	const String loot_prefix = bool(tables["superior_art"]) ? "loot-superior-" : "loot-";
	for (int64_t i = 0; i < names.size(); ++i) {
		const String name = names[i];
		const ItemRef item = sources.item("superior_" + name);
		if (!item.valid()) continue;
		const String regular = name.capitalize();
		int64_t template_type = book.item_type(regular);
		if (template_type <= 0 || template_type >= 10000) template_type = book.item_type("Inferior " + regular);
		Dictionary raw;
		if (template_type > 0 && template_type < 10000) raw = book.item_description(template_type).duplicate(true);
		if (raw.is_empty()) raw = fallback.duplicate(true);
		if (raw.is_empty()) continue;
		const int64_t type = base_type + i + 1;
		raw["type"] = type;
		raw["name"] = item.get("display_name");
		raw["tier"] = int64_t(5);
		raw["lootvid"] = loot_prefix + name;
		raw["statboosts"] = stat_boosts(item, stats, true);
		if (book.register_item(raw)) types[name] = type;
		else book.error("Could not register native superior implant: " + name);
	}
}

void install_live_types(Book &book, const Dictionary &live, const Sources &sources) {
	const Array ids = live.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const String id = ids[i];
		const Dictionary definition = live[id];
		const int64_t type = definition["type"];
		const ItemRef item = sources.item(id);
		if (!item.valid()) continue;
		const String name = item.get("display_name");
		if (book.item_type(name) > 0 || !book.item_description(type).is_empty()) continue;
		const String template_name = definition["row"];
		Dictionary raw = book.item_description(book.item_type(template_name)).duplicate(true);
		const Dictionary own = item.get("native_data");
		if (raw.is_empty() || own.is_empty()) {
			book.error("Could not register live item " + id + ": no " + template_name + " row");
			continue;
		}
		raw["type"] = type;
		raw["name"] = name;
		raw["tier"] = int64_t(own.get("tier_", raw.get("tier", int64_t(0))));
		raw["lootvid"] = String(own.get("lootvid_", raw.get("lootvid", String())));
		const Array objects = raw.get("obj", Array());
		const Array own_objects = own.get("obj_", Array());
		for (int64_t j = 0; j < std::min(objects.size(), own_objects.size()); ++j) {
			Dictionary target = objects[j];
			const Dictionary source = own_objects[j];
			const Array keys = source.keys();
			for (int64_t k = 0; k < keys.size(); ++k) target[String(keys[k]).trim_suffix("_")] = source[keys[k]];
		}
		if (!book.register_item(raw)) book.error("Could not register live item " + id + " as type " + String::num_int64(type));
	}
}

void apply_weapon_fields(Dictionary &raw, const ItemRef &item) {
	const int64_t shots = item.get("shots");
	if (shots > 0) raw["numsubs"] = shots;
	const double cooldown = item.get("cooldown_ms");
	if (cooldown > 0) raw["cooldown"] = roundi(cooldown);
	const Array objects = raw.get("obj", Array());
	for (int64_t i = 0; i < objects.size(); ++i) {
		Dictionary object = objects[i];
		if (!object.has("mindamage")) continue;
		object["mindamage"] = roundi(item.get("damage_min"));
		object["maxdamage"] = roundi(item.get("damage_max"));
	}
	if (objects.is_empty()) return;
	Dictionary first = objects[0];
	const double speed = item.get("speed");
	const double lifetime = item.get("lifetime_ms");
	if (speed > 0) first["speed"] = roundi(speed);
	if (lifetime > 0) first["lifetime"] = roundi(lifetime);
}

void install_family_items(Book &book, const Dictionary &tables, const Sources &sources) {
	const Dictionary families = tables["families"];
	const Dictionary overrides = tables["overrides"];
	const Dictionary gear_stats = tables["gear_stats"];
	const int64_t special_slot = tables["special_slot"];
	const Array ids = families.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const String id = ids[i];
		if (book.item_type(id) > 0) continue;
		const ItemRef item = sources.item(id);
		if (!item.valid()) continue;
		Dictionary raw = book.item_description(book.item_type(families[id])).duplicate(true);
		if (raw.is_empty()) continue;
		raw["type"] = int64_t(10001) + i;
		raw["name"] = item.get("display_name");
		raw["tier"] = int64_t(0);
		const String own_vid = sources.art(item);
		if (!own_vid.is_empty()) raw["lootvid"] = own_vid;
		raw.merge(overrides.get(id, Dictionary()), true);
		if (int64_t(item.get("slot_type")) <= special_slot) apply_weapon_fields(raw, item);
		else raw["statboosts"] = stat_boosts(item, gear_stats, false);
		if (!book.register_item(raw)) book.error("Could not register native simulator item: " + id);
	}
}

void run(Book &book, const Dictionary &tables, const Sources &sources, const Dictionary &type_maps) {
	install_keys(book, tables, sources, type_maps["clips"]);
	install_super_stats(book, tables["super_stats"], type_maps["super"]);
	install_tier2_boosts(book, tables["tier2_boosts"], type_maps["clips"]);
	install_superior_implants(book, tables, sources, type_maps["superior"]);
	install_live_types(book, tables["live_types"], sources);
	install_family_items(book, tables, sources);
}

} // namespace

Dictionary RetailCatalogueNative::tables() {
	Dictionary families, family_art, overrides, needlebow, live, mechanized, tier2, key_clips;
	for (const auto &row : FAMILIES) families[row[0]] = row[1];
	for (const auto &row : FAMILY_ART) family_art[row[0]] = row[1];
	// USER-REQUESTED 2026-11-11: the Needlebow uses the client's nbow.wav
	needlebow["emitsound"] = "pc.wildfire.nbow";
	overrides["needlebow"] = needlebow;
	// MEASURED type 68 on the Skiff's live row (research/docs/MECHANIZED_MACRON.md)
	mechanized["type"] = int64_t(68);
	mechanized["row"] = "Skiff";
	live["mechanized_macron"] = mechanized;
	for (const auto &row : TIER2_BOOSTS) {
		Array entry;
		entry.append(row.type);
		entry.append(row.sibling);
		entry.append(row.name);
		tier2[row.clip] = entry;
	}
	for (const auto &row : KEY_CLIPS) key_clips[row.zone] = row.clip;
	Array super_stats, superior;
	for (const int64_t stat : SUPER_STATS) super_stats.append(stat);
	for (const char *name : SUPERIOR_IMPLANTS) superior.append(name);
	Dictionary out;
	out["key_clips"] = key_clips;
	out["elite_key_clip"] = ELITE_KEY_CLIP;
	out["elite_key_art"] = ELITE_KEY_ART;
	out["super_stats"] = super_stats;
	out["tier2_boosts"] = tier2;
	out["superior_implants"] = superior;
	out["implant_stats"] = stat_table(IMPLANT_STATS);
	out["superior_base_type"] = SUPERIOR_BASE_TYPE;
	// retail_catalogue.gd superior_client_art: BARSTEAK_SUPERIOR_IMPLANT_ART=1
	// says the clients have loot-superior-*
	out["superior_art"] = OS::get_singleton() != nullptr && OS::get_singleton()->get_environment("BARSTEAK_SUPERIOR_IMPLANT_ART") == "1";
	out["live_types"] = live;
	out["families"] = families;
	out["overrides"] = overrides;
	out["special_slot"] = SPECIAL_SLOT;
	out["gear_stats"] = stat_table(GEAR_STATS);
	out["family_art"] = family_art;
	return out;
}

Array RetailCatalogueNative::install(StarBreakServer *endpoint, const Dictionary &tables, const Dictionary &lookups,
		const Dictionary &type_maps) {
	(void)endpoint, (void)tables, (void)lookups, (void)type_maps;
	return Array();
}

Dictionary RetailCatalogueNative::additions(const Array &bundled) {
	PlainBook book;
	for (int64_t i = 0; i < bundled.size(); ++i) book.bundle(bundled[i]);
	const Dictionary t = tables();
	const Dictionary family_art = t["family_art"];
	Sources sources;
	sources.item = [](const String &id) {
		ItemRef ref;
		ref.id = id;
		ref.resource = ItemCatalogue::item(id); // every field, or null
		return ref;
	};
	sources.art = [&](const ItemRef &item) { return String(family_art.get(item.id, String())); };
	sources.zone_name = [](int64_t zone) { return KeyDepositoryRules::zone_name(zone); };
	Dictionary maps, clips, super_types, superior;
	maps["clips"] = clips;
	maps["super"] = super_types;
	maps["superior"] = superior;
	run(book, t, sources, maps);
	Dictionary out;
	out["added"] = book.added;
	out["order"] = book.order;
	out["clips"] = clips;
	out["super"] = super_types;
	out["superior"] = superior;
	out["errors"] = book.errors;
	return out;
}

void RetailCatalogueNative::_bind_methods() {
	ClassDB::bind_static_method("RetailCatalogueNative", D_METHOD("tables"), &RetailCatalogueNative::tables);
	ClassDB::bind_static_method("RetailCatalogueNative", D_METHOD("install", "endpoint", "tables", "lookups", "type_maps"),
			&RetailCatalogueNative::install);
	ClassDB::bind_static_method("RetailCatalogueNative", D_METHOD("additions", "bundled"), &RetailCatalogueNative::additions);
}
