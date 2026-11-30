# Star Cathedral boss: the platforms into the phase-5 line — 2026-11-13

USER-REPORTED (via the main session): "The way in which the platforms in sc
enter the last stage is very off". Live example, esc_run@boss: `final_move` at
time 371.133, `final` at 372.85. The pieces took under 2 s to reach the line.

## Before

`native/src/fullrun_sc_boss.cpp` `lock_final()` (the reference's, for every run):
- It sorted the pieces by x and gave them the recorded line's slots in that
  order.
- It moved each piece in **one straight eased line** to its slot, through the
  boss.
- The move took max(1.5 s, the farthest piece's distance at the 350 cpx/s
  cap): 1.7 s live, 3.4-4.0 s from the circuit's spread in the checks below.
- The phase-5 clock stood still while the pieces moved.

## The original (MEASURED, 2026-11-13)

Source: the nine raid recordings that reached phase 5, from the SC boss
recorder (`~/Desktop/untitled folder/scboss_*.jsonl`, the runs of
SC_BOSS_MEASURED.md), 967 pieces in all. Extractor:
`research/tools/sc_layout/sc_final_line_paths.py`. Phase 5 starts at the
magnitude-4 shake.
- **When.** 158-304 ms after the rumble, every piece gets a new waypoint path
  in the same frame. Its last point is its slot on the line: y 1120 lpx, x
  from 464 to about 1010, with the pieces overlapping by 12-31 lpx, as the
  recorded `final_platforms` already are.
- **How fast.** A constant **152.6 lpx/s** (twice the circuit's cruise) on
  every leg, with no ease. The median is 152.6 in every run, p5-p95
  151.6-153.8.
- **Which way.** The leg kinds (H level, V vertical, D diagonal) are:
  - `VD` (78%): straight down at the piece's own x, then across into the slot.
  - `HVD` (21%): every piece in the bar above the boss (y 544-640, x 556-814)
    first slides level to a column beside the boss, then goes down and across.
    - From left of x ≈ 720 it goes to the right column, x 838-872.
    - From right of it, it goes to the left column, x 512-557.
    - The pieces cross under one another; that is what the recordings show.
  - The drop ends **16-52 lpx under the line** (about evenly), so the last leg
    rises slightly into the slot.
- **Which piece goes where:** at random. The rank correlation between where a
  piece drops and its slot is -0.13 to 0.22 across the runs.
- **The line is whole 5.9-8.4 s after the rumble** (a median piece's path
  takes 2.6-5.9 s). The solo video's "line in place +3.2 s" is by eye.
- **Phase 5 lasts 25.01-25.05 s from its own rumble** (§10). The clock does
  not wait for the line.

## Change (the game's runs only, `live_hp`)

`lock_final()` hands the pieces to `final_paths()`. That gives each piece a
waypoint path:
- a level leg first if it is above the boss;
- a drop at its column to 16-52 lpx under the line;
- then across into a slot dealt at random.

All legs run at 152.6 lpx/s, drawn from a generator of their own seeded from
the fight's seed. `final_locked` comes when the longest path ends (at least
1.5 s). The phase-5 clock now runs from the rumble.

The worker transcripts (no `retail_floors`) keep the reference's move, so
their replies stay identical.

Not changed:
- **The 0.16-0.30 s before the re-target.** The pieces start at once.
- **The line's pieces.** The recorded line's pieces (vid and size) are still
  dealt to the moving pieces, as before. The original keeps each piece's own.
- **The first bomb wave.** It still waits for the line:
  max(line whole, rumble + 6.65 s).

## Checks

`game/tools/sc_final_line_verify.tscn -- --seeds=4`, for sc_run and esc_run:
- the fight is skipped to stage 4, its circuit runs 12-39 s, then it is skipped
  to the final stage;
- **64/64 checks pass**.

Every one of the 98 pieces gets:
- a drop-then-across path, with a level leg first for 24-30 of them;
- a drop ending 16-52 lpx under the line;
- every leg at 152.6 lpx/s;
- slots at random (rank correlation -0.07 to 0.08).

The reference still makes its one straight move.

| rumble → line whole | before (the reference's move) | now (game runs) | original |
| --- | --- | --- | --- |
| skipped from stage 4 (8 fights) | 3.35-4.00 s (mean 3.56) | 8.05-9.50 s (mean 8.46) | 5.9-8.4 s |
| live report | 1.72 s | — | — |
| full fights (sc_boss_solo_probe, seeds 7 / 11) | — | 8.33 / 7.70 s | 5.9-8.4 s |

The skipped fights start from wherever the circuit has the pieces, which is
farther out than the original's bar. The full fights reach the line from the
original's own positions and fall inside its range; both end (seed 7 at
454.85 s, seed 11 at 426.85 s).

Other suites on the same build:
- sc_run_game_verify 22/22;
- sc_run_native_game_verify 18/18;
- esc_run_verify 108/108;
- full_run_playable_verify for sc_run and esc_run 858/858 each;
- sc_native_verify: sc identical over 24,001 steps;
- full_run_native_verify: sc_run identical.
