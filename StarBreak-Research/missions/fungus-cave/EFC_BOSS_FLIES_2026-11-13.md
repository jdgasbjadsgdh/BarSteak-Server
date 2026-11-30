# Elite Fungus Cave boss: flies on every retreat — 2026-11-13

USER-REPORTED (via the main session): "efc should release flies everytime the
worm retreats".

The fight is r4's cave_boss port. `game/scripts/missions/cave_boss.gd` runs
it, both for the standalone map and for efc_run's boss room (`full_run.gd`).
`native/src/cave_boss_kernel.cpp` flies the flies.
- Eight claws reach in from the walls. When a round's two weak claws die, the
  claws pull back and the body rises to the ceiling, then sinks back into its
  pit.
- The flies are `cave.lworm` (30 hp).
- Before this change they came only from the wall hives, and from claws as
  they entered: from round 2, a 65% chance per claw of 1-3 flies (r4's rule).
- The body's sink, the worm's retreat, released nothing.

## The original (MEASURED, 2026-11-13)

Source: `~/Downloads/SBPE-Mac-Windows-Parity/efc_captures`, 55 sessions. 24
of them contain the boss room (worldprops music `cave_boss`), and 11 are whole
fights. The scripts and per-visit timelines are in the session scratch
(`efc_flies/`). The flies were attributed by `creatorid`, or by the
same-tick body or claw animation and the fly's position: 1,530 flies, all
accounted for.
- Sources: **body 850 (56%)**, claws 458, hives 195, already present at room
  entry 27.

**The body sink.** On the wire this is `cave.bossmouth`'s MOVE waypoint back
down to the pit.
- **Every one of 94 recorded sinks ended in roars, never zero.** A roar is
  ANIMPROPS 1 (594 ms) plus `cave.bossscream`.
- Each roar spits **exactly two flies** (425 of 425 roars).
- They come out of the pit's mouth facing up: top-left y = 661 logical px, x
  anywhere in 98.5-312.
- The first roar comes 66-157 ms after the sink ends (median 128), then one
  every 500-554 ms (median 514).

Roars per sink, by rise:

| rise | roars | flies |
| --- | --- | --- |
| 1 | 2 in 8 of 14 fights, else 1 | 2-4 |
| 2 | 3 in 11 of 13, else 2 | 4-6 |
| 3 | 5 in 8 of 13, else 4 | 8-10 |
| 4 and later (slow or fast) | always 6 | 12 |

**The claws** release **one** fly each, never two or three:
- From the claw's tip, 80 px (controller px) below its top: a left claw's
  inner end, a right claw's x.
- **Entering for a round:** 305-405 ms after it arrives. Never in round 1.
  Share of claws that released:

  | round | claws |
  | --- | --- |
  | 2 | 25 of 104 |
  | 3 | 34 of 104 |
  | 4 | 35 of 104 |
  | 5 and on | 42 of 72 |

- **On the fast rises and the final rise** (the claws stay out): 1.60-1.73 s
  after the rise starts. Share of claws that released:

  | rise | claws |
  | --- | --- |
  | fast 1 | 68 of 128 |
  | fast 2 | 33 of 56 |
  | fast 3 | 31 of 40 |
  | fast 4 and on | 44 of 48 |
  | final | 104 of 128 |

- **Never when they pull back:** 0 claw or body flies at 60 group pull-backs
  and 121 single ones.

Other numbers:
- No cap was seen. The most flies alive at once was 36 (solo).
- Players kill flies at a median life of 7.5 s.
- No player-count effect was clear.

## Change

The rules are in `CaveBossKernel` (seeded from the fight's seed):
- `sink_release(rise)` gives the roars and their flies' positions.
- `claw_release(kind, number)` decides whether one claw releases, and when.

The controller only schedules what they return (`releases`). Then:
- Every sink, rises 1-4, emits `body_roar` (the anim and the scream) and two
  flies per roar.
- The sink's single r4 return scream gives way to the roars.
- Claws entering use the measured share and delay in place of r4's rule.
- The fast and final rises release from the claws that are out.

The flies go through r4's `_insect`, which keeps its cap of 64.

A library without these methods, or `-- --no-native`, keeps r4's rule, so the
script runs on an older library.

## Checks

`game/tools/efc_boss_flies_verify.tscn -- --seeds=12`: 12 whole fights. A
player kills both weak claws as soon as they are idle and kills every fly
7.5 s after it appears.

**205/205 checks pass:**
- every fight ends;
- four sinks per fight;
- each sink's roars are in the measured set;
- two flies per roar;
- no claw flies in round 1, at most one per claw;
- hives still release;
- at most 64 alive.

| | this build | before (r4's rule) | original |
| --- | --- | --- | --- |
| flies per sink, rises 1/2/3/4 | 3.3 / 5.8 / 9.5 / 12 | 0 / 0 / 0 / 0 | 2-4 / 4-6 / 8-10 / 12 |
| claw flies per entry, rounds 2/3/4 | 1.75 / 2.25 / 2.92 | 8.25 / 9.75 / 10.25 | 1.9 / 2.6 / 2.7 |
| claw flies, fast / final rise | 4.2 / 6.75 | 0 / 0 | 4.3 / 6.5 |
| most flies alive | 20-25 | 18-21 | 20-36 (solo) |

Other numbers from these runs:
- A fight produces 31 body, 18 claw and 56 hive flies.
- Fights last about 84 s, since claws die at once here.
- Recorded solo fights ran 180-370 s.

Other checks on the same build:
- `cave_boss_parts_verify` 12/12;
- `efc_run_verify` 5,599/5,599;
- the server boots with 0 script errors.

With `--no-native` (r4's rule) the sink checks fail as expected: 0 roars,
8-13 claw flies per entry.

## Not changed (noted)

- **Hives.** The original's hive pulses only while fewer than 2 of its own
  flies live; ours allows 3. Players killed the original's hives at a median
  of 18 s. Here the hives are never killed, which is why they make 56 flies a
  fight.
- **Body bottom.** The original's body sinks to ymp 308,224 (602 logical px);
  r4's scene puts the body's start at 1,300 controller px (650 logical).
