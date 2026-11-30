# Quaestor capture

Quaestor is implemented from the September 30 live capture and the decompiled Hammer/HammerBomb mechanics. The capture is archived in `references/quaestor_capture_20260930/`. Adjudicator remains outside this request; the Quaestor itself uses the client animation family named `adjudicator`.

The user's screenshot gives **80–140 melee damage**, **4 Plinks**, and these modifiers: **+1 Plink, maximum two; Speed +20%, maximum one; Armor Piercing; Knockback Resist +50%, maximum one** (USER-STATED). USER-STATED (2026-10-03): each Plinks modifier is +2 and two can be applied, so four stock plinks become six with one and eight with two (`/give quaestor plinks plinks`); the captured item's single `NUMSUBS 2` entry is one such modifier. Do not substitute these melee values for projectile damage.

## Installed recorder

`research/tools/sbpe/quaestor_capture.py` is a standalone Python 3.6 file, copied into `~/Downloads/sbpe-windows-1.7.0/plugins/quaestor_capture.py`. Its SBPE configuration is enabled; `ironclad_capture` is disabled to avoid duplicate capture. The older file remains available.

It records automatically on Ironclad input. Output goes to `quaestor_captures/` inside the SBPE folder. After 45 seconds without input, disconnect, or changing shell, it writes a compressed JSONL recording, a text summary, a digest, texture metadata and PNG crops. F7 adds a numbered mark.

## Capture sequence

1. Equip Quaestor. Open inventory and hover its tooltip; open the Character page briefly. Keep the first recording stock if possible.
2. Face right and perform Main; Up+Main; Down+Main; Down+Right+Main on the ground. In the air perform Main, Up+Main and Down+Main. Hold aim before pressing Main.
3. Repeat facing left. Allow each volley to finish in open space, and repeat against terrain and the training dummy. Include an air swing that lands before it finishes.
4. Record modified versions separately: one and two Plinks, Speed, Armor Piercing, Knockback Resist. The recorder saves both base descriptions and applied boosts.
5. Optionally equip the upgraded Mantlets, hover their tooltips, charge in each direction, and crouch-block enemy shots with Reflect equipped.
6. Stop input for 45 seconds to close the recording. Send the whole output folder, including texture crops.

## Evidence recorded

The recorder reads item aaid, imagemap, subobject count, sound, damage generators, modifier boosts and every object description. It records HammerAction timing, full pose, facing, each rig frame, damage boxes, vulnerability boxes, shields and emit points. HammerBomb objects include their projectile and optional explosion descriptions, movement properties, per-frame positions, velocities, lifetime and hit targets. Texture extraction covers every observed rig and projectile state.

The digest's `hammer_projectiles` section preserves complete observed paths, spawn records, first-reading delay, disappearance, displacement and hits. A disappearance is an observation, not proof that the natural lifetime elapsed; an unfinished path keeps its end unknown.

## Source findings

DECOMPILED `Hammer::doUse` selects the item's aaid through the full-pose fallback table. Emit points and `numsubs + numSubsBoost` create the projectile volley. The HammerBomb branch uses 25% of the hammer damage generator; the capture confirms Quaestor selects this branch. The Hammer implementation also supports a different WaveSeed branch selected by other item data.

DECOMPILED `HammerBomb::setMovement` seeds PRNG from objId. Launch angle is `(emitAngle + 360 + next % jitter - jitter/2) % 360`. Initial velocities are `safeCos(angle, speed) << 8` and `safeSin(angle, speed) << 8`; vertical acceleration is the projectile description's accel. The new capture measures speed 200, jitter 30, vertical acceleration 120, lifetime 1000 ms and collision dimensions 20 × 20 client pixels (10 × 10 logical pixels). `HammerBomb::onDestroy` creates an optional Explosion using obj[2]'s dimensions, lifetime and art.

The bundled heavy rig includes a weapon map named `adjudicator2` and related projectile/effect/loot assets. The capture confirms Quaestor imagemap `adjudicator2`, aaid `adjudicator`, projectile vid `adjudicator2b`, burst `adjudicator2x`, impact `adjudicator2fx` and loot `loot-adjudicator2`. Its authored damage boxes and vulnerability boxes must be read independently: a larger hammer damage box does not imply a larger player vulnerability box.

## Validation

The installed recorder matches the repository copy. Python 3.6 syntax and offline HammerBomb path extraction passed. Live recording supplied 54 HammerAction swings, 288 HammerBomb objects and 288 explosions. The original digest omitted HammerBomb tracks because the summarizer read the outer record instead of its `data` payload; this is fixed in the plugin and the archived digest has been regenerated. The raw capture was complete.

## Measured implementation

The captured Quaestor is a modified item: Speed +20, Plinks +2, Extra Hit +1 and Knockback Resist +50 (MEASURED: its recorded boosts `numSubsBoost 2, speedBoost 20, extraHitBoost 1` and statboosts `SPEED 20, NUMSUBS 2, EXTRAHIT 1, KNOCKBACKRESIST 50`; USER-STATED 2026-09-30: "speed, extra hit, +2 plinks, knock back resistance"). Every number in the build comes from the item's base description (damage 80–140, four plinks, obj[1] speed 200), which the client keeps apart from the boosts. Each modifier is then applied the way the source applies it:

- Speed: `Hammer::doUse` passes `100 - speedBoost` (80) as the swing's animation speed, so the swing takes 80% of its clip time. The capture agrees: 461–487 ms swings against 594 × 0.8 = 475 ms.
- +2 Plinks: the volley is `numsubs + numSubsBoost` (4 + 2 = 6).
- Extra Hit: `HammerAction::handleHit` sets `hit_ = t + 20`; `HammerAction::update` then clears the damaged set once per rank (DECOMPILED).
- Knockback Resist: a character stat; it changes nothing the capture measured.

Effective damage generators include the player's other stats; the implementation derives them at runtime instead of baking in the captured boosted damage. NUMSUBS +2 is a single recorded statboost entry alongside three others, so its two ranks occupy one modifier entry.

Stock swings use heavy states 39–45 and all authored HIT, VUL and SHIELD boxes. Duration is 594 ms, except horizontal crouch 462 ms. Speed shortens duration to 80%, hence 475.2 or 369.6 ms. Ground movement and facing lock; air movement and landing transitions use the existing HammerAction rules. Extra Hit clears the damaged-target set 20 ms after a hit, allowing one additional melee hit.

| Swing | Heavy state | Emit time in clip | Emit position in logical px | Angle facing right |
|---|---:|---:|---|---:|
| Air overhead | 39 | 264 ms | (69, −1.5) | 102° |
| Air up | 40 | 264 ms | (−60.5, −1) | 80° |
| Air down | 41 | 264 ms | (49.5, −20.5) | 320° |
| Ground overhead | 42 | 330 ms | (69.5, −6) | 270° |
| Ground up | 43 | 264 ms | (−60, 19.5) | 80° |
| Horizontal crouch | 44 | none | none | none |
| Crouch down | 45 | 198 ms | (58.5, −6) | 320° |

These are MEASURED rig values. Clip time advances faster with Speed; its real emit delay is 80% of the table value. Facing left mirrors the point and uses `540 - angle`. Landing before emission chooses the landing clip's emit point/time. The horizontal crouch swipe does not make plinks. A prepared volley emits once, with its first object's `pc.ironclad.adjparticle` sound.

Each projectile samples `PRNG(objId).next() % 30 - 15` degrees (−15 through +14). Its initial velocity is `(safeCos(angle,200), safeSin(angle,200)) << 8`, with constant horizontal velocity and vertical acceleration 120. Source `WorldObject::addTime` uses frame dt: horizontal displacement is `(vx >> 8) * dt`; accelerated vertical displacement is C integer division `(((oldVy + newVy) >> 8) * dt) / 2`, with newVy clamped to ±50000. Shifting before multiplying and truncating division toward zero reproduce the captured trajectory readings. This differs from the existing Rocket integrator, so HammerPlink overrides the motion hook.

The projectile does 25% of the full hammer damage generator. On a hit, terrain collision or expiry it makes a centered 30 × 30 logical-pixel explosion, lifetime 300 ms, with the same damage generator. The recorded explosion rotates around its center with facing 0. Both projectiles and explosions use bundled assets. Source `setEmitPosition` clamps the authored emit against solid terrain between the player and the point, X then Y; the Godot implementation queries rectangular solid blockers, excluding one-way platforms for that spawn adjustment.

`game/tools/ironclad_verify.tscn` now passes 227 checks. Quaestor checks include all seven pose selections, 282 fresh launch velocities, 64 independent raw-capture trajectory readings, stock versus captured modifiers, tooltip/art, delayed four-plink emission, centered burst damage, the non-emitting crouch swipe, faster swing duration and two melee hits with Extra Hit. The six projectiles first observed after 23 ms are excluded from launch-velocity comparison because their recorded velocity has already changed. Live damage on an enemy was not recorded; the damage scaling is DECOMPILED and corroborated by the recorded projectile/melee generator ratio.

Plinks burst on one-way platforms (layer 2, such as the EGY ship's ledges) when they come down onto the platform's top, and pass up through them from below (USER-REPORTED 2026-10-03: they flew through the ship's ledges). Solid terrain stops them from any side as before.

Grounded up-arrow swings have a gameplay correction (2026-10-19): their authored 80° emit aims downward from below the player's feet. The spawn clamp leaves 0.05 px of floor clearance and this swing launches at 280° before facing mirroring and seeded spread. This lets the plinks fly upward instead of tunneling through the floor or immediately bursting at the player's feet. The table above records the original rig angle; other swing angles and projectile integration retain their recorded values. Regression checks hold up+attack facing both directions and require all four plinks to launch upward, remain above the floor, fly for at least 200 ms and rise above the player.

Use `/give quaestor` for stock, `/give quaestor plinks speed extra hit knockback resist` for the captured combination, `/give quaestor plinks plinks` for eight plinks, or `/give quaestor armor piercing` for that modifier.
