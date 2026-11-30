# BarSteak server port plan

## Inventory refresh (2026-11-28, branch `cpp-port-2026-11-28` at `725da0c6`)

The sections after this one describe the `codex-port` baseline (`19a52b6`) and stay as the
historical plan. Since then the standalone C++ server (`native/standalone/`: `barsteak_server`,
`barsteak_web_bridge`) took over the server's work without Godot. This refresh counts what is
still GDScript and what the C++ server already does.

**Method.** All 242 `.gd` files under `game/` except `game/tools/` (688 Godot verification,
recording and export scenes, 117,723 lines) and `game/addons/` (7 editor/delivery plugins).
Each file is classified by the role it plays in the original-client server. The classification
uses the standalone's hosted-room lists (`RetailRunRoom`, `MaRunRoom`, `GodotRunRoom`, `HiveRoom`,
`EgyBossRoom` `::hosts`), the C++ comments that cite each script's functions, the exporters in
`native/standalone/tools/godot_export_*.gd`, and the handoff's check results. The room lists
and checks are MEASURED; the per-file placement of small helpers is INFERRED from those
references. Line counts include
comments and blank lines. The per-file table is reproducible with the scratch script described
in `PORT_PROGRESS.md` (inventory entry, 2026-11-28).

| Status | Files | Lines | What |
|---|---:|---:|---|
| Server logic native in C++ (runs in the standalone without Godot) | 120 | 77,200 | `server/` endpoint, session, social, rights, commands, catalogue, shops, Home, web bridge and accounts; `scripts/world/` runs, rooms, objects, chests, drops, Eschaton; every mission adapter in `scripts/missions/` (City, Forest, Strands, Graveyard mid, Underground Base, Fungus Cave, Frozen Blight, Temple, Cathedral run guardians); EGY Dropship, Hive, keys, depository, score, items/stats/saves, BPB metadata. Some of these reach the C++ server as data tables (below). |
| Replaced by a different native design | 1 | 402 | `server/room_hosts.gd` (child room-host processes): the standalone runs rooms in-process on a room-thread pool (`server/room_pool.hpp`, `--room-threads`) and keeps the hub's lifecycle rules (empty rooms close after 1 s). Recorded as a Phase 2 decision. |
| **Server logic not yet native** | 13 | 4,438 | The legacy Star Cathedral arena (`sc` / `sc_boss`, `sc_boss_elite`): `sc_fight.gd`, `sc_boss.gd`, `sc_platforms.gd`, `sc_arena.gd`, `sc_decor.gd`, `sc_decor_capture.gd`, `sc_formation_gen.gd`, `sc_formations.gd`, `sc_hopper_blast.gd`, `sc_opening.gd`, `sc_reference.gd`, `sc_reference_motion.gd`, `sc_shot_physics.gd`, plus the `hulk_normal` arena set up by `room.gd`/`hulk_mid.gd`. No portal opens to them (admin `/map` only). In progress: session `legacy-arenas` (branch `legacy-arenas`), from Codex's unchecked `origin/codex-hive` `bfcd00ab`. |
| Godot game only (not the original-client server) | 41 | 17,028 | The BarSteak Godot client's own multiplayer and local shell simulation: `net*.gd`, `web_host_link.gd`, `web_multiplayer_codec.gd`, `admin_commands.gd`, `game_settings.gd`, `web_runtime.gd`, `player.gd` and its weapons/items (`projectile.gd`, `proxy*.gd`, `rocket_missile.gd`, `grenade.gd`, `blast*.gd`, `ironclad_kit.gd`, `fabricator_*.gd`, `scripts/items/*` except `r4_gear.gd`/`r4_upgrades.gd`). The original client simulates its own shell; the retail server uses `retail_player.gd`'s proxy, which is native. Out of scope (CODEX_HANDOFF.md: the Godot Net app is not ported). |
| Client presentation | 47 | 9,349 | UI, HUD, camera, audio, decoration and visual helpers (`chat_ui.gd`, `inventory_ui.gd`, `title/*`, `*_decor.gd`, `shell_animator.gd`, `world_visuals.gd`, ...). The server needs only their data (decor rows, clip timing), which the C++ server has. |
| Bots (excluded by the user) | 12 | 1,866 | `scripts/ai/*`, `ironclad_companion.gd`. USER-STATED 2026-11-21: "Just skip all the bot stuff." |
| Verifiers and development tools | 8 | 2,908 | `server/retail_play_verify.gd`, `server/starbreak_server.gd` (script-only test endpoint), `scripts/world/reference_run_bridge.gd` (legacy Python reference), `dev/sbpe_bridge/*`, `artifacts/*`. |

**Data the C++ server takes from GDScript.** The standalone reads 16 JSON tables in
`native/standalone/data/` that `native/standalone/tools/godot_export_*.gd` exported from the
GDScript constants once (admin, boss, EGY, Home, hub data/gates/receivers/returns/shops, rights,
run chests/loot/rooms, shields, social, trips), plus `retail_catalogue.jsonl`. At run time the
server needs no Godot. If one of those GDScript tables changes, the matching exporter must be run
again in headless Godot, which this PC does not have (BLOCKED here).

**Remaining work, in dependency order** (sessions started 2026-11-28 work in parallel worktrees):
1. Native Linux build and run of the current candidate. Earlier Linux results after `cd0caa3a`
   were compiler proxies only. Main session, in WSL Ubuntu 24.04 x86_64 with GCC 13.3, the A1's OS
   and compiler on another CPU.
2. The legacy arenas above (`legacy-arenas`).
3. End-to-end TCP checks for the admin commands with only model evidence, the Graveyard `/rapid`
   next round through the victory portal, and `sc_bonesaw`'s sine clock (`cmd-coverage`).
4. Sustained 20-client tick rate, last measured at 17–26 Hz (`perf-20`).
5. Native Windows build of the standalone (`win-standalone`). Optional for A1, needed before
   Windows support is claimed.
6. After the branches merge: the 20-client load and the 19-minute soak on one final binary on a
   quiet host.
7. Native Ubuntu aarch64 build, run, load and soak on the A1. Needs separate user authorization
   for A1 access.

**Checks on this PC.** No Godot executable exists here and there is no network to get one. The
Godot boot scene, the `*_run_game_verify` scenes, the Godot recorders and every `--godot`
comparison are BLOCKED. The standalone checks run natively in WSL. A changed standalone binary is
compared against the base binary on the same seeds and inputs, and the GDScript stays the written
reference.

## Reference and scope

See [project context](PROJECT_CONTEXT.md) for client compatibility and source references.

Baseline is local `codex-port` at `19a52b6`. Preserve the supported-client TCP protocol, the Godot-hosted game and its room-host behavior, and the browser bridge and save boundaries. The inventory starts at `game/server/starbreak_server.tscn`, the eight project autoloads, the optional verifier, the script-only native endpoint, and `web_bridge.tscn`. It includes transitive script resources and dynamically selected mission adapters. The Godot ENet/WebSocket game has shared code in `Net` and `Room`. Keep that code working for its existing callers while changing the standalone server. Client UI, rendering, editor tooling, and capture plugins that are only script-load dependencies need no standalone implementation.

Read `AGENTS.md` and `CODEX_BRIEF.md` as the operating constraints. Use the current server as the behavioral reference. `research/docs/RESUME_HERE.md` is a historical change log and `FULL_MAP_PORT.md` describes the older bank, live generation, and the SC restore/revisit rules. Use the latest sections of `FULL_RUN_NATIVE_PORT.md` and the `FB`, `FC`, `FF`, `GY`, `ST`, `TL`, `UB`, and `VQ_RUN_2026-11-21.md` notes for which run responsibilities moved to C++. The normal variants use captured layouts and measured tier rules with documented inferences. Keep those distinctions and game units. Any decision that changes art size, placement, or animation must consult retained retail maps and original descriptor measurements under the workspace art rules.

## Session and engine boundaries

1. **Boot and connect.** `starbreak_host.gd` parses the scene's CLI, sets headless art/audio policy, instantiates `StarBreakServer`, and starts `retail_game.gd` in external-world mode. It configures the catalogue and starting character before the first poll. Native `StarBreakServer` owns TCP, frame accumulation, the Hello challenge, Connect and crypt setup, admission, initial catalogue/Joined packets, profile attachment, and per-session state. `StarBreakProtocol` encodes wire payloads. `web_bridge.gd` handles browser WebSocket login, account storage through `web_accounts.gd`, the native TCP proxy, and private-server processes. Both front doors ultimately use the same gameplay endpoint.
2. **Eschaton and spawn.** Native `client_joined` calls `RetailGame._joined`, which schedules initial notices/profile work and calls `_travel` to the initial map. `ensure_room` builds a paused `SubViewport` with `retail_room.gd` over `Room`, loads the Eschaton record, binds travel and boss signals, and starts the room when occupied. Script calls native `enter_world`. The LoadPVid/CreateWorld/availability handshake culminates in CreatePlayer. The native spawn hook calls `RetailGame._spawn_now` when a fresh position is needed.
3. **Portal.** Native player state and input become ordered script signals. `_player_input` applies the press pose, Blast/Star gates, Home handling, and press timing. `_resolve_press` checks the interaction target, portal access, faction/key policy and destination. `_instance_for` owns per-opening instance/seed, cooldown, capacity, and participation. Quick chooses a boss arrival or the full run from the first floor. `GroupArrival` is native policy with callbacks into the script's room, player, and placement state.
4. **Room host.** `room_hosts.gd` supervises child processes and assigns instances and optional SC/ESC splits. Native `starbreak_server_rooms.cpp` owns the local links and relays gameplay frames/events. The hub keeps the client connection. `_relay_travel` sends character, rights, seed, role, and placement to a child, where `_host_joined` builds or resumes the room. `link_event`, `relay_returned`, and `link_lost` callbacks carry split progress, handback state, and crash recovery. The hub restores the player to a viable world and retains account ownership.
5. **Full run.** `WorldMissions` selects the adapter, `GeneratedRun` builds recipes, and `WorldRunState`/`WorldRunCache` own roles, activation, doors, and retained room state. `FullRunMission` calls `NativeRunBridge` -> `FullRunKernel` for generation/init/activate/step, supplies players, feedback and presses, then applies returned events/commands/progress to `WorldHost`/`WorldObject`. EFC still uses its Godot floor/cave path. GY/EGY use the native run machinery with Godot enemy and dropship controllers. Standalone encounter adapters also remain selectable. `ReferenceRunBridge` is a legacy fallback/reference path.
6. **Tick and publication.** `WorldStepper` and encounter steppers drive native motion and combat. `RetailGame._state` reconciles client HP/attack reports with native `ServerGlue` and script credit callbacks. The publish path uses `PublishRows` for the fast scene walk, calls script handlers for special nodes, reaches into Godot collision and encounter state, then calls native `publish_world` with rows/events and elapsed credit. Native computes per-client deltas, peer relay, and sends bytes. The interleaving of world loads, player input, damage, and publication matters.
7. **Boss and rewards.** Encounter victory passes via `WorldHost` or `Room.report_boss_defeated` to `RetailGame._boss_defeated`. Run state opens exits and spawns chest/loot objects. Script tallies damage, handles score, leveling and currency, closes the entry portal and sends callouts. Native helpers cover parts of key awards and drops. `StarBreakServer` publishes reward/stat/score deltas and writes character profiles. Split hosts return state/rewards to the hub.

## Native coverage at baseline

| Area | Current C++ and remaining boundary |
| --- | --- |
| Wire and persistence | `StarBreakProtocol`, `StarBreakServer`, `starbreak_server_rooms.cpp`, `compact_save.cpp`. Godot sockets, clock, files, signals and the endpoint adapters remain. |
| Run generation and encounters | `FullRunKernel` with `fullrun_*` implements EFB/FB, EFF/FF, EUB/UB, EST/ST, ETL/TL, EGY/GY's run machinery, EVQ/VQ, SC/ESC and Derelict. The implementation includes CPython-compatible random/arithmetic, snapshot and event handling. EFC and distinct scripted encounter paths remain. |
| Simulation and art metadata | `WorldObjectCore`, `WorldStepper`, `MissionGrid`, `MissionKernel`, `BpbWire`, `BpbSpriteClock`, `BpbDraw`, `CaveBossKernel`, `HiveStepper`, EGY ship/mob/shot, SC mob/shot, and `JungleKernel`. Scene setup, remaining AI, event application and device-facing rendering live in script. |
| Portal, publication, characters and social | `PublishRows`, `ServerGlue`, `SpawnPoint`, `GroupArrival`, `BlastGate`, `HpObjectCap`, `PortalRules`, `PortalAnnounce`, `GateRotation`, `EschatonWalkers`, `DerelictPortal`, `EliteKey`, `FactionPortal`, `SecretRooms`, `KeyMaster`, `KeyReward`, `KillDrops`, `ExtraShells`, `HatShop`, `SkinShop`, `UcExchange`, `RetailFriends`, `RetailBot`, `OwnerPassphrase`, `NameHues`, and `ServerPerf`. Callers still own coordination and effects. |

## Phase 1 order and checks

Run the ten-second scene boot with port 0 at every step and check exit status, READY and clean script/parse logs. Pick one or two checks that most directly exercise the changed entry points. A representative parity check is sufficient where behavior can be compared directly. Run the 19 required game scenes (the 16 `*_run_game_verify` scenes, `sc_run_native_game_verify`, `etl_retail_mechanics_verify`, and `mission_drops_verify`) and the main loopback Python wire checks at milestones of about 5–10 modules and before Phase 2. If a milestone check fails, narrow down to the affected path. Audit Python entry points for prohibited real clients and remote targets before running them.

| Order | Dependency slice | Checks beyond boot |
| ---: | --- | --- |
| 1 | Hot leaf functions on the original endpoint: live geometry rows, scene-row encoding, interaction target history, and remaining `RetailGame` capture and state-credit logic. Keep scene access and owning dictionaries at the current seam. Reuse `PublishRows` and `ServerGlue`. | `publish_rows_native_verify`, `server_glue_verify`, `world_native_verify`, `state_credit_verify`, `boss_hp_publish_verify`, `home_wing_wire_check.py`, `egy_panel_press_wire_check.py`, `client_buffer_wire_check.py`, `world_hz_wire_check.py`. |
| 2 | Leaf content and character policy: score, mission drops/chests, room metadata, item/character catalogue, shell stats and station rules. Extract calculations before profile and room mutation. | `mission_drops_verify`, `compact_save_verify`, `mission_score_wire_check.py`, `relog_persist_wire_check.py`, `chest_uc_wire_check.py`, `shell_bay_wire_check.py`, `starter_kit_wire_check.py`. |
| 3 | World room data/building, `WorldObject`/`WorldHost` tick and event application, then remaining encounter/actor logic. Keep one implementation where an existing native kernel already has the same behavior. Treat EFC, GY/EGY boss/mid/actors and legacy standalone variants as distinct. | Run game scenes grouped by family, `world_native_verify`, `full_run_native_verify` where transcripts cover the step, `kernel_events_wire_check.py`, `trap_trigger_wire_check.py`, `boss_hp_wire_check.py`, Derelict combat and progression scenes. |
| 4 | Run cache, adapter and generation lifecycle, role routing, portals, interactions, score and completion orchestration, then `Room` and `RetailGame` lifecycle. Move pieces as their leaves become native. | Requested game-scene matrix, `quick_portal_wire_check.py`, `door_trigger_wire_check.py`, `map_role_wire_check.py`, `run_seed_wire_check.py`, `group_arrival_wire_check.py`, `key_reward_wire_check.py`, `mission_score_wire_check.py`. |
| 5 | Room host pool, splits, handoff and return after the run and portal APIs stabilize. Then native social/commands, endpoint boot and optional verification glue. Keep storage effects with their owning subsystem. | `room_host_wire_check.py`, `split_doors_wire_check.py`, `room_host_rights_check.py`, `rejoin_room_wire_check.py`, `friends_wire_check.py`, `semi_admin_wire_check.py`, `admin_hue_room_host_check.py`, `research/tools/starbreak_server_verify.py`. |
| 6 | Web bridge and account logic after agreeing with the existing native session/profile boundary. Retain save formats, paths and ownership. Remove server dependencies on Godot client scripts once the replacement paths are verified. | Loopback `web_account_name_wire_check.py`, `web_real_name_wire_check.py`, `web_edits_offline_check.py`, and applicable web storage and codec checks. Preserve Godot ENet/WebSocket server and client smoke coverage for shared scripts. |

Use SCons with the prescribed macOS universal debug flags. If the old library is loaded, build into an ignored staging directory and replace via a temp filename and atomic move. Record which binary was tested and keep committed source and the required debug binary usable together. Use fixed-width signed conversions for Godot Variants where overloads differ between Clang and GCC. Verify Linux when local tooling can build that target.

## Phase 2 dependencies and risks

- Extract plain C++ values at the native policy/data boundaries, then isolate Godot Variant, object, scene, time, file, and socket operations behind adapters. Preserve insertion order, integer and float types, signed wrap, mp units, rounding, null versus absent fields, and ownership semantics. Use the same native gameplay sources for both adapters during transition.
- Implement the standalone CLI, local data/archive resolution, profile persistence, event loop, native TCP/WebSocket integration and process supervision in `native/standalone/`. Keep fixed/variable world clocks, session event ordering, room ownership and backpressure observable. Compare bytes at fixed seeds and inputs with the current independent Python codec, including empty/missing fields and world/owner IDs.
- Use the brief's measured retail stack as a reference when choosing the headless runtime. Reuse the existing protobuf-style encoders and preserve fixed-tick semantics. Compare POSIX event loops and room isolation models against the current process model. Record the selected stack and before/after measurements under Decisions in `PORT_PROGRESS.md`.
- Measure hub and room-host CPU and memory on the same machine with the same fixed seed, room, client count, tick settings and observation window. Record the measurements and exercised workload in `PORT_PROGRESS.md`.
- **State continuity.** Snapshots, portal instance seed, run role and retained HP/door state must survive revisits and host transfers. Test failure and recovery as well as happy paths. One player leaving a split must never free another player's room.
- **Timing and compatibility.** Portal clocks, 20/60 Hz simulation modes, elapsed credits, guard windows and per-client state must preserve semantics. A constant random seed alone does not fix timer order or unseeded loot, so isolate those fields in parity comparisons.
- **Resources.** Godot cache age, tracked platform binaries, archive layouts, uid/preload behavior, and optional BPB assets can cause clean-checkout failures. Preserve supported fallback and scenario coverage until equivalent replacement is verified. The macOS extension requires atomic replacement if loaded.
- **Storage.** Keep original profile formats, browser account paths, ownership, and staging/rename behavior. Preserve the workspace's no-network constraint with local loopback for required server checks. Keep captured map links read-only and do not execute anything from them.

## GDScript inventory

Paths below are relative to `game/`. Counts include comments and blank lines. This is a conservative resource inventory of entry points, project autoloads, explicit loads/preloads, scene resources, class dependencies, and conditional paths. A listed client/UI resource can be loaded by Godot to resolve a class or a preload without executing its client path in a headless server. The inventory includes those dependencies because they matter when removing the Godot runtime.

### Endpoint and optional server scripts

| File | Lines | Role |
| --- | ---: | --- |
| `server/blast_gate.gd` | 47 | Native Blast interaction gate wrapper and reference |
| `server/eschaton_wings.gd` | 203 | Captured Eschaton extension and gate slot transforms |
| `server/retail_catalogue.gd` | 251 | Native client's item and shell catalogue setup |
| `server/retail_character.gd` | 403 | Godot item/loadout to retail character translation |
| `server/retail_commands.gd` | 331 | Retail client gear, key, currency and gameplay commands |
| `server/retail_game.gd` | 9784 | Session, portals, rooms, publication, damage and rewards |
| `server/retail_geometry.gd` | 67 | Live collision shapes to wire geometry |
| `server/retail_play_verify.gd` | 1565 | Opt-in headless route and gameplay verifier |
| `server/retail_player.gd` | 365 | Native player pose, movement, contact and proxy state |
| `server/retail_room.gd` | 60 | Retail room subclass and travel/completion signals |
| `server/retail_scene.gd` | 86 | Scene draw commands to cached native art rows |
| `server/retail_shell_station.gd` | 24 | Retail shell station actor |
| `server/retail_shop.gd` | 162 | Retail shop catalogue and NPC publication setup |
| `server/retail_social.gd` | 1109 | Chat, rights, factions, friends and persistence |
| `server/retail_toaster_station.gd` | 45 | Retail Toaster creation actor |
| `server/room_hosts.gd` | 259 | Room-host lifecycle, placement, splitting and recovery |
| `server/starbreak_host.gd` | 128 | Scene entry point, options and engine setup |
| `server/starbreak_server.gd` | 68 | Script-only native EFF test endpoint |
| `server/web_bridge.gd` | 942 | Original-client browser endpoint, TCP relay and private hosts |

### Project autoloads

| File | Lines | Role |
| --- | ---: | --- |
| `scripts/audio.gd` | 182 | Autoload for audio and muted headless policy |
| `scripts/bpb/bpb_content_registry.gd` | 1178 | Autoload for BPB definitions and content lookup |
| `scripts/bpb/bpb_library.gd` | 648 | Autoload for BPB lookup, art, and headless metadata |
| `scripts/game_settings.gd` | 686 | Autoload for settings and input |
| `scripts/item_database.gd` | 1990 | Autoload for item and roll catalogue |
| `scripts/net.gd` | 3280 | Autoload for Godot game transport, authority and shared state helpers |
| `scripts/player_stats.gd` | 1708 | Autoload for stats, loadout and player persistence |
| `scripts/web_runtime.gd` | 173 | Autoload for Godot browser/headless runtime policy |

### Shared world scripts

| File | Lines | Role |
| --- | ---: | --- |
| `scripts/world/client_anim.gd` | 115 | Client motion/animation law helpers |
| `scripts/world/client_prng.gd` | 33 | Client-compatible pseudorandom generation |
| `scripts/world/efc_floor_builder.gd` | 330 | Fungus Cave floor generation |
| `scripts/world/eschaton_state.gd` | 176 | Godot shared Eschaton hub state |
| `scripts/world/generated_run.gd` | 334 | Run generation, hot cache and prefetch integration |
| `scripts/world/hat_shelf.gd` | 53 | Hat shelf actor and interaction |
| `scripts/world/hat_stand.gd` | 84 | Hat stand actor and interaction |
| `scripts/world/host_warmup.gd` | 33 | Headless host warmup helper |
| `scripts/world/mission_adapter.gd` | 215 | World encounter lifecycle and shared event sinks |
| `scripts/world/mission_chest.gd` | 287 | Chest actor, private loot and opening |
| `scripts/world/mission_chests.gd` | 603 | Chest contents, gear rolls and mission supply |
| `scripts/world/mission_drops.gd` | 293 | Mission drops, loot profiles and world spawn |
| `scripts/world/native_run_bridge.gd` | 148 | Godot adapter for FullRunKernel |
| `scripts/world/perf_chest.gd` | 131 | Optional local profiling chest |
| `scripts/world/reference_run_bridge.gd` | 144 | Legacy/reference Python run bridge |
| `scripts/world/room_properties.gd` | 97 | Map data ID, world metadata and identifiers |
| `scripts/world/run_prefetch_worker.gd` | 83 | Child scene tree for native recipe prefetch |
| `scripts/world/santa_shop.gd` | 108 | Seasonal shop actor and stock interaction |
| `scripts/world/secret_pile.gd` | 45 | Secret room interaction and reward |
| `scripts/world/skin_stand.gd` | 104 | Skin stand actor and interaction |
| `scripts/world/uc_exchange_stand.gd` | 64 | Currency exchange actor and interaction |
| `scripts/world/world_data.gd` | 104 | Compressed world record loader and numeric normalization |
| `scripts/world/world_decor.gd` | 1131 | Captured decoration, transforms and placement |
| `scripts/world/world_host.gd` | 604 | Live room tick, actor registry, combat, event sink |
| `scripts/world/world_missions.gd` | 336 | Mission metadata and dynamic adapter dispatch |
| `scripts/world/world_object.gd` | 1702 | World actor wrapper, laws and native world core |
| `scripts/world/world_room.gd` | 150 | World document, collision, and scenery materialization |
| `scripts/world/world_run_cache.gd` | 166 | Run activation, parked room lifecycle and retention |
| `scripts/world/world_run_state.gd` | 397 | Roles, seeds, generated rooms, travel and progress |
| `scripts/world/world_tiles.gd` | 464 | Captured terrain tiles and collider materialization |
| `scripts/world/world_title.gd` | 60 | World title display |
| `scripts/world/world_visuals.gd` | 152 | World actor visuals/clip state |

### Shared mission scripts

| File | Lines | Role |
| --- | ---: | --- |
| `scripts/missions/boss_guard.gd` | 21 | Encounter guard and invulnerability state |
| `scripts/missions/cave_boss.gd` | 1271 | Fungus Cave boss and native cave-kernel adapter |
| `scripts/missions/cave_fsm.gd` | 1046 | Fungus Cave enemy controller |
| `scripts/missions/city.gd` | 2328 | Vanquished standalone encounter and full-run adapter |
| `scripts/missions/dumb_boss.gd` | 1076 | Underground Base standalone boss and fallback |
| `scripts/missions/dumb_common.gd` | 1311 | Underground Base shared actor/encounter operations |
| `scripts/missions/dumb_mid.gd` | 769 | Underground Base midboss |
| `scripts/missions/dumb_wave.gd` | 516 | Underground Base wave chamber |
| `scripts/missions/forest.gd` | 1321 | Fire Forest standalone and full-run encounters |
| `scripts/missions/full_run.gd` | 797 | Full-run activation, inputs, native replies, travel, and victory |
| `scripts/missions/full_run_efc.gd` | 208 | Fungus Cave full-run implementation |
| `scripts/missions/full_run_egy.gd` | 108 | Graveyard full-run Godot enemy/boss integration |
| `scripts/missions/full_run_egy_waller.gd` | 34 | Graveyard wall interaction adapter |
| `scripts/missions/full_run_friendly.gd` | 38 | Full-run friendly actor interaction |
| `scripts/missions/full_run_return.gd` | 35 | Mission return object |
| `scripts/missions/hulk_mid.gd` | 779 | Graveyard mid encounter |
| `scripts/missions/ice_boss.gd` | 974 | Frozen Blight standalone boss adapter |
| `scripts/missions/ice_mid.gd` | 528 | Frozen Blight standalone midboss adapter |
| `scripts/missions/jungle_boss.gd` | 1250 | Strands standalone boss controller |
| `scripts/missions/jungle_common.gd` | 669 | Strands shared actor/encounter operations |
| `scripts/missions/jungle_mid.gd` | 854 | Strands standalone midboss controller |
| `scripts/missions/lab_hard.gd` | 3060 | Temple of the Lost standalone boss controller |
| `scripts/missions/lab_mid.gd` | 1143 | Temple of the Lost standalone midboss controller |
| `scripts/missions/sc_bonesaw.gd` | 560 | Cathedral standalone Bonesaw guardian |
| `scripts/missions/sc_patriarch.gd` | 699 | Cathedral standalone Patriarch guardian |

### Shared game scripts

| File | Lines | Role |
| --- | ---: | --- |
| `scripts/abiding_warp_star.gd` | 83 | Duskwing warp effect and state |
| `scripts/admin_commands.gd` | 1413 | Godot game command dispatch and admin actions |
| `scripts/ally_info.gd` | 117 | Godot party overlay |
| `scripts/balefire_residue.gd` | 68 | Balefire residual attack |
| `scripts/blast.gd` | 242 | Wildfire secondary movement and attack |
| `scripts/blast_contact.gd` | 21 | Wildfire Blast contact helper |
| `scripts/build_info.gd` | 20 | Build/version information |
| `scripts/captured_blast.gd` | 196 | Captured Wildfire Blast poses and timing |
| `scripts/chat_ui.gd` | 679 | Godot chat UI and presentation |
| `scripts/client_math.gd` | 95 | Shared client-compatible math helpers |
| `scripts/command_help.gd` | 65 | Admin command help text |
| `scripts/compact_save.gd` | 700 | Godot save format and native compact conversion |
| `scripts/cookie_preferences.gd` | 69 | Browser preference storage policy |
| `scripts/damage_generator.gd` | 100 | Damage roll helpers |
| `scripts/damage_number.gd` | 255 | Damage number display |
| `scripts/damage_number_layer.gd` | 59 | Damage number display layer |
| `scripts/damage_rules.gd` | 61 | Damage and mitigation policy |
| `scripts/egy_arena.gd` | 695 | Measured Dropship arena geometry and tier data |
| `scripts/egy_barrel.gd` | 209 | Dropship explosive prop |
| `scripts/egy_decor.gd` | 263 | Dropship scene decoration |
| `scripts/egy_drone.gd` | 508 | Dropship drone state and attacks |
| `scripts/egy_enemy.gd` | 3050 | Graveyard actor state with native stepper |
| `scripts/egy_fight.gd` | 1553 | Dropship encounter, enemy bays, feedback, and drops |
| `scripts/egy_fsm.gd` | 78 | Shared Graveyard enemy state machine helpers |
| `scripts/egy_pickup.gd` | 352 | Graveyard/mission pickup actor and effects |
| `scripts/egy_projectile.gd` | 908 | Graveyard projectile with native stepper |
| `scripts/egy_rapid.gd` | 99 | Graveyard rapid-round policy |
| `scripts/egy_readout.gd` | 37 | Dropship encounter display/readout |
| `scripts/egy_ship.gd` | 886 | Dropship parts, damage and native ship stepper |
| `scripts/egy_tables_generated.gd` | 263 | Dropship captured data tables |
| `scripts/emote.gd` | 190 | Shell emote state and visuals |
| `scripts/enemy_health_numbers.gd` | 96 | Enemy health display |
| `scripts/eschaton_decor.gd` | 409 | Eschaton scene decoration |
| `scripts/eschaton_map.gd` | 1603 | Eschaton geometry and recorded positions |
| `scripts/fabricator_construct.gd` | 615 | Fabricator constructs and strikes |
| `scripts/fabricator_kit.gd` | 288 | Fabricator equipment and action rules |
| `scripts/grenade.gd` | 277 | Grenade simulation and damage |
| `scripts/ground_item.gd` | 245 | World loot actor |
| `scripts/hammer_plink.gd` | 150 | Ironclad projectile impact |
| `scripts/hit_flash.gd` | 71 | On-hit visual state |
| `scripts/hive_boss.gd` | 506 | Hive encounter state with native stepper |
| `scripts/hive_decor.gd` | 375 | Hive scene decoration |
| `scripts/hive_platforms.gd` | 53 | Hive ledge state |
| `scripts/hive_projectile.gd` | 403 | Hive projectile simulation |
| `scripts/hive_residue.gd` | 152 | Hive residual projectile damage |
| `scripts/home_chest.gd` | 127 | Home stash interaction |
| `scripts/home_decor.gd` | 157 | Home scene decoration |
| `scripts/home_wing.gd` | 103 | Home extension geometry and state |
| `scripts/interactable.gd` | 186 | Target bounds and use callback |
| `scripts/ironclad_companion.gd` | 278 | Godot companion lifecycle |
| `scripts/ironclad_kit.gd` | 1023 | Ironclad equipment and combat actions |
| `scripts/ironclad_pose.gd` | 123 | Ironclad attack pose mapping |
| `scripts/item_data.gd` | 651 | Item model, bonuses, and derived equipment values |
| `scripts/key_deposit_pillar.gd` | 116 | Eschaton key/deposit object and use |
| `scripts/key_depository.gd` | 329 | Key deposit, zone currency, and Cathedral opening |
| `scripts/mission_portal.gd` | 189 | Portal object, description, and use |
| `scripts/mission_score.gd` | 161 | Mission XP, caps, level curve and shell scoring |
| `scripts/native_chat_font.gd` | 102 | Godot chat glyph composition |
| `scripts/native_chat_metrics.gd` | 99 | Chat glyph metrics |
| `scripts/net_bullets.gd` | 456 | Godot shot/attack transport and actor mapping |
| `scripts/net_capture.gd` | 446 | Stable IDs, scene capture and publication helpers |
| `scripts/net_ghosts.gd` | 832 | Godot remote world and actor presentation |
| `scripts/net_headless.gd` | 7 | Godot ENet/WebSocket host scene entry |
| `scripts/net_hub.gd` | 444 | Godot game mission hub and room coordination |
| `scripts/net_players.gd` | 146 | Godot player/world lookup, grouping and placement helpers |
| `scripts/one_shot_effect.gd` | 30 | Transient Godot visual effect |
| `scripts/pickup_visuals.gd` | 70 | Pickup sprite/state mapping |
| `scripts/player.gd` | 2671 | Godot gameplay shell, input, equipment and combat |
| `scripts/player_boost_number.gd` | 66 | Local pickup notification |
| `scripts/player_hurt.gd` | 81 | Damage and hurt handling |
| `scripts/portal_visuals.gd` | 62 | Portal presentation helpers |
| `scripts/projectile.gd` | 366 | Generic shell projectile |
| `scripts/projectile_explosion.gd` | 102 | Projectile area-damage result |
| `scripts/proxy.gd` | 360 | Deployable shell projectile and effects |
| `scripts/proxy_burst.gd` | 118 | Deployable projectile burst |
| `scripts/proxy_fire.gd` | 175 | Deployable weapon fire |
| `scripts/proxy_pickup.gd` | 54 | Deployable weapon pickup |
| `scripts/remote_player.gd` | 256 | Remote player model and base of RetailPlayer |
| `scripts/rocket_missile.gd` | 561 | Shell projectile motion and area damage |
| `scripts/room.gd` | 2341 | Shared room construction, portals, fight lifecycle and client art |
| `scripts/save_code.gd` | 53 | Save code import/export helpers |
| `scripts/sc_arena.gd` | 771 | Measured Cathedral arena data and shapes |
| `scripts/sc_boss.gd` | 460 | Standalone Cathedral boss, parts and damage |
| `scripts/sc_decor.gd` | 262 | Cathedral scene decoration |
| `scripts/sc_decor_capture.gd` | 676 | Recorded Cathedral decoration data |
| `scripts/sc_fight.gd` | 877 | Standalone Cathedral fight state and victory |
| `scripts/sc_formation_gen.gd` | 167 | Cathedral shot formation generation |
| `scripts/sc_formations.gd` | 133 | Cathedral shot formation data |
| `scripts/sc_hopper.gd` | 361 | Cathedral hopper actor and native stepper |
| `scripts/sc_hopper_blast.gd` | 61 | Hopper projectile/area attack |
| `scripts/sc_opening.gd` | 85 | Eschaton Cathedral opening sequence |
| `scripts/sc_platforms.gd` | 670 | Cathedral moving platforms and collision |
| `scripts/sc_reference.gd` | 146 | Cathedral reference motion and layout integration |
| `scripts/sc_reference_motion.gd` | 64 | Cathedral reference motion helpers |
| `scripts/sc_shot.gd` | 874 | Cathedral projectile and native stepper |
| `scripts/sc_shot_physics.gd` | 66 | Cathedral shot physics helpers |
| `scripts/sc_squid.gd` | 402 | Cathedral squid actor and native stepper |
| `scripts/scene_draws.gd` | 36 | Scene drawing command records for wire and Godot |
| `scripts/score_panel.gd` | 72 | Godot score UI |
| `scripts/shell_animator.gd` | 551 | Shell pose model and visuals |
| `scripts/shell_station.gd` | 50 | Godot shell station interaction |
| `scripts/shell_storage.gd` | 191 | Home shell storage |
| `scripts/shield_block.gd` | 56 | Shield contact and damage prevention |
| `scripts/texture_atlas_importer.gd` | 232 | Godot texture atlas handling |
| `scripts/training_dummy.gd` | 136 | Eschaton training target and damage state |
| `scripts/ui_skin.gd` | 399 | Godot UI skin and drawing |
| `scripts/web_accounts.gd` | 569 | Browser authentication/storage and save paths |
| `scripts/web_host_link.gd` | 130 | Godot web transport integration |
| `scripts/web_multiplayer_codec.gd` | 40 | Godot WebSocket message serialization |

### Shared BPB scripts

| File | Lines | Role |
| --- | ---: | --- |
| `scripts/bpb/bpb_document.gd` | 632 | Decoded BPB document, animations and shapes |
| `scripts/bpb/bpb_hitbox_driver.gd` | 179 | BPB frame hitboxes on shell models |
| `scripts/bpb/bpb_reader.gd` | 106 | BPB binary reader |
| `scripts/bpb/bpb_sprite.gd` | 399 | BPB sprite state, shape queries, and rendering |
| `scripts/bpb/closed_portal_art.gd` | 25 | Authored closed portal texture lookup |

### Shared item scripts

| File | Lines | Role |
| --- | ---: | --- |
| `scripts/items/baculus_totem.gd` | 227 | Baculus's support construct |
| `scripts/items/baetyl_shot.gd` | 169 | Baetyl projectile |
| `scripts/items/boomerang_shot.gd` | 189 | Boomerang projectile |
| `scripts/items/burner_missile.gd` | 199 | Burner missile and area attacks |
| `scripts/items/preceptor_wave.gd` | 150 | Preceptor attack wave |
| `scripts/items/r4_gear.gd` | 433 | Gear from packaged data, with item conversion |
| `scripts/items/r4_object.gd` | 243 | Packaged object runtime |
| `scripts/items/r4_upgrades.gd` | 337 | Packaged gear upgrades and effect assignment |

### Shared AI scripts

| File | Lines | Role |
| --- | ---: | --- |
| `scripts/ai/efc_navigation.gd` | 16 | Fungus Cave navigation entry point |
| `scripts/ai/efc_observation.gd` | 114 | Fungus Cave bot observations |
| `scripts/ai/efc_path_planner.gd` | 309 | Fungus Cave bot route planning |
| `scripts/ai/efc_path_trail.gd` | 115 | Fungus Cave bot route trace |
| `scripts/ai/efc_route.gd` | 201 | Fungus Cave bot route execution |
| `scripts/ai/eff_navigation.gd` | 249 | Fire Forest bot movement queries |
| `scripts/ai/eff_observation.gd` | 219 | Fire Forest bot observations |
| `scripts/ai/eff_route.gd` | 154 | Fire Forest bot route execution |
| `scripts/ai/graveyard_observation.gd` | 133 | Graveyard actor state for bots |

### Development bridge dependencies

| File | Lines | Role |
| --- | ---: | --- |
| `dev/sbpe_bridge/mirrored_player.gd` | 109 | Development capture bridge remote avatar |
| `dev/sbpe_bridge/receiver.gd` | 225 | Development capture bridge receiver |

