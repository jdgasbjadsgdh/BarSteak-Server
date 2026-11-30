# Performance: rooms with many mobs and shots

USER-STATED goals: "Ur goal should be 200fps for all players" (2026-10-16);
"run on very poor devices, at good frames (60fps), without lag" (2026-10-20,
first section below);
"Next task, more optimization, paritcuarlyl with lots of mobs and bullets,
like in etl and sc." and "also egy has a lot of mobs." (2026-10-17).

Where a room's cost lands: offline, everything runs in the player's game; in
a multiplayer game the fight runs on a mission worker (its own process, one
core), and each player's game only applies snapshots, flies the shots
(`NetBullets`) and draws. See `DEDICATED_SERVER.md` for the multiplayer side.
The original-client server's own frame cost (its once-a-minute `SERVER_PERF`
log, room-build stalls, the publication loops in C++): `SERVER_FRAME_PERF.md`.

## Native first: Cathedral and Graveyard shots (2026-10-25)

USER-STATED (2026-10-25): "So the fixes are mostly switching things to C++
right? if there are any ways that things are optimized, optimize the rest of
the game in this way too and make a note to always do it that way". The rule
is now at the top of `native/README.md`: hot loops move to the GDExtension,
the GDScript stays the fallback and reference, a `*_native_verify` proves
the two identical every step, and every committed library is rebuilt.

**Ported** (both identical to their GDScript every step, `--no-native` A/B):

- `ScShotKernel` (Cathedral shots' sweeps: walls, platform pieces, landings,
  the plinkos' bounces). `tools/sc_native_verify`: the Cathedral and its
  Elite, a whole fight each (24000 steps, the boss hit every second, every
  shot kind up to 348 at once) identical.
- `EgyShotStepper` (the Graveyards' straight shots and explosions, stepped by
  `EgyFight.step`; homing, falling and bouncing kinds stay GDScript; the
  shot's GDScript runs only for a hit, an expiry, a touch someone could
  feel). `tools/egy_native_verify`: Elite and regular Graveyard, 7200 steps
  from a /rapid start, up to 176 shots, shots, mobs and player identical.
- Driven Graveyard shots, mobs and drones no longer run an empty
  `_physics_process` every step (their fight steps them).

**Results** (this Mac, M3, debug, headless; the same seeded fight both ways,
physics step ms p50 / p90):

| room | GDScript | native |
|---|---|---|
| Cathedral (`sc`, 14000 steps, up to 244 shots) | 1.08 / 1.65 | **0.92 / 1.38** |
| Elite Graveyard (7200 steps, up to 176 shots) | 1.83 / 2.56 | **1.74 / 2.47** |
| Graveyard (`hulk_normal`, up to 108 shots) | 1.53 / 1.98 | **1.38 / 1.77** |

The Graveyard gain is small: a shot was ~1-2 us of GDScript; the mobs are
most of the step.

**Graveyard mobs** (USER-REQUESTED 2026-10-25: "port the Graveyard mobs'
every-step parts (hit test, poses, then the machines) to C++ with an
identity verify"). MEASURED first (temporary timers, a mob's step): 17.5 us,
of which the engine's `move_and_slide` 4.9, the hit test 4.6, the rest of the
frame 5.4, the machines 2.0 (8.9 on a think tick), poses 0.6. `EgyMobStepper`
now runs all of it but the rare events; the state stays the mob's GDScript
members. `tools/egy_native_verify` (now with the player running and jumping
on a fixed schedule): both Graveyards, 7200 steps, up to 314 shots, every
movement state, every attack (shoot, throw, flame, tail, drill, punch) and
pose (the wall climb too) identical every step.

| (same fight, this Mac) | GDScript | native |
|---|---|---|
| Elite Graveyard: a mob / a shot | 20.4 / 7.9 us | **11.7 / 4.6 us** |
| Elite Graveyard: step p50 / p90 / p99 | 2.25 / 5.69 / 10.34 ms | **1.71 / 2.80 / 3.58 ms** |
| Graveyard: a mob / a shot | 33.5 / 11.9 us | **17.9 / 5.7 us** |
| Graveyard: step p50 / p90 / p99 | 2.21 / 7.22 / 14.56 ms | **1.69 / 3.34 / 7.01 ms** |

What is left of a mob is mostly the engine's `move_and_slide` (~5 us).

**Sprite clocks** (USER-REQUESTED 2026-10-25: "port the sprites' per-frame
animation clocks (BpbSprite._process) to C++ with an identity verify").
MEASURED first: 190 sprites ticking a frame in a late Elite Graveyard fight
at 1.9 us each inside the call (0.37 ms a frame), 135 in the Cathedral (0.17
ms); ETL's world objects' sprites are seeked, not ticked. `BpbSpriteClock`
is each sprite's internal first child, ticking in the sprite's place of the
frame. `tools/sprite_native_verify`: the Elite Graveyard (player moving),
the Cathedral and the ETL boss room, every sprite in the tree (state, frame,
clock, finished, playing, loop, shown), 4800 steps, up to 413 sprites,
identical. The process phase (first to last `_process`, this Mac):

| room | GDScript p50 / p90 / p99 | native |
|---|---|---|
| Elite Graveyard | 0.33 / 0.50 / 0.71 ms | **0.21 / 0.30 / 0.43 ms** |
| Cathedral | 0.12 / 0.35 / 0.53 ms | **0.095 / 0.28 / 0.47 ms** |
| ETL boss | 0.38 / 0.59 / 0.96 ms | **0.34 / 0.52 / 0.77 ms** |

**"Just port everything"** (USER-STATED 2026-10-25), by measured cost:

- Every Graveyard shot kind (`EgyShotStepper`: homing, rockets, grenades,
  napalm, drone bombs, charging shots) and the ledge-drop rolls (0.30 ms a
  step in GDScript, ~5 us a mob). `egy_native_verify` identical, every kind
  in the trace. Elite Graveyard step p50 / p99 1.50 / 4.24 -> **0.71 /
  1.59 ms**; Graveyard 1.30 / 2.24 -> **0.58 / 1.74 ms**.
- The Cathedral shots' whole step (`ScShotStepper`; MEASURED first: 25-46 us
  a shot -- the touch asked twice, the art, the sweeps' GDScript wrapping).
  `sc_native_verify` (art traced): both Cathedrals, 24000 steps, all nine
  kinds, identical. Step p50 / p99: Cathedral 1.41 / 3.92 -> **0.61 / 1.84
  ms**; Elite 3.06 / 8.03 -> **0.84 / 2.90 ms**.
- Every-frame drawing (`BpbDraw`): the sprites' parts and the health
  numbers (MEASURED headless: 0.26 ms of numbers and 0.11 ms of sprite
  redraws a frame in the Graveyard). `sprite_native_verify --draw`: the
  drawn frames pixel-identical (Graveyard, Cathedral).

- The terrain test (`WorldHost.terrain_overlaps`, `WorldObject._check_blocked`)
  in `WorldStepper`. MEASURED first in the EFF boss floor: `_check_blocked`
  asked ~150 times a step at ~25 us, 3.7 ms of its 4.8 ms step.
  `world_native_verify` 17/17 (EFC's run map identical too). EFF boss floor
  step p50 / p99 4.85 / 5.76 -> **1.67 / 3.76 ms** (`etl_perf_probe`, late).

- The world objects' player hits (`WorldObjectCore.hurt_gate` and
  `hurt_players`: the reach gates, the rig's boxes, the hurtbox shape sync,
  the touch; the damage itself stays the player's GDScript).
  `world_native_verify` (hurtbox shapes traced too) 17/17. Late ETL boss step
  p50 2.58 -> **1.76 ms** (GDScript 3.60).

- The ETL encounter controllers' hot parts (MEASURED per controller first:
  jungle boss 0.90 ms a step, city boss 0.87, jungle mid 0.51, forest boss
  0.47, city mid 0.37, lab mid 0.31) and the cave boss's insects (0.5-0.9 ms
  in the EFC boss floor), natively (`MissionKernel`, `MissionGrid`,
  `CaveBossKernel`); the Graveyard drones too (`EgyMobStepper`). Every room
  identical (`world_native_verify` 17/17, `egy_native_verify` 2/2). Step
  p50, GDScript -> native: cave boss 1.28 -> 0.31 ms, jungle boss 2.50 ->
  1.42, city boss 1.25 -> 0.64, forest boss 2.80 -> 1.06, lab mid 0.67 ->
  0.31, Elite Graveyard 1.40 -> 0.65.

- Then, MEASURED again late in each fight (function timers, M3): the Hive's
  shots 0.69 ms a step (17 at ~40 us: three new ray queries each and the
  player touch), the Graveyard's Dropship and its ~20 parts 0.85 ms (each
  turret asking the fight where the player is), the Cathedral boss's touch
  0.17 ms (every mouth box asking the player for its hurt reach) and its
  squids 0.16 ms, the jungle boss's creatures about half its controller.
  Natively: `HiveStepper`, `EgyShipStepper`, `ScMobStepper`, `JungleKernel`
  (and in `MissionKernel` the forest's ground step and sweeps, the lab
  boss's bullet sweep, the city's sub-step boxes and wire pass).
  `hive_native_verify` 2/2 (new: spirits, slivers, residues, the player),
  `egy_native_verify` 2/2 (the ship, turrets, ledges, generators and panels
  traced too, the generators opened and destroyed on a schedule),
  `sc_native_verify` 2/2 (squids, hoppers and the player traced too),
  `world_native_verify` 17/17. Step p50, GDScript -> native: Hive 0.61 ->
  0.42 ms, Elite Hive 0.78 -> 0.40, jungle boss 1.82 -> 0.63, jungle mid
  1.05 -> 0.31, forest boss 1.57 -> 0.71, city boss 1.13 -> 0.56, lab boss
  1.60 -> 0.51 (another session's Godot running beside these, so the
  absolute numbers are high; the ratios are what count).

Left in GDScript (MEASURED, M3, late fights): the player's own step (0.13 -
0.16 ms in every room; input-driven), the rest of the ETL controllers (each
under ~0.2 ms a step now), the Cathedral's platforms (< 0.1 ms). The
engine's own `move_and_slide` is most of a Graveyard mob (~5 us).

**Fixed in the merged native world objects:** `WorldObjectCore` called
`_check_blocked()` without the object's bottom before its move, so natively
every one-way ledge was passed through (`lab_mid` split from its GDScript at
step 612 on the Mac). And clang fuses multiply-adds on arm64 by default
(13 in the old Mac library), which can round differently from the GDScript;
`SConstruct` now builds with `-ffp-contract=off`.

**Libraries:** macOS (universal, debug and release) and Windows (x86_64,
cross-built with mingw from the Mac) rebuilt and committed; the web build
still runs the GDScript.

## Native object stepping (2026-10-22)

USER-REQUESTED (2026-10-22): the host's low fps; "do fix 1" -- move the hot
loops to native code. `native/` is a GDExtension (C++, godot-cpp); see
`native/README.md` for building it.

**What moved:** the ETL-style rooms' objects (`WorldHost` / `WorldObject`, every
r4-ported room: ETL, the ice, forest, city, cave, dumb, jungle and hulk rooms,
the Cathedral's Patriarch and Bonesaw) are stepped by one `WorldStepper` per
host instead of each object's GDScript `_physics_process`: the lifetime, every
motion law, the anim and pose clocks, the art's clip time and the far-player
test. The rare parts stay GDScript and are called from it (a player in reach,
a trigger, a block, a flash, prop changes). The GDScript step is unchanged and
is the fallback wherever the library is not built (web and macOS for now), and
`-- --no-native` selects it.

**Same behaviour:** `tools/world_native_verify` plays each standalone room twice
(`--fixed-fps 60`, seeded, the toughest enemy hit every second), natively and
with `--no-native`, and compares every object's mPixel place, node position,
alive, pose, lifetime and sprite state, frame, clip time and visibility every
step: 17/17 rooms identical over 1801 steps (up to 339 objects). Two
differences it found on the way, both now mirrored: an object added during a
step first steps on the next (Godot copies its process list as a step
begins), and a sprite's clip time comes from the sprite's own clip, which for a
vid with several clips of one name is not always the one `WorldVisuals` picked
the state from.

**Results** (this PC, Windows, debug editor binary, headless; the same fight
both ways, `world_native_verify`'s timing), physics step ms p50 / p90:

| room | GDScript | native |
|---|---|---|
| ETL boss (`lab_hard`) | 4.46 / 5.53 | **1.54 / 2.38** |
| ice boss | 4.68 / 5.11 | **2.21 / 2.44** |
| cave boss | 3.31 / 4.29 | **1.24 / 1.94** |
| jungle boss | 4.41 / 6.69 | **2.90 / 4.93** |
| city mid | 1.95 / 5.19 | **1.40 / 4.13** |

What is left in those rooms is mostly the encounter's own controller
(`adapter.step`, the ported server AI): 1.0-1.6 ms a step in the cave and
jungle bosses (temporary timers).

**Not moved, measured first** (temporary timers, `etl_perf_probe --profile`):

- Star Cathedral (`sc --push=120`): step p50 1.25 ms with up to 32 shots. A
  native port of `SCShot` would save under a millisecond.
- Graveyard (`egy --egy-fight`): step p50 2.6 ms; per mob ~52 us, of which
  `move_and_slide` (already engine code) 17, the AI machines 13, the player
  hit test 9, poses 4.5; all shots together 0.45 ms. Porting the mob AI
  (`egy_enemy.gd`, ~2900 lines) would save ~0.5 ms.
- A whole drawn ETL boss frame here (window, 60 fps cap, `--frames`) is busy
  p50 4.8 ms, p90 6.4 ms: one room is not what holds a host below 60 fps; a
  host runs its own game, the hidden server and a worker per mission.

## Motion records, baked sprite frames (2026-10-23)

USER-REQUESTED: "do 3 and 4" (sending the original's motion in place of
positions; pre-baked rig frames).

**Motion records** (`NetCapture.Delta`, `NetGhosts`): a worker record carries
its velocity and is left out while the object is where that velocity puts it
(within 1 px); the player's copy goes on by it on the snapshot buffer's
timeline. A record under a receiver moves relative to it, and a child copy is
placed from where its receiver is by now. A new object goes every snapshot for
its first half second (it plays ahead of the others while it eases in).
Measured on a player's game over 20 s (`net_bullets_verify --client-cost
--push`, temporary counters):

| room | records / snapshot | bytes / snapshot (before zstd) | snapshot apply |
|---|---|---|---|
| Cathedral (`sc`) | 30.3 -> **3.4-4.2** | 4839 -> **1187-1421** | 0.59 -> **0.13 ms** |
| Graveyard (`egy`) | 14.2 -> **5.8** | 2714 -> **1589-1620** | 0.27 -> **0.10 ms** |
| ETL boss (`lab_hard`) | 91.2 -> **75-80** | 16429 -> **15400-16100** | 0.81 -> **0.52 ms** |

ETL's arms swing on curves, so most of them still change every snapshot.
How far a copy shown jumps when a record arrives (the buffer's own output):
mean 0.01-0.04 px, over 4 px 0-4 times in 20 s -- the same as sending every
record every snapshot (Cathedral 4, Graveyard 0). Before the two placement
rules above it was mean 1-3.5 px.

**Baked sprite frames** (`BpbSprite._baked`): a frame's parts as draw calls
(sprite, variant, source, transform, flip), worked out once per frame, variant
and facing and shared by every sprite showing it; drawing replays them. The
same calls in the same order: `sc_visual_verify` 771/771,
`sc_closed_art_verify` 3554/3554, `enemy_health_numbers_verify` 21/21,
`damage_number_batch_verify` 9/9 (pixels); `sbpe_visuals_verify` 426/431 (its
camera clamps, as before). GDScript time per sprite redraw (window, 60 fps,
temporary timers): ETL boss 8.2 -> **3.2 us**, Graveyard 12.4 -> **6.0 us**,
Cathedral 14.9 -> **5.7 us**; 0.1-0.4 ms a frame here, more in a browser.
Not baked into textures: the parts already batch (76-81 draw calls a frame),
and a texture per frame would cost far more memory than it saves.

## Guests' snapshot buffer, VSync option (2026-10-22)

USER-REPORTED: "network issue for the people connected". A guest's copies
chased the newest snapshot (exponential ease), so a late snapshot stopped them
and two arriving together (WebSocket through the tunnel) made them lurch.
Now they play back `NetGhosts.DELAY` (0.1 s, two snapshot intervals) behind
the sender's clock, between the snapshots either side of that moment:

- the world's copies (mobs, platforms, objects): each record is a keyframe
  at its snapshot's worker time (the bullet section's clock); a copy that
  stood still starts moving from the last snapshot, not across the gap;
- other players: presence carries the sender's time (appended, field 15:
  older games read the first 15), and so do their effects; a worker still
  uses the newest feet for hits;
- a new copy starts at its first record and eases onto the delayed timeline
  (`CATCH_UP`) instead of freezing until the others catch up;
- the worker's shots already flew on their motion (`NetBullets`), unchanged.

Checks: `net_interp_verify` 9/9 (the keyframe rules), `net_bullets_verify`
12/12 (alone), `dedicated_server_verify` 18/18, `mission_rooms_verify`
41/41, `web_multiplayer_security_verify` 37/37.

USER-REQUESTED: a VSync choice in Graphics (`GameSettings.vsync`, saved,
off by default and on reset, as 2026-10-20 asked for no vsync).

Failing before today, the same at 19549842: `net_world_verify` (written before
the hidden server: `Net.host` no longer makes this game the host at once),
`quick_mode_net_verify` (the friend never joins; a script error at its line
63), `full_run_state_verify` (a script error at its line 21, then a hang),
`r4_gear_game_verify` 88/95 (the seven Blasts never hit the dummy, failing
already at 4370b23e where the check was added).

Fixed on the way: full runs on Windows lost their AI ("Full-map runtime
closed unexpectedly"): the reference archive's deepest files passed 260
characters under the user folder; `full_map_worker.py` extracts through the
long-path form.

## Very poor devices at 60 fps (2026-10-20)

USER-STATED (2026-10-20): "continue optimization in ETL, EGY, and SC. I want
these to be able to run on very poor devices, at good frames (60fps), without
lag"; "the lag is mostly when there are a lot of mobs or projectiles, so later
in these fights"; "there's a lot of lag when zooming in particular"; "while
spamming zoom in etl, my fps drops to 40"; "make sure the game never uses
vsync"; "make sure egy fixes get applied to gy too".

The poorest devices this runs on are browsers (WEB_EXPORT.md: Chromebooks;
single-threaded WebAssembly and WebGL2), where a GDScript step costs several
times what it does here and every draw call costs CPU in the browser and its
driver. So both halves count: the scripts' step, and the drawing.

### How to measure (added)

`tools/etl_perf_probe.tscn`, in a window (not `--headless`):

- `--frames`: the whole frame a 60 fps screen gets. Frames are capped at 60;
  each one's busy time runs from its first physics step (or process step) to
  the end of its drawing (`RenderingServer.frame_post_draw`), split into
  physics / process / draw, with a line a second (worst frame, draw calls,
  mobs, shots). A frame macOS did not draw (window covered) is left out; the
  window stays on top.
- `--fast-forward=S`: S seconds of fight first at 6x (tick rate and time
  scale together: still 1/60 s a step), so the measuring starts late in the
  fight (USER-SUGGESTED: "u can speed up the simulation to get later in the
  fight quickly").
- `--zoom=a,b,..` [`--zoom-every=S`]: zoom presses while measuring.
- `--off=readouts|sprites|spriteproc|flash|hud|decor|node:Name`: A/B.
- `--compare-merge=DIR`: the same paused frame drawn from merged and from
  separate atlas pages, pixels compared.
- `--seed=N`, `--shot=PNG`.

A near-empty room (Home) already costs ~2.8 ms of drawing a frame here (macOS
OpenGL on Metal presenting); the fights' figures below include it.

### Results (this Mac, M3, debug, in a window, 2026-10-20)

A late, crowded fight (`--fast-forward`), whole frames at a 60 fps cap, ms:

| | before | after |
|---|---|---|
| Graveyard (`egy --egy-fight`, ~48 mobs, 70-110 shots) | frame p50 7.64, 594 draw calls | frame p50 6.19, **76** draw calls |
| normal Graveyard (`hulk_normal`, 54 mobs) | (same code) | frame p50 5.87, 75 draw calls |
| ETL boss (`lab_hard --push`, ~355 objects) | frame p50 8.00, 360-820 draw calls | frame p50 7.44, **81** draw calls |
| Graveyard, zoom pressed every 0.5 s | p99 46.9, worst 48 | p99 21.1, worst 32 (each level's first use) |
| ETL, zoom pressed every 0.25 s | **51 fps**, zoom frames' drawing 20 ms | **60 fps**, 7 ms |

The Graveyard step's hit tests (temporary timers, per step): shots 1.13 ->
0.44 ms, mobs 0.42 -> 0.24 ms. The Cathedral draws from merged pages too; its
frame was not measured again after the change.
### What changed (2026-10-20)

- **Vsync off** (`display/window/vsync/vsync_mode=0`). A browser still paces
  frames to the screen; that cannot be turned off from a page.
- **Merged atlas pages** (`BpbLibrary.merged_pages`): a set's 2048 px pages
  packed into as few 4096 px textures as fit (a browser's WebGL2 limit is
  asked first; under 4096 they stay apart). A sprite's parts alternate between
  pages (hulk 3.7 changes of page a frame, scboss 6.4, lab 2.3), and each
  change ended the renderer's batch, so every mob and shot was several draw
  calls. `get_page` now gives a page as a window (AtlasTexture) onto its merged
  texture, so page-local rects elsewhere keep working and batch; BpbSprite,
  the terrain and the flipped backdrop tiles draw from the merged texture
  itself (a window clips away the negative source sizes that flip). A texture
  swap rebuilds the set's merged textures in place. `--compare-merge` drew the
  same paused frames both ways: 0 differing pixels in the Graveyard; in the
  Cathedral and ETL only the FPS/HUD text that changed between the two
  captures.
- **Hit flash** (`HitFlash.apply`): a mob, drone, generator, squid, hopper or
  world object (and a player's copy of one) has no material while it is not
  flashing, and a shared one per flash level while it is. Each had kept a
  material of its own from birth, or from its first hit.
- **Graveyard and normal Graveyard hit tests** (`EgyFight`, both rooms run it):
  the players a fight acts on are worked out once a physics step (`_who`),
  not by every mob and shot several times a step; `PlayerHurt.touches` passes
  over a box outside the player's reach (`Player.hurt_reach`: the collision
  box and every Ironclad rig vul box) before the boxes are worked out; a mob or
  shot whose clip's hit boxes (`Clip.hit_reach`) cannot reach anyone skips
  working out its boxes (`anyone_touching`); a hit is tested before whether
  the player may be targeted.
- **Zoom**: Godot drops a font's glyphs for an oversampling no viewport uses,
  so every zoom press re-rasterized every glyph on screen (FreeType outline
  stroking, whole glyph textures re-uploaded); a 1 px hidden viewport per
  recent level keeps them (`GameSettings._keep_oversampling`). The chat
  wraps each message once (`ChatUI._message_rows`): its wrap measured every
  prefix of every line on every redraw, and it redraws on every zoom step and
  every frame it is open. A zoom also redraws every canvas item once; ETL's
  ~190 terrain chunks now record their tiles once on rendering-server items
  (`WorldDecor._record_tiles`) instead of re-running their draws, and a
  backdrop redrawn during a zoom covers the view the zoom ends on.
- **ETL objects** set their position only when it changed (it passed the
  transform to the art, readout and hit area every step).

### Checks (2026-10-20)

Passed: `bpb_verify` 76/76, `damage_verify` 90/90, `damage_number_capture_verify`
53/53, `damage_number_batch_verify` 9/9 (window), `enemy_health_numbers_verify`
21/21 (window, pixels), `chat_capture_verify` 303/303 (window),
`item_comparison_verify` 29/29, `sc_visual_verify` 771/771,
`sc_closed_art_verify` 3554/3554, `sc_reference_verify` 248625/248625,
`sc_reference_game_verify` 1291/1291, `sc_room_verify` 25/25,
`sc_hit_sound_verify` 16/16, `ironclad_verify` 281/281,
`training_dummy_verify` 32/32, `egy_rapid_verify` 58/58,
`egy_rapid_portal_verify` 22/22, `egy_nohit_probe` 11/11,
`egy_entity_cap_probe`, `egy_combat_probe`, `map_world_verify` 56/56,
`map_zoom_verify` 100/100, `map_package_verify` 2862/2862,
`full_run_terrain_verify` 494049/494049, `full_run_state_verify` 9850/9850,
`full_run_cache_verify` 16/16, `full_run_friendly_verify` 6/6,
`full_run_slopes_verify` 40/40, `world_mission_probe` 10/10,
`interactables_verify` 122/122; `msmoke_visual_verify`'s grid and the
exotic blasts of `fx_ingame_verify` are pixel-identical to the last commit's.

Failing as at the last commit, or for reasons outside this work:
`sc_enemy_damage_check` (the two opening-ledge checks, same at the last
commit; its squid and hopper flash checks pass), `sc_mechanics_verify`
107/108 (sshot speed), `sc_arena_verify` 47/48, `sbpe_visuals_verify`
425/430 (camera clamps), `egy_verify` 67/101 (its DroneHost stub),
`hud_icon_verify` (frag and blast icons draw nothing, same at the last
commit), `chat_commands_verify` 129/132 (item counts), `texture_verify`
162/166 and `eschaton_capture_verify` 76/79 (Graphics menu rows and portal
lists other work changed), `portal_layout_verify` and
`full_run_playable_verify` (the Windows-only full runs), `mission_rooms_verify`
(entering the full Graveyard on this Mac). Not settled: `fx_ingame_verify`'s
blast and shotgun stills differ from the last commit's; the frames captured
did not line up, so this is unverified either way. `texture_layout_verify`
needs fixture PNGs this repo does not hold. `sc_fight_verify`,
`sc_stage_verify` were stopped unfinished.

### Not done (2026-10-20)

- ETL: a boss wave spawning ~90 objects at once is one 200 ms step here.
- ETL: ~10 us per world object a step (motion, hit test, art about a third
  each); EGY: mob AI ~0.6 ms a step with fifty mobs; sprites' own animation
  clocks ~0.5 ms a frame.
- Godot redraws every canvas item when the zoom changes the text's
  oversampling: the sprites' and decor's GDScript draws still run once a zoom.

## How to measure

- `tools/etl_perf_probe.tscn` (offline, headless: scripts and physics, no
  drawing). Times each physics step from the first node's `_physics_process`
  to the last's, and samples peak shots/enemies/nodes.
  - `--map=<room>` (`etl_run@boss@default`, `sc`, `egy`, `hive`, ...),
    `--seconds=N`, `--push[=damage]` (hits the toughest enemy once a second so
    the fight moves on), `--egy-fight` (starts the Graveyard's Dropship round
    as /rapid does, seeded), `--profile` (counts the nodes stepping at the
    busiest moment, lists world objects by kind, and prints any timers set in
    `Engine.get_meta("perf")`).
  - God mode is on: nothing ends the fight by killing the player.
- `tools/net_bullets_verify.tscn -- --map=<room> --client-cost [--push]
  [--seconds=N]`: a player's game on a real hidden server and worker:
  snapshot application per snapshot and its physics step.
- Attributing time: temporary timers (never committed) wrapping functions and
  adding into `Engine.get_meta("perf")`; the probe prints them.

## Results (this PC, debug builds, headless, 2026-10-17)

Offline / worker physics step, median (p90):

| room | before | after |
|---|---|---|
| ETL boss, ~330 world objects, 290 enemies (`--push`) | 5.87 ms (6.5) | **3.65 ms** (4.2) |
| Star Cathedral, fight moving on (`--push=120`, 120 s, up to 55 shots) | 6.03 ms (8.8), 63% of steps over 5 ms | **1.82-2.30 ms** (3.3), 0.1% over 5 ms |
| Graveyard Dropship round (`--egy-fight`, 30 s) | 2.77-3.28 ms | 2.4-2.8 ms (varies with the round) |
| Hive | 0.76 ms | (unchanged) |

A player's game in multiplayer, per snapshot (20 a second) / physics step:

| room | snapshot | step p50 (p90) |
|---|---|---|
| Star Cathedral | 1.47 -> 1.37 ms | 0.38 (1.23) ms |
| ETL boss | 0.80 ms (4.65 before delta snapshots) | 0.28 (0.44) ms |
| Hive | 0.22 ms | 0.34 (0.49) ms |

## What changed (2026-10-17)

- **SC shots** (`SCShot`): every shot rebuilt a dictionary for every platform
  piece (80-odd) twice a step, and shots the fight did not launch (squids',
  eyes') scanned the whole `sc_platform` group to do it. Now the surfaces are
  built once per platform move for all shots (`_surfaces`, keyed by physics
  frame and `SCPlatforms.surfaces_version`, which counts each step and each
  piece change); a shot without a `platform_source` finds its world's
  `SCPlatforms` once. `_terrain_ahead` no longer copies the wall list and
  skips boxes outside the step's swept rectangle before the exact sweep.
- **ETL** (`WorldObject`): the props each step reads (owner type, block type,
  trigger, damages, lifetime, blink) are cached when they change
  (`_cache_tick_props`, from `setup`/`set_props`); motion laws that never
  change as they run (`relativeto` + `lerp`, or + a point `to` without dt --
  the boss's 204 arm segments) are read once (`_read_law`,
  `_add_time_fixed`); the player-hit check bails out with one distance test
  against a per-object reach (`_reach_radius`); single-frame art without
  timed boxes is not re-seeked. (2026-10-16 already: art placed once a physics
  step with cached pose states, hit checks skipped for far players, delta
  snapshots.)
- **Graveyard** (`EgyEnemy._touch_player`, `EgyProjectile._touch`): nobody
  within `EgyFight.TOUCH_REACH` (384 px) of a mob or shot -> its hit boxes are
  not worked out and the fight's hit test is not called (`anyone_near`).
- **Players' games**: ghost smoothing visits only copies still moving
  (`NetGhosts._moving`); copied bodies set their groups only when they change.

## Checks after these changes (2026-10-17)

Passed: `sc_reference_verify` 248625/248625, `sc_reference_game_verify`
1291/1291, `sc_room_verify` 25/25, `sc_hit_sound_verify` 16/16,
`ironclad_verify` 260/260, `fabricator_verify` 39/39,
`fabricator_game_verify` 147/147, `full_run_playable_verify` 2139/2139,
`full_run_friendly_verify` 6/6, `full_run_state_verify` 9850/9850,
`full_run_cache_verify` 18/18, `map_world_verify` 57/57,
`world_mission_probe` 10/10, `interactables_verify` 122/122,
`pickup_equip_probe` 26/26, `save_code_verify` 210/210, `egy_rapid_verify`
58/58, `egy_nohit_probe` 11/11, `net_bullets_verify` (Hive ENet and
WebSocket, Cathedral, ETL), `dedicated_server_verify` 18/18 ENet and
WebSocket, `mission_rooms_verify` 41/41, `web_multiplayer_security_verify`
37/37 (run alone: under a parallel load its 20-player roster check and the
bullet probe's 10 ms motion check can miss).

Failing the same way at the last commit (da442482), so not from this work:
`sc_mechanics_verify` 107/108 (sshot speed), `sc_arena_verify` 47/48
(background colour), `sc_stage_verify` 156/161, `sc_fight_verify` 63/65,
`egy_verify` 55/77 (its DroneHost stub lacks `target_feet(from)`),
`sbpe_visuals_verify` 425/430, `hive_verify` 80/103. `sc_verify` fails two
room-geometry checks, hits a script error at its line 100 and never quits
(it also ran past 10 minutes at the last commit). `egy_napalm_probe` hangs on
a null fight; several `egy_*_probe` tools print no pass/fail.

## Not done (ideas, measured)

- ETL: what remains is ~11 us per world object per step spread over motion,
  art and hit checks; a data-oriented rewrite (WorldHost stepping all objects
  in one loop over typed arrays) is the next big step.
- Graveyard: per mob ~30 us (its machines, `move_and_slide` ~10 us); per shot
  ~9 us (a wall raycast each step).
- Cathedral on players' games: its moving platforms change every snapshot;
  flying them on the players' games like the shots (a line and a velocity,
  sent again when they turn) would cut both the snapshot work and the
  platform jitter players stand on.
- Drawing is not measured here (headless); a rendered test with many sprites
  is still to do.
