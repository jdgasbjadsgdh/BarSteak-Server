# The Derelict's portal in Eschaton (original-client server)

USER-REQUESTED 2026-11-13: "the other ai made a derelict portal, add that in",
then: "the derilict shold be opened with unknown keys. but keep it
uninteractable for now, only accesible by /map".

**2026-11-21: without the wings (now the default), the portal stands top right.** USER-STATED: "have the derlict still be in the top right".
- The spot is INFERRED: live slot 154430, feet (2176, 1040), the right tall tower's topmost right shelf. That slot is one of the any-gate slots, and it rotates no gate while the Derelict stands there.
- Code: `retail_game.gd` `DERELICT_SLOT` and `_derelict_feet`.
- With `BARSTEAK_ESCHATON_WINGS=1` the portal goes back to the wing shelf below.
- See PORTAL_ROTATION.md, "2026-11-21".

Nothing committed or deployed.

## What players get

- **Eschaton:** one fixed portal, outside the rotating gates, drawn with the
  other tool's art (`game/assets/derelict/scene-v3/pieces/portal-derelict-v3.png`).
  It is art only: no prompt, no press, no tooltip.
- **The Derelict (`derelict_run`):** admins reach it with `/map derelict`
  (its first room) or `/map derelict <room>` (`/map derelict reactor`). Every
  `/map` is admin-only (`RetailSocial.command_denied`); semi-admins don't have
  it. Such a trip takes no key and isn't announced. The entry room's left door
  leads back to Eschaton.
- **Later:** setting `BARSTEAK_DERELICT_PORTAL=1` in the server's environment
  turns the portal on. It then behaves like Eschaton's other keyed portals:
  - The client's own keyuse reaction asks for an **Unknown key** (ZoneType 15).
    That's the key EUB, EGY and the Star Cathedral's chests drop
    (`MissionChests.KEY_MIX`).
  - The server spends its copy (`_instance_for`, through `KeyDepository.portal_zone`).
  - The opening is announced: "<name> has opened a portal to the Derelict".
  - Joiners need no key while it's open, as with any portal.
  - The portal opens the first room, `/quick` or not. The bridge has no boss
    fight yet.
  - While the switch is off, `/map` takes no key.

## Code

- `native/src/derelict_portal.{h,cpp}` (`DerelictPortal`, registered in
  `register_types.cpp`) holds every rule except the spot: art rectangle, vid, object
  ids 6800000 (art) and 6800001 (press), the switch, the key zone, and the
  announcement.
- `game/server/retail_game.gd` is glue only:
  - `_publish_derelict_portal`, called from `_objects` in Eschaton;
  - its spot comes from `EschatonWings.DERELICT_FEET`, whose slot the wings keep out of the rotation;
  - `run_entrance` sends Derelict trips to the first room;
  - `MAP_NAMES` gains `derelict`, and `_map_destination` starts it in its first room;
  - `MAPS_HELP` gains a line;
  - `_announce_portal_open` skips or renames the line for the Derelict.
- `game/scripts/key_depository.gd` `portal_zone`: the Derelict's key comes
  from `DerelictPortal.portal_zone()`. That's 15 once the portal is on, -1 before.
- `game/scripts/room.gd` `world_portal_at`: a mission with no Eschaton capture
  slot (the Derelict's `WorldMissions` slot is 0) now returns at the Eschaton
  pod. Before this, coming back from the Derelict crashed the arrival
  ("Out of bounds get index '0'") and left the player without a body.
- `WorldMissions` is unchanged. `NO_PORTAL` still lists `derelict_run`, so the
  Godot game's own Eschaton (room.gd) builds no portal for it. The readiness
  check, `ready()` (whether the native kernel is ported), and the `/map`
  "unbuilt" guard in `run_text` still refuse the map on a server built without
  `fullrun_derelict.cpp`.

## Art: scale and placement (AGENTS.md reference rule)

Units: logical pixels. 1 logical pixel = 2 native client pixels = 512 mp.

### 2026-11-15: gate size, covered when shut, animated

USER-REQUESTED 2026-11-15, relayed by main with a screenshot of the live
portal: "resize the derelict portal so it is the same size as the other
portals. Also it needs to be covered when closed like the other portals".
Then, from the user: "the portal should be animated like the other portals.
But, the animation art for the other portals is universal, so it can be
reapplied to this protal."

The first pass sized the art to the Star Cathedral portal's canvas
(`lobby.scportal`, 104 x 164). That drew it larger than every gate.

**Measurements.** All are from the client's base pack (`base.m.bpb`), frame 0
of the shut `nucaveportal`/`nueiceportal` and the open `caveportal`, in
logical px about the clip anchor (`research/tools/derelict/build_portal_v4.py --measure`):
- **Whole clip** (`clip_info.tscn`): 95.5 x 132 at (-47, -105.6).
- **Visible area:** x -41..43, y -93..14.
- **Door window** (sprite 324 in the Fungus Cave's clip, 60 x 126 atlas): 31 x 65,
  at x -15.5..15.5, y -72..-7.
- **Shut cover** (the frosted glass, sprite 11, over the window): a 0.72 blend
  toward (185, 241, 250). That's a least-squares fit over 1471 window pixels,
  mean error 10/255.
- **Animation:** both clips share every sprite but the zone's door picture.
  - Shut: state 0 is 21 frames over 1386 ms.
  - Open: state 0 (the idle) is 21 frames, state 1 is 8 frames, and state 2
    is 21 frames.

**What ships:**
- **Animated (clients whose add-on reports the clip):** `derelictportal`
  (`research/tools/client_addons/build_derelict_portal_clip.py`).
  - It's one clip: `nucaveportal`'s states (0 = shut, covered) followed by
    `caveportal`'s (2 = open), frame for frame.
  - The gates' universal sprites (glow, flames, frame, glass) are reused, at
    the user's direction.
  - The door picture keeps the stock card's rim and edge. Inside it is the
    Derelict corridor from the other tool's original portal art, mapped row
    to row: rift rows 63..237 onto the card's inside, span to span.
  - Size, timing and the shut cover are therefore exactly a gate's.
  - The server sends it per client, as the lodge is sent: a gate's fields
    (55 x 80 body on the feet, z 0, pose 1, draw, decorate, boundsworld) and
    animprops state 0 shut / 2 open, looping 1386 ms.
  - Both states sit in one clip because the desktop overlay copies every
    clip's sprites. Two clips would carry the shared sprites twice, and the
    overlay page would grow from 2048 to 4096 rows (MEASURED: used 2109 rows
    with two clips, 2028 with one).
- **Still fallback (any other client):** `portal-derelict-closed-v4` /
  `-open-v4`, 156 x 246 native = 78 x 123 logical
  (`research/tools/derelict/build_portal_v4.py`).
  - The original art is scaled by 65/87, so its 87-logical rift becomes the
    gates' 65-logical door.
  - It sits at feet + (-39, -95.5), so the rift's bottom is 7 px above the
    feet, centred.
  - The shut picture has the measured cover over the rift.
  - The Derelict add-on draws it on the Mac; elsewhere nothing is drawn.
- **Open or shut:** the art shows shut always while the portal is art only.
  With `BARSTEAK_DERELICT_PORTAL=1` it shows open while an instance opened
  through it takes players. Each client gets a destroy then a create when that
  changes. An admin's `/map` trip opens nothing here.
- **Press body (switched on):** a live gate's 55 x 80 (GateRotation, MEASURED).
- **Depth:** z 0, as every live portal (MEASURED: September snapshot, 34 of 34).

### 2026-11-15: the gate card, sealed

USER-REQUESTED 2026-11-15, relayed by main: "can u give the derelict key its
description page and make it look like it is interactable, just make it not
interactable. BTW, it will take an unknown key to open. give it a description also".

**What the card shows.** The press object (6800001) is always sent: a live
gate's 55 x 80 body on the feet, interact 1, InteractDescription type 3. The
client's own card (`GateInteractElement::create`, DECOMPILED Mac 1.14.6
0x1000b6680) then draws, top to bottom:
- "MISSION" and the gatename, **The Derelict**;
- the description its `descriptionMap` holds for that name (see below);
- no yellow elite line;
- "Difficulty: " + `_difficultyMap[mk]`: **mk 5, "Extreme"**;
- "[A] Use a Unknown key": the client's own words ("Use a " + zoneNames[15] +
  " key"), from the keyuse 15 reaction, sent while no Derelict instance is
  open. "a", not "an", is the client's fixed text.
- And the highlight box, as on every gate.

**The description**
(`DerelictPortal::DESCRIPTION` in `native/src/derelict_portal.cpp`; the
user's to change), with two spaces after the full stop as in the client's own table:

> An abandoned security ship drifts through the void, its crew long gone.  Its machines still guard the decks, and something waits on the bridge.

- **How the description reaches the card** (DECOMPILED/DISASSEMBLED):
  - The client keeps it in a static `std::unordered_map<std::string, GateData>`
    (`descriptionMap`, 0x1001ff588). Its 18 entries are each
    `{verb "Enter", text, elite}`; the symbol names give the types.
  - There is no free-text field in InteractDescription (MEASURED: its
    protobuf layout has type, chartype, gatename, requireddeed,
    requiredlevel, requiredplayertype, mk, numused, noblink, totaluses), so
    a name the table lacks shows no paragraph.
  - The server sends control `gatedesc` ("The Derelict\n<text>") with the art
    on each arrival in Eschaton.
  - The Mac module (`retail_menu.cpp add_gate_description`) adds the entry
    through the client's own find/insert, so the client's own hashing and
    buckets are used, and keeps the text for the process's life.
  - The Windows client has the same table (`descriptionMap` 0x696e14). It
    uses MinGW's old copy-on-write `std::string`, so its module needs its own
    port, NOT DONE. Windows and web show the card without the paragraph.

**A press does nothing** (`retail_game.gd _derelict_sealed_press`):
- no trip, no instance, no announcement, no server key spent;
- a private line, **"The Derelict's portal is sealed for now."**;
- `RETAIL_PORTAL_REFUSED <id> derelict_run sealed` in the journal.

The client takes an Unknown key itself on a keyuse press when it holds one
(with none, it shows its red "You must have a Unknown key" and sends nothing).
So when its account report gives one up within `KEY_PAID_MS` of the press,
the report arriving first or after (`take_key_drop`), the server sends it
straight back: a STAT_KEY boost (44, zone 15, +1), as a picked-up key;
`RETAIL_DERELICT_KEY_REFUND`.

With `BARSTEAK_DERELICT_PORTAL=1` the same card opens the Derelict, as before.

**Placement.** USER-STATED via the main session: "make the derilict's main
portal area the top of the left side of hte new branch".
- **Where:** the topmost LEFT shelf of the new left-wing tower that
  `game/server/eschaton_wings.gd` adds. The feet are at (16, 1072). (It was
  (-288, 1072) until the user had the new towers moved next to the tall ones,
  bridged; the new left tower now stands 336 px left of the tall left tower.)
- **The shelf:** a copy of record shelf 30, at (-16, 1072, 96, 16),
  wing object 6900008.
- **The feet:** the live gate slot's own feet on that shelf, so the portal
  stands as live portals stand on shelves.
- **Who owns it:** the wings session (local_d8463ab3) owns the shelf and the
  point (`EschatonWings.DERELICT_FEET`). It also keeps that slot out of the
  rotation (`EschatonWings.reserved_slots()`). `_publish_derelict_portal` reads
  the constant; nothing here duplicates it.
- **Neighbours:** the 64 x 100 body (-16, 972) fits the shelf's free part
  (x -16..64), before the new spire (x 64..160). No gate slot, walkway or roof
  overlaps it (the wings session verified this; this wire check counts 0 gates
  on the art). The 104 x 164 canvas (x -34.5..69.5, y 941..1105) reaches about
  6 px over the spire's left edge, which is art only.
- **Without the wings** (`BARSTEAK_ESCHATON_WINGS=0`) there is no shelf, and no
  portal is published.

## Client art: the `derelict_surfaces` add-on

**Which clients can draw `barsteak.derelict:<name>:<w>:<h>:<flip>`:**
- **Mac module** (`native/client/retail_menu.cpp` `draw_derelict_image`): loads
  `client-addons/derelict_surfaces/<name>.png` beside itself with the client's
  own PNG loader. The published Mac update (serial 20261113060639, module SHA
  fa0c711f…) already has this draw path; it lacks only the images.
- **Windows module** (`barsteak_client.cpp` `draw_scene`, 2026-11-15, URGENT
  after the portal opened: Windows players saw nothing inside): its `derelict`
  branch is a port of the Mac module's `draw_derelict_surface` /
  `draw_derelict_image` (same frames, boxes, clocks, lamps and rings). Images
  come from `client-addons\derelict_surfaces\<name>.png` beside the module,
  read with the client's IMG_Load and handed to XDL_LoadTextureFile through the
  IMG_Load slot (that function has no null check, so a missing file never
  reaches it: logged once, nothing drawn). At most 256 names; past 64 M px
  (a 32-bit process, no LARGE_ADDRESS_AWARE) images undrawn for 10 s are freed
  and load again when drawn; an image over GL_MAX_TEXTURE_SIZE is halved. Its
  report 136 adds ` derelict-art=1`. Checked by `verify_offline.py` (the new
  addresses and GL slots) and
  `research/tools/client_addons/test_windows_derelict_draw.py` (the Windows and
  Mac code compiled together: identical draws for every image in the pack, plus
  the Windows-only loading, halving and freeing). Not yet run on Windows itself.
- **Web client** (`inject.js` runtime 18, extension 1.18.0, 2026-11-15):
  `drawObject` hands these vids to `derelictDraw`, a port of the Mac module's
  `draw_derelict_surface` / `draw_derelict_image` (sheet frames and enemy boxes,
  the bolts' clock, the portal still's breathing alpha, the scenery's lamps, the
  hover decks' rings). Each image comes from the server's
  `/play/client-addons/derelict_surfaces/<name>.png` (anonymous CORS, as the
  base add-on) on first use, through the client's own texture path
  (`new Image`, `XDL.renderEngine.addTexture`), nearest-filtered as on the Mac.
  At most 256 names; past 96 M px of textures, images undrawn for 10 s are
  freed (`renderEngine.freeTexture`) and load again from the browser cache
  when drawn; an image larger than the GPU's `MAX_TEXTURE_SIZE` is halved
  until it fits. Before runtime 18 it drew nothing. Before runtime 18 the web
  also reported no `addon-clips=` at all: clips.txt's hat amendments
  (`toaster:xmas`) failed its check, and the full list (~375 bytes) was over
  the 300 `sendText` allowed.

**Without the images**, every client draws nothing for these objects: no
placeholder box and no crash. The Mac module logs "Missing Derelict surface".
For the Eschaton portal that just means it's invisible, which is harmless while
it can't be pressed.

**Inside the Derelict**, the server picks its art from the files it was
deployed with: the surfaces manifest present means textured. Textured rooms send
terrain fills with colour 0, so a client without the images sees no terrain and
no doors. Only admins can go in, and on Windows and the web that's what they
would see.

**The pack:**
- `research/tools/client_addons/build_derelict_surfaces.py ROOT OUT [--check]`
  copies every PNG in `game/assets/derelict/surfaces-v2/pieces` and
  `scene-v3/pieces`, as the preview launcher does. The other tool keeps adding
  art there: enemy sprite sheets, the Custodian, traps.
  - It fails if any name the manifests require is missing, or if a name is one
    the module refuses.
  - Output: 112 files, 23.1 MB, into `builds/client-addons/derelict_surfaces/`,
    with `addon.txt` listing each file's size and SHA-256.
  - The Mac module draws at most 128 distinct Derelict images per session
    (`draw_derelict_image`). The rooms and portal now send 93.
  - `--check` compares the built pack with the current art.
- `research/tools/mac_installer/build.sh` builds the pack and copies it to
  `app/client-addons/derelict_surfaces/`. Update releases copy `app/`, so the
  next published Mac update carries it.
- The published Mac module (fa0c711f…) draws every image as a still. The
  `sheet-<mob>-<action>-<n>-v3` enemy sheets need the working tree's
  `retail_menu.cpp` (frames, uncommitted, the other tool's). So players need a
  **new Mac module plus the pack**, which is one Mac client update built from this tree.
- Windows: `native/client/windows/build.sh` builds the pack, checks it against
  the art and ships it in `app\client-addons\derelict_surfaces\` (the update
  carries it; `BARSTEAK_DERELICT_ART=0` leaves it out).
- Web: `research/tools/oracle/deploy.sh` builds the pack and installs it in
  `/srv/barsteak/play/client-addons/derelict_surfaces/` (Caddy's `/play/`,
  `Access-Control-Allow-Origin: *`); inject.js fetches each image as a room
  needs it (a room's ~4-27 M px, MEASURED in the headless test).
- Rebuild the pack whenever the art changes. Vids name a version (-v2, -v3),
  not pixels.

## Server deployment

- **2026-11-15: exclusion lifted.** At main's request (the user asked for the
  portal in Eschaton and `/map derelict` live), the two lines are gone from the
  git-ignored `builds/oracle/deploy-exclude`. The file itself is kept.
  - The 2026-11-13 blocker is fixed: `fullrun_derelict_combat.inc` now reads
    `std::min(5,int(players.size())-1)`.
  - The current tree builds on macOS.
  - `fullrun_derelict.cpp` and `derelict_portal.cpp` also pass a GCC 16 /
    libstdc++ `-fsyntax-only` (MinGW), standing in for the VM's g++.
- `game/assets/derelict/` was never excluded, so the server runs the textured rooms.
- **Live after the deploy:**
  - the portal art on the left tower's top left shelf (needs the wings, on by default);
  - no press;
  - `/map derelict [room]` for admins.
  - Turning the portal on needs `BARSTEAK_DERELICT_PORTAL=1` in barsteak.service's
    environment. `deploy.sh` writes a fixed list of variables to
    `/etc/barsteak.env`, so that is a deploy.sh change.

## What players see (2026-11-15, after the resize and animation)

| Client | Gets |
| --- | --- |
| Mac or Windows with an update built from this tree | The animated `derelictportal` (overlay add-on): gate-sized, covered when shut. |
| Mac 2026.11.15.1545 (published; Derelict pack has only the old v3 still) | Nothing for the portal once the server is deployed: it gets the v4 still, which that pack lacks. |
| Windows 2026.11.14.1846, 2026.11.15.1736 | The portal clip (overlay), but nothing inside: no Derelict draw path. |
| Windows 2026.11.15.2236 (serial 20261116033645, built from this tree) | The rooms' art as on the Mac, from its own `derelict_surfaces`. |
| Web, runtime 18 (inject.js) with this tree's web `base` add-on | The animated `derelictportal`: the web set's own copy, built on `base`'s stock gate sprites plus the one door picture (build_superior_base.py `web_portal_art`). The rooms' art from `derelict_surfaces`. Without the base add-on: the still. |
| Web, runtime 17 (live before this) | Nothing: no Derelict draw path, and no `addon-clips=` reported. |
| The user's own Steam launch | The animated clip, after a full StarBreak restart. Its overlay in `builds/client-addons/superior_implants` was refreshed 2026-11-15 and verified (`verify_addon_overlay.py` PASS). |

So deploy the server and publish new Mac and Windows updates together: the
overlay carries the clip. `BARSTEAK_DERELICT_ART` is only needed for the still
fallback and the Derelict's rooms.

## Tests (2026-11-15, the gate card)

- `derelict_portal_wire_check.py --part all`: PASS, 60 checks. New:
  - the card (type 3, "The Derelict", mk 5, keyuse 15, 55 x 80 on the feet);
  - the `gatedesc` control to a client with the add-on;
  - a press refused with the line and a log, no trip, no opening, no announcement;
  - the client's own taken key refunded once, report first and press first;
  - nothing refunded when no key was taken.
- Also PASS: `eschaton_wings_wire_check`, `gate_rotation_wire_check --part types`
  and `eschaton_lodge_wire_check`.
- The Mac module compiles (clang++ as `mac_installer/build.sh`).
- **Real client (2026-11-15, the user's own Steam launch, live server):**
  - The launcher built the module from this `retail_menu.cpp`. The client log
    shows "[BarSteak] Gate description for The Derelict: added", then a
    `/map derelict` trip with the surfaces loaded and no crash.
  - Not yet exercised there: the Unknown-key refund on a press.
- **Shipped:** live at 22:33:45 UTC (combined with boss drops); Windows
  2026.11.15.1736 carries the overlay with `derelictportal`.

## Tests (2026-11-15, resize + animation)

- `derelict_portal_wire_check.py --part all`: PASS, 49 checks. Covers:
  - the still fallback: closed v4, 78 x 123, on the feet;
  - a client reporting the clip: `derelictportal` state 0 looping 1386 ms,
    a 55 x 80 body on the feet, z 0, pose 1;
  - a client switching from state 0 to state 2 when the switched-on portal opens;
  - a late joiner seeing the open still;
  - all the earlier checks.
- `eschaton_lodge_wire_check`, `eschaton_wings_wire_check` and
  `gate_rotation_wire_check --part types`: PASS.
- `verify_addon_overlay.py`: PASS, including the C++ merge. The overlay is
  691 sprites and 30 clips on a 1024 x 2048 page.
- `build_derelict_surfaces.py --check`: 114 files match.

## Tests (2026-11-15, current tree, private macOS debug build, unmodified sources)

- `derelict_portal_wire_check.py --part all`: PASS.
  - Same checks as below, plus a bridge walk: the Custodian's 4 hit-point
    parts present, 12 s with the player near them, then the server is still
    running, `/map derelict` still answers, and the entry door still leads home.
  - 94 images sent, all in the pack.
- PASS:
  - wire checks: eschaton_wings, map_role, portal_announce, gate_rotation (`--part types`);
  - `derelict_play_verify` 138/138, `derelict_security_verify` (full combat) 66/66;
  - `mission_drops_verify` 154/154, `key_rules_verify` 28/28;
  - `eschaton_wings_verify`, `gate_rotation_verify`.
- Not from this work:
  - `map_boss_portal_wire_check`: 2 failures. Its `/map ev` expectations (city_boss/city_mid) predate "ev" → evq_run.
  - `key_depository_verify` 67/68: the known `/keys` line count.
  - `derelict_verify`: the old geometry-only checks ("uses only geometry") against rooms that now have drones.

## Tests (2026-11-13)

All runs used macOS debug libraries built privately from this tree in the
session scratchpad. The last build is from the 16:20 tree, with one
scratch-only cast at `fullrun_derelict_combat.inc:329` so it compiles; the
repository copy is untouched.

**New check:** `research/tools/wire/derelict_portal_wire_check.py ROOT OUT [--part off|on|all]`: PASS, every check.
- **Off:**
  - the art row is exact, and there is no press object;
  - 0 of 50 gates overlap it;
  - a press there does nothing;
  - a non-admin's `/map` is refused;
  - an admin's `/map derelict` reaches `derelict_run@entry` with no key and no announcement;
  - walking out of the entry room's door returns to Eschaton (this used to crash);
  - `/map derelict reactor` works;
  - the feet are `EschatonWings.DERELICT_FEET`, (16, 1072), standing on wing shelf 6900008;
  - all 93 images the nine rooms and the portal send are in the add-on;
  - no script errors.
- **On:**
  - tooltip and keyuse 15;
  - no key: refused and logged;
  - one Unknown key: the first room, "Portal opened (0 Unknown keys left)", and the announcement;
  - a late joiner sees no keyuse;
  - a keyless player joins the open instance.

**Regressions:**

| Suite | Result | Notes |
| --- | --- | --- |
| `mission_drops_verify` | 154/154 | |
| `key_rules_verify` | 28/28 | |
| `key_depository_verify` | 67/68 | The known `/keys` 10-vs-9 line count (the unbound-keys line); predates this work. |
| `derelict_play_verify` | 138/138 on the 15:26 kernel; 119/138 on the 16:20 one | The failures are "traps stay disabled" and "...surfaces enabled": the other tool's in-progress traps. |
| `derelict_security_verify` | 24/24 | |
| `gate_rotation_verify` | PASS | |
| `eschaton_wings_verify` | PASS | |
| `portal_layout_verify` | 189/189 | One Elite Vanquished `body_bounds` script error, also in the repo baseline. |
| `map_role_wire_check` | PASS | |
| `map_boss_portal_wire_check` | PASS | |
| `portal_announce_wire_check` | PASS | |
| `eschaton_wings_wire_check` | PASS on the 16:20 build | See below. |
| `gate_rotation_wire_check --part types` | PASS | |
| `derelict_verify` | fails | See below. |
| `derelict_generation_verify` | not run | See below. |

- **`eschaton_wings_wire_check`:** the earlier 2 failures were this portal's
  first object id (6950000, inside the wings' 6900000+ range). The ids moved
  to 6800000/6800001 and those checks pass. The evq_run script errors in one
  run came from a library older than the Elite Vanquished run; the 16:20 build
  passes.
- **`derelict_verify` "uses only geometry" / "matching piece sockets":** the
  same failures occur with the shared `game/bin` library and none of this work.
  The other tool's drone work changed the rooms, and this verify predates it.
- **`derelict_generation_verify`:** not run to completion. It writes to
  `res://../builds/`, which the scratch copy lacked, and the run was stopped.
- **Real client:** none was launched.
