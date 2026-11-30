# Server frame cost: room builds, a frame log, publication loops (2026-11-14)

USER-REPORTED 2026-11-14: the live multiplayer server "appears to be
lagging" (approved: "Yes, start it"). Nothing here is deployed or committed.

## What the live server did (MEASURED, Oracle, deploy-snap18, read-only)

18:58-19:40 UTC, 6-9 players (the main session's measurement):

- **Room builds** stop every room: each new room is built on the one main
  thread (`retail_game.gd` `ensure_room`, `RETAIL_ROOM_BUILT`). 79 builds in
  40 min. 24 h of journal (to 19:43 UTC): 1,279 builds, **297 s** stopped.
  Largest totals: `egy_run@boss` 314 builds x ~132 ms (82 s; `scene=127`,
  the scene capture), `sc_run@boss` 66 x 1.2 s (77 s), `hulk_normal` 182 x
  128 ms (29 s; scene 124), `esc_run@boss` 18 x 1.45 s, `etl_run@boss` 32 x
  365 ms, `efb_run@boss` 12 x 843 ms, `est_run@boss` 31 x 160 ms, `home`
  247 x 18 ms.
- **Steady load**: the main thread 37.5 CPU-min in 40 min (~93 %) at
  `Engine.max_fps` 60; `perf` 77 % in the stripped engine (GDScript VM,
  scene, physics), 15 % malloc/free, 5.5 % libbarsteak. Seven cores idle.

## A. A frame log on the server (ServerPerf)

`native/src/server_perf.{h,cpp}` (`ServerPerf`, `ServerPerfMark`), started by
`retail_game.gd` `_start_perf` on a multiplayer server (`BARSTEAK_SERVER_PERF=0`
off, `=1` on any server, `BARSTEAK_SERVER_PERF_S` the period, default 60 s).
Two lines a period:

```
SERVER_PERF 60.0s fps=59.9 frames=3594 busy_ms avg=9.12 p95=14.30 max=133.0 over16=12 over50=1 gap_max=133.4 | per_frame_ms rooms=4.10 publish=2.20 engine=0.12 other=2.70 physics_cb=3.1 idle=5.9 steps=1.0 | builds=2 build_ms=268.0 build_max=134.0 egy_run@boss#37 | rooms_open=12 occupied=5 players=8
SERVER_PERF_ROOMS egy_run@boss#37 p=3 o=1520 2.41 (cb 0.90 pub 1.51) | eschaton p=4 o=361 2.30 (cb 0.30 pub 2.00) | ...
```

- `fps`: frames in the period / its wall time. `busy_ms`: a frame's work,
  from its first physics callback (or idle pass) to the end of its idle
  callbacks: the physics engine's step inside, the frame-rate sleep outside.
  `over16` / `over50`: frames over the 16.7 ms budget / over 50 ms.
  `gap_max`: the longest frame-to-frame interval.
- Where a frame's time went, ms a frame: `rooms` (every room's node
  callbacks at the default priority 0, both passes), `publish` (each room's
  publication in `_process`: `_objects`, the HP cap, `publish_world`, ...),
  `engine` (the physics server's step), `other` (the rest: the network,
  `_state`, players' nodes, nodes of another priority, `RetailGame` itself).
- `builds`: room builds in the period, their total and the longest.
- The second line: the costliest rooms, ms a frame (callbacks + publication),
  with players and published objects. A room closed during the period says
  `closed`.

How: two marks with process priorities ±1e9 bracket each frame; each
watched room gets a mark as its viewport's internal first child and one as
its internal last child (`INTERNAL_MODE_FRONT/BACK`, so they stay first and
last whatever the room adds), process mode ALWAYS (a frozen room's share is
its skip cost). Cost: 4 + 4 x rooms native callbacks a frame.
`STARBREAK_SERVER_STATUS ticks` counts entry-world deltas, not frames.

## B. Room builds

Local measurement: a scratch bench that builds rooms through
`RetailGame.ensure_room` on the real server scene (multiplayer options),
closes each, builds again (M-series Mac, `BARSTEAK_BUILD_TRACE=1`).
Every repeated build of the same map spent its time in work whose result
never changes on one server:

1. **The run's generation.** `GeneratedRun.for_run` keeps a run's generator
   (descriptor, recipes, prefetch worker) only while an instance uses it
   (weakref). Every new portal after the last instance closed ran
   `init_generation` (15-320 ms) and the entered room's recipe (14-390 ms;
   SC boss 370) again, with the same seed, so the same result. Now kept for
   the server's life (`generated_run.gd` `keep_runs`, set by `retail_game.gd`
   `start`, multiplayer servers only; `BARSTEAK_KEEP_RUNS=0` as before).
   Every instance already deep-copies its recipe (`WorldRunState.room`), and
   concurrent instances already shared one generator. A failed run is not
   kept. Memory (MEASURED, static memory with every boss room built once):
   +0.8 GB with all ten runs kept (sc_run ~0.31 GB, esc_run ~0.35, the others
   0-80 MB); Oracle has 16 GB and used 2.2.
2. **The scene capture** (`retail_scene.gd` `capture`): gathering a room's
   draw commands took 1.5 ms of the EGY boss's 88 ms; turning 1,248
   commands into rows the rest. The rows are a pure function of the
   commands: now made once per distinct command list (`_made`, hash +
   equality of the commands, 32 kept) and shared; nobody writes them
   (`retail_game.gd` publishes them as they are, and the hub loop only
   rewrites the same values). MEASURED: the command lists of the EGY boss,
   the normal Graveyard and Home hash the same on every build.

Main-thread stall per build, ms (local Mac; the first build of a process,
then repeats; "before" = the tree without these changes):

| room | before (repeat) | after (repeat) | what is left |
|---|---|---|---|
| egy_run@boss | 264-267 | 4.0-4.5 | Graveyard decor restore |
| hulk_normal | 88-90 | 3.7-3.9 | |
| home | 11.8 | 2.4 | |
| est_run@boss | 55-57 | 24-25 | AI kernel `init boss` 23 ms |
| evq_run@boss | 32-33 | 6-10 | |
| sc_run@boss | 674-678 | 144 | AI kernel `init boss` ~150 |
| esc_run@boss | 855-862 | 149-150 | AI kernel `init boss` ~150 |
| esc_run@entry | 491-496 | 146-147 | AI kernel `init entry` ~168 |
| sc_run@entry | 333-338 | 148-152 | AI kernel `init entry` ~170 |
| etl_run@boss | 182-183 | 83 | AI kernel `init boss` ~70 |
| efb_run@boss | 337-341 | 161 | AI kernel `init boss` ~151 |
| eub_run@boss | 157-162 | 64 | AI kernel `init boss` ~65 |
| eff_run@boss | 198-202 | 90 | AI kernel `init boss` ~82 |
| efc_run@boss | 20 | 21-22 | |

(After = `BARSTEAK_RUN_PREFETCH=0` to keep the prefetch workers' CPU out of
the timing; with them on, the repeats are the same once the workers finish.)
The live server is ~1.4x this Mac per build (EGY scene 124-128 ms there vs
86-88 here). First builds of a process are unchanged (script and data
warm-up, 0.2-1 s).

What still stops the server: the full-run AI kernel's `init` (factory +
`activate`), once per instance (65-170 ms here). It cannot go to a worker
thread as it is: the kernels share mutable process state
(`fullrun::motion_revision` / `retail_floors` set per request, the archive
registry, lazily built statics in `fullrun_efb.cpp`, `fullrun_efb_gen.cpp`,
`fullrun_sc_gen.cpp`, `fullrun_snapshot.cpp`; NET_SMOOTHNESS.md section 7
MEASURED different recipes from threaded kernels). Making those per thread
(thread_local / locked) and then running `init` of a fresh kernel on a
worker is the next step for SC, ESC and EFB builds.

## C. Steady cost

Load (scratch `load.py`, adapted from `research/tools/perf/sc_lag/sc_load.py`:
the real server scene, 9 synthetic clients with combat replies): 3 in
Eschaton, 2 in the EGY boss (default turrets), 2 in the EST boss, 1 in the
SC boss, 1 in the ETL boss. Where the main thread went (instrumented copy,
scratch only, ms of main thread a second): `RetailGame._process` 340-430
(publication `_objects` ~280, `publish_world` ~85), `_state` 90-105 (0.4
ms a reply), rooms' callbacks 190-410 (the ETL boss most). Per publication
(20-25 a second per room): ETL boss 3.5 ms (its 360 live objects' rows),
Eschaton 2.8-3.4 (+1.2-1.5 `publish_world`), EGY boss 1.8-3.5.

Eschaton (always occupied) alone, 4 idle players: busy 4.9 ms a frame,
publication 2.84 of it. Its `_objects`, no players: 2.1 ms (node walk 0.52,
of which most is 175 script-less colliders; decor animations 0.46;
`_publish_gates` 0.31; hub fields 0.27; static rows 0.19; hit sounds 0.08).

Done (behaviour identical): the publication's loops over every row or node
in C++, `native/src/publish_rows.{h,cpp}` (`PublishRows`), called from
`retail_game.gd` with the GDScript beside each call as the reference and
fallback (`_publish_native`; `BARSTEAK_PUBLISH_NATIVE=0`):
`static_rows` (the `_static_row` loop), `hub_rows` (Eschaton/Home fields),
`hp_sequences` (first/value publication of each HP row), `hit_sounds`, and
`scriptless_reach` (the node walk past script-less nodes).
`game/tools/publish_rows_native_verify.tscn`: every room above, both orders,
byte-identical rows (`var_to_bytes`: keys, order, types) and side state, plus
made-up rows for every branch: PASS 125/125.

`_objects` per call, ms (no players, two runs each):

| room | GDScript | native |
|---|---|---|
| Eschaton | 2.17-2.30 | 1.78-1.86 |
| EGY boss | 1.31-1.32 | 0.94-1.01 |
| ETL boss | 2.75-2.79 | 2.39-2.49 |
| EST boss | 0.85 | 0.79 |

### Load A/B (`BARSTEAK_PUBLISH_NATIVE=0` vs on, the server's own SERVER_PERF, 10 s windows after settling)

The Mac was shared with the user's running StarBreak client and other work,
so windows vary a lot; runs alternate.

| load | GDScript: busy ms/frame (publish) | native: busy ms/frame (publish) |
|---|---|---|
| 9 players, 5 rooms, combat (run 1, machine busy, spiralling) | 26.5 (11.5) | 23.1 (8.9) |
| same (run 2) | 16.5 (7.4) | 16.0 (7.1) |
| 4 in Eschaton + 2 in the EGY boss, no combat (run 1) | 5.1 (3.0) | 4.2 (2.3) |
| same (run 2) | 4.3 (2.4) | 4.9 (2.3) |

Per room, ms of publication a frame (same runs): Eschaton 1.5-1.9 -> 1.3-1.4,
EGY boss 0.9-1.9 -> 0.8-1.0. The publication saving is real (5-30 %); the
frame total is within this machine's noise. The perf log's own cost is a few
native callbacks a frame (not separately measurable here).

## Checks (2026-11-14, this Mac, the checkout with the new macOS debug library)

- boot (`--port=0 --max-clients=4 --map=eschaton --duration=8`): 0 script errors, READY / STOP; also with the
  previous library (the GDScript fallbacks).
- `publish_rows_native_verify`: PASS 125/125.
- wire: `extra_shells_wire_check` PASS (a first run in parallel with the other
  checks failed its two Toaster chest-kit checks; rerun alone it passes both with
  these changes on and with all of them off: `BARSTEAK_PUBLISH_NATIVE=0
  BARSTEAK_KEEP_RUNS=0 BARSTEAK_SERVER_PERF=0`), `evq_run_wire_check` PASS,
  `roomlock_wire_check` PASS.
- `full_run_playable_verify`: efb_run 438/438, eub_run 386/386, etl_run 771/771, efc_run 662/662.
- EGY: `egy_rapid_verify` 58/58, `egy_turret_lock_verify` 26/26, `egy_native_verify` 2/2,
  `egy_run_game_verify` 47/47; `egy_verify` 76/77: "the EGY MissionPortal exists" fails the
  same with the previous library (the Godot game's standalone EGY portal is no longer spawned:
  `room.gd` `_spawn_egy_portal` returns unless `entrance_map("egy") == "egy"`), not this work.

## Not done (largest remaining, by measured cost)

- The full-run AI kernel `init` on every new instance (above).
- `_state` (0.4-0.7 ms per client reply, 20 a second per player): its head
  `_remember_kit` takes `server.get_character(id)` (the whole character as
  a Dictionary) on every reply while a player stands near loot (~0.25 ms).
- The rest of `_objects`: dynamic objects' rows (`props.duplicate(true)` and
  the hit-point gates, ETL ~2.4 ms a publication), sprite rows in the node
  walk (EGY 57 sprites ~0.45 ms), Eschaton's decor animations and gates.
- `publish_world` (native): Eschaton 1.2-2 ms a publication.
- Full-run rooms' per-frame kernel stepping (ETL boss 1-3 ms a frame).

Tools (scratch, this session): build bench, parts bench, load driver,
instrumentation; see the session's notes folder.

## The hub's own cost, second pass (2026-11-14 evening)

Live (deploy-snap20, SC on hosts): the hub mostly 60 fps, busy 5-10 ms a
frame, publish and other the largest. Here, 6 idle players in Eschaton
(instrumented copy, ms of main thread a second): Eschaton `_objects` 67
(node walk 24, decor 19, gates/dispensers 12, tail 7, static 6),
`publish_world` 48, `_state` 62 for 120 replies a second, of which
`_remember_kit` 30 (`server.get_character` copies the whole character,
stash and all, on every reply while a player stands near loot) and the reply
loop over all 360 published rows ~25.

Done (behaviour identical):
- `StarBreakServer.get_kit_types` (native, starbreak_server_rooms.cpp):
  `_kit_of(get_character(id))` without the copy; `_kit_types` uses it
  (`BARSTEAK_KIT_CHECK=1` computes both and logs any difference: none in
  relog_persist_wire_check with hosts on, extra_shells_wire_check).
- `PublishRows.credit_candidates` (native): the rows `_state`'s credit loop
  would not skip at its first test (hit points above 0 or a hidden boss's,
  not a player's own, not invulnerable), in order; the loop runs on those.
  publish_rows_native_verify: synthetic rows of every kind, identical.

`_state` 62 -> 35 (kit types) -> 21 ms a second for 6 players; the hub's
frame with 6 idle players 3.85 -> 3.55 ms (other 1.75 -> 1.17).

Left: `publish_world` (native diff of Eschaton's ~130 rows rebuilt each
publication: decor animations, interactables, sprites), the node walk and
the decor loop (GDScript).

## The hub's own cost, third pass (2026-11-14 night, boss rooms on hosts)

Live after the 02:37 UTC restart (boss maps on 7 room hosts, the hub playing
only Eschaton and Home): hub publish 2.9-4.6 ms a frame and other 3.8 with
5-7 players (Oracle). Here, 7 idle players in Eschaton (instrumented copy and
macOS `sample` of an unstripped relink of the same objects, ms of main thread
a second): `_objects` 79 (node walk 28, decoration 20, tail 11, gates /
dispensers 11, static 9), `publish_world` 44, nearly all the shared diff
(`encode_world_delta` -> `property_changes`: Dictionary lookups per field),
`_state` 23, `poll_once` 56 (state replies 26, peer relay ~13, socket polls
10).

Rows per Eschaton publication (MEASURED, both ways compared): 172 the same
Dictionary as the last publication's, 98 rebuilt equal (gates, interactables,
still decoration), 87 changed only in a looping clip's position, which
`client_clock_advance` never sends.

Done (the stream identical):
- `property_changes` (native): a row rebuilt equal to the last one is
  skipped after one engine deep compare (`rows_equal`; a null field still goes
  the field walk, which re-sends it); in the walk a field's info is looked up
  only once it has changed; the clears loop is skipped when every old field
  is still there. Room publications only. `BARSTEAK_FAST_DIFF=0` off;
  `BARSTEAK_DIFF_CHECK=1` diffs every publication both ways and logs any
  difference (`STARBREAK_DIFF_MISMATCH`): 0 in 12,000+ publications of
  Eschaton, Home, EGY, EST, ETL and SC boss rooms with combat.
- `GateRotation.objects` (native): a gate's row is the same Dictionary while
  what `props_of` reads is unchanged (`gate_rotation_verify`: the same row a
  second later, a new one when it shuts).
- `PublishRows.hub_rows_since` (native): `hub_rows` past every row the last
  publication had and did as a fixture (the dummy's rows always done).
- Eschaton's decoration (GDScript): a piece's row is the last publication's
  while it is made of the same static row, vid and state and the clip loops
  (or there is none); a CreateWorld's rows are made afresh (`_fresh_rows`, set
  around `_travel`'s `_objects`), so a newcomer's clips start where Godot's
  are. Under `_publish_native` (`BARSTEAK_PUBLISH_NATIVE=0` off).
- `PublishRows.credit_candidates`: no lookups in an empty `hidden` (every
  hub reply, 360 rows each).
- `replicate_peers` (native): `peer_has_avatar` instead of copying every
  peer's world for every viewer at each publication.

`publish_rows_native_verify` (new check 4, every room): a publication after
another is byte-identical to one made afresh (Eschaton 317 of 361 rows the last
one's, Home 291 of 428, EGY 1,249 of 1,307), plus a synthetic `hub_rows_since`
case: PASS 142/142.

After (instrumented, same load): `_process` 137 -> 48 ms a second, `_objects`
79 -> 34, `publish_world` 37 -> 6, decoration 20 -> 4. Load A/B, both servers
side by side on this (busy) Mac so both see the same load, 7 idle players in
Eschaton, ten 10 s windows: busy 3.78 -> 2.71 ms a frame, publish 1.80 -> 0.93,
p95 9.9 -> 6.5, other 1.73 -> 1.55.

Checks (the new library, these scripts): boot clean; peer_relay,
gate_rotation (all parts), eschaton_wings, eschaton_lodge, shell_switch,
room_host, relog_persist (hosts on and off), extra_shells, roomlock,
semi_admin PASS. shell_bay fails "Home publishes four bays" (5): the same with
the previous library (a fifth bay from other work). room_host_tour_check was
being changed by another session (instances kept while their portal is open).

Left (by measured cost, here): the node walk 18 ms a second (Eschaton's 26
interactables and 16 sprites rebuilt every publication), `_state` 17 for 140
replies, state-reply decoding and peer relay in `poll_once` (~25, grows with
players squared), static rows 6.

## SC / ESC room hosts with 7-8 players (2026-11-16)

USER-REPORTED (relayed by the main session): "it seems as though sc is still
very laggy. Why?", then "Yes, fix it". Live (snap32, from the main session's
journal reading): `sc_run@boss` / `esc_run@boss` hosts with 7-8 players busy
7-22 ms a frame (p95 12-43), over16 20-1,750 a minute, single stalls of 339,
380 and 1,737 ms; the room itself 3-6 ms; `other` 5.5 ms at 7 players, up to
17 at 8; 0-2 players: avg 1-4 ms.

### Reproduced (local, M3, the real hub + room hosts)

`research/tools/perf/sc_lag/sc_hosts_load.py`: the hub scene with
`--room-hosts`, the Cathedral on hosts (`BARSTEAK_ROOM_HOST_MAPS=sc_run,esc_run`),
N synthetic clients through the hub, keys, all `/map` into one boss instance
(placed on a host and relayed), state replies with combat hits, the hosts'
own `SERVER_PERF` every 10 s. Plain synthetic clients did NOT reproduce it
(host `other` ~1 ms): their character reports never change, and identical
reports are skipped. A real client's reports change in combat (MT128: ammo,
hit points, stats; MT129: `totalstats`, sent beside the whole stash), at most
every 100 ms each. `--live-reports` sends them that way (a 255-item stash,
ammo / stats / totals changing every report): host `other` 5.3-7.0 ms a
frame at 8 players, p95 16-19, over16 30-40 per 10 s: the live picture.

Where the host's main thread went (`sample` of an unstripped relink of the
same objects, 8 players, MEASURED):
- **Character reports, ~40 % of the frame's work.** Each changed MT129 decoded
  the whole stash (0.9 ms), `strip` rebuilt it, and the replaced dictionaries
  were freed (strip 37 %, decode 26 %, frees 29 % of `message()`).
- **Profile saves, ~13-22 %.** Every dirty session is saved every second; a
  save re-encodes the whole character and checks it by decoding and comparing
  JSON both ways (1.1 ms with a starting character, 6.5 ms with a full stash).
  Several sessions saved in the same frame.
- **`get_character` copies from GDScript, ~13 %.** `_watch_drops`
  (`retail_game.gd`) copied the whole character, stash and all, on every kit
  report (~70 a second for 8 players) only to read the shell type and the kit.

### Done (the stream to the client unchanged)

- `StarBreakServer::message` (MT128 / MT129): when a report's large field
  (`items` / `progress`, i.e. the kit and the stash) is the same bytes as in the
  last fully processed report, the report has the same fields, and the stored
  dictionaries are still the ones that report produced (identity), only the
  small fields are decoded and written into them: the same dictionaries
  (keys, order, values) a full decode gives. Anything that replaces or edits the
  character (travel, a relay hand-back, `set_character`, inventory moves)
  falls back to the full path. `BARSTEAK_REPORT_FAST=0` off, `=check` also
  decodes in full and logs any difference (`STARBREAK_REPORT_FAST_MISMATCH`):
  0 in 13,000+ fast reports (8 players, combat, with and without the stash
  changing every 40th report).
- `StarBreakServer.get_shell_type` (native, `starbreak_server_rooms.cpp`) and
  `retail_game.gd` `_shell_type`; `_watch_drops` uses it and `_kit_types`
  (native) instead of copying the character (the copy stays as the fallback
  of an older library).
- `poll_once`: at most one periodic save a frame (each dirty session still
  saved about every second; a failed save takes no slot).

### Before / after (local, 8 players, combat, live-like reports, two interleaved runs each, host `SERVER_PERF` 10 s windows)

| | old library | new |
|---|---|---|
| busy avg ms | 6.1 | 2.8-2.9 |
| busy p95 ms | 16.7-17.9 | 8.9-9.0 |
| over16 per 10 s | 30-38 | 1.3-1.7 |
| `other` ms a frame | 5.0 | 1.74-1.76 |
| worst frame ms | 58-65 | 43 |

(The base ran the new GDScript on the old library, so `_watch_drops` took its
copying fallback there: the old behaviour.)

### The stalls

Local, the same load with one player touring the run while seven stay in the
boss room (`--tour`), every first room build stops everyone on the host:
the instance's first room 1.04 s (the process's first build: script and data
warm-up), then `entry` 428 ms, then paths / gens / mids 3-32 ms. On Oracle
(~1.4x) that is ~1.5 s and ~0.6 s: the live 1.7 s and the 0.34-0.38 s stalls
fit room builds (to confirm on live: the `SERVER_PERF` line of a stall window
shows `builds>=1` and `build_max` close to `max`).

**Done: every room of a Cathedral instance built with its first one.**
USER-REQUESTED 2026-11-16: "can we just pre build all of the rooms upon the
inception of sc". `retail_game.gd` `_prebuild_run` (from `ensure_room`): on a
room host only (an SC/ESC instance has its host to itself; on the hub it
would stop Eschaton), the instance's first room builds the run's other rooms
at once, inside the first player's trip, before their CreateWorld: the time
is that player's loading screen. The rooms wait frozen like any empty room
and are marked visited, so they close with the instance. Logged as
`RETAIL_SC_PREBUILT <run>#<n> rooms= ms= memory=`. `BARSTEAK_SC_PREBUILD=0`
off. MEASURED (local, M3):
- the 29 other rooms: 0.92-1.08 s (on top of the first room's ~1.1 s);
- afterwards no trip in the run builds anything: a tour of 8 rooms with 8
  players in the boss room, every window `builds=0`; trips 0.11-0.17 s
  (`entry` was 0.55 s and a 428 ms stop for everyone);
- the host's steady frame with 30 frozen rooms: unchanged (busy 2.8 ms);
- memory: host RSS ~1,275 MB with the whole run vs ~1,004 MB with one room
  (+~270 MB per live Cathedral instance); static 924 MB, under RECYCLE_MB;
  after everyone leaves, all 30 rooms close, `RETAIL_HOST_INSTANCE_CLOSED`,
  724 MB.
Checks with it on (room hosts): `room_host_wire_check` PASS (two SC
instances prebuilt), `room_host_rights_check` PASS, `elite_key_wire_check
--room-hosts 2` PASS (sc_run and esc_run prebuilt).

Left: the instance's first room still pays the host process's ~1 s warm-up
once (on that first player's loading screen); warming each host at start
would remove it.

### Checks (this Mac, the new macOS debug library staged in an overlay project; `game/bin` not replaced)

- `BARSTEAK_REPORT_FAST=check` under the 8-player load: 0 mismatches in 13,000+
  fast reports (with and without stash changes).
- `starbreak_server_verify` 42/42, `starbreak_journey_verify` 24/24.
- Wire checks PASS: `kit_report` (change, every), `relog_persist` (hosts off and
  on), `loot_press`, `extra_shells`, `portal_key_race`, `room_host`, `peer_relay`
  33/33. One `peer_relay` run stopped early when the check closed a client's
  socket under its own frame thread (`Bad file descriptor`); the previous
  library does the same.
- `chest_uc_wire_check` fails 9 checks, identically with the previous library:
  the UC now goes "in their chest". The check is behind that change, not this
  work.

Tools: `sc_hosts_load.py` (`--live-reports`, `--stash-churn`, `--tour`,
`--sample`), `shared_stream_check.py`.

### Live after snap34 (relayed by the main session, 21:35 UTC) and the next round

Live: the prebuild works (`RETAIL_SC_PREBUILT sc_run#2 ... ms=1372`, #3/#4
~600 ms) and no SC run built a room later. But `sc_run@boss#4` with 4-5
players still had bad minutes: busy avg 6.9-10.9, p95 11.8-18.4, over16
14-391 a minute, one 419 ms frame with `builds=0`; the room 4.3-7.0 ms, so
`other` 4-6 ms.

**Logging added (for live):** `native/src/server_perf.{h,cpp}` `perf_sections`:
StarBreakServer and retail_game fill per-frame buckets of the `other` share
(`net`: sockets and the room link; `state`, `peers` (relay_report: avatars and
shots to the other players), `input`, `reports`, `messages`: client messages
by kind; `saves`; `flush`; `sig_state`, `sig_input`, `sig_other`: the
GDScript handlers; `links`; `game`: retail_game._process less its
publications). `SERVER_PERF` gains `| other_split net=.. state=.. ... game=..
stalls=N` (ms a frame) and every frame over `BARSTEAK_STALL_MS` (default 100)
prints `SERVER_STALL busy_ms= rooms= publish= engine= steps= build= | <its own
buckets over 1 ms> rest=` (a host's with its `ROOM_HOST <port> ` prefix).

**The no-build stall: the boss's first step.** With the logging, the SC boss
room's first frame with a player was a 483-509 ms `rooms=` stall here
(`KERNEL_TRACE step boss kernel=482 ms`): `Session::step` waiting -> intro
builds the fight's first course (`preload_course` -> `synthesize_course` ->
`compile_course`). Every fight start (and every new boss session) paid it
while the room's players waited. Now `boss_session` (`native/src/
fullrun_sc_boss.cpp`) prepares that course when the session is created,
which a prebuilt Cathedral does on its first player's loading screen: the
first step 484 -> 28 ms, no stall. Nothing draws from the session's random
numbers between its creation and that step (a waiting step without a player
reads only the bridge), so the course is the same: `BARSTEAK_SC_COURSE_TRACE=1`
logs each course's hash, the first one `64393604` (252.6385 s) with the change
on and off (the course *index* varies run to run with combat timing either
way: 2, 3, 7). `BARSTEAK_SC_COURSE_EARLY=0`: as before.

**`other` at 4 players** (local, synthetic combat with live-like reports, the
new split): saves 0.63-0.65 ms a frame, `_state` 0.22, peers 0.07, the rest
under 0.06 each. The live 4-6 ms is therefore traffic the synthetic clients do
not make (their own shots relayed to the others, inputs, ...): the next live
`other_split` lines will say which. One-time: the hub's first login of a
process ~300 ms (`sig_other`), once per process.

**Other missions on hosts:** builds there repeat at 4-160 ms (section B), but
a host process's first build of any mission pays 0.2-1.2 s of warm-up (live:
`egy_run@boss` 1,210 ms on host 3049). Only the Cathedral has a host to
itself; on a shared host that warm-up and the AI kernel's `init` (65-170 ms a
new instance) stop the other instances' players. Not changed: warming every
host at start would also keep each warmed run generated in it (keep_runs,
+0.8 GB a host with all runs, over RECYCLE_MB), so it needs a warm-up that
keeps no run, or one mission per host.

## ESC full run, 8 players spread over 6 rooms (2026-11-16 night)

USER-REPORTED (relayed by the main session): "sc is still very laggy full
run". Live: an 8-player Elite Star Cathedral run spread over its rooms ran its
host at 13.8 fps with `steps=2.96`.

**Reproduce:** `research/tools/perf/sc_lag/sc_hosts_load.py OUT --clients 8
--combat --live-reports --room esc_run@entry@default --spread
entry,entry,entry,path_2_3,engine,path_1_4,path_0_1,statue --perf-s 5 --hold 30
[--game <overlay>] [--sample-spread 15]`. It now also prints `HOST_CPU`: the
host's CPU time per world second credited to the spread players
(`cpu_ms_per_world_s`). That is work per simulated second. Wall-clock frame
times are not comparable between runs on a busy machine: this Mac ran at load
average 10-19 during this work (other sessions' servers, the user's game).
So before/after pairs ran **side by side, at the same time**, on two ports.

**The death spiral (fixed earlier tonight, `retail_game.gd`):** Godot runs up
to 8 physics steps a frame to catch up, each as costly, so an overloaded host
never recovered (locally 6.0-6.4 fps, busy 157-166 ms, 8 steps every frame).
A server now caps that at 2 (`BARSTEAK_MAX_PHYSICS_STEPS`): 17-41 fps here, and
the world runs slower instead of collapsing.

**Empty rooms are frozen** (checked: a room's cost goes to 0.0 ms once its
last player leaves). The cost is the occupied rooms.

**Where an occupied room's time went** (`sample`, unstripped relink, 8 players
over 6 rooms, cap 8):
- The AI kernel (`FullRunKernel::request_json`): 47 % of the host's main thread.
  - `ScEnemies::step` 43 % of it (its `ScMechanics::pre_physics` 16 %).
  - `Transport::send_delta`, each step's delta applied back to the room's
    snapshot: 29 %. `WorldSnapshot::advance` alone is 12 %.
  - `ScWorker::sc_progress` 13 %: every step re-read every recipe object's
    vid to find the task screens and minute sprites.
- The Godot-side objects (`WorldStepper::_physics_process`): 17 %.
- Profile saves (`compact::write_profile`): 4.6 %. A dirty session is saved
  once a second, and a save re-encodes, decodes and compares the whole
  character (two full JSON texts).
- The per-player state handler (`sig_state`): 4.7 %.

**Changes:**
- **The Cathedral rooms' kernel steps at live's world rate.** The live server
  ran its world in 50 ms frames (NET_SMOOTHNESS.md: dt 50, 19.6 frames a
  second; r4 sent move-tos with dt 50), and publications are already every
  50 ms. Each occupied room's kernel stepped every 16.7 ms physics tick.
  - Now, on a server, a Cathedral run's room other than its encounters steps
    its kernel every 50 ms. Each step takes the 50 ms as its `dt`; the kernel
    takes up to 0.25 s and the offline trainer already used coarser steps.
  - The rooms of a process are spread over the ticks (room n starts n ticks
    late), so they do not all step in the same one.
  - The Patriarch, Hive, Bonesaw and the boss still step every tick.
  - Files: `game/scripts/missions/full_run.gd` (`server_step_s`, `begin`) and
    `game/server/retail_game.gd` (sets it). `BARSTEAK_SC_STEP_MS` sets another
    period; `0` steps every tick, as before.
  - The kernel was 47 % of the host's main thread at 60 Hz and 24 % at 20 Hz.
  - Enemy decisions now land on a 50 ms grid, as live's did. The players' own
    hit tests stay in Godot at 60 Hz (`WorldObjectCore::hurt_players`).
- **`sc_progress` caches** its task screens and minute sprites per room
  (`native/src/fullrun_sc.cpp`). The recipe's objects keep their keys, vids
  and places for the run; the cache is rebuilt if the objects Dictionary or
  its size changes. Same changes, in the same order.
- **`WorldSnapshot::advance`** makes one pass over the objects instead of
  three (`native/src/fullrun_snapshot.cpp`). The followers and the expired
  are noted in the objects' order and handled after it, as before.
- **`write_profile`'s read-back check** compares the two documents' structure
  first (`native/src/compact_save.cpp` `same_dump`: same types, float bits,
  key order). Only when that says "not sure" does it build the two JSON texts
  as before, so the outcome is the same. Real load-test profiles (49 KB as
  JSON): 9.0 -> 7.0 ms a write, all written compact and read back equal.

**Before / after, side by side** (same moment, same load):

| | before (old library, kernel every tick) | after (new library, 20 Hz kernel) |
|---|---|---|
| host CPU per world second | 3,131 ms | 1,762 ms (-44 %) |
| world speed (credited / wall) | 0.29 | 0.51 |
| host fps | 7.5-9.0 | 13.2-16.0 |
| occupied rooms, ms a frame (2 steps) | 67-81 | 29-32 |

An earlier pair with only the 20 Hz step (old library) gave -13 % CPU per
world second (1,344 -> 1,163 ms).

Script errors: 0 in both. These absolute numbers are this overloaded Mac's.
The earlier quiet-machine cap-2 runs did 0.78 world speed before any of this.

**Checks** (this Mac; the new macOS debug library staged in an overlay
project; `game/bin` not replaced):
- `tools/full_run_native_verify.gd`, every reply identical:
  - sc_run 9,061 and sc_run_combat 109,861
  - efb, eff, est, etl and egy, with their combat transcripts
  - eub_run_combat matches up to its documented by-design departure
- `room_host_wire_check`, `room_host_rights_check` and
  `elite_key_wire_check --room-hosts 2`: PASS.
- `sc_boss_fight_check solo`: PASS (the boss fell to client-reported damage, no script errors).
- `write_profile` on 8 real load-test profiles x 50 writes: all compact,
  read back equal.

**Not reached:** p95 < 16 ms with 6 occupied ESC rooms on one host. After
these changes, the 20 Hz profile's main thread was:
- kernel 24 %
- Godot-side objects 15 %
- profile saves 10 %: 8 players, each saved every second
- state handler 8 %
- publication about 5 % native, plus its GDScript capture

A whole run shares one AI kernel, so its rooms cannot be split across
processes or threads without restructuring the kernel. Next steps, by
measured size:
1. Save a dirty session every few seconds instead of every second (on travel,
   disconnect and UC changes it is already saved at once). About -8 %, but it
   is a durability choice, not made here.
2. Spread the rooms' publications over the 50 ms the way their kernel steps
   now are. Today every room publishes in the same frame, about 1.5 ms per
   room per publication.
3. Have `_state` read only the damage receivers' rows (PERFORMANCE_PROFILE
   item 6).

### Round 3 (2026-11-16, late): saves, publication turns, the first-player wait

These were asked for by the main session and approved for the away user ("do
what is best"). The work is measured, as before, with the before and after
runs side by side on the same seed.

**Measuring.** `sc_hosts_load.py` now also prints `HOST_WORK
ginstr_per_world_s`: the room host's retired instructions per simulated
second, read with macOS `proc_pid_rusage`. Unlike CPU time, that does not
change with the machine's load or with which cores run the work. CPU time
did: macOS moves a busy machine's work to its efficiency cores. Since the
seeds change, every Cathedral instance has its own layout, so A/B pairs pin
`BARSTEAK_RUN_SEED=12345`. Unpinned pairs compared different rooms.

**Changes:**

- **Periodic saves.** `native/src/starbreak_server.cpp` and `.h` add
  `Client::profile_heavy`.
  - A dirty session whose items, stash, keys, UC, deeds, slots, stored
    shells or name changed, or that the server set (`set_character`, inventory
    commands, a new profile), is saved about 1 s after its last save, as
    before.
  - When only the running numbers changed, it is saved every 5 s
    (`BARSTEAK_SAVE_INTERVAL_MS`, minimum 1000). Running numbers are: hit
    points, ammo, stats and score (MT128 reports whose `items` bytes did not
    change); totals; best stats and total score.
  - Travel, disconnect, UC changes, `save_now` and a stop (SIGTERM/SIGINT:
    `install_stop_signals` -> `stop()` saves every session) still save at once.
  - Saves went from 7.9 ms to 1.2 ms per frame in the 8-player run.
- **Publication turns.** `game/server/retail_game.gd` adds `_publish_room`,
  which is the old loop body, unchanged, plus `_publish_due` and
  `PUBLISH_SLOTS`.
  - Each room gets a fixed slot, 0-2. Slot 0 publishes in the 50 ms server
    frame; slots 1 and 2 publish one and two frames later, with that frame's
    credit.
  - Each room still publishes once per window with the same credit; only
    the frame it goes out in moves.
  - A kill's frame (`hit`) still publishes every room at once.
  - Before, every occupied room published in the same frame.
    `BARSTEAK_PUBLISH_STAGGER=0` turns it off.
- **The first-player wait** for a new Cathedral instance on a host. Per-run
  seeds mean every instance generates its own run. MEASURED, 1 player, this
  Mac: the first player waited 4.1 s.
  - Breakdown: the entry room 1.1 s (run descriptor 0.34, the `sc` art pack
    0.46, AI kernel init 0.2). The boss room 2.2 s (its recipe generated
    in-process 1.26, because the prefetch worker had not reached it; its AI
    activation 0.72). The other 28 rooms 0.7 s.
  - Now:
    - `game/scripts/world/generated_run.gd`: the boss recipe has its own
      prefetch worker beside the others' worker. A recipe a trusted worker
      is still making is waited for, up to 5 s, rather than made again on
      the main thread.
    - `native/src/fullrun_actors.{h,cpp}` `generating_room` and
      `fullrun_sc_boss.cpp`: a boss session made only for a recipe's
      `dynamic_ids` skips the course-early precomputation, which only play
      needs.
    - `retail_game.gd`: a room host reads the `sc` art pack at boot
      (`BARSTEAK_HOST_WARM=0` turns it off; +67 MB, which the first room
      took anyway).
  - Result: 4.1 -> 2.7 s (entry 0.53 s, prebuild 2.1 s, of which the boss
    AI activation is 1.2 s: the fight course, kept in the loading screen on
    purpose).
  - The original client's tolerance: no client timeout is documented, and
    live players sat through 0.5-7 s whole-server freezes from room builds
    (NET_SMOOTHNESS.md item 1) with no disconnects recorded. During this
    wait only the host is busy; the hub keeps talking to the client. Not
    re-tested with the real client: the user's own StarBreak was running.
- **The snapshot's delta apply** (`native/src/fullrun_snapshot.cpp`) reads an
  updated object's current position only for the updates that use it (a
  move-to, a move_ set or cleared, an xmp_/ymp_ write). The decision is made
  before anything changes, so the values are the same. Most updates (hit
  points, animations, poses) did not need it.

**Before / after, same seed (12345), side by side, 8 players over 6 rooms,
combat, live-like reports, 30 s window** (`p6`). Before = the old library,
kernel every tick, no host warm-up, no publication turns. After = all of the
above.

| | before | after |
|---|---|---|
| host instructions per world second | 21.5 G | 13.3 G (-38 %) |
| host CPU per world second | 2,717 ms | 1,789 ms (-34 %) |
| world speed | 0.35 | 0.53 |
| saves, ms a frame | 7.9 | 1.2 |
| script errors | 0 | 0 |

After, run alone (`p7`, load ~7): 24-26 fps, busy avg 38-42 ms, p95 54-61
ms, world speed 0.80, stalls 0.

**Where the after build's host thread goes** (`sample`, `p7`):
- AI kernel 20 %: enemy AI 6 %, the delta round trip 6.7 %
- Godot-side objects (`WorldStepper`) 19 %
- the state signal (`_state`) 11 %
- native publication 5 %
- most of the rest: GDScript (publication capture, room glue)

**Why p95 < 16 ms is still out of reach.** The run needs 13 G instructions
per simulated second, about 4.2 G cycles at this Mac's IPC. That is more than
one core gives, and a run's rooms share one AI kernel and one main thread.
Oracle's cores are slower still. The GDScript->C++ session
(local_2035f864) is porting `_state` and the publication capture, together
about a fifth of what is left.

Not changed, and why:
- The sprite animation on the headless server: enemy hitboxes come from the
  sprite's current frame (`rig_boxes`), so the server must keep animating.
- Caching motion laws in `WorldObjectCore`: the laws keep their running state
  in the published props.
- Removing the kernel's protobuf encode/decode round trip: about 1 % now,
  with a risk to identity.

**Round 3 checks** (this Mac; the new macOS debug library in an overlay;
`game/bin` not replaced):
- `tools/full_run_native_verify.gd`, every map: identical. Includes sc_run
  9,061 and sc_run_combat 109,861 replies, every other map with its combat
  transcript, and eub_run_combat up to its documented by-design departure.
- `relog_persist_wire_check --room-hosts 1`: PASS, including F (SIGTERM: the
  stop saves) and the room-host phase.
- `net_smooth.py check=1` (hive, 75 ms delay, 30 ms jitter, tour
  eschaton/home): PASS. With publication turns the frame dt is p5/p50/p95 50
  ms, max 57, and 0 % of frames are at 63-70 ms.
- `room_host_wire_check`, `room_host_rights_check`,
  `elite_key_wire_check --room-hosts 2`, `sc_boss_fight_check solo`: PASS.
- Script errors: 0 in every load run.

### Round 4 (2026-11-17): the AI kernel on its own thread

Main session (relaying the user's "continue ... once everything is done,
deploy"): one core is not enough for a full ESC run on Oracle, so split the
work across threads or processes where that is feasible.

**What can run beside the main thread.** A run's rooms share one AI kernel,
and the Godot side (rooms, physics bodies, GDScript) is main-thread work. So
the kernel as a whole goes to a thread of its own, and the main thread keeps
the rest.
- The kernels share process-wide state: `Archive::open`'s unlocked cache with
  its ZIP reader and handed-out JSON documents, `motion_revision`,
  `retail_floors`, the boss programs. Two kernels must never run at once
  (NET_SMOOTHNESS.md: kernels on several threads gave different recipes).
- The kernel code uses no main-thread-only engine API: no scene tree, no
  nodes, no `call_deferred`, no signals.
- Outside the kernels, the only things that reach that state are
  `StarBreakProtocol::open` (the archive cache; the hub's web bridge opens
  codecs during play) and StarBreakServer's own native-room endpoint (EFF).

**Change:**
- `native/src/fullrun_kernel.{h,cpp}`:
  - `fullrun::kernel_mutex()` is held for every kernel request, sync or
    async, and for the destruction of a kernel's run.
  - One process-wide kernel thread answers `request_json_async(text)` in
    order. Replies come back through `poll_json()`; `pending()` gives the
    count still queued.
  - A synchronous request (`request`, `request_text`, `request_json`) first
    waits for that kernel's queued requests, so it keeps its place.
  - The kernel's run lives in a shared `Core`, so a kernel freed while a
    request is queued stays alive until it is answered.
  - The reply's JSON shapes are made under the lock: a reply can hold
    containers the kernels keep.
- `starbreak_protocol.cpp` `open()` and `starbreak_server.cpp` `prepare_room`
  and the native-room step take the same lock.
- `game/scripts/world/native_run_bridge.gd`: on a server (`kernel_thread`, set
  by `retail_game.gd`), a room's `step` goes to the kernel thread. Its reply
  comes with a later `receive()` (`_collect`), in send order, the way the
  Python worker's did; the game's run code was built for that (replies
  routed by `role`, `in_flight`). Every other operation is answered at once,
  after the steps queued before it. Generation-only bridges stay synchronous.
- `game/scripts/missions/full_run.gd`: "at most two steps waiting" now counts
  per room (`in_flight_of(role)`). The bridge is the run's, so the old total
  would have held five rooms back behind one.
- `BARSTEAK_KERNEL_THREAD=0`: every step on the main thread, as before.

**Effect on play.** A step's reply reaches the room's objects at its next
physics tick, 16.7 ms later. The Cathedral's own rooms step every 50 ms
anyway; the boss and mid-boss rooms step every tick. The kernel's replies are
the same for the same commands: it computes exactly what it did.

**Measured, combined tree** (the C++ session's batches 1-4 + this; same
library and seed 12345, side by side, 8 players over 6 ESC rooms, 30 s):

| | kernel thread off | on |
|---|---|---|
| world speed | 0.63 | 0.79 |
| host fps | 18.4-18.8 | 23.8-25.0 |
| busy avg / p95 (ms) | 53 / 74-79 | 40 / 60-62 |
| rooms' physics callbacks, ms a frame | 29 | 17.6 |
| process CPU (all threads) / wall | 0.98 | 1.34 |
| instructions per world second | 11.5 G | 11.5 G |
| script errors | 0 | 0 |

**Round 4 checks** (the combined tree's macOS debug library in an overlay;
kernel thread on, the server default):
- `full_run_native_verify`: every map identical. This is the synchronous
  path, now under the lock.
- `evq_run_wire_check`, `eub_telepad_wire_check`, `egy_gen_hittable_wire_check`,
  `efb_boss_gate_wire_check`: PASS. These are other full runs with the
  kernel thread.
- `room_host_wire_check`, `room_host_rights_check`,
  `elite_key_wire_check --room-hosts 2`, `relog_persist --room-hosts 1`,
  `net_smooth.py check=1`, `sc_boss_fight_check` solo and duo: PASS.
- `fb_run_wire_check`: 6 FAILED, and the same 6 with
  `BARSTEAK_KERNEL_THREAD=0`. Eschaton's portal rotation no longer has the
  regular Frozen Blight slot the check expects. That predates this change
  and is not about the kernel.

**After the kernel thread, run alone** (`kt_prof`: combined tree, seed 12345,
8 players over 6 ESC rooms, 20 s window): world speed 0.99, 44-46 fps, busy
avg 21-22 ms, p95 34-37 ms, stalls 0.

Main thread (`sample` of an unstripped relink):
- `WorldStepper::_physics_process`: 23.6 %. Of that, `advance_motion` is
  49 % (the motion laws and `set_position`), `place_art` 19 % (`refresh_art`
  calls GDScript `_place_art_props` every tick for blinking pickups and
  portals) and `Dictionary::get` 16 %. The art refresh must stay: the
  publication reads `BpbSprite` visibility and animation state
  (`retail_game.gd` ~6236/6351).
- `ServerGlue::object_rows` (the publication capture): 13.9 %
- `emit_signal` (`_state`): 12.6 %, of which `ServerGlue::credit_loop` is 9.9 %
- `publish_world`: 7.4 %
- The kernel: under 0.1 % (its requests); the work is on its thread.

Not yet explained: the hub showed two 100-130 ms `net` stalls in 30 s, each
right after a room host's own ~100 ms stall, during gate rotations.

### Round 5 (2026-11-17): the first-instance freeze on hosts

Live (snap37, relayed by the main session, 04:21-04:23 UTC): an ESC host's
first instance froze 3.7 s (`RETAIL_SC_PREBUILT ms=2836`, `SERVER_STALL
busy_ms=3672 build=3665`) while 7 more players were relayed in. An EGY host's
first boss build took 1.16 s. In 8-player entry-room frames, `publish` was
41-56 ms. There were no hub stalls.

**Changes:**
- **A room's activation on the kernel thread**
  (`game/scripts/world/native_run_bridge.gd`): `activate` goes the way
  `step` does. The game already waited for that reply before stepping the
  room (`full_run.gd` `_initialized`). A room build no longer waits for its
  AI activation: the Cathedral boss's is 1.2 s (the fight course), each
  other room's 20-40 ms.
- **A regression in round 4, fixed:**
  - `StarBreakProtocol::open` took the kernel lock. Every room entry
    (`retail_game.gd` `_travel` opens a codec to check its CreateWorld) then
    waited for the kernel thread, and a plain mutex let the kernel thread
    take the lock job after job. On a Cathedral prebuild that cost ~2 s
    extra.
  - Now the archive cache has its own locks (`native/src/fullrun_py.{h,cpp}`:
    the `Archive::open`/`open_variant` tables, and per archive its reader and
    JSON cache), and `open()` takes no kernel lock.
  - Main-thread kernel requests go before the kernel thread's next queued
    job (`fullrun_kernel.cpp` `MainLock` and its gate). The main thread waits
    at most for the job already running.

**Measured** (ESC host, first instance, 8 players arriving, seed 12345, side
by side on this loaded Mac):

| | kernel thread off | on, with these changes |
|---|---|---|
| the host's freeze | 4.8 s | 2.7 s |
| prebuild (29 rooms) | 3.9 s | 1.8 s |
| boss room build | 2.2 s | 0.3 s |
| entry room build | 0.85 s | 0.87 s |

What remains is Godot building the 30 rooms, the run's descriptor, and the
AI's `init` for the entry.

**8 players in ONE ESC room** (statue, combat; the current tree): 60 fps, busy
avg 3.3 ms, p95 6-8 ms, publish 0.85 ms a frame, stalls 0. The live 41-56 ms
was from before the C++ ports and the kernel thread.

**Checks** (kernel thread on):
- `full_run_native_verify`: every map identical.
- PASS: `evq_run`, `eub_telepad`, `egy_gen_hittable`, `efb_boss_gate`,
  `room_host_wire`, `room_host_rights`, `elite_key --room-hosts 2`,
  `relog_persist --room-hosts 1`, `sc_boss_fight_check` solo and duo.
- `net_smooth.py check=1`: one run read 1.0021x for "server clock not ahead
  of wall" (limit 1.002x). Two re-runs passed at 1.0011x and 0.9948x; this
  round changes nothing on the clock.

## Rooms on several cores and a 20 Hz world (2026-11-17, task 6)

USER-APPROVED (via the main session, "Let's do it"): make the room servers
scale like real StarBreak. Run each room of a run on its own core, and the
world at 20 Hz. Real StarBreak lags only in a 40-player boss room, never with
groups spread over a run's rooms.

**Design (decided here, the user said "do what's best").** A run's rooms go
to several room-host *processes*, not to Godot thread groups in one process.
- Thread groups would parallelize only the rooms' physics callbacks, ~35 % of
  a host's main thread. Publication, `_state` and saves would stay serial.
  Every cross-room touch in ~48 physics scripts, and the shared run bridge,
  would also have to become thread-safe, and mistakes there are rare crashes.
- Processes split everything per room. Their failures are visible logic bugs.

### Phase 1: a 20 Hz world on Cathedral hosts

`retail_game.gd` `_host_world_hz`, `CATHEDRAL_WORLD_HZ`:
- A room host ticks its world at 20 Hz while it plays the Cathedral. That is
  live's 50 ms world frame (NET_SMOOTHNESS.md); the Cathedral's AI kernel
  already stepped every 50 ms.
- The hub and every other mission stay at 60 Hz. EGY's enemies count fixed
  1/60 s frames (`egy_enemy.gd` `_frame_dt`), and cave, city and jungle
  sub-step at 1/60. Each needs its own pass before 20 Hz.
- `BARSTEAK_WORLD_HZ=60` restores 60 Hz. `BARSTEAK_WORLD_HZ_ALL`
  (development) sets the rate on any server.

Measured (8 players over 6 rooms, combat, seed 12345, 60 vs 20 Hz side by
side):
- ESC: 11.6 -> 9.4 G instructions per world second (-19 %), world speed 0.73
  -> 1.00.
- SC: world speed 0.90 -> 1.00, fps 28-30 -> 37-42.
- p95 barely moves: every room's tick lands in one frame.

### Phase 2: one Cathedral instance over several hosts

**Placement** (`room_hosts.gd`: `splits`, `place(mission, instance, role)`,
`set_parts`, `link_of_role`, `links_of`):
- A new Cathedral instance takes up to `BARSTEAK_ROOM_SPLIT` hosts (default
  4; 1 = one host, as before).
- One free host always stays for the next instance. With live's 7 hosts,
  three Cathedrals at once take 4, 2 and 1.
- Part 0 is the first host.

**The partition** (`retail_game.gd` `_split_rooms`, `_cathedral_parts`):
- Part 0 computes it from the run's route (`typed_route.topology.arms` and
  `edges`). Each arm, with the mids, gens and chests hanging off it, is cut
  into runs of neighbouring rooms in door order. The largest go first, each
  to the part with the fewest rooms.
- The entry stays on part 0, as does the room part 0 was built for (a
  bosses-only trip's boss).
- The boss room is a part of its own, built where nobody waits for it. On
  part 0 it was 1.2-2.0 s of the first player's 1.8-2.8 s wait.
- The hub has every other part's host build its rooms at once
  (`_prepare_parts` -> `prepare_part` -> `_prepare_part`), before anyone
  walks in.

**Travel:** a door into another part's room detaches the player to the hub
(`_host_leaves`, "another part"), which relays them to that part's host
(`_relay_travel` places by role).

**The run's shared state** (native: `Run::sync`, `Worker::sync`, op
`run_sync`, `ScWorker::sync`):
- Every part's kernel counts the run's age from one epoch, the hub's unix
  time at placement (`elapsed_s`).
- Each part sends its new generators to the hub, which passes them to the
  other parts (`_run_sync_out`, `_run_sync_in`, logged as `RETAIL_RUN_SYNC
  out/in`).
- A generator's or the collapse's line goes from the part where it happened
  to the run's players on every part (`run_announce`). The receiving kernels
  do not say it again (`announced_gen_count`, `announced`), and a
  clock-synced kernel gives no catch-up minute line
  (`timer_notice_boundary`).
- Each part says its own minute lines to its own players.
- The collapse warp: every part's kernel warps its own players to the boss
  part.

**Holds:** a split instance's parts stay while anyone plays any of them
(`_sync_remote_holds`).

**Also fixed:** an instance the hub played (no host ready yet) could get a
second copy on a host at the next trip into it. The hub now keeps such an
instance (`_hub_instances`).

**Measured** (8 players over 6 ESC/SC rooms, combat, seed 12345, 7 hosts as
live, one run at a time, the last 30 s after the spread):

| | one host, 60 Hz (before) | split, 20 Hz (after) |
|---|---|---|
| ESC: busiest host p95 / busy avg | 31.6 ms / 16.5-18.3 ms | 22.4 ms / 8.4-9.6 ms |
| ESC: the other parts' p95 | - | 9.2, 8.1, 2.7 ms |
| ESC: frames over 16 ms per 5 s (busiest) | 146 | 39 |
| SC: busiest host p95 / busy avg | 30.9 ms / 15.2-18.6 ms | 19.9 ms / 7.3-8.0 ms |
| SC: the other parts' p95 | - | 6.0, 5.6, 2.3 ms |
| SC: frames over 16 ms per 5 s (busiest) | 147 | 21 |
| script errors | 0 | 0 |

Which host is busiest depends on where the players go. With 3 of the 6
occupied rooms in one 10-room run of the route, that part carries most of the
load.

**Memory** (RSS, macOS; the live VM has 8 cores, 15 GB, ~8 GB free):
- One instance on one host: 831 MB on that host.
- Split over 4: 131-152, 424-502, 378-425 and 138-170 MB, ~1.2-1.3 GB in all.
- Idle hosts: ~80 MB.
- A host only ever holds one Cathedral, whole or a part (EXCLUSIVE). So the
  worst case is still hosts x one instance, as before the split.

**Checks** (5 room hosts for the Cathedral checks, so the run splits):
- PASS:
  - `server_glue_verify` 86,316/86,316
  - `full_run_native_verify`: every map identical
  - room_host_wire, room_host_rights, elite_key `--room-hosts 2`
  - relog `--room-hosts 1`, run_seed (hosts)
  - sc_announce, sc_boss_warp, sc_gen_door
  - sc_patriarch_chest, sc_patriarch_platform, sc_platform_join
  - sc_elite_publication, sc_boss_fight duo
  - skins, the three toaster checks, net_smooth
- `sc_portal_open` PASSes as it is designed, on the hub. With room hosts it
  expects one SC room built, which no host's prebuild gives.
- `esc_zone_wire_check` fails one item, "/map sc gives zone sc_boss". It
  fails the same way on the hub with no room hosts, so it is not this change.

**Not done:**
- The 20 Hz world for the hub and the other missions (each mission's AI needs
  its own pass first).
- A partition that follows where players are (it is fixed when the instance
  starts).
- Two separate Cathedral instances at once, measured: the load tool's `/map`
  puts both groups into one portal instance.
