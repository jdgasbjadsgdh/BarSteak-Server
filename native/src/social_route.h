#pragma once

// retail_social.gd's routing and lookups, engine-free (lane R, module R9).
// The owner/admin/semi-admin rights stay in the script (out of this port's
// scope), as do the sends and the saves; FactionBook and SocialChat have the
// faction commands and tells.
//  * route(text, aliases, subcommands)   handle_text's reading: [command, rest]
//      ([] for a line that is no command)
//  * online(name, names)                 _online (names: id -> username, in
//      online_ids' order)
//  * online_prefix(text, names)          _online_prefix
//  * name_problem(name, min, max)        _name_problem
//  * faction_of(name, factions)          _faction_of
//  * member_of(factions, key, name)      _member
//  * rank_of(factions, key, name)        _rank
//  * remove_member(factions, key, name)  _remove
//  * online_members(factions, key, names)   _online_members (names: the
//      players in rooms)
//  * stale_ids(names, locations)         _process: the ids no longer here
// Null where the script would stop on a GDScript type error; it answers then,
// and nothing has been changed. Script references: the `_*_script` functions
// in retail_social.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class SocialRoute : public godot::RefCounted {
	GDCLASS(SocialRoute, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Array route(const godot::String &text, const godot::Dictionary &aliases, const godot::Dictionary &subcommands);
	static int64_t online(const godot::String &name, const godot::Dictionary &names);
	static int64_t online_prefix(const godot::String &text, const godot::Dictionary &names);
	static godot::String name_problem(const godot::String &name, int64_t min, int64_t max);
	static godot::Variant faction_of(const godot::String &name, const godot::Dictionary &factions);
	static godot::Variant member_of(const godot::Dictionary &factions, const godot::String &key, const godot::String &name);
	static godot::Variant rank_of(const godot::Dictionary &factions, const godot::String &key, const godot::String &name);
	static godot::Variant remove_member(godot::Dictionary factions, const godot::String &key, const godot::String &name);
	static godot::Variant online_members(const godot::Dictionary &factions, const godot::String &key, const godot::Dictionary &names);
	static godot::Array stale_ids(const godot::Dictionary &names, const godot::Dictionary &locations);
};
