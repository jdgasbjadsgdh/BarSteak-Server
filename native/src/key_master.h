#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

// Eschaton's key master: the man on the bench (live object 59, lobby.bench,
// whose clip draws him sitting on it), made an interactable NPC who sells
// special keys. USER-REQUESTED 2026-11-10: "Let's add a key master npc ...
// he'll be interactable and have a menu. You can buy special keys from him.
// One key will be a faction key, for 5 keys of one portal type, and 500 ec,
// u can buy a faction key, which when u open a portal only members of ur
// faction can enter. And for the elite key, ... u need two unbound keys and
// 10 of each regular key to turn it into an elite key."
//
// The menu. The original Mac client 1.14.6 has no window a server can fill
// with choices (DECOMPILED survey: the only windows a Reaction opens are the
// stash, the faction registrar and the UC store; Dialog is used for errors and
// login only; the faction roster is a display list). So the key master's
// menu is the client's own chat window: [A] on him (InteractDescription
// type 0, which the client labels "Interact", HUD::setInteractObj
// 0x1000ba1d1) lists his wares, numbered, with what the player holds, and
// `/buy <number>` or `/buy elite` buys. A real window would need the
// compatibility module (a client update).
//
// The keys, all held where the client keeps keys or on the server's record:
// - Regular keys: AccountProgress.keys {zone, count} (the client clamps each
//   to 0..20; research/docs/KEY_DEPOSITORY.md).
// - Elite key: ZoneType 17 in the same list, used up when it opens the Elite
//   Star Cathedral (USER-STATED "Yes, used up"). EliteKey (native/src/
//   elite_key.h, the Star Cathedral work) owns it and the unbound keys; this
//   class calls its helpers (held, add_held, unbound, add_unbound).
// - Faction keys and unbound keys: counts in the character's `_simulator`
//   record (saved with the profile, never sent: the client has no key type
//   or item for them; ZoneTypes 0/1/18/19 would show as Brink / Fire Forest /
//   Frozen Blight keys). Faction keys here; unbound keys in EliteKey.
class KeyMaster : public godot::RefCounted {
	GDCLASS(KeyMaster, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// The live bench object the key master sits on, and its box (logical px,
	// the Eschaton record's frame).
	static int64_t object_id();
	static godot::Rect2 box();
	static int64_t faction_key_ec();
	static int64_t faction_key_keys();
	// The key types a faction key can be, in menu order (option n is
	// payment_zones()[n - 1]): the types this server's portals take, 2..7.
	static godot::PackedInt64Array payment_zones();
	// "Regular keys" for the elite recipe: the depository's eight (INFERRED).
	static godot::PackedInt64Array regular_zones();

	// Makes the bench in the Eschaton record (`data.objects`) an interact
	// object: interact 1 and InteractDescription type 0 ("Interact").
	static void enable_record(const godot::Dictionary &data);

	static int64_t key_count(const godot::Dictionary &character, int64_t zone);
	// Faction keys of portal key type `zone` held, or every one (zone < 0).
	static int64_t faction_keys(const godot::Dictionary &character, int64_t zone = -1);

	// The menu's chat lines for `character`; `faction` is the player's
	// faction's display name, or "" outside one.
	static godot::PackedStringArray menu(const godot::Dictionary &character, const godot::String &faction);
	// The same offers for the compatibility module's key master window
	// (native/client/retail_menu.cpp `keymaster`; USER-REQUESTED 2026-11-10:
	// "it should be a menu like the faction guy"), one control argument:
	// title, two greeting lines, then rows: "info\t<text>" (a line of text),
	// "head\t<text>" (a heading) or "<buy arg>\t<label>" (a button that sends
	// `/buy <buy arg>`; "-<buy arg>" draws it disabled).
	static godot::String window(const godot::Dictionary &character, const godot::String &faction);
	// `/buy <rest>`: {"ok", "lines", "character"} -- the updated copy when ok.
	static godot::Dictionary buy(const godot::Dictionary &character, const godot::String &rest, const godot::String &faction);
	// A portal of key type `zone` (KeyDepository.portal_zone) being opened by
	// `character`: with a faction and a faction key of that type (or a generic
	// one from before keys had a type), {"used": true, "character": copy with
	// one fewer, "name": "Faction key (Graveyard)", "left": n}; else
	// {"used": false}.
	static godot::Dictionary use_faction_key(const godot::Dictionary &character, const godot::String &faction, int64_t zone);
	// Whether a player of `faction` may enter a portal locked to
	// `portal_faction` ("" = not locked). Faction keys compare lower-case.
	static bool may_enter(const godot::String &portal_faction, const godot::String &faction);
};
