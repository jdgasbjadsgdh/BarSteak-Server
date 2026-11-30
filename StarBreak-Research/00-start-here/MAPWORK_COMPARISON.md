# Friend's map work vs ours (EUB, EFF, EFC, normal FB)

Written 2026-11-11. The friend's scripts were read, never run. Nothing is
committed or deployed.

## Ported (2026-11-11)

USER-STATED (via the main session): "Right, bring in what u think is good
from their maps." Only what live recordings back was ported, into our C++
kernel and data. Every change is behind `retail_floors`, so the worker
transcripts replay unchanged.

| What | From | Evidence | Where |
| --- | --- | --- | --- |
| **EUB wave popup.** One world title at (50, 20) counting 7 → 1, then "Wave N of 3". Before this, the C++ wave chamber dropped `DumbWave`'s titles and players saw no countdown at all. | live recordings (theirs was wrong too) | 7 live visits; timings below | `fullrun_eub_gen.cpp` `live_wave_rules`, `fullrun_eub_live.cpp` (titles to `worldtitle_`), `fullrun_dumb.cpp` (`wave_title`) |
| **EUB exact wave rosters.** Each wave spawns exactly `dumb_normal_wave`'s `species_counts`: 19/24/32, with erocketeer/elight. The countdown is 7 s and the first flash comes 0.1 s after the title. | their eubr_run idea; our own `dumb_normal_wave` data | live species mix (196 spawns); live title → first teleport effect 0.08–0.15 s (8 waves) | the same; erocketeer/elight use the rocketeer/light spawn regions where they have none of their own |
| **5 more EUB rooms.** `sector_1` +2, `sector_5` +1, `approach` +2 (30 → 35 retail rooms). | their recorded rooms | walls cell-exact (one of theirs is identical to one of ours); hostile hp inside our recorded ranges | `game/data/world/eub_run/mapwork-floors.json.gz`, written by `research/tools/mapwork/export_eub_mapwork.py` through our own `export_eub_floors.convert`; loaded beside `retail-floors.json.gz` |

Left out, and why:
- **Their EUB `pattern_b`.** It is the Betty mid arena recorded after it
  was cleared (wall IoU 1.000 with r4's mid, both exits open, no hostile),
  not a fixed-pattern room. Their own `eubr_run` uses it as one.
- **Their `pattern_b_v2`**: a duplicate of our retail laser_8 room.
- **Their `sector_c_v2`**: a third `dumb.nextDoor` in mid-room plus the same
  exit twice, which looks like two visits mixed together. Unverified.
- **EFF recorded rooms as whole rooms**: superseded by the parts library
  below (USER-CHOSEN "Parts library"). The material caveat that follows
  still applies to the parts taken from the friend's rooms. Their recorder keeps cell-exact solid
  terrain but not what each piece is. Their builder makes every solid piece
  `forest.ground` or `forest.sslopeg`. Live ordinary floors (our 6 runs)
  are 2,352 `forest.underground`, 1,677 `forest.ground`, 524 `sslopeg`,
  388 `sslopeu`, 37 `slope` and 153 brier pieces (`brier128`/`brierv128`/
  `brierd128`, which damage players), plus `vgate288` switch gates. In the
  rock-ascent variant that matches ours, all 12 live brier cells sit inside
  their plain solid. Importing these rooms would turn hazards into safe
  ground and give every floor the wrong textures; their rock spawners are
  also guessed from rock sightings. To use these layouts, they need
  CreateWorld-level recordings (our capture format). Ask the friend for
  their raw logs, or record EFF with a CreateWorld recorder.
- **effp generator, dead-space fill, tower-shell lob, 11-room EUB route,
  12 s two-title popup**: contradicted by live data (sections below).
- **EFC**: nothing better than ours.
- **Normal FB**: owned by fullrun-content (`fb_run`); findings sent there.

Checks: see "Verification (ports)" at the end.

## EUB procedural rooms (2026-11-12)

USER-STATED (via the main session): "make sure eub is also procedurally
generated, this is the most important part eub is very varied".

### What live varies (MEASURED, `research/tools/eub_gen/`)

- **Rooms never repeat.** 32 first visits of exploration, entrance and
  approach floors in the user's 68 sessions: 32 distinct layouts. Widths
  (floor 9) 158–452 cells, heights 54–170
  (`measure_variety.py`).
- **Rooms are built from chambers.** Every recorded room (our 30 retail
  rows, the friend's 5, the reference rooms) is a set of closed, walled
  chambers joined by telepad pairs (`chambers.py`): 2–8 chambers a room.
  Every switch and the doors it opens sit inside one chamber (374 of 374).
  Of 184 chambers, 84 have a wall layout seen exactly in another room
  (14 recurring layouts), and 10 of those 14 appear on more than one floor.
  So live draws chambers from a pool shared across floors and joins them
  with telepads.
- **What live repeats, kept fixed:** the wave chamber (15 visits) and the
  Betty mid (12 visits) are cell-identical to the reference arenas every
  time (wall IoU 1.000), and the laser rooms are fixed patterns. The boss
  is fixed too.

### What the game does now

In the game only (`retail_floors`, unless a run asks for `recorded_floors`
as EFB does), every entrance, exploration (sector_1/3/5/7) and approach
floor is built anew for each run from recorded chambers
(`native/src/fullrun_eub_procgen.{h,cpp}`; reference
`research/tools/eub_gen/procgen.py`, the same algorithm with the same
draws):

1. `export_chambers.py` splits the 33 recorded rooms whose chamber graph runs
   from the way in to the way out through every chamber into 149 chambers.
   It keeps each chamber's CreateWorld objects exactly: materials, decoration,
   doors, switches and their recorded door moves, telepads, lasers,
   spawners, turrets and enemies. A wall shared by two chambers is cut along
   cell lines, each side keeping its 2 cells. The result is
   `game/data/world/eub_run/chambers.json.gz` (120 KB).
2. Per room it draws a template (a recorded room of that floor: which
   chamber holds the way in and the way out, and which chamber's pad leads
   to which), weighted by how many chamber combinations it allows. Each
   template chamber is replaced by a recorded chamber with the same ports:
   way in, way out, middle or dead end, and the number of pads toward its
   parent and children. Candidates are the floor's own chambers, plus other
   floors' chambers whose enemies are all species recorded on this floor.
3. The hostile total aims at a recorded room of the floor (within 20%),
   always inside the floor's recorded range, and no species may exceed its
   recorded most. Up to 200 draws are tried; failing that, the template's
   own recorded chambers are used (never needed in 229 test rooms).
4. Chambers are packed apart (4 cells), ids are renumbered, and switches,
   doors, spawner ranges and entry supports are remapped and shifted.
   Telepads are rewired along the template's tree, both ways, plus each
   chamber's own pairs. The way in links to the floor before and the way
   out to the floor after; arrivals come from the chambers' recorded doors.

### How it was checked

- **Rules, calibrated on the recordings.** `checks.py`:
  - the client's interior flood from the spawn and every `isinternal`
    object stays inside the walls (`enclosure.py`, the rule
    `world_tiles.gd` uses);
  - all four shells reach the way out from the way in. This uses the EFF
    movement model (`reach.py`); touching a pad's box carries the body to
    its partner, and a door stays a wall until its switch is reached. It is
    iterated to a fixpoint.
  
  All 33 recorded rooms pass both checks unchanged.
- **Python reference**: 120 rooms (20 seeds × 6 floors) enclosed, 120/120
  reachable by all four shells, hostiles in range, links right, all distinct.
- **Native = reference**: `game/tools/eub_procgen_verify.tscn -- --seeds=40
  --dump=DIR` dumps every built room of 40 game runs (229 rooms);
  `research/tools/eub_gen/check_dump.py DIR` rebuilds each in Python. All
  229 have identical objects, telepad pairs, switches and chamber picks. All
  229 are enclosed, reachable by all four shells, and have hostiles in the
  recorded range.
- **In the kernel** (`eub_procgen_verify`):
  - the fixed rooms stay recorded;
  - every link door, pad and switch target is an object;
  - every teleport lands on an object;
  - the same seed builds the same rooms;
  - the worker transcripts' run and `recorded_floors` never build rooms;
  - sample rooms run ten seconds;
  - switches move their doors to the shifted proof points in the proof's
    time.
- **In the game** (`eub_telepad_verify`): the player stands on pads in
  built rooms and presses interact, and must arrive on the partner pad
  (three pairs a room, the rewired ones first).
- **Seen**: schematic renders (`render.py`) of generated beside recorded
  rooms, and the game's own renderer (`game/tools/eub_room_shot.tscn`, a
  windowed run) on seed 3's entrance and two exploration rooms, beside the
  run's recorded laser room. The look is the same: closed chambers, wall
  and transition tiles, exterior fill between chambers, no sky, pads and
  enemies in place.

Existing checks whose rule changed: `eub_retail_doors_verify` and
`eub_mapwork_verify` (part 1) now ask for `recorded_floors`, because the
game's own run no longer draws those rooms as recorded.
`eub_telepad_verify` now requires a built room with telepads, instead of a
retail one. `eub_ai_verify` compared the game with the reference on "the same
room", which held only because entrances were `seed % n` in both. It now
picks a room that both build identically (game side with
`recorded_floors`); the enemy gates are the same code in built rooms.

Limits:
- Chambers are packed apart, so the map overlay shows them in rows rather
  than live's interlocked layouts; play goes through the telepads either
  way.
- The entrance has the smallest pool (3 recorded rooms), so one entrance
  repeated in 40 runs.
- More recorded EUB visits add chambers with no code change: re-run
  `export_chambers.py`.

## EUB telepads placed as live does (2026-11-12)

USER-REPORTED (via the main session), after procedural EUB went live: "the
places that the teleporters need to be logical. Sometimes they send u to
random places. Compare to the data".

MEASURED (`research/tools/eub_gen/measure_pads.py`, the 33 recorded rooms):
- Ids were never the problem. A pad's trigger is always the object before
  it (400/400). Every live pair is two-way (464/464), and every recorded
  pad graph is a tree from the way in. Dead ends hang off it with back-links
  only to where they came from.
- **Live pads are short hops through a wall.** A pad's partner is a median 15
  cells away (88% within 32, longest 61). The next chamber sits beside the
  pad that leads into it.
- A chamber has at most one pad toward the way out. 14 of 149 chambers also
  have pads into dead-end branches.

What our first version did wrong:
- It packed chambers in rows in tree order. Partner pads were a median 63
  cells apart (90% within 203, longest 481): you stepped on a pad and came
  out somewhere across the map.
- 20 of 472 out pads (4%) took another part than in their recording. A
  chamber's dead-end pad became its way on, or the reverse, because pads
  were matched in id order.

The fix (`procgen.py` `layout`, `fullrun_eub_procgen.cpp` step 2;
`export_chambers.py` now writes each chamber's interior and wall cells and
its recorded pad-to-pad offsets, schema `eub-chambers-v2`):
- The first chamber is placed as recorded.
- Each next chamber, in tree order, is placed with its in pad where live put
  the partner of the pad that leads in. Failing that: where live put this
  chamber's in pad relative to the pad that led into it, then the same two
  mirrored left-right, then the nearest free place within 48 cells.
- A chamber's interior may not overlap another chamber's interior or walls.
  Walls may share cells, as live's do.
- Out pads and template children are ordered forward-first, so a chamber's
  pad toward the way out always takes the way-on link.
- In 240 rooms: 86% of chambers sit exactly at a live offset, the rest in
  the nearest free spot, and none needed a fallback beyond that.

Before → after (240 rooms, 40 seeds × 6 floors; live from the recordings):

| Measure | Live | Before | After |
| --- | --- | --- | --- |
| Pad-to-partner between chambers, median (cells) | 15 | 63 | 16 |
| … 90% within | 34 | 203 | 39 (native: 39) |
| … longest | 61 | 481 | 78 (native, 229 rooms: 61) |
| Out pads playing their recorded part | — | 452/472 | 945/945 (native: 887/887) |
| Forward pads behind a switch | 52% | 45% | 46% |

The rest still holds on the new layout:
- The native rooms equal the Python reference (229/229 over 40 runs).
- All are enclosed, reachable by all four shells, and have hostiles in range.
- `eub_procgen_verify` passes 3297/3297.
- `check_dump.py` now also fails a run if any hop exceeds 96 cells, if the
  median hop exceeds 24, or if an out pad changes its part.

Renders (schematic, pad links dotted), recorded beside before and after, are
in the notes folder `eub-telepads/`.

## EUB teleports: pads keep their live behaviour (2026-11-12)

USER (via the main session): "Let me just say that eub is good now. However
in the real game there are some misleading teleporters on purpose, try to
notice this. So no, they dont always lead in the direction they seem to. The
problem before was the way in which teleporters would teleport u to random
places. It's always in the same way in the real game". Of a chamber with
three stacked pads: "the top teleporter here teleported me to the bottom
teleporter of the 3 in the middle. in the real game it would also go to the
bottom."

So the 16:45 UTC placement stays as it is. The direction rules below
("teleports that make sense") were built but **not adopted**. The one rule
added: a pad that live always uses the same way keeps that behaviour.

MEASURED (`research/tools/eub_gen/measure_consistency.py`): chambers are
grouped by wall layout (14 recurring layouts, 84 chambers), and pads are
named by their place in the chamber. For each pad, across every recorded
appearance:

| Behaviour | Live: consistent / varies | Ours before (installed v2) | Ours now |
| --- | --- | --- | --- |
| pad kind (in-chamber partner / other chamber / none) | 9 / 8 | same as live where live is consistent | same |
| hop (cells to its partner) | 5 / 10 | differed for all 5 | same for all |
| target layout and landing spot | 1 / 14 | differed | same |
| arrival pad (which pad you land on) | 3 / 6 | same as live, 3/3 | same, 3/3 |

Live mostly varies. The same closet layout leads to many different
chambers, and a recurring chamber is entered by different pads in
different rooms. That variety is kept.

What live never varies is a handful of pads:
- the closet before the way out (`3a12e8f83ff3`, 9 appearances): its
  arrival pad's partner is always straight 11 cells up;
- `c09ba4ebca54`: also straight 11 up;
- the approach's boss closet (`12a7dbbf7541`, 5): 8 cells left;
- `9bfe75371ed9` (2): always hops (16, −14) to layout `357cfcb2d644`,
  landing on its pad at (14, 6).

16 catalogue chambers carry one of these pads. In the installed build, only
24 of 107 links involving them made the live hop (22%). For example, the
pre-exit closet was entered sideways.

The fix:
- `export_chambers.settled_pads` writes each such pad's fixed hop (and
  target) into the catalogue (schema `eub-chambers-v3`).
- `procgen.layout` / `fullrun_eub_procgen.cpp` give such a link exactly
  that hop and target. A draw that can't is redrawn.
- Everything else is the 16:45 placement unchanged: 387 of 600 test rooms
  are byte-identical to it, and the other 213 involve those pads.
- Now 71/71 (Python) and 70/70 (native, 229 rooms) such links make the live
  hop.

The arrival pad is never re-picked: a chamber is always entered by its
recorded arrival pad (863/863), whatever is nearer. The three-stack case
lands on the bottom pad because that is the pad its recording lands on.

Checks: native equals the reference on 229/229 rooms; all are enclosed,
reachable by all four shells, and in hostile range; eub_procgen 3297/3297;
distinct rooms per floor in 40 runs 36–40; `check_dump.py` now fails if a
settled pad misses its live hop or target.

### EUB teleports that make sense (built, NOT adopted)

USER (via the main session), after the placement fix above went live:
"well in eub, teleporters can teleport u far away. But it has to make sense,
try to understand by looking at the data". So distance is not the rule.

MEASURED on the 33 recorded rooms (`research/tools/eub_gen/measure_flow.py`;
116 links between chambers):
- **Flow.** 27 of 33 rooms run left to right, 3 right to left, 3 vertically.
  83% of forward links lead to a chamber further along the flow. Where you
  land, the way on lies ahead along the flow 81% of the time.
- **Ends.** You arrive at one end of a chamber and leave from the other.
  Horizontal hops land you at the near end of the next chamber 92% of the
  time. In-pad and forward-pad positions sit at the chambers' ends (relative
  x ≈ 0.0–0.1 and 0.9–1.0).
- **Long hops are real.** 12% of live hops are over 32 cells, up to 61:
  a corridor end to a closet ahead (46 cells up-right), a straight drop
  (50 down), a side branch out of a long room (60). They follow the same
  direction as everything else, not a different rule.
- **Pairing by height** (same third: 33%) and **pad edge** (57%) are weak in
  live, so they are not rules.
- **Gating.** 52% of forward pads sit behind a switch door. That is part of
  each chamber and is kept by construction.
- **What every live link has, by definition:** the hop is the one this pad
  made in its own room, and it is the one by which the next chamber was
  entered. Their directions agree.

Our rooms were scored on the same terms (240 rooms, 40 seeds × 6 floors).
Before this change, after the first placement fix:
- 71.6% of hops were the pad's own live hop;
- 83.4% were a hop live used for that pad or that arrival;
- **only 51.5% went the way both the pad and the arrival went in live**.

The rest came from fallbacks: the arrival's offset, mirrored offsets, or
the nearest free spot. A pad that dropped you straight down in live would
send you sideways, and a closet chain could double back.

The rule now (`procgen.py` `place`/`in_place`, `fullrun_eub_procgen.cpp`
step 1):
- Chambers are chosen and placed together, in tree order.
- Each candidate (from the shuffled catalogue for that slot) may only be put
  where a hop live used sends you: the parent pad's own recorded hop, else
  the hop by which that chamber was entered in its own recording.
- That only counts when those two recorded hops go the same way on both
  axes.
- If no candidate fits without its interior overlapping another chamber,
  the room is redrawn. No mirrored offsets, no searched spots, no distance
  limit.

| Measure | Live | Before | After |
| --- | --- | --- | --- |
| hop is one live used (this pad's, or into this arrival) | 100% | 83.4% | **100%** |
| hop goes the way both this pad and this arrival went in live | 100% | 51.5% | **100%** |
| hop is this pad's own live hop | 100% | 71.6% | 81.8% |
| hop length median / 90% within / longest (cells), native 229 rooms | 15 / 34 / 61 | 16 / 39 / 61 | 15 / 34 / 61 |
| hops over 32 cells | 12% | 15% | 16% |
| distinct rooms per floor in 40 runs (Python) | — | 38–40 | 37–40 |

Variety: requiring the pad's own hop alone dropped the entrance to 74
distinct in 100 draws. Allowing the arrival's hop as well, with the
direction rule, brings it back to 86 (sector_3 93, the others 88–100).

`check_dump.py` now fails a run unless every hop is one live used for that
pad or that arrival and agrees with both directions. Hop lengths are
reported but not limited. Renders with the way through drawn as arrows
(green → red in order, cyan into dead ends), recorded / before / after, are
in the notes folder `eub-telepads/arrows-*.png`.

## EUB: every recorded room (2026-11-12)

USER (via the main session): "finish EFB and EUB, add all teh pieces".
Re-running our EUB exporter over all 68 sessions confirms that every
recorded room with exact data is in the run: our 30 retail rows plus the
friend's 5. The exporter leaves out only:
- encounter arenas: the wave chamber (floor 4, 14 visits; floor 8, 1) and the
  Betty mid (floor 6, 12 visits). Every one of them is cell-identical to the
  reference arena the run already uses (wall IoU 1.000), so they add nothing.
- 2 rooms entered after they were cleared (20261102-134251 floor 1,
  20261107-160031 entry): no hostile left, so their populations can't be
  made exact.

Of the friend's 3 left out:
- `pattern_b` is the cleared Betty mid arena (IoU 1.000 with the reference
  mid), not a room of its own.
- `pattern_b_v2` is already in as our retail `laser_8`.
- `sector_c_v2` has a third `dumb.nextDoor` and a duplicated one, so it
  can't be made exact.

## EUB enemy AI (2026-11-12)

MEASURED with `research/tools/eub_ai/` on the user's 68 live EUB sessions.

**Clock.** Times are the server clock: the sum of world-1 `dt`, 50 ms ticks.
Client receive times stretch those ticks to about 70 ms and made every speed
read about 30% slow.

**Ranges.** A shot's range is the distance from the shooter to the nearest
player in the closest client frame. Shots by enemies a player had already hit
(a damage report on them earlier) are counted apart, since the reference
alerts a hit enemy at any range. The nearest player bounds the target's
distance from below.

**Already right** (r4 measured them):

| | live (median) | ours |
| --- | --- | --- |
| trooper walk | 39–40k | 39k |
| light walk | 128k | 127k |
| elight walk | 157k | 157k |
| heavy walk | 20k | 19.5k |
| erocketeer walk | 79k | 78k |
| robosweeper walk | 69k | 68–69k |
| drone walk | 40k | 39k |
| trooper bullet | 88.5k | 88k |
| heavy shell | 59k | 58.5k |
| shrapnel bursts | 8 / 10 at 39–40k | same |
| light bounding shot | (±78k, 78k) diagonal | same |
| rocketeer missiles | launch ~16k, volleys of 8 at 0.87 s shrinking toward 0.25 s | same |
| sniper drone launches | ~2 s apart | 2.0 s |

All speeds are in mp/s.

**Changed** (in game only, `pack->game`, so the worker transcripts replay
unchanged; `fullrun_eub_live.cpp` `live_gates`, `fullrun_dumb.cpp`). Each
replaces a value the reference marks SIM:

| gate | reference (SIM) | live | now |
| --- | --- | --- | --- |
| trooper range | 42,000 radius, and only when level (feet within 12,288) | un-hit shots n=52: 19% within 42k, 94% within 128k; 61 of 97 bullets not level (25 of those within 20° of the nearest player) | 128,000 radius, aimed at the target, no level rule |
| heavy acquire / keep | 128,000 / 208,000 | n=45: 36% within 128k, 93% within 256k | 256,000 / 256,000 |
| sniper acquire | 160,000 | n=46: 76% within 160k, 96% within 256k | 256,000 |
| rocketeer and erocketeer acquire | 160,000 | n=164: 82% / 96% within 280k (their keep range) | 280,000 |
| robosweeper shot to shot | 2.0 s | n=30: median 1.445 s (p25 1.07, p75 1.57) | 1.445 s |

Not changed:
- Throwers, shield turrets, robosweeper range and light range are within
  the reference's gates.
- The drone's launch speed (live ~38–40k against our 34k) is ambiguous on
  the first ticks, so it's left as INFERRED.

Verified by `game/tools/eub_ai_verify.tscn` (14/14). In real run rooms:
- a trooper 100,000 away fires in game and not in the reference; one with
  the player 40,000 above fires a bullet that rises toward the player;
- a heavy and a sniper 200,000 away act in game only;
- robosweeper shot to shot is 1.445 s in game and 2.0 s in the reference.

## EFF enemy AI (2026-11-12)

MEASURED with `research/tools/eff_ai/measure_ranges.py` on the user's EFF
sessions, same method.

- **Already right:** throwers, fire throwers, droppers and large plants keep
  the reference's 194,560 shooting gate (92–100% of their un-hit live shots
  inside it).
- **Bomb crawler lobs** (n=840): 28% within 194,560, 64% within the 460,800
  wake radius, up to 2,185,624.
- **Hive births** (n=32): 25% and 50%, up to 1,447,425. Live hives spawn
  sworders, throwers, fire throwers and hoplings, as ours do.

**Changed** (in game only, `fullrun_eff_live.cpp`): crawlers and hives wake
and act within 2,250,000 (the room). Verified by
`game/tools/eff_ai_verify.tscn` (8/8): with the player 600,000 away, a
crawler lobs and a hive spawns in game and both stay idle in the reference.
A thrower 300,000 away stays quiet in both.

The friend's MapWork data has no enemy tracks (their `enemy_track` logs
aren't in the bundle). It added nothing for AI beyond the EUB roster idea,
which was ported earlier.

## EFF parts library: ROLLED BACK (2026-11-12, 00:31 UTC)

Deployed at 00:13 UTC; the user reported EFF "is very messed up": the ground
was drawn as a thin outline with sky where the solid mass should be. USER:
"Roll it back. just try to make improvements in the enemy ai." The server and
the checkout no longer carry `parts-library.json.gz` (the main session moved
it to `builds/eff_parts_rollback/`), so `PartsLibrary::load` finds no file and
EFF uses its previous floors. The code stays in `native/src`, inactive without
the file.

Cause (found before the rollback). The exporter treated the room's whole
bounding ring as frame, the bottom row included, so the lowest real floor
pieces (pit bottoms) were dropped and never rebuilt.
- The client draws exterior fill wherever its interior flood from the spawn
  doesn't reach (`world_tiles.gd`, native `TileMap::generate`).
- Through those holes the flood escaped under the floor, and the ground
  rendered as sky.
- MEASURED with that flood rule (`research/tools/eff_parts/enclosure.py`):
  live rooms leak 0/25; the exported library rooms (ours and the friend's)
  0/101; floors built before the fix 130/273.
- 8 of the 13 floors that were one of our recordings used whole had
  6,600–11,600 extra interior cells against the live CreateWorld
  (`compare_live.py`).
- The fix: frame = side columns + ceiling only, plus a C++ enclosure check
  that rejects any floor whose flood escapes. It was written in
  `research/tools/eff_parts/` (`segment.frame_cells`, `enclosure.py`,
  `compare_live.py`) and in a scratch copy of the C++. Neither the re-export
  nor the C++ check was finished, so no fixed library exists; the only
  library file is the old one in `builds/eff_parts_rollback/`. The C++ check
  is not in `native/src`.
- **USER-DECIDED (2026-11-12): "Keep it rolled back."** The parts library
  stays out of the game; no more work on it unless the user asks.

## EFF parts library (USER-CHOSEN "Parts library", 2026-11-11)

In game only (`retail_floors`), entry and explorations 1/3/5 (floors 0, 1,
3, 5) are built from recorded parts. Floor 6 keeps the recorded Trooper
rooms; the mid, boss and rock ascent are unchanged.

**How the cuts were measured** (`research/tools/eff_parts/`):
- Retail builds each floor from a catalogue of parts, so the same part
  turns up in different runs at different offsets. Aligning every pair of
  recorded rooms of a floor (ours 31, theirs 76) on rare 5×5 terrain
  windows, and growing each alignment into the region where the two rooms
  agree cell for cell, shows parts recur strongly: the median room has
  70–89% of its solid cells repeated in another run (`segment.py`).
- Whole islands rarely recur (11–17% of cells), so parts are pieces of
  islands, joined at seams.
- A **cut** is a column inside a part two rooms share where, in both rooms,
  that column and its neighbours hold nothing but that part
  (`segment.clean_cuts`). Room A left of the cut continues as room B right
  of it, joined exactly as each was recorded.
- Each cut is also checked with the reach model: A's spawn reaches the cut
  using only A's left side, and B's exit is reached from the cut using only
  B's right side.
- Measured cuts kept: 170 (floor 0), 121 (floor 1), 38 (floor 3), 58
  (floor 5).

**How a floor is built** (`native/src/fullrun_eff_parts.cpp`, reference
implementation `build_floor.py`):
- Start in a recorded room and take 0–3 cuts (weights 1:3:3:2); a middle
  room keeps at least 8 cells between its cuts.
- The width must be within the recorded range (to 1.1× the widest).
- Objects come from each segment by centre column, terrain split at cuts
  in the export. Recorded enemies, decor and rock spawners come with their
  segment; the way back comes from the first room, the way on from the
  last.
- One frame is rebuilt: the highest recorded ceiling over the floor, and
  the end rooms' side walls to their recorded bottoms.
- **Reachability**: all four shells (Wildfire, Assassin, Heavy, Fabricator;
  catalogue bodies) must reach the way on from the spawn.
  - Model: 3 cells up per launch plus one air jump (MEASURED full jump
    119 px), one cell sideways per cell risen or fallen plus 2 at the apex,
    one-cell steps, ledges passed from below and dropped through, rock
    spawners as lifts.
  - Calibrated: every recorded room of these floors passes for all four
    shells, ours (31) and theirs (76; on floor 5 only the 9 rooms that
    need no lift, since their data has no rock spawners).
  - Floors that fail are rejected and rebuilt (up to 60 tries), then the
    reference room is used.
- Recipes have the reference room's shape: its links (way back, way on,
  lobby portal), arrivals, a spawn marker, world and metadata. Group
  arrival, chests, callouts and keys work at run level as for every EFF
  room.
- Switch gates exist only on floor 6, so no part used here has one.

**Materials** (MEASURED, the caveat above):
- Our rooms' pieces are exact.
- In the friend's rooms a cell gets its vid from our recording of the same
  part where one exists. That covers a median 38/0/40/39% of their cells on
  floors 0/1/3/5, briers included.
- Otherwise it comes from a 5×5 neighbourhood table learned on our rooms
  (73% right leave-one-room-out), with no briers there.
- In the built floors about 80% of segments come from the friend's rooms,
  so most terrain textures are estimated and some briers are missing.
  Recording EFF with our CreateWorld recorder would make them exact.

Labels: **MEASURED** = read off recordings (ours, or the friend's room data
where it is the source); **INFERRED** = reasoned from measured data;
**THEIRS-GUESS** = marked as a guess in their own notes.

## Inputs

| Zip (~/Downloads) | What it is |
| --- | --- |
| `MapWork_source.zip` (528 files, 27.8 MB) | `NOTES.md`; r4-emulator map packs and Python code for `eubr_run`, `effp_run`, `effr_run`, `efc_run`; `eubr_run_export/` (handoff README, samples, manifest); `intermediate/` room data (`eub1/eub2_rooms.json`, `eff_pools.json`, `efc_rooms.json`); ~95 build/test scripts; backups. |
| `MapWork_mapdata_FB.zip` (1.09 GB) | 7 sessions of **our** Windows map recorder (v2026.11.09-maps.2, mission `FB`), each with two identical exports and an evidence ZIP. |

Where their data comes from matters for fidelity:

- **EUB / EFF / EFC rooms** come from their *older* recorder (`recorder.py` +
  `enemy_track.py`, raw logs not included). Rooms are reconstructions:
  walls as merged rectangles (no object ids), objects as vid/x/y/w/h,
  enemies with kind, position, hp and pose. Not CreateWorld snapshots.
- **FB rooms** are full CreateWorld snapshots plus server events, the same
  format as our elite captures (`recorder_config_changes.txt`: they switched
  to our recorder for these).

Extracted copies (safe extraction, backslash paths fixed) are in
`/private/tmp/claude-501/-Users-user-Documents-starbreak-movement-blast-inventory-ground-lift-parser-fix-godot-4-7/1ba9e988-0d91-4985-92bd-bf71bb81f6a3/scratchpad/mapwork_source`
and `.../scratchpad/mapwork_fb` (evidence ZIPs and texture PNGs skipped).
The measurement scripts are copied to the shared notes folder,
`side-session-notes/local_9191c0f7-.../mapwork-comparison/`.

## Summary of recommendations

| # | What | Map | Effort | Risk | Do it? |
| --- | --- | --- | --- | --- | --- |
| 1 | Wave popup as live: one title at (50, 20), countdown **7** → 1, then **"Wave N of 3"** | EUB | XS | low | **Ported.** Neither side matched live. |
| 2 | Wave rosters as exact `dumb_normal_wave` `species_counts` (19/24/32 with erocketeer/elight), their "exact roster" idea | EUB | S | low | **Ported.** It fits the live species mix; ours had no elites and too many rocketeers. |
| 3 | Their recorded EUB layouts we lack, as retail rows | EUB | S–M | low–med | **Ported 5** (30 → 35). Their `pattern_b` turned out to be the cleared mid arena; `sector_c_v2` mixes two visits. |
| 4 | Their recorded EFF ordinary-floor layouts (entry, exploration1/3/5: 62 after their dedupe, 76 raw), as retail rows or as a parts library | EFF | M (rows) / L (parts) | med | **Not ported**: their rebuild loses briers (hazards), underground and slope textures (see "Ported"). |
| 5 | Their 7 floor-6 Trooper layouts (+4 → 11) | EFF | M | med | **Not ported**, for the same reason as #4. |
| 6 | Their 4-shell reachability check, as an offline verifier for generated rooms | EFF/EUB | S–M | low | Optional. As a test, not runtime. |
| — | Dead-space fill, tower-shell lob, 11-room EUB route, 12 s two-title popup, effp generator as-is, EFC anything | — | — | — | **No.** Contradicted by live data, or we already have better. |

Normal FB: the recordings are already being turned into `fb_run` by
[fullrun-content](#local_f4b5c20c-532d-4261-82bd-e48a7658f01f)
(`research/tools/efb_retail/export_fb_floors.py`,
`game/data/world/fb_run/`, started 17:39 today). They add nothing to EFB
(see the FB section).

---

## EUB (Elite Underground Base): their `eubr_run` vs our `eub_run`

### What they have

- **8 recorded rooms from 2 runs** (2026-11-09 13:17 and 13:30), in r4's
  `eub-run-room-content-v1` (the same schema as our retail rows): sector_a
  ×2, sector_c ×2 (exploration), pattern_b ×2 (fixed pattern), approach ×2
  (boss gate). They come with telepad pairs, switches (nearest-pair guess)
  and diagonal door moves (64 px sideways, 128 px vertical, from their door
  track).
- **Route** (their user's statement): 11 rooms then the boss in room 12;
  wave at 3/5/7/9 evenly (5% at 10); mid weights 1:1:8:1; no source twice.
- **Wave chamber** (their user's spec): 3 waves; "Wave N-3" plus a 12 → 1
  countdown as two titles; exact `dumb_normal_wave` rosters 19/24/32
  including erocketeer/elight; spawn lanes cut to real surfaces.
- **Tower shells lobbed** to a 70–130 px apex (THEIRS-GUESS: "no tower
  shells in the recordings"), and 8 munition shrapnel on a wall hit.
- **Dead-space fill**: unreachable open space walled with `dumb.wall`,
  merged into fewer rectangles. They say it is 0–23% cheaper in r4's Python.
- **r4 bug workaround**: r4's `eub_run` `mechanics.interact` reads
  `switch['evidence']`, which r4's own sector-room switches lack (KeyError).

### What we have that they don't

- **30 retail rooms from 18 recorded runs** (67 sessions), exact CreateWorld
  snapshots, cleaned of rejoin damage (`export_eub_floors.py`).
- Switch → door links **measured** (94/94 uses) and the door-motion rule
  (190/190 moves); `dumb.bigdoor`.
- **Route lengths measured**: the boss-gate floor of 8 recorded runs gave
  8 rooms (3 runs) or 10 (5 runs), never 11 or 12. Weights 4:6:1. The wave
  chamber was on floor 4 (room 5) in 8/8 runs (slot weights 1:8:1:1).
- Drop rates per kill measured; boss stage gates (15k) measured; the C++
  runtime, with telepad, door and route-variety verifiers.

### How each matches live (our 68 EUB sessions)

| Item | Live (MEASURED) | Ours | Theirs |
| --- | --- | --- | --- |
| Wave popup | One `worldtitle` at x 50 / y 20, replaced each second: `7`,`6`…`1`, then `Wave N of 3` (7 visits; the full 7→1 run seen 4 times, e.g. 20261104-152540 visit 5: `7` at +0.48 s … `Wave 1 of 3` at +7.62 s; the next `7` 17 s later, after the wave was cleared) | 5 s countdown, then `Wave N` | 12 s countdown under a separate `Wave N-3` title |
| Wave size | wave 1: 18 (1 sample); wave 2: 21, 30; wave 3: 29, 31, 33, 34 | 18 / 27 / 31 | 19 / 24 / 32 |
| Species (196 wave spawns, 4 visits) | trooper 44%, rocketeer 20%, **erocketeer 10%**, light 9%, **elight 3%**, sniper 8%, heavy 6%, drone 1% | trooper 39%, rocketeer 39%, light 9%, sniper 5%, heavy 7%, no elites | trooper 40%, rocketeer 21%, erocketeer 11%, light 12%, elight 3%, sniper 7%, heavy 7% |
| Elites | created as `dumb.rocketeer`/`dumb.light` and turned into `erocketeer`/`elight` by a `vid` property change in the **same update** (95 of 95 across all sessions, 0.0 s after the create) | never | spawned directly (looks the same to the client) |
| Tower shell (`dumb.munitions`) flight | starts level and falls: 1,636 shells tracked, median rise −1.6 px, the highest 15 px; initial vy median 0 | r4 flights (level start) ✔ | lobbed to 70–130 px ✘ |
| Shrapnel on a shell's wall hit | 8 `dumb.munitionshrapnel` per burst (1,713 of 1,762 bursts; the rest are coincident bursts of 16/24) | 8 ✔ | 8 ✔ |
| Route | 8 or 10 rooms before the boss | 4:6:1 for 8/10/12 ✔ | 11 ✘ |
| Switch doors | top door (+64 px, −h), bottom (−64 px, +h), 1000 ms | measured ✔ | the same rule from their own door track ✔ |

Their recorded rooms against ours (solid-wall cell IoU on a 32 px grid):
`pattern_b_v2` is **identical** (IoU 1.000) to our retail `laser_8` room
`retail-6c73c020f65ddfdd`, which shows their wall reconstruction is
cell-exact. The other 7 are new to us (best IoU 0.06–0.24): sector_a
(0.07), sector_a_v2 (0.10), sector_c (0.16), sector_c_v2 (0.06), pattern_b
(0.24), approach (0.12), approach_v2 (0.15).

The r4 `evidence` KeyError does not affect us: `fullrun_eub_live.cpp`
`interact` reads only `flag`, `targets`, `proofs`, `door_vid` and
`door_anim`, each with a default.

### Recommendation (EUB)

1. **Wave popup** (`fullrun_dumb.cpp` `DumbWave`, EUB `wave-chamber-rules`):
   `countdown_s` 7 for every wave, and the wave title `Wave {wave} of
   {wave_count}`. Keep the single title at (50, 20). Put it behind
   `retail_floors` so the worker transcripts still replay. XS, low risk.
2. **Exact rosters**: give `DumbWave` a roster mode that spawns each wave's
   `species_counts` in random order, fed from our own
   `data/world/dumb_normal_wave/waves.json.gz` (it already holds their
   19/24/32 rosters with erocketeer/elight). erocketeer/elight use the
   rocketeer/light lanes; heavies spawn on floor regions only. `fullrun_dumb.cpp`
   already runs erocketeer and elight AI. Behind `retail_floors`. S, low risk.
   This is their idea, and live data supports it over ours.
3. **Import their 7 new layouts** as `eub_run` retail rows: a small
   converter (same schema) that maps sector_a/sector_c to exploration
   sources, pattern_b to `laser_8` (fixed pattern) and approach to
   `approach`, rewires `links`/`door_sides` to our neighbour names, sets
   `variant` `retail-<sha>` and `metadata.generation.mode`, and drops
   `pattern_b_v2` (a duplicate). Check with `efb_retail_floors_verify
   --map=eub_run` and `eub_retail_doors_verify`. S–M, low–medium risk:
   - their switch pairing is the nearest-pair guess (ours was right 94/94);
   - their `world.decoration` is a copy (dumb2/dumb4), so check it matches
     the floor;
   - whether each room was fresh at recording is not stated, so check its
     hostile hp against our thin-room rule.
4. **Don't port**:
   - the dead-space fill: it walls open space that retail shows as open
     background, and its CPU saving was measured on r4's Python, not our
     C++;
   - the tower-shell lob, the 11-room route and the 12 s two-title popup:
     all contradicted by live data above;
   - the `evidence` workaround: not needed.

---

## EFF (Elite Fire Forest): their `effp_run` / `effr_run` vs our `eff_run`

### What they have

- **About 20 recorded EFF runs** (21 recorder logs, 2026-11-08 18:15 to
  11-09 01:30; their notes say 23). `eff_pools.json` per floor:
  - floors 0, 1, 3, 5, 6: **19 distinct layouts each**, every run's room
    unique;
  - floor 2 (rock ascent): 4 variants (20 copies);
  - floor 4 (mid): 2 variants (19 copies).

  Each room has terrain, static walls, objects, doors, spawns (kind,
  position, hp, pose; ~28–65 per room) and rock-spawner sightings.
- **`effr_run`**: whole recorded rooms per role, deduped (≥90% shared
  static terrain): entry 16, exploration1 16, exploration3 15, exploration5
  15, approach 15. Six switch-door approach rooms are "probably blocked":
  their emulator has no EFF switch mechanics.
- **`effp_run`**: 612 parts cut from those rooms by guillotine cuts at
  single openings (THEIRS-GUESS), joined by guessed rules (≥3 tiles, floors
  aligned). It has a 4-shell reachability check (shell bodies from the
  catalogue; jump heights scaled from a bot, one air jump calibrated so all
  70 recorded rooms pass), the dead-space fill, and background floor
  building. Branching is thin: 0.33 dead ends per floor against ~0.6 per
  recorded room. An earlier version was played live.

### What we have that they don't

- The r4 EFF generator in C++ (`fullrun_eff_gen.cpp`): one reference room
  per role, plus r4's module grammar (`modules/`, `fifth-modules/`,
  `fixed-third/`).
- **Floor-6 Trooper rooms** (4 recorded, weight 5/7) with **measured**
  switch gates and the ambush (10 helpers, 0.36 s / 0.77 s timings).
- Measured enemy emitters (bomb crawler arcs, dropper fans, plant cone), the
  Trooper FSM, drop rates, boss hp publishing and arena wall strips.
- 6 recorded runs (`references/eff_enemy_20261021`) as CreateWorld
  snapshots with server events.

### How theirs matches live

- **Their terrain is cell-exact.** Rock ascent and mid layouts recur, so
  they can be compared with our CreateWorlds directly. Every one of our 6
  runs' rock-ascent rooms matches one of their 3 rock-ascent variants, and
  every mid room one of their 2 mid variants, at solid-wall IoU **1.000**
  (12 of 12 rooms; 32 px grid). One of our floor-3 rooms shares its ledges
  exactly (ledge IoU 1.000, solid 0.30) with one of theirs. That is direct
  evidence that retail reuses parts across runs.
- **Ordinary floors are all new to us**: none of their floor 0/1/3/5/6
  layouts matches any of our 6 runs (best IoU 0.06–0.47). Their data
  roughly triples our EFF layout evidence.
- Their enemy behaviour for `forest.trooper` and `forest.goblinmaster` is a
  plain "sword" walker (THEIRS-GUESS); ours has a measured Trooper FSM.
  `forest.goblinmaster` sits in 3 of their 15 floor-6 rooms; we recorded it
  on floor 5 in 2 runs. **We have no exploration-room AI for it** in
  `fullrun_eff_live.cpp` (only the mid's `egoblinmaster`). It is a shared
  gap.
- Their parts' cut lines are guessed. Their walls carry no object ids, so
  our EFC method (cut parts where object-id runs restart) can't be applied
  to their data.

### Recommendation (EFF)

- **#4, a user decision.** In 2026-11-05 we left whole retail rooms out of
  EFF because of the user's statement that EFF builds each floor from parts.
  The options:
  - **(a) whole rooms (M, medium risk)**: add their `effr_run` pool rooms
    (77 across entry/exploration1/3/5) as `eff_run` retail rows behind
    `retail_floors`, as for EFB/EUB/ETL (62 rooms: entry 16, exploration1
    16, exploration3 15, exploration5 15). Their role names are r4's, the
    same as ours. Each floor goes from one reference layout plus modules to
    ~16 real layouts.
  - **(b) a parts library (L, medium–high risk)**: find recurring parts
    across their ~95 rooms plus our 31 by geometry signatures (the ledge
    match above shows parts recur), then a generator like EFC's.

  Recommended: (a) now, (b) later if the user wants floors built from parts.
  Don't port `effp` as it is: its cuts are guessed, it branches about half
  as often as retail, and it depends on the fill.
- **#5**: their 7 floor-6 Trooper layouts can join our 4 once converted to
  our switch-gate and ambush shape. Their raw pools hold `forest.switch`,
  `forest.p4door` and `forest.teleportfxenemy`, but their built rooms dropped
  the hidden ambush trigger and helpers; re-derive those or leave the ambush
  out. M, medium risk.
- **#6, optional**: their reach model as an offline verifier ("every shell
  reaches the exit") over generated EFF/EUB rooms. S–M, low risk. Their EFC
  result (6 of 8 rooms "unreachable") shows the model is not reliable
  outside the forest.
- `forest.goblinmaster` exploration AI is needed before any room holding one
  is drawn.

---

## EFC (Elite Fungus Cave): their `efc_run` vs ours

### What they have

One recorded run (2026-11-08 22:06): 9 rooms plus r4's `cave_boss` arena.
Never live-tested; no fill, because their reach check finds no
spawn-to-exit path in 6 of 8 rooms. Species numbers come from their tracker;
wake/notice ranges, chasing, the king's pattern and the lunge are
THEIRS-GUESS.

### What we have

- 55 EFC sessions, with **11 whole recorded runs** in `efc_run/fullrun/`.
- A **part library of 399 parts** with real part boundaries from the
  server's object-id order (`research/tools/efc_analysis/`, `parts.json.gz`)
  and the part generator `efc_floor_builder.gd`.
- `cave_fsm.gd`, measured over 12 runs (1,107 spears, 1,195 spore bursts,
  3,127 patroller turns, 5,205 darts).

### How theirs matches

Their numbers are in client pixels (256 mp/px), ours in logical pixels
(512 mp/px). Converted, they **agree** with ours: melee native walk 191 →
96 px/s (ours 96); slime 77 → 38 (ours 38); spear gravity 920 → 460 (ours
457.8); drip every 1.2 s (ours 1143–1304 ms); spear every 4.15 s (ours
4165–4200 ms); spore burst every 2.7 s (ours 2675–2717 ms). They differ
where they guessed:
- they have melee natives chase inside notice ranges; ours never chase
  (MEASURED, 3,127 turns);
- they puff 4–8 spores per burst; ours 10–20 (MEASURED, 1,195 bursts);
- their spears are fixed; ours are unaimed and random (MEASURED, 1,107).

### Recommendation (EFC)

Nothing to port. Their single run can't feed our part library (no wall
object ids), and their enemy numbers confirm ours.

---

## Normal Frozen Blight recordings (`MapWork_mapdata_FB.zip`)

**What it is**: **one** normal FB run (zone `ice`, gdv 0), recorded with our
Windows recorder on 2026-11-10 22:47–22:52. One room per session: floors 0,
1, 2, 3 (Crossbeast mid), 4 and 5, then the **ice boss** room (zone `''`,
music `ice_boss`, decoration `ice6`, 151 s). It is not Eschaton. All 7
recordings closed cleanly with 0 lost records. Each room is a first entry
(per fullrun-content's exporter: no hostile carries a posetime). Every
session says *modified (minimal pack) textures*: background
draws are not original, so they are not usable for texture work.

**Against our EFB data** (42 rooms: reference plus 30 retail; wall IoU on a
32 px grid):

| FB room | Hostiles | Best match among our EFB rooms |
| --- | --- | --- |
| floor 0 (2288×1728) | 39 | 0.33, new |
| floor 1 (5312×544) | 49 | 0.20, new |
| floor 2 (1472×2240) | 45 | 0.32, new |
| floor 3, Crossbeast mid | 1 | 0.83 vs our reference mid, the same arena |
| floor 4 (3088×2016) | 84 (has `ice.minicrossbeast`) | 0.23, new |
| floor 5 (4672×1248) | 71 | 0.03, new |
| boss | 243 (debris, ambush) | 0.46 vs our reference boss |

- **No enemy kind we lack**: every FB hostile vid is already in our EFB
  rooms, and `ice.minicrossbeast` has had AI since 2026-11-09.
- **Normal stats differ from elite**: Crossbeast 500 hp, minicrossbeast 100,
  rdino 300, yetikong 300, tunneler 100. fullrun-content's
  `fb_run/normal-stats.json.gz` already records these.
- **For EFB itself they add nothing**: normal-zone rooms, one run, and
  normal populations and stats. The 5 new layouts belong to `fb_run`, which
  fullrun-content is building, not to the EFB pools. A single run gives no
  generation rules.
- **Still unused, for whoever finishes `fb_run`**: the normal Crossbeast mid
  fight (36 s) and the 151 s normal ice-boss fight (the boss forms' hp and
  stage gating).

---

## Their other notes, checked

- "sector_1 has no r4 joining recipe": true of r4. Our port uses r4's module
  assembly the same way, and retail rooms are used whole.
- EUB route "no source twice": we have it (`assign_layouts`, measured
  repeats 0).
- Wave spawns on real floors and ledges: we have it (the game's own
  `dumb_normal_wave` per-ledge regions, in game).
- Their bot has no telepad logic. Our `eub_telepad_verify` covers telepads.

## Evidence (scripts, in the notes folder `mapwork-comparison/`)

- `eub_titles.py`, `eub_wave_creates.py`, `eub_wave_vids.py`,
  `eub_promote.py`: wave titles, per-wave spawns and elite promotions from
  `~/Downloads/SBPE-Mac-Windows-Parity/eub_captures` (via
  `research/tools/sbpe_mac_elite/export_capture.py`).
- `eub_munitions.py`, `eub_mun_track.py`: tower-shell creates and flights,
  shrapnel bursts.
- `eff_match.py`: their EFF pools against `references/eff_enemy_20261021`.
- `fb_vs_efb.py`: FB rooms against `efb_run` retail and reference rooms.
- `safe_extract.py`: the zip extraction.

---

## Verification (ports), 2026-11-11 19:10

**Build.** All six libraries were built from the whole tree, after checking
that `native/src` was unchanged between build and install. They were
installed to `game/bin` by copy + `mv -f`, and each installed hash matches
its build:

| library | sha256 |
| --- | --- |
| macos template_debug | `a71401796be52e53…` |
| macos template_release | `6af3342ccc3ad75c…` |
| windows template_debug | `660e8aa255d9fc58…` |
| windows template_release | `9497eab56098a913…` |
| web template_debug | `d7499fe91a8024ad…` |
| web template_release | `acd19e30d389977f…` |

The Mac debug library was run on a fresh copy of `game/`:

| check | result |
| --- | --- |
| `eub_mapwork_verify` (new): 5 rooms drawn/linked/stepped/switches; live wave titles 7→1 + "Wave N of 3", first flash ≤0.15 s, exact rosters, exits open | 155/155 |
| `efb_retail_floors_verify --map=eub_run` | 278/278 |
| `eub_retail_doors_verify` (counts the mapwork rows now) | 1061/1061 |
| `full_run_route_variety_verify` | 771/771 |
| `eub_telepad_verify` | 18/18 |
| `eub_run_game_verify` | 22/22 |
| `full_run_playable_verify --map=eub_run` / `--map=eff_run` | 403/403 / 360/360 |
| `eff_parts_verify --seeds=150` (new): no library floor without the flag; 600 built floors, 0 fallbacks, links/arrivals/markers, 16 floors stepped 10 s | 5049/5049 |
| `research/tools/eff_parts/check_dump.py`: every distinct built floor re-checked by the Python reach model, all 4 shells | 273/273 |
| `eff_trooper_rooms_verify` | 97/97 |
| `eff_arena_strips_verify` | 74/74 |
| `eff_run_game_verify` (in game via `NativeRunBridge`, so library floors; the prefetch worker's rooms matched the host's on entry) | 22/22 |
| `boss_hp_publish_verify` | 9/9 |
| `fb_run_game_verify`, `esc_run_verify --seeds=1 --kernel-only`, `efb_run_game_verify`, `efb_retail_floors_verify` | 47/47, 21/21, 22/22, 264/264 |
| `research/tools/wire/fb_run_wire_check.py` | PASS |
| `full_run_native_verify` (all maps) | 7 ported, 0 failing; every transcript identical (eff 2,417 + 30,817; eub 2,719 + 26,064 then the boss's existing by-design departure) |
| headless server boot, scratch copy and checkout (eschaton, eff_run, eub_run) | ready, 0 script errors |

**Library floors as built** (150 seeds): distinct floors entry 84,
exploration1 95, exploration3 55, exploration5 39. Median attempts 1–2
(at most 21); the friend's rooms supply about 80% of segments.

## Files

Code:
- `native/src/fullrun_dumb.cpp`: `DumbWave` reads `wave_title`.
- `native/src/fullrun_eub_gen.cpp`: `live_wave_rules`; `add_retail_file`
  also loads the mapwork rows.
- `native/src/fullrun_eub_live.cpp`: wave titles sent as `worldtitle`;
  `fill_roster`; lane aliases.
- `native/src/fullrun_eff_parts.{h,cpp}` (new): the parts-library floor
  builder and the reach check.
- `native/src/fullrun_eff_gen.cpp`: the hook in `EffRunPack`.
- `native/src/fullrun_eub_procgen.{h,cpp}` (new): EUB rooms built from
  recorded chambers; `fullrun_eub_gen.cpp` `BasePack::room` calls it in game.

Data:
- `game/data/world/eub_run/mapwork-floors.json.gz` (new)
- `game/data/world/eff_run/parts-library.json.gz` (rolled back: kept only in
  `builds/eff_parts_rollback/`)
- `game/data/world/eub_run/chambers.json.gz` (new): the EUB chamber catalogue

Verifiers:
- `game/tools/eub_mapwork_verify.{gd,tscn}`, `game/tools/eff_parts_verify.{gd,tscn}` (new)
- `game/tools/eub_retail_doors_verify.gd` (now counts the mapwork rows; asks
  for `recorded_floors`)
- `game/tools/eub_procgen_verify.{gd,tscn}` (new), `game/tools/eub_room_shot.{gd,tscn}`
  (new, windowed renders); `eub_telepad_verify.gd` and `eub_mapwork_verify.gd`
  updated for built rooms

Tools (offline):
- `research/tools/mapwork/export_eub_mapwork.py`
- `research/tools/eff_parts/{rooms,segment,reach,calibrate,export_splice_parts,build_floor,check_dump}.py`
- `research/tools/eub_gen/{measure_variety,chambers,assemble,checks,export_chambers,procgen,check_dump,render}.py`

Libraries: all six in `game/bin`.

## Verification (EUB/EFF enemy AI round), 2026-11-12 02:15 UTC

**Build.** All six libraries were built from the whole tree. It includes
fullrun-content's EFB/FB changes (`fullrun_efb.cpp`,
`fullrun_efb_live.cpp/.h`) and has no parts-library data. `native/src` was
confirmed unchanged between build and install, and the libraries were
installed to `game/bin` by copy + `mv -f`:

| library | sha256 |
| --- | --- |
| macos template_debug | `9320f4ce1bdb6b2d…` |
| macos template_release | `e37f0b87a778bbfa…` |
| windows template_debug | `23343df5473ba53b…` |
| windows template_release | `f4b3c5c94befaeb5…` |
| web template_debug | `ee926eea566301a8…` |
| web template_release | `23486e665a7d6fe9…` |

| check | result |
| --- | --- |
| `eub_ai_verify` (new) / `eff_ai_verify` (new) | 14/14 / 8/8 |
| `eub_mapwork_verify` | 155/155 |
| `efb_retail_floors_verify --map=eub_run`, `eub_retail_doors_verify`, `full_run_route_variety_verify`, `eub_telepad_verify`, `eub_run_game_verify` | 278/278, 1061/1061, 771/771, 18/18, 22/22 |
| `full_run_playable_verify --map=eub_run` / `--map=eff_run` | 403/403 / 358/358 |
| `eff_trooper_rooms_verify`, `eff_arena_strips_verify`, `eff_run_game_verify` | 97/97, 74/74, 22/22 |
| `boss_hp_publish_verify` (fullrun-content's fixed tool) | 10/10 |
| `efb_retail_floors_verify` (fullrun-content's fixed tool: the encounter rooms' disabled doors need no arrival) | 317/317 |
| `fb_run_game_verify`, `esc_run_verify --seeds=1 --kernel-only`, `efb_run_game_verify` | 47/47, 21/21, 22/22 |
| `efb_enemy_fixes_verify`, `efb_minicrossbeast_verify`, `efb_wall_shot_verify` | 37/37, 43/43, 6/6 |
| `fb_run_wire_check.py`, `efb_boss_gate_wire_check.py` | PASS, PASS |
| `full_run_native_verify` (all maps) | 7 ported, 0 failing: every transcript identical |
| headless server boot from the checkout (eschaton, eub_run, eff_run, efb_run, fb_run) | ready, 0 script errors |

New files this round:
- `research/tools/eub_ai/{measure_species,measure_details,measure_ranges}.py`
- `research/tools/eff_ai/measure_ranges.py`
- `game/tools/eub_ai_verify.{gd,tscn}`, `game/tools/eff_ai_verify.{gd,tscn}`

Changed: `native/src/fullrun_dumb.cpp`, `fullrun_eub_live.cpp`,
`fullrun_eff_live.cpp`.

## Verification (EUB procedural round), 2026-11-12 04:30 UTC

Six libraries installed 23:08 EST (2026-11-11). They were built from
native/src, which matched the build tree file for file at install time.
The build includes fullrun-content's EFB pieces and EFB reach refit. sha256
(first 16 hex):

| Library | sha256 |
| --- | --- |
| macos template_debug | `ca3b9edfc332cf2b` |
| macos template_release | `2c52c478c2feeb5b` |
| windows template_debug | `ee636ad888717dee` |
| windows template_release | `049243f552b259f1` |
| web template_debug | `c14b41ff7800c450` |
| web template_release | `4edd43086b929f81` |

`game/data/world/eub_run/chambers.json.gz`: sha256 `f2c0c77624b4836b…`,
catalogue version `27d84b67b4f2c6c1`.

| Check | Result |
| --- | --- |
| `checks.py` on the 33 recorded rooms (calibration) | 33/33 enclosed, 33/33 all four shells reach the way out |
| Python reference, 20 seeds × 6 floors | 120/120 enclosed, reachable, hostiles in range, links right, all distinct |
| `eub_procgen_verify -- --seeds=40` | 3297/3297. 229 rooms built. Distinct per floor: entrance 39 in 40 runs; sector_1 37/37, sector_3 36/36, sector_5 37/37, sector_7 39/39, approach 40/40 |
| `check_dump.py` on those 229 | 229 identical to the Python reference; 229 enclosed; 229 reachable by all four shells; 229 hostiles in range. No fallback room; draws median 7, max 111 of 200 |
| `eub_telepad_verify` (in game) | 65/65. 8 built rooms × 3 pad pairs, plus 4 reference and 4 retail rooms |
| `eub_ai_verify` | 14/14 (after its room-matching fix) |
| `eub_mapwork_verify`, `efb_retail_floors_verify --map=eub_run`, `eub_retail_doors_verify` (all with `recorded_floors`) | 155/155, 278/278, 1061/1061 |
| `full_run_route_variety_verify`, `eub_run_game_verify`, `full_run_playable_verify --map=eub_run` | 771/771, 22/22, 383/383 |
| `eff_ai`, `full_run_playable --map=eff_run`, `eff_trooper_rooms`, `eff_arena_strips`, `eff_run_game` | 8/8, 358/358, 97/97, 74/74, 22/22 |
| `boss_hp_publish`, `fb_run_game`, `esc_run --seeds=1 --kernel-only` | 10/10, 47/47, 21/21 |
| `efb_run_game`, `efb_retail_floors`, `efb_enemy_fixes`, `efb_minicrossbeast`, `efb_wall_shot`, `efb_pieces` | 22/22, 317/317, 37/37, 43/43, 6/6, 2200/2200 (current tool versions) |
| `full_run_native_verify` (all maps) | 7 ported, 0 failing: every transcript identical |
| headless server boot from the checkout (eub_run, efb_run, eschaton, eff_run, fb_run) | ready, 0 script errors |
| game renderer (`eub_room_shot`, seed 3) | entrance and two exploration rooms look like the recorded laser room. Walls, transitions and exterior fill are right; no sky |

**Reinstalled 2026-11-12 00:55 EST**, on fullrun-content's go-ahead, with
their finished EFB batch (`fullrun_efb_live.cpp`, `fullrun_ice.cpp`,
`fullrun_efb_pieces.cpp`; their suite passes). `diff -rq` between native/src
and the build tree was clean. sha256 (first 16): macos debug
`f60e5f5d862aba8c`, release `51059530c74f05d4`; windows debug
`7c54999eabeb147d`, release `20997c622cc8a7a0`; web debug `f43a1b6336e8371e`,
release `40c5c51176e632bd`.

Re-checked on that build:
- `eub_procgen_verify --seeds=20`: 1783/1783. All 118 rooms equal the Python
  reference, are enclosed, reachable by all four shells, and have hostiles in
  range.
- `eub_telepad` 65/65, `eub_ai` 14/14, `eub_run_game` 22/22,
  `full_run_playable --map=eub_run` 383/383.
- `full_run_native_verify`: 7 ported, 0 failing.
- Boot clean on eub_run, efb_run, eschaton, eff_run and fb_run.

## Verification (EUB telepad placement), 2026-11-12 11:36 EST

Six libraries installed from native/src, which matched the build tree file
for file, with `game/data/world/eub_run/chambers.json.gz` (schema
`eub-chambers-v2`, sha256 `c7c52f0303577ab1…`). The previous libraries also
pass with this catalogue (567/567), so the checkout was safe throughout.
sha256 (first 16): macos debug `3eeb06315769f64e`, release
`641c143d3ddaa9e8`; windows debug `6a7845cc7c5f7846`, release
`483f3481fc2dbdaa`; web debug `7c36b2bddc9a92c5`, release `8c33b30516e93b54`.

| Check | Result |
| --- | --- |
| `eub_procgen_verify --seeds=40` (+ `check_dump.py`) | 3297/3297. 229 rooms equal the reference, enclosed, reachable by all four shells, hostiles in range. 887/887 out pads keep their recorded part. Hops median 16, 90% within 39, longest 61 |
| the same on the installed build (`--seeds=20`) | 1783/1783. 118 rooms, 464/464 out pads. Hops median 16, 90% within 37, longest 61 |
| `eub_telepad_verify` (in game, headless) | 65/65 |
| `eub_ai`, `eub_run_game`, `full_run_playable --map=eub_run` | 14/14, 22/22, 383/383 |
| `full_run_native_verify` | 7 ported, 0 failing |
| headless server boot (eub_run, efb_run, eschaton, eff_run, fb_run, etl_run) | ready, 0 script errors |

## Verification (EUB settled pads), 2026-11-12 13:58 EST

Six libraries installed, built from native/src without
`fullrun_derelict.cpp`. USER (via the main session): "Don't add in the new
map". The file stays in the checkout, and `builds/oracle/deploy-exclude`
keeps it off the server. No native file references Derelict symbols. Game
scripts name `derelict_run` only behind "ported/ready" guards. Data:
`chambers.json.gz` schema `eub-chambers-v3`, sha256 `324000b542692635…`.
sha256 (first 16):
- macos: debug `ade54171f8efe5cc`, release `765d39ff74aee684`
- windows: debug `e3b80ad310a0d1db`, release `06eb84a4fe2e5e83`
- web: debug `45b1ebec7b83bd56`, release `737ab80421b65f50`

| Check | Result |
| --- | --- |
| `eub_procgen_verify --seeds=40` + `check_dump.py` | 3297/3297. 229 rooms equal the reference, enclosed, reachable, in hostile range; 70/70 settled-pad links make their live hop |
| installed build, `--seeds=20` | 1783/1783. 118 rooms; 36/36 settled-pad links; 456/456 arrivals on the recorded arrival pad |
| `eub_telepad` (in game, headless), `eub_ai`, `eub_run_game`, `full_run_playable --map=eub_run` | 65/65, 14/14, 22/22, 386/386 |
| `full_run_native_verify` | 7 ported, 0 failing |
| headless server boot (eub_run, efb_run, eschaton, eff_run, fb_run, etl_run) | ready, 0 errors |
