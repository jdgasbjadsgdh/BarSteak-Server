# Damage number capture (`damage_number_capture.py`)

An SBPE plugin that records **exactly** how the live client draws its damage
numbers (`HitNumberGraphic`), so `game/scripts/damage_number.gd` can be rebuilt
from the client's own data instead of from video. Source:
`research/tools/sbpe/damage_number_capture.py`, installed identical in
`~/Downloads/sbpe-windows-1.7.0/plugins/`. Self-contained (imports no other
plugin).

**Kinds recorded** (the client's `NumType`) -- the ALLY kinds are ignored,
USER-SCOPED 2026-09-24 ("ignore ally"):

| kind | NumType | what |
|---|---|---|
| hit | `NT_SELF_ATTACK` (2) | your hit |
| crit | `NT_SELF_CRIT` (4) | your critical hit |
| armor | `NT_SELF_ARMOR` (6) | your hit, reduced by the target's armour |
| hurt | `NT_SELF_HURT` (0) | damage you take |

## What to do (the ask)

1. Put the file in SBPE's `plugins/` folder. For the capture, in SBPE's
   `config.ini`:

       [plugin_ui_damage_capture]
       enabled = no          (the older recorder screenshots 30x a second)
       [plugin_zoom]
       level = -1            (1:1 -- the default)

2. Play. The first damage number opens a recording; the bottom-right corner
   says what it has, e.g.
   `DMGNUM REC 14: hit 11 crit 3 | clean hit 4/4 crit 1/4 | tex 4/4 | tables ok`.
3. In Home at the training dummy:
   * **single shots**: ONE shot, wait until its number is gone (1 s), ~15 times;
   * **crits**: with Crit Chance on the character, keep single-shotting until
     the corner shows `crit 4/4` under *clean*;
   * a few seconds of **held fire** (stacking, drift);
   * the **smallest and biggest** numbers you can make (1 digit, 3-4 digits);
   * if you can: get **hit** by something, and hit an **armoured** enemy.
4. 30 s after the last number (or on leaving the world) the recording is
   written to `<sbpe>/damage_number_captures/`. **Zip that whole folder and
   send it.**

Every kind's texture and colour is read out of the client's own table whether
it happens in play or not; playing each one checks its motion as well.

## What the client does (DECOMPILED, `mvmmoclient.exe.c`)

- `WorldView::handleDamage` (only when damage > 0): origin = target's
  bottom-centre + the damage event's (x, y), all client px:
  `(((wmp/2 + xmp) >> 8) + x, ((ymp + hmp) >> 8) + y)`. New
  `HitNumberGraphic(z = -30, startTime = mySubWorldT)`.
- Constructor: a target with `ownertype == 1` (a player) gives `SELF_HURT`
  if it is you -- and on that path `isSelf_` is **never written** (whatever the
  heap held). Otherwise `isSelf_ = you dealt it`, kind = crit ? CRIT : armour ?
  ARMOR : ATTACK. `z += textProps_[nt].dz`;
  `NumberTexture("HemiHeadBold", textProps_[nt].size, textProps_[nt].color,
  outline 2, 0xff000000, damage)`; `xVel_ = rand() % 10000 / 100 - 50`
  (integer, -50..49 client px/s).
- `update(t)`: `f = (t - startTime)/1000`; `rect.x = (int)(xVel*f + x) - w/2 -
  offset.x`; `rect.y = (int)((6f-3)^4 + y - 64) - h - offset.y`. Ghidra prints
  every one of these casts as `(int)ROUND(...)`; MEASURED, they truncate (see
  RESULTS), and the x sum is a float.
- `isDone`: `startTime + 999 < t` -- 1000 ms, no fade.
- `sizeMultiplier(t)`: 1.0 unless `isSelf_`; table = `isCrit_ ? cmults :
  mults`; frame k = dt/66: k < 1 -> 0.66; k < 6 -> lerp(table[k-1], table[k],
  (dt % 66)/66); else table[5].
- `NumberTexture::renderAt(x, y, s)`: s == 1 -> as is; otherwise bottom-centre
  anchored: `x = (int)(w/2 + x - w*s/2)`, `y = (int)(y + h - h*s)`,
  `dw = (int)(w*s)`, `dh = (int)(h*s)`.
- `XDL_GetNumberDict`: digits 0-9 rendered one at a time (SDL_ttf Blended: the
  outline pass, the fill blitted over it at (outline, outline)), packed left to
  right into one RGBA texture; `spacing = size / 8`. Cached per
  (font, size, colour, outline, outline colour).
- `XDL_SizeFromNumberDict`: `w = sum(digitWidth[d] - spacing)`, `h = height`.
- `XDL_DrawFromNumberDict`: `s = dw/sw`, `x = dx + dw`; for each digit from the
  LEAST significant: `dwd = (int)(digitWidth[d]*s)`, `x = (int)(x - dwd +
  spacing*s)`, draw source (`digitPos[d]`, 0, `digitWidth[d]`, `sh`) at
  (`x`, `dy`, `dwd`, `dh`), colorMod `0xff000000`, BLEND. Right to left, so each
  digit is drawn OVER its right-hand neighbour where they overlap by `spacing`,
  and the ink runs `spacing` px past the nominal box on the right.
- The renderer: textures `GL_LINEAR` both ways, `GL_CLAMP_TO_EDGE`; BLEND is
  `glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)`; the fragment shader is
  `vec4(tex.rgb + colorMod.rgb, tex.a * colorMod.a)`, so `0xff000000` leaves the
  texture as it is. Desktop GL (textures are uploaded with internal format 4).
- `textProps_[8]`, `mults[6]`, `cmults[6]` are static DATA: the listing carries
  the reads, not the values. The plugin reads them out of the running client.

## What it records

- **The tables**: `textProps_` (colour, size, dz) for the four kinds, `mults`,
  `cmults`, and every other symbol candidate with its values.
- **The textures**: every number-dictionary texture a recorded number uses,
  plus the four kinds' own, made with the client's own `XDL_GetNumberDict` and
  the table's arguments. Pixels exactly as the GPU holds them
  (`glGetTexImage`; an FBO read if that is missing), the digit metrics (read
  from XDL's `numberDictData_` AND derived through `XDL_SizeFromNumberDict`),
  per-digit ink boxes and colours.
- Every `XDL_GetNumberDict` call (arguments -> texture).
- **Each number**: spawn (every field, objects around the origin, own shots that
  vanished that frame, the player), then on every frame its age, rect, the view
  offset, the `XDL_DrawFromNumberDict` call that drew it, and (for most) the
  per-digit `XDL_DrawTexture` calls inside it.
- The server's damage events (`GeneralUpdate` damage) and the target's box.
- A few frames' **draw order** around the numbers (what is drawn over them).
- **Pixel crops**: for the first clean numbers of each kind, the framebuffer
  around the number just BEFORE and just AFTER it is drawn, every frame. The
  client batches its draws, so the plugin first flushes them the way the
  client's own draws do (a zero-size transparent textured quad, then a
  zero-size transparent fill: each draw-mode switch flushes the batch before
  it), then `glReadPixels`.

GL safety: the client checks `glGetError` after its own calls and EXITS on a
stale error (`Logging FATAL`), so every plugin GL call is followed by draining
`glGetError`; the bound texture, active unit and framebuffer are put back.
`XDL_QueryTexture` on a non-texture is also FATAL, so only dictionary handles
(from live numbers or `XDL_GetNumberDict` itself) are ever queried.

## Outputs (`damage_number_captures/`)

| file | what |
|---|---|
| `dmgnum_<date>_<time>.summary.txt` | read this first |
| `... .digest.json` | the same, for tools |
| `... .jsonl.gz` | everything, raw (gzip, one JSON a line) |
| `..._tex/dict_<tex>_<colour>.png` | a digit texture, exact RGBA |
| `..._px/<kind>_<id>_v<value>.png` | one clean number: a row per frame, BEFORE \| AFTER |
| `symbols_cache.json` | the symquery answer, keyed by the exe |

The summary works out: the tables; each texture's metrics, checked (`spacing =
size/8`, widths sum to the texture, height, direct == derived, GL size == XDL
size); the motion formula against every frame (f and the x sum as floats or
exact; truncated as the client does, with half-even and half-up rounding kept
as controls); the grow scale
against every draw call; the digit layout against every digit draw; the grow
keys MEASURED from the draws alone (a least-squares line per 66 ms frame --
this is what stands in if the symbols are not found); xVel's distribution;
lifetime; z per kind; where the origin sits on the target and on the shot that
hit; what is drawn over a number; and the **pixel model** -- the texture,
GL_LINEAR, the blend, composited over each BEFORE crop and compared with the
AFTER one, with GL_NEAREST alongside as the control.

Offline, plain Python 3.6+ (Pillow for the pixel model):

    python damage_number_capture.py damage_number_captures/dmgnum_X.jsonl.gz
    python damage_number_capture.py --aggregate damage_number_captures/*.digest.json

## Options (`[plugin_damage_number_capture]`)

`record`, `output_dir`, `idle_close_s` (30, on the client clock),
`resolve_symbols`, `symbols` (`text_props=0x... mults=0x... cmults=0x...
number_dict_data=0x...` to override), `textures`, `all_kinds`, `pixel_crops`,
`clean_per_kind` (4), `max_tracked_per_kind` (12), `max_tracked_live` (3),
`crop_pad` (4), `isolation_px` (96), `digit_draws`, `digit_draw_budget` (800),
`frame_order`, `order_frames` (6), `context_px` (96), `compress`, `analyze`,
`analyze_missing`, `indicator*`, `color_*`.

## Tests (fake client, `research/tools/sbpe/harness/`)

    /private/tmp/starbreak_blast_venv/bin/python damage_number_capture_test.py  ../damage_number_capture.py   # 63
    /private/tmp/starbreak_blast_venv/bin/python damage_number_capture_edges.py ../damage_number_capture.py   # 24

(any venv with cffi + Pillow). `dmgnum_world.py` makes numbers the way the
constructor, `update`, `sizeMultiplier`, `renderAt` and the number dictionary
do, with INVENTED tables and glyphs, behind a software GPU that batches like
XDL (quads wait until the draw mode or blend changes), samples GL_LINEAR, blends
SRC_ALPHA and answers the GL calls. Three deliberate breakages were run and each
turned the check meant for it red: no flush (pixel model max diff 255), no
guard for numbers freed by this frame's cull (a freed struct read, ages past
999), no GL restore (the client's bound texture lost).

## RESULTS -- the capture of 2026-09-24, and what was built from it

Five recordings, archived with the plugin's re-run summaries at
`research/docs/references/damage_number_capture_20260924/`: 409 numbers (207
hits, 38 crits, 160 armour-reduced, 4 hurt), 36,517 frames, 36,476 draw calls,
4,653 per-digit draws, 34 pixel strips (1,903 framebuffer crops). Home's
training dummy, a City run and a Hulk run. All four symbols resolved.

**The tables, read out of the client's memory** (textProps_ at 0x65B960,
mults at 0x65B948, cmults at 0x65B930 -- side by side, as the listing had them):

| kind | colour (ARGB) | size | dz | z |
|---|---|---|---|---|
| hit | `ffffffff` | 18 | 0 | -30 |
| crit | `ffff0080` | 24 | -1 | -31 |
| armor | `ff98a898` | 18 | 0 | -30 |
| hurt | `ffff0000` | 18 | 0 | -30 |

    mults  = [0.66, 1.5, 1.5, 1.25, 0.8, 1.0]     (float32: 0.66 and 0.8 are not exact)
    cmults = [0.66, 2.0, 2.0, 1.5, 0.8, 1.0]

Two things remembered by the user are overturned by the table: a crit is BIGGER
than a hit (24 against 18) and grows on its own curve (2x peak against 1.5x),
and its colour is `#FF0080`, not `#D61076`.

**The textures**: size 18 -- 151 x 22, digitWidth `[16, 9, 16, 16, 16, 16, 15,
15, 16, 16]`, spacing 2; size 24 -- 182 x 30, `[19, 12, 19, 19, 19, 19, 19, 18,
19, 19]`, spacing 3. Every check passed (spacing = size/8, the widths sum to the
texture, numberDictData_ = derived, GL size = XDL size), and the pixels were the
same bytes in all five sessions. They ship as `game/assets/damage_numbers/`.

**THE CLIENT TRUNCATES.** Ghidra's `(int)ROUND(x)` is the x87 FISTP under GCC's
truncating control word, i.e. a C cast. Rounding matched 51% of the frames' x,
61% of their y and 68% of the draws; truncation matches 36,516 of 36,517
frames, every unambiguous draw and every digit draw. update()'s x sum is also
rounded to a float before the cast (in double, 40 frames land one pixel left).

**The drift leans left.** msvcrt's rand() has RAND_MAX 32767, so `% 10000`
folds 0..2767 in four times: 142 of 409 drifts are <= -23 (34.7%), against 28%
even and 34.1% for the 15-bit rand() -- 78:1 for the 15-bit model.

**Hurt numbers grow like hits.** isSelf_ is never written for them; it read 1
on the four recorded and 2 on the ones the plugin crashed on (see below). Any
nonzero byte grows.

**The draw order**: a lower z draws later, so crits draw over hits; equal z
draws in the order the figures were made. Nothing is ever drawn over a figure.

**The pixels**: the plugin's model -- the texture, GL_LINEAR, the SRC_ALPHA
blend -- reproduces the client's framebuffer to 2 levels on every crop. The
GL_NEAREST control misses by up to 191.

**Two recorder faults, both fixed since (1.0.0 -> same version, fixed in place)**:
PyPy's cffi refuses to read a C++ `bool` holding 2, so hurt numbers with
isSelf_ = 2 raised in the spawn and were never recorded (377 errors in one
session); the exception also skipped that frame's cull guard, which is how one
row was read after the client freed its figure. And when two numbers shared
texture, value, size and spot, the recorder could attach both calls to one of
them (5 draws, 4 crops). The fixture flags both (`late`, `amb`); the plugin now
reads bools as bytes, never lets one spawn abort a frame, and matches each
figure to one call a frame, ties settled by the call renderAt predicts.

### Built from it

`game/scripts/damage_number.gd` (commented: `research/scripts_commented/`)
draws the client's own textures with its metrics, its tables, its truncating
arithmetic, its 15-bit drift, GL_LINEAR with the neighbour bleed (`clip_uv`
off), and the anchor moved onto the screen's pixel grid (the client's figures
sit on whole pixels; this camera does not). It replaces the TTF approximation
(HemiHeadBold + embolden, outline tuned by eye) entirely.

Checked by:

    godot --headless --path game res://tools/damage_number_capture_verify.tscn   # 53
    godot --path game res://tools/damage_number_pixels.tscn                        # 5, windowed

`damage_number_capture_verify` replays every recorded frame: 36,516 rects,
36,192 draw calls, 4,646 digit-quad sets -- all exact -- plus the tables,
metrics, textures byte for byte, the order, the drift and the lifetime.
`damage_number_pixels` rebuilds 1,887 recorded frames in Godot's own renderer
over their BEFORE crops and compares with the client's AFTER crops: **max 1
level, mean 0.04, 0 of 2.13M pixels off by more than 3** (NEAREST control: max
191). Two deliberate breakages (no float32 x sum; rounding for truncation) turn
the replay red (40 frames; 5,526 draws).

The fixture: `python3 research/tools/damage_number_fixture.py
research/docs/references/damage_number_capture_20260924`.

**Scale.** The textures are client px, two to a logical px. At 2 screen px per
logical px (a 2560x1440 window on the 1280x720 view) a settled figure is the
client's, pixel for pixel. At other window scales it scales with the world, as
the client's own figures do under a scaled canvas.
