# The Arblast line: Arblast, Dragoon, Bombard (Wildfire main)

USER-REQUESTED 2026-11-11: "also add the dragoon's modifiers, and fix the
arblast's modifiers. Dragoon, bombard and arblast have different base
modifiers, but the same modifiers".

## The live rows (MEASURED, sc_reference.zip catalogue, decoded by name)

All three are aaid `arblast`, emitsound `pc.wildfire.arblast`, Wildfire
only, slot 256, jitter 12. Each has one shot object: 14 × 14, lifetime 360,
speed 160, speedjitter 30, angle 6. They differ only in:

| | type | tier | shots (numsubs) | damage | art (imagemap, shot vid, loot) |
|---|---|---|---|---|---|
| Arblast | 5 | 1 | 6 | 8–18 | `arblast`, `loot-arblast` |
| Dragoon | 150 | 3 | 7 | 12–22 | `arblast2`, `loot-arblast2` |
| Bombard | 208 | 5 | 8 | 16–26 | `arblast3`, `loot-arblast3` |

So the "different base modifiers" are damage and shot count. Before this
change our Arblast was a placeholder at 5–15 with the wrong pool, and the
Dragoon had nothing.

## Built (`game/scripts/item_database.gd`, `_define_arblast_kin`)

- The Arblast and the Dragoon are now real, combat-ready weapons. Each is
  the Bombard with its own damage, shots and art:
  - rig map `arblast` / `arblast2`;
  - shot, impact and fizzle from their own catalogue clips, in the Bombard's
    clip layout (`fx/arblast/*`, `fx/dragoon/*` in
    `bpb_content_registry.gd`);
  - loot art `loot-arblast` / `loot-arblast2`.
- **The same modifiers:** the Bombard's pool (`_bombard_modifiers`): Range,
  Shots, Quick Shot, Armor Piercing, Penetrating, Explosive Ammo, Bounce. Each
  gives the same native boost on all three. The live affix guide
  (`data/mechanics/item-affix-guide.json`) lists only the Bombard for this
  family, so the Arblast's and Dragoon's pool rests on the user's statement.
- **Their flight is the Bombard's as built:** fan step 6, angle jitter 12,
  speed jitter 32, box 16, 400 ms cadence. Those were MEASURED off the user's
  Bombard capture (MEASUREMENTS.md). The catalogue says speedjitter 30 and
  14 × 14 for all three; I left the Bombard as measured and gave the others
  the same.
- **The Bombard's explosion is not a base trait.** Its
  `projectile_explosion_*` fields are only Explosive Ammo's burst
  (`setExplosive(16, 400, "bulletx")`). The live rows have no explosive
  field, and the affix guide lists explosive (stat 34) as rollable with
  default 0. None of the three explodes at stock; with Explosive Ammo all
  three burst the same way.
- `/give arblast` (also `ar blast`, `arblast1`), `/give dragoon` (also
  `arblast2`) and `/give bombard` (`bomb`, `arblast3`). On the
  original-client server they are types 5, 150 and 208 by name, and read back.
- **Drops:** unchanged. The Arblast was already in the EFF chest pool and the
  Dragoon in EUB's; they were placeholders there and now work.
- `R4Upgrades.NO_RECORD` still lists both, but it only rebuilds placeholders,
  so it now leaves them alone.

## One discrepancy, not changed

The affix guide gives the Bombard's Shots affix a default of 2. Our Bombard
(and so all three) adds 4 shots a rank. That matches the user's captured
Prototype Bombard: Shots 12 = 8 + 4. I kept the captured value.

## Tests (2026-11-11)

- `game/tools/arblast_line_verify.tscn` (headless): **52/52**. It covers:
  - each item against its live row and the Bombard: flight, the same pool and
    steps, no stock explosion, the art loaded;
  - `/give`;
  - a rolled Dragoon (11 shots, exploding);
  - a real StarBreakServer catalogue: types 5, 150, 208;
  - the native types, one roll giving the same boosts on all three, and
    reading back.
- `game/tools/bombard_probe.tscn` still passes **70/70**: the Bombard is
  unchanged.
- `research/tools/wire/arblast_line_wire_check.py ROOT OUT`, on port 53335:
  **PASS, 19/19**. It covers:
  - the three rows as described to the client, with one flight;
  - `/give` of each dropping its type;
  - each of the seven modifiers giving the same boost on all three;
  - Crit Chance refused for all three;
  - no script errors.

## Not verified

- Not seen in a real client or fired on screen in singleplayer.
- The `arblast`/`arblast2` shot clips' state order is assumed from the
  Bombard's `arblast3` layout (0 shot, 1 impact, 2 fizzle). They load, but I
  haven't seen them played.
