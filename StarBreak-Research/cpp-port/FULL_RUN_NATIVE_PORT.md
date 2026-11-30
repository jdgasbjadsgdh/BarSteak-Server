# Full runs in C++: porting the reference worker

USER-REQUIRED (2026-11-03): "port everything into godot. Use C++ for
everything too, as this is faster (read the optimization stuff)". It follows
from "It doesn't seem like quick mode can be turned off in the web version":
every full run except the Elite Fungus Cave takes its AI from
`game/runtime/full_map_worker.py`, a Python process (`ReferenceRunBridge`) that
a browser cannot start. So offline, and always in the browser, those portals
fall back to the standalone boss room and `/quick off` has nothing to start
at.

## What is being ported

The worker drives the MIT-licensed reference simulator
(`game/runtime/reference.zip`, `sc_reference.zip`; yosukira/starbreak-
singleplayer `13ee4aa5`). It answers five JSON operations on stdin/stdout:

| op | answer |
| --- | --- |
| `init_generation {map, seed}` | the run's descriptor and generated roles (`run_generation.descriptor`) |
| `generate_room {role}` | one room's recipe (`run_generation.generate_room`) |
| `init {map, seed, role}` | that room's first reply, with every object |
| `activate {role}` | another room's first reply |
| `step {role, dt, players, feedback, interact, progress}` | events, commands, flags, defeated, status (+ `sc_progress`) |

A reply's `events` are the reference's protocol deltas decoded by
`Transport._send_raw`: `props`, `clear_props`, `move`, `playsound`,
`create`/`destroy`/... general updates, `npc_say`, `announcement`,
`screenshake`. `full_run.gd` and `generated_run.gd` consume them unchanged.

Python lines behind each run (own package + the encounter maps it hosts;
measured 2026-11-03 over `sc_reference.zip`):

| run | portal | own + encounters | lines |
| --- | --- | --- | --- |
| shared core | -- | `live/` 7.5k, `run_common/` 2.0k, `localserver/*.py` (snapshot, supply, settings, wire) ~3k of 6.9k | ~13k |
| `efb_run` | Elite Frozen Blight | `efb_run` 1.5k, `ice_boss` 0.8k, `ice_mid` 0.4k | ~2.7k |
| `eff_run` | Elite Fire Forest | `eff_run` 1.2k, `fireforest` 0.9k (+ the worker's EFF policies) | ~2.3k |
| `eub_run` | Elite Undercity | `eub_run` 1.4k, `dumb_boss` 1.4k, `dumb_mid` 0.5k, `dumb_common` 1.3k | ~4.6k |
| `est_run` | Elite Sky Temple | `est_run` 1.4k, `jungle_boss` 1.8k, `jungle_mid` 0.9k, `jungle_common` 0.65k | ~4.7k |
| `etl_run` | Elite Toxic Lab | `etl_run` 1.4k, `lab_mid` 1.7k, `lab_hard` 4.0k | ~7.1k |
| `sc_run` | Star Cathedral | `sc_run` 5.9k, `sc_boss` 3.2k, `sc_hive` 0.65k, `sc_patriarch` 0.64k, `sc_bonesaw` 0.5k | ~10.9k |

About 45k lines of Python in all, plus the JSON packs they read. `egy_run`
already keeps its enemies in Godot (`GodotEnemies`); only its environment
mechanisms run in the worker.

## The design

- **One seam.** `NativeRunBridge` (GDScript) has `ReferenceRunBridge`'s API --
  `launch`, `send`, `receive`, `stop`, `error`, `in_flight` -- and hands each
  command to the C++ `FullRunKernel`, which answers exactly what the worker
  would. `WorldMissions.ready` and the two bridge users pick the native bridge
  for any map `FullRunKernel.supports(map)` says is ported, so a run moves
  over the moment it is finished, offline, on the host and in the browser.
- **C++ throughout** (`native/src/fullrun/`), per `native/README.md`: hot
  loops native, rebuilt for every committed library. The Python stays the
  reference, as GDScript is for the other native ports.
- **Identical, not similar.** `tools/full_run_native_verify` replays a
  recorded worker transcript (every command and reply of a seeded run, made
  with `research/tools/record_full_run.py` where the worker can run) through
  the kernel and requires every reply to match. That needs Python's exact
  arithmetic: `PyRandom` is CPython's `random.Random` bit for bit (MT19937,
  `init_by_array` seeding from ints and from str/bytes via SHA-512,
  `_randbelow`, and the 3.12 `sample`, `choices`, `shuffle`, `uniform`,
  `triangular`, `expovariate`), checked against Python's own output
  (`tools/py_random_verify`); floor division and modulo follow Python's signs;
  dict order is insertion order.
- **No protocol layer.** The reference encodes protobuf deltas and the worker
  decodes them again; the kernel emits the decoded events directly.

## Order

1. Foundation: `PyRandom` (+ its verify), `FullRunKernel` skeleton with
   `supports`, `NativeRunBridge` and its selection, the transcript recorder
   and `full_run_native_verify`.
2. The shared core: `run_common` (run, rooms, generation, actors, ground
   checkpoints, inventory hand-off), `live` (enemies, projectiles, motion,
   terrain, aircraft, room, constants), supply, the snapshot's object model.
3. One run end to end, proving the stack: the smallest, `eff_run` or
   `efb_run`.
4. The other runs. Each touches only its own packages once the core exists,
   so they can be ported side by side.

## Status

**2026-11-03: the foundation is in; no run is ported yet.**

- `PyRandomNative` / `fullrun::PyRandom` (`native/src/fullrun_py_random.*`):
  **216/216** against Python 3.14.7's own output -- 15 seeds (ints to 2^63,
  negative, and five strings through SHA-512), every draw the reference
  makes, SHA-256 and SHA-512 (`tools/py_random_verify.gd`). Floats are
  compared as their IEEE bytes: Godot's JSON reader misses the last bit of
  some decimals, which first looked like eleven failures. One Python quirk
  noted for the port: `triangular(4, 4, 4)` returns the int `4` itself; the
  kernel must keep Python's int/float distinction wherever a reply can show
  it.
- `FullRunKernel` (`native/src/fullrun_kernel.*`): the five operations and a
  registry of ported runs (`FULLRUN_REGISTER`); empty, so `supports` is false
  for every map.
- `NativeRunBridge` (`game/scripts/world/native_run_bridge.gd`): the bridge's
  API over the kernel; `bridge_for(map)` is now what `WorldRunCache`,
  `GeneratedRun` and `WorldMissions.ready` use. With nothing ported it hands
  back `ReferenceRunBridge` everywhere -- no change in play
  (`sc_run_game_verify` 22/22 through Python after the switch). Its replies
  are JSON round-tripped so a run sees the types the worker's JSON gives.
- Transcripts: `tools/full_run_record.gd` recorded all six runs
  (`research/data/full_run_transcripts/<map>.jsonl.gcpf`, seed 12345, every
  room generated, then every room in route order stepped 300 times at 60 Hz
  with a stand-in on its spawn; 21 MB, SC 15 MB). **The worker is
  deterministic**: two recordings of each run match in everything but
  wall-clock fields -- its own `status.*tick*_ms`, and the Cathedral's
  `sc_progress.remaining_seconds` (`sc_run/run.py` counts its 24 minutes on
  `time.monotonic`; the port does too). `tools/full_run_native_verify.gd`
  compares those by type and all else exactly; today it lists every run
  "not ported yet".
- Not in the transcripts yet: damage feedback (enemies dying, drops,
  generators), interactions, and travel between rooms mid-run. They go in
  with the runs that need them.

**Next**: the shared core (`run_common`, `live`, snapshot object model,
supply), then `efb_run` end to end against its transcript.

**2026-11-03, later (USER-REQUIRED "Just port literally everything to
C++/godot")**: scope is the whole worker, every module, no Python anywhere.

- Traced (`sys.settrace` over the efb_run transcript): 57 files, ~3,800
  executed lines on that path. The pipeline to reproduce: a room runtime
  fills a `DeltaBatch` (`live/wire.py`) -> protobuf encode/decode
  (`pb_layout.py`, driven by `plugins/runtime_pb_layouts.json` +
  `signed_wire_overrides.json`/`wire_overrides.json`) -> `WorldSnapshot.apply`
  (`world_snapshot.py`, which needs `sc_boss/motion.py` NativeMotion) -> the
  worker's `Transport._send_raw` turns the decoded delta into reply events.
  Decision: port `pb_layout` generically (encode and decode, float32
  rounding, signed-32 wrap, key order) rather than imitate its output.
  `run_generation.runtime_terrain_ids` walks every runtime object's
  attributes for terrain ids: each C++ component must report the ids it
  holds.
- Landed: `native/src/fullrun_py.*` -- Python's round (half to even), float
  and int `//` and `%`, CPython 3.12's `math.hypot` (vector_norm, with fma),
  an exactly-rounding `json.loads` (dict order kept, ints vs floats kept,
  NaN/Infinity), deepcopy, truthiness, sorted order, and `Archive` (the
  reference zip read from `res://runtime/`, so the browser has it too). It
  compiles; it has no check of its own yet.
- **Next, in order**: a check for `fullrun_py` (json, round, hypot against
  Python); `pb_layout` -> `fullrun_pb.*` (round-trip check against Python's
  encode/decode on the transcripts' deltas); `sc_boss/motion.py`;
  `world_snapshot.py`; `live/wire.py`; the worker's Transport event
  conversion; then run_common and efb_run until `full_run_native_verify`
  passes efb_run's generation replies, then its play replies.

**2026-11-03, evening: the protocol layer is ported and exact.**

| piece | C++ | Python | check (real data from the worker) |
| --- | --- | --- | --- |
| Python semantics | `fullrun_py.*` | round, //, %, math.hypot, json.loads | `tools/py_semantics_verify.gd` **60/60** (incl. every float literal of a sample of the packs) |
| protobuf codec | `fullrun_pb.*` | `pb_layout.Layouts` | `tools/pb_layout_verify.gd` **2414/2414** encodes and decodes, all six runs, CreateWorld included |
| world mirror + motion | `fullrun_snapshot.*` | `world_snapshot.WorldSnapshot`, `sc_boss/motion.NativeMotion` | `tools/snapshot_verify.gd` **126/126** documents (efb, eub, sc: 6 snapshots x 300 applies each) |
| Delta builder, events | `fullrun_wire.*` | `live/wire.DeltaBatch`, worker `Transport._send_raw` | `tools/delta_events_verify.gd` **1627/1627** (every run) |

Vectors: `research/tools/{pb_layout,snapshot,delta_event}_vectors.py` ->
`research/data/{pb,snapshot,delta}_vectors/` (each records what the worker
did while replaying a transcript recorded with `--plain`). What they taught:

- **Python's int/float distinction leaks into replies.** A finished MOVE
  answers its target as the message gave it (an int); mid-move it is a float.
  NativeMotion and WorldSnapshot carry an int flag per component.
- **`run_common.session.change` writes link `interact_`/`draw_` straight into
  the snapshot**, with no message (and Graveyard's own `change` too); the
  snapshot vectors record those writes as steps.
- `DeltaBatch` itself is not checked on its own: its output is checked
  through the transcripts once runs use it.

**2026-11-03, later: Frozen Blight generation is ported (all but `dynamic_ids`).**

- `fullrun_run.*` (run_common/run.py: `LevelRun`, `RoomInstance`,
  `room_seed`), `fullrun_gen.*` (eub_run/generator.py helpers: `digest`,
  `rect`, `refs`, `relocate`, `supports`; ice_boss/scene.py `normalize`),
  `fullrun_efb_gen.*` (efb_run's flat, sloped and tower generators with
  their validators -- the sloped/tower polygon clip in exact rationals as
  Python's `Fraction`), `fullrun_efb.cpp` (`EfbRunPack`, descriptor,
  `generate_room`). `py::json_dumps` matches `json.dumps` byte for byte
  (the generators digest their pools, their rooms, even their own `.py`
  files, read from the archive): `py_semantics_verify` 72/72.
- `full_run_native_verify -- --maps=efb_run --gen-only --ignore=dynamic_ids`:
  the stored transcript's 8 generation replies identical, and 30 more seeds
  (`full_run_record.gd --gen-only --seed=... --plain=DIR`, verify
  `--plain-dir=DIR`): **240/240 replies identical**.
- The run is registered **incomplete** (`FULLRUN_REGISTER(..., false)`):
  `FullRunKernel.registered` says the verify may replay it; `supports`
  (what the game uses) stays false until every reply matches.
- `dynamic_ids` (run_generation.runtime_terrain_ids) waits for the room
  runtime: it walks the live enemies', mechanics' and controller's state.
- Python's `list(set_of_roles)` (a reply's `defeated`) iterates in string-hash
  order, which changes per process (PYTHONHASHSEED); the recordings so far
  never had two defeated rooms. The kernel answers them sorted; the verify
  must compare that list as a set once kills are recorded.

Next: the room runtime -- run_common/actors.py ActorSession, efb_run's
enemies/abilities/mites/physics/mechanics/presentation, the live/ modules
they use, then ice_mid/ice_boss for the mid and boss rooms.

**2026-11-03, night: Elite Frozen Blight runs on C++ in the game.**
`FullRunKernel.supports("efb_run")` is true: its portal plays the whole run
(quick mode off) with no Python worker, offline and in the browser.

- `fullrun_actors.*` -- the shared room host, for every run still to come:
  `ActorSession` (run_common/actors.py: wire clock, lifetimes, birth offsets,
  feedback, retirement), `SupplyDrops` with game_settings' default rates
  (the worker has no settings file), `change` / `apply_progress` /
  `initial_snapshot` (run_common/session.py), and `Worker`
  (FullRunWorker's activate / step / reply, Bridge, PlayerState, and the
  Transport that turns each sent Delta into reply events and snapshot
  updates).
- `fullrun_efb_live.*` -- efb_run's abilities, physics (shape 0-4 SAT,
  triangle terrain over etl_motion.Terrain), mites (the IceBossController
  creature methods they borrow), enemies, mechanics, presentation.
- `fullrun_ice.*` -- ice_boss and ice_mid controllers and their live
  sessions, bound to the run's own room (efb_run/encounters.py).
- `FullRunKernel.request_text`: the command as JSON text, parsed as the
  worker's json.loads parses it. `NativeRunBridge` sends that, as
  ReferenceRunBridge does; through Godot's JSON every number had become a
  float, and an int `reason: 5` became 5.0 (a different destroy reason).
- `dynamic_ids` (run_generation.runtime_terrain_ids) is the controllers'
  own report of the terrain ids they hold.

Checks:

| check | result |
| --- | --- |
| `full_run_native_verify -- --maps=efb_run` | **2,115** replies identical (`efb_run.jsonl.gcpf`: generation + every room 300 steps at spawn) |
| same, `efb_run_combat.jsonl.gcpf` | **26,415** replies identical: every room 2,400 steps, the boss 12,000, with `full_run_record.gd --combat` (the stand-in walks to the nearest enemy, hits it, reports old projectiles blocked): kills, supply drops, eggs hatching, the mid-boss's three phases and victory, the boss's body/horn phases, waves, large form, spikes, death and the run's completion |
| `efb_run_game_verify` (new) | **22/22**: portal entry, native bridge, enemies in each room, Godot damage killing them, both encounters, release on leaving |
| `full_run_playable_verify` | 3797/3797 |

Two kinds of difference between two Python runs, compared loosely:
`defeated` (Python set order, per-process string hashing; compared as a
set), and the encounter rooms' loot (`efb_run/encounters.create` gives them
`SupplyDrops(runtime, 'efb_run')`, an unseeded `random.Random()`; their
`createloot` events are left out). The port draws that one from the OS too.

Platform note: the transcripts are macOS's. The port calls the C library's
`atan2`/`sin`/`cos` as CPython does there; Windows (mingw) and the browser
(musl) may differ in a last bit, so a run there is the same game but not
bit-identical to macOS Python.

Next: eff_run, eub_run, est_run, etl_run, sc_run on the same core.

**2026-11-04: Elite Fire Forest runs on C++ in the game.**

- `fullrun_eff_gen.*`: EffRunPack.room with the module, fixed-third and
  fifth-room generators, the seam collar (walls.py + wall_backing
  `_rectangles`), and fireforest/scene.py's mid/boss arenas. The fifth
  generator's validate/validate_parts are not run (every allowed order is a
  compiled interface; they can only raise). The collar's frontier set order
  is not reproduced: no cell is reachable from two structure vids
  (`research/tools` check, 0 conflicts in 300 generated rooms).
- `fullrun_eff_live.*`: eff_run physics/presentation/mechanics/enemies with
  the worker's own EFF policies (eff_capture_policy.py, the flyer walls, the
  drop policy) and the Forest frog/bug law (`_Fauna`).
- `fullrun_forest.*`: ForestController as MeasuredForestController changes
  it, ForestLiveSession with the drop policy's boss bundles.
- `WorkerRun` (fullrun_actors.h): the generic five operations every run uses.

| check | result |
| --- | --- |
| generation, 21 seeds | 189/189 replies identical |
| `eff_run.jsonl.gcpf` | 2,417 replies identical |
| `eff_run_combat.jsonl.gcpf` (every room 2,400 steps, boss 14,000) | **30,817** identical: kills, drops, troopers, mid-boss and boss fights to victory |
| `eff_run_game_verify` (new) | 22/22 |

The Forest encounters roll loot on an unseeded rng too (`SupplyDrops(self,
'forest_'+KIND)`); their `createloot` events are compared loosely, as Frozen
Blight's.

**2026-11-04, later: Elite Undercity, all but its boss.**
Registered incomplete (the game still uses Python for it).

- `fullrun_eub_gen.*`: EubRunPack, the module assembler, and route.py's typed
  route (EubRoutePlanner / EubPlannedPack / EubLevelRun). Generation: 10/10
  replies identical, 216 rooms over 20 seeds identical.
- `fullrun_pylit.*`: a reader for a Python module's literal constants
  (dumb_common/params.py, eub_run/profiles.py stay in the archive as source).
- `fullrun_dumb.*`: Dumb's shared actor host (DumbActorHost), npcs.py NPC law,
  physics, motion, DumbBossPack data, the wave controller. Virtual methods are
  the ones the Python hosts override (ExplorationEnemies rebinding npcs.tick
  with its own fly/ground steps and LIGHT_SHOT_GAPS_S).
- `fullrun_eub_live.cpp`: EUB enemies (with `_Batch`), mechanics (switches,
  lasers, spawners, wall turrets, lifts, telepads), presentation, wave chamber.
- `fullrun_dumb_mid.cpp`: Betty (dumb_mid controller + session).
- `dynamic_ids`: `terrain_visit` walks Python-shaped values as
  run_generation's visit() does; EUB's enemies hold the whole actor table, so
  every terrain id it holds is listed.
- `eub_run.jsonl.gcpf`: **2,408** play replies identical (every room through
  the mid-boss and the approach); the boss room (dumb_boss: controller 433,
  session 612, params 313 lines) is next.

**2026-11-04, night: every full run is ported; the game uses C++ for all six.**

| run | C++ | generation | transcripts (identical replies) | in the game |
| --- | --- | --- | --- | --- |
| `eub_run` | `fullrun_eub*`, `fullrun_dumb*` (Zomputer boss) | 10 + 216 rooms over 20 seeds | `eub_run` 2,719; `eub_run_combat` 51,819 (boss defeated, run completed) | `eub_run_game_verify` 22/22 |
| `est_run` | `fullrun_est*`, `fullrun_jungle*` | 12 extra seeds | `est_run` 2,417; `est_run_combat` 49,417 (mid + boss defeated) | `est_run_game_verify` 22/22 |
| `etl_run` | `fullrun_etl*`, `fullrun_lab_mid.cpp`, `fullrun_lab_hard*` | 11 + 12 seeds | `etl_run` 3,021; `etl_run_combat` 58,221 (Lab mid + Zomputer C2 defeated) | `etl_run_game_verify` 22/22 |
| `sc_run` | `fullrun_sc*` | 31 + 12 seeds x 31 | `sc_run` 9,061; `sc_run_combat` 109,861 | `sc_run_native_game_verify` 18/18, `sc_run_game_verify` 22/22 |

The Cathedral (`sc_run`, ~11k Python lines) in C++:

- `fullrun_sc_gen.*`: ScContent, the corridor module assembler (with the
  collar's top row), MonkPopulation, directed.py's door graph (its
  DirectionMismatch retries are a flag: the library builds without
  exceptions), layout.embed and validate's port-rotation face count, and
  doors.arrival for `generate_room`'s entries (new `Worker::compile_room`).
- `fullrun_sc_rooms.h`, `fullrun_sc_mech.cpp`, `fullrun_sc_enemies.cpp`: the
  exploration rooms (ScMechanics with ScEngine, ScEnemies with
  ScProjectiles). Controller state stays in Python-shaped Dictionaries so
  `terrain_visit` sees what run_generation's walk sees.
- `fullrun_sc.cpp`: ScLevelRun (Gens, timer, collapse, `allows`, the
  `sc_progress` status) and the worker's own sc_run paths: re-snapshot on a
  revisit with `_clear_transients` and the absence reconcile, the task and
  minute sprites, Gen/timer announcements, collapse shakes, the boss warp
  command, and the progress flush. New core hooks: `Worker::activate(role,
  reply, resume)` is virtual, plus `after_runtime_step`, `progress`,
  `after_progress`, `decorate_reply`; `LevelRun::allows`/`status` are virtual.
- Encounters (`fullrun_sc_encounters.h`): Patriarch, Hive, Bonesaw, and the
  boss (`fullrun_sc_boss_course.*` for choreography/kinematics/plinko/
  collision and the course compiler, `fullrun_sc_boss.cpp` for
  ScBossController and the session).

Things the Cathedral needed that the other runs did not:

- `sc_reference.zip` is newer Python than `reference.zip`. Its
  `sc_boss/motion.py` integrates an unaccelerated velocity with the wire's
  `>> 8`, grows spirals (`ravel`/`rbvel`, `radiusbmp` defaulting to
  `radiusamp`), and its `world_snapshot.py` drops a property-only scalar
  ModifyProps and advances spiral radii. `fullrun::motion_revision`
  (fullrun_snapshot.h) selects that arithmetic; FullRunKernel sets it per
  request from its run's map.
- The worker's Python is 3.14: `sum()` of floats is compensated (Neumaier,
  since 3.12). `py::sum` does the same; the boss course compiler needs it
  (a route's length decided whether a paced waypoint got one more point).
- The firing-sequence timer runs on `time.monotonic`. The verify freezes the
  kernel's clock (`py_probe('freeze_wall_clock')`) and sets it before each
  command to the worker's own elapsed time, which every reply's
  `sc_progress.remaining_seconds` gives (`1440 + 120 * gens - remaining`), so
  minute notices, minute sprites and the collapse land on the recorded
  steps. `collapse_age` is compared by type, as `remaining_seconds` is. In
  the game the clock is the real one.
- `sc_boss`'s loot is `SupplyDrops(self, 'sc_boss')`, unseeded; its
  `createloot` events are left out of the comparison like the other
  encounters'.

`sc_run_combat` (every room 2,400 steps, `mid_hive` 6,000, `mid_bonesaw`
9,000, `boss` 30,000): combat in every exploration room, the Patriarch
duel, the Hive killed, both Bonesaws, all four Gens, the collapse, and 500 s
of the boss: the split, the shatter into a compiled course, its formations
and attacks, squids, eye shots. The stand-in never damages the head past
stage 1, so the second generation, the fine loop and the final stage are
not in a transcript yet (they share the compiler and session code the
transcript covers).

Not covered by any transcript, in any run: revisiting a room (the
recordings visit each room once). A combat stand-in that targets the boss
head would cover the Cathedral's later stages.

**2026-11-09: the Elite Graveyard (`egy_run`) is ported too** -- every full
run now runs on the kernel. Its worker path (sc_reference.zip, so
`motion_revision` 1; environment mechanisms only, the AI/mid/boss being
Godot's) is in `fullrun_egy*.cpp`; transcripts `egy_run.jsonl.gcpf` 3,614 and
`egy_run_combat.jsonl.gcpf` 14,414 replies identical, 22 more generation seeds
identical, `tools/egy_run_game_verify` 48/48 with Python unavailable. Details
and gaps: `research/docs/EGY_RUN_CPP_PORT.md`.

**2026-11-09: the Cathedral boss departs from the reference on purpose** in
three places, all from a solo no-hit video
([SC_BOSS_VIDEO_2026-11-09.md](SC_BOSS_VIDEO_2026-11-09.md)): phase 5 waits
only for an active upper-bar window (not for `final_unlock_at`), stage 5
sends the 4 / 8 150 ms rumble, and the first spout/bomb wave is P5 start +
6.65 s. None of it is reached by the transcripts (their stand-in stays in
stage 1): `sc_run` and `sc_run_combat` stay identical.
