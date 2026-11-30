#pragma once
// A trap's hidden trigger box is spent when a player steps into it.
//
// USER-REPORTED (2026-11-21): "for sbpe players, When they walk over a trap
// trigger (which they can see with sbpe) in the real game, the trap trigger
// and the purple box which identify it dissapear, but in barsteak this does
// not happen." SBPE frames every object with no VID and a nonzero TRIGGER
// (src/sbpe.c draw_triggers); the box goes when TRIGGER does.
//
// MEASURED (research/docs/TRAP_TRIGGERS_2026-11-21.md, every recording's
// server stream): a fired trap trigger is not destroyed; the server sends
// ModifyProps TRIGGER 0 for it 32-115 ms after the recording player's box
// first overlaps it (FB, median 79 ms: the next server tick), or as soon as a
// teammate steps in. FB 25 boxes, EFB 71, the Fungus Cave boss room's wake
// line and drop-in box FC 4 and EFC 28; none fired without it. Door triggers
// (a room link's) go 1 -> 255 instead and are not spent here.
//
// Which runs spend their boxes is each run's (the same research table): the
// Elite Fungal Forest's ambush box, the Unstable Base telepad lines and the
// Elite Starship's jungle boxes stay at TRIGGER 1 after firing in retail.
#include "fullrun_actors.h"

#include <array>
#include <map>
#include <vector>

namespace fullrun {

// Where each player's box went since the room last looked (one step). A warp,
// a blink or a dash jumps the box further between two steps than any trap box
// is deep, so a test of where it is now misses a box it went through.
// USER-REPORTED (2026-11-21, relayed): "It seems as though warping through
// traps doesn't activate them, as it should." `touches` is true when the box,
// moved in a straight line from where the last step saw it to where it is
// now, overlaps the rectangle. A first sight (room arrival) or a jump longer
// than MAX_MP (a respawn, a server teleport: INFERRED limit, see
// research/docs/TRAP_TRIGGERS_2026-11-21.md) is tested where it is only.
class PlayerSweep {
public:
	// once a step, before any test: remembers each live player's box
	void update(const std::vector<const PlayerState *> &players);
	bool touches(const PlayerState *p, double x, double y, double w, double h) const;
	// box (ax, ay, w, h) moved to (bx, by): does it pass through (x, y, bw, bh)?
	static bool swept(double ax, double ay, double bx, double by, double w, double h, double x, double y, double bw, double bh);
	static constexpr double MAX_MP = 600.0 * 512;

private:
	struct Seen {
		double x, y, w, h;
	};
	std::map<int64_t, Seen> last;
	std::map<int64_t, std::array<double, 2>> from;
};

// the session's players (the focused one when the bridge lists none)
std::vector<const PlayerState *> session_players(ActorSession *host);

class TrapTriggers {
public:
	// boxes: actors with no VID and TRIGGER 1 that no room link uses
	void prepare(ActorSession *host);
	// every box a live player overlaps, or went through since the last step
	// (PlayerSweep): TRIGGER 0 (one ModifyProps, this tick); returns how many
	// were spent
	int step(ActorSession *host);
	PlayerSweep sweep;
	size_t armed() const { return boxes.size(); }
	int64_t spent = 0;

private:
	std::vector<int64_t> boxes;
};

} // namespace fullrun
