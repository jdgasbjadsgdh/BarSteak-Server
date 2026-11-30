# The server's GDScript, moved to C++ (2026-11-16)

USER-REQUESTED 2026-11-16 (relayed by the main session): "it seems as though
some things are still running in godot. Can we shift everything to c++".
Build and verify only: nothing here is deployed.

## 1. What the server still runs in GDScript, and what it costs (MEASURED)

Method: Godot's own script profiler, accumulated over a 50-60 s window of
real load. `ServerPerf` (native/src/server_perf.cpp) takes
`BARSTEAK_SCRIPT_PROFILE=<start s>,<end s>` and switches the engine's
`scripts` profiler on and off at those times (seconds after the server's
start); the server must run with Godot's `-d --ignore-error-breaks`. The off
switch prints `ACCUMULATED:` with every GDScript function's self time (its
own bytecode; native calls it makes are not in it), total time and calls.
Tools (this session's scratchpad, to move into research/tools/perf/glue/):
`acc_agg.py` (top functions, ms a second), `by_file.py`.

Load: `research/tools/perf/sc_lag/sc_hosts_load.py`, 8 synthetic clients
with combat replies and live-like character reports (`--combat
--live-reports`), the room on the hub (`--hosts 0`) so one process holds it,
M3 Mac shared with other work and the user's StarBreak client. The profiler
itself roughly doubles a frame, so read the numbers as shares, not as the
live server's milliseconds.

| load | GDScript self, ms a second (profiled) |
|---|---|
| A: ESC boss, 8 players | 129 |
| B: ESC run, 8 players spread over 8 rooms (entry, path_0_4, path_0_1, engine, statue, path_1_2, gen_0, boss), incl. room builds | 221 |
| C: Eschaton (hub), 8 players | 49 |
| D: EGY boss (Godot-side enemies), 8 players | 136 |

Unprofiled, the same ESC boss load spends ~4-7 ms a frame in all; the
GDScript is ~1-2 ms of it. The rest is native already: the full-run AI kernel
(`FullRunKernel` request: ~1.6 ms a step in the boss fight, perf session),
profile saves (~1.1-1.4 ms a frame at 8 players), sockets, the publication
diff.

By file, ms a second of self time (A / B / C / D):

| file (lines) | A | B | C | D | what it is |
|---|---|---|---|---|---|
| server/retail_game.gd (8.7k) | 56 | 108 | 25 | 66 | publication (`_objects`, the node walk `_capture_children`), state replies (`_state`), co-op ledger, room builds |
| scripts/missions/full_run.gd (0.7k) | 15 | 20 | - | - | kernel reply glue: `_poll`, `_native_event`, `_players`, `on_damage`, `_check_boundaries` |
| scripts/world/world_object.gd (1.7k) | 14 | 18 | - | 0.6 | `set_props` and its visuals (`_place_art_props`, `rig_boxes`, hurt boxes) per kernel update |
| scripts/world/world_host.gd (0.6k) | 6 | 23 | - | - | `create` (room builds), `players_for_controller`, `on_damage` |
| scripts/net_players.gd | 9 | 10 | 0.3 | 2.5 | `NetPlayers.remotes`: 340-700 calls a second |
| scripts/damage_number.gd + layer | - | - | 9 | 20 | damage numbers ticked on the server, never drawn or published |
| server/retail_social.gd | 5 | 4 | 2.4 | 4 | once a second: `get_character` of every player (a whole-character copy each) |
| scripts/world/world_data.gd | 4.7 | 7.3 | - | - | `WorldData.ints` on every kernel reply (3,000-5,000 calls a second) |
| scripts/world/native_run_bridge.gd | 5.8 | 6 | - | - | the kernel request's JSON text |
| scripts/egy_fight.gd, egy_enemy.gd, egy_projectile.gd | - | - | - | 17 | the Godot-side EGY fight |
| scripts/bpb/bpb_reader.gd, bpb_document.gd | 0.4 | 10 | 0.2 | 0.1 | BPB parsing on a room's first build in a process |
| server/retail_player.gd | 4 | 2 | 0.7 | 3 | the player puppets' predicates (`is_active_in`, ...) |

Hottest functions (self, ms a second, profiled):

- A (ESC boss): `_objects` 18.8, `_state` 13.3 (total 61), `NetPlayers.remotes`
  5.6 (total 12.9), `_coop_send` 5.4, `retail_social._process` 5.2 (total
  14.7: the character copies), `WorldData.ints` 4.6 (total 10.1), `_poll` 4.5
  (total 37.6), `_players` 3.3, `WorldObject.rig_boxes` 3.0, `set_props` 2.9
  (total 14).
- B (spread): `ensure_room` 53.7 and `WorldHost.create` 17.3 (room builds in
  the window), `_objects` 22.5, `_state` 9.1, `WorldData.ints` 6.9 (5,100
  calls a second), `_poll` 6.0, `NetPlayers.remotes` 4.8 (700 calls a second),
  `_check_boundaries` 3.8, BPB parsing 5.
- C (hub): `_capture_children` 9.6 (4,300 calls a second), `_objects` 3.1,
  `_state` 2.8, `DamageNumber.tick` 2.6 (9,700 calls a second: the training
  dummy's numbers).
- D (EGY boss): `_capture_children` 35.7 (11,700 calls a second),
  `DamageNumber.tick` 6.8 (14,500 a second), `_state` 5.9, `_cap_hp_objects`
  5.6, `EgyEnemy.apply_hit` 4.4, `retail_geometry.capture` 3.7.

## 2. What moves, in what order

Every port is a native function that mirrors its GDScript line for line,
called from the GDScript beside the old code, which stays as the reference and
the fallback: `BARSTEAK_GLUE_NATIVE=0` turns every port of this pass off for a
deploy (each call site also falls back by itself on a library without the
class). Every port has a parity test in `game/tools/server_glue_verify.tscn`:
the GDScript and the native function on the same real inputs, results and
every Dictionary they change compared as bytes (`var_to_bytes`: keys, order,
Variant types).

Order (hottest per unit of risk first):

1. `WorldData.ints` and full_run.gd's kernel-row props (`with_defaults`,
   `_hurting_volume`) -> `ServerGlue.ints`, `ServerGlue.run_props`;
   full_run.gd's per-key lambda filter -> `ServerGlue.missing_keys`.
2. `retail_social._process`'s name check -> `StarBreakServer.get_character_string`
   (no whole-character copy per player per second).
3. `NetPlayers.remotes` -> `ServerGlue.remotes` (also serves `all`, `pick`).
4. Damage numbers on a headless server: dropped at `_ready` (after their
   setup, so the random sequence is unchanged).
5. The co-op relays (`_coop_send`) -> `ServerGlue.coop_sends`.
6. `_objects`' per-object loop over a WorldHost's objects (the props copy, hit
   point gates and floors, refusals, the co-op value, `_client_law`,
   receivers and targets) -> native, with the rare branches (hidden-HP
   bosses, shield rows) called back into GDScript.
7. `_state`'s per-reply work (the observed/seen/absent/credit-low bookkeeping
   and the credit loop) -> native, the actual credits (`take_damage`,
   `on_damage`, encounters) called back.
8. The node walk `_capture_children` (hub and Godot-fight rooms: Eschaton,
   EGY, Hive) -> native for the node kinds it meets most (sprites,
   interactables, script-less nodes are native already), GDScript for the rest.
9. full_run.gd `_poll` / `_native_event` / `_players` / `_check_boundaries`.
10. BPB parsing (`BpbReader`, `BpbDocument._parse_*`): a room's first build in
    a process (first-build stalls).

## 3. What stays GDScript, and why

- Scene setup and wiring: `starbreak_host.gd`, `starbreak_server.gd`,
  `room_hosts.gd`, `retail_room.gd`, the room scenes. They run once.
- Commands, chat, social, shops, friends, factions (`retail_commands.gd`,
  `retail_social.gd`, `retail_shop.gd`, ...): per message, rare.
- Chest and drop rolls (`scripts/world/mission_chests.gd`, `mission_drops.gd`):
  per kill or room win, not a hot path. Their tables change often (2026-11-16:
  `MissionChests.GUARANTEED_EXOTICS` {"est": ["soidal_repeater"]}, the Soidal
  weight 3 in `EXOTICS.est`, `ELITE_CATHEDRAL_MAPS`, `roll_prototype`,
  `_roll_exotic`, `IMPLANTS["superior"]`); a later port must carry them.
- The Godot-side fights (EGY, the Hive, the Godot SC arena) and
  `WorldObject`'s visuals: these are the single-player game's own code, shared
  with the desktop and web game; their per-step halves are native already
  (`WorldStepper`/`WorldObjectCore`, `EgyMobStepper`, `EgyShotStepper`,
  `SCMobStepper`, `HiveStepper`). Porting the fights themselves is a port of
  the game, not of the server.
- Room builds (`ensure_room`, `WorldHost.create`): the perf session's (room
  build), as are `FullRunKernel`, the protobuf delta encode and the snapshot
  apply.

## 4. Status

### Batch 1: done (2026-11-16), in the shared tree, not deployed

Ports 1-6 of section 2, in `native/src/server_glue.h`, `server_glue.cpp`,
`server_glue_rows.cpp` (class `ServerGlue`, registered in
`register_types.cpp`) and `StarBreakServer.get_character_string`
(`starbreak_server_rooms.cpp`):

| GDScript | native | call site |
|---|---|---|
| `WorldData.ints` (kept as `ints_script`) | `ServerGlue.ints` | world_data.gd |
| full_run.gd `_hurting_volume(WorldData.with_defaults(WorldData.ints(x)))` | `ServerGlue.run_props` | full_run.gd `_run_props` |
| full_run.gd `props.keys().filter(lambda)` (Cathedral rows) | `ServerGlue.missing_keys` | full_run.gd `_poll` |
| `NetPlayers.remotes` (kept as `remotes_script`) | `ServerGlue.remotes` | net_players.gd |
| retail_social.gd's name check via `get_character` | `StarBreakServer.get_character_string` | retail_social.gd `_process` |
| retail_game.gd `_coop_send`'s Deltas (kept as `_coop_sends`) | `ServerGlue.coop_sends` | retail_game.gd `_coop_send` |
| retail_game.gd `_objects`' per-object loop (moved verbatim to `_object_rows_script`) with `_refused`, `_pool_gated`, `_ungated_max`, `_floor_max`, `_gate`, `_refusing`, `_rearm`, `_coop_value`, `_coop_seq`, `_coop_flush`, `_coop_low_view`, `_unechoed`, `_client_law`, `_live_law` | `ServerGlue.object_rows` (`_hide_hp` and `TARGET.shield_row` called back) | retail_game.gd `_objects` |
| damage numbers on a headless server | dropped in `DamageNumber._ready` after their setup | damage_number.gd |

`BARSTEAK_GLUE_NATIVE=0` turns all of it off (GDScript as before); with
`BARSTEAK_LATENCY_TRACE=1` the object rows run in GDScript (its traces).

Parity (`game/tools/server_glue_verify.tscn`; with batch 2 PASS 84,784/84,784; the macOS debug library built from
the shared tree with these changes, through an overlay project; `game/bin` not
replaced): PASS 84,384/84,384, byte-identical:

- `ints` / `run_props`: every object row and event of 4 recorded kernel
  transcripts (sc_run, etl_run_combat, eub_run_combat, efb_run_combat: 24,548
  rows/events, 16,000 lines), 8 map packs, every line whole, made-up edge cases
  (-0.0, 9e15, inf, nan, typed arrays, non-Dictionary input);
- `missing_keys`: made-up cases;
- `remotes`: 32 live contexts on a real server scene (Eschaton, ESC boss, SC
  entry, EGY boss; puppets fresh, stale, hidden, of another map, freed in the
  frame; SceneTree, null and out-of-tree contexts);
- `coop_sends`: 300 made-up publications (189 with relays or resets: a
  teammate's hit, the client's own, an invisible admin's, an extra hit through
  the real `_extra_number`, blind clients, players elsewhere);
- `object_rows`: 240 cases on the live ESC boss and SC entry rooms, objects
  perturbed into every branch, solo / co-op / hidden-HP / the old law path,
  both runs from the same snapshot of the record and the objects (props and
  metas); summed over the cases: 22 gates, 2,342 floors, 1,479 un-gates, 2,182
  refusals, 2,323 refusal ends, 781 re-arms, 669 co-op resets, 41 hidden-HP
  rows, 1,237 targets, 15 client laws; `_refused` fired identically. Two
  fields read the clock (a co-op hold's tick, a relay's wall time) and are
  compared with the clock zeroed.
- One difference by design: where the GDScript would stop with a script error
  (a reset of an object that has no hit points, a freed player puppet), the
  native code reads a default and goes on.

Also: `publish_rows_native_verify` 142/142 with the glue on; boot check 0
script errors with the glue on and off, and with the shared `game/bin`
library (no `ServerGlue`: every call site falls back).

### Measured effect (8 players, ESC boss on a room host, combat, live-like reports; ports 1-5)

| | GLUE_NATIVE=0 | GLUE_NATIVE=1 |
|---|---|---|
| host busy avg / p95 ms | 3.81 / 10.85 | 3.95 / 11.11 |
| over16 per 10 s | 1.0 | 1.5 |
| rooms / publish / other ms a frame | 1.28 / 0.48 / 2.09 | 1.34 / 0.51 / 2.02 |
| `_state` (sig_state) / saves ms a frame | 0.30 / 1.03 | 0.30 / 1.04 |

Within this machine's noise: in this room the GDScript was ~0.3-0.5 ms of a
~4 ms frame; the frame is the kernel's step, the saves and the network,
native already.

### Measured effect, batches 1-2: 8 players spread over 8 ESC rooms on one room host

`sc_hosts_load.py --clients 8 --room esc_run@entry@default --spread
entry,path_0_4,path_0_1,engine,statue,path_1_2,gen_0,boss --combat
--live-reports --hosts 2`, `BARSTEAK_RUN_SEED=12345` (the same layout every
run), the same library both ways, alternating, 40 s windows. `HOST_WORK`
(instructions retired per simulated second, the perf session's
load-independent metric) and `HOST_CPU`:

| | GLUE_NATIVE=0 (3 runs) | GLUE_NATIVE=1 (3 runs) | change |
|---|---|---|---|
| G instructions / world s | 13.98, 14.07, 14.08 | 12.87, 12.70, 12.85 | -8.8 % |
| G cycles / world s | 3.87, 3.82, 3.77 | 3.63, 3.71, 3.58 | -4.7 % |
| host CPU ms / world s | 1045, 1028, 1013 | 978, 1005, 965 | -4.5 % |
| world speed (1.00 = real time) | 0.96, 0.97, 0.98 | 0.99, 0.99, 1.00 | |

The host's main thread was saturated in every run (CPU = wall); with the ports
it keeps real time. The rest of that host's work is the kernels' steps,
WorldStepper, the publication diff and the still-GDScript paths of section 6.

### Batch 2: `_state`'s head (2026-11-16), in the shared tree, not deployed

`retail_game.gd` `_state_observed` (moved verbatim out of `_state`: the
reply's rows by object id, rows below 0 that are no hidden-HP boss's dropped,
and the client's sightings / credit lows / absences of objects no longer
published dropped) -> `ServerGlue.state_observed`, behind `_glue_state` (the
library has it, `BARSTEAK_GLUE_NATIVE` not 0). Parity: 400 state replies made
from four live rooms' own publications (rows listed, missing, repeated,
unknown, below 0, hidden-HP, without props; requests empty or not), the
returned rows and the three Dictionaries byte-identical: PASS 400/400.
The credit loop (`_credit_from = id` ... `_credit_from = 0`, with the Toaster
session's `leech_credit` / `leech_by_credit` / `_toaster_combo_claim`) stays
GDScript for now.

Not done, and why (DECIDED 2026-11-16, the main session relayed the user's
"do what is best"): a native filter that lets only damage receivers and the
beacon reach `_state` (asked for by the perf session) is not behaviour-identical
as stated: `_state` also reads `expected.is_empty()` (pruning), `observed.is_empty()`
(`_coop_client`'s blind-client test), and non-receiver rows with hit points
(the stuck / re-send path, `_rearm`). It needs those reads moved first; next
batch.

### Batches 1-2 deployed

The main session deployed batches 1 and 2 in deploy-snap37 (2026-11-17 04:21
UTC) and snap38 (05:01 UTC): 0 script errors, room hosts healthy.

### Batch 3: `_state`'s credit loop (2026-11-17), in the shared tree, not deployed

`_state`'s loop over the request's rows is `_credit_loop` (the row
bookkeeping: refusals and their ends, gate reports, absences, hurtbox
resyncs, stuck re-sends, credit lows, the co-op ledger's view); its effects
moved verbatim into `_credit_absent` (an unseen kill), `_credit_resync` (a
hurtbox made again), `_credit_hit` (the credit: tallies, `on_damage`,
`take_damage`, own / hidden / co-op credits, extra hits) and `_gate_report`,
called through `_credit_callbacks()`. `ServerGlue.credit_loop`
(`server_glue_credit.cpp`) runs the bookkeeping natively and calls the same
GDScript at the same point in the same order, so an effect on one object is
seen by the rows after it exactly as before; `ServerGlue.coop_fresh` is
`_coop_fresh`. The Toaster session's leech lines are unchanged in `_state`
(`leech_credit`, `leech_by_credit`, `_toaster_combo_claim` after the loop);
`if leech_by_credit: leech_credit = true` follows each credit that reached
its receiver, as before. Switch: `_glue_credit` (a library with it,
`BARSTEAK_GLUE_NATIVE` not 0).

Parity: 600 loops (four live rooms' publications as the request; replies,
sightings, absences, stuck and missing timers, credit lows, refusals, gates,
pools, hidden-HP rows, co-op ledgers made up around them; solo and co-op),
both runs with recording effects that also do what the real ones do to the
loop's state: the return, the effects called (kind, arguments, order) and
every Dictionary after, identical: 3,296 credits, 1,124 gate reports, 96
unseen kills, 48 hurtbox resyncs called; plus 300 `_coop_fresh` cases. Real
combat: `boss_hp_wire_check` etl_run@boss, two players shooting, the same with
the glue off and on (75,598 / 75,340 damage reported per player; the boss not
down in 150 s both ways, no script errors). `toaster_finisher_leech_verify`
and `toaster_finisher_leech_wire_check` PASS with the glue on and off.

### Batch 4: the publication's node walk (2026-11-17), in the shared tree, not deployed

`_capture_children` dispatches to `ServerGlue.capture_walk`
(`server_glue_walk.cpp`) or `_capture_children_script` (the walk: its skips,
the pass through script-less nodes, the recursion), which call
`_capture_node` (every rule of the old walk, moved verbatim: geometry, chests,
pickups, receivers, shots, hurt boxes, interactables, sprites) for a node.
Natively the walk calls `_capture_node` only for a node one of its rules can
act on (a superset: a sprite that shows or is a shop's stock, a receiver's
method or group, a shot's or hurt box's method, an interactable, pickup,
chest or shot class, a collider of the geometry, EschatonDecor) and passes
through the rest (the fights' controllers, readouts, hidden art) as the
GDScript would after testing every rule. Switch: `_glue_walk`.

What the walk meets (MEASURED, idle rooms): Eschaton 185 script-less, 29
interactables, 20 sprites; the EGY boss 67 script-less, 39 + 7 + 4 script
nodes no rule acts on, 37 shown and 22 hidden sprites, 8 receivers; the
kernel rooms (ESC boss, SC entry) almost nothing (their objects are rows, not
nodes).

Parity: 42 walks (Eschaton, Home, ESC boss, SC entry, EGY boss, the Hive; 7
rounds a few frames apart, receivers' flashes due at random), both from the
same record and id-allocator state: rows, every record field the walk
writes, and the ids handed out (and their order) identical. Live, with an
8-player EGY boss fight: every publication walked both ways from the same
state (`X_WALK=check` in a scratch copy): 1,800 walks, 0 differences (with the
check's own artifacts removed: a node meta the first walk sets, and clock
readings in the co-op ledger).

### Measured effect, batches 1-4 (same load and method as batches 1-2 above)

| | GLUE_NATIVE=0 (2 runs) | GLUE_NATIVE=1 (2 runs) | change |
|---|---|---|---|
| G instructions / world s | 14.25, 14.31 | 12.76, 12.98 | -9.9 % |
| G cycles / world s | 3.85, 3.83 | 3.55, 3.61 | -6.8 % |
| host CPU ms / world s | 1037, 1032 | 955, 973 | -6.8 % |
| world speed | 0.96, 0.97 | 1.00, 1.00 | |

Batches 3-4 add about one point to batches 1-2 on this load: the walk barely
runs in kernel rooms (their objects are rows), and most replies credit
nothing. The walk's share is in Eschaton and the Godot-fight rooms.

### Batches 3-4 deployed (snap39, 2026-11-17 05:44 UTC)

### Batch 5: sprite rows in the walk (2026-11-17), in the shared tree, not deployed

`ServerGlue.capture_walk` makes a sprite's row itself when the sprite rule is
the only one that can act on it (a shown BpbSprite that is no receiver, shot,
hurt box, interactable, pickup or chest, nor a shop stand's stock): the row,
`_sprite_orientation` (ported), `NetCapture.absolute_z` (ported), the hat
stand's and shots' z, the variants, and under a receiver the hit-flash serial
(`HitFlash.level` ported; `sprite_flash`, the hurtbox link, the hurtbox's
vid). The sprite's own state is still read through its methods
(`current_state`, `current_state_index`, `playback_time_ms`); ids are handed
out through `record.ids.of` in the same order. With a latency trace or probe
on, sprites go through the GDScript (their traces). `_capture_node` calls per
walk (MEASURED): Eschaton 50 -> 34, EGY boss 102 -> 64, the Hive 53 -> 19.
Parity: the 42 static walks, and live both ways during an 8-player EGY fight
(hit flashes firing): 2,000 walks, 0 differences.

### Batch 6: the BPB wire reader (2026-11-17), in the shared tree, not deployed

`BpbWire` (native/src/bpb_wire.{h,cpp}) is `BpbReader` in C++, read for read
(varints, tags, length ranges, bytes, strings, sub-readers, `skip`, the same
`failed` rules); `BpbReader.open` hands it out (BARSTEAK_GLUE_NATIVE=0: the
GDScript reader), and `bpb_document.gd` takes either (its reader parameters
are `RefCounted`). The document building stays GDScript. Parity: all 81 .bpb
files of the project parsed both ways, the whole documents (every object,
field and order) identical. Parsing all 81: 12.99 s -> 8.70 s (-33 %): the part
of a process's first room build that parses art.

## 5. Verification of batches 1-6 (the shared tree with a scratch library; `game/bin` not replaced)

- Boot check (`--port=0 --max-clients=4 --map=eschaton --duration=8`): 0 script
  errors with the new library (glue on and `BARSTEAK_GLUE_NATIVE=0`) and with the
  current `game/bin` library (every port falls back).
- `server_glue_verify` PASS (glue on and off), `publish_rows_native_verify`
  142/142, `starbreak_server_verify` 42/42, `full_run_playable_verify` sc_run
  858/858, efb_run 438/438, eub_run 386/386, etl_run 771/771,
  `full_run_cache_verify` 22/22, `full_run_friendly_verify` 6/6,
  `egy_run_game_verify` 47/47, `derelict_mid_coop_verify` 8/8.
- Batches 3-4 (the shared tree, a fresh build, 2026-11-17): `server_glue_verify`
  86,234/86,234; boot clean (glue on, off, the `game/bin` library);
  `publish_rows_native_verify` 142/142; `starbreak_server_verify` 42/42;
  `full_run_playable_verify` sc 858, efb 438, eub 386, etl 771;
  `full_run_cache_verify` 22/22; `egy_run_game_verify` 47/47;
  `derelict_mid_coop_verify` 8/8; `toaster_finisher_leech_verify` PASS (glue
  on and off); wire PASS `toaster_finisher_leech`, `cluster_pools`,
  `hp_cap_rejoin`, `peer_relay`, `extra_shells`, `egy_gen_hittable`,
  `room_host`.
- Batches 5-6 (the shared tree, fresh builds): `server_glue_verify` 86,234 then
  86,315 (with the BPB part); `publish_rows_native_verify` 142/142;
  `starbreak_server_verify` 42/42; `full_run_playable_verify` sc 858, efb 438,
  eub 386, etl 771; `egy_run_game_verify` 47/47; `derelict_mid_coop_verify`
  8/8; `toaster_finisher_leech_verify` PASS; wire PASS `egy_gen_hittable`,
  `extra_shells`, `peer_relay`, `room_host`; boot clean with the glue on, off,
  and on the `game/bin` library.
- `boss_hp_wire_check` eub_run@boss, 2 players, `--kill`: fails "the boss fell
  within 200 s" identically with `BARSTEAK_GLUE_NATIVE=0` (pre-existing: the
  admin `/kill` does not finish the Underground Base boss there; not this work).
- `friends_wire_check` (it always runs the shared `game/bin` library, so none of
  this is active there): fails on a `/link` line in the `/friend` help reply,
  another session's new command; not this work.
- Wire checks, glue on (Godot pointed at the overlay): PASS `cluster_pools`,
  `hp_cap_rejoin`, `peer_relay`, `extra_shells`, `egy_gen_hittable`,
  `room_host` (26/26). Failing the same way with `BARSTEAK_GLUE_NATIVE=0`
  (pre-existing, not this work): `kernel_events` check 3 (positions sent to
  ice.mcharger / ice.miteball flying their own law: every run) and check 1 (an
  ice.msswing sound 400-990 ms after its object's create read as a late "birth
  sound": glue off failed 3 of 7 runs, all ports on 6 of 6, any one port off
  about half). INFERRED: ice.msswing is a mob's swing, not a birth sound; the
  check counts it when the mob spawns after the player's CreateWorld, which
  depends on how soon the player arrives (a faster server: more often). Rows
  were compared both ways live in the same runs (every publication, the
  GDScript and the native object rows from the same state: 0 differences in
  value or in law identity), and the rate does not follow any one port.
  `hidden_anchor` (the check reads a terrain
  row's `ymp_`, which the wire omits at 0), the `boss_hp` `--kill` case above,
  `friends` above.

## 6. What is left, and why it stays GDScript (DECIDED 2026-11-17)

GDScript self time after batches 1-4 (MEASURED, the same profiler and loads
as section 1, 8 players): ESC boss 22 ms a second (from 129), EGY boss 38 (from
136), Eschaton 28 (from 49); batches 5-6 lower the walk's and first builds'
share further. Profiled numbers are about twice real time, so what is left is
under 0.5 ms of a real frame in the worst room. In the ESC/SC rooms the frame
is now the kernels' steps, WorldStepper, the publication diff and the saves
(native).

The rest is a long tail, each item at most 1-2 ms a second profiled:

- full_run.gd's per-step glue (`_players`, `WorldHost.players_for_controller`,
  `_poll` / `_native_event` dispatch, `_refresh_links`, `_check_boundaries`) and
  `native_run_bridge.gd send`'s JSON text. A port either redoes the engine's
  float32 vector math in C++ (player boxes and centres: a last-bit difference
  would change the kernel's input) or still calls each player's GDScript
  methods; the JSON text needs a Dictionary entry in FullRunKernel (the perf
  session's file).
- `_state`'s per-reply calls (`update_native`, `_sync_level`, `_toaster_sound`,
  `_extra_hit_controls`, ...) and `_credit_hit`'s effects: per reply / per
  credited hit, small, and mostly calls into the Godot objects and the Toaster
  code.
- The walk's remaining per-node GDScript (`_capture_node`): interactables
  (shops, stations, portals: one branch each), `_capture_receiver`, shots' and
  hurt boxes' rows, the geometry capture (`retail_geometry.gd`); their data is
  the Godot objects' own state.
- `WorldObject.set_props` and its refreshes (art, body, hurt boxes, interact,
  readout) per kernel update: shared with the game client.
- The Godot-side fights (EGY, the Hive, the Godot SC arena: `egy_fight.gd`,
  `egy_enemy.gd`, ...): the single-player game's own code, whose per-step
  halves are native already (section 3).
- BPB document building (`BpbDocument._parse_*`) after the native reader: a
  process's first build only.

Decision: these stay GDScript. Each port would cost more risk (wire
differences, the game client's shared code) than the CPU it saves; none is
what a player feels. Revisit an item only if a measurement shows it on a hot
path again (the tools: research/tools/perf/glue/, BARSTEAK_SCRIPT_PROFILE).

### The two native loops' own cost (perf session's profile, 2026-11-17)

The perf session's sample of a room host (6 ESC rooms, real time) put
`ServerGlue::object_rows` at 13.9 % and `ServerGlue::credit_loop` at 9.9 % of
the main thread. Inside them (MEASURED, that sample):

- object_rows: 840 of 1,740 samples are `props.duplicate(true)`, nearly all of
  it malloc (Godot's Dictionary allocates every entry). A row has 14.4 keys on
  average; its only containers are `move`, `animprops` and
  `interactdescription`, so a shallow copy would not save the allocations.
  62 % of rows (485,853 of 782,858, ESC spread, 30 s) equal the row last
  published, but a row is made of the object's props, its metas and the
  record's ledgers (co-op values, gates, floors, refusals), so knowing it is
  unchanged means building it first: reusing the last Dictionary (as the
  Eschaton decoration rows do) would save no allocation, and the hub rooms
  edit rows after `object_rows` (`hub_rows`), which a published row must
  never be. DECIDED: the copy stays.
- credit_loop: 906 of 1,238 samples are the GDScript effects it calls
  (`_credit_hit` and its `on_damage`), 163 `PublishRows::credit_candidates`,
  40 building key Strings per lookup. The last is fixed (batch 7); the effects
  are the game's own code (section 6).

### Batch 7: credit_loop's keys (2026-11-17), in the shared tree, not deployed

`server_glue_credit.cpp` looks rows up with static key Strings instead of
building each key from text per lookup. No behaviour change:
server_glue_verify PASS 86,315/86,315 (credit_loop 900 cases, effects called
identically: hit 2,374, gate 1,464, resync 66, absent 74). Too small to show
in HOST_WORK; not A/B measured.
