# Boss and midboss drops — the live game vs BarSteak (2026-11-15)

Asked for (relayed): "go in the data and see if u can figure out how drops
from bosses and midbosses work". Then USER-REQUESTED the same day: "once u
figure it out, implement the drops into every map. Also, make precise not
able to drop on soidals and jansky, and boucne from being able to drop on
bombard, dragoon and arblast." What was built is in **Implemented
(2026-11-15)** at the end. Nothing is deployed or committed.

**MEASURED** = counted in the recordings below. **WIKI** = the StarBreak wiki,
read 2026-11-15 (cross-check only). **INFERRED** = a reading of the data that
the data does not prove.

## Evidence

- **254 recorded live sessions, read only.** 247 come from the Mac elite recorder
  (`~/Downloads/SBPE-Mac-Windows-Parity/{efb,efc,eff,etl,eub,evq}_captures`,
  2026-10-20 to 2026-11-07, accounts Hashem, tajchhabra, neegy and Shittos). The
  other 7 are one regular Frozen Blight run from the Windows map recorder
  (`~/Downloads/MapWork_mapdata_FB.zip`, 2026-11-10). None of them was recorded on
  BarSteak. The KEY lobby sessions were left out because they are in an older
  format and have no chests in them.
- **The tools:** `research/tools/boss_drops/scan_sessions.py` writes one JSON file
  per session. It holds every CreateLoot, every server StatBoost, the player
  shells in each room, every server enemy object, and every loot or chest object
  in the player's own sub-world, with its lifetime.
  `research/tools/boss_drops/analyze.py` builds the tables used in this doc. Its
  output is `research/artifacts/boss_drops/analyze_output.txt`, and every chest is
  one row in `research/artifacts/boss_drops/chests.json`.
- **How a chest is classified.** A chest is a CreateLoot with 2 or more items (the
  client turns it into its own Chest). It is a **boss** chest when it arrives
  within 2 s of STAT_DEED (15) in a `*_boss` music room. All 33 deeds came with
  one, at Δt 0.000 s. It is a **midboss** chest when it arrives with the Midboss
  Kills charStat (59/7). All 22 came with one, at Δt 0.0 s. It is a **secret**
  chest when it arrives with the Secrets charStat (59/9); there are 3. Everything
  else is "other": 119 bundles from big regular enemies, plus EUB's wave chamber.
- **Total:** 33 boss chests (32 elite, 1 regular), 22 midboss chests (21 elite,
  1 regular), 3 secret chests, 119 other bundles and 298 pieces of boss or
  midboss gear.
- **The 2026-11-05 chest table in MISSION_DROPS.md was partly wrong.** It found
  midboss chests by position and HP, so it counted regular-enemy bundles as
  midboss chests. That is where its "boosts in 0-67 % of midboss chests" and
  "1-5 gear" came from, and `mission_chests.gd` `MID` still uses those numbers.

### Item types not in the catalogue

These types were identified by elimination: each chest's item list was compared
with the loot art the same chest threw. The tier-2 boosts were already known from
MISSION_DROPS.md.

| type | item | art |
|---|---|---|
| 20, 23, 125, 137, 141 | Max Health, Max Ammo, Movement Speed, Crit Chance and Crit Damage Boost 2 | `loot-maxhealth2` and so on |
| 99, 100, 101, 107, 201 | Fungus Cave, Underground Base, Graveyard, Strands and Vanquished Key (KEY_DEPOSITORY.md) | `loot-cavekey`, `-dumbkey`, `-hulkkey`, `-junglekey`, `-citykey` |
| 68 | tier-2 exotic Macron (the Skiff line): the Mechanized Macron, in BarSteak since 2026-11-21 ([MECHANIZED_MACRON.md](MECHANIZED_MACRON.md)) | `loot-mmacron` |
| 193 | Needlebow (tier-2 exotic) | `loot-nbow` |
| 112 | tier-3 exotic Warp (the Mimic line) | `loot-mwarp` |
| 79 | Inferior Delites (implant) | `loot-idelites` |
| 156 | tier-4 Blast | `loot-blast4` |
| 245 | Reinforced Plating | `loot-icbody4` |

A loot item's StatBoosts are its rolled modifiers only. None of the 535 chest
gear items carries its catalogue base stats, so "modifiers" below means the
number of StatBoosts on an item. A repeated modifier counts once per roll
(DUPLICATE_MODIFIERS.md).

## Answers

| Question | Answer | Confidence |
|---|---|---|
| What drops | Each boss and each midboss drops exactly one chest, and only to players in the room: a single multi-item CreateLoot in the same server tick as the kill. Bosses and midbosses drop no loose items of their own. | High: 33 of 33 deeds and 22 of 22 midboss kills |
| Shared or personal | Each player gets a chest of their own. CreateLoot goes to one client, and the chest and everything it throws are objects in that player's own sub-world (source 2), never in the server world. Chest size does not grow or shrink with group size (1 to 23 players). Keys differ from player to player (see the next section). Whether two players' **gear** rolls are identical cannot be measured: no kill was recorded from two clients. | High for "own chest"; unknown for "same items" |
| Tiers and rarities | Standard gear is always the mission's grade: EFB, EFF and FB tier 1; EFC and EVQ tier 2; EUB tier 3; ETL tier 4. Exotics (build 1) come **only from boss chests**, **exactly 3 per elite boss chest** (32 of 32; the regular FB boss gave 2), from a fixed list for each mission. Midboss chests and regular bundles never hold an exotic (0 of 141). | High |
| Modifiers | Modifiers depend on the source's loot tier (the next section). Elite boss standard gear has 3 (74 %) or 4 (26 %). Elite midboss standard gear has 2 (60 %) or 3 (40 %). Elite exotics have 1 to 4 (47/28/15/10 %). Regular missions are one tier lower. | High for elite; low for regular (one run) |
| Guaranteed contents | Elite boss chest: 5 boosts of the mission's MK, 4-6 EC pieces, 3 exotics, 2-5 standard gear, and a health or ammo pack 62 % of the time. Implant Slot 1 and one Inferior implant appear from the mid-tier missions up; keys for players who took part. Elite midboss chest: 2 boosts, 3-5 standard gear, and exactly one health pack, ammo pack or EC piece. No UC in any of the 177 chests and bundles. | High (n = 32 and 21) |
| Timing and despawn | The chest appears in the kill's tick. It lives 120 s on the client, opened or not. The client throws one item every 0.20 s. Thrown gear, keys and implant slots last 120 s; EC, boosts, health and ammo last 15 s. | High |
| Difficulty, score, damage | Elite and regular differ by one loot tier (one FB run, which agrees with the wiki). Score: STAT_TOTALSCORE goes up by a fixed amount per mission (EFF/EFB 20, EFC 40, EUB 80, ETL 160) and the chest does not depend on it. The callout changes nothing in the chest (gear 6.44 per chest with and without one). Damage or participation: a player in the room only 7-21 s before the kill still got the full chest, **but late joiners got no keys** (3 of 3; see below). | High for chest, score and callout; medium for keys |

## Details

### Boss chests (elite, n = 32)

| | EFB (1) | EFF (5) | EFC (16) | EVQ (3) | EUB (5) | ETL (2) |
|---|---|---|---|---|---|---|
| items | 22 | 23-28 | 19-28 | 18-27 | 17-21 | 18 |
| boosts (tier) | 5 (1) | 5 (1) | 5 (2) | 5 (2) | 5 (3) | 5 (4) |
| exotics | 3 | 3 | 3 | 3 | 3 | 3 |
| standard gear | 3 | 4 | 2-4 | 3-4 | 3-5 | 3 |
| Inferior implant | 0 | 0 | 0 | 0 | 3 of 5 | 2 of 2 |
| Implant Slot 1 | 0 | 0 of 5 | 8 of 16 | 2 of 3 | 5 of 5 | 2 of 2 |
| EC pieces | 4 | 4-6 | 4-6 | 4-5 | 4-5 | 4-5 |
| health or ammo | 1 of 1 | 4 of 5 | 8 of 16 | 3 of 3 | 3 of 5 | 1 of 2 |
| keys | 6 | 5-10 | 0, or 5-10 | 0, 8, 9 | 0 (5 of 5) | 0 (2 of 2) |

- **Boosts:** always 5, all at the mission's MK, drawn from that zone's four
  stats (MissionDrops.ZONE_STATS agrees: EFC gives crit chance, jump, max HP and
  speed; EUB gives damage, armor, jump and crit chance; and so on). The regular FB
  boss gave 3.
- **EC denominations** across the boss chests: 1 EC 59 %, 5 EC 28 %, 10 EC 13 %,
  25 EC 0.6 % (160 pieces).
- **Exotic lists** (boss chests, counts):
  - EFF: Arblast 5, Telson 4, Lancet 4, Haunting Aesc 2. This is exactly the
    wiki's Elite Fire Forest boss list.
  - EFC: Blockers 10, Adjudicator 10, Polychrome Skein 9, Cluster 7, T2 exotic
    Macron 6, Needlebow 4, Trinity 2.
  - EVQ: Empyreals 3, Tripwire 2, Hotfoot 2, Kulbeda 1, Mangonel 1.
  - EUB: Boosters 4, T3 exotic Warp 4, Swarmer 3, Balefire Skein 3, Dragoon 1.
  - ETL: Double Bandolier, Burner, Stonebow, Abiding Warp, Volatile Gliders and
    Enraged Blockers, 1 each.
  - EFB: Triad 2, Jansky Repeater 1. Regular FB: Skyfire Skein, Jansky Repeater.
- **Keys.** EFB/EFF give Vanquished, Fungus Cave and sometimes Strands or
  Underground Base. EFC gives Underground Base 57, Strands 45 and Graveyard 4.
  EVQ gives Underground Base 9 and Strands 8. The regular FB boss gave 2
  (Vanquished 1, Fungus Cave 1).
  - **No keys in any EUB (5) or ETL (2) chest.** This includes players who had
    been in the room for 220-337 s, so it is not only a matter of arriving late.
  - **No keys for late joiners in EFC and EVQ:** the three keyless chests there
    went to players who entered the boss room 43, 70 and 22 s before the kill.
    Every EFC or EVQ player who got keys had been there 108-379 s.
  - The callout does not decide keys: 4 players with no callout got keys.
  - INFERRED: keys need some participation, such as damage dealt or time in the
    fight. That fits the per-map damage minimums the user set for BarSteak's key
    grant. The WIKI ("guaranteed drop from boss chests") does not mention either
    exception.
- **Implant Slot 1** (type 51; MK1 missions never): EFC 50 %, EVQ 2 of 3, EUB
  and ETL always. Whether a player gets it does not depend on how many implant
  slots their shell already has (`charprops.impslots` was 1 in most of these
  chests). MEDIUM: small counts.

### Midboss chests (elite, n = 21)

| | EFB (4) | EFF (6) | EVQ (3) | EUB (5) | ETL (3) |
|---|---|---|---|---|---|
| items | 6-7 | 6-8 | 6-7 | 7-8 | 6-8 |
| boosts (tier) | 2 (1) | 2 (1) | 2 (2) | 2 (3) | 2 (4) |
| standard gear | 3-4 | 3-5 | 3-4 | 4-5 | 3-5 |
| exotics, implants, implant slots, keys | 0 | 0 | 0 | 0 | 0 |
| one health, ammo or EC piece | EC (4 of 4, 1 EC) | 4 health/ammo, 2 EC | 2 health/ammo, 1 EC | 5 health/ammo | 3 health/ammo |

- The midboss rooms are EFB floor 3, EFF 4, EVQ 5, EUB 6 (the bouncing-betty
  mid) and ETL 5. No EFC midboss chest was recorded.
- **The EUB wave chamber** (floor 4, and once floor 8) drops a midboss-style
  chest when cleared: 2 boosts, 4-5 standard gear and one health, ammo or EC
  piece (5 of 5). It gives no Midboss Kills charStat. MEASURED.
- The regular FB midboss gave 1 boost, 3 gear (1-2 modifiers) and 1 health pack.

### Modifiers and loot tiers

WIKI (Modifiers, "Loot Tiers"): "an enemy in Loot Tier N can drop chests
containing gear with N-1 to N modifiers"; exotics "0–3 modifiers in regular
zones, and 1–4 modifiers in Elite zones". The wiki's zone pages put the elite
midboss at tier 3, the elite boss at tier 4, the regular midboss at 2 and the
regular boss at 3. The recordings agree:

| Source (loot tier) | Modifiers on standard gear | n |
|---|---|---|
| elite boss (4) | 3: 74 %, 4: 26 % | 110 |
| elite midboss (3) | 2: 60 %, 3: 40 % | 82 |
| regular boss (3), FB | 2: 3, 3: 2 | 5 |
| regular midboss (2), FB | 1: 2, 2: 1 | 3 |
| elite regular-enemy bundles (2 or 3) | 1: 44 %, 2: 44 %, 3: 11 % | 251 |
| exotics, elite boss | 1: 47 %, 2: 28 %, 3: 15 %, 4: 10 % (never 0) | 96 |
| exotics, regular boss | 0, 0 | 2 |

### Secret chests and regular bundles (outside this task, but players see them)

- **Secret rooms** (charStat 59/9, n = 3: EFC and EUB, first floor). Each chest
  holds 1 gear with 1 modifier plus either 20 boosts (all eight stats, ignoring
  the zone's four) or 45 EC pieces.
- **Big regular enemies drop bundles:** 2-11 items, with 1-3 standard gear
  (modifiers above), EC and health or ammo, and never an exotic. Seen from King
  Natives and flinger natives (EFC); goblin hives, large plants and
  firethrowers (EFF); the M-variants (EFB); mechs (EVQ); and others. The rate per
  recorded run: EFF about 5, EFB 0.7, EFC and EVQ 0.4, EUB 0.25.

### Timing

- **The chest arrives** in the same tick as STAT_DEED or the Midboss Kills
  charStat (median Δ 0.000 s). The boss object is removed 0.16 s later (median).
- **The chest lasts 120 s:** its lifetime reads 119-120 s at first sight, and the
  two chests that were watched vanished 123-125 s after appearing, both already
  opened. CreateLoot carries only a position (no lifetime, no owner), so the
  120 s is the client's own.
- **Opening:** the client throws one item every 0.200 s (n = 1241 gaps). The first
  throw came 1.9 s after the chest appeared (median), which is when the player
  pressed.
- **Thrown items:** gear, keys and Implant Slot last 120 s (493 + 165 seen);
  EC, boosts and health or ammo last 15 s (797).
- **No "Chests Opened" charStat** (59/1) was ever sent for a chest (0 of 55). The
  server does not see a chest being opened.

## BarSteak vs live, ranked by how much players would notice

Code read: `game/scripts/world/mission_chests.gd`, `mission_chest.gd`,
`missions/full_run.gd` `_maybe_chest`, `game/server/retail_game.gd`
`_offer_chest`, `_grant_keys` and `_chest_uc_items`, and
`game/tools/mission_drops_verify.gd`.

1. **Gear modifiers are about half of live.** BarSteak rolls 0-4 modifiers at
   10:8:6:5:1 for every chest item (mean 1.3, and a third get none). Live, boss
   gear has 3-4 (exotics 1-4) and midboss gear 2-3. A BarSteak boss chest looks
   like a bundle from a regular enemy.
2. **Exotics are not tied to bosses.** BarSteak draws boss and midboss gear from
   one merged pool per mission (`POOLS`), which mixes standard gear with exotics.
   So a midboss chest can give an exotic, and a boss chest can give none or many.
   Live: exactly 3 exotics per elite boss chest, from the lists above, and never
   one from a midboss. Some live exotics are missing from BarSteak's pools: EFF
   Telson; EFC Blockers, Polychrome Skein, Trinity, Needlebow and the T2 Macron;
   EVQ Tripwire, Empyreals and Kulbeda are in BarSteak's EVQ pool as ordinary
   weights.
3. **Midboss boosts.** BarSteak gives two boosts in 0-67 % of midboss chests,
   depending on the mission (`MID.boosts`; EFC 0 %). Live: always 2 in elite, 1 in
   regular.
4. **Midboss gear count.** BarSteak's `MID.gear` weights give 1-3 items most of
   the time (EFF draws 1 item 29 % of the time). Live: 3-5.
5. **The EUB wave chamber gives no chest.** `_boss_room()` only accepts roles
   `boss`, `mid*` and `*_mid`, and EUB's role is `wave_chamber`. Live: a
   midboss-style chest.
6. **Implant Slot 1 and Inferior implants.** BarSteak never puts Implant Slot 1
   in a boss chest (only `/spawn chest perf` does). Live: EFC about half the
   time, EVQ/EUB/ETL nearly always. BarSteak's EUB and ETL pools hold Inferior
   implants as ordinary gear for midboss and boss chests alike. Live: one, in EUB
   and ETL boss chests only.
7. **Keys** (USER-DIRECTED in BarSteak, so listed for information, not as a fix).
   BarSteak: the callout leaderboard's top 5 with more than the map's damage
   minimum get 5-10 keys (elite) or 1-5 (regular), EUB and ETL included, thrown
   from their own chest. Live: every player who took part gets 5-10 in EFB, EFF,
   EFC and EVQ; late joiners get none; EUB and ETL gave none in 7 of 7. The live
   rule is not top 5. The damage-minimum idea fits the late-joiner data.
8. **Identical contents for everyone.** BarSteak sends each player in the room the
   same rolled items (`retail_items`). Live: each player's own chest. Whether the
   gear differs between players is unknown, but keys do.
9. **Regular missions get elite chests.** `fb_run` maps to the `efb` family:
   5 boosts, 0-4 modifiers, elite keys rules aside. Live regular FB: boss 3 boosts
   and gear one tier lower; midboss 1 boost.
10. **Regular-enemy gear bundles do not exist in BarSteak** (single drops only).
    Live: about 5 a run in EFF, fewer elsewhere. Secret-room chests are not
    covered here.
11. **How long a chest is offered.** BarSteak's chest node lives 45 s (USER-STATED
    2026-11-06), so the original client of a player who arrives after 45 s gets no
    chest. The Godot and web chest also despawns at 45 s. Live: the chest lives
    120 s on each client. Live behaviour for a player who arrives after the kill
    is unknown.
12. **Boss chest gear count** is close: BarSteak 5-7 random; live 3 exotics plus
    2-5 standard (5-8; EFF always 7).

Already matching live:
- 5 boosts per boss chest, at the mission's MK, from the zone's four stats.
- 4-6 EC pieces; BarSteak's `EC_MIX` is 60/24/12/4 against live 59/28/13/0.6.
- A health or ammo pack about 60 % of the time.
- Exactly one health, ammo or EC piece per midboss chest.
- No scaling with group size.
- A chest per player on the original client, which throws its items itself with
  the live 0.2 s cadence and 120 s / 15 s lifetimes.

## Recommended changes (for the main session to put to the user)

1. **Modifiers by loot tier.** Standard chest gear should roll 3 or 4 modifiers
   (74/26) from an elite boss and 2 or 3 (60/40) from an elite midboss, one fewer
   in regular missions. Exotics should roll 1-4 (47/28/15/10) in elite and 0-3 in
   regular. Replace `AFFIX_COUNT_WEIGHTS` with a per-source table.
2. **Split each mission's pool into standard gear and boss exotics.** Boss chests
   get exactly 3 exotics plus 2-5 standard gear. Midboss chests get 3-5 standard
   gear and no exotics or implants. Use the measured exotic lists above.
3. **Midboss chests always hold 2 boosts** (1 in regular missions), and their gear
   count should be 3-5.
4. **Add Implant Slot 1 to boss chests** from MK2 missions up (EFC about 50 %,
   EVQ/EUB/ETL nearly always), and one Inferior implant to EUB and ETL boss
   chests (5 of 7). The pickup already exists (`EgyPickup.Kind.SLOT`).
5. **Give the EUB wave chamber a midboss-style chest** (add `wave_chamber` to
   `_boss_room()` with the `mid` contents).
6. **Give regular missions their own chest tier** (`fb_run` and the other regular
   runs): 3 boosts per boss chest, 1 per midboss chest, modifiers one tier lower.
   Low confidence: one live run.
7. **For the user to decide** (each conflicts with an earlier instruction):
   - key rules: participation for everyone, instead of top 5;
   - no keys for EUB and ETL;
   - chest lifetime 120 s instead of 45 s;
   - each player's own roll instead of identical copies;
   - regular-enemy gear bundles.

`mission_drops_verify` checks the current rules ("five boosts each", gear in
every chest, UC only in the Cathedral). It will need new checks for 1-5.

## Still unknown

- Whether two players' chests from one kill hold the same gear. No kill was
  recorded from two clients. Two people recording the same boss would settle it.
- The exact key rule: damage, time in the fight, or something else. Also whether
  EUB and ETL ever give keys. The recordings hold no per-player damage. The
  Windows callout tracker logs do (`CALLOUT_TRACKER.md`), but they are not in
  this checkout.
- Whether a player who arrives after the kill gets a chest.
- Star Cathedral, EST and EGY: no chest was recorded. Regular missions: one FB
  run only.
- The rule behind Implant Slot 1 in EFC (8 of 16) and EVQ (2 of 3).
- What the wiki's boss and midboss "Timer: 40 seconds" and "10 seconds (if you
  meet the damage requirement)" mean.

## Implemented (2026-11-15)

GDScript only; no native change and no rebuild. Nothing deployed or committed.

**Every map's boss and midboss chests now follow the live rules.** The code is
`game/scripts/world/mission_chests.gd` `roll_contents`. Every chest goes
through it: full runs, standalone boss and midboss maps, the Cathedral's
rooms and the Graveyard arena.

- **Tables** (all in `mission_chests.gd`):
  - `GEAR_TIER`: the gear tier of each family.
  - `STANDARD`: the 20 standard items of each tier, taken from the live
    catalogue's tiers.
  - `EXOTICS`: each zone's boss exotics, from the wiki's "Found" column. The
    recorded counts are the weights; an exotic the wiki lists but no recording
    holds weighs 1.
  - `IMPLANTS` and `IMPLANT_CHANCE`: Inferior implants in tier-3 and tier-4
    boss chests; regular implants in the Cathedral (INFERRED).
  - `IMPLANT_SLOT_CHANCE`.
  - Per-family counts of standard gear for boss and midboss chests (MEASURED,
    pooled where nothing was recorded).
- **Elite boss chest:** 5 boosts, 4-6 EC pieces, a health or ammo pack 62 % of
  the time, exactly 3 exotics, 2-5 standard gear, an Implant Slot (tier 2 at
  55 %, tier 3 and up always), and an Inferior implant (tier 3 at 60 %, tier 4
  always).
- **Elite midboss chest:** 2 boosts, 3-5 standard gear, and exactly one health,
  ammo or EC piece. Never an exotic, implant or implant slot.
- **Regular missions** (`fb_run` today): boss 3 boosts, 2 exotics and 3-5 EC
  pieces (INFERRED from 3); midboss 1 boost.
- **The Cathedral** counts as elite (INFERRED). Its standard gear and exotics
  roll 0-4 modifiers at even odds: the wiki says "stock to prototype", and the
  odds are INFERRED.
- **Modifier counts** (`loot_tier`, `standard_mod_count`, `exotic_mod_count`):
  standard gear rolls 3-4 from an elite boss and 2-3 from an elite midboss,
  one fewer in regular missions. Exotics roll 1-4 in elite missions and 0-3 in
  regular ones.
- **How a roll is spent** (`roll_gear(id, rng, count)`). Each roll takes one
  modifier the item can still take:
  - a count modifier (Bounce, Shots, a Hyrst's Base Crit Chance) gains one rank
    per roll, up to its limit;
  - every other modifier is one roll at its full value. This matches live,
    where each is one StatBoost: Armor Piercing and Precise 100, Range 100.
- **Residual Warp** now drops from Elite Vanquished's boss (the wiki, and the
  catalogue's tier-2 exotic). It used to drop in ETL "where the Abiding does",
  a 2026-11-11 reading of a relayed request. The Fungus Cave's Mechanized
  Macron is not in this build, so it is skipped.
- **EUB's wave chamber** now drops a midboss chest once its waves are done
  (`full_run.gd` `_maybe_chest`; the kernel marks `wave_chamber` defeated). The
  standalone `dumb_normal_wave` mission now gives a midboss chest instead of a
  boss chest (`world_host.gd` `_victory_chest`).
- **Unchanged:** keys (`roll_keys` and the server's top-5 grant), UC, chest
  lifetime, identical copies for every player, and regular-enemy drops.

**Precise and Bounce** (`game/scripts/item_database.gd`). Precise on the Soidal
and Jansky Repeaters (`_soidal_modifiers`) and Bounce on the Arblast, Dragoon
and Bombard (`_bombard_modifiers`) are now `command_only`. No chest rolls them.
Only an admin's `/give` adds them (`RetailCommands.not_in_real_game`). Items
that already carry them keep them.

**Checks:**
- `game/tools/mission_drops_verify.tscn`: 244/244. The new checks cover every
  family plus `fb_run`, boss and midboss:
  - boost, exotic and standard counts;
  - one health/ammo/EC piece per midboss chest;
  - modifier ranges;
  - implant-slot rates;
  - every pooled item exists and has an original-client type;
  - the Implant Slot goes out as type 51;
  - Precise and Bounce never roll (2000 rolls each).
- `new_items_verify`, `residual_verify` and `superior_implants_verify` now read
  the new tables.

**Another session's parse error.** A concurrent session's
`var derelict_reward := ...` in `full_run.gd` `_maybe_chest` could not infer
its type, so neither the server nor the chest tests compiled. It is now typed
`var derelict_reward: bool = ...`; the logic is unchanged. The server boot
check is clean (0 script errors, STARBREAK_SERVER_READY).

**Other checks** (all pass): `new_items_verify` 137, `residual_verify` 16,
`superior_implants_verify` 152, `duplicate_modifiers_verify` 399,
`cluster_pools_verify` 34, `motley_spin_verify` 23, `currency_verify` 30,
`blockers_verify` 24, `arblast_line_verify` 52, `items_verify` 344,
`tooltip_modifier_verify` 22 and `needlebow_kulbeda_verify` 30.

These fail, but not because of this change:
- `key_depository_verify` 67/68: `/keys` lists 10 pillars, the check expects 9;
- `soidal_verify` 15/16: a gravity float, 188.561 against 188.6;
- `chest_offer_verify` 7/15 and `chest_ec_verify` 9/11: their fixture has no
  `record.room` (already noted in LOOT_PRESS's hand-over).

**End to end** (`research/tools/wire/boss_chest_sweep.py`, a local server
with one synthetic admin client and no real client; 2026-11-15).
- Chest sizes from the server log, keys not counted: EFB boss 18, EUB boss 19,
  ETL boss 18, EVQ midboss 7, EUB midboss 7. Live (keys not counted): EFB 16,
  EUB 17-21, ETL 18, midbosses 6-8.
- On the wire, the boss chests also carried the client's key-grant keys:
  28 items for EFB, 27 for EUB.
- The server reported no script errors.
- Two rooms failed, not because of this change:
  - `forest_mid`: `/kill` never brought the midboss down in 486 s, so no chest
    was rolled.
  - `dumb_boss`: the chest arrived 1.26 s after STAT_DEED, against the sweep's
    0.5 s limit. It fell from its recorded spot (y 192) to y 512 and is only
    offered once it lands. Placement code is untouched.
- `own_chest_wire_check.py` crashed in its own harness (`'list' object has no
  attribute 'put'`) before reaching a chest.

## Implant rule (2026-11-15, later)

The user's rule, relayed by the main session: "regular implants can only drop
from sc. Everywhere else, inferior implants drop".

**Where implants can roll.** Only `MissionChests.roll_contents`, through the
boss chest's implant roll. These all go through it:
- every boss and midboss chest;
- full runs (`full_run.gd` `_maybe_chest`);
- standalone missions (`world_host.gd` `_victory_chest`);
- EUB's wave room;
- the Derelict reward (family `derelict`, tier 4);
- the Graveyard arena;
- the Cathedral's rooms.

**What cannot drop implants:**
- Regular enemy drops (`MissionDrops`) never hold gear.
- No standard or exotic pool holds an implant.
- Superior implants are in no pool. `superior_implants_verify` checks this, and
  they stay `/give` only, admins only.

**Changed in `mission_chests.gd`:**
- `implant_pool(family)`: regular implants for the Star Cathedral family
  (`sc`: `sc_run`, `esc_run`, their rooms, `sc_boss_elite`, `sc_patriarch`,
  `sc_hive`, `sc_bonesaw`, and the standalone Hive and Elite Hive). Inferior
  implants everywhere else.
- `roll_contents` ends with `_inferior_only` outside the Cathedral as a guard.
  Any regular implant becomes its Inferior kind (`inferior_kind`). The Exites
  have no Inferior kind, so they become a random Inferior implant.
- Left alone:
  - the Implant Slot (not an implant);
  - admin `/give` and `/spawn chest`;
  - the Eschaton perf chest. Anyone can open it (USER-REQUESTED 2026-11-09),
    and its kit comes from `starting_profile.json`, which gives regular
    Ultrites. It is a kit dispenser, not a drop, so it was left as is. It is
    the one place outside the Cathedral where a non-admin can get a regular
    implant.

**Checks.** `mission_drops_verify` now has `_implant_rule`, and the suite
passes 271/271 (the count includes another session's new Derelict checks).
- 40 maps (every WorldMissions map plus run boss, midboss and wave rooms)
  rolled 300 boss and midboss chests each.
- Regular implants: 1500, all in the Cathedral family; 0 anywhere else.
- Inferior implants: 0 in the Cathedral; EUB 538, ETL 450, EGY 450, EST 271,
  Derelict 300; none in the tier-1/2 families, which roll no implant.
- The guard swaps Ultrites to Inferior Ultrites and keeps the Implant Slot.
- No Superior implant drops anywhere.

> **Superseded in part (2026-11-16):** the Elite Star Cathedral now drops
> Superior implants instead of regular ones. See the next section.

## Elite Star Cathedral: Prototype gear and Superior implants (2026-11-16)

USER-STATED 2026-11-16 (relayed by the main session): "elite sc should drop all
prototype items and superior implants".

**What "prototype" means here.** No item in the catalogue is called Prototype:
not in `item_database.gd`, `retail_catalogue.gd`, the Toaster lines or the
client's `items.json`. "Prototype" is the rank of an item carrying four
modifiers (`ItemData.MODIFIER_TIER_PREFIX` Stock / Modified / Custom /
Experimental / Prototype; the client's `enum Rank`, SBPE_CLIENT_MODEL.md). The
wiki says the Star Cathedral's chests hold "Tier 5 gear from stock to
prototype". So I read the request as: every item the Elite Star Cathedral drops
is a Prototype, and its implants are Superior. The other reading is "a
Prototype of every item in the catalogue drops there", which would put tier-1
gear in ESC chests. It was not built; it is the one thing to confirm with the
user.

**Which maps.** `esc_run` (any room: the midboss rooms and `esc_run@boss`) and
`sc_boss_elite`, the Elite boss on its own. `mission_score.gd` scores both as
`sc_elite`. Not `sc_run`, not the Elite Hive (`hive_elite`). The constant is
`ELITE_CATHEDRAL_MAPS`.

**Prototype gear: every ESC chest, boss and midboss, standard and exotic.**
`roll_prototype(id, rng)` rolls modifiers until the item has four as its name
counts them (`ItemData.modifier_count`). Command-only modifiers (Precise,
Bounce, Incendiary) never roll, and the roll limits (the Motley's Spin Time)
still apply. Chest sizes are unchanged: 3 exotics and 2-5 standard items in a
boss chest, 3-5 standard items in a midboss chest. The other Cathedral chests
(`sc_run`) still roll 0-4 modifiers.

The pool is the Cathedral's: the 20 tier-5 standard lines and the 16 Cathedral
exotics. 26 of these 36 can carry four modifiers and always drop as Prototypes:

- Standard: Aerolith Repeater, Unstable Frag, Furious Blast, Resilient Talons,
  Resilient Hyrst, Vitreous Skein, Radiant Aesc, Tacent Warp, Corrupt Sledge,
  Diabolical Kyeser, Eternal Mantlet, Direfall Dancer, Blasphemous Antiphon,
  Devoted Macron, Resilient Woven.
- Exotic: Bombard, Hydra, Aeonic Empyreals, Motley, Kunai, Mimic, Quaestor,
  Locust, Volta, Scorpion, Blink.

10 cannot carry four, so they drop with every modifier they can take:

| Item | Modifiers it can roll | Drops as |
|---|---|---|
| Resilient Trackers, Jerkin, Sabatons, Plating, Valenki | 3 | Experimental |
| Overloaded Boosters | 3 | Experimental |
| Frenzied Berserker, Spiked Stompers | 2 | Custom |
| Enlarged Blockers | 1 (Blockers) | Modified |
| Fireform | none (form-locked) | Stock |

The alternative is to leave these 10 out of ESC chests, so that everything it
drops is literally a Prototype. ESC would then never drop the Fireform, the
Enlarged Blockers or the Spiked Stompers. That is the user's choice. With
`extra_shell_gear` on (the original-client server), the Toaster's tier-5 lines
roll four of their four (the Amethyst Kick is a Prototype). The Amethyst Star
has no modifier table and stays stock.

**Superior implants: the ESC boss chest only, one in every chest.**
`implant_pool(family, elite_cathedral)` returns `IMPLANTS.superior` there. The
Cathedral's tier-5 boss chest already held one regular implant every time, and
in ESC that one is now Superior. The kinds are weighted like the regular ones
(3 each, Ultrites 1), so each kind appears in 3 of 28 ESC boss chests (10.7 %)
and Superior Ultrites in 1 of 28 (3.6 %).

How rare that is compared with live drops: one exotic of a live elite boss
chest (3 drawn from the zone's list, weights above):

| Live drop | Chance per boss chest |
|---|---|
| Abiding Warp (ETL, 1 of 7) | 37 % |
| Residual Warp (EVQ, 1 of 12) | 23 % |
| Dragoon or Stompers (EUB, 1 of 16) | 17.6 % |
| Trinity (EFC, 2 of 42) | 13.6 % |
| a given Superior implant (ESC) | 10.7 % |
| Superior Ultrites (ESC) | 3.6 % |

So any one Superior implant is rarer than any live boss exotic.

Midboss chests hold no implant: there were none in the 22 live ones. There are
no route chests, because enemies never drop gear (MissionDrops). ESC therefore
drops no regular implants; `sc_run` still does. The regular-implant rule is
otherwise unchanged: regular in the Cathedral family, Inferior elsewhere.
Superior implants stay admin-only for `/give` and `/spawn chest`
(`RetailCommands.not_in_real_game`, unchanged).

**Checks: `mission_drops_verify` passes 279/279.**
- `_implant_rule`, over 43 maps (the 40 plus `esc_run`, `esc_run@mid_hive` and
  `sc_boss_elite`):
  - no Superior implant drops outside ESC;
  - ESC has Superior implants and no regular or Inferior ones;
  - `sc_run` still has regular implants.
- `_elite_cathedral`, over 4000 ESC chests (half boss, half midboss):
  - every gear item carries the most it can (four where it can);
  - all 36 pool items drop;
  - the list of 10 short items matches;
  - one implant per boss chest and none per midboss chest;
  - every Superior kind is within 3.5 points of 3/28 (Ultrites 1/28);
  - `sc_run` gear still rolls 0-4 modifiers.
- `_native_types`: every Superior implant has an original-client type, since
  the retail server drops untyped chest items.
- `superior_implants_verify`: Superior implants are pooled only in
  `IMPLANTS.superior`.
- Toaster lines in ESC: there is a check that the Amethyst Kick has all four
  modifiers and the Star none. It is skipped (`[SKIP]`) on this machine,
  because the local macOS library (built 00:03 on 2026-11-16) predates
  `ExtraShells.chest_lines` (extra_shells.cpp, 00:44). The Toaster session's
  own `toaster_chest_drops_verify` fails for the same reason. The ESC code
  path just passes 4 to `chest_item`, which takes min(4, the line's 4).
- Other suites pass: `superior_implants` 152, `new_items` 137, `residual` 16,
  `duplicate_modifiers` 399, `cluster_pools` 34, `motley_spin` 23, `items` 344,
  `perf_chest` 49, `blockers` 24, `currency` 30. The server boots clean.
- Update, same day: the local library has since been rebuilt with
  `ExtraShells.chest_lines`. The ESC Toaster check now runs and passes, and so
  does `toaster_chest_drops_verify`.

## EST: more Soidal Repeaters (2026-11-16)

USER-REQUESTED 2026-11-16 (relayed by the main session): "make soidals drop
more often in est. like way more often, at least 1 soidal per est".

EST is Elite Strands, the `est` family: `est_run`, `jungle_boss` and
`jungle_mid`. All of it is elite, gear tier 3.

**Guaranteed: one Soidal Repeater in every EST boss chest.**
- This is `GUARANTEED_EXOTICS = {"est": ["soidal_repeater"]}` in
  `roll_contents`. It is added on top of the chest's three drawn exotics. The
  measured three are unchanged, so the other EST exotics are not crowded out.
- A run has one boss chest, so that is one sure Soidal per completed run.
- It is per player: on the original-client server each player's chest is their
  own copy with the same contents (`retail_game.gd _offer_chest`), so every
  player present at the boss kill gets one.
- A run that ends without a boss chest (a wipe, or players leaving) gives none,
  because no chest drops. `_early_win` still drops the boss chest.
- Midboss chests are unchanged: no exotics there (MEASURED, live).
- The sure Soidal rolls as any EST exotic: 1-4 modifiers, and never Precise
  (command-only since 2026-11-15).

**More often: Soidal weight in `EXOTICS.est` raised from 1 to 3; the other six
stay at 1.**

| Per EST boss chest | Before | After |
|---|---|---|
| Soidal chance per exotic draw | 1 / 7 (14.3 %) | 3 / 9 (33.3 %) |
| Soidals on average | 0.43 | 2.0 (1 sure + 1.0 drawn) |
| At least one Soidal | 37 % | 100 % |
| At least one more beyond the sure one | — | 70.4 % |
| Each other EST exotic (Swarm Cluster, Forceful Blast, Berserker, Gnawing Aesc, Baculus, Gavotte) | 37.0 % | 29.8 % |
| Exotics in the chest | 3 | 4 |

**Unchanged:**
- modifier rolls and tiers;
- the regular-implants-only-in-SC rule;
- the Elite Cathedral's Prototype gear and Superior implants;
- the Toaster lines;
- every other family's pools. Only EST has a sure exotic, and only EST pools
  the Soidal.

**Checks: `mission_drops_verify` passes 286/286.**
- `_chest_rolls` now expects 3 + the family's sure exotics, so 4 for EST.
- New `_est_soidal` simulates 6000 runs (est_run and jungle_boss, each run two
  midboss chests plus the boss chest, as a player gets them through
  `MissionChests.roll`):
  - every run has at least one Soidal, and the midboss chests have none;
  - extra Soidals average within 0.05 of 1.0 per run, and runs with an extra
    one are within 3 points of 70.4 %;
  - each other EST exotic is within 3 points of 29.8 %;
  - every Soidal has 1-4 modifiers and no Precise;
  - only EST has a sure exotic or pools the Soidal, and no other mission's
    boss chest (60 rolls each) holds one.
- Also pass: `toaster_chest_drops_verify`, `new_items` 137, `residual` 16,
  `superior_implants` 152, `duplicate_modifiers` 399, `cluster_pools` 34,
  `items` 344. `soidal_verify` is 15/16; its one failure, a gravity float
  (188.561 vs 188.6), predates this work. The server boots clean.
