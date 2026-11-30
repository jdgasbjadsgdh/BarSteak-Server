# Star Cathedral key depository and the Cathedral's opening

Built 2026-11-06 from three KEY-recorder sessions (`~/Downloads/SBPE-Mac-Windows-Parity/key_captures/`)
and the Mac client's symbols (`mvmmoclient`). Code: `game/scripts/key_depository.gd`,
`key_deposit_pillar.gd`, `sc_opening.gd`, `Room._spawn_key_pillars` / `_open_star_cathedral`,
`EschatonDecor.set_object_vid`, `MissionPortal.always_open` / `arrival_state` / `native_art`.
Test: `godot --headless --path game res://tools/key_depository_verify.tscn -- --no-title` (46 checks).

USER-STATED (2026-11-06): "In the single player, have the sc opening event start when the
player loads in, and make sc stay open forever. When sc is open, notice that all key pillars
are glowing green and they can't be interacted with."

## The captures

| session | what it holds |
|---|---|
| `20261106-133548` | Eschaton, the user standing on the pillars with no keys: layout and counts only (Graveyard 141/250, Mysterious 29/250, six full) |
| `20261106-160034` | Other players filling the Mysterious pillar 231 -> 250, the opening, three portals filling 40/40 and replacing each other |
| `20261106-162041` | The Cathedral open, its last portal expiring, the depository closing, the pillars reopening |

Export with `research/tools/sbpe_mac_elite/export_capture.py <session> --output <dir>`.
In both later sessions the recording account held no keys (`AccountProgress.keys` absent):
every deposit seen was another player's.

## The pillars (MEASURED)

Eight objects in Eschaton's world 1, `interactdescription {type 9 (INTERACTTYPE_DEPOSIT),
numused, totaluses 250}`, `interactreaction {keyuse: ZoneType}`, each a 20 x 48 box standing on
an invisible 20 x 16 one-way ledge (terraintype 2):

| object | keyuse | key |
|---|---|---|
| 132 | 2 | Fungus Cave |
| 134 | 7 | Vanquished |
| 136 | 3 | Underground Base |
| 138 | 5 | Strands |
| 140 | 6 | Temple of the Lost |
| 142 | 4 | Graveyard |
| 144 | 15 | Unknown |
| 146 | 16 | Mysterious |

Zone names are the client's `enumNames::zoneNames` (DECOMPILED, 0x1001e39b0). Art: `lobby.keydrop`
open, `lobby.keydropdone` (the green glow) full or while the Cathedral is open.

## Depositing (DECOMPILED + MEASURED)

- `DepositInteractElement::create` (0x1000a8860) builds the tooltip: title **DEPOSIT**;
  "Enter *zone* keys to open the Star Cathedral"; spacer; "Keys: *numused* / *totaluses*";
  spacer; then **Complete** in green when full, else with keys "*n* *zone* keys available." in
  green, spacer, the INTERACT keypress label "Enter a *zone* key"; else "You do not have any
  *zone* keys" in red.
- `PlayerCharacter::hitInteract` sends nothing with no key of that zone; `doReaction` takes one
  key per press (never below 0). Held keys come from `AccountProgress.keys` (`Keys{zone, count}`),
  clamped to 0..20 per zone in the `PlayerCharacter` constructor.
- Each key: the server sends `numused + 1`, the pillar's animid 1 (`lobby.keydrop` state 1,
  264 ms) and a `lobby.firework` from the pillar top (8 x 8, lifetime 1000, vel ~(+-9000,
  -39000) yaccel 55), which bursts into a `lobby.fireworkx` (32 x 32, 500 ms). The firework is
  not built yet.

## The opening (MEASURED, session 160034, t = the eighth pillar's 250th key)

| t | server |
|---|---|
| 0 | every pillar `numused 0`, `interact 0`, vid `lobby.keydropdone`; depository (object 130) vid `lobby.depositorydone`, animprops `{animid 0, time 9000}`; `screenshake {magnitude 8}` |
| 8.99 s | `screenshake {magnitude 0}`; `lobby.scportal` created at (1208, 358) 64 x 100 (Eschaton map (1400, 1830)), interact 1, `{animid 2, time 726}`, gate "Star Cathedral", mk 5, 0/40 |
| per entry | numused + 1, `{animid 3, time 1386}` |
| 40/40 | portal destroyed (reason 1); a new one at the same spot 5.06 s later (603 -> 604 -> 605) |

Clip states (`tools/clip_info.tscn --art-set=lobby`): `lobby.depositorydone` 0 = 9000 ms
opening, 1 = rest; `lobby.depository` 0 = rest, 1 = 4950 ms closing; `lobby.scportal` 0 = idle,
2 = the 726 ms sky beam, 3 = 1386 ms entry.

## The announcements (2026-11-10)

USER-REPORTED 2026-11-10: a server-wide line when the Cathedral opens, the firing-sequence
countdown every minute to everyone in the run, and a line per generator.

| line | chattype | to | when | evidence |
|---|---|---|---|---|
| `A portal to the Star Cathedral has opened!` | 4 (`CHAT_IANNOUNCE`), no username | everyone online | the portal's arrival, `OPENING_MS` after the eighth full pillar (INFERRED) | MEASURED: 4 live openings in `sc_boss_recorder` chat records (`~/Desktop/untitled folder/scboss_*.jsonl`), received inside another Cathedral's boss room; SBPE `more_misc` matches the same type-4 text |
| `Generator #<n> Offline: Firing Sequence Delayed 2 Minutes` | 5 (`CHAT_ZONEANNOUNCE`, INFERRED) | everyone in that run | each generator destroyed; `n` = generators down so far (INFERRED) | MEASURED for #4 (live chat, still `scboss_20260922_193504_stills/001_*.jpg`) |
| `Firing Sequence Cancelled` | 5 (INFERRED) | everyone in that run | right after the fourth generator's line | MEASURED (same still) |
| `Firing Sequence Completes in <N> Minutes` | 5 (INFERRED) | everyone in that run | each whole minute since the run began; N = ceil(remaining / 60) | REFERENCE only (yosukira `sc_run/session.py`); not seen live |

Types 3 and 5 draw in the same orange live, so the colour does not settle the type. The
run's lines come from the SC kernel (`fullrun_sc.cpp`, run-wide timer: 24 min + 2 per
generator) through `FullRun.announcement_sink` -> `retail_game._run_announcement`
(`FullRun.live_announcement` rewrites the kernel's "Gen<N> Offline"). Not known: whether the
opening line comes at the eighth key or with the portal; anything at 0 minutes (nothing
happens here); a line when the run begins. Test: `research/tools/wire/sc_announce_wire_check.py`.

## The closing (MEASURED, session 162041)

Last portal destroyed (t 47.4 s) -> depository vid `lobby.depository` `{animid 1, time 4950}`
(t 52.04) -> every pillar `interact 1`, vid `lobby.keydrop` (t 57.11). Counts stay as the
opening left them (0, plus keys that arrived after it).

## The portal's place and size (MEASURED, replaces the by-eye one)

The live portal is a 64 x 100 box with feet (1432, 1930). The old placement was (1432, 1905),
55 x 80, by eye. Rendering the client's own draw snapshot (`render_draws.py` over the
session's draws) shows the window filling the 64 x 100 box. The client draws `lobby.scportal`
at its authored size from the feet; `PortalVisuals.apply` had been shrinking it to the base
portals' size. `MissionPortal.native_art` now skips that for the SC portal only.

## Single player

- `KeyDepository.always_open = true`: the Cathedral is open forever. The pillars draw
  `lobby.keydropdone` and cannot be used (no target, no tooltip). The portal draws open
  `lobby.scportal`, and `set_open(false)` cannot shut it.
- `ScOpening` plays once per game, on the first Eschaton the player enters: 9 s of
  `lobby.depositorydone` state 0 under shake 8, then shake 0, the depository at rest, and the
  portal arriving with its beam. Later visits find it open. Headless runs skip it unless
  `ScOpening.force`; `eschaton_shot` photographs it at rest.
- With `always_open = false` (the live game's rules, exercised by the test) deposits work as
  above. The eighth full pillar opens the Cathedral for 20 minutes (USER-STATED) and empties the
  pillars, and it shuts again when the time runs out.
- `/keys` lists held keys and the pillars. `/keys <zone|all> <0-20>` sets held keys.
  `PlayerStats.keys` is saved with the character, `depository` and `sc_open_until` with the
  device's save.

## Multiplayer: the server's Eschaton (2026-11-06)

USER-STATED: "eschaton should always exist"; in a game the depository follows the
live game's rules, and the server owns Eschaton's state and checks every deposit
while each player draws Eschaton themselves.

- `EschatonState` (`game/scripts/world/eschaton_state.gd`) is the one authority, in
  three places: offline it is this game (the device save, single player's
  always-open rule); on the hidden server it is the real copy, saved in
  `user://server_eschaton.json` (not by a test's server: `--no-world-save`); a player
  in a game holds a mirror of it. `KeyDepository` reads whichever applies.
- A deposit in a game spends the player's own key at once and asks the server
  (`Net._c2s_deposit`). The server takes it only from a player whose room is
  Eschaton, into a real pillar that is not full while the Cathedral is shut;
  otherwise the key comes back (`_s2c_deposit_refused`). Reach is the player's
  own game's check: the server never opens presence packets.
- Every change goes to every player (`_s2c_eschaton`: counts, seconds left open, ms
  since the opening began -- relative, so clocks need not agree), and so does the
  whole state on joining. The room reacts the same way offline and online
  (`Room.on_eschaton_event`): a deposit plays the pillar's `lobby.keydrop` state 1
  (264 ms); the eighth full pillar plays the opening for whoever is in Eschaton, and
  the portal arrives at its end; the server shuts the Cathedral after 20 minutes
  (`--sc-open-seconds=` for tools), removing the portal and closing the depository
  (`lobby.depository` state 1). A parked Eschaton catches up when the player is back
  (`Room._sync_cathedral`).
- Not built: the 5.06 s gap before a full portal's replacement (on the original-client
  server the next player in opens the new instance at once), and the pillars waiting out
  the depository's 4950 ms closing before they reopen.
- The original-client server's Star Cathedral portal (2026-11-10, USER-REQUESTED "for sc
  portals, they should stay open until they fill or sc closes"): no 4-minute timer and no
  10-player crowd rule. It takes 40 entries (MEASURED, as above), then shuts and the next
  player opens a new instance. It also shuts when the Cathedral closes (20 minutes or
  `/closesc`) or its boss falls. `native/src/portal_rules.cpp`; test
  `research/tools/wire/sc_portal_open_wire_check.py`.
- Network protocol 18. `game/tools/eschaton_net_verify.tscn` (31 checks, ENet and
  `-- --websocket`): real owner, guest and hidden server.

## Keys: what they are and where they drop

(On the multiplayer server boss chests hold no keys since 2026-11-10: see "Keys for a boss
kill" below. This section is the live game and the Godot game.)

USER-STATED (2026-11-06): "keys drops from chests just like any other item";
"elite missions drop 5-10 keys, regular missions drop 1-5"; "All the keys come
from the boss chests, keys don't come from regular chests"; and the table below.

- **What a key is (DECOMPILED).** A `StatBoost{stat 44 STAT_KEY, val, subtype ZoneType}`.
  `PlayerCharacter::applyBoost` rejects a bad subtype ("Invalid key subttype: "), adds
  nothing at 20 held, else adds up to 20. `PlayerBoostGraphic` shows "+1 *zone* Key"
  or "*zone* KEYS MAXED". The HUD has a KEYS slot (`KeysSlotSprite`, `ui.keysicon`) and
  a KEYS tooltip ("You do not have any keys.  Complete missions to earn some!"), not
  built.
- **The item types (MEASURED).** The catalogue names 145 Temple of the Lost Key, 205
  Unknown Key and 206 Mysterious Key (stat 44 +1, sound `loot.key`, art `loot-labkey`,
  `loot-unknownkey`, `loot-mysteriouskey`). The other five come from matching per-type
  counts in recorded boss chests against the `loot-*key` objects those chests threw
  (EFF: 201x5 / 99x4 / 100x1 = citykey 5 / cavekey 4 / dumbkey 1; EFC 107x5 / 100x3 =
  junglekey 5 / dumbkey 3; EFC runs with 101 threw loot-hulkkey): **99 Fungus Cave, 100
  Underground Base, 101 Graveyard, 107 Strands, 201 Vanquished**. A key loot is 24 x 24
  and lives 120 s (`egy_ai_logs/egy_ai_preboss_20260927_214538`, lt 120000).
- **Where (MEASURED, every EFB/EFC/EVQ/EUB/ETL recording plus one EFF run).** Keys came only
  from boss chests (none in any midboss chest), 5-10 per chest (EFC's 14 chests: 5-10). EFB:
  Vanquished 3, Fungus Cave 2, Strands 1 (1 chest). EFF: Vanquished 5, Fungus Cave 4,
  Underground Base 1. EFC: Underground Base 57, Strands 45, Graveyard 4. EVQ: Underground
  Base 9, Strands 8. The recorded EUB and ETL boss chests held none.
- **What is built (USER-STATED table).**

| mission | keys, by weight |
|---|---|
| EFB, EFF | Vanquished 1 : Fungus Cave 1 |
| EVQ | Underground Base 2 : Strands 1 |
| EFC | Strands 2 : Underground Base 1 |
| EST | Temple of the Lost 10 : Mysterious 1 |
| EUB | Graveyard 10 : Unknown 1 |
| ETL | Mysterious |
| EGY | Unknown |
| Star Cathedral (regular) | Unknown 1 : Mysterious 1 (INFERRED, not stated) |

  Every boss chest throws 5-10 keys (elite) or 1-5 (regular: `WorldMissions.elite`; the
  Hive and the Cathedral regular, the Elite Hive and every elite family elite). It throws
  them even while `MissionChests.CONTENTS_ENABLED` is off: the chest's other contents
  stay off, as the user asked earlier. Code: `MissionChests.roll_keys`, `EgyPickup.Kind.KEY`.
  Test: `key_depository_verify` (56) and `mission_drops_verify`.
- In single player the Cathedral is always open, so keys only pile up (20 a zone) until
  depositing is switched back on.

## The elite key (2026-11-10)

USER-REQUESTED: "Remove the elite star cathedral portal from eschaton. Instead, make there be
an elite key, and whenever a player has it in their inventory, the star cathedral portal that
they go into will turn into an elite star cathedral". USER-STATED later the same day: it is used
up when it opens Elite SC ("Yes, used up"); "only admins can spawn it in for now. wether in
chests or with /give"; "make star cathedral drop an unbound key to whoever got callout, and u
need two unbound keys and 10 of each regular key to turn it into an elite key" (the key master
NPC, another session's `native/src/key_master.cpp`).

- **The elite key** is the client's own ZoneType 17 key ("Star Cathedral" in `zoneNames`): a held
  count in `AccountProgress.keys`, in the inventory's KEYS slot. The real game has no Elite Star
  Cathedral and no elite, Cathedral or unbound key item (MEASURED: the captured catalogue's keys
  are only 145 / 205 / 206; the client's `loot-*key` art covers zones 2-7, 15, 16; no "unbound"
  string in the client binary). DISASSEMBLED `PlayerCharacter::applyBoost` (Mac 1.14.6,
  0x1000275bf): a key subtype is valid below 20 (`cmpq $0x14`), so 17 works. No pillar takes it
  and no chest drops it. Admins: `/keys elite <n>`, `/give key elite [n]` and `/spawn chest
  key elite ...` (simulator item 10217 "Elite Key": the recorded key, auto-applied STAT_KEY
  subtype 17, in the Mysterious Key's art).
- **Unbound keys** (no client item; no "unbound" string in the client) are ZoneType 0's held
  count, so they sit in the inventory's key counter (USER-REQUESTED 2026-11-10 "add in unbound
  keys into the key counter in inventory"). DISASSEMBLED `KeysToolTip::KeysToolTip`
  (0x1000cfcb0): the KEYS panel lists `zoneName(zone)` and the count for every zone 0..19 above
  0 (`PlayerCharacter+0x220`), text only. Zone 0 is ZONE_TUTORIAL, which no portal, pillar or
  drop uses. Its label is the client's `zoneNames[0]`, "Brink"; to read "Unbound" the
  compatibility module must repoint `zoneNames[0]` (0x1001e39b0, `__DATA`) -- a client update,
  not done. Gains reach the client as its own STAT_KEY boost (zone 0); the key master's spend
  as a CreatePlayer. Sources: the normal Star Cathedral's callout (one, chat line), admin
  `/give key unbound [n]`; `/keys` lists them. Test:
  `research/tools/wire/unbound_key_counter_wire_check.py`.
- **The portal.** Eschaton's `sc_boss_elite` portal is gone (`WorldMissions.NO_PORTAL`). The
  Star Cathedral portal takes whoever opens it while holding an elite key to `sc_boss_elite`
  (r4's Elite variant, the Godot `SCFight` with `sc_arena.gd ELITE`), and the key is spent once
  they are there; everyone else as before (`sc_run@boss` on the shared server). One shared
  portal: whoever enters an open instance joins it, Elite or not, and spends nothing.
- **Why the spend waits for arrival (MEASURED, native/src/starbreak_server.cpp).** The client's
  account report (type 129) replaces the server's whole `accountprops`, keys included, on every
  change. So a key change has to reach the client in a CreatePlayer (`set_character(...,
  true)`, which also ignores in-flight reports until the client acks). The spend is sent from
  the player's first state report in the Elite room.
- **Normal vs Elite on our server.** Normal (`sc_run@boss`, the native kernel, and Godot `sc`):
  stages 5 000 / 15 000 / 20 000 / 25 000 / 50 000, squid caps 9-33, squid 1 500 HP, head armour
  50, squid shot 20 -- the reference's normal rules, not elite-scaled. Elite: 1.5x every HP
  (7 500 ... 75 000, squids 2 250), caps +2, head armour 75, hits x1.25 (shot 25), squids and
  boss shots 1.2x faster, eyes and novas 1.2x as often, squid volleys of 1-3 shots. Different
  code too: Elite is the Godot fight, normal the C++ kernel.
- Code: `native/src/elite_key.{h,cpp}` (`EliteKey`); glue in `retail_game.gd` (`run_entrance`,
  `_mission_of`, `_elite_trip_done`, `_spend_elite_key`, `_call_out`), `retail_commands.gd`,
  `retail_catalogue.gd`, `admin_commands.gd`, `key_depository.gd`, `egy_pickup.gd`,
  `room.gd _enter_cathedral`, `world_missions.gd`.
- Tests: `research/tools/wire/elite_key_wire_check.py`, `game/tools/elite_key_verify.tscn`,
  `game/tools/tier_probe.tscn`.

## Keys for a boss kill (2026-11-10, multiplayer server)

USER-REQUESTED: "the top 5 players on the callout leaderboard get keys. It'll send a message
(before the callout message) about who has gotten keys ... Hashem was granted keys! ...
swagdood and Hashem were granted keys! or swagdood, kiwis, and Hashem were granted keys!. Also,
if someone does less than 1000 damage ina map, they cant get keys no matter what." Later the same
day: "Remove chest keys so that only the top 5 damagers who did over 1k damage get the chest. Also,
a caveat to the rule. It should be over 100 damage in efb and eff, 300 in efc and evq, 500 in eub
and est, and 1000 in egy and etl", then "No, just keys" (the rest of a boss chest stays).

| | rule | evidence |
|---|---|---|
| leaderboard | the mission's damage tally (`mission_damage`: every hit in the mission, all its rooms, not just the boss) over the players at the kill who are alive (a shell: not downed, not a Spark after losing it; /revive and /revive all bring them back in) and never left the mission alive (a trip out of its rooms while in a shell, or a disconnect, even if they came back: `_left_mission`; a dead player's trip -- Home for a new shell, then back -- is not leaving: USER-REPORTED 2026-11-11 "if u were gonna get callout and u died, then nobody gets callout, while it should just go to the next person") -- the callout draw's own players and numbers, so a dead or departed player is neither called out nor given keys; most damage first, ties by the lower client id. Nobody left to name: the callout is "The <zone> has been defeated!" alone | USER-STATED rule; USER-REQUESTED 2026-11-11 "make it so if u die or leave mission u cant get callout"; the bare line MEASURED twice live (CALLOUT_TRACKER.md) |
| winners | the first 5 of it whose damage is strictly OVER the mission's minimum; one not over gets nothing and does not let the 6th in | USER-STATED |
| minimum | `KEY_DAMAGE_MINIMUM` in `native/src/key_reward.cpp` (the one table to tune), by `MissionScore.mission_key` (a full run and its boss map share a row): EFB, EFF 100; EFC, EVQ 300; EUB, EST 500; EGY, ETL 1000; anything else 1000 | USER-STATED |
| chests | boss chests on this server hold no keys (`MissionChests.keys_in_chests`, off in `retail_game.gd start()` when the library has `KeyReward`); their other contents unchanged (currently none: `CONTENTS_ENABLED` off). The Godot game's own chests keep their keys | USER-STATED "Remove chest keys", "No, just keys" |
| key, how many | each winner's own roll of the boss chest's old key rules (`MissionChests.roll_keys`): elite 5-10, regular 1-5, of the mission's mix (`KEY_MIX`; EFB/EFF Vanquished : Fungus Cave, EVQ Underground Base 2 : Strands 1, EGY Unknown, ...). Every boss whose chest had keys, the Star Cathedral and the Hive included (the Cathedral's callout still also gets its unbound key) | USER-STATED rules (2026-11-06); per winner: the main session's call (2026-11-10), from "only the top 5 damagers ... get the chest". Before that (13:00-14:40) it was 1 key of the mission's portal key, straight into the inventory |
| how | out of the boss chest (USER-REPORTED: "I got keys in the chat but keys diddnt drop from the chest"): the winners wait in the boss room's record (`chest_keys`); when the chest opens, each winner in the room gets their own key loot thrown out of it (a one-item CreateLoot per key, their screen only, spread as the chest throws), and a winner who comes in while it is still there gets theirs then. A client chest (2+ items) carries them in the winner's own copy. Picked up, the client applies STAT_KEY itself and its account report carries it. Chest never opened (it lasts 45 s) or key not picked up: no key | DECOMPILED applyBoost / handleCreateLoot; the shared server chest opens for the room, as a one-item chest's open does (chest_ec_wire_check) |
| line | "A was granted keys!" / "A and B were ..." / "A, B, and C were ..." (serial comma), names in leaderboard order, no faction; chattype 5 (CHAT_ZONEANNOUNCE) to everyone in the mission, just before the callout line; nothing when nobody qualifies; none in /rapid | USER-STATED form; type INFERRED from the callout tracker's harness (`callout_tracker_test.py`) |

Live evidence: none for the grant. The SC recorder's 54 announcement lines are callouts, portal
openings and the Cathedral's opening, no "granted keys"; the client binary has no "granted"
string; the SBPE captures keep no chat. Live keys MEASURED only as boss chest drops (above).

Chests before this: empty but for keys. `MissionChests.CONTENTS_ENABLED` is off (USER-STATED
2026-11-05, "with nothing in it for now"), so a boss chest held only its 5-10 / 1-5 keys and a
midboss chest nothing (`roll_keys` gives none to a midboss): `items=0` on the live server's EGY mid
and boss chests is that, not a loss.

Code: `native/src/key_reward.{h,cpp}` (`KeyReward`); glue `retail_game.gd _grant_keys`,
`_chest_key_items`, `_throw_chest_keys` (from `_offer_chest`), called
from `_call_out` (guarded by `ClassDB.class_exists("KeyReward")`: older libraries grant nothing).
Log: `RETAIL_KEY_WINNERS <room> over=<minimum> ranking=[ids] damage={id: n} : <line>`,
`RETAIL_CHEST <room> items= keys=` (a chest's contents when first published), `RETAIL_CHEST_KEYS <id>
<room> types=[...]` (a winner's keys out of the chest), `RETAIL_KEY_REWARD
<id> <room> zone= damage= held=`. Test: `research/tools/wire/key_reward_wire_check.py`.

Verified 2026-11-10 (local server, macOS debug library rebuilt 13:37, synthetic clients; each
player's damage is one exact hit, credited 1:1; a thrown key is picked up and applied as the
client does, STAT_KEY reported in MT129):
- The chest's old roll per winner (14:55): `key_reward_wire_check.py` (Elite Vanquished) PASS, 180
  checks -- each winner rolled 5-10 keys, all Underground Base / Strands (EVQ's mix), thrown out of
  the chest after it opened and picked up; non-winners none; same after logging in again.
  `KEY_ONLY=edge` on `ice_boss` PASS (Hashem 9, swagdood 6 of Vanquished / Fungus Cave).
- Keys out of the chest, 1 portal key each (14:30): `key_reward_wire_check.py` (Elite Vanquished, over 300) PASS, 180
  checks -- the five missions below; in each, nobody gains a key before the chest opens; once it
  is pressed (by a non-winner in "two" and "edge") each winner gets one Vanquished key loot (type
  10207) thrown out of it, nobody else any, no STAT_KEY boost from the server; Hashem's keys the
  same after logging in again. `KEY_ONLY=edge` on `ice_boss` PASS (101 / 100 / 99; Fungus Cave key,
  10202, to Hashem and swagdood, opened by nova). `egy`: /kill cannot finish the Graveyard boss
  (its panels), so it was not testable this way.
- Minimums (13:50, before the chest delivery): EVQ full run PASS 157 -- "Hashem was granted keys!"
  (players in Eschaton see only the callout); "swagdood and Hashem were granted keys!" with kiwis
  3rd at 250 getting nothing; "swagdood, kiwis, and Hashem were granted keys!"; seven players all
  over 300: "swagdood, kiwis, Hashem, nova, and orbit were granted keys!", pyro and quill none;
  edge 301 / 300 / 299: only 301. Every member gets the line once, type 5, right before the
  callout. `KEY_ONLY=edge`: `ice_boss` (101 / 100 / 99), `dumb_boss` (501 / 500 / 499),
  `lab_hard` (1001 / 1000 / 999) PASS. Every boss chest `items=0 keys=0`.
- Star Cathedral (`admin_callout_wire_check kill:sc_run@boss`, before the minimums): no key line or
  grant, the callout's unbound key still given.
- Not run: the real client; EFF, EFC, EST, EGY.

## Not known

- The Hive's, the regular Graveyard's and the Cathedral's key mixes (not stated; the
  Graveyard uses EGY's, the Cathedral's is inferred).
- What the "nu" mission portals' `keyuse` does (e.g. Elite Graveyard portals carry keyuse 4).
  `hitInteract` refuses them with no key of that zone, so they probably spend one to open.
- The HUD's KEYS slot and tooltip (`KeysSlotSprite`, `KeysToolTip`): not built yet.
- Sounds: the captures carry no sound messages for any of this.
- The pillar fireworks are measured but not built.
