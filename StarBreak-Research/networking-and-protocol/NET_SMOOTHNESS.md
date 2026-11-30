# Network smoothness: live StarBreak vs our server (2026-11-10)

USER-REQUESTED 2026-11-10: "investigate how to make the experiene as smooth as
possible. Real stabrreak is quite smooth even with bad connection. All it
needs is a stable connection".

Tags: **MEASURED** (from data), **DECOMPILED/DISASSEMBLED** (Mac client
1.14.6, read-only `otool -tV` of the installed Steam binary; the binary keeps
C++ symbols), **INFERRED** (reasoned, not observed).

## Short answer

A stable high ping is **not** what makes ours less smooth. Through the
original client's own playback rules, our main-world stream plays without a
single stalled frame at up to 300 ms round trip with ±40 ms jitter (MEASURED,
synthetic client, table 3). What breaks smoothness on our server is the
**server itself stopping**: building a room runs on the one main thread, and
every room on the server stands still for the build. A first entry into an SC
run floor stopped every player for 5.8–6.9 s, EGY boss 1.6–1.8 s, EFF boss
1.6 s (MEASURED on a loaded M3). The original client then

1. holds every server object still (it never plays past the newest update),
2. after ~1.2 s also stops the player's **own** character: the client's time
   reserve runs dry (`Time reserve exhausted: skipping update`, DECOMPILED), and
3. keeps a larger server-time buffer (up to 250 ms instead of 150) **for the
   rest of the session**: the client raises it and never lowers it.

The live servers never stop (MEASURED: 13 captures, server time 1.001× wall),
so the live client's rules never bite there. Second: our frames were 67 ms
(15–16.6/s) on Oracle where live sends one every 50 ms, and our server clock
ran 0.4 % fast. Both are fixed; the room-build stalls are reduced (hubs are no
longer rebuilt, the module keeps the player moving and brings the buffer back
down, and a run's room recipes are now generated in a separate process, SC boss
entry 3.7 → 2.6 s), but the AI kernel's work on run floors still stops the server.

## 1. How the live game splits the work

### 1.1 What the client does (DISASSEMBLED, Mac 1.14.6)

| function | address | what it does |
|---|---|---|
| `WorldClient::handleServerDelta` | 0x1000f4aa0 | `deltaUtil::decode`, `World::addDelta`, then answers **every** Delta with MessageType 13: a `ServerDeltaAck` holding the client's `WorldState` if the Delta asked (`staterequested`), an empty 13 otherwise |
| `WorldClient::setInput` / `updateInput` | 0x1000f52c0 / 0x1000f5340 | on an input change: `ClientWorld::addPlayerInput` (applied locally at once) and MessageType 14 `PlayerInput` |
| `WorldClient::doTimePasses` | 0x1000f53f0 | per frame: elapsed real time (under 10 ms: `usleep` and wait), split into `(elapsed+39)/40` steps; each step goes through `ClientWorld::addTimePasses` and, only if that accepts it, is sent as MessageType 15 `TimePasses`. A refused step ends the loop: the rest of that frame's time is dropped |
| `ClientWorld::addTimePasses` | 0x100015a30 | see 1.2 |
| `ClientWorld::doThrottledUpdate` | 0x100016e50 | plays a sub-world at 0.8/0.9/1.0/1.1/1.3/1.5/1.7× by `lead − dt − target` (≤−101 / ≤−51 / … / ≥51 / ≥401 / ≥1001 / ≥5001), never past its newest update |
| `ClientWorld` ctor | 0x10001435b | reserve +0x510 = 1000, target +0x514 = 150, +0x518 = 1000 |
| `NetworkUtil::setSocketTCPNoDelay` | 0x100009d40 | exists, **never called**: the client's socket keeps Nagle on (live and ours alike) |

So the client predicts its own movement, shots and hits on enemies, sends its
inputs when they change and every local step (≤ 40 ms) as TimePasses, and
acks every Delta. It sends world state only when asked.

### 1.2 The client's server-time rules (DECOMPILED `addTimePasses`)

Per local step of `dt` ms (10–40), with `L` = newest server time received −
server time shown, `R` = reserve (+0x510), `T` = target (+0x514):

- `dt > L + R`: **"Time reserve exhausted: skipping update"** — the step is
  refused, the player's own world does not move either.
- `L < dt` (server time ran out): `R -= dt − L`, `T = min(T + 1, 250)`.
- `L > T`: `R = min(R + dt/2, 1000)`.
- then `ClientWorld::internalUpdate(dt)` advances the own world by `dt` and
  each server sub-world by the throttle (1.1).

`T` is never lowered by the client. On a server that keeps time, `L` hovers
around `T`, `R` stays full, and nothing visible happens.

### 1.3 What the live server sends (MEASURED, 6 live lobby + 7 live elite captures)

Full tables: side-session notes `live-cadence.md`; scripts in this session's
scratchpad `live_cadence/` (a reader for `SBKEY001` captures).

- **One main-world frame every 50 ms**: 19.6/s, dt 50 (64 %) or 51–55 (29 %),
  sum of dt ÷ wall 1.001. One dt-bearing message per frame (kind 37 when it
  holds only move-tos), plus 0–n kind-12 event messages without dt.
- Arrivals are **not** even: 18 % of frames are handled together with the
  previous one, gaps p50/p90/p99 58/79/134 ms, one-way lateness p50/p90/p99
  36/73/144 ms. The client's 150 ms buffer absorbs it: live arrivals through
  the decoded throttle stall < 0.2 % of frames, final target 150–199 ms
  (INFERRED from the model with MEASURED arrivals).
- **`staterequested` never set** (0 of ~222,000 Deltas). INFERRED: the live
  server re-simulates each player's own sub-world from its PlayerInput and
  TimePasses (both are sent unprompted), which is also why it can relay each
  player once per client frame (next point).
- Peers: one sub-world update per peer client frame, ~60/s, dt = that
  player's step (p50 16 ms), batched 2–5 per delivery.
- Enemies: a moving hostile gets a move-to **every 50 ms frame** (98.6 % of
  consecutive move-tos one frame apart, 445/s pooled); motion laws (property
  41) change ~35× less often; some objects fly a law set at creation.

### 1.4 What ours does (MEASURED unless marked)

- Positions of server-driven objects: one move-to per publication (as live);
  laws for the objects live flies (`_client_law`, eff-lag/live-parity work).
- Publication period: `_clock < 0.05` against 60 fps frames waited for a 4th
  frame whenever three summed to a hair under 0.05: **dt 67 in 66 % of frames,
  16.6/s** on Oracle (two captures of our Oracle server, 2026-11-09), 19.6/s on
  macOS. `round(_clock * 1000)` then `_clock = 0` dropped the remainder (67 for
  66.7): server time ran **0.35–0.43 % fast**.
- State: we cannot re-simulate the player, so we poll: `staterequested` on a
  publication while fewer than 6 requests are in flight
  (`StarBreakServer::publish_world`). Replies feed AI targeting, damage credit
  and the peer relay. Cadence **is** tied to round trip above ~300 ms: 19.6
  requests/s up to 150 ms RTT, 16.8 at 300 ms, 15.2 at 300 ± 40 ms. It does
  not reach the player's screen (own movement and own hits are predicted;
  peers are timed by TimePasses since the peer-relay fix).
- Upstream: 5–13 KiB/s (state replies + the module's kit reports, MT128/129/
  132, every 100 ms) vs INFERRED ~1–2 KiB/s live (TimePasses, acks, inputs).
- Rooms: built on the main thread on first entry (`ensure_room`), closed
  1 s after the last player leaves (`EMPTY_ROOM_MS`). Oracle journal, 24 h to
  2026-11-10 04:30 UTC: 549 travels, **314 rooms closed and later rebuilt**
  (Eschaton 112, one player's Home 36, sc_run 36, egy_run 31, eff_run 11 …).

## 2. Tools

- `research/tools/perf/net_smoothness/net_smooth.py` (new): the real server,
  synthetic native clients behind an order-preserving TCP proxy (one-way
  delay, jitter, loss as a retransmission stall of RTT + 200 ms), a 60 fps
  client frame loop sending TimePasses and answering state requests, and the
  client's playback modeled from 1.1–1.2 (target, reserve, throttle). Reports
  stalled frames, own-character frozen frames, off-speed frames, final target,
  lowest reserve, per-object hitches/jumps, cadence, clock drift, bandwidth.
  `playback_module` replays the same arrivals with the module's new rules.
  `tour=a,b,…` adds a player who travels between rooms; `check=1` is the
  regression check (section 5).
- Live captures: `live-cadence.md` scripts (scratchpad `live_cadence/`).
- Not used: `research/tools/mac_lag_lab` delays the client's own frames; it
  does not delay the network.

Caveat on every local number: the M3 was shared with other sessions (load
average 8–30 during the runs); server-frame hitches and build times are
inflated by it, network-only results are not.

## 3. Results

### 3.1 Stable and jittery connections (hive, 1 client, before the fixes)

| one-way delay | jitter | loss | frames/s | dt p50/p95 | requests/s | stalled frames | off-speed | final target |
|---|---|---|---|---|---|---|---|---|
| 0 | 0 | 0 | 19.6 | 50/66 | 19.6 | 0 % | 0.3 % | 151 |
| 75 | 0 | 0 | 19.6 | 50/67 | 19.6 | 0 % | 0.4 % | 152 |
| 150 | 0 | 0 | 19.6 | 50/59 | 16.8 | 0 % | 1.6 % | 152 |
| 75 | ±30 | 0 | 19.7 | 50/50 | 19.7 | 0 % | 0.8 % | 150 |
| 150 | ±40 | 0 | 19.4 | 50/66 | 15.2 | 0 % | 4.4 % | 151 |
| 75 | 0 | 2 % | 19.7 | 50/66 | 14.6 | 2.4 % | 47.5 % | 200 |
| 150 | ±20 | 2 % | 20.5 | 50/50 | 9.5 | 6.3 % | 74.1 % | 232 |

A stable connection, even a slow and jittery one, plays smoothly. Loss stalls
TCP (head-of-line) exactly as it would on live; nothing server-side changes it.

### 3.2 Another player entering rooms (the measured player stays put)

Room builds (`RETAIL_ROOM_BUILT`, MEASURED on the loaded M3; `room` = the
Godot room's own build, almost all of it):

| room (first entry of an instance) | build ms (runs) | of which |
|---|---|---|
| `sc_run@boss` | 5,841 / 6,251 / 6,923 | FullRunKernel `init` alone 1,688–2,582 ms, every instance (5 runs, standalone) |
| `egy_run@boss` | 1,600 / 1,636 / 1,774 | scene capture 137–149 |
| `eff_run@boss` | 1,577 | |
| `sc_run@entry` | 605 / 1,057 | |
| `egy_run@hall` | 363 / 471 | |
| `eschaton` (first) / again after closing | 264–1,014 / 21–62 | |
| `home` (first) / again after closing | 77–638 / 22–32 | |

The measured player in Eschaton (one-way 75 ms ± 10) while another enters
`sc_run@boss`, `egy_run@boss`, `sc_run@entry`, `egy_run@hall`:

| | longest gap | server world stalled | own character frozen | final target | lowest reserve |
|---|---|---|---|---|---|
| stock client rules | 1.6–1.8 s | 17–19 % of frames | **12–17 %** | 249–250 ms | 0–5 ms |
| new module rules (same arrivals) | same | same | **0 %** | 196 ms and falling | kept 1000 |

Hub bouncing (one player Eschaton ↔ Home every 4 s, the measured player in
the Hive): before, 12 rooms closed and 12 rebuilt in 40 s (warm 21–62 ms
each); after, 0 closed, Eschaton and Home built once each.

### 3.3 After the fixes (hive, 1 client)

| one-way delay | jitter | loss | frames/s | dt p50/p95 | server ms per wall s | requests/s | stalled frames | off-speed | final target (stock / module) |
|---|---|---|---|---|---|---|---|---|---|
| 0 | 0 | 0 | 19.5 | 50/50 | 986 (load hitch, max gap 579 ms) | 19.5 | 2.0 % | 7.8 % | 175 / 175 |
| 75 | 0 | 0 | 20.0 | 50/50 | 999 | 20.0 | 0 % | 0.4 % | 161 / 150 |
| 150 | 0 | 0 | 20.0 | 50/50 | 1000 | 16.9 | 0 % | 0.5 % | 151 / 150 |
| 75 | ±30 | 0 | 19.3 | 50/56 | 988 (load hitches, max gap 320 ms) | 19.2 | 1.4 % | 14.3 % | 173 / 150 |
| 150 | ±40 | 0 | 19.9 | 50/50 | 1001 | 14.8 | 0 % | 6.9 % | 150 / 150 |
| 75 | 0 | 2 % | 20.0 | 50/50 | 1000 | 15.8 | 3.2 % | 55.8 % | 215 / 215 |
| 150 | ±20 | 2 % | 20.0 | 50/50 | 1001 | 9.4 | 4.3 % | 83.4 % | 236 / 236 |

The two runs with stalls had server frames over 45 ms from the machine's load
(9 and 10 such frames; load average 15–25, later 134); the network-only runs
stay at 0 %. dt is now 50 on 95 % of frames (before: p95 59–67).

Cost of the 50 ms frame (A/B on the same build, Hive, `BARSTEAK_PUBLISH_MS=67`
vs default, MEASURED): down 17.5 → 23.5 KiB/s, up 10.8 → 12.2 KiB/s (state
replies 2.1 → 2.8). Live elite rooms run 25.4 KB/s down (MEASURED), so this is
the live game's own budget. Publication CPU rises with the frame rate (+33 %
publications vs Oracle's 15–16.6/s). Of the 12.2 KiB/s up, 9.1 is the module's
kit reports (MT128 1.9, MT129 5.3, MT132 1.9), sent with every Delta at most
every 100 ms whether or not anything changed.

## 4. Gaps, ranked, and what was done

| # | gap (live vs ours) | effect on screen | status |
|---|---|---|---|
| 1 | Room builds stop the whole server (live: never) | world freezes 0.5–7 s; own character frozen beyond ~1.2 s; +100 ms buffer for the rest of the session | **Partly fixed**: hubs not rebuilt; run recipes made in a worker process (SC boss entry 3.7 → 2.6 s); module keeps the reserve and relaxes the target. **Open**: the AI kernel's SC boss activation (2.5 s), Godot-side builds |
| 2 | Frame every 67 ms on Oracle (live 50) | coarser move-to segments, +8 ms average delay | **Fixed** |
| 3 | Server clock 0.4 % fast (live 0.1 %) | lead keeps growing; client plays 1.1× now and then | **Fixed** |
| 4 | Upstream 11–12 KiB/s, 9 of it the module's unchanged kit reports (live ~1–2, INFERRED) | on a weak uplink, queueing delay for acks/replies | Open (proposed: kit reports only on change) |
| 5 | Godot contact/melee damage decided by the server (live: the client decides hits on itself) | at high ping, hits that on screen missed, or late | Open |
| 6 | State polling capped at 6 in flight | above ~300 ms RTT the server's view of the player updates < 20/s (AI, credit), not the screen | Left as is |

### 4.1 Changes (nothing committed, nothing deployed)

- `game/server/retail_game.gd`
  - `_process`: publish on the frame nearest 50 ms (`_clock < _publish_s −
    0.0085`), carry the rounding remainder (`_clock -= credit / 1000.0`).
    `BARSTEAK_PUBLISH_MS` (development) sets another period.
  - `_hub_kept` in `_close_empty_rooms`: Eschaton is never closed; a Home
    stays while its owner is on the server. `BARSTEAK_CLOSE_HUBS=1` restores
    closing.
  - `ensure_room` prints `RETAIL_ROOM_BUILT <key> ms= room= data= scene=
    rooms=` for every build (the freeze every player saw), so Oracle's journal
    shows them.
- `native/client/retail_menu.cpp` `server_buffer` (our servers only,
  `barsteak_session`):
  - remote server: a raised target comes back down to 150 ms, 1 ms per 100 ms,
    after 10 s without a raise (a connection that keeps running out keeps it);
  - keeps the time reserve (+0x510) at 1000 so a server freeze no longer
    stops the player's own character (`BARSTEAK_TIME_RESERVE=client` keeps the
    client's rule; `BARSTEAK_SERVER_BUFFER_MS=-1` turns all of it off).
- `native/client/windows/barsteak_client.cpp`: the same target rule. The
  reserve's Windows offset is not decompiled (INFERRED 0x2bc next to the
  verified target 0x2c0), so the Windows build leaves the reserve alone.
- `research/tools/perf/net_smoothness/net_smooth.py` (new).

## 5. Regression check

```
python3 -I research/tools/perf/net_smoothness/net_smooth.py <repo> <out> check=1 \
    map=hive delay=75 jitter=30 seconds=20 tour=eschaton,home
```

Fails unless: dt p50 is 50 ms; dt 63–70 ms on under 25 % of frames (the old
67 ms period); the server clock is not ahead of wall (≤ 1.002×); no world
update aimed at the player's own world; every hub (Eschaton, each Home) is
built at most once; no script or encode errors. Frames/s is reported, not
checked: it follows the machine's load.

MEASURED 2026-11-10 (load average ~140 from other sessions): default **PASS**
(dt p50 50, 3.9 % at 63–70, Eschaton and Home built once);
`env:BARSTEAK_PUBLISH_MS=67` **fails** both cadence checks (dt p50 67, 87.9 %);
`env:BARSTEAK_CLOSE_HUBS=1` rebuilt Eschaton 6 times in 40 s (hub check fails).

## 6. Not verified

- Nothing here ran in the real original client (the user was playing); all
  client behaviour is the decoded model fed with measured arrivals.
- The module changes are compiled (Mac x86_64 dylib, Windows i686 DLL, both in
  scratch) but not run in a client; installer/Windows build not rebuilt.
- Oracle numbers (cadence, rebuild counts) are from its journal and two
  captures; the 50 ms change and the hub rule are not deployed there yet, and
  Oracle's room-build times are not known until `RETAIL_ROOM_BUILT` ships.
- Live upstream size is INFERRED (captures hold only server messages).

## 7. Room builds: where the time goes (2026-11-10, second pass)

`BARSTEAK_BUILD_TRACE=1` (new, development) prints `ROOM_BUILD_TRACE` per
build phase (`room.gd` `_build_map`, `_build_world_room`) and `KERNEL_TRACE`
for every C++ run-kernel request over 20 ms (`native_run_bridge.gd`).
MEASURED with the machine at load 55–115 (other sessions), so 2–3× inflated:

| step of a first `sc_run@boss` entry | ms |
|---|---|
| `init_generation` (run descriptor) | 1,169 |
| `generate_room boss` (the recipe) | 6,786 |
| `build_decor` (Godot) | 935 |
| AI kernel `init` for the boss role (a direct `/map` jump) | 5,581 |
| its first `step` | 3,797 |

Per kernel op, standalone (`kernel_ops.gd`, load ~60): every SC recipe takes
0–0.3 s except the boss, 7.0 s; the AI kernel's `init` at the entry is
0.8 s and `activate boss` 6.8 s (the boss course, `compile_course`, computed
again: `generate_room` itself activates the room for its dynamic ids). Other
runs: recipes 0.1–1.1 s each, `activate boss` 39–270 ms. Recipes are the same
whatever the order, and alone on a worker thread: egy 7/7, eff 8/8, eub 9/9,
etl 11/11, efb 7/7, sc 30/30 roles identical (MEASURED).

Threads are not safe for this (MEASURED): five kernels on worker threads at
once while the main thread ran AI kernels gave **different** `eff_run` and
`etl_run` recipes (same seeds as a single-threaded reference). The kernels
share mutable state: `Archive::json` hands out cached Dictionaries that
several generators keep without a copy (e.g. `fullrun_eff_gen.cpp` 344/540/
659, `fullrun_etl_gen.cpp` 412-420), and `fullrun::motion_revision` is a
global set per request.

Done for the recipe half, in a process of its own:
- `game/scripts/world/run_prefetch_worker.gd` (new): a headless Godot
  process that runs `init_generation` and `generate_room` for the given roles
  and writes each reply to `<dir>/<role>.json` (tmp + rename), entry first,
  then the run's order; it stops if its folder is removed.
- `game/scripts/world/generated_run.gd`: once a run has its descriptor
  (`for_run`), it starts that worker under `nice -n 10` (folder
  `user://run_prefetch/<pid>_<n>_<map>_<seed>_<unix time>`, ≤ 1 MB per run).
  `room(role)` uses the worker's recipe only after the first room this
  process generated itself is byte-identical to the worker's copy
  (`RETAIL_RUN_PREFETCH … trusted|REFUSED compared on <role>`); otherwise,
  or while a room is not written yet, it generates as before. The worker is
  killed and its folder removed when the run is freed; folders of a server
  that died are removed after a day. Headless servers only (never a client,
  never a web build); `BARSTEAK_RUN_PREFETCH=0` turns it off.

A/B (MEASURED, load ~8, twice each: a player enters `sc_run@entry`, 20 s
later `sc_run@boss`; the measured player waits in Eschaton, 75 ± 10 ms):

| | boss build (server stopped) | longest gap seen | stalled frames | own frozen, stock / new module |
|---|---|---|---|---|
| `BARSTEAK_RUN_PREFETCH=0` | 3,633 / 3,738 ms (recipe 1,804 / 1,769) | 3.65 / 3.76 s | 11.7 % | 8.5 % / 0 % |
| prefetch (default) | 2,473 / 2,663 ms (recipe 0) | 2.52 / 2.70 s | 9.1–9.9 % | 5.9–6.7 % / 0 % |

What stays on the main thread is the AI kernel: `activate boss` 1.5–2.2 s
(about 0.5 s slower once the recipe is no longer made in-process: the
archive's JSON cache is not warm) and its first `step` 0.9 s. That is the
session [SC boss activation] (started from a proposal), told these numbers.
Godot-side decor builds (EGY boss ~1 s, SC boss ~0.3 s at low load) are not
sliced yet.

Verified: `generated_run_verify` 92/92, `full_run_state_verify` 9850/9850,
`full_run_cache_verify` 22/22, 0 script errors with the prefetch on;
`generated_run_net_verify` fails "host: guest joined" the same way with
`BARSTEAK_RUN_PREFETCH=0` (not this change).

## 8. Next (largest remaining causes)

1. The SC boss AI activation (2.5–2.7 s, above; its own session).
2. A run's first room still runs `init_generation` + its recipe + the AI
   kernel's `init` on the main thread (SC 0.3 + 0.2 s at low load); a mission
   portal opening could start the worker before anyone enters.
3. Godot-side room builds (decor, scene capture): build in slices of < 100 ms
   with publications in between (the client absorbs gaps up to its ~150 ms
   lead without a stall).

## 9. Hits that land before they are drawn (2026-11-10)

USER-REPORTED 2026-11-10: "it seems as though the the player gets hit too
soon. It's as if the world i'm seeing is half a second behind what is
actually there in terms of enemies and bullets. Like if a mech shoots its
flames I get hit earlier than I actually would".

**Live rule.** The live client decides every hit on its own player
(DISASSEMBLED `NativeObject::findPlayerDamage`, Mac 1.14.6: the player's
vulnerable boxes against `ActiveHitboxes::getWorst` (clip hit boxes of
objects with `hitboxdamage`) and `MapInfo::getTouching` + `WorldObject::
rectmp` (objects with `damage`); `canBeDamaged` 0x100029330 keeps the 1500 ms
window). MEASURED (research/egy_ai_logs, live EGY boss room 2026-09-27): the
enemies carry `damage` themselves (scavengers 30, shredders 40, loaders 35,
flames 40) and the server sent no damage events at all ("server damage
events: 0"). The client tests its player now against enemies as it draws
them (behind its server-time buffer), so a hit lands when it is seen.

**Ours.** Enemy shots (`EgyProjectile` etc.) already went out as damage boxes
(ids 4000000+) that the client tests, and the server ignores its own copy of
those hits (`retail_player.gd` `take_damage`: NetBullets). But a Godot
enemy's touch (a scavenger's body, a mech's clip boxes, a drill) was tested
on the server (`EgyEnemy._touch_hit` → `EgyFight.hurt_player_in`) against
the player's last reported position, and sent as `enemyhit`. That hit
reaches the client while it still shows the enemy a buffer (150–250 ms)
earlier.

MEASURED (`net_smooth.py hits=1 goto=egy_run@boss@default move=near`,
synthetic player standing beside the nearest enemy, `BARSTEAK_SERVER_HURTS=
both`: the boxes go out *and* the server hits, so both times are on one
timeline; the client's touch = the first frame its drawn box overlaps the
player, from the decoded playback):

| one-way delay | server hit onsets | landed earlier than the drawn touch, p10 / p50 / p90 | client buffer lead p50 |
|---|---|---|---|
| 75 ms | 28 | 186 / 232 / 289 ms | 207 ms |
| 75 ms (again) | 19 | 200 / 221 / 244 ms | 198 ms |
| 150 ms | 24 | 184 / 221 / 276 ms | 212 ms |

The hit comes one client buffer early whatever the ping (a standing player's
stale position and the hit's trip roughly cancel). A buffer crept to 250 ms
and a moving player make it more.

**Fix (server only, no installer).**
- `game/scripts/egy_enemy.gd` `net_hurt_boxes()`: the boxes `_touch_hit`
  would try now, with their damage, in world space (as `hurt_player_in`
  places them); none while dead, standing out a mech's death or emerging
  (where `step` ends before the touch), or an unarmed rover, or after a won
  fight.
- `game/server/retail_game.gd` `_capture_children`: an enemy within
  `HURT_BOX_REACH` (480 px) of a player of the room publishes them as
  invisible damage boxes, the shots' own format (`damage`, ownertype 2, draw
  false, removetype 0), ids 4000000 + id × 16 + n; the enemy is marked
  `client_hurts`.
- `game/server/retail_player.gd` `take_damage`: a hit from a source that has
  `net_hurt_boxes()` is the client's; the server sends none.
- `BARSTEAK_SERVER_HURTS=1` restores the server's own hits; `=both`
  (measurement only) publishes the boxes and keeps the server's hits.

After (same scenario, default): **0** server hits; 4–5 damage boxes; 17–26
drawn touches a minute that the client's own test hits (1500 ms window), so
each hit lands in the frame the player sees the touch. Cost ~0.8 KiB/s down
in the EGY boss room. Regression: `net_smooth.py check=1 hits=1
goto=egy_run@boss@default move=inside` (inside: a mech's reach beyond its body
now comes from its clip boxes, which the synthetic client cannot compute) ("enemy touches go out as damage
boxes", "the server sends no hit of its own").

**Extended the same day** (main session: every hit landing before it is
drawn) to the other Godot enemies whose touch the server decided, each
`net_hurt_boxes()` mirroring exactly when its `_touch_player` runs (the
native `ScMobStepper` gates the same way), with the live values:

| enemy | box, damage | may hurt | live (MEASURED) |
|---|---|---|---|
| `sc_boss.gd` | its mouth boxes (`contact_boxes`), `contact_damage()` (40, Elite scaled) | not `defeated` | `scboss.bosshead` hitboxdamage 40, the mouth box (SC_BOSS_MEASURED.md) |
| `hive_boss.gd` | `hitbox()`, 30 | not `_dead` | r4 templates.json damage 30 |
| `sc_hopper.gd` | its 16 × 32 body, 15 (scaled) | not `_dying` (hopping and through its explode wind-up) | `scboss.hopper` 16 × 32, damage 15 |
| `sc_squid.gd` | its 48 × 48 body, 20 (scaled) | a live squid only (not a marker, not dying) | contact damage 20 |
| `sc_hopper_blast.gd` | 64 × 64, 30 | its 600 ms life | `scboss.hxfx` 64 × 64, damage 30, 600 ms |

`retail_game.gd` now gates on the boxes themselves (any box within 480 px of
a player), so a big boss whose mouth sits far from its origin is covered.

MEASURED (synthetic player, 75 ± 10 ms one way; `both` = boxes out and the
server still hitting, then the default):

| room, player | server hits, `both` | server hits, default | drawn touches (client's own test) |
|---|---|---|---|
| `sc`, beside the nearest enemy | 190 | **0** | 450–586 frames, 19–22 hits |
| `sc`, inside the nearest enemy | 18 | **0** | 389–397 frames, 13–17 hits |
| `hive`, inside the boss | 369 | **0** | ~3,160 frames, 27 hits |
| `egy_run@boss`, beside | 105–281 | **0** | 17–26 hits |

Regression checks (`check=1 hits=1`): `goto=egy_run@boss@default
move=near`, `goto=sc move=near`, `goto=hive move=inside`, all PASS, and the
base check PASS, 0 script errors.

**Original client** (2026-11-10 11:54, harm suite: `BARSTEAK_VERIFY=harm
BARSTEAK_HARM_MAPS=egy,egy_run,sc,hive BARSTEAK_DAMAGE_TRACE=1`, the player
stood in the nearest enemy, logs `builds/starbreak-compat/logs/
20261110-115426-47507`): egy died in 6.6 s (four client hits of 35, 1.5 s
apart, the loaders' damage; no `ENEMYHIT`), sc died (client hits of 20), hive
died (client hits of 30 and 20) — but its **first** hit was still the
server's (`ENEMYHIT ... arg=30`): the player was placed into the boss
between publications and the server's touch ran before the boss's first
boxes went out. Fixed after the run: `retail_player.gd` now leaves every hit
of a source that has `net_hurt_boxes()` to the client, from its first frame
(no mark at publication). Wire re-check after the fix: 0 server hits in
egy_run@boss, sc and hive; `BARSTEAK_SERVER_HURTS=1` gives 230 again. Not
re-run in the real client after that last change. egy_run's entry floor hurt
nobody in the suite (HP 120 → 120 beside `Obj24`), and with the old behaviour
the wire shows no server hits there either (`both`: 0), so that is not this
change.

### 9.1 Hit by a mech after it died (2026-11-10, later)

USER-REPORTED: "My friend reported getting hit by a mech after it already
died".

**Why.** The original client hurts its player with any object that has a
damage field, whatever its hit points (DISASSEMBLED: `MapInfo::
calculateTypeDesc` 0x10001c620 types an object as damaging by the field's
presence; `findPlayerDamage` takes the first touching one whose damage,
object +0x40, is not 0; `ForeignObject::addHitboxes` 0x100030290 registers its
clip's BOX_HIT boxes at hitboxdamage +0x44, else damage). The separate
damage boxes (no hit points) went only when the server's destroy came out of
the client's buffer: a round trip plus 150–250 ms after this client's own
kill. And for any death the client did not decide (a teammate's kill, a
mech's server-timed removal), the module hides the art on the unbuffered
`dead` notice while the damage leaves through the buffer, 150–250 ms later.

**Server (no installer).** An enemy's touch now rides on its own hurtbox row,
as the live enemy object carries it (MEASURED live: loader damage 35 and no
hitboxdamage, so its clip boxes hurt at 35; scavengers 30; shredders 40, hbd
60 in an attack):
- `egy_enemy.gd`, `sc_hopper.gd`, `sc_squid.gd` `net_hurt_on_body()`:
  {damage, hitboxdamage}, both 0 while it cannot hurt (dead, dying, emerging,
  unarmed, won fight).
- `retail_game.gd` `_capture_receiver` merges it into the hurtbox row and
  copies the main sprite's `animprops`/`facing` onto it, so that the client's
  clip hit boxes for it are the ones it draws; such enemies publish no
  separate boxes. Bosses (`sc_boss`, `hive_boss`) and `sc_hopper_blast` keep
  separate boxes: the server decides their deaths, so the boxes go in the
  same packet as the death.
- REMOVETYPE 1 enemies (scavengers…) now stop hurting the moment this client
  spends their last hit point (the client removes the hurtbox itself);
  others stop with their death packet, never later (no separate box outlives
  the hurtbox).

**Module (needs the Mac installer).** `retail_menu.cpp` `disarm`, from
`local_flashes` each frame: a hurtbox whose hit points are spent on this
client, or whose link got the server's `dead` notice, has its damage fields
zeroed (and has-bits cleared) from that frame, so it stops hurting exactly
when its art goes; restored if the server makes it live again. `LAT_DISARM`
trace line; `BARSTEAK_SKIP_HOOKS=disarm` turns it off. Windows: not done
(the damage-field offsets of the Windows client are not decompiled).

**Wire check** (`net_smooth.py check=1 kill=6 target=loader move=inside
goto=egy_run@boss@default hits=1`): the player stands in a mech and reports
it dead 6 s in. MEASURED: the mech hurt through its own hurtbox (damage 35,
361 touch frames before the kill), its death packet drawn 365 ms after the
kill (synthetic client, 75 ± 10 ms each way), **no touch with damage after
the death packet, 0 separate boxes, 0 alive at the death packet**. All other
checks PASS (sc near, hive inside, egy_run@boss inside, base); boot check
clean after every edit.

**Not verified:** the real client with the hurtbox-borne damage (a mech's arm
reach now comes from its own clip boxes, which only the real client
computes; the synthetic client tests rectangles) and the module's `disarm`
(compiled, not run). The user's own client was running at 16:35.

### 9.2 Live crash from 9.1, and the design that replaced it (2026-11-10)

**MEASURED, live:** from the deploy of 9.1 (21:36 UTC), two players (Mac and
Windows) crashed entering `sc_run@chest_0` (22:24:05, 22:25:22 UTC): SIGSEGV in
`WorldObject::animData()` ← `WorldObject::getBoxes()` ←
`ForeignObject::addHitboxes()` ← `ForeignObject::update()` (Mac client log).
With **any** damage field (damage or hitboxdamage) an object's clip hit boxes
are built every frame from its vid and animprops (DISASSEMBLED 0x100030290);
our hurtboxes carry a vid (and from 9.1 a copied animid) the client may have
no animation data for. A synthetic client never builds clip boxes, which is
why the wire checks passed.

**Fix (server, deployable alone):** no hurtbox ever carries damage or
hitboxdamage; the `net_hurt_on_body` merge and the animprops/facing copy are
gone. Every Godot enemy's touch goes out as vid-less damage boxes (ids
4000000 + 16 n + k, the shots' own format) — the boxes that were live before
9.1. `net_smooth.py check=1` now also checks, in every run: "no hurtbox
carries damage/hitboxdamage" and "no damage box has a vid". MEASURED after
the fix: guard OK in sc_run@chest_0, sc, egy_run@boss, hive; the hit checks
PASS (0 server hits). `net_hurt_on_body()` remains in egy_enemy/sc_hopper/
sc_squid, unused.

**"After it died", now in the module (Mac installer):** `retail_menu.cpp`
`disarm` zeroes the damage fields of the damage boxes of an enemy that is dead
on this client — box 4000000 + 16 n + k belongs to hurtbox 3500000 + n — from
the frame its hurtbox's hit points are spent here, the client removed it at
its own kill (`local_kills`), or the server's `dead` notice came; restored if
the server makes the enemy live again. Compiled (x86_64), not run. Until that
installer is out, a dead enemy's boxes go with the kill-credit packet (a round
trip plus the client's buffer after this client's kill; for a teammate's
kill, up to 150–250 ms after the art is hidden).

## 10. EGY boss turrets "turn very laggily" (2026-11-10)

USER-REPORTED: "the turrets in egy turn very laggily". Tool:
`net_smooth.py facing=hulk.bossgunturret goto=egy combat=kill stand=hulk.bossgunturret:dx:dy[:n] move=1 span=<px>`
(the synthetic player reports every enemy dead, so the opening ends and the
ship docks; then it runs by the turrets; per turret: FACING updates/s, step
sizes, gaps, direction reversals, shape-form switches).

- **Live** (MEASURED, EGY_BOSS_MEASURED.md and the EFB `ice.iturret`, 29,701
  FACING updates, `research/tools/parity/facing_cadence.py`): FACING every tick
  while tracking, 1–5 (max 7) degrees per update, integer degrees, the
  turret created with `rot 1`; direction reversals on 13.7 % of updates.
- **Ours, same rule** (≤ 5° per 50 ms, integer degrees): MEASURED with a
  running player, 1–2° steps, reversals 8–29 % — not worse than live.
- **Found and fixed: the 0/180 form switch.** `retail_game.gd`
  `_sprite_orientation` sent a sprite at exactly 0 or 180 degrees in the
  mirror form (`facing` + `shapetype`, no `rotate`) and at any other angle in
  the rotated form (`facing` + `rotate` + `shapetype`). A field not sent is not
  cleared on the client, so a turret that had turned kept `rotate` and at
  exactly 180 was drawn turned 180 **and** flipped (shapetype 3), then back on
  the next degree: a flicker whenever a turret aims level with the player.
  Now a sprite that has once turned keeps the rotated form at 0/180 too
  (sprites that never turn keep the mirror form). The rotated form also
  carries a mirrored sprite correctly (rotate 180 + flipV = the mirror).
  MEASURED A/B, same scenario (player level with a bottom-row turret, whose
  bob carries its aim across 180; 30 s, 75 ± 10 ms each way;
  `BARSTEAK_SPRITE_FORM=old` restores the old form for measuring):

  | | updates at exactly 0/180 | SHAPETYPE flips sent | ROTATE toggles sent |
  |---|---|---|---|
  | before | 24 | 6 | 24 |
  | after | 28 | **0** | **0** |
- **Investigated, not shipped: the server's view of the player jumps.** State
  reports reach the server in bunches (the client's socket keeps Nagle on), so
  the stand-in the enemies aim at moved every second publication by ~19 px
  (MEASURED, trace). A server-side smooth path (`get_player_motion`, read
  between reports on the player's own TimePasses clock) was built and tested:
  with a player moving like a player, turret reversals did not improve (8 %
  before, 14–15 % with it), and it delays every Godot enemy's view of the
  player by about a round trip. Reverted; not worth changing all enemy aiming
  for.
- **Mechs ("mechs in EGY are a bit laggy"): no network cause found.**
  MEASURED (one player, docked ship, combat, 75 ± 10 ms): the EGY boss room
  costs the server 8.6 % of an M3 core (Hive 6.9 %, Eschaton 15.7 %), 20.5
  updates/s, longest gap 88–111 ms (Hive 88–124), 0 stalled frames; mech and
  scavenger sprites move with 0 % hitches and 0 % jumps (`motion_vid=`). The
  freezes that stall everything on a shared server are other players' room
  builds (sections 7–8: hubs no longer rebuilt, run recipes prefetched, the
  SC boss activation in its own session). Not measured on Oracle with several
  players; a real-client recording (`BARSTEAK_RECORD=all`) of the user's EGY
  fight would show whether something else is meant.

## 11. SC "crystal" still there and still hurting after its kill (2026-11-10)

USER-REPORTED: "killing the crystal in sc doesn't make it go away, and it can
still hurt the player upon contact". Tool: `net_smooth.py combat=killall`
(every hostile body with hit points reported dead, kernel objects included;
lists what is still there 3 s later) over sc_run engine, statue, path_0_1,
path_1_2, path_2_3 and gen_0. Only the two Cathedral cores stayed:
`sc.enginecore` (engine room, 60,000 HP, damage 15, blocks) and `sc.core`
(each generator room, 5,000 HP, no damage). Both are kernel objects
(fullrun_sc_mech.cpp), published to original clients by retail_game.

- **What the kernel does** (port of sc_reference mechanics.py `_dead_core`):
  the core is not removed; it clears HITPOINTS and DAMAGE (`clear_prop`, a
  ModifyProps with no value), turns `sc.denginecore` / `sc.dcore` with its
  death clip (the engine core also terraintype 0).
- **What reached the client** (MEASURED, synthetic client standing in the
  core, kill reported at 3 s): the vid, terraintype, boundsworld and the
  clip, ~200 ms after the kill — but never the clears. full_run.gd erases the
  fields from the WorldObject (`clear_props`), and the C++ publication diff
  (`property_changes`) only walked the keys a row still has. The client kept
  `damage 15` on the dead engine core: **touches with damage for 6.8 s after
  its death packet, to the end of the run**; and both cores kept HP 1 of 2
  (the gate value published between the credit and the kernel's death), so a
  dead core still looked alive and could still be shot.
- **The client's clear** (DISASSEMBLED, Mac 1.14.6,
  `ForeignObject::handleModifyProps` 0x100030440): for an int, bool or string
  property a ModifyProps without its value calls `WorldObject::clearProperty`
  (ForeignObject vtable +0x40; +0x48 setInt, +0x50 setBool, +0x58 setMessage,
  +0x60 setString); a message property without one calls setMessageProperty
  with null.
- **Fix** (`native/src/starbreak_server.cpp` `property_changes`, room
  publications only): an int or bool field a row had and no longer has goes
  out as a value-less modify, so a viewer holds what a create of the same row
  would. Not for positions, client clocks, strings or messages; not for peer
  avatars or the per-viewer path (they zero or strip fields themselves).
  `BARSTEAK_PROP_CLEARS=0` turns it off.
- **After** (MEASURED): the engine core's death packet carries DAMAGE,
  HITPOINTS and MAXHITPOINTS clears; no touch after it. The gen core's
  carries HITPOINTS and MAXHITPOINTS clears.

**Wire check**: `net_smooth.py check=1 goto=sc_run@engine move=inside
target=sc.enginecore kill=3` — a body that stays dead must have its damage
cleared by its death packet, its hit points cleared after the kill, and no
touch after it. PASS with the fix; with `env:BARSTEAK_PROP_CLEARS=0` 3 FAILED
(touches 6,783 ms after death, damage 15, HP not cleared).

Regression with the fix (MEASURED, synthetic clients): base `check=1 map=hive
delay=75 jitter=30 tour=eschaton,home` PASS, 0 clears sent; `check=1 hits=1
map=hive move=inside` PASS, 0 clears; EGY mech kill (section 9.1 command) PASS;
sc_run@statue with every body killed: 0 clears, nothing left. The kill check's
"hurt before the kill" now also accepts separate damage boxes (a Godot
enemy's hurtbox carries no damage since 9.2; it had failed on that alone).
Not run in a real client (the user was playing). Oracle builds the library
from `native/src` on deploy; the checkout's Mac `game/bin` library was not
replaced (other sessions have unbuilt C++ there).

### 11.1 Dead generators leechable (2026-11-10, later)

USER-REPORTED: "gens are leachable in sc after they die which they shouldnt
be". Same cause as section 11: the dead core kept HITPOINTS on the client.

- **Shots** (DISASSEMBLED, Mac 1.14.6, `MapInfo::calculateTypeDesc`
  0x10001c620): an object is player-damageable (type bit 0x10) by the
  HITPOINTS has-bit (0x1000 at +0xf4), not its value; `clearProperty` clears
  that bit and marks the object for a new type (+0x9). With HITPOINTS cleared
  at the death packet, the dead core is no longer a shot target, so no hit and
  no leech (the leech routine itself was not located; INFERRED that it follows
  a hit — `AttackAction::doHit` hands the damage to the target's handler, and
  `WorldObject::doDamage` zeroes it for an invulnerable target).
- **Server**: original clients apply leech themselves; the server applies none
  (retail_game has only the StatBoost mapping, STAT_LEECH 50). Its credit loop
  (`_state`) skips any published row without hit points, so a dead core takes
  no damage, score or kill once the kernel cleared them. MEASURED (gen_0 and
  engine, the synthetic client still reporting the dead core at 0 HP every
  reply): one kill credit, one 1-HP gate credit ~50 ms later (the death
  packet still on its way, as on live), nothing after. Godot clients: a
  WorldObject whose hit points are cleared frees its hurtbox
  (`_refresh_hurtbox`), so a Skein hit cannot find it.
- **Other bodies that die by a vid swap** (`combat=killall` over 25 run and
  boss maps): none besides the two SC cores. Bodies still there after the
  sweep were living bosses held by their stage gates (lab.zomputerc,
  forest.goblinmother, ice.kmite, the jungle boss, hulk.seeker, sc.wplatform,
  sc.spiritspawner) and the Fungus Cave scales, which break to HITPOINTS 0 +
  INVULNERABLE (as the reference cave_boss session.py does; no credit, no
  damage). ETL flaps zero their damage with a value and go 0.9 s later.
- **Wire check**: the kill check now also fails on any server credit to the
  target later than 200 ms after its death is drawn. `check=1 kill=3
  move=inside` with `goto=sc_run@gen_0 target=sc.core` and
  `goto=sc_run@engine target=sc.enginecore`: PASS; gen_0 with
  `env:BARSTEAK_PROP_CLEARS=0`: FAILED (hit points not cleared).

## 12. "Can't parse message of type AnimationProperties" (2026-11-10)

The user's own client log (`builds/starbreak-compat/logs/20261110-212439-25334/client.log`):
1785 lines `Can't parse message of type "AnimationProperties" because it is
missing required fields`, worst in Eschaton (up to 228 in one visit) and the
EGY rooms. protobuf-lite names no fields.

- **Required fields** (DISASSEMBLED, Mac 1.14.6,
  `AnimationProperties::IsInitialized` 0x100132520): has-bits mask 0x5, i.e.
  `animid` (1) and `time` (3); `pos` and `loop` are optional. Live sends
  `08 01 18 88 02` (animid 1, time 264). The type-named error is a direct
  parse, so an ANIMPROPS ModifyProps messageval (an AnimationProperties inside
  a create would be reported under its parent type).
- **Sender**: the peer-avatar relay (`starbreak_server.cpp` `relay_peer`).
  When a peer's clip ends its report has no animprops, and the relay sent the
  field as an empty dictionary, i.e. a zero-byte AnimationProperties, to every
  watcher (added 2026-11-09 for "the web client sees me as spinning forever").
  MEASURED (`net_smooth.py map=eschaton clients=2 peer_anim=1`): 7 such
  modifies to the watcher in 10 s, one per clip end. None of our room senders
  (kernels, WorldObjects, sprite rows) sent one: in Eschaton, sc_run entry,
  sc_run boss, eub_run boss, hive and egy_run, every AnimationProperties
  carried both fields, and the publication guard below never fired.
- **The clear form** (DISASSEMBLED, `WorldObject::setMessageProperty`
  0x100057d30, case 49): given no message (a ModifyProps with no value) it
  calls `AnimationProperties::Clear` and drops the has-bit. The empty message
  instead fails to parse (logged) and is set anyway as a blank clip.
- **Fix** (`starbreak_server.cpp`): the relay sends a peer's ended clip as a
  value-less ANIMPROPS modify; `anim_complete` guards every other path: a
  room publication's change to an AnimationProperties without animid and time
  goes out as that clear (or nothing), a create (rooms and the peer's avatar)
  drops it (`STARBREAK_INCOMPLETE_ANIMPROPS` logs the first five). Other
  relayed messages are unchanged: Properties_Move, PlayerData and
  InteractDescription have no required fields of their own.
- **Wire check** (every run, and in `check=1`): every AnimationProperties a
  client gets (CreateWorld, creates, ANIMPROPS modifies, peer worlds
  included) must carry animid and time. Before: `map=eschaton clients=2
  peer_anim=1 check=1` FAILED (7 empty ones). After: 0 in all six rooms
  above, the relay's 7 clip ends as value-less clears; egy_run `check=1`
  PASS. Not run in a real client.

## 13. "enemies dont flash white when hit in eub" (2026-11-10) — not reproduced

- **How each kind flashes.** EGY's Godot enemies are an invisible hurtbox
  (3500000+) plus separate sprites (3000000+) whose ARMOR carries the 0xF1
  flash tag, which the compatibility module draws. EUB enemies (run rooms and
  the boss room) are single kernel objects: art, HITPOINTS, damage and
  ownertype 2 on one object (MEASURED, `net_smooth.py dump=1`), as live
  sends them (same fields in the user's live EUB captures). They rely on the
  client's own flash.
- **The client's own flash** (DISASSEMBLED, Mac 1.14.6):
  - `WorldObject::doDamage` (0x1000592a0) sends the damage report, then calls
    `onDamage` (vtable +0xb8).
  - `onDamage` (0x100059100), only with the HITPOINTS has-bit, shows the
    number, plays `<prefix>hit` / `invhit`, lowers HP and stamps the
    last-damage time (+0x118) when damage > 0. Damage is 0 for an
    INVULNERABLE target.
  - `drawAnimatedImage` (0x1000e4750) adds white of (132 − since) × 191/132
    for 132 ms (`sinceDamage`, the object's sub-world clock).
  - A teammate's hit relayed as a Damage general update reaches `onDamage`
    too (`ForeignSubWorld::handleDamage`).
  - Only the object's constructor resets +0x118. The module never writes it
    or redraws these objects (its scene, overlap and draw hooks touch only
    our 3000000+ art and `barsteak.*` vids).
- **Live:**
  - sampled draws in the user's live EUB captures carry additive greys
    (0xff252525, 0xff121212: the tail of that curve);
  - live never echoes a player's own hits;
  - live relays teammates' hits as Damage updates in the hitter's sub-world;
  - live's only INVULNERABLE toggles in EUB are on `dumb.bouncingbetty`.
- **Ours, on the wire** (MEASURED, `chip=5 move=inside target=<vid>`, every
  EUB kind: dumb.trooper, shieldturret, light, sniper, eturret, elight,
  rturret, tank, erocketeer, heavy): all 125 hits kept the flash's conditions.
  The hit landed on the drawn object, which had HP, was not invulnerable, and
  was neither re-created nor cleared in the 400 ms after; the server sent
  only FACING, POSE / PREVPOSE, ANIMPROPS and move-tos. There were no
  INVULNERABLE changes on any EUB enemy in 25 s, and no field clears. Hits
  between two players are relayed (Damage updates in world 1).
- **Wire check:** `check=1 chip=5 move=inside target=<vid> goto=eub_run`
  fails if a hit would lose the native flash. PASS for all kinds.
- **Open:** the cause is not on the server or the wire as far as the
  decompiled client goes. Needs a real-client look when the user is not
  playing: `BARSTEAK_LATENCY_TRACE=1` (module `LAT_DMG` per `onDamage`) plus
  `BARSTEAK_CAPTURE_DIR` frames of a hit on an EUB trooper, own and a
  teammate's.

## 14. Ironclad shield "not working in some places, like egy and est" (2026-11-10)

- **The shield's test** (DISASSEMBLED, Mac 1.14.6,
  `WorldObject::doShieldBoxes` 0x10005a720), run for the player's own object
  (ownertype 1) while its shield is up:
  - it takes its BOX_SHIELD boxes (type 2) and
    `MapInfo::getTouching(OBJTYPE_DAMAGES_PLAYER)` (objects with damage or
    hitboxdamage, not a player's own, by their own rect);
  - it removes, by `onShieldBlock` and then `destroy` with reason 3 (SHIELD),
    only those whose REMOVETYPE (+0x50) has **bit 2**.

  The other REMOVETYPE bits: 1 = the client ends it at 0 HP
  (`NativeObject::playerDoDamage`); 4 = gone after it hurts. BLOCKTYPE is the
  terrain rule, not the shield's.
- **Live:** shots are REMOVETYPE 3, a few 7 (EFB, EVQ captures; the reference
  templates agree). Enemy bodies and lingering hazards have none or 0 (not
  shieldable). The egy_run templates: hulk.sshot, sgmbullet, smissile,
  boundinggrenade, cannonshot 3; rpg, ngrenade, flame, napalm none. est_run:
  jungle.flyspit, stinger, swirlbb, drops 3; pincer, pollen none.
- **Ours, kernel shots** (est_run entry, mid and boss; efb_run): rows with
  their template's REMOVETYPE, BLOCKTYPE and size, identical to the
  reference. No miss in EST on the wire.
- **Ours, Godot shots** (EGY's EgyProjectile, the Hive's HiveProjectile,
  SCShot): published as vid-less damage boxes (4000000+) with REMOVETYPE 4
  or 0, never bit 2, so no shield removed any of them. Fix
  (`retail_game.gd`, the NetBullets export): bits 1 | 2 when the bullet says
  a shield removes it (`net_bullet` "shield": EgyProjectile.SHIELD_REMOVABLE,
  SCShot, HiveProjectile, WorldObject), as live's 3; bit 4 as before.
  Enemy contact boxes stay 0, as live bodies.
- **Not covered:** a shield-blocked Godot shot disappears as a damage box on
  that client, but the server does not learn of it (the client sends no
  general updates, and the module's `write_state` drops HP-less rows from
  state reports). Its art therefore flies on, harmless, until the server
  ends it. Hiding it needs the server told (a module report) or the art
  linked to its box.
- **Wire check:** `shield=1` checks that every kernel shot's REMOVETYPE bit 2
  matches its reference template. `shield=godot` also requires shieldable
  Godot shot boxes. Results (`check=1 move=near`):
  - egy_run: before, 0 of 157 shieldable (FAILED); after, 27 shieldable, 11
    contact or unshieldable (PASS);
  - hive: 117 shieldable (PASS);
  - est_run, efb_run: no mismatch (PASS).

### 14.1 Blocked shots must vanish (2026-11-11)

USER-REPORTED: "Shieldking protects the ironclad, but the bullets that hit
his shield also need to dissapear."

- **Why they didn't.** The Ironclad's own client removes only what it was
  sent with REMOVETYPE bit 2: for a Godot shot, its vid-less damage box. It
  tells the server nothing: original clients send no general updates, and
  the module's `write_state` drops rows without hit points from the state
  reports. So the shot's art flew on, on every screen, and the server's shot
  could still hit a teammate behind the shield. Live ends a blocked shot
  (destroy reason SHIELD) for every player.
- **Options weighed:**
  - (a) one drawn row carrying damage, as live does: rejected. A drawn row
    with damage runs `ForeignObject::addHitboxes` every frame, and
    `WorldObject::animData` (0x100055cc0, DISASSEMBLED) dereferences
    `VidAnimData::lookup(animid)` unchecked. That is the 2026-11-10 crash;
    one state index the client lacks would crash clients again.
  - (b) needs a client release.
  - (c) no report carries the block itself.
- **Fix** (`game/server/retail_player.gd`): the server runs the shield test
  for original clients. `update_native` rebuilds the Ironclad's BOX_SHIELD
  rects from its own report (vid `heavy`; the clip from animprops as
  `animData` scales it, else pose / prevpose / posetime through
  `IroncladPose`; mirrored by facing, relative to the feet, as
  `IroncladKit.boxes`). `_physics_process` then calls each server shot's
  `shield_block` over `IroncladKit.SHOT_GROUPS`, as the host's own
  `IroncladKit.shield_pass` does. The shot ends (its destroy clip, then
  removal) on every client, in the same server timeline as its flight, so
  each draws it vanishing where it meets the shield. Kernel shots end too
  (`WorldObject.shield_block`, REASON_SHIELD), so teammates see them go.
  `BARSTEAK_RETAIL_SHIELD=0` turns it off. GDScript glue over the existing
  GDScript shot and shield classes.
- **Wire check** (`ironclad=crouch`: client 0 reports a crouched Ironclad,
  base.heavy state 6, facing the nearest hostile; the server traces each
  block as `RETAIL_SHIELD_BLOCK` under `BARSTEAK_LATENCY_TRACE`). `check=1`
  fails unless the server blocks shots, and unless every blocked shot (a
  kernel shot by its id; a Godot shot's nearest art row) stops by 300 ms and
  is gone by 1500 ms on every client. MEASURED, two clients (the Ironclad
  and a teammate), 30 s:
  - egy_run: 21 blocks, PASS;
  - hive: 29 blocks, PASS;
  - est_run: 9 kernel shots, PASS;
  - egy_run with `BARSTEAK_RETAIL_SHIELD=0`: 0 blocks, FAILED.
- **Not verified:** a real Ironclad. The crouch path (pose) is checked on the
  wire only; the Mantlet (animprops) path assumes the client's animid indexes
  base.heavy's states as our .bpb does (INFERRED, same packs).

### 9.3 "my friend reported getting hit by a mech after it died" again (2026-11-11)

- **Live journal:** not read. The read-only SSH to Oracle was refused by
  this session's permission settings. So the friend's platform and module
  (STARBREAK_CLIENT_MODULE, report 136) are unknown.
- **Server side, MEASURED** (`net_smooth.py killers=1 delay_others=120
  clients=2 kill=6 target=loader move=inside goto=egy_run@boss@default`:
  client 0 kills, client 1 is a teammate on a slower link):
  - the mech's boxes go at the credit (EgyEnemy enters its death delay, so
    `net_hurt_boxes` returns []), before its drawn death;
  - on both clients nothing touches with damage after their own death packet
    is drawn, and no box is alive at it;
  - no positive HP reaches the killer between its kill and the death
    (`hp_after_kill` empty, also with both clients hitting), so co-op does
    not re-arm the Mac module's `disarm`;
  - the berserker that climbs out of a dead loader has no boxes during its
    0.30 s climb (live's own does).
- **The window that is left:** between a client's own kill and its drawn
  death the mech's boxes can still touch it: 20 frames (335 ms) at 60 ms one
  way. The Mac module's `disarm` zeroes them at once (the hurtbox's HP ≤ 0, or
  a local or server kill). The **Windows module has no `disarm`**
  (`native/client/windows/barsteak_client.cpp`: the buffer rule only). A
  teammate's copy goes to HP 0 with the relayed killing hit (`_coop_send`,
  one publication or less before the death), so on Mac `disarm` covers it
  too; on Windows not. Live mechs also hurt until the server's destroy
  (0.21–0.32 s after HP 0, `MECH_DEATH_DELAY`): `findPlayerDamage` has no HP
  test (DISASSEMBLED 0x100050d70), so the original client's own rule offers
  nothing here.
- **Fix needed:** `disarm` in the Windows module (a client release). Not
  built, pending a go-ahead. Wire check: `killers=1` adds a teammate check
  (nothing after its own death packet), and `touch_frames_kill_to_death` is
  reported per client.

### 9.4 Nothing on screen may hurt (2026-11-11)

USER-REPORTED: "it appears players can get hit by lizards after they die too.
If nothing is tehre on their screen, they shouldnt be able to get hit".

**Audit, by damage source:**

| Source | Art and damage | On a kill |
|---|---|---|
| Kernel enemies, shots and hazards (EUB, EST, EFB, EVQ's mechs, SC run) | one object | they go together (REMOVETYPE 1 by the client itself, else the server's destroy) |
| Godot enemies (EGY lizards and mechs, Hive, SC Godot fights) | separate: art sprites (3000000+, ARMOR 0xF1 link n), a hurtbox (3500000+n, HP) and vid-less damage boxes (4000000+16n+k) | the client modules hide the art by link n |
| Godot shots | box + art, no link | they end together on the server; a shield block removes the box first (art without damage, not the reverse) |
| Mech → berserker | — | the berserker has no boxes during its 0.30 s climb |

**The gap:** the art went but the damage boxes stayed until the server's
destroy came out of the buffer.
- Mac library: hides the art (local kill, a mech's wait, "dead", relayed HP 0)
  and disarms the boxes on the same conditions (since 2026-11-10).
- **Web (`inject.js`)** hid the art (`killedArt`) but had **no disarm**. Most
  players are on the web client.
- **Windows module** hid the art at the client's own kill (`local_kills`,
  mechs' `slowdeath`) but had no disarm.

**Fixed:**
- `game/web/barsteak-web-extension/inject.js`: `disarm`, as the Mac library's.
  It runs over the damage boxes after every hurtbox of the frame is known,
  for links that are spent (HP ≤ 0), local kills or server kills. Fields: web
  object damage +56, hitboxdamage +60, has-bits +188 (the Mac layout less 8:
  ownertype +52, HP +64, REMOVETYPE +72). Ships with a server deploy (the
  bookmark); extension installs keep their copy until reloaded (RUNTIME
  not raised here).
- `native/client/windows/barsteak_client.cpp`: `disarm`, from the Windows
  client's own code (DISASSEMBLED `NativeObject::getPlayerDamage` 0x442b40:
  damage +0x38 when has-bit 0x400, else hitboxdamage +0x3c; has-bits +0xbc;
  `MapInfo::calculateTypeDesc` 0x412e70). For links spent or locally killed;
  `BARSTEAK_SKIP_HOOKS=disarm` turns it off. Built (mingw, scratch, not a
  release); `verify_offline.py` passes (24 hooks, 87 symbols). Windows has no
  "dead" control: a teammate's kill keeps art and boxes together until the
  destroy.

**Wire check** (`net_smooth.py`, every run; `check=1` fails on any): after
each world update, every enemy damage box (with a hurtbox n) must have drawn
art linked to n (`invisible_damage`). MEASURED, two clients:
- egy_run: 2,948 and 2,323 box-updates, none without art;
- egy_run boss mech kill (`killers=1`, teammate at 120 ms): 2,743 and 2,697
  box-updates, none without art; no touch after either death packet;
- hive: 606 and 591, none without art.
The client-side hiding and disarming are in the modules; this check proves the
server's links that they key on.

### 14.2 The shield's Reflect (2026-11-11)

USER-REPORTED: "another fix: reflect on shields doesnt work".

- **How the original client reflects** (DISASSEMBLED, Mac 1.14.6):
  - `doShieldBoxes` → `Ironclad::onShieldBlock` 0x1000227b0 → the equipped
    Shield's `Shield::onBlock` 0x10004b5f0;
  - this reflects only if the item's +0xb2 is set, which `Item::applyBoost`
    0x1000456f0 does for StatBoost 52 (STAT_REFLECT);
  - it makes a player-owned `Bullet` "shieldb" in the client's **own** world,
    sent back along the blocked object's motion (its position less its last at
    +0x100/+0x104), with the Shield's own damage scaled.

  So the Reflect is the client's own shot: its hits are credited through that
  client's reports, and other players see it through the peer relay. Nothing
  tells the server. It needs only that the client's own shield takes the shot.
- **Why it broke:** the server-side shield (14.1) ended a shot at the touch.
  Its destroy reached the Ironclad's client in the same server moment as the
  touch, and was applied before that client's shield took the shot: no block,
  no Reflect.
- **Fix** (`retail_player.gd`, `retail_game.gd`): a shot the server's pass
  finds touching an original client's shield is *held*, not ended.
  - Its art goes at once for everyone: a Godot shot's sprites are hidden; a
    kernel shot's row is DRAW false (`TARGET.shield_row`).
  - It hurts no one: damage 0, still present, so it still types as
    DAMAGES_PLAYER.
  - It stays shieldable (REMOVETYPE bit 2) and keeps moving, so the
    Ironclad's client takes it and reflects natively.
  - `SHIELD_GRACE_MS` (300) later it ends (`net_bullet_end(END_SHIELD)`).
  - `BARSTEAK_SHIELD_HOLD=0` restores the end at the touch.
- **Wire check** (`ironclad=reflect`): the synthetic Ironclad reflects as the
  client does, only when the taken shot is still there for it (harmless,
  shieldable). It makes its own "shieldb" toward the nearest enemy and reports
  an enemy it touches 25 HP lower. `check=1` fails unless it could take every
  blocked shot, the server credits a reflect's damage, and the teammates get
  the reflected shot through the relay. The vanish check (14.1) runs too.
  MEASURED, two clients (Ironclad + teammate), 30 s:

| Room | Reflected | Credited damage | Teammate saw | Result |
|---|---|---|---|---|
| egy_run | 17 of 17 | 425 | 17 | PASS |
| est_run (kernel shots) | 10 of 10 | 3 enemies | 10 | PASS |
| hive | 79 of 79 | 1,975 | 79 | PASS |
| egy_run, `BARSTEAK_SHIELD_HOLD=0` | 0 of 24 | — | — | FAILED |

  In efb_run no shot reached the shield in the window.
- **Not verified:** a real Ironclad with a Reflect shield.

### 14.3 The Fabricator's Shielded (2026-11-11)

USER-REPORTED: "some plauyers reported shielded on fab doesnt work sometimes".

- **The original client** (DISASSEMBLED, Mac 1.14.6):
  - `CreatedPlatform::CreatedPlatform` 0x100048f80 makes the Fabricator's
    platform: ownertype 1, terraintype 2, REMOVETYPE 7, damage 0 present.
    With Shielded (a constructor argument) it also sets `isshield` (+0x86,
    has-bit 0x40000000). It is the only place the client sets it.
  - `WorldObject::getBoxes` 0x1000560d0 gives such an object without clip
    shield boxes its **whole rect** as its BOX_SHIELD.
  - `doShieldBoxes` runs for it as for the Ironclad (ownertype 1, +0x86 set)
    and removes REMOVETYPE-bit-2 shots that touch it.
  - No Reflect: the platform has the plain `ClientObject::onShieldBlock`.
- **Why only sometimes:** the server's shield pass (14.1/14.2) knew only the
  Ironclad's boxes. Kernel shots vanished, because the platform removes the
  object itself. A Godot shot (EGY, Hive, the SC Godot fights) lost only its
  vid-less damage box on the Fab's screen: its art flew on through the
  platform on every screen, and a box the shot made afterwards (its box set
  changes with its clip) could still come through.
- **Fix:**
  - `StarBreakServer::get_player_shields` (C++, `starbreak_server.cpp/.h`):
    the client's own reported objects with `isshield`, their rects in mp.
  - `retail_game._state` refreshes them into `RetailPlayer.construct_shields`
    on every report (guarded by `has_method`: an older library just
    skips it).
  - `RetailPlayer.shield_rects` adds them to the Ironclad boxes, so the same
    pass (art hidden at once, a harmless shieldable hold, then the end) covers
    the Fab's platforms; the client's own platform takes the held shot.
  - Needs the library rebuilt (Oracle builds it from source on deploy).
- **Wire check** (`ironclad=fab`: client 0 is a Fabricator with a Shielded
  platform, a 16 × 56 px wall 20 px ahead, toward the nearest hostile).
  `check=1` fails unless the server blocks shots on it, its own platform can
  take every blocked shot, and every blocked shot's art is gone on every
  client. The art is now matched exactly: the server traces each Godot hold's
  art rows (`RETAIL_SHIELD_HELD`, under `BARSTEAK_LATENCY_TRACE`); proximity
  had confused a burst's neighbouring sliver. MEASURED, two clients, 30 s:

| Room | Takeable by the platform | Art judged | Still drawn | Result |
|---|---|---|---|---|
| egy_run | 19 of 19 | 18 | 0 | PASS |
| est_run | 6 of 6 | — | 0 | PASS |
| hive | 76 of 76 | 41 | 0 | PASS |
| egy_run, old library (no `get_player_shields`) | 0 blocks | — | — | FAILED |

  `ironclad=reflect` still passes (egy_run: 17 of 17, 425 credited).

### 14.4 Nothing comes of a shot the shield takes (2026-11-18)

USER-REQUESTED 2026-11-18: "the split bullets shuoldnt leave residue if they hit
an ironclad shield. Also, bullets in egy still explode sometimes if they hit an
ironclad seild, which shouldnt be the case".

Rule: DISASSEMBLED (Mac 1.14.6) `WorldObject::doShieldBoxes` 0x10005a720: the
shield's BOX_SHIELD boxes remove a touching DAMAGES_PLAYER object whose
REMOVETYPE has bit 2. Removed means removed: no burst, no split, no residue.

Causes (both "sometimes"):
- **The hold kept the shot's whole rule.** 14.2's hold (SHIELD_GRACE_MS 300, for
  the Ironclad client's own Reflect) only hid the shot's art. It flew on through
  the shield and the Ironclad, so when it met the floor, a wall or its time in
  those 300 ms it ended its own way: EGY sshotx / scattershotx / smissilex,
  a dronebomb's napalm or mortar blast, grenade pulses; a Hive spirit's two
  slivers and a sliver's residue; a Cathedral lava bomb's burst; a kernel shot
  reported BLOCKED/LIFETIME to its encounter. And the hold's end itself told
  the Hive shots (Godot `_retire`, and the kernel's `fullrun_sc_hive.cpp`
  reason 3) to split / leave sc.sliverx, as r4's session did for 3, 4 and 5.
- **Same-tick crossing.** A shot that crossed the shield's foot and met the
  floor in one world tick ended in its own step, before any shield pass saw it
  (shots step before or after the pass by tree order). At 20 Hz a tick carries
  EGY's shots 6-11 px.

Fix (retail_player.gd `_take`, `shield_takes_end`; `shield_hold` on
EgyProjectile, HiveProjectile, SCShot, WorldObject; ShieldBlock.taken_at_end):
- At the touch the shot's rule ends (spent/disarmed, no step), so nothing can
  come of it; only its boxes stay for the hold, undrawn and harmless, and go at
  its end. A kernel shot's encounter hears SHIELD at once (the same report the
  hold's end sent) and the object holds still; the encounter's own destroy
  waits for the hold's end.
- A shot's own end (EGY `_finish`, Hive `_retire`, SCShot `_finish`,
  WorldObject BLOCKED/LIFETIME/DAMAGES) first asks the shield pass, swept from
  where the last pass saw it; if a shield is on that path it is the shield's.
- A shield's removal (3) makes no slivers or sc.sliverx in the kernel Hive
  (`fullrun_sc_hive.cpp`) or the Cathedral's sniper slivers
  (`fullrun_sc_enemies.cpp`); the Godot Hive pops (`shield_block`,
  `net_bullet_end`). Terrain and players still split / burst.
- Not covered: a kernel encounter that moves its own shot into terrain inside
  one step (it never asks the shield); the native Hive did not show it here.

Checks: `tools/ironclad_shield_clean_verify` (EGY room + Hive room, crouched
Ironclad RetailPlayer, 63 aimed shots per kind, level to 80 degrees into the
floor, then the rooms' own fire) and `tools/ironclad_shield_kernel_verify`
(sc_run@mid_hive, 40 s). Things left behind by shots the shield touched:

| check | before 20 Hz | before 60 Hz | after 20 Hz | after 60 Hz |
|---|---|---|---|---|
| clean_verify (EGY + Hive, native steppers) | 434 of 706 touches | 427 of 733 | 0 of 603 | 0 of 588 |
| clean_verify `--no-native` | | | 0 of 565 | |
| clean_verify `BARSTEAK_SHIELD_HOLD=0` | | | 0 residue (destroy clip shown, as designed) | |
| kernel_verify (sc_run Hive) | 262 of 266 slivers/residue | 245 of 247 | 0 (68 touches) | 0 (63 touches) |

During the hold every taken shot is still published, harmless (damage 0) and
held at 150-250 ms (clean_verify "held"; "not held" 0 at 20 and 60 Hz), so the
Ironclad client's own shield can still take it for its Reflect.
"Before" for the kernel: a scratch copy with these hunks reversed and its own
library build. Control (`BARSTEAK_RETAIL_SHIELD=0`): the shots fly through and
split behind the Ironclad (93 of 245).
