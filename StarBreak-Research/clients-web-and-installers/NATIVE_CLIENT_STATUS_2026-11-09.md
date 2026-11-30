# Native client status — 2026-11-09 (overnight session)

Continues `ORIGINAL_CLIENT_SERVER.md` and the 2026-11-08 handoff. Labels:
**VERIFIED** (checked in the real client with the tool named), **IMPLEMENTED**
(code in place, narrower evidence), **OPEN**. Evidence folders are under
`builds/verification/native-play/` (timestamped) unless stated.

## How to play

| Goal | How |
|---|---|
| One-time setup (Steam + SBPE) | Run `Set Up Steam Launch.command` (with Steam quit it also writes the launch option below; with Steam open it prints it to paste). `--undo` reverts everything it did. |
| Steam, all modes | Steam > StarBreak > Properties > General > Launch Options: `"~/Documents/starbreak_movement_blast_inventory_ground_lift_parser_fix_godot_4_7/BarSteak Steam Launch.command" %command%`. Title shows **PLAY** (official servers), **SINGLEPLAYER**, **MULTIPLAYER**. |
| Without Steam's launch option | Double-click `BarSteak Steam Launch.command` (Steam must be running for the official login) or `Play Original Client Local.command` (separate test copy). |
| SBPE | SBPE's own `RUN.command` now starts the game through BarSteak (setup above adds a `BARSTEAK-HOOK` block to the configured SBPE's `START_GAME.sh`; VERIFIED 11:28 with the test copy: SBPE HUD + Singleplayer Eschaton). From Steam, `builds/starbreak-compat/steam-launch.conf` (`SBPE_DYLIB`, `SBPE_ROOT`) loads SBPE with BarSteak. With the plain test copy: `BARSTEAK_SBPE_DYLIB=/path/sbpe-mac.dylib`. |
| Hide official PLAY | `BARSTEAK_OFFICIAL=0` (env or `steam-launch.conf`). |
| Our multiplayer server | `BARSTEAK_MULTIPLAYER=host:port` (env or `steam-launch.conf`). |

The Steam path runs the **installed, unmodified** executable (SHA-256
`8ab9adf4…d57` re-checked after every test) with the compatibility library
injected at launch; nothing in the Steam folder is written. Launch Services
asks once for Documents access after the launcher binary changes (macOS ties
the grant to its code hash).

Not yet confirmed: that Steam for Mac honours a `%command%` wrapper. The
wrapper itself was verified by invoking it exactly as Steam would
(`… mvmmoclient.sh` argument) with SBPE loaded: title → Singleplayer →
Eschaton → menu → quit, clean server exit.

## What changed and why (root causes)

1. **Scene art white/flat (R27, R28, R33, R37) — VERIFIED.** The native texture
   vertex colour is *opacity + additive hit-flash* (MEASURED in
   `WorldView::drawAnimatedImage`: ordinary sprites pass `0xff000000`).
   Scene draws sent Godot's white modulate `0xffffffff` = full white flash.
   `retail_scene.gd texture_color()` now sends opacity only. GY/EGY/Home/Hive
   captures match Godot reference renders (mean abs diff 4–6 for GY/EGY/Home).
2. **Mirrored scene images anchored wrong** — the native renderer flips about
   pivot (0,h) and rotates about the passed point; the anchor is always the
   transformed rect origin (Hive wall/ceiling bands).
3. **Sprite transforms** — native objects support facing mirror, flipV
   (`shapetype` 3/4) and `rotate`+angle but no scale. Scale now travels in the
   visual-only `armorpierce` field (tag `0xB5`) and is applied per element copy
   in a `FrameElement::draw` hook. Fixes Hive ceiling lamps and the stretched
   `nuscportal` covers.
4. **Portal glass (R17, R18, R19) — VERIFIED.** Every `lobby.nuscportal` glass
   element (both animations, 190 elements) carried a centred pivot; the old
   fix patched animation 0 only and did not apply. Pivots now normalized like
   the other portals; Hive, Elite Hive and Elite SC covers match Godot.
5. **Star Cathedral backdrop** — the room sent a stand-in tiled library
   decoration. It now sends the retail SC `DecorationDescription` captured
   verbatim (`game/data/retail/scboss_decoration.json`); the client draws its
   own sky, clouds and generated rocks.
6. **Death lifecycle (P0) — VERIFIED** (`Verify Original Client.command death`,
   9/9). The client reports `handlePlayerCharacterKilled` (MT134); the server
   applies Godot's rules: hubs keep the shell; a mission with a standing
   teammate makes a Spark in place; the last one down returns everyone to
   Eschaton, or `/rapid` restarts the boss room at full health; `/revive` and
   any room change restore the fallen shell. Found and fixed: a CreatePlayer
   without `hitpoints` starts at 0 HP (instant death loop).
7. **`set_character` dropped `_simulator`** (C++): the wire copy shared storage
   with the stored character, so every refresh erased quick mode, migration
   markers and fallen shells.
8. **Native damage was mostly discarded** — receivers published
   `maxhitpoints = current HP`, so the stale-report guard (D15) rejected most
   hits. Max HP is now stable while HP falls and gains a revision on any rise
   (stage/refill). Hive clears in ~64 s instead of minutes; the Graveyard went
   from never finishing to finishing.
9. **SBPE coexistence — VERIFIED.** Our `handleServerDelta` hook moved from the
   function prologue (which SBPE's world-update guard needs) to the single
   `lea` that binds it in `WorldClient`'s constructor. Both libraries now
   install every hook, in either order.
10. **Official servers — VERIFIED (title/login only).** The Connect-encryption
    bypass is now a runtime toggle (`0x100085e26`): our buttons use it, the
    official PLAY handler and every new title restore encryption. The title
    signs in to `prod.sbmach.com` (USEast) and keeps account buttons laid out
    correctly. Automated tests never press official PLAY.
11. **Init-order bug** — `initialize()` ran before C++ global initialisers, which
    then reset `BARSTEAK_MULTIPLAYER`'s host to `127.0.0.1` and emptied the UI
    script. Fixed with `init_priority`.
12. **Lifecycle (R03, R08, R09, R12–R15, R22) — VERIFIED** by scripted real input
    (`research/tools/ui-scripts/lifecycle.txt`): every Controls tab, Graphics
    and Sound from title and in game; focus loss, minimize, resize, fullscreen;
    Exit Game → title → Singleplayer twice; Home; server killed → original
    error → Continue → title at correct scale → Singleplayer again (the
    launcher now restarts its owned server on the same port).
13. **Commands (R10/R11) — VERIFIED** (`commands`, 71/71). Native `/nohit` (lethal
    hits in the client's own `doDamage`), `/heal` through the client's HP
    setter (it previously *set* HP to the amount), `/hurt` respects god mode,
    unknown `/map` names report an error. `/bot` remains explicitly unported.
14. **Completion overlay** — boss wins send the original `ShowZoneCompleteScore`
    (message 36) with the shared mission-score counts/XP. IMPLEMENTED; needs
    the rebuilt library (see below) and a real-client check.
    2026-11-10 (USER-REPORTED "completing a mission doesnt give score like it
    should"): a win now sends what 32 live wins show (MEASURED, SBPE captures):
    `STAT_DEED` (15, val ZoneType; the client counts charStat 0x100|zone on the
    shell), the callout, `STAT_TOTALSCORE` (64, the account total + the
    mission's points), then message 36 with the shell's own count/cap and the
    account's deeds bitmask. Caps count the shell's wins, not the account's;
    `progress.totalscore`/`deeds` go into CreatePlayer (the shown level), and
    `/score`'s base is the shell's own mission score. `retail_game.gd`
    `_boss_defeated`; check: `research/tools/wire/mission_score_wire_check.py`.
    Death XP (USER-REQUESTED 2026-11-10): a lost shell's FINAL SCORE goes to
    the account (MEASURED in 9 live deaths: the Spark's CreatePlayer total is
    the old total + the shell's final, its wins counted again); the death
    screen's XP bar shows it; `/revive` cannot pay the same shell twice.
15. **Freed-enemy script error** in `_state` (typed assignment of a freed node).
16. **Damage-gated bosses took ≤1 damage per hit** (Elite Frozen Blight boss,
    Fungus Cave boss). These encounters keep `HITPOINTS` at 1 and count
    damage themselves; the native client clamps its HP prediction at 0, so a
    hit reported at most 1. Such objects now publish a stable 1 000 000-point
    pool to the client; the server credits the drop since the last credit
    and never re-sends the pool while it lasts (a re-send would erase hits
    not yet acknowledged). A new revision (HP and max HP together) replaces a
    half-spent pool, and the max-HP guard rejects reports from before it.
    The pool also covers encounter-owned HP counters at or below 1 (the
    full-run Star Cathedral head publishes retail's `1 - damage`, negative
    after the first hit, which the server then ignored).
    Objects whose life the encounter owns (`removetype 0`, e.g. the Elite
    Graveyard Mid's two Seekers) keep their placeholder HP: before, the first
    native hit stored 0 HP and every later hit was ignored, so those bosses
    could not be killed through the original client.
17. **Client dropped after exactly 20 minutes of automated play** — the
    original client's own idle kick (`GameClient::updateIdleKick`: chat
    warnings at 10/15/19 minutes, then `closeConnection()` and the "IDLE
    DISCONNECT" dialog at 20:00). Its counter (`GameClient+0xd4`, ms) is reset
    only by `GameClient::handleKeyboardEvent` (MEASURED), so scripted input
    never reset it. Test input (`verify-input`) now resets it; real play keeps
    the original rule (keyboard input within 20 minutes; mouse/gamepad alone
    do not count, as in the retail client). Found by logging disconnects: the
    server now prints `STARBREAK_DISCONNECT <id> <reason> phase= last_type=
    messages= queued=` and emits `client_left`, and the verification driver
    stops with the reason instead of reporting every later map as "room did
    not load".
48. **Multiplayer newcomers start on the starting profile** (USER-REQUESTED
    2026-11-11: "can we start the players with teh default loadout that I
    have from now on", "The gear from before that I get with /reset").
    IMPLEMENTED, wire-checked; NOT deployed; NOT seen in a real client.
    - `retail_game.gd configure_starting_character`: the default (new)
      character is the starting profile (game/data/starting_profile.json,
      what /reset gives through PlayerStats.grant_starting_profile): Wildfire
      active, Ironclad/Duskwing/Fabricator in bays 0-2, every shell's
      loadout and MK boosts, no hat, the implant slot open, the 27
      Home-chest items, EC 0 and UC 0, plus 5 of each regular key. It was the
      stock kit with empty chests (USER-REQUESTED 2026-11-09);
      `BARSTEAK_STARTER=stock` keeps that for tests.
    - Unchanged: saved characters (a save replaces the starting character
      when the account name arrives); a new shell from the creation station
      (stock kit, `_stock_starter = _stock_kit()`); /reset (already the
      starting profile for anyone the command reaches). The owner's own kit
      (`_give_owner_kit`: the profile on the main shell, stock on the rest)
      only applies to a stock-kit character, so with the profile start the
      owner's new character gets the full profile like everyone else.
    - /reset (admins on a shared server, the owner or not) gives the same:
      the profile's loadouts and its Home chests, EC and UC as the profile
      has them (0 and 0). USER-CONFIRMED 2026-11-11: "the stashes should
      come with /reset too, yes".
    - No Santa hats (USER-REQUESTED 2026-11-11: "remove santa hats from the
      /reset thing so that they dnt start with santas"): the profile's
      cosmetics are now empty on every shell (game/data/starting_profile.json;
      it had "xmas", from 2026-10-16's "and the santa hats"), so /reset, new
      players and fresh Godot saves start bare-headed and the Santa hat stand
      sells the hat. bake_starting_profile.gd leaves hats out from now on.
      The profile revision was not bumped (that would re-grant the whole
      profile to older browser saves); saved characters keep the hats they
      have.
    - Every profile item maps to a client item (nothing dropped):
      `research/tools/wire/starter_kit_wire_check.py` 34/34 (each shell's
      equipment and bag item for item, all usable by that shell in the
      client catalogue, no hat on any shell, implant slot, the 27-item stash; the
      creation station's kit still stock; BARSTEAK_STARTER=stock still the
      stock kit with empty chests, and /reset there by a non-owner admin
      gives the profile with its stash and currencies and no hat). With the
      new start these pass too: `perf_chest_wire_check.py`, `kit_report`,
      `hat_shop`, `key_master`, `shell_switch`, `shell_bay`, `santa_shop`
      (on the default start again now that newcomers have no hat), and
      `tools/save_code_verify` 229/229. The other wire checks were not rerun.
47. **Eschaton's permanent perf chest** (USER-REQUESTED 2026-11-09: "can u
    just make it so that there's permnantly a perf chest in ecschaotn so
    players can always get a perf shell wehenver"). IMPLEMENTED, wire-checked.
    - `scripts/world/perf_chest.gd`, placed by `room.gd` in every Eschaton
      (shared server, original-client Singleplayer, Godot builds): feet
      (1160, 2000), 96 px left of the arrival point, clear of the pod,
      pillars, portals, dummy and registry.
    - Original client (since 2026-11-10, USER-REPORTED "It shouldn't create a
      new one when u open it and stay in the room, only when u leaeve and
      come back in the room"): `retail_game.gd _offer_perf_chest` sends each
      player alone the client's own Chests (multi-item CreateLoots, as a
      boss chest) once per arrival in Eschaton, holding `_preset_items` for
      the shell they wear, split over chests of at most 30 items (the live
      game's largest recorded; 2 chests at x 1160 and 1130); the client opens
      them and keeps them open; fresh ones only after leaving and coming back.
      Since 2026-11-10 (USER-REPORTED via the live journal: reconnecting
      players sent Wildfire kits) only once the server has the player's own
      character: the client reporting, its account name (the save attaches
      with it) and its rejoin decided (`_perf_chest_ready`); none for a
      rejoin's pass-through; a nameless client after 5 s. The Godot node is not published.
      (Before: the server's own chest object, reopened every second and
      closing again after 2.5 s -- what the user reported.)
    - Godot builds: the local player's [A] opens it once a visit and it stays
      open; coming back to a parked Eschaton closes it (`_enter_tree`).
    - 2026-11-10 (USER-REQUESTED "also add to the perf chest for duskwing:
      vitreous skein with leech, extra hit, crit chance, and crit damage"):
      the Duskwing kit adds item 215 Vitreous Skein (catalogue: Duskwing
      Main) with STAT_ITEMCRITCHANCE 24 = 500, STAT_ITEMCRITMULT 25 = 200,
      STAT_EXTRAHIT 51 = 1, STAT_LEECH 50 = 1 (`AdminCommands.
      PERF_EXTRA_GEAR`). Wire-checked (23/23); its read-back as an equipped
      item is unit-checked; NOT checked in a real client.
    - 2026-11-10 (USER-REQUESTED "also can u put 5 of each key in the perf
      chest as well"): every kit adds 5 of each regular (pillar) key, the
      key loot `_offer_chest` uses (types 10202/10203/10204/10205/10207,
      145, 205, 206); not elite/unbound/faction keys; independent of
      `MissionChests.keys_in_chests`. Wire-checked (25/25).
    - Checks: `tools/perf_chest_verify` 49/49, `chest_offer_verify` 15/15,
      `research/tools/wire/perf_chest_wire_check.py` 60/60 (non-admin
      synthetic clients; one set per visit, nothing more while staying, all
      four shells' kits checked against the client catalogue, a fresh login
      on a Fabricator save gets the Fabricator kit and never Wildfire, a
      rejoin's pass-through gets none, no script errors). NOT seen in a real
      client.
44. **Multiplayer /revive, the perf chest's Implant Slot, remote buffer**
    (USER-REPORTED/REQUESTED 2026-11-09, evening).
    - VERIFIED (`spark` suite 17/17, 20261109-170847-58215). On a multiplayer
      server, an admin's `/revive` as a Spark brings back the shell lost at
      death. It returns with its gear, at the full HP the client last reported.
      In a shell, `/revive` is refused. The lost shell is kept in
      `_simulator.lost_shell` and dropped when the Spark makes a new shell or
      takes a stored one.
    - VERIFIED, same run. `/spawn chest perf` adds one Implant Slot. This is
      the catalogue's own item 51, "Implant Slot 1": autoapply, stat 17,
      `loot-impslot1`, `loot.slot`. The client's CharacterProperties report
      showed `impslots` 0 → 1 after the shell touched it.
      - `/spawn chest implant slot` also accepts it.
      - Godot: `EgyPickup.Kind.SLOT` unlocks the cell.
    - Home on the original-client server drops room.gd's Godot `ShellStation`s
      (the web server's) from `shell_storages`. They broke the bay sync and
      doubled the stations.
    - IMPLEMENTED, not tested under latency. The client's server-time buffer
      is no longer forced to 40 ms on a non-loopback Multiplayer host.
      Suspected cause of "EGY AI standing still / enemies won't die" on
      Oracle: that server's log showed the AI acting and hurting the player.
      `BARSTEAK_SERVER_BUFFER_MS` still forces a floor anywhere.
    - The client's `/hurt` refuses a Spark. PlayerCharacter::doDamage on a
      Spark segfaulted in charStatInc.
    - VERIFIED (EGY session, local delaying proxy, 60 + 0-60 ms each way).
      With the 40 ms buffer, no egy_run@boss enemy was ever drawn. With the
      client's own buffer, they walk up, are hit and die.
      - Buffer forced: 20261109-171638-64615.
      - Client's own buffer: 20261109-171809-65554.
    - IMPLEMENTED, latency check pending. The native server now keeps up to 6
      state requests in flight (`Client::state_requests` FIFO), not one at a
      time.
      - Through that proxy, one at a time gave ~3.5 replies/s.
      - `BARSTEAK_STATE_OUTSTANDING=1` restores the old behaviour.
      - `get_stats().clients[]` adds `state_requested` and `state_outstanding`.
      - Local result: one reply per request (4499 requested, 4497 replies).
        The `spark` suite passes 17/17. The assisted `clear` suite cleared
        egy_run@boss and hulk_normal (20261109-172430-68199).
      - Through the proxy, replies rose about 4.2x (20261109-172857-70222).
        But `_state` double-credited damage, 3.7-4.7x what the client dealt:
        queued replies share one pre-credit baseline, and the client's
        remaining HP is cumulative.
      - FIXED. `_state` now credits only each client's drop below the lowest
        value already credited (`credit_lows` per proxy, oid → [low, last
        baseline]). It starts over when the server's HP rises. A pooled
        object missing from a reply credits nothing.
      - A never-seen object is now counted as killed only after 3 absences
        and `ABSENT_MS` (750 ms). Replies at ~20/s would otherwise fall
        inside the client's buffer, where new objects are absent too.
      - `game/tools/state_credit_verify` (7/7) replays the trace: 574 is
        credited, not 2150.
      - Original-client reruns and the latency rerun are pending.
      - Not deployed.
46. **Enemy death delay** (USER-REPORTED 2026-11-09: "a good bit of a delay
    from when enemies lose all their health and when they die on screen").
    - **The live game, MEASURED** (the user's own Elite Graveyard captures,
      `research/egy_ai_logs`, `research/egy_ai_20260926`, client-side rows):
      - Every scavenger, drone and standing barrel is REMOVETYPE 1 (217
        objects). The client that spends its last hit point removes it
        itself, at once.
      - Mechs (loader, eloader; 13) have none: the server destroys them
        (reason 2), 220-274 ms later on the client's clock, round trip
        included. `MECH_DEATH_DELAY` is that pipeline, not a designed wait.
    - **Ours before, MEASURED** (real client, EGY boss room, kill -> art gone;
      new `LAT_KILL` / `LAT_SPRITE_GONE` traces under BARSTEAK_LATENCY_TRACE):
      - Local server (40 ms buffer): scavengers 144 ms median (p90 271),
        mechs 356 ms (20261109-194538-31196).
      - Through a 60-120 ms proxy each way with the client's own 150 ms
        buffer: scavengers 446 ms (p90 499), mechs 694 ms
        (20261109-195010-34312).
      - Cause: a Godot enemy is an invisible hurtbox (always REMOVETYPE 0)
        plus separate sprites, so a death waited for the next state reply,
        the server's credit and publication, and the client's buffer.
    - **Fix, server** (`retail_game.gd`, `egy_enemy.gd`, `egy_drone.gd`,
      `egy_barrel.gd`, `starbreak_server.cpp`):
      - `dies_at_zero_hp()` enemies publish a REMOVETYPE 1 hurtbox. The reply
        that no longer lists it credits the rest (`_state`); one never listed
        counts after 3 replies and `ABSENT_MS`.
      - If the server's enemy outlives a client's kill for
        `HURTBOX_RESYNC_MS` (700), its hurtbox is made again for that client
        (`RETAIL_HURTBOX_RESYNC`). Never triggered in any run.
      - A credited kill publishes in the same frame (`_kill_pending`); an
        enemy that leaves between publications publishes at once
        (`_receiver_left`); nodes queued for deletion are not captured (the
        sprite used to outlive the hurtbox by one publication, ~50 ms).
      - The killer is not sent the relayed death sound: its client plays its
        own on the kill (MEASURED 0 ms after it).
      - Mechs: the state report carries the request's round trip (`rtt_ms`);
        `EgyEnemy.kill_latency` (rtt + 55 ms) is taken off the mech's wait.
        Their clients are told the wait once (`slowdeath` control,
        `native_death_delay_ms` 247).
    - **Fix, client** (`retail_menu.cpp`):
      - Hook `ClientWorld::handleRemoveObj` (0x100016d20). A reason-2 removal
        of a hurtbox is the client's own kill: the sprites linked to it (0xF1
        armor tag) are not drawn from that frame, until the server takes them
        away, makes the hurtbox again, or `LOCAL_KILL_MS` (4000).
      - `slowdeath`: a mech's sprites stop being drawn 247 ms after the frame
        this client's own hits took its hurtbox to 0.
      - `BARSTEAK_SKIP_HOOKS=localkill` turns the hook off. Clients without
        the module changes behave as before (they still remove the hurtbox
        and play the death sound themselves).
    - **Own damage sent back, FIXED** (USER-REPORTED 2026-11-09 on Oracle:
      "Damage on enemies also seems to be acting wildly").
      - The client predicts its own damage; the live game never sends a
        player's own hits back. This server published each credited hit as a
        lower absolute HITPOINTS. It reached the client a round trip and the
        buffer later and replaced the prediction: the hits made meanwhile
        were wiped, the number jumped back up (MEASURED: -272 back to 348),
        and damage dealt before the next reply was never credited.
      - MEASURED, hits to kill a 2000 HP mech with the same assisted weapon:
        12 on a local server, 16.5 through the proxy. After: 9.5 and 9.
        750 HP scavengers: 6 before, 3 after, on both.
      - With one player in a room, what that player's hits took off an enemy
        is added back to the value published (`_own_credit`, `_unechoed`):
        it stays put and the client's prediction only falls. Any other
        change (a blast, a refill, a stage) publishes the true value once and
        starts over. Godot enemies and WorldObjects alike; pools already
        worked this way.
      - With two or more players in a room the plain value was still
        published, so the loss and the jumping number remained there: see
        "Damage with two or more players" below.
    - **After, VERIFIED (real client, EGY boss room):**
      - Local server (20261109-203614-55112): scavengers etc. own kill ->
        art gone 0 ms (82 kills); mechs 250 ms (247-251); HP never rose on the
        client (new `LAT_HPUP` trace: 0).
      - Through the proxy (20261109-203407-54112): scavengers 0 ms (76
        kills, was 446); mechs 250 ms (247-257, was 694); none wrongly hidden,
        0 resyncs.
      - The first local run of the instant kill alone: 76 kills at 0 ms,
        death sound at the kill (20261109-195511-36879).
      - Final code, all with 0 script errors, 0 client aborts, 0 resyncs:
        `spark` 18/18 (20261109-211046-70145), `weapons` 113/113
        (20261109-211137-70537), `hub` 3/3 (20261109-212423-76922), `view`
        (20261109-212443-77198; seven rooms look as before with the art-free
        server), and assisted `clear`: egy_run boss 121 s, hulk_normal 104 s,
        ice_mid 26 s, efb_run boss 151 s (20261109-211630-72989), sc 383 s,
        the fight's own length (20261109-210358-67382).
      - Star Cathedral boss: HP values that rose on the client 158 -> 9 in
        a full clear (the 9 are its stage changes).
      - `retail_play_verify._live_targets` subtracts `own_credit`, so the
        suites still tally true damage.
      - Tools: `research/tools/perf/kill_delay/` (`measure.sh` real client,
        `death_latency.py` headless, `delay_proxy.py`, `room_tour.py`).
      - Headless synthetic client (no buffer): the server's destroy comes 30
        ms after a kill locally, 216 ms through the proxy; mechs 229-273 ms.
        0 script errors, 0 resyncs, for clients with and without the hook.
        The `slowdeath` registrations arrive ("!7:247 9:247", then new ones).
      - `state_credit_verify` 21/21.
    - **Server stalls at first use of an art set, FIXED** (found while
      timing deaths): the original-client server decoded and packed every art
      set it touched, though it never draws. MEASURED headless: `hulk` 0.6 s
      to parse plus seconds to decode, `base` 0.23 s on an enemy's first drop
      (every room froze for that frame: 140-400 ms after the first kills).
      `starbreak_host.gd` now sets `BpbLibrary.art_free` when headless, as the
      web server runs (`BARSTEAK_SERVER_ART=1` keeps the old behaviour).
      - Server ready in 3.0 s, was 9.0 s; no frame over 45 ms after start in
        the boss-room run (was one of 140+ ms at the first kills).
      - Same object counts with and without it in home, hive, sc, ice_mid,
        EFB, EFF, SC run, city_boss and eschaton (the EGY rooms vary by a
        few objects from run to run either way). 0 script errors.
    - **Deaths the server decides, co-op** (USER-REPORTED 2026-11-09 21:5x,
      co-op on Oracle: "lizards still persist for half a second after losing
      all their health"). "Lizards" are the scavengers (REMOVETYPE 1).
      - That report, CHECKED: Oracle ran the server half of this item (files
        and `rtt_ms` in the .so, active since 02:27 UTC), but the user's
        client was started at 19:47 with a module built before the hook
        existed (92 KB image; the hook's build is 170 KB). Without the hook a
        client still shows the sprite until the server's destroy leaves its
        buffer: the half second. Expected until that client is relaunched.
      - Still open after a relaunch, in co-op: a kill the client does not
        decide itself (a teammate's hit, or the server finding the enemy dead
        first because the HP a client sees there is late) waited for the
        buffered destroy.
      - FIXED for those: the server sends control `dead <link> ...` for every
        enemy body freed since the last publication (`record.bodies`, which
        also holds a dying mech, whose hurtbox is no longer published), and
        the module hides the linked sprites on receipt (`server_kills`).
        `_receiver_left` uses the same list, so a mech's removal publishes at
        once (headless: 180 ms after the kill, was 229).
      - VERIFIED headless: two synthetic clients in one boss instance through
        the proxy (`kill_delay/coop_dead.py`): 63 of 63 enemies announced to
        the killer and to the watcher, in the same Delta batch as their
        destroy, 212-218 ms after the kill (the round trip). 0 script errors.
      - VERIFIED in the real client (2026-11-09 23:07 to 2026-11-10 00:04;
        the user said "Run them now"). `kill_delay/measure_coop.sh`: the clear
        suite drives the original client, the co-op session's synthetic
        teammate shares its EGY boss room, both through the 60-120 ms proxy.
        Six runs, every clear won (107-114 s), 0 script errors, 0 client
        aborts, 0 hurtbox resyncs, 0 sprites unhidden, 0 HP rises.
        - New trace: `LAT_SPRITE_GONE ... drawn_ago=` (how long before its
          removal the module last really drew that sprite; `draw_object`
          records every draw), `LAT_HIDE ... since_dead=`. Read by
          `kill_delay/dead_real.py <logs dir>`.
        - Enemies a teammate or the server killed, on screen when the notice
          came: 23, 23, 29 and 30 sprites in the four runs with that trace,
          NONE drawn after the notice. The server's destroy played 158, 220,
          184 and 253 ms later (medians; 132-285 over all): the time each of
          them stayed on screen before the notice existed.
        - An earlier run counted 15 of 31 as "never hidden": the trace's log
          set was keyed by object pointer, and enemies off screen are never
          drawn at all. Both ruled out by `drawn_ago`.
        - The client's own kills in the same runs: REMOVETYPE 1 art not drawn
          0-1 ms after the kill (65-79 per run), mechs 247-253 ms.
        - One real client, no teammate, same room: through the proxy on the
          one-player path (20261109-231715-66782) 0-1 ms and 251 ms, own
          damage not credited 0 of 32,105; straight on the co-op path
          (`BARSTEAK_COOP=always`, 20261109-231456-64114) 0 ms and 250 ms.
      - **A teammate's hit that spends the last hit point** (found in those
        runs). The relayed `Damage` takes a REMOVETYPE 1 enemy to 0 or below
        on the client and the client does NOT remove it: `WorldObject::
        onDamage` only subtracts. Removal is on the client's OWN next hit
        (reason 2) or at the server's destroy.
        - MEASURED before, 14 such enemies in five runs, with a driver that
          never stops firing (`kill_delay/relayed_zero.py`): the art was drawn
          up to 139 ms longer; the hurtbox stayed 0-100 ms (own next hit) or
          97-399 ms (server). The server's notice came 128-254 ms after: what
          a player who has stopped firing waits.
        - FIXED in the module (`local_flashes`): a hurtbox with REMOVETYPE 1
          seen at 0 or below has its sprites hidden at once (`local_kills`,
          trace `LAT_ZERO`). Hit points above 0 again (a reset) or
          `LOCAL_KILL_MS` bring them back. No server change.
        - REMOVETYPE is the object's +0x50. DISASSEMBLED: the Properties
          message sits at object +0x10; `Properties::SharedCtor` 0x100177f9c
          sets its +0x40 to the default 1, after hitpoints/maxhitpoints -1 at
          +0x38; ownertype +0x3c and hit points +0x48 are the neighbours.
          `WorldObject::getIntProperty` (0x100058980) switches on a property
          index, not the proto field number: a first build that read its
          "field 15" (+0x38, the blocktype) never fired in two runs.
        - The co-op session checked the rule against its relay: the client's
          number at 0 means the server reaches 0 once that client's hits in
          flight are credited. The exception (a hit the server credits but
          the enemy refuses) heals through the hurtbox resync after about
          0.7 s.
        - VERIFIED, real client + teammate through the proxy
          (20261110-000103-16610): 8 such enemies, last drawn 0 ms after
          reaching 0 (max 0); 0 unhidden, 0 resyncs, clear won.
      - Suites after these changes (real client): `spark` 18/18
        (20261110-000435-20681) and `weapons` 113/113 (20261110-000544-22209)
        on the final module; `clear` 4/4 (20261109-233959-90516: EGY boss
        105 s, hulk_normal 107 s, ice_mid 26 s, EFB boss 156 s) and `sc`
        403 s (20261109-234738-1461) on the module one line earlier (the
        +0x38 build, where the rule cannot fire). 0 script errors, 0 aborts.
        - The EGY and EFB boss clears on the final module, 2026-11-10 10:54
          (20261110-105448-3897, the user said "Run them now"): both won
          (107 s, 153 s), 0 script errors, 0 aborts, 0 HP rises, 0 unhidden.
          They could not run at 00:10: another session's `generated_run.gd`
          edit was in progress (the EGY boss room had no "boss" room in its
          plan, `full_run_return.gd:13`; `efb_run` lacked a module file).
        - `weapons` shows 111 HP rises (the 500,000,000 HP target refilling)
          and `sc` 1101 on hurtbox 3500003: the boss-HP session's HP-1 gate
          (`LAT_GATE`), not an echo.
      - Still as in the live game, not changed: enemies the SERVER removes
        because of the client's kill (an engineer's drones: `EgyDrone.
        engineer_died`) stand until the notice arrives, a round trip after
        the engineer's kill (200-680 ms through the proxy, the co-op
        session's reading of these logs).
      - **A mech's lizard** (USER-REPORTED 2026-11-10, Oracle, original Mac
        client: "it seems there is a. bit of a delay when u kill a mech in
        egy and gy and when its lizard comes out").
        - Live, MEASURED (`kill_delay/retail_pilot.py` on the user's capture
          `research/egy_ai_logs`, client-side rows, the 10 mechs removed for
          HITPOINTS): the lizard is created in the frame the mech is removed
          (0 ms, 10 of 10), 243 ms after the mech's hit points reach 0
          (219-274).
        - Ours on the wire, CHECKED headless (`kill_delay/pilot_latency.py`,
          a synthetic client in the EGY boss room): the mech's destroy and
          the lizard's create are in the same Delta, before the change (8 of
          8 paired) and after it (5 of 5 straight, 8 of 8 through the proxy).
          The server was never the gap.
        - Ours in the real client, MEASURED before (`kill_delay/pilot_real.py`
          on the runs above): the module stopped drawing the mech 250 ms
          after the kill (`slowdeath`), and the lizard came when the stream
          played that Delta: 306 ms after the kill on this machine (247-377;
          gap 65 ms, 49-133; run 20261110-105448-3897), 557 ms through the
          proxy (gap 309 ms, 267-425; 20261109-231715-66782).
        - Second cause, on a remote server only: `kill_latency` (what the
          server takes off the mech's 247 ms wait) was the state request's
          round trip + 55 ms, on the belief that the round trip held the
          client's server-time buffer. It does not: the client answers a
          request when it arrives (MEASURED 227 ms through the proxy with the
          client 150-250 ms behind; 30-46 ms here). Oracle is 16 ms away (TCP
          connect), so its server waited about 135 ms more and the client
          played the removal its 150-250 ms buffer after that: about 410-510
          ms after the kill, 160-260 ms after the mech's art had gone
          (ESTIMATED from those figures; not traced on Oracle).
        - FIXED, server only (`retail_game.gd`, a comment in `egy_enemy.gd`):
          - the `slowdeath` link:ms pairs are no longer sent (only the `!` on
            arrival) and `dead` skips a hurtbox kept in `slow_deaths`: the
            mech stays until its destroy plays, which is the frame its
            lizard appears, on every module build;
          - `kill_latency` = round trip + `_client_buffer_ms(id)` + 75 ms:
            40 ms for a loopback client (the module's floor there), 150
            otherwise, `BARSTEAK_CLIENT_BUFFER_MS` for a test proxy
            (`measure.sh` sets it). Calibrated on the two real-client
            figures above (43 + 40 + 75 = 158 here, 227 + 250 + 80 = 557).
        - After, on the wire: kill -> destroy and create received 131 ms
          straight (was 190; the real client adds its 40 ms buffer and
          frames: expected about 247), 250 ms through the proxy (the round
          trip alone; the server adds no wait). Expected on Oracle: about 280
          ms after the kill with the buffer at 150, mech and lizard in one
          frame. 0 script errors, `state_credit_verify` 76/76.
        - VERIFIED in the real client, 2026-11-10 11:34-11:43 (the user said
          "Run them now"; `measure.sh`, EGY boss room, clear won both times,
          0 script errors, 0 aborts, 0 unhidden, 0 HP rises; new trace
          `LAT_NEW`, a sprite's first frame on the client):
          - straight (40 ms buffer, 20261110-113456-27856): 14 mechs, none
            hidden early; kill -> mech removed 233 ms (167-283); mech removed
            -> its lizard's first frame 0 ms (14 of 14; -1..0). Was 250 / 306
            with a 65 ms gap. Live: 243 (219-274), 0.
          - through the 60-120 ms proxy, the client's own 150 ms buffer
            (20261110-114111-36427): 5 mechs; kill -> mech removed 417 ms
            (400-494); lizard's first frame 0 ms after (5 of 5). Was 249 /
            557 with a 309 ms gap. The mech now stands longer than its old
            250 ms on such a link, and no longer than the stream allows.
          - Not measured on Oracle itself (expected about 280 ms, one frame).
        - Limits: a client whose buffer sits at 250 (a stall; the module
          brings it back after 10 s) sees the swap 100 ms later; the browser
          client behind `web_bridge.gd` probably reaches the server from
          loopback and is taken for a 40 ms client (its mechs stand about 110
          ms longer than intended; not checked).
      - To ship: rebuild the Mac module/installer from the current
        `retail_menu.cpp` (a relaunch through the usual launcher does it
        locally); mirror `dead`, the hide hook and the REMOVETYPE 1 at 0 rule
        in the Windows module and the browser extension.
    - **Damage with two or more players** (the co-op half of "Damage on
      enemies also seems to be acting wildly"). Server only
      (`retail_game.gd`, from `_coop_wanted` down); no client module change.
      - **Before, MEASURED** (two synthetic clients on the same enemies, a 220
        hit every 300 ms each, EGY boss room;
        `research/tools/perf/kill_delay/coop_damage.py`, which plays a
        client's server-time buffer, its own hits and its state replies):
        - Through the 60-120 ms proxy, 150 ms buffer: the server credited
          48.9% of the damage dealt; a 2000 HP mech took 19 hits (10 are
          enough), a 750 HP scavenger 8 (4); a client's number rose under its
          own fire 23 and 22 times in 45 s.
        - Straight, 40 ms buffer: 48.6% credited; 18.5 and 8 hits; 6 and 4
          rises.
      - **Cause.** Every credited hit was published as a lower absolute
        HITPOINTS, to everyone. On each client that value replaced the
        prediction and wiped its own hits still on their way.
      - **What the original client does itself, DISASSEMBLED** (Mac 1.14.6,
        the binary has symbols):
        - A `GeneralUpdate.Damage` in the server's world stream takes its
          `val` off the target's hit points: `ForeignSubWorld::
          handleGeneralUpdate` -> `WorldObject::onDamage` (vtable +0xb8,
          0x100059100: `hitpoints -= val`, the ally's damage number unless
          the player's `hideAllyHitDamage` option, the hit sound). The same
          function ends the client's own `doDamage`. This is how the live game
          shows a teammate's hits (`CALLOUT_TRACKER.md`). Every client build
          does it; a module has no part in it.
        - A state reply is written the moment its request arrives
          (`WorldClient::handleServerDelta`) and copies each object's whole
          Properties (`WorldObject::addState`). It shows the world as the
          client is playing it, the server-time buffer behind.
        - A world update's general updates play when the clock reaches their
          stamp, before the object updates (ModifyProps) of that frame, which
          play once the clock has passed theirs (`ForeignSubWorld::update`,
          `ForeignObject::update`).
      - **Fix.** From the moment a second player is in a room (`RETAIL_COOP`
        in the log; one-player rooms are untouched):
        - An object's published HITPOINTS stays where it was while it only
          loses hit points. Each loss goes to the other clients as a Damage
          update just before the next publication (`_coop_send`), stamped 1
          ms after it; the client whose hits they were gets none. Damage that
          is nobody's hit (a barrel's blast) goes to everyone.
        - A rise (a refill, the next stage), someone arriving and a hurtbox
          made anew publish the true value once. If that value equals the one
          last published, it is sent by itself (a publication carries only
          changed values; this also covers a refill back to the starting
          value).
        - The room publishes a ledger: an invisible, invulnerable,
          player-owned object 4000 px outside the map (id 1999998) whose hit
          points count the publications that changed any object's hit points
          other than by a client's own hits. A reply lists it, which tells the
          server exactly which relays and resets that client had played.
        - A client's own damage not yet credited is: what a client with
          nothing of its own in flight shows at that view (`hist`), less what
          it reports, less what it was credited since (`_coop_fresh`). Exact
          whatever the delay.
        - After a reset, relays for that object wait until every client has
          played it (or 1 s): played in one frame, the reset would come second
          and wipe the relay.
        - A hit reported from before a reset is still credited, and its loss
          goes to everyone, the hitter included (its own number lost it to the
          reset).
        - A kill reported by an object no longer listed is tallied what the
          enemy had left, not the teammates' share.
        - A damage pool (a gated boss part) is credited per client. One low
          for the room credited two players only the larger of their damage.
        - The death sound is kept from the killer only if its own reply shows
          the enemy at 0 or gone (with a teammate's hit still on its way, the
          enemy can die of a credit while that client still shows it alive).
        - A client that lists objects but never the ledger (no known build)
          is credited the old way and sent no relays (`RETAIL_LEDGER_BLIND`).
        - `BARSTEAK_COOP=0` turns it off; `=always` uses it from the first
          player (to run one real client on this path).
      - **After, MEASURED headless** (same tool, same rates):
        - Proxy, 2 clients (60 s): 0 of 23,320 damage lost (dealt more than
          450 ms before the enemy's death and not credited); no number rose
          under fire; 2000 HP mech 12 hits, 750 HP 6. The hits above 10 and 4
          are made while the teammate's last hits are on their way (one
          player alone: 10 and 4).
        - Straight, 2 clients: 0 lost; 10.5 and 4 hits; no rises.
        - A teammate's hit shows on the other client 160 ms after the server
          credits it through the proxy (p90 365), 130 ms straight: the way
          down and the client's own buffer.
        - 3 clients, the third arriving 4 s into the fight: 0 lost; 3 rises
          in all, the resets at the arrivals.
        - Tallies: each client's `mission_damage` is its own credited damage
          (22,980 / 20,900 of 31,680 / 30,580 dealt; the rest is overkill).
        - `hulk_normal` (WorldObjects) and `sc` (stage boss, pools): 0 lost,
          0 script errors. `hive`: 99.9% credited.
        - `state_credit_verify` 67/67: both hit at once; an older view; a
          relay not yet played; a refill to the published value; a hit across
          a reset; damage from elsewhere; a hit the enemy did not take; an
          arrival; a shared kill's tally; a pool with two players; an object
          that becomes a pool; a client that never lists the ledger.
      - **Still open / known limits:**
        - A hit in flight when a second player first arrives (the room
          switches rules) or when a reset reaches the client within one
          request interval (~50 ms) of it is lost, as before.
        - An enemy whose hit points keep rising (regeneration) is reset on
          every rise, as with one player.
        - The Elite Frozen Blight boss (hit points 1 between phases, a pool
          when 0): pre-existing, one player too, MEASURED with a synthetic
          client: a reply still showing its own hit points, read against the
          pool it has just become, credits about 1,000,000 (6 times in 75 s;
          the encounter caps what it takes, the tally does not). Co-op rooms
          now refuse that reply; one-player rooms are unchanged. Follow-up.
      - Tools: `coop_damage.py` (headless; `guests=N` joins a running server),
        `measure_coop.sh` (the real client driven by the clear suite plus one
        synthetic client), `coop_real.py` (reads the real client's `LAT_DMG`
        trace: every hit-point loss with its source). Launcher knob
        `BARSTEAK_SERVER_GUESTS` (server `--guests=N`: more connections under
        one-player rules).
    - Not mirrored yet: the Windows module and the browser extension (the
      death-delay hooks above). The co-op damage fix needs nothing mirrored.
45. **Crash on a repeated create, generators dying unhit, shot layers, no
    built-in SBPE** (USER-REPORTED/REQUESTED 2026-11-09, evening).
    - **The crash.** On Oracle the user's client aborted with "SubWorld.hh:108
      Duplicate object insertion: Obj(Key(1, 1999999))" (the lobby's spawn
      object), 0.14 s after another player left the lobby. Earlier,
      arthurlu's client dropped as the user left it.
      - VERIFIED fix: the client hooks ForeignSubWorld::handleCreate
        (0x100061a60). In BarSteak sessions it skips a create whose id the
        subworld already holds, and logs it.
      - The `spark` suite (18/18) checks this by sending the client a create of
        1999999. With `BARSTEAK_SKIP_HOOKS=create` it aborts exactly as on Oracle.
      - Server cause NOT reproduced: synthetic peers joining and leaving, with
        and without a 60-120 ms proxy, and arriving from Home first.
      - `publish_world` now falls back to a client's own diff and logs
        `STARBREAK_STREAM_RESYNC` if a shared-stream client's view is not the
        room's previous publication. No false positives in local runs.
    - **Generators.** FIXED: they died with no hits. A generator is published
      only while armed, so it comes back under the same id. A reply sent
      before the client had made it again omitted it. The earlier sighting
      made `_state` read that as this client's kill, and it credited all its
      HP.
      - `_state` now forgets seen/credit/absence entries for objects the
        paired request did not publish.
      - `state_credit_verify` passes 11/11. The assisted EGY boss clear
        passes in 128 s (20261109-183926-5418).
    - **Shot layers.** VERIFIED (BARSTEAK_LAYER_TRACE): enemies', other
      players' and server shot visuals now draw just behind the player. The
      player's own shots stay in front.
      - Layers: own shots -30002, the avatar -30000, other shots -29998
        (`Z_OTHER_SHOT`).
      - USER correction: "the player should only be below their own bullets".
    - **SBPE features removed** from the Godot/web game (USER-STATED: "There
      should be no built in zoom anywhere. No sbpe features built in.").
      - sbpe_features_enabled is always false; the native camera only; the
        window view only.
      - The zoom, map and camera-centering keys are gone.
      - The Graphics menu no longer has the Zoom, Camera and SBPE rows (UI
        capture checked).
      - Obsolete tests that check the removed features or the SBPE camera:
        map_zoom_verify, native_camera_zoom_verify, sbpe_visuals_verify,
        camera_drop_verify. The native-camera cases step only `_process`,
        never physics.
43. **Multiplayer rules** (USER-REQUESTED 2026-11-09, several messages). Both
    servers (`retail_game.gd` for the original client, `NetHub` for web) when
    multiplayer; Singleplayer unchanged unless stated.
    - **Star Cathedral**: starts shut with every pillar at 0/250; any player's
      keys fill them; the eighth full pillar opens it for 20 min (live
      rules). Original client: pillars carry the live `keyuse` reaction (the
      client's DEPOSIT tooltip, its own key count), the server spends its
      copy (`_retail_deposit`, `KeyDepository.record_deposit`). Web: new
      servers start at 0 (`EschatonState`; tests pass `--captured-depository`).
    - **Deposit spark**: each key sends the live `lobby.firework` (MEASURED,
      KEY capture: 8x8 at the pillar top, lifetime 1000, vel x -10352..9676,
      y -40000..-38637, yaccel 55), at Z -29998 so our Eschaton art does not
      hide it. VERIFIED: client trace shows it rise ~200 px and fall; visible
      in a capture.
    - **Keys as items**: `/give key <zone> [n]` drops key pickups; chests take
      `key <zone>` (`/spawn chest soidal key graveyard`). The five pillar keys
      the captures lack are synthesized from the recorded Temple of the Lost
      Key (`RetailCatalogue._install_keys`, types 10200+zone). VERIFIED in the
      client (pickup, `/keys` count, chest throws keys).
    - **Portals**: EFB and EFF take no key (`KeyDepository.KEYLESS_MISSIONS`);
      a shut keyed portal carries `keyuse`, so the client's MISSION tooltip
      shows "Use a / You must have a <zone> key to open this portal"; an
      emptied instance stays (frozen) while its portal is open and closes
      with it; full-run portals lead to the boss (`MULTIPLAYER_BOSSES_ONLY`,
      `NetHub.BOSSES_ONLY`; web tests pass `--full-runs`). Exception since
      2026-11-09 21:40: an admin's `/quick` (off at login) decides the
      portals that admin opens, and joiners of an open portal follow its
      entrance (`run_entrance`; `quick_portal_wire_check.py` 15/15). A full
      run's first floor loading on the Linux host is NOT yet checked.
    - **Homing**: the client runs its own HomeAction (DECOMPILED
      `PlayerCharacter::doInput`: 10000 ms, 0 in a safe world, none with
      nohome); the server now waits the same 10 s before moving the player
      Home (death or leaving the room cancels). VERIFIED: "Returning home in
      1.3" at 8.5 s, Home at 10 s. Singleplayer keeps the instant trip.
    - **Owner and kits**: `--owner-ips=` (the client's address,
      `StarBreakServer::get_address`): that player is admin and gets the
      owner's starting profile; everyone else the stock kit with empty Home
      chests; admin-only commands answer "Unknown command '/x'. Type /help."
      VERIFIED both ways in the client (owner 150 HP and own gear; others
      80 HP stock kit). SUPERSEDED 2026-11-11 for new characters (item 48):
      every newcomer now starts on the starting profile; the stock start
      stays behind BARSTEAK_STARTER=stock.
    - **Chests**: one-item and empty chests stay the server's own chest
      (the client shows one item as plain Loot); opening a server chest sends
      `interact.chest` (`_room_sound`, GeneralUpdate.playsound). The
      client's own chests already play it (BARSTEAK_SOUND_TRACE).
    - **/score**: sends ShowCharScore (new `StarBreakServer::send_char_score`,
      message 35) and the client opens its own score overlay (character,
      rank, bonuses, FINAL SCORE; VERIFIED in the client). The live formula
      is not recorded; ours is INFERRED (`retail_game.gd show_score`).
    - **Boss HP 1,000,000**: SBPE's enemy HP readout (`show_hp`, the `'`
      key) showed the damage pool. Objects that have shown real HP (the EFB
      boss's `max(1, required - damage)`) now keep showing it at 1 between
      phases. STILL POOLED (shown as ~1,000,000): true counters (the SC
      head's `1 - damage`), 1-HP placeholders that never had real HP (EGY
      Seekers; the EFB boss before its first hit if its template HP is 1),
      and Godot stage bosses past 0 HP (`receiver_pools`).
    - **Death** (USER-REQUESTED: "becomes a spark ... lose all ur gear ...
      create a new shell at the shell creating station ... below the shell
      storages"): the client shows the fallen shell's FINAL SCORE
      (ShowCharScore); the shell and everything on it are gone; the player is
      a Spark (Spark homing: 2 s, 0 in a safe world, any other key or HOME
      again cancels, DECOMPILED `Spark::doInput`); Sparks cannot take stored
      shells; the four screens under the Home bays (`home.bd1/2/3/5`) are the
      creation station (`retail_shell_station.gd`, CHARACTER interaction,
      Sparks only) and make a new shell of that class with its stock kit
      (Wildfire shotgun/frag/blast, Duskwing skein/aesc/warp, Ironclad
      sledge/kyeser/mantlet, Fabricator dancer/antiphon/macron). VERIFIED:
      `Verify Original Client.command spark` 9/9 with captures. Web
      multiplayer (Godot Net) still revives Sparks as before.
    Tests: `Verify Original Client.command portals` 20/20,
    `tools/key_rules_verify` 20/20, `chest_offer_verify` 11/11,
    `net_portal_rules_verify` 24/24. UI scripts `mp-depository.txt`,
    `mp-key-chest.txt`, `mp-homing.txt`, `mp-owner.txt`,
    `loot-chest-single.txt`. NOT RUN: the multi-process web Net tests.
42. **Ground items drawn above the player; chests per player** (USER-REPORTED
    "dropped items are invisible as in they have no icon"; USER-REQUESTED
    "items textures should be above the player", "the player texture should
    be above chest texture", and for multiplayer "items that drop are per
    player ... if something drops from a chest, when I pick it up, someone
    else can open the chest and pick up that item too"). Root cause: nothing
    was missing. The client's `Loot::Loot` (DECOMPILED 0x10004c690) sets Z -15
    and the sprite (`loot-*`, base pack, loaded) drew correctly, but drops
    land at the player's feet, so the avatar (and the Eschaton elevator door
    at spawn) covered them. The module's layering now puts Loot (vtable
    0x1001e83e0) at Z -30001, in front of players and behind shots (shots
    moved to -30002; the server's -30001 shot visuals are still read as
    shots), and the client's own Chest (vtable 0x1001e5380, from
    `Chest::Chest`) just behind players, in front of scenery. `BARSTEAK_LOOT_TRACE=1`
    logs each ground item once (id, position, Z, sprite).
    Loot ownership follows the client's own model. A CreateLoot makes a
    client-local object, and picking it up is that client's own report:
    - enemy drops: `spawn_loot` sends one copy to every player in the room
      (same loot for all, each picks up their own);
    - an item a player drops: `PlayerCharacter::dropItem` (DECOMPILED
      0x100026a50) creates the Loot in the dropper's client only, and our
      server never sends it to anyone, so nobody else can take it;
    - Godot-hosted boss/midboss chests (`mission_chest.gd`, `/spawn chest`):
      `retail_game.gd _offer_chest` now sends each player in the room,
      once each, the chest as one multi-item CreateLoot, which the client
      shows as its own Chest (`ClientWorld::handleCreateLoot`). A player who
      arrives while it lasts (45 s) gets theirs too. The Godot chest is no
      longer published or opened server-side. C++ full-run chests were
      already sent this way to every player in the world.
    VERIFIED in the original client (Singleplayer, UI scripts
    `research/tools/ui-scripts/loot-drops.txt` and `loot-chest.txt`): `/give`
    items visible over the player; `/spawn chest aesc soidal kunai` showed the
    client's chest with "Open Chest", opening threw all three items (traced),
    drawn over the player. NOT VERIFIED: two players at once (needs two client
    instances on one Multiplayer server).
41. **Passive recorder of everything a server sends** (USER-REQUESTED 11:30:
    "capture literally as much as possible" of official behaviour to
    reimplement it). `ServerConnection::doRead` hands every decrypted message
    to `MessageHandlers::run` from one call site (0x10008668c, DECOMPILED);
    that call now goes through the module's `dispatch`, which appends the
    message to `~/Library/Application Support/BarSteak/recordings/*.sbrec`
    (one file per connection) and calls the original. It sends and changes
    nothing. `BARSTEAK_RECORD`: `official` (default), `all` (our server too,
    for side-by-side diffs), `0`. Login/register/password responses, server
    changes (next server's key), account updates, port responses and purchases
    are recorded as length only. Compressed deltas (0x25 motion-compressed,
    0x26 compressed) are also stored as the client's own decoding
    (`deltaUtil::decode`, type 0x1025/0x1026). Decoder:
    `python3 -I research/tools/sbrec_decode.py [files]` → JSON lines + per-type
    summary (reference codec/schema; LZ4 CreateWorld). VERIFIED: title login +
    Singleplayer recording decoded with 0 errors (501 messages, CreateWorld 276
    objects, login response redacted); `BARSTEAK_RECORD_SELFTEST=1` in a Hive
    clear re-encoded 1,377 of our deltas with the client's own encoder and
    1,376 decoded identically through the recorder path (one differs, likely
    the encoder's rounding), no crash. OPEN: a real official recording (needs
    the user's own official play).
40. **Official play left exactly as shipped** (SAFETY, found 11:30). The
    module's hooks were active in official sessions too: every ~100 ms after a
    server message it sent BarSteak-only message types 128/129/132 (character,
    account, slots), 133 on interact, 134 on death, filtered rows out of the
    state acknowledgements (MT13), intercepted BarSteak chat commands, and its
    object-id visual rules could hide or recolour official objects. Every one is
    now limited to BarSteak sessions (`barsteak_session`, set only when
    Singleplayer/Multiplayer connects; official PLAY clears it). Official
    traffic was affected whenever the official servers were played through
    BarSteak's launchers or test copy before this fix (at least the 20 s
    accidental test join at 10:46). VERIFIED after the change: hub, commands,
    death 0 failures; Singleplayer join + chat.
39. **Launch through regular Steam or SBPE** (USER-REQUESTED 11:20). The
    pieces existed but were never connected: StarBreak (app 420790) had no
    Launch Options on any of the five local Steam accounts, and SBPE's
    `START_GAME.sh` injects only `sbpe-mac.dylib`. `Set Up Steam Launch.command`
    registers the launcher (`~/Library/Application Support/BarSteak/steam-launch.path`),
    hooks SBPE (backup `START_GAME.sh.before-barsteak`) and, only while Steam
    is quit, sets the launch option for the most recent account (VDF edit
    round-trip tested token-for-token on copies of all five settings files;
    a timestamped backup is kept). The launcher prefers the SBPE library its
    caller passes. VERIFIED: SBPE path end to end (test copy, isolated data).
    OPEN: the Steam launch option itself, until Steam is quit or it is pasted.
38. **Server stopped when a late joiner's world could not be encoded**
    (perf-profile finding, `dumb_wave`): a Godot-only `interactlabel` prop
    failed CreateWorld, the shared codec kept the error and the next message
    stopped the server. `_objects` strips `interactlabel`; an unencodable
    message or world now drops only that client and resets the codec
    (`STARBREAK_ENCODE_ERROR`).
37. **Mission portals and room lifetime** (USER-STATED 11:05/11:10). Each
    portal opening is a new mission instance (room keys `<map>#<n>`, run
    caches per instance). An open portal takes anyone without a key for
    4 minutes, 30 seconds once more than 10 have entered, at most 40 (the
    live `lobby.scportal` totaluses, MEASURED); on a multiplayer server
    (`--max-clients` > 1) opening costs one key of the mission's zone
    (`MISSION_ZONE`; Hive/midboss maps and the depository-opened Cathedral
    take none). Any room nobody has been in for 1 s is freed, a mission
    instance once none of its rooms has anyone (its portal closes with it).
    Eschaton's portals draw open while their portal takes players.
    VERIFIED: `Verify Original Client.command portals` 14/14.
    Web multiplayer (Godot Net, `NetHub`) follows the same rules since
    2026-11-09:
    - missions are instances `<portal>#<n>`, and `portals` tracks the open
      ones (`open_keys`);
    - a client says whether its own save holds the zone's key, and the hub
      tells only the player who actually opens a new instance to spend one
      (`Net._s2c_portal_key`), so a race to the same portal costs no key;
    - the mission→zone table moved to `KeyDepository.MISSION_ZONE` /
      `portal_zone`, which both servers share.

    VERIFIED (narrow fixture): `tools/net_portal_rules_verify.tscn` 22/22,
    `net_hub_queue_verify`, `room_transition_verify` 25/25. The end-to-end Net
    tests now give their players keys (`tools/net_test_keys.gd`). NOT YET RUN
    after this change: `research/tools/net_verify.sh` and the other
    multi-process Net tests.
36. **Training dummy credited the same damage 2–3 times**: its HP reset was a
    separate Delta the client shows ~150 ms late (item 33), so several state
    reports repeated the same lowered HP. It is now credited only below the
    lowest value already credited (per client, cleared on travel); no reset.
35. **Most fast hits did not flash** on other viewers: a new serial needed the
    flash level to rise by 0.05, which repeated hits inside one 132 ms flash
    never did. Every credited hit now bumps its sprites' serial.
34. **Instant hit flash, as the official client** (USER-REPORTED "damage is
    delayed"). The sprite's armor tag now carries its hurtbox link
    (`0xF1 | link16 | serial8`); the compatibility module flashes the linked
    sprite in the frame the client's own hit lands (hurtbox +0x118 changes) and
    treats the server's later serial as that same hit. VERIFIED: 25/25 hub hits
    flashed locally in the hit frame (`BARSTEAK_LATENCY_TRACE`).
33. **Why every server reaction lagged ~150–300 ms** (MEASURED with
    `BARSTEAK_LATENCY_PROBE`/`_TRACE`, wall-clock-aligned client and server
    traces). Hit → state report ~21 ms; server credit → flash publication
    median 71 ms (fixed: a credited hit publishes on the next frame, now
    ~17 ms); publication → screen ~130–140 ms. DECOMPILED: the client plays the
    server's world behind its newest update by `ClientWorld+0x514`, 150 ms at
    creation (`ClientWorld` ctor), +1 ms per frame that runs out of server time
    up to 250, never lowered (`addTimePasses` 0x100015a30, throttle in
    `internalUpdate`/`doThrottledUpdate` 0x100016e50: 0.8×–1.7× speed bands).
    On our servers the module now lowers it to 40 ms and lets it fall back
    1 ms/100 ms after 2 s without running out (`BARSTEAK_SERVER_BUFFER_MS`,
    -1 = off); the client still raises it on its own. Hit → server flash on
    screen: median 184–327 ms before, 50 ms after; buffer held at 40 ms in Hive
    combat; motion stalls unchanged (48% vs 49.6% baseline, `BARSTEAK_MOTION_PROBE`).
32. **Built-in SBPE features removed from the original-client path**
    (USER-STATED 2026-11-09: they come with the actual SBPE). The compatibility
    module no longer draws health numbers (`draw_object`, number textures,
    the `numbers` control); `/numbers` now answers that SBPE provides them,
    and the server no longer stores the setting. The Godot client's own
    optional SBPE-style HUD (DPS counter, readouts) is untouched: the real
    SBPE cannot attach to the Godot client.
31. **Draw order made explicit** (USER-REPORTED: the player must be on top of
    everything, shots on top of players). Shots (anything dealing damage
    without HP, both sides, plus the server's Godot shot visuals) are
    frontmost, then player avatars, then the player's own constructs; every
    other object is now clamped behind the players instead of keeping its
    own depth. Health numbers on pooled bosses (which would have shown the
    1,000,000 pool) went with the SBPE removal.
30. **Handoff test debts D22–D24 closed.**
    - D22: the rolling-DPS window kept a sample exactly 1 s old for an extra
      frame (float clock sum); `dps_counter.gd` now compares with a 1 µs
      tolerance. `command_hud_verify` 20/20 (was 19/20).
    - D23: nine encounter adapters build `Controller.new(self, ...)`, a
      RefCounted cycle that leaked every closed mission (adapter, controller,
      RNGs). `MissionAdapter.dispose()` (overridden by `full_run.gd` for its
      nested encounter) is called when a `WorldHost` is freed.
      `quick_mode_verify` 94/94 with no leaked objects at exit (was 8).
    - D24: `quick_mode_net_verify` predated hosting through a separate
      dedicated-server process with mission workers: it read the host
      process's in-process mission table and sent notes to peer 1 (now the
      server). It now checks what a client sees (open missions, where it
      arrives) and passes notes through marker files. Host 12/12, friend
      12/12.
29. **Two travels in quick succession dropped the client** ("Message arrived
    before its load phase"): a travel started while the client was still
    loading the previous room left that room's "art loaded" (22) / "world
    created" (11) replies in flight. The C++ server now counts outstanding
    LoadPVid/CreateWorld requests and advances only on the latest reply.
    Seen when a death returned the player to Eschaton and the next room was
    entered at once. (`native/SConstruct` also gained `out_dir=` so the
    library can be rebuilt into a staging folder and swapped in atomically
    while a server is running.)
28. **Godot-driven enemies did not flash white when hit** — their hits land
    on a separate invisible hurtbox, so the client's own flash never reached
    the visible sprites. Each such sprite now carries a hit serial in its
    visual-only `armor` field (tag `0xF1`); the compatibility module draws
    Godot's `HitFlash` curve (132 ms, additive white) when it changes.
27. **Godot-driven enemies could not hurt a native player** (user-reported
    again after R35): the server's stand-in for the native player
    (`retail_player.gd`) refused all damage, assuming the client applies every
    hit. That holds only for exported shots and encounter (pack) enemies; the
    Hive, Graveyards, Star Cathedral and Godot-built runs hurt the player with
    Godot melee/contact/beam/blast hits, which were dropped. They now reach the
    client's own `PlayerCharacter::doDamage` (armour, crits, pierce, god mode,
    `/nohit`, hurt invulnerability), one per 1.5 s as for Godot remote players.
    `harm` suite: an ordinary player beside enemies now dies in the Hive (8 s),
    Elite Graveyard (8 s), Star Cathedral (18 s) and Graveyard (10 s).
26. **Enemies the client killed before ever reporting them were never
    credited** — the state reply has no destroyed list; it lists every live
    server object, so a kill shows as absence. The server compared HP only
    for objects it had already seen in a reply, so an enemy shot as it
    arrived (Dumbacon telepad robots) vanished client-side while its
    encounter waited forever. Three consecutive absences of an enemy that
    dies at 0 HP on the client (`removetype` bit 1, no lifetime) now count
    as that kill.
25. **Enemies arriving from beyond the room edge vanished client-side** —
    the original client deletes a `boundsworld` object outside its world
    bounds, including one created there. Encounters bring enemies in from
    beyond the edge (the City's jetpack troopers and descending Grand
    Overseer with its claws); the client deleted them while the encounter
    waited for them to die, so the City boss could never finish natively
    (traced with `BARSTEAK_DEBUG_FEEDBACK=1`: the client's state replies
    lacked exactly those objects; its `writeState` lists every object, no
    cap — MEASURED). Damageable encounter enemies are now published with
    `boundsworld: false`; the encounter already owns their lifetime.
24. **Client crash entering the Star Cathedral run's boss room** — the room's
    decoration (from the run's data) uses `scboss.*` art while the server
    sent the run's `sc` pack; the client aborts on a missing decoration vid
    (`ScatterMovingGraphic: Invalid vid: scboss.thunder`). The art pack now
    follows the decoration whenever it uses `scboss` art.
23. **No way out after the Elite Graveyard boss** — only portals named
    `*ExitPortal` were routed to Eschaton; the Graveyard's `EgyVictoryPortal`
    fell through to emitting its local-player signal, so a native player
    could not leave. Every `Room.EXIT_PORTALS` name now leads to Eschaton,
    and with `/rapid` on a boss room's portal starts the next round, as
    `Room._use_copied_exit_portal` does in Godot.
22. **Dumbacon stuck at 1 HP** — its client HP was "all gates minus all
    damage", so overflow from the first attack windows drove it to the floor
    of 1 while later gates were still owed; a 1-HP object can report only 1
    damage per hit natively. The HP now counts each stage's damage only up to
    its gate (`dumb_boss.gd _boss_hitpoints`, mirrored in the full run's
    C++ port `fullrun_dumb_boss.cpp boss_hitpoints`), so it always covers what
    is still required. This also changes the Godot readout to the same value.
21. **Star Cathedral could not be won through the original client** — a
    stage ends only on a hit after both its health is spent and its timer has
    run out (`SCArena.NEEDS_ONE_MORE_HIT`). Once the head's stage readout
    reached 0 the server stopped exporting it (it exported receivers with
    HP > 0 only), so that hit could never land and the fight stayed in stage
    1 forever. While a stage boss waits in overflow it is now exported with
    the same damage pool as gated bosses and every hit reaches
    `SCBoss.take_damage`.
20. **Hits on ownerless objects were discarded** — MEASURED in
    `MapInfo::calculateTypeDesc`: any object with hitpoints is
    PLAYER_DAMAGEABLE unless `ownertype` is 1 (a player's own). Many retail
    objects carry no ownertype (the Dumbacon boss shield, the Elite Graveyard
    conduits), but the server credited native damage only for `ownertype 2`,
    so the Dumbacon boss could never lose HP through the original client.
    The server now credits anything not player-owned, as the client does.
19. **Walk-in exits never moved the player** (Fungus Cave boss): a trigger
    object told the encounter it was entered but not by whom, so
    `leave_mission()` used whoever had last pressed interact (nobody, or in
    Godot multiplayer possibly another player). `WorldObject._check_trigger`
    now passes the player to `WorldHost.on_trigger`.
18. **Elite Fungus Cave run travel crash** — the Godot-built run has no exported
    map file; it now uses the cave's art (`cave`), as the other Elite runs use
    their base zone's.

## Shared-server additions, evening of 2026-11-09

All USER-REQUESTED or USER-REPORTED that evening. "Wire" means the synthetic
protocol client (`research/tools/perf/starbreak_perf_client.py`); none of
these has been watched in a real client yet unless it says so.

- **Enemy armour was missing** ("Mechs don't seem to have armor in the sim
  like they should"). DECOMPILED `WorldObject::doDamage` (0x1000592a0, Mac
  1.14.6): invulnerable -> 0; else, not a crit, pierce <= 99 and ARMOR (+0x7c)
  > 0 -> `damage * (100 - (100 - pierce) * armor / 100) / 100`, at least 1,
  `armormitigated` set. That is `DamageRules.apply_object_armor`. The client
  works out its own hits and the server credits the reported HP drop with
  pierce 100, so armour exists only if the published object carries it. A
  Godot receiver's invisible hurtbox (ids 3500000+) carried none.
  `retail_game.gd _capture_receiver` now adds `armor` from
  `receiver_armor()` (`readout_armor()` or `armor()`): mechs 75, drones 50,
  Star Cathedral head 50 / Elite 75. The visual-only sprites (3000000..3499999)
  keep using that field as the module's `0xF1` tag; the module reads the tag
  only for sprite ids. Wire: egy, 3 hurtboxes `maxhp=2000 armor=75`.
  Consequence: these enemies now take as long through the original client as
  in Godot (the SC head about twice as long as before).
- **Factions were forgotten at every restart** ("make the server keep track
  of factions"). The hosted unit runs `--no-persistence --profiles=<folder>`
  with neither `--factions` nor `--profile`, which left
  `retail_social.gd store_path` empty. With `--profiles` the store is now
  `factions.json` beside that folder; the server prints
  `RETAIL_FACTIONS <count> from <path>` (or `RETAIL_FACTIONS memory only…`)
  at start. `research/tools/starbreak_faction_store_verify.py`: the unit's
  flags, register + invite, SIGKILL, restart, members/roster/faction chat
  intact (11/11). Factions registered on the hosted server before this
  reached it are gone.
- **Boss-defeat callouts** (`research/docs/CALLOUT_TRACKER.md`;
  `retail_game.gd callout_zone/callout_text/_call_out/_boss_defeated`): one
  line a mission, chat type 3, performer drawn by damage squared, Callouts
  boost (stat 59, subtype 8) for a shell. `game/tools/callout_verify.tscn`
  34/34; wire `city_boss`: both players got exactly one line and one boost.
- **A boss's portal closes when the boss falls** (`_close_boss_portal`, log
  `RETAIL_PORTAL_CLOSED <map> #<n> boss`): players inside stay; the next
  `/map` or key opens a fresh instance. Wire: a third player opened `#2`.
- **Admin tools** (`research/docs/CHAT_ADMIN_COMMANDS.md`): `/opensc` (alias
  `/fillkeys`) fills the Key Depository and opens the Star Cathedral,
  `/closesc` undoes it, `/kill` strikes everything in the admin's mission
  room twice a second until the boss falls, `/kill off`, the admin leaves, or
  10 minutes (a single strike cannot finish an encounter that keeps retail's
  minimum-time HP floors: the Elite city boss took 199 s). A regular player
  gets `Unknown command '/<name>'. Type /help.` for all of them.
- **Draw order** (`native/client/retail_menu.cpp`): `Z_PLAYER -30000`,
  `Z_PLAYER_OWNED -29999`, `Z_PEER -29998`, `Z_BEHIND_PLAYERS -29997`
  (other players' shots and constructs), so the own avatar draws over other
  players; hit numbers are hooked to `Z_HIT_NUMBER -30020`, in front of
  everything in the scene; server shot art is published at `SHOT_ART_Z -29`.
  Built and installed in the prepared app and mirrored into the Windows DLL
  (offline checks only). NOT seen on screen; needs a game relaunch.

- **Windows SBPE readouts** (USER-REPORTED: no HP on EGY mobs or the dummy,
  no portal or key counts on Windows SBPE): hurtbox, pillar and portal
  target rows now name their art's vid and open portals carry
  `numused`/`totaluses` 40; details in `research/docs/WINDOWS_CLIENT_PORT.md`.
  Wire check `research/tools/wire/sbpe_vid_wire_check.py` passes. Not
  deployed; not seen in a Windows client.

- **Star Cathedral run: generator door / midboss exit refused**
  (USER-REPORTED 2026-11-10: "someitmes u cant go into generator room or
  leave the boss room"). The map was the Cathedral run, not the Graveyard.
  MEASURED on Oracle, `sc_run #4` (03:48-03:53 UTC): player 4 stood at
  mid_jump's core door pressing INTERACT (status 03:52:41) after leaving and
  re-entering mid_jump; player 3 stood inside mid_hive's closed exit
  (status 03:51:41) after coming back from gen_3; both homed. Cause: every
  room of a mission instance is its own Room with its own run cursor
  (`WorldRunState.current`), moved by each departure and never reset;
  `FullRun._travel` checked a door's gate for the room's own role, then
  `WorldRunState.move()` checked it again against the cursor's room, so a
  `mid_cleared` door (core door into a generator, a midboss room's
  `sc.cdoor` exit) refused once anyone had left that room before. Fixed:
  `move(link, from_role)`, called with the room's role (`full_run.gd`,
  `full_run_return.gd`). Also: admin `/kill` struck every published object
  and removed a midboss room's doors (`kill_enemies` now strikes only
  `is_damageable()` objects). Wire check
  `research/tools/wire/sc_gen_door_wire_check.py` (port 53191): fails
  before, passes after. Not deployed; not seen in a real client.

- **The standalone Hive's exit had to be pressed** (USER-REPORTED
  2026-11-10: "The door to exit hive wants me to interact for some
  reason... I should just be able to walk throuhg"; Oracle 05:34-05:35 UTC,
  `hive #4`, the owner left by other means). `Room._on_hive_died` puts
  `HiveExitPortal` over the Hive's left door, and `_capture_children`
  published it as an "Enter Eschaton" interact target. The live Hive is a
  Cathedral room left by walking through its doors (the run's non-core
  doors are walk-in boundaries). `retail_game.gd` `WALK_IN_EXITS` /
  `_walk_in_exits()`: that exit is now published with no prompt
  (`interact 0`, no description), and a player whose feet walk into it,
  having been outside it first, goes to Eschaton (`RETAIL_WALK_IN` log
  line; /rapid still restarts). Original-client path only; Godot keeps its
  interact portal. The Hive's door sprites (left `sc.ccoredoor`, right
  `sc.cdoor` where players arrive) are decoration and lead nowhere. Wire
  check: same file, step 5.

## Development tools added

- Frame capture: `BARSTEAK_CAPTURE_DIR` (+ `BARSTEAK_CAPTURE_EVERY_MS`), the
  client's own back buffer before swap, plus a `.camera` sidecar.
- `game/tools/native_view_reference.tscn` + `research/tools/native_view_compare.py`:
  Godot render of the same rectangle and a side-by-side diff.
- UI automation: `BARSTEAK_UI_SCRIPT` (keys, clicks, text, focus, resize,
  fullscreen, minimize, capture, stop-server, quit) and
  `Verify Original Client.command ui <script>`; scripts in `research/tools/ui-scripts/`.
- Suites: `view`, `death`, `commands`, `hub`, `clear` (see below), `ui`.
- `BARSTEAK_MOTION_PROBE` (per-frame sprite motion stats), `BARSTEAK_ATLAS_PROBE=<pack>`
  (draws a pack's pages), `BARSTEAK_SKIP_HOOKS` (bisection), `BARSTEAK_MENU_DEBUG`.

## Verification results this session

| Check | Result |
|---|---|
| bridge | 19/19 (final code, 08:38) |
| weapons (fresh world per case) | 113/113 cases (final code, 08:43) |
| death | 17/17 checks (final code, 08:39) |
| commands | 74/74 (final code, 08:39) |
| hub (Eschaton dummy + fixtures) | 3/3 (final code; the check's own placement was fixed) |
| lifecycle UI script | all 25 states reached, no crash |
| SBPE + BarSteak | both fully installed; Singleplayer works |
| map clear sweep | see `## Map clear sweep` |
| callout_verify (evening) | 34/34 |
| key_depository_verify / key_rules_verify | 68/68, 28/28 |
| net_portal_rules_verify / room_instances_verify | 30/30, 55/55 |
| starbreak_social_verify.py | 27/27 (the admin-only refusal now expects "Unknown command") |
| starbreak_faction_store_verify.py | 11/11 |
| wire: `/kill` + callout + portal close on `city_boss` | PASS, no script errors |
| wire: mech hurtbox armour on `egy` | 3 x `maxhp=2000 armor=75` |
| chat_commands_verify | 126/132: three equipment counts are one higher than the test expects, and three Godot chat-UI boss-line checks see `<name> was granted keys!` as a second message. `chat_commands_verify.gd` is unchanged since October and none of these touch the files edited that evening; not investigated. |

Note: Wildfire grenade throws fail after the test-only `verify-place` teleport
(`setAttached(null)` + position write) but work from the natural arrival on the
same pad; ordinary play never teleports.

## Map clear sweep

Filled from `Verify Original Client.command clear` (assisted: admin
invulnerability + placement beside the target; native weapon path; switches
used like a player). It shows each encounter can be *completed* natively, not
that an unassisted solo clear is easy.

Assist: admin invulnerability, placement beside the target with a clear
line of fire, and (batch 3 onward) the main weapon with +300% damage and
100% armour pierce as item stat boosts the client applies itself. "Won +
exit" means the encounter reported its win and the driver then left through
the room's own exit and arrived in Eschaton. Evidence: `builds/verification/
native-play/20261109-*` (`verification.json`, `captures/clear-*.bmp`, the
`-after` frames show the original MISSION COMPLETE overlay).

| Map | Result | Notes |
|---|---|---|
| hive | VERIFIED (cleared) | earlier run, ~64 s |
| hive_elite | VERIFIED (exit portal) | 59 s |
| hulk_normal (Graveyard) | VERIFIED (exit portal) | 109 s |
| egy (Elite Graveyard) | VERIFIED (exit portal) | 112 s |
| ice_mid, forest_mid, city_mid, dumb_mid, jungle_mid | VERIFIED (room cleared) | 16–109 s; exit not exercised |
| sc_patriarch | VERIFIED (cleared, door opens) | 23 s |
| hulk_mid (Elite Graveyard Mid) | VERIFIED (won + exit) | needed the encounter-owned HP fix |
| sc_bonesaw | VERIFIED (won + exit) | 84 s; same fix |
| ice_boss (Elite Frozen Blight) | VERIFIED (won + exit) | 148 s; needed the damage-pool fix |
| forest_boss | VERIFIED (won + exit) | 128 s |
| jungle_boss | VERIFIED (won + exit) | |
| cave_boss (Fungus Cave) | VERIFIED (won + exit) | 85 s; the walk-in exit needed the trigger fix |
| lab_mid (Elite Temple of the Lost Mid) | VERIFIED (won + exit) | 128 s |
| lab_hard (Zomputer) | VERIFIED (won + exit portal) | 309 s; five phases, each later one needs 40 000 damage and 60 s |
| dumb_boss (Dumbacon) | VERIFIED (won + exit) | needed items 20 and 22 (ownerless boss; 1-HP floor) |
| sc (Star Cathedral) | VERIFIED (won + exit portal) | first native win; needed the stage-overflow fix (item 21) |
| sc_boss_elite (Elite Star Cathedral) | VERIFIED (won + exit portal) | first native win; same fix |
| efb_run boss room (Elite Frozen Blight run) | VERIFIED (won + exit portal) | 152 s |
| eff_run boss room (Elite Forest Fortress run) | VERIFIED (won + exit portal) | 129 s |
| eub_run boss room (Elite Dumbacon run) | VERIFIED (won + exit portal) | needed item 22 in the C++ port too |
| est_run boss room (Elite Sunken Temple run) | VERIFIED (won + exit portal) | |
| egy_run boss room (Elite Graveyard run) | VERIFIED (won + exit portal) | needed item 23 |
| etl_run boss room (Elite Temple of the Lost run) | VERIFIED (won + exit portal) | 314 s |
| sc_run boss room (Star Cathedral run) | VERIFIED (won + exit portal) | 382 s; needed item 24 (crash on entry) and the head-counter pool (item 16) |
| efc_run boss room (Elite Fungus Cave run) | VERIFIED (won + exit via the run's exit room) | 94 s; the boss pit leads to `efc_run@exit`, whose portal leads to Eschaton |
| city_boss (Elite Vanquished boss) | VERIFIED (won + exit) | 217 s; needed item 25 (enemies arriving from beyond the room edge were deleted by the client) |
| dumb_normal_wave | VERIFIED (won + exit) | 58 s; needed item 26 (robots the client killed before ever reporting them) |

## Still open (updated 10:20)

- Evening additions: nothing in `## Shared-server additions` has been seen
  in a real client (own avatar over peers, hit numbers over boss parts,
  callout line, `/kill`, armour mitigation numbers). The Mac installer has
  not been rebuilt with the current module. Server shot art at z -29 was not
  observed on the wire (no shot art appeared in the 30 s sample).
- Full runs room by room: every run's boss room is verified; the walk through
  all rooms of all eight runs is in progress (only `eff_run` was walked
  before). Door travel, EUB telepads, EGY colour switches and the SC boss
  warp are exercised there.
- R30 smooth motion: the motion probe exists; the measurement has not run.
  A separate session is profiling server CPU/bandwidth per room.
- R34 broad layer audit, R05 all portals, R36 Hive from Eschaton vs the SC
  run's Hive (`sc_hive`, a separate C++ encounter): need side-by-side
  captures.
- R06 Star Cathedral opening on a fresh profile, R07 no fake pickups on
  travel (`research/tools/ui-scripts/travel-pickups.txt` written, not run),
  R14 Finder launch of the normal app.
- Save persistence across restarts and old-save migration on a copy: waiting
  for the compact-save change (separate session) to land.
- Full-run content gaps from the recordings (EFF Trooper room, EFB thin
  rooms, repeats, EUB route weights, missing ETL/EFB enemies) and the EGY
  run's Python bridge: separate sessions.
- Steam: confirm that Steam for Mac honours the `%command%` launch wrapper
  (needs the user's one-time Launch Options entry).
- Peer projectile replication, authoritative server, Oracle deployment;
  Windows client runtime untested; Web exports do not use the Mac dylib.
- `/bot` native teammates: dropped at the user's request.
- Development tool added: `game/tools/sprite_effects_survey.tscn` (counts
  additive/tinted sprites per room; only the Hive's floor mist is additive
  at room start).
