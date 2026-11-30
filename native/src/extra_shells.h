#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

// The original client's two shells this server did not have: Toaster
// (CharacterType 4) and Ancient (6). USER-REQUESTED 2026-11-13 (relayed by
// the main session): make them playable; then "they shold only be accessible
// by commands for now" -- an admin's /shell command, never a Home bay or
// creation screen. research/docs/TOASTER_ANCIENT_SHELLS.md has the evidence.
// USER-STATED 2026-11-13 (relayed): "make toaster an actual shell not a
// temporary one. Remove /back and /shell make the only way to use it making
// the dispenser": the Toaster is a permanent shell (saved, stored in bays,
// lost like any shell), made only at a dispenser (manifest). The Ancient has
// no way in now (its data stays).
//
// What the client does with them (DECOMPILED, Steam Mac 1.14.6):
// - ClientWorld::handleCreatePlayer (0x1000164c0): playertype 1 with
//   charprops.type 4 builds a Toaster, 6 an Ancient (as 1/2/3/5 build the
//   others). PlayerCharacter's constructor (0x100022840) takes the shell's
//   CharacterDescription from CharacterLibrary and asserts without one; only
//   the server's DescribeChar (message 17, GameClient::handleDescribeChar)
//   fills that library. So both descriptions go out at login.
// - Toaster: its special (Slot 0x300) is used on a dash with no air-dash
//   limit (Toaster::hitDash 0x10002c630). A Star item (ITEMCLASS_STAR 18,
//   Star::doUse 0x10004bfc0) needs 1 ammo and spends it: the Toaster turns
//   INVULNERABLE with vid `toasterstar` for 3000 ms and its body deals the
//   Star's damage on contact, re-hitting every 100 ms (Toaster::doStar
//   0x10002c690, internalUpdate 0x10002c750). Its `toaster` clip has exactly
//   ANIM_SLASH/SLASH2/SLASH3 (17/18/19): the Kick item's three-hit chain
//   (ITEMCLASS_KICK 17, Kick::doUse 0x1000470d0; the third hit deals 300 %).
// - Ancient: shows the name "Ancient" (its constructor 0x1000221f0 sets
//   displayname); never drops below 1 HP from damage (Ancient::doDamage
//   0x1000223d0); pressing Home first grants the tutorial deed
//   (Ancient::doInput 0x100022270: STAT_DEED, ZONE_TUTORIAL 0).
// - A one-entry stat list keeps a shell at MK I: characterUtil::mk
//   (0x100067d90) caps the mark at the list's last index and
//   PlayerCharacter::applyBoostToStat (0x100027d10) caps a boost at
//   list[min(level, size - 1)]. That is the Ancient's no-MK, no-boost rule.
class ExtraShells : public godot::RefCounted {
	GDCLASS(ExtraShells, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static int64_t toaster_type();
	static int64_t ancient_type();
	// Whether `type` is one of these two shells.
	static bool is_extra(int64_t type);
	// "Toaster" / "Ancient" ("" for any other type).
	static godot::String name(int64_t type);
	// The shell a typed word names ("toaster", "ancient"; 0 for none).
	static int64_t type_named(const godot::String &word);
	// Both CharacterDescriptions, as the codec encodes them (field names
	// without the trailing underscore).
	static godot::Array character_descriptions();
	// Their gear's ItemDescriptions (simulator item types 10601..).
	static godot::Array item_descriptions();
	// The four gear item types, in the order above.
	static godot::Array item_types();
	// A fresh shell of `type` with its kit at full health: CharacterProperties.
	static godot::Dictionary starter(int64_t type, int64_t charid);
	// The shell's own gear for a perf chest, as ItemProperties ({type},
	// statboosts): the Toaster's best, the Amethyst Kick with all four of its
	// modifiers, the Amethyst Star and the Teleport (2026-11-14); the
	// Ancient's Gun and Grenade. retail_game.gd _preset_items adds the shared body, mobility
	// and implant gear of the four shells' perf kits. USER-REPORTED 2026-11-13
	// (relayed): "when I try to spawn a perf chest as a toaster it says I must
	// be on a shell".
	static godot::Array perf_gear(int64_t type);
	// Whether a player whose last reported state is `props` may not interact
	// (the use key's server-side targets: generators, doors, portals, chests,
	// bays, dispensers): a Toaster with its Star (its secondary) active.
	// USER-REQUESTED 2026-11-13 (relayed): "make it so that the toaster cant
	// interact (like open gens for example) while his secondary is active".
	// DISASSEMBLED (Mac 1.14.6, Toaster::doStar 0x10002c690): the Star draws
	// the player as `toasterstar` until its countdown ends, then `toaster`
	// again, and the client reports its vid in every state reply.
	static bool blocks_interact(const godot::Dictionary &props);
	// The modifiers /give can put on an Ember or Amethyst Kick, one step each
	// (the rule /give uses for a named modifier, as the Duskwing Skein's and
	// the perf chest's Vitreous Skein): Crit Chance +5% (STAT_ITEMCRITCHANCE
	// 24 = 500, x100), Crit Damage +2x (STAT_ITEMCRITMULT 25 = 200), Leech
	// +1 HP (50 = 1), Extra Hit +1 (51 = 1). Empty for any other type.
	// USER-REQUESTED 2026-11-13 (relayed): "Give the new kicks (not the base
	// one) the following modifiers: extra hit, crit chance, leech, crit
	// damage", then "spawning the amethyst kick without modoifiers shouldnt
	// spawn it with teh mods. U should have to type all of those".
	static godot::Array tier_boosts(int64_t type);
	// Extra Hit and Leech of a Toaster's kick hits, applied by the server
	// (USER-DECIDED 2026-11-13, relayed: "Server-side, all clients"; the
	// original Kick reads neither, DISASSEMBLED Item::applyBoost / Flail).
	// {extra_hit, leech}: the worn main's (slot 0x100) own modifiers when it
	// is an Ember or Amethyst Kick (stat 51 / 50 on the item), each at most
	// the one step /give gives; 0 for any other main or none on it.
	static godot::Dictionary kick_bonus(const godot::Dictionary &character);
	// A kick attack state of the `toaster` clip (not `toasterstar`: the star
	// form's own kicks are the Star's).
	static bool is_kick_state(const godot::String &vid, int64_t state);
	// Round 29 (USER-REQUESTED 2026-11-16, relayed: "Make toaster only leech
	// on the last hit of its combo. And make sure th eleech always gets
	// counted"; TOASTER_ANCIENT_SHELLS.md "Round 29"). Leech is paid once per
	// combo, on its finisher: the third kick (SLASH3, the `toaster` clip's
	// states 16-21, MEASURED base pack: param 19, 462 ms, 7 frames).
	// The third kick: `toaster` states 16-21.
	static bool is_finisher_state(const godot::String &vid, int64_t state);
	// A finisher's Leech for the worn Kick's Leech L: a flat 1 HP when L > 0
	// (the card's "Leech +1 HP"), else 0. USER-CORRECTED 2026-11-17
	// (relayed): "toaster is only supposed to leech 1 hp on its third hit
	// not 3".
	static int64_t finisher_leech(int64_t leech);
	// The combo tracker, one Dictionary per player (kept by the caller and
	// changed here). combo_report: each state report's vid / state / pos at
	// `now_ms`; a finisher state entered (or restarted, pos falling) opens
	// the next window. Returns {grant (a module's claim waiting for this
	// window), window, expired (claims that matched no window in time)}.
	// combo_claim: `source` "module" (its client saw the third kick connect:
	// "/__barsteak finisher") or "credit" (a kick hit credited from a client
	// without that, while the finisher is its state). Grants the current
	// window once; a module's claim with no window open yet (its state
	// report still to come) waits CLAIM_MATCH_MS for one. Returns {grant,
	// window, why}.
	static godot::Dictionary combo_report(godot::Dictionary combo, const godot::String &vid, int64_t state, int64_t pos, int64_t now_ms);
	static godot::Dictionary combo_claim(godot::Dictionary combo, const godot::String &source, int64_t now_ms);
	// A new item of `type` (no modifiers): the perf chest's kit and /give.
	static godot::Dictionary gear_item(int64_t type);
	// /give <gear name> [modifiers]: {type (0: not the Toaster's gear), name,
	// item, named (labels), error}. Modifiers by /give's names for them
	// ("crit chance", "cc", "extra hit", ...), once each, only on the Ember
	// and Amethyst Kicks.
	static godot::Dictionary give_gear(const godot::String &text);
	// Round 28 (TOASTER_ANCIENT_SHELLS.md): USER-REPORTED 2026-11-16 (relayed):
	// "it says only admins can spawn the toaster items for some reaosn. they
	// also cant be spawned in chessts".
	// `/spawn chest ...` split into its Toaster gear (each name and the
	// modifiers typed after it, as give_gear reads them) and the rest, which
	// the Godot command model reads: {rest: "/spawn chest <the other words>",
	// gear: [ItemProperties], names: ["Amethyst Kick (Crit Chance, Leech)"],
	// error: ""}. Nothing to split: gear empty and rest the text.
	static godot::Dictionary chest_spawn_split(const godot::String &text);
	// The Toaster gear a chest's standard gear of `gear_tier` may be, by damage
	// against the live standard families (MEASURED, sc_reference catalogue:
	// T1..T5 deal 1.0, 1.29-1.43, 1.57-1.86, 1.86-2.29 and 2.14-2.71x the T1
	// line): the stock Star and Teleport tier 1 (the Kick is an exotic,
	// chest_exotics), the Ember (2x) tier 4,
	// the Amethyst (2.5x) tier 5. Empty for the others.
	static godot::Array chest_lines(int64_t gear_tier);
	// The Toaster gear a family's boss chest exotics may be, type -> weight
	// beside MissionChests.EXOTICS (whose weights are the recorded counts, 1
	// for an exotic no recording holds). The stock Kick, an exotic since
	// 2026-11-21 (USER-REQUESTED, relayed: "make the toaster kicks an exotic
	// item"), weight 1 in the tier-1 zones it dropped from as standard gear:
	// efb, fb and eff (the Fire Forest's ff_run too) -- zones and weight
	// INFERRED (the real game has no Toaster exotic). Empty for the others.
	static godot::Dictionary chest_exotics(const godot::String &family);
	// One chest drop of `type`: a tier Kick with `mods` of its modifiers (each
	// once, at its step; at most the four), the rest with none, as standard
	// gear rolls. `seed` picks which.
	static godot::Dictionary chest_item(int64_t type, int64_t mods, int64_t seed);
	// A Booster: an ItemDescription of the booster class (21) named
	// "...Booster..." (Round 9; since Round 25 the Toaster may wear them). The Gliders share the class (MEASURED: Gliders 105 and
	// Volatile Gliders 106 are class 21 too, speed -10; Boosters 277 and
	// Overloaded Boosters 274 speed -100/-150), so the name tells them apart.
	static bool is_booster(const godot::Dictionary &item);
	// What each of a shell's own abilities does, one line each, for the chat
	// a new Toaster gets. USER-REQUESTED 2026-11-13 (relayed): "also add the kick
	// and other toasster abilites to the description of the things". The
	// original client's ItemDescription has no text field (DISASSEMBLED: its
	// fields are name, class, slot, numbers and art) and its tooltips are its
	// own, so the server says it. DECOMPILED facts only, no inferred numbers.
	static godot::Array abilities(int64_t type);
	// The type of the Toaster/Ancient gear item named `name` (any case), 0
	// for none: /give <name> (Ember Kick, Amethyst Star ...).
	static int64_t gear_by_name(const godot::String &name);
	// /toaster items [slot]: the heading "Toaster items", then one line per
	// slot ("Main: Kick, Ember Kick, ...") of what the server's catalogue lets
	// a Toaster use (usableby names it, or anyone; never a Booster), and its
	// hats; `slot` (main, second, special, mobility, body, implant, hats)
	// keeps one line. USER-REQUESTED 2026-11-13 (relayed): "plz make /toaster
	// items work as well". Empty when `slot` is not one of those.
	static godot::PackedStringArray item_lines(godot::Object *server, const godot::String &slot);
	static godot::PackedStringArray catalogue_item_lines(const godot::Array &descriptions, const godot::String &slot);
	// Round 9 moved a Toaster's worn Booster to its inventory; since Round 25
	// (Boosters are the Toaster's again) it moves nothing: {character, moved:
	// [], kept: []}. Still called by StarBreakServer::prepared_player.
	static godot::Dictionary unequip_boosters(const godot::Dictionary &character);
	// Its MK (1..6) by the client's characterUtil::mk over this shell's lists
	// (0 for a type that is not one of these).
	static int64_t mark(const godot::Dictionary &charprops);
	// Registers both descriptions and the gear with a StarBreakServer before
	// any client connects. {ok, why, characters, items}.
	static godot::Dictionary install(godot::Object *server);
	// A Spark manifests a fresh shell of `type` (the toaster dispenser):
	// {ok, why, character}; why "loading", "type", "not_spark" (the active
	// charprops have a type). Nothing is set aside: a Spark has nothing to
	// keep. A fallen shell's revive record goes, as _create_shell clears it.
	static godot::Dictionary manifest(const godot::Dictionary &character, int64_t type, int64_t charid);
	// The admin's /spawn toaster dispenser (USER-REQUESTED 2026-11-13, relayed:
	// "a command that spawns a shell creation thingy ... for everyone, that
	// turns them into a toaster if they are a spark ... like a chest so that if
	// they leave and come back it dissapears"). {vid, home_vid, state,
	// duration, box: Rect2 in logical px from the feet, interactdescription,
	// fallback_vid ...}. Art per client: dispenser_art.
	// The interaction is the Home creation screens' CHARACTER one (type 2,
	// chartype, requiredplayertype 2): the client's own tooltip (charData_
	// 0x1001eb460: "Toaster", "A strange shell that despite its small size
	// excels in martial arts.") and its own "You must be a Spark" line.
	static godot::Dictionary dispenser(int64_t type);
	// The dispenser's art for one client, from its module's report 136
	// (`module_info`): USER-REQUESTED 2026-11-13 (relayed): "the spawner is
	// invisible. make a spawner based on the textures for the other spawners
	// in the home". {vid, state, duration, art}:
	//   art "addon": `toasterspawner` (the Home shell dispensers' tube with the
	//     Toaster's silhouette, research/tools/client_addons/
	//     build_toaster_spawner.py) when the report's " addon-clips=" lists it;
	//   art "home": in Home, the Home pack's own `home.toasterdispenser`;
	//   art "stock": elsewhere `toaster` (base, loaded in every room), the
	//     shell itself standing idle (state 0, 528 ms, MEASURED).
	// A client the server cannot place draws what it has: never an unknown vid.
	static godot::Dictionary dispenser_art(const godot::String &module_info, bool home);
	// Whether report 136 (`module_info`) lists `clip` among its " addon-clips=".
	static bool has_addon_clip(const godot::String &module_info, const godot::String &clip);
	// Whether a client whose report 136 is `module_info` cannot save a Toaster's
	// kit: "" when it can, else what to tell its player. USER-REPORTED
	// 2026-11-15 (relayed): "acounts reported not being able to keep the loot
	// on toaster" -- a Windows 2026.11.13.0109 module, built before the modules
	// counted the Toaster as a shell (is_shell; TOASTER_ANCIENT_SHELLS.md "Live
	// reports after the deploy, round 3"), sends no kit report (MT128) for a
	// Toaster: its pickups never reach the server and the next CreatePlayer
	// takes them back. A module with the fix says so in report 136: desktop
	// " toaster-sounds=1" (Round 12b, after the fix) and every platform's
	// " extra-hits=1" (Round 21). No report at all (tests, bots) counts as able.
	static godot::String old_toaster_client(const godot::String &module_info);
	// An admin's /set mk on a Toaster (or the Ancient): every stat to its
	// list's column for `mark` (1..the lists' length), full HP and ammo; the
	// command model (player_stats.gd) knows only the four shells' tables and
	// read a Toaster as a Wildfire (USER-REPORTED 2026-11-13: "when ur mk1 on
	// toaster it says ur already mk 6"). {ok, why ("type", "range", "same"),
	// charprops, max}.
	static godot::Dictionary set_mark(const godot::Dictionary &charprops, int64_t mark);
	// The Toaster's attack sounds, which the client never plays itself
	// (DECOMPILED: Kick, SimpleWeapon and Star set no Action sound; only
	// Boomerang, Dash, Flail and Hammer call Action::setSound). From the
	// avatar's state reports (vid, animprops state and pos) before and now:
	// "pc.toaster.star" as it turns `toasterstar`, "pc.toaster.kick" as a
	// SLASH state starts (client/data/sfx/pc/toaster/{kick,star}.ogg,
	// MEASURED), else "". USER-ASKED 2026-11-13 (relayed): "shouldnt the
	// toaster have attack sounds?"
	static godot::String attack_sound(const godot::String &was_vid, int64_t was_state, int64_t was_pos, const godot::String &vid, int64_t state, int64_t pos);
};
