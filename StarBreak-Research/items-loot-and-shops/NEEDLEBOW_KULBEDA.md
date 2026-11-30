# Needlebow and Kulbeda

USER-REQUESTED 2026-11-11 (verbatim): "Can we also add the needlebow and the kulbeda? like the
pchrome and motely, the needlebow is the same as the stonebow just has a different sound and
damage. The needlebow uses nbow.wav, and has 105-225 base damage. For the kulbeda, it has teh same
modifiers as kunai, but has different base stats. it does 50-70 dmg, has 260 base speed, 3 baase
bounces, and 800 base lifetime."

## Needlebow (main)

- **Godot** (`item_database.gd`): it was a placeholder at 100–200, speed 425, Wildfire only.
  Now it has damage 105–225, the Stonebow's speed and range (450), and the Stonebow's shells
  (Wildfire and Duskwing). `R4Upgrades.NO_RECORD` still builds it on the Stonebow's template, so it
  keeps the Stonebow's lifetime 256, cooldown 750, fire animation and modifiers. It also keeps its
  `nbow` shot art and `loot-nbow` icon. Its shot sound is `sfx/pc/wildfire/nbow` (`Player.BOW_SOUNDS`).
  It is treated like the Stonebow everywhere the player used to check for the `stonebow` id (no
  repeat on the fire animation).
- **Original client** (`retail_catalogue.gd`): the live catalogue has no Needlebow. The server
  describes it as the Stonebow (type 144) under a simulator type (10003 in the test run), with:
  - its own name;
  - damage 105–225;
  - `emitsound` `pc.wildfire.nbow`. That is `RetailCatalogue.OVERRIDES`; the client has
    `data/sfx/pc/wildfire/nbow.wav`, just as `pc.wildfire.stonebow` is its `stonebow.wav`.

  Every other field is the Stonebow's, including its shot art (`stonebow`). Since 2026-11-19 its
  icon is its own stock `loot-nbow` (`RetailCatalogue.own_lootvid`; it was `loot-stonebow`, see
  [ITEM_GROUND_ART.md](ITEM_GROUND_ART.md)).

## Kulbeda (second)

- **Live item, type 111** (MEASURED from the catalogue in sc_reference.zip): "Kulbeda", Duskwing,
  tier 2, the Kunai's class (itemclass 4, subclass 2), sound `pc.duskwing.throw`, bounces 3, obj
  `saesc` 20×20, damage 50–70, lifetime 800, speed 260, loot `loot-saesc`. These match the user's
  numbers. The original client knows the item, and the Godot item maps to 111 by its name.
- **Flight** (DECOMPILED, Mac 1.14.6, read by the santa-hat-shop session): `Boomerang::throwBoomerang`
  (0x100035090) chooses the shot class by `ItemDescription.itemsubclass`. Subclass 0 is
  ThrownBoomerang (the returning Aescs), 1 is StickyBoomerang (Gnawing, Haunting) and 2 is
  BounceBoomerang (Kunai 219, Kulbeda 111). The session confirmed this through each branch's
  vtable GOT slot. So the Kulbeda flies exactly as the Kunai does:
  - wall bounces reflect at the same speed;
  - a bounce clears earlier hits and resets the lifetime;
  - there is no `dist`, so it does not return.

  Only the numbers differ.
- **Godot** (`_define_kulbeda`): a copy of the Kunai with damage 50–70, speed 260, lifetime 800,
  3 bounces and `_kunai_modifiers()`. Its art is `saesc` (the Kunai's is `saesc2`): `fx/kulbeda/*`
  and `loot-saesc` for the icon and ground art. Ammo (4), simultaneous (1), cooldown and emit delay
  are the Kunai's (INFERRED: the catalogue gives none of these for either item). It is thrown and
  caught as the Kunai is (`Player.KUNAI_IDS`, `Projectile._try_catch`), and only its own throws
  count against its `simultaneous` limit.

## Where they appear

- `/give needlebow` and `/give kulbeda` work in Godot and on the original-client server.
- They are not in any drop table, the starting profile or the perf chest. The perf chest belongs to
  the Eschaton perf-chest session.
- The compact save does not list them. Ids that are not in the table are saved as plain strings.

## Tests (2026-11-11)

- `game/tools/needlebow_kulbeda_verify.tscn` (headless): **28/28**. It covers:
  - both items checked against the Stonebow and the Kunai: fields, modifiers, steps;
  - the sounds and the art keys;
  - `/give`;
  - in a real StarBreakServer catalogue: type 111, the Needlebow's type with `pc.wildfire.nbow`
    and 105–225, and both natively, including reading the Kulbeda back.
- `research/tools/wire/needlebow_kulbeda_wire_check.py ROOT OUT` (port 53252): **PASS**. It covers:
  - the client is told Kulbeda = 111 with the user's numbers;
  - the client is told the Needlebow = the Stonebow with `pc.wildfire.nbow` and 105–225;
  - `/give` drops each item;
  - no script errors.
- Still passing: `kunai_stonebow_probe` 149/149, `kunai_spin_verify` 52/52, `polychrome_verify` 19/19.
  In `r4_gear_game_verify`, "Needlebow hurts the dummy" passes. Its 9 failures are the Blasts,
  Burner and Irascent Kyeser, which share no code with this change.

## Not verified

- Not seen in a real client.
- The Needlebow looks different in each client: Godot draws `nbow`, the original client draws the
  Stonebow. The user said "same as the stonebow", so the original client keeps the Stonebow's art.
