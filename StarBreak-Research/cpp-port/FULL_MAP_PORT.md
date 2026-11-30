# Full map implementation notes

## SC room restore correction (2026-11-03)

Follow-up report: all platforms and doors disappear after a room revisit.
Found a shared cache bug: every cached room has children named `WorldRoom`
and `WorldHost`. Reparenting several rooms under the same cache causes Godot
to rename the colliding siblings. On restoration, the renamed host was not
found by `Room._spawn_world_fight`, which created a second host using the
same adapter and initialized the running encounter again. The original
tests revisited only the entrance's controller; that first cached room kept
its name and masked the problem in later rooms.

`WorldRunCache.restore` now restores both canonical node names before the
room searches for its host. A branch returns to its original controller and
contains exactly one active host. The earlier door-specific safeguard below
does not address this shared cause; the cache correction is the main fix.

Validation: the cache regression fails 2/22 checks before the correction and
passes 22/22 afterwards. The SC door/branch revisit test fails all eight new
controller identity/count checks before the correction and passes 96/96
afterwards. A rendered test compares platforms/doors through three cache
cycles, a source snapshot refresh, a real room trip and a branch re-entry:
17/17 pass, with zero differing image channels after fixing animation phases
and moving-platform positions for comparison. An independent legacy-cache
control reproduces the duplicate hosts and visual difference (14/17 pass).
Screenshots are under `builds/verification/sc-room-pixels`.
The final SC gameplay regression also passes 22/22, including switch gating,
Gen damage/progress persistence, boss travel and worker cleanup.

Current build: `sc-fullrun-20261103-3`. Stop and restart the running game;
an already-corrupted cached room may contain duplicate controllers from the
previous implementation. No native-library rebuild is needed for this fix.

## SC door revisits (2026-11-03 follow-up)

User report: a route led back to SC's starting room, and the return doorway
was gone after re-entering the branch. The source topology has a loop, so
returning to the starting room is valid. The exact reported layout was not
identified/reproduced; repeated traversal and rendered checks kept the doors
present in the first tested layout, and source snapshots retained them across
five other seeds.

Added a targeted recovery invariant in `full_run.gd`: SC's permanent ungated
boundary doors and their invisible crossing triggers are retained from the
generated recipe. Each room refresh recreates missing fixtures and corrects
a stale hidden DRAW flag. Gated encounter doors and core doors retain their
source-controlled behavior. A regression exercises all four entry paths,
their exact reciprocal ports, repeated revisits, a snapshot omitting a door
and trigger, a hidden doorway on resume, and walking through the recovered
door. The hidden-door resume check failed before the recovery change; the
fixed runs pass 88/88 checks on each of two layouts (176 total); the existing
SC gameplay suite also passes 22/22. Build label is
`sc-fullrun-20261103-2`; restart the running game to load it.

## Star Cathedral full run (2026-11-03)

The current request adds SC using the supplied
`starbreak-singleplayer-20261103-r1.zip`, commit
`651cd921f9fd194386d66609dc17895ce24887e5` (MIT). This supersedes the earlier
SC exclusion below: that older source had no SC full run.

SC uses the common Godot full-run adapter and a separate `sc_reference.zip`.
The previous `reference.zip` remains unchanged, preserving the existing
missions' source versions and EFF capture policies. Reproduce the bundle with
`python3 research/tools/r4port/bundle_sc_run.py --source <r1 checkout>`.
The runtime manifest includes the archive, its checksum and provenance; the
existing Windows export/materialization code includes it automatically.
No client, SBPE plugin, socket listener or external service is started.

The supplied generator prepares 30 persistent rooms: entry, engine/statue,
exploration paths, six Chest rooms, four guardian challenges, four Gens and
the boss. Its topology/count/probabilities are the source's local simulation
policy, not a claim of retail generation parity. Geometry, decoration,
creature AI, engine attacks, mechanisms and encounters run from that source.
Chest equipment rewards remain disabled as in the source session.

The captured ScPortal enters `sc_run`; `/quick off` selects the entrance and
the existing default `/quick on` selects its boss. The normal and Elite
standalone boss implementations remain intact. Separate invisible door triggers and
source-computed clear arrivals prevent travel on merely touching the wider
door artwork. The jump switch gates its Gen. Patriarch's selected player
passes through its trapdoor using the existing per-player collision transport.

The shared source state tracks unique Gen destruction, the 24-minute display
with two-minute bonuses, minute/Gen notices and the 24-second collapse. Zero
remaining time does not eject the player, matching the local source. Each
occupied room sends its players to the same boss when collapse expires.
Revisits reconcile source respawn/expiry clocks and clear transient shots;
room geometry, guardian completion and Gen state persist. Property-only
ModifyProps now clears damage/health/motion through the Godot boundary, as
required by SC corpses and mechanisms.

Validation:

- `sc_run_verify.py`: 116/116 source checks, including damage-driven
  Patriarch, Bonesaw, Hive and final-boss victories, all four Gens, timer
  bonuses, source topology and collapse, with socket creation prohibited.
- `sc_run_game_verify.tscn`: 22/22 actual Godot gameplay checks, both
  headless and rendered. Inspected entrance, jump challenge, dead Gen and
  boss screenshots under `builds/verification/sc-run`.
- `full_run_playable_verify.tscn -- --map=sc_run`: 1,037/1,037 checks
  across all 30 SC rooms. All missions together: 3,797/3,797.
- Two actual WebSocket players, `generated_run_net_verify.tscn --
  --mission=sc_run`: 19/19 checks for geometry, independent door travel,
  persistent rejoining and a new seed after closing the empty mission.
- Existing generation fixtures: 162/162 source-parity checks; Godot
  generation/network packet checks: 92/92; historical progression:
  9,850/9,850; quick-mode checks: 94/94. Python compilation and
  `git diff --check` pass.

The all-mission and quick-mode harnesses also report shutdown leak diagnostics
(8 ObjectDB instances / 2 resources); the focused SC gameplay/rendered checks
finish without them. Windows exports were not executed on this Mac; archive
packaging uses the existing tested runtime manifest/export path. Network 14
requires host and guests to restart the same build.

## Scope and AI policy

User request, 2026-10-14: implement the full maps from
`yosukira/starbreak-singleplayer`, after the existing boss/midboss ports.
Use BarSteak's AI for EGY; use the reference simulator's AI for the other
maps. The user explicitly excluded SC after confirming the supplied source
has no full SC run. Existing SC encounters remain available.

Reference checkout: `C:/Users/godma/.codex/reference/starbreak-singleplayer-fabricator`,
commit `13ee4aa59ec43a409557e047a30f8fda306ac6cf` (MIT).
The installed simulator under the user's SBPE folder provides the same
map/session modules. No game windows or screen control are authorized.

## Findings

- At the start, `game/scripts/world/world_missions.gd` listed six full-run portals:
  `efb_run`, `eff_run`, `eub_run`, `est_run`, `egy_run`, and `etl_run`.
  Their referenced adapter files were missing. They now use the shared
  `game/scripts/missions/full_run.gd` adapter and complete room banks.
- Existing standalone boss and midboss adapters live in
  `game/scripts/missions`. Their controllers and `WorldHost`/`WorldObject`
  boundary already reproduce the reference server/client split in Godot.
- Reference `localserver/maps/run_common/run.py::LevelRun` creates a
  persistent `RoomInstance` per route role. Each role receives a stable seed
  derived from SHA256 of `run_seed:role`. Revisits retain actors, RNG state,
  flags, killed enemies and encounter progress. Unoccupied rooms pause.
- `run_common/session.py` applies encounter/room requirements to doors,
  preserves player state during room changes, and uses named entry anchors.
  Full maps must not become disconnected arenas or reset on every door use.
- `run_common/actors.py::ActorSession` owns the exploration clock, actor
  creation, native lifetime feedback, drops and species/mechanics controllers.
  The map-specific `enemies.py`, `mechanics.py` and `presentation.py` modules
  supply behavior; decorative objects and hazards are not all enemies.
- EFB's route is `entry -> sector_1 -> sector_2 -> mid -> sector_3 ->
  final_approach -> boss`. Its source room bank has 3 entry, 3 sector_1,
  2 sector_2 and one of each remaining role. Optional generators assemble
  additional native modules, including slopes and tower layers. Source
  comments explicitly distinguish experimental generation from verified
  traversal; keep that distinction in validation reports.
- `efb_run/encounters.py` binds existing encounter controllers to each
  recipe's IDs, terrain and exits. Reusing a standalone controller without
  rebinding those fields would put the fight in the wrong place.
- `est_run/enemies.py` reuses Jungle enemy capabilities, but binds them to
  exploration terrain. EUB similarly composes its room actors and wave
  controller; ETL has room-specific unlock keys and a custom route class.
- EGY has a separate colored-switch route and persistent activation state.
  Its reference exploration AI is not the requested AI for this port.
  BarSteak's `EgyEnemy`, `EgyDrone`, `EgyFight` and projectile behavior are
  the existing local implementations to preserve/adapt.

## Implementation and validation log

- Added `research/tools/r4port/export_full_runs.py`. It invokes the actual
  reference run classes/generators at build time and exports 16 complete
  deterministic run plans per map, including links, entry anchors, source generation metadata,
  world decoration, actors and mechanism metadata. This keeps procedural
  assembly/data synchronized for clients: playing requires no separate Python
  or simulator installation. The Windows game includes its own private AI
  runtime, described below, and the playable adapter now uses these banks.
- Important additional finding: EUB and ETL wrap their base room packs in
  typed route planners. Their actual run constructors must be invoked;
  enumerating the base pack's rooms misses variable-length runs and event
  placement. The compiler now uses `EubLevelRun` and `EtlLevelRun`. EGY uses
  its `EgyRun` colored-switch state. `WorldRunState` is the corresponding
  persistent Godot progression model; gameplay, AI and transport are wired in.
- Related user correction: crouching must not move the camera. The native
  client's `PlayerCharacter::updateFacing` changes crouch pose/flag without
  changing the fixed WorldObject dimensions used by SBPE's camera. Added
  `Player.camera_body_size()` and removed the former drop-through workaround.
  Headless checks: camera crouch/drop 28/28; SBPE visuals 430/430. Source
  details are in `SBPE_CAMERA_AND_PICKUPS.md`.

Record completed changes, source comparisons, tests and remaining gaps here
as they happen; do not describe listed portals as implemented gameplay.

- User safeguard: authored SBPE research helpers must not activate in the
  real game. Added a shared simulator gate, protected plugin construction
  and manager imports, and retained it in plugin builder inputs. The gate
  verifies the marker, actual local executable and loopback endpoint.
  Headless policy/manager tests pass, as does the process-reader check in
  SBPE's own PyPy. See `SBPE_SIMULATOR_GUARD.md`. No client was launched or
  screen controlled for this change. This safeguard remains independent of
  the full-map runtime and does not load its helpers into the real game.

## Live room generation (2026-10-21)

Six source missions (EFB, EFF, EUB, Strands, EGY, Temple) now use their source
run constructors directly for every fresh portal seed. Opening the mission
constructs only its entrance; each later room is generated when the first
player enters it. Numbered-room part restrictions and EUB/ETL typed route
planning remain in the source generators. A revisit restores the same room
and its state; it does not reroll it. Once an empty mission is closed, opening
its portal again starts a fresh seed.

The native host runs the bundled Python generator and sends a compressed
recipe with travel (network protocol 13). Browser and native guests receive
identical geometry without running Python. Host and clients must be updated
together. EFC is generated in Godot instead: each floor is assembled from its
floor number's basket of map parts recovered from the retail recordings
(`research/tools/efc_analysis`, `efc_floor_builder.gd`), deterministically
from the run seed so guests build the same floor; its enemies are measured
FSMs (`cave_fsm.gd`) and its boss is `CaveBossMission`.
Historical exported banks remain as regression fixtures, not the live source
mission selector. Source generator experimental/SIM choices still apply;
this does not establish identical probabilities to the retail server.

Checks: `verify_live_generation.py` 162/162 source-parity and laziness checks,
`generated_run_verify.tscn` 79/79, two-player
`generated_run_net_verify.tscn` 19/19, full playable mission audit 2743/2743.
The network test covers independently entering a room, following into the
same layout, rejoining its cached entrance and reopening a fresh mission.

## Historical bank implementation (2026-10-15; superseded by live generation)

- Six full missions are playable: EFB, EFF, EUB, Strands, EGY and Temple.
  SC is excluded. There are 16 source-generated complete plans per mission,
  totaling **812 room recipes** (112/128/164/128/112/168 respectively). A
  new mission seed selects a plan; internal doors retain that seed. This is
  a finite precompiled room bank, not a claim of unlimited Godot generation.
- The five requested reference-AI missions run the **actual unmodified MIT
  source sessions/controllers**, including their Python RNG and mechanisms,
  rather than approximating them with generic enemies. `reference.zip`
  contains the source/data/license at the commit above. The private worker
  reconstructs the same seeded recipes; an independent audit verifies every
  baked room's geometry, object IDs and seed against those generators.
- `game/runtime/` includes the Windows interpreter and required libraries
  (about 23 MiB). There is no separate installation. The export plugin packs
  the runtime; exported games materialize their own files in `user://`.
  **Full runs currently require Windows**; existing non-full-run maps remain
  available on other targets. No simulator/client/SBPE plugin is started.
- `ReferenceRunBridge` uses private process pipes and a background thread,
  not a TCP/UDP server. It starts and stops only its owned worker. Clients
  build the same static rooms and receive the host's existing world capture;
  they do not run enemy AI. The no-socket audit covers all 812 room/session
  constructors, including EGY environment mechanisms.
- EGY's worker constructs a no-op enemy provider, so **zero reference EGY
  NPC AI ticks run**. Exploration uses our measured `EgyEnemy`, `EgyDrone`
  and projectile/FSM implementations. Wallers extend our patrol machine;
  their wall templates, health, lifetime/caps and timings use the source's
  explicitly labeled SIM policy. Sensors reuse our existing Godot mini-Seeker
  behavior. The mid uses the preexisting Godot Seeker port, and the final
  room uses our existing `EgyFight`/Dropship arena. Source environment
  mechanisms (generators, cranes, barrels, traps) remain separate from AI.
- Native `@room@entry` addresses preserve named arrivals and party travel.
  Boundary doors arm only after the player leaves the arrival overlap.
  Clients cannot request arbitrary internal addresses to skip gate checks.
  Network version 6 requires both players to update/restart; `/version`
  identifies `fullmaps-20261015-2` and 26 additional maps on Windows.
- `WorldRunCache` freezes/restores complete room subtrees and removes paused
  actors from physics/group scans. AI clocks/RNG, enemies, shots, health,
  switches and flags survive revisits. EGY's native boss/decor/return door
  are retained too; returning to its hall does not reset the Dropship fight.
  The boss return door has its own network capture root, so clients receive
  its visual and interaction without including it in fight status scans.
- EGY's green/purple/yellow switches persist, yellow waits for both Seekers,
  colored return portals become visible, and the hall boss gate requires all
  three. Midboss victory unlocks progression without declaring the whole run
  won. Final victory enables the native exit/return behavior. Loot keeps HP,
  ammo and EC denominations, and EUB wave titles use the native title events.

## Additional source/integration findings

- Generated Forest decoration may retain protobuf `{raw: base64}` strings.
  Decode these at export; passing wrapper dictionaries as visual names loses
  scenery. Native Strands also has capitalized `Jungle` visual names: preserve
  the visual identifier, while resolving the lowercase atlas filename/set.
- Source Forest clears MOVE using a message-property update with no message
  payload (default zero may be omitted by protobuf). Its snapshot helper
  rejects this case. The worker normalizes that clear into an empty movement
  message at the transport boundary; the source controller is unchanged.
- Damage attribution uses `(worldid, objid)` player identities. Passing a
  scalar breaks Temple's damage-target tracking. The Godot bridge supplies
  the actual attacker, including remote players; telepads likewise return
  remote movement through the existing player-specific RPC.
- Runtime-owned gates, falling terrain, lifts and destructible terrain must
  be dynamic objects, not baked collision walls. Export their IDs from the
  initialized source controllers/mechanisms. Native slope triangles also
  need exact polygon tests in the projectile collision grid: their bounding
  boxes include empty space and cannot replace the actual triangles.
- EGY's colored progress must reach the source environment snapshot as well
  as the Godot visuals. Applying the source `_progress` function removes the
  unlocked forcefields from barrel/crane geometry and opens the actual boss
  gate. A worker regression checks all three removals and the gate update.
- Native rolling barrels and their explosions use player ownership. They
  therefore need friendly contacts against our Godot EGY enemies and native
  damageable fixtures, in addition to ordinary enemy-to-player contacts.
  Each blast hits a target once; a rolling impact reports its native removal
  reason so the source mechanism creates the explosion.
- Obsolete first-pass `run/<role>/<sample>` banks are retained in ignored
  `builds/verification/old-map-banks`, outside runtime/export data. The game
  uses only the current `fullrun/<plan>/<role>` banks.

## Validation

- `full_run_content_verify.py`: **812/812 rooms** match the shipped source
  generators, with network sockets prohibited during construction.
- `full_run_worker_verify.py`: **631 JSON worker exchanges**, all six maps'
  permitted runtime roles, no failures.
- `full_run_completion_verify.py`: **23 damage-driven encounter/progression
  checks**, including all five reference final bosses, midbosses, EUB waves
  and Temple switch rooms. The bot accelerates damage, not controller state
  or timers; the source's timed phase gates still have to pass.
- `full_run_playable_verify.tscn`: all **50 rooms** in the first complete
  plans load with real AI, geometry, finite arrivals and native enemy art.
  Also tests actual EGY switch interactions, damage/time-based Seeker
  completion, return-door travel and pausing/restoring the same Dropship.
  It passes from the project and from a standalone exported PCK whose folder
  contains no project/runtime source files. The current suite has **2139
  checks**, including bundled descriptor/atlas-page checks for all six packs.
- Progression parity **9850/9850**; room persistence **16/16**; slope collision
  **40/40**; friendly barrel contacts **6/6**; connection/build diagnostics
  **19/19**. Test logs are under
  `game/artifacts/full-run*` (and the final-suite logs).
- All checks are headless/file-based. No game window or screen control was
  used. These automated checks do not claim a human has played every branch
  of all 16 plans; source comments marking experimental generation and SIM
  behavior remain applicable.

## Terrain regression and native entrances (2026-10-15)

- The user's Strands screenshot exposed a gap in the original validation:
  room loading and atlas availability did not establish that terrain was
  actually drawn, and the playable probe forced flat geometry. That probe
  now keeps real scenery visible and checks its selected atlas in every room.
- The Strands entrance's first object is `lobbyportal`, before 37
  `jungle.ledge` objects. With no decoration-level tile set, `set_id_for`
  incorrectly selected the base pack from that animated portal. It then
  rejected all jungle tile sets as conflicting. The new regression reproduced
  **zero tile placements and 37/37 uncovered platform centers** before the fix.
- Native `TileMap::getTileSetId` (local `mvmmoclient.exe.c`, lines
  254197–254297) calls `TextureManager::findTileSet` first and assigns a tile
  space only when that succeeds. The Godot path now does the same: sprites,
  creatures and empty visual IDs cannot select or poison the terrain atlas.
  Strands entry now places **440 tiles**, covering all 37 platforms.
- `full_run_terrain_verify` checks terrain bindings in **all 812 rooms**, plus
  actual scenery generation, atlas pages, tile patterns and terrain-center
  coverage in the 50 first-plan rooms. **494049/494049** checks pass. Frozen
  Blight sector 3 retains two unfitted multi-cell candidates; native
  `Tiles::generate` likewise leaves those cells FREE when no footprint fits
  (lines 254490–254540), so they are reported separately from missing tile
  patterns rather than replaced with invented art. All terrain centers are
  covered. `render_full_run_terrain.py` also renders the exported draw records
  with the real atlas pages for offline inspection of all six entrances.
- The six full-run entrances now occupy the existing right-side zone slots:
  EFB 154449, EFF 154426, EUB 154437, Strands 154451, Temple 154454 and EGY's
  existing ledge 38. EGY uses the ledge's top, not its bottom, for portal feet.
  The separate full-run set and superseded boss entrances are removed from
  the hub. Midbosses remain on the left; standalone boss maps remain valid.
  The entrance-only layout/travel suite passes **451/451** checks. The broader
  legacy sweep passes its 504 functional checks but reports shutdown resource
  cycles in existing standalone city/dumb/jungle/lab/SC adapters; the isolated
  full-run sweep exits cleanly.
- Portal titles use the ordinary mission names. The supplied Underground Base
  screenshot supplies its description and Very Hard label; Frozen Blight,
  Graveyard and Temple reuse their captured descriptions. Fire Forest and
  Strands use plain mission descriptions because their server flavor text is
  not supplied by the reference map code.

## Quick mode and mission hover UI (2026-10-15)

- `/quick`, `/quick on` and `/quick off` control a session-wide host setting.
  From Eschaton, a full-mission entrance routes directly to that same run's
  `@boss@default` room. It uses the full-run boss runtime and does not fake
  encounter completion or switches. Home, exit/internal doors and dedicated
  midboss entrances retain their routes. Disabling it restores entry rooms.
- Clients request the public mission ID; the host resolves the shortcut and
  broadcasts the actual boss address and seed. Arbitrary internal-address
  requests remain rejected. Quick state is appended to the existing room
  flags; older two-field flags default it off. A real localhost host/client
  test passes **8/8 + 11/11** checks, including client-initiated entrances,
  host-only commands, replicated state and restoring the entry route. The
  existing unreliable world-snapshot transport warns about a 48 KiB frame
  exceeding the MTU; no connection/route check failed. Tests disable the
  Tailscale helper and use only localhost ENet.
- The reference Python simulator has no replacement mission-panel UI: it
  uses the native client. Native HUD's MISSION branch and `ToolTip` define
  the layout (`mvmmoclient.exe.c` lines 226294–226313, 246232–246405).
  Width is 228 client pixels; text x=22, wrap width=186, first label y=28,
  spacer=8. Header is HemiHeadBold 16 with outline 3; mission name is Tenby
  16 and body Tenby 14 with outline 2. The elite notice is pure yellow.
- MissionPortal now uses the actual `ui.ttbgtopselect`, `ui.ttbgmid` and
  `ui.ttbgbot` atlas pieces through UiSkin. The invented polygon, stretched
  PNG chrome, extra cyan rule and old tiny text path are removed. The panel
  draws in HUD space, keeping its size and font sizes stable across world
  zooms, and hides when its owner is hidden/cached. The Underground Base
  description produces the same five line breaks as the user's screenshot.
  `render_mission_panel.py` generates a CPU atlas/font preview for inspection;
  this is explicitly not a GPU screenshot or screen capture.
- `quick_mode_verify` passes **73/73** checks: actual portal activation into
  all six boss runtimes, restoring the entry route, session persistence,
  host-only command handling, network flags, native panel assets/layout,
  camera-independent HUD scale and hiding panels with their owner.
- Final standalone Windows PCK rechecks pass **494049/494049 terrain**,
  **2139/2139 playable-room** and **73/73 quick/UI** checks, launched from the
  verification folder without the source project's path. No game window or
  screen control was used.

## macOS editor runtime and quick fix (2026-10-20)

The source project's full-map worker now starts with an installed Python 3 on
macOS (`/opt/homebrew/bin/python3`, `/usr/local/bin/python3`, then
`/usr/bin/python3`). The prior Windows-only gate silently substituted standalone
boss entrances, so `/quick off` could not select the first room on this Mac.
Windows keeps its bundled interpreter. macOS exports still need a bundled
interpreter and are not enabled by this editor-only change; browsers continue
to receive AI from a multiplayer worker.

`/quick` is a personal setting (superseding the October 15 host-wide section):
room flags never overwrite it, and the opening player's choice is passed to
the mission server. The Mac offline suite passes 80/80 checks, including all
six boss runtimes, first-room restoration and client-local commands. The real
worker protocol passes 775 exchanges across all six missions. The terrain
suite passes 493526/493526 checks across 812 room recipes after the native
exterior-fill correction; no terrain centres are uncovered.

EFF-specific capture findings and limitations are in `EFF_CAPTURE_FINDINGS.md`.

## EFF in multiplayer: slopes, midboss door, floors, scenery (2026-10-21)

USER-REPORTED while playing EFF with `/bot` (which turns the game into a
client of its own hidden server): invisible ramps, a room drawing no terrain
after leaving and re-entering the midboss room, being stuck under the floor
entering the midboss, and a jittering background.

- **Slopes:** Forest's `slope`/`sslopeg`/`sslopeu` terrain is plain-image art,
  so it is a host object, and NetCapture copies sprites and bodies but not
  still images: clients got the collision with no art. A client's
  `WorldRoom.add_local_images()` now draws image terrain that nothing moves,
  damages or removes from the room's own data (collision still comes from
  the host). Client probe: 34 entry-room slope pieces drawn, ramp visible.
- **Midboss exit (USER-STATED):** the room is left by a walk-in
  `forest.nextdoor` (100x100, against the right wall, bottom where the portal
  stood) instead of the SIM `lobbyportal` used with Interact; it still needs
  the midboss beaten (`WorldRunState.midboss_exit_door`). The reference worker
  still knows the id as its portal, so its initial props are not applied to
  it (`replaced_doors`).
- **No way back (USER-STATED):** once past the EFF midboss, the door back into
  its room is refused (`WorldRunState.allows`). Re-entering it was what
  blanked a room on the client; that path no longer exists.
- **Stuck under the floor:** the midboss floor steps are server terrain, and
  the reference encounter raises them 16 px above the room data (top 416, not
  432). A copied solid that appears touching the player was treated as
  "appeared on top of you" (the hurt box reaches below the feet) and let the
  player through, so they sank into it. `GhostSolid` now clips only on a real
  overlap with the player's collision box. Arriving clients also wait (at most
  2 s) for the room's first snapshot with bodies before their physics runs.
  Client probe: feet stay at y 416 through the floor's arrival.
- **Jitter:** `WorldDecor` placed its camera-following layers before the room
  camera moved each frame (priority 0 vs 200), a frame behind in 90/90 moving
  frames; it now runs after the camera (250): 0/90.

Probes: `tools/eff_client_render_probe.tscn` (owner client of its own server,
door walk, frames), `tools/eff_render_probe.tscn` (offline frames),
`tools/eff_jitter_probe.tscn`, `tools/eff_terrain_probe.tscn`.

The later ordinary-room revisit report identified the underlying blank-floor
cause: retained tile rendering items were freed on reparenting, not only on
deletion. That lifecycle is now fixed. Door triggers use the doorway edge,
reliable room-change events immediately retire departed players, and the EFF
midboss minions have a separately tested motion correction. See
[EFF_ROOM_TRANSITION_FIXES.md](EFF_ROOM_TRANSITION_FIXES.md) for implementation,
evidence and real ENet/WebSocket reproduction commands.

## Red brier contact correction (2026-10-21)

`forest.brier128` already carried damage=25, enemy ownership and solid terrain.
Its collision stopped the player at the top boundary, while contact damage
required strict overlap with vulnerability boxes. Standing safely on the
solid therefore never took its damage. Rectangular damaging terrain now
checks the physical player box with 0.125 logical px tolerance (covering the
0.08 collision safe margin). Normal enemies retain their rig-based contacts;
hovering a full pixel above a brier remains safe. Damage still passes through
the normal player armor/cooldown path. `spike_contact_verify.tscn` covers the
standing, safe-margin, hovering, adjacent, ordinary-terrain and enemy cases.
