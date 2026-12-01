#pragma once

// The chat side of server/retail_social.gd, engine-free: tells (/t, /r:
// _tell_command, _tell), faction chat (/f: _faction_chat), the faction
// summary (/faction: _faction_summary), the roster lines (/froster:
// _roster_lines) and the registry window's roster packet (_send_roster).
// Commands return effects, carried out by the script in order, as
// FactionBook's (faction_book.h), plus:
//   ["entry", id, line]       server.send_chat_entry
//   ["roster", id, data]      server.send_faction_roster
// `online`: [[id, name]] in game.online_ids() order; `located`: the same in
// game.locations order (_online_members). The script keeps its bodies as the
// reference (_*_script, BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

class SocialChat : public godot::RefCounted {
	GDCLASS(SocialChat, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t CHAT_TELL = 1, CHAT_FACTION = 9, MAX_MESSAGE = 300, RC_NOT_IN_FACTION = 30;

	static godot::Array tell_command(int64_t id, const godot::String &me, const godot::String &rest, const godot::Array &online,
			const godot::Dictionary &reply_to);
	static godot::Array tell(int64_t id, const godot::String &me, const godot::String &target_name, const godot::String &message,
			const godot::Array &online, const godot::Dictionary &reply_to);
	static godot::Array faction_chat(int64_t id, const godot::String &me, const godot::String &message, const godot::Dictionary &factions,
			const godot::Array &located);
	static godot::Array faction_summary(int64_t id, const godot::String &me, const godot::Dictionary &factions, const godot::Dictionary &invites,
			const godot::Array &located, const godot::Array &help);
	static godot::Array online_faction(int64_t id, const godot::String &me, const godot::Dictionary &factions, const godot::Dictionary &invites,
			const godot::Array &located);
	static godot::PackedStringArray roster_lines(const godot::String &key, const godot::Dictionary &factions, const godot::Array &online);
	static godot::Array roster(int64_t id, const godot::String &me, const godot::Dictionary &factions, const godot::Array &online,
			const godot::Dictionary &hidden, bool admin);
};
