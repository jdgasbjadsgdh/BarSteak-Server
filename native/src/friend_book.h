#pragma once

// Friends and the social name check, engine-free (lane R, module R21), for
// the no-Godot hub: RetailFriends' rules (native/src/retail_friends.cpp,
// which holds Object* to retail_social.gd and the server) and retail_social.gd
// _process's once-a-second name check (main's snap58 version), as plain data
// in and messages out.
//
// FriendBook: `players` is the store (lowercase player name -> {name,
// friends, ignores}; a list only when not empty), `names` the online players' names (id -> name, social._name),
// `online` the online ids in order (game.online_ids()), `profiles` the save
// stems present in --profiles (stem -> true; profile_stem(name) names one).
// Messages: ["chat", id, text, error] (server.send_chat), ["friend_line", id,
// {message, chattype 8}] (send_chat_entry), ["links", id, {friendid,
// ignoreid}] (send_user_links: UserLinks 0x2B), ["save"] (the store changed:
// write store_data(players)).
//  * command(players, names, online, profiles, id, command, rest)
//      /friend, /friends (the online ones), /unfriend, /ignore, /unignore:
//      [handled, messages]
//  * online(players, names, online, id, previous)   a login or rename:
//      the list moves with a rename, others' lists follow it, the friends
//      online line, the links, "<name> is online." to those who marked them
//  * lists(players), store_data(players), load_data(parsed), profile_stem(name)
//
// SocialTick.tick(state, online, here, usernames, factions, host_mode)
//      `state` {names, invites, reply_to} (retail_social.gd's), `here` the
//      located ids in order (game.locations), `usernames` their characters'
//      (absent: none). Forgets who left the server, then for each new or
//      changed name: ["friends_online", id, old] (not on a room host),
//      ["chatname", id, name], ["faction_rename", key, old, name] (done in
//      `factions`; then ["save_factions"]) and ["faction_check", id, key,
//      faction name] (the character's factionname set to it, erased for no
//      key, when it differs: _apply). Null where the script would stop on a
//      type error, before anything has changed.
// References: RetailFriends (the store's rules) and _name_check_script in
// retail_social.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class FriendBook : public godot::RefCounted {
	GDCLASS(FriendBook, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t CHAT_FRIEND = 8;
	static constexpr int64_t MAX_FRIENDS = 100;
	static constexpr int64_t MAX_IGNORES = 100; // ours, as MAX_FRIENDS
	static godot::Array command(godot::Dictionary players, const godot::Dictionary &names, const godot::Array &online, const godot::Dictionary &profiles,
			int64_t id, const godot::String &command, const godot::String &rest);
	static godot::Array online(godot::Dictionary players, const godot::Dictionary &names, const godot::Array &online, int64_t id,
			const godot::String &previous);
	// does `who` ignore `speaker` (/ignore)
	static bool ignoring(const godot::Dictionary &players, const godot::String &who, const godot::String &speaker);
	static godot::Dictionary lists(const godot::Dictionary &players);
	static godot::Dictionary store_data(const godot::Dictionary &players);
	static godot::Dictionary load_data(const godot::Variant &parsed);
	static godot::String profile_stem(const godot::String &name);
	static bool default_player_name(const godot::String &name);
};

class SocialTick : public godot::RefCounted {
	GDCLASS(SocialTick, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant tick(godot::Dictionary state, const godot::Array &online, const godot::Array &here, const godot::Dictionary &usernames,
			godot::Dictionary factions, bool host_mode);
};
