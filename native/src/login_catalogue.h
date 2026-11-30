#pragma once

// The catalogue a hub login gets, engine-free (items/player lane module
// IP14): retail_game.gd configure_starting_character installs, before any
// client connects, the retail catalogue (retail_catalogue.gd: IP8's
// additions, its items from IP3's table), the Santa hat (retail_shop.gd:
// RetailShop.santa_description on the live hat's row), the skins
// (SkinShop.item_description on row 278) and the extra shells (ExtraShells:
// the Toaster's and Ancient's CharacterDescriptions and gear, then every body
// and mobility item and the Toaster's hats widened to the Toaster) into the
// bundled practice catalogue (sc_reference.zip data/catalogue/*.jsonl). The
// book follows StarBreakServer's own rules exactly: bundled payloads are kept
// as recorded and found by name and loot clip, an added description needs an
// unused type and a name and is encoded (StarBreakProtocol) and appended, a
// replaced one is re-encoded in its place.
//
// For the standalone hub in place of data/retail_catalogue.jsonl, the
// recording of Godot's login frames. research/tools/wire/login_catalogue_wire_check.py
// holds the bytes to what Godot's StarBreakServer sends.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>

class LoginCatalogue : public godot::RefCounted {
	GDCLASS(LoginCatalogue, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// {"characters": the CharacterDescription payloads in order, "items": the
	// ItemDescription payloads in order, "errors": what Godot would
	// push_error (none expected), "error": "" or why the catalogue could not
	// be read}
	static godot::Dictionary build();
	// the tables a run room's chests read (native/standalone/server/
	// run_chests.cpp): {"names": the catalogue's name table as
	// StarBreakServer::item_type reads it (key(name) and loot clips), "clips"
	// and "super": RetailCatalogue's clip_types and super_types (IP8's
	// additions), "autoapply": {type: true} for the items a client takes on
	// touch, "error": "" or why the catalogue could not be read}
	static godot::Dictionary chest_tables();
};
