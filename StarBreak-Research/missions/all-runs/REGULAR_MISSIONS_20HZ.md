# Regular missions at a 20 Hz world tick (2026-11-17, regular-missions-20hz)

Goal: the standalone mission rooms (r4-ported encounters run by `WorldHost` and
a GDScript controller), the Hive pair and the normal Graveyard play the same
at a 20 Hz world tick (50 ms physics frames, live's world frame:
`NET_SMOOTHNESS.md`) as at Godot's 60 Hz, so a host (or the hub) playing them
can tick at 20 Hz (`retail_game.gd` `_host_world_hz`, `WORLD_HZ_20_MISSIONS`).

Scope agreed with the sibling sessions: the elite `*_run` full runs and the hub
are elite-hub-20hz's (`WORLD_HZ_20.md`), EGY is egy-20hz's (`EGY_20HZ.md`).
`fb_run` (the normal Frozen Blight run) is the Elite Frozen Blight run's kernel
(`fullrun_efb.cpp` `FbRun`: an `EfbWorker`), so elite-hub-20hz fixed the kernel
and this session verified `fb_run` on top of it (section "fb_run", 2026-11-18);
`hulk_normal` is EGY's code (`EgyFight`) and egy-20hz
probed it with `egy` (`EGY_20HZ.md`).

Where they play live (`builds/oracle/room-host-maps`): only `hulk_normal` of
these is on a room host; every standalone room plays in the hub process, at
the hub's tick. So listing them lets (a) a host that is given them
(`BARSTEAK_ROOM_HOST_MAPS`) tick at 20 Hz, and (b) the hub drop to 20 Hz once
every mission it may play is on the list (elite-hub-20hz's call).

## How it was checked

- `game/tools/mission_hz_verify.tscn` (new): each map in two processes,
  `--fixed-fps 60` and `--fixed-fps 20` (physics_ticks_per_second the same: one
  world step a frame), the same seed, the player pinned at the spawn (beside
  the boss in the Fire Forest pair, whose boss sleeps until a player is near).
  The fight's own clock (the room's `room_time` or the controller's `time`) is
  the time axis; hits fall on it at the same fight times in both runs:
  `watch` 400 to the toughest object every second, `kill` lethal damage to
  everything every 0.25 s (as `/kill`). Compared: each object's creation and
  removal (by id), each phase change, the win, every object's place every
  50 ms, and, for a fight that branches, what each run made per art and when
  it was won. A constant start offset (the fight starts at the first step a
  player is in it: up to a tick later at 20 Hz) is measured and taken out.
  It also times the physics steps (work per world second).
- `research/tools/wire/mission_hz_wire_check.py` (new): the real server, one
  synthetic native client, each room by `/map`, a CPU window, then `/kill`
  until the boss falls (the fastest win the rules allow). Hub at
  `BARSTEAK_WORLD_HZ_ALL=20` vs 60; `BARSTEAK_GLUE_NATIVE=0` at 20 Hz too.
- Read-only audit of every controller and adapter, the native object stepper
  (`world_stepper.cpp`, `world_object_core.cpp`), the Hive and the Godot SC
  arena, for frame-count logic: per-call counters, per-call rolls, whole-dt
  integration, 1/60 constants, timers checked only at step ends.
- `world_native_verify` (native vs GDScript object step, 17 maps):
  17/17 identical. `hive_native_verify`: 2/2. Boot check: 0 script errors.

## What was frame-bound, and the fixes

Already time-based (sub-stepped or event-driven, unchanged): city (1/60 s),
cave_boss (1/60 s), forest (1/120 s), ice_boss / ice_mid (1/120 s),
jungle_mid (1/60 s), hulk_mid (1/60 s adapter loop), sc_patriarch /
sc_bonesaw (1/120 s), dumb_wave / dumb_boss controllers (event-driven),
dumb_mid's controller (1/120 s).

Stepped once a world tick (fixed):
- `jungle_boss.gd`: the whole fight (`ctl.step`, the queue, NPCs, shots,
  pincers, the boss) ran once over the tick: at 20 Hz hoppers rested half
  their `HOPPER_GROUND_S` (0.05 s, one 20 Hz tick), landed on edges three
  times as wide, fire shots split late. MEASURED before the fix: spawns up to
  3 s apart within 40 s, the kill 209.2 s vs 202.7 s.
- `dumb_wave.gd`, `dumb_boss.gd`, `dumb_mid.gd` (`dumb_common.gd` dynamics):
  NPC timers checked once a tick and re-armed from its end (fire 1-3 % slower:
  heavy shells 2.10 s vs 2.083), AI decisions held 50 ms, elevators and shots
  stepped 50 ms at once. r4 ran these sessions at `HZ = 60.`.
- `lab_mid.gd`: seeds (semi-implicit Euler), zombies, bullets, the boss script
  stepped by the whole tick. MEASURED before: spawns 1.7 s apart in 20 s.
- `lab_hard.gd`: no sub-step; `HISTORY_SAMPLES` (one a step, "3 s at 60 Hz")
  held 9 s, aim samples stamped a tick fresher, claw legs and motion re-armed
  late, bullets moved a full tick on creation.
  Fix (all five): `MissionAdapter.slice_count(dt)` (`mission_adapter.gd`):
  the tick in equal slices of at most 1/60 s, each slice the old body. At
  60 Hz it is one slice of exactly dt: nothing changes there
  (`world_native_verify` identical).
- Elite Hive spirits (`hive_projectile.gd` `_update_seek`, native
  `hive_stepper.cpp` `seek`): one 3-degree turn a tick at most; the Elite
  Hive's interval is 0.04 s, shorter than a 20 Hz tick, so they steered
  60 deg/s instead of 74.7. Now every turn that fell due (75.0 deg/s at
  20 Hz); at 60 Hz at most one is ever due.
- Server object lifetimes (`world_object_core.cpp`, `world_object.gd`): each
  step took `int(dt_ms)`, 16 of a 60 Hz step's 16.67 ms, so every lifetime ran
  4 % long at 60 Hz and exact at 20 Hz. Now whole ms with the fraction
  carried: exact at both (a 60 Hz change of -4 % towards the client's own
  lifetimes; server copies only).
- `ice_boss.gd`: the 50 ms move sync now has ice_mid's 1e-8 slack (at 20 Hz it
  sat on a tick's last sub-step and sometimes slipped a tick: a tick without
  a move, then one with two). Cosmetic.

Left as they are (within a frame, or not the client's experience):
- Events reach the host at the end of the tick: an object made in a tick's
  first sub-step appears up to 33 ms later (live's server also had 50 ms
  frames); host copies of shots check terrain and players at 50 ms
  granularity. The original client applies damage to itself, so the
  server's hurt check is not player damage. Where the controller listens to
  its host copies (`native_destroy`: city shots, forest rocks and seeds), a
  copy blocked a tick apart changes which frame a fragment is born in, and
  the fight branches; it stays alike (below).
- `sc_boss_elite` (and `sc`): the Godot SC arena, reached by an admin's
  `/map` only. Not on the list: hoppers integrate per tick (apex 84 px at
  60 Hz, 78.6 at 20), plinkos pass their fall cap, squid shots drop their
  overshoot (`sc_hopper.gd`/`sc_mob_stepper.cpp`, `sc_shot*.{gd,cpp}`,
  `sc_squid.gd`). Not fixed.

## Results

Seeded side by side (`mission_hz_verify`, after the fixes; library built
from the shared tree, 2026-11-17). "Same" = every creation, removal and phase
within one 50 ms frame and the win within a frame, for the whole run (watch
40 s, kill until won). "Branched at t, alike" = the same until t, then one
decision fell a frame apart (a shot, rock or seed blocked by its server copy
a tick apart reports back through `native_destroy`, and the same dice then
fall at other times); after it the runs made the same arts in like numbers
and won within 1 s. Win = the fight's own seconds at 60 / 20 Hz under
`/kill`-like hits. Real server = `/kill` on the hub at
`BARSTEAK_WORLD_HZ_ALL=20` (60), wall seconds; 0 script errors in every run.

| Mission | 20 vs 60 Hz | Win 60 / 20 Hz | Real server 20 Hz (60) |
|---|---|---|---|
| cave_boss | same (watch, kill) | 84.03 / 84.02 | 112.7 (181.6 *) |
| city_mid | kill: same until 36 s, alike; watch: branched at 7.8 s, alike on 3 more seeds (identical counts per art, 60 s) | 91.62 / 91.63 | 177.7 (not in 240 *) |
| city_boss | watch same; kill same until 11 s, alike | 201.53 / 201.52 | 204.4 (not in 240 *) |
| forest_mid | same (player beside the boss) | 31.18 / 31.15 | 31.0 (31.1) |
| forest_boss | branched at 0.6 s (rocks and seeds blocked by their server copies), alike | 128.28 / 127.17 | 127.2 (128.7) |
| ice_mid | same | 31.98 / 31.98 | 27.3 (28.6) |
| ice_boss | same | 151.48 / 151.50 | 158.7 (202.4 *) |
| jungle_mid | kill same; watch same until 12 s, alike | 13.45 / 13.45 | 15.2 (21.2) |
| jungle_boss | watch same; kill same until 25.8 s, alike | 209.15 / 209.15 | 211.6 (219.6) |
| dumb_mid | same until 17-22 s, alike | 45.02 / 45.80 | 45.6 (47.1) |
| dumb_boss | watch same (40 s; 150 s on 2 more seeds: same until ~42 s, then identical counts); kill same until 19.7 s, alike | 327.30 / 327.30 | 324.2 (328.0) |
| dumb_wave | same (watch, 300 s of kill) | endless | endless |
| dumb_normal_wave | same | 63.02 / 63.02 | 59.2 (64.9) |
| lab_mid | same (watch) | (see below) | (see below) |
| lab_hard | same | 281.98 / 281.97 | 287.2 (295.1) |
| hulk_mid | same | 70.27 / 70.28 | 70.1 (71.3) |
| sc_patriarch | same | 5.78 / 5.80 | 3.3 (2.9) |
| sc_bonesaw | same | 41.85 / 41.83 | 42.1 (42.2) |
| hive | not a WorldHost room; `hive_native_verify` 2/2 | | 55.7 (55.5) |
| hive_elite | steering fixed (75.0 deg/s at 20 Hz, 74.7 at 60) | | 43.2 (43.6) |

\* The 60 Hz test server shared an overloaded machine (load average 23-38 on
8 cores): its world ran slower than real time, and `/kill` strikes on the
wall clock. The fight-time wins above (deterministic) are the comparison.

Also checked:
- `BARSTEAK_GLUE_NATIVE=0` at 20 Hz (real server): cave_boss 116.9 s,
  city_mid 185.4, city_boss 210.3, jungle_mid 14.9, ice_mid 27.3, ice_boss
  160.5, dumb_mid 42.9, dumb_normal_wave 59.0: as with the native glue.
- On a room host (`--room-hosts=1`, `BARSTEAK_ROOM_HOST_MAPS=ice_mid,
  sc_patriarch,hive_elite`): `ROOM_HOST_WORLD_HZ 20 ice_mid`, the three
  instances on one host stay at 20 Hz, all three bosses fall (25.0, 3.2,
  41.8 s), 0 script errors; `BARSTEAK_WORLD_HZ=60` keeps the host at 60 Hz.
- Before the fixes (same harness, the original scripts): jungle_boss
  branched at 4 s (spawns up to 3 s apart), dumb_boss at 2.6 s, lab_hard at
  11 s, lab_mid at 14 s (spawns up to 5.8 s apart), dumb_wave's shots up to
  430 px and 150 ms apart; after, all five match within a frame.
- `world_native_verify` 17/17 identical, `hive_native_verify` 2/2, boot
  check 0 script errors.

Not confirmed (not tick-related; listed as follow-ups):
- lab_mid under `/kill` at both rates: the real server's synthetic client is
  dropped about 8 s (or 190-210 s) into the strikes, and the harness's
  lethal-hit run at 60 Hz slowed to a crawl (31 CPU-minutes for well under
  300 s of fight). Its normal play matches within a frame.
- hulk_normal and sc_boss_elite: `/kill` did not finish either in 600 / 300 s
  at 20 or 60 Hz (hulk_normal: its generators need their panels pressed;
  egy-20hz's probe covers it).

## fb_run (2026-11-18)

Round two (main: "everything at 20 Hz"). Of the 36 missions (`WorldMissions`
plus `room.gd` `MISSION_MAPS`), seven were off the list: `fb_run` (this
session), `eub_run` / `efb_run` / `eff_run` (elite-hub-20hz, now listed) and
`sc_boss_elite` / `sc` / `egy` (egy-20hz).

`FbRun` (`native/src/fullrun_efb.cpp`) is an `EfbWorker` over the normal
recorded floors and normal stats: the same exploration code
(`fullrun_efb_live.cpp`) and ice encounters (`fullrun_ice.cpp`) as `efb_run`.
Nothing of its own is step-size dependent (only data: floors, stats, shot
speeds scaled by k and gravity by k^2). So the kernel fix is elite-hub-20hz's
(`Worker::steps60`, `fullrun_actors.cpp`: an exploration room runs a 50 ms
command as three 1/60 s steps; `EfbWorker::steps60` true except mid/boss;
`BARSTEAK_KERNEL_STEP60=0` turns it off; `WORLD_HZ_20.md`).

Seeded side by side (`tools/mission_hz_verify`, the same seed, 60 vs 20 Hz,
`--fixed-fps`; floors 120 s, mid/boss 300 s; "watch": 400 damage a second to
the toughest object; "kill": lethal hits every 250 ms):

| room | before the kernel fix | after |
|---|---|---|
| entry | same within a frame until 7.83 s, then branched | worst 11.4 px, no branch |
| sector_1 | until 3.85 s: an ice bat (`bat()`, one Euler step, a wall hit losing the step) 25 px off by 4.3 s | same within a frame throughout (worst 10.4 px) |
| sector_2 | same throughout | same throughout |
| sector_3 | until 7.48 s (ice.crosspart), 1259 places over 24 px | same throughout (worst 2.8 px) |
| final_approach | same throughout (469 places over 24 px late) | same throughout (worst 3.3 px) |
| mid | same throughout, worst 0.5 px | unchanged (ice encounters step 1/120 s) |
| boss | won 141.73 / 141.80 s (watch), 140.98 / 141.05 s (kill) | unchanged |

- Kill mode on the floors prints FAIL only because a floor has no win and its
  removals show 67 ms later at 20 Hz: the hit reaches the kernel a step later
  and its reply is polled a step after (`WORLD_HZ_20.md`, two ticks of
  feedback latency, the same for every listed full run).
- Physics work per world second: -26 to -74 % (runs in parallel, so the
  absolute ms are loaded).
- Real server, `/kill` (hub at `BARSTEAK_WORLD_HZ_ALL`, `BARSTEAK_RUN_SEED`
  12345, `mission_hz_wire_check.py`): the boss falls at 140.9 s at 20 Hz,
  141.1 s at 60 Hz, 141.2 s at 20 Hz with `BARSTEAK_GLUE_NATIVE=0`; the mid's
  chest lands at all three (`/kill` ends only on a boss); 0 script errors.
- A room host (`world_hz_wire_check.py --rooms fb_run@mid@default,fb_run@boss@default
  --mixed none`, the listed build): `ROOM_HOST_WORLD_HZ 20 fb_run`, `/kill`
  wins the mid in 29.4 s and the boss in 140.9 s, chests inside, PASS.
- Boot check after the hunk edit: 0 script errors.

## CPU

MEASURED 2026-11-17, the real server (hub at `BARSTEAK_WORLD_HZ_ALL` 20 vs 60
side by side, the same room order, one synthetic player in each room for
32 s, `BARSTEAK_SERVER_PERF_S=10`): the room's own cost per second from
`SERVER_PERF_ROOMS` (`cb`: its physics callbacks, WorldHost and its
objects; `pub`: its publication), and the whole process's CPU. On a shared,
loaded machine (load average 23-38 on 8 cores), so single numbers are noisy.

| Room | 60 Hz ms/s (cb + pub) | 20 Hz ms/s (cb + pub) | cb | room total | process CPU |
|---|---|---|---|---|---|
| cave_boss | 90.3 (37.5 + 52.6) | 79.8 (28.0 + 51.5) | -25 % | -12 % | -8 % |
| city_mid | 64.0 (42.4 + 21.6) | 52.2 (32.2 + 20.0) | -24 % | -18 % | -16 % |
| city_boss | 87.2 (66.8 + 20.4) | 77.2 (59.0 + 18.0) | -12 % | -11 % | -11 % |
| forest_boss | 130.5 (81.3 + 49.3) | 110.5 (64.5 + 46.0) | -21 % | -15 % | -16 % |
| ice_boss | 60.3 (26.6 + 33.8) | 72.3 (19.4 + 52.7) | -27 % | +20 % (pub noise) | +21 % |
| jungle_mid | 78.7 (43.1 + 35.3) | 55.5 (28.0 + 27.8) | -35 % | -29 % | -25 % |
| jungle_boss | 90.4 (57.9 + 32.5) | 54.7 (31.9 + 22.6) | -45 % | -40 % | -34 % |
| dumb_boss | 68.7 (49.7 + 19.0) | 56.7 (36.4 + 20.0) | -27 % | -17 % | -14 % |
| dumb_wave | 44.4 (28.4 + 16.0) | 53.8 (37.4 + 16.4) | +32 % (noise) | +21 % | +18 % |
| dumb_normal_wave | 113.8 (96.0 + 17.8) | 88.2 (73.8 + 14.4) | -23 % | -22 % | -21 % |
| lab_mid | 36.0 (19.6 + 16.2) | 31.3 (14.8 + 16.3) | -24 % | -13 % | -8 % |
| lab_hard | 72.9 (27.3 + 45.6) | 62.2 (17.5 + 44.6) | -36 % | -15 % | -11 % |
| hulk_mid | 65.6 (29.2 + 36.4) | 56.4 (20.8 + 35.6) | -29 % | -14 % | -12 % |
| sc_bonesaw | 42.4 (28.5 + 13.8) | 40.6 (25.6 + 14.8) | -10 % | -4 % | -4 % |
| hive_elite | 62.5 (20.4 + 42.1) | 54.9 (12.1 + 43.0) | -40 % | -12 % | -11 % |
| (Eschaton, the hub with the player) | 37.2 | 39.6 | | | +4 % |

Median: physics callbacks -25 %, the room's total -14 %, the process -11 %
(two outliers the other way are single 32 s samples). The saving is the
per-tick part only: every controller still computes its 1/60 or 1/120 s
slices (the same work as at 60 Hz, that is what keeps the fight the same),
and publication runs per process frame (60 fps), not per world tick. The
harness's physics-step work per world second (singleplayer, all objects)
fell 25-60 % on most maps (the dumb rooms 2-10 %: their controllers are the
bulk).

## The `_host_world_hz` hunk

Made, inside the marked world tick hunk (`## --- world tick (20 Hz hunk) ---`):
these twenty missions appended to `WORLD_HZ_20_MISSIONS` and a comment bullet:

```
"cave_boss", "city_mid", "city_boss", "forest_mid", "forest_boss", "ice_mid", "ice_boss",
"jungle_mid", "jungle_boss", "dumb_mid", "dumb_boss", "dumb_wave", "dumb_normal_wave",
"lab_mid", "lab_hard", "hulk_mid", "sc_patriarch", "sc_bonesaw", "hive", "hive_elite"
```

What it changes today: nothing on live by itself, since these rooms play in
the hub (only `sc_run, esc_run, egy_run, est_run, hulk_normal, etl_run,
efc_run, evq_run` are given to hosts). It lets a host that is given them
(adding them to `builds/oracle/room-host-maps`) tick at 20 Hz, alone or
sharing with other listed missions, and it is the list the hub can drop by
once every mission it may play is on it. `hulk_normal` (the same EgyFight
code as `egy_run`) is on it too, appended by egy-20hz after its seeded 60 vs
20 Hz probe (`EGY_20HZ.md`); `/kill` alone never ends it at either rate (its
generators take damage only after their lit panels are pressed). `eub_run` /
`efb_run` / `eff_run` were added by elite-hub-20hz and `fb_run` by this
session on 2026-11-18 (section "fb_run"). Still off it: `sc_boss_elite` /
`sc` / `egy` (egy-20hz's).
Rollback: `BARSTEAK_WORLD_HZ=60`.

## Files

- `game/scripts/world/mission_adapter.gd`: `SLICE_HZ`, `slice_count`.
- `game/scripts/missions/jungle_boss.gd`: `step` in slices, `_slice`.
- `game/scripts/missions/dumb_wave.gd` (`_wave_slice`), `dumb_boss.gd`
  (`_boss_slice`; its victory through `_host`), `dumb_mid.gd` (`_mid_slice`),
  `lab_mid.gd` and `lab_hard.gd` (`_lab_slice`).
- `game/scripts/missions/ice_boss.gd`: the move sync's slack.
- `game/scripts/hive_projectile.gd`, `native/src/hive_stepper.cpp`: due turns.
- `game/scripts/world/world_object.gd`, `native/src/world_object_core.{h,cpp}`:
  lifetimes with the fraction carried.
- `game/server/retail_game.gd`: the missions in `WORLD_HZ_20_MISSIONS` and their
  comment bullets (the marked world tick hunk; `fb_run` and its bullet
  2026-11-18).
- New: `game/tools/mission_hz_verify.{gd,tscn}`,
  `research/tools/wire/mission_hz_wire_check.py`, this document.
