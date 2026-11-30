# The Derelict: mission design to a finished elite mission harder than EGY and ETL

2026-11-15. USER-REQUESTED: "improve the derelict from a starbreak game design
perspective. The goal is to have a starbreak map fully functional and complete
which is harder than egy and etl".

This note audits the Derelict (`derelict_run`) against the two hardest
measured elite missions, sets numeric difficulty targets, and splits the work
into tested stages. It builds on [V6](DERELICT_COMBAT_V6.md),
[V7](DERELICT_COMBAT_V7.md), [the art study](DERELICT_ART_PASS_V3.md),
[the portal](DERELICT_PORTAL.md) and [boss drops](BOSS_DROPS.md).

Units: logical px (lpx); 1 lpx = 2 native client px = 512 mp. Seconds.
Labels: **LIVE** = measured from retail captures or docs that measured them;
**IMPL** = BarSteak code; **INF** = inference or design choice.

Evidence:
- EGY: `research/artifacts/derelict/difficulty/egy-profile.md` (154 captured
  retail rooms, `EGY_BOSS_MEASURED.md`, `EGY_TRIAL_FINDINGS.md`, handbook).
- ETL: `research/artifacts/derelict/difficulty/etl-profile.md` (40 SBETL001
  sessions re-read with `export_capture.py`, 20 live floors in
  `etl_run/retail-floors.json.gz`, the midboss/boss timelines).
- Derelict: `game/tools/derelict_difficulty_verify.tscn`, which measures the
  running native kernel over 16 seeds and writes `builds/derelict-difficulty.json`.

## 1. One measuring method for all three

Each figure below is computed the same way for EGY, ETL and the Derelict.

| Measure | Definition |
|---|---|
| Route | Main-path rooms between the entrance and the boss, excluding the midboss and boss rooms and optional rooms. |
| Route length | Door-to-door straight distance per room, summed. |
| Effective HP (EHP) | `HP / (1 − armor%)`, the damage a non-crit, non-piercing weapon must deal (`DamageRules.apply`: enemy armor is a percentage). |
| Density | Enemies, and EHP, per 1000 lpx of route. |
| Fire pressure | Σ over route enemies of `damage per projectile × projectiles per attack ÷ attack cycle`, per 1000 lpx. The Derelict's is MEASURED by stepping one isolated enemy of each species against a standing player for 40 s. |
| Damage per hit | Median and maximum single hit a player can take. Live and DECOMPILED: a player takes at most **one hit per 1.5 s** (`hurt-invulnerability.md`), so damage per hit, not bullet count, sets the damage rate; bullet count sets the chance of being hit in each 1.5 s window. |
| Boss/midboss time to kill (TTK) | Seconds from activation to death when every player deals the **reference damage** below to whatever is vulnerable. Time gates count. |
| Reference damage | **700 raw damage per player per second.** MEASURED from the two live ETL boss kills: 2 players dealt 200,395 through armor 50 in 252.3 s (794 raw each); ~21 players dealt 1.65 M in 246.5 s (637 raw each). |

## 2. Audit

### 2.1 Side by side

| | EGY (LIVE unless noted) | ETL (LIVE unless noted) | Derelict today (IMPL, measured) |
|---|---|---|---|
| Flow | Entry → Hall hub → Green, Purple (switch + teleporter) → Yellow → **Mid** → boss gate (3 switches) → Boss | Entry → bulkhead → sector → bulkhead → sector → **Mid** (locked in) → 2–4 sectors → final approach → Boss | Entry → cargo → reactor → catwalks → assembly → hull → approach → Boss; optional crew annex. **No midboss** |
| Rooms (with mid/boss) | 7 | 9–11 | 8 (+1 optional) |
| Room size, median W×H | entry 5312×1840, green 4792×1744, purple 4864×1712 | 5000–7500 × 2100–3400 | **every room 3712×960** (or 4352×960) |
| Route length | ≈20,000 | ≈23,050 | 26,300 (door to door) |
| Route enemies | ≈254 | ≈674–718 (partly cleared rooms: a floor) | 115 |
| Enemies / 1000 lpx | 12.7 | 29.2 | **4.2** |
| Route EHP | ≈310 k (mechs armor 75 = 8 k EHP each) | ≈865 k (tumble+shield pairs 69 % of HP) | 300 k |
| EHP / 1000 lpx | ≈15.5 k | ≈37.5 k | **10.9 k** |
| Fire pressure / 1000 lpx | ≈350 | ≈200 + respawning crushers, boulders, plants | ≈800 |
| Damage per hit, median / max | 35 / 55 | 30 / 60 | 36 / 72 (crusher, armor-pierce 80) |
| Hazards | fire panels 30 (≈70/room), force fields + generators (3000 HP armor 75), barrels and cargo for the player | crushers 45 every 10 s, pressure traps, boulders 30, electricity 30, acid | floor plates 48, beams 48, crushers 72, turrets, mines; 12 wall guns before the boss |
| Production / respawn | engineer drones (replaced 4.5 s after death), boss spawn bays to 142 alive | crusher/turret generators (10 s), boulders (5 s), plants regrow (8 s), mid zombies from damage | **none** |
| Midboss | two Seekers, 80 k damage, ≥70 s each (r4 SIM) | 8 blocks × 9 k (armor 75) die one per 15 s, then a 17 k body; **killed at 172.6–190.1 s** | **none** |
| Boss | 5 generators × 2000; arming windows 3.95 s; **group 110.7 s**, solo room median 259 s | 5 phases, ≥40 k damage **and** ≥60 s each; **246.5 s (21 players), 252.3 s (2)** | Custodian 4 stages, 330 k HP (438 k EHP) solo, +30 %/player up to 6; **no time gate** |
| Boss TTK at the reference damage | ≥92 s timer floor; 110.7 s group | ≈246–252 s, any party | MEASURED: solo 624 s, 2 players 407 s, 4 players 298 s, 8 players 196 s, 21 players 75 s |
| Player-count scaling | none | none | boss only |
| Death | shell lost → Spark; no revive | same | same (server-wide rule) |
| Kill drops | 25 % per kill (USER-tuned) | 6.8 % live, 4.9 % IMPL | ETL's 4.9 % on ~115 kills: about 6 drops a run |
| Midboss chest | IMPL elite mid rule | 2 MK4 boosts, 3–5 gear, 1 health/ammo | none (no mid) |
| Boss chest | IMPL: 5 MK5 boosts, 3 exotics, implant slot, inferior implant | 18 items: 5 boosts, 3 exotics, 3 gear, implant + slot | ETL's pool and rules |
| Score / deed | +160, deed zone 11 | +160, deed zone 13 | **none**: `_complete_mission` finds no mission |
| Callout / keys | callout, top-5 keys | callout (live keys none) | **none** (no mission key → no callout → no keys) |
| Portal / key | Graveyard key, Extreme | Temple key, Extreme | Eschaton portal art + card, sealed; Unknown key (zone 15) behind `BARSTEAK_DERELICT_PORTAL=1` |

### 2.2 Gaps

Numbered for the stages in §4. "Owner" proposes who builds it (§5).

| # | Gap | Severity | Owner |
|---|---|---|---|
| G1 | No STAT_DEED, score, shell win count or account deed bit; the death screen never lists the Derelict | Completion | Claude |
| G2 | No boss-defeat callout and no key grants (both hang off the mission key) | Completion | Claude |
| G3 | Borrowed ETL drop family: 4.9 % per kill gives ~6 supply drops in a 115-kill mission | Balance | Claude |
| G4 | Boss chest uses ETL's pool; no Derelict loot identity | Rewards | Claude (tables), user (any new items) |
| G5 | Custodian has no time gate: a 21-player group kills it in ~75 s, a solo player needs ~10 min | Difficulty | Claude (logic in a new include; one hook) |
| G6 | No midboss, no midboss chest, no mid-mission event | Flow | Claude (logic), ChatGPT (dedicated art, optional) |
| G7 | Route EHP and density below EGY; half the route's EHP sits in the approach room (45 of 115 enemies) | Difficulty | Claude (tuning), needs the split in §5 |
| G8 | No production or respawn enemies, which every elite has | Variety | Claude (logic), ChatGPT (spawner art) |
| G9 | Rooms are uniform 3712×960 corridors; retail rooms are 2–4× taller with vertical routes | Terrain | ChatGPT (pieces, surfaces, scene art) |
| G10 | Optional crew annex has no purpose | Flow | Claude |
| G11 | Projectiles draw frame 0 of the 9-frame bolt sheet (`bolt()` never advances it) | Art | ChatGPT (verify the module's own animation first) |
| G12 | Windows and web draw no Derelict art; the gate card description is Mac-only | Clients | Module work (separate sessions) |
| G13 | Portal sealed by the user's decision; the opening code exists | Access | User decision |

Things that need no change: no checkpoints and no in-mission revive (EGY and
ETL have none; the server's Spark rule applies); no regular-enemy HP scaling
by party size (neither live mission scales); the full animation budgets of V6
and V7 already follow `dumb.m.bpb`.

### 2.3 Measured today

From `derelict_difficulty_verify` (16 seeds; emission from seed 0):

| Species | HP / armor | EHP | Emitted DPS | Bullets/s | Damage/bullet |
|---|---|---|---|---|---|
| Skimmer | 900 / 15 | 1,059 | 60 | 1.9 | 32 |
| Warden | 1600 / 15 | 1,882 | 101 | 2.8 | 36 |
| Lancer | 1300 / 15 | 1,529 | 128 | 3.4 | 38 |
| Bomber | 1200 / 15 | 1,412 | 64 (+ mines) | 1.9 | 34 |
| Bulwark | 4800 / 40 | 8,000 | 522 | 13.1 | 40 |
| Prism | 1800 / 15 | 2,118 | 216 | 6.0 | 36 |

Rooms, seed 0: entry 8, cargo 9, reactor 10, catwalks 10, assembly 15, hull
15, approach 45 enemies; 12–27 defenses each.

Custodian, simulated against the kernel at the reference damage (each tick
lands on the vulnerable part through its armor): 438 k EHP solo, 833 k with 4
players; TTK 624 s solo, 407 s (2), 298 s (4), 196 s (8), 75 s (21; scaling
caps at 6 players).

## 3. Difficulty targets

The Derelict passes when **every** row holds. `targets.json` beside the
profiles holds the machine-checked rows; `derelict_difficulty_verify` fails
when one does not.

| Target | Value | EGY | ETL | Derelict today |
|---|---|---|---|---|
| T1 Route EHP | ≥ 950 k (1.1 × ETL) | 310 k | 865 k | 300 k |
| T2 EHP / 1000 lpx | ≥ 36 k | 15.5 k | 37.5 k | 10.9 k |
| T3 Enemies / 1000 lpx (static) | ≥ 7.5 (revised in stage 4, below) | 12.7 | 29.2 | 4.2 |
| T4 Fire pressure / 1000 lpx | ≥ 440 (1.25 × EGY) | 350 | 200 | 800 ✓ |
| T5 Damage per hit, median / max | ≥ 36 / ≥ 60 | 35 / 55 | 30 / 60 | 36 / 72 ✓ |
| T6 Largest single room share of route EHP | ≤ 30 % (a ramp, not one spike) | ≈30 % (green) | ≈27 % (sector 4) | 52 % |
| T7 Midboss TTK, 2–21 players | ≥ 195 s (1.1 × ETL's 175 s median) | ≥70 s | 172.6–190.1 s | — |
| T8 Midboss TTK, solo | ≤ 300 s | — | — | — |
| T9 Boss TTK, 2–21 players | ≥ 300 s (1.2 × ETL) | 110.7 s | 246–252 s | 75–407 s |
| T10 Boss TTK, solo | ≤ 640 s (keeps the requested 330 k HP) | 259 s room median | — | 626 s ✓ |
| T11 Boss stages | ≥ 4 with distinct attacks | 5 | 5 | 4 ✓ |
| T12 Production enemies on the route | ≥ 1 producer in ≥ 5 of 7 rooms | yes | yes | 0 |
| T13 Room height | ≥ 3 route rooms ≥ 1600 lpx tall | median 1740 | median 2900 | 0 |
| T14 Completion parity | STAT_DEED, score, callout, keys, both chests, kill drops | yes | yes | chest only |
| T15 Server cost | one room step ≤ 4 ms at 4 players (MacBook, debug lib) | — | — | measured in stage 4 |

Why T3 does not chase ETL's 29 enemies per 1000 lpx: 246 of ETL's 718 route
enemies are 120–200-HP molds and seekers. The Derelict's identity is fewer,
armored robots; it beats ETL on EHP (T1, T2), fire (T4), hits (T5) and fight
length (T7, T9), and EGY on every row but the raw count.

**T3 revised (stage 4), from ≥ 14 to ≥ 7.5.** Building it showed that 14
robots per 1000 lpx means ~50 armored gunners per room: fire pressure near
10× EGY's. After stage 4 each Derelict robot averages ~4,300 EHP, about 3.5×
an EGY enemy (~1,220), so 8.7 robots per 1000 lpx is 2.4× EGY's EHP density
(T2). The count target now only guards against thinning the route out.

Why time gates (T7, T9): both live missions gate their bosses by time (ETL
phases ≥60 s; EGY arming windows), so a bigger party does not trivialize them.
The Custodian's user-requested HP stays; the gates only stop large parties
from skipping its stages.

## 4. Stages

Each stage lists its tests. Every stage reruns the existing suites:
derelict_play (138), derelict_combat (87), derelict_security, derelict_victory
(10), derelict_wall (195), mission_drops (244), `derelict_portal_wire_check
--part all`, plus `derelict_difficulty_verify`.

### Stage 1: completion and rewards (G1–G4, G10 tables)

Server GDScript only; no native or ChatGPT file.

- **Deed and score.** A Derelict boss win sends STAT_DEED zone **15** (the
  client's own `zoneNames[15]` "Unknown", the zone of the Unknown key that
  opens it), counts the shell's win (charStat 0x10F), sets deed bit 15 and adds
  **200** points uncapped (INF: one tier above EGY/ETL's 160).
  `KeyDepository.MISSION_ZONE` stays unchanged, so the all-missions death bonus
  and the depository do not grow a pillar; a separate `CUSTOM_MISSION_ZONE`
  in `retail_game.gd` serves `_complete_mission` and `_deeds`.
- **Callout and keys.** "The Derelict has been defeated!  <name> gave an
  impressive performance!" and the top-5 key grant through `KeyReward`.
- **Completion UI.** The Mac module keeps its Derelict dialog; message 36
  goes only to clients without it, so nobody sees two.
- **Drops.** Its own `derelict` family: 25 % per kill (EGY's USER-tuned
  rate, INF for this mission), health/ammo-weighted mix, MK5 boosts (the
  EGY/ETL tier) of all eight stats.
- **Chests.** Boss: the elite rule (5 boosts, 4–6 EC, 3 exotics, gear with
  3–4 modifiers, implant slot, inferior implant) with exotics drawn from the
  EGY ∪ ETL lists; no new items without the user. Midboss: the elite mid rule.

Tests: new `derelict_mission_verify` (score tables, zone 15, chest and drop
rolls, no duplicate dialog), `mission_drops_verify` (new family rows),
`mission_score_wire_check.py` with a Derelict phase, `admin_callout_wire_check`
`kill:derelict_run`. Real client (when the user's StarBreak is closed): one
win shows the deed and level bar without a crash.

**Built 2026-11-15** (nothing committed or deployed):
- `mission_score.gd`: `MISSIONS.derelict` ["Derelict", 200, −1], `MAP_MISSION`
  `derelict_run`, `ZONE_SCORE[15]` [200, −1], `CUSTOM_MISSIONS`.
- `player_stats.gd` `score_report`: custom missions stay out of the original
  "every mission" bonuses.
- `retail_game.gd`: `CUSTOM_MISSION_ZONE` {derelict: 15} and
  `completion_zone()` for `_complete_mission` and `_deeds`; the Derelict gets
  no ShowZoneCompleteScore (its Mac dialog stays). Callout and keys follow
  from the mission key (`KeyReward` default minimum 1000, the EGY/ETL value).
- `mission_drops.gd`: family `derelict` (25 %, MK5, all eight stats).
- `mission_chests.gd`: gear tier 4, EGY ∪ ETL exotics, Unknown keys, mid
  supply 1.0. `world_missions.gd`: the Derelict is elite (it rolled the
  regular, non-elite boss chest before).
- Client safety, DISASSEMBLED (Mac 1.14.6): `applyBoost`'s STAT_DEED branch
  (0x10002731c) increments charStat 0x100|zone and the deed bit, then
  `checkZoneAchievements` (0x100027d70) loops the client's own zones 1–19
  through `achievements::getZone`; zone 15 is inside that range.
- Results: `derelict_mission_verify` 28/28; `mission_score_wire_check.py ROOT
  OUT derelict_run@boss@combat` 60/60 (STAT_DEED 15, +200 per win, deeds
  32769, no overlay, death XP, saves; server log: "The Derelict has been
  defeated!  … gave an impressive performance!" and Unknown keys to the top
  dealer); `derelict_portal_wire_check --part all` PASS; mission_drops
  264/264; derelict play 138/138, combat 87/87, victory 10/10, wall 195/195;
  server boot clean. Not run: a real StarBreak client.

### Stage 2: Custodian time gates (G5, T9, T10)

- Each stage lasts at least **75 s** (4 × 75 = 300 s). A vulnerable part
  cannot drop below 1 HP before its stage's gate; it breaks at the gate if its
  damage is done (ETL's "≥ damage **and** ≥ time" rule).
- HP, scaling and attacks unchanged.
- Code: a new `fullrun_derelict_gates.inc`, called from `custodian_feedback`
  (one hook line in ChatGPT's `fullrun_derelict_combat.inc`).

Tests: `derelict_combat_verify` keeps 87/87 (its `/kill`-style jumps must
respect gates: the test gains a gate-aware path); new gate checks; the TTK
simulation for 1, 2, 4, 8 and 21 players meets T9/T10.

**Built 2026-11-15** (nothing committed or deployed):
- `native/src/fullrun_derelict_gates.inc`: a part at its floor (1 HP; the core
  1 HP above the 30 % meltdown line in the reactor stage) breaks the moment its
  stage has lasted 75 s. Status gains `boss_gate_left`.
- The server's admin skip (feedback `admin_skip`, `FullRun.admin_skip`) lifts
  the gates in that room; players cannot send it. The two instant-kill tests
  use it. `/kill` keeps the gates, as for every gated boss (its own rule:
  "the fastest win those rules allow"), so a Derelict `/kill` takes ~300 s.
- Results: new `derelict_gates_verify` 24/24 (each stage holds 75 s under
  overwhelming damage; a solo pace is never held; 4 players same gates;
  revisit/empty room keeps the clock). Difficulty T9 300.3 s, T10 624.5 s:
  PASS. Combat 87/87, victory 10/10, play 138/138, wall 195/195, mission
  28/28. `mission_score_wire_check` (3 `/kill` wins): win 1 in 298 s.

### Stage 3: midboss (G6, T7, T8)

- New role `mid` between hull and approach, a sealed arena: the way back
  closes on engagement, the way on requires `mid_defeated`.
- Encounter "Lockdown Foreman" (INF name): a shielded command unit inside a
  ring of six shield pylons (ETL's block structure). Pylons break one per
  ≥20 s once their damage is done; the body then has a ≥60 s phase; Wardens
  and Lancers are produced from the arena's bays while pylons stand.
  2–21 players ≥ 195 s; solo ≤ 300 s.
- Midboss chest, no callout, no keys (live rule), Midboss Kills charStat.
- Art: existing original pylons (wall-gun mounts) and escorts. A dedicated
  body sheet set, with the full frame counts of a comparable retail midboss
  BPB, is ChatGPT's (§5); until then the body uses the Bulwark's complete
  original clips at an integer scale, recorded as INF in the art note.

Tests: new `derelict_mid_verify` (lock-in, gates, production cap, death once,
revisit, chest once), the TTK simulation (T7/T8), derelict_play with the new
room, `full_run_state_verify` link rules.

**Built 2026-11-15** (nothing committed or deployed), changing the plan in
two places: the exposed phase is ≥80 s (not 60) so groups reach T7, and the
escorts are Skimmers and Lancers while shielded, Wardens and Skimmers after.
- Room `mid` ("Security core", 2432 × 960, three Control-gallery pieces with
  the approach's existing scene art) between `hull` and `approach`.
- `native/src/fullrun_derelict_mid.inc`: six pylons (V7 wall guns, 3 floor +
  3 ceiling, 6,000 HP armor 50, normal/seeking alternate) ring the Foreman
  (Bulwark clips at native size, 60,000 HP armor 40, shielded). Pylons fall
  at most one per 20 s from engagement; then ≥80 s exposed. Bays build an
  escort every 9 s (≤6 alive) while shielded, every 14 s (≤4) after.
  Engagement (a player past 400 lpx) scales parts +30 %/player to six and
  seals the way back; the fall clears shots, escorts and guns, opens both
  doors, reports `defeated: ["mid"]` and the Foreman's feet for the chest.
  Titles: LOCKDOWN FOREMAN, FOREMAN EXPOSED, LOCKDOWN LIFTED.
- The Midboss Kills charStat is not sent by any BarSteak midboss yet; that is
  a server-wide gap outside this stage.
- Results: new `derelict_mid_verify` 42/42; difficulty T7 200.0 s (2–21
  players; 2 players 213 s), T8 263.0 s solo: PASS; generation 165/165 (16
  new midboss-room checks); gates 24/24, combat 87/87, victory 10/10, play
  138/138, wall 195/195, mission 28/28; server boot clean.
- New `research/tools/wire/derelict_mid_wire_check.py` on the real server:
  10/10 (`/kill` to the chest 198 s; "RETAIL_CHEST derelict_run@mid#1
  items=6 keys=0"; no callout, key grant or mission score; the approach still
  arrives); `derelict_portal_wire_check --part all` PASS.
- Not from this work: `full_run_state_verify` stops at its first map without
  a "run-reference" fixture (`derelict_run`, listed in the committed
  `generated_run.gd`), and then hangs.

### Stage 4: route pressure and production (G7, G8, G10, T1–T3, T6, T12, T15)

- Per-piece enemy budget rises along the route (entry 3 → hull 5 per piece)
  so the approach no longer holds half the route. The approach's
  "three times the previous roster" rule is kept as a count (42–45), not
  re-multiplied.
- **Fabricators** (production): destructible machines (4,000 HP, armor 50)
  that build a Skimmer or Lancer every 6–8 s while a player is within 600 lpx,
  at most 3 alive each; ≥1 per room from cargo on. Art is ChatGPT's.
- **Lockdown shutters**: destructible bulkheads on the main line (6,000 HP,
  armor 75 = 24 k EHP, no fire), EGY's force-field role.
- The crew annex becomes the supply room: dense, with a doubled drop rate.

Tests: `derelict_difficulty_verify` meets T1–T4, T6, T12; derelict_wall's
pre-boss count check unchanged; derelict_play arrivals clear; a step-cost
benchmark (T15) in the same tool.

**Built 2026-11-15** (nothing committed or deployed), in part (4a):
- `native/src/fullrun_derelict_route.inc`: robots per piece entry 4, cargo 5,
  reactor 6, catwalks 6, assembly 7, hull 7; the original two or three come
  first (ChatGPT's placement unchanged), extras take the nearest clear
  navigable cell that touches no other robot. The approach keeps its own
  three-times rule (42–45). The crew annex (catwalks' tier) gets 6.
- Species HP ×1.8 in `mob_hp` (Skimmer 1,620, Warden 2,880, Lancer 2,340,
  Bomber 2,160, Bulwark 8,640, Prism 3,240); armor and fire unchanged.
- The crew annex is the supply room: each kill there rolls its drops twice.
- Not built (4b, needs ChatGPT's art): Fabricators (spec above: 4,000 HP,
  armor 50, a Skimmer or Lancer every 6–8 s within 600 lpx, ≤3 alive each)
  and lockdown shutters. T12 stays open until then.

Measured (16 seeds, `derelict_difficulty_verify` 14/14, including "no two
robots start inside one another"):

| | EGY | ETL | Derelict before | Derelict now |
|---|---|---|---|---|
| Route robots | ≈254 | ≈674–718 | 115 | 228 |
| Route EHP (T1) | ≈310 k | ≈865 k | 300 k | **985 k** |
| EHP / 1000 lpx (T2) | ≈15.5 k | ≈37.5 k | 11.4 k | **37.5 k** |
| Robots / 1000 lpx (T3) | 12.7 | 29.2 | 4.4 | 8.7 |
| Fire / 1000 lpx (T4) | ≈350 | ≈200 | ≈800 | ≈1,400 |
| Largest room share (T6) | ≈30 % | ≈27 % | 51 % | 30 % |
| Worst room step, 4 players (T15) | — | — | — | 0.84 ms |

Rooms, seed 0 (robots / EHP): entry 16 / 42 k, cargo 24 / 66 k, reactor
30 / 89 k, catwalks 30 / 82 k, assembly 35 / 216 k, hull 35 / 180 k, approach
45 / 284 k.

Regression: midboss 42/42, gates 24/24, combat 87/87, victory 10/10, play
138/138, wall 195/195 (approach still 42–45), mission 28/28, generation
165/165, drops 271/271; server boot clean; midboss wire check PASS (chest at
198 s), portal wire check PASS.

Balance caveat: these are measured inputs, not playtests. Fire pressure is
now ~4× EGY's; the 1.5 s post-hit immunity caps damage at one hit per 1.5 s,
but a solo player will be hit far more often. If playtests find the route a
sponge, HP ×1.5 instead of ×1.8 gives ~820 k (2.6× EGY, 0.95× ETL).

### Stage 5: taller rooms (G9, T13), art-led

Three route rooms ≥1600 lpx tall with vertical routes, reusing the measured
step heights and the V3 calibration. Pieces, surfaces and scene art are
ChatGPT's pipeline; Claude adds the T13 check and reruns the targets.

### Stage 6: open the portal (G13)

User decision. The code is done and tested (`DERELICT_PORTAL.md`); turning it
on is `BARSTEAK_DERELICT_PORTAL=1` in the server's environment.

### Stage 7: the Custodian fight, finished (built 2026-11-15)

User direction, via main: "when the head dies, it starts chasing the player
like etl, and shooting line lasers like the guys in sc"; "make it seem
finished … somewhat of a bullet hell … more moving platforms"; "give the boss
way less health … u cant kill the turrets, and add in more turrets". All new
logic is in `native/src/fullrun_derelict_boss.inc`; the hooks in ChatGPT's
files are listed in section 5. Test: `game/tools/derelict_boss_fight_verify.tscn`.

**References measured for this stage** (raw notes:
`research/artifacts/derelict/art-spec-references.md` and the session's
scratch reports):

| Topic | Source | Measured |
|---|---|---|
| ETL chase | 22 boss-room recordings, 3 fights (`etl_captures`); r4 `participants.py` | 2D flight, constant acceleration 32 lpx/s² (late phases 150), caps 150 / 162.5 / 175 / 187.5 lpx/s, aims at the target 0.7 s (0.6) ago, overshoots, contact 60, target = top damager in the last 10 s within 281 lpx, re-picked every 10 s |
| SC line lasers | sc.tank / sc.flytank / Bonesaw (`fullrun_sc_enemies.cpp`, `fullrun_sc_bonesaw.cpp`, `sc_reference.zip`) | segments every 16 lpx, ≤ 50 (784 lpx), stop at solid terrain; aim locks; warning 1.0 s, then 8 × 8 damage boxes for 1.0 s, 35 a hit |
| Boss bullets | SC, EGY, ETL, EUB, EVQ recordings | speed typical 150–170 lpx/s, max 229–273; peak alive typical 25–48, max 94 (EUB); walls get ≥ 1.3 s telegraphs; spirals step 14–27° |
| Boss guns | EGY Dropship `hulk.bossgunturret` (`EGY_BOSS_MEASURED.md`) | 8–18 in 2336 lpx (3.4–7.7 per 1000), invulnerable; ship-wide salvos: aimed 45 dmg at 167.8 lpx/s every 4.15 s after a 1.07 s charge, 6-pellet scatter at 122 every 7.15 s, homing every 9.66 s; silent the first 9.8 s; join within ~500 lpx |
| Moving platforms | EGY boss, SC boss/Hive, EUB, EFB captures | one-way; tiers 48–80 apart; 10–14 movers a boss room; 58–76 lpx/s; idle bob 1000 mp / 2 s |

**What changed**
- **Health** 330,000 → **168,000** base (core 88 k, head 44 k, arms 18 k
  each); the meltdown now starts at half the core (was 30 %); parties scale
  +75 % a player to eight (was +30 % to six). A solo player at the reference
  damage brings each part down ~4 s after its 75 s gate opens.
- **The head** is part 1 (`custodian-head`). Before: its death left an
  invulnerable shell hovering over the nearest player and still firing, and
  the body slid along the floor at 28 lpx/s. Now the head falls to the floor
  as wreckage and **the core tears free and chases** on ETL's law (stage 3:
  32 lpx/s², 150 lpx/s; meltdown: 150 lpx/s², 175 lpx/s), contact damage 60,
  never lower than 64 lpx above the floor (a player can always pass under).
  Broken arms become harmless debris orbiting it; the legs stay behind.
- **Lasers** (SC rules) from the core once the head is gone: a fan of three
  beams 34° apart (stage 3), a cross of four (meltdown); the core stands still
  while it lasers. Original art: 72-angle rotation sheets (section 5, item 1);
  placeholder amber aim dots, then bolt orbs.
- **Patterns** (the director replaces V7's attack block, keeping its 1.98 s
  charge / 1.98 s attack rhythm and clips): arm fans, the floor slam, gap
  rings (a 75–90° lane), sweeping bullet walls with a 100-lpx floor gap,
  2–3-arm spirals (17.8° a shot), lasers; light rings while it chases. Stage
  lines: HEAD EXPOSED, CORE UNBOUND, MELTDOWN, CUSTODIAN DESTROYED.
- **Defeat**: a chain of five blasts over the parts (the Bulwark's original
  27-frame death clip), the battery powers down, then V7's whiteout and
  completion.
- **Guns**: all invulnerable (no HP bar), 16 → 23 (6.4 per 1000 lpx), on the
  EGY battery law above; no point-blank release (160 lpx, INFERRED fairness);
  scatter 11.5° apart. They shut down with the boss (lamp out, barrel home,
  13-frame shutdown sheet when its art exists).
- **Decks** 6 → 10: ChatGPT's six (the stacked 256/168 pair now moves in phase,
  ±24 lpx; it crossed every cycle and sank to 16 lpx above the floor) plus a
  192 tier at y 616 and a 288 tier at y 464 each side; every tier within the
  87-lpx jump of the last.
- **Floor lanes** now arm two lanes, every fourth (V7 armed two, then four,
  ADJACENT lanes: up to 1,260 lpx no player could leave in 1.2 s).

**Measured (dodge bot, 300 s fights at the reference damage):**

| | Solo | 4 players | Real reference |
|---|---|---|---|
| Fight length | 314 s | 300 s | ETL 246–252 s |
| Bullets emitted / s (stage 1 / 2 / 3 / 4) | 7.5 / 8.1 / 5.5 / 6.1 | 7.6 / 8.1 / 5.5 / 6.2 | typical 2–10, EVQ 9.8, EUB 13.7 |
| Peak bullets alive | 90 | 84 | typical 25–48, EUB 94 |
| Bot hits / forced hits | 1 / 0 | 3 / 1 | — |
| Decisions with a clear move | 99.8 % | 99.0 % | — |
| Longest wait at a held part (1–8 players) | 0 s | 11–14 s | — |

`derelict_boss_fight_verify` (48 checks):
- the post-head phase alone: no chase or laser before the head breaks; the
  chase, its cap and contact damage; a laser warns 1.0 s, then hurts (44);
- every pattern's geometry from the kernel's own table: ring lanes ≥ 46 lpx at
  200 lpx, fan cones leavable in time, wall gap and telegraph ≥ 1.3 s, spiral
  spacing, laser spacing, lane escape < warning;
- two full fights with the dodge bot: won, ≥ 97 % clear decisions, ≤ 1 forced
  hit per 100 s, ≤ 260 bullets alive, guns dark after the win.
`derelict_difficulty_verify`: T9 300 s, T10 314 s (≤ 330, revised), T16 wait
≤ 25 s for 1–8 players.

**Art and sound only fixes** (section 5 spec): laser sheets (item 1), gun
shutdown (5), thrusters (6). Hit feedback relies on the client's own hit
flash; a hit-spark sheet and a laser charge sound would help.

### Stage 8: open pre-boss rooms (built 2026-11-15)

User direction: "make the pre boss rooms more open, with more turrets and
more mobs. It should be quite open, with the main obstacle being the
enemies." The pre-boss rooms are the hull and the approach.

**References** (EGY's 163 captured combat rooms, ETL's live rooms, SC
templates): open rooms hold 14–20 enemies per 1000 lpx (EGY median 13.9,
green 18.2) spaced ≥ 95 apart (EGY 102, SC 110) on ≥ 3 heights; turrets 5–6
per 1000 lpx (EFB 5.5, EGY boss 5.6), ≥ 130 apart on a surface, firing
0.25–0.35 shots/s at 76–170 lpx/s (homing to 231). The Derelict's modules,
least open first: core-tower .65, low-passage .71, bulkhead-chicane .73 …;
most open broken-span .98, crane-bay .96, fractured-ribs .95.

**What changed**
- The approach's modules: low passages and the chicane → broken-span and
  crane-bay (the gallery stays the exit). They borrow the catwalks' and
  cargo's scene art until approach versions exist (`scene_art_role`).
- Robots: V7's "three times the previous roster" (42–45, clumped within 64
  lpx) → 12 a piece spread ≥ 95 apart on three heights (approach 58–59, 15.6
  per 1000); the hull 11 a piece (55–66, 14.8–15.2 per 1000).
- Guns: the approach 12 → 20–21 (5.4–5.7 per 1000), the hull 0 → 18–19;
  destructible, as real pre-boss turrets are. Every wall gun's fire comes down
  to the measured batteries: one 3-bullet burst a cycle at 230 lpx/s (missiles
  at 231), was 9 bullets at 480 (seekers 2 at 400).

| Room (seed 0 / 3 / 7) | Robots | per 1000 lpx | Mean spacing | Height spread | Guns |
|---|---|---|---|---|---|
| Approach | 57 / 57 / 57 | 15.4 | 120 | 440 | 21 / 21 / 21 |
| Hull | 54 / 66 / 66 | 14.5–15.2 | 110–115 | 368 | 19 / 18 / 18 |

(The assembler takes back the one robot standing where it goes; the
approach's extra guns sit on the ceiling and side walls, leaving the floor to
the robots.) Route now (16 seeds, `derelict_difficulty_verify` 15/15): 264
robots, 1.19 M EHP (3.8× EGY, 1.37× ETL), 45.1 k EHP and 10.0 robots per
1000 lpx, largest room 29.9 %, worst room step 1.36 ms (4 players).

Not done (art-led): every module keeps a floor plinth 32–280 tall, so no
floor run inside a piece exceeds 416 lpx (real open rooms: ≥ 784). Low-plinth
variants of the open modules, and approach scene art for broken-span and
crane-bay, are ChatGPT's (section 5).

### Stage 4b: assemblers and lockdown shutters (built 2026-11-15, placeholder art)

- **Assembler** (the fabricator; renamed, `fabricator` is a player shell): one
  a room from the cargo hold on (6 of 7 route rooms, T12), 96 × 64 on the
  floor, 4,000 HP, armor 50; a Skimmer or Lancer every 6–8 s while a player is
  within 600 lpx (EGY's bays: 4.0–7.1 s), its 2.0 s build clip (and an amber
  lamp) the telegraph, the robot out at 792 ms of the release clip; at most
  three of its own alive. Placeholder: the trap turret's body.
- **Lockdown shutter**: one across the middle seam of the reactor, catwalks,
  assembly, hull and approach; 32 lpx wide, the seam's full opening; EGY
  `hulk.fgen`'s 3,000 HP and armor 75 (was planned 6,000); robots do not pass
  it; destroyed, the way opens. Placeholder: an amber field strip.
- Test: `game/tools/derelict_production_verify.tscn` (54 checks: a producer
  in 6 of 7 route rooms on three seeds, the 6–8 s cadence, the cap of three,
  nothing built with no player within 600 lpx, death; the shutter's HP,
  armor, span, and opening).

**Regression after stages 7, 8, 4b** (2026-11-15): production 54/54, wall
195/195, generation 165/165, play 138/138, combat 87/87, security 87/87,
gates 24/24, victory 10/10, midboss 42/42, mission 28/28, boss fight 48/48,
drops 271/271, difficulty 15/15; server boot clean; midboss wire PASS (chest at
198 s). Portal wire: part "on" passes; part "off" fails only because 16 of
ChatGPT's new `traps-v8` sheets (`sheet-trap*`, wired by its
`fullrun_derelict_trap_art.inc`) are not in the built add-on pack yet; every
image these stages send is in it.

### Platform fix: one platform per ledge (2026-11-15)

User report: "it seems as some of the paltforms are two platfors". Two bugs,
in the live build (deploy-snap29) and the tree, in every route room:
1. `research/tools/derelict/platform_layout.py` turned a ledge that was both a
   legacy hover and attached to structure into **two** platforms: an attached
   fixed shelf where the ledge was and a hover deck of the same width moved
   32–48 lpx off it (e.g. the control gallery's 112 shelf at y 704 with its
   copy hovering at 656).
2. The kernel's `skip_ledges` never matched (`Array::has` compared the int
   index with JSON's floats), so every replaced ledge also stayed as an
   invisible collider under its art.
Old build, 16 seeds: 1,004 doubled pairs, 5,018 hidden ledges. Separately,
snap29's bridge has V7's stacked 256/168 decks crossing every cycle (fixed by
stage 7's decks).

Fix: a ledge is one platform (the attached shelf stays; its hover copy is not
emitted), skip indices match numerically, and no collision ledge is left under
platform art or under the spot a deck moved off (`fullrun_derelict_route.inc`
`skip_ledge`, `ledge_under_art`, `hover_copies_shelf`; the builder now uses
`elif`). Check: `game/tools/derelict_platform_verify.tscn` (no copies within
48 lpx, no overlaps, no hidden ledges at platforms, the bridge's decks never
within a player's height while they move): fails on the old build, 5/5 now
(3,523 platforms over 16 seeds).

### Stage 9: open route rooms (built 2026-11-15)

User direction: "the rooms in the derelict still need to be more open" (all
route rooms, after stage 8's pre-boss rooms).

MEASURED reference (open-room study, stage 8): the open real combat rooms
(EGY's halls and green rooms, SC's scmid09/18) have 0.95–1.00 open air in a
640 × 504 window. The Derelict's modules in the 504-lpx combat band:
core-tower .65, low-passage .71, bulkhead-chicane .73, press-line .81,
storage-bank .81, cooling-trench .83, robot-racks .87, control-gallery /
crew-cabins / crumpled-entry .89, engine-nozzle .94, fractured-ribs .95,
crane-bay / split-deck .96, broken-span .98. Each module's walls are drawn
into its surface image, so cutting walls inside a module needs new art
(section 5); the kernel-side change is the module choice.

Rule: at most one piece under 0.90 per room (its signature piece); the rest
from the open modules. Scene art for a borrowed module comes from the room
that owns it (`scene_art_role`) until the room's own exists.

| Room | Before (pieces) | Now (intro / anchor / exit / fillers) | Open air before → now |
|---|---|---|---|
| Entry | crumpled-entry, low-passage, split-deck | crumpled-entry / broken-span / split-deck / split-deck | ~0.87 → 0.95 |
| Cargo | storage-bank, crane-bay, storage-bank, low-passage | crane-bay / storage-bank / crane-bay / crane-bay, broken-span | ~0.82 → 0.93 |
| Reactor | cooling-trench, core-tower, low-passage | split-deck / cooling-trench / engine-nozzle / split-deck, engine-nozzle | ~0.77 → 0.92 |
| Assembly | robot-racks, press-line, robot-racks | robot-racks / broken-span / split-deck / split-deck, engine-nozzle | ~0.86 → 0.94 |
| Approach (stage 8) | low-passage, bulkhead-chicane, control-gallery | broken-span / crane-bay / control-gallery / broken-span | ~0.75 → 0.96 |
| Crew annex | crew-cabins, split-deck, crew-cabins | crew-cabins / split-deck / broken-span / broken-span | ~0.90 → 0.96 |
| Catwalks, hull | already open | unchanged | 0.97, 0.95 |

("Before" from the module geometry; "now" is the measured minimum over 16
seeds.) The approach keeps 11 robots a piece (53, 14.3 per 1000 lpx) so it
stays under T6's 30 % share once the other rooms changed.

Check: `game/tools/derelict_openness_verify.tscn` (384 checks): every route
room on 16 seeds has ≥ 0.90 open air, at most one piece under 0.90, and an
open span ≥ 1200 lpx wide with ≥ 240 lpx of headroom (now 1,816–3,664).
Difficulty after it: 260 robots, 1.17 M EHP (3.8× EGY), 9.9 robots and
44.4 k EHP per 1000 lpx, largest room 29.4 %, worst step 1.25 ms; T1–T3, T6,
T9, T10, T15, T16 pass.

Not done (art-led, section 5): wall-free and low-plinth variants of the
modules, so even the signature pieces open up, and each room's own scene art
for the modules it now borrows.

### Hitbox fit: boxes match their art (2026-11-15)

User report: "the art should fit the hitboxes. The hitboxes are way bigger
than the art for the boss". Measured with `game/tools/derelict_hitbox_verify.tscn`:
every box a player can hit or touch, against the opaque pixels of the art the
original client draws for it (its add-on rule: a still at the box's corner at
its vid size; a sheet centred on the box the client assumes for its key; the
union over every frame of every living clip the object plays (idle, charge,
attack, move; not death), mirrored for species that turn; a wall gun's
barrel included). Units lpx (1 lpx = 2 native px).

| Object | Box | Opaque art | Box beyond art, worst side |
|---|---|---|---|
| Custodian head (was) | 104 × 72 | 65 × 72 | **19.5** (empty either side) |
| Custodian head (now, `custodian-head-fit-v3`) | 66 × 72 | 65 × 72 | 0.5 |
| Custodian core (was) | 160 × 160 | 160 × 152 | 7.5 (empty top) |
| Custodian core (now, `custodian-core-fit-v3`) | 160 × 152 | 160 × 152 | 0 |
| Custodian arms | 92 × 152 | 86–93 × 153–154 | 6 / 0 |
| Custodian legs (solid, not hittable) | 86 × 112 | 77–80 × 112 | 4.5 / 3 |
| Wall guns, normal (mount + barrel) / seeker | 48 × 48 | plate + barrel / 48 × 48 | 0 |
| Lockdown Foreman (Bulwark art) | 56 × 64 | 67 × 67 | 0 |
| Skimmer, Lancer, Bomber, Prism | 32 × 32 | 44 × 35–37 | 0 |
| Warden | 32 × 48 | 40 × 44 | 4 |
| Assembler (placeholder) | 96 × 64 | 96 × 64 | 0 |
| Floor trap gun (ChatGPT's V8 sheets) | 36 × 36 | 36 × 31 over its idle, charge and firing clips | 5 |

The head and core are still images drawn at their box's size, so their art
was cropped to its own pixels (`custodian-head-fit-v3.png`, 132 × 144;
`custodian-core-fit-v3.png`, 320 × 304, both in `scene-v3/pieces`): the same
original pixels, no new art. The boxes shrink to match, on the same centres.
For comparison, ETL's chasing body is a 128 × 128 box (LIVE, `wmp = hmp
65536`); the core is 160 × 152. The check fails when any box extends more than
6 lpx beyond its art on any side (69 kinds on seed 0: the boss, the midboss,
its pylons, every robot species, every gun and trap gun, the assemblers;
since stage 10 it counts every shootable object, not only solid ones).

### Door locks: a locked door looks closed (2026-11-15)

User direction: "If theres a midboss or a boss, and the player canot go in
the next door, it should look closed." Every door whose link carries a
requirement (the midboss arena's and the bridge's: the way back while the
fight runs, the way on until the win) gets a shutter over its doorway, drawn
exactly while the server holds the door and hidden the moment it opens
(`native/src/fullrun_derelict_doors.inc`; hooks in `get()`, `step()`,
`reply()`). The doorway is the dark opening MEASURED in ChatGPT's door art at
its drawn scale: `door-airlock-v3` 16,24 36 × 70 lpx; `door-bulkhead-v3`
17,24 38 × 68 (mirrored for right-hand doors, like the doors). Preview:
`builds/derelict-door-lock-preview.png`.

Art through the swap point (spec item 9 below); until it exists, a placeholder
of plain fills every client with the pack draws: a steel shutter with three
dark slats over the opening, red lamp strips over the jamb and the top strip.
Check: `game/tools/derelict_door_lock_verify.tscn` (32 checks: no locks in
route rooms; the arena and the bridge shut the way on from arrival, shut the
way back when the fight engages, keep the way on shut for the whole fight and
the bridge's death program, open both at the win, survive a revisit; the
overlay is drawn exactly while a door is shut; the shutter sits inside the
frame and covers the measured doorway).

### Wall decor: rear-wall props (2026-11-15, waiting for art)

User direction: "create art to go on the walls as well to make the map look
more filled up." `native/src/fullrun_derelict_decor.inc` (hook: `get()`
after the door locks; the status lights blink in `step()`) places props on
the rear wall of every route room, the midboss arena and the bridge, on the
art pass's rules (DERELICT_ART_PASS_V3.md; sizes from its ETL lab scenery
calibration): floor props stand on a flat support edge, cables hang from a
ceiling edge, vents and hazard signs sit on the wall 30 % down; candidates on
the 160-lpx rear grid; major props 150 lpx (300 native px) apart, others 64;
scenery only (no collision, z 600: in front of the backdrop, behind terrain
and play); never over a door (and its surround), platform (with a deck's
whole path and a standing player), trap, gun, robot, assembler, shutter, boss
part or arrival point; a panel carries a status light; variety seeded per
room.

Swap point: a prop appears only once its PNG is in `scene-v3/pieces`
(`decor-fusebox-{1,2,3}-v3` 40 × 52 lpx, `decor-panel-{1,2,3}-v3` 48 × 80,
`decor-pipes-{1,2}-v3` 64 × 102, `decor-conduit-tall-v3` 75 × 319,
`decor-vent-v3` 48 × 32, `decor-cables-v3` 160 × 32,
`decor-machinebank-{1,2}-v3` 208 × 256, `decor-hazardsign-v3` 32 × 32,
`sheet-decor-statuslight-4-v3` 4 × 16 × 16 at 528 ms; native px are twice
these). Until then nothing is drawn, so it is safe to ship.
`BARSTEAK_DERELICT_DECOR_PREVIEW=1` (tests only) lays them out as if present:
seed 0 then has 5–11 props a room (entry 7, cargo 10, reactor 8, catwalks 9,
assembly 11, hull 5, arena 9, approach 7, bridge 7, annex 10).

Check: `game/tools/derelict_decor_verify.tscn`, run as shipped (no prop
without its art: 11 checks) and with the preview flag (123 checks on three
seeds: ≥ 1 prop a piece, no overlaps, spacing, scenery, ≤ 16 images added).

Image budget: a played seed-0 run already sends ~125 distinct Derelict images
before any decor (rooms, scene art, robots' move/attack/death clips, V8 trap
sheets, boss clips); the decor adds up to 16. The Mac module's cap is 256
names (`retail_menu.cpp` `draw_derelict_image`), so it fits there; a client
with a 128-image cap would already be over it without the decor.

### Stage 10: enemies fire more often; only the big ones are walls (2026-11-15)

User direction: "make the enemies in the derlict shoot more often. Also,
only make the big enemies walls, and make the smaller ones not walls."

MEASURED, real regular enemies (retail captures: EGY drones/lizards, EVQ,
EUB, ETL, EFB; 23 small and 9 heavy types): small ones fire every ~2.1 s
start to start (q25 1.97; fastest dumb.trooper 1.28, robosweeper 1.52, lizard
commando 1.62) after a 0.25–0.77 s windup; heavy ones every ~4 s (fastest
2.09) after 0.8–2 s; turrets 3.0–3.35 s (ETL turretv/turreth, EFB iturret).
Solidity: no moving enemy in real StarBreak is solid at any size; only static
structures (walls, doors, barricades, generators, force fields, boss body or
platform pieces) are terraintype 1. The user's rule here makes the big bodies
walls anyway.

| | Before | Now (measured by `derelict_enemy_verify`) |
|---|---|---|
| Skimmer, Bomber, Prism, Warden: windup / start-to-start | 1.12 s / ~2.4 s | 0.66 s / 1.7 s |
| Lancer (fires, then dashes) | ~2.8 s | 2.2 s |
| Bulwark, Foreman | 1.12 s windup, fans every 0.25 s through a 5.5 s clip | unchanged (0.6 s between fans; faster than any real heavy) |
| Wall guns, midboss pylons | a burst each 5.8–6.3 s | each 3.0–3.3 s |
| Floor trap guns | 5.8 s + | 3.2 s + |
| The bridge's battery | EGY's measured law | unchanged (it is the measured boss battery) |
| Walls (terraintype 1) | every robot | the Bulwark class only (Bulwark, Foreman); the rest pass through, still hurting on contact (26–38) |

The faster windup plays each small robot's attack clip faster so the shot
still lands on the same frame (every frame kept: V7's death-speed rule).
Hooks: `fullrun_derelict_route.inc` (`mob_windup`, `mob_cooldown`,
`attack_play_ms`, `mob_solid`, `trap_period`, `WALL_CYCLE`). Check:
`game/tools/derelict_enemy_verify.tscn` (each species' cadence floor, a wall
gun's, and solid-only-for-big over 4 seeds); `derelict_wall_verify`'s wall
tests now use a Bulwark.

### Stage 11: easier, by the user's call (2026-11-15)

User direction: "derelict is too hard. make enemies shoot slower, have 60%
health, and their bullets be slower too". Server-only (no client change).

| | Before (live, snap31) | Now |
|---|---|---|
| Robot health (Skimmer, Warden, Lancer, Bomber, Bulwark, Prism) | 1,620 / 2,880 / 2,340 / 2,160 / 8,640 / 3,240 | 972 / 1,728 / 1,404 / 1,296 / 5,184 / 1,944 |
| Custodian (core / head / arms) | 88,000 / 44,000 / 18,000 each = 168 k | 52,800 / 26,400 / 10,800 each = 100.8 k |
| Midboss: pylons / Foreman | 6,000 / 60,000 | 3,600 / 36,000 |
| Route guns, trap guns / assemblers / shutters / mines | 2,400 / 4,000 / 3,000 / 180 | 1,440 / 2,400 / 1,800 / 108 |
| Boss stage gates (each) / midboss gates | 75 s / a pylon each 20 s, 80 s exposed | 45 s / 12 s, 48 s (the same 60 %: at 60 % health the old gates would only leave players waiting at a held part) |
| Small robots: windup / start-to-start | 0.66 s / 1.7 s | 1.12 s / ~2.4 s (pre-stage-10; the real median is 2.1 s) |
| Lancer | 2.2 s | ~2.8 s |
| Bulwark, Foreman (the main damage source) | a fan each 0.25 s through recovery | a fan each 0.5 s |
| Wall guns, pylons / floor trap guns / assembler builds | 3.0 s / 3.2 s / 6–8 s | 5.8 s / 5.8 s / 8–10 s |
| The bridge's battery (EGY's law) / boss rests / spiral | 4.15, 7.15, 9.66 s / 0.6–1.2 s / a shot each 0.24 s | 5.5, 9.5, 12.8 s / 0.9–1.8 s / 0.32 s |
| Shot speed | as designed (robots 180–340, guns 230/231, boss 160–240 lpx/s) | 75 % of each, lifetimes ×1.33 so every shot reaches as far; the battery keeps EGY's measured 167.8 / 122 / 160 |

Measured after (`derelict_difficulty_verify`, 16 seeds): route 260 robots,
0.70 M EHP (2.3× EGY, 0.81× ETL), 26.6 k EHP and 9.9 robots per 1000 lpx,
largest room 29.4 %; boss 180 s for groups, 189 s solo, waits ≤ 8 s (1–8
players); midboss 120 s for groups, 158 s solo. New target band
(`targets.json`, enforced stage 11): T1 ≥ 650 k, T2 ≥ 25 k, T7 ≥ 117 s,
T8 ≤ 200 s, T9 ≥ 180 s, T10 ≤ 210 s (T3, T6, T15, T16 unchanged). The
Derelict is still harder than EGY on every measure and now below ETL on
health; the fight lengths sit between EGY's 111 s and ETL's 246 s.

### Midboss fix: the Foreman always visibly dies (2026-11-16)

User report on snap31: "midbos cant seem to die". The live journal could not
be read from this session (SSH denied); the cause found in the code: once
exposed, the Foreman was held at 1 HP until its exposed minimum (then 80 s)
ran out. A party fast enough to strip its HP early watched a 1-HP (often
client-predicted empty) bar for up to that long, through deaths and revives,
with no sign of progress. Now its floor drains from full at exposure to 1 as
the gate's time runs out, but only while damage presses on it: the bar keeps
falling under fire, stops when the party stops, and the Foreman falls the
moment its time is up (`mid_foreman_floor`, `MidBoss::pressed_until`).
Tests: `derelict_mid_verify` (44: pressed, it sits on its floor, not 1 HP;
its HP keeps falling; left alone it doesn't drain; it falls at its gate) and
the new `derelict_mid_coop_verify` (four players engage, wipe in the shield
phase (the clock pauses), are revived, a fifth joins late, one dies and
returns while it is exposed; hit at the reference damage its HP never parks
and it dies within 1 s of its 48 s gate). The Custodian's stage gates still
hold a part at 1 HP (for at most ~8 s for 1–8 players since stage 11); the
same draining floor would suit them if players report it.

## 5. Working with ChatGPT

ChatGPT built the combat, wall turrets and the Custodian, and its V7 work is
uncommitted in `fullrun_derelict.cpp`, `fullrun_derelict_combat.inc`,
`fullrun_derelict_wall.inc` and the art folders (last edits 16:36–16:59
today). Proposed split:

- **Claude:** stages 1–4 logic and tests, in new files where possible
  (`fullrun_derelict_gates.inc`, `fullrun_derelict_mid.inc`,
  `fullrun_derelict_route.inc`, new verify tools) and server GDScript. Hooks
  into ChatGPT's files are single, commented lines, plus the tuning
  constants named in stage 4.
- **ChatGPT:** new art (midboss body, fabricator, shutter, taller room pieces),
  AI changes to existing species, and the G11 bolt animation check.
- Neither rewrites the other's files wholesale; each merges onto the current
  file.

**Art requests for ChatGPT** (all original pixels; sizes, placement and
full clip frame counts from the real BPB/maps per AGENTS.md):
1. *Lockdown Foreman* body sheets (move / attack / death) to replace the
   Bulwark clips it borrows; budgets from a comparable retail midboss BPB;
   keep its 56 × 64 logical hitbox or record a measured new one.
2. *Fabricator* (stage 4b): a floor-mounted production machine, idle /
   building / death clips, budgets from EUB's `dumb.teleportspawner`; the
   code places 1–2 per room from cargo on once the sheets exist.
3. *Lockdown shutter* (stage 4b): a destructible bulkhead spanning the
   504-lpx connector opening between pieces (y 328–832), idle / hit / death,
   budgets from EGY's `hulk.ffield` / `hulk.fgen`.
4. Taller route rooms (stage 5): pieces, surfaces and scene art.

### Art spec for traps and the boss fight (stages 4b, 7, 8)

For ChatGPT (or another image tool). Everything here is **original pixel art**
in the existing Derelict style. Sizes and clip budgets come from comparable
real StarBreak objects, read from the original client's BPB
(`game/assets/texture/<set>.m.bpb`) and retail captures (AGENTS.md);
references are in `research/artifacts/derelict/art-spec-references.md`.
Units: logical px (lpx); 1 lpx = 2 native client px.

**Drop-in rule (the swap point).** Save each sheet as
`game/assets/derelict/scene-v3/pieces/<key>.png`, the folder both clients and
the add-on pack already read. The server switches from its placeholder to a
key as soon as that file exists, with no code change: restart the server and
rebuild the add-on pack (`research/tools/client_addons/build_derelict_surfaces.py`).
- Name sheets `sheet-<name>-<state>-<frames>-v3`. The frame count in the
  name is how both clients slice the sheet.
- Lay frames left to right in rows of at most 24 (72 frames = 24 × 3), all
  the same size, on a transparent RGBA background.
- Animated objects are centred on their art, so draw each frame centred in
  its canvas. Floor objects stand on the canvas's bottom edge.
- Style: crisp hand-clustered pixels, 3–4 cel-shaded metal bands, a thin
  navy contour, bevelled pale blue-grey steel, deep navy recesses, cyan power
  channels, amber warning lamps, chipped paint, straight side elevation. Match
  the Derelict robots and the V7 wall guns. Nothing traced from StarBreak.

| # | Object | Key(s) | Frame (lpx) | Clips: frames / ms | Box and anchor | Comparable real clips |
|---|---|---|---|---|---|---|
| 1 | **Line laser** (Custodian, stage 7) | `sheet-laserwarn-72-v3`, `sheet-laserfire-72-v3` | 32 × 32 | 72 frames each = **72 rotations**, frame k at k × 5°, 0° pointing right, clockwise (screen y down). `warn`: a 2-lpx amber/white aiming line. `fire`: a 13–19-lpx beam with a white core and red-orange edges. Both are tiles that overlap by half (placed every 16 lpx), so line ends must blend. | centre; damage boxes 8 × 8 are separate, invisible | `sc.aim`: create 4/264, idle 23/1980 (2 lpx thick to 396 ms, 6 at 528, 13 at 660, 13–19 to 1914), destroy 5/396. The add-on cannot rotate art, so each state is a rotation sheet, as the wall gun's 72-frame barrel already is. Server timing: warn 1.0 s, fire 1.0 s. |
| 2 | **Assembler** (the fabricator; "fabricator" is taken by a player shell) | `sheet-assembler-idle-15-v3`, `-build-16-v3`, `-release-12-v3`, `-damaged-15-v3`, `-death-11-v3` | 128 × 96 | idle 15/990; build 16/2000 (frame times 0,132,198,264,330,462,660,726,792,858,990,1188,1254,1320,1386,1452); release 12/1320, the robot leaves at 792; damaged 15/990 (an idle with sparks, below 40 % HP); death 11/726 | collision 96 × 64, bottom-centre on the floor; a bay opening at least 40 × 56 | `dumb.teleportspawner` idle 15/990, destroy 11/726; `forest.goblinhive` 16/2000; `sc.spiritspawner` summon 12/1320 (emit at 792) |
| 3 | **Lockdown shutter**, field | `sheet-shutterfield-idle-15-v3`, `-death-24-v3` | 32 × 126 tile, stacked 4× to span the 504-lpx doorway | idle 15/990 (a shimmering force field); death 24/1650 (it breaks up) | field box 32 × 504 | `hulk.ffield` idle 15/990; `sc.dropwall` destroy 24/1650 (the tallest real wall break) |
| 4 | **Lockdown shutter**, emitter caps (top and bottom) | `sheet-shuttercap-idle-15-v3`, `-death-13-v3` | 32 × 48 | idle 15/990; death 13/858 | set into the floor and ceiling rims | `hulk.fgen` destroy 13/858 |
| 5 | **Boss-room wall gun, shutdown** (the guns are now invulnerable) | `sheet-wallnormal-<dir>-shutdown-13-v3`, `sheet-wallseeker-<dir>-shutdown-13-v3` (dir: right, down, left, up) | 48 × 48 (the V7 guns' canvas) | 13/924, the lamps and core going dark; it ends on an unlit frame that the server holds | the V7 mounts, unchanged | `hulk.bossgunturret` idle 10/1320, destroy 13/924 (it has no shutdown clip, so this reuses its budget) |
| 6 | **Custodian thrusters** (the core flying free after the head breaks) | `sheet-custodianthrust-8-v3` | 64 × 64 | a loop of 8/528 (two downward plumes) | centre, under the core | no real boss has a chase glow; `hulk.flame` 8/528 at 60–80 lpx |
| 7 | *Lockdown Foreman* body (midboss; requested earlier) | `sheet-foreman-move-14-v3`, `-attack-48-v3`, `-death-27-v3` | 96 × 96 | the Bulwark's `dumb.heavy` budgets 14/1000, 48/5544, 27/1980 | collision 56 × 64, bottom-centre | `dumb.heavy` |
| 8 | Boss floor vents (optional; the lanes now draw as plain amber/cyan strips) | `sheet-bossvent-warn-22-v3`, `-active-26-v3` | 32 × 128 column, repeated every 96 px along a 300-px lane | warn 22/1386, active 26/1716 | bottom-centre on the floor | `dumb.flame` 54/3960 (warn 22, active 26, end 5) |

| 9 | **Locked-door shutter** (midboss arena, bridge) | `door-shutter-closed-v3`, `door-lamp-locked-v3`, optional `sheet-doorlock-close-8-v3` | 60 × 100 (120 × 200 native, the doors' canvas) | shutter: a still that fills only the doorway (airlock 16,24 36 × 70; bulkhead 17,24 38 × 68 lpx), transparent elsewhere, laid over the open door; lamps: a still with red lock lamps over the cyan jamb and top strip; close: 8/528, played as the door locks | the door's box, mirrored like the doors | the doors' own art; `hulk.ffield` idle 15/990 for a field-style variant |

Until each file exists the server draws a placeholder:
- lasers: amber aim dots, then the existing bolt orbs;
- assemblers: the existing wall-gun body;
- shutters: an amber force-field strip;
- shutdown: the guns' first idle frame with the lamp off;
- thrusters and vents: nothing;
- locked doors: a steel shutter with dark slats and red lamp strips (plain fills).

Opened-up route rooms (stages 8–9) reuse the existing surfaces. Wanted from
the artist for them: wall-free variants of core-tower, cooling-trench,
storage-bank, robot-racks, low-passage, bulkhead-chicane and press-line (≥ 0.95
open air in the 504-lpx band, like broken-span), each room's own scene art for
the modules it borrows (entry: broken-span; reactor: split-deck,
engine-nozzle; assembly: broken-span, split-deck, engine-nozzle; cargo:
broken-span; crew annex: broken-span), approach scene art for `broken-span` and `crane-bay` (they
borrow the catwalks' and cargo's now), and low-plinth variants (floor plinth
≤ 32 lpx) of the open modules so a floor run can reach 784 lpx.

**Texture sources.** 2026-11-15: the spec went to the Gemini Mac app at the
user's request (ChatGPT access declined). Gemini answered items 1–2 only
(laser and assembler sheets, inline images) and stopped before items 3–8 at
its own tool limit. Its stated sizes are one image pixel per logical pixel
(e.g. laser sheets 768 × 96, assembler frames 128 × 96 px), half the native
size the clients slice (1536 × 192; 256 × 192 a frame). Nothing from Gemini
is in the project yet.

USER-CHOSEN 2026-11-15 ("edit directly"): Claude merges onto ChatGPT's current
files. **Lines Claude changed in ChatGPT's files** (each tagged with a
`DERELICT_DESIGN.md stage N` comment) — please keep them when editing:

| File | Where | Change | Why |
|---|---|---|---|
| `native/src/fullrun_derelict.cpp` | after `#include "fullrun_derelict_combat.inc"` | `#include "fullrun_derelict_gates.inc"`, `#include "fullrun_derelict_mid.inc"` | stages 2, 3 |
| same | `scene_art()` | `art_role`: the `mid` room uses the `approach` scene art | stage 3, no missing images |
| same | `get()`, doors | `int last = roles.find("boss")`; previous/following use it instead of the fixed 7/8 | stage 3, the route has a room more |
| same | `reply()` | status `boss_gate_left`; `if(role=="mid")mid_reply(room,out);` before `return out;` | stages 2, 3 |
| same | `step()`, drone feedback | `mid_foreman_hold(room,bot);` after the HP is lowered | stage 3 |
| same | `step()`, trap feedback | `mid_pylon_hold(room, t);` after the HP is lowered | stage 3 |
| same | `step()` | `if(role=="mid")mid_step(room,events,alive,dt);` after `custodian_step` | stage 3 |
| `native/src/fullrun_derelict_combat.inc` | `custodian_feedback()` first line | `if(custodian_gate_admin(room,feedback))return;` | stage 2 |
| same | `custodian_feedback()` | `custodian_gate_hold(room,i);` after the HP is lowered | stage 2 |
| same | `custodian_step()` | `if(custodian_gate_release(room,events))return;` after `b.age+=dt;` | stage 2 |
| same | `seed_mobs()` | `if(role=="mid"){seed_midboss(room,width);return;}` | stage 3 |
| `game/data/world/derelict_run/geometry-pieces.json` | `rooms` | `mid` after `hull` | stage 3 |
| `research/tools/derelict/export_geometry_playtest.py` | `main()` | inserts the same `mid` room, so a re-export keeps it | stage 3 |
| `game/tools/derelict_combat_verify.gd` | boss section | one `admin_skip` tick before the instant stage changes | stage 2 |
| `game/tools/derelict_victory_verify.gd` | before the damage | `host.adapter.admin_skip("gates")` | stage 2 |
| `game/tools/derelict_generation_verify.gd` | scene-art check | the `mid` room looks for the approach's scene images | stage 3 |
| `game/scripts/missions/full_run.gd` | `_maybe_chest` | the Derelict's reward feet and floor probe also for `mid` | stage 3 |
| `native/src/fullrun_derelict.cpp` | includes | `#include "fullrun_derelict_route.inc"` | stage 4 |
| `native/src/fullrun_derelict_combat.inc` | `mob_hp` | 1620, 2880, 2340, 2160, 8640, 3240 (×1.8) | stage 4 |
| same | `seed_mobs()` per-piece loop | `route_extra_mobs(...)` after the piece's original robots | stage 4 |
| `game/scripts/missions/full_run.gd` | `_drop_for` | a second drop roll in the Derelict's `salvage` room | stage 4 |
| `game/scripts/world/mission_drops.gd` | `FAMILIES` | `derelict_run` → `derelict` (was `etl`) | stage 1 |
| `game/scripts/world/world_missions.gd` | `MISSIONS.derelict_run` | elite `true` | stage 1 |
| `native/src/fullrun_derelict.cpp` | includes | `#include "fullrun_derelict_boss.inc"` | stage 7 |
| same | `struct Custodian` | `hp`/`maxhp` 88,000 / 44,000 / 18,000 / 18,000 (was 150 k / 90 k / 45 k / 45 k) | stage 7, "way less health" |
| same | `scene_art()` | `art_role` through `scene_art_role(...)`: a piece without its own room's image borrows the module's | stage 8 |
| same | `step()` | `boss_probe_on = command.probe` (tests only); `production_feedback(...)` in the feedback loop; `production_step(...)` after `mobs_step` | stages 7, 4b |
| same | `reply()` | `if(role=="boss")boss_reply(room,out);` and the probe, before `return out;` | stage 7 |
| `native/src/fullrun_derelict_combat.inc` | `seed_mobs()` | boss: `boss_seed_decks`, `boss_seed_turrets`; `preboss_spread_mobs` replaces `triple_preboss`; `production_seed`, `preboss_turrets`; `enemy_density_multiplier` measured | stages 7, 8, 4b |
| same | `defenses_step()` bossfloor | `chosen=boss_lane_chosen(room,lane)` (two lanes, every fourth; was 2/4 adjacent) | stage 7, fairness |
| same | `effects_step()` | frame clamped at 0 (staggered starts) | stage 7 |
| same | `seed_custodian()` | metadata `base_total_hp` 168,000, `base_core_hp` 88,000 | stage 7 |
| same | `finish_custodian()` | `boss_turrets_shutdown(room,events);` (lasers end, blasts, battery powers down) | stage 7 |
| same | `custodian_feedback()` | `boss_chase_damage(room,feedback);`; meltdown at `CUSTODIAN_MELTDOWN` (.5, was .3) | stage 7 |
| same | `custodian_step()` | death branch `boss_shutdown_step`; activation scale `custodian_party_scale` (+75 % to 8, was +30 % to 6); the reactor slide → `boss_chase_step`; V7's attack block → `boss_patterns_step` (the old block is kept in the session notes); `boss_decks_step` replaces the platform loop; `boss_chase_pose` before each part moves; broken arms harmless in stages 3–4 (`boss_arm_debris`); only a live head fires (`stage==2`), its fan 230 lpx/s (was 310) | stage 7 |
| `native/src/fullrun_derelict_gates.inc` (Claude's) | reactor hold, release | the meltdown line from `CUSTODIAN_MELTDOWN` | stage 7 |
| `native/src/fullrun_derelict_wall.inc` | constants | `WALL_NORMAL_SPEED` 230, `WALL_SEEK_SPEED` 231 (were 480 / 400) | stage 8, measured batteries |
| same | `wall_turret_step()` | first line `boss_gun_step(...)` (the bridge's EGY law); `count=1` burst a cycle (was 3 bursts / 2 seekers) | stages 7, 8 |
| `game/data/world/derelict_run/geometry-pieces.json` | `rooms` approach | families broken-span / crane-bay / control-gallery, fillers broken-span | stage 8 |
| `research/tools/derelict/export_geometry_playtest.py` | `main()` | the same approach override | stage 8 |
| `game/tools/derelict_combat_verify.gd` | boss section | stage-7 health: 88,000 core; meltdown damage 50,000 → 38,000 left | stage 7 |
| `game/tools/derelict_wall_verify.gd` | counts, speeds | boss ≥ 22 guns, approach ≥ 19; faster than EGY = > 167.8; 14–20 robots per 1000 lpx (was exactly triple); seed 0 52–74 (was 45); 231 / 230 lpx/s bullets (were 400 / 480) | stages 7, 8 |
| `game/tools/derelict_generation_verify.gd` | scene-art check | borrowed module art counts | stage 8 |
| `native/src/fullrun_derelict.cpp` | module loop | `skip_ledge(...)` / `ledge_under_art(...)` for ledges; `hover_copies_shelf(...)` skips a hover that copies an attached shelf | platform fix |
| `research/tools/derelict/platform_layout.py` | `plan()` | `elif floating:` (an attached shelf is not also a hover) | platform fix |
| `native/src/fullrun_derelict_combat.inc` | `boss_box()` | core `{x-80,f-256,160,152}` (was 160 tall), head `{x-33,f-326,66,72}` (was 104 wide) | hitbox fit |
| same | `seed_custodian()` | core and head art keys `-fit-v3` (their art cropped to its pixels) | hitbox fit |
| same | `custodian_step()` rig | the head's `-52` offsets → `-33` (its new half width) | hitbox fit |
| `game/assets/derelict/scene-v3/pieces/` | new | `custodian-core-fit-v3.png`, `custodian-head-fit-v3.png` (crops of ChatGPT's art; if the art is rebuilt, rebuild these crops) | hitbox fit |
| `native/src/fullrun_derelict.cpp` | includes, `get()`, `step()`, `reply()` | `#include "fullrun_derelict_doors.inc"`; `door_locks_seed(room)` after `seed_mobs`; `door_locks_step(...)` after `defenses_step`; `door_locks_reply(...)` | door locks |
| same | includes, `get()`, `step()` | `#include "fullrun_derelict_decor.inc"`; `decor_seed(room)` after the door locks; `decor_step(...)` after them | wall decor |
| `native/src/fullrun_derelict_combat.inc` | `animate_mob()`, `mobs_step()`, `spawn_mob()`, `defenses_step()` | attack playback `attack_play_ms`; windup `mob_windup`, recovery and cooldown from it; `terraintype` from `mob_solid` (was 1 for all); trap gun period `trap_period` | stage 10 |
| `native/src/fullrun_derelict_wall.inc` | `wall_turret_step()` | cycle `WALL_CYCLE` 3.0 + slot (was 5.8) | stage 10 |
| `game/tools/derelict_wall_verify.gd` | solidity checks | only Bulwark-class robots solid; the physical-wall tests use a Bulwark | stage 10 |
| `native/src/fullrun_derelict_combat.inc` | `mob_hp`, `seed_defenses()`, `deploy_mine()`, `bolt()`, `mobs_step()`, `seed_custodian()` | 60 % health; `bolt()` scales every shot to 75 % speed with ×1.33 life; the Bulwark's recovery fans each 0.5 s | stage 11 |
| `native/src/fullrun_derelict.cpp` | `struct Custodian`, `struct Mine` | 60 % health | stage 11 |
| `native/src/fullrun_derelict_wall.inc` | `seed_wall_turrets()` | `t.hp=1440` (was 2400) | stage 11 |
| `game/tools/derelict_{combat,gates,mid,production,wall}_verify.gd`, `research/tools/wire/derelict_mid_wire_check.py` | numbers | the stage-11 health, gates and speeds | stage 11 |
| `native/src/fullrun_derelict_mid.inc` (Claude's) | `mid_foreman_hold()`, `mid_step()` | the exposed Foreman's draining floor | midboss fix |
| `game/data/world/derelict_run/geometry-pieces.json` | `rooms` entry, cargo, reactor, assembly, salvage | open families (stage 9 table) | stage 9 |
| `research/tools/derelict/export_geometry_playtest.py` | `main()` | the same `OPEN` override | stage 9 |

## 6. Ships where

| Stage | Server files | Mac | Windows | Web |
|---|---|---|---|---|
| 1 | `retail_game.gd`, `mission_score.gd`, `mission_drops.gd`, `mission_chests.gd` | nothing new | nothing new | nothing new |
| 2 | native lib (`fullrun_derelict.cpp`, `_combat.inc`, new `_gates.inc`) | nothing new | nothing new | nothing new |
| 3 | native lib (new `_mid.inc`), `geometry-pieces.json`, `full_run.gd` | nothing new (existing art only) | no draw path (G12) | no draw path |
| 4a | native lib (new `_route.inc`, `mob_hp`), `full_run.gd` | nothing new | no draw path | no draw path |
| 4b | native lib (`_route.inc`), placeholder art | nothing new until the art lands; then the add-on pack (`build_derelict_surfaces.py`) | no draw path | no draw path |
| 7 | native lib (new `_boss.inc`, `_combat.inc`, `_wall.inc`, `fullrun_derelict.cpp`) | nothing new (placeholder and existing art); laser/shutdown/thruster sheets via the add-on pack when they exist | no draw path | no draw path |
| 8 | native lib (`_route.inc`, `_wall.inc`), `geometry-pieces.json` | nothing new (existing art only) | no draw path | no draw path |
| platform fix, 9 | native lib (`fullrun_derelict.cpp`, `_route.inc`), `geometry-pieces.json` | nothing new | no draw path | nothing new |
| ChatGPT's V8 trap art | native lib (`_trap_art.inc`), `game/assets/derelict/scene-v3/pieces/sheet-trap*` | module (`retail_menu.cpp` `sheet-trap` sizing) **and** the rebuilt add-on pack (163 files) | no draw path | `inject.js` `sheet-trap` sizing; the pack the server serves (deploy.sh builds it) |

**Deploy note (2026-11-15).** ChatGPT's V8 trap art turns the traps' plain
warning/active strips into sprite sheets. A client without the new pack
draws nothing for them: trap mounts and telegraphs vanish while the damage
stays. `BARSTEAK_DERELICT_TRAP_ART=0` in the server's environment keeps the
plain strips (every client sees them) until the Mac and web clients carry the
new pack; unset or 1 sends the sprites. Windows has no Derelict draw path at
all (unchanged). Verified on the final library: 15 suites pass, boot clean
(portal off and on), `derelict_portal_wire_check --part all` PASS,
`derelict_mid_wire_check` PASS.

Stages 2–4a change the native library: the server's own build (the deploy's
native step) must compile the current `native/src/fullrun_derelict*` files;
the macOS debug library in `game/bin` is only this Mac's.
| 5 | native lib, catalog | art pack | — | — |
