# Native code

Everything BarSteak runs is here, and none of it needs Godot (removed from the
source on 2026-11-29, USER-REQUESTED: "for barsteak source remove all the godot
shit plz"; the git history keeps the GDExtension build).

- `src/`: the server's game logic, ported from GDScript: the original client's
  transport and codec (`starbreak_protocol`, `fullrun_pb`, `fullrun_py*`), the
  run kernels (`fullrun_*`), missions (`ma_*`, `mb_*`), items, saves, shops and
  the rest. `standalone/PORTED_MODULES` lists the files the standalone build
  compiles; every file here is in it or included by one. They still use the
  `godot::` types (Variant, String, Dictionary, Vector2, ...), which the
  standalone's compat layer provides.
- `standalone/`: the live server and bridge (`barsteak_server`,
  `barsteak_web_bridge`), the compat layer (`compat/`), the godot-cpp math files
  it reuses (`third_party/godot-cpp`, vendored), room data loading, tools and
  checks. Build: `cd native/standalone && scons -Q -j4` (macOS clang, Linux GCC).
  See [standalone/README.md](standalone/README.md) and the
  [clean-checkout build](../research/docs/standalone-handoff/standalone-a1-install.md).
- `client/`: the StarBreak client add-ons, not Godot: the module source
  (`retail_menu.cpp`, built for macOS by `research/tools/mac_installer/build.sh`),
  the Windows DLL and launcher (`client/windows/build.sh`, MinGW) and the updater.

Speed rule (USER-STATED 2026-10-25, still in force): speed work on a hot loop
(per mob, per shot, per object, per frame) is done by moving that loop into
C++; measure first, port the biggest cost, never change behaviour while
porting, and write the C++ to round as GDScript did (Vector2/Rect2 math in
32-bit floats, scalar math in doubles, no fused multiply-adds: the standalone
SConstruct's `-ffp-contract=off`).

## History: the GDExtension (removed 2026-11-29)

Everything below described the Godot build of `src/` (the `barsteak`
GDExtension in `game/bin`, built by `native/SConstruct` against `godot-cpp`).
Those files, the GDScript that called them and the build commands are gone; the
`*_native_verify` scenes and `ClassDB.class_exists` gates it mentions no longer
exist.

#### Native code (GDExtension)

**Original-client server (2026-11-08):** `StarBreakProtocol` and
`StarBreakServer` implement the retail transport and server session in C++.
Reuse the other simulator's native codec and world deltas; keep the original
client's gameplay intact. All new server logic goes here, with the remaining
systems moving to C++ as they are integrated. See
[`ORIGINAL_CLIENT_SERVER.md`](../research/docs/ORIGINAL_CLIENT_SERVER.md).

**Runtime direction (USER-REQUIRED):** move game logic into Godot/C++ and add
no new Python runtime systems. All seven full runs use the native worker
(`FullRunKernel`, `research/docs/FULL_RUN_NATIVE_PORT.md`); generated EGY
joined them on 2026-11-09 (`research/docs/EGY_RUN_CPP_PORT.md`; only the
macOS debug library had been rebuilt with it then). The custom Godot
encounters and native-client adapters retain GDScript. Python verification
programs are external development tools.

**The rule (USER-STATED 2026-10-25: "optimize the rest of the game in this way
too and make a note to always do it that way"):** speed work on a hot loop
(per mob, per shot, per object, per frame) is done by moving that loop here,
not by tuning more GDScript. Measure first (`tools/etl_perf_probe`), port the
biggest cost, keep the GDScript as the fallback and the reference (a
`ClassDB.class_exists` gate and `-- --no-native`), prove the two identical
every step with a `*_native_verify` tool, never change behaviour while
porting, and rebuild every committed library (below) in the same change. Write
the C++ to round as GDScript does: Vector2/Rect2 math in 32-bit floats,
scalar math in doubles, no fused multiply-adds (`SConstruct`).

How to port (the pattern that worked for the mobs): leave the state in the
GDScript members and work on them from C++ (`Object::get` / `set` by a
`StringName` cost ~20 ns here, a GDScript method call ~75 ns, an engine
call ~4 ns), so nothing else that reads them changes; mirror each GDScript
function by name, in the same order of random draws; call the GDScript for
anything rare. `Variant::booleanize()` is GDScript's `x != null` (a freed
object is null). A per-node `_process` keeps its place in the frame when the
C++ is a native internal first child of that node (BpbSpriteClock).

C++ for the game's hot loops: the per-object stepping that dominates a crowded
fight's physics step (`research/docs/PERFORMANCE.md`). GDScript calls it through
`BarSteakNative` and keeps its own code as the fallback wherever the library is
not built (`ClassDB.class_exists("BarSteakNative")`), so the game still runs
everywhere; only the speed differs.

- `src/` the library; `SConstruct` builds it into `game/bin/`.
  - `WorldStepper` / `WorldObjectCore`: the ETL-style rooms' objects
    (`WorldHost`, `WorldObject`) stepped in one loop: lifetime, every motion
    law, the anim and pose clocks, the art's clip time, the far-player test.
    The GDScript calls stay for the rare parts (a hit, a trigger, a block, a
    flash, prop changes). `-- --no-native` turns it off for a run.
  - `ScShotKernel`: the Star Cathedral shots' sweeps (`SCShot`'s wall and
    platform sweeps, landings, the plinkos' bounces). Check:
    `tools/sc_native_verify`.
  - `ScShotStepper`: the Cathedral shots' whole step (`SCShot.step_driven`):
    recorded paths, falls, the homing orb, bombs, bits, the touch gate, the
    art. Check: `tools/sc_native_verify` (art traced too).
  - `EgyShotStepper`: every Graveyard shot kind, stepped by its fight
    (`EgyFight.step`): charge, life, homing, the rocket's push, falls,
    grenade bounces and pulses, napalm landing and riding, rays, moves, the
    touch gate, facing. Check: `tools/egy_native_verify`.
  - `EgyMobStepper`: the Graveyards' mobs (`EgyEnemy`): the per-frame step,
    poses, the hit test's gate, both machines and every state of the cover,
    melee, patrol and mech machines, the probes, the ship-ledge test. The
    mob's state stays its GDScript members (read / written from C++, ~20 ns
    each); rare events (an attack's start, shots, a wake, a death, the flash,
    the touch) are still GDScript, called by name. Check:
    `tools/egy_native_verify`. Also the ledge-drop rolls
    (`EgyFight._step_ledge_drops`).
  - `BpbSpriteClock`: every BpbSprite's animation clock (`_process`). Each
    sprite gets one as its internal first child, so it ticks in the
    sprite's own place of the frame (listeners and readers see the same
    thing at the same moment); `BpbSprite.set_ticking` switches it. Check:
    `tools/sprite_native_verify`.
  - `BpbDraw`: every-frame drawing: a sprite's baked parts
    (`BpbSprite._draw`) and the health numbers (`EnemyHealthNumbers.paint`).
    Check: `tools/sprite_native_verify --draw` (frames pixel for pixel).
  - `WorldStepper`'s terrain index: `WorldHost.terrain_overlaps` (the room's
    rects and polygons in cells, the terrain objects once a frame) and
    `WorldObject._check_blocked`, natively; the GDScript hands its queries
    over. Check: `tools/world_native_verify`. (The EFC / EFF run maps take
    their AI from the reference bridge in real time: no two runs of them
    meet the same frame, so they are not in that check.)
  - `EgyMobStepper` also steps the Graveyard drones (`EgyDrone.step`: both
    machines, the flight) and the ledge-drop rolls.
  - `FullRunKernel`: the full-run worker (`game/runtime/full_map_worker.py`,
    Python) in C++, run by run (`research/docs/FULL_RUN_NATIVE_PORT.md`);
    `NativeRunBridge` replaces `ReferenceRunBridge` for every run it
    `supports`, so those runs play without Python (the browser above all).
    The Python worker is the reference: `tools/full_run_record.gd` records
    its replies, `tools/full_run_native_verify.gd` holds the kernel to them.
    `-- --no-native` keeps every run on Python. Ported: all six -- `efb_run`,
    `eff_run`, `eub_run`, `est_run`, `etl_run` and `sc_run` (the Star
    Cathedral, from `sc_reference.zip`), each with its encounters;
    `tools/<map>_game_verify.tscn` (`sc_run_native_game_verify.tscn` for the
    Cathedral) plays each in the game.
  - `PyRandomNative` / `fullrun::PyRandom`: CPython's `random.Random` bit for
    bit (MT19937, int and string seeding via SHA-512, `sample`, `choices`,
    `shuffle` ...) and SHA-256/512, for the port. Check:
    `tools/py_random_verify.gd` against `research/tools/py_random_expect.py`.
  - `CaveBossKernel`: the cave boss encounter's insects in flight
    (`CaveBossMission.Controller._fly`).
  - `MissionKernel`, `MissionGrid`: the ETL controllers' hot helpers -- the
    jungle's slab tests, platform pick and actor sync, the city's crate
    settling and its collision grid (`CityMission.Grid` is a shell over
    `MissionGrid`), the forest's platform rise, the lab's bullet sweep.
    Check: `tools/world_native_verify`.
  - `HiveStepper`: the Hive's spirits, slivers and residues (`HiveProjectile`,
    `HiveResidue` `_physics_process`). Check: `tools/hive_native_verify`.
  - `EgyShipStepper`: the Graveyard's Dropship and its ledges, generators,
    panels and turrets (`EgyShip.step`). Check: `tools/egy_native_verify`
    (the ship traced too).
  - `ScMobStepper`: the Cathedral's squids and hoppers (`SCSquid.step`,
    `SCHopper.step`) and the boss's touch gate. Check:
    `tools/sc_native_verify` (squids, hoppers and the player traced too).
  - `JungleKernel`: the jungle rooms' creatures (skitters, pods, hives,
    hoppers, the boss's snakes and hopper paths) and shots. `MissionKernel`
    also has the forest's ground step and sweeps. Check:
    `tools/world_native_verify`.
  - `client_math.h`: the client's integer math (`ClientMath`).
  - `GroupArrival`: the original-client server's arrival with the group
    (USER-REQUESTED 2026-11-10; `retail_game.gd` `_travel` calls
    `GroupArrival.decide`): which room and where a player joining a mission
    arrives, the room limits per run, the ground under a member's feet. It
    reads `retail_game.gd`'s state; no GDScript fallback (the server needs
    the library anyway). Check: `research/tools/wire/group_arrival_wire_check.py`;
    rules in `research/docs/MISSION_INSTANCES.md` "Arriving with the group".
  - `RetailFriends`: `/friend` on the original-client server (USER-REQUESTED
    2026-11-10; `retail_social.gd` creates it with `ClassDB.instantiate`, so a
    library without it still boots, and calls `command` / `online`): the
    lists, `friends.json`, the login line and the client's friend marks
    (`StarBreakServer.send_user_links`, UserLinksMessage 43). Check:
    `research/tools/wire/friends_wire_check.py`; evidence in
    `research/docs/CHAT_AND_FACTIONS.md` "Friends".
- `godot-cpp/` the vendored C++ binding sources and API definitions. This
  extension targets API 4.7.
- `game/bin/barsteak.gdextension` which file each platform loads.
- `game/.godot/extension_list.cfg` is tracked on purpose (see `.gitignore`).

### Build (Windows)

Needs Visual Studio 2022 Build Tools (C++ workload) and `py -m pip install scons`.
SCons generates the bindings locally from the vendored sources.

```
cd native
py -m SCons platform=windows target=template_debug      # editor + debug exports
py -m SCons platform=windows target=template_release    # release exports
```

The first build compiles godot-cpp (a few minutes); later ones only `src/`.
Both DLLs are committed, so playing or exporting on Windows needs no build.
Restart the editor after rebuilding: a loaded DLL cannot be replaced.

Checks (from `game/`):
- `godot --headless --path . res://tools/native_probe.tscn` the library loads.
- `godot --headless --path . res://tools/world_native_verify.tscn` every
  standalone room run natively and with `--no-native`: every object's place,
  pose and art must match every step. Run it after any change to `src/` or to
  `world_object.gd`; the GDScript is the reference the C++ mirrors.

### Build (macOS, and Windows from a Mac)

`brew install scons mingw-w64`, then from `native/`:

```
scons platform=macos arch=universal target=template_debug
scons platform=macos arch=universal target=template_release
scons platform=windows use_mingw=yes arch=x86_64 target=template_debug
scons platform=windows use_mingw=yes arch=x86_64 target=template_release
```

Commit all four with the source change: the players' Windows build loads the
committed DLLs.

### Web

The Web export loads the library too (`variant/extensions_support=true`, no
threads), from `game/bin/libbarsteak.web.<target>.wasm32.nothreads.wasm`. Build
both from `native/` with:

```
./build_web.sh
```

It needs Emscripten 4.0.20 -- the version Godot 4.7's web templates are built
with (godot build-containers, branch 4.7); another version's side module will
not load. Install it once into `~/emsdk` (emsdk needs Python 3.10+; the script
uses Homebrew's):

```
git clone https://github.com/emscripten-core/emsdk ~/emsdk
EMSDK_PYTHON=/opt/homebrew/bin/python3 ~/emsdk/emsdk install 4.0.20
EMSDK_PYTHON=/opt/homebrew/bin/python3 ~/emsdk/emsdk activate 4.0.20
```

The Web export then uses Godot's `dlink` templates (the engine as a side
module, ~10 MB gzipped). Web Delivery (`addons/web_delivery`) keeps
`res://bin/barsteak.gdextension` in the pack and gzips the side module and the
library into `BrowserUpload.zip` beside the rest; the page shell fetches them
compressed. The browser console prints `BarSteak native code: loaded` at
startup (`WebRuntime`). Commit both `.wasm` files with any `src/` change, as
the desktop libraries.
