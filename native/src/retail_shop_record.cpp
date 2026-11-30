#include "retail_shop_record.h"

#include "hat_shop.h"
#include "skin_shop.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>

using namespace godot;

namespace {

// Eschaton's two live shops (MEASURED capture): the hat store's four stands
// and the EC shop's twelve; each is followed by its stock (id + 1) and its
// glass cover (id + 2).
const int64_t HAT_STANDS[] = { 194, 197, 200, 203 };
const int64_t EC_STANDS[] = { 149, 152, 155, 158, 161, 164, 168, 171, 174, 177, 180, 183 };
const char *const COVERS[] = { "lobby.hatmerchantcover", "lobby.merchantcover" };
const char *const LIVE_HAT = "loot-helmet1";
const char *const STOCK_VID = "loot-xmas";
const char *const ITEM_NAME = "Santa Hat";
const char *const IMAGEMAP = "xmas";

// GDScript int(x) / float(x) without an error (MEASURED, Godot 4.7.1)
bool num_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::INT || t == Variant::FLOAT || t == Variant::BOOL || t == Variant::STRING || t == Variant::STRING_NAME;
}
int64_t as_int(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME ? String(v).to_int() : int64_t(v);
}
double as_float(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME ? String(v).to_float() : double(v);
}

// roundi(): Godot's Math::round is C's round (halves away from zero)
int64_t roundi(double x) { return int64_t(std::round(x)); }

} // namespace

bool RetailShop::is_stand(int64_t object) {
	for (const int64_t stand : HAT_STANDS) {
		if (stand == object) return true;
	}
	for (const int64_t stand : EC_STANDS) {
		if (stand == object) return true;
	}
	return false;
}

bool RetailShop::is_cover(const String &vid) {
	for (const char *cover : COVERS) {
		if (vid == cover) return true;
	}
	return false;
}

Dictionary RetailShop::tables() {
	Dictionary out;
	Array hat_stands, ec_stands, covers;
	for (const int64_t stand : HAT_STANDS) hat_stands.append(stand);
	for (const int64_t stand : EC_STANDS) ec_stands.append(stand);
	for (const char *cover : COVERS) covers.append(String(cover));
	out["hat_stands"] = hat_stands;
	out["ec_stands"] = ec_stands;
	out["covers"] = covers;
	out["hat_type"] = HAT_TYPE;
	out["live_hat"] = String(LIVE_HAT);
	out["stat_imagemap"] = STAT_IMAGEMAP;
	out["currency_ec"] = CURRENCY_EC;
	out["stock_object"] = STOCK_OBJECT;
	out["stock_vid"] = String(STOCK_VID);
	out["item_name"] = String(ITEM_NAME);
	out["price_ec"] = PRICE_EC;
	out["imagemap"] = String(IMAGEMAP);
	return out;
}

bool RetailShop::enable_retail(Dictionary data) {
	// `var rows: Array = data.get("objects", [])`
	const Variant rows_value = data.get("objects", Array());
	if (rows_value.get_type() != Variant::ARRAY) return false;
	Array rows = rows_value;
	// Everything the script reads, before anything changes: each row an
	// [id, props] with a number and a Dictionary, a stand's box numbers,
	// and every vid a String (`String(props.get("vid", ""))`).
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (rows[i].get_type() != Variant::ARRAY) return false;
		const Array row = rows[i];
		if (row.size() < 2 || row[1].get_type() != Variant::DICTIONARY || !num_ok(row[0])) return false;
		const Dictionary p = row[1];
		const Variant::Type vid = p.get("vid", "").get_type();
		if (vid != Variant::STRING && vid != Variant::STRING_NAME) return false;
		if (is_stand(as_int(row[0])) && (!num_ok(p.get("xmp", 0)) || !num_ok(p.get("wmp", 0)) || !num_ok(p.get("ymp", 0)) || !num_ok(p.get("hmp", 0)))) return false;
	}
	// each stand's feet: the bottom centre of its box (mp)
	Dictionary feet;
	for (int64_t i = 0; i < rows.size(); ++i) {
		const Array row = rows[i];
		const Dictionary p = row[1];
		const int64_t id = as_int(row[0]);
		if (!is_stand(id)) continue;
		feet[id] = Vector2(real_t(as_float(p.get("xmp", 0)) + as_float(p.get("wmp", 0)) * 0.5), real_t(as_float(p.get("ymp", 0)) + as_float(p.get("hmp", 0))));
	}
	for (int64_t i = rows.size() - 1; i >= 0; --i) {
		const Array row = rows[i];
		const int64_t oid = as_int(row[0]);
		Dictionary props = row[1];
		const String vid = props.get("vid", "");
		if (is_stand(oid - 1) && vid.begins_with("loot-")) {
			const Dictionary skin = SkinShop::skin_at_stand(oid - 1);
			if (!skin.is_empty() && feet.has(oid - 1)) {
				// a skin stand's stock: the posed rig behind the glass, its feet
				// the stand's plus SkinShop's offset
				const Dictionary stock = SkinShop::stock(as_int(skin["type"]));
				const Vector2 at = Vector2(feet[oid - 1]) + Vector2(stock["offset"]) * real_t(512.0);
				props["vid"] = String(stock["vid"]);
				props["drawmods"] = stock["drawmods"];
				Dictionary anim;
				anim["animid"] = as_int(stock["animid"]);
				anim["time"] = as_int(stock["time"]);
				anim["pos"] = int64_t(0);
				anim["loop"] = true;
				props["animprops"] = anim;
				// a point box at the pose's origin: the client draws such an
				// object's clip origin at its box's centre (MEASURED 2026-11-17,
				// real Mac client)
				props["wmp"] = int64_t(0);
				props["hmp"] = int64_t(0);
				props["xmp"] = roundi(double(at.x));
				props["ymp"] = roundi(double(at.y));
				props["z"] = int64_t(0);
				continue;
			}
			if (oid != STOCK_OBJECT) {
				rows.remove_at(i);
				continue;
			}
			props["vid"] = String(STOCK_VID);
			props["z"] = int64_t(0);
		} else if (is_stand(oid - 2) && is_cover(vid)) {
			props["z"] = int64_t(0);
		}
	}
	return true;
}

Dictionary RetailShop::santa_description(const Dictionary &template_description) {
	Dictionary rules;
	rules["type"] = HAT_TYPE;
	rules["name"] = String(ITEM_NAME);
	rules["price"] = PRICE_EC;
	rules["currency"] = CURRENCY_EC;
	rules["lootvid"] = String(STOCK_VID);
	rules["imagemap_stat"] = STAT_IMAGEMAP;
	rules["imagemap"] = String(IMAGEMAP);
	return HatShop::santa_description(template_description, rules);
}

Dictionary RetailShop::reaction(int64_t hat_type) {
	Dictionary item, purchase, out;
	item["type"] = hat_type;
	purchase["price"] = PRICE_EC;
	purchase["currency"] = CURRENCY_EC;
	purchase["itemprops"] = item;
	out["itempurchase"] = purchase;
	return out;
}

Dictionary RetailShop::buy(const Dictionary &character, int64_t hat_type) {
	Dictionary out;
	if (hat_type <= 0) {
		out["why"] = String("unregistered");
	} else if (character.is_empty() || !character.has("charprops") || !character.has("accountprops")) {
		out["why"] = String("loading");
	} else {
		// the same rules as the rotating hats (hat_shop.h)
		const Dictionary done = HatShop::buy(character, HAT_TYPE);
		if (bool(done["ok"])) {
			out["why"] = String();
			out["character"] = done["character"];
		} else {
			out["why"] = String(done["why"]);
		}
	}
	return out;
}

void RetailShop::_bind_methods() {
	ClassDB::bind_static_method("RetailShop", D_METHOD("tables"), &RetailShop::tables);
	ClassDB::bind_static_method("RetailShop", D_METHOD("enable_retail", "data"), &RetailShop::enable_retail);
	ClassDB::bind_static_method("RetailShop", D_METHOD("santa_description", "template_description"), &RetailShop::santa_description);
	ClassDB::bind_static_method("RetailShop", D_METHOD("reaction", "hat_type"), &RetailShop::reaction);
	ClassDB::bind_static_method("RetailShop", D_METHOD("buy", "character", "hat_type"), &RetailShop::buy);
}
