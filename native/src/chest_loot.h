#pragma once

// retail_game.gd's chest loot bookkeeping, engine-free (helper A, module A2):
// who a chest's pieces are for and where they land.
//  * who            the ledger key of a player: its account, else its client
//  * playing_here   the clients playing in a room now (phase 3, in its
//                   world), less those a caller leaves out (_offer_chest,
//                   _throw_chest_keys, _throw_chest_uc)
//  * throw_spot     where a chest's index-th piece lands (MissionChest._throw's
//                   spread)
//  * uc_items       a client chest's UC for one player, once per account
//                   (_chest_uc_items)
//  * uc_throws      the server's own chest: its UC thrown to each player there,
//                   once per account (_throw_chest_uc)
// The script keeps the chest's metadata, the roll, the sends and the log.
// Null where the script would stop on a GDScript type error; it answers then,
// and nothing has been changed. Script references: the `_chest_*_script`
// functions (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

class ChestLoot : public godot::RefCounted {
	GDCLASS(ChestLoot, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::String who(const godot::String &account, int64_t id);
	// [id ...]; a client in `skip` is left out when skip_has, one not in it when not
	static godot::Variant playing_here(const godot::Array &clients, const godot::Dictionary &locations, const godot::Dictionary &record,
			const godot::Dictionary &skip, bool skip_has);
	static godot::Vector2 throw_spot(const godot::Vector2 &feet, int64_t index, double first_side, double spread_px, double spread_max, double height);
	// [status, who, items]: 1 this account had this chest's UC, 2 its pieces
	static godot::Variant uc_items(const godot::Array &amounts, godot::Dictionary sent, int64_t id, const godot::String &account);
	// [["already", id, who] | ["loot", id, at, type] | ["sent", id, who, types] ...]
	static godot::Variant uc_throws(const godot::Array &amounts, godot::Dictionary sent, const godot::Vector2 &feet, const godot::Array &ids,
			const godot::Dictionary &accounts, double spread_px, double spread_max, double height);
};
