# Reconstruction measurements and assumptions

This room and controller combine measured approximations from the supplied
screenshots/recordings with behavior recovered from the decompiled client. The
player, items, projectiles, impacts, and Blast now render the supplied original
BPB/atlas assets; the room remains flat-color reconstruction geometry.

## Logical scale

The two room screenshots are 2048 × 1152 and the gameplay recordings are
2560 × 1440. Repeated edges, wall thicknesses, platform heights, and player-box
sizes line up after normalization to a 1280 × 720 logical canvas:

- screenshot scale: 1.6×;
- recording scale: 2×;
- gray wall thickness: approximately 16 logical pixels;
- standing player: approximately 16 × 36 logical pixels;
- crouching player: approximately 16 × 24 logical pixels.

The player's node origin is at its feet. Changing hitbox height therefore does
not move the contact point on the floor.

### Collision boxes by class

| class | standing box | source |
|---|---|---|
| Wildfire (`soldier`) | 16 x 36 | pinned by `tools/bpb_verify.gd`; the ruler every other capture is scaled against |
| Duskwing (`assassin`) | 14 x 32 | four independent sources, see the hand-off's "Duskwing's body box" |
| **Ironclad** | **30.6 x 42.0** | MEASURED 2026-09-05, below |

#### The Ironclad — MEASURED off the Star Cathedral map overlay

USER-REQUIRED: "use ONE of the yellow smallest boxes as it is a duskwing and has
known dimensions so u can extrapolate", and then the same for the biggest.

Source is `2026-09-04 16-57-36.mp4`, in the windows where the client's
`map visible = yes` overlay is up. That overlay draws every entity as a filled
rectangle at one fixed scale, so the Duskwing and the Ironclad are in the SAME
IMAGE and the comparison needs no cross-capture assumption at all.

Both families were integrated at subpixel — per-pixel coverage against the local
background, summed, and divided by the peak row and column — over every marker
that was isolated by seven clear pixels on all four sides, across 56 frames:

    smallest yellow (Duskwing)   n=34    7.156 x 16.792 overlay px
    biggest  marker (Ironclad)   n=48   15.866 x 21.932 overlay px

The Duskwing fixes the scale at 7.156/14 = 0.5112 and 16.792/32 = 0.5247, i.e.
**0.5206 px per logical px**, the two axes agreeing to 1.05%. Dividing the big
family through gives **30.48 x 42.13**; taking the two per-axis ratios against
the Duskwing instead, which cancels any per-axis stroke bias, gives
**31.04 x 41.80**. The two routes are 1.8% and 0.8% apart, so:

    Ironclad standing collision box  =  30.6 x 42.0 logical

**The big family is one entity, not two Duskwings fused.** That was the real
risk — two 8 px markers touching read as one 16 px marker. It is ruled out by
the LOCAL PLAYER's own green marker, which is one entity by construction and
measures 15.93 x 21.95 over ten isolated frames, matching the yellow big family
to half a percent. Isolated big markers also appear mid-air at eight different
altitudes, which two players in perfect lockstep would not.

The shape corroborates the earlier, cruder reading in
`tools/mapkit/README.md` — 34 x 48 from a 90 x 127 Eschaton capture, flagged
there as inferred with edge bleed. Its ASPECT is 0.708 against this 0.723, a 2%
agreement, which is what identifies the class; its SIZE is 11% larger, which is
the bleed that reading warned about.

**It has since been used as a ruler in a second, unrelated capture and held.**
Fitting `measured = true * s + stroke` to the authored `scboss` pink BOX_HIT and
to this Ironclad box in `docs/references/sc_boss_platform_hitboxes_2026-09-05.png`
— four equations, two unknowns, two completely independent objects — closes at
s = 1.3361 px per logical and a 2.02 px overlay stroke, with every residual
under a quarter of a pixel. See `docs/SC_BOSS.md`.

## Horizontal movement and jumping

Frame-to-frame tracking in the supplied movement clip produced a full-speed
horizontal plateau of roughly **140 logical pixels per second**. The controller
maps Movement Speed 22 using:

```text
22 × 6.36 = 139.92 px/s
```

There is **no horizontal acceleration or deceleration** in this game (only
Ironclad's dash accelerates, and it is not implemented). Horizontal speed is set
instantly, so pressing a direction snaps to full speed, releasing snaps to zero,
and switching directions reverses in a single physics tick — on the ground and
in the air alike. The blast control lock is the only carry-over: for its short
duration the recoil velocity is preserved instead of being overwritten by input.

Tracking clear full jumps produced approximately:

- apex displacement: 87.3 logical pixels;
- gravity fit: 655–660 logical px/s²;
- launch-speed fit: 338–340 logical px/s in continuous time;
- level-ground flight time: 1.03 seconds.

Godot advances this controller in fixed 60 Hz physics steps. Jump apex is mapped
to be **linear in the Jump Height stat**, not the launch speed. The reference
point is stat 22 → **333.96 px/s** launch → ~87 px apex (a 62-tick level-ground
flight). Launch is scaled as:

```text
launch = 333.96 × sqrt(jump_height_stat / 22)
```

so apex scales roughly linearly with the stat (stat 47 at MK VI → ~488 px/s →
~185 px apex) instead of quadratically, which the earlier `stat × 15.18` launch
mapping produced (~397 px at MK VI). Releasing Jump while rising multiplies the
remaining upward velocity by 0.35, producing the shorter arc.

## Grounded crouching

The clarified behavior requires ground contact before crouching can begin.
Accordingly, the controller checks Down twice:

1. before movement, to update a player already on the ground;
2. after `move_and_slide()`, to detect a landing that happened on this physics
   tick.

Holding Down during a fall therefore keeps the full standing collision shape in
the air, then applies the 16 × 24 crouching shape on the exact landing tick.
Expansion back to standing checks only solid-wall layer 1. One-way floors are
intentionally excluded because they are passable from below.

## Blast observations

The first two uploaded Blast files are byte-identical. The remaining unique
horizontal and vertical examples consistently show one attack as **two square
hitboxes**, not one elongated rectangle.

Measurements on the 2× recordings, converted to logical coordinates:

- component square: approximately 20 × 20 px;
- component center separation: approximately 32 px;
- perpendicular offset from the pair's center: 16 px;
- clear gap between 20 px components: approximately 12 px.

The horizontal pair is stacked vertically. The vertical pair is arranged
horizontally. The implementation computes a perpendicular vector to the chosen
cardinal aim direction and places one component at each ±16 px offset.

### Spawn placement

A clear pre-fire frame places the pair center approximately 32 logical pixels in
the aim direction from an anchor 32 pixels above the player's feet. The current
construction therefore uses:

- anchor: `(0, -32)` from the player foot origin;
- forward distance: 32 px;
- component size: 20 × 20 px;
- perpendicular offset: 16 px.

This gives the following component-center positions relative to the player's
foot origin:

```text
Right: ( 32, -48), ( 32, -16)
Left:  (-32, -16), (-32, -48)
Up:    (-16, -64), ( 16, -64)
Down:  ( 16,   0), (-16,   0)
```

The values are exported in `scripts/player.gd` for frame-match tuning.

### Lifetime and wall penetration

An isolated Blast remains visible for about **30 frames in a 60 fps recording**:

```text
30 / 60 = 0.500 seconds
```

The requested “500m” is therefore implemented as **500 milliseconds**. The pair
stays fixed in world space while the player moves away. It is added to the scene
root rather than parented to the moving player.

The reference hitboxes visibly overlap room geometry. The reconstructed Blast
areas scan only enemy-hurtbox layer 5. They do not scan solid layer 1 or one-way
layer 2, so walls cannot block, destroy, or displace the Blast.

### Blast input ordering

The clarified input behavior treats Shift as an arming modifier rather than a
fire button. Pressing Shift while an arrow is already held must not create a
Blast or apply recoil. A direction must be newly pressed while Shift is held (or
both must begin on the same physics tick).

Horizontal arrows remain movement inputs while Shift is held. If Left and Right
overlap, the newest press wins, allowing a player already running one way to
press the opposite arrow with Shift, reverse input, and fire that way in one
tick. A held direction only begins cooldown-based repeat fire after it has
started a valid Shift-then-arrow chord.

Down uses press-order disambiguation: a Down press begun under Shift is a Blast
input, while Down held before Shift remains crouch/drop input. This keeps Shift
alone side-effect free for both running and crouching.

### Grounded horizontal Blast lift — CONFIRMED at 11.00 logical px, UNCONDITIONAL

Every horizontal Blast fired on the ground lifts the caster in a shallow arc.
Originally fitted from a 433-frame clip at 22.05–22.29 screen px (11.03–11.15
logical) over 0.369–0.377 s, giving `blast_ground_horizontal_lift_speed = 126.0`.

**Re-measured and confirmed** against `clip_1,786,499,352,798.mp4` (2560 × 1440,
256 frames, 59.954 fps), which contains **six** grounded sideways casts:

| Arc | Cast frame | Still before the cast | x drift over those frames | Peak rise | Flight |
| --- | --- | --- | --- | --- | --- |
| 0 | 26 | 25 frames (417 ms) | 0.00 px | 22.01 video = **11.00** logical | 350 ms |
| 1 | 63 | 15 frames | 0.00 px | 22.01 = **11.00** | 350 ms |
| 2 | 100 | 15 frames | 0.00 px | 22.03 = **11.02** | 350 ms |
| 3 | 131 | 9 frames | 0.00 px | 22.02 = **11.01** | 350 ms |
| 4 | 163 | 10 frames | 0.00 px | 21.99 = **11.00** | 350 ms |
| 5 | 193 | 8 frames | 0.00 px | 22.01 = **11.00** | 350 ms |

Method: track the **green "80/80" HUD readout** pinned above the character — not
the large fixed one in the top-left corner, which is a static HUD element and
keys the same green. Select it as the ~41 × 17 px green connected component
nearest the previous frame's position. It is rigidly attached to the character,
it is the only moving pure green in frame (BGR ≈ 54, 238, 61), and neither the
cyan Blast nor the neutral-white aura can contaminate the key. The camera does
not pan — three background patches far from the action stay within 2.1/255 mean
absolute difference of frame 0 across the whole capture — so screen y is world y.

**There is no run requirement, and this is measured, not inferred.** The
readout's x is bit-for-bit constant for the 8 to 25 frames before every one of
the six casts, so the caster is standing dead still each time, and hops anyway.
An earlier build gated the hop on `absf(velocity.x)` sampled *before* the firing
arrow was processed. That is what made the lift intermittent in play: the gate
also fails on the tick after an arrow is released, while crouching
(`crouch_speed_multiplier` is 0), and while the grounded gun action pins
`velocity.x` to zero. `tools/blast_gate_trace.tscn` reproduces all of those
against the real controller; `tools/blast_trace.tscn` cannot, for the input
reason below. The gate is gone: `grounded_before_input` and a horizontal
direction are the whole condition.

**Do NOT re-derive this from the character's own silhouette.** The Blast pose
extends the legs downward by very nearly the amount the body rises, so the
lowest pixel sits on the floor row for the entire arc and the hop appears not to
happen. A pass that measured it that way concluded there was no lift and removed
it; that was wrong and cost a round trip.

The continuous ballistic fit at the controller's 660 px/s² gravity is
`sqrt(2 · 660 · 11.0)` = 120.5 logical px/s, but the controller integrates in
discrete steps, so the assigned value has to be fitted against its actual update
order:

1. process current horizontal input;
2. apply Blast recoil/lift;
3. apply one 60 Hz gravity step **only if `not is_on_floor()`**;
4. call `move_and_slide()`.

Step 3 is the one that matters and it is easy to get wrong. On the firing tick
`is_on_floor()` still reports the *previous* move, so it is true and **gravity is
skipped** — the first step uses the whole assigned speed. The apex is therefore
`(V + (V−11) + (V−22) + … + 5) / 60`, traced tick by tick in
`tools/blast_trace.tscn`:

| Assigned speed | Steps | Apex |
| --- | --- | --- |
| 126 px/s | 126, 115, … 5 → sum 786 | 13.10 px |
| **115 px/s** | 115, 104, … 5 → sum 660 | **11.00 px** |

The value was 126 for a long time, from a derivation that assumed gravity landed
on the firing tick. It does not, and the arc overshot the footage by 19 %.
`blast_ground_horizontal_lift_speed = 115.0` reproduces the measured 11.00 px
exactly, and `tools/items_verify.gd` replays the loop and asserts the apex rather
than the constant, so the next person to touch it gets caught.

Vertical Blasts retain their existing recoil — casting DOWN launches the caster
up, which is the bomb-jump — and a grounded horizontal shot does not consume the
airborne-Blast allowance.

### Synthetic input is one tick early — MEASURED, and it hid the gate for a pass

`tools/input_edge_probe.gd` times both injection methods against a node's
`_physics_process`:

| Injection | `is_action_pressed` | `is_action_just_pressed` |
| --- | --- | --- |
| `Input.action_press` | same tick | **next tick** |
| `Input.parse_input_event` | buffered — flushed **37 ticks** late headless | same tick as held |

A real keypress raises both on the same tick, so the controller samples the
*previous* tick's velocity while the arrow is newly held. `Input.action_press`
instead lets the arrow accelerate the character for one tick before the press
edge arrives, which is exactly enough to satisfy a run gate that a real keypress
would not. Any behavioural check that depends on state *before* an input edge has
to account for this; `tools/blast_gate_trace.tscn` does it by using cases whose
`velocity.x` is pinned to zero for the whole run-up.

### Horizontal Blast recoil — MEASURED at 64.26 logical px, 175 px/s

From the same six-arc track in `clip_1,786,499,352,798.mp4`, tracking the pinned
readout's **x**:

| Arc | Travel | Ticks of motion | Speed | Motion ends |
| --- | --- | --- | --- | --- |
| 0 | 64.47 logical px | 22 | 175.7 px/s | on the landing frame |
| 1 | 63.53 | 22 | 173.1 | on the landing frame |
| 2 | 64.00 | 22 | 174.4 | on the landing frame |
| 3 | 64.52 | 22 | 175.8 | on the landing frame |
| 4 | 64.49 | 22 | 175.7 | on the landing frame |
| 5 | 64.53 | 22 | 175.9 | on the landing frame |

Mean **64.26 ± 0.37 logical px** over **366.9 ms**, a mean of **175.1 ± 1.0
logical px/s**. The velocity is constant, not decaying: cumulative travel is
linear to within 2 px over the whole carry. 366.9 ms at 59.954 fps is 22 frames,
and 22 physics ticks at 60 Hz is 366.67 ms — the same 22 ticks the 115 px/s hop
is airborne for, which is why the horizontal motion stops on the exact frame the
caster lands, on all six casts.

`blast_horizontal_recoil_speed` was **300.0**, a fitted estimate carried for the
whole 462 ms lock: 138.6 px, more than twice the footage. It is now **175.0**,
which carries 175 × 22 / 60 = **64.17 px**, 0.09 px under the measured mean.

**The carry ends on landing, not on a timer.** If the 462 ms lock governed it,
the caster would slide another 5.7 ticks (≈16 logical px) past touchdown, and
that is plainly absent — x is constant to 0.03 px from the landing frame onward.
`_physics_process` therefore clears `_blast_control_lock_timer` on the landing
tick. Whether the original ends the carry by landing or by a ~367 ms timer is
**NOT distinguishable from this clip** — the two agree exactly for a cast from
flat ground, and differ only for a cast whose flight is longer or shorter, e.g.
one fired off a ledge. `blast_control_lock_time` keeps its authored 462 ms, which
still governs the pose, the attack block and velocity-based facing.

The vertical recoil (`blast_vertical_recoil_speed = 285.0`, the bomb-jump) is
**untouched and still a fitted estimate** — this clip contains no downward cast.

### The control lock — MEASURED at 28 ticks, and it takes the caster's run away

Source: `clip_1,786,807,191,785.mp4` (2560 × 1440, 634 frames), the Home hub, a
direction held straight through every cast. This is the clip the earlier six-cast
measurement could not supply: there the caster stood still between casts, so
nothing distinguished "the Blast suppresses movement" from "the player is not
pressing anything."

**Read this clip's frame times from the container, not from its average rate.**
It is variable frame rate and it stalls for 2.47 s two frames in, which drags the
average to 48.2 fps while the part that matters runs at 60.1. Dividing frame
counts by the average inflates every duration by 25 %, and a pass did exactly
that and set the control lock to 600 ms. See the trap list.

Tracking the cyan energy bar pinned above the character:

| Cast frame | Kind | x while cast | Held arrow | Ticks frozen | Duration |
| --- | --- | --- | --- | --- | --- |
| 49 | up, grounded | 726 | right | 28 | 470.2 ms |
| 97 | up, grounded | 816 | right | 28 | 469.2 ms |
| 425 | down, airborne | 774 | right | 28 | 458.9 ms |
| 584 | down, airborne | 832 | left | 28 | 458.5 ms |

A fifth cast on frame 1 is unusable — the stall falls inside its freeze.

**The freeze is the authored 462 ms.** 28 ticks every time, mean 464 ms, and a
0.462 s timer counted down at 60 Hz takes exactly 28 ticks to reach zero. That is
the duration of the BombJump clips (`soldier` 19–22) the action already used, so
`blast_control_lock_time` is unchanged at **0.462**. The pose is now *held* to the
action explicitly rather than to its own clip length, so the two cannot drift.

**A vertical cast zeroes `velocity.x`.** All four casts are up or down, so no
horizontal recoil is involved, and in every one the caster's x stops dead on the
cast tick despite an arrow being held before, during and after. The build
preserved the pre-cast velocity through the lock — `_apply_horizontal_motion`
returns early and left `velocity.x` alone — so a Blast cast mid-run flew the
caster sideways through his own burst. The cast now assigns `velocity.x`
outright: the recoil for a sideways cast, a flat zero for an up or down one.

**Landing does not end the lock, only the carry.** Casts 425 and 584 are fired
airborne over open floor and stay airborne for the whole freeze, so the landing
rule cannot be what releases them. `_physics_process` now zeroes `velocity.x` on
the landing tick — which is what the six-arc track above measures, x constant to
0.03 px from touchdown — and leaves the timer running. For a grounded sideways
cast that reads as 22 ticks of carry then 6 of standing still: the same 28.

**The POSE ends at the landing; the lock does not.** These are separate things
and the build conflated them. Demonstrated in `20260815-1653-40.2587668.mp4`, a
30 fps capture of the build: an airborne up-cast touches down on frame 13 and the
caster holds the tucked airborne cast pose through frame 20 — seven frames,
233 ms — before standing up on frame 21, which is simply where the 462 ms action
expired. He should be standing on frame 14. `ShellAnimator.end_action()` drops the
pose on the landing tick; the timer keeps running, so movement stays locked for
whatever is left of the 462 ms while the caster stands there.

`tools/blast_lock_trace.tscn` drives all six shapes through the real controller
and reports lock, carry, freeze, the landing tick and the tick the pose lets go.
Its case F is that capture: cast up airborne, land 11 ticks in, pose gone on tick
11, movement back on tick 29. With the pose left to run the whole action, cases D
and F report the pose ending on tick 29 instead and the trace fails them.

### Shift + Down + Space — the jump survives the cast

Source: `clip_1,786,813,032,202.mp4` (2560 × 1440 at 60.068 fps), three
consecutive presses of the bomb-jump chord from a standstill, x constant
throughout. Tracking the pinned cyan energy bar:

| Jump | Fitted gravity | Launch speed | Apex |
| --- | --- | --- | --- |
| 1 | 654.6 logical px/s² | 312.3 logical px/s | 74.00 logical px |
| 2 | 652.1 | 303.2 | 74.50 |
| 3 | 655.1 | 304.0 | 70.50 |

One clean parabola each, rms 1.7–2.0 px over 55–57 samples. Scanning a velocity
step across the first 14 frames of every arc never improves the fit; the best
step lands 2 frames in and is +21.9 px/s on jump 1, which is the caster's decayed
303 being taken up to the recoil's 288.6. That is the ASSIGN rule already in
`_apply_blast_recoil`, firing a couple of ticks after the jump, and the
arithmetic closes: 10.45 px climbed before the cast plus 63.6 px after it is
74.05 against a measured 74.00.

**What was wrong.** `grounded_at_start` is sampled at the top of the tick, before
the jump. A cast fired on the jump tick read that stale value, judged itself
grounded, and so did NOT spend the air Blast — leaving a held chord free to spend
it 600 ms later in mid-flight and relaunch the caster.
`tools/bomb_jump_probe.tscn` reported **114.71 px** against this project's own
plain jump of 87.34 and the reference's 74. `_try_buffered_jump()` now reports
whether it launched, and the rest of the tick treats the caster as airborne.

With that, the reference's own key order — jump first, chord a couple of ticks
later — reproduces at **70.16 px**, against the 72–73 this project's constants
predict for the same rule. A press that lands the jump and the cast on ONE tick
gives 63.96 instead, because the cast assigns its recoil before the caster has
climbed anything; the footage cannot adjudicate that knife edge, since a human
never lands two keys inside one 16.7 ms tick. It is recorded, not corrected.

### The downward cast — the bomb jump, now measured

The same clip contains the first downward casts in any reference footage, which
`blast_vertical_recoil_speed = 285.0` had been waiting on. Fitting each arc after
the cast with free gravity:

| Cast frame | Samples | rms | Fitted gravity | Vertical speed at the cast |
| --- | --- | --- | --- | --- |
| 425 | 30 | 1.37 px | 650.5 logical px/s² | 286.0 logical px/s up |
| 498 | 47 | 1.21 px | 648.1 | 284.2 |
| 584 | 41 | 1.38 px | 656.3 | 295.6 |

Two things fall out. The gravity column lands on the project's **660** three
times over, which confirms this clip's scale as **2.0 video px per logical px** —
and the player's own jump in `clip_1,786,807,614,723.mp4` independently gives
1.9888 (60 samples, rms 1.80 px). Nothing about the Home hub's camera is unusual;
the earlier "scale does not reconcile" note was the VFR average-fps error again.

And the cast **assigns** the caster's vertical speed rather than adding to it:
those three casts were made from three different rising velocities and all left
at the same value. Mean **288.6 ± 5.0 logical px/s**, with the build's fitted
285.0 inside it. The constant is unchanged; it is no longer a bare estimate.

### What the caster was doing between casts — NOT running

Worth recording because it is easy to assume otherwise: in this clip the caster
is **stationary between every cast**. The readout's x is bit-for-bit constant,
and the character sprite holds a single static standing frame — pixel-identical
across the whole gap, with no run cycle and only the aura ring animating. The
casts are 500–617 ms apart, i.e. paced by the 600 ms Blast cooldown. Motion
happens only during the six 22-tick carries.

That matters for the arithmetic: no held arrow contributes to the 64.26 px, and
none continues the motion after landing. If a direction *was* held throughout,
then the original suppresses movement for the whole sequence, because 150 ms of
free time between the end of one 462 ms lock and the next cast would otherwise
have carried the caster ~21 px, and it carries zero.

### Forceful Blast and Fireform — the Speed-carrying Specials

**Updated 2026-09-24:** The older video estimates below are archival. Live
SBPE captures supersede their throw, side vector, emit geometry, hitbox and
Trisected guesses. See [BLAST_CAPTURE.md](BLAST_CAPTURE.md) for the captured
values and the Godot implementation fit.

Two captures, and they agree with each other:

- **`Base Profile 2026.08.23 - 17.56.43.02.mp4`** — 1920 x 1080, 281 frames,
  60 fps, **debug hitboxes on**. Two upward casts of a four-component Forceful
  Blast, arrow HELD, so the damage boxes are visible but the repeats overlap.
- **`Screen Recording 2026-08-27 at 7.36.21 PM.mov`** — 3420 x 1900 Retina,
  310 frames, 60 fps, no debug overlay. Two single-tap **downward** casts of a
  five-component Forceful Blast. This is the one that settles the art, the
  layout and the throw.

#### The scale, measured twice

The hitbox capture draws Wildfire's 16 x 36 box at 23 x 49 capture px, i.e.
**≈1.31–1.38 capture px per logical px** depending on how much of the 1–2 px
outline is counted.

The clean capture gives it independently and better. The caster's whole flight
after a downward cast is a free-fall parabola; fitting `y(t)` over 68 frames
(rms 4.2 px) gives **1722.6 and 1771.4 capture px/s²** on the two casts. Against
the decompiled `gravityAccel_` of **656.1279 logical px/s²** that is **2.63 and
2.70 capture px per logical px**, i.e. **2.66 ± 0.04** — and at 2x Retina, 1.33
points per logical px, which is the hitbox capture's own figure. Every number
below uses 2.66.

#### The throw — "how far the blast throws you"

The same two fits give the launch directly, and it is scale-independent because
it divides by the fit's own acceleration:

```text
cast 1   v0 = -950.9 capture px/s   a = 1722.6   ->  362.2 logical px/s
cast 2   v0 = -977.1 capture px/s   a = 1771.4   ->  361.9 logical px/s
```

**362 logical px/s, and a 100 logical px apex**, against the starter Blast's
measured 288.6 ± 5.0 and 63.5. This is the "stronger displacement" the public
sources attribute to the family, with a number on it at last.
`ItemData.blast_recoil_speed` carries it and `tools/blast_throw_probe.tscn`
drives the real controller through it: the starter Blast lands at 64.32 and the
exotics at 102.93, the same ~4% over the continuous figure that the controller's
tick integration has always produced.

Horizontal recoil is NOT measured for these items — both captures are vertical
casts — and stays on the controller's 175.

#### The boxes travel

Eight box tracks in the hitbox capture climb away from the caster at a constant
rate; every track holds its x to the pixel, so the motion is straight along the
cast with no fan:

```text
cast 1, x1270:  534 -> 470 capture px over 483 ms  = 132.5 px/s
cast 1, x1335:  550 -> 498 capture px over 433 ms  = 131.6 px/s
cast 2, x1266:  517 -> 456 capture px over 467 ms  = 130.6 px/s
cast 2, x1301:  569 -> 481 capture px over 667 ms  = 132.0 px/s
```

131.6–132.5 / 1.3125 = **99–101 logical px/s**. The item's **Speed 50** through
this project's standing `speed * 1000 / 256 * ATLAS_TO_LOGICAL` is **97.66** —
inside 3%. So the Blast reads its travel from the same projectile-speed field
every other weapon uses, and the starter Blast's stationary boxes are simply what
a missing Speed row means.

#### The layout is a ROW, not a scatter

The clean capture's five bursts sit at **-40, -12, 0, +15, +36 logical** across
the cast: an even **19–20 px row** with about **±7** of play on each component.
Their depth runs **22..55 logical** ahead of the cast origin, centred on the
starter Blast's own measured 32, i.e. **32 ± 16**.

The hitbox capture agrees. A 20 px row for four components predicts boxes at
-30 / -10 / +10 / +30 logical; its tracked lanes sit within about 7 of exactly
that, and its repeats never land on the same offsets twice — which is the jitter.

`BlastCluster._build_row_centers()` implements exactly that. An earlier pass read
the same envelope as a uniform scatter over ±40 — the same total width with the
row thrown away — and it looked like scattered debris rather than a wall.

#### Blend mode: ALPHA, not additive

`BpbContent`'s blanket "the shipped FX art is authored additively" is an
inference; the format records no blend mode. For `fblastx` and `ffblastx` it is
**wrong**, and the clean capture proves it: five bursts overlap heavily and the
overlap stays cyan, with the art's own dark blue and purple detail still legible
through it. Rendering the same five components additively at the capture's own
scale blows the middle to flat white. `tools/blast_video_match.tscn` renders both
ways for the comparison; the alpha render is a frame-for-frame match at 0, 66,
132 and 198 ms and the additive one is not.

`blastx` keeps `additive` — no capture of the starter Blast settles it, and
carrying this across on this evidence would be the same mistake in reverse.

#### Box size

An isolated, unoccluded damage box in the hitbox capture measures **35 capture px
square**, 33 inside its 1 px outline: **25 logical**, against the starter Blast's
measured 20. Partly occluded boxes read 31 and 37, which is the spread to expect
from a compressed capture rather than a real range. At the 20 px row pitch, 25 px
boxes overlap slightly and leave no gap — which is what makes the burst a wall.

#### The modifiers, and the two forms

The wiki's Special rows (`ee.wrya.net/wiki/starbreak:wildfire_equipment`) give
every rolling Blast the same four and no others: `+1 Blasts, 2 Max (5 Total)`,
`+1 Air Blast`, `+100% Armor Pierce`, `Trisected`. So there is **no Damage
modifier on any Blast**, **Armor Pierce is one roll worth +100%**, and **Air
Blast is a modifier rather than a stock row** — the stat cell carries only
Damage / Speed / Lifetime / Blasts. The starter Blast's modifier cell is empty.

That decodes the two rolls the user recorded, in which the leading number is the
BLAST COUNT: "**4 AP Tri Air Blast**" is Blasts 4 + Armor Pierce + Trisected +
Air Blast, and "**5 Tri Air Blast**" is Blasts 5 + Trisected + Air Blast. They
are the only two configurations the build will create — `ItemData.forms`, reached
as `/give forceful 1` and `/give fireform 2`.

#### Still not separable from these captures

The hitbox capture's casts were made with the arrow HELD, so one cast's boxes
cannot be told from the repeats that follow: activity runs ≈700 ms per cast
rather than 500, and 8–9 boxes are alive at peak against four per cast. The build
emits `blasts` components per cast and lets the existing repeat-while-held rule
produce the overlap. A debug-hitbox capture of a **single tapped cast** would
confirm the count and the repeat cadence directly.

## Frag — the Second slot

Source: `clip_1,786,577,861,607.mp4` (2560 x 1440, 648 frames, 59.95 fps), a
**debug capture that draws the live hitboxes**, demonstrating the three throws in
order — Up held, no arrow, Down held. Plus `clip_1,786,577,994,101.mp4` for
throws made while moving and airborne, and a SELECTED tooltip capture for the
item row. Video is 2x logical throughout: the player's own box measures exactly
32 x 72 video px, i.e. the known 16 x 36 logical, with no border inflation.

### Launch — one speed, three angles

| Throw | vx | vy0 | speed | angle | travel over the fuse |
| --- | --- | --- | --- | --- | --- |
| UP (up arrow) | 78.08 | −294.03 | 304.2 | 75.13° | 156.0 px |
| NEUTRAL (no arrow) | 214.65 | −219.07 | 306.7 | 45.58° | 425.0 px |
| DOWN (down arrow) | 304.52 | −1.29 | 304.5 | 0.24° | 609.0 px |

All in logical px/s, fitted over the pre-bounce arc with gravity pinned to the
project's 660 (the free fits give 652 and 656 on the two throws with enough
rising samples; the DOWN throw has no rising phase to fit). **305 px/s at 75 /
45 / 0 degrees reproduces every column to within 1.6 %.**

#### There are FOUR throws, not three

Down held **alone, planted on the ground**, is the flat throw the debug capture
measures: 305 px/s at 0 degrees, released 19.5 px up the body, 609 px over the
fuse. Down held **with a horizontal arrow, or in mid-air**, is a different throw.
That is why two reference clips looked like they contradicted each other for a
whole pass, and it is USER-REPORTED from play rather than read off a clip.

`Player._get_second_throw_mode()` returns THROW_UP / THROW_NEUTRAL / THROW_DOWN /
THROW_DOWN_MOVING, and `tools/frag_trace.tscn` drives all four through the real
controller.

#### The moving DOWN throw

`clip_1,786,807,614,723.mp4` shows this one plainly, from the Home mezzanine,
with 387 ms of uninterrupted free flight below the platform - 21 tracked
samples. It leaves **26.5 to 29.4 degrees BELOW horizontal**
(the spread is release-frame ambiguity; the grenade is first visible on frame 50
and the fit is run back to it), from the thrower's **feet**, not from 19.5 px up
his body. `second_throw_angle_down_deg` is **-28.0** and
`second_spawn_offset_down` is **(18.25, -3.0)**.

That angle is what the reconstruction was visibly missing: a flat throw released
above the surface skims along at ankle height and only sinks through the platform
a quarter-second later, while the real one is under it two frames after release.

The forward offset **cross-validates** the debug capture: the newer clip puts it
at 17.45 px against the older 18.25, a 4 % match. The `-3.0` is a pin, not a
measurement - the fits put the release 2.8 to 10 px BELOW the feet depending on
which gravity branch is taken, and anything below the feet line would spawn the
6 x 6 box inside the terrain on ordinary solid ground. 3 px up rests it exactly
on the surface.

**The two clips read different horizontal speeds** - 304.5 px/s from the debug
capture's 609 px of travel over the fuse, 255 px/s from the newer clip's own long
baseline - and now that they are known to be two DIFFERENT throws that is
expected rather than contradictory. `second_throw_speed` stays at the one
measured **305** for all four, which keeps the one-speed rule the debug capture
established; only the direction and the release point change. Held at 305, the
moving down throw's vx comes out 269.3 against the newer clip's 255, and its
travel 538.6 px.

`frag_trace` returns 157.96 / 431.38 / 610.01 / 538.61 px of travel for the four.

The horizontal component is constant for the whole flight — the whole-flight mean
matches the pre-bounce fit to within 0.5 px/s on all three throws — so it does
not decay, and bounces do not touch it.

### The thrower's motion is NOT added

MEASURED three ways. A throw made **airborne with zero horizontal speed** gives
the grenade vx 216.2 px/s; one made **while running right** gives 211.2; standing
gives 214.65. Same launch velocity regardless. The vertical is the same story:
the airborne throw at clip B frame 47 was made while the thrower was *rising* at
73 px/s, and the grenade's vertical fit shows no sign of it.

Related, and also measured: a **grounded** throw roots the thrower for the
action — the pinned readout freezes on the throw frame at clip B f333 and holds —
while an **airborne** throw keeps full air control, the thrower travelling right
through the throw at f122. That is the same split `GunAction::allowAirMovement()`
already gives the Shotgun.

### Release point

Taken on the frame the HUD charge readout steps down, which is also the frame the
grenade's box first appears, and the action's authored emit point 0 (t = 0):

| Throw | release, from the feet origin |
| --- | --- |
| UP and NEUTRAL | (+23.25, −10.50) |
| DOWN | (+18.25, −19.50) |

The DOWN release is 5 px closer to the body and 9 px higher, which is the
different pose. Note these are close to, but not equal to, the `bthrower` states'
own authored emit points — state 64 carries (22.0, −7.5) and state 62 (19.5,
−22.5). The measured values are used because they are direct.

**One-tick ambiguity, stated rather than hidden.** A parabola with fixed gravity
is unchanged by a time shift, so the trajectory alone cannot say whether the
first drawn frame is the spawn tick or one tick after it. That is worth ±5 px/s
on the launch speed and ±4.9 px on the apex; 305 sits in the middle of the two
readings.

### Bounce

Vertical restitution **0.5**, horizontal untouched. From the UP throw's
rest-relative bounce apexes — 18.8, 4.8, 1.8, 0.8 logical px — and apex scaling
with v²: sqrt(18.8/72.75) = 0.508 for the first bounce off the full arc, then
sqrt(4.8/18.8) = 0.505. The DOWN throw's first bounce independently gives 0.49.
The later ratios (0.61, 0.67) are apexes of 1.8 and 0.8 px, i.e. 3 and 1.6 video
px, and are quantization noise.

A grenade at rest keeps rolling at its full horizontal speed — the NEUTRAL throw
lands on a one-way platform and rolls along it — so the unspent part of a blocked
step has to be carried along the surface. Not doing that silently ate the roll
and cut the travel by a third.

The wall case is **INFERRED**: none of the three throws strikes a wall squarely.
It reuses the same restitution.

### The tumble stops on the last bounce; the slide does not

MEASURED on the UP throw's tail: the grenade's sprite is visibly tilted mid-air
on frames 186 and 192, and from frame **194 through to the detonation on 216** it
is **pixel-identical upright** — 22 frames with no rotation at all — while its
box keeps advancing 2.6 video px every frame the whole time. So on settling it
locks onto the clip's upright first frame and holds it, and it keeps sliding at
its full horizontal speed.

`fx/frag` therefore must not simply loop forever: it loops while the grenade is
live and stops, seeked to t=0, the moment a bounce is damped below the rest
threshold. Rolling off a ledge starts it again.

### Fuse, explosion and charges

| Quantity | Value | Evidence |
| --- | --- | --- |
| Fuse | **2.000 s** | 120–121 frames on all three throws: 2021, 2000, 2013 ms |
| Explosion damage box | **21 x 21 logical** | 42 x 42 video px, solid, on all three |
| Damage window | **300 ms** | box present for 18, 19, 19 video frames |
| Grenade hitbox | **6 x 6 logical** | 12 x 12 video px on every frame of every flight |
| Damage | **40 – 80** | the SELECTED tooltip |
| Charges | **4** | the HUD readout starts at 4/4 and steps down one per throw |

That readout is the existing **energy** stat — the "4/4" under the health number,
whose pool is already `charges + the ammo boost`. It is not a separate counter,
and tracking one separately is why the number never moved on screen.

**USER-REQUIRED: Home and Eschaton do not consume Second ammo.** A Frag thrown in
either spends nothing and the readout stays full, which is what the reference
Home footage shows. This was Home-only while Home was the only built area;
Eschaton was added to it at the user's request, so every map in the build is now
free. `Room.FREE_SECOND_AMMO_MAPS` drives it -- a list rather than an
unconditional rule, so the first real combat area can be left off it.

The explosion box is centred on the grenade at the instant it detonates, and the
grenade rests with its box bottom on the floor (centre 3.75 px above it, i.e.
half of 6, plus the collision margin).

**Throw cooldown is an UPPER BOUND, not a measurement.** The shortest gap between
two throws across both captures is 75 frames (1250 ms), and nothing in either
shows the player trying to throw faster. The real trigger delay is at most that.

**Charge recharge is UNVERIFIED.** Neither capture shows a refill: one ends 1.8 s
after reaching 0/4 without one, the other runs 2.9 s at 1/4. Any recharge is
longer than that, or is not time-based. Nothing is implemented for it rather than
inventing a rate.

### Art

| Key | Clip | Shape |
| --- | --- | --- |
| `fx/frag` | `frag` state 0 | 264 ms, 4 frames, sprite 3827 throughout — the spin. Loops: a flight lasts the whole 2 s fuse, 7.5x the clip |
| `fx/frag/explode` | `fragx` state 0 | 528 ms, 8 frames, additive, up to 143 x 140 atlas px = 71.6 x 70.2 logical |
| throw action | `soldier` states 12–18, the unnamed param-32 family | 264 ms, emit point 0 at 132 ms |
| `icon/frag`, `ground/frag` | `loot-frag` state 0 | one 22 x 22 atlas px frame |

### The throw action is the param-32 family, NOT `bthrower`

MEASURED by differencing the character against an idle reference across the
capture: the throw pose **starts on frame 87** and **ends on frame 103** — 16
frames = **267 ms** — and the grenade is **released on frame 95**, 8 frames =
**133 ms** in. Both land on the unnamed param-32 family's authored numbers, 264
ms with point 0 at 132 ms, which the registry already exposes as
`wildfire/fire/generic/*`.

`bthrower` (states 62–68) is the **Bomb Thrower weapon's** family: `loot-bthrower`
exists as an item, and it sits in the same list of Main-weapon families as
`repeater` / `krepeater` / `srepeater` / `stonebow` / `arblast`. Its 396 ms
six-frame clip carries that weapon's own baked magenta projectile streak. Routing
the Frag through it put that streak on screen at every throw and released the
grenade 132 ms early, skipping the wind-up in which the character visibly holds
the grenade (frames 87–94 of the capture). It stays registered, for the Bomb
Thrower itself.

### Icons are drawn at their authored LOGICAL size

MEASURED off the reference HUD strip (`clip_1,786,499,352,798.mp4`, 2560 x 1440 =
2x logical) at 10x zoom: the Frag's strip icon spans **22 x 22 video px**, i.e.
its authored **11 x 11 logical** — `loot-frag` is 22 x 22 atlas.

`BpbContent.draw_icon()` fits the art into its slot but capped the scale at
**1.0**, which treats atlas pixels as logical pixels. Every icon whose art is
smaller than its slot was therefore drawn at **double size**; the Frag, at
exactly 1.0, came out 22 x 22 logical. The cap is `atlas_scale()` now, so icons
draw at authored logical size and shrink only when they would overflow.

| clip | authored logical | was drawn | now |
| --- | --- | --- | --- |
| `loot-frag` | 11 x 11 | 22 x 22 | 11 x 11 |
| `loot-ifrag` | 9.5 x 11.5 | 19 x 23 | 9.5 x 11.5 |
| `loot-blast` | 9 x 19.5 | 12 x 26 | 9 x 19.5 |
| `loot-shotgun` | 22.6 x 22.6 | 26 x 26 | 22.6 x 22.6 |
| `loot-bthrower` | 32.2 x 32.2 | 26 x 26 (shrunk to fit) | 26 x 26 |

Measuring an icon off the strip needs a per-icon window: every slot has a
"MAIN / SECOND / ..." label above it and a "[D] / [S] / ..." key hint below, and a
band that catches either reports the label's width instead of the icon's.

**Both Frag clips carry `flags = 1` on their only state, so both MUST be pinned
by index.** A name+flags lookup silently finds nothing — the exact trap that kept
the shell aura from drawing for three passes. `fx/frag/explode` had been
registered without an index since before the Frag had any behaviour, so it had
never once resolved.

The explosion art is far larger than its 21 x 21 damage box, exactly as `blastx`
overruns the Blast's 20 x 20 components. The box stays authoritative.

`bthrower` is the same seven-pose flag layout as `arblast` and `stonebow` — flags
−1, 12, 23, 4, 15, 7, 29 in index order — so it maps onto the existing
`_weapon_key` split with no new machinery. The action carries a baked release
flourish on the body; it is drawn unmodified, the same rule the Shotgun's baked
muzzle flash settled. CHECKED against the un-instrumented capture: exactly one
grenade is visible at the release and it outlives the 396 ms action, so the
projectile and the baked art are not the same object and neither is a duplicate.

### Chest indicators — the grid was at half pitch

RE-MEASURED off the exported templates (`tools/home_art_export.tscn`, now
`--art-set=`-parameterised). `home.stasho` carries the unlit slots as dark teal
dashes; keying them gives, in logical px from the chest origin:

| | column 0 | column 1 | column 2 |
| --- | --- | --- | --- |
| row 0 | (−12.51, −16.46) | (−0.25, −15.50) | (+12.01, −16.46) |
| row 1 | (−12.53, −10.49) | (−0.25, −9.50) | (+12.01, −10.46) |

A pitch of **12.26 across and 5.98 down**. The build had 6.25 and 2.15 — half the
column pitch and about a third of the row pitch — which stacked all nine marks
into a short bar near the bottom of the chest face. That is the "light is off
centre". The column error is an atlas-to-logical halving applied twice; the row
error came from reading the band's total height as its pitch.

Each glyph also sits off its own clip origin — `home.stashitem0/1/2` have their
dash at (−0.97, −3.44), (−0.25, −2.90) and (+0.47, −3.44) logical — so the
sprite goes at slot minus glyph. What is left is a regular grid:
`MARK_ORIGIN = (0.0, −6.85)`, `MARK_SPACING = (11.54, 5.98)`.

The three mark clips are three different glyph SHAPES, not three colours: the
outer columns are slanted and the middle one is flat, which is exactly the
pattern on `home.stashitema`. Cycling them by column was already right.

**The third row is INFERRED.** `home.stasho` only draws six unlit dashes; the
bottom row's y continues the 5.98 pitch.

### The Character screen's art — also orphan sprites

Same lesson as the starfield, and the reason a whole pass of hand-drawn
primitives was wasted: the Character screen's pieces are sprites in the `ui`
atlas that **no animation references**. `tools/set_names.tscn` lists the set's 17
clip names and none of them is the screen. `tools/sprite_export.tscn` cuts every
sprite rect out of a set's pages and flags the orphans — **105 of the ui set's
145 sprites are orphans** — and the screen is all in there.

**The cells come in eight hue pairs, one hue per stat.** MEASURED mean RGB off
the exported cuts:

| Stat | Cell | RGB | Mirror | RGB |
| --- | --- | --- | --- | --- |
| MAX HP | 59 | 1, 209, 123 | 88 | 1, 185, 101 |
| AMMO | 77 | 252, 97, 58 | 101 | 245, 78, 36 |
| DAMAGE | 71 | 254, 75, 164 | 89 | 253, 52, 152 |
| ARMOR | 76 | 3, 193, 204 | 98 | 1, 170, 180 |
| SPEED | 42 | 53, 159, 251 | 83 | 31, 144, 242 |
| JUMP | 57 | 105, 133, 254 | 87 | 85, 116, 254 |
| CRIT % | 75 | 177, 97, 255 | 96 | 167, 76, 255 |
| CRIT X | 72 | 252, 60, 252 | 95 | 247, 37, 247 |

Those eight hues are exactly the eight the reference screenshot shows per row.
The two members of a pair are the same hue 10–15 luminance apart and **mirrored**
— one leans left, one leans right. They are a SHAPE variant, not a filled/empty
pair: drawing the dark one for empty slots makes filled and empty nearly
indistinguishable, which the reference plainly is not. An unfilled slot is the
stat's own cell dropped towards black, and the atlas carries no neutral grey cell
to do it any other way. **INFERRED**, on those grounds.

Icons are 17 x 17 white silhouettes tinted to the row's hue: **27** heart,
**45** bullets, **48** dart, **36** shield, **50** speed wedge, **18** arrow
(drawn a quarter turn anticlockwise so it points up), **29** and **33** crit
slashes.

The panel itself is drawn rather than sprited. The atlas's window frames (31, 99,
116) are the UC shop's irregular shapes and their rim cuts through the rows when
stretched to an arbitrary rectangle; the reference's Character panel is a flat
dark translucent plate with a thin rim.

`StatBars` owns all of this so the Character screen (C) and the stat editor (F1)
cannot drift apart, and `tools/stat_shot.tscn` screenshots both with the boosts
set to the reference's own counts — 11 / 1 / 8 / 6 / 18 / 8 / 9 / 3, which read
out as 102 / 5 / 16 / 6 / 40 / 30 / 2.25 / 2.0.

### The Blast burst was anchored to the wrong instant

`_spawn_blast` ran on a 66 ms timer and read `global_position` when it fired. The
recoil lands on the CAST tick, so by then the caster has already travelled —
18 logical px upward for a downward cast — and the cluster was anchored to where
he had got to instead of where he cast. `tools/blast_shape_probe.tscn` measured
the cluster centre at **49.95 px above the feet** for a grounded downward cast,
against the character's own art top of 39: the burst was starting above his head.
USER-REPORTED as exactly that. The position is captured on the cast tick now, and
the probe reads a flat −32.00 — the anchor height — for every cast, and confirms
the cluster never moves afterwards.

That probe exists because every earlier Blast tool reported the CONTROLLER's
numbers, and all of them kept passing while the thing on screen was still wrong.
It measures what is drawn instead.

### The starfield backdrop — FOUND, and it is not a clip

It is in the `home` set's own atlas and it is **sprite index 0** — page 0, atlas
rect (8, 8, 1024, 640), draw offset (−512, −480) — and **no animation in the set
references it**. That is why 54 clip names, an export of every one of them, and a
sweep of the `lobby` set all failed to turn it up: it was never going to appear
in a list of animations. `tools/set_names.tscn` lists a set's clips;
`tools/home_art_export.tscn --art-set=` exports them; neither would have found
this. Reading `BpbDocument.sprites` and asking which entries no animation
touches is what did — 68 of the home set's 242 sprites are orphans like this.

MEASURED off `home.m0.0.png`: the block is fully opaque from (8, 8) to
(1033, 649), and it **tiles**. Its left column against its right differs by a mean
of 2.17 / 255 and its top against its bottom by 1.57, where two neighbouring
interior columns differ by 1.2 — the wrap seam is no worse than an ordinary
neighbour, which is what a seamless tile looks like. 1024 × 640 atlas is
512 × 320 logical, so the 1280 × 720 canvas takes 3 × 3 of them.

`Room._draw_starfield()` tiles it behind everything and keeps the old flat black
as the fallback when the texture folder is absent.

**The tile SCALE is INFERRED**, not measured: it is drawn at the project's usual
`atlas_scale()`, one atlas pixel to half a logical pixel, because that is what
every other piece of art uses. Nothing in the footage pins it, and a 2× draw
would cover the canvas with a single tile and no visible repeat.

**Why this was missed for so long.** Every reference CAPTURE in this project shows
pure black outside the rooms — which is exactly what `DECOR_BACKGROUND` was
measured from, and it is recorded as MEASURED above. The user's own screenshots
of the live game show the starfield. Different client build or video setting; the
live game wins.

## Home hub art

The `home` .bpb set holds 54 clips and covers the whole hub: `living` (the main
room interior), `workroom2` (the storage room), `alcove`, `hallway`, the stairs,
`exit`, `teleplat`, the `charslot` pods with their `slot-<shell>` figures, the
`bd*` bestiary screens, the `stash*` fixtures and five shell dispensers.

**Placement is measured, not eyeballed.** `tools/home_art_export.tscn` renders
every clip to a template at atlas scale; each template is then located in a
reference Home capture by normalised template matching. The reference is
2560 x 1440 for a 1280 x 720 canvas, so a matched video pixel halves straight
into a logical one. Structural pieces matched at 0.91-0.99.

The repeated fixtures are **not** placed from their individual matches. Those
matches landed exactly on the collision grid `scripts/room.gd` already carries --
row bottoms at y 296 / 407 / 487 / 568 and column centres at x 960 / 1040 / 1120
/ 1200, i.e. the bottom edge and centre of each `INTERACTABLE_RECTS` cell -- so
they are generated from that grid, which keeps art and collision from drifting.

Anchoring: each clip's stored position is its OWN origin, and the art extends
from there per its authored bounds. Most pieces are anchored at the bottom, which
is why they sit on a floor line.

MEASURED off the reference: everything outside the rooms is **pure black**, and
the structural frame around each room is **#8FA98D**. Platforms and interactables
are painted into the room art, not drawn as flat bars, so with decor on only the
frames are drawn over it. `Room.force_flat_geometry` brings the old flat
placeholder view back for checking collision rectangles.

**Z runs 1..4, not below zero.** The decor sprites are children of the Room,
whose own `_draw()` paints the full-canvas background at z 0, so anything
negative hides behind it. 1..4 sits above that and below the Blast cluster (5),
the grenade (8) and the player (10).

Known gap: the main room's round window renders black. Its backdrop layer is not
in the `home` set and has not been identified.

### Spawn pad caps and the chandelier (2026-11-21)

Reference: the retail Home CreateWorld, `~/Downloads/starbreak-singleplayer/maps/home/createworld.hex`
(the same packet framing as the known-real `real_hulkboss` capture). Units: mp / 512 =
logical px; retail logical + (352, 152) = this Home's coordinates (checked on
`teleplat`, `exit` and the `stasho` row).

- **Pad.** Objects 21-23: `home.teleplatedge` 408..416, `home.teleplat` 416..480,
  `home.teleplatedge` 480..488, all y 312..320. The edges are shapetype 1 and 2,
  and both carry an explicit `facing 0`. `home_decor.gd` had only the left cap.
  Its right cap is now at (836, 472), **mirrored** (sent as facing 180), as the
  falling slope its shapetype 2 describes. USER-DIRECTED 2026-11-21: "I think it
  needs to be mirrored". Unmirrored, it left a notch at the pad's end.
  - Open question: by `WorldObject::facingLeft`, the record's explicit facing 0
    should beat shapetype 2's mirror. Generated maps' shapetype-2 slopes
    (`ice.tslope`, `city.sbarricade`) leave facing unset and are mirrored.
  - This is INFERRED from the decompiled rule, not seen in a retail frame.
  - A retail Home frame would settle it.
- **Chandelier fan: correction.** The two clips are the fan's two blades about
  ONE axis. The placement below first put each clip's first frame on the scatter
  point. That set their origins 128.5 px apart and broke the animation
  (USER-REPORTED 2026-11-21).
  - `fanfront` sweeps x +62..192 to −191..−61 atlas px over its 45 frames.
  - `fanback` mirrors it every frame (−192..−62 to 61..191), and the two cross
    at the origin on frames 24-25.
  - Both now share one origin at the fan's centre: retail (67.5, 268.5), here
    (419.5, 420.5), and stay in phase.
  - INFERRED from the clips' geometry. `world_decor.gd`'s `WorldVisuals.bounds`
    centres an animated scatter graphic on its first frame. Whole-clip bounds
    would put these two origins 2 logical px apart, matching the designers'
    0.325/0.326. So the client may centre on the whole clip instead (not
    verified).
- **Chandelier.** `home.fanfront` and `home.fanback` are the two blades of one
  spinning fan (see the correction above). Retail does not send them as objects: the client draws them from the
  `home` decoration's scatter, with zero-width bounds (0.325/0.326, 0.64), mingq 0
  and parallax 100. Running `WorldView::addScatter` (`world_decor.gd`) on the
  retail record gives these clip origins: fanfront (3, 268) z 1, fanback
  (131.5, 269) z 100 (behind the room art at 80), and `home.sparkley` (442, 304.5)
  z 1, the sparkles over the pad. In this Home's coordinates that is (355, 420),
  (483.5, 421) and (794, 456.5). Our server sends a bare `barsteak-home`
  decoration, so the client never drew them. They are now `HomeDecor` pieces.
  INFERRED: they sit at z_index 0 / 4 / 4, behind and in front of the decor, and
  their order against the player is not measured.

### One-way platforms: what passes and what does not

MEASURED in `tools/platform_probe.tscn`, which drops a grenade onto a one-way
platform, throws one up through it, and fires a pellet down through it:

| body | from above | from below |
| --- | --- | --- |
| grenade, UP or NEUTRAL throw | lands on it | passes through |
| grenade, DOWN throw | **falls through** | passes through |
| Shotgun pellet | passes through | passes through |

The up and neutral rows were already correct and are unchanged — they hold for
both the engine-default `one_way_collision_direction` and the `Vector2.DOWN` the
room sets. A single late sample cannot verify them: a grenade thrown up through a
platform passes it and then lands on top on the way back down, so the probe
tracks the whole trajectory.

The DOWN row is new. MEASURED in `clip_1,786,807,614,723.mp4` (2560 × 1440,
310 frames, 60.08 fps): the thrower stands on the Home mezzanine, throws with
Down held on frame 50, and the grenade is already **below** the platform on
frame 52, then keeps falling into the room underneath. It never touches the
surface he is standing on. Compare the NEUTRAL throw in
`clip_1,786,577,861,607.mp4`, which lands on a one-way platform and rolls along
it — so this belongs to the down throw, not to the Frag. `Grenade` grows an
`ignores_one_way_floors` flag and `Player._release_grenade` sets it for `mode > 0`.

**INFERRED past that first platform.** The footage only ever shows it clear the
one the thrower is standing on, because the room below has a solid floor. The
simplest rule that reproduces what is visible is to drop layer 2 for the whole
flight, and that is what the flag does.

Two things about that throw are visible in the clip and are **NOT** implemented,
because both contradict stronger evidence and neither was in scope:

- the grenade leaves at or just below the feet, moving downward, rather than the
  measured `(18.25, −19.5)` release and 0° launch — but that measurement comes
  from a debug capture with the grenade's own hitbox drawn, which outranks a
  blob track by a wide margin, and this clip's scale does not reconcile
  (see "The downward cast");
- the thrower does not crouch, which was already recorded as a known difference.

### Drop-through fails on a platform edge — FIXED

`Player._is_on_one_way_floor()` probed with **one** `RayCast2D` at `x = 0`. The
16 px box only needs part of itself supported, so standing with the centre 2 px
or more past the edge left `is_on_floor()` true while that ray pointed at empty
air: Down + Jump was refused and nothing happened at all. Three rays now answer —
1 px inside each side of the box and the centre line.

`tools/edge_drop_probe.tscn` walks the caster's centre across a platform edge and
reports every standable stop. With the single ray, 6/9 stops drop and the three
past the edge refuse; with three rays, 9/9 drop.

Pellets were **not** correct. `Projectile.TERRAIN_MASK` was `0b11`, layers 1 and
2, so a shot was stopped dead by a one-way floor. It is `0b1` now — solid walls
only. Everything that should stand on a platform still masks both layers.

### Damage, recoil, and repeated use

The supplied inventory clip directly shows a 10–20 damage range and two Blast
components. The prototype implements an independent random
10–20 roll for each component. Each component can damage the same target only
once during its 500 ms lifetime.

The recordings also show the player being displaced opposite the aim direction.
The current fitted/tunable defaults are:

- horizontal recoil velocity: 300 px/s;
- vertical recoil velocity: 285 px/s;
- normal steering lock: 0.16 s;
- repeat cooldown: 0.60 s;
- one use while airborne, refreshed on landing.

The recoil and cooldown values are controller estimates rather than extracted
original constants. All are exposed in the Inspector.

## Room collision geometry

Coordinates use the top-left of the 1280 × 720 canvas as `(0, 0)`.

### Solid gray rectangles

```text
(175,136,481,16)  main roof
(175,136,16,128)  main upper-left wall
(175,472,16,112)  main lower-left wall
(175,568,481,16)  main bottom
(640,136,16,144)  main upper-right wall
(640,472,16,112)  main lower-right wall
(0,248,175,16)    left corridor roof
(0,472,175,16)    left corridor floor
(656,264,175,16)  connector roof
(656,472,175,16)  connector floor
(831,184,449,16)  storage roof
(831,184,16,400)  storage left wall
(831,568,449,16)  storage bottom
(1264,184,16,400) storage right wall
```

### One-way floor rectangles

```text
(191,313,449,15)
(17,333,118,15)
(526,391,66,15)
(911,296,353,14)
(911,407,353,13)
(911,487,353,13)
```

The cyan room blocks are visual-only rectangles and deliberately create no
physics bodies.

## Inventory interface

The inventory recording uses the same 2× relationship to the 1280 × 720 logical
canvas as the movement and Blast recordings. The interface was measured after
normalizing the 2560 × 1440 frames to 1280 × 720. Detailed panel and slot
coordinates are listed in `docs/INVENTORY_UI.md`.

The panels use selected crops from the supplied UI artwork. Equipment, inventory,
and ground-item icons now draw directly from the supplied `loot-shotgun`,
`loot-blast`, and `loot-frag` BPB clips. Required font glyphs remain rasterized to
PNG sheets for the custom bitmap-text renderer.

## Duskwing shell (2026-08-31 references)

> **CORRECTED 2026-09-02 — the paragraph below was wrong and the numbers it
> produced (18 × 42, 18 × 28) have been replaced by 14 × 32 and 14 × 21.** The
> claim that `duskwing_hitbox.png` "shows the complete 1280-logical-pixel room"
> is false: the Home layout runs off both edges of that capture, so 1919 px shows
> about 957 logical px and the scale is **2.005**, not 1.5. See "The scale — the
> map is the ruler" under the Duskwing warp below, and the four independent
> sources tabulated there.
>
> ~~The supplied Home debug capture is 1919 pixels wide but shows the complete
> 1280-logical-pixel room with the final browser-edge pixel cropped, so its scale
> is 1.5 capture pixels per logical pixel. Duskwing's green player box is exactly
> 27 × 63 capture pixels: 18 × 42 logical pixels.~~

Duskwing's green player box is 27 × 63 capture pixels at 2.005 —
**13.5 × 31.4 logical** — and 22 × 48 at 1.500 in the 2026-09-01 capture,
**14.7 × 32.0**. The shipped art settles it: the authored `assassin` idle is
**33.0 logical tall** and a 42-tall box on it is impossible. Wildfire calibrates
the relation — its `soldier` idle art is 38.0 tall against the established 16 × 36
box, so a box sits about 2 px inside its art's height, and 33 − 2 = 31.

The constants are therefore **14 × 32** standing and **14 × 21** crouched. The
live body keeps the project's feet-origin convention. No crouched debug box was
supplied; the crouch preserves Wildfire's measured two-thirds height transition
(36 → 24) against the corrected standing height, and stays an inference — the
authored crouch art is only 18.0 tall, so two-thirds may yet be generous here.

`base.assassin` supplies the complete body set. BPB state indices confirmed
against the three supplied recordings are: preview 0, idle 1, crouch 2, run
transition 3, run 4, rise 5, apex 6, fall 7, and damage 8. State 8 has seven
frames and 660 ms authored duration; it is fitted to Duskwing's sourced 650 ms
zero-KBR reaction maximum. State 9 (25 frames / 2244 ms, param 62) is retained
as the inferred death state. The active aura is the shipped `auraduskwing` clip.

The raw `assassin` rig is not the empty body: it exposes authoring placeholders,
including a green rectangular head and dummy weapon pieces. The shipped
`assassin.empty` character map contains 59 remaps and produces the unarmed
red/purple Duskwing seen in the supplied motion clips. It is applied to every
implemented Duskwing state and storage preview. The `assassin.xmas` map is then
safe to layer on top when Santa is explicitly equipped.

The supplied stats screenshot confirms the existing reference table's MK I
defaults and per-tier boosts. Across MK I–VI the resulting rows are:

```text
HP       50  60  70  80  90 100
Ammo      3   4   5   6   7   8
Damage    0  10  20  30  40  50 percent
Armor     0   2   4   6   8  10
Speed    30  35  40  45  50  55
Jump     40  45  50  55  60  65
Crit %    0 1.5   3 4.5   6 7.5
Crit x  1.4 2.2 3.0 3.8 4.6 5.4
```

USER-REQUIRED startup state: Eschaton still begins as Wildfire, while Home bay
zero begins occupied by Duskwing. MK boost fill is stored independently per
shell, so depositing one body and retrieving the other never transfers marks.
Equipment, all eight inventory cells, and cosmetics are shell-owned as well.
Duskwing begins with all of them empty; current item definitions are Wildfire
items and fail Duskwing equip, carry, pickup, and stash-withdrawal checks. Santa
is the exception as a cosmetic: Duskwing can equip it, but does not start in it.

## The Duskwing warp (2026-09-01 debug capture, 2026-09-02 clean capture)

`references/duskwing_warp_debugboxes_20260901.mp4`, 1920 × 1080, 30 fps, the real client with the hitbox
overlay on. Two rooms: the **Home hub**, whose camera is room-locked so screen
motion *is* world motion, and a mission floor where the camera follows and only
box geometry can be trusted.

### The scale — the map is the ruler, and two earlier rulers were wrong

Every scale figure here was redone against the Home map's **own exact geometry**,
which depends on nothing else: the main platform is `Rect2(191, 313, 449, 16)`,
the main roof's inner face is y=152, the floor's is y=568. Reading those lines off
a capture gives the scale from independent gaps that agree to 1%:

| capture | platform width | roof→platform | platform→floor | scale |
|---|---|---|---|---|
| 2026-09-01 debug, 1920×1080 | 1.5000 | 1.4907 | 1.5078 | **1.500** |
| 2026-09-02 browser, 2880×1748 | 1.9882 | 2.0106 | 2.0059 | **2.000** |
| `references/duskwing_hitbox.png` | — | 2.0025 | 2.0078 | **2.005** |

Two rulers used before this are wrong, and both inflated what was measured:

- **"the frame's full width is the 1280 logical canvas."** That is what put
  `duskwing_hitbox.png` at 1.5. It is 2.005 — the layout is *cropped* there, so
  1919 px shows about 957 logical px, not 1280.
- **"the debug body box is `duskwing_standing_size`."** That is what put the
  2026-09-01 capture at 1.125.

Which means **`duskwing_standing_size` (18 × 42) was itself wrong, and it is now
corrected to 14 × 32** (crouch 18 × 28 → 14 × 21). Four independent sources:

| source | standing |
|---|---|
| `duskwing_hitbox.png`, 27 × 63 capture px at 2.005 | 13.5 × 31.4 |
| 2026-09-01 capture, 22 × 48 at 1.500 | 14.7 × 32.0 |
| authored `assassin` idle **art** | 22.5 × **33.0** |
| authored `assassin` locomotion **vul box** | 19.0 × **32.5** |

The art is the one that cannot be argued with: a 42-tall box on a 33-tall
character is not a hitbox. Wildfire calibrates the relation — `soldier` idle art
is 38.0 tall against its established 16 × 36 box, so a box sits about 2 px inside
its art, and 33 − 2 = 31. The width comes from the captures alone; the art's 22.5
is wings and the 19.0 vul box is the hurtbox.

This is what made the warp art and its hitboxes disagree on screen: the side warp
box is read as *centred on the body*, so an over-tall body floated it about 5 px
above the streak it is supposed to cover.

### Motion

| | |
|---|---|
| side warp, constant velocity | no ramp, stops dead |
| down warp | same speed, **0.4238 dx per dy** — 67.0° below horizontal |
| down-warp slope, four casts | 64/150, 62/146, −62/147, −62/147 |

## The warp's speed (2026-09-02 browser capture)

`references/duskwing_warp_clean_20260902.mov`, 2880 × 1748, **60 fps verified**
(297 frames over 4.950 s), the live client in a browser with no debug overlay,
three side warps in the Home hub. USER-CONFIRMED as the **stock Warp**.

Tracking the caster's own body — its crimson pixels against a background plate
built from the clip's median — rather than the effect:

| | |
|---|---|
| walking, either side of the warp | 5.5 capture px/frame |
| warping | **14.0 capture px/frame**, steady over 21 consecutive frames |
| warp duration | 23.1 frames = **384 ms** (the stock 380) |
| warp travel | 323 capture px = **162 logical px** |

At scale 2.000 that is **420 logical px/s**, and 420/220 = **1.909 px/s per Speed
point**. The 2026-09-01 capture, at 1.500 and a Speed-modified 320, gives 632
px/s and 1.975. Least squares through the origin over both: **1.954**.

Stock 220 is therefore **429 px/s**, covering **163 px in its 380 ms** — a bit
over a third of the main room's 449 px interior, which is what the reference
covers. A tier warp's 240 is 468, and the Speed modifier's 320 is 625.

### The check that ties the chain down

The same body track has the caster **walking** at 5.5 capture px/frame = 165.8
logical px/s. Run backwards through the project's own movement map
(`99.92 + 1.8439 · stat`) that is a Movement stat of **35.7** — and Duskwing
MK II's Speed stat is **35**, which the map puts at 164.5 px/s. A 1% match on a
number nothing in this section was fitted to, and the reason the scales above can
be trusted.

### The purple boxes

USER-STATED: "only the purple ones actually interact with the environment."

A **left/right** warp draws ONE, **104 × 22 capture px** → **69 × 14 logical** at
1.500, vertically centred on the body centre and TRAILING it by 33.5 capture px
(**22.3 logical**) — measured identically on both facings and on every frame of every side
warp. A trailing box is what "delivers damage to any enemies passed through"
needs: by the time a frame is drawn the caster has already left them behind.

A **down** warp draws TWO, forming a T under the body, plus a body box that has
SHRUNK from 22 × 48 to 22 × 24 capture px — exactly HALF its standing height:

| box | capture | logical (÷1.500) | centre, relative to the feet |
|---|---|---|---|
| upper | 23 × 29 | 15 × 19 | (±5.7, 0) |
| lower | 66 × 24 | 43 × 15 | (±8, +9) |

Read twice — a down-right cast in Home (f172) and a down-left cast in the mission
(f727) — and they mirror to within a pixel.

### Animation — the rig already contains it

The `warp` clip carries no authored Box data at all (nor does `awarp` or
`bwarpx`), so the boxes above are code-driven, not baked.

More importantly, the warp is **not** a streak drawn over a running body. The
`assassin` rig carries two purpose-built warp states, each baking in the body
pose, the blue comet trail and the white burst ring:

| state | param | frames | what it is |
|---|---|---|---|
| **10** | 69 | 16 / 2000 ms | the LEFT/RIGHT warp |
| **12** | 77 | 1 / 11946 ms | the DOWN warp's held dive pose |
| 13 | 0 | 1 / 66 ms | `downend`, the landing |

Both were rendered out of the shipped atlas (`base.m0.*.png` through
`base.m.bpb`, `assassin.empty` character map applied) and matched against the
footage:

- **State 10** laid over the clean 2026-09-02 capture at 2.000 px/logical, feet
  anchored, reproduces the frame outright — same horizontal body, same comet,
  same ring, same position.
- **State 12** was fitted to the 2026-09-01 debug capture by searching extra
  rotation and offset together. Best match **+4°**, i.e. the pose plays AS
  AUTHORED at its own ~46°, and is **not** turned onto the 67° travel line.
  Worth recording because turning it is the obvious assumption.

State 12 is also identifiable without the footage: the rig carries three unnamed
single-frame poses in a row — 11 (param 80, 66 ms), 12, then the named `downend`
at 13 — and 12 is the only one authored to be **held**.

The 2026-09-02 capture also shows the warp ENDS by snapping straight back to the
standing pose (f124), with no run-out and no separate side-warp landing.

### The dive bounce

USER-REQUIRED, and visible in the mission run: a down warp that meets a crate
ends in the arrival burst and throws the caster back UP rather than continuing or
dropping. Implemented as the dive's own vertical speed reversed, which
`rise_velocity_cap` then clamps like any other upward velocity, with `downend` —
the authored dive-kick landing — as its pose.

## The Skein (2026-09-02/03 captures)

Five captures, and between them they settle the whole weapon:

All four clips are IN the repo, under `docs/references/`:

| clip | what it is | scale |
|---|---|---|
| `skein_debugboxes_swings_20260902.mp4` | Home, debug hitboxes, forward + up swings then two spins | **2.5573** video px per logical px |
| `skein_debugboxes_down_20260902.mp4` | an ice mission, debug hitboxes, down swings and a spin | **1.3333** (= 4/3), zooming to ~2.5 for one stretch |
| `skein_clean_swing_20260902.mov` | 2880 x 1748 Retina, clean, sustained grounded swinging | — |
| `skein_clean_spin_20260902.mov` | 2880 x 1748 Retina, clean, a spin killing a target | — |
| the user's inventory screenshot | the item's whole stat block and its icon | not preserved |

**BOTH hitbox captures are the `nskein`, not the stock Skein.** The user said so
of the spin; the box tables prove it of the swings.

### Scale, off the map and cross-checked against gravity

Measurement traps entry 0 again: the scale came off Home's own geometry, not off
anything else. The four one-way steps at `x = 863` sit at logical
`y = 329 / 393 / 457 / 521`, a 64 px pitch, and their tops in the capture fit
`video_y = a * logical_y + b` with

- the zoomed-out stretch: a = **1.33333** exactly, residuals under 1 px over
  three gaps, i.e. a 960 x 540 logical canvas = a 1920 x 1080 game window;
- the zoomed-in stretch: a = **2.5573**, same three-gap fit.

Two independent cross-checks on the second figure:

- the green debug body box measures 37 x 81 video px, i.e. **14.08 x 31.67
  logical** against the established 14 x 32;
- a parabola fit to the caster's own spin (camera motion recovered by
  frame-to-frame correlation of the background, 52 samples, rms 2.1 px) gives
  **1648.1 px/s² rising and 1645.2 falling** — agreeing to 0.2% with each other,
  and 1648.1 / 656.1279 = **2.512**, within 1.8% of the map's 2.5573.

The gravity fit is also the answer to "does spinning change the fall": it does
not. Rise and fall read the same gravity, and the client agrees — neither flail
action overrides `Action::allowAirMovement`.

### The damage boxes, measured, against the rig's own

The boxes were then read out of `base.assassin` rather than off the video, and the
video used to check them. `assassin` state 20 frame 2 — the `nskein` forward
swing at full extension — against the capture, in logical px from the feet with
+X forward:

| | measured | authored |
|---|---|---|
| box A | x[0.0, 49.3] y[−42.3, −32.9] | x[0, 49] y[−42, −32.5] |
| box B | x[3.1, 65.7] y[−34.0, −19.2] | x[3.5, 66] y[−33.5, −19] |
| box C | x[42.3, 60.2] y[−38.3, −16.8] | x[43, 60.5] y[−38, −17] |

State 23 frame 2 — the `nskein` down swing — against the second capture: measured
union x[4.0, 52.5] y[−20.3, 37.5] against authored x[4, 52] y[−20, 37.5]. Every
edge inside 0.8 logical px, on two different clips at two different scales.

The spin: the capture reads two apparent blobs, 70.4 x 50.8 and 56.3 x 68.4. The
rig holds **three** concentric boxes, 70 x 42.5, 56 x 60 and 39 x 68.5, and the
widest and tallest of those are the two numbers the blobs give.

### Cadence

The whip's blue streak peaks at 0.7000 / 0.9667 / 1.2333 s in the clean capture —
16 video frames apart, three times, at a verified 60 fps. The debug-hitbox clip
gives the same 16 over eight consecutive cycles (frames 26 → 156, mean 16.25 with
two dropped frames in the middle of it). Four authored frames of 66 ms is 264 ms,
which is 16 ticks at 60 Hz, so the action covering exactly its own animation
reproduces the measurement with no cooldown constant at all.

The spin's own length could not be measured from these clips: both spins in the
hitbox capture (717 ms and 733 ms) were ended by LANDING rather than by timing
out, which is consistent with the recorded weapon being one of the 800 ms tiers
against the stock Skein's 600.

## The Bombard (2026-09-08 debug-hitbox capture)

Source: `Screen Recording 2026-09-08 at 11.05.45 PM.mov`, 2560 x 1558 at 60 fps,
the live client in a browser with **debug hitboxes on**, a Prototype Bombard
(Range 295 / Shots 12 / Quick Shot / Armor Piercing) fired left while standing
in Home. 269 frames, 8 volleys, 1569 box detections, 66 of 96 pellets resolved.
Fire rate without Quick Shot comes from a second capture,
`Screen Recording 2026-09-08 at 11.11.31 PM.mov`.

Everything here is re-derived by `research/tools/bombard_video_measure.py`, and
asserted against the build by `tools/bombard_probe.tscn`.

| quantity | measured | notes |
|---|---|---|
| emit point | (1412.07, 777.54) capture px | 66 fitted pellet lines pass within 1.7 px of it; that is 16.1 forward and 25.3 above the feet in logical px, against the `arblast` ground-forward emit point 0 of (15.5, −24.5) |
| aim axis | −179.835° | i.e. exactly horizontal, so the whole fan reads off 180° |
| pellet hitbox | 21.17 x 21.08 capture px | 64 unoccluded components; **16 x 16 item px** at ~2.64 capture px per logical px |
| pellet sprite | 18.5 x 9.0 logical | `arblast3` state 0, rendered out of the atlas, not measured off the capture |
| fan step | **6°** | mean square assignment residual 4.16, against 6.78 at 7, 9.79 at 8, **14.21 at 5** and 44.24 at 4 |
| angle jitter | **12** | smallest width that seats every measured angle on a distinct fan slot; step 5 would need 24 and step 7 would need 14 |
| total angle spread | −37° to +38° | model support at step 6 / jitter 12 is [−39, +38] |
| speed jitter | **32** | 66 speeds, sd 9.18 item units, 9.05 after removing per-track noise; `sqrt(12·9.05² + 1) = 31.4` |
| speed spread observed | 145.8 to 176.7 item units | mean normalised to the item's Speed 160 |
| cadence, Quick Shot | 18.225 frames = **303.75 ms** | joint fit over 8 volleys, residuals ±0.25 frames; the independent muzzle-window onset gives 18.286 |
| cadence, stock | 24.0 frames = **400 ms** | second capture, rising edges at frames 19/20, 43/44, 67/68, 91/92 |
| pellet lifetime | 28.2 to 28.9 frames | every volley dies at one AGE and a spread of RADII, which is what proves the Range boost is spent as lifetime |

**Traps this capture set, worth carrying forward.**

- **The along-track scatter is not measurement noise.** Residuals to a straight
  constant-velocity fit were 2.18 px rms ALONG the path and 0.40 px ACROSS it.
  The client was rendering at 152 fps against the recorder's 60, so each frame
  catches the pellet at a random point along its own path. Fit lines, gate
  tracks elliptically, and the angles come out to better than 0.1°.
- **Pellets in one volley do not share a speed.** Nine pellets sat at nine
  different radii on every frame at a ratio that held for twenty frames. That is
  `ItemObjDescription.speedjitter`, and looking for it is why the volley reads
  as a cloud rather than an arc.
- **The debug box is the measurement, not the sprite.** It is filled,
  axis-aligned and constant, so its centroid is stable where the rotating
  sprite's is not, and its extent hands over `w`/`h` directly.
- **Two pellets closer than ~2° never resolve**, whatever the detector does: at
  the longest tracked radius their 21 px boxes still overlap. That is most of
  the 30% that went missing, and modelling it as a merge is necessary; modelling
  ALL the loss as a merge is what makes a jitter fit run away.
