#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <random>
#include <vector>

// Eschaton's rotating mission gates on the original-client server
// (retail_game.gd "gate rotation"). The user asked whether the real game's
// portal rotation was captured ("there can be multiple egys open and
// stuff"); this is it, from the user's own KEY captures of the live game,
// ~/Downloads/SBPE-Mac-Windows-Parity/key_captures/2026110[67]-* (six visits
// to Eschaton, 5-204 s each, three live server worlds), and the September
// Eschaton snapshot (research/docs/references/eschaton_capture_20260918_
// 133540.json). Write-up and every number: research/docs/PORTAL_ROTATION.md.
//
// MEASURED:
// - 36 fixed gate slots (the September snapshot's 34 + 2 more), 33-36 of them
//   standing at any moment; the Star Cathedral's portal is apart.
// - Each slot holds one of the 16 gates (the 8 zones and their Elites),
//   picked anew each time, duplicates common. Mix over 248 portals: no gate
//   apart from uniform (chi-square 20.6, 15 df).
// - A new gate: Create {xmp ymp wmp 55 hmp 80, interact 1, recommend 1, vid
//   nu<zone>portal}, then interactdescription {type 3, gatename, requireddeed,
//   mk, numused 0, totaluses 40} and, for a zone that takes a key,
//   interactreaction {keyuse}.
// - Every live portal draws at z 0 with pose 1, draw, decorate and
//   boundsworld set (the September snapshot, 34 of 34); without z the client
//   draws an object at 40, behind scenery (DECOMPILED getObjectZ).
// - Unopened, it lives 301 s: interact goes 0 at 300.0 s and it is destroyed
//   1.0 s later with reason 1 (snapshot posetime + time to the destroy:
//   301.0 s every time).
// - Its slot gets a new gate 10.4-19.1 s after the destroy (32 of 32 pairs,
//   both after an unopened gate's end and an opened one's).
// - Opened (a key used): the same object, vid <zone>portal, lifetime 240000,
//   interact 255, interactreaction cleared (a ModifyProps with no value),
//   description numused 1 and requireddeed -1. Every entry adds one to
//   numused. When the lifetime runs out it is destroyed with reason 6.
// - mk is fixed per gate; DECOMPILED (Mac 1.14.6 GateInteractElement::create
//   0x1000b7270): the tooltip's "Difficulty" line, _difficultyMap {1 Low,
//   2 Medium, 3 High, 4 Very High, 5 Extreme}.
// - requireddeed: an unopened Elite gate carries its normal zone's ZoneType
//   (Elite Fire Forest 1 ... Elite Vanquished 7; Elite Frozen Blight -1),
//   every other gate -1. DECOMPILED (0x1000b6700): unless -1, the client tests
//   that bit of the player's AccountProgress.deeds and, without it, shows
//   "You must complete a <zone> to open this portal" in red with no press
//   prompt. This server sends -1 (REQUIRE_DEEDS): its deeds come only from
//   the missions it runs, and of the normal zones only the Graveyard is one.
//
// INFERRED: a gate's refill delay is uniform 10-20 s; the gate mix uniform
// over the gates this server can play; a gate closed early (full, its boss
// beaten, its instance emptied) goes with reason 1 and refills like any
// other; at boot every slot stands with a random age so the gates do not all
// end together.
class GateRotation : public godot::RefCounted {
	GDCLASS(GateRotation, godot::RefCounted)

public:
	// MEASURED (header comment), in ms.
	static constexpr int64_t SHUT_MS = 300000;
	static constexpr int64_t GONE_MS = 301000;
	static constexpr int64_t OPEN_MS = 240000;
	static constexpr int64_t REFILL_MIN_MS = 10000;
	static constexpr int64_t REFILL_MAX_MS = 20000;
	static constexpr int64_t TOTAL_USES = 40;
	static constexpr int64_t INTERACT_SHUT = 1;
	static constexpr int64_t INTERACT_OPEN = 255;
	// This server's own: the gates' object ids (retail_game.gd's other
	// ranges end below 6300000), and whether requireddeed is sent.
	static constexpr int64_t OBJECT_BASE = 7000000;
	static constexpr int64_t OBJECT_SPAN = 1000000;
	static constexpr bool REQUIRE_DEEDS = false;

protected:
	static void _bind_methods();

private:
	struct Gate {
		int64_t oid = 0;
		int spec = -1;
		int64_t born = 0;
		bool open = false;
		int64_t used = 0;
		int64_t closes_at = 0;
		// the lifetime fell (crowd rule): left out of one publication so the
		// next one sends it (the publisher never re-sends a falling lifetime)
		bool cut = false;
	};
	// What props_of makes a gate's row from, at one moment (objects()).
	struct Made {
		int64_t oid = 0, spec = -1, used = 0, total_uses = 0, keyuse = -1, interact = 0, lifetime = -1;
		bool open = false;
		godot::Rect2 box;
		bool operator==(const Made &o) const {
			return oid == o.oid && spec == o.spec && used == o.used && total_uses == o.total_uses && keyuse == o.keyuse
					&& interact == o.interact && lifetime == o.lifetime && open == o.open && box == o.box;
		}
	};
	struct Slot {
		godot::Rect2 box;
		Gate gate;
		// objects(): the row last made for this gate and what from; the same
		// Dictionary while that is unchanged
		godot::Dictionary row;
		Made made;
		int64_t refill_at = 0;
		// the gates (SPECS indices) this slot may hold; empty: every playable
		std::vector<int> allowed;
		bool restricted = false;
		// set_slot_elite_share: the chance a refill is an Elite gate (< 0: none,
		// every allowed gate alike)
		double elite_share = -1.0;
	};
	std::vector<Slot> slots;
	std::vector<int> playable;
	// set_slot_gates: per slot, the gate names it may hold (none: any playable)
	godot::Array slot_gate_names;
	// set_slot_elite_share: per slot, the Elite share (< 0 or none: alike)
	godot::Array slot_elite_share;
	// set_normal_cap: the most standing gates of any one normal (not Elite)
	// zone; 0: no cap
	int64_t normal_cap = 0;
	godot::Dictionary routes; // gate name -> {"map", "keyuse"}
	godot::Dictionary destroyed; // oid -> DestroyReason name
	std::mt19937_64 rng;
	int64_t serial = 0;
	int64_t total_uses = TOTAL_USES;
	double speed = 1.0;

	int64_t scaled(int64_t ms) const;
	int64_t refill_delay();
	void fill(Slot &slot, int64_t now, int64_t age);
	Slot *find(int64_t oid);
	const Slot *find(int64_t oid) const;
	godot::Dictionary props_of(const Slot &slot, int64_t now) const;

public:
	// The 16 live gates: [name, shut vid, open vid, mk, requireddeed,
	// keyuse, r4 boss map ("" none)], MEASURED but the boss map (this build's).
	static godot::Array gates();
	// The two live gate slots the September snapshot lacks, as Rect2s in
	// EschatonMap's coordinates (the client's + EschatonMap.SHIFT).
	static godot::Array extra_slots();
	static int64_t open_ms_measured() { return OPEN_MS; }

	// Starts the rotation: `slot_boxes` (Rect2s) are the slots it fills,
	// `destinations` gate name -> {"map": destination, "keyuse": zone or -1}
	// the gates this server can play (only those stand). `uses`: the
	// totaluses shown. BARSTEAK_GATE_CLOCK=<factor> (development) runs the
	// measured timings that many times faster.
	void setup(const godot::Array &slot_boxes, const godot::Dictionary &destinations, int64_t seed, int64_t now, int64_t uses);
	// Before setup: per slot (setup's order), an Array of the gate names that
	// slot may hold; an empty Array (or none given) means every playable gate.
	// A slot whose names are none of the playable ones stays empty. Ours:
	// USER-REQUESTED 2026-11-13 ("this portal here should only rotate between
	// fb and ff, and fb and ff should only appear there"), set by the glue.
	void set_slot_gates(const godot::Array &per_slot);
	// Before setup: per slot (setup's order), the chance (0..1) that a refill
	// is an Elite gate, then any Elite one alike, else any other alike; < 0
	// (or none given): every allowed gate alike. A slot whose allowed gates
	// are all Elite or all not ignores it. USER-STATED 2026-11-21 (relayed):
	// "on the right side, 33% of the portals that rotate and don't have a
	// fixed portal assignment should be elite", set by the glue.
	void set_slot_elite_share(const godot::Array &per_slot);
	// Before setup: at most `cap` gates of any one normal (not Elite) zone
	// stand at once, Eschaton-wide (0: no cap). A slot that may hold more than
	// one gate draws only from the zones under the cap, counting every other
	// slot's standing gate and every empty one-gate slot as held for its own
	// gate (so a zone's own slot refilling never makes one too many); with an
	// Elite share and no normal zone left, it draws Elite. USER-STATED
	// 2026-11-21 (relayed): "For the whole map, make it so that there can only
	// be at most two of non elite maps in eschaton" -- confirmed: at most 2
	// portals of each normal map at once.
	void set_normal_cap(int64_t cap);
	// Advances to `now`: unopened gates shut at 300 s and go at 301 s; empty
	// slots refill. Returns what happened: [{"event": "shut"|"gone"|"new",
	// "oid", "slot", "gate"}].
	godot::Array tick(int64_t now);
	// Every standing gate's wire properties, oid -> Properties.
	godot::Dictionary objects(int64_t now);
	// oid -> {"box": Rect2, "destination", "gate": name, "open": bool,
	// "pressable": bool, "slot", "numused"} for every standing gate.
	godot::Dictionary targets(int64_t now) const;
	// One standing gate as targets() has it, or {}.
	godot::Dictionary gate(int64_t oid, int64_t now) const;
	// A key opened gate `oid` (until `closes_at`); false if it is not a
	// standing, pressable, unopened gate.
	bool open(int64_t oid, int64_t now, int64_t closes_at);
	// Entries so far (numused).
	void set_used(int64_t oid, int64_t used);
	// The open gate now shuts at `closes_at` (only ever sooner).
	void set_closes(int64_t oid, int64_t closes_at);
	// The gate goes now with `reason` (a DestroyReason name: "LIFETIME" when
	// its time ran out, else "INTERNAL"); its slot refills later.
	bool close(int64_t oid, const godot::String &reason, int64_t now);
	// The destroy reasons since the last call, oid -> name (for
	// StarBreakServer.set_world_events).
	godot::Dictionary take_destroyed();
	// The open gates' oids.
	godot::Array open_gates() const;
	// The measured open time, at the development clock.
	int64_t open_ms() const;
	int64_t slot_count() const { return int64_t(slots.size()); }
	double clock_speed() const { return speed; }
};
