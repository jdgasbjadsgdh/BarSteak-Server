# Modifiers rolled more than once on one item

USER-REPORTED 2026-11-15 (relayed by the main session): "In the real game some
items can roll two of the same modifier, but our server only ever gives one.
Woven and Valenki can both have 2 crit chance modifiers, but `/give valenki
crit chance crit chance` gives only one. Hyrsts (Duskwing) can have 2 crit
chance modifiers." The task: find which modifiers repeat on real items and how
often, keep those repeats through /give, chests, the client's StatBoosts,
saves and relogs, and allow no repeat the real game does not.

## Evidence

1. **MEASURED, the live server's items.** Every item record in the user's SBPE
   recordings (`~/Downloads/SBPE-Mac-Windows-Parity/{efb,efc,eff,etl,eub,evq,key}_captures`):
   CreateLoot drops (chests) and the recording player's own kit, bays and Home
   stash. All sessions are the live game's (accounts tajchhabra and
   Joe102983012) except three KEY sessions of 2026-11-09 recorded on BarSteak
   (accountid `barsteak-dev-2..4`), which are left out: 517 distinct live records.
   `research/tools/sbpe_mac_elite/repeat_rolls_scan.py ROOT CAPTURES OUT`
   lists, per item, the most times each stat appears on one record.
2. **The StarBreak wiki** (starbreak.fandom.com: Wildfire, Duskwing, Ironclad
   and Fabricator Gear pages, read 2026-11-15). Each modifier is listed with
   "(n)", the most times it rolls; a modifier shown as its result ("Range:
   420", "Cooldown: 1000") is a single roll.
3. The affix guide (`sc_reference.zip` `data/mechanics/item-affix-guide.json`)
   gives each item's pool and one value per stat, never a count.

How the live server sends a repeat (MEASURED): one StatBoost per roll, the
same stat twice, each with one roll's value -- e.g. a Hyrst `[23 200, 23 200]`
-- in chests and in kits alike; 54 of 517 live records repeat a stat, none carries two
rolls in one StatBoost. Only the BarSteak sessions do (a Kunai `33 3` and
`45 2`, a Resilient Woven `11 10`, a Volta `57 -100`, a Swarmer `36 4`): this
server's own merged encoding before this change. Saves made before it still
hold such records; the server reads both forms (and sends a saved record back
as it is). The original client writes a tooltip line per StatBoost
(DECOMPILED `ItemToolTip::addModLabel`), so a repeat shows as two lines, as on
the live server.

## The table

"Most" is the most rolls of that modifier on one item. MEASURED = seen on a
live item (the count of such records in brackets); wiki = the wiki's "(n)".

| Items | Modifier (stat, one roll) | Most | Rests on |
|---|---|---|---|
| Hyrst, Durable, Augmented, Reinforced, Resilient Hyrst | Base Crit Chance (23, +2%) | 2 | MEASURED on all five tiers (9 of 25 live records); wiki (2); USER-STATED (relayed) |
| | Movement Speed (11, +5), Base Crit Damage (20) | 1 | wiki (1); never twice in 25 records |
| Woven, all five tiers | Movement Speed (11, +5) | 2 | MEASURED on Woven, Durable, Reinforced, Resilient (6 of 15 live records); wiki (2) |
| | Base Crit Chance (23, +2%), Base Crit Damage (20) | 1 | wiki (1); never twice in 15 live Woven |
| Valenki, all five tiers | every modifier | 1 | wiki (1); never twice in 14 live Valenki |
| Plating, all five tiers | Damage (18, +5%) | 2 | MEASURED on four tiers and type 245 (7 of 13 live records); wiki (2); USER-STATED 2026-10-19 |
| Dancers (Deepfire .. Direfall, Quickstep), Volta, Trinity, Telson, Gavotte | Cycle Time (57, -50) | 2 | MEASURED on Deepfire, Everdawn, Fellwhip, Volta (7 of 23 live records); wiki (2) on every row |
| Volta, Trinity | Dances / Shots (36, +1) | 2 | wiki "+1 Dance (2)" |
| Telson, Gavotte | Dances / Shots (36, +2) | 2 | wiki "+2 Dances (2)" |
| Mangonel, Scorpion | Cycle Time (57) | 1 | wiki "Cooldown: 1000" (one roll); one live Mangonel, one 57 |
| Antiphons (Defiant .. Blasphemous) | Blockers (36, +1) | 2 | MEASURED on Defiant and Blasphemous (and once on Invidious, Mocking); wiki "Blockers: +1 (2)" |
| Macrons | Simultaneous (45), Shrapnel (46, +5) | 1 | wiki (1) |
| Aescs (Biting, Falcate, Keen, Violet, Radiant, Gnawing, Haunting) | Simultaneous (45, +1) | 2 | MEASURED on Biting, Falcate, Keen, Gnawing (8 of 38 live records); wiki (2) |
| Baetyl; Lancet, Baculus | Simultaneous (45, +1) | 2 | wiki (2) |
| Kunai, Kulbeda | Bounce (33, +1) / Simultaneous (45, +1) | 3 / 2 | wiki (3) / (2) (already so) |
| Repeaters (Kantikoy .. Aerolith) | Shots (36, +1), Bounce (33, +1) | 2 each | MEASURED Bounce on Compound; wiki (2) (already so) |
| Needlebow, Stonebow, Arblast, Dragoon, Bombard | Bounce (33, +1) | 2 | wiki (2) (already so) |
| Blasts (Empowered .. Furious, Forceful, Fireform), Scattered Blast | Blasts (36, +1; Scattered +2) | 2 | MEASURED on Empowered, Withering, Voracious, Furious, Fireform, Scattered (already so) |
| Swarm Cluster, Hydra | Bombs (36, +2) | 2 | MEASURED on a Hydra `[36 2, 36 2]`; the Swarm Cluster shares its wiki row and guide pool |
| Cluster | Bombs (36) | 1 | no repeat seen (6 live Clusters); not inferred |
| Swarmer, Locust, Triad | Missiles (36, +2) | 2 | MEASURED on Swarmer (already so) |
| Adjudicator, Quaestor | Plinks (36, +2) | 2 | MEASURED on both (already so) |
| Preceptor | Height (36, +1) | 2 | wiki "Height: +1 (2)" |
| Burner, Hotfoot | Burns | 1 | no count on the wiki; no repeat seen |
| Frags (Improved .. Unstable) | Max Ammo (4, +1) | 2 | wiki "Max Ammo: +1 (2)"; one live roll is 4 +1 |
| Blockers, Enraged, Enlarged Blockers | Blockers (36, +1) | 1 | wiki "+1 Blocker (1)"; one 36 on each of 3 live records |
| Motley | Spin Time (53, +200 ms) | 1 rolled, 4 by admins | USER-REQUESTED 2026-11-15 (admins only); unchanged |
| everything else | every modifier | 1 | wiki (1) / no repeat seen |

**Woven and Valenki crit chance.** The user's message says both can carry two
Base Crit Chance. The wiki says "(1)" for both and none of 15 live Woven and
14 live Valenki records has a second 23 (several carry three rolls). The Hyrst,
the Duskwing body, does carry two (8 live records). So both stay at one here,
and `/give valenki crit chance crit chance` says "Base Crit Chance rolls once
on Valenki; the repeat was ignored." To allow two anyway: `_fabricator_body_modifiers`
(Woven, `item_database.gd`) and the stat-23 branch of `R4Gear.modifier_specs`
(Valenki).

## What changed

- `game/scripts/item_database.gd`: Hyrst Base Crit Chance 2 (a count
  modifier); Woven Movement 4 -> 2; Blockers 4 -> 1; Dancer Cycle Time 4 -> 2
  (mortar drones 1); Dances/Shots 4 -> 2; an Antiphon's guide affix 46 +5 is now
  the live Blockers 36 +1, up to 2 (the client's DroneMaker reads 36, nothing
  reads 46 on a drone: `FABRICATOR_NATIVE_FINDINGS.md`); Swarm Cluster and
  Hydra Bombs 1 -> 2; Frag Max Ammo is +1 a roll, up to 2 (was one +2 roll).
- `game/scripts/items/r4_gear.gd`: Augmented/Reinforced/Resilient Hyrst Base
  Crit Chance 2; Simultaneous 1 -> 2 (Aescs, Baetyl, Lancet, Baculus);
  Preceptor Height 1 -> 2.
- `game/server/retail_character.gd`: `item_boosts` (static) sends every count
  modifier as one StatBoost per roll (it merged them into one: `11 10` for two
  Woven rolls); `godot_item` adds up StatBoosts of one stat (it kept the last
  one: a two-crit Hyrst read back as one roll). `retail_game.gd _item_boosts`,
  a second copy of the old rule, calls it.
- `game/scripts/admin_commands.gd`: `/give` says when a repeat is past the
  item's limit (`_repeat_notes`).
- Unchanged and checked: `/give`'s parser already added a step per repeat of a
  count modifier; chests (`MissionChests.roll_gear`) roll a repeat up to the
  limit; `not_in_real_game` still keeps the Motley's stacked Spin Time to admins
  and lets anyone spawn a real repeat; the compact profile (`compact_save.cpp`)
  and JSON keep StatBoost lists as they are; the client's own reports (pickups,
  stash moves) are stored as reported. No shop sells modded gear. No native
  code changed in this first pass (the second, below, adds the load-time split).

## Checks

- `game/tools/duplicate_modifiers_verify.tscn` 399/399: every item's limits
  against this table; /give (and its note); 6000 chest rolls per item reach a
  repeat and never pass the limit; StatBoosts per roll and back, from split and
  merged live records; the command model rewriting a character
  (`write_native`, as /reset and /loadcode do); `write_profile` /
  `read_profile`.
- `research/tools/wire/duplicate_modifiers_wire_check.py ROOT OUT [PORT]`
  18/18 (the server process, synthetic clients): the drops' StatBoosts; the
  Valenki refusal; a semi-admin's two-crit Hyrst (and still no stacked Spin
  Time); pick up -> relog -> profile file -> server restart.
- Updated for the new limits: `blockers_verify` (also its stale stat-46
  expectation: Blockers go out as 36 since 2026-11-12), `fabricator_body_verify`,
  `cluster_pools_verify`, `volta_verify`.
- Not run: the real client's tooltip (the user's own StarBreak client was open;
  the standing rule is not to launch a test client then). The records sent are
  the live chests' own, StatBoost for StatBoost.

## Second pass (2026-11-17): a line per roll everywhere

USER-STATED 2026-11-17 (relayed): "in starbreak, if u have two of the samae
modifier they aren't combined. For example, a kunai with two simultaneous
modifiers doesn't have a simultaneous +2 modifier, it has simultaneous +1, and
then another simultaneous plus 1 under it. Find everywhere were this can be
implemented."

The Kunai's limits were already right (Simultaneous 2, Bounce 3: wiki, the
Kulbeda row it shares; 4 live Kunai/Kulbeda records, none repeating), and
every item the server makes has gone out a StatBoost per roll since the first
pass. Three places still showed or kept "+2":

1. **The Godot game's tooltip** (`ItemData.modifier_tooltip_lines`): one line
   per modifier, its ranks added up -- "Simultaneous: +2", "Bounce: +2", "Base
   Crit Chance: +4%", "Damage: +10%". Now a line per roll. A roll folded into
   a row the item has at stock (a Woven's Movement Speed, a Volta's Shots, a
   Hydra's Bombs) stays folded, as the user's captures show
   (`tooltip_modifier_verify`). `/give`'s reply names each roll ("Simultaneous,
   Simultaneous", was "Simultaneous rank 2").
2. **Saves from before the first pass.** This server merged rolls until
   2026-11-15 (its own recorded sessions: a Kunai `45 2` and `33 3`, a Woven
   `11 10`, a Volta `57 -100`), and a saved record went back to the client as
   it was. Now `StarBreakServer::prepared_player` (C++, beside `rehome_stash`)
   splits them as a save loads (`split_rolls`, logged `STARBREAK_ROLLS_SPLIT
   <name> <n>`), with the table `RetailCharacter.roll_steps()` gives it at
   start (`set_roll_steps`; {item type: {stat: one roll's val}} of every
   modifier rolled more than once). A val that is not a whole number of rolls,
   a stat with no roll step, or one roll stays as it is.
3. **Kept records in GDScript**: `native_item` of an item read from a record
   (`godot_item`'s meta: /reset, preset gear) and `/loadcode`'s native part
   (`split_character_rolls`) split the same way (`RetailCharacter.split_rolls`,
   the C++ rule's GDScript twin).

### Every path, audited

| Path | State |
|---|---|
| `/give`, `/spawn chest` (`AdminCommands` -> `RetailCharacter.native_item` / `item_boosts`) | correct since the first pass |
| Mission, boss and midboss chests, ESC Prototype rolls (`MissionChests.roll_gear` / `roll_prototype`, per rank) | correct |
| Perf / preset chests, the starting, stock and owner kits (`write_native`) | correct (built from ranks) |
| `/reset`, `/loadcode` | fixed (kept records and old codes split) |
| Saves and relog, room hosts (`attach_profile` -> `prepared_player`) | fixed (old saves split on load) |
| Compact profile codec (`compact_save.cpp`), JSON | correct (lists kept as they are) |
| Ground drops, pickups, trades, stash moves (the client's own records, reported back) | correct (stored as reported; split at the source) |
| Godot game tooltip, `/give` reply | fixed |
| Godot game saves / web accounts (`web_accounts.gd`: ranks, not StatBoosts) | not applicable |
| Toaster / Ancient gear, dispenser, Toaster chest drops (`ExtraShells.give_gear`, `chest_item`) | correct: distinct modifiers, once each (USER-REQUESTED 2026-11-13), each its own StatBoost |
| Superior implants, keys, Super Stats (`RetailCatalogue`) | not applicable (fixed boosts, no modifiers) |
| Full-run loot in C++ (supply drops, ETL/EST boss and midboss chests) | not applicable (no StatBoosts) |
| Shops: hats, skins, Santa, UC exchange | not applicable |
| Derelict (its chests and drops: `MissionChests` / `MissionDrops`, family `derelict`) | correct (the chests' gear is `roll_gear`'s; drops are pickups) |
| Web client (`inject.js`) and desktop add-on cards (`retail_menu.cpp`) | not applicable: Toaster base-prop lines only; the client writes its own modifier lines, a line per StatBoost |
| C++ glue (`server_glue_*.cpp`) | not applicable (publication rows, node walk, credit) |

### Checks (second pass)

- `duplicate_modifiers_verify` 431/431 (with a library built with
  `split_rolls`; on this checkout's `game/bin` library the two C++ checks
  print SKIP): the tooltip and /give lines, the roll table, the GDScript split
  on merged / one-roll / uneven records, a kept record's way out, a whole
  character (kit, stored shell, stash, fallen shell), and the C++ split the
  same as the GDScript.
- `duplicate_modifiers_wire_check.py ROOT OUT [PORT] [GAME]` 23/23 with
  `BARSTEAK_GLUE_NATIVE` unset and `=0`: phase 5 writes Cy's save with a
  Kunai `[33 3, 37 80, 45 2]` and a stashed Woven `[11 10, 23 200]`; it loads
  `[33 1, 33 1, 33 1, 37 80, 45 1, 45 1]` and `[11 5, 11 5, 23 200]`, logged,
  saved, and so after the next relog. With the old library phase 5 fails
  (4 checks): the bug as it was.
- `r4_gear_verify`: Resilient Plating's tooltip now lists "Damage: +5%" twice.
- Native: only `starbreak_server.cpp` / `.h` changed; the macOS debug
  library was built in a scratch folder for the checks. `game/bin` was not
  rebuilt (none of its libraries has `ServerGlue` either).

## Found, not changed (values, not repeat counts)

- Hyrst Base Crit Damage: live `20 25` (+0.25x; wiki +0.25x), ours 0.5x.
- Cluster Bombs: live `36 1`, ours +2 (USER-STATED 2026-11-11 "+2").
- Mangonel Cycle Time: live `57 -250` (wiki 1250 -> 1000), ours -200.
- Hotfoot Burns: live stat 46 +2, ours stat 36.
- Arblast / Dragoon Shots: live `36 2` / `36 3`, ours 4.
