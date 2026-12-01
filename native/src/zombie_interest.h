#pragma once

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <map>
#include <vector>

// Crowds of simple enemies, the Lab mid's pogo zombies (fullrun_lab_mid.cpp),
// without a population cap (USER-REQUESTED 2026-11-22: "make the ETL/TL mid
// zombie cap unlimited without crashing").
//
// What crashed (USER-REPORTED 2026-11-12, "it created a crash loop"): the
// original client's state reply. It answers a Delta that sets
// `staterequested` with a ServerDeltaAck holding one row per server object it
// holds, its whole Properties (WorldClient::handleServerDelta, DECOMPILED Mac
// 1.14.6 0x1000f4aa0; the desktop module's write_state keeps the rows with hit
// points), and a native message's length is 16 bits ("message 13 too long:
// 65695"). MEASURED: the retail server never sets `staterequested` (0 of
// ~222,000 Deltas, research/docs/NET_SMOOTHNESS.md), so retail clients never
// wrote one and survived 974 zombies; this server asks every tick to credit
// hits (research/docs/CLIENT_HIT_AUTHORITY.md).
//
// So each client is published only the crowd it can report on: the budgeted
// rows nearest its player that fit the state-reply budget left after every
// other hit-point row (HpObjectCap::BUDGET, the same estimate). The others
// are not on its screen, and a zombie it is not sent cannot touch it. A
// zombie coming into range is created there with its running law; one going
// out is destroyed there (INTERNAL). research/docs/LAB_MID_ZOMBIE_LOAD_2026-11-22.md
// has the measurements.
namespace zombie_interest {

// The kernel steers these objects with client laws it changes over time
// (walk, hop, a landing's short `to`): every law is published as a MOVE,
// with the position it starts from, and none ever falls back to streamed
// move-tos (server_glue_rows.cpp client_law, starbreak_server.cpp
// property_changes).
bool steered(const godot::Variant &vid);
// Published per client within its budget, nearest first (publish_world,
// enter_world); left out of HpObjectCap's room-wide count.
bool budgeted(const godot::Variant &vid);
// The budget for a client's budgeted rows' share: HpObjectCap::BUDGET, or
// BARSTEAK_CROWD_BUDGET (bytes; tests).
int64_t budget();

// One publication's budgeted rows, measured once and shared by its clients.
//
// `compact`: measured for a client whose module writes compact state replies
// (report 136 "compact-rows=1", HpObjectCap::estimate_compact_row; tl-mid
// session, 2026-11-29). USER-REQUESTED 2026-11-29 ("There's a feature where
// only the zombies close by are rendered. I don't like that", wanting as many
// as possible, all shown): such a client's rows are ~4x smaller, so the same
// budget holds every zombie of a room up to ~2,600 (21 B each, against
// ~530 full rows), and none is left out below that. A client without the
// flag keeps the full-row budget, which is what keeps its reply under the
// original client's 16-bit message length.
class Crowd {
public:
	Crowd(const godot::Dictionary &objects, int64_t budget, bool compact = false);
	// false: every budgeted row fits, whoever looks
	bool limited() const { return limited_; }
	int64_t size() const { return int64_t(rows_.size()); }
	// The budgeted ids a client at `at` (mPixels) is not sent: past the
	// budget, the farthest first. Rows in `known` (its last view) count as
	// 20 % nearer, so a zombie at the edge does not come and go.
	godot::Array left_out(const godot::Vector2 &at, const godot::Dictionary &known) const;

private:
	struct Row {
		godot::Variant id;
		double x, y;
		int64_t bytes;
	};
	std::vector<Row> rows_;
	int64_t room_ = 0;
	bool limited_ = false;
};

// `objects` without `left_out`, as a new Dictionary (rows shared).
godot::Dictionary without(const godot::Dictionary &objects, const godot::Array &left_out);

// A steered law as the original client runs it (WorldObject::addTime,
// DECOMPILED; its port: game/scripts/world/world_object.gd _vel_move,
// _linear_move): `vel` {xvel, yvel, yaccel, minyvel, maxyvel}, `to` {xmp,
// ymp, dt} or `waypoint` {points}. Where it has carried an object from
// `from` after `ms`; `ended` once a path (to, waypoint) is done.
godot::Vector2 law_position(const godot::Dictionary &law, const godot::Vector2 &from, double ms, bool *ended = nullptr);
// The law as it runs `ms` in (what a create carries): a vel's speed stepped
// on, a path's points left; empty once a path is done.
godot::Dictionary law_after(const godot::Dictionary &law, const godot::Vector2 &from, double ms);

// A room's steered objects on the publications' own clock (publish_world).
// The clock is the sum of the publications' credited dt, which is the
// original client's clock: each Delta advances it by its dt. A steered row
// (row "steered", server_glue_rows.cpp) is rewritten in a new Dictionary:
//   xmp, ymp   where its law has carried it by now;
//   move       the law as it runs now (a create, a late joiner);
//   law_origin [x, y, law]: the law as it began and where, the same Array
//              while it runs (property_changes sends a new one as XMP, YMP
//              and MOVE: the client takes it up at the same point).
// The object's queued laws (row "law_taken", oldest first) that are new to
// it begin now, in order; a path among them that the publication never
// carried is taken to its end. MEASURED 2026-11-22 (research/docs/
// LAB_MID_ZOMBIE_LOAD_2026-11-22.md): with the server's copy running laws on
// its own frames, a law went out up to ~200 ms after the copy took it up, and
// the client was corrected by up to 88 px (p95 7.6 px with 1000 zombies).
//
// A row that comes in as the same Dictionary as last time (its room reused
// it: nothing about it changed) goes out as its last published row while its
// law runs on (2026-11-30: 1,300 zombie rows rewritten and diffed every
// publication were most of a Temple mid publication). Its xmp/ymp then lag
// where the law has carried it, which no client reads (each runs the law
// itself; property_changes sends only a new law_origin). They are brought up
// to date when the law changes or a path ends, and every REFRESH_EVERY
// publications in turn (a crowd's distances); a create (a CreateWorld, a
// zombie coming into a client's view) takes current() instead.
class Steering {
public:
	static constexpr uint64_t REFRESH_EVERY = 10;
	godot::Dictionary publish(const godot::Dictionary &objects, int64_t dt);
	// the steered row `id` as of the last publication's moment, made now
	// (empty: not steered here)
	godot::Dictionary current(int64_t id) const;
	bool has(int64_t id) const { return steer_.count(id) > 0; }

private:
	struct Steer {
		godot::Vector2 from;
		godot::Dictionary law; // as it began; empty: standing
		double start = 0;
		godot::Array origin;
		godot::Variant last_taken; // the newest law it took from the queue
		godot::Variant input; // the room's row it was last made from
		godot::Dictionary published; // what went out for it
		double end_at = 0; // where its path ends (a vel: never)
		uint64_t seen = 0;
	};
	double clock_ = 0, at_ = 0;
	uint64_t publication_ = 0;
	std::map<int64_t, Steer> steer_;
};

} // namespace zombie_interest
