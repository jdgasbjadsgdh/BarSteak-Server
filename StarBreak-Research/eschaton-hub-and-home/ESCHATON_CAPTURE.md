# Eschaton, read out of the live client

Eschaton is no longer transcribed from a picture. Every platform, prop, tile and
background graphic comes from one structural snapshot of the real lobby, taken
from the client's own memory. Every placement and draw-order rule follows the
client, decompiled from `mvmmoclient.exe.c`.

| | |
|---|---|
| capture | `docs/references/eschaton_capture_20260918_133540.json` (+ `.summary.txt`) |
| plugin | `tools/sbpe/eschaton_capture.py` (installed in `sbpe-windows-1.7.0/plugins/`; needs `sc_boss_recorder.py` beside it) |
| emitter | `tools/mapkit/emit_eschaton_capture.py` |
| generated data | `scripts_commented/eschaton_map.gd` -> `game/scripts/eschaton_map.gd` |
| renderer | `scripts/eschaton_decor.gd` |
| geometry, portals | `scripts/room.gd`, the ESCHATON section and the portal constants |
| check | `tools/eschaton_capture_verify.tscn` (77 checks, headless) |
| photographs | `tools/eschaton_shot.tscn` (not headless; 11 spots through the real camera) |

To re-emit after a new capture:

    python3 research/tools/mapkit/emit_eschaton_capture.py path/to/eschaton_*.json

## What the capture holds, and what each piece is

The capture's texture manifest hashes every `lobby` atlas page and descriptor,
and all 16 match `game/assets/texture` byte for byte. So what it references is
what this build draws.

| piece | count | what the client does with it |
|---|---|---|
| server objects | 258 | terrain, props, portals, NPCs; `Properties` in mPixel (512 per logical px) |
| terrain | 5 solid + 82 ledges | `enum TerrainType`: 1 PLATFORM (solid), 2 LEDGE (one-way), 4 LADDER (two 0 x 0 bounds markers) |
| placed scatter | 352 | `ScatterGraphic`s: 5 panel sprites + 17 clips, parallax 6..52 |
| uniform backdrop | 1 | `lobby.space1`, the 1024 x 640 nebula, tiled 1:1 at parallax 4 |
| tile layer | 494 tiles | the generated `tiles60` layer; it draws every `lobby.ledge`, `lobby.floor` and `lobby.spire` object |

**Units.** Object positions are mPixel (`>> 8` gives client px); graphics and
tiles are client px, 2 per logical px; atlas px equal client px.

**The frame.** The capture's world bounds start at logical (-192, -1472), and
everything is shifted by `EschatonMap.SHIFT` so they start at (0, 0).

- World bounds: 2512 x 2016. `WorldView::recalculateWorldBounds` is the union of
  every terrain object that draws.
- Camera bounds: (0, 16, 2512, 2000), the same union over the objects flagged
  `boundsworld`. `updateOffsets` clamps the client's view to these.

The emitter re-derives both from the terrain and asserts they match.

## How each piece is drawn (all DECOMPILED)

- **Where an object draws.** `WorldView::drawAnimatedImage` / `drawImage`: the
  clip or named sprite's ORIGIN goes on `(x + w/2, y + h)`, the object rect's
  bottom centre. It is mirrored when `facing` is set and in 91..269 degrees.
- **Which state.** `VidAnimData::getAnimIdForPose`: a one-state clip draws 0, and
  a multi-state clip draws its POSE_AIR state. For every clip drawn here that
  is state 0; the emitter asserts it. `State.flags` is the `Pose` enum
  (1 AIR, 4 STAND, 5 WALK, 7 CROUCH).
- **Z.** `WorldView::getObjectZ`: an object whose Properties never set `z` draws
  at **40**, not 0. That is what puts a merchant stand (40) behind its item (39)
  and its glass cover (38) in front. (The items are not drawn here: the shops
  are empty, see below.)
- **Order.** `WorldView::Drawable::compare`: higher z first, then object id.
- **Parallax.** `zValueToParallax` = clamp(200 - z, 0, 100). `ScatterGraphic::draw`
  puts a graphic at `round((cam - world) * (100 - parallax)/100 + anchor - cam)`.
  The anchor is `initial + render point`, and the animation phase is
  `id * 47 ms`. The backdrop (`Uniform::draw`) uses its own rule: the x phase is
  `cam.x * parallax / 100` in the capture's absolute frame (C truncation), and
  the y phase is taken about the world's vertical middle.
- **Tiles.** `Tiles::draw`: a tile's pivot lands at its footprint's centre. The
  flip is a UV swap inside the destination rect, then the turn is about the
  pivot, clockwise. The plugin read `tw * th` values, but the client allocates
  `(tw-1) * (th-1)`; the 290 trailing values are heap and are discarded.
- **Blend.** Per part, `.bpb` field 13 (2 = ADD). Four props interleave additive
  and normal parts inside one frame, so `EschatonDecor.BLEND_SHADER` draws both
  in one pass through premultiplied alpha. The client's BLEND is
  (SRC_ALPHA, 1-SRC_ALPHA) and its ADD is (SRC_ALPHA, ONE).
- **Part transform.** The project's `Part.transform_for` reproduces
  `FrameElement::draw`. Across the 13 clips the capture carries elements for,
  all 3696 quad corners agree within 0.84 atlas px (the client's integer
  rounding), mirrored, scaled and rotated parts included.
- **Sheets.** Client sheets 29/30/31 are `lobby.m0.0/1/2`. All 1160 src rects in
  the capture match a sprite in `lobby.m.bpb`.

## What is hidden, and what is disabled (USER-REQUIRED)

"Make the portals that we haven't added invisible and uninteractable. For
interactables we haven't added in, just make them unable to be interacted
with."

- **Hidden, neither drawn nor spawned:** the capture's 34 mission portals
  (`EschatonMap.PORTALS`): Vanquished, Fire Forest, Temple of the Lost, Strands,
  Frozen Blight, Fungus Cave, Underground Base, Graveyard and their elite forms.
  None is a mission this build has. The capture is one account's view, and the
  `nu*` vids are the not-yet-unlocked variants.
- **Drawn, not interactable:** 12 merchants, 4 hat stands, 8 key drops, the UC
  shop and the guild registry. They carry no outline, no prompt and no [A].
- **The shops are EMPTY** (USER-REQUIRED: "remove the hats and items from the
  shops ... make them be empty"). The stock is the 16 `loot-*` objects the server
  attaches to the stands (motion `rel` to a type-7 interactable). The emitter
  lists them in `NOT_DRAWN`; the stands and their glass covers still draw.
- **Interactable:** the Home door and this build's four mission portals, nothing
  else. `eschaton_capture_verify` stands the player at the feet of all 61 capture
  interactables and checks that only those five ever light.

## This build's portals, at the capture's place and size (USER-REQUIRED)

The client's interact box is the object's own rect
(`WorldView::drawInteractRect`: `x-1, y-1, w+2, h+2` client px, green), not the
art's bounds. Every mission portal in the capture is **55 x 80**; the Home door
is 48 x 80. The portal art now hangs from the clip origin on the feet. It used
to hang by its authored bounds, which lifted it 26.3 px (`base` portals) or
33.0 px (`lobby.scportal`).

| portal | where | how placed |
|---|---|---|
| Home | object 86's feet (920, 2000), box 48 x 80 | the capture's own door, gate "Home"; x unchanged, y off the old 1990 safety floor |
| Hive | slot of object 154452 (hidden Elite Frozen Blight), feet (2176, 1552) | USER-PLACED as the old map's placeholder 44, which the fit lands on this slot |
| Elite Hive | slot of object 154448 (hidden Frozen Blight), feet (2192, 1424) | placeholder 46, one ledge up the same column |
| Elite Graveyard | top centre of ledge 38, (2000, 1360) | old platform 59; no portal there in the capture |
| Star Cathedral | (1432, 1905), in the middle of the depository tower | USER-REQUIRED "in the middle of the pillar structure ... vertically as well": x is the tower's axis (object 130's origin), y puts the portal's opaque middle on the tower's, MEASURED alpha > 170 (trap 6). It was (1423, 2000), standing on the floor |
| training dummy | object 101's feet (1600, 1840), on the upper shop ledge | the capture's real dummy; the user had solved (1601, 1830) off screenshots |

The fit from the old transcription to the capture is x' = 1.00124x - 2.66,
y' = 1.00182y - 1.95, rms 1.06 / 3.96 px over 69 platforms. It moves each
user-placed spot by a pixel or two, not by a map.

## Open, labelled

- **The NPCs are frozen.** The old lady, roomba and hoverbot wander on server
  AI. The capture holds one 50 ms step of that. They draw where it caught them,
  with their idle clips looping, and the roomba and hoverbot (both ledges in the
  client) get no collision. A capture of their positions over time would settle
  their paths.
- **The scatter was generated for the capture's 2560 x 1600 client view.** The
  client spreads each layer over `view + (world - view) * parallax/100`. At this
  build's 1280 x 720 logical (2560 x 1440 client px) the horizontal spread is
  identical and the vertical one differs by at most ~69 logical px on the
  farthest layers. That is invisible over the opaque backdrop.
- **Graphics quality.** Every scatter graphic draws, which is GQ_BEST; all 352
  have `max_gq` 4. The capture does not record the GQ the user plays at.
- **The camera** still snaps to the player. The client eases horizontally
  (`max(1, |dx|/200)` px/ms) and holds a 30-70 % vertical dead zone
  (`updateOffsets`). That is a global camera change and was not made here.
- **Star Cathedral's box.** An older note said a real-game screenshot showed a
  104 x 164 box around the SC portal. That screenshot is not in the repo. The
  box is now the 55 x 80 every live mission portal has; one real-game capture of
  the SC portal's outline settles it.
- The mission-room exit portals (`Room._place_exit_portal_art`) still hang by
  their art's bounds. They were placed by eye against fight videos, so they were
  left alone.
