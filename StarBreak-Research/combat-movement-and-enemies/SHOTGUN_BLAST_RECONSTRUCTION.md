# Shotgun, Blast, inventory reconstruction and action plan

This is the living specification for the first item-combat vertical slice. Claims
are ranked as requested: **CONFIRMED**, **STRONG INFERENCE**, **SPECULATION**, or
**SERVER-UNKNOWN**. The decompiled client is the primary behavioral source; the
supplied clips resolve presentation and timing questions; the shipped BPB
files resolve animation, art, emit points, and baked durations.

## Materials examined

- `mvmmoclient.exe.c`, the 28.7 MB Ghidra output with surviving DWARF names.
- `clip_1,786,462,972,139.mp4`: 568 frames, about 9.624 s; inventory selection,
  equip/unequip, swap, pickup, and drop reference.
- `clip_1,786,463,013,312.mp4`: 515 frames, about 8.576 s; Shotgun reference.
- `clip_1,786,463,282,377.mp4`: 334 frames, about 5.576 s; unobscured Shotgun
  projectile/action reference.
- `clip_1,786,475,852,767.mp4`: the clearest original Shotgun recoil, discharge,
  changing pellet trajectories, drop origin, and UI-centering reference.
- `Screen Recording 2026-08-11 151639.mp4`: before-revision Godot capture used
  to identify the incorrect action family, duplicate muzzle FX, and icon offsets.
- `clip_1,786,480,661,759.mp4`: 470 frames at 60 fps (four video frames per
  authored 66 ms animation frame). Carries one Shotgun volley fired left at
  frames 64–86 and **three downward Blasts** at frames 217–248, 294–320 and
  392–419. The primary source for this visual pass.
- `20260811-2010-28.3461896.mp4`: 254 frames at 30 fps, 1290×796 Godot capture
  of the broken state — an upward Blast drawn as two horizontal streaks, a
  sideways Blast, and a Shotgun volley with the muzzle cloud at the hip.
- `clip_1,786,499,352,798.mp4`: 256 frames at 59.954 fps. **Six** grounded
  sideways Blasts in a row, against a fixed floor edge and a camera that does not
  pan. The source for the ground-running lift's 11.00 px apex, for the horizontal
  Blast's shape, and for its draw order behind the character.
- `20260812-0152-38.6440195.mp4`: 243 frames at 30 fps, 2354×1322 Godot capture
  of sustained Shotgun fire. The source for the 416.7 ms repeat measurement and
  the inter-shot pose pop.
- `20260812-0257-42.5179079.mp4`: 212 frames at 30 fps, 1282×720 Godot capture of
  repeated sideways Blasts with the aura present. Confirmed the caster was not
  being lifted at all in that build — the aura ring's top edge holds within ±2 px
  for the whole clip — which is what sent the lift back for remeasurement.
- The supplied `assets/texture` collection: 70 BPB files and 454 PNG atlas pages.

## Recovered original model

### Inventory and controls

**CONFIRMED** — `Slot` uses the high-byte families Main `0x100`, Second `0x200`,
Special `0x300`, followed by Mobility and Body. See the `Slot` enum near C lines
3909–3925.

**CONFIRMED** — world-input bits are Left `1`, Right `2`, Up `4`, Down `8`, Jump
`0x10`, Main `0x20`, Second `0x40`, and Interact `0x80`. The original default UI
therefore maps D to Main and A to Interact.

**CONFIRMED** — `InventoryOverlay::doInput` at C line 229559 treats Main (`0x20`)
as a DROP command and Interact (`0x80`) as the equipment MOVE command. A selected
inventory item is equipped, a selected equipment item is unequipped, and an
occupied target slot is swapped without needing a free inventory cell.

**CONFIRMED** — `ItemToolTip` / `ItemInteractElement::createEquipped` around C
lines 230027–230141 and 243131 onward provide the SELECTED context and the
Equip/Unequip/Drop actions. The supplied inventory clip confirms the visible
labels `[A] Equip`, `[A] Unequip`, and `[D] Drop`.

Readable equivalent:

```text
if inventory is open:
    if newly_pressed(Main):
        send DROP(selected_slot)
    if newly_pressed(Interact):
        if selected is inventory: move item to its equipment slot
        if selected is equipment: move item to inventory
        if destination is occupied: exchange the two items
```

### Ground versus air action movement

**CONFIRMED** — `PlayerCharacter::updateMovement` at C line 140169 checks the
current `Action`. With no action it uses ordinary air/walk/climb movement. During
an action, a character in `TERRAIN_NONE` keeps normal air control only when
`Action::allowAirMovement()` is true; otherwise action velocities are installed.
On terrain, the action velocities are installed directly.

**CONFIRMED** — base `Action::allowAirMovement` returns true at C line 439366.
The Gun action does not override it. `BombJumpAction::allowAirMovement` explicitly
returns false at C line 421348. Thus Shotgun firing permits movement in air while
its grounded action has zero horizontal action velocity; Blast owns its movement.

Readable equivalent:

```text
if no current action:
    run normal movement for the attached terrain
elif airborne and action.allowAirMovement():
    run normal air movement
else:
    velocity = action.move_velocity
```

### Shotgun projectile generation and units

**CONFIRMED** — `Gun::shoot` begins at C line 158063. It reads emit group
`AnimationData::point_[0]`, creates `numsubs` bullets, centers the fan at
`(1 - count) * obj.angle / 2`, then advances by `obj.angle` for each bullet.
This means the item value is the angle **between adjacent pellets**, not total
spread.

**CONFIRMED** — `Bullet::setMovement` around C line 150084 uses degrees modulo
`0x168` (360) and stores speed as `speed << 8`. The native movement integration
near C line 167679 performs:

```text
newXmp += (xVel >> 8) * dt_ms
```

Positions are fixed-point pixels with 8 fractional bits. Therefore:

```text
Godot speed (px/s) = original speed * 1000 / 256
Shotgun: 160 * 1000 / 256 = 625 px/s
Range:   625 * 0.360 = 225 px
```

**CONFIRMED** — the inventory clip gives Shotgun's exact visible descriptor:
Damage 6–12, Speed 160, Lifetime 360, Range 225, Shots 5, usable by Wildfire.

**STRONG INFERENCE** — the unobscured clip's five trajectories match adjacent
angles `-10, -5, 0, +5, +10` degrees, so the item angle step is 5°. This agrees
with the exact centering formula but the original external item-description blob
has not yet been recovered to confirm the stored `angle` field directly.

**CONFIRMED ALGORITHM / STRONG-INFERENCE VALUE** — `Gun::shoot` applies
`prng.next() % jitter - jitter / 2` independently for every sub-projectile.
Successive reference volleys visibly change shape. A jitter width of 20 produces
the observed integer range `[-10, +9]`; the algorithm is recovered, while 20
remains pending the external item-description record.

**STRONG INFERENCE** — visible Shotgun effect starts at frames 213, 237, and 261
of the 59.898 fps clip. The 24-frame separation is 400.68 ms, supporting a 400 ms
repeat cooldown. Shotgun uses the 396 ms `arblast` action, whose baked duration
ends almost exactly as the next trigger pull becomes available.

### BPB animation and texture results

**CONFIRMED** — `base.m.bpb` contains Wildfire as animation `soldier`; its
`shotgun` character map replaces the held weapon art. Frame-for-frame comparison
of the new footage identifies the seven `arblast` states as Shotgun's action
family. Ground-forward state 55 contains the exact black pulse, purple/gray
bloom, fade, and recoil at BPB timestamps 0/66/132/198 ms:

| Pose | State | Flags | Duration | Emit point 0 |
|---|---:|---:|---:|---|
| Air forward | 52 | omitted | 396 ms | `(19.5, -22.5)` |
| Air up | 53 | 12 | 396 ms | `(15.5, -41)`, 315° |
| Air down | 54 | 23 | 396 ms | `(23.5, -9)`, 45° |
| Ground forward | 55 | 4 | 396 ms | `(15.5, -24.5)` |
| Ground up | 56 | 15 | 396 ms | `(11, -45.5)`, 315° |
| Crouch forward | 57 | 7 | 396 ms | `(15.5, -17.5)` |
| Crouch down | 58 | 29 | 396 ms | `(20, -4)`, 45° |

The table gives logical coordinates after the atlas-to-game 1/2 scale. Point
angles are whole degrees. Only part rotations use tenths of degrees. Point 0 is
present on the first action frame, so Shotgun projectile emission is immediate.

**These values are all half of what this table previously listed.** `Point.y` was
being decoded as a plain uint measured upward rather than as a zigzag sint32, so
every anchor sat at roughly twice its true height and pellets left from above the
character's head. **VERIFIED** by cross-check: on state 55 the corrected point 0
is atlas `(31, −49)`, and the muzzle-core artwork on that same frame — sprite
2488 under the `shotgun` map — is centred at atlas `(49.5, −43.5)`. Two
independent records, 19 atlas px apart, both at the barrel. See
`docs/BPB_FORMAT.md` §4 and `tools/point_y_probe.gd`.

**CONFIRMED** — animation `shotgun` has six states: state 0 is the pellet, states
1–4 are impact variants, and state 5 is a short terminal/fizzle sequence. The
`loot-shotgun` and `loot-blast` animations supply the equipment, inventory, and
world-drop art; no separate icon-prefix clips exist.

### Blast

**CONFIRMED** — the inventory clip gives Blast's descriptor: Special, Damage
10–20, Lifetime 500, Blasts 2, usable by Wildfire.

**CONFIRMED** — `BombJump::doUse` at C line 152018 selects GeneralAnim `0x45`
for horizontal, `0x4c` for up, and `0x4d` for down. Those values occur verbatim
on `soldier` states 19–22. Each state is 462 ms; their first emit points occur at
66 ms. State 20 is airborne up and state 21 is grounded up.

**CONFIRMED** — animation `blastx` supplies the Blast component art, **one clip
per damage component**. The item count controls how many are emitted; the starter
item uses two. The current item gate refuses the action unless the equipped
Special has a positive Blast count.

**CONFIRMED** — `blastx` is a **directional** clip, not a ball. It has three
states, each 8 frames over 528 ms, and the artwork of state 0 runs from
−102 atlas px (a narrow trailing plume) to +78 atlas px (the round burst head)
along its own +X, spanning ±70 atlas px across. It therefore has to be **rotated**
onto the cast direction so the plume trails back toward the caster. Mirroring it
with a horizontal `facing` flip instead — the previous behaviour — left an upward
Blast as two flat streaks lying over the player's head, which is exactly what the
2026-08-11 capture shows.

**CONFIRMED** — state 2 is state 0 mirrored across that axis: identical eight
sprites, bounds flipped from `y[−67..71]` to `y[−71..67]`. Assigning one to each
lane makes the two components lean away from each other, which is how all three
Blasts in the reference footage read.

**CONFIRMED** — the burst is drawn ADDITIVELY. Over 12 frames of a cast whose
burst covers a lit wall, a platform and the black void below it, not one covered
pixel ends up darker than the same pixel on the pre-cast plate (0.0 % of roughly
5 000 covered pixels per frame; mean red channel +58 to +72). Additive
compositing cannot darken; alpha can, and would have.

**CONFIRMED** — clip measurements put each damage region near 20×20 logical
pixels, with two centers separated by 32 pixels perpendicular to the aim and
their midpoint 32 pixels forward from the player anchor. Re-measured against the
2026-08-11 footage and unchanged: the caster's feet line is video y 1136, the
burst pair's bright centroid settles 9–19 video px below it (the art's own
centroid sits +5 atlas px ahead of the component origin), and the two plumes are
64 video px = **32 logical px** apart. The rendered BPB halo is intentionally
larger than the damage region.

**STRONG INFERENCE** — each Blast pose carries **five** `id = 0` emit points at
`time_ms = 66`, arranged as an arc across the cast direction with an explicit
angle (`270` up, `90` down, none on horizontal). Read as the slot list a
multi-component Blast fans across, the middle pair of the downward arc is
`(−10, −49)` and `(22, −47)` logical — 32 px apart, matching both the starter
pair and the footage. Which slots a 3- or 5-component variant would take is not
established.

**CONFIRMED** — a cast owns the caster's horizontal motion for the authored
**462 ms** and sets it outright. `clip_1,786,807,191,785.mp4`, tracking the pinned
cyan energy bar over four usable casts with a direction held before, during and
after each: x is bit-for-bit constant for exactly 28 physics ticks every time
(458–470 ms), then the held arrow resumes at full speed on the 29th. A 0.462 s
timer counted down at 60 Hz takes 28 ticks to reach zero. Two of the four are
cast airborne and stay airborne throughout, so landing is not what releases them
— landing ends the recoil *carry*, which is the separate 22-tick measurement.

**The clip is variable frame rate** and stalls 2.47 s two frames in, so its
average rate reads 48.2 fps while the active part runs at 60.1. A first pass
divided frame counts by that average and reported 601.7 ms, i.e. 25 % long, and
raised `blast_control_lock_time` to 0.600 on the strength of it. Frame times come
from the container's `stts` table.

**CONFIRMED** — a downward cast **assigns** the caster's vertical speed rather
than adding to it. The same clip carries the first downward casts in any
reference footage: three airborne down-casts made from three different rising
velocities all leave with the same post-cast value (−9.67, −9.53, −9.94 video
px/frame, free-gravity fits over 28–47 samples each).

**CONFIRMED** — the magnitude, at **288.6 ± 5.0 logical px/s** (286.0 / 284.2 /
295.6 on the three casts). The same fits put gravity at 650.5 / 648.1 / 656.3
against the project's 660, which is what confirms the clip's 2.0 video-px-per-
logical scale; the player's own jump in `clip_1,786,807,614,723.mp4`
independently gives 1.9888 over 60 samples. An earlier note here claimed the
scale would not reconcile — that was the same average-fps error, since gravity
scales as fps². `blast_vertical_recoil_speed` stays at 285.0, now inside the
measurement rather than a bare fit.

**SPECULATION** — the 0.60 s Blast cooldown and the horizontal recoil magnitude
are still video-derived controller values rather than recovered item/action
constants. They remain exposed for correction when the external descriptions or a
clearer trace resolve them.

**SERVER-UNKNOWN** — authoritative damage rolls, item-instance modifiers, loot
ownership, persistence, and acceptance/rejection of equip/drop commands may
have been decided or validated by the original server. The local slice models
these deterministically enough for mechanical/visual testing but does not claim
network authority.

## Corrections made in this pass

The previous item attempt was repaired in the following concrete ways:

1. A now equips/unequips/swaps and D drops while the inventory is open; ground A
   equips or stores the item. The old empty activation path and wrong world-drop
   binding were removed.
2. Shotgun and Blast are the only granted starter items. Frag remains a reference
   definition so its unfinished combat cannot masquerade as implemented.
3. Blast requires an equipped Blast-capable Special. Main weapon damage no longer
   leaks into Blast damage.
4. Shotgun projectile speed changed from a literal 160 px/s to the recovered
   625 px/s conversion, giving the exact 225 px range at 360 ms.
5. The guessed total spread was replaced with the original per-projectile fan
   formula and the measured 5° adjacent step.
6. All seven ground/air/crouch firing states are selected from the frame-matched
   `arblast` family, and the muzzle uses its first-frame emit point 0.
7. Ground shots lock motion for the 396 ms authored action; air shots preserve
   movement. Ground motion resumes as soon as the action finishes.
8. Pellets now collide with terrain and use all four original impact states or
   the no-hit fizzle state.
9. Blast now uses the four authored direction/terrain poses, the 66 ms effect
   emission time, real `blastx` art, and a general component count for future
   Blast variants.
10. Inventory icons, equipment art, selected panels, world-drop art, Shotgun
    projectile/impact art, and Blast art are all routed through one BPB registry.
11. The BPB parser now treats point angles as whole degrees. A prior `/10`
    conversion produced incorrect 31.5° / 4.5° aim metadata.
12. The false standalone muzzle effect was removed. Shotgun's discharge is baked
    into the `arblast` action; `shotgun` states 1–4 are restored as impacts.
13. Each pellet receives its own integer jitter roll, and successive volleys vary.
14. Icon drawing no longer scales its translation, so hotbar/inventory art is
    centred. Drops render the loot icon and begin over the character's body
    centre before gravity carries them to the floor.

## Corrections made in the 2026-08-11 visual pass

The Shotgun and Blast still did not look like the game after the pass above.
Three of the four causes were in the parser, which is why previous rounds of
constant-tuning never closed the gap. Each was settled by measurement, not
reasoning:

1. **`Point.y` decoding.** Read as a plain uint measured upward instead of a
   zigzag sint32 in the ordinary Y-down space, so every authored anchor sat at
   roughly twice its true height. Over all 4614 points in `base.m.bpb`, 98.7 % of
   the raw values are odd — negative under zigzag, a coincidence no plain-uint
   field would produce — and the zigzag reading places 98.5 % of anchors inside
   their own frame's artwork against 68.9 % for the old one. The emit-point table
   above is corrected accordingly.

2. **Part transform composition order.** `Transform2D.scaled()` applies the scale
   in the parent frame *after* the rotation; Spriter scales an object along its
   own axes and *then* rotates, so it must be `scaled_local()`. The two agree for
   anything unrotated or uniformly scaled and disagree badly otherwise. That is
   what scattered the Wildfire's limbs across the horizontal and downward Blast
   poses, whose parts carry angles like 101.3° and 315.6° together with mirrored
   or anisotropic scales. Asserted in `bpb_verify` against the idle's gun piece,
   which is rotated 279° *and* y-mirrored.

3. **The Shotgun's muzzle flash was suppressed and replaced.** Correction 12
   above was undone by a later round which reasoned that sprite 2488 — a solid
   black disc — could not be intended, concluded the FX must be additive, hid
   those parts via a sprite-suppression list, and spawned `shotgun` state 1 (an
   impact variant) at a hand-computed offset instead. The footage shows that
   opaque black disc sitting at the barrel for the action's first 66 ms frame.
   The suppression list and the substitute node are gone; the action clip is now
   drawn unmodified and reproduces black disc → violet bloom → purple sparks →
   grey smoke at 0/66/132/198 ms, in place.

4. **The Blast drew one un-rotated burst** centred between the damage boxes. It
   is now one rotated clip per component, mirrored by lane. See the Blast section
   above.

The Blast's damage window is untouched — still exactly the item's Lifetime. Only
the art now survives to the end of its 528 ms clip instead of being cut at 500 ms
with the cluster.

## Corrections made in the 2026-08-12 pass

Five more, from `clip_1,786,499,352,798.mp4` — 256 frames at 59.954 fps
containing **six** grounded sideways Blasts — and `20260812-0152-38.6440195.mp4`,
a capture of the build firing the Shotgun continuously.

1. **The grounded sideways Blast lift is CONFIRMED, not retracted.** This entry
   originally said the opposite; that was a measurement error, caught and
   reverted the same day. Measuring the arc from the character's lowest pixel
   fails: the Blast pose extends the legs downward by very nearly the amount the
   body rises, so the boot line sits on the floor row for the whole arc. Tracking
   the green HUD readout pinned above the character instead — the only pure green
   in frame, immune to the cyan Blast and the white aura, on a camera that
   provably does not pan — gives a clean arc on **all six** casts in
   `clip_1,786,499,352,798.mp4`: peak rise 22 video px = **11.00 logical px**
   every time, flight 317–334 ms. Remeasuring it also exposed a second, older
   error: `blast_ground_horizontal_lift_speed = 126.0` actually produces a
   **13.10 px** apex, 19 % over the footage, because gravity is skipped on the
   firing tick — the controller's gravity branch is guarded by
   `not is_on_floor()` and `is_on_floor()` still reports the previous move. The
   value is now **115.0**, which produces exactly 11.00.
   `docs/MEASUREMENTS.md` carries the arithmetic and a warning against the
   silhouette method, and `items_verify` asserts the apex rather than the
   constant.

   **Amended on the fourth pass:** this entry also claimed the clip could not
   distinguish "always hops" from "only hops when already running", because the
   player appeared to be running through all six casts. That is wrong. Tracking
   the readout's *horizontal* position shows it is bit-for-bit constant for 8 to
   25 frames before every cast — the player is stationary each time and hops
   anyway. The run gate is removed; the lift is unconditional on a grounded
   horizontal cast. The flight figure is 350 ms measured from motion onset to the
   readout returning to its baseline row; the earlier 317–334 ms came from the
   same arcs with the endpoints called one frame tighter.

2. **The Shotgun repeated every 416.7 ms, not 400.** Measured from the capture:
   consecutive muzzle-core frames alternate 12/13 apart at 30 fps, i.e. a
   constant 25 physics ticks. 400 ms is exactly 24 ticks of 1/60 s, but
   subtracting `1.0/60.0` twenty-four times lands a few times 1e-17 short of
   0.4, so a `> 0.0` gate needed a whole extra tick. Timers now snap to zero
   below a microsecond, and the same fix applies to the Blast cooldown, the
   Blast control lock and the weapon action timer.

3. **A locomotion frame and a tick of movement leaked between sustained shots.**
   The authored action is 396 ms and the trigger cycle 400 ms (416.7 before fix
   2), so between every pair of shots the shell dropped to its run/idle pose for
   a frame and the controller released one tick of horizontal movement. That is
   the visible stutter. The weapon action now covers the whole trigger cycle;
   `arblast` does not loop, so the extra time holds its final recoil frame.

4. **The Blast drew on top of the caster.** The footage draws the character's
   boot, shin and gun tube solidly over the burst, with the cyan tendrils
   passing behind the leg and reappearing on the far side. Draw order is now
   room 0, Blast cluster 5, player 10, projectiles and impacts 19–20, ground
   items 100.

5. **The measurement room was too bright for additive FX.** The Blast burst is
   additive; over the old `#139D9B` chamber fill and `#38EFD9` boxes it
   saturated to flat white, which is why it read as an untextured blob. The flat
   fill colours are now in the value range the reference rooms use. Layout,
   collision rectangles and every measurement are untouched, and each constant
   in `scripts/room.gd` carries its old value in a comment.

Re-confirmed while investigating: the burst really is additive. Over the far end
of a horizontal cast — a window clear of the character, covering a lit wall —
0.0 % of covered pixels end up darker than the pre-cast plate across 12 frames.

## Corrections made in the third 2026-08-12 pass

Measured with `tools/fire_trace.tscn`, which drives the real controller with
synthetic input (`Input.action_press`) and prints the shell's chosen pose every
physics tick — the screenshot tools cannot press keys, but this can.

1. **The shell aura never drew.** `aurawildfire`'s only state carries `flags = 1`
   while the registry entry looked it up by name+flags with `-1`, so
   `BpbContent.apply` failed and nothing was rendered. Pinned by index. It is one
   looping 36-frame / 2376 ms clip, five parts per frame, authored centred on its
   own origin at 154×154 atlas px (77×77 logical). `ShellAnimator` draws it
   behind the body and hangs it on Draw Point 2 — the authored body anchor, which
   decodes to 22 logical px above the feet and matches the 21–23 px the ring's
   centre measures in the footage.

2. **The firing pose lagged the aim.** The aim was sampled only when a shot
   started, so under sustained fire the character kept the pose it fired with
   for the rest of the 400 ms cycle; the trace measured 14 ticks (233 ms) in one
   sample and the worst case is a full cycle. The animator now re-selects the
   stance/aim pose every tick from the live aim and carries the playback position
   across, so only a new trigger pull restarts the clip. All seven `arblast`
   poses are six frames over 396 ms, so the position transfers exactly.
   **INFERRED** — no footage of the aim rotating under sustained fire has been
   supplied; the clip timing is authored, the choice to re-aim in place is not.

3. **A frame of locomotion still leaked between shots.** The previous pass fixed
   the hold's duration but left it counting down in `_process` while the
   controller schedules shots in `_physics_process`, so it expired during the
   render frame just before the next shot. The hold now runs on the physics clock
   and skips the tick the action starts on, since Godot ticks a parent before its
   children. The trace is clean from the first shot to the trigger release.

## Plan of action

### 1. Freeze this vertical slice as the regression baseline

- Keep the 129 item checks, 75 BPB checks, full-project parser pass, runtime
  smoke test, and the visual captures green on every later change.
- Add frame-difference fixtures from the original clips for inventory-panel bounds,
  muzzle position, projectile fan, and Blast onset.
- Record changes to confidence labels whenever new evidence changes a value.

**Exit condition:** Shotgun/Blast behavior cannot regress while broader systems
are reconstructed.

### 2. Recover the original external item-description data

- Trace `ItemLibrary`, `ItemDescription`, and `ItemObjDescription` loading from
  file/network entry point to `Gun::shoot`, `BombJump::doUse`, and tooltips.
- Reconstruct the relevant protobuf fields and numbers, including lifetime,
  speed, speed jitter, angle, behavior, animation IDs, simultaneous count,
  `numsubs`, bounces, modifiers, and equip restrictions.
- Replace the remaining 5° / 400 ms strong inferences and Blast tuning guesses
  only when primary data proves better values.

**Exit condition:** starter items can be built from recovered records rather than
hand-entered descriptors.

### 3. Generalize items without losing original correspondence

- Split immutable description data from mutable item instances/modifiers.
- Preserve original Slot IDs and class/subclass identities alongside friendly keys.
- Introduce behavior factories matching original classes (`Gun`, `BombJump`,
  future grenade/cluster/projectile behaviors) instead of adding item-name checks.
- Make all icon, held-art, action, projectile, impact, and sound references data-driven.

**Exit condition:** another Main or Blast variant can be added by description and
content mapping, with no inventory/controller rewrite.

### 4. Reconstruct combat authority and hit semantics

- Trace `DamagingClientObject`, `DamageGenerator`, vulnerability/hit/shield boxes,
  armor, crit, armor penetration, knockback, invulnerability, and removal types.
- Determine client-predicted versus server-authoritative responsibilities from
  object update and damage messages before expanding enemy combat.
- Build diagnostic targets that log per-component hits, damage rolls, collision
  layer, lifetime, and removal reason.

**Exit condition:** Shotgun and Blast damage agree with original formulas and
network ownership rather than only looking correct.

### 5. Implement the next items in evidence order

- Finish Frag next because it is present in the starter-loadout clip; first trace
  throw, bounce, fuse, `frag`/`fragx`, and Second-slot input semantics.
- Then implement one additional Main with a distinct original `Gun` configuration
  to validate the generic path.
- Then add Blast variants using their separate BPB effect clips and recovered
  description records, validating component count and modifiers per item.

**Exit condition:** Main, Second, and Special slots each exercise a genuinely
different original behavior with no hardcoded starter-only paths.

### 6. Reconstruct the playable loop outward

- Finish generic `Action` timing/cancellation/transitions, then exact PlayerCharacter
  collision and movement units.
- Add one server-owned enemy and one loot source to validate combat, object lifetime,
  pickup ownership, and inventory updates end to end.
- Only then broaden to zones, procedural decoration, other shells, economy/account,
  and full networking/protobuf coverage.

**Exit condition:** a small mechanically accurate room supports spawn → fight →
loot → equip/swap/drop → continue, with clear client/server boundaries.

## Verification snapshot

At the end of the 2026-08-11 visual pass:

- Item/equip/action/content/timing/aura/Blast probe: **129 / 129 passed**.
- BPB parser/animation/transform/point probe: **75 / 75 passed**.
- Godot 4.7 project parse: passed.
- 180-frame runtime smoke test: passed with no script errors.
- GPU visual captures: the nine deterministic item images, plus
  `fx_compare_{shotgun,blast,poses,blend}.png` rendered straight from the data
  and `fx_ingame_{blast,shotgun}_*ms.png` rendered through the real `player.gd`,
  `ShellAnimator` and `BlastCluster`, one authored 66 ms frame per capture.
