# Elite Toxic Lab: the 2026-11-21 recordings, the full run finished — 2026-11-21

USER-STATED (2026-11-21, via the coordinator): "Use the data to carefully and
at the best of your ability, finish etl full run"; keep tests light. The user
then added: "the main things that were broken about etl before. The ai was
terrible, and the traps were completely broken."

Data: the friend's Windows recorder sessions
(`builds/map-captures-20261121/Captures/etl_captures/`, 41 sessions, Elite,
gdv 1) plus the older Mac ones (`~/Downloads/SBPE-Mac-Windows-Parity/etl_captures`,
40 sessions). Read-only; analysis scripts lived in the session scratch.

Labels: MEASURED = read off the recordings; FIT = a rule fitted to a few
recorded cases; INFERRED = assumed where the data does not reach.
Units: mp (1 logical px = 512 mp, 1 native px = 256 mp); times in seconds.

## What the new recordings are

- MEASURED: 4 runs recorded from a fresh start (every room entered at room age
  0-0.8 s): zone ids 3237621284 (entry to floor 4), 3556388619, 4160369250 (both
  to floor 8) and 2583311634 (to floor 7). Plus later rejoins (20261116-19*,
  20261118-220744).
- MEASURED: room order of every recorded run: entry (f0), bulkhead room (f1),
  exploration (f2), bulkhead room (f3), exploration (f4), mid (f5), then 2, 3 or
  4 post-mid rooms ending in the boss-gate room, then the boss. Post-mid counts
  over 8 runs: 2 ×3, 3 ×3, 4 ×2: consistent with the route policy's uniform
  {2, 3, 4} (unchanged).
- MEASURED: `20261118-002017` is our own server: the reference boss room
  (game 5168, zone 3452393853, our wall backing `lab.external`/`lab.transition`,
  floor 10 as our route numbers it). Excluded. `20261117-233854` has no
  `capture.sbc.gz` (status and textures only); `20261118-002017`'s gzip is
  damaged.
- MEASURED: retail also sends `lab.zomputerc` (20261116-194309: the boss
  starts as `lab.zomputerc` and changes VID to `lab.zomputer` when it wakes,
  as our port does); the earlier notes' "only ours" (LIVE_PARITY_REPORT.md, the etl-boss-live note) no longer holds.

## Rooms per role

`research/tools/efb_retail/export_etl_floors.py` now reads several capture
folders (sessions in time order) and wrote
`game/data/world/etl_run/retail-floors.json.gz` (585 KB):

| role | reference | recorded before | recorded now |
| --- | --- | --- | --- |
| entry | 1 | 7 | 11 |
| bulkhead_1 / bulkhead_2 | 1 + 1 | 0 | 0 (all 9 recordings are the reference layout) |
| sector_2 | 1 | 1 | 5 |
| sector_3 | 1 | 1 | 5 |
| sector_4 | 1 | 5 | 9 |
| sector_5 | 1 | 4 | 7 |
| final_approach | 1 | 2 | 8 |
| mid / boss | 1 / 1 | — | — (the reference keeps its encounters) |

45 recorded rooms (was 20). The 4 creeping-mold rooms are in now (3 old, 1
fresh: 20261115-143912). Still left out: the thin entry (20261101-153816,
16,120 hostile hp; the reference rule; it is also 0.48 of the median of the 4
fresh entries), the 9 mid recordings (3 fresh) and 9 bulkhead-room recordings
(8 fresh).

Exporter changes: creeping mold and arms kept (with a rejoined room's arm
bases reset to 1 hp and a reaching arm's end put back on its base, the mold
healed to its fresh 10,000); barricade turrets (removetype 0) dropped from
rejoined snapshots (the rooms' own wall turrets are removetype 1, MEASURED);
a room holding our wall backing is refused.

## Fixed: the traps

### Barricades ("traps"; game runs only)

MEASURED (120 barricades in 33 fresh rooms): invisible triggers (no vid,
`trigger` 1) go to 0 as a player enters them, and in that tick the
`lab.bulkgen` / `lab.bulkgenh` beside them build a barricade:

- vertical: `lab.bulkhead` blocks (32768×24576) from the gen's underside down
  to the floor, the last one `lab.bbulkhead` (4-6 blocks); horizontal: a
  facing pair of `lab.bulkgenh` (facing 0 on the left, 180 on the right),
  `lab.bulkheadh` blocks (26624×32768, y = gen y + 5632) across the gap (4).
  Each block is created one step back and slides into place over 80 ms; the
  next follows 0.13-0.22 s later (mean 0.17). A block is laid while the edge it
  shares with the previous one is clear (the last horizontal one overlaps the
  far gen by 6144).
- 0.57-0.75 s after the first block (mean 0.67), a pair of turrets per block,
  0.15-0.22 s apart (mean 0.19), created with hitpoints 1 and removetype 0:
  `lab.turretv` on the left/right faces (facing 180/0, sliding out 8192 over
  500 ms) or `lab.turreth` on top/bottom (facing 270/90; the bottom one
  `lab.turrethceiling`); about half become the pulse variant (`...p`).
- the turrets share one pool: everything is removed in one update once about
  5000 damage has landed on them (client copies at 5000-5876 in all 8
  single-player bulkhead-room recordings; barricades elsewhere 3.3k-6.6k with
  other players' hits uncounted): turrets and blocks HITPOINTS, the first block
  INTERNAL.
- the bulkhead room's switch builds the same barricade on its bulkgen (6
  blocks, its 12-turret table) and the doors open (unchanged).

Ours before: the triggers did nothing; every bulkgen made one bulkhead and
one turret every 10 s near a player (SIM), and the bulkhead room's 1-hp
turrets died one hit each. Now `native/src/fullrun_etl_retail_mechanics.inc`
(Mechanics). INFERRED: which gen of a pair builds (the one nearer the
trigger: 2 of 3 traced pairs), the trigger-to-gen link range (106,496 mp;
measured gaps 0-99k, the far gen of a pair up to 146k), one barricade per gen
per room (no re-arm seen).

### Pressure plates and spike traps

MEASURED (52 presses): a plate moves down 2048 over 100 ms (lab.pplatetrigger),
the spike trap on it fires 0.02-0.08 s later (animation 1/1980 ms), the plate
returns 0.45-0.55 s after the press with the trap's sound. Each plate fires
only its own trap. Ours already does this (0.051 s / 0.576 s): unchanged.

### Bulkhead room order

MEASURED (8 fresh bulkhead rooms, 4 runs): room 2 is always the `lab.display1`
room (`bulkhead_1`), room 4 the `lab.display2` one (`bulkhead_2`). The game's
route dealt them in random order: fixed (`fullrun_etl_gen.cpp` make_plan,
retail_floors only; the post-mid draws keep their stream).

## Fixed: the AI (game runs only; `fullrun_etl_retail_enemies.inc`)

MEASURED over the fresh rooms; the hit points, damage, armour and sizes of 42
of 54 hostile kinds equal the templates (the rest: barricade turrets, the
mold, the risers, the mid's pogo zombies).

| | retail (MEASURED) | ours before |
| --- | --- | --- |
| tumble, charger, shambler, rover base, stone head, swooping mold | all move within 1 s of the room's creation, whatever the players' distance (79 + 60 + 38 + 112 + 4 + 427) | frozen until a player is within 1100-1200 px |
| seeker wake | first moves with the nearest player 220k-300k away (median 262k) | 307k (now 265k) |
| seeker shot cadence | 2.05 s (median of 264 gaps) | 2.355 s |
| shambler swing cadence | 4.45 s (median of 29) | 2.2 s |
| pulse turret cadence | 8.85 s (p10 of 348 gaps; median 14.7 s includes idle) | 6.6 s |
| swooping mold | perches 0.85-1.85 s (median 1.32), swoops ~62k deep (p90 81k), glides at 78,600, climbs at 45° (79k/79k), direction independent of players | patrolled flat at its perch height, dived only at a player below |
| ground speeds | tumble 78.4k, charger 68.6k, shambler 19.1k, rover 39.6k mp/s (medians) | same: unchanged |

Swoop path details from one traced cycle (dive vy 130k, 0.4 s glide) and the
dive-toward-home rule are INFERRED.

Steering, checked and left as ours (MEASURED, every facing change against the
nearest player): tumbles (1,990 turns), shamblers (104) and rover bases (515)
turn independently of the players at constant speed, i.e. they patrol, as ours
do; seekers turn toward players (276 of 293) and fly at 58k mp/s toward one on
their level, as ours (58,009); chargers lean toward players (234 of 378
turns) and hop rarely (31 hops of ~13.4k mp over 60 chargers), not modelled.
Pulse turrets: the shot comes 1.96-2.0 s after the charge animation and the
slide (±32,768 mp over 1,677 ms) 4.53 s after it, as ours; only the cadence
differed.

New species:

- `lab.creepingmold` (MEASURED from 20261115-143912 and 3 older rooms): a
  10,000-hp body (hitbox damage 20) under a ceiling with three arms (base,
  end, 7 lerped segments, contact damage 25). It wakes (pose 4 → 5) when a
  player comes within ~236k (bracket 226k-251k, one fresh wake) and creeps
  1000 mp per tick (20,000 mp/s), y fixed, toward the player nearest by
  |dx|+|dy| judged against its left edge (FIT: 5 of 5 turns). Arms wake one at
  a time 0.42-0.73 s apart (base publishes 5000 hp), each end flies to a
  player at 28.8k-29.6k mp/s (dt = distance / speed), chains reaches, flies
  home when no player is in range and re-attaches (relativeto its base). Arms
  absorb hits (thousands of relayed damage, never destroyed by it). When the
  body dies (HITPOINTS) each arm goes first, end, segments, base, INTERNAL.
  INFERRED: reach range 131k (reached at 123.7k, retracted at 150.7k), reach
  clamp 78k (FIT, 5 reaches; one 102.7k outlier), engage on a hit or a player
  within 37k of the body, 0.5 s between arms, a 0.25 s hold instead of tiny
  reaches.
- `lab.risingzombie` / `lab.bigrisingzombie` from `lab.zombiespawner`
  (MEASURED, 176 in 6 fresh rooms; the reference rooms never showed one): a
  riser every 2.10-2.16 s at a random x on the spawner's top (rise animation
  0/726 ms, big 1/990; `lab.rise` / `lab.brise`), walks at ~29,070 mp/s
  (median) from 0.75 s (big 0.80 s), turning often, death sound and INTERNAL
  removal 5.82-5.90 s after it rose; 400 hp, hitbox damage 25 (big 35); 19 of
  176 big. A 24576-wide spawner keeps one at a time, an 81920-wide one three.
  INFERRED: capacity = width / 24576, activation within 1000 px (first risers
  came 163k-362k from the nearest player, no clean threshold), walking toward
  the nearest player along the spawner. Kills drop with the ETL family's
  pooled chance (not in `SPECIES_CHANCE`).

## Unchanged, checked

- Mid (`fullrun_lab_mid.cpp`): the 3 fresh mid recordings show 8
  `lab.zshield` blocks at 9000 hp / armour 75, destroyed at 15 s gates
  (15.00, 30.01, 45.05 …), the boss turning vulnerable 5 s after the last
  block and roaming; as the port. The order blocks die in is the players'
  choice, not lowest id (not provable from the wire; unchanged).
- Boss: covered by `etl-boss-live.md` (negative running hp, scripted death);
  the zomputerc→zomputer VID switch is in our port.
- Doors and arrivals of the 45 recorded rooms: `efb_retail_floors_verify`.
- Chests: no chest kind appears in any ETL room recording.
- Drops: the 2026-11-09 per-species rates (section 8 of
  FULL_RUN_IMPROVEMENTS_2026-11-09.md); not re-measured.

## Still missing / inferred

- The chargers' lean toward players and their rare hops; the tumbles'
  frequent turns (median 0.5 s apart, not player-driven): not modelled.
- Riser spawner activation and the barricade trigger links are INFERRED (see
  above).
- The mold's turn rule is fitted to 5 turns; the arm reach clamp to 5 reaches.

## Interfaces touched (shared with the TL run)

- `native/src/fullrun_etl_live.cpp`: hooks only — `#include`s of the two new
  `.inc` files inside `Enemies` and `Mechanics`, and calls to
  `retail_add/step/feedback/retire/status` (Enemies),
  `retail_prepare/step/challenge/feedback/status` (Mechanics), plus
  `retail_wake`/`retail_period`/`retail_swoop` at the wake test, the shambler,
  pulse and seeker cadences and the mold family. Every change acts only when
  `host->pack->game` (retail_floors); the worker transcripts are unchanged.
  `Mechanics` gained a `count()`; both statuses list `counts` and, in game
  runs, the new mechanics.
- `native/src/fullrun_etl_gen.cpp`: `BasePack::add_retail_templates` (the
  risers' templates, retail_floors only) and the fixed bulkhead order in
  `make_plan` (retail_floors only).
- `native/src/fullrun_etl_gen.h`: new `etl::with_retail_templates(templates)`
  (a copy with the two risers' Elite templates); `BasePack` uses it, and
  tl_run's pack calls it and writes the normal stats over it (map-tl's request).
- `native/src/fullrun_lab_hard_core.h`, `fullrun_lab_hard.cpp`: map-tl's four
  default-preserving hooks applied verbatim (gas.enabled, special_gas.enabled,
  phases.wall_hold_pauses_phase, the lab.sbullet template's damage); with the
  keys absent the Elite boss is unchanged.
- New: `native/src/fullrun_etl_retail_enemies.inc`,
  `native/src/fullrun_etl_retail_mechanics.inc`,
  `game/tools/etl_retail_mechanics_verify.{gd,tscn}`.

## Checks (Mac template_debug built in this worktree)

| check | result |
| --- | --- |
| `etl_run_game_verify` | 22/22 (final library, with the lab_hard hooks) |
| server boot (eschaton and `--map=etl_run`, 20 s) | 0 SCRIPT ERROR, 0 Parse Error, ready |
| `efb_retail_floors_verify --map=etl_run` | 402/402, 45 rooms stepped 10 s |
| `etl_retail_mechanics_verify` (new) | 15/15: rooms 2/4 bulkhead_1/2 in 20 seeds; a mold wakes, engages, wakes 3 arms, reaches (sparse), dies with its arms; a trigger builds 5 blocks + 10 turrets that hold at 3000 and break at 5500 pooled; risers rise and sink; patrollers move with no player near |
| `full_run_native_verify` | not run: every change is gated off for the worker transcripts |

Library: Mac `template_debug`, sha256 987641ff91d14b08…, built in this worktree
(installed by copy + `mv -f`); the Mac release, Windows and Web libraries in `game/bin` are stale.

## Crash fix (same day, after the merge)

USER-REPORTED (2026-11-21 13:06, relayed): "My game just crashed in etl." The
original Mac client died with SIGSEGV in `WorldObject::animData()` ←
`getBoxes` ← `ForeignObject::addHitboxes` about 9 s into the entry room
(seed 49440252).

Cause: the barricade code played animation 1/462 on every block, including
the bottom `lab.bbulkhead`. MEASURED: retail animates `lab.bulkhead` and
`lab.bulkheadh` with 1/462 (504 times) but never `lab.bbulkhead` (0 in all
recordings); its sprite has no such animation, so the client's animation
lookup returned null. Every other animation, pose and facing value the new
code sends was checked against what retail sends for that kind (all match).

Fix: `fullrun_etl_retail_mechanics.inc` skips the animation for
`lab.bbulkhead`. tl_run shares the code and the fix.

Real-client check (prepared test app, isolated data, no other StarBreak
running): `/map etl_run@room_02_fixed_pattern`, walk to the switch, press it.
Before the fix the client crashed with the same stack right after the press;
after it the column built (6 blocks, turrets firing) and the client ran on
into the entry room. Main checkout after the fix: `etl_run_game_verify`
22/22, `etl_retail_mechanics_verify` 15/15, `tl_run_game_verify` 53/53,
server boot eschaton / etl_run / tl_run 0 errors.

## User-reported fixes (same evening)

All in `fullrun_etl_retail_enemies.inc` / `fullrun_etl_retail_mechanics.inc`
(hooks in `fullrun_etl_live.cpp`), game runs only; tl_run shares them. The
measurements and labels are in the code comments; in short:

| report (USER-REPORTED, relayed) | species | cause | fix (MEASURED unless noted) |
| --- | --- | --- | --- |
| falling block "drops only part of the block" | lab.bouldergen | one third-width lab.boulders, flown down by the server | one lab.boulder (whole width, 10/29 gens) or two of three lab.boulders (19/29); the server never moves them (the client sinks them); removed at 12.7 s, again ~5.5 s later |
| wall traps "cannot be killed", "3000 or 5000 health" (USER-STATED) | barricade turrets | created at 1 hp: our server stops crediting hits on an object at 0 | the barricade dies at 5000 pooled turret damage (5000-5876; blocks take none); each turret now carries the remaining pool, republished per hit (INFERRED: retail never publishes it) |
| yellow-bullet turrets move erratically; no spray | lab.rovingturretbase + lab.rovingturret | base walked and turned through the burst; every bullet re-aimed, no spread, 78k | base walks toward the player (58/85) and stands from lock-on (67k-132k) to the end of the burst; 20 bullets 0.1 s apart at 63,450 within +-5.6 deg (FIT) of the locked aim |
| four-legged runners not animated | lab.charger | ran flat showing pose 5 (its hop frame) | pose 3 running, 5 at each hop's start (~0.065 s), 4 standing; a ~13.4k hop every ~0.6 s (FIT v0 95,500) |
| green large lasers don't fire properly | lab.epturret / up / down | one static lab.electricity at the turret, aimed at the player's side | a beam along the turret's facing: one lab.electricity per 0.118 s, 8192 further, at 4096-12288 across, until a wall (median 30, max 63) |
| flyers that follow can't change orientation | lab.seeker | the server never sent a seeker's facing | FACING 0/180 toward the nearest player (276/293), 4096 dead band (INFERRED) |

Checks (main checkout, Mac debug library 7cd93d82…): a wire test through the
real server with a fighting native-protocol client (barricade of 10 blocks +
20 turrets at 5000 removed by fighting; a bouldergen's pair never moved by the
server), `etl_retail_mechanics_verify` 15/15, `etl_run_game_verify` 22/22,
`tl_run_game_verify` 53/53, boot eschaton / etl_run / tl_run 0 errors. Not yet
walked in the real client (the user's StarBreak was open).

## Barricades over long drops; none horizontal in normal TL (later)

USER-REPORTED (tl_run, with a screenshot of a ~13-block column down a shaft
and horizontal barricades): "the extending traps like that above very long
drops just never activate. Also the horizontal traps like that don't exist in
regular tl. check against the data."

- MEASURED (ETL 32 and normal TL 12 fresh rooms): a vertical barricade is
  built exactly to the solid floor below its column (4, 5 or 6 blocks: 50 of
  50 columns; it passes through `lab.ledge` platforms); no bulkgen whose drop
  holds 7 or more blocks (17 gens) or 3 or fewer (22) ever fired, although a
  trigger beside 13 of them did. USER-STATED agrees. Ours built any length up
  to 12. Now such gens stay idle (`retail_prepare`).
- MEASURED: normal TL's rooms hold 62 `lab.bulkgenh` but never built a
  `lab.bulkheadh`; ETL's built 240. Horizontal barricades now build only when
  `Pack::elite` (set by ETL's pack in `fullrun_etl_gen.cpp`; tl_run's is not;
  the only other reader is the Star Cathedral's code).
- Check: walking every trigger of 12 tl_run and 35 etl_run rooms — tl_run 62
  vertical (at most 6 blocks), 0 horizontal; etl_run 144 vertical (at most 6),
  202 horizontal. Game verifies ETL 22/22, mechanics 15/15, TL 53/53; boot 0
  errors. Library dcceed9e….

## Falling-block art (later)

USER-REPORTED: "the art for the dropping blocks is wrong. It looks like it is
cut off on the left side of the block". MEASURED (89 of 89 two-piece drops):
the left `lab.boulders` piece is created with facing 180 (mirrored), the right
one without, so the two halves form one block; ours sent both unmirrored.
Fixed in `retail_bouldergen`. Position, width, slots and the single
`lab.boulder` already matched retail. Wire check (real server, synthetic
client): drops arrive as {left facing 180, right 0}. Library b1d7a532….

## Barricade health hidden (blue)

USER-REPORTED: "ETL and TL barricades shouldn't show their actual health,
should just be blue". MEASURED: retail creates the barricade turrets at 1 hp,
removetype 0, with no MAXHITPOINTS, and never sends them another hit-point
value; the client's own number runs below 0 (drawn blue, no health). The
kernel now creates them that way and keeps the 5000 pool to itself
(`fullrun_etl_retail_mechanics.inc`). The hits still reach the pool through
the hidden-HP path: `retail_game.gd` `BARRICADE_TURRET_VIDS` (the six turret
vids, only with removetype 0) joins the hidden-HP condition, and its native
mirror `server_glue_rows.cpp` (`ServerGlue.object_rows`, option
`hidden_counter_vids`) does the same. Hidden mode needs every player's module
to report `negative-rows=1`; an older module falls back to the gate display.
Wire check (real server, synthetic negative-rows client): turrets arrive 1 hp
with no max, no hit points are ever sent for them, fighting removes the whole
barricade; ordinary wall turrets (removetype 1) unchanged. Library 656fc1a6….

## Armor (both runs)

USER-REPORTED: "wall traps and horizontal should have armor". MEASURED (every
create and snapshot, both capture sets):

| kind | Elite (ETL) | normal (TL) |
|---|---|---|
| lab.turretv / turreth (wall and barricade), turretvp/hp, ceiling | 50 | none |
| lab.epturret (+up/down) | 50 | none |
| lab.charger | 50 | 50 |
| lab.rovingturretbase | 75 | 50 |
| lab.zshield (mid) | 75 | 50 |
| lab.pogozombie (mid) | 50 | 25 |
| lab.stonenose | 90 | — |
| lab.zomputerc (boss) | 50 | none |
| everything else (seekers, molds, tumbles, shields, vines, eater, …) | none | none |

ETL's templates and recorded rows already carry exactly these; tl_run's come
through `normal-stats.json.gz` (map-tl) and match too (armor 0 = none). Armor
is a client-side stat in this protocol: the client reduces its own reported
damage, so the props on the wire are the whole rule. One more retail detail,
not modelled: in one Elite session the vine boss's crit spot
(`lab.vcritspot`) got ARMOR 90 / 25 / 90 / 90 modifies at 2.5-27 s; the other
five fights sent none (INFERRED: a player effect, not the species' rule).
Exporter fix: 49 mold arm segments in the recorded rooms carried retail's
negative hidden-damage counter as hit points; they now start at 1 like a fresh
create (`export_etl_floors.py`).

## Roving turret heads

USER-REPORTED: "the heads of the turret enemies seem to be stuck". MEASURED
(fresh Elite rooms, 541 idle FACING updates on `lab.rovingturret`): outside
its lock / fire / unlock the gun faces as its base does (527 of 541: 0 or
180), turning whenever the base turns; it aims at the player only from
lock-on to the end of its unlock animation. Ours set the gun's facing at
lock-on only, so it kept its last aim while the base walked the other way.
Now `retail_rover_heads` (game runs) sends the base's facing to each idle gun
whenever it differs. Applies to tl_run too (normal TL has roving turrets).

## Acid before a trap opens (no change)

USER-REPORTED: "U can also see the lava in the traps here before they are
activated" (screenshot: a dark chamber with acid at its bottom). MEASURED: the
pit is `lab.tdoor` (solid, z 30) over `lab.scover` (98,304 square, z -1) with
`lab.acid` (no z) at the bottom; retail sends exactly these props and never
touches any of the three (17 ETL and 2 TL rooms). Our kernel and wire send the
same (wire check, seed 9 entry room). The dark chamber in the screenshot is
`lab.scover`'s own art (state 0; its state 1 is a 2 s crumble the server
never asks for). With identical props the client draws the same thing as on
retail, so nothing server-side differs; left for the user to compare with a
retail memory.

## Normal TL barricades: orange only

USER-REPORTED: normal TL's extending traps "should only have the orange trap
type not the green ones in regular tl". MEASURED: normal TL's barricades
created 112 `lab.turretv` on 46 `lab.bulkhead` + 12 `lab.bbulkhead` and never
turned one into a pulse variant (0 VID changes; Elite 83 to `lab.turret*p`).
Now the pulse variants are Elite-only (`Pack::elite`): tl_run's generated
barricades stay plain, and a bulkhead-room table's `...p` becomes its plain
kind. Normal TL has no horizontal barricades already (above).

## Tumble trains ("snails")

USER-REPORTED: "the snail enemies only come one at a time when they shold be
in large clusters" (`lab.tumble` with its `lab.brambleshield`). MEASURED (every
tumble create in both capture sets): a room's tumbles are made at spawn
points, 8 per point in Elite (50 of 67 points; the others were recorded
part-way) and 6 in normal TL (26 of 26), one every 0.25 s (median; p10/p90
0.20/0.30) from room age ~0.1 s, each rolling off ~0.06 s after it appears,
so they leave as a train. The recorded rooms hold them as replayed creates
stacked on the point (Elite 41 stacks of 8, TL 26 of 6), and ours rolled the
whole stack off together, so a cluster moved as one tumble. Now
(`retail_train`, game runs) the n-th tumble on a shared exact point holds
until n x 0.25 s. INFERRED: held on the point rather than created late. Probe
(kernel, one Elite room): a stack of 8 left at 0, 0.20, 0.50, 0.70, 0.95,
1.20, 1.45, 1.70 s. Applies to tl_run too.

Checks for the five sections above (library 9f5f5067…, ETL floors re-exported
with the arm fix: the two mold rooms' variant ids changed, nothing else):
boot eschaton / etl_run / tl_run 0 SCRIPT ERROR / Parse Error, READY;
etl_retail_mechanics_verify 15/15, etl_run_game_verify 22/22,
tl_run_game_verify 53/53. Kernel probe: idle guns took their base's facing in
the same tick at both base turns (6 of 6).

## Swooping molds stuck (the "flying ball")

USER-REPORTED: "the flying ball enemies are behaving strangely. This one was
stuck. They are pretty simple, and mostly just follow the player"
(`lab.swoopingmold`, 120 hp in Elite). MEASURED (92,327 positions of every
retail mold, 2 s windows): its moves go toward or away from the nearest
player about equally at every range (near 256/222, mid 776/730, far
493/484; distance change median 0), so it does not chase; it keeps moving
with no player near (1,064 of 1,116 windows); it is inside terrain 0.1% of
the time. So the swoop cycle above stays; what was wrong is sticking.
Causes found (kernel probe, 141 molds in 6 Elite rooms, 40 s, before: 140
sat still through at least one 3-s window, 46 never moved at all):
- a perched mold touches its ceiling, and a move that starts in contact was
  blocked at once even when leaving it or sliding along it, so most molds
  could never drop or glide;
- recorded molds hang inside a `lab.bouldergen`'s solid box (3 of 141);
- a leg blocked from the side ended in a perch wherever it was.
Now (`retail_swoop`): moves away from or along a touching wall are free, a
solid it already overlaps does not hold it, each axis is resolved alone (a
wall turns it around, a floor ends a dive, a ceiling ends a climb and
becomes its perch), and INFERRED: under 2048 mp of progress in 1 s of moving
re-perches it where it is, and it next leaves the other way. After: 141 of
141 move, none still for 2.5 s at any point. Applies to tl_run too.

## Trap triggers clear on entry

USER-REPORTED: "When they walk over a trap trigger (which they can see with
sbpe) in the real game, the trap trigger and the purple box which identify
it dissapear, but in barsteak this does not happen." MEASURED (every
invisible trigger, both capture sets): none is ever removed or otherwise
updated; a walked-into one goes TRIGGER 1 -> 0 (Elite 117, TL 26), a door's
own 1 -> 255 (Elite 29, TL 12). Ours cleared only the barricades' triggers
(and before the trap-triggers session's `fullrun_wire.cpp` fix, property 27,
TRIGGER never reached the client at all). Now every non-door invisible
trigger in a game room goes to 0 when a player first overlaps it
(`fullrun_etl_retail_mechanics.inc`; status `trap_triggers`). The doors'
triggers are left to the door code.

Checks for the two sections above (library 3bf03847…): boot etl_run / tl_run
0 SCRIPT ERROR / Parse Error, READY; etl_retail_mechanics_verify 15/15,
etl_run_game_verify 22/22, tl_run_game_verify 53/53.

## Trap acid behind its cover

USER-REPORTED: the acid in a trap pit is visible before the trap fires; in the
real game "it was just solid floor. walking on the false floor sets the trap
off", and "why not just render the lava below the false wall?". The pit is
`lab.tdoor` (the false floor, solid, z 30) over `lab.scover` (z -1, the dark
cover whose second state is a 2 s crumble) with `lab.acid` (no z) at the
bottom; retail sends nothing for any of the three (above). Lower z draws in
front (the cover hides the side walls behind it), and the acid drew in
front of the cover. The ETL exporter now gives a `lab.acid` without z the z
1, behind its cover (INFERRED; retail sends none). Re-exported: the 8 acid
rooms changed variant ids, nothing else. Wire check (seed 9 entry room):
the acid arrives with z 1. tl_run's floors are map-tl's exporter (told).
Checks: boot etl_run 0 errors; mechanics 15/15, ETL 22/22. Library unchanged
(3bf03847…). Not yet seen in the real client.

Tumble spacing re-check (map-tl's method: first server move per rank vs rank
0): Elite 0.21/0.52/0.75/0.98/1.25/1.55/1.80 s, TL 0.21/0.43/0.66/0.95/1.22 s,
both within ~5% of the 0.25 s used.

## Tumble trains made late (replaces the hold)

USER-REPORTED after the hold went live: "the snail guys have come out quite
strangely" (a clump of ~8 overlapping tumbles with their shields on one
ledge). The hold above created the whole stack at room start and only moved
its members late, so the client drew them stacked. MEASURED: retail creates
each tumble 0.25 s after the one before, its `lab.brambleshield` in the same
update, tied to its front (MOVE relativeto, (16384, 0) facing right,
(-8192, 0) facing left), and it rolls ~0.06 s later; on every turn the shield
is re-tied to the new front and gets FACING 0 / 180 (about 3,000 each way).
Now the exporter keeps each stack's first tumble and moves the rest with
their shields to `metadata.retail_trains` (`after_s` = rank x 0.25; Elite
floors: 477 members in 24 rooms), and the kernel (`retail_trains`) creates
each at that room time with its shield tied on; the shield's FACING follows
its tumble's (`follow_components`, game runs). Kernel probe: one tumble and
shield at room creation, then one more pair every 0.25 s. tl_run needs
map-tl's re-export with this exporter (told). Checks: boot etl_run / tl_run
0 errors; mechanics 15/15, ETL 22/22. Library f9e48769….

## Warping through a trap trigger fires it

USER-REPORTED (relayed by trap-triggers): "It seems as though warping through
traps doesn't activate them, as it should." Our test looked only at where the
player's box is each step, so a warp or blink jumped over the box. Now
`retail_step` uses the shared `fullrun::PlayerSweep`
(`fullrun_trap_triggers.h`, the trap-triggers session's): a box fires if the
player's box overlaps it or its straight path since the last step crossed it
(jumps over 600 px are treated as teleports). Probe: a 266 px jump across an
ETL entry trigger fires it (TRIGGER 0 sent). Checks: boot etl_run / tl_run 0
errors; mechanics 15/15, ETL 22/22. Library 00faa7eb….

## Falling blocks fall (correction)

USER-REPORTED after the 23:05 UTC deploy: "in etl, the traps that drop heavy
blocks that slowly fall do not work". What failed: ours created the blocks
and never moved them, on the wrong reading (in "Falling-block art" and the
mechanics notes above) that the client sinks them itself; they hung in the
generator. MEASURED (194 retail drops, every update): the server moves them.
Each holds 5.42 s (p10 5.38, p90 5.45), then falls in per-tick MOVE steps
(~340,000 mp/s^2), lands on the platform below (POSE 4), bounces (POSE 3;
about 0.6 of the impact speed, capped by a ceiling), and drops through it
(POSE 1 and a MOVE 256 mp lower) 1.0 s after first touching it (p10/p90
0.97/1.03; 3 landings in 1157 of 1323 platform stops), falling to the next,
until it is removed at ~12.7 s (up to 25 platforms). No long `to` law is
involved, so the summon-marker client-law rule does not apply. Create props
already matched retail (damage 30, armorpierce 100, terraintype 1, z 59).
Now `retail_bouldergen` / `step_boulder` do the same (INFERRED: restitution
0.6, a bounce under 30,000 mp/s rests until the second is up). Kernel probe:
hold 5.45 s, landings 5.80 / 6.25 / 6.50, through at 6.85, next platform
7.30. Wire check (real server, synthetic client, seed 2 entry room): 105
MOVE steps from 5.45 s and the POSE 4 / 3 / 1 sequence. Real client not run
(the user's StarBreak was open). Boot etl_run / tl_run 0 errors; mechanics
15/15. Library a7b7d384…. Applies to tl_run too.
