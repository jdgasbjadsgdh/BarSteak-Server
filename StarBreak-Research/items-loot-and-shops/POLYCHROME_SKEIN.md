# Polychrome Skein (Duskwing main)

USER-REQUESTED 2026-11-11: "it's the same as a motely, just different damage
and has the pchrome skein sound when it hits. The damage is 15-35. it also has
the same modifiers as motley".

## What it is

- **Godot** (`game/scripts/item_database.gd`, `_define_polychrome`): id
  `polychrome_skein`, "Polychrome Skein". It's a copy of the Motley with these
  differences:
  - damage 15–35 (the Motley's is 35–55);
  - map `pskein`;
  - ground and icon art `loot-pskein` (`bpb_content_registry.gd`);
  - `/give` names `polychrome` and `pskein`.

  It keeps the Motley's slot, Duskwing-only, 600 ms spin, 3 hits, the `pskein`
  swing and spin, and the same modifiers with the same steps: crit chance,
  crit damage, spin time and leech, but no Extra Hit.
- **Art:** the `pskein` block's own default parts draw the Polychrome, and
  `pskein2` substitutes the Motley into them (RESUME_HERE.md). So no art
  work was needed.
- **Sound:** its ground swing plays `pskein` (`sfx/pc/duskwing/pskein.ogg`).
  The Motley's stays silent (USER-STATED earlier). `Player.SILENT_GROUND_SWINGS`
  is now keyed by item id (`motley`), not by swing family, because both items
  share the `pskein` family. It spins with exactly the Motley's spin sound
  (USER-STATED 2026-11-11: "the polychrome and motely have the same spin
  sound"). That was already so and nothing changed: Player plays
  `<family>spin`, both are `pskein`, and the live catalogue gives both the
  same altsound, `pc.duskwing.pskeinspin`.
- **Original client:** the bundled live catalogue already has it, as type 46
  (MEASURED, `sc_reference.zip`):
  - "Polychrome Skein", Duskwing only, tier 2;
  - aaid `pskein`, imagemap `pskein`, loot `loot-pskein`;
  - damage 15–35, movetime 600, hit effect `pskeinfx`;
  - sound `pc.duskwing.pskein`, spin sound `pc.duskwing.pskeinspin`.

  The client plays the item's own sound; the Motley (216) has
  `pc.duskwing.pskein2`. The Godot item maps to 46 by its name
  (`RetailCharacter._item_type`). Its modifiers map to the native stats 24
  (crit chance), 25 (crit damage), 50 (leech) and 53 (spin time), as the
  Motley's do. A saved type-46 item reads back as the Polychrome.

## Where it appears

It matches the Motley:
- The Motley is in no drop or chest table. Its only places are the starting
  profile's Duskwing loadout and so the perf chest. So the Polychrome is in
  no drop table either.
- The perf chest's Duskwing kit (`AdminCommands.PERF_EXTRA_GEAR`) has it, with
  the Motley's preset roll: one step each of crit chance, crit damage, leech
  and spin time.
- `/give polychrome` works in Godot and on the original-client server, where
  it drops a type-46 item at the player's feet.
- Not added to the starting profile, so new characters' kits are unchanged.
- Nothing in the key reward or score code lists skeins.

## Tests (2026-11-11)

- `game/tools/polychrome_verify.tscn` (headless): **19/19**, including the
  shared spin sound in Godot and in the catalogue. It covers:
  - the item against the Motley: fields, the modifier set and steps, the map;
  - the art keys and the swing-sound rule;
  - the sound files;
  - `/give polychrome`;
  - the perf chest;
  - a real StarBreakServer catalogue: type 46's name, sounds, map, 15–35
    damage and `pskeinfx`;
  - the native item: type 46 with stats 24/50, the same boosts as a Motley,
    and reading it back.
- `research/tools/wire/polychrome_wire_check.py ROOT OUT`, on port 53332:
  **PASS, 15/15**, including the same altsound as the Motley. It covers: item 46 described with 15–35 damage, sound `pc.duskwing.pskein` (the Motley: `pskein2`), spin `pskeinspin`, the Motley's aaid and movetime, map `pskein`, `pskeinfx`; `/give polychrome` dropping type 46; leech, crit chance, crit damage and spin time each giving the same boost as on a Motley; Extra Hit refused for both; no script errors.

## Not verified

- Not seen in a real client.
- The spin sound and swing art in the original client come from its own
  data for type 46; I haven't seen them played.
