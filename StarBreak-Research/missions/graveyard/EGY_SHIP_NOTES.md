# EGY Dropship — running research notes

Everything learned about `hulk.dropship` from the egy_ai_capture logs, as it
was found (2026-09-28). The spec built from this and from the watcher's
measurements (EGY_BOSS_MEASURED.md "The Dropship") is `EGY_SHIP_BEHAVIOUR.md`.
Labels: MEASURED, DERIVED, UNRESOLVED.

## 0. Data and tools

- 9 boss fights, all won (a `hulk.dropshipruin` in each): 6 solo (21:05:31
  424 s, 21:34:50 165 s, 22:22:22#1 251 s, 21:36:42 267 s, 21:29:12#1 221 s,
  21:45:38#1 290 s) and 3 with allies (21:20:54 from mid-fight, 21:26:21,
  21:40:34). 8 are recorded from before the entry.
- `research/tools/egy_analysis/egy_sh_lib.py`: the fights (cached), the
  ship's orders decoded into programs -- `wp` waypoint lists (entry, bob,
  settle, slide halves) and runs of streamed `to` steps (swoops, the crash's
  sink) -- and the parts riding it (`mv.rel` = the ship).
- `egy_sh_program.py` (movement), `egy_sh_turrets.py`, `egy_sh_bays.py`.

**What the capture cannot show**: the plugin records no state change for the
ship's parts -- no vid, hp, terrain or animation rows for ledges, panels,
weakspots, turrets or bays, only their `sp` and their removal at the end.
Ledge extend / retract, panel lighting and weakspot timings stay the
watcher's (EGY_BOSS_MEASURED).

## 1. The entry (MEASURED, 8 fights)

The 10-leg -160 px list, legs 3679, 2496, 1889, 1519, 1271, 1092, 957, 852,
768, 699 ms: **identical in 8 of 8**. The first bob 15.341..15.370 s after
the entry order (game 15.34).

## 2. Bobs and hovers (MEASURED, 958 bobs)

- Every bob is two 500 ms legs (958 of 958); bob to bob 1.042..1.124 s, q50
  1.074 (game 1.075).
- dy uniform over -7.5..+7.5 in 0.5 px steps, 0 included (31 values, 18..53
  each).
- Hovers before a maneuver: after the entry 3 bobs (8 / 8); after a settle
  10 (49; 8 and 9 once each: a lost row); after a leftward swoop 10 (the
  first of them a bob that snaps x to 533.5 -- `wp2` in the decoder -- then
  9).

## 3. The maneuver decision (MEASURED)

- A slide starts 1.060..1.100 s after the last bob (12); a swoop's first
  streamed step 1.160..1.220 s after it (95). As the game.
- **The first maneuver after the entry is a SLIDE in 3 of 8 fights** (21:05:31,
  21:26:21, 22:22:22#1). The watcher's "a swoop in 4 / 4" was chance.
- Later decisions at x 1008: slide 9 of 53 (solo 7 / 36, allies 2 / 17).
  All: **12 of 61 = 0.197**. The fighter's place at the decision does not
  tell them apart (slides with it at x 476..2247, y 165..864).
  -> `EgyArena.SLIDE_CHANCE` 12/61 for every decision at 1008 (was 7/27
  after a forced first swoop).

## 4. Swoops (MEASURED, 90)

- 6.90..6.95 s from the order to the last step; 134..138 streamed steps
  recorded (138 sent, a few lost).
- Time-aligned against `SWOOP_LEFT` / `SWOOP_RIGHT` (the tables start 50 ms
  after the order, as the game plays them): mean error 0.33 / 0.35 px, worst
  point ~1 px. **The tables are right.** (One outlier: the crash cut a swoop.)
- Ends: leftward dx -473..-477 (table -473.5), rightward +463..+467
  (+463.7).
- Poses: 3 one tick before the order (-0.05), 2 at +3.06..3.12 (q50 3.08;
  game 3.07), 3 at +5.96..6.02 (q50 6.00; game 5.97).
- After: leftward, the hover's first bob 0.200..0.230 s after the last step
  (game 0.205); rightward, a settle 0.150..0.182 s after it (0.155), the hover
  0.150..0.210 s after the settle (0.155).
- Height change per swoop (88): -7.5..+2.0, q50 -3.0 -- the watcher's 45
  (mean -3.1) agree; the game now draws from all 133.

## 5. Slides (MEASURED, 10 whole ones)

Out: A (1008 -> 570.5, SLIDE_A_MS) 3.32 s, B (570.5 -> 133, SLIDE_B_MS) on the
next tick; 3.12..3.14 s at 133; back: A then B; the next hover's first bob
3.15..3.20 s after the ship is home. As the game (the zero settle at 1008 is
not decoded but the timing matches). Two slides were cut by the crash (the
ship sank where it was: ruins at x 428 and 246.5).

## 6. Turrets (MEASURED, 105 turrets, 6533 shots)

- Layouts: left 2..4 (x -32, y 152 + i*120/n), top 3..7 (y -40, x 160 +
  i*924/n), bottom 3..7 (y 256, x 925*(i+1)/n) -- every turret on the game's
  formulas. Counts per fight L/T/B: 4/3/7, 3/3/3, 3/4/3, 3/4/3, 2/7/5, 3/5/7,
  4/3/7, 2/6/7, 3/3/7.
- One weapon per turret (0 mixed). Left csbullet 12 / scatter 15; top
  csbullet 22 / missile 16; bottom csbullet 19 / missile 30 (~50 / 50).
- Salvo to salvo (to the tick): csbullet 4.10 43, 4.15 359, 4.20 76 -> mean
  **4.1535**; scatter 7.10 26, 7.15 168, 7.20 64, 7.25 1 -> **7.1577**;
  missile 9.60 23, 9.65 134, 9.70 40 -> **9.6543**. The game's 4.15 / 7.15 /
  9.66 drifted up to 0.3 s over a long fight; now the means.
- First salvos after the entry fall on the game's clocks: csbullet 12.07,
  12.10, 16.22, 16.23, 20.37..20.44, 24.50 (= 3.785 + k*4.15); scatter 14.58,
  14.60, 21.72..21.73, 28.89, 28.93 (0.26 + k*7.15); missile 16.07, 16.10,
  25.72..25.78 (6.40 + k*9.66). None before 12 s (the 9.8 s gate).
- The wake rule (first shot = the first salvo of its weapon once the fighter
  is within R of the turret's centre, after entry + 9.8 s), solo: R 500 fits
  74 of 81 (6 a salvo later, 1 without coming near); 450 and 550 fit 72.

## 7. Bays (MEASURED, 1460 spawncovers)

- The opening wave: 2.65..2.69, 2.76..2.81, 2.92..2.96 s after the first bob
  that follows the entry (8 fights; game 2.686 / 2.79 / 2.94).
- Each bay's next spawn 4.0..7.1 s later, flat (1295 intervals; q10 4.30,
  q50 5.63, q90 6.90); 54 shorter ones and a few long silences (the entity
  limit).
- The enemy appears 0.50..0.53 s after its spawncover (q10 0.495).
- Pool (1346 matched): missiler 151, rpg 151, shredder 147, commando 146,
  bomb rover 136, engineer 127, shredderE 121, gunman 118, shotgunner 115,
  eloader 68, scavengerloader 66 -- ten kinds ~10 % each (the mechs half each).
  With the watcher's 681: 2027 (`SPAWN_POOL`).

## 8. The crash (MEASURED, 8)

Sinks straight down at 34.6..37.05 px/s (q50 36.8; game 37.1 -- the slow one
is a crash mid-move) until its top is at y 464 (8 / 8); the ruin (facing 180)
takes its place wherever it was: x 1008 (3), 532..534 (3), 428 and 246.5
(mid-slide), 615 (mid-swoop, y 481.5).

## 9. The entity limit, re-measured (`egy_sh_limit.py`; USER-REPORTED "enemy spawning rates ... seem a little low")

The capture sees the whole boss room (2 of 888 counted enemies were first
seen mid-life), so the alive count is complete. Spawns per minute in the six
solo fights: 20.5 (21:05, alive q50 52), 60.7, 40.6, 46.2, 46.8, 49.1 (21:45,
alive q50 80, max 141).

Acceptance of a bay's timer (a gap up to 7.2 s = one accepted attempt; a
longer one = round(gap / 5.55 s) attempts, the last accepted), 1082 attempts,
enemies counted like `alive_scavengers()`:

| alive | 25..29 | 30..34 | 35..39 | 40..44 | 45..49 | 50..54 | 55..59 | 60..64 | 65..69 | 70+ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| attempts | 101 | 97 | 129 | 92 | 106 | 135 | 27 | 17 | 7 | 89 |
| accepted | 0.98 | 0.95 | 0.91 | 0.68 | 0.53 | 0.32 | 0.67 | 0.71 | 0.86 | 1.00 |

Per fight it is uneven: 21:05 accepted 28 / 72 at 40..49 and 16 / 89 at
50..59 (the run the old curve came from, with 21:34); 21:45 accepted every
attempt up to 149 alive (all of them on the floor and active); the others
lie between. Without 21:45 the 50..54 bin is 0.29 and 55..64 ~0.58.
When a bay that had gone quiet spawned again, the last death was within 1 s
in 26 of 41 cases -- as if a full room holds a bay until someone dies.

The game's curve (from the first two runs: 0.63 / 0.28 / 0.16 at 40..44 /
45..49 / 50+, held) throttled a full room several times harder than the
fights -> `SPAWN_ACCEPT` now the table above to 60..64, held.
UNRESOLVED: what the limit really counts (one fight had none at 141 alive).
A solo fight held at the limit -- let the room fill past 60..80 without
killing for a few minutes, then kill a few at a time -- would show when the
bays go quiet and whether deaths release them.

### 9b. With the 17:42 fight (seven solo fights) -- what the limit is not

The 17:42 fight (solo, 219 s) spawned 141 times in 2.5 min with up to 117
alive and never a quiet bay; with 21:45 that makes two free fights of seven,
five throttled at ~35..60 alive. Tested, and none separates the silences
from the spawns across fights: enemies alive; all server objects (free
fights spawned at 200..297, throttled ones went quiet at 141..219);
own-2 objects; projectiles; enemies within 400..1500 px of the fighter;
enemies within 300..900 px of the bay's spawn spot (free fights spawned with
92..126 within 600..900); a body in the bay (bays spawned occupied 363
times; 34 of 41 silences ended with the bay empty); a bay's own living
spawns (throttled bays spawned with up to 17, free ones 37). The room
headers (world 2 or 3, gdv 1) do not split them either: 21:45 (free) and
21:36 (throttled) were nine minutes apart on world 2. Best guess, untestable
here: a budget shared by the whole server (other rooms, other players).

### 9c. The 21:45 fight held at the limit -- the cap, and kills at it (2026-09-30)

USER: "I recorded data reaching the entity limit. Observe the data to implement
the entity limit and what happens if u kill enemies after reaching the entity
limit" (the 21:45 capture, `egy_ai_preboss_20260927_214538`, a boss room).

- 25..211 s: five bays at their own 4.0..7.1 s timers, ~1 spawn a second, the
  fighter killing nothing from 85 s: 13 -> 131 alive (no throttle at all).
- From ~133 alive the bays went quiet one at a time and for good: bay -370 after
  214.3 s, 170 after 215.7, -190 after 224.7, -10 after 251.2 (the 5th, 350,
  kept its rhythm to the end). Alive crept 132 -> 141..142 and held there: at
  140..142 a spawn came only once a death had made room, on that bay's own next
  timer 2.6..8.9 s after the death -- never at once. The room never held more
  than 142 -> `EgyArena.ENTITY_CAP` = 142: a bay due at the cap (spawns in flight
  counted) is refused and waits for its next timer (`tools/egy_entity_cap_probe`).
- Why the four bays stopped is UNRESOLVED. Not separated: enemies alive (spawns
  at 132..142, missed attempts at 132..142), all objects (spawns at 222..313,
  missed attempts' windows 237..300), crowding at the bay (quiet bays had 0..35
  within 900 px at times, active ones spawned with 100+), a bay's own living
  spawns (25..31 when the four stopped, 39 for the active one, and their deaths
  did not release them), spawn types. They stopped during a slide left
  (208..226 s) and after a swoop (244..250 s), but earlier maneuvers stopped
  none. Generators: in the four watcher fights (which do record them) bays kept
  spawning 3..36 times after the generator beside them died, and all five ran
  to the fifth kill -- a generator kill does not close its bay.

### 9d. The throttle is the bays', one at a time: a bay sleeps until its own enemy dies (2026-10-01)

USER: "Investigate the spawn rates ... here is some more data, particularly
one where the player overspawns. some players complained that too few enemies
were spawning" (the 21:45 capture again; byte-identical to the repo's copy).
All nine fights (`egy_sh_spawnrate.py --sleep --model`); every enemy matched
to the spawncover it came out of (0.3..1.0 s after it, within 100 px; 1369 of
the 1381 after the opening wave), i.e. to its bay; a bay's gap longer than its
7.1 s timer is a *sleep*. The bays stop at the fifth generator kill (the
crash's sink starts one tick later); gaps cut by it are left out.

- **One bay at a time (MEASURED).** In 21:05 bay 2 spawned on its timer 15
  times in a row (89..172 s) while the other four spawned 6 times in ~60
  timers; bays 4 and 3 restarted at 319.7 and 339.9 s at their normal rhythm
  with nothing in the room changed in the 12 s before (no death, no spawn, 52
  alive). Over 60 bay-windows of six timers in which the room spawned at
  20..75 % of full: 32 % of bays spawned 0..1 times and 32 % 5+ times, against
  18 % and 17 % if all five had slowed alike. A room-wide budget drawn per
  timer cannot do this; the old curve (`SPAWN_ACCEPT`) was one.
- **A sleeping bay wakes when one of its OWN enemies dies (MEASURED).** Of 77
  sleeps: 28 ended within 1.5 s of the bay's first own death in the sleep, 7
  of a later own death, 5 with only another bay's enemy dying in the 2 s
  before, 12 with no death near, 25 lasted to the fifth generator. Lag from
  the waking death to the spawn: q10 0.10, q50 0.48, q90 0.80 s
  (`BAY_WAKE_LAG` 0..0.85). Of every own death while asleep, 59 % (45 of 76)
  were followed by the bay's spawn within 1 s (`BAY_WAKE_CHANCE` 0.6). Bomb
  rovers' deaths wake too. The woken bay's spawn is a fresh draw (5 of 36 the
  dead enemy's kind; chance 0.10) -- not a replacement. Wakes with no own
  death: 17 in 2360 s of bays asleep, one per 139 s (`BAY_WAKE_ALONE`).
  (EGY_BOSS_MEASURED's watcher note already had 6 of 10 silences ending
  0.1..0.8 s after one of the bay's own enemies died.)
- **An awake bay hurries now and then (MEASURED).** Own deaths early in the
  bay's timer (< 4.0 s since its spawn) were followed by its spawn within 1 s
  9 % of the time solo (326), 19 % with allies (262), against 4 % its timer
  alone would give; every gap shorter than the timer (< 3.95 s) followed an
  own death in the second before (solo 15 of 15, allies 33 of 39)
  (`BAY_HURRY_CHANCE` 0.05, solo).
- **What puts a bay to sleep: a per-fight onset (MEASURED, cause
  UNRESOLVED).** Below the fewest alive at any sleep in the fight no bay
  slept; from it on 0.02..0.27 of the timers did (pooled 77 / 469 = 0.16,
  `BAY_SLEEP_CHANCE`):

  | fight | onset (alive) | timers above it | slept |
  | --- | --- | --- | --- |
  | 21:05 solo | 41 | 51 | 0.27 |
  | 21:26 allies | 38 | 40 | 0.10 |
  | 21:34 solo | 35 | 47 | 0.02 |
  | 21:40 allies | 32 | 56 | 0.14 |
  | 22:22#1 solo | 42 | 54 | 0.24 |
  | 17:42 solo | **108** | 16 | 0.25 |
  | 21:36 solo | 28 | 96 | 0.19 |
  | 21:29#1 solo | 29 | 82 | 0.13 |
  | 21:45#1 solo | **131** | 27 | 0.15 |

  The two free fights are the same rule with a high onset (21:45's "cap"
  stretch: four bays asleep from 131..141 alive, the fifth awake and filling
  each death's gap on its timer; its one own death at 141 alive did not wake
  bay 0 -- at the cap a wake is spent). Not separating the onsets: the
  player's max hp (94..120), class markers (size, anims), kills in the first
  60 s (7..49), where the player spent the fight, the ship's parts, enemy hp
  (no party scaling: shredders 1000, gunmen 750 everywhere), the world.
  A bay's own living count does not either (a timer slept 5..23 % of the
  time at 6..10 own alive; throttled bays spawned with up to 20 own alive). Lead for a capture: the watcher runs saw
  every bay resume when two more players joined (EGY_BOSS_MEASURED) -- the
  onset may count players the solo captures do not show (others in the
  instance?).
- **The model against the fights (closed loop, `--model`)**: each fight's
  recorded kills replayed, each taking a random living enemy; spawns after
  the opening wave (recorded / the old curve / the bays' sleep with the
  fight's own onset / the cap alone): 21:05 106 / 191 / 158 / 191; 21:26 216 /
  193 / 198 / 204; 21:34 113 / 100 / 99 / 111; 21:40 252 / 235 / 230 / 274;
  22:22#1 104 / 102 / 117 / 156; 17:42 126 / 89 / 126 / 132; 21:36 150 / 151 /
  143 / 191; 21:29#1 129 / 120 / 113 / 164; 21:45#1 185 / 163 / 181 / 181; all
  1381 / 1344 / 1363 / 1605. The old curve throttled every fight like the
  throttled ones and never let a room fill like 17:42 and 21:45.
- **Synthetic players** (4 min, k kills a minute when anything is alive, 120
  runs, the onset drawn from the nine): spawns a minute / mean alive, old
  curve -> bays' sleep: k 5: 36.2 / 79 -> 26.9 / 70; k 10: 36.4 / 68 -> 32.9
  / 69; k 20: 32.8 / 47 -> 40.0 / 59; k 30: 38.4 / 39 -> 44.0 / 46; k 40:
  46.3 / 32 -> 48.4 / 35. A player who keeps killing now meets more enemies
  (a death no longer waits on a random timer to be refilled); one who lets the
  room fill meets fewer in a throttled fight (its bays sleep through it, like
  21:05) and a full room in a free one.
- **Game (DERIVED from the above)**: `EgyArena.BAY_SLEEP_ONSETS` (drawn per
  fight), `BAY_SLEEP_CHANCE`, `BAY_WAKE_CHANCE`, `BAY_WAKE_LAG`,
  `BAY_WAKE_ALONE`, `BAY_HURRY_CHANCE`; `SPAWN_ACCEPT` is gone.
  `EgyFight._step_bays` / `_step_sleeping_bay` / `bay_enemy_died`; each bay's
  enemy carries `EgyEnemy.bay`. A due bay at `ENTITY_CAP` is refused and
  keeps its timer (9c); below it, from the onset on, it may sleep.
  `tools/egy_bay_sleep_probe` checks the rule with the chances pinned.

### 9e. Kills in bursts, and how the bays answer (2026-10-20, `egy_sh_kill_bursts.py`)

USER (2026-10-20): "I believe there is a run in the data were many enemies
were killed at once. See how this affected spawns."

- **The 21:45 fight's 100 kills in one second** (37 in 0.2 s, 256.1 s after
  the first bob) came 2.9 s after the fifth generator kill (253.2 s), as the
  ship went down (its ruin at 258.1 s): alive 140 -> 38 in 1.5 s, 0 by 20 s.
  The Dropship's crew dies with it; the bays had already stopped, so it says
  nothing about spawning. Four more fights' busiest second is the same end.
- **Mid-fight bursts** (20 of 8..26 kills in 1 s, 9 fights): no refill. An
  awake bay's next spawn came within 1 s of the burst 15 times of 82 -- the
  share its own 4.0..7.1 s timer gives anyway -- and later the rest; a
  sleeping bay woke within 1 s 7 times of 14 (its own enemies among the dead:
  `BAY_WAKE_CHANCE` per own death).
- **Quick repeats** (not in the game's bays): 11 times a bay spawned two or
  three enemies 0.10..0.21 s apart after the opening wave (9 pairs, 2
  triples, ~1 in 130 spawns), and 10 of the 11 followed one to five of its
  own enemies' deaths in the 1.5 s before (one bay lost 5 and spawned at
  +0.5, +0.6, +0.7 s). The spacing is the opening wave's own (0.10 / 0.15 s).
  `BAY_HURRY_CHANCE` brings one timer forward per own death -- one spawn at
  most. UNRESOLVED: what queues the extra ones.
- **The amounts are not random**: a spawncover makes exactly one enemy (1369
  of 1381 after the opening wave matched one; the 12 others none), the
  opening wave is always 15 -- three batches of five, one a bay, each batch
  on a single tick. What is random: each bay's 4.0..7.1 s timer, the variant
  (`SPAWN_POOL`), the fight's sleep onset and the sleeps and wakes.

### 9f. A spawn's start: out on its ledge or 25 px above it, then a stand (2026-10-20, `egy_sh_spawn_start.py`)

USER-REPORTED (2026-10-20): "in the start of the fights in the godot, many
enemies spawn at the same time, while in the real game they spawn slightly
one after the other".

- The opening wave appears the same in both: all nine fights' batches have
  their five covers on one tick (e.g. 2662 / 2771 / 2916 ms after the first
  bob) and their five enemies on one tick 0.50..0.52 s later; the game's
  `EgyFight` runs 2.686 / 2.786 / 2.936 -> enemies +0.50 (run headless in the
  game scene, 2026-10-20).
- What staggers them is the start: every spawn's first pose row is the air
  pose (1476 of 1476). Its cover's feet are 25 px above the ledge under the
  bay (ship frame: -169 vs -144 under the low bays, -249 vs -224 under the
  high ones); 679 of 1272 are already standing on the ledge at their first
  row (landing row ~0.1 s later: q10 0.097, q25 0.10), the rest fall the 25 px
  (~0.35 s) -- on the ledge 86 % with the ship rising (285 of 330), 47 %
  level (246 of 519), 35 % sinking (148 of 423).
- Then it **stands** before its first move, by kind (landed within 0.4 s):
  gun lizards move straight off the landing 79 of 634, else stand q10 0.10 /
  q25 0.20 / q50 0.35 / q75 0.50 / q90 0.63 s (551); shredders 100 of 258,
  else q50 0.16 (157); engineers 51 of 116, else q50 0.15 (63); mechs 93 of
  128, else q50 0.20 (35); rovers never, 0.25..0.30 s (117). No attack in it
  (0 of 923); not by the target's distance (gun lizards near q50 0.36, far
  0.40). A shredder's first move after a stand is a walk -- its step (156 of
  157); straight off the landing it mostly runs (64 of 100).
- Ours appeared at the cover's feet every time, fell 25 px and walked off the
  landing at 0.28..0.33 s, all five together. **Game (2026-10-20)**:
  `EgyArena.SPAWN_ABOVE_LEDGE` / `SPAWN_ON_LEDGE` / `SPAWN_SHIP_STILL`
  (`EgyFight._step_ghosts`), `EgyEnemy.from_bay` (the air pose from its first
  frame, its machine out of idle), `SPAWN_STAND` (drawn on landing, counted
  every frame; no attack before the first move; a shredder that stood steps
  first), the fall straight down. `tools/egy_spawn_start_probe` runs the game
  scene 150 s: the batches, the air pose, the ledge share and the gun
  lizards' stand against the recordings (2026-10-20: gun lizards' stand q50
  0.37 s, first move q50 0.50 s after appearing; recorded 0.35 / 0.50..0.57).
  A mech's first move also depends on its ledge: its walk stops at a ledge's
  end (`_blocked`), so ours moved straight off less often (~50 %, 28) than the
  recorded 73 %.

## 10. "The ship is dropping too soon" (USER-REPORTED 2026-09-28) -- the recorded timing

USER: "the ship is dropping too soon. It always drops right away in the
godot which is totally wrong." Every capture recorded from before the entry
(9 fights; seconds; the entry's legs end, the ship at its fully-out x 1008,
15.22 s after its order):

| fight | order -> first bob | first maneuver (after the order) | after the ship stopped | first wave (after it stopped) | first swoop (after the order) |
| --- | --- | --- | --- | --- | --- |
| boss 21:05:31 | 15.36 | slide 18.63 | 3.41 | 2.83 | 90.01 |
| boss 21:26:21 | 15.34 | slide 18.62 | 3.40 | 2.79 | 54.25 |
| boss 21:34:50 | 15.36 | swoop 18.75 | 3.52 | 2.80 | 18.75 |
| boss 21:40:34 | 15.36 | swoop 18.76 | 3.54 | 2.82 | 18.76 |
| preboss 22:22:22#1 | 15.36 | slide 18.59 | 3.37 | 2.83 | 54.11 |
| boss 17:42:24 | 15.37 | swoop 18.74 | 3.52 | 2.81 | 18.74 |
| boss 21:36:42 | 15.36 | swoop 18.64 | 3.42 | 2.82 | 18.64 |
| preboss 21:29:12#1 | 15.37 | swoop 18.68 | 3.46 | 2.80 | 18.68 |
| preboss 21:45:38#1 | 15.35 | swoop 18.68 | 3.45 | 2.79 | 18.68 |

The first maneuver starts 3.4..3.5 s after the ship stops, after 3 bobs, in
9 of 9 (the watcher's 4 agree: 18.62..18.70); the opening wave (15 spawns, 3
batches from all 5 bays) 2.8 s after it stops. The first SWOOP -- the ship
coming down -- is that maneuver in 6 of 9; in the other 3 the ship slid out
first and swooped 54..90 s after its order. `egy_verify`'s schedule check
puts the game's first swoop step at +18.667 and its first wave at the same
2.686 / 2.79 / 2.94 s after the first bob: the full fight matches.

`/rapid` (USER-STATED 2026-09-27: "the ship in its fully out position")
starts every round at the entry's first bob (`EgyFight._begin_rapid_round`),
so each round's first maneuver comes 3.4 s in and its opening wave 2.7 s in
-- the 15 s entry a real fight has before them is skipped.
USER (2026-09-28): "I may just be seeing things just comapre to the data." ->
compared: the game's schedule is the recorded one (first maneuver 3.4 s
after the ship stops, the opening wave 2.7..2.9 s after it; the game's
slide at +18.565 and first swoop step at +18.715 after the order against
the recorded 18.59..18.63 and 18.64..18.76). Nothing changed.

## 11. "The gens take a little longer to open in game" (USER-REPORTED 2026-09-28)

The captures cannot time a generator: no rows for weakspots or panels besides
their `sp` and the end-of-fight `go` (all 7 boss captures; no `dm` rows
either), and the fighter's stops on a panel box are short (37 of 102
overlaps last 150 ms or more, q50 268 ms) with no animation that marks the
press. What they do measure is the round trip a press rides:
- every enemy decision follows the fighter's track ~275 ms back on the
  server-world clock `t` (missiles, lizards; EGY_LIZARD_BEHAVIOUR.md 2);
- the fighter's own clock `mt` runs ahead of that shown server world by q10
  97 / q50 124 / q90 166 ms (116258 `pl` rows; `targetBuffer` 150..153 ms);
- so the server acts on the fighter's state ~151 ms after the fighter's own
  moment, and the fighter sees the server's reply ~275 ms after acting.
(A health pickup is no measure of it: the heal lands on the same frame as the
touch, q50 0 ms of 32 -- the fighter's own world handles pickups.)
The watcher's 50 ms (panel off -> weakspot open) and 0.925 s (open -> armed)
are server-side. As the player sees them the whole sequence starts ~0.275 s
after the press: open at 0.325 s, armed at 1.25 s. The game had open at 0.05
and armed at 0.975 -> `EgyArena.PANEL_USE_LATENCY` 0.275 (a panel that went
off in the meantime ignores the press, as the server would). The opening clip
itself is right: `hulk.weakspotopen` param 55 (990 ms) fades the shield
(0..528 ms) and slides the doors apart (528..924 ms).

USER-REPORTED (2026-10-03): "the generator opens wayy too fast compared to the
real game ... It should take longer to start opening", then USER-STATED "I
think it takes 1 second to open", then (2026-10-05) "let's try .75 seconds":
`PANEL_USE_LATENCY` 0.70 -- the panel goes off 0.70 s after the press and the
weakspot opens 50 ms later, 0.75 s after it (armed at 1.675 s). The client
applies the press at once (DECOMPILED `PlayerCharacter::hitInteract`); the rest
is the server's, which the captures cannot time (above).

## 12. Explosions and generators (USER-REPORTED 2026-10-03)

"Explosions of all types do not interact well with gens, sometimes they deal
no damage and sometimes they deal way too much." Every player explosion was
fired at an armed generator and at a plain 48 x 48 hurt box in the same place
(`game/tools/egy_generator_blast_probe.tscn`: explosive Soidal and Bombard
shots, the Kyeser, trisected, Swarmer and Locust, Quaestor plinks, the Frag,
proxies, trisected proxies, Forceful Blast, Fireform, Blast; from beside, above
and below, launched touching it, the generator moving into them): 26 of 26 hit
it exactly as often as the open box. The fault was the Dropship's: `EgyShip.step`
puts a moving generator's solid body where it now is at once (so riders and
shots meet it this frame) but left its hurt box to Godot's end-of-frame
transform pass. A rocket or plink stopped by the body then touched the stale
hurt box too, for two direct hits (a Quaestor plink landed 3 hits in a running
fight), and a burst or touch could miss where the generator had moved.
`Weakspot.sync_hurtbox()` moves the hurt box with the body; `egy_verify`
checks that both sit together the frame the ship moves. In a running fight
no explosion now hits a generator more often than alone; the shortfalls left
are swoops carrying it out from under a slow shot, as they would anywhere.

## 13. Inside a generator when it turns solid (USER-STATED 2026-10-05)

"If a shell is inside the generator when it opens, they should simply clip
inside of it instead of being teleported out, although they can obviously not
go back in once they clip out of it." A closed generator is passable, so a
player can stand in it; when it arms (solid, layer 1) Godot pushed the player
out at once. `Weakspot._start_clipping` gives every player whose box overlaps
the generator then a collision exception with it, and `_step_clipping` (each
fight step, before the player moves) removes it once the player's box is clear
(a touching edge is clear). `Player._has_standing_clearance` ignores bodies it
is excepted from, so a crouched player inside can stand. Quaestor plinks never
start inside an armed generator: from inside one they start past the face the
swing faces, otherwise at the face toward the player
(`IroncladKit._out_of_generators`; USER-REPORTED "plinks ... shouldn't explode
inside of the generator ... the plinks should spawn outside"). Checked by
`game/tools/egy_generator_clip_probe.tscn` (16: Wildfire and Ironclad clip out
and are walled again; six swings beside, jumping and inside).

