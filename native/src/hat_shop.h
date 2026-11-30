#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/string.hpp>

// Eschaton's hat shop. USER-REQUESTED 2026-11-10: "Also, the santa hat is
// supposed to be in the ec shop", then "Also, can we add the rest of the hats
// into the shop? Make them rotate every 30 minutes", then "nonono, the hats
// go in the hat shop, only santa in the ec shop".
//
// The shops (MEASURED capture): the hat store's four `lobby.hatmerchant`
// stands (194, 197, 200, 203; live they sold hats for UC) and the EC shop's
// twelve `lobby.merchant` stands. The EC shop's first stand (149) has the
// Santa hat (SantaShop, RetailShop); the four hat store stands show four of
// the other hats, a new four every 30 minutes. The EC shop's other stands
// stay empty.
//
// The hats: every hat item the bundled live catalogue holds (MEASURED,
// sc_reference.zip data/catalogue/item_descriptions.jsonl: the autoapply
// items whose only stat boost is STAT_IMAGEMAP 60), with their live
// `usableby` shells. USER-STATED 2026-11-10: "the hats are 5 uc each", as
// live (MEASURED item-audit: the hat stands' itempurchase was 5, currency 1).
// The Santa hat (EC shop) stays 100 EC.
//
// Paying in UC (DECOMPILED Mac 1.14.6): for an itempurchase reaction
// PlayerCharacter::hitInteract (0x100028800) checks the balance of the
// reaction's currency, EC (player +0x218) for 0 and UC (+0x21c, the account's
// progress.uc) for 1, and plays `ui.error` and sends nothing when it is
// short; PlayerCharacter::doReaction (0x100024b40) then takes the price
// itself with a StatBoost of stat 16 (EC) or 26 (UC). Only the interact press
// reaches the server. The real-money flow (WorldClient::initPurchase ->
// XDL_InitPurchase, MT_INIT_PURCHASE / MT_FINALIZE_PURCHASE) is reachable
// only from WorldClient::handleFailedUCPurchase's UCPurchaseWindow, a world
// handler an itempurchase never runs.
//
// Swapping (DECOMPILED PlayerCharacter::canApply 0x100026130): the client
// refuses only the hat whose map the shell already wears; any other hat
// applies, its STAT_IMAGEMAP replacing the worn map (USER: "u can buy a hat
// if u already have one equipped, it just swaps the hat"). An autoapply hat
// never becomes an inventory or stash item (doReaction applies it), so the
// old hat is replaced, not kept (no live capture of a swap: INFERRED that the
// live server kept nothing either).
//
// The rotation: window k = floor(unix seconds / period), period 1800 s.
// Stand i of window k shows hat (5k + i) mod 8 of the list. Five and eight
// share no factor, so the eight windows of a cycle (4 h) all show different
// fours, each window's four differ from the last's, every hat is on sale in
// four windows of every eight, and every server and client that asks at the
// same time sees the same four (a restart changes nothing).
//
// The rules a press goes through are the client's (DECOMPILED Mac 1.14.6
// PlayerCharacter::hitInteract 0x100028800 and canApply 0x100026130): a
// Spark cannot buy; a shell not in the hat's `usableby` cannot (empty: every
// shell); a shell already wearing that very map cannot (another hat swaps);
// the balance of the hat's currency must cover the price. The client checks
// them itself, pays and puts the hat on; the server repeats them on its
// record (buy).
class HatShop : public godot::RefCounted {
	GDCLASS(HatShop, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// The Santa hat's price (EC) and the rotating hats' (UC).
	static int64_t price_ec();
	static int64_t price_uc();
	static int64_t rotation_seconds();
	// The four rotating stands (live object ids: the hat store's stands).
	static godot::PackedInt64Array stands();
	// Every rotating hat: {type, name, map, loot, usableby, price, currency}
	// (currency 0 EC, 1 UC).
	static godot::Array hats();
	// One hat by item type ({} when unknown). The Santa hat (10400) is one too.
	static godot::Dictionary hat(int64_t type);
	// The rotation window at `unix_seconds` (period 0: rotation_seconds()).
	static int64_t window(int64_t unix_seconds, int64_t period = 0);
	// Seconds until the next window.
	static int64_t seconds_left(int64_t unix_seconds, int64_t period = 0);
	// The four offers of that window: [{stand, ...hat()}], in stand order.
	static godot::Array offers(int64_t unix_seconds, int64_t period = 0);
	// The stand's interact reaction, as the live stands carried it:
	// {itempurchase: {price, currency (0 EC, 1 UC), itemprops {type}}}.
	static godot::Dictionary reaction(int64_t type);
	// Why a shell of client type `shell_type` wearing `imagemap` with `ec` EC
	// and `uc` UC cannot buy hat `type`, "" when it can: "unknown", "spark",
	// "shell", "owned" (that very hat), "ec" / "uc" (the client's order).
	static godot::String refusal(int64_t shell_type, const godot::String &imagemap, int64_t ec, int64_t uc, int64_t type);
	// The purchase on a stored character: {ok, why, character (EC or
	// accountprops.progress.uc - price, charprops.imagemap = the hat's map,
	// replacing any other; the input is left untouched)}.
	static godot::Dictionary buy(const godot::Dictionary &character, int64_t type);
	// RetailShop.install: the Santa hat's ItemDescription, made from the live
	// hat's (`template_description`, {} when absent) re-typed by `rules`
	// {type, name, price, currency, lootvid, imagemap_stat, imagemap}. The
	// caller registers it with the endpoint.
	static godot::Dictionary santa_description(const godot::Dictionary &template_description, const godot::Dictionary &rules);
	// RetailShop.enable_retail: in place on `data.objects`, the two Eschaton
	// shops' stock and glass rows (`stands` the stand ids, `covers` the glass
	// clips): a skin stand's stock becomes SkinShop's posed rig, the Santa
	// stand's stock (`santa_stock`) shows `santa_clip`, other stock is
	// removed, and stock and glass go out at the stands' z 0.
	static void prepare_shop_rows(const godot::Dictionary &data, const godot::Array &stands, const godot::Array &covers,
			int64_t santa_stock, const godot::String &santa_clip);
};
