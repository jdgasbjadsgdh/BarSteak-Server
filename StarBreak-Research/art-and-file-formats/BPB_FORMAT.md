# The StarBreak `.bpb` format

> **For the mental model rather than the byte layout — what a `.bpb` is against
> what the PNGs are, the scale chain, orphan sprites, and how to find a piece —
> read [`BPB_AND_TEXTURES.md`](BPB_AND_TEXTURES.md) first.**

Reverse-engineered from the shipped files in `data/texture`, then cross-checked
against Crunchy Games' own dev blog. Every claim below is labelled:

- **VERIFIED** — decoded and confirmed by re-rendering frames against the shipped
  atlas PNGs, or asserted in `tools/bpb_verify.gd`.
- **CORROBORATED** — independently stated in the developer blog.
- **INFERRED** — consistent with the data but not proven.
- **UNKNOWN** — field exists, meaning not established.

## 1. Container

`.bpb` files are **raw Google Protocol Buffers messages** with no header, no
magic bytes and no shipped `.proto`. **VERIFIED** — every byte of all 34 sets
parses cleanly as protobuf wire format. **CORROBORATED** — the client ships
`libprotobuf-8.dll`, `libprotobuf-lite-8.dll` and `libprotoc-8.dll`.

Files come in pairs per texture set:

| File | Meaning |
| --- | --- |
| `<set>.d.<base64hash>.bpb` | descriptor as downloaded |
| `<set>.m.bpb` | local/mip descriptor — **this is the one to read** |
| `<set>.<page>.<base64hash>.png` | full-resolution atlas page |
| `<set>.m<mip>.<page>.png` | mip level `mip` (0 = full 2048×2048), page `page` |
| `dataVersion.bpb` | manifest: set name → available mips/pages |

Only wire types 0 (varint) and 2 (length-delimited) occur.

## 2. Authoring pipeline

**CORROBORATED** by "The Art of StarBreak" Pt. 1 and Pt. 2:

- Animation is authored in **Spriter** (Brash Monkey), Pro Edition, as `.scon`
  (Spriter's JSON project format). `.bpb` is the baked export.
- Characters are a **hybrid** of frame-by-frame and modular puppet animation:
  parts are redrawn per frame *and* transformed. This is exactly what the format
  stores — a per-frame part list where both the sprite index and the transform
  change frame to frame.
- Per-object animatable channels in Spriter are exactly **x, y, x-scale, y-scale,
  angle, alpha**, plus **z-order** and **image swap**. Those are precisely the
  seven `Part` fields below.
- Spriter defines four data-object categories layered over the artwork and
  "exported as data for the game": **Hit Boxes**, **Vul Boxes**, **Emit Points**,
  **Draw Points**.
- The editor origin `(0,0)` is **the character's feet on the ground line**, with
  ruler values increasing downward.

Note: Spriter authors sparse, tweened keyframes. The exported `.bpb` is **baked**
— every frame carries a complete part list at a uniform interval, so a runtime
needs no interpolation. **VERIFIED**.

## 3. Coordinates and units

- Distances are **atlas pixels**, which are **2× logical pixels**. The project's
  1280×720 logical canvas corresponds to the 2560×1440 reference footage.
  **VERIFIED** — the decoded Wildfire renders 39 logical px tall against the
  measured 36 px physics box.
- Origin is the entity's **feet**; **+Y is down**, so a standing body occupies
  negative Y. Same handedness as Godot. **VERIFIED** + **CORROBORATED**.
- Part rotations are **tenths of a degree**, range `0..3599`, clockwise; Point
  angles are whole degrees. The latter matches the original integer
  `AnimPoint::angle_` and the exact weapon aim values 315/45.

## 4. Schema

```proto
// Top level
message TextureSet {
  repeated Page      pages   = 1;  // one per atlas page, in order
  repeated Alias     alias   = 2;  // name -> sprite index
  repeated Wall      wall    = 3;  // name -> sprite index (collision masks)
  repeated ColorSet  palette = 4;  // recolour tables
  repeated Clip      clips   = 5;  // animations
}

message Page   { repeated Sprite sprites = 1; }

message Sprite {
  uint32 x = 1;  uint32 y = 2;      // top-left in the atlas page
  uint32 w = 3;  uint32 h = 4;      // trimmed size
  sint32 nx = 5; sint32 ny = 6;     // NEGATED trim offset; add -zigzag(n) when drawing
}

message Alias { string name = 1; uint32 sprite = 3; }
message Wall  { string name = 1; uint32 id     = 2; }  // an ID, NOT a sprite

message ColorSet {
  uint32 id = 1; uint32 count = 2; bytes colors = 4;  // packed RGB triples
  bool f5 = 5; bool f6 = 6; bool f7 = 7;              // UNKNOWN flags
}

message Clip {
  string        name     = 1;   // entity name, e.g. "soldier"
  repeated CharacterMap maps = 3;
  repeated State states   = 4;  // one per Spriter animation
}

// Spriter character map: substitutes art without re-animating.
message CharacterMap {
  string name = 1;                       // e.g. "shotgun", "berserker", "empty"
  repeated Remap remap = 2;
}
message Remap { uint32 from = 1; int32 to = 2; }   // to == -1 hides the piece

message State {
  uint32 flags       = 1;   // stance/aim selector; absent = default pose
  uint32 param       = 3;   // UNKNOWN
  string name        = 4;   // weapon/character-map name; absent for locomotion
  uint32 duration_ms = 5;
  repeated Frame frames = 7;
  repeated Box   boxes  = 8;   // Spriter Hit/Vul boxes
  repeated Point points = 9;   // Spriter Emit/Draw points
}

message Frame {
  repeated Part parts = 1;
  uint32 time_ms      = 2;   // start time; absent (0) on the first frame
}

message Part {
  uint32 sprite  = 1;
  sint32 x       = 2;   sint32 y = 3;   // pivot, feet-origin, Y-down
  uint32 angle   = 4;   // tenths of a degree, 0..3599
  sint32 scale_x = 5;   // percent, DEFAULT 100, negative mirrors
  sint32 scale_y = 6;   // percent, DEFAULT 100, negative mirrors
  uint32 alpha   = 7;   // percent 0..100, DEFAULT 100
  uint32 blend   = 13;  // ABSENT = BLEND, 2 = BLENDMODE_ADD. NOT z-order; see 9.
}

message Box {
  uint32 id = 1; uint32 start_ms = 3; uint32 duration_ms = 4;
  uint32 left = 5; uint32 top = 6; uint32 right = 7; uint32 bottom = 8;
}

message Point {
  uint32 id = 1; uint32 time_ms = 2;
  sint32 x = 3;  sint32 y = 4;   // feet-origin, Y-down, same space as Part
  uint32 angle = 5;              // whole degrees; only on angled points
}
```

`Part` uses **proto2 explicit defaults** (`scale = 100`, `alpha = 100`), which is
why most parts omit those fields entirely.

### Which fields are zigzag

This is the single easiest thing to get wrong, and mixing them up produces art
that is stretched, mirrored, or offset:

| Field | Encoding | Evidence |
| --- | --- | --- |
| `Part.x`, `Part.y` | **sint32 (zigzag)** | body sprite decodes to exactly `(0, -h)` |
| `Part.angle` | plain uint32 | range is exactly `0..3599` |
| `Part.scale_x/y` | **sint32 (zigzag)** | modal raw value 199 → −100 → mirrored; matches the blog's `x-scale = -1.00000` |
| `Part.alpha` | plain uint32 | range is exactly `0..99`, default 100 |
| `Sprite.nx/ny` | **sint32 (zigzag)** | 3228 of 4143 sprites decode negative |
| `Point.x`, `Point.y` | **sint32 (zigzag)** | see below |
| `Remap.to` | plain int64 | `-1` sentinel encodes as all-ones |

`Point.y` was previously read as a plain uint measured *upward* from the feet.
That was wrong, and it is the kind of error that looks fine until something is
placed by it. **VERIFIED** by `tools/point_y_probe.gd`, over all 4614 points in
`base.m.bpb`:

| Reading | Anchors inside their own frame's artwork bounds | Mean y |
| --- | --- | --- |
| `y = -raw` (plain uint, measured up) | 3177 / 4614 = **68.9 %** | −99.6 |
| `y = zigzag(raw)` | 4547 / 4614 = **98.5 %** | −49.9 |

**98.7 % of the raw values are odd**, i.e. negative under zigzag — a coincidence
no plain-uint field would produce. The negated-uint reading placed every anchor
at roughly twice its true height, which put the Shotgun's muzzle above the
character's head and the Blast's authored arc on the wrong side of the feet.

### Drawing a part — VERIFIED

```
offset = (-zigzag(sprite.nx), -zigzag(sprite.ny))
T      = translate(part.x, part.y) · rotate(part.angle/10) · scale(part.scale/100)
world  = T · (offset + pixel)
```

Rotation and scale pivot at **`part.xy`**, with the artwork offset *inside* that
transform. Pivoting at the sprite's top-left instead detaches held weapons from
the hands — this was checked both ways and rendered.

**The order of `rotate` and `scale` matters and is easy to get backwards.** The
scale belongs in the part's own frame — Spriter squashes or mirrors an object
along its own axes and *then* rotates it — so the composition is
`rotate · scale`, i.e. Godot's `Transform2D.scaled_local()`, not `.scaled()`,
which applies the scale in the parent frame after the rotation. The two agree
for every part that is unrotated or uniformly scaled, which is most of them, and
disagree badly for the rest: `soldier` states 19 and 22 (the horizontal and
downward Blast poses) carry parts at 101.3° and 315.6° with mirrored or
anisotropic scales, and the wrong order scattered the character's limbs across
the screen. Asserted in `tools/bpb_verify.gd` against the idle's gun piece,
which is rotated 279° *and* y-mirrored.

The offset matters: a single logical image is sliced into several atlas
rectangles, and all its pieces share one `part.xy` while each carries its own
offset. Without the offset the pieces collapse onto one point; with it they
reassemble. Across the four player shells, applying the offset puts the median
clip's lowest pixel at **+1 px** from the feet line; omitting it gives **−21 px**.

### The alias and wall tables ARE the level vocabulary — VERIFIED

Nothing in this project read these for thirty-odd passes, and they are the
answer to "how does a room know which texture goes where".

**`Wall` is a list of TERRAIN TYPES, not sprites.** Its second field reads
0,1,2,3,4,5 in declaration order in every set, and taking those as sprite
indices resolves to unrelated art (a chandelier, a flytank). The names are what
matter, and the SAME VOCABULARY appears in every zone:

| set | wall types |
| --- | --- |
| `sc` | external, ledge, libbg, tledge, twall, wall |
| `cave` | external, ledge, midground, transition, wall |
| `home` | external, ledge, wall |
| `lobby` | back, external, floor, ledge, spire, transition |
| `city` | lava, ledge, sledge, stilts, track |
| `lab` | bledge, external, ledge, midground, transition, wall |
| `hulk` | external, external2, internal, ledge, wall, wallcp |

Every set has **`ledge`**; almost every set has **`wall`** and **`external`**.
So a level does not reference sprites at all — it references terrain types, and
the set supplies the art. `ledge` is this project's one-way platforms and `wall`
its solid rects, which is already how `Room` models a map.

**`Alias` is a list of NAMED SPRITES**, and its second field really is a sprite
index. The named pieces are overwhelmingly ORPHANS — no clip references them —
which is the same signature the Home starfield and the Eschaton nebula had.

The most useful convention in it: **`skytop` / `skymid` / `skybottom` is a
zone's three-band background.** The trio appears in `sc`, `scboss` and `city`
alike, and `ice` carries the same idea as `striptop` / `stripbottom`. In `sc`:

| alias | sprite | logical size |
| --- | --- | --- |
| `sc.skytop` | 23 | 125.0 x 250.0 |
| `sc.skymid` | 53 | 2.0 x 1.5 — a strip, meant to be stretched |
| `sc.skybottom` | 1 | 150.0 x 375.0 |

`sc` also names `block2` / `block2b` / `block3` (tiling blocks), `ttri` (a
corner triangle), `ledgetel` and `bossbg`. `city` names `block2` / `block3` too,
so those are a convention as well.

**STILL UNKNOWN: which sprite draws each wall type.** The mapping is not in
either `.bpb` of a set. Until it is found, terrain stays the semantic blockout.

## 5. Timing

**66 ms per frame = 15.1515 fps.** **VERIFIED** (every clip duration in every
file is an integer multiple of 66) and **CORROBORATED** (Spriter's snapping
dialog reads "66ms ~15.15fps"; Pt. 2 states "each frame is 66 milliseconds").

66 is a truncation of 1000/15 = 66.667, so 15 frames run 990 ms, not 1000 ms.
Per-animation rates are overridable ("fps can be modified"), so read
`duration_ms` rather than assuming 66.

## 6. Entity codenames

Shell internal names, **VERIFIED** via `home.m.bpb`'s dispenser and slot clips:

| Internal | Shell |
| --- | --- |
| `soldier` | **Wildfire** |
| `assassin` | Duskwing |
| `heavy` | Ironclad |
| `fabricator` | Fabricator |
| `toaster` | tutorial / Ancient |

## 7. The Wildfire (`soldier`) clip

`base.m.bpb` → clip `soldier`: **69 states, 31 character maps**. **VERIFIED**.

State selection is by **index**, not by name+flags: several states share a flags
value (states 3 and 4 are both `flags = 5`), so the pair is ambiguous.

| Index | flags | Frames | ms | Grounded | Reading |
| --- | --- | --- | --- | --- | --- |
| 0 | — | 24 | 1584 | **no, −43 px** | hovering dispenser preview, not gameplay |
| 1 | 4 | 8 | 1056 | yes | **stand / idle** — VERIFIED against footage |
| 2 | 7 | 8 | 1056 | yes | **crouch** — shortest silhouette, carries a Box |
| 3 | 5 | 2 | 132 | yes | run start/stop transition (INFERRED) |
| 4 | 5 | 6 | 396 | yes | **run** — VERIFIED against footage |
| 5, 6, 9 | 3 | 1 | 66 | yes | airborne pose A — read as ascent (INFERRED); all three byte-identical |
| 7 | 1 | 1 | 198 | yes | airborne pose B — read as apex (INFERRED) |
| 8 | 1 | 1 | 66 | yes | airborne pose C — read as descent (INFERRED) |
| 23–29 | seven | 3 | 198 | yes | `repeater` firing |
| 45–51 | seven | 6 | 528 | yes | `stonebow` firing |
| 52–58 | seven | 6 | 396 | yes | `arblast` firing |
| 62–68 | seven | 6 | 396 | yes | `bthrower` firing |

### Stance families

`flags` groups the base locomotion clips into stances. Established by rendering
each clip and comparing against gameplay footage of the Home hub:

| `flags` | Stance | Evidence |
| --- | --- | --- |
| 4 | standing | matches the footage idle: upright, weapon diagonal across the chest, slow bob |
| 5 | grounded moving | state 4 matches the footage run frame-for-frame, including the dust puffs |
| 7 | crouching | shortest silhouette; one of only two selectors carrying authored boxes |
| 3 | airborne pose A | states 5/6/9, byte-identical to each other |
| 1 | airborne poses B and C | states 7 and 8, genuinely different from each other |

### The jump: what is and is not established

**VERIFIED, from the file alone:**

- States 5, 6 and 9 are **byte-identical** — the same pose registered three times.
- States 7 and 8 are genuinely different poses.
- So there are exactly **three** distinct airborne poses, not five.

**VERIFIED, from footage:** a jump displays three visually distinct poses, held
through the rising / apex / falling phases. Phases were separated by measuring
the character's vertical velocity per frame across three arcs. So a 3-to-3
mapping exists.

**INFERRED — the assignment itself:**

| Phase | State | Pose as rendered |
| --- | --- | --- |
| rising | 5 (= 6 = 9) | extended — arm punched forward-up, trailing leg straight |
| apex | 7 | compact — both knees tucked under the body |
| falling | 8 | arm extended forward, front knee up, rear leg trailing |

This assignment is a **visual read**, not a measurement. Six independent
quantitative checks were attempted and **all were inconclusive**:

| Attempt | Why it failed |
| --- | --- |
| silhouette IoU vs border-median background | mask caught background gradients, aura and HUD |
| body-palette colour key | palette too small; loadout differs in footage |
| cyan-limb chroma key | the Home hub background is itself teal (10k px vs 350 in render) |
| static-plate background subtraction | the aura ring moves *with* the character |
| leg-spread geometry | mask still contaminated; width pinned at ~100 px every frame |
| forward-rendered colour match (no segmentation) | footage loadout and aura tint shift the colours |

The obstacle is real: the player's bright circular aura, a background sharing the
character's palette, and a different equipped loadout. Better evidence would be
footage without the aura, or against a contrasting background.

Weapon clips use a different seven-value set,
`{absent, 4, 12, 15, 23, 29, 7}`, matching Spriter's `<weapon>@<stance>[:<aim>]`
grammar. `7` and `29` render visibly crouched; the rest are **INFERRED**.

The starter **Shotgun reuses the `arblast` action family** and swaps held art
through the `shotgun` character map (`sprite 1772 → 1325`, plus hiding the
authoring placeholders). This is **VERIFIED frame-for-frame** against the
reference: rendered unmodified, state 52 reproduces the footage's airborne shot
exactly — opaque black disc at 0 ms, violet bloom plus grey smoke at 66 and
132 ms, purple sparks at 198 ms, gone by 330 ms — and state 55 is its grounded
twin. The muzzle FX is entirely inside the action clip; it needs no separate
node. The character map recolours the six FX sprites for the equipped weapon:

| base | shotgun | role |
| --- | --- | --- |
| 2485 | 2488 | muzzle core, frame 0 — a black disc with a violet rim |
| 1175 | 1178 | violet/white bloom, frame 1 |
| 475, 649, 684, 1013 | 285, 651, 686, 1015 | spark and dissipation stages |
| 1612, 1200 | (unmapped) | grey smoke puffs, scaled and alpha-faded per part |

The `shotgun` animation is a separate projectile clip: state 0 is flight,
states 1–4 are impacts, and state 5 is expiry.

Without a character map the rig shows Spriter dummy art: a flat orange gun and a
green head block. Those are placeholders, not shipping art.

## 8. Boxes and points

`State.points` (**Emit / Draw Points**) are solid: id, time, position, and an
optional whole-degree angle. The weapon muzzle is **point id 0**: angled firing
poses carry exact `315` (up) and `45` (down), while forward poses omit the angle.
This agrees with `Gun::shoot` indexing `AnimationData::point_[0]` and passing the
integer angle to `setMovement`. Point id 2 is a body/draw anchor, not the muzzle.
Ids 2, 3, 4, and 5 are attachment anchors whose exact roles remain inferred.

**VERIFIED** cross-check on the corrected `Point.y` decoding: on `arblast@4`
(state 55, the grounded Shotgun shot) point 0 decodes to atlas `(31, −49)`, and
the muzzle-core artwork on that same frame — sprite 2488 under the `shotgun`
character map — is centred at atlas `(49.5, −43.5)`. Two independent records,
19 atlas px apart, both at the barrel. Under the old reading point 0 sat at
`(31, −97)`, above the character's head.

The Blast poses carry **five** `id = 0` points each, all at `time_ms = 66`, laid
out as an arc across the cast direction and carrying an explicit angle: `270` on
the two upward poses (states 20, 21), `90` on the downward pose (state 22), and
none on the horizontal pose (state 19). This is the slot list a multi-component
Blast fans across; the starter Blast's two components sit 32 logical px apart,
which matches the middle pair of that arc and the 64-video-px separation
measured in the footage.

`State.boxes` are authored Spriter boxes, but **which category they are is not
determined by the file**, and no rectangle reading tested so far hugs the
artwork. `top ≈ 2 × bottom` throughout, consistent with `bottom` being a
half-height. Four readings were rendered over the art and none matched cleanly,
so `Box.rect()` is documented as **advisory, UNVERIFIED**, and the project does
not depend on it by default.

For gameplay hitboxes the project instead uses the **tight bounding box of the
decoded frame**, which is exact and always available. See
`scripts/bpb/bpb_hitbox_driver.gd`.

## 9. Blend modes

**CORRECTION (2026-09-18): the format DOES record a blend, per part -- field 13.**
Present, it is always 2 (709 parts in `base`, 993 in `lobby`), and 2 is
`BLENDMODE_ADD` in the client's `enum BlendMode`. **VERIFIED** against the live
client: the Eschaton capture (`docs/references/eschaton_capture_20260918_133540.json`)
carries the client's own `FrameElement.blendMode` for 13 clips, and the one part
marked 13 = 2 among them (`lobby.aiglow`) is the one element the client blends 2;
every unmarked part is 1. It is on portal glows, chests, some loot and lobby
props -- mixed with normal parts inside one frame, sometimes interleaved -- and
it is NOT on `blastx`, `fragx`, the shells or any weapon clip. So the two
findings below stand as they are: an FX clip's additive look comes from what
draws it, not from this field. `scripts/eschaton_decor.gd` honours the field;
`BpbSprite` does not yet (no clip it draws in Eschaton's idle states needs it).

The same capture settles a second thing the renderer already did right: a
MIRRORED part (negative scale) flips about its pivot, not in place. The client's
`FrameElement` stores two reference points and swaps to the flipped one whenever
the element's own flip differs from the draw's; all 3696 corners of the 13
captured clips land within 0.84 atlas px of `Part.transform_for`.

The notes that follow were written before field 13 was read. Both cases were
settled against the reference footage rather than guessed:

**Standalone FX clips are ADDITIVE.** **VERIFIED** on the Blast: over 12 frames
of a cast whose burst covers a lit wall, a platform and the black void below it,
**not one covered pixel ends up darker than the same pixel on the pre-cast
plate** (0.0 % across ~5 000 covered pixels per frame, mean red channel +58 to
+72). Additive compositing cannot darken; alpha can, and would have.

**Character clips are NOT additive, including the muzzle FX baked into their
weapon actions.** **VERIFIED**: sprite 2488, the Shotgun muzzle core under the
`shotgun` map, is a solid BLACK disc with a violet rim, and the footage plainly
shows that opaque black disc sitting at the barrel for the action's first 66 ms
frame, occluding the background. Under ADD it would contribute nothing and
vanish. An earlier pass reasoned the other way — "a black disc cannot be
intended, so the art must be additive" — suppressed those parts, and substituted
a projectile-impact clip at a hand-computed offset. That is what put an
unrelated grey cloud at the character's hip. Draw the action clip unmodified and
the whole sequence — black disc, violet bloom, purple sparks, grey smoke —
appears at the barrel by itself.

## 10. Still unknown

- `State.param` is only partly decoded. Values 69/76/77 are confirmed as
  GeneralAnim `0x45/0x4c/0x4d` by `BombJump::doUse`; the meanings of values
  1, 32, 62, and 82 are not established.
- The exact stance/aim meaning of each `flags` value.
- `ColorSet` flags 5/6/7 and how palettes are applied at runtime.
- Which Spriter category each `Box` record is, and its true rectangle convention.
- `Clip` field 2, present but unread. (`State` field 2 is DECODED 2026-09-24: the
  pose a state is a TRANSITION FROM -- `flags` is the pose it draws. soldier 3 =
  WALK from STAND, 5 = FLY_VERT from WALK, 7 = AIR from FLY_VERT, 9 = FLY_VERT
  from AIR. See docs/MOVEMENT_CAPTURE.md and ShellAnimator.POSE_TRANSITIONS.)

## 11. Reproducing the verification

```bash
godot --headless --path <project> --script res://tools/bpb_verify.gd
```

75 assertions covering the reader, the sprite table, transforms (including the
rotate-then-scale composition order), character maps, boxes, points (including
the muzzle cross-check), the Blast burst's directional bounds, frame lookup, the
grounding invariant, and the stance families.

```bash
godot --headless --path <project> --script res://tools/point_y_probe.gd
```

Re-runs the measurement behind the `Point.y` decoding across every clip in
`base`.

To eyeball the result:

```bash
godot --path <project> res://tools/fx_compare.tscn --fx-mode=shotgun
godot --path <project> res://tools/fx_compare.tscn --fx-mode=blast
godot --path <project> res://tools/fx_compare.tscn --fx-mode=poses
godot --path <project> res://tools/fx_compare.tscn --fx-mode=blend
godot --path <project> res://tools/fx_ingame_verify.tscn
godot --path <project> --script res://tools/bpb_shot.gd
```

`fx_compare` renders clips straight from the data, one authored 66 ms frame per
column. `fx_ingame_verify` does the same through the real `player.gd`,
`ShellAnimator` and `BlastCluster`, on both a dark backdrop and the measurement
room's flat teal. `bpb_shot` boots `main.tscn` and writes viewport screenshots
to `user://`.
