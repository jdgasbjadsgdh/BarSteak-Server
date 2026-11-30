# Brief: port BarSteak's server to C++, then off Godot

> History (2026-11-21 brief): both phases are done; the A1 runs the C++ server and
> Godot was removed from the source on 2026-11-29.

The user wants all of BarSteak's game logic in C++, checked along the way,
and finally running as a standalone C++ server without the Godot engine.

## Phase 0: learn the project (first)
Read `AGENTS.md`, `research/docs/RESUME_HERE.md`, `research/docs/FULL_MAP_PORT.md`,
`FULL_RUN_NATIVE_PORT.md`, the `*_RUN_2026-11-21.md` docs, `native/src/register_types.cpp`,
`game/server/retail_game.gd`, `game/server/starbreak_server.tscn` and its
scripts, and `game/scripts/room.gd`. Map how a session flows: connect, login,
Eschaton, portal, room host, full run, boss, rewards. Find where GDScript
calls into C++ and back.

Write `PORT_PLAN.md` with:
- an inventory of every GDScript file the server runs, with line count and role;
- which parts are already native;
- the dependency order for porting;
- the checks that cover each part;
- risks.

Commit it.

## Phase 1: GDScript to C++, inside the current Godot setup
Port module by module in dependency order, leaves first. Hot per-tick paths
come early.

For each module:
1. Port it to native C++ classes. Leave GDScript as thin glue.
2. Build for macOS.
3. Run the server boot check plus the checks that cover that module.
4. Fix any differences.
5. Commit and update `PORT_PROGRESS.md`.

Never leave the tree unbuildable between commits. The server must stay
runnable after every commit.

## Phase 2: a standalone C++ server (no Godot)
Once the server logic is native, build a standalone executable,
`native/standalone/`. It should:
- run the same native code without Godot: its own main loop, sockets, data
  loading, and room-host processes;
- accept the same command-line options as the current server;
- produce the same wire output, so the existing Python wire checks pass
  against it unchanged.

Replace Godot types such as Dictionary, Array, String and Variant with plain
C++ behind a thin compatibility layer, so the same sources can build both
ways during the transition. Measure memory and CPU per room host before and
after, and record them in `PORT_PROGRESS.md`.

## How to work
- This is a long job. Work in small verified steps and commit often.
- If you run low on context, update `PORT_PROGRESS.md` with exactly where you
  are and what's next, then stop. The coordinator will resume you.
- Don't stop to ask questions. Make the most faithful choice, note it in
  `PORT_PROGRESS.md` under "Decisions", and continue.

## Phase 2 target stack

Build and measure a standalone C++ server for BarSteak:
- use C++17 for the current module sources;
- use an event-driven socket layer suited to the supported host platforms;
- reuse the current codec and encoders, including `native/src/fullrun_pb.*`;
- keep a fixed-tick world loop and useful runtime diagnostics;
- preserve the supported-client protocol and verified gameplay behavior.

The server must run without a game engine or SDL. The current standalone build
targets macOS and Linux; native Windows support must be implemented and tested
before it is claimed. A missing compiler or SCons is a local prerequisite issue.

Choose changes by measured reliability, CPU and memory costs. Alternatives
include kqueue/epoll or asio, room worker threads with suitable isolation, flat
state structures, and fewer encoding copies. Moving to C++20 requires addressing
the current modules' C++17 assumptions and validating the build first.

Record each choice with before/after measurements under "Decisions" in
`PORT_PROGRESS.md`. The historical stack rationale and compatibility/source
background are retained in [project context](PROJECT_CONTEXT.md).
