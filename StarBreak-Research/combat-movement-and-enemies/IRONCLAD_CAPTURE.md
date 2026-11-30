# Ironclad capture

`research/tools/sbpe/ironclad_capture.py` (v1.0.0, 2026-09-29) is one
self-contained, read-only SBPE plugin that records everything the recreation
needs to build the **Ironclad** and its stock kit (Sledge, Kyeser, Mantlet):

- the shell;
- every worn item;
- the `heavy` rig and the client's own pose-to-animation tables;
- every frame of play: the character, its current boxes, the objects it
  makes, the enemy shots near it, damage dealt and taken;
- the textures all of it is drawn with.

It is installed, byte-identical, in the user's
`sbpe-windows-1.7.0/plugins/`. It records only while the local shell is an
Ironclad (`only_ironclad`), so it can stay enabled.

## What to do

Play the Ironclad with the stock kit. The bottom-right line reads
`IRON cap: waiting for input` and switches to
`IRON REC ... | swings N missiles N charges N blocks N` on the first key. If it
ends with an orange `open C once`, open the Character page for a second. F7
drops a numbered mark into the file.

Do these in Home or Eschaton, next to the training dummy:

1. **Stats.** Open the Character page (C) for a second, then the Inventory
   (I). The plugin reads the shown numbers against the internal ones.
2. **Movement.** Walk right and left and stop. Do three full jumps and three
   short hops. Walk off a ledge.
3. **The shield.**
   - Hold Down for 2 s facing right, then facing left.
   - Hold Down+Right, then Down+Left, for 2 s each (the down-diagonal crouch).
   - While holding Down, tap Left and Right to turn inside the crouch.
   - Try to walk while holding Down.
4. **The hammer.** Do each swing three times facing right and three times
   facing left, first in open space, then into the dummy (at the edge of
   reach and close):
   - Main, standing (overhead);
   - Up+Main, standing;
   - Down+Main, standing (the horizontal swipe);
   - Down+Right/Left+Main, standing (the underhand);
   - Main in the air;
   - Up+Main in the air;
   - Down+Main in the air (the air underhand).

   Also:
   - hold the opposite arrow during a swing (the move/turn lock);
   - jump during a standing swing;
   - start an air swing low so it lands mid-swing;
   - hold Main to see whether it repeats.
5. **The Kyeser.** Face right, then left. Fire Secondary, Up+Secondary and
   Down+Secondary standing, then the same three in the air, then crouched.
   Also fire it during a hammer swing and during a Mantlet charge. Let each
   missile fly until it bursts: in open air, against a wall, on the floor and
   on the dummy. Fire until the ammo is gone, then wait 10 s.
6. **The Mantlet (Special).** On the ground, both ways:
   - hold for 2 s and release;
   - tap it;
   - press the other arrow mid-charge;
   - jump mid-charge;
   - charge into the dummy;
   - charge into a wall;
   - try it in the air.
7. **Enemy shots.** In any mission room with shooters:
   - hold Down facing the shots for a dozen blocks;
   - hold Down+toward them;
   - crouch facing away from them;
   - let a few hit you standing;
   - Down+Main (the swipe) while shots arrive;
   - charge into shots.

Wait for `IRON cap: saved` (45 s after the last input), or leave the world.
Several short files are fine. **Send the whole `ironclad_captures/` folder**:
each `iron_*.jsonl.gz` plus its `.summary.txt`, `.digest.json`,
`.textures.json` and `.textures/`.

## What is recorded

Positions are the client's mPixel (512 per logical px). Time is its sub-world
clock in ms. Rig boxes and points are client px from the feet centre.

| record | when | what |
|---|---|---|
| `hdr`, `world`, `end` | per file / segment | units, options, zone, gravity, `movemult`, `invultime` |
| `symbols` | once | the TextureManager address, and the client's pose fallback table `pose::getFullPoseList` (read through SBPE's `symquery`, validated, cached in `ironclad_symbol_cache.json`) |
| `shell` | on any change | `CharacterDescription`: `w`, `h`, the per-MK tables, `walkaccel`, `airaccel`, `lockfacingincrouch`, sounds, starting items. Also every `StatVal`, `knockbackResist`, air counts, accelerations, the image map, the worn items (description, `obj[]` with has-bits, boosts, flags, stat boosts, runtime state) and the server's `CharacterProperties` |
| `rig` | once per rig | every animation's vul/hit/**shield** boxes and points, `animMap` and `transMap`, for the character and for every object it makes |
| `page`, `look` | on change | the Character page and Inventory text; the character's vid, image map and draw mods |
| `p` | every frame something happens | position, velocity, walk target, what it stands on, pose, facing, full pose, `posetime`, `prevpose`, crouch, held input, hp, armour, ammo, the running action and its fields, **the clip, the time into it, and every box and point it has at that instant** (`bx`, `pts`), own objects (`o`), enemy shots near it (`e`) |
| `act`, `act_end` | each action | its class, clip, speed, sound, damage generator, attack flags, the worn item that made it, input, pose, facing, duration, displacement |
| `spawn`, `gone`, `hit` | each own object | missiles, bursts, effects: whole properties, move descriptor, class fields (`LaunchedRocket` accel, jitter, secondary damage...), its rig boxes every frame, the targets it hit |
| `enemy`, `enemy_gone` | enemy shots near the character | properties (**removetype**), path, and when one vanishes: whether it touched a shield box or a vul box, and whether hp was lost |
| `gu`, `thp` | server events | damage numbers (value, crit, armour), destroys with their reason (3 = shield), sounds, shakes; hp changes of the dummy or enemies near the character or its missiles |
| `is` | on change | ammo, the Kyeser cooldown (`Rocket.untilUse`), `Hammer.currs`, the secondary spam timer |
| `.textures.json` / `.textures/` | at close | the client's own frames for every clip and vid seen, only the character maps worn, and PNG crops from the installed pages |

`python ironclad_capture.py <file.jsonl.gz>` re-writes the digest and summary
offline, with no SBPE.

## What the client does (DECOMPILED, `mvmmoclient.exe.c`)

These are the mechanisms. The capture supplies the numbers.

- **The shield is animation data.** `WorldObject::doShieldBoxes` takes the
  BOX_SHIELD boxes (box id 2) of the showing animation and asks the map for
  every DAMAGES_PLAYER object touching one. It removes those whose
  `removetype` has bit 2. `Ironclad::onShieldBlock` then gives the Special
  item a turn: `Shield::onBlock` fires a `shieldb` bullet back only with the
  Reflect modifier.
- **Only `heavy` has shield boxes** among the bundled rigs (scan of every
  `.m.bpb`). They are in states 6 and 9–14 (crouch and its transitions),
  7 (`NULL`), and 17–21 (the Mantlet). The seven `sledge` states have none.
  So the swing drops the shield, as the user described.
- **Crouching** (`PlayerCharacter::updateFacing`, `walk`):
  - Down on a platform or ledge crouches, and a crouch does not walk
    (`moveXVel` 0).
  - Down alone faces 0/180. Down+Left/Right faces 45/135, which is posev
    DOWN: full pose 29, "crouch-down".
  - Up faces 315/225 (posev UP).
  - Turning inside a crouch restarts the pose with `prevpose` 7. That is what
    `heavy` states 13/14 (crouch from crouch) are.
- **A state with no pose field is AIR (full pose 1).** This is
  `AnimationDescription::SharedCtor`, `fullpose_ = 1`. The Godot parser keeps
  it as `flags = -1`.
  - The seven `sledge` states are therefore air (23), air-up (24),
    air-down (25), stand (26), stand-up (27), crouch (28) and
    crouch-down (29).
  - `Hammer::doUse` picks one through
    `getAnimId(getGanim(desc.aaid))` for the current full pose, falling back
    through `pose::getFullPoseList`. That fallback is the table the plugin
    reads.
  - There is no plain crouch-down (29) locomotion state, only transitions
    into it, so the steady down-diagonal crouch is a fallback too.
- **Hammer::doUse** makes an `AttackAction` (HammerAction) at speed
  `100 - speedBoost`, with the item's sound and `obj[0].damagefxvid`.
  Extra Hit re-arms 20 ms after a hit (`HammerAction::handleHit`/`update`).
  The stock Sledge emits nothing. Exotic hammers emit WaveSeed, Totem or
  HammerBomb objects by `obj[1].behavior`.
- **Rocket::launchRocket** (the Kyeser; no action and no cooldown gate but
  `untilUse` and ammo):
  - The missile starts on the showing animation's **one POS point** (point
    channel 1): back edge on the point, centred on it vertically.
  - It starts at velocity 0 and accelerates at `obj[0].accel + accelBoost`
    along the aim (`LaunchedRocket::setMovement`).
  - If `obj[0].jitter` is set, a PRNG seeded with the missile's objId adds
    `r % (jitter/10)` to the x acceleration and sets
    `yvel = (r2 % jitter - jitter/2) * 256`, with `yaccel` reduced by
    `2*(r2 % jitter - jitter/2)/3`. That is the "waver".
  - It has `removetype` 7 and `blocktype` 4, and trails `msmoke`.
  - On destroy, `obj[1]` bursts: an Explosion, a MultiExplosion if
    Trisected, or DamageOverTimeSeeds when behaviour is 1.
  - `heavy`'s locomotion and swing states all carry POS points, so a
    missile can leave mid-swing.
- **Shield::doUse** (the Mantlet) runs through `Ironclad::hitDash`, only when
  standing on terrain.
  - `ShieldBashAction` plays SPECIALSTART (ganim 79) for `obj[0].movetime`
    ms. It then plays SPECIAL (69), which loops, accelerating by
    `obj[0].accel + accelBoost` up to `(obj[0].speed + speedBoost) << 8`.
  - Releasing the key, or pressing a direction, plays SPECIALEND (80),
    decelerating at twice the rate.
  - A hit plays SPECIALHIT (81) and hops back at half speed with
    `yVel -30720`. Jump leaves the charge.

## The user's description, and one open point

USER-STATED (2026-09-29):

- **Hitbox.** Bigger than the Wildfire's and Duskwing's.
- **Shield.** Holding Down raises it, and it blocks most projectiles.
- **The five swings.**
  - Main standing or in the air: overhead.
  - Down+Main standing: pauses the shield for a horizontal swipe.
  - Down+arrow+Main: pauses the shield for an underhand swing.
  - Down+Main in the air: an underhand swing in the facing direction.
  - Up+Main: an overhead swing in the facing direction.
  - No moving or turning while swinging.
- **The Kyeser.** A missile that wavers slightly, aimed up, forward or down.
- **Stock stats (screenshots).** Level 16 of 20, MK I:
  - Max HP 100, Ammo 4, Damage +0%, Armor 0;
  - Speed 16, Jump 20;
  - Crit 0%, Crit Damage 1.4x;
  - Air Jumps 0, Knockback Resist 0%.

  The Status window shows **Armor 2**: the Mantlet's +2.
- **Placement.** The Ironclad goes into the **second shell-storage bay**
  (`ShellStorage.storage_index` 1). The first holds the Duskwing.

The user calls the shield "his special". In the client, the crouch shield
belongs to the shell's rig. **The stock Special item is the Mantlet**, a
shield charge on the Special key. The checklist records both, and the build
needs both.

## Things the implementation must change (found while building this)

- `BpbDocument.Box.is_hit()` returns `id != 0`, so shield boxes (id 2) would
  count as damage. Split it into hit (1) and shield (2). No other rig has
  id 2, so nothing else moves.
- The pose-driven clip choice needs the client's fallback table (from the
  capture's `symbols` record) and `heavy`'s `transMap`. `heavy` states
  9–14 are transitions (`prevpose` stand/walk/crouch), not loops.

## Validation

The fake client is `harness/ironclad_world.py`. Its numbers are invented, and
its mechanisms are the decompiled ones above. It is driven through SBPE's own
Manager:

```sh
<venv with cffi + Pillow>/bin/python research/tools/sbpe/harness/ironclad_capture_test.py research/tools/sbpe/ironclad_capture.py
```

The run passes **194/194** checks:

- **Every frame.** Each frame's clip, clip time, hit and shield boxes, and
  POS point match the simulation, across animprops, pose fallback and
  transition clips.
- **Actions.** Every swing, including back-to-back swings that reuse one
  action object; the Mantlet phases; hit reactions.
- **Missiles.** Launch motion and point, bursts beyond `near_lpx`.
- **Shield.** Blocked, unblockable and standing hits.
- **Server events.** Destroy events with reason 3, damage events and dummy hp.
- **Textures.** Only the worn character map; crops.
- **Robustness.**
  - The pose table is read in both layouts, and a decoy `lists` symbol is
    rejected.
  - Offline re-analysis works.
  - A shell swap, a world change, a failing reader and a plugin reload
    behave.
  - No thread starts during interpreter shutdown. A hang there was found
    and fixed.

Median cost is 0.08 ms a frame on the fake client. Only a live capture can
establish the real numbers.

## Results and the build (2026-09-29, 2026-09-30)

The data is archived in `references/ironclad_capture_20260929/` (51 s in Home:
walking, crouching, 34 swings, 5 Kyeser shots facing left) and
`references/ironclad_capture_20260930/` (Kyeser up, down and crouched, both
sides; a Locust, Corrupt Sledge and Eternal Mantlet worn but not used). The
Ironclad is built from them in `game/`: `scripts/ironclad_kit.gd`,
`ironclad_pose.gd`, `rocket_missile.gd`, `client_math.gd`, `player_hurt.gd`,
`shield_block.gd`, and the Ironclad branches of `player.gd`,
`shell_animator.gd`, `player_stats.gd` and `item_database.gd`.
`tools/ironclad_verify.tscn` checks it: 184 checks.

MEASURED:

- **Shell.** Collision box 30 x 42 px in every pose. MK I stats and the six
  per-MK tables as the Status window and Character page show them; the
  Character page's bars are 5x2 HP, 1x1 ammo, 5x2 damage, 6x1 armor, 4x1
  speed, 4x1 jump, 3x0.25 crit, 2x0.2 crit x. Walk (16 + 50) << 8, jump
  170 << 8. Starting items Sledge, Kyeser, Mantlet.
- **Animation.** The pose fallback lists and heavy's clip maps pick every
  clip (`IroncladPose`). A transition plays while the pose time is under its
  length; the loop then runs from the time left over (1004 ms after
  stand -> crouch showed the crouch loop at 740 ms). An action freezes the
  crouch flag and the facing; landing mid-swing re-picks the swing's clip for
  the new pose at the same time (air-down 25 -> 29 at 481 ms).
- **Swings.** One clip each (594 ms, the crouch swipe 462). No move or turn
  on the ground, air control kept in the air, no jump, no repeat on a held
  Main.
- **The Kyeser's aim (13/13 launches).** The angle is the showing clip's POS
  point angle (the stand clip's is 1 degree), 8 degrees down for posev DOWN
  and up for UP, in the facing of the step BEFORE the press (Up pressed with
  Second in one step fired level). Acceleration = (safeCos, safeSin) of it
  through the client's fixed-point table: level facing left from standing is
  (-39, 0), crouched facing right (40, 0), up from standing (39, -4), up in
  the air (39, -5), crouch-down (39, 5). Both axes capped at 50000 units; 2 s
  life; one ammo a press; untilUse 500.
- **Locust** (item 227): numsubs 7, obj[0] `swarmer2` 16 x 16, damage 15-45,
  life 2000, accel 40, jitter 160; obj[1] `swarmer2x` 40 x 40, 50-100,
  700 ms, pc.ironclad.swarmerx; cooldown 500; sound pc.ironclad.launch.

From the decompile, with those numbers (the user: build what the source
says; the data supplies the numbers):

- **The spread** (LaunchedRocket::setMovement): per missile, a PRNG seeded
  with its objId; x accel += r1 % (jitter / 10); yvel = j * 256 and
  y accel -= 2j / 3 with j = r2 % jitter - jitter / 2.
- **Seeking**, every 51 ms: the damageable object nearest vertically in a
  300 x 150 px box ahead; y accel +-20 toward it, 0 when on course.
- **Trisected:** a MultiExplosion, 3 blasts 100 ms apart on a ring 3/4 of the
  burst's width, 120 degrees apart from PRNG(objId) % 120.
- **The Swarmer:** the user's numbers (10-30, 40-80, accel 40, 5 missiles)
  and "they function the same" as the Locust: the Locust's jitter, lifetime,
  rects, burst lifetime and cooldown; art `swarmer` / `swarmerx`.
- **Modifiers** (the user's list, the client's display): Acceleration +80,
  Missiles +2 (two of them at most: the Locust to 11, the Swarmer to 9),
  Armor Piercing (all armor), Max Ammo +2, Seeking, Trisected.

Still open (INFERRED, or not captured):

- The Mantlet in play (no Special press was captured): its phases are the
  decompile's; its sound (`mantle.ogg` exists) is not played.
- Which `sledgefx` state a hit plays (the first); the msmoke trail's rate
  (every 50 ms); whether a shield-blocked shot still bursts (no); the Hive
  shots' removetype (blocked); the 600 ms hurt lock (COMMUNITY).
- The Swarmer's own item record, and Seeking, Trisected and the other
  modifiers in play.
