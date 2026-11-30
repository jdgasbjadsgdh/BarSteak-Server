# Star Cathedral: the three-door rooms a third shorter — 2026-11-12

USER-REQUESTED (via the main session): "Make the 3 door split rooms in sc 25%
shorter please", then "actually maybe 1/3 shorter on avg plz". This applies to
sc_run and esc_run, which shares its rooms. Game runs only (`retail_floors`).
The worker transcripts and every other room are unchanged.

## The rooms

The three-door rooms are **scmid13-16**: the only SC rooms with three doors
(`metadata.ports`). Each is a hub with three branches: two long horizontal
corridors, plus a shaft or a second corridor, with a door at each branch's end.

| room | recorded size (kernel px) | recorded mean door-pair travel | doors (x, kernel px) |
| --- | --- | --- | --- |
| scmid13 | 17,664 x 6,176 | 17,880 px | -9,616 / -2,640 / 7,696 |
| scmid14 | 20,608 x 2,656 | 20,069 | -11,568 / -8,528 / 8,688 |
| scmid15 | 19,904 x 4,608 | 19,499 | -10,096 / 8,304 / 9,456 |
| scmid16 | 22,496 x 2,496 | 21,450 | -8,944 / 10,320 / 13,200 |

No live size is recorded beyond these rooms themselves (sc_reference.zip).
Before this change the game grew them 0-15% (mean +5%, the 2026-11-10 bell).

## How

A room's length is its door-to-door travel (USER-STATED 2026-11-10;
`research/tools/sc_layout/door_travel.py`). One door pair in each room travels a
loop: out along one corridor and back along the other. Cutting only the pool's
own corridor slices (its planes) shortened the mean door-pair travel by about
10%, and could not reach a third.

`research/tools/sc_layout/three_door_cuts.py` therefore finds every **clean
vertical cut** [a, b) in each recorded room. A cut is clean when:
- nothing but plain walls crosses either line (`sc.wall`, solid or the
  backdrop's, no slope shape; such a wall is clipped at the line). No enemy,
  ledge, slope, render wall, door or trigger is ever cut;
- the solid y spans just left and just right of a match those at b, so the
  walls close wall for wall;
- no door, arrival or spawn lies in the band, and nothing in it is linked
  (`creators`) to anything outside it.

That gives 272-348 cuts a room. A cut that crosses both corridors of the loop
shortens it twice.

The tool then applies 600 random non-overlapping sets per room, measures every
door pair's travel, and keeps the 40 enclosed sets (the client's flood,
`enclosure.py`) nearest the target. The target is 0.685 of the recorded mean
door-pair travel: the old rooms averaged ~1.03 x recorded (MEASURED over 320
rooms), and .667 x 1.03 = 0.685. The kept sets average:

| room | kept sets' mean travel / recorded |
| --- | --- |
| scmid13 | .685 |
| scmid14 | .695 |
| scmid15 | .713 (the lowest it can reach, ~.67) |
| scmid16 | .685 |

They are written to `game/data/world/sc_run/three_door_cuts.json`.

`native/src/fullrun_sc_gen.cpp` `Generator::shorten` draws one set per seed and
applies it:
- what starts in a band goes with it (enemies, ledges, decor), so the rest
  keeps its own spacing and density;
- a plain wall crossing a line is clipped;
- what lies past a band, including the doors' ports, arrivals, spawn and wraith
  emitters, is drawn back;
- links to removed objects are dropped.

## Checks

- `game/tools/sc_three_door_verify.tscn -- --seeds=40`: **2010/2010** for
  sc_run and esc_run.
  - Every seed generates.
  - All 160 + 160 three-door rooms are shortened, keep their three doors and
    arrivals, and run 10 s.
  - The reference run (no `retail_floors`) never shortens one.
- **Door-to-door travel**, after / before, the same 40 seeds (320 rooms):

  | room | mean | p10-p90 |
  | --- | --- | --- |
  | scmid13 | .663 | .64-.69 |
  | scmid14 | .674 | .64-.70 |
  | scmid15 | .691 | .67-.72 |
  | scmid16 | .664 | .64-.69 |
  | **all** | **.673 (32.7% shorter)** | |

- **Walked distance versus width** (MEASURED, the same 320 rooms, after / the
  old game rooms):

  | room | mean door-pair travel | longest pair | bounding width |
  | --- | --- | --- | --- |
  | scmid13 | .663 | .761 | .510 |
  | scmid14 | .674 | .751 | .599 |
  | scmid15 | .691 | .728 | .565 |
  | scmid16 | .664 | .714 | .605 |
  | **all** | **.673** | **.739** | **.570** |

  The walk is what the player covers between doors, and it is this doc's
  length (USER-STATED 2026-11-10). The cuts are vertical bands, so they
  shorten only the horizontal corridor runs: the doors end up ~44% closer in
  x, while the climbs and drops on the way are untouched.
  - `sc_three_door_verify`'s "width vs the reference" (p50 .54) compares to
    the workers' run (no `retail_floors`), not to the rooms players had.
- Every door pair stays connected (`door_travel.py`, 0 unreachable), and no
  room leaks where its old version did not (`enclosure.py`).
- **Drawn by the client's tiler** (`efb_floor_render.tscn --files`): 0
  unresolved tile patterns, before and after; renders in the session's scratch.
- **Reach:** the four-shell model of `research/tools/eff_parts/reach.py` cannot
  climb the recorded SC rooms either (their climbs use moving ledges), so it is
  no check here.
  - The cuts change no heights: they are vertical bands whose two sides match.
  - Door connectivity and the game's own SC checks (below) stand in for it.
- **The SC suite** on the new library, all passing:
  - server boot;
  - sc_run_game 22/22, sc_run_native_game 18/18;
  - sc_room 25/25, sc_door_revisit 96/96;
  - sc_native 2/2, esc_run 108/108;
  - full_run_playable sc_run 858/858 and esc_run 858/858.
  - `full_run_playable_verify.gd` had no `esc_run` entry in its terrain table,
    so `--map=esc_run` stopped on a SCRIPT ERROR and hung, with or without
    this change. It now has one, and checks the ESC boss's backdrop as the SC
    boss's.

## Note

Enemies, hazards and decor in a removed band go with it, so the room keeps
its density and has proportionally fewer of them, about a third fewer.
Keeping the old counts would crowd them into the shorter room.
