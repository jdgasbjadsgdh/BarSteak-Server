# Item ground and inventory art on the original client (2026-11-19)

USER-REPORTED 2026-11-19 (relayed): a Mirrored Warp from an Elite Underground
Base chest showed the Acrotic Warp icon on the ground.

## Cause

- The original client draws an item on the ground **and** in the inventory
  from the item type's `ItemDescription.lootvid`. The decompiled
  ItemDescription (SBPE_CLIENT_MODEL.md section 3) has no other icon field. The
  Kulbeda report of 2026-11-11 ("uses the kunai icon in the inventory") was
  the same field. So the inventory showed `loot-awarp` too, not only the
  ground.
- The live catalogue in `sc_reference.zip` (232 rows) has no Mirrored Warp.
  `RetailCatalogue.FAMILIES` registers it, and 20 other starter or simulator
  items, as a copy of a recorded family's description. Mirrored Warp copied
  `"Acrotic Warp"` (type 42). The copy got a new type (10011), name, tier and
  numbers, but kept the family's `lootvid`.
- MEASURED: the live Mirrored Warp row (type 112) in
  `references/mirror_mimic_warp_capture_20260927/.../digest.json` has
  `lootvid` `loot-mwarp`. Godot's own art for it (`bpb_content_registry.gd`) is
  also `loot-mwarp`.

Before the fix, all 21 family copies were drawn as their family:

| Item | Was | Now |
| --- | --- | --- |
| Mirrored Warp | loot-awarp | loot-mwarp |
| Warp | loot-awarp | loot-warp |
| Shotgun | loot-arblast | loot-shotgun |
| Repeater | loot-krepeater | loot-repeater |
| Needlebow | loot-stonebow | loot-nbow |
| Frag | loot-ifrag | loot-frag |
| Blast | loot-eblast | loot-blast |
| Zealous Blast | loot-blast5 | loot-blast4 |
| Skein | loot-nskein | loot-skein |
| Sledge | loot-csledge | loot-sledge |
| Kyeser | loot-ikyeser | loot-kyeser |
| Mantlet | loot-rmantlet | loot-mantlet |
| Dancer | loot-ddancer | loot-dancer |
| Macron | loot-pmacron | loot-macron |
| Reinforced Plating | loot-icbody3 | loot-icbody4 |
| Bellites | loot-ibellites | loot-bellites |
| Calites | loot-ibellites | loot-calites |
| Inferior Calites | loot-ibellites | loot-icalites |
| Inferior Delites | loot-delites | loot-idelites |
| Emites | loot-iemites | loot-emites |
| Velites | loot-ivelites | loot-velites |

## Fix (server GDScript only)

`game/server/retail_catalogue.gd`: `RetailCatalogue.own_lootvid(item)` returns
the item's own Godot loot clip when it is base-pack art. `install()` sets it as
each family copy's `lootvid` before `OVERRIDES`. Nothing else changes:

- the type numbers stay the same, so saves and profiles are unaffected;
- `godot_item` maps a type back to an item by type, not by art;
- the copies keep their family's class, sounds and shot art.

The superior implants keep their documented stand-in (SUPERIOR_IMPLANTS.md).

**Clients:** no update needed. Every new clip is in the stock client base
pack. MEASURED: `base.d.krtr_qDcGGKK6e7e1Hjk2w.bpb` (md5 92bb6bfe…) is the
same file as the web client's cache and `builds/minimal-textures-stock-source`.
The clips are also in `base.m.bpb`. A server deploy is enough.

## Checks

- `game/tools/item_ground_art_verify.tscn` (headless): **56/56**. With the fix
  line removed it gives 29/56, which reproduces the bug. It checks:
  - every typed item's lootvid against its Godot ground and icon art;
  - that every FAMILIES clip is in the stock `.d` and the `.m` base packs;
  - Mirrored Warp against the live row;
  - an EUB boss chest's Mirrored Warp, and all 195 chest-pool items: the
    ground item (as `_native_gear` makes it) against the same item picked up
    and read back for the inventory.
- `research/tools/wire/item_ground_art_wire_check.py ROOT OUT` runs the real
  server process with a synthetic original client and checks:
  - the ItemDescriptions;
  - the CreateLoot from `/spawn chest mirrored_warp acrotic_warp`;
  - pickup, a travel, and the inventory slot coming back as the same type
    with `loot-mwarp`.

  Result: PASS.
- `needlebow_kulbeda_wire_check.py`: check 3b now expects the Needlebow's own
  `loot-nbow` icon with the Stonebow's `stonebow` shot. Result: PASS.
- `superior_implants_verify` 152/152, `new_items_verify` 137/137,
  `needlebow_kulbeda_verify` 30/30, `mission_drops_verify` 286/286.
- Server boot check: 0 SCRIPT ERROR or Parse Error.

## Not changed: Mirrored Warp's behaviour on the original client

The copy's family is still the Acrotic Warp (itemclass 10, subclass 0, sound
`pc.duskwing.awarp`, no obj vid). MEASURED from the live rows:

- the real Mirrored Warp (112) is itemclass 10, **itemsubclass 1**, sound
  `pc.duskwing.mwarp`, obj vid `mwarp`;
- the live Mimic (222) has the same shape, with `mwarp2`.

So on original clients a Mirrored Warp probably dashes as an Acrotic Warp, with
no mirror copy and the wrong sound. INFERRED: the client picks the mirror
dash by subclass; the retail server has no mirror code. This fix does not
change it, because it is a gameplay change. The likely fix is the family
`"Mimic"` plus obj vid `mwarp`, or the live row as it is.
