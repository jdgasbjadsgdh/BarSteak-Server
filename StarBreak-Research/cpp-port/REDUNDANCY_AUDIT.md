# Redundancy audit (2026-11-17)

USER-REQUESTED (relayed by the main session): "When we switched to the real
client, a lot of things that required revision are built into the client. See
if we can remove as many redundancies as possible. Another form of
redundancies are issues that stemmed from the same cause that we fixed
earlier. See if multiple things that have specific solutions can be covered by
a more efficient umbrella solution."

Two parts:
- **A.** Dead weight left from before the switch to the original client.
- **B.** Groups of fixes that share one root cause.

Each finding has a status:
- **DONE**: implemented and verified (section C).
- **READY**: proven safe, but it changes what players download or what
  deploy/update scripts read, so it waits for the main session's OK.
- **PROPOSAL**: worth doing but risky or large; not implemented.
- **REJECTED**: checked and not redundant; listed so nobody re-checks it.

Nothing is committed or deployed. The files this audit changed are listed in
section C.

## 0. Method, and the main finding

**Static reachability.** A scratch tool follows every `preload`, `load`,
`extends`, `ext_resource`, `class_name`, `uid://` and `"res://..."` literal.
It treats format strings and directory prefixes as globs, so the result is
conservative. It also includes the `res://` paths that `native/src` opens. It
starts from the processes that actually run:

- **Live server:** `server/starbreak_server.tscn` (barsteak.service, room hosts,
  and the Mac/Windows singleplayer server), `server/web_bridge.tscn`
  (barsteak-bridge.service), and the 8 autoloads in `project.godot`.
- **Old Godot client:** `main.tscn`.
- **Tests:** every scene and script in `game/tools`.

| | `game/scripts` + `game/server` .gd reached |
|---|---|
| Live server (scenes + autoloads) | 213 of 234 |
| Live server, server scenes only (no autoloads) | 171 |
| Old Godot client (`main.tscn` + autoloads) | 212 of 216 scripts |

**The old Godot client is not dead code.** The original-client server runs the
old client's rooms, enemies, items and missions: `retail_game.gd` builds the
same `Room` scenes and walks their nodes to publish world objects
(`_capture_children` / `ServerGlue.capture_walk`). `main.tscn` is also the test
harness of about 116 tools, including `full_run_playable_verify`,
`sc_run_game_verify`, `world_native_verify` and `derelict_play_verify`.

So removing whole files buys little. The real redundancy is inside live files:
- presentation work (drawing, sound, decoding art) that runs on a headless
  server where nobody sees or hears it;
- packages and uploads that carry what that server never reads;
- per-feature copies of one mechanism.

## A. Dead weight from before the switch

### A1. Old-client-only UI scripts (PROPOSAL)

Sixteen scripts no live process reaches. Only `main.tscn` and its tools load
them (about 3,400 lines):

`main.gd`, `inventory_ui.gd` (661 lines), `settings_ui.gd` (663),
`map_overlay.gd` (332), `room_camera.gd` (279), `mission_complete.gd` (259),
`hud_status.gd`, `stat_bars.gd`, `dps_counter.gd`, `fps_counter.gd`,
`character_ui.gd`, `loading_screen.gd`, `pickup_indicators.gd`,
`texture_picker.gd`, `world_hud_info.gd`, `bitmap_text.gd`.

`scripts/title/*` (1,035 lines) is also old-client UI, but `room.gd` preloads
it, so it loads on the server too. It is never instanced there; unhooking it
means editing `room.gd`.

- **Why redundant:** the original client draws its own HUD, inventory,
  settings, map, title and camera.
- **Why not removed:** `main.tscn` instances them, and `main.tscn` is the test
  harness above. The Ironclad AI trainer (`research/training`, `game/tools/rl`)
  and `/bot` also run inside the old client.
- **Replacement:**
  1. A small server-side harness scene (Room + WorldHost + PlayerStats, no UI)
     that the ~116 tools load instead of `main.tscn`.
  2. Then retire the UI scripts and their UI-only tools, for example
     `hud_status_verify`, `item_comparison_verify`, `ui_capture_shot`,
     `map_live_probe`, `mission_complete_close_verify`,
     `native_camera_zoom_verify` and `stat_drag_probe`.
- **Risk:** the training stack and `/bot` need the old client. Decide first
  whether that stays.

### A2. Orphans no process or tool reaches (DONE 2026-11-17)

| File | Evidence |
|---|---|
| `game/scripts/view_notice.gd` (+ `.uid`) | The zoom notice. Its node left `main.tscn` long ago: `command_hud_verify` and `hud_health_probe` assert `Interface/ViewNotice` is absent. It is referenced only by docs and `research/scripts_commented`. `main.gd:195` still looks it up with `get_node_or_null` (harmless). |
| `game/assets/ui/{empty_slot_ring,inventory_search,home_crystal,slot_selector}.png` (+ `.import`) | Never referenced, by path or by name, since the first commit (2026-08-28). |
| `game/assets/eschaton/lodge-v1/`, `lodge-v2/`, `lodge-v3/` (4.4 MB, untracked) | Drafts by another AI tool. The shipped lodge is `assets/texture/eschaton_lodge.*` (ESCHATON_LODGE.md). The source art is kept in `output/eschaton-lodge`. Nothing read these drafts, but they reached the VM and every exported server `.pck`. |

**Done** (the user approved deleting old files): all 17 files moved to
`~/Documents/barsteak-redundancy-backup-2026-11-17/game/`, and the then-empty
`game/assets/eschaton/` removed.

**After the move:**
- server boot: READY, 0 script errors, 0 errors, no mention of the files
  (glue on and off);
- `command_hud_verify`: 20/20;
- the server package exports and tours clean (A3).

### A3. The singleplayer server package carries art and audio it never uses (DONE 2026-11-17)

Measured by parsing the `.pck` directory of a Mac server package exported
today from this checkout, with `build.sh`'s step 2, in a scratch folder:
**358.7 MB, 3,429 files.**

| | MB |
|---|---|
| `assets/texture`: 172 MB of atlas pages, the rest descriptors | 195.4 |
| `.godot/imported/*.png`: mostly the Derelict art, imported | 73.5 |
| `assets/music` | 47.4 |
| `runtime` (reference zips; needed) | 15.8 |
| `data/world` (needed) | 15.3 |
| `assets/sfx` (kept, see below) | 6.9 |

**Why the pages and music are never read:**
- Both launchers start this server with `--headless`
  (`research/tools/mac_installer/launch.sh:178`,
  `native/client/windows/barsteak_launch.cpp:309`), so `starbreak_host.gd`
  sets `BpbLibrary.art_free`.
- With `art_free`, `get_page`, `page_image` and `get_texture` return a 1x1
  stand-in (bpb_library.gd) without opening a page.
- `resolve_texture_dir` needs only a descriptor.
- Overrides are off when headless (`override_dir` is empty), so
  `repair_saved_overrides` reads nothing.
- No sound plays (B1), and server rooms never start music (`background`).

**Why sfx stays:** `WorldHost.sound_prefix` asks `ResourceLoader.exists` of
`res://assets/sfx/...` to decide which hit sounds to forward to the clients.

**The change:** both server presets already declare the custom feature
`barsteak_singleplayer_server` (mac_installer/build.sh,
windows/build_server.sh), so the export plugins key on it. No build script
changed.
- `game/addons/bundled_textures/bundled_texture_export.gd`: `SERVER_FEATURE` /
  `server_only()`; the server gets the bundled sets' descriptors and no pages
  (`bundled_files(pages)`).
- `game/addons/bundled_audio/bundled_audio_export.gd`: no music for the
  server.
- `research/tools/mac_installer/server_export_plugin/server_export.gd`: adds
  only the other `.bpb`/`.pb` descriptors, no pages. Its stale "not art_free"
  comment is corrected.

**Result:** the server `.pck` goes from **358.7 to 139.2 MB (-219.5 MB)** in
every server-carrying Mac and Windows update. The same plugins export the
Windows server, but it was not exported or VM-run here.

**Proof it still plays:** `research/tools/wire/server_package_tour.py` (new).
It starts the exported server as the launchers do (`--headless
--no-persistence`, one client, plus `--admins=*`). A synthetic client tours 13
rooms: eschaton, home, hive, and the boss rooms of sc, efb, eff, eub, est,
etl, egy, efc and evq, plus derelict_run. For each room it records the
CreateWorld object count, zone and sprite set.
- Baseline package and trimmed package: **all 13 rooms entered; sprite sets
  and zones identical in every room**.
- Object counts are identical, or differ by up to 3 from live mobs.
- 0 script errors, 0 missing-file lines.

**Further candidate, not done:** `.godot/imported/*.png` (73.5 MB) is mostly
Derelict source sheets imported as textures. Native Derelict code checks
`FileAccess::file_exists` of `res://assets/derelict/...png` and two
`manifest.json` files (fullrun_derelict.cpp:627-634,
fullrun_derelict_boss.inc:148) to choose the vids it sends. In an export the
raw PNG is not in the pack, so in a package those checks may already answer
differently than in the source project (INFERRED, not tested). Settle that
first, then filter `assets/derelict/*` for the server.

### A4. The embedded Windows Python (`game/runtime/python`, 16 MB) (PROPOSAL)

- **What uses it:** `reference_run_bridge.gd`, the Python fallback of
  `native_run_bridge.gd`. It runs only where `FullRunKernel.supports(map)` is
  false.
- **Every run that uses a bridge is native and complete:** `etl`, `evq`, `egy`,
  `est`, `derelict`, `efb`, `fb`, `eff`, `sc`, `esc` and `eub` (the
  `FULLRUN_REGISTER(..., true)` lines). `efc_run` is `GODOT_RUNS` and uses no
  worker (world_run_state.gd:83).
- **It cannot run on the live VM or on Macs:** `_interpreter()` is Windows
  only, or an editor with Homebrew Python. Yet deploy.sh uploads it to the VM,
  and `native/client/windows/build_server.sh` deliberately includes
  `runtime/*` in the Windows server package.
- **Keep** the `.py` files and the two zips. The zips are data that
  `fullrun_py.cpp` opens natively. The `.py` files are the oracle that
  `full_run_native_verify` (`--no-native`) compares against.
- **Replacement:** drop `runtime/python/` from the Windows server export and
  from the deploy upload.
- **Risk:** a Windows client whose library lacks `FullRunKernel` would lose
  full runs. Every shipped library has had it since 2026-11-05. This needs
  main's OK (Windows package, deploy.sh).

### A5. The old Godot browser game and its multiplayer server (PROPOSAL)

These are pre-switch, and the user turned the browser server off on
2026-11-09 ("turn off the multiplayer server for webs that exists rn",
deploy.sh). The itch.io page is now the BarSteak web installer
(`game/web/multiplayer.html`).

**Still in the tree:**
- `barsteak-web.service` and `scripts/net_headless.tscn`, which deploy.sh still
  uploads and restarts when enabled;
- the export pipeline: `addons/web_delivery`, `game/web/shell.html`,
  `title_boot.png`, `preview_server.py`, `Play.bat` / `Play.command`,
  `research/tools/serve_web.py`, `verify_web_upload.py`, the "Web" preset in
  `export_presets.cfg`;
- `scripts/web_host_link.gd` plus `game/net/web_host/cloudflared-windows-amd64.exe.gz`
  (18 MB), for the old client's `/hostweb`.

**Keep:** `game/web/multiplayer.html` and `game/web/barsteak-web-extension/`
(both live). Also `web_runtime.gd`: it is an autoload, and the live server
loads it.

**Risk:** this touches `project.godot` (editor plugin list), deploy.sh and
`export_presets.cfg`, which every session shares. Do it as one change after
main decides whether the old browser game is retired for good.

### A6. Uploads the VM never reads (PROPOSAL, low value)

deploy.sh rsyncs `game/` with only `bin/` foreign libraries, `artifacts/`,
`*.dmg` and screenshots excluded. The VM also receives:
- `runtime/python` (16 MB of Windows binaries);
- `net/web_host` (18 MB Windows binary);
- `tools/` (10 MB of tests);
- `builds/verification/` (54 test profiles that tests wrote under `game/`);
- `web/` beyond the extension;
- the lodge drafts.

rsync is incremental, so this costs a first upload and disk, not every deploy.

**Replacement:** add `--exclude '/runtime/python/' --exclude '/net/'
--exclude '/tools/' --exclude '/builds/'` to the game sync in deploy.sh
(main's OK).

### A7. Old Godot-client builds on disk (READY TO DELETE: one command for the user)

The user approved deleting them ("yes, u can delete old files", relayed by
the main session). A backup on the same disk would free nothing, so they are
to be deleted outright.

The delete itself was **blocked by Claude Code's permission check** in the
audit session, because the approval reached it through another session. They
are still on disk. From the project folder, the user can run:

    cd builds && rm -rf browser-share browser-share-20261103-hud browser-share-20261104 browser-share-20261106 browser-share-20261107 browser-share-20261107-keys-fix browser-share-20261107-hostfix browser-share-20261107-title-loading browser-share-20261109-accounts browser-share-20261109-nosbpe browser-share-20261109-rules browser-share-20261109-saves player-aura-qa texture-multi-qa texture-qa windows-host-startup-check-20261020 windows-host-path-fix-20261020 ui-map-update chat-capture-update texture-layout-fix texture-filename-fix chat-hp-update weapon-animation-fix

**Each folder was checked first.** Each:
- holds a Godot export of the old client (`index.pck` / `.wasm`, or a
  Windows `.exe` + `.pck`);
- is not referenced by `research/tools/oracle/deploy.sh`,
  `research/tools/client_update/*`, `research/tools/mac_installer/*`,
  `native/client/**` (the Windows release scripts and installer), `game/web`,
  `game/addons` or the launch `.command` files;
- is not a symlink target;
- was in use by no running process.

The only mention outside the docs is `research/migration/manifest.json`, the
2026-10-18 record of files moved between computers, which is not read by
anything.

**To delete** (23 folders, 12,430 MB, which frees about 12.1 GB):

| Folder | Last changed | MB |
|---|---|---|
| `builds/browser-share` | 2026-11-03 | 628 |
| `builds/browser-share-20261103-hud` | 2026-11-03 | 628 |
| `builds/browser-share-20261104` | 2026-11-05 | 679 |
| `builds/browser-share-20261106` | 2026-11-07 | 691 |
| `builds/browser-share-20261107` | 2026-11-07 | 691 |
| `builds/browser-share-20261107-keys-fix` | 2026-11-07 | 691 |
| `builds/browser-share-20261107-hostfix` | 2026-11-07 | 896 |
| `builds/browser-share-20261107-title-loading` | 2026-11-07 | 996 |
| `builds/browser-share-20261109-accounts` | 2026-11-09 | 898 |
| `builds/browser-share-20261109-nosbpe` | 2026-11-09 | 899 |
| `builds/browser-share-20261109-rules` | 2026-11-09 | 899 |
| `builds/browser-share-20261109-saves` | 2026-11-09 | 898 |
| `builds/player-aura-qa` | 2026-10-04 | 377 |
| `builds/texture-multi-qa` | 2026-10-04 | 377 |
| `builds/texture-qa` | 2026-10-03 | 166 |
| `builds/windows-host-startup-check-20261020` | 2026-10-20 | 368 |
| `builds/windows-host-path-fix-20261020` | 2026-10-20 | 368 |
| `builds/ui-map-update` | 2026-10-06 | 212 |
| `builds/chat-capture-update` | 2026-10-06 | 212 |
| `builds/texture-layout-fix` | 2026-10-06 | 212 |
| `builds/texture-filename-fix` | 2026-10-05 | 211 |
| `builds/chat-hp-update` | 2026-10-05 | 211 |
| `builds/weapon-animation-fix` | 2026-10-05 | 211 |

**Kept** (the main session's list, or not certain):
- `builds/oracle`, `client-addons`, `client-update`, `mac-installer`,
  `windows-client-releases`, `windows-derelict-stage`,
  `sbpe-map-recorders-windows`, `training`, `verification`;
- `starbreak-minimal-textures*` (v1-v11) and `minimal-textures-stock-source`,
  `minimal-textures-install-companion-check` (the minimal-texture folders);
- `starbreak-compat` (the user's Steam launch module and add-on link,
  `client-addons/superior_implants`).
- **Not certain, so skipped:**
  - `web-coexist-test` (3.3 GB): tests of the original web client's
    extension, not the old Godot client;
  - `browser-share-20261110-installer`, `browser-share-20261115-webbreak`:
    itch.io uploads of the current web installer page;
  - `BarSteak for Mac players` (316 MB, a player Mac package from
    2026-11-09);
  - `starbreak-web-client` (the local copy of starbreak.com's page that the
    web wire checks drive);
  - `windows-client` (8.4 GB, with fourteen older ~370 MB
    `BarSteak-Windows-*.zip` real-client packages);
  - `windows-update-status-stage` (4.3 GB, superseded per the client-updates
    note but still another session's).

### A8. `research/scripts_commented` has drifted from `game/scripts` (PROPOSAL)

Measured with `strip_comments._code`, read only: **12 of 69 in sync, 57
drifted**. Examples: `room.gd` by 1,052 changed lines, `admin_commands.gd` by
713, `item_database.gd` by 567, `player.gd` by 523.

`strip_comments.py --write` would overwrite those 57 live scripts with
two-month-old code. WHERE_THINGS_ARE.md documents the drift.

**Replacement:** make `--write` refuse files whose code has drifted (or remove
`--write`). Keep the commentary as history.

`emit_eschaton_capture.py` still imports `strip_source`, so keep the module.

### A9. Superior add-on `.m` form (READY: deploy.sh runs it)

`build_superior_base.py` builds and checks two forms on every deploy (`SETS`
`'d'` and `'m'`):
- deploy.sh ships only the `.d` pair (inject.js:1862 lists only those);
- the desktop builds ship `overlay.*`.

The `.m` output (`base.m.bpb` + `base.m0.3.png`) ships nowhere. Its only reader
is `late_addon_test.py` (as a "modded base.m" fixture). A "no room" failure in
that unused form would still block a deploy.

**Replacement:** build `.m` only when asked (for the test), or point the test
at its own fixture.

### A10. Rejected in part A

- **`game/server/starbreak_server.gd`** (the old `--script` entry): unreachable
  from the live scenes, but it is the entry of `research/tools/starbreak_server_verify.py`
  (the protocol-only test, 42/42 in every recent run). Keep it.
- **The `*_script` GDScript copies of native code** (`_object_rows_script`,
  `_capture_children_script`, the GDScript BPB reader, ...): the references
  `server_glue_verify` (86,315 checks) compares against, and the
  `BARSTEAK_GLUE_NATIVE=0` fallback. Intentional.
- **About 80 `ClassDB.class_exists("X")` guards** (ExtraShells x17, SkinShop x9,
  UcExchange x8, ...). They look like one cause ("an older native library"),
  and that cause is real in this workflow: sessions build scratch libraries,
  and `game/bin` lags the source until main replaces it. GDSCRIPT_TO_CPP.md
  relies on that ("the checkout ... boots with the current game/bin library
  (ports fall back)"). Collapse them only once `game/bin` is always rebuilt
  with the source.
- **`RetailPlayer` vs `RemotePlayer`:** the per-frame interpolation is already
  off (`retail_player.gd _process: pass`).
- **The old `Net` autoload's player-role nodes on the server**
  (`BrowserHostLink`, `IroncladCompanion`): idle, two cheap `_process` calls.
  Not worth a change beyond B1.
- **`dev/sbpe_bridge`:** reached through `chat_ui.gd`, editor-only by design
  (README).

## B. Fixes that share one root cause

### B1. A headless server running the old client's presentation (DONE for the measured gaps)

**Root cause:** the server runs the old client's scene code. Its presentation
layer runs on a process where nothing is seen or heard: drawing, decoding art,
decoding sound, numbers, decor animation.

**Fixed so far, one feature at a time, each MEASURED separately:**

| Fix | Date |
|---|---|
| `starbreak_host.gd` `art_free` (art decode stalls 0.2-0.7 s) | 2026-11-09 |
| `bpb_sprite.gd _draw` (~1,500 redraws/s) | 2026-11-11 |
| `damage_number.gd` (~14,500 ticks/s) | 2026-11-16 |
| `damage_number_layer.gd` | |
| `eschaton_decor.gd` clock | |
| `world_decor.gd` x2 | |

**The umbrella:** `BpbLibrary.art_free` is the one switch for "this process
presents nothing", set in one place (`starbreak_host.gd`). This audit closed
the two gaps it found:

1. **Sound.**
   - The live server keeps `Net.role == "player"`, because barsteak.service and
     the room hosts pass no `--barsteak-server`. So `Net.local_audio_muted`,
     the only mute `Audio._play_path` reads, was false.
   - Every old-client sound call on the server loaded and decoded its `.ogg`
     and kept it: chests, purchases at skin/UC stands, pickups, grenades,
     rockets, EGY ships, SC shots. MEASURED with the live entry scene: before,
     `role=player local_audio_muted=false played=true cached=1` (0.6 ms for
     `chest.ogg`).
   - Real clients hear sounds through `WorldHost.server_sound_sink`, which does
     not touch `Audio`.
   - **Fix:** `starbreak_host.gd` sets `Net.local_audio_muted = true` when
     headless, next to `art_free`. After: `local_audio_muted=true played=false
     cached=0`.
   - Server rooms are `background`, so room music never started there anyway.
2. **The Derelict's art.**
   - `WorldObject.DerelictArt` (and `GrayboxArt`, `ImageArt`) are draw-only
     nodes: nothing on the server reads them beyond `position` and `visible`.
     The capture walk reads `WorldObject` props and BpbSprite state.
   - `DerelictArt` redrew every frame (hover, scene, portal and bolt pieces),
     and its first `_draw` decoded the piece's PNG on the main thread.
     MEASURED headless: `_draw` still runs every frame (60 of 60), and 12
     pieces decoded 25.6 Mpx in 225 ms, kept as textures (about 100 MB).
   - The Derelict is live (its portal opened 2026-11-15).
   - **Fix:** in `world_object.gd`, the three classes return from `_draw`, and
     `DerelictArt` does not process, when `art_free`.
   - MEASURED (6 hover pieces, 30 frames): `art_free` decoded 0 textures; drawn
     (the Godot client), 6, unchanged.

**Rule for new code** (the reason this group kept growing): a node class that
only draws must return from `_draw` / skip `_process` when `art_free`. A global
switch is not possible: hiding a room hides its objects from the capture walk,
which reads `is_visible_in_tree()` (server_glue_walk.cpp:118, :200).

The remaining open `_draw`s on server-reachable scripts (35, mostly 2-15 lines,
only on `queue_redraw`) showed no cost. Re-measure with
`BARSTEAK_SCRIPT_PROFILE` if one shows up.

### B2. Room builds stop the main thread (PROPOSAL)

**Root cause:** each room build runs on the one main thread that steps every
other room. That includes the Godot scene, run generation, kernel
init/activate, and the first use of scripts and art.

**Members** (SERVER_FRAME_PERF "The stalls" and rounds 3-5, NET_SMOOTHNESS
§4.1/§7, SC_SERVER_LAG "Room builds"):
- `_hub_kept` (`BARSTEAK_CLOSE_HUBS`);
- `art_free`, and `world_decor` skipping `build_decor`;
- the prefetch worker and the SC-only `boss_alone` (generated_run.gd,
  `BARSTEAK_RUN_PREFETCH`), and `keep_runs` (`BARSTEAK_KEEP_RUNS`);
- `_prebuild_run` with `SC_PREBUILT_RUNS` (`BARSTEAK_SC_PREBUILD`), and the
  SC-only art warm-up (`BARSTEAK_HOST_WARM`);
- `course_early` / `generating_room` (fullrun_sc_boss.cpp, fullrun_actors.h);
- async `activate` on the kernel thread (`BARSTEAK_KERNEL_THREAD`);
- the native BPB reader.

**Umbrella:** one per-mission host policy table (exclusive, prebuild, warm set,
world Hz, boss prefetch). It replaces:
- room_hosts.gd `EXCLUSIVE`;
- `SC_PREBUILT_RUNS`;
- the SC-only warm-up and `boss_alone`;
- the `SC_RUNS` test in the world-Hz choice.

Add a boot warm-up that keeps no run. Today only the Cathedral avoids the
0.2-1.2 s first build on a shared host (live `egy_run@boss`: 1,210 ms).

**Not implemented:** these lines are in `retail_game.gd`, `room_hosts.gd`,
`native_run_bridge.gd` and `fullrun_*`, which the perf session is editing now.
Hand it to that session.

**Risk:** host memory (the `sc` art pack is +67 MB; a prebuilt Cathedral about
+270 MB).

**Coverage:** room_host_wire_check, room_host_rights_check, elite_key
`--room-hosts 2`, generated_run_verify, full_run_cache_verify,
full_run_native_verify.

**Related, for the perf session (read, not run):**
- `CATHEDRAL_WORLD_HZ` (20 Hz) is uncommitted.
- At 20 Hz, full_run.gd's `ticks` is 1, so `server_step_s` and its phase
  spread do nothing on SC hosts.
- SERVER_FRAME_PERF's "boss still steps every tick" is out of date.

### B3. One free-text capability report, parsed by every feature (PROPOSAL)

**Root cause:** report 136 (the client's capabilities: platform, words, add-on
clips) is stored raw (starbreak_server.cpp, `report 136`). Each feature
substring-tests it, re-splits it, or, where it cannot decide per client, falls
back to a switch for the whole deploy.

**Substring tests in `retail_game.gd`:**
- `_lists_negative` `contains("negative-rows=1")`;
- `_extra_hit_controls` `"extra-hits=1"`;
- `_finisher_module` `"finisher-leech=1"`;
- `_toaster_sound` `"toaster-sounds=1"`;
- `ExtraShells.old_toaster_client` (extra_shells.cpp), which infers an old
  client from the absence of two other words.

**Per-client offer loops,** each with its own `sent` ledger, its own
`get_stats()` scan, its own `phase == 3 and world == key` test, and different
re-send rules:
- `_offer_lodge`;
- `_offer_dispensers`;
- the Toaster screen;
- `_offer_derelict_art`;
- `_watch_drops`;
- the faction-portal loop being written now.

`ExtraShells.has_addon_clip` re-splits the string on every call.

**Switches for the whole deploy that stand in for a per-client answer:**
- `BARSTEAK_SUPERIOR_IMPLANT_ART` (retail_catalogue.gd);
- `BARSTEAK_DERELICT_TRAP_ART` (fullrun_derelict_boss.inc). It is 0 on the VM,
  so clients that can draw the sprites get plain strips too.

**Words sent and never read:**
- Windows sends `derelict-art=1` and `addon-state=` (barsteak_client.cpp); the
  server reads neither.
- Mac and web send no `derelict-art`.

**Umbrella:**
1. Parse report 136 once in `StarBreakServer` into a typed record (platform,
   version, words, clips), exposed as `client_has(id, word)` /
   `client_has_clip(id, clip)`.
2. One GDScript helper `_offer_once(tag, id, scope)` over a `_ready_viewers`
   list computed once per publication. It replaces the five loops.
3. Gate Derelict entry on a `derelict-art` word instead of the trap-art switch.

**Risk:** a wrong dedupe scope duplicates or misses loot. Superior art per
client needs a re-sent ItemDescription, which is unverified.

**Not implemented:**
- `retail_game.gd` is being edited by the perf and faction-portal sessions.
- The new words need client releases.

**Coverage:** chest_offer_verify; wire checks perf_chest, chest_uc,
key_reward, own_chest, eschaton_lodge, toaster_dispenser, derelict_portal,
web_derelict_art, old_client_toaster.

### B4. Client identity decided by socket address (bug FIXED; umbrella still a PROPOSAL)

**Root cause:** `StarBreakServer.get_address` returns the socket's host. That
is 127.0.0.1 for every web player (they come through the bridge) and empty on a
room host. The native side already has the browser's real address and account
from report 139, which it carries in the room-host hand-over, but it does not
expose them.

**Members:**
- retail_social.gd `_semi_keys`, `_admin_ip`, `_admin_account`, `/owner`,
  `is_owner`;
- retail_game.gd `_address_of`, `_client_buffer_ms`.

**The bug (FIXED 2026-11-17, at the main session's request):**
- `_client_buffer_ms` returned 40 ms for any loopback address, so every web
  player counted as a local client.
- The 40 ms floor belongs to the desktop modules on the same machine
  (barsteak_client.cpp:1742: `remote ? 150 : floor`).
- inject.js has no buffer rule, so the web client keeps the stock buffer.
- So the kill-latency estimate and the press window were about 110 ms short
  for web players.
- **Fix:** one line in `retail_game.gd _client_buffer_ms`. A session whose
  report 136 starts with `web ` (the web client's own report, relayed by the
  bridge and handed to room hosts with the session) gets 150 ms.
  Everything else keeps the address rule.
- **Verified** with a new wire check,
  `research/tools/wire/client_buffer_wire_check.py` (plus its in-process
  server, `client_buffer_probe.gd`). It runs the real bridge, a synthetic
  browser through it, and a synthetic desktop client on this machine:
  - before the fix: desktop 40, browser **40** (FAIL);
  - after: desktop 40, browser 150, PASS (glue on and off).

**Umbrella:** a native `get_identity(id)` (network, through-bridge, verified
account, local), used by all of the members.

**Coverage:** semi_admin, owner_chat, ip_limit, web_real_name,
room_host_rights.

### B5. Boss damage refusal: one rule instead of eight copies (DONE)

**Root cause:** the server credits a client's reported hit at once, but an
encounter may discard the damage.

**Before: eight copies of one rule.** Each had its own flag(s), its own
`status()["refusing"]` list (or meta), and the same 15-line reasoning comment:
- the six native encounters' `sync_boss_guard`: fullrun_sc_boss.cpp,
  fullrun_ice.cpp, fullrun_forest.cpp, fullrun_lab_hard.cpp,
  fullrun_jungle_boss.cpp, fullrun_dumb_boss.cpp;
- the two Godot missions' `_sync_boss_guard`: game/scripts/missions/dumb_boss.gd
  and jungle_boss.gd.

Every one had the same shape:
refusing = active and (not damageable or (spent and not advances)).

**The umbrella (implemented 2026-11-17, at the main session's request):**
- `native/src/fullrun_boss_guard.h` `BossGuard`, the one rule:
  - `spent(dealt, required)`: one tolerance for all, 1e-9. Two encounters had
    it already; the others compared exactly, on whole numbers, which it keeps.
  - `sync(active, damageable, spent, advances)`.
  - `list(ids)`: the `status()["refusing"]` array.
  - The reasoning and the HP-rise measurements, once.
- Each encounter keeps only WHEN its boss takes hits (its own state machine)
  and calls the rule. Ice has two guards (small and large forms).
- `game/scripts/missions/boss_guard.gd`: the GDScript twin, called by the two
  Godot missions.
- Unchanged, still the consumers: full_run.gd `_apply_refusing` and
  retail_game.gd `_refusing`.
- Kept as the safety net for refusals no encounter declares:
  retail_game.gd `_refused` (500 ms).

**Not done** (the bigger proposal): the kernel answering applied/refused per
hit. It would change the kernel's reply shape, which the recorded transcripts
check, for no behaviour gain over the declared lists.

**Verification:** section C, "B5 results".

### B6. Env-var switch families (PROPOSAL)

There are **95 distinct `BARSTEAK_*` variables** in game/ and native/.

**Native fast paths,** each with its own "check" syntax:
- `GLUE_NATIVE` (17 reads);
- `PUBLISH_NATIVE`;
- `FAST_DIFF` + `DIFF_CHECK`;
- `REPORT_FAST=check`;
- `KIT_CHECK`.

**Umbrella for these:** `BARSTEAK_NATIVE=on|off|check` plus a per-subsystem
override list and one mismatch tag.

**Oddities:**
- damage_number.gd's server drop is not a native port, yet it sits under
  `GLUE_NATIVE`.
- `BARSTEAK_LATENCY_TRACE` silently routes object rows through GDScript.

**Pacing:** `MAX_PHYSICS_STEPS`, `SC_STEP_MS`, `WORLD_HZ` /
`CATHEDRAL_WORLD_HZ`, `WORLD_HZ_ALL`, `PUBLISH_MS`, `PUBLISH_STAGGER`. Fold
these into B2's policy table.

At the least, keep one table of every switch with its default and its owner
doc.

### B7. Whole-character deep copies, one accessor at a time (PROPOSAL)

`get_character` returns `duplicate(true)` with the stash
(starbreak_server.cpp). The hot readers each got a one-off accessor:
`get_kit_types`, `get_shell_type`, `get_character_string`.

Many readers still copy the whole character to read one field, for example:
- retail_social.gd `_name`, on every permission check;
- retail_game.gd's `kick_bonus`, every 500 ms per player;
- many of retail_game.gd's 63 calls.

**Umbrella:** `get_character_value(id, path)` with no copy.

**Risk:** low. **Coverage:** `BARSTEAK_KIT_CHECK` under the relog_persist and
extra_shells wire checks.

It needs a native build, so it is left for the next native batch.

### B8. Server actions racing the client's kit report (PROPOSAL)

**Root cause:** the kit reaches the server only through MT128 reports (at most
every 100 ms, and dropped while loading).

**Members:**
- the press hold (`PRESS_PICKUP_WAIT`);
- `_remember_kit`;
- `_watch_drops`;
- reports held after `set_character` until MT131 (RELOG_PERSISTENCE cause 1);
- the Toaster old-client refusal;
- the perf-chest name wait.

**Umbrella:** one barrier. Before any action that re-sends the character, ask
for a report and defer until it arrives or times out.

**Confidence:** medium.

### B9. Merged-StatBoost split in three places (PROPOSAL, small)

- retail_character.gd `native_item` / `split_rolls` / `split_character_rolls`;
- starbreak_server.cpp ("Mirrors RetailCharacter.split_rolls"), and again at
  profile load.

**Umbrella:** split once natively when a record comes in, and call the bound
`StarBreakServer.split_rolls` from GDScript.

Not touched: the duplicate-modifiers session owns this code path right now.

### B10. Client side: one report, one version, one draw format (PROPOSAL; player downloads)

1. **Report identity drift:**
   - Mac sends `"mac built " __DATE__` (retail_menu.cpp), although
     `update_status.h` already reads VERSION and the serial.
   - Windows reads VERSION again.
   - The web sends no runtime number.
   - web_bridge.gd's fallback `CURRENT_RUNTIME := 17` trails inject.js's 19.
     It is used only when the served inject.js can't be read.
   - There are four separate "you must update" paths.
   - **Umbrella:** a shared `module_report.h` (`<platform> <version> serial=<n>
     <caps>`), `runtime=<n>` from the web, and one minimum-version table on the
     server.
2. **Derelict art as a private draw format:**
   - the `barsteak.derelict:<name>:<w>:<h>:<flip>` vids are drawn by three
     hand ports: Mac retail_menu.cpp, Windows barsteak_client.cpp (64 Mpx
     budget), web inject.js (96 Mpx budget);
   - the same hitbox tables are in all three;
   - a test exists only to keep two of them identical.
   - **Cheaper umbrella:** write each image's frames, columns and hitbox into
     `derelict_surfaces/addon.txt` and have all three read it.
   - **Full umbrella:** make the sheets real clips in a runtime texture set
     (late_addon.h already builds one).
3. **Mac and Windows modules copied by hand:**
   - about 110 shared function names between retail_menu.cpp (3,579 lines) and
     barsteak_client.cpp (3,633);
   - four compile-both checkers keep them in step.
   - **Umbrella:** extend the shared-header pattern (addon_overlay.h,
     late_addon.h, tier_range.h, update_status.h).
4. **Packaging drift:**
   - add-on staging is copied in mac_installer/build.sh, windows/build.sh and
     deploy.sh;
   - the Mac defaults `BARSTEAK_DERELICT_ART=0` with a stale "not shipped"
     comment, while Windows defaults to 1;
   - the server export presets are duplicated as heredocs, and their
     `include_filter` differs (`runtime/*`).
   - **Umbrella:** one staging script and one preset generator.
5. **The web cannot add a texture page:**
   - every web add-on must fit in stock `base.1`'s free space;
   - the Derelict portal is a second clip for the web;
   - `tutorial.ancient` was dropped to fit the hats;
   - the amendment merge exists in Python and in C++.
   - **Umbrella:** one more inject.js edit adds a page to base's entry in the
     built-in dataVersion. Serve the desktop overlay as is. The built-in form
     is unchecked.
6. **Windows "original textures"** (stock_snapshot.h, stock_textures.h,
   `prepare_stock_textures` in the DLL and the launcher):
   - off since 11-10 (`stock_textures=0`);
   - its purpose was reversed by the 11-13 request for the overlay on any pack.
   - The user asked for it originally, so ask before removing it.

All six touch release packages, deploy.sh or inject.js, so they need main's
OK and client releases.

### B11. Rejected in part B

- **Per-item duplicate-modifier fixes:** already data-driven (per-item limits
  in item_database.gd and r4_gear.gd). The shared encoding bug was fixed once
  (`item_boosts` / `godot_item`).
- **The HP object cap:** already one byte-budget guard (`HpObjectCap`) on every
  publication. `LIVE_POPULATION_CAP` and `REJOIN_LOOP_MS` serve other purposes.
- **`HIDDEN_HP_VIDS` / `HIDDEN_HP_DEATH_ZERO`:** per-boss live measurements,
  not one cause.
- **EFB procedural fixes and EFF transition fixes:** independent causes.
- **Edge culling:** client side, and three client copies are needed.
- **SC kernel micro-optimisations:** separate hotspots.
- **Shop handlers** (`_buy_from_shop`, `_buy_hat`, `_buy_skin`): one shape,
  different rules (`_buy_hat` has no `save_now`).
- **Merging the web and desktop add-on builders:** they already share
  `user_art`, `foreign_art` and `renumber_clip`. The real limit is B10.5.
- **`barsteak.tex:` / texture_layouts.h as clips:** it carries 17,410 partial
  regions that clips can't express.

## C. What this audit changed, and its verification

**Files changed** (no other file touched; nothing committed or deployed;
`game/bin` not replaced: the native change needs main's usual library build):

| File | Change |
|---|---|
| `game/server/starbreak_host.gd` | +7 lines: `Net.local_audio_muted = true` when headless, beside `art_free` (B1). The file also carries other sessions' uncommitted room-host hunks, unchanged. |
| `game/scripts/world/world_object.gd` | `DerelictArt._ready` (no per-frame redraw when `art_free`); `DerelictArt._draw`, `GrayboxArt._draw`, `ImageArt._draw` return when `art_free` (B1). The file also carries the Derelict session's uncommitted hunks, unchanged. |
| `game/server/retail_game.gd` | +7 lines in `_client_buffer_ms` only (B4). |
| `native/src/fullrun_boss_guard.h` | NEW: `BossGuard`, the one refusal rule (B5). |
| `native/src/fullrun_sc_boss.cpp`, `fullrun_ice.cpp`, `fullrun_forest.cpp`, `fullrun_lab_hard.cpp`, `fullrun_jungle_boss.cpp`, `fullrun_dumb_boss.cpp` | Each `sync_boss_guard` calls `BossGuard`; `status()["refusing"]` comes from `guard.list`; the copied comment is gone (B5). `fullrun_sc_boss.cpp` also carries another session's uncommitted hunks, unchanged. |
| `game/scripts/missions/boss_guard.gd` | NEW: the GDScript twin (B5). |
| `game/scripts/missions/dumb_boss.gd`, `jungle_boss.gd` | `_sync_boss_guard` calls it (B5). |
| `game/addons/bundled_textures/bundled_texture_export.gd`, `game/addons/bundled_audio/bundled_audio_export.gd`, `research/tools/mac_installer/server_export_plugin/server_export.gd` | No atlas pages and no music in the Singleplayer server export (A3). |
| `research/tools/wire/client_buffer_wire_check.py`, `client_buffer_probe.gd` | NEW: the B4 check. |
| `research/tools/wire/server_package_tour.py` | NEW: the A3 package tour and compare. |
| `research/docs/REDUNDANCY_AUDIT.md` | this report |

**Moved out** (A2, to `~/Documents/barsteak-redundancy-backup-2026-11-17/game/`):
- `game/scripts/view_notice.gd` (+ `.uid`);
- four `game/assets/ui/*.png` (+ `.import`);
- `game/assets/eschaton/lodge-v1..v3`.

**Not deleted:** the 23 `builds/` folders of A7. The permission check blocked
it; the user's one command is in A7.

**Verification** (macOS, Godot 4.7.1, the current `game/bin` library; each with
`BARSTEAK_GLUE_NATIVE=1` and `=0`):

- **Server boot** (`starbreak_server.tscn --port=0 --duration=8`): READY, 0
  script errors, 0 errors (glue on and off).
- **Live entry scene probe:** `role=player local_audio_muted=true played=false
  cached=0 art_free=true`.
- **Derelict object probe:** `art_free` decoded 0 textures; drawn decoded 6.
- **Verify scenes and wire checks:** see "Results" below.

### Results

All checks passed, each run with `BARSTEAK_GLUE_NATIVE=1` and `=0`.

**Shared tree, `game/bin` library** (2026-11-16; it has no ServerGlue, so
"glue on" runs the GDScript fallback there):

| Check | Result |
|---|---|
| `derelict_decor_verify` | 11/11 |
| `derelict_mid_coop_verify` | 8/8 |
| `derelict_play_verify` | 138/138 |
| `world_native_verify` | 17/17 |
| `sc_hit_sound_verify` | 16 checks, 0 failures |
| `chest_verify` | 31/31 |
| `audio_verify` | 38/38 |
| wire `egy_crash_sound_wire_check` (egy_run@boss) | PASS |
| wire `chest_ec_wire_check` | PASS |
| wire `derelict_mid_wire_check` | PASS |
| wire `derelict_portal_wire_check` | PASS |

`server_glue_verify` stops at once on this library ("this library has no
ServerGlue"), with or without these changes. That is why the overlay below
exists.

**Overlay project with a ServerGlue library** (the perf session's macOS debug
build `stage_k`, 2026-11-17 13:36, copied into a scratch `bin/`; every other
path linked to the shared tree; the overlay is removed):

| Check | Result |
|---|---|
| Boot | READY, 0 script errors, 0 errors |
| Audio probe | `local_audio_muted=true played=false` |
| `server_glue_verify` | PASS 86,316/86,316 |
| `derelict_mid_coop_verify` | 8/8 |
| `derelict_play_verify` | 138/138 |
| `world_native_verify` | 17/17 |

**Not run:**
- the Linux build and the VM;
- a real StarBreak client (none was launched; wire checks use the protocol
  codec);
- the Windows server package.

Both changes are GDScript-only and run on every platform.

### B4, B5 and A3 results (2026-11-17, second round)

The library was built from this checkout with B5, in a scratch copy of
`native/` (macOS debug). The checks ran on an overlay project with that
library; the overlay is removed. Glue on and off unless noted.

- **Boot:** READY, 0 script errors, 0 errors.
- **B5 refusal lists, A/B** (scratch replay of every stored full-run transcript
  through `FullRunKernel`, recording each reply's `status.refusing`; the old
  side is the pre-change library `stage_k`): **identical in all 381,068
  replies**.
  - The transcripts exercise the Dumbacon (eub_run_combat: 14,728 refusing
    replies) and the Jungle (est_run: 9,648).
  - The other four guards have no live HP in a replay, so live wire checks
    cover them (below).
- **`full_run_native_verify`:** 7 ported, 0 failing; every transcript
  identical (eub's dumb_boss departs by design, as before).
- **`full_run_playable_verify`, per map:** sc_run 858/858, efb_run 438/438,
  eff_run 358/358, eub_run 386/386, est_run 546/546, etl_run 771/771.
  - The all-maps run stops at `derelict_run`: the verify's expected-tile-pack
    table (full_run_playable_verify.gd:96) has no entry for it. That is
    unrelated to this audit.
- **Run verify scenes:** `efb/eff/est/etl/eub_run_game_verify` 22/22 each;
  `boss_hp_publish_verify` 10/10; `state_credit_verify` 76/76.
- **`server_glue_verify`:** 86,316/86,316.
  - One glue-off run under heavy machine load showed 8 wall-clock ms
    differences in the EGY credit loop (not a B5 encounter); two reruns
    passed.
- **Boss kills** (`boss_hp_wire_check`, 2 synthetic players, 300 s):
  - efb_run and etl_run bosses fall.
  - eff_run and sc_run bosses do not fall within 300 s, and neither did they
    on the pre-change library (the same check, same overlay GDScript).
  - Those fights are timer-gated and outlast the limit. This is not a change.
- **B4:** `client_buffer_wire_check` PASS (desktop 40, browser 150).
- **A3:** the package tour, above.

## D. Waiting on the main session

1. **A7:** 23 old Godot-client build folders (12.4 GB). The user approved
   deleting them; the permission check blocked the delete from this session.
   The user's one command is in A7.
2. **A4 / A5 / A6 / A9:** deploy.sh and project changes. Retire the old
   browser game, exclude what the VM never reads, and build the Superior `.m`
   form only for its test.
3. **A3 follow-up:**
   - the Derelict's imported textures (73.5 MB), which need a check of the
     native `file_exists` art choice first;
   - a Windows server export plus VM run of the trimmed package.
4. **B3 / B10:** client releases needed; proposals only.
5. **B2:** handed to the perf session.
6. **A native library build** for B5 (`native/src`; `game/bin` is not
   replaced here).
