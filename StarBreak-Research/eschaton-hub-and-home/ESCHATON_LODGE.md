# The Eschaton lodge

## The request

USER-REQUESTED 2026-11-13 (relayed by the main session, with an in-game screenshot): "Another ai agent create eschaotn lodge assests. Put the eschaotn lodge here where my character is sitting in the screenshot and make it sit neatlly."

Labels: MEASURED, DECOMPILED, INFERRED, USER-REQUESTED. Units: logical px (2 client px, 512 mp). Repo rule: AGENTS.md, "StarBreak art reference rule".

**Art:** made by another AI tool for this map, in `output/eschaton-lodge` (`README.txt`, `final/`). It does not reuse StarBreak pixels.
- **House:** `lodge.png`, 432 × 155 client px (216 × 77.5).
- **Smoke:** 29 frames of 64 × 64 at 66 ms, looping in 1914 ms (timed like `lobby.building1`). Origin (32, 63) at the chimney mouth (71, 5), with the house drawn over it.

**Code:**
- **Clip:** `research/tools/eschaton_lodge/build_lodge_clip.py` writes `game/assets/texture/eschaton_lodge.m.bpb` and `eschaton_lodge.m0.0.png`, the clip `eschatonlodge`.
- **Add-on:** `research/tools/client_addons/build_superior_base.py` `ESCHATON_LODGE`, a FOREIGN clip for the desktop overlay only.
- **Placement:** `game/server/eschaton_wings.gd` `LODGE_*`.
- **Sending:** `game/server/retail_game.gd` `_offer_lodge`, logging `RETAIL_LODGE sent to <id>`.

## Where: the left wing's bay

The screenshot is the left bay of the Eschaton wings (`ESCHATON_WINGS.md`), between the new spire (x 64..160) and the tall left spire (400..496), under the left walkway (144..416, y 1872..1888).

MEASURED in the screenshot, at about 2.14 screen px per logical px:
- the gap between the spires is 517 screen px, which matches the bay's 240;
- the walkway's top is 273 px above the floor, which matches its 128;
- the right walkway (1744) would be off the top;
- the stand at the right is the record's `lobby.ucshop` (object 221, x 423.5..523.5).

## Placement (MEASURED against the record's buildings)

- **The live buildings** (`lobby.building1/2/5`, `midbuilding5`; objects 4, 5, 12, 11) stand on the floor's top, y 2000. They're drawn at z 0, in front of the spire bases (`lobby.spirebase`, z 59). `building2` runs 32 px into the tall spire's base.
- **The lodge's feet** are at (280, 2000): the bay's centre, which is also the centre of the gap between the spire bases (176..384). That's object 6890000, z 0, like the live buildings.
- **Clearances:**
  - The house's base (its bottom 20 rows, opaque over client px 21..405) clears both spire bases, by 6.5 and 9 px.
  - Its eaves (216 px wide, 10 rows at y 1952..1962) touch them by at most 1.5 px.
  - With the smoke, the lodge reaches y 1893.5, 5.5 px under the walkway.
  - It's clear of both spires and of every portal box (live, new and the Derelict's), and no other drawn record object is where it stands.
- **Decor only (INFERRED):** the live buildings have drawn roof ledges 16 px above their tops (`lobby.roofledge*`, terraintype 2). Under this walkway, though, a player standing on the lodge's roof would have their head in the walkway, so the lodge has no ledge and no collision.

## How it draws in the original client

- **The clip** follows the live `lobby.building1` (MEASURED, lobby pack): one state, flags 1, 29 frames 66 ms apart, 1914 ms.
  - Part positions are in client px from the clip's origin, which is the object's bottom centre.
  - In each frame the smoke frame (trimmed) comes first, with its origin at the chimney mouth, part (−145, −150), and then the house, part (−216, −155).
- **Desktop (Mac, Windows):** the add-on overlay (`build_addon_overlay.py`, its own page; `native/client/addon_overlay.h`) carries `eschatonlodge` onto any base pack, stock or modded. The modules report it in report 136's " addon-clips=".
- **Web: not yet.** The web's add-on patches the stock `.d` base pages, and `base.1` has no room left.
  - MEASURED: with the lodge, the build stopped at 223 of 408 sprites; with a half-size copy drawn at 200 % (~21k px), at 319 of 408.
  - A web client doesn't report the clip, so it is sent nothing.
- **Sending:** the server sends the lodge only to a client whose report 136 lists `eschatonlodge` (`ExtraShells.has_addon_clip`). It goes into that client's world once per arrival in Eschaton, as the /spawn dispensers' copies do. Any other client gets nothing, so it never draws an unknown vid (no cyan box).
- **Only with the wings on:** without the wings there's no left bay; the live buildings 4..6 stand there.
- **Its body is its whole art** (USER-REPORTED 2026-11-13, after the 00:59 UTC deploy: "the new lodge dissapears when it is almsot off ur screen").
  - **The problem:** the client draws an object only while its body touches the view (DECOMPILED `WorldView::draw` 0x1000e2489, `MapInfo::getTouching`; `EDGE_CULLING_2026-11-13.md`). The lodge was sent as a 0 × 0 body at its feet. The BarSteak culling hook widens only objects below 3,500,000, and the lodge is 6890000.
  - **The fix:** its body is now the clip's art over every frame, house and smoke (MEASURED from the built clip: −108..108 × −106.5..0 about the feet), so (172, 1893.5) 216 × 106.5.
  - **The art doesn't move:** its bottom centre is the feet, where the client draws the clip, as the record's buildings show (their parts lie above their bodies' bottom centres).
  - **Still decor:** terraintype 0, blocktype 0, not in the world bounds.

## Checks (2026-11-13, local)

- **`game/tools/eschaton_wings_verify.gd`:** PASS, with the 8 lodge checks:
  - on the floor, as the live buildings are;
  - centred in the bay and between the bases;
  - clear of both spires;
  - its base clear of both spire bases, its eaves into them by at most 2 px;
  - under the walkway, smoke included;
  - clear of every portal box;
  - nothing else drawn where it stands.
- **`research/tools/wire/eschaton_lodge_wire_check.py`:** PASS 19/19, including the body covering the clip's art over every frame, with no terrain or blocking.
  - a client reporting the clip is sent exactly one lodge (vid, feet, z 0, state 0 looping 1914 ms), and one again after each return to Eschaton;
  - a stock client is sent none;
  - with `BARSTEAK_ESCHATON_WINGS=0`, nobody is sent one.
- **`eschaton_wings_wire_check`:** PASS 22/22.
- **`verify_superior_base.py`** and **`verify_addon_overlay.py`:** PASS. The overlay has 16 clips including `eschatonlodge`, on one 1024 × 1024 page; the web patch is unchanged.
- **Render:** `research/artifacts/eschaton-lodge/eschaton_lodge_render.png`. The built clip is drawn at its feet into the user's own screenshot, at its measured scale, in two frames of the smoke. A composite, not a client capture.

## Not done / open

- **Web:** needs room on a stock `.d` page. One way is for the builder to place sprites on `base.0` too.
- **Packaging:** the next Mac/Windows `build.sh` packages the overlay, and the add-on is rebuilt then. Not packaged or published here.
- **Real client:** not run.
