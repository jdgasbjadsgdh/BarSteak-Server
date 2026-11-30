# EGY Dropship — behaviour spec (for implementers)

`hulk.dropship`, the Elite Graveyard boss: a 1325 x 400 ship (facing 180,
prow left) that flies a fixed program over the room, carries 22 one-way
ledges, five spawn bays, five generators with access panels and 8..18
turrets, and crashes when its fifth generator dies.

Sources: the watcher recordings (4 fights; EGY_BOSS_MEASURED.md "The Dropship",
"Parts riding the ship", "Spawns and population") and the egy_ai captures (9
fights; EGY_SHIP_NOTES.md, `research/tools/egy_analysis/egy_sh_*.py`), which
re-measured every part of the program they record and changed four things
(marked NEW). Labels: MEASURED, DERIVED, USER-STATED, UNRESOLVED.

Units: the game's px (capture + (304, 640)); the ship's position is its
top-left; server ticks of 50 ms.

---

## 1. The program is a state machine

Like every StarBreak enemy (the devlog: Lua state machines that sleep a set
time), the ship runs one program at a time and each ends in a timed hand-off
to the next. In the game this is `EgyFight`'s schedule (`_at(t, next)` = sleep
until t, then enter next) and `EgyShip._program` names the state.

```
OPENING --(last opening mech dies + 1 tick)--> ENTRY (15.222 s, 10 legs)
ENTRY --(15.34 s after it began)--> HOVER(3 bobs)
HOVER(n) --(n bobs, 1.075 s apart; one period after the last)--> DECIDE
DECIDE at x 1008: SLIDE with 12/61, else SWOOP (leftward)
DECIDE at x 532:  SWOOP (rightward)
SWOOP left  --(0.205 s after its last step)--> HOVER(10)
SWOOP right --(0.155 s)--> SETTLE --(0.155 s)--> HOVER(10)
SLIDE: out A -> out B -> 3.12 s at 133 -> back A -> back B -> 3.08 s -> zero SETTLE -> 0.104 s -> HOVER(10)
any --(fifth generator killed + 1 tick)--> CRASH (sink to y 464) -> RUIN
```

| state | what it does (MEASURED) | re-checked on the 9 captures |
| --- | --- | --- |
| ENTRY | from (2608, 320): 10 legs of -160 px, 3679, 2496, 1889, 1519, 1271, 1092, 957, 852, 768, 699 ms (15.222 s) | identical 8 / 8 |
| HOVER | bobs: 2 legs of 500 ms to +-dy and back, dy uniform -7.5..+7.5 in 0.5 px (0 included), a bob every 1.075 s; 3 bobs after the entry, 10 after anything else | 958 bobs; 1.074 s; 31 values; 3 (8 / 8) and 10 |
| DECIDE | one bob period after the last bob: a slide starts on that tick, a swoop's first streamed step 0.10 s later | slides 1.06..1.10 s, swoops 1.16..1.22 s after the last bob |
| **choice (NEW)** | at x 1008: **slide 12 / 61 (0.197), the first maneuver after the entry too** (3 of 8 fights opened with a slide); else a leftward swoop. At x 532: always the rightward swoop | 61 decisions; no link to where the player is |
| SWOOP | server-streamed curve, 138 steps of 50 ms (6.85 s), replayed from `SWOOP_LEFT` / `SWOOP_RIGHT` (1008 -> 534.5; 532 -> ~996); pose 3 one tick before, 2 at +3.07, 3 at +5.97; the hover height after it changes by one of 133 recorded values (-7.5..+2.1, mean -3) | the tables fit 90 swoops to 0.3 px (worst ~1); poses +3.08 / +6.00 |
| SETTLE | 10 equal legs to x 1008, each `SETTLE_MS_PER_PX[i]` ms per px of the distance | as built |
| SLIDE | out: A 1008 -> 570.5 (`SLIDE_A_MS`, 3.32 s), B 570.5 -> 133 (`SLIDE_B_MS`) on the next tick; 3.12 s at 133; back: A then B; 3.08 s at 1008; a zero settle; the hover 0.104 s later. y unchanged | 10 slides; 3.12..3.14 s far; first bob 3.15..3.20 s after home |
| CRASH | one tick after the fifth generator kill: moves cleared, blocktype 2, z 61, shake 10, sinks at 37.1 px/s until its top is at y 464, `interact` re-played every ~0.51 s, 3..5 `hulk.bossx` a tick over the hull; then `hulk.dropshipruin` (facing 180) at the same x, and the lobby portal at (1088, 784) | 8 crashes; y 464 (8 / 8); wherever it was, mid-slide included |

## 2. Ledges (MEASURED, watcher; not in the captures)

22 one-way `hulk.bossledgeshorttelegraph` 100 x 16 in four rows (y 48, 96,
176, 256 from the ship's top), drawn from the entry's first tick, extended
13.73 s into the entry; each change plays the new vid's 1782 ms `interact`
and collision follows only when it ends. Every generator kill retracts all 22
one tick later; they re-extend 6.80 s after. On the tick each slide's B
program starts (out and back) two rows retract: C+D 7, B+C 3, B+D 1; row A
never. They carry riders exactly (static bodies handed the ship's transform).

## 3. Generators and panels (MEASURED, watcher; not in the captures)

Five `hulk.weakspotclosed` 48 x 48 with paired `hulk.accesspaneloff` 32 x 8.
The first panel lights 20.37 s after the entry's first tick, then a random
panel every 15.12 s; a kill turns the lit panel off and restarts the 15.12 s.
A lit panel is usable 0.50..0.55 s after lighting (USER-STATED: not while the
player shoots or spins, and only with the player's hitbox on it); its weakspot
opens 50 ms later, is a target 0.91..0.94 s after opening (2000 hp, damage
kept across openings), closes 3.92..3.97 s after opening.

Those times are the server's, from the panel going off. DERIVED
(USER-REPORTED 2026-09-28, "the gens also take a little longer to open in
game"): the press reaches the server late and its result comes back late --
the same 275 ms every enemy sees the player late by (the player's own clock
runs a median 124 ms ahead of the server world it is shown). As the player
sees it: the panel goes off 0.275 s after the press, the weakspot starts
opening 0.325 s after it and is a target 1.25 s after it
(`EgyArena.PANEL_USE_LATENCY`; EGY_SHIP_NOTES.md 11). The opening clip
(`hulk.weakspotopen`, param 55, 990 ms) fades the shield over 0..0.53 s and
slides the doors apart until 0.92 s -- the arming time.

## 4. Turrets (MEASURED; re-checked on the captures)

- Layout: left column x -32, 2..4 turrets at y 152 + i*120/n; top row y -40,
  3..7 at x 160 + i*924/n; bottom row y 256, 3..7 at x 925*(i+1)/n (every
  one of 105 captured turrets on these). USER-STATED `/set turrets L T B` and
  `/set seeking N`.
- One weapon each for the fight (105 / 105): left `csbullet` / `scattershot`,
  top and bottom `csbullet` / `bossmissile`, ~50 / 50.
- Ship-wide salvo clocks from the entry's first tick: csbullet +3.785 then
  every **4.154 s (NEW; was 4.15)**, scatter +0.26 / **7.158 (was 7.15)**,
  missile +6.40 / **9.654 (was 9.66)** -- the means of 934 captured
  salvo-to-salvo gaps (each 4.10 / 4.15 / 4.20 s to the tick).
- A turret fires no salvo before entry + 9.8 s, then joins once the player
  first comes within 500 px of it and fires every salvo of its weapon at any
  range after (solo captures: 74 of 81 on the predicted salvo).
- A shot is made on the barrel with no damage and launched after 1.07 s
  (csbullet), 1.58 (scatter), 2.03 (missile); the turret does not turn while a
  shot charges; top / bottom turrets track at <= 5 degrees a tick; scatter = 6
  pellets at independent integer angles within +-23 degrees.

## 5. Bays and spawns (MEASURED; re-checked on the captures)

- Five `hulk.bossportal` 130 x 205; a spawn stands centred at bay y + 180.
- The opening wave: three batches of five (one per bay) 2.686, 2.79 and 2.94 s
  after the first bob that follows the entry (captures: 2.65..2.69, 2.76..2.81,
  2.92..2.96).
- Then each bay on its own timer, 4.0..7.1 s flat (1295 captured intervals).
- A spawn: `hulk.spawncover` (0.42 s) and a 0.51 s ghost riding the bay, then
  the enemy (captures: 0.50..0.53 s after the cover).
- **Pool (NEW counts)**: shredder 240, missiler 224, commando 219, rpg 205,
  engineer 195, bomb rover 195, shredderE 191, shotgunner 185, gunman 180,
  eloader 101, scavengerloader 92 (2027 spawns) -- ten kinds ~10 % each.
- **The entity limit is the bays', one at a time (NEW 2026-10-01,
  EGY_SHIP_NOTES.md 9d; replaces `SPAWN_ACCEPT`).** From the fight's onset on
  (the fewest alive at any sleep: 28, 29, 32, 35, 38, 41, 42, 108 or 131 in
  the nine fights, drawn per fight) a due bay falls asleep with 0.16 instead
  of spawning. Asleep it spawns nothing until one of its OWN enemies dies:
  then, with 0.6, it spawns 0..0.85 s later and keeps its timer again; it
  also wakes by itself once per 139 s. Another bay's death wakes nothing. An
  awake bay's own death brings its timer forward with 0.05. At `ENTITY_CAP`
  (142) a due bay is refused and keeps its timer, and a wake is spent.
  USER-REPORTED "too few enemies were spawning": the old curve refused any
  bay's timer at random from 40 alive in every fight; it fitted the throttled
  fights and never let a room fill like 17:42 and 21:45 (onsets 108, 131).
  UNRESOLVED what sets the onset.
- Bay spawns stop at the fifth kill; turrets fire until the wreck removes them.

## 6. What changed in the game on this branch

| # | before | now |
| --- | --- | --- |
| 1 | the first maneuver after the entry always a swoop; later slides 7/27 | every decision at 1008 slides with 12/61 (`EgyFight.slide_chance`; probes pin it) |
| 2 | salvo periods 4.15 / 7.15 / 9.66 | 4.154 / 7.158 / 9.654 |
| 3 | spawn pool of 681 | 2027 |
| 4 | 45 swoop height changes | 133 |
| 5 | entity limit 0.63 / 0.28 / 0.16 at 40..44 / 45..49 / 50+ | 0.67 / 0.52 / 0.31 / 0.63 / 0.71 at 40..44 .. 60..64 |
| 6 | a panel press opened its weakspot 50 ms later (armed 0.975 s after the press) | the press acts 0.275 s later: the weakspot opens 0.325 s and is armed 1.25 s after the press (USER-REPORTED "too fast") |
| 7 | the entity limit: any due bay refused at random by alive count (`SPAWN_ACCEPT`), every fight alike | a due bay sleeps (0.16) from the fight's onset on (drawn from nine measured, 28..131) until its own enemy's death wakes it (0.6, 0..0.85 s); USER-REPORTED "too few enemies" |

Unverified in-engine (no Godot in the session that made them): `egy_verify`
now pins its schedule check to swoops (`slide_chance = 0`) and adds a check
that a first maneuver can be a slide, decided 3 bobs after the first hover's
first bob; `egy_fight_shot` pins swoops for its timed shots.

## 7. Open (UNRESOLVED)

1. Ledge, panel and weakspot timings could not be re-checked (the captures
   hold no part state).
2. What sets a fight's sleep onset (28..42 in seven fights, 108 and 131 in
   two), and how it grows with players.
3. The one loader death without a berserker (EGY_BOSS_MEASURED).
