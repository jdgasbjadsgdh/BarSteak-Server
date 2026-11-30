# Residual Warp (Duskwing special)

USER-REQUESTED 2026-11-11: "it's the same as the abiding warp, only differnet
art and damage. it does 20-30 dmaage".

## The live row (MEASURED, sc_reference.zip catalogue, decoded by field name)

| | Residual Warp (196) | Abiding Warp (98) |
|---|---|---|
| loot, tier | `loot-rwarp`, 2 | `loot-bwarp`, 4 |
| sound | `pc.duskwing.bwarp` | the same |
| warp (obj[0]) | 20–30, speed 240, lifetime 400 | 30–40, 240, 400 |
| stars (obj[1]) | `rwarp` 30 × 30, **10–20**, lifetime 1000, **speed 8**, cooldown 50, createsound `pc.duskwing.bwarpsub` | `bwarpx`, **20–30**, 1000, **speed 14**, 50, the same sound |

The raw "field 8" of the second attack is **`speed`**: how fast each star
drifts (8 here, 14 on the Abiding). The trailing 50 is `cooldown`: one star
every 50 ms.

## What was built

- **Godot** (`item_database.gd`, `residual_warp`): the Abiding Warp's
  definition with warp damage 20–30. It keeps the same slot, shell, speed,
  lifetime and modifiers (speed, time, air warps, crit chance, crit damage).
  `/give residual`, `/give rwarp` and `/give residual warp` name it.
- **Stars** (`abiding_warp_star.gd`): a `STARS` table by item, from the live
  rows.
  - The Abiding's are `bwarpx`, 20–30, drifting at 14.
  - The Residual's are `rwarp`, 10–20, drifting at 8.
  - Both are 15 × 15 hit boxes (the row's 30 × 30), live 1 s, one every 50 ms
    while warping, with sound `bwarpsub`.
  - `Player` starts the trail for any item in `STARS`.
- **Art** (`bpb_content_registry.gd`): ground and icon `loot-rwarp`; stars
  `fx/warp/residual_star` = the `rwarp` clip, set up like the Abiding's
  `bwarpx`.
- **Original client:** the live catalogue's type 196 already describes all
  of it, and the client draws and plays it from that. The Godot item maps to
  196 by name, its modifiers give the same native boosts as the Abiding's,
  and 196 reads back as the Residual Warp.
- **Where it appears:** the Abiding Warp drops from ETL chests (count 1), so
  the Residual Warp does too, at the same count. That entry is not in the
  recordings (the ETL pool is otherwise MEASURED); it's marked in
  `mission_chests.gd`.
  - The Abiding is also in the starting profile's Home stash. I left that
    alone, so new characters' starting stash is unchanged.
  - The Abiding isn't in the perf chest kit, so the Residual isn't either.

## Tests (2026-11-11)

- `game/tools/residual_verify.tscn` (headless): **16/16**. It covers:
  - the item against the Abiding;
  - the star table and a configured star;
  - the art, with the `rwarp` clip loaded;
  - `/give`;
  - the drop pool;
  - a real StarBreakServer catalogue: 196's both attacks;
  - the native round trip, with the same boosts as an Abiding.
- `research/tools/wire/residual_warp_wire_check.py ROOT OUT`, on port 53335:
  **PASS, 16/16**. It covers:
  - item 196 described to the client: loot-rwarp, the Abiding's sounds, warp
    20–30, stars `rwarp` 10–20 at speed 8, the same size, lifetime and
    cadence;
  - `/give residual` and `/give rwarp` drop type 196;
  - each of the five modifiers gives the same boost as on an Abiding;
  - Leech is refused for both;
  - no script errors.

## Not verified

- Not seen in a real client or in singleplayer on screen.
