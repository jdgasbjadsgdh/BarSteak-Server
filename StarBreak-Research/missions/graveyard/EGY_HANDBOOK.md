# Elite Graveyard — everything we learned building it

Written 2026-10-05 as the single entry point to the Elite Graveyard (EGY)
recreation: what the fight is, how every part of it behaves, how we found
out, what went wrong on the way and why, and what is still open. It
consolidates the topic documents below and the session logs in
`RESUME_HERE.md`. Where this handbook and a topic document disagree, the
topic document (and then the code and the raw recordings) wins; fix this file.

| Topic document | What it holds in full |
| --- | --- |
| [EGY_BOSS_MEASURED.md](EGY_BOSS_MEASURED.md) | The fight end to end: room, opening, Dropship, parts, spawns, enemies, projectiles, drops, victory, sounds |
| [EGY_LIZARD_BEHAVIOUR.md](EGY_LIZARD_BEHAVIOUR.md) | The lizards' complete spec (attack tables, machines, every per-tick rate) and the fix log (§12) |
| [EGY_LIZARD_NOTES.md](EGY_LIZARD_NOTES.md) | The raw lizard research log, wrong turns included |
| [EGY_SHIP_BEHAVIOUR.md](EGY_SHIP_BEHAVIOUR.md), [EGY_SHIP_NOTES.md](EGY_SHIP_NOTES.md) | The Dropship's program, turrets, bays, the entity limit, generators (spec, then the running notes) |
| [EGY_DRONE_BEHAVIOUR.md](EGY_DRONE_BEHAVIOUR.md), [EGY_DRONE_NOTES.md](EGY_DRONE_NOTES.md) | The engineers' drones |
| [EGY_AI_CAPTURE.md](EGY_AI_CAPTURE.md) | The fighter-side capture plugin and its trials |
| [EGY_RECORDER.md](EGY_RECORDER.md), [EGY_TRIAL_FINDINGS.md](EGY_TRIAL_FINDINGS.md) | The first (watcher) recorder and its group-run trial, superseded |
| [CHAT_ADMIN_COMMANDS.md](CHAT_ADMIN_COMMANDS.md) | `/set turrets`, `/set seeking`, `/set shotgun`, `/rapid`, `/nohit` |
| [DAMAGE_NUMBER_CAPTURE.md](DAMAGE_NUMBER_CAPTURE.md) | Damage numbers (EGY uses them for every hit) |
| `research/tools/egy_analysis/README.md` | Every analysis script and what it answers |

**Labels** (used everywhere in the code comments and docs):
**MEASURED** read off the recordings, with the sample; **DERIVED** computed
from measured values by a stated rule; **DECOMPILED** read out of the
client (`mvmmoclient.exe.c`); **DEVLOG** StarBreak's own developer blog;
**USER-STATED** the user's description or decision, used where the data is
silent or where the user overrides it; **USER-REPORTED** a player/user bug
report; **UNRESOLVED** not settled -- name the capture that would settle it.

---

## 1. How we learned it (and the rules that came out of it)

### 1.1 The evidence, in order of authority

1. **The decompiled client** (`~/Downloads/mvmmoclient.exe.c`). If it defines
   a mechanic, implement it as written; captures only give the numbers. It
   holds everything client-side: input handling (`PlayerCharacter::doInput`,
   `tryJump`), actions (`ShieldBashAction`, `BoosterAction`), animation
   selection (`VidAnimData::getAnimIdForPose`), damage numbers
   (`WorldView::handleDamage`), the inventory key (`WorldClient::setInput(0)`).
   It does not hold the server's enemy AI.
2. **Fighter-side captures** (`egy_ai_capture.py`, from 2026-09-25): the
   soloer's own client records every server object, pose, facing, attack
   clip, movement order, creator id, hp change, drop, hit and heal on one
   clock (§1.2). **Tune AI, drops and spawns from SOLO captures only** (no
   ally in the room at any moment); an ally changes targets and counts.
3. **The watcher recordings** (`egy_recorder.py`, 2026-09-24): a Spark in the
   room recording textures, draw calls and every object. Superseded for
   behaviour (it saw the fighter 0.4..3.2 s late on a fitted clock and never
   received drops), still the source for the look and for the ship's part
   timings (ledges, panels, weakspots), which the fighter-side capture does
   not log.
4. **The devlog** ("Building Levels pt 1: Creating Enemies", saved at
   `references/crunchy_devlog_creating_enemies.md`): enemies are Lua finite
   state machines that sleep set times and wake in their next state; the
   Graveyard's dozen-plus Scavengers share three machines (melee, cover,
   patrolling); a Trooper won't turn hostile until it faces its target.
   The data bears every one of these out (fixed sleeps, the facing rule).
5. **The user** -- for what the data cannot show (art choices, practice
   modes, feel) and as the arbiter when they override a measurement. Their
   hunches about the data have been right more than once (§1.4).

### 1.2 The captures and how to read them

- Files: `egy_ai_<boss|preboss>_<time>.jsonl.gz` + `.summary.txt`, rows `sp`
  (spawn, with `cr` creator and `gt` create time), `st` (pose, face, hp,
  vid, attack clip `an`), `mv` (movement orders), `ps` (positions every
  50 ms), `go` (end, reason), `pl` (the fighter every 33 ms of its own
  clock), `hu`/`he`/`ag` (hurt/heal/ammo), `dm` (server damage), `net`.
- Positions are 1/512 px (mPixel); the room's frame is **world + (304, 640)**;
  2 client px = 1 logical px.
- **Traps** (handled by `egy_lz_lib.py`): one file can hold several rooms (the
  server clock `t` restarts; split at the reset; the header names only the
  first room); a crash leaves a truncated gzip (read with
  `zlib.decompressobj`, or skip -- `egy_ai_preboss_20260927_223118` is cut).
- Data sets: `research/egy_ai_20260926/`, `research/eGY/`,
  `research/egy_ai_logs/` -- all three removed from the tree in 452de500
  (2026-10-05); to re-run anything, `git checkout 452de500~1 -- research/eGY
  research/egy_ai_logs "research/egy_ai_20260926"`. Nine boss fights have
  been recorded fighter-side (six solo), plus 44 solo preboss rooms.
- Scripts: `research/tools/egy_analysis/` (README lists ~60, each naming the
  constant it produces). `egy_ai_report.py`'s `Capture` object is the
  standard loader (`.objs`, `.at(t)` = feet, `.poses`, `.face`, `.hp`,
  `.anims`, `attack_starts(o)`, `fighter.at(t)`).

### 1.3 What the server and client do with time (MEASURED; use everywhere)

- **The server thinks in 50 ms ticks.** Every enemy moves in ~50 ms `to`
  legs; a decision changes at most once a tick. In the game: `EgyFsm.THINK`
  0.05, each enemy on its own phase.
- **Animation runs in 66 ms frames.** Every clip is a whole number of frames;
  shots come out on a fixed frame, then on the next server tick.
- **Enemies see the player 275 ms late** -- lizards' aim (8.7 % errors vs
  16 % live), homing missiles' turns (99.3 % fit), mechs' wake and drill,
  eloaders' flame decisions, drones (150 ms to launch, ~250 ms to decide).
  `EgyFight.lizard_view` / `missile_target()` keep the player's path; nothing
  is seen in a fight's first 275 ms.
- **The server is ~275 ms from the player round trip**: the fighter's clock
  runs a median 124 ms ahead of the server world it is shown.
- **Feet** = bottom-centre; dy negative = target above; **level** |dy| < 40.

### 1.4 Lessons about measuring (each cost a wrong build)

- **A user report may be real behaviour.** Measure it in the solo captures
  first. "Lizards fall through the platforms" was the swoop jump falling back
  past the bottom row; "the lizards crouch and then they just don't go
  through" is real -- of 1537 ship crouches only 134 drop; 1393 of the 1415
  that hold 600 ms or more stand back up and run.
- **Check the classifier, not just the numbers.** `egy_ai_ship_riders.py`
  counted any lizard seen on a ledge for one 50 ms sample as a rider, and
  `LEDGE_DROP_RATE` came out 28x too high (0.074 -> 0.0026 /s). Require a
  sustained state (300 ms on a ledge) before counting a transition; look at
  individual tracks; a group that falls in one server tick is a scripted
  retract, not a choice.
- **Label at the first tick, not per sample.** Shredders "ran away" because
  per-sample labels read a run carried past the target as a run away;
  labelling each bout at its first tick gave 0..2 % instead of 26..30 %.
- **Per-tick chances can hide a rule.** Eloader flames looked like 0.1..4.3 %
  a tick; the real rule is deterministic (§4.6). When the user asks for "the
  underlying conditions", find the decision moment (here: a stand's start)
  and split by every state at it (facing, hurt, range).
- **The late view matters.** Live-position fits scatter; the 275 ms-late
  view snaps them tight (missile speed-up distance q50 193 / q90 209 px).
- **Watcher lag** made the first AI wrong (reach 288..314 px, attack rates
  0.17..0.30/s level); fighter-side data replaced it.
- **One capture's outlier is not a rule**: the first maneuver was "always a
  swoop" in 4 of 4 watcher fights; it is a slide in 3 of 8 fighter fights.
- **Group runs are not solo runs** (the trial's 45 peak alive was a group's).

---

## 2. The room

- **Getting there** (MEASURED from captures): the EGY portal in Eschaton at
  the top-centre of `ESCHATON_ONE_WAY_RECTS[59]` (1999.5, 1359), the shipped
  orange `base.ehulkportal` (a `MissionPortal`); the mission name "Elite
  Graveyard", the boss music `hulk_boss`. Items left on Eschaton's ground are
  gone once the player leaves; arriving gives the zone-portal invulnerability.
- **Geometry** (MEASURED): a 2368 x 880 wall box of eight `hulk.wall`
  objects, 16 px walls; the right wall's middle (y 304..752) is an invisible
  wall that never opens (the door is for the ship only). Spawn (293, 864) --
  the room's spawn object and the fighter's first row in every run.
- **Art** (MEASURED from draw calls; `egy_decor.gd`): the backdrop
  `hulk.wall1` (orphan sprite 36, 400 x 200) on a grid from (304, 40), full
  parallax, multiplied by a 0xE62B59F1 fill (blend MOD) -- that is what makes
  the grey art blue (`BACKDROP_FILL` (43, 89, 241)); the perimeter band is the
  hulk3 tile set's own 967 placements of nine pieces replayed in the client's
  draw order (a cycle-free merge of 90 frames; order matters, the pieces
  overlap), hanging 23..24 px outside the walls (`ART_BOUNDS` = walls + 24).
  The gate `hulk.bossgateclosed` (16, 566.5) 283 x 297.5, **facing 180**,
  z 61. Draw order: backdrop, z 61 (gate), the band, then everything at
  z <= 55 (the ship in front of the band; the crashed ship and its ruin at
  z 61 sink behind the floor band). The rejected first band
  (`hulk.bossledge` + sprite 47, the orange ship-platform texture) is gone.
- **Right wall** (USER-STATED): keep the approved mirrored `hulk.bwall`
  column, laid on the recorded door grid; its two middle pieces are the door.
  Recorded (MEASURED): the door slabs move on the entry tick over 6000 ms
  (upper to y 80, lower to y 752) and back 15.03 s later. Option kept:
  `RIGHT_WALL_MIRRORED` would switch to the recorded look.
- **The room runs only once the player has loaded in** (USER-STATED;
  `EgyFight.started`).

---

## 3. The fight's schedule

Like every StarBreak enemy the ship runs one program at a time, each ending
in a timed hand-off (`EgyFight` schedules; `EgyShip._program`). All MEASURED
(4 watcher + 9 fighter fights) unless marked.

```
OPENING --(last opening mech dies + 2 ticks)--> ENTRY (15.222 s)
ENTRY --(15.34 s)--> HOVER(3 bobs) --> DECIDE
DECIDE at x 1008: SLIDE 12/61, else SWOOP left;  at x 532: SWOOP right
SWOOP left --0.205 s--> HOVER(10);  SWOOP right --0.155--> SETTLE --0.155--> HOVER(10)
SLIDE: 1008->570.5->133, 3.12 s, back, 3.08 s, zero settle, 0.104 s, HOVER(10)
fifth generator killed --1 tick--> CRASH (sink to y 464) --> RUIN, victory portal
```

- **Opening**: 1..4 mechs on the slots 1504, 1024, 2144, 592 (nested fill
  order, MEASURED 4/4), 1..3 adjacent barrels from 1792 or 1856 (64 px
  slots). USER-STATED: the opening mechs are all the see-through
  `hulk.scavengerloader` (the recordings had eloaders too). Barrels: 32 x 48,
  break on any player hit, `hulk.barrelx` 48 x 48 player-owned blast (damage
  1000, 500 ms), neighbours 64 px away chain 100 ms later (the chain's exact
  timing is UNRESOLVED: the replays break two barrels 0.18..0.42 s early).
- **Entry**: from (2608, 320), ten -160 px legs of 3679, 2496, 1889, 1519,
  1271, 1092, 957, 852, 768, 699 ms (identical in every fight); ledges drawn
  from its first tick and extended 13.73 s in; the door opens on the entry
  tick.
- **Hover**: bobs of two 500 ms legs to dy and back, dy uniform -7.5..+7.5 in
  0.5 px steps (0 included), one every 1.075 s; three after the entry, ten
  after anything else.
- **Decide**: one bob period after the last bob; a slide starts on that tick,
  a swoop's first streamed step 0.10 s later. Slides only at x 1008, 12 / 61
  (the first maneuver too: 3 of 8 fights); the player's position does not
  matter.
- **Swoop**: server-streamed, 138 steps of 50 ms (6.85 s), replayed from the
  mean recorded curves (`SWOOP_LEFT` / `SWOOP_RIGHT`, fit to 0.3 px); pose 2 at
  +3.07 s (every floor lizard jumps, §4.2), 3 at +5.97; the height drifts by
  one of 133 recorded values (-7.5..+2.1, mean -3).
- **Slide**: A 1008 -> 570.5 (legs 836, 535, 393, 311, 257, 219, 191, 191,
  191, 191 ms), B 570.5 -> 133 (210 .. 1911 ms) on the next tick; two ledge
  rows retract on each B start (C+D 7, B+C 3, B+D 1; row A never).
- **Crash** (one tick after the fifth kill): blocktype 2, z 61, shake 10,
  sink at 37.1 px/s until the top is at y 464, `interact` replayed every
  ~0.51 s, 3..5 `hulk.bossx` a tick over the hull; the ruin
  `hulk.dropshipruin` replaces it wherever it was (mid-slide too); bay spawns
  stop at the fifth kill; turrets fire until the wreck removes them.
- **Victory**: no damage after the wreck (3/3 wins; USER-STATED too);
  enemies stay and keep attacking; the Eschaton portal appears only now, at
  (1115.5, 864) (USER-STATED "like the game"; the recorded `lobbyportal`
  feet).
- USER-REPORTED "the ship drops too soon": compared -- the schedule is the
  recorded one (first maneuver 3.4..3.5 s after the ship stops, the opening
  wave 2.8 s after). Nothing changed.

---

## 4. The Dropship's parts

`hulk.dropship` 1325 x 400, z 55, **facing 180** (prow left). Every part
rides it (offsets in `egy_arena.gd`).

### 4.1 Ledges

- 22 one-way `hulk.bossledgeshorttelegraph` 100 x 16 in four rows (y 48, 96,
  176, 256). Each change plays the new vid's 1782 ms `interact`; collision
  follows only when it ends. Every generator kill retracts all 22 one tick
  later; a retracted group re-extends 6.80 s after its retract.
- **Riding them exactly** (engineering, §9): static bodies handed the ship's
  transform the moment it moves (`PhysicsServer2D.body_set_state`), carrying
  the ship's velocity; the fight runs before the player. A swoop climbs up to
  ~3 px a tick, against Godot's 3 px one-way margin: `Ledge.set_rise()` grows
  the margin by each frame's climb (3 slips in 400 -> 0 in 1200).
- **Down + Jump** reads the ledge with probes from 8 px above the feet (the
  ledge has already risen that tick), and asks what the last move stood on
  (a half-pixel foothold on a sliding ledge); the player can drop from a
  ledge's very edge.
- Leaving a moving ledge keeps none of its motion (`platform_on_leave`
  DO_NOTHING), for the player and the lizards.

### 4.2 Bays and spawns; the entity limit

- Five `hulk.bossportal` 130 x 205; a spawn stands centred at bay y + 180.
- **Opening wave**: three batches of five (one a bay) 2.686, 2.79 and 2.94 s
  after the first bob that follows the entry. Then each bay on its own timer,
  **4.0..7.1 s flat**. A spawn is a `hulk.spawncover` (0.42 s) and a 0.51 s
  ghost of the enemy riding the bay (an eloader's ghost is a
  scavengerloader), then the enemy 0.50..0.53 s after the cover, at the
  same place, engaged at birth.
- **A spawn's start** (MEASURED 2026-10-20, `egy_sh_spawn_start.py`;
  USER-REPORTED "many enemies spawn at the same time, while in the real game
  they spawn slightly one after the other"): a batch's five appear on one tick
  in both; what staggers them is each spawn's start. It shows the air pose
  from its first row, is out on the ledge 25 px under its cover's feet at
  once or falls those 25 px (on it 86 % with the ship rising, 47 % level,
  35 % sinking; `SPAWN_ON_LEDGE`), then **stands** before its first move --
  gun lizards q50 0.35 s (q10 0.10, q90 0.63; 12 % move straight off the
  landing), shredders and engineers q50 0.16 (39 / 44 % straight), mechs 0.20
  (73 %), rovers 0.25..0.30 -- with no attack in it (0 of 923)
  (`EgyEnemy.SPAWN_STAND`). Ours all walked off their landing together until
  2026-10-20. One enemy a spawn, always (1369 of 1381 covers matched one).
- **Pool** (2027 spawns: the watcher's 681 + 1346 fighter-side): shredder 240, missiler 224, commando 219, rpg 205,
  engineer 195, bomb rover 195, shredderE 191, shotgunner 185, gunman 180,
  eloader 101, scavengerloader 92 -- ten kinds ~10 % each (mechs half each).
- **The entity limit is the bays', one at a time** (MEASURED, nine fights;
  replaced an earlier acceptance-by-alive curve): from a per-fight **onset**
  (the fewest alive at any sleep, counted without rovers and drones: 28, 29,
  32, 35, 38, 41, 42 in seven fights, 108 and 131 in the two the room filled
  in; drawn per fight) a due bay falls asleep with 0.16 and
  spawns nothing until **one of its own enemies dies**; then, with 0.6, it
  spawns 0..0.85 s later and keeps its timer again; it also wakes alone once
  per 139 s; an awake bay's own death brings its timer forward with 0.05.
  **`ENTITY_CAP` 142** (MEASURED on the 21:45 fight held at the limit: alive
  crept 132 -> 141..142 and held; a spawn came only once a death made room,
  on that bay's own next timer): a due bay at the cap is refused and keeps
  its timer; a wake at the cap is spent. **UNRESOLVED**: what sets the onset
  (the watcher saw every bay resume when two more players joined -- players
  elsewhere in the instance?).
- **Kill bursts** (MEASURED 2026-10-20, `egy_sh_kill_bursts.py`): no refill --
  after 20 mid-fight bursts of 8..26 kills in a second, awake bays kept their
  own timers and sleeping ones woke by their own dead, as above. The 21:45
  fight's 100 kills in one second were the end: the Dropship's crew dying with
  it 2.9 s after the fifth generator, the bays already stopped. Rarely (11
  times, ~1 in 130 spawns) a bay that lost its own enemies spawned two or
  three 0.10..0.21 s apart -- not in the game (UNRESOLVED).
- Berserkers: 56 of 57 loader deaths spawn a 1000 hp berserker on the same
  tick (79 % shredder, 21 % energy, z 5): it appears inside the mech (feet
  35 px above the mech's), climbs at 115.2 px/s for 34.6 px (0.30 s), leaps
  out the way the mech faced at run speed. UNRESOLVED: the one without.

### 4.3 Generators and access panels

- Five `hulk.weakspotclosed` 48 x 48 with paired `hulk.accesspaneloff`
  32 x 8. The first panel lights 20.37 s after the entry's first tick, then a
  random panel (possibly the lit one) every 15.12 s; a kill turns the lit
  panel off and restarts the 15.12 s. A lit panel is usable 0.50..0.55 s after
  lighting (`PANEL_ARM` 0.51).
- **Using it** (USER-STATED): only with the player's hitbox on the panel's
  32 x 8 box, and not while shooting or spinning (`is_attacking()`). The "[A]
  Use" prompt is drawn at the panel and follows it as the ship moves.
- **Timings** (MEASURED server-side): the weakspot opens 50 ms after the
  panel goes off; it is a target (2000 hp, armor 0, solid) 0.91..0.94 s after
  opening; it closes 3.92..3.97 s after opening and is unarmed again
  0.91..0.94 s after closing. Damage persists across openings
  (2000 -> 639 -> dead). The press reaches the server late:
  **USER-STATED** `PANEL_USE_LATENCY` 0.70 -- it opens 0.75 s after the press
  (2026-10-05, "let's try .75 seconds"; 0.275 DERIVED from the 275 ms round
  trip, then 0.95 / 1 s; the captures cannot time it -- no part states).
- **Closed it is nothing; armed it is a wall** (USER-STATED 2026-09-25): a
  closed generator lets the player and every shot through; armed, it is solid
  for the player (layer 1) and a projectile wall (layer 6: Kunai bounces,
  other shots impact and damage it once). It flashes white when hit only
  while armed; it shows its health even closed (not once destroyed).
- **Explosions** (USER-REPORTED "sometimes no damage, sometimes way too
  much"): every player explosion hits a generator exactly as it hits an open
  hurt box of its size (26/26: explosive bullets, Kyeser/Swarmer/Locust,
  plinks, Frag, proxies, Blasts). The fault was the ship moving the body at
  once and the hurt box a frame later: a rocket stopped by the body touched
  the stale hurt box too. `Weakspot.sync_hurtbox()` moves both together.
- **Incendiary fires** burn a generator they touch (within 1 px; it is solid,
  so they never overlap it) every 500 ms (USER-STATED).
- **Inside it when it arms** (USER-STATED 2026-10-05): the player keeps a
  collision exception with it until clear, then it is a wall again; Quaestor
  plinks never start inside an armed generator (§7.4).
- Recorder note: the watcher's `platform_changes_next_second` at a kill is
  the weakspot itself changing state, not the ledges.

### 4.4 Turrets

- `hulk.bossgunturret` 80 x 80, z 12, no hitpoints. Layout per fight: left
  column x -32, 2..4 at y 152 + i*120/n; top row y -40, 3..7 at
  x 160 + i*924/n; bottom row y 256, 3..7 at x 925*(i+1)/n (every captured
  turret on these formulas; the counts 2..4 / 3..7 / 3..7 are USER-STATED,
  the recordings had 2..4 / 4..7 / 4..7 and a 3-top, 6-bottom group trial).
- One weapon each for the whole fight: left `csbullet` / `scattershot`
  (facing 180, never turning); top and bottom `csbullet` / `bossmissile`
  (~50 / 50), tracking at <= 5 degrees a tick, integer degrees.
- **Salvo clocks** from the entry's first tick (ship-wide): csbullet +3.785
  then every 4.154 s, scatter +0.26 / 7.158, missile +6.40 / 9.654 (means of
  934 captured gaps).
- **Wake**: no salvo before entry + 9.8 s; a turret joins once the player
  first comes within 500 px of its centre, then fires every salvo of its
  weapon at any range (74 of 81 on the predicted salvo).
- A shot is made on the barrel with no damage, launched after 1.07 s
  (csbullet), 1.58 (scatter), 2.03 (missile); **the turret does not turn while
  a shot charges**; barrels: csbullet 38 px at -3 deg, missile 39.8, scatter
  40; scatter = 6 pellets
  at independent integer angles within +-23 deg; the art turns about the
  centre (pivot 40, 39.5).
- **USER-STATED practice controls**: `/set turrets L T B [R]` (2 3 3 up to
  9 12 12 9; only before the last opening mech dies, or from the next round
  with `/rapid`), every row on its own line (extras bunch in); an optional
  right column the game does not have (x 1065, beside the rightmost
  platform, its bottom turret level with the left column's, facing right);
  `/set seeking N` (top/bottom homing), `/set shotgun N` (side scattershot).

---

## 5. Enemies

### 5.1 The common model

- Each enemy runs **two machines serially every 50 ms tick** (DEVLOG +
  MEASURED): the attack machine (READY -> WINDUP clip -> ROOTED for the
  cooldown floor from the attack's start; while it holds, the movement
  machine sleeps) and the movement machine of its template. The game:
  `egy_fsm.gd` (`EgyFsm`: state, time in state, sleep), `egy_enemy.gd`
  (`_atk_*`, then `_cover_*` / `_melee_*` / `_patrol_*`).

  | machine | variants | signature |
  | --- | --- | --- |
  | cover | gunman, commando, missiler, shotgunner, rpg | one-tick stands between long runs; chase, pace, climb, crouch, fire at range, rooted |
  | melee | shredder, shredderE, berserkers | a FIXED 0.25..0.30 s stand, one 0.10 s step, run, strike / leap / wall climb |
  | patrolling | engineer, scavengerloader, eloader | walk-dominant (the engineer backs away); a mech never hurt walks on and stands only to attack; hurt, it crouches and dashes (5.6) |

- **Waking** (MEASURED): placed enemies stand until the target's late feet
  are inside |dx| <= 500, |dy| <= 350 (a box, not a circle); most wakes
  follow a neighbour within 350 px waking 0.05..0.6 s earlier; gunmen,
  commandos, missilers, shotgunners, shredders and engineers wake only with
  the target in front (`WAKES_FACING`, 30 of 30; UNRESOLVED on the larger
  set), rpgs and mechs on distance alone; line of sight is not needed. Bay
  spawns are engaged at birth. A woken lizard first WALKS (never runs).
- **Physics**: gravity 656.13 px/s^2, fall cap 312.5 px/s, no acceleration
  (full speed on the first leg, instant stops); jump 356 px/s up -> 96.9 px
  straight up (cover, engineers), shredders 414 px/s -> 130 px.
- **Poses** (client enum): 1 air (falling without having jumped), 2
  fly_horiz (shredders' wall climb), 3 fly_vert (a whole jump), 4 stand, 5
  walk, 6 run, 7 crouch. **A pose plays its transition from the previous
  pose, then its own loop** (DECOMPILED `VidAnimData::getAnimIdForPose`; the
  transition is the clip state whose `prevpose`, AnimationDescription field
  2, is the pose before -- `BpbState.prev_pose`). Every lizard has a 660 ms
  stand -> crouch squat. (The game played the first state with the pose's
  flags until 2026-10-05: on the gunners that was a crouched shot aiming up.)
  The pose row arrives ~50 ms after the motion it describes.
- **Damage and death**: no hit reaction, no knockback, no invulnerability,
  attacks keep playing; death is instant removal in whatever pose (mechs:
  removed 0.21..0.32 s after hp 0). Hit flash 132 ms and the health number
  are client-side (USER-STATED readouts: a size up from the squid's, over a
  lizard's chest; `/numbers` toggles every readout).
- **Drops** (MEASURED, 193 solo deaths): an object of the killer's own
  world, 24 x 24, 0.1..0.2 s after the kill with its feet at the dead
  enemy's centre, falls, gone after 15 s; medkit (+25) 10/193, ammo crate
  11/193 (+1: USER-STATED; what a real crate gives is UNRESOLVED), credits
  13 and gear 3 (not built); one roll per death (USER-STATED one thing per
  enemy; taken on touch even when full; drawn over the player, z 202);
  drones drop nothing.
- **Shots pass through the player** (441 of 494 overlapping shots lived on);
  the player's hit immunity stops repeats.

### 5.2 The roster (MEASURED, spawn rows)

| variant | machine | hp | contact | body | walk / run px/s |
| --- | --- | --- | --- | --- | --- |
| gunman, commando, missiler, shotgunner, rpg | cover | 750 | 30 | 25 x 45 | 38 / 153 |
| engineer | patrolling | 750 | 30 | 25 x 45 | 38 / never runs |
| shredder, shredderE | melee | 1000 | 40 | 25 x 45 | 46 / 183 |
| scavengerloader, eloader | patrolling (mech) | 2000, armor 75 | 35 (authored boxes, always) | 40 x 80 | 23.4 / dash 115.2 left, 113.3 right (once hurt) |
| bomb rover | rover | 280 once armed | 40 once armed | 16 x 16 | 78.1 |

Speeds have a fixed-point 2 px/s right/left split (e.g. 37.1 / 39.1).
The regular (non-elite) Graveyard has half-strength lizards -- not EGY.

### 5.3 Cover lizards (gunman, commando, missiler, shotgunner, rpg)

- **When they attack**: on each free tick (awake, on the ground, past the
  cooldown floor) with a per-tick chance by relation and |dx| on the late
  view (`ATTACK_CHANCE`; full tables in EGY_LIZARD_BEHAVIOUR 5.2): level and
  inside ~300 px a gun lizard fires within a tick or two (13..47 %/tick);
  above it takes seconds (3..10 %); below rarely; far above/below (> 300) and
  beyond ~300 px across ~0. (These are still chances -- a decision-moment
  rule like the eloader's may hide under them; not looked for yet.)
- **Cooldown floors** from the attack's start (`COOLDOWN`, lower bounds):
  gunman 1.785, commando 1.61, missiler 2.115, shotgunner 1.96, rpg 4.551 s. **Rooted** for the whole floor
  (not just the clip).
- **Aim** on the late view, feet to feet: up/down clip when |angle| > ~25
  deg, else level; commando throws a grenade on ~51 % of attacks, rpg rocket /
  grenade 50/50 (neither aimed up or down).
- **Clips and shot frames** (66 ms frames, then the next tick): gun clips
  1056 ms, shot at frame 10 (shotgunner up and commando: 11); commando throw
  1386 ms frame 14; rpg rocket 1584 ms frame 19, throw 2112 ms frame 23. **A
  lizard killed before its frame never fires**; the shot flies the way the
  lizard faces when the shot is created. **The muzzle rides with the lizard**:
  a queued shot leaves from its gun where it is when the frame comes (a
  riding lizard used to fire from where it had been, 0.7..1.5 s later: 8 of
  179 rider shots up to 162 px off).
- **Movement**: CHASE level (run straight at it; one-tick blinks); target
  ABOVE: CLIMB through a one-way ledge 8..97 px overhead (3.6..6.2 %/standing
  tick), else PACE under it and on, reversing at walls, ledge ends or
  200..1300 px past; target BELOW: walk both ways, crouch and drop; EDGE of a
  surface: turn back 52..60 %, go off 14..23 %, jump 6..21 %, stop, crouch.
  No air jumps (USER-REPORTED: a jump only from the ground) and no attack
  in mid-air (an attack whose ground goes ends after 0.1 s).
- **Riding the ship with the target below**: run across the ledge span and
  turn at its end (79 % of turns within 20 px of the end); bouts keep their
  first direction (the "jitter" fix).
- **Crouches** (MEASURED): the ship crouch (on the Dropship, from moving or
  standing, by relation per tick: level 5.0 / 11.5 %, above 0.09 / 0.45,
  below 1.45 / 5.0) holds 0.62..0.70 s and stands up into a run toward the
  target's side; the **drop crouch** holds 0.55..0.58 s and drops through
  (`LEDGE_DROP_RATE` 0.0026 per riding second; 1537 ship crouches: under
  600 ms 112 of 122 dropped, longer 22 of 1415); both mostly start from a run
  (so both show the crouch loop, not the squat); the cover crouch on solid
  ground only from standing with the target far (0.3..4.2 s, never
  dropping), rarely with a crouching shot (not built: 6 cases). A drop shows
  the squat if from standing and goes straight to the air pose. UNRESOLVED:
  what decides drop vs run at a crouch's start.
- **Leaving the ship** (riders, 1922 riding s): 51 % off a ledge's end, 30 %
  falling together as a row retracts, 8 % jumping, 4 % dropping alone;
  the floor a median 3.2..5.7 s after spawning. **Swoop jump**: at the ship's
  pose 2 every floor lizard jumps (gun lizards 0.05..0.13 s later straight up
  to 96.9 px; shredders 0.30..0.43 s later the way they face to 130 px);
  riders stay.

### 5.4 Shredders (melee)

- Stand a fixed 0.25..0.30 s, one 0.10 s step into a run, strike within ~60
  px level: punch (858 ms, hitbox 60) under 40 px, tail (1584 ms, hitbox 50)
  from 40 px (41:14 and 33:11).
- **Leap at an airborne target** (322 of 330 non-swoop leaps): a running
  shredder ON THE GROUND leaps straight at it at run speed, 365.2 px/s up
  (~108 px), after a delay (q50 0.80 s), likelier the closer in height.
- **Wall climb** (1413 climbs): any running shredder that meets a solid wall
  climbs it at 95.7 px/s (clip 56, facing it); lets go after 5.0 s, at a
  ceiling, or from 1.0 s with the target 85 px under its feet; let-go clip
  0.61 s then a spring away at run speed (vy +15.6); capped climbs drop and
  cling; in the air against a wall it clings. With the target above they run
  wall to wall under it (no pacing).
- No running away (bouts labelled at their first tick; §1.4).

### 5.5 Engineers (patrolling)

- Walk, never run; walk AWAY backwards, facing the target (91 % of walking);
  tail whip (1584 ms, hitbox 50) only with the target in front and between
  45 px above and 20 px below its feet (USER-STATED + 43 whips); rooted
  ~2.1 s.
- **Drones** (one at a time, sdrone / bdrone 50/50; first q50 1.09 s after
  it appears, a replacement 4.51..4.87 s after the last ends; the drone ends
  with its engineer on the same tick or 0.19..0.34 s later). Drone spec:
  EGY_DRONE_BEHAVIOUR.md -- 500 hp, armor 50, no contact damage, two
  machines (FLIGHT: wait at the engineer until the target is in a 295 x 315
  box 150 ms late, rise 1.53 s, 5.12 s legs, climb/dive at 45 deg toward a
  target within 290 px to 150 px above it, default LEFT after a diagonal;
  USER-STATED it turns at walls where real ones stay pinned. FIRE: sdrone
  bursts of 5..10 sgmbullets 3/4 ticks apart, 30 deg down AHEAD; bdrone a
  dronebomb every 42/43 ticks).

### 5.6 Mechs (scavengerloader, eloader)

- **Never hurt, a mech walks on at the target and stands only to attack**
  (108 of 117 stands); **turn only while walking** (2527 eloader and 3682
  scavengerloader turns, none standing): a standing mech faces the way it
  walked. Wake on the late view (first move q50 0.15 s after the target
  enters the wake box); stand after an attack a spread (drill q50 2.36 s,
  flames 3.23 s from the start), then walk; removed 0.21..0.32 s after hp 0
  (its berserker, drop and the entry wait for that). Touch damage 35 through
  their clips' authored boxes, at all times.
- **Hurt, it crouches and dashes** (MEASURED 2026-10-09,
  `egy_ai_mech_dash.py`, all 293 mechs; USER-REPORTED "the mechs ... never
  do their crouched dash mode"). Its first hurt turns it for good (105 of
  105 mechs that crouched were hurt first; the 39 never hurt never did):
  0.32 s later (`MECH_HURT_REACT`) a stand -- a drill with the target in
  reach, else the crouch; hurt in an attack, the crouch 0.55 s after the
  drill's clip or 0.07 s after the flames' (`MECH_TURN_AFTER`). Then the
  cycle: **the crouch** (clip 55, 990 ms, where it stands; then ~2 px/s),
  **the dash** 1.426 s after the crouch began (the run pose: the crouched
  pose, sparks streaming) at 115.2 px/s left / 113.3 right, always the way
  it faces, until a tick after the target's late feet are under 8 px ahead
  (`MECH_DASH_PASS`), **a walk**, and the crouch again 1.62 s after the stop
  (`MECH_WALK`). At its platform's end (`MECH_DASH_EDGE`) or a wall it turns
  round and crouches at once. Turned, it never drills (40 of 40 in reach) or
  flames. The old "1.42 s stand" was this crouch.
- **Scavengerloader drill**: 1848 ms at the target within reach (73 px),
  q50 0.05 s after the late view comes in reach.
- **Eloader flames** -- the decision (MEASURED 2026-10-05, 35 captures, 238
  flames; no chance in it): it decides **as a stand begins** (all 232 flames
  that followed a pose change came 0.05..0.11 s after a switch into the
  stand; none after a walk's start) and
  flames then **exactly when it has never been hurt** (184 of 184 such stand
  starts; hurt: 6 of 162, three of them hit within 0.17 s of the decision),
  **faces the target** (away: 3 of 151) and **has its late feet within 500 px
  across and 350 px up or down** (`ELOADER_SIGHT`). USER-STATED first
  "always flame in range" -- checked and rejected (7 % of in-range spells
  flamed) -- then "look for the underlying conditions".
- **The attack**: launch (param 12, 2574 ms, target level/below) or lob
  (param 32, 3200 ms, target more than 60 px above); 10 flames, the first at
  +0.67 s (launch) / +1.33 s (lob), then 150, 150, 100 ms repeating; each
  from its own point of the arm's swing (launch 26..54 px up ~42 ahead; lob
  sweeping from over the head, 95 px, to the waist; `FLAME_*_ORIGINS`); flames
  95.4 px/s, 32 x 32, damage 40, 1.75 s, drawn as the **pose-1 fireball**
  for their whole life (all 2274 recorded; the faint ember trail of state 0
  was what showed until 2026-10-03).

### 5.7 Bomb rover (the white mine)

- Arms (vid `pathlightarmed`, 280 hp, damage 40) 0.1..0.45 s after appearing
  **and only once it has landed** (USER-STATED 2026-10-03: "should not be
  tangible until they hit the ground or a platform"): until then its hurt box
  has no layer (nothing finds it), it takes no damage and touches no one.
  Then rolls one way at ~78 px/s and explodes (`hulk.bombroverx`, authored
  boxes growing to 66.5 x 36.5) on the first wall.

### 5.8 Wallers

Preboss only (28 lives): `cannonshot` / `cannonshotenergy` lobbers. Not in
the boss room; not built.

---

## 6. Projectiles and explosions

Per-kind size, damage, lifetime, speed and end child in `egy_projectile.gd`
(MEASURED, 4000+ creates; launch speeds confirmed solo: sgmbullet 228.9,
sshot 137.3, csbullet 167.8, scatter 122.1, flame 95.4, rpg 81.9 -> 305
accelerating 91.6 px/s^2, ngrenade 170.3).

- **Homing missiles** (bossmissile 46 -> 231 px/s, smissile 58.6 -> 267): fly
  straight until the target's **late** view first comes within ~200 px, then
  turn 5.1 deg per 50 ms step and speed up ~112 px/s^2; small missiles decide
  only on whole seconds of flight. Their art never turns (rotate off);
  sgmbullets upright; only the rpg mirrors.
- **Rotating art**: `rotate` objects (csbullet, flame, turrets) drawn about
  their own centre (the flame's pivot 16, 16).
- **Explosions** hit with their clip's **authored boxes** frame by frame
  (bombroverx, scattershotx ...); a clip with no hit boxes hits with its rect.
- **Commando grenade** (`boundinggrenade`, `egy_ai_grenade_throw.py`, 366
  grenades): not aimed; its first 50 ms leg is (+-135.7, -216.8) px/s (58 deg,
  256 px/s) and it **rises under a weak gravity, 228.9 px/s^2 (30 units/ms),
  for 0.75 s**, then falls at the object gravity: **~105 px up at 0.85 s**
  (until 2026-10-05 ours went 30 px up at full gravity). **Every floor bounce
  rises at 262.4 px/s, ~52 px, whatever it fell from** (374 grenades, one
  bounce every 0.80 s; it used to bounce back to its throw height and hang its
  pulses there), turning where it touches; walls reverse it; pulses a 32 x 32
  hitbox every 0.82 s from 1.0..1.6 s; explodes at 8.0 s. The server moves a
  streamed object a 50 ms leg at a time at the leg's speed, then changes the
  speed: a continuous model launches at the leg's speed minus half a tick of
  gravity (-222.5 here).
- **Napalm** (SIMULATOR 2026-11-03, USER-REQUIRED; the even fan below was
  USER-REPORTED "too uniform"): rpg and ngrenade burst into 10..15 pieces,
  each with its own random vx +-113.3 px/s and vy -97.7..+19.5 px/s
  (starbreak-singleplayer `maps/egy_run/enemies.py` `_finish_projectile`);
  a dronebomb bursts into 2..3 evenly over +-58.6 px/s only when its 500 ms run
  out -- one that hits a wall or floor becomes a 48 x 64 `hulk.cannonshotx`
  (30 damage, `hulk.mortarx`) on its top-left corner (`live/projectiles.py`
  `burst_effect`). Napalm and dronebomb fall at 664.06 px/s^2
  (`NAPALM_GRAVITY`); dronebombs pass one-way ledges. The eloader's lob flame
  speeds up 15.26 px/s^2 per axis to 95.4 (`loader_flame_move`). Probe:
  `egy_fire_sim_probe`. Before that: fanned evenly, starting with **no
  vertical speed** (v0 q50 -2.3 px/s over 6588 falls, MEASURED) at 656; **at a wall it starts 13.6 / 19.9 /
  26.2 px out of the face, never in it** (the rocket is stopped at its last
  50 ms server tick before the wall -- `_stop_short`); a piece sent at a wall
  stops with its edge on the face and **falls on down it** (USER-REPORTED "they
  dont stick to walls they just hit them and keep falling"); landed, it
  sticks to its ledge, rides it and falls when the ledge goes (USER-STATED).
- **Player-owned blasts** (barrels) damage enemies, drones and barrels, not
  generators.

---

## 7. The player in the Graveyard

### 7.1 Getting hurt

- Every EGY damage source funnels through `EgyFight.hurt_player_in`: the
  attacker's box against the player's hurt boxes (`PlayerHurt`: the collision
  box, or the Ironclad's rig vul boxes, DECOMPILED `findPlayerDamage`).
- **The hurt number starts on the player**, where the hit box meets the hurt
  box (DECOMPILED `WorldView::handleDamage`: target bottom-centre + offset;
  MEASURED 4 hurt numbers on the body). It used to start at the attacker's
  centre (a mech's touch put it on the mech).
- Arrival protection (5 s), godmode and the Ironclad's crouch shield (enemy
  shots of the shield-removable families) keep hits off; nothing hurts after
  the wreck.

### 7.2 Practice modes (USER-STATED)

- `/rapid`: a death (or the victory portal) restarts the round in place --
  the player at the entrance, the opening mechs dead, the ship at the end of
  its entry with ledges out, the clock at the entry's first bob; turrets
  random each round unless set; set turrets stay; changes apply next round.
- `/nohit`: every damaging hit kills (`Room.hits_kill`); the death is the
  usual one (Eschaton, or with `/rapid` a new round). Both modes end when the
  player leaves the Graveyard.

### 7.3 Drops

Medkits and crates fall from deaths, ride ledges, last 15 s, are taken on
touch even when full; drawn over the player (z 202). Items the player drops
(`GroundItem`) and Wildfire proxies ride a ledge and fall again when it
retracts (2026-11-03, `egy_lost_support_probe`).

### 7.4 Shell-specific

- **All shells**: armed generators are walls; a player inside one as it arms
  keeps a collision exception until clear (`Weakspot._start_clipping`,
  `_step_clipping`; a crouched player inside can stand).
- **Ironclad**: the Mantlet ("dash") drops through a one-way ledge on Down +
  Jump while it starts and slows (DECOMPILED `doInput -> tryJump`;
  `ShieldBashAction` canTransToAir 1, jumpCancels 0; its charge takes the
  press itself) and carries on in the air; opening the inventory lets go of
  every key (DECOMPILED `setInput(0)`) -- the crouch and its shield end, the
  aim levels -- but a running boost carries on (USER-STATED, against the
  decompile's Jump let-go). Quaestor plinks never start inside an armed
  generator: from inside one they start past the face the swing faces,
  otherwise at the face toward the player (`_out_of_generators`); the emit
  clamp (DECOMPILED `setEmitPosition`) handles the rest.
- **Wildfire**: Blasts keep flying with the inventory open; Incendiary proxy
  fires tick on generators they touch; proxies go off on a solid enemy body
  (an armed generator) like the Frag, stop dead at walls and fall.
- **Duskwing**: Kunai bounce off armed generators.

---

## 8. Chat commands (USER-STATED; CHAT_ADMIN_COMMANDS.md)

`/set turrets L T B [R]`, `/set seeking N`, `/set shotgun N`, `/rapid
[on|off]`, `/nohit [on|off]` -- Graveyard only; `/numbers`, `/godmode`,
`/hurt`, `/heal` everywhere.

---

## 9. Engineering lessons (Godot 4.7)

- **Move what rides the ship at once, together.** A moved parent's transform
  reaches the physics server only after every node's physics frame. The ship
  hands its ledges' and generators' bodies their transforms immediately
  (`body_set_state`) so riders and shots meet them this frame -- and every
  Area2D that belongs to them must be moved the same way
  (`Weakspot.sync_hurtbox`), or queries that frame see body and hurt box a
  frame apart (two hits from one rocket).
- **`cast_motion` ignores bodies the shape already overlaps or touches**: a
  projectile that starts touching a wall passes into it; plan for it.
- **One-way margin**: a platform rising faster than Godot's 3 px margin a
  frame lets things through; grow the margin by the rise (`set_rise`).
- **Physics signals fire during the query flush**: adding an Area2D from
  `area_entered` errors ("Can't change this state while flushing queries");
  it still works, but defer such spawns.
- **Clip states**: never take the first state with a pose's flags; pick by
  (flags, prevpose, anim) like the client.
- **Collision exceptions** let a body clip out of something that turned solid
  around it; exclude them in your own shape queries too.
- **Probes**: scripted `Input.action_press/release` land on the NEXT physics
  frame; arrival protection (5 s) and godmode block hits -- clear them; a
  death resets the room; pin RNG seeds where a check averages random trials
  (the shredder closing-speed check ranged 49..98 px/s free); headless runs
  save to `barsteak_save.test.json` (`PlayerStats.save_path()`), never the
  real save.
- **Replays beat eyeballing**: `egy_opening_replay` replays recorded openings
  and compares every event; it caught the mechs' late view, reactions, death
  delay -- and confirmed the eloader rule (the "always flame" version broke
  two recorded openings).

---

## 10. Verification

`game/tools/egy_verify.tscn` (321 checks: portal, room, art, wiring, turrets
and commands, drops, generators and panels (timing, walls, the hurt-box
sync, the prompt), shots, riding and dropping, swoop jumps, napalm on
ledges, grenade throws and bounces, rovers, hurt numbers, eloader flames,
the mechs' crouch and dash (`_mech_dash_checks`, 15), the whole schedule at
60 Hz, drones). 2026-10-20, Godot 4.7.1 headless: the portal section no longer
finds the fight (the missions became per-portal instances in 7a72441a; the
suite enters EGY the old way) and stops the room checks there, so the fight
sections run in `egy_fight_checks_probe` (110 of 110 pass, the mechs' 15 too). Focused probes, each exiting 1 on failure:

| probe | guards |
| --- | --- |
| `egy_rapid_verify` | `/rapid` (41) |
| `egy_nohit_probe` | `/nohit` (11) |
| `egy_opening_replay` | recorded openings, every mech/berserker/entry event (two known barrel-chain differences) |
| `egy_bay_sleep_probe`, `egy_entity_cap_probe` | the bays' sleep, the 142 cap |
| `egy_spawn_start_probe` | the opening batches, a spawn's air pose, ledge and stand against the recordings (150 s of the game scene) |
| `egy_fight_checks_probe` | egy_verify's fight sections (swoop jumps .. hit flashes, the mechs' crouch and dash among them) on the room opened directly (110, all passing 2026-10-20) |
| `egy_ledge_drop_probe`, `edge_drop_probe`, `edge_drop_variants_probe` | the player dropping through moving ledges |
| `egy_ledge_ride_probe`, `egy_ledge_climb_probe`, `egy_spawn_fall_probe`, `egy_lizard_descent_probe` | lizards riding, landing on and leaving ledges |
| `egy_rider_jitter_probe`, `egy_turn_away_probe`, `egy_shot_origin_probe` | rider turns, shredder run-aways, rider shot origins |
| `egy_drop_pose_probe` | the drop squat (pose transitions) |
| `egy_flame_probe` | eloader flames: count, origins, art, damage |
| `egy_napalm_probe` | napalm at walls |
| `egy_generator_blast_probe`, `egy_generator_clip_probe` | explosions vs generators; clipping out; plinks |
| `ironclad_inventory_drop_probe` | the Mantlet's drop through a ledge; the inventory letting go of keys, boosts carrying on (13) |
| `kunai_stonebow_probe` | among its Duskwing checks, enemy grenades and bullets against closed and armed generators |
| `egy_combat_probe`, `egy_fight_shot`, `egy_shot`, `egy_turret_shot`, `egy_decor_compare` | live play and visual QA |

---

## 11. Open questions (UNRESOLVED)

1. What sets a fight's bay-sleep onset (28..42 in seven fights, 108 / 131 in
   two) and how it grows with players.
2. What decides at its start whether a ship crouch drops or runs (the hold
   separates them; the trigger does not show yet).
3. Whether the cover lizards' per-tick attack chances hide a decision-moment
   rule like the eloader's (not yet looked for).
4. The facing rule for waking on the larger data set (the user's session:
   facing-gated; the larger set disagrees for 54 of 98 direct wakes).
5. The barrel chain's exact timing; the one loader death without a
   berserker; the ammo a crate gives (plugin 1.1.0); which variants drop.
6. The generator / panel / ledge timings were never re-checked fighter-side
   (no part states in the capture); the press latency is USER-STATED.
7. Lizard-lizard spacing; wallers; the engineer's cooldown (6 samples).
8. Drones: why LEFT after a diagonal; the 3 that never launched; which
   engineer deaths take the drone at once.
9. When an unhurt eloader stands to flame: with the target facing and in
   its sight box it walked on a further q50 2.5 s first, and its walks show
   no 1.63 s multiples (the game decides at each 1.63 s walk's end). Also
   why 4 eloaders hurt in a lob's last 0.3 s crouched 0.45..0.57 s after the
   hurt rather than as the lob ended.
10. What queues a bay's quick repeats (two or three spawns 0.10..0.21 s apart
    after its own enemies die, 11 times; `egy_sh_kill_bursts.py`), and what
    puts half the spawns straight onto their ledge (the ship's motion sways it,
    not wholly).
11. A mech's first move off its spawn ledge: the recorded 73 % move straight
    off the landing; ours ~50 %, its walk stopping at a ledge's end.

---

## 12. How it was built (dates)

- 2026-08-27: the EGY portal in Eschaton and the empty room (geometry from
  the user's hitbox screenshot; the rejected `bossledge` band).
- 2026-09-24: the watcher recorder and its group trial; the measured room,
  decor and boss from four watcher fights (`EGY_BOSS_MEASURED.md`).
- 2026-09-25: the fighter-side capture plugin; first AI from the watcher;
  drops; closed generators passable (USER-STATED); `/set turrets`.
- 2026-09-26: the solo data -- reach, attack rates, drops, spawns, bouts,
  speeds, missiles on the late view, berserkers, drones, the swoop jump,
  napalm riding ledges; dropping through rising ledges.
- 2026-09-27: drops recounted (the classifier lesson), `set_rise`, rapid mode,
  incendiaries on generators, edge drops, proxies.
- 2026-09-28: lizards as the devlog's three machines (the full spec); the
  Dropship re-measured; drones as two machines; the opening replay; rider
  jitter; the right turret column, `/set shotgun`.
- 2026-09-30..10-01: no air jumps or mid-air whips; shredders stop running
  away; the entity cap; shots from the gun where the lizard is; wall climbs;
  the bays' sleep.
- 2026-10-03: generators' hurt box synced; the moving "[A] Use" prompt;
  grenade bounces; rovers tangible only once landed; flames as fireballs from
  the swing; hurt numbers on the player; the Ironclad's dash drop and
  inventory release; the panel latency.
- 2026-10-05: `/nohit`; clipping out of generators; Quaestor plinks outside
  generators; napalm at walls; pose transitions (the drop squat); the
  eloader's flame conditions; the generator opens 0.75 s after the press;
  this handbook, and (found while checking it) the grenade's weak-gravity
  throw. The captures left the tree in 452de500.
- 2026-10-09: the mechs' crouch and dash (USER-REPORTED "the mechs ...
  never do their crouched dash mode"): the first hurt turns a mech to it
  for good; the "1.42 s stand" was its crouch; never hurt, it walks on.
- 2026-10-20: a spawn's start (USER-REPORTED "many enemies spawn at the same
  time"): out on its ledge or 25 px above it, the air pose, then a measured
  stand before its first move; the kill bursts (the 21:45 one was the crash);
  Godot 4.7.1 runs headless in the cloud session -- the mechs' checks ran
  (all pass) and `egy_fight_checks_probe` / `egy_spawn_start_probe` joined.
