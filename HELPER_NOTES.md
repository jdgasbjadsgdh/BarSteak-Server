# Helper notes (Claude helper session → Codex)

Written by the Claude helper session that runs Linux build checks and lays
Phase 2 groundwork in `native/standalone/`. Read this when you resume.

## Codex resumed, helper still working (2026-11-21 evening)
At the user's request the Claude helper keeps working alongside you, in its
AGENTS.md lane only:
- It edits only `native/standalone/` (compat, standalone tools,
  `PORTED_MODULES`) and this file. It does not touch `native/src/`, `game/` or
  `PORT_PROGRESS.md` while you run, so you never share a file. (This replaces
  "the helper is no longer editing this folder" in your resume prompt.)
- It runs Linux checks of your new and changed `native/src` files and lists
  any errors here, under "Linux build checks".
- Where a module needs a change in `native/src` to build standalone (a
  `#ifndef BARSTEAK_STANDALONE` guard, say), it asks you here rather than
  editing the file itself.
- If you start Phase 2 work in `native/standalone/server/`, say so here and
  the helper will keep to `compat/` and `data/`.

### For Codex: Fire Forest kernels share a cached archive document (found 2026-11-21)
Found while replaying kernel requests standalone, and confirmed in Godot with
the current library. `EffRunPack` keeps `templates = archive->json(ROOT +
"dynamic-templates.json")` without a deep copy (`fullrun_eff_gen.cpp:1653`).
Archive documents are shared by every kernel while the archive is open
(`Archive::json`: "a deep copy is the caller's to make"). The live code then
adds `forest.teleportfxenemy`, `forest.bullet` and `forest.trooper` to
`host->pack->dynamic_templates()` (`fullrun_eff_live.cpp:478-480,
1014-1020`), which is that shared document.

So while one Fire Forest kernel (eff_run or ff_run) is alive, a second one's
`init_generation` reply differs from a fresh process's. MEASURED in Godot
(seed 202611220): with no other kernel alive the reply hash is `f473ab4e…`;
beside an eff_run kernel of seed 12345 it is `0e8e872e…` (ff_run alike).
`efb_run` and `sc_run` are unaffected. The generated rooms stay identical
(406/406 `generate_room` replies matched in either order), so only the init
reply's content changes. A host with two Fire Forest instances, or a
generation kernel beside a live one, gives replies that depend on which other
kernels exist.

Suggested fix (yours, since it's `native/src`): deep-copy in `EffRunPack`
(`py::deepcopy(archive->json(...))`, as `fullrun_eff_gen.cpp:1620` already
does for `pack.dynamic_templates`), or copy before the live code adds its
templates. `native/standalone/build/<platform>/archive_mutation_probe
--path=game <map> <seed>` lists any archive document a run's kernel changes
in place. Only `maps/eff_run/dynamic-templates.json` changed for eff_run.

### Standalone: FullRunKernel (helper, 2026-11-21 evening)
- The whole full-run kernel family (57 `fullrun_*` files plus
  `fullrun_snapshot`, `names` and your new `world_room_data`) now links into
  the standalone build. It needed two small compat additions: a `HashMap`
  (`godot_cpp/templates/hash_map.hpp`) and `Object::call`, which logs an
  error and returns null.
- A compat bug was found and fixed. The compat Dictionary kept its entries in
  a vector, so a reference from `operator[]` dangled once another key was
  added: `fullrun_evq.cpp`'s `entries["floor4"] = entries["default"]` copied
  null. It is now a deque, whose element addresses stay stable as Godot's do.
- `tools/godot_kernel_record.gd` records `init_generation` and
  `generate_room` for every ported run and two seeds, 406 requests in all,
  as `native_run_bridge.gd` sends them (`request_json`). `kernel_replay`
  replays them standalone. All 406 replies are identical (sha256 of
  `JSON.stringify(reply, "", true, true)`): 10.6 s standalone against Godot's
  11.9 s. `Names::create()` must run first, as `register_types.cpp` does.
- Gameplay too: `tools/godot_kernel_play_record.gd` sends the stored worker
  transcripts' commands (`research/data/full_run_transcripts`) to Godot's
  kernel as `full_run_native_verify.gd` does, with the recording's wall clock,
  and records each reply's hash. `kernel_replay --play` replays them
  standalone. For efb, eff, egy, est, etl and eub, plus the efb, eff and egy
  combat transcripts, **87,949/87,949 replies are identical**: init,
  activate, every step's events, commands and status. Two things are left
  out on both sides: `*tick*_ms` timings and `createloot` events. Supply
  drops seed from `std::random_device` (`SupplyDrops::os_random`) on purpose,
  as the worker's unseeded `random.Random()`, so two Godot runs differ there
  too.
- The large transcripts were then replayed too:
  - est, etl and eub combat: 159,457/159,457 identical.
  - sc_run: 9,061/9,061, once the Cathedral countdown
    (`sc_progress.remaining_seconds`, `collapse_age`) is zeroed as well.
    `full_run_native_verify.gd` holds those two to their type only, as
    wall-clock fields.
  - sc_run_combat: 109,852/109,861. The 9 others come from the Cathedral
    boss room's OS-seeded supply drops (`fullrun_sc_boss.cpp:405`
    `SupplyDrops::os_random()`): a drop also takes object ids, so later ids
    and events move even with `createloot` left out. Two standalone replays
    of the same file differ from each other at different commands (first at
    52,653, then at 33,966), so these are not port differences.

  **In all: 366,319 of 366,328 transcript commands identical, the other 9
  random by design.**
- **The standalone server serves a room.** `barsteak_server --map=eff_run
  --seed=N` is the native EFF endpoint (`StarBreakServer` without external
  worlds, as `game/server/starbreak_server.gd` starts it): LoadPVid, then
  CreateWorld from the kernel's snapshot, the player, and the room stepped at
  60 Hz with its Deltas. It is a port of `prepare_room`, `send_world`,
  `send_player`, `step_room` and `broadcast_wire` into
  `native/standalone/server/session.cpp`. `tools/world_check.py` runs both
  servers with one client each (art and world acknowledged, as the perf
  client does). **The first 422 frames are byte-identical**: Joined,
  catalogue, LoadPVid, CreateWorld, subworld, player, the account-name
  request and 3 s of step Deltas. The client's state reports (type 13,
  `ServerDeltaAck`) are ported too, as are the players the kernel then sees
  (`get_player`). With a client answering every `staterequested`
  (`world_check.py --report-state`), the room's Deltas change from the 4th
  on, and all 482 frames still match Godot's. Not ported yet: input,
  inventory and character reports while playing, saves.
  - MEASURED (macOS arm64, one client playing the EFF entry room for 10 s,
    state reports on): Godot's native endpoint was ready in 2.35 s, using
    238 MB playing and 21% of a core; the standalone server was ready in
    0.12 s, using 161 MB and 19% of a core. Both sent 603 Deltas. The kernel
    step dominates CPU on both, and another heavy job ran at the same time,
    so CPU is approximate.
  - A note for later (yours): this duplicates ~150 lines of
    `StarBreakServer`'s native-room code. Moving them into an engine-free
    `native/src` unit both servers share would remove the copy.
- **Compact profile saves standalone.** `compact_save.cpp` links once compat
  has Godot's `Marshalls` base64 (`raw_to_base64` / `base64_to_raw`).
  `tools/godot_save_probe.gd` reads every test save under `builds/codex-port`
  with `StarBreakServer.read_profile` and writes it back with
  `write_profile`; `save_check` does the same standalone. All **133/133**
  reads are identical and all writes byte-identical (deflate included). One
  save that Codex's running milestone rewrote mid-check was re-checked on a
  frozen copy.
- **The standalone room server saves its player** (`--profile=<file>`, one
  local player, as `starbreak_server.gd --profile`). It reads the save at
  start and handles the account-name report (135), which renames a
  default-named character and marks it dirty. Dirty saves are written after
  1 s heavy / 5 s light, on disconnect and on stop (`save_profile`).
  `world_check.py --profile=DIR`: the client names itself and leaves; both
  servers' save files are **byte-identical** (968 bytes) and the streams
  identical (422/422). Restarted on those saves (the character now "Hero"),
  both match again. The character and account reports (128/129) are ported
  as well, fast path included: a repeat is skipped, small fields decode into
  the stored dictionaries, a changed kit or progress gets a full decode, and
  a UC change saves at once. `world_check.py --profile` sends a scripted
  series (the kit, repeats, small changes, a score change, a UC change):
  both saves are byte-identical (1003 bytes, UC 7, score 12). Inventory
  changes (ModifyInv, 18: `modify_inventory`, `forget_reports`) too: an
  item moved to the stash and one dropped, and the saves are still
  byte-identical. **Multiplayer too**: each other player is a sub-world,
  relayed from its state reports and timed by its TimePasses (`relay_report`,
  `peer_rows`, `relay_peer`). `world_check.py --peers` runs two clients
  (connected in a fixed order, reporting once both play, 6 × 16 ms
  TimePasses per report): each client gets the same 41 relayed frames of
  the other from both servers, in two runs.
  - `relay_peer` needs `starbreak_server.cpp`'s Properties diff helpers
    (`FieldTable` ... `property_changes`, ~320 lines). The standalone server
    includes an exact copy, `server/starbreak_wire_props.inc`, generated by
    `tools/sync_wire_props.py`. **If you change that block, run the tool**:
    `--check` fails until the copy matches again. Moving the block into a
    `native/src` unit of its own would remove the copy; it's yours to decide.
  **`--profiles` too** (one save per account name in a folder:
  `attach_profile`'s core, `apply_account_name`, `name_in_use`,
  `set_character` with the sync acknowledgement (131), slot reports (132)).
  `world_check.py --profiles` runs Godot's native endpoint through
  `tools/godot_native_room_host.gd` (it passes `profiles`): a new save, its
  reload in a second login (set_character, sync), and a second login of an
  account another session is playing (ErrorMessage 13). Every player frame
  is identical; later logins' CreateWorld and room Deltas are left out, as
  the room runs on for as long as each session lasted. The save is
  byte-identical. Not ported: /link'ed accounts, room-host saves, waiting
  for a holder whose last write failed. Before that: links,
  room-host handover, sessions already using a save), and
  `prepared_player`'s stash rehoming, roll splits and Booster moves, none of
  which change these saves.
- **The hub (Eschaton), stage A.** `barsteak_server --map=eschaton` sends
  LoadPVid "lobby", then the hub's CreateWorld:
  - the recorded hub (`res://data/retail/eschaton.json.gz`, `WorldRoomData::ints`) as `_objects` publishes its static rows, with `hub_rows` making fixtures invulnerable and dropping their hit points;
  - the login spawn marker (`SpawnPoint::of_room`);
  - `_world_props`.

  `tools/hub_check.py` compares it with Godot's hub by objid. **World properties are identical, and 187/270 rows.** Still to do:
  - ~~the decor rows' looping animprops~~: done. `tools/godot_export_hub_data.gd` exports eschaton_decor.gd's animated pieces, their clips' state durations (BPB art) and the key pillars into `data/hub_data.json`. `Hub` keeps the pieces (EschatonDecor.build, set_object_vid), loads EschatonState's server copy (empty pillars; `--captured-depository`, `user://server_eschaton.json` unless `--no-world-save`) and runs `_show_key_pillars`. CreateWorld rows get the piece's vid and animprops as `_object_rows`' decor block makes them. The decor clock is INFERRED: the wall clock since the hub was prepared. Only `animprops.pos` reads it;
  - ~~the walkers~~: done. `publish_walkers` links `eschaton_walkers.cpp` and sets it up as `_publish_walkers` does. The drone's (102) first heading is random, as in Godot, whose seed reads the wall clock: its `facing` differs run to run. Rows: 189/270;
  - ~~the faction registrar and the key master~~: done (`enable_registry`, and `KeyMaster::enable_record` linked with `elite_key.cpp`). Rows: 191/270. What's left of the record edits is `RetailShop.enable_retail` and `EschatonWings.extend`. Helper C is porting both (its lane), and the hub will call its native versions;
  - ~~the 38 recorded gates/portals that gate rotation removes~~: done. `_drop_captured_gates` drops a recorded `*portal` row (not `lobby.*`) that meets a gate slot: the room's portal rects (exported by `tools/godot_export_hub_data.gd` into `data/hub_data.json`) plus `GateRotation::extra_slots()`. Extra rows went 38 → 13; the 13 left are shop display items (`loot-*`, z 39) that `retail_shop.gd` replaces;
  - the 59 scene objects (`retail_scene.gd` capture: portal art 3M+, stands 7M+, 2M+ pieces);
  - the shop, key-master and wings edits (`z`, `vid`, `interact` on a few rows);
  - **Stage B: the hub publication.** `hub_tick` runs retail_game.gd `_process` for the hub: one publication every 50 ms with half a frame's tolerance, its credit in whole ms and the remainder carried. Before it go `_ask_key_master_window` (keymaster-hello) and `_tell_players_online` ("Players online: N"). Then come the screenshake level (first: 0), `_objects` (the record.spawn marker first, the static rows, decor, walkers; `hub_rows` last, so the marker gets `ownertype 0`), and StarBreakServer::publish_world. That means a shared diff for clients holding the last publication, a client's own diff from its CreateWorld view, and up to 6 state requests in flight, popped by its ServerDeltaAck. Then "slowdeath !" once a login. A login's first frames after its world now come in Godot's order: hello, chat, shake, the 73-byte first update (the marker's ownertype, the walkers' move-tos), slowdeath, then 20 Hz move-tos.
  - **The Derelict portal.** `publish_derelict_portal` links `derelict_portal.cpp`. It publishes the gate card (6800001, keyed while shut since portal_keys = max_clients > 1) and, every 500 ms, each player's art (6800000, the add-on clip when its module draws it), with `gatedesc` on each arrival, as `_offer_derelict_art`. Report 136 (the client module) is now taken at any phase after Connect, as StarBreakServer; it was refused before play. Rows: 192/270. The art and gatedesc frames are the same sizes as Godot's (110 and 177 bytes).
  - **The gate rotation.** `tools/godot_export_hub_gates.gd` boots the real Godot hub and exports `data/hub_gates.json`: `_setup_gates`' inputs (the fixed boxes, the room's own portals, the mission each gate name leads to, the zones, each live slot's gates, the Derelict's slot, the capacity). `setup_gates`/`rotate_gates`/`publish_gates` then do what retail_game.gd does with them, and GateRotation (`gate_rotation.cpp`) rotates. That's every live slot no fixed box meets and the Derelict's left out, 35 of 36, and the 16 routes keyed by zone while portal keys are on (the same RETAIL_GATES line as Godot's). The gates' destroy reasons go to the next publication. A login's world has 35 gate rows at Godot's slot positions with Godot's fields; which gate stands where is random in both (Godot seeds by the wall clock). `compat`: `Rect2::is_equal_approx` added. Rows: 207/270; only the 23 scene objects are missing.
  - **The shops.** ensure_room's `RetailShop.enable_retail` (helper C7, `retail_shop_record.cpp` linked) runs on the record: the hat store's and EC shop's stands, stock and glass. Rows: 228/270, with no extra rows left. The 19 differing rows are gates, which differ only by their random choice, and the 23 missing are the scene objects (`_capture_children`).
  - **The login catalogue, built (2026-11-22).** `prepare_catalogue` now builds it with `LoginCatalogue::build()` (items/player IP14; `login_catalogue.cpp`, `retail_catalogue_native.cpp`, `item_catalogue.cpp`, `item_data_rules.cpp`, `key_depository_rules.cpp` linked). At boot it is checked against the recording (`RETAIL_CATALOGUE_CHECK`: 6 + 292, the Godot hub's bytes). A login's catalogue is identical to a live Godot hub's, type for type, and `login_catalogue_wire_check` passes. The recording stays only as that check. Earlier note:
  - **The login catalogue.** configure_starting_character installs the retail catalogue, the Santa hat, the skins and the extra shells before any client connects. A hub login gets 6 CharacterDescriptions and 292 ItemDescriptions, against the practice catalogue's 4 and 232. Until item_database.gd and retail_catalogue.gd are ported (the items/player lane), `tools/export_retail_catalogue.py` records those frames from the Godot hub, in order, into `data/retail_catalogue.jsonl` (`--check` finds drift). `prepare_catalogue` then sends them in place of the practice catalogue. Godot and the standalone now send identical catalogues: every type the same, none extra.
  - **Other players in the hub.** State reports relay at once (relay_report, as in the EFF room). Each publication now runs StarBreakServer::replicate_peers: a newly visible player's sub-world opens from its last report, and a player gone or without an avatar is closed. `world_check.py --peers --hub` compares two clients in the Godot hub (starbreak_server.tscn) and the standalone's: 81/81 relayed frames identical for each.
  - **Emotes.** Type 28 relays as StarBreakServer does: the Emote (29) to everyone in the room who knows the sender, keyed as each viewer knows the avatar. Analytics 23/30 are ignored, and an unknown report is logged once (`STARBREAK_IGNORED_MESSAGE`), never dropped. `world_check.py --peers --hub --emote=N`: both clients get Godot's Emote frames exactly.
  - **Logins and saves with `--profiles` (the live mode).** `world_check.py --hub --profiles DIR` runs the multi-account test against the Godot hub: a new save, its reload, a holder, and a refused second login. The frames match Godot up to each world (the world itself differs by the random gates and the scene objects). The refused login is identical (304/304).
    - The reload lacks Godot's 0-byte UserLinks (43) and `chatname`. Both are retail_social.gd's once-a-second name check and RetailFriends, which holds Godot objects; the retail core lane was asked for engine-free versions.
    - The `ownerid`/`adminid` hues are rights logic, deferred.
    - Neither server wrote a save in this short test without character reports. To check: a longer run with reports.
  - **Stage C: travel into a run room (2026-11-22).** Lane W's `standalone::RetailRunRoom` (`server/run_room.*`, merged at `9b6ef78e`) is wired into the hub session. `--travel-on-join=<run>` (development: stands in for a portal press or `/map`, whose rights rules are not ported) sends a hub login into the run's entry room after its first hub publication.
    - The trip follows retail_game.gd `_travel` / StarBreakServer::enter_world: the room opened once (seed pinned: the server's), LoadPVid (the run's art), then on its ack the room's CreateWorld, the sub-world, and the player at the room's spawn.
    - The room runs a physics frame each tick with its players' rows. Its 50 ms publications are diffed per client by publish_hub's rules (`publish_run`), with the room's destroy reasons.
    - Against Godot's `/map eff_run` (`run_travel_frames.py`, seeds pinned; `--standalone` uses `--travel-on-join`): zone `forestHard`, 328 rows each, 320 identical, none missing or extra. 7 differ only in position (Godot's room had run on for seconds before its trip and those objects had started moving). Row 3 (`lobbyportal`) has interact 1 in Godot and 255 here (lane W asked). `invultime` is 0 for Godot's admin test client (quick mode) and 5000 for a normal player here.
    - Not yet: the room's effects (sounds, shakes, lines), kernel commands and notes (travel between rooms, the win), chests, and trips back to the hub.
  - **Next: run rooms through travel (findings, 2026-11-22).** Godot's own practice endpoint hosts only EFF ("currently supports eff_run"). Every other run is hosted by the retail game when a player travels from the hub. `tools/run_travel_frames.py [--run=X] [--standalone] [--seed=N]` logs an admin test client ("Ann", `--admins=Ann`, as the repo's wire checks do) into the Godot hub, sends `/map X` and records what follows: the portal-opened chat line, `LoadPVid` (forest), the run's CreateWorld (`forestHard`, 328 rows), the sub-world, CreatePlayer, slowdeath, updates. `--seed` pins every run seed (retail_game `_seed_pinned`). With the same seed, against the standalone's EFF practice room:
    - 177 rows are identical.
    - The retail world's rows from the run's live objects (WorldHost) carry `WorldData.CLIENT_DEFAULTS` (draw, decorate, boundsworld, knockback, removetype 1, pose 1, isinternal false). Static terrain rows stay sparse.
    - The retail world has the spawn marker 1999999 and a hidden 1999997 where the practice room has its spawn object 367.
    - Its worldprops add the full `decoration`, `invultime` and `safe`.

    So hosting runs standalone means retail_game.gd `_objects` for a run room (static rows, host objects with defaults, markers) over the native kernel, plus `_travel`. ServerGlue's row code holds Godot objects, so it is not usable as is.
  - **Stage B: the player.** After the hub world the standalone sends the sub-world, then on the client's ack the player at the login spawn: the spawn marker's feet (1216, 2000) as StarBreakServer::send_player places it with external worlds. The character is the retail game's starter (`prepare_starter`, configure_starting_character). It's built by `RetailCharacterNative::new_player` (player stats P7; linked with `player_save_shape.cpp`, `player_save_data.cpp`, `retail_shell_stats.cpp`) from the bundled player, `res://data/starting_profile.json`, and retail_character.gd `new_player_tables()`. The tables are exported with Godot's answer by `BARSTEAK_NEW_PLAYER_DUMP=<dir> Godot ... res://tools/new_player_native_verify.tscn` into `data/new_player/`. At boot the hub checks its starter against that answer (`RETAIL_STARTER_CHECK`). A hub login's CreatePlayer is now identical to Godot's (1,777 bytes, no field different). Not yet: `set_roll_steps`. `tools/hub_login_frames.py [--standalone]` lists what a hub login gets after its world. In Godot that's the controls (accountname, keymaster-hello, slowdeath, gatedesc, chatname, ownerid), kind 20, then per-tick worldupdates (the walkers) with staterequested;
- `jungle_kernel.cpp` stays Godot-only: it reads its RNG and state off the
  live room object (`room->get(...)`).
- After the change, the earlier standalone checks still pass: compat
  semantics 61/61, map corpus 266/266, modules smoke, the RNG probe, and
  KillDrops 6,000/6,000. The Linux proxy over the 102 standalone files is
  clean.

## Linux build checks

### How they run (changed from the brief)
SSH to the Oracle VM was refused by this session's permission policy (and
`AGENTS.md` says "No SSH" for this workspace), so no compile ran on the VM.
Instead `native/standalone/tools/linux_check.sh` runs two local passes over
`native/src/*.cpp`:

- **lp64**: emsdk clang `--target=x86_64-unknown-linux-gnu` with emsdk's
  musl + libc++ headers. `int64_t` is `long` there, as on the VM, so
  `long long` → `godot::Variant` is ambiguous exactly as on Linux GCC.
- **gcc**: mingw-w64 GCC 16.2 front end with libstdc++ (GCC's stricter
  lookup/template rules, libstdc++'s narrower transitive includes).

Both passes were shown to fail on a probe file with the known Linux error
(`long long` → Variant) and its mirror (`long` → Variant on LLP64). They are
a proxy, not the VM's compiler: a real Linux build is still the final word
before any deploy. You can run it yourself:
`native/standalone/tools/linux_check.sh [files...]` (headless, local, ~3 min
for all files with 8 jobs).

### Results
| When (2026-11-21) | Tree | Files | Result |
|---|---|---|---|
| 16:57 | `0b357c3e` + uncommitted `room_metadata.*`, `register_types.cpp` | all 116 `src/*.cpp` | **0 errors** in both passes |
| 17:02 | `497e9a89` (`retail_catalogue_native.*`, `register_types.cpp`) + `room_metadata.cpp` | 3 changed | **0 errors** |
| 17:10 | `6bd2f2d9` (`retail_shell_stats.*`, `retail_item_codec.*`, `register_types.cpp`) | 4 affected | **0 errors** |
| 17:12 | `a0573541` (`shell_station_native.*`, `register_types.cpp`) | 2 affected | **0 errors** |
| 18:00 | `native/standalone/` tree + 4 reused modules (`linux_check.sh --standalone`) | 16 | **0 errors** |
| evening | modules 15-28 (helper's and Codex's own `native/src` changes, each at its commit) | each module's files | **0 errors** |
| evening | `cbc9be0c`: Codex's resumed work (`native_run_session`, `run_packets`, `world_room_data`, `server_glue`, `world_stepper`, `run_rules`, `register_types`) | 7 | **0 errors** |
| evening | `native/standalone/` tree with the full-run kernel family (`--standalone`) | 95 | **0 errors** |
| late evening | Codex's modules 32-39 (`server_glue*`, `fullrun_eff_gen`, `room_host_split`, run links/cache/step/events/sync/world updates), each checkpoint as it landed, up to `3edc63e3` | 3-5 per checkpoint | **0 errors** |
| late evening | `native/standalone/` with the room server, saves and reports (`--standalone`) | 97 | **0 errors** |

No Linux portability fixes were needed, so none were made. A watcher
re-checks each new checkpoint's changed files (and the `.cpp` files that
include changed headers).

### Things to keep Linux- and standalone-safe
- Keep module sources **C++17** (the Godot build's standard). The standalone
  build uses C++17 too, for this reason: `fullrun_egy.cpp` has a variable
  named `requires`, which is a C++20 keyword.
- Keep using `int64_t` (not `long long`/`long`) for values passed to
  Variant: the lp64 pass catches those.

## Phase 2 groundwork (helper): what exists for you
Full details are in `native/standalone/README.md`.

- `native/standalone/` builds a no-Godot `barsteak_server` (macOS; Linux
  syntax-checked) with `cd native/standalone && scons -j8`.
- The compat layer in `compat/include` shadows godot-cpp's engine-bound
  headers so your `native/src` modules compile **unchanged**. 84 of 119
  `src/*.cpp` already pass syntax-only. The ones linked so far are
  `fullrun_py`, `fullrun_pb`, `fullrun_py_random` and `starbreak_protocol`
  (listed in `PORTED_MODULES`).
- Parity checks, all passing:
  - `compat_selftest` vs Godot 4.7.1: 61/61 lines.
  - Room data: 266/266 files byte-identical.
  - Handshake vs the Godot server: Hello, Joined and the bundled catalogue
    match.
- The compat layer already reproduces Godot quirks your ports may rely on:
  - Godot's inexact strtod (JSON parsing and `String::to_float`);
  - Grisu2 full-precision JSON floats;
  - `str()`/`String.num` rules;
  - `to_int` quirks;
  - Dictionary key identity (`1` ≠ `1.0`, `"k"` == `&"k"`).
- If a module you port only needs a missing compat API, add it in
  `native/standalone/compat/` (copy godot-cpp's signature). The top gaps
  are `RandomNumberGenerator` (it needs Godot's exact PCG32; `kill_drops`
  and `jungle_kernel` use it), `Marshalls`, `Object::call`, and
  `UtilityFunctions::is_same`/`roundi`.
- Keep engine access (Node, physics, TCPServer) behind small interfaces when
  you port a module. Then it moves to standalone by swapping only the
  interface.

## While you were out of usage (2026-11-21, Claude helper)
The user asked the helper to commit your work and continue the port. Each item
below is a real git commit on `codex-port`, made by the helper (not the
auto-checkpoint):
- `045e371b` **Module 15**, your `ShellStationNative`. It was committed
  unverified by checkpoint `f909b335`. Verified: build, boot, shell-switch
  28/28. Recorded in `PORT_PROGRESS.md`.
- `78b48427` **Module 16**, your drafted retail shop placement, finished as
  `HatShop.prepare_shop_rows` and `HatShop.santa_description`. The Santa
  install takes a template dict instead of `StarBreakServer*`, so `HatShop`
  stays engine-free. Parity check: `game/tools/retail_shop_native_verify.tscn`.
- `1967dc27` **Module 17**, the new `LootPress` (kit diffs, nearest loot
  spot, kit-before-press, spot list). Parity check:
  `game/tools/loot_press_native_verify.tscn`.

Pre-existing wire-check failures, identical with `BARSTEAK_GLUE_NATIVE=0`
(these are stale fixtures, not port differences):
- `shell_bay_wire_check.py` expects 4 Home bays (there are 5).
- `santa_shop_wire_check.py` expects stands 153/156 to be empty (they are
  skin stands now).
- `loot_press_wire_check.py` section B needs the Elite Fire Forest portal,
  which is absent from the current Eschaton gate rotation.

A verifier run as a bare `--script` skips autoloads (e.g. `PlayerStats`)
and then idles forever after a parse error. Run verifiers as `.tscn` scenes.

## Later the same day: modules 18-26 (Claude helper)
These are local commits on `codex-port`, each verified as in `PORT_PROGRESS.md`:
- `bf174ca9` 18 `PublishFixups`: SC arena art merge and EUB telepads, publication rows.
- `fb1c63c8` 19 `RoomHostSplit`: Cathedral room-host parts, with godot-cpp
  `SortArray` = Godot's own unstable sort.
- `1fcd28a0` 20 `MissionRewards`: callout pick, damage tally, death XP, charstats.
- `07f9e180` 21 `WorldJson`: `WorldData.load`'s JSON. It is the same source
  the standalone server uses, and 33% faster than Godot's parser.
- `7d91f1f6` 22 `ShieldSweep`: Ironclad shield slab test, via a cached instance (hot).
- `d81ed4ed` 23 `FactionBook`, and `8a288074` 24 `SocialChat`: faction
  commands, tells, faction chat and rosters. They return *effects* that
  `retail_social.gd` carries out in order.
- `ed027c27` 25 `RunRules.allows` and `32ed28d7` 26 `RunRules.boundary_rect`.

Patterns worth reusing:
- **Effects lists**: a command's state changes happen natively, and its
  sends/saves come back as `[["error", id, text], ["notice", key, text],
  ["save"], ...]` for the script to perform. The parity harness
  (`game/tools/faction_book_native_verify.gd`) runs two `RetailSocial`
  instances on stand-in game/server objects and compares their call logs.
- **Deferral answers**: when native reaches a point where the script would
  have a side effect it can't reproduce (building a room record) or would
  stop on a GDScript type error, it returns `NEEDS_ROOM` / `SCRIPT_ERROR` /
  null, and the script evaluates instead.
  - MEASURED (Godot 4.7.1): `String(x)` takes only String/StringName/NodePath
    (not null); `x == "text"` errors unless x is null/String/StringName;
    `float()`/`int()` take int/float/bool/String/StringName.
  - The verifiers count script errors and require them to equal the
    deferrals.
- **Hot calls**: use a cached instance (`ClassDB.instantiate`) rather than
  `ClassDB.class_call_static`.
- In godot-cpp, `const String + "literal"` is ambiguous: write
  `String("literal")`. `NAME_MAX` is a POSIX macro.
- MEASURED (Godot 4.7.1, debug/headless): a GDScript function that hits a
  runtime error returns its return type's default (`int` 0, `{}`, `[]`), and
  its *caller carries on*. A deferral therefore has to run the script itself
  rather than emulate an abort. Per-call error counts are available with a
  `Logger` subclass via `OS.add_logger` (`game/tools/score_bookkeeping_native_verify.gd`).

Module 27 (`MissionRewards` score bookkeeping: `deeds`, `level_uc`,
`award_all`, `score_sheet`) takes the script's authored tables as one
`tables` Dictionary (`retail_game.gd` `_score_tables()`). `award_all` checks
every player of the room before changing anyone, so a deferral leaves
nothing half-done and `_complete_mission_script` runs from the start.

Left in GDScript on purpose:
- `retail_social.gd`'s owner/admin/semi-admin rights. They are
  security-sensitive, so they need a careful port and review.
- `native_run_bridge.gd`'s request JSON text. The kernel currently sees
  floats rounded to JSON's 15 significant digits, sorted keys and
  stringified keys; a Dictionary entry must reproduce all of it.
- Bot code (the user's decision).
