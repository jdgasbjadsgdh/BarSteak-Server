#include "hat_shop.h"

#include "skin_shop.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>

using namespace godot;

namespace {

constexpr int64_t PRICE_EC = 100; // the Santa hat (EC shop)
constexpr int64_t PRICE_UC = 5;   // the hat shop's hats (USER: "the hats are 5 uc each")
constexpr int64_t ROTATION_S = 1800; // USER: "rotate every 30 minutes"
constexpr int64_t CURRENCY_EC = 0;
constexpr int64_t CURRENCY_UC = 1;
constexpr int64_t SANTA_TYPE = 10400; // RetailShop.HAT_TYPE, this simulator's own item
// the hat store's stands (MEASURED capture: `lobby.hatmerchant`, 40 x 60)
constexpr int64_t STANDS[] = {194, 197, 200, 203};
constexpr int64_t SLOTS = sizeof(STANDS) / sizeof(STANDS[0]);
// window k's first hat: STRIDE * k (coprime with the hat count, so the
// windows of a cycle all differ)
constexpr int64_t STRIDE = 5;

struct Hat {
	int64_t type;
	const char *name;
	const char *map;
	const char *loot;
	int64_t usableby[5]; // client shell types (1 Wildfire, 2 Duskwing, 3 Ironclad, 4 Toaster, 5 Fabricator); 0 ends
};

// MEASURED: the bundled live catalogue's hats (sc_reference.zip,
// data/catalogue/item_descriptions.jsonl), each {stat 60, subtypestr map},
// autoapply, 5 UC live, `usableby` as listed.
constexpr Hat HATS[] = {
	{278, "Repurposed Helmet", "helmet1", "loot-helmet1", {1, 0}},
	{279, "Silver Headguard", "headguard1", "loot-headguard1", {1, 2, 5, 0}},
	// + the Toaster (4): DECIDED 2026-11-13 for USER-REQUESTED "create art for
	// the toaster shell having hats ... decide which ones might not work": a
	// cap sits on its box (the client add-on's `toaster` beret1 map,
	// build_toaster_hats.py). The others wrap or cover a humanoid head (the
	// helmet, headguard, Bunny Mask, Goggles, bandana) or are Ironclad plates,
	// so the Toaster is not in their usableby and the client refuses them.
	{280, "Red Beret", "beret1", "loot-beret1", {1, 2, 5, 4, 0}},
	{281, "Bunny Mask", "mask1", "loot-mask1", {1, 2, 5, 0}},
	{283, "The Goggles", "shades1", "loot-shades1", {1, 2, 5, 0}},
	{286, "Cloth Plate", "clothedplate1", "loot-clothedplate1", {3, 0}},
	{287, "Fox Plate", "foxplate", "loot-foxplate", {3, 0}},
	{290, "Blue Paisley Bandana", "bandana1", "loot-bandana1", {5, 0}},
};
constexpr int64_t HAT_COUNT = sizeof(HATS) / sizeof(HATS[0]);
// The Santa hat (SantaShop): any shell, the shells' shipped `xmas` map.
constexpr Hat SANTA = {SANTA_TYPE, "Santa Hat", "xmas", "loot-xmas", {0}};

Dictionary describe(const Hat &hat) {
	Dictionary out;
	out["type"] = hat.type;
	out["name"] = String(hat.name);
	out["map"] = String(hat.map);
	out["loot"] = String(hat.loot);
	Array usable;
	for (int64_t shell : hat.usableby) {
		if (shell == 0) break;
		usable.push_back(shell);
	}
	out["usableby"] = usable;
	bool santa = hat.type == SANTA_TYPE;
	out["price"] = santa ? PRICE_EC : PRICE_UC;
	out["currency"] = santa ? CURRENCY_EC : CURRENCY_UC;
	return out;
}

int64_t price_of(const Hat &hat) { return hat.type == SANTA_TYPE ? PRICE_EC : PRICE_UC; }
int64_t currency_of(const Hat &hat) { return hat.type == SANTA_TYPE ? CURRENCY_EC : CURRENCY_UC; }

const Hat *find(int64_t type) {
	if (type == SANTA_TYPE) return &SANTA;
	for (const Hat &hat : HATS)
		if (hat.type == type) return &hat;
	return nullptr;
}

int64_t floor_div(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

int64_t period_of(int64_t period) { return period > 0 ? period : ROTATION_S; }

// The Toaster (4) and the Ancient (6) are shells too (ExtraShells): a Toaster at a
// stand was refused as a Spark (USER-REPORTED 2026-11-13: "when ur a toaster the
// game thinks ur a spark"). A hat's own usableby still decides who may wear it.
bool combat_shell(int64_t type) { return type == 1 || type == 2 || type == 3 || type == 4 || type == 5 || type == 6; }

} // namespace

int64_t HatShop::price_ec() { return PRICE_EC; }

int64_t HatShop::price_uc() { return PRICE_UC; }

int64_t HatShop::rotation_seconds() { return ROTATION_S; }

PackedInt64Array HatShop::stands() {
	PackedInt64Array out;
	for (int64_t stand : STANDS) out.push_back(stand);
	return out;
}

Array HatShop::hats() {
	Array out;
	for (const Hat &hat : HATS) out.push_back(describe(hat));
	return out;
}

Dictionary HatShop::hat(int64_t type) {
	const Hat *found = find(type);
	return found ? describe(*found) : Dictionary();
}

int64_t HatShop::window(int64_t unix_seconds, int64_t period) { return floor_div(unix_seconds, period_of(period)); }

int64_t HatShop::seconds_left(int64_t unix_seconds, int64_t period) {
	int64_t p = period_of(period);
	return (window(unix_seconds, p) + 1) * p - unix_seconds;
}

Array HatShop::offers(int64_t unix_seconds, int64_t period) {
	int64_t k = window(unix_seconds, period);
	Array out;
	for (int64_t i = 0; i < SLOTS; ++i) {
		int64_t index = ((k * STRIDE + i) % HAT_COUNT + HAT_COUNT) % HAT_COUNT;
		Dictionary offer = describe(HATS[index]);
		offer["stand"] = STANDS[i];
		out.push_back(offer);
	}
	return out;
}

Dictionary HatShop::reaction(int64_t type) {
	Dictionary props, purchase, out;
	props["type"] = type;
	const Hat *hat = find(type);
	purchase["price"] = hat ? price_of(*hat) : PRICE_EC;
	purchase["currency"] = hat ? currency_of(*hat) : CURRENCY_EC;
	purchase["itemprops"] = props;
	out["itempurchase"] = purchase;
	return out;
}

String HatShop::refusal(int64_t shell_type, const String &imagemap, int64_t ec, int64_t uc, int64_t type) {
	const Hat *hat = find(type);
	if (!hat) return "unknown";
	if (!combat_shell(shell_type)) return "spark";
	if (hat->usableby[0] != 0) {
		bool usable = false;
		for (int64_t shell : hat->usableby) {
			if (shell == 0) break;
			usable = usable || shell == shell_type;
		}
		if (!usable) return "shell";
	}
	if (imagemap == String(hat->map)) return "owned";
	if (currency_of(*hat) == CURRENCY_UC) return uc < PRICE_UC ? "uc" : "";
	if (ec < PRICE_EC) return "ec";
	return "";
}

Dictionary HatShop::buy(const Dictionary &character, int64_t type) {
	Dictionary out;
	out["ok"] = false;
	Dictionary props = character.get("charprops", Dictionary());
	Dictionary account = character.get("accountprops", Dictionary());
	if (props.is_empty() || account.is_empty()) {
		out["why"] = "loading";
		return out;
	}
	Dictionary progress = account.get("progress", Dictionary());
	String why = refusal(int64_t(props.get("type", 0)), String(props.get("imagemap", "")), int64_t(account.get("ec", 0)), int64_t(progress.get("uc", 0)), type);
	out["why"] = why;
	if (!why.is_empty()) return out;
	Dictionary next = character.duplicate(true);
	Dictionary next_props = next["charprops"], next_account = next["accountprops"];
	const Hat *hat = find(type);
	if (currency_of(*hat) == CURRENCY_UC) {
		Dictionary next_progress = next_account.get("progress", Dictionary());
		next_progress["uc"] = int64_t(progress.get("uc", 0)) - PRICE_UC;
		next_account["progress"] = next_progress;
	} else {
		next_account["ec"] = int64_t(account.get("ec", 0)) - PRICE_EC;
	}
	next_props["imagemap"] = String(find(type)->map);
	out["ok"] = true;
	out["character"] = next;
	return out;
}

Dictionary HatShop::santa_description(const Dictionary &template_description, const Dictionary &rules) {
	Dictionary raw = template_description.duplicate(true);
	if (raw.is_empty()) raw["autoapply"] = true;
	raw["type"] = rules["type"];
	raw["name"] = rules["name"];
	raw["price"] = rules["price"];
	raw["currency"] = rules["currency"];
	raw["lootvid"] = rules["lootvid"];
	raw["autoapply"] = true;
	raw.erase("usableby"); // every shell (PlayerCharacter::canApply: empty = anyone)
	Dictionary boost;
	boost["stat"] = rules["imagemap_stat"];
	boost["subtypestr"] = rules["imagemap"];
	raw["statboosts"] = Array::make(boost);
	return raw;
}

void HatShop::prepare_shop_rows(const Dictionary &data, const Array &stands, const Array &covers, int64_t santa_stock,
		const String &santa_clip) {
	// Same order of operations as RetailShop.enable_retail (Vector2 is real_t
	// float, as GDScript's): feet from the stands' boxes, then the stock and
	// glass rows from the end. Key order on `props` is kept (wire order).
	Array rows = data.get("objects", Array());
	Dictionary feet;
	for (int64_t i = 0; i < rows.size(); ++i) {
		const Array row = rows[i];
		const Dictionary p = row[1];
		if (stands.has(int64_t(row[0]))) {
			feet[int64_t(row[0])] = Vector2(double(p.get("xmp", 0)) + double(p.get("wmp", 0)) * 0.5, double(p.get("ymp", 0)) + double(p.get("hmp", 0)));
		}
	}
	for (int64_t i = rows.size() - 1; i >= 0; --i) {
		const Array row = rows[i];
		const int64_t oid = row[0];
		Dictionary props = row[1];
		const String vid = props.get("vid", "");
		if (stands.has(oid - 1) && vid.begins_with("loot-")) {
			const Dictionary skin = SkinShop::skin_at_stand(oid - 1);
			if (!skin.is_empty() && feet.has(oid - 1)) {
				const Dictionary stock = SkinShop::stock(int64_t(skin["type"]));
				const Vector2 at = Vector2(feet[oid - 1]) + Vector2(stock["offset"]) * 512.0;
				props["vid"] = String(stock["vid"]);
				props["drawmods"] = stock["drawmods"];
				Dictionary anim;
				anim["animid"] = int64_t(stock["animid"]);
				anim["time"] = int64_t(stock["time"]);
				anim["pos"] = int64_t(0);
				anim["loop"] = true;
				props["animprops"] = anim;
				// a point box at the pose's origin: the client draws such an
				// object's clip origin at its box's centre (MEASURED 2026-11-17,
				// real Mac client; RetailShop.enable_retail)
				props["wmp"] = int64_t(0);
				props["hmp"] = int64_t(0);
				props["xmp"] = UtilityFunctions::roundi(at.x);
				props["ymp"] = UtilityFunctions::roundi(at.y);
				props["z"] = int64_t(0);
				continue;
			}
			if (oid != santa_stock) {
				rows.remove_at(i);
				continue;
			}
			props["vid"] = santa_clip;
			props["z"] = int64_t(0);
		} else if (stands.has(oid - 2) && covers.has(vid)) {
			props["z"] = int64_t(0);
		}
	}
}

void HatShop::_bind_methods() {
	ClassDB::bind_static_method("HatShop", D_METHOD("price_ec"), &HatShop::price_ec);
	ClassDB::bind_static_method("HatShop", D_METHOD("price_uc"), &HatShop::price_uc);
	ClassDB::bind_static_method("HatShop", D_METHOD("rotation_seconds"), &HatShop::rotation_seconds);
	ClassDB::bind_static_method("HatShop", D_METHOD("stands"), &HatShop::stands);
	ClassDB::bind_static_method("HatShop", D_METHOD("hats"), &HatShop::hats);
	ClassDB::bind_static_method("HatShop", D_METHOD("hat", "type"), &HatShop::hat);
	ClassDB::bind_static_method("HatShop", D_METHOD("window", "unix_seconds", "period"), &HatShop::window, DEFVAL(0));
	ClassDB::bind_static_method("HatShop", D_METHOD("seconds_left", "unix_seconds", "period"), &HatShop::seconds_left, DEFVAL(0));
	ClassDB::bind_static_method("HatShop", D_METHOD("offers", "unix_seconds", "period"), &HatShop::offers, DEFVAL(0));
	ClassDB::bind_static_method("HatShop", D_METHOD("reaction", "type"), &HatShop::reaction);
	ClassDB::bind_static_method("HatShop", D_METHOD("refusal", "shell_type", "imagemap", "ec", "uc", "type"), &HatShop::refusal);
	ClassDB::bind_static_method("HatShop", D_METHOD("buy", "character", "type"), &HatShop::buy);
	ClassDB::bind_static_method("HatShop", D_METHOD("santa_description", "template_description", "rules"), &HatShop::santa_description);
	ClassDB::bind_static_method("HatShop", D_METHOD("prepare_shop_rows", "data", "stands", "covers", "santa_stock", "santa_clip"), &HatShop::prepare_shop_rows);
}
