# `.bpb` files and textures — how they actually work

**Read this before you touch art.** It is the mental model, not the byte format
(`BPB_FORMAT.md`) and not the how-to for this project's registry
(`ANIMATION_GUIDE.md`). It exists because three separate passes have got the
same thing wrong, and the user has had to report it each time.

---

## The one rule

> **The `.bpb` DICTATES WHERE the textures go. The textures themselves are in
> the PNGs.** — USER-STATED, after the second time a pass shipped pixels cropped
> out of a gameplay recording.

Nothing in this build may draw art that did not come out of a `.png` in
`assets/texture`, positioned by a record in a `.bpb` in the same folder. Not a
screenshot. Not a crop of a video. Not a colour picked by eye and painted into a
`draw_rect`. If the art is not identified yet, **draw nothing** — an empty space
is honest, a wrong or invented sprite is not.

A recording is still enormously useful. It just has a different job:

| the recording is | the recording is NOT |
|---|---|
| a **ruler** — it settles scale, position, spacing, timing, colour VALUES | a source of pixels |
| an **index** — it tells you WHICH clip, out of hundreds | a substitute for the clip |

## The two kinds of file

Everything lives flat in `assets/texture`:

```
sc.m.bpb                        the DESCRIPTOR   <- this is what gets parsed
sc.d.nTJ9eCpjnsH3D84v3i9VdA.bpb descriptor for the downloaded atlas layout
sc.m0.0.png  ..  sc.m0.3.png    the ATLAS PAGES, mip level 0 (full res)
sc.m1.*.png  sc.m2.*  sc.m3.*   the same pages at 1/2, 1/4, 1/8
sc.0.hCr8...png                 downloaded page 0, DIFFERENT sprite packing
```

- **`<set>.m.bpb` is the descriptor** and the only `.bpb` `BpbLibrary` opens
  (`DESCRIPTOR_SUFFIX`). It holds sprite rectangles, clips, aliases and wall
  types — geometry and structure, **no image data at all**.
- **`<set>.m<mip>.<page>.png` are the local/mip atlas pages.**
  `BpbLibrary.get_page()` asks for the mip it is set to (0 in this build).
  A missing page is an error; it must not fall back to a downloaded/hash page.
- **Downloaded/hash pages pair with `.d.<hash>.bpb`, not `.m.bpb`.** Both
  packing and sprite indices change during mip generation. Hulk has three
  downloaded pages and four mip pages. Its `wall1` alias is sprite 2 at
  downloaded page0 `(0,441,800,400)`, but sprite 36 at mip page0
  `(1232,520,800,400)`. Sampling the latter rectangle on the downloaded PNG
  draws completion text and unrelated sprites as a background.
- **Texture imports convert original pages into the mip layout.**
  `build_texture_layouts.py` derives the complete bijection from matching
  aliases, palette IDs, animation parts and character maps, verifies unchanged
  dimensions/offsets, audits stock pixels and writes `texture_layouts.json`.
  The importer uses that map without replacing live descriptors, animation
  references, geometry or perimeter draw tables. A page number or dimensions
  alone never establish that two sheets have the same arrangement.
- A **set** is one zone's or one family's whole kit: `sc` (Star Cathedral),
  `base` (players, projectiles, portals, loot icons), `lobby`, `cave`, `home`,
  `ui`, and so on. `BpbLibrary.get_document("sc")` gets you the descriptor.

## What is inside the descriptor

Four things matter in practice. The byte layout is in `BPB_FORMAT.md`; this is
what each one is FOR.

**1. Sprites.** A flat array of atlas rectangles: `page`, `x/y/w/h`, and an
`offset` that says where the rect's own origin sits. `doc.sprite(i)` returns
one. Sprite indices are stable within a set and are how everything else refers
to art.

**2. Clips** (`doc.animations`, `doc.animation(name)`). A named animation: a
list of **states**, each a list of **frames**, each frame a list of **parts**.
A part is `{sprite index, affine transform, alpha}` — so one frame is a little
scene graph of atlas rectangles. This is why "the .bpb dictates where the
textures go" is literal: the transform in the part record IS the placement.

> **DUPLICATE NAMES ARE NORMAL AND THEY ARE NOT DUPLICATES.** `sc` declares six
> clips called `ext`, nine called `block`, nine called `arch2`. They are the
> engine's RANDOM VARIANTS. `doc.animation(name)` returns only the FIRST;
> `doc.animations_named(name)` returns all of them. Anything that walks
> `animation_names()` sees one of each and silently misses the rest.

**3. Aliases** (`doc.aliases`, `String -> sprite index`). A handful of named
sprites per set — `sc` names nine: `skytop`, `skymid`, `skybottom`, `bossbg`,
`block2`, `block2b`, `block3`, `ledgetel`, `ttri`. Useful, but **they are not a
map of the set** — the Hive room's own border tile is not among them.

**4. Wall types** (`doc.walls`, `String -> id`). `sc` declares
`external=0 ledge=1 libbg=2 tledge=3 twall=4 wall=5`. Every set has `ledge`,
almost every set has `wall` and `external`. **This is the engine's level
vocabulary**: a level does not name sprites, it names TERRAIN TYPES and the set
supplies the art. What is *still* not known is which sprite draws each type —
the ids are sequential (0..5), so they are not sprite indices.

## The scale chain — get this wrong and nothing lines up

```
1 logical px  =  2 atlas px  =  2 client px
```

- `BpbLibrary.ATLAS_TO_LOGICAL = 0.5`. Atlas art is authored at 2x the
  1280x720 logical canvas.
- The decompiled client's own "client px" are the same thing as atlas px, which
  is why `HitNumberGraphic`'s sizes and `Move`'s velocities halve into logical.
- **The real game renders 1 atlas px to 1 screen px.** At 1920x1080 it therefore
  shows 960 x 540 LOGICAL px. This build's canvas is 1280x720 logical at 1:1, so
  it shows more of the world and its text is half the pixel size. That is a
  property of the port, not a bug — but it means **you cannot read a size off a
  screenshot in "pixels" without saying pixels of what**.
- `BpbLibrary.frame_bounds()` returns a frame's tight bounds **in atlas px**.
  Halve it for logical. Every placement helper in this build takes logical.

### Naming conventions that encode sizes

`sc.mledge32/64/96/128/160` and `sc.fledge160/224`: **the number is the ledge's
own width in ATLAS px.** Measured five times over — those clips' walkable lips
are exactly 32/64/96/128/160 atlas px, i.e. 16/32/48/64/80 logical. So
`fledge160` is an **80-logical** platform inside a 98.4-logical sprite. Do not
read the number as the sprite's width.

## Drawing it

Use `BpbSprite`. It resolves the document, walks the parts of the current frame,
and draws each one with `flip * part.transform_for(sprite.offset)` at
`BpbLibrary.atlas_scale()`. Place the node at the clip's ORIGIN — which is
usually the feet, and is **not** the visual centre — and offset through
`frame_bounds()` rather than guessing. `EschatonDecor._add_piece()` and
`HiveDecor._add_piece()` are the same six lines; copy one.

Three things that silently draw NOTHING:

1. **No `play_state_index(0, true)`.** A fresh `BpbSprite` has no current state.
   This has emptied a whole decor layer more than once.
2. **A material assigned before `BpbContent.apply()`.** `apply` sets
   `blend_additive`, and that setter clears `material`. Assign after, and
   re-assign after every later `apply` (a mouth firing, a weapon swapping).
3. **A SubViewport export that runs too long.** Capture tools that resize a
   SubViewport once per frame start returning blank images after a few dozen
   captures. Check the alpha channel of what you wrote; a blank PNG looks
   exactly like an answer. Rendering the parts OFFLINE from a dumped JSON is the
   reliable route for bulk export.

## Finding a piece

In rough order of how well each works:

**1. Slide the art over a picture of the real thing.** `tools/mapkit/ncc.py`.
This is the only method that produces a NUMBER, and a number is what lets you
rank two candidates. A correct piece lands ~0.8-0.99 against gameplay footage —
never 1.0, because the game composites with additive lighting and bloom.

To get the picture: if the camera clamps at the ends of the room, classify
frames by which wall is against the screen edge, median-stack each group (this
deletes every moving thing), and join the plates at their measured overlap. That
is how the Hive room was read; `hive_decor.gd`'s header has the whole recipe.

**2. Render every candidate and LOOK.** A contact sheet of a set's clips takes
two minutes and settles most questions instantly. `tools/sprite_export.tscn`
cuts every sprite rect out of a set's pages.

**3. ORPHAN SPRITES — check these before calling anything absent.** A sprite no
clip references. 103 of `sc`'s 997 sprites are orphans; 68 of `home`'s 242 are. **Three of this project's
most important pieces were orphans**: the Home starfield, the Eschaton nebula,
and the Hive room's entire border band (sprite 197). A name search cannot find
them because they have no name. `sprite_export` labels them `_ORPHAN`.

**3b. SIZE is what separates two clips of the same family, and only a
measurement gives size.** Hive's residue was drawn with `sc.shard` state 1 for
several passes. That pick was made BY LOOKING and it was the right *family* —
same yellow crackle, same warm core — but the residue is `sc.sliverx`, which is
the same motif at 48.5 logical instead of 29.0. A visual pick can be right about
the family and wrong about the member. Measure the thing in the capture, measure
the candidate the same way, and compare the numbers.

Two traps in doing that:

- **A small template in a big window always finds something.** NCC ranked a
  28 px sprite above every larger candidate for that residue purely because a
  small patch can roam the search window. Compare candidates at comparable
  sizes, or skip NCC and measure the extent directly.
- **Threshold both the same way.** A capture is composited over dark terrain and
  carries bloom; a render sits on pure black. A mask tuned on one will not
  measure the other. Put them in windows of the same LOGICAL size and look.

**4. The name.** Last, and only as a hypothesis. Names in this data are actively
misleading: `sc.sliver` is the SHARD, `sc.shard` state 1 is the RESIDUE,
`sc.hive` is a coral growth and not Hive, `scboss` is a different boss, and
`sc.mledge*` are background shelves rather than platforms. USER-REQUIRED: "Make
sure u put the right ones in double check."

## Character maps

A set can carry remaps — `sprite index -> different sprite index` — applied over
a whole clip (`BpbSprite.variant_name`). This is how the same `soldier` clip
draws a Shotgun and a Repeater, and how one portal clip is blue in one zone and
orange in another. A recolour you cannot find as a state is usually a character
map. `base.soldier` alone carries 31 of them.

## Traps that have each cost a round trip

- **`COLOR` already holds the texture.** In a Godot 4 `canvas_item` fragment
  shader, `COLOR` on entry is `texture(TEXTURE, UV) * MODULATE`. A shader that
  samples the texture again and writes `COLOR = tex * COLOR` SQUARES every
  channel. `HitFlash` did exactly this for several passes and desaturated
  everything it touched.
- **Room z-order.** `Room._draw()` paints at z 0, so a decor layer's backdrop
  must be BELOW that and Room must skip its own fill for that map. Child
  `z_index` is RELATIVE by default — set `z_as_relative = false` when you mean an
  absolute layer, or a node at z 8 with children at z 1-4 will bury its own
  `_draw()` under its own art.
- **A raycast does not know about one-way collision.** Godot resolves one-way
  platforms for `CharacterBody2D` moves, not for `intersect_ray`. Anything that
  ends a flight by raycasting will stop on a ledge's UNDERSIDE unless it checks
  the hit normal and the direction of travel itself — and it has to re-cast with
  the passed-through body excluded, because a ray reports only the nearest hit
  and a ledge would otherwise hide the wall behind it. `HiveProjectile._stops_at`.
- **Never scale art to fit.** Pick the nearest authored size and REPEAT it. Every
  repeated piece in `HiveDecor` tiles at its own authored width for this reason.
- **Two numbers agreeing is not evidence.** The Hive room was called `cave` art
  because 630/315.0 came out at exactly 2.000. Rendering the sprite showed a
  flat blue blob. Look at the picture.

## Where the code is

| | |
|---|---|
| `scripts/bpb/bpb_library.gd` | finds the folder, parses and caches documents, loads pages |
| `scripts/bpb/bpb_document.gd` | the parsed descriptor: sprites, clips, aliases, walls |
| `scripts/bpb/bpb_sprite.gd` | draws one clip state; playback, mirroring, character maps |
| `scripts/bpb/bpb_content_registry.gd` | this project's key -> clip table (`BpbContent.apply`) |
| `tools/sprite_export.tscn` | cut every sprite out of a set, orphans labelled |
| `tools/mapkit/ncc.py` | normalised cross-correlation; self-test it before believing it |
| `tools/bpb_verify.gd` | 75 parser checks against an independent Python decoder |

Format details: [`BPB_FORMAT.md`](BPB_FORMAT.md).
Adding art to this project: [`ANIMATION_GUIDE.md`](ANIMATION_GUIDE.md).
