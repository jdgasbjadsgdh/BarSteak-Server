#pragma once

// The retail catalogue's own items (server/retail_catalogue.gd install),
// added to the recorded protocol catalogue before any client connects: the
// keys (each pillar zone's, and the elite key), the five Super Stats, the
// missing Boost 2 rows, the Superior implants, the live types no capture
// holds (Mechanized Macron) and the simulator-family items (the starter items
// the captures lack, on their recorded family's row). Module 12; made
// engine-free by the items/player lane's module IP8.
//
// One core runs on a catalogue "book" (an item's type by name, its
// description, adding one), either the StarBreakServer's own (`install`, the
// Godot server) or plain descriptions (`additions`, the standalone server,
// with the items from ItemCatalogue's table and the tables below).
// `tables()` is retail_catalogue.gd's constants (with EgyPickup's key clips,
// item_database.gd's SUPERIOR_IMPLANTS and the FAMILIES items' own loot
// clips); tools/retail_catalogue_native_verify holds them, and both paths, to
// the script.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

class StarBreakServer;

class RetailCatalogueNative : public godot::RefCounted {
	GDCLASS(RetailCatalogueNative, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// retail_catalogue.gd's tables as `install` takes them, engine-free
	static godot::Dictionary tables();
	// The Godot server's: adds to `endpoint`'s catalogue, `lookups` the
	// script's (item, art, zone_name), `type_maps` its static type tables
	// (clips, super, superior), filled in place. The types added, in order.
	static godot::Array install(StarBreakServer *endpoint, const godot::Dictionary &tables,
			const godot::Dictionary &lookups, const godot::Dictionary &type_maps);
	// The standalone server's: `bundled` is the recorded catalogue's
	// ItemDescriptions in its order (as decoded, keys with or without their
	// trailing underscores). {"added": the descriptions to append, in order
	// (as the server keeps them), "clips", "super", "superior": the type
	// tables, "errors": what install would push_error}
	static godot::Dictionary additions(const godot::Array &bundled);
};
