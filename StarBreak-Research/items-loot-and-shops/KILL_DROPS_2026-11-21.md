# Kill drops: what never drops, species rates, and leech — 2026-11-21

USER-REPORTED (2026-11-21, relayed): "sometimes things that aren't supposed
to drop items can drop items. For example, spikes in etl cant drop items like
hps nad stuff. The enemies in the mazes in sc cannot drop items. The ghosts
that block the way in sc and spawn forever cannot drop stuff, and they also
cannot be leeched." Then USER-REQUESTED: fix the slime-split and Fire Forest
boss-add drop rates the recordings showed.

## The rules (native `KillDrops`, `native/src/kill_drops.{h,cpp}`)

A kill rolls MissionDrops (health, ammo, EC, stat boosts, the Cathedral's UC)
only if `KillDrops.can_drop(props)`. That reads the object's own wire
properties, which the runs take from the recorded templates, so it covers
every run with no per-run list. `MissionDrops.roll` then takes a species'
own chance and items from `KillDrops.species_chance` / `species_mix`.

| rule | status | evidence (retail sessions only) |
| --- | --- | --- |
| an object with NOLEECH never drops | MEASURED | Lab brambles (`lab.brambled`, the "spikes") 0 of 8,060 kills (ETL 7,266, normal TL 794); Lab risers 0 of 3; `hulk.fgen` 0 of 34 (EGY 14, GY 20); `forest.bcbombx` + `forest.yjball` EFF 0 of 125 (3 single drops matched, each with a goblin's kill beside it; normal FF bcbombx 11 kills, 1 matched) |
| a shot (REMOVETYPE bit 2: a shield destroys it) never drops | MEASURED | `ice.maxe`/`ice.throwball` (removetype 3): normal FB 0 of 45; Elite 341 kills, 17 single drops with no other kill beside them but late and far (median 349 ms / 115 px; a kill's own 183 ms / 41 px), against ~177 at EFB's 0.52; `cave.energyglobe` (7) 1 of 168 (EFC's rate would give 23); `lab.leaf` (7) 1 of 4 |
| `city.barricade` never drops | MEASURED | 0 of 66 (EVQ 57, VQ 9); not NOLEECH, not a shot |
| the Cathedral maze's sentries (`sc.tshot`) never drop | USER-STATED | no live Cathedral floor was recorded |
| the Cathedral's corridor ghosts (`sc.wraith`) never drop and are not leeched | USER-STATED; the flag MEASURED | their recorded template (`sc_reference.zip maps/sc_run/dynamic-templates.json`) has NOLEECH (75 hp, 30 s lifetime), so the NOLEECH rule covers the drop |
| the Goblin Mother's goblings (`forest.gobling`) drop 0.16 a kill, health/ammo/EC only | MEASURED | EFF 30 of 189 (its boss room 27/153), normal FF 10 of 61 (boss room 10/51); all 40 health, ammo or EC; they rolled EFF's 0.46 with boosts |
| slime splits (`cave.smallslime`) drop 0.0065 a kill | MEASURED | EFC 7 of 1,173, normal FC 1 of 57; they rolled 0.22 (EFC) / 0.18 (FC) |

The regular enemies' rates stay: their retail rate here is the families'
own (EFF floor 0.45 vs 0.46, EFC floor 0.235 vs 0.22), so taking the goblings
and slimes out of them does not move them.

### Item ranks in normal missions (`KillDrops.max_modifiers`)

USER-STATED (2026-11-21, relayed): "regular missions can only drop
experimental items, not prototypes". An item's rank is its modifier count
(ItemData.MODIFIER_TIER_PREFIX: 0 stock, 1 Modified, 2 Custom, 3
Experimental, 4 Prototype). `MissionChests.mod_cap(map_id)` asks
`KillDrops.max_modifiers(is_elite)`: 3 in a normal mission, 4 in an Elite
one; every chest roll (standard gear, exotics, the Toaster lines, the normal
King Native's chest) is held to it.

MEASURED (`research/tools/kill_drops/loot_ranks.py`, every CreateLoot, our
server's sessions left out): the normal runs' chest gear never carries four
-- FB 17, FC 20, FF 34, TL 13, UB 24, VQ 20 modified items, 14 with three,
none with four (ST and GY recorded no chest gear). Elite chests do: 61 items
with four (EFB 4, EFC 22, EFF 6, EGY 16, ETL 3, EUB 7, EVQ 3). The existing regular rules
already gave at most three (boss standard 2-3, midboss 1-2, exotics 0-3,
BOSS_DROPS.md); the change bites on the normal Cathedral (`sc_run`,
`sc_patriarch`, `sc_bonesaw`, `hive`), whose chests rolled 0-4 ("stock to
prototype", WIKI, for the retail Cathedral, which had no Elite version; ours
has `esc_run`, which alone drops Prototypes). It now rolls 0-3 at even odds
(INFERRED odds, as before). Elite missions are unchanged. Shops are another
session's.

### Leech

Original clients leech themselves; the server applies none
(research/docs/NET_SMOOTHNESS.md 11.1). The wire's NOLEECH property
(Properties field 30, `noleech_`) is how the retail server marks an object
the client must not leech. The kernels create objects from the recorded
templates and full_run.gd publishes their props as they are, so a live
wraith already reaches the client with NOLEECH (kill_drops_verify: a wraith
the SC kernel made in the `engine` room carries it). No code change was
needed for leech. Retail objects carrying NOLEECH in the recordings and
templates: `lab.brambled`, `lab.risingzombie`, `lab.bigrisingzombie`,
`hulk.fgen`, `forest.bcbombx`, `forest.yjball`, `sc.wraith`, `sc.dropwall`.

Not covered: the Toaster's finisher leech is the server's own heal
(retail_game.gd `_toaster_finisher_leech`, USER-DECIDED "always counted");
a module claims it without naming the target, so it does not read NOLEECH.

## Which objects are which

- **ETL/TL "spikes"** = `lab.brambled`: the brambles a Bramble Shield throws
  (`fullrun_etl_live.cpp`; `fullrun_lab_hard.cpp land_spike`). 75 hp (TL 50).
- **SC maze** = `scmid03` (the reference's overview labels it "迷宫",
  maze; travel/door distance 1.54, SC_RUN_LAYOUT_2026-11-10.md). Its only
  enemies are `sc.tshot` sentries (1,000 hp): each `sc.tshooter` makes one
  and makes another 5-6 s after it is lost (`fullrun_sc_mech.cpp
  tshooter_child`). INFERRED that these are "the enemies in the mazes"; the
  other winding rooms (scmid05/08/11) hold ordinary tanks, a flytank, urn
  ghosts and the hive's vermin, which keep dropping.
- **SC ghosts that block the way and spawn forever** = `sc.wraith`: the
  corridor walls' emitters (`sc_wraith_emitters`, rooms scmid01/07/08/17/18)
  send one every 0.5-0.85 s for as long as the room runs.

## Affected objects per run

| run | never drop now | own rate now |
| --- | --- | --- |
| etl_run, tl_run | `lab.brambled`, `lab.risingzombie`, `lab.bigrisingzombie` (NOLEECH), `lab.leaf` (shot) | |
| efb_run, fb_run | `ice.maxe`, `ice.throwball` (shots) | |
| eff_run, ff_run | `forest.bcbombx`, `forest.yjball` (NOLEECH) | `forest.gobling` 0.16, no boosts |
| efc_run, fc_run | `cave.energyglobe` (shot) | `cave.smallslime` 0.0065 |
| egy_run, gy_run | `hulk.fgen` (NOLEECH; already no drop: not ownertype 2 here) | |
| evq_run, vq_run | `city.barricade` (already none where ownertype 1) | |
| sc_run, esc_run | `sc.wraith`, `sc.dropwall` (NOLEECH), `sc.tshot` (user) | |

Every other enemy drops as before (kill_drops_verify: 40 skeleton kills,
15 pickups; a goblin sworder 0.458 a kill).

## Method

`research/tools/kill_drops/survey.py` (kill matching of
research/tools/efb_retail/measure_elite_drops.py: a single-item CreateLoot
within 320 px and -150..750 ms of a kill; every bundle with its candidate
kills too) over the friend's recordings
(`builds/map-captures-20261121/Captures`, all 16 missions) and the older
SBPE captures (`~/Downloads/SBPE-Mac-Windows-Parity/{efb,efc,eff,etl,eub,evq}_captures`);
`explain.py` (for each drop, every kill that could explain it), `timing.py`
(time and distance of drops a class alone explains, against a kill's own),
`rooms.py` (per room kind, by the room's music), `bundles.py` (multi-item
loot beside a class). A drop near a NOLEECH object or a shot always had an
ordinary kill beside it, or lay far and late, as the drops of kills the
recorder missed do (ETL 42, EFB 24, EFC 161 single drops have no tracked
kill at all).

**Our own server's sessions are in the captures, MEASURED and left out of
every number:** retail boss rooms send an empty zone string, ours send the
map name (retail_game.gd worldprops `"zone": destination`):
`20261117-231938`, `20261117-234634` (eff, zone `forest_boss`),
`20261117-232210` (efc, `cave_boss`), and `20261118-002017` (etl, our
reference boss room, ETL_RETAIL_MECHANICS_2026-11-21.md). Every bramble drop
in the captures is in the last: 25 at the bramble's own spot (0 px), from
756 brambles our server destroyed (the user's bug on record). The eff ones
held 152 goblings our server spawned (no creator, removetype 0), none of
which dropped; a first reading took them for retail.

**Bundles:** single-drop matching misses multi-item loot. A goblin hive
leaves a two-item bundle (one gear item, one supply) every time (FF 5 of 5;
EFF_CAPTURE_FINDINGS.md "hives 10 of 10"), so hives are not a never-drop
species. The bundles beside thrown snowballs and axes on EFB floors are 4-5
item chest or Elite bundles 176-301 px away.

## Follow-ups found (not changed here)

- Goblin hives: retail always leaves a gear + supply bundle; ours roll one
  ordinary drop (0.46).
- `cave.nativeswarmer`: EFC 22 of 387 (0.057), FC 1 of 64 (0.016); ours roll
  the run's 0.22 / 0.18. Drill bats EFC 20 of 391 (0.051) with boosts; ours
  0.0189 (supplies only, efc_run's DROP_CHANCE).
- At the Goblin Mother's death retail removes her live goblings (reason
  INTERNAL, no drop).
- Standalone missions that call `WorldHost.drop_supply` (forest.gd, lab_mid,
  city.gd, ...) do not pass the object, so KillDrops is not applied there.

## Checks

- `game/tools/kill_drops_verify.tscn` (a live sc_run): 49/49 (with 400 chests each of the
  normal runs, hulk_normal and the normal Cathedral maps: most 3 modifiers; Elite efb/eff/esc
  still 4).
- Server boot (`starbreak_server.tscn -- --map=eschaton --duration=20`):
  0 SCRIPT ERROR, 0 Parse Error, STARBREAK_SERVER_READY.
- Library: macOS template_debug only (game/bin, sha256 a063aacf…). Release,
  Windows and Web libraries were not rebuilt; without the class every kill
  may drop and rolls its run's rate, as before.
