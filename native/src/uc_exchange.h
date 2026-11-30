#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

// Eschaton's EC/UC conversion stand and the UC a level gives.
// USER-REQUESTED 2026-11-11: "Two features: ec-uc conversion, and uc from
// leveling up. Firstly, make sure ec and uc persist across updates and stuff.
// also, leveling up gives u 10 uc each time. There's also the ec uc conversion
// stand, which lets u convert 100 uc into 1500 ec."
//
// The stand: the live UC shop's own object, 221 `lobby.ucshop` (MEASURED
// capture, box 423.5, 1840, 100 x 160, next to the hat store; USER-STATED
// 2026-11-11 from a screenshot: "this is the ec uc conversion stand"), with
// the live object's own interact type, 13 (MEASURED capture idesc.type 13).
// In the client (DECOMPILED Mac 1.14.6):
// - HUD::setInteractObj: type 13 shows "[A] Convert 100 UC to <N> EC" with N =
//   score::getUCConversion(the player's level), a table indexed by level - 1
//   (clamped to 0..19): 100 105 110 115 120 130 140 155 175 200 250 300 375
//   475 600 750 1000 1250 1500 2000 (level 19: 1500, the user's "100 uc into
//   1500 ec", from a level-19 character's screenshot).
// - PlayerCharacter::hitInteract -> WorldObject::doInteract: the player's
//   doReaction, then the object's onInteract (the press to the server).
// - PlayerCharacter::doReaction with Reaction.convertuc (field 10): with 99 UC
//   or fewer it plays `ui.error` and stops; otherwise StatBoost 26 (UC) -100
//   and StatBoost 16 (EC) +N, then Player/NativeObject/WorldObject::doReaction,
//   which plays Reaction.sound (field 1). So the sound plays only on a
//   successful conversion.
// Never a real-money flow: that is Reaction.openucwindow (field 8), the UC
// store window, whose purchases are MT_INIT_PURCHASE/MT_FINALIZE_PURCHASE;
// convertuc never opens it and sends nothing but the press.
// The sound (USER-REQUESTED "ther should be a sound"): no capture has the live
// reaction, so it is the client's own purchase sound, `interact.purchase`
// (client/data/sfx/interact/purchase.ogg; not named in the client's code, so
// sent by the live server's reactions -- INFERRED).
//
// Level-ups: +10 UC for every level gained (level_reward).
class UcExchange : public godot::RefCounted {
	GDCLASS(UcExchange, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static int64_t uc_price();
	static int64_t level_uc();
	static int64_t stand_object();
	static godot::Rect2 stand_box();
	// The stand's interact type: 13, the client's UC conversion.
	static int64_t interact_type();
	static godot::String sound();
	// The EC 100 UC buys at `level` (the client's score::getUCConversion).
	static int64_t ec_for_level(int64_t level);
	// The stand's interact reaction: {convertuc: true, sound}.
	static godot::Dictionary reaction();
	// Why a character with `uc` cannot convert, "" when it can (the client:
	// more than 99).
	static godot::String refusal(int64_t uc);
	// One conversion on a stored character at `level`: {ok, why ("loading",
	// "uc"), ec (the EC it adds), character: progress.uc - 100, ec +
	// ec_for_level(level); the input untouched}.
	static godot::Dictionary exchange(const godot::Dictionary &character, int64_t level);
	// `levels` levels gained: {character: progress.uc + 10 a level, uc: the
	// UC added}. Nothing for 0 or fewer.
	static godot::Dictionary level_reward(const godot::Dictionary &character, int64_t levels);

	// UC out of chests. USER-STATED 2026-11-05: UC "comes in sc midboss and
	// boss chest"; USER-REQUESTED 2026-11-11 (relayed): "UC drops from
	// chests". How many pieces a chest of `family` (MissionDrops.family) holds
	// for each player: the Star Cathedral's, 1 for a midboss's and 3 for its
	// boss's; none elsewhere (MEASURED: no UC in any recorded chest of the
	// other missions). The counts are INFERRED.
	static int64_t chest_uc_pieces(const godot::String &family, bool boss);
	// Those pieces' amounts, from `seed`: each 5 UC a quarter of the time,
	// else 1 (the user's rule for SC kill drops, "1/4 chance of it being 5
	// uc"; INFERRED for chests).
	static godot::Array chest_uc_roll(const godot::String &family, bool boss, int64_t seed);
	// The live pickup for `amount` UC: 291 "1 UC", 292 "5 UC" (MEASURED
	// catalogue: autoapply, stat 26); 0 for any other amount.
	static int64_t uc_item_type(int64_t amount);
};
