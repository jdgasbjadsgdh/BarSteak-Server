# BarSteak continuation prompt — Godot 4.7

Read [project context](../../PROJECT_CONTEXT.md) for client compatibility and source references.

**Latest original-client continuation (2026-11-08):** Read
[NATIVE_CLIENT_CONTINUATION_PROMPT_2026-11-08.md](NATIVE_CLIENT_CONTINUATION_PROMPT_2026-11-08.md)
first for the current goal, all reported/discovered bugs, completed work,
verification limits and prioritized TODOs. The native rendering work is
unfinished; older passing export checks do not establish correct pixels.
The current checkout is under `~/Documents/`, not the older Downloads path below.

Paste this whole file into a new conversation, along with the project folder.

---

## The job

I'm rebuilding the action-platformer MMO **StarBreak** (Crunchy Games, 2016) in
Godot 4.7. I own the game; its art, sound and music were taken from my own
installation and ship inside the project, and the game reads them from there,
never from an installed copy of StarBreak.

- Project root: `~/Downloads/starbreak_movement_blast_inventory_ground_lift_parser_fix_godot_4_7`
- Godot 4.7: `/Applications/Godot.app/Contents/MacOS/Godot`
- The texture data ships inside the repo at `assets/texture` and `BpbLibrary`
  finds it there on its own. `--sb-texture-dir=<path>` still overrides it in an
  editor run and is no longer needed on every run. It used to be: the search list
  held nothing but Windows drive letters, so the move to macOS left every lookup
  empty and everything drew as a placeholder. An exported build ignores the
  switch and starts with the sets packed into it (`BpbLibrary.BUNDLED_SETS`,
  packed by `addons/bundled_textures`), never a StarBreak installed on the
  player's machine. Falling back to an installed copy is how a shared Windows
  build once showed other players their own StarBreak's art.
- **Player Aura (October 4):** Esc → Graphics has a saved checkbox to hide
  the player aura immediately across all combat shells. Default is on; Graphics
  Reset to Defaults restores it. Existing saves keep the original visible aura.
- **Texture swapping (October 4):** Graphics has **Swap Texture** and
  **Reset Textures** directly below it. The picker accepts one or more complete PNG
  sheets at once, matched by their original filenames and dimensions (for example
  `hulk.m0.1.png`). Explicit player replacements are saved in
  `user://texture_overrides`, including browser storage in Web exports. Reset
  restores the bundled originals. BPB descriptors stay bundled and texture
  updates preserve cached objects, animation timing and combat geometry. Batch
  selections validate completely before saving, roll back save failures and
  redraw/sync once. Replacement art must keep the bundled sprite positions.
  Windows users reported scrambled sprites after a swap; this remains awaiting
  a failing PNG. The existing Desktop Windows EXE's 29 raw atlas/descriptor
  files match the project; Windows runtime was not reproduced on this Mac.
- Reference clips were on the old Windows machine at `C:/Users/godma/Desktop/things/`;
  ask me where they are now if you need one. Captures I have already supplied and
  that live in the repo: `docs/eschaton_map.png` (the in-game map view),
  `docs/eschaton_hitboxes.png` (a debug-hitbox capture of the middle of
  Eschaton), and `docs/hive_map.png` (my own map of the Hive boss room, drawn
  over a debug-hitbox capture of it -- SUPERSEDED for scale, see below, but
  still the only picture of that room with the collision drawn on it).
  Also `docs/hive_room_plate.png`, which is DERIVED rather than supplied: a
  2880 x 1080 picture of the whole Hive room built out of `Wildfire Hive
  solo.mp4` by median-stacking the frames at each of the camera's two clamps
  and joining them. It is what `tools/mapkit/emit_hive.py` transcribes now.
  The EGY work has four preserved references: `docs/egy_eschaton_position.png`
  selects the Eschaton portal platform; `docs/egy_portal_ingame_reference.png`
  identifies the orange portal; `docs/egy_room_hitboxes.png` supplies only the
  green Wildfire ruler and white room perimeter; and
  `docs/egy_room_boundary_reference.png` is the authoritative live-game view
  of the room's floor/ceiling/left boundary and garage shutter.
- **macOS screenshots contain a narrow no-break space** (U+202F) before AM/PM in
  their filename. A literal path with an ordinary space will not find them; glob
  instead. This cost a whole round trip.
- **The two MOTLEY captures are IN the repo**, at
  `docs/references/motley_debugboxes_swings_20260903.mp4` (debug hitboxes, Home,
  three spins then the forward, up and down swings each repeated four or five
  times) and `motley_debugboxes_forward_20260903.mp4` (forward swings and spins
  at two zoom levels). The user supplied them as 2880x1748 60 fps recordings; the
  archived copies are 1920x1164, trimmed to the parts that carry boxes, and the
  first one starts 10.400 s into the original. Scale on the archived copies is
  **3.8535**, origin x **960.84**, feet y **624.19**; on the originals 5.7803 /
  1441.26 / 936.29. Both were FITTED -- see "THE MOTLEY" at the end of this file.
- **The two warp captures are IN the repo** and every number in "The Duskwing
  Warp" is reproducible from them: `docs/references/duskwing_warp_debugboxes_20260901.mp4`
  (1920x1080, 30 fps, debug hitboxes on, Home + a mission floor, scale **1.500**)
  and `docs/references/duskwing_warp_clean_20260902.mov` (2880x1748, 60 fps
  verified, browser, no overlay, three side warps in Home with a **stock** Warp,
  scale **2.000**). Both scales are off the Home map's geometry, not off each
  other -- see Measurement traps entry 0.
- Ask me for a capture of a specific action rather than guessing — I will record
  one. **Save it somewhere other than a Screenshot/Screen Recording temp
  folder** — `TemporaryItems` gets cleared by macOS fast enough that several
  captures this project were already gone by the next turn. Desktop or
  Downloads works.
- **A decompiled client source exists**: `~/Downloads/mvmmoclient.exe.c`
  (~585k lines, C++ recovered from `mvmmoclient.exe`). It has real struct
  layouts and field names (`Item.precisionBoost_`, `.rangeBoost_`,
  `.jitter_`, etc.) and the actual game logic that consumes them (e.g.
  `Gun::shoot`'s per-shot jitter/precision formula, confirmed and used this
  pass) — grep it for symbol names rather than reading it directly, it is
  too large to load whole. It carries LOGIC, not DATA: per-item stat values
  (Soidal's actual `jitter_`, and everything the "item data path" task above
  needs) are loaded at runtime from somewhere this file doesn't cover.

## Status

**Original-client server direction (2026-11-08, USER-REQUIRED):** use the
actual StarBreak client against our own server; keep that client "as original
as reasonably possible". The other single-player simulator is the main
protocol/behavior reference. Put new server logic in C++ and move existing
systems to C++ as they are integrated. The new `StarBreakProtocol` /
`StarBreakServer` endpoint is separate from the older Godot-client Net RPCs.
Read `research/docs/ORIGINAL_CLIENT_SERVER.md` for current verified scope,
commands, the separate Mac connection-test copy, and remaining work. A
successful protocol/bootstrap test is not proof of authoritative player
simulation or a complete multiplayer game. Oracle deployment follows local
original-client compatibility and player/combat validation.

**EFC path diagnosis (2026-11-04):** After the user observed poor pathfinding,
read-only frozen traces compared `best.zip` and `latest.zip` on validation
seeds 2100003/2100029 for 60 simulated seconds each. All four stayed in entry;
41–75% of adjacent decisions moved under 1px. The best policy spent 35.7s at
one rounded position on seed 2100003, and latest spent 43.3s at one on
2100029, repeatedly choosing crouch plus right. Native Ironclad crouch
prevents walking. Separately, current route fields check body clearance but
ignore gravity/jump/booster reachability; the earlier 20-room connectivity
audit proved free-space connectivity only. Evidence is under
`builds/training/ironclad-efc/path-diagnosis/{best,latest}/audit-trace.json`
and `summary.json`. No policy updates or gameplay changes were made. Training
remains paused at 2,052,008 decisions. The spectator subsequently closed.
Prioritize verified movement transitions and short traversal lessons before
another long full-run training session; that improvement is not implemented.

**EFC paused; spectator opened (2026-11-04, 10:34 EST):** USER requested
"pause training and open a window where I can see it attempt the full run".
The learner saved `latest.zip` at **2,052,008 decisions / 3,000 PPO updates**
and stopped. `pause.json` records this pause; resume learning only on an
explicit request. The detached `train_efc.py watch` uses the protected
`best.zip` (1,476,928 decisions), starts at the real entrance with no lesson
preset and loops four validation layouts in a visible Godot window, without
learning. `watch-launch.json` records its process/command/log. Closing that
window stops spectating. The saved latest learner remains available to resume.

**EFC resumed overnight (2026-11-04, 00:50 EST):** USER explicitly requested
"resume training for overnight", superseding the November 3 pause. The
detached trainer resumes `latest.zip` at **473,408 EFC decisions**, preserving
optimizer and curriculum state, with four native simulators and the same
learning/reward settings. The budget is **2M additional decisions** (about
8–9 hours at the previous throughput), targeting approximately 2,473,408
total; this is a decision limit, not a fixed clock deadline. `caffeinate -i`
prevents idle system sleep while it runs. Periodic latest saves, retained
checkpoints and full-run validation remain enabled. `launch.json` records
the process/log/command, and `before-overnight-20261104-005030/` preserves the
pre-resume checkpoint and metadata. Read live status/progress rather than
assuming the run is still active. Stop requests still save and exit cleanly.

**EFC paused by the user (2026-11-03):** USER: "Also pause training for now."
The trainer saved `builds/training/ironclad-efc/latest.zip` at **473,408 EFC
decisions** and exited; no EFC learner or simulators remain. `pause.json`
records the resume checkpoint. Resume only on an explicit user request.
Across 196 full training attempts, there were no clears: 190 ended in entry,
five reached floor 1 and one reached floor 2. The recent final-sweep survival
lessons succeeded 50/120 times; the boss curriculum is still at stage zero,
with no claw damage or kills yet. The protected best is at 303,676 decisions.

**EFC training started (2026-11-03, 16:11 EST):** USER explicitly requested
"Start training", superseding the earlier preparation-only restriction.
The prepared EFC run is active with four simulators, a 1M-decision target,
learning rate 0.00003 and the saved curriculum/reward settings. It starts
from `builds/training/ironclad-efc/initial.zip`; initial fixed-seed validation
runs before rollout collection. Read `training-status.json`, `launch.json`,
`progress.json` and the launch log in that directory for actual live state.
`Stop EFC Training.command` requests a save and clean stop. Do not infer that
the bot can clear EFC from the fact that learning has started.
The first attempt saved at 2,620 decisions after its episode JSON logger met
SB3's NumPy `terminal_observation`. The recorder now excludes that vector;
its regression test passes. Training resumed from the saved policy/optimizer
at 16:14 EST with the remaining 997,380 decisions. `launch.json` points to
the resumed run and preserves the original launch separately.

**EFC Ironclad preparation (2026-11-03):** USER: "prepare everything, but don't
start training yet." The native EFC bridge, 1,370-input policy migration,
room/sequence/boss curriculum, actual claw/exit rewards, checkpoint recovery,
launchers and `/bot` integration are prepared. No EFC learning has started.
`builds/training/ironclad-efc/initial.zip` is a migrated Graveyard protected
policy selected from three frozen policies on four matched layouts under
`efc-full-run-v3-clearance-destructibles`; all twelve attempts failed in the
entry room. This is a baseline, not an EFC-trained bot. `preparation.json`
records zero EFC decisions and hashes; no EFC `latest.zip` or `best.zip` exists.
Navigation preserves the 30×42 collision body in every pose, models slopes
as polygons, treats breakable rocks as attackable route obstacles and refines
narrow passages down to 2px/1px grids. The current guide connects all twenty
audited rooms. See `research/training/EFC.md` and `train_efc.py`. Keep training
stopped until the user explicitly requests starting it.

**October 6 UI/map update:** Inventory/stash compare an eligible selected item
with the matching worn item, EQUIPPED left of SELECTED, using native panel
textures and source-derived 228-client-pixel spacing. Ground pairs follow
facing and screen-edge placement. The held map reads actual world shapes each
frame: red enemies, gray platforms (including moving SC fragments and EGY
ship ledges), green walls, yellow player. New comparison and map probes pass
37/37 and 60/60 with rendering. Enemy markers follow current pose VUL boxes
and collider resizing, including crouch/standing/facing changes. Delivery: `builds/ui-map-update/bs2.exe`.

**October 6 chat capture supersedes the approximate chat visuals described
below.** The supplied `chat_20261006_112723_812` folder is archived in
`research/docs/references/`. Chat uses native captured TenbyFive14/outline2
pixels at half logical scale, white colon, 340×24 square input/max160,
250/250ms caret, native wrapping/spacing and ten-entry history pages. Closed
input detaches; click-away preserves drafts as the user requested. Exact native
HemiHeadBold16 positive/negative sheets replace the enemy-HP size18 fallback.
See `CHAT_CAPTURE.md` for the evidence, source functions and unobserved variants.
303 capture checks, 131 admin checks, 17 focus checks, 21 rendered HP checks.


**September 30 item follow-up:** all five Mantlet upgrades and their Speed, Acceleration, Knockback Resist and Reflect modifiers are added. Reflect uses the decompiled Shield::onBlock rule. Quaestor is implemented from `docs/references/quaestor_capture_20260930/`: heavy 39–45, map adjudicator2, HammerPlink projectiles with seeded angle spread/gravity, centered bursts, Speed, Plinks, Armor Piercing, Knockback Resist and captured Extra Hit. `research/tools/sbpe/quaestor_capture.py` remains installed/enabled in the supplied SBPE folder. See `docs/QUAESTOR_CAPTURE.md` and `docs/IRONCLAD_RESEARCH.md`. Adjudicator is excluded.

**THE IRONCLAD IS BUILT (2026-09-30), UNCOMMITTED UNTIL THE USER SAYS PUSH.**
It sits in the **second shell-storage bay** (saves from before get it there
once). Built from two live-client captures
(`docs/references/ironclad_capture_2026092{9,30}/`) and the decompile:

- `game/scripts/ironclad_kit.gd` -- its controls: the client's facing and
  crouch rules, the Sledge's swings (one rig clip each, re-picked on
  landing), the crouch shield (the rig's box id 2, removing the enemy shots
  whose removetype has bit 2), the Mantlet, and the Rocket Seconds.
- `ironclad_pose.gd` -- the client's pose fallback and transition tables;
  `shell_animator.gd` shows the kit's chosen `heavy` state and time.
- `rocket_missile.gd` + `client_math.gd` -- the Kyeser, **Swarmer** and
  **Locust**: the measured aim (POS point angle +-8 degrees, fixed-point
  trig, 13/13 launches), the PRNG spread, Seeking, Trisected, and the other
  modifiers, all as the decompile writes them.
- `player_hurt.gd` / `shield_block.gd` -- enemy damage uses the Ironclad's
  rig vul boxes; EGY, SC and Hive shots answer the shield.
- The Santa hat (`xmas`) works on it; `/ironclad items` lists its kit.

`tools/ironclad_verify.tscn`: 227 checks, 0 failures. `docs/IRONCLAD_CAPTURE.md`
"Results and the build" lists what is MEASURED, DECOMPILED and still open
(the Mantlet was never pressed in a capture). The user's rule: when the
decompile defines a mechanic, implement it and use captures for numbers.

**BALEFIRE, KUNAI, AND STONEBOW ARE IMPLEMENTED FROM LIVE-CLIENT CAPTURES.**
`research/tools/sbpe/balefire_capture.py`, `kunai_capture.py`, and
`stonebow_capture.py` are standalone SBPE plugins, installed in the user's
`sbpe-windows-1.7.0/plugins/` directory. They save the live item description
and modifiers, attack actions and all authored/player-active hitboxes, per-frame
projectile motion, bounce/lifetime counters, simultaneous shots, target hits and
HP changes. Balefire also tracks the DamageOverTime residue object and its
target. The exact capture checklist and output handoff are in
`research/docs/DUSKWING_ITEMS_CAPTURE.md`. The supplied captures are archived
under `research/docs/references/{balefire,kunai,stonebow}_capture_20260925/`.
Balefire's authored swings and spin, target-following fire residue, Kunai's
six-direction throws, innate enemy penetration, separate throws up to the
Simultaneous in-flight cap, and
ammo-refunding catches after wall bounces, and Stonebow's gun shot and modifiers
are wired. Armed generators stop or bounce projectiles (closed ones let them
pass), and a point-blank Kunai wall bounce passes through the player without an
ammo refund. Run `game/tools/skein_probe.tscn` (449/449) and
`game/tools/kunai_stonebow_probe.tscn` (133/133). Modifier rolls absent from
the supplied captures are explicitly marked in the capture document.

Two maps, a following camera, travel between them, the Character screen, and the
Shotgun / Soidal-Jansky / Frag / Blast kit, plus the two exotic Blasts. Chat's `/give` covers all 58
Wildfire records with real stats for every Mobility and Body item too, plus a
modifier-tier naming system. `/give santa` now layers the shipped `xmas` BPB
character map over the equipped weapon, and `/set name [NAME]` updates both chat
and the inventory NAME panel. Boss deaths now add one orange server message:
`The [Mission name] has been defeated! [Player name] gave an impressive performance!`
Chat history wraps that sentence and every other message to the 170 px input
frame width, preserving message colors and treating the wrapped rows as part of
one expiring message. Everything below is either MEASURED or labelled.

**THE SC BOSS FIGHT CAN NOW BE RECORDED OFF THE REAL CLIENT.**
`research/tools/sbpe/sc_boss_recorder.py` is an SBPE plugin (installed in the
user's `sbpe-windows-1.7.0/plugins/`) that reads the live client's own memory
through cffi and writes the whole Star Cathedral fight (that room and no other) to
`sbpe/sc_boss_logs/*.jsonl`, plus a report. It captures every object with every
`Properties` field, **the server's own motion descriptors** (a platform orbit
arrives as its ellipse; a squid's chase as its linear move), active hitboxes,
the `generalUpdates` event stream, per-object server commands, damage numbers,
chat, and the room's tiles and decoration. The report then measures what the
community guide only estimates: per-phase HP and timer BOUNDS read back out of
play, squid caps and spawn rates, the squid aggro radius, the platform orbit and
every split, volley shapes and speeds. **Nothing in the boss's phases, platforms
or projectiles should be invented — ask the user for a recording** (what to
capture, including the phase-5-with-no-squids and aggro experiments, is in
`docs/SC_BOSS_RECORDER.md`), and build from the numbers in it. It runs only on
the user's Windows client; from here it is exercised by a fake-client harness,
`research/tools/sbpe/harness/` (37 + 110 + 51 checks). It records in the
`sc_boss` arena only — USER-REQUIRED, and checked against nine other rooms.

**THE DAMAGE NUMBERS ARE THE CLIENT'S OWN NOW, PIXEL FOR PIXEL.** Built
2026-09-24 from a `research/tools/sbpe/damage_number_capture.py` recording
(archived: `research/docs/references/damage_number_capture_20260924/`, 409
numbers, 36,517 frames). `damage_number.gd` draws the client's own digit
textures (read back off its GPU; `game/assets/damage_numbers/`) with its own
metrics, the colour/size/dz table and both grow tables READ OUT OF ITS MEMORY,
its truncating arithmetic (Ghidra's `ROUND` is a C cast) with the float x sum,
and msvcrt's 15-bit rand() for the drift, which leans left. Replayed against
every recorded frame (`tools/damage_number_capture_verify.tscn`, 53/53: all
36,516 rects, 36,192 draws, 4,646 digit sets exact) and rendered against the
client's framebuffer (`tools/damage_number_pixels.tscn`, windowed, 5/5: 1,887
frames, max 1 level). It REPLACES the TTF approximation, including the
USER-REQUIRED embolden and outline tuned by eye -- those were attempts at this
look. Kinds: hit, crit, armour, hurt; ally USER-SCOPED out. Overturned by the
client's own table: a crit is BIGGER (24 against 18), grows to 2x (a hit 1.5x)
and is #FF0080. See `docs/DAMAGE_NUMBER_CAPTURE.md` (RESULTS).

**MOVEMENT IS THE LIVE CLIENT'S OWN NOW (2026-09-24), read out of its memory
with its stats attached.** Run = `(Speed + 50) << 8` units, launch =
`(Jump + 150) << 8` with NO rise cap, the jump release is
`yVel = min(yVel + 30000, -5000)` (not x0.35), the fall caps at 40960 units =
312.5 px/s (not 381.47), and the Blast's extra 0.60 s cooldown -- USER-REPORTED
"even when you hit the floor you can not immediately blast again" -- is gone:
the next cast is one step after the last ends, and a grounded side cast ends
on landing. All exact integers, three recordings, both shells. The table and
the evidence are in `docs/MOVEMENT_CAPTURE.md` (RESULTS);
`tools/movement_capture_probe.tscn` checks it through the controller.
**This SUPERSEDES the video-fitted movement, jump, release and fall numbers
further down this file** ("Falling", "Jumping", the affine fits), kept there
for the record. **The vertical step is the client's own too**: whole
milliseconds, average old/new velocity, integer mPixel -- full jumps land on the
recorded 119.19 px (Jump 52) and 105.48 px (Duskwing Jump 40) where Godot's
60 Hz step gave 2.8 px more. **And the locomotion clips follow the client's
pose plus the rig's transition table** -- `.bpb` State field 2 is the pose a clip
transitions FROM (soldier 3 = walk-from-stand, 7 = the 198 ms fall-from-rise
clip), so that clip plays once AT the apex instead of in a +/-35 px/s band.
`research/tools/sbpe/movement_capture.py` (built 2026-09-24, installed in
the user's `sbpe-windows-1.7.0/plugins/` on the Windows machine at
`C:\Users\aaw71\Desktop\Folders\Apps\`) records every frame of the local
character's motion plus, out of memory and with no labelling, the shell,
`walkSpeed`/`jumpSpeed` StatVals, the shell's per-level stat TABLES
(`CharacterDescription.walkspeed[]` ...), charStats, every worn item and
modifier, and the Character page's SHOWN numbers. Its summary's stat curve
(shown -> internal -> predicted -> measured) is what replaces the affine
`movement_speed_offset_px + per_point * stat` and `jump_launch_offset_px +
per_point * stat` fits in `player.gd`, which drift from the game as stats
rise (USER-REPORTED). It also measures walk/air acceleration, the stop, the
jump cut (the real `jump_release_multiplier`), gravity, the fall cap, and
every Blast / Warp / dive by item x direction x ground/air. **Do not re-fit
movement from video again -- ask for a recording** (what to record is in
`docs/MOVEMENT_CAPTURE.md`). Fake-client harness 107 + 15 checks; plugin 1.1.0
fixes what the first live run found (inventory in `items`, score counters as
loadouts, a doubled afterUpdate).

**THE BLAST CAN NOW BE RECORDED OFF THE REAL CLIENT -- the next task is
fixing Forceful Blast and Fireform from that recording.**
`research/tools/sbpe/blast_capture.py` (installed in the user's
`sbpe-windows-1.7.0/plugins/`, self-contained) records every cast of any
BOMBJUMP Special: the caster's position every frame (how far, how high, the
carry, landing), its animation while blasting, every object the cast makes
with its damage boxes on every frame exactly as `WorldObject::getBoxes` places
them (they change over the explosion's life), the rigs, and every texture
(the renderer's own frames, the draw calls, cut-out crops). Its summary groups
casts by item x direction x ground/air, because the force differs by
direction. **Read `docs/BLAST_CAPTURE.md` before touching either exotic
Blast.** It also carries what `BombJump::doUse` DECOMPILES to, and three of
those facts overturn this build's model:
- **Trisected makes each blast a `MultiExplosion`**: three Explosions, one
  every 100 ms, 120 degrees apart at 3/4 of its width, first angle seeded by
  its objId. Both exotic forms are Trisected, so this -- not a row of boxes --
  is almost certainly the old capture's "~700 ms per cast, 8-9 boxes alive".
- **The throw is one number, `ItemDescription.speed`, in fixed proportions**:
  vertical `speed*256` units, side `speed*768/5` sideways plus `speed*512/5`
  up (1 : 0.6 : 0.4). The starter Blast's measured 288.6 / 175 / ~115 fit it
  (speed ~150); the exotic's 362 vertical and 270/175 side do NOT fit each
  other. The capture reads the field and settles which is right.
- **Damage boxes are the explosion rig's own `BOX_HIT` boxes** at its anim
  time, not its w x h.
Tested on a fake client (`harness/blast_capture_test.py` 152 checks,
`blast_capture_edges.py` 20). **Ask the user for a capture made with it**
(what to cast is at the top of the doc) before changing a Blast number.

**ESCHATON IS THE LIVE CLIENT'S OWN NOW, NOT A TRANSCRIPTION.** The SBPE plugin
`research/tools/sbpe/eschaton_capture.py` read the real lobby out of the client's
memory into `docs/references/eschaton_capture_20260918_133540.json`:
- every object with every `Properties` field;
- the 352 placed parallax graphics;
- the generated tile layer;
- the decoration recipe.

`research/tools/mapkit/emit_eschaton_capture.py` emits it into
`scripts/eschaton_map.gd`, and `scripts/eschaton_decor.gd` draws it by the
client's own decompiled rules: the nebula backdrop, the 352-piece parallax
scatter, the 494-tile layer that is every ledge, spire and the floor, and 95
buildings, shops, props and NPCs. The shops are EMPTY -- USER-REQUIRED, the 16
items of stock on the merchant and hat stands are not drawn. All in `WorldView`'s own order, z and parallax.
- **Geometry** is the capture's terrain body for body: 5 solids (the floor is
  real now, at y 2000) and 82 ledges, including the 13 invisible stair treads and
  the shop roofs.
- **USER-REQUIRED:** the capture's 34 mission portals, none a mission this build
  has, are neither drawn nor spawned. The merchants, hat stands, key drops, UC
  shop and guild registry draw and cannot be used. The only interactables are
  the Home door and the four mission portals.
- **USER-REQUIRED:** those five stand at the capture's places and sizes. The
  box is the client's own object rect, 55 x 80 per portal and 48 x 80 for the
  door. The art's clip origin is on the feet (it was hung by its bounds, 26-33
  px too high). Hive and Elite Hive took the slots of the two hidden portals the
  user had picked.

Two format findings came out of it:
- `.bpb` Part **field 13 is the blend mode** (2 = ADD).
- A mirrored part pivots on the client's flipped reference point.

The project's part transform matches the client to 0.84 atlas px over 3696
corners. See `docs/ESCHATON_CAPTURE.md`; `tools/eschaton_capture_verify.tscn`,
77 checks.

**AND THE HIVE FIGHT CAN BE RECORDED TOO.** `research/tools/sbpe/hive_recorder.py`
(installed beside the SC one) records the room `extra_info` labels **"sc 19"**
(USER-STATED; zone `sc`, client floor field **18** — the label adds one) with
every bullet, platform and player on every frame, and its report checks each
video-measured number in `game/scripts/hive_*.gd` against the client: bullet
and shard speed, seek step/interval/range, who the bullets home on, split
spread and trigger, residue box and timings, fire clock, holes, stage rules,
damage values, platform wobble. **Before tuning Hive again, ask for a
recording.** `docs/HIVE_RECORDER.md`. It is built from the SC plugin's engine
by `research/tools/sbpe/hive/build_hive_recorder.py`; edit the parts, not the
output.

**THE WHOLE STANDARD SKEIN SERIES IS IN** -- the Duskwing's Main, and the first
melee weapons in the build: the stock Skein plus the Nacre, Cobalt, Sapphire,
Berylblade and Vitreous, each with its own art, its own damage and its own
authored boxes, and the five modifiers they all share. See "THE STANDARD SKEIN
SERIES" at the end of this file. Both attacks (the grounded swing in its four authored poses, and the
airborne spin), the 100 ms re-damage cadence, the 33% spin scaling, the
invulnerability, and every damage box. **The boxes are the RIG'S OWN** -- Spriter
exports Hit and Vul boxes and the `.bpb` has carried them all along; nothing in
this pass was reconstructed, and the two debug-hitbox captures the user supplied
were used to CHECK the authored data rather than to derive it. They agree to
better than half a logical pixel. Correcting the `.bpb` Box encoding to read them
was the load-bearing change, and it re-derives three numbers this project had
measured off video months earlier. See "THE SKEIN" at the end of this file.

**THE MOTLEY IS IN** -- the first EXOTIC Skein, and the first item on the rig's
`pskein` block. `/give motley`. Damage 35-55, Spin Time 600, four modifiers
(Crit Chance, Crit Damage, Leech, Spin Time -- no Extra Hit), and the thing that
makes it exotic: **one attack lands THREE hits**, on the ground and in the air
alike. Its swing is SIX authored frames, 396 ms, where every other Skein family's
is four and 264 -- the only structural difference between the families, and
MEASURED off the user's capture as a 24-tick cycle repeating with no gap. Its
spin is three concentric boxes like the others but not the same three. All four
of its damage-box tables were read off the rig and then CHECKED against the two
new captures, frame by frame, at better than one logical pixel over eighteen
frames. See "THE MOTLEY" at the end of this file.

**A rule change that reaches every Skein, not just the Motley: LEECH IS THE
STANDING ATTACK'S.** USER-STATED 2026-09-03, "items with leech only leech with
standing attacks, not with spinning." This supersedes the earlier reading in
which a spin leeched once per 100 ms window. `Player._begin_skein_spin` latches
the total at zero.

**THE DUSKWING WARP IS IN**, over four passes and two captures -- six warps, the
four cast directions, the invulnerability and charge rules, the dive kick and its
bounce, the measured hitboxes, and the rig's own authored warp states rather than
a composited effect. The whole spec, every number, and every wrong turn are in
"The Duskwing Warp" at the end of this file. Two things from it generalise and
are worth reading even if you never touch the warp: **scale a capture off the
map's geometry, never off another constant** (Measurement traps, entry 0), and
**look at the rig before you build an animation** (Settled facts).

**THE BOMBARD IS IN, and its spread is MEASURED rather than inferred.** The top
of the Shotgun/Arblast/Dragoon/Bombard line: Damage 16-26, Speed 160, Range 225,
Shots 8 at stock, seven modifier kinds four at a time, and the fan the user's own
debug-hitbox capture gives -- **step 6 degrees, jitter 12, and a PER-PELLET SPEED
JITTER of 32** that no previous weapon in this build had. That last one is the
find: `Gun::shoot` rolls `nextBetween(-speedjitter/2, +speedjitter/2)` onto every
bullet's speed, so one volley arrives as a ragged cloud, and the capture's
fastest pellet outruns its slowest by 21%. Also settled from the same pass:
**Range is Speed x Lifetime / 256 and a Range boost is spent as extra lifetime**,
Quick Shot is `STAT_ANIMSPEED` at x0.76 and sorts above the damage group, and a
Bounce restores the round's whole range (USER-STATED). The measurement is
re-runnable -- `research/tools/bombard_video_measure.py` derives the numbers from
a capture and `tools/bombard_probe.tscn` (70/70) asserts the build matches them.
See "THE BOMBARD" at the end of this file.

**THE TWO EXOTIC BLASTS ARE IN** -- Forceful Blast and Fireform, each in exactly
the TWO forms the user recorded and no other: `/give forceful 1` and `/give
forceful 2`, the same for `fireform`, with BOTH the chat command and
`Items.create_item` refusing a free roll so no unobserved configuration can exist
in the build. Two of the user's own captures settle them and they agree with each
other -- one with debug hitboxes on, one a clean Retina recording whose scale
falls out of a parabola fit to the caster's own throw against the decompiled
gravity. Their **Speed row is the behaviour**: the damage boxes TRAVEL at the
item's own 97.66 logical px/s, in an even 20 px row across the cast with a small
jitter, 25 px boxes. The burst is drawn **alpha-blended, not additive** -- and
that one is measured, against a registry-wide assumption that says otherwise;
rendered additively five overlapping bursts blow to flat white, which is what
USER-REPORTED "it looks absolutely terrible in game" was. A vertical cast
**throws the caster at 362 logical px/s** against the starter Blast's 285, a
100 px apex rather than 63.5 -- the "stronger displacement" the public sources
give the family, finally with a number on it. See "Forceful Blast and Fireform".

**THE WIKI ALSO CORRECTED THE WHOLE BLAST MODIFIER SET.** Every Blast that rolls
at all rolls exactly `+1 Blasts, 2 Max (5 Total)`, `+1 Air Blast`,
`+100% Armor Pierce`, `Trisected`, and the starter Blast's cell is EMPTY. So
there is **no Damage modifier on any Blast** -- this project generated a
five-rank one -- Armor Pierce is one roll of +100% rather than two of +50%, and
**Air Blast is a modifier, not a stock row**. That is also what decodes the
community names: the leading number is the BLAST COUNT. See "Blast modifiers".

**TWO CONTROL FIXES AND TWO VIEW CONTROLS.** Down is one key doing two jobs, and
its crouch half was swallowing the Jump press IN THE AIR too, so holding Down to
shoot downwards made the character unjumpable -- grounded behaviour is unchanged
and the airborne press now buffers like any other. **[V]** cycles the render
resolution (1280x720 / 1920x1080 / 3840x2160; 2560x1040 removed), which is what changes
the zoom, and **[B]** centres the camera on the player past the bounds of the
map; both report in a bottom-right notice under the DPS readout that clears after
five seconds, not in chat. See "Down is one key doing two jobs" and "The two view
controls".

**HIVE, the first boss, is in** -- four stages of 20,000 over a 15 s minimum
each, two firing patterns, a seeking bullet that splits into shards and leaves
residue, damage figures over the boss, a fight that resets when you leave the
room, and an exit portal on death. It is drawn with its real `sc` art now,
with the hitbox boxes kept behind a flag, and every number in it is MEASURED against the
user's own fight video and a debug-hitbox capture of the room.
`tools/hive_boss_probe.tscn`, 328 checks including the Elite Hive's.

**AND THE ELITE HIVE IS IN** -- `hive_elite`, its own portal on the platform
above the plain one, 25,000 a stage, projectiles at +25% damage, and ONE
measured tick constant of **1.25** over every clock and speed in the fight.
The constant was MEASURED off the user's Elite Hive capture against a regular
one with a single pipeline, both scaled off the room's own ledge spacings, and
the elite capture's zoom changes let the same bullets be measured at two scales
46% apart -- they agree to 0.2%. **It is set from the BULLET SPEED (x1.239), not
from the firing clock (x1.4945)**, and USER-REPORTED is what settled that: the
first build took the clock, because it is the roundest and the most precisely
measured of the five figures, and the answer was "the bullets seem a little
fast". THE REAL ELITE DOES NOT SCALE EVERYTHING BY ONE NUMBER -- the clock is
x1.49, the seek cap x1.35, the speed x1.24, and the residue lifetime and the
boss's body animation do not move at all -- but one constant is what was asked
for. **AND IT FOUND A BUG IN THE PLAIN HIVE**: `BULLET_SPEED` 132.6 was measured
at the pre-correction 0.871 px/logical and is ~9% high; see "THE ELITE HIVE".

**Its music is `sc.ogg`, the Star Cathedral ZONE track** -- USER-STATED, and it
overruled a convention argument this project had made from the music folder's
<area> / <area>_boss naming. That naming says which tracks exist, not which one a
room plays: Hive is a generator guardian inside the zone, not the zone's own boss
encounter. EGY keeps `hulk_boss`; nothing has been said about it.

**AND THE ROOM AROUND IT HAS ITS ART NOW, AND ITS REAL SIZE.** The backdrop,
the border band, the twelve animated ledges, the wall-connected shelf, the
ceiling lamps, the floor mist and both doors, every one of them MATCHED against
the fight video rather than guessed by name. The stage readout is the video's
own bare number -- teal counting the stage down, gold counting the overflow up,
never negative -- the hit flash rides the SPRITES rather than the hitbox, and
the exit portal is drawn with `base.lobbyportal` in the middle of the left
doorway.

**THE ROOM ITSELF WAS RE-EMITTED** from the same recording: 1440 x 414 logical,
not the 1588 x 458 the map view was transcribed at, and the boss's own
measurements carried across with it. Every platform spacing is a whole multiple
of 16 at the new scale and none of them was at the old one. See "The Hive room's
art".

**MOVEMENT NOW RUNS ON THE CLIENT'S OWN NUMBERS.** Gravity is the decompiled
`gravityAccel_ = 0x56` -> **656.1279 px/s2** (was a round 660 of this project's
choosing), and the fall CAPS at `Move.maxyvel_`'s 50000 units -> **381.4697
px/s**, symmetric with `minyvel_` on the rise. That cap was 760, which needs
438 px of free fall at this gravity and is more than the Hive room's whole
422 px interior -- so the build accelerated for the entire length of every fall
a player could take. See "Falling".

**TEN EMOTES ARE IN**, keys 1-0, all shipped `emote-*` art from the `base` set,
with their drift MEASURED off the user's recording: 52.25 px/s, straight lines,
uniform random heading, no gravity. See "Emotes".

**THE EGY PORTAL AND EMPTY BOSS ROOM ARE IN.** The orange shipped
`base.ehulkportal` stands at the user-selected Eschaton platform and enters a
measured 2624 x 976 room with a closed 16 px perimeter. Entry and an immediate
`base.lobbyportal` return are both on the left. The room has its shipped dark
Hulk backdrop, the confirmed right `hulk.bwall`, and the shutter-only
`hulk.bossgateclosed`; the Dropship/boss and all interior objects remain
deliberately absent. One visual correction remains: the orange `bossledge`
intermediate on the floor, ceiling, and left wall was rejected and must be
replaced completely with the blue/green/bronze boundary in
`docs/egy_room_boundary_reference.png`. Do not change the approved right wall.

Since the last hand-off, also in: **Eschaton has art** (nebula backdrop, all 72
platforms, 35 portals, the Home doorway, the ground line), **air jumps actually
work** (Empyreals/Aeonic), **music and sound muting** with the reference's own
chat lines, a **live map with the player's own hitbox on it**, the
**SELECTED/EQUIPPED tooltip pair** with correct pick-up vs equip rules and their
sounds, and **movement/jump re-fitted against reference captures** (they were
proportional to the stat and ran away by Mk VI).

Current checks, all green:

| suite | |
|---|---|
| `bpb_verify` parser | 76 / 76 |
| `skein_probe` Skeins: box encoding, every authored frame, footage regression, both attacks, the whole standard series, the Motley | 415 / 415 |
| `items_verify` item + behaviour | 344 / 344 |
| `bombard_probe` Bombard: record, modifiers, the measured fan and speed jitter, range/lifetime, bounce, Quick Shot, art | 70 / 70 |
| `chat_commands_verify` chat + commands + Santa/name + boss announcement + measured/hard row wrapping + full equipment admin registry | 98 / 98 |
| `implant_verify` implant slot, data, BPB art, tier sizing and stats | 135 / 135 |
| `duskwing_verify` shell swap, loadout, boxes, starting Skein + Warp | 171 / 171 |
| `soidal_verify` Soidal drop + combat | 16 / 16 |
| `chest_verify` | 31 / 31 |
| `audio_verify` authored files and live event wiring, including player `hit.ogg` | 25 / 25 |
| `eschaton_capture_verify` Eschaton against the live-client capture: bodies, hidden portals, disabled interactables, empty shops, portal places and sizes, draw order, parallax, the prompt under a moving camera | 77 / 77 |
| `travel_verify` maps, travel, persistence, hub health/ammo refill | 62 / 62 |
| `camera_probe` | 10 / 10 |
| `pickup_equip_probe` ground item [A] / [Shift]+[A] + sounds | 26 / 26 |
| `ammo_probe` Bandolier multipliers | Historical 13 / 13; September 30 source correction not rerun |
| `air_jump_probe` Empyreals air jumps | 12 / 12 |
| `interactable_focus_probe` one hover at a time | 16 / 16 |
| `interactable_reach_probe` the three reach rounds | 19 / 19 |
| `hurt_probe` knockback, landing recovery, movement, i-frames, portals, jump commit, drop restore | 64 / 64 |
| `ground_focus_probe` one loose item shown at a time | 12 / 12 |
| `mute_probe` music/sound muting | 29 / 29 |
| `chat_focus_probe` chat focus, caret, [R], map marker | 17 / 17 |
| `map_live_probe` live map | 10 / 10 |
| `blast_facing_probe` blast-while-running facing | 25 / 25 |
| `hive_verify` Hive portal, MISSION panel, boss room, mission rules | 105 / 105 |
| `hive_boss_probe` Hive: hitbox, stages, firing, projectiles, art, centered seeking, reset, readout, flash, exit portal, orange completion announcement, one-way shards, residue box and three-phase lifetime | 287 / 287 |
| `hive_decor_probe` the boss room's art: backdrop, band, ledges, lamps, mist, doors | 54 / 54 |
| `egy_verify` EGY portal, measured room, travel, empty-room rules, shutter and current decor topology | 44 / 44 (not final visual approval) |
| `fall_probe` gravity, the fall cap, and the flat stretch | 14 / 14 |
| `movement_capture_probe` the live client's run, launch, no rise cap, release rule, fall cap, full-jump apex and air time, the pose/transition clips, Blast re-cast on landing | 36 / 36 |
| `emote_probe` the ten emotes, their keys, drift and chat guard | 87 / 87 |
| `hud_health_probe` the HUD actually follows health | 10 / 10 |
| `blast_jump_probe` | 6 / 6 |
| `blast_throw_probe` how far a downward Blast throws the caster, per Special | 4 / 4 |
| `down_fire_jump_probe` jumping while the Main weapon is aimed down | 8 / 8 |
| `view_controls_probe` [V] render resolution, [B] camera centring, the bottom-right notice | 37 / 37 |
| `blast_lock_trace` | 6 / 6 |
| `blast_gate_trace` | 6 / 6 |
| `bomb_jump_probe` | 4 / 4 |
| `edge_drop_probe` | 9 / 9 |
| `damage_verify` | 68 / 68 |
| `damage_number_capture_verify` every recorded frame, draw and digit of the live client's damage numbers, tables, textures, order, drift | 53 / 53 |
| `damage_number_pixels` (windowed) Godot's pixels against the client's framebuffer, 1,887 frames | 5 / 5 |
| `tooltip_modifier_verify` fold-in vs append, the green rows, and the stated order | 22 / 22 |
| `training_dummy_verify` | 32 / 32 |
| 180-frame smoke | 0 errors |

**NOT all green, and not because of Eschaton (2026-09-18).** Run on the committed
HEAD and on the Eschaton pass alike, with identical results: `items_verify`
337/344, `damage_verify` 86/88, `tooltip_modifier_verify` 21/22,
`blast_facing_probe` 24/25 and `persistence_verify` 44/46. The failures are Blast
modifier naming ("Armor Piercing" against "Armor Pierce: +100%"), the exotic side
push (270 against 200), the DPS readout and the Duskwing's inherited Main.
`chest_verify` expects a 3 x 3 stash and HANGS after failing it. These
`game/tools` copies differ from `research/tools`; check which one is current
before trusting either.

`tools/movement_curve_probe.tscn` is not pass/fail -- it prints the
stat -> px/s and stat -> apex table straight from the controller. Re-run it
after touching anything in the movement or jump mapping.

### Missions: the Hive portal, the MISSION panel, the boss room

Eschaton's first mission portal, the room behind it, and the panel that
describes it. `scripts/mission_portal.gd`, `HIVE_*` in `scripts/room.gd`,
`tools/hive_verify.tscn`, `tools/hive_shot.tscn`.

- **`MissionPortal extends Interactable`**, genuinely -- the green hover box,
  the `[A] Enter` prompt, the one-at-a-time focus rule and the airborne
  headroom are all INHERITED. The only thing the class adds is the panel.
- **The panel is the SELECTED tooltip**, USER-STATED ("it's similar to the ui
  for selected weapons"): GroundItem's chrome, hemi12 header, cyan header rule,
  9 px row pitch and 13 / 14 / 5 / 19 px padding, reached through the same
  renderer rather than re-tuned.
- **The text column is MEASURED at 106 logical px on `tenby8`.** The reference
  captures are pasted images at unknown zooms, so no pixel distance in them can
  be read -- but where a line WRAPS can. Sweeping the column against three
  wraps at once (both reference descriptions plus the yellow elite notice)
  leaves exactly 105 and 106 standing out of 120 candidates. The POINT SIZE is
  not settled by this, only the ratio of text size to column; tenby8 is the
  body size the rest of the UI already uses.
- **The panel flips sides to stay on screen.** Both captures show it beside the
  portal, on opposite sides, and what differs is which screen edge the portal
  is near. `MissionPortal.side_offset()` is pure so the flip is checkable.
- **The portal art is the stock `lobby.scportal`** -- USER-REQUIRED, "just use
  the stock one". It is BLUE and the reference portals are ORANGE; the recolour
  is an unidentified character map, so no tint is invented. `hover_rect`
  re-measures itself off that clip's authored bounds (trap 0f).
- **The card holds a full second into a mission**, USER-REQUIRED, against the
  measured 200 ms for the Home <-> Eschaton hop. `Room.MISSION_MAPS` keys it.
- **[H] returns to Home**, a USER-REQUIRED placeholder until a mission has its
  own exit. The equipment strip already labels its sixth slot HOME with `[H]`,
  so this stands in for that recall item.
- **Boss death emits one generic Room completion event.** `ChatUI` renders it
  with `SYSTEM_COLOR` (orange) and the current `PlayerStats.player_name`, or
  `Player` when no name is set. Hive reports `HIVE_MISSION_NAME`; a future EGY
  boss should report `EGY_MISSION_NAME` through the same hook.
- **The room is TRANSCRIBED** from `docs/hive_room_plate.png` by
  `tools/mapkit/emit_hive.py`, the way Eschaton is from its own map view. Do
  not hand-edit `HIVE_*`; re-emit. **1440 x 414 logical, thirteen platforms, a
  closed 15 px perimeter**, and every platform spacing a whole multiple of 16.
  It was 1588 x 458 off `hive_map.png` at an assumed 2.000 image px per
  logical, which was 10.3% too coarse -- the emitter's docstring carries why
  that scale's two "exact" measurements both failed.
- **That also identifies the room's art set as `cave`**, and its backdrop as
  that orphan sprite -- same hiding place as the two starfields. Undrawn so far.
- **The room is SHORTER than the canvas** (458 against 720), so it letterboxes.
  That is the transcription, not a bug.
- **`HIVE_BOSS_BOX` is measured and waiting**: the capture's magenta box,
  43.5 x 105.0 logical standing on the last platform. Undrawn, USER-EXCLUDED
  for now, but it is where Hive goes.

### Elite Graveyard boss

**Start with `research/docs/EGY_HANDBOOK.md`** (2026-10-05): everything learned
about the Graveyard in one place, with its tests and open questions. The
paragraph below is older (`egy_verify` now has 306 checks; the entity limit is
measured).

**THE EGY BOSS IS BUILT FROM THE 2026-09-24 RECORDINGS; NEW DATA COMES FROM
ONE FIGHTER-SIDE PLUGIN.** Every number, with its label (MEASURED / DERIVED /
USER-STATED / UNRESOLVED) and the capture that would settle each open one, is
in `research/docs/EGY_BOSS_MEASURED.md`. Code: `game/scripts/egy_*.gd` (arena
constants, decor, fight, ship, enemies, drones, projectiles, barrels, drops);
checks: `game/tools/egy_verify.tscn` (172), `egy_combat_probe.tscn`,
`egy_ledge_drop_probe.tscn`, `egy_ledge_ride_probe.tscn`, `egy_fight_shot.tscn`. Chat: `/set turrets L T B` before the last opening mech
dies. The capture is `research/tools/sbpe/egy_ai_capture.py`, run by the
soloer (`research/docs/EGY_AI_CAPTURE.md`: trials, rows, 76-check harness);
the watcher `egy_recorder.py` and `egy_solo_probe.py` below are disabled in the
SBPE config. Analysis scripts: `research/tools/egy_analysis/`. Still open: the
entity limit (USER-STATED real; the watcher data shows bays stalling one by
one, no single threshold), the melee punch/tail mix, drop lifetime and ammo.

The history below is the capture's first pass.
`research/tools/sbpe/egy_recorder.py` is installed in the supplied
`sbpe-windows-1.7.0/plugins/` folder and configured to record only Hulk rooms,
with `hulk_boss` labeled separately from preboss Hulk floors. It records
enemy variants, parent links, health, state transitions, motion, ship/turret/
generator/platform behavior, per-frame population, atlas pages, tile walls and
decoration. A Spark observer can collect ally positions while another player
solos. The watcher remains exhaustive, including every draw frame and
screenshots; its lag stays on the Spark client. An optional disabled
`egy_solo_probe.py` records only local state if the fighter wants it. Group-fight
trial logs in `~/Downloads/egy_logs/` confirmed five
weakspot generators, five access-panel openers, moving `hulk.bwall` gate pieces,
and a ship object present from entry that enters arena bounds later. The
watcher analysis handles these; the entity limit and solo timing still need a
real solo capture. See `docs/EGY_RECORDER.md` before changing it.

`scripts/egy_decor.gd`, the `EGY_*` constants in `scripts/room.gd`,
`tools/mapkit/emit_egy.py`, `tools/egy_verify.tscn`, and
`tools/egy_shot.tscn` own this pass.

- **Portal placement is user-selected**, not inferred: top-centre of
  `ESCHATON_ONE_WAY_RECTS[59]`, `(1999.5, 1359)`, where the supplied capture
  places the character.
- **Portal art is the shipped orange `base.ehulkportal`**, identified from the
  live-game portal capture. `MissionPortal` supports destination-specific set
  and clip names, so Hive keeps its own art.
- **The room is 2624 x 976 with a solid 16 px perimeter.**
  `tools/mapkit/emit_egy.py` reads the green 16 x 37 capture-pixel Wildfire box
  against the known 16 x 36 logical box, measures the white outer frame at
  2618 x 972, and snaps to the game's 16 px grid. Ignore every orange/red
  interior debug shape and the Dropship in that image.
- **The room is intentionally empty:** no boss, enemies, platforms, hitboxes,
  or interior scenery. The Dropship is the next boss pass.
- **Entry is on the left at `(64, 960)`.** An immediate shipped
  `base.lobbyportal` at the same anchor returns to the EGY portal in Eschaton.
  EGY receives the one-second mission load, normal ammo consumption, and
  `hulk_boss.ogg`.
- **Settled art:** Hulk orphan sprite 36 tiles the dark angular wall backdrop;
  the user approved `hulk.bwall` on the right; `hulk.bossgateclosed` is the
  shutter-only garage door at the left floor. Do not substitute the complete
  466 x 544 `hulk.bossgate` lift assembly.
- **Open and explicitly rejected:** the current floor/ceiling/left edge uses
  bright `hulk.bossledge` plus orphan 47. It reads as an orange ship platform.
  Remove it completely. The target, preserved at
  `docs/egy_room_boundary_reference.png`, is the same construction on all
  three edges: green outer lip, layered navy/teal hull, bronze repeating inner
  chain. Keep the bronze chain facing the room and leave the right wall alone.
- **Eliminated atlas guesses:** orphan 29 is a tan platform sliver; orphan 47
  is only a blue cap. Neither is the full boundary. `tools/set_alias_probe.gd`
  lists named aliases and collision-wall records for further atlas work.
- **A passing topology test is not visual proof.** `egy_verify` is currently
  41/41, but four checks describe the rejected intermediate and must change
  with the final boundary. Render `egy_shot`, then compare
  `artifacts/egy_room_left.png` directly with the preserved reference.

### Weapons

- **Soidal Repeater / Jansky Repeater.** Both Main, both the wiki's "Soidal
  Repeater exotic series": identical Speed 200 / Lifetime 480 / Range 375 /
  66 ms cooldown / sinusoidal wave / six possible modifiers (Range, Shots,
  Penetrating, Explosive Ammo, Armor Piercing, Precise — at most **four**
  active at once, see "Modifier tiers" below), differing only in Damage
  (Soidal 11-17, Jansky 6-12) and skin. **Soidal is the unnumbered `srepeater`
  stem** (character map, loot art, and the `fx/soidal/*` projectile clips) —
  **Jansky is `srepeater2`** — a swap the previous pass had backwards;
  USER-REPORTED and fixed. DECOMPILED (`mvmmoclient.exe.c`'s `Gun::shoot`):
  every shot rolls a random angle from the item's own `jitter_` stat, and the
  Precise modifier reduces it by a PERCENTAGE (`jitter*(100-precisionBoost)/100`),
  never to a hardcoded amount — a maxed Precise (rank 2, `precision=1.0`)
  zeroes it exactly, anything less does not. `Player._projectile_offsets()`
  implements this now. **The MECHANISM is decompiled; the MAGNITUDE is not** —
  `projectile_jitter_deg = 4` on both items is a PLACEHOLDER ("visibly less
  than the Shotgun's measured 6"), not a measurement. See "Next task".
  Explosive Ammo now also detonates on natural expiry (range/lifetime run out
  with nothing hit), not only on impact — it did not before, USER-REPORTED.
- **Frag.** FOUR throws by held arrow, all at one **305 px/s**: **75°** (Up),
  **45°** (nothing), **0°** (Down alone, planted) and **−28°** (Down with a
  horizontal arrow, OR Down in mid-air). The last releases at the feet instead of
  19.5 px up the body. Both Down variants drop through one-way floors. No
  velocity inheritance. Bounce **0.5 vertical, horizontal untouched**.
  Fuse **2.000 s**, explosion box **21 x 21 for 300 ms**, grenade box **6 x 6**,
  damage 40-80, 4 charges. The tumble stops on the last bounce while the slide
  continues. Throw action is the unnamed **param-32 family (soldier 12-18),
  264 ms with its release 132 ms in**.
- **Blast.** The grounded sideways lift is **unconditional** (11.00 px), and the
  horizontal recoil is **175 px/s carried for the 22 airborne ticks**, ending on
  the landing tick. The **control lock is the authored 462 ms = 28 ticks** and it
  takes the caster's run away: a cast ASSIGNS `velocity.x` — the recoil sideways,
  a flat **zero** up or down — and no held arrow can move him until it expires.
  **Jump is refused for the whole lock as well** (USER-REQUIRED), by the same
  `_blast_control_lock_timer` gate the Main and Second actions use — traced in
  `tools/blast_jump_probe.tscn`. The jump that lands on the SAME tick as the cast
  is not affected, because `_try_buffered_jump` runs before `_try_blast_input`;
  that is the bomb jump and it is unchanged.
  Landing kills the carry and the **pose** — the caster stands up the tick he
  touches down — but not the lock, which runs its full 462 ms. The **downward
  cast is measured**: 288.6 ± 5.0 px/s upward, assigned rather than added.
- **Forceful Blast and Fireform.** Both Special, both PUBLIC-SOURCE off the wiki
  rows the user supplied: **Speed 50 / Lifetime 500 / Blasts 3**, differing only
  in Damage (Forceful 20–30, Fireform 30–40). USER-STATED that they are otherwise
  the same weapon, and the data agrees — `fblastx` and `ffblastx` are the same
  8-frame 528 ms burst apart from a ring `ffblastx` adds over its first three
  frames (`tools/blast_art_sheet.tscn` photographs both).
  **TWO FORMS ONLY.** USER-REQUIRED: "Only allow both items in two forms, the
  ones that were in the video. Make it /give fireform 1 or /give fireform 2,
  nothing else." Form 1 is the hitbox capture's roll — Blasts 4 + Armor Pierce +
  Trisected + Air Blast, four types and therefore **Prototype**; form 2 is the
  clean capture's — Blasts 5 + Trisected + Air Blast. The leading number in
  those community names is the BLAST COUNT, not damage. **Both are Prototype**:
  form 1 is four rolls, and form 2 gets there too because each extra Blast is
  its own modifier (see "Modifier tiers"), so the two forms share a name and are
  told apart by their stats.
  `ItemData.forms` holds them and BOTH `Items.create_item` and `/give` refuse
  anything else, so no unobserved configuration can exist in the build.
  **Two captures settle the behaviour, and they agree.**
  `Base Profile 2026.08.23 - 17.56.43.02.mp4` has debug hitboxes on;
  `Screen Recording 2026-08-27 at 7.36.21 PM.mov` is a clean Retina capture of
  two single-tap DOWNWARD casts. Scale is measured twice — Wildfire's 16 x 36 box
  in the first, and a parabola fit to the caster's own throw against the
  decompiled 656.1279 gravity in the second — and they agree at 1.33 points per
  logical px.
  * **Travel.** The boxes climb away from the caster at 99–101 logical px/s over
    eight tracked boxes; Speed 50 through the standing conversion is 97.66. The
    starter Blast has no Speed row and is unchanged.
  * **Layout is a ROW.** Five bursts at -40/-12/0/+15/+36 logical across the
    cast: an even 19–20 px pitch with ±7 of play, 32 ± 16 ahead. The hitbox
    capture's four-component rows agree. An earlier pass read the same envelope
    as a uniform ±40 scatter and it looked like debris — USER-REPORTED as "it
    looks absolutely terrible in game".
  * **ALPHA, not additive.** The registry's blanket "the shipped FX art is
    authored additively" is an inference and it is WRONG for these two clips.
    Five overlapping bursts stay cyan in the capture with the art's own dark
    detail legible; rendered additively the middle blows to flat white. This was
    most of what looked terrible. `blastx` keeps additive — nothing settles it.
  * **The throw is 362 logical px/s**, a 100 px apex, against the starter's
    measured 288.6 and 63.5. That is the "stronger displacement" the public
    sources give the family. `tools/blast_throw_probe.tscn` checks it through the
    real controller; horizontal recoil is NOT measured for these items and stays
    on 175.
  * **Box 25 logical**, against the starter's 20.
  `tools/blast_video_match.tscn` renders the live cluster at the capture's own
  2.66 px-per-logical scale, on black, one authored frame per column, for a
  direct hold-against-the-video comparison; `--blend=alpha|add` is what settled
  the blend. `docs/MEASUREMENTS.md` carries every fit.
  **STILL OPEN.** The hitbox capture's casts were arrow-HELD, so one cast cannot
  be separated from the repeats after it: ~700 ms of activity per cast rather
  than 500, 8–9 boxes alive at peak against four per cast. A debug-hitbox capture
  of a single TAPPED cast would confirm the count and the repeat cadence.
  **SUPERSEDED BY `blast_capture.py`** (docs/BLAST_CAPTURE.md): Trisected
  makes each blast a MultiExplosion of three Explosions 100 ms apart
  (DECOMPILED), which accounts for exactly that activity and count; the
  plugin records it off the live client.
- **Blast modifiers were WRONG and the wiki fixed them.** USER-PROMPTED lookup of
  `ee.wrya.net/wiki/starbreak:wildfire_equipment`: every rolling Blast has exactly
  `+1 Blasts, 2 Max (5 Total)`, `+1 Air Blast`, `+100% Armor Pierce`,
  `Trisected` — and the starter Blast's cell is EMPTY. So there is **no Damage
  modifier on any Blast** (this project generated a five-rank one), Armor Pierce
  is **one** roll of +100% rather than two of +50%, and **Air Blast is a modifier,
  not a stock row** — the stat cell carries only Damage / Speed / Lifetime /
  Blasts, and so does the user's screenshot. `Trisected` is carried and printed
  with no behaviour, the same standing the Frag's `Incendiary` has. Blasts is
  stock so a rolled count recolours in place; the other three append.

### The two view controls, [V] and [B]

USER-REQUIRED, and both live in `scripts/main.gd` beside the mute keys for the
same reason those do: they are not world actions and have to keep working with
the inventory or the character sheet open, which `Player._physics_process()`
bails out of. Both are suppressed while chat has focus.

- **[V] cycles the RENDER resolution** — 1280x720, 1920x1080, 3840x2160,
  wrapping (USER-REQUIRED 2026-09-25: 2560x1040 removed; an old save that
  picked it loads as 1920x1080). It sets the window's `content_scale_size`, i.e. the logical canvas
  the `canvas_items` stretch draws into, NOT the window's own size — that is the
  half that actually zooms, because a bigger canvas fits more logical pixels of
  world into whatever window the user has. Resizing the OS window instead would
  scale the same 1280x720 canvas up and show exactly the same world. The shipped
  1280x720 LEADS the cycle -- USER-REQUIRED after the first three went in without
  it, or [V] stranded the view at the smallest zoom it could reach -- and the boot
  state IS that entry, so the first press is a real step rather than a no-op.
  `tools/view_resolution_shot.tscn` photographs all three.
- **[B] centres the camera on the player** past the bounds of the map. The
  LIMITS are the only thing that ever moves that camera off the player —
  `_snap()` already puts it exactly on him every frame and Camera2D clamps the
  result — so the toggle drops the limits and nothing else changes. `_apply_limits()`
  is one function for the same reason `_end_floor_drop()` is: a travel re-frames
  the camera, and it must not quietly put the limits back while centring is on.
  The probe checks exactly that.
- **Neither writes to chat.** They report in `scripts/view_notice.gd`, a
  bottom-right line under the DPS readout that clears after five seconds --
  USER-REQUIRED, and right twice over: chat's lines are quoted reference text and
  a view toggle is not something the original game says, and tapping the key
  pushed the real chat history up each time. The probe waits the actual five
  seconds rather than poking the timer.

### Down is one key doing two jobs

Down crouches on the ground and aims the Main weapon downward anywhere, and the
crouch half of it used to swallow the Jump press **in the air too**, where there
is no crouch to swallow it — so holding Down to shoot downwards made the
character unjumpable until the key came back up. USER-REPORTED. The gate is
grounded-scoped now: on a one-way platform Down + Jump still drops through, on
solid ground it still refuses, and in the air the press buffers like any other
and is spent by the ordinary air-jump rule (Mobility gear still has to grant
one — nothing invents a free jump). `tools/down_fire_jump_probe.tscn` pins all
of it, including that the firing clip is not restarted and the shot's own action
timer keeps running through the jump.

The bomb jump is unaffected: it reads `_down_press_is_blast` and the Blast
control lock, not `crouch_held`, and `bomb_jump_probe` still measures the same
64.32 / 115.75 px.

### Modifier order, where alphabetical is wrong

"Movement first, armor second, damage-changing after, alphabetical otherwise" is
the USER-REPORTED rule and it holds everywhere it has been checked. It is wrong
for exactly one pair: USER-STATED, "for soidal, penetrating should come before
explosive in the mods list", and alphabetical puts Explosive Ammo first.
`ItemData.MODIFIER_ORDER_OVERRIDE` states the order for the three
damage-changing lines that have been observed -- Armor Piercing (from the
Prototype Soidal capture), then Penetrating, then Explosive Ammo -- and anything
absent sorts alphabetically after them, which is what leaves Precise where it
already was. A full Soidal reads Armor Piercing / Penetrating / Explosive Ammo /
Precise.

### Modifier tiers

USER-REQUIRED, seen in a reference video: an item's name gains a prefix once
it carries modifiers, one step per distinct modifier TYPE (not rank) —
**Modified** (1), **Custom** (2), **Experimental** (3), **Prototype** (4).
**No item may exceed four MODIFIERS at once.** `ItemData.with_modifiers()`
enforces the cap (drops anything past it, in request order) and does the
renaming from one point, so every reader of `display_name` (chat, tooltips,
ground labels) picks it up for free. `AdminCommands._give_command` reports how
many were dropped if the cap actually trimmed something.

**What counts as one.** A flag is one; a ranked modifier is one however deep the
rank goes; a COUNT FIELD is one per step. USER-STATED: "a fireform with 5 blasts,
trisected and air blasts is prototype. Each extra blast is one modifier." Stock
Blasts is 3, so five is two rolls of the wiki's own "+1 Blasts, **2 Max**".
The reason this cannot be "sum every rank" is the Prototype Soidal capture:
Range +125 is five 25-px ranks in this build and it is still Prototype alongside
three flags, so a Range roll is one modifier whose SIZE varies while a Blasts
roll is one you can get twice. `ItemData.COUNT_MODIFIER_PROPERTIES` holds the
list; `2 shots` stays one because Shots has only one rank to give. In `/give`, a
bare count-field name is one step and repeating it adds one (`bounce bounce`,
`simultaneous simultaneous`); any other bare name takes its max rank. USER-STATED
(2026-09-26): armor piercing, penetrating, bounce and range must fit on one
Stonebow. A count field that only partly fits the cap keeps the steps that fit.

### Mobility and Body gear

All 11 Mobility and 12 Body records now carry PUBLIC-SOURCE base stats and
modifier sets from the wiki (`ee.wrya.net/wiki/starbreak:wildfire_equipment`),
not just the four combat weapons — `scripts/item_database.gd`'s
`_talons_modifiers()` / `_tracker_modifiers()` / `_empyreal_modifiers()` /
`_aeonic_empyreal_modifiers()` / `_jerkin_modifiers()` / `_hyrst_modifiers()` /
`_bandolier_modifiers()` / `_berserker_modifiers()`, one family shape each —
they are NOT interchangeable (Empyreals and Aeonic Empyreals used to wrongly
share one set; they do not on the wiki, and now don't here either). Three
items are UNCONFIRMED, not guessed: **Equipoise**, the singular **Empyreal**
(distinct from "Empyreals"), and **Brigandine** appear on none of the wiki,
`docs/BARSTEAK_HANDOFF.md`, or `docs/starbreak_reference_data.json`
— bare placeholders, no invented numbers. A full audit spreadsheet
(`wildfire_gear_audit.xlsx`, colour-coded by source) was generated and sent to
the user directly rather than checked into the repo.

### The world: two maps, one camera

`Room` owns both maps and swaps between them. `current_map` is `"home"` or
`"eschaton"`, and **the game boots into Eschaton** at its exact middle.

- **Home.** 1280 x 720, exactly one canvas. 18 scenery pieces plus 8 chests,
  placed by template-matching the `home` .bpb set against reference captures.
  Its walls are TEXTURED from the set's own orphan tiles — 221 the banded run,
  219 the corner (its cut-away is the top-left quarter, mirrored into place),
  205 a T-junction. 32 atlas px is 16 logical, exactly one wall thickness.
  Vertical walls draw inside a quarter-turn frame so the banding runs ALONG the
  wall. `Room.force_flat_geometry` brings back the flat placeholder view.
- **Eschaton.** 2512 x 2016 logical (camera bounds 2512 x 2000, 16 px short at
  the top, as the client clamps them). It is READ OUT OF THE LIVE CLIENT, see
  `docs/ESCHATON_CAPTURE.md`: 5 solids, 82 ledges, 95 drawn objects, 352
  parallax graphics and a 494-tile layer. The only interactables are the Home
  door and the four mission portals. Its music is `lobby.ogg`.
- **Camera.** `scripts/room_camera.gd` follows the player, limits taken from
  `Room.map_bounds()`. Home's bounds are exactly the canvas, so the camera is
  PINNED there and every existing Home capture stays valid; Eschaton scrolls.
  Smoothing is off so screenshot tools are deterministic.
- **Travel.** The Home tunnel goes to Eschaton, the Eschaton pod comes back,
  behind a **200 ms** black "Loading..." card (`scripts/loading_screen.gd`, no
  tip line). A map is built while the card covers the screen.
- **Rooms are instances (2026-11-06, USER-STATED: "eschaton should always
  exist", "I want the offline to function similarly to multiplayer").**
  Eschaton and Home are built once and then stay standing: leaving one moves
  its whole map into a world of its own (`Room._park_map`, a never-drawn
  SubViewport in `NetPlayers.PARKED_GROUP`), where it keeps running with
  nobody in it, and coming back moves it back (`Room._unpark_map`) -- the
  same nodes, not a rebuild. A mission's room is freed when left (its last
  player is out), and `_clear_map` frees every map child of the Room, not a
  list of groups. The `Room` node itself stays (the real client's
  `WorldClient`; each map is its `ClientWorld`). Group scans must filter with
  `NetPlayers.in_local_world`, or they reach the parked map. Leaving during
  the Cathedral's opening finishes it on the spot.
- **The trip, in the real client's order (2026-11-06).** `Room._swap_map`:
  load the room's art set (`_load_art`, the client's LOAD_PVID), leave the old
  room (park or clear), create the new one (unpark or build), then arrive by
  its properties (`_arrive`, `scripts/world/room_properties.gd`, the
  decompiled `WorldProperties`). The arrival window is the room's own
  `invultime` -- MEASURED 1500 ms for Eschaton, Home and the SC boss arena,
  EXPORTED for eight boss/mid/wave rooms (4000-10000), else this build's old
  5000 -- except entering a mission by its portal (or a /rapid restart),
  which is the zone teleport's 5000 (DECOMPILED `PlayerCharacter::invulT`).
  It replaces the last room's window. No source has a room `title` or
  `fadein`, so none is shown. `tools/room_properties_verify` (40 checks).
- **Eschaton is the server's in a game (2026-11-06, USER-STATED: live depository
  rules; the server owns Eschaton's state).** `EschatonState` is the one
  authority -- this game offline, the hidden server online (saved in
  `user://server_eschaton.json`), a mirror on each player -- and the room
  reacts to its events the same way offline and online. Protocol 18. See
  `research/docs/KEY_DEPOSITORY.md`, "Multiplayer".
- **`tools/room_instances_verify` (55 checks)** is the rooms-as-instances
  check: Eschaton and Home come back as the same nodes after Home, every kind
  of mission and a death; nothing a mission made outlives the trip out, its
  fight mid-flight included (Hive, SC, EGY, a ported boss, a full run); twenty
  round trips leave the node count flat. It found that every ported mission's
  adapter and its controller held each other (`m`), so each visit leaked the
  fight: `MissionAdapter.release()` breaks the pair when a room lets go of it.
- **Persistence.** Equipment, inventory and boosts live in the `PlayerStats`
  autoload; stash contents live in `PlayerStats.stash` keyed by the chest's
  cell (and Home's chest nodes now stand between visits too).

### Interactables — one universal rule

`scripts/interactable.gd` owns the green hover outline, the `[A] <label>` prompt
and activation. Chests and travel points are all `interactables` and one code
path draws them. Adding another is a matter of dropping one in with a label and
connecting `activated`.

- Outline colour and weight are MEASURED off clip_1,786,634,098,806.mp4.
- **The outline and prompt STAY WHILE AIRBORNE.** WHEN the player counts as
  "at" a thing has been USER-REPORTED wrong three times, each report undoing
  part of the last fix, so all three are pinned together in
  `tools/interactable_reach_probe.tscn` -- read that file before touching this
  rule. In one sentence: **the TIGHT window (`delta.y >= -reach.y`) always
  counts, grounded or airborne; the AIR_HEADROOM widening above it applies only
  once the player has been inside the tight window.** `AIR_HEADROOM = 140.0`
  clears a full jump. The three rounds, in order: (1) it used to apply
  whenever the player was simply not grounded RIGHT NOW — checked via a fresh
  raycast, not `is_on_floor()`, which is one tick stale after anything that
  doesn't go through `move_and_slide()` — so a player grounded on a separate,
  structurally higher platform above an interactable matched it too; (2) even
  "genuinely airborne" wasn't a tight enough gate — merely jumping (or
  falling) within reach of an interactable the player had never actually
  stood at also lit it up; and (3) the round-2 fix OVER-CORRECTED --
  arming the window from having been GROUNDED at the thing made grounded a
  precondition for the TIGHT window as well, so jumping ONTO an interactable,
  or up to one on a ledge, lit nothing and [A] did nothing. `_was_in_reach`
  (renamed from `_armed_from_ground`; the old name said exactly what round 3's
  bug was and still read as correct) tracks only whether the player has been
  inside the tight window during this approach, and AIR_HEADROOM widens it
  only while that holds. Horizontal reach is unchanged throughout: you still
  have to be AT the thing.
- **`HomeChest` genuinely extends `Interactable` now**, rather than
  hand-duplicating its whole contract to join the `interactables` group by
  matching interface. It used to, which is exactly how round (1) above stayed
  broken for chests specifically after being fixed for everything else —
  there were two copies of `player_is_near()` and only one got fixed. One
  implementation now; nothing chest-specific is left to fall out of sync.
- The prompt is drawn by `InventoryUI`, which is on a CanvasLayer, so it converts
  world to screen through `get_viewport().get_canvas_transform()`. It also POLLS
  `nearest_interactable()` every frame, because walking up to something touches
  no signal and `_draw` would never re-run.

### Character screen (C), and the MK control

- Eight boost stats, five mark columns, cells drawn from the `ui` atlas.
- **L raises the mark, K lowers it**, MK I..VI, live whether or not the panel is
  open. This REPLACED an F1 stat editor, which is deleted.
- The stat table is PUBLIC SOURCE and authoritative over screenshots:
  <https://ee.wrya.net/wiki/starbreak:wildfire>. Base 80 / 4 / 0 / 0 / 22 / 22 /
  0 / 1.4; per tier +10 HP (5 boosts), +1 Ammo (1), +10% Damage (5), +4 Armor
  (4), +5 Speed (5), +5 Jump (5), +1% Crit Chance (4), +0.4x Crit Damage (2).
  A "tier" is one mark column, so `slots` is the boost count and `step` is the
  tier total over it.
- Text is the game's REAL TTFs — `HemiHeadBold.ttf` for labels and headers,
  `TenbyFive.ttf` for numbers — not the baked bitmap sheets in
  `assets/ui/baked_fonts`, which rasterise at a fixed size and blur through the
  `canvas_items` upscale. **`InventoryUI` and `GroundItem` are on real TTFs
  too now** (USER-REPORTED: their text was still blurry in the Godot editor's
  embedded preview, which — unlike this project's own screenshot tools,
  which capture the canvas at a clean 1:1 — runs at whatever fractional scale
  the editor panel happens to be). `BitmapTextRenderer`
  (`scripts/bitmap_text.gd`) keeps its exact old API (`draw_text()`,
  `measure()`, `has_style()`) but now renders live glyphs from those same two
  TTFs instead of blitting the baked sheets, so neither caller needed a
  change. `assets/ui/baked_fonts/*` is unread by any script at this point —
  left in place, not deleted, since nothing in that pass needed to touch it.

## Transcribing a map — the toolchain, and it is repeatable

**SUPERSEDED FOR ESCHATON**, which is now emitted from a capture of the live
client (`docs/ESCHATON_CAPTURE.md`). The toolchain below still stands for the
mission rooms and for any map there is no capture of.

Eschaton was NOT hand-placed. `tools/mapkit/` colour-keys the in-game MAP VIEW
(`docs/eschaton_map.png`) and prints the rect lists; re-running it regenerates
them. Read `tools/mapkit/README.md` before touching map geometry.

**The scale is measured, never chosen.** The map view draws other players as
small yellow markers, median 6.5 x 15 px. Wildfire's standing box is 16 x 36
logical, pinned independently by `bpb_verify`, so the map view runs at

    6.5 / 16 = 0.406      15 / 36 = 0.417      ->  0.4115 map-px per logical

i.e. 2.430 logical per map pixel, the two axes agreeing to 3 %. The same trick
calibrates the debug-hitbox captures: there the Wildfire boxes read 42 x 94, so
2.618 px per logical. **Anything with a player in frame can be scaled this way.**

The map view's own legend, from the user:

| colour | meaning |
|---|---|
| grey bars | platforms |
| blue blocks | placeholders / interactables |
| yellow | other players — discard, but they set the scale |
| striped columns | BACKDROP. USER-CONFIRMED "not part of the map" — no collision |

`tools/mapkit/overlay.py` is the check that matters: `tools/map_shot.tscn`
renders Godot's map at exactly the real map's 1032 x 822, so the comparison is a
straight pixel diff. Current state **92.8 % covered, 97.8 % backed**. Re-run it
after ANY geometry change.

### What that loop caught, so it is not re-learned

- **Bounding boxes are the wrong primitive.** Stacked thin bars share one box
  that is mostly empty, so a fill filter throws the whole stack away. The
  emitter uses a SCANLINE decomposition: runs per row, merged downward only
  while their x-extent still matches.
- **The horizontal closing width was swept, not picked.** 1x12 gives
  92.53/97.82, 1x16 gives 92.90/97.83, 1x25 gives 93.56/**86.62** — the wide one
  bridges the gaps BETWEEN stacked stripes and precision falls off a cliff.
- **Minimum platform height is 6, not 12.** A one-way platform only needs its top
  surface, and the stairs beside the portal step down ~9 logical at a time, so a
  12 px clamp made consecutive steps OVERLAP into blobs.
- **Player markers sit ON the bars** and split them. Yellow is treated as
  unknown, not background, and closed across before labelling.
- **The transcribed ground is separate bars with GAPS**, not a continuous floor.
  Spawn points must snap to a real surface (`Room.surface_y_at`), and searching
  for the topmost surface over an x grabs a platform hundreds of px in the air —
  search DOWNWARD from the nominal y.

## The keys

Registered as named actions in `scripts/main.gd`, so the Input Map can still
remap them -- except the stats, which are no longer on keys at all (see below).

| Action | Key |
|---|---|
| Move / aim | Arrows |
| Crouch, or aim the Main weapon down | Down |
| Jump | Space or F |
| Drop through a one-way platform | Down + Jump |
| Fire the Main item | D |
| Fire the Blast | Hold Shift, then an arrow |
| Second item | S |
| Interact / pick up | A |
| Equip / unequip the selection | A, inventory open |
| Drop the selection | D, inventory open |
| Inventory | Tab |
| Character screen | C |
| Chat and admin console | Enter |
| Mute music / sound | M / N |
| Return to Home (placeholder) | H |
| Emotes | 1-9, 0 |
| Cycle render resolution (zoom) | V |
| Centre the camera on the player | B |
| Change a stat | Click / drag on its cells, Character screen open (not in a mission) |
| Set every stat to a mark | `/set mk N` in chat |
| Set the Elite Graveyard's turrets (left top bottom [right], 2 3 3 to 9 12 12 9 -- up to five more a side than the game makes; the optional right column sits by the thrusters and fires right; only before the last opening mech dies) | `/set turrets 4 7 7 4` in chat |
| Set how many top/bottom turrets fire homing missiles (0 to all of them; same window) | `/set seeking 4` in chat |
| Set how many side turrets (left and right together) fire the scattershot, the rest single shots (0 to all of them; same window) | `/set shotgun 2` in chat |
| Elite Graveyard rapid mode: dying (or the win's portal) restarts the fight with the mechs dead and the ship in; set turrets stay, and `/set` changes apply from the next round | `/rapid` in chat |
| Show or hide every health number on enemies and bosses (EGY, SC, Hive; saved) | `/numbers` (or `/numbers on`/`off`) in chat |
| List what a shell can use (optionally one slot) | `/wildfire items`, `/duskwing items second`; `/items` shows both |
| Scroll the chat (faded messages included, last 200 kept) | Ctrl+Up / Ctrl+Down |

Down is ONE KEY DOING TWO JOBS -- crouch on the ground, aim the Main weapon
downward anywhere -- and that has already caused one bug; see "Down is one key
doing two jobs".

## Read these first — do NOT re-derive what is in them

1. `docs/RESUME_HERE.md` — current state and every defect found so far with its
   evidence. Start here.
2. `docs/MEASUREMENTS.md` — movement, jump, room geometry, Blast arithmetic, the
   Frag section, Home art placement, and the one-way platform rules.
3. `docs/BPB_FORMAT.md` — the reverse-engineered sprite/animation format.
4. `docs/SHOTGUN_BLAST_RECONSTRUCTION.md` — evidence-ranked reconstruction and
   the materials list (which reference clip shows what).
5. `docs/ANIMATION_GUIDE.md` — how to wire new art in.
6. `docs/ESCHATON_CAPTURE.md` — Eschaton from the live client: every table, the
   client function behind it, what is hidden and why.
   `tools/mapkit/README.md` — the map-transcription toolchain and its palette,
   including `emit_hive.py` and how the Hive room's scale was pinned.
7. `scripts/player.gd`, `grenade.gd`, `blast.gd`, `shell_animator.gd`,
   `home_decor.gd`, `home_chest.gd`, `audio.gd`, `room.gd`, `bpb/*.gd`.
8. `scripts/room_camera.gd`, `interactable.gd`, `loading_screen.gd`,
   `map_overlay.gd`, `stat_bars.gd`, `character_ui.gd`.
9. `scripts/main.gd` — every key binding lives here, plus the toggles that are
   not world actions (mute, [H] recall, [V] resolution, [B] camera centring) and
   have to keep working with the inventory open. `scripts/view_notice.gd` and
   `dps_counter.gd` are the two bottom-right readouts.
10. `scripts/item_data.gd` and `item_database.gd` — every item, its modifier
   schema, and the `forms` mechanism that pins the two exotic Blasts to the only
   configurations the reference captures show.

## Verification — run before claiming anything works

```bash
godot --headless --path . --script res://tools/bpb_verify.gd
```


```bash
godot --headless --path . res://tools/items_verify.tscn
```


```bash
godot --headless --path . res://tools/chat_commands_verify.tscn
```


```bash
godot --headless --path . res://tools/soidal_verify.tscn
```

The Skein. The middle block is a FOOTAGE REGRESSION -- it re-asserts the damage
boxes measured off both of the user's debug-hitbox captures against the boxes the
rig actually holds:

```bash
godot --headless --path . res://tools/skein_probe.tscn
```

The Warp, and the Duskwing shell contract. `warp_probe` drives the real scene:

```bash
godot --headless --path . res://tools/warp_probe.tscn
```


```bash
godot --headless --path . res://tools/duskwing_verify.tscn
```

And the drift check between the runnable copy and the commented source, which is
now a checked-in tool rather than a described one:

```bash
python3 research/tools/strip_comments.py
```


```bash
godot --headless --path . res://tools/chest_verify.tscn
```


```bash
godot --headless --path . res://tools/audio_verify.tscn
```


```bash
godot --headless --path . --quit-after 180
```

`items_verify`, `chat_commands_verify`, `soidal_verify`, `chest_verify` and
`audio_verify` must run **as scenes**, not `--script`: they reference
autoloads, which do not resolve in script mode.

Behaviour traces, synthetic input against the real controller:

```bash
godot --headless --path . res://tools/frag_trace.tscn
```


```bash
godot --headless --path . res://tools/blast_gate_trace.tscn
```


```bash
godot --headless --path . res://tools/blast_lock_trace.tscn
```


```bash
godot --headless --path . res://tools/edge_drop_probe.tscn
```


```bash
godot --headless --path . res://tools/bomb_jump_probe.tscn
```


```bash
godot --headless --path . res://tools/blast_jump_probe.tscn
```


```bash
godot --headless --path . res://tools/travel_verify.tscn
```


```bash
godot --headless --path . res://tools/camera_probe.tscn
```


The suites added since the last hand-off. Same shape: headless, exit non-zero
on failure.

```bash
godot --headless --path . res://tools/pickup_equip_probe.tscn
```


```bash
godot --headless --path . res://tools/ammo_probe.tscn
```


```bash
godot --headless --path . res://tools/air_jump_probe.tscn
```


```bash
godot --headless --path . res://tools/interactable_focus_probe.tscn
```


```bash
godot --headless --path . res://tools/interactable_reach_probe.tscn
```

Taking a hit. Almost every constant in it is DECOMPILED, and the probe names
the source of each one:

```bash
godot --headless --path . res://tools/hurt_probe.tscn
```


```bash
godot --headless --path . res://tools/ground_focus_probe.tscn
```


```bash
godot --headless --path . res://tools/mute_probe.tscn
```


```bash
godot --headless --path . res://tools/chat_focus_probe.tscn
```


```bash
godot --headless --path . res://tools/map_live_probe.tscn
```


```bash
godot --headless --path . res://tools/blast_facing_probe.tscn
```

The suites this block predates, in one run each. `items_verify` and
`chat_commands_verify` above are the two that grew most; these are the rest of
what has to be green before anything is claimed.

```bash
godot --headless --path . res://tools/implant_verify.tscn
godot --headless --path . res://tools/damage_verify.tscn
godot --headless --path . res://tools/training_dummy_verify.tscn
godot --headless --path . res://tools/tooltip_modifier_verify.tscn
godot --headless --path . res://tools/egy_verify.tscn
godot --headless --path . res://tools/hive_boss_probe.tscn
godot --headless --path . res://tools/hive_decor_probe.tscn
godot --headless --path . res://tools/fall_probe.tscn
godot --headless --path . res://tools/emote_probe.tscn
godot --headless --path . res://tools/hud_health_probe.tscn
```

The Blast throw, the down-aimed jump and the two view controls -- the three
newest, and each one exists because a check that looked green was not testing
what it claimed:

```bash
godot --headless --path . res://tools/blast_throw_probe.tscn
godot --headless --path . res://tools/down_fire_jump_probe.tscn
godot --headless --path . res://tools/view_controls_probe.tscn
```

The Hive portal, its MISSION panel and the boss room behind it. The panel
checks are a FOOTAGE REGRESSION -- they re-assert the exact line breaks in the
user's two reference portal captures, which is the only measurement those
captures can give at unknown zoom.

```bash
godot --headless --path . res://tools/hive_verify.tscn
```

Not pass/fail -- prints the stat -> px/s and stat -> apex table straight from
the controller. Re-run after ANY change to the movement or jump mapping.

```bash
godot --headless --path . res://tools/movement_curve_probe.tscn
```

Slot audits: dumps every item in a slot to JSON and renders each icon through
the same path the inventory uses, for comparing against the wiki.

```bash
godot --path . res://tools/slot_audit_export.tscn --slot=body
```

Art reconnaissance on any .bpb set -- clip names, authored sizes, and the
ORPHAN sprites no clip references (which is where both starfields and the whole
Home wall tileset were hiding).

```bash
godot --headless --path . res://tools/set_names.tscn --art-set=lobby
godot --headless --path . res://tools/lobby_bounds_probe.tscn --art-set=lobby
godot --headless --path . res://tools/lobby_orphan_probe.tscn --art-set=lobby
```


```bash
godot --headless --path . res://tools/platform_probe.tscn
```


```bash
godot --headless --path . res://tools/fire_trace.tscn
```

Visual sheets need a real renderer, so **no** `--headless`. They write to
`artifacts/`:

```bash
godot --path . res://tools/home_shot.tscn
```


```bash
godot --path . res://tools/chest_shot.tscn
```

`skein_sheet` photographs every authored Skein frame with its own damage boxes at
4x on black; `skein_shot` photographs the same attacks through the REAL
controller in Home with `debug_draw_hitbox` on, which is what makes a capture of
this build directly comparable with a capture of the original. `--item=` picks
any Skein in the series, and the shot lands on the swing's fullest tick, which is
read off the state rather than hardcoded -- the standard families peak on
authored frame 2 of four, the Motley on frame 3 or 4 of six:

```bash
godot --path . res://tools/skein_sheet.tscn
godot --path . res://tools/skein_shot.tscn
godot --path . res://tools/skein_shot.tscn --item=motley
```


```bash
godot --path . res://tools/fx_compare.tscn --fx-mode=frag
```


```bash
godot --path . res://tools/frag_ingame_verify.tscn
```


Map work. `map_shot` writes Godot's map at the real map's exact pixel size and
`overlay.py` diffs the two; `prompt_shot` stands the player on each travel point
so the outline and prompt are checked by eye, not assumed:

```bash
godot --path . res://tools/map_shot.tscn
```


```bash
<venv>/bin/python tools/mapkit/overlay.py
```


```bash
godot --path . res://tools/prompt_shot.tscn
```


```bash
godot --path . res://tools/eschaton_shot.tscn
```

`hive_shot` stands the player at the Hive portal and then in the boss room, so
the MISSION panel, the green box and the `[A] Enter` prompt are checked by eye:

```bash
godot --path . res://tools/hive_shot.tscn
```

`hurt_shot` photographs the hit reaction through grounded recovery and later
frames in the still-active 1500 ms i-frame window -- the pose, white flash and
red figure:

```bash
godot --path . res://tools/hurt_shot.tscn
```

`fx_compare` also takes `--fx-mode=shotgun|blast|poses|blend`. Other tools:
`home_art_export` (renders every `home` clip as a template), `hud_icon_verify`,
`ui_banner_verify`, `input_edge_probe`, `blast_carry_probe`, and the data probes
`frag_probe`, `throw_action_probe`, `home_art_probe`, `icon_size_probe`.

**The screenshot tools cannot press keys**, but `Input.action_press` can — that is
how the traces work.

## When the user sends a capture — exactly what to do with it

This whole pipeline exists and works. Do NOT rebuild it, and do NOT start by
guessing at pixel scales.

### Step 0 — address the file with a GLOB, always

macOS screen-recording filenames contain **U+202F narrow no-break space**
before "PM", not U+0020. An exact-quoted path typed with a normal space points
at a file that does not exist: `cp`, `cat`, `stat`, `mdls` and AVFoundation all
fail while `ls -la <dir>` lists it happily. Three passes and a user Mac reboot
were spent misdiagnosing this as a wedged `mediaserverd`, then iCloud
placeholders, then `.mov` vs `.mp4`. All wrong.

```bash
SCRATCH=<your scratchpad>
cp ~/Desktop/Screen*2026-08-20*8.34.12*.mov "$SCRATCH/clip.mov"    # GLOB
printf '%s' "$f" | xxd | head -3     # confirms the bytes if ever in doubt
```

Work from the ASCII-named copy. `TemporaryItems` really does clear fast — copy
out of it in the same turn the user sends it.

### Step 1 — decode check, and read the real timestamps

```bash
swiftc -O tools/video_frames.swift -o "$SCRATCH/frames"
"$SCRATCH/frames" "$SCRATCH/clip.mov" "$SCRATCH/out" --stride 60 --max 10
```

Timestamps come from the sample table. **Never time anything by frame count
divided by an average fps** — these captures are variable rate and that error
inflated a measurement by 25% in the eighth pass.

### Step 1b — when the CAMERA MOVES, read the HUD instead

`tools/track_static_camera.swift` needs a fixed camera. When the capture pans,
`tools/video_region_trace.swift` reads fixed screen rects per frame instead --
and the HUD does not scroll, so a rect over the HP bar dates every hit to the
frame:

```bash
swiftc -O tools/video_region_trace.swift -o "$SCRATCH/region"
"$SCRATCH/region" "$SCRATCH/clip.mov" --out "$SCRATCH/hp.csv" --rect 150,285,180,20
```

It emits mean RGB plus a changed-pixel count against the previous frame, per
rect. Find the event there first, then dump only those frames.

### Step 2 — track the player

The Home hub has a STATIC camera, so the player is the only large mover and
frame differencing finds them. Eschaton's camera follows, so this only works on
Home (or any fixed-camera scene).

```bash
swiftc -O tools/track_static_camera.swift -o "$SCRATCH/track"
"$SCRATCH/track" "$SCRATCH/clip.mov" --out "$SCRATCH/t.csv" --ymin 260 --ymax 1900
```

`--ymin/--ymax` exclude browser chrome and the dock/chat strip. Output is one
row per frame: `frame, pts_ms, cx, cy, changed`. Filter to rows with
`changed >= ~2500` so effects and the chat log do not drag the centroid.

### Step 2b — when the camera is LOCKED to the player, track the CAMERA

`track_static_camera` needs a fixed camera and `video_region_trace` reads fixed
screen rects; neither helps when the camera follows the player exactly, which is
what a mission map and most of Home do. In both Skein hitbox captures the
player's screen position never moved at all -- x pinned to 622 for seven seconds
of attacking -- so screen position carried NO information about world motion.

**Recover the camera instead, and the player's world motion falls out of it.**
Correlate each frame against the PREVIOUS one over a strip of background, take
the best integer shift with a parabolic refine, and accumulate. The accumulated
shift is the camera's motion, and with a locked camera that IS the player's,
negated. 52 samples of it fitted the caster's spin to rms 2.1 px and gave
gravity to 0.2% between the rise and the fall.

**THE TRAP IN IT, and it cost a round trip: a REPEATING background aliases.**
Correlating over Home's one-way steps, whose pitch is 163.67 video px in that
clip, produced clean-looking results that jumped by exactly one pitch --
`-67` to `+101` -- because a shift of one pitch matches as well as none. Two
fixes, and use both: correlate frame-to-frame with the search range clamped to
what one frame can plausibly move (+/-25 px), and pick a strip of background with
NO repeating structure in it. The Skein numbers came from x[240,520], the wall
with the pictures and the stairs on it, not from the ledges.

### Step 3 — get the pixel scale from GRAVITY, not from guesswork

Fit each jump arc to `y = a + b·t + c·t²`. Then `g = 2c` in video px/s² and the
launch is `-b`. Gravity is a fixed game constant, so:

    scale (video px per logical px) = fitted_g / 655.0

655 is this project's established gravity (`gravity = 660`, and the docs' own
independent fits gave 650.5 / 648.1 / 656.3).

**This is the method's self-check.** In the thirty-fourth pass two different
clips fitted 1718.0 and 1710.1 px/s² — agreeing to 0.5%. If two clips disagree
on gravity by more than a couple of percent, something is wrong with the
tracking and the numbers must not be used.

Fit the ARC, do not read the apex: a ceiling or platform can clip an apex, and
the parabola fit is robust to that as long as the free-flight part is included.
Typical quality: ~50 samples, rms 1.7–8 px.

### Step 4 — convert, then compare against the build

```bash
godot --headless --path . res://tools/movement_curve_probe.tscn
```

prints this build's stat → px/s and stat → apex straight from the controller.
Compare like for like. Run speed: filter to ground-level frames only (so jumps
do not pollute it) and least-squares a ~0.5 s window of `x(t)`.

### The two captures currently being asked for

**A) A Wildfire jump at Jump Height 22** — flat ground, jump key HELD through
the rise.

This exists to settle a genuine contradiction. The user states base is correct
and only Mk VI is too high. The thirty-fourth pass's fit
(`launch = 230.33 + 2.3615 × stat`) extrapolates to an apex of **62.8 px** at
stat 22, but the old code carried **87.3 px** as a MEASURED base.

- apex ≈ 63 px → the fit stands, base really was too high, nothing to change.
- apex ≈ 87 px → the fit is wrong. The most likely reason is that jump tables
  are **per-shell**: `charDesc_->jumpspeed_` is a per-character-description
  array, and one of the two source clips was explicitly a different shell, so
  the fit may be mixing two curves. In that case re-fit from Wildfire-only
  clips.

Either outcome is a two-constant change: `jump_launch_offset_px` and
`jump_launch_per_point` in `scripts/player.gd`.

Movement needs no such capture — its own fit reproduces base to 0.4%, and a fit
from the two measured points alone predicted base to 2%.

**B) A Soidal shot in flight** — sustained fire, horizontal, across open space,
dark background, camera still.

Replaces `projectile_jitter_deg = 4`, the last labelled guess in that weapon.
The MECHANISM is decompiled and correct; only the magnitude is invented.
Measure the angular spread of shots at distance (the spread only becomes
readable after the shots have travelled), the same way the Shotgun's measured 6
was obtained. `tools/soidal_jitter_probe.tscn` already asserts the distribution
shape and has `FOOTAGE_MEASURED_STD_DEG` / `FOOTAGE_MEASURED_RANGE_DEG`
constants sitting at `null` waiting for the real numbers — filling those in
turns it into a real footage-regression test.

### Ask for the right KIND of capture

A debug-hitbox capture settles collision, the map view settles layout, a clean
unoccluded capture settles panel geometry, a fixed-camera Home clip settles
movement. Say which and why. Guessing at visuals has cost this project several
round trips and every one is written down here.

## Settled facts — do NOT re-derive these

`.bpb` is **raw Protocol Buffers** (the client ships `libprotobuf-8.dll`). A full
GDScript parser lives in `scripts/bpb/`. Schema and evidence in `docs/BPB_FORMAT.md`.

- Authored in **Spriter**; one complete part list per frame, **66 ms/frame**.
- Coordinates are **atlas pixels = 2x logical**. Origin at the **feet**, **+Y down**.
- `Part.x/y`, `Part.scale_x/y`, `Point.x/y` are **zigzag sint32**; `Part.angle`
  and `Part.alpha` are plain.
- Part transform is `translate * ROTATE * SCALE`, scale in the part's own frame —
  `Transform2D.scaled_local()`, **not** `.scaled()`.
- Part **field 13 is the part's BLEND MODE** -- absent is BLEND, 2 is ADD. It is NOT
  z-order; parts draw in list order. VERIFIED against the Eschaton capture's own
  frame elements (see `docs/BPB_FORMAT.md` section 9). It marks portal glows,
  chests and lobby props, never the FX or weapon clips.
- **Standalone FX clips are additive; character clips are not.** Weapon actions
  carry their FX baked in and are drawn **unmodified**.
- Shell codenames: **`soldier` = Wildfire**, `assassin` = Duskwing, `heavy` =
  Ironclad, `fabricator` = Fabricator.
- **THE RIG USUALLY ALREADY CONTAINS THE ANIMATION YOU ARE ABOUT TO BUILD.**
  Before compositing an effect over a locomotion pose, dump the shell's states
  and LOOK at them. `assassin` carries finished warp states (10 and 12) with the
  body, the trail and the burst ring all baked in; a pass that did not look built
  the warp out of three pieces and got all three wrong. Render before you decide.
- **How to render a clip outside Godot, for comparing against footage.** Parse
  `base.m.bpb` as raw protobuf, take `Page.sprites` in file order for the sprite
  table, then for each part: `world = rotate(angle/10) * scale(pct/100) *
  (sprite.offset + pixel) + part.xy`, all times `0.5` for atlas -> logical, with
  `facing` as an x flip on the outside. The atlas pages are **`base.m0.<page>.png`**
  -- there are FOUR of them; a pass that loaded only `base.0.*` and `base.1.*`
  got silent blank renders and nearly abandoned the method. Apply the clip's own
  character map (`empty` for the Duskwing) or you draw Spriter's placeholder head.
  This is what confirmed the warp states against the footage frame for frame, and
  it is implemented and runnable at **`tools/bpb_render.py`**:

      python3 research/tools/bpb_render.py --list assassin
      python3 research/tools/bpb_render.py assassin 10 warp.png empty

  It also reports each frame's art bounds in logical px, which is how the 33.0
  idle height that condemned the old 42-tall body box was read.
- **Duskwing's body box is 14 x 32 standing, 14 x 21 crouched** -- corrected from
  18 x 42 / 18 x 28, which came from the 1.5 scale error above. Four independent
  sources agree on ~32 tall: two captures at their true scales, the authored idle
  ART (33.0 logical tall -- a 42-tall box on it is impossible), and the authored
  locomotion vul box (32.5). Wildfire calibrates the relation: `soldier` idle art
  is 38.0 tall against its established 16 x 36 box, so a box sits about 2 px
  inside its art.
- `soldier` has **69 states**. Select states **by index**. **State 0 is not the
  idle** — it is the Home dispenser's hovering preview. run = 4, idle = 1,
  crouch = 2.
- **Named soldier state families are WEAPONS, not actions**: `repeater`,
  `krepeater`, `srepeater`, `stonebow`, `arblast`, `bthrower`. Each has a
  `loot-<name>` item clip. The Shotgun uses `arblast`; **`bthrower` is the Bomb
  Thrower weapon** and carries its own baked magenta projectile streak.
- **The Frag throws with the unnamed param-32 family (soldier 12-18)**, 264 ms,
  release at 132 ms, registered as `wildfire/fire/generic/*`.
- The seven-pose flag layout is the same for every family: **-1, 12, 23, 4, 15,
  7, 29** = air_forward, air_up, air_down, ground_forward, ground_up,
  crouch_forward, crouch_down.
- `blastx` is **directional**: rotate onto the cast direction, one clip per
  damage component, pair states 0 and 2 by lane.
- Draw order: room 0, Home decor 1-4, Blast cluster 5, grenade 8, player 10,
  projectiles 19-20, ground items 100. **Home decor z must be positive** — the
  Room's own `_draw` paints the background at z 0, so negative children hide
  behind it.
- **Clips whose only state carries `flags = 1` must be pinned BY INDEX.** A
  name+flags lookup silently finds nothing. This has bitten three times: the
  shell aura, `fx/frag`, `fx/frag/explode`.
- Icons draw at **authored logical size** (`bounds * atlas_scale()`), shrinking
  only to fit their slot. A 1.0 cap treats atlas px as logical px and doubles
  every small icon.
- The Frag's charges are the existing **`energy`** stat behind the "4/4" readout,
  pooled as `charges + the ammo boost`. Not a separate counter.
- **Home and Eschaton always keep health and Second ammo full**
  (`Room.HUB_MAPS`). Entry refills both synchronously, later loss is restored
  while the player remains there, and Second throws spend nothing. Missions
  preserve ordinary damage and ammo consumption.
- **One-way platforms**: grenades land from above and pass from below, EXCEPT a
  Frag thrown with **Down held**, which falls straight through
  (`Grenade.ignores_one_way_floors`). **Projectiles must mask layer 1 only** —
  `0b11` stops shots dead on one-way floors. **Probe the floor with three rays,
  not one** — a single centred `RayCast2D` misses whenever the caster's centre
  hangs past the platform edge, which refuses the Down + Jump drop.
- **`WorldInput` is a bitmask of `1 << CINPUT`, and here is the table.** Every
  `handleInput` in the decompile switches on these and nothing had decoded them.
  DECOMPILED from `enum ClientInput`:

  | bit | input | | bit | input |
  |---|---|---|---|---|
  | 0x001 | LEFT | | 0x040 | SEC |
  | 0x002 | RIGHT | | 0x080 | INTERACT |
  | 0x004 | UP | | 0x100 | HOME |
  | 0x008 | DOWN | | 0x200 | SHIFT |
  | 0x010 | JUMP | | 0x400 | DASHLEFT |
  | 0x020 | MAIN | | 0x800 | DASHRIGHT |
  | | | | 0x1000 | DASHUP |
  | | | | 0x2000 | DASHDOWN |

  The four DASH bits are the WARP, already resolved to a direction before the
  action sees them -- which is why `FlailAttackAction::handleInput` reading
  `hit != 0x800 && hit != 0x400` is exactly "a side warp cancels the swing", and
  why the spin also ends on 0x2000 after handing off to the dive pose.
- **Sound names mirror animation names.** `assets/sfx/pc/<shell>/<family>.ogg`
  covers every weapon family, so a weapon's firing sound is its
  `action_animation_family`. The Frag explosion is named for its **.bpb clip**
  (`fragx`), NOT its registry key (`fx/frag/explode`).

### The UI atlas, and how the Character screen is built

`tools/sprite_export.tscn` cuts every sprite rect out of a set and flags the
orphans — **105 of the `ui` set's 145 are orphans, and the whole Character screen
is among them**. Nothing found by clip name; look in `BpbDocument.sprites`.

- Cell fill is the stat's **3 x 13 solid bar** (index 2 of `StatBars.ROW_SPRITES`),
  SHEARED into a parallelogram at a constant lean of **8/17 of the cell height**,
  taken from sprite 139's own baked slant. Indices 0 and 1 are complementary
  TRIANGLES, not fills — MEASURED, sprite 59 spans the full width at y=0 and one
  pixel at y=12. Filling with index 0 puts a diagonal staircase through every
  lit cell.
- Empty cells are sprite **138**, a translucent dark parallelogram — MEASURED, no
  pixel in it reaches alpha 200.
- Row icons are 17 x 17 silhouettes drawn PLAIN WHITE. The captures tint only the
  cells.
- Eight hue pairs, one per stat; the measured RGB table is in `stat_bars.gd`.
- The panel body is the `ui` set's checker; the black tab with the diagonal cut is
  sprite **97**, used twice — upright at the top-left under CHARACTER and through
  half a turn hanging off the bottom-right.

### The Home wall tileset

All orphans in the `home` set. **221** the banded run, **219** the corner,
**205** a T-junction, **72** and **158** 64 x 16 strips. 32 atlas px = 16 logical
= one wall thickness. 219's cut-away is its TOP-LEFT quarter and the cut belongs
on the side the runs CONTINUE toward, i.e. the inside of the turn.

## Measurement traps that have already cost round trips

**0. SCALING A CAPTURE BY ANYTHING BUT THE MAP IS GUESSWORK, and it has now been
wrong three separate ways.** Every "capture px per logical px" figure in this
project used to come from assuming something else, and each assumption failed:

| the assumption | what it gave | the truth |
|---|---|---|
| "the frame's full width IS the 1280 logical canvas" | `duskwing_hitbox.png` = 1.5 | **2.005** -- the layout runs off BOTH edges, so 1919 px shows ~957 logical px |
| "the green debug body box IS `duskwing_standing_size`" | 2026-09-01 clip = 1.125 | **1.500** |
| template-matching one capture into another | 2026-09-02 clip = 1.496 | **2.000** -- the search range did not even reach the right scale |

**Use the Home map's own geometry. It is exact and it assumes nothing:** the main
platform is `Rect2(191, 313, 449, 16)`, the main roof's inner face is `y=152`,
the floor's is `y=568`. Read those lines off the capture with a Sobel/edge
profile down a clean column and across a clean row; three independent gaps that
agree to 1% mean you have the scale. Two minutes of work, and it would have saved
this project two full passes and a wrong constant that had been shipped for days.

**Then CROSS-CHECK it against something nothing was fitted to.** The one that
settled the warp: the same body track had the caster WALKING at 165.8 logical
px/s, which through this file's own movement map is a Movement stat of 35.7 --
and Duskwing MK II's Speed stat is 35, i.e. 164.5 px/s. A 1% match on a number
the measurement never touched. Gravity and terminal velocity are the other two
free rulers (656.13 and 381.47, both decompiled).

**0a. A capture's filename contains U+202F, not a space.** See the top of "Open
and unverified". Three passes and a Mac reboot were spent on this. Address
captures with a GLOB.

**0b. A GDScript parse error looks exactly like a hang.** Godot loads no root
node, prints the error to STDERR only, and then idles forever; stdout is
block-buffered through a pipe so even checks that already ran show nothing. It
cost stalled multi-minute runs THREE times this session, every time from type
inference on an untyped value:

    var x := some_untyped_array[i]        # Variant -> cannot infer
    var y := node._messages.size()        # untyped field -> cannot infer
    const K = null                        # Nil, then fails on float maths

Annotate the type (`var x: String = ...`). And when a probe produces NO output
at all, read stderr on its own FIRST:

    godot --headless --path . res://tools/x.tscn 2>&1 >/dev/null | head

**0c. `main.tscn` inside a probe is SLOW, not fatal** -- and this entry used to
say "hangs headlessly", which is no longer true: `view_controls_probe` stands the
whole scene up headlessly and finishes green. What it costs is the Room, the
entire Eschaton decor layer and the loading screen coming up on every run, so it
takes tens of seconds where a stubbed probe takes one.
Use it only when the thing under test IS the assembled scene -- the camera
against a real map, a HUD node's position against another HUD node. Everything
else builds the one script under test over a bare Node, the way `mute_probe`,
`chat_focus_probe` and `map_live_probe` do, with stub room/player scripts where
needed. `main.gd`'s `_enter_tree()` is what registers the input map, so a probe
that asserts anything about `InputMap` must attach it either way.

**0d. A BpbSprite with no `play_state_index()` draws NOTHING, silently** -- no
error, no missing-art report. The whole Eschaton decor layer came back empty
over a correctly-tiled backdrop because of this one missing call.

**0e. Anything gated on a raw `Input.is_key_pressed()` is invisible to a grep
for actions** -- and unreachable in a headless probe, since no key is ever
physically held. The map opened while typing the letter O for exactly this
reason. If a behaviour can only be reached that way, assert it against the
SOURCE and say so in the check's name.

**0f. When an interactable gains art, re-measure its `hover_rect` off that
art.** Needed twice now: `HOME_TUNNEL_RECT` and then `ESCHATON_POD_RECT`, both
USER-REPORTED as looking wrong because the box was still the blockout cell that
stood in before the art existed.


0. **The reference clips are VARIABLE frame rate. Never divide a frame count by
   the average fps.** `clip_1,786,807,191,785.mp4` stalls for 2.47 s two frames
   in, so its average reads 48.2 fps while the part that matters runs at 60.1 -
   every duration measured off the average comes out 25 % too long, which is how
   the Blast's 462 ms control lock briefly became 600 ms. `clip_1,786,577,861,607.mp4`
   is worse: a 109 s stall drags its average to 2.97 fps. Read per-frame times
   from the MP4's own `stts` sample table (parse `moov/trak/mdia/minf/stbl/stts`
   against `mdhd`'s timescale) and sum them across the window you care about.
   OpenCV's `CAP_PROP_POS_MSEC` is close but noisier, and `CAP_PROP_FPS` is the
   average and is the trap. The *active* regions of every capture so far run at a
   true 59.9-60.1 fps, i.e. one video frame per physics tick.

1. **Never measure the Blast lift from the character's silhouette.** The pose
   extends the legs downward about as much as the body rises. Track the green HUD
   readout pinned above the character — the small one that rides the character,
   NOT the large static "80/80" in the corner, which keys the same green. **Track
   its x as well as its y.**
2. **Fit the APEX, never the assigned constant.** Gravity is skipped on the tick
   an impulse is applied, because the gravity branch is guarded by
   `not is_on_floor()` and that still reports the previous move.
3b. **`await get_tree().physics_frame` TWICE advances TWO ticks, and a helper that
   does it silently halves your sampling rate.** The entry below rightly says one
   await can return with no `_physics_process` having run, so probes in this repo
   use two. But a `_tick()` helper built out of two awaits is a 2-tick step, and
   `skein_probe` measured the Skein's 16-tick attack cycle as an 8-step one --
   `[0,2,2,3,3,2,2,0]` instead of `[0,0,0,0,2,2,2,2,3,3,3,3,2,2,2,2]` -- which
   looks exactly like a real 8-tick animation and not like a measurement error.
   **Prime the phase ONCE with a single await, then use ONE await per tick.**
3. **Synthetic input is one tick early.** MEASURED in `input_edge_probe`:
   `Input.action_press` raises `is_action_pressed` on the same tick but
   `is_action_just_pressed` on the **next**. `Input.parse_input_event` is worse
   headless — 37 ticks of flush latency.
4. **Masked template matching lies on transparent templates.** OpenCV's
   `TM_CCORR_NORMED` with a mask returns scores above 1 — and once 3e38 — when
   the template is mostly transparent. It put two Home pieces in completely wrong
   places at "0.99". Match an **opaque sub-region with TM_CCOEFF_NORMED** and
   cross-check several patches; four patches of `home.living` all agreeing on one
   offset is what confirmed that placement.
5. **A "what moves in the reference?" search finds the player.** Temporal-variance
   searches for animated scenery returned the character walking around. Mask the
   player or use a clip where they stand still.
5. **Measuring an icon or a chest off the HUD needs a per-item window.** Every
   slot has a label above and a key hint below; a band across the strip reports
   the label's width, and a taller band merges neighbours into one blob.
6. **Identify an action by its duration and emit time, not its name.** Diff the
   character against an idle reference to find the pose's first and last frame.
   The Frag's throw was wrongly assigned to `bthrower` on a name match.
7. **A `Control`'s `_draw()` only runs on `queue_redraw()`.** World-space prompts
   drawn by the UI need their own `_process` poll — walking up to a chest touches
   no PlayerStats signal, so the prompt never appeared until something else
   forced a redraw.
8. **When testing through the real controller, honour its own rules.** Two audio
   checks failed because a Frag was thrown 20 ticks after the Shotgun, and the
   400 ms gun action correctly blocks the throw.
10. **A screenshot is not a data source when a public table exists.** Slots and
    steps were once solved backwards out of one marked-up capture, producing
    MAX HP 5 x 2.8 and SPEED 4 x 0.7. Those reproduced that screenshot and
    nothing else. The wiki table is authoritative; the fractional steps should
    have been the tell that the MODEL was wrong, not the game odd. The capture
    also could not be shell boosts alone — five full tiers of HP is 130 and it
    read 150, above what boosts can reach — because the panel there carried gear.
11. **Colour-key thresholds must be verified against the source image, not
    trusted.** Seven "wall columns" 130-240 logical wide were emitted from the
    map's mid-grey band; a cross-section of open sky showed nothing above
    luminance 140, i.e. the band was merging BACKGROUND into slabs. Cross-section
    before believing a mask.
12. **`add_child` runs `_ready`.** Set a node's position BEFORE adding it if
    `_ready` reads that position — every chest keyed its saved stash at (0,0)
    otherwise, so all eight shared one entry.
13. **Deferred calls can be superseded.** `_point_player_spawn` is deferred, so a
    second map build lands before it runs; it must ignore anything that is no
    longer `current_map`.
14. **A CanvasLayer Control draws in SCREEN space.** Anything positioned from a
    world object needs `get_viewport().get_canvas_transform()`. Home's camera is
    pinned so the two coincide there and the bug hides.
15. **Map-relative constants must follow the map.** `reset_below_y` was a flat
    760, tuned for Home's 720-tall canvas, so every position in Eschaton read as
    "fell out of the level" and reset the player on arrival.

## WHAT THE USER HAS HAD TO CORRECT, and what each one means next time

This section exists because every item in it was a REPEAT of a mistake the file
already warned about, or a mistake worth warning about now. Read it before
touching art or shipping anything visual.

### 0. "Still feels wrong" may mean the build never reached the user

Four passes of warp work were pushed to a branch while the user's local clone sat
on the branch's FIRST commit. "The warp still feels very slow" described code
three commits old, and a pass spent a long time hunting for a defect in code the
user had never run. **When a report does not match what the code now does, get
the user to print `git log --oneline -1` before theorising.** Cloud sessions push;
they cannot pull to the user's machine, and nothing in this project is on `main`.

### 0b. Godot is NOT reachable from a cloud session

github.com is blocked by the egress policy, so there is no engine to run and
`tools/*_probe.tscn` cannot be executed. Probes written in such a session are
**updated but unrun** -- say so plainly rather than implying a green suite. What
IS available: python with opencv/numpy for frame analysis, the whole `.bpb` +
atlas pipeline re-implemented in python, and a comment-stripping equivalence
check between the two script trees. Use those and report exactly what was and
was not verified.

### 1. A statement is not a bug report

"projectiles dont dissapear once they hit the player" was a DESCRIPTION of the
real game. A pass read it as "they fail to disappear, make them disappear",
added `queue_free()` on contact, and inverted a rule the build already had
right. It took two passes to undo.

**Before treating a sentence as a defect, check whether the build ALREADY
matches it.** If it does, the sentence is telling you what the game does.

### 2. Do not ship a proxy for the asset

Asked for the room's art, an earlier pass cropped it out of a gameplay VIDEO --
twice. The first crop carried a player's custom purple skin and was wrong about
every colour; the second was still just pixels from a recording. USER-REPORTED:
"bruh, you gotta use the actual textures", and then, when the point had still
not landed, "**the bpbs files DICTATE where the textures go, but the textures
themselves are in the pngs, specifically the sc pngs**."

That is exactly how the pipeline works and it was already implemented:
`BpbSprite._draw()` resolves `part.sprite` -> `SpriteRect` -> `BpbLibrary
.get_page(set, page)` and cuts the region out of the atlas PNG. A video frame is
never the answer when the atlas is sitting in `assets/texture`.

### 3. VERIFY BEFORE SHIPPING, and find a way to verify

Three broken pages went out in a row -- every sprite drawing its whole
spritesheet, a room that was one wrong attribute away from working -- because
nothing was ever rendered and looked at first.

The preview pane only loads files INSIDE the project folder and only up to a few
hundred KB. That is a real constraint and it has a real workaround: build a
REDUCED copy (downscale the sheets; the layout is unchanged because the geometry
lives in CSS/attributes, not in the image size), open that, screenshot it, then
ship at full resolution. For a mechanism you are unsure of, build a two-case A/B
page and look at both.

**That workaround caught a wrong fix.** Nested `<svg overflow="hidden">` does
not clip in that renderer; the A/B test showed both cases drawing all 8 frames.
The working mechanism is CSS `background-position`.

### 4. BPB clip NAMES are not evidence. Render them and look

One of Hive's own clips is named for the wrong thing, and one convincing early
match was still the wrong member of the family:

    sc.sliver   is the SHARD    (pointed lens -- shard's silhouette is round)
    sc.shard #1 was the false residue pick; sc.sliverx is the full-size patch

USER-REQUIRED: "**Make sure u put the right ones in double check**". Both were
settled by zooming a capture, not by reading the list. `sc.hive` is likewise NOT
Hive -- it is a coral growth -- and `scboss.*` is Star Cathedral's END boss
(`bossbody` is 993 x 942), not this one.

### 5. The two BPB unit traps, which have now cost two hangs and one dead export

- **`atlas_scale()` is 0.5.** `BpbLibrary.frame_bounds()` reports ATLAS px while
  a BpbSprite DRAWS at logical scale. Size a render viewport in atlas units and
  every clip with a large authored offset lands off-screen -- which is why an
  export produced empty PNGs for `arch`, `warch`, `mbg2` and the rest while
  `mledge96`, whose offset is small, happened to survive.
  `BpbContent.authored_bounds()` / `centre_offset()` do the halving in ONE place.
- **`BpbDocument.Frame` has `time_ms`, NOT `duration_ms`.** The state carries
  `duration_ms`; the frame carries its own start time. Reading the wrong one
  throws inside an `await` loop and leaves the export hanging with no output.

**Any export tool must be driven from `_process()` with `--quit-after` as a
backstop.** An `await`-chain in `_ready()` that hits a script error never
reaches `get_tree().quit()`.

### 6. AUTHORED BOUNDS INCLUDE THE GLOW

`sc.mledge96`'s authored box is 86.8 x 51.5, but the ledge you can stand on
inside it is only **61.5 x 31.5** -- the rest is soft glow. Fitting the AUTHORED
box to a hitbox therefore shrinks the visible piece to about 70%, which is what
"it's way too small" meant and why one "fix" did not fix it.

Measure the OPAQUE core (alpha > 170) and fit that. And beware merging bounds
across frames: `mledge96` merges to 99.1 wide because its glow drifts sideways,
so a cell sized from the merge and then centred is wrong twice over.

### 7. Rotate art about the SHAPE, not about the sprite's origin

A BpbSprite's origin is wherever the clip authored it, which for `sc.sliver` is
nowhere near its middle. Rotating the sprite swings the art round in an arc. Put
a pivot Node2D at the thing's centre and rotate that.

### 8. Keep tools out of the game

USER-REQUIRED: "**Make it a seperate thing from the game I dont want it to
change godot files**". The HTML bench lives outside the repo entirely. Temporary
export tools go in `tools/`, get run, and are DELETED in the same turn -- check
`md5 scripts/room.gd scripts/hive_boss.gd` before and after to prove the project
came back byte-identical.

### 9. Scale references the user has named

- "**use the green wf hitbox as a reference for size**" -- Wildfire's 16 x 36
  debug box. It works, but it is 20 px across in a 1080p capture and blur adds
  ~1 px a side, so it reads 5% oversize; use the ROOM's frame as the ruler and
  the player box as the CHECK on it.
- The room itself: **1440 x 414 outer, 15 px walls**, and the 13 transcribed
  platform positions. Any plate or mosaic must reproduce those -- 13/13
  platforms landing at their transcribed x is the pass mark. (It was 1588 x 458
  with 18 px walls until the room was re-emitted off the fight recording; the
  green-box warning above is exactly the reading that made it so.)

## Rules

- **EVERYTHING RUNS IN GODOT.** USER-REQUIRED (2026-11-03): "Just port
  literally everything to C++/godot" and "make a note to do everything in
  godot". Game logic lives in this Godot project -- C++ (the GDExtension in
  `native/`) for anything hot, GDScript where it is not -- never in an
  external runtime the game launches. The Python full-run worker
  (`game/runtime/full_map_worker.py`) is being replaced run by run
  (`research/docs/FULL_RUN_NATIVE_PORT.md`); do not add new work to it or to
  any other out-of-process helper. Python stays only as offline research
  tooling (recorders, analysis) that the game never needs.
- **Do not change movement, crouch, or the rest of Blast physics.** Preserve: feet
  origin; 16x36 standing / 16x24 crouching box; crouch cannot begin midair and
  applies on the landing tick; Shift-then-newly-pressed-arrow Blast ordering; two
  stationary 20x20 Blast components, 500 ms, wall-penetrating; one air Blast;
  vertical recoil (casting DOWN launches the caster up); the 11.00 px grounded
  horizontal lift on every grounded horizontal cast; the **462 ms control lock**,
  the fact that a cast ASSIGNS `velocity.x` rather than merely blocking input,
  that landing ends the cast POSE without ending the lock, and that **Jump is
  refused for the whole lock** while the same-tick bomb jump still fires.
- **A SENTENCE WITH NO VERB OF REQUEST IN IT IS A STATEMENT.** "projectiles dont
  dissapear once they hit the player" was a DESCRIPTION of the real game. A pass
  read it as "they fail to disappear, make them disappear", implemented
  `queue_free()` on contact, and inverted a rule the build already had right. It
  took two passes to put back. **Check whether the build ALREADY matches the
  sentence before treating it as a defect report** -- if it does, the sentence is
  almost certainly telling you what the game does, not what is wrong.
- **TWO OPERATIONS THAT MUST ALWAYS HAPPEN TOGETHER BELONG IN ONE FUNCTION.**
  Dropping through a floor turns layer 2 off; only `_drop_timer` turns it back
  on. One of three call sites cleared the timer without restoring the mask, and
  every platform in the game stopped colliding for the rest of the session. The
  fix is never to add the missing line in the third place -- it is to make the
  pair unsplittable. Third time in this file: HomeChest, the four gravity
  integrators, this.
- **"DID IT WORK" AND "DID THE RIGHT THING MAKE IT WORK" ARE DIFFERENT CHECKS.**
  A check that asked `is_on_floor()` after the platform bug passed on the broken
  build, because the player fell through everything and landed on the ground far
  below -- which is a floor. Ask WHICH surface, WHICH object, WHICH path. The
  same shape as asserting a constant equals itself: true, and empty.
- **Two numbers agreeing is not evidence when nobody looked at the picture.**
  The Hive room's art set was called as `cave` because its background
  autocorrelated at 630 px and `cave` shipped a 630 x 634 orphan, giving exactly
  2.000. Rendering that sprite showed a flat blob. RENDER THE CANDIDATE AND LOOK
  AT IT before a numeric coincidence becomes a conclusion.
- **Label every constant** measured / user-required / public-source / inferred /
  unverified — the docs do this throughout.
- **Derive a ratio check's band, never estimate it.** Twice now a size check has
  been written against the wrong reference dimension -- "4-6 player-heights"
  when the number was the WIDTH ratio -- and failed on correct geometry.
- **Probe steps share mutable world state; a new one goes at the END unless it
  has a reason not to.** Three variants of this have already bitten in
  `hive_boss_probe` alone: a check that spent damage a later check assumed
  pristine, a check that timed a flash which had already expired, and a check
  whose `_clear()` wiped residue a later check needed.
- **A dead actor reads as a zero measurement.** A probe that measures "how far
  did it turn" on a projectile that was destroyed mid-flight reports 0 degrees,
  which is indistinguishable from "it did not turn", and its control case passes
  vacuously. Assert the thing still EXISTS before measuring it.
- **`await get_tree().physics_frame` resumes at the END of the step already in
  flight**, so one await can return with no `_physics_process` having run since
  the state was set. Two awaits, or the check silently depends on phase.
- **An ABSENCE in `mvmmoclient.exe.c` is not a measurement.** Finding a constant
  or a formula in it is strong evidence; concluding a feature does not exist
  because it is not where you looked is a hypothesis, and one such hypothesis
  has already been disproved by the wiki (variable jump height). Public source
  and the user outrank it.
- **Do not call something verified when it is inferred.** If a check fails, say so.
- **Measure against my footage before changing visuals.** Ask me for a capture.
- **Do not hand-edit Eschaton.** `scripts/eschaton_map.gd` is GENERATED from the
  capture by `research/tools/mapkit/emit_eschaton_capture.py`; re-emit, and run
  `tools/eschaton_capture_verify.tscn`. Room's portal and spawn constants are
  read out of it by object id, so they move with a re-emit.
- **Tools that photograph HOME must ask for it.** The game boots into Eschaton,
  so eleven tools that instantiate `main.tscn` call `Room.set_map("home")` first.
  A new one must too, or it silently documents the wrong map.
- Docs are UTF-8, LF, no BOM. Do **not** round-trip them through PowerShell
  `Get-Content` / `Set-Content` — it mangles em dashes into mojibake.

## Open and unverified — labelled, not hidden

- **`duskwing_crouching_size` (14 x 21) disagrees with a capture now.** The
  Skein's down swing is the authored `crouch_down` state, so Down was held for
  every one of the four swings in `skein_debugboxes_down_20260902.mp4`, and the
  green debug body box measures **19 x 42 video px throughout** -- 14 x 32 at
  that clip's measured 4/3 scale, i.e. the STANDING size. So either the Duskwing's
  collision box does not shrink when it crouches, or the crouch and the
  crouch-pose ATTACK are separate states in the client. 14 x 21 was derived by
  scaling the old wrong 18 x 28, never measured. NOT changed: it feeds crouch
  clearance and all three one-way floor probes, and it is a movement constant
  rather than a Skein one. But the capture is in the repo and the discrepancy is
  measured rather than suspected. A debug-hitbox capture of the Duskwing simply
  crouching, no attack, settles it in one frame.
- **`Action::speed_` cannot be both things this file says it is.** "Taking a hit"
  reads it as MILLISECONDS PER FRAME, off `Action::speed_ = 100 - knockbackResist`
  against soldier state 10's 8 frames making 800 ms. But **both flail actions are
  constructed with `speed = 100` and the Skein's 4-frame swing MEASURES 264 ms**,
  i.e. the authored 66 ms/frame played straight -- which is `speed_` as a
  PERCENTAGE. Each reading fits its own case and neither fits both. The hit
  reaction's 800 ms is separately USER-RECORDED and is not in doubt; what is in
  doubt is the general rule, and anything that leans on `speed_` for a new action
  should measure it rather than assume. `Action::update` itself only gates on the
  animid matching, so the scaling happens elsewhere and has not been found.

- ~~The Home's parallax backdrop is missing.~~ **DONE.** It is sprite index 0 of
  the `home` atlas — rect (8, 8, 1024, 640), referenced by no animation at all,
  which is why every clip-name search missed it. It tiles seamlessly;
  `Room._draw_starfield()` lays it behind everything. The tile SCALE is inferred.
  **The lesson generalises: `BpbDocument.sprites` holds art that no clip
  references** — 68 of the home set's 242 are orphans like this. Look there
  before concluding a piece of art is absent.
- **The Blast's height needs a fresh capture.** Our build measures a 63.96 px
  first arc for Shift + Down + Space, exact from the controller in the real room,
  against 70.5-74.5 px in `clip_1,786,813,032,202.mp4`. The user's own capture
  `20260815-1658-02.1390804.mp4` measures **31 px** with the same detector that
  reads 68 px on our own rendered frames, so that capture does not match the
  current code. Re-record before chasing it.
- **`home.fanback` / `fanfront` / `sparkley` are unplaced.** The fans are a
  2970 ms, 45-frame rotating bar split into behind/in-front halves; their
  positions could not be measured (see trap 4) and they are deliberately not
  drawn rather than drawn somewhere wrong.
- **The stash panel's screen geometry is inferred**, not measured — it was read
  off pasted screenshots. The 3 x 3 grid inside it IS measured, from the nine
  indicator lines on `home.stashitema`. A clip with the stash panel fully in
  frame would settle whether the real panel is wider or scrolls.
- **Does holding Shift root movement?** In `clip_1,786,499,352,798.mp4` the caster
  never moves between casts, yet I hold the arrow the whole time. Needs a clip of
  Shift+direction held without casting.
- **Frag throw cooldown** is an upper bound only (1250 ms). **Charge recharge** is
  unverified. **Wall bounce** reuses the floor restitution.
- The Frag's down-throw crouches in this build but not in the original.
- **Blast carry termination**: landing-ends-it vs a ~367 ms timer are
  indistinguishable from flat ground; they differ off a ledge. The 462 ms control
  lock around it is now MEASURED at 28 ticks on four casts.
- **Frag settle**: rest-triggered vs first-contact-triggered are
  indistinguishable, because every settle in the footage is also the last bounce.
- `blast_vertical_recoil_speed = 285.0` is now MEASURED at 288.6 ± 5.0 px/s over
  three downward casts, and is an ASSIGNED speed, not an added one. Left at 285.
- **The Frag's DOWN throw: the two clips disagree on speed.** The debug capture
  covers 609 px over the fuse (304.5 px/s); `clip_1,786,807,614,723.mp4` gives
  255 px/s. Both are long-baseline and sound, so they are not the same item — the
  endgame character is almost certainly carrying an upgraded Frag. The **angle**
  is taken from the newer clip (−28°, 387 ms of free flight) and the **speed**
  stays at 305. Expect this to become an item field.
- Shotgun's 5 degree spread and 400 ms repeat remain video inferences.
- **VIDEO DECODE ON THIS MAC IS FINE. The blocker was a FILENAME, and three
  passes misdiagnosed it — read this before touching any capture.**

  macOS screen recordings are named `Screen Recording 2026-08-20 at 8.34.12 PM.mov`
  where the space before `PM` is **U+202F NARROW NO-BREAK SPACE** (`e2 80 af`),
  not U+0020. Any exact-quoted path typed with an ordinary space points at a
  file that does not exist, so `cp`, `cat`, `stat`, `mdls` and AVFoundation all
  fail — while `ls -la <dir>` lists the file and `ls -la | grep` matches it,
  which is what makes it look like a flickering filesystem or a wedged decoder.

  It was blamed, in order, on a wedged `mediaserverd`, on iCloud
  Desktop/Documents sync leaving dataless placeholders, and on `.mov` vs `.mp4`
  containers. **All three were wrong**, and a Mac reboot was requested over it.
  The one time a capture "worked" was the one time a GLOB was used instead of a
  quoted path.

  **Always address captures with a glob**, e.g.

      cp ~/Downloads/Screen*2026-08-20*8.34.12*.mov "$SCRATCH/clip.mov"

  then work from the ASCII-named copy. `printf '%s' "$f" | xxd` on a filename
  confirms the byte sequence in one command. `TemporaryItems` is still real and
  still clears fast — copy out of it immediately.

- **Soidal/Jansky's `projectile_jitter_deg = 4` is still an unmeasured
  placeholder**, but the blocker is no longer decode — see above; it is simply
  that no capture of a live Soidal shot in flight has been taken yet. The
  mechanism (jitter at stock, Precise reduces it by percentage) is DECOMPILED
  from `mvmmoclient.exe.c`'s `Gun::shoot`; only the per-item MAGNITUDE is
  missing, and it needs the same frame-by-frame tracking the Shotgun's 6 came
  from. `tools/movement_curve_probe.tscn` and the tracking approach in the
  thirty-fourth pass (`docs/RESUME_HERE.md`) are the working template.

### Eschaton and the new systems

- **Movement and jump were re-fitted this session and the JUMP BASE MOVED.**
  Both are AFFINE in the stat now, not proportional:
  `run = 99.92 + 1.8439 * stat`, `launch = 230.33 + 2.3615 * stat` logical
  px/s. Movement is solid -- a fit through the two measured points predicts the
  untouched base to 2%. The jump's base apex went 87.3 -> 62.8 px on the
  argument that the old "measured base" corresponds to jump stat ~45 on the new
  curve; the user stated base was correct, so this is the number to re-check
  with a deliberate stat-22 capture. `blast_vertical_recoil_speed` was fitted
  on the old model and is now at the edge of its measured band.
- ~~`ESCHATON_POD` sits on the safety floor (y 1990).~~ **FIXED by the capture:**
  the Home door is object 86, feet (920, 2000) on the real floor, and the
  "platform through the doorway" was the invisible ledge on top of the door.
- **The Jerkins were on the armour STAT-BOOST icon** (`loot-armor1..5`, the
  roman-numeral badge family) until the thirty-third pass. Wildfire body art is
  `loot-scoutarmor`, `loot-brigandine`, `loot-wfbody3/4/5`. "Brigandine" is not
  an item -- it is Durable Jerkin's art file, which is why the wiki names it
  only in an image filename.
- **Bandolier ammo follows the decompiled source (September 30 correction):**
  both are universal gear (USER-STATED). Bandolier gives x2; Double gives x3.
  `PlayerCharacter::recalculateBonuses` multiplies the shell's boosted base
  plus ALL equipped Max Ammo bonuses. The COMMUNITY +1 modifier therefore
  adds 2 or 3 capacity; the old flat +3 interpretation is superseded. Ammo
  pickups are multiplied; returned Kunai/Proxies refund exactly one. Lowering
  the multiplier scales carried ammo by `new / old`, rounded down. Equipping
  gear or swapping a Second grants no refill outside a hub. Source locations
  and examples are in `docs/SBPE_CLIENT_MODEL.md`, "Bandolier and shared ammo".

- ~~Eschaton has no art.~~ **DONE**, from the capture: see `docs/ESCHATON_CAPTURE.md`.
- ~~The SHELL is inferred.~~ **SETTLED by the capture:** the floor (y 2000), both
  side walls and the ceiling are the client's own TERRAIN_PLATFORM objects.
- ~~The remaining ~7 % of the map diff.~~ Moot: the map is the capture now.
- **Whether Eschaton's pillars carry collision is SETTLED: they do not.**
  USER-CONFIRMED "not part of the map".
- **The Character panel's plate tint is inferred**, eyeballed off the captures
  rather than sampled. The weave and the tab shape are the atlas's own.
- **`ESCHATON_WALL_RECTS` is deliberately an empty list**, not deleted:
  `travel_verify` walks it to assert nothing blocks the ground lane end to end,
  and that check stays meaningful if interior collision is ever added.

## The HTML bench (outside the repo, deliberately)

A to-scale wireframe/art view of the Hive room, published as an Artifact and
built from a generator script in the session scratchpad. It is NOT part of the
Godot project and must not be added to it -- USER-REQUIRED.

What it is for: looking at Hive's art and animation without touching the build.
The room is a div scaled to fit, so every piece sits at its authored logical
bounds. NOTE it was built at 1588 x 458, which is the room's OLD oversized
transcription -- rebuild it at 1440 x 414 if it is ever revisited. Sprite frames are shown with CSS `background-position` -- NOT
nested `<svg>` viewports, which do not clip in that renderer.

## Next task

Open, in rough order of value:

-1. **`duskwing_standing_size` was corrected to 14 x 32 (crouch 14 x 21) and
   NOTHING ELSE WAS RE-CHECKED AGAINST IT.** The old 18 x 42 came from a scale
   error (Measurement traps, entry 0) and four independent sources put the real
   box at ~32 tall, but the constant feeds crouch clearance, the three one-way
   floor probes, standing-clearance queries and every hurtbox interaction. The
   Duskwing is now meaningfully shorter and fits through gaps it used to not.
   `tools/duskwing_verify.tscn` was updated to the new numbers but, like every
   probe touched in a cloud session, is **unrun**. Run the suite and play a lap
   of Home before trusting it.

0. **DONE -- the Hive room's COMPOSITION and its SCALE, both off the fight
   video.** See "The Hive room's art" below. The room is re-emitted at the
   measured 1440 x 414 on a 16-logical grid, and the boss's own measurements
   carried across with it. What is left open there is one thing, and it needs a
   capture rather than arithmetic: **how Hive's hitbox relates to its sprite.**
   The old note said the box was 7% narrower than a 172.2-wide art; the art is
   122.5 logical and that 172.2 came from the same wrong scale, so the
   relationship is unknown again. A debug-hitbox capture of the boss settles it.

0b. **THE PLAIN HIVE'S PROJECTILE SPEEDS ARE ~9% HIGH, and there is a
   measurement behind that now.** `HiveProjectile.BULLET_SPEED` 132.6 and
   `SHARD_SPEED` 210.9 were read off `Starbreak No Hit Wildfire Hive Solo -
   Thaash (1080p).mp4` at **0.871 px per logical**, which is the scale from
   BEFORE the room was re-emitted at 1440 x 414. The boss's `CAPTURE_RECT` and
   spawner offsets were carried across that correction; the projectile speeds
   were not. At the measured 0.9599 the same capture gives **121.98** and
   **~191**, and the rescale of the stored figures agrees to 1.4%. Deliberately
   NOT changed in the Elite Hive pass -- it alters a fight the user plays and
   was not what was asked for -- but it is two constants and the probe lines
   that read them, and the elite inherits the error. Re-run
   `research/tools/video_bullets.py` over that capture to reproduce it.

0c. **THE ELITE HIVE PORTAL HAS NO ART OF ITS OWN.** It draws the same blue
   `lobby.scportal` the plain Hive portal does, because nothing shipped has been
   identified as Star Cathedral's ELITE portal and this project does not invent
   a tint. EGY's `base.ehulkportal` was identified from a live capture; one
   capture of the Elite Hive portal standing in Eschaton settles this the same
   way.

0d. **DONE -- the damage numbers, from a `damage_number_capture.py`
   recording** (see the Status section and `docs/DAMAGE_NUMBER_CAPTURE.md`).
   Still open there: nothing about the look. Ally kinds are out of scope by the
   user; the pixel test needs a windowed run (the headless renderer draws
   nothing).

1. **FIX FORCEFUL BLAST AND FIREFORM FROM A `blast_capture.py` RECORDING.** The
   plugin exists and is installed (see the Status section and
   `docs/BLAST_CAPTURE.md`); ask the user to run the cast list at the top of
   that doc for both items and send the `.summary.txt`. It supersedes the
   "single tapped cast" ask below: it records every cast's objects, boxes,
   throw and textures directly, tapped or not.
   The older text, kept for the reasoning:
   **ONE CAPTURE CLOSES OUT THE EXOTIC BLASTS: a SINGLE TAPPED cast.** Both
   Forceful Blast recordings were made with the arrow HELD, so neither can
   separate one cast's damage boxes from the repeats that follow it -- activity
   runs ~700 ms per cast against a 500 ms Lifetime, and 8-9 boxes are alive at
   peak against the four that cast should have emitted. Everything else about
   these two items is measured and checked; this is the only number left
   standing on inference. **Ask for a debug-hitbox capture of one cast, pressed
   and RELEASED, against clear space** -- it settles the component count per
   cast and the repeat cadence in one go. See "Forceful Blast and Fireform".

2. **`PlayerCharacter::endJump` is an ADDITIVE cut and this build multiplies.**
   DECOMPILED, verbatim:

       if (-0x1389 < yVel_) return;        // slower than -5001 units: do nothing
       yVel_ = max(yVel_ + 30000, -5000);

   So releasing Jump adds **30000 units = 228.9 px/s** downward and floors the
   result at -5000 units = -38.15 px/s, keeping a little rise.
   `jump_release_multiplier = 0.35` is a MULTIPLICATIVE cut inferred from the
   wiki's "you can control the height of your jump by releasing the jump
   button". Found while grepping for the fall clamp and deliberately NOT
   implemented in the same pass -- changing two movement constants at once makes
   neither evaluable. This is the cheapest real win on the list: the rule is
   exact, the source is the one the user has said to follow ("do whatever the
   compiler says"), and only one constant moves.

3. **DONE, by the room rather than by a capture -- the new base jump is
   confirmed.** The argument below was that the Hive room's first step (68 px)
   needed more jump than the re-fitted 62.8 px apex allows. That 68 came from
   the room's own 10.3% error; the measured step is **61.9**, and the fit is
   right. `hive_verify` asserts it. The original text follows because the
   REASONING is still worth having:

   ~~**Confirm the new base jump.**~~ The thirty-fourth pass re-fitted movement and
   jump from two captures and, in doing so, MOVED THE BASE: apex at stat 22 is
   62.8 px now, was 87.3. **NEW EVIDENCE, and it is independent of any capture:**
   the first step off the Hive boss room's floor is 68 px, measured off the
   user's own map of a room they play. That is inside the 90 px this build's
   controller actually delivers, but well above what the 62.8 fit allows -- so
   the fit is the thing under suspicion, which is where the user already put it. The evidence is that the old "measured base" 87 px
   corresponds to jump stat ~45 on the new curve -- almost exactly one of the
   captures -- so the old calibration clip was probably never at base. But the
   user stated base was correct, so **a deliberate stat-22 capture is the one
   thing that settles it**. Movement needs no such check: its fit reproduces
   base to 0.4%.
4. **Re-check `blast_vertical_recoil_speed`.** It was fitted on top of the OLD
   jump model. The bomb jump still passes but drifted to 68.44 px against a
   MEASURED 70.5-74.5 band -- inside tolerance, at its edge. Deliberately not
   retuned: bending a measured constant to flatter a changed one is how the
   jump curve went wrong in the first place.
   **There is a better method for it now.** The exotic Blasts' 362 px/s came out
   of a parabola fit to the caster's whole flight -- 68 samples, rms 4.2 px --
   which yields the launch AND the capture's scale together and cannot disagree
   with itself. The same fit on a starter-Blast downward cast would settle the
   285 the same way. It needs one clean recording of that cast; see
   "Forceful Blast and Fireform" for the method.
5. **Measure Soidal/Jansky's jitter magnitude.** Mechanism DECOMPILED and done;
   only `projectile_jitter_deg = 4` is a placeholder. Needs a capture of a live
   Soidal shot in flight, tracked the way the Shotgun's 6 was. The decode
   "blocker" recorded in earlier passes was a FILENAME bug -- see the top of
   "Open and unverified" -- so this is now just a matter of taking the capture.
6. **HIVE IS IN, AND SO IS THE ELITE HIVE.** `scripts/hive_boss.gd`,
   `hive_projectile.gd`,
   `hive_residue.gd`, checked by `tools/hive_boss_probe.tscn` (328/328) and
   photographed by `tools/hive_boss_shot.tscn`. IT HAS ITS REAL `sc` ART NOW;
   the hitbox boxes are kept behind `show_hitboxes` / `show_hitbox`. See the
   Hive section below for the whole spec.
7. **DONE -- Hive's ROOM ART is IN.** `scripts/hive_decor.gd` draws the whole
   room: the `sc.mbg2` backdrop, the border band, thirteen animated
   `sc.fledge*` ledges, six `sc.vat` ceiling lamps and the two doors. Every
   piece was MATCHED against the fight video rather than guessed by name --
   which is what the two previous USER-REPORTED wrong turns were. `hive_decor_probe`,
   54 checks; `tools/hive_room_sheet.tscn` photographs the whole room at the
   video's own resolution for comparison.
8. **FINISH EGY'S THREE UNAPPROVED EDGES.** Remove `hulk.bossledge` completely
   from the floor, ceiling, and left wall and identify the shipped
   blue/green/bronze perimeter in `docs/egy_room_boundary_reference.png`.
   Preserve the right `bwall`, garage shutter, room geometry, and all portal
   behavior. Rewrite the four `egy_verify` checks that currently bless the
   rejected intermediate, render `egy_shot`, and compare the left capture.
9. ~~More Eschaton art.~~ **DONE -- ALL OF IT, from the live client.** See
   `docs/ESCHATON_CAPTURE.md`. What is left there is labelled in its "Open"
   section: frozen NPCs (a capture over time gives their paths), the client's
   eased camera, and one real-game look at the Star Cathedral portal's outline.
9b. **THE SKEINS ARE IN** -- the stock one, the whole standard series, and the
   Motley; see "THE SKEIN", "THE STANDARD SKEIN SERIES" and "THE MOTLEY" at the
   end of this file. What is left: the POLYCHROME, which shares the Motley's
   `pskein` block and is one `_define` call away once its stat row is known, and
   the fire Skeins on `bskein`, which need one row in
   `BpbContent.SKEIN_FAMILY_FIRST_STATE` and one in `SKEIN_FAMILY_SWING_NOTE`.
   Nothing else about the two attacks is family-specific any more -- including
   the frame count, which the Motley proved by being six where everything else
   is four. Also unwired: the per-Skein `<map>fx` impact clips.

   **AND THE METHOD GENERALISES TO EVERY WEAPON LEFT.** The rig carries authored
   Hit and Vul boxes per state and nothing had read them for thirty-odd passes.
   Before measuring any weapon's hitbox off video again, dump the boxes:

       godot --headless --path . res://tools/skein_box_dump.tscn

10. **Next Wildfire weapons.** The remaining placeholders are all combat items:
   the rest of Main (Repeater, Kantikoy/Compound/Redshift/Tektite/Aerolith
   Repeater, Arblast, Bolt Thrower, Needlebow, Stonebow, Dragoon -- **Bombard is
   IN**, see "THE BOMBARD"; Arblast and Dragoon share its clip block and its
   action, so both are close),
   the rest of Second (Cluster, Swarm Cluster, Tripwires, Hydra -- **Proxies is
   IN**, see `PROXY_CAPTURE.md`), and
   the rest of Special (Empowered/Withering/Voracious/Zealous/Furious/
   Scattered Blast). **Forceful Blast and Fireform are IN** — see the Weapons
   section. Every remaining record already uses its authored `loot-*` art and
   keeps combat disabled rather than borrowing a guessed implementation.
11. **The item data path.** Trace `ItemDescription` / `ItemObjDescription` and
   make the behaviour factories consume those records instead of the
   hand-entered values in `scripts/item_database.gd`. `mvmmoclient.exe.c`
   carries the LOGIC (struct layouts, `precisionBoost_`/`jitter_`/`walkSpeed_`,
   and the formulas) but not the per-item DATA -- which is exactly the wall hit
   by both the Soidal jitter and the displayed-vs-internal stat mapping.
12. **Gear on the Character panel.** Nothing feeds equipment into it, so it shows
   the bare shell.
13. **Combat ownership**, once items are data-driven.

**Settled, do not re-open:** body armour does NOT change the character's
appearance -- USER-CONFIRMED, "the character only looks different when using
different guns". The `base.soldier` clip does carry 31 character maps including
a 466-remap `berserker`, but the shell's skin is driven by the MAIN weapon and
that is correct.

### If I ask for something visual

Ask me for a capture rather than guessing, and tell me what KIND: a debug-hitbox
capture settles collision, the map view settles layout, a clean unoccluded
capture settles panel geometry. Say which and why — guessing at visuals has cost
several round trips on this project and every one of them is written down above.

Say how the ACTION should be performed too, not just what to point the camera
at. Both exotic-Blast recordings are usable and neither can answer the one
question left about them, purely because the arrow was HELD and the repeats
overlap the cast. "A debug-hitbox capture of one cast, pressed and released,
against clear space" is the ask; "a capture of the Blast" is not.

And a capture is worth more than its subject. The clean Blast recording also
carries a parabola of the caster's own flight, which yields the launch speed and
the capture's own pixel scale together -- so the scale is measured rather than
assumed, and it agreed with the independent one from the other recording. Look
for the free ruler in a clip before reaching for an assumed one.

## A GREEN CHECK IS NOT THE SAME AS A CHECK THAT IS TESTING WHAT IT CLAIMS TO

**AND A CHECK CAN GO RED AND SIT THERE.** `chat_commands_verify` was recorded in
this file as 89/89. It was actually 94/97: three checks -- the total item count,
the Special count, and "every definition is Wildfire-usable" -- had been failing
since the six Duskwing warps went in, one whole pass earlier, because a summary
line that prints `94/97 checks passed` reads as a pass at a glance. `duskwing_verify`
then went 10 red the moment the Duskwing stopped being unarmed, which is correct
behaviour breaking a check that had encoded a temporary truth. Both are fixed and
the counts in the table above are the real ones. **Read the numerator AND the
denominator, and grep for `FAIL` rather than trusting the last line.**

Re-emitting the Hive room turned `hurt_probe`'s two jump-release checks red, and
nothing about jumping had changed. The cause: an earlier check in that file
leaves the ROOM set to the Hive, `_settle()` teleports to `HOME_SPAWN`
regardless, and the player was landing on whatever the Hive happened to have at
those coordinates. It worked while the room was 10.3% too large and stopped the
moment it was not.

Two things to carry from it:

- **After a geometry change, run EVERYTHING, not just the suite that owns it.**
  `hurt_probe` is a movement probe; nothing in its name says Hive.
- **A probe that sets a map should put it back**, or the next check inherits it.
  The header of that check had said "Home: one flat floor ... so the arc is not
  complicated by transcribed platforms" the whole time, and it had not been in
  Home for the part that mattered.

Two more from the down-aimed jump and the exotic Blasts, both caught the same
way -- by writing the check to FAIL first and only then fixing the code:

- **A pass condition that the bug also satisfies is not a check.** The first
  version of `down_fire_jump_probe`'s airborne case asserted "velocity.y moved
  upward", ran over the floor, and read the LANDING tick's `velocity.y = 0` as an
  air jump. It printed `[ ok ] vy 136.6 -> 0.0` while the feature was broken.
  Running it clear of any floor and demanding both a big negative assignment and
  an actual rise is what turned it red. **Reproduce the reported bug with the new
  check before touching the code** -- that is the only thing that proves the
  check can fail.
- **A statistical check needs its error bar worked out, not eyeballed.** The
  blast row-pitch check compared a 60-draw mean gap against a 0.25 px window. The
  standard error at 60 draws is 0.37 px, so it was a coin flip that happened to
  land heads four runs in a row before failing in a sweep. 400 draws puts the
  error at 0.14 and the 1.0 px bar seven of them out. If a check consumes
  randomness, say how many samples and how wide the bar is, and make the second
  large against the first.

## Modified item tooltips

`docs/TOOLTIP_MODIFIERS.md` has the whole rule. In one line: a modifier that
changes something the item ALREADY HAS recolours that row green in place;
everything else appends at the bottom, **movement / armor / damage-changing /
alphabetical**. The deciding fact is the item's STOCK value, not the property
name, so the same modifier folds in on one item and appends on another.

Two traps that cost real time here: **GDScript has no `%g`** (it renders as the
literal format string), and **a stat row plus its own modifier line will both
print** unless the row is gated on the stock value.

## The client's unit chain -- read this before quoting any constant from it

**1 velocity unit = 1 / 131.072 logical px/s.** `Player.CLIENT_VELOCITY_UNIT`
carries the derivation and `tools/hurt_probe.tscn` asserts it. Three links:
`mPixel = client px << 8` (every `wmp_`/`hmp_` assignment), client px = half a
logical px (this project's own measured ATLAS_TO_LOGICAL), and
`xmp += (vel * dt_ms) >> 8` with `moveXVel_ = walkSpeed << 8`.

**It validates independently**: `gravityAccel_ = 0x56` against
`yVel_ = -0x5000` gives a unit-free 476 ms return, which through the chain
implies gravity 656.1 px/s2 against the 660 fitted from footage. 0.6%.

Consequences: `moveXVel_ = walkSpeed << 8` means speed is
`walkSpeed * 1000/512` px/s, so Wildfire's measured 140.49 implies an internal
`walkSpeed_` of ~72 against a DISPLAYED SPEED of 22 --
`characterUtil::statLevel()` is the map, and that is one solved data point on
the displayed-vs-internal problem. Jump is the same shape
(`yVel_ = -(jumpSpeed) * 0x100`), and an air jump uses the FULL jumpSpeed. The
per-shell speed tables are still runtime DATA the binary does not carry.

**AN ABSENCE IN THE DUMP IS NOT A MEASUREMENT.** A pass removed variable jump
height, coyote time and the jump buffer because `doInput` is edge-triggered on
the press with no release branch and `total_ & 0x10` is read once in the whole
binary. All true; the conclusion was wrong -- the wiki says plainly that
releasing early controls jump height, so the release is handled upstream of
`doInput`. All three were reverted. Presence is evidence; absence is a
hypothesis.

## Jumping -- PUBLIC SOURCE rules

- **Releasing Jump early cuts the rise.** SUPERSEDED 2026-09-24 by the live
  client: not x0.35 but `yVel = min(yVel + 30000, -5000)`, and not during a
  Blast (`Player.jump_release_velocity`, docs/MOVEMENT_CAPTURE.md).
- **Pressing Home, Inventory or Character while ascending forces a FULL jump**,
  even if Jump is released afterwards. `Player._update_jump_commitment()`, keyed
  off the raw actions rather than the panel flags so closing a panel counts too.

## HIVE, the first boss -- the whole spec

`Room` spawns it with the `hive` map. Everything below is USER-STATED unless
marked otherwise, and `tools/hive_boss_probe.tscn` asserts all of it.

**IT HAS ART NOW.** `BpbContent._register_hive()` registers Hive's semantic art
keys:
`hive/body` (sc.spirithive) + `hive/vines` (sc.spirithiveoverlay) for the
two-layer boss, `hive/mouth` + `hive/mouth/fire` (sc.spiritspawner s0/s1) for
the six mouths, `hive/bullet` (sc.spirit), `hive/shard` (sc.sliver) and
`hive/residue` (`sc.sliverx`), with authored grow, sustained and dissipating
states; both projectile travel states are paired with their one-shot fade.
"NO TEXTURES ANYWHERE IN IT" was a statement about the SEARCH, not a preference.

**EVERY CLIP WAS PICKED BY LOOKING, and one is named misleadingly.**
`sc.sliver` is the SHARD -- the split pieces are pointed lens shapes in the
capture, which is sliver's silhouette and is not shard's. `sc.shard` state 1
was the first residue match, but the video-size comparison later ruled it out
for the larger `sc.sliverx` family. The naming is coherent once seen: the
spirit-hive spawns SPIRITS from its SPAWNERS, and a spirit breaks into SLIVERS.

**A SHARD ONLY STICKS TO A LEDGE'S TOP.** USER-REPORTED: "the split particles
only turn into residue if they hit a wall, or if they hit the TOP of a platform,
if they go through the bottom they just pass through."

This is NOT the surface mask, and the distinction is why it was missed. A shard
SEES ledges (`SHARD_SURFACE_MASK` 0b11) precisely so it can stick to one -- but
the flight is ended by a RAYCAST, and a raycast has no notion of one-way
collision. It reports a ledge's underside as readily as its top, so a shard
flying up into a ledge stuck to its belly. `HiveProjectile._stops_at()` reads
the hit NORMAL and the step's direction and lets a ledge stop one only from
above; a WALL still stops one from any direction, which is the half of the rule
that was already right. The ray re-casts with the passed-through body excluded,
so a ledge in front of a wall does not hide it.

**THE RESIDUE IS `sc.sliverx`, NOT `sc.shard`.** USER-REPORTED: "the size of the
residues is wrong (reference the video)" -- and it was, by about 40%.

MEASURED against the recording with every panel a 60-logical-px window, so the
two are directly comparable: its patches run about 44 logical across with long
tendrils, `sc.sliverx` s0 is 48.5 x 48.0 and `sc.shard` s1 is 29.0 x 30.5 and
visibly tighter. Fourteen ISOLATED patches were measured -- static across two
frames 167 ms apart, with no other bright object within 40 px, so no bullet is
inflating them. The name agrees once the set's own vocabulary is read: a spirit
breaks into SLIVERS, so a sliver's leftover is `sliverx`.

`sc.shard` s1 was the early pick because it has the same yellow crackle and warm
core. It is simply the smaller member of the same family, and SIZE is what
separates them. Worth remembering as a failure mode: a visual pick can be the
right family and the wrong member.

**AND THE RESIDUE'S HITBOX IS THAT PATCH.** USER-INSTRUCTED, "match it".
`HiveResidue.HITBOX` is `sc.sliverx` s0 frame 0's own authored bounds, 48.5 x
48.0, and `hive_boss_probe` asserts the two against each other so they cannot
drift.

**THE RESIDUE NOW USES ALL THREE AUTHORED STATES.** `sc.sliverx` state 1 grows
in over 264 ms, state 0 sustains, and state 2 dissipates over 528 ms. The old
path started at full size and queue-freed at 1.5 s, hard-cutting the patch even
though the transition art was already registered. Grow and fade now run inside
the measured 1.5 s TOTAL lifetime: the fade starts at 0.972 s and ends at 1.5 s.

It was `HiveProjectile.HITBOX_SIDE`, an 18 px square. That was a BORROW, not a
measurement: the 18 is the projectiles' own -- USER-INSTRUCTED as "a square,
same for every stage" and measured off a bullet's sprite profile -- and it came
here because the residue had no art to measure when it was written. Against a
48.5 patch it meant most of what you could see did not hurt you.

**WHAT IT COSTS, said plainly:** seven times the area, centred on the impact
point, so a patch on a ledge's top reaches about 24 logical BELOW that ledge as
well as above it. That is what matching the art means -- the art straddles the
surface in the recording too. If the fight reads as too punishing, the thing to
move is `HiveResidue.HITBOX`, not the art.

(The whole state's union is 49.01 x 51.23; the patch flares a little over its
eight frames. Frame 0 is used because that is what `frame_bounds()` reports for
a state and what every other piece here is asserted against.)

**THE READOUT IS THE VIDEO'S OWN BARE NUMBER.** USER-REQUIRED: "make it so
that the dmg is displayed on top of the boss, like in the video (dont show the
stage)". The stage label and the red bar are gone with it -- the real game draws
neither. `HemiHeadBold` at size 11 with a 1 px black outline: MEASURED, "20000"
is 74 video px wide, i.e. 37 logical, against 36.0 at size 11 and 40.0 at 12.

The number is the stage's REMAINING damage while there is any, and the OVERFLOW
dealt into a spent stage while its fifteen seconds run out. It never goes
negative. Read straight off one four-second stretch, sampled every 167 ms:

    11.52  1765   teal     counting DOWN
    11.68  1334   teal
    12.52  1406   GOLD     the 20,000 ran out; this is counting UP
    12.85  1723   GOLD     the player stopped firing; it holds
    13.35 20000   teal     the 15 s elapsed -- stage 2 opens

**THE COLOURS ARE THE VIDEO'S AND THEY ARE THE OTHER WAY ROUND FROM THE
REQUEST.** USER-STATED was "it starts from 0 and becomes blue ... resets to 20k
and stays yellow". The capture says teal counts down and gold counts up.
Swapping them is swapping `READOUT_COUNTDOWN_COLOR` and
`READOUT_OVERFLOW_COLOR`; the values themselves are the median of the glyph ink.

**THE READOUT IS ITS OWN NODE.** The boss draws at z 8 and its art sits at z 1-4
RELATIVE, i.e. 9-12, so a number painted by the boss's own `_draw()` lands
behind fourteen sprites. That is exactly how it came out the first time.

**THE HIT FLASH RIDES THE SPRITES.** USER-REPORTED: "I want the flashes to be
over the texture of the hive, so that the whole thing flashes white." Every art
sprite carries `HitFlash.make_material()` -- re-attached after `_play_mouth`,
because `BpbContent.apply` assigns `blend_additive` and that setter clears
`material`.

**AND THAT EXPOSED A REAL BUG IN `HitFlash` ITSELF.** In a Godot 4 canvas_item
shader `COLOR` ALREADY HOLDS `texture(TEXTURE, UV) * MODULATE` on entry to
fragment(). The old body sampled the texture again and wrote `COLOR = tex *
COLOR`, which SQUARES every channel. USER-REPORTED as "hive looking a bit off on
the color" the moment the flash went onto Hive's sprites -- squaring pushed its
coral vines to a hot red -- and it had been doing the same, less visibly, to the
PLAYER's shell for several passes. The body is `COLOR.rgb = min(COLOR.rgb +
flash * COLOR.a, vec3(1.0))` now, and an A/B of one clip drawn twice with and
without the material at flash = 0 is what settles it: pixel-identical with the
new body, 21,000 pixels different with the old.

**The mouths fire on their own measured phases**, triggered from
`_advance_firing()` by the hole that fired -- USER-STATED, "they run their
animation every time a bullet is shot" -- and are drawn BELOW the body.

**The art points along travel**, carried by a PIVOT at the projectile's centre
-- a BpbSprite's origin is wherever the clip authored it, so rotating the sprite
itself swings the art in an arc. `_aim_art()` runs every tick so a seeking
bullet tracks its turn.

**The boxes survive behind `show_hitboxes` / `show_hitbox`.** "What is drawn IS
the hitbox" was worth keeping as a debug view.

**`is_instance_valid()` no longer means "it landed"**: a projectile outlives its
flight by its fade. Use `HiveProjectile.is_spent()`. A spent projectile stays in
`hive_projectiles` so `_clear_map()` and `_die()` still free it, so anything
COUNTING live shots must filter.

**THE EXPORT TRAP**: `BpbLibrary.frame_bounds()` reports ATLAS px while a
BpbSprite DRAWS at logical scale (`atlas_scale()` is 0.5). Sizing a render
viewport in atlas units puts every clip with a large authored offset off-screen.
`BpbContent.authored_bounds()` / `centre_offset()` do the halving in ONE place.

### The boss

- **Hitbox 159.98 x 211.34 logical**, MEASURED off a USER-SUPPLIED DEBUG-HITBOX
  capture -- the boss's own red box with its six orange spawners and Wildfire's
  green box in frame. **The ruler is the ROOM, not the player**: the green box
  is only 20 px across there and blur adds ~1 px a side, so measured against the
  frame it reads 16.85 x 37.35 against a known 16 x 36. The frame gives 1.2160
  and 1.2208 px/logical, agreeing to 0.39%. Result: x 668.36..828.33,
  y 18.16..229.50, centre 748.35. The build retains that complete measured
  rectangle as `CAPTURE_RECT`, without rounding or moving its centre.
  **Three confirmations fall out** -- the height
  matches the video's art silhouette (211.34 vs 211.0, 0.16%), the top lands on
  the ceiling's own 18, and the centre matches the platform anchor's 750.
  **The WIDTH is what moved: 160 against 172 for the ART.** Hive's hitbox is 7%
  narrower than its sprite, which a silhouette could never have shown.
- **Six SPAWNERS, 52.6 logical square, and bullets are born at their CENTRES.**
  USER-STATED: "the bullets spawn in the middle of the spawners, the spawners do
  not deal damage." The build stores six independent offsets and reproduces the
  measured centres exactly: left 689.00 / 690.23 / 687.76 and right 806.60 /
  815.64 / 805.36. This deliberately retains the right-middle spawner's 9 px
  outward offset instead of forcing symmetry. They are filled orange like the
  overlay but create no collision and deal no damage.
- **Platforms are 80 x 48; the wall-connected thirteenth is 121.5 x 16.** The
  80 is `sc.fledge160`'s own authored ledge, MEASURED off the plate; the HEIGHTS
  are the debug overlay's 53 and 18 carried across the room's 10.3% correction,
  because a one-way platform's underside is not visible in any capture. They
  read 88 x 53 and 124 x 18 before that correction. Emitted by
  `tools/mapkit/emit_hive.py`; do not hand-edit.
- **Four stages, 20,000 damage each, 15 s minimum each.** USER-CORRECTED and
  then READ OFF THE FIGHT VIDEO -- the readout over the boss resets to exactly
  20000 at the top of a stage, three times, and it dies at the end of the
  fourth. The 15 s floor is UNTESTED by that capture: every stage ran 16-26 s,
  so all four were limited by the player's damage rather than by a floor.
  A stage ends on BOTH
  conditions and never either alone: burst the 20k down in eight seconds and it
  waits out the fifteen; take forty seconds and it ends the moment the damage
  lands. Clearing stage 4 kills it. Same AND-shape as the player's hurt lock.
- **It has a hurtbox** -- an Area2D on layer 5 (Enemy Hurtboxes), which is what
  `Projectile._find_receiver()` needs. It had none at first and simply could not
  be shot; USER-REPORTED.
- **Contact deals 45**, through `Player.take_damage`, so the player's own
  1500 ms invulnerability governs the rate rather than a second cooldown.
- **Killing it opens an exit portal** on the LEFT of the arena, back to Eschaton.
- **It shows damage figures, and they are the training dummy's own.**
  USER-REPORTED: "the numbers should show up when I shoot the boss just like
  when I hit the training dummy." It answered only half the damage contract --
  it mitigated, subtracted and flashed, but never spawned the figure, and its
  signature took the impact point as `_hit_position`, i.e. explicitly unused.
  `HiveBoss._spawn_number()` is TrainingDummy's, reached through the same
  DamageNumber script and the same DECOMPILED type selection rather than
  rewritten. Parented to the ROOM, so a stage-4 kill does not drag the fight's
  last figures out of the world with it.
- **THE FIGHT RESETS ON THE WAY OUT.** USER-REPORTED: "the boss/boss room should
  reset once the boss is finished, like every time I go back to eschaton if I
  die or kill it." `Room._clear_map()` frees a map by GROUP and `hive_boss`,
  `hive_projectiles` and `hive_residue` were not on that list -- so the boss
  survived a travel with its `stage` and `stage_health` intact, KEPT FIRING IN
  ESCHATON (a trace of a real death run has it loosing six more seeking bullets
  after the player was teleported out), and a second boss was built on top of it
  on the way back in. `_spawn_hive_boss`'s own comment already claimed this
  worked; it was true of the half that builds and never of the half that clears.
- **It flashes white when hit and carries a stage readout** -- `STAGE n/4`, the
  damage left, a bar, and `CLEARED, 4.3s` while a finished stage waits out its
  fifteen seconds. Added because the staging and the contact damage were both
  USER-REPORTED as missing when both were implemented and passing: **they were
  imperceptible, not absent.** At ~28 dps from the starting weapon a 20,000
  stage is about twelve minutes, so a player shooting it saw nothing change.
  **When a finished feature is reported missing, check whether it can be SEEN
  before rebuilding it.**

### The firing pattern -- MEASURED, and it replaces the stated rule

Bullets leave holes on the boss's sides, three a side, at MEASURED logical
heights **62.2 / 117.6 / 172.9** -- evenly spaced, 55.34 and 55.30 apart, one
pitch measured twice. That is 0.211 / 0.474 / 0.737 of the box, replacing an
INFERRED 0.3 / 0.5 / 0.7 read off a still.

**All six holes run on ONE 3.00 s clock at six FIXED phases**, and two
independent 12-second windows agree on every phase to within 0.08 s:

    0.00 s  RIGHT middle
    0.39 s  LEFT  middle  )
    0.45 s  LEFT  top     )  three within 0.08 s of each other
    0.47 s  RIGHT bottom  )
    1.42 s  LEFT  bottom
    1.61 s  RIGHT top

Exactly six launches per cycle, so none is being missed. **Both halves of the
USER-STATED rule are wrong, in different ways.** "The left 3 holes all fire at
the same time" -- they do not; the bottom comes a second after the top and
middle. "The right holes fire in succession in random order" -- succession yes,
random no: the order is middle, bottom, top, identically in all seven cycles,
which a shuffle repeats once in 6^6.

Stored as measured in `HiveBoss.FIRING_ORDER` rather than reduced to a rule,
because no rule falls out of them. That table is the one place to change if the
real boss does shuffle and this capture caught one seed.

### The projectiles

- **bullet 20 -> two shards 45 degrees apart (±22.5), 35 each -> residue, 45.**
- **A BULLET SPLITS ON WALLS ONLY; A SHARD STICKS TO ANYTHING.** USER-STATED:
  "the projectiles shouldn't split when they hit platforms. the lingering ones
  can stick to platforms tho." So the two stages mask DIFFERENT layers --
  `BULLET_SURFACE_MASK` is layer 1 alone and `SHARD_SURFACE_MASK` is 1|2 -- and
  a bullet flies straight through the platform run. That is also what the
  original wording said and the first build missed ("on contact with a WALL");
  splitting on platforms turned thirteen ledges into thirteen shard factories.
  The asymmetry IS the rule: the thing that MULTIPLIES only does so on the
  room's outer shell, the thing that LINGERS can linger anywhere the player
  stands.
- **The bullet SEEKS at 58.1 deg/s; the shards do not.** MEASURED off the fight
  video: every bullet tracked and its bearing fitted against time, and a bullet
  holding its cap traces a constant-rate arc whose slope IS the cap. Fourteen
  such arcs fit **58.10 +/- 1.31 deg/s**. At the DECOMPILED 51 ms tick
  (`sinceSeek_ >= 0x33`) that is **2.96 degrees -- three**, so the tick survives
  and only the step moved, 5 -> 3. Turning circle **131 px**, not the 76 that
  98 deg/s implied. **"They are all different" is the CLAMP**, not a per-bullet
  rate: sub-cap fits are what a bullet already pointing near the player
  produces, and 4522 samples binned by bearing error have their 90th percentile
  flat at 72-79 deg/s across every bin. **NO RANGE GATE**, and the pursuit
  itself measures 88.6% of turns going the same way as the bearing to the
  player, against 50% for indifference. Speed **132.6 +/- 2.3**; a shard is
  **210.9 +/- 3.2**, i.e. 1.59x its parent -- the two are not the same speed and
  the build used to carry the parent's straight through.
- **THE CLOCK CAN QUANTISE THE CONSTANT.** With the step at a correct 3.0 and
  the interval at 0.051, the build still flew at 43.8 deg/s, because
  `_update_seek` zeroed its accumulator instead of subtracting: three 16.67 ms
  frames is 50.0 ms, just under 51, so every seek waited a fourth -- 66.7 ms.
- **THE NEW NO-HIT RECORDING CONFIRMS THAT CAP.** 101 clean capped arcs fit at
  a **58.65 deg/s median**, against the build's delivered 58.82. The suspected
  curvature discrepancy was therefore not the maximum: Godot was aiming at
  `Player.global_position`, which is Wildfire's FEET. Seeking now aims at the
  live collision-box centre (18 px above the origin standing, 12 crouched), as
  does the contact geometry. This corrects the local paths without disturbing
  the independently confirmed turning circle.
  Nothing in the file read wrong. Only measuring THIS BUILD the way the video
  was measured found it. `_check_delivered_turn_rate()` now fits the rate out of
  the running physics.
- **The split is a 180 degree REVERSAL, not a reflection.** MEASURED: the fan's
  centre line sits -4.0 deg from the reversed heading with **sd 1.1**, against
  sd 47.8 for the wall normal, 92.2 for the reflection and 39.3 for the bearing
  to the player. The SPREAD is the discriminator -- all four means sit near zero
  on four samples, only one holds still. The -4 is the parent still turning
  during its final samples. The decompiled `BounceBullet` reflection is a real
  fact about the client's generic bouncing projectile; Hive's bullet does not
  bounce.
- **The two shards stand 45 degrees APART**, not 45 degrees each. USER-STATED
  "the shards split at a 45 degree angle" and MEASURED at 42.4 +/- 2.1 as the
  included angle. The build had it as +/-45, i.e. twice the real fan.
- **Hitbox is an 18 px SQUARE for every stage.** The 8 came from a 640x360
  re-encode read at an ASSUMED 1.28 px/logical, which was never a measurement of
  anything. Properly: 280 bullet blobs averaged into one radial profile, flat
  across the middle 12 video px and **17 px full-width-at-half-maximum on both
  axes** -- 19.5 logical. 18 is the sprite's own edge, before the bloom tail.
  This is the size of the thing you SEE; a debug-hitbox capture is what would
  separate sprite from collider.
- **SEEKING STOPS AT 7 SECONDS; the bullet does not.** USER-STATED: "after 7
  seconds, the seeking bullets stop seeking and go in a straight line in
  whatever direction they were going." `seek_seconds` is a cutoff on the
  STEERING only -- past it the bullet keeps its speed, keeps the heading the
  last seek tick left it on, still splits on the wall it eventually reaches, and
  still runs out its own 30 s runaway guard. Easy to read as a lifetime; it is
  not one, and `max_lifetime` stays what it was.
- **THE PLAYER DOES NOT INTERRUPT A PROJECTILE.** USER-REQUIRED: "they should
  still exist even after hitting the player ... should not be interupted by the
  player at all." A bullet passes straight through -- same heading, same speed,
  still seeking -- and only a SURFACE ends a flight.
  **THIS REVERSED A PREVIOUS PASS.** That pass was told "projectiles dont
  dissapear once they hit the player" and read it as a complaint rather than as
  a DESCRIPTION OF THE REAL GAME, and added `queue_free()` on contact. The build
  had it right already. There is no verb of request in that sentence, and the
  build already matched it -- both of which say "statement", not "bug report".
  Damage stays governed by the player's own 1500 ms i-frames (DECOMPILED
  `canBeDamaged`), with no per-bullet hit memo: a bullet crosses the player's
  16 px box in a quarter of a second and cannot land twice inside the window.
- **Residue lasts 1.5 s.** Note it matches the player's own 1500 ms
  invulnerability, so standing in a patch costs 45 once, not twice -- a
  consequence of two separately sourced numbers, not something to rely on.

## THE ELITE HIVE -- the harder variant, and what the video really says

`Room.HIVE_ELITE_*` and the `hive_elite` map; `HiveBoss.elite` is the only
switch. Same room, same art, same boss, same firing table -- three differences
and nothing else.

- **25,000 damage a stage** instead of 20,000. USER-STATED.
- **Projectiles do 25% more damage**: bullet 20 -> 25, shard 35 -> 43.75,
  residue 45 -> 56.25. USER-STATED, "bulets do 25% more damage". CONTACT damage
  is NOT scaled -- the boss's body is not a bullet, and 45 is the figure the
  user gave for it.
- **One tick constant, 1.25**, over every clock and every speed in the fight:
  the firing cycle, the six phases inside it, the stage floor, the bullet and
  shard speeds, the seek interval (and therefore the turn rate), the seek
  cutoff, the runaway guard, the residue's life and thin-out, and the
  `speed_scale` of every sprite the fight owns.

### The constant is MEASURED, and it is set from the BULLET, not the clock

The user's capture is `~/Desktop/Screen Recording 2026-09-04 at 7.03.38 PM.mov`
-- 40 s of an `scHard` Hive fight, watched in a browser, 2880x1748 at 60 fps
with a 48 fps source (a clean 5:4 pulldown, so the timestamps are real time).
The control is `~/Downloads/Starbreak No Hit Wildfire Hive Solo - Thaash
(1080p).mp4`, a solo regular run in the same room -- true 60 fps, no dropped
frames, no cuts. **Both were measured with ONE pipeline**, so nothing below
rests on a constant this project had already stored.

**EVERY SCALE IS OVER-DETERMINED BY THE ROOM'S OWN LEDGES.** The twelve
platforms' centre spacings are 224 / 352 / 336 logical (`HIVE_ONE_WAY_RECTS`),
and each capture reproduces all three at one px-per-logical:

    regular            0.9598 / 0.9602 / 0.9598      -> 0.9599
    elite, segment D   1.7723 / 1.7742 / 1.7738      -> 1.7735
    elite, segment E   2.5859 / 2.5880               -> 2.5870

Three ratios landing on one number cannot happen at a wrong scale. The
cross-check is the boss's drawn art: 153.1 x 197.9 logical in the regular
against 147.7 x 195.7 in the elite.

**THE ELITE CAPTURE CARRIES ITS OWN CONTROL.** Its zoom changes twice, so the
same bullets were measured at two scales 46% apart and answered
**151.26 and 150.99 logical px/s** -- 0.2%. Against the regular's **121.98**,
the ratio is **1.2390**.

**THE FIRST BUILD SET THE CONSTANT FROM THE FIRING CLOCK INSTEAD AND THE USER
CAUGHT IT.** The clock is the roundest of the five numbers below -- 3.025 s
against 2.024 s, i.e. 1.4945, a clean 1.5 -- and it is also the most precisely
measured, so it looked like the obvious ruler. USER-REPORTED: "the bullets seem
a little fast." They were, by 1.5 / 1.239 = 21%.

### THE REAL ELITE HIVE DOES NOT SCALE EVERYTHING BY ONE NUMBER

This is a finding, not a measurement failure, and it is the thing to read
before re-tuning anything here. One pipeline, both captures:

    firing cycle       3.025 s -> 2.024 s        x1.49   (9 and 6 cycles,
                                                  six holes each, fitted)
    seek turn rate     ~57 -> ~77 deg/s          x1.35   (the cap's own bump in
                                                  the fitted-arc histogram)
    bullet speed       121.98 -> 151.1 px/s      x1.24   (0.25 s chords)
    residue lifetime   ~0.79 s -> ~0.77 s        x1.00
    boss body loop     1.85 s -> 1.85 s          x1.00   (autocorrelation of the
                                                  boss's own pixels; both
                                                  captures peak at lag 55 and
                                                  111 frames)

The last two are why the capture can be trusted to be playing at 1x: a slowed
video would stretch them, and they match the regular run exactly.

USER-REQUIRED that one constant covers all of it anyway -- "the bullet speed
firing rate and animations and things like that should be changed by the same
constant" -- so the build applies one. **WHAT 1.25 COSTS, said plainly:** the
volleys come every 2.40 s against the capture's 2.02 s, so the barrage is about
17% thinner than the real Elite Hive's. `HiveBoss.ELITE_TICK_SCALE` is the one
line; 1.35 splits the difference and 1.4945 reproduces the firing clock exactly.

### AND IT FOUND A BUG IN THE REGULAR HIVE: `BULLET_SPEED` IS 8.7% HIGH

`HiveProjectile.BULLET_SPEED` is 132.6, measured off this same regular capture
**at 0.871 px per logical**. That scale is the pre-correction one: the Hive room
was re-emitted at 1440 x 414 rather than 1588 x 458, which moves the capture's
scale to 0.9599 -- and the boss's own `CAPTURE_RECT` and spawner offsets were
carried across that correction while the projectile speeds were not.

    132.6 x 0.871 / 0.9599 = 120.32       the rescale
    121.98                                 measured directly, this pass
    the two agree to 1.4%

So the build's regular bullet is ~9% faster than the real game's, `SHARD_SPEED`
210.9 is high by the same factor (-> ~191), and the elite inherits it: at tick
1.25 the elite bullet delivers 165.75 against the video's 151.1. **NOT CHANGED
IN THIS PASS** -- it alters a fight the user plays and was not what was asked
for -- but it is a one-line correction with a measurement behind it now, and it
is the other half of "the bullets seem a little fast".

### The portal, and what is checked

- **On the platform above the regular Hive's**, USER-PLACED.
  `ESCHATON_PLACEHOLDER_RECTS[46]`, Rect2(2165, 1342, 53, 83), standing on
  `Rect2(2112, 1424, 112, 15)` -- the next one-way platform up from the plain
  portal's, with none between. `hive_verify` checks the RELATIONSHIP, not a
  copied literal.
- **Difficulty is "Hard" for Hive and "Very Hard" for Elite Hive**,
  USER-REQUIRED, and the yellow "Elite missions have increased difficulty and
  better loot" notice moved with it: `HIVE_MISSION_ELITE` is false now, because
  that sentence describes the OTHER portal.
- **The name is "Elite Hive" and the description is the plain mission's**,
  which is what the decompiled `descriptionMap` does for every elite pair it
  ships -- "Elite Fire Forest", "Elite Fungus Cave", "Elite Graveyard" all carry
  their plain mission's description verbatim and differ only in name and flag.
- **The art is the stock `lobby.scportal`, and that is a known gap.** EGY draws
  `base.ehulkportal` because a live capture identified it; nothing in the
  shipped set has been identified as Star Cathedral's elite portal. One capture
  of the Elite Hive portal in Eschaton settles it.
- `tools/hive_boss_probe.tscn` 328/328, `tools/hive_verify.tscn` 87/87,
  `tools/travel_verify.tscn` 62/62. The elite section runs LAST and on its own
  map, per the probe-step rule, and drives everything rather than reading it:
  the firing rate is counted out of the running clock over two whole cycles,
  the speed is read off a projectile the boss actually launched, and the
  residue's life off a patch a shard actually left.

### The tooling, which is reusable

`research/tools/video_bullets.py` and `dump_frames_jpeg.swift` are the pass's
own: dump every frame as a JPEG with its sample-table timestamp, mask the
bullets by colour, find compact blobs by box density plus non-max suppression,
link them nearest-neighbour, and take a fixed-duration chord per sample so the
seek's curvature costs under half a percent. The room's ledge spacings are the
scale. It works on any capture of this room and it is what any re-measure of
these numbers should start from.

## Emotes

- **Ten of them, all shipped art**, `emote-*` in the `base` set, on the number
  row 1..9 then 0. `scripts/emote.gd`, `BpbContent.EMOTE_CLIPS`.
- **The shipped names are by MEANING, not appearance**, and four do not line up:
  `hp` is the plus sign, `follow` is GO!, `goodjob` is the thumbs up, `help` is
  the exclamation mark. Every pairing was confirmed by RENDERING the clip
  (`tools/emote_sheet.tscn`), never by reading a name.
- **THE MOTION IS THE ORIGINAL CLIENT'S, DECOMPILED 2026-11-03 (USER-REQUIRED
  "port it")** from its web build, `~/Downloads/SBPE-Web-Guest-Fleet-Mac-v3.16/
  www.starbreak.com/VR1574197275.mvmmoclient.js` (asm.js, with struct layouts
  and a partial name map; `mvmmoclient.exe.c` is no longer on this Mac):
  `EmoteIcon::EmoteIcon`, `EmoteIcon::draw`, the expiry test, WorldClient's
  Emote handler and GameClient's input handler. It replaced a fit to the user's
  recording (a straight 52.25 px/s drift in any direction, 48 above the feet,
  1.4 s, "THERE IS NO ARC") that the code contradicts on every count -- the
  original request had called it an arc. Now:
  - born at the middle of the box, **3 px above its top** (39 over the feet);
  - **an arc**: across rand() % 60 - 30 mPx/ms (-58.6..+56.6 px/s), up 234.4
    px/s, falling at 762.9 px/s^2 -- 36 px up at 0.31 s, nearly back at 0.6 s
    -- in the client's own integer arithmetic;
  - **600 ms in all**: the 198 ms grow-in (state param 70), the held icon, then
    the 198 ms fade-out (param 60) timed to end at 600. The held state's
    authored 1000 ms is never reached;
  - **three at most per player** (a fourth deletes the oldest); **100 ms**
    between sends (`main.EMOTE_COOLDOWN_MS`); drawn clamped inside the screen;
    not drawn while its player is gone.
  - The client draws your own emote only when the server echoes it; ours draws
    it at once (same picture, no round trip).
- **The authored clip is 198 ms in / 1000 ms held / 198 ms out** (`clip_info`
  prints `duration_ms` now -- it used to print `frames * 66`, an assumed rate
  reported as a measurement for every clip), but see above: the client cuts
  the hold to 204 ms.
- **The chat guard is the check that matters.** Ten unmodified number keys is
  exactly the binding most likely to fire while someone types "10 gold".
- **Emotes reach the other players** (2026-11-03, protocol 15): key N sends the
  client's EmoteType N (heart 0, help 1 .. thanks 9 -- `Emote.TYPES`, from the
  attached simulator's `runtime_pb_layouts.json`), the server relays it like
  MT_PLAYER_EMOTE -> MT_EMOTE, and each other player draws it over that
  player's puppet in the same room (`Net.send_emote`, checked in
  `tools/net_verify`). The simulator has no emote behaviour of its own (its
  server never answers MT_PLAYER_EMOTE).

## Falling

**SUPERSEDED 2026-09-24 (docs/MOVEMENT_CAPTURE.md): the player's fall caps at
40960 units = 312.5 px/s, read off the live client in three rooms on both
shells, and NOTHING caps the rise.** Gravity 86 stands. The 50000 below is the
Move message's default and does not govern the player; the 383.3 video
figure was a scale error.

- **Gravity is 656.1279, the client's own.** DECOMPILED: both constructors set
  `gravityAccel_ = 0x56` = 86, `WorldObject::addTime` integrates
  `yvel_ += yaccel_ * moveDT` with moveDT in MILLISECONDS, and
  86000 / 131.072 = 656.1279. The 660 it replaces was a round number this
  project picked; the docs' own three jump-arc fits (650.5 / 648.1 / 656.3) and
  thirteen measured fall parabolas (median 651) all sat nearer the client's
  figure than 660 did. `STAT_GRAVITYACCEL` scales it by a percentage, so 86 is
  the BASE.
- **Falls DO accelerate, and this was checked when disputed.** Three fall onsets
  in the user's capture ramp from 0 at 623 px/s2 over ~0.5 s, and across 332
  rest-to-descent transitions the fastest reached only 222 px/s after 67 ms --
  none of 332 reached 300. Constant-speed falling needs every one at 381 within
  a frame.
- **The fall CAPS at 381.47 px/s and then holds it.** DECOMPILED: the `Move`
  message defaults `minyvel_`/`maxyvel_` to -/+50000 and `WorldObject::addTime`
  clamps to them every step; 50000 / 131.072 = 381.47 through this project's own
  `CLIENT_VELOCITY_UNIT`. MEASURED at 383.3 top speed off the Hive capture, with
  a 0.35 s stretch holding 355-376 -- agreeing to 0.5%.
- **It was 760, which is unreachable**: at gravity 660 that needs 438 px of free
  fall and the Hive room's interior is 422. USER-REPORTED as "in godot the
  character accelerates as he heads toward the ground; in the actual game there
  is no acceleration" -- both halves true, and the cap being out of reach is why.
  Gravity itself was never wrong (a quadratic fit to thirteen descents gives a
  median 651 against 660).
- **The clamp is symmetric**, so the rise is capped at 381.47 too. Nothing
  reaches it below Jump stat 64.
- **One `_integrate_gravity()`, not four copies.** It was four.
- **Moving gravity RE-DERIVES what was fitted on top of it.** The sideways
  Blast's lift went 115.0 -> 114.6775 so its MEASURED apex (11.00) and airborne
  ticks (22) still hold; those are the footage readings and the lift speed is
  the derived constant. Two checks that asserted `-115.0` directly broke on that
  and now read the field instead -- a check written against a constant's value
  tests nothing and breaks first.

## Dropping through a one-way floor

- **ENDING A DROP IS ONE OPERATION**, `Player._end_floor_drop()`, and it was
  two. Dropping turns layer 2 off and `_drop_timer` is the only thing that turns
  it back on. `_begin_knockback()` cancelled a drop by zeroing that timer --
  correctly, a hit takes you off a floor you were dropping through -- but did
  NOT restore the mask, and `_update_drop_timer()` returns immediately once the
  timer is zero. **Every platform in the game then stopped colliding for the
  rest of the session**, until a fall out of the world happened to call
  `_reset_player()`, the one place that did both. USER-REPORTED: "after a while
  all platforms stop working and the player just falls straight through."
- **The fix was NOT to add the missing line in a third place.** Two lines that
  must always happen together, spread across three call sites, IS the defect --
  the same shape as HomeChest (seventeenth pass) and the four copies of the
  gravity integrator.
- **The drop clock runs on EVERY path** now, beside the hit clocks, because it
  governs COLLISION and collision is simulated on every path. It used to sit in
  `_update_timers()`, below the hurt gate and the panel gate -- so a drop that
  started just before a hit, or just before the inventory opened, kept falling
  with platforms disabled and no clock running to re-enable them.
- **The check is on the MASK and on WHICH SURFACE CATCHES THE PLAYER**
  (`hurt_probe`). Its first version asked only `is_on_floor()` -- true on the
  solid floor far below as well -- and so passed on the broken build. It asserts
  the player lands at the platform's own y now, and fails three ways when the
  defect is put back.
- **The one-way probe rays start 8 px ABOVE the feet** (reach below: 6 px, as
  before). Moving platforms (the Elite Graveyard ship's ledges) move before the
  player each frame and carry it only inside its own `move_and_slide`, so when
  Down + Jump is read a rising ledge's top is already a tick of rise above the
  feet. From 2 px up the rays started inside the ledge once it rose faster than
  120 px/s (the swoop climbs ~3 px a tick) and saw nothing: USER-REPORTED
  "still cant go down through a platform while the ship is moving".
  `egy_ledge_drop_probe` presses the real keys through the whole fight.
- **A scripted `Input.action_press/release` lands on the NEXT physics frame**
  (Godot: "the earliest we can react to it is the next physics tick"). A test
  that releases Jump and at once starts another jump gets that jump cut short
  as if the button were let go -- wait two physics frames between them.

## READ THIS BEFORE TOUCHING ART

**Dump the shell's states and look at them before you animate anything.** The rig
usually already holds the finished animation -- see the Duskwing Warp section at
the end of this file, and the "render a clip outside Godot" entry under Settled
facts. Compositing an effect over a locomotion pose is the wrong shape of answer
and has now cost a full pass.

[`docs/BPB_AND_TEXTURES.md`](BPB_AND_TEXTURES.md) — what a `.bpb` is against
what the PNGs are, the 1 logical = 2 atlas px chain, duplicate clip names,
ORPHAN sprites, how to find a piece, and the traps each of which has cost this
project a round trip. It is short and it is the file that would have prevented
most of the wrong turns recorded below.

## The `sc` art set, and how to get anything out of it

Hive's room and everything in it is the **`sc`** set (Star Cathedral) -- the
capture's own HUD says `sc 19` in the corner. `scboss` is a DIFFERENT, much
larger boss (`scboss.bossbody` is 993 x 942) and is not this fight.

**Identified so far**, all confirmed by rendering and looking:

| piece | clip | logical |
|---|---|---|
| boss body | `sc.spirithive` s0 | 116 x 224.5 |
| boss vines | `sc.spirithiveoverlay` s0 | 132.7 x 204.3 |
| mouth idle / fire | `sc.spiritspawner` s0 / s1 | 53.5 x 68 |
| bullet | `sc.spirit` s0 (s1 = fade) | 25.8 x 21 |
| shard | `sc.sliver` s0 (s2 = fade) | 30.5 x 24.6 |
| residue | `sc.shard` s1 | 29 x 30.7 |
| platform | `sc.mledge96` (also 64 / 32) | box 86.8 x 51.5, LEDGE 61.5 x 31.5 |
| border tile | `sc.step` | 48 x 16 |
| ceiling lamp | `sc.lamp` | 96.8 x 152.1 |
| backdrop | `sc.mbg2` / `sc.mbg` / `sc.mbg3` | 1411 x 566 / 584 x 470 / 639 x 651 |
| arches | `sc.arch` / `sc.farch` / `sc.warch` | 96 / 118 / 163.6 wide |

**THE ROOM IS COMPOSED NOW, and the table above is superseded in two rows.**
The twelve free-standing platforms are `sc.fledge160`, not `mledge96` --
`mledge*` are the BACKGROUND shelves and they are inside `sc.mbg2` already, and
the wall-connected thirteenth is not an `fledge` at all (orphan sprite 709,
tiled). The backdrop is `sc.mbg2` and nothing else; `mbg`/`mbg3` are other
rooms. See "The Hive room's art" below for the whole composition, each piece's
match score, and the room's own re-emitted size.

## The Hive room's art -- every piece, and how it was matched

`scripts/hive_decor.gd` draws the whole room now. Nothing in it was chosen by
clip name: the pieces were located by sliding candidate art over a plate of the
real room and keeping the peaks.

**HOW THE PLATE WAS MADE**, because it is reusable for any room the user can
record. `Wildfire Hive solo.mp4` is 72 s at 1080p. The camera CLAMPS at both
ends of the room, so classifying every frame by whether the left or the right
wall is against the screen edge gives two big groups; median-stacking each group
removes the boss, the player and every projectile, and the two plates join at a
measured 960 px overlap (correlation 0.993, so no parallax) into one 2880 x 1080
picture of the WHOLE room. `tools/mapkit/ncc.py` does the matching.

**THE PLATE IS 1:1 WITH THE ATLAS.** One video pixel is one atlas pixel, so two
video pixels are one logical pixel. Three independent measurements:

- the floor band matches atlas page 1 at scale **1.000** (0.836), with 0.99 and
  1.01 both dropping to 0.79 -- a sharp peak, not a plateau;
- the platform matches `sc.fledge160` at atlas resolution (0.841);
- Hive's own silhouette measures **245 px** across the video against the 245
  atlas px `sc.spirithive` + `sc.spirithiveoverlay` occupy.

| piece | art | how |
|---|---|---|
| backdrop | `sc.mbg2`, ONE copy | NCC 0.919; the placement it implies reproduces a second patch at dx 0, dy −1 |
| border band (ceiling, floor, both walls) | **orphan sprite 197**, page 1, atlas (1848,1424) 128 x 105 | found 74 times at up to 0.995, in two rows 128 px apart |
| platform x12 | `sc.fledge160`, 45 frames | one template found all twelve, 0.71-0.98 |
| the wall-connected shelf | **orphan sprite 709**, page 3, atlas (1150,544) 66 x 62, TILED every 32 logical | it is NOT an `fledge` -- no drips, no glow; USER-REPORTED |
| ceiling lamp x6 | `sc.vat`, UPSIDE DOWN, 45 frames | 0.984 on its crown alone |
| floor mist | `sc.floormist`, additive | measured as a BRIGHTNESS: the 30 logical px over the floor read (74, 86, 95) against (10, 12, 15) without it |
| left doorway | `sc.ccoredoor` | 0.914 whole-sprite, flush inside the interior, on the floor |
| right door | `sc.cdoor` | 0.894 on its LEFT 60%, because the wall covers the rest -- it OVERHANGS the room's outer edge by 24 logical |
| residue | `sc.sliverx` s0, 48.5 x 48.0 | was `sc.shard` s1 at 29.0 x 30.5 and USER-REPORTED as the wrong size |
| exit portal | `base.lobbyportal` | USER-IDENTIFIED with a screenshot; the only one of the set's ten portal clips that matches it |

**THE BORDER BAND IS AN ORPHAN SPRITE**, referenced by none of the set's 306
clips -- the same hiding place the Home starfield and the Eschaton nebula were
in, and the reason a name search could never find it. It is held by INDEX, and
`hive_decor_probe` asserts its atlas rect and that it is still an orphan.

**THE `sc.mledge*` CLIPS ARE NOT THE PLATFORMS.** They are the BACKGROUND
shelves, and they are already inside `sc.mbg2`. The earlier pass's 88-vs-86.76
"self-validation" was matching the room's own transcription error against the
wrong family of art. The name is the ledge's width in ATLAS px -- mledge32/64/
96/128/160's cyan lips measure exactly 32/64/96/128/160 -- so `fledge160` is an
**80-logical** ledge and `fledge224` a 112-logical one.

### THE ROOM WAS TRANSCRIBED 10.3% TOO LARGE, AND IS RE-EMITTED NOW

USER-INSTRUCTED, "do it however it looks in the video". `Room.HIVE_*` came from
`docs/hive_map.png` at an assumed 2.000 image px per logical; the plate says the
room is **1440 x 414 logical**, interior 1410 x 384, walls 15 -- not 1588 x 458.
`tools/mapkit/emit_hive.py` reads the plate now and its docstring carries the
whole account, including why the old scale's two "exact" measurements both
failed.

**WHAT SAYS THE NEW SCALE IS RIGHT, beyond the three that pin the plate to the
atlas: at it, the room is ON A 16-LOGICAL GRID.** The twelve small platforms'
centres are spaced 96 / 112 / 112 / 48 / 128 / 128 / 48 / 112 / 112 / 112 / 48,
every one a whole multiple of 16, and their four heights are spaced 32 / 16 /
16. At the old scale the same spacings were 106.5 / 123.5 / 141.5 / 53.5, none
of them whole. A wrong scale cannot turn a ragged set of numbers into a grid.

**AND IT CLOSED AN OPEN QUESTION FOR FREE.** Task 2 below used to ask whether
the re-fitted jump curve was right, because the old map put the first step off
this floor at 68.5 px -- "well ABOVE the 62.8 the fit predicts". At the measured
scale that step is **61.9 px**. The room and the jump curve, fitted from
entirely unrelated captures, agree to 1.4%. The room was the thing that was
wrong; `hive_verify` carries that as a check now.

**THE FIGHT MOVED WITH IT.** `HiveBoss.CAPTURE_RECT`, its six spawner offsets
and `SPAWNER_SIZE` were all read against the room as a fraction of it, so they
carry across by the same x0.9068 / y0.9039: the hitbox is 145.07 x 191.04 and
its top still lands on the ceiling. NOT re-anchored, only rescaled.

Two things did NOT survive the correction and are worth knowing:

- **"the ART is 172.2 wide" is deleted.** `sc.spirithive` is 116 logical and
  `sc.spirithiveoverlay` 132.7; together they measure 245 ATLAS px on the plate,
  i.e. 122.5 logical. Nothing in the shipped art is 172 wide. So how the boss's
  hitbox relates to its sprite is an OPEN question again, and it needs a debug
  capture rather than arithmetic.
- **`docs/hive_map.png` is superseded, not deleted.** It is still the only
  picture of this room with the collision drawn on it, and `HIVE_BOSS_BOX` and
  the platform box HEIGHTS are still carried from it.

### Exporting clips -- the shape that works

Driven from `_process()`, one capture per engine frame, `--quit-after` as a
backstop. Per clip: merge `frame_bounds()` over every frame of the state, HALVE
it to logical, size the SubViewport to that plus padding, put the holder at
`-bounds.position + pad` scaled by the supersample, then `seek_time_ms(frame
.time_ms + 1)` and save. Record where the ORIGIN sits inside the cell and where
frame 0's art sits relative to the origin -- without those two, nothing can be
placed against a hitbox afterwards.

## Taking a hit

`Player.take_damage()`, the same shape `TrainingDummy.take_damage()` has.
Decompiled from `PlayerCharacter::doDamage` / `HitAction` /
`PlayerCharacter::canBeDamaged`; `tools/hurt_probe.tscn` names the source of
every constant. `/hurt [amount]` in chat triggers one.

- **1500 ms invulnerable.** DECOMPILED `lastDamageT_ + 0x5dc < t`, MEASURED off
  the user's capture (four hits, two consecutive gaps of 1500 and 1517 ms), and
  USER-STATED. Three sources agreeing.
- **The 800 ms maximum control lock IS the hit animation.** `Action::speed_ = 100 -
  knockbackResist` is MILLISECONDS PER FRAME, and soldier state 10 is 8 frames:
  8 x 100 = 800 at zero resist. That is also why the client refuses knockback
  at resist >= 100 -- the per-frame time would be zero. The clip is authored at
  66 ms/frame and played at 0.66x to fill the lock.
- **Horizontal knockback is exactly 0.75 of the vertical launch**, DECOMPILED
  from `moveXVel = 0x3c00` against `yVel_ = -0x5000`. The ratio is unit-free,
  which is why it transfers; the raw uPixel figures do not.
- **Direction is a CENTRE comparison** against the attacker, falling back to the
  player's facing when there is no attacker object.
- **The reaction ends on landing OR the animation timeout**, whichever comes
  first. USER-RECORDED on 2026-08-27: the live game returns to its ordinary
  stance on the contact frame and accepts movement immediately afterward. The
  800 ms formula remains the airborne maximum; the 1500 ms damage-invulnerability
  clock is separate and continues after grounded control returns.
- **A fully absorbed hit never happened**: no i-frames, no cancel, no reaction.
  A fully knockback-resisted one still costs health and still starts the window.
- **The launch is the client's own number**: `yVel_ = -0x5000` is
  **156.25 px/s** and `moveXVel = 0x3c00` is **117.1875 px/s**, both straight
  through `Player.CLIENT_VELOCITY_UNIT`. USER-INSTRUCTED over the by-eye 500 ms
  reading, which implied 165.
- **Portals grant invulnerability**: 5 s for a portal to a zone, a shorter
  unquantified window for a door. PUBLIC SOURCE (wiki Portals) and DECOMPILED
  (`invulT()` returns `createT_ + 5000` on a teleport). A separate timer from
  the hit window, because `canBeDamaged` checks the two independently.

## Damage

`scripts/damage_generator.gd`, `damage_rules.gd`, `damage_number.gd`,
`hit_flash.gd`, all decompiled from `mvmmoclient.exe.c`. Measurements and
derivations in `docs/CLIP_MEASUREMENTS_2026_08_20.md`. **The figure itself --
glyphs, colours, sizes, grow keys, motion -- is the live client's, from a
`damage_number_capture.py` recording, and pixel-exact** (`docs/DAMAGE_NUMBER_CAPTURE.md`,
which also carries the whole decompiled draw path; never tune it by eye). The two things most
likely to be got wrong again:

- **Crit chance is a CHARACTER stat**, not a weapon one. Wildfire's base is 0%.
- **HitNumberGraphic units are CLIENT px, which are half a logical px** -- the
  same ATLAS_TO_LOGICAL 0.5 the rest of the project uses.

**EVERY player damage source goes through `DamageGenerator`, and there is no
second way to do it.** The Warp and the Skein were written with their own
hand-rolled `randf_range` + `item.critical_chance` pass and so re-introduced,
months later, the exact bug `_verify_crit_source` exists to catch: crit chance
and crit damage are `PlayerCharacter` StatVals copied into the attack when it is
CREATED, never item fields, and testing an item that has no crit row means
testing against 0. USER-REPORTED, 2026-09-03: "warps and skein don't deal crit
damage correctly, it doesn't seem like they can crit at all." They could not, and
they were missing the character's Damage bonus too. The generator is built once
per attack -- `_begin_warp`, `_begin_skein_swing`, `_begin_skein_spin` -- and
drawn from per target, which is also what makes the spin's third exact:
`DamageGenerator.scale(33)` is the decompiled `scale(0x21)`, it moves the x100
range rather than a finished roll, and it carries the crit rows across. **If you
add a damage source and it does not hold a DamageGenerator, it is wrong.**

The spin's real band is **4-10** on a 15-30 Skein, not 5-10: `scale(33)` takes
min100 1500 to 495 and `next()` truncates once at the end, so the floor is 4
where 33% of 15 rounds to 5. The 5/7/9/10 in the spin capture sits inside both.

## The Duskwing Warp -- the whole spec

Implemented over four passes (2026-09-01/02) against two captures the user
supplied. The mechanic, the numbers, and every wrong turn are below; the code is
`Player._begin_warp` / `_physics_process_warp` / `warp_hitboxes` and
`ShellAnimator.begin_warp`, and the reasoning lives beside each constant in
`scripts_commented/player.gd`.

### The rules (USER-STATED)

- Warps are Special-slot items, **Duskwing-only** (`usable_by`), and a Duskwing
  can only warp with one equipped. Six of them: Warp, Acrotic, Beloid, Daedal,
  Aeon, Tacent.
- Four directions off three keys: **Shift+Left**, **Shift+Right**, and
  **Shift+Down**, which warps down-diagonally in the facing direction.
- **Invulnerable on left/right, NOT on down.**
- **One warp until you land**, unless you have `+1 Air Warp` or the warp was a
  down warp onto an enemy. A down warp onto an enemy restores **all** warps and
  **all** air jumps.
- A warp **cancels any Skein attack**.
- Left/right warps pass **through enemies, bullets, and one-way platforms** but
  not through walls. Enemies and bullets still target you while warping. **A
  wall cancels the warp immediately.** The side warp lasts at most the equipped
  item's Time, but releasing the LEFT/RIGHT arrow that started it ends it early;
  releasing Shift alone does not.
- A down warp keeps one-way-platform collision and ends on the first platform or
  solid floor it reaches. On terrain it returns directly to idle when Down has
  been released, or to the normal crouch loop while Down remains held.
- **Down warp onto something damageable = bounce off it.**
- Down warp + land while holding Down + attack = a **downward** attack, not the
  crouching forward one.

### The stats (USER-STATED, and the stock warp is the odd one out)

| | Speed | Lifetime | Modifiers |
|---|---|---|---|
| Warp (stock) | 220 | 380 ms | **none at all** |
| every tier warp | 240 | 400 ms | the five below |

Modifiers: **+80 Speed** (240 -> 320), **+100 ms Time** (400 -> 500), +1 Air
Warp, +5% Crit Chance, +2x Crit Damage. Speed and Time recolour the existing
tooltip row green; the other three print as bottom lines.

The Duskwing **starts holding the stock Warp** -- granted into its own shell
loadout by `PlayerStats._grant_duskwing_starting_gear`, guarded so a saved
loadout is never overwritten.

### The numbers, all MEASURED

- **Travel speed is `1.954 px/s per point of the Speed stat`**, proportional, NOT
  the affine movement map and NOT px/s literal. Stock 220 -> 429 px/s covering
  **163 px in its 380 ms**, a bit over a third of the Home main room's 449 px
  interior. See `Player.warp_travel_speed` for the two-capture derivation.
- **The down warp's slope is 0.4238 dx per dy -- 67 degrees below horizontal.**
  NOT 45. Four casts, both facings, spread 0.002.
- The purple debug boxes ARE the warp's hitbox (USER: "only the purple ones
  actually interact with the environment"), at the 2026-09-01 capture's own 1.500
  scale:
  - **side warp: ONE box, 69 x 14**, vertically centred on the body's centre and
    **trailing** it by 22.3 px. A trailing box is what "damages enemies passed
    through" needs.
  - **down warp: TWO**, a T under the body -- upper **15 x 19** at (+/-5.7, 0)
    from the feet, lower **43 x 15** at (+/-8, +9).
  - the body box **curls to exactly half its standing height** for a dive.
- The bounce launches at the dive's own vertical speed reversed;
  `rise_velocity_cap` clamps it like anything else.

### THE ANIMATION IS ONE AUTHORED STATE. Do not build it out of pieces.

`assassin` already contains the finished warp animation, body pose and blue comet
trail and white burst ring all baked into one clip:

| state | param | frames | what |
|---|---|---|---|
| **10** | 69 | 16 / 2000 ms | the LEFT/RIGHT warp |
| **11** | 80 | 1 / 66 ms | the LEFT/RIGHT warp ending |
| **12** | 77 | 1 / 11946 ms | the DOWN warp's held dive pose |
| **13** | 0 | 1 / 66 ms | `downend`, the successful enemy-bounce transition |

The state names alone were misleading here. Decompiled `DashAction::handleInput`
changes to GeneralAnim `0x50` (state 11's param 80) when a side warp releases,
times out, or hits a wall. Decompiled `DashDownAction::update` changes to named
`downend` only when its damage hitboxes connect and launch the bounce. Terrain
contact does not play state 13: the second 2026-09-02 user capture shows it going
straight to idle with Down released or crouch with Down held.

The first pass instead kept locomotion running and drew the standalone `warp`
streak clip over it, spun onto the cast with `rotation = velocity.angle()`.
Every part of that was wrong. A warp is one **held action pose**, the way a Blast
cast is. Facing mirrors it; **nothing rotates** -- the dive pose is authored at
its own ~46 degrees and the footage plays it that way even though the dive
travels at 67, which a rotation-and-offset fit settles at +4 degrees, i.e. none.

The standalone `warp` / `bwarpx` clips stay registered because they are what the
original spawns as separate entities, but the controller must not draw them: the
two states above already carry that art and drawing both doubles it.

### The pose must NOT be held by the action timer

USER-REPORTED: "when the player warps on the ground it looks like they're
running." A warp carries several times the caster's top ground speed, so the
instant the pose stops winning, `ShellAnimator._choose_key` falls through to
`absf(velocity.x) > 1.0` and picks the RUN cycle -- the loudest possible wrong
answer. It now hangs off `_warp_key`, a flag the warp owns, with no timer in the
path, and `begin_warp` applies the pose immediately instead of waiting for the
next `_update_state`.

### A warp owns the frame it is cast on, and moves by move_and_collide

`_try_warp_input` used to run in the middle of `_physics_process` and let the
rest of the frame carry on -- gravity, `move_and_slide()` on the walk velocity
already set from the held arrow, the crouch update off the held Down. That wasted
the warp's first frame at walking speed and, on a dive, let the crouch handler
undo the curled hitbox. It returns `true` now and the frame goes straight to the
warp tick.

And the warp moves with **`move_and_collide`, not `move_and_slide`**.
`move_and_slide` is built for walking: it snaps to the floor and projects motion
along slopes, so on the Home basin's slopes or its stepped support it quietly
delivers less ground than the velocity asked for. A warp must cover
`speed x lifetime` exactly. It asks for the whole step and inspects what stopped
it: a wall-normal hit cancels, a floor lands a dive, anything else is slid past.

## THE SKEIN -- the Duskwing's Main, and the whole spec

**All four Skein captures are IN the repo**, at
`docs/references/skein_debugboxes_swings_20260902.mp4` (Home, debug hitboxes,
scale **2.5573**), `skein_debugboxes_down_20260902.mp4` (an ice mission, scale
**4/3**), and the two clean 2880 x 1748 Retina clips
`skein_clean_swing_20260902.mov` and `skein_clean_spin_20260902.mov`. Every
number below is reproducible from them.

The stock **Skein** is in: `/give skein`, and the Duskwing starts holding one.
Damage 15-30, Spin Time 600, Main, Duskwing-only, **no modifiers at all**
(USER-STATED, and the user's own inventory screenshot is the entire stat block).
`tools/skein_probe.tscn`, 126 checks; `tools/skein_sheet.tscn` and
`tools/skein_shot.tscn` photograph it.

### THE RIG ALREADY HELD THE HITBOXES. Nothing here was reconstructed

This is the single most useful thing in this section and it generalises to every
weapon left on the list. **Spriter exports Hit and Vul boxes as data, and the
`.bpb` keeps them per state with their own start and duration** -- `docs/BPB_FORMAT.md`
has said so since it was written (`repeated Box boxes = 8`) and nothing had ever
read them. The Skein's damage boxes are 40-odd rectangles per weapon family; they
were not measured off video, they were READ off `base.assassin`, and the video
was then used to check them.

**The encoding was wrong in the parser and had to be corrected.** Fields 5 and 6
are **ZIGZAG sint32** -- the box's TOP-LEFT in atlas pixels, feet origin, +X
forward, **Y DOWN** -- and fields 7 and 8 are its **WIDTH and HEIGHT**, not the
right and bottom edges their protobuf names suggest. `Box.rect()` had been
`Rect2(-left, -top, left + right, top)`, which is wrong in every term.

**Four independent confirmations, every one of them a number this project had
measured off footage BEFORE the encoding was known:**

| authored | decodes to | already measured |
|---|---|---|
| `assassin` 10, the side warp | 68.0 x 13.0 logical, centred on the body centre, trailing by 22 | 69 x 14, trailing 22.3 |
| `assassin` 12, the dive | 43.5 x 15 and 14.5 x 18 | 43 x 15 and 15 x 19 |
| `soldier` 2, the crouch vul box | 14.5 x 23 | inside Wildfire's own 16 x 24 crouch box |
| `assassin` 20 f2, the nskein forward swing | three boxes | all three of the capture's, to <0.5 px |

`bpb_verify` and `skein_probe` both carry the decode as a regression now.

### The two attacks, and the ground decides which

DECOMPILED, `Flail::attack`: the client looks up the animation for the item's
attack id **in the character's current pose** and branches on what comes back.
A POSE_AIR animation builds a `FlailSpinAction`; anything else a
`FlailAttackAction`. The rig has **no air_up or air_down skein state, only
flags -1**, so every airborne attack is the spin however you are aiming --
USER-STATED, "spinning is what happens if u attack midair".

| pose | flags | state | frames | damage boxes |
|---|---|---|---|---|
| forward | 4 | `skein` 15 | 4 / 264 ms | 0 / 2 / 3 / 2 |
| up | 15 | `skein` 16 | 4 / 264 ms | 0 / 2 / 7 / 6 |
| crouched forward | 7 | `skein` 17 | 4 / 264 ms | 0 / 2 / 3 / 2 |
| down | 29 | `skein` 18 | 4 / 264 ms | 0 / 2 / 6 / 6 |
| spin | -1 | `skein` 14 | 33 / 2178 ms | 3, identical every frame |

**Frame 0 of every state carries no damage box.** That is the "brief startup"
the public sources give the aerial attack, and it is true of the grounded ones
too.

**The up swing and the down swing are CHAINS, not single boxes** -- six or seven
overlapping rectangles stepping diagonally along the whip. The forward swing is
three: a long sweep, a shorter one under it, and a tip box out at 60 logical px.
The down swing's chain descends **past the feet**, to +32.5 logical, and passes
through the platform the caster is standing on. All of that is visible in the
user's captures and reproduced in `artifacts/skein_sheet.png`.

**The spin is three concentric boxes**, not one: 61 x 35.5, 49 x 49.5 and
32 x 58.5 logical, all centred on (+0.5, -16.75). That is what the capture's two
apparent blobs (70.4 x 50.8 and 56.3 x 68.4 for the nskein) resolve into once the
middle box is separated out -- reading them as two rectangles is what made the
first pass's numbers disagree with the rig.

### The numbers

- **The swing is 264 ms and repeats with NO gap.** MEASURED three ways: 16 video
  frames per cycle in `skein-test-vidomon.mp4`, and again in the two clean
  captures, where the peak of the whip's blue streak recurs at 0.7000 / 0.9667 /
  1.2333 s -- 16 frames each time. Four authored frames of 66 ms at a 60 Hz tick
  is 16 ticks, so the action covering its own animation exactly reproduces it.
  `_main_cooldown_timer` is deliberately zero.
- **The spin lasts the item's own Spin Time** -- `FlailSpinAction::moveTime_`,
  600 ms on the stock Skein. Both spins in the hitbox capture ran 717 and 733 ms
  and both were ended by LANDING, not by timing out, which is consistent with
  the recorded weapon being one of the 800 ms tiers.
- **The spin re-arms its damage every 100 ms.** DECOMPILED: `hitTime_ >= 100 ->
  AttackAction::resetDamaged()`. PUBLIC SOURCE says the same ("hits every
  100 ms").
- **Each spin hit is 33% of the listed damage.** DECOMPILED: the air branch runs
  the item's roll through `DamageGenerator::scale(0x21)`, which scales the
  minimum and the spread alike. PUBLIC SOURCE agrees ("one-third listed
  damage"), and so does the footage -- the spin capture shows 5, 7, 9 and 10
  over one target, which is exactly 33% of a 15-30 roll.
- **The spin's sound retriggers every 150 ms** (`soundTime_ > 0x95`, carry 0x96).
  Ground sound is `desc_->sound_` = `duskwing/skein.ogg`; the spin's is
  `desc_->altsound_` = `duskwing/skeinspin.ogg`.
- **One hit per target per swing, however many boxes cover it.** DECOMPILED,
  `AttackAction::doHitboxes`: the client keeps one already-damaged set per hit-box
  GROUP, and every Skein damage box shares one id. The `extraHit_` modifier is
  what buys a second one, 20 ms after the first (`FlailAttackAction::update`);
  the stock Skein has none.
- **The spin does not touch gravity or air control.** Neither flail action
  overrides `Action::allowAirMovement`, which defaults true, and a parabola fit
  to the caster's own spin in the capture reads 1648 px/s2 rising and 1645
  falling -- the decompiled 656.13 at that clip's scale, i.e. unchanged. That fit
  is also a free cross-check on the clip's pixel scale: it gives 2.512 against
  the 2.5573 the map's geometry gives, agreeing to 1.8%.

### The rules

- **You cannot move while hitting.** USER-STATED, "if u are running and start
  hitting with skein u stop". It rides `_main_action_timer`, which
  `_apply_horizontal_motion` already pins to zero on the ground, so the existing
  gun rule delivers it. Releasing [D] ends the swing and the held arrow is
  honoured on the SAME tick -- USER-STATED, "when u release the hitting key u
  will begin running immediately", and `_end_main_action_on_release` runs before
  `_apply_horizontal_motion`, which is what makes it the same tick.
- **Invulnerable while spinning.** USER-STATED, and the rig says it in its own
  data: state 14's vul box is authored at **zero size**, which is how `assassin`
  spells invulnerable everywhere else too (the side warp and the enemy-bounce
  pose both carry one).
- **Landing ends the spin.** USER-STATED; `canTransToGround_` is false on the
  spin action.
- **A warp cancels either half.** USER-STATED; DECOMPILED as well --
  `FlailAttackAction::handleInput` and `FlailSpinAction::handleInput` both end
  the action on a DASHLEFT or DASHRIGHT input.
- **A jump cancels either half.** Both actions set `jumpCancels_ = true`, and
  PUBLIC SOURCE says it in words: "Grounded Skein attack can be cancelled
  immediately by jump or Warp."
- **Facing is latched for the whole swing** (`canChangeFacing_` is false).

### The DOWN aim is not the gun's DOWN aim, and that is measured

`_get_main_aim_direction` sends a grounded Down with no arrow FORWARD. That is
Wildfire's measured rule and it stays. The Skein needs its own, and the second
capture settles it: across 20.0-21.3 s the caster fires four separate down
swings and **the camera does not shift a single pixel** -- and that camera is
locked to the player, so no horizontal arrow was held. So **a bare Down aims
DOWN** for the Skein. Holding an arrow as well gives the crouched FORWARD swing,
which is the only other state the rig has for a crouching character; that half
is INFERRED.

### Two things worth knowing that came out of the captures

- **BOTH debug-hitbox captures are the `nskein` BLOCK, not the stock Skein.**
  The user said so of the spin ("notice that it isnt the stock skein") and the
  box tables prove it of the swings too: `assassin` state 20 frame 2 reproduces
  all three measured boxes, and state 15's are visibly smaller. The weapon in
  those clips is therefore one of the four blade Skeins -- Cobalt, Sapphire,
  Berylblade or Vitreous -- since they are the maps authored for that block. See
  "THE STANDARD SKEIN SERIES" below; the naming is a trap, and the state block
  called `nskein` is NOT the map called `nskein`.
- **The Duskwing's collision box does not shrink when it crouches.** The down
  swing is the authored `crouch_down` state, so Down was held for all of it, and
  the green debug box measures 19 x 42 video px at that clip's 4/3 scale
  throughout -- 14 x 32, the STANDING size. This build shrinks it to 14 x 21.
  Not changed here: it is a movement constant and out of this task's scope, but
  it is now a measured discrepancy rather than a guess, and the capture is in
  hand.

### WHAT ELSE IS IN THE `assassin` RIG -- the Duskwing's remaining weapons

Dumping the rig for the Skein mapped the whole shell, and this is the shopping
list for every Duskwing item after it. **54 states, 29 character maps.** Run
`tools/skein_box_dump.tscn` for the boxes; `--clip=soldier` for the Wildfire.

| states | family | shape | what it is |
|---|---|---|---|
| 0-9 | (unnamed) | preview, idle, crouch, run_start, run, jump, air, fall, hit, death | locomotion, all in already |
| 10-13 | (unnamed) | 16f warp, 1f warp end, 1f dive, `downend` | the Warp, in already |
| **14-18** | **`skein`** | 33f spin + four 4f swings, one whip part per frame | **the COIL Skeins: the stock one and the Nacre, both in now** |
| **19-23** | **`nskein`** | same shape, bigger boxes, plus blade / handle / bead-chain parts | **the four BLADE Skeins -- Cobalt, Sapphire, Berylblade, Vitreous, all in now; and what both captures show** |
| **24-28** | **`pskein`** | 33f spin + four **6f** swings | **the exotic pair: the MOTLEY is in (map `pskein2`); the Polychrome is the block's own default art and is not defined yet** |
| 29-33 | `bskein` | same shape as `skein` | the fire Skeins |
| 34-39 | `baetyl` | 3f / 198 ms, boxes only on the two crouch poses | **Baetyl**, a Main the wiki lists in the Skein series |
| 40-46 | `stonebow` | 6-8f / 528 ms, boxes only on the two crouch poses | a Wildfire weapon the Duskwing can also hold |
| 47-53 | (unnamed, param 27) | 3f / 198 ms | UNIDENTIFIED -- a weapon family with no name |

Character maps beyond the four skein stems: `killer`, `baetyl`, `pskein2`,
`bskein2`, `skein2`-`skein5`, `stonebow`, `nbow`, plus the cosmetics
(`hoodless`, `helmet1`, `xmas`, ...). **`skein2`-`skein5` are MAPS, not
families** -- and so is the map called `nskein`. A map paints art into a block;
it does not select one, and the two names do not line up. Which map belongs to
which block is settled below, and by `tools/skein_map_probe.tscn`.

### The Duskwing had no sound at all, and that is fixed

`Audio.shell` selects the per-shell sound folder and **nothing had ever set it**,
so it sat on `"wildfire"` for the whole project. A Duskwing played Wildfire's
sounds, and for the ones only it has -- `skein`, `skeinspin`, `warp`, `awarp`,
`baetyl` -- it played nothing and warned once per file. `Audio` follows
`PlayerStats.shell_changed` now, lower-cased, falling back to `wildfire` for any
shell with no folder. The Skein's two sounds are DECOMPILED to their fields:
ground is `desc_->sound_`, the spin is `desc_->altsound_`.

### Still open on the Skein

- ~~**Does the spin repeat while [D] is held?**~~ **ANSWERED, and the other
  way.** USER-STATED (2026-09-03): "I shouldn't be able to continuously spin by
  holding down d. I should have to press it again every time I want to start a
  new spin." So the `standardOnly` flag in `Flail::attack` is what it looked
  like: only the STANDARD attack repeats. The ground swing still repeats with no
  gap -- that half is MEASURED, 16 video frames per cycle in three captures --
  and `_skein_spin_armed` gates the air branch to one spin per press, re-armed
  on release. Not on landing: "press it again" is one spin per press.
- ~~The tier Skeins are deliberately absent.~~ **The five STANDARD ones are in
  now** -- see "THE STANDARD SKEIN SERIES" below -- ~~and so is the exotic pair's
  first half~~, **the MOTLEY**; see "THE MOTLEY". What is still absent is the
  Polychrome, which rides the same block, and the fire Skeins on `bskein`.

### The stripper is checked in now

`research/WHERE_THINGS_ARE.md` described a GDScript-aware comment filter that
produced `game/scripts/` from `research/scripts_commented/` and the tool itself
was never in the repo, so nothing could check the two copies had not drifted.
It is `research/tools/strip_comments.py` now, and it runs as a DRIFT CHECK by
default -- code only, blank lines and trailing space ignored, because the
original stripper's blank-line handling cannot be reproduced from the files it
left behind and reformatting 48 files to match a new one would bury a real change
in noise:

```bash
python3 research/tools/strip_comments.py
```

48 files, 0 drift. Run it before claiming the two trees agree.

## THE STANDARD SKEIN SERIES -- the five tier Skeins, and the naming trap

Added 2026-09-03, on top of the stock Skein. `/give nacre`, `/give cobalt`,
`/give sapphire`, `/give berylblade`, `/give vitreous`, each with the modifiers
by name (`/give berylblade cd leech extra hit`). 105 new checks in
`skein_probe.tscn` (415 total now, with the Motley's), and three artifacts:
`research/artifacts/skein_series_sheet.png` draws all SEVEN Skeins swinging and
spinning with their own boxes -- six columns wide, because the Motley's swing
needs six and the standard rows leave the last two cells empty rather than the
sheet cropping the one row that uses them -- `skein_map_sheet.png` is the
evidence for the family assignment below, and `skein_tooltip_*.png` are the real
UI's tooltips against the two the user photographed.

### The numbers, off the user's own wiki capture

| # | item | damage | stock Spin Time | family (states) | map | loot clip |
|---|---|---|---|---|---|---|
| - | Skein | 15-30 | 600 | `skein` 14-18 | `skein` | `loot-skein` |
| 1 | Nacre Skein | 25-40 | 600 | `skein` 14-18 | `nskein` | `loot-nskein` |
| 2 | Cobalt Skein | 35-50 | 600 | `nskein` 19-23 | `skein2` | `loot-skein2` |
| 3 | Sapphire Skein | 45-60 | 600 | `nskein` 19-23 | `skein3` | `loot-skein3` |
| 4 | Berylblade Skein | 55-70 | 600 | `nskein` 19-23 | `skein4` | `loot-skein4` |
| 5 | Vitreous Skein | 65-80 | 600 | `nskein` 19-23 | `skein5` | `loot-skein5` |

Damage climbs +10/+10 a tier off the stock. USER-SUPPLIED: the wiki table for
the whole column, and a tooltip capture of an Experimental Berylblade that
independently confirms 55-70.

### THE STATE BLOCK NAMED `nskein` IS NOT THE MAP NAMED `nskein`

This cost the most time and it is the one thing to carry forward. The rig has
four Skein state blocks and ten Skein character maps, and the names line up on
neither axis. A map does not SELECT a block; it paints art into one, and blanks
the weapon in the others by remapping its parts to -1.

The rig holds two SHAPES of standard Skein and a block for each:

- a **coil**, drawn from one whip part per frame. That is `skein`, 14-18. The
  stock Skein and the Nacre ride it, and the `nskein` map fills that one part
  while HIDING the blade, handle and bead parts of the other block.
- a **blade on a bead chain**, which needs parts states 14-18 simply do not have.
  That is `nskein`, 19-23. `skein2`-`skein5` fill those and hide the coil; in
  states 14-18 they draw **nothing at all** -- a Cobalt Skein put on the stock
  block swings an empty hand, which is exactly what the first pass produced.

Three independent things agree:

| evidence | says |
|---|---|
| `tools/skein_map_probe.tscn` | `skein2`-`skein5` substitute art for block 19-23's blade/handle/bead parts and hide 14-18's whip; `skein`/`nskein` do the reverse |
| `tools/skein_map_sheet.tscn` | every map drawn against every block: the empty-handed cells are unmistakable |
| the user's wiki capture | row 1's Nacre icon is a COIL like the stock's; rows 2-5 are blades |

The sound folder is a fourth: `duskwing/` holds exactly four Skein sound pairs
(`skein`, `nskein`, `pskein`, `bskein`), one per BLOCK, and `melee_family` picks
both the block and the sound. So a Cobalt plays `nskein.ogg` and the Nacre plays
`skein.ogg`.

Consequence worth knowing: the four blades reach **6 logical px further** than
the two coils on the forward swing (66.0 against 49.0 at frame 2), because they
are on the bigger authored table. That is not a balance choice, it is the rig.

### The five modifiers, and how they print

USER-STATED: "all standard skeins besides stock have the same modifiers", and
the values come off the user's two tooltip captures. `_skein_modifiers()`:

| modifier | step | prints as |
|---|---|---|
| Spin Time | +200 | folded INTO the stock row, green: "Spin Time: 800" |
| Crit Chance | +5% | appended |
| Crit Damage | +2x | appended |
| Leech | +1HP | appended |
| Extra Hit | +1 | appended |

Spin Time is the only one that folds, because it is the only one the item
already has a row for -- which is why `spin_time_ms` joined
`ItemData.TOOLTIP_ROW_PROPERTIES`. The other four are base-0 and append, crit
rows first; `Leech` and `Extra Hit` went into `MODIFIER_ORDER_OVERRIDE` because
the alphabet would otherwise put Extra Hit first and both captures have Leech
first. MAX_APPLIED_MODIFIERS is 4, so no roll ever shows all five: the user's
Prototype capture is the four-modifier cap, their Experimental one is three.

~~Crit Chance and Crit Damage needed no new code -- `PlayerStats._sum_equipment_value`
already folds an equipped item's `critical_chance`/`critical_damage` into the
effective stats, which is the same path the tier Warps use.~~ **They needed the
opposite, and that is fixed now: see "WEAPON CRIT IS THE WEAPON'S" below.**
Folding a weapon's rows into the character was the bug -- it made a Warp's
rolled Crit Damage apply to the Skein too.

### Leech and Extra Hit

Both are new `ItemData` fields and both are latched at the start of the attack,
beside its damage roll.

- **Extra Hit is the GROUND SWING's alone.** USER-STATED: "ONLY while stand
  hitting. It just does two hits." DECOMPILED agrees -- `extraHit_` is read in
  `FlailAttackAction::update`, not `FlailSpinAction` -- and the mechanism is a
  re-arm of the action's damaged set 20 ms after the swing's first hit, not a
  per-target counter. `Player._advance_skein_extra_hit`. The spin keeps its own
  100 ms cadence and takes nothing: six hits over a 600 ms spin, not twelve.
- **Leech is +1 HP per target hit, and does NOT double with the extra hit.**
  USER-STATED, "+1hp per hit (doesnt double w exhit)". `_skein_leeched` is a
  second set alongside `_skein_hit` for exactly this: the extra hit's re-arm
  clears the damage set and leaves the leech set alone.
- ~~A spin's 100 ms re-arm clears both, so every spin tick does leech.~~
  **SUPERSEDED, 2026-09-03.** USER-STATED: "items with leech only leech with
  standing attacks, not with spinning." `Player._begin_skein_spin` latches
  `_skein_leech` at zero, so no spin of any Skein returns anything. See "THE
  MOTLEY" for the rest of that pass.

### Still open on the series

- **The per-Skein `<map>fx` clips are not wired.** Every Skein has one --
  `skeinfx` (blue), `nskeinfx` (purple), `skein2fx`-`skein5fx` (cyan, cyan,
  teal-green, gold), plus `pskein*`/`bskein*` -- and each is a short coloured
  slash spark, 3 states of 4 frames at 198-264 ms (`nskeinfx` is 1 state of 3).
  They look like per-hit impact sparks. Nothing in the build has ever drawn one,
  including for the stock Skein, so wiring them would change a look that was
  already checked against footage. It needs a capture to place: where the spark
  spawns, which of the three states plays, and whether the spin sparks too.
- ~~The exotic (`pskein`, 6-frame)~~ **half done: the Motley is in, see "THE
  MOTLEY"; the Polychrome is still open** -- and the fire (`bskein`) Skeins, per
  the rig table above.


## WEAPON CRIT IS THE WEAPON'S; ACCESSORY CRIT IS THE CHARACTER'S

Fixed 2026-09-04. USER-REPORTED: "when weapons have crit modifiers, they only
affect that weapon, different from accessories." 18 new checks in
`damage_verify.tscn` (86 total), in `_verify_weapon_crit_is_local`.

**The bug.** `PlayerStats._sum_equipment_value` summed a property across all six
equipment slots, and `get_effective_critical_chance` / `get_effective_critical_damage`
used it. So a Warp that rolled Crit Damage +2x raised the CHARACTER's multiplier:
the Skein in the same loadout crit for it, so did the guns, so did the thrown
Second, and the Character screen printed it as though the character had got
better. Only the six Warps and the seven Skeins carry weapon crit today, so those
are the thirteen items it bit, but the rule is slot-based rather than item-based
and covers anything added later.

**The fix, in two halves that must not double-count.**

| | |
|---|---|
| `PlayerStats.CHARACTER_STAT_SLOTS` | `mobility`, `body`, `implant`. `_sum_equipment_value` takes an optional slot filter now, and the two crit getters pass this. Every other stat still sums all six, which is right -- Armor, Max HP, Movement Speed and the rest are not things a weapon privately owns. |
| `DamageGenerator.with_weapon_modifiers(item)` | adds the attacking weapon's own `critical_chance`/`critical_damage` at the attack. `from_item` chains it, so every ItemData-shaped source gets it for free; it refuses a non-weapon, so an accessory cannot be counted twice. |

`ItemData.is_weapon()` is the one place the split is defined: Main, Second and
Special are weapons, Mobility, Body and Implant are accessories.

**The one path that needed hand-wiring is the Blast.** Its damage range comes
from `PlayerStats.get_effective_blast_*`, not from the item's own damage rows, so
it cannot go through `from_item`. `BlastCluster.configure` takes an optional
`source: ItemData` last argument and chains `with_weapon_modifiers` itself;
`Player._spawn_blast` passes `PlayerStats.get_special_item()`. No Blast rolls
crit today -- this is the path, not the roll. Projectile explosions needed
nothing: they already inherit the projectile's own generator through
`scale(100)`, which copies both crit fields.

**The rig's own names corroborate it, and are worth knowing.** An accessory's
roll is labelled **"Base Crit Chance" / "Base Crit Damage"** -- Trackers,
Empyreals, Jerkin, Hyrst, and the implants -- where a Warp's and a Skein's are
plain **"Crit Chance" / "Crit Damage"**. The wording is the game telling you
which is which, and this project had been reading it as one thing.

**Reconciling it with the decompiled note in `damage_generator.gd`.** That note
says crit is a `PlayerCharacter` StatVal copied into the shot, and it is right --
that is how the ACCESSORIES work, via equipment StatBoosts (0x13 whole percent,
0x17 basis points). A weapon's own rows are read at its own attack instead. The
docstring on `from_item` now carries both readings and says which is which; the
old headline "CRIT COMES FROM THE CHARACTER, NOT THE WEAPON" was half of the
answer and it had already caused one bug in each direction.

**`damage_bonus` is on the same rule.** USER-STATED in the same breath -- "the
damage multipliers AND crit multipliers for WEAPONS only apply to the SAME
weapon" -- so `get_effective_damage_bonus` filters to the accessory slots too and
`with_weapon_modifiers` multiplies a weapon's own `min100`/`diff100` by its own
bonus. That changes NO number today: no weapon in the build carries a
`damage_bonus` row, it is a Mobility, Body and Implant modifier. It is there so
the rule holds by CONSTRUCTION rather than by that accident -- a weapon given one
later spends it on its own roll instead of silently becoming a character stat.

**`armor` deliberately does NOT follow the rule, and that is not an oversight.**
Nine Second-slot items -- the Frags, Clusters and Proxies -- can roll Armor
(**Proxies: superseded** -- USER-STATED 2026-09-26 its modifiers are Incendiary,
Barbed, Trisected, Max Ammo and Armor Piercing; see `PROXY_CAPTURE.md`), and
armour is not a property of an attack: there is no "armour of a swing" for a
weapon's roll to be spent on. A weapon's Armor row has nowhere else to go and is
genuinely the character's, so `get_effective_armor` still sums all six slots.
Same reasoning for Max HP, Movement Speed and the rest. The filter is for ATTACK
stats only, which is exactly crit chance, crit damage and damage bonus.

### The panel on the left of the inventory screen is a second consumer

USER-STATED: "if the weapon crit and damage modifiers don't change the overall
character modifiers they also shouldn't change the number in the inventory screen
on the left side." `PlayerStats.get_status_rows` reads the same three getters, so
it followed for free -- but "for free" is exactly the kind of thing that stops
being true, and a probe on the getters alone would not catch a panel that started
summing the equipment itself.

`tools/weapon_crit_shot.tscn` photographs the REAL inventory screen four times --
bare, plus a Crit Damage Motley, plus a Crit Damage Warp, plus a crit ACCESSORY
-- and `research/artifacts/weapon_crit_panel.png` is the result. The first three
panels are identical at Damage Bonus +0% / Crit Chance 0% / Crit Damage 1.4x; the
fourth moves to +25% / 5% / 3.4x. The accessory panel is the control: without it
a panel that could not move at all would look like a pass.

```bash
godot --path . res://tools/weapon_crit_shot.tscn --no-persistence
```

## THE MOTLEY -- the first exotic Skein, and the `pskein` block

Added 2026-09-03. `/give motley`, `/give motley cc cd leech spin`. 168 new checks
in `skein_probe.tscn` (415 total), and the artifacts are
`research/artifacts/motley_swing_forward.png` / `_up` / `_down` / `_spin` /
`_inventory` (the real controller, boxes drawn), `motley_tooltip_stock.png` and
`motley_tooltip_prototype.png`, a seventh row in `skein_series_sheet.png`, and
the one to look at first:

**`research/artifacts/motley_capture_vs_rig.png`** puts the rig's own boxes on
top of the user's capture, eighteen frames of it -- magenta is what the original
game drew, cyan is what `base.assassin` states 25/26/28 carry, and they land on
each other. Reproducible from the repo:

```bash
swiftc -O research/tools/video_frames.swift -o /tmp/frames
python3 research/tools/motley_capture_overlay.py /tmp/frames
```

**BOTH CAPTURES ARE IN THE REPO** --
`docs/references/motley_debugboxes_swings_20260903.mp4` and
`motley_debugboxes_forward_20260903.mp4` -- and every number here is reproducible
from them.

### The numbers

| | |
|---|---|
| Damage | **35-55** |
| Spin Time | **600** |
| Rarity | Ex |
| Slot | Main, Duskwing only |
| Hits per attack | **3**, swing AND spin |
| Modifiers | Crit Chance, Crit Damage, Leech, Spin Time -- **no Extra Hit** |
| Family (states) | `pskein` 24-28 |
| Character map | **`pskein2`** |
| Loot clip | `loot-pskein2` |
| Sounds | spin `duskwing/pskeinspin.ogg`; the standing swing is **silent** (USER-STATED 2026-09-26, `Player.SILENT_GROUND_SWINGS`), so `pskein.ogg` is unused |

Damage and Spin Time are USER-SUPPLIED, off the wiki row they photographed, and
the build's own tooltip reproduces it line for line. Note that 35-55 does NOT sit
on the standard series' ladder: every standard Skein's spread is exactly 15 wide
and climbs +10/+10 a tier, and this one is 20 wide and lands between the Cobalt
and the Sapphire on the listed number alone. The three hits are what it buys.

### Three hits out of one attack

USER-STATED: "one hit from the motley hits 3 times, same for spinning."

That is a new `ItemData` field, `melee_hits`, and it is NOT the Extra Hit
modifier even though it uses the modifier's machinery. The difference is which
half of the weapon it reaches:

- **`extra_hit`** is read in `FlailAttackAction::update` and nowhere else
  (DECOMPILED), so it is the GROUND SWING's alone -- USER-STATED for the standard
  series, "ONLY while stand hitting".
- **`melee_hits`** is the item's own, so both flail actions honour it: a swing
  lands three, and every 100 ms window of the spin lands three as well. Over a
  600 ms spin that is 18 hits where a standard Skein lands 6.

They stack -- a swing lands `melee_hits + extra_hit` -- but no Motley can prove
it, because Extra Hit is not in the exotic pool. The mechanism is the one Extra
Hit already used: `Player` re-arms the action's damaged set 20 ms after a hit,
so the three are separate rolls and crit independently.

Where it is spent: `Player._skein_rearms_per_pass`, set in `_begin_skein_swing`
and `_begin_skein_spin` and re-armed by the spin's 100 ms window.

### LEECH IS NOW THE STANDING ATTACK'S, on every Skein

USER-STATED 2026-09-03: "items with leech only leech with standing attacks, not
with spinning." This SUPERSEDES the previous pass's reading, which had a spin
leech once per 100 ms window and had a probe check asserting it.

`Player._begin_skein_spin` latches `_skein_leech` at zero rather than filtering
at the hit, so there is exactly one place the rule lives and
`_skein_leech_heal` returns on its first line for the whole spin. The ground
swing is unchanged and still pays ONCE per target per swing however many hits
land -- which now covers the Motley's three as well as Extra Hit's two.

### The swing is SIX frames, and it is the only family that is

396 ms, against 264 for `skein`, `nskein` and `bskein`. Nothing in the build
declares it: `ShellAnimator._start_action` has always taken an action's length
from the state's own `duration_ms`, and `Player._skein_authored_seconds` now
reads the same field for the no-art fallback that used to be a hardcoded 0.264.

| pose | flags | state | frames | boxes per frame |
|---|---|---|---|---|
| forward | 4 | `pskein` 25 | 6 / 396 ms | 1 / 6 / 6 / 8 / 7 / 3 |
| up | 15 | `pskein` 26 | 6 / 396 ms | 1 / 4 / 11 / 13 / 9 / 1 |
| crouched forward | 7 | `pskein` 27 | 6 / 396 ms | 1 / 4 / 6 / 8 / 10 / 3 |
| down | 29 | `pskein` 28 | 6 / 396 ms | 1 / 5 / 10 / 13 / 8 / 1 |
| spin | -1 | `pskein` 24 | 33 / 2178 ms | 3, identical every frame |

**FRAME 0 IS ARMED**, and that is the second thing this family does differently.
Every standard Skein holds its first frame empty -- the "brief startup" the
public sources describe -- and the exotics put a single small box BEHIND the
caster there instead (x[-12.5,-8.0] y[-17.5,-1.0] on the forward swing), the
windup.

MEASURED cadence: **24 ticks, 0.400 s, repeating with no gap.** Four consecutive
up-swing cycles in the capture begin at 16.9000, 17.3000, 17.7000 and 18.1000 s.
Six authored frames of 66 ms is 396 ms and 24 ticks at 60 Hz is 400, so the LAST
tick of every swing sits past the authored window and carries no box. The stock
Skein has exactly the same overrun tick (4 frames = 264 ms against 16 ticks'
266.7) where it hides inside frame 0's four empty ones. Here frame 0 is armed, so
the box-count cycle reads `[0, 1x3, 6x4, 6x4, 8x4, 7x4, 3x4]`.

### The spin is three concentric boxes, and not the same three

USER-STATED, "the spinning hitbox is also a bit different from skeins", and the
rig says exactly how:

| | widest | middle | tallest |
|---|---|---|---|
| `skein` / `nskein` / `bskein` | 61.0 x 35.5 | 49.0 x 49.5 | 32.0 x 58.5 |
| **`pskein`** | **59.5 x 41.0** | **47.5 x 53.5** | **34.0 x 63.5** |

All three centred on (0, -16.5). The exotic's spin is slightly narrower and
noticeably TALLER -- 63.5 against 58.5 -- and its union is 59.5 x 63.5, which is
the 345 x 365 video px every frame of all eight spins in the two captures
measures. The vul box is zero-size, so it is invulnerable like every other spin,
and the spin's own frame 0 carries nothing at all.

### The art pairing is the reverse of every other Skein

This is the one thing to carry forward to the fire Skeins. For the standard
families the BLOCK's default art is the stock weapon and every named item is a
character-map substitution. For `pskein` it is the other way round: the block's
own default parts draw the **Polychrome**, and `pskein2` substitutes the
**Motley** into them.

Three independent things say so:

| evidence | says |
|---|---|
| the wiki icon the user supplied | a fan of gold blades on a dark red haft; `loot-pskein2` is that icon exactly, and `loot-pskein` is a green-and-multicolour coil |
| both debug-hitbox captures | three gold blades on dark red cords -- what 24-28 draw under `pskein2`, and nothing like what they draw under `pskein` |
| `tools/skein_map_probe.tscn` | `pskein2` is the ONLY one of the eleven maps that touches this block: it rewrites twelve of state 25's sixty part sprites (36>24, 102>100, 234>788, 616>216 and eight more) and every other map, `pskein` included, leaves all sixty alone |

So the Polychrome is one `_define` call away and needs no new art work at all --
family `pskein`, map `pskein`, clip `loot-pskein`. What is missing is its stat
row; the wiki capture in hand only covers the Motley.

### The footage regression, and how the scale was got

The camera is locked to the caster, who never moves on screen for the whole
window, so ONE origin serves it. **Twenty equations** -- the left, right, top and
bottom edges of five legible frames of the up swing -- were least-squared against
the rig's own unions for those frames:

    scale 5.7803 video px per logical px, origin x 1441.26, feet y 936.29
    rms residual 0.90 video px = 0.155 logical px, worst 2.02 px = 0.35

**Everything else is a PREDICTION from that one fit.** The forward swing, the
down swing and the spin were read off at that scale without refitting, and all
three land inside 0.61 logical px of the rig on every edge of every frame; the
single worst edge across all eighteen frames is 0.81, on the down swing's last
frame, whose union is one 23.5 x 6 box where the overlay's own edge stroke
dominates. `skein_probe._check_motley_footage` carries all 74 of those numbers.

Two independent cross-checks agree with the fit: the green debug body box
measures 75 x 180 video px, i.e. 13.0 x 31.1 logical against the Duskwing's
measured 14 x 32 collision box with the stroke eating the difference; and the
swing cadence comes out at exactly 24 ticks, which is what six authored frames of
66 ms are at a 60 Hz tick.

**The method generalises and is cheaper than the old one.** Previous passes
scaled a capture off the map's geometry or off a gravity fit. When the thing
being measured is a hitbox and the rig already holds the authored boxes, fitting
the scale to a handful of the authored frames and then PREDICTING the rest is
both more precise and self-checking: a wrong family, a wrong map or a wrong
encoding shows up as a fit that will not close.

### What the captures do NOT show

- **No damage numbers.** Neither capture has an enemy in it -- both are Home,
  with the debug overlay on -- so "three hits" is USER-STATED and driven through
  the controller in `skein_probe`, not read off footage.
- **No crouched forward swing.** State 27 is the one pose of the five the
  captures never enter, exactly as with the standard series. It is the same
  authored table as the other four and is asserted off the rig.
- **The recorded weapon has a rolled Spin Time.** All eight spins run 717-733 ms
  and every one ends on LANDING rather than on timing out, which is consistent
  with 800 (a +200 roll) and not with the stock 600. The same was true of the
  Skein capture.

### Still open

- **The Polychrome**, one row away (see above) -- it needs a stat capture.
- **The fire Skeins on `bskein`** (29-33), whose swing is a 4-frame one like the
  standard families. Each needs one `_define` call; `BpbContent`'s family table
  needs `"bskein": 29` and `SKEIN_FAMILY_SWING_NOTE` a matching row.
- **The per-Skein `<map>fx` impact clips** are still unwired, `pskein*` included.

## A 2026-09-03 bug-fix pass on the Duskwing -- four more things

Same session as the DamageGenerator rewiring and the one-spin-per-press fix
above. Verified in `warp_probe.tscn`, `skein_probe.tscn`, `audio_verify.tscn`
and `duskwing_verify.tscn`; also landed by a second, concurrent agent working
the same bug list in the same working tree, which is why the two runs converge
on identical code -- see "Two agents, one working tree" below if that ever
causes a git surprise again.

- **Berserker and Frenzied Berserker are Duskwing gear too.** USER-REPORTED.
  Both `_define_placeholder` calls inherited ItemData's `usable_by` default of
  `["Wildfire"]` and never overrode it, the same gate every other cross-shell
  item (Empyreals, Aeonic Empyreals, the Warps, the Skein) already gets an
  explicit `usable_by` line for. Fixed the same way: `["Wildfire", "Duskwing"]`
  on both tiers in `item_database.gd`.
- **The figure now spawns where the box hit, not on the caster.**
  USER-REPORTED: "the damage while hitting is weird, the numbers come out of
  the duskwing itself instead of where it is hitting." Both `_warp_damage_pass`
  and `_skein_damage_pass` handed `global_position` -- the CASTER's origin --
  to `DamageRules.deliver` for every target, however far the box reached.
  `Player._contact_point` computes it properly now: the physics query already
  returns the collider and the matched shape INDEX, `shape_find_owner` /
  `shape_owner_get_owner` turn that into the actual `CollisionShape2D`, and the
  point used is the centre of the overlap between the damage box and that
  hurt box (falling back to the nearest point on the damage box to the hurt
  box's centre for a touching-not-overlapping edge case, which the physics
  query is a hair more generous about than a strict `Rect2` intersection).
- **The Duskwing has its own hit, jump, death and warp sounds; the throw
  needs an alias.** USER-STATED: "the player getting hit sound is different,
  its in the duskwing folder, same with the jump, skein.ogg for skein hitting,
  warp.ogg when warping, and otherwise use all the other sounds in the dw
  folder." `Audio.play` already resolves inside the current shell's folder by
  name (`assets/sfx/pc/duskwing/<name>.ogg`), so `hit`, `jump`, `skein` and
  `skeinspin` all needed nothing more than what was already there -- the two
  gaps were the cast, which played no sound at all (`Player._begin_warp` now
  plays `"warp"`, same line the Blast cast already had -- and `"awarp"` for
  every warp but the stock one, USER-STATED 2026-09-26: "use awarp.ogg for all
  warps besides stock"), and death, which no
  shell had wired (`Player._die` now plays `"death"`, alongside the jump and
  hit clips the character already had -- DECOMPILED, `charDesc_->deathsound_`
  is the sibling of `jumpsound_`/`hitsound_`). The one filing difference: the
  Duskwing's Second-slot throw sound is `duskwing/throw.ogg` where every other
  shell's is `<shell>/kick.ogg` -- `Audio.SHELL_SOUND_ALIASES` maps the event
  name per shell now (`shell_sound_name()`) rather than hardcoding `"kick"` at
  the one call site, which is unreachable today (no Second-slot item is
  `usable_by` a Duskwing yet) but will not need rediscovering when one is.
- **A held Down after a dive keeps the crouch.** USER-STATED: "if I warp down
  and continue holding down arrow, I should be crouching when I land."
  `_end_warp` already set `_is_crouching` correctly on the landing frame; what
  undid it on the NEXT one was `_down_press_is_blast`, still latched from the
  Shift+Down chord that cast the warp, which made `_update_crouch_before_move`
  read `crouch_held` as false and stand the caster back up. `_end_warp` clears
  the flag as part of landing a down warp, since the Down press has finished
  doing its warp job by the time the dive resolves. Nothing re-warps off the
  still-held key: `_try_warp_input` only fires on a JUST-pressed direction.

### Two agents, one working tree

Both this session and a second, concurrently-run agent were given the same bug
list and worked the SAME checkout (one worktree, confirmed with
`git worktree list`) rather than isolated clones. The second agent committed
its result directly (`git log` will show more than one commit with an
identical message on top of this branch's prior tip); this session verified,
extended the probe suites, and wrote this section. A stash titled "local edits
before warp branch" sat in `git stash list` throughout and was never touched
by either agent's actual fixes -- it surfaced only because a mid-session
`git stash push`/`pop` used as a scratch A/B-test collided with it. Resolving
that conflict by hand (favouring the pre-conflict working tree over the
unknown stash, file by file, verified against zero remaining `<<<<<<<`
markers and a clean `git status`) is what left the stash sitting there still
unapplied -- it is not this fix's, and it is not evaluated or described here.
Whoever's it is should `git stash show -p` it before deciding to pop or drop
it; nothing in this pass depended on it or lost anything to it.

## THE STAR CATHEDRAL BOSS — dormant art and hitboxes

The Star Cathedral end boss now appears in the SC room with the original
`scboss.m.bpb` rig and atlas textures. `scboss.bosshead` state 0 supplies the
19-frame skull, purple mouth and tendril idle; four `scboss.eye` state-0 clips
supply the independently animated green lights. Combat effects and the separate
full-room `bossbody` backdrop are not part of this dormant actor.

The hitbox layout copies the user's first debug capture. The large pink mouth
box, large yellow body box, and twelve small yellow top/side boxes come straight
from `bosshead` state 0 and follow its authored 132 ms frames. There is no extra
instance scale: the native 149.5 x 174.5 pink and 162.5 x 221 yellow boxes match
the capture. The enclosing red box is 240 x 408 at local (-120, -168).

A later supplied platform capture fixes the mouth at (978, 912.36), exactly 240
logical pixels above SC's only platform; therefore the red box's bottom edge
meets the platform top at y=1152.36. The authored yellow `BOX_VUL` Area2Ds are
monitorable on enemy hurtbox layer 5, and the zero-damage receiver lets player
weapons recognize those exact shapes without adding health, reactions, attacks,
phases or death behavior. The red enclosing box and pink `BOX_HIT` retain their
exact geometry with their contact roles dormant for later combat work.

**Its behaviour is next, and it has an instrument now.** Phases, platforms,
squids, projectiles and death are the parts no capture shows, so they get read
off the live client instead — see "THE SC BOSS FIGHT CAN NOW BE RECORDED" in
Status, and `docs/SC_BOSS_RECORDER.md`. Build them from a recording, not from
a guess.

References, derivation and limitations are in `docs/SC_BOSS.md`. The later
screenshot is archived at
`docs/references/sc_boss_platform_hitboxes_2026-09-05.png`, and the animation
movie at `docs/references/sc_boss_animation_2026-09-05.mov`.
`tools/sc_boss_probe.tscn` has 62 checks covering placement, exact box sizes,
live physics and player-weapon detection, original atlas pages, animation, inactivity and map
cleanup. `tools/sc_boss_shot.tscn` writes clean, hitbox and platform-placement
review images to `artifacts/sc_boss/`.

## THE BOMBARD -- the whole spec, and the first MEASURED spread

`/give bombard`. The top of the Shotgun / Arblast / Dragoon / Bombard line, and
the first Wildfire Main whose spread is measured rather than inferred. Two of
the user's own 2026-09-08 captures settle it, the decompiled `Gun::shoot` gives
the shape the numbers go into, and both halves of the loop are in the repo:
`research/tools/bombard_video_measure.py` re-derives the numbers from a
recording, `tools/bombard_probe.tscn` asserts the build reproduces them.
**Re-run the measurer on any new capture rather than hand-editing the record.**

### The rows

| | stock | the captured roll |
|---|---|---|
| Damage | 16 - 26 | 16 - 26 |
| Speed | 160 | 160 |
| Lifetime | 360 | 360 |
| Range | 225 | **295** |
| Shots | 8 | **12** |
| | | **Quick Shot**, **Armor Piercing** |

Stock rows are off the user's supplied non-in-game panel; the roll is the
EQUIPPED panel in `Screen Recording 2026-09-08 at 11.05.45 PM.mov`, and the
build reproduces that panel row for row, green rows included.

**Range 225 is not an independent stat.** `Range = Speed * Lifetime / 256`
exactly -- 160 * 360 / 256 = 225 -- and a Range modifier is spent as extra
LIFETIME, not extra distance: `BulletBase::BulletBase` sets
`lifetime = (rangeBoost << 8) / speed + lifetime`. DECOMPILED. That division
uses the bullet's own jittered speed, which is why a Range boost is worth the
same distance to every pellet while the base 360 ms is not.

### The spread -- MEASURED, 8 volleys, 66 of 96 pellets resolved

The capture has **DEBUG HITBOXES ON**, and that is what makes it measurable: the
client draws each projectile's collision box as a filled axis-aligned green
square, which is a far better position estimate than the rotated sprite and
hands over `w`/`h` for free.

| | value | how |
|---|---|---|
| `angle` (fan step) | **6** | assigning the measured angles to the client's own fan slots costs 4.16 mean square degrees at 6, against 6.78 at 7 and **14.21 at the Shotgun's 5** |
| `jitter` | **12** | the SMALLEST width that can seat every measured angle on a distinct slot. A hard bound -- the detector only ever loses a pellet, never moves one |
| `speedjitter` | **32** | the 66 measured speeds have sd 9.18 item units, 9.05 with measurement noise removed; `sqrt(12 * 9.05^2 + 1) = 31.4` |
| `w` x `h` | **16 x 16** | the debug box measures 21.17 x 21.08 capture px over 64 unoccluded components, at ~2.64 capture px per logical px |
| cooldown | **400 ms** | the second capture, same weapon without Quick Shot, repeats every 24.0 frames |
| Quick Shot | **x0.76** | the first capture repeats every 18.225 frames = 303.75 ms |

The fan itself is `Gun::shoot`'s, not a fit: start at `(1 - count) * angle / 2`
in C INTEGER arithmetic and step by `angle`, so 12 shots sit on -33..+33; then
every bullet rolls `prng.next() % jitter - jitter / 2`, and
`Bullet::setMovement` takes the sum mod 360 as a whole number of degrees. **Every
shot lands on a 1-degree lattice**, which is what makes fitting a capture to it
work at all.

**PER-PELLET SPEED IS REAL AND IT IS THE THING THIS CAPTURE FORCED.** Nine
pellets of one volley sat at nine different radii on every frame, in a ratio
that held constant over twenty frames -- no single-speed model produces that.
`Gun::shoot` has it: `speed = obj.speed; if (obj.has_speedjitter) speed +=
nextBetween(-speedjitter/2, +speedjitter/2)`, and `nextBetween` is
`next() % (max - min) + min`, i.e. HALF-OPEN, so 32 draws [-16, +15]. The
capture's fastest pellet outruns its slowest by 21%. **It very likely applies to
the whole family** -- `speedjitter` is a field on every `ItemObjDescription` --
but only the Bombard's value is measured, so only the Bombard sets it.

### Bounce restores the whole round

USER-STATED 2026-09-08: "once the bullets hit the wall they travel their full
range again on the bounce". That is the client's own rule --
`BounceBoomerang::internalUpdate` keeps an `origLifetime_` and writes it back on
every bounce, clearing `damaged_` in the same breath so the round can hit a
target it has already hit. `Projectile` now restarts distance, age and the hit
set together, so a two-bounce Bombard covers three full ranges.

### Modifiers -- seven kinds, four at a time

`range` (+70, to the captured 295), `shots` (+4, to the captured 12),
`quick shot`, `armor pierce`, `penetrating`, `explosive ammo`, and `bounce` at
**two ranks of +1 each**. Bounce is the one that is not a single roll, and
because `bounces` is a `COUNT_MODIFIER_PROPERTY` each of its ranks already costs
one of the four slots on its own -- which is exactly what the user described.

**Quick Shot sorts ABOVE the damage-changing group.** Both tooltips in the
capture read "Quick Shot, Armor Piercing", and the Prototype Dragoon beside it
reads "Quick Shot, Armor Piercing, Penetrating, Explosive Ammo". This project
had Armor Piercing first, because it sorts damage-changing modifiers before
everything else. `ItemData.ACTION_SPEED_PROPERTIES` puts Quick Shot in the
movement group instead -- it changes how the character moves, and the capture
is the authority.

**Quick Shot is `STAT_ANIMSPEED`, and it shortens the ACTION, not a cooldown.**
`Gun::shoot` passes `100 - animSpeedBoost_` to `AttackAction` as an animation
speed percent, `NativeObject::setAnimId` turns that into
`time = (speed * animLength) / 100`, and `Gun::update` will not fire while the
character is mid-action. 24 is the measured boost, and it lands on the same
304 ms whether the base is the item's 400 ms or the `arblast` action's 396 ms.

### Art -- all shipped, nothing invented

- Held gun: the **`arblast3` character map** on `soldier`, already in
  `WILDFIRE_VARIANTS`.
- Pellet, impact, expiry: the **`arblast3` CLIP**, states 0 / 1 / 2 -- the same
  name doing two jobs, exactly as `shotgun` does. Its layout mirrors the
  Shotgun's six states minus the spare impact variants: a 66 ms in-flight
  pellet, a 264 ms param-64 impact, a 198 ms param-60 expiry. The pellet is an
  18.5 x 9.0 logical blue-ringed white oval, which is what the capture shows
  underneath the green debug box.
- Explosive Ammo burst: `bulletx`, because `Gun::shoot` calls
  `setExplosive(0x10, 400, "bulletx")` for every gun that rolls it.
- Icon and world drop: `loot-arblast3`.
- Sound: `arblast.ogg`, USER-CONFIRMED, and it comes for free from the shared
  `arblast` action family.

### The measurer, and what it will and will not tell you

    python3 research/tools/bombard_video_measure.py <frame-dir> --out spec.json
    python3 research/tools/bombard_video_measure.py --help-frames

It is written to be re-run, not to be read once. Four things in it generalise to
any capture of any projectile weapon:

1. **Debug hitboxes beat sprites.** Ask for them explicitly when requesting a
   capture of anything that shoots.
2. **Fit LINES, not angles from an assumed muzzle.** A line's direction does not
   care where the muzzle is; an angle from a point needs that point to 0.2 px to
   resolve a 1-degree lattice, which is not achievable.
3. **The along-track scatter is not noise.** The game renders faster than the
   recorder samples -- 152 fps against 60 here -- so every frame catches the
   pellet at a random point ALONG its path. Cross-track scatter was 0.4 px and
   along-track 2.2 px, and conflating them wrecks the angle fit.
4. **Separate angular loss from flat loss.** A merge model that has to explain
   ALL the missing pellets needs a 17-degree merge distance, which flattens the
   very extremes the jitter is read from.

What it does NOT settle: **the upper end of `jitter`**. Eight volleys with a
30% detection loss rank 12 first but stay flat out to about 20. 12 is shipped
because it is the hard feasibility floor. A longer capture -- twenty volleys of
sustained fire against open space, debug hitboxes on -- would close it.
