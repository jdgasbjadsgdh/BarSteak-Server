# EC and UC: persistence, the level-up UC, the conversion stand

USER-REQUESTED 2026-11-11: "Two features: ec-uc conversion, and uc from
leveling up. Firstly, make sure ec and uc persist across updates and stuff.
also, leveling up gives u 10 uc each time. There's also the ec uc conversion
stand, which lets u convert 100 uc into 1500 ec."

## 1. Persistence (original-client server)

Where the account's EC (`accountprops.ec`) and UC
(`accountprops.progress.uc`) live, and every way they could be lost:

| path | finding | change |
|---|---|---|
| periodic save (`StarBreakServer::poll_once`) | **Bug.** One server-wide "saved at" stamp: saving any player reset it, so with two or more players only the first dirty one (lowest id) was saved each second. While it kept changing, everyone else's changes waited until they disconnected, and a restart or crash lost them. | Each player has their own stamp (`Client::profile_saved_at`), so every changed profile is written within about a second. |
| server stop (`stop()` saves every profile; the destructor calls it) | **Bug.** SIGTERM is what `systemctl restart` sends, so every deploy sends it. Godot has no handler for it: the headless server exited −15 without running `stop()` or the destructor (MEASURED 2026-11-11). Any change since a player's last periodic save, up to a second's worth, was lost. Players who had already disconnected were saved. | `StarBreakServer` installs SIGTERM/SIGINT handlers when it starts, unless the process already has its own. The handler only sets a flag. The next `poll_once` prints `STARBREAK_SERVER_SIGNAL <sig> saving N profiles`, runs `stop()` (which saves every profile) and quits the tree with exit 0. A second signal kills it at once (`SA_RESETHAND`). This is not compiled on Windows or the web. MEASURED: exit 0 and the line. |
| profile load (`attach_profile`) | An unreadable save is never overwritten; a missing one starts new. Fine. | none |
| the starter kit | EC 0 / UC 0 only for a new profile (no file). Fine. | none |
| the client's account report (MT129) | It replaces the server's whole account, EC and UC included. It is held back from a refreshing CreatePlayer until the client acknowledges it (MT131), so server-pushed currency survives; server changes without a refresh go to the client as StatBoosts (16 EC, 26 UC), which its own report then carries. Fine. | none |
| shell switches, the perf chest | Neither touches the account's currency. | none |
| client updates | They change only the client; the server's profiles stay. | none |
| `/reset` | Rules as they were (not changed). | none |

New: `StarBreakServer.save_now(id)` writes a player's profile at once. The
conversion and the level-up UC use it.

## 2. Level-up UC

+10 UC for each level gained (several at once give 10 each), with a chat line
("Level N! +10 UC. You have M UC.") and an immediate save. Log:
`RETAIL_LEVEL_UC <id> level=.. uc=+.. total=..`.

- **Original-client server** (`retail_game.gd` `_level_uc` /
  `_announce_level_uc`; rule `UcExchange.level_reward`, native): at both
  places the server gives XP.
  - **A boss win** (`_complete_mission`): the client's UC display updates
    from a StatBoost of stat 26, the live UC pickups' stat (MEASURED catalogue:
    "1 UC", "5 UC").
  - **The death XP** (the shell-lost path): that CreatePlayer carries the new
    UC.
  - `/set level` is not a level-up and gives none. On this server it doesn't
    touch the account's XP (`_simulator.experience`) at all.
- **Singleplayer** (`PlayerStats.complete_egy`): the same +10 a level, saved
  with the game.

## 3. The EC/UC conversion stand

- **Where:** the live UC shop's own object, **221 `lobby.ucshop`** (MEASURED
  capture: 423.5, 1840, 100 × 160). It's the booth with the yellow umbrella
  roof and the pink-haired attendant (USER-STATED 2026-11-11, from a
  screenshot: "this is the ec uc conversion stand"). It's next to the hat store and drawn as
  before; it was not interactable until now. Nothing interactable overlaps it,
  portals included (the rotating ones use the capture's portal slots, none
  near).
- **How (since the second pass, 2026-11-11):** the live object's own
  interact type, **13**. USER-REQUESTED, from a live screenshot of a level-19
  character at the booth: "this is what interacting with teh uc ec conversion
  panel should look like, also ther should be a sound". The prompt reads
  "[A] Convert 10…" (cut off).
  - In the client (DECOMPILED Mac 1.14.6), type 13 is its own UC conversion,
    not a store:
    - `HUD::setInteractObj` (index = type − 1; slot 12) shows **"Convert 100
      UC to N EC"**. N is `score::getUCConversion(level)`, a table by level:
      100 105 110 115 120 130 140 155 175 200 250 300 375 475 600 750 1000
      1250 1500 2000 (levels 1–20). Level 19 is **1500**, the user's figure.
    - `PlayerCharacter::hitInteract` → `WorldObject::doInteract`: first the
      player's `doReaction`, then the object's `onInteract`, which sends the
      press to the server.
    - `PlayerCharacter::doReaction` with `Reaction.convertuc` (proto field 10):
      with 99 UC or fewer it plays `ui.error` and stops. Otherwise it applies
      StatBoost 26 (UC) −100 and StatBoost 16 (EC) +N, then
      `Player` → `NativeObject` → `WorldObject::doReaction`, which plays
      `Reaction.sound` (field 1). So the sound plays only on a successful
      conversion.
    - The press reaches the server even when the client refused, unlike a
      type 7 purchase, whose check in `hitInteract` comes before `doInteract`.
  - Ours: `interactdescription {type 13}` and
    `interactreaction {convertuc: true, sound: "interact.purchase"}`
    (`UcExchange.reaction`).
  - **The sound:** no capture has the live booth's reaction (the Eschaton
    capture keeps only `idesc`; the SBPE item audit has no sounds). So it's
    the client's own purchase sound, `interact.purchase`
    (`client/data/sfx/interact/purchase.ogg`). The client's code never names
    it, so the live server's reactions must have sent it (INFERRED).
  - **The EC goes by level, as live.** The client computes and shows N
    itself, from the level it shows. The server repeats the conversion on
    its record (`UcExchange.exchange(character, level)`) at the account's
    level (`MissionScore.level_for(_simulator.experience)`, which
    `_sync_level` keeps equal to the client's). It saves at once and says
    "Converted 100 UC into N EC. You have … UC and … EC."
  - A refused press gets "Converting takes 100 UC, and you have N.". A real
    client now sends it too.
  - Log: `RETAIL_EXCHANGE <id> result=converted|uc level=.. gain=.. uc=.. ec=..`.
  - The first pass (deployed 20:12 UTC) used a type 7 PURCHASE of a 1500 EC
    ware (item 10500), which showed "Purchase for 100 UC". The ware and its
    catalogue entry are gone.
- **The arrow** on the roof in the user's screenshot isn't the booth's. It's
  the client's **Recommendation Arrow** (Options, `hideRArrow`;
  `HUD::getRecommendedObj`): drawn at the player, pointing at the nearest
  recommended object, a portal or the home entrance (the capture's
  `recommend`). Our gate rotation already sets `recommend` on portals.
- **No real-money flow:** `MT_INIT_PURCHASE` / `MT_FINALIZE_PURCHASE` come only
  from `WorldClient::initPurchase` (`XDL_InitPurchase`, the Steam purchase).
  That is bound only in `WorldClient::handleFailedUCPurchase`, which holds the
  client's only `UCPurchaseWindow` (the UC store; `Reaction.openucwindow`,
  field 8). `convertuc` touches neither: it is two local StatBoosts plus the
  ordinary interact press.
- **Singleplayer:** `UcExchangeStand.convert_local`. Type 13, the same prompt
  and amount by `PlayerStats.level`, and the purchase sound.

## 4. UC from chests

USER-REQUESTED 2026-11-11 (relayed; the user chose "UC drops from chests" over
storing UC in Home chests), building on USER-STATED 2026-11-05: UC "comes in
sc midboss and boss chest".

- **What the recordings show (MEASURED, `research/tools/efb_retail/chest_uc_scan.py`, 2026-11-11):** 174
  chests (CreateLoot bundles of 2+ items) recorded in the user's EFB, EFF,
  EFC, EVQ, EUB and ETL captures hold **no UC**, and none of those captures
  has a single UC loot either. No Star Cathedral chest was recorded. The only
  live UC items are "1 UC" (291) and "5 UC" (292), autoapply pickups (stat
  26).
- **The rule (native `UcExchange.chest_uc_pieces` / `chest_uc_roll`):** only
  the Star Cathedral's chests hold UC, as the user stated: **1 piece** in a
  midboss's (Patriarch, Hive, Bonesaw, and the run's midboss rooms) and **3**
  in its boss's. Each piece is **5 UC a quarter of the time, else 1** (the
  user's rule for SC kill drops). The counts and amounts are INFERRED. Other
  missions' chests hold none (MEASURED for the six recorded; INFERRED for the
  rest).
- **Who gets it (original-client server, `retail_game.gd _throw_chest_uc`):**
  every player in the room, the same pieces for all ("everyone gets the same
  loot", the 2026-11-09 chest rule; INFERRED for UC):
  - rolled once per chest;
  - thrown once it is open, as each player's own one-item CreateLoots of 291
    or 292 into their own client world, as the winners' keys are, so nobody
    can take another's;
  - a player who comes in while it lasts (45 s) gets theirs then;
  - once per **account** per chest (`uc_sent`, keyed by the account name), so
    coming back under a new client id gets nothing more.
  - Log: `RETAIL_CHEST_UC <id> <room> account:<name> amounts=[..] types=[..]`.
- **Credited once:** the client applies a piece when it is touched (autoapply,
  stat 26), as the live client does with any UC pickup, and its account report
  (MT129) carries the UC. The server never adds it itself, so it is counted
  once. A report that changes UC is saved at once (`StarBreakServer`,
  `STARBREAK_UC_REPORT <id> <old>-><new>`), not at the next periodic save. A
  piece never touched, or a client gone before touching, grants nothing.
- **Singleplayer:** the Godot chests hold the same (`MissionChests.roll_uc`,
  `uc_in_chests`, which the original-client server turns off).
  `MissionChest.drop` now records its `map_id` and `boss`.
- No MT 32/33 anywhere.

## Code

- Native:
  - `uc_exchange.{h,cpp}` (`UcExchange`, registered): the price, the
    client's EC-by-level table, type 13, the reaction and its sound, the
    rules, the level reward.
  - `starbreak_server.{h,cpp}`: the per-player save clock, `save_now`, the
    SIGTERM/SIGINT save-and-quit, and the immediate save when a report
    changes UC.
- GDScript:
  - `scripts/world/uc_exchange_stand.gd` (added by `room.gd`);
  - `server/retail_game.gd` (`_exchange`, `_level_uc`,
    `_announce_level_uc`, the capture reaction and press);
  - `scripts/player_stats.gd` (`complete_egy`);
  - `scripts/world/mission_chests.gd` (`roll_uc`, `uc_in_chests`) and
    `scripts/world/mission_chest.gd` (`map_id`, `boss`);
  - `server/retail_game.gd` also `_throw_chest_uc`;
  - `tools/eschaton_capture_verify.gd` (`ours[221]`).

## Tests (2026-11-11, the type 13 stand)

- `game/tools/currency_verify.tscn` (headless): **23/23**. It covers:
  - the client's EC-by-level table, with its ends (0 or less: 100; above 20:
    2000);
  - type 13 and the reaction `{convertuc, sound interact.purchase}`, and that
    the sound file is there;
  - the rules: 250 → 150 → 50 UC (level 19: +1500; level 2: +105), 99
    refused, exactly 100 converts, the input untouched;
  - +30 UC for three levels and nothing for none;
  - the stand on object 221's box with no overlap, its prompt "Convert 100 UC
    to 1500 EC" at level 19 and "… 110 EC" at level 3;
  - the Godot conversion;
  - a singleplayer level-up giving 10 UC a level.
- `research/tools/wire/currency_wire_check.py ROOT OUT` (port `WIRE_PORT`,
  default 53335; run on 53337): **PASS, 28/28**. It covers:
  - the stand: object 221's box, type 13, `{convertuc, sound}`;
  - level 1: 250 → 150 → 50 UC, 20 → 120 → 220 EC, on the server and in the
    client, each with the sound and a chat line;
  - with 50 UC the client refuses (`ui.error`, no sound) and its press still
    reaches the server, which refuses it with its chat line;
  - an Elite Underground Base win (80 XP, level 1 → 2; `/kill` 323 s):
    +10 UC, StatBoost 26 and the chat line;
  - level 2: 100 UC → 105 EC on both;
  - a HARD kill while Ann keeps changing her EC: Bob's change from 3 s before
    and Ann's are saved;
  - a SIGTERM with both connected: `saving 2 profiles`, exit 0, and the
    change survives;
  - no script errors.
  (The Elite Temple of the Lost's boss did not fall to `/kill` within 300 s.)
- UC from chests (2026-11-11):
  - `game/tools/currency_verify.tscn` now **30/30**, adding:
    - the pieces (SC boss 3, SC midboss 1, others none) and the live types
      291/292;
    - 2000 rolled SC boss chests: only 1 or 5 UC, 5 UC about a quarter;
    - the same seed rolls the same;
    - Godot chests (SC boss 3, SC midboss 1, Frozen Blight none); none in the
      original-client server's own chests;
    - a dropped chest keeping its map and role.
  - `research/tools/wire/chest_uc_wire_check.py ROOT OUT` (port `WIRE_PORT`,
    default 53338): **PASS, 22/22**. It covers:
    - Ann and Bob in the Patriarch's room (`sc_patriarch#1`); `/kill`; the
      chest lands, and nothing is thrown before it opens;
    - once open, one `RETAIL_CHEST_UC` per account with the same pieces
      (`[5]`, type 292), each a one-item CreateLoot in that player's own
      world;
    - touching them: both clients show 5 UC, and the server logs
      `STARBREAK_UC_REPORT 0->5` for each, saved at once;
    - Bob leaving and coming back as a new client into the same room while
      the chest lasts: `RETAIL_CHEST_UC_ALREADY 4 … account:bob`, nothing
      thrown; totals 5 + 5;
    - after a SIGTERM restart both still have 5 UC;
    - no script errors.
- Headless boot: ready, no script errors.

## Not verified

- Not seen in a real client: UC pieces thrown from an SC chest and applied
  on touch (the wire check plays the client), the "Convert 100 UC to N EC"
  prompt, the sound,
  the `ui.error` refusal and the UC display after a level-up. Those are
  DECOMPILED, and the wire check speaks the protocol. The real-client look was
  skipped because the user's own StarBreak was running (the launch rule).
- The Linux server library is built from this source by the deploy; I haven't
  run the SIGTERM path on Linux. It uses POSIX `sigaction`, so it should work
  the same there (INFERRED).
