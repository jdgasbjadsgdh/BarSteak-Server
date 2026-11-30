# Mission rooms in their own processes (2026-11-14): design, and the SC prototype

USER-APPROVED 2026-11-14 (relayed by the main session): "Yes, spread rooms
... give each sc it's own core in particular." Goal: mission instances run in
their own server processes on the 8-core VM's idle cores, so the hub
(Eschaton) stays smooth; first each Star Cathedral instance (sc_run / esc_run:
its boss and every room of that instance), then the other mission instances,
boss rooms first. This is the design to settle before building it.

## What the numbers say (MEASURED 2026-11-14)

- Live journal, 24 h: at most **8 mission instances open** at once, at most
  **6 with players** (3 of them SC/ESC); with players: median 2, p90 4.
- One server process on this Mac: 4.8 s from launch to READY (Eschaton's
  build 0.3 s of it); idle after READY 438 MB RSS; with an SC boss room
  ~0.7 GB static memory, 1.19 GB peak RSS after four boss rooms. Live: the
  hub 2.87 GB RSS, a web Singleplayer server 0.62 GB; the VM has 16 GB, 11.5
  available.
- So 4-6 room hosts cover the live peak; at ~0.6-1.0 GB each that is 3-6 GB.
  A host must be started (and warmed) before anyone needs it: a cold start
  plus a first build is 5-6 s here.

## Architecture

```
            original client (TCP, RC4)                 internal links (loopback, plaintext, framed)
 player ───────────────────────────────▶ HUB process ◀───────────────────────▶ ROOM HOST 1 (an SC instance)
                                         - public port, admission, cipher        ROOM HOST 2 (EGY instance)
                                         - Eschaton, Home, hubs                  ROOM HOST 3 (spare, warm)
                                         - portals, social, saves registry       ...
                                         - relay thread for remote sessions
```

- The **hub** is today's server: it keeps every player's TCP connection,
  admission (--max-per-ip, owner/admin rules), Eschaton, Homes, portals and
  gate rotation, chat between hub players, social (friends, factions, tells,
  announcements), the profile registry, bots, the perf log.
- A **room host** is the same Godot project and server scene started with
  `--room-host=<link>` (new): no public port, no Eschaton, no saves of its own
  choosing; it hosts **one mission instance** (all rooms of that instance,
  `"<map>@<role>#<n>"`), so everyone in one instance is in one process (co-op,
  damage pools, callouts, group arrival unchanged). SC/ESC instances always
  get a host of their own; other instances get one while hosts are free, else
  share a host, else stay in the hub (today's behaviour).
- The unit of placement is the **instance**, decided by the hub where it
  decides instances today (`_instance_for`, portals, `/map`, rejoin).

## How a connection moves (client-transparent)

Options considered:

| | hub proxies (recommended) | socket handed to the host (SCM_RIGHTS) | client reconnects |
|---|---|---|---|
| client changes | none | none | the module on Mac/Windows/web, re-published |
| what the player sees | the normal travel | the normal travel | a reconnect + travel |
| a host crashes | the hub still holds the session and the RC4 state: the player is put back in Eschaton | the cipher state dies with the host: disconnect | disconnect |
| hub stalls | must not delay rooms: relay on its own thread | no effect | no effect |
| cost | a relay thread, ~25 KB/s per player both ways | fd passing + a raw POSIX socket layer in the host | auth tokens, module work |

**Recommended: the hub proxies.** Inside a session today a travel is
`LoadPVid (21) -> ack 22 -> CreateWorld (10) -> ack 11 -> Delta{createplayer}`
(`StarBreakServer::send_world` / `send_player`). The host performs exactly
that sequence for a player it is handed; the hub forwards the frames, so the
client sees a normal travel and nothing else.

- **Relay, natively, on a thread of its own** (in `StarBreakServer`): for a
  relayed session the hub decrypts the client's frames and passes them to the
  host's link, and encrypts the host's frames to the client, without the
  hub's 60 Hz frame (a relay in `_process` would add up to 16.7 ms each way
  and freeze every room through any hub hitch). The client's RC4 state never
  leaves the hub.
- **Link protocol** (one TCP/Unix connection per host, frames tagged with the
  session id): `ATTACH(session, state)`, `FRAME(session, type, payload)`,
  `DETACH(session, destination, character)`, `EVENT(kind, data)` (both ways:
  chat/tells/announcements/admin effects), `HEALTH`. `ATTACH` carries what the
  hub knows about the player: character (the server's copy incl. account
  props), account name, save key, module info, network, admin/owner/semi
  flags, faction, quick mode, destination and arrival (group, rejoin).
- **Entering**: the hub saves and releases the player's profile (below),
  marks the session relayed, sends `ATTACH`; the host creates the session
  already past Connect/Joined/descriptions (no second `Joined`), and travels
  it in: its LoadPVid/CreateWorld/createplayer go straight to the client.
- **Leaving** (to Eschaton, Home, another instance, or a disconnect): the host
  saves/releases the profile, sends `DETACH` with the character and the
  destination; the hub takes the session back and travels it as today.
  Frames of the old room still in flight are already ignored by phase
  (`message()`: "Frames already in flight from the previous room").
- **Crash**: the link closes; the hub takes every relayed session of that host
  back to Eschaton with a chat line, from the last character it was sent (or
  its own copy), and restarts the host. Today a crash ends the whole server.

## What stays shared, and who owns it

| state | owner | how |
|---|---|---|
| saves (profiles) | exactly one process at a time per profile | the hub saves and releases (`profile_file` cleared, as the in-process takeover does) before `ATTACH`; the host attaches the file; on leave the host saves and releases before `DETACH`. A lease in the hub's registry; never two writers. **Coordinate with the item-loss session (local_3bf4be09), which is fixing save races now: build on its fix, not beside it.** |
| character (kit, MK, keys, XP, shells, inventory) | with the player's process | travels in `ATTACH`/`DETACH`; kit reports (MT128/129/132) go to whoever holds the session |
| room chat | the room's process | already room-local (`_text` sends to players in the same room) |
| tells, faction chat, announcements, friends/online, factions, semi-admins | hub (`retail_social.gd`, single writer of its files) | the host forwards those commands as `EVENT`; the hub delivers to any session (hub or relayed) |
| admin commands | split | room-scoped (`/rapid`, `/nohit`, `/set turrets`, `/kill`, `/spawn`, `/scboss`, `/roomlock`, `/heal` `/hurt` `/revive`, `/give` to self ...) run in the host; player-targeting or global ones (`/tp`, `/tphere`, `/kick`, `/announce`, `/map` to elsewhere, `/bot`, `/link`, owner/admin management) in the hub. The hub sees every PlayerText first and routes by a table; an unknown one goes to where the player is. |
| portals, gate rotation, entries, crowd timer, keys to open | hub | unchanged; entries counted when the hub relays a player in |
| groups entering together (GroupArrival), rejoin (`_left_rooms`) | hub | the hub picks the instance, so a group lands in one host |
| callouts, mission score, top-5 key grant, boss defeated | host | the result changes characters (go back in `DETACH`); server-wide messages go to the hub as `EVENT` |
| /roomlock | host (it is per room) | |
| perf chests | Eschaton's: hub; `/spawn chest perf` in a mission: host | |
| bots | hub | a RetailBot is a real session over 127.0.0.1, so it is relayed like any player and follows its owner in |
| --max-per-ip, server full | hub | counts sessions, relayed or not |
| SERVER_PERF | each process | each logs its own line, tagged with the host |

## Pool and lifecycle

- `--room-hosts=N` on the hub (systemd unit; **0 = today's single process**).
  The hub starts N hosts at boot (`OS.create_process`, `--parent-pid` so they
  die with it, logs to the journal prefixed by host), each listening on a
  loopback port or a Unix socket; each warms up (loads, and builds and closes
  one SC boss room and one EGY boss room: first-build costs are 0.5-1 s).
- A new instance takes a warm idle host (SC/ESC always alone). When its
  instance closes (`_close_empty_rooms`), the host resets and becomes idle
  again; after K instances or above a memory mark it is recycled (stopped and
  a fresh one warmed in the background). Spares: keep one warm host idle.
- Out of hosts: a non-SC instance shares the least-loaded non-SC host, or
  runs in the hub as today.
- Sizing for this VM (8 cores, 16 GB): hub + web bridge + its Singleplayer
  servers + 5 hosts, ~4-5 GB more than today.
- deploy.sh / systemd: one unit as now; the default control-group kill takes
  the hosts with the hub; nothing new to deploy beyond the checkout.

## Singleplayer

Untouched: `--room-hosts` defaults to 0, and every new path is behind it.
The desktop launchers and the web bridge's private servers run as today.
The Windows/web client libraries need no new native class unless they run
`--room-hosts` (they never do).

## Changes (where)

- `native/src/starbreak_server.{h,cpp}`: relayed sessions (relay thread,
  link protocol, attach/detach, crash takeover); host mode (sessions created
  from `ATTACH`). Other sessions edit this file (peer-avatar is done):
  coordinate before each edit; a new `room_link.{h,cpp}` keeps most of it
  apart.
- `game/server/retail_game.gd`: placement in `_instance_for`/`_travel`, the
  command routing table, `EVENT` handling, host mode (no Eschaton, one
  instance, detach on leaving). Other sessions edit it (Toaster, item-loss):
  small hunks, a new `room_hosts.gd` for the pool and the routing.
- `game/server/starbreak_host.gd`: `--room-hosts`, `--room-host`.
- `research/tools/oracle/barsteak.service`: `--room-hosts=5` once proven.
- Tools: `room_host_wire_check.py` (travel in/out, co-op of two players in
  one host, profile handoff with no item loss, chat/tells across processes,
  admin routing, bots following, host crash back to Eschaton), and a load run
  measuring the hub's frame with several SC and boss instances.

## Plan and estimate (focused session time)

1. **Prototype, SC only** (4-5 days): link + relay thread, attach/detach,
   profile handoff, host mode for an sc_run/esc_run instance, room chat,
   crash takeover; wire check with synthetic clients; measure the hub's frame
   with 2-3 SC instances in hosts.
2. **All mission instances** (5-7 days): pool with warm spares and recycling,
   placement for every portal/`/map`/rejoin/group path, command routing,
   social/announcement/score events, bots, the remaining wire checks
   (extra_shells, evq_run, roomlock and friends through hosts).
3. **Hardening and live soak** (3 days): restart/crash drills, memory marks,
   a live trial behind the switch (`--room-hosts`), SERVER_PERF per process.

About **2.5-3 weeks**; risk high (sessions, saves and commands cross a
process boundary). Each phase ships behind `--room-hosts` (0 = as today).

## Decisions for the user

- RAM: ~4-5 GB more on the VM for 5 warm hosts (it has 11.5 GB free).
- A host crash sends its players back to Eschaton (today the whole server
  stops).
- Pool size (5 suggested from the live peak of 6 occupied instances).

## Phase 1 built: the Star Cathedral prototype (2026-11-14, not deployed)

USER: "Start the SC prototype". Off unless the hub runs with `--room-hosts=N`.

What is built:
- `native/src/starbreak_server_rooms.cpp` (new) + small hooks in
  `starbreak_server.{h,cpp}`: the link (loopback TCP, framed; HELLO, ATTACH,
  FRAME, DETACH, GONE, EVENT), the relay (hub: a relayed session's frames go
  to its host, the host's frames come back ciphered; the hub sends a relayed
  client nothing but chat), host sessions without a socket, the save handed
  over (the hub writes it and lets go at ATTACH, the host writes it and lets
  go at DETACH), a lost host's sessions back to the hub from their saves.
  Methods: `link_open`, `link_status`, `relay_begin`, `relay_detach`,
  `get_attach_state`, `link_send_event`; signals `relay_returned`,
  `link_event`, `link_lost`.
- `game/server/room_hosts.gd` (new): starts N hosts (`--room-host=<port>`,
  `--parent-pid`, the hub's saves and admin options), links them, restarts a
  host that dies, places an instance on a free host (`MAPS`: sc_run, esc_run;
  `BARSTEAK_ROOM_HOST_MAPS` for others, `BARSTEAK_ROOM_HOST_PORT` the first port,
  default the hub's port + 1000).
- `retail_game.gd`: the hub relays a trip into a placed instance
  (`_relay_travel`) and takes a returned one back (`_relay_returned`); a host
  (`_host_mode`) builds no Eschaton, travels a handed session into its
  instance (`_host_joined`), hands back any trip out of its mission
  (`_host_leaves`), reports its instance closed (the hub closes its portals),
  and forwards social commands and faction actions to the hub. `online_ids()`
  (tells and announcements reach relayed players; `retail_social.gd`, 4 lines).
- `starbreak_host.gd`: `--room-hosts`, `--room-host`.
- `research/tools/wire/room_host_wire_check.py` (new).

Checks (this Mac, the checkout, new macOS debug library): `room_host_wire_check`
PASS 20/20 (relayed in, the host's CreateWorld/CreatePlayer and ~18 Deltas a
second, two players in one instance on one host, room chat in the host, tells
both ways, `/keys all 7` in the Cathedral back with the player and in the
save the host wrote, back in Eschaton, a killed host's player back in
Eschaton with a message, the host restarted and used again, no client or
script errors). With hosts off: boot clean, `extra_shells_wire_check`,
`evq_run_wire_check`, `roomlock_wire_check` PASS, `publish_rows_native_verify`
125/125. The previous library with `--room-hosts=2`: boot clean, no hosts
(the native methods are tested for).

Measured, the same 9-player load (synthetic clients with combat replies; 3 in
Eschaton, 2 in the SC boss, 1 in the ESC boss (same instance: the Elite
Cathedral is the Cathedral's mission), 1 each in the EGY, EST and ETL
bosses), the server's own SERVER_PERF (10 s windows, 40 s), two runs each:

| | hub fps | hub busy ms/frame avg / p95 / max | frames over 16.7 ms per 10 s |
|---|---|---|---|
| one process (today) | 38.5 / 55.7 | 29.4 / 60.9 / 292 ; 15.8 / 26.8 / 119 | 250 / 289 |
| `--room-hosts=5`, SC/ESC, EGY, EST, ETL instances each on a host | 59.9 / 60.0 | 2.5 / 4.9 / 135 ; 2.2 / 4.6 / 5.1 | 0 / 0 |

Each host meanwhile: 2.1-4.6 ms a frame at 60 fps (the ETL boss's the most),
the spare 0.1. Memory under that load: the hub ~0.3 GB, the SC host ~1.05 GB,
ETL ~0.5, EGY/EST ~0.3, an idle host ~0.24 GB.

Not done yet (phase 2):
- The relay runs in the hub's frame: a host's frame waits up to one hub frame
  (<= 16.7 ms) on its way to the client (estimated, not measured). A relay
  thread removes that.
- Only the Cathedral is placed by default; the boss rooms are one setting away
  (measured above) but not checked one by one (their wire checks through a
  host).
- Commands that name a player elsewhere (`/tp`, `/tphere`, `/kick`, `/give
  <name>` ...), friends' online lists (RetailFriends reads `locations`),
  server-wide messages a host makes (boss callouts, Cathedral announcements:
  only its own players hear them), bots following their owner into a host,
  rejoining a relayed instance after a disconnect: not routed or not tested.
- Hosts do not pre-build their maps: the first SC room of a fresh host takes
  ~1 s, which stops only that host.
- `barsteak.service` unchanged (`--room-hosts` not set): nothing changes live
  until it is.
- native/src changed: the client libraries (Mac release, Windows, web) need a
  rebuild for Singleplayer to carry the new code (they never use it; the old
  ones run unchanged).

## Step 2 built: every mission instance on a host (2026-11-14, not deployed)

Decisions (the main session for the user: the design as written, 4-5 GB for
warm hosts, a host crash sends its players back to Eschaton, a pool of 5,
configurable; and "make the reasonable call yourself"):
- Placement (`room_hosts.gd` `place`): every mission instance. A Cathedral
  instance (sc_run; esc_run is the same mission) gets a host of its own; any
  other takes a free host only while another stays free for a Cathedral, else
  shares the least busy host without a Cathedral (up to 3), else the hub plays
  it. `BARSTEAK_ROOM_HOST_MAPS` limits it to some missions.
- An instance entered by a player who owns bots (or by a bot) stays in the
  hub: RetailBot sessions follow their owner only within one process. Bots
  added while the owner is on a host wait in the hub.
- Moves between players (`/tp`, `/tphere`, `/bring`) typed anywhere are done
  by the hub: into the host beside the anchor, out of a host to the anchor
  (in the hub or another host), or within one host by that host.
- Callouts (a boss falls) reach everyone on the server, from any host.
- Friends' online lists (RetailFriends) and tells include players on hosts
  (`online_ids`; native/src/retail_friends.cpp, 2 lines).
- A host refuses `/opensc`, `/fillkeys`, `/closesc` (Eschaton's) and
  `/set name` (names are kept unique by the hub): "That command works in
  Eschaton."
- A rejoin after a disconnect goes back into an instance a host still plays.
- A login whose save a host holds is refused with 13 (RC_ACCOUNT_IN_USE); a
  silent relayed holder is ended so its host writes the save (aligned with the
  item-loss session's attach_profile rules, RELOG_PERSISTENCE.md).
- A free host above 1.4 GB (its own report as an instance closes) is
  restarted (`RECYCLE_MB`; not exercised: hosts here stayed under 1.1 GB).

Checks: `room_host_wire_check` 26/26 PASS (step 1's 20 plus: P1 /tp P3 into
her host; P2 /map egy on another host; P1 /tphere P2 from host to host; the
Cathedral's callout heard in Eschaton and on the EST host; a new login of P3
rejoins her EST instance on its host). With hosts off: boot clean,
`extra_shells_wire_check`, `evq_run_wire_check`, `roomlock_wire_check` PASS,
`publish_rows_native_verify` 125/125; the previous library with
`--room-hosts=5`: boot clean, no hosts.

Measured (9 players: 3 in Eschaton, 2 SC boss, EGY, EST, ETL, EUB bosses;
combat replies; 10 s windows, 40 s; defaults, `--room-hosts=5`): placed SC on
host 0 alone, EGY 1, EST 2, ETL 3, EUB shared onto host 1, host 4 kept free.

| | hub fps | hub busy ms/frame avg / p95 / max | frames over 16.7 ms per 10 s |
|---|---|---|---|
| one process | 58.6 | 13.5 / 23.5 / 33 | 258 |
| 5 hosts | 59.8 | 2.6 / 5.5 / 91 | 2 |

Hosts: 1.6-4.6 ms a frame each (the spare 0.2).

Still open:
- The relay runs in the hub's frame: up to one hub frame (16.7 ms) more
  between a host and the client each way (estimated, not measured). A relay
  thread is the fix; not built.
- Deploy: `barsteak.service` needs `--room-hosts=5` (ports 3048-3052 on
  loopback, from the hub's 2048); nothing else changes. The hosts' log lines
  share the journal (their own PIDs; SERVER_PERF lines say ROOM_HOST <port>).
- native/src changed (starbreak_server.{h,cpp}, starbreak_server_rooms.cpp,
  retail_friends.cpp): the client libraries need a rebuild for Singleplayer.

## First deploy (2026-11-14): the Cathedral only, switchable

The main session's schedule: deploy the checkout with 5 hosts ON for SC/ESC.
- Default placement is now the Star Cathedral alone (sc_run, esc_run);
  `BARSTEAK_ROOM_HOST_MAPS=all` places every mission (step 2, checked by
  `room_host_wire_check`, which sets it), `=a,b` those missions.
- The number of hosts: `--room-hosts=N`, else `BARSTEAK_ROOM_HOSTS=N` from the
  environment (systemd's /etc/barsteak.env). `deploy.sh` writes
  `BARSTEAK_ROOM_HOSTS` from `$BARSTEAK_ROOM_HOSTS`, else the git-ignored
  `builds/oracle/room-hosts` (5), else 0. `barsteak.service` is unchanged.
- Ports: hub port + 1000.. (3048-3052 for 2048), bound to 127.0.0.1: no
  firewall change.
- Off, fast, on the VM: `BARSTEAK_ROOM_HOSTS=0` in /etc/barsteak.env, then
  `sudo systemctl restart barsteak` (one process again). At the next deploy:
  `echo 0 > builds/oracle/room-hosts` (or `BARSTEAK_ROOM_HOSTS=0 deploy.sh`).
- Save race (the item-loss session's review): a relayed session that ends at
  the hub keeps its save held (`released_pending`) until its host says it
  wrote it (link kind SAVED) or 60 s pass (`ROOM_SAVE_WAIT_MS`); a login of
  that account meanwhile is refused (13). relog_persist_wire_check phase H4.

What to watch in the journal after the deploy:
- start: `ROOM_HOSTS 5 ports 3048-3052 missions sc_run,esc_run`, five
  `ROOM_HOST_START`, five `ROOM_HOST_MODE` (the hosts), five `ROOM_LINK_READY`
  (the hub, within ~10 s);
- use: `ROOM_HOST_PLACED i instance n sc_run`, `RETAIL_RELAY`, `ROOM_HOST_ATTACH`,
  `RETAIL_HOST_JOIN`, then `RETAIL_HOST_DETACH` / `ROOM_RELAY_RETURN` /
  `RETAIL_RELAY_BACK` on the way out, `RETAIL_HOST_INSTANCE_CLOSED #n memory M MB`,
  `ROOM_HOST_FREE`;
- frame cost: the hub's `SERVER_PERF` lines (no prefix) and each host's
  `ROOM_HOST <port> SERVER_PERF` lines (every 60 s);
- switch it off on: `ROOM_HOST_LOST` / `ROOM_HOST_EXITED` more than once or
  twice (a crash loop), many `RETAIL_RELAY_BACK ... (room host lost)`,
  `ROOM_LINK_OVERFLOW`, `SCRIPT ERROR` from a host's PID, one account's
  `STARBREAK_PROFILE_IN_USE ... a room host is still writing it` going on
  past a minute, a `RETAIL_HOST_DETACH <id>` not followed by a
  `RETAIL_TRAVEL <id>` from the hub (a player stuck between processes), or
  players reporting the Cathedral not loading.

## Boss rooms on hosts, checked (2026-11-14, after deploy-snap20; not deployed)

Live since deploy-snap20 (23:46 UTC, the main session): 5 hosts linked, 0
errors, 0 lost hosts, 5 relays into sc_run@boss#5 and 4 ordinary returns; the
instance closed at 643 MB.

The most farmed bosses, through hosts: `research/tools/wire/room_host_tour_check.py`
(new; `--room-hosts=5`, `BARSTEAK_ROOM_HOST_MAPS=sc_run,esc_run,egy_run,est_run,
hulk_normal,etl_run,efc_run,evq_run`): for each of EGY, EST, the normal
Graveyard, ETL, EFC and EVQ: P1 /map placed on a host and played there
(CreateWorld, CreatePlayer, ~21-24 Deltas a second), P2 /tp P1 in the same
instance on the same host, their hits credited on the host (destroys and
damage seen), both back in Eschaton, the instance closed and its host free:
PASS 38/38. With `BARSTEAK_ROOM_HOSTS=3 BARSTEAK_ROOM_HOST_MAPS=all`:
`evq_run_wire_check` (relayed into the EVQ run), `roomlock_wire_check`,
`semi_admin_wire_check`, `extra_shells_wire_check` (with its restart) PASS.

Fixed on the way: a host printed STARBREAK_SERVER_READY too, which tools (and
deploy.sh's journal wait) read as the hub's; hosts now print ROOM_HOST_READY.

Next deploy (the user's OK first): `BARSTEAK_ROOM_HOST_MAPS` is written by
deploy.sh from `$BARSTEAK_ROOM_HOST_MAPS`, else the git-ignored
`builds/oracle/room-host-maps`, else empty (the Cathedral alone). For the
farmed bosses: `sc_run,esc_run,egy_run,est_run,hulk_normal,etl_run,efc_run,evq_run`
(or `all`). Memory: one host played all six bosses in turn and grew 374 ->
807 MB (it keeps every run it generated); RECYCLE_MB (1400) restarts a free
host past that.

## What a host cannot tell for itself (2026-11-15)

Live since 02:37 UTC with every farmed boss on a host. USER-REPORTED that
night: "/home doesn't work anymore ... it says unknown command" and "I didnt
get spawned with players when joining a map". One cause behind both, and
behind three more found by an audit of the same kind:

- **A handed session has no socket in the host** (`get_address` is empty).
  Every owner/admin/semi-admin test by address failed there (--owner-ips,
  the /owner claim, --admin-ips, the loopback web accounts, semi-admins by
  network): the owner was a nobody in a host ("Unknown command"). The
  playback buffer (`_client_buffer_ms`) took every remote client for one on
  the server's machine (40 ms, not 150), shortening the kill latency and the
  press window there.
- **A host has no Eschaton portals.** GroupArrival's portal test (the
  portal's entrance) never matched, so the Star Cathedral's joiners started
  at the spawn, not with the group. An empty instance closed a second after
  its last player left (the hub keeps it while its timed portal is open),
  closing the hub's portal: a player who went Home to restock lost the run.
  A wipe marked no portal (the host's `_mark_wipe` found none).
- **/invis** lived in the hub's `hidden` only.

Fix (`retail_game.gd`, `retail_social.gd`, `room_hosts.gd`): the hand-over
state carries the hub's answers -- `rights` {owner, admin, semi} (read by
RetailSocial `_handed_right`), `group_entry` (`_group_entry_trip`; the host
asks GroupArrival with the bare mission id, `_group_probe`), `address`
(`_address_of`), `hidden`, `portal_hold` -- and the hub tells a host when its
portal's hold on an empty instance changes (EVENT `portal_hold`,
`_sync_remote_holds`); a host reports a wipe (EVENT `wiped`). DETACH carries
`hidden` back. Tool: `research/tools/wire/room_host_rights_check.py` (two
clients, every mission on a host: the owner by verified account, a group
arrival through the Cathedral's portal, /home refused to a nobody and the
owner's working, /invis across the hand-over, an empty EFB instance kept
while its portal is open and re-entered, a wipe reaching the hub's portal).

### Second audit (2026-11-15, after the deploy of snap21)

USER-REPORTED: "when players are in a map, doing /who doesnt work", then
"find everything that the updates have broken and fix them". Each of these
read state only the hub has, from a host (or only the hub's own players):

- `/who` (`/players`) listed one host's players: a host sends it to the hub
  (HUB_COMMANDS), which lists every client and where it is (`_players_lines`).
- `/tpall` brought only one process's players: the hub runs it and moves
  relayed players as /tp does (`_teleport_remote`).
- `/opensc`, `/closesc`, `/fillkeys` were refused in a host ("That command
  works in Eschaton"); a host sends them to the hub
  (`_cathedral_command_remote`). Only `/set name` is still refused there.
- `/quickserv` in a host switched the host's copy, not the hub's (which
  decides Eschaton's portals); it goes to the hub, and its line reaches
  everyone (online_ids).
- `/invis` typed in a host: the hub (its /who, friends lists) now hides them
  too (EVENT `hidden`). `/quick` typed in a host comes back with the player
  (DETACH `quick`, only when it changed).
- The owner's name colour: the hub computed it from its own players only and
  a host from its own; now the hub's covers everyone and hosts take it
  (EVENT and hand-over `owner_ids`, `hub_owner_ids`).
- "<name> has opened a portal" and "A portal to the Star Cathedral has
  opened!" reached the hub's players only (online_ids now).
- The elite key was never spent for the Elite Cathedral on a host (the hub's
  `_elite_trip_done` found no room for a relayed player): MEASURED live, 15
  trips and no RETAIL_ELITE_KEY_SPENT since snap20. The hand-over carries
  `elite_trip` and the host spends it (`_host_joined`).
- A boss falling on a host never shut its portal (USER-REQUESTED 2026-11-09:
  the portal closes when the boss is defeated): MEASURED live, 46 EGY and 21
  Graveyard callouts, the portals kept taking players. The host sends EVENT
  `boss_portal`; the hub closes it (`_close_instance_portals`).

Tools: `room_host_rights_check.py` (now 29 checks: the above but the elite key
and the boss), `elite_key_wire_check.py --room-hosts 2`, and
`room_host_wire_check.py` (the boss's portal on the hub).
