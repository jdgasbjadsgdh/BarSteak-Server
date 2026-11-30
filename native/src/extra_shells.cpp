#include "extra_shells.h"
#include "hat_shop.h"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace {

constexpr int64_t TOASTER = 4;
constexpr int64_t ANCIENT = 6;

// Simulator item types (the live catalogue's run below 10000; this
// simulator's others: 10001.. families, 10200 keys, 10300 super stats,
// 10400 Santa hat, 10500 Superior implants).
constexpr int64_t KICK = 10601;
constexpr int64_t STAR = 10602;
constexpr int64_t TELEPORT = 10603;
// the upgraded attacks (USER-REQUESTED 2026-11-13): Ember (tier 2) and
// Amethyst (tier 3) Kick and Star
constexpr int64_t KICK2 = 10604, KICK3 = 10605, STAR2 = 10606, STAR3 = 10607;
constexpr int64_t ANCIENT_GUN = 10611;
constexpr int64_t ANCIENT_GRENADE = 10612;

constexpr int64_t SLOT_MAIN = 0x100, SLOT_SEC = 0x200, SLOT_SPECIAL = 0x300;
constexpr int64_t ITEMBUILD_EXOTIC = 1;
constexpr int64_t ITEMCLASS_GUN = 3, ITEMCLASS_GRENADE = 5, ITEMCLASS_TELEPORTTHROW = 15, ITEMCLASS_KICK = 17, ITEMCLASS_STAR = 18;
constexpr int64_t SLOT_BODY = 0x400, SLOT_MOB = 0x500, SLOT_INV = 0xF00;

Dictionary object(std::initializer_list<std::pair<const char *, Variant>> pairs) {
	Dictionary out;
	for (const auto &pair : pairs) out[pair.first] = pair.second;
	return out;
}

Array ints(std::initializer_list<int64_t> values) {
	Array out;
	for (int64_t value : values) out.push_back(value);
	return out;
}

Array named(std::initializer_list<const char *> names) {
	Array out;
	for (const char *n : names) out.push_back(object({{"name", String(n)}}));
	return out;
}

// The stat lists, one entry per MK. Field units are the client's own:
// walkspeed = the wiki's movement speed + 50, jumpspeed = jump height + 150,
// critchance in 1/100 %, critmult in % (MEASURED: the bundled live
// descriptions of 1/2/3/5 against the wiki tables).
//
// Toaster: the live game's own Character window and Status window for an
// MK I Toaster wearing Ultrites (USER-PROVIDED screenshots, 2026-11-13).
// DECOMPILED Mac 1.14.6: ProgressWindow::draw (0x1000c5440) passes each base
// stat (CharacterProperties, no gear) and the description's list to
// StatLine::setValue (0x1000cc8b0); the label is the value (speed - 50,
// jump - 150, crit / 100.0: StatLine::valToText 0x1000cc9d0); box i holds
// (list[i+1] - list[i]) / step pips, filled by (value - list[i]) / step,
// steps HP 2, ammo 1, damage 2, armor 1, speed 1, jump 1, crit 25,
// crit x 20 (StatLine::StatLine); a box of 0 pips is not drawn
// (StatBar::draw 0x1000cc320). The window read: HP 90, I-IV full at 5 pips
// each, V empty; ammo 4, I and III one pip each and full, II and IV not
// drawn, V empty; damage 0, armor 0, speed 40, jump 45, crit 2, crit x 3,
// every box empty. The Status window (armor 10, speed 50, jump 55, damage
// +20 %, crit 8 %, crit 4 x) is that plus Ultrites' live boosts (item 309:
// armor/jump/speed +10, damage +20 %, crit +6 %, crit damage +1 x) exactly.
// So MEASURED: HP 50 60 70 80 90 (column V not seen: 100 INFERRED); ammo
// 2 3 3 4 4 (then 5, INFERRED); MK I damage 0, armor 0, walkspeed 90,
// jumpspeed 195, critchance 200 (2 %), critmult 300 (3 x).
// Boost slots per mark (each box's pips; USER: "u can see based on how many
// slots it has"): HP 5 5 5 5 and ammo 1 0 1 0 are visible (dividers over the
// fill; no box at ammo II and IV). Every other box of the screenshot is
// empty: its dividers are dark on dark and the frame shows none (a shear-
// corrected pixel profile finds the HP boxes' 5 and nothing periodic in the
// 30 empty ones), so those rows only show >= 1 slot a mark. Their counts are
// INFERRED, uniform per mark as every live shell's are (slots x the fixed
// step, as player_stats.gd's tables): damage 5 (every shell), armor 3,
// speed 5, jump 5, crit 5, crit damage 3.
// Its size from its art: the `toaster` idle is 22.5 x 15 logical px against
// the Duskwing's 22.5 x 33 for a 26 x 62 box, so 26 x 28 (INFERRED).
Dictionary toaster_description() {
	return object({
		{"type", TOASTER}, {"w", (int64_t)26}, {"h", (int64_t)28},
		// MEASURED: these clips are in the client's base / ui packs
		{"vid", "toaster"}, {"auravid", "auratoaster"}, {"portraitvid", "ui.porttoaster"},
		{"maxhitpoints", ints({50, 60, 70, 80, 90, 100})},
		{"maxammo", ints({2, 3, 3, 4, 4, 5})},
		{"damagebonus", ints({0, 10, 20, 30, 40, 50})},
		{"armor", ints({0, 3, 6, 9, 12, 15})},
		{"walkspeed", ints({90, 95, 100, 105, 110, 115})},
		{"jumpspeed", ints({195, 200, 205, 210, 215, 220})},
		{"critchance", ints({200, 325, 450, 575, 700, 825})},
		{"critmult", ints({300, 360, 420, 480, 540, 600})},
		{"mainslots", ints({1})}, {"secslots", ints({1})}, {"impslots", ints({0, 1})}, {"invslots", ints({8})},
		// MEASURED: client/data/sfx/pc/toaster/{jump,hit,death}.ogg
		{"jumpsound", "pc.toaster.jump"}, {"hitsound", "pc.toaster.hit"}, {"deathsound", "pc.toaster.death"},
		{"startingitems", named({"Kick", "Star"})},
	});
}

// Ancient: the wiki's tutorial table (BARSTEAK_HANDOFF.md, Fandom
// "Ancient"): HP 1000, ammo 10, armor 0, speed 28, jump 24, damage 0 %,
// crit 0 %, crit damage 1.0 x, one column only; only Main and Second are used.
// vid: `tutorial.ancient` is the only Ancient clip the client has (tutorial
// pack; its states mirror the Wildfire rig's, with repeater / krepeater /
// arblast maps) -- INFERRED as the live description's vid. The client holds
// the tutorial pack only while a tutorial world is current
// (TextureLoader::loadCurrent), so elsewhere it draws nothing.
// Size: its idle art is 28 x 37 logical px, the Wildfire's 42 x 38 for a
// 30 x 70 box: 30 x 70 (INFERRED). No aura or portrait clip exists for it.
Dictionary ancient_description() {
	return object({
		{"type", ANCIENT}, {"w", (int64_t)30}, {"h", (int64_t)70},
		{"vid", "tutorial.ancient"},
		{"maxhitpoints", ints({1000})}, {"maxammo", ints({10})}, {"damagebonus", ints({0})},
		{"armor", ints({0})}, {"walkspeed", ints({78})}, {"jumpspeed", ints({174})},
		{"critchance", ints({0})}, {"critmult", ints({100})},
		{"mainslots", ints({1})}, {"secslots", ints({1})}, {"impslots", ints({0})}, {"invslots", ints({8})},
		{"hasspecialslot", false}, {"hasbodyslot", false}, {"hasmobslot", false},
		// MEASURED: client/data/sfx/pc/ancient/{jump,hit,death}.ogg
		{"jumpsound", "pc.ancient.jump"}, {"hitsound", "pc.ancient.hit"}, {"deathsound", "pc.ancient.death"},
		{"startingitems", named({"Ancient Gun", "Ancient Grenade"})},
	});
}

Array gear() {
	Array out;
	// Kick: ITEMCLASS_KICK. Damage INFERRED (no source): 20-30 a hit, the
	// third of a chain 60-90 (the client's own 300 %); the Duskwing's starter
	// Skein is 25-40. No stock loot art exists for it (MEASURED, 36 packs); its
	// icon is the client add-on's `loot-toaster-kick`, the stock `toaster`
	// clip's kick frame (USER-CHOSEN 2026-11-13, relayed: "Reuse client art";
	// research/tools/client_addons/build_toaster_icons.py). A client without
	// the add-on lacks the clip: an empty cell where worn, a cyan box as loot
	// (MEASURED for a missing loot clip, SUPERIOR_IMPLANTS.md test B).
	// An exotic: USER-REQUESTED 2026-11-21 (relayed): "also make the toaster
	// kicks an exotic item plz". build is ItemBuild (ITEMBUILD_STANDARD 0,
	// ITEMBUILD_EXOTIC 1; the wire schema), which every live exotic carries
	// (Skiff, Blink: build 1) and the client shows the item by (INFERRED:
	// exotic rank colour in its tooltip and on the ground). Not the Ember and
	// Amethyst Kicks: they stay standard tier-4/5 lines (chest_lines).
	out.push_back(object({{"type", KICK}, {"name", "Kick"}, {"build", (int64_t)ITEMBUILD_EXOTIC}, {"tier", (int64_t)1},
		{"itemclass", ITEMCLASS_KICK},
		{"slot", SLOT_MAIN}, {"usableby", ints({TOASTER})}, {"sound", "pc.toaster.kick"}, {"lootvid", "loot-toaster-kick"},
		{"obj", Array::make(object({{"mindamage", (int64_t)20}, {"maxdamage", (int64_t)30}}))}}));
	// Star: ITEMCLASS_STAR, 1 ammo, 3 s invulnerable with contact damage every
	// 100 ms (all DECOMPILED); the damage INFERRED: 10-15 a touch. A
	// secondary on this server: USER-STATED 2026-11-13 (relayed): "in this
	// version of the server, the toaster's special should be its secondary".
	// PlayerCharacter::doSec (0x100028730) uses the 0x200 item with input 0x40,
	// and Star::doUse ignores its input (it needs only ammo and a Toaster), so
	// the secondary key fires it; the client equips an item only in its
	// description's slot.
	out.push_back(object({{"type", STAR}, {"name", "Star"}, {"tier", (int64_t)1}, {"itemclass", ITEMCLASS_STAR},
		{"slot", SLOT_SEC}, {"usableby", ints({TOASTER})}, {"sound", "pc.toaster.star"}, {"lootvid", "loot-toaster-star"},
		{"obj", Array::make(object({{"mindamage", (int64_t)10}, {"maxdamage", (int64_t)15}}))}}));
	// The upgraded attacks. USER-REQUESTED 2026-11-13 (relayed): "Add more
	// toaster attacks, 2 levels, one with 2 times as much range and damage as
	// the stock, the other with 2.5. also make the new attacks have different
	// colours".
	// * Damage: the item's obj min/max, which the client reads itself
	//   (DECOMPILED Kick::doUse 0x1000470d0 and Star::doUse 0x10004bfc0 both
	//   take Item::getDamageGenerator(0); the third kick scales it to 300 %;
	//   the Star's touch uses it again every 100 ms, Toaster::getPlayerDamage):
	//   2x and 2.5x the stock's (Kick 20-30, Star 10-15, themselves INFERRED).
	// * Range: NOT an item field in the original client. The Kick passes no
	//   EmitObjs to its AttackAction (its reach is the `toaster` clip's own hit
	//   boxes, the same for every Kick; the 100 it passes is the animation's
	//   speed), and Toaster::doStar ignores the obj field Star::doUse gives it
	//   (its 3 s is the constant 0xbb8 and its area the `toasterstar` clip's
	//   boxes). So these tiers raise damage only; range would need a client
	//   module change.
	// * Colour: the item's imagemap names a map the client add-on adds to the
	//   stock clips (build_toaster_tiers.py), as the stock weapon tiers do
	//   (Compound..Aerolith Repeater: aaid krepeater, imagemap repeater2..5).
	//   `kick<t>` recolours the `toaster` clip's effects; `star<t>` the
	//   `toasterstar` and `auratoasterstar` ones (whether the client applies a
	//   secondary's imagemap is not established: only main items carry one live).
	struct Tier { int64_t kick, star, tier; const char *word, *map_kick, *map_star; int64_t kick_min, kick_max, star_min, star_max; };
	const Tier tiers[] = {{KICK2, STAR2, 2, "Ember", "kick2", "star2", 40, 60, 20, 30},
	                      {KICK3, STAR3, 3, "Amethyst", "kick3", "star3", 50, 75, 25, 38}};
	for (const Tier &t : tiers) {
		out.push_back(object({{"type", t.kick}, {"name", String(t.word) + " Kick"}, {"tier", t.tier}, {"itemclass", ITEMCLASS_KICK},
			{"slot", SLOT_MAIN}, {"usableby", ints({TOASTER})}, {"sound", "pc.toaster.kick"}, {"imagemap", t.map_kick},
			{"lootvid", "loot-toaster-kick" + String::num_int64(t.tier)},
			{"obj", Array::make(object({{"mindamage", t.kick_min}, {"maxdamage", t.kick_max}}))}}));
		out.push_back(object({{"type", t.star}, {"name", String(t.word) + " Star"}, {"tier", t.tier}, {"itemclass", ITEMCLASS_STAR},
			{"slot", SLOT_SEC}, {"usableby", ints({TOASTER})}, {"sound", "pc.toaster.star"}, {"imagemap", t.map_star},
			{"lootvid", "loot-toaster-star" + String::num_int64(t.tier)},
			{"obj", Array::make(object({{"mindamage", t.star_min}, {"maxdamage", t.star_max}}))}}));
	}
	// Teleport: ITEMCLASS_TELEPORTTHROW. USER-ASKED 2026-11-13 (relayed):
	// "also doesnt the toaster have a telporting ability?". DECOMPILED
	// (TeleportThrow::doUse 0x10004c110, TeleportObj::internalUpdate
	// 0x10004c550): a dash input (DASHLEFT/RIGHT/UP 0x400/0x800/0x1000)
	// throws a `teleportthrow` beacon at 235/305/270 degrees; when it ends the
	// thrower is set to its position (setAttached(null), x and y), so the
	// teleport is the client's own; a dash before it lands drops the old one.
	// No ammo, no animation. Toaster::hitDash sends dash input to the special
	// slot, and TeleportThrow::doUse acts only on those dash bits: from the
	// secondary key (doSec's 0x40) it does nothing, so unlike the Star it can
	// only be a special (equipped by the player; the special slot starts
	// empty). No live item uses the
	// class and nothing names it the Toaster's: INFERRED. Speed and lifetime
	// are the Duskwing's Acrotic Warp's (live type 42: 240, 400 ms); the box
	// the `teleportthrow` clip's 34 x 33 logical px (MEASURED base).
	out.push_back(object({{"type", TELEPORT}, {"name", "Teleport"}, {"tier", (int64_t)1}, {"itemclass", ITEMCLASS_TELEPORTTHROW},
		{"slot", SLOT_SPECIAL}, {"usableby", ints({TOASTER})}, {"lootvid", "loot-toaster-teleport"},
		{"obj", Array::make(object({{"vid", "teleportthrow"}, {"w", (int64_t)34}, {"h", (int64_t)34}, {"speed", (int64_t)240}, {"lifetime", (int64_t)400}}))}}));
	// Ancient Gun: the wiki's damage 300-500, speed 300, lifetime 256 -- the
	// live Kantikoy Repeater's projectile exactly (type 31: krepeater 14 x 14,
	// speed 300, lifetime 256, angle 24, jitter 12, heat 5000), so that
	// family with the wiki's damage. Art from base (`krepeater`,
	// `loot-krepeater`), the sound the client's own pc.ancient.krepeater.
	out.push_back(object({{"type", ANCIENT_GUN}, {"name", "Ancient Gun"}, {"tier", (int64_t)1}, {"itemclass", ITEMCLASS_GUN},
		{"slot", SLOT_MAIN}, {"usableby", ints({ANCIENT})}, {"lootvid", "loot-krepeater"}, {"aaid", "krepeater"},
		{"imagemap", "krepeater"}, {"emitsound", "pc.ancient.krepeater"}, {"jitter", (int64_t)12}, {"maxheat", (int64_t)5000},
		{"unhitcancel", true},
		{"obj", Array::make(object({{"vid", "krepeater"}, {"w", (int64_t)14}, {"h", (int64_t)14}, {"mindamage", (int64_t)300},
			{"maxdamage", (int64_t)500}, {"lifetime", (int64_t)256}, {"speed", (int64_t)300}, {"angle", (int64_t)24}}))}}));
	// Ancient Grenade: the wiki's damage 4000-8000 on the live Frag family's
	// shape (Improved Frag, type 38: bomb 10 x 10, 2000 ms, speed 156; blast
	// 50 x 50, 300 ms), base art `frag` / `fragx` / `loot-frag`, and the
	// client's pc.ancient.throw / pc.ancient.fragx.
	Array grenade;
	grenade.push_back(object({{"vid", "frag"}, {"w", (int64_t)10}, {"h", (int64_t)10}, {"lifetime", (int64_t)2000}, {"speed", (int64_t)156}}));
	grenade.push_back(object({{"vid", "fragx"}, {"w", (int64_t)50}, {"h", (int64_t)50}, {"mindamage", (int64_t)4000},
		{"maxdamage", (int64_t)8000}, {"lifetime", (int64_t)300}, {"createsound", "pc.ancient.fragx"}}));
	out.push_back(object({{"type", ANCIENT_GRENADE}, {"name", "Ancient Grenade"}, {"tier", (int64_t)1}, {"itemclass", ITEMCLASS_GRENADE},
		{"slot", SLOT_SEC}, {"usableby", ints({ANCIENT})}, {"lootvid", "loot-frag"}, {"emitsound", "pc.ancient.throw"},
		{"obj", grenade}}));
	return out;
}

int64_t first(const Dictionary &description, const char *field) {
	Array list = description.get(field, Array());
	return list.is_empty() ? 0 : int64_t(list[0]);
}

} // namespace

int64_t ExtraShells::toaster_type() { return TOASTER; }
int64_t ExtraShells::ancient_type() { return ANCIENT; }
bool ExtraShells::is_extra(int64_t type) { return type == TOASTER || type == ANCIENT; }

String ExtraShells::name(int64_t type) {
	if (type == TOASTER) return "Toaster";
	if (type == ANCIENT) return "Ancient";
	return String();
}

int64_t ExtraShells::type_named(const String &word) {
	String w = word.strip_edges().to_lower();
	if (w == "toaster") return TOASTER;
	if (w == "ancient") return ANCIENT;
	return 0;
}

Array ExtraShells::character_descriptions() {
	Array out;
	out.push_back(toaster_description());
	out.push_back(ancient_description());
	return out;
}

Array ExtraShells::item_descriptions() { return gear(); }

Array ExtraShells::item_types() { return ints({KICK, STAR, TELEPORT, KICK2, STAR2, KICK3, STAR3, ANCIENT_GUN, ANCIENT_GRENADE}); }

int64_t ExtraShells::gear_by_name(const String &name) {
	String wanted = name.strip_edges().to_lower();
	Array all = gear();
	for (int64_t i = 0; i < all.size(); ++i) {
		Dictionary item = all[i];
		if (String(item["name"]).to_lower() == wanted) return item["type"];
	}
	return 0;
}

PackedStringArray ExtraShells::item_lines(Object *server, const String &slot) {
	Array descriptions;
	if (server != nullptr && server->has_method("item_description")) {
		for (int64_t type = 1; type < 20000; ++type) {
			Dictionary item = server->call("item_description", type);
			if (!item.is_empty()) descriptions.append(item);
		}
	}
	return catalogue_item_lines(descriptions, slot);
}

PackedStringArray ExtraShells::catalogue_item_lines(const Array &descriptions, const String &slot) {
	// the slots in /wildfire items' order (admin_commands.gd LIST_SLOTS) and
	// their item slot numbers (ItemDescription.slot)
	struct Row { const char *key, *label; int64_t slot; };
	static const Row ROWS[] = {{"main", "Main", 0x100}, {"second", "Second", 0x200}, {"special", "Special", 0x300},
		{"mobility", "Mobility", 0x500}, {"body", "Body", 0x400}, {"implant", "Implant", 0x600}, {"hats", "Hats", 0}};
	String wanted = slot.strip_edges().to_lower();
	if (wanted == "hat") wanted = "hats";
	if (wanted == "secondary") wanted = "second";
	bool known = wanted.is_empty();
	for (const Row &row : ROWS) known = known || wanted == row.key;
	PackedStringArray lines;
	if (!known) return lines;
	lines.push_back("Toaster items");
	// the catalogue once, by slot (live and this simulator's descriptions;
	// one name once, in type order)
	std::map<int64_t, PackedStringArray> names;
	std::map<int64_t, std::set<std::string>> seen;
	for (int64_t i = 0; i < descriptions.size(); ++i) {
		const Dictionary item = descriptions[i];
		int64_t at = item.get("slot", 0);
		if (at < 0x100 || at > 0x600 || (at & 0xff) != 0) continue;
		Array usable = item.get("usableby", Array());
		if (!usable.is_empty() && !usable.has(TOASTER)) continue;
		String name = item.get("name", "");
		if (name.is_empty() || !seen[at].insert(name.to_lower().utf8().get_data()).second) continue;
		names[at].push_back(name);
	}
	// the hats it can wear (HatShop's table names it; the Santa hat is anyone's)
	PackedStringArray hats;
	Dictionary santa = HatShop::hat(10400);
	if (!santa.is_empty()) hats.push_back(String(santa.get("name", "")));
	Array table = HatShop::hats();
	for (int64_t i = 0; i < table.size(); ++i) {
		Dictionary hat = table[i];
		if (Array(hat.get("usableby", Array())).has(TOASTER)) hats.push_back(String(hat.get("name", "")));
	}
	for (const Row &row : ROWS) {
		if (!wanted.is_empty() && wanted != row.key) continue;
		const PackedStringArray &list = row.slot ? names[row.slot] : hats;
		if (!list.is_empty()) lines.push_back(String(row.label) + ": " + String(", ").join(list));
	}
	if (lines.size() == 1) lines.push_back("  none yet");
	return lines;
}

namespace {
constexpr int64_t ITEMCLASS_BOOSTER = 21;
}

bool ExtraShells::is_booster(const Dictionary &item) {
	return int64_t(item.get("itemclass", 0)) == ITEMCLASS_BOOSTER && String(item.get("name", "")).to_lower().contains("booster");
}

// Round 25 (USER-REQUESTED 2026-11-14, relayed: "make toaster able to use
// booster and make it functional"): Boosters are the Toaster's again, so
// nothing is moved; kept for StarBreakServer::prepared_player, which logs
// whatever this returns (nothing now).
Dictionary ExtraShells::unequip_boosters(const Dictionary &character) {
	return object({{"character", character}, {"moved", Array()}, {"kept", Array()}});
}

Array ExtraShells::abilities(int64_t type) {
	Array out;
	if (type != TOASTER) return out;
	// Kick::doUse / KickAction: SLASH 1, 2, 3, the third at 300 %
	out.push_back("Kick (Main): a three-kick combo. The third kick hits three times as hard.");
	// Toaster::doStar / internalUpdate: 1 ammo, INVULNERABLE, toasterstar for
	// 3 s, contact damage again every 100 ms
	out.push_back("Star (Second): costs 1 ammo. For 3 seconds you are an invulnerable star that hurts whatever you touch, again every 0.1 s.");
	// Toaster::hitDash -> TeleportThrow::doUse (dash bits only), TeleportObj:
	// the thrower is moved to it when it ends; a new dash drops the old one
	out.push_back("Teleport (Special): dash to throw a beacon, and you teleport to it when it stops. Dashing again throws a new one.");
	// ExtraShells.install (USER-REQUESTED 2026-11-13)
	// Boosters and Gliders (Round 25): the client modules fly them on a
	// Toaster in its own air pose (its clip has no `booster` state)
	out.push_back("A Toaster can wear any body or mobility gear, Boosters and Gliders included (jump in the air to boost).");
	return out;
}

bool ExtraShells::blocks_interact(const Dictionary &props) {
	return String(props.get("vid_", props.get("vid", ""))) == "toasterstar";
}

Array ExtraShells::tier_boosts(int64_t type) {
	Array out;
	if (type != KICK2 && type != KICK3) return out;
	for (const auto &boost : {std::pair<int64_t, int64_t>{24, 500}, {25, 200}, {50, 1}, {51, 1}})
		out.push_back(object({{"stat", boost.first}, {"val", boost.second}}));
	return out;
}

namespace {
// The stat of a StatBoost as the server keeps it: an int, or an enum value
// ({"value": n}) as a decoded message gives it.
int64_t boost_stat(const Variant &boost) {
	Variant stat = Dictionary(boost).get("stat", Variant());
	if (stat.get_type() == Variant::DICTIONARY) return int64_t(Dictionary(stat).get("value", 0));
	return int64_t(stat);
}
// The tier Kicks' modifiers as /give names them: the Duskwing Skein's
// aliases (item_database.gd _skein_modifiers), the label, the stat.
struct Modifier { const char *label; int64_t stat; std::initializer_list<const char *> names; };
const Modifier MODIFIERS[] = {
	{"Crit Chance", 24, {"crit chance", "critical chance", "critchance", "cc"}},
	{"Crit Damage", 25, {"crit damage", "critical damage", "critdamage", "cd"}},
	{"Leech", 50, {"leech", "life steal", "lifesteal"}},
	{"Extra Hit", 51, {"extra hit", "extrahit", "hit"}},
};
// The step (one modifier's value) of `stat` on a tier Kick (tier_boosts).
int64_t tier_step(int64_t type, int64_t stat) {
	Array table = ExtraShells::tier_boosts(type);
	for (int64_t i = 0; i < table.size(); ++i)
		if (int64_t(Dictionary(table[i])["stat"]) == stat) return Dictionary(table[i])["val"];
	return 0;
}
} // namespace

Dictionary ExtraShells::kick_bonus(const Dictionary &character) {
	Dictionary out = object({{"extra_hit", (int64_t)0}, {"leech", (int64_t)0}});
	Dictionary props = character.get("charprops", Dictionary());
	if (int64_t(props.get("type", 0)) != TOASTER) return out;
	Array items = props.get("items", Array());
	for (int64_t i = 0; i < items.size(); ++i) {
		if (items[i].get_type() != Variant::DICTIONARY) continue;
		Dictionary item = items[i];
		if (int64_t(item.get("slotpos", -1)) != 0x100) continue;
		int64_t type = item.get("type", 0);
		if (type != KICK2 && type != KICK3) continue;
		// the item's own modifiers, each at most the one step /give gives
		// (a client reports this record: no more than a real roll counts)
		Array boosts = item.get("statboosts", Array());
		for (int64_t k = 0; k < boosts.size(); ++k) {
			int64_t stat = boost_stat(boosts[k]), val = Dictionary(boosts[k]).get("val", 0);
			if (stat == 51) out["extra_hit"] = std::clamp<int64_t>(val, 0, tier_step(type, 51));
			if (stat == 50) out["leech"] = std::clamp<int64_t>(val, 0, tier_step(type, 50));
		}
	}
	return out;
}

Dictionary ExtraShells::gear_item(int64_t type) { return object({{"type", type}}); }

Dictionary ExtraShells::give_gear(const String &text) {
	Dictionary out = object({{"type", (int64_t)0}, {"name", ""}, {"item", Dictionary()}, {"named", Array()}, {"error", ""}});
	PackedStringArray words = text.strip_edges().to_lower().split(" ", false);
	// the longest run of leading words that names a piece of the gear
	int64_t type = 0, used = 0;
	for (int64_t n = words.size(); n >= 1 && !type; --n) {
		type = gear_by_name(String(" ").join(words.slice(0, n)));
		if (type) used = n;
	}
	if (!type) return out;
	out["type"] = type;
	Array all = gear();
	for (int64_t g = 0; g < all.size(); ++g) if (int64_t(Dictionary(all[g])["type"]) == type) out["name"] = Dictionary(all[g])["name"];
	Dictionary item = gear_item(type);
	Array boosts, named;
	std::set<int64_t> have;
	int64_t at = used;
	while (at < words.size()) {
		const Modifier *found = nullptr;
		int64_t span = 0;
		for (const Modifier &m : MODIFIERS)
			for (const char *name : m.names) {
				int64_t n = String(name).split(" ").size();
				if (n > span && at + n <= words.size() && String(" ").join(words.slice(at, at + n)) == name) { found = &m; span = n; }
			}
		String word = words[at];
		if (!found) { out["error"] = "Unknown modifier '" + word + "'. The Ember and Amethyst Kicks take crit chance, crit damage, leech and extra hit."; return out; }
		int64_t step = tier_step(type, found->stat);
		if (!step) { out["error"] = "The " + String(out.get("name", "")) + " takes no modifiers: only the Ember and Amethyst Kicks do."; return out; }
		if (have.count(found->stat)) { out["error"] = String(found->label) + " is already on it (once each)."; return out; }
		have.insert(found->stat);
		boosts.push_back(object({{"stat", found->stat}, {"val", step}}));
		named.push_back(String(found->label));
		at += span;
	}
	if (!boosts.is_empty()) item["statboosts"] = boosts;
	out["item"] = item;
	out["named"] = named;
	return out;
}

// A shell's perf kit holds its best weapons with their typed modifiers at
// their maximum, as the four shells' do (admin_commands.gd preset_gear: the
// old default save's rolls, PERF_EXTRA_GEAR). USER-REQUESTED 2026-11-14
// (relayed): "also plz make the perf toaster chest have the correct items" --
// the Toaster's best are the Amethyst (tier 3) Kick and Star; the Kick with
// every modifier /give can put on it, each at its one step (tier_boosts: the
// most kick_bonus counts), the Star with none (it takes none), and the
// Teleport. The body, mobility and implant gear is the shells' kits'
// (RetailGame._preset_items).
Dictionary ExtraShells::chest_spawn_split(const String &text) {
	Dictionary out = object({{"rest", text}, {"gear", Array()}, {"names", Array()}, {"error", ""}});
	PackedStringArray words = text.strip_edges().trim_prefix("/").split(" ", false);
	if (words.size() < 2 || words[0].to_lower() != "spawn" || words[1].to_lower() != "chest") return out;
	// a Toaster gear name of `n` words at `at` (the longest, two words first)
	auto gear_at = [&](int64_t at) -> int64_t {
		for (int64_t n = 2; n >= 1; --n)
			if (at + n <= words.size() && gear_by_name(String(" ").join(words.slice(at, at + n)).to_lower())) return n;
		return 0;
	};
	// a modifier name give_gear knows, of `n` words at `at`
	auto modifier_at = [&](int64_t at) -> int64_t {
		int64_t best = 0;
		for (const Modifier &m : MODIFIERS)
			for (const char *name : m.names) {
				int64_t n = String(name).split(" ").size();
				if (n > best && at + n <= words.size() && String(" ").join(words.slice(at, at + n)).to_lower() == name) best = n;
			}
		return best;
	};
	PackedStringArray rest;
	rest.push_back(words[0]);
	rest.push_back(words[1]);
	Array gear, names;
	int64_t at = 2;
	while (at < words.size()) {
		int64_t n = gear_at(at);
		if (!n) { rest.push_back(words[at]); ++at; continue; }
		int64_t end = at + n;
		while (end < words.size() && !gear_at(end)) {
			int64_t m = modifier_at(end);
			if (!m) break;
			end += m;
		}
		Dictionary given = give_gear(String(" ").join(words.slice(at, end)));
		if (!String(given["error"]).is_empty()) { out["error"] = given["error"]; return out; }
		gear.push_back(given["item"]);
		Array named = given["named"];
		String label = given["name"];
		if (!named.is_empty()) {
			PackedStringArray parts;
			for (int64_t i = 0; i < named.size(); ++i) parts.push_back(String(named[i]));
			label += " (" + String(", ").join(parts) + ")";
		}
		names.push_back(label);
		at = end;
	}
	if (gear.is_empty()) return out;
	out["rest"] = "/" + String(" ").join(rest);
	out["gear"] = gear;
	out["names"] = names;
	return out;
}

Array ExtraShells::chest_lines(int64_t gear_tier) {
	// the stock Kick is an exotic since 2026-11-21 (chest_exotics)
	if (gear_tier == 1) return ints({STAR, TELEPORT});
	if (gear_tier == 4) return ints({KICK2, STAR2});
	if (gear_tier == 5) return ints({KICK3, STAR3});
	return Array();
}

Dictionary ExtraShells::chest_exotics(const String &family) {
	Dictionary out;
	if (family == "efb" || family == "fb" || family == "eff") out[KICK] = (int64_t)1;
	return out;
}

Dictionary ExtraShells::chest_item(int64_t type, int64_t mods, int64_t seed) {
	Dictionary item = gear_item(type);
	Array table = tier_boosts(type);
	if (table.is_empty() || mods <= 0) return item;
	// `mods` distinct modifiers of the four, chosen by `seed` (a partial
	// Fisher-Yates over a small LCG)
	std::vector<int64_t> order;
	for (int64_t i = 0; i < table.size(); ++i) order.push_back(i);
	uint64_t state = uint64_t(seed) * 6364136223846793005ull + 1442695040888963407ull;
	int64_t count = std::min<int64_t>(mods, table.size());
	Array boosts;
	for (int64_t i = 0; i < count; ++i) {
		state = state * 6364136223846793005ull + 1442695040888963407ull;
		int64_t j = i + int64_t((state >> 33) % uint64_t(order.size() - i));
		std::swap(order[i], order[j]);
		boosts.push_back(Dictionary(table[order[i]]).duplicate());
	}
	item["statboosts"] = boosts;
	return item;
}

Array ExtraShells::perf_gear(int64_t type) {
	Array out;
	if (type == TOASTER) {
		Dictionary kick = gear_item(KICK3);
		kick["statboosts"] = tier_boosts(KICK3);
		out.push_back(kick);
		out.push_back(gear_item(STAR3));
		out.push_back(gear_item(TELEPORT));
	}
	else if (type == ANCIENT) for (int64_t t : {ANCIENT_GUN, ANCIENT_GRENADE}) out.push_back(object({{"type", t}}));
	return out;
}

Dictionary ExtraShells::starter(int64_t type, int64_t charid) {
	if (!is_extra(type)) return Dictionary();
	Dictionary d = type == TOASTER ? toaster_description() : ancient_description();
	Dictionary props;
	props["charid"] = charid;
	props["type"] = type;
	for (const char *field : {"maxhitpoints", "maxammo", "armor", "walkspeed", "jumpspeed", "critchance", "critmult", "damagebonus",
			"mainslots", "secslots", "impslots", "invslots"})
		props[field] = first(d, field);
	props["hitpoints"] = props["maxhitpoints"];
	props["ammo"] = props["maxammo"];
	// The Toaster's implant slot comes unlocked. USER-REPORTED 2026-11-13
	// (relayed): "shell should be able to use ultrites / i mean toaster"; a
	// fresh one had impslots 0, so the client refused every implant. The
	// retail Toaster of the screenshots wore Ultrites (its Status window is its
	// base plus Ultrites' boosts), and every shell of the user's own profile has
	// its slot. DECIDED here (a Home station shell still starts without one,
	// earned with the live Implant Slot item, type 51: STAT_IMPSLOT level 1,
	// which PlayerCharacter::applyBoostToStat caps at impslots_[1] = 1 for the
	// Toaster too). The Ancient keeps none: impslots_ {0} (wiki: only Main and
	// Second).
	if (type == TOASTER) props["impslots"] = (int64_t)1;
	Array items;
	if (type == TOASTER) {
		items.push_back(object({{"type", KICK}, {"slotpos", SLOT_MAIN}}));
		items.push_back(object({{"type", STAR}, {"slotpos", SLOT_SEC}}));
		// the Teleport equipped as its special (0x300, which Toaster::hitDash
		// uses). USER-REPORTED 2026-11-13 (relayed): "I didnt spawn with teh
		// special"; it used to start in the first inventory slot.
		items.push_back(object({{"type", TELEPORT}, {"slotpos", SLOT_SPECIAL}}));
	} else {
		items.push_back(object({{"type", ANCIENT_GUN}, {"slotpos", SLOT_MAIN}}));
		items.push_back(object({{"type", ANCIENT_GRENADE}, {"slotpos", SLOT_SEC}}));
	}
	props["items"] = items;
	return props;
}

// characterUtil::mk (DECOMPILED 0x100067d90): for each stat, how many of the
// list's later columns the value reaches, capped at the last index; the
// lowest of them.
int64_t ExtraShells::mark(const Dictionary &charprops) {
	int64_t type = charprops.get("type", 0);
	if (!is_extra(type)) return 0;
	Dictionary d = type == TOASTER ? toaster_description() : ancient_description();
	int64_t lowest = 5;
	for (const char *field : {"maxhitpoints", "maxammo", "damagebonus", "armor", "walkspeed", "jumpspeed", "critchance", "critmult"}) {
		Array list = d.get(field, Array());
		int64_t value = charprops.get(field, first(d, field)), index = 0;
		while (index < list.size() - 1 && int64_t(list[index + 1]) <= value) ++index;
		if (index < lowest) lowest = index;
	}
	return lowest + 1;
}

Dictionary ExtraShells::install(Object *server) {
	Dictionary result = object({{"ok", false}, {"why", ""}, {"characters", (int64_t)0}, {"items", (int64_t)0}});
	if (server == nullptr || !server->has_method("register_character_description") || !server->has_method("register_item_description")) {
		result["why"] = "server";
		return result;
	}
	int64_t characters = 0, items = 0;
	Array descriptions = character_descriptions();
	for (int64_t i = 0; i < descriptions.size(); ++i)
		if (bool(server->call("register_character_description", descriptions[i]))) ++characters;
	Array kit = item_descriptions();
	for (int64_t i = 0; i < kit.size(); ++i) {
		Dictionary item = kit[i];
		if (!Dictionary(server->call("item_description", item["type"])).is_empty()) { ++items; continue; }
		if (bool(server->call("register_item_description", item))) ++items;
	}
	// "let toaster use ALL mobility and body" (USER-REQUESTED 2026-11-13,
	// relayed): every body (0x400) and mobility (0x500) item whose usableby
	// names shells gets the Toaster too -- the live ones and this simulator's
	// (registered before this). The client refuses an item whose usableby
	// lacks the shell (PlayerCharacter::canApply 0x100026130; empty: anyone).
	// Their own code has no shell check (DECOMPILED: Booster and PetCreator
	// cast to no shell class), so a Toaster flies Gliders and Boosters and
	// keeps Blockers as their own shells do.
	int64_t amended = 0;
	if (server->has_method("replace_item_description")) {
		for (int64_t type = 1; type < 20000; ++type) {
			Dictionary item = server->call("item_description", type);
			if (item.is_empty()) continue;
			int64_t slot = item.get("slot", 0);
			if (slot != SLOT_BODY && slot != SLOT_MOB) continue;
			Array usable = item.get("usableby", Array());
			// Boosters too again (Round 25, USER-REQUESTED 2026-11-14, relayed:
			// "make toaster able to use booster and make it functional"; Round 9's
			// "make toaster not able to use booster" undone): every booster-class
			// item (21: Gliders 105, Volatile Gliders 106, Overloaded Boosters
			// 274, Boosters 277, live IC/FB) names the Toaster as the rest do.
			// Booster::doUse needs a `booster` state in the wearer's clip, which
			// the `toaster` clip lacks: the client modules supply its own air
			// pose (retail_menu.cpp booster_use, research/docs/
			// TOASTER_ANCIENT_SHELLS.md "Round 25").
			if (usable.is_empty() || usable.has(TOASTER)) continue;
			Dictionary next = item.duplicate(true);
			Array widened = usable.duplicate();
			widened.push_back(TOASTER);
			next["usableby"] = widened;
			if (bool(server->call("replace_item_description", next))) ++amended;
		}
	}
	// The hats a Toaster may wear (HatShop's table names it: the Red Beret; the
	// Santa hat's usableby is empty, anyone): their live descriptions gain it,
	// as the client checks usableby before buying (canApply).
	int64_t hats = 0;
	if (server->has_method("replace_item_description")) {
		Array table = HatShop::hats();
		for (int64_t i = 0; i < table.size(); ++i) {
			Dictionary hat = table[i];
			if (!Array(hat.get("usableby", Array())).has(TOASTER)) continue;
			Dictionary item = server->call("item_description", hat["type"]);
			Array usable = item.get("usableby", Array());
			if (item.is_empty() || usable.is_empty() || usable.has(TOASTER)) continue;
			Dictionary next = item.duplicate(true);
			Array widened = usable.duplicate();
			widened.push_back(TOASTER);
			next["usableby"] = widened;
			if (bool(server->call("replace_item_description", next))) ++hats;
		}
	}
	result["characters"] = characters;
	result["items"] = items;
	result["toaster_gear"] = amended;
	result["toaster_hats"] = hats;
	result["ok"] = characters == descriptions.size() && items == kit.size();
	if (!bool(result["ok"])) result["why"] = "register";
	return result;
}

Dictionary ExtraShells::manifest(const Dictionary &character, int64_t type, int64_t charid) {
	Dictionary result = object({{"ok", false}, {"why", ""}, {"character", character}});
	if (!is_extra(type)) { result["why"] = "type"; return result; }
	if (!character.has("charprops") || !character.has("accountprops")) { result["why"] = "loading"; return result; }
	if (int64_t(Dictionary(character["charprops"]).get("type", 0)) != 0) { result["why"] = "not_spark"; return result; }
	Dictionary next = character.duplicate(true);
	next["charprops"] = starter(type, charid);
	next["playertype"] = (int64_t)1;
	Dictionary simulator = next.get("_simulator", Dictionary());
	for (const char *key : {"lost_shell", "lost_shell_type", "lost_max_health"}) simulator.erase(key);
	next["_simulator"] = simulator;
	result["ok"] = true;
	result["character"] = next;
	return result;
}

Dictionary ExtraShells::set_mark(const Dictionary &charprops, int64_t mark) {
	Dictionary result = object({{"ok", false}, {"why", ""}, {"charprops", charprops}, {"max", (int64_t)0}});
	int64_t type = charprops.get("type", 0);
	if (!is_extra(type)) { result["why"] = "type"; return result; }
	Dictionary d = type == TOASTER ? toaster_description() : ancient_description();
	int64_t top = Array(d.get("maxhitpoints", Array())).size();
	result["max"] = top;
	if (mark < 1 || mark > top) { result["why"] = "range"; return result; }
	if (ExtraShells::mark(charprops) == mark) { result["why"] = "same"; return result; }
	Dictionary next = charprops.duplicate(true);
	for (const char *field : {"maxhitpoints", "maxammo", "damagebonus", "armor", "walkspeed", "jumpspeed", "critchance", "critmult"}) {
		Array list = d.get(field, Array());
		next[field] = list[MIN(mark, list.size()) - 1];
	}
	next["hitpoints"] = next["maxhitpoints"];
	next["ammo"] = next["maxammo"];
	result["ok"] = true;
	result["charprops"] = next;
	return result;
}

Dictionary ExtraShells::dispenser(int64_t type) {
	if (type != TOASTER) return Dictionary();
	// `box`: the short home.toasterdispenser's tank, 64 x 78 (INFERRED from its
	// bounds x -66.5..67.5, y -76..1), which the Home station keeps.
	// `spawner_box`: the tall tube's body, 64 x 96 (`toasterspawner`'s tube
	// front spans x -28.5..31.5, y -95..0 logical px, MEASURED; the Home
	// screens' interact box is 64 x 96 too): the /spawn toaster copies' press
	// box, whatever art a client gets (a Spark floats; in front of the tall
	// tube it was above a 78 px box).
	// `vid` is the add-on's `toasterspawner`, the Home dispensers' own frame
	// (one state, 15 frames, 990 ms); the Home station (retail_toaster_station.gd)
	// draws `home_vid`. Each copy picks per client: dispenser_art.
	return object({{"vid", "toasterspawner"}, {"home_vid", "home.toasterdispenser"}, {"state", (int64_t)0},
		{"duration", (int64_t)990}, {"box", Rect2(-32, -78, 64, 78)}, {"spawner_box", Rect2(-32, -96, 64, 96)},
		{"fallback_vid", "toaster"}, {"fallback_state", (int64_t)0}, {"fallback_duration", (int64_t)528},
		{"interactdescription", object({{"type", (int64_t)2}, {"chartype", TOASTER}, {"requiredplayertype", (int64_t)2}})}});
}

bool ExtraShells::has_addon_clip(const String &module_info, const String &clip) {
	PackedStringArray words = module_info.split(" ", false);
	for (int64_t i = 0; i < words.size(); ++i) {
		if (!words[i].begins_with("addon-clips=")) continue;
		PackedStringArray names = words[i].substr(12).split(",", false);
		for (int64_t j = 0; j < names.size(); ++j) if (names[j] == clip) return true;
	}
	return false;
}

String ExtraShells::old_toaster_client(const String &module_info) {
	String info = module_info.strip_edges();
	if (info.is_empty()) return String();
	PackedStringArray words = info.split(" ", false);
	for (int64_t i = 0; i < words.size(); ++i)
		if (words[i] == "toaster-sounds=1" || words[i] == "extra-hits=1") return String();
	// MEASURED (the shipped Windows zips' barsteak_client.dll): 2026.11.12.1754
	// and 2026.11.13.0109 have no Toaster vtable compare; 2026.11.13.2111 has
	// it without the word (told to update too: it updates itself); 2132 and
	// later have both.
	String which = words.size() >= 2 && words[0] == "windows" ? "Windows " + words[1] : words[0] == "web" ? "web" : words[0] == "mac" ? "Mac" : "client";
	if (which == "web")
		return "Your BarSteak web runtime is too old to keep a Toaster's items: what a Toaster picks up is lost at the next room. Reload the page to get the current one.";
	return "Your BarSteak " + which + " client is too old to keep a Toaster's items: what a Toaster picks up is lost at the next room. "
		"Close StarBreak and start it again to use the update it has downloaded (a new install fetches it in the background on its first start).";
}

Dictionary ExtraShells::dispenser_art(const String &module_info, bool home) {
	Dictionary info = dispenser(TOASTER);
	if (has_addon_clip(module_info, info["vid"]))
		return object({{"vid", info["vid"]}, {"state", info["state"]}, {"duration", info["duration"]}, {"art", "addon"}});
	if (home)
		return object({{"vid", info["home_vid"]}, {"state", info["state"]}, {"duration", info["duration"]}, {"art", "home"}});
	return object({{"vid", info["fallback_vid"]}, {"state", info["fallback_state"]}, {"duration", info["fallback_duration"]}, {"art", "stock"}});
}

// The `toaster` / `toasterstar` clips' attack states (MEASURED, base pack:
// the states whose param is ANIM_SLASH 17, SLASH2 18 or SLASH3 19).
static bool toaster_attack(const String &vid, int64_t state) {
	if (vid == "toaster") return state >= 4 && state <= 22;
	if (vid == "toasterstar") return state >= 2 && state <= 19;
	return false;
}

bool ExtraShells::is_kick_state(const String &vid, int64_t state) { return vid == "toaster" && toaster_attack(vid, state); }

// Round 29: Leech once per combo, on its finisher (extra_shells.h).
namespace {
// the finisher's Leech: a flat 1 HP, the card's "Leech +1 HP", once on the
// third hit. USER-CORRECTED 2026-11-17 (relayed): "toaster is only supposed
// to leech 1 hp on its third hit not 3" (Round 29 first paid L x 3).
constexpr int64_t FINISHER_LEECH_HP = 1;
// a finisher left this recently (and no new kick since) is still the current
// one: its hit is reported in that state reply or the next (KICK_CREDIT_MS)
constexpr int64_t FINISHER_LATE_MS = 400;
// a module's claim waits this long for its third kick's state report (the
// claim is sent at the hit; the report with the state can come after it, and
// the server reads texts before state replies each frame)
constexpr int64_t CLAIM_MATCH_MS = 1000;
// claims waiting at once (a burst of reports after a stall: several combos)
constexpr int64_t MAX_WAITING = 4;

// the claims still waiting (older ones dropped and counted in `expired`)
Array waiting_claims(Dictionary combo, int64_t now_ms, int64_t &expired) {
	Array kept, waiting = combo.get("waiting", Array());
	for (int64_t i = 0; i < waiting.size(); ++i) {
		int64_t at = waiting[i];
		if (now_ms - at <= CLAIM_MATCH_MS) kept.push_back(at);
		else ++expired;
	}
	combo["waiting"] = kept;
	return kept;
}
} // namespace

bool ExtraShells::is_finisher_state(const String &vid, int64_t state) { return vid == "toaster" && state >= 16 && state <= 21; }

int64_t ExtraShells::finisher_leech(int64_t leech) { return leech > 0 ? FINISHER_LEECH_HP : 0; }

Dictionary ExtraShells::combo_report(Dictionary combo, const String &vid, int64_t state, int64_t pos, int64_t now_ms) {
	int64_t expired = 0;
	Array waiting = waiting_claims(combo, now_ms, expired);
	const bool finisher = is_finisher_state(vid, state), was_in = combo.get("in", false);
	int64_t window = combo.get("window", 0);
	bool grant = false;
	// a third kick begins: entered from another state, or the same started over
	if (finisher && (!was_in || pos < int64_t(combo.get("pos", 0)))) {
		combo["window"] = ++window;
		combo["kick_since"] = false;
		if (!waiting.is_empty() && int64_t(combo.get("granted", 0)) != window) {
			waiting.pop_front();
			combo["waiting"] = waiting;
			combo["granted"] = window;
			grant = true;
		}
	}
	if (!finisher && was_in) combo["left_ms"] = now_ms;
	// the first or second kick of the next combo: the last finisher is over
	if (!finisher && toaster_attack(vid, state)) combo["kick_since"] = true;
	combo["in"] = finisher;
	combo["pos"] = pos;
	return object({{"grant", grant}, {"window", window}, {"expired", expired}});
}

Dictionary ExtraShells::combo_claim(Dictionary combo, const String &source, int64_t now_ms) {
	int64_t expired = 0;
	Array waiting = waiting_claims(combo, now_ms, expired);
	const int64_t window = combo.get("window", 0), granted = combo.get("granted", 0), left = combo.get("left_ms", -1);
	const bool current = window > 0 && (bool(combo.get("in", false))
		|| (left >= 0 && now_ms - left <= FINISHER_LATE_MS && !bool(combo.get("kick_since", false))));
	if (current && granted != window) {
		combo["granted"] = window;
		return object({{"grant", true}, {"window", window}, {"why", "finisher"}, {"expired", expired}});
	}
	// a module's claim before its third kick's report (or the next combo's,
	// this one paid): it waits for that window (combo_report)
	if (source == "module") {
		if (waiting.size() >= MAX_WAITING) return object({{"grant", false}, {"window", window}, {"why", "too many waiting"}, {"expired", expired}});
		waiting.push_back(now_ms);
		combo["waiting"] = waiting;
		return object({{"grant", false}, {"window", window}, {"why", "waiting"}, {"expired", expired}});
	}
	return object({{"grant", false}, {"window", window}, {"why", current ? "paid" : "not the finisher"}, {"expired", expired}});
}

String ExtraShells::attack_sound(const String &was_vid, int64_t was_state, int64_t was_pos, const String &vid, int64_t state, int64_t pos) {
	if (vid == "toasterstar" && was_vid != "toasterstar") return "pc.toaster.star";
	if (!toaster_attack(vid, state)) return String();
	// a new kick: another attack state, or the same one started over
	if (vid != was_vid || state != was_state || pos < was_pos) return "pc.toaster.kick";
	return String();
}

void ExtraShells::_bind_methods() {
	ClassDB::bind_static_method("ExtraShells", D_METHOD("toaster_type"), &ExtraShells::toaster_type);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("ancient_type"), &ExtraShells::ancient_type);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("is_extra", "type"), &ExtraShells::is_extra);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("name", "type"), &ExtraShells::name);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("type_named", "word"), &ExtraShells::type_named);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("character_descriptions"), &ExtraShells::character_descriptions);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("item_descriptions"), &ExtraShells::item_descriptions);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("item_types"), &ExtraShells::item_types);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("starter", "type", "charid"), &ExtraShells::starter);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("perf_gear", "type"), &ExtraShells::perf_gear);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("is_booster", "item"), &ExtraShells::is_booster);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("abilities", "type"), &ExtraShells::abilities);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("gear_by_name", "name"), &ExtraShells::gear_by_name);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("item_lines", "server", "slot"), &ExtraShells::item_lines);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("blocks_interact", "props"), &ExtraShells::blocks_interact);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("tier_boosts", "type"), &ExtraShells::tier_boosts);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("kick_bonus", "character"), &ExtraShells::kick_bonus);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("is_kick_state", "vid", "state"), &ExtraShells::is_kick_state);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("is_finisher_state", "vid", "state"), &ExtraShells::is_finisher_state);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("finisher_leech", "leech"), &ExtraShells::finisher_leech);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("combo_report", "combo", "vid", "state", "pos", "now_ms"), &ExtraShells::combo_report);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("combo_claim", "combo", "source", "now_ms"), &ExtraShells::combo_claim);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("gear_item", "type"), &ExtraShells::gear_item);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("give_gear", "text"), &ExtraShells::give_gear);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("chest_spawn_split", "text"), &ExtraShells::chest_spawn_split);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("chest_lines", "gear_tier"), &ExtraShells::chest_lines);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("chest_exotics", "family"), &ExtraShells::chest_exotics);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("chest_item", "type", "mods", "seed"), &ExtraShells::chest_item);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("unequip_boosters", "character"), &ExtraShells::unequip_boosters);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("mark", "charprops"), &ExtraShells::mark);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("install", "server"), &ExtraShells::install);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("manifest", "character", "type", "charid"), &ExtraShells::manifest);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("dispenser", "type"), &ExtraShells::dispenser);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("dispenser_art", "module_info", "home"), &ExtraShells::dispenser_art);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("has_addon_clip", "module_info", "clip"), &ExtraShells::has_addon_clip);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("old_toaster_client", "module_info"), &ExtraShells::old_toaster_client);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("set_mark", "charprops", "mark"), &ExtraShells::set_mark);
	ClassDB::bind_static_method("ExtraShells", D_METHOD("attack_sound", "was_vid", "was_state", "was_pos", "vid", "state", "pos"), &ExtraShells::attack_sound);
}
