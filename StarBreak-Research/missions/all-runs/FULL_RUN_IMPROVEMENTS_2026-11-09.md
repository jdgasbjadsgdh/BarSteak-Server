# Full-run improvements from the recordings — 2026-11-09

USER-STATED (2026-11-09): "go into the data, particularly the research data,
and see if full runs can be improved" (spare no expense). A read-only survey
ranked nine candidates; this is what was changed, the evidence for each, and
the checks run. Nothing here is committed.

**One rule throughout:** every change to what a run generates is in the game
only. It hangs on the kernel's `retail_floors` flag (`fullrun_kernel.cpp`),
which `NativeRunBridge` sends on every launch and the recorded worker
transcripts never send, so `tools/full_run_native_verify` still replays the
reference exactly (the user's own EUB wave-spawn change already uses the flag
this way). Labels: MEASURED (read off the recordings), INFERRED (a rule from
them), FIT/SIM (chosen to match, or a stand-in).

| # | Item | State |
| --- | --- | --- |
| 1 | EFF floor 6 Trooper rooms | done |
| 2 | EFB thin rejoined rooms; new fresh floor 0 | done |
| 3 | ETL/EUB no repeated room in a run | done |
| 4 | EUB run length; `dumb.bigdoor`; slot-3 big-door room | done |
| 7 | EUB switch→door links (and door motion) from the captures | done |
| 8 | EFB/EUB/ETL drop chances per kill | done |
| 9 | EFF mid/boss arena wall strips | done |
| 5 | ETL recorded floors (creeping-mold rooms left out) | done (added later) |
| 6 | `ice.minicrossbeast` AI | not done (see below) |

## 1. EFF: the Trooper room before the boss

MEASURED (`research/docs/references/eff_enemy_20261021/*/room-0007`, the
user's native EFF recordings of 2026-10-20/21): floor 6 was a Trooper room in
5 of the 6 recorded runs (17-21 `forest.trooper` at entry with one player,
27 in a rejoined two-player room) and the goblin layout in the other. Our
reference `approach` (a further recording, gameId 7500) is the goblin kind:
**5 Trooper rooms of 7 recorded floor-6 rooms**. No EFF room we had held a
Trooper (EFF_ENEMY_BEHAVIOUR.md "Content gap").

Every Trooper room has the same parts: an entry part (way back, a
`forest.vgate288` with a `forest.switch` either side), a middle of pits and
ledges with the Troopers, one hidden ambush trigger with ten hidden helper
boxes, and an exit part (a second switch-gate, then the boss gate). The
middle's geometry differs per run (retail builds it from parts).

What changed:

- `research/tools/eff_retail/export_trooper_rooms.py` → 
  `game/data/world/eff_run/retail-approach.json.gz` (7 KB): the 4 fresh
  Trooper rooms as `approach` recipes in the reference approach's shape
  (links: `forest.prevdoor` → exploration5 `next`, `forest.bossgate` → boss;
  entries/anchors default/arrival/next; spawn marker max id + 1; switches;
  `metadata.retail_ambushes`). The rejoined room (20261021-161627: ambush
  already fired, a gate already open) is left out but counted in the weight.
- `native/src/fullrun_eff_gen.cpp` `EffRunPack`: with `retail_floors`,
  `approach` is a Trooper room with the recorded weight 5/7 (seeded
  `eff-retail-approach-v1:<seed>`), one of the 4 uniformly; otherwise the
  reference room through the module generator as before.
- `native/src/fullrun_eff_live.cpp` `EffMechanics` (only rooms carrying
  `switches`/`retail_ambushes` reach it):
  - **switch gates** — MEASURED (20261020-210128 room 7, frames + server
    events): using either switch of a pair removed the gate between them
    (gone from the frame 60 ms before the switch update) and set both
    switches to `forest.switchdone`, animprops {0, 990}, interact 0; the two
    pairs were used 11 s apart. SIM: reach 120 px (the Undercity's). The
    gates are reported as dynamic terrain.
  - **ambush** — MEASURED (three 2026-10-20 runs, `enemy_births.jsonl.gz` +
    frames): once a player is inside the trigger (73728×106496), each of
    the ten helpers shows `forest.teleportfxenemy` (the helper's box, z −5,
    lifetime 1452) and a `forest.trooper` follows it, bottom-centred in the
    box, facing 180 (10/10). Entry → first effect 365/398 ms (frame-timed);
    effects spread over 810/700/730 ms; effect → Trooper 750–800 ms, median
    770 (n=30). FIT: first effect +0.36 s, each helper uniform 0–0.75 s
    later, Trooper +0.77 s. Fires once.

Checks: `tools/eff_trooper_rooms_verify.tscn` (new) **97/97** — none drawn
without the flag (150 seeds), rate 0.700 over 400 seeds vs 5/7, all 4
drawn, doors/entries/switch pairs/dynamic gates, each pair opens its gate
and both switches go done (and a used pair does nothing), 10 effects then
10 Troopers from the helpers within 0.36–1.95 s, fires once, runs 10 s.
`full_run_native_verify --maps=eff_run`: **2,417 + 30,817 replies
identical**. `eff_run_game_verify`: **22/22**.

## 2. EFB: thin rejoined rooms, new fresh floor 0

MEASURED (re-export of all 44 EFB sessions): fresh rooms of a floor hold
1560–3960 (entry), 2670–6010 (sector_1), 4900–12800 (sector_2) hostile hit
points; several rooms recorded after a rejoin held a fraction (205 hp on one
entry). Counting enemies misleads (a fresh sector_1 room holds 10 enemies
and a rejoined one 8 rdinos = 4800 hp, above the fresh median), so the rule
uses hit points. INFERRED rule (`export_floors.py` `THIN_REJOIN_FRACTION`):
a rejoined room under half its floor's fresh median hostile hp is left out
and listed in the file's `left_out`:

| floor | session | hostile hp | fresh median |
| --- | --- | --- | --- |
| entry | 20261101-154808 | 480 | 2580 |
| entry | 20261104-151546 | 445 | 2580 |
| entry | 20261104-202925 | 205 | 2580 |
| sector_1 | 20261103-144021 | 680 | 4275 |
| sector_1 | 20261104-151546 | 1155 | 4275 |
| sector_2 | 20261101-181148 | 3325 | 8850 |
| sector_2 | 20261102-160006 | 2100 | 8850 |
| sector_2 | 20261104-151546 | 1090 | 8850 |
| final_approach | 20261104-151546 | 2685 | 5650 |

Added: the fresh floor 0 of 20261105-221421 (75 enemies, recorded after the
last export). Pools 38 → 30 rooms (entry 13, sector_1 8, sector_2 4,
sector_3 3, final_approach 2); the 29 kept rooms are byte-identical to the
previous file. Checks: `efb_retail_floors_verify` **264/264** (30 rooms
stepped), `efb_run_game_verify` **22/22**.

## 3. ETL/EUB: no room twice in a run

The reference draws each node's source independently. ETL: every source has
one room and rooms 2 and 4 are drawn from {bulkhead_1, bulkhead_2}, so
**150 of 300 runs played the same bulkhead room twice**; post-mid rooms from
{sector_4, sector_5} repeated back to back in 102. EUB: 521 repeated
sources over 300 runs. INFERRED: retail builds each floor anew.

- ETL (`fullrun_etl_gen.cpp` make_plan): with the flag, fixed-pattern and
  post-mid sources are dealt as shuffled rounds (each once before any
  repeat) from their own stream `etl-route-layouts-v1:<seed>`.
- EUB (`fullrun_eub_gen.cpp` `assign_layouts`): with the flag, each
  exploration/fixed-pattern node takes a source among the least used that
  still has an unused room, then one of its unused rooms (`layout_index` on
  the node; `BasePack::room` takes it instead of seed % n). A pure function
  of the run seed, so the host's generator and every AI bridge build the
  same room (checked: a fresh kernel building one room alone gets the same
  variant and geometry).

Check: `tools/full_run_route_variety_verify.tscn` (new) **604/604**: retail
repeats 0 (EUB) / 0 and 0 (ETL); the reference unchanged without the flag.
`full_run_native_verify --maps=eub_run,etl_run`: `eub_run` 2,719, `etl_run`
3,021 identical; `etl_run_game_verify` 22/22, `eub_run_game_verify` 22/22.

## 4. EUB route length, `dumb.bigdoor`, the slot-3 big-door room

MEASURED (the boss-gate floor of each recorded EUB run, 8 runs): 8 rooms
before the boss in 3 runs, 10 in 5, never 12 (a ninth run had ≥10). The
user stated lengths 8/10/12, so 12 stays: INFERRED weights **4:6:1** (the
counts with one added to each), with the flag (`policy.length_weights`).
Over 300 seeds: 114/158/28. The wave chamber was on floor 4 in 8/8 runs and
the Betty mid on floor 6 in 6/7: the existing slot weights (1:8:1:1, 1:1:8:1)
already match, so they are unchanged.

`dumb.bigdoor` — MEASURED from the one used big door (20261102-134251 floor
2; no recording shows one being opened): two stacked parts; the bottom part
was moving (−16384, +h) over 3000 ms with animprops {0, 2508} and vid
`dumb.bigdoorclosed`; the top part had ended at (+16384, −h) — the same rule
as every switch door (item 7). The exporter puts a used big door back,
links its switch (16384 left of it) and writes the moves; the runtime
(`fullrun_eub_live.cpp` interact, a switch with `door_vid`/`door_anim`) sets
the parts' vid and animation as they move. A room with a big door between its
two doors is filed as a fixed-pattern room: the floor-2 room of
20261102-134251 is now `laser_2`'s retail room (rejoined; shots removed,
the used door put back).

## 7. EUB switch→door links and door motion

MEASURED (every switch use in all 67 EUB sessions, any visit of the room):
94 uses; each moved exactly the door pair the exporter's nearest-pair guess
had linked (94/94). Their **190 door moves were all diagonal**: the top door
(+16384, −h), the bottom door (−16384, +h), over 1000 ms, mirrored for a door
with facing 180 (190/190). Retail rooms had no recorded moves, so the
runtime's fallback opened them vertically only (32 px off sideways).

`export_eub_floors.py` now scans the captures for switch uses: a used switch
gets `status: measured`, its recorded doors and points as the reference's
`proofs[0].door_moves`; the other 178 get the nearest pair and moves by the
recorded rule (`status: nearest-pair, door moves by the recorded rule`).
A room with no hostile at all is now left out (it was entered after being
cleared: "fresh" by the posetime test only because nothing was left). That
dropped the new 2026-11-07 entry and a 20261102-134251 sector_1, both empty;
the first had made `eub_run_game_verify`'s "entry has a live enemy" fail
(19/20) until it was removed. Pools: 30 rooms as before in number (entry 2,
sector_1 2, laser_2 1 (new: the big-door room), sector_3 4, sector_5 6,
sector_7 4, laser_8 3, approach 8); the 28 kept rooms differ only in
`switches`.

Check: `tools/eub_retail_doors_verify.tscn` (new) **1061/1061**: every
retail room with switches (25) found in a seeded run, activated as the game
does, each switch used: each door moves to its proof point in its time (528
moves), both big-door parts turn `dumb.bigdoorclosed`.

## 8. EFB/EUB/ETL drop chances per kill

`mission_drops.gd`'s EFB/EUB/ETL chances were drops per *recorded* enemy
(counting enemies never killed). `research/tools/efb_retail/measure_elite_drops.py`
applies EFF's kill matching (`eff_analysis/measure_drops.py`) to the elite
captures: a kill is an ownerid-1 hostile with hit points and no lifetime that
leaves the client frames before the visit ends (and was not removed by the
server for another reason), or whose server-reported damage reached its hit
points (EUB's teleport spawners are removed with reason INTERNAL when killed,
and drop); a drop is a single CreateLoot within 320 px of its feet,
−150…750 ms after. Damage reports arrive in the damaging player's world
updates, not world 1's.

MEASURED (all sessions, regular rooms of the mission's zone):

| mission | kills | drops/kill (95%) | unmatched single loot | old chance |
| --- | --- | --- | --- | --- |
| EFB | 1708 | 0.478 (0.455–0.502) | 92 / 909 | 0.41 |
| EUB | 1166 | 0.110 (0.093–0.129) | 40 / 168 | 0.19 |
| ETL | 5088 | 0.068 (0.061–0.075) | 31 / 375 | 0.08 |

The rate depends on the enemy: EUB teleport spawners 0.54 (19/35) vs
troopers 0.06 (12/202); ETL's swarming pogo zombies 0.03 (118/3635) vs
tumbles 0.21 (95/443). Our ETL rooms hold no pogo zombies, so one overall
ETL rate would starve them. So `MissionDrops` now has `SPECIES_CHANCE` (each
species killed ≥30 times; 28 species), and a family's `chance` is the pooled
rate of its other species (EFB 0.523, EUB 0.216, ETL 0.049); `roll()` takes
the killed enemy's vid (optional) and `full_run.gd` `_drop_for` passes it.
The mixes (what drops) are unchanged. Caveat: EUB leaves 24% of single-item
loot unmatched, so its true rates may be up to ~0.03 higher.

Check: `mission_drops_verify` **154/154** (new checks: a listed species
drops at its rate in its family and at the family's elsewhere).

## 9. EFF mid/boss arenas: wall strips

MEASURED (`eff_enemy_20261021/*/room-0005`, `room-0008`): retail's mid arena
carries 21–42 terrain pieces and its boss arena 102–131 `forest.ground`. Our
arenas (ForestPack, fireforest/scene.py) draw a one-cell wall shell, emitted
a row at a time, so every vertical edge was a stack of 32 px pieces: 152
(mid) and 497 (boss) on average. With the flag, runs of the same span and vid
in consecutive rows become one strip (`ArenaBuilder.strips`; the run captures
the flag when it is made, because the kernel holds `retail_floors` only while
constructing the run and the arenas are built later). Same cells, so the
same collision and art; the invisible solid rectangles are untouched.

Check: `tools/eff_arena_strips_verify.tscn` (new) **74/74** over 12 seeds:
same shell cells and vids, every other object identical, fewer pieces (mid
152 → 26, boss 497 → 158), both encounters run 10 s.

## 5. ETL recorded floors (added later the same day)

MEASURED (all 40 sessions in `SBPE-Mac-Windows-Parity/etl_captures`): 29
distinct labHard floors (first visit of each `(zoneid, floor)`): 8 entries,
the bulkhead room once, floors 2 and 4 once each, 4 mids, 14 post-mid floors.
All come from busy public games, so each CreateWorld is the room as other
players had left it. What the exporter
(`research/tools/efb_retail/export_etl_floors.py`, modelled on
`export_eub_floors.py`) reads off them:

- **Room age.** Every static object of a room carries one posetime (the
  bulkhead room's 24 fixtures all 17,330 ms), so the walls' posetime is the
  time since the room was made: 0.1–164 s at recording (entries 11.6–164 s,
  post-mid rooms 0.1–25 s).
- **Spawned kinds.** Every hostile kind no reference room starts with was
  created by the server during play (`server_creates` in the data file:
  bulkheads/`bbulkhead` from room age 6.9 s, h/v turrets 3.4 s, thumpers,
  seeker shots, boulders, plant snakes, the mid's pogo zombies, and
  `lab.risingzombie`, 21 creates from 11.8 s: the one in a snapshot paced
  back and forth on its `lab.zombiespawner`, which our runtime keeps static
  as in the reference rooms). The bulkheads' ceiling turrets hang under
  `lab.bulkheadh`. Removed, with everything carrying a `lifetime` (pulses,
  brambles, bullets): 2,314 objects over the kept rooms. Our runtime's
  generators make their own. So `lab.risingzombie` needs no AI.
- **`lab.acid`** (49152×8192, damage 30) lies under a solid `lab.tdoor` with a
  `lab.scover` over both; no server update touched any of them in any of the
  3 visits that hold one. A static hazard: kept, no AI needed.
- **Initial population.** Tumbles with their bramble shields (103 creates
  each, at room age 0.35–1.9 s) and flower droppers (13, 0.16–0.51 s) appear
  while the room is new, so 3 rooms entered under 2 s old were missing part of
  it. FIT: the server's creates/removals up to room age 2 s are replayed onto
  those snapshots (+103 tumbles, +103 shields, +13 flower droppers); a new
  shield is created bare and tied to its tumble by a MOVE update a few ms
  later, which is replayed too.
- **Put back** (INFERRED from the fresh reference rooms): 36 fired invisible
  triggers (`trigger` 0; every reference trigger is 1 or 255) → 1; 3 lobby
  portal use counts → 0; 17 pulse turrets caught mid-slide stand at the top of
  the slide (the runtime's home); 10 lost bramble shields given back at the
  reference's offset for the tumble's facing; 77 damaged hostiles healed to
  their template hitpoints. Per-frame fields removed; a kind whose reference
  objects all start with one animation (seekers, flower droppers, cling
  vines) gets it.
- **Geometry** as the reference's: `lab.wall` written out and the sealed
  exterior filled with `lab.transition`/`lab.external` by the reference's
  rule (`wall_backing.py`, = `fullrun_etl_gen.cpp` `with_wall_backing`),
  in the exporter; spawn marker at the spawn object's feet (the lobby
  portal's on an entry), arrivals the 12800×23040 footprint at each door.
- **Filed** by what the room is: lobby portal → `entry`; boss gate →
  `final_approach`; otherwise the exploration source nearest by floor
  (`sector_2` 2, `sector_3` 4, `sector_4` 6, `sector_5` 7+).
- **Left out** (9, listed in the file's `left_out`): the 4 mids (the
  reference keeps its encounter); the bulkhead room (same walls and doors as
  the reference's bulkhead rooms, recorded mid-challenge); one thin entry
  (20261101-153816, 113.8 s old, 16,120 hostile hp under half the reference
  entry's 45,760); and the 3 rooms with **`lab.creepingmold`** (10,000 hp,
  256×48 px, creeps sideways about 19,000 mp/s and turns; three arms of 7
  `lab.armsegment` lerped between an `armsegmentbase` (one with 5,000 hp) and
  an `armsegmentend` that the server moves): our runtime has no AI for it.
  The thin rule uses the source's reference room as the fresh yardstick, not
  a median of fresh recordings as EFB's does: the recorded fresh ETL rooms are
  all post-mid and hold 1.3–7× the reference room's hit points depending on
  the layout (one 3.5 s old with nothing damaged held a quarter of another's),
  so a median of them would call the reference room itself thin.

Pools (reference + retail): entry 1+7, sector_2 1+1, sector_3 1+1,
sector_4 1+5, sector_5 1+4, final_approach 1+2 (20 rooms, 265 KB gz,
`game/data/world/etl_run/retail-floors.json.gz`); bulkheads, mid and boss
unchanged.

Runtime (`native/src/fullrun_etl_gen.cpp`), with `retail_floors` only:
`BasePack::load` (run construction, where the kernel holds the flag) appends
the rows to their sources; a retail room is used as recorded (no module
replacement); `make_plan` gives each node of a source with several rooms one
it has not had in this run (stream `etl-route-rooms-v1:<seed>`,
`layout_index` on the node, so the earlier draws are unchanged and every
kernel of the run builds the same rooms); `materialize` names the recorded
room (`metadata.source_variant`, variant `<retail>-instance-<role>`).

Checks (Mac `template_debug` built from the whole current tree in a scratch
copy of `native/`, run on a fresh copy of `game/`, then installed to
`game/bin` by copy + `mv -f`, 14:09, sha256 41f1f2f1…):

| check | result |
| --- | --- |
| `full_run_native_verify --maps=etl_run` | `etl_run` 3,021 + `etl_run_combat` 58,221 replies identical |
| `efb_retail_floors_verify --map=etl_run` (now takes etl_run: 150 seeds with the flag, 40 without) | 181/181: none drawn without the flag; all 20 drawn under their source with entries and doors leading to rooms of the run; each stepped 10 s |
| `full_run_route_variety_verify` (new ETL checks) | 771/771: reference assigns no layouts; retail 1,820 assigned, no room twice in a run; 164 rooms built from their node's source |
| `etl_run_game_verify` | 22/22 |

The first build failed the replay (`generate_room entry`: module fingerprint
mismatch): `room["variant"]` on a reference room, which has none, added a
null key before the generator hashed it; it reads with `get` now.

Stale: Mac `template_release`, Windows and Web libraries not rebuilt.

## Not done

- **ETL creeping mold.** DONE 2026-11-21: measured and given its AI, the 4
  mold rooms are in the pools (`ETL_RETAIL_MECHANICS_2026-11-21.md`). Was:
  `lab.creepingmold` with its `lab.armsegment` arms
  has no AI in `fullrun_etl_live.cpp`; the 3 recorded rooms holding one
  (20261101-214541 visits 3 and 4, 20261105-222012 visit 4: two of the five
  recorded final approaches) are left out. Measure its creep and arm reach
  from those visits' frames, add the AI, then drop it from the exporter's
  `UNHANDLED`. Follow-up.
- **6. `ice.minicrossbeast`.** Still dropped from EFB floor 4 (7 recorded, 4
  kills); its AI needs measuring against the Crossbeast controller. Follow-up.
- EUB `eub_run_combat` transcript differs at reply 26912 (boss hp 75000 vs
  74880). **Pre-existing**: the same failure with the library that was in
  `game/bin` before any of this (checked on an untouched clone); likely the
  uncommitted `fullrun_dumb_boss.cpp` work. Not touched here.
- Reference EUB rooms' 16 switches without recorded proofs still use the
  runtime's vertical-only fallback (`fullrun_eub_live.cpp`); the recorded
  rule says diagonal. Left as is (shared fallback, outside the retail data).
- EFF Trooper rooms are whole recorded rooms (4 layouts). Retail builds them
  from parts (entry part, pit/ledge middles, exit part); a parts generator
  would give more variety.

## Checks (final library, 2026-11-09 11:53)

Mac `template_debug` rebuilt from the whole current tree (other sessions'
EGY port, Cathedral boss and server work included) in a scratch copy of
`native/`, installed to `game/bin` by copy + `mv -f` (sha256 a333b089…).
Run on a fresh copy of `game/` with that library:

| check | result |
| --- | --- |
| `full_run_native_verify --maps=efb_run,eff_run,eub_run,etl_run` | efb 2,115 + 26,415; eff 2,417 + 30,817; eub 2,719; etl 3,021 + 58,221 identical; `eub_run_combat` fails at 26912 (pre-existing, see above) |
| `eff_trooper_rooms_verify` | 97/97 |
| `eff_arena_strips_verify` | 74/74 |
| `efb_retail_floors_verify` | 264/264 (30 rooms) |
| `efb_retail_floors_verify --map=eub_run` | 278/278 (30 rooms) |
| `eub_retail_doors_verify` | 1061/1061 |
| `full_run_route_variety_verify` | 604/604 |
| `mission_drops_verify` | 154/154 |
| `efb/eff/eub/etl_run_game_verify` | 22/22 each |
| `full_run_playable_verify --map=eub_run` / `--map=eff_run` | 388/388 / 358/358 |

Stale: the Mac `template_release`, Windows and Web libraries in `game/bin`
were not rebuilt; they lack these changes until the next build.

## Files

New: `research/tools/eff_retail/export_trooper_rooms.py`,
`research/tools/efb_retail/measure_elite_drops.py`,
`game/data/world/eff_run/retail-approach.json.gz`,
`game/tools/{eff_trooper_rooms,eff_arena_strips,eub_retail_doors,full_run_route_variety}_verify.{gd,tscn}`.
Changed: `native/src/fullrun_eff_gen.{cpp,h}`, `fullrun_eff_live.cpp`,
`fullrun_eub_gen.cpp`, `fullrun_eub_live.cpp` (one block in `interact`),
`fullrun_etl_gen.cpp`, `fullrun_efb.cpp` (comment),
`research/tools/efb_retail/export_floors.py`, `export_eub_floors.py`,
`game/data/world/efb_run/retail-floors.json.gz`,
`game/data/world/eub_run/retail-floors.json.gz`,
`game/scripts/world/mission_drops.gd`, `game/scripts/missions/full_run.gd`
(`_drop_for` passes the vid), `game/tools/mission_drops_verify.gd`,
`research/docs/EFB_RETAIL_FLOORS.md`, `EFF_ENEMY_BEHAVIOUR.md`.
Item 5 (later): new `research/tools/efb_retail/export_etl_floors.py`,
`game/data/world/etl_run/retail-floors.json.gz`; changed
`native/src/fullrun_etl_gen.cpp`, `game/tools/efb_retail_floors_verify.gd`,
`game/tools/full_run_route_variety_verify.gd`,
`research/docs/EFB_RETAIL_FLOORS.md`.


## Boss hp publication (requested later the same day)

USER-REPORTED (2026-11-09): "some bosses have wayyyy to much health like eff's
second stage has 1 million health" (SBPE's `show_hp` on the Oracle
original-client server). Damage-gated stages counted damage themselves and
published a placeholder (EFF mid/boss: a flat 1000 per stage; EFB boss: 1 on
every hit); once the client had hit a placeholder to 0 (or it sat at 1),
`game/server/retail_game.gd` `_pool_gated` gave it a 1,000,000 pool.

- `Pack::game` (`fullrun_run.h`): the run's init carried `retail_floors`, read
  when the pack is made (the game and the original-client server; never the
  transcripts).
- EFF mid and boss (`fullrun_forest.cpp`): with it, each hit publishes
  `max(1, required_damage - damage)`, and each stage starts at its
  `required_damage` (1000 in both arenas today).
- EFB boss (`fullrun_ice.cpp`, the small/large forms; the Crossbeast mid already
  published `max(1, required - damage)`): body and horn start at their
  damage, the large form at its `required_damage`, and each hit publishes what
  is left of the phase, never below 1.
- The SC head (`fullrun_sc_boss.cpp`, `1 - damage`): done by the session
  editing that file (`live_hp`, `publish_head_hp`).
- The Graveyard mid's Seekers (GDScript, `game/scripts/missions/hulk_mid.gd`,
  the standalone hulk_mid and egy_run's mid; the EGY C++ port has no gated
  objects): they published their template's 1 while counting stage 1 to
  `first_damage` (30000) and stage 2 to `remaining_damage` (10000). Now they
  start at 30000, each hit and each stage start publishes what is left, never
  below 1 (the time gates, 50/70 s, can hold them at 1). Not behind the flag:
  no transcript covers this GDScript, and `world_native_verify` runs it on both
  sides. Checks: `tools/seeker_hp_verify.tscn` (new) 6/6, `boss_rapid_verify`
  89/89, `egy_run_game_verify` 47/47, `world_native_verify --maps=hulk_mid` 1/1.

Check: `tools/boss_hp_publish_verify.tscn` (new) 9/9: with the flag the EFF
mid and boss publish 850, 700, ... then 1 for 150-damage hits and the EFB
boss's small form a falling hp; without it the reference values stay (EFF
nothing, EFB 1). Not checked against the original client (not launched here).
