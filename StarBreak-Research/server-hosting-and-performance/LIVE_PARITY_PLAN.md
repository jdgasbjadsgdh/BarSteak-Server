# Live parity plan: make our server behave and feel like the real StarBreak

USER-REQUESTED 2026-11-10: "make the server behaviour and game feel exactly the
same as real starbraek. Brainstorm how to do this as good as possible, then
implement."

Evidence labels as elsewhere: MEASURED (recorded or timed), DECOMPILED (Mac
1.14.6 client, read-only), INFERRED (reasoned, not checked), USER-REPORTED.

## 1. Options considered

| Approach | Strength | Weakness | Verdict |
|---|---|---|---|
| A. Fix what players report, one bug at a time | Hits what the user notices | Only finds what someone sees; no way to know what is left; regressions invisible | keep for user reports, not as the method |
| B. Port more of the client/server by disassembly | Exact rules | The server binary is not available; the client shows only the client half; slow | use to explain a difference, not to find it |
| C. Replay the reference worker transcripts (`fullrun` parity) | Already exact for the ported kernels | Proves we match the *reference worker*, not the live server, and says nothing about what our Godot/`retail_game` layer does to the kernel's output on the wire | keep as the kernel's regression test |
| **D. Measurement-driven wire parity** (chosen) | Compares what the *client actually receives* from live vs from us, in the same situations; finds unknown differences; gives a number to re-measure after a fix | Needs live recordings of each situation; rooms are never identical, so it compares *behaviour per object type*, not frame by frame | **the method** |
| E. Side-by-side video | Catches visual feel | Manual, unquantified, needs the user's game | for final checks only |

D is chosen because both halves already exist and were never put together:
~3 GB of the user's own recordings of official play (SBPE elite/KEY recorder,
`~/Downloads/SBPE-Mac-Windows-Parity/{efb,efc,eff,etl,eub,evq,key}_captures`,
250 sessions: every message the official server sent, stamped on arrival) and a
synthetic native-protocol client that can drive our real server process
(`research/tools/perf/starbreak_perf_client.py`).

## 2. The harness (`research/tools/parity/`)

- `parity_signature.py`: one accumulator fed with (time, decoded message) from
  either side; field names normalized (our reference codec's `objid_` -> `objid`).
  It measures the **server world only** (other players' relayed worlds belong to
  the peer-shots-and-lag work):
  - tick and cadence: `Delta.worldupdate.dt`, arrival gaps, state requests;
  - per-second rates of every update kind (moveto, MOVE, FACING, POSE,
    ANIMPROPS, HITPOINTS, playsound, create, destroy, damage, loot);
  - **per object type (vid)**: create props (presence and usual value: size,
    damage, hitpoints, removetype, blocktype, lifetime...), motion (moveto per
    second alive, MOVE per object, moveto cadence), poses and how long each is
    held, sounds and their delay after the create, children (shots, via
    `creatorid`), destroy reason and life time, whether HP is ever published.
- `live_signature.py --map efb|efc|eff|etl|eub|evq|key`: reads the recorder
  captures (read-only) -> `data/live_<map>.json`.
- `our_capture.py --map efb_run --roles ...`: starts our headless server
  (`res://server/starbreak_server.tscn`, own port), connects one synthetic
  client, travels room by room (`/map run@role@default`) and in each room acts
  like a player in a fight (stands next to the nearest hostile with hitpoints,
  reports damage on that one only) so the AI has someone to react to.
  -> `ours_<map>.json` (+ optional raw decoded stream).
- `parity_report.py`: diffs live vs ours per map and per vid and ranks every
  difference: feel weight (INFERRED, table in the script) x size x how often
  the live game shows that type.

Limits (stated in every report): the rooms are not the same rooms; the live
player fought, ours stands and reports damage; the live arrival times are the
client's dispatch frames (quantized ~17-21 ms) while ours are socket reads;
our server shares this Mac with other sessions' servers (load ~9), which can
stretch our tick.

## 3. Ranking: what a player notices (feel order)

1. **Responsiveness of their own actions**: hit flash, damage numbers, hit to
   death, own HP and invulnerability (mostly client-side; the server's part is
   done: enemy-death-delay, post-hit-invuln, hit flash item 34).
2. **Enemy shots**: where they are, how smoothly they fly, the sound they make
   when fired, how they end. Dodging is the game.
3. **Enemy behaviour timings**: attack telegraphs (poses), aiming (turrets
   turning), attack rates (shots per minute), walking cadence.
4. **Sounds**: every server-sent sound (shots, jumps, spawns, bosses).
5. **Other players**: motion, shots, damage (other sessions own these).
6. **Deaths and removal**: destroy reason (picks the destroy clip), life times.
7. **Numbers**: HP at create, damage values, the server never re-publishing HP.
8. **Flow**: portals, keys, death/respawn, loot, chat/callouts (KEY captures,
   CALLOUT_TRACKER, MISSION_DROPS).
9. **Bandwidth/props**: props the live server never sends (client defaults).

## 4. First report (2026-11-10): what differs, MEASURED

See `research/docs/LIVE_PARITY_REPORT.md` (generated) for the tables. The
top differences on the full runs we host (EFB/ETL/EUB measured), from two
causes: (a) our `retail_game` publishes a run's rooms by diffing object
snapshots, which lost the kernels' *events* (sounds, destroy reasons, laws);
(b) the kernels themselves (C++ ports of the r4 reference worker, not of the
live server) differ from live in places (shot motion, turret aim, poses):

1. **Server-sent sounds never reach the original client.** The kernels emit
   them (`ice.genshard`, `ice.genspine`, `ice.genrang`, `ice.genaxe`,
   `lab.bullet`, `dumb.lasergen` ...); `full_run.gd` played them inside Godot
   only. Live: every such shot's create carries an ObjectUpdate.playsound at
   offset 0 (e.g. 243 of 263 `ice.shard`). Ours: 0 playsounds in the whole
   server world. (cause a)
2. **Some enemy shots are streamed, not flown.** Per type, live either
   streams a shot's positions (most ETL/EUB bullets: 10-18 move-tos a second)
   or creates it with ONE MOVE law and never sends its position (`ice.spine`,
   `ice.shard`, `ice.mrang`, `ice.fhead`, `dumb.rocketbullet`: 1.00 MOVE per
   shot, 0 moveto). Ours dropped every law (`_objects`: `erase("move")`, cause
   a) and the EFB kernel steps its shots itself (`Projectiles`, cause b), so
   they reach the client as 8-19 move-tos a second, drawn in straight segments
   behind its buffer (gaps up to 460 ms MEASURED on one `ice.spine`).
3. **No `creatorid`** on created objects (live sends the creator on every
   shot); **every destroy is reason 1 INTERNAL** (cause a) (live: 5 BLOCKED / 6 LIFETIME
   for shots, 2 HITPOINTS for removetype-0 enemies); the client picks a
   destroy clip by reason (ClientAnim.for_destroy: ANIM_DESTROY + reason).
4. **Turrets do not track** (`ice.iturret` FACING 3.5/s alive live, ~0 ours;
   cause b: the EFB kernel sets a turret's facing only when it fires, every
   2.2 s, `ExplorationEnemies::weapon`), and throwers never take their attack
   pose (live pose 4 on each throw; our client may also have been out of their
   range: confirm with targeted runs).
5. Smaller: our server re-publishes enemy HP (solo own damage is already
   hidden by `_own_credit`; the live server never sends HITPOINTS for enemies),
   5 extra create props (`draw`, `decorate`, `boundsworld`, `knockback`,
   `isinternal` = client defaults, bandwidth only), tick jitter (dt 33/66 next
   to 50; live 50-56).

## 5. Phase 2: what was fixed, measured before/after

Kill switch for all three: `BARSTEAK_KERNEL_EVENTS=0` (the publication before
2026-11-10). Before = that switch on; after = a macOS debug library with
`set_world_events` built to a scratch folder and tested through an overlay
project. Another session's rebuild installed macOS debug + release libraries
containing it into game/bin at 23:17; the wire check passes on those too.
Windows and web libraries still need a rebuild; Oracle builds its own on a
plain `deploy.sh`. Older libraries keep working (destroy reason stays 1). Same seed, same rooms (EFB: all 7
roles; ETL: entry, mid, boss; EUB: entry, boss), 30-40 s per room, synthetic
client engaging. Data: `research/tools/parity/data/ours/{before,after}_*.json`,
findings `findings_{before,after}.json`, diff `compare_runs.py`.

| Fix | Files | Before | After |
|---|---|---|---|
| 1. Mission/kernel sounds reach the original client: ObjectUpdate.playsound on the object, sent right after the publication that creates it (GeneralUpdate with position if the object is gone); one copy per name per publication, none within 100 ms of the same Godot-side `_room_sound` | `world_host.gd` (`server_sound_sink`), `full_run.gd` (playsound -> `_host.sound(id, ...)`), `retail_game.gd` (`_host_sound`, `_flush_host_sounds`) | 0 playsounds in the server world (EFB, ETL, EUB) | 0.63 / 2.36 / 0.76 per second; 5-7 ms after the create (wire check: all 16 within 60 ms); `missing_sound` findings 32 -> 10 (score 2120 -> 387): ice.genshard/genspine/genrang/genaxe/genball, ice.crossseed/crossx, ice.msswing, lab.bullet/bbullet/thumper/pogo/seekerc/epmove/pulsecharge/bulkhead/rapidattacktell, dumb.lasergen/shrapnelgen/boundinggen/rocketgen/shieldwallgen |
| 2. A law the mission hands an object at its creation (Properties.move, not a "to" step) is flown by the client. With `StarBreakServer.flies_client_laws` (EFF-lag session, 2026-11-10): the object's live law and current position are published, `property_changes` sends no positions for it, a later non-"to" law is one MOVE (as live), a "to" or a placement streams positions after one stopping move-to; late joiners get the current position and speed. Older libraries: law sent once, position held at its start | `retail_game.gd` (`_client_law`, `_live_law` in `_objects`), `world_host.gd` (`set_props` marks "placed"), `starbreak_server.cpp` (`property_changes`, `client_law`) | every law dropped, every position streamed; EFF boss rocks 2,570-2,960 move-tos/s, 44-51 KiB/s | `dumb.rocketbullet` as live (1 MOVE, 0 positions); EFF boss rocks as live (create + MOVE, one MOVE at the speed-up, 0 positions): 0 move-tos/s, 1.6-2.0 KiB/s; a client joining 8 s later sees 164 rocks within 2 px of the first. Objects whose law the kernel then replaces with a "to" (mites, lab.zombieseed) fall back to positions. The EFB/ETL/EUB kernels stream most shots themselves (see 6) |
| 3. Destroy reasons: the object's own reason instead of 1 INTERNAL (client: destroy clip ANIM_DESTROY + reason, `<soundprefix>death` on HITPOINTS) | `starbreak_server.cpp/.h` (`set_world_events`, `encode_world_delta`), `world_host.gd` (`removed_reasons`), `retail_game.gd` (`_destroy_reasons`) | reasons {1: 860 / 298 / 317} | EFB {6: 755, 5: 204, 2: 54, 1: 22}, ETL {5: 329, 6: 24, 2: 13, 1: 47}, EUB {5: 292, 6: 34, 2: 14}; `death` findings 26 -> 20 (score 1541 -> 578) |

All findings: 205 -> 179, total score 8523 -> 5953 (rooms and enemy mix vary
run to run, so some findings come and go as noise; the table above counts
only what the fixes touch).

Tests:
- `research/tools/wire/kernel_events_wire_check.py ROOT OUT --ab` (real server
  + synthetic client, Elite Frozen Blight entry): sounds on their objects
  within 60 ms, no hit/death sound the client plays itself, destroy reasons,
  no positions for client-flown laws, and with the switch off none of it.
  PASS on the staged library (reasons are reported as a skip on a library
  without `set_world_events`).
- `game/tools/efb_run_game_verify.tscn` (Godot singleplayer path through the
  same `full_run.gd`/`WorldHost`): 22/22, no script errors.

## 6. Remaining differences, ranked (LIVE_PARITY_REPORT.md), and where they live

Nearly everything left is in the **kernels** (C++ ports of the r4 reference
worker, `native/src/fullrun_*_live.cpp`), whose wire output must still replay
the r4 transcripts; game-only changes go behind their existing `game_rules`
flag, as earlier MEASURED fixes did.

1. **EFB shots streamed instead of flown** (ice.spine, ice.shard, ice.mrang,
   ice.fhead, ice.crossseed: live 1 MOVE per shot, 0 positions; ours 8-19
   positions a second): `Projectiles::spawn` gives `zero_move()` and steps
   positions. Under `game_rules`: create with the `vel` law (+ gravity as
   `yaccel`) and stop stepping; WorldObject and the client then fly the same
   law (fix 2 publishes it).
2. **Turrets snap instead of tracking**: live ice.iturret sends FACING every
   tick while it has a target, 1-7 degrees per update (max 7, MEASURED over
   29,701 updates; ~100 deg/s; `research/tools/parity/facing_cadence.py --vid
   ice.iturret`), and fires right after; ours sets facing only
   when it fires (every 2.2 s). Spines tilt along their arc live (FACING 8.75/s
   in flight); ours never.
3. **Shot poses**: live sets POSE 2 on bullets in flight and 3 at the end
   (lab.bullet/bbullet/sbullet/thumper, dumb.laserbullet/munitionshrapnel;
   dumb.munitions 3/4/5); ours never sets a pose on a shot.
4. **Sounds the kernels never emit**: dumb.grenadegen (1571 of 1748 live
   dumb.munitions), lab.swoopingmolddrop.
5. Timing/size candidates to confirm with targeted runs: dumb.droneshrapnel
   life 137 ms ours vs 2967 ms live; dumb.munitions 4096 vs 8192 mp (live has
   both sizes: may be enemy mix); ice.maxe poses 1/3/4/5 live vs 4 ours;
   thrower attack pose 4 (ice.spiner/maxethrower/mrangthrower).
6. **No Create.creatorid** (live: on every shot). Its use in the client is
   not known (not DECOMPILED); left out on purpose.
7. **Tick** (taken by the net-smoothness session, notes `live-cadence.md`):
   MEASURED live one main-world Delta every 50 ms (dt 50-55, 19.6/s, sum
   dt / wall time 1.001, 13 captures, never `staterequested`); ours on Oracle
   dt 67 in 66% of publications (16.6/s). Cause: `_process` waited for a 4th
   60 fps frame when three summed to a hair under 0.05 s and dropped the
   remainder. Fixed there (half-frame tolerance, remainder kept). Our runs
   here (11-16/s) were also skewed by this Mac's load (9-43).
8. Bandwidth only: 5 props the live server never sends (`draw`, `decorate`,
   `boundsworld`, `knockback`, `isinternal`: the client's defaults, from
   `WorldData.with_defaults`); enemy HITPOINTS published (solo own damage is
   already hidden; live never publishes enemy HP).
9. **Kill statboosts** (from the mission-score session, MEASURED over 32 live
   boss wins): live sends a Delta.statboost charStats callout (59/10) on
   every kill; ours never does. Mission completion (STAT_DEED 15, callouts
   59/8, STAT_TOTALSCORE 64) now matches (`mission_score_wire_check.py`);
   Ally New Missions (59/20) boosts and death XP are not built.
10. Not a bug of this work, found by it: `/map <run>@<role>` with a role the
   run does not have half-enters an empty room with script errors
   (`full_run.gd:42`, "recipe" on a Dictionary) instead of refusing.

## 7. What has NO live data yet, and how to get it safely

Recorder limit: the SBPE elite/KEY recorder keeps only message kinds
10/12/21/37/38 (CreateWorld, Delta, LoadPVid, compressed deltas), so
ShowZoneCompleteScore (36), ShowCharScore (35), AccountProperties (30) and
Chat bodies are never in its captures; only our client's passive official
recorder (below) captures those.

Already recorded: EFB, EFC, EFF, ETL, EUB, EVQ full runs and the KEY
(Eschaton/Cathedral) sessions, all through the SBPE elite recorder; EGY via the
SBPE plugin rows (`research/egy_ai_logs`). Missing:

| Situation | Why it matters | How to record (user, on the official game) |
|---|---|---|
| **Elite Strands (EST)** full run | we host `est_run`; no live wire data | SBPE recorder has no EST gate yet: add `SBEST001` (zone `jungleHard`) to the elite recorder, then play an EST run with SBPE as usual |
| **Star Cathedral run and boss** wire stream | SC boss work relies on video + reference | same: an SC gate (zone `sc`/music `scboss`), play a Cathedral run |
| **Hive / Hive Elite**, **Home**, normal (non-elite) missions | hubs and early content | add their zones to the recorder config, play normally |
| **Co-op** (2+ players) server world | damage relay, kills, loot split | record with two accounts in one run (each client records its own view) |
| **Our client's passive official recorder** (`BARSTEAK_RECORD=official`) | records *everything* incl. login/flows, not just mission rooms | launch StarBreak through Steam with the BarSteak launch option, press official PLAY and play normally; recordings land in `~/Library/Application Support/BarSteak/recordings/*-official.sbrec` (only 240-byte stubs exist today: no real official play was recorded yet). Decode with `python3 -I research/tools/sbrec_decode.py`. It sends nothing; it only writes what the official server sent. |

Exact steps for the user (official game, nothing non-standard is sent):
1. Close any BarSteak test clients. Start Steam, launch StarBreak as usual
   (with SBPE if recording elite missions: `START_GAME.sh` in
   `~/Downloads/SBPE-Mac-Windows-Parity`; the elite recorder is on by
   default for the zones listed in its README).
2. Play the mission start to finish; fight normally (the AI needs a player).
   Stand near turrets/throwers for a while: their aim and attack timing is
   what is least covered.
3. Quit normally (the recorder closes its file cleanly; `status.json` says
   `closed_cleanly: true`).
4. Tell Claude the folder (`<mission>_captures/<timestamp>`): the harness
   reads it directly (`live_signature.py --map <mission>`).

## 8. What stays out of scope here

Other players' shots/motion, Fabricator macrons, avatar smoothness
(peer-shots-and-lag), co-op damage (co-op-enemy-damage-sync), 1,000,000-HP
readouts, SC boss defeat, EGY ship death sound: other sessions own them. The
harness measures the server world, so their fixes do not show here.
