# Callout tracker — who gets "gave an impressive performance", and why

When a mission's boss dies, the server tells everyone online:

    The Elite Strands has been defeated!  Bob of Clan gave an impressive performance!

That is the **callout**. Nobody knows the rule. Most damage? Most boss damage?
Kills? Does the pre-boss count? Does taking damage count against you?
`research/tools/sbpe/callout_tracker.py` is an SBPE plugin that records everything
the client can see about every player in the mission. You play missions with it
on, the data comes back here, and `callout_analyze.py` tests every candidate rule
against it.

The plugin is **read-only**: it never writes game memory, never sends anything,
and draws only one status line (top right).

## Turning it on

It is installed and on, as
`C:/Users/godma/Desktop/sbpe-windows-1.7.0/plugins/callout_tracker.py` (version
1.2.0). To switch it off, rename it to `_callout_tracker.py`: SBPE skips any
plugin whose name starts with `_`. SBPE live-loads a changed plugin within a
second, even mid-game. A reload in the middle of a mission starts that mission's
record again from the current room.

The top-right corner reads:
- in Eschaton: `callout tracker: idle`;
- in a mission: `callout tracker: Elite Strands  room 2 BOSS  4 players  1234 events`;
- once the callout is confirmed: the same, followed by `callout: NAME (kept)`.

Optional live table of everyone's damage, damage taken and deaths: add this
under `[plugin_keybinds]` in `config.ini`

    callout_tracker show_table toggle yes no = F8

or set `show_table = yes` under `[plugin_callout_tracker]`.

## What to do in game

- Play missions **in groups**. A solo run always calls out the soloer and
  teaches nothing (the analysis skips it).
- **Stay with the group, especially into the boss room.** You only see players
  who are in your room (see *Limits*).
- **Be in the boss room when the boss dies.** USER-STATED 2026-10-12: a
  mission is kept only if its callout came while you were in its boss room.
  Every other mission is useless and is never written to disk. Its events wait
  in memory and are dropped when it ends.
- "Its" callout means the zone matches, it arrives while you are in the boss
  room, and either it names a player of this mission or it lands within 20 s of
  this mission completing (the score screen, the mission-complete charStat, or
  your Callouts charStat). That last condition filters out another group
  finishing the same zone while you are still fighting.
- After you leave a mission you have 45 s to go back in (rejoin) before it is
  closed.
- Many missions are better than careful ones. 20+ completed group missions
  across a few zones should separate the candidate rules.

## What to send back

Send the whole `C:/Users/godma/Desktop/sbpe-windows-1.7.0/callout_logs/` folder
(zip it). The important files:

| file | what |
|---|---|
| `callout_dataset_v3.csv` | one row per player per kept mission; the main table |
| `<id>_<zone>.summary.json` | everything per mission: per player, per room, the biggest targets with everyone's damage on them, kill credit, your charStats, the announcement |
| `<id>_<zone>.summary.txt` | the same as a readable table |
| `<id>_<zone>.jsonl.gz` | every event (each hit, kill, death, hp change, room change...) for re-analysis |
| `announcements.tsv` | every "has been defeated" line seen at any time, in a mission or not |

A summary marked `"partial": true` is from a kept mission whose files were never
closed (for example, the game was quit after the callout). Once a mission is kept
it is rewritten every 30 s, so little is lost.

`superseded/` holds the first test run's files as version 1.0 wrote them, and
the v1 and v2 CSVs. `callout_dataset_v3.csv` was rebuilt from the kept summaries,
which hold everything the CSV does.
The two missions that met the boss-room rule (Elite Frozen Blight, Elite Fungus
Cave) were recomputed from their raw logs into 1.1 summaries. The rest were
deleted.

## Where each number comes from

**DECOMPILED** = read off `mvmmoclient.exe.c` (`~/Desktop/New folder (2)/`).
**MEASURED** = seen in the user's own logs.

- **Every client reports its own hits** (DECOMPILED, `WorldObject::doDamage`).
  It builds a `GeneralUpdate_Damage`:

  | field | meaning |
  |---|---|
  | `ownerid` | the **target's** world |
  | `objid` | the target |
  | `val` | damage after armour; 0 on an invulnerable target |
  | `iscrit`, `armormitigated` | crit, and whether armour reduced the hit |
  | `x`, `y` | the hit's offset from the target |

  The other clients receive it in **the attacker's** `ForeignSubWorld.generalUpdates`
  queue, and `ForeignSubWorld::handleDamage` passes that sub-world's `worldId`
  on as the attacker. So:
  - an update in player P's queue whose `ownerid` is the server's world means P hit an enemy;
  - one whose `ownerid` is P's own world, on P's character, means P was hit.

  This is how the plugin attributes damage per player. The dps plugin cannot do
  that: it only sees the floating numbers, which say "mine" or "an ally's"
  (`NT_ALLY_*`) but not which ally.
- **Your own hits never come back to you.** They are read from the damage numbers
  your client draws (DECOMPILED: `HitNumberGraphic` `nt` 2/4/6 =
  attack/crit/armour-reduced). Each number's `x, y` is the target's bottom
  centre in client px plus the hit offset (`WorldView::handleDamage`), which is
  how each hit is matched to the server object under it. `nt` 0 is damage you
  took. So "your damage" is the same quantity the allies' reports carry.
- **Your character's own score counters** (DECOMPILED: `PlayerCharacter.charStats`,
  `CharStats::statName`):

  | id | stat | id | stat |
  |---|---|---|---|
  | 1 | Chests Opened | 11 | Damage Done |
  | 2 | Home | 12 | Ally MK Up |
  | 3 | Hits Taken | 13 | Boosts Collected |
  | 4 | Damage Taken | 14 | Death |
  | 5 | Ally Lost | 15 | Health Collected |
  | 6 | Projectiles Blocked | 16 | Ammo Collected |
  | 7 | Midboss Kills | 17 | Main Attacks |
  | 8 | **Callouts** | 18 | Secondary Attacks |
  | 9 | Secrets | 19 | Special Attacks |
  | 10 | Kills | 20 | Ally New Missions |

  `0x100|ZoneType` counts missions completed per zone. The client counts
  3, 4, 14 and 17–19 itself. The server sends the rest as `STAT_CHARSTAT` boosts
  (`PlayerCharacter::applyStatBoost`, case `0x3b`), **including Callouts**, so
  the plugin knows exactly when *you* got one. The achievements
  `ACHIEVEMENT_10_CALLOUTS` / `_100_CALLOUTS` read the same counter. These are
  lifetime counters, so the plugin records their change over the mission. They
  are recorded for you only; nobody else's are visible.
- **The announcement** is a `CHAT_ANNOUNCE` chat line (MEASURED: 4,000+ of them
  in this SBPE's `chat.log`). Exact form:
  `The <zone> has been defeated!  <name>[ of <faction>] gave an impressive performance!`.
  The zone names are the client's own `zoneNames` table (Elite Fire Forest,
  Star Cathedral, …). INFERRED from the portal-open lines, which use the same
  name: a player with no name is announced as `A New Spark`. The plugin gives
  that callout to the one nameless player in the room, if there is exactly one.
  Twice in that log the line had no performer at all; the plugin keeps those.
  The line is global, so it is matched to the mission by zone and time, and to a
  player by display name or `NAME of FACTION`.
- **Kills are reported by the killer's client** (MEASURED 2026-10-12, Elite
  Frozen Blight). The report is a `GeneralUpdate_Destroy` with `ownerid` = the
  server's world and reason `hitpoints`, in the killer's queue. That run had 97
  of them, from 5 allies; the server sent the destroy itself for almost nothing,
  and bosses die by an `internal` destroy. So `kills` is exact for allies. Your
  own kill reports go out and never come back, so your `kills` is your Kills
  charStat, which is the server's count.
  - `kills_top` (top damager on a killed target) and `kills_assist` (damaged a
    killed target) can only see kills reported by **other** players. You always
    look low on them, so the analysis leaves them out. The same goes for
    `creates` and `pickups`.
  - Same run: when kingdavismuf's client reported the midboss (`ice.crossbeast`)
    kill, **your** Midboss Kills charStat went up too, 0.14 s later. Midboss
    credit is shared.
- **The boss** is INFERRED as the boss room's most-damaged target
  (`dmg_boss_target`). Many bosses report no real HP to the client, so their
  `maxhp` is not a guide.
- Boss rooms are the rooms whose music ends `_boss`. Their zone string is empty
  (COMMUNITY, `more_misc.py`). Rooms before the first boss room are pre-boss.
  Rooms after it are **post-boss**: the Elite Fungus Cave run had one, back in
  `cave`. Version 1.0 wrongly counted those as pre-boss.

## Per player, per room

| column | meaning |
|---|---|
| `dmg`, `hits`, `crits`, `armor`, `zero` | damage dealt to server objects |
| `taken`, `taken_n` | damage and hits taken, from their own reports |
| `lethal` | hits of 100,000 or more: instant-kill hazards, kept out of `taken` (MEASURED: 999,995 and 1,000,000 in SC) |
| `own_taken` | damage on their pets/turrets |
| `hp_lost`, `hp_gain` | polled HP drops and rises (rises are heals and pickups) |
| `deaths`, `respawns` | shell ⇄ spark |
| `present_s`, `alive_s`, `spark_s` | time in your room |
| `kills` | exact: the killer's own reports; yours from your Kills charStat |
| `kills_top`, `kills_assist` | inferred, and blind to your kills (above) |
| `dmg_top_target` | damage on the room's most-damaged target |
| `creates` | objects they spawned: an attack-count proxy, by vid in the raw stream |
| `client_destroys`, `pickups`, `blocked` | server objects their client ended |

Each is summed over the whole mission (`total`), the boss room (`boss`), the
rooms before it (`preboss`) and the rooms after it (`postboss`).

Since 1.2 each player also carries:
- `by_fx`: their damage split by the hit's `damagefxvid`, the effect the hit
  plays, which says which weapon, pet or drone dealt it. The raw stream has it on
  every hit as an id (`f`), with one `fx` line per effect name.
- `creates_top`: what their client spawned, by kind.

These exist to test whether the server leaves pet or drone damage out of its own
tally (see *Findings*). Your own hits carry no effect: your damage numbers don't
keep it.

Every room also carries a **coverage** check: the ally reports captured against
the ally damage numbers your client drew (the same numbers the dps plugin
counts). MEASURED in the first live run: every room captured **at least** as
many reports as numbers were drawn. The surplus is the killing blow: it lands
the same moment the enemy dies, and no number is drawn for an enemy that is
already gone. 59 of room 2's 82 extra reports were in the same frame as a kill
report. **No reports are being missed.**

## Limits

- **Only your room is visible.** A player on another floor is invisible until
  they are in your room again. Their damage there is not seen. Each room records
  who was present and for how long. If friends run the plugin too, their files
  fill each other's gaps; send all of them.
- Ally damage is **what their client reported**; the server's own tally may
  differ (overkill, validation). Your damage comes from your damage numbers,
  which is the same quantity. MEASURED 2026-10-12: your Damage Done charStat
  did **not** move during either mission (Kills moved by 250 and 311). The
  server doesn't send it live, so `cs_damage_done` stays 0 and is not a check.
- If your game setting *hide ally hit damage* is on, the coverage check reads 0
  for ally numbers. Recording is unaffected.
- If SBPE's noise plugin has `hide_healthbars = yes`, it overwrites ally HP every
  frame, so `hp_lost`/`hp_gain` are meaningless. The report-based `taken` is
  unaffected. It is `no` in the current config.
- The plugin reads in `beforeUpdate`, after every other plugin's
  `afterUpdate`/`onPresent` hide-and-restore, and only when SBPE's
  `afterUpdate` has run since, so its pointers are fresh.

## How it was tested

`research/tools/sbpe/harness/callout_tracker_test.py` runs under **SBPE's own
pypy**, which is 32-bit Python 3.6, the same interpreter and pointer width as the
live client:

    cd research/tools/sbpe/harness
    SBPE_DIR=C:/Users/godma/Desktop/sbpe-windows-1.7.0 \
      C:/Users/godma/Desktop/sbpe-windows-1.7.0/pypy/pypy3.exe callout_tracker_test.py ../callout_tracker.py

**81/81 checks** against fake missions with exact ground truth:

- four players, a pre-boss floor, the boss room and a post-boss room;
- reports held in a queue for several frames, counted once;
- a player whose reports arrive before her character does;
- a zero-damage hit, a death and respawn, a pickup, an instant-kill hazard;
- damage split by hit effect, and a sub-world that never showed a player (left out);
- kills reported by the killer's client; your kills from your charStat; a boss
  that dies by an `internal` destroy;
- the keep rule:
  - a mission never in a boss room is dropped and writes nothing;
  - another group's announcement in the boss room doesn't keep a mission;
  - the announcement that comes with the score screen does, and the file then
    holds every event from before the keep;
- decoy announcements: another zone, and a portal line;
- the score screen's labels;
- re-entering inside the grace period;
- the main menu;
- an ally of an unexpected class;
- 50 forced faults, which it contains and then stops cleanly;
- a load room: 600 server objects, 4 allies, about 100 queued updates and 3 of
  your hits per frame. Median **~1 ms per frame** on the game thread; a summary
  build is ~2.5 ms. All file writing happens on a background thread.

The harness could not prove that live allies' reports arrive in their queues.
The first live run (2026-10-12) did: see *coverage* above.

## Analysis

    python3 research/tools/sbpe/callout_analyze.py path/to/callout_logs

It covers every kept mission whose announcement names a player. It answers two
questions:

1. **Is it "the player with the most X"?** Each metric ranks the players. The
   output shows how often the announced player came first; a tie for first
   among k players counts 1/k. A deterministic rule would come first nearly
   every time.
2. **Is it a lottery?** For each model the output gives the likelihood of the
   picks that happened, as a ratio against uniform random. The models are:
   - uniform random;
   - "always the most X", with a 1% allowance for a miss;
   - "chance proportional to X";
   - "proportional to X squared".

Metrics:
- damage: total, boss room, boss target, pre-boss, post-boss, and **the last
  15/30/60/120/240 s before the callout** (read off the raw stream);
- hits and crits;
- kills: total, boss room, pre-boss;
- least damage/hits/HP taken; fewest deaths;
- damage minus taken; damage per second alive; boss DPS;
- time present; HP; level.

Summaries made by version 1.0 are skipped. `--csv` writes the per-mission ranks.

## Findings so far (2026-10-12, 4 missions)

| mission | players | callout | their share of damage | damage rank | boss-target rank |
|---|---|---|---|---|---|
| Elite Frozen Blight | 6 | neegy (you) | 90.1% | #1 | #1 |
| Elite Fungus Cave | 2 | neegy (you) | 99.8% | #1 | #1 |
| Star Cathedral | 37 | IceSpice | 12.7% | **#3** | #2 |
| Star Cathedral | 35 | DERPFISH | 17.4% | **#2** | #2 |

- **It is not "most damage".** In both Star Cathedral runs the top damage dealer
  (heytu, then WTAT) did not get it. The same goes for boss-head damage, hits,
  crits, and least damage taken. Time windows don't fix it either: IceSpice
  tops the last 240 s before the death, DERPFISH the last 15 s, and no window
  puts both first. No single metric puts the callout first in all four
  missions.
- **Damage clearly matters.** Both SC callouts went to a top-3 damage dealer out
  of 30+ players. Uniform random would do that well under 1% of the time.
- **Best fit so far: a lottery weighted by damage.** Chance proportional to
  damage squared fits best (about 900× uniform); proportional to damage is
  300–350×, depending on which damage (total, boss room or boss target). Every "always the top X" model scores about 0.001× uniform, because each
  misses both SC picks. Four missions is far too few to settle the weighting.
- **One alternative stays open: the server's tally may differ from the reports.**
  Run 1's top two damage dealers were both Fabricators (heytu, NinjaBoy279), and
  their hits were small and many: averages of 26–28 damage per hit, against
  IceSpice's 64. If the server leaves pet or drone damage out, IceSpice becomes
  the top. That does **not** explain run 2, though: WTAT, a Wildfire like
  DERPFISH, out-damaged him by 2.5%. Version 1.2's per-effect split (`by_fx`)
  will settle whether pet damage is the difference.
- Players noticed too. Right after run 2 someone in chat called DERPFISH's
  callout "shitty".
- **SC notes.** SC's first room (`sc`, floor 0) is a waiting hall with no
  combat. The generators are fought on other floors, out of sight from the hall
  ("Generator #N Offline" in zone chat). SC kills are server-side: summons die
  `internal` and hoppers by the server. The only ally kill reports there are
  shield blocks (reason 3). Several SC instances finish within minutes of each
  other: one run had 4 candidate announcements, and the boss-room rule picked
  the right one.

What decides it: more contested missions, both SC and normal group runs where
several players reach the boss room. With 20 or more, the lottery table will
separate damage-proportional from damage-squared from "top, if pets are left
out".
