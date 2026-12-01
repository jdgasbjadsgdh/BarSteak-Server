#pragma once

// The faction membership commands of server/retail_social.gd (/register,
// /finvite, /faccept, /fleave, /fkick, /fpromote, /fdemote, /fowner; and
// the original game's /join and /flogin) and
// their lookups, engine-free. Each command changes `factions` (key -> {name,
// members: [{name, rank}], login when set}) and `invites` (id -> key) in place exactly as
// the script does, and returns what the script then does, in order:
//   ["error", id, text]        _error
//   ["info", id, [lines]]      _info
//   ["notice", key, text]      _notice (to the faction's online members)
//   ["save"]                   _save
//   ["apply", id(, character)] _apply
// Every notice and save comes after every change in each command, so the
// script carrying them out afterwards sees what the script itself saw.
// `online`: [[id, name]] in game.online_ids() order. The script keeps its
// bodies as the reference (_*_script, BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class FactionBook : public godot::RefCounted {
	GDCLASS(FactionBook, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t RANK_OWNER = 100, RANK_OFFICER = 50, RANK_MEMBER = 0;
	static constexpr int64_t MAX_MEMBERS = 50, FACTION_NAME_MIN = 1, FACTION_NAME_MAX = 24;
	static constexpr int64_t MAX_LOGIN = 160; // the client's chat input limit (MEASURED: 160 codepoints)

	static godot::String faction_of(const godot::Dictionary &factions, const godot::String &name);
	static godot::Dictionary member(const godot::Dictionary &factions, const godot::String &key, const godot::String &name);
	static int64_t rank(const godot::Dictionary &factions, const godot::String &key, const godot::String &name);
	static void remove(const godot::Dictionary &factions, const godot::String &key, const godot::String &name);
	static godot::String name_problem(const godot::String &name);

	static godot::Array register_faction(const godot::Dictionary &factions, const godot::Dictionary &invites, int64_t id, const godot::String &me,
			const godot::String &requested, const godot::Dictionary &character, int64_t price);
	static godot::Array invite(const godot::Dictionary &factions, const godot::Dictionary &invites, int64_t id, const godot::String &me,
			const godot::String &rest, const godot::Array &online);
	static godot::Array accept(const godot::Dictionary &factions, const godot::Dictionary &invites, int64_t id, const godot::String &me);
	static godot::Array join(const godot::Dictionary &factions, const godot::Dictionary &invites, int64_t id, const godot::String &me,
			const godot::String &rest);
	static godot::Array set_login(const godot::Dictionary &factions, int64_t id, const godot::String &me, const godot::String &rest);
	// the login message of `name`'s faction ("" for none)
	static godot::String login_message(const godot::Dictionary &factions, const godot::String &name);
	static godot::Array leave(const godot::Dictionary &factions, int64_t id, const godot::String &me);
	static godot::Array kick(const godot::Dictionary &factions, int64_t id, const godot::String &me, const godot::String &rest, const godot::Array &online);
	static godot::Array set_rank(const godot::Dictionary &factions, int64_t id, const godot::String &me, const godot::String &rest, int64_t to_rank);
	static godot::Array set_owner(const godot::Dictionary &factions, int64_t id, const godot::String &me, const godot::String &rest);
};
