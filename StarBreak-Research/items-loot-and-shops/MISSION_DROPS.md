# Mission drops (EC, stat boosts, UC) — 2026-11-05

USER-REQUESTED: "add in ec and stat drops ... add them in to every mission",
"also uc drops in sc", "bosses and midbosses drop chests only", "enemies IN
the boss room can drop ec and stats", "make uc 2% chance of dropping 1/4
chance of it being 5 uc". Code: `game/scripts/world/mission_drops.gd`
(`MissionDrops`), `EgyPickup.Kind.BOOST`/`UC`, `PlayerStats.boost_usable` /
`take_boost` / `boost_column_full`. Check: `game/tools/mission_drops_verify.tscn`
(47/47).

## Items (reference catalogue, sc_reference `data/catalogue/item_descriptions.jsonl`)

Every loot item lives 15000 ms. Field 64 is (stat, amount, tier).

| Items | What |
| --- | --- |
| 18, 21 | Health Boost 1 (+25 HP), Ammo Boost (+1) |
| 49, 96, 50, 97 | 1, 5, 10, 25 EC (stat 16) |
| 291, 292 | 1, 5 UC (stat 26), clips `loot-1uc`/`loot-5uc`, sound `loot.ec` |
| 19/20/92/93/236 | Max Health Boost 1-5 (stat 2, +2) |
| 22/23/94/95/237 | Max Ammo Boost 1-5 (stat 4, +1) |
| 120-123, 238 | Armor Boost 1-5 (stat 10, +1) |
| 124-127, 239 | Movement Speed Boost 1-5 (stat 11, +1) |
| 128-131, 240 | Jump Height Boost 1-5 (stat 12, +1) |
| 132-135, 241 | Damage Boost 1-5 (stat 18, +2) |
| 136-139, 242 | Crit Chance Boost 1-5 (stat 23, +25 bp) |
| 140-143, 243 | Crit Damage Boost 1-5 (stat 20, +20 %) |

(20, 23, 125, 137, 141 are not in the catalogue file; the recordings' tier-2
drops fill them in by sequence.) A "Boost N" fills MK column N, completing
MK N+1. USER-STATED tiers: MK2 EFF/EFB, MK3 EFC/EVQ, MK4 EUB/EST, MK5 ETL/EGY,
MK6 SC; the recordings agree for the six recorded missions.
A boost raises its stat one slot while the stat is below its MK cap for the
boost's level (SBPE `reference-plugins/extra_info.py`: needed when
`mvals[i] > currvalue and i <= blevel`), so a higher tier also fills lower
columns. USER-STATED/SHOWN: it is always taken, even when the stat is maxed;
then it says "MK I BASE CRIT DAMAGE MAXED" (light blue; the client's stat names
are "Max HP", "Damage", ..., "Base Crit Damage") and nothing else happens.
Pickups show "+5 EC", "+1 UC", "+2 DAMAGE" (the client's PlayerBoostGraphic,
nominal value + upper-cased stat name). SBPE: a boost the player still needs
gets the medkit's frame and off-screen arrow (extra_info "boost" arrows;
`EgyPickup.boost_indicator_box`, `pickup_indicators.gd`).

## Measured (the user's SBPE elite recordings, `~/Downloads/SBPE-Mac-Windows-Parity/*_captures`)

Single-item CreateLoot (multi-item bundles are boss chests), all rooms:

| Mission | Runs | Single drops | Health/ammo | EC 1/5/10/25 | Boosts (tier) |
| --- | --- | --- | --- | --- | --- |
| EFB | 37 | 811 | 124/119 | 96/32/10/0 | 430 (T1: all 8) |
| EFF | 7 | 515 | 78/91 | 71/15/10/0 | 250 (T1: all 8) |
| EFC | 55 | 1091 | 197/204 | 133/52/27/0 | 478 (T2: speed, crit chance, jump, max health) |
| EVQ | 34 | 138 | 24/38 | 17/8/4/0 | 51 (T2: crit damage, damage, armor, max ammo) |
| EUB | 66 | 223 | 66/66 | 22/18/10/3 | 38+ (T3: crit chance, damage, armor, jump, max health) |
| ETL | 37 | 309 | 88/85 | 22/35/18/6 | 55 (T4: max health, crit chance, speed, crit damage) |

Per-kill chance: EFF 0.46 and EFC 0.22 come from the kill-matched
measurement (`research/tools/eff_analysis/measure_drops.py`; EFC's 0.126
supply-only scaled by its boosts). The rest are drops per damageable enemy
recorded, which counts some never killed: EFB 0.41, EVQ 0.30, EUB 0.19; ETL
0.05 counts its spawners' swarms, 0.08 used (INFERRED). EST, EGY and SC have
no recordings: chance 0.25 and the recorded missions' average mix (INFERRED).
UC (SC only): 2 % a kill, a quarter of them 5 UC (USER-STATED). The
Graveyard (EGY, the Hulk maps) uses r4's own Hulk EC denominations
(`HULK_EC_WEIGHTS` 1/5/10/25 EC = 3/11/4/4) after the user saw only 1 EC there.

Bosses and midbosses roll nothing (USER-STATED: they drop chests). In a
full run's boss or midboss room an enemy that had 1000 HP or more is taken
for the boss (INFERRED); its adds roll as usual. The Elite Graveyard arena
keeps its measured medkit/crate chances and adds EC and MK5 boosts in the
same proportions (4.5 % / 2.7 %). Network protocol 17: `_s2c_drop` carries
the spec, so a client's kill drops the right EC amount or boost.


## Chests (`mission_chests.gd`, `mission_chest.gd`)

The client shows a multi-item CreateLoot as a chest (r4
`ground_checkpoint.py` "Chest": items, angles, pos, untilThrow; interact type 5
"Open Chest"). In the original client the retail server sends each player in
the room their own copy (`retail_game.gd _offer_chest`, 2026-11-09), so every
player opens it and takes the same items. Godot's own chest object is then
used only for the web client and for placement
(`NATIVE_CLIENT_STATUS_2026-11-09.md` item 42). Recorded (bundles of 2-30
items with gear in them):

| | Midboss chests | Boss chests |
| --- | --- | --- |
| Gear | 1-5 (per-mission weights) | 7-17, of which 4-9 are unnamed types 99/100/107/201 (INFERRED keys) plus "Implant Slot 1" |
| Boosts | two, in 0-67 % of chests (per mission) | always 5, the mission's tier |
| EC | one piece when no health/ammo | 4-6 pieces, 8-35 EC |
| Health/ammo | one, 54-100 % of chests | one about half the time |

Built: midboss chests as measured; boss chests 5 boosts, 4-6 EC pieces, one
health/ammo 60 %, 5-7 gear (the recorded count less keys and the implant
slot). Gear comes from the mission's recorded chest gear that this build has
(EFB/EFF basic, EFC/EVQ Durable, EUB Augmented, ETL Reinforced; EST uses EUB's,
EGY and SC ETL's -- INFERRED). Skeins, antiphons, mantlets, dancers, macrons and
woven are not in the item database and are skipped. Each gear rolls 0-4
affixes weighted 10:8:6:5:1 from its own modifiers, with replacement (r4
`sc_run/loot.py`). SC chests add UC: one piece in a midboss's, three in the
boss's (INFERRED amounts; USER-STATED that it is there).

A chest lands where the boss fell (the last 1000+ HP enemy killed in a boss
or midboss room), else at the player's feet, and falls onto the floor below as drops do.
"Open Chest" (A) plays `chestopen` and the client's `interact.chest` sound (`sfx/interact/chest.ogg`) and throws one
piece every 0.12 s, spread left and right. USER-STATED: chests despawn 45 s after they
appear, opened or not.
Placed: full runs when a boss or `mid*` room is marked defeated (once per room
per run, `state.unlock("chest", role)`); other missions on `declare_victory`
(`*_mid`, `sc_patriarch`, `sc_hive`, `sc_bonesaw` are midboss chests); the
Elite Graveyard arena beside its way out. `mission_drops_verify` 117/117.

## Stats per zone (USER-STATED 2026-11-05)

"Certain zones can only drop certain stats" (`MissionDrops.ZONE_STATS`, used by
drops, chests and the Graveyard arena): Fire Forest, Frozen Blight and Star
Cathedral drop all eight; Fungus Cave max HP/speed/jump/crit chance; Vanquished
max ammo/damage/armor/crit damage; Strands max HP/max ammo/speed/crit damage;
Underground Base damage/armor/jump/crit chance; Graveyard max ammo/damage/
armor/jump; Temple of the Lost max HP/speed/crit chance/crit damage. The six
recorded zones' drops agree. `mission_drops_verify` 128/128.

## Where chests appear (2026-11-05)

USER-STATED: "make a functional chest drop at the end of each boss /midboss
including sc midbosses (with nothing in it for now)" -- `MissionChests.CONTENTS_ENABLED`
is false; `roll_contents` keeps the measured contents.

- r4 places two: the Hulk midboss (and the Graveyard run's, the same encounter)
  at its scene's `reward_mp` (278528, 188416) = (544, 368) game px; the Jungle
  midboss at its mouth (`jungle_mid/session.py`).
- The recordings (`chest_place.py` over every capture; bundle position vs. the
  last 1000+ HP enemy and the player): Fungus Cave's boss chest is always at
  (512, 864) client px (16 runs), Underground Base's (768, 384) (5), Temple of
  the Lost's (1312, 896) (2) -- `MissionChest.BOSS_SPOTS`, halved. Fire Forest's
  fell in different places (where the boss died); Vanquished's on one floor at
  varying x (under the boss). Everything else (INFERRED): where the boss or
  midboss fell (the last 1000+ HP enemy killed in its room), else the player's
  feet, settled onto the floor below.
- The Cathedral's three midbosses (Patriarch, Hive, Bonesaws) mark their rooms
  defeated when done (`ScLevelRun.encounter_finished` -> `mark_defeated`), so
  each leaves a chest; the recorded run only finished the Hive.
- Bundles of 2-8 items in regular rooms come from big enemies (King Natives,
  Heavies), not midbosses; they are not chests here.
