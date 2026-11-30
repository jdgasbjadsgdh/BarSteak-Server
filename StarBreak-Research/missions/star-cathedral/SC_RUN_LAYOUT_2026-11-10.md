# Star Cathedral run layouts: room lengths and Gen distances — 2026-11-10

USER-REPORTED (2026-11-10, via the main session): "the rooms are way too long
sometimes, and the gens can be very very far away" (the Star Cathedral full
run, reached from its first door with `/quick off`). USER-REQUESTED, once it
was clear no live layout data exists: "Perhaps we could make it a tighter
normal distribution? Do the same for map length".

Both changes are in the C++ generator the game and the server run
(`native/src/fullrun_sc_gen.cpp`), only for the game's own runs: the init
command carries `retail_floors` (NativeRunBridge always sends it, so the
Godot game and the original-client server both do; the worker transcripts
never do), held while the run is made, which is when every SC room is
generated. The Python reference (`game/runtime/sc_reference.zip`) is not
changed and does not need to be: no game path runs it any more, and it is
what the `sc_run` transcripts were recorded from.

## What the evidence is

- **Room length = door-to-door travel** (USER-STATED: "the length from door to
  door as in how long it should take a player to reach a door"):
  `research/tools/sc_layout/door_travel.py` measures it as the shortest path
  through a room's free space between its door ports (32 px grid, 8-way,
  around static solid terrain; gravity and player size left out), never less
  than the straight line.
- **Recorded retail rooms, MEASURED** (`sc_reference.zip maps/sc_run/rooms`,
  31 templates, 44 recordings): two-door rooms 3,900-9,400 px door to door;
  the winding ones (travel / straight door distance >= 1.4) are scmid03 1.54,
  scmid05 3.22, scmid08 1.55, scmid11 1.43, and of these only scmid08 is ever
  lengthened by the generator; the three-door rooms scmid13-16 19,572 /
  21,837 / 21,816 / 22,608 px.
- **Gen distances: no live data.** `research/data/full_run_transcripts/sc_run*`
  are our own generator's output; the SC solo/boss recorders and the solo
  video cover only the boss room; the source's `layout.py` calls its 14-room
  budget and topology a local FIT, "not a retail room count or generator
  policy". So the Gen placement is a USER-REQUESTED design, INFERRED.

## What changed (game runs only)

USER-STATED scope: "the only rooms that really are too long are mazes, and the
rooms that have 3 doors"; ordinary rooms stay as they are.

**Mazes and three-door rooms (INFERRED, USER-REQUESTED "a tighter normal
distribution").** The reference lengthens a corridor by 1-3 native pieces of
640-4,000 px across its door-to-door path. For scmid08 (the only lengthened
maze) and scmid13-16 (the three-door rooms) the growth of door-to-door travel
is now drawn from N(+5%, 3%) of the room's recorded travel, clipped to 0-15%,
and the count of drawn pieces that lands nearest is used (never past +15%).
Every other room is drawn exactly as the reference draws it.
(`Generator::generate`, `limited_travel_mp`.)

**Gen depth (INFERRED, USER-REQUESTED "a tighter normal distribution", about
4-5 doors, nothing over 6).** The reference hangs each Mid (and the Gen behind
it) on any free port of the right side, anywhere in the run. Now the four Mids
are placed first, each on a port weighted by a normal about 4.5 doors from the
entry to its Gen (weights sd 0.6; realized sd 0.68), never more than 6; an
attempt with no such port is redrawn (the generator's next seeded attempt).
Chests keep the uniform choice. (`Attempt::run`, `GEN_TARGET_DOORS`.)

The run's structure is unchanged: entry hall, engine (scmid17) and statue
(scmid18), the path rooms, the single cycle, four Mids (Patriarch, jump,
Bonesaw, Hive) each opening its Gen, six Chests, the boss after the 4th Gen.
An earlier step of this work capped every corridor's width; it was replaced
(ordinary rooms are now exactly the reference's again).

## Before and after (300 seeds each)

`tools/sc_layout_report.tscn -- --seeds=300 [--plain] --dump=FILE`, then
`door_travel.py --recipes FILE`.

Doors from the entry to each Gen (1,200 Gens):

| doors | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | mean | sd |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| before | 141 | 351 | 399 | 189 | 93 | 24 | 1 | 2 | 4.86 | 1.20 |
| after | 58 | 539 | 537 | 66 | 0 | 0 | 0 | 0 | 4.51 | 0.68 |

Door-to-door travel (px; the room's longest door pair):

| rooms | before median / p90 / max | after median / p90 / max |
| --- | --- | --- |
| ordinary (n = 2,854) | 6,872 / 14,026 / 17,046 | 6,872 / 14,026 / 17,046 (2,846 rooms with the same seed and template identical) |
| maze scmid08 (n = 146) | 9,946 / 11,578 / 15,962 | 7,962 / 8,634 / 9,050 |
| three-door scmid13-16 (n = 1,200) | 23,280 / 25,848 / 30,552 | 22,488 / 24,005 / 25,712 |

Travel histograms (2,000 px bins):

- maze, before: 8-10k 90, 10-12k 45, 12-14k 8, 14-16k 3; after: 6-8k 81,
  8-10k 66.
- three-door, before: 18-20k 135, 20-22k 180, 22-24k 491, 24-26k 284,
  26-28k 89, 28-30k 18, 30-32k 3; after: 18-20k 242, 20-22k 269, 22-24k 568,
  24-26k 121.

The shortest walk that reaches all four Gens: median 200,640 px (25 rooms)
before, 186,016 px (25 rooms) after.

## Checks

Mac `template_debug` built from the whole tree as of 19:15 (other sessions'
SC runtime work included) and installed to `game/bin` by copy + `mv -f` at
19:20 (sha256 42ee544f...). The Mac release, Windows and Web libraries were
not rebuilt here.

| check | result |
| --- | --- |
| `sc_layout_report --seeds=60 --check` (every Gen reachable, none past 6 doors) | 480/480 |
| `sc_run_game_verify` | 22/22 |
| `research/tools/wire/sc_boss_warp_wire_check.py` (collapse warp, two clients) | PASS |
| `research/tools/wire/sc_patriarch_platform_wire_check.py` | PASS |
| headless server boot (`starbreak_server.tscn`, 20 s), on a copy and on the repo after the install | 0 script/parse errors, `STARBREAK_SERVER_READY` |
| `full_run_native_verify --maps=sc_run --ignore=over_budget` | `sc_run` 9,061 and `sc_run_combat` 109,861 replies identical (the reference generation is unchanged) |

New tools: `research/tools/sc_layout/door_travel.py`,
`game/tools/sc_layout_report.{gd,tscn}`. Changed: `native/src/fullrun_sc_gen.cpp`
(`Generator`, `Content::game`, `Attempt::run`).

## Server cost (scratch measurement)

Rooms nobody is in are frozen, so the server's cost is per occupied room
(research/docs/SC_SERVER_LAG.md). Kernel time per 60 Hz step for the changed
rooms, 3 seeds, 600 warm-up + 1,200 timed steps, one stand-in at the spawn
(the method of research/tools/perf/sc_lag/bench_kernel.gd), reference layout
vs the game's: three-door rooms 2.81 -> 2.68 ms/step on average (12 rooms;
about -5%, within run-to-run noise on a busy machine), the maze scmid08
0.65 -> 0.47 ms/step (one room). Lag was not the aim of this change.
