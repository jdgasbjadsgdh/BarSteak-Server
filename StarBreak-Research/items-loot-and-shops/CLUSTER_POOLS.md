# Cluster family modifier pools (Wildfire secondary)

USER-STATED 2026-11-11: "the regular cluster has the possiblee mods max ammo
+2, bombs +2, armor piercing, barbed, incendiary, and trisected. Swarm cluster
and hydra have the possible mods max ammo +2, bombs +2, armor piercing,
barbed, and trisected. Add in incendiary for swarm cluster and hydra as well
but make a note that tehy shouldnt be able to get that without commands".

## Pools now (`item_database.gd`, `_cluster_modifiers`)

| | Max Ammo | Bombs | Armor Piercing | Barbed | Trisected | Incendiary |
|---|---|---|---|---|---|---|
| Cluster | +2 | +2 | yes | yes | yes | rollable |
| Swarm Cluster | +2 | +2 | yes | yes | yes | **command only** |
| Hydra | +2 | +2 | yes | yes | yes | **command only** |

- **Command only:** the spec flag `command_only`. `/give swarm cluster
  incendiary` and `/give hydra incendiary` work. A random roll never gives
  it: `MissionChests.roll_gear`, the only random modifier roll (boss and
  midboss chests, in Godot and on the server), skips such modifiers. As the
  user said, "they shouldnt be able to get that without commands". The perf
  chest uses fixed rolls, and the native key reward rolls no modifiers.
- One affix of each: a repeat roll doesn't stack (max rank 1), as the live
  guide's single value per stat.
- **Native stats** (`RetailCharacter.ITEM_STATS`), unchanged and checked:
  - Max Ammo 4 = +2; Bombs 36 = +2; Armor Piercing 43 = 100;
  - Barbed 47, Trisected 48 and Incendiary 35 (flags).
  - The types are Cluster 39, Swarm Cluster 40, Hydra 212.
- Base stats unchanged.

## What changed

- **Cluster:** was Damage (+2, 5 ranks), Armor (+1, 2), Ammo (+1, 2),
  Incendiary, Bombs (+1, 2). It loses Damage and Armor; Ammo and Bombs become
  +2 once; it gains Armor Piercing, Barbed and Trisected.
- **Swarm Cluster:** was the same with Bombs up to 4. It loses Damage and
  Armor; Ammo and Bombs become +2 once; it gains Armor Piercing, Barbed and
  Trisected; Incendiary becomes command-only.
- **Hydra:** had no modifiers at all. It now has the Swarm Cluster's pool.

## Live data (sc_reference.zip `item-affix-guide.json`)

- **Swarm Cluster (40) and Hydra (212):** armor pierce 100, bombs +2, ammo +2,
  barbed, trisected, and no incendiary. This matches the user exactly.
- **Cluster (39):** armor pierce 100, **bombs +1**, ammo +2, barbed,
  trisected, incendiary. One conflict: the guide's Cluster Bombs is +1, the
  user's is +2. I used the user's +2.

## Tests (2026-11-11)

- `game/tools/cluster_pools_verify.tscn` (headless): **34/34**. It covers:
  - each pool exact, with steps and flags;
  - Incendiary command-only on two items only;
  - 5,000 chest rolls (`roll_gear`) on each: exactly the natural pool,
    Incendiary never on the Swarm Cluster or Hydra, sometimes on the Cluster;
  - Incendiary by `create_item`;
  - a real StarBreakServer: native types and boosts, and reading back.
- `research/tools/wire/cluster_pools_wire_check.py ROOT OUT`, on port 53335:
  **PASS, 29/29**. It covers:
  - `/give` of each item, plain and with each of the six modifiers,
    Incendiary by command included, dropping its type with the right boost;
  - the old Damage and Armor modifiers refused;
  - no script errors.
