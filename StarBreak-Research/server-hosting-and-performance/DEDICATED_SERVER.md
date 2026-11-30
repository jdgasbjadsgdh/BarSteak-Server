# Hidden server + mission workers (multiplayer rebuild) — HANDOFF LOG

**Status: IN PROGRESS (continued 2026-10-16).** This file is kept current as the
work goes, so another agent can continue. Read "Where it stands" first.

## Windows host startup fixed — 2026-10-20

The friend's `net_server.log` identified the native exit: the hardened Godot
4.7 Windows template rejects a positional scene path (`compiled without support
for path overrides`). `Net.headless_args` now passes that scene only when running
from the editor. Exports boot their embedded main scene and use the existing
`_start_headless_role` scene switch. Both server and worker launches use this fix;
no weaker custom engine or template settings are needed.

The readiness race is also fixed: a public tunnel alone no longer makes
`/copyjoin` available or announces a working host. The owner's authenticated
welcome and a live server are required, in either startup order. Child pipes
retain bounded error output, with join keys and owner tokens redacted.

Validation: startup regressions **22/22**; dedicated WebSocket **18/18** and ENet
**18/18**. A hardened macOS release template reproduced the exact rejected-path
error, then an exported owner/server/worker and a source guest passed **8/8**
integration checks, including authenticated roster and live worker mission data.
Logs: `builds/verification/host-path-fix-20261020/`. The Windows release was rebuilt
at `builds/windows-host-path-fix-20261020/BarSteak.exe` without export errors.
A Windows runtime is unavailable here; the executable still needs a Windows
smoke test. Replace the existing Drive file with this executable to update the
web starting screen's download. No upload was performed. Protocol remains 11.

## Rapid Graveyard victory portal — 2026-10-20

The worker removed its victory portal during a rapid restart, but players kept
their independently spawned copies. `_s2c_respawn` now clears the local portal
and queued old portal notifications before restoring the player. Room and worker
cleanup share `clear_egy_victory_portal`. No new RPC or protocol change is needed.
The victory portal remains usable after a win; entering it starts the next round,
which removes it for everyone. Death-driven rapid resets perform the same cleanup.

Regression checks reproduced **12 stale-portal failures** before the fix and
passed **22/22** afterward, across Normal and Elite Graveyard, repeated rounds,
loading queues and rejected senders. The existing rapid suite passed **58/58**.

## What the user asked (USER-STATED, 2026-10-16)

- "Ur goal should be 200fps for all players."
- "Ur goal should be for the server to be able to host 20 players in different
  missions at good frames."
- On the proposed design: "Yes, build the hidden server plus per-mission worker
  design with the network diet and 20-player cap. I accept that in multiplayer
  my own missions are seen like a guest sees them."
- 2026-11-09 (USER-REQUESTED, the live game's portals): an opening is a new
  instance (`NetHub.missions` keyed `<portal>#<n>`), open to anyone for
  4 minutes, 30 seconds once more than 10 have gone in, at most 40; opening
  takes a key of the mission's zone (`KeyDepository.portal_zone`), spent from
  the opener's own save on the server's word (`Net._s2c_portal_key`). A
  mission keeps running for those inside after its portal shuts, and its
  portal shuts when it empties. `tools/net_portal_rules_verify.tscn`.
- Earlier (2026-10-15) rules still in force: missions are per-portal instances
  (`MISSION_INSTANCES.md`); mission commands for anyone in the mission; `/quick`
  personal; boss line to everyone; "the host should run all the calculations
  that the web player cannot".
- The user hosts **from the Godot editor** (`/hostweb`), friends join from the
  itch.io browser build (`BrowserUpload.zip`), often on Chromebooks.

## Why (measured, see "Measurements")

Godot runs all game logic on one thread. Before this rebuild the host's own
game ran its rendering, its own mission, AND every other player's mission
(background SubViewport rooms) on that one core. Each busy mission costs the
host ~0.5–1 ms a frame; the 200 fps budget is 5 ms; so ~4–5 missions fill it
and 20 cannot fit. The real StarBreak runs its server as a separate program
(C++ server, Lua enemy AI, clients only play + draw; Crunchy blog,
crunchy.com/building-levels-pt-1-creating-enemies.html and
emscripten-a-perfectly-cromulent-compiler.html).

## The design

Three kinds of process, all the same game build:

| role | what it is | started by |
|---|---|---|
| `player` | the game anyone plays — **the host's own game included** | the user |
| `server` | hidden headless program: takes all connections, roster, chat, who is in which room, which worker runs which mission; **runs no fight** | the host's game on `/host` / `/hostweb` |
| `worker` | hidden headless program that runs missions (background rooms, no local player) | the server, on demand (+1 kept warm) |

- Role is chosen by command-line user args: `--barsteak-server`,
  `--barsteak-worker`. Server/worker run `res://scripts/net_headless.tscn`
  (the editor passes the scene argument; exports switch to it internally).
- **Art-free mode**: `BpbLibrary.art_free` (server/worker, headless) returns a
  1x1 stand-in for every atlas page/texture and `page_image` returns null —
  descriptors (animation timing, frames, hitboxes) still load. Cut a worker's
  mission build from ~11.6 s to ~2.3 s and memory 355 → 279 MB.
- **Routing**: players connect only to the server (the public port; browser
  players via the Cloudflare tunnel, which the server process runs). A worker
  is another peer of the server. Worker⇄player traffic (snapshots, hits,
  hurts, drops, titles, exit portals, commands…) uses `rpc_id(peer)` and the
  engine relays it through the server (SceneMultiplayer.server_relay) —
  verified on ENet and WebSocket with `tools/relay_probe.tscn`; the receiver's
  `get_remote_sender_id()` is the true sender.
- **Presence** (each player's position/sprites, 20 Hz): player → server
  (`_presence.rpc_id(1)`), server forwards only to `room_peers(id)` = players
  in the same room + that mission's worker (`net_hub.gd`). Players tell the
  server their room with `_c2s_room(map)` on every map build.
- **Snapshots**: worker → each member, 20 Hz (`SEND_EVERY_FRAMES = 3`), with
  the WebSocket in-flight ack window (player acks to the worker that sent).
- RPCs a worker sends to players are `any_peer` and checked with
  `_from_server_or_mission()` (sender is 1 or the player's `_authority`).
  Players send mission RPCs (`_c2s_hit`, `_c2s_interact`, `_c2s_room_portal`,
  `_c2s_command`, `_c2s_downed`, `_world_received`) to `_authority` (the worker
  running their mission, set by `_s2c_travel(map, seed, authority)`).
- Server ⇄ worker: `_s2w_open(key,map,seed)`, `_s2w_member(key,peer,joined)`,
  `_s2w_close(key)`; `_w2s_ready(key,map,seed)`, `_w2s_moved(key,map,seed)`,
  `_w2s_out(key,peers)`, `_w2s_boss(name,performer)`.
- Owner (host's game): starts the server with `OS.create_process`, joins it on
  127.0.0.1 with an owner token, gets the public join link from the server
  (`_s2c_owner_link`) for `/copyjoin`; `/leave` asks the server to shut down.
  The server shuts down when the owner disconnects (grace) ; workers quit when
  the server connection drops.
- Player cap 20 (`MAX_PLAYERS`); workers don't count. `max_workers` =
  cores − 2 (2..20); past that, missions share the least-loaded worker.

## Where it stands (update this section every step)

### Continuation on Windows, 2026-10-16

The active checkout is `C:/Users/godma/Documents/GitHub/BarSteak`, with the
Godot project under `game/`. The Downloads prototype is historical. Preserve
the existing uncommitted gameplay/save/chat changes in this checkout.

The implementation is further along than the original checklist below:
`net.gd` now has the player/server/worker roles, process launch and parent-pipe
lifetime monitoring, worker authority routing, room-scoped presence and the
20-player cap. `net_headless.gd/.tscn` exists. Protocol is **10**, so earlier
browser uploads are incompatible. The owner's process currently owns the
Cloudflare helper; the hidden server owns the listener and workers.

Fixed in this continuation:

- Send a worker's welcome before assigning missions. Previously a mission
  queued during boot could arrive while the worker was CONNECTING and be lost.
- Drain all waiting mission assignments, including at the worker process cap;
  periodic maintenance also retries assignments after a worker boot timeout.
- Travelling to Home/Eschaton cancels a pending portal request as well as an
  already entered mission.
- Join the completed parent-monitor thread during shutdown.

Verified with the installed Godot 4.7 editor executable:

- Project import/compile completed successfully.
- `game/tools/dedicated_server_verify.tscn`: **18/18 ENet** and **18/18
  WebSocket** checks passed with real owner, guest, server and worker processes.
  Includes shared mission, hit feedback, separate missions/workers, empty
  portal closure and owner shutdown. No public tunnel or real save is used.
- `game/tools/net_hub_queue_verify.tscn`: queued assignments at capacity,
  idle-worker preference and least-loaded-worker selection passed.
- `game/tools/web_multiplayer_security_verify.tscn`: **37/37** passed with
  real WebSocket connections to the hidden server: 20 players admitted, the
  21st rejected, unauthenticated actions ignored, wrong/expired keys rejected,
  and a fresh key after restart. This is an admission test, not a combat load
  benchmark. The test waits for the previous listener to release its port.
- No server/worker/test processes remained after the checks. The completed
  parent-monitor thread no longer produced the cleanup warning in the final run.

Run the integration test from the repository root:

```text
godot --headless --path game res://tools/dedicated_server_verify.tscn
godot --headless --path game res://tools/dedicated_server_verify.tscn -- --websocket
godot --headless --path game res://tools/net_hub_queue_verify.tscn
godot --headless --path game res://tools/web_multiplayer_security_verify.tscn
```

Remaining before calling the rebuild complete: migrate the older tests that
inspect host-local `_missions` or send test RPCs to peer 1 (net_verify,
quick_mode_net_verify, net_world_verify, party_dps_verify, net_perf_probe);
exercise worker failure recovery; measure 20 active
players in different missions and rendered frame times; rebuild matching
Windows/browser exports. **200 FPS and 20 simultaneous active missions are
not yet verified.**

**Windows host build, network 11 (2026-10-17, at the user's request):**
`builds/windows-host-11/BarSteak.exe` (394,478,112 bytes, preset "Windows
Desktop 2": stock 4.7 release template, pack embedded, no encryption -- the
"Windows Desktop" preset names an encrypted template at a macOS path that does
not exist on this PC) with `HOW TO HOST.txt`, zipped for sending as
`builds/BarSteakHost-network11.zip` (301,299,668 bytes). Its embedded pack
holds `net/web_host` (cloudflared for /hostweb), `runtime/manifest.json`, the
hidden-server scene, `net_bullets` and `starting_profile.json`; the editor
binary running it with `--main-pack` started cleanly and passed
`save_code_verify` 210/210 from the exported scripts. **Not run as an exe
here:** every exported BarSteak.exe (the 2026-10-15 one too) crashes at
startup in this tool environment (access violation right after "Failed to
open user://logs/..."), sandboxed or not, so hosting from the exe (it starts
copies of itself headless: `Net.headless_args` passes no `--path` in an
export) was checked by reading the code, not by running it.

Browser delivery rebuilt on 2026-10-16 at the user's request:
`builds/browser-share/BrowserUpload.zip` (201,284,732 bytes, protocol 10).
Export succeeded; the actual Web PCK reported network 10 and a 20-player cap,
passed a 180-frame headless startup and all 630 audio catalogue checks. ZIP CRCs,
root-level index.html, gzip payload equality and refreshed cache signature passed.
No native host helpers or tailnet key were present in the Web PCK. The ZIP is
ready for the owner to upload to itch.io; it has not been published here.
Rebuilt again for the user's requested **Wildfire** start, with the complete
loadout from their save: Ironclad/Duskwing/Fabricator in the bays, all shell
gear, modifiers, boosts, hats, stash and currencies. Existing browser saves
receive it automatically on their next launch, preserving name/settings.
Revision `wildfire-20261016-1` makes this a one-time upgrade; later progress
and shell choices persist. Desktop saves are not upgraded. The actual exported
PCK passed 210/210 save/profile checks, including the automatic upgrade and
subsequent reload. See `SAVES.md`.

### Independent rooms within a mission (2026-10-16)

USER-CORRECTED: using a door inside a mission must move only its user; it
must not teleport the other players. Protocol **10** implements this. Restart
the Windows editor-run host and replace the browser ZIP together.

Each occupied room has its own worker-side `Mission` record/physics space,
members, snapshot IDs, effects and interaction targets. Records share the
portal key, run seed, progression dictionaries and reference transport. Each
room keeps a separate run cursor. The shared Python worker selects the role
on each step and maintains a separate player/event bridge for each role.
The public mission entrance stays fixed for late joiners. Internal doors
move one peer to the existing destination room (or build it once), with a
per-player arrival point. Empty rooms pause intact until revisited; the last
player out closes all rooms. Wipes still consider all players in the mission.
Hit/use requests include their source room so late packets cannot affect a
different room after travel.

Verification: `tools/mission_rooms_verify.tscn` passed **41/41 WebSocket**
checks with real owner, guest, hidden server and workers, including splitting,
reuniting, late joins, shared switches, independent exits, cross-room Sparks
and the shared wipe, plus a boundary return without bouncing. Its 32-check
travel/combat subset also passed on ENet. Standalone Hive/Cathedral hosting
regressions passed **18/18 WebSocket** checks.
Both native Graveyard and reference-AI Frozen Blight were exercised.
`full_run_state_verify`: **9850/9850**; `full_run_cache_verify`: **18/18**
(including starting the shared reference runtime after a native quick boss);
`full_run_worker_verify.py`: **775 exchanges, zero failures** across all six
missions, including interleaved room steps. Full-run doors and shared wipes
are now covered; worker-failure and 20-player performance work remain open.

**Browser build for protocol 11** (enemy shots on the players' games, delta
snapshots, ETL work below): re-exported 2026-10-16 to
`builds/browser-share/BrowserUpload.zip`, replacing the protocol-10 ZIP, and
again 2026-10-17 (201,317,545 bytes) with the optimizations in
`PERFORMANCE.md` (commit 26036ab1; still network 11). Its PCK carries `net_bullets`, `save_code`, `net_hub`,
`net_headless` and `starting_profile.json`, and starts headless without script
errors. Not uploaded anywhere: the owner uploads it to itch.io and re-runs the
game from Godot (both must be network 11).

### Enemy shots flown on each player's game (protocol 11, 2026-10-16)

USER-STATED: "since bullets behave the same for everyone once they are
spawned, just make them client side because they are quite laggy as of now,
for everyone. one issue I can think of is if an ironclad blocks them, but this
can just be done client side too."

`scripts/net_bullets.gd` (class `NetBullets`), as the real game's client moves
server objects by their motion law and finds its own player's damage:

- **Which nodes**: `NetBullets.is_bullet` -- `EgyProjectile` (not the
  player-owned barrel blast), `HiveProjectile`, `HiveResidue`, `SCShot`, and a
  `WorldObject` that is an enemy, has damage, has no hit points, and is no
  solid/use/trigger (`WorldObject.is_net_bullet`: ETL's `lab.sbullet`,
  `lab.bbullet`, `lab.blaser`...). Shootable shots (ETL seekers and brambles,
  which have hit points) and solids with damage (ETL's `lab.crushwall`) stay
  server-side.
- **Worker** (`Net._send_mission`): `NetCapture.capture(..., shots)` collects
  shots instead of recording them. `Mission.bullets` (`NetBullets.Tracker`)
  adds snapshot[5] = [alive ids, records, worker time]. A shot's record
  (position, velocity, acceleration, a straight shot's stop distance found by
  three rays, armour pierce, flags shield/harmful, hit boxes with damage and
  "ends on hit", art) is sent when new, when the shot leaves its line by more
  than 2 px (homing, bounce, launch), when its look or hit boxes change, and
  once a second; and until every player in the room has been sent it
  (`Mission.sent_seq`: a browser skipped by backpressure gets it next time).
  Each kind's `net_bullet()` describes it (EGY in its parent's frame; SC gives
  a velocity only for a plain flight, the tracker measures the rest), and
  `net_bullet_end(reason)` ends it.
- **Stand-ins**: `RemotePlayer.take_damage` ignores a shot source (no
  `_s2c_hurt` for shots). The worker no longer runs stand-ins' shields
  (`send_reflect`/`_s2c_reflect`/`IroncladKit.remote_block` removed).
- **Player** (`NetGhosts.apply_bullets`, `NetBullets.GhostBullet`, group
  "net_bullets"): each shot moves along its line every drawn frame
  (`_process`), on `NetBullets.WorkerClock`, the player's estimate of the
  worker's clock (it jumps ahead with a worker that catches up after a slow
  frame and is pulled back only gently). Corrections are blended out over
  ~50 ms. Each physics step its hit boxes, swept from the last step, are
  tested against this player's hurt boxes (`PlayerHurt`) and the player's own
  `take_damage` applies the hit (invulnerability, armour, /nohit as before).
- **Shields**: `IroncladKit.SHOT_GROUPS` and `FabricatorConstruct` include
  "net_bullets": the player's own shield or construct removes the copy, makes
  the Reflect here, and reports it (`Net._c2s_bullet_used`, END_SHIELD); the
  worker ends its shot (`net_bullet_end`) so everyone sees it go. Another
  player's shield as drawn here (`RemotePlayer._physics_process`,
  `GhostBullet.block_for_remote`) hides the copy at once. A WorldObject that
  ends when it hurts (removetype bit 4) is reported the same way (END_HIT).
  The worker checks the reporter is within 320 px of the shot.
- **Not changed**: solo play (the shots are the real nodes); world shots stay
  not shield-removable, as in solo play (WorldObject shield removal is not
  ported).

Verification (`tools/net_bullets_verify.tscn`, real owner + hidden server +
worker): Hive **12/12** ENet and WebSocket (repeated), Cathedral **12/12**
ENet and WebSocket: shots arrive as GhostBullets only (none doubled as
snapshot sprites), move every 10 ms at their speed (measured 112..141 px/s
against 122), hurt the player on its own game with **0** worker hurts, a
shield here hides the shot at once, the worker hears and ends it. ETL boss
(`--map=etl_run --quick`) **6/6**: its shots arrive and fly smoothly (220
px/s); the hit checks are skipped there because the crushing wall keeps a
player who stands still hurt and immune. The native Graveyard does not fire
at a player who stands at the spawn (offline too), so the tool cannot reach
its shots without playing the fight. Regressions after the change:
`dedicated_server_verify` 18/18 ENet and WebSocket, `mission_rooms_verify`
41/41, `net_hub_queue_verify`, `web_multiplayer_security_verify` 37/37.

### ETL lag: world objects and delta snapshots (2026-10-16)

(The next round, 2026-10-17 -- the Cathedral's shots, more ETL, the
Graveyard's mobs -- is in `PERFORMANCE.md`.)

USER-REPORTED: "etl is still really laggy so try to optimize." Measured with
`tools/etl_perf_probe.tscn` (offline, headless: scripts and physics, no
drawing) and `tools/net_bullets_verify.tscn -- --map=etl_run --quick
--client-cost` (a player's game on a real hidden server). This PC, debug.

The Elite Temple of the Lost's boss room has 256 `WorldObject`s, 204 of them
the boss's arm segments (`lab.barmsegment`, each chained to the next by a
`relativeto` + `lerp` or point `to` motion law). Other rooms have tens.

| | before | after |
|---|---|---|
| boss room physics step (offline / worker), p50 | 4.94 ms + 3.6 ms art every drawn frame | 5.37 ms, art included (~2.4x less CPU a second at 145 frames/s; far more at 200) |
| a player's game applying one snapshot of it | 4.65 ms (20 a second) | **0.83 ms** |

What changed:

- `WorldObject._place_art` runs once a physics step (end of
  `_physics_process`), not every drawn frame. What comes from the props alone
  (shown, anchor, turn, facing, the pose's states) is recomputed only after
  `set_props`/`_refresh_visual` (`_art_dirty`) or for a blinking pickup or a
  portal; the pose's state pick is cached (`_pose_*`, `ClientAnim.for_pose`'s
  logic).
- `WorldObject._hurt_players` returns before working out rig boxes when the
  object deals no damage, or when no player is within its clip's farthest HIT
  box (`_hit_reach`, cached per clip, either facing) plus the player reach.
- Motion: `_key_object` calls `WorldHost.get_object` directly (no by-name
  `has_method` per step), `lerp` is its own function with inline integer
  division (GDScript's int `/` truncates toward zero as `ClientMath.cdiv`;
  checked), and the position is set without building a Rect2.
- **Delta snapshots** (`NetCapture.Delta`, `NetGhosts.apply_delta`):
  snapshot[6] = every record alive (`kind << 32 | id`, tree order), snapshot[1]
  = only the records that changed. A playing sprite whose clock only ran on is
  not "changed" (the player's copy plays it too) unless it drifts by more than
  70 ms; a `WorldObject`'s art (stepped by the object, `playing` false) is sent
  as playing + looping so the copy animates itself. Every record is sent again
  once a second (staggered by id), and a changed one stays in every snapshot
  until each player in the room has been sent one carrying it
  (`Mission.sent_seq`, shared with the shots). `NetGhosts.apply` (full
  pictures) is unchanged for players' own effects and tools.
- `NetGhosts`: an unchanged record is passed over; a parent's inverse is
  worked out once a picture; smoothing skips copies already in place; a
  sprite record showing the same look only re-syncs its clip's time; a
  receiver's groups are set only when they change.

Not done (ideas): the ETL boss step is still ~5 ms offline (per-object
GDScript cost of 200+ objects; a WorldHost loop stepping all objects in one
call would save the per-node dispatch); a worker could send far-off objects
less often (interest management); `full_run_*`/`net_world_verify` style tests
still need migrating to the hidden server (see above).

### Original implementation checklist (historical)

- [x] Measurements and design (this file).
- [x] `BpbLibrary.art_free` (scripts/bpb/bpb_library.gd).
- [x] `scripts/net_hub.gd` — server bookkeeping (workers, missions, rooms,
      presence routing, status lines). Not wired into Net yet.
- [ ] Net (`scripts/net.gd`): roles, server entry (`_serve`), worker entry
      (`_work`), owner launch (`host`/`host_web` → `_start_server`), hello for
      worker/owner, presence via server, travel via hub, mission-authority code
      gated on `_runs_missions()` (worker) instead of `state == HOSTING`,
      `any_peer` + checks on worker→player RPCs, `_authority` on players.
- [ ] `scripts/net_headless.tscn` (+ .gd): the server/worker scene.
- [ ] Remove the in-process host mode (host running missions in its own Room /
      background rooms, `_host_enter_background`, `_host_leave_to_background`,
      `_open_local`, Room.adopt_as_local/release_to_background/discard_as_local)
      — workers reuse only the background-room code.
- [ ] Tests: `tools/net_verify.gd` (owner + guest; owner spawns server+workers),
      `quick_mode_net_verify`, `net_world_verify`, `party_dps_verify`,
      `web_multiplayer_security_verify`, `tools/net_perf_probe` (20-player
      scenario: many headless guests in different missions).
- [ ] Docs: MISSION_INSTANCES.md, WEB_MULTIPLAYER.md, README, this file.

## Measurements so far (this PC, debug runs)

- Rendered, vsync off, host's game before the rebuild: alone in a Graveyard
  445 fps (p99 3.0 ms); a guest in the same Graveyard 386 fps; host in
  Eschaton with a guest in a background Graveyard 254 fps (p99 4.2 ms); over
  the browser (WebSocket) transport spikes to 9–16 ms. Idle Eschaton 287 fps.
- Snapshot capture ~0.6–0.8 ms per send for a Graveyard; a client hit costs
  the host 0.1–0.4 ms.
- Headless `Performance.TIME_PROCESS` is NOT per-frame wall time (it read 7.9 ms
  on a 3.7 ms frame) — use real frame deltas in a rendered window, or uncapped
  frames/s, not that monitor.
- Worker (headless, art-free): boot ~3.5 s, mission build ~1.9–2.9 s, memory
  ~250–320 MB, keeps 60 physics steps/s idle.
- Gotchas: windowed test runs need `--no-persistence` BEFORE `--` (engine arg),
  or they use the real save (`PlayerStats._persistence_disabled`). The tool
  sandbox here cannot launch the exported exe (segfaults before opening its
  log); test with the editor binary.

## Tools added for this work

- `tools/net_perf_probe.tscn` — two-process host/guest frame-time probe
  (`--scenario=idle|solo|same|other|both`, `--websocket`, `--ab=`), prints
  `FRAMES` (avg/median/p99/worst/over-5 ms) and Net `perf_usec` costs.
- `tools/worker_boot_probe.tscn` — a worker's boot/build time and memory.
- `tools/relay_probe.tscn` — engine relay check (server + two clients).
- `tools/process_census.tscn`, `tools/process_drift.tscn`,
  `tools/profile_server.gd` — investigation tools (headless timings proved
  unreliable; kept for reference).
- `Net.perf_usec` — host-side timers (presence, snapshots, client hits), and
  on a player `world_apply` / `world_apply_count` (snapshot application).
- `tools/net_bullets_verify.tscn` — shots flown on the player's game (see
  "Enemy shots"); `--map=`, `--quick`, `--websocket`, `--client-cost` (a
  player's snapshot cost in a room), `--approach`, `--trace`.
- `tools/etl_perf_probe.tscn` — a room's physics-step cost offline
  (`--map=etl_run@boss@default`, `--profile` lists its world objects by kind).
