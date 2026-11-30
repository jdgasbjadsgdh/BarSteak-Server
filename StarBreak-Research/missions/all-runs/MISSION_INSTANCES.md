# Missions are per-portal instances (multiplayer)

Network protocol **10** (2026-10-16). Host and every guest must run the same
build.

## The rules (USER-STATED 2026-10-15)

> "when a player enters a portal, it no longer sends all players there. It
> should just put the player who enters in there, and the portal will become
> open (will use the open portal art). Other players can join the mission by
> going in the portal while the player is still in there. If no one is in a
> portal it should be closed and not exist anymore. it should reset after it
> closes."
>
> "the host should run all the calculations that the web player cannot."

Answers to the questions asked the same day:

- **Mission commands** (`/rapid`, `/nohit`, `/set turrets|seeking|shotgun`):
  anyone *in that mission* may use them. A guest's command runs on the host
  against the guest's mission; everyone else in it gets a chat line saying who
  changed what. Outside a mission they answer as before ("only for the
  Graveyard").
- **`/quick`** is each player's own setting. It decides where a portal *you
  open* starts. Joining an already-open mission takes you to its original
  entrance; players already inside keep their individual rooms. (On the
  original-client server the joiner now arrives with the group instead:
  "Arriving with the group" below, 2026-11-10. The Godot Net path is
  unchanged.)
  On the native server (`game/server/retail_game.gd` `run_entrance`,
  `quick_start`, `server_quick`): with several players `/quick` is ONE
  switch for the whole server, admins only (anyone else: "Unknown command").
  USER-REQUESTED 2026-11-10: "an admin turning off quick mode should make it
  so that ANy portal opened by anybody starts at the first door. it should
  send a server message". **on** (every boot; not saved): every run portal
  anyone opens starts at its boss (the bosses-only rule of 2026-11-09);
  **off**: at its first door. Each change is a BarSteak message to everyone
  online ("Quick mode is off: missions now start at the first door." /
  "Quick mode is on: missions start at the boss."; `RETAIL_QUICK on|off by
  <id>`). A portal that is still open sends whoever joins it to the entrance
  its opener got (`portals[run].entrance`); only new openings follow the
  switch. While it is on, an admin entering a mission room has no arrival
  invulnerability (CreateWorld invultime 0, `quick_on`); players keep the
  live window. Singleplayer is unchanged (each player's own saved setting).
  Checks: `game/tools/quick_entrance_verify.tscn` 34/34;
  `research/tools/wire/quick_portal_wire_check.py` (real server, an admin
  and two players; the message reaches a player in Home too);
  `research/tools/wire/run_first_door_wire_check.py` (every run from its
  first door to its boss, headless, through the original-client verify suite).
- **The boss line** ("The X has been defeated! NAME gave an impressive
  performance!") goes to everyone in the game. NAME is the top damage dealer
  among that mission's players.

## How it works

- One mission per portal (`NetHub.missions`, keyed by `Net.instance_key`: a full
  run's rooms all belong to their entrance, e.g. `efb_run@mid@x` → `efb_run`).
  Its portal shows the open clip (`MissionPortal.set_open`, e.g.
  `lobby.scportal`) while anyone is in it, and r4's closed `nu…` clip otherwise.
- **Hidden workers run every occupied room.** The owner's game is a client,
  just like a guest. Every mission room has its own SubViewport/physics space,
  occupants and snapshot IDs. Rooms of the same mission share its seed,
  switches and defeated encounters. See `DEDICATED_SERVER.md`.
- An empty room pauses intact, including AI, enemies, health, shots and timers.
  Returning resumes that room. The last player out of the entire mission frees
  all of its rooms; the next visit starts a new run.
- A guest asks the host to open or join (`_c2s_travel`) and leaves by itself
  (`_c2s_left_mission`). The last player out closes the mission; a background
  one is freed, so the next visit is a fresh room with a new seed.
- USER-CORRECTED (2026-10-16): full-run doors and boundary crossings move only
  the player using/crossing them. Other players remain in their current rooms.
  Players independently follow the route and reunite in the same existing room.
  Arrival doors select each player's spawn point, not a separate room instance.
  An exit portal or a mission's own exit takes only the player who uses it.
  With `/rapid` on, the Graveyard's victory portal still starts the next
  round for everyone in that mission.
- Deaths are per mission: a fallen player is a Spark until everyone *in that
  mission* has fallen, then they all go back to Eschaton (or a new `/rapid`
  round). Snapshots, wave titles, the Patriarch's lines, sounds, drops and
  ally damage go only to that mission's players.
- A guest who joins after the boss died still gets the exit portal.
- Original-client server (`game/server/retail_game.gd`), USER-REQUESTED
  2026-11-09 ("make a portal automatically close when the boss is defeated"):
  when a mission's boss falls its Eschaton portal closes
  (`_close_boss_portal`, log `RETAIL_PORTAL_CLOSED <map> #<n> boss`). Players
  already inside stay and leave by the exit; nobody new can join a beaten
  mission, and the next key or `/map` opens a fresh instance. A newer
  instance's portal is left alone when an older instance's boss falls
  (`game/tools/callout_verify.tscn`; wire-checked on `city_boss`).

## Arriving with the group (original-client server)

USER-REQUESTED 2026-11-10: "make it so that when u go in a mission u spawn
with group like in the real game". USER-STATED the same day: "You can't
spawn past room 4 in efc. If the entire group is past room 4, you spawn at
the spawn. if a straggler is still in room 4 or earlier, u spawn with
him/them. Same for efb and eff, with not being able to spawn past room 3 in
efb, and room 4 in eff. You also can't spawn inside the boss."

In C++ (USER-REQUESTED: "I want everything in c++"):
`native/src/group_arrival.cpp` `GroupArrival.decide`, called from
`game/server/retail_game.gd` `_travel` (log `RETAIL_GROUP_ARRIVAL <id> <room>
anchor=<id> at=(x, y)`). Whoever comes into
a mission instance from outside it (an Eschaton portal, `/map`, again after a
lost shell) arrives beside the living players in that run's first rooms
(`GROUP_JOIN_ROOMS`): EFB rooms 1-3 (entry, sector_1, sector_2), EFC 1-4
(entry, floor1-3), EFF 1-4 (entry, exploration1, rock_ascent, exploration3).
Nobody living in those rooms (the whole group further on, or in the boss):
the portal's entrance, as before. Every other mission and run, and a
regular player's boss-only portal, start at their entrance. Doors, `/rapid`
and wipes move players inside their instance and are untouched, and so is
an admin's `/map` to a named room (`/map efb_run@sector_3@default`). The
Godot Net path is not changed (USER-STATED: not wanted).

The Star Cathedral's boss fight is the exception to "never inside the boss"
(USER-REQUESTED 2026-11-10: "Also for sc, players who join late need to spawn
with the group on the platforms"): a joiner into `sc`, `sc_boss_elite` or the
SC run (any of its rooms, while anyone living is in `sc_run@boss`) arrives in
the fight standing on the piece under a group member -- the start ledge
`scboss.lrledge`, its halves `scboss.srledge`, an orbiting `scboss.lfragment`
or the final line's `scboss.sfragment` (kernel `platform_state` initial /
split / orbit / final_move; the start ledge is gone from the orbit on). The
pieces move while the client loads, so the spot is chosen again as its
CreatePlayer goes out (`StarBreakServer.set_spawn_hook` -> `retail_game.gd`
`_spawn_now` -> `GroupArrival.respawn`; log `RETAIL_GROUP_RESPAWN`), 24 px
above the piece and 16 px in from its ends, so it drops onto a one-way
fragment the client draws ~100 ms behind (up to 175 lpx/s; INFERRED margins); with
nobody over a piece, the piece nearest the group with room above it, never
the room's frame or the void. The SC run's other rooms send a joiner to the
fight because they shut once the firing sequence is cancelled and the boss
warp moves only those already in a room (INFERRED from `fullrun_sc.cpp`
`allows` / `full_run.gd` `sc_boss_warp`). A late join can only happen while
the portal is open (4 min); the final line starts later (~6 min of stage
timers), so it is not reachable through a portal. Check:
`research/tools/wire/sc_platform_join_wire_check.py` 40/40 (a late joiner at
the ledge, the halves, the orbit, and -- after the admin's `/scboss final`
-- while the pieces move into the final line and once it is in place: on a
piece, never in the air or inside a solid one, beside the group).

Evidence: the CreateWorld of every live room entry in the Mac recorder
captures (`~/Downloads/SBPE-Mac-Windows-Parity/{efb,efc,eff,etl,eub,evq}_captures`,
574 entries, 284 with other players in the room). Its `spawnobj` is the
entrance portal, a door marker, a boss gate, or a wall/ledge piece.

| Rule | Status | Evidence |
| --- | --- | --- |
| Which rooms: EFB 1-3, EFC 1-4, EFF 1-4, never a boss (but the Star Cathedral's, above) | USER-STATED; MEASURED | `WorldProperties.allowteleport` is on in exactly those rooms (EFB floors 0-2, EFC 0-3, EFF 0-3) and off in every boss room and everywhere in ETL, EUB and EVQ |
| Other runs (ETL, EUB, EVQ; EST, EGY, SC) start at the entrance | MEASURED for ETL/EUB/EVQ (no `allowteleport`), INFERRED for the rest (no captures) | |
| Stand on the wall/ledge a group member stands on | MEASURED (place), INFERRED (which member) | 75 terrain spawns: 25 exactly under a player's feet, most within ~200 px of one; we take the member with the most others within 400 px (tie: lower id), on the wall or ledge piece under their feet (the pieces the room publishes, 160 px reach); nobody over ground: that room's entrance |
| Split group: the open room with most living players, tie to the one furthest along the run | INFERRED | each capture shows only its own room |
| Sparks / fallen players are not the group | INFERRED | |
| Nor is an invisible admin (`/invis`, `retail_game.gd` `hidden`): no joiner or rejoiner is sent to or placed beside one; a room with only hidden players has no group (its normal spawn) | Requested 2026-11-10 | `research/tools/wire/hidden_anchor_wire_check.py` |
| No arrival effect beyond the client's own world entry | MEASURED (none in CreateWorld) | |

Many first-room entries in the captures are SBPE reconnects ("Rush",
"Disconnect + hold", the retired 5 s refresh), some of them on later ETL/EUB
floors beside players: a reconnect is not a portal join, and this server
does not model reconnects.

Check: `research/tools/wire/group_arrival_wire_check.py` 31/31 (real server, four
protocol clients; see its header). Not seen in a real client.

## Rules this replaced

These 2026-10-11 rules only existed because the host's room was the single
shared room. They went with it:

- the host could not go Home while others were in its mission;
- a mission portal was refused while the host was Home;
- nobody could join a mission already under way.

Every joiner still appears in Eschaton.

## Fights and room-scoped code

Fights take themselves as the context for `NetPlayers.all/pick/remotes`, so
they only see players in their own room. Group scans that could reach another
room filter with `NetPlayers.same_world`. The fights that found "the" player
by group use `NetPlayers.local_for`; `EgyFight.player()` is null in a
background room, and such a Graveyard starts once a guest is in it.

## Verification

- `game/tools/mission_rooms_verify.tscn`: 41/41 WebSocket checks passed for
  independent room travel, late joins, shared switches, reunions, return-door
  arrivals without bouncing, cross-room Sparks/wipes, and independent exits.
  A 32-check travel/combat subset passed on ENet. Both Graveyard and reference-AI
  Frozen Blight were exercised with real player/server/worker processes.
- `game/tools/dedicated_server_verify.tscn`: 18/18 WebSocket checks passed for
  shared/separate standalone missions, damage feedback and worker lifecycle.
- `game/tools/full_run_state_verify.tscn`: 9850/9850; cache verification: 18/18;
  `research/tools/r4port/full_run_worker_verify.py`: 775 exchanges across all six
  missions, including interleaved roles, zero failures.

The older probes below describe the previous in-process host and require
migration before they can verify the hidden-server architecture:

- `game/tools/net_verify.tscn` (two processes, ENet or `--websocket`): host opens
  the Hive alone while the guest stays; the guest joins through the open portal;
  hits, hurt, drops, Sparks and the shared wipe; the mission closes. Then the
  guest opens the Hive alone and the host runs it in the background, the host
  joins it (same room and boss), leaves it running, and the guest's exit
  closes it. A reopened Hive is a fresh room. Then Homes; the guest opens the
  Graveyard while the host is Home; guest `/rapid` and `/set turrets` reach the
  host's background fight; the host joins it with the guest's settings; the
  host's `/nohit` reaches the guest; the host leaves it running; the Cathedral;
  leaving and rejoining.
- `game/tools/quick_mode_net_verify.tscn`: `/quick` is personal; joining an
  open full run ignores your own `/quick`.
- `game/tools/net_world_verify.tscn`: wave titles, telepads, lifts and the
  Patriarch duel for a guest who joins through the portal.
- `game/tools/party_dps_verify.tscn`, `web_multiplayer_security_verify.tscn`.
