# Room build time on the server (2026-11-17)

Task (main session): cut the Godot-side time a room build stops the server for,
which freezes players while a run starts. Starting points (round 5 of
SERVER_FRAME_PERF.md, a loaded Mac, seed 12345): the ESC entry room ~0.87 s,
the Cathedral's 30-room prebuild on its host ~1.8 s plus the run descriptor and
the AI init, EGY's boss scene on its first build ~1 s. Background:
REDUNDANCY_AUDIT.md B2.

Scope: how a room builds (game/scripts/world/, the mission scene setup, the art
it loads). Where rooms build (`retail_game.gd` `_prebuild_run`, the split of a
run over hosts, `room_hosts.gd`, `full_run.gd`, `native_run_bridge.gd`, the
kernel) belongs to the perf session; proposals for those are at the end.

## Measuring

- `research/tools/perf/room_build_bench.gd`: the real server scene started as a
  room host (`--room-host`, no hub needed), rooms built through
  `RetailGame.ensure_room`, one fresh process per plan, so a process's first
  build is measured as on a new live host. `BENCH_PLAN` is a list of
  `<map>:<instance>:<seed>` (a seed of its own per instance, as live) and
  `wait:<frames>`. On a room host the Cathedral's first room prebuilds the run,
  as live. `BENCH_RECIPES=1` prints every recipe's md5 (byte-identity checks).
- `research/tools/perf/room_build_cpu.py PROJECT OUT PLAN`: per build, the main
  thread's CPU time, the wall time and the process's retired instructions,
  read from outside around each build (the bench waits at each boundary).
- This Mac ran at load average 40-100 the whole afternoon (other sessions' load
  tests on 8 cores). Wall time swung 5-10x between identical runs, and CPU time
  moved too (efficiency cores). So every A/B below is interleaved
  (before, after, before, after, ...) and reports instructions, which do not
  depend on load, beside main-thread CPU and wall medians.
- "Before" is an overlay project: the checkout as it is (other sessions'
  changes included) with only the files of this work put back; both sides use
  the same native library built from the current tree (no native change here).

## Where the time went (MEASURED)

ESC first instance on a host (live settings: kernel thread on, prefetch on), the
main thread, by category (wall, loaded Mac):

| | share |
|---|---|
| kernel calls on the main thread: the run descriptor (`init_generation`) | 27 % |
| the AI kernel's `init` (entry) | 19 % |
| room recipes generated in-process | 11 % |
| waiting for the prefetch worker's recipes | 19 % |
| WorldObject creation (3,752 objects: node, sprite, bodies, hurtboxes) | 15 % |
| the rest (room nodes, terrain bodies, adapters, data, scene capture) | 9 % |

- A host's first instance cost 42 G instructions, its second 28 G (kernel on the
  main thread, prefetch off): ~14 G is one-time. Much of it was art.
- **Art packs**: `BpbDocument` parsed every clip of a pack on its first use, in
  GDScript: `sc` 382-700 ms and +67 MB, `scboss` 186-325 ms/+32 MB, `hulk`
  555-841 ms/+98 MB, `base` 760-1229 ms/+129 MB. That first use was inside a
  room build on every fresh host: the EGY entry room (443 ms), the EGY boss
  decor (518 ms), the ESC boss head (464 ms).
- **Recipes**: one prefetch worker made the run's rooms in order; the main
  thread made each room itself until the worker's first room was compared
  (the worker first boots and makes its own descriptor), then waited on it
  room after room (0.05-0.42 s a room, the boss 0.9 s, loaded Mac).
- **The EGY boss's scene capture**: nearly all of it was
  `BpbLibrary.original_region`, which scanned the set's whole layout (hulk:
  1,395 rows) for each of 1,247 draw commands.
- **The kernel** (descriptor, AI init, recipes, activations) runs under one
  process-wide lock (kernels share mutable state), so kernel work on the kernel
  thread and on the main thread never overlap; moving a kernel call to the
  kernel thread only helps while the main thread has Godot work to do.
- A boot warm-up of the Cathedral kernels (an `init_generation` each) saved
  nothing measurable (39.8 G vs 39.7 G) and cost seconds of boot: not done.

## Changes

1. **Clips parsed on first use** (`game/scripts/bpb/bpb_document.gd`). Loading a
   pack reads its pages, names, walls and tiles as before, and for each clip
   only its byte range and name; a clip is parsed the first time
   `animation`, `animations_named` or `animations` asks for it, and is the same
   object afterwards (so `ClosedPortalArt`'s repair stays). The file's bytes are
   kept until every clip is parsed. Loads: `sc` 10 ms/+2 MB (was 382-700 ms,
   +67 MB), `scboss` 3 ms (186-325), `hulk` 13 ms/+2 MB (555-841, +98 MB),
   `base` 40 ms/+6 MB (760-1229, +129 MB); loading all 81 packs 18.4 s -> 3.0 s.
   Checked identical on every pack (below).
2. **Host boot warm-up** (`game/scripts/world/host_warmup.gd`, new; hooked in
   `retail_game.gd` `_start_room_hosts` in place of its one-line `sc` warm-up,
   same `BARSTEAK_HOST_WARM=0` switch). A room host parses every clip of `sc`
   (as the old warm-up did, which the lazy parse would otherwise have moved
   back into the build) and of `scboss` (which the boss room's build used to
   parse). ESC first instance, kernel on the main thread: 42.2 -> 39.7 G
   instructions.
3. **Prefetch workers** (`game/scripts/world/generated_run.gd`,
   `run_prefetch_worker.gd`):
   - they start beside the run's own descriptor instead of after it; each works
     out its rooms from its own copy of the descriptor
     (`run_prefetch_worker.gd` `split_roles`, which the server uses too);
   - two workers share the rooms (every other room in the order the prebuild
     asks for them), plus the Cathedral boss's own as before
     (`BARSTEAK_RUN_PREFETCH_WORKERS`, 1-4; 1 is the old split);
   - a room whose worker has not reached it is made in-process at once and
     claimed (`<role>.claim`, which the worker skips), instead of an idle wait;
     the main thread still waits for a room its worker is making now (up to 5 s,
     as before), and the first room made in-process is still the one compared
     with the worker's before any worker recipe is used.
   A worker peaks at ~245 MB and ~3 s of CPU (ESC, 15 rooms), niced as before.
4. **Atlas regions indexed** (`game/scripts/texture_atlas_importer.gd`):
   `original_region` looks only at the set's rows of that page (file order, so
   the first match is the same) and remembers each answer. The EGY boss's scene
   capture: 1,592 -> 191 ms at load ~45 (the lookups 1.1-1.4 s -> 2 ms).
5. Tools: `research/tools/perf/room_build_bench.gd`, `room_build_cpu.py` (new);
   `research/tools/perf/runtime_lag/zombie_check.py` reads every worker's pid
   from the prefetch line (which keeps `pid=` and adds `workers=`).

## Results

Side by side, same seed (12345), live settings (kernel thread on, prefetch on),
a fresh room-host process per run, before and after interleaved three times;
medians. Load average 40-50 throughout (wall times are several times an idle
Mac's; compare within a row).

| build (first on the host) | main-thread CPU, ms | instructions, G | wall, s |
|---|---|---|---|
| ESC entry + its 29-room prebuild | 2135 -> 1683 (-21 %) | 21.8 -> 17.7 (-19 %) | 15.7 -> 12.8 |
| SC entry + its 29-room prebuild | 1794 -> 1512 (-16 %) | 20.1 -> 16.7 (-17 %) | 11.9 -> 10.0 |
| EGY boss room | 1012 -> 504 (-50 %) | 11.38 -> 5.68 (-50 %) | 5.09 -> 1.67 |
| EGY entry room | 1290 -> 869 (-33 %) | 15.29 -> 10.33 (-32 %) | 5.31 -> 2.86 |

(Instructions are the whole process's: they include the kernel thread's
activations, which run beside the main thread.)

On a warm host (its second ESC instance, seed 12345, after one with seed 777;
three interleaved pairs) main-thread CPU went 1435 -> 1363 ms (-5 %); its
instructions and wall time were within the noise (the first instance's
kernel-thread work overlaps the window). Most of the gain is per fresh host
process and per first use of a pack: hosts restart (RECYCLE_MB, deploys), and
every host meets each mission's packs for the first time. With the load at
40-50 on 8 cores, the second prefetch worker had no spare core to run on; the
wall-time effect of the worker changes needs a quieter machine (or Oracle) to
read. Static memory after the
build, same runs: ESC 800 -> 636 MB, SC prebuild 688 -> 568 MB, EGY boss
443 -> 278 MB, EGY entry 456 -> 306 MB (the packs' unused clips are never
parsed; a host now parses all of `scboss` at boot, which the Cathedral's boss
room used to parse anyway).

## Checks

This Mac, an overlay project of the checkout with the macOS debug library built
from the current native tree (`game/bin` not replaced), `BARSTEAK_GLUE_NATIVE`
on and off:

- Same output:
  - every clip, name, sprite, alias, wall, tile and version of all 81 `.bpb`
    packs, lazy against the old eager parser (by name, in reverse, as the
    whole list, identity): 48,196/48,196 (scratch `bpb_lazy_verify.gd`);
  - `original_region` against the old scan, every layout row's rect, crops,
    misses, twice (the cache): 139,360/139,360;
  - recipes: the md5 of every room's recipe with the new workers (2 and 3, and
    1 for EGY) equal to all of them made in-process: esc_run 12345, sc_run 777,
    egy_run 777 (`BENCH_RECIPES=1`).
- Boots: hub and room host, 0 script errors (the host's warm-up: 400 clips).
- `full_run_playable_verify`, per map: fb, efb, eff, eub, est, egy, etl, efc,
  sc, esc, evq all PASS (379 / 438 / 358 / 386 / 546 / 121 / 771 / 662 / 858 /
  858 / 435). derelict_run stops on the tool's own pack table (line 96, no
  `derelict_run` entry), the same on the before overlay (pre-existing).
- `full_run_native_verify`: 7 ported, 0 failing.
- `server_glue_verify`: 86,311/86,316 under load 40+, the five differences all
  `credit_loop` clock values 1-13 ms apart (the tool counts a tick as "now"
  only within 100 ms of the case's start); its `credit_loop` part alone then
  passed 1200/1200 twice on both trees. The before overlay's full run: 86,316.
- `egy_verify`: 76/77, the failure "the EGY MissionPortal exists" (Eschaton's
  portal), the same on the before overlay. `sc_verify` stops on its line 100
  (`SC_ONE_WAY_RECTS` is empty), the same on the before overlay; instead
  `sc_run_native_game_verify` 18/18 and `esc_run_verify` 108/108.
- Wire: `room_host_wire_check` PASS, `sc_boss_fight_check duo` PASS.
- `zombie_check.py` (esc boss + egy boss): 5 workers, all reaped, PASS.

## Proposals (not done here: other sessions' files)

What is left of the ESC first instance's main thread is mostly kernel calls and
WorldObject creation. In order of expected gain:

1. **The AI kernel's `init` on the kernel thread** (perf session,
   `native_run_bridge.gd` `send`: `"init"` beside `"step"` and `"activate"`).
   It is the entry's activation on a new kernel (~19 % of the main thread
   above, 0.2-0.4 s on an idle Mac); the room already waits for its activation
   reply before stepping (`full_run.gd` `_initialized`), and the replies keep
   their order. Its gain is bounded by the kernel lock: the main thread's next
   kernel call waits for it. With the workers now starting beside the
   descriptor, fewer of the prebuild's rooms need one.
2. **The prebuild after the first player's CreateWorld** (perf session,
   `retail_game.gd` `_prebuild_run`): build the instance's other rooms a few a
   frame after the trip, while the clients load the world, instead of inside
   the first player's trip. The first loading screen would hold only the entry
   room; a trip into a room not built yet builds it at once, as before the
   prebuild.
3. **One kernel factory per instance** (perf session, `fullrun_kernel.cpp`): an
   instance makes its run twice in-process (`init_generation` for the
   descriptor and recipes, `init` for the AI; MEASURED about equal, the
   factory being most of each). The AI kernel answering the descriptor, or
   the generation kernel becoming the AI kernel, would save one; it needs a
   determinism check (`full_run_native_verify`).
4. **WorldObject construction in C++** (this area, not attempted): 3,752 objects
   for an ESC run, spread over many small costs (the node and its script
   members, a BpbSprite and its clock node, terrain bodies, hurtboxes, the
   first art placement); no single piece is worth more than a few percent.
