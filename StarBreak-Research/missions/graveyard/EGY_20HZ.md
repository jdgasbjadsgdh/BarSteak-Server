# The Elite Graveyard at a 20 Hz world tick (2026-11-17, egy-20hz)

Goal: `egy_run` (the Elite Graveyard full run) plays the same at a 20 Hz world
tick (50 ms physics frames, live's world frame: NET_SMOOTHNESS.md) as at
Godot's 60 Hz, so an EGY room host can run at the real game's rate.
`retail_game.gd` `WORLD_HZ_20_MISSIONS` (the "world tick (20 Hz hunk)") now
lists `egy_run`. Rollback: `BARSTEAK_WORLD_HZ=60` (every listed mission), or
take `"egy_run"` out of the list.

## Audit: what EGY counts in frames

Read: every EGY script (`egy_enemy`, `egy_drone`, `egy_fight`, `egy_ship`,
`egy_projectile`, `egy_barrel`, `egy_pickup`, `egy_fsm`, `egy_arena`,
`missions/full_run_egy*.gd`, `missions/hulk_mid.gd`), the native steppers
(`egy_mob_stepper`, `egy_shot_stepper`, `egy_ship_stepper`), the kernel's
EGY code (`fullrun_egy*.cpp`) and the EGY glue in `retail_game.gd`.

EGY was already written against time, not frames:

| part | how it keeps time | at 20 Hz |
|---|---|---|
| lizards, mechs, rovers (`EgyEnemy`) | the attack and movement machines think on 50 ms ticks (`_think_left`, `EgyFsm.THINK`); the body moves by `delta` every frame | unchanged: a think every frame |
| `EgyEnemy._frame_dt` (the "1/60" in the task) | only its initial value; `step` sets it to the frame's `delta` before anything reads it (`_take_off`) | correct |
| jumps and leaps | take-off speed carries half a frame of gravity (`v0 + g*dt/2`), so the semi-implicit arc hits the measured height at any `dt` | same apex |
| the Dropship fight (`EgyFight`) | its own clock: `_at(t)` / `_run_due` callbacks get their scheduled time; salvos, panels, bays, ghosts, the crash tick are `clock >=` deadlines | every event within one frame |
| ship legs, swoop samples, ledges, generators, turrets | `delta` (legs carried over between frames); a rising ledge's one-way margin grows by the frame's rise (`Ledge.set_rise`) | riders stay on |
| drones (`EgyDrone`) | 50 ms thinks, flight by `delta` | unchanged |
| shots (`EgyProjectile`, `EgyShotStepper`) | `delta`; terrain and armed generators by a swept test (`_terrain_ahead`, `_generator_ahead`); grenades/bombs by the frame's mean speed | no tunnelling (wall verify below) |
| barrels, pickups | `delta` | unchanged |
| the kernel's room mechanics (`fullrun_egy_live.cpp`) | `dt`; fire cycles by deadlines, sensors by time, falls in 20 ms slices | unchanged |
| the mid (`hulk_mid.gd`) | its own 1/60 s steps (`HZ`), three a frame at 20 Hz | unchanged |
| native steppers | no 1/60 constants; they read the same `delta` | identical to GDScript at 20 Hz |

What was rate-dependent, and is changed:

1. **Two chance rolls made every physics frame** (EgyFight): a sleeping bay
   waking by itself (`delta / bay_wake_alone` each frame) and a ledge rider
   dropping through its ledge (`1 - exp(-rate * delta)` each frame, natively in
   `EgyMobStepper.ledge_drops`). Statistically right at any rate, but they drew
   from the fight's and each lizard's generators three times as often at 60 Hz,
   so one seed played different fights at 20 and 60 Hz. Now both roll once a
   50 ms tick (`_roll_left` / `_roll_dt`, for that tick's 50 ms), as the AI
   decides. `_step_ledge_drops(delta)` / `_step_sleeping_bay(i, roll_dt)` still
   roll over the time they are given (egy_verify rolls 5000 s at once); `step`
   gives them 50 ms on a tick and 0 between. No C++ change: `ledge_drops`
   takes `delta` only for the chance.
2. **The minis in the exploration rooms** (`full_run_egy.gd`): hulk_mid's
   `_step_actors` was called once a frame with the frame's `delta`, so at 50 ms
   their pause/dash/slow cycle (0.61 / 0.5 / 3.38 s, dash 804 px/s) switched
   speed up to 50 ms late (~32 px) and the trail clock (0.82 s, re-armed from
   "now") slipped a frame each time. They now step on hulk_mid's own 1/60 s
   steps, as `HulkMidMission.step` does (one step at 60 Hz: unchanged there).
3. **One generator for every bay, engineer and the ship's schedule**
   (EgyFight `_rng`). Two draws due in the same 50 ms (two bays; a bay and an
   engineer's drone) were taken in time order at 60 Hz and in code order at
   20 Hz, so the spawn sequence forked there (first fork at 14 s in one seed).
   Each bay now draws from its own generator (`_bay_rng(i)`, seeded from the
   fight's seed): its timer, sleep, wakes, its spawns' kind, ledge roll and
   entity seed, and its engineers' drone choices and seeds. Entities from bays
   and engineers take their seed from those streams (`EgyEnemy.make` /
   `EgyDrone.make` `with_seed`, used only in a seeded fight), not from the
   creation-order counter. The turrets' salvos (the csbullet telegraph, the
   scattershot spread) have their own generator too (`_salvo_rng`), so a salvo
   and a scheduled draw in one tick (a ledge pattern) cannot swap values. The
   rest of the ship's schedule keeps the fight's generator. This changes which
   numbers a given seed draws (also at 60 Hz), not how often or from what
   distribution; an unseeded fight randomizes every generator as before.

Not changed (noted):
- `EgyShip.sfx` merges a sound repeated in one physics frame: at 20 Hz two
  identical sounds within 50 ms play once (live's frames were 50 ms too).
- `retail_game.gd` `kill_latency` budgets 75 ms for "the frames on both
  sides"; at 20 Hz the server's frame is up to 50 ms instead of 17, so a
  mech's removal can come up to ~33 ms later. Within one frame.
- `hulk_mid` publishes a mini's place at its 50 ms sync, which now falls on one
  of the frame's three substeps: the place sent is up to 33 ms older than the
  frame's end (the client hit-tests what it is sent, so this is consistent).
- Server-side touches (`hurt_player_in`) test end-of-frame boxes (plus the
  shot's sweep for plain boxes). The original client decides its own hits
  from the published boxes, and the Ironclad shield test is swept
  (elite-hub-20hz, `retail_player.gd`).

## Verification

How (scratch tools, outside the repo; the macOS debug library built from the
shared tree into a scratch `out_dir`, run from an overlay project; `game/bin`
not touched):
- A wrapper SceneTree sets `Engine.physics_ticks_per_second` before running a
  verify scene, with `--fixed-fps` at the same rate (one physics step a frame).
- Several verify scenes count their waits in 60 Hz frames (`range(30)`,
  `_frames(int(7.0 * 60))`, `STEP := 1.0 / 60.0`), so at 20 Hz they waited
  three times as long or stepped the fight by 1/60 under a 20 Hz engine.
  Those were run from scratch copies with the waits scaled to time
  (`n * physics_ticks_per_second / 60`) and, for `egy_verify`'s schedule part,
  `STEP` / `FRAME` (the tolerance) set from the rate. The shared tools are
  unchanged.
- A boss probe (`egy` and `hulk_normal`, /rapid round, seeded): the player
  follows a fixed path in world time (as a real client's reports would; its
  own physics never runs at the room's rate), lit panels are used and armed
  generators take 450 every 0.5 s until the crash; it records the fight's
  schedule, spawns, shots by kind, the AI's attacks/climbs/leaps/drops, hits
  on the player, and the physics callbacks' time per world second.
- Server: the real hub with room hosts (`BARSTEAK_ROOM_HOST_MAPS=egy_run`),
  synthetic native-protocol clients (`sc_hosts_load.py`, a scratch copy), the
  60 Hz and 20 Hz servers side by side at the same time.

### Results (final code)

EGY verify scenes (`game/tools/*egy*_verify.tscn`):

| check | 60 Hz | 20 Hz |
|---|---|---|
| `egy_verify` (as shipped) | 76/77 | - |
| `egy_verify`, every part (portal check skipped: no EGY portal in Eschaton now) | 309/313, the same 4 failures as before these changes (portal, wall/platform counts, the [A] prompt) | - |
| `egy_verify` schedule + drones, rate-aware (STEP/FRAME from the rate) | (in the row above) | 75/75: every schedule time within one 50 ms frame of the recordings |
| `egy_run_game_verify` | 47/47 | 47/47 |
| `egy_native_verify` (native steppers vs GDScript, every step) | 2/2 identical, 7,201 steps (egy, hulk_normal) | egy and hulk_normal identical, 2,400 steps |
| `egy_rapid_verify` | 58/58 | 58/58 (waits in time) |
| `egy_balefire_gen_verify` | 41/41 | 41/41 (window in time; frame-counted: 36/41, a second swing) |
| `egy_turret_lock_verify` | 26/26 | 26/26 |
| `egy_turret_overlap_verify` | 0 overlaps | 0 overlaps |
| `egy_generator_wall_verify` | 0 pass-throughs of 512 armed | 0 of 512 |
| `egy_rapid_portal_verify` | 22/22 | 22/22 |

EGY wire checks (`research/tools/wire/egy_*`, the real server, one synthetic
client; `BARSTEAK_WORLD_HZ_ALL`, the server's SERVER_PERF showed 1.0 / 0.33
physics steps a frame): `egy_gen_hittable`, `egy_crash_sound`,
`egy_panel_press` all PASS at 60 and 20 Hz, with `BARSTEAK_GLUE_NATIVE` on and
off (12/12). One earlier 60 Hz gen_hittable run failed its wall-clock window
(gone 6.72 s, window 5.2-6.6) on an overloaded machine; it passed on rerun.

Side by side, same seed (boss probe, 180 s world time, native steppers):

| | egy, 4 seeds | hulk_normal, 2 seeds |
|---|---|---|
| boss defeated at (60 / 20 Hz) | 91.60/91.65, 91.78/91.80, 91.50/91.50, 91.53/91.55 s | 86.55/86.55, 86.70/86.70 s |
| the fight's schedule (hovers, swoops, slides, panels, salvos, generators, ledges, crash) | every event matched, kind and detail, within 50 ms (all pairs) | same |
| spawns: count, and same kind within 50 ms | 80/80 (78), 90/90 (76), 89/89 (89), 62/62 (54) | 68/68 (68), 74/71 (69) |
| totals 20 Hz / 60 Hz: spawns, mob-seconds | 1.00, 1.00 | 0.98, 0.98 |
| attacks (shoot, tail, throw, punch, drill, flame) | 0.96-1.04 | 0.96-1.05 |
| shots by kind (20 kinds) | 0.97-1.05 (ngrenade 1.10, 294 vs 324) | 0.93-1.04 |
| hits on the player, hp lost | 199/200, 1.00 | 93/92, 0.92 |
| share of mob time in the air / on the ship's ledges | 0.037/0.035, 0.057/0.055 | 0.044/0.043, 0.052/0.050 |
| physics callbacks per world second (this busy Mac) | 266 -> 108 ms (-60 %) | 169 -> 70 ms (-59 %) |

Where runs part, it is at an enemy's death (a sub-frame difference in where a
lizard or rover was), which wakes or hurries its bay; before the per-bay
generators the spawn sequence forked at the first two draws in one tick
(9-14 s in), and the 20 Hz aggregate was off by up to 15 %.

## CPU saving (server, 60 vs 20 Hz)

The real hub with 2 room hosts, `egy_run` placed on a host
(`BARSTEAK_ROOM_HOST_MAPS=egy_run`), synthetic clients with combat and live
character reports (`sc_hosts_load.py`), the 60 Hz (`BARSTEAK_WORLD_HZ=60`)
and 20 Hz servers run at the same time; 30 s windows, this Mac at load
average ~20 (other sessions). "Room-world second": the room world's own
credit (WorldUpdate dt of worldid 1). Note: the harness's own `world_s`
also adds world 2, an empty second world on the wall clock, so it reads ~2x;
the numbers below use world 1 only.

| scenario | world speed | host CPU ms per room-world s | G instructions per room-world s |
|---|---|---|---|
| 4 players, 1 each in hall/green/purple/yellow | 0.93 -> 1.00 | 874 -> 563 (-36 %) | 7.98 -> 5.27 (-34 %) |
| 8 players, 2 each in those rooms | 0.50 -> 0.81 | 1,613 -> 912 (-43 %) | 10.97 -> 5.98 (-45 %) |
| 4 players in the boss fight | 0.88 -> 0.97 | 252 -> 217 (-14 %) | 1.47 -> 1.25 (-15 %) |
| 8 players in the boss fight | 0.88 -> 0.96 | 325 -> 282 (-13 %) | 2.09 -> 1.89 (-10 %) |

- The exploration rooms are the expensive part (hundreds of objects, the
  Godot AI and the kernel every tick): a third less work per world second,
  and the 4-player host keeps real time at 20 Hz where 60 Hz ran at 0.93.
- The boss room's own simulation is small next to publication and the
  players' state reports, which do not change with the tick: -10..15 %.
- 8 players over four exploration rooms overload one host even at 20 Hz on
  this machine (0.81; the 60 Hz host 0.50). When a host falls behind, the work
  it does per wall second (state reports, saves, network) is spread over less
  world time, so both rows overstate the per-world-second cost; the 4-player
  rows are the clean comparison. A Graveyard instance with 8 players spread
  over its rooms wants a host to itself (room_hosts.gd SHARE = 3 may put
  other instances beside it).


## Files

- `game/scripts/egy_fight.gd`: `_roll_left` / `_roll_dt`, `_step_sleeping_bay`,
  `_step_ledge_drops`; `_bay_seed`, `_bay_rngs`, `_bay_rng`, `seed_with`,
  `_first_wave_batch`, `_step_bays`, `bay_enemy_died`, `_spawn_from_bay`,
  `_step_ghosts`, `drone_died`, `_draw_quantile(q, rng)`, `_step_engineers`;
  `_salvo_rng` (`_ready`, `seed_with`, `_salvo`, `_fire_turret`).
- `game/scripts/egy_enemy.gd`: `make(..., with_seed)`, `entity_seed`, `_ready`.
- `game/scripts/egy_drone.gd`: `make(..., with_seed)`, `entity_seed`, `_ready`.
- `game/scripts/missions/full_run_egy.gd`: `_physics_process` (minis on 1/60 s steps).
- `game/server/retail_game.gd`: "egy_run" and "hulk_normal" (the normal
  Graveyard, the same EgyFight; at regular-missions-20hz's request, from the
  hulk_normal rows above) appended to `WORLD_HZ_20_MISSIONS`, and the comment
  bullet (elite-hub-20hz's marked hunk, not restructured).
- This document.
