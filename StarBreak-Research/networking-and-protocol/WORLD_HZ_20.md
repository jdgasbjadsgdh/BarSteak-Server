# A 20 Hz world tick for the elite runs and the hub (2026-11-17/18)

Session elite-hub-20hz, under the main session's Task 6 (a 20 Hz world tick
everywhere; phase 1 put the Star Cathedral's room hosts at 20 Hz). This pass
covers the elite full runs `est_run`, `etl_run`, `efc_run`, `evq_run`,
`derelict_run`, and the hub (Eschaton plus every mission the hub plays).
EGY and the regular missions are the egy-20hz and regular-20hz sessions'.

Live's world frame is 50 ms (NET_SMOOTHNESS.md: dt 50, 19.6 frames a second).
Our process frames stay at 60 fps (`Engine.max_fps = 60`, starbreak_server.gd);
the native server polls the network in `_process`, and retail_game.gd
publishes every 50 ms from `_process`. Only `_physics_process` work and the
AI kernel's step size change with the world tick.

## The rule (retail_game.gd, the marked "world tick (20 Hz hunk)")

- A room host ticks at 20 Hz while **every** mission it has open is in
  `WORLD_HZ_20_MISSIONS`: the one arriving, its rooms' missions and its
  handed-over sessions' destinations. Otherwise 60 Hz.
  - The tick is the whole process's. Non-Cathedral missions share hosts
    (room_hosts.gd `SHARE` = 3 instances), so one unlisted mission (EGY today)
    holds that host at 60 Hz until the host is empty again.
  - Before: the tick followed the last mission to arrive. With elite runs on
    the list, an EGY instance joining a host already playing an elite run
    would have run at 20 Hz.
- The list (2026-11-18): `sc_run`, `esc_run` (phase 1); `est_run`, `etl_run`,
  `efc_run`, `evq_run`, `derelict_run` (this pass); `egy_run`, `hulk_normal`
  (egy-20hz); 20 standalone rooms and the Hive pair (regular-20hz); `eub_run`,
  `efb_run`, `eff_run` (this pass's second part, below).
- Siblings enable their missions by adding their base maps to that one list.
- Rollback: `BARSTEAK_WORLD_HZ=60` puts the hub and every host back at 60 Hz.
  Another value from 10 to 60 sets that rate for the listed missions.
  `BARSTEAK_HUB_WORLD_HZ` sets the hub's alone (60: the hub as before).

## The hub: the same rule over its open rooms (2026-11-18)

The hub plays:
- Eschaton and home;
- every mission not in `BARSTEAK_ROOM_HOST_MAPS`. Live (builds/oracle/room-host-maps)
  that is `derelict_run`, the regular and standalone missions, and the boss
  arenas;
- any mission at all when `room_hosts.gd place` finds no host. This happens
  when every host is busy or recycling, and with `--room-hosts=0`;
- every mission an owner plays with `/bot` teammates (`_relay_travel`: bots
  keep their owner on the hub).

**Rule (`_hub_world_hz`, in the tick hunk):** the hub ticks at 20 Hz while
every room it has open is a hub map (Eschaton, home: `_mission_of` gives "")
or a mission on `WORLD_HZ_20_MISSIONS`, and at 60 Hz while one is not. It is
evaluated where a room opens and closes (`ensure_room`'s `rooms[key] = record`
and `_close_room`: the two one-line calls marked "world tick hunk"). It logs
`HUB_WORLD_HZ <hz> <missions>`. `BARSTEAK_WORLD_HZ_ALL` (development) leaves
the tick alone.

An unlisted mission opened on the hub puts it back at 60 Hz for as long as
that room is open (a paused, empty room too, until it closes). By 2026-11-18
evening **every mission is listed** (all 36: `WorldMissions`, room.gd
`MISSION_MAPS` and the full runs; `fb_run` by regular-20hz on this pass's
kernel change, `sc_boss_elite` / `sc` / `egy` by egy-20hz,
research/docs/SC_ARENA_20HZ.md), so the hub runs at 20 Hz. The rule stays for
any mission added later.

What the hub needed besides its missions (audited 2026-11-17; nothing else in
Eschaton depends on the tick):
- **`/bot` teammates** (native/src/retail_bot.cpp), FIXED 2026-11-18:
  - `frame()` runs a longer physics frame as 1/60 s client steps (controls,
    one-tick presses and releases, `step_body`). `move_and_slide` moves by
    velocity x the physics frame's delta, so each step sets its share of the
    velocity (sub / delta) and reads the slid velocity back at full scale.
    60 Hz: one step and share 1, the same calls as before.
  - `_process` also reads the socket every process frame (60 fps), so a state
    request no longer waits up to 50 ms for the next physics frame.
    TimePasses and the motion stay on the physics frames, so each state reply
    carries the clock of the motion it reports.
  - Unit (scratch `bot_jump_unit`, the bot's motion in a test scene): jump
    apex 118.69 px at 60 Hz and at 20 Hz with the steps, 112.13 px at 20 Hz
    without; air time 1.217 s both, 1.150 s without.
- Everything else in the hub is `_process` and timed in ms: portals, shops,
  NPC speech, the key depository, decor, saves, chat, publication. The
  physics-frame uses are only cache keys. The players' shield test is swept
  (retail_player.gd, below).

## Audit and fixes

### Kernel (native AI, est/etl/evq/derelict)

The full-run kernel takes `dt` per step. Below 50 ms the kernel's timers and
motion are time-based, and shot cadences catch up in `while` loops. Shots are
swept everywhere except EVQ's. The step-size-sensitive parts were fixed so that
a 50 ms step does what three 1/60 s steps did. At `dt <= 1/60` each fix is the
old code path, so 60 Hz output is unchanged.
`tools/full_run_native_verify.gd` est/etl (49,417 and 58,221 combat replies)
is still identical.

New helper `native/src/fullrun_step60.h`:
- `step60::count(dt)`: 1/60 s substeps (1 at 60 Hz, 3 at 20 Hz);
- `step60::over(value, limit, dt)`: re-arms a timer from the 60 Hz frame that
  saw it due.

| where | at one 50 ms step | fix |
|---|---|---|
| EST/jungle hoppers, `fullrun_jungle.h hopper_tick` (EST floors, jungle boss) | landing tested at the step's end x: edge error 5.9 -> 17.6 px, more hoppers fell into the pit; the 50 ms ground pause skipped | substeps of <= 1/60 s |
| EST pollen growth, `fullrun_est_live.cpp` | `next = at + .125` re-armed from the step: a growth every 150 ms, not 133 (11 % smaller pollen) | re-armed from the 60 Hz frame (`step60::over`) |
| EVQ, `fullrun_evq.cpp` `STEP` | simulated 1/30 + 1/60: infantry jump apex 84.8 -> 83.25 px (it still chose ledges < 87.5); shots tested every 9.2 px instead of 4.6 | `STEP` 1/60 |
| Derelict, `fullrun_derelict.cpp` step | Warden jump 8 % lower (81 -> 75 px); boss decks' 66 ms moves every 100 ms (a stall each); crushers 33 ms of motion per 50 ms; chase rings drift | the room steps in <= 1/60 s substeps |

Left as is, all within one 50 ms frame:
- ETL pressure plate: traps fire 100 ms after the press instead of 67, and
  release at 600 ms instead of 583.
- EVQ `phase_at + 0.07`: 83 -> 100 ms.
- Jungle boss pass/dwell: overshoot dropped at each switch, about 1 %.
- Player positions sampled once a step (they come from 20 Hz client reports
  anyway).

### Kernel (eub/efb/eff, 2026-11-18): the Worker's 1/60 s steps

Audited read-only (three agents, one a run; findings checked against the
code). Their encounter rooms are fine: efb's ice and eff's forest encounters
already run everything inside 1/120 s loops. The rest steps once a call, and
what that changes at 50 ms:
- **efb exploration** (`fullrun_efb_live.cpp`):
  - The Yetikong ball (`Projectiles::bounce_step`) rebounds at the speed it
    had at the step's end, not at contact. At 50 ms that adds up to e·g·dt a
    bounce, and some drop heights (7 of 193 between 16 and 400 px) lock into
    a hop whose landing speed stays over `BALL_REST`. The ball then never
    rests and slides at full speed until its 15 s expiry. At 60 Hz it cannot.
  - Bats (semi-implicit Euler with a speed cap) end up about 4 px ahead.
  - Minicrossbeast edges, miteball landings and tunneler turns are each up
    to one step late. Weapon re-arms quantize to 50 ms.
- **eff exploration** (`fullrun_eff_live.cpp`):
  - `ground()`: walkers stop up to vx·dt short of an edge. Edge walkers
    dither ±3.8-11 px with FACING re-sent every call.
  - Landing is tested at the step's end x, so more falls off ledge corners.
  - The sword/shield chase swings ±9.5 px around the player.
  - Flyer wall gaps of up to 11 px.
  - Rock, crawler and miner timers are re-armed from the step that saw them
    due: 3-6 % fewer attacks.
- **eub, every room** (`fullrun_dumb*.cpp`, `fullrun_eub_live.cpp`):
  - `DumbHost::tick` timers are re-armed from the step, and only one state
    transition happens a call, so the rocketeer cycle runs about 2-3 % slower.
  - Backhops and wall turns keep their speed through the step they end in
    (up to 12 px).
  - Shells burst from the previous call's position (13-20 px back).
  - Teleport-in delays are counted from the call's end.

**Fix (native/src/fullrun_actors.{h,cpp}):** `Worker::steps60(instance)`
(default false). When it is true, `Worker::step` runs a command longer than
1/60 s as that many `runtime->step(1/60)` calls (`fullrun_step60.h count`).
- Each call sends its own Delta. The reply's events count from the command's
  start: the 2nd and 3rd steps' event offsets get +17/+33 ms, and a move's
  interval gets the same, because full_run.gd applies the whole reply at once
  (`move_to_mp(dt)`). The object arrives when it did at 60 Hz.
- Players, feedback, interactions and teleport presses are read once a
  command, as at any tick. Progress and the reply are made once, after the
  last step.
- `EubWorker::steps60`: every room. `EffWorker` and `EfbWorker` (`fb_run`
  too): every role but mid and boss.
- 60 Hz: one step, the same call as before. `BARSTEAK_KERNEL_STEP60=0` turns
  it off (A/B, rollback).

Why the whole step rather than targeted fixes (as for est/etl/evq/derelict):
eub and eff have a dozen step-size sites each, spread over shared code
(`fullrun_dumb.cpp`, `ground()`, `send_move`). The derelict-style wrap inside
`ActorSession::step` would have needed every `move_to` coalesced and every
wire-time reader made per-substep. At the Worker level each step is exactly a
60 Hz step, and the kernel's work is what it was at 60 Hz.

### Godot side

- **Shield** (`game/server/retail_player.gd`). The server ends a shot that
  touches an Ironclad shield, a Shielded Fabricator platform or a Blocker, for
  every teammate. Before, it tested only each tick's end position. At 20 Hz a
  600 px/s shot moves 30 px a tick, more than a shield box is wide, so a shot
  could pass through: it flew on for the teammates and could still hit one
  standing behind the shield.
  - The test is now swept over the tick: the shot's path since the last tick
    against each shield grown by the shot's size (slab test). Jumps over
    160 px are treated as teleports and use the end point only.
  - At 60 Hz it also catches the very fast shots that used to slip through.
  - It applies to every mission's shots, EGY's included.
- **EFC floors** (`cave_fsm.gd`): already think every 50 ms from an
  accumulator, so they are rate-independent.
- **EFC boss** (`CaveBossMission`) and **EVQ mid/boss** (`CityMission`):
  already substep at 1/60 s, and their wire moves come every 50 ms of their
  own clock.
- **WorldObject / WorldStepper / WorldObjectCore**: motion laws, lifetimes,
  animation and hit flash all run on ms. Player damage from objects is the
  client's own (`retail_player.gd take_damage` returns 0 for damage props), so
  the per-tick `hurt_players` sampling is not player damage.
- **Mission chests:** `move_and_slide` with gravity·delta is swept, so
  landings are unchanged.
- **Kernel replies and feedback** (full_run.gd, the perf session's):
  - The kernel's reply to step k is polled at step k+1 (kernel thread).
  - A hit reaches the kernel at the next step.
  - So a hit's effect on an encounter (a damage-gated phase) shows 2 ticks
    later: 33 ms at 60 Hz, **100 ms at 20 Hz**. MEASURED below.
  - Proposed to main: poll the bridge's replies on process frames (60 fps)
    when the tick is 20 Hz. That gives back about 50 ms.

## Verification

(MEASURED 2026-11-17 on this Mac, heavily loaded by other sessions' runs: load
average 40-95 on 8 cores. Absolute wall times are this machine's.)

### The kernel at 60 Hz is unchanged

`tools/full_run_native_verify.gd --maps=est_run,etl_run`, before and after the
kernel edits, gives identical replies for every transcript:

| transcript | replies |
|---|---|
| est_run | 2,417 |
| est_run_combat | 49,417 |
| etl_run | 3,021 |
| etl_run_combat | 58,221 |

### Bosses killable: a room host at 20 Hz

New check: `research/tools/wire/world_hz_wire_check.py`. It runs the real hub
with one room host and `BARSTEAK_ROOM_HOST_MAPS=all`, with
`BARSTEAK_RUN_SEED=12345`. Ann goes to each room alone and uses `/kill`. The
same seed was run side by side with `BARSTEAK_WORLD_HZ=60`. Times are wall
seconds; the 60 Hz host ran slower than real time on this machine (see CPU
below).

| room | 20 Hz: won, chest | 60 Hz: won, chest |
|---|---|---|
| est_run@mid | 18.8 s, (1032, 1248) | 16.8 s, (1032, 1248) |
| est_run@boss | 246.6 s, inside | 340.4 s, inside |
| etl_run@mid | 190.3 s, (715, -64) | 340.0 s, (747, -64) |
| etl_run@boss | 335.7 s, (656, 448) | not within 480 s |
| efc_run@boss | 112.5 s, (256, 496) | 194.9 s, (256, 496) |
| evq_run@mid | 263.6 s, (-122, 464) | not within 480 s |
| evq_run@boss | 229.3 s, (422, 480) | 312.0 s, (422, 480) |
| derelict_run@mid | not within 480 s | not within 480 s |
| derelict_run@boss | not within 480 s | not run |

- The host printed `ROOM_HOST_WORLD_HZ 20` for each room. No script errors.
- **Derelict on a room host:** `/kill` does not win at either rate, so the
  cause is not the tick. Derelict is not on the live host list.
- **Derelict on the hub:** it wins at both rates. Mid: 117 s at both. Boss:
  177 s at both; chest-to-deed -1,635 vs -1,631 ms.
- Before Derelict goes on hosts, find out why the host's `/kill` struck 6
  targets where the hub's struck 7.

**Mixed host:**
- `est_run` alone: `ROOM_HOST_WORLD_HZ 20 est_run`.
- `eub_run` joins it on the same host: `ROOM_HOST_WORLD_HZ 60 eub_run,est_run`.

### Bosses killable: the hub at `BARSTEAK_WORLD_HZ_ALL=20` vs 60

`research/tools/wire/boss_chest_sweep.py`, every elite mid and boss room
(unpinned seeds, kernel before this pass's edits): **PASS at both rates.**
- Every room was won, with its chest inside the room and at most one way out.
- Chest-to-deed times differed by up to 0.8 s. These are unpinned seeds: the
  boss fell in a different place and the chest fell a different height.

### Verify scenes, 20 vs 60 Hz

Run by a wrapper that sets `physics_ticks_per_second` first.

| scene | 20 Hz | 60 Hz |
|---|---|---|
| est_run_game_verify | 22/22 | 22/22 |
| etl_run_game_verify | pass | pass |
| evq_run_game_verify | pass | pass |
| efc_run_verify | 5,599/5,599 | 5,599/5,599 |
| derelict_mid_verify | 44/44 | 44/44 |
| derelict_play_verify | 138/138 | 137/138 |

- Every scene passes at 20 Hz. The 60 Hz `derelict_play_verify` miss is "walk-in
  boundary cargo -> entry", which waits a fixed 6 physics frames for the room
  change (100 ms at 60 Hz, 300 ms at 20). That is a harness wait, not the tick.
- With the final library, the scenes were run again, plus
  `derelict_boss_fight_verify`, `derelict_victory_verify` and
  `derelict_combat_verify`.
  - All pass at 20 and 60 Hz, with 0 script errors.
  - The one exception is the same 60 Hz harness wait in
    `derelict_play_verify`.

### Server glue (`server_glue_verify`)

- **Pure parts:** 83,894/83,894 at 20 Hz.
- **Live parts:** remotes, coop_sends, object_rows, state_observed and
  capture_walk pass at 20 and 60 Hz, with `BARSTEAK_GLUE_NATIVE` on and off.
- **`credit_loop`:** fails at both rates, in this checkout under this load:
  - glue on: 142 cases at 20 Hz, 108 at 60 Hz;
  - glue off: 61 at 20 Hz, 61 at 60 Hz;
  - the mismatches are wall-clock values (`NOW` against a ms clock, or a few
    ms apart). Not tick-related.

### Other wire checks at 20 Hz

Each failure here repeats unchanged with `BARSTEAK_WORLD_HZ=60`, so none is
from the tick.

- `derelict_portal_wire_check --part on`: PASS.
- **Shield** (`net_smooth.py check=1 ironclad=crouch shield=1 clients=2
  goto=est_run@entry`): PASS at both rates.
  - 13 blocks at 20 Hz and 13 at 60.
  - Every blocked shot's art stopped by 300 ms and was gone by 1,500 ms for
    both clients.
- **Swept shield test, unit cases:** 8/8.
  - A 4 px shot that crossed a 10 px shield in one 30 px tick is taken; the
    old end-point test missed it.
  - Shots that pass above the shield or clear its corner are not.
- `room_host_wire_check`: "P2 /map egy is played by a host too" fails at both
  rates. Both hosts are taken by the two Cathedral instances (exclusive), so
  EGY stays on the hub.
- `relog_persist_wire_check --room-hosts 2`: H3 ("/map sc again") and G (the
  hub's "process does not exist" errors after the check kills a host) fail at
  both rates.
- `elite_key_wire_check --room-hosts 2`: "/keys lists 2 unbound keys" fails at
  both rates. The rest passes.

### Timings 20 vs 60 Hz, same seed

- **Timeline comparison:** `tools/mission_hz_verify.gd` (regular-20hz's),
  run on full-run rooms with `--fixed-fps`, the same seed and the same hits at
  the same world times. Example, est_run@mid with lethal hits every 50 ms
  (kill mode):
  - all 27 phase changes in the same order;
  - creations and removals within 633 ms;
  - the worst place 55 px apart.
- **Where the drift comes from: two ticks of feedback latency.**
  - A hit reaches the kernel at the next step, and the reply is polled at the
    step after.
  - So a damage-gated change shows 33 ms after the hit at 60 Hz and 100 ms
    after it at 20 Hz.
  - Each gated change adds up to 67 ms more at 20 Hz, and the test's fixed hit
    grid accumulates it.
- **Watch mode** (400 damage a second to the toughest object) diverges
  further: positions and creations differ by seconds after a few minutes.
  - A hit landing a tick later moves a threshold to the next one-second hit.
  - In a room full of RNG-driven spawns, the runs then differ.
- Time-driven parts reproduce 60 Hz by construction (the substeps above, which
  are the same arithmetic as three 1/60 s steps):
  - the kernel's hoppers, pollen, EVQ and Derelict;
  - CaveBossMission and CityMission at 1/60 s;
  - cave_fsm on 50 ms thinks.
- The hopper's random draws interleave differently with the other actors' in
  a step. The behaviour is the same in distribution, not draw for draw.

### Second pass (2026-11-18): eub/efb/eff, /bot, the hub

**Kernel side by side from the recorded commands** (scratch `kernel_ab.gd`,
research/data/full_run_transcripts):
- Setup: two kernels, the same seed and the same inputs. Kernel A gets each
  run of three 1/60 s step commands, all with the first one's players and
  all their feedback on the first. Kernel B gets the same as ONE 50 ms
  command. The 2nd/3rd replies' events are shifted +17/+33 ms for the
  comparison.
- Gotcha: with Godot's default `JSON.stringify` precision, 1/60 goes out as
  0.0166666666666667. Command A's clock then ran ahead, and timers fired a
  step apart.

| recording | groups | events | differing groups, steps on | steps off |
|---|---|---|---|---|
| eub_run | 900 | 19,321 | **0** | 650 (from group 1) |
| efb_run | 700 | 7,270 | 27, all in the boss room | 390 (from group 1) |
| eff_run | 800 | 25,984 | 173, all mid/boss | 703 (from group 1) |
| eub_run_combat | 17,266 | 991,494 | 4, boss: loot | 12,865 |
| efb_run_combat | 8,800 | 173,847 | 2,091 (mid 121, boss 1,970) | 4,846 |
| eff_run_combat | 10,266 | 220,610 | 3,631 (mid 426, boss 3,205) | 6,007 |

- Every exploration room is identical with the steps.
- The mid/boss rooms of efb/eff are not stepped. They already run 1/120 s
  inside, and their differences are the moves' interval/offset fields; eff
  has no position gap at all, efb at most 8.9 px in the boss fight.
- eub_run_combat's 4 groups are its encounter loot rolls
  (`createloot`: dumb_mid/dumb_boss roll on an unseeded random). Two kernels
  given identical commands differ in the same 4 groups.

**Verify scenes, `HZ=20` vs `60`** (scratch `hz_run` wrapper), same results at both rates:

| scene | result |
|---|---|
| eub_run_game_verify | 22/22 |
| efb_run_game_verify | 22/22 |
| eff_run_game_verify | 22/22 |
| fb_run_game_verify | 47/47 |
| eub_ai_verify | 14/14 |
| eff_ai_verify | 8/8 |
| efb_enemy_fixes_verify | 37/37 |
| eub_telepad_verify | 65/65 |
| efb_minicrossbeast_verify | 41/43 at both rates (the same two checks) |

**Bosses killable on a room host** (`world_hz_wire_check`, seed 12345,
glue on and off):
- efb mid 29.7 s at both rates; efb boss 145.7 s at 20 Hz and 145.6-145.7 s
  at 60 Hz; eub boss 325.4 s at both. Every chest landed inside the room.
- eub mid on the hub (`boss_chest_sweep`, `eub_run@room_07_mid`; the mid's
  room is named per run, so the host check's key missed it): won in 41 s at
  20 Hz and 45 s at 60 Hz, the chest inside the room.
- eff's mid and boss are not won by `/kill` at either rate, on a host
  (8 min) or on the hub (12 min). The fight starts, and `/kill` strikes the
  boss twice a second until its limit, but the encounter never ends. This is
  not the tick; see proposal 9. The recorded eff fights replay the same at
  both rates (above).

**/bot** (`bot_wire_check.py`, 84 checks, owner + 2 bots):
- PASS 2 of 4 runs at 20 Hz with the fix, 2 of 3 at 60 Hz.
- The other failures, at both rates:
  - "hits are quaestor hits (at least 80 each)": 60420/783 = 77 average,
    once at each rate;
  - the Graveyard tally: 1-4 credits a run at either rate, and one 20 Hz run
    had none in its 150 s window (the snapshot library without the fix:
    the same).

**The hub at its own 20 Hz** (Eschaton alone: `HUB_WORLD_HZ 20`) vs
`BARSTEAK_HUB_WORLD_HZ=60`:

| check | hub 20 Hz | hub 60 Hz |
|---|---|---|
| relog_persist (2 hosts) | PASS; glue off PASS | 1 fail (D: account in use) |
| elite_key (2 hosts) | PASS; glue off PASS | PASS |
| portal_announce, gate_rotation, faction_portal, derelict_portal, eschaton_wings | PASS | PASS |
| npc_speech | PASS; glue off PASS | PASS |
| net_smooth (4 clients, Eschaton) | PASS; glue off PASS | PASS |
| quick_portal | the same 1 fail (a refusal's wording) | the same |
| santa_shop | the same 1 fail (another stand's stock) | the same |
| hat_shop | 2 fails (see below) | 1 fail (the EC shop's extra stands) |
| map_boss_portal | 29 ok, the same 3 fails (`/map ev` evq lines; a prefetch worker's "process does not exist") | the same |
| eschaton_lodge | not run: the tool needs `cv2` | |

hat_shop's 20 Hz-only line (not repeated in a rerun, which failed only the
stock check, as at 60 Hz): the Santa hat is bought once (150 -> 50 EC, hat
on), but the server's own check logged `result=owned`. The client pays and
puts the hat on itself, and its character report reached the server before
the stand's press was handled. The player's outcome is the same, with no
message.

## CPU

`research/tools/perf/sc_lag/sc_hosts_load.py`: one host, 6 clients spread over
the run's rooms (no combat, so the enemies stay alive), 40 s, seed 12345.
Default (20 Hz) and `BARSTEAK_WORLD_HZ=60` ran side by side. Host work is in
retired instructions per world second, which does not depend on the machine's
load.

| run (rooms) | 20 Hz | 60 Hz | work | world speed 20 / 60 |
|---|---|---|---|---|
| est_run (entry, canopy1, canopy2, mid, boss) | 4.34 G | 6.91 G | **-37 %** | 0.28 / 0.14 |
| evq_run (entry, floor1, floor2, mid, floor6, boss) | 2.63 G | 4.36 G | **-40 %** | 0.30 / 0.16 |
| derelict_run (entry, cargo, catwalks, hull, boss) | 5.73 G | 9.52 G | **-40 %** | 0.20 / 0.10 |
| etl_run (entry, mid, boss) | 0.66 G | 0.80 G | -18 % | (credit > wall) |
| efc_run (entry, boss) | 0.62 G | 0.69 G | -10 % | (credit > wall) |

- **World speeds:** on this machine (load 40-95) the hosts got a fifth to a
  third of a core. At the same CPU, the world ran twice as fast at 20 Hz.
- **ETL and EFC:** only 2-3 light rooms. Their credited world time ran past
  the wall time (the harness counts catch-up credits), so only their work
  ratio is meaningful.
- **EST with combat** (enemies dying): 0.74 vs 0.75 G per world second, no
  saving once the rooms are empty of enemies. The rest is per-client
  publication and state, which do not tick with physics.

**The hub alone** (Eschaton, 8 idle clients, 40 s, scratch `hub_cpu.py`):
0.63 G instructions/s at 20 Hz vs 0.57 at 60, i.e. none. Eschaton has no
WorldHost, so its physics tick does almost nothing; the hub's work is
publication, network and state, all on process frames. Dropping the hub's
tick would pay only for the missions it plays itself.

### Second pass (2026-11-18): eub/efb/eff on a room host

Same harness (`sc_hosts_load.py`, 6 clients over entry, mid and boss, seed
12345, 40 s), with the Worker's 1/60 s steps in:

| run | Ginstr per world s, 20 / 60 Hz | CPU ms per world s, 20 / 60 Hz |
|---|---|---|
| eub_run | 0.42 / 0.51 (-18 %) | 76.5 / 104.5 (-27 %) |
| efb_run | 1.13 / 1.47 (-23 %) | 197.3 / 270.2 (-27 %) |
| eff_run | 4.42 / 4.19 (+5 %) | 516.5 / 536.2 (-4 %) |

The kernel does the same work as at 60 Hz (three 1/60 s steps a tick). The
saving is Godot's physics and the per-frame work around it. eff's
exploration kernel dominates its host (4.2-4.4 G instructions a world
second), so it saves nothing; its rooms are the 60 Hz world's exactly, at
60 Hz's cost.

The hub: with Eschaton alone, no saving (0.63 vs 0.57 G/s, above): its
physics tick does almost nothing. The missions it plays save what they save
on a host: derelict -40 %, the standalone rooms -14 % room total
(REGULAR_MISSIONS_20HZ.md).

## Proposed, not made (other owners' files)

1. **Poll the kernel's replies on process frames**, not on the next physics
   tick (`full_run.gd` `_poll` / `native_run_bridge.gd`, the perf session's).
   On the kernel thread a step's reply is ready within milliseconds but is
   applied a whole tick later: 50 ms at 20 Hz. Polling every process frame
   (60 fps) would bring an encounter's answer to a hit from 100 ms back to
   about 67.
2. **Keep listed and unlisted missions apart when placing**
   (`room_hosts.gd place`). One unlisted instance holds its whole host at
   60 Hz.
3. ~~A dynamic hub tick~~: MADE 2026-11-18 (`_hub_world_hz`, "The hub" above).
4. ~~`eub_run`, `efb_run`, `eff_run`~~: MADE 2026-11-18 (the Worker's 1/60 s
   steps, above; `fb_run` verified on it by regular-20hz).
6. **Lifetimes (regular-20hz's, native/src/world_object_core):** server
   objects' lifetimes now keep the fraction of a millisecond. 60 Hz had run
   them 4 % long. Every room's objects are affected, these elite runs' too.
   My elite results above were measured with a library built before that
   change.
5. **Derelict on a room host:** `/kill` does not win its mid or boss at
   either rate. Look into this before `derelict_run` joins
   `BARSTEAK_ROOM_HOST_MAPS`.
7. **The kernel's step loop for the other runs.** `Worker::steps60` is there
   for any run whose rooms step once a call. est/etl/evq keep their targeted
   fixes; a run that turns it on gets the 60 Hz world's results exactly, at
   60 Hz's kernel cost (eff: no CPU saving at 20 Hz, below).
8. **The /bot Graveyard credit check** (`bot_wire_check.py` "the room's
   damage tally credits the bots' hits") is low-count: 1-4 credits a run at
   either rate. It failed 1 of 4 runs at 20 Hz with the fix (and on the
   snapshot library without it), 0 of 3 at 60 Hz. A longer window or a
   seeded fight would make it a real gate.
9. ~~`/kill` does not finish the Elite Fire Forest's mid or boss~~: FIXED
   2026-11-18, see "EFF's mid and boss under /kill" below.

## EFF's mid and boss under /kill (2026-11-18)

**Root cause.** The forest boss (fullrun_forest.cpp `Controller`) wakes from
`dormant` only when a player comes within its `acquire_px`: 850 for the mid,
1050 for the boss, in /256 units (`tick`: `state == "dormant" &&
target(boss, acquire_px)` -> `activate()`). Only an awake boss moves on:
`ready()` is read in the `fighting` state alone. The Python reference does
the same (reference.zip `localserver/maps/fireforest/controller.py`).

A dormant boss still takes damage. `add_damage` accepts `dormant`: the stage's
damage fills and its timer starts. `/kill` (retail_game.gd `kill_enemies`)
strikes from wherever the admin stands. The forest boss is `removetype` 0, so
it gets `KILL_DAMAGE`, 1,000,000, twice a second. From the room's door,
outside `acquire_px`, it never woke, so it never moved on.

**Players are not affected.** A client that fights the boss on a room host
(stands on it and reports its hits; scratch `boss_hp_hosted.py`, a hosted copy
of `boss_hp_wire_check.py --goto`; seed 12345; `ROOM_HOST_WORLD_HZ 20`, and
`BARSTEAK_WORLD_HZ=60`), before the fix:
- the mid falls in 31 s at both rates, glue on and off;
- the boss falls in 128-132 s at both rates, glue on and off (the callout
  "The Elite Fire Forest has been defeated");
- the mid's minimum is 30 s, the boss's three phases 40 s each plus the
  cocoons and flights.

The same client firing from the room's entrance (no `--goto`: out of
`acquire_px`) wins neither in 600 s, at either rate, as the reference rule
says.

**Fix (fullrun_forest.cpp `add_damage`).** A hit of at least
`ADMIN_KILL_DAMAGE` (1,000,000, retail_game.gd `KILL_DAMAGE`) on a dormant
boss wakes it first. A player's credited hit is at most the HP the boss shows
(its stage's `required_damage`, 1000), so players still wake it only by
coming near.
- The recorded play replays the same (`full_run_native_verify --maps=eff_run`:
  2,417 and 30,817 replies identical to the Python worker).
- `/kill` on a room host (world_hz_wire_check, seed 12345): the mid falls in
  31.1 s, the boss in 130.1 s, at 20 and 60 Hz, glue on and off.
