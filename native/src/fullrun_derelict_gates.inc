// Custodian stage gates (research/docs/DERELICT_DESIGN.md stage 2). Included
// inside DerelictRun by fullrun_derelict.cpp, after the combat file; hooked
// from custodian_feedback (custodian_gate_admin, custodian_gate_hold) and
// custodian_step (custodian_gate_release).
//
// Both live elites gate their bosses by time, so a big party cannot skip a
// stage: ETL's phases need >= 40,000 damage AND >= 60 s (MEASURED: 246.5 s
// with ~21 players, 252.3 s with 2); EGY's generators arm for 3.95 s windows
// (group kill 110.7 s). The Custodian keeps its requested HP and its
// per-player scaling; each stage now also lasts at least STAGE_MIN_SECONDS
// (4 x 75 = 300 s, 1.2 x ETL). Until a stage's time is up its vulnerable part
// keeps at least 1 HP (the reactor stage holds the core just above the 30 %
// meltdown threshold); when the time is up, a part already at its floor
// breaks at once, as its last hit would have broken it.

static constexpr double STAGE_MIN_SECONDS = 45.; // 60 % of 75 with the health (stage 11)
struct CustodianGate { int stage = -1; double since = 0; bool skip = false; };
std::map<const Room *, CustodianGate> custodian_gates;

CustodianGate &custodian_gate(const Room &room) {
	CustodianGate &gate = custodian_gates[&room];
	if (gate.stage != room.boss.stage) { gate.stage = room.boss.stage; gate.since = room.time; }
	return gate;
}
bool custodian_gate_open(const Room &room) {
	CustodianGate &gate = custodian_gate(room);
	return gate.skip || room.time - gate.since >= STAGE_MIN_SECONDS;
}
// The core's hold in the reactor stage: one point above the meltdown line.
int custodian_reactor_hold(const Room &room) const { return int(room.boss.maxhp[0] * CUSTODIAN_MELTDOWN) + 1; }
// Seconds left in the current stage's gate (0 when open), for status/tests.
double custodian_gate_left(const Room &room) {
	if (!room.boss.active || room.boss.dead) return 0;
	CustodianGate &gate = custodian_gate(room);
	return gate.skip ? 0 : std::max(0., STAGE_MIN_SECONDS - (room.time - gate.since));
}
// Hook 0, first in custodian_feedback: the server's own admin tool
// (FullRun.admin_skip, feedback "admin_skip") lifts the gates in this room so
// a test can reach the victory at once. Players cannot send feedback kinds.
bool custodian_gate_admin(Room &room, const Dictionary &feedback) {
	if (String(feedback.get("kind", "")) != "admin_skip") return false;
	custodian_gates[&room].skip = true;
	return true;
}
// Hook 1, in custodian_feedback right after a part's HP is lowered: hold it at
// the stage's floor while the stage's time is not up.
void custodian_gate_hold(Room &room, int part) {
	const Custodian &b = room.boss;
	if (!b.active || b.dead || custodian_gate_open(room)) return;
	int floor = (part == 0 && b.stage == 3) ? custodian_reactor_hold(room) : 1;
	if (room.boss.hp[part] < floor) room.boss.hp[part] = floor;
}
// Hook 2, in custodian_step once the boss is active: a stage whose time is up
// lets a part already at its floor break. True when that killed the boss.
bool custodian_gate_release(Room &room, Array &events) {
	Custodian &b = room.boss;
	if (!b.active || b.dead || !custodian_gate_open(room)) return b.dead;
	for (int part = 0; part < 4 && !b.dead; ++part) {
		bool vulnerable = (b.stage <= 1 && part >= 2) || (b.stage == 2 && part == 1) || (b.stage >= 3 && part == 0);
		if (!vulnerable || b.hp[part] <= 0) continue;
		int held = (part == 0 && b.stage == 3) ? custodian_reactor_hold(room) : 1;
		if (b.hp[part] > held) continue;
		if (part == 0 && b.stage == 3) {
			// the meltdown line: the next stage starts as its own rule would
			b.hp[0] = int(b.maxhp[0] * CUSTODIAN_MELTDOWN);
			props(room, events, b.ids[0], d({{"hitpoints", b.hp[0]}}));
			b.stage = 4; b.attack_age = -1; b.attack_at = room.time + 1.5;
			break;
		}
		custodian_feedback(room, events, d({{"kind", "damage"}, {"victim", b.ids[part]}, {"value", b.hp[part]}}));
		break;
	}
	return b.dead;
}
