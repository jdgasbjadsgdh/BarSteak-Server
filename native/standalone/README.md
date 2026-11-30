# Standalone BarSteak server (the live server)

`barsteak_server` and `barsteak_web_bridge` are BarSteak's server and web bridge;
the A1 has run them, and nothing else, since 2026-11-29. Godot was removed from
the source the same day (USER-REQUESTED: "for barsteak source remove all the godot
shit plz"): there is no Godot build left to compare against, and this tree needs
none (godot-cpp's few math files are vendored in `third_party/godot-cpp`).

For a clean-checkout build, start with the
[Ubuntu aarch64 and macOS instructions](../../research/docs/standalone-handoff/standalone-a1-install.md).
The rest of this file records the Phase 2 groundwork. History: its parity results
and the commands that start Godot (`godot_*.gd`, `--godot`, the Godot columns)
are from before the removal and can no longer be rerun.

Built by the Claude helper session on 2026-11-21. Nothing here is deployed,
and nothing in `native/src` was changed for it.

## What it is
- **`compat/`**: a thin layer that lets `native/src` modules compile
  **unchanged** without Godot. `compat/include` comes first on the include
  path and shadows only godot-cpp's engine-bound headers:
  - Variant, String/StringName/NodePath/CharString, Dictionary, Array and
    the packed arrays;
  - Object/RefCounted/Ref, ClassDB/GDCLASS (no-ops), UtilityFunctions;
  - FileAccess, DirAccess, ZIPReader, Time, OS, Engine and JSON.

  godot-cpp's pure math headers and sources (Vector2/3, Rect2i, Basis,
  Quaternion, Color/Rect2 headers) are reused as they are, from the
  unmodified copies in `third_party/godot-cpp` (27 files, MIT; see its
  README). Underneath is plain C++, POSIX and zlib.
- **`server/`**: `barsteak_server`, an event-loop TCP server.
  - kqueue on macOS, epoll on Linux, single-threaded, fixed-tick loop
    (60 Hz by default).
  - It speaks the original client's transport through the handshake by
    reusing `native/src/starbreak_protocol.cpp`, `fullrun_pb.cpp`,
    `fullrun_py.cpp` and `fullrun_py_random.cpp` (framing, RC4, the
    reference protobuf codec). Those files are compiled, not copied.
  - It mirrors `StarBreakServer::accept_clients` and the CONNECT phase of
    `StarBreakServer::message`: Hello (fixed32 hid), Connect, cipher, then
    Joined and the bundled character/item catalogue. The session then waits
    in LOADING_ART, because gameplay isn't ported yet.
- **`data/`**:
  - `WorldData` is `game/scripts/world/world_data.gd` in C++: gzipped JSON
    map packs, cached.
  - `native/src/world_json.cpp` (`WorldJson`, shared with the Godot build
    since module 21) parses UTF-8 bytes straight into Variant with Godot's
    semantics.
  - `load_room` is the timing and parity tool; `compat_selftest` is the
    semantics probe.
- **`tools/`**:
  - `linux_check.sh` checks Linux portability without a Linux machine.
  - the wire and room checks (`handshake_check.py`, `admin_commands_wire_check.py`,
    `eschaton_wire_check.py`, `ub_wire_check.py`, `run_kill_check.py`,
    `run_trip_check.py`, `web_bridge_check.py`, ...) drive these binaries over the
    original protocol.
  - History: `godot_world_corpus.gd` and `godot_semantics_probe.gd` were the Godot
    sides of the parity checks below (removed 2026-11-29).

## Build and run
```
cd native/standalone && scons -j8            # -> build/macos-release/ (or linux-release)
scons debug=1                                 # -O0 -g
build/macos-release/barsteak_server --path=../../game --port=0 --map=sc_boss --duration=10
```
- The options are spelled like `server/starbreak_host.gd`'s. The server
  prints `STARBREAK_SERVER_READY <stats JSON>` (same keys as `get_stats`),
  then `STANDALONE_STARTUP {...}`, and `STANDALONE_EXIT ...` on exit.
- The build is **C++17**, like the Godot build. Module sources must compile
  under the same language rules: `fullrun_egy.cpp` has a variable named
  `requires`, which is a keyword in C++20. It also uses `-ffp-contract=off`,
  like `native/SConstruct`.
- Objects go to `build/` and are git-ignored, never into `native/src`.
- `cache_dir=<dir>` shares compiled objects between checkouts (SCons CacheDir);
  `build_dir=<dir>` builds elsewhere.
- Linux: the same SConstruct uses GCC (`scons CXX=g++`), epoll and
  `/proc/self/statm`. It has only been syntax-checked with the LP64 proxy;
  see below.

## Parity checks (history: all passed 2026-11-21, against Godot)
| Check | Command | Result |
|---|---|---|
| Compat semantics vs Godot 4.7.1 | `compat_selftest` vs `tools/godot_semantics_probe.gd` | 61/61 lines identical: float printing (`str`, `String.num`, JSON), container printing, `to_int`/`to_float` quirks, `split`/`get_slice`/`find`, Variant equality, String-vs-StringName dictionary keys |
| Room data vs Godot | `load_room --all --hash` vs `tools/godot_world_corpus.gd` | 266/266 `data/world/*/*.json.gz` identical (sha256 of `JSON.stringify`, default and full precision) |
| Handshake vs Godot server | `python3 tools/handshake_check.py --standalone --godot --clients 3` | Hello fields, Joined and the 4 bundled character descriptions are byte-identical. All 232 bundled item slots match by type; 176 are byte-identical and 56 are replaced in place by Godot-side GDScript at boot. Godot also appends 2 characters and 60 items from GDScript (`retail_catalogue.gd`, `retail_shop.gd`, ExtraShells), which isn't ported yet. |
| Linux portability | `tools/linux_check.sh --standalone` | 16 files, 0 errors (LP64 and GCC passes) |

## Measured Godot semantics the compat layer reproduces
All of these were MEASURED with headless Godot 4.7.1 on 2026-11-21.

**Float printing**
- `str(float)` prints integral values as `N.0`, and `-0.0` as `0.0`.
- Other values use `String.num`'s adaptive precision: 14 decimals, minus
  `floor(log10|x|)` when |x| > 10, at least 1 decimal, trailing zeros
  stripped but one kept. `String.num(x, 0)` prints no point.
- Godot's `num_real` cast `(double)(int64_t)x` is hardware-dependent out of
  range: arm64 saturates, x86-64 wraps. So `str(2^63)` differs between Mac
  and Linux Godot. The compat layer mirrors whatever host it runs on.

**JSON** (`JSON.stringify` / `JSON.parse_string`)
- Keys are sorted by default.
- Floats get 15 significant digits in plain form; NaN prints `null` and
  ±inf prints `±1e99999`.
- Full precision is **Grisu2** output in Python-`repr` layout. It is
  occasionally one digit longer than the shortest form (Godot prints
  `4.3980000000000246`). The compat layer implements Milo Yip's Grisu2, and
  its cached-power table was generated exactly (`compat/src/grisu_powers.inc`).
- Parsing makes every number a float, using **Godot's own strtod** (Tcl's,
  not correctly rounded). It is reproduced in `bs_compat/godot_strtod.hpp`
  and also backs `String::to_float`.

**Strings and dictionaries**
- Inside containers, strings print `"quoted"` and StringNames `&"quoted"`.
  An empty dictionary prints `{  }`.
- Dictionary keys: `1` and `1.0` are distinct; `"k"` and `&"k"` are the same
  key. Dictionary `==` ignores key order.
- `String(const char*)` is Latin-1, as in godot-cpp; use `String::utf8`.

## Measurements (macOS arm64, release build, 2026-11-21)
**One room's map pack** (`res://data/world/<room>/*.json.gz` read, gunzipped,
parsed and kept). Process max RSS, median of 2 runs:

| Room | Godot 4.7.1 | Standalone |
|---|---|---|
| `sc_boss`, 11 files, 14.7 MB JSON | 278 ms, 514 MB | 148 ms, 225 MB |
| `etl_run`, 10 files, 5.5 MB JSON | 109 ms, 216 MB | 54 ms, 78 MB |
| `efb_run`, 9 files | 53 ms, 152 MB | 24 ms, 32 MB |

- **All 266 files**, summing per-file read + gunzip + parse: Godot 2.34 s,
  standalone 0.57 s.
- **Boot to READY**: standalone 0.01–0.02 s at 37 MB RSS with no room
  data, or 153 ms at 259 MB with `sc_boss`. Godot's hub, run with the boot
  check's command, takes 2.83–2.95 s at 414–421 MB. These are **not
  like-for-like**: the Godot hub also builds Eschaton and runs the full
  GDScript game, while the skeleton does only the transport, codec,
  catalogue and room data.
- **Memory**: a parsed map pack expands about 15× (14.7 MB of JSON becomes
  ~225 MB of Variant tree; Godot's tree is 272 MB). Flat structs for room
  data are the largest memory win available in Phase 2.

## Modules linked standalone
`PORTED_MODULES` lists the `native/src` files built into the no-Godot core:
the transport and codec (`starbreak_protocol`, `fullrun_pb`, `fullrun_py`,
`fullrun_py_random`), the map pack JSON (`world_json`, shared with the
Godot build since module 21), and the helper-ported modules 15–26 (loot
press, publication fixups, room-host split, mission rewards, shield sweep,
faction book, social chat, run rules, hat/skin shop, shell station).
`build/<platform>/modules_smoke` calls each one with an input whose answer
the Godot build gives, so a missing compat API or symbol fails there
(13/13 pass, 2026-11-21).

## Coverage: which `native/src` files compile unchanged
History (2026-11-21). Since 2026-11-29 `native/src` holds only the files the
standalone compiles (`PORTED_MODULES`) and the headers they include; the
engine-bound ones listed here were removed with the GDExtension.
84 of 119 `.cpp` files pass syntax-only against `compat/include` (C++17).
Only 4 are linked and parity-checked so far (`PORTED_MODULES`). The other 35:
- **Engine-bound** (Node, physics, CanvasItem, TCPServer); these need real
  porting:
  - `world_object_core`, `world_stepper`, `hive_stepper`
  - the `egy_*`/`sc_*` steppers
  - `publish_rows`, `retail_geometry`, `retail_scene`
  - `bpb_draw`, `bpb_sprite_clock`
  - all `server_glue*` files, `server_perf`
  - `starbreak_server*`, `retail_bot`, `retail_friends`, `register_types`
- **Small compat gaps**, the next compat work:
  - `RandomNumberGenerator` with Godot's exact PCG32 (`kill_drops`,
    `jungle_kernel`); verify it against Godot with a seeded probe.
  - `Marshalls` (`compact_save`).
  - `Object::call` (`extra_shells`, `group_arrival`, `name_hues`).
  - `UtilityFunctions::is_same`/`roundi` (`fullrun_sc`, `retail_shell_stats`).
  - `fullrun_snapshot` uses godot-cpp's `memdelete`/allocator (memory.hpp).
  - `retail_item_codec` and `retail_catalogue_native` only include engine
    headers through `starbreak_server.h`.

## Moving a module
1. Make it compile against compat (`scons`). Add compat APIs where needed,
   copying the signature from godot-cpp's header so overload resolution
   stays the same.
2. Add it to `PORTED_MODULES`.
3. Run one representative check against the previous standalone binary
   (`build_dir=build/<name>` for a baseline): same seeds, same inputs, compare
   the bytes. (Until 2026-11-29 this compared against Godot.)
4. Run `tools/linux_check.sh --standalone`.

History: a module whose file also held a few server-bound functions (a
`StarBreakServer *` parameter, say) kept just those behind
`#ifndef BARSTEAK_STANDALONE` (`retail_item_codec.cpp`); those Godot-only
branches were removed on 2026-11-29 (preprocessed output unchanged). Script calls
(`Object::call`) compile and log an error at run time: there are no script
objects standalone. Random numbers are Godot's own, bit for bit
(`bs_compat/random.hpp`; `rng_selftest` against `tools/godot_rng_probe.gd`).

## Kernel parity (history: the Godot recorders were removed 2026-11-29)
`FullRunKernel` (every ported run's room generation) runs standalone:
```
Godot --headless --path game -s ../native/standalone/tools/godot_kernel_record.gd -- <requests.jsonl>
build/<platform>/kernel_replay --path=<game> <requests.jsonl>      # 406/406 identical
build/<platform>/archive_mutation_probe --path=<game> <map> <seed> # archive documents a kernel changes in place
Godot --headless --path game -s ../native/standalone/tools/godot_kernel_play_record.gd -- <play.jsonl> efb_run eff_run_combat ...
build/<platform>/kernel_replay --path=<game> --play <play.jsonl>  # 366,319/366,328 identical (9: OS-seeded SC boss drops)
```
The runs register through static objects, so these tools link the core
library whole (`-force_load` / `--whole-archive`). Call `Names::create()`
first, as the GDExtension's module init did.

## A playable room
`barsteak_server --path=<game> --map=eff_run --seed=12345` serves the Elite
Fire Forest's entry room from the kernel, exactly as Godot's native EFF
endpoint does (`tools/world_check.py`: the first 422 frames byte-identical;
with `--report-state`, the client's state reports reach the kernel and all
482 frames still match). `--profile=<file>` saves the one local player as
Godot does (byte-identical save files, character and account reports
and inventory changes included). Several clients see each other (each
other player a sub-world, `world_check.py --peers`: identical relays). Not
yet: input; `--profiles` without /link and room hosts (`world_check.py --profiles`:
identical to Godot). `server/starbreak_wire_props.inc` is generated
(`tools/sync_wire_props.py`; `--check` after `starbreak_server.cpp` changes).

## Saves
`build/<platform>/save_check --path=<game> <dir> <save>...` against
`tools/godot_save_probe.gd`: compact profiles read identically and are
written back byte for byte the same (133/133 test saves).

## Not done / next
- Gameplay after the handshake: the world loop has the tick, but no world.
- Command-line parity with `starbreak_host.gd`'s full option set.
- Room-host processes or threads.
- Callable dispatch, Transform2D/Rect2
  sources (they need godot-cpp's allocator: either provide
  `gdextension_interface::mem_*` in compat, or port the few members).
- A real Linux build (only the LP64 proxy has run).
- Per-thread room isolation, and flat room data.
