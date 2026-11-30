# Server lag outside the room code: process, engine, OS, network (2026-11-14)

USER-REQUESTED 2026-11-14 (relayed by the main session): "as many real ways
to reduce lag" on the live multiplayer server. This pass covers everything
except room builds, per-room frame cost and room processes
(`SERVER_FRAME_PERF.md`, `ROOM_PROCESSES_DESIGN.md`, session server-lag).
Nothing here is committed or deployed.

## Live measurements (Oracle, read-only, 21:15-22:00 UTC, 6-7 players)

| what | measured | meaning |
|---|---|---|
| main thread | on CPU 100 % of 10 s, **0** sleep calls; 99.4 % of the process's samples | saturated: frames take longer than 16.7 ms |
| run-queue wait (main thread, schedstat) | 4.5 ms in 10 s (0.045 %) | other processes do not starve it |
| perf, main process, 20 s | godot (stripped) 74 %, **libc 19 %** (malloc/free internals), libbarsteak 4.6 %, kernel 2 % | syscalls (network, logs) are small; the allocator is not |
| syscalls in 10 s | poll 2142, sendto 2055, recvfrom 768, write 27, openat 27 | stdout ~3 writes/s |
| CPU / VM | AMD EPYC 9J14, 4 cores x 2 SMT = 8 vCPU; steal 0; no cpufreq governor (VM) | |
| main thread placement (100 samples, 10 s) | on all 8 vCPUs; its SMT sibling busy 16 % on average, > 50 % in 11 samples | possible small gain from pinning (not measured) |
| RSS | 2.2 GB at 40 min, 2,868,564 kB at 2 h 19 min, **2,868,620 kB at 2 h 58 min** (316 room builds) | plateau, not a leak |
| zombies | 4-6 `[godot] <defunct>`, children of the main server and of a Singleplayer server, up to 40 min old | prefetch workers never reaped (below) |
| 2048 connections | all six from 127.0.0.1 (the bridge): every player on was a web player; 5.4 KB waiting unread in two sockets | the bridge is on every player's path |
| journal | 1,211 lines / 10 min; `RETAIL_IP_LIMIT` 899 in 24 h, all one network (68.39.x), **0 in the last hour** | |
| profiles | 168 files, p50 1.1 KB, max 1.9 KB | per-second saves are cheap |

"11,207" in the refusal lines is the two client ids already playing, not an
address.

## Findings, ranked by gain

### 1. The web bridge held every frame 0-7 ms each way (FIXED)

Cause: `web_bridge.gd` never set a frame rate, so headless Godot slept its
default `low_processor_usage_mode_sleep_usec` (6900 us) after each frame, and
relays what arrived only once a frame, both browser -> server and server ->
browser.

Evidence (`bridge_latency.py`, scratch: real server + real bridge, one client
on the server itself and synthetic browsers through the bridge; each Delta the
server sends once to everyone is matched by its bytes; 40 s windows):

| bridge sleep | Delta behind the direct client p50 / p90 / p99 | bridge CPU (2 browsers) |
|---|---|---|
| 6900 us (before) | 3.6 / 6.7 / 7.8 ms; 4.2 / 7.2 / 26.9 ms | 1.5 %, 2.6 % |
| 1000 us (now) | 0.8 / 1.4 / 3.5 ms; 0.7 / 1.35 / 10.3 ms | 4.3 %, 4.7 % |

Gain: ~3 ms median, ~5.5 ms p90 per direction for every web player (the
browser -> server direction goes through the same loop; not separately
measured). Cost: the bridge runs more frames; live it used 3.1 % of one vCPU
at nice 5 and should stay well under one spare vCPU (not measured live).
`BARSTEAK_BRIDGE_SLEEP_US=6900` restores the old pacing.

### 2. Zombie workers (FIXED)

Cause: a run's prefetch worker (`generated_run.gd` `_start_prefetch`, run
with `nice`) exits once its recipes are written; Godot reaps a child only when
`OS.is_process_running` is asked (a `waitpid`), which happened only when the
run was freed. With runs kept for the server's life (server-lag's
`keep_runs`), a zombie would have lived as long. Singleplayer servers run the
same code (the zombie under 130502), and the bridge asked about its ended
Singleplayer servers only when starting the next one.

Fix: `generated_run.gd` keeps the workers' pids and reaps finished ones every
5 s (one SceneTree timer while any are listed); `web_bridge.gd` does the same
for its Singleplayer servers every 5 s.

Evidence: scratch Godot test, 3 short children: without the reaper 3 `Z`
after 3.5 s, with it none. Real server (`zombie_check.py`, prefetch on, a
client into `egy_run@boss` and `est_run@boss`): worker states
`RNs -> ZN -> gone`, 0 zombies, 0 script errors. Bridge Singleplayer path
(`single_check.py`): a browser on `/single` plays, leaves, no child left.
Gain: no CPU; process-table hygiene only.

### 3. glibc malloc is 19 % of the main thread (SWITCH ADDED, OFF: needs a Linux measurement)

The hot libc addresses (0xab4fe-0xabf5b, 0xa9cc6-0xa9d21) all lie between
`__default_morecore` and `__libc_malloc`: malloc.c internals (`_int_malloc`,
`_int_free`). Godot's Variant/Dictionary churn allocates constantly. A
drop-in allocator (`libjemalloc2` 5.3.0 or `libmimalloc2.0` 2.1.2, both in
the VM's Ubuntu repositories, neither installed) through
`Environment=LD_PRELOAD=...` in `barsteak.service` usually cuts allocator time
substantially. INFERRED gain: a few to ~10 % of the main thread; RSS may
change either way. Not measurable on macOS (different allocator) and this
session may not run load on the production VM. To measure: on the VM (or any
x86_64 Ubuntu 24.04), the load driver below at nice 10 against a server on a
spare port, with and without `LD_PRELOAD`, comparing `SERVER_PERF busy_ms`.

The switch (main session's call, 2026-11-14: decide without the user): write
`jemalloc` (or `mimalloc`) into the git-ignored `builds/oracle/malloc`, or
deploy with `BARSTEAK_MALLOC=jemalloc`. `deploy.sh` then installs the package
on the VM and writes `LD_PRELOAD=<its .so>` to `/etc/barsteak-malloc.env`,
which only `barsteak.service` reads (and the processes it starts inherit).
Without the switch the file is removed: glibc, as today. A missing package
falls back to glibc with a line in the deploy output. Judge it by the live
`SERVER_PERF busy_ms` at similar player counts before and after; undo by
emptying the switch and deploying again.

### 4. Godot release export template instead of the editor binary (NOT CHANGED: ~6 %, at the noise floor)

The live server runs the official 4.7.1 editor binary. A/B on this Mac
(`load_ab.py`: the real server scene, 9 synthetic players with combat replies,
3 Eschaton, 2 EGY boss, 2 EST boss, 1 SC boss, 1 ETL boss; SERVER_PERF every
10 s; 3 alternating rounds each, same scripts):

| | busy ms/frame (3 rounds) | fps | process CPU |
|---|---|---|---|
| editor binary + template_debug library | 16.3, 15.0, 16.9 (mean 16.1) | 52.7, 55.2, 53.0 | 85-91 % |
| release template + template_release library | 15.6, 14.8, 14.8 (mean 15.1) | 51.8, 53.7, 55.5 | 78-84 % |

(A first editor round at 29.6 ms ran while the Mac was busy and is left out.)
The official templates are hardened: they refuse `--path`, a scene argument
and a project.godot in the working directory, so they need a pack whose main
scene is the server; a pack holding only `project.binary` plus the
`.godot/` indexes, with the binary in `game/`, would read everything else
from the folder (designed, not run). They also buffer stdout into a pipe
unless `application/run/flush_stdout_on_print` is on (MEASURED: no output at
all), and the prefetch workers spawned with `--path` would need the editor
binary. Not worth that change for ~6 %.

### 5. Refused connects (no change: below measurement noise)

The refusal path is all C++ (`accept_clients`, `admit`; `retail_game.gd`
does not listen to `client_left`). `churn.py` (scratch): 25 refused connects
a second for 20 s, and 25 empty connects a second, against an idle baseline,
twice: the differences were -0.35 / +0.39 ms (refused) and -0.67 / -0.59 ms
(empty) of main-thread CPU per connect, i.e. inside the baseline's own
+-0.45 s per 20 s noise. Live peak was ~54 refusals a minute (< 1/s), so at
most ~0.04 % of the main thread. The web client reconnects by itself about
a second after any refusal (item-loss session's note); a backoff would only
shorten the journal. Not done.

### 6. Logging (no change: negligible)

A typical `print` costs 4.7-4.8 us into a pipe, the per-minute
`STARBREAK_SERVER_STATUS` JSON 35-39 us (scratch `printcost.gd`). Live ~2
lines/s: ~10 us a second, 0.001 % of the main thread. journald: 250 MB on
disk, default limits, no drops seen.

### 7. Memory growth (no leak found)

Live RSS rose in the first two hours, then stayed at 2.87 GB for 40 min and
~70 room builds. `mem_churn.py` (scratch: the real server scene under a probe
printing Godot's monitors every 10 s, 4 players travelling between Eschaton
and six boss rooms, `BARSTEAK_KEEP_RUNS=0` as live now, 11.5 min, 20 builds):
static memory 1,065-1,085 MB with 6-7 rooms open, 883-908 MB with 2-4;
objects 378-384 k; orphan nodes <= 5; resources 204 throughout. The growth
is first use of each map (kernels, recipes, caches). server-lag's
`keep_runs` adds up to ~0.8 GB by design.

### 8. Process priority, isolation, engine settings, OS (no change needed)

- Starvation: none (run-queue wait 0.045 %). The bridge and web services run
  at nice 5, Singleplayer servers inherit it, prefetch workers nice +10.
- Pinning: the main thread moves across all 8 vCPUs and its SMT sibling is
  busy 16 % of the time; pinning it (and keeping its sibling free) might gain
  a few % (cache warmth, no SMT sharing). Not done: `CPUAffinity=` on
  `barsteak.service` would also pin its prefetch workers onto the same core,
  and it can only be measured on the VM.
- Engine: `--headless` already uses the dummy audio and rendering drivers,
  rooms' SubViewports are `UPDATE_DISABLED`. The physics engine's own step is
  0.20-0.54 ms a frame (SERVER_PERF `engine`, load A/B above): a separate
  physics thread would gain little and restrict physics queries to physics
  callbacks. `Engine.max_fps` 60 does not matter while frames are over
  16.7 ms. Fewer `physics_ticks_per_second` or `max_physics_steps_per_frame`
  would change how Godot enemies move: not "safe".
- OS: BBR on, steal 0, socket buffers 4 MB max, somaxconn 4096; no
  cgroup throttling (`nr_periods 0`).

### 9. Bridge TCP_NODELAY (CHANGED, gain not measurable here)

The game server sets `TCP_NODELAY` on its sockets; the bridge set it on
neither of its own (Caddy's, and its connection to 2048). With Nagle on, a
second small frame written before the first is acknowledged waits for the
ACK, which Linux can delay (INFERRED). On this Mac the Delta hop was the same
with it on or off (p50 3.1 / 2.7 ms on, 5.0 / 3.4 ms off; ~25 samples a run).
Set anyway, as the server does; `BARSTEAK_BRIDGE_NODELAY=0` turns it off.

### 10. NET_SMOOTHNESS.md open gaps

- #4 (kit reports only on change) shipped: live `character_reports` per
  client are ~1.9-3.2 a second (six reports per 2 s safety net), against ~60
  a second before.
- #5 (contact damage decided by the server) was done for EGY/SC/Hive
  (NET_SMOOTHNESS.md section 9). #1 (room builds) is server-lag's. #6 left as
  is by design.

## Changes

- `game/server/web_bridge.gd`: `BRIDGE_SLEEP_US` 1000 in `_ready`
  (`BARSTEAK_BRIDGE_SLEEP_US`); `no_delay` on the accepted Caddy stream and
  both game-server connections (`BARSTEAK_BRIDGE_NODELAY=0` off); ended
  Singleplayer servers reaped every 5 s in `_process`.
- `game/scripts/world/generated_run.gd`: `_reap_later` / `_reap_children`
  after `_start_prefetch`.
- `research/tools/oracle/deploy.sh` + `barsteak.service`: the allocator
  switch (section 3), off unless `builds/oracle/malloc` says otherwise.
- No native code. No CPU pinning (room hosts need the free cores).

## Checks (this Mac, the checkout)

Boot (`--port=0 --max-clients=4 --map=eschaton --duration=8`): READY / STOP,
0 script errors. `ip_limit_wire_check` PASS (17 checks, real bridge),
`set_name_persist_wire_check` PASS, `web_real_name_wire_check` PASS,
`singleplayer_quick_wire_check` PASS; `zombie_check.py` PASS,
`single_check.py` PASS. `deploy.sh`: `bash -n`; the allocator block run
under `set -euo pipefail` with stubbed `dpkg`/`sudo` for no switch, jemalloc,
a missing package and a bad value (env file only for jemalloc). Not run: a real StarBreak client or browser through
Caddy; the bridge's CPU on the VM at 1 ms.

## Tools

`research/tools/perf/runtime_lag/` (measurement only; each takes
`ROOT OUT PORT ...`, see its docstring): `load_ab.py` (9-player load,
SERVER_PERF summary; `MODE release` needs `REL`), `churn.py`,
`bridge_latency.py` (`BARSTEAK_BRIDGE_SLEEP_US` / `BARSTEAK_BRIDGE_NODELAY`
for the A/B), `single_check.py`, `zombie_check.py`, `mem_churn.py` +
`mem_probe.gd`.
