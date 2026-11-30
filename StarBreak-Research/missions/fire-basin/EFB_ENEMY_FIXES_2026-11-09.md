# EFB room enemies: bats, fire heads, turret bases, traps (2026-11-09)

USER-REPORTED (2026-11-09), playing the Elite Frozen Blight:

- "the bat ai in efb s very off"
- "the spawner traps don't work, the guys who shoot fireballs should only be
  able to shoot left or right"
- "killing hte plant guys attached to the walls leaves their veins behind"

All four live in the C++ room runtime, `native/src/fullrun_efb_live.cpp`
(`ExplorationEnemies`, `ExplorationMechanics`), which ports the reference
worker. Each correction is measured from the user's retail captures (all 44
sessions in `~/Downloads/SBPE-Mac-Windows-Parity/efb_captures`, server-world
events plus 30 Hz frames, decoded with
`research/tools/sbpe_mac_elite/export_capture.py`) and applies **in game
only**: `EfbRunPack` keeps the kernel's `retail_floors` flag as `game_rules`
and hands it to `efb::exploration`. The game sends the flag on every launch;
the recorded worker transcripts never do, so they replay the reference
unchanged. The numbers are in `namespace game` in the source, each labelled.

## Bats (`ice.bug`)

Ours (the reference): flutter sideways at a constant 32500 mp/s with random
vertical legs within 160 px of home, turning at walls.

Retail, MEASURED over 1063 bat tracks (170245 server steps, floors 0, 1, 4):

| | Retail | Now (game) | |
| --- | --- | --- | --- |
| Wake-up | first move with the nearest player at 551/989/1730 px (p10/50/90) | the existing 1000 px wake-up | MEASURED |
| Steering | accelerates toward the nearest player's centre: angle to the player median 0 deg (quartiles -21..18) | same | MEASURED |
| Acceleration | median 30000 mp/s^2 over accelerating, uncapped steps (quartiles 28284-31623) | 30000 | FIT |
| Top speed | mode 68000-68500 mp/s (~266 px/s) | 68250 | FIT |
| Out of range | steering stops past ~2600 px (share of steps steering 0.54 at 2250-2500 px, 0.29 at 2500-2750, 0.03 at 2750-3000); it coasts | 2600 px | FIT |
| Walls | the blocked part of the flight stops; it slides on | same (axis by axis) | MEASURED |
| Facing | turns to the player's side (1171 of 1365 changes), not the flight's | same | MEASURED |
| Pose | 2 <-> 3 with no tie to the flight (dwell p10/50/90 0.98/2.1/5.3 s) | a new pose every U(1, 3.5) s | FIT |

Creator-less `ice.bug` creates in retail (414) are not spawns: they appear
nowhere near any trap or nest object (the server streams existing objects
as players approach).

## Fire heads (`ice.rdino`)

Ours (the reference) aimed each `ice.fhead` at the player. Retail (70/70
heads): facing 3 or 177 and velocity (+-14979, 785) in 1/256 mp per ms, i.e.
the same 58593.75 mp/s, 3 degrees below the horizontal, on the dino's facing
side (it already turns to the player before breathing). Now the head flies
along the rdino's facing at 3 or 177 degrees; the body segments follow it as
before.

## Wall turrets (`ice.iturret`) and their bases (`ice.iturretb`)

Every base in the recordings is concentric with a turret (base at the
turret's position - (14336, 14336) mp: 331/331), and the server removes the
base, reason INTERNAL, in the same update its turret dies (95/95, 0 ms
apart). Ours left the base. Now a dying turret takes its concentric base with
it.

## Ambush traps (`ice.sambush`, `ice.lambush`)

"Spawner traps": the only spawning traps in the recordings are the egg sacs
(`ice.sambush`, facing 90 on a ceiling or 270 on a floor; 430 eggs) and the
large ambush (`ice.lambush`, 55 walls). Measured from each trap's show
(DRAW true): it plays its anim at once (1650 / 900 ms); an `ice.sambush`
drops one `ice.miteball` (32 px above or below its centre, by facing) at a
median 1.08 s (ours 1.056 s), the egg falls, lands (pose 4) and
hatches a mite; an `ice.lambush` raises an `ice.dwall` centred 128 px above
it at 0.48-0.62 s (ours 0.9 s). Then the server removes the spent trap
(INTERNAL): `ice.sambush` at 1.62-1.73 s (391/413), `ice.lambush` at
0.89-0.98 s (54/56). Ours only hid it.

Now (game): the large trap's wall comes at 0.55 s, spent traps are removed
at 1.68 s / 0.92 s, and a trap fires from 600 px (below).

USER-REPORTED (follow-up): "No mites come out sometimes, and the walls never
come down".

- **Traps too high to fire.** The reference wakes a trap with a player within
  480 px of its centre. 29 ceiling traps of the recorded rooms and 20 of the
  reference's sit 480-600 px above a standing player (height above a standing
  player's centre: retail rooms p50 248, max 504 px; reference p50 472, max
  600 px), so walking beneath them never fires them: no egg, no mite.
  MEASURED: retail fired single ceiling traps with the player up to 513 px
  below and up to 966 px to the side (166 triggers within 1000 px; nearest
  player at 161/412/1363 px p10/50/90 over all 363 trigger groups). FIT: 600
  px in game, the highest trap in our rooms. Otherwise every egg hatches: all
  1658 eggs of a kernel sweep (12 seeds x 5 rooms, every trap fired), and
  every egg in the game itself (48/48). Eggs can also be shot (45 hp): 20 of
  453 recorded eggs were killed by players before hatching.
- **Walls that could not be shot.** `ice.dwall` (450 hp, armor 50) is solid
  terrain. A player shot stops on solid terrain and damages it only on the
  generator layer 6 (`scripts/projectile.gd`, as the EGY generators are), so
  every shot stopped on the wall without hurting it. Retail players shot 24
  walls down (hits of 3-19 after armor, reason HITPOINTS); the server never
  removes them itself. Now `scripts/world/world_object.gd` puts an
  `ice.dwall`'s body on layer 6 too (`SHOT_DOWN_WALLS`); it comes down to 15
  shots of 60. The other damageable solids in the game (city barricades, hulk
  conduits, cave boss segments, SC platforms) are left as they were.

## Checks

- `tools/efb_enemy_fixes_verify.tscn` (new): **35/35**, with the game flag
  and without it (the reference): bats close on a player 600 px away, reach
  more than 50000 but at most 68250 mp/s and face it (reference: at most
  32500 mp/s); fire heads only 3/177 degrees with the player above (reference
  aims); the turret's base goes in the update it dies (reference leaves it);
  `ice.sambush` drops an egg and goes 1.68 s after showing, `ice.lambush`
  walls at .55 s and goes at .92 s (reference: kept, wall at .9 s).
- `tools/full_run_native_verify.gd -- --maps=efb_run`: efb_run 2115 and
  efb_run_combat 26415 replies identical.
- Follow-up: `tools/efb_enemy_fixes_verify.tscn` **37/37** (adds: a ceiling
  trap fires with the player 550 px below in game, not in the reference);
  `tools/efb_wall_shot_verify.tscn` (new, in game) **11/11**: every risen
  wall's body is on layer 6 and real player projectiles bring walls down (15
  shots); `efb_run_game_verify` 22/22; `full_run_native_verify` efb_run 2115 +
  26415 identical.
- On the installed library: `tools/efb_run_game_verify.tscn` **22/22**,
  `tools/efb_retail_floors_verify.tscn` **264/264**,
  `tools/efb_minicrossbeast_verify.tscn` **43/43**.

Libraries: all six rebuilt from the shared source as of ~15:05 (everyone's
edits then, including the hosting session's `--profiles` server change) in a
scratch copy of `native/` with `out_dir=`, installed by copy + `mv -f`.
Later edits by other sessions (`fullrun_forest.cpp`, `fullrun_ice.cpp`,
`fullrun_run.h`, `starbreak_server.*` after 15:05) are not in them.

## 2026-11-10: trap walls that never came down; the boss through the gate

USER-REPORTED (shared server, original Mac client): "walls still dont come
down in efb for traps" and "the efb boss can go through the blue wall on the
right".

**Trap walls fall.** MEASURED (all 71 `ice.dwall` of the 44 EFB sessions,
`efb_captures`): the live server makes the wall where ours does (the ceiling
trap's x + 16 px, 96 px above its top, i.e. inside the ceiling) and then
*drops* it: a moveto every tick, 950 / 2900 / 4850 / 6800 mp, then 8000-8800
mp a 50 ms tick (1/2 g t^2 from rest, g ~ 780000 mp/s^2, capped at 160000
mp/s), until it stands on the floor 112-144 px lower, 0.43-0.66 s after it
was made; then POSE 4. Ours never moved, so the wall stayed in the ceiling
and the way was never closed: it never "came down". The earlier reading
("can't be shot") was a second, real Godot-side gap; on the original-client
path the server already credited hits on the wall (MEASURED with synthetic
clients, solo and two players: reason-2 destroy to both). Still MEASURED: a
wall leaves for good only to players' shots (every untouched wall lasted
until its room was left; 16 server removals, all HITPOINTS).
Now (`native/src/fullrun_efb_live.cpp`, game rules): a large trap's wall
gets a falling body (`game::WALL_GRAVITY` 780000, `Terrain::step`'s 160000
terminal speed), lands on the floor and takes POSE 4. Ours: 975 / 2925 /
4875 / 6825 then 8000 mp a tick, 142-144 px in 0.57-0.64 s.

**The boss stays left of its gate.** `bound_pack` took the arena's right
edge from the floor, which in efb_run's boss room runs on under the blue
`ice.fwall` (the gate that opens on the boss's death) into the portal's
alcove, 352 px further; the large boss's walk keeps only to
[left + 64, right - 64 - width], so it walked through the gate. MEASURED (the
captures' four boss rooms, both layouts): the boss's right edge peaks one
walk step short of the fwall less 64 px (1004330 mp, fwall at 1024000), the
king mite stops at the fwall and no spike falls right of it; the reference's
own `ice_boss` scene has right = the fwall's x (5664 px). Now
(`native/src/fullrun_ice.cpp` `gate_bound`, the game's run only): right =
the gate's left edge.

Checks (new library built from the shared source in a scratch copy, run
through an overlay project; `game/bin` not swapped):
- `research/tools/wire/efb_trap_wall_wire_check.py` (new): before 5 FAIL (no
  fall), after PASS, also `--players 2` PASS.
- `research/tools/wire/efb_boss_gate_wire_check.py` (new): before FAIL (the
  boss's right edge at 1604339, 109 px past the fwall at 1548288, in 45 s),
  after PASS (stops at 1531904 = fwall - 64 px).
- `tools/efb_enemy_fixes_verify.tscn` 37/37, `tools/efb_wall_shot_verify.tscn`
  6/6 (as before), `efb_run_game_verify` 22/22, `efb_retail_floors_verify`
  264/264, `efb_minicrossbeast_verify` 43/43, `full_run_native_verify
  --maps=efb_run` 2115 + 26415 replies identical (the reference is unchanged).
- Not seen in a real client (the user was playing). Not deployed.
