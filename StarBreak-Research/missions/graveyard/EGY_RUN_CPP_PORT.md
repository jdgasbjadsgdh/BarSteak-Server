# Elite Graveyard full run in C++ (2026-11-09)

The Elite Graveyard (`egy_run`) was the last full run whose room environment
came from the Python reference worker (`game/runtime/full_map_worker.py`).
It now runs on the C++ full-run kernel like the other six
(`research/docs/FULL_RUN_NATIVE_PORT.md`), so the Graveyard portal works with
no Python: offline, on hosts without the bundled interpreter, and in the
browser build. `FullRunKernel.supports("egy_run")` is true, so
`NativeRunBridge.bridge_for` / `WorldMissions.ready` pick it with no
GDScript change.

## What the worker did for EGY, and what was ported

For `egy_run` the worker only hosts the exploration rooms' environment: the
enemies' AI is Godot's (`scripts/missions/full_run_egy.gd`), the mid is
`hulk_mid.gd`, and the boss is the Room-native EGY fight (`egy_run@boss@`).
The worker refuses to activate `mid`/`boss`. It reads **`sc_reference.zip`**
(`ReferenceRunBridge.NEWER_REFERENCE`), whose `world_snapshot.py` differs from
`reference.zip`'s, so the kernel runs EGY at `motion_revision` 1 as it does
the Cathedral.

| C++ | Python it follows (sc_reference.zip) |
| --- | --- |
| `native/src/fullrun_egy_gen.{h,cpp}` | `egy_run/scene.py` EgyRunPack (native room library, eligible bases, mid trap roll), `generator.py` EgyModuleGenerator + EgyConnectionComposer (graph-cut connectors, terminal caps, internal module slots), `arrivals.py` choose_safe_arrival, `hulk_mid/scene.py` rolled_objects / seat_side / body_bounds |
| `native/src/fullrun_egy_live.{h,cpp}` | `full_map_worker.GodotEnemies` (the `egy_actor` hand-off), `egy_run/presentation.py`, `egy_run/mechanics.py` ExplorationMechanics (danger fire cycles, force fields + generators, standing/rolling barrels, crane hooks + falling cargo, sensor canisters) on the shared `ActorSession` |
| `native/src/fullrun_egy.cpp` | `egy_run/run.py` EgyRun (switches, mid, boss gate, `allows`), `session.py` `_initial_snapshot` / `_progress`, `FullRunWorker.activate`/`step` for egy_run (the `progress` each step carries; mid/boss refusal), `run_generation.generate_room` (no dynamic ids for mid/boss) |
| `native/src/fullrun_kernel.cpp` (1 line) | `motion_revision = 1` for `egy_run` too |

~2.5k lines of C++ for ~1.7k lines of Python on the worker's path
(`egy_run/enemies.py`, 1.4k lines, is never run by the worker for EGY).

One difference in how, not what: EgyRunPack parses all ~150 native-library
rooms up front to learn which are eligible. The port scans only each file's
top-level `"variant"` and parses a room when the run asks for it; the
eligible lists and their order are the same (every seed's room choice
matches).

## Evidence

Reference transcripts were recorded with the Python worker
(`tools/full_run_record.gd`, now EGY-aware: sc_reference.zip, mid/boss
skipped as the worker refuses them, the `progress` the game sends each step,
the hall revisited with every switch on, barrels rolled by interaction, field
generators damaged, native `destroy` and `client-damage` feedback):

| check | result |
| --- | --- |
| `full_run_native_verify -- --maps=egy_run` | `egy_run.jsonl.gcpf` (seed 12345, 600 steps per room) **3,614** replies identical; `egy_run_combat.jsonl.gcpf` (2,400 steps per room, combat stand-in) **14,414** identical |
| generation, 22 more seeds (`--gen-only --plain-dir`) | **176/176** replies identical (15 entry, 19 hall, 17 green, 19 purple bases; graph-cut and terminal-cap connectors), incl. `dynamic_ids` |
| `tools/egy_run_game_verify.tscn -- --expect-no-python`, run from a copy of `game/` without `runtime/manifest.json` and `full_map_worker.py` (`ReferenceRunBridge.available()` false) | **48/48**: portal, native bridge, every room stepping, fire cycles, barrel roll by interaction, Godot damage on a generator opening its field, green/purple/yellow switches (yellow only after the mid), hall forcefields gone and boss gate open, hulk_mid mid, EGY boss fight, AI released on leaving |
| the other six runs' transcripts on the same library | see "Regression" below |

What the transcripts exercise: ~2,400 fire panels' warning/active/cooldown
cycles, 54 barrels rolled and 58 exploded (fall, terrain hit, blast), crane
hooks killed and their cargo falling and landing, up to 6 fields opened per
room, the switch/door/gate/forcefield progress in the hall (live and on a
revisit), Godot-side enemy kills through the generic actor path.

### Regression

`full_run_native_verify` (all seven maps) on the library with the EGY port
(it also carries every other session's uncommitted C++ of that morning):
13 of 14 transcripts identical (efb, eff, est, etl, sc, egy, plain and
combat; eub plain). `eub_run_combat` differs at the Zomputer boss's first
hit (reply 26,912 of 51,819: hitpoints 75000 vs the reference's 74880). That
is an uncommitted edit outside this port: `fullrun_dumb_boss.cpp`
`boss_hitpoints()` now counts only the gates still to clear (a deliberate
change from the reference's "all gates minus all damage"). The EGY work
touches no eub/dumb code; `motion_revision` changes for `egy_run` only.

## Library

`game/bin/libbarsteak.macos.template_debug` at 2026-11-09 10:44 (built by
another session from the shared object directory) already contains these
objects; it was left in place rather than replaced, because it also carries
a newer `starbreak_server` change. Its EGY parity was re-checked on that
exact binary (above). **Stale**: the macOS release, Windows (debug/release)
and Web (debug/release) libraries do not have the EGY port yet; until they
are rebuilt those builds still need Python for EGY (the browser build has no
Graveyard full run).

## Remaining gaps

- **Sensor canisters** (`hulk.unstableseekercanister` → miniseeker,
  `egy_actor` command) are ported but no native-library room contains one,
  so no transcript can reach them.
- **Internal module slots** (`EgyModuleGenerator`'s pool recipes) are ported
  but the shipped pool keys its recipes by capture variants (`entry-6`, ...)
  while every room now comes from the native library (`entry-native-...`), so
  the slot loop never runs with this data; only connector assembly does.
- **The yellow switch** is in the `mid` room, which only Godot hosts; its
  progress reaches the worker as `progress.activated.yellow` (covered).
- Revisits are covered for the hall only.
- Platform maths: as for the other runs, transcripts are macOS's; another
  platform's libm may differ in a last bit (the fall integrator uses only
  +,-,*,/ so it is exact everywhere; `py::hypot` is CPython's).
