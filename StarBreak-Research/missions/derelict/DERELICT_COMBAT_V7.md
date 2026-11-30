# Derelict combat and victory pass

2026-11-15. Builds on [V6](DERELICT_COMBAT_V6.md) and the calibration in
[the V3 art study](DERELICT_ART_PASS_V3.md). Installed in the local macOS debug
library and original-client compatibility module. Other native targets need a
rebuild; this pass has not been deployed remotely.

## Play

Restart `Preview Derelict Graybox.command` and choose Singleplayer. The normal
route is unchanged. Inspection arrivals:

- `/map derelict_run@approach@turrets`: pre-boss defenses and dense enemies.
- `/map derelict_run@boss@combat`: Custodian arena.

Use `/godmode on` for inspection. `/kill` walks through the boss's vulnerable
modules automatically; `/kill off` stops it. A fresh mission with these tools
disabled is required to assess the difficulty target above EGY/ETL.

## Defenses and blocking

Command Lockdown has exactly 12 wall turrets and the boss arena exactly 16.
Their mounts are distributed between ceiling, floor and side walls; each
mount's type is chosen independently from the run seed and retained on
revisits. Placement requires a real solid backing, clear muzzle and room for
the hardware, avoiding arrivals, enemies and other turrets.

| Type | Original art | Bullet behavior |
| --- | --- | --- |
| Normal | Cyan twin barrel, separate fixed wall plate | Pivots toward targets, locks its telegraphed firing direction, fires three triple volleys at 480 logical px/s |
| Seeking | Amber tracking lens and launcher | Two shots at 400 logical px/s, limited turning for 1.6 s, then coasts |

Both have a 1.1 s warning and staggered firing. Boss-room turrets activate with
the encounter and stop at reactor death. They have 2,400 HP / 25 armor and
retain all 13 death frames, played in 462 ms. Normal barrels use 72 angles at
5-degree intervals; the mounting plate never rotates.

Pre-boss NPCs are exactly three times that seed's previous successful roster:
42–45 instead of 14–15. Extra actors use reachable clear navigation cells and
grounded units settle on actual surfaces, with initial separation. Sixteen
checked seeds produced counts
`45,42,45,45,42,42,45,42,42,42,42,42,45,45,42,45`.

All living Derelict mobs, turrets and boss parts have physical wall bodies
(`terraintype=1`, `blocktype=1`). They stop movement, warps and penetrating
shots. Godot damageable walls also participate in the player-shot collision
layer so a blocking body remains damageable. Boss invulnerability still
depends on the encounter stage. Corpses lose solidity immediately. Every
Derelict enemy death retains its existing frame count and plays in half the
previous duration.

## Custodian and victory

The core has 150,000 base HP; head 90,000 and each arm 45,000, for 330,000
total. Existing multiplayer scaling remains. The four stages remain arms,
head, reactor and a moving meltdown below 30% reactor health.

The replacement arms have compact shoulder bearings, continuous upper arms,
elbow joints and forearms, with a fist on the left and cannon on the right.
Shoulders stay anchored while attached. Broken arms can still become
independent orbiting guns. Full rig clips retain 28 idle, 31 charge and 30
attack poses. The 23-pose breakup takes 759 ms.

Recurring boss tips were removed. The opening name remains; attack/floor
warnings are visual. Reactor death immediately clears hostile bullets,
disables traps and retires remaining mobs. Victory then follows this timeline:

1. Native `ScreenFlash`: 90 ms rise to white, 550 ms fully white, 1,300 ms fade.
2. At 250 ms, the chest is prepared behind the whiteout. Its location uses the
   reactor's final x and the actual main-deck collision surface. It no longer
   inherits the ETL reward coordinates from its shared loot pool.
3. At 1,940 ms, the exit unlocks and the Derelict completion screen opens.
   The chest has already landed. The original client uses native fonts,
   dialog widgets and Continue; the Godot preview uses its completion layer.

The custom completion screen does not award an unrelated retail zone's deed
or show another mission's outro. Loot still uses the established ETL pool.

## Real-client references and original assets

One logical pixel is two native client pixels / 512 mp. The retained actual
EFF, EUB and ETL room captures in `research/artifacts/derelict/reference-study/`
were consulted for environment scale and placement. These are client captures,
not evidence of the original server's generation rules.

- Original `hulk.bossgunturret` BPB: 80 × 80 logical body, 10 idle frames /
  1,320 ms, 13 death frames / 924 ms. New mounts use an inferred compact
  48 × 48 logical body, matching the mission's fixture scale, with those full
  frame counts. Death duration is deliberately halved.
- Original `dumb.boss` BPB: idle 28 / 4,620 ms; charge 31 / 1,980 ms;
  attack 30 / 1,980 ms; death 23 / 1,518 ms. These calibrate the rig timing,
  with the requested half-time breakup.
- EGY projectile speeds in `egy_projectile.gd` and `EGY_HANDBOOK.md` reach
  approximately 305 logical px/s for accelerating rockets; 400/480 exceed
  that measured gameplay baseline.
- Retained EFC `cave.kingnative` recipe, floor7 of
  `20261021-165348-223683000-14717`: 30,720 × 48,640 mp (60 × 95 logical),
  blocktype 1, owner type 2. It does **not** specify terrain type 1. Physical
  wall bodies here are the user's stronger Derelict rule, not an assertion
  about the original monster's server physics.
- Chest dimensions remain the existing measured base-chest 24 × 21 logical
  pixels (`mission_chest.gd`). Position is inferred from Derelict's actual
  floor geometry, not copied from a retail room.
- Native Mac `GeneralUpdate_ScreenFlash` parser at `0x1001534c5` requires
  colour field 4 as **fixed32**, tag `0x25`; the retained storage-type schema
  omitted that wire override. `fullrun_pb.cpp` now supplies it. The existing
  original-client flash renderer handles the effect, without extra textures
  or particle simulation.

Turrets and arm sources were generated with the built-in image-generation
tool. All pixels are original; retail art supplied measurements and style
reference only. Sources and exact prompts:
`game/assets/derelict/combat-v7/`. Runtime sheets:
`game/assets/derelict/scene-v3/pieces/`. Packing/pose exporter:
`research/tools/derelict/build_combat_v7.py`. Run it after V6 if rebuilding all
art, since it also updates V6's death-duration manifest.

## Verification

- Combat state machine and whiteout timing: 87/87 checks.
- Sixteen-seed counts, guidance, pivoting, full death frames and physical
  blocking: 195/195 checks.
- Actual Godot room victory integration, full-viewport flash, landing before
  reveal, duplicate reward prevention and completion dismissal: 10/10.
- Playable room physics / transport: 138/138.
- Procedural generation across 16 seeds: 149/149.
- Floor pockets, seams and platform clearance: 9 Python tests.
- Native protocol vectors, including the fixed32 flash colour: 2,339/2,339.

Logs are under `builds/derelict-*-v7.log`. The real-client review script is
`research/tools/ui-scripts/derelict-victory-v7.txt`; earlier turret/arm review
is `derelict-wall-v7.txt`.

Final native run: `builds/verification/native-play/20261115-165700-12308/`.
Its actual completed frames show fully white world rendering, the Derelict
completion dialog, dismissal and the chest on the main floor. Native HUD
remains visible over the client's standard flash. Server log confirms chest
landing at logical `(1777,832)` **before** `RETAIL_BOSS_DEFEATED`; client log
confirms the completion and Continue button, with no protobuf parse errors.
The `/kill` stage timing varies, so capture labels are inspection checkpoints,
not assertions about which millisecond the core dies. Exported inspection
PNGs are in `builds/derelict-graybox/`, including
`custodian-whiteout-peak-v7.png`, `derelict-mission-complete-v7.png` and
`derelict-reward-on-floor-v7.png`.

Earlier native turret/pivot/arms review:
`builds/verification/native-play/20261115-163903-5999/`. This was before the
whiteout/reward changes. Sources, native builds and Godot checks are current;
balance still needs the player's review.
