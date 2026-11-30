# Frame measurements from the 2026-08-20 captures

Captures used, all of the live game at starbreak.com:

| clip | what it is |
|---|---|
| `hi.mov` | base character, flat-ground run and two standing jumps |
| 10:40 PM pair | base character jumping the Home shelf tiers |
| 8:33 / 8:34 PM | two higher-Jump-Height characters, jumps |
| `hi2.mov` | Soidal fire, weapon carries Range **and Precise** |
| 11:16 PM pair | Soidal fire, stock-range and Range-500, **neither with Precise** |

The 11:16 pair supersedes `hi2.mov` for anything about jitter: a weapon with
Precise cannot measure it. Every constant below says which capture it rests on.

Method: frames decoded with AVFoundation, per-pixel median background,
background subtraction, connected-component tracking of the player and of every
projectile, least-squares fits. Working unit below is the **half-resolution
video pixel** (the captures are 2x Retina, so 1 half-res px = 1 CSS px).

## The recording scale is identical in every clip

The Home room's outer wall spans exactly **1189 video px** top-to-bottom in all
five captures despite three different browser window sizes (3410x1926,
3420x2172, fullscreen and windowed). The game renders the world at a fixed
world-to-pixel scale and simply shows more or less of it. Raw pixel
measurements are therefore directly comparable between clips; only the origin
shifts.

## Logical scale, pinned four independent ways

`hi2.mov` shows a long horizontal Soidal burst. Twenty-three separate shots were
tracked. Three of their constants are already known from client data, so they
calibrate the capture:

| quantity | measured (half-res px) | model (logical px) | implied scale |
|---|---|---|---|
| projectile speed | 520.2 px/s | 390.6 px/s (`speed 200 * 1000/256 * 0.5`) | 1.3317 |
| wave peak-to-peak | 31.95 | 24.0 (`2 * 24 * 0.5`) | 1.3313 |
| wave period | 67.0 | 50.0 (`100 * 0.5`) | 1.3400 |
| run speed in `hi.mov` | 186.2 px/s | 139.92 px/s (Movement Speed 22) | 1.3308 |

**Scale = 1.332 half-res px per logical px** (2.664 video px per logical px),
consistent to 0.7% across all four. The agreement of the fourth row with the
first three also confirms the character in `hi.mov` really is at Movement
Speed 22, i.e. ungeared base stats -- its Mobility and Body slots are empty.

## Jump, `hi.mov` (base character, two clean standing jumps)

Per-jump parabola fits over the mid-flight frames (rms residual 2.5-3.3 half-res
px, i.e. under 2 logical px):

| | jump 1 | jump 2 |
|---|---|---|
| gravity | 863.0 half-res px/s^2 | 853.3 |
| airborne frames @60fps | 62 +/- 1 | 61 +/- 1 |

Combined, converted to logical units:

- **flight time T = 1.025 +/- 0.017 s**
- **launch speed = 338 +/- 2 logical px/s** (ascent-only fits: 339.0, 336.3,
  and 338.7 from the later 10:40 capture)
- **gravity = 2 * launch / T = 659.5 logical px/s^2**, i.e. the project's 660
- **apex = 86.7 logical px** from `launch^2 / 2g`; **86.0-89** from the direct
  standing-to-apex centroid difference.

(Fitting gravity from the full flight instead gives 644 +/- 13, because the
pre-landing pose change biases the tail of the arc by 6-7 half-res px. The
ascent-only fits and the frame-counted flight time are the trustworthy pair.)

Flight time needs no scale calibration at all and is the cleanest discriminator:

| | apex | flight time |
|---|---|---|
| build's stored base | 87.3 px | 1.03 s |
| measured here | 86.7 px | 1.025 +/- 0.017 s |
| `launch = 230.33 + 2.3615 * stat` at stat 22 | 62.8 px | 0.86 s |

The stored base values are right. The two-point linear fit is wrong at the low
end by 17% in launch speed and 10 whole frames in flight time.

## The curve, refit on three points

A fourth capture (10:40 PM, base character, 80/80, jumping the Home shelf
tiers) was tracked the same way. Its ascent fits to rms 0.49 half-res px and
gives launch 338.7 px/s, matching the two `hi.mov` jumps (339.0 and 336.3).

Constants below come from **flight time**, which needs no pixel-scale
assumption -- count frames between the last grounded frame and the first
grounded frame after landing, then `launch = gravity * T / 2` with gravity 660:

| clip | stat | flight time | launch | apex |
|---|---|---|---|---|
| `hi.mov` + 10:40 clip | 22 | 1.025 s | 338.3 px/s | 86.7 px |
| 8:34 (a34) | 32 | 1.083 s | 357.5 px/s | 96.8 px |
| 8:33 (a33) | 45 | 1.142 s | 376.8 px/s | 107.5 px |

Least squares on those three:

```text
launch = 302.55 + 1.6650 * stat      residuals +0.93, -1.65, +0.72 px/s (0.4%)
```

Collinear in the displayed stat to 0.4%, which is the shape
`PlayerCharacter::jump` predicts. Note a33 is a different shell (hooded
portrait, 50/50 HP) and still sits on the same line, so the displayed-to-internal
mapping appears to be shared rather than per-shell.

The previous pass had `230.33 + 2.3615 * stat`, putting base at 282.3 px/s and a
**60.4 px apex**. Its two calibration points were measured 12-17% low
(305.9 and 336.6 against 357.5 and 376.8 here), and extrapolating that shallow
line back to 22 dragged the base down far enough that the genuine base capture
looked like a mislabelled stat-45 one. The old "measured base ~87 px" was right.

**Ground truth that needs no fitting at all:** in the 10:40 capture the base
character jumps from one Home shelf tier to the next. Both standing poses are
identical, so the tier spacing is exact: **106.6 half-res px = 80.0 logical px**,
and the second tier is another ~82 px. A 60.4 px apex cannot clear either. An
87 px apex clears both with a few pixels to spare, which is what the footage
shows.

### Applied

- `scripts/player.gd`: `jump_launch_offset_px` 230.33 -> **302.55**,
  `jump_launch_per_point` 2.3615 -> **1.6650**. `gravity` stays 660 -- measured
  `2 * launch / T` = 659.5.
- `tools/bomb_jump_probe.gd`: `PLAIN_JUMP` 62.8 -> 87.2 (bookkeeping).
- Verified: `items_verify` 233/233, `air_jump_probe` 12/12, `edge_drop_probe`
  9/9, `bomb_jump_probe` 4/4 cases ok.
- `blast_vertical_recoil_speed` does NOT need re-checking, despite being flagged
  as standing on the old jump model. Its 285.0 came from fitting the free-gravity
  arc *after* each of three casts, and the scale for that clip was confirmed
  against **gravity** (650.5 / 648.1 / 656.3 vs 660), not against launch speed.
  Gravity did not move in this pass, so the fit is untouched.

## Soidal

Four captures, three configurations. `hi2.mov` came first and was misleading on
its own; the 11:16 PM pair -- same character standing still on the Home balcony
firing left, one weapon at stock Range and one at Range 500, **neither carrying
Precise** (user-confirmed) -- is what the constants rest on.

Each shot is tracked individually and fitted in its own rotated frame as
`perpendicular = a + b*s + A*sin(2*pi*s/lambda + phi)`, so the sine path comes
out and `b` is that shot's own axis.

### Angular jitter is 12, not 4 and not 0

Every fitted angle lands on an **integer**: mean distance to the nearest whole
degree 0.106, worst case 0.49 across 48 shots. That is
`_projectile_offsets()`'s `randi_range(0, jitter-1) - jitter/2` showing through
the footage directly.

| | stock-range capture | Range-500 capture | pooled |
|---|---|---|---|
| shots tracked | 16 | 32 | 48 |
| span | -5 .. +5 | -6 .. +5 | **-6 .. +5** |
| pstdev | 3.37 | 3.90 | 3.77 |

All twelve integers in [-6, +5] appear, nothing outside. `randi_range(0, 11) - 6`
is the only width that produces that span: 11 gives [-5, +5] and is excluded by
the eight shots at -6; 13 gives [-6, +6] and would have put ~4 shots at +6 in a
sample of 48 (p = 0.02 for none). Discrete-uniform pstdev for 12 is 3.45,
against the pooled 3.77.

**Both captures give the same span.** Range widens the *fan*, not the *angle* --
the same jitter with more distance to open up in, which is exactly what the two
trails show and why the longer-range weapon looks so much less accurate.

The old `4` was reasoned from "visibly less than the Shotgun's measured 6". It
is three times that. The wiki's "reduced deviation compared to standard
Repeaters" only ever placed Soidal against its own family, not against a Shotgun.

### Why hi2.mov read as zero

That clip's 23 shots were straight to 0.35 deg, which looked like proof of zero
jitter. Its weapon carries **Precise**, which zeroes the roll outright, and its
range proves it was modified too. A Precise-2 weapon and a jitter-0 weapon are
identical downrange. Grading jitter against a capture whose modifiers are
unknown is the trap.

### Range, lifetime, cadence, wave

Spawn and death are both directly visible in the 11:16 captures: every shot
appears at the same muzzle x on its first frame, and every shot dies on the same
line. No muzzle estimate is needed.

| | muzzle x | death x | travel | logical px | atlas | model |
|---|---|---|---|---|---|---|
| stock | 636.5 | 380.9 | 255.6 | 191.9 | 384 | 375 |
| Range 500 | 635.5 | 302.3 | 333.2 | 250.2 | 500 | 500 |

The Range-500 weapon reproduces the modelled 500 atlas px **to the pixel**, so
the modifier's 25-per-rank x 5 ranks is right. Lifetimes follow at 0.492 s and
0.641 s against 0.480 and 0.640.

Cadence, speed, wave period and wave amplitude all match to under 1%: shots are
34.4 half-res px apart in flight at 520.2 px/s = **66.1 ms** against the
authored 66; wave period 50.35 px against 50.0; wave peak-to-peak 24.01 against
24.0.

### Applied

- `scripts/item_database.gd`: Soidal `projectile_jitter_deg` 4 -> **12**, and
  Jansky carried along with it (still unmeasured on its own, still coupled).
- `tools/footage_check.gd`: Soidal rows re-anchored on the stock capture; the
  reconciliation pass now checks Range rank 5 and Precise rank 2 against the
  captures they explain. Also fixed a 5% under-read -- it differenced sampled
  positions, and a shot expires *during* the tick that carries it past
  `max_range`, so the final partial step never appeared. Reads the shot's own
  `_travelled` now.
- `tools/soidal_jitter_probe.gd`: `FOOTAGE_MEASURED_STD_DEG` 3.774 and
  `FOOTAGE_MEASURED_RANGE_DEG` 11.072 filled in; the two dormant checks are live
  and passing (11/11, was 9/9).
- `tools/footage_check.tscn` reports **11/11** against the captures.
