# Resume here

## EGY spawns: a spawn's start, kill bursts; Godot runs headless, 2026-10-20

- USER asked: the spawn cap (`ENTITY_CAP` 142, alive scavengers without rovers
  and drones; most fights throttle well before it by the bays' sleep, onset
  28..42 alive), whether spawn amounts are random (no: one enemy a spawn, the
  opening wave always 15; the timers, variants and sleeps are), how a mass
  kill affected spawns (`egy_sh_kill_bursts.py`: the 21:45 fight's 100 kills
  were the crash; mid-fight bursts change nothing but sleeping bays' wakes;
  rare quick repeats after a bay's own deaths are not modelled), and
  USER-REPORTED "many enemies spawn at the same time" at a fight's start: the
  batches match the recordings, the missing piece was each spawn's start --
  out on its ledge or 25 px above, the air pose, then a measured stand
  (`egy_sh_spawn_start.py`; `EgyEnemy.SPAWN_STAND`, `from_bay`,
  `EgyArena.SPAWN_ON_LEDGE`). EGY_SHIP_NOTES.md 9e, 9f.
- Godot 4.7.1 now downloads and runs headless in the cloud session (github
  releases; import with `--headless --path game --import`). Passing:
  `egy_spawn_start_probe`, `egy_fight_checks_probe` (egy_verify's fight
  sections, 110 -- the mechs' crouch-and-dash checks at last), the bay sleep
  and entity cap probes (the cap check now allows a rover filling the gap).
  `egy_verify` itself stops in its portal section since the per-portal mission
  instances (7a72441a): it no longer finds the fight. Fixed on the way:
  `EgyArena.is_normal` crashed on a host without `normal` (bool(null)), the
  drone checks' stand-in lacked `target_feet(from)`, and the prompt check read
  the old inventory UI's `_prompt_at`.
- NEXT (USER's idea, not built): replay a recorded fight's kills into the
  game's bays (by bay and time, many seeds -- `EgyFight.initial_seed` now
  makes runs reproducible) and compare the spawns with the recording's.

## Tailscale built into the game, 2026-10-12

USER: "would it be possible to put the tailscale stuff in the client itself? so
that the players dont have to use a seperate exe" / "option 1." (Tailscale
inside the game, rather than a launcher or a relay server).
- `research/bstnet` (Go, Tailscale's `tsnet` v1.104.1): a helper that joins the
  owner's tailnet as an ephemeral node tagged `tag:barsteak`. Host mode is
  `bs-<name>` and relays the tailnet's game port to the local ENet server, with
  one local socket per remote player. Join mode finds `bs-<name>` and opens a
  local UDP port. It reports JSON lines on stdout, and stdin `quit`/EOF logs it
  out. README there: tailnet policy, key, builds.
- Packed into the game as `game/net/bstnet_<platform>.res` (`BstnetBinary`
  resources, `research/tools/pack_bstnet.gd`). Windows amd64 and macOS
  arm64/amd64; the export presets drop the other platform's helper, and Web
  drops `net/*`.
- `game/scripts/tailnet.gd` (TailnetLink, child of Net): unpacks to
  `user://bin`, runs the helper with the key in its environment, and polls the
  pipe in `_process`. The key comes from `game/net/tailscale_key.gd` (git
  ignores it), with `user://tailscale_key.txt` or `BARSTEAK_TAILSCALE_KEY`
  overriding it.
- `Net.host` starts the host link when a key is present.
  `Net.join_target` (`/join`, `--join=`) sends an address straight to `join`,
  and a bare name through the link. Without a key, a name is refused with a
  message. `leave` stops the link.
- Checked: `net_verify` host 55/55, client 45/45. The helper was run from the
  game with no key and with a fake key: it unpacks and starts, Tailscale's
  error comes back to chat, and no process is left behind. Not yet run against
  a real tailnet (needs the owner's key).

## Multiplayer: private Homes and independent items, 2026-10-11

USER: "Each person's home is their own, everyone's stashes are their own, and
items are independent of each other. If someone drops smoething, other players
cant see it or pick it up." / "Eschaton is where they meet. It's like teh main
area." / "For issues that arise from multiplayer just ask me how they should be
handled." Asked, and answered: the host cannot go Home while anyone else is in
its mission; a mission portal is refused while the host is in their Home; nobody
joins a mission under way (they wait in Eschaton); every joiner appears in
Eschaton.
- `Net.PRIVATE_MAPS` (`home`). A trip into or out of a Home is personal
  (`Net.is_personal_trip`, `Room.travel_to`): never sent to the host, never
  broadcast, and a party trip (`_s2c_travel`) leaves a player in their Home.
  `RemotePlayer.is_active` is false in a Home, so two players at Home never see
  each other. A client builds its own Home (`world_is_remote` is false there),
  and the host sends no world from its Home (`_send_world`).
- Travel arbitration in `Net._c2s_travel`: with the host in the same shared
  room the party goes, as before; otherwise refused with a chat message
  (`_s2c_notice`). The host's going Home clears the others' copies of its room
  (`_s2c_host_home`); `Net.refuse_home_trip` blocks the host while anyone is in
  its mission (`Room.travel_to`, `Main.return_home`). `_s2c_welcome` always
  rebuilds Eschaton.
- Shared ground items are gone: `Player.spawn_ground_item` is local in a game
  too, GroundItem lost `net_id` / `net_pending` / the claim path, and Net lost
  its whole ground-item section. `PROTOCOL_VERSION` 2.
- Unchanged and already per player: stash, inventory, save, the Home shell
  bays (a new player is Wildfire with Duskwing and Ironclad stored), Sparks.
  Fabricator has no gameplay, so it is not given out.
- USER-STATED (asked): "The dummy for everyone is the same, but the damage
  number on the dummy is unique to each player." Every machine spawns its own
  copy of Eschaton's dummy (no longer a host-only world object, out of
  `Net.WORLD_GROUPS`), so it is there whoever else is or is not in Eschaton.
  `TrainingDummy.take_damage` calls `Net.send_dummy_hit`; every other copy in
  that room plays `play_remote_hit` (the flinch and flash, no figure, no DPS).
- `net_verify` (both copies, kept identical): host 55/55, client 45/45 on
  Windows, Godot 4.7. New checks cover the drop nobody else sees, the shared
  dummy's flinch with per-player numbers, two Homes, the party trip that leaves
  a Home alone, the mid-mission refusal, the refusal while the host is Home,
  the host blocked from Home in the Graveyard, and a re-join landing in
  Eschaton. Also passing: travel 62/62, shell storage 81/81, persistence 54/54,
  pickup/equip 26/26, ground focus 12/12, item comparison 29/29, items 344/344,
  Duskwing 170/170, Ironclad 260/260, Hive 105/105, Hive boss 328/328, Soidal
  16/16, view controls 37/37, Ironclad inventory drop 13/13, skein 449/449,
  warp 172/172, captured Blast 0 failures.
- NOT from this change, both failing identically on the committed code:
  `egy_verify` 166/187 (its `DroneHost` stub's `target_feet()` takes no
  argument and `EgyDrone._view` passes one, 990 script errors; `_room_checks`
  reads a gone `inventory_ui._prompt_at`) and `eschaton_capture_verify` 80/81
  ("the ground lights (z -5) draw in front of him").
- `game/README.md` has a Multiplayer section: commands, rules, and the
  two-copies-on-one-machine launch (`--no-persistence` on the second, so it
  keeps its own save).
- Edited in both trees: ground_item, main, player, room (`player` and `room`
  already drifted elsewhere; the touched functions match). Game-only: net,
  remote_player.
- Builds made before this change cannot join or host with it
  (PROTOCOL_VERSION 2): re-export before sharing. No Godot export templates are
  installed on the Windows machine this was done on.

## EGY mechs crouch and dash once hurt, 2026-10-09

- USER-REPORTED: "the mechs ... never do their crouched dash mode". Measured
  on all 293 recorded mechs (`research/tools/egy_analysis/egy_ai_mech_dash.py`;
  EGY_LIZARD_NOTES.md 20, EGY_LIZARD_BEHAVIOUR.md 8.1 and fix-log row 33):
  a mech's first hurt turns it, for good, to a cycle -- the crouch (clip 55)
  where it stands, the dash 1.426 s after it began (the run pose, 115.2 px/s
  left / 113.3 right, the way it faces), a stop a tick after the 275 ms-late
  target is under 8 px ahead, a walk, the crouch again 1.62 s after the stop;
  at a platform's end it turns round and crouches. The old "1.42 s stand"
  was that crouch. Never hurt, a mech walks on and stands only to attack.
  Hurt in an attack, it crouches as the attack ends (drill clip + 0.55 s,
  flames + 0.07 s).
- `EgyEnemy._mech` / `_turn` / `_mech_cycle` / `_crouch` / `_mech_dash`;
  constants `MECH_CROUCH_*`, `MECH_DASH_*`, `MECH_HURT_REACT`,
  `MECH_TURN_AFTER`. `egy_verify` `_mech_dash_checks` (15) and the opening
  replay are NOT run yet (no Godot in the cloud session): run them first.
- Open: when an unhurt eloader stands to flame (handbook 11.9).

## Item comparison and live world map, 2026-10-06

- User supplied original inventory/ground screenshots and asked for the missing
  comparison panel. Inventory and stash now show EQUIPPED directly left of
  SELECTED for an equippable item whose matching slot is occupied. Selecting
  equipment, Keys, an empty cell, or another shell's item creates no comparison.
  The existing native atlas chrome and text styles are reused; no extra capture
  plugin was needed. Exact source: `InventoryOverlay::updateItemWindow`,
  `EquipSlotSprite::getComparisonToolTip`, `ItemInteractElement::createEquipped`,
  and `ToolTip::ToolTip` in `mvmmoclient.exe.c`.
- Native tooltip element width is 228 client pixels (0xe4), replacing inferred
  236. Ground placement follows `HUD::placeInteractElements`: SELECTED nearest
  the loot, EQUIPPED farther away, sides based on facing and available room,
  tops aligned and selected panel ending at the loot's base. The screen top
  clamps it. Gear changes, facing and camera movement redraw the focused item.
- User then requested all enemies/platforms on the map, moving in real time,
  with red enemies and gray platforms. MapOverlay now reads current collision
  shapes/global transforms each open frame. Includes Home's polygon staircase,
  SC solid/one-way ledges and fragments, EGY ship ledges and generator targets.
  Current timed vulnerability boxes from displayed BPB animation states take
  priority over standing colliders, so crouches/pose changes resize the marker;
  offsets, rig transforms and facing apply. Colliders remain the fallback when
  that pose has no authored VUL box. Duplicated group memberships are deduplicated; dead/queued/old-room nodes
  disappear. Walls stay green and the player yellow. Geometry clips to bounds.
- `item_comparison_verify`: 29/29 headless, 37/37 with rendering; verifies the
  actual shipped cyan/plain header patterns, correct item/slot, swap refresh,
  exclusions, actions, facing and screen edges. `map_world_verify`: 54/54
  headless, 60/60 rendered across all six rooms, including real SC platform
  simulation, ship-parent transforms, spawn/death/travel, red/gray pixels, resized colliders and the real gunner
  crouch/standing/facing boxes.
  Existing inventory navigation 12/12, pickup/equip 26/26, ground focus 12/12,
  map liveness 10/10 and SC room/travel 25/25 pass. Tooltip modifiers 22/22
  after syncing the two-line older runtime test with its already-correct
  research copy (Armor Piercing; no gameplay change).
- Updated Windows EXE: ignored `builds/ui-map-update/bs2.exe`. This supersedes the chat-capture delivery build
  and includes the prior texture/chat/HP fixes. Both new suites also pass against a Windows-preset PCK with a stock Mac
  release runner (37/37 and 60/60). Actual Windows EXE untested on this Mac.
  UI/map preview PNGs are beside it.
- Only four commented scripts were stripped for this pass: inventory_ui,
  ground_item, ui_skin and map_overlay. The commented Room copy has existing
  drift from current runnable SCFight code; left both Room files untouched.
  Preserve other ongoing GY capture-plugin edits in this shared checkout.

## The regular Graveyard: a capture plugin for the soloer, 2026-10-06

USER: "the next task is to recreate the gy boss in starbreak. It functions
very similar to egy, just with fewer lizard types, less damage, lizards and
generators have less health, and less turrets (1 2 2 to 3 6 6). Also turrets
dont have seeking. The textures are also a little different Create a plugin to
capture all of this. I'll give you the data, and you'll recreate gy. The gy
portal is next to the home portal, where my player is standing. The plugin
should be used by the soloer."
- `research/tools/sbpe/gy_capture.py` 1.0.0, installed identical and enabled
  (`[plugin_gy_capture]`) in `~/Downloads/sbpe-windows-1.7.0`. Doc:
  [GY_CAPTURE.md](GY_CAPTURE.md) (rows, what to play, options). Output
  `gy_logs/gy_<boss|preboss>_<stamp>.jsonl.gz` + `.summary.txt` + `.pages.json`.
- The regular and the Elite Graveyard are the same rooms; the world's gdv
  tells them apart (DECOMPILED `enum GDV`: NORMAL 0, HARD 1; every recorded
  Elite room 1, the six regular ones 0). `gy_capture` records gdv 0;
  `egy_ai_capture` 1.2.0 now records gdv 1 only (it had taken the regular
  rooms too). Harness: `egy_ai_world.SoloRoom(..., gdv=1)`.
- Beyond the Elite capture's streams: the Dropship's parts watched from their
  first frame (panel/generator/ledge/turret states with exact times -- the
  Elite capture never had them) and laid out on the ship (`layout`); the look
  (`decor` recipe with gdv, `uniform` backdrop + fills, `tilemap`,
  `graphics`, 6 single-frame `draws` + one after the crash, each with its own
  drawing time); the Eschaton portal it was entered from (`lobby`).
- Already known from the six regular preboss rooms: same vids, half the
  health, 10 less damage (table in GY_CAPTURE.md). The boss decoration
  `hulk3` has one gdv-1-only entry, the 0xE62B59F1 MOD fill at z 82 -- the
  Elite backdrop's blue tint -- so the regular room should be untinted.
- The 2026-09-18 Eschaton capture has the Graveyard portal (`hulkportal`,
  id 154436) at (756.5, 1552) with 138.8 s and 35 uses left: mission portals
  come and go. USER-STATED placement: next to the Home portal, where their
  character stood in the screenshot.
- Tests: `harness/gy_capture_test.py` 74/74, `egy_ai_capture_test.py` 77/77
  (venv with cffi + pillow; /tmp/egy-env had lost cffi). Both parse as
  Python 3.6.
- Next: the user records GY and sends `gy_logs/`; then build GY from the EGY
  engine with the measured numbers.

## Native chat capture implementation, 2026-10-06

- User supplied `~/Desktop/chat_20261006_112723_812/`; archived unchanged under
  `research/docs/references/`, plus generated replay PNGs and recovered timeline.
  Actual frame count 83, three entries, ~22 s; friend/player types only. The summary
  snapshot says 82 and the still-recording gzip lacks its trailer. 160 complete
  records recover without inventing the tail. See `CHAT_CAPTURE.md` for limits.
- `build_chat_assets.py` generates native TenbyFive14/outline2 coverage layers
  and hinted advance/bearing metrics from the supplied glyphs + shipped TTF.
  Native SDL_ttf ORs coverage before SDL's truncating blend; ordinary outlined
  glyph alpha compositing creates seams.13 observed text textures reconstruct
  byte-for-byte. `NativeChatFont` caches 512 composed textures; uncaptured Unicode
  retains a clipped TTF fallback rather than substituting ASCII or dropping text.
- `ChatUI` now matches 340×24/max 160, square white borders, alpha 168 fill,
  250/250ms caret, horizontal draft clipping, separate username/white colon/body,
  4px padding/gaps, 17px line spacing, body-indent wrapping, and ten-ENTRY pages
  with 30s live expiry. Closed native input detaches. Existing 200-entry retained
  history, local/admin commands and user-required click-away draft preservation
  remain. `add_client_entry` applies native self/raw/filtered selection and name
  relationship colors; only captured friend/player body styles are asserted.
- Enemy HP now uses BOTH exact captured HemiHeadBold16 sheets, widths/positions,
  spacing 2, height 21 and truncating screen positions. `/numbers`, armor, fixed
  pixel size at world zoom/stretch, counters/timers and damage numbers remain.
- Verification: native capture 303/303, admin 131/131, focus 17/17, rendered HP 21/21.
  All 83 native same-frame layout matches; native draw calls replayed with original
  textures onto a neutral backdrop agree at every pixel within 2 byte levels.
  Textures/glyphs/digit sheets are byte-identical. Original world-backed screen
  crops are not treated as isolated overlays. Capture misses wrapping/expiry/
  paging demonstrations; source defines those mechanics and independent tests
  cover them. Unobserved message types and Unicode pixels are not claimed exact.
- Exported Windows-preset pack passes 303/303 with the stock Mac release runner,
  with no script errors. Source/runtime parity passes 4/4; whitespace check clean.
- Updated encrypted Windows build: `builds/chat-capture-update/bs2.exe`
  (222,593,928 bytes); export succeeds.
  Actual Windows runtime cannot be exercised on this Mac. Use the new Chat capture
  section of `CHAT_CAPTURE.md`; October5 sections below are historical.

## EGY texture packing fix and saved-swap repair, 2026-10-06

- User's Windows screenshot shows COMPLETE/GRAVEYARD and platform fragments
  repeating as the EGY backdrop, only after swapping; Reset Textures fixes it.
  Reproduced with a downloaded Hulk page renamed `hulk.m0.0.png`: the old
  importer passes dimensions but fails both atlas-region and rendered-background
  assertions. This is a **layout mismatch**, not a Windows-only drawing failure.
- Correction to the previous pass: original/hash and mip page names are NOT
  interchangeable. Hulk's downloaded descriptor has 3 pages; its mip descriptor
  has 4 and different sprite IDs/rectangles. `wall1`: original sprite2/page0 at
  (0,441,800,400), mip sprite36/page0 at (1232,520,800,400). The hashed PNG's
  mip rectangle contains exactly the completion/platform art in the screenshot.
- `build_texture_layouts.py` derives complete, consistent sprite bijections for
  all 7 BUNDLED_SETS from paired BPB aliases, palette IDs, frame parts and variant
  entries. All 7,397 sprites map; dimensions/offsets and other animation data
  agree. Stock pixel agreement is 99.9589–100%; mip generation cleans a few
  stray edge/transparent pixels. Do not claim byte-identical stock RGBA everywhere.
- Generated `game/assets/texture_layouts.json` (300,905 bytes) contains mappings,
  descriptor SHA256 and small stock fingerprints. Bundled Textures explicitly
  includes it in all exports. Runtime `TextureAtlasImporter` requires matching
  descriptor hashes; missing/stale metadata and unknown original versions fail
  safely. Rebuild metadata if bundled descriptors or sets change.
- Original pages are composed into existing mip pages before the existing
  transactional save. All sprite pixels copy exactly; source pages can affect
  several mip pages. Later source-page imports preserve prior edits; cached
  texture objects/RIDs, live BPB references and authored draw geometry remain.
- Original names retain their layout identity instead of collapsing to mip
  numbers. Download suffixes/case variations work. Recognizable original PNGs
  renamed to mip names are identified by at least 3 independent stock patch
  hashes with a 2-match margin; fully changed images need truthful filenames.
  Mislabeled mip stock, wrong pages, duplicate sheet identities, invalid PNGs,
  dimensions and mixed original/mip layouts within one set/batch reject safely.
- Startup repairs identifiable legacy wrong-layout saves BEFORE library_ready.
  Conversion ignores those corrupt seed pages, preserves valid other edits and
  uses atomic writes. Failed/ambiguous repair retains disk data and uses originals
  for the flagged pages. Reset clears all conversion/migration outputs.
- `texture_layout_verify`: old code fails 2/7 background checks. Updated code
  passes 7,471/7,471 with the native Mac renderer and in the exported Windows-
  preset pack on the stock Mac release runner: every nonempty mapped sprite,
  real EGY pixels, custom background edits, partial/multiple imports, native
  picker, failure preservation, metadata guard and legacy conversion.
  Independent release launches pass legacy write 1/1, startup migration 3/3.
  Existing texture suite: 138/138; EGY gameplay suite: 306/306.
  Source/runtime parity (3 changed scripts) and
  CRLF-aware whitespace check pass. Actual Windows runtime remains untested.
- Updated production Windows build: `builds/texture-layout-fix/bs2.exe`; exported
  with the existing encrypted template/preset. Earlier filename-only builds
  still have the layout bug. No new production Web/browser QA was run here.

## Texture filename compatibility in exports, 2026-10-05

**The original/hash-to-mip page-number mapping below was incorrect. The
2026-10-06 conversion above supersedes it; filename-only tests did not validate
sprite packing.**

- User reported the filename error in a Windows export and said the PNG was
  one of the Hulk sheets; the exact failing filename was not supplied. The
  old picker rejected original StarBreak hashed names and download/copy suffixes.
  Regression probes reproduced those failures (25 before the fix).
- `BpbLibrary.resolve_texture_filename` accepts canonical full-size names,
  original `<set>.<page>.<22-character hash>.png` names, case variations and
  common download names: `(1)`, numbered Mac copies, ` - Copy (2)`, `Copy of`
  and doubled `.png` extensions. Windows separators are normalized. Page
  identity always comes from the name; equal image dimensions never choose it.
- Native and browser pickers store canonical keys before the shared importer.
  Duplicate aliases for one page reject the whole batch. Original dimension,
  PNG decode, size limits, staged-save rollback, persistence and reset checks
  remain intact. Errors now include the rejected filename; success names the
  sheet actually replaced.
- Catalog pages come from bundled BPB page counts via exact descriptor paths,
  so release PNG directory listings are not required. Unknown pages, unused
  sets and lower-resolution mips remain excluded.
- `texture_verify`: 144/144 in the exported Windows-preset pack on the stock
  macOS release runner; 148/148 with the Mac renderer and the supplied Desktop
  `hulk.m0.1.png`. Independent write/read/reset launches pass 2/4/2 checks.
  Source/runtime code parity and CRLF-aware whitespace checks pass.
- Updated encrypted Windows export: `builds/texture-filename-fix/bs2.exe`
  (221,954,024 bytes), exported successfully with the user's existing preset.
  The actual Windows runtime is untested here. No new Web browser capture was
  run; the browser path uses the same resolver and shared batch importer.

## Original chat capture and enemy HP styling, 2026-10-05

- User requested a plugin to capture original chat visuals/function before
  recreating it. `research/tools/sbpe/chat_capture.py` is self-contained,
  copied identically into the supplied `sbpe-windows-1.7.0/plugins/` and
  enabled in both configs. It records native state, new messages, raw/filtered
  bodies, input cursor/offset/max/focus, native Label/TextTexture metrics,
  draw order, immutable RGBA textures and framebuffer crops, glyph pixels,
  and native `advanced_hp` number dictionaries. Ctrl+Shift+F11 closes/resumes.
- Source confirms 340×24 input, size14 TenbyFive/outline2, max160, 250/250ms
  caret, square borders/background0xa8, ten-entry pages and 30s live expiry.
  Body color/size switch tables are absent from the decompile; glyph pixels
  and wrapped metrics need actual Windows capture. **Godot chat has not yet
  been rebuilt**; preserve custom admin/local commands when it is.
- `CHAT_CAPTURE.md` has the two-minute capture checklist. Output is
  `<sbpe>/chat_captures/chat_<timestamp>_<pid>/`; user should send the whole
  session folder. It includes messages and typed drafts; no account IDs or
  clipboard. Other recorder hooks are respected, skipped frames counted.
- SBPE Manager/native-CFFI/software-GL harness passes 40/40, including Unicode,
  burst entries, mutable texture handles, glyph cleanup, HP dictionary
  extraction, GL binding restoration and resource cleanup. Real Windows
  capture remains untested on this Mac.
- User clarified that "numbers on enemies" means **HP**, not floating damage.
  Shared `EnemyHealthNumbers` uses `advanced_hp.py`/NumberDict + supplied config:
  HemiHeadBold16 screen pixels, pale yellow/blue, abs(negative), hide HP±1,
  HP above collision-box centre, armor below, fixed size at zoom/stretch.
  Applied to EGY readouts, SC squid/head and Hive; stage counters/timers and
  `/numbers` retained. Test: 21/21 rendered checks; chat/admin 131/131, Hive
  328/328, EGY 304/304. Windows export: `builds/chat-hp-update/bs2.exe`;
  export succeeds, Windows runtime untested on this Mac.
- Glyph fallback is the captured native18 digit sheet scaled to16. Exact native
  size16 pixels are exported by the recorder in `health_numbers.json`; import
  them after the user's capture. Do not claim pixel-perfect health rasterization.
- Existing unrelated SCBoss/HiveBoss source/runtime drift is retained; do not
  blindly re-strip those files. New shared helper has code parity.


## /nohit; clipping out of generators; napalm; plinks; the drop squat; when eloaders flame, 2026-10-05

USER: "/nohit ... if u get hit once it kills you, or resets in the case of
rapid mode"; a shell inside a generator as it opens should "clip inside of
it" and not be teleported out; the arrows' flames "clip through the wall ...
and don't spread out" ("they dont stick to walls they just hit them and keep
falling"); Quaestor plinks "shouldn't explode inside of the generator"; lizards
dropping through platforms have "no animation ... like there is in the game";
"for gen opening time, let's try .75 seconds"; "The red mechs should always
shoot flames when u approach them and are in range", then "check this rule
against the data please" and "dont make the mechanic based on chance. Look for
the underlying conditions".
- `/nohit`: `Room.hits_kill` makes every damaging hit lethal in the Graveyard;
  the usual death follows (`/rapid`: a new round). `egy_nohit_probe` 11/11.
- Generators: a player in one as it arms keeps a collision exception until
  clear (`Weakspot._start_clipping`, `_step_clipping`); plinks never start in
  an armed generator (`IroncladKit._out_of_generators`).
  `egy_generator_clip_probe` 16/16. `PANEL_USE_LATENCY` 0.70: opens 0.75 s
  after the press.
- Napalm (MEASURED, `egy_ai_napalm.py`): starts 13.6 / 19.9 / 26.2 px out of a
  wall (the rocket stops at its last server tick, `_stop_short`), stops on a
  wall's face and falls on, no initial vertical speed (`NAPALM_DROP` 0).
  `egy_napalm_probe` 6/6.
- Poses (DECOMPILED `VidAnimData::getAnimIdForPose`; `BpbState.prev_pose` is
  AnimationDescription field 2): a pose plays its transition, then its loop;
  the first pose-7 state had been the gunners' crouched aim-up shot. A drop
  now squats (660 ms transition) and goes straight to the air pose.
  `egy_drop_pose_probe` 6/6. The ship crouch (`egy_ai_ship_crouch.py`): a
  short crouch (q50 567 ms) is a drop (112 of 122), a long one stands up and
  runs (1393 of 1415) -- most crouches on the ship do not drop, in the game
  too; ours drop every time they choose to (60 of 60 on the moving ship).
- Eloaders (`egy_ai_eloader_rule.py`, `egy_ai_eloader_flames.py`): "always in
  range" is not so (7 % of in-range spells flamed). The rule, no chance: as a
  stand begins (every flame 0.05..0.11 s after one), flame iff never hurt
  (184 of 184; hurt 6 of 162), facing the target (mechs turn only while
  walking) and its late feet in the 500 x 350 sight box (`ELOADER_SIGHT`).
  The opening replay matches the recorded mechs again (only the two known
  barrel-chain timings differ).
- `egy_verify` 303/303. `ironclad_verify` has one failing check that is the
  other session's new one ("quaestor: and its plinks still leave": it looks
  40 frames after the swing, after point-blank plinks have burst and gone).
- USER: "document EVERYTHING we have learned throughout making egy in the
  research docs" -> **[EGY_HANDBOOK.md](EGY_HANDBOOK.md)**, the Graveyard's
  single entry point: method and its lessons, room, schedule, ship parts,
  enemies, projectiles, the player, commands, Godot lessons, every test, open
  questions, history. Start there for any EGY work.
- Found while writing it: the commando grenade's throw (`egy_ai_grenade_throw.py`,
  366 grenades) is a first leg of (±135.7, −216.8) px/s, a weak 228.9 px/s²
  rise for 0.75 s, then the object gravity -- ~105 px up at 0.85 s; ours rose
  30 px at full gravity. Now `GRENADE_RISE_GRAVITY` / `GRENADE_RISE_TIME`, moved
  by each frame's mean speed and turned where it touches (bounces 52.47 px, were
  52..55). `egy_verify` 306/306; `kunai_stonebow_probe` 149/149.
- The EGY captures were removed from the tree in 452de500; to re-run the
  analysis: `git checkout 452de500~1 -- research/eGY research/egy_ai_logs
  "research/egy_ai_20260926"`.

## Soidal / Jansky held-fire animation fix, 2026-10-05

USER: Wildfire has no firing animation with Soidal; check other weapons and fix.
- Reproduced in the real Player firing path: each 66 ms shot restarted the
  198 ms / three-frame `srepeater` pose. Soidal and Jansky never reached its
  final frame. Shotgun, Bombard and Stonebow reached their full poses already.
- `ShellAnimator.begin_weapon_fire` continues an unfinished firing pose when
  the family and pose are unchanged; a completed cycle, changed pose or newly
  started action restarts. Other action callers retain their normal restart.
  Both source copies receive the same change; prior unrelated Ironclad drift
  is preserved. No item stats, shot cooldowns, projectiles or damage changed.
- `research/tools/weapon_animation_verify.gd/.tscn`: 255 checks pass. All seven
  poses for every implemented Wildfire ranged Main and Duskwing's Stonebow;
  30 / 60 / 144 fps, Bombard Quick Shot, correct pose, complete animation,
  unchanged shot cadence and release. Live Player / physics / sprite clocks
  show all three frames over nine cycles in two seconds for each rapid gun.
  The pre-fix audit had 20 failures, confined to Soidal and Jansky.
- Existing Soidal behavior 16/16 and down-aimed jump/fire 8/8 pass.
- Updated Windows export is in ignored `builds/weapon-animation-fix/bs2.exe`.
  Native Windows runtime is not available on this Mac.


## Player Aura checkbox in Graphics, 2026-10-04

USER: "add something in settings in graphics to turn off the aura around the player."
- **Esc → Graphics → Player Aura**, checked by default. Mouse, Enter, Left and
  Right toggle it. The saved `settings.player_aura` defaults to true for old
  saves; Graphics Reset to Defaults restores true.
- ShellAnimator updates the separate aura layer immediately and retains the
  preference on shell changes/new player creation. Wildfire, Duskwing and
  Ironclad obey it; Spark stays without an aura. Body animations and combat
  boxes are unaffected. Missing aura art remains hidden after settings changes.
- `research/tools/player_aura_verify.gd/.tscn`: 33 checks pass, including real
  player visibility, shell changes, Spark, UI input, JSON round trip and reset.
  Existing settings checks (26) and texture checks (89) also pass.
- Exported Web: mouse/keyboard checkbox, actual player JSON save, reload with
  aura off, reset, reset reload and multiple texture picker all pass. The new
  Graphics layout was visually checked at 1280×720.
- Updated Windows EXE: ignored `builds/player-aura-qa/bs2.exe`; export succeeds
  with the existing template/encryption preset. Windows runtime is untested
  on this Mac. Web QA build is in the same directory.
- Both ShellAnimator source copies receive the same aura changes. Their
  pre-existing unrelated Ironclad code drift is preserved; do not re-strip
  that file without retaining its runtime Ironclad implementation. GameSettings
  and SettingsUI code parity passes.


## Multiple texture sheets in one selection, 2026-10-04

USER: "Also add a feature where u can add in multiple sprite sheets at once."
- Graphics keeps the **Swap Texture** label. Native FileDialog opens in
  OPEN_FILES mode; Web file input has `multiple`. Select one or more original
  PNG filenames, with the original dimensions and sprite positions. The hint
  explains multiple selection; success reports the number of sheets imported.
- `BpbLibrary.replace_texture_pngs` validates/decode-checks every sheet before
  writing, stages all files, backs up existing replacements and rolls back a
  commit failure. Cached texture objects update only after all files save;
  one signal/redraw/browser sync covers the selection. Duplicate names are
  rejected; imports remain limited to 64 MiB per PNG and 256 MiB per selection.
- `texture_verify` passes 89 checks headless and with the Mac renderer, including
  native multiple-selection, invalid and duplicate sheets, save rollback,
  repeated batch replacement, original single-sheet import and reset.
- Exported Web checks pass: multiple actual supplied Hulk pages, mixed invalid
  batch preserves every earlier saved sheet, duplicate names, cancellation,
  later single import, live redraw, saved batch reload, reset and reset reload.
- Windows export builds successfully in ignored `builds/texture-multi-qa/bs2.exe`.
  It uses the user's preset/template/encryption settings. Runtime behavior on
  Windows has not been tested on this Mac. An existing audio export probe used
  unsupported `PackedByteArray.sha256_text`; its hash now uses
  `FileAccess.get_sha256`, passes its checks and permits a clean native export.
- Separate outstanding report: users' sprites become scrambled only after
  swapping PNGs in Windows. A failing PNG/screenshot has been requested and is
  still needed. Inspection of the pre-change Desktop `barsteak/bs2.exe` found
  all 29 bundled atlas/descriptor bytes identical to the project; no missing
  art was found. Multiple selection does not establish that report is fixed.

## Gens, grenades, mines, flames, hurt numbers; the Ironclad's dash and inventory, 2026-10-03

USER (players' reports): the [A] Use prompt on a generator stays put when
the ship moves; commando grenades bounce too high and their lingering part is
in the wrong place; explosions sometimes do nothing to generators and
sometimes far too much; the white mines should not be there until they land;
mech flames show only part of the flame, then "mech flames dont work at all
rn"; no drop through a ledge at the start of the Ironclad's dash; the
inventory kept Down held (the IC shielded) but should not end a boost; a
green mech's hit put the number on the mech. Then "the generator opens wayy
too fast", "I think it takes 1 second to open".
- Generators: `EgyShip.step` moved a generator's solid body at once and its
  hurt box a frame later, so a rocket or plink stopped by the body touched
  the stale hurt box too (a plink landed 3 hits). `Weakspot.sync_hurtbox()`.
  `game/tools/egy_generator_blast_probe.tscn`: every explosion hits a
  generator exactly as it hits an open hurt box (26/26), and in a running
  fight never more often (22/22). EGY_SHIP_NOTES.md 12.
- `PANEL_USE_LATENCY` 0.95: the generator opens 1.0 s after the press
  (USER-STATED; 0.70 / 0.75 s from 2026-10-05).
- The [A] prompt is redrawn when its target moves (`InventoryUI`).
- Grenades, MEASURED (374): every floor bounce rises at 262.4 px/s, ~52 px
  (`GRENADE_BOUNCE_VY`); ours reversed the fall speed.
- Bomb rovers arm only once landed (USER-STATED): no hurt-box layer, no
  damage, no touch before.
- Flames: each of the ten leaves from its own measured point of the arm's
  swing and is the pose-1 fireball (MEASURED: all 2274 recorded flames are
  pose 1); the pushed build drew state 0, an ember trail.
  `game/tools/egy_flame_probe.tscn` 7/7. "Don't work at all" NOT reproduced:
  at HEAD and now, eloaders flamed 4..9 times a minute with the player in
  range and every flame hurt (Wildfire and Ironclad) -- ask what is seen.
- Hurt numbers start where the hit box meets the player
  (`EgyFight.contact_point`; DECOMPILED `WorldView::handleDamage`, MEASURED
  4 hurt numbers on the body). EGY_LIZARD_BEHAVIOUR.md 12 rows 24..27.
- Ironclad: Down+Jump on a one-way ledge drops through during the Mantlet's
  start and slow-down (`IroncladKit.lets_floor_drop`; DECOMPILED doInput ->
  tryJump, ShieldBashAction canTransToAir 1, jumpCancels 0); its charge keeps
  the press. Opening the inventory lets go of every key (DECOMPILED
  `setInput(0)`): standing, no shield, level aim (`Player._release_held_keys`);
  a boost carries on (USER-STATED; the client would end it on Jump let go).
  `game/tools/ironclad_inventory_drop_probe.tscn` 13/13.
- `egy_verify` 300/300 (new: the hurt-box sync, the prompt, the hurt number,
  grenade bounces, rovers; the shredder closing-speed check pins its eight
  trials' seeds -- free, its mean ranged 49..98 px/s run to run);
  `ironclad_verify` 254/254; `blast_inventory_probe` 4/4.

## Individual texture swaps, 2026-10-03

USER: Graphics should have **Swap Texture**, for one complete PNG sheet at a
time, and **Reset Textures** directly below it. No ZIP packs or gallery.
- The PNG's original basename chooses the bundled sheet to replace, for example
  `hulk.m0.1.png`. Dimensions must match. Every bundled mip-0 page plus the three
  mission-panel sheets and four damage-number sheets is supported. Invalid PNGs
  leave the current textures intact.
- `TexturePicker` uses native FileDialog on desktop and a browser file input on
  Web. Saved copies go to `user://texture_overrides`; Web changes explicitly sync
  to IndexedDB. Reset clears every saved replacement and restores bundled art.
- `BpbLibrary` updates cached ImageTextures in place, preserving scenery draw
  references and animation/combat data. Standalone UI PNGs are also packed raw
  by Bundled Textures so exported builds can restore them.
- Native renderer and macOS release-pack probes pass 71 checks including the
  user's actual `hulk.m0.1.png`; settings 26/26, BPB 76/76, damage-number capture
  53/53. The exported Web build passes actual file-picker import, wrong-size
  rejection, cancellation, repeated swaps, live scene drawing, reload
  persistence, reset and reset-after-reload with no script errors.
- Research probe: `research/tools/texture_verify.gd` and `.tscn`. Copy both into
  `game/tools` to run; optional `--texture-verify-file=<path>` checks a supplied
  PNG. Persistence stages `write`, `read`, `original` use one explicitly chosen
  `--texture-verify-dir=<path>`. Never use a player's texture storage for probes.
- Restart a running editor game to load the UI changes. Existing exports need
  re-exporting; export preset paths and the user's original PNGs are preserved.

## Web downloads and automatic local launch, 2026-10-01

USER: "It makes me run a local server and it takes a long time to load."
- Web Delivery export plugin writes gzip versions of WASM/PCK and Play.command /
  Play.bat beside each HTML export. The Python 3 launcher opens the browser,
  reuses an existing preview or selects an available port, and permits HTTP
  caching. Hosting the export lets visitors play without a local launcher.
- The shell decompresses `.gz` downloads, falls back to normal files when
  compression is unavailable, and caches large assets in CacheStorage on
  localhost/HTTPS. Content signatures invalidate cached assets on a new export.
- Web-only asset filtering retains every runtime script, all seven bundled
  atlas sets, player/loot effects and the four map music tracks. Editor images
  and unused audio are omitted. Native exports retain their full audio archive.
  Selecting only the main scene was rejected: Godot misses several class_name
  dependencies. All-resources plus filtering by runtime location works.
- Startup download: 149.5 MiB before, approximately 66.9 MiB after. Pack checks
  pass for every map's music and every atlas; original art/audio bytes remain
  unchanged. Browser initialization still costs time even with cached assets.
- Chrome verification passes: controls/audio/travel/inventory/settings and
  IndexedDB save/reload, zero engine/pack requests on a cached repeat visit,
  cache refresh on changed export signature, original-file fallback without
  DecompressionStream or gzip files, and startup with browser caching denied.
  Compressed files decompress byte-for-byte to the exported WASM/PCK. The Mac
  launcher reuses the running preview; Windows launcher was not run on this Mac.
- See `research/docs/WEB_EXPORT.md` for launch and hosting instructions.

## Web export startup and browser saves, 2026-10-01

USER: "Make the game runnable on web when I export it to web."
- Read the handoff, runtime/export configuration and asset loaders. The existing
  single-threaded Web export already loaded the bundled art in Chrome.
- `game/web/shell.html`: loading progress, a real click-to-play button and Enter
  startup to unlock audio/focus the canvas, local-file/server instructions,
  missing-file and unsupported-browser messages. The Web preset selects it and
  excludes probe scenes/screenshots. The user's existing export path is kept.
- `WebRuntime` autoload: web-only throttled saves after persistent player changes
  and on focus loss. Desktop save behavior is unchanged. Browser reload/tab
  closure does not reliably deliver desktop shutdown notifications; a changed
  player name previously remained unsaved until another save trigger.
- `research/tools/serve_web.py` previews any exported HTML file on localhost;
  `research/docs/WEB_EXPORT.md` explains export, hosting and local preview.
- Verified using Godot 4.7.1 release Web exports and headless Chrome: art,
  click/keyboard startup, audio context running, movement/attack, inventory,
  Home travel, settings, IndexedDB save and reload, file:// instructions,
  missing WASM and unsupported WebGL2 notices. Export pack contains all seven
  bundled descriptors and 630 original OGGs, with no tools/screenshots.
  Native pack startup passes; `settings_verify` passes 26/26. The new runtime
  matches its commented source. The existing full-tree source drift predates
  this task; unrelated gameplay scripts were not synchronized or changed.
- A release export is in ignored `builds/web/`, outside the Godot project.

## The bays sleep one at a time; own deaths wake them, 2026-10-01

USER: "Investigate the spawn rates. I did some work with it already, but here
is some more data, particularly one where the player overspwns. some players
complained that too few enemies were spawning." (The upload is the repo's
21:45 capture, byte for byte.)
- Research: `research/tools/egy_analysis/egy_sh_spawnrate.py --sleep --model`
  on all nine fights; every count in EGY_SHIP_NOTES.md 9d. The throttle is
  per bay, not room-wide: a due bay can fall asleep and spawns nothing until
  one of its OWN enemies dies (35 of the 40 sleeps that ended right after a
  death; 59 % of own deaths wake a sleeping bay, 0.10..0.80 s later). Bays
  sleep only from a per-fight onset: 28..42 alive in seven fights, 108 and 131
  in the two the room filled in (17:42, 21:45); above it 16 % of timers sleep.
  What sets the onset is UNRESOLVED (lead: the watcher runs saw every bay
  wake when two players joined).
- Game: `SPAWN_ACCEPT` is gone. `EgyArena.BAY_SLEEP_ONSETS` (drawn per
  fight), `BAY_SLEEP_CHANCE`, `BAY_WAKE_CHANCE`, `BAY_WAKE_LAG`,
  `BAY_WAKE_ALONE`, `BAY_HURRY_CHANCE`; `EgyFight._step_bays`,
  `_step_sleeping_bay`, `bay_enemy_died`, `bay_asleep`; `EgyEnemy.bay`.
  `ENTITY_CAP` (142) stays: a due bay at the cap keeps its timer, a wake at
  the cap is spent. Replaying each fight's kills: 1363 spawns against 1381
  recorded (old curve 1344; it under-filled 17:42 by 37 and 21:45 by 22).
  Synthetic players killing 20..30 a minute meet 15..22 % more spawns.
- `game/tools/egy_bay_sleep_probe.tscn` (new, 18 checks, chances pinned);
  `egy_entity_cap_probe` pins the onset above the cap.
- **Unverified in-engine** (no Godot here): run both probes and `egy_verify`.

## Shredders climb walls as recorded, 2026-10-01

USER: "Lizards in the godot don't climb on walls like they do in the game.
research in depth then implement".
- Research: `research/tools/egy_analysis/egy_lz_wallclimb.py` (all 1413
  pose-2 episodes in 99 rooms; `--timing --fit --replay --walls`); every
  count in EGY_LIZARD_NOTES.md 19, the spec in EGY_LIZARD_BEHAVIOUR.md 7.1.
  Only shredders climb. A RUNNING shredder that meets a solid wall climbs it
  (747 of 838, whatever the target does); straight up at 95.7 px/s with the
  climb clip (56), facing the wall; it lets go after 5.0 s (the old "top y
  383" was this cap), at a ceiling, or from 1.0 s on with the target 85 px
  under its feet (a replay of 793 boss climbs through that rule: the right
  ending in 755, let-go within 100 ms in 78 %); let-go clip (55) 0.61 s, then
  a spring away at run speed (vy +15.6); a capped climb drops 0.1 s and
  clings again; in the air against a wall it clings. With the target above,
  shredders do not pace: they run under it to the far wall (4 open turns in
  1700 runs).
- Game: `EgyEnemy._wall_contact` (after every move), `_climb_step` (CLIMB /
  LET GO / DROP), `_spring`, `_cling`, `_over_the_top`; `_pace` no longer
  turns a shredder in the open (`PACE_PAST` gone; cover lizards keep
  `PACE_PAST_OPEN`). `_blocked` no longer reads a wall just ahead as a
  ledge's end for a shredder (`_solid_ahead`): by the right wall the edge
  probe starts inside the wall, with no floor under it, and would have turned
  about half the shredders 0..4.5 px short of it. `egy_verify` gains
  `_wall_climb_checks` (20 checks).
- **Unverified in-engine** (no Godot here): run `egy_verify`, and watch a
  boss fight with the player up on the ship.

## Lizards riding the ship stop jittering; recorded openings replayed, 2026-09-28

USER: "Take one of the starting mech situations from the solo datas, and
simulate it in the godot. IF the exact same things don't happen, try and find
out why and fix it." Then: "lizards jitter back and forth on the ship when it
moves up and down sometimes. Fix".
- `game/tools/egy_opening_replay.tscn` replays three recorded openings
  (`game/tools/replays/`, from `egy_opening_extract.py`) 5 times each. Found
  and fixed (EGY_BOSS_MEASURED "Mechs"): mechs wake and drill on the 275 ms
  late view with measured reactions, only walk, stand `MECH_ROOT` after an
  attack, are removed `MECH_DEATH_DELAY` after hp 0; nothing is seen in the
  first 275 ms. Every mech / berserker event and the Dropship entry now match;
  only barrel-chain timings differ (UNRESOLVED).
- Jitter (EGY_LIZARD_BEHAVIOUR 6.4, 12 rows 15..16): gun riders turn at their
  span's end like the recorded ones; `EgyShip.ledge_under` allows for the
  ship's last step and the edge ray starts 8 px up (both failed in fast
  climbs). `game/tools/egy_rider_jitter_probe.tscn` vs
  `egy_ai_rider_bouts.py`: gun turn gaps under 0.15 s 4..6 % (recorded 0 %),
  0.8 s+ 75 % (81 %).
- `egy_verify` 246/246 (one upstream check needed its late view settled).

## `/set turrets` up to 9 12 12 [9]; `/set shotgun`; a right column, 2026-09-28

USER: "Add 7 10 10 turrets", then "add up to 9 12 12". `EgyArena.TURRET_SET_MAX`
is (9, 12, 12, 9); the layouts spread the counts over the same spans (9 on the
left 13.3 px apart; a row stays clear of its 80 px turrets up to 11, 12 sit 77
px apart and overlap by 3 px). `/set seeking` goes up to 24.
USER: "Make a command to set the amount of shotgun turrets, same function as
seeking for the top and bottom"; then a right-hand column by a fourth number
("4 - 7 - 7 - 4"), "shooting in the opposite direction", placed (2026-09-29)
"next to the rightmost platform", not covering the thrusters, its bottom
turret "at the same height as the bottom turret on the left side"; "this will
change how the /set shotguns command will work too".
- `/set shotgun N` (alias `/set scatter`): N of the side turrets (left + right)
  fire the scattershot; `/set seeking` and `/set shotgun` now change only
  their own rows' weapons (`EgyArena.choose_weapons`). Both carry into
  `/rapid` rounds like `/set turrets`.
- Turret counts are `Vector4i` (left, top, bottom, right) everywhere
  (`EgyFight.turret_counts`, `EgyRapid.counts`). The right column: side 3,
  `EgyArena.TURRET_RIGHT_X`, facing 0, never turns; placed by eye on renders
  (`tools/egy_turret_shot.tscn`).
- `egy_verify` 265/265, `egy_rapid_verify` 44/44.

## Drone jitter; the ship's first drop; the lizard explainer, 2026-09-28

USER: "drones also just jitter in the air sometimes"; "the ship is dropping
too soon. It always drops right away in the godot which is totally wrong."
- Drone jitter, FIXED: `EgyFsm.goto` into the current state keeps its time,
  and `EgyDrone._decide` ended a leg with `goto("leg")` -- from the second leg
  on a drone re-decided every tick, turning round each time (in place,
  flipping) until the player came within 290 px. `EgyFsm.restart` (a fresh
  clock) for every leg / diagonal / wall turn; `egy_verify` now times the
  second leg. EGY_DRONE_NOTES.md 13. The lizard machines have no such
  self-entry that needs a reset (checked every timed state).
- Ship: the full fight's schedule matches all 9 captures to 0.1 s (first
  maneuver 3.4..3.5 s after the ship stops, 18.59..18.76 s after its entry
  order; opening wave 2.8 s after it stops; EGY_SHIP_NOTES.md 10). `/rapid`
  starts each round at the entry's first bob, so there both come ~3 s in.
  USER: "I may just be seeing things just comapre to the data" -> it is the
  data; nothing changed.
- Generators, FIXED (USER-REPORTED "the gens also take a little longer to
  open in game, they are too fast in the godot"): a panel press now acts
  `PANEL_USE_LATENCY` 0.275 s later (the round trip every enemy sees the
  player late by), so the weakspot opens 0.325 s and arms 1.25 s after the
  press (was 0.05 / 0.975). The captures hold no generator rows; the clocks
  (`mt` 124 ms ahead of `t`) and the 275 ms view give the delay
  (EGY_SHIP_NOTES.md 11). New `egy_verify` check (unrun).
- Lizard explainer (`egy_lz_explain.py`): per free 50 ms tick, is the state
  the lizard was really in one the game's machine allows, given its REAL state
  and the 275 ms-late target? Solo elite: gun 83 %, shredder 71 %, engineer
  100 % (its rule allows every free state -- no test). Worst: gun below and
  over 1000 px off 7 % (the machine idles; they walk and run), gun and
  shredder level within 100..300 px (they walk / stand / back off where the
  machine only runs in), shredder above and far 54 %.
- Correction to the entry below: the engineer whip is now IN FRONT only and
  within 45 px above .. 20 below its feet, 26.8 / 8.7 / 0.9 % per tick
  (`ATTACK_FRONT_ONLY`, `ATTACK_BAND`; USER-STATED "only when the player is
  in front of them, not above their line of sight").
- **Unverified in-engine** (no Godot in this environment: github.com is
  blocked): every `egy_verify` check. Run them.

## Drones at walls, engineers, spawn rate, 2026-09-28

USER: "drones just continuously bump into the wall, and drone makers just
float in the air sometimes ... engineers are supposed to be able to tailwhip
they just dont rn in godot", "check enemy spawning rates. They seem a little
low now."
- Drones: `egy_dr_replay.py` replays every boss-room drone through a port of
  the FLIGHT machine on the recorded fighter track: x error q50 4 px, and it
  pins on walls as often as the real ones (10 vs 8 of 148) -- the recorded
  drones do stay pinned. USER-STATED override: `EgyDrone._turn_at_wall` (a
  fresh leg the other way); the PINNED state is gone.
- Engineers: whips were level-only; the data (34 whips) has most with the
  target 26..62 px above. `ATTACK_CHANCE` engineer level 20 / 6.7 / 1.1 %,
  above 4.9 / 3.3 / 0.7 %, `ATTACK_BAND` -70..+20 px.
- Floating: the patrol machine never set the air pose (an engineer asleep in
  a long stand fell in its stand pose). `EgyEnemy._update_air_pose` for every
  lizard; `_patrol_away` falls straight.
- Spawns: `SPAWN_ACCEPT` re-measured on six solo fights (`egy_sh_limit.py`):
  0.67 / 0.52 / 0.31 / 0.63 / 0.71 at 40..44 .. 60..64 alive, where the old
  two-run curve gave 0.63 / 0.28 / 0.16 / 0.16 / 0.16. Uneven between fights
  (one spawned freely at 141 alive); a capture held at the limit is wanted.
- **Unverified in-engine**: new `egy_verify` checks (engineer whip chances and
  a whip, the fall pose, a drone turning at a wall) -- run them.

## The Dropship re-measured, 2026-09-28

USER: "Once ur done w that, repeat for the ship itself."
- Spec: `research/docs/EGY_SHIP_BEHAVIOUR.md` (the ship's program as a state
  machine, every part, what changed); log: `EGY_SHIP_NOTES.md`; scripts
  `research/tools/egy_analysis/egy_sh_*.py` (`egy_sh_lib.fights()` caches the
  9 boss fights and decodes the ship's orders).
- The captures hold no state for the ship's parts (ledges, panels,
  weakspots): those stay the watcher's. Everything else re-checked: entry,
  bobs, hovers, decision timing, swoop curves (0.3 px), settle, slide, crash,
  turret layouts and wake rule, bay timers -- all as built -- except:
  * the first maneuver can be a slide (3 / 8): `SLIDE_CHANCE` 12/61 for every
    decision at 1008, `EgyFight.slide_chance` (probes pin it to 0 or 1);
  * salvo periods 4.154 / 7.158 / 9.654 s (were 4.15 / 7.15 / 9.66);
  * `SPAWN_POOL` 2027 spawns; `SWOOP_HEIGHT_CHANGES` 133 values.
- **Unverified in-engine**: `egy_verify` pins its schedule check to swoops and
  gains `_first_slide_checks` (2); `egy_fight_shot` pins swoops. Run them.

## Drones as two state machines, 2026-09-28

USER: "Repeat the process for drones and make them perfect too." (then "repeat
for the ship itself" -- next).
- Spec: `research/docs/EGY_DRONE_BEHAVIOUR.md`; running log with every count:
  `EGY_DRONE_NOTES.md`; scripts `research/tools/egy_analysis/egy_dr_*.py`
  (`egy_dr_extract.py` caches every drone of all 87 captures in 35 s;
  `egy_dr_report.py` reprints every number).
- `game/scripts/egy_drone.gd` rewritten on `EgyFsm`: FLIGHT (wait -> rise
  1.53 s -> decide -> leg / diag / after -> pinned) and FIRE (sdrone bursts,
  bdrone bombs) machines thinking on 50 ms ticks. New from the data: the
  launch box 295 x 315 (150 ms late view, next tick), dives as well as climbs
  (within 290 px, to 150 px above the target's decision-time feet), after a
  diagonal's leg the default is LEFT (40 / 40), in-burst gaps of 3 or 4
  ticks, bdrone period 42 / 43 ticks, the engineer's death takes the drone
  at once or 0.19..0.34 s later.
- `egy_fight.gd`: `view_feet(delay)` (every enemy's late view; `lizard_view`
  uses it), drones no longer roll a drop (MEASURED 1 / 130), first drone and
  replacement from measured quantiles (`EgyArena.DRONE_FIRST`,
  `DRONE_REPLACE`), `engineer_died()` instead of `die()`.
- `EgyFsm.think`: a sleep of whole ticks no longer leaves a float crumb.
- **Unverified in-engine** (no Godot in that session): `egy_verify`'s 28
  drone checks were rewritten for the new machine (22 before) and traced by
  hand against the code; run them first.

## Lizards as the devlog's three state machines, 2026-09-28

USER: "SCOUR the data and make a COMPLETELY comprehensive document on lizard
behaviour, so that an ai agent can implement the data", then "actually
implement the lizard behaviour into the godot", "the lizards in game should act
like finite state machines too", "they should basically work how the blog
describes them" -- "over a dozen different types of Scavenger enemies in the
Graveyard that are specified using only three different types of state
machines: One for melee Scavengers, one for cover Scavengers and one for
patrolling Scavengers."
- The spec: `research/docs/EGY_LIZARD_BEHAVIOUR.md` (what to build, each
  number labelled MEASURED / DERIVED / UNRESOLVED); the running research log
  behind it: `research/docs/EGY_LIZARD_NOTES.md`; the devlog section kept at
  `research/docs/references/crunchy_devlog_creating_enemies.md`. Scripts:
  `research/tools/egy_analysis/egy_lz_*.py` (`egy_lz_lib.load_all()` reads
  every capture in both folders and `research/egy_ai_logs/`, split by room).
- `game/scripts/egy_fsm.gd` (`EgyFsm`): one machine -- a state, time in state,
  sleep; each state is a method PREFIX + state on the enemy, called every 50 ms
  think tick while awake.
- `egy_enemy.gd`: every lizard runs the ATTACK machine (`_atk_ready` ->
  `_atk_windup` -> `_atk_rooted`: a per-tick chance by where the target is on
  the 275 ms-late view, the clip, then rooted until ROOT_AFTER), then its
  template's movement machine: COVER `_cover_*` (gunman, commando, missiler,
  shotgunner, rpg: idle, awaken walk, engaged chase / climb / pace / below
  bouts, crouches, edge decision), MELEE `_melee_*` (shredders, berserkers:
  stand, step, chase + leap) or PATROLLING `_patrol_*` (engineer walking away
  backwards facing its target; the loaders' mech timers). The movement
  machines are the three of the devlog; `_mov._prefix` names it.
- `EgyFight.lizard_view()`: the target's feet 275 ms ago (the missiles' delay).
- Waking: the 500 x 350 box on the late view (WAKES_FACING kept), and
  neighbours within 350 px follow 0.05..0.6 s later.
- **Unverified in-engine**: Godot could not run in that session. The scripts
  parse (gdtoolkit) and every private name resolves, but `egy_verify` (8 new
  machine checks, two expectations changed: the gunman bullet at frame 10 +
  next tick 0.689 s, the gunman approach 100 +- 40 px/s), the descent,
  spawn-fall and ledge-ride probes and `egy_rapid_verify` have NOT been run on
  the new machines. Run them first; the cover lizards now chase and root
  instead of LEVEL_BOUTS, which may move the descent probe's bands.
- Crouch rates are measured (`egy_lz_crouchrate.py`). Not done: the crouching
  shot (6 cases in all the data). UNRESOLVED list:
  the spec's section 13.

## Lizards from the new solo captures and StarBreak's devlog, 2026-09-28

USER: "use the data to improve lizard behaviour" (the 2026-09-27 captures,
`eGY-20260928T152623Z-1-001.zip`: nine solo preboss visits; with the older set,
23 solo captures) and the devlog
<https://www.crunchy.com/building-levels-pt-1-creating-enemies.html> (Lua state
machines that sleep a set time; three for all Graveyard scavengers: melee,
cover, patrolling; the Trooper "won't become hostile until they are facing
their target"). Changes, all in `egy_enemy.gd`:
- **Shredders leap at an airborne target** (`MELEE_LEAP_*`): 322 of 330 non-swoop
  leaps began with the fighter off the ground. A running shredder leaps
  straight at it, 365.2 px/s up at run speed, after a delay q50 0.80 s. It
  leaps with the target up to 300 px above or 100 px below, never lower. On
  the ground it still runs in and strikes. `EgyFight.target_airborne()`.
- **A shredder's stand is a fixed 0.25..0.30 s** (`MELEE_PAUSE`; exponential
  before). The 0.10 s walk step is measured too, but long walks at range carry
  most of the walking time, so walks keep `LEVEL_BOUTS` (approach still ~19 px/s
  at 600..1100 px; a probe over 20 trials gave 16..40, noisy).
- **Placed lizards wake only facing the target** (`WAKES_FACING`: gunman,
  commando, missiler, shotgunner, shredders, engineer; 30 of 30). RPGs and
  mechs wake on distance. No effect in the boss room (bay spawns start
  engaged).
- **`ATTACK_REACH` / `ATTACK_HAZARD`** refreshed from all 23 captures; the
  biggest moves are with the target below (gunman 0.47 -> 0.22/s, commando
  0.60 -> 0.44, missiler reach 172 -> 249 px).
- Checked, unchanged: gun lizards' level approach from ENGAGED lizards only
  (78 / 124 / 129 px/s vs the game's 73 / 127 / 142). The old bout
  measurement also counted idle lizards as pauses, but its means held.
- New scripts: `egy_ai_shredder_cycle.py`, `egy_ai_aggro_facing.py`.
  `egy_verify` 218/218 (new: fixed stand, leap direction / speeds, no leap at a
  grounded target, facing wake-up, RPG and loader exempt); descent, spawn-fall
  and ledge-ride probes PASS; `egy_rapid_verify` 41/41.
- The capture folders in Downloads were deleted mid-analysis; the zips remain
  and were unpacked to the session scratchpad.

## Elite Graveyard rapid mode, 2026-09-27

USER-STATED: "Introduce a rapid fire egy mode toggled by doing the command
/rapid when in egy. When this is activated, when the player dies they are
restarted at the left side of the room with the starting mechs killed and the
ship in it's fully out position. the turrets will be random, unless they are
set. If the player sets them, then they stay the same. IF the player changes
the turrets or seeking, it activates in the next round." Also: "if the player
defeats the egy and goes in the eschaton portal it also sends them back to egy".
- `EgyRapid` (`game/scripts/egy_rapid.gd`), kept on the Room, holds the mode
  and the turret choice. A map change resets it.
- `Room.player_died()` (deferred: the fight being freed may be the one
  stepping) and the victory portal both call `_restart_egy_round()`. It frees
  the round's EgyFight, removes thrown proxies, refills HP and charges, puts
  the player at the entrance (x 293) with the 5 s arrival protection, and
  starts a rapid round.
- `EgyFight.rapid_round` / `_begin_rapid_round()`: no opening mechs (barrels
  kept). The ship is at the end of its entry (1008, 320) with all 22 ledges out
  and solid (`Ledge.extend_now()`). The clock starts at the entry's first bob,
  so the door closing, the first wave, the phase-locked turret clocks and the
  first panel run as after a real entry.
- `/set turrets` and `/set seeking` in the opening apply at once and are
  remembered as the exact layout. During a rapid round they queue for the next
  round, and the new layout is then kept. With nothing set, each round is
  random.
- `egy_rapid_verify` 41/41, including a death dealt inside the fight's own
  step. `egy_verify` 211/211.
- `chat_commands_verify` shows 3 failures on the working tree. They come from
  another session's uncommitted Warp items (95 rows / 18 Specials), not from
  this change.

## Incendiary fires tick on generators, 2026-09-27

USER-STATED: "proxie incendiaries should do tick damage to gens". A fire
counted a generator only on the moves that ran into it, so one at rest against
a generator's side or under it burned it once at most. `ProxyFire` now asks
each tick what solid enemy bodies its box touches (within 1 px): every 500 ms,
four times in its 2 s. `proxy_verify` 161/161 (the side and under checks got 0
hits before); `egy_verify` 211/211 with a fire against a real Dropship
generator (4 burns).

## Keybinds kept across restarts; the ledge-edge drop, 2026-09-27

USER-REPORTED: "keybinds should save in player data the same place where
weapons and inventory stuff is stored", "Sometimes in the godot the player cant
jump throughh the ship platform when on the edge of the platform".
- Keybinds were already written to `user://barsteak_save.json` (its
  "settings" record, beside the loadouts). But JSON reads every number back as
  a float, and `GameSettings.apply_saved()` took only ints. Every keyboard
  rebind was dropped on loading (controller binds survived), and the next save
  wrote the defaults back. `persistence_verify` now rebinds keys, saves,
  scrambles and loads (54/54). Its two Duskwing Main checks had been stale
  since the Sep 2 starter Skein and now expect the Skein.
- The edge drop: the pushed build (e2f41f45) still had the three-ray check
  that the edge fix below replaced. `edge_drop_variants_probe` (new) presses
  Down + Jump the ways a player does -- Down first, both on one frame, a long
  crouch, walking in -- for Wildfire and Duskwing at both edges (196/196).
  `egy_ledge_drop_probe` takes `LEAD`, `PLAYER_SHELL` and `EDGES`, and passed
  1,132 edge tries on the moving ship.
- `items_verify` expected "Armor Pierce: +100%" on Blasts. The item's label
  has been the client's qualitative "Armor Piercing" since Sep 3 (344/344).

## Lizard drops recounted, ledges that climb, proxies at walls, 2026-09-27

USER-REPORTED: "the lizards still fall through the platform, particularly if
they get spawned and the ship starts moving after", "they might be jumping
through rather than straight falling", "proxies shouldnt bounce off a wal.
they should just fall straight to the floor. you shouldnt carry momentum with
the ship (notice from the data), lizards shoot before the animation plays",
"add 6 9 9 turret config". The new capture plugin was asked for and then
called off by the user ("Scratch the new plugin").
- **Drops were counted wrong.** `LEDGE_DROP_RATE` was 0.074 per swooping
  riding second from `egy_ai_ship_riders.py`, which took any lizard seen on a
  ledge for one 50 ms sample: mostly floor lizards whose swoop jump peaked at
  the bottom row and fell back past it (through a gap, or a row a generator
  kill had made passable). `egy_ai_ledge_leaves.py` counts riders (300 ms or
  more on a ledge): 5 lone drops in 1922 riding s, 4 after a crouch, none in
  swoops -> 0.0026 /s, swooping or not. Riders leave by a ledge's end (51 %),
  falling together as a row retracts (30 %), jumping (8 %); no rider jumped
  down through its own row. `egy_lizard_descent_probe` now bounds chosen drops
  at 10 % (0..1 %).
- **Ledges climbing under a lizard**: the swoop climbs 2.95 px a tick against
  Godot's 3 px one-way margin; a lizard a hair inside a climbing ledge went
  through. `Ledge.set_rise()` adds each frame's climb to the margin (Godot's
  own fix for kinematic platforms). `egy_ledge_climb_probe`: 3 slips
  in 400 before, 0 in 1200 after; `egy_spawn_fall_probe` (new; its detector no
  longer takes a lizard that walked off an end for one that went through):
  0 in four 300 s fights.
- Proxies stop dead at a wall and fall straight down (the Frag's rebound is
  gone); `PROXY_CAPTURE.md` updated.
- Leaving a moving ledge keeps none of its motion, for the player and the
  lizards (`platform_on_leave` DO_NOTHING).
- Lizard shots leave at the measured moment of the attack animation
  (`EgyEnemy.SHOT_DELAY`, gunman 681 ms ... RPG grenade 1535 ms); one killed in
  the wind-up never fires.
- `/set turrets` takes up to 6 9 9.
- `egy_verify` 210/210, `proxy_verify` 159/159, `egy_ledge_ride_probe`,
  `egy_ledge_drop_probe`, `edge_drop_probe`, `egy_lizard_descent_probe`,
  `egy_spawn_fall_probe` PASS. Not committed.

## Dropping through a ledge from its very edge, 2026-09-27

USER-REPORTED: "sometimes u cant fall through the ship when sitting on the
edge". `Player._is_on_one_way_floor()` probed with three rays (the centre and
1 px inside each side of the box); standing on a ledge by the box's last half
pixel, none was over it and Down + Jump did nothing. It now asks what the last
move stood on (a sliding ledge can already have moved from under a half-pixel
foothold) and otherwise queries the box's whole width. `edge_drop_probe` now
steps to 7.9 px (12/12 standable stops drop) and `egy_ledge_drop_probe` stands
every third try on a ledge's end (231 tries, 0 failed, on still, sliding,
rising and falling ledges). Not committed.

## Lizards off the ship, drops, spawns; proxies hurt generators, 2026-09-27

USER-REPORTED: "lizards still fall through platforms all the time ... straight
through" (and "you might be seeing them crouch and drop through"), "mob spawn
rate a bit high", "proxies should be able to damage generators".
- The solo captures: 55 % of lizards leave the ship running or walking off a
  ledge's end, 23 % jump, 22 % drop through -- those after a 0.55..0.58 s
  crouch -- and reach the floor a median 3..6 s after spawning. Ours stood
  unengaged or held at the ledge ends and left 62 % by dropping through. Now:
  bay spawns engage at once, `BELOW_BOUTS` moves them on the ledges with no
  ledge end stopping them, drops come after a crouch and only in swoops at the
  overall 0.074 /s. `egy_lizard_descent_probe`: 19..23 % drop through, floor
  at a median 4.7..5.9 s, 6.5 drops per fight-minute vs 6.1. (Corrected the
  same day, above: that rate counted swoop jumpers; it is 0.0026 /s.)
- Spawns: timer and acceptance already match; first minute 47..53 vs the
  captures' 42 / 47 -- close, and the crowding came from riders piling up.
- Proxies: a fire resting on or against an armed generator (a solid body)
  never overlapped its hurt box -- a touch now counts; a proxy meeting a solid
  enemy body goes off, as the Frag does. `proxy_verify` 159/159,
  `egy_verify` 202/202. Not committed.

## Seeking missiles see the player 275 ms late, 2026-09-27

USER-REPORTED twice: the seeking is "wayyy too fast ... the actual speed".
Measured in a running fight, ours fly at the capture's own speeds (46 -> 231,
58.6 -> 267 px/s; the rare 300-600 px/s frames are the one-frame snap onto a
wall at impact). What differed: ours steered at the player's LIVE position. A
real missile's turns follow the fighter as it was 275 ms earlier (99.3 % vs 87 %
live), and the 200 px speed-up is tight on that late view (q50 193, q90 209);
small missiles decide only on whole seconds of flight.
`EgyFight.missile_target()` / `MISSILE_VIEW_DELAY`, `EgyProjectile._checks_now()`;
`research/tools/egy_analysis/egy_ai_missile_view.py`. `egy_verify` 201/201.
Not committed.

## Proxies from the live-client capture; the pickup crash and the spawn lag, 2026-09-26

Proxies are in, built from `proxy_capture.py`'s recording (22 throws of one
Prototype roll into the lobby dummy) -- everything in `PROXY_CAPTURE.md`,
recomputed by `research/tools/proxy_analysis/proxy_report.py`. A first pass by
another session was replaced: it froze the game on pickup, loaded a 9 MB copy
of the base atlas on the first throw, and guessed its hitboxes, pickup reach and
cooldown.

- `Proxy` (scripts/proxy.gd): the seven throws are the Wildfire rig's own
  (ganim 32: emit at 132 ms from an authored point and angle, speed 156 cut to
  whole units -- five of the seven MEASURED exactly); 12 x 6 box, 656.128 px/s^2,
  312.5 px/s fall cap; sticks to floors and one-way platforms (USER-STATED),
  bounces off walls at half speed (USER-STATED); goes off on contact where it
  was before the touching move (MEASURED); 10 s lifetime.
- `ProxyBurst`: 25 x 25, 300 ms; Trisected = three, 100 ms / 120 deg apart
  (the Blast's DECOMPILED MultiExplosion); Barbed x2 (USER-STATED).
- `ProxyFire` (Incendiary replaces the explosion, MEASURED): 1, or 3 with
  Trisected, at 106.81 px/s on 120-degree spokes plus the proxy's run; 25 x 25,
  2 s, slides with 152.59 px/s^2 of friction; half damage, re-hits every 500 ms.
- `ProxyPickup`: [A] only (USER-STATED), when the player's box overlaps it and
  Proxies is equipped; one charge back, none over full or in a hub.
- **The crash** was `Interactable.active_target()` handing out its cached
  winner after [A] had freed it (same frame): both interact caches now keep an
  instance id, and the inventory prompt tracks its target by id.
- Open: landing/sticking itself, the stuck trigger, the end of life, the plain /
  Trisected-only / Barbed explosion, fire vs walls, ammo -- PROXY_CAPTURE.md
  says which capture settles each. The Frag's throw still uses the video fit and
  a 1250 ms cooldown bound; the rig table would replace both (not done).
- Proxies left behind go with the map (`Room._clear_map`). The tooltip lists Max Ammo
  first, as captured (ammo sorts with armor now). The fire and the proxy hang
  their art from the box's bottom centre (they floated 12.5 / 3 px); a fire
  mirrors while moving left and is alpha-blended (USER-REPORTED "a bit
  off"). `proxy_verify` 156/156. Not committed.

## Warp and inventory, awarp, a silent Motley, /give count modifiers, 2026-09-26

- USER-REPORTED: a warp caught by the inventory opening "stay[s] warping
  forever". `_physics_process_inventory_locked` (inventory, chat, menu,
  character screen) never moved or timed the warp; it now ends it, like a hit.
- USER-STATED: "use awarp.ogg for all warps besides stock" (`_begin_warp`).
- USER-STATED: "motley is supposed to not make a sound when hitting while
  standing" (`Player.SILENT_GROUND_SWINGS`); its air spin keeps `pskeinspin`.
- USER-REPORTED: a Stonebow took only three of armor piercing, penetrating,
  bounce, range, and `/give kunai simultaneous simultaneous` gave one. A bare
  count-field name (Bounce, Simultaneous, Blasts...) took its MAX, and each
  step of a count field is its own modifier, so bare `bounce` spent two of the
  four. Now a bare count name is one step and repeating it adds one; the cap
  keeps the steps of a count field that fit (`ItemData.with_modifiers`), and the
  "ignored" message counts steps. Other bare names still take their max rank.
- Tests: `warp_probe` 107 (12 new; the inventory checks fail without the fix),
  `kunai_stonebow_probe` 141 (7 new), `skein_probe` 449, chat 130. Not committed.

## Elite Graveyard: speeds checked, bouts, missiles, berserkers, hit flash, 2026-09-26

USER-REPORTED "the lizards and seeking are too fast". Every speed was checked
against the solo captures (`egy_ai_speeds.py`): walk/run speeds and every shot's
launch speed already matched. What did not: lizards level with the target
CHARGED at run speed, where real ones move in bouts (short runs, pauses,
back-steps) and close in at 20..140 px/s (`LEVEL_BOUTS`, `egy_ai_bouts.py`);
missiles STEERED from launch, where real ones fly straight until the target is
within ~200 px, then turn and speed up. Also from the data: a berserker climbs
out of its dead mech (35 px up inside it, 34.6 px climb at 115.2 px/s, a leap
the way the mech faced). USER-STATED: EGY enemies, drones and armed
generators flash white when hit (`HitFlash`) and show their health
(`egy_readout.gd`; a size up from the squid's, over a lizard's chest, from the
user's example; generators show theirs even closed). `/numbers` turns every
health readout off or on -- EGY, SC squids and bosses, Hive -- through
`GameSettings.health_numbers` and the "health_readouts" group (saved).
`/set turrets` now allows one more a side (up to 5 8 8; the rows keep their
lines and spans, so the extras bunch in) and `/set seeking N` picks how many
top/bottom turrets fire homing missiles. `egy_verify` 197, chat 130. Not
committed.

## Elite Graveyard: drones, the swoop, napalm; items, chat, ground items, 2026-09-26

From the same solo captures, on the user's word that these "should be obvious
from the data": the engineer's DRONES were rebuilt -- they hang at their
engineer until the target is within 340 px, rise 120 px, then patrol 5.12 s
legs (76.3 px/s right, 78.1 left), climb at 45 degrees when the target is level
or above, pin against walls, and fire their bursts AHEAD (478 of 481), not at
the target (`egy_ai_drones.py`). At the SWOOP'S POSE 2 every lizard on the
floor jumps (gun lizards straight up to 96.9 px, shredders the way they face to
130.4 px) and those under the ship land on its ledges; lizards riding the
ledges DROP THROUGH them, mostly during swoops (`LEDGE_DROP_RATE`,
`egy_ai_ship_riders.py`). USER-STATED: NAPALM sticks to the ledge it lands on,
rides it and falls when the ledge goes. Ground items now vanish when the
player leaves a room (they hung off the scene root, which `_clear_map` never
touched). `/wildfire items` and `/duskwing items [slot]` list what each shell
can use (`/items` shows both); Ctrl+Up/Down scroll the chat through a kept
200-message history, faded messages included. `egy_verify` 172, chat 124.
Lizards "falling through platforms" was not a physics fall-through (two
170 s probes, 0 of ~850 rides; `egy_ledge_ride_probe`): it is the measured
drop, now built.

## Elite Graveyard: the solo AI data, and dropping through a rising ledge, 2026-09-26

The first `egy_ai_capture` logs (plugin 1.0.0; `~/Downloads/egy_ai_20260926/egy ai/`)
were read using ONLY the solo captures (no ally in the room at any moment: boss
21:05:31 and 21:34:50, twelve preboss visits). They replaced the watcher's
numbers in the game: attack reach and rates by relation (level: fires within
~40 ms of being able to), gun lizards stand within 300 px and run beyond (never
walk level), stand only when the target is far BELOW, shredders attack within
60 px with the punch/tail choice by distance (40 px), drops 24 x 24 at the dead
enemy's centre, gone after 15 s, medkit 10/193 and crate 11/193, and the spawn
acceptance by enemies alive (1.00 up to 34, 0.63 at 40..44, 0.16 at 50..54).
Cooldown floors were confirmed. Still open: what the entity limit counts (full
rooms react to deaths, yet one bay keeps spawning while others wait minutes;
the watcher's multi-player runs went to 227 alive), the ammo a crate gives
(1.1.0 records it), aggro exceptions. Scripts: `egy_ai_attacks.py`,
`egy_ai_drops.py`, `egy_ai_bays.py`.

**Drop-through while the ship rises.** USER-REPORTED: "still cant go down through
a platform while the ship is moving". The ledges move before the player each
frame, so at the moment Down + Jump is read the ledge top is already one tick
of rise above the feet; the swoop's end climbs ~3 px a tick and the player's
one-way probe rays started only 2 px up -- inside the ledge, where a ray sees
nothing. They start 8 px up now (reach below unchanged). `egy_ledge_drop_probe`
presses the real keys at ~250 moments of the fight (0 misses; 6 misses before,
all rising at 127+ px/s); `egy_verify` 136/136 drops with the real input at
180 px/s. Scripted `Input.action_press/release` land on the NEXT physics frame:
a release left in place cut the next test's jump short.

## Elite Graveyard: fighter-side capture, drops, generators, turrets, 2026-09-25

The boss is built (`research/docs/EGY_BOSS_MEASURED.md`; `egy_verify` 134/134).
This round: one fighter-side SBPE plugin replaces the Spark watcher
(`research/tools/sbpe/egy_ai_capture.py`, installed; `EGY_AI_CAPTURE.md` lists
the trials); lizard AI rebuilt from the watcher data (aggro ranges, attack
hazards, pacing, climbs; no jumping at a target above); health and ammo drops
(one per death, taken even when full, fall and ride ledges, drawn over the
player); closed generators walk- and shoot-through, armed ones walls
(USER-STATED); homing missiles and drone bullets upright (rotate off in the
data); panels only with the hitbox on them; `/set turrets L T B`; 2560x1040
removed from [V]; riders stay exactly on moving ship ledges (static bodies
updated the moment the ship moves; the fight runs before the player). The entity limit is not found in the watcher data: bays
stall individually -- ask for an `egy_ai_capture` run before modelling it.

## Balefire, Kunai, and Stonebow live-capture implementation, 2026-09-25

All three Godot items are implemented. Captures and measured versus inferred
details are in `research/docs/DUSKWING_ITEMS_CAPTURE.md` and
`research/docs/references/{balefire,kunai,stonebow}_capture_20260925/`.
Balefire uses `bskein` authored boxes and a target-following four-second fire
residue. Kunai is a Duskwing Secondary with six authored throw poses, four
base wall bounces, time-based flight, innate enemy penetration, and a 198 ms
throw cooldown. Simultaneous ranks allow two or three separate throws in
flight, with one Kunai launched per press. A bounced Kunai refunds its ammo
when caught by the player; a point-blank wall bounce passes through without
refunding. Armed generators are projectile walls for Kunai, bullets, grenades, and
boss shots; closed ones let everything pass (user, 2026-09-25). Stonebow is a Wildfire/Duskwing Main
with 160–240 damage, 450 speed, range/bounce/penetrating/armor-piercing
modifiers. The two focused probes are `game/tools/skein_probe.tscn` and
`game/tools/kunai_stonebow_probe.tscn`.

## Cleaner damage numbers, inventory keys follow the bindings, /heal, 2026-09-24

Four USER-REQUIRED changes:

- **The crit pink is lighter**: #DC348B, the user's #D61076 moved 15% toward
  white ("slightly lighter shade").
- **The outline is thinner and hard-edged**: `OUTLINE_PX` 6 -> 4 ("1 or 2
  pixels less"). The "blurry" was the rasteriser's grey anti-aliasing fringe,
  magnified by the window stretch. The damage-number font copy has
  anti-aliasing OFF, and the node samples with NEAREST. Three variants were
  rendered side by side at 1.5x (current, 4 + nearest, 4 + nearest + no AA);
  only the last had a clean edge.
- **The inventory cursor moves on the Left / Right / Up / Down BINDINGS**, not
  the raw arrow keys: `InventoryUI._nav_direction` reads `move_left`,
  `move_right`, `aim_up` and `crouch`. `tools/inventory_nav_probe.tscn` 12/12
  rebinds through `GameSettings.bind_key` and checks that the new key moves the
  cursor and the old arrow does not. Equip (A) and Drop (D) are still fixed
  keys; they are not in the request.
- **`/heal [amount]`** restores HP up to max. More than is missing sets max, and
  a bare `/heal` fills it. `chat_commands_verify` 107/107 (9 new).

`damage_verify` 90/92: the two DPS checks were already failing.
**`tools/settings_verify.gd` is broken on this branch**, and not by this pass:
it calls `GameSettings.bind_key(action, code)`, and bombard's `bind_key` takes
`(action, slot, code)`, so it errors on line 19 before any check runs.

## Stats are clicked and dragged, one stat at a time, 2026-09-24

USER-REQUIRED: "instead of k and l you click on the stat to change stats. this
should be not by mk but by the individual stat itself. make it click and
dragable." On the Character screen (C), a left press on a stat's five cells
sets THAT stat to the boost under the cursor. Holding the button drags it, and
the stat follows the cursor along its own row until release, even if the
cursor wanders onto another row. Left of the first cell is zero; past the
fifth cell is full.

- `StatBars.filled_at` is the inverse of the drawing formula (`divider_x`).
  Boost j of a cell is the strip between divider j-1 and divider j, so a press
  ON a boost fills through it. `row_at` and `on_cells` do the hit test. Labels,
  icons and values are not handles.
- `CharacterUI` handles press, motion and release in client px (local x 2,
  since UiSkin draws at HALF) and calls `PlayerStats.set_boost_filled`, which
  already existed. The mark still follows from the eight stats.
- **Superseded 2026-11-05** (USER-STATED: "make it so that stats can be changed
  during a mission"): stats and `/set mk N` now change inside missions too.
  Earlier: no stat changes inside a mission, the same rule `/set mk N` kept. `/set mk N` is still there for filling every stat to
  a mark at once.

`tools/stat_drag_probe.tscn`, **23/23**, pushes real mouse events. It checks
the mapping at its edges and on single boosts, one stat moving and no other,
the drag both ways and off the row, release, the label, a closed screen and
the Hive. A windowed run through `Input.parse_input_event` at a 1600 x 900
window (1.25x) also lands every click on its intended boost. Note for probe
authors: headless `push_input` must pass `in_local_coords = true`, or the
headless window's transform moves the event.

## Damage numbers get their depth: a real outline, and a size up, 2026-09-24

USER-REQUIRED, from a real-game screenshot set beside this build's: the figures
"feel like [they have] no depth ... there needs to be a bigger black line outside
and also the numbers need to be slightly bigger." `scripts/damage_number.gd`.

- **The outline was never the client's.** `NumberTexture(..., 2, ...)` puts a
  ring 2 client px wide on every side of each glyph. That was "halved" to
  `OUTLINE_PX = 1`, but Godot's `outline_size` is not a per-side width. It was
  rendered and scanned: HemiHeadBold at size 20 rings about 1 px at 4 and 3 px
  at 10, so 1 drew almost nothing. MEASURED off the user's screenshot: a
  settled "31" is 14 px tall, with a 2 px white stroke and a 2-3 px black ring,
  so the ring is as thick as the stroke. In-game at 1.5x window scale that is
  **6** at size 10. 4 and 5 were rendered and stayed too thin.
- **The ring scales with the pop.** The client scales a pre-rendered texture,
  so its ring grows and shrinks with the glyphs. `_draw` multiplies the outline
  by `size_multiplier()` the same way it does the size.
- **Each digit has its own ring.** The reference shows a gap between the rings
  of neighbouring digits. At zero spacing they fused into one slab, so the font
  variation now carries `spacing_glyph = 1`.
- **Every size is up 2** (self figures 8 -> 10), USER-REQUIRED "slightly bigger".
  It also matches the screenshot: a settled digit there is 0.15 of the
  character's height, against 0.16 at size 10 and 0.13 at size 8.
- **A crit is bigger: size 14 against 10.** USER-STATED: "crit dmg numbers
  should be bigger than the normal damage number". This reverses the older
  "same as other hits js the color" reading. MEASURED off the same screenshot:
  the pink crit's glyph core is 19 px tall against 14 for a settled hit, a
  ratio of 1.36. The ring grows in the same proportion (`OUTLINE_FOR_SIZE`),
  and the pop curve is still shared.
- **NOT changed: the crit colour.** The screenshot's pink "140" samples at about
  (248, 0, 128), brighter than the USER-SUPPLIED `#D61076`. The hex was given as
  exact, so it stays until the user says otherwise.

`research/artifacts/damage_number_depth_compare.png` shows three panels: the
real game, the old build and this one. `damage_verify` is **87/89**, with one new
check and the same two DPS failures as before. `damage_number.gd` has zero drift
between the two trees.

## The Star Cathedral recreation now runs the generators, 2026-09-22

Every item of [`SC_BOSS_MEASURED.md`](SC_BOSS_MEASURED.md) §11.9 is closed in
`game/scripts/`, each against a measurement — the numbers the work needed and
did not yet have were read out of the raw recordings and are §11.10.

- **Yellow balls**: the two-command generator (random sideways and upward
  speed, an upward pull from {6..10}, flipped to a downward one at ~1.53 s);
  blocktype 4, so they go up through the pieces and die on the floor (or on the
  solid ledge / halves). The old `SURFACE_MASK` death is gone.
- **Formations** are built fresh by `sc_formation_gen.gd` from parameters that
  `research/tools/sc_boss_emit_formations.py` measures and writes into
  `sc_formations.gd` (the 91-instance library is gone). The arrow turned out to
  be an exact rule — column groups of 14, 8, 4, 3, 1 pieces, each half the
  height of the last — and the bottom cloud is the same thing on its side.
- **Slots are paired at random**; the sides keep each piece to its own side.
- **Route**: four corners, each with its own drawn offset (3 612 paths). The
  "±20 – 28 lpx per piece" in the old §11.5 had no source and is replaced.
- **Squids wander** (59.6 lpx/s, a per-squid turn); markers fly exactly 2 s to
  per-hand spots (78 % cross). **Hoppers** pick a direction and keep it, walk
  off the formation to the floor, and are removed there at ~10.6 s of age —
  newly read out of the 44 server-removed hoppers (all on the floor, 40 of
  them at 10.54 – 10.65 s). Their ground ray was also lengthened: at the
  312.5 lpx/s fall cap it could tunnel through a piece.
- **Split particles**: 294 / 146 + 146 / 460 – 546 with the measured `vel` law.
- **Halves** drift a straight 110 – 117.5 lpx, then rise to random spots.
- **Nova** 129 bullets of 1.25 s; circles generated, base period 15 000 ms
  over the phase multiplier. Per-kind laws for rshot, plinkos, the aimed gshot
  (damage 0, drawn flight time), scream, bomb, bits.
- **Summon gaps** are drawn from per-phase measured deciles (the old uniform
  draw over each range pushed the medians off by up to 0.7 s). The recorded
  **phase-5 median is 2.86 s, not 2.37**: re-read on each run's own phase 5
  (rumble to kill); the old bins ran past the kill. `SUMMON_MEDIAN_BY_PHASE`
  and `sc_fight_verify` now use 2.86.

New check: `tools/sc_mechanics_verify.tscn`, 107 distribution checks against
§11 (and a guard that fails the run if a section aborts; a same-seed replay
check, since every draw now comes from a seeded stream). `sc_fight_verify`
gained a whole-fight particle count (recorded ~1 050 – 1 130). The arena,
room, art, fight and stage suites pass; `tools/sc_verify.tscn` was already
broken before this work (it reads the retired overlay room's
`SC_ONE_WAY_RECTS[0]`, errors, and never quits).

Flagged in the code, NOT filled in: plinko gravity and restitution
(placeholders), the squid's leg rule and wall behaviour, the hopper's choice of
direction, how the aimed gshot picks its point, the re-split cutting rule, and
whether x and y inside the region shapes are independent. Phase HP and squid
caps stay COMMUNITY (§9).

## The Star Cathedral boss is a set of generators, 2026-09-22

USER-STATED, and it is now the standard for this boss: "the task when creating
the boss is not to copy what happens by tracking the paths and just putting
them in the godot, but finding out the actual mechanics ... and the parameters
by which it randomizes their paths. This is the kind of way we will do
everything."

`sc_boss_recorder.py` (still called **version 2**, USER-CORRECTED) was extended
to collect what that needs, and the nine existing recordings were re-read with
it. The findings are [`SC_BOSS_MEASURED.md`](SC_BOSS_MEASURED.md) §10 and §11,
pooled numbers in `references/sc_boss_mechanics.json`, the client structures it
had to decode in [`SBPE_CLIENT_MODEL.md`](SBPE_CLIENT_MODEL.md) §11, how to run
it in [`SC_BOSS_RECORDER.md`](SC_BOSS_RECORDER.md).

What matters most for the recreation, all MEASURED:

- **The yellow balls arc and fall to the floor.** Two server commands: launch
  with a random sideways speed (uniform ±10 000 units), a random upward speed
  (uniform 10 000 – 20 000) and an upward acceleration from {6..10}; then
  ~1.53 s later the same speed with gravity from {6..10}. They carry
  `blocktype 4`, so the one-way platform pieces do not stop them. **37 % of
  them in the recordings were deleted by players** (ironclad shields) — that
  interference, not the boss, is what the recreation copied when it made them
  die on the platforms.
- **Pieces are sent to formation slots in shuffled order**, not to the nearest
  slot. The exception is the sides, where each piece keeps its own side.
- **Formations are generated fresh every time** — no two of the 91 recorded
  instances share a slot. Arrows sit on columns 16 lpx apart, the bottom cloud
  on rows 16 lpx apart, the phase-5 line always from x = 464 at y = 1120.
- **Squids never chase** (heading toward the nearest player ~0.15 at every
  distance); they wander at 53 – 66 lpx/s and their shots aim at where a player
  is, at 152.9 lpx/s. Markers fly 2.0 s from the hands and cross sides 78 % of
  the time.
- **The re-split is a cascade**: the scream wave re-cuts each piece it touches,
  and a piece made that way can be touched again.
- **Everything is on the boss's own clock** (`posetime`): phase 1 opens at
  30.00 s to within a frame.

§11.9 listed what `game/scripts/` still had wrong against this: the balls, the
slot assignment, the formation library, the squid chase, the hopper facing, the
missing split particles and the fixed half positions. All closed — see the
entry above.


## Weapon crit stops leaking onto the character, 2026-09-04

USER-REPORTED: "when weapons have crit modifiers, they only affect that weapon,
different from accessories." The full spec is in
`START_NEW_CONVERSATION_PROMPT.md` under "WEAPON CRIT IS THE WEAPON'S".

`PlayerStats._sum_equipment_value` summed a property across all six equipment
slots, and both crit getters used it, so a Warp that rolled Crit Damage +2x
raised the CHARACTER's multiplier -- the Skein in the same loadout crit for it,
so did the guns and the thrown Second, and the Character screen printed it as
though the character had improved. Thirteen items carry weapon crit today (six
Warps, seven Skeins); the fix is slot-based, so anything added later is covered.

- `PlayerStats.CHARACTER_STAT_SLOTS` = `mobility`, `body`, `implant`.
  `_sum_equipment_value` takes an optional slot filter and the two crit getters
  pass it. Every other stat still sums all six, which is correct.
- `DamageGenerator.with_weapon_modifiers(item)` adds the attacking weapon's own rows
  at the attack; `from_item` chains it, and it refuses a non-weapon so an
  accessory cannot be counted twice. `ItemData.is_weapon()` defines the split.
- The Blast is the one path that needed hand-wiring, because its range comes
  from the effective blast stats rather than the item: `BlastCluster.configure`
  takes an optional `source: ItemData` and `Player._spawn_blast` passes the
  equipped Special. Projectile explosions already inherit the projectile's own
  generator, so they needed nothing.
- `damage_bonus` follows the same rule -- USER-STATED in the same breath, "the
  damage multipliers and crit multipliers for WEAPONS only apply to the SAME
  weapon". It changes no number today (no weapon carries one; it is an accessory
  modifier) and exists so the rule holds by construction.
- `armor` deliberately does NOT: nine Second-slot items can roll it, and armour
  is not a property of an attack, so a weapon's Armor row is genuinely the
  character's. The filter is for ATTACK stats only.
- **The inventory screen's left panel** follows for free -- `get_status_rows`
  reads the same getters -- and `tools/weapon_crit_shot.tscn` photographs it four
  ways so it stays that way. `research/artifacts/weapon_crit_panel.png`: bare,
  +Motley, +Warp all read +0% / 0% / 1.4x; +accessory reads +25% / 5% / 3.4x.

Worth knowing: the item names already encoded the rule. An accessory's roll is
"**Base** Crit Chance" / "**Base** Crit Damage"; a Warp's and a Skein's are plain
"Crit Chance" / "Crit Damage". The decompiled note on `DamageGenerator.from_item`
("crit is a PlayerCharacter StatVal") describes the ACCESSORY half only, and its
old headline had by then caused one bug in each direction; it carries both
readings now.

Verification: `damage_verify` **86/88** with 20 new checks in
`_verify_weapon_crit_is_local` (the two failures are the pre-existing DPS ones
below), `skein_probe` 415/415, `duskwing_verify` 170/170, `warp_probe` 95/95,
`implant_verify` 135/135, `travel_verify` 61/61, `audio_verify` 38/38,
`chat_commands_verify` 98/98, and zero drift between the two script trees.

## The Motley, and leech loses the spin, 2026-09-03

The first EXOTIC Skein and the first item on the rig's `pskein` block. `/give
motley`. The whole spec is in `START_NEW_CONVERSATION_PROMPT.md` under "THE
MOTLEY"; this is the short version.

- **Damage 35-55, Spin Time 600, four modifiers** (Crit Chance, Crit Damage,
  Leech, Spin Time -- no Extra Hit), off the wiki row the user photographed.
  Family `pskein`, character map `pskein2`, loot clip `loot-pskein2`, sounds
  `duskwing/pskein.ogg` and `pskeinspin.ogg` (the standing swing has since been
  made silent, USER-STATED 2026-09-26; see the top entry).
- **One attack lands three hits, in the air as well as on the ground.** New
  `ItemData.melee_hits`, distinct from the `extra_hit` modifier: the modifier is
  `FlailAttackAction`'s alone, this is the item's and both flail actions honour
  it. A 600 ms spin lands 18 where a standard Skein lands 6.
- **Its swing is SIX authored frames, 396 ms**, where every other family's is
  four and 264 -- the only structural difference between the four blocks, and
  measured off the capture as a 24-tick cycle repeating with no gap. Nothing
  declares the length: it comes off the state's own `duration_ms`.
- **Frame 0 is armed** (a windup box behind the caster), where every standard
  Skein's first frame is empty.
- **Its spin is three concentric boxes, but not the stock's three** -- 59.5 x 41,
  47.5 x 53.5 and 34 x 63.5 against 61 x 35.5, 49 x 49.5 and 32 x 58.5.
- **LEECH IS NOW THE STANDING ATTACK'S, on every Skein.** USER-STATED: "items
  with leech only leech with standing attacks, not with spinning." This
  supersedes the previous pass's reading and the probe check that asserted it.
  `Player._begin_skein_spin` latches the total at zero.
- **The art pairing is the reverse of every other Skein.** The `pskein` block's
  own default parts draw the POLYCHROME; `pskein2` substitutes the Motley into
  them. So the Polychrome is one `_define` call away and needs no art work --
  only a stat row, which the wiki capture in hand does not cover.

Both new captures are in the repo at `docs/references/motley_debugboxes_*.mp4`.
The scale was FITTED off the rig's own up-swing boxes (5.7803 px/logical at the
original resolution, rms 0.155 logical px over twenty equations) and the forward
swing, down swing and spin were then PREDICTED from it -- eighteen frames, worst
edge error 0.81 logical px. That method is cheaper and more self-checking than
scaling off map geometry when the rig already holds the authored boxes.

Verification: `skein_probe` **415/415** (168 new), `duskwing_verify` 170/170,
`audio_verify` 38/38, `chat_commands_verify` 98/98, and the commented/runtime
parity check at 48 files, zero drift.

**Pre-existing and NOT fixed here:** `items_verify` is 337/344 and
`tooltip_modifier_verify` 21/22 on this branch, all eight failures on the exotic
BLASTS -- `Armor Piercing` vs `Armor Pierce: +100%` and
`blast_side_recoil_speed` 270 vs 200. The section below says both probes were
green at 349/349 and 22/22 after that pass, and `items_verify` has 344 checks
here rather than 349, so the probe files did not come across the branch move with
the code they test. That is a merge gap, not a regression, and it is untouched.

## Restored bug-fix pass after upstream pull, 2026-09-03

The user pulled a newer branch that did not contain the latest Wildfire/Home
fixes. They have been reapplied without disturbing the branch's in-progress
Duskwing/Skein changes:

- Home chests are six slots in a 3 x 2 grid, exactly one per authored light;
  the stash panel and navigation use the same capacity.
- Up + Down cancel before both stance and weapon aim are chosen, so holding D
  with both arrows stands and fires forward.
- DPS is the rolling sum of post-mitigation damage in the immediately preceding
  one second, not an encounter-long average.
- Every armor-piercing modifier displays the qualitative text `Armor Piercing`;
  its internal numeric strength is no longer printed.
- A grounded Blast now spends the ordinary cast allowance. Forceful Blast and
  Fireform form 1 therefore get exactly one air follow-up after a ground cast,
  while a jump-first sequence still gets both airborne casts.
- `Screen Recording 2026-09-02 at 1.38.24 PM.mov` is a fixed-camera Home capture.
  The room's authored geometry confirms 2.000 capture px/logical px. Three
  alternating Forceful/Fireform side casts fit 267-277 logical px/s horizontally
  and their hop timing/height fits 175 logical px/s upward, so both items now
  carry the rounded source values `blast_side_recoil_speed = 270` and
  `blast_side_hop_speed = 175`. The starter Blast keeps its 150 / 114.6775
  controller fallbacks.

Verification is green: `chest_verify` 31/31, `damage_verify` 70/70,
`down_fire_jump_probe` 11/11, new `air_blast_probe` 13/13, `items_verify`
349/349, `tooltip_modifier_verify` 22/22, `blast_facing_probe` 26/26,
`blast_throw_probe` 4/4, `hud_health_probe` 10/10, a 180-frame headless boot,
and the runtime/commented parity check (7 touched script pairs, zero drift).

## The Duskwing warp, re-measured from scratch, 2026-09-01/02

Four passes on a mechanic that was already in the build. The mechanic's rules
were right; almost every NUMBER attached to them was wrong, and so was the whole
shape of its animation. The full spec now lives in
`START_NEW_CONVERSATION_PROMPT.md` under "The Duskwing Warp"; this is what
changed and why.

**The scale was wrong three separate ways, and everything downstream inherited
it.** Each pass scaled its capture by assuming some other constant, and each
assumption failed: "the frame's full width is the 1280 canvas" put
`duskwing_hitbox.png` at 1.5 when it is 2.005 (the layout runs off both edges of
that capture, so 1919 px shows about 957 logical px); "the green debug box is
`duskwing_standing_size`" put the 2026-09-01 clip at 1.125 when it is 1.500; and
template-matching one capture into another put the 2026-09-02 clip at 1.496 when
it is 2.000, the search range never even reaching the answer. **The Home map's
own geometry is exact and assumes nothing** -- `Rect2(191, 313, 449, 16)` for the
main platform, `y=152` for the roof's inner face, `y=568` for the floor's. Three
independent gaps per capture, agreeing to 1%. That is the method now, and it is
written into the traps list at the top of the prompt.

**`duskwing_standing_size` was itself a casualty: 18 x 42 -> 14 x 32** (crouch
18 x 28 -> 14 x 21). Four independent sources: `duskwing_hitbox.png` at its true
2.005 gives 13.5 x 31.4, the 2026-09-01 clip at 1.500 gives 14.7 x 32.0, the
authored `assassin` idle ART is 33.0 logical tall, and the authored locomotion
vul box is 32.5. The art settles it -- a 42-tall box on a 33-tall character is
not a hitbox -- and Wildfire calibrates the relation, its `soldier` idle art
being 38.0 tall against the established 16 x 36. This is a gameplay-visible
change beyond the warp and NOTHING else was re-checked against it; see "Next
task" in the prompt.

**Travel speed is proportional to the Speed stat, at 1.954 px/s per point.** It
took a second capture at a DIFFERENT Speed stat to turn this from a reading into
a measurement. The 2026-09-02 clip (60 fps verified, user-confirmed stock Warp)
runs a steady 14.0 capture px/frame for 23.1 frames -- 420 logical px/s over 384
ms, and 384 ms is the stock 380. The 2026-09-01 clip at a Speed-modified 320
gives 632 px/s. 420/220 and 632/320 land on the same constant; the affine
locomotion map cannot produce that ratio at all. The check that ties it down is a
number nothing was fitted to: the same body track has the caster WALKING at 165.8
px/s, which through the project's own movement map is a Movement stat of 35.7 --
and Duskwing MK II's Speed is 35, i.e. 164.5. A stock warp covers 163 px in its
380 ms, a bit over a third of the main room's interior.

**The down warp is 67 degrees below horizontal, not 45.** Slope 0.4238 dx per dy,
four casts, both facings, spread 0.002. A 45-degree dive covers 2.36x the ground
per unit of drop that the reference does, which was the most visible way the old
warp did not move like the video.

**The hitboxes are the purple debug boxes, at 1.500.** One box for a side warp,
69 x 14, centred on the body's centre and TRAILING it by 22.3 px -- a trailing
box is what "damages enemies passed through" needs, since the caster has already
left them by the time a frame is drawn. Two for a dive, a T under the body: 15 x
19 at (+/-5.7, 0) and 43 x 15 at (+/-8, +9), with the body box curling to exactly
half its standing height. With the corrected body constant the build's computed
boxes land on the game's own drawn boxes to within a pixel.

**The animation was built out of pieces, and the rig already had it finished.**
The first pass kept locomotion running and drew the standalone `warp` streak clip
over it, spun onto the cast with `rotation = velocity.angle()` -- which for a
left warp is PI and draws the art upside down. `assassin` carries two
purpose-built warp states with body, comet trail and burst ring all baked in:
**state 10** (param 69, 16f/2000ms) for a left/right warp and **state 12** (param
77, held) for the dive, with **13** `downend` as the landing. Both were rendered
out of the shipped atlas in python and matched against the footage -- state 10
over the clean browser capture reproduces the frame outright, and state 12 was
fitted by searching rotation and offset together, best match +4 degrees, i.e. the
dive pose plays AS AUTHORED at its own ~46 degrees and is not turned onto the 67
degree travel line. That method (parse `base.m.bpb`, sprite table from
`Page.sprites` in file order, `rotate * scale * (offset + pixel) + part.xy`, all
four `base.m0.<page>.png` atlas pages, the clip's own character map) is written
into the prompt because it is reusable and because loading only two of the four
pages produced silent blank renders that nearly sank it.

**Then USER-REPORTED: "when the player warps on the ground it looks like they're
running."** The pose was being held by the animator's action timer, and a warp
carries several times the caster's top ground speed, so the instant that timer
lapsed `_choose_key` fell through to `absf(velocity.x) > 1.0` and picked the RUN
cycle. It hangs off `_warp_key` now, a flag the warp owns, with no timer in the
path. Two more real defects came out of the same look: `_try_warp_input` ran
mid-`_physics_process` and let the rest of the frame carry on as a walking tick
(wasting the warp's first frame and, on a dive, letting the crouch handler undo
the curled hitbox), and the warp moved by `move_and_slide`, which snaps to floors
and projects along slopes and so quietly delivered less ground than the velocity
asked for. It owns its cast frame now and moves by `move_and_collide`, asking for
the whole step and inspecting what stopped it.

**Stats, per the user:** the stock Warp is 220/380 and takes NO modifiers at all;
every tier warp is 240/400 with +80 Speed, +100 ms Time, +1 Air Warp, +5% Crit
Chance, +2x Crit Damage. The Duskwing now starts holding the stock Warp, granted
into its own shell loadout so a save is never overwritten.

**Not verified:** github.com is blocked from a cloud session, so there is no
Godot to run and every probe touched across these four passes is updated but
UNRUN. What was verified: both script trees identical after comment-stripping,
the boxes against the capture, and the rendered clips against the footage.

## Hive's stage timer and death, the sidebar's font, and EGY's shutter, 2026-08-29

**A visible timer for each stage.** USER-REQUIRED: "add a visible timer for
each stage in hive. Put it next to the damage number in the centre of the boss
in a slightly different color. Remember each stage takes 15 seconds, so the
boss should be able to be defeated within 1 minute." A stage ends on BOTH
conditions -- its 20,000 spent AND its fifteen seconds run -- and the readout
over the boss only ever showed the first. `HiveBoss.Readout` now draws two
figures: the damage number as before, then `readout_timer_text()`, the stage's
remaining seconds to one decimal with an "s" ("15.0s" .. "0.0s"). It counts
DOWN rather than showing `stage_elapsed`, because what the player needs is the
same thing the boss needs -- how long until this stage CAN end -- and it floors
at zero for the same reason the number does.

The PAIR is centred on the boss, not the number: "15.0s" and "9.8s" are
different widths in HemiHeadBold, so centring the number and hanging the timer
off it would have walked the whole readout sideways once a second. Colour is
`readout_color().lightened(0.45)` -- derived rather than a constant, so
"slightly different" holds against BOTH phases (teal 60,193,152 -> 148,221,198;
gold 243,193,81 -> 248,221,159) instead of against whichever one a fixed second
colour was picked next to. `READOUT_GAP_PX = 6.0` between them.

**The one minute was already the constants, and is now visible.**
`STAGE_COUNT` 4 x `STAGE_MIN_SECONDS` 15.0 = the 60 s floor; nothing changed to
get it. `STAGE_DAMAGE` stays at the MEASURED 20,000 a stage -- the figure read
straight off `Wildfire Hive solo.mp4` resetting to exactly 20000 -- so whether a
given loadout actually clears a stage inside its fifteen seconds is a damage
question, not a timing one. The probe now states the 60 s floor as a check.

**Death retires what it put in the air; it does not delete it.**
USER-REPORTED: "when the hive is defeated, all of the bullets and residue and
stuff shouldn't just dissapear." `HiveBoss._die()` walked both groups calling
`queue_free()`, so every bullet in flight and every patch on the floor was cut
out of the frame on the tick the boss went. It now calls a new `dissipate()` on
each, which plays that thing's OWN authored ending -- `hive/bullet/pop`,
`hive/shard/pop`, the 528 ms `hive/residue/fade` -- and frees the node when it
finishes.

**And nothing can hurt the player after the kill.** USER-REQUIRED, alongside the
above: "the player shouldn't be able to be damaged once the boss is dead." The
old code satisfied this by deleting the sprites, which is exactly what broke the
request above, so the two are pulled apart. `dissipate()` also DISARMS:
`HiveProjectile._disarmed` short-circuits `_touch_player()` (on top of
`_finish()`'s existing `set_physics_process(false)`, so a retired bullet also
cannot travel, split, or leave residue), and `HiveResidue._disarmed` skips its
damage test in `_physics_process()`. The boss's own contact damage already
stopped on `_dead`, and nothing else in the hive room calls `take_damage` -- so
from that tick the arena is inert while it empties itself out. A residue whose
art failed to load frees immediately instead of sitting armed-but-invisible.

**The STATUS sidebar's row labels were the wrong typeface.** USER-SUPPLIED, a
side-by-side of the real panel and this build's. The twenty-second pass read a
rule off `stat_bars.gd` -- "any section header or field LABEL is Hemi, the value
beside it is Tenby" -- and applied it to `InventoryUI` as well, adding a `hemi6`
style for these rows with its own admission that the size was "unverified
against a reference capture -- revisit if a capture ever shows this panel". One
does now, and it shows the labels in the SAME condensed Tenby as the values
beside them. `_draw_status_panel()` is back on `tenby8`, which is what it drew
before that pass, and `hemi6` is deleted from `BitmapTextRenderer._styles` as
its only call site.

The column positions agree, and always did: label column x=21, value column
x=80, and the widest label ("Movement Speed:", 57.5 px at tenby8) ends at 78.5.
A 59 px budget that the longest label fills to within a pixel and a half is a
budget measured WITH this font in it. All twelve labels fit; tenby9 (64.6 px)
does not. The Character screen's own split is untouched and was never in doubt;
what it does not do is carry to every other screen. The section headers
("NAME"/"STATUS"/"INVENTORY"/"SELECTED", `hemi9`/`hemi12`) and the equipment
slot names (`hemi8`) are LEFT on Hemi -- the supplied capture is cropped to the
stat rows and says nothing about them.

**EGY's garage shutter was jammed into the corner.** USER-REPORTED, alongside
the boundary complaint below: the shutter is "in the wrong place".
`GARAGE_LEFT_INSET` was 16.0, which put `hulk.bossgateclosed`'s authored left
edge exactly on the inner face of the 16 px left wall. MEASURED off
`docs/egy_room_boundary_reference.png`, which contains the shutter itself and so
carries its own ruler: the clip is 239.0 logical wide over 308 capture px, i.e.
**1.278 capture px per logical** (its height agrees at 1.271). The wall's inner
rule is at x 1345.5, the shutter's own left edge at 1376 -- 30.5 capture px,
**23.9 logical, i.e. 24** within the blur on a compressed video edge. So the
shutter stands 24 clear of the wall's inner face, 40 from the room's origin. The
clip is opaque to its bounding box on that side (checked column by column), so
the edge in the capture IS the edge of the art.

It also now stands on the **room's** floor rather than on the boundary art's.
`_place_garage_door()` took the floor surface as `_bounds.end.y` minus the
HORIZONTAL_CLIP's own thickness, which is the same number only by coincidence --
`bossledge` state 1 happens to be 16 logical thick, the same as `Room.EGY_WALL`.
The boundary art is under active correction, and a shutter that floats or sinks
the moment it is replaced would be a second bug introduced by fixing the first.
`egy_verify`'s two shutter checks follow: `position.x` is 160.0 (the 40 plus the
clip's authored half-width) and `position.y` stays 960.16.

**EGY's boundary is still the rejected intermediate, and the piece is still not
identified.** The user re-reported it: the ceiling and floor use "a very wrong
texture", the right wall is correct. Confirmed: `hulk.bossledge` state 1 is the
bright orange-and-green hazard ship platform and it is on ceiling, floor AND
left wall; the right wall is `hulk.bwall` and stays. What is now MEASURED off
the reference capture, and written into `egy_decor.gd`'s header so the next
attempt starts from numbers rather than adjectives:

- The band is **~40 logical thick** (39.9 measured on the ceiling, 39.1 on the
  left wall -- the same construction, profiled on both).
- Outside to inside it layers **green moss, navy/teal, a bronze chain, a pale
  cyan rule**, with the cyan rule as the inner face.
- The interior begins at logical 16 (`EGY_WALL`), so the band covers the wall
  and **hangs ~24 logical outside the room bounds**. It is not a 16 px strip
  laid on the wall, which is what the intermediate assumed.
- It **tiles on 48 logical**: autocorrelating the bronze chain peaks at lag
  62-63 capture px (48.5-49.3 logical), the next peak under a seventh as strong.

Ruled out this pass, on top of the earlier pass's orphan sprites 29 and 47: none
of Hulk's 66 orphan sprites is this band (all rendered and inspected); `hulk-s`
holds only `background` and small FX; `base`'s `loot-*elites`/`loot-sledge*` are
loot items despite the names; and **no clip in any shipped set** is ~40 logical
thick on a 48 logical repeat. The `Wall` records (`hulk.external`,
`hulk.internal`, `hulk.ledge`, `hulk.wall`, `hulk.wallcp`) are collision-type
IDs, not art -- so the boundary is most likely assembled by a tile system whose
sprite mapping is not in the `.bpb`, and finding it means finding that mapping,
not guessing another clip name. Two guesses have been rejected already; do not
install a third.

Verification: `tools/hive_boss_probe.gd` gains a `_check_stage_timer()` suite
(open/count-down/floor/never-negative, both phase colours, that the timer is not
the number's own colour, the 4 x 15 s floor, and that it ticks off the boss's
own clock) and a reworked death block that stages the kill with a bullet in
flight, a residue on the floor, and the player standing in it: both survive the
tick, both are disarmed, the player takes nothing for 333 ms of the fade, and
both are gone once their endings finish. The old "nothing of its is left in the
air" assertion, checked one tick after the kill, was the same thing as asserting
the pops never play; it now runs after those endings have played out. Godot is
not available in this environment, so the suites were NOT run -- the two script
trees were verified identical under comment-stripping and the changed files pass
a structural parse check.
## Air side blast follows through with the hop (no flat glide), 2026-08-29

USER-CORRECTION of the pass below. The hop was right but the AIR side cast was
pinned into a flat GLIDE at the launch height (gravity suspended after the hop
returned), and the user reported that: the air cast "should NOT have my character
frozen sliding like that, it should follow through with the hop ... the general
movement is good right now just that the side blast in the air doesnt have the
correct animation and hop ... more of a visual thing than affecting gameplay."

So the whole `_blast_flat_lock` gravity-suspension is removed. A side cast now just
assigns the horizontal recoil and the upward hop, and ordinary gravity integrates
the hop as a normal arc -- up-and-back and then FALLING THROUGH -- the same air or
ground. The horizontal recoil still stays frozen for the lock, but only because the
control lock owns velocity.x (`_apply_horizontal_motion` returns early); the
vertical is never frozen. A grounded side cast still lands as the hop comes down,
which ends the lock. Nothing else changed: the recoil (150), hop (114.68), split
vertical speeds (down 330 / up 235), one-blast-per-tap, and land-to-free all stand.

The blast pose is unchanged -- a side cast uses the one `blast/horizontal` pose air
or ground (there is no air-specific side pose in the BPB set); the "wrong
animation" the user saw was the flat glide making the caster look static instead
of arcing through the hop, which the follow-through fixes.

Verification, all green: `items_verify` 329/329 (the flat-lock assertions dropped;
the hop + recoil + split-vertical checks stand), `blast_lock_trace` 6/6,
`bomb_jump_probe` 4/4, `blast_throw_probe` 4/4, `blast_jump_probe` 6/6,
`blast_facing_probe` 17/17, `down_fire_jump_probe` 8/8, `hurt_probe` 57/57,
`damage_verify` 68/68, `soidal_verify` 16/16, plus the 180-frame headless smoke
with no script errors. Both source copies are code-identical after re-strip (921
lines). Traced: the air side cast hops up ~9 px, returns, and keeps falling under
gravity while the horizontal recoil stays frozen for the whole lock.

## Side blast hops again; vertical casts split and retuned, 2026-08-29 (video; the air GLIDE here was corrected by the pass above)

USER-SUPPLIED a screen recording of the REAL StarBreak client
(`~/Videos/2026-08-29 14-49-02.mp4`, USWest server) as the reference, and it
corrected the flat-slide pass below. Extracted with a bundled ffmpeg + a
numpy/PIL tracker (camera motion cancelled by FFT phase-correlation). What the
video settles: blasts are **constant-velocity, no-gravity "set animations"** (a
clean vertical launch held a steady speed, not a decelerating gravity arc), and
the side blast recoils OPPOSITE the arrow. Exact px magnitudes were NOT reliably
extractable -- the fast sprite plus camera-follow breaks the tracker at the blast
frame -- so the magnitudes below are user-approved ESTIMATES, exposed as tunable
exports for the user to dial in.

Changes to `Player` (both `game/scripts` and `scripts_commented`, verified
code-identical after re-strip, 934 lines each):

1. **The side blast HOPS again, as a set animation.** It launches an upward hop
   (`blast_side_hop_speed`), arcs it up-and-back to the launch height under gravity,
   then pins velocity.y to 0 and glides flat for the rest of the lock -- the same
   grounded OR airborne (grounded lands as the hop returns, which ends the lock).
   This replaces the previous perfectly-flat slide, which the user reported as
   broken ("no hop") and too far. Shape confirmed by the user: "small up-and-back
   arc" then glide, gravity resuming at the animation's end.

2. **Side blast is a little less far.** `blast_horizontal_recoil_speed` 175 -> 150
   ("goes a little bit too far").

3. **The vertical casts are split into two speeds.** `blast_vertical_recoil_speed`
   (DOWN cast / bomb jump) 285 -> **330** ("pushes you too short up"); new
   `blast_up_recoil_speed` (UP cast down-push) = **235** ("pushes you down too
   fast"). Both keep the gravity-arc mechanism; exotics still override the down
   throw with their own 362. Bomb-jump apex accordingly ~86 px (was ~64-73).

4. **One blast per arrow tap** (`blast_repeat_while_held = false`) and **landing
   ends the control lock** carry over unchanged from the earlier passes today.

TUNABLE EXPORTS the user is dialling in by feel: `blast_horizontal_recoil_speed`
(150), `blast_side_hop_speed` (114.68), `blast_vertical_recoil_speed` (330),
`blast_up_recoil_speed` (235). All in the Blast category of `scripts/player.gd`.

Verification, all green: `items_verify` 333/333 (blast block rewritten to assert
the hop + flat lock + split vertical speeds against the exports), `bomb_jump_probe`
4/4 and `blast_throw_probe` 4/4 (apex expectations raised to the tunable down speed,
marked user-directed feel superseding the footage 64-73 px), `blast_lock_trace` 6/6,
`blast_jump_probe` 6/6, `blast_facing_probe` 17/17, `down_fire_jump_probe` 8/8,
`hurt_probe` 57/57, `damage_verify` 68/68, `soidal_verify` 16/16, and the 180-frame
headless smoke with no script errors. Traced tick-by-tick: air side cast hops
up-and-back then glides flat then gravity resumes; ground side cast hops and lands
free; bomb jump apex ~86 px; up cast pushes down at 235 then accelerates.

## Side blast is a flat set-animation; one blast per arrow tap, 2026-08-29 (SUPERSEDED by the video pass above)

USER-REQUIRED, refining the landing fix below. "the blast is more like forcing
the character to move the opposite way. its like a set animation. it doesnt
depend on if in air or whatever ... when i blast to the side in the air, i will
move only to the side with no downwards gravity at all until the animation
finishes. and also 1 blast per input ... each tap of arrow key should only result
in 1 blast."

Two changes to `Player`, in both `game/scripts` and `scripts_commented` (verified
code-identical after re-strip):

1. **A SIDEWAYS cast is now a flat, gravity-free forced displacement.**
   `_apply_blast_recoil` pushes the caster away from the cast at the measured
   175 px/s, sets `velocity.y = 0`, and arms a new `_blast_flat_lock`. While that
   flag and the 462 ms control lock are up, `_physics_process` suspends gravity and
   pins `velocity.y = 0`, so the caster travels in a straight horizontal line --
   identical grounded or airborne -- and only begins to fall when the animation
   (the lock) finishes. The old grounded 11 px hop (`blast_ground_horizontal_lift_speed`)
   is retired; that export is now unused, kept only for the record. Vertical up/down
   casts are UNCHANGED: they never arm the flat lock and still arc on gravity, so
   the bomb jump is untouched (`bomb_jump_probe`, `blast_throw_probe` still match).

2. **One blast per arrow tap.** `blast_repeat_while_held` is now `false`, so holding
   Shift + a held arrow fires exactly once instead of re-firing every 600 ms
   cooldown. Holding Shift is fine; each fresh arrow edge is one blast, and a
   deliberate second tap past the cooldown still fires. (This also stops the
   HOLD-Shift-Down-Space bomb-jump chain, which is the same rule applied to Down.)

`_blast_flat_lock` is cleared wherever the control lock is (`_update_timers` when it
reaches zero, the landing branch, `_cancel_actions_for_hit`, `_reset_player`).

Verification, all green: `items_verify` 331/331 (its grounded-hop block was
rewritten to assert the flat contract), `blast_lock_trace` 6/6, `blast_jump_probe`
6/6, `blast_facing_probe` 17/17, `blast_throw_probe` 4/4, `bomb_jump_probe` ok,
`hurt_probe` 57/57, `soidal_verify` 16/16, `damage_verify` 68/68, `fall_probe`
14/14, `air_jump_probe` 12/12, `down_fire_jump_probe` 8/8, plus the 180-frame
headless smoke with no script errors. Traced tick-by-tick: air side cast holds
`vy=0` for the whole lock then gravity resumes; ground side cast slides flat with
no hop; a 34-tick arrow hold fires once; two taps fire twice.

OPEN: this was scoped to SIDE casts only. If the up/down bomb jump should also
become a flat, gravity-free set-animation, that is a follow-up -- it was left as a
gravity arc because it is a separate measured mechanic the user did not raise.

## Blast control lock ends at landing, 2026-08-29

USER-REPORTED, three symptoms of one cause: (1) after a grounded sideways Blast
landed, the caster was "stuck, can't move" for the tail of the 462 ms lock; (2) a
sideways cast should not stop the caster's momentum at the end of the blast --
he should be able to run or cast again the instant he is back on the floor; and
(3) an AIR sideways cast "activates but does nothing to the movement."

All three were the landing branch in `Player._physics_process`. It pinned
`velocity.x = 0.0` on touchdown while letting the 462 ms `_blast_control_lock_timer`
keep running, and `_apply_horizontal_motion` returns early for the whole lock. So
after a grounded side blast (which hops ~22 ticks, then lands with ~6 ticks of
lock left) the caster stood frozen ~95 ms; and an air side blast, which has no
ground lift and lands within a tick or two, had its whole recoil wiped by that
same `velocity.x = 0.0` before it read as motion.

The lock now ends at the EARLIER of its 462 ms timer or the caster touching down,
and touchdown no longer zeroes `velocity.x` -- the recoil momentum is handed
straight to input (instant, no deceleration: a held arrow keeps running, no arrow
stops at once, Shift+arrow casts again). A cast that never leaves the floor (a
grounded up-cast) still runs the full 462 ms; only landing shortens it. The pose
still ends on the landing frame as before.

This SUPERSEDES the earlier measured reading (six casts in
`clip_1,786,499,352,798.mp4` stopping their slide on the landing frame, and
`clip_1,786,807,191,785.mp4` showing a full-462 ms freeze with two casts still
airborne at its end). Those clips are real, but the user's live play is the
authority on how the lock should feel, and it says the freeze must not outlive the
landing. The four reference casts never touched down during their freeze, so they
do not constrain the post-landing behaviour either way.

Horizontal movement itself was already acceleration-free (`velocity.x = axis *
maximum_speed`, set fresh every tick, on the ground and in the air alike); the
only thing that read as non-instant was this lock.

Changed: `Player._physics_process` landing branch (in both `game/scripts` and
`scripts_commented`). `tools/blast_lock_trace.gd` updated to assert the new
contract (its cases D and F are the landing cases). Verification, all green after
the change: `blast_lock_trace` 6/6, `blast_jump_probe` 6/6, `bomb_jump_probe` 4/4,
`blast_throw_probe` 4/4, `down_fire_jump_probe` 8/8, `blast_facing_probe` 17/17,
`hurt_probe` 57/57, `items_verify` 329/329, `soidal_verify` 16/16,
`damage_verify` 68/68, and the 180-frame headless smoke with no script errors.

STILL OPEN: the horizontal recoil (175 px/s) and the ground lift are measured; an
air sideways cast gets the push but no hop, so at low altitude it is a brief
nudge. If the user wants the air side blast to read as a stronger dash, giving it
a lift like the grounded cast is the next lever -- not done here because it was
not asked for and would change measured behaviour.

## Hive seeking target and residue transitions, 2026-08-28

The user's two real-game recordings were re-read against the Godot capture with
a direct 60 fps component tracker. On 101 clean capped arcs in the no-hit run,
the seeking turn median is **58.65 deg/s**. The build's 3 degrees per 51 ms is
**58.82 deg/s**, only 0.3% higher, so changing the curvature cap would make it
less accurate.

The actual path discrepancy was the target point. Godot aimed at the player's
feet (`global_position`), while the original/decompiled geometry aims at the
object/collision-box centre. `HiveProjectile.seek_target_position()` now uses
the live `Player.current_size()` centre: 18 px above the feet standing and 12 px
above while crouched. Projectile, residue, and boss touch tests now use that
same live crouch-aware size instead of a permanently standing 16 x 36 box.

Residue now plays all of `sc.sliverx`: state 1 grows in for 264 ms, state 0
sustains, and state 2 dissipates for 528 ms. The measured 1.5 s remains the
TOTAL visible/hazard lifetime, so fade starts at 0.972 s and finishes at 1.5 s.
`tools/hive_residue_shot.tscn` renders the three phases together at real timing;
its full-frame and enlarged captures are `artifacts/hive_residue_phases.png` and
`artifacts/hive_residue_phases_zoom.png`.

Verification: `tools/hive_boss_probe.tscn` is **266/266**, including standing
and crouched seek centres, phase registry/state changes, fade start, and total
residue lifetime. The Godot 4.7 editor parse also passes without script errors.

## Chat history wraps to the input-frame width, 2026-08-27

USER-REPORTED with a screenshot: the orange Hive completion sentence extended
far beyond the bottom chat box. All history output now wraps at a font-measured
166 px text width inside the authored 170 px `ui.chatbg` strip. Word boundaries
are preferred, with a character fallback for a player name or other token wider
than the entire row, so no line can escape the box.

Wrapping applies to server, command, error, and player messages. Player-name
segments stay green and message-body segments stay white across row breaks;
server messages retain their orange. The nine-line visibility limit now counts
rendered rows, while storage, expiration, `/clear`, and `message_count()` remain
message-based. `artifacts/chat_messages.png` is the refreshed GPU capture of the
Elite Graveyard announcement wrapping onto two orange rows.

Verification: `tools/chat_commands_verify.tscn` is **78/78**, including the
exact boss sentence, multiple-row result, width check for every row, full-text
preservation, and an unbroken-word stress case. The full Hive path remains
**266/266**, and the 180-frame project smoke test passes without runtime errors.

## Orange boss-defeat server announcements, 2026-08-27

USER-REQUIRED: defeating a boss adds one combined orange server message in this
exact form: `The [Mission name] has been defeated! [Player name] gave an impressive performance!`
The capitalization follows the supplied example. `ChatUI.SYSTEM_COLOR` is the
existing server orange (`#ffa500`), and the player portion reads the shared
`PlayerStats.player_name`, falling back to `Player` when no custom name is set.

Room now exposes the generic `boss_defeated(mission_name)` signal and
`report_boss_defeated()` entry point, keeping mission identity authoritative and
chat formatting out of individual bosses. Hive's single death edge reports
`HIVE_MISSION_NAME` after creating its return portal. The future Elite Graveyard
boss should call the same entry point with `EGY_MISSION_NAME`; do not add a
second message formatter.

Verification at the time: `tools/chat_commands_verify.tscn` was **73/73**, including the
exact Elite Graveyard sentence and orange color. `tools/hive_boss_probe.tscn`
is now **266/266**, including the real Hive death -> Room -> ChatUI path, exact
mission/player sentence, and exactly-one-message check.

## BPB Santa hats and player-name command, 2026-08-27

USER-REQUIRED: `/give santa` equips a Santa hat on the shell. This is entirely
shipped art. `base.m.bpb` carries an `xmas` character map on `soldier`,
`assassin`, `heavy`, and `fabricator`; Wildfire's map contains seven head
substitutions covering its pose families. Every normal Wildfire weapon and
`empty` map hides those same seven source slots, so `BpbSprite` now composes
character maps in order: equipment first, then cosmetics. The later `xmas`
substitutions reveal the correct hat without losing the held weapon. Cosmetic
bounds are deliberately excluded from `BpbHitboxDriver`, keeping the change
visual-only.

`PlayerStats.shell_cosmetic` persists the selection for the session and notifies
the live `ShellAnimator`. `/give santa` creates no ground item and is idempotent.
`tools/santa_bpb_probe.gd` reports the source maps across all four shells, while
`tools/santa_hat_shot.tscn` writes `artifacts/santa_hat_bpb.png` with Shotgun,
Shotgun + Santa, empty + Santa, and run + Santa comparisons.

USER-REQUIRED second: `/set name [NAME]` now updates the shared
`PlayerStats.player_name`. Multi-word names are joined exactly as parsed, later
chat messages use the new sender, and `stats_changed` redraws the inventory NAME
panel immediately. Empty names are rejected and repeated requests are
idempotent. `chat_commands_verify` was **70/70** when that command pass landed;
the current suite is **78/78** after the boss-announcement and wrapping checks
above.

## Home and Eschaton now keep health and ammo full, 2026-08-27

USER-REQUIRED: both HUD resources must always be full in the two hub areas.
`Room.HUB_MAPS` is the shared `["home", "eschaton"]` authority. Building either
map synchronously restores `PlayerStats.health` and the Second charge pool, and
Room's guarded per-frame enforcement covers later direct loss or max-stat gear
changes while the player remains there. `PlayerStats.refill_health_and_second_charges()`
emits `stats_changed` only when something was actually missing, so an ordinary
full hub frame is a no-op.

Mission rooms are deliberately outside the list: health damage and Second-ammo
consumption persist normally in Hive and EGY. `travel_verify` checks both hub
entries, continued occupancy in each hub, and the mission counterexample.

## Hit recovery now ends on landing, while i-frames continue, 2026-08-27

Two user-supplied recordings directly compared the previous Godot behavior with
the live game. The reconstruction kept the falling/hit pose and refused movement
after touching down until the full 800 ms animation timer elapsed. In the live
game, the shell lands at about 0.55 s, returns to its ordinary grounded stance on
that contact frame, and moves immediately afterward while its invulnerability
aura remains visible.

`Player._hurt_lock_finished()` therefore uses landing OR the animation timeout,
whichever comes first. The landing branch clears the horizontal carry, the hit
pose, and the remaining control-lock timer. It deliberately does not touch
`_since_damage_ms`: the decompiled and measured 1500 ms damage-invulnerability
window remains independent and continues after control returns. `hurt_probe`
now checks the early grounded recovery, first-tick movement, cleared reaction
pose, and continued damage rejection.

This supersedes the older 2026-08-22 reading below that treated
`HitAction::update` as requiring animation completion AND grounded recovery. The
decompiled control flow was real evidence, but the interpretation was visibly
wrong against a clean live-game recording.

## EGY portal and empty Elite Graveyard room, 2026-08-27

Eschaton now has the requested EGY portal at the exact top-centre of
`ESCHATON_ONE_WAY_RECTS[59]`, `(1999.5, 1359)`, where the supplied gameplay
capture placed the character. A second live-game reference settled the art:
the portal is the shipped orange `base.ehulkportal` state 0, not a recoloured
`lobby.scportal`. `MissionPortal` now exposes destination art per instance so
the existing Hive portal and EGY portal keep their own shipped clips.

The initial EGY room is deliberately EMPTY: no Dropship, enemies, platforms,
or interior debug boxes. `tools/mapkit/emit_egy.py` reads
`docs/egy_room_hitboxes.png`; its green core is 16 x 37 capture px against
Wildfire's known 16 x 36 box, and the white outer frame is 2618 x 972 before
snapping to the game's 16 px grid. The resulting room is 2624 x 976 with a
closed 16 px solid perimeter.

`EgyDecor` already uses shipped `hulk` atlas content for the parts whose
identity is settled. Orphan sprite 36 tiles the dark angular hangar backdrop.
The right wall remains `hulk.bwall`, which the user explicitly confirmed was
correct. The shutter-only `hulk.bossgateclosed` sits flush inside the left wall
on the floor; do not replace it with the much larger full lift assembly in
`hulk.bossgate`. The Dropship clip is deliberately excluded because that boss
is the next feature, not part of this empty-room pass.

**OPEN VISUAL CORRECTION — DO THIS BEFORE CALLING THE ROOM ART COMPLETE.** The
current floor, ceiling, and left wall are an intermediate made from bright
state 1 of `hulk.bossledge` plus orphan sprite 47. The user rejected that result
twice: it is the bright orange ship-platform texture, not the room perimeter.
Remove `hulk.bossledge` from all three edges completely. Do not recolour it,
hide it under another strip, or preserve it as a lower layer.

The authoritative appearance is preserved in
`docs/egy_room_boundary_reference.png`, copied from the user's stable Desktop
screenshot. It shows the same boundary on the floor, ceiling, and left wall:
a fuzzy dark-green outer lip, layered navy/teal hull bands, and a repeating
bronze/tan inner chain. Orient that one shipped boundary construction so the
bronze chain faces the room on all three edges. Leave the confirmed right wall
alone. The earlier debug screenshot `docs/egy_room_hitboxes.png` is a geometry
ruler only; its orange/red interior shapes are explicitly irrelevant.

Atlas investigation already ruled out two tempting shortcuts. Hulk orphan
sprite 29 is a 64 x 22 atlas platform sliver with a broad tan slab and does not
match the repeating chain. Orphan sprite 47 is only a 143 x 17 blue cap and is
not the complete boundary. `tools/set_alias_probe.gd` now lists a set's named
sprite aliases and collision-wall records; for Hulk it exposed aliases such as
`hulk.wall1` -> sprite 36, `hulk.bosswall` -> sprite 95, and `hulk.lowtile` ->
sprite 30. Use the screenshot to identify the actual shipped piece or composite
rather than trusting a promising clip name.

Entry is `(64, 960)` on the left floor. An immediate `base.lobbyportal` sits at
that same spawn and returns to the EGY portal in Eschaton. EGY is in
`MISSION_MAPS`, uses the full one-second loading hold, disables free Second
ammo, and plays `hulk_boss.ogg`. `tools/egy_verify.tscn` is currently **41/41**
for portal placement, travel, geometry, mission rules, spawn/return behavior,
the garage shutter, and the decor nodes that exist today. That green result is
**not visual approval**: four of its current checks encode the rejected
`bossledge`/sprite-47 intermediate and must be rewritten with the final boundary
implementation. `tools/egy_shot.tscn` writes the portal plus left/middle room
captures; compare `artifacts/egy_room_left.png` directly with the preserved
reference after every boundary change.

## Selected chest items remain visible, 2026-08-25

Fixed the stash grid's selected-slot draw order in `scripts/inventory_ui.gd`.
The opaque cyan selector was painted after the stored item and covered its BPB
icon; it now draws first, matching equipment and inventory slots. The refreshed
`tools/chest_shot.tscn` writes `artifacts/chest_stash_selected.png` with an
occupied stash slot selected so this layering can be checked visually.

## Implant slot and all obtainable implants, 2026-08-25

The Implant equipment category is implemented. A new player has no Implant
cell; `/give implant slot` unlocks an empty cell immediately before Home.
`/give inferior armites`, `/give armites`, and the other implant names remain
ordinary item commands: they spawn physical `GroundItem` drops. Locked-slot
implants can be collected into inventory but cannot be equipped.

All nineteen obtainable Inferior/standard implants are in `Items`, with exact
stat rows copied from `https://ee.wrya.net/wiki/starbreak:implants`. Every icon
and ground drop is the matching shipped clip from `base.m.bpb`: `loot-i*` for
the small Inferiors and `loot-*` for regular implants. Do not collapse their
sizes again: Inferior jars are authored at 13×24 logical px; regular jars are
about 16.5×31.7 and the two-jar Exites is wider. The generic 26×26 UI fit box
used to shrink regular implants toward Inferior size, so regular implants now
receive a 40×40 fit box whose scale cap still prevents magnification.

The stat path is live for armor, damage, ammo, crit chance/damage, movement,
jump height, air jumps, knockback resistance, and Max HP. Implant SELECTED
panels omit the shell-specific `Usable by` row, as in the references.

Verification: `tools/implant_verify.tscn` is **135/135**,
`tools/chat_commands_verify.tscn` is **54/54**, and
`tools/implant_shot.tscn` writes locked, unlocked-empty, Inferior-equipped, and
regular-equipped GPU captures. `tools/slot_audit_export.tscn --slot=implant`
exports the full original-art set.

The player damage path now plays the shell's shipped `hit.ogg` once an attack
actually deals damage. Invulnerability-rejected and fully absorbed contacts do
not play it; a hit with 100% knockback resistance still does. The updated
`tools/audio_verify.tscn` is **25/25**.

## The room RE-EMITTED at the measured scale, 2026-08-26

USER-INSTRUCTED, after the previous entry raised it: "do it however it looks in
the video." So the Hive room's geometry is re-transcribed from the plate rather
than from `docs/hive_map.png`, and the boss's own measurements carried across
with it. Plus four fixes the user reported while it was going on.

### The room

**1440 x 414 logical, interior 1410 x 384, walls 15** -- not 1588 x 458.
`tools/mapkit/emit_hive.py` reads `docs/hive_room_plate.png` now; its docstring
carries the whole account. The two readings the old 2.000 rested on had BOTH
already failed: the 20 px debug box whose two axes disagreed by 8%, and a
backdrop identification this project retracted a pass ago.

**THE PROOF IS A GRID, NOT A RATIO.** At the measured scale the twelve small
platforms' centres are spaced 96 / 112 / 112 / 48 / 128 / 128 / 48 / 112 / 112 /
112 / 48 -- every one a whole multiple of 16 -- and their four heights are
spaced 32 / 16 / 16. At the old scale the same spacings were 106.5 / 123.5 /
141.5 / 53.5. **A wrong scale cannot turn a ragged set of numbers into a grid**,
and that is a stronger argument than any single correlation score.

**IT ALSO CLOSED AN OPEN QUESTION FOR FREE.** The hand-off asked whether the
re-fitted jump curve (62.8 px apex at base) was right, because the old map put
the first step off this floor at 68.5 -- "well ABOVE what the fit allows". At
the measured scale that step is **61.9**. Two numbers from entirely unrelated
captures, a room the user plays and a movement recording, agreeing to 1.4%. The
fit was right and the ROOM was wrong. `hive_verify` carries it as a check, with
the old reasoning kept beside it.

**THE FIGHT MOVED WITH THE ROOM.** `CAPTURE_RECT`, the six spawner offsets and
`SPAWNER_SIZE` were every one read as a fraction of the room, so they carry
across by the same x0.9068 / y0.9039 -- rescaled, never re-anchored. The boss's
top still lands on the ceiling, which is the check that the carry is sound.

**AND IT DELETED A NUMBER.** "Hive's hitbox is 7% narrower than its 172.2-wide
ART" is gone: `sc.spirithive` is 116 logical and its overlay 132.7, and together
they measure 245 ATLAS px on the plate, i.e. 122.5. Nothing shipped is 172 wide.
That figure was a silhouette read through the same wrong scale, so how the box
relates to the sprite is OPEN again and wants a debug capture.

### The four reported fixes

**The residue was the wrong clip, not the wrong scale.** `sc.shard` s1 (29.0 x
30.5) against the recording's ~44 across; it is `sc.sliverx` s0 (48.5 x 48.0).
Measured off fourteen ISOLATED patches -- static across two frames 167 ms apart,
with no other bright object within 40 px, so no bullet inflates them. **The
lesson is worth keeping: `sc.shard` s1 was picked BY LOOKING and it IS the right
family** -- same yellow crackle, same warm core -- just the smaller member of
it. A visual pick can be right about the family and wrong about the member; size
is what separates them, and only a measurement gives size.

**And its damage box was still the bullets'.** USER-INSTRUCTED, "match it", once
the art was right. `HiveResidue`'s box was `HiveProjectile.HITBOX_SIDE` -- an
18 px square borrowed from the projectiles because the residue had no art to
measure when it was written -- against a 48.5 patch. It is the clip's own
authored bounds now, checked against them so the two cannot drift. It is seven
times the area, and centred, so a patch on a ledge reaches below it as well as
above; that is what the art does in the recording.

**A shard stuck to a ledge's UNDERSIDE.** USER-REPORTED. The surface MASK was
right (a shard sees ledges so it can stick to one); what was wrong is that the
flight ends on a RAYCAST, and a raycast has no notion of one-way collision.
`HiveProjectile._stops_at()` now reads the hit normal and the step direction, and
re-casts with the passed-through body excluded so a ledge cannot hide a wall
behind it.

**The wall-connected shelf had `fledge224` on it.** USER-REPORTED. It is not an
`fledge` at all -- no drips, no glow -- it is **orphan sprite 709** tiled, the
third orphan this room has turned out to be built from. Stamped every 32 rather
than at its own 33, because butting 66 px copies leaves a hairline of the
sprite's own transparent edge and the room's tile is 32 anyway.

**The right door was flush with the interior instead of behind the wall.**
USER-REPORTED. `sc.cdoor` matches at 0.894 on its LEFT 60% -- the whole sprite
only manages 0.37, because the wall covers the rest -- and that match puts its
art 24 logical PAST the room's outer edge.

### What to be careful of next time

- **A small template in a big window always finds something.** NCC ranked a
  28 px `shard` s0 ring above every larger candidate for the residue, purely
  because a small patch can roam. Match at comparable sizes, or measure the
  extent directly.
- **Probes encode the geometry too.** Re-emitting the room broke twenty checks
  in `hive_boss_probe`, and two of them were tests aimed at coordinates that no
  longer had a platform under them. Where a probe needs "a platform", pick one
  (nearest the room's middle) rather than naming its x.
- **AND A PROBE THAT WAS PASSING BY ACCIDENT STOPPED.** `hurt_probe`'s
  jump-release checks read 0% for both cuts afterwards. Nothing about jumping
  had changed: an earlier check left the ROOM set to the Hive, `_settle()`
  teleports to `HOME_SPAWN` regardless, and the player was landing on whatever
  the Hive had at those coordinates. That was survivable in a room 10.3% too
  large and stopped being the moment it was not. The check now returns to Home
  first, which is what its own header always said it wanted. **A green check is
  not the same as a check that is testing what it claims to.**
- **Sanity-check the whole suite after a geometry change, not just the suite
  that owns it.** `hurt_probe` is a movement probe; nothing in its name says
  Hive.

## The room's art, off the fight video, 2026-08-25 (later)

The Hive boss room is drawn now -- backdrop, border band, thirteen animated
ledges, ceiling lamps, floor mist and both doors. Plus the boss's own readout,
its hit flash, and the exit portal's art. All suites green;
`hive_boss_probe` **227/227** and a new `hive_decor_probe` **45/45**.

**THE VIDEO WAS USED TO IDENTIFY AND PLACE, NEVER TO SUPPLY PIXELS**, and that
distinction is the whole reason this pass worked where the previous two did not.
USER-REQUIRED, restated at the top of this one: "reference the sc .bbp files and
the textures ONLY for background textures." Every pixel on screen comes out of
`sc.m0.*.png` through `BpbSprite`; the recording is a RULER, and what it
measures is which clip and where. The earlier passes cropped the recording INTO
the game, which is what got reported twice.

### What the ruler is, because it is reusable

`Wildfire Hive solo.mp4`, 72 s at 1080p. The camera CLAMPS at both ends of the
room, so classifying every frame by which wall is against the screen edge gives
two groups; median-stacking each removes the boss, the player and every
projectile, and the two plates join at a measured 960 px overlap (correlation
0.993 -- so no parallax) into **one 2880 x 1080 picture of the whole room**.
Then `tools/mapkit/ncc.py` slides candidate art over it.

That plate is 1:1 WITH THE ATLAS -- three independent measurements agree, and
they are listed in `hive_decor.gd`'s header. Everything else falls out of it.

### The three that cost the most this time

**A clip name is a hypothesis; a match is a measurement.** The previous pass
picked `sc.mledge96` for the platforms because 88 (the transcribed rect) and
86.76 (the clip) are 1.4% apart -- and it was matching a wrong transcription
against the wrong family of art. The real platform is `sc.fledge160`, at 0.841,
found by sliding it. `mledge*` are the BACKGROUND shelves, and they are already
inside `sc.mbg2`.

**The room's own border is an ORPHAN SPRITE.** Sprite 197, referenced by none of
the set's 306 clips -- the third time this set of files has hidden something
important where a name search cannot reach it (the Home starfield and the
Eschaton nebula were the first two). It was found by sliding all 71 orphans over
the plate: 74 hits at up to 0.995, in two rows exactly 128 px apart.

**`COLOR` already holds the texture.** Putting the hit flash on Hive's sprites
made the user report "hive looking a bit off on the color", and the cause was
in `HitFlash` all along: a Godot 4 canvas_item fragment shader receives COLOR
ALREADY MULTIPLIED by `texture(TEXTURE, UV)`, so the old body's `COLOR = tex *
COLOR` SQUARED every channel. It had been doing that to the PLAYER's shell for
several passes without anyone noticing. An A/B of one clip drawn twice, with and
without the material at flash = 0, is what settled it -- pixel-identical after,
21,000 pixels different before. **The A/B test earns its keep again.**

### The one thing left open, and it is not art

**The room is transcribed 10.3% too large.** The video's twelve small platforms
sit on a 16-logical grid -- gaps of 96 / 112 / 128, tops at 336 / 368 / 384 /
400 -- and `Room.HIVE_ONE_WAY_RECTS` has every one of those gaps at 1.103 to
1.115x, none of them a whole number. So the room is 1440 x 416 logical, not
1588 x 458, and `docs/hive_map.png` is at 2.207 image px per logical rather than
the 2.000 its transcription assumed.

Nothing in `hive_decor.gd` assumes either size. What re-emitting WOULD touch is
the fight: `HiveBoss.CAPTURE_RECT` was measured as a fraction of the room, so a
correct room makes the boss 145 x 192 instead of 160 x 211. The user has said
the boss is fine, so this was deliberately not done. It is theirs to call.

### Also in

- **The readout is the video's own bare number**, no stage label and no bar:
  teal counting the stage down, gold counting the overflow up, never negative.
  The colours are the CAPTURE's and they are the other way round from the
  request -- see the hand-off, which records both.
- **The flash rides the sprites**, re-attached after every mouth shot because
  `BpbContent.apply` clears `material` via the `blend_additive` setter.
- **The exit portal is drawn** with `base.lobbyportal`, in the middle of the
  left doorway. Its 95.5 logical width is `sc.ccoredoor`'s, which is why "in the
  middle of the door" comes out exact.
- **`tools/hive_room_sheet.tscn`** photographs the whole room at the video's own
  resolution, so the next person can put the two side by side in one step.

## The art pass, and the nine things it took to get right, 2026-08-25

Hive's boss, bullets, shards and residue now draw their real `sc` textures in
the Godot build. All 32 suites green, `hive_boss_probe` **198/198**.

The clips and the mechanics are written up under "Hive has art" below and in
the hand-off's "The `sc` art set". **This entry is about the process**, because
most of the pass was spent being wrong in ways the file should have prevented.
The hand-off now carries them as "WHAT THE USER HAS HAD TO CORRECT".

### The three that cost the most

**A proxy is not the asset.** Asked for the room's art, this pass cropped it out
of a gameplay VIDEO -- twice. The first crop carried a player's custom purple
skin and was wrong about every colour. The second was a camera-tracked mosaic:
technically clever, verified 13/13 against the transcribed platforms, and still
just pixels from a recording. USER-REPORTED twice, the second time spelling out
the pipeline: "the bpbs files DICTATE where the textures go, but the textures
themselves are in the pngs, specifically the sc pngs". Which is exactly what
`BpbSprite._draw()` already does.

**Three broken pages shipped unverified.** Every sprite drawing its entire
spritesheet, because nested `<svg overflow="visible">` does not clip. The fix to
`overflow="hidden"` was ALSO wrong -- an A/B test showed both cases drawing all
8 frames; that renderer does not clip nested SVG at all. CSS
`background-position` does. **The A/B test is the thing worth keeping**: it took
two minutes and caught a fix that would have shipped broken a fourth time.

The excuse for not verifying was that the preview pane only loads files inside
the project folder and only a few hundred KB. Both are real and both have the
same workaround: build a REDUCED copy -- downscale the sheets, the layout is
unchanged because the geometry lives in CSS, not in the image size -- look at
it, then ship at full resolution.

**Names in the BPB are not evidence.** `sc.sliver` is the SHARD and `sc.shard`
state 1 is the RESIDUE. `sc.hive` is not Hive. `scboss` is a different boss
entirely. USER-REQUIRED: "Make sure u put the right ones in double check" -- and
every pick was then settled by zooming a capture, which is the only thing that
would have worked.

### The two BPB traps, now in the hand-off

**`atlas_scale()` is 0.5.** `frame_bounds()` reports ATLAS px; a BpbSprite DRAWS
at logical. Sizing an export viewport in atlas units put every clip with a large
authored offset off-screen -- which is why one export returned empty PNGs for
`arch`, `warch` and `mbg2` while `mledge96`, whose offset is small, survived and
made the failure look like a per-clip problem. `BpbContent.authored_bounds()`
and `centre_offset()` now do the halving in one place.

**`Frame` has `time_ms`, not `duration_ms`.** Reading the wrong one throws
inside an `await` chain in `_ready()`, which never reaches `get_tree().quit()`.
Two ten-minute hangs. Export tools are driven from `_process()` now, with
`--quit-after` as a backstop.

### Authored bounds include the glow

`sc.mledge96`'s authored box is 86.8 x 51.5; the ledge inside it is **61.5 x
31.5**. Fitting the AUTHORED box to the 88 x 53 hitbox shrank the visible ledge
to ~70%, which is what "way too small" meant -- and why the first "fix" for it
did not fix it. Fit the OPAQUE core (alpha > 170) instead.

Also beware merged bounds: `mledge96` merges to 99.1 wide because its glow
drifts sideways across the 45 frames, so a cell sized from the merge and then
centred is wrong twice.

### Smaller, but each one was a correction

- **Rotate about the SHAPE.** A pivot at the projectile's centre, not the
  sprite, whose origin is nowhere near sc.sliver's middle.
- **Boss over mouths**, not under.
- **Tools stay out of the repo.** The HTML bench lives outside it; temporary
  export tools are deleted in the same turn and the project's md5s checked.
- **`is_instance_valid()` stopped meaning "it landed"** once art existed, and
  two probe checks were silently timing node lifetime as flight time.

## Hive has art, 2026-08-25

USER-REQUIRED: the boss, its bullets, their splits and the residue, drawn with
the real `sc` textures instead of boxes. All 32 suites green, `hive_boss_probe`
**188/188**.

**"NO TEXTURES ANYWHERE IN IT" was a statement about the SEARCH, not a
preference.** Nine clips are registered now, in `BpbContent._register_hive()`.

### Every clip was picked by LOOKING, and two would have been wrong by name

    hive/body      sc.spirithive        s0   cream pod, 116 x 224.5
    hive/vines     sc.spirithiveoverlay s0   red vine tangle, drawn over the pod
    hive/mouth     sc.spiritspawner     s0   53.5 x 68 idle
    hive/mouth/fire sc.spiritspawner    s1   12-frame shot, 1320 ms
    hive/bullet    sc.spirit            s0   round orange ring, yellow core
    hive/shard     sc.sliver            s0   POINTED LENS -- not sc.shard
    hive/residue   sc.shard             s1   YELLOW CRACKLING PATCH -- sc.shard!

**`sc.sliver` is the shard and `sc.shard` is the residue.** Zooming the capture
settles it: the split pieces are pointed lens shapes, which is sliver's
silhouette and is not shard's, and the thing stuck to floors and walls is a
yellow crackling starburst, which is `sc.shard` state 1. Taking the names at
face value would have swapped them.

The naming is coherent once seen: the spirit-hive spawns SPIRITS from its
SPAWNERS, and a spirit breaks into SLIVERS.

**The boss is TWO LAYERS.** Neither `spirithive` nor `spirithiveoverlay` alone
looks like Hive; the capture shows the cream pod with the red vines over it.

**The mouths fire on their own measured phases.** `_play_mouth()` is called from
`_advance_firing()` with the hole that fired, so the shot animation plays where
the bullet actually came from -- USER-STATED, "they run their animation every
time a bullet is shot". Drawn BELOW the body, USER-REQUIRED.

### The art points along travel, and the pivot is the point

USER-REQUIRED. It matters most for a SHARD -- `sc.sliver` is a pointed lens and
reads wrong the instant it is not aligned with its travel.

**A BpbSprite's origin is wherever the clip authored it**, nowhere near
sc.sliver's middle, so rotating the sprite directly swings the art round in an
arc instead of spinning it in place. A pivot Node2D sits on the projectile's
centre and carries the turn; the sprite hangs off it at its centre offset.
`_aim_art()` runs every physics tick, so a seeking bullet's art follows the
turn rather than keeping its launch heading -- checked at 57 deg of art turn
over 1 s of seeking, and to 0.01 deg against the heading in eight launch
directions.

### The boxes are still there, behind a flag

`show_hitboxes` on the boss, `show_hitbox` on the projectile and the residue.
"What is drawn IS the hitbox" was a genuinely useful property while all of this
was being measured, and it costs one branch to keep.

### `is_instance_valid()` stopped meaning "it landed", and two checks drifted

A projectile now outlives its flight by the length of its one-shot fade
(`hive/bullet/pop`, `hive/shard/pop`). Two probe checks were timing NODE
LIFETIME as FLIGHT TIME and moved by exactly that fade: the room crossing read
11.70 s against 11.31, and the residue's 1.5 s life read 1.07 because the wait
before it had already eaten 0.46.

`HiveProjectile.is_spent()` reports the real thing and the probe waits on that.

**A spent projectile STAYS IN ITS GROUP on purpose.** `Room._clear_map()` and
`HiveBoss._die()` free that group and a fading node has to be caught by both --
so the probe filters with `_live()` rather than the group being narrowed. The
tell was "split into two" reading 3: the fading parent counted as a live shot.

### The export trap, recorded because it cost two hangs

`BpbLibrary.frame_bounds()` reports **ATLAS** px while a BpbSprite **draws at
logical scale** -- `atlas_scale()` is 0.5. Sizing a render viewport in atlas
units puts every clip with a large authored offset off-screen, which is why an
earlier export produced empty PNGs for `arch`, `warch`, `mbg2` and the rest
while `mledge96` happened to survive. `BpbContent.authored_bounds()` and
`centre_offset()` exist so the halving happens in ONE place.

## The floor could disappear for good, 2026-08-23

USER-REPORTED, two fixes: "after 7 seconds, the seeking bullets stop seeking and
go in a straight line in whatever direction they were going", and "there's also
a bug where after a while all platforms stop working and the player just falls
straight through." All 32 suites green; `hurt_probe` **53/53**,
`hive_boss_probe` **188/188**.

### The platform bug was permanent, and it was two lines that had drifted apart

Dropping through a one-way floor turns layer 2 off and starts `_drop_timer`;
that timer is the ONLY thing that turns it back on.

`_begin_knockback()` cancelled a drop by setting the timer to 0 -- correctly, and
the comment says why: "the hit takes the player off a one-way floor they were
dropping through". **It did not restore the mask.** `_update_drop_timer()`
returns immediately on `_drop_timer <= 0.0`, so nothing ever turned layer 2 back
on again.

**Get hit while dropping through a platform and every platform in the game stops
colliding for the rest of the session** -- until a fall out of the world happens
to call `_reset_player()`, which was the one place that did both.

**The fix was not to add the missing line in a third place.** Two operations that
must always happen together, spread across three call sites, IS the defect.
`_end_floor_drop()` does both and nothing else clears the timer, so the mask
cannot be left off. That is the seventeenth pass's HomeChest lesson and the four
copies of the gravity integrator, for the third time.

**The clock also runs on every path now**, beside the hit clocks. It used to sit
in `_update_timers()`, BELOW the hurt gate and the panel gate -- and gravity is
integrated on both of those paths, so a drop that started just before a hit or
just before the inventory opened kept falling with platforms disabled and no
clock running to re-enable them. A clock that governs COLLISION belongs wherever
collision is simulated.

### The check passed on the broken build, and that is the part worth keeping

First version asked `is_on_floor()` after the lock. **True on the solid floor far
below as well** -- so the player sailed through every platform, landed on the
ground, and the check went green. It asserts WHICH surface caught them now:

    landed at y=352.0; the platform top is 352.0, the floor is 440.0   (fixed)
    landed at y=440.0; the platform top is 352.0, the floor is 440.0   (broken)

Reverting `_begin_knockback` to the single line fails three checks instead of
none. **"Did it land" and "did it land on the thing that should have caught it"
are different questions, and only the second one has the bug in it.**

### Seeking stops at 7 s; the bullet does not

`seek_seconds`, a cutoff on the STEERING only. Past it the bullet keeps its
speed, keeps the heading the last seek tick left it on, still splits on the wall
it eventually reaches, and still runs out its own 30 s runaway guard.

Worth stating because the two nearly got conflated: "stops after 7 seconds"
reads like a lifetime and is not one. `max_lifetime` is untouched. Measured out
of the running physics rather than asserted off the constant -- the tracked
bullet turns **180.4 degrees over its first 6 s and 0.0 over the 1.5 s after the
cutoff**, at unchanged speed.

## The emote drift, measured off the recording, 2026-08-23

USER-REQUIRED: "the arc of the emotes isn't correct, track the arc in the video
and replicate it in game and remember the randomness factor." `emote_probe`
**87/87**, all 32 suites green.

**The recording was reachable after all** -- not at the `TemporaryItems` path,
which is still TCC-protected, but saved to `~/Desktop/photos`. Two were there;
the 8:10 PM one is the emote spam.

### THE SCALE SELF-CHECKS, and the thing tracked is its own ruler

The held bubble is an authored 19 logical px and medians **38.0 video px**:
**2.000** exactly, which is what a 2x Retina capture should be. No other scale
reference was needed, and none of the usual "what is the pixel scale" guesswork
applies.

### What it says

    speed      52.25 +/- 2.30 logical px/s   (12 clean tracks, least-squares)
    heading    uniform over the FULL circle  (25 tracks, 4/1/3/4/4/2/3/4 across
                                              eight 45-degree bins)
    gravity    NONE
    origin     one shared launch point, 1.36 shell-heights above the feet

**THERE IS NO ARC.** That is the half the request named and the measurement
denies: fitting every track as a parabola instead of a straight line improves
the residual by 12% -- 1.09 px to 0.96, i.e. noise -- and the fitted vertical
acceleration medians **5 px/s2** where gravity at that capture's scale would be
~1310. The longest track runs 0.70 s and drops 22 px; gravity would have taken
it 321. So it is a straight line at a constant speed, and it is left that way
rather than given a tempting slight droop.

### "The randomness factor" is the DIRECTION and only the direction

Per-track speeds run 48.5 to 57.2 with an sd of **2.30**, against a
frame-to-frame noise floor WITHIN a single track of **23.6**. The between-track
spread is an order of magnitude under the noise, so the variation is
measurement and not design: **one speed, randomised heading.** Worth being
precise about -- "it is random" was true of one of the two and not the other.

### The origin is shared, and that is checkable

Back-extrapolating fifteen tracks to the point closest to all their lines gives
video (1021, 971) with a mean perpendicular miss of 8.9 logical px. They come
from ONE launch point, not from scattered spots around the body. Normalised by
shell height -- the character in the recording is not Wildfire -- that is 1.36
shell-heights above the feet, or 53 logical to the bubble CENTRE; the clip's
origin sits 5 px below its own bubble centre, so `ABOVE_FEET` is 48. It was a
guessed 46, which is the one number this pass barely moved.

### The checks are on the SHAPE, not the constant

`_check_the_drift()` compares the speed, but the two that matter are that the
path does not bow (measured at 0.000 px off straight over 14 px of travel) and
that 200 launches occupy every 45-degree bin with none dominating. **A build
with the right speed and a droop, or the right speed and a narrow cone, passes
a constant comparison and still looks wrong.**

## Emotes: ten of them, and they were in the data all along, 2026-08-23

USER-REQUIRED: "Can u find the emotes and stuff in the .bpbs and texture files?
If so add them" -- on the number row, 1..9 then 0. `emote_probe` **80/80**, all
32 suites green.

**They are all in `base.m.bpb` as `emote-*`**, ten of them, found by searching
the shipped sets rather than drawn.

### The names are by MEANING, the request was by APPEARANCE

    1  emote-help       the pink exclamation mark
    2  emote-hp         the pink plus/cross
    3  emote-treasure   an open treasure chest
    4  emote-rip        the RIP gravestone
    5  emote-happy      the word HA!
    6  emote-sad        the frowny face
    7  emote-follow     the word GO!
    8  emote-goodjob    a thumbs up
    9  emote-thanks     the words THANK YOU!
    0  emote-heart      the pink heart

**Four of those ten do not line up by name**: "hp" is the plus, "follow" is GO!,
"goodjob" is the thumbs up, "help" is the exclamation mark. Every pairing was
confirmed by RENDERING the clip and looking at it -- `tools/emote_sheet.tscn`,
artifacts/emote_sheet.png -- not by reading a name.

(The request read "6 for the frowny face, six for the Go!". 7 is the only key
left and the list is otherwise in order, so Go! is 7.)

### THE HOLD WAS IN THE DATA, AND A TOOL HID IT

`hold_seconds` went in as an UNVERIFIED 2.0 with a comment saying "the clips do
not carry it" -- because `tools/clip_info.tscn` reported the held state as 66 ms.

**That tool was printing `frames * 66`, not the authored field.** It is right for
the three-frame grow-in and fade-out and wrong for exactly the state that
mattered: every emote's held icon carries `duration_ms = 1000`. The probe caught
it by asserting the shape against the clip and getting `[1, 1000]` back.

So the authored emote is **198 ms in, 1000 ms held, 198 ms out**, and `Emote`
reads the hold off the clip rather than storing a number at all. `clip_info`
prints `duration_ms` now.

**A tool that COMPUTES a number must not present it as one it READ.** This one
had been quietly asserting 66 ms per frame on every clip in the project.

### Launched, not parented, and several at once

USER-REQUIRED, second pass: "need to be able to do more than 1 at once, also
notice how it kinda comes out of the wildfire's head and goes in a random
direction in the air."

The first build did neither: `show_over()` freed the caster's existing emote, so
holding the row produced one bubble instead of a stream, and the bubble TRACKED
the head for its whole life -- the opposite of drifting off it. Now each one is
born at the head, rolls its own heading, and carries it.

**`drift_speed` 40 px/s and a full-circle spread are UNVERIFIED.** The user's
reference recording is in a macOS `TemporaryItems` folder that is TCC-protected
and unreadable even with the sandbox off, so the drift has not been measured the
way Hive's projectiles were. The SHAPE is user-described; the two numbers are
guesses, and both are exported.

### Probe slips, and one is a new shape worth keeping

1. **`Input.action_press()` does not reach `_unhandled_input`.** It sets an
   action's POLLED state -- all `Player._physics_process` needs, which is why
   every other probe here gets away with it -- but delivers no event. Ten "key N
   fires its emote" checks failed on a working build. `_tap()` feeds a real
   `InputEventKey` through `Input.parse_input_event` now.
2. **Timing a `_process` animation by accumulating `get_process_delta_time()`
   from another node** reported the 198 ms grow-in as 89. The sprite finishes at
   `_time_ms == duration_ms` exactly; the authored field is what to assert, not
   wall time.
3. **"Where it was born" was read after the drift had started**, which fails on
   correct behaviour. Captured before any frame runs now.

## STILL NEEDED: the reference recording

The video attached with this request could not be read -- `TemporaryItems` is
TCC-protected, and `ls` on it returns "Operation not permitted" with the sandbox
disabled as well. **Re-save it to Desktop or Downloads** and the drift speed and
direction spread can be measured off it exactly the way Hive's bullets were.
This is the third capture this project has lost to that folder.

## The player does not interrupt a projectile, 2026-08-23

USER-REQUIRED: "projectiles still dissapear when they hit the player. They
should still exist even after hitting the player ... should not be interupted by
the player at all." The 2026-08-25 hitbox/platform correction brings
`hive_boss_probe` to **177/177** and `hive_verify` to **67/67**; all suites are
green.

Only a SURFACE ends a Hive projectile's flight now. A bullet passes straight
through the player -- same heading, same speed, still seeking -- and still
splits on the wall it eventually reaches.

### THIS REVERSES A PREVIOUS PASS, AND THE REASON IS THE LESSON

That pass was given, verbatim:

    "projectiles dont dissapear once they hit the player"

and read it as a COMPLAINT -- as "they fail to disappear, make them disappear"
-- and added `queue_free()` on contact. **It was a DESCRIPTION OF THE REAL
GAME.** The build already had the behaviour right, and a sentence reporting a
fact was turned into a bug report that broke it.

The tell was there in the grammar: there is no verb of request in that sentence.
"X doesn't happen" is a statement. It becomes a bug report only when the speaker
also wants X, and nothing said they did.

**When a user sentence describes behaviour, work out whether they are telling
you what the game DOES or what they want it to do -- and if the build already
matches the description, that is strong evidence it is the former.**

### Damage is still the i-frames, and deliberately nothing else

The call is made every tick of overlap and refused inside the player's own
1500 ms window (DECOMPILED `canBeDamaged`) -- exactly what `HiveResidue` already
relies on. No per-bullet hit memo was added: the i-frames are the rule the
client actually has, and a bullet crosses the player's 16 px box in about a
quarter of a second, well inside the window, so it cannot land twice anyway.
Adding a second gate would have been inventing a rule to solve a problem that
does not occur.

### The check is written BOTH WAYS ROUND, because the failure is asymmetric

A build that frees the bullet only when damage actually lands passes a
vulnerable-player check and fails an invulnerable one; the old build did the
reverse. So the probe runs the crossing twice, against a player who can and
cannot be damaged, and asserts in each case that the bullet is not merely alive
but UNDISTURBED: same speed, same heading, the full 99.45 px those 45 ticks
allow, and ending below the player it passed through. Putting `queue_free()`
back fails both.

### Three probe slips, and two are new shapes

1. **A name collision made the headless run HANG rather than fail.** `var before`
   was already in scope; Godot reported a parse error and then sat there, and
   the run had to be killed twice before the output was captured to a file
   instead of a pipe. **A parse error in a probe does not exit -- redirect to a
   file when a run stops producing output.** That is twice this session.
2. **The check damaged the player and left them in the 800 ms HURT LOCK**, which
   suppressed firing in the live-weapon check two steps later and read as "live
   weapon fire reduces the stage's health: false". Restoring health was not
   enough -- `_hurt_active`, `_hurt_lock_timer`, `_hurt_carry_x` and velocity all
   had to go back. **Fourth variant of "a check spent state a later check
   assumed pristine" in this one file.**
3. **The player FELL during the check.** x 700 is off the end of the platform at
   706..794, so "did the bullet end below the player" compared against a moving
   target; knockback moved it the other way on the vulnerable pass. The player is
   pinned for the crossing now and the comparison is against the recorded
   position.

## "Do whatever the compiler says" -- gravity is the client's now, 2026-08-23

USER-INSTRUCTED, after asking whether the fall had been made constant-speed and
being told no. All 33 suites green, `fall_probe` **14/14**.

**The decompile says falls DO accelerate**, so that half stands. What it also
says is that this project's gravity was a round number of its own choosing:

    PlayerCharacter and NativeObject BOTH construct gravityAccel_ = 0x56 = 86
    WorldObject::addTime does yvel_ += yaccel_ * moveDT, moveDT in MILLISECONDS
    CLIENT_VELOCITY_UNIT is 1/131.072 px/s per unit

    86 units/ms -> 86,000 units/s2 -> 86000 / 131.072 = 656.1279 px/s2

**660 was 0.59% high.** The docs' own three independent jump-arc fits -- 650.5,
648.1, 656.3 -- already bracketed the decompiled figure better than 660 did, and
thirteen fall parabolas measured off the Hive capture put it at a median 651.

`STAT_GRAVITYACCEL` (0x31) scales it: `gravityAccel_ = (val + 100) * accel / 100`,
so 86 is the BASE and gear can move it. Nothing feeds that stat yet. The 0xac
that also appears is NOT the player -- it is set on a thrown object, next to
`rotate_ = true` and `airAccel_ = 0`.

### The fall itself, from the same source

`Move.minyvel_ / maxyvel_` default to -/+50000 (two independent initialisers)
and `addTime` clamps to them every step: **381.4697 px/s**, symmetric. MEASURED
at 383.3 top speed off the capture, agreeing to 0.5%.

### The three things the user asked about, answered by measurement

The claim was "there is no acceleration while falling anywhere". Their own
capture says otherwise, three ways:

  * **three clean fall onsets** ramp from 0 at **623 px/s2** over ~0.5 s
  * **332 rest-to-descent transitions**, and the fastest reached only 222 px/s
    after 67 ms (p99 120). ZERO of 332 reached even 300 that quickly. Constant
    -speed falling requires every one of them to be at 381 within a frame.
  * the decompile above

Checked that the ramp is not a tracking artifact: the rainbow orb could in
principle smooth a step into a ramp, but at landing the speed drops 347 -> 41 in
0.08 s while the fall ramp takes 0.5-0.6 s. A follower that smoothed the rise
would smooth the stop identically.

**What the user was seeing was real and is fixed**: the build used to keep
accelerating past 700 px/s for the whole drop, because the cap was set beyond
anything reachable. It now ramps briefly and flattens at 381.

### The Blast lift was RE-DERIVED, not re-tuned, and the order is the point

Moving gravity broke three `items_verify` checks: the sideways Blast's apex read
11.06 against a measured 11.00, and its carry lasted 23 airborne ticks against a
measured 22.

**The measurements are the apex and the tick count**, read off footage of a game
running at 656.1279. `blast_ground_horizontal_lift_speed` is the DERIVED
constant that reproduces them, and it had been fitted against 660.

    115.0     at 656.1279  ->  apex 11.06, 23 ticks   -- both observables broken
    114.6775  at 656.1279  ->  apex 11.0000, 22 ticks -- both restored exactly

and 22 ticks at 175 px/s still carries the MEASURED 64.17 px (against
64.26 +/- 0.37 on all six reference casts). The band giving 22 ticks is
109.355..114.822, so this is not balanced on a knife edge.

**Bending the footage figures to flatter a changed constant is how the jump
curve went wrong two passes ago. Re-deriving the constant so the footage figures
still hold is that same move in the opposite direction.**

### Two checks were restating a constant, and it showed

`_check("running sideways Blast lifts", player.velocity.y, -115.0)` and its
standing twin broke on a legitimate re-derivation, while the apex and tick
checks -- the ones carrying the actual measurement -- kept passing. They ask
"was the lift APPLIED", not "what is the constant", so they read
`player.blast_ground_horizontal_lift_speed` now.

**A check written against a constant's value tests nothing and breaks first.**

## Falling: the cap was out of reach, 2026-08-23

USER-REPORTED: "in godot, the character accelerates as he heads toward the
ground while falling. In the actual game, there is no acceleration."
`fall_probe` **12/12**, everything else green.

**Both halves of that report are true, and the fix was neither adding nor
removing gravity.** `terminal_velocity` was 760, which at gravity 660 needs
1.15 s and **438 px** of free fall to reach -- and the Hive room's entire
interior is 422 px tall. So the cap existed and was simply unreachable: the
build accelerated for the whole length of every fall a player could actually
take, while the real game caps early and then holds one speed.

### The number, from two sources that agree to 0.5%

**DECOMPILED.** `WorldObject::addTime` is the shared integrator for every object
in the world:

    newYVel = yvel_ + yaccel_ * moveDT
    yvel_   = clamp(newYVel, minyvel_, maxyvel_)

and the `Move` message defaults those to **-50000 and +50000** -- two separate
initialisers agreeing, at 368766-9 and 376486-9. Through this project's own
`CLIENT_VELOCITY_UNIT` (1/131.072, pinned earlier off `yVel_ = -0x5000` being
156.25 px/s) that is **381.47 logical px/s**.

**MEASURED.** Wildfire tracked through 24 s of the Hive capture -- static
camera, so the room's frame gives the scale:

    top downward speed        383.3 px/s
    99th percentile           372.8
    one clean 0.35 s stretch  holding 355-376 while dropping 109 px

and a quadratic fit to each of thirteen descents puts gravity at a **median 651
against this file's 660**. So the acceleration was never wrong. Only the ceiling
was.

At 381.47 the cap arrives after 0.58 s and 110 px, so everything past the first
tenth of a screen falls flat -- which is what the user was seeing.

### The rise is capped too, and one clamp does both

`minyvel_` is -50000 against `maxyvel_`'s +50000, on the same field pair, so the
clamp is symmetric. Nothing reaches it today (the jump launch is
`230.33 + 2.3615 * stat`, needing Jump stat 64 to cross it; the Blast's vertical
recoil is 288.6 and the hurt launch 156.25), but it is implemented rather than
left as a comment -- it is the same decompiled constant and it costs one clamp.

**And it went in as ONE `_integrate_gravity()`, replacing FOUR copies** of
`velocity.y = minf(velocity.y + gravity * delta, terminal_velocity)`. Three were
known; grep found a fourth. This file already learned once (the seventeenth
pass, HomeChest) that a second copy of a shared rule is how one of them stops
getting fixed -- and the upward clamp would have been easy to add to three of
the four.

### The check that matters is the symptom, not the constant

`fall_probe` asserts the constant against the decompiled field, but the check
worth having is the last one: **most of a real fall is spent at a flat speed.**
A build with the cap set out of reach passes every "does the constant equal
itself" check and still falls wrong. Reverting to 760 fails eight of the twelve,
including **0 of 65 ticks at a constant speed** against 43 of 78.

### Two probe slips, both mine, both the same shape

1. **A teleport does not update `is_on_floor()`.** Straight after placing the
   player in the air it still reported the platform they were standing on, so
   the fall loop exited before it started and the check reported "it landed"
   off zero samples.
2. **The prediction was the CONTINUOUS one.** Semi-implicit Euler moves at the
   post-update velocity for a whole tick, so it covers `g*dt^2*n(n+1)/2` = 115 px
   rather than the textbook `v^2/2g` = 110. Quoting the textbook figure failed
   on correct physics. Same for sweeping the landing tick into an acceleration
   fit, where the floor has already zeroed velocity: it read -35 px/s2.

**Both were the check being wrong about correct behaviour**, which is the same
failure mode this file has recorded three times for probes sharing world state.

## OPEN, and found while grepping for the above

**`PlayerCharacter::endJump` is an ADDITIVE cut, not a multiplicative one.**
DECOMPILED, verbatim:

    if (-0x1389 < yVel_) return;        // slower than -5001 units: do nothing
    yVel_ = max(yVel_ + 30000, -5000);

i.e. releasing Jump adds **30000 units = 228.9 px/s** downward and floors the
result at -5000 units = -38.15 px/s, so you keep a little rise. This build uses
`jump_release_multiplier = 0.35`, a MULTIPLICATIVE cut inferred from the wiki's
"you can control the height of your jump by releasing the jump button".

NOT implemented -- it is outside what was reported and changing two movement
constants in one pass makes neither evaluable. The exact rule is written here so
it is not re-derived.

## Hive's real hitbox, from a debug capture, 2026-08-23

USER-SUPPLIED: a debug-hitbox capture of the boss room -- the boss's own red
box, six orange bullet spawners on it, Wildfire's green box in frame -- with
"the bullets spawn in the middle of the spawners, the spawners do not deal
damage." `hive_boss_probe` **162/162**, everything else green.

**This is a picture of the hitboxes.** Everything before it was a picture of the
ART, which is why it can settle things the fight video could not.

### The ruler is the ROOM, and the player is the check on it

USER-INSTRUCTED: "use the green wf hitbox as a reference for size." The green
box does confirm the scale -- but it is only 20 px across in that image, and a
blurred bright box on black gains about a pixel on every side. Measured against
the room's own frame it reads **16.85 x 37.35 against a known 16 x 36**, i.e. 5%
and 4% oversize: exactly the +1 px blur puts on a 20 px box and cannot put on a
1900 px one.

    room outer 1931.0 x 559.1 px against the transcribed 1588 x 458
    ->  1.2160 and 1.2208 px per logical, AGREEING TO 0.39%

So the frame is the ruler and the player is the CHECK -- and the check is what
told us how much the blur was worth.

### What it gives

    boss  x  668.36 .. 828.33   ->  width  159.98
          y   18.16 .. 229.50   ->  height 211.34, top ON the ceiling
          centre x 748.35

**Four things fall out at once and three of them are confirmations.** The height
211.34 against **211.0 measured off the fight video's art silhouette by a
completely different method -- 0.16%**. The top landing at 18.16 against the
ceiling's own 18. The centre at 748.35 against the 750
`Room.hive_middle_platform_centre_x()` computes off the platform run.

**The WIDTH is the one that moved: 160, against 172 for the art.** Hive's hitbox
is 7% narrower than the sprite drawn over it. **The art capture could never have
shown that** -- it only ever had a silhouette to measure. That asymmetry is the
whole reason a debug capture was worth asking for.

### The spawners

    row heights   68.0, 122.9, 177.3      evenly spaced, 54.9 and 54.5 apart
    left centres  689.00, 690.23, 687.76       mean 689.0, sd 1.0
    right centres 806.60, 815.64, 805.36       mean 809.2, sd 4.6
    each spawner  52.6 x 52.4 -- SQUARE to within a percent

As fractions of the box: **0.236 / 0.495 / 0.753**. The middle spawner sits on
the box's own vertical centre and the other two are symmetric about it -- a
cleaner rule than the 0.211 / 0.474 / 0.737 taken off the fight video, which put
the run 5 px above centre. The two agree on the PITCH to 1% and differ by a
constant, so the difference is one of the two anchorings, and the capture that
draws the rectangles wins.

**A bullet's origin is a spawner's CENTRE, and those are INSIDE the box.** The
2026-08-25 fidelity pass stopped reducing the six measurements to one shared
inset: `LEFT_HOLE_OFFSETS` and `RIGHT_HOLE_OFFSETS` reproduce all six centres
above exactly, including the right-middle spawner's 9 px outward offset. They
are filled orange at the measured 52.6 x 52.4, matching the overlay, but still
create no collision and deal no damage.

The same pass retained the boss rectangle at its measured precision
(`CAPTURE_RECT = Rect2(668.36, 18.16, 159.98, 211.34)`) instead of rounding it
to 160 x 211 and moving its centre to 750.

### Platform correction from the same overlay, 2026-08-25

The older `docs/hive_map.png` pass kept only platform tops and forced every
one-way body to 16 px deep. The debug overlay shows complete collision boxes:
the first twelve are **88 x 53**, the wall-connected thirteenth is **124 x 18**,
and their measured top rows are 349.5, 300.5, 334.5, 300.0, 369.0, 335.0,
371.5, 298.0, 335.5, 349.5, 300.5, 370.0, and 352.0. `HIVE_ONE_WAY_RECTS` and
`tools/mapkit/emit_hive.py` now preserve those full rectangles and half pixels.

### The capture tool was photographing the wrong room

`hive_boss_shot.tscn` ZEROED the player's invulnerability before firing at the
boss. Harmless when Hive's bullets were 8 px and turned at 45 deg/s. At their
measured 18 px and 58 deg/s, **a player parked under the boss dies in about
thirteen seconds** -- measured: 20 damage every ~2.3 s -- so the tool killed its
own player, got teleported to Eschaton, and took the last two frames there. The
`exits=2` in its own log was the tell: the Hive has one exit, Eschaton has two
interactables.

It grants invulnerability now, and **push_error()s if a frame is taken outside
the Hive at all** -- a capture tool has to outlive its subject, and has to
notice when it has not.

## The Hive spawn moves to the wall platform, 2026-08-23

USER-REQUIRED: "spawn the player in the middle of the rightmost platform
connected to the wall." `hive_verify` **66/66**, everything else green.

**The spawn and the exit portal were one constant**, `HIVE_SPAWN`, and moving
the spawn would have dragged the exit across the room with it -- against the
standing requirement that the exit sits "at the LEFT side of the boss area".
They are two things now:

- `HIVE_ENTRANCE` (70.5, 440) -- the capture's cyan entrance box, and what the
  exit portal still uses.
- `hive_spawn_point()` -- **(1510, 353)**, DERIVED rather than written down.

**Only one platform is "connected to the wall" and the transcription says so
without being asked.** Twelve of the thirteen are 88 wide and stop well short of
the shell; the thirteenth is 124 and its right edge lands at 1572 against the
wall's inner face at 1570, i.e. it overlaps into it. `hive_wall_platform()`
finds that platform rather than hardcoding it, the same rule the boss's own
anchor follows, so re-emitting the map moves the spawn with it. It is also the
platform the reference capture shows the player standing on.

### The check that matters is that the spawn HOLDS

The player now arrives on a ONE-WAY platform instead of on the floor, and a
one-way body is exactly what a spawn can drop straight through: the feet start
level with the top, so one tick of gravity before the collision resolves puts
them underneath it. **Asserting the arrival coordinate only proves where they
were put, not that it held.**

`_check_spawn_holds()` runs 1.5 s of real physics and then asks where they are:
still at (1510, 353), on the floor, within the platform's span, above the room's
floor line. That is five checks a coordinate comparison would have missed.

## Hive measured against the fight video, 2026-08-23

USER-SUPPLIED: a 94-second 1080p capture of a no-hit Wildfire solo of Hive,
plus three corrections. `hive_boss_probe` **156/156**, every other suite green,
smoke clean.

**The camera is static and the whole room is in frame**, which is what makes
this capture worth so much: the room's own frame gives the scale, and the boss
holds still while everything else moves.

### The scale, and it self-checks three ways

Read straight off the frame's bright border:

    interior  x 283.5..1635.5 video px  against logical 18..1570  -> 0.87113
              y 355.5.. 723.5           against logical 18.. 440  -> 0.87204

**Two independent axes agreeing to 0.10%.** A third: the platform at logical
x 312 measures 76 video px against the transcription's 88 (0.86), and its top
lands at logical 298.9 against the transcribed 301. So the video's room IS the
transcribed room, and everything below is a real measurement rather than a
proportion guess.

### What the video settled

| | was | MEASURED | how |
|---|---|---|---|
| stage health | 50,000 | **20,000** | the readout over the boss resets to exactly 20000 |
| hitbox height | 272 | **210** | lowest point to the ceiling, the user's own method |
| hitbox width | 172 | 172.2 | **confirmed** |
| boss centre x | 750 | 751.0-751.5 | **confirmed** (the platform anchor was right) |
| hole heights | 0.3/0.5/0.7 | **0.211/0.474/0.737** | launch heights, evenly spaced 55.3 apart |
| firing pattern | left volley / right random | **six fixed phases** | see below |
| bullet speed | 130 | **132.6 +/- 2.3** | path length over flight time, n=16 |
| seek step | 5 deg | **3 deg** | 58.10 +/- 1.31 deg/s at the 51 ms tick |
| shard speed | = bullet | **210.9 +/- 3.2** | n=8, tied to their parent splits |
| split direction | reflection | **180 deg reversal** | see below |
| shard spread | +/-45 (90 apart) | **45 apart** | measured 42.4 +/- 2.1 |
| projectile side | 8 | **18** | 17 video px FWHM on both axes, 280 blobs |
| splits on walls only | yes | **confirmed** 69-73% vs 0-6% on platforms | |

### The boss is isolated by a temporal median

Hive holds still for the whole fight and its bullets do not, so a per-pixel
"how often is this warm" map over 940 frames leaves the boss standing and
erases everything in flight. At the 50% contour: 172.2 wide, centred on 751.5,
top hard against the ceiling, lowest point at logical 228. Swept across the
40/50/60/70/80% contours the height reads 208.7-212.1.

**Two of the three numbers were already right by measurement, not luck** --
172.2 against the 172 from the user's hand-drawn rectangle, and 751.5 against
the 750 `Room.hive_middle_platform_centre_x()` computes off the platform run.
The hand-drawn rectangle was simply 30% too tall.

### The seeking, which is what was asked about

Every bullet tracked, its bearing fitted against time. A bullet holding its cap
traces a constant-rate arc, so those fits are near-perfect and their slope IS
the cap. **Fourteen arcs fit 58.10 +/- 1.31 deg/s** (individually 56.0-60.6).

**At the DECOMPILED 51 ms tick that is 2.96 degrees -- three.** So the tick
survives untouched and only the step moves, 5 -> 3. The user's other reading
turns out to be the accurate one: three degrees every 51 ms is literally "a few
degrees every few frames" at 60 Hz. Turning circle **131 px**, not 76 -- broad
sweeping arcs, which is what the traced paths look like.

**"They are all different" is the CLAMP, not a per-bullet rate.** Sub-cap fits
do occur (27.3, 39.9) and they are what a bullet already pointing near the
player produces. Two measurements say the cap is one number: the fourteen
capped fits, and 4522 samples binned by bearing error whose 90th percentile
sits flat at 72-79 deg/s across every bin from 0 to 180 degrees.

**The pursuit itself is confirmed at 88.6%** -- over 4522 samples, that fraction
of turns went the same way as the bearing to the player. Indifference is 50%.

### The split is a REVERSAL, not a reflection

The fan's centre line, against four candidates:

    vs the REVERSED heading   -4.0 deg,  sd  1.1     <- this one
    vs the wall NORMAL        -4.1 deg,  sd 47.8
    vs the REFLECTION         -4.0 deg,  sd 92.2
    vs the bearing to the PLAYER  -3.5 deg, sd 39.3

**The SPREAD is the discriminator, not the mean** -- three wrong models all
average near zero over four samples while scattering by tens of degrees. The
residual -4 is the parent still turning during its final samples: at 58 deg/s
over half a 0.10 s fit window that is 3 degrees, and widening the window to
0.25 s triples the scatter, which is the signature of exactly that lag.

The decompiled `BounceBullet` reflection was a reasonable thing to reach for --
it is a real fact about the client's generic bouncing projectile. Hive's bullet
does not bounce.

### The firing pattern replaces the stated rule

All six holes run on ONE 3.00 s clock at six FIXED phases, and two independent
12-second windows agree on every phase to within 0.08 s:

    0.00 s  RIGHT middle
    0.39 s  LEFT  middle  )
    0.45 s  LEFT  top     ) three within 0.08 s of each other
    0.47 s  RIGHT bottom  )
    1.42 s  LEFT  bottom
    1.61 s  RIGHT top

Exactly six launches per cycle, so none is being missed. **Both halves of the
stated rule are wrong, in different ways**: the left side is not a volley (its
bottom comes a second after its top and middle), and the right side is a
succession but its order is FIXED -- middle, bottom, top, identically in all
seven cycles. Random ordering repeats that once in 6^6.

Stored as measured rather than reduced to a rule, because no rule falls out of
them. `HiveBoss.FIRING_ORDER` is the single place to change if the real boss
does shuffle and this capture caught one seed.

### THE BUG THE COMPARISON CAUGHT, and it is the lesson of the pass

With `SEEK_STEP_DEGREES` already corrected to 3.0 and `SEEK_INTERVAL` at the
decompiled 0.051, **the build still flew its bullets at 43.8 deg/s.**

`_update_seek` zeroed its accumulator instead of subtracting the interval. Three
16.67 ms frames is 50.0 ms -- just under 51 -- so the seek always waited a
fourth: **66.7 ms, an interval 31% too long**, and 3 / 0.0667 = 45.

**Every constant read correctly the whole time.** Nothing in the file was wrong
to look at. The only thing that showed it was measuring THIS BUILD the way the
video was measured -- tracking its own bullets, fitting the same arcs -- and
getting 43.76 against 58.10.

That measurement is now `_check_delivered_turn_rate()`, which fits the rate out
of the running physics and asserts it against both the video and the constants.
Reverting the one-line fix fails it at 45.03.

**When a constant is measured, check that the clock delivering it is not
quantising it.** A 51 ms interval on a 16.67 ms tick can only ever be 50 or
66.7, and which one you get depends on a line that looks like bookkeeping.

### Verification

`artifacts/hive_paths_compare.png` draws the real traced paths above this
build's own, same room, same axes. Measured back out of its own physics:

    bullet speed    132.53   against the video's 132.60 +/- 2.26
    turn rate        59.14   against          58.10 +/- 1.31
    turning circle  128.4    against         130.8
    shard speed     210.90   against         210.90 +/- 3.20

Each correction's probe checks were confirmed to FAIL on the previous values
before being accepted.

## Three Hive defects: no figures, no reset, bullets on a clock, 2026-08-23

USER-REPORTED, all three, and all three were one shape: a rule that was written
down somewhere and only half-applied. `hive_boss_probe` **134/134**, every other
suite green, smoke clean.

### 1. Shooting the boss showed no numbers

"the numbers should show up when I shoot the boss just like when I hit the
training dummy."

`HiveBoss.take_damage()` mitigated, subtracted and flashed -- and stopped there.
`TrainingDummy.take_damage()` does one more thing it did not: spawn the figure.
**The signature was the tell**: the boss took the impact point as
`_hit_position`, with the leading underscore that is GDScript for "deliberately
unused", so every shooter in the project was already handing it the one value it
needed and it was being dropped on the floor.

Fixed by reaching for the dummy's own `_spawn_number()` -- same DamageNumber
script, same DECOMPILED type selection, same impact-point placement, same
`damage < 1` early return -- rather than writing a second figure system. The
probe asserts the two share a script, not merely that they behave alike.

The figures are parented to the ROOM, not to the boss: hung off the boss they
would be dragged out of the world by the stage-4 `queue_free()`, so the last
hits of the fight would vanish mid-flight.

### 2. The boss followed you out of the room

"the boss/boss room should reset once the boss is finished, like every time I go
back to eschaton if I die or kill it."

`Room._clear_map()` frees the previous map BY GROUP, and `hive_boss`,
`hive_projectiles` and `hive_residue` were not on that list. A trace of a real
death run is what showed the size of it -- the player was killed at t=9.4 s and
teleported to Eschaton, and **the boss went on firing**: six more seeking
bullets spawned at hive hole coordinates over the next three seconds and chased
the player across the hub.

Everything else followed from that:

  * it kept its `stage` and `stage_health`, so dying on stage 3 gave you a
    stage 3 boss on the way back in -- the fight never restarted
  * re-entering built a SECOND boss on top of the first, both drawing their own
    readout, both firing
  * its contact damage stayed live in ESCHATON

**The comment on `_spawn_hive_boss` already claimed this worked** -- "re-entering
it should be a fresh fight, which falling out of `_build_map` gives for free".
It was true of the half that builds and had never been true of the half that
clears. Three group names is the entire fix.

### 3. Bullets were on a clock, and the clock WAS a range gate

"hive's bullets keep disspearing, they shouldn't dissapear for no reason."

`HiveProjectile.lifetime` was 6.0 s. At 130 px/s that is 780 px of travel inside
a room 1588 px wide, so bullets winked out mid-air having split nothing, stuck
nothing and hit nothing. **That is a range gate**, and it contradicts the rule
the seeking behaviour is built on and documented against: "NO RANGE GATE -- it
chases the player anywhere on the map".

MEASURED with the clock disabled -- nine launches (three of the boss's holes
crossed with the player parked at three spots) plus an uncapped minute of the
real fight:

  * all nine flights ended on their own, on a wall split or on the player, so
    the clock was never what terminated them
  * they took 3.2 s to 20.9 s, and **six of the nine needed more than the 6.0 s
    they were being given**
  * uncapped, the fight does not run away: live projectiles plateau at 32-41
    across a full minute rather than climbing

Now `max_lifetime`, 30 s, and RENAMED because `lifetime` is what invited the
misreading in the first place -- it is a runaway guard, not a design lifetime.
30 s is 1.4x the worst flight measured and 2.4x the room's own straight-line
bound (the diagonal, 1653 px, 12.7 s at 130 px/s). A 90 s fight ends 283
projectiles and **not one of them on the guard**.

There is still a clock at all because a seeking bullet can in principle orbit
forever -- its turning circle is 76 px and a player standing inside that circle
is a target it can lap without ever crossing. Nine launches not doing it is not
proof it cannot. If it ever fires in play that is a bug in the seeking, not a
number to lower.

### The probe checks were confirmed to FAIL on the broken build

All three fixes were reverted one at a time and the new checks re-run, because a
check that has only ever been seen passing has not been tested:

| reverted | checks that failed |
|---|---|
| the `_clear_map` group names | 11, incl. "it fires nothing into the hub" got 18 bullets, and "exactly one boss" got 2 at stage 2 with 48,766 left |
| the clock back to 6.0 s | 5, incl. the bullet dying at 6.52 s against the room's 11.31 s width |
| the `_spawn_number` call | 4, incl. the end-to-end "shooting it really does put numbers up" |

### And a capture, because a figure is only checkable by eye

`tools/hive_boss_shot.tscn` writes a third frame now, `artifacts/hive_numbers.png`,
shot through the real weapon from below the box firing up. The probe can assert
a DamageNumber was constructed without a single one of them being legible on
screen -- which is the same trap as the pass that found the staging and contact
damage "missing" when both were implemented and imperceptible.

## Bullets split on WALLS only; shards stick to anything, 2026-08-22

USER-STATED: "the projectiles shouldn't split when they hit platforms. the
lingering ones can stick to platforms tho." `hive_boss_probe` **103/103**,
everything else green, smoke clean.

The two stages now mask different layers -- `BULLET_SURFACE_MASK` is layer 1
(Solid Walls) alone, `SHARD_SURFACE_MASK` is 1|2 (walls and one-way floors) --
so a bullet flies straight through the thirteen-platform run and only divides on
the room's shell, while a shard stops on whatever it meets and leaves its
residue there.

**This is what the original wording already said** and the first build missed:
"it diverges into 2 shards on contact with a WALL". Splitting on platforms had
turned thirteen ledges into thirteen shard factories.

**The asymmetry is the whole rule**, and it is worth stating as a rule rather
than as two masks: the thing that MULTIPLIES only does so on the room's outer
shell; the thing that LINGERS can linger anywhere the player can stand.

### One more probe slip, and it is the third of this kind

**An inserted check cleared state an existing check downstream depended on.**
The new platform tests went in directly after "the shard is consumed" and their
`_clear()` wiped the floor residue before the original "it left a residue" ran.
Moved to the end of the function.

That is now three variants of one mistake in this file alone -- a check spending
damage a later check assumed pristine, a check timing something that had already
expired, and now a check clearing something a later check needed. **Probe steps
share mutable world state; a new one goes at the END unless it has a reason not
to.**


## "Implemented" and "perceptible" are different things, 2026-08-22

USER-REPORTED: "can u make it so that the boss deals 45 dmg to the player if I
run into it, and the stages thing." **Both were already implemented and both
were already passing.** Driving the real controller confirmed it:

- standing inside the boss box takes the player **80 -> 35** -- exactly 45, once,
  with their own 1500 ms window blocking the rest
- **live weapon fire really does reduce `stage_health`**

**They were INVISIBLE, not missing.** The boss had no hit flash and no readout,
and a stage is 50,000 damage against a starting weapon that measures **~28 dps**
in the probe -- so one stage is nearly **thirty minutes** of sustained fire with
nothing on screen changing. From outside, "not implemented" and "implemented and
imperceptible" look exactly the same.

**THE LESSON: when a user reports a finished feature as missing, check whether
they can SEE it before rebuilding it.** Asserting the probe passes would have
been true and useless.

Added, so both are legible:

- **The white hit flash** every other damageable thing in this build already
  has -- the same DECOMPILED 132 ms curve, painted over the box rather than
  through a shader because there is no sprite to hang a material on.
- **A stage readout above the boss**: `STAGE n/4` plus the damage left, and a
  bar. When the 50,000 is done but the fifteen seconds are not, it reads
  `CLEARED, 4.3s` -- that wait was otherwise completely invisible. The real game
  shows a bare number over the boss (it reads "20000" in the user's own
  capture), which is what this mirrors.

`hive_boss_probe` is **94/94** and now includes an END-TO-END check that a real
weapon shot reaches the boss, not just that the hurtbox is on the right layer --
the hurtbox checks alone would pass on a boss nothing could actually hit.

**Worth a decision from the user: 50,000 a stage against ~28 dps is ~30 minutes
per stage, two hours for the fight.** The number is theirs and is implemented as
given; the starting weapon may simply not be the intended one for it.

### TWO MORE PROBE SLIPS, both mine, both the same shape

1. **A check spent real state that a later check asserted was pristine.** The
   new live-fire check chipped 42 damage off stage 1, so "the whole fight is
   4 x 50k" read 199,958. It restores the boss now.
2. **A timing check ran long after the thing it timed.** The flash check sat
   after the stage tests, by which point a dozen awaits had elapsed and the
   132 ms flash was long over -- so it measured an expired flash and called it a
   failure to expire. It fires its own fresh hit now.


## HIVE IS IN: four stages, both firing patterns, seeking bullets, 2026-08-22

`hive_boss_probe` **86/86**, `hud_health_probe` 5/5, and all 20 other suites
unchanged and green, smoke clean. The full spec now lives in
`docs/START_NEW_CONVERSATION_PROMPT.md` under "HIVE, the first boss"; this entry
records only what was learned or corrected getting there.

**NO TEXTURES anywhere in the fight** -- USER-INSTRUCTED -- so the boss, its
bullets, its shards and its residue each draw their own hitbox. Room ART is a
separate, unfinished job and is still off; see `hive_decor.gd`.

### Everything the user corrected this pass, and what each one taught

- **"the boss is off centre".** It was anchored to the room's numeric middle,
  794 -- which is the exact right EDGE of the platform spanning 706..794, not
  any platform's centre. The user's instruction was "above the middle of the
  middle platform, exactly", and in the real room those presumably coincide; in
  this transcription they are 44 px apart. `Room.hive_middle_platform_centre_x()`
  finds the platform rather than hardcoding 750, so re-emitting the map moves
  the boss with it.
- **"the first projectile needs to be seeking"**, then **"the bullets do NOT
  seek nearly enough, why do they turn so slow... not in a straight line, in a
  circle."** The user had given two readings of the rate -- "a few degrees every
  few frames" and "5 degrees every 200 milliseconds" -- and the first build took
  the second, 25 deg/s.
  **THE ARITHMETIC PICKS THE RIGHT ONE.** A constant turn rate traces a circle
  of `speed / rate`. At 130 px/s, 25 deg/s is a **298 px** radius -- wider than
  the room is TALL (458), so the path is visually a straight line. 5 degrees per
  DECOMPILED 51 ms tick is **98 deg/s**, a **76 px** circle, which reads as an
  arc. And 51 ms is about three frames at 60 Hz, i.e. literally "every few
  frames" -- so that half of the user's description was the accurate one and the
  "200 milliseconds" was the loose one.
  **When two user figures disagree, work out which one the reported behaviour
  requires rather than picking one.** The range gate is gone too -- USER-REQUIRED
  "no matter where he is on the map" -- and a bullet fired away from the player
  now turns around and comes back. The client's own 300 x 150 forward search box
  is kept as `CLIENT_SEEK_RANGE`, recorded but unused.
- **"projectiles dont dissapear once they hit the player".** They were freed
  only when `take_damage` returned a nonzero amount -- so anything touching the
  player inside their 1500 ms invulnerability window was refused and then kept
  flying, still overlapping, retrying every tick. Consumed on CONTACT now,
  whatever the hit does.
- **"the lingering things take a full second and a half to go away".** Read as a
  SPEC rather than a bug report, because this build did 3.0 s and not 1.5 -- so
  it cannot describe this build and must describe the real game. It replaces an
  UNVERIFIED constant that was flagged as wanting a real figure.
- **"the boss needs to be able to take damage".** It had `take_damage()` but no
  Area2D on layer 5, so `Projectile._find_receiver()` could never reach it. It
  simply could not be shot.
- **"the health counter... doesnt actually go down".** `InventoryUI._process`
  only called `queue_redraw()` when the hovered interactable or the facing
  changed. `PlayerStats.health` was always right; the screen was stale. **This
  project's own trap 7, verbatim.** Polled in the same `_process` that already
  polls the prompt. `tools/hud_health_probe.tscn` watches what the HUD has
  PAINTED, not PlayerStats, because PlayerStats was never the broken half.

### THREE PROBE BUGS, all mine, and all worth remembering

1. **A ratio band guessed instead of derived.** "4-6 player-heights" when
   272/36 is 7.56 -- the WIDTH ratio applied to the height. The SECOND time in
   this project a size check has been written against the wrong reference
   dimension. Now in the standing rules.
2. **`await get_tree().physics_frame` resumes at the END of the step already in
   flight**, so one await can return with no `_physics_process` having run since
   the state was set. The left-volley check read zero bullets; the right-side
   check beside it passed on one await only because earlier awaits had shifted
   the phase -- an accidental dependence on ordering that makes a check lie.
3. **A DEAD ACTOR READS AS A ZERO MEASUREMENT.** The seeking check spawned its
   two bullets four px off a platform corner; both died within three frames.
   "How far did it turn" then reported 0 degrees -- indistinguishable from "it
   did not turn" -- and the non-seeking CONTROL case passed vacuously for the
   same reason. Assert the thing still EXISTS before measuring it.

### A FOURTH probe/code slip, from the same pass

**A duplicated `const` is a parse error, and a parse error looks exactly like a
hang.** Editing `hive_projectile.gd` by text surgery left TWO
`const SEEK_INTERVAL` declarations; Godot then failed to resolve the whole class
and the probe produced no output at all until stderr was read on its own. That
is trap 0b, and the fix is the one the docs already give: when a probe prints
NOTHING, read stderr first.

### Open on Hive

- `succession_gap` 0.25 s is UNVERIFIED -- "in succession" came without a rate.
- Hole positions (0.3/0.5/0.7 down each edge) are INFERRED from the capture.
- Bullet speed, lifetime and the 8 px projectile square are eyeballed off a
  640 x 360 re-encode. A native-resolution or debug-hitbox capture replaces all
  of them.
- The room's terrain ART. The `sc` set NAMES its background bands in the alias
  table and its terrain TYPES in the wall table, but nothing maps a type to a
  sprite -- see "The alias and wall tables" in `docs/BPB_FORMAT.md`.


## HIVE IS IN: hitbox, placement, both firing patterns, 2026-08-22

`hive_boss_probe` 55/55, `hud_health_probe` 5/5, everything else unchanged and
green, smoke clean. NO TEXTURES anywhere in it -- USER-INSTRUCTED -- so every
box drawn IS its own hitbox and the picture cannot disagree with what can hit
you. See `artifacts/hive_fight.png`.

### The hitbox, measured off the user's annotated capture

USER-INSTRUCTED: "the hitbox should be the inside of the black rectangle that I
drew around the boss", with Wildfire in frame as the reference.

**The scale is the only measurement that image can give.** Wildfire's sprite
reads about 63 px tall there; the shell renders 39 logical px against its 36 px
physics box (`docs/BPB_FORMAT.md` section 3, VERIFIED), so the image runs at
**63 / 39 = 1.615 image px per logical**. The drawn rectangle is about
278 x 440 image px:

    278 / 1.615 = 172 logical wide
    440 / 1.615 = 272 logical tall

EYEBALLED, +/-10% -- the rectangle is hand-drawn and the sprite extent is read
by eye. But it is a RATIO against a quantity pinned independently, and the
sanity readings hold: 7.6 player-heights, 10.8 player-widths, about two
platforms across, and 64% of the room's 422 px interior, which is what the
capture shows. `hive_boss_probe` asserts all of them.

### Placement, and a discrepancy the transcription cannot satisfy

USER-STATED: "the middle of the boss is in the middle of the room above the
middle of the middle platform, exactly."

The x is the room's own middle, **794**. The box hangs from the ceiling
(y 18..290), which is where the capture puts it, and 290 clears the highest
platform row at 300.

**BUT the room's middle and "the middle platform" do not coincide in this
transcription.** 794 is the exact right EDGE of the platform spanning 706..794;
the two nearest centres are 750 and 891. The room's middle is used because the
user says "middle of the room" first and qualifies it with "exactly". If the
platform is the intended anchor it is one line in `Room._spawn_hive_boss`.

### The two firing patterns

USER-STATED: "the bullets come out of the holes on the sides of the boss. The
left 3 holes all fire at the same time, every 3 seconds. the right holes fire
every 3 seconds as well, but not at the same time, but they fire in succession
in random order."

Two independent 3-second clocks. LEFT is a volley -- three bullets on one tick,
from three different holes, same x. RIGHT is a burst -- three bullets one after
another, order shuffled every cycle by the boss's OWN RNG (seedable, so the
probe can assert the order varies without depending on the global generator).
`succession_gap` is 0.25 s and is UNVERIFIED: the user said "in succession"
without a rate.

Hole positions are at 0.3 / 0.5 / 0.7 down each edge -- INFERRED from the
capture, not measured.

### Projectiles: same chain, no textures, square hitboxes

Bullet 20 -> two shards 45 degrees apart (±22.5), 35 each -> residue, 45. Reflection is
the DECOMPILED perfect bounce (`BounceBullet::internalUpdate`, `-lastVel`, no
damping, corner counts once), so no speed is lost in the split.

**Hitbox is an 8 px square for every stage** -- USER-INSTRUCTED "just make the
hitboxes for them a square, eyeball the size based on the video". The video's
projectiles read 8-10 video px at roughly 1.28 video px per logical, i.e. 6-8
logical. EYEBALLED, and the probe pins it as a ratio (half the player's width,
a tenth of a platform) rather than restating the constant.

### FIXED: the HUD health counter never went down

USER-REPORTED. It never did. `InventoryUI._process` only called `queue_redraw()`
when the hovered interactable or the facing changed, and nothing in PlayerStats
pokes the HUD -- so the readout kept whatever number it was last painted with
while `PlayerStats.health` was always correct underneath. **This project's own
trap 7, verbatim**: "a Control's `_draw()` only runs on `queue_redraw()`", the
same shape as the bug that once stopped the chest prompt appearing.

Fixed by polling health and energy in the same `_process` that already polls the
prompt -- one mechanism rather than two. `tools/hud_health_probe.tscn` watches
what the HUD has PAINTED (`_shown_health`), not `PlayerStats.health`, because
PlayerStats was never the thing that was wrong.

### Two probe bugs caught, both mine

- A ratio band written as "4-6 player-heights" when 272/36 is 7.56 -- the band
  guessed instead of derived. **The second time in this project a ratio check
  has been written against the wrong reference dimension.** Derive the band.
- `await get_tree().physics_frame` resumes at the END of the step already in
  flight, so one await can return with no `_physics_process` having run since
  the state was set. The left-volley check read zero bullets; the right-side
  check next to it passed on one await only because earlier awaits had shifted
  the phase -- an accidental dependence on ordering that makes a check lie.


## HIVE: boss REMOVED, room ART in, 2026-08-22

USER-DIRECTED mid-task: "remove the boss itself, let's just work on the room
textures... add the background and all that." The boss, its three-stage attack
and their probe are DELETED -- `hive_boss.gd`, `hive_projectile.gd`,
`hive_residue.gd`, `hive_boss_probe`, `hive_boss_shot` -- along with the room
wiring that spawned them. Everything learned about them is preserved below so
it does not have to be re-derived.

All suites green: `hive_verify` 53/53, `hurt_probe` 41/41, `travel_verify`
49/49, the rest unchanged, smoke clean.

### THE ROOM'S ART IS THE `sc` SET, and getting there took a wrong turn

USER-STATED: "the sprites are all gonna be in texture files titled sc because
hive is an sc midboss."

**I had concluded it was `cave`, and the reasoning is the part to remember.**
The room's background in `docs/hive_map.png` autocorrelates at a period of 630
image px, and the `cave` set ships a 630 x 634 orphan sprite (315.0 logical), so
630 / 315.0 came out at **exactly 2.000** -- and got written up as a second
independent confirmation of the map scale AND as proof of the art set. Then I
rendered that sprite: it is a flat blue-grey blob, nothing like the room's
arched stone.

**TWO NUMBERS AGREEING IS NOT EVIDENCE WHEN NOBODY LOOKED AT THE PICTURE.**
Retracted in `tools/mapkit/emit_hive.py` rather than quietly deleted. The map
scale of 2.000 is unaffected -- it rests on the player's own debug hitbox in the
capture (32 px / 16 logical), which is exact and independent.

### THE ANSWER WAS IN THE .bpb ALL ALONG: the ALIAS and WALL tables

USER-DIRECTED, twice, and they were right both times. `BpbDocument` has parsed
`aliases` and `walls` since it was written -- top-level field 2 and field 3, in
`docs/BPB_FORMAT.md`'s own schema -- and NOTHING in this project had ever read
them. See that doc's new section for the full write-up. In short:

- **`Wall` is a list of TERRAIN TYPES, not sprites.** Its values are 0..5 in
  declaration order in every set, and the same vocabulary repeats across zones:
  every set has `ledge`, almost every one has `wall` and `external`. A level
  references terrain TYPES and the set supplies the art. `ledge` is this
  project's one-way platforms, `wall` its solid rects -- which is already how
  `Room` models a map.
- **`Alias` is a list of NAMED SPRITES**, nearly all of them ORPHANS -- the same
  signature the Home starfield and Eschaton nebula had.
- **`skytop` / `skymid` / `skybottom` is a zone's three-band background**, and
  the trio appears in `sc`, `scboss` and `city` alike. That is now drawn:
  `HiveDecor` puts the three `sc` bands behind the room and the geometry stays
  the honest blockout on top.

**STILL UNKNOWN: which sprite draws each wall type.** That mapping is in neither
`.bpb`, so terrain art stays off.

### The earlier by-name guessing, and why it is gone

USER-REPORTED: "looks terrible", "i dont think that any of the textures are
correct". Correct on both counts. `HiveDecor.DRAW_ROOM_ART` is **false**, so the
room draws the honest blockout -- this project's own rule, the one
`EschatonDecor.DRAW_PLATFORM_ART` already follows: an empty space is honest, a
wrong sprite is not.

**Every clip below was chosen BY NAME.** `sc.scbg1` is "the backdrop" because it
is big and called bg. That is not evidence.

**THE PIXEL MATCH WAS TRIED PROPERLY AND IT RULES THE APPROACH OUT.**
`docs/hive_map.png` is a capture of the real room at a measured 2.000 image px
per logical, and one logical px is two atlas px -- so the capture is **1:1 with
the atlas**, and matching it against the atlas pages should name the exact
sprites. A normalised cross-correlation was written and SELF-TESTED first: cut a
window out of an atlas page, match it back, **1.0000 at the exact coordinate**.
Run against the real room over all four `sc` pages, at 1:1 / half / quarter /
double scale and horizontally flipped, **the best score anywhere was 0.81**, and
the hits were nonsense (a turret, a patriarch, a tshooter).

**The room's pixels are a runtime composite** -- backdrop, mid-ground, mist and
lighting blended before display -- so no single atlas region matches the final
image. Pixel matching cannot recover the source. That is a real finding and it
closes the obvious door.

**WHAT THE `.bpb` FILES ACTUALLY CONTAIN**, since this was asked directly. Per
set there are exactly two, documented in `docs/BPB_FORMAT.md`: `<set>.d.<hash>`
(descriptor as downloaded) and `<set>.m` (mip descriptor, "the one to read").
Between them they carry the sprite rects, the clips, the states, and per-frame
PART LISTS -- and a part list does say where each sprite goes, but only WITHIN a
clip. **Nothing in either file says where a clip goes in a room.** `set.m.bpb`
is not a level manifest either; dumping its wire format gives a six-clip art set
(`set.wall`, `set.background`, `set.merchant`, `set.merchantcover`,
`set.prevdoor`, `set.set`).

**So the open question is where the room layout lives.** If the user's StarBreak
installation has level/map data outside `assets/texture`, that is the thing to
get -- it would give exact clip placements and end the guessing. ASK BEFORE
GUESSING AGAIN.

### What the by-name guess placed -- `scripts/hive_decor.gd`, currently off

Modelled on `EschatonDecor`: art is placed ON the transcribed collision rects,
never at hand-found offsets, so the picture and the physics cannot drift apart.
Render it with `tools/hive_room_shot.tscn` (artifacts/hive_room_art.png).

    backdrop     sc.scbg1     2702.5 x 2354.0   tiled, phase-anchored
    midground    sc.mbg2      1411.5 x  565.6   the arch band
    mist         sc.floormist / sc.backmist, both 45f 2970 ms loops
    borders      sc.strutedge  144.0 x  32.0    horizontal runs
                 sc.dropwall    32.0 x 272.0    the two vertical ends
    ledges       sc.mledge32/64/96/128/160, nearest authored width, tiled
    lights       sc.rooflight  321.0 x 232.0    137f 9042 ms loop

**THE LEDGES SELF-VALIDATE and it is the strongest evidence in the pass.** The
`sc` set's `mledge*` clips are authored 53.76 / 70.26 / 86.76 / 102.26 / 118.26
logical wide. The room's platforms were transcribed *independently* -- colour
keyed off the user's map at a scale measured from the player's hitbox -- and
came out **twelve at 88 and one at 124**. 88 against mledge96's 86.76 is
**1.4%**; 124 against mledge160's 118.26 is 4.6%. Two unrelated measurements
landing that close is what says both are right.

**A first pick was wrong and the render caught it in one cycle.**
`sc.thinwall` (16.0 x 144.0) was chosen for the perimeter because the room's own
wall is 18 thick. It is a vertical PANEL, not a border run: 208 tiles of it
turned the top and bottom into a bright cyan striped band that dominated the
picture. `sc.strutedge` replaced it. Rendering and LOOKING is what fixed this,
after a pass in which not looking is what caused the `cave` mistake.

### STILL OPEN on the art

Against the user's own capture the render is the right family but not yet right:
the mid band reads too magenta where the reference is blue-teal, the ledges look
smaller and sparser than the reference's, and the reference's border is one
continuous lacy run where this is a row of separate slabs. `sc` also ships
`arch/arch2/farch/warch`, `pillar1..9`, `fledge160/224`, `dplat`, `wplatform`,
`glows` and `scbg2/scbg3/mbg/mbg3`, none of which are placed yet.

### Preserved from the deleted boss work, so it is not re-derived

- **`sc.hive` is the boss art**: 88.5 x 101.5 logical, 46 frames / 3036 ms, one
  state. NOT `scboss` -- `scboss.bossbody` is 993 x 942, twice the room's height.
- **Projectile art**: `sc.tbullet` 18.8 x 16.0 (red ball), `sc.shard` 29.0 x
  30.7 (orange burst), `sc.drip` 14.5 x 37.5 (the residue). The names match the
  user's vocabulary; the colours argued the other way and were never settled.
- **USER-STATED attack**: bullet 20 damage, splits on a wall into 2 shards 45
  degrees apart (±22.5), shards 35, shards leave a residue doing 45. Hitboxes are the
  texture inset "1 or 2 squares".
- **DECOMPILED `BounceBullet::internalUpdate`**: reflection is PERFECT
  (`xVel_ = -lastXVel`, no damping), it uses the velocity from BEFORE the tick,
  a corner costs ONE bounce not two, and at zero bounces the bullet stops dead
  rather than despawning.
- **DECOMPILED seeking**: re-targets every 51 ms (`sinceSeek_ >= 0x33`) over a
  300 x 150 logical box thrown forward along the heading; the steer is +/-20 or
  0. The user's observed rate is ~5 degrees per 200 ms.
- **Neither "hive" nor "plinko" appears in `mvmmoclient.exe.c`** -- boss
  patterns are server-side.
- **The white-flash hitbox method could not be carried by the supplied 640x360
  capture**: over 181 frames the flash box measured SMALLER (99 x 138) than the
  boss's own drawn extent (113 x 142), which cannot happen if the flash covers
  the sprite. `tools/mapkit/flashbox.py` and `locate.py` are kept and
  documented. A native-resolution capture would settle it.

### Mission rules, DONE earlier this pass and still in

`Room.in_mission()` drives all four: [H] refused inside a mission, no stat
changes (lifted 2026-11-05: stats change during missions now), no item spawning (`/give` only), and dying returns you to Eschaton at
full health.


## HIVE, PART 1: mission rules in, boss RECONNAISSANCE done, 2026-08-22

**PAUSED at the user's request, mid-task, with the repo green.** `hive_verify`
53 / 53, `hurt_probe` 41 / 41, everything else unchanged, smoke clean. What
follows is everything found so far, because the expensive part of this task is
the reconnaissance and none of it should have to be redone.

### DONE and checked: the four mission rules

All USER-REQUIRED, all independent of the video, all in `hive_verify`:

- **`Room.in_mission()`** is the single predicate. One rule, three
  consequences, so the next mission map inherits all of them for free.
- **[H] is refused inside a mission.** This REVERSES the earlier "[H] to leave"
  placeholder, which existed only while the Hive had no other exit. The old
  expectation is written into `hive_verify`'s comment rather than deleted.
- **Stats cannot be changed inside a mission** -- gated in
  `CharacterUI._step_mark()` rather than at the two key handlers, so anything
  else that ever drives the mark inherits it.
- **Items cannot be spawned inside a mission** -- `/give` only. `/items` and
  `/item` just print the registry, and `/hurt` is how a mission gets tested.
- **Dying returns you to Eschaton** (`Room.player_died()`), through `travel_to`
  so death gets the loading card, the music swap and the portal invulnerability
  like any other arrival. Health is restored BEFORE the trip, or you arrive at
  zero and die to the next thing that touches you.

A nice accident worth keeping: the death check in `hive_verify` FAILED at first
because arriving through the mission portal grants 5 s of invulnerability, so
the killing blow was refused. The two rules agreeing is the point.

### THE BOSS'S ART IS IDENTIFIED, and it is NOT in the `scboss` set

**`sc.hive`** -- the `sc` (Star Cathedral) set, not `scboss`.

    sc.hive               1 state, 46 frames, 3036 ms
                          bounds pos(-38.5, -99.0)  size 88.5 x 101.5 logical

Related and probably part of the same actor:

    sc.spirithive         2 states  116.0 x 224.5   (8f 528ms / 19f 1254ms)
    sc.spirithiveoverlay  2 states  132.7 x 204.3   (14f 924ms / 17f 1122ms)
    sc.generator          1 state   321.0 x 435.4   45f 2970ms
    sc.spiritspawner      3 states   53.5 x  68.0
    sc.enginespawner      4 states   49.5 x  40.0

**`scboss` is a DIFFERENT, much larger boss** -- `scboss.bossbody` is
993 x 942 logical, more than twice the Hive room's entire height. Do not reach
for it. It does carry `scboss.plinkos` (3 states, 25 x 25 and 28 x 28 logical),
which is almost certainly the bouncing projectile art and matches the user's
description of Hive's attack exactly.

### THE HITBOX: the white-flash method under-reads on this capture

USER-INSTRUCTED method: "the boss flashes white when he is being damaged; take
the farthest point that is turning white." Implemented and run --
`scratchpad/locate.py` + `flashbox.py`, which locate the boss per frame by its
pale near-neutral mass (the camera moves, so a fixed rect is useless) and then
take the bbox of fully-saturated pixels around it.

Over 181 frames, 146 of them flashing:

    boss pale bbox    median 113 x 142 video px, max 137 x 180
    flash bbox        median  99 x 138, p95 121 x 169, max 134 x 176

**The flash bbox is SMALLER and noisier than the boss's own drawn extent**,
which it cannot be if the flash covers the sprite. The capture is 640 x 360
and heavily compressed, so the additive flash never cleanly saturates every
pixel -- only the brightest parts reach 250+. The method is sound; this
particular capture cannot carry it.

**`sc.hive`'s authored 88.5 x 101.5 is the better basis**, and it broadly
agrees: 113 video px / 88.5 logical = **1.28 video px per logical**, which also
puts the visible arena at roughly 500 x 250 logical -- a plausible zoomed-in
camera, and it resolves a contradiction that came up earlier (the room is 1588
wide, so the video is clearly showing only part of it). The vertical reads
1.40 rather than 1.28, and the pale mask over-reading the glow and tendrils is
the obvious reason.

**What would settle it:** a capture at native resolution rather than a 640 x 360
re-encode, or a debug-hitbox capture of the fight (the same kind that
calibrated Eschaton). Ask before guessing.

### DECOMPILED: the bouncing projectile, exactly

`BounceBullet::internalUpdate` is complete and unambiguous:

- **Reflection is PERFECT -- no restitution loss.** `xVel_ = -lastXVel`.
- It uses the velocity from BEFORE the tick's move, not after, because the
  collision may already have zeroed it.
- **A corner hit (both axes blocked) costs ONE bounce, not two.**
- At zero bounces left the bullet **stops dead** -- both velocities zeroed --
  rather than despawning on the spot.
- `setMovement(angle)`: `(angle + 360 + jitter) % 360`, so angles are whole
  degrees, and the item's own jitter is added here.

### DECOMPILED: seeking

- **Re-targets every 51 ms** (`sinceSeek_ >= 0x33`), NOT every frame. The user's
  estimate was "5 degrees every 200 ms"; the cadence is the client's and the
  rate is the user's, so ~1.3 degrees per 51 ms tick.
- **Search box is 300 x 150 logical**, extending FORWARD in the facing
  direction (`0x25800` x `0x12c00` mPixel, offset by the full width when facing
  left), vertically centred on the projectile.
- The steer is set to **+20 / -20 / 0** -- zero when the heading already matches
  the target angle. The sign comes from comparing two `safeAtan2` results.

### NOT in the client at all

`grep -i hive` and `grep -i plinko` over `mvmmoclient.exe.c` return NOTHING.
Boss behaviour is server-authoritative, so the client carries the projectile
PRIMITIVES (above) but not Hive's pattern. That has to come from the video.

### What Part 2 should do

1. **Ask for a better capture** if the hitbox is to be measured the user's way.
2. Work out Hive's attack pattern from the video -- how often it fires, how many
   projectiles, spread, initial speed, how many bounces, and the damage
   escalation per bounce ("multiply and increase in damage with every bounce").
3. Build the boss on `sc.hive` art, the projectile on `scboss.plinkos`.
4. The post-kill exit portal on the LEFT of the arena (USER-REQUIRED).

Scratch analysis lives in the session scratchpad (`hive.mp4`, `locate.py`,
`flashbox.py`); re-extract with `tools/video_frames.swift` if it is gone.


## The client audit: unit chain pinned, knockback exact, two wiki rules in, 2026-08-22

USER-INSTRUCTED: "do whatever the client says." `tools/hurt_probe.tscn` is
41 / 41 and everything else is unchanged and green.

### THE BIG ONE: the client's units are now pinned, and they check out

Every velocity constant in `mvmmoclient.exe.c` is now directly convertible.
`Player.CLIENT_VELOCITY_UNIT` carries the chain; the short version:

1. **mPixel = client px << 8.** `PlayerCharacter` sets its own box as
   `hmp_ = charDesc_->h_ * 0x100` / `wmp_ = charDesc_->w_ << 8`, and every
   other `wmp_`/`hmp_` assignment in the file is the same shift.
2. **client px = half a logical px** -- this project's own measured
   ATLAS_TO_LOGICAL 0.5. So **1 logical px = 512 mPixel**.
3. **`xmp += (vel * dt_ms) >> 8`**, and `walk()` sets
   `moveXVel_ = walkSpeed << 8`. So **1 velocity unit = 1/256 mPixel per ms**.

Multiplying out: **1 unit = 1 / 131.072 logical px/s.**

**And it validates against something measured years of passes ago.** The
client's `gravityAccel_ = 0x56` (86) against its knockback launch
`yVel_ = -0x5000` (20480) returns to the launch height in 2*20480/86 = 476.28
of its time units -- a unit-free number. Run 156.25 px/s through that and the
implied gravity is **656.1 logical px/s2**, against the **660** this project
fitted from footage. **0.6% apart.** Two decompiled numbers, pushed through the
chain, reproduce a constant nothing in the chain knew about.

Consequences worth knowing:

- **`moveXVel_ = walkSpeed << 8`**, so a character moves `walkSpeed` mPixel per
  ms, i.e. `walkSpeed * 1000/512` logical px/s. Wildfire's measured 140.49 px/s
  implies an internal `walkSpeed_` of **71.93** -- call it 72. The displayed
  SPEED stat is 22, so the two are NOT the same number and
  `characterUtil::statLevel()` is the map between them. That is the
  displayed-vs-internal stat problem, now with one solved data point.
- **Jump is the same shape**: `yVel_ = -(jumpSpeed) * 0x100`. An AIR jump uses
  the full `jumpSpeed_`, not a reduced one -- our build already did.
- **Per-shell speeds are TABLE LOOKUPS**, `statLevel(base, &charDesc_->walkspeed_)`
  against a RepeatedField. So the base jump/run values are per-shell DATA the
  binary does not carry, exactly as the hand-off already warned. The FORMULAS
  are now ours; the TABLES still are not.

### Knockback is now the client's own numbers, not a derived rule

- launch **156.25 px/s** = `yVel_ = -0x5000` through the chain (was 165, derived
  from the user's by-eye 500 ms).
- sideways **117.1875 px/s** = `moveXVel = 0x3c00`. Still exactly 0.75 of the
  launch, so the previous pass's ratio was right; this is now the absolute.
- returns to the launch height after **473 ms** against our gravity.

### I GOT ONE WRONG, AND THE REASONING IS THE PART TO REMEMBER

I set `jump_release_multiplier` to 1.0 -- removing variable jump height -- plus
zeroed coyote time and the jump buffer, on the argument that
`PlayerCharacter::doInput` is edge-triggered on `hit == 0x10` with no release
branch, that `total_ & 0x10` is read exactly once in the whole binary (an admin
random-input bot), and that `tryJump()` asks `getAttached()` with no grace
timer. All of that is true. **The conclusion was still wrong**: the user's wiki
says plainly that you control jump height by releasing early. `doInput` cannot
be the only input path -- on a release it would re-enter `tryJump()` and jump
again -- so the release is handled somewhere upstream that was never found.

**AN ABSENCE IN A DECOMPILED DUMP IS NOT A MEASUREMENT.** Presence is evidence;
"I looked where it should be and it wasn't there" is a hypothesis. All three
constants are back at their old values, coyote and buffer included, because
they rested on the same discredited premise.

### Two rules from the wiki, both now implemented

- **The panel-key full jump.** "Pressing your Home, Inventory, or Character key
  while ascending will cause you to do a full jump, even if you let go of the
  jump button." `Player._update_jump_commitment()`: `[H]`, `[Tab]` and `[C]`
  set a commitment flag while `velocity.y < 0`, and while it is set the release
  does not cut. Read off the raw ACTION rather than PlayerStats' open/closed
  flags -- pressing `[Tab]` to CLOSE the inventory has to count too, and by then
  the flag is already false. Checked by opening AND shutting the panel before
  releasing, so the character is back on the ordinary path and the flag is the
  only thing between the release and the cut; leaving the panel up would pass
  for the wrong reason, since the locked path never reads the release at all.
- **Portal invulnerability.** "When you go through a portal/door you will be
  invulnerable for a brief period. If it's a portal to a zone, this time is 5
  seconds." DECOMPILED agreement: `PlayerCharacter::invulT()` returns
  `createT_ + 5000` when `teleport_` is set and `createT_ + <subworld 0xe0>`
  otherwise -- 5000 ms is the wiki's five seconds, and the per-subworld field is
  its unquantified "brief". `Room._swap_map` grants it on every travel; a
  mission counts as a zone. It is a SEPARATE timer from the hit window, because
  `canBeDamaged` checks `invulT()` and `lastDamageT_` independently.

**NOT implemented, deliberately:** "once opened, a portal will last 4 minutes if
fewer than 10 people join, then about 30 seconds." That is a lifetime for
player-OPENED portal instances in a multiplayer world. This build's portals are
permanent map fixtures, so wiring a 4-minute expiry would simply delete the Hive
portal mid-session. Recorded here rather than built.

### Also checked against the client, already correct, no change needed

- **Crouching stops movement dead.** `PlayerCharacter::walk()` returns
  `moveXVel_ = 0` whenever `crouching_`; our `crouch_speed_multiplier` is 0.
- **Full air control at walking speed.** `PlayerCharacter::air()` sets
  `moveXVel_` from the same `walkSpeed_` the ground uses.
- **An action overrides movement wholesale.** `updateMovement` reads
  `action->moveXVel()`/`moveYVel()` every tick unless
  `action->allowAirMovement()` and the player is airborne -- which is exactly
  the shape the Blast lock and the new hurt lock already have.
- **Air jumps refill on landing** (`numAirJumps_ = maxAirJumps_`), spent one at
  a time -- ours does.

### One probe was fixed, and it was a real weakness

`air_jump_probe` detected a launch by comparing velocity.y against 80% of the
expected launch. That only ever worked because variable jump height cut the rise
on every release and pushed the sampled value under the bar -- with the cut
briefly off, a DENIED attempt coasting at -227 cleared a -226 bar and read as a
launch. It now compares against the free-fall line: over the three ticks between
samples gravity adds exactly `3*g/60` and nothing else can, so any reading below
that is an assignment. That also catches the case the old rule and a naive
"stepped upward" rule both miss -- an air jump taken while still rising, which
moves velocity by only ~11 px/s because the speed it assigns is barely below the
speed the player already had.


## Taking a hit: knockback, the control lock, i-frames, 2026-08-22

`tools/hurt_probe.tscn` (28 / 28), `tools/hurt_shot.tscn` for the pictures, and
`/hurt [amount]` in chat to feel it. `Player.take_damage()` is the entry point
and has the same shape `TrainingDummy.take_damage()` already had, so one call
site can hurt either side of the fight.

**Almost all of this came out of the DECOMPILED client, and the pieces agree
with each other and with the user's own capture to a degree worth recording.**

- **1500 ms invulnerable.** DECOMPILED `PlayerCharacter::canBeDamaged` ->
  `lastDamageT_ + 0x5dc < t`, i.e. 1500, so the engine's `t` is in ms.
  MEASURED off the user's capture independently: the four hits in it land at
  633 / 2133 / 4100 / 5617 ms, and two consecutive gaps are **1500 and 1517 ms**
  -- the player being hit again on the first frame the window allowed. And
  USER-STATED as 1.5 s. Three sources, no disagreement.
- **The 800 ms maximum control lock is the HIT ANIMATION, and this is what
  explains the number.** `HitAction` sets `Action::speed_ = 100 - knockbackResist`, and
  soldier state 10 -- the clip already registered as `wildfire/hit` -- is
  **8 frames**. 8 x 100 = 800 ms at zero resist, exactly the user's figure. It
  also explains the guard sitting immediately above the call site,
  `if (99 < knockbackResist_) return`: at 100 the per-frame time would be zero.
  So **`speed_` is MILLISECONDS PER FRAME, not a percentage**, every point of
  Knockback Resist takes one ms off each of the eight frames, and the lock is
  per-shell because the frame count is. That also promotes `wildfire/hit` from
  INFERRED to confirmed -- nothing else about state 10 identified it, and its
  frame count reproducing 800 ms through the decompiled formula does. The clip
  is authored at 66 ms/frame, so it is played at 0.66x to fill the lock;
  `ShellAnimator.begin_hurt()` is the only thing in the build that re-times a
  clip.
- **Horizontal knockback is exactly 0.75 of the vertical launch.** DECOMPILED:
  `doDamage` passes `moveXVel` as +/-0x3c00 (15360) and then assigns
  `yVel_ = -0x5000` (20480). The ratio is unit-free, which is what makes it
  usable -- the client's raw uPixel-per-ms figures cannot be converted into
  logical px/s without a scale nothing has pinned, but their ratio carries over
  untouched. So the vertical comes from the user's 500 ms rule (165 px/s) and
  the horizontal falls out at 123.75 px/s.
- **Direction is a CENTRE comparison**, not facing and not the direction of
  travel of whatever hit you: `doDamage` reads the attacker's `xmp_`/`wmp_`
  against the player's own. With no attacker object the client falls back to
  the player's own facing, and so does this.
- **SUPERSEDED 2026-08-27: landing OR the animation timeout ends the reaction.**
  This section originally interpreted decompiled `HitAction::update` as an AND.
  A clean live-game recording directly refuted that interpretation: the shell
  returns to grounded stance on contact and accepts movement immediately, while
  its 1500 ms invulnerability continues. See the current entry at the top of
  this file and `Player._hurt_lock_finished()`.
- **Order matters in `doDamage` and it is preserved.** `if (*damage == 0)
  return` sits above everything, so a hit armour fully absorbs starts no
  i-frames, cancels no action and plays no reaction -- it never happened. A hit
  that IS dealt but fully knockback-resisted still costs health, still cancels
  your action and still starts the window; only the launch and the pose are
  skipped.

**OPEN, and it is the one number the capture could not settle: the vertical
launch is 500 ms (USER-STATED) but the decompiled client says 476.**
`yVel_ = -0x5000` (20480) against `gravityAccel_ = 0x56` (86) returns to the
launch height in 2*20480/86 = **476.3** of its own time units -- 5% short, about
a frame and a half at 60 fps, which is exactly the size of error a by-eye read
of a capture makes. The user's figure is implemented because they stated it as
the requirement; `Player.HURT_RETURN_SECONDS` is the single constant to flip.

**What the capture could and could not give.** It gave the hit timestamps
cleanly, through a new tool: `tools/video_region_trace.swift` reads fixed screen
rects per frame, which works on a capture whose CAMERA MOVES where
`track_static_camera.swift` cannot. A rect over the HUD's HP bar dates every hit
to the frame. It could NOT give the trajectory: the player is buried in a mob of
five-plus goat enemies and the macOS "Stop Screen Recording" toolbar sits over
them for most of the clip. **A clean knockback capture is still worth having** --
one hit, open ground, no other characters in frame, camera still if possible --
and it would settle 476 vs 500 outright.

Smaller things:

- **`/hurt [amount]`** is new in the chat console, defaulting to 10 (what every
  hit in the capture dealt). Nothing in this build damages the player yet; the
  first thing that does calls the same `Player.take_damage()`.
- **The hit test moved ABOVE the inventory/chat gate** in
  `Player._physics_process`. That gate stops held keys reaching the world while
  a panel owns input, but a knockback is not input -- down the panel path the
  arc froze in mid-air and the lock's clock stopped, so the character hung there
  until the panel closed. It matters for the ordinary case too: a `/hurt` is
  taken with chat still open.
- **The two hit clocks run on every path** and are deliberately not part of
  `_update_timers()`, which sits below the panel gate. An invulnerability
  window that pauses because a panel is up would be a different rule depending
  on what the player had open.
- **The white flash is the same `HitFlash` shader TrainingDummy carries** --
  the same decompiled effect seen from the other side, on one shared
  `lastDamageT_` clock. It is 132 ms against the lock's 800, so it is over long
  before control comes back.


## Interactables: jumping ONTO one now counts, 2026-08-22

USER-REPORTED, and it is the THIRD report on this one rule, each undoing a
piece of the fix before it. `tools/interactable_reach_probe.tscn` (19 / 19) now
pins all three together, because the failure mode every time has been a fix
that satisfies only the newest report.

    ROUND 1  grounded on a separate, structurally HIGHER platform above an
             interactable lit it up -- "high above it" and "at its jump apex"
             are the same y-distance.
    ROUND 2  merely being airborne near an interactable the player had never
             been at lit it up -- jumping off a shelf with an unrelated chest
             below.
    ROUND 3  the round-2 fix armed the window from having been GROUNDED at the
             thing, which quietly made grounded a precondition for the TIGHT
             window too. Jumping onto an interactable, or up to one on a ledge,
             lit nothing and [A] did nothing.

**The rule that satisfies all three, in one sentence:** the TIGHT window
(`delta.y >= -reach.y`) always counts, grounded or airborne; the AIR_HEADROOM
widening above it applies only once the player has been inside the tight
window. `Interactable._armed_from_ground` is `_was_in_reach` now -- the old
name said exactly what the round-3 bug was and still read as correct, which is
most of why it survived a whole pass.

Neither earlier report regresses, and for the same reason in both: those false
positives were the player being FAR ABOVE the interactable's own floor line, so
they never pass through the tight window and never arm. What changed is only
that "has been at it" stopped meaning "has been at it WITH THEIR FEET DOWN".

The probe was checked against the OLD rule before being kept: 9 of its 19
fail there, all of them round 3, and rounds 1 and 2 still pass -- so it really
does separate the three rather than just agreeing with whatever the code says.


## The Hive portal, the MISSION panel, and the first boss room, 2026-08-21

Eschaton has its first MISSION PORTAL and there is a room behind it. Run
`tools/hive_verify.tscn` (48 / 48) and look at `artifacts/hive_portal.png` and
`artifacts/hive_room.png` from `tools/hive_shot.tscn`.

**The panel's text column is MEASURED, and this is the one number worth
knowing.** The two reference portal captures the user supplied are pasted
images at different, unknown zooms, so no pixel distance in them can be read
directly. What CAN be read is where each line WRAPS, and that is
resolution-independent. Sweeping the column width at `tenby8` against three
wraps at once -- the Temple of the Lost description, the Frozen Blight
description, and the yellow elite notice both captures share -- leaves exactly
**105 and 106 px** standing out of 120 candidates. `TEXT_WIDTH = 106`, and
`hive_verify` re-asserts all three wraps so the panel cannot drift off the
captures. The absolute POINT SIZE is not settled by this (tenby9 at a
proportionally wider column breaks identically); tenby8 is chosen because it is
the body size the rest of the UI already uses, which is the similarity the user
pointed at. The panel's proportions are the reference's either way.

Everything else about the panel is the SELECTED tooltip, inherited rather than
re-tuned: `scripts/mission_portal.gd` uses GroundItem's chrome, its hemi12
header, its cyan header rule, its 9 px row pitch and its 13 / 14 / 5 / 19 px
padding arithmetic. `MissionPortal extends Interactable`, so the green hover
box, the `[A] Enter` prompt, the one-at-a-time focus rule and the airborne
headroom are all the universal ones -- the only thing the class adds is the
panel. Its `hover_rect` re-measures itself off `lobby.scportal`'s authored
bounds (104 x 164 logical) once the art resolves; trap 0f, which has already
been USER-REPORTED twice on other interactables.

Which side the panel stands on is "stay on screen": the captures show it left
of one portal and right of another, and what differs is which screen edge the
portal is near. `MissionPortal.side_offset()` is a pure function so the flip is
checked without dragging a camera to a map edge.

**The boss room is TRANSCRIBED**, not eyeballed -- `docs/hive_map.png` is the
user's own map of it and `tools/mapkit/emit_hive.py` colour-keys it the way
`emit_eschaton.py` does Eschaton. Re-emit rather than hand-editing `HIVE_*`.

**The scale is 2.000 image px per logical px, measured twice over and exactly.**
(1) The capture has the PLAYER'S OWN HITBOX in it -- the game's debug-overlay
green box, standing on the right-hand platform. It reads 32 px wide against
Wildfire's 16 x 36 standing box, which `bpb_verify` pins independently:
32 / 16 = 2.000. (2) Autocorrelating a clean band of the room's background
gives a repeat of 630 image px, and the **`cave`** set ships an ORPHAN sprite
(index 1, page 0, 630 x 634 atlas) of exactly 315.0 logical: 630 / 315.0 =
2.000. Two corroborate to a few percent and are deliberately not the
measurement -- the white frame is 34 px against the established 16 logical wall
(2.125), and the cyan entrance box is 212 px against `lobby.scportal`'s
authored 104.04 (2.038).

That second one also **identifies the room's art set as `cave`** and its
backdrop as that orphan sprite -- the same hiding place as the Home's and
Eschaton's starfields. Nothing draws it yet; the room is still the blockout.

The room is **1588 x 458 logical**: thirteen platforms (twelve at 88 wide, one
at 124 running into the right wall), a closed 18 px perimeter, the entrance
against the left wall on the floor. Only the platform TOPS are a measurement --
all thirteen grey boxes are exactly 105 px tall, i.e. one uniform brush, so the
emitted thickness is this project's own 16 logical instead. Rendering the
emitted rects back over the capture lands them on every grey box's top edge and
on the cave-art ledges underneath.

**The room is SHORTER than the 1280 x 720 canvas**, and that is the
transcription rather than a mistake. The camera clamps and centres it, so the
Hive currently letterboxes. Worth a word from the user about whether the real
client shows more of it.

**Two checks in `hive_verify` were wrong and the room caught them**, which is
worth knowing because both were mine, not the map's:

- **A reachability model graded a measured room and failed it.** The check
  asserted every platform was within one jump of the nearest LOWER one. It is
  not a valid rule: a platform can be reached by dropping onto it from above,
  and a running jump carries much further horizontally than the edge-gap window
  allowed. Writing a traversal solver to grade measured geometry is the wrong
  trade -- the room is what the user built and plays. It now asserts the one
  thing that must hold (the player arrives on the floor, so something must be
  within a base jump of it) and PRINTS the rest.
- **`BASE_JUMP_APEX` was computed from the launch-speed constants** --
  282.28 px/s against gravity 660 gives 60.4 px -- and that is not what the
  build does. `movement_curve_probe` measures **90.04 px** at stat 22 through
  the real controller, because a held jump is not a plain ballistic arc. Take
  the probe, never the constants.

**INDEPENDENT EVIDENCE ON AN OPEN QUESTION.** The first step off the Hive's
floor is **68 px**. That is inside the 90 px the controller delivers at base,
but well above the **62.8 px** the thirty-fourth pass's launch-speed fit
predicts for the same stat. A room the user built and plays needs more base
jump than that fit allows -- which points the same way the user already did
when they said the base was correct and only Mk VI was too high. See "Confirm
the new base jump", still the top task.

**Also measured and kept, for the next task:** `HIVE_BOSS_BOX`, the capture's
magenta box -- 43.5 x 105.0 logical with its feet at y 351.5, i.e. standing on
the last platform beside the player. That is Hive's own hitbox and its place in
the room. Not drawn and not collided; USER-EXCLUDED for now ("ignore the purple
and blue box"), but it is a measurement that would otherwise have to be taken
twice.

Smaller things from the same pass:

- **`Room`'s `home ? A : B` geometry pairs are gone.** A third map turned every
  one of them into a silent bug -- the Hive would have been handed Eschaton's
  platforms by all of them. They match on the map id now and an unknown map
  returns nothing rather than another map's geometry.
- **The blockout background was a literal `Rect2(0, 0, 1280, 720)`.** Correct
  while every flat-drawn map WAS the canvas; the Hive is 2400 wide, so two
  thirds of the room came out unpainted. It is `map_bounds()` now.
- **The loading card takes a duration.** 200 ms between the hub maps, unchanged
  and still measured; a full second into a mission, USER-REQUIRED.
  `Room.MISSION_MAPS` is what keys it, so the next hub does not silently become
  a mission.
- **The Hive is deliberately NOT in `FREE_SECOND_AMMO_MAPS`** -- that list's own
  comment already said the first real combat area should be left off it.
- **Its music is `sc.ogg`, the Star Cathedral ZONE track.** USER-STATED, and it
  overruled what this entry used to argue: that `sc_boss` followed because the
  user's description calls Hive "one of STAR CATHEDRAL's generator guardians",
  the music folder ships an `sc` / `sc_boss` pair, and every area in it uses the
  same `<area>` / `<area>_boss` naming. The reasoning was sound and the
  conclusion was wrong, which is the part worth keeping: **that naming says which
  tracks EXIST, not which one a given room plays.** Hive is a guardian inside the
  zone rather than the zone's own boss encounter. EGY keeps `hulk_boss` --
  nothing has been said about it either way.
- **[H] returns to Home**, a USER-REQUIRED placeholder because a mission has no
  exit of its own yet. Not an arbitrary key: the equipment strip already labels
  its sixth slot HOME with the hint `[H]`, so this stands in for that recall
  item rather than being a debug binding to take away later.
- **`travel_verify` failed on the new portal and that was the check working** --
  it asserted "one interactable in Eschaton". It names both now instead of
  counting, so a third portal fails loudly.
- **A new `class_name` is invisible to a headless run until the project is
  re-imported.** `MissionPortal` parse-errored with "Could not find type" --
  which, per trap 0b, presents as a HANG with no output at all, because stdout
  is block-buffered through a pipe. `godot --headless --path . --import`
  regenerates `.godot/global_script_class_cache.cfg` and fixes it. Read stderr
  on its own first.

**Open, and it needs the user:** WHICH placeholder the portal stands on.
"The bottom right portal" was resolved by rendering the transcribed list back
over `docs/eschaton_map.png` with every index labelled; index 44,
`Rect2(2148, 1470, 53, 83)`, is the bottom of the RIGHT-hand column of the
right-side zigzag. The other reading is index 38, `Rect2(1956, 1534, 53, 83)`,
which is 64 px lower but a whole column further left. `HIVE_PORTAL_CELL` /
`HIVE_PORTAL_AT` are the only two lines that change.


## Tooltip modifiers, damage system and the training dummy, 2026-08-21

`docs/TOOLTIP_MODIFIERS.md` is new and holds the modifier display rule in full:
a modifier that changes something the item ALREADY HAS recolours that row in
place, everything else appends at the bottom in movement / armor / damage /
alphabetical order. The deciding fact is the item's STOCK value, not the
property name, which is why `ItemData.modifier_base_values` now exists.

Three bugs came out of that pass and are worth knowing about generally:

- **GDScript has no `%g`.** `"%s +%g%%"` renders as the literal format string.
  Every percent and fractional modifier line had been printing that way.
- **A stat row and its own modifier line could both print**, giving a duplicate
  `Movement Speed` on any item whose stock value for that stat was zero.
- **A script that fails to PARSE leaves headless Godot idling forever** rather
  than erroring out. Two five-minute timeouts were spent on a missing
  `preload` before that was recognised -- the same trap already documented in
  `tools/soidal_jitter_probe.gd`, which bites on any missing identifier.

`docs/CLIP_MEASUREMENTS_2026_08_20.md` carries the damage-system measurements.
The short version:

- **Damage rolls are decompiled**, not approximated: fixed point x100, a
  `% (diff100 + 99)` modulus so every whole value is equally likely, and a crit
  that multiplies the ALREADY-TRUNCATED value. `scripts/damage_generator.gd`.
- **Two armour formulas.** Players subtract (`- effArmor/4`, floored at 40% and
  at 1); everything else multiplies (`* (100 - armorPct) / 100`, floored at 1).
  **A crit ignores object armour entirely.** `scripts/damage_rules.gd`.
- **Crit chance is a CHARACTER stat**, copied into the shot when it is created.
  Reading it off the item gave 0 for every weapon without a crit modifier, and
  `next()` skips the roll at 0 -- which is why nothing ever critted. Wildfire's
  base crit chance is 0% and four boosts take it to 1%, so crits are genuinely
  rare even once wired correctly.
- **HitNumberGraphic constants are in CLIENT px, and client px are HALF a
  logical px.** Measured by fitting the decompiled quartic to a tracked figure
  (S = 1.3311 video px per client px, rms 0.54) against the known 2.664 world
  scale. Getting this wrong made the figures twice their size and their arc
  twice as tall. It is ATLAS_TO_LOGICAL turning up again.
- **Damage figures spawn at the IMPACT POINT.** The shooter passes
  `hitPos - anchor` and handleDamage adds the anchor straight back, so the two
  cancel. Reading the handleDamage half alone gives "bottom-centre of the
  target", which is wrong.
- **The white hit flash is additive and clamped**: +255 on every channel at the
  instant of the hit, linear to nothing over 132 ms (two 66 ms frames).
  `scripts/hit_flash.gd`.
- **Explosive rounds explode on WALLS always, and on a TARGET only when they are
  not penetrating.** USER-REPORTED and consistent with the decompiled
  `onlyXDamage = (penetrating ^ 1)`: a non-penetrating round dies in the target
  so its blast IS the damage, while a penetrating one deals its direct hit,
  carries on through, and saves the explosion for a wall. An earlier pass read
  that flag as "does the blast replace the direct hit" and had penetrating
  rounds exploding on every target they passed through.

Still unmeasured, and marked as such in the files: the damage figure's six-frame
scale curve (needs a capture with hits more than a second apart -- anything
faster overlaps and merges), and the crit colour, which is `#d61076` on the
user's word rather than sampled.


## Chat/admin item-registry pass, 2026-08-18

The bottom-left single-player chat is implemented in `scripts/chat_ui.gd`. Its
170x13 logical input is always pinned to the exact viewport corner, including
before `Enter`; its fill retains the authored `ui.chatbg` backing and restores
the reference's pale one-pixel frame, dark translucent field, and rounded lower
corners. Opening chat adds a blinking caret without moving the history. Typed
text is manually rendered with the supplied Tenby Five TTF so it stays visible
while the native `LineEdit` skin remains transparent.
Player names use exact `0xff00ff00` green with the body in white, and each
message expires on its own 30-second clock. While focused, world controls and
the other overlay shortcuts are locked through `PlayerStats.chat_open`.

`scripts/admin_commands.gd` supplies `/help`, `/clear`, `/items`, `/item`, and a
Wildfire-only `/give`. Multi-word names require no quotes, short aliases work,
and modifiers create deep-copied item instances instead of mutating the shared
database definition. `/give` now creates a physical `GroundItem` at the player's
centre through the same drop path used by the inventory; it falls and must be
picked up normally. The requested shorthand works verbatim:

```text
/give wildfire soidal penetrating 2 shots
```

`scripts/item_database.gd` now contains 58 Wildfire records across Main, Second,
Special, Mobility, and Body. They combine the current Eschaton Eye table with
the extra weapon/tier names already preserved in the handoff. Shotgun, Soidal,
Frag, and Blast keep their measured behavior; every other combat item is a safe inventory
placeholder and cannot fire through an incorrect borrowed behavior. Visuals are
not placeholders: every record maps to the real `loot-*` clip in
`assets/texture/base.m.bpb`, and the procedural green icon/drop fallbacks were
removed. Full syntax and the item list are in `docs/CHAT_ADMIN_COMMANDS.md`.

New verification:

```text
godot --headless --path . res://tools/chat_commands_verify.tscn
# 45/45 BPB art, registry, command, modifier, world-drop, chat-frame and expiration checks

godot --headless --path . res://tools/soidal_verify.tscn
# 16/16 Soidal drop, wave, paired phase, explosion, art and damage checks

godot --path . res://tools/chat_shot.tscn
# writes closed, focused, typed and stacked-message artifacts/chat_*.png captures

godot --path . res://tools/wildfire_item_art_shot.tscn
# writes artifacts/wildfire_item_art.png from the real loot clips
```

The Shotgun and Blast visuals were rebuilt against the reference footage. Four
defects were found and fixed; three of them were in the parser, not in the
gameplay code, which is why previous passes kept tuning constants without ever
closing the gap.

## What was wrong, and how each was settled

1. **`Point.y` was decoded as a plain uint measured upward** instead of a zigzag
   sint32 in the ordinary Y-down space. Every authored anchor sat at roughly
   twice its true height, so the Shotgun's pellets left from above the
   character's head. Measured over all 4614 points in `base.m.bpb`: 98.7 % of
   raw values are odd (negative under zigzag), and the zigzag reading puts
   98.5 % of anchors inside their own frame's artwork against 68.9 % for the old
   one. Cross-checked: point 0 on the grounded Shotgun frame now lands 19 atlas
   px from the muzzle-core artwork, i.e. on the barrel. See
   `tools/point_y_probe.gd`.

2. **Part transforms composed scale and rotation in the wrong order.**
   `Transform2D.scaled()` applies the scale in the parent frame *after* the
   rotation; Spriter scales an object along its own axes and *then* rotates, so
   it must be `scaled_local()`. The two agree for anything unrotated or
   uniformly scaled and disagree badly otherwise — which scattered the
   Wildfire's limbs across the horizontal and downward Blast poses, whose parts
   carry angles like 101.3° and 315.6° together with mirrored scales.

3. **The Shotgun's muzzle flash was suppressed and replaced.** It is authored
   inside the `arblast` action clip and recoloured by the `shotgun` character
   map. An earlier pass reasoned that a solid black disc (sprite 2488) could not
   be intended, concluded the FX must be additive, hid those parts, and spawned a
   projectile-impact clip at a hand-computed offset instead — the grey cloud at
   the character's hip. The footage shows that opaque black disc at the barrel
   for the action's first 66 ms frame. Drawing the clip unmodified reproduces the
   whole sequence in place.

4. **The Blast drew one un-rotated burst.** `blastx` is directional: its artwork
   runs from −102 atlas px (a trailing plume) to +78 (the burst head) along its
   own +X. It has to be *rotated* onto the cast direction, and there is one clip
   per damage component, not one for the cast. Mirroring it with `facing` left an
   upward Blast as two horizontal streaks lying over the player's head. State 2
   is state 0 mirrored across that axis; pairing them makes the components lean
   apart, which is how every Blast in the footage reads.

The Blast burst really is additive — over 12 frames of a cast covering a lit
wall, a platform and black void, no covered pixel is darker than the plate.
`fx/blast` keeps `additive: true`.

## Current verification

```text
godot --headless --path . --script res://tools/bpb_verify.gd
# 75/75 parser, transform, point and Blast-geometry checks

godot --headless --path . res://tools/items_verify.tscn
# 194/194 item, inventory, action, unit, content, timing, aura and Blast checks

godot --headless --path . res://tools/fire_trace.tscn
# per-tick pose trace under synthetic input: sustained fire, aim rotation,
# crouch-aim, trigger release. Nothing should appear between shots.

godot --headless --path . res://tools/blast_gate_trace.tscn
# six grounded sideways cast setups; every one must lift 11.0 px and carry
# 64.19 px over 22 ticks

godot --headless --path . res://tools/blast_lock_trace.tscn
# six casts with a direction held straight through; each must freeze the caster
# for 28 ticks and hand the run back on the 29th, and any that lands inside the
# lock must drop the Blast pose on the landing tick

godot --headless --path . res://tools/edge_drop_probe.tscn
# Down + Jump across a one-way platform's edge; every standable stop must drop

godot --headless --path . res://tools/bomb_jump_probe.tscn
# Shift + Down + Space: the first arc must be about 73 px, not 114

godot --headless --path . res://tools/frag_trace.tscn
# the three Frag throws: launch velocity, apex, fuse and travel to detonation

godot --path . res://tools/fx_compare.tscn --fx-mode=frag
# the grenade spin, the detonation and the three grounded throw poses
```

Visual sheets, one authored 66 ms frame per column:

```text
godot --path . res://tools/fx_compare.tscn --fx-mode=shotgun
godot --path . res://tools/fx_compare.tscn --fx-mode=blast
godot --path . res://tools/fx_compare.tscn --fx-mode=poses
godot --path . res://tools/fx_compare.tscn --fx-mode=blend
godot --path . res://tools/fx_ingame_verify.tscn
```

`fx_ingame_verify` drives the real `player.gd`, `ShellAnimator` and
`BlastCluster`, and renders on both a dark backdrop and the measurement room's
flat teal.

## Room colours

The measurement room used to be flat bright teal (`#139D9B` fills, `#38EFD9`
boxes). Additive art over that saturates to white, which made the Blast read as
an untextured blob. The fills are now in the value range the game's own rooms
use. Revert the constants at the top of `scripts/room.gd` (each carries its old
value in a comment) plus `default_clear_color` in `project.godot` to get the
bright scene back.

## Second pass, 2026-08-12

Five more defects, from `clip_1,786,499,352,798.mp4` (six grounded sideways
Blasts in the real game) and `20260812-0152-38.6440195.mp4` (the build):

1. ~~A grounded sideways Blast was throwing the caster upward.~~ **This one was
   my error and is reverted.** I measured it from the character's lowest pixel,
   which sits on the floor row for the whole arc because the Blast pose extends
   the legs downward by about as much as the body rises — so the hop looked
   absent and I removed it. Tracking the green HUD readout instead (rigidly
   pinned above the character, immune to the cyan Blast and white aura, on a
   camera that provably does not pan) shows a clean arc on **all six** casts,
   every one exactly 22 video px = **11.00 logical px**, 317–334 ms. The lift is
   back, and remeasuring it exposed a second, older error: the assigned speed was
   126 px/s, which actually produces a **13.10 px** apex because gravity is
   skipped on the firing tick (`is_on_floor()` still reports the previous move).
   It is now **115 px/s**, which produces exactly 11.00. `MEASUREMENTS.md`
   carries the arithmetic, and `items_verify` asserts the **apex** rather than
   the constant so the next person to touch it gets caught.

2. **The Shotgun repeated every 416.7 ms instead of 400.** Measured from the
   capture: shot starts alternate 12/13 frames at 30 fps, i.e. a constant 25
   physics ticks. Cause: 400 ms is exactly 24 ticks of 1/60 s, but subtracting
   1.0/60.0 twenty-four times lands a few times 1e-17 short of 0.4, so a plain
   `> 0.0` gate cost a whole extra tick. Timers now snap to zero below a
   microsecond.

3. **The firing pose popped between sustained shots.** The authored action is
   396 ms and the trigger cycle 400 (was 416.7) ms, and that gap leaked one
   locomotion frame and one physics tick of movement between every pair of
   shots — the "snappy" stutter. The action now covers the whole trigger cycle;
   the clip does not loop, so the extra time holds its final recoil frame.

4. **The Blast drew on top of the caster.** The footage draws the character's
   boot, shin and gun tube solidly over the burst, with the cyan tendrils
   passing behind the leg and reappearing on the far side. Draw order is now
   room 0, Blast 5, player 10, projectiles 19–20, ground items 100.

5. **Additive FX were unreadable on the measurement room's bright teal**, which
   is why the Blast looked like an untextured white blob. The room's flat fill
   colours are darkened to the value range the game's own rooms use; the layout,
   the collision rectangles and every measurement are untouched, and the old
   values are in the comment beside each constant in `scripts/room.gd`.

## Third pass, 2026-08-12

1. **The shell aura was never drawing.** `fx/aura/wildfire` was registered but its
   only clip state carries `flags = 1`, so the entry's name+flags lookup found
   nothing and `BpbContent.apply` failed silently. Pinned by index, and the
   `ShellAnimator` now owns it: one looping 36-frame / 2376 ms additive clip,
   77×77 logical, drawn behind the body and hung on the character's authored
   Draw Point 2 so it rides the bob. That anchor decodes to 22 logical px above
   the feet; the ring's centre measures 21–23 px above the feet in the footage.

2. **The firing pose lagged the aim by up to a whole trigger cycle.** A shot is
   a discrete 396 ms action and the aim was only sampled when it started, so
   swinging the aim under sustained fire left the old pose on screen for up to
   400 ms. `tools/fire_trace.tscn` drives the real controller with synthetic
   input and printed the delay: 14 physics ticks (233 ms) in one sample. The
   animator now re-selects the pose for the live aim every tick, carrying the
   playback position across — all seven `arblast` poses are the same six frames
   over the same 396 ms. The trace now shows the swap on the very next tick.

3. **One frame of locomotion still leaked between shots.** The 2026-08-12 hold
   fixed the duration but not the clock: the animator counted its hold down in
   `_process` while the controller schedules shots in `_physics_process`, so the
   hold expired during the render frame just before the next shot. The hold now
   runs on the physics clock and skips the tick the action starts on, because a
   parent ticks before its children. The trace is clean end to end.

## Fourth pass, 2026-08-12

**The intermittent grounded sideways Blast lift is fixed.** It was gated on the
player already running, and the gate is refuted by the same clip the lift was
measured from.

1. **The lift is unconditional on a grounded horizontal cast.** The gate read
   `absf(velocity.x)` sampled *before* the firing arrow was processed, so the hop
   was suppressed whenever the previous physics tick had `velocity.x == 0`. In
   ordinary play that is: a cast from a standstill, a cast on the tick after an
   arrow is released (which is every cast fired in the direction you are already
   running, since that needs a fresh press), a cast while crouching
   (`crouch_speed_multiplier` is 0), and a cast while the grounded gun action
   pins `velocity.x` to zero.

   **The reference footage settles it.** Re-tracking the green HUD readout in
   `clip_1,786,499,352,798.mp4` — the small one pinned above the character, not
   the large static one in the corner — shows its x is bit-for-bit constant for
   8 to 25 frames before **every one of the six casts**. All six are fired from a
   dead standstill, and all six rise 11.00 logical px. The earlier note that this
   clip cannot distinguish "always hops" from "only hops when running" was
   wrong — the player is stationary throughout the run-up, not running.

   `blast_ground_lift_min_run_speed` and the `horizontal_speed_before_input`
   plumbing through `_try_blast_input` / `_apply_blast_recoil` are gone.
   `blast_ground_horizontal_lift_speed = 115.0` and the 11.00 px apex are
   unchanged.

5. **Three new tools.** `tools/blast_gate_trace.tscn` drives the real controller
   through six cast setups and reports both the value the controller sampled and
   the height reached; the crouching and gun-locked cases are the ones that
   reproduce the bug honestly. `tools/input_edge_probe.tscn` times the input
   injection methods, which is why `tools/blast_trace.tscn` could never see this:
   `Input.action_press` raises `is_action_pressed` on the same tick but
   `is_action_just_pressed` on the **next** one, so the arrow accelerates the
   character for a tick before the controller sees the press edge and the run
   gate is satisfied artificially. `Input.parse_input_event` is worse headless —
   measured 37 ticks of flush latency. `tools/blast_carry_probe.tscn` dumps one
   cast tick by tick: position, velocity, floor state and the lock timer.

3. **The horizontal recoil was more than twice too strong.** The same six-arc
   track gives **64.26 ± 0.37 logical px** of travel per cast over **exactly 22
   physics ticks**, a constant **175.1 ± 1.0 px/s**, and the motion stops on the
   exact frame the caster lands — all six. The build had 300 px/s carried for the
   whole 462 ms lock: 138.6 px, and still sliding 5.7 ticks after touchdown.
   `blast_horizontal_recoil_speed` is now **175.0** (carries 64.17 px), and the
   landing tick clears `_blast_control_lock_timer`, which is what ends the carry
   at 22 ticks. `blast_control_lock_time` keeps its authored 462 ms and still
   governs the pose, the attack block and velocity-based facing.

   Whether the original ends the carry by landing or by a ~367 ms timer is not
   distinguishable from this clip; they agree exactly for a cast from flat ground
   and differ only when the flight is longer, e.g. off a ledge.
   `blast_vertical_recoil_speed = 285.0` is untouched — no downward cast in the
   clip.

4. **The caster is NOT running between casts, in this clip.** The readout's x is
   bit-for-bit constant and the sprite holds one static standing frame with no
   run cycle; the six casts are paced by the 600 ms cooldown. This is what fixes
   the arithmetic: no held arrow contributes to the 64.26 px and none continues
   the motion after landing.

## Fifth pass, 2026-08-12 — the Frag

The Second slot is implemented end to end: throw, arc, bounce, roll, fuse,
explosion, charges, art and throw poses. Sources are
`clip_1,786,577,861,607.mp4` — a debug capture that **draws the live hitboxes**
and demonstrates all three throws — `clip_1,786,577,994,101.mp4` for moving and
airborne throws, and a SELECTED tooltip capture for the item row.

1. **Three throws, one speed.** Up arrow, no arrow, down arrow give 75°, 45° and
   0° above horizontal, all at **305 logical px/s**. Measured per throw by
   tracking the grenade's own debug box: vx 78.08 / 214.65 / 304.52 and vy0
   −294.03 / −219.07 / −1.29. Travel over the 2 s fuse comes out at 157.96 /
   431.38 / 610.01 px against a measured 156.0 / 425.0 / 609.0.

2. **The thrower's motion is not inherited.** Airborne with no horizontal speed
   gives 216.2 px/s, running gives 211.2, standing gives 214.65 — the same launch
   three ways. A grounded throw roots the thrower for the action and an airborne
   one keeps air control, which is the split the Shotgun already had.

3. **Bounce 0.5 vertical, horizontal untouched**, from four successive bounce
   apexes. The **tumble stops on the last bounce while the slide continues**:
   the sprite is tilted on frames 186 and 192 and pixel-identical upright from
   194 to the detonation on 216, with the box still advancing every frame. A resting grenade keeps rolling at full speed, so the unspent part of
   a blocked step must be carried along the surface — without that the roll was
   eaten and the travel came up a third short.

4. **Fuse 2.000 s, explosion box 21 x 21 logical for 300 ms, grenade box 6 x 6,
   damage 40 – 80, four charges.** All read directly off the debug capture except
   the damage row, which is the tooltip.

5. **`fx/frag/explode` had never resolved.** Its only state carries `flags = 1`,
   so the name+flags lookup found nothing — the same trap as the shell aura. Both
   Frag clips are index-pinned now. It went unnoticed because nothing had ever
   asked for them.

6. **The throw action is the unnamed param-32 family (soldier states 12–18)**,
   264 ms with its emit at 132 ms. MEASURED by differencing the character against
   an idle reference: the pose runs frames 87–103 (16 frames = 267 ms) and the
   grenade is released on frame 95, 8 frames = 133 ms in.

   It is **not** `bthrower`. That is the Bomb Thrower *weapon's* family —
   `loot-bthrower` is an item, and it sits with `repeater` / `krepeater` /
   `srepeater` / `stonebow` / `arblast` — and its clip carries that weapon's baked
   magenta projectile streak. The first cut of this pass routed the Frag through
   it, which drew the streak on every throw and skipped the 132 ms wind-up.

7. **Every item icon was drawn at double size.** `BpbContent.draw_icon()` capped
   its fit at 1.0, which treats atlas pixels as logical pixels, so any art
   smaller than its slot was magnified 2x. MEASURED off the reference HUD at 10x
   zoom: the Frag's icon is 22 x 22 video px = its authored 11 x 11 logical; the
   build drew 22 x 22 logical. The cap is `atlas_scale()` now. This affected the
   Blast and Shotgun icons too, just less visibly.

8. **Charges are the existing `energy` stat**, the "4/4" under the health number,
   pooled as `charges + the ammo boost`. Tracking a separate counter is why the
   readout never moved. **Home and Eschaton spend nothing**
   (`Room.FREE_SECOND_AMMO_MAPS`), so
   in the only area built so far the readout correctly stays full.

Still open, and labelled as such: the **throw cooldown** is an upper bound only
(1250 ms, the shortest gap either capture happens to contain), **charge recharge**
is unverified (neither capture shows one), and the **wall bounce** reuses the
floor restitution because no throw in the captures strikes a wall squarely.

## Seventh pass, 2026-08-13 — Home art, and shooting through platforms

1. **The Home hub is textured.** 33 pieces from the `home` .bpb set, placed by
   template-matching each clip against a reference capture and, for the repeated
   fixtures, generated from the collision grid `room.gd` already carries. See
   `docs/MEASUREMENTS.md` under "Home hub art". `Room.force_flat_geometry`
   restores the old flat view.

2. **Pellets could not pass through one-way platforms.** `TERRAIN_MASK` was
   layers 1+2; it is layer 1 only now. Confirmed both ways in
   `tools/platform_probe.tscn`.

3. **Grenade one-way behaviour was already correct** for the UP and NEUTRAL
   throws — lands on a platform from above, passes through from below. Verified
   rather than assumed, because the naive check is misleading: a grenade thrown
   up through a platform passes it and then lands on top on the way down, so a
   single late sample reads as "blocked". The DOWN throw is the exception and
   was wrong; see the eighth pass.

4. **Crouch-throwing already works.** `frag_trace`'s DOWN case crouches and
   throws through the real controller and produces the measured 305 px/s / 0
   degree throw. If something still looks wrong here it is not the throw being
   refused, so it needs a closer description.

## Eighth pass, 2026-08-15 — the Blast takes your run away, and the down throw aims down

Sources: `clip_1,786,807,191,785.mp4` (Home hub, a direction held through every
cast) and `clip_1,786,807,614,723.mp4` (a Frag thrown with Down held while
standing on the mezzanine), against two Godot captures of the same actions.

**Read this first.** Both clips are **variable frame rate**. The first stalls for
2.47 s two frames in, so its *average* rate reads 48.2 fps while the part that
matters runs at 60.1. Timing anything by frame count over the average inflates it
by 25 %, and the first cut of this pass did exactly that and put the Blast's
control lock at 600 ms. Frame times must come from the MP4's own sample table.
The correction is trap 0 in `docs/START_NEW_CONVERSATION_PROMPT.md`.

1. **A Blast did not stop the caster moving.** In the build a cast mid-run flew
   the character sideways through his own burst, because
   `_apply_horizontal_motion` returns early during the lock and left
   `velocity.x` exactly as the arrow had set it — the lock only stopped *new*
   input, it never took the *existing* run away. The footage is unambiguous:
   across four usable casts, with a direction held before, during and after, the
   caster's x is bit-for-bit constant. A vertical cast now assigns
   `velocity.x = 0.0` outright, the way a sideways one assigns the recoil.

2. **The lock is the authored 462 ms.** 28 ticks of frozen x on all four casts,
   458–470 ms, with the held arrow resuming at full speed on the 29th. A 0.462 s
   timer counted down at 60 Hz takes exactly 28 ticks to reach zero, so
   `blast_control_lock_time` is unchanged. The pose is now held to the action
   explicitly rather than to its own clip length.

3. **Landing ends the recoil carry, not the action.** The build cleared the whole
   timer on touchdown, handing control back early. Two of the four casts are
   fired airborne over open floor and stay frozen for the full lock without ever
   landing, so landing cannot be what releases them. The landing tick now zeroes
   `velocity.x` — which is exactly what the six-arc track in
   `docs/MEASUREMENTS.md` measures — and leaves the timer running. A grounded
   sideways cast reads as 22 ticks of carry then 6 of standing still: the same
   28.

   **The POSE, though, ends AT the landing.** Shown in
   `20260815-1653-40.2587668.mp4`: an airborne up-cast touches down on frame 13
   of a 30 fps capture and the build keeps the tucked airborne cast pose through
   frame 20 — seven frames, 233 ms — before standing up on frame 21, which is
   just where the 462 ms action expired. `ShellAnimator.end_action()` drops it on
   the landing tick while the timer runs on, so the caster stands there unable to
   move for the remainder. `tools/blast_lock_trace.tscn` drives all six shapes,
   reports the landing tick against the tick the pose lets go, and passes 6/6;
   leaving the pose to run the whole action fails cases D and F.

4. **The bomb jump is no longer a guess.** The same clip has the first downward
   casts in any footage. Fitting the three arcs after the cast (free gravity,
   30–47 samples, rms 1.2–1.4 px) gives 286.0, 284.2 and 295.6 logical px/s at
   the cast frame — from three *different* pre-cast rising speeds, so the cast
   **assigns** vertical speed rather than adding to it. Mean 288.6 ± 5.0, with
   the build's fitted 285.0 inside; the constant is unchanged, its label is not.
   The same fits put gravity at 650.5 / 648.1 / 656.3 against the project's 660,
   which confirms the clip's 2.0 px-per-logical scale.

5. **The Frag's DOWN throw is thrown DOWNWARD, and from the feet.** Measured over
   387 ms of uninterrupted free flight below the mezzanine, 21 samples: 26.5–29.4
   degrees below horizontal, released level with the platform rather than 19.5 px
   up the thrower's body. `second_throw_angle_down_deg` is **−28.0** and
   `second_spawn_offset_down` is **(18.25, −3.0)**. That angle is what was
   visibly missing: a flat throw released above the surface skims at ankle height
   and only sinks a quarter-second later, while the real one is under the
   platform two frames after release. The forward offset cross-validates the
   debug capture to 4 % (17.45 against 18.25).

   **The two clips disagree on the down throw's speed and both are sound** —
   304.5 px/s from the debug capture's 609 px of travel over the fuse, 255 px/s
   from the newer clip's own long baseline. They are not the same throw; the
   endgame character is almost certainly carrying an upgraded Frag.
   `second_throw_speed` stays at 305, so only the direction changed.

6. **A Frag thrown with Down held now falls through one-way floors.** MEASURED:
   the thrower is on the Home mezzanine, throws on frame 50, and the grenade is
   below the platform on frame 52 without ever touching it. The NEUTRAL throw in
   `clip_1,786,577,861,607.mp4` lands on a one-way platform and rolls, so this
   belongs to the down throw and not to the item.
   `Grenade.ignores_one_way_floors`, set by `Player._release_grenade` for
   `mode > 0`. INFERRED past that first platform — the room below has a solid
   floor, so nothing shows what a second platform would do.

7. **Drop-through was refused on a platform edge.** `_is_on_one_way_floor()`
   probed with one `RayCast2D` at `x = 0`. Part of the 16 px box is enough to
   stand on, so with the centre 2 px or more past the edge `is_on_floor()` was
   true while the ray pointed at empty air, and Down + Jump did nothing at all.
   Three rays now — 1 px inside each side of the box, plus the centre.
   `tools/edge_drop_probe.tscn` walks the centre across an edge: 6/9 standable
   stops with the old single ray, 9/9 now.

## Ninth pass, 2026-08-15 — the bomb-jump chord, and the chest lights

1. **Shift + Down + Space lost the jump and then over-jumped.**
   `grounded_at_start` is sampled at the top of the physics tick, before the
   jump. A Blast cast on the jump tick read that stale value, judged itself
   grounded, and so did NOT spend the air Blast — leaving a held chord free to
   spend it 600 ms later in mid-flight and relaunch the caster.
   `tools/bomb_jump_probe.tscn` measured **114.71 px** against this project's own
   plain jump of 87.34 and the reference's 74. `_try_buffered_jump()` now returns
   whether it launched, and the rest of the tick treats the caster as airborne.

   The reference itself — `clip_1,786,813,032,202.mp4`, three presses, three
   clean parabolas at 70.5–74.5 px — also settles the vertical rule: scanning for
   a velocity step never improves the fit, and the best step is +21.9 px/s two
   frames in, which is the ASSIGN already in the code firing shortly after the
   jump. 10.45 px climbed before the cast plus 63.6 px after it is 74.05 against
   a measured 74.00. Our build now reproduces the reference's key order at
   70.16 px. See docs/MEASUREMENTS.md.

2. **A chest's lit indicators sat in the wrong place.** The 3 x 3 grid was built
   at 6.25 x 2.15 logical px when the art says **12.26 x 5.98** — half the column
   pitch, a third of the row pitch — so all nine marks stacked into a short bar
   near the bottom of the chest face. Re-measured off `home.stasho`'s own unlit
   dashes, with each glyph's offset inside its own clip subtracted, and confirmed
   by re-rendering `tools/chest_shot.tscn`: the lit marks now land on the
   authored dashes, top row first. The column error was an atlas-to-logical
   halving applied twice.

3. **`tools/home_art_export.tscn` takes `--art-set=` now**, and
   `tools/set_names.tscn` lists any set's clips. Used to establish that the
   Home's missing starfield backdrop is in NEITHER `home` (54 clips, all
   furniture) NOR `lobby` (78 clips, the outdoor hub). Still open.

## Tenth pass, 2026-08-15 — the starfield, at last

**It was never in a clip.** The Home's teal starfield is **sprite index 0** of the
`home` set's own atlas — page 0, atlas rect (8, 8, 1024, 640) — and no animation
in the set references it. 54 clip names, an export of every one of them, and a
sweep of `lobby`'s 78 clips all missed it for that reason. What found it was
reading `BpbDocument.sprites` and asking which entries no animation touches: 68
of the home set's 242 sprites are orphans, and this is the biggest.

It tiles seamlessly — left edge against right differs by 2.17 / 255, top against
bottom by 1.57, where two neighbouring interior columns differ by 1.2 — so
`Room._draw_starfield()` lays 3 × 3 of its 512 × 320 logical tiles behind
everything, with the old flat black kept as the fallback when the texture folder
is absent. Re-render `tools/home_shot.tscn` to see it: the round window and the
big lower dome are holes in `home.living`, and the starfield now shows through
both, as well as filling everything outside the rooms.

The tile SCALE is inferred, not measured — it uses the project's usual
`atlas_scale()` like every other piece of art. Nothing in the footage pins it.

Worth recording: every reference CAPTURE in this project shows pure black outside
the rooms, which is what `DECOR_BACKGROUND` was measured from and is why this was
believed absent. The user's screenshots of the live game show the starfield.

## Eleventh pass, 2026-08-15 — four throws, a clipped starfield, a crisp font

1. **There are FOUR Frag throws, not three.** Down held ALONE and planted is the
   flat 305 px/s the debug capture measures. Down held WITH a horizontal arrow,
   or Down in mid-air, is a different throw entirely — the 28-degrees-below one
   released at the feet that `clip_1,786,807,614,723.mp4` shows. That is why two
   sound reference clips looked like they contradicted each other for a whole
   pass; they were filming different throws. USER-REPORTED from play.
   `Player._get_second_throw_mode()` now returns THROW_UP / THROW_NEUTRAL /
   THROW_DOWN / THROW_DOWN_MOVING and `tools/frag_trace.tscn` drives all four.

2. **The starfield is clipped to the rooms.** It now tiles inside the four
   room-interior clips' own bounds only — `home.living`, `home.workroom2`,
   `home.alcove`, `home.hallway` — with flat black beyond their walls, which is
   what every reference capture shows. The tile phase is anchored to the world
   origin so the pattern runs continuously from one room into the next.

3. **The HUD font was blurry because of a texture filter, not the font.** The
   baked bitmap glyphs are drawn at 1:1 and are pixel-exact on the 1280 x 720
   canvas, but the window is not 1280 x 720 and `stretch/mode = canvas_items`
   upscales by a fraction — 1.2313 in the user's capture. Godot's default LINEAR
   filter smears every glyph edge across that fraction. `CharacterUI` and
   `InventoryUI` set `texture_filter = TEXTURE_FILTER_NEAREST` on themselves now.
   The world art is left on the default deliberately: it is painted, not pixel
   art, and wants the smoothing.

4. **The Blast height is still unexplained and needs a fresh capture.** Our build
   measures a 63.96 px first arc for Shift + Down + Space — exact, from the
   controller, in the real Home room, from the player's own spawn, and unchanged
   across every x position in `tools/chord_sweep_probe.tscn`. The reference is
   70.5–74.5 px. The user's captures show far less, and
   `20260815-2050-39.8139783.mp4` shows none at all. Nothing overrides
   `blast_vertical_recoil_speed` and `main.tscn` carries no export overrides, so
   the code in this tree cannot produce that. Re-capture before chasing it.

## Twelfth pass, 2026-08-18 — Soidal Repeater and Jansky Repeater's art was swapped

The stock/modified Soidal implementation from the previous pass (16/16 in
`soidal_verify`, 45/45 in `chat_commands_verify`) was behaviorally correct but
visually wrong: equipping "Soidal Repeater" showed the wrong gun.
USER-REPORTED after comparing the build to reference footage: "the main issue
was that the other ai agent made the jansky and not the soidal."

1. **`srepeater` and `srepeater2` are two complete, independently-authored
   sibling clips, not a tier pair.** `tools/soidal_bpb_probe.gd` dumps both:
   each is its own 3-state clip (in-flight orb / 5-frame impact / 3-frame
   fizzle) with its own sprite indices, the same shape `loot-repeater`..
   `loot-repeater5` and `loot-arblast`..`loot-arblast3` use for that family's
   OTHER tiered weapons. The previous pass wired the combat-ready Soidal to
   `srepeater2` (character map, loot art, and all three projectile FX
   states) and left `srepeater` for the still-placeholder Jansky Repeater.

2. **The wiki (`https://ee.wrya.net/wiki/starbreak:wildfire_equipment`,
   user-directed) confirms Jansky Repeater is a Soidal Repeater variant, not
   the namesake.** Its own description reads "Part of the Soidal Repeater
   exotic series"; Soidal Repeater's stats there (Damage 11-17, Speed 200,
   Range 375) are what this project's `soidal_repeater` record already
   carried, so only the ART assignment was backwards, not the numbers.

3. **Three user-supplied clips settle which stem is which, by direct pixel
   match.** `clip_1,786,890,{215669,399278,410922}.mp4` each show the
   character with a weapon equipped in the MAIN slot HUD icon. Extracting that
   icon (AVFoundation `AVAssetImageGenerator`, since neither `ffmpeg` nor
   `cv2` is installed here) and comparing it pixel-for-pixel against this
   project's own rendered `artifacts/wildfire_item_art.png` contact sheet: the
   equipped icon is the PURPLE/violet gun, an exact match for sprite 826
   (`loot-srepeater`, the unnumbered stem) and a clear mismatch for sprite 619
   (`loot-srepeater2`, blue/teal with a pink stripe) — the icon the build was
   drawing for "Soidal Repeater" at the time.

4. **Fix: swap the art, not the numbers.** `character_map` on `soidal_repeater`
   is now `"srepeater"` (was `"srepeater2"`); the `wildfire_loot` pairs in
   `scripts/bpb/bpb_content_registry.gd` now read `["jansky_repeater",
   "loot-srepeater2"], ["soidal_repeater", "loot-srepeater"]`; and
   `fx/soidal/shot|impact|fizzle` now source the `srepeater` clip instead of
   `srepeater2`, so the flying orb matches the now-purple gun instead of the
   other tier's teal one. `action_animation_family` stays `"srepeater"`
   unchanged — the pose family is shared by the whole series regardless of
   skin, exactly like `arblast` is shared by Shotgun/Arblast/Dragoon/Bombard.
   Re-render confirms it: `artifacts/wildfire_item_art.png`'s "Soidal
   Repeater" cell is now the purple gun and "Jansky Repeater" is the teal one.
   `soidal_verify` (16/16) and `chat_commands_verify` (45/45) are unaffected,
   as expected — nothing about the wave, damage, or explosion behavior
   changed, only which authored skin/clip stem backs it.

## Thirteenth pass, 2026-08-19 — Soidal follow-ups: five USER-REPORTED defects

All found from actually playing the fixed build, not from footage -- each is
confirmed by a probe or trace against the real controller, not just read off
the source.

1. **Explosive Ammo only detonated on impact, never on natural expiry.**
   `Projectile._physics_process` called `_finish_with_effect(fizzle_key)`
   directly when a shot ran out of range/lifetime, skipping the
   `_spawn_explosion()` branch the terrain-hit and enemy-hit paths already had.
   The original `setExplosive` burst is a property of the ROUND, not of
   hitting something, so a shot that just fizzles out still has to go off.
   Consolidated into `_expire()` (`scripts/projectile.gd`), which is now
   actually called instead of being dead code, and mirrors the existing
   hit-path pattern exactly.

2. **Releasing the trigger left the recoil pose (and a movement freeze) stuck
   for up to ~130 ms.** Soidal's authored `srepeater` action is 198 ms (3
   frames x 66 ms) but the weapon fires every 66 ms, so `_main_action_timer`
   gets refreshed to a fresh 198 ms on every shot while the trigger is held --
   fine during sustained fire, since 66 < 198 means it never runs out between
   shots. But the LAST shot before release still holds its full 198 ms
   regardless of whether another shot is coming, and `_apply_horizontal_motion`
   freezes `velocity.x` for that whole window too. Shotgun never showed this
   because its action (396 ms) and cooldown (400 ms) are within 4 ms of each
   other, so there was nothing worth cutting. `Player._end_main_action_on_release()`
   now drops the action (`ShellAnimator.end_action()`) and clears
   `_main_action_timer` the instant `main_attack` is no longer pressed, called
   before `_apply_horizontal_motion` so movement unlocks the same tick.
   Verified with an ad hoc trace against the real controller: was holding
   `wildfire/fire/srepeater/ground_forward` for up to 198 ms after release,
   now drops to `wildfire/idle` within one physics tick.

3. **A bare numeric modifier (`/give soidal range`, no number) silently
   applied rank 1, not the max rank.** `AdminCommands._parse_modifier`'s
   fallback for "matched a modifier name but found no adjacent number" hard-coded
   `"value": 1` for anything that wasn't a flag. A flag modifier with no number
   means "turn it fully on"; a numeric one should mean the same thing, not the
   weakest possible rank. Traced with every phrasing (`range`, `5 range`,
   `range=5`, `500 range`, `range 5`): only the bare form was wrong, landing at
   400 instead of 500. Now defaults to `max_rank` for non-flag modifiers.

4. **The Range modifier changed the tooltip number but not the shot's actual
   travel distance.** `range_px` is the DERIVED tooltip value in the original
   data -- `speed * lifetime_ms / 256` -- which holds EXACTLY for both
   implemented weapons at their stock values (Shotgun 160*360/256=225, Soidal
   200*480/256=375). The Range modifier only ever touched `range_px`; the
   projectile's actual flight-time cap (`lifetime_s`, from `lifetime_ms`) never
   moved, and `_age >= lifetime_s` was cutting the shot off at the OLD distance
   every time, regardless of the new, larger `max_range`. `Projectile.configure()`
   now derives `lifetime_s` from the (possibly modified) `max_range / speed`
   instead of reading `lifetime_ms` directly, which reproduces every stock
   value exactly (that identity is how they were generated) and makes a
   boosted Range item actually fly farther. Verified by stepping a real
   `Projectile` through physics ticks by hand: stock travels 187.5 logical px
   and stops (matches its own cap); rank-5 Range now travels 250.0 (was
   stopping at 187.5 regardless, same as stock).

5. **The in-flight bullet read as a plain white dot.** Confirmed in a live
   capture against a genuinely dark room, ruling out the measurement room's
   flat backdrop as the explanation. The authored "shot" frame stacks a large
   glow (sprite 1451, shared with the impact and fizzle states) UNDER a small
   ring/reticle shape (3352 for Soidal, 3353 for Jansky) at the same origin,
   both additive. Summed together the glow saturates almost the whole ring to
   solid white, leaving only its four brightest pixels visibly cyan --
   confirmed by rendering the two sprites in isolation (the ring alone is
   clearly a blue reticle shape) and then reproducing the composite exactly as
   `BpbSprite._draw()` does it. `fx/soidal/shot` and `fx/jansky/shot` are now
   registered non-additive; `impact`, `fizzle` and `explosion` are untouched
   and still look like proper glowing bursts. This is the one fix in this pass
   that is INFERRED rather than measured -- there is no reference footage of a
   live Soidal shot in flight, only the wiki text and this project's own
   before/after render. Revisit if a capture ever turns up.

Also fixed: Jansky Repeater was still an empty combat-disabled placeholder,
which is why "the range is wrong for both janskys and soidals" had nothing to
even be wrong on the Jansky side. It now has the wiki's real numbers (Damage
6-12, same Speed/Lifetime/Range/cooldown/wave/modifiers as Soidal) and its own
`srepeater2` art/projectile registry entries, and is combat-ready -- it is
mechanically identical to Soidal, just its own damage and skin, per the
twelfth pass above. And separately: a stray character had been typed directly
into `scripts/player.gd` (a bare `d` before the tab on the `motion_mode` line
in `_ready()`), breaking the indentation and the whole parse -- not a
deliberate edit, not related to anything in this pass, just corruption picked
up between sessions. Removed.

All four suites unaffected by every fix above: `bpb_verify` 75/75,
`items_verify` 233/233, `chat_commands_verify` 45/45, `soidal_verify` 16/16.

## Fourteenth pass, 2026-08-19 — the hover prompt on a stacked platform

USER-REPORTED: standing directly above ANY interactable showed its green box
and `[A]` prompt, even on a completely separate, structurally higher platform
with no connection to the thing below.

`Interactable.player_is_near()`'s vertical window is `[-(reach.y +
AIR_HEADROOM), reach.y * 0.5]` = up to 170 px above the thing's own floor
line, unconditionally. `AIR_HEADROOM` (140 px) exists so a jump taken AT the
interactable does not blink the prompt out mid-arc, an earlier USER-REQUIRED
fix already recorded on the constant itself -- but it was being added
regardless of whether the player was actually airborne, so a player standing on ANY platform
within 170 px directly above an interactable matched too. Ordinary level
layouts put platforms above things routinely; this was not an edge case.

The fix gates `AIR_HEADROOM` on the player having no floor within
`GROUND_PROBE_REACH` (6 px) of their OWN current feet position, via a fresh
`PhysicsRayQueryParameters2D` cast on layers 1+2 (matching `Player`'s own
`collision_mask` -- every surface the player itself treats as standable,
including one-way platforms). A player grounded on a stacked platform has
floor right under them (probe hits) and gets the tight window; a player
genuinely mid-jump has nothing under them (probe misses) and keeps the full
170 px.

**Deliberately not `is_on_floor()`.** First attempt used it, and
`tools/travel_verify.tscn`'s existing "hover survives a jump" test (which
teleports the player up by 40/90/140 px and checks after one `process_frame`,
rather than actually jumping through real physics) caught it immediately: the
40 px case came back grounded=true, only 90 and 140 came back false. This is
the project's own already-documented trap -- `is_on_floor()` reports the
PREVIOUS `move_and_slide()` call, and with velocity still exactly zero on the
first tick after a direct position change, that call is a same-position no-op
that never re-tests contact, so the stale `true` survives untouched; by the
second teleport the accumulated state finally clears. A real jump does not
hit this, because velocity is never exactly zero and every tick actually
moves the body. A raycast has no such state to go stale, so it is correct on
the very first check either way. Confirmed with a throwaway scene: a player
grounded on a real platform 100 px above an interactable now reads
`near=false`; the same player made genuinely airborne at the same height
(platform moved out from under them) reads `near=true`; standing directly at
the interactable still reads `near=true`.

All seven suites unaffected: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48 (was 47/48 with the `is_on_floor()` attempt -- the
"still hovered 40 px up" case, which is what caught it), `audio_verify` 23/23.

## Fifteenth pass, 2026-08-19 — InventoryUI's font was still the blurry one

USER-REPORTED, with a capture of the Godot editor's embedded game preview:
"STATUS" and "SELECTED" text legible in the real game reads as soft and hard
to read in this build.

The eleventh pass (2026-08-15) already found and fixed this exact mechanism
for the Character screen: `assets/ui/baked_fonts/*.png` are ASCII glyphs
baked to transparent PNGs at a FIXED resolution matching their own display
size exactly (MEASURED: `hemi16.png` is precisely 352x156 = 16 columns of a
22x26 cell, not a pixel more -- zero oversampling headroom), so any
non-integer scale factor between the 1280x720 canvas and the actual output
turns each glyph into unevenly-sized blocks under nearest-neighbour sampling.
`CharacterUI`/`stat_bars.gd` were switched to the game's own live TTFs
(`assets/font/HemiHeadBold.ttf`, `TenbyFive.ttf`), which rasterise fresh at
whatever the real output size is and so have no fixed source resolution to
run out of. `InventoryUI` was never migrated alongside it -- it (and
`GroundItem`, which draws the same "SELECTED" tooltip on a dropped item) both
still went through `BitmapTextRenderer`, the original baked-sheet renderer.

This project's own screenshot tools capture the 1280x720 canvas at 1:1, which
is exactly the one case this bug can't appear in -- every prior visual
capture in this repo was accidentally blind to it. Reproduced instead by
forcing the actual failure condition: `godot --resolution 3400x1912` (the
user's own capture's editor-panel size, a non-integer 2.6x) through the same
render path. The STATUS panel is visibly aliased there and clean at 1:1,
confirming the scale mismatch as the cause rather than anything specific to
the editor's preview panel.

**Fix:** rewrote `scripts/bitmap_text.gd`'s internals to draw live TTF text
(the same `draw_string()` / `get_string_size()` / `get_ascent()` pattern
`StatBars.draw_label()` already uses) instead of baked-sheet blits, while
keeping its exact public API (`draw_text()`, `measure()`, `has_style()`,
including the CENTER/RIGHT alignment and TOP-LEFT-anchored `position` the
callers already expect). Both callers (`InventoryUI`, `GroundItem`) needed
zero changes. The seven style names map to the same two fonts and point
sizes `docs/INVENTORY_UI.md` already documented (`tenby7`..`tenby12` ->
TenbyFive.ttf at 7/8/9/11/12, `hemi16`/`hemi32` -> HemiHeadBold.ttf at
16/32), so glyph advances come from the same font at the same sizes the
sheets were originally baked from and the layout should not visibly shift.
Re-rendered `artifacts/soidal_modifier_tooltip.png` at both 1:1 and the
forced 3400x1912 confirms it: clean at native res as before, and now ALSO
clean at the scale that used to alias.

No new font files were sourced -- the existing `assets/font/*.ttf` (read from
the user's own installation, per this project's whole basis) were already
enough once the actual mechanism was identified; the user had offered to
download alternates, which turned out not to be needed.

All seven suites unaffected: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

`assets/ui/baked_fonts/*` and `metrics.json` are now unread by any script.
Left in place rather than deleted -- nothing in this pass needed to touch
them, and removing assets isn't this fix's job.

## Sixteenth pass, 2026-08-19 — modifier tiers, and Mobility/Body join Soidal

> **SUPERSEDED in part.** The cap and the naming are still four and still
> Modified/Custom/Experimental/Prototype, but WHAT COUNTS AS ONE has since been
> corrected by the user: a COUNT field is one modifier per step, so five Blasts
> against a stock three is two. "Ranks on one type don't count extra" still holds
> for everything else -- the Prototype Soidal capture's five Range ranks are one
> modifier. See `ItemData.COUNT_MODIFIER_PROPERTIES`. The rest of this entry is
> the record of the pass that built it.

USER-REQUIRED, matching the reference video: no item may carry more than four
DISTINCT modifier types at once (ranks on one type don't count extra), and its
name gains a prefix once it has any -- Modified/Custom/Experimental/Prototype
at 1/2/3/4. "Prototype" was already sitting in a code comment from a previous
pass ("Five ranks turn the stock 375 into the green 500 in the Prototype
capture") without the naming RULE itself ever having been built.

1. **`ItemData.MAX_APPLIED_MODIFIERS` / `MODIFIER_TIER_PREFIX`.**
   `with_modifiers()` now stops adding new distinct types once four are
   applied (ranks past that point are a no-op, matching how a single
   /give call already can't repeat one modifier key), then renames the
   instance from `applied_modifiers.size()`. Every reader of
   `display_name` -- chat's "Spawned ...", the SELECTED tooltip, the ground
   label -- picks it up for free from one mutation point; no caller changed.
   `AdminCommands._give_command` compares requested vs. applied count and
   appends a second message ("...the last N requested were ignored") when
   the cap actually trimmed something, so a dropped modifier is never silent.

2. **Soidal/Jansky's modifier list was never checked against the wiki.**
   USER-REPORTED. It carried `damage` and `bounces` -- neither weapon varies
   its damage or bounces, and neither was ever in the wiki's own modifier
   list for this pair. Down to the six the wiki (and the user) actually
   list: Range, Shots, Penetrating, Explosive Ammo, Armor Piercing, Precise.
   Explosive Ammo was the one point of disagreement between the user's list
   and the wiki/this project's own earlier work -- USER-CONFIRMED keeping it
   after being asked directly, so all six stay, capped at four active.

3. **Mobility and Body are no longer placeholder stat blocks.** Every item
   was checked against the wiki (`ee.wrya.net/wiki/starbreak:wildfire_equipment`,
   fetched fresh for Mobility and again for Body). Talons' modifier set was
   already right; Trackers' and the two Empyreals tiers' were wrong --
   Trackers had Crit Chance/Armor/Movement Speed and should have Damage/Jump
   Height/Crit Damage, and Empyreals/Aeonic Empyreals were sharing ONE
   modifier set when the wiki gives them two different ones (Aeonic adds Crit
   Chance and Crit Damage on top of doubled Armor/Jump/Movement steps). The
   base "Jerkin" had armor 4 instead of 5 and no -2 Movement Speed, unlike
   every other tier in its own family; its modifier set (and Brigandine's,
   which reused the same generic helper) was Armor/Damage/Movement when the
   wiki says Damage/Crit Chance/Movement -- no Armor modifier at all, despite
   Armor being the family's own base stat. Durable Hyrst, Bandolier, Double
   Bandolier, Berserker and Frenzied Berserker had no modifier_specs at all;
   Frenzied Berserker was also missing its base +3% Crit Chance / +1.0x Crit
   Damage. All fixed; full detail sent to the user directly as
   `wildfire_gear_audit.xlsx` (not checked into this repo) alongside every
   other item's stats for cross-checking.

   The now-generic, no-longer-accurate `_body_modifiers()` helper is deleted
   outright rather than kept unused -- nothing else called it.

4. **Three items are genuinely UNCONFIRMED, not guessed.** Equipoise, the
   singular "Empyreal" (distinct from "Empyreals"), and Brigandine appear in
   neither the wiki's equipment page nor this project's other two historical
   sources (`docs/BARSTEAK_HANDOFF.md`,
   `docs/starbreak_reference_data.json` -- checked directly, zero hits for
   any of the three in either). Their invented stats/modifiers from an
   earlier pass are removed; they're bare placeholders now, per this
   project's standing rule not to invent unconfirmed numbers.

**A stale test caught a real regression the hard way.** `chat_commands_verify`
hung indefinitely (not just slow -- confirmed stuck for 3+ minutes producing
zero further output) after `/give jerkin armor=2` started failing, because
Jerkin genuinely has no Armor modifier now. The failure path's dictionary
lookup on a missing `spawn_item` key threw an uncaught script error inside
the test's driving coroutine, which left the SceneTree idling forever instead
of reaching its own `quit()` -- worth knowing, since the SAME shape of bug
(a script error inside an `await`-driven test `_run()`) would hang silently
again rather than fail loudly. Updated the test to `/give jerkin movement=1`,
which is a real modifier now (`-2 -> 2`, matching the wiki's own "Net Value
2").

All seven suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

## Seventeenth pass, 2026-08-19 — HomeChest was a second, unfixed copy

USER-REPORTED: the stacked-platform hover bug (fourteenth pass) was still
happening, specifically for chests.

`HomeChest` never actually extended `Interactable` -- it `extends Node2D` and
hand-duplicated the whole public contract (`player_is_near()`, `_process()`,
`_draw()`, `prompt_bounds()`, `HOVER_COLOR`/`HOVER_WIDTH`) to join the
`interactables` group by matching interface rather than by inheritance. The
fourteenth pass fixed `Interactable.player_is_near()` and never touched this
second copy, so chests kept the old unconditional-`AIR_HEADROOM` bug the whole
time. `chest_verify` has no hover test at all, and `travel_verify`'s two chest
cases ("standing on it" / "90px up") don't cover the stacked-platform case
either -- they teleport-and-wait like the interactable ones do, which is the
signal for "grounded elsewhere," not "elsewhere entirely."

Rather than patch the duplicate a second time, `HomeChest` now genuinely
`extends Interactable`: `player_is_near()`, `_process()`, `_draw()`, and
`prompt_bounds()` are all inherited rather than re-implemented, `hover_rect`
is pointed at the chest's own measured `HOVER_RECT` in `_ready()` (which calls
`super._ready()` first), and only what's actually chest-specific stays
overridden (`label() -> "Stash"`, `activate()` opening the stash instead of
emitting `activated`). `HOVER_COLOR`/`HOVER_WIDTH` and the default `reach`
were already identical between the two copies -- Interactable's were
originally copied FROM HomeChest's, per that class's own doc comment -- so
nothing about the chest's look or feel changes, only that there is now one
implementation instead of two to keep in sync.

Verified the exact reported scenario directly, the same way as the
fourteenth pass: a chest with a real platform 100px above it, same x --
player grounded there now reads `near=false` (was the bug); standing at the
chest itself still reads `near=true`.

All seven suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

## Eighteenth pass, 2026-08-19 — Soidal was perfectly accurate unmodified

USER-REPORTED, with a decompiled client source (`mvmmoclient.exe.c`, ~585k
lines) attached as evidence. Confirmed DECOMPILED, not inferred from footage
this time: `Gun::shoot` rolls a random angle for every shot from the item's
own `jitter_` stat, and the Precise modifier's `precisionBoost_` reduces that
roll by a PERCENTAGE of itself --

```
iVar12 = item.precisionBoost_;
if (iVar12 != 0) { jitter = jitter * (100 - iVar12) / 100; }
if (jitter != 0) { angle = PRNG::next() % jitter - jitter / 2; }
```

-- never to a hardcoded amount. A weapon with any jitter to begin with is
never perfectly straight without Precise maxed. Soidal's `projectile_jitter_deg`
was 0 (unset), so every shot fired dead straight regardless of the modifier --
exactly the bug reported, and consistent with the wiki's own "significantly
reduced deviation compared to standard Repeaters" (reduced, not absent).

`Player._projectile_offsets()` already had the exact right per-shot jitter
mechanism, built for the Shotgun's fan -- it just needed the SAME
percentage-based reduction applied before drawing the random offset.
`ItemData.precision` already runs 0.0-1.0 across Precise's two ranks (0.5
each, unchanged from before this pass), which maps onto the decompiled
formula directly: `jitter_deg * (1.0 - precision)`. Rank 2 zeroes it exactly,
which reads right for a modifier named Precise being ABLE to reach perfect
accuracy rather than only improving on it.

**What's measured versus placeholder, split cleanly:** the MECHANISM (jitter
applies at stock, Precise reduces it by percentage, maxed Precise removes it
entirely) is DECOMPILED, not a guess. The MAGNITUDE -- Soidal and Jansky are
both set to `projectile_jitter_deg = 4` -- is a labelled placeholder, not a
measurement: the decompiled code carries the FORMULA, not the per-item DATA
that would give Soidal's actual `jitter_` value, and neither of the two
capture attempts for this pass reached a readable file (both landed in
`TemporaryItems`, which macOS clears before a next turn can reach them --
same as every earlier capture this session). 4 was chosen only as "visibly
less than the Shotgun's own measured 6," per the wiki's comparison being in
that direction. Verified the WIRING directly (20 stock shots average nonzero
with a visible spread; Precise rank 1 measurably narrows it; Precise rank 2
is 20/20 exactly zero) -- what's unverified is only the stock number, and it
needs the same kind of frame-by-frame capture the Shotgun's 6 came from to
replace the 4.

All seven suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

## Nineteenth pass, 2026-08-19 — airborne alone was still too wide a gate

USER-REPORTED, no new capture needed -- the report plus the seventeenth pass's
own scratch-probe method were enough to reproduce and fix it directly: the
stacked-platform fix (fourteenth pass) narrowed AIR_HEADROOM to "not grounded
right now", but that alone still isn't "did the player ever stand at THIS
interactable" -- jumping (or falling, or just being airborne for any reason)
within reach of an interactable the player was never actually near while
grounded lit it up too, the same shelf-above-a-chest shape of layout as
before, just from the air instead of from a different platform.

`Interactable` now tracks `_armed_from_ground`: true only on ticks where the
player is BOTH grounded (per the fourteenth pass's raycast) AND inside the
tight (non-headroom) window, false the instant either stops holding.
AIR_HEADROOM's extended window is gated on THAT, not on airborne-ness alone --
so it only keeps an interactable lit through a jump that actually started at
it, exactly the original USER-REQUIRED behaviour, and nothing lights up for
an interactable the player is merely passing near or above in the air.
`HomeChest` needed no changes at all: inheriting `player_is_near()` instead of
duplicating it (seventeenth pass) means this fix reaches chests for free.

Verified directly with a throwaway scene, no player physics needed (only
`global_position` and a real floor body for the raycast to find): airborne
80px above an interactable NEVER visited while grounded reads `near=false`;
the same interactable, visited on the ground first then jumped from at the
same x, reads `near=true` on both the grounded and the airborne tick.

All seven suites unaffected: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

## Twentieth pass, 2026-08-19 — Down alone was aiming the gun into the floor

USER-REPORTED, from play: "when I press the down arrow key while shooting the
character shoots down, this should only happen when holding d and down arrow
key AND left or right arrow key... when the player holds down while shooting
the character should simply crouch and shoot like in the game." A capture
(`Screen Recording 2026-08-19 at 7.14.13 PM.mov`) was supplied as evidence but
never actually read -- the same AVFoundation `-11800` media-service fault
covered in "Measuring Soidal's jitter" below was still blocking every video on
this Mac at the time. Fixed from the report alone because it's an exact,
unambiguous input-combination spec, not a vague feel report, and because the
existing sibling mechanic gave a directly analogous, already-correct pattern
to mirror.

**`_get_main_aim_direction()` treated Down as "aim diagonally down" on its
own**, with no check for whether the player was also moving. This exact
planted-vs-moving ambiguity already exists for the Frag's down throw
(`_get_second_throw_mode()`, eleventh pass): Down ALONE and grounded is one
behaviour, Down together with a horizontal arrow (or Down in mid-air) is a
different one. The Main weapon's aim never got the same split, so simply
crouching and holding the trigger -- no horizontal arrow at all -- fired into
the floor.

`_get_main_aim_direction()` now takes `grounded: bool` and only returns the
down diagonal when `Input.is_action_pressed("crouch") and not
_down_press_is_blast` AND (`not grounded or not
is_zero_approx(_get_horizontal_axis())`) -- otherwise Down alone falls through
to the same `Vector2(_facing, 0.0)` as no direction held at all. Both call
sites (`_try_main_attack`, `_update_live_weapon_aim`) now pass their already-
available grounded state through instead of calling the function bare.

**This unlocked an authored pose, not just an angle.** Running
`tools/fire_trace.tscn` after the fix shows Down-alone now selects
`wildfire/fire/arblast/crouch_forward` (state 57) -- a real, distinct pose
that was sitting in the BPB data completely unreachable before, since the old
code could never produce a horizontal aim while crouching. Down+Right still
correctly selects `crouch_down` (state 58), and releasing the horizontal arrow
while still crouched returns to `crouch_forward`. That the game's own art
already had a dedicated "crouching, aiming forward" pose is independent
evidence this was a real bug, not a stylistic call.

`tools/fire_trace.gd`'s tick-150 demo is updated to show both cases (Down
alone stays forward; adding Right swings it to the diagonal; releasing Right
returns to forward) rather than the old single "crouch swings it down"
demonstration, which described the bug, not the fix.
`tools/items_verify.gd`'s crouch-down checks (lines ~252, ~508-515) call
`ShellAnimator.begin_weapon_fire()` / look up state indices directly with an
explicit aim vector or clip key, never through `Player`/`Input`, so they were
never exercising the buggy code path and needed no changes.

All seven suites unaffected: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

**Still open**: the supplied capture has not actually been watched (decode
blocked). Re-check this against it once video works again -- specifically
whether the down-diagonal angle itself (`Vector2(_facing, 1.0).normalized()`,
unchanged by this pass) is right, and whether airborne+Down really should
behave like the "moving" case (assumed, by analogy with the Frag; the user's
report only described the grounded planted-vs-moving split explicitly).

## Twenty-first pass, 2026-08-19 — air_jumps was never spent, only displayed

USER-REPORTED: "the empyreals need to give an air jump and the aeonics need
to give 2 air jumps." `PlayerStats.get_effective_air_jumps()` (sixteenth
pass) summed the equipped Mobility item's `air_jumps` stat correctly, but
`grep`ping `scripts/player.gd` for any of `get_effective_air_jumps`,
`air_jump`, `_jumps_remaining`, or `double_jump` returned nothing at all --
the number only ever fed the Character-screen "Air Jumps:" readout
(`player_stats.gd:494`). No code path spent it. Equipping either item was
correctly inert, per the report.

Added the missing spend, mirroring `_air_blasts_remaining` -- the existing,
already-correct sibling mechanic for the Special slot's air Blast -- field
for field: a new `_air_jumps_remaining` counter, refilled from
`PlayerStats.get_effective_air_jumps()` at every point `_air_blasts_remaining`
already gets refilled from `max_air_blasts` (grounded-tick start, the
newly-landed branch after `move_and_slide()`, the inventory-locked physics
variant, `_ready()`, and `_reset_player()`), so equipping different Mobility
gear mid-game is picked up the next time the player is grounded, the same way
everything else stat-based already works. `_try_buffered_jump()` now checks
`grounded_jump := is_on_floor() or _coyote_timer > 0.0` first; if that's
false, an attempt still succeeds while `_air_jumps_remaining > 0`, spending
one and using the SAME launch formula as a grounded jump (nothing in any
source distinguishes an air jump's height).

**Verification needed its own probe, and the probe itself had two false
starts worth recording so they are not repeated.** `tools/air_jump_probe.tscn`
drives the real controller through a ground jump plus three more Jump taps
while airborne, for no-Mobility/Empyreals/Aeonic Empyreals, and checks both
`_air_jumps_remaining`'s transitions and `velocity.y` snapping to the launch
speed. First version tap-released Jump almost immediately after every press,
which -- correctly, this is `jump_release_multiplier` doing its job --
shrinks that jump to a short hop; short hops land within the probe's own
retry spacing, so a later attempt reads as a wrongly-granted air jump when it
is actually a perfectly legitimate NEW ground jump after landing. Fix:
remove the floor entirely right after the first jump fires, so nothing in
the sequence can ever land. Second version sampled `velocity.y` AFTER
calling `Input.action_release`, which — same mechanism — reads the
already-shrunk velocity and misses genuine launches too; sampling has to
happen before the release. Final version: press, sample 3 physics frames
later (`is_action_just_pressed` resolves one tick after `action_press`, this
project's own documented trap), then release. 12/12 across all three
loadouts, and the `_air_jumps_remaining` transitions printed alongside each
sample (1→0 for Empyreals, 2→1→0 for Aeonic) are the real evidence -- the
velocity threshold is corroborating, not primary.

All seven suites unaffected: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

## Twenty-second pass, 2026-08-19 — InventoryUI's headers were on the wrong font

USER-REPORTED, from a photo of "MAIN": "it's hemiheadbold for the ui it
turns out." `InventoryUI`/`GroundItem`'s section headers ("MAIN", "SECOND",
"SPECIAL", "MOBILITY", "BODY", "HOME", "NAME", "STATUS", "INVENTORY",
"SELECTED") and the STATUS panel's per-row field labels ("Level:", "Armor:",
etc.) were all on `tenby*` styles (TenbyFive, this project's numbers font).
`scripts/stat_bars.gd` -- the Character screen, already correct since the
eleventh pass -- has carried the answer the whole time: `LABEL_FONT =
HemiHeadBold.ttf`, `VALUE_FONT = TenbyFive.ttf`, and every call site there
already follows it (`draw_row()`'s `row["label"]` in `LABEL_FONT`, the
"CHARACTER" title in `LABEL_FONT`, `row["value"]` in `VALUE_FONT`). The
fifteenth pass's baked-bitmap-to-live-TTF migration for `InventoryUI`/
`GroundItem` (see `scripts/bitmap_text.gd`'s own docstring: "the same seven
named text styles InventoryUI and GroundItem ALWAYS used") preserved
whichever style each caller already had rather than questioning it, so this
mismatch predates that pass and was never caught.

**Rule applied, matching stat_bars.gd's own split exactly**: any section
header or field LABEL is Hemi; the actual VALUE next to it (player name,
stat numbers, item display name, tooltip body rows, key-hint text) stays
Tenby. Three new styles added to `BitmapTextRenderer._styles`
(`scripts/bitmap_text.gd`) -- `hemi8`, `hemi9`, `hemi12` -- at the SAME point
sizes the Tenby styles they replace used, so only the typeface changes, not
positions already measured against captures. Switched:
`EQUIPMENT_NAMES` (`hemi8`), "NAME"/"STATUS"/"SELECTED" (`hemi12`),
"INVENTORY" (`hemi9`), and `GroundItem`'s own "SELECTED" (`hemi12`, same
tooltip header, drawn a second time for dropped items). Left on Tenby, by
the same rule: `player_name`, `row["value"]`, `item.display_name`, the
SELECTED tooltip's combined `row["text"]` lines (label+value baked into one
string, not cleanly separable), "Usable by: ...", and every `[A]`/`[D]`/
`[Tab]` key-hint pair (no header/value structure to apply the rule to).

**Naive swap broke the STATUS panel.** HemiHeadBold renders measurably wider
than TenbyFive at the same nominal point size -- `Font.get_string_size()` at
size 8: "Knockback Resist:" is 75px in Hemi against Tenby's 58, blowing past
the 59px budget between the label column (x=21) and the fixed value column
(x=80) and overlapping "0%" directly on top of the label text ("Movement
Speed:" and "Damage Bonus:" collided too). Measured every label in
`PlayerStats.get_status_rows()` at sizes 6/7/8: all twelve fit the original
59px budget at 6 (max 56px), none do at 7 (max 65px). Row labels use a new
`hemi6` style, one size down from the section headers' `hemi8`/`hemi9`/
`hemi12` -- labels already read smaller than their section header before
this pass (was tenby8 under a tenby12 "STATUS"), so a further step down
under `hemi6` keeps that same relationship rather than introducing a new one.
**This specific size is unverified against a reference capture** -- it is
the largest that avoids the collision this project's own layout already
has, not a measurement of what the real game does here; revisit if a capture
ever shows this panel.

**Second USER-REPORTED regression from the same change, same pass**: "the
whole banner is in the wrong place now... its like a little bit down from
where it shuold b." `BitmapTextRenderer.draw_text()` positions the baseline as
`position.y + font.get_ascent(size)`, and every existing call site's
`position.y` was tuned against TenbyFive's own ascent. MEASURED
(`Font.get_ascent`): HemiHeadBold's ascent equals its point size exactly
(`get_ascent(12) == 12`); TenbyFive's runs about 3/4 of it
(`get_ascent(12) == 9`) -- so swapping a call site from a tenby style to the
same-numbered hemi style baselines it 1-3 px lower with no position change at
all (delta by size: 6->1px, 8/9->2px, 12->3px). Fix: `draw_text()` now always
computes the baseline offset from `TENBY_FONT.get_ascent(size)`, never the
style's own actual font -- "top-left" then means the same vertical position
for every style, matching the function's own doc comment, instead of drifting
per-font. Zero effect on `tenby*` styles (`font == TENBY_FONT` there
already); this is what fixes every hemi6/8/9/12 call site added above in one
place rather than hand-offsetting each one.

All seven suites unaffected: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

## Twenty-third pass, 2026-08-19 — ground items had no hover outline

USER-REPORTED, with a real reference screenshot of the SELECTED tooltip
showing a green box around the hovered item's sprite: "When the player is
hovering over an item put this green box around it." `GroundItem` drew the
item's icon and, once the player stood over it, the SELECTED tooltip panel --
but never any outline on the item's own sprite. That is a real gap, not a
duplicate of `Interactable`'s existing green hover box: `Interactable` covers
chests and travel points specifically (per its own doc comment, "USER-
REQUIRED: this behaviour is UNIVERSAL... the chests and the map tunnels are
both `interactables`"), and `GroundItem` was never one of them -- it extends
`Area2D` with its own pickup-radius trigger (`PICKUP_RADIUS = 18.0`), a
genuinely different mechanic from Interactable's reach-based one, so folding
it into that class was not a good fit.

Added a `HOVER_RECT` sized to the same `ICON_SIZE` the icon itself draws
within (`Rect2(-ICON_HALF_HEIGHT, -ICON_HALF_HEIGHT, 23.0, 23.0)`, centred on
the node same as the icon), drawn with `Interactable.HOVER_COLOR` /
`Interactable.HOVER_WIDTH` referenced directly rather than copied -- the
seventeenth pass's whole point was that a second copy of a shared constant is
exactly how a later fix to one stops reaching the other; a plain constant
reference carries no such risk the way duplicating HomeChest's whole
interface did. Shows under the same `_player_inside` condition the tooltip
already uses, so the box and the tooltip always agree.

All seven suites unaffected: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

## Twenty-fourth pass, 2026-08-19 — the equipment strip sat 8 px low, and KEYS

Two USER-REPORTED items, both in `scripts/inventory_ui.gd`.

1. **The equipment strip was not flush with the top of the screen.** Distinct
   from the twenty-second pass's ascent bug (which moved the TEXT relative to
   its own banner and is fixed); this is the whole cluster -- banner, labels,
   slot icons, key hints -- sitting too far down the canvas. Verified by
   sampling the rendered frame's actual pixels rather than eyeballing a
   scaled screenshot: `LABEL_BANNER`'s own fill (near-black, rgb 0.01) ran
   y=18..20 against the room background's 0.09/0.10/0.15, i.e. the banner's
   authored `Rect2(972, 10, 308, 11)` really was 10 px down with the glyph
   rows at y=10..14 inside it. Every Y anchor in the cluster moved up by the
   same 8 px -- `LABEL_BANNER` 10->2, the label text 9->1,
   `EQUIPMENT_CENTERS` 32->24, the key hints 43->35 -- preserving the
   existing 11 px row rhythm between them instead of nudging one piece and
   breaking the spacing. **APPROXIMATE, not measured**: the reference capture
   supplied is a different resolution with no shared pixel grid to register
   against, so this is "flush with the top edge, gap closed" rather than an
   exact offset; revisit if a 1:1 capture of this strip turns up.

2. **KEYS panel on the 9th inventory cell.** USER-REQUESTED, with a reference
   capture showing a real "KEYS" panel (Fungus Cave: 3, Underground Base: 6,
   Strands: 1, ...) replacing the SELECTED panel while that cell is hovered.
   The 9th cell has always been the search/keys icon rather than a real item
   slot -- `_selected_item()` already returns null for
   `_selection_index >= INVENTORY_CAPACITY` and `_activate_selection()`
   already special-cases index 8 as a no-op -- so `_draw_selected_panel()`
   simply drew nothing there. It now branches to `_draw_keys_panel()`, which
   reuses the same `_draw_panel()` chrome and `SELECTED_PANEL_ORIGIN`/
   `SELECTED_PANEL_WIDTH` the SELECTED panel uses, with a `hemi12` "KEYS"
   header (matching the header-font rule from the twenty-second pass) over a
   single `tenby8` "No Keys" line. **Deliberately no per-area key counts**:
   nothing in this project tracks keys yet, and the reference's six area rows
   would be invented data. When key tracking exists, this function is the one
   place to list them.

   **The panel keeps its full size while empty.** USER-REQUIRED after a first
   cut sized it to its content (a 40 px stub around the one "No Keys" line):
   in the reference it is a fixed fixture beside the INVENTORY panel, not a
   tooltip that grows with its contents the way SELECTED legitimately does.
   `KEYS_PANEL_ROWS = 6` (the reference's own list: Fungus Cave, Underground
   Base, Strands, Temple of the Lost, Vanquished, Unknown) feeds the same
   height arithmetic `_draw_selected_panel()` uses for the slot they share --
   first row at y 70, 9 px pitch, 19 px of chrome past the last row -- so
   both panels carry identical padding instead of a second hand-tuned set of
   numbers, and the row COUNT rather than the content length is what fixes
   the size. **The resulting 77 px height is derived from this project's own
   9 px tooltip row pitch, not measured off the reference** -- the capture is
   a different resolution with no shared pixel grid (same limitation as the
   equipment-strip offset above), and its rows look to sit on a wider pitch
   than our tooltips use. Revisit together with that offset if a 1:1 capture
   turns up.

All seven suites unaffected: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23.

## Twenty-fifth pass, 2026-08-19 — Eschaton has art

USER-REQUESTED with three reference captures of the real Eschaton: "let's
start adding in some textures to eschaton, add in all the textures u see,
remember .bpb files, make sure everything is right." Eschaton drew nothing but
its semantic blockout before this. `scripts/eschaton_decor.gd` is new and
mirrors `HomeDecor`'s shape; `Room` builds it for the non-home map exactly as
it already built HomeDecor for home.

**What went in, all from the shipped `lobby` set:**

1. **The nebula backdrop.** ORPHAN ART, and the same trap as the Home's own
   starfield two ways over: it is sprite index **5** of the `lobby` atlas
   (page 0, rect (880, 8), 1024 x 640 atlas = 512 x 320 logical), referenced
   by NONE of the set's 78 clips, so no clip-name search can find it -- and
   it is the same 1024 x 640 the Home's starfield was. Found by asking which
   sprites no animation touches (`tools/lobby_orphan_probe.tscn`, new, works
   on any set). `Room._draw_eschaton_backdrop()` tiles it across the whole
   map through the existing `_tile_starfield()` helper. Unlike Home's it is
   NOT clipped to room interiors -- Eschaton is open sky, with no room
   footprint to clip to.

2. **Platforms, and this is the pass's strongest evidence.** The set ships
   seven `roofledge<N>` clips. Their authored logical widths, MEASURED with
   the new `tools/lobby_bounds_probe.tscn`, are 48.5 / 95.5 / 128.0 / 144.0 /
   160.5 / 176.0 / 272.0. Eschaton's 72 platforms -- transcribed
   independently, by colour-keying the in-game map view at 2.43 logical px
   per map pixel, long before any of this art was looked at -- cluster at
   49 / 95 / 126 / 143 / 158 / 175 / 270. **Every common platform width in
   the map lands within ~2 px of an authored art width**, and the single most
   common one (95 logical, sixteen platforms) matches `roofledge192`'s 95.5
   almost exactly. Two unrelated measurements agreeing that closely is what
   says both the map transcription scale AND this art mapping are right; it
   is a much better check than anything a template match could have given.
   Each platform takes the ledge whose authored width is closest to its own,
   and a platform wider than the widest ledge is TILED from it rather than
   stretched -- the art is never scaled.

3. **Portals.** 35 of the 47 transcribed placeholders are 53-56 wide by 80-85
   tall, a tight cluster that is plainly one repeated object, and the
   captures show Eschaton full of portals at that cadence. They draw
   `lobby.scportal` at its authored 104.0 x 164.2, centred on the block and
   sitting on its bottom edge. The block is the portal's inner frame; the
   authored glow extends well past it, which is why the art is bigger than
   the rect and is drawn unmodified anyway, per this project's standing rule.

**Deliberately NOT done, rather than guessed:**

- **The orange portals.** All FOUR of `scportal`'s states are blue -- rendered
  and looked at, `tools/lobby_portal_states.tscn`. The captures clearly show
  both orange and blue, so the orange one is not a state; it is almost
  certainly a CHARACTER MAP recolouring the same clip, which is the mechanism
  this project already uses for the Shotgun's muzzle flash and the
  Soidal/Jansky skins. Not yet identified, so every portal is blue for now.
- **The striped pillars** (`lobby.backspire` 195 x 389, `backspire2` 103 x
  547, plus orphan sprites 112 and 201 which are pillar segments). These are
  the columns the whole map hangs off in the captures, but they are exactly
  what the mapkit deliberately does NOT emit -- USER-CONFIRMED as "not part
  of the map", carrying no collision, so there are no rects to place them on.
  Placing them needs a new mapkit pass keying the map view's diagonal
  hatching, NOT hand-placement (`docs/START_NEW_CONVERSATION_PROMPT.md`'s own
  rule: hand-edits break the diff that keeps the map honest).
- **The statue, buildings and shops.** The remaining 12 placeholders are
  one-off large footprints (up to 241 x 66 and 207 x 190) and the set has
  plenty of candidates -- orphan sprite 87 (488 x 1138) is unmistakably the
  big winged statue, and `bgbuildings1/2/4/5`, `midbuilding1/4/5`,
  `building1/2/3`, `hatstore`, `merchantstore`, `ucshop`, `fountain`,
  `guildreg`, `depository` are all there. Nothing has established WHICH art
  belongs to WHICH footprint, so none of them are drawn rather than being
  assigned by eye.

**Two bugs found on the way:**

- `tools/home_art_export.tscn` takes `--art-set=` (ninth pass) but two lines
  still hardcoded `home` -- it fetched the home DOCUMENT for a lobby clip
  name and would have crashed on the null, and wrote to `artifacts/home_art/`
  regardless. Both fixed. It then turned out to stall on this set's larger
  pieces anyway (it resizes a SubViewport per clip; `bgbuildings2` is 1200 x
  354 logical, `branch2c` 872 x 1022), which is why the new probes render one
  contact sheet in a single frame instead.
- A `BpbSprite` with no `play_state_index()` call has no current state and
  silently draws NOTHING. The whole decor layer came back empty over a
  correctly-tiled backdrop until that was added, matching `HomeDecor._add()`.
  Worth knowing: it fails silently, with no error and no missing-art report.

`scripts/eschaton_decor.gd` takes its rect lists as ARGUMENTS rather than
reading `Room`'s constants: Room already reaches into the decor class for the
backdrop sprite index, and reading back the other way makes a cycle GDScript
refuses to compile ("Identifier EschatonDecor not declared", from the
class_name never registering). Room also refers to it through its preloaded
script const rather than the class name, for the same reason.

`tools/map_shot.tscn` and the `overlay.py` diff are UNAFFECTED and still
meaningful -- map_shot builds its image from the rect lists directly, not from
a viewport render, so the art layer cannot leak into the map comparison.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `camera_probe` 10/10,
`air_jump_probe` 12/12, and the 180-frame smoke runs with zero errors.

New tools, all reusable on any set: `lobby_orphan_probe` (sprites no clip
references), `lobby_bounds_probe` (every clip's authored size, no rendering),
`lobby_sheet` (one-frame contact sheet), `lobby_portal_states` (per-state
render).

## Twenty-sixth pass, 2026-08-19 — pick up vs equip, and the loot sounds

USER-REPORTED with a reference capture of the real SELECTED panel: a loose
item offered "[A] Pick Up" unconditionally, there was no [Shift]+[A] path for
one at all, and none of it made a sound.

**The rule, USER-REQUIRED:**

| slot | actions | sound |
|---|---|---|
| EMPTY | `[A] Equip` only | `pickup.ogg` |
| OCCUPIED | `[A] Pick Up` (into the inventory) | `pickup.ogg` |
| OCCUPIED | `[Shift]+[A] Equip` (swap into the slot) | `equip.ogg` |

So `pickup.ogg` covers BOTH outcomes of [A] -- the empty-slot equip as much as
the store -- and `equip.ogg` belongs only to the swap. `GroundItem.
slot_is_occupied()` is the one test that splits them, and it drives the
prompt and the behaviour from the same place so they cannot disagree.

1. **`[A]` needed no behaviour change, only a label and a sound.**
   `PlayerStats.take_item()` already equips when the slot is empty and stores
   otherwise; what was wrong was that the prompt said "Pick Up" either way.

2. **`[Shift]+[A]` is new for loose items.** `GroundItem.try_equip()` wears
   the loose item and puts the displaced one **on the ground in its place** --
   this node stays alive and simply changes which item it holds. That mirrors
   `PlayerStats.equip_from_inventory()`'s own documented trade ("whatever was
   already worn goes back to the slot the new item came from, so a swap never
   needs a spare cell"), applied to the world instead of the grid, and it
   means **the swap cannot fail on a full inventory** -- asserted directly in
   the probe, since an inventory-based swap would fail exactly when a player
   most wants it. Shift is `blast_modifier`, but a Blast needs a fresh ARROW
   press, so holding it with [A] cannot fire one.

3. **`Audio.play_loot()` is new.** Loot sounds are NOT per-shell -- picking an
   item up sounds the same whoever does it -- so they live in
   `assets/sfx/loot/` (ammo, boost, chest, ec, equip, health, key, pickup,
   slot) and could not go through `play()`, which only ever reads
   `assets/sfx/pc/<shell>/`. Both now share one `_play_path()` helper and the
   same voice pool; `play()`'s own behaviour is unchanged and is re-checked in
   the probe because it was refactored underneath.

`tools/pickup_equip_probe.tscn` covers all three actions, both slot states,
and the full-inventory case, 22/22. It asserts the sounds by checking the
stream Audio actually LOADED rather than trusting the call -- a wrong or
missing path returns false and would otherwise look identical to success from
outside, which is how a silent sound bug would survive a green test.

4. **The EQUIPPED comparison panel** (USER-REQUESTED immediately after, off
   the same capture). A second panel sits beside SELECTED showing the item
   already worn in the loose item's slot, so the two can be read against each
   other. It appears on exactly the condition the [Shift]+[A] line does --
   there is nothing to compare against when the slot is empty -- so
   `slot_is_occupied()` governs both and they cannot fall out of step. No
   action lines on it: the reference shows none, and nothing on it is
   actionable.

   `_draw_item_panel(origin, header, item, with_actions)` is the refactor that
   makes this one panel body instead of two copies, and it **returns the rect
   it drew** so the EQUIPPED panel is placed beside whatever SELECTED actually
   came out as rather than at a hardcoded second origin. That matters because
   the two panels routinely differ in height -- a Prototype-tier item carries
   four extra modifier rows -- and either can be the taller one. Verified by
   rendering the deliberately-lopsided case (stock Shotgun loose, a
   four-modifier Soidal worn): both panels size to their own contents and
   neither clips. `TOOLTIP_GAP` between them is INFERRED off the capture's
   proportions, not measured -- different resolution, no shared pixel grid,
   the same limitation the equipment strip's offset carries.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `air_jump_probe` 12/12,
`pickup_equip_probe` 26/26, and the 180-frame smoke runs with zero errors.

5. **The cyan header rule** (USER-REPORTED as missing: "ur missing the blue
   line for the selected part"). A cyan bar runs from the header text to the
   panel's right edge. It marks the ACTIVE panel -- the reference draws it on
   SELECTED and leaves EQUIPPED's header bare -- so it is gated on the same
   `is_active` flag that already decides the action lines, rather than drawn
   for every header. Geometry INFERRED off the capture's proportions (no
   shared pixel grid, same limitation as `TOOLTIP_GAP`); the colour is the
   UI's own established `UI_CYAN`, not a fresh eyedropper value.

   Applied in THREE places, because it is one element that happens to be
   drawn from two files:
   - `GroundItem`'s SELECTED panel -- the reported case.
   - `InventoryUI`'s SELECTED panel -- the identical element in the overlay.
     Leaving it off here would have moved the inconsistency, not fixed it.
   - `InventoryUI`'s INVENTORY header, which **was already broken and the fix
     made it obvious**: it drew a `UI_LINE` hairline (16, 24, 21 at alpha
     170), a near-black rule on a near-black panel. Rendering it proved it was
     invisible rather than merely subtle, and the reference draws the same
     cyan bar there. The KEYS header got it too, for the same reason.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `air_jump_probe` 12/12,
`pickup_equip_probe` 26/26, and the 180-frame smoke runs with zero errors.

**Still open**: the INVENTORY overlay's own SELECTED panel
(`InventoryUI._draw_selected_panel`) does NOT get an EQUIPPED panel beside it.
The capture that drove this pass is a loose item in the world, so that is the
only case with evidence; whether the real game also compares while browsing
the inventory is untested here. Note the overlay has no ROOM for one at the
current geometry -- SELECTED spans x 1010-1122 and INVENTORY starts at 1122 --
so adding it there is a layout change, not just another call.

## Twenty-seventh pass, 2026-08-19 — the Body audit, and the Bandolier was wrong

**Superseded ammo arithmetic, September 30:** the source now establishes
`max(0, shell_base_with_boosts + equipped_Max_Ammo) * multiplier`. The old
flat +3 modifier and its ordering below were an incorrect interpretation of
the reported increase under x3. The COMMUNITY +1 modifier adds 2 capacity with
Bandolier and 3 with Double Bandolier. Both are universal gear per the user;
pickups are multiplied, weapon refunds are not. See `SBPE_CLIENT_MODEL.md`.
The historical checks below were run against the earlier model.

USER-REQUESTED: a spreadsheet of the Wildfire BODY slot, with each item's
picture and modifiers, to be corrected from. Built, sent, corrected, and the
corrections applied.

`tools/slot_audit_export.tscn --slot=<slot>` is new and works on any slot: it
dumps every item in that slot to JSON straight off the live `ItemData` objects
and renders each icon through the same `BpbContent.draw_icon()` path the
inventory uses, so **nothing in the sheet is re-typed** -- if the sheet is
wrong, the game is wrong the same way. It renders ONE contact sheet in a
single frame and then `Image.get_region()`s each cell out, rather than
resizing a SubViewport per item the way `home_art_export` does (which stalls).
Each cell is then trimmed to the art actually in it and upscaled
nearest-neighbour, because `draw_icon()` caps at the item's AUTHORED size and
most of these land at 11-24 px in the middle of a 120 px cell -- unreadable in
a spreadsheet otherwise.

**Nine of eleven items came back verified with no changes**: all five Jerkin
tiers (Armor 5/10/15/20/25, Move -2, +5% Damage / +1% Crit / +4 Move), both
Hyrsts (Armor 2/4, Move 3/4, +2% Crit / +0.5x Crit Damage / +5 Move), and both
Berserkers (-20/-30 Armor, +40%/+60% Damage, and Frenzied's extra +3% Crit
Chance / +1.0x Crit Damage). The sixteenth pass's INFERRED reading of Hyrst's
"2 Max" Crit Chance -- one +2% roll rather than two +1% ranks -- is now
CONFIRMED by the wiki's own Movement "Total 8" / "Total 9", which only work
out as base plus a single +5.

**The Bandoliers were wrong, in a way the sixteenth pass explicitly guessed
at.** That pass recorded "the multiplier phrasing is the wiki's own
description of what this project already tracks as the flat `ammo` field" --
it is not. USER-CONFIRMED: the multiplier is real.

- `ItemData.ammo_multiplier` is new and separate from `ammo`. Bandolier is
  `+1x` and DOUBLES the Second's charges; Double Bandolier is `+2x` and
  TRIPLES them. A Frag's 4 charges become 8 and 12; the build gave 5 and 6.
- The "Max Ammo" modifier prints as +1 on the wiki but really grants **+3
  flat charges** -- one roll worth three, NOT three stacking ranks of one --
  and is not itself multiplied. Its step is 3.0, `max_rank` still 1.
- `PlayerStats._second_charge_total()` is the one place the pool is now
  computed (two call sites duplicated the arithmetic before):
  `base_charges * (1 + multipliers) + boost_ammo + flat_ammo`. The multiplier
  applies to the WEAPON's own charges only; the ordering against the flat
  bonuses is INFERRED, since the wiki gives the two separately and never
  stacks them.

**And an asymmetry in the CARRIED charges**, USER-REPORTED from play: taking a
bandolier OFF cuts what you are carrying by the multiple removed, rounded down
(a x3 leaves a third), while putting one ON leaves your current charges
exactly where they were. So the pool grows without a refund and shrinks
proportionally. The build previously added the whole delta on any max change,
which paid out free charges just for equipping. `_sync_second_charges()` now
tracks the multiple in force (`_second_ammo_multiple`) so it can tell a
multiplier being removed from a flat bonus changing -- only the former touches
what is carried. Only the x2 removal is INFERRED; the x3 case is the one
reported, and dividing by the multiple removed is what reproduces it.

`tools/ammo_probe.tscn` covers all of it, 13/13. Two of its checks failed on
the first run and **the test was wrong, not the code** -- they assumed
equipping a bandolier left the player carrying a full pool, which is exactly
the free refill this pass removed; the fix was an explicit
`refill_second_charges()` in the setup.

**Brigandine is now near-certainly not a real item.** Beyond the wiki naming
it only inside an image filename attached to Durable Jerkin, the wiki's own
Body line-up image shows ELEVEN items and none of them is a Brigandine. Left
as a bare placeholder rather than deleted, pending a word from the user.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `air_jump_probe` 12/12,
`pickup_equip_probe` 26/26, `ammo_probe` 13/13, and the 180-frame smoke runs
with zero errors.

### The tooltip only ever printed three base stats

USER-REPORTED with a capture of an equipped Berserker whose SELECTED panel
read "Slot: Body / Armor: -20 / Usable by: Wildfire" and stopped -- the +40%
Damage it carries at stock was simply absent, and the same for the Frenzied
Berserker's Damage, Crit Chance and Crit Damage.

`ItemData.tooltip_rows()` printed `armor`, `movement_speed` and `jump_height`
and NO other defensive/utility stat, so six fields could never reach a
tooltip: `damage_bonus`, `critical_chance`, `critical_damage`, `air_jumps`,
`ammo` and the new `ammo_multiplier`. That hid the Bandoliers' multiplier and
the Empyreals' air jump too -- an Empyreals' tooltip was "Slot: Mobility" and
nothing else, which is why this went unnoticed through the Mobility pass.

All six now print, in the wiki's own order (Armor first, the crit pair last --
Frenzied reads Armor / Damage / Base Crit Chance / Base Crit Damage, Jerkin
reads Armor / Movement Speed; nothing observed carries both Damage and
Movement, so their relative order is INFERRED).

**They also joined `INLINE_PROPERTIES`**, so a modifier touching one folds
into that stat's row at its new TOTAL rather than appending a second line.
That is what the wiki describes -- "+10% Damage (+50% Total)", "+5 Armor (Net
Value -15)" -- and it now reproduces those figures exactly: a fully rolled
Berserker reads Armor -15 / Damage +50%, and a Frenzied one -10 / +100%.
Before this they had no row to fold into, which is the only reason they
appended.

Percentages go through a new `_signed_percent()` rather than an integer
format: Trackers' base Crit Chance is 0.5%, which `%d` rounds up to a
wrong-looking "+1%".

**One thing that looked like a bug and was not**: a first check of a modified
Berserker showed Armor -15 but Damage stuck at +40%. The modifier SPEC KEY is
`damage_bonus`; "damage" is only an alias, resolved by `modifier_key()` on the
chat path. `create_item()` takes raw keys, so `{"damage": 1}` silently matched
nothing. The probe was wrong, not the data.

**Next**: the same audit for MOBILITY (11 records), which has had no such
pass. The exporter already takes `--slot=mobility`. Worth doing now that the
tooltip actually shows air jumps -- the Empyreals fix earlier in this session
was verified through `_air_jumps_remaining` precisely because the tooltip
showed nothing.

## Twenty-eighth pass, 2026-08-19 — one interactable lit at a time

USER-REQUIRED: "for interacts, only one should show at a time, whatever is on
top."

Every `Interactable` decided its own hover state in `_process()` (`_hovered =
enabled and player_is_near()`), so ANY number within reach lit their green box
together -- while `[A]` could still only ever act on one of them, because
`Player.nearest_interactable()` picked a single winner by distance. The box
and the prompt could therefore disagree about what the key would do, which is
worse than the duplication itself.

`Interactable.active_target(tree)` is now the ONE authority. It picks among
the in-range candidates and drives the hover box, the `[A] <label>` prompt and
the key alike -- `Player.nearest_interactable()` is a one-line delegate to it
now, so a disagreement is no longer expressible.

**The tie-break is draw order**, per "whatever is on top": higher `z_index`
first, then the later sibling, which is Godot's own painting order. It
deliberately no longer picks the NEAREST. `_draws_over()` falls back to
`z_index` alone when two candidates have different parents, since sibling
index means nothing across parents -- in practice they never do, Room spawns
the chests and the travel points alike as its own children.

`Player.nearest_interactable()` keeps its now-inaccurate name on purpose: every
caller and several `travel_verify` checks use it, and the thing callers
actually want from it ("the one [A] would act on") is unchanged.

**Recomputed at most once per frame**, cached on a static keyed to
`Engine.get_process_frames()`. The choosing pass calls `player_is_near()` on
every candidate and that fires a raycast, so letting each of Eschaton's 47
placeholders run its own pass would have been quadratic. This is actually
CHEAPER than before, which ran one pass per node plus another for the UI's
prompt poll.

**The probe caught a serious self-inflicted bug.** The edit that added
`active_target()` also silently deleted `Interactable._ready()` -- the one
line that puts every interactable into the `interactables` group. Nothing lit
up at all, no chest or travel point would have worked anywhere in the game,
and `travel_verify` and `chest_verify` both still passed because they exercise
interactables the Room spawns through paths that had already registered.
`tools/interactable_focus_probe.tscn` is what found it, by asserting the group
was populated on the way to asserting the focus rule.

That probe is 16/16 and checks both halves separately -- that exactly one is
lit, AND that it is the same node `[A]` would act on -- plus the z-order
follows a changed `z_index`, the equal-z sibling fallback, that a `disabled`
candidate never wins and does not deny the others, and that nothing lights up
out of range.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `air_jump_probe` 12/12,
`pickup_equip_probe` 26/26, `ammo_probe` 13/13,
`interactable_focus_probe` 16/16, and the 180-frame smoke runs with zero
errors.

**Not changed, and worth a decision**: `GroundItem` has the same shape of
problem. Two loose items overlapping each draw their own hover box AND their
own SELECTED/EQUIPPED tooltip panels, while `Player._try_pickup_or_drop()`
takes only the FIRST one it finds in the group. It is a separate system (an
Area2D pickup radius, not Interactable's reach test), so it was left alone
rather than folded in unasked.

## Twenty-ninth pass, 2026-08-19 — music and sound muting

USER-REQUIRED from two reference captures whose bottom-left log reads
"Music un-muted" / "Music muted" in one and "Sound muted" / "Sound un-muted"
in the other. The message text is EXACT, hyphen included, and the lines are
drawn WHITE rather than the orange `ChatUI.SYSTEM_COLOR` -- in the capture
"Music un-muted" sits directly above an orange "<name> has opened a portal to
the Elite Underground Base", so the two colours are distinguishable there.

The two channels are INDEPENDENT, which is why they are two toggles:

- **Music** is SILENCED, not stopped -- `_apply_music_volume()` drops the
  player to -80 dB. The track keeps running underneath, so unmuting resumes
  where it got to instead of restarting, and a room change while muted still
  swaps the track (`play_music()` routes through the same helper, so a track
  started while muted comes up silent rather than at full volume).
- **Sound** refuses new one-shots outright in `_play_path()`, which both
  `play()` and `play_loot()` already share. There is nothing to resume, and a
  queue of effects all firing on unmute would be worse than silence.

`main.gd` gained `toggle_music_mute()` / `toggle_sound_mute()`, public and
separate from the key handling so a settings menu could call the same thing --
and so they can be checked without driving synthetic input through a scene.
Each returns the line it logged. `_unhandled_input()` calls them and is
suppressed while `PlayerStats.chat_open`, or typing the letter would toggle
instead of type. Handled at the root rather than in `Player` deliberately:
muting is not a world action and has to work with the inventory or character
sheet open, which `Player._physics_process()` bails out of.

**The keys are M for music and N for sound, USER-CONFIRMED.** They went in as
a guess -- the captures show the toggles only by their chat lines and never
show which key was pressed -- and the user confirmed both immediately after
("m to toggle music and n to toggle sfx"), so no change was needed. Recorded
here so the next pass does not re-open them as unverified.

`tools/mute_probe.tscn`, 29/29, covers both channels, their independence, the
volume rule, the four exact strings, that each reaches the chat log, and that
neither key collides with an existing binding.

**Two traps worth recording, both of which cost stalled runs:**

1. **A GDScript parse error leaves Godot idling forever with no output and no
   root node** -- the same failure mode the `const X = null` trap caused
   earlier this session. Here it was `var before := _chat._messages.size()`:
   `_messages` is untyped, so `:=` cannot infer, and the WHOLE SCRIPT fails to
   load. Four separate debugging rounds went into "why does this hang" --
   restructuring the probe, dropping `await`s, removing `play_music()` -- when
   the answer was visible the moment stderr was read on its own. **Read stderr
   before rewriting anything** when a probe produces no output at all.
2. **Godot block-buffers stdout through a pipe**, so a run that hangs shows
   NOTHING, including checks that already printed. That is what made the parse
   error look like a hang in the middle of the work rather than a failure to
   start. `2>&1 >/dev/null` to see stderr alone is the quick discriminator.

Also: `main.tscn` instantiated inside a probe DOES hang headlessly (it brings
up the Room, the whole Eschaton decor layer and the loading screen), which is
why this probe builds `main.gd` over a bare Node with just a ChatUI under it.
That part of the restructuring was worth keeping.

**One flagged clash was a false alarm.** The probe reported
`toggle_music_mute` colliding with Godot's built-in `ui_focus_mode`. That
action is bound to **Cmd+M** (modifier mask 1 << 28), not plain M; the
detector was ignoring modifiers. Godot's own action matching compares them, so
Cmd+M never fires the bare-M action. The check is modifier-aware now.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `air_jump_probe` 12/12,
`pickup_equip_probe` 26/26, `ammo_probe` 13/13,
`interactable_focus_probe` 16/16, `mute_probe` 29/29, and the 180-frame smoke
runs with zero errors.

## Thirtieth pass, 2026-08-19 — chat focus, [R], and the map marker

Five USER-REQUIRED changes, four of them about what may happen while the chat
input has focus.

1. **The map opened while typing the letter O.** `MapOverlay._process()` reads
   `Input.is_key_pressed(KEY_O)` RAW, not through an action, which is why the
   `PlayerStats.chat_open` guards `InventoryUI`, `CharacterUI` and `Player`
   already carry never covered it. Now gated on `chat_open` like the rest.
   Worth remembering as a class of bug: a raw `is_key_pressed` cannot be found
   by grepping for the actions everything else is guarded by.

2. **[R] no longer teleports to spawn.** USER-REPORTED as unwanted. The key is
   unbound and `Player._physics_process()` no longer reads the action. The
   `reset_room` ACTION stays declared (with no key) because a dozen tools bind
   it in their own input maps -- removing it would leave those registrations
   dangling. **The fall-out-of-the-world respawn is kept**: that is a safety
   net rather than a control, and nothing in the report was about it.

3. **The caret now follows the editing column.** It was drawn at
   `CHAT_X + text_width`, i.e. always after the last character, so the arrow
   keys moved the real `LineEdit` caret while the visible bar stayed put and
   there was no way to see where a letter would land. It now measures the
   substring BEFORE `caret_column`. Arrow movement fires no `text_changed`, so
   `_process()` also restarts the blink phase when the column changes --
   without that the bar can be mid-blink exactly while it is being looked for.

4. **Clicking off the input releases it and KEEPS the draft.** A click outside
   `_input_rect()` while open closes the chat without clearing; nothing clears
   on close, so re-opening with Enter brings the draft straight back. A click
   INSIDE the strip is left alone -- that is where the caret is placed, and
   treating it as "off" would make the box impossible to aim at. **Escape
   still CLEARS**, which is the deliberate difference: cancel versus step
   away. That split is a judgement call, not something the report specified.

5. **The map draws the player's own hitbox.** USER-REQUIRED. It is the REAL
   collision box, not a dot: `Player.current_size()` is new and returns the
   live standing 16x36 or crouching 16x24, and the node's origin is its FEET
   so the box runs up from there. Yellow, because that is what the real map
   view uses for a character -- the same markers `MAP_SCALE` was measured from
   (6.5 x 15 px), so ours coming out 6.6 x 14.8 at that scale is a direct
   cross-check of the whole scale chain. Outlined as well as filled, since a
   flat fill that small reads as a smudge over the platforms, and drawn LAST
   so nothing hides it.

`tools/chat_focus_probe.tscn` covers all five, 17/17.

**One probe failure was the probe's own environment**, worth noting because it
will recur: `InputMap.has_action("reset_room")` came back false, because the
probe never instantiated `main.gd` and `_enter_tree()` is what registers the
whole input map. Attaching `main.gd` to a bare node fixes it -- the same trick
`mute_probe` already uses. A probe that checks InputMap without doing that is
measuring an empty environment, not the shipped bindings.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `air_jump_probe` 12/12,
`pickup_equip_probe` 26/26, `ammo_probe` 13/13,
`interactable_focus_probe` 16/16, `mute_probe` 29/29,
`chat_focus_probe` 17/17, and the 180-frame smoke runs with zero errors.

### The map is LIVE while held

USER-REQUIRED immediately after: "currently the map updates everytime I press
o but I want it to be live so I can have map open and see what's going on."
`_process()` redrew only on the frame the key went DOWN (`if want:`), so the
player's own marker -- added in the same pass above -- froze wherever it was
when the map opened, which made it useless for watching yourself move. The
redraw is unconditional while `_open` now. Cheap: ~120 `draw_rect` calls for
Eschaton's platforms, placeholders and shell, and only while the key is held.

`tools/map_live_probe.tscn`, 10/10, also covers the marker tracking the player
horizontally and vertically, and crouching shortening the box without moving
its feet or changing its width.

**One check in it is deliberately a SOURCE assertion, and the reason matters.**
The behavioural loop queues the redraws itself, standing in for `_process`,
which cannot run in a headless probe because it reads a key that is never
held -- so on its own that loop only proves the panel draws when asked, not
that `_process` asks every frame. The actual requirement (unconditional while
open, not tied to the opening frame) is asserted against the source, with the
old `if want:` form asserted absent. Worth keeping in mind for anything else
gated on a raw key read: the behaviour is not reachable headlessly.

The probe builds MapOverlay over STUB room and player scripts
(`tools/map_live_probe_room.gd`, `..._player.gd`) rather than `main.tscn`,
which hangs headlessly -- MapOverlay only ever asks the room for its bounds
and four rect lists, and the player for its position and `current_size()`.

## Thirty-first pass, 2026-08-19 — a Blast no longer turns the caster

USER-REPORTED: "When running in one direction, I should be able to blast in
the other to gain some speed, without the player suddenly start facing in the
other direction."

Running right and firing Shift+Left spun the character round to face left.
`_update_facing()` reads `_get_horizontal_axis()`, and that returns
`_last_horizontal_input` when both arrows overlap -- so the Left press made to
FIRE the cast was read as a turn.

The reversal itself is deliberate and stays: `_update_horizontal_input_priority()`
documents newest-press-wins precisely so a player can "hold one direction,
press the other with Shift, reverse movement, and fire that way on the same
physics tick". Only the FACING was wrong.

`_horizontal_blast_side` is the horizontal twin of the existing
`_down_press_is_blast` -- an arrow pressed under Shift belongs to the CAST, not
to running, exactly as a Down pressed under Shift belongs to the Blast rather
than to crouch. `_update_facing()` now goes through a new `_facing_axis()`
that excludes it. **`_get_horizontal_axis()` is untouched**, so movement, the
reversal and the recoil that produces the speed are all unchanged.

With Right held and Shift+Left fired, Left drops out and the still-held Right
keeps the character facing right. Cast from a standstill, both drop out and
facing falls through to the velocity rule, which the control lock already
freezes -- so a cast never turns the caster either way. The flag clears on the
same conditions the Down one does, key-up or Shift-up, so releasing Shift
while still holding the arrow hands it straight back to running and the
character turns then.

`tools/blast_facing_probe.tscn`, 12/12, drives the real controller and checks
BOTH halves -- that the facing holds through the cast tick AND the whole
462 ms lock, and that the recoil still pushes the caster faster in the
direction of travel. A fix that froze the facing by killing the reversal would
pass a facing-only test and quietly ruin the manoeuvre, which is why the speed
gain is asserted alongside. It also covers the mirror case, that an ordinary
turn (no Shift) still turns, and that releasing Shift hands the held arrow
back to running.

`blast_lock_trace` is unaffected, 6/6 -- case D is running-right-cast-left,
this exact manoeuvre, and still slides its 22 ticks.

### Left and Right now CANCEL

USER-REPORTED as the reference behaviour and then USER-CONFIRMED as a change
to make: "if u are holding left key to run left and start pressing right key
too, the player will just not move." This build did the opposite --
`_get_horizontal_axis()` returned the newest press, so the opposite arrow
reversed you at full speed. Both held now returns 0.0 and the player stops.

`_facing_axis()` cancels the same way, so a player who is not moving does not
spin on the spot either -- facing falls through to the velocity rule and
velocity is zero, so it simply holds.

**It costs the Shift+opposite-direction blast nothing**, which is what the old
newest-press-wins rule existed to protect. The cast takes its direction from
`_get_just_pressed_blast_direction()`, which watches press EDGES rather than
this axis, and `_apply_horizontal_motion()` returns early for the whole
control lock while the recoil owns `velocity.x`. Only what happens AFTER the
lock with both keys still down changes, and standing still there is the point.
`blast_gate_trace` confirms it: all six cases still lift 11.01 px and carry
64.19 px over 22 ticks, unchanged. Its "vx sampled" diagnostic column now
reads 0.00 where it used to read a reversal speed, which is the cancel showing
up in exactly the place it should.

`_last_horizontal_input` and `_update_horizontal_input_priority()` were used
ONLY for the both-held case in those two functions, so they are dead now and
are deleted rather than left to look load-bearing.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `air_jump_probe` 12/12,
`pickup_equip_probe` 26/26, `ammo_probe` 13/13,
`interactable_focus_probe` 16/16, `mute_probe` 29/29,
`chat_focus_probe` 17/17, `map_live_probe` 10/10,
`blast_facing_probe` 12/12, `blast_gate_trace` and `blast_lock_trace` 6/6,
and the 180-frame smoke runs with zero errors.

## Thirty-second pass, 2026-08-19 — Eschaton's floor and its Home doorway

USER-REQUESTED, deliberately small: "let's start small by adding the floor.
it's the same as in the home, but it's just one big line, easy. Next the home
portal. Also ez. just these two."

1. **The floor.** `Room._draw_eschaton_floor()` runs the Home's OWN wall tile
   (`home` sprite 221) across the full map width through the existing
   `_draw_wall()` -- the same art and the same tiler, not a second tileset or
   a flat fill, which is what "the same as in the home" asks for.

   Drawn as a `WALL_TILE`-tall band on top of the shell floor rather than over
   its whole 40 px body: only the top 8 px of `Rect2(0, 1990, 2508, 40)` is
   inside `ESCHATON_BOUNDS` and therefore ever on screen, and a 40 px-thick
   run would stretch the tile's banding rather than repeat it. The band keeps
   the art square and the camera clips the overhang. The two side walls in
   `ESCHATON_SHELL_RECTS` are skipped -- they are off-screen boundaries, not
   ground.

2. **The Home doorway**, `lobby.homeentrance`, 48.0 x 96.0 logical with its
   origin at the bottom, so it stands on the floor.

   Placed on `ESCHATON_POD`, the interactable Room already spawns with the
   "Enter Home" prompt, rather than on a transcribed placeholder -- that keeps
   the door and the thing you actually press [A] on from drifting apart, and
   the pod's position is already measured and USER-CORRECTED twice (it was at
   x 1650, then one box too high). The art is TALLER than the pod's 51 x 58
   hover box, the same way the portals' glow overruns theirs; it is drawn at
   its authored size rather than squeezed into a footprint measured off
   something else.

   **The blinking light came free.** USER-REPORTED alongside: "there's a
   blinking light for the home portal." That is the clip's own animation, 45
   frames over 2970 ms, so it only needed the sprite to LOOP rather than being
   frozen at frame 0 like a static prop. Nothing was added for it.

`EschatonDecor.build()` takes the pod position as a third argument, keeping
the no-cycle rule the class header already explains, and `report()` now names
the entrance so a silent failure to place it is visible: "72 platforms, 35
portals, home entrance yes, 12 placeholders left undrawn".

### The hover box was still the old blockout cell

USER-REPORTED right after ("looks weird"): the green outline covered only the
bottom half of the doorway and sat 2 px off centre. `ESCHATON_POD_RECT` was
51 x 58 -- the placeholder cell it was sized to back when the pod had no art
at all -- against the doorway's authored 48 x 96.

`Interactable`'s own rule is that the outline lands "exactly on the art's
authored bounds", so once a piece HAS art the art sizes the box.
`ESCHATON_POD_RECT` is now `Rect2(-24.0, -95.5, 48.0, 96.0)`, read off
`lobby.homeentrance`. **`reach` is separate and untouched**, so how close you
have to stand to trigger it is unchanged -- only the drawn box moved.

This is the SECOND time this exact correction has been needed:
`HOME_TUNNEL_RECT` directly above it carries the same note, for the same
reason, USER-REPORTED the same way -- its box came from `INTERACTABLE_RECTS`
and hung well past the glass tube. **Any future interactable that gains art
should have its `hover_rect` re-measured off that art at the same time**,
rather than keeping the blockout cell that stood in for it.

### The ledge through the doorway: the DOOR draws in front

A transcribed platform (x 897..1072, y 1918..1933) runs straight through the
doorway, which spans y 1894..1990 -- a 175-wide ledge crossing the opening
72 px above the floor line. At z 2 it sliced the door in half.

USER-DIRECTED: "measure it by the pod texture." Three things were measured
before choosing, and two of them ruled out moving anything:

1. **The pod's position is USER-PLACED**, and specifically against this: its
   own comment reads "the LOWER blue box on the floor beside the stairs -- the
   box at x 894..945, y 1932..1998, NOT the platform above it". The platform
   above it is exactly the one in the way.
2. **There is no nearby spot to nudge it to.** Scanning the ground line for
   somewhere a 48 x 96 door clears every platform, the nearest is x 756 --
   **164 px** from the pod. Not a nudge; a relocation.
3. **The map's blue box for this pod is 51 x 66**, and the doorway art is
   48 x 96. The art is 30 px taller than the cell that stood in for it, which
   is what puts its head into the platform's height band at all.

So the geometry is left exactly as measured and the ART is drawn whole over
it: `HOME_ENTRANCE_Z = 4`, above the platforms' 3. The texture keeps its
authored size and its measured place, the walkway now terminates at the door
instead of cutting through it, and the result matches the reference zoom --
dark archway, teal frame, the red gem at the top.

**Still worth resolving properly one day**: the reference shows the doorway
standing clear with open sky above, so either that platform's transcription or
the pod's cell is still off by something real. Drawing in front hides the
symptom; it does not reconcile the two. Note also that `surface_y_at()` will
NOT find that platform from the pod's y (its `from_y - 48.0` floor line is
1942, and the platform sits at 1918), so travelling in from Home lands the
player on the safety floor UNDER the walkway rather than on it.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23,
`blast_facing_probe` 17/17, `map_live_probe` 10/10,
`chat_focus_probe` 17/17, `mute_probe` 29/29,
`interactable_focus_probe` 16/16, and the 180-frame smoke runs with zero
errors.

## Thirty-third pass, 2026-08-19 — the Jerkins were wearing the wrong art

USER-REPORTED: "you need to put in textures for ALL of the body equips we put
in." All twelve Body records already HAD art wired, so the complaint was that
some of it was WRONG -- the same class of bug as the twelfth pass's
Soidal/Jansky swap, found the same way: render this project's own icons and
lay them beside the wiki's own line-up.

**The five Jerkins were on `loot-armor1..5`, which is the ARMOR STAT BOOST
icon** -- a shield over a roman numeral I..V, exactly the shape
`loot-damage1..5`, `loot-critchance1..5`, `loot-maxhealth1..5`,
`loot-mspeed1..5` and `loot-jheight1..5` all share. Not wearable armour at
all; rendered side by side it is plainly a pickup badge, not a chest piece.

The real Wildfire body art is the **`wfbody` family**, which parallels
`loot-wfboot1..5` already used for Wildfire's own boots (Talons). It ships
only tiers 3-5, and the bottom two are named separately. Matching the wiki's
own row order -- USER-STATED as jerkin / durable / augmented / reinforced /
resilient -- the five are:

| tier | clip | was |
|---|---|---|
| Jerkin | `loot-scoutarmor` | `loot-armor1` |
| Durable Jerkin | `loot-brigandine` | `loot-armor2` |
| Augmented Jerkin | `loot-wfbody3` | `loot-armor3` |
| Reinforced Jerkin | `loot-wfbody4` | `loot-armor4` |
| Resilient Jerkin | `loot-wfbody5` | `loot-armor5` |

Verified by re-rendering all twelve Body icons in the wiki's row order and
comparing colour for colour: teal/orange, purple spiky, teal/green,
orange/gold, gold/purple. The Hyrsts, Berserkers and Bandoliers were already
correct and are untouched.

**This settles "Brigandine".** The sixteenth pass could only find the name
inside an image filename attached to the Durable Jerkin entry and reasoned it
was "more likely a mislabelled asset than a real record"; the thirty-second
pass added that the wiki's Body image shows eleven items and none is a
Brigandine. It is now confirmed outright: **`loot-brigandine` IS Durable
Jerkin's artwork**, which is exactly why the wiki's file is called that. The
inert placeholder record stays only so a saved inventory naming it cannot
crash lookup.

Also established while looking, and worth recording for the next art pass:
the Wildfire shell clip `base.soldier` carries **31 character maps** --
the weapon skins (arblast, shotgun, srepeater, repeater2-5, ...), a set of
cosmetic hats (bandana2, beret1, helmet1, visor1, xmas, ...), `empty`, and
**`berserker` with 466 sprite remaps**, which is a full-body reskin. So the
shell CAN wear armour, but only the Berserker has a map for it, and
`ShellAnimator._sync_loadout()` currently drives `variant_name` from the MAIN
weapon alone. Making a Body item change the worn silhouette is a separate,
larger piece of work than this pass.

`tools/slot_audit_export.tscn --slot=body` regenerates the icons, so the same
comparison can be redone in one command for Mobility or any other slot.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `chest_verify` 31/31, `travel_verify` 48/48,
and the 150-frame smoke runs with zero errors. Every Body record resolves real
art -- checked directly, not assumed.

## Thirty-fourth pass, 2026-08-20 — movement/jump re-fitted, and the video
## "decode bug" was a filename all along

USER-REPORTED: "the movement speed and jump height is correct for the base
movement, but too high for mk6", with two captures at USER-STATED stats --
31 movement / 32 jump, and 42 movement / 45 jump (a different shell).

### First, the thing that wasted three passes

**There was never a video-decode problem on this Mac.** macOS names screen
recordings with **U+202F NARROW NO-BREAK SPACE** (`e2 80 af`) before "PM", not
an ordinary space. Every exact-quoted path in this project's history typed a
normal space and therefore addressed a file that does not exist -- so `cp`,
`cat`, `stat`, `mdls` and AVFoundation all failed, while `ls -la <dir>` listed
the file happily. That is the whole of the "flickering filesystem", the
"wedged mediaserverd", the "iCloud dataless placeholder" theory, and the
`.mov`-versus-`.mp4` theory. A Mac reboot was requested over it. The single
time a capture ever "worked" was the single time a GLOB was used.

Address captures with a glob and copy to an ASCII name first. See
`docs/START_NEW_CONVERSATION_PROMPT.md`, which now leads with this.

### The measurement

Both clips are the Home hub with a STATIC camera, so the player is the only
large mover and frame-differencing finds them:
`scratchpad/track.swift` emits a per-frame centroid of changed pixels
(timestamps from the sample table, never an averaged fps).

**Scale came from each clip's own gravity**, which is the method's self-check:
fitting every jump arc to a parabola gives 1718.0 and 1710.1 video px/s^2 --
agreeing to 0.5%, and landing on this project's established 655-660 logical
px/s^2. That yields 2.623 and 2.611 video px per logical px.

**MOVEMENT is AFFINE in the stat, not proportional.**

| stat | measured | old build |
|---|---|---|
| 22 (base, known-good) | 139.92 | 139.92 |
| 31 | 158.1 | 197.2 |
| 42 | 176.9 | 267.1 |

`v = 99.92 + 1.8439 * stat` logical px/s. The strongest evidence that the FORM
is right rather than merely fitted: a fit through the two MEASURED points
alone predicts the untouched base at 142.7 against its known 139.92, a 2%
independent check. At Mk VI's stat 47 this is 186.6 px/s where the old
proportional model gave 298.9 -- exactly the reported runaway.

**JUMP: launch is affine too**, `v0 = 230.33 + 2.3615 * stat`. Measured 305.9
px/s at stat 32 and 336.6 at stat 45, from parabola fits (~50 samples, rms
1.7-8 px) rather than reading an apex a ceiling could clip. DECOMPILED
corroboration of the shape: `PlayerCharacter::jump` sets
`yVel_ = max(jumpSpeed_.base_ + bonus_, 0) * -0x100`, linear in the INTERNAL
stat. Displayed and internal differ because the panel runs
`characterUtil::statLevel()` against a per-level table in `charDesc_` --
DATA the decompiled logic does not carry, the same wall as the Soidal jitter
magnitude -- which is why the displayed-stat relationship has to be measured
and comes out with an offset.

This replaced `launch = 333.96 * sqrt(stat / 22)`, a deliberate earlier choice
to make the APEX linear in the stat. The client makes the LAUNCH linear, and
the measurements agree.

### The base jump moved, and that is the one thing to re-check

The old model's "MEASURED base: stat 22 -> 333.96 px/s -> ~87 px apex" does
not fit the new curve: run 87 px back through it and it corresponds to jump
stat **~45**, which is almost exactly the second capture's stat 45 (86.5 px).
The old calibration capture was near-certainly not at base, and mislabelling
it as stat 22 is what made every higher stat compound away. Base apex is now
62.8 px, was 87.3.

Movement had no such problem -- its own fit reproduces base to 0.4% -- which
is exactly why the user found base movement right and Mk VI wrong.
**USER-FLAGGED base as correct, so a deliberate stat-22 capture is the check
that would settle it.**

### Fallout, all of it bookkeeping rather than loosened checks

- `bomb_jump_probe`'s `PLAIN_JUMP` was 87.3, documented as "this project's own
  jump, for scale" -- not a reference measurement. Now 62.8.
- `air_jump_probe` tested `velocity.y < -280.0`, calibrated to the old 333.96
  launch. Base launch is 282.28 now, so it read 6/12 on a correct build. It
  derives the threshold from the player's own constants now and cannot go
  stale again.
- The bomb jump's own reference case still passes but drifted from 70.16 px to
  68.44 against a MEASURED reference band of 70.5-74.5 -- inside the probe's
  +/-6 tolerance, but at its edge. `blast_vertical_recoil_speed` was fitted
  on top of the old jump model and may want a small re-fit; NOT touched here,
  because retuning a measured constant to flatter a changed one is how the
  jump got wrong in the first place.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `air_jump_probe` 12/12,
`pickup_equip_probe` 26/26, `ammo_probe` 13/13,
`interactable_focus_probe` 16/16, `mute_probe` 29/29,
`chat_focus_probe` 17/17, `map_live_probe` 10/10,
`blast_facing_probe` 17/17, `edge_drop_probe` 9/9,
`bomb_jump_probe` 4/4, `blast_gate_trace` 6/6, and the smoke run is clean.

`tools/movement_curve_probe.tscn` prints the stat -> px table straight from
the controller and is the tool to re-run after any change here.

## Thirty-fifth pass, 2026-08-20 -- ground items get the one-at-a-time rule

USER-REQUIRED: "for ground items same one at a time." The twenty-eighth pass
gave `Interactable` a single-focus rule and explicitly left `GroundItem` alone
as a separate system; this closes that.

Two overlapping drops used to light BOTH hover boxes and stack BOTH
SELECTED/EQUIPPED tooltip pairs on top of each other, while
`Player._try_pickup_or_drop()` took whichever came first out of the group --
so the panels could advertise one item and [A] take another.

`GroundItem.active_target(tree)` is the single authority now, cached per frame
on `Engine.get_process_frames()` exactly like Interactable's. It drives the
hover box, the tooltip pair and the [A] key alike, so a disagreement is no
longer expressible. The tie-break is the SAME "whatever draws on top" rule,
and it **calls `Interactable._draws_over()` rather than copying it** -- the
seventeenth pass's lesson was that a second copy of a shared rule is how one
of them stops getting fixed.

Note the two systems still choose their CANDIDATES differently, which is
correct: an Interactable uses a reach test plus a grounded raycast, a
GroundItem uses its own Area2D pickup radius. Only the "which of these wins"
rule is shared.

`tools/ground_focus_probe.tscn`, 12/12: exactly one shown with three drops
piled up, the z-order tie-break, focus following a changed `z_index`, stepping
off the top drop handing focus down rather than blanking everything, an
item-less drop being skipped, nothing shown when standing over none, and --
asserted against the source, since it is the half that matters -- that the [A]
handler goes through `active_target()` and no longer scans the group for the
first hit.

All suites green: `bpb_verify` 75/75, `items_verify` 233/233,
`chat_commands_verify` 45/45, `soidal_verify` 16/16, `chest_verify` 31/31,
`travel_verify` 48/48, `audio_verify` 23/23, `pickup_equip_probe` 26/26,
`ground_focus_probe` 12/12, `interactable_focus_probe` 16/16,
`ammo_probe` 13/13, `air_jump_probe` 12/12, `blast_facing_probe` 17/17,
`mute_probe` 29/29, `chat_focus_probe` 17/17, `map_live_probe` 10/10, and the
smoke run is clean.

## Untouched, as required

Movement, crouch, and the rest of Blast physics are unchanged: feet origin,
16×36 / 16×24 boxes, crouch landing tick, Shift-then-arrow ordering, two
stationary 20×20 Blast components at 500 ms, one air Blast, the vertical recoil
(casting DOWN launches the caster up at 285 px/s, now measured at
288.6 ± 5.0), and the 11.00 px horizontal lift itself. The fourth pass below
removed the lift's *activation gate* and re-measured the horizontal recoil; the
eighth confirmed the control lock at its authored 462 ms and made a vertical cast
zero `velocity.x`. The lift's magnitude and arc are untouched. The Blast's damage window is
still exactly the item's Lifetime; only the *art* now survives to the end of its
528 ms clip instead of being cut at 500 ms.

## Still evidence-limited

- Shotgun's 5° adjacent spread and 400 ms repeat time remain video inferences.
- Blast cooldown and the horizontal recoil magnitude remain video fits. The
  462 ms control lock is now MEASURED at 28 ticks on four casts.
- The DOWN throw's grenade dropping through one-way floors is MEASURED for the
  platform the thrower stands on; that it keeps ignoring them for the rest of its
  flight is INFERRED.
- **The Frag's DOWN throw speed is contested.** 304.5 px/s from the debug
  capture, 255 px/s from `clip_1,786,807,614,723.mp4`, both long-baseline. Almost
  certainly two different Frag tiers. The angle is taken from the newer clip and
  the speed left at 305; expect this to become an item field.
- The three generic airborne locomotion pose assignments remain visual reads.
- The Blast poses each carry five authored emit slots; which subset a 3- or
  5-component Blast variant uses is unverified. The starter pair's 32 px
  separation matches the middle two, and the footage.

## Next task

The stock and modified Soidal are now implemented: the exact `srepeater` action,
`srepeater` projectile clips, `loot-srepeater` item art, sinusoidal paired-shot
movement, and `bulletx` explosive impact all come from the shipped BPBs (see the
twelfth pass above — this stem was `srepeater2` until the art swap was found and
fixed). Numeric
tooltip changes and appended qualitative modifiers are green, matching the
reference. No known open gameplay defects. Trace the external
`ItemDescription` / `ItemObjDescription` loading path and its protobuf fields,
then make the item behavior factories consume those records. After that,
reconstruct combat ownership.

The Frag down-throw speed conflict is the one thing left open here, and the
`ItemDescription` work above is what will settle it: if the two clips are two
Frag tiers, the launch parameters belong on the item, not on the controller.
