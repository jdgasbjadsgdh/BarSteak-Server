# Performance profile — native-client server pipeline (2026-11-09)

Where the time and bandwidth go when the original StarBreak client plays
against the local server: Godot rooms simulated headless,
`game/server/retail_game.gd` exporting their objects, and the C++
`StarBreakServer` (`native/src/starbreak_server.cpp`) diffing, encoding and
sending them. Nothing in the game was changed; all instrumentation lives in
`research/tools/perf/` (new files only) and every number below comes from
those tools, from 50 measured runs (one fresh server each) plus a travel tour, a
character-report A/B and a late-join check on 2026-11-09.

Labels: **MEASURED** = recorded by the tools in these runs. **ESTIMATED** =
derived from measured parts or from reading code; the derivation is given.
Unlabelled numbers in tables are MEASURED.

## 0. Findings in one page

1. **A late joiner in `dumb_wave` stops the whole server** (MEASURED,
   reproducible; §6.1). An object gains the Godot-only property
   `interactlabel` mid-wave; per-tick diffs silently skip it, but the next
   CreateWorld cannot encode it, and the shared codec's error then fails every
   other send and sets `last_error`: `StarBreak server stopped: Properties:
   unknown field interactlabel`. *Fixed the same day:* the other session
   strips the key and resets the codec on failure; §9 adds a C++ backstop.
2. **Per-client publication is the scaling wall.** `publish_world` diffs,
   deep-copies and encodes the whole room once *per client*: Eschaton
   5.65 ms/tick with 1 client, 18.3 ms with 4, 37.7 ms with 8 (≈4.7 ms per
   client per tick, quieter run). With 8 clients the server ran at 47.9 fps
   (324 frames > 20 ms in 20 s); in a run under heavier background load it
   collapsed to 10.5 fps with 85 ms publication ticks (§3).
3. **Most of that work re-checks objects that never change.** EGY and the
   Graveyard publish ~1 300 objects per tick of which 1 249 are static scene
   draws; `publish_world` with *nothing* changed still costs 5.3 / 3.4 ms, and
   each tick deep-copies the room twice (1.5–1.7 ms per copy).
4. **Bandwidth is small and mostly redundant.** 1–56 KiB/s down per client.
   ANIMPROPS (an animation clock re-sent 20×/s) is 97–100 % of the bytes in
   Eschaton, Home, EGY, the Graveyard and the EGY run; LIFETIME countdowns are
   25–34 % in the WorldHost rooms. Upload is larger than download in
   combat rooms (City Boss 116 KiB/s up vs 9 KiB/s down): the state reply is
   requested every tick.
5. **Message sizes are safe only because of the client filter.** Filtered MT13
   state replies peaked at 6.0 KB (9.2 % of 65 535). Unfiltered they would be
   142 KB in EGY/Graveyard (2.2× over), 39 KB in Home, 34 KB in Eschaton.
   CreateWorld for EGY/Graveyard is 143 KB and uncompressed (zlib-1: 12 KB).
6. **First entry into a room freezes every room for 0.18–1.08 s** (warm
   server; EGY 1.08 s, EUB boss 0.90 s, City Boss 0.80 s); the first room
   takes 6–9 s at a cold start.
7. **Single-client CPU is modest:** 69–282 ms of main-thread time per second
   (7–28 % of a core). In the hubs and EGY/Graveyard most of it is export +
   publication; in WorldHost and full-run rooms the room simulation itself is
   the largest share, 43–72 % (EUB floor 200 ms/s, City Boss 92 ms/s idle,
   149 ms/s in combat).

**Update 12:00:** items #1, #3, #4, #5 and #10, plus parts of #2 and #8, are
implemented and measured. Eschaton with 8 clients went from 47.9 to 60.0 fps;
publication cost fell 2–13×; idle bandwidth fell 27× (EGY) to 120× (Eschaton)
(§9).

The ranked plan is in §5. The three largest wins are all in C++ publication:
publish once per room (#1), keep static objects out of the per-tick diff (#2),
stop the double deep copy (#3). Together they remove an ESTIMATED 65–90 % of
publication cost in Eschaton, EGY and the Graveyard and make it independent
of the client count.

## 1. Method

**What runs.** `research/tools/perf/perf_main.gd` (a `SceneTree` script launched with
`Godot --headless --path game --no-persistence --script …`) builds exactly the
`starbreak_host.gd` stack — `StarBreakServer` + `retail_game.gd` + its rooms in
`SubViewport`s — with two changes, both outside the shared code:

* `perf_host.gd` disables `StarBreakServer._process` and calls `poll_once(delta)`
  itself, so C++ socket read, frame decrypt, protobuf decode (incl. the MT13
  state reply) and signal dispatch are timed. It sits at `process_priority
  -100000` and a bracket node at `+100000`, so the pair brackets every idle
  callback of the frame; the same for `_physics_process`.
* `perf_game.gd` *extends* `res://server/retail_game.gd`. `_process` and
  `_objects` are verbatim copies of the base functions with
  `Time.get_ticks_usec()` section timers; `_state`, `_travel`, `ensure_room` are
  wrapped (`super`). `perf_game_fine.gd` additionally copies `_capture_children`
  with per-node-kind timers (geometry / receiver / bullet / interactable /
  sprite / pickup). The client refuses to run if the base functions' text
  changed since the copy (sha1 in `perf_reference/`).

**Client.** `starbreak_perf_client.py` is an independent Python native-protocol
client (same `reference.zip` codec as `starbreak_journey_verify.py`). It
handshakes, loads the room, then for every `Delta.staterequested` sends a
`ServerDeltaAck` exactly shaped like the compatibility client's
(`retail_menu.cpp write_state`): `serverworld` = the objects with
`hitpoints >= 0` it has been told about, `clientworld` = its player at the
spawn point. It records the size and arrival time of every frame and, every
5th Delta, attributes the Delta's bytes exactly to each `GeneralUpdate` /
`ObjectUpdate` kind by walking the raw protobuf. Like the compatibility
module's Delta hook (`retail_menu.cpp`, after `original_delta`), it also sends
MT128 + MT129 + 4 × MT132 character reports on a received Delta at most every
100 ms (payloads re-encoded from its own `CreatePlayer`), and acknowledges
`sync` controls with MT131, so the server's report decoding and once-a-second
profile save run as they do for the real client. `--combat` also lowers the
reported HP of every damageable object by 1 % of its max per reply (2000 for
the 1 000 000 damage pools), so `_state` credits damage, enemies die, and
encounters progress — the server-side path real native hits take.

**Runs.** One fresh server per room (`--map=<room>`, own port; single-client
runs use an isolated `--profile` under the scratch folder, because the server
allows a profile only with `--max-clients=1`; multi-client runs have none). 6 s warm-up after the world loads, then a 20 s
window; afterwards `/perfbench` (intercepted by `perf_game.gd`) runs one-off
measurements (deep copy, whole-world encode, MT13 sizes, tree shape, geometry
export cost) in a flagged frame excluded from the statistics. Modes: idle
(coarse), idle (fine split), combat (coarse); plus 4 / 8 clients in Eschaton,
4 clients in City Boss and Hive with combat, and a travel tour in which one
client walks into seven rooms while another stays in Eschaton. A second idle
pass repeated every room; `dumb_wave` and the EGY full run (`egy_run`, the
reference-bridge path) were added as extra rooms.

**Clock and noise.** All CPU numbers are wall-clock µs on the server's main
thread (Godot 4.7.1, Apple M3, 8 cores, macOS 15), with other sessions' Godot
servers and original clients running (1-minute load average 2.8–9.3). macOS may run the
main thread on an efficiency core: the same configuration measured up to
≈1.8× apart between runs, uniformly across stages. Tables A, A2 (idle), B and F
therefore use the least-disturbed of two coarse runs per room (fewest µs);
ratios inside one run are reliable, and absolute numbers should be read as
±40 %. `main_thread_cpu` (from `ps -M`)
is recorded to show preemption is not inflating the wall-clock numbers.

**Labels.** *MEASURED* = taken by these tools in these runs. *ESTIMATED* =
derived from measured parts (e.g. "remove one deep copy" = the measured
`duplicate(true)` cost) or from code reading; each estimate says which.

## 2. Results per room (MEASURED)

Column notes: *busy* = all idle callbacks + all physics callbacks of a frame
(main thread); *room sim* = busy minus poll and publication; *poll* = C++
`poll_once` (socket, decrypt, decode, signal dispatch incl. `_state`);
*pub tick* = one `retail_game._process` publication (every 3rd–4th frame);
*credit ms/s* = the `dt` the clients were credited per wall second;
*MT13 combat / unfiltered* = encoded size of the state reply with the client's
HP filter / with every object; *KiB/s* = server→client bytes for one client.
Idle = the player stands at the spawn point; enemies still act on it.

### A. Per-room cost, idle player, 1 client (coarse instrumentation)

| room | objects | fps | pub/s | credit ms/s | busy ms/frame | busy p99 | room sim ms/frame | poll ms/frame | pub tick ms | pub tick p99 | _objects ms | publish_world ms | _state µs | KiB/s | Delta B mean | Delta B max | CreateWorld B | MT13 combat B | MT13 unfiltered B | main thread CPU % | load avg | runs |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| eschaton | 278 | 59.4 | 19.5 | 1,000 | 3.39 | 13.19 | 0.43 | 0.33 | 7.99 | 17.32 | 2.30 | 5.65 | 125 | 35.9 | 1,878 | 1,990 | 35,183 | 90 | 33,679 | 22 | 3.4 | 2 |
| home | 431 | 60.0 | 19.7 | 1,000 | 2.40 | 8.97 | 0.24 | 0.32 | 5.62 | 7.30 | 1.94 | 3.64 | 332 | 25.1 | 1,308 | 1,329 | 37,352 | 35 | 39,046 | 14 | 2.8 | 2 |
| hive | 172 | 59.8 | 19.6 | 1,001 | 1.62 | 5.92 | 0.51 | 0.22 | 2.72 | 3.92 | 1.00 | 1.69 | 80 | 55.5 | 2,898 | 3,453 | 10,154 | 81 | 13,643 | 10 | 3.2 | 2 |
| egy | 1,311 | 59.9 | 19.7 | 999 | 3.26 | 10.54 | 0.43 | 0.27 | 7.77 | 10.66 | 1.09 | 6.65 | 359 | 14.2 | 737 | 740 | 143,586 | 434 | 142,744 | 20 | 3.6 | 2 |
| sc | 39 | 59.9 | 19.9 | 1,001 | 1.15 | 4.41 | 0.45 | 0.23 | 1.40 | 2.90 | 0.69 | 0.67 | 59 | 19.0 | 975 | 1,428 | 1,309 | 301 | 2,548 | 7 | 4.2 | 2 |
| hulk_normal | 1,306 | 60.0 | 19.7 | 1,000 | 4.02 | 11.96 | 0.50 | 0.34 | 9.70 | 11.65 | 1.39 | 8.28 | 456 | 13.4 | 687 | 728 | 143,234 | 481 | 142,394 | 25 | 3.4 | 2 |
| jungle_mid | 217 | 59.9 | 19.4 | 998 | 2.29 | 6.48 | 1.09 | 0.30 | 2.74 | 4.38 | 0.94 | 1.78 | 182 | 26.5 | 1,392 | 2,077 | 11,062 | 4,190 | 13,038 | 14 | 3.2 | 2 |
| city_boss | 107 | 59.9 | 17.1 | 1,001 | 2.26 | 4.72 | 1.54 | 0.26 | 1.60 | 2.55 | 0.50 | 1.07 | 172 | 8.9 | 530 | 1,479 | 7,624 | 5,851 | 7,561 | 15 | 3.2 | 2 |
| eub_run@boss@default | 71 | 59.8 | 19.5 | 1,001 | 1.56 | 6.59 | 0.98 | 0.27 | 0.95 | 2.28 | 0.36 | 0.56 | 58 | 1.3 | 67 | 723 | 3,793 | 129 | 3,938 | 8 | 3.7 | 2 |
| eub_run | 170 | 58.9 | 19.3 | 1,001 | 4.71 | 25.64 | 3.40 | 0.33 | 3.00 | 14.75 | 0.91 | 2.05 | 150 | 3.5 | 186 | 221 | 11,301 | 1,709 | 11,031 | 24 | 4.7 | 2 |
| dumb_wave | 62 | 59.8 | 19.9 | 999 | 1.20 | 4.57 | 0.69 | 0.25 | 0.80 | 1.94 | 0.30 | 0.48 | 57 | 3.4 | 173 | 427 | 2,880 | 0 | 0 | 6 | 4.9 | 1 |
| egy_run | 477 | 59.8 | 19.8 | 1,001 | 4.72 | 12.54 | 2.04 | 0.32 | 7.14 | 11.03 | 3.72 | 3.39 | 291 | 36.0 | 1,865 | 1,945 | 24,198 | 3,861 | 24,120 | 30 | 5.9 | 1 |

### A2. Main-thread budget: CPU ms spent per wall-clock second, by stage (coarse idle | combat)

| room | room sim | GDScript export (_objects) | C++ publish_world | _state | C++ net/decode | total | combat: room sim | export | publish_world | _state | net/decode | total |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| eschaton | 25.6 | 44.8 | 110.1 | 2.4 | 17.4 | 201.1 | 47.6 | 78.7 | 218.7 | 9.6 | 21.8 | 377.9 |
| home | 14.4 | 38.2 | 71.6 | 6.5 | 12.7 | 144.2 | 21.9 | 44.3 | 86.2 | 7.7 | 14.1 | 175.3 |
| hive | 30.3 | 19.6 | 33.1 | 1.6 | 11.9 | 97.0 | 54.1 | 32.8 | 56.7 | 4.8 | 16.7 | 166.0 |
| egy | 25.7 | 21.5 | 130.9 | 7.1 | 9.3 | 195.0 | 56.4 | 41.3 | 247.5 | 15.3 | 14.7 | 376.3 |
| sc | 26.7 | 13.7 | 13.4 | 1.2 | 12.8 | 68.6 | 55.1 | 18.5 | 12.0 | 4.6 | 16.9 | 108.3 |
| hulk_normal | 29.7 | 27.4 | 163.4 | 9.0 | 11.1 | 241.4 | 38.0 | 32.1 | 173.9 | 12.6 | 12.6 | 270.1 |
| jungle_mid | 65.5 | 18.2 | 34.5 | 3.5 | 14.7 | 137.0 | 78.3 | 27.8 | 51.5 | 18.2 | 15.8 | 192.3 |
| city_boss | 92.3 | 8.6 | 18.3 | 3.0 | 12.9 | 135.5 | 148.5 | 17.4 | 34.7 | 13.4 | 21.6 | 236.5 |
| eub_run@boss@default | 58.9 | 7.0 | 11.0 | 1.1 | 15.0 | 93.5 | 104.8 | 10.8 | 17.5 | 2.9 | 18.5 | 155.3 |
| eub_run | 200.3 | 17.6 | 39.6 | 2.9 | 16.4 | 277.3 | 205.5 | 20.5 | 41.1 | 6.8 | 17.9 | 292.7 |
| dumb_wave | 41.1 | 5.9 | 9.5 | 1.1 | 13.6 | 71.8 | 54.7 | 7.1 | 11.4 | 2.5 | 12.6 | 88.8 |
| egy_run | 121.8 | 73.5 | 67.1 | 5.7 | 13.4 | 282.1 | 40.0 | 33.7 | 38.9 | 4.6 | 11.4 | 129.1 |

### B. `_objects` sections per publication tick (µs, coarse)

| room | scene merge | static terrain dup | WorldHost props dup | eschaton decor | _capture_children | hub fixups | _objects total | get_stats |
|---|---|---|---|---|---|---|---|---|
| eschaton | 28 | 851 | 2 | 223 | 656 | 532 | 2,296 | 18 |
| home | 92 | 1 | 2 | 1 | 1,332 | 508 | 1,940 | 19 |
| hive | 23 | 1 | 2 | 1 | 971 | 1 | 1,001 | 15 |
| egy | 273 | 1 | 1 | 1 | 812 | 1 | 1,091 | 14 |
| sc | 9 | 1 | 2 | 1 | 669 | 1 | 686 | 16 |
| hulk_normal | 344 | 2 | 2 | 1 | 1,037 | 1 | 1,389 | 17 |
| jungle_mid | 25 | 128 | 507 | 0 | 273 | 1 | 935 | 13 |
| city_boss | 19 | 41 | 333 | 0 | 108 | 0 | 504 | 13 |
| eub_run@boss@default | 19 | 59 | 170 | 0 | 108 | 1 | 358 | 15 |
| eub_run | 45 | 47 | 655 | 1 | 158 | 1 | 910 | 16 |
| dumb_wave | 17 | 35 | 158 | 0 | 85 | 1 | 298 | 13 |
| egy_run | 29 | 430 | 113 | 0 | 3,141 | 1 | 3,716 | 16 |

### C. `_capture_children` per node kind (fine instrumentation; per tick)

| room | nodes | geometry n | geometry µs | receivers n | receivers µs | bullets n | bullets µs | interact n | interact µs | sprites n | sprites µs | capture µs (fine) | capture µs (coarse) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| eschaton | 215 | 0 | 0 | 1 | 48 | 0 | 0 | 14 | 86 | 14 | 154 | 848 | 656 |
| home | 151 | 29 | 592 | 0 | 0 | 0 | 0 | 13 | 93 | 56 | 467 | 1,697 | 1,332 |
| hive | 160 | 18 | 93 | 1 | 38 | 27 | 119 | 0 | 0 | 61 | 521 | 1,308 | 971 |
| egy | 195 | 50 | 120 | 10 | 242 | 0 | 0 | 3 | 25 | 38 | 425 | 1,554 | 812 |
| sc | 102 | 25 | 89 | 7 | 211 | 9 | 109 | 0 | 0 | 23 | 424 | 1,373 | 669 |
| hulk_normal | 190 | 50 | 94 | 10 | 186 | 0 | 0 | 3 | 19 | 36 | 311 | 1,191 | 1,037 |
| jungle_mid | 284 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 358 | 273 |
| city_boss | 136 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 209 | 108 |
| eub_run@boss@default | 92 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 145 | 108 |
| eub_run | 175 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 121 | 158 |


Table C comes from the busier first pass and its own timers add overhead
(its coarse column is from the quieter repeat, so the two columns are not an overhead measurement); read it for proportions.
Table D and the combat half of A2 are single first-pass runs.
`dumb_wave`'s zero MT13 sizes (A) and 0-byte full-world encode (F) are the encode failure of §6.1.

### D. Combat (client reports HP loss on every damageable object), 1 client

| room | objects | objects max | fps | busy ms/frame | busy p99 | room sim ms/frame | pub tick ms | pub tick max | publish_world ms | _state µs | _state p99 | KiB/s | Delta B max | MT13 B mean | MT13 B max | creates/s | destroys/s |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| eschaton | 278 | 278 | 59.8 | 6.32 | 22.17 | 0.80 | 15.04 | 25.23 | 11.00 | 484 | 1,005 | 37.0 | 1,977 | 132 | 132 | 0.1 | 0.0 |
| home | 431 | 431 | 59.9 | 2.93 | 9.83 | 0.36 | 7.40 | 26.22 | 4.85 | 436 | 897 | 20.9 | 1,329 | 77 | 77 | 0.0 | 0.0 |
| hive | 172 | 191 | 60.0 | 2.77 | 8.16 | 0.90 | 4.78 | 9.15 | 2.99 | 251 | 515 | 53.8 | 3,580 | 121 | 123 | 22.6 | 20.5 |
| egy | 1,332 | 1,374 | 59.8 | 6.30 | 25.68 | 0.94 | 14.66 | 28.41 | 12.52 | 776 | 2,356 | 41.5 | 3,801 | 396 | 959 | 4.1 | 1.9 |
| sc | 24 | 31 | 60.0 | 1.81 | 6.00 | 0.92 | 1.60 | 5.29 | 0.61 | 231 | 869 | 10.8 | 902 | 147 | 255 | 2.0 | 2.6 |
| hulk_normal | 1,322 | 1,365 | 60.0 | 4.50 | 13.13 | 0.63 | 10.54 | 18.15 | 8.86 | 642 | 1,252 | 33.8 | 3,405 | 406 | 1,003 | 4.2 | 1.9 |
| jungle_mid | 197 | 209 | 60.0 | 3.21 | 7.27 | 1.30 | 4.00 | 6.38 | 2.57 | 909 | 1,685 | 27.9 | 1,908 | 2,638 | 3,219 | 6.6 | 5.7 |
| city_boss | 103 | 114 | 58.5 | 4.04 | 7.74 | 2.54 | 2.78 | 8.69 | 1.82 | 702 | 1,409 | 9.1 | 1,294 | 5,568 | 5,736 | 5.1 | 4.7 |
| eub_run@boss@default | 72 | 79 | 59.7 | 2.60 | 8.73 | 1.76 | 1.49 | 3.05 | 0.90 | 147 | 391 | 2.1 | 736 | 157 | 166 | 4.6 | 4.3 |
| eub_run | 161 | 178 | 59.9 | 4.89 | 12.06 | 3.43 | 3.21 | 12.66 | 2.11 | 350 | 1,007 | 5.2 | 1,077 | 878 | 2,230 | 3.5 | 4.8 |
| dumb_wave | 64 | 73 | 60.0 | 1.48 | 8.79 | 0.91 | 1.07 | 14.31 | 0.64 | 141 | 463 | 5.1 | 798 | 247 | 341 | 4.9 | 4.7 |
| egy_run | 330 | 339 | 59.9 | 2.15 | 7.64 | 0.67 | 3.71 | 41.51 | 1.98 | 233 | 527 | 2.9 | 406 | 618 | 837 | 0.0 | 1.1 |

### E. Where the Delta bytes go (share of sampled Delta bytes)

| room | mode | top categories |
|---|---|---|
| eschaton | coarse | ANIMPROPS 100%, worldupdate_header 0%, delta_other 0%, general_screenshake 0% |
| eschaton | coarse+combat | ANIMPROPS 98%, HITPOINTS 1%, worldupdate_header 0%, delta_other 0%, create 0%, ARMOR 0% |
| home | coarse | ANIMPROPS 99%, worldupdate_header 0%, delta_other 0% |
| home | coarse+combat | ANIMPROPS 99%, worldupdate_header 0%, delta_other 0% |
| hive | coarse | ANIMPROPS 53%, move_to 43%, FACING 2%, create 2%, destroy 1%, worldupdate_header 0% |
| hive | coarse+combat | ANIMPROPS 51%, move_to 42%, create 3%, FACING 2%, destroy 1%, ARMOR 0% |
| egy | coarse | ANIMPROPS 99%, worldupdate_header 1%, delta_other 0% |
| egy | coarse+combat | move_to 57%, ANIMPROPS 40%, HITPOINTS 2%, ARMOR 0%, worldupdate_header 0%, delta_other 0% |
| sc | coarse | ANIMPROPS 53%, move_to 44%, create 2%, worldupdate_header 0%, delta_other 0%, destroy 0% |
| sc | coarse+combat | ANIMPROPS 59%, move_to 33%, HITPOINTS 5%, create 1%, worldupdate_header 1%, delta_other 1% |
| hulk_normal | coarse | ANIMPROPS 97%, move_to 2%, worldupdate_header 1%, delta_other 0% |
| hulk_normal | coarse+combat | move_to 61%, ANIMPROPS 35%, HITPOINTS 3%, create 1%, worldupdate_header 0%, delta_other 0% |
| jungle_mid | coarse | move_to 69%, LIFETIME 26%, create 2%, POSE 1%, 48 1%, ANIMPROPS 1% |
| jungle_mid | coarse+combat | move_to 56%, HITPOINTS 22%, LIFETIME 18%, create 2%, ANIMPROPS 1%, worldupdate_header 0% |
| city_boss | coarse | move_to 59%, LIFETIME 25%, create 5%, FACING 3%, HITPOINTS 2%, 48 1% |
| city_boss | coarse+combat | move_to 52%, LIFETIME 25%, HITPOINTS 12%, create 4%, FACING 3%, worldupdate_header 1% |
| eub_run@boss@default | coarse | move_to 49%, LIFETIME 29%, worldupdate_header 9%, delta_other 7%, POSE 2%, 48 2% |
| eub_run@boss@default | coarse+combat | move_to 41%, LIFETIME 24%, create 13%, HITPOINTS 12%, worldupdate_header 4%, delta_other 3% |
| eub_run | coarse | move_to 94%, worldupdate_header 2%, FACING 2%, delta_other 2% |
| eub_run | coarse+combat | HITPOINTS 50%, move_to 41%, LIFETIME 4%, create 2%, worldupdate_header 1%, delta_other 1% |
| dumb_wave | coarse | move_to 39%, LIFETIME 34%, FACING 11%, create 8%, worldupdate_header 3%, delta_other 2% |
| dumb_wave | coarse+combat | move_to 35%, LIFETIME 30%, FACING 10%, HITPOINTS 9%, create 9%, worldupdate_header 2% |
| egy_run | coarse | ANIMPROPS 99%, create 0%, move_to 0%, worldupdate_header 0%, delta_other 0% |
| egy_run | coarse+combat | ANIMPROPS 36%, HITPOINTS 32%, move_to 25%, ARMOR 3%, destroy 2%, create 1% |

### F. One-off measurements (/perfbench, idle run)

| room | objects | by kind | deep copy µs | full encode µs | full world B | tree nodes | collision shapes | geometry capture µs | scene capture µs | ensure_room ms (cold start) | publish_world unchanged µs | get_character µs |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| eschaton | 278 | other 248, interactable 14, sprite 14, receiver 1, spawn 1 | 933 | 2,601 | 34,324 | 224 | 88 | – | 104 | 6,468 | 2,044 | 93 |
| home | 431 | scene_draw 276, geometry 85, sprite 56, interactable 13, spawn 1 | 542 | 1,912 | 39,877 | 151 | 29 | 363 | 9,913 | 6,009 | 1,269 | 154 |
| hive | 187 | sprite 68, scene_draw 66, bullet_box 34, geometry 17, receiver 1, spawn 1 | 251 | 838 | 13,987 | 182 | 18 | 49 | 3,142 | 6,373 | 476 | 91 |
| egy | 1,311 | scene_draw 1249, sprite 40, geometry 10, receiver 9, interactable 2, spawn 1 | 1,542 | 5,525 | 145,335 | 195 | 48 | 43 | 128,218 | 6,369 | 5,317 | 84 |
| sc | 49 | sprite 26, bullet_box 11, receiver 6, geometry 5, spawn 1 | 76 | 240 | 2,616 | 111 | 25 | 25 | 77 | 8,587 | 175 | 96 |
| hulk_normal | 1,306 | scene_draw 1247, sprite 38, receiver 10, geometry 9, interactable 1, spawn 1 | 1,658 | 5,482 | 144,975 | 194 | 50 | 42 | 88,288 | 6,379 | 3,410 | 80 |
| jungle_mid | 228 | other 227, spawn 1 | 317 | 1,000 | 13,464 | 586 | 122 | – | 425 | 5,969 | 999 | 91 |
| city_boss | 103 | other 102, spawn 1 | 187 | 635 | 7,737 | 387 | 86 | – | 252 | 7,107 | 445 | 92 |
| eub_run@boss@default | 75 | other 74, spawn 1 | 162 | 334 | 4,058 | 177 | 31 | – | 130 | 7,692 | 252 | 110 |
| eub_run | 170 | other 169, spawn 1 | 336 | 1,076 | 11,341 | 538 | 101 | – | 435 | 6,950 | 728 | 94 |
| dumb_wave | 62 | other 61, spawn 1 | 86 | 57 | 0 | 145 | 17 | – | 94 | 7,187 | 175 | 84 |
| egy_run | 477 | other 328, receiver 74, sprite 74, spawn 1 | 1,019 | 4,191 | 25,043 | 1,213 | 469 | – | 1,403 | 8,978 | 2,734 | 179 |

### F2. Largest messages and compressibility (bytes)

| room | CreateWorld MT10 on wire | CreateWorld raw | raw zlib-1 | ratio | max Delta | max MT13 (filtered) | MT13 % of 65 535 | combat upload KiB/s | combat download KiB/s |
|---|---|---|---|---|---|---|---|---|---|
| eschaton | 35,183 | 35,035 | 5,523 | 6.3 | 1,990 | 132 | 0.2 | 16.6 | 37.0 |
| home | 37,352 | 37,196 | – | – | 1,329 | 77 | 0.1 | 13.5 | 20.9 |
| hive | 10,154 | 10,104 | – | – | 3,580 | 123 | 0.2 | 14.8 | 53.8 |
| egy | 143,586 | 143,015 | 12,259 | 11.7 | 3,801 | 959 | 1.5 | 20.0 | 41.5 |
| sc | 1,309 | 1,293 | 634 | 2.0 | 1,428 | 343 | 0.5 | 15.5 | 10.8 |
| hulk_normal | 143,234 | 142,664 | 12,160 | 11.7 | 3,405 | 1,003 | 1.5 | 20.4 | 33.8 |
| jungle_mid | 11,062 | 11,008 | 2,730 | 4.0 | 2,077 | 4,776 | 7.3 | 64.2 | 27.9 |
| city_boss | 7,624 | 7,584 | 1,899 | 4.0 | 1,479 | 6,016 | 9.2 | 115.9 | 9.1 |
| eub_run@boss@default | 3,793 | 3,768 | 1,178 | 3.2 | 736 | 166 | 0.3 | 15.5 | 2.1 |
| eub_run | 11,301 | 11,246 | 2,740 | 4.1 | 1,077 | 2,230 | 3.4 | 29.1 | 5.2 |
| dumb_wave | 2,880 | 2,858 | 893 | 3.2 | 798 | 341 | 0.5 | 16.4 | 5.1 |
| egy_run | 24,198 | 24,093 | 5,652 | 4.3 | 1,945 | 3,903 | 6.0 | 24.4 | 2.9 |

## 3. Stability under load (MEASURED)

* **Time credit.** Clients were credited 988–1 003 ms of world time per wall
  second in every run that held ~60 fps. The loaded 8-client run got only
  964 ms/s: Godot caps a late frame's delta, so the whole world ran 3.6 % slow.
  Server and clients stayed consistent, because the credit is the server's
  own game time.
* **Publication rate** is 17–20 Hz with one client (§6.7 explains the 3- or
  4-frame interval).
* **Output queues.** The once-a-second samples were always empty, so no
  slow-receiver pressure was seen.

### G. Several clients in one room (every run listed; the machine was shared)

| room | mode | clients | fps | pub/s | max frame ms | frames > 20 ms | busy ms/frame | pub tick ms | publish_world ms | per client | poll ms/frame | _state calls/s | max queued B | load avg |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| city_boss | coarse+combat | 1 | 58.5 | 19.1 | 144 | 4 | 4.04 | 2.78 | 1.82 | 1.82 | 0.60 | 19 | 0 | 4.8 |
| city_boss | coarse+combat+4clients | 4 | 59.3 | 19.6 | 144 | 2 | 3.26 | 3.68 | 3.23 | 0.81 | 0.84 | 79 | 0 | 7.6 |
| eschaton | coarse | 1 | 59.4 | 19.5 | 89 | 6 | 3.39 | 7.99 | 5.65 | 5.65 | 0.33 | 19 | 0 | 3.4 |
| eschaton | coarse+4clients | 4 | 50.7 | 17.2 | 136 | 249 | 13.26 | 34.41 | 31.00 | 7.75 | 0.92 | 63 | 0 | 5.2 |
| eschaton | coarse+4clients | 4 | 59.8 | 19.1 | 58 | 7 | 7.44 | 20.38 | 18.30 | 4.57 | 0.55 | 77 | 0 | 4.4 |
| eschaton | coarse+8clients | 8 | 10.5 | 10.5 | 147 | 211 | 92.92 | 84.94 | 79.62 | 9.95 | 6.40 | 42 | 0 | 8.3 |
| eschaton | coarse+8clients | 8 | 47.9 | 16.1 | 53 | 324 | 14.82 | 39.76 | 37.65 | 4.71 | 1.05 | 126 | 0 | 4.1 |
| hive | coarse+combat | 1 | 60.0 | 18.9 | 18 | 0 | 2.77 | 4.78 | 2.99 | 2.99 | 0.36 | 19 | 0 | 5.4 |
| hive | coarse+combat+4clients | 4 | 60.0 | 20.0 | 18 | 0 | 3.66 | 7.59 | 6.51 | 1.63 | 0.49 | 80 | 0 | 5.4 |

### H. First entry into a room while another client plays in Eschaton

| destination | ensure_room ms | _travel ms (incl. ensure_room) | objects | max frame dt ms (±) | client wait s |
|---|---|---|---|---|---|
| hive | 671 | 676.4 | 119 | 118 | 0.71 |
| sc | 419 | 420.3 | 13 | 148 | 0.45 |
| city_boss | 802 | 804.1 | 87 | 146 | 0.89 |
| eub_run@boss@default | 896 | 897.5 | 70 | 121 | 0.94 |
| home | 157 | 177.8 | 431 | 133 | 0.23 |
| egy | 976 | 1,075.6 | 1,305 | 138 | 1.18 |
| jungle_mid | 567 | 571.8 | 168 | 142 | 0.65 |

## 4. Where the time goes (interpretation of §2–§3)

**4.1 `publish_world` (C++) is the largest pipeline stage** in every room with
more than ~250 objects, and it scales with clients × objects, not with what
changed. With nothing changed it still costs 2.0 ms (Eschaton), 1.3 ms (Home),
5.3 ms (EGY), 3.4 ms (Graveyard) per client per tick (table F, MEASURED): it
walks every key of every object comparing Variants, then
`client.environment = objects.duplicate(true)` and, because a state reply is
requested on every tick (19–20/s, MEASURED), `requested_objects =
objects.duplicate(true)` again. Live cost minus that fixed cost leaves the
encoding of real changes. ESTIMATED from Eschaton (5.65 − 2.04 − 0.93 ms
over ~83 ANIMPROPS modifies per tick): about 30 µs per message-valued modify.
That cost comes from `DeltaBatch::modify` encoding the sub-message, base64-wrapping
it in a Dictionary, and the codec decoding it back.

**4.2 GDScript export (`_objects`) costs 0.3–3.7 ms per tick** (table B). Where
it goes:
* Eschaton duplicates its 248 static data rows every tick (0.85 ms) and
  re-applies the hub fix-ups to every object (0.53 ms).
* `_capture_children` walks the room tree (108 µs–3.1 ms). Visible sprites
  cost 7–11 µs each. Damage receivers cost 19–38 µs each (`_capture_receiver`
  → `NetCapture.receiver_record` and a `find_children` hurtbox search), which
  is why the EGY run (74 receivers, 74 sprites, 1 213 nodes) spends 3.1 ms.
* Rooms without a WorldRoom export re-partition every live collider every tick
  (Home 29 shapes ≈ 0.36–0.6 ms).
* WorldHost rooms duplicate each live object's props (0.11–0.66 ms).

**4.3 The state loop.** Every tick sets `staterequested`. The client answers
with every object it knows that has HP ≥ 0 (MEASURED 77 B–6.0 KB per reply),
the server decodes it (C++), and `_state` walks *all* expected objects in
GDScript (58–909 µs per call, table A/D). In City Boss and Jungle Mid that is
64–116 KiB/s of upload per client for 30–70 HP-bearing objects.

**4.4 Character reports (A/B, MEASURED).** Same room, quiet machine:
* With the compatibility client's MT128/129/132 reports: poll 205 µs/frame,
  upload 15.4 KiB/s.
* Without them: 104 µs/frame, 2.6 KiB/s.

So the reports cost ≈ 6 ms of main thread per second per client. In addition,
`save_profile` rewrites the profile once per second while the client keeps it
dirty. That shows as a 1 Hz poll spike of 1.5–1.7 ms (JSON writer, first pass)
and 1.7–3.0 ms (compact `.sav` writer after the 10:24 rebuild).

**4.5 Room simulation** (physics callbacks + room `_process`):
* Under 1 ms/frame in the hubs, Hive, SC, EGY, the Graveyard, the EUB boss
  room and `dumb_wave`.
* 1.1 ms (Jungle Mid), 1.5 ms (City Boss idle; 2.5 ms in combat),
  2.0 ms (EGY run) and 3.4 ms (EUB floor).

In the WorldHost and full-run rooms this is the largest single stage; in City
Boss and both EUB rooms it is larger than the whole export + publication pipeline. Encounter events add spikes: a City Boss stage transition
triggered by credited damage took 43 ms inside a single `_state` call, plus
120 ms of callbacks in that frame.

**4.6 Network + decode** (C++ `poll_once` minus `_state`) is 9–22 ms per second
per client, about half of it character reports (4.4).

**4.7 Frame stability.** With one client every room held 59–60 fps. The
publication tick lands in one frame out of three, so `busy p99` (4–26 ms)
is the frame to watch, not the mean. Under overload Godot runs up to 8 physics
steps in the next frame. That multiplies room-simulation cost exactly when the
frame is already late, which is how the loaded 8-client run collapsed to
10.5 fps instead of degrading gradually.


## 5. Ranked optimizations

The items are ranked by measured cost removed per unit of risk. "Gain" is an
ESTIMATE that names the measured quantity it scales. "C++?" says where the
change belongs. Numbers are from the least-disturbed run (§1).

**Fix first (correctness, not speed):** a per-client encode failure must not
stop the server, and Godot-only properties must not reach the wire.

* In `StarBreakServer::send_world` and `send_message`, call `codec->reset()`
  after a failed encode, so one client's bad CreateWorld does not fail every
  later send.
* Drop or whitelist non-protocol keys (`interactlabel`) before `create` and
  CreateWorld, as `property_changes` already does for modifies.

Where: `starbreak_server.cpp` `send_world` / `send_message`; `retail_game.gd`
`_objects` or the C++ create path. Evidence: §6.1. Risk: low. C++: yes.

| # | What | Where | Measured basis | Expected gain (ESTIMATED) | Risk | C++? |
|---|---|---|---|---|---|---|
| 1 | **Publish each room once, not once per client.** Keep one `previous` per room key. Build and encode the `DeltaBatch` once, append the 3-byte `staterequested` field per client (`broadcast_wire` already does this for EFF), and queue the same bytes to every in-sync client. A client that has just entered diffs against its own `environment` for one tick, then joins the shared stream. | `starbreak_server.cpp` `StarBreakServer::publish_world` (per-client loop) | Eschaton `publish_world`: 5.65 ms (1 client), 18.3 ms (4), 37.7 ms (8), i.e. ≈4.7 ms per client per tick; 47.9 fps with 8 clients (10.5 fps in a run under heavier load) — table G | Publication cost becomes independent of the client count: Eschaton with 8 clients ≈ 38 → ~6 ms per tick (the 1-client cost plus per-client framing/RC4, which are µs) | Low–medium: correct only once every in-sync client has received the same previous Delta; needs care around travel and peers | Yes |
| 2 | **Take static objects out of the per-tick diff.** Scene draws (`retail_scene.gd`, ids 6 000 000+), exported static terrain, Eschaton's static data rows and static-body geometry never change. Send them once in CreateWorld, keep them in a per-room static layer in C++, and stop merging them into `objects` every tick. | `retail_game.gd` `_objects` (scene merge, static-terrain loop, hub fix-ups); `starbreak_server.cpp` `publish_world` | EGY/Graveyard: 1 249 of ~1 306 objects are scene draws; `publish_world` with nothing changed = 5.3 / 3.4 ms; scene merge 0.27–0.34 ms. Eschaton: 248 of 278 objects are static rows; static dup 0.85 ms + hub fix-ups 0.53 ms per tick | EGY/Graveyard `publish_world` 6.7 / 8.3 → ~1 ms per tick per client (fixed cost scaled by 57/1 306 dynamic objects); Eschaton `_objects` −1.4 ms and `publish_world` −~1.8 ms per tick | Medium: hub fix-ups mutate the shared scene dictionaries in place (§6.6); moving-platform colliders must stay dynamic | Yes (static layer in C++, built once from GDScript) |
| 3 | **At most one deep copy per tick.** First, let `requested_objects` share the `environment` copy made on the same tick (both are replaced, never mutated). Then drop the remaining copy by keeping a reference, because `_objects` builds fresh dictionaries every tick. | `starbreak_server.cpp` `publish_world` (`client.environment = objects.duplicate(true)`, `client.requested_objects = objects.duplicate(true)`) | `duplicate(true)` of the room: Eschaton 0.93 ms, EGY 1.54, Graveyard 1.66, EGY run 1.02, Home 0.54 — run twice per client per tick, because a state reply is requested every tick (19–20/s) | Step 1: −1 copy per client per tick (EGY −1.5 ms/tick ≈ −30 ms/s per client). Step 2: −1 more | Step 1: none. Step 2: requires the contract "never mutate a published dictionary" | Yes |
| 4 | **Stop re-sending animation clocks.** ANIMPROPS carries `pos`, which advances every tick, so every animated sprite and Eschaton decoration piece is re-sent 20× per second. Publish it only when `animid`, `time` or `loop` change, or when `pos` drifts from `previous.pos + dt (mod time)` by more than a frame. | `retail_game.gd` `_capture_children` (BpbSprite block) and the Eschaton decor block in `_objects`; or generically in `property_changes` | ANIMPROPS = 97–100 % of Delta bytes in Eschaton, Home, EGY, Graveyard and EGY run (idle), 51–59 % in Hive and SC; Eschaton ≈ 83 ANIMPROPS modifies per tick | Eschaton 35.9 → < 1 KiB/s per client; EGY run 36 → < 1 KiB/s; Hive 55 → ~27 KiB/s. CPU: −~30 µs per avoided modify (§4.1), i.e. ≈ −2.5 ms per tick in Eschaton | Medium: check in the real client that a loop with no resync stays in phase (client world time is the server's credited time, so it should) | Either; the drift rule fits `property_changes` |
| 5 | **Suppress LIFETIME countdowns.** `WorldObject.props.lifetime` is decremented every step (`world_object.gd` ~l. 321) and every change is published, although the client's `NativeObject::update` counts it down itself. Publish only increases and other non-countdown changes. | `starbreak_server.cpp` `property_changes` (or exclude in `_objects`) | LIFETIME = 25–34 % of Delta bytes in City Boss, Jungle Mid, the EUB boss room and `dumb_wave` | −25–34 % bytes in WorldHost and full-run rooms, plus their modify encodes | Low–medium: a server-side lifetime extension must still be sent | Yes |
| 6 | **Make `_state` touch only damage receivers.** It walks every expected object, i.e. everything published; only HP-bearing objects in `record.receivers` matter. Have C++ keep only those in `requested_objects` (this also shrinks #3's second copy). Move `_sync_home`'s `get_character` deep copy and hash to "character revision changed". | `retail_game.gd` `_state`, `_sync_home`; `starbreak_server.cpp` `publish_world` | `_state` 58–456 µs per call idle, up to 909 µs in combat, at 20 Hz per client (EGY 359 µs for 1 311 expected objects); `get_character` 80–180 µs | EGY `_state` ~0.36 → < 0.05 ms per call; Home −~0.15 ms per reply | Low | GDScript now; C++ when `_state` is ported |
| 7 | **Cache per-node export work.** (a) `retail_geometry.capture`: re-partition a collider only when its global transform or disabled flag changes. (b) `_capture_receiver`: cache each receiver's hurtbox shapes instead of `find_children` every tick. | `retail_game.gd` `_capture_children`, `_capture_receiver`; `retail_geometry.gd` `capture` | Home 29 colliders = 0.36–0.59 ms/tick; receivers 19–38 µs each (EGY run: 74 receivers, `_capture_children` 3.1 ms/tick) | Home −0.5 ms/tick; EGY run −~1.5 ms/tick | Low | GDScript (cache); C++ when export is ported |
| 8 | **Make the encoder and differ allocation-free.** Today `property_changes` builds `Variant("xmp")` Strings for every field and calls `String(field).to_upper()` plus `"PROPERTY_" + name` for every changed field; `Layouts::resolve` converts every key to a UTF-8 `std::string`; nested messages are encoded into temporary vectors and copied up each level; message-valued modifies go encode → base64 → decode → copy. Instead, precompute a field table keyed by `StringName`, encode nested messages in place with length back-patching, and pass raw bytes. | `starbreak_server.cpp` `property_changes`; `fullrun_pb.cpp` `Layouts::resolve`, `encode_field`, `encode_into`; `fullrun_wire.cpp` `DeltaBatch::modify` | Whole-world encode: EGY 5.5 ms for 1 311 objects (4.2 µs/object), Eschaton 2.6 ms for 278 (9.4 µs/object); unchanged-diff cost 2.0–5.3 ms in the big rooms | 2–4× on whatever encode/diff remains after #1–#4 (typical for removing per-field allocations; not measured) | Low: pure C++, and the protocol vector tests exist | Yes |
| 9 | **Create rooms off the critical path.** Pre-create the mission rooms at startup (they stay paused), cache `retail_scene.capture` per map, or build in slices over several frames. | `retail_game.gd` `ensure_room`; `retail_scene.gd` `capture` | First entry blocks every room on the server: 0.18–1.08 s warm (EGY 0.98 s, of which 88–128 ms is scene capture), 6–9 s for the first room at a cold start (table H, F) | Removes the 0.2–1.1 s whole-server stall on first entry; pre-creating costs startup time and memory instead | Low (pre-create) / medium (sliced build) | Partly (scene capture → C++) |
| 10 | **Skip unchanged character reports.** Compare each MT128/129/132 payload with the previous one and return early when identical. Save the profile at most every few seconds, and on travel and disconnect. | `starbreak_server.cpp` `message` (types 128/129/132), `poll_once` (`save_profile` once a second); optionally `retail_menu.cpp` (send on change) | A/B: +101 µs per frame of poll (≈6 ms/s per client) and +12.8 KiB/s upload; 1 Hz save spike 1.5–3.0 ms | ≈ −6 ms/s per client and the 1 Hz spike | Low | Yes |
| 11 | **Request state less often** (optional, after #6). The external-world path requests a reply on every publication; the EFF path requests every 6th tick. | `starbreak_server.cpp` `publish_world` | 19–20 MT13 replies/s per client; up to 116 KiB/s upload in City Boss | Halves MT13 decode, `_state` and upload | Medium: credited hits arrive up to +50 ms later | Yes |
| 12 | **Don't encode CreateWorld twice.** `_travel` encodes the whole document in GDScript (`probe`) only to check for errors, then C++ encodes it again. | `retail_game.gd` `_travel` | Whole-world encode ≈ 5.5 ms for EGY | −5 ms per EGY/Graveyard entry | Low | — |
| 13 | **Use real LZ4 for CreateWorld.** `compress_world` writes a literal-only LZ4 block, so MT10 is 0.4 % larger than raw. | `starbreak_protocol.cpp` `compress_world` | CreateWorld raw → zlib-1: EGY 143 015 → 12 259 B (11.7×), Graveyard 11.7×, Eschaton 6.3×, others 2–4× (table F2) | ~10× smaller EGY/Graveyard loads (zlib ratio as proxy for LZ4) | Low: the client already decompresses LZ4 | Yes |

**Not in the pipeline but the biggest remaining stage for WorldHost and
full-run rooms:** encounter scripts. They cost 1.5–3.4 ms per frame, and a
City Boss stage transition took 43 ms in one `_state` call. They should be
profiled per adapter (Godot profiler) before porting to C++; this tool cannot
see inside them.

**Combined effect (ESTIMATED).** #1–#4 together leave publication at roughly
the cost of one client's changed objects. That is Eschaton ≈ 1–2 ms per tick
and EGY/Graveyard ≈ 1 ms per tick, whatever the client count, versus 5.7–8.3 ms
per client today. #4 and #5 cut idle bandwidth in every measured room to
< 5 KiB/s, except where `move_to` is real motion (Hive, SC, Jungle Mid, City Boss).

## 6. Correctness issues and risks spotted

1. **A late joiner in `dumb_wave` stops the server (MEASURED, reproducible).**
   One client enters `dumb_wave` and a second joins 30 s later:

   ```
   RETAIL_WORLD_ERROR Properties: unknown field interactlabel
   STARBREAK_DISCONNECT 3 Could not encode native world: Properties: unknown field interactlabel phase=1
   STARBREAK_DISCONNECT 2 Properties: unknown field interactlabel phase=3
   StarBreak server stopped: Properties: unknown field interactlabel
   ```

   During the wave an object's props gain `interactlabel`, a Godot-only key
   (`world_object.gd` reads it for its prompt). `property_changes` silently
   skips keys the layout does not know, so the client already in the room
   never notices. CreateWorld, however, encodes the full props and fails.
   `send_world` never resets the shared `codec` after that failure, so the
   next `send_message` to the first client fails with the same error. That
   path sets `last_error`, and `starbreak_host.gd` stops the server. The same
   would happen for a `batch.create` of such an object (code reading, not
   measured).
   Reproduce: `research/tools/perf/results-2026-11-09/late_join_check.py`
   (log next to it). The bench's whole-world encode of `dumb_wave` shows the
   same error; no other measured room has it. Fix: see the top of §5.
2. **MT13 (state reply) size depends entirely on the compatibility module's
   filter.** `retail_menu.cpp write_state` keeps only objects with
   `hitpoints >= 0`, because "native messages have a 16-bit payload length".

   | Room | Unfiltered reply (MEASURED, server codec) | Share of 65 535 |
   |---|---|---|
   | EGY, Graveyard | 142 KB | 2.2× over |
   | Home | 39 KB | 60 % |
   | Eschaton | 34 KB | 51 % |

   Filtered, the largest reply measured was 6.0 KB (City Boss, 9.2 %). Rows
   average ≈ 82 B, so the limit is ≈ 790 HP-bearing objects. Anything that
   disables the hook (`BARSTEAK_SKIP_HOOKS` containing `writestate`, or a
   client without the module) breaks state replies in EGY and the Graveyard.
3. **CreateWorld for EGY and the Graveyard is 143 KB** (MT10 on the wire) and
   not compressed at all (literal-only LZ4). Real-client captures of GY/EGY
   exist (`NATIVE_CLIENT_STATUS_2026-11-09.md`), so the 16-bit limit does not
   apply to this server→client message. It is still the largest message by
   ~40× (§5 #13).
4. **A first entry into a room freezes every room on the server** for
   0.18–1.08 s (warm). The next frame's delta is capped (observed
   118–148 ms), so everyone else's world time silently loses up to ~0.9 s.
   Credit stays consistent between server and clients, so nothing desyncs;
   it is a visible hitch.
5. **Overload collapses rather than degrades** (the 8-client case is fixed in §9; the mechanism remains). Under heavier background
   load, 8 clients in Eschaton dropped to 10.5 fps: physics catch-up (up to
   8 steps per frame) multiplied the per-frame cost. Publication fell to
   10.5 Hz with ~92 ms of credit per Delta. Output queues stayed empty
   throughout, so this is CPU, not bandwidth.
6. **Shared, mutated scene dictionaries.** `_objects` merges `record.scene`
   by reference, and the Eschaton/Home branch then sets `invulnerable` /
   `removetype` and erases HP fields *in place*. This is idempotent today,
   but it will break any caching (§5 #2) that assumes the scene layer is
   read-only.
7. **The publication rate jitters between 15 and 20 Hz.** `_process`
   publishes when `_clock >= 0.05`, and three 1/60 s deltas sum to just
   under or just over 0.05. Intervals are therefore 3 or 4 frames (City Boss
   best run: 289 intervals of 3 frames and 190 of 4; 17.1 Hz). Credit sums
   stay correct (998–1 001 ms/s everywhere), so this is update cadence only.
   Fix: accumulate integer microseconds, or compare with a small epsilon.
8. **Encounter logic runs inside network dispatch.** Damage credited in
   `_state` calls `on_damage` → mission code. One City Boss stage transition
   took 43 ms inside a single `_state` call, so a per-message budget in
   `poll_once` would not bound it.
9. **The profile is rewritten every second while playing** (fixed in §9: unchanged reports are now ignored). Character
   reports arrive ~8 times a second and each marks the profile dirty, so
   `save_profile` writes the file once a second for the whole session (main
   thread, 1.5–3 ms).
10. **The idle full-run boss room exposes no damageable object** until the
    encounter is activated: `--combat` reported 0 damage in
    `eub_run@boss@default`. Its numbers describe the pre-fight state.

## 7. Limitations (what these numbers do not cover)

* **Shared, noisy machine.** Other sessions ran Godot servers and original
  clients throughout (1-minute load average 2.8–9.3). The same configuration
  measured up to 1.8× apart, uniformly across stages. Table A/A2/B/F use the
  least-disturbed of two runs per room. The fine split (C), the combat runs
  (D) and the combat half of A2 have one run each, from the busier first
  pass: use their proportions, not their absolutes. Main-thread CPU from
  `ps -M` matched the wall-clock busy fraction within a few percent (e.g.
  Home 17.5 % vs 18.2 %), so preemption did not inflate the wall-clock
  numbers.
* **Native library changed mid-battery.** Another session rebuilt
  `libbarsteak.macos.template_debug` at 10:24, so runs started after that
  time use it: the 4-client City/Hive loads, the tour, the repeat pass, the
  extra rooms, the A/B and the second 4/8-client Eschaton runs. Its
  `publish_world` / `property_changes` source is identical; `save_profile`
  switched to the compact writer. Later rebuilds (10:40, player chat) are not
  measured.
* **No breakdown inside C++ functions.** The library was not rebuilt with
  timers. The split of `publish_world` into fixed diff/copy versus encoding
  is ESTIMATED from the `/perfbench` differences (unchanged publish, one deep
  copy, whole-world encode).
* **Synthetic client.** The Python client never moves or shoots. Native
  player shots are simulated in the real client anyway, so they cost the
  server nothing beyond the MT13 HP reports, which `--combat` emulates. Its
  MT13 rows are the server's own props of HP-bearing objects, so their sizes
  approximate the real client's to within its extra fields.
* **Room simulation is a residual**: idle callbacks minus poll and
  publication, plus physics callbacks. The physics server's own step appears
  only in Godot's TIME_PHYSICS_PROCESS monitor, which reports the per-second
  maximum (kept in the raw data).
* **Not measured:** the Godot (non-native) web/desktop clients, the EFF native
  endpoint (`step_room`), more than 8 clients, rooms other than those listed,
  and memory.

## 8. Reproduce

`BARSTEAK_PERF_GAME=<folder>` points every tool at another project folder,
e.g. an overlay (symlinks to `game/*`, its own `bin/` with a staged library,
and an APFS clone of `.godot`), so a new library can be measured before it
replaces `game/bin`. `shared_stream_check.py <room> <delay> <after> [--combat]`
checks that a late joiner's world matches the first client's.

All tools are new files; nothing shared is modified. Run them from the
repository root.

```bash
# one room, 6 s warm-up + 20 s window; add --fine, --combat, --clients N, --no-char-reports
python3 research/tools/perf/starbreak_perf_client.py --room hive --out-dir /tmp/perf
```

```bash
# the whole battery (10 rooms × idle / fine / combat)
research/tools/perf/run_battery.sh /tmp/perf
```

```bash
# first-entry hitches: one client tours the rooms while another stays in Eschaton
python3 research/tools/perf/starbreak_perf_client.py --tour eschaton,hive,sc,city_boss,eub_run@boss@default,home,egy,jungle_mid --clients 2 --out-dir /tmp/perf/tour
```

```bash
# the tables in this report
python3 research/tools/perf/perf_report_tables.py /tmp/perf
```

* `perf_main.gd` / `perf_host.gd` / `perf_game.gd` / `perf_game_fine.gd`: the
  instrumented server.
* `starbreak_perf_client.py`: the protocol client and summariser. Since
  12:00, `perf_game.gd` only wraps the base functions (`super`) and adds
  timers, so it keeps working while `retail_game.gd` changes; its per-section
  `_objects` columns are 0. Only `--fine` still runs a copy
  (`_capture_children` in `perf_game_fine.gd`) and refuses to run when the
  base changed; re-sync it and update the snapshot with `--write-snapshot`.
* `results-2026-11-09/`: this report's raw summaries (`results.jsonl`, one
  line per run), the tour, the character-report A/B, the generated
  `tables.md`, and the `dumb_wave` late-join reproduction.

## 9. Implemented the same day (12:00) and measured again

All changes are in `native/src/starbreak_server.cpp` / `.h`. The macOS debug
library was rebuilt and moved into `game/bin` (11:58); the Windows, web and
release libraries were **not** rebuilt. No GDScript was changed for this.

| §5 item | Change | Where |
|---|---|---|
| #1 | One diff and one encoded Delta per room per publication, shared by every client that received the room's previous one. A client that has just entered gets its own diff once (from its CreateWorld), then joins. `staterequested` is appended per client as 3 bytes. Streams of rooms and instances nobody is in are freed. | `publish_world`, `encode_world_delta`, `RoomStream`, `Client::shared_stream` |
| #3 | No deep copies: the room, `environment` and `requested_objects` keep references to the published dictionaries (contract: `retail_game` never mutates a published dictionary — true today; see §6.6). | `publish_world`, `enter_world` |
| #2 (part) | A dictionary published again unchanged (scene draws, scene layers) is skipped without comparing its fields (`is_same`). Eschaton's static data rows are still duplicated every tick in GDScript, so they are still compared; caching them needs the Eschaton decor block to copy before it writes `vid`/`animprops`. | `property_changes` |
| #8 (part) | Field metadata (SharedProperty number, layout kind) is resolved once per field name instead of upper-casing, concatenating and UTF-8-converting every changed field every tick. | `field_table`, `field_info` |
| #4, #5 | ANIMPROPS is sent only when the animation, its duration or its looping changes, or a one-shot animation restarts; LIFETIME is not re-sent while it counts down (as retail and the native EFF path do). `BARSTEAK_RESEND_CLOCKS=1` restores the old behaviour without a rebuild. | `client_clock_advance` |
| #10 | A byte-identical repeat of the last processed MT128 / MT129 / per-slot MT132 report is ignored, so the profile is saved only when something changed. The caches are cleared on travel, `set_character`, `modify_inventory` and the MT131 sync. | `message`, `forget_reports` |
| backstop | Keys without a Properties field are dropped from creates and CreateWorld rows (logged once: `STARBREAK_DROPPED_PROPERTY <name>`), so a Godot-only key can no longer make a room unloadable. The other session's codec reset and `interactlabel` strip stay as they were. | `protocol_props`, `encode_world_delta`, `enter_world` |

**A/B (MEASURED).** The same `retail_game.gd`, the library swapped only. The
pairs ran back to back on the same machine; the "final" column is the build
that is now in `game/bin`. Publication tick = one `retail_game._process`
publication. `publish_world` here = the tick minus `_objects` (C++
publication plus ~0.1–0.3 ms of GDScript bookkeeping).

| Room / clients | fps old → new | frames > 20 ms | pub tick ms old → new (final) | `publish_world` ms old → new (final) | poll µs/frame | busy ms/frame old → new (final) | KiB/s old → final |
|---|---|---|---|---|---|---|---|
| Eschaton, 1 | 59.9 → 60.0 | 2 → 0 | 7.16 → 4.50 (4.42) | 5.11 → 2.52 (2.15) | 246 → 111 | 3.00 → 1.96 (1.88) | 36.7 → 0.3 |
| EGY, 1 | 60.0 → 59.9 | 0 → 3 | 7.33 → 1.48 (1.66) | 6.35 → 0.54 (0.46) | 270 → 235 | 3.09 → 1.11 (1.25) | 13.4 → 0.5 |
| Graveyard, 1 | 60.0 → 60.0 | 1 → 0 | 7.32 → 1.41 | 6.35 → 0.50 | 289 → 215 | 3.10 → 1.08 | 10.9 → – |
| City Boss combat, 1 | 59.4 → 59.5 | 4 → 3 | 1.51 → 0.93 (0.87) | 1.04 → 0.49 (0.45) | 333 → 227 | 2.08 → 1.78 (1.59) | 8.2 → 6.4 |
| Eschaton, 4 | 59.9 → 60.0 | 4 → 0 | 19.6 → 4.85 | 17.7 → 2.74 | 497 → 237 | 7.26 → 2.16 | – |
| **Eschaton, 8** | **47.9 → 60.0** | **424 → 4** | **37.0 → 5.34 (6.43)** | **35.1 → 3.28 (3.59)** | 1 033 → 445 | 13.9 → 2.66 (3.14) | 29.5 → 0.3 |
| Hive combat, 4 | 60.0 → 60.0 | 1 → 0 | 8.23 → 2.26 | 7.05 → 1.16 | 562 → 280 | 4.10 → 1.85 | – |

Final build, combat rooms (MEASURED, 1 client; "before" from table D, which
used the morning's `retail_game.gd`): Hive 53.8 → 31.6 KiB/s, Jungle Mid
27.9 → 22.0 KiB/s. Damage is still credited and enemies still die (106 400 /
29 828 / 127 300 HP credited in Hive / City Boss / Jungle Mid, 4–20
destroys/s).

`publish_world` with nothing changed (`/perfbench`): Eschaton 2 017 → 42 µs,
EGY 3 064 → 167 µs, City Boss 417 → 16 µs.

**Correctness checks (MEASURED, all passed).**
* `research/tools/starbreak_server_verify.py` 42/42 and
  `starbreak_journey_verify.py` 24/24 (two clients). Both ran against an
  overlay project using the staged library, before the swap.
* `research/tools/perf/shared_stream_check.py`: a second client joins 5 s
  after the first, under `--combat`. At the last Delta both received, their
  object tables (ids, HP, max HP, position, vid) are identical in Eschaton
  (278 objects), Hive (182), EGY (1 321), City Boss (94) and Jungle Mid (184).
* Real client after the swap: `Verify Original Client.command portals`
  14/14 and `hub` 4/4. The hub captures show the animated pieces still
  changing from frame to frame (portal 6–26 %, statue area 38–84 % of
  sampled pixels vs the first frame). That is consistent with animations
  running without ANIMPROPS re-sends, but it is not a frame-exact comparison
  with the old behaviour.

**Still open from §5:**
* #2: cache the static rows in `_objects`, with the decor copy-on-write
  caveat above. This is what is left of Eschaton's ~2 ms per tick.
* #6: `_state` should walk only damage receivers.
* #7: cache collider and receiver export work.
* #9: create rooms off the critical path.
* #11–#13, and the encoder half of #8.
* Rebuild the Windows, web and release libraries.

## 10. Many-client load test for hosting (14:20, MEASURED)

Question (USER, 2026-11-09): can the Oracle Always Free server (now 2 Ampere
A1 OCPUs, 12 GB) host 40 players? Tool: `research/tools/perf/load_test.py`
(new): one instrumented server (`perf_main.gd`) plus synthetic clients
(`starbreak_perf_client.Client`, sends serialised) in 5 worker processes, so
the Python side stayed under 0.13 of a core per worker. Parties of 4 `/map`
to their own room and report combat (1 % of max HP per state reply per room,
split over the party). Each scenario started only once the 1-minute load
average was below 4.5; 8 s warm-up, 20 s window. Raw rows:
`research/tools/perf/results-2026-11-09/load_test.jsonl`.

**Hard limits found.** `StarBreakServer::start` refuses `max_clients` above
20 (`starbreak_server.cpp:247`): 40 players need at least two server
processes, and players in different processes never share a room. One
process uses one core: process CPU equalled main-thread CPU in every run.
Profiles are saved only with `--max-clients=1` (`starbreak_server.cpp:246`).

| scenario (4 players per room) | players | main-thread CPU (M3 cores) | busy ms/s | fps | RSS GB |
|---|---|---|---|---|---|
| hive | 4 | 0.28 | 391 | 58.4 | 0.70 |
| egy_run (entry) | 4 | 0.46 | 359 | 49.1 | 0.62 |
| city_boss | 4 | 0.16 | 145 | 60.0 | 0.38 |
| jungle_mid | 4 | 0.13 | 171 | 59.0 | 0.70 |
| egy | 4 | 0.22 | 203 | 58.9 | 0.30 |
| hive + egy_run + city_boss | 12 | 0.80 | 752 | 40.4 | 0.90 |
| + jungle_mid | 16 | 0.81 | 693 | 35.0 | 1.02 |
| + egy | 20 | 0.89 | 790 | 28.6 | 1.49 |
| 10 rooms × 2 players | 20 | 0.97 | 916 | 6.4 (world at 83 % speed) | 1.59 |
| Eschaton, 20 idle | 20 | 0.29 | 285 | 59.8 | 0.78 |

Busy is wall time and includes preemption on the shared machine; the CPU
column is the sizing number. Bandwidth stays small: 14–147 KiB/s down per
party of 4 in combat, 5.5 KiB/s for 20 idle in Eschaton.

**Oracle (ESTIMATED).** An A1 (Ampere Altra) core is taken as ~2.5× slower
per thread than an M3 P-core (published Geekbench single-core scores; not
measured on A1). Then one party of 4 needs ~0.35 (city_boss, jungle_mid) to
~1.15 (egy_run) of an A1 core, and 20 idle hub players ~0.7. One process on
A1 holds about one party in a mission plus hub players; the 2-OCPU free tier
runs two processes, ~8 players in missions at once. 40 players all in
missions would need roughly ten A1 cores and at least two processes. The
E2.1.Micro (1 GB) is below one process's RSS.
