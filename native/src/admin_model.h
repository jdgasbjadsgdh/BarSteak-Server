#pragma once

// The shared command model's commands on data, engine-free (admin commands
// lane, module AC2), for the no-Godot hub: what retail_game.gd _run_route's
// "commands" route does -- server/retail_commands.gd run (the Toaster's own
// /set mk, /give and /toaster items; the character model read, the command,
// the not-in-the-real-game rule, the /set name check, the loot, drops and
// chest, the write back) with scripts/admin_commands.gd execute on lane IP's
// plain model (RetailModel, retail_model.h) -- returned as actions.
//
//  * run(books, tables, ctx, text)   one "commands"-route line
//      (AdminPlay's ["commands", id, text]).
//  * tables_ok(tables)
//
// books (the hub's, changed in place): models {id: RetailModel state} --
//   RetailCommands' per-client model, kept between commands as the script
//   keeps it (RetailModel.fresh() for a new one). Shared with AdminPlay's.
// tables: native/standalone/data/admin_tables.json's "model" part
//   (game/tools/admin_tables.gd), plus "boss_tables" (DeathPlay's, /revive).
// ctx:
//   id, admin (RetailSocial.is_admin), portal_keys,
//   character   server.get_character(id) ({} while loading),
//   live        server.get_player(id) (the client's last reported state),
//   names, steps, clip_types, super_types   the server catalogue's name table
//               (NewPlayerTables.catalogue_names), roll steps
//               (NewPlayerTables.roll_steps), RetailCatalogueNative
//               .additions(bundled).clips / .super,
//   feet        Vector2: the stand-in's position (players[id].global_position),
//   room        {key, map, in_mission, rapid (EgyRapid.on), no_hit
//               (egy_no_hit)} of the caller's room, absent when none,
//   egy         present when the caller's room has a Graveyard fight (an
//               EgyFight node in Godot's room): /set turrets|seeking|shotgun
//               then go to it (["egy_command"]),
//   depository  {counts, until, always_open, shared, now_s} (AdminPlay's),
//   death       DeathPlay's hub (/revive),
//   name_taken  {name: why ("" free)}: StarBreakServer.name_in_use(id, name),
//               else "a faction member has it" when RetailSocial
//               .faction_member_named(name) and it is not the caller's own
//               name; a name it needs and lacks comes back as the only
//               action ["need_name", name]: call again with it,
//   version_lines (build_info.gd lines()), netinfo {clients, wire_deltas,
//               map (game.locations.get(id, "loading")), last_disconnect}.
//
// Actions, in order:
//   ["chat", id, text, error]
//   ["save_character", id, character, refresh]   server.set_character
//   ["delta", id, delta]                          server.send_delta
//   ["control", id, name, value]                  server.client_control
//                                                 (clear, leave, heal, hurt,
//                                                 clipboard)
//   ["note_loot", id, at, type]                   game._note_loot(id, at, type)
//   ["spawn_chest", id, contents, preset, fail_line]   MissionChest
//               find_floor beside the caller and place(room, feet, contents)
//               with the chest's "preset" meta when `preset` is not "". No
//               floor: send fail_line as an error and carry out NONE of the
//               actions after this one (the script returns there).
//               contents: {"gear": item fields},
//               MissionDrops specs ({kind, key|zone|amount, tier}) and
//               {"native": ItemProperties} (the Toaster's gear).
//   ["opensc", id, event]                         cathedral_opened_by_command
//   ["closesc", id, until]                        the Cathedral's window ends
//   ["room_setting", key, "rapid"|"no_hit", on]   the room's /rapid, /nohit
//   ["egy_command", id, key, text]                the Graveyard fight's /set
//                                                 turrets|seeking|shotgun
//                                                 (it answers)
//   ["model_command", id, text]                   /toaster items (the
//                                                 server's catalogue:
//                                                 ExtraShells.item_lines)
//   DeathPlay's actions for /revive
//   ["log", line]
// Null where the inputs are not those shapes. Script reference:
// retail_commands.gd and admin_commands.gd; tools/admin_model_native_verify
// runs both.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class AdminModel : public godot::RefCounted {
	GDCLASS(AdminModel, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant run(godot::Dictionary books, const godot::Dictionary &tables, const godot::Dictionary &ctx, const godot::String &text);
	static bool tables_ok(const godot::Dictionary &tables);
	static godot::Dictionary perf_chest_items(const godot::Dictionary &tables, const godot::Dictionary &catalogue, const godot::Dictionary &steps);
};
