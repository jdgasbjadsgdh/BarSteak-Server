# The Godot arenas at a 20 Hz world tick: sc, sc_boss_elite, egy (2026-11-18, egy-20hz)

Goal: the standalone arenas the hub or a host can play (`room.gd`
`MISSION_MAPS` `sc` and `egy`, and the Elite Star Cathedral `sc_boss_elite`)
play the same at a 20 Hz world tick as at Godot's 60 Hz, so they can be listed
in `retail_game.gd` `WORLD_HZ_20_MISSIONS` (the "world tick (20 Hz hunk)") and
the hub can drop to 20 Hz once every mission is listed (WORLD_HZ_20.md, "The
hub"). Rollback: `BARSTEAK_WORLD_HZ=60`, or take the names out of the list.

## Where these maps run

- `sc` and `egy`: on the retail server nothing opens them now. No portal
  leads there, and `/map sc` / `/map egy` are short names for `sc_run` /
  `egy_run` (`retail_game.gd` `MAP_NAMES`, USER-REPORTED 2026-11-12). The
  Godot game's own rooms (`room.gd` `MISSION_MAPS`) still have them.
  `_mission_of` keeps their names, and they are not in
  `builds/oracle/room-host-maps`, so if one opened, the hub would play it
  (`_hub_world_hz`: at 60 Hz while unlisted). They are listed for
  completeness, so no room left open can hold the hub at 60 Hz.
- `sc_boss_elite`: an admin's `/map sc_boss_elite` (the Cathedral portal with an
  elite key now opens `esc_run`, `EliteKey.destination`). **`_mission_of`
  turns it into `sc_run`** (`EliteKey.portal_map`: an elite destination counts as
  the Cathedral's mission), so `room_hosts.place` puts it on an SC host and
  `_host_world_hz` sees `sc_run`, which is listed: **since `sc_run` joined the
  list (snapshot 44), a room host already played `sc_boss_elite` at 20 Hz** with
  the arena's single-step tick (below). The fix here makes that right.

## Audit: what the SC arena counts in frames

Read: `sc_fight.gd`, `sc_platforms.gd`, `sc_hopper.gd`, `sc_squid.gd`,
`sc_shot.gd`, `sc_boss.gd`, `sc_arena.gd`, `sc_opening.gd`, `sc_decor.gd`,
`sc_reference_motion.gd`, the native steppers (`sc_mob_stepper.cpp`,
`sc_shot_stepper.cpp`, `sc_shot_kernel.cpp`) and the arena's glue in
`room.gd` / `retail_game.gd` (`_sc_native_art`, the capture: per-tick, no
frame counts).

`SCFight.step(delta)` is the whole fight's tick: the pieces
(`SCPlatforms.step`), squids and hoppers (`ScMobStepper` or GDScript), the
shots it launched (`ScShotStepper` or `SCShot.step_driven`), then its schedule
(phases, stages, summons, eyes, vortices, lava, screams). Everything takes
`delta`, but several parts integrate or re-arm once per call:

| part | at one 50 ms step |
|---|---|
| hoppers (`SCHopper.step`, `ScMobStepper::step_hopper`) | semi-implicit Euler hop: apex 84 lpx at 60 Hz, 78.6 at 20; crouch and rise timers quantised to 50 ms |
| plinkos (`_step_plinko`, `ScShotKernel::plinko`) | the fall speed passes its cap within a step; bounce rest decided per step |
| lobbed/rising shots (DSHOT) | Euler velocity with a 30 000 cap |
| squids (`SCSquid.step`) | the shot timer resets to 0 when due (`_since_shot = 0.0`): the overshoot (up to a step) is dropped, 5.03 s becomes 5.05 |
| the schedule (`_next_summon = clock + gap`, eyes, lava) | re-armed from the step that saw it due: late by up to a step each time |

Measured before the fix (`sc`, same seed, 60 vs 20 Hz): the stage events drift
83-133 ms by 52 s and the fight forks at 138 s (a different shape), hoppers hop
78.6 lpx instead of 84, 109 hoppers instead of 47 by the end (table below).

Not rate-dependent: the pieces' paths (legs carried over, rings by angle,
blasts by time), shots on recorded motions (`position_at(age)`), bombs and
bits (`_fall_step`, exact), the boss (`SCBoss`: its own flash timer and the
touch test), the decor and opening (`_process`, by time).

## The change

`SCFight.step(delta)` runs the tick as 1/60 s slices
(`MissionAdapter.slice_count`, regular-missions-20hz's helper: one slice at
60 Hz, three at 20 Hz). Each slice is the old step, so every part above keeps
its 60 Hz result, natively and in GDScript, and 60 Hz is unchanged.

Left as it is (granularity, not behaviour):
- Shots the fight does not own (a squid's) step on their own physics frame, so
  one fired in a tick's first or second slice moves from the next tick: up to
  33 ms behind the 60 Hz one (5-6 lpx at 152 lpx/s). The real server's frame
  was 50 ms too, and the original client flies its own copy.
- The hoppers' ground ray and the shots' room-solid test ask the physics
  server, which takes the pieces' new places at the end of the tick: the pieces
  are a slice or two older than the slice's own (at 60 Hz one slice). Measured:
  hoppers within 1.3 lpx of 60 Hz at every shared 50 ms time.
- The boss's and squids' touch tests on the players run per tick (the server's
  hurt check; the original client applies its own damage).

## Verification

Library: my scratch macOS debug build of the shared tree (2026-11-17 20:27),
in an overlay project; scratch harness: a wrapper that sets
`Engine.physics_ticks_per_second` before the scene, and a seeded probe
(`sc_hz_probe.gd`). The probe runs the arena from `main.tscn`, pins the player
where it stands at 3 s, hits the boss every fight second, and records the
schedule events (phase, stage, vortices, finished) by fight clock, every shot,
squid and hopper (kind, birth, death), their places and the pieces' at shared
50 ms times. "20 Hz unfixed" is the same tree with the old `SCFight.step`.

Side by side, same seed (fight clock, 400-600 s each):

| run | events | spawns by kind | places at shared 50 ms times | won |
|---|---|---|---|---|
| `sc` seed 20261025, native | 29/29, every one at the same time (0 ms) | shots 3789/3789, squids 26/26, hoppers 47/47, every kind equal | pieces and squids exact; hoppers max 1.27 lpx; shots p95 5.1 lpx | 394.00 / 394.00 s |
| `sc` seed 77, native | 29/29, 0 ms | shots 5984, squids 26, hoppers 58, equal | pieces, squids, hoppers exact; shots p95 5.1 | 394.00 / 394.00 |
| `sc`, GDScript (`--no-native`) | 29/29, 0 ms | equal (3789, 26, 47) | as native | 394.00 / 394.00 |
| `sc_boss_elite`, native, 3000 a second | 26/26, 0 ms | shots 9762, squids 34, hoppers 35, equal | pieces, squids, hoppers exact; shots p95 6.1 | not within 420 s at either rate |
| `sc_boss_elite`, native, 6000 a second | 28/28, 0 ms | equal (9645, 34, 35) | exact but shots (p95 6.1) | 410.00 / 410.00 |
| `sc_boss_elite`, GDScript | 26/26, 0 ms | equal | as native | (420 s run) |
| `sc` 20 Hz **unfixed** | drift 83-133 ms by 52 s; a different shape at 138 s | shots 3298 vs 3789, hoppers 109 vs 47 | pieces 227 lpx apart (median) | 394 / 394 (phase timers) |
| `sc_boss_elite` 20 Hz **unfixed** | drift 67-117 ms from 51 s | | | |

Births and deaths differ by up to 33 ms: the probe sees a thing at the end of
the tick it was made in. Hopper hops: median rise 84.0 lpx at 60 Hz, 83.9
(sampled every 50 ms) fixed, 78.6 unfixed.

`egy` (the Graveyard arena, EGY_20HZ.md's EgyFight, unchanged since): rerun
on the current tree, seed 20261025, 180 s, /rapid round, the player on a
fixed path: the victory at 91.60 / 91.65 s, 75/75 schedule events within
50 ms, 80/80 spawns the same in order (times within 67 ms).

Native and GDScript (`sc_native_verify`'s child, every step: each shot's,
squid's and hopper's state and art, and the player hurt):

| | 60 Hz (the tool) | 20 Hz (its child at 20 Hz, 8,000 steps) |
|---|---|---|
| `sc` | identical, 24,001 steps | identical |
| `sc_boss_elite` | identical, 24,001 steps | identical |

Verify scenes (`game/tools/sc_*`, `boss_rapid_verify`), 60 and 20 Hz: each
gives the same result at both rates. Passing: `sc_final_line_verify`
64/64, `boss_rapid_verify` 89/89, `sc_reference_game_verify`,
`sc_hit_sound_verify`. These fail the same way at 60 Hz, the shared tree as it
is (not this change): `sc_arena_verify` (background colour), `sc_fight_verify`
("reaches the bottom station"), `sc_stage_verify` (5 of 161, novas and the
final row), `sc_enemy_damage_check` (bullets at the opening ledge),
`sc_mechanics_verify` (sshot speed 152.34), `sc_verify` (stops in `_ready`
on an empty `SC_ONE_WAY_RECTS`). Only at 20 Hz, `sc_mechanics_verify`'s
"removed at the earliest/latest" (10.18 / 10.30 s): the check steps hoppers
1/60 s per physics frame while their windup clip ends on engine time, three
times faster per hopper second at 20 Hz. A copy stepping the frame's delta
passes them at 20 Hz (10.55 / 10.65 s, 107/108).

Wire (the real server, `BARSTEAK_WORLD_HZ_ALL`, synthetic clients):

| check | 20 Hz, glue on / off | 60 Hz, glue on / off |
|---|---|---|
| `sc_boss_fight_check solo --map sc_boss_elite` (the Godot arena falls to client-reported damage, no /kill, no script errors) | PASS / PASS (last 1 s sample before the win: 379.2 / 379.6 s) | PASS / PASS (382.3 / 382.6 s) |
| `sc_elite_publication_check` (the arena's objects as original clients see them) | PASS / PASS | PASS / PASS |
| `sc_hit_sound_audit --rooms sc,sc_boss_elite` | PASS / PASS | PASS / PASS |
| `sc_boss_fight_check solo --map sc` (on this server: `sc_run@boss`, the kernel; an extra) | PASS / PASS | |

Server boot with the list change: 0 script errors.

## CPU

The same fight checks' `SERVER_PERF` (one player in `sc_boss_elite`, three
servers at once on a shared, loaded machine, so rough), median per world
second:

| | 60 Hz glue on / off | 20 Hz glue on / off |
|---|---|---|
| physics callbacks | 38.5 / 42.2 ms | 21.0 / 24.1 ms (-45 % / -43 %) |
| rooms (the arena's work) | 45.1 / 59.4 ms | 27.1 / 37.4 ms (-40 % / -37 %) |
| whole process busy | 149 / 188 ms | 123 / 144 ms (-18 % / -23 %) |

The probe (the arena alone, `busy` per world second, each pair run at once):
`sc` 51.5 -> 36.9 ms, seed 77 107.5 -> 73.5, `sc_boss_elite` 72.7 -> 49.5 and
130.8 -> 92.6, GDScript 201.7 -> 157.9 and 281.9 -> 214.5: 22-32 % less. The
fight still does the same 1/60 s of work three times a tick, so the saving is
the engine's own physics frame and everything else that runs once a tick.

## Files

- `game/scripts/sc_fight.gd`: `step` slices the tick (`_step_slice` is the old step).
- `game/server/retail_game.gd`: `"sc"`, `"sc_boss_elite"`, `"egy"` appended to
  `WORLD_HZ_20_MISSIONS`, and a comment bullet, in the world tick hunk.
- `research/docs/SC_ARENA_20HZ.md` (this).
