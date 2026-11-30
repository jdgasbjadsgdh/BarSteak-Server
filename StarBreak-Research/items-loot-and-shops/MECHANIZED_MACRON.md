# Mechanized Macron (2026-11-21)

The task (relayed from the main session): add the Mechanized Macron, the only
class weapon on the StarBreak wiki that BarSteak lacked. It is a Fabricator
Special exotic. The wiki says it drops from the Fungus Cave boss, and it also
lists it under Tier 2 secrets.

## What the evidence holds

No captured catalogue has its row. `sc_reference.zip` has 232 rows, and
type 68 is not one of them. The client gets ItemDescriptions from the server,
so the client's own files don't have the row either. What we do have:

- **Live type 68** (MEASURED). 5 recorded EFC boss chests hold 6 type-68
  items (`research/artifacts/boss_drops/chests.json`, BOSS_DROPS.md). The
  client throws each one as `loot-mmacron`.
- **Its affix pool** (MEASURED). Those 6 items carry stats 35, 38, 43, 45, 46
  and 56, at 0, 1000, 100, 1, 5 and 0. That is the Skiff's whole pool, at the
  Skiff's values (affix family `mechanized-macron`, live type 235).
- **Its art** (MEASURED, stock `base` pack). `loot-mmacron` is 1 frame,
  24×7 logical; the Skiff's `loot-mmacron2` is 25×10. `mmacron` is 3 frames,
  24×18.8; the Skiff's `mmacron2` is 3 frames, 25×18.8.
- **Its weight in the chest** (MEASURED). The 16 recorded EFC boss chests hold
  48 exotics (3 each): Blockers 10, Adjudicator 10, Polychrome Skein 9,
  Cluster 7, Mechanized Macron 6, Needlebow 4, Trinity 2. BarSteak's EFC list
  had every one of these except the Macron.
- **Wiki** (Fabricator_Gear): duration 3000, damage 40–50, speed 100,
  acceleration 6. The duration, speed and acceleration equal the Skiff's
  MEASURED row (`obj[0]` lifetime 3000, speed 100, accel 6).

## The item

The item is a row in `game/data/fabricator_live.json` (`items["68"]`,
`affixes["68"]`). Its `provenance["68"]` marks each field.

| field | value | source |
| --- | --- | --- |
| type | 68 | MEASURED (live chests) |
| name | Mechanized Macron | WIKI |
| tier | 2 | INFERRED: the Fungus Cave's gear tier; every other EFC exotic is tier 2 |
| build (exotic), itemclass 12, slot 768, usableby 5, emitsound `pc.fabricator.macron`, w/h 60×20 | the Skiff's | INFERRED: the Skiff's live row |
| lootvid | `loot-mmacron` | MEASURED (the art the live chests threw) |
| obj[0] vid | `mmacron` | INFERRED: the base-pack clip beside `loot-mmacron`, shaped like the Skiff's `mmacron2` |
| obj[0] lifetime 3000, speed 100, accel 6 | | WIKI, equal to the Skiff's MEASURED row |
| obj[1] `macronx` 30×30, lifetime 600 | | INFERRED: every live Macron's blast row |
| obj[1] damage 40–50 | | WIKI |
| affix pool | the Skiff's | MEASURED (all six stats and values on the live items) |

- **Godot**: `ItemDatabase.fabricator_rows()` defines it from that row, as it
  does the Mangonel and the Silent Antiphon. It is a moving Macron, like the
  Skiff: `fabricator_construct.gd` reads `speed_` and `accel_` from the row.
  `bpb_content_registry.gd` gives it `icon/` and `ground/` art,
  `loot-mmacron`. `/give mechanized_macron` works.
- **Original client**: `RetailCatalogue.LIVE_TYPES` /
  `_install_live_types` copy the Skiff's live row (235) to type 68. They set
  the item's own name, tier, `lootvid`, shot vid and numbers from the Godot
  row. The server maps it by name (`item_type("Mechanized Macron")` = 68),
  so chest gear (`native_item`) is type 68, and saves read back as the same
  item. The clips are in the stock base pack, so **no client update is
  needed**.

## Drops

`MissionChests.EXOTICS.efc` now includes `"mechanized_macron": 6`. That
completes the recorded list. The normal Fungus Cave (`fc_run`, `fc_boss`) uses
family `efc` (`MissionDrops.FAMILIES`), so its boss chests draw the same list,
as the zone rule says ("the regular zone shares its elite's"). The other
exotics drop a little less often: Blockers 10/42 → 10/48, and so on.

Not added: the wiki's "Tier 2 secrets". BarSteak has no secret-room gear
table. The FC secret room is a recorded EC pile (FC_RUN_2026-11-21.md). That
pile also holds an item of type 66, which is the Trinity in the live chests
(chests.json), but FC_RUN leaves it out as "no pickup". That belongs to
whoever owns fc_run.

## Checks (2026-11-21)

- `game/tools/mechanized_macron_verify.tscn` (headless): **27/27**.
  - the item: Fabricator Special Macron, 40–50, 3000 ms, `mmacron` speed 100
    / accel 6, the Skiff's modifier pool, `/give`;
  - art: icon and ground are `loot-mmacron` (stock base),
    `own_lootvid` = `loot-mmacron`, and both clips hold drawn art (the Skiff's
    clips are the control);
  - drops: 400 seeded boss chests each in efc_run and fc_run. The Macron
    is 0.127 and 0.136 of their exotics (expected 0.125), with modifiers only
    from its pool. None in EVQ;
  - fires: Special+up deploys one, it draws `mmacron` and moves (accel 6),
    and its blast is `macronx` 40–50;
  - original client: a real StarBreakServer catalogue has type 68 with these
    fields, `item_type` is 68, the Skiff's 235 is unchanged, and a rolled
    chest Macron is type 68 natively and reads back the same.
- Server boot check: 0 SCRIPT ERROR / Parse Error, `STARBREAK_SERVER_READY`,
  no "Could not register".
- Still passing: `mission_drops_verify` 287/287, `item_ground_art_verify`
  56/56 (every typed item's lootvid against its Godot art),
  `fabricator_catalogue_verify` 527/527 (27 weapons, the Macron included).

## Not verified

- It has not been seen in a real client. The fields match the Skiff's live row,
  which the real client already draws and fires. Only the vid and numbers
  differ.
