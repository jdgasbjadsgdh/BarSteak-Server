# EGY drones — running research notes

Everything learned about the engineer drones (`hulk.sdrone`, `hulk.bdrone`)
from the egy_ai_capture logs, written down as it is found. The spec built
from this is `EGY_DRONE_BEHAVIOUR.md`. Earlier findings (35 solo drones,
`egy_ai_drones.py`) are in `EGY_BOSS_MEASURED.md` "Drone flight / fire";
this file re-checks them on everything.

Labels: MEASURED (counted in the captures), DERIVED (inferred from measured
numbers), UNRESOLVED.

## 0. Data and tools

- `research/tools/egy_analysis/egy_dr_extract.py`: every drone in every
  capture (both folders + `research/egy_ai_logs/`, 87 files), one file at a
  time, with its engineer, its shots, the fighter over its life and the
  terrain -> `$EGY_LZ_CACHE/drones.pkl` (35 s).
- `egy_dr_lib.py`: the flight cut into straight legs (8 directions; a step is
  one streamed `to` of ~50 ms), the fighter's feet live or late, rel =
  fighter feet minus drone feet (+y = fighter below).
- `egy_dr_decide.py`: the drone's decision points (end of the rise, end of
  each full 5.12 s leg) and what it did at each.
- Coordinates: logical px in the capture's frame; game = capture + (304,
  640). Feet = (centre x, bottom y); a drone is 24 x 32.

## 1. Inventory (MEASURED)

311 drones: 173 in boss rooms, 138 in preboss rooms; 152 bdrone, 155 sdrone
(elite), 4 bdrone in a normal-tier preboss (250 hp there). 227 in solo
rooms. 273 were seen from birth; 38 carry `pre` = already alive when they
came into the fighter's view (their first row is mid-flight; left out of the
birth / launch analyses).

The capture does not link a drone to its engineer (no `cr` on its `sp`).
Paired by position: at a drone's first row the nearest engineer's feet are
13.8 px away (q50; q10 13.2) -- it is born with its feet **13.0 px above the
engineer's** and its left edge on the engineer's (x offset -0.5 = the 25 vs
24 px widths), **facing as the engineer** (284 of 311).

Shots are linked: `sp.cr` = the drone's id on every sgmbullet / dronebomb
it makes (5352 in all).

## 2. The flight is a velocity that slides along terrain (MEASURED)

Legs are straight: 8 directions at 1950 units a tick going right or down
(76.3 px/s) and 2000 left or up (78.1 px/s) PER AXIS, so a diagonal is both
at once (~109 px/s). A diagonal blocked on one axis becomes the other (UR
against a wall -> U; a climb under a ceiling -> R); against a wall a
horizontal leg stops ("pinned", see 6).

Poses: 1 (air) while waiting; 3 (fly_vert) during the rise and any
diagonal; 2 (fly_horiz) on a horizontal leg.

## 3. The drone's decisions (MEASURED, `egy_dr_decide.py`, all born drones)

It decides at the end of the rise and at the end of each 5.12 s horizontal
leg; a climb or dive starts only there (every diagonal starts on the tick a
rise or a full leg ends). Horizontal direction:

| context | next horizontal leg |
| --- | --- |
| after the rise | **the way it faced at birth, 87 of 87** (= its engineer's facing then, 85 / 87) |
| after a plain leg | **the other way, always** (R after L 130, L after R 99, never the same) |
| after the leg that followed a climb or dive | **LEFT, 40 of 40** (+2 climbs) |

That last row is the "L10.3" legs seen everywhere: after a climb or dive to
the LEFT the drone flies left for a leg, then decides "left" again -> 10.3 s
left; after one to the RIGHT it flies right a leg, then left. An
implementation quirk of the original (a direction variable a diagonal
resets?) -- kept as measured.

The facing flips at each decision, ~50..100 ms before the next leg starts.

## 4. Climb / dive at a decision (MEASURED, 470 decisions)

With the fighter within **290 px** (feet to feet, a circle) on the view
**~200..250 ms late** (25 of 470 decisions misfit; a box fits worse), the
drone goes diagonally **toward the fighter's side**:
- **climb** (UR / UL) if the fighter is less than ~150..170 px below it
  (anywhere above, level, or up to ~150 below);
- **dive** (DR / DL) if it is ~170..300 px below.
Outside 290 px: the horizontal leg of section 3.

It holds the diagonal until its feet are **~150 px above where the fighter
was at the decision** (solo climbs, view 150..250 ms late: q25 130, q50
141..149, q75 160..164, IQR 30 px; dives the same, n 11) -- the target
height is FIXED at the decision; measured against the fighter at the end
the climb ends are scattered (IQR ~270 px). Climbs also end at the room's
ceiling (boss room: feet y -592 in capture = game 48; 3 cases). Then a
horizontal leg the diagonal's way, 5.12 s.

The old "climbs until its feet are 165 px above the target (median of 8)"
is this rule measured at the end; the old "no dive" is wrong: 22 dives.

## 5. Launch (MEASURED, solo, born drones)

A born drone hangs where it was made (no movement at all; its engineer walks
off) until the fighter comes into a **box around it: |dx| <= 295, |dy| <=
315 px, feet to feet, on the view ~150 ms late** -- 123 of 129 solo drones
launch within 0..0.6 s of the box's first entry (the box beats every
circle: a circle of 320 fits 107). The delay after entry: q10 0.013, **q50
0.049**, q90 0.15 s -- the next 50 ms tick, not a half-second check (the
game's WAKE_CHECK 0.5 was DERIVED from 17 launches). 3 of 129 had the
fighter in the box for 2.6..8.2 s and never launched; 2 launched with it
just outside (-305, -100) and (238, -330).

A hit does NOT launch it: 4 drones shot while waiting with the fighter
outside the box never launched.

## 6. The rise (MEASURED)

Straight up, **1.53 s** (q10 1.51, q90 1.54) = **119.5 px** (q10 117.7,
q90 120.7) at 78.1 px/s. Timed, not a distance: under a solid ceiling it
stops early (18 cases, 19..115 px) and stays pressed there; its first
decision still comes **1.50..1.60 s after the rise began**. 42 drones died
during the rise.

## 7. Patrol legs and the wall pin (MEASURED)

- Leg start to next leg start: 5.10..5.17 s (q50 ~5.13; 5.12 s rounded up to
  the next tick) with no pause between legs (190 of 190).
- A horizontal leg that meets a solid wall ends the drone's flight for
  good: **pinned, 23 of 23 never left the wall** (all their remaining life,
  up to 300+ cycles). The cycle is 0.355 s: still ~0.15 s pressed, 0.10 s
  off the wall (-8 px), 0.10 s back; its facing flips twice a cycle. It
  keeps firing. (A diagonal against a wall slides along it instead: UR ->
  U; horizontal legs only pin.)
- 100 legs were cut short by death, none by anything else.

## 8. Fire (MEASURED, all born drones, 5352 linked shots)

sdrone (3562 sgmbullets):
- the first shot **0.15..0.18 s after the rise ends** (q50 0.16), never
  before; then it fires until it dies, target or no target, from any leg
  (L 1716, R 1455, UR 192, UL 142, DR 13, U 12, pinned 32);
- **bursts of 5..10, uniform** (5: 90, 6: 83, 7: 63, 8: 83, 9: 67, 10: 86;
  shorter ones end in death);
- within a burst **3 ticks (150 ms) 62 %, 4 ticks (200 ms) 38 %** apart
  (1892 / 1170);
- between bursts **2.24..2.38 s** (q50 2.30) from the last shot to the next
  first;
- each shot is in a 132 ms clip (animid 3, ganim 2), created **~109 ms into
  it** (q10 102, q90 117; 2 ticks after the clip starts -- frame 1 at 66 ms
  plus the next tick), not 95 ms;
- **exactly 30 degrees below the horizontal, 228.9 px/s, AHEAD** -- the way
  the drone faces (3424 of 3562; the rest at the facing flips);
- muzzle: the watcher `create` rows (EGY_BOSS_MEASURED: 18.3 px ahead of
  the feet, 1 above) are kept; the `sp` rows here come a tick late
  (15.9 ahead, 5.6 below: the bullet has already moved).

bdrone (553 dronebombs):
- the first bomb **0.85..0.90 s after the rise ends** (q50 0.87);
- then every **2.10..2.16 s (42 or 43 ticks; q50 2.126)**, until it dies;
- in a 1848 ms clip (animid 3, ganim 2), the bomb **808..840 ms into it**
  (q50 823: frame 12 at 792 plus the next tick);
- the bomb falls straight down from rest: gravity **656 px/s^2** (q10 651,
  q90 661), cap 312.5 px/s, lives **0.50 s** (why 6 = lifetime, 545 of
  550) -- exactly the game's DRONEBOMB. (Its first streamed step jumps ~17
  px down and 4 px right: the spawn point correcting, not a velocity -- it
  is +x whichever way the drone flies: left 296, right 250.) Created on the drone's centre
  line ~1.5 px above its feet (watcher; kept).

Both drones start their first attack clip one tick after the rise ends.

## 9. Engineer and drone lifecycle (MEASURED)

- The first drone: **q10 0.35, q50 1.09, q90 2.17 s** after the engineer
  appears (130 engineers seen from birth).
- One drone at a time (5 overlaps of 300: pairing noise). A replacement
  **4.51..4.87 s** (q50 4.78) after the previous drone ended (42).
- The kind: sdrone / bdrone, independent 50 / 50 (sd-sd 12, bd-bd 12, bd-sd
  12, sd-bd 11).
- When its engineer dies the drone goes too: **on the same tick (115)** or
  **0.19..0.34 s later (100; q50 0.28, reason "internal")**, in both
  capture dates and launched or not. A few waiting drones lasted longer
  (pairing noise).
- 500 hp elite (250 in the normal tier), armor 50, no contact damage (no
  `dmg` on its `sp`).

## 10. Drops (MEASURED, loot in the client world `w: m`)

A drop = a `loot-ammo` / `loot-health1` appearing within 0.6 s and ~60 px of
a death. Killed gun lizards: 247 of 973 (25 %). Killed drones: **1 of 130**
(likely a lizard dying next to it). Drones gone with their engineer: **0 of
125**. Drones drop nothing; the game rolled a drop on every drone death.

## 11. The report

`egy_dr_report.py` reprints sections 3..9 from the cache. Its counts: rise
119.5 px / 1.53 s (156); decisions as in 3; range misfits 25 / 470; solo
climb ends q50 149 (n 44), dives 147 (n 5); 22 pinned for good, 100 legs
ended by death; sdrone bursts / ticks / rests as in 8; bdrone first 0.87,
period 2.126; first drone q50 1.09, replacement q50 4.78; drone end after
its engineer's: same tick 93, 0.1..0.4 s 95, later 15; launch box fits 123
of 129.

## 12. Replay: the machine against the real drones (`egy_dr_replay.py`)

Every drone born in a boss room and living 3 s or more (148) replayed
through a port of the game's FLIGHT machine, fed the fighter's recorded
track, from its recorded birth: the path's x error per drone q50 4 px, q75
19, q90 154 (over all drone-time 108 px). With the "LEFT after a diagonal's
leg" rule replaced by plain alternation the error grows (q75 73, q90 196, all
157 px): **the quirk is real**. Pinned: the replay 10, the recordings 8, 6 of
them the same drones at the same moments.

So the recorded drones do pin themselves on the walls, as often as the
machine predicts; left alive long enough (40+ s) many do. USER-REPORTED
(2026-09-28): "This has made drones just continuously bump into the wall"
-> USER-STATED override: at a wall the drone turns round (`_turn_at_wall`: a
fresh leg the other way) instead of staying pinned. Section 7 stays the
record of what the real ones do.

## 13. "Drones also just jitter in the air sometimes" (USER-REPORTED 2026-09-28)

Looked for, in order:
- The flight rules: the replay (`egy_dr_replay.py --rule=turn`, 164 boss
  drones) never turns a drone round within 0.5 s of its last turn.
- The art: the sdrone's fly loop (state 1, flags 1, 924 ms) moves its parts
  about 0.5 px; each shot's clip (state 3, param 2, 132 ms, 2 frames) is a
  recoil -- parts 3..4 px back and up for its second 66 ms frame -- and the
  muzzle flash, then the fly loop again. That is the recorded look (every
  recorded shot sends that clip), 5..10 times a burst.
- **The cause, in the game's code**: `EgyFsm.goto(next)` into the state the
  machine is already in keeps that state's time (the lizards rely on it: a
  state that re-sends itself carries on). `EgyDrone._decide` ended a leg with
  `goto("leg")`, so from the SECOND leg on the leg's clock stayed past 5.12 s
  and the drone decided again on every 50 ms tick, turning round each time:
  in place, its facing and its shots flipping, until the player came within
  290 px and a diagonal (a new state) reset the clock -- to jitter again
  after the next leg. A line-for-line port of the step / think / move code
  (the old entry: 267 turns in 20 s from 6.68 s on; with a fresh clock: turns
  at 6.68, 11.83, 16.98 s). The replay port reset its clock at every decision,
  so it never showed this.
- Fix: `EgyFsm.restart(state)` (enter afresh, its time from 0), used for
  every leg and diagonal a decision starts and for the turn at a wall;
  `egy_verify` now times the second leg too (unrun: no Godot here).
