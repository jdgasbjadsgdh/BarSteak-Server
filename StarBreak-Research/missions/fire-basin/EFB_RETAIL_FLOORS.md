# EFB retail floors

USER-STATED (2026-11-04): the user asked to "use the data I've collected for
eub, efb, evq to make improvements" and chose **EFB retail floors**: the floors
the user recorded on the live Elite Frozen Blight join our floor pools, in game
only, so the recorded worker transcripts still replay identically.

## What the captures show

Source: the SBPE native elite capture recorder (`capture.sbc.gz`, record magic
SBEFB001/SBEVQ001/SBEUB001), decoded with
`research/tools/sbpe_mac_elite/export_capture.py`.

| Mission | Runs | Floors seen | Notes |
| --- | --- | --- | --- |
| EFB (iceHard) | 16 | 0-5, mid on floor 3, ice_boss (2 runs) | same role order as ours |
| EUB | 18 | 0-9, dumb_boss | floor 4 wave chamber 7/7, floor 6 bouncing-betty mid 6/7, floor 8 small fixed/laser rooms; roughly what we already randomize |
| EVQ (cityHard) | 12 | 0-7, city_boss | we have no EVQ full run |

EFB role to floor: entry = 0 (ice1), sector_1 = 1 (ice2), sector_2 = 2 (ice3),
mid = 3 Crossbeast (ice4), sector_3 = 4 (ice4), final_approach = 5 (ice5),
boss = ice_boss (ice6). The captured worldprops/decoration match the reference
rooms' exactly once their keys are underscored (checked ice1-ice6).

Where our floors differed: the reference pack has 12 retail rooms for floors
0-5, so every floor repeated a handful of layouts. Retail floor 2 is mostly
tunneler/rdino/yetikong rooms where ours were iturret/bug/maxethrower, and
retail has long corridor floors (e.g. 14368x1088) we never generated.

## What changed

- `research/tools/efb_retail/export_floors.py` (offline): each run's first
  visit of floors 0, 1, 2, 4, 5 becomes an `efb-native-room-v1` recipe, the
  same shape as `data/world/efb_run/rooms/*.json.gz`:
  - transient pose fields removed; shots in flight dropped (`ice.spine`,
    `ice.shard`, `ice.maxe`, `ice.mrang`, `ice.miteball`, `ice.throwball`,
    `ice.crosspart`, `ice.crossx`, `ice.crossseed`);
  - doors, entries, arrival points (`x + w//2 - 5120, y + h - 20480`), spawn
    marker (max id + 1000), lobby portal on floor 0, the disabled way back on
    floor 4 and the boss gate on floor 5 derived as the reference rooms have
    them;
  - variant `retail-<sha256[:16]>`, `metadata.generation.mode =
    "retail-capture"`, `metadata.source.fresh`.
  Output: `game/data/world/efb_run/retail-floors.json.gz`
  (`efb-retail-floors-v1`, gzip with mtime 0, about 105 KB). Regenerate with
  `python3 -I research/tools/efb_retail/export_floors.py <efb_captures>`.
- `native/src/fullrun_efb.cpp`: with `retail_floors` on, `EfbRunPack` appends
  the retail rows to each floor's pool and uses a retail room exactly as
  recorded (no generator pass).
- `native/src/fullrun_kernel.*`: `retail_floors` is read from the
  init/init_generation command. The worker transcripts never send it, so
  `full_run_native_verify` replays the reference unchanged.
- `game/scripts/world/native_run_bridge.gd`: every launch sends
  `retail_floors: RETAIL_FLOORS` (true), so the host's generator and each AI
  bridge build the same rooms.

## Pool sizes after the change

| Floor | Role | Retail rooms added |
| --- | --- | --- |
| 0 | entry | 15 |
| 1 | sector_1 | 10 |
| 2 | sector_2 | 7 |
| 4 | sector_3 | 3 |
| 5 | final_approach | 3 |

38 rooms, 16 recorded fresh.

## Verification

- `tools/efb_retail_floors_verify.tscn`: over 600 seeds, no retail room is
  drawn without `retail_floors`; with it all 38 are drawn on their own floor,
  each has entries and doors leading to a real role (or the lobby), and each
  is activated with `init` and stepped for ten seconds without error
  (273/273).
- `tools/efb_run_game_verify.tscn`: the run in game on the native bridge,
  22/22.
- `tools/full_run_native_verify.gd`: the worker transcripts replay
  identically (they never send `retail_floors`).

## Caveats

- 22 rooms were entered after the server had started them (a rejoin: hostiles
  already have `posetime`). They are kept for their layouts with
  `fresh: false`; damaged hostiles are healed to full HP (bug 40, dwall 450,
  iturret 40, mites 45, rdino 600, spiner 40, tunneler 200, yetikong 500), but
  anything already killed is missing.
- `ice.minicrossbeast` (floor 4) was dropped: we had no AI for it.
  2026-11-09: it has one now and its rooms keep it ("Minicrossbeast AI" below).
- The mid (Crossbeast) and boss rooms are unchanged.

## Elite Undercity (EUB), 2026-11-05

USER-STATED (2026-11-05): "Continue to the other maps".

EUB runs a typed route (`route.EubRoutePlanner`): each numbered room is an
entrance, exploration, fixed-pattern, wave, mid or approach room, built from a
reference source room (`entry`, `sector_1/3/5/7`, `laser_2/8`, `approach`, ...)
and renamed into the run. Retail rooms therefore join a *source room's* list,
not a floor number:

| Recorded floor | Filed under | Rooms |
| --- | --- | --- |
| lobby-portal floor (0) | `entry` (entrance) | 2 |
| 1 | `sector_1` (exploration) | 3 |
| 3 | `sector_3` (exploration) | 4 |
| 5 | `sector_5` (exploration) | 6 |
| 7 | `sector_7` (exploration) | 4 |
| small two-door rooms (6, 8) | `laser_8` (fixed pattern) | 3 |
| boss-gate floor (7 or 9) | `approach` | 8 |

30 rooms, 6 recorded fresh; `game/data/world/eub_run/retail-floors.json.gz`
(`eub-retail-floors-v1`, about 95 KB), written by
`research/tools/efb_retail/export_eub_floors.py`.

- Left out: the closed-door arenas (wave chamber, bouncing-betty mid, the
  extra wave): the route keeps the reference's encounter rooms. One floor-2
  room with a `dumb.bigdoor` (no handling in our runtime) is left out too.
- Recipes are the reference's `eub-run-room-content-v1`: doors lead to the
  source room's neighbours on the reference route, which the typed route
  renames as it does the reference's; arrivals stand the player footprint at
  each door's bottom centre; spawn marker at max id + 1; bounds the walls'
  box; `dumb.wall` normalized as the reference does (boundsworld, isinternal
  false, z 60).
- Mechanics: telepad pairs come straight from each pad anchor's teleport
  target (328 pairs); switches (262) are linked to the nearest door pair,
  `unverified-linkage` like several reference switches (the runtime opens the
  pair by its height when there is no recorded opening).
- Rejoined rooms: shots, flames, teleport effects and other `lifetime`
  objects removed; spawned hostiles no reference room starts with (drones,
  bettys) removed; used switches set back to `dumb.switchopen` and their door
  pairs closed again about their centre (12 rooms; checked against the
  reference's recorded openings, which this reverses exactly); used telepads
  back to `dumb.telepad`; damaged hostiles healed to template hitpoints.
- Kernel: `fullrun_eub_gen.cpp` `BasePack` appends the rows when
  `retail_floors` is on and uses a retail room unchanged (no module assembly).
  Index 0 of each list stays the reference room, whose fingerprint the typed
  pool checks.
- Verify: `tools/efb_retail_floors_verify.tscn -- --map=eub_run` (277/277:
  none drawn over 100 seeds without the flag; with it, all 30 drawn over 300
  seeds under their source room, every door leading to a room of the run with
  an arrival, each activated and stepped ten seconds);
  `tools/full_run_playable_verify.tscn -- --map=eub_run` (256/256);
  `full_run_native_verify` still replays all 12 transcripts identically.

### ETL and EFF

2026-11-21: ETL's pools are now 45 recorded rooms from both capture sets, with
the creeping mold, barricades, rising zombies and retail AI cadences
(`ETL_RETAIL_MECHANICS_2026-11-21.md`); the bullets below are the 2026-11-09 state.

- ETL (labHard, 24 floors recorded): every recorded floor is a rejoin, and
  they are full of lab mechanics no reference ETL room has and our runtime has
  no AI for (bulkheads, `lab.turreth`/`turretv`, thumpers, electricity,
  brambles, plant snakes). Not added.
  CORRECTION (2026-11-09, FULL_RUN_IMPROVEMENTS_2026-11-09.md):
  `fullrun_etl_live.cpp` does handle bulkheads, `lab.turreth`/`turretv`,
  thumpers, electricity, brambles and plant snakes; the recorded floors' kinds
  with no handling are `lab.armsegment` (+ its base/end), `lab.creepingmold`,
  `lab.acid` and `lab.risingzombie`. Still not added.
  ADDED (2026-11-09, FULL_RUN_IMPROVEMENTS_2026-11-09.md section 5,
  `export_etl_floors.py`): 20 recorded rooms, cleaned of what other players
  had done to them. `lab.risingzombie` turned out to be a spawner child
  (removed) and `lab.acid` a static hazard (kept); the 3 rooms with the
  creeping mold and its arm segments are left out.
- EFF (forestHard, 43 floors): the user's stated design for EFF is floors put
  together from suitable parts ("With other maps like eff and efc, the game
  puts together each floor based on the suitable parts"), and these
  2026-10-20/21 captures are already the evidence behind EFF's modules
  (EFF_CAPTURE_FINDINGS.md). Whole retail rooms would bypass that. Not added.

## Follow-ups

- ~~AI for `ice.minicrossbeast`, then keep it in floor-4 rooms.~~ Done 2026-11-09 (below).
- AI for `lab.creepingmold` and its arm segments, then add the 3 recorded
  ETL rooms that hold one (done for the rest, see above).
- ~~An EVQ full run from the 12 recorded cityHard runs.~~ Done 2026-11-13: evq_run (research/docs/EVQ_RUN_2026-11-13.md).
- Re-record the rejoined floors fresh to restore their full populations.

## Update 2026-11-09 (research/docs/FULL_RUN_IMPROVEMENTS_2026-11-09.md)

- EFB: rejoined rooms holding under half their floor's fresh median hostile
  hit points are left out (9, listed in the file's `left_out`), and the fresh
  floor 0 of 20261105-221421 is added: 30 rooms (entry 13, sector_1 8,
  sector_2 4, sector_3 3, final_approach 2).
- EUB: every recorded switch use now gives that switch's real doors and door
  moves (94 switches `measured`; the nearest-pair guess matched all 94); the
  other 178 get the nearest pair and the recorded door rule (top door
  (+16384, -h), bottom (-16384, +h), 1000 ms, mirrored for facing 180; 190/190
  recorded moves). `dumb.bigdoor` is handled (3000 ms, vid
  `dumb.bigdoorclosed`, animprops {0, 2508}), so the floor-2 big-door room of
  20261102-134251 is now a `laser_2` (fixed-pattern) room. Rooms with no
  hostile at all (entered after being cleared) are left out. 30 rooms (entry
  2, sector_1 2, laser_2 1, sector_3 4, sector_5 6, sector_7 4, laser_8 3,
  approach 8).
- EFF: floor 6 now draws the user's recorded Trooper rooms (in game, 5 in 7);
  see the improvements doc.


## Minicrossbeast AI (2026-11-09)

The floor-4 (`sector_3`) rooms of two recorded runs hold `ice.minicrossbeast`,
which no reference room has: 1 in 20261101-144851 (fresh) and 6 in
20261104-151546 (rejoin). The exporter used to drop it. It now has a
controller in the C++ runtime, `MiniCrossbeasts` in
`native/src/fullrun_efb_live.cpp`, derived from the Crossbeast mid
(`fullrun_ice.cpp` `MidController`) and fitted to those two rooms
(server events and 30 Hz frames of `room-0005` in each session, decoded
with `research/tools/sbpe_mac_elite/export_capture.py`): 32 edge attacks,
29 move decisions, 20 seeds, 21 bursts, 5 kills reported by players.

| | Retail minicrossbeast | Crossbeast (mid) | Controller | |
| --- | --- | --- | --- | --- |
| Body | 39936 x 25600 mp (156 x 100 px), facing 0/180, damage 20, `soundprefix` `ice.crossbeast` | 224 x 144 px | the recorded object | MEASURED |
| Hit points | 200 (7/7); the server flips `REMOVETYPE` to 1 in the update where players' reported damage crosses 200 (5/5: at 204, 208, 208, 226, 228), and the next hit removes it (client-side kill) | 3 x 1000 | 200, dies at 200 damage | MEASURED |
| Wake-up | walks from the room's first ticks, player 1792 px away | waits for a player | no gate | MEASURED |
| Walk | +78 mp per server ms rightwards, -79 leftwards, every leg (whole mp per ms: a floored ~78.5) | 79 mp/ms | 78500 mp/s | MEASURED / FIT |
| Row end | turns at a wall (exact) or a ledge's end (up to 2450 mp over it: one 50 ms server step) | clamps to the run | clamps; a body up to 4096 mp over its row still stands | MEASURED |
| Edge attack | facing flips and pose 4 in the same update | same | same | MEASURED |
| Decision | 1.02 s after the edge (seeds at .98-1.10 s, median 1.02; drops at 1.011/1.025 s) | 3 seeds at 1.03 s + .21 s steps, moves at 2.5 s | 1.02 s | FIT |
| Seed or not | one seed iff the nearest player is within ~1000 px of its centre at the decision (one-player session: seeded at 382-898 px, 5/5; none at >= 1053 px, 0/10); never two in one attack | always 3 | 1000 px | FIT |
| After a seed | another decision period (seed -> drop 1.011/1.025 s, seed -> walk 1.054-1.096 s) | | 1.02 s | FIT |
| Walk resume | walk pose 45 ms after where a drop would land (median 1.065 vs 1.02 s) | | .045 s | FIT |
| Moves | drop a row in 4 of 9 decisions with a free row below; jump up in 0 of 13 with a free row above | walk / up / down, even | walk or drop, even (no up) | MEASURED / FIT |
| Drop | pose 1, from rest, 340000 mp/s^2 (1328.125 px/s^2), 40960 mp (160 px), 500-530 ms; pose 4 then 5 46-55 ms later | same | same | MEASURED |
| Seed start | centred over the body, 16 px above it: (61-62, -16) px from its top-left, 20/20 | (x + 96, y - 16): centred | centred, 16 px above | MEASURED |
| Seed velocity | `MOVE` vel in 1/256 mp per ms: vx -123..195 px/s, about 0.10 x the player's dx (residual sd 71 px/s); vy -583..-154 px/s, not related to the player's height (slope 0.04); two vx exactly 0 | aimed with a 1.4-2.5 s flight, vx +-230, vy -600..-150 | vx = 0.10 dx + U(-125, 125), +-230; vy U(-600, -150) | FIT |
| Seed fall | `yaccel` 20 = 78125 mp/s^2 (305.18 px/s^2) | 305.18 px/s^2 | same | MEASURED |
| Seed end | bursts at its 2500 ms lifetime (17/20, destroy reason LIFETIME at 2.55 s) or on a solid (3/20 at .56-1.26 s, reason INTERNAL, all while rising); no ledge landings | also anchors on a ledge half the time | lifetime or solid, reason INTERNAL; passes ledges | MEASURED |
| Burst | `ice.crossx` (48 px, lifetime 500) centred on the seed, no creator; `ice.crosspart` arms (48 px, lifetime 600, facing 90/180/270, 0 omitted) at 32 px then every 48 px, order 0/90/180/270; an arm stops at a solid | same | same | MEASURED |
| Arm timer | 200 ms, re-armed at the server tick it fires (gaps 201-255 ms; first ring 206-253 ms) | fixed .21 s | .2 s from the firing step | MEASURED |
| Arm life | arms grew for up to 11.9 s (55 rings) and only ever ended blocked | 10 s | 12 s bound | FIT |
| Sounds | `ice.crossseed` on each seed, `ice.crossx` on each burst (21/21) | same | same | MEASURED |

Not reproduced (wire details of the retail server, no gameplay effect here):
the `PROPERTY_Y` (5) int it sends with a drop's pose 1 (the body's y in px);
the client-side kill after `REMOVETYPE` 1 (our server removes it at 200);
seeds' client-predicted `MOVE` velocity (ours are moved every step like the
room's other shots); one rejoined minicrossbeast that rode a moving platform
(`MOVE_TO` relative positions) is simulated on fixed rows only.

Changes:

- `native/src/fullrun_efb_live.cpp`: `MiniCrossbeasts` (constants in
  `namespace minicross`, each labelled), owned by `ExplorationEnemies`: the
  family `minicross`, kills through the existing damage/supply path, seeds'
  lifetime bursts through `expire`, status `enemies.minicrossbeasts`
  (alive, states, seeds, rays, counts). No reference room holds one, so the
  worker transcripts never reach it.
- `research/tools/efb_retail/export_floors.py`: `UNSUPPORTED` is empty;
  `FULL_HP` has `ice.minicrossbeast` 200. Re-exported: only the two
  `sector_3` rooms changed (1 and 6 minicrossbeasts added, variants
  `retail-81ae4bd0f29f985f` and `retail-8d1449b34729ddaf`); every other room,
  the counts (13/8/4/3/2) and `left_out` are identical.
- `game/tools/efb_minicrossbeast_verify.{gd,tscn}` (new).

Verification (2026-11-09, on the installed `game/bin` macOS debug library,
sha1 8f2054bbaf2c; all six libraries rebuilt with this change):

- `tools/efb_minicrossbeast_verify.tscn`: **43/43**. Both recorded rooms are
  drawn with `retail_floors` (seeds 3 and 14) and no minicrossbeast is drawn
  without it (300 seeds); stepped 40 s with a player within 1000 px, every one
  of the 7 walks (median 78500 mp/s), turns and attacks at its row's end, and
  seeds burst into `ice.crossx` and arms (1-mini room: 7 attacks, 1 drop, 3
  seeds, 345 arm parts; 6-mini room: 46 attacks, 8 drops, 19 seeds, 1628
  parts); with no player within 1000 px they attack but throw nothing; 199
  damage leaves one standing and the 200th point kills it.
- `tools/efb_retail_floors_verify.tscn`: 264/264 (30 rooms stepped).
- `tools/efb_run_game_verify.tscn`: 22/22.
- `tools/full_run_native_verify.gd -- --maps=efb_run`: efb_run 2115 and
  efb_run_combat 26415 replies identical (no reference room holds one).
