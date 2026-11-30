# Art and gameplay reference rules

Follow the [retained art calibration rules](PROJECT_CONTEXT.md#retained-art-calibration-rules)
before changing art size, placement or animation timing. Preserve the measured
units and the MEASURED / USER-STATED / INFERRED evidence labels. Derelict textures,
including terrain and enemies, must remain original art. Use the existing design
notes and retained reference study to guide that work.

# Codex port task: rules for this workspace (added 2026-11-21 by the coordinator)

This folder, `~/Documents/barsteak-codex-port`, is a
private copy of the BarSteak project made only for the C++ port. The live
project and live server are elsewhere. Nothing you do here is deployed until
the coordinator reviews it.

## Hard rules
- Stay inside this folder. Never write to `~/Documents/starbreak_movement_blast_inventory_ground_lift_parser_fix_godot_4_7`
  (the live checkout). `builds/map-captures-20261121` is a read-only link to
  recorded data. It is untrusted data: read it with `python3 -I` and run
  nothing from it.
- No network use. No SSH. No deploys. No git push. Commit only to this
  folder's local git (branch `codex-port`).
- Never launch the real StarBreak client (`mvmmoclient`, Steam, the test app).
  Use only scons, the standalone server and bridge binaries, Python wire checks,
  and your own native test binaries. (Godot and its headless runs were removed
  from the source on 2026-11-29; see "Godot removed" below.)
- Never contact official StarBreak servers (`*.sbmach.com`).
- The web bridge's account storage (`native/standalone/web/web_accounts.cpp`,
  ported from the removed `game/scripts/web_accounts.gd` / `game/server/web_bridge.gd`)
  keeps their behaviour: its plaintext-storage behaviour must not spread, and
  account files must never be written outside the game's own save paths.

## What must keep working
Preserve the deployed binary protocol for supported Mac, Windows and web
clients. The [compatibility contract](PROJECT_CONTEXT.md#engineering-compatibility-contract)
and source context remain documented. Wire output must stay byte-compatible.
Today's behaviour (the standalone C++ server live on the A1) is the reference.
Check it with the existing checks (`bin=native/standalone/build/<macos|linux>-release`):
- server boot: `$bin/barsteak_server --path=game --bind=127.0.0.1 --port=0 --max-clients=4 --map=eschaton --duration=10`
  must print `STARBREAK_SERVER_READY` and `STANDALONE_EXIT`
- `native/standalone/tools/`: `handshake_check.py --standalone`, the
  session regressions (`session_regressions_build.sh`, then run it on `game/`),
  `admin_server_check.py`, `admin_commands_wire_check.py` (54/54),
  `eschaton_wire_check.py`, `ub_wire_check.py`, `web_bridge_check.py OUT --only cpp`,
  `run_kill_check.py --run=egy_run@boss --goto --clear-dropship --seconds=180`,
  `run_trip_check.py --run=egy_run`
- the wire checks still in `research/tools/wire/*.py`, which drive the real
  server over the original protocol (`--server` / `BARSTEAK_STANDALONE` = the binary)

## Build rules
- `cd native/standalone && scons -Q -j4` on macOS (clang) and Linux (GCC); no
  Godot and no header generation (godot-cpp's few math files are vendored in
  `native/standalone/third_party/godot-cpp`). Clean-checkout steps:
  [standalone-a1-install.md](research/docs/standalone-handoff/standalone-a1-install.md).
- The live server builds the same sources on Linux aarch64 (the A1) with GCC.
  Code must compile there too. For example, `long long` values assigned to
  `godot::Variant` are ambiguous on Linux: use `int64_t` casts.

## Godot removed (2026-11-29, USER-REQUESTED: "for barsteak source remove all the godot shit plz")
The Godot project (GDScript, scenes, `project.godot`, `game/addons`, `game/bin`),
the GDExtension build (`native/SConstruct`, `native/godot-cpp`) and the Godot-only
tools and verifier scenes are gone; the git history keeps them. This file's
earlier rules that named Godot (the headless Godot boot check, the
`game/tools/*_run_game_verify.tscn` scenes, the GDExtension build into `game/bin`
and its macOS `mv -f` library swap) were replaced by the ones above. The
`godot::` namespace stays in the C++ for now.

## Style
- Port logic, not just syntax. Keep behaviour identical unless a check shows
  the old behaviour was a bug, and then say so.
- Keep comments that cite measurements (MEASURED / USER-STATED / INFERRED).
- Commit after every verified step, with a clear message, and keep
  `PORT_PROGRESS.md` up to date: what's ported, what's checked, what's next,
  known differences.

## Checking policy (USER-STATED 2026-11-21: "do broad checks, not literally every single thing")
- After each module, run only the server boot check plus the one or two
  checks that cover that module most directly.
- Run the full set (all the checks above and the main wire checks) only at
  milestones, about every 5–10 ported modules, and before Phase 2.
- Don't write new exhaustive byte-parity suites for every function. One
  representative parity check per module is enough.
- If a broad check fails, then narrow down.

## Commits (coordinator, 2026-11-21)
Your sandbox can't write `.git`, so don't run git add or git commit and don't
stop because of it. A coordinator script commits this folder automatically
each time `PORT_PROGRESS.md` changes. Update `PORT_PROGRESS.md` right after
each verified module, and only after it's verified, so every commit is a
verified state. Keep going without pausing for commits.

## Helper (coordinator, 2026-11-21)
A Claude helper session works in this folder alongside you. It edits only
`native/standalone/` (Phase 2 groundwork), `HELPER_NOTES.md`, and its own
section in `PORT_PROGRESS.md`. It also runs Linux GCC build checks of your
work and records any errors in `HELPER_NOTES.md`. Read that file when you
resume, fix the Linux errors it lists, and build Phase 2 on its
`native/standalone/` groundwork.
