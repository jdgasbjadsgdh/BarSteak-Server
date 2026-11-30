#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

// Shell skins in Eschaton's EC shop. USER-REQUESTED 2026-11-16 (relayed by
// the main session): "can we add in duskwing and wilfire skins too? theres a
// shop in the game that lets u buy a skin for each shell that changes the
// shell's whole textures. let's just add in the skins".
//
// What the original client ships (MEASURED, base.m.bpb clip variants): the
// Wildfire rig (`soldier`) has a `berserker` image map that remaps 466 of its
// sprites, and the Duskwing rig (`assassin`) a `killer` map that remaps 524 --
// whole-body maps, against 6-138 for a hat. The Ironclad (`heavy`) and
// Fabricator (`fabricator`) rigs have no such map, so there are no skins for
// them (none invented).
//
// How live players wore them (MEASURED, the user's Eschaton and Vanquished
// captures): the avatar's DrawMods image maps were [weapon map, "berserker"]
// on a `soldier` and [weapon map, "killer"] on an `assassin`: the cosmetic
// slot hats use, so a skin and a hat are never worn together.
// characterUtil::getDrawMods (DECOMPILED Mac 1.14.6, 0x100068050) builds the
// list from the main weapon's map (or "empty") and then
// CharacterProperties.imagemap. PlayerCharacter::applyBoost (0x100026e20)
// sets that map from a StatBoost of stat 60 (STAT_IMAGEMAP) to its subtypestr,
// any string, an empty one included (the default look), and recalculates.
//
// Not in the recordings: the live shop and price. No captured catalogue item
// carries these maps (the bundled catalogue's stat-60 items are the eight
// hats), no recorded Eschaton stand sold one and no SBPE item audit bought
// one. So the items (10410, 10411, as the Santa hat's 10400), the stands (the
// EC shop's empty 152 and 155, beside the Santa hat's 149) and the price
// (25 UC, five hats' worth) are INFERRED.
//
// The purchase is a hat's (HatShop): an autoapply item whose only boost is
// STAT_IMAGEMAP, sold with an itempurchase reaction; the client refuses a
// Spark, another shell (usableby), the skin it is already wearing
// (canApply) and a short balance with `ui.error`, otherwise pays and puts it
// on itself, and only the press reaches the server. Unlike a hat, a skin is
// OWNED once bought (the account's record, `_simulator.skins`): a second
// press of an owned skin's stand is refunded, and `/skin` wears an owned
// skin or the default look again for free (a STAT_IMAGEMAP StatBoost).
class SkinShop : public godot::RefCounted {
	GDCLASS(SkinShop, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static int64_t price();
	static int64_t currency(); // 1: UC
	// Every skin: {type, name, map, shell (client type), shell_name, rig,
	// stand, price, currency}.
	static godot::Array skins();
	static godot::Dictionary skin(int64_t type);
	static godot::Dictionary skin_for_map(const godot::String &map);
	static godot::Dictionary skin_at_stand(int64_t stand);
	// The skin's ItemDescription from the live hat row `template_row`
	// (Repurposed Helmet, 278): autoapply, usableby its shell, its price and
	// currency, the rig as its picture, its only boost STAT_IMAGEMAP = map.
	static godot::Dictionary item_description(int64_t type, const godot::Dictionary &template_row);
	// The stand's interact reaction: {itempurchase: {price, currency,
	// itemprops {type}}, sound "interact.purchase"}.
	static godot::Dictionary reaction(int64_t type);
	// The stand's stock: the shell's rig wearing the skin in a pose that fits
	// the glass, centred on it: {vid, drawmods: {imagemap: ["empty", map]},
	// animid (the rig's state), time (its length, ms), offset (where its feet
	// go, from the stand's feet, logical px), bounds (the pose's, from its
	// feet)}.
	static godot::Dictionary stock(int64_t type);
	// The stand's glass (`lobby.merchantcover`), from the stand's feet.
	static godot::Rect2 glass();
	// Why a shell of client type `shell_type` wearing `imagemap` with `uc` UC
	// cannot buy `type`, "" when it can (the client's order): "unknown",
	// "spark", "shell", "worn", "uc".
	static godot::String refusal(int64_t shell_type, const godot::String &imagemap, int64_t uc, int64_t type);
	// The maps a stored character's account owns.
	static godot::Array owned(const godot::Dictionary &character);
	// A press of `type`'s stand: the client has paid and put it on. {ok, why,
	// character (charprops.imagemap = the map; owned += the map;
	// progress.uc - price the first time), refund (the price when it was
	// already owned: the server gives it back), first}. A record that already
	// wears the map (the client's own report came first) is not charged again.
	static godot::Dictionary buy(const godot::Dictionary &character, int64_t type);
	// `/skin`: wear an owned skin (`map`) or the default look (""). {ok, why
	// ("spark", "unknown", "shell", "unowned", "worn"), character, boost
	// {stat 60, subtypestr}}.
	static godot::Dictionary wear(const godot::Dictionary &character, const godot::String &map);
};
