# Ironclad mechanics and item research

This document records the Ironclad implementation and the evidence behind it as of September 30, 2026. The shell uses the bundled heavy rig, its authored boxes and separate control logic. It starts in shell storage bay two with Sledge, Kyeser and Mantlet. Quaestor is implemented from the September 30 capture, including its distinct swing boxes and HammerBomb projectiles.

MEASURED means a live-client field or behavior from the archived captures. DECOMPILED means client logic recovered from `~/Downloads/mvmmoclient.exe.c`. USER-STATED means the supplied screenshots or user instructions. COMMUNITY means an external registry or previously established community value. INFERRED and PLACEHOLDER identify values that need confirmation. The source supplies mechanics; per-item descriptions are loaded at runtime and cannot be reconstructed from the source alone.

## Evidence and units

The original recordings are archived under `references/ironclad_capture_20260929/` and `references/ironclad_capture_20260930/`. They include raw JSONL, digests, texture crops and rig data. The first recording supplied the stock shell and kit; the second supplied directed Kyeser launches, Locust and Overloaded Boosters. The user supplied item screenshots in this conversation. Their visible stats are transcribed below; their macOS temporary files had expired before archival, so the images are not saved in the repository.

Positions use 512 mPixels per logical pixel and 256 per client pixel. Velocity uses 131.072 client units per logical pixel per second. Acceleration is velocity units per millisecond. Rig coordinates are client pixels relative to the feet; Godot halves them. Client movement integrates each millisecond using the old and new velocities. Keep raw integers when comparing captures; image scale is not a replacement for those fields.

## Shell stats and collision

MEASURED stock collision is 30 × 42 logical pixels in every pose, including crouch. The shell's base stats are HP 100, ammo 4, damage bonus 0%, armor 0, displayed speed 16, displayed jump 20, critical chance 0%, critical multiplier 1.4, air jumps 0 and knockback resistance 0%. Mantlet supplies the Status window's additional armor 2. Movement acceleration is instant; gravity is 86 client units/ms. The shell has one air mobility use per landing.

| Stat | Boost slots | Per slot | Stock base |
|---|---:|---:|---:|
| HP | 5 | 2 | 100 |
| Ammo | 1 | 1 | 4 |
| Damage bonus | 5 | 2% | 0% |
| Armor | 6 | 1 | 0 |
| Speed | 4 | 1 | 16 |
| Jump | 4 | 1 | 20 |
| Critical chance | 3 | 0.25% | 0% |
| Critical multiplier | 2 | 0.2 | 1.4 |

All table values are MEASURED. MK progression has HP 100–150, ammo 4–9, damage bonus 0–50%, armor 0–30, raw walk speed 66–86, raw jump speed 170–190, crit chance 0–375 basis points and crit multiplier 140–340 percent. Displayed speed subtracts 50; displayed jump subtracts 150.

## Animation and controls

MEASURED full pose is `posev * 11 + pose`. AIR is 1, rising is 3, stand 4, walk 5 and crouch 7. Normal posev is 0, up 1 and down 2. The captured fallback lists and transition maps are encoded in `ironclad_pose.gd`; a missing pose follows the client fallback sequence rather than selecting an approximate animation.

Down on terrain crouches and stops walking. Down alone retains horizontal facing; Down with Left/Right selects crouch-down. Up aims upward. Down in the air selects air-down. Up and Down together return to normal aiming. Turning within crouch restarts the crouch transition. These rules are DECOMPILED and corroborated by capture.

The heavy rig has airborne loop 1, rising-to-air transition 2, Booster 3, rising 4, idle 5, crouch 6, run 8, crouch transitions 9–14, hurt 15 and death 16. Mantlet uses start 17, airborne charge 18, ground charge 19, hit 21 and end 22. Sledge uses seven distinct complete animations: air 23, air-up 24, air-down 25, stand 26, ground-up 27, horizontal crouch 28 and crouch-down 29. The seven animations represent the user-described five swing types across ground and air poses.

MEASURED Sledge deals 30–50 damage. Each swing lasts 594 ms except horizontal crouch, which lasts 462 ms. Ground swings stop horizontal movement; airborne swings retain air control. Facing is locked. Landing during a swing selects the new pose's clip at the same action time. A fresh Main press is required for another swing. Every frame uses its authored damage and vulnerability boxes; shield boxes are separate. The impact effect's first state is INFERRED because the original Home capture did not land hits.

## Crouch shield and Mantlet

DECOMPILED box ids are vulnerability 0, damage 1 and shield 2. Damage uses the displayed rig's vulnerability boxes, falling back to the physical collision rectangle if there are none. Damage checking precedes shield removal. The shield removes an enemy projectile only when it overlaps an active shield box and its removetype contains bit 2. Swing frames lacking shields expose the player naturally.

MEASURED blockable SC families are SSHOT, DSHOT, RSHOT, PLINKOS and BOMB. MEASURED EGY families are SGMBULLET, SSHOT, SMISSILE, GRENADE, DRONEBOMB, CSBULLET, SCATTER, BOSSMISSILE and GRENADEX. Hive blocking is INFERRED. Blocked shots use their generic destroy animation when no shield-specific one exists; suppressing their normal child explosion remains INFERRED.

DECOMPILED Mantlet activates on a ground Special+direction press. It accelerates through SPECIALSTART for its movetime, then loops SPECIAL. Release or direction changes end through SPECIALEND and doubled deceleration. A charge hit uses SPECIALHIT, half-speed backward movement and vertical velocity −30720 until landing. USER-STATED (2026-10-03): the player can boost straight out of that hop, so a Jump press during it ends the hop and uses the Mobility item in the same press; the decompiled ShieldBashAction alone would keep the hop until landing. Stock speed 140, acceleration 40, movetime 400 ms, damage 30–50 and armor +2 are MEASURED; live Mantlet charges still need recording.

DECOMPILED drop-through (`PlayerCharacter::doInput` -> `tryJump`): Down + Jump on a one-way ledge (terraintype 2) detaches the player 1 unit down. A running action lets it only when it can go to the air (`canTransToAir`) or a jump cancels it. ShieldBashAction sets canTransToAir and not jumpCancels, and its input handler passes the press on while SPECIALSTART and SPECIALEND play, so the Mantlet drops through a ledge there and carries on in the air; during SPECIAL the handler takes the Jump press itself. USER-REPORTED (2026-10-03): "not being able to drop down through a platform at the start of a dash"; `tools/ironclad_inventory_drop_probe.tscn`.

| Special | Damage | Armor |
|---|---:|---:|
| Mantlet | 30–50 | +2 |
| Relentless Mantlet | 40–60 | +4 |
| Fortified Mantlet | 55–70 | +8 |
| Banded Mantlet | 65–85 | +12 |
| Annealed Mantlet | 80–95 | +16 |
| Eternal Mantlet | 90–110 | +20 |

Upgrade values are USER-STATED from the screenshot. Each upgrade uses base speed 140 and acceleration 40. The shared modifier column lists Speed 180, Acceleration 80, Knockback Resist +50% once and Reflect. Speed and acceleration represent modified totals, hence +40 each. Upgrade movetime 400 ms is INFERRED from the shared family. Loot icons are visually matched to the user screenshot: Mantlet = `loot-mantlet` (green/pink), Relentless = `loot-rmantlet` (orange), Fortified = `loot-mantlet2` (pink/cyan), Banded = `loot-mantlet3` (yellow/teal), Annealed = `loot-mantlet4` (purple), Eternal = `loot-mantlet5` (upright gold/red). Inventory and ground art share these confirmed mappings. The heavy rig contains no separate Mantlet character maps, so equipped upgrades share its authored shield animation.

DECOMPILED Reflect creates a `shieldb` bullet on a successful removable-shot block: 20 × 20 client pixels, 2000 ms lifetime, speed 80 and 25% of the equipped shield damage generator. Its angle is `540 - incomingAngle + PRNG.nextBetween(-20,20)`, with the upper bound excluded. Spread seeds use the replica's instance id because original client object ids are unavailable (INFERRED identity). Spawn placement uses the replica shot center (INFERRED placement). Reflection is tested through an actual shield pass.

## Kyeser, Swarmer and Locust

MEASURED Kyeser aiming matches all 13 recorded launches. It uses the current rig POS point angle, offset −8 degrees for up and +8 for down, mirrored when facing left. Facing and posev come from the beginning of the input step. Fixed-point safeSin/safeCos produce truncated integer accelerations. Pressing aim and Secondary simultaneously can therefore use the previous aim. The slight visual waver is the missile's own animation; stock motion is not a sinusoidal path.

| Secondary | Hit damage | Burst damage | Missiles | Jitter |
|---|---:|---:|---:|---:|
| Kyeser | 30–50 | 40–80 | 1 | 0 |
| Swarmer | 10–30 | 40–80 | 5 | 160 inferred |
| Locust | 15–45 | 50–100 | 7 | 160 |

Kyeser and Locust are MEASURED. Swarmer damages/count are USER-STATED; its shared motion parameters are INFERRED from the user's same-function description and Locust record. All use acceleration 40, lifetime 2000 ms and cooldown 500 ms. Kyeser collision is 10 × 10 logical pixels and burst 25 × 25; Locust/Swarmer use 8 × 8 and 20 × 20. Bursts live 700 ms. One ammo is consumed per volley outside unlimited-ammo conditions.

DECOMPILED rocket jitter uses xorshift128 seeded by object id. Horizontal acceleration gains `next % (jitter/10)`. With `j = next % jitter - jitter/2`, initial vertical velocity is `j*256` and vertical acceleration loses C integer division `2*j/3`. Velocity is capped at ±50000 per axis. Spread consequently produces curved trajectories rather than evenly spaced launch angles. Seeking evaluates every 51 ms, searches a 300 × 150 logical-pixel region ahead, chooses the least vertical gap and sets vertical acceleration to +20, −20 or 0 according to target angle. Trisected produces three explosions about 100 ms apart on a ring, 120 degrees apart, with seeded initial angle and radius three quarters of burst width.

USER-STATED modifiers are Acceleration once (DECOMPILED `obj[0].accel + accelBoost`; USER-STATED 2026-10-03 the modified total is 80, so +40), Missiles +2 twice, Armor Piercing, Max Ammo +1 twice, Seeking and Trisected. Locust reaches 11 missiles; Swarmer reaches 9. Armor Piercing bypasses all armor. The general item system permits four weighted modifier steps. Smoke cadence is INFERRED at 50 ms. USER-STATED (2026-10-03): rocket missiles and their bursts draw over the player and the lizards (z 203/202 against the player's 201); Quaestor plinks keep z 20.

## Boosters and other equipment

DECOMPILED Boosters activate on a Jump press when an ordinary jump fails, with no action running and an air mobility use available. They work in the air, allow facing changes and air movement, end on landing or expiry, and cancel on Jump release or Main/Secondary press. The cancelling attack is then processed normally. Air uses refill on landing.

DECOMPILED: the client's inventory key (and the character screen's) sends `WorldClient::setInput(0)` before toggling the window, letting go of every key. Opening the inventory therefore ends the crouch and its shield and levels the aim (USER-REPORTED 2026-10-03: "IC can shield with inventory open"). USER-STATED the same day: a boost carries on with the inventory open, to its time or a landing, although BoosterAction's handler would end it on that Jump let-go. Swings and the Mantlet still end.

DECOMPILED hits: the player's damage handler cancels the running action only when it is a HomeAction (`homeCountdown() >= 0`). Every other action, a boost, a Mantlet charge or a Sledge/Quaestor swing included (USER-STATED 2026-10-05 for swings, and the Quaestor's pending plinks still leave), ends only through the knockback HitAction, which is skipped at 100 knockback resist or more (its clip runs at `100 - resist` percent of its length). USER-REPORTED (2026-10-03): a hit ended a boost even at full resist; fixed.

MEASURED Overloaded Boosters use heavy state 3, lifetime 750 ms, acceleration −600 and speed −150, which sets the velocity cap to −38400 units (−292.96875 logical px/s). Source update order applies ordinary movement/physics before BoosterAction's velocity update. The recorded 16 ms step confirms gravity then boost: `13146 + 86*16 - 600*16 = 4922`. Keep this ordering when changing physics.

Plain Boosters have no measured description. Their current weaker values 750 ms, −300 acceleration and −75 speed are explicitly PLACEHOLDER, guided only by the user saying they are much weaker. USER-STATED equipment modifiers are Armor +5, Movement Speed +5 and Jump Height +5, each once. Both booster items use bundled loot and are available to Ironclad/Fabricator.

Santa uses heavy's existing `xmas` map. Frenzied Berserker is usable by Ironclad per user instruction. The Hive death freeze was traced to the kit retaining its hurt timer after player death cleared the general hurt flag. Death now resets the kit; a stale-hurt guard also clears it when normal Ironclad physics resumes. The 600 ms hurt lock is COMMUNITY rather than a measured capture value.

## Quaestor capture and implementation boundary

USER-STATED Quaestor has 80–140 damage, four Plinks, two possible Plinks modifiers of +2 each (eight plinks at most; corrected 2026-10-03), Speed +20% once, Armor Piercing and Knockback Resist +50% once. Its larger boxes come from its own rig clips. DECOMPILED mechanics supply HammerBomb volleys, seeded angle jitter, fixed-point initial velocity, vertical acceleration and destruction explosions. The September 30 capture supplies the MEASURED projectile descriptions: speed 200, jitter 30, vertical acceleration 120, 1000 ms lifetime, 10 × 10 logical-pixel collision, and a 30 × 30 burst lasting 300 ms. Heavy 39–45 supply the swings and emit points. Extra Hit is also confirmed on the captured item. See [Quaestor results](QUAESTOR_CAPTURE.md) for the measured values, source arithmetic and implementation. Adjudicator is excluded from the requested implementation.

USER-REPORTED (2026-10-05): "plinks from the ironclad quaestor shouldn't explode inside of the generator if u hit the generator with quaestor directly, the plinks should spawn outside of the generator". The emit clamp stops at the player's own edge, so a player standing inside an armed generator (one that turned solid around them, which they may now clip out of) emitted plinks inside it. `IroncladKit._out_of_generators` moves a plink that would start in an armed generator past the face the swing faces when the player is inside it, otherwise to the face toward the player; `game/tools/egy_generator_clip_probe.tscn` swings beside, jumping and inside.

## Code and validation

`ironclad_kit.gd` controls poses, swings, Mantlet, Boosters and blocking. `ironclad_pose.gd` holds captured clip selection tables. `rocket_missile.gd` and `client_math.gd` implement rocket motion and source arithmetic. `player_hurt.gd` and `shield_block.gd` connect enemy damage and blocking. Item definitions and modifiers live in `item_database.gd` and `item_data.gd`; bundled visuals are registered in `bpb_content_registry.gd`. Storage/loadout migration is in `player_stats.gd`; animation and cosmetics are in `shell_animator.gd`.

The current Ironclad suite passes 254 checks (2026-10-03: Booster flight, hits at full resist during a boost or charge, boosting out of the Mantlet hop, plinks on one-way platforms, draw order, the Plinks and Acceleration modifiers), including existing swings, rockets and shield behavior, upgraded Mantlet values and command parsing, plus real Reflect creation, damage scaling, collision size and direction. The new Quaestor recorder passes Python 3.6 syntax and offline path extraction; live Quaestor recording has supplied 54 swings and 288 projectile/burst pairs. These results do not establish the unknown runtime item values or validate the placeholder plain Booster stats. Changes remain local and uncommitted.
