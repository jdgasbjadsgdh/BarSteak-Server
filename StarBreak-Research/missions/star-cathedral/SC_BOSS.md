# Star Cathedral boss — art, hitboxes, damage and placement, 2026-09-05

Two passes. The first added the boss dormant: original textures, animations and
the red/yellow/pink hitboxes off the reference captures, with no behaviour at
all. The second — everything under "The second pass" below — deleted the red
box, wired the boss up to the damage system in both directions, gave it the
centre readout, and re-measured where it stands relative to its ledge.

Still not implemented: health, death, phases, attacks, projectiles, AI, and the
gold second row the captures show under the blue readout.

**No longer without a reference, from 2026-09-17.** Those are the parts that
cannot be measured off a screenshot, so they get measured off the running
client instead: `sc_boss_recorder.py` is an SBPE plugin that writes the whole
fight — every object, every server event, and the exact motion descriptor
behind every platform orbit, squid chase and bullet — and turns it into a
report. Format, report and what to capture: [`SC_BOSS_RECORDER.md`](SC_BOSS_RECORDER.md).
The recordings it produces are what the phases, the platforms and the
projectiles here should be built from; until one exists, none of that is
implemented.

## Original assets

`game/assets/texture/scboss.m.bpb` is read through the existing BpbLibrary.
`scboss.bosshead`, state 0 (AIR idle, param 0), contains the complete skull,
purple teeth/mouth, green socket shading, lower plates and hanging tendrils.
Its 19 baked frames run at their authored 132 ms spacing, a 2508 ms loop.
Four `scboss.eye` state-0 clips supply the separate green lights (16 frames,
132 ms each, 2112 ms). The lights are positioned against the screenshot;
their frame transforms, opacity and textures remain the BPB's own.

The second screenshot and the movie show this head form without the enormous
`scboss.bossbody` backdrop visible in the first screenshot. That separate form,
the blue flames and beams, pink/red projectiles, orange summons, green combat
effects, damage numbers, platforms and HUD are not added to this dormant boss.
There are no generated or screenshot-derived runtime pixels.

## Calibration and limits

The requested Ironclad ruler is documented in `research/tools/mapkit/README.md`
line 76: approximately 34 x 48 logical, inferred from an earlier 90 x 127
capture against Wildfire. It anchors the initial capture-scale check, but that
source explicitly allows edge bleed. The exact yellow/pink geometry below comes
from the requested BPB records after the ruler rejects the earlier inflated scale.

The pink mouth measures approximately 195 x 227 image pixels in the platform
capture. The BPB gives 149.5 x 174.5 logical, independently fixing the two
capture axes at about 1.304 and 1.301 image pixels per logical pixel. No extra
instance scale belongs on the art. The large yellow BPB rectangle is therefore
its native 162.5 x 221 logical. All twelve
smaller horn rectangles are also loaded directly from the same state, not
reconstructed manually, and follow their authored frame changes.

The enclosing red rectangle measured 240 x 408 logical at local top-left
(-120, -168) relative to the visible mouth centre, reproducing its edges in both
debug captures when the authored pink box supplies the local scale. It is not in
the Spriter box records.

**IT IS NO LONGER BUILT.** USER-CORRECTED: "the red hitbox isnt actually part of
the boss, just a part of it's texture box." It was the actor's texture bounds,
so drawing it and giving it an Area2D was wrong. The measurement is kept here;
nothing in the runtime uses it, and `SCBoss.hitbox()` now returns the union of
the authored boxes instead.

The mouth centre is visually measured at native rig logical (0, -250), so the
head origin is translated by its inverse. The later platform reference places
this mouth at (978, 912.36): 240 logical pixels above the platform lip and about
222 pixels from its left edge. This replaces the initial map-bounds midpoint,
which put the mouth below the platform because the room's bottom is an artificial
pit depth.

The original movie was archived to
`references/sc_boss_animation_2026-09-05.mov`. Both temporary screenshot files
had already expired; their images embedded in the conversation supplied the
first readings above. The later platform capture is archived as
`references/sc_boss_platform_hitboxes_2026-09-05.png`; it supplies the final
placement and independently confirms the BPB box scale. The movie's sampled
frames confirm tendril sway, subtle skull motion and glowing eye animation.
Attack-state timing was not copied into idle.

## Runtime and review

`research/scripts_commented/sc_boss.gd` and its stripped `game/scripts` copy
create a dormant Node2D and fifteen Area2Ds: one red enclosing rectangle plus
fourteen authored pink/yellow rectangles. The authored yellow `BOX_VUL` shapes
are monitorable on the project's enemy-hurtbox layer, so player weapons recognize
the exact BPB hitboxes rather than their enclosing rectangle. The damage receiver
deliberately returns zero and owns no health, reactions, phases or death logic.
The red reference box and pink `BOX_HIT` keep their exact geometry with their
combat roles disabled until contact behavior is implemented.
Leaving SC removes the entire boss; returning creates fresh animation instances.
Set `SCBoss.show_hitboxes = true` in the remote inspector to see the overlay.

`research/tools/sc_boss_probe.tscn` exercises the live map, exact BPB box values,
physics and weapon detection, animation advancement, inactivity and travel cleanup.
`research/tools/sc_boss_shot.tscn` renders the real Godot sprites into standalone
preview images under `research/artifacts/sc_boss` at 0 and 1056 ms, plus hitboxes.
Copy these tools into `game/tools` to run them with the project's autoloads.


## The second pass — damage, contact, the readout, and exact placement

### It is damageable, and it hurts

USER-REQUIRED: "it should produce damage numbers when hit just like any other
damageable thing", and "the boss should also deal 40 bass damage upon contact".

`take_damage()` is now HiveBoss' own: the same signature every weapon reaches
through `DamageRules.deliver`, the same `apply_object_armor` call, the same
`DamageNumber` at the hit position, the same `PlayerStats.record_damage_dealt`
so the DPS readout counts it, and the same `HitFlash` white-out on the sprites.
It still owns no health — the damage accumulates in `damage_taken` and nothing
kills the boss.

Contact damage is 40 BASE, handed to `Player.take_damage` un-mitigated so the
player's own armour rules cut it exactly as they cut every other source. The
contact volume is the rig's own pink `BOX_HIT` — the 149.5 x 174.5 mouth, the
one Hit box Spriter authored on this state — rather than the whole art. There is
no re-damage timer: the player's own i-frames are the cadence, the same way a
Hive bullet resting on the player does not tick every frame.

### The centre readout

USER-REQUIRED: "The boss should have a damage number on its centre just like
hive (should always be blue negative)."

Shape is Hive's `Readout`, reached through the same node rather than re-tuned,
and both captures show exactly that: a large number sitting inside the mouth,
constant across a full second of frames and drifting with the boss's own art, so
it is a readout and not a floating damage number.

Colour is MEASURED off `references/sc_boss_platform_hitboxes_2026-09-05.png`:
the most saturated tenth of the glyph ink medians at **(132, 130, 220)**. The
archived movie reads (105, 101, 175) for the same text; the difference is that
the movie is a YouTube re-encode and the PNG is the direct capture, so the PNG
wins. R and G agree to two counts in both, which says neither reading is picking
up the pink debug box or the purple mouth behind the glyphs.

Negative is the USER's and is the one thing the captures do not show — both read
a positive number. The same thing happened in reverse on Hive, where the user
asked for one colour order and the capture won; here the instruction is explicit
and specific to this boss. The number is the damage the boss has taken, printed
as the negative it did to it: 0, then -247, then -504.

The gold second row under it — "50" in every capture of every run — is NOT
implemented. It is constant across two different runs and two different bosses,
so it is probably the boss's armour, but nothing here can settle that and an
invented number is worse than no number.

### Everything hurts

USER-STATED: "The yellow and pink parts of the boss do damage." So the contact
volume is all fourteen authored boxes — the pink `BOX_HIT` mouth plus the
thirteen yellow `BOX_VUL` shapes — not the mouth alone.

The Spriter distinction still decides which boxes WEAPONS can hit: the yellow
ones, on the enemy-hurtbox layer. It just does not decide what hurts the player.

### All thirteen yellow boxes are present, and this is how that was checked

USER-REPORTED that some looked missing. They are not, and the check is worth
keeping because "count the boxes in a screenshot" is not a reliable way to
settle it.

`scboss.bosshead` state 0 authors **266 boxes over 19 frames — exactly 14 per
frame**, and sampling `active_at()` every 33 ms across the whole 2508 ms loop
returns 14 every single time. There is no frame on which a box drops out, so
nothing can be filtered away by the per-frame activity test. One is the pink
`BOX_HIT`; the other thirteen are the yellow `BOX_VUL` shapes: the big body
plate, four top horns, and two pairs on each side.

`artifacts/sc_boss/boxes_overlaid_on_capture.png` settles it directly: the
build's fourteen boxes drawn in green onto the capture at the fitted 1.3361 px
per logical. Every yellow box in the capture carries an outline and every
outline lands on a yellow box. `tools/sc_box_compare.tscn` renders the same
boxes standalone for side-by-side counting.

**Why the "ear" horns can look unboxed.** USER-REPORTED as missing boxes on "the
ear looking things coming out of its head". The boxes DO NOT MOVE: `tools/
sc_box_static.tscn` compares all 19 frames box by box and they are identical on
every one, while the art's own bounds differ from frame 0 on 18 of those 19. So
the horns extend and retract through the loop and their static boxes stay put,
which on an extended frame leaves art sticking out past its box. That is the
rig's authoring, not a transcription gap -- the capture happens to catch a frame
where the horns are drawn short and sit inside their boxes.

Nowhere else in the set carries boxes either. `scboss.eye` (four instances),
`scboss.tentacle` and `scboss.bossbody` all author zero, and `scboss.bosshead`'s
other six states carry the same fourteen.

### Where the ledge is, EXACTLY — two rulers, one fit

USER-REQUIRED: "the boss should be in the center of the room ... Just move the
boss to the centre with the platform should work", then "Make sure the platform
is in THE EXACT right place relative to the boss. Use the ironclad as a
measuring stick or something from the screenshot".

So the boss's mouth is at `SC_BOUNDS.size.x * 0.5` and the ledge hangs off it,
which is what makes the offset checkable rather than incidental.

The offset is measured off `references/sc_boss_platform_hitboxes_2026-09-05.png`,
which has the boss and the ledge in one frame. Its scale is fitted as
`measured = true * s + stroke` over four equations from two unrelated objects:

| object | drawn | true logical | source |
|---|---|---|---|
| pink `BOX_HIT` width | 202 px | 149.5 | authored, straight out of the BPB |
| pink `BOX_HIT` height | 235 px | 174.5 | authored |
| Ironclad box width | 43 px | 30.6 | MEASURED off a different capture entirely — `MEASUREMENTS.md` |
| Ironclad box height | 58 px | 42.0 | as above |

    s = 1.3361 px per logical px,  stroke = 2.02 px,  every residual < 0.25 px

That is an authored rectangle and a rectangle measured off an unrelated video
agreeing to a quarter of a pixel. The two-point fits taken separately give
1.3200 and 1.3158.

The ledge's art then reads x 1036.5..1757.5, top y 1098.5; the mouth, recovered
from the pink box's stroke-invariant centre, sits at (1322.00, 786.23). So:

    SC_LEDGE_FROM_MOUTH = Rect2(-213.68, 233.72, 538.11, 16.07)

**The 16.07 is the corroboration.** This game's platforms are 16 thick and
nothing in the fit was aimed at that. It also settles, from the other side, a
suspicion the room's own transcription had recorded: the SAME ledge measures
16.88 in the map overlay, so that overlay inflates a 16-unit band by 5% — which
is why `SC_WALL` reads 16.87 rather than 16. `SC_WALL` is left as measured,
since the walls are not in this capture, but the bias is now a measurement.

The ledge's width therefore supersedes the map overlay's 556.99: the same bar is
721 capture px here against 290 overlay px, with the stroke fitted out rather
than assumed. Its TOP in the room is still the overlay's 1152.36 — this capture
fixes the boss on the ledge, not the ledge in the room.

### The ledge, RE-MEASURED off the user's own clean reference

The fit above is sound and the subject was wrong. USER-REPORTED twice that the
platform sat wrong under the boss, with the visible symptom being that the
tendrils hung THROUGH it, and then: "Not the movie. Look at this image."

`sc_boss_platform_hitboxes_2026-09-05.png` is the GENERATOR room — teal backdrop,
tan stone bridge. The archived movie shows this boss's own arena to be somewhere
else entirely: two blue ice ledges with the boss hovering in the GAP between
them. Measuring the bridge said exactly where the bridge is, which is not where
this ledge goes.

The reference actually used is the user's clean frame: the boss and one blue
ledge on a flat background, no HUD and no overlay. Everything in it is read in
units of the LEDGE'S OWN WIDTH — the crispest edges in the frame — and the scale
is then anchored by the one number the rig supplies independently:
`scboss.bosshead` state 0 frame 0 is **386.5 logical tall**.

**The cross-check is what makes it a measurement.** The art's HEIGHT sets the
scale; the art's BOTTOM then falls out at 255.3 logical below the mouth against
the rig's own 257.0 — 0.7%, and nothing in the fit aimed at it. Two earlier
attempts to scale the same image off its art WIDTH disagreed by 18%, because the
grey tendrils spread wider than the white shell and that edge cannot be read.

    ledge width              641.8 logical
    ledge top below mouth    399.1
    clear air under the art  143.8      -- the build had -23, i.e. it overlapped
    mouth left of centre      16.2      -- NOT used, see below

The 16.2 is about nine image px on a 693 px reference, which is the noise floor
of reading that image at all, and the user's own instruction was that the boss
stands in the middle. The ledge is centred on the boss and the reading is
recorded rather than applied.

The thickness is the one thing kept from the bridge capture: 16.07, this game's
own 16 px platform band, which is not a property of which room the bar is in.

**Two consequences, both USER-DECIDED rather than accidental.**

At the default 1280 x 720 render the boss's face sits above the top of the view
while the player stands on the ledge, since the drop is 399 and the camera shows
360 above the player. [V] zooms out. The user's reference is at a wider view than
the default, so this is the geometry being right rather than a placement error.

**And the boss is out of contact reach from the ledge**, which USER-REPORTED as
"the boss mouth still doesnt do damage I can go from under it". The contact code
is fine -- the probe lands a hit and bills 40 through the player's armour -- and
there is simply nothing to overlap:

    lowest authored box (the big plate)     mouth + 134
    lowest art (tendril tips)               mouth + 257
    ledge top                               mouth + 399
    player head, standing on the ledge      mouth + 363
    player head at jump apex (62.8)         mouth + 300

166 logical short even at the top of a jump. A Warp reaches it, but the Warp
grants invulnerability, so that does not register either.

Reaching it would mean either dropping the boss to 170 (standing contact) or 233
(jump contact), and both put the tendrils back through the ledge -- 233 IS the
placement the user rejected for exactly that. Offered as a choice with those
numbers; USER-DECIDED to keep 399 and leave the boss unreachable, to be fought at
range until it has attacks. Nothing about the contact volume was invented to
close the gap.

### Probes

`tools/sc_boss_probe.tscn`, 79 checks, now covers the damage path, the contact
damage and its i-frame cadence, the readout, the absent red box, and every
offset above. `tools/sc_verify.tscn` keeps the room's own transcription and
asserts the 5% overlay bias rather than reconciling it away.
