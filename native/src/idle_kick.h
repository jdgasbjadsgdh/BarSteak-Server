#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <unordered_map>

// A player who sits still in a mission goes back to Eschaton
// (game/server/retail_game.gd _idle_sweep). USER-REQUESTED 2026-11-21
// (relayed): "players could sit still in missions ... We should send players
// to eschaton after some time. Perhaps however long it takes for dropped items
// to disappear so they don't miss out on loot."
//
// The limit: the longest a dropped item stays on the ground. MEASURED
// (research/docs/BOSS_DROPS.md "Timing"): a boss chest lives 120 s on the
// client (the two watched vanished 123-125 s after appearing), and the gear,
// keys and Implant Slots thrown from it or dropped by a kill last 120 s;
// EC, boosts, health and ammo last 15 s (the item catalogue's lifetime,
// 15000 ms, on every supply item; gear carries none, so the 120 s is the
// client's own). LIMIT_MS is the latest measured vanish, 125 s, so the last
// item a player's final press threw (one every 0.2 s) has gone too.
// BARSTEAK_IDLE_KICK_MS sets another limit (tests); 0 turns it off.
//
// Activity is the player's own input: PlayerInput (MT14) that presses a key
// (hit_), releases one (unhit_), or changes the held set (total_). Movement,
// attacks and presses all come from these. Not activity: the client's
// steady traffic (TimePasses MT15, state replies MT13, kit reports
// MT128/129) and a PlayerInput repeating the held keys it last sent.
//
// Never kicked: anyone in a safe room (Eschaton, Home: the world's `safe`
// property) and anyone downed (a Spark, a fallen shell, a bot); their clock
// is held at "now", so leaving that state starts a full limit. A player first
// seen (a login, a rejoin, a room host's new arrival) starts a full limit.
class IdleKick : public godot::RefCounted {
	GDCLASS(IdleKick, godot::RefCounted)

	struct Seen {
		int64_t last = 0;
		int64_t total = 0;
		bool has_total = false;
		bool known = false;
	};
	std::unordered_map<int64_t, Seen> seen;
	int64_t limit_ms = LIMIT_MS;

protected:
	static void _bind_methods();

public:
	static constexpr int64_t LIMIT_MS = 125000;

	IdleKick();

	void set_limit_ms(int64_t ms) { limit_ms = ms; }
	int64_t get_limit_ms() const { return limit_ms; }

	// Whether this decoded PlayerInput ({total_, hit_, unhit_}) is activity;
	// if so the player's clock restarts at now_ms.
	bool note_input(int64_t id, const godot::Dictionary &input, int64_t now_ms);
	// Activity from elsewhere: the clock restarts.
	void note_active(int64_t id, int64_t now_ms);
	// A room where idling is fine: Eschaton, Home, or one marked safe.
	static bool exempt_room(const godot::String &map, bool safe);
	// True once (then the clock restarts) when the player has been idle for
	// the limit in a room that is not exempt and is not downed.
	bool due(int64_t id, const godot::String &map, bool safe, bool downed, int64_t now_ms);
	int64_t idle_ms(int64_t id, int64_t now_ms) const;
	void forget(int64_t id);
	// Drops everyone not in `ids` (players who left).
	void keep_only(const godot::Array &ids);
};
