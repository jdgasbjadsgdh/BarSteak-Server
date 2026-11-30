# BarSteak C++ server handoff

For the client contract, source references and historical calibration, see
[project context](PROJECT_CONTEXT.md). Historical test results and operational
restrictions below remain in effect.

Read [AGENTS.md](AGENTS.md) first. Use `main` of the private
`jdgasbjadsgdh/BarSteak` repository as the base for follow-up changes.
`codex-port` records the original port. The history below covers the port
and rollback. Use the validation checkpoint for current status.

## Live status (2026-11-29)

The A1 runs the C++ standalone server and bridge with no Godot, since 2026-11-29 06:01:40 UTC
(USER-APPROVED: "SSH, test, then switch"). Build, checks, binaries and rollback are recorded in
`PORT_PROGRESS.md` (main session, 2026-11-28/29), and the operating notes in
`research/docs/ORACLE_HOSTING.md` "Current state". Update with `research/tools/oracle/cpp/`.
Godot was removed from the source on 2026-11-29 (USER-REQUESTED), with the old
`research/tools/oracle/deploy.sh` that deployed it; see PORT_PROGRESS.md "Godot removed from
the source". The 20-client tick rate
is the main open item (session `perf-20`).

## Validation checkpoint

Continue from the [next-agent prompt](NEXT_AGENT_PROMPT.md), the
[portability manifest](research/docs/standalone-handoff/handoff-portability.md)
and the [Ubuntu aarch64 setup](research/docs/standalone-handoff/standalone-a1-install.md).
The [A1 validation report](research/docs/standalone-handoff/a1-readiness-validation.md)
records the candidate results, binary identities and pending checks.

The original detached runner completed 184 checks at `9de3a339` plus its
recorded dirty tree. The
[committed result index](research/docs/standalone-handoff/evidence/frozen-184-results.jsonl)
preserves 137 PASS, 43 FAIL and 4 BLOCKED with the 28 expected-error fixture
verdicts recorded separately. The load helper was absent and prevented both
candidate load tests from starting.

The separate reruns verified the three-profile save probe and Godot room-host
recovery. The 20-client rerun on the frozen binary was crash-free and
drained to zero rooms, with steady windows at 17–26 Hz. The earlier 19-minute
soak used a previous binary. The
[committed soak metrics](research/docs/standalone-handoff/evidence/historical-macos-soaks.json)
separate the two runs. The final candidate still needs both load tests and
native Ubuntu A1 validation. Raw logs and snapshots stay on the original machine.

### Standalone command coverage

| Evidence | Commands |
|---|---|
| Observed effects on the running C++ server | `/map ff`, `/map egy`, `/map efb start`, `/home`, `/tp` in the Lab stress probe, `/tphere` in the party probe, `/give soidal`, `/set uc 42`, `/spawn chest soidal ec 1`, `/set turrets` now and next round, `/nohit on`, `/rapid on` and `off` with solo and party deaths, and `/rapid`'s next round through the Graveyard victory portal (`run_kill_check.py --rapid`, Elite and normal). The [admin commands wire check](native/standalone/tools/admin_commands_wire_check.py) (owner, admin, semi-admin and player clients, 2026-11-28) adds: `/semiadmin` give, list and remove with its store; `/announce` and `/broadcast` to everyone; `/maps`; `/lobby` and `/eschaton` trips; `/roomlock` turning the room's `/heal` and `/hurt` off and on; `/quick` and `/quickserv` status, announcements and the arrival invultime; `/tpall`; `/invis` (the peer sub-world and `/players`); `/players` and `/who`; `/scboss` status in the begun Cathedral fight; `/spawn toaster` (the dispenser's rows to the room); `/spawn chest perf` (its kit offered); the `/heal` and `/hurt` controls; `/revive` and `/revive all` (shells back, moved beside the admin); `/opensc`, `/fillkeys` and `/closesc` (the depository in `/keys`); `/godmode` and `/god`; `/ec`, `/uc`, `/set ec`, `/set mk`, `/set name` (CreatePlayer); `/set level` (the XP `/score` shows); `/set seeking` and `/set shotgun` in the Graveyard fight; `/keys` and `/key`; `/reset`; the `/savecode` and `/loadcode` round trip; the `/clear` and `/disconnect` controls; `/leave` as the faction command; `/version` and `/build`; `/netinfo`; `/items`, `/item`, `/<shell> items` and `/toaster items`; `/score`; and the profiles read back after a rejoin. |
| Observed status or refusal over TCP | `/owner` loopback refusal plus owner-account hue, `/kill` in an empty hub, `/kill off` with no active kill, and `/rapid` refusal for a semi-admin. The in-process fixture additionally covered successful owner passphrase claim and active `/kill` toggling. The wire check adds the `/skin` list and its unknown-skin refusal, `/set seeking` and `/set shotgun` outside the Graveyard, `/scboss` outside the Cathedral boss room, and the rank refusals (`/announce`, `/maps`, `/quick`, `/heal`, `/hurt` for a player; `/semiadmin` for an admin; `/roomlock`, `/spawn toaster` and `/set level` for a semi-admin). |
| Implemented with model or module evidence, full TCP effects unverified here | Wearing an owned `/skin` (none can be owned without the EC shop), `/scboss`'s skip targets, and `/quick`'s entrance on a pressed hub portal. |
| Outside the C++ server scope | `/bot`, editor-only `/sbpe`, client-side health numbers, the Godot Net `/host` and `/join` family and the legacy Cathedral arenas. |

The standalone rights comparison, IP admission wire suite, AdminPlay and
AdminModel replays, and [admin server probe](native/standalone/tools/admin_server_check.py)
are separate checks. Package and run the wire probe with synthetic users only.

## What the user wants

The goal is a playable C++-only server on A1. Keep build and gameplay checks
local and isolated with synthetic data. Use current user instructions for
network permissions. SSH, service changes, live data access and deployment
require separate authorization.

## What works without Godot (`native/standalone/`, `barsteak_server` + `barsteak_web_bridge`)
- Login, the Eschaton hub (251/270 rows identical; the rest are random gates), saves
  (cross-compatible with Godot both ways), chat, factions and friends, shops, Home, chests,
  drops, multiplayer peers, homing [H], /quick, shields (Graveyard), player death
  (identical to Godot: death_check.py), and the web bridge (40/40 against the Godot bridge).
- Every-map check (`tools/all_maps_check.py`, lane IP): 225/229 rooms hosted, and 224/225
  CreateWorlds identical to Godot. The only difference was sc_bonesaw's sine platforms,
  whose clock showed 83 ms where Godot shows 0. That was measured at `a05194ed`, when
  every run room stepped while its first client loaded. Since `2abbee94` the arrival
  sends 0, as Godot does. `--no-godot` now reports "law clocks at 0" (2026-11-28; the
  Godot side was BLOCKED here).
  Not hosted:
  - egy_run@boss and gy_run@boss: now hosted, see below;
  - hulk_normal and sc_boss_elite: legacy arenas no portal opens (WorldMissions.NO_PORTAL;
    retail_game.gd MAP_NAMES). Admin `/map` only; low priority.
- Graveyard runs: all 10 exploration rooms clear with drops. The boss arena host
  (lane MB's `EgyBossRoom`) is wired in session.cpp; see "Open" for its test.
- The Hive fights (Codex's HiveRoom) are hosted, and their boss dies with a chest.

## Historical cutover and rollback

The parent session ran the standalone on A1 at `668ac664` on 2026-11-22.
The user authorized a rollback that day after reports of gameplay issues.
The prior Godot build and bridge came back up. Current A1 readiness still
depends on the checks above. See the
[isolated A1 run instructions](research/docs/standalone-handoff/standalone-a1-install.md).

### LIVE BUGS reported 2026-11-22 (user and the A1 soak test; fix these before the C++ server goes live again)
- **Lifecycle fix checkpoint.** Standalone now retains disconnected sessions until the
  poll or tick returns, freezes empty run rooms and Homes, and closes unretained rooms
  after one second. Offline native checks passed for disconnects during hub and run
  publication, file descriptor reuse, loading destinations, and room and Home expiry.
  The macOS release build and focused Linux syntax checks passed. Loopback bind, connect
  and accept pass on IPv4 and IPv6. The ten-second Godot boot reached READY and stopped
  cleanly with zero script or parse errors. The 19-minute macOS loopback soak finished
  with `STANDALONE_TICKS` and `STANDALONE_EXIT`. Eight slots completed 30 connections
  without bot errors. The server closed 47 rooms and drained to zero rooms and zero
  room-step and publication time. Mean tick was 9.9 ms with 9,312 of 55,343 over budget
  during builds and wire tests. The final two minutes at eight clients held about
  60 Hz. LLDB launch was unavailable in the sandbox, so the soak ran the binary directly.
- **Portal and Home checkpoint.** The server settles run presses that were held beside
  loot and clears the old world's pose and character-sync state on travel. Home swaps
  use the press position when the client has removed its prior avatar. Reports for all
  five bays are accepted. The offline native harness walked through homing, a stored
  fifth-bay swap, the acknowledged return to Eschaton, and a held press on the Graveyard
  victory target. The local Home CreateWorld comparison passed 456/456, the Elite Fire
  Forest room-trip check passed, and the full 28-check shell wire suite passed with both
  creation-screen transitions routed.
- **Stutter / overload: run rooms are never closed.** Godot closes a room 1 s after its last
  player leaves (`retail_game.gd _close_empty_rooms`, `EMPTY_ROOM_MS := 1000`).
  `Hub::run_streams` never removes anything, and `run_tick` frames and publishes every room
  every tick. The soak saw 8 bots → 28 rooms → the main thread at 97–99% → 10–27 Hz. Port
  `_close_empty_rooms`, then drop empty `run_instances` and `homes`. (see the historical A1 soak in the validation report above).
- **Crash (SIGSEGV): a Session is used after it's freed. ROOT CAUSE CONFIRMED** (A1 soak:
  8 bots, minute 8; reproduced on the Mac under lldb with HEAD 7cd84988 at minute 4.5;
  both crashed right after a `STARBREAK_DISCONNECT n closed`).
  - Backtrace: `Dictionary::keys` (variant.cpp:1187, null EntryList) ← `Hub::replicate_peers`
    ← `Hub::publish_run` ← `Hub::run_tick` ← `Hub::tick` ← `main`.
  - `publish_run` (session.cpp ~2889) and `publish_hub` (~2989) do `send(s, 12, payload)`
    and then `replicate_peers(s, dt)`. If the client has just closed (RST), the failed write
    runs `EventLoop::write_some` → `drop(fd)` → `on_closed` → `by_fd.erase()`, which frees
    the Session inside the send (event_loop.cpp ~171; session.cpp `attach` ~3776).
    `replicate_peers` then reads the freed `viewer.peer_states`.
  - Fix: never free a Session inside a callback. `on_closed` marks it CLOSED and queues it;
    sweep the queue after `Hub::tick()`/the poll returns. Make every `Session *` loop
    (`here`, `sessions_by_id()`) skip CLOSED.
  - Historical debugger output is local-only. The original A1 binary was
    overwritten. Preserve the exact executable when testing the new candidate.
- **Repeat the soak using the tracked local runner.** Use
  `native/standalone/tools/a1_local_verify.py --mode soaks` with the final binary
  and a fresh output directory. The historical 16/20-client phases did not start
  on A1. Record performance at 20 clients and room drain after disconnects.
- **Boss victory portal fixed and verified.** A loopback client opened the Elite
  Graveyard's panels, defeated the Dropship, received the chest offer, and pressed
  the victory portal. It acknowledged the return to Eschaton and received its avatar.
- **After homing, the player can't go to Eschaton** (user, live). This is the Home's way
  out: check `portal_press` with a Home (`s.home_owner > 0`), the Home's record targets,
  and `return_to_hub` from a Home.
- **Switching shells makes the player disappear** (user, live). Check `set_character` after
  `ShellStationNative::switch_bay`: the CreatePlayer pos, `character_sync_pending`, and the
  new avatar's world id. Compare with `retail_game.gd _switch_shell` + `server.set_character`.
  Fixes made 2026-11-22 but not yet deployed: no pickup hold in a Home, and the `["bay"]`
  re-issue (`Hub::bay_reissue`, `tools/home_bay_check.py`). UNVERIFIED: with a fresh character the Home has no `switch_shell_slot` targets (bays with no stored shell have no switch target), so home_bay_check found no bays on either server. Give it a profile with stored shells (a test save in `--profiles`, both servers) before trusting the fix.

### 0. LIVE BUG: Home bays (fixed and verified locally)
- Seen live 20:08: pressing a shell bay in a Home logs `RETAIL_PLAY_ACTION_NOT_YET <id> bay`
  over and over, and nothing switches.
- Godot's reference: `retail_game.gd` `_note_bay_press` (5725), `_settle_bay_presses`,
  `_press_rect` and `_switch_shell`.
  - On a bay press the original client removes its own avatar and waits for a CreatePlayer.
  - If the server doesn't switch the shell (another target won, the player left), it re-sends
    the same character (`server.set_character` with `_press_rect`'s pos), so the client is
    never left without an avatar.
  - Port this: handle the `["bay"]` action in `Hub::play_actions` (session.cpp ~line 920).
- Likely cause of "nothing switches" (INFERRED, not verified):
  - `Hub::player_input` sets ctx `pickup_hold` = `!hub && LootBook::pickup_hold()`, so in a
    Home (not the hub) the press is HELD for a possible pickup;
  - but only `run_state_reply` calls `RetailPlay::held_replies`/settle, and only for run
    rooms. A Home's held press never settles, so `switch_shell` never runs.
  - Fix: no pickup hold in a Home (`home != homes.end()` → `pickup_hold` false), or settle
    Home presses too.
  - Check: `home_trip_check.py`-style client, enter Home, stand on a bay (scene target
    `switch_shell_slot`), press (PlayerInput hit 128); expect `RETAIL_SHELL_SWITCHED` and
    a CreatePlayer, the same as Godot.
- /give is refused live: expected until item 1 (rights) and item 2 (the command model) are done.

## Open, in priority order
1. **Rights, admin commands and --max-per-ip (IP26, wired).**
   The macOS standalone build, 272-step Godot rights comparison and 37 IP-limit
   cases passed. An offline hub run also passed owner claim, denied and permitted
   map travel, Home, kill repeat controls and a decoded encrypted code-12 refusal
   after a forwarded-address report. Both C++ binaries passed the 16 IP-limit wire checks.
   The scripted Godot and standalone clients agreed on the loopback /owner response,
   /map, /home and /kill responses and travel, and the owner's name colour.
   The modules are `server/hub_rights.*`, `server/hub_commands.*`, `server/ip_limit.*` and
   `data/rights_tables.json`. Follow `research/docs/standalone-handoff/rights-hub-calls.md`
   exactly:
   - SConstruct: add the three .cpp files to the server list;
   - main.cpp: `HubRights::take_option` for each `--key=value`, then `load_tables`,
     `setup`, and `ip_limit.setup`;
   - session.cpp: type 139 and the Connect `admit` (IpLimit), PlayerText (/help, /owner,
     /semiadmin, /announce, then `HubCommands::run` for other "/" lines, which replaces
     SocialPlay's denied), every action in the table, and the name colours once a second.

   For repeat checks use `tools/rights_check.py`, the standalone command probe
   and `research/tools/wire/ip_limit_wire_check.py` against the standalone.
2. **The command model** (/give, /spawn chest, /heal, /hurt, /revive, /set, /ec, /uc, /keys,
   /opensc, /closesc, /rapid, /nohit, /godmode, /savecode ...). **Wired and verified.**
   The full hand-over is `research/docs/standalone-handoff/item2-command-model.md`.
   The macOS release build and Godot boot passed. Godot verifiers passed 17/17 and
   13/13, with 761 standalone replay calls and zero differences. Loopback clients
   confirmed /give, /set uc, a multi-item spawned chest, /nohit, live and queued
   turret counts, two Graveyard restarts and one Frozen Blight restart. The restarts
   preserved the shell and room instance. Shared-kernel rooms restart with a clean
   worker for that role while retaining the other rooms' progress.
   - Branch `claude/happy-tesla-b8af69` (commits b4e87323, 41179db9, ee62cda3).
   - **Take AC2 `AdminModel`** (`native/src/admin_model.*`): exactly IP26's
     `["command_model", id, text]` route.
   - **Drop AC3** (`native/src/ip_limit.*`, `tools/ip_limit_check.cpp`): it duplicates IP26's
     IpLimit.
   - **Don't use AC1 `AdminPlay::run_text`.** Its revive_all/kill/tpall/teleport/scboss/
     spawn_toaster helpers are optional hub sides for IP26's actions. **Keep
     `AdminPlay::cathedral`**, which AdminModel calls.
   - The semi-admin set is all ported: heal, revive, hurt, give, opensc, closesc, quick,
     /set ec|uc|turrets, /spawn chest, with the admins-only rule for items not in the real game.
     One gap: /set turrets inside a Graveyard fight goes to the fight as `["egy_command"]`.
   - Checks: admin_model_native_verify 13/13 (649 commands), admin_play_native_verify 17/17,
     standalone replay 1218 calls / 0 differ.
   - The standalone uses IP26's IpLimit and HubCommands. The hub routes the
     AdminModel actions and supplies each shell's perf chest kit.
2b. **Lab mid (ETL/TL) zombies: no cap, lighter updates. Wired and verified.** The Godot side shipped this in the live
   project (branch `claude/sad-curie-a4340a`, `git diff 0b5786ed 3089432a`). The patch is
   `research/docs/standalone-handoff/lab-mid-zombies.patch` (it applies cleanly to codex-port);
   the full spec is `research/docs/standalone-handoff/lab-mid-zombies.md`.
   - It touches native/src: fullrun_lab_mid.cpp, zombie_interest.{h,cpp} (new), starbreak_server.{cpp,h},
     server_glue_rows.cpp, server_glue_object_props.cpp, hp_object_cap.{cpp,h}, fullrun_lab_encounters.h.
   - The standalone includes every part of the port, keeping the MT13 size bound:
     - (a) client_law's steered queue in run_room.cpp / godot_run_room.cpp (rows get `law_taken` + `steered`);
     - (b) a `zombie_interest::Steering` per run stream, run first in `Hub::publish_run`;
     - (c) the per-client `zombie_interest::Crowd` view in publish_run and the CreateWorld filter
       (as StarBreakServer::publish_world / enter_world);
     - (d) the steered `law_origin` rule in the standalone's property_changes copy, with `move` skipped;
     - (e) silent protocol_props drops of law_origin, law_taken and steered;
     - add zombie_interest.cpp to PORTED_MODULES.
   - The release build, Godot boot, and ETL/TL wire stress checks passed. At 200 zombies
     each of three clients saw the full crowd. With 450 zombies and a 12,000-byte
     crowd budget, a late joiner received 105 zombies in CreateWorld. The largest
     full reply was 10,773 bytes, and the motion probe found zero off-floor landings.
     TL at 850 zombies with the default budget peaked at 48,750 bytes per full reply.
3. **EgyBossRoom combat and exit verified.** The hub preserves the fight's receivers.
   The moving access panels support presses at their recent positions. The fight
   publishes terrain for falling drops and the victory chest, and emits positional
   sounds. Both `--goto --seconds=60` wire checks passed with damage, kills and loot.
   The Elite fight's `--clear-dropship` check also received the victory chest and
   returned through the portal to Eschaton. The 300 ms delayed panel check passed
   on the first in-range press and refused the out-of-range press.
   The Godot comparison confirmed damage and kills on both servers. In that capture
   1,266 of 1,296 Godot rows matched the standalone, with dynamic encounter rows
   differing between the two openings.
4. **Known differences checked for playability.**
   - mobs on the Dropship's moving ledges drift by 1 mp (egy_physics; ma_egy_fight_verify
     fails at elite 60 Hz seed 4242 frame 1503);
   - barrel kicks follow the kicker's facing, while Godot always kicks right (a Godot bug);
   - sc_bonesaw's sine clock: no longer differs on arrival (see the every-map check above);
   - The release build and Godot sent identical CreateWorld rows for the Cathedral
     generator rooms and `ub_run@room_03_mid`. Both left the one generator core and
     four Underground Base targets alive in the same 15-second shoot test.
5. **Star Cathedral arena (legacy `sc`, `sc_boss_elite`)**: Codex's own unfinished work is on
   branch `codex-hive` (sc_arena_phase/platforms/actors, ScFightRoom unchecked). Low
   priority: players can't reach these maps.
6. **Bots** (`/bot`) stay GDScript, so there are no bots on the standalone (user's choice).
   `barsteak-web.service` (the BarSteak client's Godot Net game) is not ported (out of scope).

## How to check (after any change)
- Build with the [clean-checkout commands](research/docs/standalone-handoff/standalone-a1-install.md#build-from-a-clean-checkout):
  `cd native/standalone && scons -Q -j4`, no Godot and no header generation (since 2026-11-29).
- Boot: AGENTS.md's standalone boot (`STARBREAK_SERVER_READY`, then `STANDALONE_EXIT`).
- Standalone tools in `native/standalone/tools/`:
  - `handshake_check.py`, `admin_commands_wire_check.py`, `eschaton_wire_check.py`,
    `ub_wire_check.py`, `admin_server_check.py`, the session regressions;
  - `run_kill_check.py` (`--run=`, `--goto`), `run_trip_check.py`, `run_peers_check.py`,
    `world_check.py`;
  - `chat_check.py`, `home_trip_check.py`, `death_check.py`, `shield_check.py --goto`;
  - `all_maps_check.py`, `web_bridge_check.py OUTDIR --only cpp`.
  (`hub_check.py`, `save_cross_check.py` and the other checks whose reference was a Godot run
  went with Godot on 2026-11-29.)
- At a milestone, run the AGENTS.md checks and the tracked wire fixtures from
  the [portability manifest](research/docs/standalone-handoff/handoff-portability.md).
- Linux: `native/standalone/tools/linux_check.sh --standalone` (a GCC/LP64 proxy). The real
  aarch64 build is on the A1.

## History
`PORT_PROGRESS.md` (every module and check, newest main-session entries above "Round 2").
The lane notes are in `research/docs/standalone-handoff/`.
- Lab mid (ETL/TL) zombies, crowd publication and movement laws are described
  in the [tracked lane notes](research/docs/standalone-handoff/lab-mid-zombies.md)
  and [reference patch](research/docs/standalone-handoff/lab-mid-zombies.patch).
