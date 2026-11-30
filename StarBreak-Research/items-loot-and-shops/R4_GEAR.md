# r4 gear in BarSteak

The 44 pieces of gear BarSteak lacked from yosukira's starbreak-singleplayer r4
(MIT). USER-STATED (2026-10-14): "work on the 76 items. Just omit whichever
ones the other ai did." The Fabricator arsenal and body gear (Dancers,
Antiphons, Macrons, Woven, Blockers and the rest, 34 items) were already in
the build; these are the rest. Reinforced Plating was added from the owner's
2026-10-19 screenshot to complete the five plating tiers.

## Where things are

| What | File |
|---|---|
| The records (decoded ItemDescriptions + affix pools) | `game/data/r4_gear_reference.json` |
| Exporter (reads r4 as data, executes nothing from it) | `research/tools/r4port/export_items.py` |
| Item definitions, art registration, modifier pools, gravity | `game/scripts/items/r4_gear.gd` (`R4Gear`) |
| Shared motion / terrain / damage helpers | `game/scripts/items/r4_object.gd` (`R4Object`) |
| Aescs (thrown and sticky boomerangs) | `game/scripts/items/boomerang_shot.gd` |
| Baetyl (orbiting head + chain) | `game/scripts/items/baetyl_shot.gd` |
| Burner (missile, fire seeds, fire patches) | `game/scripts/items/burner_missile.gd` |
| Preceptor (wave seed, wave columns) | `game/scripts/items/preceptor_wave.gd` |
| Baculus (totems) | `game/scripts/items/baculus_totem.gd` |
| Test (real inputs, plating stats/modifiers and shared AI profile) | `game/tools/r4_gear_verify.tscn` |
| Screenshots | `game/tools/r4_gear_shot.tscn` -> `game/artifacts/r4_gear_*.png` |

Hooks in shared code are kept small: `item_database.gd` calls
`R4Gear.define_all(self)`; `item_data.gd` has `gravity_percent` and its
tooltip row; `ironclad_pose.gd` has the `csledge`, `preceptor`, `baculus` clip
maps; `ironclad_kit.gd` lets those families swing, emits the wave / totem and
makes the Burner's missile; `player.gd` throws Aescs down the Kunai's path,
fires Baetyl, lets Baetyl's 198 ms clip play through on release (as the
Stonebow's) and applies Lightfoot's gravity.

## The items

| Shell | Items | Mechanic |
|---|---|---|
| Duskwing | Aesc, Biting, Falcate, Keen, Violet, Radiant Aesc | ThrownBoomerang |
| Duskwing | Gnawing Aesc | StickyBoomerang |
| Duskwing | Baetyl (Main) | Gun, Bullet behavior 2 |
| Duskwing | Augmented / Reinforced / Resilient Hyrst; Augmented / Reinforced / Resilient Trackers | stats |
| Ironclad | Cruel, Vengeful, Sinful, Baleful, Corrupt Sledge | Hammer, aaid `csledge` |
| Ironclad | Irascent, Caustic, Insidious, Nefarious, Diabolical Kyeser | Rocket |
| Ironclad | Burner | Rocket, obj[1] behavior 1 |
| Ironclad | Preceptor | Hammer subclass 1 (WaveSeed) |
| Ironclad | Baculus | Hammer subclass 2 (Totem) |
| Ironclad | Plating, Durable / Augmented / Reinforced / Resilient Plating; Sabatons, Durable / Augmented / Reinforced / Resilient Sabatons; Spiked Stompers | stats |
| Fabricator | Valenki, Durable / Augmented / Reinforced / Resilient Valenki | stats |
| Fabricator | Lightfoot | STAT_GRAVITYACCEL -30 |
| Ironclad, Fabricator | Volatile Gliders | Booster |

Unless corrected by the owner, numbers are the item's own record and modifier pools are r4's affix guide,
one rank of each stat's `defaultValue` in this build's units (`/give keen aesc
speed range simultaneous` works).

The five platings use the owner's 2026-10-19 screenshot: armor 8/16/24/32/40,
each with -4 movement speed without the modifier and +1 with it (a +5 change),
plus two +5% damage modifiers. Both damage ranks count separately toward the modifier total.
`/give resilient plating movement speed damage damage` gives the full roll:
+40 armor, +1 movement speed and +10% damage. This replaces Frenzied Berserker
in the shared Ironclad starting profile used by training, solo watching and
multiplayer AI clients. The original checkpoint and benchmark snapshots retain
their historical loadouts. All five use their own bundled loot clips for both
inventory icons and ground items, matching the screenshot.

## Mechanics (DECOMPILED, `mvmmoclient.exe.c`)

- **ThrownBoomerang**: v = (speed + boost) * 256 along the throw; acceleration
  against it `(v / ((dist + rangeBoost) * -2)) * v / 65536`, so it stops
  `dist` client px out (Aesc: 130 logical px) and comes back; each velocity
  component held within its starting size. `damaged` clears when xvel changes
  sign (hits again on the way back). Solid terrain ends it, one-way ledges do
  not. Out more than 500 ms and touching the thrower: caught, one ammo back.
  One ammo is spent at the emit.
- **StickyBoomerang**: no damage in flight; sticks to the first damageable
  thing it touches, bites at once and every 100 ms until that thing is gone or
  its lifetime ends.
- **Baetyl**: an Elliptical move relative to the player: radius A = radius +
  rangeBoost along the emit angle, B = 30 client px across, one turn in its
  800 ms lifetime starting half a turn in (so it goes out 2A and back). Set
  outright each update: walls do not stop it. Three `baetylg` guides lerped
  25 / 50 / 75 % from the player. `simultaneous` 2: no shot while two are out.
- **csledge**: heavy states 30..36 (the same seven poses as the Sledge);
  Preceptor 46..52, Baculus 53..59.
- **WaveSeed (Preceptor)**: at the swing's emit point (264 ms), drops at yVel
  50000 with 200 ms to find ground, then runs at 160 << 8 for obj[0].lifetime
  (+ Lifetime) raising a WavePart every obj[1].w: `preceptorwb` at the bottom,
  `preceptorws` stacked 50 ms apart, numsubs high, 500 ms each. 33 % damage.
- **Totem (Baculus)**: thrown along the emit point's angle, gravity 0xac, x
  slowed 24 a ms; plants on terrain (height + 0x2400 mPixel, i.e. sunk 18 px,
  `baculusg`, 5000 ms more); clears `damaged` and pulses every 1000 ms. 50 %
  damage. Three at once; a fourth ends the oldest.
- **Burner**: the burst makes 20 DamageOverTimeSeeds (angle i * 360 / 20,
  speed `PRNG(objId).next() % 26000`, gravity 0x56); a seed touching terrain or
  an enemy becomes a 2000 ms fire stuck to it that hurts what overlaps it every
  500 ms (6-14).
- **Lightfoot**: `gravityAccel = (val + 100) * gravityAccel / 100` per boost
  (86 -> 60; with its -10 % modifier, 54).

## INFERRED / stand-ins

- `sledge2fx` .. `sledge4fx` are not in the base set: `csledgefx` stands in
  for the Vengeful, Sinful and Baleful Sledges' hit effect.
- The Totem's throw speed is obj[1].speed << 8, as every other speed here.
- Which `sledgefx`-style state a hit plays is not captured; state 0.
- The Burner's fire uses `burnerb` 0 (create) then 1 (loop), 2 at its end, by
  the states' own params (70, -1, 60).
