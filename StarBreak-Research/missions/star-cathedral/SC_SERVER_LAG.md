# Star Cathedral server lag (2026-11-10)

USER-REPORTED 2026-11-10: "I noticed that sc causes a lot of server lag."

## Short answer

Every occupied room of a full run steps the run's native kernel (FullRunKernel)
once per physics frame, 60 times a second. A Cathedral path room's step cost
4.5-6.5 ms (M-series Mac), so one occupied room took ~30-40 % of a core and two
took more than a core. Godot then runs up to 8 physics steps a frame to catch
up, which makes every frame longer still: the server spiralled to 4-24 fps and
published 5-9 times a second instead of 20 (MEASURED on Oracle, 4 players in one
sc_run instance, 22:18-22:31 UTC). The SC boss room itself is cheap (3-4 ms a
frame with 4 players); rooms nobody is in were already frozen.

The kernel's step is now ~2.8x cheaper with identical replies (the reference
transcripts replay exactly), and the headless server no longer redraws the
rooms' background art every frame.

## Evidence

Live (Oracle journal, read-only): there is no LAT_FRAME there (latency trace
off). `STARBREAK_SERVER_STATUS.ticks` counts publish_world calls, so its rate
per minute divided by the occupied rooms is the publication rate per room
(target 20/s). During full SC runs it fell to 5.1-8.9/s while the run's open
rooms climbed to 13-33; the SC boss fight stayed ~20/s.

Local (tools in `research/tools/perf/sc_lag/`):
- `probe_main.gd`: the real server scene plus two bracket nodes (first/last
  process and physics callbacks) that print `PROBE` lines a second: frame busy
  time, physics callbacks, physics engine, idle (publication).
- `sc_load.py ROOT OUT PORT N tour|two|spread|boss [--combat]`: N synthetic
  native-protocol clients (research/tools/perf/starbreak_perf_client.py) in one
  sc_run instance; `summ.py OUT` averages each marked phase. `GAME=<dir>` runs
  another project folder (an overlay with another library).
- `bench_kernel.gd`: FullRunKernel sc_run alone, a stand-in on each room's
  spawn, 60 Hz steps; times the kernel call and NativeRunBridge's JSON round
  trip. Use `--warm` >= 600: the SC boss programs' precomputation spends up to
  4 ms inside each of a run's first few hundred steps
  (BOSS_PROGRAMS_USEC_PER_STEP).
- Native profiles: `sample <pid>` against a relink of native/obj without `-Wl,-S
  -Wl,-x` (the shipped library is stripped).

Where the time went (main thread, two players in path_0_4 and path_0_1):
kernel 71 %, of which ScEnemies::carry 34 % (every grounded enemy x every moving
platform, re-reading loop invariants with a fresh godot::String key per
Dictionary read), Actor::w/h key Strings 13 %, py::utf8 heap conversions ~8 %;
in turret rooms the terrain list rebuilt for every turret shot (geometry) up to
half the step; WorldSnapshot upkeep 20-30 %. GDScript: WorldDecor placed and
redrew every background band every frame (~1.2 ms per occupied room per frame,
on a server that draws nothing). Publishing: ~3.6 ms per room per publication
(deep copies 1.5, native diff 1.0, scene capture 0.45) -- unchanged.

## Changes (behaviour identical)

- `native/src/fullrun_sc_enemies.cpp`: carry() reads each platform delta once
  and each unit's box and support once; supporting_surface() tests the surface
  before the vid sets.
- `native/src/fullrun_actors.cpp`: Actor::w/h read with names.h keys.
- `native/src/fullrun_sc_rooms.h`: pget is one Dictionary::get, pnum builds its
  key once; is_terrain/geometry use names.h keys, the terrain test first, the
  kind read once.
- `native/src/fullrun_py.cpp` / `fullrun_py.h`: py::utf8 copies ASCII straight
  from the String (anything else as before); py::get is one lookup.
- `native/src/fullrun_snapshot.cpp`: dget is one lookup; advance() builds its
  keys once and no empty Dictionaries for objects without a move.
- `native/src/fullrun_sc_mech.cpp`: sync_engine_followers and
  sync_relative_hazards test the vid first; worker() sorts precomputed book
  distances (the same stable order).
- `game/scripts/world/world_decor.gd`: with BpbLibrary.art_free (the headless
  original-client server and workers) the clock runs and placement/redraws are
  skipped.

## Checks

- `tools/full_run_native_verify.gd`: sc_run 9,061 and sc_run_combat 109,861
  replies identical; efb, eff, eub, est, etl, egy (and their combat transcripts)
  identical except eub_run_combat, which fails at reply 26,912 (boss HP 75000 vs
  74880) with the pre-change library too (another session's
  fullrun_dumb_boss.cpp _boss_hitpoints change; not this work).
- sc_run_game_verify 22/22, sc_run_native_game_verify 18/18,
  sc_boss_warp_wire_check PASS, sc_platform_join_wire_check PASS (40),
  scboss_skip_wire_check walk PASS, sc_boss_fight_check solo PASS (killed at
  392 s). Headless server boot clean after each edit.

## Results (M-series Mac, headless, synthetic clients)

"Before" is the current tree without these edits (built separately) and the
old world_decor.gd; "after" is the same tree with them. Busy ms per frame
(frames a second); the frame budget is 16.7 ms.

| scenario | before | after |
|---|---|---|
| 1 heavy room (path_0_4), 1-3 players | 7.7 (60) | 5.5 (60) |
| 2 players in 2 heavy rooms (path_0_4 + path_0_1) | 22.8 (42) | 9.0 (60) |
| 4 players in 4 heavy rooms (path_0_4, engine, statue, path_1_2) | 165 (6.5) | 27 (39) |
| 4 players together in one heavy room | 8.8 (60) | 5.8 (60) |
| SC boss room, 4 players fighting / orbit / final line | 2.9 / 3.2 / 4.1 | 2.8 / 3.0 / 3.9 |

Earlier runs of the pre-change build also spiralled with 4 players in ONE
heavy room after ~40 s (6 fps) and with 2 players in 2 rooms (137 ms, 7.7 fps).
With the four rooms at once the server still uses a whole core here: on
Oracle's single OCPU that case will still lag, less than before.

Kernel step, ms (bench_kernel.gd, 1,200 steps after 1,200 warm-up, same seed;
events per step and reply bytes identical with and without the edits):

| room | before | after |
|---|---|---|
| path_0_4 | 3.70 | 1.38 |
| path_0_1 | 4.38 | 1.54 |
| path_1_2 | 4.22 | 2.55 |
| path_2_1 (1,043 objects) | 5.20 | 3.61 |
| engine | 2.05 | 0.91 |
| statue | 2.71 | 1.06 |
| 4 rooms alternating | 3.35 | 1.60 |

## Room builds (second cause: server-wide freezes)

Building a room runs on the main thread and stops every room on the server
(RETAIL_ROOM_BUILT). Live, 60 h of the Oracle journal: 96 sc_run builds froze
the server for 48 s in all, 27 of them over 500 ms (max 2.55 s); a full run
makes ~30. BARSTEAK_BUILD_TRACE=1 showed where an sc_run path room's build
went on the headless server: `build_decor` 650-735 ms of 690-780 ms, i.e.
WorldDecor making background tiles, scatter, edges and their nodes that a
server never draws. With BpbLibrary.art_free, WorldDecor.build now keeps its
bounds, clock and result (so `_flat_geometry` is unchanged) and skips the
scenery. MEASURED locally (same seed): sc_run path_0_1 783 -> 47 ms, path_0_4
691 -> 47, path_2_3 411 -> 44, path_1_4 398 -> 48; other full runs' boss rooms
ETL 1,049 -> 633, EFB 702 -> 563, EFF 663 -> 556. Not changed: the SC entry
(~0.84 s: the run's kernel generation 243 ms, WorldRoom setup 413, kernel init
140), the EGY boss room (~0.92 s, mostly the EGY arena and fight set-up,
whose decor also drives the fight's doors).

## EGY boss room (asked alongside)

Live: EGY boss rooms published ~20 times a second per minute (the ~15/s
minutes predate the 50 ms cadence fix). Locally with 2 and 4 synthetic
players fighting next to enemies (net_smooth.py move=near combat=kill): 20.7
updates/s, 13-16 % of a core, 0 stalled client frames, and no server frame
over 45 ms during 30 s of fighting. The only long frames were server start-up
and the room's own build (~0.9 s). So the EGY "hitches" are room builds
(this room's, or any other room built on the server meanwhile), not the fight.

## Round 3 (2026-11-11): the whole server under a live-like load

USER-REPORTED 2026-11-11: "the server is still very laggy, especially with
sc. Try and make it as little lag as possible".

Live (read-only, 18:40 UTC): the main godot at 100 % of one of the VM's two
vCPUs (1 OCPU, AMD EPYC 9J14), the web bridge's single-player servers on the
other; with SC rooms occupied the rooms published 3.9-7.9 times a second
instead of 20. Once the main thread needs more than a core, Godot's physics
catch-up (up to 8 steps a frame) makes every frame longer still.

Load used locally (`sc_load.py ... 8 live --combat`, then `BOTS=3
EXTRA=--owner-ips=127.0.0.1`): 8 synthetic players in Eschaton (2, gate
rotation on), SC entry, a vermin path room (path_0_3), gen_0, the SC boss,
the EGY boss and the EFF boss; then the owner adds 3 Ironclad bots.

### Where the time goes (before)

Cost of each room alone (1-2 players, M-series Mac, busy ms per frame at 60
fps; `instrument_publish.py` for the publication parts):

| room | ms/frame | notes |
|---|---|---|
| Eschaton (2 players) | 3.5 | publishing alone 124 ms of every second: 7 ms per publication (static rows copied 1.2-1.5 ms, scene walk 1.3-1.6, hub fields 0.8, native diff 2.2-2.6) |
| SC path room (path_0_3) | 4.7 | kernel step 2.8 ms (60 a second): vermin sweeps 44 % of it (efb::swept_shape allocating two vectors per terrain row), WorldSnapshot 30 % |
| EFF boss | 4.3 | publishing 190 live objects (deep copies 1.3-1.8 ms, diff 1.5-1.9 ms per publication) |
| EGY boss | 3.2 | 1,300 published art objects; the scene walk 0.9-1.9 ms per publication |
| SC boss | 3.0 | |
| SC entry | 2.7 | |

Across rooms: kernel steps ~25-30 % of the main thread, publishing ~25 %,
Godot-world stepping (WorldStepper, EGY mobs) ~10-15 %, client input and
state signals ~10 %, drawing on a server that draws nothing ~5 % (bands,
sprites, damage numbers redrawn every frame), the bridge's JSON round trip of
every kernel reply ~5 %. With the bots the load passed one core and the
server spiralled; they also walk into further rooms, which then step too.

### Changes (behaviour identical)

- `native/src/fullrun_efb_live.cpp`: swept_shape and polygon use fixed
  arrays instead of two heap vectors per call (same arithmetic, same order).
- `native/src/fullrun_snapshot.cpp`: position_flags builds its seen-set only
  for a parent or lerp target; plain() skips an empty movement and remembers
  stripped key names.
- `native/src/fullrun_kernel.cpp/.h`: FullRunKernel.request_json /
  json_shape: the reply in the shapes Godot's JSON gives, built directly;
  floats (and ints beyond 2^31) still go through Godot's own JSON, in one
  array per reply, so each is rounded exactly as before; anything unusual
  falls back to the whole text round trip.
- `game/scripts/world/native_run_bridge.gd`: uses request_json when the
  library has it (older libraries: the text round trip as before).
- `game/server/retail_game.gd`: `_static_row` publishes one copy of each
  static data row again and again, so publish_world skips it (is_same); the
  Eschaton decor copies its row before writing animprops; `_capture_children`
  takes script-less nodes (colliders, bodies) straight to their children.
- `game/scripts/bpb/bpb_sprite.gd`, `eschaton_decor.gd`,
  `damage_number_layer.gd`, `damage_number.gd`: no drawing or redraw requests
  on BpbLibrary.art_free (headless server and workers); clocks, frames and
  state that publishing reads run as before.
- `game/scripts/portal_visuals.gd`: bounds() remembered per document, clip and
  state.

### Checks

- tools/full_run_native_verify.gd, new library and the same tree without
  these kernel changes side by side: sc_run 9,061 + 109,861, efb 2,115 +
  26,415, eff 2,417 + 30,817, est 2,417 + 49,417, etl 3,021 + 58,221, egy
  3,614 + 14,414, eub 2,719 replies identical. Two differences show with both
  libraries, so they are not from this work: another session's new
  `refusing` key in boss/mid status (compared with that key ignored), and
  eub_run_combat's boss HP at reply 26,065 (15000 vs 90000).
- json_shape_check.gd: 16,774 kernel replies of all 8 ported maps and 38 edge
  values (-0.0, NaN, infinities, ints past 2^31 and 2^53, control
  characters, StringName, Vector2, nested) byte-identical (var_to_bytes) to
  JSON.parse_string(JSON.stringify(v, "", false, true)).
- Static rows: a check build hashed every reused row after each publication
  through a whole live-like run (combat, bots, gate rotation): no reused row
  ever changed and none holds a null field, so the wire is unchanged.
- sc_run_game_verify 22/22, sc_run_native_game_verify 18/18,
  sc_boss_warp_wire_check, sc_platform_join_wire_check, scboss_skip_wire_check
  walk and sc_boss_fight_check solo PASS; headless boot clean after each edit.

### Results (M-series Mac, headless; "before" = the same tree without these
### changes, built separately; alternating runs, the machine shared with
### other work, so each figure is a range)

| measure | before | after |
|---|---|---|
| kernel step, path_0_3 (bench_kernel, 1 player) | 2.80 ms | 1.96-2.08 ms |
| kernel step, 7 SC rooms alternating | 1.38 ms | 1.00-1.08 ms |
| reply conversion (bridge), path_0_3 / mixed | 0.28 / 0.18 ms | 0.13 / 0.075 ms |
| Eschaton publication: static rows / native diff | 1.2-1.4 / 2.4-2.6 ms | 0.25-0.58 / 1.1-1.7 ms |
| live-like load, 8 players in 7 rooms | 13.0-13.9 ms/frame (60 fps), ~790 ms of main thread a second | 10.6-11.9 ms/frame (60 fps), ~660 ms a second |
| same + 3 owner bots | 67-72 ms/frame, 14-16 fps (spiral) | 34-57 ms/frame, 20-32 fps (typically ~52 ms, 23 fps) |

Either side occasionally spiralled from a passing hitch (a room build, another
process): one run of each is left out of the ranges above. A release build
of the native library (template_release, -O3) made no measurable difference
(10.6-10.8 vs 10.9-13.9 ms a frame).

On Oracle's core (slower than this Mac's, and sharing its physical core with
the web bridge's servers) the 8-player load above is still about a full
core: expect fewer and shorter stalls, not none. Three bots still overload it.

### Bigger options (not started; estimates)

1. Each run instance in a worker process. The main process keeps the
   sockets and Eschaton; a run's rooms (kernel, Godot world, publication) go
   to a child process, which sends back encoded deltas and takes the
   clients' inputs and state replies. Takes an SC run (kernel and
   publication ~40-50 % of the main thread while one is busy) off the main
   thread. Effort: weeks; risk: high (hit credit, co-op HP pools, state
   requests, bots, room changes all cross a process boundary). Gain needs a
   free core: on 1 OCPU the second vCPU is the same core's hyperthread
   (already used by the web servers), so perhaps +20-40 %; with 2 OCPUs close
   to one more server's worth.
2. Kernel steps on worker threads, all occupied rooms' FullRunKernel steps in
   parallel, joined before the scripts read the replies. Needs the kernel's
   process-wide state (motion_revision, retail_floors, the wall clock) made
   per run and no engine singletons inside a step. Effort: days; risk:
   moderate; gain up to the kernel's share (~20-30 % of the main thread) with
   a free core, little on 1 OCPU.
3. Publication in C++ (`_objects` / `_capture_children` / the hub fields):
   ~25 % of the main thread, perhaps half of it saved. Effort: 2-4 days;
   risk: moderate (many special cases).
4. A release GDScript runtime: the export templates refuse `--path`, so the
   server would run from an exported .pck (`--main-pack`), a deploy change;
   gain untested (the release native library alone gave nothing).

### VM size (the user's decision; costs money)

The game runs on one thread: more vCPUs do not speed it up. 1 OCPU is one
physical core with two hyperthreads, and the web bridge's single-player
servers run on the sibling, slowing the main thread while both are busy. A
2-OCPU shape (4 vCPUs) would give the main thread a core of its own:
perhaps +15-35 % headroom when web players are on, nothing beyond that. A
faster core helps directly, but E5 (AMD Zen 4) is already among Oracle's
fastest per core (E6 / Zen 5, where offered, maybe +10-20 %); the free
Ampere A1 cores are slower per thread. Options 1 and 2 above only pay off
with more cores.

## Not done (largest remaining)

- Publication: the EFF boss's ~190 live objects are deep-copied and diffed
  every publication (1.3-1.9 ms each); the EGY boss's scene walk and 1,300
  art rows (~1-2 ms); Eschaton's hub fields and decor animprops (~1 ms).
- The kernel's vermin routes and WorldSnapshot upkeep (~half of a path
  room's step).
- Bots: each is a full client in-process (its own decode, body and policy);
  with the owner's bots wandering, more rooms step at once.
- Several heavy rooms at once still each step every physics frame on one
  thread (options 1-2 above).
