#pragma once

// retail_character.gd write_native's changes (player stats port, module
// P6): after a chat command, what the command model changed, written into a
// deep copy of the session's character document (CreatePlayer shape):
// boosts (RetailShellStats::encode, rounded before conversion), hit points,
// the implant slot, the cosmetic, EC, UC, keys, the name and admin
// invulnerability. `before` is the model's save_data(false) from before the
// command, with `_health` and `_godmode`; `fields` are the model's members
// now, in FIELD order; `config` and `boost_fields` are get_boost_config()
// and BOOST_FIELDS. The script goes on with the loadouts (/reset, /loadcode)
// and the `_simulator` entry (_write_native_rest).
// Null where the script would stop on a GDScript type error (a document
// without charprops, a `before` without a part...), and where a part it
// compares is not the kind the model saves; the script reference
// (_write_native_script, BARSTEAK_GLUE_NATIVE=0) answers then.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/variant.hpp>

class RetailCharacterNative : public godot::RefCounted {
	GDCLASS(RetailCharacterNative, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	enum Field {
		BOOST_FILLED,
		HEALTH,
		IMPLANT_SLOT_UNLOCKED,
		SHELL_COSMETIC,
		EC,
		UC,
		KEYS,
		PLAYER_NAME,
		GODMODE,
		FIELD_COUNT,
	};
	static godot::Variant write_changes(const godot::Dictionary &document, const godot::Dictionary &before, const godot::Array &fields,
			const godot::Array &config, const godot::Dictionary &boost_fields);

	// Module P7, engine-free: a new player's character document, as
	// retail_game.gd makes its starter: a command model reads
	// `default_character` (read_native), is reset (reset_to_new_player: the
	// starting profile `profile` over a new player, or the stock kit when
	// `stock_only`, when there is no profile, or when it is not a save) and
	// written whole (write_native(before, true)). The caller then sets
	// admininvul and the two `_simulator` marks, as retail_game.gd does.
	// `tables` is retail_character.gd new_player_tables(): the item catalogue
	// as plain data (per id: the native type by modifier count, slot, shells,
	// modifier specs, forms) and the scripts' constants. Numbers in it may be
	// floats and its integer keys text, as after a JSON round trip.
	// Null where the scripts would stop on a type error partway, or the
	// default character lacks a part the write depends on.
	static godot::Variant new_player(const godot::Dictionary &default_character, const godot::Variant &profile, bool stock_only,
			const godot::Dictionary &tables);
};
