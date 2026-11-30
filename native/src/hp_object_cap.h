#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>

// Keeps the original client's state reply under its message length
// (game/server/retail_game.gd, after _objects).
//
// USER-REPORTED 2026-11-13 (Oracle, Elite Temple of the Lost mid): "it
// created a crash loop". The room grew to 785-829 objects in a minute, and
// the client aborted on every visit: "F ServerConnection.cc:136] message 13
// too long: 65695". Message 13 is the ServerDeltaAck the client sends for
// each Delta that asks for its world state (WorldClient::handleServerDelta,
// DECOMPILED Mac 1.14.6 0x1000f4aa0): one row per server object it holds,
// and native messages carry a 16-bit payload length. The desktop module's
// write_state keeps only the rows with hit points (a value other than -1).
// This is the guard for any room. A crowd (zombie_interest.h: the Lab mid's
// zombies, no longer capped at their source) is not counted or muted here:
// publish_world sends each client the crowd nearest it that fits what these
// rows leave of the budget.
//
// USER-REPORTED 2026-11-13, against the first version (300 rows, the newest
// left out of the publication): "sometimes in etl boss, when the arms spawn
// enemies, they are invisible and behave strangely". That room needs more
// than 300 rows. MEASURED, the retail ETL recordings
// (~/Downloads/SBPE-Mac-Windows-Parity/etl_captures, 22 boss visits): 257-359
// hit-point objects at once in a 25 s visit, and up to 690 (455 lab.brambled,
// 24 lab.seeker; 835 objects) in a 188 s fight. Ours: 211 at entry (204
// lab.barmsegment, 6 lab.armclaw, the lab.zomputerc) plus 144-180 brambles.
// Left out, the arms' seekers kept moving and shooting unseen.
//
// So the limit is the real one, bytes, and nothing is ever left out. cap()
// estimates each hit-point row as the client would write it (protobuf sizes
// of the published props, rounded up: estimate_row). Rows are taken from the
// lowest object id up (the room's own boss, arms, walls first; players'
// objects, ownertype 1, always). Once BUDGET is used, the rest are published
// with "hitpoints" -1, the client's "no hit points": it still draws them and
// they act in plain view, but its state reply leaves them out (write_state)
// and it does not hit them, until the room is under the budget again and
// they get their hit points back. MEASURED (hp_object_cap_verify.gd, server
// codec): our ETL boss rows encode to 63-71 B (355 rows: 22.3 KB), so the
// retail peak of 690 rows is ~45 KB, inside the budget.
class HpObjectCap : public godot::RefCounted {
	GDCLASS(HpObjectCap, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// INFERRED: 64 KiB less ~9 KB for the client's own world (its avatar and
	// its objects, in the same reply) and the estimate's error.
	static constexpr int64_t BUDGET = 56 * 1024;
	static int64_t budget() { return BUDGET; }
	// What write_state keeps: "hitpoints" set and not -1.
	static int64_t count(const godot::Dictionary &objects);
	// The estimated state-reply bytes of those rows.
	static int64_t bytes(const godot::Dictionary &objects);
	// One row (WorldState_World_Obj: objid and Properties), estimated.
	static int64_t estimate_row(int64_t objid, const godot::Dictionary &props);
	// The same row from a client module that writes compact state replies
	// (report 136 "compact-rows=1", 2026-11-29: write_state cuts each kept
	// row's Properties to hitpoints and maxhitpoints, the only fields the
	// server reads from them: play_rules.cpp credit_loop, credit_rules.cpp,
	// coop_book.cpp), its hit points counted at their largest (an int32
	// below 0). About 21 B for a zombie, against ~85 B.
	static int64_t estimate_compact_row(int64_t objid, const godot::Dictionary &props);
	// Gives the rows past `budget` hitpoints -1 (in copies of their props, so
	// shared rows are untouched). Returns those ids, ascending.
	static godot::PackedInt64Array cap(godot::Dictionary objects, int64_t budget);
};
