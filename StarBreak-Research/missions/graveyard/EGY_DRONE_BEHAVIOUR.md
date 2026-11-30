# EGY drones — behaviour spec (for implementers)

`hulk.sdrone` (the gun drone) and `hulk.bdrone` (the bomb drone): the flying
escorts Scavenger engineers make. Everything here is from the egy_ai_capture
logs of the real game (311 drones, 87 captures; 227 in solo rooms); the
running log with every count is `EGY_DRONE_NOTES.md`, and
`research/tools/egy_analysis/egy_dr_report.py` reprints every number.
Labels: MEASURED, DERIVED (inferred from measured numbers), UNRESOLVED.

Units: px, s, the game's frame (capture + (304, 640)); feet = bottom centre;
+y down. A drone is 24 x 32.

---

## 1. What a drone is

| | sdrone | bdrone |
| --- | --- | --- |
| hp / armor | 500 / 50 (250 in the normal tier) | same |
| contact damage | none | none |
| attack | bursts of sgmbullets, 30 degrees down, ahead | a dronebomb every ~2.13 s, dropped |
| clip (animid 3, ganim 2) | 132 ms | 1848 ms |
| drops on death | **nothing** (1 of 130 killed; 0 of 125 gone with their engineer; gun lizards 247 of 973) | nothing |

It thinks on the server's 50 ms ticks like every StarBreak enemy and is two
state machines run one after the other (the devlog's design, research
`references/crunchy_devlog_creating_enemies.md`): the FLIGHT machine and the
FIRE machine.

## 2. Senses (MEASURED)

The drone sees the fighter's feet late, like the lizards (275 ms) and the
homing missiles:
- to launch: **150 ms late** (the best fit of 3 x 16 x 7 tried);
- at a decision: **~250 ms late** (200..275 fit equally).

## 3. The FLIGHT machine

```
WAIT --(target in the box)--> RISE --(1.53 s)--> DECIDE
DECIDE --(target within 290 px)--> DIAG --(height reached / ceiling)--> AFTER --(5.12 s)--> DECIDE
DECIDE --(else)--> LEG --(5.12 s)--> DECIDE
LEG / AFTER --(a solid wall in the way)--> LEG the other way (USER-STATED; the real ones stay PINNED)
```

Movement: one velocity, **per axis 76.29 px/s right or down, 78.125 px/s
left or up** (1950 / 2000 units a tick; a diagonal is both at once). It
flies (no gravity) and slides along solid terrain: a diagonal blocked on
one axis goes on along the other. Poses: WAIT 1 (air); RISE and DIAG 3
(fly_vert); LEG / AFTER 2 (fly_horiz). It faces the way it flies; the
facing flips at a decision, a tick before the next leg.

### 3.1 WAIT (MEASURED)
Made with its feet **13 px above its engineer's feet**, its left edge on the
engineer's, **facing as the engineer** (284 / 311). It hangs there, not
moving (the engineer walks off), until on a tick the fighter's feet, 150 ms
late, are inside **|dx| <= 295, |dy| <= 315** of its feet (123 / 129 solo
drones; launch q50 49 ms after the box's first entry = the next tick). A
hit does not launch it (4 / 4).

### 3.2 RISE (MEASURED)
Straight up for **1.53 s** (119.5 px). Timed: under a ceiling it stops and
stays pressed; the first decision still comes 1.50..1.60 s after it began.

### 3.3 DECIDE (MEASURED, 470 decisions)
At the end of the rise and of every 5.12 s leg:
1. If the fighter (250 ms late) is within **290 px** of its feet (a circle;
   25 misfits of 470): DIAG toward the fighter's side (x): **up** if the
   fighter's feet are less than **150 px** below its own (above, level or a
   little below), **down** if more. It fixes a height to reach: **its feet
   150 px above where the fighter's feet are now** (on the late view).
2. Else a horizontal LEG:
   - after the rise: **the way it faced when it was made** (87 / 87);
   - after a LEG: **the other way** (229 / 229);
   - after an AFTER leg (the one that follows a diagonal): **LEFT**
     (40 / 40) -- so after a diagonal to the left it flies left twice
     (the "10.3 s" legs), after one to the right it goes right, then left.
   A leg lasts **5.12 s** (to the tick: 5.10..5.17 start to start).

### 3.4 DIAG (MEASURED)
45 degrees toward the side chosen, up or down, until its feet reach the
fixed height (solo climbs end with the fighter's decision-time feet q50 149
px below, IQR 30; dives 147) or the room's ceiling stops it (3). A wall
beside it: it slides along it. 110 diagonals: 98 climbs, 12 dives.

### 3.5 AFTER (MEASURED)
A horizontal leg the diagonal's way, 5.12 s; then DECIDE (whose default is
LEFT, 3.3).

### 3.6 At a wall: PINNED in the recordings, TURNED in the game
MEASURED: a horizontal leg that meets a solid wall ends the drone's travels:
it stays at the wall for the rest of its life (22 / 22), jittering on a
0.355 s cycle -- ~0.15 s pressed, 0.10 s 8 px off the wall, 0.10 s back --
its facing flipping twice a cycle, still firing. A replay of the machine on
the recorded fighter tracks pins as often as the recordings (10 vs 8 of 148;
EGY_DRONE_NOTES.md 12).
USER-STATED (2026-09-28, "drones just continuously bump into the wall"): the
game does not keep that; the leg ends at the wall and a fresh leg starts the
other way (`EgyDrone._turn_at_wall`).

## 4. The FIRE machine (MEASURED, 5352 linked shots)

Starts when the rise ends; fires until the drone dies, wherever the fighter
is, in any flight state.

sdrone:
- the first clip one tick after the rise ends -> first shot **0.16 s** after
  it (q10 0.15, q90 0.18);
- a burst of **5..10 shots (uniform)**; shot to shot **3 ticks (62 %) or 4
  ticks (38 %)**; between bursts **2.24..2.38 s** (q50 2.30) from a burst's
  last shot to the next's first;
- each shot: a 132 ms clip, the sgmbullet created **2 ticks (~0.10 s) into
  it**, flying **30 degrees below the horizontal, AHEAD** (the way it faces,
  3424 / 3562) at 228.9 px/s, from 18.3 px ahead of its feet, 1 px up.

bdrone:
- the first clip one tick after the rise ends -> first bomb **0.87 s** after
  it (0.85..0.90);
- then a bomb every **42 or 43 ticks (2.10 / 2.15 s; q50 2.126)**;
- each: a 1848 ms clip, the dronebomb **~0.82 s into it** (frame 12 + the
  next tick), at rest on its centre line 1.5 px above its feet; it falls at
  656 px/s^2 (cap 312.5) and bursts into napalm after 0.5 s (EgyProjectile's
  DRONEBOMB, as measured).

## 5. Lifecycle (MEASURED; EgyFight)

- An engineer's first drone **q10 0.35 / q50 1.09 / q90 2.17 s** after it
  appears; one at a time; sdrone or bdrone 50 / 50 each time.
- A replacement **4.51..4.87 s** (q50 4.78) after the drone ends.
- The engineer dies: the drone goes on the **same tick (93)** or **0.19..0.34 s
  later (95)**, about half each (and without a drop, 1).

## 6. What `egy_drone.gd` / `egy_fight.gd` got wrong (fixed on this branch)

| # | before | now |
| --- | --- | --- |
| 1 | wakes on a 340 px circle, checked every 0.5 s, live | the 295 x 315 box, 150 ms late, every tick |
| 2 | the rise is 120 px; a ceiling ends it | 1.53 s timed; pressed under a ceiling |
| 3 | climbs only (no dive), with the target within 360 px and < 60 px below, to 165 px above the LIVE target | climb or dive by the 150 px split, within 290 px, to 150 px above the late target at the decision |
| 4 | after a climb, the next leg turns back | the AFTER leg, then LEFT |
| 4b | a wall pinned a drone for good (as recorded) | USER-STATED: it turns round at the wall |
| 5 | its own timers per frame | two EgyFsm machines thinking on 50 ms ticks |
| 6 | sdrone shot 95 ms into the clip; gap 0.15..0.20 s; rest 2.26..2.38 | 2 ticks; 3 or 4 ticks; 2.24..2.38 |
| 7 | bdrone first 0.85, every 2.14, 0.81 into the clip | 0.87; 42 or 43 ticks; ~0.82 |
| 8 | dies on its engineer's tick | same tick or 0.19..0.34 s later |
| 9 | a dying drone rolls a drop | no drop |
| 10 | first drone 0.05..2.3 s flat; replacement 4.55 | the measured quantiles; 4.51..4.87 |
| 11 | (this branch, until the fix) from its second leg on a drone re-decided on EVERY tick, turning round each time -- stuck in place, flipping (USER-REPORTED "drones also just jitter in the air sometimes"): `EgyFsm.goto` into the state it is in keeps its time, and a leg ends in a new leg | every leg and diagonal begins with `EgyFsm.restart`: its own 5.12 s |

## 7. Open (UNRESOLVED)

1. Why the default after a diagonal is LEFT (an implementation quirk of the
   original, most likely: a direction variable the diagonal resets).
2. Whether drones pass through the Dropship's one-way ledges (no case seen
   of one stopping on a ledge; the game lets them fly through).
3. The 3 drones that never launched with the fighter in the box.
4. Which engineer deaths take the drone at once and which 0.2..0.3 s later.
