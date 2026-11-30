#include "skin_shop.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

using namespace godot;

namespace {

struct Skin {
	int64_t type;
	const char *name;
	const char *map;   // MEASURED: the rig's image-map variant
	int64_t shell;     // CharacterProperties.type
	const char *shell_name;
	const char *rig;   // MEASURED: the shell's clip (characters.json vid)
	int64_t stand;     // INFERRED: an empty EC shop stand
	// The pose shown in the stand: the rig's state, its length, and the
	// bounds of all its frames with the skin on (logical px from the rig's
	// feet; MEASURED research/tools/bpb_render.py, alpha >= 40).
	int64_t state;
	int64_t state_ms;
	double x0, y0, x1, y1;
};

// The client cannot scale an object (Properties has no scale; DrawMods holds
// only image maps), so the stand shows the largest of the rig's own looping
// poses that fits its glass with a margin: the Wildfire's crouch (state 2,
// 8 frames, 1056 ms: its idle is 38.8 tall), the Duskwing's idle (state 1,
// 8 frames, 1584 ms). Their bay preview (state 0) is 45.8 / 38.2 tall and
// stood out of the case (USER-REPORTED 2026-11-17, screenshot: "center the
// skins too, make them smaller if u have too and make it loook like they are
// behind the glass").
const Skin SKINS[] = {
	{10410, "Berserker Skin", "berserker", 1, "Wildfire", "soldier", 152, 2, 1056, -14.75, -28.75, 16.5, 0.25},
	{10411, "Killer Skin", "killer", 2, "Duskwing", "assassin", 155, 1, 1584, -9.5, -35.25, 9.0, 1.25},
};

// The stand's glass, `lobby.merchantcover` (MEASURED, its frame's alpha
// bounds; uniformly 42 % opaque), in logical px from the stand's feet (its
// box's bottom centre, where the client draws a clip's origin).
constexpr double GLASS_X0 = -20.0, GLASS_Y0 = -54.25, GLASS_X1 = 19.0, GLASS_Y1 = -14.75;

constexpr int64_t PRICE = 25;       // INFERRED (no live record): five hats' worth
constexpr int64_t CURRENCY_UC = 1;
constexpr int64_t STAT_IMAGEMAP = 60;

Dictionary row(const Skin &s) {
	Dictionary out;
	out["type"] = s.type;
	out["name"] = s.name;
	out["map"] = s.map;
	out["shell"] = s.shell;
	out["shell_name"] = s.shell_name;
	out["rig"] = s.rig;
	out["stand"] = s.stand;
	out["price"] = PRICE;
	out["currency"] = CURRENCY_UC;
	return out;
}

int64_t uc_of(const Dictionary &character) {
	Dictionary account = character.get("accountprops", Dictionary());
	Dictionary progress = account.get("progress", Dictionary());
	return progress.get("uc", (int64_t)0);
}

void set_uc(Dictionary &character, int64_t uc) {
	Dictionary account = character["accountprops"];
	Dictionary progress = account.get("progress", Dictionary());
	progress["uc"] = uc;
	account["progress"] = progress;
	character["accountprops"] = account;
}

Array owned_of(const Dictionary &character) {
	Dictionary simulator = character.get("_simulator", Dictionary());
	return Array(simulator.get("skins", Array())).duplicate();
}

void set_owned(Dictionary &character, const Array &owned) {
	Dictionary simulator = Dictionary(character.get("_simulator", Dictionary())).duplicate();
	simulator["skins"] = owned;
	character["_simulator"] = simulator;
}

void set_map(Dictionary &character, const String &map) {
	Dictionary props = Dictionary(character["charprops"]).duplicate();
	props["imagemap"] = map;
	character["charprops"] = props;
}

} // namespace

int64_t SkinShop::price() { return PRICE; }
int64_t SkinShop::currency() { return CURRENCY_UC; }

Array SkinShop::skins() {
	Array out;
	for (const Skin &s : SKINS) out.push_back(row(s));
	return out;
}

Dictionary SkinShop::skin(int64_t type) {
	for (const Skin &s : SKINS) if (s.type == type) return row(s);
	return Dictionary();
}

Dictionary SkinShop::skin_for_map(const String &map) {
	for (const Skin &s : SKINS) if (map == s.map) return row(s);
	return Dictionary();
}

Dictionary SkinShop::skin_at_stand(int64_t stand) {
	for (const Skin &s : SKINS) if (s.stand == stand) return row(s);
	return Dictionary();
}

Dictionary SkinShop::item_description(int64_t type, const Dictionary &template_row) {
	Dictionary s = skin(type);
	if (s.is_empty()) return Dictionary();
	Dictionary out = template_row.duplicate(true);
	out["type"] = type;
	out["name"] = s["name"];
	out["autoapply"] = true;
	out["price"] = PRICE;
	out["currency"] = CURRENCY_UC;
	out["lootvid"] = s["rig"];
	Array usable;
	usable.push_back(s["shell"]);
	out["usableby"] = usable;
	Dictionary boost;
	boost["stat"] = STAT_IMAGEMAP;
	boost["subtypestr"] = s["map"];
	Array boosts;
	boosts.push_back(boost);
	out["statboosts"] = boosts;
	return out;
}

Dictionary SkinShop::reaction(int64_t type) {
	Dictionary props, purchase, out;
	props["type"] = type;
	purchase["price"] = PRICE;
	purchase["currency"] = CURRENCY_UC;
	purchase["itemprops"] = props;
	out["itempurchase"] = purchase;
	// The client plays Reaction.sound after a purchase it made
	// (WorldObject::doReaction, DECOMPILED 0x10005a6d0); a refused one never
	// reaches doReaction. The client's own purchase sound (the UC/EC
	// conversion's choice, CURRENCY.md).
	out["sound"] = "interact.purchase";
	return out;
}

Rect2 SkinShop::glass() { return Rect2(GLASS_X0, GLASS_Y0, GLASS_X1 - GLASS_X0, GLASS_Y1 - GLASS_Y0); }

Dictionary SkinShop::stock(int64_t type) {
	const Skin *found = nullptr;
	for (const Skin &s : SKINS) if (s.type == type) found = &s;
	if (!found) return Dictionary();
	Array maps;
	maps.push_back("empty");
	maps.push_back(found->map);
	Dictionary drawmods, out;
	drawmods["imagemap"] = maps;
	out["vid"] = found->rig;
	out["drawmods"] = drawmods;
	out["animid"] = found->state;
	out["time"] = found->state_ms;
	// the pose's bounds centred on the glass's centre: where its feet go,
	// from the stand's feet
	Vector2 glass_centre((GLASS_X0 + GLASS_X1) * 0.5, (GLASS_Y0 + GLASS_Y1) * 0.5);
	Vector2 pose_centre((found->x0 + found->x1) * 0.5, (found->y0 + found->y1) * 0.5);
	out["offset"] = glass_centre - pose_centre;
	out["bounds"] = Rect2(found->x0, found->y0, found->x1 - found->x0, found->y1 - found->y0);
	return out;
}

String SkinShop::refusal(int64_t shell_type, const String &imagemap, int64_t uc, int64_t type) {
	Dictionary s = skin(type);
	if (s.is_empty()) return "unknown";
	if (shell_type == 0) return "spark";
	if (shell_type != int64_t(s["shell"])) return "shell";
	if (imagemap == String(s["map"])) return "worn";
	if (uc < PRICE) return "uc";
	return String();
}

Array SkinShop::owned(const Dictionary &character) { return owned_of(character); }

Dictionary SkinShop::buy(const Dictionary &character, int64_t type) {
	Dictionary out;
	out["ok"] = false;
	out["refund"] = (int64_t)0;
	out["first"] = false;
	Dictionary s = skin(type);
	if (s.is_empty()) { out["why"] = "unknown"; return out; }
	if (!character.has("charprops") || !character.has("accountprops")) { out["why"] = "loading"; return out; }
	Dictionary props = character["charprops"];
	String map = s["map"];
	int64_t shell = props.get("type", (int64_t)0);
	if (shell == 0) { out["why"] = "spark"; return out; }
	if (shell != int64_t(s["shell"])) { out["why"] = "shell"; return out; }
	// The client's own report (charprops and the paid UC) can reach the
	// server before the press: then the record already wears it and is
	// already charged.
	bool raced = String(props.get("imagemap", "")) == map;
	Array owned = owned_of(character);
	bool had = owned.has(map);
	if (!raced && !had && uc_of(character) < PRICE) { out["why"] = "uc"; return out; }
	Dictionary next = character.duplicate(true);
	set_map(next, map);
	if (had) out["refund"] = PRICE; // paid again in the client: given back
	else {
		if (!raced) set_uc(next, uc_of(character) - PRICE);
		owned.push_back(map);
		set_owned(next, owned);
		out["first"] = true;
	}
	out["ok"] = true;
	out["why"] = "";
	out["character"] = next;
	return out;
}

Dictionary SkinShop::wear(const Dictionary &character, const String &map) {
	Dictionary out;
	out["ok"] = false;
	if (!character.has("charprops")) { out["why"] = "loading"; return out; }
	Dictionary props = character["charprops"];
	int64_t shell = props.get("type", (int64_t)0);
	if (shell == 0) { out["why"] = "spark"; return out; }
	if (!map.is_empty()) {
		Dictionary s = skin_for_map(map);
		if (s.is_empty()) { out["why"] = "unknown"; return out; }
		if (shell != int64_t(s["shell"])) { out["why"] = "shell"; return out; }
		if (!owned_of(character).has(map)) { out["why"] = "unowned"; return out; }
	}
	if (String(props.get("imagemap", "")) == map) { out["why"] = "worn"; return out; }
	Dictionary next = character.duplicate(true);
	set_map(next, map);
	Dictionary boost;
	boost["stat"] = STAT_IMAGEMAP;
	boost["subtypestr"] = map;
	out["ok"] = true;
	out["why"] = "";
	out["character"] = next;
	out["boost"] = boost;
	return out;
}

void SkinShop::_bind_methods() {
	ClassDB::bind_static_method("SkinShop", D_METHOD("price"), &SkinShop::price);
	ClassDB::bind_static_method("SkinShop", D_METHOD("currency"), &SkinShop::currency);
	ClassDB::bind_static_method("SkinShop", D_METHOD("skins"), &SkinShop::skins);
	ClassDB::bind_static_method("SkinShop", D_METHOD("skin", "type"), &SkinShop::skin);
	ClassDB::bind_static_method("SkinShop", D_METHOD("skin_for_map", "map"), &SkinShop::skin_for_map);
	ClassDB::bind_static_method("SkinShop", D_METHOD("skin_at_stand", "stand"), &SkinShop::skin_at_stand);
	ClassDB::bind_static_method("SkinShop", D_METHOD("item_description", "type", "template_row"), &SkinShop::item_description);
	ClassDB::bind_static_method("SkinShop", D_METHOD("reaction", "type"), &SkinShop::reaction);
	ClassDB::bind_static_method("SkinShop", D_METHOD("stock", "type"), &SkinShop::stock);
	ClassDB::bind_static_method("SkinShop", D_METHOD("glass"), &SkinShop::glass);
	ClassDB::bind_static_method("SkinShop", D_METHOD("refusal", "shell_type", "imagemap", "uc", "type"), &SkinShop::refusal);
	ClassDB::bind_static_method("SkinShop", D_METHOD("owned", "character"), &SkinShop::owned);
	ClassDB::bind_static_method("SkinShop", D_METHOD("buy", "character", "type"), &SkinShop::buy);
	ClassDB::bind_static_method("SkinShop", D_METHOD("wear", "character", "map"), &SkinShop::wear);
}
