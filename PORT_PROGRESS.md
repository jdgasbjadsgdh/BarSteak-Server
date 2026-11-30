# BarSteak C++ port progress

## Final state, 2026-11-29 (main session; read this first)

**The live A1 runs only the C++ server and bridge, with no Godot process.**
- **2026-11-30 00:50:18 UTC: `c1954d44` live**: the world ticks at 20 Hz like live StarBreak
  (tick20, USER-REQUESTED; rollback `BARSTEAK_WORLD_HZ=60` in /etc/barsteak.env, then restart),
  built from the Godot-free source (remove-godot). A1 checks before it: boot, handshake, event
  loop 35/35, regressions, admin server, web bridge 0 failures (the first run hit port 24800 in
  use; the rerun passed), egy_run@boss / gy_run@boss / eff_run / etl_run / tl_run kills ok
  (etl/tl 20.0 updates/s, world/wall 1.000), ub_wire 15/15, eschaton_wire 10/10, 8-client load
  PASS. The 20-client load fails at both rates, as it always has on the A1 with the 20 Python
  bots on its own 4 cores. In its 20-client windows, 20 Hz got 6-7 s of world time per 15 s
  (115-135 ticks, mean 85-102 ms) and 60 Hz about 1.7 s (95-120 ticks, mean 99-126 ms).
  After the swap: live_probe PASS, 600 ticks per 30 s. BarSteak-source (`jdgasbjadsgdh/BarSteak-source`)
  was synced to this source as `0988dd07` (the same selection as before: no builds/ or output/).
- **2026-11-29 20:00:42 UTC: `c23621f4` live** (after `118e650a` at 19:31): the Key Master knows the
  player's faction; the Temple boss and the Temple mid shields show no health; Sparks are no
  enemy's target in any room; hits on the training dummy animate for everyone; Temple mid zombies
  spawn inside the hall; clients reporting `compact-rows=1` get every zombie (older clients keep
  the nearby view). The Temple mid lag's trigger (the hidden shields' HP-reset loop) is gone for
  module clients. A1 checks before it: boot, handshake, regressions, web bridge, admin 54/54,
  eschaton_wire 10/10, ub_wire 15/15, spark_target eff_run, etl_run@mid with module-style
  replies 28.7 updates/s, worst gap 54 ms, world/wall 1.000 (was 3.8/s, 3.6 s gaps), egy_run@boss
  clear, 8-client load. Live tick logging (`BARSTEAK_LOAD_LOG=30`) is on.
- **Client release pending:** `05bb6239` (compact state-reply rows) and the motion blur. The
  Windows DLL built from `c23621f4` (`builds/windows-client/client-test-c23621f4/`, sha256
  `c64fc4f8...`) goes into the user's own client first; publish after it plays cleanly. Mac needs a
  Mac build. The user's barsteak.ini has `server_buffer_ms=150` (SBPE relay stutter fix).
- **2026-11-29 18:39:08 UTC: `932d6c5a` live** with the user's bug fixes from the eschaton-bugs,
  egy-bugs, home-storage and ub-bugs sessions: key donation, the Star Cathedral opening and
  portal, the dummy's hidden health, Graveyard seeking (net view delay), the Dropship mechs'
  lizards on time, Home storage under the bay glass, presses in every run room (Underground Base
  Eschaton portal, egy_run press doors, etl_run switch door), Underground Base telepads, the Endless
  Wave's way out. A1 checks before it: boot, handshake, regressions, web bridge 0 failures,
  admin 54/54, eschaton_wire 7/7, ub_wire 15/15, egy_run@boss clear world/wall 1.000, 8-client
  load PASS; WSL: run_trip_check egy_run/etl_run/eub_run 3/3. Godot and the old E5 VM are removed
  (USER-REQUESTED); the bridge advertises `193-122-239-245.sslip.io`.
- C++ since 06:01:40 UTC; **`cb64af6c` live since 11:29:30 UTC** (perf-20's crowd-room and
  20-client work merged; the A1 checks passed before it: boot, handshake, regressions,
  admin, web bridge, 54/54, Dropship clear world/wall 1.000, elite Cathedral arena,
  8-client load).
- Users connect at 193.122.239.245, and the old E5 forwards 150.136.45.125 to the A1.
- Updates go through `research/tools/oracle/cpp/update_cpp.sh`, which falls back to the previous
  build. `rollback_godot.sh` restores Godot.
- **Never run the old `research/tools/oracle/deploy.sh`**: it reinstalls Godot.

**What is in C++ now.** Every server-path script in the inventory (`PORT_PLAN.md`) except bots
(excluded by the user), the BarSteak Godot game's own multiplayer and client presentation.
- The legacy Cathedral arenas and `hulk_normal` were the last server logic. They are hosted now,
  229/229 maps.
- The C++ server needs Godot only to re-export its 16 data tables after a GDScript table change
  (`tools/data_sources_check.py` flags that).

**Fixed and deployed in this session:**
- the live lag: a credited kill sent about 1 s of world time, so world/wall ran ×1.1–2.35 in
  fights; now 1.000;
- `/score`, `/version`/`/build`, and `/quick` arrivals;
- the legacy arenas;
- the crowd-room credit check, which was quadratic (perf-20);
- the Python wire tools' RC4 on aarch64;
- the temp-folder leak in the check scripts, which had filled the A1's disk to 98 %.

**Checks that pass on the A1** (native aarch64 GCC 13.3 build):
- boot, handshake (frames byte-identical to the x86_64 build), session regressions, admin
  server, web bridge;
- 54/54 admin commands over TCP;
- both Dropship clears and rapid; egy/sc/etl entry, mid and boss rooms (world/wall 1.000);
- the elite Cathedral arena; the 8-client load (about 57–60 Hz).

**Left:**
- `etl_run@mid` on the A1 with the test bot on the same 4 cores still degrades (server ticks
  per 10 s: 467, 125, 60, 40, 30 on cb64af6c; 423, 100, 50, 35, 30 on 593386bd). The same
  build holds 540-600 on x86 WSL (perf-20: 573-601, 885 rows, RSS flat). INFERRED: the bot
  kills fewer zombies on the slower shared cores and the crowd grows. Next: measure with the
  client off the A1. Earlier note:
  `etl_run@mid` with one player still degrades the longer it runs (7.7 updates/s on the A1,
  gaps to 649 ms; from 3.8/s). The uncapped zombies are user-requested; perf-20's remaining
  publication work is on its branch.
- 20 clients reach about 10 Hz on x86 WSL (was 4); the A1 at 20 was not remeasured.
- An intermittent 3.1–3.7 s tick in the A1 8-client load, in the window that opens `efc_run@floor1`: 3 of 4 runs on builds since `b9fb7efe` (448 ms in the other; 90 ms in the one run on `600c037b`). Cause not found.
- `run_trip_check` makes 0/3 trips on egy_run and 1/3 on etl_run, probably rooms that lock their
  doors until cleared (INFERRED).
- The Cathedral and Temple bosses were not killed within the 120 s test.
- The `--guests` option is parked as an unverified patch (`research/patches/`).
- Godot reference checks were BLOCKED on this PC (no Godot).

**Needs the user:**
- motion blur (`599473a7`) is written but unbuilt: the Windows DLL needs MinGW, and the Mac
  module needs a Mac. Test before publishing; it is a −/+ row, not a slider;
- whether to remove Godot from the A1 (still installed, unused, for rollback);
- whether to keep paying for the old E5 VM, which only forwards traffic;
- merging `cpp-port-2026-11-28` to `main` and pushing (nothing pushed).

## Main session (2026-11-28/29, branch `cpp-port-2026-11-28`): native Linux baseline, inventory, A1

Windows 11 PC with WSL Ubuntu 24.04 x86_64 (GCC 13.3, SCons 4.5.2, Python 3.12), the A1's OS and
compiler on another CPU. No Godot executable exists on this PC and there is no network to get one,
so every Godot reference check is BLOCKED here. The user later authorized SSH to the A1, building
and testing there, and switching the live services to C++ with Godot kept for rollback
(USER-APPROVED 2026-11-29: "SSH, test, then switch"). The goal is the A1 server fully running with
no Godot (USER-STATED 2026-11-29).

- **Inventory.** [PORT_PLAN.md](PORT_PLAN.md) "Inventory refresh (2026-11-28)" counts the 242
  server-path scripts. 120 (77,200 lines) are native in the standalone and 1 is replaced by room
  threads. Server logic still missing is the legacy Cathedral arena (13 files, 4,438 lines) plus
  `hulk_normal`, which only admin `/map` reaches. The rest are the Godot game, client
  presentation, bots (excluded by the user) and tools.
- **Data tables.** New `native/standalone/tools/data_sources_check.py` (Godot-free) lists each
  exported table's GDScript sources and flags code changes after the export. PASS: no unreviewed
  code change. Two git-history flags were read and recorded in `tools/data_sources_reviewed.json`
  (lane IP1's native-rule glue in `key_depository.gd`, and a verifier the Home exporter loads).
- **Native Linux build.** First native Linux build of the current candidate (`725da0c6`):
  `scons -Q -j4` on `/mnt/d`, 21 min 49 s wall, exit 0, warnings only, peak 4.9 GB RSS.
  `barsteak_server` is 827 MB with `-g`. Earlier Linux results after `cd0caa3a` were compiler proxies.
- **Pre-existing event-loop change** (bounded reads and accepts, from 2026-11-24, committed as
  found): native Linux `EVENT_LOOP_FAIRNESS_CHECK PASS 95/95`, `EVENT_LOOP_FD_CHECK PASS 35/35`.
- **Baseline checks on native Linux** (`725da0c6`, loopback, synthetic data):

  | Check | Result |
  |---|---|
  | Ten-second boot | PASS: READY, `STANDALONE_EXIT`, 470 ticks, 30.8 MB RSS |
  | `handshake_check --standalone --clients 3` | PASS, 299 frames each |
  | `compat_selftest`, `rng_selftest`, `modules_smoke` | ran clean. The Godot probes they compare with are BLOCKED |
  | `load_room --all --hash` | PASS: all rooms load, 808.9 MB RSS after every pack |
  | `session_regressions` (built from the release objects) | PASS (disconnects, fd reuse, Home and bay swap, held victory press, Ironclad shield) |
  | `admin_server_check.py` | PASS (turrets, /nohit, /give, chest, /set uc, rapid solo and party) |
  | `web_bridge_check.py --only cpp` | PASS, 0 failures (guest, accounts, PLAY, /single private server) |
  | `run_kill_check` `egy_run@boss` and `gy_run@boss` `--goto --clear-dropship` | PASS: victory chest, sound, portal back to Eschaton |
  | `run_kill_check eff_run` | PASS (87 of 87 killed, 32 loot) |
  | `shield_check --goto` | FAIL, as before: no shieldable shot on the wire (the session fixture covers the path) |
  | `death_check`, `chat_check`, `home_trip_check`, `home_bay_check`, `all_maps_check` | BLOCKED: they start Godot (`all_maps_check` even with `--no-godot`) |
- **The live A1, 2026-11-29 05:13 UTC (read-only survey).** `barsteak-a1`, aarch64, Ubuntu 24.04.5,
  4 cores, 23 GB. Reached at the reserved IP 193.122.239.245 (same host key as 150.136.98.255).
  The live services are Godot: the hub (2.9 GB RSS), the web bridge and 10 room-host processes, about
  14 GB in all. The live GDScript is byte-identical to this repo's `c967acf6` (snap59), 247 of 247
  scripts, so the C++ port's reference is what is live. The Godot server's own log shows the
  stutter players report: 1,544 `SERVER_STALL` lines in 48 hours, median 158 ms, p90 1,212 ms,
  max 8,586 ms, 573 over 500 ms, 682 with more than 100 ms of room building.
- **Native aarch64 build on the A1** (source `600c037b`, synced to `~/barsteak-cpp`): GCC 13.3,
  `scons -Q -j3` at nice 19 beside the live Godot server, 20 min 17 s wall, exit 0, 4.47 GB peak
  RSS. Install folder `~/barsteak-live-cpp` with stripped binaries: `barsteak_server` sha256
  `31e28abe58e4…` (build ID `0b4ba977f13b…`), `barsteak_web_bridge` `35d484d4a123…` (`932d3d138d13…`).
- **Fixed: the Python wire tools' RC4 on aarch64.** On the A1, `handshake_check` and
  `admin_server_check` first failed with "bad frame length". The cause was the test client, not
  the server: `localserver/native_rc4.py` in both reference archives fills OpenSSL's RC4 state
  as `c_uint`, and OpenSSL's aarch64 build stores it as bytes. `tools/fix_reference_rc4.py`
  repaired the helper (commit `79a15724`). After the fix, the A1 handshake frames have the same
  digests as the x86_64 build's (`fba82beb`, `7a70cc1c`, `a758bdb2`): byte-identical wire output
  across CPUs.
- **Checks on the A1 before the switch** (`research/tools/oracle/cpp/a1_checks.sh`, loopback,
  synthetic data, nice 10, with the live Godot server running): PASS for boot, handshake (3
  clients), both event-loop checks, `session_regressions`, `admin_server_check`,
  `web_bridge_check --only cpp`, `run_kill_check` for `egy_run@boss` and `gy_run@boss` with
  `--clear-dropship` (victory chest, sound, portal back), and `eff_run`.
  - **8-client load, 120 s:** functional PASS, about 59 Hz (1,735–1,799 ticks per 30 s window),
    mean 11–13 ms, max 37–90 ms after the first window (543 ms while the first rooms opened),
    11 rooms closed, drained to zero.
  - **20-client load, 120 s:** functional PASS (no errors, 24 rooms closed, drained), but only
    50–245 ticks per window (2–8 Hz), mean 100–204 ms. The 20 Python bots ran on the same 4
    cores as the live Godot server, so this is a pessimistic bound. Session `perf-20` works on
    the publication cost.
- **Switched the live A1 to C++, 2026-11-29 06:01:40 UTC** (`research/tools/oracle/cpp/cutover_cpp.sh`;
  no player was connected). Backup `~/barsteak-recovery/pre-cpp-20261129T060131Z.tar.gz`, Godot
  units saved in `~/godot-units-20261129T060131Z`. After the switch:
  - no Godot process runs, and VM memory in use went from about 14 GB to under 1 GB;
  - the server was READY in 212 ms at 31.6 MB RSS, with 103 semi-admins, the owner claim and 37
    factions loaded from `~/barsteak-data`;
  - the bridge listens with 340 accounts;
  - new `tools/live_probe.py` logged in from this PC through 193.122.239.245:2048 and through the
    old E5's forward at 150.136.45.125:2048 (PASS, 299 frames each);
  - the web client's WebSocket upgrade answers 101 through Caddy on both sslip.io names.

  Rollback is `~/a1-cpp/rollback_godot.sh`. The old `deploy.sh` would reinstall Godot: see
  `research/docs/ORACLE_HOSTING.md` "Current state".
- **Live lag fixed, 2026-11-29 (`b9fb7efe`).** The user reported the live C++ server as
  "laggy asf". New `run_kill_check` timing (`RUN_TIMING`, `RUN_KILL_DELTAS`) found the cause.
  - Publication was even: every 50 ms, gaps p99 about 51 ms.
  - The world time sent ran ahead of the wall clock: ×1.10 (egy_run), ×1.93 (egy_run@boss),
    ×1.17–1.20 (sc/esc boss) and ×2.35 (etl_run@boss) on the A1.
  - Cause: a credited kill set `stream.clock = 1.0` to publish at once, so that Delta carried
    about 1,017 ms. The fix is `RunStream::publish_now`, publishing with the real clock (Godot's
    `_kill_pending` → `hit`).
  - After the fix on the A1: egy_run@boss world/wall 1.000 and the clear PASS.
  - Also passed: boot, handshake, regressions, admin, web bridge, 54/54 commands and the
    8-client load.
  - Live via `update_cpp.sh` at 07:49:38 UTC. Merged with it: `cmd-coverage` (`/score`, `/version`,
    `/quick` arrival invulnerability, `admin_commands_wire_check.py` 54/54).
- **Test runs on the A1, egy/sc/etl** (`research/tools/oracle/cpp/a1_runs.sh`, live build `600c037b`,
  before the fix):
  - egy: entry 76/76 killed, mid 24/24, both Dropship fights and rapid cleared with the chest
    and the portal home.
  - sc: room trips 3/3. The boss and the elite boss took 3.4M and 5.1M damage in 120 s without
    dying (a longer fight). The entry has no enemies, and the run has no `mid` role: test choices.
  - etl: entry 54/54, boss 24.7M damage in 120 s.
  - **etl_run@mid degrades with one player**: 10 s windows of 498, 140, 60 and 40 ticks, RSS
    245 → 318 MB, about 9,000 rows at the client. The uncapped zombies are USER-REQUESTED
    (2026-11-22), so the cap stays off. Handed to `perf-20`.
  - Trip check: egy_run found no walk-in door, and etl_run made 1 of 3 trips. Not looked into yet.
- **Legacy arenas merged (`b802a38c`)**: 229/229 maps hosted. Merged tree on WSL: `legacy_arena_check`
  sc_boss_elite ok, egy_run@boss world/wall 1.000, admin PASS, 54/54 commands.
- **Live since 2026-11-29 08:24:27 UTC: `5cb028f8`** (the lag fix, cmd-coverage and the legacy
  arenas).
  - A1 checks before the update all passed: boot, handshake, regressions, admin, web bridge,
    54/54, egy_run@boss world/wall 1.000, `legacy_arena_check` sc_boss_elite ok, 8-client load.
  - After the update: live_probe PASS via both addresses, bridge 340 accounts, data loaded,
    no Godot.
  - Previous installs are kept as `~/barsteak-live-cpp.prev-*` (update_cpp.sh can return to one).
  - **Open:** the 8-client load's second window had one tick of 3.1–3.6 s on `b9fb7efe` and
    `5cb028f8`, against 90 ms on `600c037b`. That window opened `efc_run@floor1`.
    Opening efc_run alone measured 270–279 ms (600c037b), 282 ms (b9fb7efe) and 595 ms
    (5cb028f8, probably the arenas' first data load). Cause not found; sent to perf-20.
- **Parallel sessions (2026-11-28).** `perf-20` (20-client tick rate), `cmd-coverage` (admin command
  TCP checks, Graveyard rapid round, `sc_bonesaw` clock) and `legacy-arenas` work in their own
  worktrees. `win-standalone` was stopped before changing code (USER-CHOSEN 2026-11-29: the
  goal is the A1).

## A1 readiness validation

See the [validation report](research/docs/standalone-handoff/a1-readiness-validation.md)
and the [next-agent prompt](NEXT_AGENT_PROMPT.md) for the final handoff. The
[portability manifest](research/docs/standalone-handoff/handoff-portability.md)
lists what a fresh checkout can reproduce.

- The detached runner at `builds/codex-validation-20261122/runner.py` (PID 5941)
  completed 184 checks on a frozen copy of `9de3a339` plus the working tree.
  The [committed result index](research/docs/standalone-handoff/evidence/frozen-184-results.jsonl) retains
  137 PASS, 43 FAIL and 4 BLOCKED. The release build, universal Godot build, both
  Linux syntax proxies, both full Dropship clears and the admin replay passed.
  The missing soak helper prevented both candidate loads from starting, and the
  save probe was invoked without input files. Rerun evidence is separate.
- The corrected compact-save probe matched three synthetic profiles byte for
  byte in both directions. The Godot room-host recovery fixture now uses the
  child PID reported by the test hub. All recovery checks passed after the
  fixture could send the worker its kill signal.
- The 28 zero-exit scene failures in the original runner all had fixture PASS
  verdicts. Their error counters deliberately exercise malformed input in the
  GDScript reference. The runner treated those expected messages as failures.
  The original results and the per-fixture verdicts are preserved separately.
- The standalone admin wire probe passed live or queued turret settings,
  No-hit control, UC, a given item and a spawned chest. Single-player and
  two-player rapid deaths restored shells in the same Graveyard instance,
  and Elite Frozen Blight's entry restarted in the same instance. The
  handoff lists commands with and without an observed TCP effect.
- The Hub now applies the same shield logic to the Dropship and exploration
  projectile sets. The native session fixture passed shield take and end
  through the Hub, as well as disconnect lifetime, Home and held exit presses.
  The exploratory wire fixture generated no shieldable shot on either build.
- The corrected 20-client load on the frozen binary ran for 120 seconds without
  a crash or bot errors, closed 25 rooms, and drained to zero. Steady windows ran
  at 17–26 Hz. The final candidate still needs the 20-client load, the 19-minute
  soak and native Ubuntu A1 validation. Rerun logs are local under
  `builds/codex-validation-20261122-rerun/`.

## Standalone live fixes

- Fixed disconnect lifetime and empty-room reclamation. The socket index removes a closed
  connection immediately, and the session's storage stays alive until the event loop or tick
  returns. Empty rooms stop stepping. The one-second grace period keeps loading players,
  active run instances, open timed portals and online Home owners accounted for.
  The release build and focused Linux syntax checks passed. An offline native harness
  passed hub and run publication disconnects, descriptor reuse, loading occupancy, the
  999/1000 ms run boundary, run cache release and Home expiry. IPv4 and IPv6 loopback passed
  bind, connect and accept. The ten-second Godot boot reached READY and stopped cleanly
  with zero script or parse errors. The 19-minute macOS loopback soak finished with
  `STANDALONE_TICKS` and `STANDALONE_EXIT`, 30 connections across eight slots, zero bot
  errors and 47 room closures. After clients left, the server had zero run rooms and
  zero room-step or publication time. It averaged 9.9 ms per tick, with 9,312 of 55,343
  ticks over 16.67 ms during a run that overlapped builds and wire tests. The final two
  minutes at eight clients ran at about 60 Hz. The A1 performance check is still pending.
- Fixed held run presses and Home shell swaps. The offline native harness exercised the
  published Graveyard victory target beside loot, Home via the homing input, a populated
  fifth bay, the replacement CreatePlayer position and account ID, and the full trip
  handshake back to Eschaton. Travel resets pose and character-sync state as Godot does.
  The macOS release build passed. Home CreateWorld matched Godot on all 456 rows, and the
  Elite Fire Forest room-trip wire check passed. The full shell wire check passed
  all 28 checks after wiring both creation-screen transitions, including homing, leaving
  Home, swapping a stored shell and restoring the avatar and loadout.
- Wired IP26 rights, command actions, name hues and per-IP admission into the standalone hub.
  The macOS release build, Godot rights comparison (272 steps) and IP-limit module (37/37)
  passed. The offline hub harness passed MT19 owner claim, denied and allowed map travel,
  Home, kill repeat controls, and MT139 followed by an encrypted code-12 refusal.
  Both standalone binaries passed all 16 IP-limit wire checks over desktop TCP and
  the loopback web bridge, including reconnects and owner exemptions. The scripted
  Godot and standalone clients agreed on /owner, /map, /home, /kill and the owner hue.
- **Standalone command model.** The hub applies AdminModel's saves, controls, drops,
  per-shell perf chests, depository actions and room settings. Graveyard turret
  commands reach the fight or save their settings for the next rapid round. Rapid
  restarts keep the room's instance and restore the shell. The release build and
  Godot boot passed, as did AdminPlay (17/17), AdminModel (13/13) and all 761 replay
  calls. Loopback checks covered /give, /set uc, chest offers, /nohit, turret settings,
  two Graveyard restarts and a Frozen Blight entry restart.
- **Lab mid crowd.** ETL and TL use the uncapped simulation, streamed movement laws,
  and a per-client set of nearby zombies for CreateWorld and state updates. Local
  ETL stress passed with three players and a late joiner at both 200 and 450 zombies.
  At 450 with a 12,000-byte budget, the late joiner received 105 zombies and the
  largest full state reply was 10,773 bytes. The motion probe saw zero off-floor
  landings. The normal Lab mid at 850 zombies peaked at 48,750 bytes per full reply
  with the default budget and accepted a late joiner. The macOS release and Godot
  builds and ten-second Godot boot passed.
- **Graveyard Dropship.** The hub preserves the arena's receivers, routes panel
  interactions against their recent positions, emits positioned fight sounds and
  supplies arena terrain to the drops and victory chest. Both 60-second shoot checks
  passed. The delayed panel probe passed at 300 ms. A client cleared the Elite fight,
  received the chest offer, pressed the portal and completed the return to Eschaton.
  The Godot comparison confirmed kills on both servers, with 1,266 matching
  CreateWorld rows and differences among the dynamic opening rows.
- **Cathedral generators and Underground Base mid comparison.** The standalone release
  and Godot matched all 31 rows in each Cathedral generator room and all 27 in
  `ub_run@room_03_mid`. The 15-second shoot check left the same targets standing on
  both servers. The previously recorded Dropship ledge rounding, barrel-facing
  behavior and Bonesaw sine phase remain documented.

## Standalone performance (2026-11-28)

Lane: the standalone server's sustained tick rate under the 20-client load
(perf-20-clients session, branch `claude/perf-20-clients-74ca74`, base `725da0c6`).
Wire output and gameplay unchanged. All numbers MEASURED on this PC unless marked:
WSL Ubuntu 24.04 x86_64 (i9-10900KF, GCC 13.3, `-O2 -g`), a shared machine
(other sessions' builds and checks ran throughout; the GPU test flag
`victory-test-tools/GAME-TEST-RUNNING` was present until ~02:05 and absent for
the load runs recorded below unless noted). The same PC is about 2.7x slower than the Mac
of the earlier results at this Variant-heavy work (`load_room --map=sc_boss`:
~400 ms here, 148 ms in `native/standalone/README.md`), so the Hz below are not
comparable with the historical 17-26 Hz Mac windows; base and new are always
measured back to back under the same conditions.

### Final 20-client result (commit `6fc6d582`, binary SHA-256 `06d7733973c4...`)
| 20 clients, 120 s | steady windows (Hz) | tick mean / max in them | errors | rooms closed, drained | RSS at exit / peak |
|---|---|---|---|---|---|
| base, `--threads 1` | 10.0, 6.0, 5.7, 5.0, 4.3, 4.0 | 62.9-85.7 ms / 90-1,154 ms | 0 | 25, yes | 761 / 805 MB |
| **new, `--threads 1`** | **12.7, 9.0, 10.3, 9.3, 10.0, 10.7** | 60.8-90.3 ms / 90-1,681 ms | 0 | 25, yes | 758 / 805 MB |
| base, `--threads 3` (GPU test flag present at start) | 9.3, 7.0, 6.0, 5.7, 5.0, 4.3 | 72.2-91.6 ms / 99-1,535 ms | 0 | 25, yes | 770 / 805 MB |
| **new, `--threads 3`** | **14.0, 10.0, 11.3, 11.0, 11.3, 11.7** | 54.6-81.7 ms / 83-2,526 ms | 0 | 25, yes | 768 / 805 MB |

`soak_check.py` reports `SOAK FAIL` for all four only because `sustained_60hz` is false;
`functional_pass` is true. The tick counters time `Hub::tick()` alone: its cost per tick
hardly changed, and the gain is the state replies handled between ticks (5.6-10.4 s of
each 15 s window in base, 2.8-3.8 s in new). 60 Hz is still far off on this host (next
section). Three room threads instead of one add only ~1 Hz: publication on the main
thread is the limit.

**19-minute soak, same binary** (`soak_check.py --clients 8 --seconds 1140 --threads 1`,
04:02-04:23, load 0.02-0.13, no GPU test): **SOAK PASS**. 8 slots, 28 sessions, 32 trips,
42 room closures, 0 bot errors, server exit 0, `STANDALONE_EXIT` reached. The 30 s windows
with clients ran **57.3-60.0 Hz (mean 59.7)**; window tick means at most 12.3 ms;
`STANDALONE_TICKS` 71,320 ticks, mean 6.85 ms, max 1,030 ms, 2,779 over the 16.7 ms
budget. Bots saw 8 delta gaps over 1 s (room loads). RSS rose from 324 MB to 964 MB over
the run (1,011 MB at exit) as 84 worlds were made; the map packs stay cached, and the
crowd rooms' `own_credit` grows (below). The earlier Mac lifecycle soak (pre-final binary,
concurrent builds) had 9.9 ms mean and 9,312 of 55,343 ticks over budget; not like for like.

### How it was measured
- Load: `tools/soak_check.py <tree> <binary> <out> --clients 20 --seconds 120
  --threads 1` (the `a1_local_verify.py --mode soaks` 20-client phase), from a
  copy of the runtime tree on WSL's ext4 (`/mnt/d` made the first room loads
  stall for 34 s). Hz = ticks per 15 s window / 15.
- Profile: `tools/prof/prof_sampler.c` (new), an `LD_PRELOAD` SIGPROF sampler
  (WSL has neither `perf` nor `gdb`), and `tools/prof/prof_report.py` (self,
  inclusive, callers, callees). libc is stripped: `__default_morecore` and
  `timer_settime` in its reports are `_int_malloc` and `_int_free`.
- Bytes: `tools/wire_replay.cpp` (new; `tools/wire_replay_build.sh <build dir>`)
  links a build's own server objects with an in-memory socket layer, a virtual
  clock (1/60 s per tick through `clock_gettime`/`time`/`gettimeofday`) and a
  fixed `std::random_device`, and plays the soak workload deterministically: 20
  soak_bot clients (seeded Connect, art and world acks, every staterequested
  answered with the avatar stepping on and, in run rooms, 3% off every
  damageable object; hub chat every 60 s) in the `--travel-on-join` rotation.
  It writes every outbound byte to `wire.bin` and an FNV-1a 64 hash. Two runs of
  one binary give the same file; base and new must too (`cmp`). Not modelled:
  the bots' door trips. It also prints each room's books at the end.

### Findings
- MEASURED (live profile, base): the main thread was the limit. Late in the
  load, `run_state_reply` was 34% of it and `credit_hit::prelude_ok` alone 28%,
  growing over the run; publication (`publish_run`: room rows rebuilt and
  duplicated each 50 ms, then diffed) was ~40%; room frames ran on the pool.
- MEASURED (`wire_replay`, 30 s): `own_credit` reached 6,601 entries in
  `lab_mid` and 3,432 in `tl_run@mid` (the uncapped crowds: a killed zombie's
  entry is only dropped on a refusal or an HP mismatch). `prelude_ok` validated
  every entry of it, through `values()` copies, for every hit of every reply,
  twice (`CreditHit::hit` and `after`): quadratic in the room's history.
- MEASURED: glibc's per-thread cache made larger (`GLIBC_TUNABLES=
  glibc.malloc.tcache_count=4096`) gained only ~4% on the replay: allocator
  tuning is not the lever.
- MEASURED (`wire_replay`, 45 s): the crowd rooms publish ~2.5x as often as the
  others (`lab_mid` 2,245 publications, `tl_run@mid` 1,995, the rest 807-897):
  every kill publishes at the next tick (retail_game.gd's rule), and the bots
  kill zombies all the time. `lab_mid` is also the largest room (761 objects,
  729 receiver views), so it is the heaviest publisher. Its `own_credit` reached
  9,871 entries after 45 s and keeps growing for the room's life (memory only
  now; the game logic is unchanged).

### Decisions
1. **Credit books validated once per reply** (`native/src/credit_hit.cpp`,
   standalone only). `prelude_ok` tests `own_credit` and `hidden_virtual` in
   place (`bs_for_each`) and remembers books that passed for the reply's `cx`;
   the same dictionaries are not tested again within that reply. INFERRED safe:
   within one reply only well-formed values are written to them (two-int entries,
   ints, erases, CreditRules' fresh empty book); another reply or a replaced
   book is tested again. `BARSTEAK_CREDIT_BOOKS_VERIFY=1` tests every call and
   logs `CREDIT_BOOKS_REUSE_REFUSED` where the reuse would have differed.
   With it, compat `Dictionary` work: `duplicate()` keeps the keys' hashes
   (recomputed only for Dictionary and Array keys, which can change), `==`
   compares entries at the same position first, `keys()`/`values()`/
   `duplicate()` size their storage once.
   - `wire_replay` 45 s: reply CPU per 15 s window **12.6 / 92.6 / 137.3 s
     (base) -> 3.6 / 7.3 / 7.0 s**; the in-place test alone (opt1, no reuse)
     was 11.6 / 89.7 s over 30 s.
   - Live, 20 clients, back to back (base-3 then opt2-3, load 0.6-1.7, no GPU
     test): steady windows **base 10.0, 6.0, 5.7, 5.0, 4.3, 4.0 Hz** (falling as
     the books grow; replies 5.6-10.4 s of each 15 s window) vs **new 12.7, 9.0,
     10.3, 9.3, 10.0, 10.7 Hz** (replies 2.8-3.8 s). Both: 0 bot errors, 25 rooms
     closed, drained to zero, peak RSS 761 / 758 MB. A second pair (base-2,
     opt2-2) agreed: base 8.7 -> 3.0 Hz, new 23.8 -> 10.3 Hz.
   - Same bytes: `wire_replay` 45 s base vs new identical (`cmp`: 32,346 sends,
     14,128,943 bytes, FNV `8f93c10193aa087d`); 30 s opt1 vs new identical.
     Binaries: base `build/perf-base` SHA-256 `aa9d9d16971b...`, new
     `06d7733973c4...`. `session_regressions` 3/3 PASS, standalone boot
     (`--map=eschaton --duration=10`) READY with 0 errors, `run_peers_check.py`
     and `run_kill_check.py --run=eff_run` ok. The Godot boot and Godot
     reference checks are BLOCKED (no Godot on this PC).
   - With `BARSTEAK_CREDIT_BOOKS_VERIFY=1` the 45 s replay logged 0
     `CREDIT_BOOKS_REUSE_REFUSED` and its bytes were identical to base.
2. **Tried, not kept** (bytes identical to base, but no gain beyond this host's
   noise of ~10-15%; the replay's client-side CPU, identical work in every
   build, is the control): `Dictionary::merge`/`Array::append_array` without
   their defensive copy unless self-merging, static keys in
   `RetailPlay::store_receivers`, and an int-key fast path in
   `DictionaryData::find`. Server CPU per client CPU in the 45 s replay: 7.79
   with commit 1, 7.88 with the first two; 133.6 s vs 134.6 s of CPU with the
   third, run back to back. Kept out to keep the change focused.
3. **The run room's kernel events planned over the live objects** (on the
   merged base `d9500b02`, after the main session's kill-clock fix). The main
   session saw `etl_run@mid` with ONE player fall from 498 to 40 ticks per 10 s
   on `b9fb7efe`. MEASURED in `wire_replay --clients=1 --rotation=etl_run@mid
   --rate=0.25` (run_kill_check's damage rate): the room opens with ~1,740
   objects, all sent to the one client; every tick publishes (each kill
   publishes at once); `own_credit` grows 3,636 -> 28,597 entries in 60 s. With
   commit 1 the replies cost 0.5-1.5 s per 10 s; the degradation's loop (slower
   replies -> fewer kills -> more zombies -> dearer ticks) loses its trigger.
   The tick was still 8-19 s of CPU per 10 s: frames 41% (`RetailRunRoom::poll`
   16%, `RunObjects::step` 12%, the kernel request 11%), publication 47%.
   Half of `poll` was `RetailRunRoom::existing()`: a top-level copy of every
   object for every kernel reply, for `RunDriver::event_ops` to plan on, which
   only reads or changes the objects its events name. `run_driver::
   event_ops_live` (`native/src/mb_run_driver_live.h`) shares event_ops' code
   (one template; `event_ops` itself is unchanged) over the live objects,
   copying an entry the first time an event changes it.
   - `wire_replay`, one player in `etl_run@mid`, 60 s, run m1/m2/m1 back to
     back: main-thread CPU **82.3 / 69.1 / 82.5 s** (-16%; the tick -19%).
   - Same bytes: that replay and the 45 s 20-client replay identical before
     and after (cmp; 13,933,290 bytes on the merged base). `session_regressions`
     3/3, standalone boot READY with 0 errors.
4. **`etl_run@mid` with one player, live** (`run_kill_check.py --run=etl_run@mid
   --goto --seconds=60`, `BARSTEAK_LOAD_LOG=10`, WSL x86_64, back to back,
   05:24-05:26, load 1.0-1.7): the merged base `d9500b02` (with neither commit)
   vs this branch at `bf40cba7`.
   | 10 s windows | ticks | mean tick | RSS | client rows at the end | RUN_KILL |
   |---|---|---|---|---|---|
   | base | 491, 140, 60, 40, 30, 25 | 9.2 -> 191.7 ms | 422 -> 531 MB | 9,423 | FAILED (0 of 8 targets gone) |
   | **new** | **573, 587, 599, 601, 600, 601** | 8.2-14.6 ms | 418-419 MB | 885 | ok (4 of 8 gone, 48,996 destroys) |

   The base reproduces the main session's A1/WSL report (498, 140, 60, 40). In
   `wire_replay` (one player, 60 s, same bytes in both, FNV
   `5abf5ff084635113`) the base's reply CPU per 10 s grew 6.9 -> 43 -> 80 -> 95
   -> 104 -> 124 s (new: 0.5-1.5 s) and its main thread used ~452 s of CPU for
   60 s of game (new: ~68 s). Not tested: 2-4 players in one `etl_run@mid`
   instance (neither tool here puts several logins in one instance).
   - Same bytes on the merged base: base `d9500b02` vs `bf40cba7`, `wire_replay`
     one player `etl_run@mid` 60 s and 20 clients 45 s, both identical (cmp).
   - 8 clients, `soak_check.py --clients 8 --seconds 120 --threads 1` (the A1's
     load-stall test), base then new, both SOAK PASS: the opening 30 s window's
     longest tick 1,791 ms -> 280 ms (logins and first rooms opening); later
     windows 17-48 ms in both; 1,639 -> 1,754 ticks in the first window, 1,800
     after. One run each. INFERRED: the A1's 3.1-3.6 s tick when
     `efc_run@floor1` opened under load may be the same per-reply copy of every
     object (or the credit-book scan) on a slower core; re-measure there.
   - 20 clients on the merged base (`soak_check.py --clients 20 --seconds 120
     --threads 1`, back to back, 05:44-05:51, load 0.1 then 4.5, no GPU test):
     base `d9500b02` 10.7, 5.0, 3.0, 2.7, 2.7, 2.3 Hz with single ticks up to
     6.5 s; **new 13.3, 11.3, 10.7, 10.3, 10.3, 10.7 Hz**, steady-window max
     tick 84-139 ms. Both 0 bot errors, 24 / 25 rooms closed, drained; peak RSS
     ~970 MB in both (the merged arenas' data).

### What still limits it
- Publication: each due room rebuilds every row (`props.duplicate(true)` in
  `GodotRunRoom`/`RetailRunRoom::object_rows`), builds a receiver view per object
  (`store_receivers`), diffs the rows against the last publication
  (`property_changes`) and frees the old tree: ~3 ms per room publication here,
  17 rooms every 50 ms (the crowd rooms more often). At ~10 Hz the tick is
  ~65-80 ms, of which publication is ~8 s per 15 s window. At 60 Hz the rooms
  would publish ~340+ times a second: over a second of main-thread work per
  second on this host, before frames and replies. Not done, each needing more
  than this session could verify: reusing unchanged rows across publications
  (every consumer must never mutate a published row's nested values; not
  audited across the modules), publishing run instances on the pool (the notes'
  travel between rooms must keep its order), and flat row structs instead of
  Variant trees (the README's "flat room data").
- The first trips stall: 20 logins travelling at once load their map packs and
  kernels on the main thread; the windows with them had single ticks of 0.4-17 s
  across runs (two bots timed out connecting in one run). Any first visit of a
  map stalls every player in the same way. Some of the largest maxima may be
  host pauses: one idle window of base-2, with no clients and no rooms, also
  had an 11.2 s tick, so read the max columns with care.
- `own_credit` grows for a crowd room's life (above).
- The harness itself: 20 Python bots starting at once can take ~30-70 s to
  connect on a busy host; their sessions still end at the fixed deadline, which
  fails `soak_check.py`'s elapsed test without any server error (runs B-opt2-2,
  A-base-1).

## Phase 0

- Traced the original-client server and its Godot/native boundaries. [PORT_PLAN.md](PORT_PLAN.md) records the session flow, script inventory, native coverage, dependency order, checks, and risks.
- Baseline macOS Godot 4.7.1 boot at `19a52b6` reached `STARBREAK_SERVER_READY` and stopped after ten seconds with exit 0 and zero script or parse errors.
- Baseline passed all 16 `*_run_game_verify` scenes, `sc_run_native_game_verify` (18/18), and `etl_retail_mechanics_verify` (15/15) with zero script or parse errors. `mission_drops_verify` returned 286/287 because its normal Cathedral assertion expected four modifiers from a three-modifier ruleset.
- The coordinator committed the plan and the first three Phase 1 modules. The coordinator now commits each verified state when this file changes.

## Phase 1

- Live collision publication now uses `PublishRows.capture_geometry` on the default retail path. It preserves collision filtering, one-way flags, slope strip order, logical-pixel to mp conversion, field order, and stable room-local geometry IDs. The macOS debug extension built as arm64 and x86_64 and booted cleanly.
- `publish_rows_native_verify` passed 169/169 across 18 rooms, including Home slopes, standalone EGY/GY/SC, Hive and Elite Hive. Eschaton walkers were disabled for sequential byte comparisons because their position advances against wall time. `home_wing_wire_check.py` passed on loopback, including the terrain, arrival, interaction and storage checks.
- Updated existing verification fixtures for the documented normal chest cap and the Mac Toaster capability marker. Both changes apply to tests only. The adjusted drop suite passed 287/287.
- Scene draw-list encoding now uses `PublishRows.scene_rows`. GDScript still collects scene commands and supplies the existing BPB atlas lookup. C++ encodes the same texture and triangle rows with the same geometry, UVs, flips, tint, order, IDs and cache contract. The macOS universal debug build and ten-second boot passed, publication parity passed 187/187 across 18 rooms, and the Home wire check passed again.
- The scene build passed all 19 required scenes, including `mission_drops_verify` (287/287). The EFB scene logged one nonfatal child-reap error after its 22/22 checks. `world_native_verify` passed 17/17 standalone encounter traces, and the independent TCP transport check passed 42/42.
- Target-box history maintenance and press scoring now use `ServerGlue.keep_target_boxes` and `ServerGlue.press_score`. The macOS universal debug extension built and booted cleanly, and `server_glue_verify` passed 31/31 for history, expiry, and overlap parity. Home and the Temple of the Lost and Derelict walk-in door wire checks passed on this build.
- The Graveyard panel harness's first run disconnected with an invalid frame header while two test threads were sending over one RC4 stream. The harness now serializes writes and sends the pose and input together. A representative first-panel run passed with 300 ms playback lag, including rejection of a distant press and zero script or parse errors. The checkpoint boot and 31/31 press parity rerun also passed. Logs are in `builds/codex-port/checkpoint/`. The second broad scene matrix was interrupted at the coordinator's checkpoint. The full matrix for the previous module is recorded above.
- **Receiver capture (module 4).** `ServerGlue.capture_receiver` reads live Godot hurtboxes and publishes HP, armor, gate and revision rows through the existing native room ledgers. Script identifies the actor types and supplies the shared hidden-HP and optional trace callbacks. The macOS universal build and ten-second boot passed. Focused publication parity passed 47/47 for Eschaton, EGY, Hive and the standalone Elite Cathedral. The Graveyard generator wire check passed, including an armed 2,000-HP hurtbox from 1.71 to 5.67 seconds after the press and no hittable closed generators.
- **State replies (module 5).** `ServerGlue.state_reply` handles expected and observed rows, below-zero gate filtering, round-trip compensation, credit-loop dispatch, receiver HP reads, and player ledger updates. Existing Godot callbacks still apply encounter damage and send gameplay effects. The macOS universal build and ten-second boot passed. `state_credit_verify` passed 76/76 with native glue and with the script fallback. Both fixture modes reported Godot object/resource cleanup diagnostics at exit. The Toaster finisher Leech wire check passed on the hub, in co-op, and on a relayed Cathedral room host.
- **Mission score (module 6).** `MissionScoreNative` handles map and mission lookup, shell counters and scores, tiered XP, award caps, and completion results. The server's completion award and the shared Godot score wrapper use it with the existing balance tables. The macOS universal build and ten-second boot passed. The Derelict mission check passed 28/28. The Frozen Blight score wire check passed all three wins, including the capped desktop shell, the web client's level correction, single-payment death XP, saved profiles and reconnect.
- **Six-module milestone.** All 19 required scenes passed with zero script or parse errors. Independent TCP transport passed 42/42, the door wire check passed all six map cases, and room-host migration, crash recovery, cross-host callouts and rejoin passed. The room-host test now finds its own worker in the hub's launch log because sandbox process discovery returned no PID. The corrected test passed with no gameplay changes.
- **Retail item modifier codec (module 7).** `RetailItemCodec` converts modifier ranks to and from StatBoost rows and constructs the legacy roll-step table. Single-item and profile migration use the same C++ splitter. The macOS universal build and ten-second boot passed. `duplicate_modifiers_verify` passed 431/431, and the duplicate-modifier wire check passed `/give`, saved items, server restart, and migration of stacked rolls from an older save.
- **Mission drop rolls (module 8).** `KillDrops.roll_mission` selects the map override, rolls UC and ordinary drops, and emits pickup specifications from the existing species tables. The Godot wrapper still creates the pickups. The macOS universal build and ten-second boot passed. `mission_drops_verify` passed 288/288, including seeded comparisons of pickup bytes and RNG state across Home, Cathedral, Frozen Blight and Temple of the Lost.
- **Chest contents and keys (module 9).** `KillDrops` rolls chest supplies, loot counts, key pieces and shuffle order from the existing mission tables. Godot still constructs equipment. The macOS universal build and ten-second boot passed. `mission_drops_verify` passed 289/289, including seeded loot order, modifiers and RNG parity. The loopback wire check passed, confirming private chest delivery in the Cathedral and Elite Underground Base and per-player Cathedral UC. The wire fixture's reward rows no longer overwrite its log queue. One synthetic client disconnected with an invalid frame header during its return to Eschaton after the chest assertions.
- **Chest gear (module 10).** `KillDrops` selects standard and exotic items, integrates ExtraShells gear, and rolls ordinary and prototype modifier ranks. It shares count-modifier classification with the retail item codec. Godot still looks up base resources and creates instances. The macOS universal build and ten-second boot passed. All 289 drop checks passed again with native gear selection enabled, and the Underground Base secret-room wire check passed, including its gear modifier, stat boost, pickup pile and return trigger.
- **Room metadata (module 11).** `RoomMetadata` resolves room aliases and run-role exports and assigns measured, exported or default arrival windows. Godot holds the authored tables and consumes the same properties. The macOS universal build and ten-second boot passed. Room properties passed 41/41, and the quick-portal wire check passed with a 5,000 ms first-floor arrival window. Its fixture now selects already-open rotating gates and checks the current faction denial for `/tp`.
- **Retail item catalogue (module 12).** `RetailCatalogueNative` registers added keys, Super Stats, missing Boost 2 rows, Superior implants, live-type supplements and simulator-family items in the existing catalogue order. It reads the existing item resources and authored tables and uses Godot's art lookup. The macOS universal build and ten-second boot passed. Item ground art passed 56/56 and Superior implants passed 152/152, including client descriptions and item round trips.
- **Twelve-module milestone.** All 19 required scenes passed with zero script or parse errors. Independent TCP transport passed 42/42, and all six door wire cases passed. The room-host check passed migration, recovery, cross-host calls and rejoin after the fixture waited for the replacement worker's `ROOM_LINK_READY` event. The first attempt entered the next mission while that worker was still warming up.
- **Character item assembly (module 13).** `RetailItemCodec` resolves native types, builds the reverse lookup and assembles ItemProperties using the same modifier encoding and legacy roll splitter. Godot supplies catalogue resources and BPB clip lookups. The macOS universal build and ten-second boot passed. The 431 duplicate-modifier checks and the wire check passed, including `/give`, character rewrites, saved items, restart and older profile migration. The local LP64 and GCC syntax checks passed on all three affected C++ translation units.
- **Shell boost conversion and mark (module 14).** `RetailShellStats` converts retail character fields to boost counts, publishes values for full and partial loadout writes, and calculates the mark for the regular shells from the existing boost tables. The two write paths preserve their existing rounding order. The macOS universal build, ten-second boot, Fabricator check (40/40), and starter-kit wire check passed, including stock and saved loadouts, the creation station, and `/reset`. Both portability syntax passes passed on the changed C++ files.
- **Home bays and shell creation (module 15).** Codex wrote it; the Claude helper verified and recorded it after Codex ran out of usage. `ShellStationNative` swaps the active shell with a bay's stored shell, sends an empty bay to a spark, assembles a new stock shell from the multiplayer starter with a fresh character ID, and clears the fallen-shell records. Godot still applies the press rectangle, the downed flag and the Home sync. The macOS universal build and ten-second boot passed. The shell-switch wire check passed 28/28 in full mode. The shell-bay wire check fails one assertion with both the native and the script path (`BARSTEAK_GLUE_NATIVE=0`): it expects four Home bays, and Home publishes five, which is what the newer shell-switch check asserts. That fixture predates the fifth bay, so the failure is not a port difference. Its swaps, art and draw-mod checks passed. Logs are in `builds/codex-port/claude-m15/`.
- **Retail shop stands and Santa hat (module 16).** Claude helper, continuing Codex's draft. `HatShop.prepare_shop_rows` rewrites the two Eschaton shops' rows in place:
  - a skin stand's stock becomes the posed rig, at SkinShop's offset from the stand's feet, with real_t `Vector2` arithmetic as in the script;
  - the Santa stand shows `loot-xmas`;
  - other stock is removed;
  - stock and glass go out at z 0, with key order kept.

  `HatShop.santa_description` builds the Santa hat's ItemDescription from the live hat's. GDScript keeps the endpoint registration, so `HatShop` stays engine-free and compiles in the standalone build. The script path remains behind `BARSTEAK_GLUE_NATIVE=0`, and on libraries without the method. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/retail_shop_native_verify.tscn` passed 10/10 on the real Eschaton record. Both paths turn 249 rows into 236, identical by `var_to_str` (key order and int/float types included), and both Santa descriptions are identical.
  - The skins wire check passed 30/30.
  - The Santa-shop wire check fails one assertion with identical results on the native and the script path. It expects every non-Santa stand to be empty, but stands 153 and 156 are skin stands (added 2026-11-16, after the check). That fixture predates skin stands, so the failure is not a port difference.
  - Linux proxies are clean.

  Logs are in `builds/codex-port/claude-m16/`.
- **Loot-press kit tracking (module 17).** Claude helper. The new `LootPress` takes over `retail_game.gd`'s press-near-loot helpers:
  - the kit multiset differences (`_kit_lost`, `_kit_gained`);
  - the nearest reachable loot spot (`_loot_near`), with GDScript's widening of real_t components to 64-bit floats and Godot's `MAX` semantics;
  - the kit a press is compared against (`_kit_before_press`);
  - the per-room spot list (`_note_loot`).

  The script keeps the room, player and endpoint lookups. Its bodies stay as `_*_script` references behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/loot_press_native_verify.tscn` passed 7/7 (5 functions × 4,000 seeded cases, identical by `var_to_str`).
  - The pickup-targets wire check passed 25/25.
  - The loot-press wire check passed sections A, C and D. Section B could not run: the Elite Fire Forest portal is not in Eschaton's current gate rotation window, and that failure is identical with the script path.
  - Linux proxies are clean, and it compiles standalone.

  Logs are in `builds/codex-port/claude-m17/`.
- **Publication fixups for the SC arena and EUB telepads (module 18).** Claude helper. The new engine-free `PublishFixups` rewrites publication rows for three helpers:
  - `_sc_native_art`: merges a Star Cathedral hurtbox with its 0xF1-tagged art row, sizes the kernel's other art from the boss templates, and applies the hurtbox soundprefix. It runs on every publication frame in the SC arena rooms.
  - `_sc_sized`.
  - `_boss_telepad_reactions`: the EUB boss pads' teleport use and reaction.

  The script keeps the template loading and the map check, and its bodies stay as `_*_script` references behind `BARSTEAK_GLUE_NATIVE=0`. One edge case differs: a merged art row without a `vid` key would make the script abort the function, while native treats it as `""`. Published art rows always carry a vid. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/publish_fixups_native_verify.tscn` passed 6/6. It ran 3,000 random publications from the real templates with merging and 3,000 without (2,495 merges exercised), plus 1,000 telepad cases, all identical by `var_to_str`.
  - The SC Elite publication wire check passed 22/22, and the EUB telepad wire check passed 29/29.
  - Linux proxies are clean, and it compiles standalone.

  Logs are in `builds/codex-port/claude-m18/`.
- **Cathedral room-host split (module 19).** Claude helper. The new engine-free `RoomHostSplit.cathedral_parts` replaces `_cathedral_parts`, which deals a Star Cathedral run's rooms over its room-host parts: the arms and their hangers-on, breadth-first runs from each arm's root, the largest runs to the emptiest part, the boss last. Godot's `sort_custom` is an unstable introsort, so equal-size runs are ordered with godot-cpp's `SortArray`, the same algorithm, rather than `std::sort`. The script stays as `_cathedral_parts_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/room_host_split_native_verify.tscn` passed 3/3. Its 3,000 random routes, with 1–6 parts and every keep, were identical by `var_to_str`; 349 cases had more than 16 runs, so the introsort path was exercised.
  - The split-doors wire check passed 37/37 for `sc_run` with 3 room hosts (`RETAIL_ROOM_PARTS #1 [1, 29]`).
  - Linux proxies are clean, and it compiles standalone.

  Logs are in `builds/codex-port/claude-m19/`.
- **Mission-reward helpers (module 20).** Claude helper. The new engine-free `MissionRewards` runs four helpers:
  - `callout_pick`: the damage²-weighted callout winner, with ids sorted by Godot's `Array.sort`;
  - `_tally_damage`'s bookkeeping, per credited hit;
  - `_death_xp_paid`;
  - `_charstat_add`.

  The script keeps the roll, the records and the constants, and its bodies stay as `*_script` references behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/mission_rewards_native_verify.tscn` passed 6/6 (4 functions × 5,000 seeded cases, identical by `var_to_str`).
  - The mission-score wire check passed 66/66 (ice_boss).
  - `callout_verify.tscn` gives identical results with the script path: 22 ok, 2 fail, then it stops. That is a pre-existing fixture issue: `_call_out` now calls `_grant_keys`, which reads `record.room`, and the verifier's stand-in room records have none.
  - Linux proxies are clean, and it compiles standalone.

  Logs are in `builds/codex-port/claude-m20/`.
- **Map pack JSON (module 21).** Claude helper. The new `WorldJson` (`native/src/world_json.cpp`, with `godot_strtod.h`) parses `WorldData.load`'s gunzipped map packs straight from UTF-8 into Variant with Godot's semantics:
  - every number a float, via Godot's own strtod;
  - key order kept, and a repeated key keeps its first position with the last value;
  - any char ≤ 32 skipped as whitespace;
  - trailing commas accepted: MEASURED, Godot 4.7.1 accepts `[1,]` and `{"a": 1,}`;
  - the text cut at its first NUL.

  The same source is now the standalone server's parser (it replaces the helper's earlier `standalone/data/fast_json`), so both builds share one implementation. Godot's own parser stays behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/world_json_native_verify.tscn` passed 19/19: all 266 `data/world/*/*.json.gz` files are identical to `JSON.parse_string` by `var_to_str`, plus 17 edge cases. It is also faster: 0.94 s against Godot's 1.39 s for all 266 files, even through the GDExtension interface.
  - `world_native_verify` passed 17/17.
  - The standalone corpus is still 266/266 identical.
  - Linux proxies for both builds are clean.

  Logs are in `builds/codex-port/claude-m21/`.
- **Ironclad shield sweep (module 22).** Claude helper. The new engine-free `ShieldSweep` runs `RetailPlayer._swept_touches`, which includes `ShieldBlock.touches`: the slab test of a shot's move since the last world tick against each shield grown by its size. It runs per shot × shield-holding player × physics frame. GDScript's arithmetic is kept: real_t `Rect2`/`Vector2` sums, components widened to 64-bit floats for the slab maths, and Godot's `MIN`/`MAX`. It is called through a cached instance, not `class_call_static`, because the call is hot. The script stays as `_swept_touches_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/shield_sweep_native_verify.tscn` passed: 200,000 seeded cases are identical, including grazing edges, tiny and zero moves and long jumps. Native costs 0.31 µs a call against the script's 0.70 µs, call overhead included.
  - `ironclad_shield_clean_verify` passed (585 shield touches, nothing left behind), and `ironclad_shield_kernel_verify` passed.
  - Linux proxies are clean, and it compiles standalone.

  Logs are in `builds/codex-port/claude-m22/`.
- **Faction membership commands (module 23, group 5's first).** Claude helper. The new engine-free `FactionBook` runs `retail_social.gd`'s register, invite, accept, leave, kick, promote/demote and hand-over commands, with their lookups (`_faction_of`, `_member`, `_rank`, `_remove`, `_name_problem`, `_online_prefix`, `_online`). Each command changes the factions and invites in place, as the script does, and returns its effects in order (error, info, notice, save, apply). The script carries them out: every notice and save in these commands comes after every change, so the result is the same. The script bodies stay as `_*_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/faction_book_native_verify.tscn` passed 11/11. It drives two `RetailSocial` instances on stand-in game/server objects through 300 seeded sequences (15,900 commands, each sequence starting with a randomised register/invite/accept/promote/kick/hand-over scenario). Every call logged, every character stored, the factions, the invites and the saved file are identical, and every outcome is exercised (144 kicks, 395 rank changes, 321 hand-overs, 112 disbands …).
  - The faction-portal wire check passed 43/43 with `BARSTEAK_ESCHATON_FIXED_PORTALS=1`. In the default gate rotation the Graveyard portal is not in Eschaton, so the portal steps cannot run, but its faction steps passed there too.
  - Linux proxies are clean, and it compiles standalone.

  Logs are in `builds/codex-port/claude-m23/`.
- **Tells, faction chat and rosters (module 24).** Claude helper. The new engine-free `SocialChat` runs `retail_social.gd`'s tells (`/t`, `/r`: `_tell_command`, `_tell`, reply-to bookkeeping), faction chat (`/f`), the `/faction` summary, the `/froster` lines and the registry window's roster packet (`_send_roster`, with hidden admins offline to others). It uses `FactionBook`'s effects, plus chat-entry and roster-packet effects. The script bodies stay as `_*_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - `faction_book_native_verify.tscn`, extended to these commands and driven through `handle_text`, passed 17/17: 300 sequences, 15,900 commands, with 886 tells, 248 faction chats, 774 roster packets and 126 summaries among them, all identical with membership.
  - The owner-chat wire check passed 12/12, including a tell over the wire.
  - Linux proxies are clean, and it compiles standalone.

  Logs are in `builds/codex-port/claude-m24/`.
- **Run link rules (module 25).** Claude helper. The new engine-free `RunRules.allows` replaces `WorldRunState.allows`, which full_run.gd evaluates for every link on every kernel reply. It covers the Star Cathedral's boss, generator and `mid_cleared` rules, the Graveyard's switches, mid and boss gate, the Fire Forest's no-way-back mid, and the general requirement list (encounters, cleared and defeated roles, room flags). Two answers defer to the script, which then evaluates as before:
  - `NEEDS_ROOM`, where the script would build a room record that does not exist yet, so the room is built exactly as before.
  - `SCRIPT_ERROR`, where the script itself stops on a GDScript type error. MEASURED in Godot 4.7.1: `String(x)` takes only String, StringName and NodePath (not even null); `x == "text"` is an error unless x is null, String or StringName; `float()`/`int()` take int, float, bool, String and StringName.

  The script stays as `_allows_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/run_rules_native_verify.tscn` passed 5/5: 60,000 seeded states and links across every run family and requirement form are identical. Its 15,019 `SCRIPT_ERROR` answers match the 15,019 script errors exactly, and `NEEDS_ROOM` is checked separately.
  - The SC generator-door wire check passed 40/40, and the door-trigger wire check passed 20/20.
  - Linux proxies are clean, and it compiles standalone.
  - `run_rules.cpp` also holds module 26's `boundary_rect`, which nothing calls yet.

  Logs are in `builds/codex-port/claude-m25/`.
- **Door boundary rects (module 26).** Claude helper. `RunRules.boundary_rect` replaces `WorldRunState.boundary_rect`, which `full_run.gd` `_check_boundaries` uses for every boundary link × player × tick: a door's or gate's inner half (the side away from the room), else the trigger's own box. It keeps the real_t `Vector2`/`Rect2` arithmetic and converts as GDScript does (a StringName through String). Where the script would stop on a type error it answers null, and the script then answers. The script stays as `_boundary_rect_script`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/boundary_rect_native_verify.tscn` passed 2/2: 80,000 seeded props are identical as Rect2 (48,501 halved door/gate rects), and its 7,394 null answers match the 7,394 script errors exactly.
  - The door-trigger wire check passed 20/20.
  - The Linux proxy is clean.

  Logs are in `builds/codex-port/claude-m26/`.
- **Twenty-six-module milestone** (Claude helper, at `32ed28d7`). It covers modules 13–26:
  - All 19 required scenes passed with zero script or parse errors. The 16 `*_run_game_verify` scenes passed 22–161 checks each; `sc_run_native_game_verify` passed 18/18, `etl_retail_mechanics_verify` 15/15, and `mission_drops_verify` 289/289.
  - Independent TCP transport (`starbreak_server_verify.py`) passed 42/42.
  - The room-host wire check passed: 27 checks, 0 failed, no script errors in any process.
  - The door-trigger wire check passed 20/20 with module 26.

  Logs are in `builds/codex-port/claude-milestone-3/`.
- **Mission score bookkeeping (module 27).** Claude helper. `MissionRewards` gains the score rules of a boss win and of the score overlay, engine-free, with the script's authored tables passed in (`retail_game.gd` `_score_tables()`):
  - `award_all`: `_complete_mission`'s award for every player in the room (zone count, XP, level, the zone charStat, the account's totalscore and deeds, a level-up's UC). It checks every player before changing anyone; the sends stay in the script, in the same order.
  - `score_sheet`: `show_score`'s sums (base, gear and all-mission bonuses, final score, death XP), with `_death_xp`.
  - `deeds` (`_deeds`) and `level_uc` (`_level_uc`), also used by `_sync_account_score` and `_shell_lost`.

  Where the script itself would hit a GDScript type error, these answer null, change nothing, and the script answers. MEASURED (Godot 4.7.1): a script function that errors returns its type's default and its caller carries on, so a deferral must run the script, not emulate an abort. The reference stays as `_complete_mission_script`, `_award_script`, `_score_sheet_script`, `_deeds_script` and `_level_uc_script`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/score_bookkeeping_native_verify.tscn` passed 8/8: 4,000 seeded cases each for the four functions, with malformed saves mixed in, are identical by `var_to_str`, inputs included. Errors are counted per call with a `Logger`, and every native null is a case where the script raised one (and none elsewhere).
  - The mission-score wire check (`mission_score_wire_check.py`, Elite Frozen Blight) passed 66/66: wins, the cap, `/score`, death XP, `/revive` and the saved profiles, with no script errors.
  - Linux proxies are clean, and it compiles standalone (with `mission_score_native` and `uc_exchange`).

  Logs are in `builds/codex-port/claude-m27/`.
- The standalone build now links modules 15–27 (`PORTED_MODULES`). `build/<platform>/modules_smoke` calls each with an input whose Godot answer is known, and passes 14/14; the Linux proxy over the 30 standalone files is clean.
- **World room data (module 28).** `WorldRoomData` normalizes recorded and template object rows, partitions static terrain and encounter objects, selects the spawn record and calculates camera bounds. It shares property normalization with `ServerGlue` and polygon corner order with `WorldStepper`. GDScript still resolves BPB artwork, instantiates nodes and handles malformed rows through its reference path. The macOS universal build and ten-second boot passed, room-data parity passed on all three sampled packs, and Elite Strands gameplay passed 22/22. Both local Linux portability passes and the standalone compatibility syntax checks passed. Logs are in `builds/codex-port/m28-room-data/`.
- **Run plans and entry anchors (module 29).** `RunRules` builds generated and compiled room plans, selects a room from each authored basket, overlays the Graveyard policy and dynamic templates, and converts recipe entry anchors to logical feet coordinates. GDScript supplies the original Godot `[seed, role]` hash and continues to own generation, downloads and lazy room construction. The macOS universal build and ten-second boot passed. Fungus Cave gameplay passed 161/161 and the Cathedral seed and rejoin test passed 24/24 over room hosts after its join-log parser was adjusted for the existing `from` suffix. Godot and standalone compatibility syntax passes were clean. Logs are in `builds/codex-port/m29-run-plan/`.
- **Generated room packets and prefetch assignment (module 30).** `RunPackets` encodes and validates compressed recipe packets, maintains the existing 32-run FIFO cache, normalizes prefetch replies, and assigns roles to the same workers in the same order. Godot owns files, processes and network delivery. The macOS universal build and ten-second boot passed, as did all 24 Cathedral seed and prefetch wire checks and all 19 generated-room WebSocket checks (9 host, 10 guest). The sampled Elite Fire Forest's compressed packet matched the script bytes. The broader generation fixture has the same four failures with both paths: Frozen Blight and Elite Cathedral's descriptors identify their underlying Elite Frozen Blight and Cathedral workers, so the existing packet validator rejects those aliases. The port preserves that result. Both Linux portability and standalone compatibility syntax passes were clean. Logs are in `builds/codex-port/m30-run-packets/`.
- **Native full-run worker session (module 31).** `NativeRunSession` owns the kernel, queued replies, per-role backpressure, error reporting and shutdown. It still serializes commands as sorted Godot JSON at the original precision before the worker reads them. The script supplies the existing thread and operation choices and keeps its older-library path. The macOS universal build and ten-second boot passed. The representative async-then-sync sequence was identical to the script, including reply order, counters, errors and post-stop behavior. All 24 hosted Cathedral seed and rejoin checks passed. The older EFB event fixture flagged a later sword swing as a birth sound and flagged movement-law updates in both modes. Linux portability and standalone compatibility syntax passes were clean. Logs are in `builds/codex-port/m31-run-session/`.
- **Full-run object snapshots (module 32).** `ServerGlue.reconcile_run_snapshot` handles creation, property replacement, removal, protected local objects and prompt suppression in the same order on the live WorldHost. Scene and encounter effects still go through the existing host and object methods. Malformed rows defer to the script before applying effects. The macOS universal build and ten-second boot passed, native Cathedral gameplay passed 18/18, and the generator-door wire check passed 40/40. The fixture now records the old client world before issuing a travel command, avoiding a spurious wait when the new world arrived before the log reader. Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m32-snapshots/`.
- **Thirty-two-module milestone.** All 19 required gameplay scenes passed with zero script or parse errors. Independent TCP transport passed 42/42, six door scenarios passed 20/20, and room-host migration, crash recovery, cross-host callouts and rejoin passed 27/27. Logs are in `builds/codex-port/milestone-4/`.
- **Full-run link publication and boundary arming (module 33).** `ServerGlue` restores permanent Cathedral route fixtures, publishes link and Graveyard switch state, and keeps each player's walk-in arming in the original link and player order. The existing run permission checks, hurt-box calculation, and travel callback are used at the same points. The macOS universal build, ten-second boot, Elite Graveyard gameplay (47/47), and all six door wire cases (20/20) passed. Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m33-run-links/`.
- **Fire Forest archive isolation (module 34).** Each run now owns the dynamic templates that its ambushes and enemies extend. At seed 12345 the standalone probe found one changed archive document before the fix and zero after it, across 27 cached documents and eight rooms. The macOS universal build, ten-second boot and Fire Forest gameplay (22/22) passed. The Godot and standalone Linux portability syntax passes were clean. Logs are in `builds/codex-port/m34-eff-archive/`.
- **Retained rooms and run reply routing (module 35).** `ServerGlue` parks and restores the same scene nodes and controller, suspends group visibility and process modes while parked, and routes shared bridge replies to the proper role in arrival order. The macOS universal build and ten-second boot passed. Cathedral gameplay passed 22/22 and Elite Graveyard gameplay passed 49/49, including the same boss fight pausing and resuming with its original process mode. Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m35-run-cache/`.
- **Full-run player snapshots and worker step commands (module 36).** `ServerGlue` samples local and remote player bounds, facing and HP, then builds the worker step with copies of pending feedback, interactions and Graveyard progress. The adapter keeps its original backpressure and queue consumption. The macOS universal build, ten-second boot, one byte-for-byte comparison with a server puppet and local player, and Elite Graveyard gameplay (49/49) passed. Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m36-run-step/`.
- **Full-run worker event dispatch (module 37).** `ServerGlue` applies the kernel's ordered object events, movement and room effects through the existing WorldHost calls. Boss fall bookkeeping, Graveyard friendly contacts, announcements and speech still use the adapter's established callbacks. The macOS universal build and ten-second boot passed, along with Elite Underground Base gameplay (22/22) and Cathedral generator-door wire checks (40/40). Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m37-run-events/`.
- **Full-run worker command dispatch (module 38).** `ServerGlue` applies Patriarch platform access, telepad position and velocity, and Graveyard actor notifications in kernel reply order. Cathedral's group warp still follows the adapter's existing travel routes. The macOS universal build and ten-second boot passed. The Patriarch platform wire check passed 10/10 and Underground Base telepads passed 29/29. Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m38-run-commands/`.
- **Thirty-eight-module milestone.** All 19 required gameplay scenes passed with zero script or parse errors. The TCP transport passed 42/42, six door scenarios passed 20/20, and room-host migration, crash recovery, cross-host callouts and rejoin passed 27/27. Logs are in `builds/codex-port/milestone-5/`.
- **Cross-host run progress (module 39).** `ServerGlue` matches the proper split instance, clocks it once from the hub's epoch, and routes generator progress without echoing previously shared entries. The generator ledger lives in the engine-independent `RoomHostSplit` code. The macOS universal build and ten-second boot passed. The representative clock and generator interchange matched the script byte for byte, and four hosted Cathedral parts passed 37/37 split-door wire checks. The Godot and standalone Linux portability syntax passes were clean. Logs are in `builds/codex-port/m39-run-sync/`.
- **WorldHost property updates and encounter HP reconciliation (module 40).** `ServerGlue` applies door prompt policy and mission movement markers, then reconciles kernel HP answers with the client's pending damage in the original property order. The macOS universal build and ten-second boot passed. The delayed-hit and subsequent-heal case matched the script byte for byte. In the two-client Elite Graveyard generator probe, 75 hits produced zero HP rises and zero uncredited damage on hits before the death window. Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m40-host-props/`.
- **WorldHost target capture and player feet (module 41).** `ServerGlue` reuses the same native remote-player scan for controller targets and fallback placement. It retains local-first order, the game's hurt-box callback, logical-to-millipixel conversion and host-local feet coordinates. The macOS universal build and ten-second boot passed. Cathedral gameplay passed 22/22 and all six door wire scenarios passed 20/20. Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m41-host-targets/`.
- **WorldObject property updates and clears (module 42).** `ServerGlue` applies property aliases in order, resets pose and animation clocks, keeps movement laws local, and removes the has-bits for cleared optional fields. The established scene refresh callbacks still run in order. The macOS universal build and ten-second boot passed. The sampled VID change, movement copy and optional-field clear matched the script byte for byte, and native Cathedral gameplay passed 18/18. Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m42-object-props/`.
- **Damage mitigation and delivery (module 43).** Shared C++ armor formulas preserve the original integer division, critical bypass and damage floors. The native dispatcher reuses the script's receiver-argument cache and passes the same arity and hit position. The macOS universal build and ten-second boot passed, all 90 damage checks passed, and Captured Blast verification reported zero failures. Both Linux portability syntax passes were clean. Logs are in `builds/codex-port/m43-damage-rules/`.
- **WorldObject hits and removal (module 44).** `ServerGlue` applies the same mitigation and HP prediction, calls existing damage visuals and statistics in order, and preserves shield holds, removal signals, destroy reasons and encounter reports. The macOS universal build and ten-second boot passed. Elite Fire Forest gameplay passed 22/22. The two-client Graveyard generator probe landed 138 hits with zero HP rises or lost damage before the death window. Both Linux portability syntax passes were clean. The generic `/kill` probe reached its deadline in Elite Cathedral's boss and Star Cathedral's Patriarch on both native and script paths, with no script errors. Logs are in `builds/codex-port/m44-object-damage/`.
- **Forty-four-module milestone** (finished by the Claude helper: Codex ran out of credits partway through its milestone-6 run at `7a3b8dfc`). It covers modules 39-44.
  - Codex's own run had already passed the room-host wire check (0 failed), the independent TCP transport check (42/42) and the door scenarios (0 failures).
  - The helper reran the scene suite (Codex's `run.py`, unchanged) on the same library. That library was built after the last source change. All 19 required scenes passed with zero script or parse errors:
    - the 16 `*_run_game_verify` scenes passed 22-161 checks each;
    - `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289.
  - The ten-second boot passed.

  Logs are in `builds/codex-port/claude-milestone-44/` and `builds/codex-port/milestone-6/`.
- **Full-run reward placement (module 45).** Claude helper, continuing Codex's queue after it ran out of credits. The new engine-free `RunRewards` decides in `full_run.gd` `_maybe_chest`:
  - whether a room's chest is due: a boss or midboss room, or EUB's wave chamber, once defeated; the boss room on an early win; the Derelict's boss 0.25 s into its death phase;
  - where it stands before the room is asked: the recorded spot, else the boss's feet; the Derelict kernel's reward point; the Graveyard midboss's and the Cathedral Patriarch's fixed points.

  The script keeps the unlock, the room's own queries (`holds_point`, `room_player_feet`, the floor probe) and the drop. The due test runs every step, through a cached instance. Where the script would stop on a type error the native code answers null and the script answers. The bodies stay as `_chest_due_script` / `_chest_feet_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/run_rewards_native_verify.tscn` passed 4/4: 40,000 seeded rooms and statuses (malformed values included) are identical for both functions. Every native null (34 and 45) is a case where the script raised an error.
  - `derelict_victory_verify` passed 10/10 (the boss chest behind the flash, on the floor) and `derelict_combat_verify` 87/87. `egy_run`, `eub_run` and `sc_run` game verifies passed 49/49, 22/22 and 22/22. None had script errors.
  - The Linux proxy is clean; it also links into the standalone build.

  Logs are in `builds/codex-port/claude-m45/`.
- **Boss falls and the strongest enemy (module 46).** Claude helper. The new `RunKillDrops` reads the room's live WorldObjects natively (`props.ownertype`, `most_hitpoints`, `rect_logical()`):
  - `strongest_enemy` (`full_run.gd` `_strongest_enemy`);
  - `boss_fall` (`_note_boss_fall`): an enemy of a boss room with 1000 hit points or more and at least half the strongest's, and the feet its chest then stands at.

  A freed object in the room is skipped as GDScript's `is_instance_valid` skips it (the engine's `booleanize`). It is engine-bound, so it is not in the standalone build. `_drop_for`'s supply roll was already native (`KillDrops`); its spawning stays in the script. The bodies stay as `_strongest_enemy_script` / `_note_boss_fall_script`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/run_kill_drops_native_verify.tscn` passed 3/3: 6,000 seeded rooms of stand-in objects with freed ones among them, and every object's boss-fall answer, are identical (3,861 boss falls).
  - `efb_run` and `est_run` game verifies (boss chests at the boss's feet) passed 22/22 each, and `derelict_victory_verify` 10/10, with no script errors.
  - The Linux proxy is clean.

  Logs are in `builds/codex-port/claude-m46/`.
- **Free spots beside a player (module 47).** Claude helper. The new engine-free `SpotsBeside` runs `retail_game.gd` `_spots_beside`, where `/revive all`, `/tpall`, teleports and joining players are placed: up to `count` ground spots beside the feet, REVIVE_ALL_STEP px apart, right then left, REVIVE_ALL_SPOTS each side. Each spot is on the ground under the step (`GroupArrival::ground_under`) and its REVIVE_ALL_BODY touches no wall; the feet fill any spot left. It keeps the script's double-then-real_t arithmetic. It answers null where the script would stop on a type error. The body stays as `_spots_beside_script`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/spots_beside_native_verify.tscn` passed 3/3: 6,000 seeded rooms (floors, ledges, walls, decoration, malformed rows) give identical spots, 25,292 on the ground. The 179 native nulls are exactly the script's errors, and the constants match.
  - The revive-all wire check passed 42/42 and the teleport wire check 53/53.
  - The Linux proxy is clean; it links standalone (with `group_arrival.cpp`).

  Logs are in `builds/codex-port/claude-m47/`.
- **Forty-seven-module milestone** (Claude helper; modules 45-47).
  - All 19 required scenes passed with zero script or parse errors: the 16 `*_run_game_verify` scenes 22-161 checks each, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289.
  - Independent TCP transport passed 42/42, the door-trigger scenarios 20/20, and the room-host wire check 27/27 (0 failed).

  Logs are in `builds/codex-port/claude-milestone-47/`.
- A second helper session ports `player_stats.gd`'s computations on branch `port-player-stats`, with its own section below once merged.
- **Helper branches merged (2026-11-22), with the user's go-ahead.** Four helper sessions ported in parallel, each in its own worktree and its own files (lane map: `LANES.md` in the sessions' shared notes). Their branches are now merged into `codex-port`:
  - `claude/port-retail-game-151d6e`: helper A, A1-A8 (retail_game.gd, retail_commands.gd).
  - `claude/port-world-scripts-2fa67e`: helper B, B1-B6 (scripts/world, scripts/missions).
  - `claude/port-host-room-scripts-05e96b`: helper C, C1-C6 (room hosts, room rules, the wings, the shield pass).
  - `claude/port-player-stats-413692`: P1-P7 (player_stats.gd, retail_character.gd, the new player).

  Each has its own section below. The only conflicts were `register_types.cpp` and this file, both appends: both sides kept, and no branch line lost (checked line by line). Results on the merged tree:
  - The macOS universal build and ten-second boot passed (ready, 0 script or parse errors).
  - All 19 required scenes passed with zero script or parse errors: the 16 `*_run_game_verify` scenes 22-161 checks each, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289.
  - Independent TCP transport passed 42/42, the door-trigger scenarios 20/20, and the room-host wire check 27/27 (0 failed).
  - All 26 of the helpers' new verifiers passed again on the merged library.
  - The Linux proxy is clean on the 23 merged translation units and `register_types.cpp`.
  - The standalone server, which links none of the merged files, is unchanged: its EFF room matches Godot's frame for frame (478 of 478 compared), and the hub world is 208/270 (the gates differ only by their random choice).

  Logs are in `builds/codex-port/milestone-7/`.
- **Second merge (2026-11-22): B7-B8 and C7-C8.** The helpers' two extra modules each, merged the same way (appends only, no line lost). On the merged tree:
  - The universal build and boot passed.
  - All 19 required scenes passed with zero script or parse errors.
  - Transport passed 42/42, doors 20/20, room hosts 27/27.
  - The four new verifiers passed: `eschaton_rules` 5/5 (run with `-- --no-world-save`, which it requires so that it writes no server save), `mission_table` 4/4, `retail_shop_record` 7/7, `scene_rows` 6/6.

  Logs are in `builds/codex-port/milestone-8/`.
- **Merged the items/player lane (IP1-IP7, `12ceee0c`) and main as deployed (snap58, `6ffcfd02`), 2026-11-22.**
  - The coordinator merged codex-port at `0f22e9a9` with main and deployed it (snap58, 06:54 UTC). Its source changes against that base (main's work and the merge fixes, such as RunHandlers TRIP_MISSION = 3 for the EUB wave telepad's side room) came back as branch `main-snap58` (`adf91631`) and merged cleanly. Left out: the prebuilt library, `web_accounts.gd` / `web_bridge.gd` (left alone), and probe artifacts.
  - `starbreak_server.cpp`'s new client-law exception (the Cathedral's summon marker) reached the standalone through `tools/sync_wire_props.py`.
  - On the merged tree:
    - both builds and the boot passed;
    - all 19 required scenes passed with zero script or parse errors;
    - transport passed 42/42, doors 20/20, room hosts 26/26 (main's updated check);
    - the lane's 7 verifiers passed (key depository 30/30, item data 22/22, catalogue 14/14, inventory 11/11, save items 7/7, character read 5/5, write rest 5/5);
    - the standalone is unchanged: its EFF room 482/482 and peers 40/40, the hub world 226/270, hub peers 81/81;
    - the Linux proxy is clean on the 20 merged translation units and the standalone's 111.
  - Logs are in `builds/codex-port/milestone-9/` and `milestone-10/`. An earlier room-host run in milestone-9 was killed by an outside SIGTERM after 17 passes (no failure); LANES.md now forbids killing processes by pattern.
- **Merged round 2's finished lanes (2026-11-22 ~03:00): rooms/world W1-W16, missions B MB1-MB12, items/player IP8-IP13.** The first two sessions may not `git commit`, so their commits were made from their prepared series (W's `builds/w/series/apply.sh`, MB's `builds/mb/series/make_commits.sh`), read first, after each session stopped. Only appends conflicted (`register_types.cpp`, this file), both sides kept, and no line was lost. `full_run.gd` merged automatically with main's plan 3 intact. On the merged tree (`54ffe9fa`):
  - both builds and the boot passed;
  - all 19 required scenes passed with zero script or parse errors;
  - transport passed 42/42, doors 20/20, room hosts 26/26;
  - all 27 new verifiers passed, among them `RunDriver` 4/4, `RunObjects` 3/3, `RoomInteractables` 31/31, `RoomTables` 13/13, `RetailCatalogue` 26/26 and the MB controllers 2/2-5/5;
  - the standalone is unchanged: EFF 482/482, hub world 229/270, hub peers 81/81, emotes identical;
  - the Linux proxy is clean on the 29 merged translation units.

  Logs are in `builds/codex-port/milestone-11/`. compat gained `Variant::get_named`, `get_validated_object` and `PackedStringArray(Array)` (`eaceb045`), so RunDriver, RunRoom and RunRoute compile standalone.
- **Merged IP14-IP16 (`755a951c`): the login catalogue without Godot, and the command model's save/load/write.** On the merged tree: both builds and boot passed; 19/19 scenes with no script errors; transport 42/42, doors 20/20, room hosts 26/26; `retail_model_native_verify` 8/8; `login_catalogue_wire_check` PASS. The standalone hub now builds its login catalogue with `LoginCatalogue::build()`, identical to a live Godot hub's. Logs are in `builds/codex-port/milestone-12/`.
- **Merged lane W's standalone run room (`9b6ef78e`) and wired travel into it (`18f17fdc`).** On the merged tree: both builds and boot passed; 19/19 scenes; transport 42/42, doors 20/20, room hosts 26/26; `run_objects_native_verify` 3/3; the standalone's EFF room 482/482, hub 228/270, peers 81/81, emotes identical. A hub login can travel into a kernel run's entry room without Godot (`--travel-on-join=<run>`): against Godot's `/map eff_run`, 320 of 328 rows are identical (HELPER_NOTES.md stage C). Logs are in `builds/codex-port/milestone-13/`.
- **Merged IP17-IP18 (`033a6098`) and missions B's round 3, MB13-MB14 (`2aa4691a`), 2026-11-22.** The chest rolls and chest items engine-free (ChestRolls, ChestItems); the Fungus Cave enemies (CaveFsmNative, and CaveFsmStore on RunObjects for the standalone); the Underground Base robots (DumbRoomCore); Godot's sort and callable dispatch without callable_mp. On each merged tree:
  - both builds and the boot passed;
  - 19/19 scenes; transport 42/42, doors 20/20, room hosts 26/26;
  - chest_items 9/9, chest_rolls 2/2, mission_drops (exit 0), cave_fsm 4/4, dumb_room 5/5, efc_run 5,599/5,599, efc_boss_flies 205/205;
  - the standalone: KillDrops replay 6,000/6,000, the EFF travel, EFF room 482/482, hub 226/270, peers 81/81;
  - the Linux proxy is clean.

  compat's hash() now matches Godot 4.7's recursive hash (`a5311095`, found by lane MB). Logs are in `builds/codex-port/milestone-14/` and `milestone-15/`.
- **Merged lane R's R1-R26 (`752f14ea`), lane W's step 2 (`1e4f0cae`) and MB's round 4 (`be75961d`), 2026-11-22 ~06:00; fixed `ServerGlue.press_score`.**
  - Lane R found that the native `press_score` (`server_glue_press.cpp`) still used the old overlap-area rule. The script has had the client's rule since snap58: touching boxes score 0, the overlap counts in whole client pixels (`mPixels >> 8`) x1024 over the object's own, and the work is done in mPixels. So with natives on, the USER-REPORTED "sitting on top of the home portal" fix only held on the script path. **This is a live bug in the deployed snap58 (`adf91631`).** The native copy now has the script's rule (`Interactable.overlap_score`, = `PressRules::overlap_score`).
  - On the merged tree (milestone-16):
    - both builds and the boot passed;
    - 19/19 scenes; transport 42/42, doors 20/20, room hosts 26/26, chest_per_player 0 failures;
    - all 25 of lane R's new verifiers passed, plus server_glue 86,351/86,351 and loot_press 7/7. capture_rows, gate_book and server_glue had to be rerun without `--no-world-save`, which they reject. coop_book's first run failed on load timing and passed alone;
    - efc_run 5,599/5,599, efc_boss_flies 205/205;
    - the standalone's EFF room 482/482, hub 226/270, hub peers 81/81, emotes identical;
    - Linux proxy: the standalone tree is clean (131 files). One error is in MB's `mb_dumb_missions.cpp`: `std::string` without `<string>` under libstdc++. MB has been told.
  - Logs are in `builds/codex-port/milestone-16/`.
- **The standalone hosts in-run trips and the way back to the hub (main session, 2026-11-22).** `session.cpp` now hosts both run kinds:
  - It keeps run instances (`RetailRun`, shared by an instance's rooms, as `run_caches`) and rooms keyed `<map>@<role>#<instance>` (`_room_key`).
  - It hosts lane MB's `GodotRunRoom` (fc_run, efc_run, the Underground Base missions) alongside lane W's `RetailRunRoom`.
  - It turns the rooms' notes into trips. A walk-in door into another room of the run becomes `enter_run`. A way out, or a Godot run's leave, returns to the hub, arriving at the mission's Eschaton portal (`Room._arrival_point`, exported by `tools/godot_export_hub_returns.gd` to `data/hub_returns.json`).
  - It sends `take_messages` (shakes, flashes, titles, notices, NPC lines) and `sound_update` after each publication.
  - It builds a trip's CreateWorld at the trip, as `_travel` does. That fixed the last difference against Godot's `/map eff_run`: 328 of 328 rows are now identical (was 320/328).
  - `tools/run_trip_check.py` walks a client through three doors with no Godot: eff_run entry -> exploration1 -> rock_ascent -> exploration3, and fc_run entry -> floor1 -> floor2 -> floor3. Each trip goes LoadPVid, CreateWorld, sub-world, CreatePlayer.
  - Players in one run room see each other. StarBreakServer's one world per client (`world_key`) decides it: `relay_report`, `replicate_peers` and emotes stay within the hub or within a run room, and a run room's publication replicates its peers. `tools/run_peers_check.py` covers it. Two clients travel into eff_run's entry and see each other there (createsubworld, then about 60 updates each). Client 0 walks on to the next room. Client 1 then gets destroysubworld and no more of its updates, and client 0 gets none of client 1 in its new room. Unchanged: EFF practice room peers 41/41, hub peers 81/81, emotes identical, EFF room 482/482.
  - A sweep of every run map's entry plus one trip (`builds/codex-port/run-trips/`). 14 of the 16 gate runs, and the Derelict, enter and walk a door into the next room with no Godot: fb, tl, fc, efb, eff, ff, eub, ub, etl, efc, sc, esc, evq, vq. The Derelict's exit door brings the player back to Eschaton at its portal (`run_trip_check.py --exit`). Strands (st, est) and the Underground Base missions enter, but their doors are pressed, not walked, so they wait for presses. The Graveyard runs (egy, gy) are not hosted yet; lane W has them.
  - Not yet: presses and hits in run rooms (lane R's `retail_play`, assigned), the win's completion and keys, the gates' instances (`_instance_for`: every party shares instance 1 for now; part of lane R's presses), rooms freed when empty (`resumed`).
- **The standalone hub's scene rows (main session, 2026-11-22).** These are retail_game.gd `_capture_children` over the Eschaton scene: the Home entrance, the 8 key drops, the shops' purchase boxes and their item art, the UC converter, and the training dummy's art and hurtbox.
  - They are made without Godot by lane R's `CaptureRows` (R1), from the room's capture table (`data/hub_scene.json`, written by `game/tools/capture_table_export.gd`) and `data/hub_receivers.json` (`tools/godot_export_hub_receivers.gd`: the dummy's hurtbox as `_objects` makes it, the sprite ctx and the dummies, which `PublishRows.hub_rows` leaves alone). They go in walk order after the walkers, with each receiver's hurtbox before the sprite that links it.
  - Self-check at boot: `RETAIL_SCENE_CHECK 22/22 rows as the script made them`.
  - Hub world against Godot: 242/270 rows identical, none missing (was 227/270, 23 missing). The remaining differences are the random gates (20) and the hat shop's random stock (8: lane IP's shops module will roll it).
  - Hub peers 81/81, emotes identical.
  - The 17 press targets they leave (`record.targets`) are kept for lane R's presses.
- **Saves carry over between the two servers (main session, 2026-11-22).** `tools/save_cross_check.py`:
  - Each server makes a new account's save (a hub login as "Hero" with the scripted kit, score, UC, stash and drop reports). The two saves are byte-identical (978 bytes).
  - Godot and the standalone each reload each other's save. Each reload sends the same about the player (303-309 frames identical; the tail is publication timing) and leaves byte-identical saves (979 bytes).
  - So a redeploy can take the live `--profiles` folder as it is, and a rollback can too.
- **The standalone under load (main session, 2026-11-22).** New measurement tools:
  - `BARSTEAK_LOAD_LOG=<s>` makes the server print STANDALONE_LOAD lines: tick mean, max, ticks over the 16.7 ms budget, and ms in the hub, the run rooms' frames and their publications. STANDALONE_TICKS prints at exit.
  - `hub_soak.py --travel=<runs>` spreads its logins over run rooms.
  - `tools/room_profile.py` runs one room under an in-process SIGPROF sampler; `sample` cannot attach here.

  MEASURED on this Mac, shared with other sessions:
  - The hub alone with one player costs 1.1 ms a tick. Godot's own measurement was 4.9 ms a frame for Eschaton with 4 idle players (SERVER_FRAME_PERF.md).
  - One player per room: eff_run 5.8 ms a tick, fc_run 4.1, efc_run 3.2, sc_run 0.4. But sc_run holds 2.1 GB of memory.
  - 8 clients in 8 run rooms: 22 ms a tick (over budget, ~38 ticks a second) and about 3 GB.
  - Inside a kernel room's frame, 67% is the kernel's step. 48% of the frame is `pget(dict, "key")` lookups (String from a literal, key hash, scan).

  Compat fixes, behaviour unchanged:
  - `String(const char *)` hands out a shared text per literal pointer (direct-mapped per thread, checked with strcmp).
  - A shared text keeps its hash.
  - Result: eff_run 5.86 -> about 4.2 ms a tick. compat_selftest output is identical. eff_run against Godot is identical frame by frame (600 frames, store 32,965 and published 68,944 rows). fc_run@floor1 is identical, and the hub and peers are unchanged.

  - compat's Dictionary kept its entries in a `std::deque`. libc++ gives every deque a 4 KB block, so each small dictionary cost 4 KB. Each entry is now its own allocation (`EntryList`), and references stay stable as before.
    - sc_run's room opens in 162 MB (was 818 MB).
    - The 8-room soak runs at 60 ticks a second: mean 11.7 ms a tick (was 22), 0.99 GB (was about 3 GB). Godot's hub with sc_run peaks at 808 MB.
    - Unchanged: compat_selftest identical; eff_run (600 frames) and sc_run (300 frames, 4 links) identical to Godot frame by frame; EFF room 482/482, hub peers 81/81, the fc_run trips.

  - **The run rooms' frames now run in parallel** (`server/room_pool.hpp`), standing in for Godot's room-host processes.
    - The kernels' shared state is thread-safe. `retail_floors`, `recorded_floors` and `generating_room` are per thread (set and read within one request). `plain_key`'s table is per thread. The Derelict art cache has its own lock, and its env switches are magic statics. The ten lazy species and layout tables are made under `std::call_once` (sc_gen's `three_door_cuts` set `loaded` before filling).
    - `fullrun::set_room_locks(true)` (standalone only) gives each kernel its own lock. The Godot build keeps `kernel_mutex` as before.
    - The pool runs each run instance's rooms as one task, since they share one kernel. Default: half the hardware threads, at most 8 (`BARSTEAK_ROOM_THREADS`, 0 = off). Notes, messages and publications stay on the main thread.
    - 8 rooms: 7.0 ms a tick (was 11.7), over-budget ticks 100/300 -> about 3/300.
    - Unchanged in the standalone: EFF room 482/482, eff_run frame by frame against Godot, the eff_run/fc_run trips, run peers, the hub travel. Unchanged in the Godot library: boot clean, all 16 `*_run_game_verify` scenes, efc_run 5,599/5,599, sc_run native 18/18, mission drops 289/289. Linux proxy clean on the 15 changed files. Logs are in `builds/codex-port/kernel-locks/`.
- **Hub presses on the standalone: a gate takes the player into its run (main session, 2026-11-22).** Lane R's play loop (R27-R28, `RetailPlay`) is wired into `session.cpp`.
  - The hub keeps retail_game.gd's room record. Each publication rebuilds its press targets as `_objects` does: the key master, the pressable gates (`_gate_targets_script`), the Derelict portal (open or sealed), the scene's CaptureRows targets and walk-ins, and the training dummy as a receiver. The targets' boxes are kept over time (ServerGlue.keep_target_boxes's rule) and `record.objects` is the last publication.
  - A client's type 133 pose goes with its next type 14 input, as StarBreakServer hands it on. State replies and poses move the player's box (`update_native`'s feet_box).
  - A PlayerInput press runs `RetailPlay::input` (PressRules' best target and press action). A portal or gate press then runs `RetailPlay::press_trip` (`_instance_for`, the portal book, portal keys with `take_key_drop`). The gate book actions go to the rotation, and `enter_run` takes the trip's instance.
  - `tools/hub_press_check.py`: a client stands on a gate and presses interact. Gate 7000000 opens and is counted, and the client travels into `evq_run@entry#1` (LoadPVid, CreateWorld, sub-world, CreatePlayer).
  - Unchanged: EFF room 483/483, hub world 244/270 (nothing missing), hub peers 81/81, emotes, trips.
  - Not yet: run rooms' presses and hits (they need `RetailRunRoom::record()`, asked of lane W), the hub's shop, station, depository and key master actions (lane IP's hub_shops), the bay re-issue, the Wildfire blast gate, /quick and the elite key in run_entrance, factions.
- **Run rooms take hits and presses, and the hub's shops and run rooms' chests are wired, all without Godot (main session, 2026-11-22).**
  - A run room's state replies go through lane R's `RetailPlay::state_reply` on lane W's `RetailRunRoom::record()`. It credits hits and kills, and `store_receivers` runs after each publication. Its presses go through `RetailPlay::input` and `apply`. The room publishes on the server's clock (`publish(population, now_ms)`), so `_refused` and the play loop's `credited_at` agree.
  - `tools/run_kill_check.py` uses research/tools/perf's client in combat mode. In eff_run's entry, all 92 damageable objects go (5 go without shooting).
  - **Open:** no boss ever takes the credited damage. The four tried were eff_run@mid's goblin master, fb_run@boss, tl_run@boss and st_run@boss's jungle boss. `["damage", id, n, player]` reaches `RetailRunRoom::damage`'s kernel feedback, but HP stays and `_refused` gives it back. Lane W is comparing it with Godot's FullRun.on_damage. Ordinary enemies die by the client-removed path.
  - The hub's stands are lane IP's `HubShops`: the key pillars, the Santa, hat and skin stands, and the UC exchange. Their rows replace the captured ones (a pillar's keys, this window's hats, a rotation's new stand ids, which re-key the hat targets). The play loop's deposit, buy_hat, buy_skin, buy_shop, exchange and key_master presses go to `HubShops::press`. Its actions run through set_character, save, chat, Delta and control. The depository ticks with each publication. Hub world against Godot: **249/270** rows identical, nothing missing (the 21 left are the random gates).
  - A kernel room's chest is lane IP's `RunChests`. The room's notes go to it, then maybe_drop on `chest_view()`, the fall, the offer (CreateLoot per player), its rows in each publication, and a press opens it. A boss kill is needed to see one, so this waits on the damage fix above.
  - compat: `Array::shuffle` is Godot's algorithm on the global generator; the same seed gives Godot's order. Added `Variant::get_indexed` and the `VARIANT_ENUM_CAST`/`VARIANT_BITFIELD_CAST` shims (lane MA's reports). Vector2 already printed as Godot's (checked). Left as is: a Variant does not keep a RefCounted alive. Changing that would double-free objects that code holds in `unique_ptr`s.
  - `--travel-on-join` takes `<map>@<role>@<entry>` (a room for checks), and `BARSTEAK_PLAY_TRACE=1` prints the play loop's actions.
  - Checks on this build: EFF room 482/482, hub 249/270, hub press, eff_run trips, run peers, run kills, compat_selftest unchanged, Linux proxy clean (150 files).
- **The play loop in Godot-driven rooms too (main session, 2026-11-22).** Lane MB's `GodotRunRoom::record()` (`3b4ca956`, merged) lets state replies, presses and receivers run on either room. A small generic apply covers damage, destroyed and interact, and both rooms publish on the server's clock.
  - fc_run's entry: 58/58 damageable objects shot down.
  - The Fungus Cave boss room's scales and minions go (110 of 122). Its body segments stay at their gated hit points (its stages).
  - Unchanged: EFF room 482/482, hub press, the eff_run and fc_run trips, run peers.
- **Kill drops and the boss win on the standalone (main session, 2026-11-22).** Merged R29-R33 (`5b44b2ad`), IP21 (`f74b99dd`) and MB's `99eebb87` (`22f6ba31`), then wired them in:
  - Each run room has lane IP's `RunLoot`. A kernel room's kill runs its kill plan before `destroyed`, and a boss's fall becomes a note for the chest. A Godot-driven room's "drop" notes roll its drops. The pickups fall and are offered at each publication, one CreateLoot per player, noted in the hub's `LootBook`. Presses get `loot_spot` and `pickup_hold`, and a `pickup` clears the spot. Shooting gave eff_run 46 CreateLoot and fc_run 7.
  - The chests' data and the catalogue's tables now load for any room (the drops roll on RunChests' shared tables).
  - A room's victory note runs lane R's `RetailPlay::boss_defeated`, using `data/boss_tables.json` and the hub's portal book. Its actions run through set_character, Delta, ShowZoneCompleteScore (36), chat, save and control. Its chest keys go to the room's chests and closing gates go to the rotation. Not yet seen live, because no kernel boss takes damage yet (lane W).
  - compat: `BARSTEAK_KEY_TRACE=1` prints the key and a backtrace for each missing-key read.
  - Unchanged: EFF room 483/483, hub press, the fc_run and eff_run trips, run peers.
- **Players' chat and social on the standalone; trips use TripFacts (main session, 2026-11-22).**
  - A typed line (type 19) first goes to the key master's /buy (lane IP's HubShops), then through lane R's `SocialPlay`. Every player is answered as one without rights, as the deferred rights review requires.
  - Its actions run through the hub: chat, chat entries, room chat by `locations` (StarBreakServer::send_player_chat's form), the faction roster (46), user links (43), /lobby back to the hub. /link, /unlink and /owner answer that they are not available.
  - Faction requests (44/45) and the social tick, once a second, run too.
  - `tools/chat_check.py` has two clients on each server; client 0 types eight lines (room chat, /help, /who, /friends, a whisper, an unknown command, /f, /lobby). **Every Chat frame is identical to Godot's on both clients** (23 and 2).
  - Portal trips take the mission, room mission and key zone from lane R's `TripFacts` (`data/trip_tables.json`), and run_entrance's rest (the Derelict's, the elite key's) from it.
  - Not yet: saving the faction and friend stores, show_score, /quick.
  - Unchanged: EFF room 482/482, hub press (two seeds), trips, run peers.
- **Milestone-17 (2026-11-22).** Run on the merged tree after R27-R28, MB 98b429e1, W series4, IP20 and MA1-MA19 (`782526f0`, with the kernel locks, room pool and hub presses):
  - both builds and the boot passed;
  - 19/19 scenes; transport 42/42, doors 20/20, room hosts 26/26, chest_per_player 0 failures;
  - lane MA's 13 verifiers passed (city 25/25 and 6/6, forest 13/13 and 3/3, hulk 19/19, 5/5 and 13/13, jungle boss room 7/7, jungle controllers 26/26, jungle pack 4/4, jungle room 7/7, MaMission 27/27, mission extras 13/13), and play_rules 5/5;
  - efc_run 5,599/5,599, efc_boss_flies 205/205;
  - the standalone: EFF room 482/482, hub 242/270 with nothing missing, peers 80-81/81 (timing), emotes identical, the EFF travel, fc_run trips, run peers, hub press, eff_run frame by frame against Godot;
  - Linux proxy clean on the 43 changed native/src files. The standalone tree had one header the proxies' libcs lack: `execinfo.h` from the missing-key trace, now included only where it exists. Clean again on 178 files.
  - Logs are in `builds/codex-port/milestone-17/`.
- **The rest of `_state` on the standalone (main session, 2026-11-22).** Each state reply in the retail hub or its run rooms runs lane R's `RetailPlay::state_extras` before its reply part: the pose, the Toaster's sounds and combo, its controls, old-client warnings, the level sync, the elite key's spending, refill, /nohit and the shake. Its actions run through the hub: room sounds to everyone but the player, Deltas, controls, chat, the character. Not in the `--map` practice room, which is not the retail game.
  - Unchanged against Godot: hub peers 81/81 with emotes, the hub's login stream with state replies identical for 300 frames (up to the CreateWorld, whose random gates the hub check covers), the EFF room with state replies 481/481 and without 482/482.
  - Not yet: shields, homing, Home.
- **The social stores persist (main session, 2026-11-22).** Factions and friends are kept beside the profiles folder, as retail_social.gd and RetailFriends keep them (`<profiles>/../factions.json`, `friends.json`). They load at the first social use and are written on SocialPlay's `save_factions`/`save_friends`: JSON with tabs (factions with sorted keys), a temporary file renamed over the store. `chat_check.py --stores`: /friend, /friends, /unfriend, /friend on each server gives replies identical to Godot's and a byte-identical `friends.json` (91 bytes).
- **Service options and deploy readiness (main session, 2026-11-22).**
  - New options:
    - `--announce-file` (retail_social.gd poll_announcement, once a second): the text, 300 characters at most, reaches every player as a BarSteak line (chat type 3), and the file is removed. This is deploy.sh's 30-second restart warning.
    - `--status-interval` prints STARBREAK_SERVER_STATUS lines as starbreak_server.gd does.
    - Both were checked with a client.
  - The live `barsteak.service` also passes options the standalone does not have yet:
    - `--owner-ips`, `--owner-accounts`, `--admins`, `--admin-accounts`, `--admin-ips`, `--semi-admins` and `--owner-passphrase`: the owner, admin and semi-admin rights. Deferred for the user's review.
    - `--max-per-ip`: StarBreakServer::admit. It exempts the owner's networks, so it goes with the rights.
  - **Deploying the standalone today would remove admin, owner and semi-admin powers and the owner's gear by IP.** The deploy waits for the rights port and its review, as well as for the maps still missing.
- **Milestone-18 (2026-11-22).** Run after R29-R33, IP21, MB 3b4ca956 + 99eebb87 and the drops, boss win and chat wiring:
  - both builds and the boot passed;
  - 19/19 scenes; transport 42/42, doors 20/20, room hosts 26/26, chest_per_player 0 failures;
  - boss_win 6/6, egy_minis 2/2, social_play 5/5, trip_facts 7/7; efc_run 5,599/5,599, efc_boss_flies 205/205;
  - the standalone: EFF room 482/482; hub 249/270, nothing missing; peers 81/81; emotes; the EFF travel; fc_run trips; run peers; eff_run frame by frame; chat identical; kills (eff_run 92/92 with 35 drops, fc_run 58/58 with 7 drops); saves both ways;
  - Linux proxy clean (192 standalone files, 17 changed sources).
  - Its one failure, the hub press, came from the gate in slot 7000000 leading to the Graveyard, which is not hosted yet. That is now handled (next entry).
- **Lane MA's rooms on the standalone; unhosted missions refused at the press (main session, 2026-11-22).**
  - Merged MA20-MA21 (MaRunRoom). The lane could not commit, so its series was committed on a branch from `782526f0` as `ma-series2`; all files are identical to its working copy. Also merged IP22 (dispensers, lodge, Derelict refunds, slope fix; not wired yet).
  - `MaRunRoom` is the third room kind. It hosts the Vanquished runs' mid and boss rooms, inside their run's instance, and Eschaton's city, forest, jungle and hulk missions. Shooting in evq_run@mid takes down its 5 targets. vq_run trips still pass.
  - A gate press to a mission no room kind hosts (the Graveyard runs) is refused with a chat line before the portal book opens anything. `hub_press_check.py` then tries the next gate.
- **Loot spots from kit reports; the Derelict's refunds (main session, 2026-11-22).** Wired in as lane IP described:
  - `remember_kit` runs at each state reply of a client with loot spots;
  - `watch_drops` runs every 100 ms for the clients in run rooms while `pickup_hold` is on, and again for the pressing client before its spot lookup;
  - a press's kit is `kit_before` (or the kit now when a press is held);
  - the counter is the session's character reports, and the frame is the main loop's tick.
  - `state_extras` also takes the tick as its frame now.
  - A press on the sealed Derelict portal gives its line and watches the Unknown key, and `derelict_refunds` runs every 100 ms.
  - Not wired: the Toaster dispensers (they appear through an admin's spawn: the rights side) and the lodge (it needs Eschaton's wings, off here).
  - Unchanged: the hub login stream with state replies (300 frames), hub press, trips, run peers, eff_run kills with drops.
- **The Home on the standalone (main session, 2026-11-22).** Merged lane R's R34 (`HomeRoom`, `167ec9b0`) and lane MB's round 6 (lab_hard; the fc_run drift traced to pickup physics; `041f7a98`).
  - Each owner's Home is a `HomeRoom` with its own publication clock.
  - The hub's Enter Home press (2000003) travels into it: art "home", the CreateWorld at the trip, CreatePlayer at its spawn.
  - `sync` (_sync_home) runs on each state reply while the owner is in. Presses go through the play loop on its record. The way out returns to the hub at Home's arrival spot (920, 2000).
  - `tools/home_trip_check.py` makes the same press on both servers. The Home CreateWorld matches Godot's for 455 of 456 rows; one creation station's class and position differ, and there are 4 extra rows. Lane R is looking at it.
  - Not yet: bay switches and creation stations' actions (switch_shell, create_shell), homing.
  - Unchanged: EFF room 482/482, hub press, trips, run peers.
- **Encounter lines, personal terrain and Godot-room victory chests (main session, 2026-11-22).** Lane MB's note shapes are now applied:
  - `say` sends everyone in the room an enemy chat line (chattype 2).
  - `pass_for` is retail_game.gd `_personal_pass`: the listed players' clients get the object's TERRAINTYPE (property 24) at 0, everyone else the room's own, and only changes go out. A per-room record keeps the overrides.
  - A Godot-driven or lane MA room's victory places its chest at `chest_feet`, else `fallen_feet`, else the first player's feet, then runs the win.
  - On the Patriarch, the boss falls (RETAIL_BOSS_DEFEATED), the trapdoor pass reaches the player and is restored, and the chest spot is the Patriarch's (256, 360).
  - Open: RunChests rolls no chest for the `sc_patriarch` mission, which has no mission chest rules in its data (lane IP). The win was reported twice (lane MB).
- **The Graveyard runs' mid rooms (main session, 2026-11-22).** Merged lane MA's MA22 (`0c70baf4`, committed from its series on a branch from `d9a2cb90` as `ma-series3`; files identical). MaRunRoom now hosts egy_run@mid and gy_run@mid inside their run's instance. On the standalone, shooting in egy_run@mid takes down 22 of its 24 damageable objects. The mid's fall and switch colours reach the run's shared state once lane W's RetailRun accessors are merged. The Graveyard's exploration and boss rooms are lanes W/MB/MA's G1-G6.
- **Home bays and creation stations (main session, 2026-11-22).**
  - A press's `switch_shell` runs `ShellStationNative::switch_bay` (retail_game.gd _switch_shell; the Ancient is refused with its line), then set_character with a CreatePlayer, then the Home's sync.
  - `create_shell` runs lane IP's `HubShops::create_shell` on the stock kit. The hub makes that kit at boot as `_stock_starter`/`_stock_kit` does (the starter, or `new_player` with `stock` on), with the charid from the clock.
  - Not yet exercised through a client's press. Unchanged: EFF room, the Home trip, the hub world.
- **Milestone 19, shields, homing, /quick, victory chests (main session, 2026-11-22).** Merged W series5 (G1-G6, shields: `19de257f`), R35-R37 (`0b89957b`), MB's latest (`de1d430c`), IP23-IP24 (`75c6ccf9`); carried main's snap59 squid revert (`fullrun_sc_boss.cpp`: the wander off, file identical to main's).
  - Milestone 19 (`builds/codex-port/milestone-19/`): library and standalone builds, boot 1/0, 19 scenes, transport 42/42, doors 20/20, room hosts 26/26, chest-per-player, boss_win 6/6, egy_minis 2/2, social_play 5/5, trip_facts 7/7, egy_mobs 6/6, egy_physics 6/6, shield_play 6/6, efc_run 5599/5599, efc boss flies 205/205; standalone: hub 251/270 (missing 0, extra 0), emotes, peers, EFF travel, fc_run trips 3/3, run peers, hub press 1/1, chat identical, saves cross ok, eff_run 92/92 killed (41 CreateLoot), fc_run 58/58, Linux proxies clean (207 + 14 files). The eff_run store check is identical (32,965 + 68,944 rows); its `-s` recorder now hits PlayerStats compile errors (no autoloads in script mode), so the check uses W's `--scene-recorder` (PASS, no errors). Open: egy_run 8/76 and gy_run 8/56 killed (lane W).
  - Kernel bosses' damage is not broken (lane W's entry): a stage minimum time with a 1 HP floor; 60 s kills the eff_run mid boss.
  - Shields: lane R's ShieldPlay on lane W's Graveyard shots. Each physics frame the room's players' shields (`shield_rel` from the state report with `shield_tables.json`, the feet, `get_player_shields`' constructs) take the room's `egy_shield_shots()` after its frame (INFERRED order); `taken_at_end` with the same frame counter. `tools/shield_check.py --goto` (a crouched Ironclad beside egy_run's mobs): 37 shots taken, 37 ended. `RETAIL_SHIELD <room> takes= ends=` lines. Kernel shots are not offered yet (no room accessor).
  - HOME ([H]): PlayRules' start_homing/cancel_homing/homing_due with the session's `portal_entry`/`arrived_ms` (a mission entered from outside it; its first state report). Tested: [H] 3 s after arrival goes Home at once (RETAIL_HOMING_INSTANT), at 13 s the 10 s countdown then Home (RETAIL_HOMING_DONE). Input and damage cancel it.
  - /quick (multiplayer): `quick_command`; run entrances read the player's own switch. /quick, /quick on, /quick off answer as Godot's.
  - A mission's or Godot fight room's chest uses lane IP's `victory_drop` (boss or midboss chest by the map, its recorded spot, the fallen 1000+ HP enemy's feet, the first player's feet); a mission no longer drops a midboss chest for its boss.
  - R37: a single-client server's Home has no shell stations: `home_trip_check.py` 456/456 identical (was 455/456, 4 extra).
  - `--parent-pid` (starbreak_host.gd): checked once a second; the server exits 1 s after its parent (STANDALONE_PARENT_GONE), for the web bridge's private servers.
  - `tools/all_maps_check.py` (lane IP's, every run room and mission: hosted, CreateWorld against Godot, shootable) taken over; first full run pending.
- **The Hive fights on the standalone; MB's barrels and MA23 merged (main session, 2026-11-22).** Merged lane MB's final branch (`73c8f27d`: the barrels, the arena's remaining work written down) and MA23 (`413b4ead`, committed from its series as `ma-series4`, files identical: maegy::Ship). Library build, boot 1/0, `ma_egy_ship_verify` PASS 3,396,636 checks / 0 problems, `sc_run_native_game_verify` 18/18 (with snap59's squid revert).
  - Codex's HiveRoom (`native/src/hive_fight.*`, `server/hive_room.*`, `data/hive_room.json`; held to Godot by Codex: hive 57,056/57,056 rows, hive_elite 172,614/172,614) copied from its worktree and hosted: its data loads with the run rooms', `hosts(hive|hive_elite, entry)` opens one per room, the stream dispatch, player rows and publication as GodotRunRoom's. Its victory note goes through `victory_drop`.
  - `run_kill_check.py --goto` on the standalone: hive and hive_elite enter and fight; in 75 s the Hive's boss goes and its chest is offered (CreateLoot 1).
- **The Graveyard rooms take kills; MA24 merged (main session, 2026-11-22).** Merged lane W's series6 (`e1207000`: Room's protected pieces, Space::set_layer; the fight's hurtboxes as the play loop's receivers, `egy_receivers()`, `set_kill_latency()`, the damage numbers' global randi()) and MA24 (`19b77427`, maegy::BossFight, applied as MA23->MA24 diffs over codex-port's shared files). Wired W's calls: `egy_receivers()` after each publication's store_receivers, "egy_drop" notes to the room's loot (`RunLoot::egy_drop`, a public wrapper of its pickup), the kill latency per player (rtt + input buffer + 75 ms).
  - Library and standalone builds, boot 1/0. `run_kill_check.py`: egy_run 76/76 gone (CreateLoot 14, was 8/76), gy_run 56/56 (CreateLoot 10, was 8/56), eff_run 92/92 (45).
  - `ma_egy_fight_verify`: FAIL at elite 60 Hz seed 4242 frame 1503 (a shot's x velocity on a moving ledge; drift from frame 1280, max 0.0022 px): MA's known open issue, lane W's physics for mobs on the Dropship's moving ledges. Only the Graveyard boss arena (not hosted yet) runs that fight; queued for Codex with the arena host (`CODEX_NEXT.md` in its worktree).
- **A player's death on the standalone; R38 and the web bridge merged (main session, 2026-11-22).** Merged lane R's R38 (`c175794e`, DeathPlay) and the web bridge session's branch (`e8278dcb`: `barsteak_web_bridge`, 40/40 side-by-side checks against the Godot bridge; its commit made by the main session, the session's own was refused). Both binaries build.
  - Wired DeathPlay as r38-death-hub-wiring.md lays out: a type 134 report (no payload) runs `RetailPlay::died` on the death book (locations, characters and stand-ins from the sessions; downed kept; the hub's own homing and portal Dictionaries, shared as Godot's); its actions: ShowCharScore (type 35), the Spark's save_character with its CreatePlayer, save_now, chat, downed, the party's trip to Eschaton. Every trip (a run room, Eschaton, a Home) runs `arrival` first. "/revive ..." on a single-client server goes to `revive_command` (a shared server's admins: with the rights, not yet). Item tiers for the score overlay from the login catalogue's ItemDescriptions.
  - `tools/death_check.py` (a fresh character dies in each hub, `--max-clients=4`): the score overlay, the Spark's CreatePlayer and both chat lines identical to Godot's. eff_run 92/92 killed, saves cross ok, chat identical.
- Round 2 (2026-11-22): five overnight sessions port the rest in lanes (retail core, missions A, missions B, items/player, rooms/world), each on its own branch from `b602f860`. Lane map: `LANES.md` in the sessions' shared notes.
- Next: the next unported server units (group 3 world rooms remains the largest part). The owner/admin/semi-admin rights logic remains deferred for review. A full build on Linux remains unverified.

## Decisions
- USER-STATED 2026-11-21: "Just skip all the bot stuff." Bot and AI code is out of the port's scope and stays GDScript, untouched (not deleted): `scripts/ai/*` (route planners, observations), `scripts/ironclad_companion.gd`, `tools/rl/*`, and `retail_game.gd`'s `_bot_*` helpers.

- Use the retail scene, its original-client web companion and its room-host mode as the migration entry points. Preserve other callers of shared Godot scripts.
- Use loopback only where the prescribed server and wire checks need sockets. Keep verification outputs under ignored `builds/codex-port/`.
- Keep the geometry reference path on `BARSTEAK_PUBLISH_NATIVE=0` and on older extensions that lack the method. The existing publication parity verifier compares the two paths from identical fresh geometry ID state.
- Scene encoding follows the same publication switch. Shared client art and the Godot atlas and draw command APIs stay at their existing boundary.
- Interaction history follows `BARSTEAK_GLUE_NATIVE`. The two implementations consume the same elapsed timestamps and target boxes and share the existing room record and input contract.
- Receiver capture follows `BARSTEAK_GLUE_NATIVE` and shares the existing C++ gate, co-op and predicted-HP ledgers. Diagnostic tracing keeps its existing callback.
- Score policy uses the shared authored GDScript tables as inputs. Native and fallback clients use the same balance data during the port.
- Follow the updated checking policy from the coordinator's checkpoint. Run boot plus one or two focused checks per module, with the full scene and main wire suites at milestones of about 5–10 modules and before Phase 2.


## Phase 2 groundwork (helper)

Claude helper session, 2026-11-21. All of it is new files in `native/standalone/`; nothing in `native/src` changed. Details are in [native/standalone/README.md](native/standalone/README.md); notes for Codex are in [HELPER_NOTES.md](HELPER_NOTES.md).

- **Standalone build.** `cd native/standalone && scons -j8` builds `barsteak_server`, `load_room` and `compat_selftest` on macOS. It is C++17, like the Godot build, because `fullrun_egy.cpp` uses `requires` as an identifier. Linux is syntax-checked only, with `tools/linux_check.sh --standalone`: 16 files, 0 errors.
- **Compat layer.** `compat/include` shadows godot-cpp's engine-bound headers, so module sources compile unchanged. godot-cpp's pure math sources are reused. 84 of 119 `native/src/*.cpp` pass syntax-only against it. Four modules are linked: `fullrun_py`, `fullrun_pb`, `fullrun_py_random` and `starbreak_protocol`. `compat_selftest` matches headless Godot 4.7.1 on 61/61 probe lines. The layer reproduces Godot's inexact strtod, Grisu2 full-precision floats, `str`/`String.num` rules, `to_int` quirks and Dictionary key identity.
- **TCP server skeleton.** It uses a kqueue/epoll reactor and a 60 Hz fixed-tick loop. The handshake (Hello, Connect, RC4, Joined and catalogue) uses the existing protocol code. `tools/handshake_check.py --standalone --godot` passes for 3 clients with the existing Python wire client code. Hello and Joined are byte-identical to the Godot server's, and so is the bundled catalogue. The Godot hub also has 2 characters and 60 items added by GDScript, plus 56 items it replaces in place; that content isn't ported.
- **Data loading.** `WorldData` (gzip plus a direct UTF-8 JSON parser) is identical to Godot on 266/266 `data/world/*/*.json.gz`, by sha256 of `JSON.stringify` in default and full precision.
- **Measurements** (macOS arm64; one room's map pack read, parsed and kept):

| Room | Godot load / max RSS | Standalone load / max RSS |
|---|---|---|
| `sc_boss` | 278 ms / 514 MB | 148 ms / 225 MB |
| `etl_run` | 109 ms / 216 MB | 54 ms / 78 MB |
| `efb_run` | 53 ms / 152 MB | 24 ms / 32 MB |

  - All 266 files: 2.34 s in Godot vs 0.57 s standalone.
  - Boot to READY: standalone 0.01–0.02 s at 37 MB, or 153 ms at 259 MB with `sc_boss` loaded. The Godot hub takes 2.83–2.95 s at 414–421 MB. Those boot numbers are not like-for-like: the Godot hub also runs the whole GDScript game and Eschaton.
  - A parsed map pack is about 15× its JSON size (`sc_boss`: 14.7 MB of JSON becomes ~225 MB). Flat room structs are the main Phase 2 memory target.
- **Random numbers and drop rolls (later, 2026-11-21).** Claude helper. The compat layer now has Godot's `RandomNumberGenerator` and the global `randi`/`randf`/`randi_range`/`randf_range`/`randfn`/`seed`/`randomize` (`compat/include/bs_compat/random.hpp`): PCG32 with Godot's seeding, float/double construction, bounded ints, Box-Muller and `rand_weighted`. `data/rng_selftest` and `tools/godot_rng_probe.gd` print 13,489 values over 7 seeds, and the two outputs are identical. MEASURED: Godot's global `randf` is one 32-bit draw over `RANDOM_MAX` in float, not `RandomPCG::randf`.
  - `kill_drops.cpp` (drop rolls), `extra_shells.cpp` and `retail_item_codec.cpp` are now linked standalone. `retail_item_codec.cpp`'s three `StarBreakServer`-bound functions are behind `#ifndef BARSTEAK_STANDALONE`; the Godot build is unchanged (boot clean, `mission_drops_verify` 289/289). The compat `Object::call` logs an error and returns null, since there are no script objects standalone.
  - `game/tools/kill_drops_record.tscn` records 6,000 seeded Godot calls (`roll_mission`, `roll_gear_modifiers`, `shuffle_specs`, `roll_chest_keys`); `build/<platform>/kill_drops_replay` replays them standalone, and all 6,000 results and RNG states after them are identical.
  - `tools/linux_check.sh --standalone` now defines `BARSTEAK_STANDALONE`, as the build does; 36 files, clean.

  Logs are in `builds/codex-port/claude-m28/`.
- **Next.**
  - Compat gaps: `Marshalls`, Callable dispatch (`KillDrops.roll_chest_contents` takes GDScript factories).
  - Gameplay after the handshake.
  - Full host CLI and room hosts or threads.
  - A real Linux build.

## retail_game port (helper A)

Claude helper A, 2026-11-21, on branch `claude/port-retail-game-151d6e` (worktree `.claude/worktrees/port-retail-game-151d6e`). It ports `game/server/retail_game.gd`'s remaining server logic, numbered A1, A2, … The built library is not committed on this branch (four helper branches would conflict on it): rebuild after merging. Logs are in the worktree's `builds/helper-a/<module>/`. `native/src/script_values.h` holds the GDScript conversion rules these modules share (MEASURED, Godot 4.7.1: `bool(x)` takes only bool, int and float).

- **Typed-command rules (module A1).** The new engine-free `CommandRules` (`native/src/command_rules.cpp`) decides what a typed line means and answers, once `RetailSocial.command_denied` has let it through (the rights stay in GDScript):
  - `/map <map> [room]`: `map_destination` and `map_room` (`_map_destination`: short names, hubs, `boss`/`start`, the Cathedral's mids, a numbered room found by its suffix among the run's roles). The script still asks `WorldRunState.run_roles`.
  - `/scboss`: `scboss` (the fight's state line, the argument rules, what may be skipped). The script calls the kernel.
  - `/tp`, `/tphere`, `/bring`, `/tpall`, `/invis`: `teleport_words`, `teleport_plan` (refusals, who moves to whom, through a room host or here, each line) and `invisible_command`.
  - `/quick`, `/quickserv`, `/roomlock`: their words, lines and whether anything changes.
  - `/kill`: its answer (`kill_line`) and the repeat rule of `_repeat_kills` (`kill_repeat`: boss fell, the admin left, the 10-minute limit, else strike).
  - `/players`, `/who`: `players_lines`.

  The script keeps the lookups, sends, moves and logs; its bodies stay as `_map_destination_script`, `_scboss_script`, `_teleport_command_script`, `_invisible_script`, `_quick_script`, `_quickserv_script`, `_roomlock_script`, `_kill_line_script`, `_kill_repeat_script` and `_players_lines_script` behind `BARSTEAK_GLUE_NATIVE=0`. One difference, in an error case only: a malformed room record in `_repeat_kills` (a `kill_by` that is not a number) used to stop the whole pass; now that room is skipped and the others are still checked. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/command_rules_native_verify.tscn` passed 13/13. Its 5,000 seeded cases per rule (malformed values included) are identical by `var_to_str`, and the 1,348 native nulls are exactly the script's errors. Twin stand-in games (`retail_game.gd` on stub server, social and rooms; one native, one script) agree over 150 sequences of 60 commands: answers, chat lines, moves, kernel skips, announcements and state.
  - Wire checks: teleport 53/53, `/tpall` and `/invis` 40/40, `/map` roles 12/12, `/roomlock` 38/38, none with script errors.
  - The Linux proxy is clean. It has no engine dependency, so it can join the standalone build.

  Logs are in `builds/helper-a/a1/`.
- **Chest loot bookkeeping (module A2).** The new engine-free `ChestLoot` (`native/src/chest_loot.cpp`; it calls `UcExchange::uc_item_type`):
  - `who`: a chest ledger's key for a player (its account, else its client);
  - `playing_here`: the clients playing in the chest's room now (phase 3, in its world), less those a caller leaves out. `_offer_chest`, `_throw_chest_keys` and `_throw_chest_uc` shared this filter three times over;
  - `throw_spot`: where a chest's n-th piece lands (`MissionChest._throw`'s spread), for `_open_chest_for`, the keys and the UC;
  - `uc_items` (`_chest_uc_items`): a client chest's UC for one player, once per account;
  - `uc_throws` (`_throw_chest_uc`): the server's own chest, its UC thrown to each player there, once per account, as an effects list.

  The script keeps the chest's metadata, the roll, the sends and the log; its bodies stay as `_chest_who_script`, `_chest_players_script`, `_chest_spot_script`, `_chest_uc_items_script` and `_chest_uc_throws_script`. One difference, in an error case only: a UC amount that is not a number used to stop `_throw_chest_uc` after the pieces already thrown; now nothing is thrown. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/chest_loot_native_verify.tscn` passed 8/8: 5,000 seeded cases per rule are identical, ledgers included; the 1,143 native nulls are exactly the script's errors and change nothing. Twin stand-in games with a chest each agree over 300 sequences (908 loot sends, the same spots and ledgers).
  - Wire checks: the per-player chest (`own_chest_wire_check.py`) passed. `chest_uc_wire_check.py` fails 9 assertions and `key_reward_wire_check.py`'s solo part 2, each with the same assertions on the script path (`BARSTEAK_GLUE_NATIVE=0`): both fixtures expect the server's own boss chest, and boss chests have been client chests since 2026-11-12 (`MissionChests.CONTENTS_ENABLED`). That is not a port difference.
  - The Linux proxy is clean; it links with `uc_exchange.cpp`, which the standalone build already has.

  Logs are in `builds/helper-a/a2/`.
- **EUB telepad presentation (module A3).** The new engine-free `TelepadFx` (`native/src/telepad_fx.cpp`) runs `_telepad_presentation` and `_end_telepad_fx`, which every publication of an Underground Base room goes through:
  - `present`: which anchors pair up (an anchor's teleport reaction, its pad the next object), who stands on which, a use (a player's position jumping from an anchor to its partner by more than 80 px), both pads lit for 280 ms, and each use's two `dumb.teleportfx` creates with the times they end;
  - `fx_due`: the flashes to destroy in a room now, and the list kept.

  It reads and checks a whole publication before it changes the record or the rows, so a deferral leaves nothing half-done. The script keeps the map test, the players' positions, the clock, the sends and the log; its bodies stay as `_telepad_present_script` and `_telepad_fx_due_script`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/telepad_fx_native_verify.tscn` passed 6/6: 400 rooms of telepad pairs played for 40 frames each on twin records are identical frame by frame (4,716 uses, 20,628 lit pads published); 6,000 publications with one malformed value each are identical, and the 4,430 native nulls are exactly the script's errors and change nothing; 6,000 flash lists are identical (1,185 nulls).
  - The EUB telepad wire check passed 29/29.
  - The Linux proxy is clean; no engine dependency.

  Logs are in `builds/helper-a/a3/` and `builds/helper-a/a345/`.
- **Shell death and revival (module A4).** The new engine-free `ShellFate` (`native/src/shell_fate.cpp`) changes a character's record when its shell falls or comes back; the script then saves it and tells the player:
  - `spark_pos`, `become_spark` (`_become_spark`), `max_health` (`_max_health`), `restore_shell` (`_restore_shell`);
  - `shell_lost` (`_shell_lost`'s record: the shell kept as lost, the Spark where it fell; the death XP that follows was already native, module 27);
  - `revive_lost` (`_revive_lost`), `retire_shell_aside` (`_retire_shell_aside`: a Toaster's set-aside shell back as the active one or into a free bay);
  - `put_account_score`, `account_score_stale` (`_put_account_score`, `_sync_account_score`'s test) and `level_check` (`_sync_level`: the account's XP sent again while the client's level is wrong, at most 3 times a value).

  The bodies stay as `_spark_pos_script`, `_become_spark_script`, `_max_health_script`, `_restore_shell_script`, `_shell_lost_script`, `_revive_lost_script`, `_retire_shell_aside_script`, `_put_account_score_script`, `_account_score_stale_script` and `_level_check_script`. MEASURED on the way: a script error inside `_max_health` does not stop `_restore_shell` (it gets 0 and carries on), so the port defers the whole of `_restore_shell` there. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/shell_fate_native_verify.tscn` passed 13/13: 5,000 seeded characters per rule (malformed records included) are identical, the character after each included; every native null is a script error and changes nothing. Twin stand-in games agree over 200 sequences of falls, returns, losses, revives and set-aside shells (3,424 characters saved).
  - Wire checks: mission score 66/66 (death XP, `/revive`, the level repair), shell switch 28/28, `/rapid` 67/67 with `BARSTEAK_ESCHATON_FIXED_PORTALS=1` (falls, Sparks, the party falling, the round starting again).
  - The Linux proxy is clean; no engine dependency.

  Logs are in `builds/helper-a/a4/`, `a345/` and `a678/`.
- **Mission instances and portals (module A5).** The new engine-free `PortalBook` (`native/src/portal_book.cpp`; it calls `PortalRules`) keeps the books of `portals`, of rooms left empty, of keys and of run seeds:
  - `portal_holds` (`_portal_holds`) and `empty_rooms` (`_close_empty_rooms`: which rooms close now, `empty_since` kept per room; it checks every room before it changes one);
  - `portal_expired`, `portal_open` and `portal_enter` (`_instance_for`'s rules: a portal past its timer or full, a new portal's record, one more player through it with the crowd timer);
  - `instance_portals`, `mark_wiped`, `clear_wiped` (`_close_instance_portals`, `_close_room`, `_mark_wipe`, `_travel`);
  - `held_keys`, `spend_key` (`_held_keys`, `_spend_key`), `left_mission` (`_left_mission`'s record), `set_instance_seed`, `new_run_seed`.

  The script keeps the rooms, the key payment's sends, the gates (`GateRotation`), the faction lock and the log; its bodies stay as `_portal_holds_script`, `_close_empty_rooms_script`, `_portal_expired_script`, `_portal_open_script`, `_portal_enter_script`, `_instance_portals_script`, `_wiped_script`, `_held_keys_script`, `_spend_key_script`, `_left_mission_script`, `_set_instance_seed_script` and `_new_run_seed_script`. Differences, in error cases only (a malformed portal record, which this code alone writes): `_instance_for` used to stop at the first unreadable field; now the expiry test answers "still open" and the entry returns instance 0 as before. `_close_empty_rooms` reads the clock once for its portals instead of once per room. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/portal_book_native_verify.tscn` passed 18/18: 5,000 seeded cases per rule are identical, records included, and every native null is a script error that changes nothing; `_portal_holds_script` and `_close_empty_rooms_script` on a stand-in game match the native rules on a copy of its state (291 holds, 3,508 rooms closed); twin stand-in games through the glue agree over 200 sequences of portals opened, entered, filled, wiped and closed, keys spent and seeds set.
  - Wire checks: gate rotation 38/38, run seeds 19/19 (hub), quick portals 44/44, the key race 28/28 and rejoin 21/21 (both with `BARSTEAK_ESCHATON_FIXED_PORTALS=1`: they press Eschaton's own portals, which the default gate rotation does not show).
  - The Linux proxy is clean; it links with `portal_rules.cpp`.

  Logs are in `builds/helper-a/a5/`, `a345/` and `a678/`.
- **Rejoin bookkeeping (module A6).** The new engine-free `RejoinBook` (`native/src/rejoin_book.cpp`) runs the tables behind "a player whose game closed goes back into its room" and the crash-loop guard:
  - `pending_keeps` and `where` (`_rejoins`: a login waiting for its account's report, then refused once after a loop, or the room its account was in, another live connection of the account included);
  - `gone` (the disconnect paths in the publication tick and `_remote_gone`: the room remembered, or, dropped within 15 s of its rejoin trip into that room, refused next time).

  The script keeps the account lookup, the room-host and `GroupArrival.rejoin` trips, the chat and the log; its bodies stay as `_rejoin_keeps_script`, `_rejoin_where_script` and `_rejoin_gone_script`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/rejoin_book_native_verify.tscn` passed 6/6: 6,000 seeded tables per rule are identical, the tables after each included; the 1,979 native nulls are exactly the script's errors and change nothing. Twin tables agree over 300 sequences of logins, reports, trips and drops (3,040 trips back, 340 loops caught, 245 refusals).
  - Wire checks: rejoin room 21/21 (with `BARSTEAK_ESCHATON_FIXED_PORTALS=1`). `reconnect_spawn_wire_check.py` fails one assertion ("back in the Hive at its own spawn") identically on a tree with HEAD's scripts (`builds/helper-a/base`): the Hive closes a second after its last player leaves, so `RETAIL_REJOIN ... hive#1 closed: Eschaton`. That fixture predates the rule; it is not a port difference.
  - The Linux proxy is clean; no engine dependency.

  Logs are in `builds/helper-a/a6/` and `a678/`.
- **retail_commands.gd's own rules (module A7).** The new engine-free `RetailCommandRules` (`native/src/retail_command_rules.cpp`): `/heal` and `/hurt` (amounts and answers), `/set mk` on a Toaster (`mark_answer`), `/give key unbound` (`unbound_line`), `/spawn chest` with Toaster gear (`chest_line`), `_shell_changed`, where spawned loot is made (`loot_props`) and `/netinfo`; `/players` goes through `CommandRules.players_lines`. The shared command model (`AdminCommands`) and `not_in_real_game` (it reads `ItemData` resources) stay in GDScript. The bodies stay as `_heal_script`, `_hurt_script`, `_mark_answer_script`, `_unbound_line_script`, `_chest_line_script`, `_shell_changed_script`, `_loot_props_script`, `_netinfo_script` and `_players_script`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/retail_command_rules_native_verify.tscn` passed 10/10: 6,000 seeded cases per rule are identical, and every native null is a case where the script logged an error.
  - Wire checks: extra shells 107/107 (`/set mk`, `/give`, `/toaster items`), the unbound key counter 13/13, Toaster spawn rules 10/10, `/roomlock` 38/38 (`/heal`, `/hurt`).
  - The Linux proxy is clean; no engine dependency.

  Logs are in `builds/helper-a/a7/` and `a678/`.
- **Faction-locked portal looks (module A8).** The new `FactionLooks` (`native/src/faction_looks.cpp`; it calls `FactionPortal`) runs `_faction_portal_looks`, which every Eschaton publication goes through once a portal is opened with a faction key:
  - `plan`: the locked portals whose art row is a gate's, their rows hidden (and drawn again once unlocked), an art id for each, and whether the per-client pass is due (every 250 ms, or when the set changed);
  - `viewer`: one client's creates and destroys (open to its faction, shut to everyone else, redone for a new arrival);
  - `forget`: the clients gone from the room.

  It checks a whole publication before it changes the record or the rows. The script keeps the portal's row lookup (Godot nodes), who plays in the room, each client's module info, the sends and the log; its bodies stay as `_faction_plan_script` and `_faction_viewer_script`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/faction_looks_native_verify.tscn` passed 6/6: 300 rooms played for 40 publications each on twin records are identical (11,165 creates, 6,625 destroys, 7,260 throttled passes); 6,000 publications and client ledgers with one malformed value each are identical, and the 3,930 native nulls are exactly the script's errors and change nothing. MEASURED on the way: a text indexes as its characters (`"mark"[0]` is `"m"`), so a ledger entry that is a text is no script error.
  - The faction-portal wire check passed 43/43 (with `BARSTEAK_ESCHATON_FIXED_PORTALS=1`).
  - The Linux proxy is clean; it links with `faction_portal.cpp`.

  Logs are in `builds/helper-a/a8/` and `a678/`.
- **Helper A milestone (modules A1-A8).** Run on the final tree state (a copy of `game/` with every patch applied, `builds/helper-a/next`, checked identical to the working tree's scripts, verifiers and library):
  - All 19 required scenes passed with zero script or parse errors: the 16 `*_run_game_verify` scenes 22-161 checks each, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289.
  - Independent TCP transport 42/42, the door-trigger scenarios 20/20, the room-host wire check 27/27 (0 failed, no script errors in any process).
  - All eight helper A verifiers pass together on the final library, and `spots_beside`, `score_bookkeeping` and `loot_press` still pass.
  - The ten-second boot of the working tree is clean. The Linux proxy is clean for the eight new sources and `register_types.cpp`; all eight also pass the standalone compat syntax check (`linux_check.sh --standalone`), so they can join `PORTED_MODULES` (with `uc_exchange`, `portal_rules` and `faction_portal`, which three of them call).

  Logs are in `builds/helper-a/milestone/`.
- **Left in GDScript, and why.**
  - Bot code (`_bot_*`), owner/admin/semi-admin rights (`social.command_denied`), `web_bridge.gd` / `web_accounts.gd`: out of scope by decision.
  - `_travel`, `ensure_room`, `_objects`, `_capture_node`, `_publish_room`, `_resolve_press`'s dispatch, `_client_law` (it compares law references with `is_same`), `_offer_chest`'s item building, `_chest_key_items`: they build and walk Godot nodes, resources and BPB art; their rules are already native where they have any (`ServerGlue`, `PublishRows`, `KillDrops`, `GroupArrival`).
  - `_hold_press` / `_settle_held_presses` (the pickup wait): a candidate; its pieces (`LootPress`) are native, the loop around them is not.
  - `_setup_gates`, `_live_gates`, `_free_gate_slot_portals`, `_show_open_portals`, `_personal_pass`, `_walk_in_exits`, the homing countdown (`_start_homing`, `_finish_homing`), `_player_died`'s decision, the room-host link events (`_link_event`, `_host_link_event`, `_relay_travel`): candidates not reached.
  - `retail_commands.gd` `run`: it drives the shared GDScript command model (`AdminCommands`), which is not in this lane.
## World scripts port (helper B)

Claude helper B, 2026-11-21, on branch `claude/port-world-scripts-2fa67e`. Lane: `game/scripts/world/*.gd`, `game/scripts/missions/full_run*.gd`, new `native/src` files (registered through `native/src/world_port_types.h`: one include and one line in `register_types.cpp`), verifiers in `game/tools/`. Logs are in this worktree's `builds/b<N>/` (untracked).

Shared by these modules: `native/src/gds_rules.h` holds GDScript's own rules for the values a port reads (which types `String()`, `int()`, `bool()`, `== "text"`, `.get()`, `for ... in` and `d.key` accept), MEASURED on Godot 4.7.1 with a per-call error `Logger`. A native function answers null where the script would stop on a type error, before it changes anything, and the script then answers.

- **B1 `RunRoute`** (`native/src/run_route.cpp`): the parts of `world_run_state.gd` that `RunRules` does not hold.
  - Ported and in use: `map_command` (the answer for a run's roles), `run_roles`' look-ups (an open run of the same map and seed, then the remembered roles) and the remembering, `midboss_exit_door`, `replaced_doors`, `unlock`, `mark_defeated`, `activate`, `boss_open`, `status`. The kernel's or the data's role list (`_generate_roles`) stays in GDScript.
  - Ported and held to the script, but not rerouted: the one-line address helpers (`base_map`, `map_role`, `map_entry`, `is_run`, `is_sc_run`, `boss_destination`, `address`) and `link_target`. The script's one-liners are called everywhere and cost less than a native call.
  - `midboss_exit_door` reads the whole recipe before it changes any of it, so a recipe the script would stop on is left whole for the script.
  - Found while checking: `progress.completed = true` adds a `StringName` key when the key is missing; the native code does the same.
  - Checks: `run_route_native_verify` 16/16 (20,000 seeded cases a group; every native null is a script error, 12,000+ deferrals exercised); boot; `sc_run_game_verify` 22/22, `eff_run_game_verify` 22/22, `egy_run_game_verify` 49/49; `run_rules_native_verify` 5/5; `linux_check.sh` clean.
- **B2 `RunRoom`** (`native/src/run_room.cpp`): `full_run.gd`'s room setup, engine-free.
  - Ported and in use: the Cathedral's route fixtures (`configure`), `dynamic_ids` (the nested encounter's ids are asked through a Callable, where the script asks), `exit_id`, the walk-in door ids (`begin`), the Graveyard's local-enemy split (`objects`), `_static_id`, the doors a returning player re-arms (`player_arrived`), a Cathedral room's server step phase (`begin`) and `live_announcement`.
  - `live_announcement` no longer builds a `RegEx` per notice. Text outside ASCII is left to the script's `RegEx`.
  - Where the inline script stopped its caller on a type error (`begin`, `objects`), the reference returns false/null and the caller returns as before.
  - Checks: `run_room_native_verify` 10/10 (20,000 seeded cases a group, 40,000+ deferrals exercised, recipes never changed); boot; `sc_run_game_verify` 22/22, `est_run_game_verify` 22/22, `egy_run_game_verify` 49/49, `gy_run_game_verify` 55/55, `fc_run_game_verify` 161/161; `linux_check.sh` clean.
- **B3 `RunHandlers`** (`native/src/run_handlers.cpp`): `full_run.gd`'s handlers as small plans the script carries out.
  - Ported and in use: `on_damage`'s and `on_native_destroy`'s kernel rows (`damage_event`, `destroy_event`), a kill's drop (`kill_plan`: nothing, the boss fell, or a regular drop with its feet, vid and roll count), `on_interact` (`interact_plan`: travel the link, leave the won run, a Graveyard switch thrown, or an interaction for the kernel), `_travel`'s choice of trip (`travel_plan`), `room_victory`.
  - The sends, trips, rolls and spawns stay in GDScript. `_drop_for` now runs from the plan on both paths (`_kill_plan_script` is the script's).
  - Checks: `run_handlers_native_verify` 6/6. It runs the handlers on a real `FullRun`, `WorldRunState` and `WorldHost` with recorded outward calls, once by the script and once through the native plan, and compares the call logs and end states (12,000 cases a group, 5,000+ deferrals). Boot; `eub`/`egy`/`evq`/`efb`/`fc`/`sc` run game verifies; `map_role_wire_check` PASS; `door_trigger_wire_check` 0 failures; `linux_check.sh` clean.
- **B4 `RunReply`** (`native/src/run_reply.cpp`): `full_run.gd` `_poll`'s bookkeeping for one kernel reply, after its events and commands are dispatched.
  - Ported and in use: the room's flags, the Cathedral's progress (with the room hosts' sync sink called where the script calls it), the roles the kernel marks defeated, the boss parts refusing hits (server-only meta on the objects), the Cathedral boss's stage log line, the room's phase and the Underground Base bosses' early win (`_reply_done`); the telepad anchors' use mark after a snapshot (`_mark_telepads`).
  - It reads the whole reply before it changes anything, so a reply the script would stop on is left to the script with nothing changed. `_refresh_links` and the victory call stay in GDScript.
  - Checks: `run_reply_native_verify` 3/3 (a real `FullRun`, `WorldRunState` and `WorldHost` with `WorldObject`s; 12,000 replies and 12,000 telepad rooms, script against native, 4,000+ deferrals); boot; `sc_run_game_verify` 22/22, `sc_run_native_game_verify` 18/18, `eub`/`etl`/`egy` run game verifies; `eub_telepad_wire_check` PASS; `linux_check.sh` clean.
  - Known difference, not from this port: `kernel_events_wire_check` fails at the baseline `ab42202c` too (4 of 6 baseline runs, 6 of 6 here, the same two failures each time: an `ice.msswing` birth sound later than 60 ms, and positions sent to `ice.mcharger` while it flies its own law). It fails whenever the test client meets an `ice.mcharger`; both are in the publication code (`retail_game.gd`), outside this lane. Logs: `builds/b4/flaky.log` in this worktree.
- **B5 `WorldRules`** (`native/src/world_rules.cpp`): small rules of six world scripts, engine-free. The scripts' own tables (`MissionChest.BOSS_SPOTS`, `WorldMissions.MISSIONS`, `MissionDrops.ROLL_TABLES`) are passed in.
  - Ported and in use: `WorldHost.without_prompt`, `sound_path`, `holds_point`'s test and the victory chest's rules (a midboss map, the fallen boss's feet); `MissionChest.recorded_spot`; `MissionChests.is_elite` and `loot_tier`; `WorldMissions.midboss` and `final_boss`; the run cache's `internal_trip` and the arrival marker's props (`set_arrival`); `GeneratedRun.key`.
  - `without_prompt` returns the same dictionary when it carries no prompt, as the script does (the verifier checks identity).
  - Checks: `world_rules_native_verify` 6/6 (20,000 seeded cases a group, every real map id among them); `own_chest_wire_check` PASS; `linux_check.sh` clean; and the milestone below.
- **Milestone after B1-B5** (logs: `builds/milestone/`): all 19 scenes pass with 0 script errors (16 `*_run_game_verify`, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289); boot; the five B verifiers plus `run_rules` 5/5, `run_rewards` 4/4, `run_kill_drops` 3/3; `own_chest`, `map_role` and `door_trigger` wire checks pass; `linux_check.sh` clean over the six changed files.
- **B6 `MissionEvents`** (`native/src/mission_events.cpp`): `MissionAdapter.apply`, the dispatcher that turns one controller event into `WorldHost` calls (props, anim, sound, shake, move, create from the adapter's dynamic template, remove, retire_small, victory). The nested encounters of the live runs still play through it (the Fungus Cave boss, the Vanquished's Overseers, the Graveyard mid), as do the standalone missions.
  - A map's own `apply_extra` and `template` stay in GDScript; `template` is called through a Callable where the script calls it. Each event is read before anything is called or changed. `slice_count` and `reason_code` are ported and held to the script but not rerouted (one line each, called every step).
  - Checks: `mission_events_native_verify` 3/3 (30,000 events on a real `MissionAdapter` and a recording `WorldHost`, script against native, 5,090 deferrals); boot; `fc`/`evq`/`vq`/`egy`/`gy`/`sc` run game verifies; `home_wing_wire_check` PASS; `linux_check.sh` clean.
  - Known difference, not from this port: `evq_run_wire_check` fails with the same 8 failures at the baseline `ab42202c`. Eschaton's Elite Vanquished portal is not in the current gate rotation, and the other seven follow from that.
## Host, room and shop scripts port (helper C)

Claude helper C, branch `claude/port-host-room-scripts-05e96b`. It covers `game/server/room_hosts.gd`, `retail_scene.gd`, `retail_shop.gd`, `eschaton_wings.gd`, `retail_room.gd`, `retail_catalogue.gd`, `retail_player.gd`, and the server-side parts of `game/scripts/room.gd` and `eschaton_map.gd`. Modules are numbered C1, C2, …. Logs are in `builds/helper-c/<module>/` of this worktree. The library in `game/bin` is not committed on this branch: build it after the merge.

- **Room-host placement (C1).** The new engine-free `RoomHostPlace` runs `room_hosts.gd`'s `place`, `set_parts`, `link_of_role`, `placed`, `instance_closed` and `link_lost` on the script's own `hosts` and `splits`:
  - which host takes an instance: a Cathedral a free host of its own and free hosts for its parts, any other a free host while a second stays free, else the least busy host without a Cathedral;
  - a split instance's parts and the host of each role;
  - an instance closing (a free host above 1400 MB is recycled) and a lost link.

  The script passes each host's link status and the clock in (`_link_states`, `_now`), and prints the lines and ends the processes the native code returns (`_perform`, `_kill`). Where the script would log an error the native code answers null with `hosts` and `splits` put back as they were, and the script body runs. The bodies stay as `_*_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The new `game/tools/room_host_place_native_verify.tscn` passed 11/11: 500 seeded worlds and 20,000 calls give the same answers, printed lines, ended processes, and `hosts` and `splits` by `var_to_str`. The 582 native nulls are exactly the calls where the script logged an error, and each left its world untouched.
  - MEASURED while writing it (Godot 4.7.1): `dictionary.key = value` adds a missing key as a StringName (`&"key"` in `var_to_str`); `array[-1]` is the last element; an error inside a `filter`/`any`/`map` lambda does not stop the caller. The native code follows all three.
  - The room-host wire check passed 27/27 (0 failed), and the split-doors wire check passed 37/37 for `sc_run` with 3 room hosts (`ROOM_HOST_SPLIT instance 1 sc_run hosts [0, 1]`, `ROOM_HOST_PARTS instance 1 [0, 1] rooms [1, 29]`).
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **Eschaton's wings (C2).** The new engine-free `EschatonWings` runs `eschaton_wings.gd`'s record work, with the script's authored tables passed in (`_rules`):
  - `extend`: the bounds objects reach out 336 px each side, each end's buildings and props move with them, and a copy of each tall tower and a walkway are added;
  - `gate_slots`: the live gate slots that stand on a shelf of a copied tower, moved with it, less the Derelict's.

  It keeps the script's arithmetic (`int(mp) / 512.0` in doubles into a real_t `Rect2`, sums in doubles, `roundi(px * 512)` back). It checks every box the script would convert before it changes anything, so a deferral leaves the record as it was. A missing bounds object (the script's own `push_error`) defers too. The bodies stay as `_extend_script` / `_gate_slots_script`. The wings are off unless `BARSTEAK_ESCHATON_WINGS=1`. Results:
  - The new `game/tools/eschaton_wings_native_verify.tscn` passed 6/6. The real record widens identically (236 rows to 270, edges -336 and 2848), with 25 wing gate slots from 36 live slots. Over 3,000 seeded variations of the record, both functions are identical by `var_to_str`: 1,850 records widened, 49,132 slots found, and the 1,150 and 665 native nulls are exactly the script's errors.
  - The wings wire check (`BARSTEAK_ESCHATON_WINGS=1`) gives the same result on the native and the script path (`BARSTEAK_GLUE_NATIVE=0`): 19 checks pass and the same 3 fail on both, so they are not port differences. The widened bounds, both towers' 34 objects, the walkways, gates on both towers and a press on a gate of each wing pass. The three failures:
    - object 102 (the hoverbot) moved exactly 336 px, but another of its properties differs between the two servers;
    - the check expects 25 more rotating slots, and both paths give 26 (35 to 61);
    - the trip through Eschaton's own Elite Frozen Blight portal finds no such portal on either server.
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **Room arrival and spawn rules (C3).** The new engine-free `RoomRules` runs the server-side rules of `game/scripts/room.gd`:
  - `_arrival_point`: where a player arrives in a room from another map (a boss room's entrance, the Hive's wall platform, the mission's portal in Eschaton, the pod's surface);
  - the spawn choice of `_point_player_spawn` (now `_own_spawn`);
  - `world_portal_at`, `surface_y_at`, `hive_wall_platform`, and `_room_interior_rects`' arithmetic after its art lookups.

  The script passes its authored constants once (`_rule_tables`: the entrances, portal feet, Eschaton's ledges and solids, `EschatonMap.RECTS_BY_ID`) and what only the scene knows per call (`_portal_facts`, `_arrival_facts`: the `WorldMissions` and `WorldRunState` answers, the world room's spawn, the room's rect lists). Sums stay in doubles from real_t components. The bodies stay as `_*_script`. Left in the script: node construction (`_spawn_interactables`, the portals), `map_bounds` and the map-overlay lists (`_placeholder_rects`, `map_wall_rects`, `travel_cells`), which only the game client's map overlay reads. `game/scripts/eschaton_map.gd` has no functions, only tables, so nothing of it was ported. Results:
  - The new `game/tools/room_rules_native_verify.tscn` passed 11/11: 6,000 seeded cases for each of the six functions (36,000 calls) are identical by `var_to_str`, with 1,334 distinct arrival places. The 2,443 native nulls are exactly the calls where the script logged an error. All 39 missions' portal feet and ways back, the Hive's platform and Eschaton's own spawn match on the real tables.
  - The Home wing wire check passed 48/48 (the arrival, the Home art rows and the terrain). The wings wire check's trips are the same as before this module: a login arrives at (1208.5, 1965.0) and the way back from Home at (912.5, 1965.0).
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **Room-host pool lifecycle and setup (C4).** `RoomHostPlace` gains the rest of `room_hosts.gd`'s decisions:
  - `tick` (`_process`): a host whose process ended is cleared and started again after 2 s; a starting host's link is opened, and tried again each second while refused; a lost link of a host with no instances is dropped for another try;
  - `config` (`setup`): the missions placed (`BARSTEAK_ROOM_HOST_MAPS`), the hosts' first port (`BARSTEAK_ROOM_HOST_PORT`, else the hub's port + 1000, else from the process id) and the options handed on to each host;
  - `split_parts_of` (`BARSTEAK_ROOM_SPLIT`).

  The script still asks the OS which processes run (`_running`), starts them (`_start`) and opens the links (`server.link_open`), in the order the native code returns. The bodies stay as `_tick_script`, `_config_script` and `_split_parts_script`. Left in the script: `_start`'s command line and process start (the lookups followed in C6). Results:
  - The macOS universal build and ten-second boot passed, on the native path and with `BARSTEAK_GLUE_NATIVE=0` (two hosts started and reported ready).
  - The new `game/tools/room_host_tick_native_verify.tscn` passed 5/5. Over 300 seeded pools and 18,000 passes (2,498 starts, 2,733 link opens, 1,189 exits) the printed lines, started hosts, opened links and `hosts` are identical; the 1,810 native nulls are exactly the script's errors and left their pools untouched. `config` is identical over 3,000 seeded environments and options (191 deferrals, each a script error), and `split_parts_of` over 18 settings. C1's verifier still passes 11/11.
  - The room-host wire check passed 27/27 again: both hosts start and link, a killed host's players return to Eschaton, the host starts again and takes a new instance.
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **Shield pass trail (C5).** The new engine-free `ShieldPass` keeps `retail_player.gd`'s shot trail (`_shot_was`, `_shot_is`, `_shot_frame`: where each shot was at the world tick before) and answers a shot against a player's shields in one call:
  - `begin`: the first pass of a tick turns the trail over, and a skipped tick clears it;
  - `moved` / `moved_since_pass`: a shot's move since the tick before, or since the last pass for its own end; a jump over 160 px is no flight;
  - `takes` / `takes_boxes`: the swept test (`ShieldSweep`, module 22) of a kernel shot's rect or a Godot shot's published boxes.

  It runs per shot, shield-holding player and physics frame, through a cached instance, and replaces two script calls and the dictionary bookkeeping with one native call. `takes_boxes` answers null where the script would stop on a malformed box, and the script then runs on the same trail. The script keeps the node reads (`alive`, `shield_removable`, `net_bullet`). The bodies stay as `_begin_tick_script`, `_moved_script` and `_moved_since_pass_script`. Left in the script: `update_native` (it sets the stand-in node's fields), `_native_shield` (BPB state boxes and `IroncladPose`), `_take`, `_end_held` and `take_damage` (node calls). Results:
  - The new `game/tools/shield_pass_native_verify.tscn` passed 7/7: over 6,000 seeded ticks and 163,583 calls the answers are identical, and the two trails are identical after every pass. The 4,019 native nulls of `takes_boxes` are exactly the script's errors.
  - `shield_sweep_native_verify` passed 2/2, `ironclad_shield_kernel_verify` passed, and `ironclad_shield_clean_verify` left nothing behind on either path. Its touch count varies from run to run on both: 630, 591 and 590 native, 602, 587 and 592 with `BARSTEAK_GLUE_NATIVE=0`.
  - Both Linux proxies are clean, and the file passes the standalone syntax check (with `shield_sweep.cpp`).
- **Helper C milestone (C1-C5).** On the final library of this branch:
  - All 19 required scenes passed with zero script or parse errors: the 16 `*_run_game_verify` scenes 22-161 checks each, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289. The same suite also passed after C4.
  - The door-trigger wire check passed 20/20 and the room-host wire check 27/27 (0 failed).
  - The five new verifiers passed again (11/11, 5/5, 6/6, 11/11, 7/7), the ten-second boot passed, and the Linux proxies are clean on the five changed C++ files.
  - `native/src/register_types.cpp` carries this lane's four includes and four classes under `// port-host-room-scripts`.

  Logs are in `builds/helper-c/milestone-final/` and `builds/helper-c/final/`.
- **Left in GDScript in this lane, and why.**
  - `retail_scene.gd`: its rows were already native (`PublishRows.scene_rows`). `draw_commands` walks scene nodes, and `capture` is a 32-entry cache over engine containers.
  - `retail_shop.gd`: already native (`HatShop.santa_description`, `prepare_shop_rows`, `buy`; module 16). The rest registers the item with the endpoint.
  - `retail_catalogue.gd`: `install` was already native (module 12). `super_stat_type`, `clip_type` and `implant_boosts` are one-line lookups, and `own_lootvid` reads BPB art.
  - `retail_room.gd`: signals and node calls only.
  - `retail_player.gd`: `update_native`, `_native_shield`, `_take`, `_end_held` and `take_damage` set or call scene nodes and BPB documents.
  - `room_hosts.gd`: `_start` (the command line and `OS.create_process`) and `_exit_tree` (it ends the processes). Everything else is native as of C6.
  - `room.gd`: node construction (`_spawn_interactables`, portals, pillars, fights), drawing, and the lists only the game client's map overlay reads (`_placeholder_rects`, `map_wall_rects`, `travel_cells`). The map predicates (`is_egy_map`, `is_boss_map`, …) stay in the script: they are string tests called from hot paths, where a native call costs more. `RoomRules` has `is_hive_map`, `is_sc_map` and `is_egy_map` for native callers.
  - `eschaton_map.gd`: tables only, no functions.
- **Room-host lookups (C6).** Added after the milestone, at the user's request for one more module. `RoomHostPlace` gains `room_hosts.gd`'s five lookups: `parts_of`, `host_index_of`, `links_of`, `holds` and `link_of` (a split instance's part 0 first). With them every decision of `room_hosts.gd` is native, and only the process start and end stay in the script. The bodies stay as `_*_script`, and `_instance_closed_script` now calls `_links_of_script`, so the reference path stays script-only. Results:
  - `game/tools/room_host_place_native_verify.tscn` now covers C1 and C6 and passed 16/16: 500 seeded worlds and 32,000 calls, of which 10,499 are the five lookups. All answers, printed lines and worlds are identical. The 1,224 native nulls (376 in the lookups) are exactly the calls where the script logged an error. C4's verifier still passes 5/5.
  - The room-host wire check passed 27/27 (0 failed) and the split-doors wire check 37/37 for `sc_run` with 3 room hosts.
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
  - The 19-scene suite was not rerun for C6: it last passed on C1-C5, and C6 changes only `room_hosts.gd`, which those scenes do not start.
## Player stats port (second helper)

Claude second helper, 2026-11-21, on branch `claude/port-player-stats-413692` (a worktree cut from `codex-port` at `5844ad99`). It ports `game/scripts/player_stats.gd` (`PlayerStats`; `game/server/retail_character.gd` extends it for every player session). It edits only `player_stats.gd`, `item_data.gd`, `retail_character.gd`, its own `native/src/player_*` files, their lines in `register_types.cpp`, its own verifiers in `game/tools/` and this section.

- The rebuilt macOS library is not committed on this branch, so that merging stays easy: rebuild after the merge. Without the new classes the scripts take their reference path (`ClassDB.class_exists`).
- Build and check scripts, and all logs, are in `builds/second-helper/` of the worktree (ignored by git).
- `native/src/player_stats_values.h` holds GDScript's value conversions for these modules. MEASURED (Godot 4.7.1, a probe with a `Logger`): `String(x)` takes only String, StringName and NodePath; `int()`/`float()` take int, float, bool, String and StringName; `bool(x)` takes only bool, int and float; `x as Dictionary` and `var d: Dictionary = x` are errors for anything but a Dictionary, null included; `var a: Array = x` also takes packed arrays; `x is Array` is true for typed arrays and false for packed ones.

- **Save shape and value coercions (module P1).** The new `PlayerSaveShape` runs five helpers over plain values:
  - `shape_ok` (`_save_shape_ok`): whether the parts `apply_save_data` reads are the kinds it reads them as;
  - `int_keyed_for_save` and `int_keyed_from_save`: keys and depository counts to and from JSON's text keys;
  - `coerce_mods` and `mods_equal`: a saved item's modifier ranks (`_item_from_save`).

  Each answers null where the script would stop on a type error, and the script answers then. The bodies stay as `_*_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The new `game/tools/player_save_shape_native_verify.tscn` passed 6/6: 6,000 seeded cases for each function, malformed ones included, are identical by `var_to_str` with the inputs unchanged. The native nulls (366, 930, 794, 629 and 228) are exactly the script's errors.
  - `save_code_verify` passed 229/229, and the starter-kit wire check passed (the starting profile, `/reset`, the creation station), with no script errors.
  - The Linux proxy is clean.

  Logs are in `builds/second-helper/logs/` and `builds/second-helper/p1/`.
- **Boost tables and derived stats (module P2).** The new `PlayerBoostStats` takes the active shell's boost table, its boost counts and the worn items (`ItemData` objects read through `Object::get`, or Dictionaries):
  - `capacity`, `value`: `boost_capacity`, `_boost_value`;
  - `sum_equipment`: `_sum_equipment_value`, which every effective-stat getter calls;
  - `ammo_multiplier`, `charge_total`: `get_second_ammo_multiplier`, `_second_charge_total`;
  - `recompute`: `_recompute_from_boosts`' eleven values in one call (the script assigns them and emits `stats_changed`); the mark comes from module 14's `RetailShellStats::mark`;
  - `set_filled`, `adjust_all`, `set_mark`, `usable`: `set_boost_filled`, `adjust_all_boosts`, `set_mark_target`, `boost_usable`. They change the counts in place and answer whether they changed.

  It is called through a cached instance. Each call answers null, with nothing changed, where the script would stop on a type error. The bodies stay as `_*_script`. Results:
  - The new `game/tools/player_boost_stats_native_verify.tscn` passed 11/11. The script side runs with the native class switched off on one model, the glue on another: 5,000–10,000 seeded cases per function (every shell, `ItemData` and Dictionary items, other values, malformed counts) leave the same answers, members and `stats_changed` counts. Native nulls equal script errors (205 in `_recompute_from_boosts`, 111 in `adjust_all_boosts`). `set_boost_filled` is held to equal error counts instead: its script goes on to recompute, so an error there comes after the native answer.
  - `fabricator_native_verify` passed 105/105, `shell_storage_verify` 93/93 and the starter-kit wire check again, with no script errors.
  - The Linux proxy is clean.

  Logs are in `builds/second-helper/logs/` and `builds/second-helper/p2/`.
- **Save serialization (module P3).** The new `PlayerSaveData.character` builds the character part of `save_data`, which the server calls before every chat command (`retail_commands.gd`). It includes `_item_to_save`, `_shell_boosts_for_save` and `_shell_loadouts_for_save`. The script passes its members and the `ItemData` script, which `item is ItemData` is tested against, a script extending it included. Items stay `ItemData` objects: only `id` and `applied_modifiers` are read. The script keeps `_remember_shell_loadout` and the settings, depository and `sc_open_until` entries. It answers null where a part of the script would stop on a type error, and also for two shapes the script reads without an error (a packed-array bag, a chest that is not an Array); the script answers both. The body stays as `_save_data_script`. Results:
  - The new `game/tools/player_save_data_native_verify.tscn` passed 6/6. Over 4,000 well-formed seeded players (152,233 items saved) the saves are identical, in types and in key order. Over 4,000 with malformed parts, the 1,870 native nulls are exactly the script's errors, and the glue raises as many errors as the script. 1,000 players with the two error-free shapes also match.
  - `save_code_verify` passed 229/229 and the duplicate-modifiers wire check passed (`/give`, saved items, a restart, an older profile), with no script errors.
  - The Linux proxy is clean.

  Logs are in `builds/second-helper/logs/` and `builds/second-helper/p3/`.
- **Loading a save: the plain values (module P4).** `PlayerSaveData.plan` reads everything `apply_save_data` takes from a save except the items: the name, level and experience (with `MissionScoreNative`'s level rules), mission completions, shell, last combat shell, bays, cosmetics, owned skins, EC, UC, keys, the depository, `sc_open_until` and the implant slot. `PlayerSaveData.apply_boosts` then writes the saved boosts into `shell_boost_filled` in place. The script assigns the plan where its reference assigns its own values, and keeps `_initialize_shell_cosmetics`, `_initialize_shell_boosts` and the items (`_item_from_save` needs the `Items` catalogue and `ItemData.with_modifiers`). `apply_save_data` is now three script parts with the same abort behaviour as before: `_apply_save_data_script` (the reference for the values), `_apply_saved_boosts_script` and `_apply_saved_items`, which both paths share. A null plan runs the reference from its start; null boosts run `_apply_saved_boosts_script`. Results:
  - The new `game/tools/player_save_apply_native_verify.tscn` passed 8/8, for `PlayerStats` and for the server's `RetailCharacter`. Each of 15,000 seeded saves with real catalogue items is applied to two models: one by the script with every player-stats native class switched off, one through the glue. Both then answer the same, raise as many errors and warnings, emit the same signals and hold the same player (its save, stats, key orders and shared containers). Where the items are sound, null plans equal script errors exactly (1,902 and 1,202). Among saves with anything in them, no plan is null without a script error.
  - `save_code_verify` passed 229/229 and the starter-kit wire check passed, with no script errors.
  - The Linux proxy is clean.

  Logs are in `builds/second-helper/logs/` and `builds/second-helper/p4/`.
- **Score report and status rows (module P5).** The new `PlayerReports` runs `score_report` (the score screen's numbers), `get_status_rows` (the Character page's twelve label/value rows, as a typed `Array[Dictionary]`) and `_format_number`. The rows use `PlayerBoostStats`' equipment sums, and their text is formatted by the engine's own `%` operator through godot-cpp. Both are the Godot client's screens; the server does not call them. The bodies stay as `_*_script`. Results:
  - The new `game/tools/player_reports_native_verify.tscn` passed 5/5: 6,000 seeded players each for `score_report` (337 native nulls, exactly the script's errors; 2,548 bonuses reported) and `get_status_rows`, and 12,000 values for `_format_number` (NaN, infinities and near-whole numbers included), identical in types and key order.
  - Two UI scenes were run as focused checks and behave the same on the script path (`BARSTEAK_GLUE_NATIVE=0`), so neither is a port difference: `hud_status_verify` passes 24/26 both ways (the two highlight-colour checks fail headless), and `mission_complete_close_verify` passes 4/4 both ways with one script error in `mission_complete.gd:132` (a result Dictionary without `mission`).
  - The Linux proxy is clean.

  Logs are in `builds/second-helper/logs/`.
- **Five-module milestone (P1–P5).** On the library built at `f8e790bc`, all 19 required scenes passed with exit 0 and zero script or parse errors (the main checkout's `milestone-6/scenes/run.py`, unchanged): the 16 `*_run_game_verify` scenes passed 22–161 checks each, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` exit 0, and `mission_drops_verify` 289/289. Logs are in `builds/second-helper/milestone-5/scenes/`.
- **The character document after a command (module P6).** The new `RetailCharacterNative.write_changes` runs the first part of `retail_character.gd` `write_native`, which follows every chat command: into a deep copy of the session's character document it writes what the command model changed (boosts through `RetailShellStats::encode`, hit points, the implant slot, the cosmetic, EC, UC, keys, the name, admin invulnerability). Both paths go on with the new `_write_native_rest`: the loadouts and Home chests for `/reset` and `/loadcode`, then the `_simulator` entry. It answers null where the script would stop on a type error. MEASURED: a Dictionary compared with null is no error, so a null `boost_filled` or `keys` in the before-save counts as changed, natively too. The body stays as `_write_native_script`. Results:
  - The new `game/tools/retail_character_write_native_verify.tscn` passed 3/3: 8,000 sound seeded sessions give identical documents (types and key order), and of 8,000 with missing or malformed parts the 3,995 native nulls are exactly the script's errors.
  - The starter-kit wire check (`/reset`, the full loadout write) and the duplicate-modifiers wire check (`/give`, saved items, a restart) passed, with no script errors.
  - The Linux proxy is clean. It was built after the milestone above, so the 19 scenes have not run on it.

  Logs are in `builds/second-helper/logs/` and `builds/second-helper/p6/`.
- **A new player's character, engine-free (module P7, asked for by the main session for the standalone hub).** `RetailCharacterNative.new_player(default_character, profile, stock_only, tables)` returns the document `retail_game.gd` makes for its starter: a command model reads the default character, is reset to a new player (the starting profile over it, or the stock kit when `stock_only`, when there is no profile, or when it is not a save) and is written whole. The caller still sets `admininvul` and the two `_simulator` marks, as `retail_game.gd` does after `write_native`. It uses only plain values:
  - `tables` is `retail_character.gd` `new_player_tables()`: the item catalogue as data (per id: the native type for each count of applied modifiers, slot, shells, modifier specs, forms, own modifiers) and the scripts' constants. It works after a JSON round trip (numbers as floats, integer keys as text), so the standalone server can load a dump.
  - It ports `ItemData.with_modifiers`' choice of modifiers, `Items.get_item`'s id lookup, `_item_from_save` (form-locked items included) and `_write_loadout`, and reuses `PlayerSaveShape`, `PlayerSaveData::plan` / `apply_boosts`, `write_changes`, `RetailShellStats::encode` and `RetailItemCodec::encode`.
  - It answers null where the scripts would stop on a type error partway, and where a field the default character lacks would stand in a different place depending on the model's earlier write.
  - `player_stats.gd` gains `STOCK_KITS` (the stock kits as data) and `starting_profile_override` (a profile to grant in place of the file's; null by default). `PlayerSaveData`'s two `ItemData`-reading functions are now behind `#ifndef BARSTEAK_STANDALONE`.

  Nothing in the Godot server calls it yet: `retail_game.gd` is another lane's. `new_player_script` in `retail_character.gd` is the GDScript it is checked against. Results:
  - The new `game/tools/new_player_native_verify.tscn` passed 11/11, on a `StarBreakServer` with the catalogue installed as the hub installs it. The real starting profile gives the identical document, in types and key order (hit points 130, ammo 9, 7 items, 3 stored shells, 27 Home chest items, 5 keys for each of 8 zones), as do the stock kit and a missing profile, each also with the tables after a JSON round trip. Of 1,500 seeded profiles every document is identical (30,342 item records). Of 1,500 with malformed parts, 715 answers are null, each one a profile on which the scripts raised an error, and the rest are identical (321 of them not saves, so the stock kit).
  - `save_code_verify` passed 229/229, `player_save_data_native_verify` 6/6 again, and the starter-kit wire check passed.
  - The Linux proxy is clean. `retail_character_native.cpp`, `player_save_data.cpp`, `player_save_shape.cpp`, `retail_shell_stats.cpp` and `retail_item_codec.cpp` pass a syntax-only compile against `native/standalone/compat/include` with `BARSTEAK_STANDALONE` (host clang); it has not been linked or run standalone.
  - `BARSTEAK_NEW_PLAYER_DUMP=<dir>` makes the verifier write `new_player_tables.json`, `new_player_default_character.json` and `new_player_expected.json` there. A copy is in `builds/second-helper/new-player/` and in the shared notes folder.

  Logs are in `builds/second-helper/logs/` and `builds/second-helper/p7/`.
  - The item object model: `_item_from_save`, `_item_from_save_for_shell`, `_apply_saved_items`, the starting-gear grants, `take_item`, `equip_from_inventory`, `set_equipped_item` and the rest of the inventory. They create and move `ItemData` resources through the `Items` autoload (`item_database.gd`, outside this lane) and `ItemData.with_modifiers`.
  - `item_data.gd` itself (tooltips, `with_modifiers`, modifier ranks): not started.
  - `retail_character.gd` `read_native`, `_read_loadout`, `_write_loadout` and `godot_item`: they build `ItemData` objects per item; their codec parts were already native (`RetailItemCodec`, `RetailShellStats`).
  - Shell switching (`store_active_shell`, `exchange_stored_shell`, `retrieve_stored_shell`, `create_shell`, `lose_active_shell`, `become_death_spark`), `complete_egy`, `take_boost`, the second-charge and health syncs, and `reset_to_new_player`: short sequences of member writes and signal emissions around calls that are now native.
  - The open/closed UI flags, `record_damage_dealt` and the `get_effective_*` item getters: client-side state and one-line reads.
  - Device saves (`save_game`, `load_game`, `begin_account_session`): they go through `CompactSave` and `GameSettings`, and the server's model never uses them.
- **A finding for every parity verifier.** MEASURED (Godot 4.7.1): `var_to_str` sorts a Dictionary's keys, so a comparison by `var_to_str` alone does not check key order. `str` and `JSON.stringify(x, "", false)` keep it. The P1–P3 verifiers compare both ways. Earlier verifiers that compare by `var_to_str` alone (modules 16–47 describe theirs so) check values and types but not key order.
- **B7 `EschatonRules`** (`native/src/eschaton_rules.cpp`): `eschaton_state.gd`'s server rules for Eschaton's shared state, engine-free. The state stays the script's (`counts`, `open_until`, `opened_at`); `KeyDepository`'s tables (`PILLARS`, `TOTAL_USES`) and its clock are passed in.
  - Ported and in use: `open_seconds`, a new server's counts and a saved state read back (`server_load`), the save's payload (`_server_save`), `server_deposit` (the eighth full pillar empties them all and opens the Cathedral), `packet`, `apply_packet`.
  - Ported and held to the script, not rerouted: `zone_of` (`key_depository.gd` is another lane), `all_full`, and `server_tick`'s test (`shuts`: the script skips the clock read when the Cathedral is shut).
  - `server_deposit` reads the clock through a Callable at the script's three points, so both read it the same number of times. The script references take the clock as a parameter (the depository's by default) so the verifier can hold both to one stepping clock.
  - Files stay in GDScript: reading and writing `user://server_eschaton.json`, and `JSON.stringify`.
  - Checks: `eschaton_rules_native_verify` 5/5, run with `-- --no-world-save` so nothing is written (20,000 seeded cases a group, 12,000+ deferrals, clock reads compared); boot; `key_rules_verify` passes; `eschaton_net_verify` 31 checks, 0 failures (a real owner, guest and hidden server on loopback); `linux_check.sh` clean.
- **B8 `MissionTable`** (`native/src/mission_table.cpp`): `world_missions.gd`'s look-ups in its `MISSIONS` table, engine-free. The script's tables (`MISSIONS`, `FULL_RUN_ENTRANCES`, `NO_PORTAL`) are passed in.
  - Ported and in use: `title`, `description`, `difficulty`, `elite`, `slot`, `art`, `uses_open_slot`, `script_path`, `native`, `entrance_map`, `portal_ids`.
  - `ready` stays in GDScript (it asks `ResourceLoader`, `WorldData` and `Net`) and is asked through a Callable. `has`, `base_map` and `ids` stay as they are (one line each; `has` is held to the native copy).
  - A map the table lacks is a script error in most of these look-ups; the native code answers null there and the script answers as before.
  - Checks: `mission_table_native_verify` 4/4 (20,000 maps × 11 look-ups: every mission, every run, their rooms and unknown maps; `portal_ids` gives the same 25 portals); boot; `sc_run_game_verify` 22/22, `efb_run_game_verify` 22/22, `mission_drops_verify` 289/289; `map_role_wire_check` PASS, `home_wing_wire_check` PASS; `linux_check.sh` clean.
- **Shop record work (C7).** Asked for by the main session for the standalone hub. `retail_shop.gd`'s record work was already native in `HatShop` (module 16), but with its tables passed in from the script. The new engine-free `RetailShop` (`native/src/retail_shop_record.cpp`) has the tables itself (the hat store's 4 stands, the EC shop's 12, the two glass covers, the Santa hat's type, stock slot, clip, name, price and image map), so a server without the scripts has the whole of it:
  - `enable_retail`: the Eschaton record's shop rows (a skin stand's stock becomes the posed rig at the stand's feet plus the skin's offset, the Santa stand shows `loot-xmas`, other stock goes, stock and glass go out at z 0);
  - `santa_description`, `reaction` and `buy` (not registered, still loading, or `HatShop`'s rules).

  `enable_retail` checks every row the script reads before it changes anything, and answers false where the script would log an error; the script body then runs. The stand's `interact` itself is set in `retail_game.gd` (`props.interactreaction = RETAIL_SHOP.reaction()`), which is not this lane's file. The bodies stay as `_enable_retail_script`, `_santa_description_script`, `_reaction_script` and `_buy_script`; a library without `RetailShop` keeps `HatShop`'s functions. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/retail_shop_record_native_verify.tscn` passed 7/7. The native tables equal `retail_shop.gd`'s and `santa_shop.gd`'s. The real record's shops are identical (249 rows to 236). Over 3,000 seeded variations of the record, 1,389 changed identically and the 1,250 native refusals are exactly the script's errors, each leaving the record untouched. `santa_description` is identical over 2,000 templates, and `reaction` and `buy` over 4,000 presses (995 bought, every refusal kind met). Module 16's `retail_shop_native_verify` still passes 10/10.
  - The skins wire check passed 30/30. The Santa-shop wire check gives 33 passes and one failure on both the native and the script path: the assertion that stands 153 and 156 are empty, which `HELPER_NOTES.md` already lists as predating the skin stands.
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **Scene rows without the engine (C8).** Asked for by the main session as "`retail_scene.gd`'s capture of the hub's scene objects (the 2000000+/3000000+ rows)". Those rows are not `retail_scene.gd`'s: `retail_game.gd` `_capture_children` makes them from the room's nodes (2000000 + n interact targets, 3000000 + n art, 3500000 + n hurtboxes), and that file is the port-retail-game lane's. `retail_scene.gd` makes the 6000000+ art rows from draw commands (`Room.scene_draws` for Home, the Hive's and the Graveyard's decor). Eschaton has no such commands, so the hub itself needs nothing from this file. What could be made engine-free here is its row making, and that is this module. The new `SceneRows` (`native/src/scene_rows.cpp`) does what `PublishRows.scene_rows` does with two engine calls removed:
  - polygons are cut by a port of Godot's own `Triangulate` (ear clipping, `core/math/triangulate.cpp`) instead of `Geometry2D.triangulate_polygon`;
  - each texture's original atlas region comes in as data (`retail_scene.gd` `regions_of`) instead of a `Callable` into `BpbLibrary`.

  It answers null where `rows_script` would log an error (a command or field of another type, an unmapped region or a coloured modulate: the script's own `push_error`), and `rows_script` then runs. `draw_commands` (it walks scene nodes) and `capture`'s cache stay in the script. `BARSTEAK_GLUE_NATIVE=0` keeps `PublishRows.scene_rows`; `BARSTEAK_PUBLISH_NATIVE=0` the script. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/scene_rows_native_verify.tscn` passed 6/6. `triangulate` equals the engine's on 30,000 seeded polygons (24,407 cut into 107,200 triangles, 5,593 refused by both). Home's own draw list is identical (274 commands to 276 rows), and so is the widened Home's (289 commands). Over 3,000 seeded lists made from Home's (44,746 rows: 6,666 triangles and 38,080 textures) the rows equal `rows_script`'s, and `PublishRows.scene_rows` agrees too; the 437 native nulls are exactly the script's errors.
  - `publish_rows_native_verify` passed 157/157 with `BARSTEAK_ESCHATON_WALKERS=0`, as its header asks (Home 428 rows, the Graveyard boss room 1,308, the Hive 119). Without that setting two Eschaton checks fail on object 52, a walker that moves between the two captures.
  - The Home wing wire check passed 48/48 (Home's art rows on the wire).
  - Both Linux proxies are clean. The standalone syntax check fails on one line: the compat `Variant` has no conversion to `Transform2D` (`scene_rows.cpp:195`). That is a gap in `native/standalone/compat`, the main session's lane; the file needs nothing else from the engine.
  - MEASURED while writing it (Godot 4.7.1): a typed local converts more than its type suggests. `var c: Color = v` takes a String or an int, `var n: int = v` a float or a bool, `var p: PackedVector2Array = v` any Array, `var r: Rect2 = v` a Rect2i, and `var t: Transform2D = v` a Transform3D, all without an error. `SceneRows` takes the exact types (and a float or bool blend) and leaves the rest to the script.
- **For the hub's 2000000+/3000000+ rows.** This lane's part of them is the nodes `room.gd` builds in Eschaton (`_spawn_interactables`: the Home pod, the Hive portals, the Cathedral and Graveyard portals, one portal per mission), with their feet, hover boxes, prompts and art. `RoomRules` already gives the feet (`world_portal_at`). A node-free table of those interactables is not done: the rows themselves come from `retail_game.gd`'s capture, so the two would have to be designed together with that lane.

## port-items-player (round 2)

Claude session for the items/player lane (`LANES.md`, prefix IP), branch `claude/port-items-player-ed852f`, cut from `codex-port` at `b602f860`. It owns `game/scripts/item_database.gd`, `item_data.gd`, `player_stats.gd`, `shell_storage.gd`, `key_depository.gd` and `game/server/retail_character.gd`, `retail_catalogue.gd`, `retail_shop.gd`, `santa_shop.gd` (that one is `game/scripts/world/santa_shop.gd`). Build and check scripts and all logs are in `builds/ip/` of the worktree (ignored by git). The rebuilt library is not committed: build after the merge; without the new classes the scripts take their reference paths. Helpers shared by this lane's modules are in `native/src/ip_values.h` (namespace `ipv`, on top of `player_stats_values.h`), which compiles against `native/standalone/compat`.

- **The key depository's rules (module IP1).** The new engine-free `KeyDepositoryRules` (`native/src/key_depository_rules.cpp`) has `key_depository.gd`'s tables (zone names, mission zones, keyless missions, the eight pillars, 250 uses, 20 held, 20 minutes, the vids) and its rules on plain values handed in (EschatonState's `shared`, the counts numused reads, the player's keys, the window's end, the clock):
  - a pillar's count, full or not, the pillars filled, all full, its vid; the Cathedral open, seconds left;
  - `deposit`'s test; `record_deposit` (one key in; the eighth full pillar empties them all and opens the Cathedral for 20 minutes, the new end coming back for the script to store); `/opensc` (`fill_all`), `/closesc` (`shut`), the window's end (`tick`);
  - the deposit tooltip's rows; a zone typed by a player (`zone_from_text`, with `EliteKey::zone_alias`); the key a mission's portal takes (`portal_zone`; `MissionScore.MAP_MISSION` and `DerelictPortal.portal_zone()` are passed in).

  The one-line lookups (`zone_name`, `pillar`, `zone_of`, `rect_of`, `pillar_zones`) stay in the script and are held to the native copies. Where the script would stop on a type error (a count or held key `int()` refuses) the native answer is null with nothing changed, and the script body runs. The bodies stay as `_*_script` behind `BARSTEAK_GLUE_NATIVE=0`; `deposit`'s test is now `_deposit_allowed_script` and its tail `_deposit_rest`, shared by both paths. Results:
  - The new `game/tools/key_depository_native_verify.tscn` passed 30/30 (three runs): the tables equal the script's constants (key order too); the lookups agree over every object id 0..299, 520 map ids (the Derelict's portal off and on) and 2,160 typed zones; over 6,000 seeded states (single player, the original client's server, a Godot game's server and client; malformed counts and keys among them) all fifteen state functions answer the same and leave the same state, and every native null (5 to 675 per function) is a case where the script raised an error, after which the glue's answer and state are the script's. A depository filled key by key opens the Cathedral at the same 2000th key both ways.
  - The ten-second boot passed. The elite-key wire check passed (`/keys elite 1`, `/opensc`, the Star Cathedral portal, no script errors). The portal-key-race wire check stops at its first case on both the native and the script path (`BARSTEAK_GLUE_NATIVE=0`): it looks for Eschaton's own Elite Vanquished portal, which gate rotation now replaces (`RETAIL_ESCHATON_LIVE_GATES`), so it predates this module.
  - Both Linux proxies are clean, and the file passes the standalone syntax check (`linux_check.sh --standalone`).

  Logs are in `builds/ip/logs/` and `builds/ip/wire/`.
- **An item's rules (module IP2).** The new engine-free `ItemDataRules` (`native/src/item_data_rules.cpp`) has `item_data.gd`'s properties and their defaults as data (`defaults()`: all 116, in order, typed) and its constants, and runs its rules on an `ItemData` (read through `Object::get`, as the script reads itself) or on a Dictionary of an item's fields (the rest at the defaults, for the standalone server):
  - `with_modifiers`: which requested modifiers the instance takes, at what rank (count modifiers' steps count separately, four at most), the properties they change and the tier-prefixed name. The script applies the plan to `duplicate(true)` (`_with_plan`). MEASURED (Godot 4.7.1): `set()` on a typed member converts a flag's `true` without an error (a float 1.0, an int 1) or keeps its value (a String, a vector, a container); an unknown name is ignored. The native plan does the same, and a container's stock value is the instance's own, as the script's is;
  - `modifier_count`, `is_count_modifier`, `modifier_weight`, `modifier_key` (a modifier as a player types it), `modifier_names`, `modifier_input_to_rank`;
  - `tooltip_rows` (typed `Array[Dictionary]`), `tooltip_lines`, `modifier_tooltip_lines` (their order by Godot's own `SortArray`, as `sort_custom` sorts), and the formatting helpers (`_trim_number`, `_signed_percent`, `normalize_key`, `_title_from_key`), which stay in the script and are held to the native copies.

  Each answers null where the script would stop on a type error, and the script body runs. The bodies stay as `_*_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The new `game/tools/item_data_native_verify.tscn` passed 22/22: the defaults equal `ItemData.new()`'s, the constants the script's; 20,000 numbers and 6,000 words format alike; over 4,000 seeded calls on the 212 catalogue items and variants of them (malformed specs, requested and applied modifiers) every function answers the same, `with_modifiers`' instances property by property (2,371 carry modifiers), and every native null (10 to 528 per function) is a call on which the script raised an error; the native answers for 1,272 field Dictionaries (whole, and only the non-default fields) equal those for the items; modifiers on the instance's own containers hold the instance's containers both ways.
  - The ten-second boot passed. `items_verify` 344/344, `duplicate_modifiers_verify` 431/431, `tooltip_modifier_verify` 22/22, `save_code_verify` 229/229, `item_comparison_verify` 29/29 and `key_rules_verify` 28/28 passed. `key_depository_verify` (67/68: `/keys` lists 10 lines, 9 expected) and `new_items_verify` (134/137: three drop-table rows) fail the same way on the script path, so they predate this lane. The duplicate-modifiers wire check passed (`/give`, saved items, a restart).
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **The item catalogue (module IP3).** The new engine-free `ItemCatalogue` (`native/src/item_catalogue.cpp`) has two parts.
  - The catalogue as data: every item as the `Items` autoload holds it after its `_ready` (`item_database.gd`'s definitions with `items/r4_gear.gd`'s and `items/r4_upgrades.gd`'s, which add to and redefine them), as its fields away from `ItemData`'s defaults in the catalogue's order, and the alias table in its order: 212 items, 298 aliases. The table, `native/src/item_catalogue_table.inc`, is generated from the autoload by the new `game/tools/item_catalogue_export.tscn` (floats are written as Godot's shortest round-trip text, which the C++ compiler reads exactly). On it are the lookups a server without the engine needs: an item's fields (whole, with `ItemDataRules`' defaults filled in), the ids, `has_item`, `resolve_alias`, `match_tokens` (the longest alias in a run of command tokens), `items_for_slot`, `display_names_for_slot`, and `create_item` / `create_form` (`ItemDataRules`' `with_modifiers` applied to the fields, as `_with_plan` applies it to an `ItemData`).
  - The rules on the script's own `_items` and `_aliases`, now used by `item_database.gd`: `_register_alias` (the warning text comes back for the script to push), `match_tokens`, `ids`, `items_for_slot`, `display_names_for_slot`. Each answers null where the script would stop on a type error; the bodies stay as `_*_script` behind `BARSTEAK_GLUE_NATIVE=0`. `get_item`, `has_item`, `resolve_alias` (one lookup each) and `create_item` / `create_form` (their `with_modifiers` is IP2's) stay in the script.

  The definitions stay the source and stay GDScript: they run once at startup and register art with `BpbContent` as they run (`_define`'s placeholders, `R4Gear`'s loot and Baetyl clips). After editing them, run the export and rebuild; the verifier fails until then. Results:
  - The new `game/tools/item_catalogue_native_verify.tscn` passed 14/14: the table equals the live catalogue (the same ids in order, each item's fields non-default and whole by type, value and key order, the alias table in order), and the `.inc` is what the export writes now; over 3,000 words and token runs, every slot and 3,000 `create_item` calls (2,860 instances, compared property by property) and the form-locked items' forms, the table answers as `Items` does; over 3,000 seeded containers each, the five script-container rules give the same answers, containers and errors or warnings as the references, and every native null (1 to 158 per function) is a call on which the script raised an error.
  - The ten-second boot passed (every alias registered natively). `items_verify` 344/344, `duplicate_modifiers_verify` 431/431, `item_comparison_verify` 29/29 and `new_items_game_verify` (25 checks, 0 failures) passed. `chat_commands_verify` gives 127/132 on both the native and the script path (it expects 211 items, 33 Specials and an older boss line), so its failures predate this lane. The new-items wire check fails the same three rows on both paths (three boots' `usableby` now include the Toaster, 4), so it predates this lane too.
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **Milestone after IP1–IP3.** On the library built at `098df673`, all 19 required scenes passed with exit 0 and zero script or parse errors (the main checkout's `milestone-7/scenes/run.py`, unchanged): the 16 `*_run_game_verify` scenes 22–161 checks each, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` exit 0, `mission_drops_verify` 289/289. Logs are in `builds/ip/milestone-1/`.
- **A save's items (module IP4).** The new `PlayerSaveItems` (`native/src/player_save_items.cpp`) chooses, for `apply_save_data`, which catalogue item each saved record stands for (`_item_from_save`: none, an id the catalogue lacks with its warning, a form-locked item's form whose modifiers equal the saved ones or else its first, or an id with its coerced modifiers) and where each goes (`_apply_saved_items`: each shell's gear and bag, or the loadout shell's for a save from before per-shell loadouts, and the Home chests). It reads the catalogue's items through `Object::get` (or, engine-free, field Dictionaries) and uses `ItemDataRules.with_modifiers` and `PlayerSaveShape.coerce_mods` / `mods_equal` (P1). The script makes each `ItemData` from its choice (`_item_from_choice`) in the reference's order, so warnings and signals come in the same order; gear its shell cannot use is dropped there, as before. It answers null where the script would stop on a type error, and the script body runs; the bodies stay as `_apply_saved_items_script`, `_item_from_save_script` and `_item_from_save_for_shell_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The new `game/tools/player_save_items_native_verify.tscn` passed 7/7, for `PlayerStats` and the server's `RetailCharacter`: over 1,500 sound saves each (about 31,000 items each, every form-locked item among them) both models answer the same, raise as many errors and warnings, emit the same signals and hold the same player, every item compared property by property; over 1,500 unsound saves each the null plans are exactly the saves on which the script raised an error (391 of 391, 421 of 421); `_item_from_save` alone agrees over 6,000 records (46 native nulls, each a script error).
  - P4's `player_save_apply_native_verify` now switches IP4 and IP2 off on its script model too, and passed 8/8. `save_code_verify` 229/229, `player_save_data_native_verify` 6/6, `new_player_native_verify` 11/11 and `shell_storage_verify` (93 checks, 0 failures) passed. The ten-second boot and the starter-kit wire check (the starting profile, `/reset`, the creation station) passed.
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **The command model reading a character (module IP5).** The new `RetailCharacterRead` (`native/src/retail_character_read.cpp`) reads, for `retail_character.gd` `read_native` (every chat command's model, `retail_commands.gd`), what the model takes from the session's document: the level, score and quick mode, each shell's gear and bag (which catalogue item each ItemProperties stands for, its modifiers decoded by `RetailItemCodec`, module 13), cosmetic and boosts (`RetailShellStats`, module 14, with the boost table `get_boost_config` would give), the Home bays, the active shell, hit points, ammo, the implant slot, the name, admin invulnerability, EC, UC, the keys in order and the Home chests. The model's type table is still filled on the first item read, as `godot_item` fills it (the plan answers `{"fill_ids": true}` and is asked again). The script makes each `ItemData` from its choice as `godot_item` does (`Items.create_item`, else the base's `with_modifiers`, the record kept as meta) and assigns the rest in the reference's order (`_apply_read_plan`). It answers null where the script would stop on a type error, and the script body runs; the bodies stay as `_read_native_script` and `_read_loadout_script` (with `godot_item`) behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The new `game/tools/retail_character_read_native_verify.tscn` passed 5/5, on a loopback `StarBreakServer` with the hub's catalogue: over 2,500 sound documents (a new player's, and ones with 633 ItemProperties covering every catalogue item with modifiers, in gear, bags, other shells' bays and the Home chests; 35,870 items read) two command models, one by the script with IP5 and IP2 switched off, end identical (every item property by property with its kept record, cosmetics, boosts, bays, the shared containers, hit points, the account, keys in order, the type table); over 2,500 unsound documents the 2,335 null plans are exactly the documents on which the script raised an error, and the models still end identical.
  - The ten-second boot passed. `retail_character_write_native_verify` 3/3 and `new_player_native_verify` 11/11 passed. The duplicate-modifiers wire check passed (`/give`, saved items, a restart: commands read characters through the new path).
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **The rest of the command model's write (module IP6).** The new `RetailCharacterWrite` (`native/src/retail_character_write.cpp`) runs `retail_character.gd` `_write_native_rest`, which follows P6's `write_changes` after every chat command: for `/reset` and `/loadcode` the active shell's loadout, every stored shell's (its bay and charid) and the Home chests (`_write_loadout` and `native_item`: each item's type and ItemProperties by `RetailItemCodec`, module 13, each shell's boosts by `RetailShellStats`, module 14), then the `_simulator` entry. It reads the model's members through `Object::get`, calls the script's `_item_loot_clip` and `roll_steps` where the script calls them, and writes into the document only once everything is known, in the script's order. It answers null with the document untouched where the script would stop on a type error, and the script body runs; the body stays as `_write_native_rest_script` (with `_write_loadout` and `native_item`) behind `BARSTEAK_GLUE_NATIVE=0`, and for a model without the server's catalogue. Godot-only (an endpoint and `ItemData` objects): its body compiles to nothing standalone. Results:
  - The new `game/tools/retail_character_write_rest_native_verify.tscn` passed 5/5, on a loopback `StarBreakServer` with the hub's catalogue: over 2,000 sound models (documents read, then changed as commands change them; 16,804 active-shell item records) the script's and the glue's documents are identical in types and key order, with `replace_items` on and off; over 2,000 unsound models (non-items in gear, bags and chests, odd boosts, cosmetics and documents) the 1,126 null answers are exactly the script's errors, each leaving the document untouched, and the documents still end identical.
  - The ten-second boot passed. `retail_character_write_native_verify` 3/3 and `new_player_native_verify` 11/11 passed, and the starter-kit wire check (the full loadout write of `/reset`) passed.
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- MEASURED while writing IP7 (Godot 4.7.1): `x as ItemData` raises an error for a value that is not an object (a String, int, Array, Dictionary, vector) and answers null without one for an object of another class; `x == null` never errors.
- **A shell's gear and bag (module IP7).** The new engine-free `PlayerInventory` (`native/src/player_inventory.cpp`) runs `player_stats.gd`'s inventory rules on the model's own `equipment` and `inventory_slots`: `take_item` (worn when its slot is free and it may be worn, else bagged), `equip_from_inventory` (swapping with what was worn), `unequip_to_inventory`, `release_item` (by "equipment:<slot>" or "inventory:<n>"), `set_equipped_item`, `set_inventory_item` (their warnings come back for the script to push), `clear_all_items` and `first_free_inventory_slot`. They change the containers in place and answer whether they changed; the script emits `inventory_changed` and `stats_changed` as before. Items are `ItemData` (`x is ItemData` tested against the script, a script extending it included), or field Dictionaries standalone. Each answers null where the script would stop on a type error (`x as ItemData` of a value that is not an object, measured above) with nothing changed, and the script body runs; the bodies stay as `_*_script` behind `BARSTEAK_GLUE_NATIVE=0`. `can_hold_item`, `can_equip`, `get_inventory_item` and `inventory_is_full` (one test each) stay in the script and are held to the native copies. The retail server never calls this model (its gear is the character document), so no wire check reaches it. Results:
  - The new `game/tools/player_inventory_native_verify.tscn` passed 11/11: over 20,000 seeded calls on twin models (every shell, the implant slot locked or not, gear and bags of catalogue items, made instances, nulls, objects of other classes and values that are not objects) every call answers the same (the same item object), leaves the same gear and bag slot by slot by identity, emits the same signals and raises as many errors and warnings; the 159 native nulls are exactly the calls on which the script raised an error.
  - The ten-second boot passed. `inventory_shortcuts_verify` 46/46, `items_verify` 344/344, `keys_inventory_verify` 16/16, `shell_storage_verify` (93 checks, 0 failures) and `duplicate_modifiers_verify` 431/431 passed.
  - Both Linux proxies are clean, and the file passes the standalone syntax check.
- **Milestone after IP1–IP7.** On the library built at `e464c488`, all 19 required scenes passed with exit 0 and zero script or parse errors (the same `run.py`, run under the shared `milestone.lock`): the 16 `*_run_game_verify` scenes 22–161 checks each, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` exit 0, `mission_drops_verify` 289/289. Logs are in `builds/ip/milestone-2/`.
- **Left in GDScript in this lane, and why.** With IP1–IP7 every decision these files make for the server is native; what stays is data the engine registers, the engine's own objects and calls, and the Godot client's model plumbing.
  - `item_database.gd`: the definitions (about 1,600 lines) and the modifier-spec builders they and `items/r4_gear.gd` / `items/r4_upgrades.gd` call. They run once at startup and register art with `BpbContent` as they go (`_define`'s placeholders, R4Gear's loot and Baetyl clips), so they stay the source; the catalogue they make is IP3's native table, which the verifier holds to them (regenerate it with `tools/item_catalogue_export` after editing). `get_item`, `has_item`, `resolve_alias`, `create_item`, `create_form`: one lookup each around IP2's `with_modifiers`.
  - `item_data.gd`: `make` (it sets the fields on a new Resource), and one-line reads (`slot_key`, `slot_label`, `can_be_used_by`, `is_weapon`, `is_booster`, `is_rocket`, `form_numbers`, `is_form_locked`, the projectile and cooldown arithmetic); `_trim_number`, `_signed_percent`, `normalize_key`, `_title_from_key` stay as the script's helpers, held to IP2's copies.
  - `player_stats.gd`: shell switching (`become_death_spark`, `end_death_spark`, `store_active_shell`, `exchange_stored_shell`, `retrieve_stored_shell`, `lose_active_shell`, `create_shell`, `owns_shell`), the starting-profile and stock-kit grants, `reset_to_new_player`, the second's charges (`_sync_second_charges`, refills, consume, restore, collect), `_sync_equipment_health`, the loadout and cosmetic activation helpers, the UI flags, `record_damage_dealt`, the `get_effective_*` getters, and device saves and account sessions (`save_game`, `load_game`, `CompactSave`, `GameSettings`). Each is a guard or two around member writes, signal emissions and engine calls that are already native (boosts, saves, items); the original-client server's command models never run most of them (the model is never in the tree, so its signal handlers are not connected), and a native copy would mirror the same writes line for line.
  - `retail_character.gd`: `_item_type`, `_item_loot_clip` (BpbContent), `_stat_number`, `_stat_step` and the script fallbacks of modules 13 and 14; `new_player_tables` / `new_player_script` (P7's data and reference); the `reset_to_new_player` and `apply_save_data` overrides (they resize the bays around the base call).
  - `key_depository.gd`: `deposit`'s tail (`_deposit_rest`: the key leaves the player, `Net.send_deposit` in a Godot game, `save_game`, `EschatonState.announce`), `now`, `_stats`, `set_held`, and the one-line lookups held to IP1.
  - `shell_storage.gd`: a Home bay node (`Interactable`): its art, preview sprites and the player's activation; node construction and drawing.
  - `retail_catalogue.gd`: `install` is native (module 12); `own_lootvid` reads BpbContent, `super_stat_type` and `clip_type` are one lookup each, `implant_boosts` serves only the script's install fallback.
  - `retail_shop.gd`: native already (C7 `RetailShop`, module 16 `HatShop`); the rest registers the item with the endpoint.
  - `game/scripts/world/santa_shop.gd` (the lane table's `santa_shop.gd`; the file is under `scripts/world/`): a stand node for the Godot client, its four-line `refusal` and the single-player `buy_local`; the original-client server's Santa hat is `RetailShop` (C7).
- **For merging.** The branch touches `native/src/register_types.cpp` (one include block after `retail_character_native.h` and one registration block after `SceneRows`, both under `// port-items-player`), the lane's GDScript files above, `game/tools/player_save_apply_native_verify.gd` (its script model also switches IP4 and IP2 off), this section, and new files only. The rebuilt macOS library is not committed: rebuild after merging. `native/src/item_catalogue_table.inc` is generated (about 500 KB): after a merge that changes item definitions, run `tools/item_catalogue_export` and rebuild. Standalone candidates for `PORTED_MODULES`: `key_depository_rules.cpp` (with `elite_key.cpp`), `item_data_rules.cpp`, `item_catalogue.cpp`, `player_save_items.cpp` (with `player_save_shape.cpp`), `player_inventory.cpp`; all pass `linux_check.sh --standalone` but have not been linked or run standalone.
- **The retail catalogue's own items, engine-free (module IP8, asked for by the main session for the no-Godot server).** Module 12's `RetailCatalogueNative` now runs one core on a catalogue "book" (an item's type by name, its stored description, adding one, as `StarBreakServer` keeps them: bundled items found by name and by loot clip, added ones by name; a new description needs an unused type and a name). `install` (the Godot server, unchanged for `retail_catalogue.gd`) uses the server's book and now answers the types it added, in order. The new `additions(bundled)` runs the same core on the recorded catalogue's ItemDescriptions as plain values, with the items from IP3's `ItemCatalogue` table, `KeyDepositoryRules::zone_name` and the new `tables()`: `retail_catalogue.gd`'s constants (FAMILIES in its order, OVERRIDES, LIVE_TYPES, SUPER_STATS, TIER2_BOOSTS, IMPLANT_STATS, SUPERIOR_BASE_TYPE, SIMULATOR_GEAR_STATS), `item_database.gd`'s SUPERIOR_IMPLANTS, EgyPickup's key clips and each FAMILIES item's own loot clip (`own_lootvid`, MEASURED from BpbContent). It answers the descriptions to append (as the server keeps them), their order, the three type tables and what `install` would `push_error`. This replaces the 48 items the standalone hub takes from `retail_catalogue.jsonl` for this file (the Santa hat, skins and extra shells come from `RetailShop`, `SkinShop` and `ExtraShells`). Results:
  - The new `game/tools/retail_catalogue_native_verify.tscn` passed 26/26: `tables()` equals the scripts' constants and loot clips; on loopback StarBreakServers with the bundled catalogue (232 items) `install` through the glue and the script's reference (`BARSTEAK_GLUE_NATIVE=0`) add the same 48 descriptions and type tables; `additions` gives exactly those descriptions, in the order native `install` adds them, with the same type tables and no errors.
  - The ten-second boot and the superior-implants wire check (the installed implant rows at login, worn through a travel) passed.
  - Both Linux proxies are clean, and the file passes the standalone syntax check. Standalone it needs `item_catalogue.cpp`, `item_data_rules.cpp`, `key_depository_rules.cpp`, `elite_key.cpp` and `fullrun_wire.cpp` (with `fullrun_snapshot.cpp`).
- **A new player's tables, engine-free (module IP9, for the no-Godot server).** The new `NewPlayerTables` (`native/src/new_player_tables.cpp`) makes `retail_character.gd new_player_tables()`, which P7's `RetailCharacterNative::new_player` makes a newcomer from, without the engine: every catalogue item from IP3's table with its native type for each count of applied modifiers as `RetailItemCodec::item_type` finds it (the item's own native type, else the catalogue's type for its tier-prefixed name, its id, or its loot clip), slot, shells, specs, forms and own modifiers; each combat shell's boost table; and the constants of `player_stats.gd`, `retail_character.gd`, `key_depository.gd` and `mission_score.gd` (LEVEL_XP, MAX_XP, the MISSIONS keys). `catalogue_names(bundled, added)` is the server catalogue's name table as `StarBreakServer` keeps it (bundled items by name and loot clip, added ones by name). IP3's export now also writes each item's loot clip as `_item_loot_clip` reads it from BpbContent (`ItemCatalogue.loot_clip`). This replaces the standalone hub's `data/new_player/new_player_tables.json` dump. No Godot server path calls it, so no wire check reaches it. Results:
  - The new `game/tools/new_player_tables_native_verify.tscn` passed 8/8, on a loopback StarBreakServer with the catalogue the hub installs (RetailCatalogue, ExtraShells): every item's loot clip equals the script's; `catalogue_names` answers as the server for all 289 descriptions' names and loot clips; the tables equal `new_player_tables()` in types and key order (212 items, all 1,060 native types found); and `new_player` makes the same newcomer from either table, for the starting profile and the stock kit.
  - `item_catalogue_native_verify` passed 14/14 again (the regenerated table, loot clips included). The ten-second boot passed.
  - Both Linux proxies are clean, and the files pass the standalone syntax check.
- **The type index and roll steps, engine-free (module IP10, for the no-Godot server).** `NewPlayerTables` gains `type_index(names)` (`retail_character.gd _fill_item_ids`: native type to catalogue id over the ids in order, as `RetailItemCodec.type_index` builds it) and `roll_steps(names)` (`roll_steps()`: each type's one-roll StatBoost vals by `RetailItemCodec.roll_steps`), the table `StarBreakServer.set_roll_steps` takes so a loaded save's merged rolls are split (the standalone hub's "Not yet: set_roll_steps"). `new_player_tables_native_verify` now passed 10/10: the type index equals the model's (209 types) and the roll steps equal `roll_steps()` (99 types). Boot passed; both Linux proxies and the standalone syntax check are clean.
- **The command model's write, engine-free (module IP11, for the no-Godot server).** IP6's writer now runs on either model: the Godot `RetailCharacter` (`rest`, unchanged) or a plain one (`plain_rest`): the model's members as a Dictionary (shell, `_last_combat_shell`, bays, chests, gear, bags, every shell's loadout, cosmetics and boosts, the implant slot, level, experience, mission completions, quick mode), each item as its fields (`ItemCatalogue.create_item`) with its kept ItemProperties under `retail_native_item`. Each item's record is `plain_item`: its type from the server catalogue's name table (`NewPlayerTables.item_type`), then the kept record with its rolls split, or its modifiers encoded (`RetailItemCodec`). `split_rolls` is `StarBreakServer::split_item_rolls` engine-free. Results:
  - The new `game/tools/retail_character_plain_write_native_verify.tscn` passed 5/5, on a loopback StarBreakServer with the hub's catalogue: `split_rolls` equals `StarBreakServer.split_item_rolls` over 6,000 seeded records; `plain_item` equals `native_item` for 848 items (catalogue items, with modifiers, with kept records); over 1,500 seeded models turned into plain models `plain_rest` writes the same documents as `_write_native_rest_script` (10,195 active-shell records), with `replace_items` on and off.
  - `retail_character_write_rest_native_verify` passed 5/5 again on the refactored Godot path. The ten-second boot and the starter-kit wire check passed.
  - Both Linux proxies are clean, and the file passes the standalone syntax check (its Godot path compiles out standalone).
- **The chat commands' character model, engine-free (module IP12, for the no-Godot server).** The new `RetailModel` (`native/src/retail_model.cpp`) is `retail_character.gd read_native` on a plain model, the state IP11's `plain_rest` writes back (`RetailModel.write_rest`): the RetailCharacter's members as a Dictionary (the active shell's gear, bag and boosts are its own shell's containers, as on the Godot model), items as their fields (`ItemCatalogue.create_item`, or the base's `with_modifiers` for a form-locked item: the new `ItemCatalogue.instance`) with the ItemProperties they came from. It runs IP5's plan on IP3's items and IP10's type index, then `_apply_read_plan`'s assignments with P2's `PlayerBoostStats::recompute` for the derived stats. `fresh()` is a new RetailCharacter's members; `NewPlayerTables.model_tables()` the tables both use. With IP8–IP11 a no-Godot server can make its catalogue, a newcomer, read a session's character into a model, change it and write it back. Results:
  - The new `game/tools/retail_model_native_verify.tscn` passed 5/5, on a loopback StarBreakServer with the hub's catalogue: `fresh()` equals a new RetailCharacter's members; over 1,500 seeded documents (a new player's, the bundled player's, and ones written from command models changed as commands change them; 33,136 worn items) with seeded live values, the plain model read from the same prior state equals the Godot model's members afterwards (items by fields and kept record, derived stats, shared containers), and writing it back equals the script's write.
  - `item_catalogue_native_verify` 14/14 again; the ten-second boot passed. No Godot server path calls it, so no wire check reaches it.
  - Both Linux proxies are clean, and the files pass the standalone syntax check.
- **Milestone after IP1–IP12.** On the library built at `d0b00d2e`, all 19 required scenes passed with exit 0 and zero script or parse errors (run under `milestone.lock`). Logs are in `builds/ip/milestone-3/`.
- **A Home bay's art, engine-free (module IP13, for the no-Godot server's Home).** The original-client server's Home shows each bay through `shell_storage.gd` nodes (`retail_game.gd _sync_home` refreshes them and the room capture publishes them). The new `ShellBay` (`native/src/shell_bay.cpp`) makes the same decisions from plain values: the shown key (`content_key`: stored charid and shell), the case (glass or empty slot; a flash, ANIM_USED once, exactly when the stored character changes for the same model, else a loop on the first showing or a new clip), and the preview (the shell's rig, its main weapon's loadout map or "empty", the Toaster's raised feet, its hat). The node keeps its script (it draws BPB sprites); `ShellBay` is for a server without nodes and is held to the node. Results:
  - The new `game/tools/shell_bay_native_verify.tscn` passed 3/3: the tables equal the script's constants; real ShellStorage nodes with the base and home art, on RetailCharacter models as `_sync_home` drives them, show exactly what `ShellBay.refresh` answered over 4,000 seeded refreshes (2,820 flashes; models swapped in; the loadout shell's gear read as `get_shell_equipped_item` reads it).
  - The ten-second boot and `shell_storage_verify` (93 checks, 0 failures) passed. Both Linux proxies are clean, and the file passes the standalone syntax check.
- **Lane status for the no-Godot server (after IP13).** Engine-free entry points now cover what this lane's files do for the original-client server: the catalogue (IP3 table and lookups, IP8 the boot additions), item rules (IP2), a newcomer (P7 with IP9's tables), the roll steps (IP10), a session's character as a plain model read and written back (IP12, IP11; P6 for the changed fields), the gear and bag rules (IP7), saved items (IP4), the key depository (IP1), the shops (C7) and the Home bays' art (IP13). Not yet wrapped for a plain model: `apply_save_data` (`/loadcode`; its parts are P4's plan and IP4's item plan, both engine-free) and `reset_to_new_player` on an existing player (`/reset`; P7's `new_player` makes the same document from a default character). The "Left in GDScript" list above still holds for the Godot server. Standalone candidates for `PORTED_MODULES`, beyond the earlier list: `retail_catalogue_native.cpp`, `new_player_tables.cpp`, `retail_character_read.cpp`, `retail_character_write.cpp`, `retail_model.cpp` (with `player_boost_stats.cpp`), `shell_bay.cpp`; all pass `linux_check.sh --standalone`, none has been linked standalone.
- **The login catalogue, engine-free (module IP14, asked for by the main session).** The new `LoginCatalogue.build()` (`native/src/login_catalogue.cpp`) makes the 6 CharacterDescriptions and 292 ItemDescriptions a hub login gets, as `retail_game.gd configure_starting_character` installs them into StarBreakServer, without Godot: the bundled practice catalogue (`sc_reference.zip data/catalogue/*.jsonl`, 4 and 232), then the retail catalogue (IP8's additions; its items from IP3's table), the Santa hat (`RetailShop.santa_description` on the live hat's row), the skins (`SkinShop.item_description` on row 278) and the extra shells (`ExtraShells`' CharacterDescriptions and gear, then every body and mobility item and the Toaster's hats widened to the Toaster, as `ExtraShells::install` does through the server). Its book follows StarBreakServer's own rules: bundled payloads kept as recorded and found by name and loot clip, an added description needing an unused type and a name, encoded by `StarBreakProtocol` and appended, a replaced one re-encoded in its place. The item definitions it needs are IP3's generated table (`tools/item_catalogue_export`; `item_catalogue_native_verify` fails while the table is stale). It replaces the standalone hub's `data/retail_catalogue.jsonl` recording. Results:
  - The new `research/tools/wire/login_catalogue_wire_check.py` passed: the builder (dumped by the new `game/tools/login_catalogue_export.tscn`) answers 6 characters, 292 items and no errors; its 298 frames are, byte for byte and in order, the ones a fresh Godot hub sends a login; and the standalone's committed recording is the same text.
  - The ten-second boot passed. Both Linux proxies are clean, and the file passes the standalone syntax check. Standalone it needs `extra_shells.cpp`, `hat_shop.cpp`, `skin_shop.cpp`, `retail_shop_record.cpp`, `starbreak_protocol.cpp` and IP8's dependencies.
- **The command model's save and write, engine-free (module IP15).** Every chat command does `read_native`, `before = save_data(false)`, the command, then `write_native(before, ...)` (`retail_commands.gd`). `RetailModel` gains `save_data(state)` (P3's `PlayerSaveData.character`, now generic over how an item is saved: `character_plain` saves a plain model's item fields; the Godot `character` is unchanged on top of the same body) with `_remember_shell_loadout` applied to the state first, and `write_native(state, before, replace_items, names)` (P6's `write_changes` of the changed fields into the state's document, then IP11's rest). `fresh()` gains the members `save_data` reads. A plain model's `shell_storage` is an untyped Array (the model's is `Array[String]`), the same values and JSON. Results:
  - `retail_model_native_verify` now passed 7/7: over 1,500 documents `save_data` of the plain model equals the Godot model's (by value and JSON text), and after a command's changes to the fields `write_changes` writes (EC, UC, hit points, name, admin invulnerability, implant slot, hat, keys, boosts) `write_native` equals the model's, with `replace_items` on and off.
  - P3's `player_save_data_native_verify` 6/6 and `save_code_verify` 229/229 passed on the refactored `character`. The ten-second boot passed. Both Linux proxies are clean, and both files pass the standalone syntax check.
- **A save applied to the command model, engine-free (module IP16).** `RetailModel.apply_save(state, data)` is `RetailCharacter.apply_save_data(data, false)` (`/loadcode`, and the starting profile's grant) on a plain model: the bays at PlayerStats' four around the base call, `_save_readable` (the version and P1's `shape_ok`), P4's plan and its assignments, `_initialize_shell_cosmetics` and `_initialize_shell_boosts`, P4's `apply_boosts`, IP4's item plan made into items (`ItemCatalogue.create_item` / `create_form`, gear its shell cannot use dropped), the Ironclad's and Fabricator's welcomes (their stock kits' base items, their bays), the Home chests and P2's recompute. It answers [loaded, the new state], or null where the script would stop on a type error. With IP12, IP15 and IP16 a no-Godot server has the chat commands' whole model cycle: read, save, apply a save, write. Results:
  - `retail_model_native_verify` passed 8/8: over 1,500 saves (the model's own, from other versions, with the starting profile over them, legacy saves without per-shell loadouts, without the Ironclad and Fabricator joined, other shells) applied to the same state, the plain model loads exactly when the Godot model does (1,371) and ends equal to its members.
  - The ten-second boot passed. Both Linux proxies are clean, and the files pass the standalone syntax check.
- **The chest rolls, engine-free (module IP17, asked for by the main session: the rooms/world and retail-core lanes left these for ItemData).** `scripts/world/mission_chests.gd roll_contents` rolls natively in KillDrops (module 10) but makes its gear through three script Callables that build ItemData (`roll_prototype`, `roll_gear`, `_inferior_only`). KillDrops now takes those as a C++ `ChestFactory` (`roll_chest_contents_with`; the bound `roll_chest_contents` wraps the script's Callables into one, unchanged; `kill_drops.cpp` claimed in LANES.md). The new `ChestRolls` (`native/src/chest_rolls.cpp`) gives it plain makers: each item's fields (`ItemCatalogue.create_item`, IP3) with KillDrops' `roll_gear_modifiers`, drawn from the same RandomNumberGenerator in the same order, so one seed gives the same chest. `roll_contents(rng, rules, drop_tables, implants)` takes the `rules` mission_chests.gd builds for KillDrops, `MissionDrops.ROLL_TABLES` and `IMPLANTS`; `roll_gear`, `roll_prototype` and `inferior_only` are exposed too. mission_chests.gd (the rooms/world lane's) is unchanged: the entry points are for the main session to hand over. Results:
  - The new `game/tools/chest_rolls_native_verify.tscn` passed 2/2: for every mission map (12 families), boss and midboss chests and 60 seeds each, 2,520 chests hold the script's specs in its order, every one of 13,210 gear items equal to its ItemData field for field, and the generator ends in the same state.
  - `mission_drops_verify` 289/289 and `chest_verify` 31/31 passed on the refactored KillDrops; the chest-EC wire check passed; the ten-second boot passed. Both Linux proxies are clean, and both files pass the standalone syntax check.
- **A chest's items, engine-free (module IP18, asked for by the main session).** `retail_game.gd _offer_chest` turns a chest's contents into the ItemProperties of the one CreateLoot each player gets, and `_chest_key_items` adds a boss-kill winner's keys; both read ItemData (`_native_gear`) and EgyPickup nodes (`MissionDrops.make(spec).clip_name()`). The new `ChestItems` (`native/src/chest_items.cpp`) does both on plain data: `chest_items(contents, names, clip_types, steps)` (gear as its fields through IP11's `plain_item`, the Toaster's gear copied, a Super Stat as `{type -1, super}`, every pickup by its loot clip's type) and `key_items(zones, names, clip_types)`, with `pickup_clip(spec)` (EgyPickup's clip tables, copied, and MissionDrops.make's reading of a spec) and `clip_type` (the server catalogue's names, else RetailCatalogue's clip table: IP8's `additions().clips`). With ChestRolls (IP17) the chain from a seed to the ItemProperties sent is engine-free. retail_game.gd is unchanged: the entry points are for the main session to hand over. MEASURED (Godot 4.7.1): GDScript's `int()` takes an int, float, bool, String or StringName and errs on anything else; `String()` takes only a String, StringName or NodePath. Native gives null exactly there. The shop purchase decisions were already native and engine-free (`RetailShop.buy`, `HatShop.buy`, `SkinShop.buy`), so nothing ItemData-bound is left there.
  - The new `game/tools/chest_items_native_verify.tscn` passed 9/9, on a loopback StarBreakServer with the hub's catalogue: the tables equal EgyPickup's; `pickup_clip` equals `clip_name()` over 6,000 specs and over 3,000 odd ones (null exactly at the script's 1,836 errors); `chest_items` equals `_offer_chest`'s loop (word for word, with a RetailCharacter's `native_item` and `RetailCatalogue.clip_type`) over 2,520 chests from every mission map, boss and midboss, with and without the Toaster's gear (32,545 items; the script's contents from `mission_chests.gd roll_contents`, the plain ones from ChestRolls on a twin generator), and over 2,520 more with malformed entries (null exactly at the script's 841 errors); `key_items` equals `_chest_key_items` over 4,000 winners (7,543 keys); the engine-free clip table equals RetailCatalogue's.
  - `mission_drops_verify` 289/289 and the ten-second boot passed. Both Linux proxies are clean, and the file passes the standalone syntax check.
- **Milestone after IP13–IP18.** On the library built at `0c42d8ca`, all 19 required scenes passed with exit 0 and zero script or parse errors (run under `milestone.lock`): the 16 run game verifies, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15 and `mission_drops_verify` 289/289. Logs are in `builds/ip/milestone-4/`.
- **Lane status after IP18 (the main session's third request).** The chest rolls (IP17), `_offer_chest`'s items and `_chest_key_items` (IP18) are engine-free; the shop purchase decisions already were (`RetailShop.buy`, `HatShop.buy`, `SkinShop.buy`), and so were a chest's UC (`ChestLoot.uc_items` / `uc_throws`, `UcExchange.chest_uc_roll`). Left to the callers: the `rules` dict mission_chests.gd builds for KillDrops and the `MissionDrops.ROLL_TABLES` / `IMPLANTS` tables (the rooms/world lane's data, which the standalone needs as data); `_items_for`'s Super Stat by MK (`RetailCatalogue.super_stat_type`, eight lines on IP8's `additions().super`); and `_preset_items` (`admin_commands.gd preset_gear`, out of this lane).
- **The standalone run room's chests (module IP19, asked for by the main session: lane W's run room had none).** The new `native/standalone/server/run_chests.{hpp,cpp}` (`standalone::RunChests`, one per run room) does without Godot what `full_run.gd _maybe_chest`, `mission_chest.gd` and `retail_game.gd`'s chest functions do. It drops the room's chest once when due (`RunRewards.chest_due`/`chest_feet`, the room's bounds, else the first player's feet), rolled as `MissionChests.roll` (IP17's ChestRolls, then KillDrops' second shuffle). It lets it fall (EgyPickup's gravity and fall cap onto the room store's solids, one-way ledges, polygons and terrain objects). Once landed, each playing client gets its own CreateLoot (IP18's ChestItems, a winner's keys, the Cathedral's UC once per account, each Super Stat by the client's MK). A chest of fewer than two items is the server's own: its press box and `chest` art rows, `not_for` per client, and `_open_chest_for` on a press (the opener's sound, lid, and each piece as its own CreateLoot, once per account). The tables are data: `native/standalone/data/run_chests.json`, written by the new `tools/godot_export_run_chests.gd` (`--check` exits 1 when stale; it also requires each of the 19 runs' exported rules, decoded again, to roll exactly what mission_chests.gd rolls over 6 seeds per chest: 228 rolls). The rules, `MissionDrops.ROLL_TABLES`, `IMPLANTS`, the recorded spots, the hub's MissionChests settings, the chest constants and the `chest` clip's states are kept as typed JSON, so int keys and floats survive. `LoginCatalogue::chest_tables()` gives the hub catalogue's name table (StarBreakServer's own) and RetailCatalogue's clip and Super Stat types. PORTED_MODULES gains `chest_rolls`, `chest_items`, `chest_loot`, `new_player_tables` and `retail_character_write`. `session.cpp` is unchanged: wiring it in is the main session's (the interface is in the header). The view it needs from the room (`status`, `defeated[role]`, `early_win`, `map_rect`) is private in RetailRunRoom (lane W's), so the caller hands it over in a `ChestRoomView`.
  - The new `native/standalone/tools/run_chests_check.py` passed. It compares `tools/run_chests_dump` (built by `tools/run_chests_build.sh`) against `tools/godot_run_chests_record.gd`, which runs the real MissionChest drops and places and retail_game.gd's `_offer_chest`, `_objects`, `not_for` and `_open_chest_for` on a stand-in server with two clients in the same generated room. Over the eff_run boss and mid, sc_run boss and etl_run boss rooms (24 chests each: 96 chests, 1,243 items, 283 Deltas, keys for both winners, the Cathedral's UC), these were equal: where and in which frame every chest landed, its contents, its items, and every Delta and row. The exceptions are positions within Godot's 0.08 px physics margin (worst 0.0635 px) and the art's animation position within 4 ms.
  - Known differences: a landed chest rests on the surface here, while Godot's physics leaves up to its safe_margin (0.08 px) above it, so a ymp can be up to 41 mp larger. A chest started inside terrain is pushed straight out here; Godot recovers it partway (the game never starts one there). Not here: the Derelict's floor probe (`MissionChest.find_floor`) and a press's latency boxes (`_press_score`'s span).
  - The ten-second boot passed. `login_catalogue_wire_check` passed again (298 frames byte-identical) on the refactored `LoginCatalogue`. The standalone core builds with the new modules. The Linux proxies are clean, and the files pass the standalone syntax check.
- **The standalone hub's shops and stations (module IP20, asked for by the main session).** The new `native/standalone/server/hub_shops.{hpp,cpp}` (`standalone::HubShops`, one per hub) is retail_game.gd's glue around the native shop rules, without Godot.
  - What it covers:
    - The stands' rows in Eschaton's publication: the eight key pillars (none while the Cathedral is open), the Santa stand, this window's four hat stands and their stock (a new id pair each rotation), the two skin stands and the UC exchange.
    - A press on any of them: `_buy_from_shop`, `_buy_hat`, `_buy_skin`, `_exchange`, `_retail_deposit` (a key spent unless the client's report paid it, the pillar's count, its firework to everyone in Eschaton, the depository's event) and `_key_master_menu`.
    - The key master's `/buy` and the module's window reply (`_key_master_text`); `arrived` (`_ask_key_master_window`).
    - The Home's stations: `_create_shell` and `_use_toaster_station`/`_become_toaster`.
    - `tick`: `_watch_cathedral`'s opening line, the 20-minute window and the close.
    - `fill_all` (/opensc).
  - Each call answers ordered actions (record updates with or without a CreatePlayer, saves, chat lines, chat entries, Deltas, controls, the depository's events for the hub's decor and portals, the Home's presentation).
  - There is no selling: the Godot server has none.
  - Data: `native/standalone/data/hub_shops.json`, written by the new `tools/godot_export_hub_shops.gd` (`--check` exits 1 when stale). It holds the stand and pillar boxes, every hat's stock spot at each hat stand (from real HatStand nodes on the BPB art) and retail_game.gd's constants.
  - The stands' ids are MEASURED from the Godot hub's CreateWorld: pillars 2000004-11, Santa 2000012, hats 2000013/15/17/19 with stock 3000014/16/18/20, skins 2000021-22, UC 2000023. A rotation's new hat stands take the next numbers: INFERRED, not checked against a rotation.
  - PORTED_MODULES gains `fx_rows`, `portal_book` and `portal_rules`. `session.cpp` is unchanged: wiring it in is the main session's (the call order is in the shared notes).
  - The new `native/standalone/tools/hub_shops_check.py` passed both parts.
    - Rows, on the wire: a Godot hub's CreateWorld holds exactly HubShops' 20 stand rows at the same time (the publication's own new-row defaults aside), and no stand row the dump lacks.
    - Presses: `tools/godot_hub_shops_record.gd` runs retail_game.gd's own handlers on a stand-in server, and `tools/hub_shops_dump` replays the same steps. Over 620 seeded steps (seeds 7-11) every action matched in order, a new shell's clock-made charid aside. The steps covered stands bought and refused, hats, skins bought and refunded, the UC exchange, 125 pillar presses with and without keys and paid by the client, the Cathedral opening on its last keys with its line and its end, the key master's list, window and sales near and far, in a faction and not, and both Home stations (old and new clients).
  - The ten-second boot passed. The standalone core and the server build with the new modules. The Linux proxies are clean, and the five files pass the standalone syntax check.
- **The hat shop's stock for the hub scene (IP20 follow-up, asked for by the main session).** The standalone hub now publishes the Eschaton scene's captured rows. Of those, only the hat shop's stock still differed from a live Godot hub: its four stands' `itempurchase` item (2000013/15/17/19) and their loot art's vid and spot (3000014/16/18/20). `HubShops::stock_rows(unix_seconds, &removed)` returns those eight rows as overrides (`{objid: props}`), plus the ids a rotation replaced since the last call. The stock is not random: `HatShop.offers` is a rotation pinned by the time alone. Window k = floor(unix / period), with period 1800 s or `BARSTEAK_HAT_ROTATION_S` (HubShops now reads it as room.gd `_hat_period` does); stand i shows hat (5k + i) mod 8.
  - `hub_shops_check.py` now compares the stock rows too, at HatShop's own window and again with a hub started with `BARSTEAK_HAT_ROTATION_S=37`: both passed against the Godot hub's CreateWorld (different hats in each window). The press steps passed again. The Linux proxies are clean.
- **The standalone run rooms' loot (module IP21, asked for by the main session).** The new `native/standalone/server/run_loot.{hpp,cpp}` sits beside RunChests.
  - **`standalone::RunLoot`** (one per run room):
    - `kill(store, id, reason, rng)` is full_run.gd `_drop_for` for a client's kill in a RetailRunRoom, called before `destroyed()`. RunHandlers' kill plan runs on the room's store (its meta's `most_hitpoints`). A boss's fall answers a `boss_fall` note for RunChests; a regular enemy gets MissionDrops' roll (the Derelict's salvage room rolls twice).
    - `drop_note(note, chests)` is full_run_efc.gd `_lost`/`_drop_at` for a GodotRunRoom's "drop" notes, on the room's own generator (source_seed ^ 0xEFC): the Elite Fungus Cave's drill bats' own rate, the King Native's bundle, the normal Fungus Cave King's chest (into `RunChests::place`), else MissionDrops' roll.
    - `frame(store)`: the pickups not sent yet fall as EgyPickup does (24 x 24, RunChests' fall, now a shared `RunChests::fall_step`).
    - `offer(here, first_mark)` + `take_sends()`: retail_game.gd `_capture_node` and StarBreakServer `spawn_loot`. Each pickup goes out as a one-item CreateLoot to every client playing in the room (x/y truncated to mp, as spawn_loot does; a Super Stat by the first client's MK). A pickup no client was there for waits.
  - **`standalone::LootBook`** (one per hub) holds the loot spots and kit memory lane R's held presses read:
    - `note` and `note_sends` (`_note_loot`; a client chest's pieces at the chest reach; none for an autoapply item, from the new `LoginCatalogue::chest_tables()["autoapply"]`);
    - `loot_spot` (`_loot_near`, for ctx `loot_spot`);
    - `pickup` (RetailPlay settle's `["pickup", body]`);
    - `remember_kit` and `kit_before` (`_remember_kit` and `_kit_before_press`, for ctx `kit`);
    - `watch_drops` (`_watch_drops`: a kit report with fewer of an item is the client's own drop, noted at its feet);
    - `forget`, and `pickup_hold()` (BARSTEAK_PRESS_PICKUP_WAIT).
  - **Native changes:**
    - `KillDrops::roll_mission_with(map, draw, vid, tables)`; `roll_mission` is unchanged on top of it. MEASURED (Godot 4.7.1): GDScript's global `randf()` is one `rand()` as a float over `UINT32_MAX` as a float (compat's `UtilityFunctions::randf`), not a RandomNumberGenerator's `randf()`; `randi()` agrees. (First committed as `rand()/2^32` in double; corrected in the next module after the main session checked it.) The kernel rooms' kill rolls use the global one, so RunLoot draws them that way from the hub's generator.
    - `KillDrops::add_standard_with` and `ChestRolls::add_standard` (mission_chests.gd `_add_standard` on plain gear) for the King's chest.
  - **Data:** `native/standalone/data/run_loot.json`, written by the new `tools/godot_export_run_loot.gd` (`--check`): full_run_efc.gd's drop tables, the fc_run King chest's rules, and retail_game.gd's loot-spot constants.
  - **Not done:** the hub wiring (the main session's). Also:
    - FINDING: the standalone GodotRunRoom's fc_run floor4 drop note after many kills carries a swarmer position 3 px from Godot's (frame 234 in the check's settings); its store matches without kills.
  - **Checks:**
    - The new `native/standalone/tools/run_loot_check.py` passed in 7 rooms (eff_run entry and mid, etl_run and est_run entry, efc_run floor4 and floor6, fc_run floor6). It compares `tools/run_loot_dump` (`tools/run_loot_build.sh`) against `tools/godot_run_loot_record.gd`: the real FullRun and full_run_efc drops, retail_game.gd's capture, `spawn_loot` and `_loot_spots`, on a stand-in server with two clients. Over 256 kills, every pickup sent (type, xmp, ymp, in order) was equal, and so were the King Native chest's CreateLoots and the clients' loot spots. Over 280 scripted kit reports through retail_game.gd's own `_watch_drops`, every spot and every `_loot_near` answer was equal.
    - `mission_drops_verify` 289/289 and `chest_rolls_native_verify` 2/2 passed on the refactored KillDrops. `run_chests_check` passed again on the refactored fall, both exports' `--check` are clean, and the ten-second boot passed.
    - The Linux proxies are clean, and the six changed files pass the standalone syntax check.
- **The hub's remaining offers (module IP22, asked for by the main session).**
  - **New file** `native/standalone/server/room_offers.{hpp,cpp}`:
    - `standalone::ToasterDispensers`, one per room:
      - `spot` is `_dispenser_spot`: the floor beside a player, nearest first, clear of the room's other press boxes, through `RunChests::find_floor` (new: MissionChest.find_floor on the store's terrain);
      - `spawn`: objects 6300000 + 2n;
      - `offer` is `_offer_dispensers`: one copy per client per arrival, the add-on's spawner art or the stock clip (ExtraShells.dispenser_art), and the press targets "only" for its holders;
      - `use` is `_use_dispenser`: the Toaster made, then the copy destroyed.
    - `standalone::EschatonLodge` is `_offer_lodge`. It runs only with `BARSTEAK_ESCHATON_WINGS=1`, as in Godot (the standalone hub has no wings).
  - **HubShops additions:**
    - `become_toaster` (shared by the Home station and the dispensers);
    - `derelict_sealed` (`_derelict_sealed_press`: its line and the refund watch, then the refunds at once);
    - `derelict_refunds` (`_derelict_refunds_due`: a STAT_KEY boost of the Unknown key's zone when `take_key_drop` says the client's report gave it up; a watch ends after KEY_PAID_MS or when the client is gone);
    - `lodge()` constants in `hub_shops.json` (re-exported).
  - **Terrain fix:** a terrain object with `shapetype` 1-4 (the Fire Forest's slope tiles) is now its triangle (`WorldRoom.shape_polygon`, as world_object.gd `_refresh_body` builds its body), not its box. This applies to chest and pickup falls and floor probes alike; Godot found no floor on those boxes.
  - **randf:** RunLoot's kill rolls now draw Godot's global `randf()` exactly: `float(rand())/float(UINT32_MAX)` widened, as the main session confirmed (IP21 had `rand()/2^32` in double, which agreed in every recorded kill).
  - **Checks:**
    - The new `native/standalone/tools/room_offers_check.py` passed in eff_run entry and etl_run entry against `tools/godot_room_offers_record.gd`, which runs retail_game.gd's own functions on a stand-in server in the same generated room with Godot's physics.
      - Spots: 96 `_dispenser_spot` probes, found or not and where, equal to 0.001 px (Godot's ray hits carry float noise of about 1e-5 px).
      - Dispensers: 80 steps (arrivals, loading clients, add-on and plain modules, uses by Sparks and others, old clients), every copy, target and action equal.
      - Derelict: 48 steps (10 keys handed back), equal.
      - Lodge: 12 creates, equal.
    - `run_chests_check`, `run_loot_check` and `hub_shops_check` (presses) passed again on the slope fix and the shared `become_toaster`.
    - The `hub_shops` export's `--check` is clean, the ten-second boot passed, and the Linux proxies are clean with the files passing the standalone syntax check.
- **Compat performance: cheaper dictionary lookups (module IP23, asked for by the main session).** No observable behaviour changes; only `compat/src/variant.cpp` and `compat/include/bs_compat/core.hpp` changed (`string.{hpp,cpp}` unchanged).
  - **Each key's hash is kept beside its entry.** EntryList's slot holds the key's VariantKeyHash next to the entry pointer, so a scan by hash reads one contiguous array and compares text only where the hashes are equal. The hash is worked out when a key is added, and again wherever the index is rebuilt (a dictionary's growth past 12 entries, any erase, sort or duplicate).
  - **The index is an open-addressing table** of positions over those stored hashes (linear probing, at most half full), in place of the `unordered_map`. Dictionaries of 12 entries or fewer are still scanned, now by hash first.
  - **A `const char *` key is looked up without building a String.** `Dictionary::has/get/operator[]` take C text directly: djb2 over its bytes (the same hash as `String(const char*)`, which is Latin-1, one code point per byte), then a Latin-1 compare. A missing key falls back to the Variant path, so inserts behave as before.
  - **Entries come from a per-thread free list** (up to 8192 blocks kept), which cuts malloc traffic in the kernel's per-frame dictionaries.
  - **Timing:** `room_profile_bin`, eff_run entry, 1500 frames, best of 5 on a noisy machine. Frame: 2.191 → 1.173 ms. Publication: 0.788 → 0.409 ms.
  - **Memory:** peak RSS over 600 frames grew by about 2% (eff_run 62.3 → 64.8 MB, sc_run 323.0 → 330.2 MB). Storing the hash in a separate array per dictionary had cost +30 MB in sc_run; keeping it in the slot halved that.
  - **Checks:**
    - `compat_selftest` output is identical to Godot's.
    - The new `native/standalone/tools/compat_lookup_check.cpp` (`tools/compat_lookup_build.sh`) passed 1756236/1756236. It checks C-text lookups against Variant lookups, and seeded set/erase/duplicate/sort/merge/clear runs against an ordered-list model compared with VariantKeyEqual.
    - `run_room_check.py --store-frames=600 --player` passed for eff_run entry (32965 store, 68944 published rows) and sc_run entry (7035, 8643). `godot_run_room_check.py` passed for fc_run floor1 (13065, 15678). `world_check.py`: the first 482 frames of 482 identical.
    - The Linux proxies are clean, with `variant.cpp`, `string.cpp`, `compat_lookup_check.cpp` and `run_chests.cpp` passing the standalone syntax check.
    - `hub_soak.py --travel=eff_run,fc_run,sc_run` (4 clients, 40 s) ran clean: mean tick 1.73 ms, two ticks over budget, both while the rooms opened.
- **Chest rules for every chest map (module IP24, asked for by the main session).** `RunChests::drop` returned 0 for a mission such as sc_patriarch: `run_chests.json` had rules for the runs only.
  - **Data:** `tools/godot_export_run_chests.gd` now exports 43 chest maps:
    - the 19 runs;
    - all 24 missions in `WorldMissions.ids()` (WorldHost._victory_chest drops none without a MissionDrops family; every mission has one);
    - Godot's own fight rooms: sc, sc_boss_elite, hive, hive_elite, egy.
    - The rules are stored once in `rule_sets` (40 distinct sets), and each map points at its boss and mid entries. The file shrank from 392 KB to 356 KB.
    - New `victory` table: the chest a non-run map's room drops once won. For a mission this is WorldHost `not chest_mid` (`*_mid`, sc_patriarch, sc_bonesaw and dumb_normal_wave drop the midboss chest). For the fight rooms it is room.gd's and egy_fight.gd's choice.
    - The run maps' rules, spots, families and every other table are unchanged (38 of 38 equal), and the exporter's own re-roll check passed (516 rolls).
  - **RunChests additions:**
    - A map's entries resolve by its own id, else by its base before "@" (every MissionChests and MissionDrops rule reads the base).
    - `has_rules(map)`, `victory(map)` (true for a boss chest, false for a midboss chest, nil for none) and `recorded_spot(map, boss)`.
    - `victory_drop(view, fallen, seed, uc_seed)` is WorldHost._victory_chest: once per room. The chest lands at the recorded spot if there is one; otherwise at `fallen` (the adapter's chest_feet, or the fallen 1000+ HP enemy's feet) if the room's bounds hold it; otherwise at the first player's feet; otherwise at the origin.
  - **FINDING (Godot behaviour, kept):** egy_fight.gd drops the Graveyard fight's chest as map "egy" (the Elite rules, a boss chest, 96 px right of the way out's feet), including in the normal hulk_normal fight. hulk_normal's own WorldHost rules are the regular ones (a different rule set).
  - **Checks:**
    - New `run_chests_check.py --rolls=8` mode (the recorder's `--rolls`, the dump's rolls mode) passed for 49 map ids: the 43 chest maps, three "@" addresses, and three maps with no chest. For each id, Godot's MissionDrops.family, the victory chest and `MissionChest.recorded_spot` for both chests matched. 736 seeded `MissionChests.roll` (8915 specs, 3938 gear pieces with their native records) matched `RunChests::drop` exactly.
    - `run_chests_check` (eff_run boss and mid, sc_run boss, etl_run boss) and `run_loot_check` (eff_run mid, fc_run floor6) passed again. The export's `--check` is clean, the Linux proxies are clean, and a hub_soak with travel ran clean.
- **Every map on the standalone: `native/standalone/tools/all_maps_check.py` (module IP25, asked for by the main session for the deploy decision).**
  - **Targets:** every run in WorldRunState.MAPS with each of its rooms, and every WorldMissions mission that is not a run: 229 map@role targets at seed 12345 (209 run rooms, 20 missions). The list comes from the new `tools/godot_list_map_rooms.gd`, which asks WorldRunState.run_roles.
  - **Per target:**
    - *Hosted:* the dev server (`build/macos-dev/barsteak_server`, `--travel-on-join=map@role`) takes one client into the room. Otherwise the row shows its `RETAIL_RUN_ROOM refused` or `RETAIL_TRAVEL_REFUSED` reason.
    - *World:* a hosted room's CreateWorld is compared with the Godot hub's, captured from the admin Ann's `/map map@role` (a mission: `/map mission`). It compares as run_room_check.py does: world props, LoadPVid art, spawn object, row ids in order, every row.
      - `invultime` is left out where Godot's is 0: the admin's quick switch, which run_room_check's dump takes as `--quick`.
    - *Shoot:* run_kill_check.py's 15 s test, in the same session. It counts the damageable objects at arrival, how many go, how many are damaged and the CreateLoot received, plus any that appear while shooting.
      - Fight rooms (mid, mid_*, *_mid, boss, missions) stand by the first damageable object first, as run_kill_check's `--goto` does. The summary counts them apart, since a kernel boss with a stage minimum needs 60 s or more.
  - **How it runs:** the standalone sessions run beside the Godot captures, with Godot one at a time. Results are cached per target in `builds/ip/all_maps/`, so a rerun resumes. `--md` writes the table.
  - `--godot-shoot` runs the same shoot test on the Godot hub for every room the standalone failed, so a "NO" can be told apart from the test's own limits.
  - **Results (all 229 targets; the table is in the shared notes as `all-maps.md`):**
    - **Hosted: 225.** Refused: egy_run@boss and gy_run@boss (the EGY Dropship arena), hulk_normal and sc_boss_elite.
    - **CreateWorld identical: 224 of 225.** sc_bonesaw differs only in a clock: two sine platforms send `move.sin.pos = 83` ms where Godot sends 0.
    - **Shoot test:** 133 of 152 non-fight rooms and 26 of 54 fight rooms are killable in 15 s. The Godot shoot test agreed in 36 of the 47 rooms the standalone failed; those are bosses with stage minimums, the Cathedral generators and waves.
    - **FINDING (standalone only):** in 11 rooms Godot loses every damageable object to the same input and the standalone loses few or none:
      - every Graveyard run room it hosts: egy_run and gy_run entry, hall, green, purple and yellow (e.g. egy_run hall 0 of 26 against Godot's 26 of 26);
      - est_run canopy1 (0 of 43 against 43 of 43).
- **Rights, admin commands and --max-per-ip (module IP26, asked for by the main session; the user approved "port both").** Engine-free modules, not wired (session.cpp and main.cpp are the main session's). The hub call list is in the shared notes, `rights-hub-calls.md`.
  - **`server/hub_rights.{hpp,cpp}` (`HubRights`):** retail_social.gd's permissions.
    - Options: --max-clients, --admins, --owner-ips, --owner-accounts, --admin-accounts, --admin-ips, --semi-admins, --owner-passphrase; `take_option` reads them as starbreak_host.gd does.
    - Ranks: `is_owner`, `is_admin`, `is_semi_admin` (with `_semi_keys`: save name, name, the loopback web account or the address).
    - `command_denied`.
    - `/owner`: the OwnerPassphrase digest; 5 wrong tries in 15 minutes lock an address; the claim is saved in owner-claim.json.
    - `/semiadmin`, saved in semi-admins.json; `/announce` and `/broadcast`; `/help` by rank.
    - Name colours: the "ownerid" and "adminid" values and NameHues.due.
    - The stores go beside the factions store.
  - **`server/hub_commands.{hpp,cpp}` (`HubCommands::run`):** retail_game.gd run_text behind the rights, through TextRoute and CommandRules.
    - Answered here: /roomlock, /bot (as Godot without RetailBot: bots stay GDScript), /map and /maps, /lobby, /home, /skin, /quick, /quickserv, /tp, /tphere, /bring, /tpall, /invis, /players.
    - Returned as actions for the hub: travel, teleport, kill, revive all, /scboss, /spawn toaster.
    - The shared command model (AdminCommands: /give, /spawn chest, /heal, /set and the rest) comes back as `["command_model", id, text]`: **not ported**.
  - **`server/ip_limit.{hpp,cpp}` (`IpLimit`):** StarBreakServer::admit, plain_address and report 139.
  - **Data:** `data/rights_tables.json` from the new `tools/godot_export_rights.gd` (`--check`). `owner_passphrase.cpp` was added to PORTED_MODULES.
  - **Env:** SUPERIOR_IMPLANT_ART, DERELICT_PORTAL and DERELICT_TRAP_ART already work through the process environment (compat getenv). ROOM_HOSTS and ROOM_HOST_MAPS can be ignored (the standalone's rooms are threads). WEB_ADMINS is barsteak-web.service's. Only the web bridge reads bans, and it is ported.
  - **Checks:**
    - The new `tools/rights_check.py` (`tools/rights_build.sh`) passed. It holds `tools/rights_dump` against `tools/godot_rights_record.gd`, which runs RetailSocial and retail_game.gd's run_text themselves on a stand-in server (`godot_rights_game.gd` records only the moves).
      - 9 setups: single-client, shared, "*" in --admins and 6 seeded random ones.
      - 272 steps; 167 client verdicts judging 8,851 command lines; 1,029 sends and 78 moves equal.
      - The store files are identical except the claim's time.
      - All names, addresses and accounts are made up, and the passphrase is a test phrase's PBKDF2 digest.
    - The new `tools/ip_limit_check.cpp` passed 37/37 on ip_limit_wire_check's cases.
    - The export's `--check` is clean, and the Linux proxies are clean on the new files.
## port-rooms-world (round 2)

Lane W, branch `claude/port-rooms-world-62cd87` (from `codex-port` at `b602f860`). Owns `game/scripts/room.gd`, `eschaton_map.gd`, `eschaton_decor.gd`, `game/scripts/world/*`, `game/server/room_hosts.gd`, `retail_scene.gd`, `eschaton_wings.gd`, `retail_room.gd`. Classes are registered through `native/src/rooms_world_types.h` (one include and one line under `// port-rooms-world` in `register_types.cpp`). Lane helpers: `native/src/rw_rules.h` (namespace `rw`), a copy of `gds_rules.h`'s rules without `Variant::get_named`, so the modules also pass the standalone syntax check. Logs: `builds/w/logs/` in the worktree (untracked). The library in `game/bin` is never committed.

Commits: this session's permissions refuse `git add` and `git commit`, so each verified module is recorded as a patch with its message in `builds/w/series/` (`NNNN.patch`, `NNNN.msg`; `snap/` holds each module's files). `builds/w/series/apply.sh` makes one commit per module on this branch, in order, in a temporary index (each patch is checked against the files it was made from; the library is never in one).

- **W1 `RoomInteractables`** (`native/src/room_interactables.cpp`): room.gd `_spawn_interactables` as a node-free table, engine-free, for the no-Godot hub.
  - One entry per node or step, in the order they are added: Eschaton's Home pod, the eight key pillars (with what `key_deposit_pillar.gd` setup sets) and their art step, the Elite Hive and Hive portals, the Star Cathedral's portal (or its opening, or the depository shown open), the Elite Graveyard's where it is its own entrance, one portal per ready mission (not `sc_run`, no midboss), the perf chest, the Santa stand, the hat shelf, the skin stands (what `skin_stand.gd` make_all places) and the UC exchange; Home's tunnel; nothing elsewhere. Each has its feet, hover box, prompt, reach, z, a portal's mission fields and art (`portal_set`, `portal_clip`, `closed_clip`), and what entering does.
  - room.gd now builds every one of these nodes from the table (`_build_interactables`, `_add_mission_portal`); the old `_spawn_hive_portal`, `_spawn_hive_elite_portal`, `_spawn_key_pillars`, `_open_star_cathedral`, `_spawn_egy_portal` and `_spawn_world_portals` are gone. The script reference is `_interactables_table_script` and `_sc_portal_entry_script` (`BARSTEAK_GLUE_NATIVE=0`). `_spawn_sc_portal` uses `RoomInteractables.sc_portal`. retail_room.gd's opening override became `_sc_opening_facts` (quiet once played, the opening forced otherwise).
  - For the standalone: `table("eschaton", tables, facts)`; `tables` is room.gd `_interactable_tables()` (constants), `facts` is `_interactable_facts("eschaton")` (the depository's uses, the Cathedral's and the opening's state, each mission portal's `WorldMissions` answers as the script asks them, `SkinShop.skins()`).
  - Known difference (harmless): the depository is read once for the table; before, the pillars and the Cathedral each read `sc_open()` in turn, so a Cathedral expiring between those reads (the same frame) could disagree.
  - Checks: the new `room_interactables_dump` scene dumps the built nodes (every field, child names, signal targets and bound arguments) for Eschaton and Home as `retail_room.gd` before and after its opening played, and as `room.gd` on the server, in single player and with the opening to play: 180 lines, identical before W1 (captured on the unmodified code), after W1 on the native path and with `BARSTEAK_GLUE_NATIVE=0`. The new `room_interactables_native_verify` passed 28/28: the real tables and facts give the same table for 9 maps on both room scripts, the pillar, skin stand, Santa and UC entries match their own scripts, and 12,000 seeded facts (6,216 answered, 5,784 native nulls, each a script error) plus 3,000 Cathedral portals (205 nulls) are identical by `var_to_str`. Boot clean; `gate_rotation_wire_check` PASS (Eschaton's own portals and interact targets, the gates beside them); `elite_key_wire_check` PASS (the Cathedral portal's entry); `linux_check.sh` clean on both proxies and `--standalone`.
- **W2 `RoomTravel`** (`native/src/room_travel.cpp`): room.gd's map and travel rules, engine-free.
  - Ported and in use: `map_music` (a full run's boss room on its boss track), `trip_art` (the fixed rooms' art sets, else the exported map's pvid; the server's LoadPVid for a trip), `portal_destination` (a /quick player's run portal goes to the boss), `_place_player`'s arrival window (`_arrival_seconds`: the teleport's 5 s or the room's own, none in a /quick player's mission rooms), `_death`'s plan (`restart` with /rapid on, `stay` in Eschaton, `evacuate` a worker's mission, else `travel`). The bodies stay as `_map_music_script`, `_trip_art_script` (with `_art_of_script`), `_portal_destination_script`, `_arrival_seconds_script`, `_death_plan_script`.
  - Ported and held to the script, not rerouted (string tests on hot paths): `is_hive_map`, `is_sc_map`, `is_egy_map`, `is_normal_egy_map`, `is_boss_map`, `is_rapid_map`, `is_mission_map`, `is_zone_teleport`, `_keeps`, and WorldRunState's `base_map`, `map_role`, `is_run` (done here so the module needs no other).
  - Checks: `room_travel_native_verify` 5/5 (20,000 seeded maps and rooms with /quick, /rapid and background seeded: music, destination, window, death plan and every predicate identical; `trip_art` on all 114 real maps, 13 art sets; 10,000 seeded map documents' pvid, 3,861 native nulls, each a script error); boot; `home_wing_wire_check` PASS (trips to Home and back, their LoadPVid); `sc_run_game_verify` 22/22 (single-player trips, arrivals and deaths); `linux_check.sh` clean on both proxies and `--standalone`.
- **W3 `EfcFloor`** (`native/src/efc_floor.cpp`): `efc_floor_builder.gd` `build`, an Elite Fungus Cave floor from the recorded map parts and its full-run recipe, engine-free but for Godot's `RandomNumberGenerator` and `hash()`.
  - The same random stream call for call (guests build the floor themselves from the run seed): up to 64 assemblies (entrance, a main path of the basket's mids, the exit, side branches), each transition's outside strip reserved, then the recipe (the parts' objects shifted, a `cave.wall` across every transition nothing joined, a recorded floor's dress, the props seed) and `doors` (the next and back doors' links, floor 8's pit to the boss, a lobby portal home, the arrivals).
  - The script body stays as `_build_script` (`BARSTEAK_GLUE_NATIVE=0`); `doors` is held to the script's. A basket part the native code cannot read is left to the script, and so is a floor that does not assemble in 64 tries (the script's `push_error`).
  - Known difference (harmless): the recipe's `metadata.spawn_footprint_mp` is a new array, not the script's read-only `FOOT` constant.
  - Checks: `efc_floor_native_verify` 5/5 (all 9 roles x 300 seeded run seeds and neighbour roles: 2,700 recipes identical by `var_to_str`, native 7.2 s against the script's 16 s; 3,000 seeded object lists' doors, 582 native nulls each a script error; odd lengths, entrance-only baskets and unknown roles, 9 nulls each a script error, the push_error among them); boot; `efc_run_verify` 5,599/5,599 on the native path and with `BARSTEAK_GLUE_NATIVE=0`; `linux_check.sh` clean on both proxies and `--standalone`.
- **W4 `WorldDecorState`** (`native/src/world_decor_state.cpp`): `world_decor.gd`'s state on a server, engine-free. A headless server (`BpbLibrary.art_free`) builds no scenery: `WorldDecor.build` keeps the decoration, gdv, seed and view and works out the bounds, and that is all it does there. The bounds (`_bounds`: every drawn terrain object's `mp >> 8` rect merged as `Rect2i` into `world_bounds`, the `boundsworld` ones into `player_bounds`; `WorldRoom.player_bounds` falls back on `world_bounds`) are now native, the body stays as `_bounds_script`. The tiles, scatter, edges and fills are client drawing (`WorldTiles`, `ClientPrng` and `ClientAnim` included) and stay in GDScript.
  - Checks: `world_decor_state_native_verify` 3/3 (all 34 exported worlds, 6,464 objects; 6,000 seeded object lists, 768 native nulls, each a script error; Godot's own "Rect2i size is negative" print on a negative merge is not a script error and both paths print it alike); boot; `fc_run_game_verify` 161/161, `eub_run_game_verify` 22/22; `linux_check.sh` clean on both proxies and `--standalone`.
- **W5 `RoomInteractables.fixtures`**: the fixtures `_build_map` adds before a room's art, as a node-free table like W1's: the training dummy (Eschaton's object 101 feet), and Home's eight stash chests (the wing's two after), its four shell bays (the wing's fifth after) and the creation station's four screens. room.gd builds them from the table (`_build_fixtures`, keeping `chests`, `shell_storages` and `shell_stations` in order); `_spawn_training_dummy`, `_spawn_chests` and `_spawn_shell_storages` are gone, and the script reference is `_fixtures_table_script` (`BARSTEAK_GLUE_NATIVE=0`). The nodes' own fields (a chest's hover box, a bay's slot art) stay in their scripts.
  - Checks: `room_interactables_dump` now covers the fixtures and Home with the wing (`retail_room.gd`, `home_wing`): 297 lines, identical before W5 (captured on the code without it), after W5 on the native path and with `BARSTEAK_GLUE_NATIVE=0`. `room_interactables_native_verify` 29/29 (adds 3,000 seeded fixture tables over maps and facts, the native nulls each a script error); boot; `home_wing_wire_check` PASS; `shell_switch_wire_check` PASS (the bays' presses and switches); `linux_check.sh` clean on both proxies and `--standalone`.
- **Milestone after W1-W5** (logs: `builds/w/milestone/`): all 19 scenes pass with 0 script errors (16 `*_run_game_verify`, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289); `door_trigger_wire_check` 20/20 (FAILURES 0); `room_host_wire_check` 27/27 (PASS, 0 failed).
- **W6 `HomeDraws`** (`native/src/home_draws.cpp`): room.gd `scene_draws` for Home, the draw list the Godot renderer draws and the original-client server publishes as Home's art rows (`retail_scene.gd`, `SceneRows`): the backdrop, the starfield tiled over each room interior (`SceneDraws.tile`'s running x and y in doubles), the widened storage room's crops, the wall tiles (vertical walls turned a quarter), the corner pieces and the sloped walls.
  - The script passes Home's constants (`_home_draw_tables`) and what the art holds (`_home_draw_art`: each sprite as [page, atlas region], the interiors from `_room_interior_rects`, the atlas scale). The body is `_home_draws_script(tables, art)` (`BARSTEAK_GLUE_NATIVE=0`); `_home_wing_art` folded into it.
  - MEASURED (Godot 4.7.1): `PackedVector2Array(array)` turns a `Vector2i` into a `Vector2` and any other element into (0, 0) without an error; the native code does the same.
  - Checks: the new `home_draws_dump` (Home on the server's room, without and with the wing: 274 and 289 commands) is identical before W6, after it natively and with `BARSTEAK_GLUE_NATIVE=0`. The new `home_draws_native_verify` passed 4/4 (both real lists, and 3,000 seeded tables and art: 2,908 lists, 598,461 commands identical by `var_to_str`, 92 native nulls each a script error). Boot; `home_wing_wire_check` PASS (Home's art rows on the wire); `scene_rows_native_verify` 6/6; `linux_check.sh` clean on both proxies. The standalone syntax check fails only on `Transform2D` (the compat `Variant` has none), the gap `scene_rows.cpp` has too.
- **W7 `RoomTables`** (`native/src/room_tables.cpp`, generated `native/src/room_tables_data.inc`): room.gd's table dictionaries in C++, so `RoomInteractables`, `RoomTravel`, `RoomRules` and `HomeDraws` run with no script (the no-Godot server): `_interactable_tables`, `_fixture_tables`, `_travel_tables`, `_rule_tables` and `_home_draw_tables` (Home without and with the wing), with what they hold of `eschaton_map.gd` (`RECTS_BY_ID`, the ledges and solids: this lane's port of that file, which has tables only), `key_depository.gd`'s pillars, `world_missions.gd`'s `MISSIONS`, `portal_visuals.gd`'s closed clips and the stands' constants.
  - The new `game/tools/room_tables_export.tscn` writes the file from the scripts (every value's type kept: String and StringName, int and float, Vector2, Rect2, Color; non-integral floats by their exact bits). Rerun it when one of those tables changes; the verifier fails until then.
  - Ported and held to the script, not rerouted: Godot keeps building the tables from its constants (the source of truth); the native copy is for native callers.
  - Checks: `room_tables_native_verify` 12/12 (the generated file equals a fresh export; all six tables equal the scripts' by value and by `var_to_str`, types included; RoomInteractables, RoomTravel on 89 maps, RoomRules' portal feet, arrivals and spawns and HomeDraws answer the same on the native tables as on the scripts'); boot; `linux_check.sh` clean on both proxies and `--standalone`.
- **W8 `RoomGeometry`** (`native/src/room_geometry.cpp`): room.gd's geometry lists for any room, engine-free: `map_bounds`, `_solid_rects`, `_solid_polygons`, `_one_way_rects`, `_one_way_polygons`, `_placeholder_rects`, `map_wall_rects` (Eschaton's solids clipped to its bounds, each once) and `travel_cells`, for the fixed rooms and a ported mission's world room. Its tables are room.gd `_geometry_tables` (now also in W7's generated file: `RoomTables.geometry()`), its facts `_geometry_facts` (the wing, a world room's own lists and bounds).
  - Ported and held to the script, not rerouted: those functions hand out the constants and the world room's own arrays, which a native copy would not be. The reference is `_geometry_script(map_id, tables, facts)`, itself held to the room's own functions.
  - Checks: `room_geometry_native_verify` 3/3 (`_geometry_script` is the room's own eight lists on 600 seeded Rooms of every fixed map, Home with and without the wing, missions with a seeded world room; 6,000 seeded maps and facts on room.gd's and on the native tables, 378 native nulls each a script error); `room_tables_native_verify` 13/13 with the geometry table; boot; `linux_check.sh` clean on both proxies and `--standalone`.
- **W9 `ClientAnimRules`** (`native/src/client_anim_rules.cpp`): `client_anim.gd` and `portal_visuals.gd`'s rules, engine-free: which state of a clip the client shows (the index, `for_pose`, `for_anim`, `for_destroy`, `posev_for`, `full_pose`), and a portal's art (its shut clip, its idle state, its fit to the base portals' box). With W1's table these give the hub's portal art (the 3000000+ rows' clip, state and transform) from the art's state data alone. A clip is passed as its states' rows ([index, name, flags, prev_pose, param, duration_ms]) and `IroncladPose.FALLBACK`.
  - Ported and held to the scripts, not rerouted: they work on the art's own objects and cache by clip.
  - Checks: `client_anim_rules_native_verify` 5/5 (all 2,989 clips of every bundled art set and 71,712 seeded queries: the same index, idle state, `for_pose`, `for_anim` and `for_destroy`; facings -720..720; `closed_clip`; the fit against `PortalVisuals.apply` on 117 portal clip states, 87 fitted); boot; `linux_check.sh` clean on both proxies and `--standalone`.
- **W10 `EschatonDecorState`** (`native/src/eschaton_decor_state.cpp`): `eschaton_decor.gd`'s state, not its drawing, engine-free: the pieces `build` keeps (the captured background scatter it draws and every placed object: set, vid, state, place, parallax, z, flip, phase), what `set_object_vid` does to them (the pillars' keydrop and keydropdone, the depository's opening and closing; the same vid and state again changes nothing unless restarted), `object_vid`, `object_state`, and the animprops `retail_game.gd` publishes for a piece from the decor's clock. Takes `EschatonMap.SCATTER`/`OBJECTS`, `BACKGROUND_SCATTER_VIDS` and the art's facts (which clips and sprites exist, each state's frames).
  - Ported and held to the script, not rerouted: the script's pieces hold the art's own state objects, which `retail_game.gd` (another lane) reads.
  - Checks: `eschaton_decor_state_native_verify` 5/5 (a built `EschatonDecor`'s 97 pieces equal the native table; 4,000 seeded `set_object_vid` calls with the clock moving: the same answers, `object_vid` and `object_state`, 538 changes, the same pieces after; animprops equal to `retail_game.gd`'s arithmetic over 3,000 cases); boot; `linux_check.sh` clean on both proxies and `--standalone`.
- **W11 exits and completion** (`RoomInteractables.exit_portal`, `RoomTravel.completion`): a boss room's way out to Eschaton (`_spawn_eschaton_exit_portal`: feet, "Enter Eschaton", the 55 x 80 box, reach, z, and its art entry, base `lobbyportal` looping behind it, fitted by `PortalVisuals.apply`) as a table entry, the art placed from it (`_place_exit_portal_art(portal, art)`); and `report_boss_defeated` as a plan of steps (`announce` from a worker's room, `show_derelict`, `score`: the mission's completion once a visit and once a run, `emit`). The run state is still read by the script, where it was. References: `_exit_portal_entry_script`, `_completion_script`; with `BARSTEAK_GLUE_NATIVE=0` the old `_report_boss_defeated_script` body runs. The exit entries' constants joined `_interactable_tables` (and W7's generated file).
  - Checks: the new `room_exits_dump` (the exit portals of the Hive, Cathedral, Graveyard and Eschaton rooms, made directly and as copies, on the server's room and in single player: every field, the art child and what entering does) is identical before W11, after it natively and with `BARSTEAK_GLUE_NATIVE=0`; the W1/W5 and W6 dumps are still identical. `room_interactables_native_verify` 30/30 (2,000 seeded exit portals), `room_travel_native_verify` 6/6 (10,000 seeded completions, 268 native nulls each a script error, every step kind met), `room_tables_native_verify` 13/13; boot; `boss_rapid_verify` 133/133 (every boss room's win, way out, death and /rapid restart); `egy_rapid_portal_verify` 22 checks, 0 failures; `linux_check.sh` clean on both proxies and `--standalone`.
  - A milestone started after W10 was stopped: W11's script edits landed while it ran on W10's library, so its later scenes called a function that library lacked (`vq_run_game_verify`'s one error). Its first 15 scenes had passed; the milestone below reruns everything on W11's library.
- **Milestone after W1-W11** (logs: `builds/w/milestone3/`, on W11's library): all 19 scenes pass with 0 script errors; `door_trigger_wire_check` 20/20 (FAILURES 0); `room_host_wire_check` 27/27 (PASS, 0 failed). The scenes ran before this lane knew of the shared `milestone.lock` (the main session held it); from here builds use `scons -j2` and checks run one at a time.
- **W12 the stands' own fields** (`RoomInteractables.table`): W1's table entries now carry what each Eschaton stand's own `_ready` sets, which the hub's interact rows need: the perf chest's box, DESCRIPTION type 5 and z 150; the Santa stand's box, type 7 and prompt; the hat shelf's current window (`HatShop.offers` asked in the facts, as `hat_shelf.gd` asks it) as its stands with feet, boxes, type 7 and prompts; each skin stand's box, type 7 and prompt; the UC exchange's box and type (`UcExchange.interact_type`). The nodes are still built by their own scripts; these fields describe them.
  - Checks: `room_interactables_native_verify` 31/31 (new: the stands' fields equal what 9 stands built in a real server room set; seeded hat offers, skin rows and UC types, the native nulls each a script error); `room_tables_native_verify` 13/13; the interactables dump is identical on both paths; boot; `hat_shop_wire_check` has one failure on the native and the script path alike, a stale assertion (the EC shop sells the Santa hat alone) that predates the skin stands (152, 155); a second failure in one run under load did not come back when rerun alone; `linux_check.sh` clean on both proxies and `--standalone`.
- **W13 `RunObjects`** (`native/src/run_objects.cpp`): a run room's live objects without nodes, asked for by the main session for the no-Godot server (rebuilding a retail run world from kernel replies). Engine-free (WorldRoomData's `ints` and `with_defaults`), plain inputs. Entry points (all static, the store a Dictionary changed in place):
  - `RunObjects::make_store(keep_removed_reasons)`; `begin(store, fight_objects)` (WorldHost.begin: `WorldRoom.fight_objects`, i.e. `WorldRoomData::partition`'s dynamic objects; static terrain stays out and sparse);
  - `apply_events(store, events, local_ids)`: a reply's events as `ServerGlue.dispatch_run_events` applies them to a WorldHost (create via `run_props`, props with walk-in doors, placed marks and `hp_answer`, destroy, clear_props, move); answers `{handled, created, changed, touched, destroyed, deferred, effects}` (touched: the ids `_friendly_environment` is asked about; destroyed: `[id, props]` for `_note_boss_fall`; effects: sounds, shakes, flashes, titles, announcements, NPC lines, damage numbers; deferred: what dispatch hands its fallback; handled false: an entry that is no Dictionary);
  - `apply_snapshot(store, rows, local_ids, cathedral, replaced, static_ids)`: a reply's snapshot as `ServerGlue.reconcile_run_snapshot` applies it;
  - `create`, `set_props`, `clear_props`, `move_to_mp`, `destroy`, `run_props`: the single steps;
  - `dynamic_ids(store)`: the live ids (the rows that carry `WorldData.CLIENT_DEFAULTS`); `published(store)`: each live object's row as `retail_game.gd` `_object_rows_script` begins it (its props, damageable non-player objects not world-bound, no `interactlabel`). The retail server's own HP bookkeeping (`_refused`, `_hide_hp`, `_floor_max`, `_pool_gated`, `_coop_value`, `_unechoed`) and `_client_law` come after, in `retail_game.gd`'s lane; the store's `meta` keeps what they read (`encounter_hp`, `hp_answers`, `hp_pending`, `placed`, `most_hitpoints`, `hp_known`).
  - Not in it: the motion laws between replies (WorldObjectCore / WorldStepper step them on the nodes), an Ironclad shield's hold of a shot (Godot-only), and the node side (art, bodies, hurtboxes). The live `main`'s new `world_object.gd` `_advance_anim` and `_check_trigger` (snap58) are node stepping this module does not cover.
  - Ported and held to the script, not rerouted: Godot keeps its WorldObjects.
  - Checks: the new `run_objects_native_verify` 3/3: 3,000 seeded kernel replies on six seeded rooms (from 1,167 real objects of six worlds, with walk-in doors, local ids and the retail server's pending credit), applied through `WorldData.glue.dispatch_run_events` on a real WorldHost and to the store, plus 376 snapshots through `reconcile_run_snapshot` (Cathedral runs included): after each one the live ids in order, every object's props, metas, `most_hitpoints`, `hp_known`, the removed reasons, the hooks' ids and fallen objects, the effects, the deferred events and the published rows are identical (2,003 creates, 4,195 prop changes, 868 destroys, 477 deferrals, 23 lists handed back). Boot; `linux_check.sh` clean on both proxies and `--standalone`.
- **W14 `RunObjects::step(store, dt_ms)`**: the store's objects stepped between replies, as `world_object.gd` `_physics_process` steps the data: each lifetime in whole milliseconds with the fraction carried (an object whose lifetime runs out goes with REASON_LIFETIME and is listed in `expired`, for the kernel's own destroy report), each motion law (`_advance_motion` / `_add_time`: `to` with and without dt, `vel` with and without acceleration and caps, `waypoint` looping or not, `elliptical` with angle, radius growth and end, `follow`, `lerp` with centres, `sin`, all `relativeto` another live object), and a clip running out (`_advance_anim`, which the store's animation clock follows from `set_props`). The client's integer math is `client_math.h`'s. Not stepped here: a projectile blocked by terrain, hurting players and triggers (the server's terrain and players).
  - Checks: `run_objects_native_verify` 3/3 again, now with 9,284 steps at 60 Hz and 20 Hz after its 3,000 replies, every law kind generated and 220 lifetimes running out: the real WorldObjects (their own `_advance_motion` and `_advance_anim`, and `_physics_process`'s lifetime lines) and the store stay identical; boot; `linux_check.sh` clean on both proxies and `--standalone`.
- **W15 terrain blocking in the store** (`RunObjects::set_terrain`, `terrain_overlaps`; in `step`): with a room's static terrain (WorldRoom's `solid_rects`, `ledge_rects`, `solid_polygons`, `ledge_polygons`, as `WorldRoomData::partition` makes them), `step` removes a projectile (blocktype 3, or 4 through solids only) that comes into terrain it was not already in, as `world_object.gd` `_check_blocked` with `WorldHost.terrain_overlaps` and `ledge_top` (a one-way platform stops only what comes down onto it), with REASON_BLOCKED, listed in `blocked`; terrain objects (lifts, sloped blocks) count. Without terrain nothing blocks, as a WorldHost without a world room.
  - MEASURED while checking: Godot's `Geometry2D.intersect_polygons` (WorldHost's slope test, WorldStepper's too) works on Clipper2's grid (coordinates times 10^5, rounded): a 3e-6 px sliver of a box over a slope is no overlap there. The store clips on that grid. And WorldHost keeps the terrain objects' broad-phase boxes (grown 32 px) from a physics frame's first query, so a terrain object that snaps more than 32 px later in that frame is not met until the next one; the store keeps them the same way within a step.
  - Checks: `run_objects_native_verify` 3/3 on four seeds (202611229, 7, 991, 31337): real rooms' terrain with seeded slopes, 171-251 shots blocked a seed and 36,000 terrain queries (2,167 meeting a slope) identical to the real WorldHost and `_check_blocked`; boot; `linux_check.sh` clean on both proxies and `--standalone`.
- **W16 `RunObjects::check_triggers(store, players, sweep)`**: the trigger objects' players (`world_object.gd` `_check_trigger`): each live object with `trigger` set against each player's box (`[key, Rect2]` in `NetPlayers.all`'s order, `PlayerHurt.box`), once per entry, answering `[[id, key], ...]` in the order `on_trigger` is called; run after `step`. `sweep` true is the deployed main's rule (snap58, `adf91631`: a box that went straight through the object since the last check, up to 600 px, is in it too: "warping through traps doesn't activate them"); false is this branch's script. The script here is unchanged (codex-port gets snap58's version at the merge).
  - Checks: `run_objects_native_verify` 3/3 on three seeds, players walking, crouching and warping through trigger objects: 225-302 trigger entries a seed identical to `_check_trigger`'s rule, this branch's in even rounds and snap58's (`_swept_through` copied verbatim into the verifier) in odd ones; boot; `linux_check.sh` clean on both proxies and `--standalone`.
- **Milestone after W1-W16** (logs: `builds/w/milestone4/`, under the shared `milestone.lock`, 2 workers): all 19 scenes pass with 0 script errors; `door_trigger_wire_check` 20/20 (FAILURES 0); `room_host_wire_check` 27/27 (PASS, 0 failed).
- **Left in GDScript in lane W, and why** (with what earlier helpers already ported: B1-B8, C1-C8):
  - `room.gd`: node construction and orchestration (`_build_map`'s builders, the fights `_spawn_hive_boss` / `_spawn_sc_boss` / `_spawn_egy_fight` / `_spawn_world_fight` and their `_on_*` callbacks, `_build_world_room`, `_park_map` / `_unpark_map` / `_resume_map` / `_clear_map`, `_present_map` / `_swap_map` / `_arrive` / `_place_player` (their rules are W2's), `rapid_restart`, `_restart_room`, `_restart_egy_round`, `_attach_hive_platforms`, `_add_rect_body` / `_add_polygon_body`), signals and timers (`on_eschaton_event`, `_sync_cathedral`, `_show_key_pillars`, `_play_cathedral_opening`: single player only, a background room returns at once), drawing (`_draw`, `_draw_wall`, `_draw_wall_corners`, `_draw_starfield`, `_tile_starfield`), `_enforce_*` (the local player), `_enter_cathedral` (EliteKey is native; the rest is PlayerStats and travel), `world_portal_at` and the arrival rules (RoomRules, C3). Its decisions are native: interactables, fixtures and exits (W1, W5, W11), travel and completion (W2, W11), geometry (W8), Home's draws (W6), tables (W7).
  - `eschaton_map.gd`: tables only; they are in W7's generated file.
  - `eschaton_decor.gd`: drawing (layers, bands, backdrop, tiles, the blend shader) and its pieces' art objects; the state is W10's.
  - `world/world_decor.gd`, `world_tiles.gd`, `client_prng.gd`, `world_visuals.gd`, `world_title.gd`, `host_warmup.gd`: client drawing and art loading (a headless server builds none of it; the bounds are W4's).
  - `world/client_anim.gd`, `portal_visuals.gd`: ported and held (W9); they work on the art's objects and cache by clip.
  - `world/world_object.gd`, `world_host.gd`: node glue on Godot; their data side (props, defaults, hit-point answers, motion laws, lifetimes, clips ending, terrain blocking, triggers) is also W13-W16's engine-free store, and on Godot WorldObjectCore, WorldStepper and ServerGlue step it. Not ported: `_hurt_players` (the art's rig hit boxes and player nodes; the original client decides those hits itself), art and bodies.
  - `world/generated_run.gd`, `world_run_cache.gd`, `native_run_bridge.gd`, `reference_run_bridge.gd`, `run_prefetch_worker.gd`: processes, workers and node management (the packets are RunPackets, the cache's rules WorldRules).
  - `world/world_run_state.gd`: `_init`'s data loading, `room()` (generator, EfcFloor, WorldData), `move`, `_generate_roles`; the rest is RunRoute / RunRules (B1).
  - `world/mission_chest.gd`, `mission_chests.gd`, `mission_drops.gd`, `secret_pile.gd`, `perf_chest.gd`: nodes and ItemData rolls (`item_data.gd` is the IP lane's); the rolls themselves are KillDrops.
  - `world/hat_shelf.gd`, `hat_stand.gd`, `skin_stand.gd`, `santa_shop.gd`, `uc_exchange_stand.gd`: the stands' nodes; their shops are native (HatShop, SkinShop, RetailShop, UcExchange) and their places are in W1's table.
  - `world/eschaton_state.gd`: `mode` (Net), the save file's reading and writing; the rules are EschatonRules (B7).
  - `world/world_missions.gd`: `ready` and `make_adapter` (ResourceLoader, Net); the look-ups are MissionTable (B8).
  - `world/world_data.gd`, `room_properties.gd`, `world_room.gd`, `mission_adapter.gd`: already native (WorldJson, RoomMetadata, WorldRoomData, MissionEvents).
  - `game/server/room_hosts.gd` (`_start`, `_exit_tree`: processes), `retail_scene.gd` (`draw_commands` walks nodes; `capture`'s cache), `eschaton_wings.gd` (C2), `retail_room.gd` (signals and the transport handover).
- **Standalone run room** (`native/standalone/server/run_room.{hpp,cpp}`, class `standalone::RetailRunRoom`; asked for by the main session, 2026-11-22): one room of a kernel-played full run, generated, played and published with no Godot. Not `RunRoom`: helper B's GDCLASS of that name is in `native/src`.
  - `load_data(path)` once (`native/standalone/data/run_rooms.json`, made by the new `tools/godot_export_run_rooms.gd`, `--check` to compare: the TILES vids WorldRoom's static-terrain test needs, WorldRunState's run lists, RoomProperties' invultime by role, each run's map pvid, retail_game.gd's hit sounds, boss telepads, beacon id and GATE_HP, HpObjectCap's budget). `hosts(map, role)`: the generated runs the kernel plays (not efc_run/fc_run, the Graveyard runs, nor the Fungus Cave and Vanquished fights Godot plays).
  - `open(map, seed, role)`: GeneratedRun's generation kernel (`init_generation`, `generate_room`, `WorldData.ints`; the Forest midboss door), RunRules' generated plan, FullRun's world document, objects and dynamic ids, `WorldRoomData::partition` (static terrain against the exported tile vids), WorldHost.begin into a RunObjects store with its terrain, FullRun.begin (walk-in doors, the Cathedral's server step phase, the AI kernel's `init` + `activate` as NativeRunBridge sends them, `_refresh_links` through RunRules.allows).
  - `create_world(world_id, spawn, quick, population)`: `_travel`'s CreateWorld (`_objects` with `_fresh_rows`, `_cap_hp_objects`, the spawn marker 1999999, `_world_props`); `spawn_feet(entry)` = `destination_spawn`; `art_pvid()` = `_travel`'s LoadPVid.
  - `frame(players)` (60 Hz): FullRun.step (`_poll`: the first snapshot as `RunDriver::snapshot_ops` and the events as `RunDriver::event_ops`, carried out on the store as `FullRun._apply_ops` carries them out on a WorldHost (a snapshot's `set` on the object, `RunObjects::set_object_props`; an event's through the host); a reply RunDriver leaves to the script goes through `RunObjects::apply_snapshot` / `apply_events` (ServerGlue's), counted by `script_fallbacks()`, 0 in every check; `_mark_telepads`, `_reply_done_script`'s flags/defeated/refusing/phase/early win, `_refresh_links`, the win; `RunDriver::step_send` and `step_command`; the won room's re-arm; `_check_boundaries`), then `RunObjects::step`. `player_row(objid, name, state_report)` = `update_native` + `_players`.
  - `publish(population)` (50 ms): `_objects` + `_cap_hp_objects` for a run room: static rows (`PublishRows.static_rows`' kept copies), the live rows with the solo HP bookkeeping (`_pool_gated`, `_gate`, `_ungated_max`, `_floor_max`, `_refusing`, `_unechoed`, `_rearm`) and `_live_law`, `hp_sequences`, the beacon 1999997, the EUB/UB boss telepads, `_hit_sounds`.
  - `damage`, `destroyed`, `interact`, `arrived`: the kernel's feedback and interactions (`on_damage`, `on_native_destroy`, `_on_interact_script`, `player_arrived`); `take_effects` (RunDriver's ops that change no object: sound, shake, flash, title, announce, say, damage), `take_commands` (the kernel's commands: warps), `take_notes` (victory, travel through a link, leave, a boss's fall), `take_removed_reasons`.
  - Not yet: co-op HP (`_coop_*`), the server's own hit credit (`_credit_hit`, `_refused`'s timer), hidden-HP mode, carrying out trips and chests, secret piles, TelepadFx, kernel commands (handed over), the Godot-driven runs. RunDriver builds standalone since the main session's compat `Variant::get_named` / `get_validated_object` (eaceb045) and is in `PORTED_MODULES` now; the room still keeps inline copies of the small FullRun/WorldRunState script rules (helper B's RunRoom/RunRoute build now too and can replace them; RunReply needs `server_glue.h`) (`_dynamic_ids_script`, `_walk_in_doors_script`, `_static_id_script`, `_route_fixtures_script`, `_midboss_exit_door_script`, `_reply_done_script`, `_mark_telepads_script`).
  - RunObjects (W14) gained `begin_frame(store)`: WorldStepper's `skip_frame`, an object made during a physics frame steps from the next (found by the store check: shots made by a reply were a frame ahead). Opt-in: without it `step` is unchanged. And `set_object_props` (WorldObject.set_props alone) for RunDriver's snapshot ops.
  - Checks: `tools/run_room_check.py` (with `tools/run_room_build.sh`, which builds `run_room_dump` against the core library; SConstruct untouched):
    - CreateWorld against the Godot hub's (`run_travel_frames.py --dump`, seed 12345, the admin Ann's /quick arrival): every row, in order, the world props, spawnobj and LoadPVid identical for the entry rooms of all 15 kernel runs (eff, ff, efb, fb, est, st, etl, tl, eub, ub, sc, esc, evq, vq, derelict: 43-657 rows) and for 9 other rooms (`/map <run> <room>`: eff mid and boss, efb, etl, eub, sc and derelict boss, est mid, evq floor2: 21-355 rows).
    - Every room of the 15 runs opens and plays 120 frames standalone with no kernel error (evq/vq mid and boss refused, as Godot plays them).
    - `--store-frames=600 --player` against the new `tools/godot_run_room_record.gd` (Godot's own background Room and WorldHost, the kernel on its thread, a retail player stand-in standing at the spawn, and retail_game.gd's own `_objects` + `_cap_hp_objects` every 3 frames): the store (every live object's props, ids in order) and every publication identical, sampled after the build and every 3 frames: the entry rooms of all 15 runs over 600 frames (11,804-51,905 store rows and 18,291-135,309 published rows a run), 8 mid/boss rooms over 900 frames (eff mid/boss, efb, etl, eub, sc, derelict boss, est mid), and seed 777 (eff, etl, eub; CreateWorld also sc, derelict).
    - All of the above again after the switch to RunDriver's ops, on codex-port ce647479 merged in: the same 15 + 8 rooms identical, frame by frame.
    - `run_objects_native_verify` 3/3; boot clean; `linux_check.sh --standalone` clean (116 files, run_room.cpp and the new PORTED_MODULES lines included; the dump tool too).
  - Added to `PORTED_MODULES`: `run_objects.cpp`, `mb_run_driver.cpp`, `world_decor_state.cpp`, `hp_object_cap.cpp` (the last is retail's, engine-free).
- **Standalone run room, step 2: run instances, trips, the win, messages** (asked for by the main session after the hub wiring, 2026-11-22):
  - `standalone::RetailRun` (`run_room.hpp`): one run instance, as a WorldRunCache holds it for its rooms (retail_room.gd `full_run_cache` with `retail_run_master`): the generation kernel and its recipes (`room(role)`), the AI kernel (launched by the instance's first room with its role, as `reference_bridge`; each room activates its own role; replies go to the room their role names, as `route_run_replies`), the defeated rooms, each room's flags, the Cathedral's progress. `RetailRunRoom::open_in(run, role)` opens a room of an instance (`open(map, seed, role)` still makes a run of its own); each room keeps its own cursor, as each retail room's WorldRunState does. `resumed()` = `FullRun.resumed`.
  - Trips: `FullRun._travel` / `RunHandlers.travel_plan` / `WorldRunState.move`: a used or walked-through link gives the note `{"kind": "travel", "player", "destination": "<run>@<role>@<entry>", "role", "entry", "link"}` (another room of the run), `{"kind": "leave", "player"}` (home / lobby / eschaton, or a won run's portal), or a mission's room (`"mission": true`). `trip_of(link, player)` answers it without moving the cursor.
  - The win: `{"kind": "victory", "exit_id", "portal_feet"}`: `FullRun.exit_id` (the external link, a boss room's lobbyportal, else -2) and, when there is none, where Room._on_world_victory puts its Eschaton portal.
  - Messages, as the retail server sends them (retail_game.gd's sinks): `take_messages()` gives shakes, flashes and titles as the room's Deltas (`_host_shake`, `_host_flash`, `_host_title`), notices to the whole run instance (`_run_announcement`: CHAT_ZONEANNOUNCE, the live "Generator #N" words, the Cathedral's collapse line) and NPC lines to the room (`_mission_speech`: CHAT_ENEMY); `sound_update(objects)` after each publication gives the room's sounds (`_host_sound` + `_flush_host_sounds`: on the object when published, else where it was, once each).
  - The exit-portal difference the hub saw (row 3 `interact` 1 in Godot, 255 in its CreateWorld) is timing, not W11: Godot builds the CreateWorld at the trip (`_travel`, before the room's first reply) and its fifth Delta then sets 255 (MEASURED, eff_run entry: `modifyprops` property 25 = 255); the hub opened the room and stepped it while the client loaded art. Build `create_world` at the trip and send it after the art (header note).
  - Checks: `godot_run_room_record.gd` now builds retail_room.gd rooms, a second room of the same instance (`--second`, `retail_run_master`), the server's 50 ms Cathedral step, a stand-in server under retail_game.gd's own sinks, and tries each link of the first room (FullRun._travel, retail_travel's destinations); `run_room_check.py --store-frames --second` compares both rooms' stores and publications, everything player 1 is sent, and each link's trip. Results, seed 12345:
    - Two rooms of one instance, 900 frames, a player standing in the first: identical stores, publications, sends to the player and link trips for eff boss+mid, efb boss+mid, etl boss+mid, eub boss+room_07_mid, sc boss+gen_0, sc mid_patriarch+gen_1, derelict boss+mid, est mid+boss, sc entry+engine, evq entry+floor1, ub boss+entry (up to 71 sends: object and placed sounds, an NPC line); and eub room_05_wave over 1,800 frames (161 sends with 8 world titles). The trips: the first rooms' 25 links tried, the same answers: the boss and mid rooms' doors shut until the room is won, the entry rooms' 8 trips the same destinations (eff entry 2, sc entry 4, evq entry 2: `<run>@<role>@<entry>`, `eschaton`).
    - Every room of the 15 runs through Godot's `/map <run> <room>`: the CreateWorld identical for all 153 rooms beside the entries (`builds/w/rr/every_room.sh`), the 4 evq/vq mid and boss rooms refused as Godot plays them.
    - Not covered by them (no kill happens with a player standing still): shakes, flashes and notices; their messages are retail_game.gd's sinks line for line.
    - Known gap found by the check: a secret room's loot pile (`metadata.loot`: eub_run@secret, fc_run@secret; FullRun.begin's SecretPile) is Godot's pickups, which retail publishes as loot (`_capture_children` -> `_native_gear`); the standalone room places none yet (the recorder's stand-in server has no `item_type`, so that check reports Godot's script errors).
    - `linux_check.sh --standalone` clean (121 files and the dump tool); the standalone server builds and `run_travel_frames.py --standalone --run=eff_run` still travels into the room.
- **Standalone run room, step 3: the won room's portal, kernel commands, EUB telepads, secret piles** (main session's third assignment, LANES.md "Round 2, third assignments", 2026-11-22):
  - The won room's Eschaton portal: none of the kernel runs needs one. MEASURED (`run_room_dump`'s `exit_id`, all 13 kernel boss rooms): every boss room has its own way out (`FullRun.exit_id`: 179 eff/ff, 204 efb, 299 fb, 124 est/st, 1 etl/tl, 46 eub/ub, 20 sc/esc, 3 derelict), so `Room._on_world_victory` never adds a WorldExitPortal; the victory note's `portal_feet` stays for a room without one. The room's own exit opens through `_refresh_links` as the kernel marks the room defeated (already covered). It matters for the Graveyard (below).
  - Kernel commands (`FullRun._command`, `ServerGlue.dispatch_run_command`): `sc_boss_warp` sends every player of the room to `<run>@boss@default` (travel notes with `"warp": true`; the doors wait until the players arrive, `_boss_warp_pending`, reset by `arrived`); `patriarch_platform` sets the trapdoor's terraintype on the object and, as `retail_game.gd` `_personal_pass` does, sends the called player alone terraintype 0 (`{"scope": "player", "player", "delta"}` messages, reverted when no longer listed); `teleport` is a note (the retail server only moves its stand-in unless `BARSTEAK_NATIVE_TELEPORT=1`).
  - The Underground Base telepads: each eub/ub publication runs `_end_telepad_fx` + `_telepad_presentation` on TelepadFx (helper A3, now in `PORTED_MODULES`): lit pads in the rows, a use's two `dumb.teleportfx` creates and their ends as room messages, the server's one counter and list of flashes; `publish(population, now_ms)` takes the server's clock (default: the room's frames' time). The messages a publication queues go out before it (take_messages after publish).
  - A secret room's pile (`metadata.loot`, once a run: `WorldRunState.unlock("secret_pile")`): `SecretPile.contents` on the room's RNG (source seed ^ run seed ^ 0x5EC): the gear by `ChestRolls::roll_gear` (IP17, now in `PORTED_MODULES`) with `UPPER_ROLL[4]`, the boosts, `KillDrops::pickup_spec` for the rest (MissionDrops.ROLL_TABLES, exported), at `SecretPile.spot`: a `{"kind": "secret_pile", "at", "contents"}` note. The chest's CreateLoot (one per player once it lands, `_offer_chest`) is the hub's chest code.
  - Checks (`run_room_check.py --store-frames`, the recorder now with `ensure_room`'s whole record, retail's `players`, a stand-in server answering `item_type` / `get_stats` / `item_description` / `get_character` so a chest goes out as the real server sends it, `WorldObject.pass_sink` = `_personal_pass`, the trips asked for while rooms play, the pile as built, and `--route=A,B` to walk the player across a telepad): identical stores, publications, sends (CreateLoot aside), trips and piles for the eub entry telepad use (anchors 45 -> 48: 14 sends with the flashes' creates and ends), the Patriarch's trapdoor (sc mid_patriarch + gen_1, 64 sends with its personal terrain delta), the eub secret room's pile (with entry; and room_05_wave + secret), and again for the 11 earlier pairs (eff, efb, etl, eub, sc, derelict boss with a second room; est mid + boss; sc entry + engine; evq entry + floor1; ub boss + entry). The warp and teleport commands did not come up in them (they need generators destroyed / an encounter's move). `linux_check.sh --standalone` clean (133 files + the dump tool); boot clean; the export's `--check` same; `run_travel_frames.py --standalone` travels.
  - `RetailRunRoom::chest_view()` (asked for by the main session for IP's RunChests, `run_chests.hpp`): `ChestRoomView` from FullRun's `_status` (the last reply's), `state.defeated.has(role)`, `_early_win` and `Room.map_bounds`; `player_feet` stays INF (the hub's). `run_room_dump` writes it (`chest_view`).
  - `RetailRunRoom::record()` (asked for by the main session for lane R's RetailPlay): retail_game.gd's room record, shared, for the play loop to credit hits on in place; `record.objects` is the last publication's rows. With it, `_refused` (ServerGlue's line for line): an object with `credited_at` (store meta, on `publish()`'s clock) whose encounter has not taken the credit within REFUSED_MS (500) gets the encounter's hit points back, its `own_credit` dropped, re-armed. Not exercised by the Godot checks (no credit there yet); the stores and publications of eff entry + mid, eub secret + entry and sc mid_patriarch + gen_1 still identical.
  - **Not done: the Graveyard runs (egy_run, gy_run) in the standalone.** Their rooms are Godot AI over the kernel's mechanisms: `full_run_egy.gd` extends EgyFight (`egy_fight.gd` 1,619 lines) and drives the measured EGY enemies, drones, shots, waller and engineers (`egy_enemy.gd` 3,050, `egy_drone.gd` 508, `egy_projectile.gd` 908, `full_run_egy_waller.gd`), hulk_mid's minis (`HulkMidMission`, which lane MA is porting), pickups and barrels, the boss room's ship (`egy_ship.gd` 886) -- ~9,000 lines on nodes and Godot physics (only the steppers `egy_mob_stepper`, `egy_ship_stepper`, `egy_shot_stepper` are native). A port needs an engine-free EgyFight state (the steppers grown into the whole machines, as MB13 did for cave_fsm.gd) and a WorldHost-backed parity harness; then a `RetailRunRoom` host for the Graveyard's local ids (`_local_split`, `_friendly_environment`, the switches/forcefields/boss gate of `_refresh_links`, `egy_actor` commands, the progress in the step command, the won room's portal).
- **Standalone Graveyard runs, step G1: the mobs' physics without the engine** (main session's fourth assignment, LANES.md "fourth assignments", 2026-11-22). The Graveyard's mobs are CharacterBody2D nodes; the standalone needs Godot's own motion for them, not an approximation.
  - `native/src/egy_physics.{h,cpp}` (namespace `egyphys`, engine-free, in `PORTED_MODULES`): Godot 4.7.1's GodotPhysics2D `test_body_motion` (recovery, cast, rest info, one-way rules, moving-platform depth), the SAT solver for rectangles and convex polygons (cast and margin variants, contact generation), `intersect_ray`, `intersect_shape`, and `CharacterBody2D.move_and_slide` (grounded: floor snap, walls, ceilings, platforms), line for line from `~/godot-4.7.1-secure-source` with its float rounding (the engine's `#define`s are double literals, so mixed expressions run in double as there). Kinematic colliders (AnimatableBody2D terrain) take a new place at the space's step, as the server does. `EgyPhysicsProbe` (GDCLASS, `rooms_world_types.h`) exposes it to the verifier.
  - Check: the new `game/tools/egy_physics_native_verify.tscn` builds six Graveyard rooms (egy entry, hall, green, yellow; gy purple, boss) with their real static and kinematic bodies, copies the physics server's shapes into the probe, and drives 24 CharacterBody2Ds per room for 600 frames (runs, jumps, gravity, drop-throughs) with each step mirrored natively. With Godot's broadphase order handed to the probe before each move: PASS 6/6, 86,400 moves (position, velocity, floor/wall/ceiling flags, normals, platform velocity), 172,800 rays and 86,400 shape queries all bit-identical.
  - MEASURED known difference: the broadphase order. Godot culls in its BVH's order, which changes every step (`incremental_optimize` reinserts one item per step over everything in the space) and is not reproduced; the probe culls in the order colliders were added. Order only matters when a body overlaps several colliders at once, because recovery adds contacts one after another. With the probe's own order (`--own-order`), 15 of the 86,400 moves differ, each by at most 0.002 px. A body placed deep inside two blocks can be pushed out on the opposite side (seen once, 11 px, in a spawn inside terrain; the verifier no longer spawns there). In both cases the verifier's trace showed that the swapped order gives Godot's result exactly.
  - Checks: `linux_check.sh` clean on both passes and `--standalone`; boot clean.
- **Standalone Graveyard runs, step G2: the EGY enemies' machines without the engine.**
  - `native/src/egy_mobs.{h,cpp}` (namespace `egymob`, engine-free, in `PORTED_MODULES`): `Mob` is one EgyEnemy (all 13 variants: the five gun lizards, the engineer, both shredders, both loaders, the bomb rover, both wallers' patrol machine) with its members as plain state. Its step and three machines (cover, melee, patrol and the mechs' own cycle, after the attack machine) come from `EgyMobStepper` (already a verified mirror of the script). The parts that stepper handed back to the script are ported from `egy_enemy.gd`: `make`/`_ready`, the wake and the neighbours' wake (in the fight's tree order), an attack's start, `_fire` and its shots (the shotgun's pellets, pending shots on their clip frame), the flames, the drill, the rover's arming and blast, the touch and `net_hurt_boxes`, `take_damage` (`DamageRules.apply_object_armor`), `apply_hit`, a mech's death delay, `die`, the swoop jump, the bay spawn's stand, ledge drops. Same order of random draws. Its body is a G1 `egyphys::Body`; its art is `Art` (BpbSprite's state choice and clock: `play_state_index`, `_process`, `frame_at`, `current_time_ms`; the rover's clip change). What it asks of its fight goes through `egymob::Fight` (target feet, late view, airborne, seeds, normal tier, victory, the touch gate and hurt, shots made, sounds, deaths, the Dropship's ledges).
  - Data: `native/standalone/data/egy_tables.json`, written by the new `native/standalone/tools/godot_export_egy_tables.gd` (`--check` exits 1 when stale): EgyEnemy's whole constant map (126), the EgyArena, EgyFsm and HitFlash constants it uses, EgyProjectile's constants, and the `hulk` clips of every variant, the armed rover and the drones (states with flags, prev pose, param, length, frame times and boxes), in the typed JSON of `godot_export_run_chests.gd` (plus Vector2i and Rect2).
  - Check: the new `game/tools/egy_mobs_native_verify.tscn` (run with `--fixed-fps 60`) builds six Graveyard rooms, places every variant on their floors under a stand-in EgyFight (`tools/egy_mobs_verify_fight.gd`: a scripted target, its 275 ms late view and an airborne flag), seeds them, and steps them as `full_run_egy.gd` does (`EgyEnemy.step` in the fight's order), mirrored natively on a copy of the room's colliders. After every step each mob's position, velocity, floor, facing, pose, action, hit points, both machines' states, cooldown, think phase, art state, clip, clock and loop, bout, climb and mode are compared; also each frame's shots (kind, top-left, velocity) and deaths. Random hits every 23 frames. With Godot's broadphase order: PASS 6/6 over 240 mobs for 2,400 frames (380,389 steps, 624 hits, 182 deaths, 245 shots), all identical. The run covered the shots, throws, flames, drills, tails, mech crouches and dashes, the shredders' wall climbs (all three phases) and leaps, and every machine state except the Dropship's (the ship crouch, swoop jumps, bay spawns and ledge drops need the ship: step G6). The shredders' punch did not come up (the same `begin` with other numbers). With the probe's own order (`--own-order`), 2 of 156 mobs drift by 0.002 px (G1's measured order effect).
  - MEASURED: `full_run_egy.gd` never sets `initial_seed`, so in a live Graveyard run each mob's generator is randomized (`EgyEnemy._ready`). The no-Godot server's mobs cannot match a Godot server's mob for mob in any case; they follow the same rules, and the verifier seeds both sides alike.
  - Checks: `linux_check.sh` clean (both passes, `--standalone` with the new modules); boot clean.
- **Standalone Graveyard runs, step G3 (shots): every EgyProjectile kind without the engine.**
  - `native/src/egy_shots.{h,cpp}` (`egymob::Shot`, engine-free, in `PORTED_MODULES`): `egy_projectile.gd` line for line: a charging shot on its launcher, the lifetime, homing (late view, the small missile's once-a-second check, the turn limit), the rocket's push, the napalm grenade's and napalm's falls, the drone bomb, the flames' speed-up, the grenade's arc, bounces and pulses, the wall rays (one-way ledges only from above), the armed generators' box sweep, the rocket's and napalm grenade's stop short, the drone bomb's stop at the face, napalm sticking to and riding what it lands on, the touch (authored hit boxes, a barrel's blast through `player_blast`), the Ironclad shield's end (`ShieldBlock.taken_at_end` through the fight), children (pulses, bursts, napalm fans, explosions) and `net_bullet`. The shots draw from the script's global generator (`randf_range`, `randf`, `randi_range` in Godot's double and int forms): `egymob::Pcg` is RandomPCG bit for bit, owned by the fight.
  - `egyphys` gained `Space::cast_motion` and `Space::rest_info` (GodotPhysicsDirectSpaceState2D's, for the generators' sweep).
  - Check: `egy_mobs_native_verify` now also steps the fight's shots (`EgyProjectile.step` in the host's order, a snapshot as `full_run_egy.gd` takes it) beside the native ones, reseeding Godot's global generator and the probe's alike before the mob loop and the shot loop (each hit's DamageNumber draws from it too). Every live shot's kind, place, velocity, spent and landed flags, age, art state and clock, rotation and facing compared every frame: PASS 6/6, 28,488 shot steps identical (sgmbullets, sshots and their bursts, smissiles and theirs, bounding grenades with their pulses and blasts, flames, napalm grenades, napalm flying and landed, rover blasts), with the mobs still identical. Not met here: rockets (the rpg scavenger fired none), csbullets, drone bombs, scatter shots and boss missiles (the drones' and the boss's: later steps), and no armed generator stood in these rooms.
  - Checks: `linux_check.sh` clean; boot clean.
- **Standalone Graveyard runs, step G3 (drones): EgyDrone without the engine.**
  - `native/src/egy_drones.{h,cpp}` (`egymob::Drone`, engine-free, in `PORTED_MODULES`): `egy_drone.gd` line for line: made over its feet (an engineer's takes its facing), seeded as the mobs, the fly machine (wait for the target in its launch box on a 150 ms late view, rise, then diagonal and level legs on a 250 ms view, turning at the interior's walls) and the fire machine (sdrone bursts of sgmbullets with their gaps and rests, bdrone bombs on their period), the clip timing, damage at armour 50, the normal tier's hit points, an engineer's death (at once or after the measured lag). EgyDrone's constants are in `egy_tables.json` (`drone`).
  - Fixed on the way (MEASURED): Godot's global `randf()` is `Math::randf()`, one draw over `UINT32_MAX`, not RandomPCG's two-draw `randf`; `egymob::Pcg::math_randf` (the rockets' stop short) now matches (the compat's `UtilityFunctions::randf` already did).
  - Check: `egy_mobs_native_verify` places 8 drones a room (sdrones and bdrones, half of them an engineer's, most on the target's path) and steps them in the fight's order with the mobs; every drone's place, velocity, heading, hit points, both machines, art and fire timers compared each frame; drone hits every 41 frames. PASS 6/6 over 2,400 frames: 396,258 mob steps, 42,396 drone steps and 121,505 shot steps identical (every flight state, the drone bombs and their blasts, rockets, the shredders' punch now met too).
- **Standalone Graveyard runs, steps G4 and G5: a Graveyard room's fight and its publication, hosted by `RetailRunRoom`.**
  - `native/src/egy_room.{h,cpp}` (`egymob::Room`, engine-free, in `PORTED_MODULES`): `full_run_egy.gd` over the parts of EgyFight it uses. It owns the room's mobs, drones and shots and their physics space, built as room.gd and WorldObject build their bodies (the partition's static rects, solid and one-way; the store's terrain objects as kinematic bodies that take a new place at the space's step; MEASURED: no Graveyard room has polygons). It answers the mobs from the room's players (the nearest targetable, late views with each client's view lead, airborne), steps everything in `full_run_egy.gd`'s order, rolls the drops (`_maybe_drop` on the room's drop generator), spawns berserkers out of dead mechs, the engineers' drones (and their replacement times), the wallers' walls through the store, and reports kills to the kernel as feedback.
  - MEASURED (egy_fight.gd, retail_player.gd): a Godot enemy's touch or shot hurts no original client on the server itself (the client decides from the published boxes), so the fight's `hurt_player_in` and `anyone_touching` have no effect here. A retail player never sets `flags`, so `RemotePlayer.is_airborne` is always true for an original client: the shredders' leap rule sees every player airborne.
  - `RetailRunRoom` (`server/run_room.{hpp,cpp}`) now hosts egy_run and gy_run rooms other than the mid (lane MA's) when `egy_tables.json` loads beside `run_rooms.json`: `FullRun._local_split` keeps the enemies out of the kernel's rows; the fight is built after the store, stepped after the room's objects each frame (its art clocks tick after the publication, as BpbSpriteClock does after retail_game.gd's `_process`), its feedback goes into the kernel's step, its drops become notes (`egy_drop`: spec, feet, killer). Player rows may carry `feet`, `airborne`, `targetable`, `view_s`. `egy_room()` gives the fight.
  - G5, the publication: the capture walk's rows for the fight's nodes in its order with `NetCapture.Ids`' small ids: each mob's and drone's hurtbox row (3500000+id: its box, hit points through `_unechoed` and the receiver revisions, removetype, armour, a mech's slow death, the art's hurtbox vid, the mobs' sound prefix), the mobs' touch boxes near players (lane R's `ShotRows`, now in `PORTED_MODULES`), every art row through `CaptureRows::sprite_row` (hit flash, receiver link), every shot's damage boxes and art.
  - Check: `run_room_check.py --store-frames --egy-seed=N --scene-recorder [--player]` against Godot's own Graveyard room (a scene copy of the recorder, `game/tools/run_room_record_scene.gd`, generated by `tools/make_run_room_record_scene.py`: in `-s` mode egy_enemy.gd does not compile, `PlayerStats` missing; `--fixed-fps 60` so Godot's sprite clocks tick once a frame). Both sides seeded alike (the recorder reseeds the populated mobs' `_ready` draws and sets `initial_seed`). egy_run green, seed 12345: with no player, 60 frames, the stores (5,250 rows) and every published row (19,383, the 130 mobs' hurtbox and art rows among them) identical; with a player at the spawn, 240 frames, stores 21,286/21,286 and 77,755 of 78,307 published rows identical, the trip into the hall the same. The 25 rows that differ each start as a drift of at most 4 mp (0.008 px): G1's broadphase order.
  - Not yet (at G5): see G6 below for what followed.
- **Standalone Graveyard runs, step G6: switches, progress, client hits, every room checked.**
  - A Graveyard switch (`recipe.switches`) pressed activates its colour (`RetailRun::activate` = `WorldRunState.activate`: once, yellow only after the mid) and refreshes the links; the kernel's step carries the run's progress (`activated`, `mid_defeated`), as `FullRun._step_command` does for the Graveyard.
  - A client's hit on the fight's hurtbox (`RetailRunRoom::damage` with a 3500000+ id) goes to the mob or drone as `retail_game.gd _credit_hit` gives it to a Godot receiver: `take_damage(fresh, false, 100)` (no armour), the hit receiver noted for its art's flash rule (forgotten after the next walk, as there).
  - Checks (`run_room_check.py --store-frames=120 --egy-seed=4242 --scene-recorder --player`, seed 12345): egy_run entry, hall, purple and yellow PASS, every store row and every published row identical (entry 19,106, hall 6,519, purple 33,055, yellow 10,250 published rows, their mobs among them). With `--egy-hit` (a client's hit after a publication, on both sides): a kill, a partial hit and a 3,000-point hit in the green room come out row for row the same.
  - The normal Graveyard too: gy_run green and entry PASS the same check (16,978 and 17,466 published rows identical).
  - The boss rooms are not hosted: room.gd builds egy_run/gy_run boss as the EGY arena (`decor.build(EGY_ARENA.BOUNDS)`: EgyFight's own Dropship fight, no world room), not a kernel room; `RetailRunRoom::hosts` now refuses them as it refuses the mid (lane MA's).
  - **Not done in the Graveyard runs** (the rest of the fourth assignment): (1) the boss arena: EgyFight's Dropship fight (`egy_fight.gd` ~1,600 lines, `egy_ship.gd` ~900 and its native stepper, `egy_arena.gd` ~700: ship, bays, turrets, swoops, crash) as its own room; (2) the mini-Seekers: the kernel's `egy_actor` commands (`full_run_egy.gd native_actor`, stepped by HulkMidMission's `_step_actors`: lane MA's HulkRoom has them natively) are handed over by `take_commands()` and not played yet; none came up in the 120-frame checks; (3) the drops are notes (`egy_drop`: spec, feet, killer) for the play loop to turn into loot as retail_game.gd does with an EgyPickup (`RetailCatalogue.clip_type`, the Super Stat by MK; IP's RunChests has EgyPickup's fall); (4) death notices for the fight's hurtboxes (retail_game.gd's `bodies` / slow deaths) are the session's, from the rows.
  - For the play loop (session.cpp, the main session's): player rows may add `feet` (the client's feet), `airborne` (default true, as retail players are), `targetable`, `view_s` (retail_game.gd's smoothed `net_view_s`); hits on 3500000+ ids go to `RetailRunRoom::damage`.
- **Kernel bosses' damage (asked by the main session, 2026-11-22): not broken; what the play loop sees is Godot's own rules.** On codex-port's tip (36bd4a53, built in a scratch copy), `run_kill_check.py --goto` with the damage rows traced:
  - The damage rows reach the kernel and it takes them. eff_run mid's goblin master goes 1000, 750, 500, 250, then 1: its stage publishes "never below 1 while the stage waits for its minimum time" and refuses more (`fullrun_forest.cpp`, `status.refusing`). With 60 s of shooting it dies and drops its chest. fb_run's kmite dies within 75 s.
  - tl_run's zomputer and st_run's jungle boss take damage only within their phases, and refuse once a phase's pool is dealt until the phase's time has passed (`fullrun_lab_hard.cpp`, `fullrun_jungle_boss.cpp`: `PHASE_TIME_S`, `PHASE_POOLS`, the boss guard). So the room's `_refused` gives the credited HP back after `REFUSED_MS`, with a gate revision (maxhitpoints 1000 -> 1004), exactly as `retail_game.gd _refused` / `_floor_max` do.
  - The published HP the shooter reads stays at its full value because a solo player's own hits are not echoed back (`_own_credit`, `_unechoed`), and a refusing object keeps its last published HP. Both are line for line with `retail_game.gd _object_rows_script`. `run_kill_check.py`'s "damaged" count reads that published HP, so it cannot see a solo shooter's own damage; "gone" over a whole stage (60 s or more) is the measure.
  - Godot's `FullRun.on_damage` row (`_damage_event_script`) is the same as `RetailRunRoom::damage`'s. `run_room_dump` gained `--credit` (the play loop's own credit before a hit: hit points cut, `credited_at`, `hp_pending`) and `--egy-hit=F:OID:DAMAGE[:PLAYER]` for any object: with them the standalone room shows the same takes and floors.
- **Graveyard extras for the other lanes:**
  - `RetailRun` shares the Graveyard state: `activate`, `activated_colours`, `mid_defeated`, `set_mid_defeated`, `boss_open` (lane MA's mid uses them).
  - `egymob::MiniHost` (`egy_room.h`) for the mini-Seekers: the kernel's `egy_actor` commands, damage and destroyed go to it, and the room steps it after the shots. `run_room.cpp` sets up lane MB's `egymini::EgyMinisHost` (`make_egy_minis`) when `mb_egy_minis_host.h` is in the tree (`__has_include`): its sounds go as the kernel's, its drop-supply notes as notes. It compiles against MB's 7226d098 headers.
  - Shields for lane R's ShieldPlay:
    - `RetailRunRoom::egy_shield_shots()` lists `[oid, {}, alive, {shield, boxes}]` with `oid = 900000000 + shot id`.
    - `egy_shield(actions)` takes `shield_take` (EgyProjectile.shield_hold: art hidden, boxes held) and `shield_end` (`net_bullet_end(END_SHIELD)`, ShieldBlock.play_destroy).
    - `egy_shield_at_end` is asked where a shot ends (`ShieldBlock.taken_at_end`); true holds the shot as a `shield_take` does (no burst) until the hub's `shield_end`. Held shots stay in `egy_shield_shots()` (alive until freed), as ShieldPlay needs (lane R's check of the interface). The hub gives ShieldPlay's `tick` and `taken_at_end` the same physics-frame counter.
  - Checks: egy_run purple's seeded check still PASS (33,055 rows); `linux_check.sh --standalone` clean; boot clean.
  - For a boss fight on a Graveyard room (lane MB/MA's arena): `egymob::Room`'s step pieces (players, histories, target views, engineers, drops, `add_mob` / `add_drone` / `make_shot`) are protected, so a fight can derive from it; `enemy_died` / `drone_died` and the Fight hooks stay virtual. `egyphys::Space::set_layer(id, layer)`: a body's layer now (a ledge going passable).
- **Graveyard rooms' kills on the standalone (main session's bug 2, 2026-11-22): the fight's hurtboxes as the play loop's receivers.** `run_kill_check.py` on egy_run gave 8 of 76 damageable objects gone, gy_run 8 of 56, CreateLoot 0 in both. Two causes, both where the room meets the session:
  - `RetailPlay::store_receivers` rebuilds `record.receivers` from the store after each publication, so the fight's hurtboxes (3500000+, not store objects) were dropped and the play loop never credited a hit on them. Each hurtbox row now leaves a receiver view (`{kind: "godot", key, props: {hitpoints, removetype}, meta, alive, host}`, PlayRules' world-object path: its "damage" action is `RetailRunRoom::damage` = the Godot receiver's `take_damage(fresh, false, 100)`), and the new `RetailRunRoom::egy_receivers()` puts them back: the session calls it right after `store_receivers`. `destroyed` for a hurtbox id is nothing (a Godot receiver dies by its hits, not a world object's removal).
  - The fight's drops (EgyFight._maybe_drop) are `egy_drop` notes (spec, feet, killer); the session turns them into RunLoot pickups (`RunLoot::pickup(spec, feet)`, lane IP's, private now).
  - `set_kill_latency(player, s)`: retail_game.gd's kill latency ((rtt + buffer + 75) / 1000) for a player's hits on the fight (a mech's death delay); without it the mob's own default.
  - Check (with both session lines added in a scratch copy, not kept): `run_kill_check.py` egy_run 76 of 76 gone, CreateLoot 14; gy_run 56 of 56 gone, CreateLoot 10. egy_run purple's seeded check (`--store-frames=120 --egy-seed=4242 --scene-recorder --player`) still PASS; `linux_check.sh --standalone` clean; boot clean.
  - Fixed on the way (found by lane MA's boss-fight verifier, MEASURED in `damage_number.gd setup`): each hit on a Graveyard mob or drone draws one global `randi()` for its damage number (EgyEnemy.apply_hit, EgyDrone.take_damage, before the death; a headless server frees the number in `_ready` without a second setup). `Mob::apply_hit` and `Drone::take_damage` now draw it too, so the shots' global draws after a client hit stay Godot's. (`egy_mobs_native_verify` reseeds the global generator after its hits, so it never saw this.)
  - Bug 1 (kernel bosses at 1000): not a bug, as found before (above). On 75c6ccf9's dev build `run_kill_check.py --goto` eff_run@mid: the goblin master dies within 90 s (1 of 1 gone, CreateLoot 1, its chest dropped); in 20 s it is held at 1 by its stage's minimum time and the shooter's own unechoed credit keeps the published 1000.

## port-missions-b (round 2)

Lane MB (Claude session port-missions-b, 2026-11-22), branch `claude/port-missions-b-648f4b`. Owns `game/scripts/missions/cave_*`, `ice_*`, `dumb_*`, `lab_*`, `full_run.gd`, `sc_bonesaw.gd`, `sc_patriarch.gd`, `boss_guard.gd` and the other `full_run_*` files (LANES.md). New native files are `native/src/mb_*` and `missions_b_types.h` (one include and one line in `register_types.cpp`). Logs are in this worktree's `builds/mb/` (untracked).

Commits: this session's permissions refuse `git commit`, so each verified module is staged as a commit under `builds/mb/series/` (the module's files as they stood when it was verified, and its message). `builds/mb/series/make_commits.sh` makes the commits on this branch in order; run it from the worktree. `game/bin` stays out.

How the standalone missions' controllers are ported (shared by every MB module):
- The live full runs already play their bosses through native kernels (`fullrun_ice.cpp`, `fullrun_dumb*.cpp`, `fullrun_lab_*.cpp`, `fullrun_sc_*.cpp`), but those are ports of r4's Python, with CPython's numbers and draws. The standalone missions (`ice_mid`, `sc_patriarch`... in `WorldMissions.MISSIONS`) run these GDScript controllers, so each MB module is a new native class that follows its controller statement for statement.
- The native controller keeps the script's own state shapes (Dictionaries and Arrays of the same keys and Variant types) and exposes each field as a property of the same name (`MB_FIELD` in `native/src/mb_rules.h`), so the adapters and tools that read `controller.boss`, `ctl.bosses` or `ctl.selected` still work. It draws from the engine's own `RandomNumberGenerator`, so the draws are the script's. In-place writes stay in place and new arrays stay new, so events share what the script's share (Bonesaw's emit does not copy).
- The one outside input of a shape the script can stop on is the players snapshot. The native `set_players` reads every entry first. Where the script would stop on a type error, it changes nothing and calls the script's own body (`<Mission>._players_script`, now a static function taking the controller) on the native object, which fills `players` up to the entry it stops on, as the script does. The verifiers count those calls and require them to equal the script's errors.
- Each adapter picks the native class in `new_controller()` when the library has it and `BARSTEAK_GLUE_NATIVE` is not `0`; the inner `Controller` stays as the reference.
- MEASURED while porting MB2 (2026-11-22): clang fuses a `sin` and a `cos` of one argument into `__sincos_stret`, whose `sin` can differ from libm's in the last bit; GDScript calls them separately. `mb::sin` / `mb::cos` keep the calls apart. `-ffp-contract=off` (SConstruct) keeps the script's rounding elsewhere, and `Vector2.length()` is computed in `float`, as the engine's `real_t` is.

- **MB1 `IceMidController`** (`native/src/mb_ice_mid.cpp`): `ice_mid.gd`, the Elite Frozen Blight's Crossbeast.
  - Ported: the pack's roll (`Pack._generate`: the ledge columns from the seed, the walls, the door and boss placement; `generate` answers null where the base templates lack a key the script reads), its solids, ledges and row runs (`index`), and the whole `Controller` (walk, edge volleys, the three fire seeds and their crosses of fire, row jumps, three 1000-damage stages of at least 10 s each, death, the 50 ms move sync). Script references: `Pack._generate_script`, `_index_script`, the inner `Controller`.
  - Checks: `ice_mid_native_verify` 4/4. 3,000 seeded rolls; 300+ malformed bases are refused exactly where the script errs. 120 seeded fights ran side by side: 93,331 ticks, 373,039 events of all 14 kinds, 118 victories, 3,639 players deferrals for the script's 3,639 errors, fields and RNG state compared every 40 ticks.
- **MB2 `ScBonesawController`** (`native/src/mb_sc_bonesaw.cpp`): `sc_bonesaw.gd`'s `Controller`: the two platforms' moves and dwell, saws round the hall, the cannons' tracking, spirits and lasers, the 40,000 damage and 40 s timer, death. `ray_box` is held to the script's.
  - Checks: `sc_bonesaw_native_verify` 4/4: 20,000 rays; 60 fights with every event kind, all won; players deferrals equal the script's errors.
- **MB3 `ScPatriarchController`** (`native/src/mb_sc_patriarch.cpp`): `sc_patriarch.gd`'s `Controller`: the duellist's pick (through the engine's own `sort_custom` on `str()` keys), abandon and reselect, charge, rocks, acid bombs and their fire, snake rings, the six wall cannons, 10,000 hp, death. `sweep` is held to the script's.
  - Checks: `sc_patriarch_native_verify` 4/4: 20,000 sweeps; 90 duels, 100,132 ticks, 172,655 events of all 15 kinds, each of the four attacks 127+ times, 89 victories; 2,520 players deferrals equal the script's errors.
- Checks for MB1-MB3 together: boot (READY, 0 script or parse errors); `world_native_verify --maps=ice_mid,sc_patriarch,sc_bonesaw` identical on all three maps (1,201 steps each), with the native controllers and again with `BARSTEAK_GLUE_NATIVE=0`; `linux_check.sh` clean on the three files.
- **MB4 `IceBossController`** (`native/src/mb_ice_boss.cpp`): `ice_boss.gd`'s `Controller`, the Elite Frozen Blight boss: the small beast's approach, body and horn stages (charge, jumps, discs and axes, horn waves of mites hatching from eggs), the final horn and walk to the middle, the huge beast's rise, turns, walks shaking spikes down, ledge leaps, fireball volleys and summons, its 4,000-damage stage, death; `ground`, `full_platform` and the mites' and shots' motion. The pack's layout roll stays in the script (it only picks one of r4's layouts). The falling spikes' shuffle is the engine's `Array.shuffle` on the global RNG, as the script's; `full_platform`'s span sort is the engine's `sort_custom`. `center` and `dist` (`Vector2.distance_to`, in `float`) are held to the script's.
  - Checks: `ice_boss_native_verify` 4/4: 20,000 `center`/`dist` cases; 40 fights over the layouts, 111,593 ticks, 1,250,070 events of all 24 kinds, all 40 won; 4,984 players deferrals equal the script's errors; `full_platform` compared 97 times mid-fight. Boot clean; `world_native_verify --maps=ice_boss` identical (1,201 steps, up to 337 objects); `linux_check.sh` clean.
- **MB5 `CaveBossController`** (`native/src/mb_cave_boss.cpp`): `cave_boss.gd`'s `Controller`, the Fungus Cave boss: live in the Elite and normal Fungus Cave runs (nested in `full_run.gd`) and as the standalone mission. Ported: the claw rounds (weak pair draws, enter, idle bob, windup, lunge, return, death and hide), the body's rises and sinks, the fly releases, hives, rollers (`_roller` with `_roller_contact`), acid sprays and pools, damage, native destroys, death. The flies themselves stay the existing `CaveBossKernel`'s (`fly`, `sink_release`, `claw_release`), which the native controller makes and seeds where the script does. The script's r4 flight (no kernel, `-- --no-native`) stays in the script, which is then chosen. `overlap`, `sweep_box` and `_roller_contact` are held to the script's.
  - Checks: `cave_boss_native_verify` 5/5: 20,000 geometry cases; 60 fights on `cave_boss` and `fc_boss` data, 149,982 ticks, 1,103,907 events of all 23 kinds, all 60 won; 5,630 players deferrals equal the script's errors; `chain_positions` compared mid-fight. Boot clean; `fc_run_game_verify` 161/161; `efc_boss_flies_verify` 205/205; `cave_boss_parts_verify` 12/12; `linux_check.sh` clean.
- **Milestone after MB1-MB5** (logs: `builds/mb/milestone1/`, run alone under `milestone.lock`, one scene at a time): all 19 scenes pass with 0 script or parse errors (the 16 `*_run_game_verify` scenes, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289).
- **MB6 `LabHardArenaMotion`, `LabHardTargetLock`** (`native/src/mb_lab_hard_motion.cpp`): `lab_hard.gd`'s `ArenaMotion` and `TargetLock`, asked by the adapter every tick: the arena mirror of every wall, hand and segment (relative links, centred lerps, timed legs, held legs, cycle warning), its leg queue (`schedule`, `cancel`, `retime`, `due`, `projected_position`), and r4's damage target lock. The pack's templates come in at setup; the boss position is the adapter's own Array, shared as the script shares it. `retime`'s and the lock's sorts are the engine's `sort_custom` with the script's comparators.
  - Checks: `lab_hard_motion_native_verify` 4/4: 12 rooms × 6,000 seeded adapter calls on real packs (21,350 legs played), answers and fields compared; 20,000 lock selections with damage history, reach overrides and the same RNG state. Boot clean; `world_native_verify --maps=lab_hard` identical (1,201 steps, up to 286 objects); `linux_check.sh` clean.
- **MB7 `LabHardController`** (`native/src/mb_lab_hard_control.cpp`): `lab_hard.gd`'s `Controller` and every class it drives, one native class per script class with the script's fields as properties, so the adapter's reads (`ctl.machine.index`, `ctl.machine.spec().damage_required`, `ctl.wall_clock.claws`, `ctl.gas.note_wall_pull` ...) are unchanged: `LabHardPhaseSpec`, `LabHardPhaseMachine` (time and damage gates, overflow kept within a tick, the walls' hold), `LabHardPhaseSchedule` (each phase's recorded pattern, looped, with the repeated wall pulls' fresh draws), `LabHardGasScheduler` (the two-arm phase's line gas), `LabHardSpecialGasScheduler` (the last phase's radial gas, rolled once a fight), `LabHardRingBurstClock`, `LabHardWallPullClock`; and the statics (`specs_from_document`, `_bisect_right`, `_sample`, `arm_layout`, `randomised_pull_plan`, `remap_pull_row`, `wall_normal`). The pack comes in as a Dictionary of the fields these read (`LabHardMission.pack_data`); the RNG is the adapter's own; sorts are the engine's `sort_custom` with the script's comparators.
  - Checks: `lab_hard_control_native_verify` 4/4: the statics on 24 packs; 24 seeded fights over the layouts, 227,127 steps fed the adapter's inputs (aim, hits, the wall pulls' live plans reported back to the gas, radial gas and ring clocks, the walls' hold and release, the idle claws), every event list and every field of every part compared; all five phases, line gas, radial gas and death reached.
- **MB8 `LabMidTerrain`, `LabMidController`** (`native/src/mb_lab_mid.cpp`): `lab_mid.gd`'s `Terrain` (support, the zombies' ballistic step with swept walls, one-way floors and ceilings, the seeds' landing, the bullets' walls through the existing `MissionKernel.lab_bullet_hit` where the script uses it) and `Controller` (the shield blocks' damage, seeds and 15 s deaths, attack segments and volleys, the eye's body and phase two).
  - Checks: `lab_mid_native_verify` 4/4: 30,000 terrain bodies; 200 fights (156 won), every event kind.
- **MB9 `DumbWaveController`** (`native/src/mb_dumb_wave.cpp`): `dumb_wave.gd`'s `Controller` for the endless wave room and the normal twenty-wave room: countdown titles, the patterns' batches and growing loop budgets, clears, the normal room's end.
  - Checks: `dumb_wave_native_verify` 2/2: 60 seeded runs on both rooms, up to wave 42, NPCs created and killed as the adapter reports them, `interval`/`quota` for every wave.
- **MB10 `DumbBossController`** (`native/src/mb_dumb_boss.cpp`): `dumb_boss.gd`'s `Controller`: the heavy's death and the curtain, five stages of 15,000 each, descents, grid hops with the eye's lead, laser, drop and lob volleys, recalls, waves, death; `DumbMidMission.motion_position` and `DumbBossMission.boss_eye_frame` ported with it. The room's `_weighted_pick` (on the room's RNG) is called back where the script calls it.
  - MEASURED while porting it: a script's const Dictionary (`B`) is read-only, and its `operator[]` returns one shared slot, so two lookups in one call both read the second value. Values are copied out first (noted in `mb_rules.h`).
  - Checks: `dumb_boss_native_verify` 4/4: 20,000 eye-frame and motion cases; 60 fights, all won, every event kind, both RNGs compared.
- **MB11 `DumbMidController`** (`native/src/mb_dumb_mid.cpp`): `dumb_mid.gd`'s `MidController`, the Bouncing Betty: the blocks' assembly into a square, line or triangle, each formation's motion and attacks (bouncing, drops and rises, pogo hops, the triangle's paths and bomb drops), the shake, the scatter, loose blocks splitting into small ones and minis, the end. `DumbRoom.sweep_contact` and the statics (`formation`, `triangle_path`, `shake_path`) are ported with it; `motion_position` is MB10's. The adapter's factory is `new_mid_controller` (`DumbMidMission` extends `DumbWaveMission`, whose `new_controller` it must not shadow).
  - Checks: `dumb_mid_native_verify` 4/4: 20,000 sweep and path cases; 50 fights on the room's geometry, all four formations, every event kind, 44 completed.
- Checks for MB7-MB11 together: boot clean; `world_native_verify --maps=lab_hard,lab_mid,dumb_wave,dumb_normal_wave,dumb_boss` identical on every map; `linux_check.sh` clean on every lane file (and `--standalone`, 122 files).
- **Room-level parity for every MB controller.** Every lane adapter now also takes the script controller under `-- --no-native` (as `cave_boss.gd` already did), so `world_native_verify`, which runs each map once natively and once with `--no-native`, compares the native and the script controllers inside a real room host (WorldHost, objects, stepper).
  - Checks: `world_native_verify --maps=ice_mid,ice_boss,sc_patriarch,sc_bonesaw,cave_boss,lab_hard,lab_mid,dumb_wave,dumb_normal_wave,dumb_boss,dumb_mid` identical on all 11 maps (1,201 steps each; up to 337 objects), with 0 script errors.
- **MB12 `RunDriver`** (`native/src/mb_run_driver.cpp`): the run room's kernel driver with plain inputs and outputs, for the no-Godot server (asked for by the main session: what to send next for a room, and what a reply changes, as Dictionaries; WorldHost and the nodes stay in the script). Entry points, all static, Variant containers only, no Object:
  - `RunDriver.run_props(raw)`: a kernel object's props as the room keeps them (`FullRun._run_props`: ints, the client's defaults, the hurting volume); equal to the live `ServerGlue.run_props`.
  - `RunDriver.step_command(role, waiting, rows, feedback, interact, progress)`: the step command (`FullRun._step_command_script`); `rows` are `FullRun._players`' player rows (that function reads the nodes and stays in the script); `progress` is the Graveyard's, or null.
  - `RunDriver.step_send(waiting, interval, in_flight)`: `FullRun.step`'s send rule, `[send, waiting after]`.
  - `RunDriver.snapshot_ops(rows, existing, local_ids, replaced, walk_in, static_ids, sc)`: what a reply's `objects` change (`_poll`'s reconcile, now `FullRun._reconcile_script`).
  - `RunDriver.event_ops(events, local_ids, existing)`: what a reply's `events` change (`FullRun._native_event`), keeping `existing` current as its ops would.
  - An op is an Array in the script's call order: `["clear", id, keys]`, `["set", id, values]`, `["create", id, props]`, `["destroy", id(, reason)]`, `["friendly", id]`, `["boss_fall", id]`, `["move", id, x, y, dt]`, `["sound", id, name]`, `["shake", m, d]`, `["flash", s, h, e, c]`, `["title", text, x, y]`, `["announce", text]`, `["say", speaker, text]`, `["damage", id, value]`. `FullRun._apply_ops(ops)` carries them out on WorldHost (the reference applier for native/standalone's own object store).
  - full_run.gd: `_poll`'s inline reconcile moved, unchanged, into `_reconcile_script` (the live path still calls `ServerGlue.reconcile_run_snapshot` first). `_travel` and its plan 3 (the EUB wave telepad side room, main-snap58) are untouched.
  - Not covered here, for the standalone run room: the kernel's replies to `commands` (`ServerGlue.dispatch_run_commands`, node work: warps, the Graveyard AI) and `RunReply` (B4, takes the FullRun object); and `native_run_bridge.gd`'s request JSON text (HELPER_NOTES: the kernel sees JSON's 15-digit floats, sorted and stringified keys).
  - Checks: boot clean; `sc_run_game_verify` 22/22 (and 22/22 with `BARSTEAK_GLUE_NATIVE=0`, the path through `_reconcile_script`), `egy_run_game_verify` 49/49; `run_driver_native_verify` 4/4: 20,000 `run_props`/`step_send` cases; 6,000 seeded replies on a real FullRun over recording hosts, the script's reconcile and `_native_event` against RunDriver's ops through `_apply_ops`, call logs and every object's props equal, every op kind met; 5,000 step commands. `linux_check.sh` clean, and the standalone pass (`--standalone`, 122 files) clean.
- **Milestone after MB1-MB12** (logs: `builds/mb/milestone2/`, under `milestone.lock`, one scene at a time): all 19 scenes pass with 0 script or parse errors (16 `*_run_game_verify`, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289).
- **What stays in GDScript in this lane, and why** (details for continuing: the shared notes' `port-missions-b-notes.md`):
  - The adapters' event-to-WorldHost glue (`apply_extra`, `_action`, `_controller_event`, `_mid_event`, `_handle_event`): host calls; MissionEvents (B6) has the generic part.
  - `dumb_common.gd` (DumbRoom): its robots, shots and lifts are ported in round 3 (MB14); its telepads, doors and `_spawn_npc` stay with the missions' glue.
  - `cave_fsm.gd` (the Fungus Cave runs' enemy machines): ported in round 3 (MB13).
  - `lab_hard.gd` and `lab_mid.gd` at adapter level (bullets, arms, seekers, gas cells, crush walls, zombies, seeds, the bosses' motion): host-coupled, ~2,500 lines.
  - `full_run.gd`: node glue only (`_players`, `_command`, `_warp_to_boss`, `_friendly_environment`, `_apply_refusing`); its logic is native (B1-B8, ServerGlue's run helpers, MB12).
  - `full_run_efc.gd`, `full_run_egy*.gd`, `full_run_friendly.gd`, `full_run_return.gd`: node and physics glue (pickups, chests, EgyFight subclasses).
  - `boss_guard.gd`: two one-line rules, the twin of native `fullrun_boss_guard.h`.
  - Pack and data loading (ice_boss's layout pick, lab_hard's Pack, DumbRoom's `_load_pack`): WorldData glue.
  - For native/standalone: exact sorts and `callable_mp` dispatch are closed in lane files in round 3 (`mb_sort.h`, `mb_hooks.h`); what compat itself needs is listed there.

## port-missions-b (round 3)

Lane MB, after merge 54ffe9fa (MB1-MB12 merged). The two host-coupled simulations listed as remaining in round 2, each as an engine-free core taking plain state and applying its effects through an interface (the host applies each at once, as the script's calls do, so a machine reads back what it wrote); the Godot classes are thin adapters. Commits are staged under `builds/mb/series/` (07+; 01-06 were committed and are kept in `series/done/`).

- **MB13 `CaveFsmNative`, `CaveFsmStore`** (`native/src/mb_cave_fsm.{h,cpp}`, `mb_cave_fsm_store.{h,cpp}`): `cave_fsm.gd`, the Elite and normal Fungus Cave runs' live enemies (every species: drill bats, natives that throw, swarm and walk, munchrooms, lungerooms, worms, shrooms and their lids, spore and darter spawners, energy globes, drip slimes, slimes and their droplets and small slimes, the King Native, shutters), and `full_run_efc.gd`'s driving of them (populate, step, on_damage, on_native_destroy's machine part, spawn, solid_at, ground_at, clear_line).
  - `cavefsm::Room` is engine-free. It asks `cavefsm::World` for the room: existence and props of objects, the terrain under a 0.5 px box (`WorldHost.terrain_overlaps`), whether a player's key is still valid (the Thrower's `is_instance_valid(target.node)`), and its effects (create, set_props, move_to_mp, anim, destroy, and the drop roll for a lost machine).
  - `CaveFsmNative` runs a Room on a WorldHost: terrain through its WorldStepper, effects through its methods, drops back to `full_run_efc.gd _lost` through a Callable. `full_run_efc.gd` picks it when the class exists (BARSTEAK_GLUE_NATIVE=0, `-- --no-native` or `script_only` keep the script machines); `machines` is then empty and `native.machine_view(id)` gives a machine's fields.
  - `cavefsm::StoreRoom` (`CaveFsmStore` in Godot) runs a Room on a RunObjects store (lane W): the standalone server's Fungus Cave rooms. Each effect is applied to the store and recorded in order (`["create", id, props]`, `["set_props", ...]`, `["move", ...]`, `["anim", ...]` (the object's animprops), `["destroy", ...]`, `["drop", id, reason, vid, pos, size, no_drop]` for the host's drop roll); `drain()` hands them over.
  - Checks: `cave_fsm_native_verify` 4/4. 21 recorded floors (14 Elite Fungus Cave floors with the recorded players' tracks, as `tools/efc_replay` replays them, and 7 normal ones with seeded players), each built on a real WorldRoom and WorldHost and run three ways: the script's machines, CaveFsmNative, and CaveFsmStore on a RunObjects store. Seeded hits, client kills of every reason (droplets landing included), spent hit points, and ids the room never made. Host calls (create, set_props, move, anim, destroy: over a million), drops, every machine's state, place and RNG, and the objects' props must be equal; all 24 species ran. Boot clean; `fc_run_game_verify` 161/161, `efc_run_verify` 5,599/5,599, `efc_boss_flies_verify` 205/205; linux_check clean, and the core, its store World and CaveFsmStore build against `native/standalone/compat` (`--standalone`, both passes).
- **MB14 `DumbRoomCore`** (`native/src/mb_dumb_room.{h,cpp}`, `mb_dumb_room_npc.inc`): `dumb_common.gd` (DumbRoom), the Elite Underground Base's shared robots, shots and lifts: `_step_dynamics` (`_step_npcs`, `_step_projectiles`, with each robot's AI (troopers, rocketeers and elite fliers, lights, heavies, snipers, drones), aiming and muzzles, every shot's flight (missiles' turn, rockets on the client's velocity law, bouncing light shots, lobbed munitions), wall sweeps, bursts into shrapnel, explosions and retirement) and `step_elevators`.
  - `dumbroom::Room` is engine-free and works on the script's own rows: an actor is the same Dictionary with the same keys and value types, so the missions' scripts (DumbWaveMission, DumbMidMission, DumbBossMission and their controllers) read and change them as before. It asks `dumbroom::Host` for a static actor's place and applies its effects through it (`_w_create`, `_w_props`, `_w_move`, `_w_sound`, `_anim`, destroy, drop_supply, and the mission's `_controller_npc_died`). `munitions_floor` is a rule number (DumbRoom's, or DumbMidMission's walls rule, `_floor_rule()`). `NPC` is generated from the script's const and checked equal by var_to_str.
  - Godot: DumbRoom's `_step_dynamics`, `_step_projectiles` and `step_elevators` hand over to the core when the class exists (BARSTEAK_GLUE_NATIVE=0, `-- --no-native` or `core_script_only` keep the script's methods). The core reads the room's fields at each call (containers by reference) and writes `_next_id` back, so the scripts' own helpers in between see one state.
  - Checks: `dumb_room_native_verify` 5/5. Every Underground Base room (`dumb_wave`, `dumb_normal_wave`, `dumb_mid`, `dumb_boss`) over seeded room seeds, played twice on a real WorldRoom and WorldHost (script methods, then the core) with the same one to three players (wandering, riding lifts, standing by robots, leaving a while), hits, kills of every reason, telepad uses, stray ids, and 60 Hz and 20 Hz steps: every host call (867,326 over 40 runs) and the room's state at the end (actors, counts, lifts, drones, retired, created, ids, RNG, phase, queue) equal; all 8 robot species ran, and every native run ran the core. Boot clean; `world_native_verify --maps=dumb_wave,dumb_normal_wave,dumb_mid,dumb_boss` identical on all four (native against `--no-native`, which now also takes DumbRoom's script methods), 0 script errors; `eub_run_game_verify` 22/22; linux_check clean, and the core builds against compat (`--standalone`, both passes).
- **Compat gaps, closed in lane files**:
  - `native/src/mb_sort.h`: `mb::sort_custom(array, comparator)` runs Godot's own SortArray (the engine's `Array::sort_custom` algorithm, validating build) over the elements with a C++ comparator: same order for equal keys, and no Callable. Every lane sort uses it now (MB3, MB4, MB6, MB7, MB8; `sc_patriarch`, `ice_boss`, `lab_hard_motion`, `lab_hard_control` and `lab_mid` native verifiers rerun, each 4/4).
  - `native/src/mb_hooks.h`: `mb::method_callable(self, &Class::method)`: callable_mp in Godot, compat's function Callable under BARSTEAK_STANDALONE (LabHardController's `_remap_repeated` hook uses it).
- **What `native/standalone/compat` needs for the lane's cores**: Variant `hash()` equal to Godot's for an `Array` of ints (the cave machines' RNG seeds are `hash([room seed, id])`); `RandomNumberGenerator` with the engine's PCG draws (`randf`, `randf_range` in float, `randi_range`, `seed`, `state`); `Vector2`/`Rect2` math in float (`length`, `from_angle`, `get_center`); `Dictionary::merge` keeping key order; `Array.shuffle` on the global RNG (MB4); godot-cpp's `templates/sort_array.hpp` (used through mb_sort.h). Compat's Callable is enough for the hooks that remain (`players_script` on malformed snapshots, DumbBoss `weighted_pick`, LabHard `map_event`/`available_claws`, the cave drop roll), which the standalone server sets to C++ functions.
- Checks for round 3 together: boot clean (READY, 0 errors); `linux_check.sh` clean on every lane file, and the full `--standalone` pass clean (111 files). The three cores also pass `--standalone` on their own; they are not in `native/standalone/PORTED_MODULES` (CaveFsmStore needs `run_objects.cpp`, lane W's, there first).
- **Next for these rooms to run standalone**: the Underground Base missions' own glue (`dumb_wave.gd`/`dumb_mid.gd`/`dumb_boss.gd`: `_prepare`, the slices, `_controller_event`/`_mid_event`, `_spawn_npc` with `species_props`, telepads, doors; their controllers are MB9-MB11) and a `dumbroom::Host` over a RunObjects store, as `cavefsm::StoreWorld` is; for the Fungus Cave runs, `full_run_efc.gd`'s drop roll (MissionDrops, chests: pickups are nodes).
- **Milestone after round 3** (logs: `builds/mb/milestone3/`, under `milestone.lock`, one scene at a time): all 19 scenes pass with 0 script or parse errors (16 `*_run_game_verify`, among them `fc_run` 161/161; `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289).
- **What stays in GDScript in this lane after round 3, and why**:
  - The Underground Base missions' glue (`dumb_wave.gd`, `dumb_mid.gd`, `dumb_boss.gd`: `_prepare`, the 60 Hz slices and their queue, `_controller_event`/`_mid_event`/the boss's events, `_spawn_batch`/`_spawn_npc` with `species_props`, telepads (they move player nodes and send `Net.send_teleport`), doors, `_command`): the next module for a standalone Underground Base room, on MB14's core and the MB9-MB11 controllers, with a `dumbroom::Host` over a RunObjects store. About 900 lines; the controllers are already native.
  - `full_run_efc.gd`: the drop rolls (MissionDrops and MissionChests make pickup and chest nodes) and `_targets` (`PlayerHurt.box` of player nodes). The standalone server gets each drop as a `["drop", ...]` effect from CaveFsmStore and rolls it itself.
  - `lab_hard.gd` and `lab_mid.gd` at adapter level (bullets, arms, seekers, gas cells, crush walls, zombies, seeds, the bosses' motion): host-coupled, about 2,500 lines; their controllers are native (MB6-MB8).
  - `full_run.gd` node glue, `full_run_egy*.gd`, `full_run_friendly.gd`, `full_run_return.gd`, `boss_guard.gd`, and pack loading: as in round 2.
## port-retail-core (round 2)

Lane R (Claude, 2026-11-22, branch `claude/port-retail-core-6c5244`): the remaining server logic of `retail_game.gd`, `retail_commands.gd`, `retail_social.gd` and `retail_player.gd`, numbered R1, R2, … The built library is not committed (rebuild after merging). Logs are in the worktree's `builds/retail-core/<module>/`.

**Commits.** `git add` / `git commit` are refused in this session by its permission policy, so nothing is committed on the branch yet. Each verified module is kept as a commit-ready snapshot instead: `builds/retail-core/series/rN/` holds every lane file as it was at that module (`files/`), its commit message (`MESSAGE.txt`) and a manifest. `bash builds/retail-core/series/commit_all.sh` (run by someone allowed to commit, in this worktree) makes one commit per module in order. It refuses if HEAD moved from `30920bc5` or anything is staged, never adds `game/bin`, and checks the last state equals the working tree.

- **Interact and sprite rows from node-free tables (module R1).** The new engine-free `CaptureRows` (`native/src/capture_rows.cpp`) makes `_capture_node`'s 2000000+ interact rows (the prompt box, its description and reaction: stash chests, bays, shell and Toaster stations, key pillars, the shop stands, the UC exchange, mission portals with `numused`/`totaluses`/`keyuse`; the press target or walk-in it leaves), a Toaster station's 3000000+ screen row, and the 3000000+ row of a shown sprite (its clip, its transform as `facing`/`rotate`/`shapetype`/`armorpierce`, the hat-stock and shot layers, the hit-flash link to the receiver's 3500000+ hurtbox, and the hurtbox's vid). It reads node-free entries, which `_interact_entry` / `_sprite_entry` make from the nodes:
  - `interact_row(entry, ctx)`, `sprite_row(entry, ctx, record, out)`, `sprite_orientation(...)` (`_sprite_orientation`, written out in float as `Transform2D` does, since its header needs the engine), `wrapf` (Godot's `Math::wrapf`), and `decode_entry` (an entry's JSON form back).
  - `game/tools/capture_table_export.tscn` writes a room's table as JSON (`BARSTEAK_CAPTURE_TABLE=<out.json>`, `BARSTEAK_CAPTURE_ROOM`, default `eschaton`): the hub has 22 entries (the training dummy's art, the Home pod, 8 key pillars, the Santa shop, 4 hat stands and their stock art, 2 skin stands, the UC exchange) and the rows they make. That's what a server without Godot needs for these rows. The dummy's 3500000+ hurtbox stays `ServerGlue.capture_receiver`'s (it reads the credit ledgers).
  - MEASURED on the way (Godot 4.7.1): an attribute-style assignment of a new key (`props.interactreaction = …`, `target.destination = …`) keys it as a StringName, so the native rows and targets do too. `Rect2(x)` takes Rect2 and Rect2i, `Vector2(x)` Vector2 and Vector2i, `Dictionary(x)` only a Dictionary, `Array(x)` an Array or a PackedStringArray.

  The bodies stay as `_interact_rule_script` and `_sprite_rule_script` behind `BARSTEAK_GLUE_NATIVE=0`; a latency trace (`BARSTEAK_LATENCY_TRACE`/`PROBE`) keeps the sprite rule in the script, since it prints the flashes as they happen. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/capture_rows_native_verify.tscn` passed 7/7: 6,000 seeded interact tables and 6,000 sprite tables (malformed values included) are identical to the script's steps over the same tables, records and rows included, and the 445 + 797 native nulls are exactly the script's errors and change nothing; 20,000 `wrapf` values; 4,000 real sprites against `_sprite_orientation` itself; and on live rooms (the hub with open and shut portals, Home, the Hive, kernel and Godot mission rooms, six passes) 240 interactables and 1,092 sprites give the same rows, targets, flash states, hurtbox vids and node metas through the native as through the node rules. Every entry's JSON form decodes to the same entry.
  - Wire checks: the Home wing (chests, bays, the station and the Toaster's screen for a client with the add-on) passed; the portal key race passed with `BARSTEAK_ESCHATON_FIXED_PORTALS=1` (Eschaton's own keyed portal and the key pillars).
  - The Linux proxy is clean, and `capture_rows.cpp` passes the standalone compat syntax check (`linux_check.sh --standalone`).
- **Press rules (module R2).** The new engine-free `PressRules` (`native/src/press_rules.cpp`) decides what a player's input and a press do:
  - `input_plan(hit, blast, homing)`: `_player_input`'s decisions as steps in order (`bay`: the bay-press note; `cancel`: the countdown stopped; then `stop`, `home` or `press`), with the Wildfire's Blast and a Spark's countdown taking the key;
  - `overlap_score` (`Interactable.overlap_score`), `press_score` (`_press_score_script`: the target now or as it was within the press's span), `best_target` (`_resolve_press`'s pick, a dispenser's `only` copy included);
  - `press_action(target, kind, ctx)`: `_resolve_press`'s dispatch (a trip with its gate and whether it takes the run's entrance, `/rapid`'s restart, a bay switch, a new shell, a dispenser, the Toaster station, the key master, the Derelict's seal, a stash, a deposit, the shops, the UC exchange, a world object, a chest, a signal). `kind` is the target node's script (`_node_kind`); R1's capture entries carry it too, so a server without Godot can dispatch a press from its table.

  The script keeps the node work (poses, the Star test, the pickup hold, the handlers); its bodies stay as `_player_input_script`, `_resolve_press_script` (with `_press_dispatch_script`) and `_input_plan_script` behind `BARSTEAK_GLUE_NATIVE=0`. One difference, in an unreachable error case only: a malformed countdown record (`_homing`, which only `_start_homing` writes) used to stop `_player_input` after the bay note; now the reference steps answer and none of them run. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/press_rules_native_verify.tscn` passed 8/8: 6,000 seeded cases per rule (malformed values included) are identical, and every native null is a script error; 20,000 rect pairs for `overlap_score`; twin stand-in games (one native, one script) over 300 sequences of 40 inputs agree on every call in order (5,452 bay notes, 2,297 countdowns cancelled, 2,593 started, 2,292 holds, 591 trips with 165 run entrances, 5 `/rapid` restarts, every handler). R1's verifier still passes 7/7.
  - Wire checks: homing, the Blast block (20 Hz), pickup targets and the shell switch all passed with no script errors.
  - The Linux proxy is clean, and `press_rules.cpp` passes the standalone compat syntax check.
- **The hub side of the room-host links (module R3).** The new engine-free `HubLinks` (`native/src/hub_links.cpp`; it calls `PortalBook`) does the hub's part of handing players to room hosts and back:
  - `relay_state` (`_relay_travel`'s hand-over state: the values only the hub can read in their order, the group entry, a split instance's parts and roles, then the move's extras) and `group_entry_trip` (`_group_entry_trip`);
  - `returned_plan` (`_relay_returned`: the room, the door, an `/invis` or `/quick` typed on the host, a lost host, straight on beside a player another host plays, where to stand);
  - `hub_event` (`_link_event`: parts, run lines forwarded, text, faction requests, chat for all, an instance closed, a wipe marking its portals here, a boss portal shut, `/invis`);
  - `holds_events` (`_sync_remote_holds`: which open portal keeps which host's instance, a split instance held while anyone plays any part), `close_remote` (`_close_remote_instance`), `gone_ids` (`_remote_gone`), `teleport_plan` (`_teleport_remote`) and `parts_events` (`_prepare_parts`' events).

  The script keeps the room-host queries (`room_hosts.gd`, another lane's), the social rights' values (passed through, not ported), the sends and the trips; its bodies stay as `_relay_state_script`, `_group_entry_trip_script`, `_relay_returned_script`, `_link_event_script`, `_sync_remote_holds_script`, `_close_remote_instance_script` and `_teleport_remote_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/hub_links_native_verify.tscn` passed 10/10: 5,000 seeded cases per rule (malformed values included) are identical, books included, and every native null is a script error that changes nothing; twin stand-in hubs (one native, one script) over 250 sequences of 30 steps agree on every call and book (576 hand-overs, 1,860 link events, 749 trips, 115 part preparations, 106 closed instances, 251 remote moves).
  - Wire checks: the room-host check passed 27/27. The room-host tour relayed P1 and P2 into the Elite Graveyard, Strands, Temple, Fungus Cave and Vanquished bosses on hosts (P2 by `/tp` into the same instance), credited their hits there and brought both back; every instance closed with its portal on its host (`RETAIL_PORTAL_CLOSED`, then `RETAIL_HOST_INSTANCE_CLOSED`, in the server log). Its failures are not port differences: `gy` expects `/map gy` to be `hulk_normal` on a host, but `/map gy` has been the normal Graveyard run (`gy_run`, `MAP_NAMES`, 2026-11-21), which its host map list leaves to the hub; its "closes with its portal" step reads the instance number from the last word of `RETAIL_HOST_JOIN`, which has ended in `from <map>` since before this lane, so it waits for `#eschaton` (I stopped it there); the Temple host published 25 Deltas in its 3-second window (40 wanted) while the machine was loaded (load average 5-6, a `SERVER_STALL` in the same log). (A first run of both checks at once failed on a port collision of mine: the room-host check puts its hosts at its port + 100.)
  - The Linux proxy is clean, and `hub_links.cpp` passes the standalone compat syntax check.
- **The room-host side of the links (module R4).** The new engine-free `HostLinks` (`native/src/host_links.cpp`) does a host's part:
  - `joined_plan` (`_host_joined`'s reading of the hand-over: `/quick`, `/invis`, the hub's owner and admin ids as values, the instance, its seed, a split part's count, index, clock and rooms, the portal hold, the door they came through, beside whom, the elite key);
  - `host_event` and `detach_state` (`_host_link_event`: the hub's moves, portal holds, part preparations, run lines, owner and admin ids, teleports);
  - `host_leaves` with `quick_back` (`_host_leaves`, `_quick_back`: whether a trip stays on this host or goes back to the hub, into another part of a split instance, with a `/quick` typed here);
  - `group_probe`, `host_owns`, `role_set`, `instance_check` (`_host_instance_check`: the sessions and instances gone, the last one), `prepare_part_plan` (`_prepare_part`), `world_hz` (`_host_world_hz`, `_hub_world_hz`: 20 Hz while every open mission is a verified one) and `announce_targets` (`_run_announce_in`).

  The bodies stay as `_host_joined_script`, `_host_link_event_script`, `_host_leaves_script`, `_quick_back_script`, `_group_probe_script`, `_host_owns_script`, `_host_instance_check_script` and `_prepare_part_script` behind `BARSTEAK_GLUE_NATIVE=0`. Found on the way: `_quick_back` also forgets the player's `/quick` on this host; the first glue missed that and the twin hosts caught it. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/host_links_native_verify.tscn` passed 14/14: 5,000 seeded cases per rule (malformed values included) are identical, and every native null is a script error that changes nothing; twin stand-in hosts over 250 sequences of 30 steps agree on every call and book (1,249 trips, 802 trips out, 237 hand-backs, 876 rooms prepared, 912 run lines, the world tick).
  - Wire checks: the room-host check passed 27/27 (run on a clone of the tree at this module, `builds/retail-core/tree-r4`).
  - The Linux proxy is clean, and `host_links.cpp` passes the standalone compat syntax check.
- **Held presses (module R5).** The new engine-free `HeldPresses` (`native/src/held_presses.cpp`; it calls `LootPress`) runs the loop around `LootPress`: a press near loot this client was sent waits until its kit report must be in, then counts as the pickup or goes ahead (USER-REPORTED 2026-11-12: a pickup in front of a portal also went through it):
  - `hold` (`_hold_press`'s decision and record), `count_replies` (`_count_held_replies`), `settle_next` (`_settle_held_presses` for the first held press: gone with the room, the pickup, still waiting, or resumed with its span);
  - `drop_due` and `drop_seen` (`_watch_drops`: whose kit report is new, and the items it lost under them).

  The script keeps the server reads (kits, shells, stats), the loot spots' removal, the prints and the presses; its bodies stay as `_hold_press_script`, `_count_held_replies_script`, `_settle_held_presses_script` (its loop body now `_settle_one_script`, shared with the native loop's deferral) and `_watch_drops_script` (with `_watch_drop_script`) behind `BARSTEAK_GLUE_NATIVE=0`. MEASURED on the way: `later.kit = kit` on a press record without `kit` adds a StringName key, so the native does too. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/held_presses_native_verify.tscn` passed 7/7: 5,000 seeded cases per rule (malformed values included) are identical, and every native null is a script error that changes nothing; twin stand-in games over 300 sequences of 40 steps (loot made, presses, state replies, pickups, drops, trips, time passing) agree on every press resolved and every book (652 holds, 199 resumes).
  - Wire checks (on `builds/retail-core/tree-r5`): pickup targets passed; the loot-press check passed except its section B, which needs the Elite Fire Forest portal the current gate rotation does not show (HELPER_NOTES: a stale fixture, the same on the script path).
  - The Linux proxy is clean, and `held_presses.cpp` passes the standalone compat syntax check.
- **A fall, a walk-in exit and going Home (module R6).** The new engine-free `FateRules` (`native/src/fate_rules.cpp`):
  - `death_plan` (`_player_died`: a bot, `/rapid` first, the shared server's lost shell, a room that is no mission, a Spark beside the others still up, or the party falling);
  - `walk_in` and `walk_in_action` (`_walk_in_exits`, `_enter_walk_in`: armed once outside, entered on walking in, `/rapid`'s restart through a boss room's exit);
  - `homing_plan`, `home_window`, `homing_due` (`_start_homing`, `_home_window`, `_finish_homing`: none where the world forbids it, at once in Singleplayer or a safe world or inside the entry window, else the 10 s countdown, 2 s for a Spark; the ones due, the ones that left the room).

  The bodies stay as `_player_died_script`, `_walk_in_exits_script` (with `_walk_in_player_script`), `_enter_walk_in_script`, `_start_homing_script`, `_home_window_script` and `_finish_homing_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/fate_rules_native_verify.tscn` passed 8/8: 5,000 seeded cases per rule (malformed values included) identical, every native null a script error that changes nothing; twin stand-in games over 300 sequences of 40 steps agree on every call and book (725 lost shells, 247 Sparks, 240 restores, 228 parties fallen, 91 `/rapid` restarts, 1,976 trips).
  - Wire checks (on `builds/retail-core/tree-r6`): homing passed; `/rapid` passed with `BARSTEAK_ESCHATON_FIXED_PORTALS=1`.
  - The Linux proxy is clean, and `fate_rules.cpp` passes the standalone compat syntax check.
- **Eschaton's gate books (module R7).** The new engine-free `GateBook` (`native/src/gate_book.cpp`; GateRotation still rotates):
  - `setup_plan` (`_setup_gates`: the slots no fixed box or the Derelict's takes, the gates this server plays with their maps and keys, the slot-only gates, each slot's own gates in the live layout);
  - `gate_targets` (`_publish_gates`' press targets), `portals_due` (`_show_open_portals`' timers), `gates_closing` (`_rotate_gates`: open gates without a portal), `captured_gates` (`_drop_captured_gates`), `slot_portals` (`_free_gate_slot_portals`' choice) and `personal_pass` (`_personal_pass`: the per-client terrain sends, the Patriarch's platforms).

  The script keeps the room reads (`_gate_plan_inputs`), GateRotation, the node frees and the sends; its bodies stay as `_setup_gates_script`, `_gate_targets_script`, `_personal_pass_script`, `_drop_captured_gates_script` and `_free_gate_slot_portals_script` behind `BARSTEAK_GLUE_NATIVE=0`. MEASURED on the way (Godot 4.7.1): `for x in Vector2(...)` iterates, no error; the native follows the script's `any()` lazily (a box that is no rect is read only if reached). Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/gate_book_native_verify.tscn` passed 11/11: 5,000 seeded cases per rule identical, every native null a script error; on the real hub, the native plan from the room equals the script's steps in all 6 modes (the live slots, fixed portals with and without slot-only gates, keys on and off); the hub record's rows and the room's own portals against the gate slots.
  - Wire checks (on `builds/retail-core/tree-r7`): gate rotation (the default original layout) and the Patriarch platforms (`RETAIL_PERSONAL_TERRAIN` for the called player only) passed.
  - The Linux proxy is clean, and `gate_book.cpp` passes the standalone compat syntax check.
- **Lane R milestone (modules R1-R5).** Run on `builds/retail-core/tree-r5` (a clone of `game/` and `research/` at R5): all 19 required scenes passed with zero script or parse errors (the 16 `*_run_game_verify` scenes 22-161 checks each, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289); the independent TCP transport 42/42; the door-trigger scenarios 20/20; the room-host wire check 27/27. Logs are in `builds/retail-core/milestone-r5/`.
- **Where a typed line goes (module R8).** The new engine-free `TextRoute` (`native/src/text_route.cpp`):
  - `text_first` (`_text` before the key master: the Toaster finisher's reserved line, a host's hub commands sent on to the hub, `/set name` on a host), `hub_command` (`_hub_command`) and `chat_targets` (a room line's listeners);
  - `run_route` (`run_text` after the rights: which handler a command goes to, in the script's order, with `_teleport_command` asked between the two halves as before).

  The rights (`RetailSocial.command_denied`), the key master's and social's own tests and every handler stay in the script; `run_text` now dispatches through `_run_route`, whose branches are the old bodies in their order. The references stay as `run_text_script`, `_text_script` and `_hub_command_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/text_route_native_verify.tscn` passed 4/4: 6,000 seeded lines for the command word and hub test, 6,000 rooms for the listeners (malformed included, every native null a script error), and twin stand-in games over 200 sequences of 40 lines that reach every handler alike (4,777 teleport asks, 3,232 shared commands, 1,094 room lines, 352 dispensers, 448 trips, every other route).
  - Wire checks (on `builds/retail-core/tree-r8`): teleport, `/roomlock` and map roles passed.
  - The Linux proxy is clean, and `text_route.cpp` passes the standalone compat syntax check.
- **retail_social.gd's routing and lookups (module R9).** The new engine-free `SocialRoute` (`native/src/social_route.cpp`): `route` (`handle_text`'s reading: the command with its faction aliases and `/faction <word>` forms, and the rest), `online` and `online_prefix` (a player by name, the longest name a line starts with), `name_problem`, `faction_of`, `member_of`, `rank_of`, `remove_member`, `online_members` and `stale_ids` (`_process`' forgotten players). The owner/admin/semi-admin rights stay in the script, out of scope; FactionBook and SocialChat already have the faction commands and tells. The references stay as `_route_script`, `_online_script`, `_online_prefix_script`, `_faction_of_script`, `_member_script`, `_rank_script`, `_remove_script`, `_online_members_script` and `_name_problem_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/social_route_native_verify.tscn` passed 3/3: twin stand-in socials over 5,000 seeded worlds (names, lines, faction books, 2,483 with a record the script stops on) give the same answer for every rule and the same books after a removal; 2,000 seeded books for the stale ids.
  - Wire checks (on `builds/retail-core/tree-r9`, with R8): the owner chat check (room lines, tells, the owner's id) passed 12/12.
  - The Linux proxy is clean, and `social_route.cpp` passes the standalone compat syntax check.
- **retail_player.gd's rules (module R10).** The new engine-free `PlayerPose` (`native/src/player_pose.cpp`): `pose` (`update_native`: a client's reported avatar read into the server's stand-in: size and feet from the mp box, hit points, facing), `damage_gate` (`take_damage`: a shot, an object with its own damage, or an enemy whose touch the client decides is the client's; else the hit goes, a hit under half a point as 0) and `held_due` (`_end_held`: the shots a shield holds that go now). The Ironclad's shield boxes (`_native_shield`) stay in GDScript: they read BPB art states and `IroncladPose`, a file outside this lane; ShieldPass already has the shield tests. The references stay as `update_native_script`, `take_damage_script` and `_end_held_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/player_pose_native_verify.tscn` passed 4/4 on twin real stand-ins: 4,000 seeded avatar reports (280 malformed, every native deferral a script error) leave the same stand-in; 4,000 seeded hits give the same answers and hits sent (424 sent); 1,000 seeded holds end and keep the same shots (798 ended).
  - Wire checks (on `builds/retail-core/tree-r10`): the peer relay check passed.
  - The Linux proxy is clean, and `player_pose.cpp` passes the standalone compat syntax check.
- **Lane R milestone (modules R1-R10).** Run on `builds/retail-core/tree-r10`: all 19 required scenes passed with zero script or parse errors (the same counts as the R1-R5 run), transport 42/42, door triggers 20/20, room hosts 27/27. Logs are in `builds/retail-core/milestone-r10/`.
- **The publication clock (module R11).** The new engine-free `PublishClock` (`native/src/publish_clock.cpp`) runs `_process`'s clock: `window_due` (one publication every 50 ms with half a frame's tolerance, or at once on a kill), `credit` (the whole ms credited, the remainder carried), `peers` (from `get_stats`: every client's world, the rooms someone plays, who plays in the room they are placed in), `gone` (the local players no longer connected), `stagger` (the rooms frozen or played, each one's slot over the window's frames, the rooms published now and those waiting their turn) and `publish_due` (`_publish_due`). The script keeps the frame's work and the publications; its references stay as `_peers_script`, `_publish_rooms_script` (the room loop moved out of `_process`) and `_publish_due_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/publish_clock_native_verify.tscn` passed 4/4: 50,000 seeded frames give the same windows, credits and carried clock bit for bit; 5,000 seeded client lists the same peers (malformed included, every native null a script error); twin stand-in games over 200 sequences of 40 frames publish the same rooms with the same credits in the same order, freeze the same rooms and keep the same slots and waiting rooms (10,442 publications).
  - Wire checks (on `builds/retail-core/tree-r11`): the room hosts' 20 Hz world tick (the Strands and Temple bosses won on a host at 20 Hz) and homing passed.
  - The Linux proxy is clean, and `publish_clock.cpp` passes the standalone compat syntax check.
- **Room-wide calls (module R12).** The new engine-free `RoomCalls` (`native/src/room_calls.cpp`): `fallen` and `revive_answer` (`/revive all`: whom it revives and brings, its answer), `tpall_movers` and `tpall_line` (`/tpall`), `tally_targets` (`_run_announcement`'s listeners: the run's rooms by tally), `room_targets` (`_mission_speech`'s), `zone_complete` (`_boss_defeated`'s total-score boost and ZoneComplete) and `quick_wanted` (`_quick_off`: a login's `/quick`). The references stay as `_revive_all_script`, `_tpall_script` and the old lines beside each call behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/room_calls_native_verify.tscn` passed 6/6: 5,000 seeded cases per value rule (malformed included, every native null a script error); twin stand-in games over 250 sequences of 12 calls give the same calls (3,055 trips, 469 remote moves, 1,779 Deltas, 887 ZoneCompletes, 305 saves, every chat line).
  - Wire checks (on a clone at R12): `/revive all`, `/tpall` with `/invis`, and mission score (the overlay, the order STAT_DEED, callout, STAT_TOTALSCORE) passed.
  - The Linux proxy is clean, and `room_calls.cpp` passes the standalone compat syntax check.
- **Shot and touch rows (module R13).** The new engine-free `ShotRows` (`native/src/shot_rows.cpp`) builds `_capture_node`'s 4000000+ rows: `shot_boxes` (a Godot shot's damage boxes from `net_bullet`: REMOVETYPE bit 2 when a shield removes it, or when an original client's shield holds it and it hurts no one; bit 4 when it ends on its first hurt), `touch_boxes` (a Godot enemy's touch boxes from `net_hurt_boxes`: none unless one is within reach of a player's feet, at most 16) and `box_rows` (the rows, 4000000 + id * 16 + n). The script keeps the node walk and reads `net_bullet` / `net_hurt_boxes`; its bodies stay as `_shot_rows_script` and `_touch_rows_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/shot_rows_native_verify.tscn` passed 3/3: 6,000 seeded shots (513 deferred, 11,260 rows) and 6,000 seeded enemies (365 deferred, 12,196 rows) give the same rows, every native null a script error.
  - Wire checks (on `builds/retail-core/tree-r13`): boss HP on the Hive passed. The Egypt boss-HP run failed the same way with `BARSTEAK_GLUE_NATIVE=0` (the boss was not down within its 200 s limit on either path), so it is no port difference.
  - The Linux proxy is clean, and `shot_rows.cpp` passes the standalone compat syntax check.
- **Travel rules (module R14).** The new engine-free `TravelRules` (`native/src/travel_rules.cpp`) decides `_travel`'s values: `room_key` (`_room_key`: a run's room by map and role, Home by owner, instances), `mentions` (`JSON.stringify(...).contains("\"" + mark)` without the text: keys, values, nesting and packed arrays read as the JSON would write them), `trip_pack` (`_trip_pack`: the art pack covering the room's decoration, scboss for the Cathedral's arena and the zone's -s pack for a secret room), `arrival_spot` (`_arrival_spot`) and `portal_entry` (`_portal_entry`: entering a mission from outside it). `_travel` keeps the room build, the sends and the orchestration; the references stay as `_room_key_script`, `_trip_pack_script`, `_arrival_spot_script` and `_portal_entry_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/travel_rules_native_verify.tscn` passed 6/6: 20,000 seeded cases for each rule (3,124 values mention their mark, 5,072 trips change pack), and every map's own decoration (43 maps) gives the same pack.
  - Wire checks (on `builds/retail-core/tree-r14`): the secret rooms of `efc_run` (floor6) and `eub_run` (room_02_exploration) and the quick arrival (run with `BARSTEAK_ESCHATON_FIXED_PORTALS=1`, which the check's portal positions need) passed.
  - The Linux proxy is clean, and `travel_rules.cpp` passes the standalone compat syntax check.
- **Effect rows (module R15).** The new engine-free `FxRows` (`native/src/fx_rows.cpp`): `firework` (`_send_firework`: a key pillar's firework Delta; the script still rolls the velocity with its RNG), `dispenser_creates` (`_offer_dispensers`: a Toaster dispenser's art and press box) and `host_sounds` (`_flush_host_sounds`: a host's queued sounds as one update, each sound once, none again within 100 ms, on its object or placed). The script keeps the clients it sends to and the books; the references stay as `_send_firework_script`, `_offer_dispensers_script` and `_flush_host_sounds_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/fx_rows_native_verify.tscn` passed 2/2: twin stand-in games over 400 seeded sequences of 10 effects (2,622 fireworks, 2,732 dispenser offers, 2,646 sound flushes; 7,908 Deltas, 1,131 with press targets, 59 malformed queues where the native defers to a script error) send the same Deltas to the same clients and keep the same books.
  - Wire checks (on `builds/retail-core/tree-r15`): the Toaster dispenser and the portal key race (fixed portals) passed.
  - The Linux proxy is clean, and `fx_rows.cpp` passes the standalone compat syntax check.
- **The co-op ledger's books (module R16).** The new engine-free `CoopBook` (`native/src/coop_book.cpp`) runs the co-op ledger GDScript that ServerGlue does not (its object rows keep their own copy of the hit-point helpers): `start` (`_coop_wanted`'s new ledger), `value` (`_coop_value`: the HITPOINTS published for an object, its rises and forced resets, a loss no client dealt relayed to all), `flush` (`_coop_flush`: credited losses into relays and history, held while the object's reset is on its way), `end` (`_coop_end`: forget what is no longer published, `own_credit`, the ledger row), `arrivals`, `published` and `client` (`_coop_client`: a client's view from its reply, going blind). Each answers null, having changed nothing, where the script would stop on a type error or must first read the clients' views (`_coop_low_view`, their metas); the script answers then. The references stay as `_coop_wanted_script`, `_coop_value_script`, `_coop_flush_script`, `_coop_end_script`, `_coop_arrivals_script`, `_coop_published_script` and `_coop_client_script` behind `BARSTEAK_GLUE_NATIVE=0`; with `BARSTEAK_LATENCY_TRACE=1` `_coop_value` keeps the script's (its `LAT_RESYNC` lines). Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/coop_book_native_verify.tscn` passed 2/2: twin stand-in games over 600 seeded sequences of 40 ledger calls (5,791 values with 2,698 drops, 1,947 publication starts, 1,915 ends, 2,019 arrivals, 3,923 client replies with 293 going blind, 3,206 pending credits with holds, 103 trims, 1,946 corruptions, 2,420 script errors alike) leave the same record, client states and answers after every call; the native answered 9,922 of the value / end / client calls and 3,855 flushes itself.
  - Wire checks (`research/tools/perf/kill_delay/coop_damage.py`, two synthetic clients on `egy_run@boss@default`, 60 s, on `builds/retail-core/tree-r16`): native (with the check's latency trace, so `_coop_value` ran the script), native with the trace bypassed on a clone so `value` ran natively, and `BARSTEAK_GLUE_NATIVE=0` alike: no damage lost (0.0%), no hit points rising under a client's own fire, 0 script errors, nothing that would abort the real client, teammates' hits shown in 183 / 185 / 173 ms (median).
  - The Linux proxy is clean, and `coop_book.cpp` passes the standalone compat syntax check.
- **The callout's rules (module R17).** The new engine-free `CalloutBook` (`native/src/callout_book.cpp`) decides `_call_out`'s data: `spark_reads` (the ids whose Spark state the draw reads, so the script asks `is_spark` for those only, in its order), `open` (the mission's tally, made if new and called once; the draw: everyone in the mission's rooms who is not invisible, not an AI teammate, not downed, never left and not a Spark, by the damage they dealt) and `performer_stats` (the performer's `_simulator` callouts and, unless downed, its shell's CHARSTAT callouts through `MissionRewards.charstat_add`). The pick (`MissionRewards.callout_pick`), the lines, the sends, the key grants (`_grant_keys`: `KeyReward`, the script's key rolls) and the Star Cathedral's unbound key stay as they were; the reference stays as `_call_out_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/callout_book_native_verify.tscn` passed 2/2: twin stand-in games over 3,000 seeded boss kills (final and mid bosses, the Star Cathedral, the Hive; players in and out of the mission, invisible, AI teammates, downed, Sparks, gone; tallies already called; 306 corruptions, 83 script errors alike) send the same lines, save the same characters and tallies and name the same key winners (1,297 performers).
  - Wire checks (on `builds/retail-core/tree-r17`): the admin callout check with `/kill` on `ice_boss` and on `sc_run@boss@default` (one callout line for each player, one Callouts boost, the Star Cathedral's unbound key), 17/17 each, and the mission score check (66 passed) passed.
  - The Linux proxy is clean, and `callout_book.cpp` passes the standalone compat syntax check.
- **Credit-side rules (module R18).** The new engine-free `CreditRules` (`native/src/credit_rules.cpp`): `gate_report` (`_gate_report`'s test and books: whether a client's reply spent its hit on a gate's 1 at the gate's revision, by the gate's own row, the beacon or what it saw last; then `gate_spent` and the pool's low; the receiver's hit stays in the script), `hidden_begin` (`_hidden_begin` after its mode, which the script reads from the clients' modules: a change of mode forgets the hidden-HP bosses' co-op tracks, own credits and re-arms) and `noextra_words` (`_extra_hit_controls`' "noextra" list: the room's damage pools and hidden-HP bosses). The references stay as `_gate_report_script`, `_hidden_begin_script` and `_extra_hit_controls_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/credit_rules_native_verify.tscn` passed 4/4 on twin stand-in games: 1,500 seeded sequences each of gate reports (12,000 reports, 1,635 receiver hits, 1,113 script errors alike), publication starts (6,000, 1,315 mode changes) and Toaster controls (9,000 calls, 6,419 controls sent) give the same books, records, hits, tallies and controls.
  - Wire checks (on `builds/retail-core/tree-r18`): extra shells (108 checks, the Toaster's `extrahit` / `noextra` controls among them) and cluster pools (29) passed. The hidden-anchor check stops in the checker itself (`KeyError: 'ymp_'`, a terrain row at y = 0 has no `ymp_`) after the run opens, the same with `BARSTEAK_GLUE_NATIVE=0` (both with `BARSTEAK_ESCHATON_FIXED_PORTALS=1`, which its portal press needs): a stale fixture, no port difference.
  - The Linux proxy is clean, and `credit_rules.cpp` passes the standalone compat syntax check.
- **Lane R milestone (modules R1-R18, the lane's final state).** Run on `builds/retail-core/tree-r18` (identical to the working tree's scripts and library): all 19 required scenes passed with zero script or parse errors (the 16 `*_run_game_verify` scenes 22-161 checks each, `sc_run_native_game_verify` 18/18, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289), transport 42/42, door triggers 20/20, room hosts 27/27. Logs are in `builds/retail-core/milestone-r18/`.
- **Lane R complete (R1-R18): what stays in GDScript, and why.** Every rule and table left in `retail_game.gd`, `retail_commands.gd`, `retail_social.gd` and `retail_player.gd` is one of:
  - Out of this lane's scope: the AI teammates (`_bot_*`, RetailBot), the owner/admin/semi-admin rights (`RetailSocial.command_denied`, `admin_commands.gd`, rights-gated help) and the web bridge / web account storage.
  - Godot nodes: room and object construction and drawing (`ensure_room`, `_create_shell`, `_close_room`, `_eschaton_event`'s decor, `_sync_home`'s bays and chests), the node walks (`_objects` for Godot-node rooms, `_capture_node`'s walk around CaptureRows / ShotRows / ServerGlue.capture_walk, `_publish_walkers`, `kill_enemies`), and a credit's effect on its receiver (`_credit_hit`, `_credit_absent`, `_credit_resync`, the receiver half of `_gate_report`: WorldObject hit points, `host.on_damage`, `take_damage`). retail_player.gd's `_process` / shield pass act on its node (ShieldPass has the tests); `_native_shield` reads BPB art and `IroncladPose` (another lane's file).
  - Orchestration that now calls the ported decisions and does the sends: `_travel`, `_publish_room`, `_process`, `_state`, `_instance_for`, `_relay_travel`, `_rejoins`, `_call_out`'s lines, `_grant_keys` (KeyReward decides; the key zones are MissionChests' rolls with the script's RNG), `_coop_begin` (a three-line loop over `_coop_flush`) and `_coop_low_view` (the players' metas).
  - ItemData objects: `retail_commands.gd`'s `run` (the AdminCommands model), `_offer_chest`, `_chest_key_items` and the shop purchase handlers (their decisions are HatShop, SkinShop, ChestLoot); `_cathedral_command_remote` (KeyDepository's chain of side effects).
  - Setup and teardown (`start`, `_start_room_hosts`, `_exit_tree`, `configure_starting_character`), retail_social.gd's faction file I/O, and small readers of node metas or the server's module strings (`_toaster_sound`, `_lists_negative`, `_kick_bonus_now`, `_tell_players_online`, `_sync_level`) around native calls already made.
- **Run-room object rows without Godot objects (module R19, for the no-Godot server).** The new engine-free `RunRows` (`native/src/run_rows.cpp`), entry point `RunRows.object_rows(record, dynamic, out, pools, opts)`: `_object_rows_script` (natively ServerGlue.object_rows, which takes WorldObjects) with each world-host object as plain data, `{props, alive, meta}`. Each live object's row goes into `out` with its hit points gated (`_pool_gated`, `_gate`, `_ungated_max`, `_floor_max`), held (`_refusing`), refused back (`_refused`: the object's own props and meta change as the WorldObject's do), hidden (`_hide_hp`) or co-op valued, solo hits unechoed (`_unechoed`), a held shot's row (`shield_row`), its client law (`_client_law` / `_live_law` / `_marker_flight` as main has them in snap58, adf91631) and no interactlabel; `receivers` and `targets` (box + node, the object's data) are filled; the record's books are kept as the script keeps them. It returns the lines the script prints, and null, having changed nothing, for a malformed input. `opts`: `coop`, `solo`, `kernel_events`, `live_laws`, `hidden_vids` / `counter_vids` / `death_zero_vids` (the script's tables), `now`, `wall`, and `low_view` (`_coop_low_view`, read once). `CoopBook` gains `value_seen` / `flush_seen` (the clients' lowest view given) and `books_ok`. retail_game.gd takes main's snap58 `_client_law`, `_live_law` and `_marker_flight` (the reference); Godot's own path stays ServerGlue.object_rows. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/run_rows_native_verify.tscn` passed 3/3: twin rooms (real WorldObjects through `_object_rows_script`, the same objects as data through RunRows) over 500 seeded sequences of 12 publications with changes and credits between them (6,000 publications, 32,392 rows, 1,448 gates, 2,708 hidden-HP rows, 3,741 client laws, 4,739 targets, 29 refused credits restored, 2,124 co-op publications, 0 script errors) give the same rows, books, receivers, targets and objects after every publication; 3,000 seeded malformed inputs all answer null and change nothing. `coop_book_native_verify` still passes 2/2 with the same counts.
  - Wire check (on `builds/retail-core/tree-r19`): boss HP on the Hive with `BARSTEAK_GLUE_NATIVE=0` (the script's object rows with the snap58 client laws) passed.
  - The Linux proxy is clean, and `run_rows.cpp` and `coop_book.cpp` pass the standalone compat syntax check.
- **The CreateWorld document (module R20, for the no-Godot server).** The new engine-free `TravelDoc` (`native/src/travel_doc.cpp`): `TravelDoc.world_props(destination, seed, data, invultime)` (`_world_props`: zoneid, gameid, zone, floor, gdv, the run seed, safe for Eschaton and Home, the room data's own props over them, its decoration when named, the room's invultime) and `TravelDoc.create_world(id, record, objects, spawn, props, quick)` (the spawn row 1999999 into the objects and `record.spawn`, every object's row in order, a quick arrival's invultime 0, the document). `_travel`'s document lines moved into `_create_world` (reference `_create_world_script`); the caller reads `_seed_of` and `RoomProperties.of(...).invultime_ms` and passes them in. With R14's `TravelRules` (`room_key`, `trip_pack`, `arrival_spot`, `portal_entry`) this is `_travel`'s data side; the room build, the stand-in and the sends stay in the script. The references stay as `_world_props_script` and `_create_world_script` behind `BARSTEAK_GLUE_NATIVE=0`. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/travel_doc_native_verify.tscn` passed 4/4 on twin stand-in games: every map's data (43 maps, as a hub room and as an instance), 4,000 seeded rooms (202 malformed, the same script errors) and 4,000 seeded trips (490 quick arrivals) give the same props, documents, objects and record spawns.
  - Wire checks (on `builds/retail-core/tree-r20`, one at a time): the quick arrival (fixed portals) and the `efc_run` secret room passed.
  - The Linux proxy is clean, and `travel_doc.cpp` passes the standalone compat syntax check.
- **Friends and the social name check without Godot objects (module R21, for the no-Godot hub).** New engine-free classes in `native/src/friend_book.cpp`:
  - `FriendBook` is RetailFriends' rules (that class holds Object* to retail_social.gd and the server) on plain data: `FriendBook.command(players, names, online, profiles, id, command, rest)` (/friend, /friends, /unfriend) and `FriendBook.online(players, names, online, id, previous)` (a login or rename: the list moves, others' lists follow a rename, "N friend(s) online", the UserLinks 0x2B list (empty, the 0-byte frame, when no friend is online), "<name> is online." to those who marked them), plus `lists`, `store_data` / `load_data` (the store's rows) and `profile_stem`. Messages out: `["chat", id, text, error]`, `["friend_line", id, {message, chattype 8}]`, `["links", id, {friendid, ignoreid}]`, `["save"]`.
  - `SocialTick.tick(state, online, here, usernames, factions, host_mode)` is retail_social.gd `_process`'s once-a-second name check as main has it in snap58 (forget a player only when they leave the server, not on a room-host trip; only the hub announces arrivals): it forgets, renames, moves a renamed faction member and returns `["friends_online", id, old]`, `["chatname", id, name]`, `["faction_rename", key, old, name]`, `["save_factions"]`, `["faction_check", id, key, faction name]`.
  - retail_social.gd takes main's snap58 `_process`, now `_process` (the clock, the owner and admin ids as before) + `_name_check` (the glue) + `_name_check_script` (the snap58 body, the reference) + `_apply_key`. R9's `SocialRoute.stale_ids` is no longer called (snap58 forgets by `online_ids`). The owner/admin hues are untouched. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/friend_book_native_verify.tscn` passed 3/3: FriendBook against RetailFriends itself over 600 seeded sequences of 30 steps (10,700 commands, 3,578 logins, 3,722 renames; 9,354 chat lines, 2,191 friend lines, 9,462 UserLinks, saves in --profiles included) gives the same sends and lists, and its store rows read back; SocialTick on twin socials (a real RetailFriends each) over 600 sequences of 8 seconds (3,342 renames, 2,181 characters re-saved, room-host checks, players leaving or going to a host) gives the same sends, books, factions and characters.
  - Wire checks (on `builds/retail-core/tree-r21`, one at a time): the rename check (`set_name_persist_wire_check.py`) passed its 15 server checks (rename, chat and /who under the new name, the faction keeps her, the friend's list follows, names refused) and then stops for a web-client build this worktree does not have (`builds/starbreak-web-client/play-ext`). `friends_wire_check.py` stops at "a regular player may /friend" (a `/help` line read as the reply) the same with `BARSTEAK_GLUE_NATIVE=0`: a stale fixture.
  - The Linux proxy is clean, and `friend_book.cpp` passes the standalone compat syntax check.
- **R1 and R2 ready for main's snap58 (module R22).** Main as deployed (snap58, adf91631) changed `_resolve_press` and `_capture_node`. `PressRules.best_target` now skips a target whose `not_for` holds the client (a chest it opened: snap58's `_chest_opened_for`); no target carries `not_for` before snap58, so nothing changes until then. `CaptureRows.interact_row` gives a portal's tooltip Difficulty (`mk`) `ctx.sc_portal_mk` for the names in `ctx.sc_portal_names` when the glue passes them (snap58: `SC_PORTAL_MK` 5 for `SC_PORTAL_NAMES`, the Star Cathedral and its Elite), else 2 for Elite and 1 as before. At the merge the `_capture_node` glue passes `{"sc_portal_mk": SC_PORTAL_MK, "sc_portal_names": SC_PORTAL_NAMES}` in its ctx. Results:
  - The macOS universal build and ten-second boot passed.
  - `press_rules_native_verify` 8/8 and `capture_rows_native_verify` 7/7 still pass (today's behaviour). The new `game/tools/snap58_rules_native_verify.tscn` passed 2/2 against snap58's own rules: 20,000 seeded presses (7,530 targets not for the client) pick as snap58's `_resolve_press` loop, and 2,000 seeded portals (544 Extreme) get snap58's Difficulty.
  - The Linux proxy is clean, and both files pass the standalone compat syntax check.
- **R7 ready for main's snap58 gate sides (module R23).** Snap58's `_setup_gates` gives each live any-gate slot every gate but the stump's own (`STUMP_ONLY_GATES`) and an Elite share by side (`RIGHT_SIDE_SLOTS` 0.62, `LEFT_SIDE_SLOTS` plus `LEFT_SIDE_EXTRA_SLOTS` 0.26), for `GateRotation.set_slot_elite_share` and `set_normal_cap`. `GateBook.setup_plan` takes an optional last argument `sides` (`{stump_only, right, left, right_share, left_share}`, the side slots as rects); given it in live mode the plan also has `any_gate`, `shares`, `own_slots`, `right_slots`, `left_slots`, and a live slot without its own gates holds `any_gate`. Without it nothing changes. At the merge the `_setup_gates` glue passes `sides` with the slot ids resolved through `ESCHATON.RECTS_BY_ID`. Results:
  - The macOS universal build and ten-second boot passed.
  - `gate_book_native_verify` still passes 11/11; `snap58_rules_native_verify` now passes 3/3 with 3,000 seeded live layouts (2,815 with side slots) planned as snap58's per-slot loop does.
  - The Linux proxy is clean, and `gate_book.cpp` passes the standalone compat syntax check.
- **Lane R milestone (modules R1-R23).** Run on `builds/retail-core/tree-r23`, one check at a time under `milestone.lock` (LANES.md machine-load rules): all 19 required scenes passed with zero script or parse errors (the same counts as before), transport 42/42, door triggers 20/20, room hosts 27/27. Logs are in `builds/retail-core/milestone-r23/`.
- **A credit without Godot objects (module R24, for the no-Godot server).** The new engine-free `CreditHit` (`native/src/credit_hit.cpp`): `_credit_hit` on an object as data (`{props, alive, meta, host}`, as RunRows publishes it), in two calls around the kernel's own reaction: `CreditHit.hit(cx, oid, object, before, after, hp, remaining, fresh, by_view)` (Extra Hit, the pool's low, the tally through `MissionRewards.tally`, the object's hit points with an encounter's floor in below-zero rooms, `credited_at`, the hidden-HP and own credits; returns the amount to hand the kernel's `on_damage` and a `pending` for the rest) and `CreditHit.after(cx, oid, object, before, pending, own_state, late, by_view)` (`hp_pending`, a below-zero own credit, the co-op credit and its extra, the Extra Hit's number, whether the object goes by REASON_HITPOINTS); `CreditHit.dummy(...)` is the hub's training dummy. retail_game.gd takes main's snap58 `_credit_hit` (the dummy's `DUMMY_REBASE`: a jump that large is the published value changing; nothing jumps that far before snap58's `_hide_dummy_hp`). The caller keeps the hit flash (`hit_receivers`) and the kill latency. Godot's own path stays the script. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/credit_hit_native_verify.tscn` passed 3/3: twin games over 3,000 seeded credits (real WorldObjects with a stub kernel through `_credit_hit`, the same objects as data through CreditHit with the same kernel answer; 790 by view, 622 damage pools, 492 hidden-HP, 698 below-zero rooms, 2,093 kernel calls, 568 removals, 538 extra numbers, 425 dummy hits with 230 rebases) leave the same objects, books, tallies, credit lows, numbers and flags; 2,000 malformed inputs all answer null and change nothing.
  - Wire check (on `builds/retail-core/tree-r24`): boss HP on the Hive passed.
  - The Linux proxy is clean, and `credit_hit.cpp` passes the standalone compat syntax check.
- **The credit loop's callbacks and the ledger's publication start as data (module R25, for the no-Godot server).** `CreditHit` gains `absent(object, hp, now)` / `absent_removes(object)` (`_credit_absent`: an enemy the client killed unseen: hit points 0, `credited_at`, the kernel's `on_damage(hp)`, then whether it goes), `gate_hit(cx, object)` / `gate_removes(object, removetype)` (`_gate_report`'s hit on a gate's object after `CreditRules.gate_report`: the tally, its 1 hit point, `on_damage(1)`, then whether it goes) and `resync(record, oid, seen, credit_lows, missing, coop)` (`_credit_resync`: the Delta that makes the object again on the client, its books). `CoopBook` gains `low_view(record, states, locations)` (`_coop_low_view`, `states` the clients' `coop_state`) and `begin(record, now, low_view)` (`_coop_begin`). With R19 (rows), R24 (a credit) and R16 (the ledger) this is a run room's damage path on data. No GDScript changed. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/credit_callbacks_native_verify.tscn` passed 5/5 on twin games (real WorldObjects with a stub kernel through the script references, the same objects as data through the native): 2,000 seeded unseen kills (1,532 kernel calls, 1,364 removals), 2,000 gate replies (547 hits), 2,000 resyncs and 2,000 ledgers (`_coop_low_view` and `_coop_begin` with the script's own flush; 7,564 relays) alike.
  - The Linux proxy is clean, and both files pass the standalone compat syntax check.
- **The rest of a run room's `_objects` on data (module R26, for the no-Godot server).** `RunRows` gains `keep_target_boxes(record, now, history_ms)` (`_keep_target_boxes_script`), `static_rows(record, out, objects, dynamic, dynamic_ids, host)` (the room data's static rows with `_static_row`'s copies, skipped as `_objects` skips them), `finish_books(record, out, corner)` (each object's first and value-changing publication, the gate beacon `_gate_beacon` with its corner read the first time, the stale `ungated` / `floors` / `refusing` / `refusal_end` books) and `hit_sounds(out, table, silent)` (`_hit_sounds` with `HIT_SOUNDS` / `SILENT_SOUND_PREFIXES`). PublishRows has the Godot path's copies, but its file also holds Node code the standalone cannot link. A run room's publication on data is now: `pub_seq`, `keep_target_boxes`, `static_rows`, the pools swap, `CoopBook.begin`, `CreditRules.hidden_begin`, `object_rows`, `finish_books`, `PublishFixups` (SC art, telepads), `hit_sounds`, `CoopBook.end`. These four take well-formed data (no malformed-input checks). No GDScript changed. Results:
  - The macOS universal build and ten-second boot passed.
  - The new `game/tools/run_finish_native_verify.tscn` passed 2/2: twin records over 800 seeded sequences of 8 publications (28,172 static rows, 25,249 target-box histories, 6,152 hit sounds, 6,400 beacons) against the script's `_keep_target_boxes_script`, `_static_row` and `_objects`' own loops, `_gate_beacon` and `_hit_sounds`; `run_rows_native_verify` still passes 3/3.
  - The Linux proxy is clean, and `run_rows.cpp` passes the standalone compat syntax check.
- **Lane R round 2 done (R1-R26), for the no-Godot server.** After the main session's asks (engine-free run rooms, travel, presses, social): R19-R26 give the standalone plain-data entry points for a run room's whole publication and damage path (`RunRows`, `CoopBook`, `CreditRules`, `CreditHit`), the CreateWorld document (`TravelDoc` with `TravelRules`), friends and the social name check (`FriendBook`, `SocialTick`), and R1/R2/R7 ready for snap58 (`not_for`, the SC portal's `mk`, gate sides). The last full milestone is R1-R23 (above). R24-R26 were checked one by one, and on the R26 tree the room-host check passed 27/27. The 19-scene run was skipped because the main session held `milestone.lock`.
  - **Snap58 (main as deployed, adf91631) and my done modules**, for the merge: R1 `_capture_node` (portal `mk`: the glue passes `sc_portal_mk` / `sc_portal_names`, R22), R2 `_resolve_press` (`not_for`, native ready, R22) and `_player_input` (an idle note line, glue only), R7 `_setup_gates` (the glue passes `sides`, R23), R9 social `_process` (replaced by snap58's, R21; `SocialRoute.stale_ids` no longer called), R11 `_process` (an idle sweep, glue only). Taken here already: snap58's `_client_law`, `_live_law`, `_marker_flight` (R19), social `_process` (R21) and `_credit_hit` (R24). Not ported, and changed in snap58: `_objects`' hub dummy line (`_hide_dummy_hp`), `_state_reply_script`, `_instance_for`, `_open_chest_for`, `_close_room`, `_offer_chest`, `_server_quick_command`, `_sync_home`.
  - **Still GDScript, and why:** out of scope (bots; owner/admin/semi-admin rights and their hues; the web bridge and account storage; ServerGlue's own loops); Godot nodes (room and object construction and drawing, the node walks, Godot-node receivers' damage and `take_damage`, `_native_shield`'s BPB art, Home's bays and chests, decor events); ItemData objects (`retail_commands.gd`'s `run`, chest offers, shop purchases, `_cathedral_command_remote`); orchestration that now calls the ported rules (`_travel`, `_publish_room`, `_process`, `_state`, `_objects`' composition, `_instance_for`, `_relay_travel`, `_rejoins`, `_grant_keys`' rolls); setup and teardown; faction file I/O; and small readers of metas and module strings around native calls (`_toaster_sound`, `_lists_negative`, `_kick_bonus_now`, `_tell_players_online`, `_sync_level`, `_destroy_reasons`, `_announce_portal_open`, `_offer_lodge`).

- **Lane R merged with codex-port 831ec94d (main snap58 in it).** Resolved by lane R in its worktree for the coordinator's merge commit:
  - `retail_game.gd` `_capture_node`: lane R's dispatch (`_interact_rule` / `_interact_rule_script`) kept; snap58's three edits (MISSION_CHEST's `CHEST_BOX`, the chest's `not_for`, the Star Cathedral portal's `mk` 5) are in `_interact_rule_script` word for word and on the native path (`_interact_entry` gives a chest the `CHEST_BOX` hover, `_interact_rule` adds `not_for`, `_interact_ctx` passes `sc_portal_mk` / `sc_portal_names`). Glue added for snap58: `_player_input`'s idle note, `_setup_gates`' `sides` (R23) with `set_slot_elite_share`, `set_normal_cap` and the `RETAIL_GATE_SIDES` line; `_resolve_press_script`, `_setup_gates_script`, `_player_input_script` and `_process` took snap58's lines in the merge itself. Lane R's own `DUMMY_REBASE` dropped (snap58 declares it beside `_hide_dummy_hp`).
  - `retail_social.gd` `_process`: lane R's (R21: snap58's body as `_name_check_script`) kept; codex-port's only change there was that body.
  - snap58 also changed `Interactable.overlap_score` to the client's rule (a box that only touches scores 0; whole client pixels from mPixels). `PressRules.overlap_score` now follows it (R2's press scores, best target). `ServerGlue.press_score` (`server_glue_press.cpp`, not this lane's) still has the old rule, in deployed snap58 too, and `_press_score` uses it whenever natives are on; `press_rules_native_verify`'s twin games now score the script side by `_press_score_script` (`_glue_press` off).
  - On the merged tree: the build, the ten-second boot (the gate plan's `RETAIL_GATES` / `RETAIL_GATE_SIDES` / `RETAIL_GATE_SLOTS` lines identical native and with `BARSTEAK_GLUE_NATIVE=0`), `capture_rows` 7/7, `press_rules` 8/8, `gate_book` 11/11 and `snap58_rules` 3/3 passed; `chest_per_player_wire_check` passed (15 checks); all 19 scenes passed with zero script or parse errors (`vq_run` now 112/112). `gate_rotation_wire_check --part all` fails in its original (the Elite share by side, 0.94 / 0.56 of the slots against 0.67 / 0.33), only, types and cap parts, then stops on a KeyError inside the checker; it fails the same way with `BARSTEAK_GLUE_NATIVE=0` and on codex-port 831ec94d itself (a tree built without lane R): the check does not match codex-port's gates, no merge difference.
- **The standalone server's play loop (module R27, round 2 third assignment).** Merged codex-port `be75961d` (a fast-forward of this branch) first. New:
  - `native/src/play_rules.{h,cpp}`, engine-free `PlayRules` (bound in Godot for its check; in `native/standalone/PORTED_MODULES` with the modules it uses: `credit_hit`, `credit_rules`, `coop_book`, `press_rules`, `held_presses`):
    - `state_reply(record, client, snapshot, ctx)` is `_state`'s reply part: `_state_reply_script`, `_state_observed` and the credit loop `_credit_loop`, with its callbacks `_credit_hit` (CreditHit: own_credit, credited_at, the encounter floors of below-zero rooms, Extra Hit), `_gate_report` (CreditRules + CreditHit), `_credit_absent`, `_credit_resync`, and `_coop_client` / `_coop_fresh` (co-op credit by view).
    - `input(record, client, input, ctx)` is `_player_input` with `_press_now`, `_hold_press` and `_resolve_press` (PressRules' plan, HeldPresses' hold); `held_replies` is `_count_held_replies`, `settle` is `_settle_held_presses`.
    - All of them return actions: `["damage", id, amount, player_objid]`, `["destroyed", id, 2]`, `["take_damage", id, amount]`, `["delta", client, delta]`, `["combo_claim", "credit"]`, `["pose", props]`, `["bay"]`, `["cancel_homing"]`, `["start_homing"]`, `["blocked"]`, `["held"]`, `["pickup", body]`, `["held_done"]`, `["travel", destination, gate, entrance]`, `["interact", id, player_objid]`, the hub presses (`switch_shell`, `create_shell`, `dispenser`, `toaster_station`, `key_master`, `derelict_sealed`, `deposit`, `buy_shop`, `buy_hat`, `buy_skin`, `exchange`, `open_chest`, `activated`, `rapid`, `native_ui`) and `["log", line]`.
  - `native/standalone/server/retail_play.{hpp,cpp}`, `standalone::RetailPlay`: the hub's per-report calls (`state_reply`, `input`, `held_replies`, `settle`) on a room's record and a client's books (a Dictionary: the stand-in's metas in Godot). `store_receivers(record, store)` makes `record.receivers` from a RetailRunRoom's RunObjects store: its objects the last publication carried, their props and meta the store's own Dictionaries, which the credit changes in place. `dummy_receiver` adds the hub's training dummy. `apply(RetailRunRoom &, actions)` sends a run room its own actions (damage, destroyed, interact).
  - Tools: `native/standalone/tools/retail_play_dump.cpp`, `retail_play_build.sh` and `retail_play_check.py`.
  - For the main session's wiring:
    - add `retail_play.cpp` to SConstruct's server sources;
    - give RetailRunRoom a mutable `record()` (its `record` is private; it is W's file);
    - keep a books Dictionary per client;
    - build `ctx` from the session's own state (`ExtraShells::kick_bonus` within `KICK_CREDIT_MS` of the client's last kick state; the module string's `negative-rows=1` / `finisher-leech=1`; the client buffer);
    - pass `expected` (the paired request's published rows) and `rtt_ms` with the ServerDeltaAck, as StarBreakServer does.
  - Not in it (each still Godot-node or hub-side): Godot-node receivers other than the dummy (their `take_damage` and `_receiver_hp`), and the loot spots and kit reports a held press reads (the caller passes `loot_spot` and `kit`). Also the rest of `_state`: the stand-in's pose (handed back as `["pose", props]`), the Toaster sounds and controls, shields, the level check, homing, refills, nohit, Home, the screen shake. Results:
  - The macOS universal build and ten-second boot passed. The standalone core and `retail_play_dump` build (`scons`, `tools/retail_play_build.sh`).
  - The new `game/tools/play_rules_native_verify.tscn` passed 4/4 on twin games: one side runs retail_game.gd's own `_state_reply_script` (with the production natives, ServerGlue's state and credit loops calling the script's callbacks) and `_player_input` / `_count_held_replies` / `_settle_held_presses` on real WorldObjects with a stub kernel host; the other runs PlayRules on the same objects as data.
    - 500 sequences of 10 state replies (3,254 kernel calls, 1,983 gate hits, 1,460 co-op replies, 93 dummy hits, 210 Leech claims, 0 script errors);
    - 600 sequences of 6 inputs (200 travels, 148 run-room interacts, the homing steps and the hub presses);
    - 400 sequences of 8 held-press steps (1,495 held, 51 pickups, 341 resumed travels).
    - Every step gives the same objects, record and client books, tallies, Deltas, kernel calls, removals, flags and presses.
  - `native/standalone/tools/retail_play_check.py` (frame by frame, after run_room_check.py) passed: the Godot verifier with `PLAY_RECORD` writes the Godot build's PlayRules steps, inputs and outputs. `retail_play_dump` replays them through the standalone build. All 3,351 steps (1,500 replies, 1,391 inputs, 233 held-reply counts, 227 settles) are identical, comparing ints as text and floats by their bits.
  - The Linux proxy is clean. `play_rules.cpp`, `server/retail_play.cpp` and `tools/retail_play_dump.cpp` pass the standalone compat syntax check.
- **Hub portal trips for the standalone server (module R28, the third assignment's addendum).** Fast-forwarded to codex-port `b5f4e33e` first. New in `PlayRules` (`native/src/play_rules.{h,cpp}`):
  - `travel(book, ctx)` is retail_game.gd `_instance_for`: the instance a trip goes to, on the hub's portal book `{portals, instances}`.
    - Covered: the room's own instance for a trip inside its mission and for `RUN_SIDE_ROOMS`; the pressed rotating gate's own portal (`_pressed_gate`, `_gate_of`); `PortalBook` expiry and `_close_portal` (gate close LIFETIME or INTERNAL); a shut gate's refusal; portal keys (`take_key_drop`, `_held_keys` / `_spend_key`, the "You need a … key" chat, "Portal opened (… keys left)."); a new opening (`_instances`, `_open_seed`, untimed or 4-minute or gate closes, `PortalBook.portal_open`, `_gates.open`); `_faction_lock` (KeyMaster faction keys) and `_faction_may_enter`; `PortalBook.portal_enter` (crowd rule, `set_used` / `set_closes`, closing when full); `_portal_refused`'s log line.
    - Capacity and timer come from `PortalRules` unless ctx gives them (`BARSTEAK_PORTAL_CAPACITY`'s override); the zone's name from `KeyDepositoryRules`.
    - It returns `{result, actions}`. `result` is `["travel", destination, instance]` (0: no mission) or `["refused", reason, chat or null]` (`gate_shut`, `no_key`, `faction`). The actions are the hub's to carry out in order: `gate_close`, `chat`, `save_character`, `open_seed`, `gate_open`, `gate_used`, `gate_closes`, `announce_portal_open`, `log`.
    - `take_key_drop` takes the client's key report, so it is asked for only when a keyed portal opens: the result `["need_paid", zone]`, then the same call again with `ctx.paid`.
  - `entrance(book, run, pressed_gate, now, capacity)` is `run_entrance`'s first rule: an open portal's own entrance.
  - `standalone::RetailPlay` (`native/standalone/server/retail_play.{hpp,cpp}`):
    - `portal_trip(book, ctx, take_key_drop)` does the two calls;
    - `press_trip(book, press, now, run_entrance, trip_ctx, take_key_drop, capacity_override)` takes an input's `["travel", destination, gate, entrance]`: the open portal's entrance, else the hub's own rest of `run_entrance` (Derelict, /quick, elite key), then "lobby" as "eschaton", then `portal_trip`.
    - The hub then calls `enter_run(s, map, role, entry, instance)`.
  - `portal_book.cpp` and `portal_rules.cpp` are now in `native/standalone/PORTED_MODULES`.
  - Still the hub's own: `_mission_of` / `_mission_zone` (ctx `mission`, `here_mission`, `zone`), `_faction_name`, `GateRotation` itself, the announcement's text and recipients, seeds, and the rest of `run_entrance`.
  - Results:
    - The macOS universal build and ten-second boot passed.
    - `play_rules_native_verify` passed 5/5. Its new fifth check runs retail_game.gd's own `_instance_for` and `run_entrance` on a stub hub (stub gates, server, factions) against `PlayRules.travel` / `.entrance` on the same book as data. The script's clock is matched by shifting its book's times, and a call the tick moved during is made again. It covered 400 hubs of 24 trips (9,600 trips): 4,552 openings, 435 joins, 773 trips inside a run, 1,475 closes, 692 keys the client paid, 256 faction-key portals, 621 open-portal entrances, and refusals (993 gate_shut, 1,496 no_key, 17 faction). Every trip gave the same instance, effect calls, portal book, instance count, character and entrance.
    - `retail_play_check.py` (the dump's new `travel` kind, through `RetailPlay::portal_trip`) passed: 6,951 steps identical, 3,600 of them trips (150 sequences).
    - The Linux proxy is clean: 140 standalone files, and `play_rules`, `portal_book`, `portal_rules` and `retail_play` in both passes.
- **The hub trip ctx's map facts (module R29, round 2 fourth assignment, part 1).** New engine-free `TripFacts` (`native/src/trip_facts.{h,cpp}`, in `PORTED_MODULES`):
  - It ports `mission_of` (`_mission_of`), `mission_zone` (`_mission_zone`, through `KeyDepositoryRules.portal_zone` and the Derelict's zone), `mission_titled` (`_mission_titled`), WorldMissions' `entrance_map` / `ready`, `quick_start` / `quick_on`, `run_entrance_rest` (run_entrance after the open portal's own entrance: the Derelict's first room, /quick's boss room, the elite key's Elite Star Cathedral, and whether the trip spends that key), and `trip_ctx` (PlayRules.travel's destination, mission, here, here_mission, zone).
  - Its tables come from this Godot build. `game/tools/trip_tables.gd` builds them: WorldMissions' ids and titles, full-run entrances and what is ready here, room.gd MISSION_MAPS, WorldRunState.MAPS, MissionScore.MAP_MISSION and the Derelict's key zone. `native/standalone/tools/godot_export_trip_tables.gd` writes them to `native/standalone/data/trip_tables.json` (`--check` compares).
  - `standalone::RetailPlay` adds `load_trip_tables(path)`, `trip_ctx(tables, destination, here, here_map)` and `run_entrance_rest(tables, run, quick, elite_held, &elite_trip)` for `press_trip`'s callbacks.
  - Results:
    - The macOS universal build and ten-second boot passed.
    - The new `game/tools/trip_facts_native_verify.tscn` passed 7/7 against retail_game.gd's own functions:
      - the committed tables equal this build's;
      - 282 map ids (every mission and run room, hubs, aliases, made-up ones) gave the same mission, zone, entrance map, readiness and trip ctx;
      - 58 titles gave the same `_mission_titled`;
      - all 72 quick-setting cases matched;
      - 138 run entrances with no portal open (/quick on and off, 0 to 3 elite keys) gave the same destination and elite trip;
      - there were no script errors.
    - `retail_play_check.py --record=<its FACTS_RECORD>` passed: all 2,596 TripFacts calls are identical in the standalone build, which reads the committed tables through `load_trip_tables`.
    - The Linux proxy is clean: `trip_facts.cpp`, and 141 standalone files.
- **The rest of `_state` as actions (module R30, fourth assignment, part 2).** New in `PlayRules`:
  - `state_extras(record, client, props, ctx)` is everything `_state` does before its reply part, after `_count_held_replies`:
    - `_remember_kit` and `arrived_ms`;
    - from the player's props: the stand-in's pose (`PlayerPose`, else `update_native_script`); `_toaster_sound` (kick times, `_toaster_combo_report` with the finisher's Leech, the attack sound at the stand-in's middle); `_extra_hit_controls` (extrahit and noextra controls); `_warn_old_toaster_client`; the shields; `_sync_level` (ShellFate.level_check, MissionScore levels); homing cancelled by damage; `_spend_elite_key`; refill; /nohit;
    - then Home and the Cathedral's screen shake.
  - Its actions: `pose`, `room_sound` (a ready Delta for the room but one player), `delta`, `control` (client_control), `chat`, `construct_shields`, `cancel_homing`, `save_character`, `sync_home`, `log`. The client's books gain the stand-in's metas it uses, and `level_check`, `kit_seen` and `elite_key_due` (which were hub dictionaries).
  - `combo_claim(client, source, ctx)` is `_toaster_combo_claim`: the finisher's Leech from the credit, or from the module's finisher line.
  - `level_xp()` is mission_score.gd LEVEL_XP.
  - `standalone::RetailPlay::state_extras` / `combo_claim` wrap them. `player_pose.cpp` and `shell_fate.cpp` join `PORTED_MODULES`.
  - Not in it: `_sync_home` itself (the hub's Home models: `sync_home` asks for it), and `_room_sound`'s per-room sound times.
  - Results:
    - The macOS universal build and ten-second boot passed.
    - `play_rules_native_verify` passed 7/7. Its new state-extras check runs retail_game.gd's own `_state` (without the reply part) and `_toaster_combo_claim` on a real RetailPlayer against `PlayRules.state_extras` / `.combo_claim` on the same books as data, on one tick, both aged alike between steps.
    - It covered 300 players of 14 steps (4,200 steps, 859 claims): 1,339 sounds, 2,005 controls, 639 level fixes, 135 old-client chats, 93 elite keys spent, 471 homing cancels, 11 Leech heals, the shakes and kits near loot. Every step gave the same effect calls, books and character. LEVEL_XP matches the script's.
    - `retail_play_check.py` passed: all 2,427 steps (447 extras and 113 combo among them) are identical in the standalone build.
    - The Linux proxy is clean: `play_rules.cpp`, and 143 standalone files.
- **Player chat and social for the standalone (module R31, fourth assignment, part 3).** New engine-free `SocialPlay` (`native/src/social_play.{h,cpp}`, in `PORTED_MODULES` with `social_route`, `text_route`, `command_rules` and `friend_book`):
  - `text(social, tables, ctx, text)` handles one PlayerText (type 19), as retail_game.gd `_text` does for a player without rights:
    - the finisher's line and a room host's hub commands;
    - `_key_master_text` (/buy, the module's reserved lines);
    - `RetailSocial.handle_text`: /help, /score, tells and replies, faction chat and summary, the faction commands through FactionBook and SocialChat (with `_apply` and the notices), /friend /friends /unfriend through FriendBook, and /link /unlink handed to the hub;
    - `run_text`: `command_denied` as a shared server answers a non-admin, then /lobby, /skin (SkinShop), /who (CommandRules), and the command model's /clear, /numbers, /disconnect and /version;
    - room chat.
  - `faction_request` is `_faction_request` (the registry window's roster, a registration). `tick` is `_name_check` (SocialTick, the friends-online lines, chat names, faction checks). `factions_data` / `load_factions` are the faction store's `_save` / `_load`.
  - The command lists, aliases, help and hub constants come from `game/tools/social_tables.gd`, exported by `native/standalone/tools/godot_export_social_tables.gd` to `native/standalone/data/social_tables.json`.
  - Its actions: `chat`, `entry`, `roster`, `links`, `player_chat`, `save_character`, `control`, `delta`, `save_now`, `save_factions`, `save_friends`, `combo_claim`, `to_hub`, `show_score`, `travel`, `link` / `unlink`, `owner`, `model_command`, `log`.
  - `standalone::RetailPlay` adds `load_social_tables`, `social_text`, `faction_request` and `social_tick`.
  - Left out:
    - Owner, admin and semi-admin rights, deferred for the user's review. Every player is answered as a shared server's non-admin; /owner comes back as an `owner` action.
    - The name hues.
    - The announcement file.
    - The item listings (/items, /item, /<shell> items, /toaster items) come back as a `model_command` action: the Godot item model's, after their usage checks.
  - Results:
    - The macOS universal build and ten-second boot passed.
    - The new `game/tools/social_play_native_verify.tscn` (run with `--no-persistence`: memory-only stores) passed 5/5. It runs retail_game.gd's own `_text`, `RetailSocial._faction_request` and `_name_check` with a real RetailSocial and RetailFriends against SocialPlay on the same books as data.
    - It covered 250 hubs of 30 steps (7,500 steps): 6,322 lines, 557 registry requests, 621 ticks with 377 renames, 803 faction lines, 294 rosters, 1,673 friend-link updates and 213 room lines. Every step gave the same sends, characters, faction and friend stores, invites, replies and names (/owner and the item listings only routed). The faction store's document matches `_save` and reads back as `_load` does, and the committed tables equal the scripts'.
    - `retail_play_check.py --record` passed: all 1,200 SocialPlay steps are identical in the standalone build, which reads `social_tables.json` through `load_social_tables`.
    - The Linux proxy is clean: `social_play.cpp`, and 148 standalone files.
- **The command model's item listings (module R32, fourth assignment, part 3).** `SocialPlay` now answers /items [slot], /wildfire|duskwing|ironclad|fabricator items [slot] and /item <name> itself, as AdminCommands `_items_command`, `_shell_command` and `_item_command` do, including their usage and "Unknown slot" / "Unknown item" refusals:
  - `game/tools/social_tables.gd` exports `items` into `social_tables.json`: AdminCommands' own `_shell_item_lines` for every shell and slot, the item database's aliases, and each item's /item lines.
  - `match_tokens` is ported: the longest run of words that names an item.
  - Only /toaster items still comes back as `model_command`: ExtraShells.item_lines reads the server's catalogue.
  - Results:
    - The macOS universal build and ten-second boot passed.
    - `social_play_native_verify` passed 5/5: 7,500 steps, 462 of them item listings, identical to the script's `_text`.
    - `retail_play_check.py --record` passed: all 1,200 steps are identical in the standalone build.
    - The Linux proxy is clean: 148 standalone files.
    - The 19-scene milestone run was skipped: another session held `milestone.lock`.
- **The boss win for the standalone (module R33, fourth assignment, queued item).** New engine-free `BossWin` (`native/src/boss_win.{h,cpp}`, in `PORTED_MODULES` with `callout_book`, `key_reward`, `room_calls`, `room_travel`, `world_rules` and `run_route`):
  - `defeated(hub, tables, ctx)` is retail_game.gd `_boss_defeated`, in its order:
    - the Derelict's `derelict-complete` control;
    - `_complete_mission`: MissionRewards.award_all for every shell in the boss room, STAT_DEED and `_announce_level_uc`;
    - `_call_out`: the CalloutBook draw; `_grant_keys` (KeyReward's winners each rolled their chest keys as MissionChests.roll_keys does on KillDrops, the winners' line, the room's `chest_keys`); the callout line to everyone (a host's to the hub); the performer's callout counters; the Star Cathedral's Unbound Key;
    - `_close_boss_portal`: the instance's portals close through the new `PlayRules.close_portal`;
    - each win's STAT_TOTALSCORE and zone-complete sends (RoomCalls.zone_complete; none for the Derelict).
  - `hub` is `{mission_damage, portals, room}`. ctx carries the room key, locations, tallies, the hidden, bots and downed players, characters, names, factions, host mode, /rapid, and the two random draws (`callout_roll` for callout_pick, `key_seed` for the chest keys' RandomNumberGenerator).
  - Its actions: `control`, `save_character`, `delta`, `save_now`, `chat`, `entry`, `hub_event`, `chest_keys` (for RunChests::set_chest_keys), `gate_close`, `zone_complete`, `log`.
  - Its tables (the score tables, WorldMissions.MISSIONS, the chest keys' roll tables) come from `game/tools/boss_tables.gd`, exported by `native/standalone/tools/godot_export_boss_tables.gd` to `native/standalone/data/boss_tables.json` in the tagged encoding, because ZONE_SCORE has int keys.
  - `standalone::RetailPlay` adds `load_boss_tables`, `boss_defeated` and `untag`.
  - Results:
    - The macOS universal build and ten-second boot passed.
    - The new `game/tools/boss_win_native_verify.tscn` passed 6/6:
      - 720 seeded chest-key rolls equal MissionChests.roll_keys;
      - callout_zone and completion_zone match;
      - 489 boss wins of retail_game.gd's own `_boss_defeated` on a BossGame match BossWin on the same books (final bosses, midbosses, the Hive, run boss rooms with instances and rotating gates, the Derelict, Sparks, downed players, bots, invisible players, factions, a host's wins, /rapid rooms, second wins). They covered 919 score sends, 629 level-up UC grants, the callouts, 583 key winners, 27 Unbound Keys, 130 gate closes and 267 instances' portals closed. Every send, character, mission tally, portal book, defeat time and key winner was the same. The script's own randomized key roll can only be held to the same winners: the roll itself is checked seeded, above.
      - The committed tables equal this build's.
    - `retail_play_check.py --record` passed: all 240 boss wins are identical in the standalone build, which reads `boss_tables.json` through `load_boss_tables`. The play loop's check still passes (2,427 steps).
    - The Linux proxy is clean: `boss_win.cpp`, `play_rules.cpp`, and 155 standalone files.
- **The player's Home for the standalone (module R34, fifth assignment).** Merged codex-port `ba73c96f` first (a fast-forward). New `standalone::HomeRoom` (`native/standalone/server/home_room.{hpp,cpp}`) is retail_game.gd's Home without Godot, with RetailRunRoom's shape:
  - `load_data`, `open(owner)` (`ensure_room("home", owner)`, key `home:<owner>`), `spawn_feet`, `art_pvid` ("home");
  - `sync(character, module)` is `_sync_home`: the stash marks, the bays' previews and cases, and the Toaster screen's add-on clip;
  - `create_world` (`_objects`, then TravelDoc), `publish`, `frame`, `record`, `take_notes`, `toaster_used`, and `hub_arrival_from_home()`.
  - How it is built:
    - The static parts come from the Godot build: `native/standalone/tools/godot_export_home.gd` writes `native/standalone/data/home_tables.json` (tagged encoding; `--check` via `HOME_EXPORT_CHECK=1`). It holds the room data, the 291 art rows, the 85 collider terrain rows, the capture walk with every dynamic node shown, the interact and sprite ctx, the preview and case clips, the catalogue the command model reads, the Toaster screen, and the arrival points.
    - The owner's state picks what the walk shows, as the nodes do in Godot:
      - chest marks: HomeChest's contents, from RetailCharacter's stash (slotpos >> 8 - 16, & 255; a type the model lacks shows none);
      - bays: ShellStorage._refresh. An occupied bay shows its class's clip, its main weapon's character map or "empty", and its skin; each class takes its last record's gear and skin, as the command model does. A changed bay plays the case's "used" clip once (HomeDecor.play_once).
      - the Toaster screen.
    - Ids are handed out as NetCapture.Ids does: each node its own on first sight, kept. Rows go through CaptureRows (interact and sprite rows, press targets) and then PublishRows.hub_rows. The press targets are data (no node): a chest's native_ui, a bay's switch_shell_slot, a station's create_shell / toaster_station, the exit's destination "eschaton", for the play loop as on any room.
  - `RetailPlay::untag` now reads Vector2, Vector2i and Rect2. `travel_doc.cpp` and `run_rows.cpp` join `PORTED_MODULES`.
  - New tools:
    - `godot_home_record.gd`: the Godot build's own `_travel(id, "home")` on the real hub, with a stand-in server holding the owners' characters; each Home's command model reads items on the real server, as on the live hub.
    - `home_room_dump.cpp`, `home_room_build.sh` and `home_room_check.py`.
  - Results:
    - `home_room_check.py` passed: 13 owners, 5,906 CreateWorld rows, every row in order, the world properties, the spawn object, every publication and every press target identical to Godot's. The owners: the starting profile; shells moved into bays 0, 2 and 4; emptied, partly filled and odd stashes (an unknown type, a far chest, a seventh slot, two entries for one slot); a Toaster; a Toaster, a skin and the adjudicator's map in the bays; three shells of one class; the Toaster screen idle and playing; a bay swap while the owner is in (the case's used clip, a newly seen preview's new id).
    - The starting profile's 460 rows equal the Godot hub's own wire trip to Home (`run_travel_frames.py --run=home`).
    - The table export's `--check` passed. The ten-second boot passed.
    - The Linux proxy is clean for `home_room.cpp` and `retail_play.cpp`. Its two failing passes are `compat/src/variant.cpp` (`execinfo.h`, from the merge: glibc has it, the proxy's libraries do not).
  - Not held to Godot: the clips' playback positions after the room's clock has run (`frame`), which are INFERRED; the check covers fresh rooms and same-frame changes.
- **Homing, /quick and the score overlay (module R35, sixth assignment, parts 1 and 3).** Fast-forwarded to codex-port `041f7a98` first. New in `PlayRules`:
  - `start_homing(homing, ctx)` is `_start_homing` ([H], on FateRules.homing_plan / home_window). It goes Home at once in a safe world or inside the 10 s arrival window, else keeps the countdown (10 s, a Spark's 2 s) in the hub's `homing` book. The room's nohome and safe come through TravelDoc.world_props.
  - `cancel_homing(homing, id, why)` is `_cancel_homing`: state_extras' damage, input's press, and an enemy's hit on the client.
  - `homing_due(homing, locations, now)` is `_finish_homing` (each tick): a `["travel", id, "home"]` for each countdown that ran out; one whose player left the room is dropped.
  - `quick_command(player_quick, ctx)` is `_player_quick_command` (CommandRules.quick_command on TripFacts.quick_start's current value; who may type it is the hub's). The boss-room rule it switches is `TripFacts.run_entrance_rest` (R29).
  - `show_score(character, tables, ctx)` is `show_score` (MissionRewards.score_sheet on the boss tables' score tables; each item's tier from the server's catalogue): `["char_score", id, message]` and its `RETAIL_SCORE` line.
  - `standalone::RetailPlay` wraps them all (`show_score` with a `tier_of(type)` callback). `fate_rules.cpp` joins `PORTED_MODULES`.
  - Results:
    - The macOS universal build and ten-second boot passed.
    - `play_rules_native_verify` passed 8/8. Its new check runs retail_game.gd's own `_start_homing`, `_finish_homing`, `_cancel_homing`, `_player_quick_command` and `show_score` on a HomingGame against PlayRules on the same books, the countdowns on one tick and aged alike.
    - It covered 300 players of 20 steps: 1,926 starts (606 Home at once, 749 countdowns, 252 a Spark's), 215 trips Home on the tick, 46 dropped, 116 cancels, 1,051 /quick lines (342 refused) and 1,036 score overlays. Every travel, chat, score message, homing book and /quick book was the same.
    - `retail_play_check.py` passed: all 3,227 steps are identical in the standalone build, 800 of them the new kinds.
    - The Linux proxy is clean: 199 standalone files.
- **The players' shields for the standalone (module R36, sixth assignment, part 2).** New engine-free `ShieldPlay` (`native/src/shield_play.{h,cpp}`, in `PORTED_MODULES` with `shield_sweep`) is what retail_player.gd's RetailPlayer does with an original client's Ironclad shield and its constructs' shields against a room's kernel shots:
  - `shield_rel(props, tables)` is `_native_shield`: the shown clip state's BOX_SHIELD boxes from its animation, or from its pose (IroncladPose), mirrored to its facing.
  - `shield_rects(rel, feet, construct)` is `shield_rects`, with `get_player_shields`' constructs.
  - `removable(props)` is WorldObject.shield_removable, from the row's props.
  - `tick(book, players, shots, frame, now)` is each player's `_physics_process` in order. Held shots whose 300 ms grace is over end (`["shield_end", oid]`, PlayerPose.held_due). Then each present, standing player with shields takes every shot its shields touch, swept over the shot's move since the tick before (ShieldPass's trail on the book, ShieldSweep) and held (`["shield_take", oid]`). A shot keeps its mark while it is listed. Shots come in two kinds: kernel shots (WorldObjects, by their rows) and Godot shots (an EgyProjectile's `net_bullet` shield flag and boxes: lane W's Graveyard shots), in SHOT_GROUPS' order.
  - `taken_at_end` is ShieldBlock.taken_at_end (a shot's own end in the step that crossed a shield). `shield_row` is a held shot's row.
  - Its tables (the Ironclad clip's state lengths and BOX_SHIELD boxes, IroncladPose's tables) come from `game/tools/shield_tables.gd`, exported by `native/standalone/tools/godot_export_shield_tables.gd` to `native/standalone/data/shield_tables.json`. `RetailPlay::load_shield_tables` reads them.
  - The tagged encoding gains PackedFloat32Array (`pf32`).
  - For the run room (lane W's file): on `shield_take`, hold the shot (WorldObject.shield_hold: still, harmless; its encounter told of the SHIELD removal; its row as `shield_row`); on `shield_end`, remove it (REASON_SHIELD). Call `taken_at_end` where a kernel shot ends against a wall, the floor or its time.
  - Results:
    - The macOS universal build and ten-second boot passed.
    - The new `game/tools/shield_play_native_verify.tscn` passed 6/6:
      - the committed tables equal this build's;
      - 6,000 Ironclad reports (1,011 with a shield up) gave the same boxes and rects as a RetailPlayer's own `update_native` and `shield_rects()`;
      - 3,000 shots gave the same removability as WorldObject's;
      - 60 rooms of 40 physics frames of real RetailPlayers, WorldObject shots and net_bullet shots, each player's own pass called in order, gave the same takes and ends every frame: 95 takes (25 of them Godot shots), 71 grace ends, and 1,006 at-end checks (kernel shots) with 6 taken. No tick-edge cases occurred.
      - There were no script errors.
    - `retail_play_check.py --record` passed: all 1,000 ShieldPlay steps are identical in the standalone build. The table export's `--check` passed. The Linux proxy is clean: 200 standalone files.
- **HomeRoom on a single-client server (module R37, the main session's home_trip_check).** Fast-forwarded to codex-port `0b0d2155` first. `home_trip_check.py` (`--max-clients=1`) found 4 extra rows and one differing row on the standalone's Home. On a Singleplayer server, retail_game.gd's Home has no shell creation stations: ensure_room frees room.gd's own and adds the four ShellStation pods only with `portal_keys` (more than one client). The Toaster's station stays either way. HomeRoom had them always, because its tables were exported from a 4-client hub.
  - `HomeRoom::open(owner, portal_keys = true)` now leaves out the four stations without `portal_keys` and gives CaptureRows the same `portal_keys`. The hub passes `--max-clients > 1`.
  - `godot_home_record.gd` gains a single-client owner (portal_keys off while its Home is built); `home_room_dump` opens each owner with its own `portal_keys`.
  - Results:
    - `home_room_check.py` passed: 14 owners and 6,362 CreateWorld rows identical. The single-client owner has 456 rows and 17 press targets, as in the Godot trip.
    - The hub's real Home trip on 4-client servers (`home_trip_check.py`'s trip at `--max-clients=4`) is identical: 460/460 rows in order. At `--max-clients=1` it needs session.cpp to pass `portal_keys` to `open`.
    - Boot passed; the Linux proxy is clean.
- **A player's death on the standalone (module R38, seventh assignment).** Fast-forwarded to codex-port `75c6ccf9` first. New engine-free `DeathPlay` (`native/src/death_play.{h,cpp}`, in `PORTED_MODULES`) is what retail_game.gd does with a death report and a revive, returned as actions, on FateRules, ShellFate, MissionRewards, PlayRules.show_score and PortalBook:
  - `died(hub, tables, ctx)` is `_player_died`: the fallen player's homing countdown goes without a line, then FateRules.death_plan picks the fall:
    - an AI teammate's `_bot_down` (`["bot_down", id]`);
    - a shared server's `_shell_lost`: show_score with its death XP (`["char_score", ...]`), the Spark where the shell fell (ShellFate.shell_lost), the XP, level and account score, a level-up's UC (save_now and its chat), the save, its chat, then `_mark_wipe` (the instance's portals marked wiped once nobody there has a shell; a room host's `wiped` event);
    - outside a mission, `_restore_shell(id, true)`;
    - Singleplayer's `_become_spark` while someone in the room still stands;
    - `_party_fell`: everyone in the room back in their shell at full health ("Everyone has fallen." with more than one), then `["travel", id, "eschaton"]` each, or `["rapid_restart", key]` under /rapid.
  - `revive` is game.revive (`_revive_lost` for a shared server's Spark, else a downed shell's `_restore_shell`). `revive_command` is "/revive ..." through the command model (RetailCommands.run's character check, `_revive_command`, then game.revive and its line). It is for a player who may type it: everyone on a single-client server; a shared server's admins, whose rights stay out. "/revive all" (the admins' `_revive_all`) is not here.
  - `arrival` is the death's part of `_travel`: dead_out, the Singleplayer fallen shell back (`_restore_shell(id, false)`), the new stand-in's mark cleared, and a shell coming into a wiped instance clears its portals' mark.
  - The stand-ins' "downed" meta is `hub.players[id].downed` and a `["downed", id, bool]` action.
  - `RetailPlay::died / revive / revive_command / arrival` wrap them; died makes show_score's tiers with the hub's `tier_of`.
  - Results:
    - The macOS universal build and ten-second boot passed.
    - The new `game/tools/death_play_native_verify.tscn` passed 3/3. Over 500 seeded rooms (shared and single-client servers, mission and other rooms, /rapid, AI teammates, room hosts, Sparks with lost or fallen shells, downed stand-ins, homing countdowns, wiped portals), 1,181 events gave the same server calls as retail_game.gd's own functions, and the same characters, downed set, countdowns, portals and stand-in marks after each. They included 128 lost shells (51 level-up UC), 106 Sparks, 40 party falls (62 /rapid restarts, 65 trips to Eschaton), 56 fallen teammates, 26 wipes, 36 revives, 165 /revive lines and 17 cleared wipes. There were no script errors.
    - `retail_play_check.py --record` passed: all 584 recorded DeathPlay steps are identical (299 deaths, 96 revives, 84 /revive lines, 105 arrivals) in the standalone build.
    - The Linux proxy is clean: `death_play.cpp`, and 208 standalone files.
    - The hub calls (what to call on a type 134 report, a /revive, every trip, and what to do with each action) are in the shared notes, `r38-death-hub-wiring.md`.

## port-missions-b (round 4): the Godot-driven runs in native/standalone

Lane MB, after merging codex-port (127afab1, then a5311095 with compat's hash). The rooms Godot itself drives, hosted without Godot, with the interface of lane W's `standalone::RetailRunRoom` (`open`, `create_world`, `frame`, `publish`, `spawn_feet`, `art_pvid`, `player_row`, `arrived`, `damage`, `destroyed`, `interact`, `take_*`), so the hub opens either the same way.

- **`standalone::GodotRunRoom`** (`native/standalone/server/godot_run_room.{hpp,cpp}`):
  - The Fungus Cave runs' rooms (`efc_run`, `fc_run`; their boss, CaveBossMission, is refused for now): WorldRunState's plan (the manifest's compiled or basket plan through `RunRules::compiled_plan`, the Elite run's secret door floor through `SecretRooms`), the room's recipe (`EfcFloor::build` for the Elite floors, else the recorded room), Room._build_world_room's partition, the RunObjects store, and FullRun.begin and step for a Godot run: walk-in doors, MB13's machines on the store (`cavefsm::StoreRoom`), `_refresh_links`, `_check_boundaries`. Each object the store's own step ends (a lifetime, a projectile blocked by terrain) is reported to the machines in the objects' order, as `WorldObject.remove(reason, true)` reports it, so a droplet stopped on terrain leaves a small slime.
  - The Underground Base missions (`dumb_wave`, `dumb_normal_wave`, `dumb_mid`, `dumb_boss`; role `entry`): `dumbmission::Wave`, `Mid` and `Boss` (below) on a `dumbmission::StoreHost`, with the room built from the mission's world, its template rows, its dynamic and spawn ids, and its arrival (`Room._arrival_point`: `WorldRoom.spawn_point`).
  - The publication and the CreateWorld are retail_game.gd's `_objects`, `_cap_hp_objects` and `_world_props`, as `run_room.cpp` carries them out (a copy, so neither lane edits the other's file; a shared helper is the obvious next step). A mission's art is its map's pvid and its invultime RoomProperties' (4000, the boss room 5000).
  - `player_row` adds `box`, the hurt box the machines and robots see (`PlayerHurt.box` of retail_player.gd's stand-in).
  - The boss room's pad anchors carry retail_game.gd's `_boss_telepad_reactions` (as RetailRunRoom's for the run versions of the room).
  - Notes for the hub: `travel`, `leave`, `victory` (once, WorldHost.declare_victory; its chest is the hub's), `drop` (a cave kill's drop roll, with `can_drop`: the roll and its pickups are the hub's, as pickups are retail_game.gd's captured nodes), `drop_supply` (a robot's kill), `secret_pile` (a secret room's pile: not placed yet). Effects: `["sound", id, name]`, `["title", text, x, y]`.
- **`dumbmission::Wave`, `Mid`, `Boss`** (`native/src/mb_dumb_missions.{h,cpp}`, `mb_dumb_boss_b.inc`): DumbWaveMission, DumbMidMission and DumbBossMission (the pack, `_prepare`, the 1/60 s slices and their queue, the controller events, `_spawn_batch`/`_batch_region`/`_choose_spawn_species` (the normal room's roster), `_spawn_npc` with `species_props`, the telepads' art and reset, `open_doors`, the mid's pieces, shields, balls and paths; the boss room's heavy, curtain, boss parts, stages and armour, eye, laser/drop/lob attacks, waves, death program and boss guard (the object's `refusing` meta)) with DumbRoom's script-side helpers (with `_command` and `_move`), statement for statement, on MB14's `dumbroom::Room` and the MB9-MB11 controllers. The boss's `B` table is generated from the script's const. Engine-free; Godot keeps the scripts.
- **Tools**: `tools/godot_run_room_dump.cpp` (run_room_dump's command line and JSON), `tools/godot_run_room_build.sh`, `tools/godot_run_room_check.py` (run_room_check.py's checks with this dump; mission maps through `tools/godot_mission_room_record.gd`, lane W's recorder with a mission's own address and arrival). `--hits=PERIOD:DEALT[:VID,...]` deals both sides the same seeded hits (the store check's frame by frame comparison then covers damage, kills and their consequences).
- **PORTED_MODULES**: `mb_cave_fsm.cpp`, `mb_cave_fsm_store.cpp`, `mb_dumb_room.cpp`, `mb_dumb_wave.cpp`, `mb_dumb_mid.cpp`, `mb_dumb_boss.cpp` (MB11 uses its `motion_position`), `mb_dumb_missions.cpp`; and `efc_floor.cpp`, `secret_rooms.cpp`, which the cave room reads.
- **Compat**: the one gap was Variant/Array `hash()` (compat's was not Godot's: hash([12345, "entry"]) gave 4134388490 against 1965865368, so every basket pick, EfcFloor and SecretRooms seed and cave machine seed differed). Reported with Godot 4.7's algorithm and test vectors; the main session added it (a5311095). The RNG draws, float Vector2 math and godot-cpp's `sort_array.hpp` were already right.
- Checks, seed 12345 (all against Godot: the CreateWorld of the hub's `/map` trip; the store and every publication frame by frame against Godot's own room, `--player`: one player standing at the spawn):
  - `fc_run`, all 11 rooms (entry, floor1-8, secret, exit): CreateWorld identical; 600 frames identical, store and publications. `secret`: every row identical, but Godot's recorder logs 249 script errors there (its SecretPile loot calls `item_type` on null in a background room): a Godot-side tool limit, not a difference.
  - `efc_run@entry`: CreateWorld identical (397 rows); 1800 frames identical (96,013 store rows, 252,273 published).
  - `dumb_wave`, `dumb_normal_wave`, `dumb_mid`: CreateWorld identical (56, 40, 18 rows); 1800 frames (30 s, the countdowns, waves of robots, the Betty's assembly and attacks) identical: 27,371 / 27,621 / 9,608 store rows, 36,987 / 36,035 / 15,618 published.
  - `dumb_boss`: CreateWorld identical (70 rows); 3600 frames identical (64,403 / 86,021).
  - With `--hits` (the same seeded hits on both sides): `dumb_boss` 3600 frames on the heavy (76,243 / 97,861) and 14,400 frames (4 min) on the heavy and the boss (154,503 / 176,121) identical; `dumb_wave`, `dumb_normal_wave`, `dumb_mid` 3600 frames, `fc_run@floor2` and `efc_run@floor3` 1800 frames, every store and published row identical (127,819 / 277,468 and 157,476 / 396,674 for the two cave floors). Where a kill rolls a drop, Godot's recorder logs script errors (MissionDrops' pickup calls `item_type` on null in a background room): a Godot-side tool limit; the rows still match.
  - Seed 777: `fc_run` entry, floor3, floor6, `dumb_wave`, `dumb_mid`: CreateWorld and 600 frames identical.
  - Boot clean; the standalone tree builds and links with every module above (`scons`); `linux_check.sh --standalone` clean (131 files) and the Godot build's pass clean on the lane files.
- Not yet: the Fungus Cave runs' boss room (CaveBossMission, nested in FullRun: about 420 lines of glue on MissionEvents); the Underground Base boss's own stages were not reached in the checks (the heavy falls, but the boss does not come out while the checks' player stands at the spawn, on both sides alike); the drops' and piles' pickups; a teleport between Underground Base pads (on the original client's server its pad's reaction moves the player and the script does nothing more); co-op hit points and the server's own hit credit (as RetailRunRoom).
  - For native/standalone (the main session's compat): exact sorts need Godot's SortArray and `callable_mp` dispatch in compat (its `bs_sort_custom` is `std::sort`); a few Callables remain (`players_script` on malformed snapshots only, DumbBoss `weighted_pick`, LabHard `map_event` and `available_claws`).
- **The login catalogue, engine-free (module IP14, asked for by the main session).** The new `LoginCatalogue.build()` (`native/src/login_catalogue.cpp`) makes the 6 CharacterDescriptions and 292 ItemDescriptions a hub login gets, as `retail_game.gd configure_starting_character` installs them into StarBreakServer, without Godot: the bundled practice catalogue (`sc_reference.zip data/catalogue/*.jsonl`, 4 and 232), then the retail catalogue (IP8's additions; its items from IP3's table), the Santa hat (`RetailShop.santa_description` on the live hat's row), the skins (`SkinShop.item_description` on row 278) and the extra shells (`ExtraShells`' CharacterDescriptions and gear, then every body and mobility item and the Toaster's hats widened to the Toaster, as `ExtraShells::install` does through the server). Its book follows StarBreakServer's own rules: bundled payloads kept as recorded and found by name and loot clip, an added description needing an unused type and a name, encoded by `StarBreakProtocol` and appended, a replaced one re-encoded in its place. The item definitions it needs are IP3's generated table (`tools/item_catalogue_export`; `item_catalogue_native_verify` fails while the table is stale). It replaces the standalone hub's `data/retail_catalogue.jsonl` recording. Results:
  - The new `research/tools/wire/login_catalogue_wire_check.py` passed: the builder (dumped by the new `game/tools/login_catalogue_export.tscn`) answers 6 characters, 292 items and no errors; its 298 frames are, byte for byte and in order, the ones a fresh Godot hub sends a login; and the standalone's committed recording is the same text.
  - The ten-second boot passed. Both Linux proxies are clean, and the file passes the standalone syntax check. Standalone it needs `extra_shells.cpp`, `hat_shop.cpp`, `skin_shop.cpp`, `retail_shop_record.cpp`, `starbreak_protocol.cpp` and IP8's dependencies.
- **The command model's save and write, engine-free (module IP15).** Every chat command does `read_native`, `before = save_data(false)`, the command, then `write_native(before, ...)` (`retail_commands.gd`). `RetailModel` gains `save_data(state)` (P3's `PlayerSaveData.character`, now generic over how an item is saved: `character_plain` saves a plain model's item fields; the Godot `character` is unchanged on top of the same body) with `_remember_shell_loadout` applied to the state first, and `write_native(state, before, replace_items, names)` (P6's `write_changes` of the changed fields into the state's document, then IP11's rest). `fresh()` gains the members `save_data` reads. A plain model's `shell_storage` is an untyped Array (the model's is `Array[String]`), the same values and JSON. Results:
  - `retail_model_native_verify` now passed 7/7: over 1,500 documents `save_data` of the plain model equals the Godot model's (by value and JSON text), and after a command's changes to the fields `write_changes` writes (EC, UC, hit points, name, admin invulnerability, implant slot, hat, keys, boosts) `write_native` equals the model's, with `replace_items` on and off.
  - P3's `player_save_data_native_verify` 6/6 and `save_code_verify` 229/229 passed on the refactored `character`. The ten-second boot passed. Both Linux proxies are clean, and both files pass the standalone syntax check.
- **A save applied to the command model, engine-free (module IP16).** `RetailModel.apply_save(state, data)` is `RetailCharacter.apply_save_data(data, false)` (`/loadcode`, and the starting profile's grant) on a plain model: the bays at PlayerStats' four around the base call, `_save_readable` (the version and P1's `shape_ok`), P4's plan and its assignments, `_initialize_shell_cosmetics` and `_initialize_shell_boosts`, P4's `apply_boosts`, IP4's item plan made into items (`ItemCatalogue.create_item` / `create_form`, gear its shell cannot use dropped), the Ironclad's and Fabricator's welcomes (their stock kits' base items, their bays), the Home chests and P2's recompute. It answers [loaded, the new state], or null where the script would stop on a type error. With IP12, IP15 and IP16 a no-Godot server has the chat commands' whole model cycle: read, save, apply a save, write. Results:
  - `retail_model_native_verify` passed 8/8: over 1,500 saves (the model's own, from other versions, with the starting profile over them, legacy saves without per-shell loadouts, without the Ironclad and Fabricator joined, other shells) applied to the same state, the plain model loads exactly when the Godot model does (1,371) and ends equal to its members.
  - The ten-second boot passed. Both Linux proxies are clean, and the files pass the standalone syntax check.

## port-missions-a (round 2)

Lane MA (2026-11-22, branch `claude/port-missions-a-3a5a83`): `game/scripts/missions/city.gd`, `forest.gd`, `jungle_*.gd`, `hulk_*.gd`. Each mission's fight controller moves whole into a native class that keeps the script's own state (actors as Dictionaries, doubles, the same `RandomNumberGenerator` draws in the same order), so every event it returns is the script's event. The GDScript classes stay as the reference behind `BARSTEAK_GLUE_NATIVE=0` (or `-- --no-native`, or a library without the class). Logs are in this worktree's `builds/ma/` (untracked).

This session may not run `git add`/`git commit`, so each verified module is prepared as a commit under `builds/ma/series/` (`MA<n>/`: the module's files as verified and its message); `builds/ma/series/make_commits.sh` makes them in order on this branch, leaving `game/bin` out.

MEASURED while porting: on macOS clang fuses a `sin` and a `cos` of one angle into one `__sincos_stret` call, whose last bit can differ from the separate calls GDScript makes (two clone positions 1 ulp apart after 15 s). The controllers call them through volatile function pointers so they stay separate.

- **MA1 `CityController`** (`native/src/ma_city_controller.cpp`): city.gd's `Controller` (session, damage, native destroys, shots, missiles and flak, bombs, the worm, crates, collision and the grids, flyers, skiffs, infantry, hawks, copters, the wire pass) and `MidController` (sentries, lanes and carts, the Overseer's leaps, holograms, the centre jump, the time-gated death). `CityMission._native_controller()` uses it for the mid fight (the Elite and normal Vanquished floor 5, and the standalone city_mid).
  - `set_players` answers null where the script stops on a type error, leaving the players before the bad row, as the script does.
  - Checks: `city_controller_native_verify` (new) 25/25 mid fights, Elite and normal, each run to its end on both controllers from one seed: 39,357 steps, 234,493 events, 18,011 hits (0, negative, NaN, INF, repeated event ids among them), 2,026 native destroys, 376 malformed player rows whose script errors all match native nulls, the whole controller state compared every 30 steps. Against pure GDScript (`-- --no-native`, no MissionKernel/MissionGrid) 13/13. Boot (ready, 0 script errors); `vq_run_game_verify` 96/96, `evq_run_game_verify` 69/69; `linux_check.sh` clean.
- **MA2 `CityController`, the boss fight**: city.gd's `BossController` (the opening troopers, the two transports with their skiffs, infantry, copters and flak missiles, the 4000-damage/56-s tank gate, the Grand Overseer's claws and arms, three rounds of falls, bombs and downward volleys, the explosion and the corpse) in the same class. `CityMission` now uses it for both fights (`NATIVE_KINDS`).
  - Checks: `city_controller_native_verify -- --kinds=boss` 13/13 fights, Elite and normal, each to its end (all three rounds): 50,039 steps, 141,635 events, 37,928 hits, 548 malformed player rows matched to script errors; against pure GDScript 5/5. Boot (ready, 0 script errors); `vq_run_game_verify` 96/96, `evq_run_game_verify` 69/69 with both fights native; `world_native_verify -- --maps=city_mid,city_boss` identical (its native run now has the native controllers: step p50 0.27 against 0.69 ms on city_mid, 0.56 against 1.31 ms on city_boss).
- **MA3 `HulkController`** (`native/src/ma_hulk_controller.cpp`): hulk_mid.gd's `Controller`, the Seekers (activation by range or hit, the target by damage dealt, the pause/dash/glide chase, fans every 6.18 s, the 30000-damage/50-s stage gate, summons of four minis, the 10000-more/70-s death). The Seekers stay Dictionaries in `bosses`, which the mission moves itself and reads for their hit points; `bosses`, `rule`, `players`, `state` and `time` are properties. `HulkMidMission._new_controller()` uses it for the Graveyard mids (Elite and normal) and the standalone hulk_mid. The EGY run's mini-Seekers (`full_run_egy.gd`, lane MB) still make the script's `Controller`, for its players only.
  - Checks: `hulk_controller_native_verify` (new) 19/19: 16 fights, Elite (two Seekers) and normal (gy_run's one), 57,876 steps, 67,413 events, 37,443 hits, the Seekers moved between steps as the mission moves them, 668 malformed player rows matched to script errors, 12 fights to both deaths (the others take a NaN or INF hit, which leaves the stage damage NaN on both controllers, as in the script). Boot (ready, 0 script errors); `gy_run_game_verify` 55/55, `egy_run_game_verify` 49/49, `seeker_hp_verify` 6/6; `world_native_verify -- --maps=hulk_mid` identical (step p50 0.47 against 1.04 ms); `linux_check.sh` clean.
- **MA4 `HulkRoom`** (`native/src/ma_hulk_room.cpp`): hulk_mid.gd's session around the Seekers: the 60 Hz slices and the walls of each slice, the conduits' volleys every 7.0/7.53 s, the plasma lasers (wire-rounded speeds, dropped far out of the room), the mini-Seekers' launch, chase cycle and trails, the Seekers' moves against the walls and their fans and deaths, hits on Seekers, conduits and minis, the client's own destroys (a laser blocked, killed or timed out by the client flies on as a new one), and the victory. It changes the mission's own Dictionaries and returns the WorldHost calls in order as effects (`_apply_effects`); the host only receives them. The script functions stay as `_step_script`, `_step_actors_script`, `_on_damage_script`, `_on_native_destroy_script`. The EGY run's minis (`full_run_egy.gd` calls `_step_actors`) use it too.
  - Checks: `hulk_room_native_verify` (new) 17/17: 16 rooms, Elite and normal, all to the switch, two missions on recording WorldHosts, 50,669 steps, 74,174 host calls identical in order, 42,534 hits, 2,979 client destroys, 1,533 direct EGY-style `_step_actors`, the whole mission state compared after every call. Boot (ready, 0 script errors); `gy_run_game_verify` 55/55, `egy_run_game_verify` 49/49, `seeker_hp_verify` 6/6; `world_native_verify -- --maps=hulk_mid` identical; `linux_check.sh` clean.
- **MA5 `ForestController`** (`native/src/ma_forest_controller.cpp`): forest.gd's `Controller`, both Fire Forest fights of the standalone forest_mid / forest_boss missions: the Goblin Master's frogs, seeds and ground seeds by range, its 1000-damage gate and death; the Goblin Mother's rock platforms, jumps between pillars, lobs and goblings, the cocoon at her first gate, the low and high flights with firebombs, the pillar slams, the death seek and fall; the frogs', goblings', flames', tails' and projectiles' steps and impacts. It uses MissionKernel's forest helpers (platform rise, walking, embedding, sweeps) where the script does. The lob order comes from `Array.shuffle`, Godot's global generator, as the script draws it.
  - Checks: `forest_controller_native_verify` (new; Godot's global generator seeded alike before each controller's step) 33/33: 16 fights to their end, 59,621 steps, 718,692 events, 28,445 hits, 2,668 native destroys, 604 malformed player rows matched to script errors; against pure GDScript (`-- --no-native`) 13/13. Boot (ready, 0 script errors); `world_native_verify -- --maps=forest_mid,forest_boss` identical; `linux_check.sh` clean. No run game verify covers these standalone rooms.
  - `mission_hz_verify` (60 Hz against 20 Hz host ticks) gives `[FAIL] city_mid watch` with the native controllers, and the identical result (create/remove within 867/11117 ms, worst 1917.6 px, object 2298 at 28.70 s) with `BARSTEAK_GLUE_NATIVE=0`: it predates this lane. Its other rows seen so far passed (`cave_boss` both, `city_mid kill` ok~, `city_boss watch`); the full run was stopped for the machine-load rule.
- **MA6 `ForestPack`** (`native/src/ma_forest_pack.cpp`): forest.gd's `Pack._generate`, the seeded Fire Forest rooms: the mid's stepped floor or cave, cliff, gate and portal; the boss's four pillars (two high), perch, ragged and cut columns, spawner floors, exit bay and the Goblin Mother's pillar; then r4's terrain shell (full collision solids, only the ground's edge cells drawn, merged into runs). Engine-free (`ForestPack.generate(kind, seed, dynamic_templates)`); `Pack._generate_script` stays the reference.
  - Checks: `forest_pack_native_verify` (new) 3/3: 1,500 seeds a room kind (negative and 62-bit ones among them), templates, scene and next id identical by var_to_str and == (19 distinct mid layouts, 137 boss). Boot (ready, 0 script errors); `world_native_verify -- --maps=forest_mid,forest_boss` identical; `linux_check.sh` clean.
- **MA7 `HulkPack`** (`native/src/ma_hulk_pack.cpp`): hulk_mid.gd's room roll, `Pack.rolled_objects` with `trap_visual`, `quarter_turn`, `body_bounds` and `seat_side`: each conduit slot's directions from the seed (floor and ceiling one way, walls up, down and mostly inward), its native asset by ports, and the wall conduits seated by their visible pipe. Engine-free; `Pack._rolled_objects_script` stays the reference. The Graveyard runs' mids and the EGY run's mini-Seeker host roll through it.
  - Checks: `hulk_pack_native_verify` (new) 5/5: 4,000 seeds on the Elite pack and 4,000 on the normal one (3,963 and 3,957 distinct rolls), the helpers on 310 inputs (every port set, side, angle and facing; -0.0 kept), and a mission's room alike either way. Boot (ready, 0 script errors); `gy_run_game_verify` 55/55, `egy_run_game_verify` 49/49, `seeker_hp_verify` 6/6; `world_native_verify -- --maps=hulk_mid` identical; `linux_check.sh` clean.
- **MA8 `JungleMidController`, `JungleBossController`** (`native/src/ma_jungle_controllers.cpp`): the Elite Strands controllers. The mid's: the Swirl's thirteen bars, waves, recoveries, motions, egg casts and victory on a queue ordered by time and arrival. The boss's: sweeps and holds over four phases with time-and-damage gates, the kill arming, the lane choice (a player group's height or a uniform legal lane, 816 px from the last from the third sweep), and the snake, skitter and fireshot waves on exponential and cooldown clocks. `ctl` is now `Object`-typed; the fields the sessions read and set (`broken`, `hp`, `state`, `phase`, `worms`, `kill_unlocked`, `phase_damage`) are properties.
  - Checks: `jungle_controllers_native_verify` (new) 26/26: 12 mid and 12 boss fights, 132,163 steps, 66,110 hits, 1,270 eye-worm deaths, player heights with gaps, NaN, INF and text, the whole state compared after every call; 21 fights won (the three that took a NaN hit stall in phase 1 on both). Boot (ready, 0 script errors); `world_native_verify -- --maps=jungle_mid,jungle_boss` identical; `linux_check.sh` clean.
- **Milestone after MA8**: the 19-scene set (`builds/codex-port/milestone-7/scenes/run.py`, run one scene at a time under `milestone.lock`) all pass with 0 script errors, among them `etl_retail_mechanics_verify` 15/15 and `mission_drops_verify` 289/289, and `eff`/`ff`/`est`/`st`/`gy`/`egy`/`vq`/`evq_run_game_verify`, which play this lane's rooms inside the runs.
- **MA9 `JunglePack`** (`native/src/ma_jungle_pack.cpp`): the Elite Strands rooms' rolls, engine-free: `platform_slabs` (jungle_common.gd: a platform's collision slabs from its visual), `mid_roll` (jungle_mid.gd's seeded Swirl room: the mouth's place, platforms, stone pushers, pits, fauna mix) and `boss_roll` (jungle_boss.gd's: lanes, pillars, the eye-worms' seats, the fauna). `_roll_script()` stays the reference.
  - Checks: `jungle_pack_native_verify` (new) 4/4: 402 slab sets and 1,500 seeds a room (negative and 62-bit ones among them), rooms identical by var_to_str and == (1,174 and 1,266 distinct fauna mixes). Boot (ready, 0 script errors); `world_native_verify -- --maps=jungle_mid,jungle_boss,city_boss` identical; `est_run_game_verify` 22/22; `linux_check.sh` clean.
- **MA10 `JungleRoomNative` (the mid), `JungleOrbit`** (`native/src/ma_jungle_room.cpp`): jungle_mid.gd's session over jungle_common.gd's `JungleRoom` (the fauna, the actor transport): `_prepare`, the 60 Hz slices, the Swirl's orbiters on their rings (`JungleOrbit`, r4's orbits.py), transits, ellipses and lunges, the eggs, larvae, chrysalises and spitters, the hives, hoppers, skitters, pods and shots, the stone pushers, hits on all of them, the client's own destroys and the victory. It changes the mission's own Dictionaries and returns the WorldHost calls in order as effects (`jungle_common.gd _apply_effects`); `_step_script`, `_on_damage_script` and `_on_native_destroy_script` stay the reference. Player nodes (`_refresh_players`) stay in the script.
  - MEASURED: godot-cpp's `RandomNumberGenerator::randf_range` returns a `float` (the engine's value is float32-exact: 2,000 of 2,000 probes), and passed straight to `Math::deg_to_rad` it picks the float overload, so the angle was computed in float32 (a spitter's shot velocity 1 ulp off). Cast to double first; the same cast fixes `CityController`'s small-flak spread (MA2), which `city_controller_native_verify` had not reached because the copters always died (it now spares some kinds a fight: 4 boss fights identical with 6 small-flak splits).
  - Checks: `jungle_room_native_verify` (new) 9/9: 8 rooms to the victory, 17,164 steps, 770,341 host calls identical in order, 3,593 hits, 672 client destroys, the whole mission state (actors with their orbits, counts, pincers, the worm's motion, the mouth, the controller) after every call; against pure GDScript (`-- --no-native`) 5/5 (1,027,698 calls). Boot (ready, 0 script errors); `world_native_verify -- --maps=jungle_mid,jungle_boss,city_boss` identical (jungle_mid step p50 0.51 against 1.53 ms); `vq_run_game_verify` 96/96, `evq_run_game_verify` 69/69, `est_run_game_verify` 22/22; `linux_check.sh` clean.
- **MA11 `JungleRoomNative`, the boss** (`native/src/ma_jungle_room.cpp`): jungle_boss.gd's session over jungle_common.gd's `JungleRoom`: `_prepare` (solids, ledges, bounds, pit, the eye worms' chains, hives, skitters, the boss's parts and hit points, the pincers), the 60 Hz slices with the controller's events (the boss's passes over its lanes, the parts following at their gaps, holds, snake, skitter and fireshot waves, fireshots that split, the kill and the death sequence), hits on the parts (the controller's damage, the parts' hit points every 50 ms) and on the fauna, the client's own destroys (pods fire, fireshots split, a snake's chain goes with it) and the defeat. `_sync_boss_guard` (it marks the host's objects) and `_refresh_players` (player nodes) stay in the script, called between the native calls; `_step_script`, `_on_damage_script` and `_on_native_destroy_script` stay the reference.
  - godot-cpp's `Dictionary::operator[]` puts a null value under a missing key, where GDScript's `actors[head]` stops with an error: in a room given no world (no boss parts) the native pass left a null row that later crashed the step. The pass now stops where the script stops (the one unguarded read in the boss room).
  - `jungle_boss_room_native_verify` had hit the eye worms before the controller existed (no players yet), which leaves the room asleep on both sides; hits and client destroys now come once the controller is there, as players' hits do.
  - Checks: `jungle_boss_room_native_verify` (new) 7/7: 6 rooms (one with no world), 4 to the boss's death, 60,730 steps, 3,245,667 host calls identical in order, 15,867 hits, 2,374 client destroys, the whole mission state after every call; against pure GDScript (`-- --no-native`) 4/4 (3 rooms, 1,422,375 calls). Boot (ready, 0 script errors); `world_native_verify -- --maps=jungle_boss,hulk_mid,city_mid` identical (jungle_boss step p50 0.97 against 2.14 ms); `est_run_game_verify` 22/22; `linux_check.sh` clean.
- **MA12 `MissionExtras`** (`native/src/ma_mission_extras.cpp`): the map halves of the event dispatch, `CityMission.apply_extra` and `ForestMission.apply_extra`: how a controller's create, remove, destroy_once, cart path, motion path, platform push, boss death, sound, damage number and victory become WorldHost calls: the props a created object carries (its template, its own properties, place, facing, pose, lifetime and hit points; the worms' and anchors' keys taken out; server-side deaths for the city's enemies), which deaths drop supplies, the quiet removals, the removal reasons, and the missions' `created`, `retired` and `phase`. Every value it reads is checked first by GDScript's rules (`gds_rules.h`); where the script would stop on a type error it answers null before it changes anything and the script answers, error and all. `_apply_extra_script` stays the reference.
  - Checks: `mission_extras_native_verify` (new) 13/13: 12 fights on city_mid, city_boss, forest_mid and forest_boss (some kinds spared a fight, so copters, skiffs, frogs and goblings live and die), 621,438 events, 31,112 of them mutated (keys gone, values of the wrong type, actors that are not Dictionaries, unknown kinds), each given to a script and a native mission on recording WorldHosts: answers, 42,146 host calls and `created`/`retired`/`phase` identical, and all 9,931 native deferrals matched to script errors. Boot (ready, 0 script errors); `world_native_verify -- --maps=city_mid,city_boss,forest_mid,forest_boss` identical; `vq_run_game_verify` 96/96, `evq_run_game_verify` E96/96, `eff_run_game_verify` 22/22; `linux_check.sh` clean.
- **MA13 `HulkRoom.setup`, `HulkRoom.bootstrap`** (`native/src/ma_hulk_room.cpp`): the rest of hulk_mid.gd's logic: `objects()` past the roll (the conduits' 800 hp and first shot, the walls as the fixed solids and this tick's, the room's bounds as a float32 `Rect2`, the objects in id order) and `step()`'s bootstrap (each Seeker created where the controller holds it, with the first stage's damage to go as its hit points, and its actor row). Null, with nothing changed, where the script would stop on a type error; `_setup_script` and `_bootstrap_script` stay the reference, and an older library without the methods keeps them.
  - Checks: `hulk_room_native_verify` (objects() now on each mission's own path, its output and `fixed_solids`/`_bounds_mp` compared too) 13/13: 12 rooms, Elite and normal, all to the switch, 12 setups and bootstraps identical, 37,562 steps, 56,630 host calls identical in order. Boot (ready, 0 script errors) and `world_native_verify -- --maps=jungle_boss,hulk_mid,city_mid` identical (with MA11's checks); `gy_run_game_verify` 55/55, `egy_run_game_verify` E55/55, `seeker_hp_verify` 6/6; `linux_check.sh` clean.
- **MA14 `MissionExtras.city_normal_rules`, `city_solids`** (`native/src/ma_mission_extras.cpp`): the rest of city.gd's logic, `objects()`'s tables past their loading: `_apply_normal_rules` (the normal Vanquished's encounter rules over r4's entity sections and its species' hit points, damage, hitbox damage and armor over the templates and dynamic templates, on copies so the shared WorldData cache keeps r4's) and the terrain's solids (terrain type 1 but the barricades) and ledges (type 2) in id order. Null, with nothing changed, where the script would stop on a type error; `_apply_normal_rules` and `_solids_script` stay the reference.
  - Checks: `city_tables_native_verify` (new) 6/6: both rooms with r4's numbers and with the normal Vanquished's, whole `objects()` and the controller identical; 1,500 mutated table sets (rules and species of the wrong type, sections the room lacks, templates that are not Dictionaries, vids and terrain numbers of every type, keys that are not numbers) identical, with 683 rule and 270 solid script errors each matched by a native null. Boot (ready, 0 script errors); `world_native_verify -- --maps=city_mid,city_boss` identical; `vq_run_game_verify` 96/96 (the normal rules), `evq_run_game_verify` 69/69; `linux_check.sh` clean.
- **Milestone after MA14**: the 19-scene set again all pass with 0 script errors (one scene at a time under `milestone.lock`; `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289, every run game verify at its full count).
- **Lane MA is done**: nothing portable is left in city.gd, forest.gd, hulk_mid.gd, jungle_common.gd, jungle_mid.gd or jungle_boss.gd. What stays in GDScript, and why:
  - The reference copies behind `BARSTEAK_GLUE_NATIVE=0` (each `Controller`/`MidController`/`BossController`, `Orbit`, `Pack._generate_script`, `_roll_script`, `_rolled_objects_script`, `_step_script`, `_on_damage_script`, `_on_native_destroy_script`, `_apply_extra_script`, `_apply_normal_rules`, `_solids_script`, `_setup_script`, `_bootstrap_script` and the static helpers only they call): kept on purpose as the parity checks' reference and the fallback for an older library.
  - Engine-bound glue: `jungle_common.gd _refresh_players` (reads the players' `PlayerHurt` nodes), `jungle_boss.gd _sync_boss_guard` (sets meta on the host's `WorldObject`s), `_apply_effects` and the `apply_extra` wrappers (they make the WorldHost calls the native code returns), the `step`/`on_damage`/`on_native_destroy` wrappers that pick native or script.
  - Data loading (`WorldData.load` in `objects()`, `Pack._init`), `species_props`, and one-line accessors (`spawn_id`, `exit_id`, `boss_ids`, `dynamic_ids`, `chest_feet`, `current_targets`, `on_interact`'s `leave_mission`, `status`).
  - For lane MB: `full_run_egy.gd` still makes `HulkMidMission.Controller` (the script) for the EGY run's mini-Seekers; `HulkController.setup(pack, seed)` takes the same arguments.
- **MA16: codex-port's tip and the deployed city.gd** (base now codex-port `68b47797`, which has `main` as deployed, snap58): this worktree took codex-port's tip file by file (264 files; city.gd, register_types.cpp and this file merged three ways, both sides kept), and the native code took snap58's city.gd changes: `CityController` gives the normal Vanquished's flak its own hit (`projectile.flak_large_damage` / `flak_damage`, as a shot's `properties.damage`), reads the ball's hammer hit and the Grand Overseer's waking body hit from their templates (r4's 15 and 45 stay the defaults), and skips the sand worm when `entities.worm.enabled` is false; `MissionExtras.city_normal_rules` falls back to the floors' `species` table for a vid the rooms' own table lacks (the mid's evil cart: 15, not r4's 25).
  - Checks: `city_controller_native_verify` 25/25 mid fights and 25/25 boss fights (Elite and normal, 104,551 boss steps, 78 flak splits) on the deployed city.gd; `city_tables_native_verify` 6/6 (mutations of the floors' table added); boot (ready, 0 script errors); `world_native_verify -- --maps=city_mid,city_boss` identical; `vq_run_game_verify` 112/112, `evq_run_game_verify` 69/69; `linux_check.sh` clean.
  - For the commits: MA1-MA15 sit on this branch's old base (`30920bc5`). Merge codex-port `68b47797` into the branch before MA16 and take MA16's copies of city.gd, register_types.cpp and PORT_PROGRESS.md on conflict.
- **MA17: the engine-free entry points** (`native/src/ma_fields.h`): every native entry point of this lane that took the GDScript mission or pack as an `Object` (the controllers' `setup`, `HulkRoom`, `JungleRoomNative`, `MissionExtras`) now takes a `Variant`: the mission object, as before, or a plain Dictionary of the same field names, which is what a host without Godot holds (compat's `Object::get` answers null). The containers go in as they are and are changed in place; the scalars a call moves are written back into the Dictionary. Each GDScript adapter names its form's contract (``city_tables` 6/6, `mission_extras` 9/9, `hulk_controller` 19/19, `hulk_room` 13/13, `forest_controller` 13/13, `jungle_controllers` 26/26, `jungle_room` 5/5, `jungle_boss_room` 4/4, `city_controller` 17/17 mid and 17/17 boss (four fights a kind)_FIELDS`, ``city_tables` 6/6, `mission_extras` 9/9, `hulk_controller` 19/19, `hulk_room` 13/13, `forest_controller` 13/13, `jungle_controllers` 26/26, `jungle_room` 5/5, `jungle_boss_room` 4/4, `city_controller` 17/17 mid and 17/17 boss (four fights a kind)_BACK`, the pack's keys) and can drive the native code through it (`native_plain`, for the checks; the server keeps passing `self`). Also, for the standalone compat layer: `ma::index` stands in for `Variant::get_indexed` (Godot's own in the Godot build), the `VARIANT_ENUM_CAST`s are Godot-only, and the jungle room takes its generator as a `Ref`. Every `ma_*.cpp`, with `mission_kernel.cpp` and `mission_grid.cpp`, compiles against `native/standalone/compat`.
  - Checks, every parity check of the lane with `-- --plain` (the native side driven through Dictionaries): `city_tables` 6/6, `mission_extras` 9/9, `hulk_controller` 19/19, `hulk_room` 13/13, `forest_controller` 13/13, `jungle_controllers` 26/26, `jungle_room` 5/5, `jungle_boss_room` 4/4, `city_controller` 17/17 mid and 17/17 boss (four fights a kind). Boot (ready, 0 script errors); `linux_check.sh` clean.
- **MA18 `MaMission`: the lane's missions whole, without Godot** (`native/src/ma_mission.cpp`): what the GDScript adapters (hulk_mid.gd, city.gd, forest.gd, jungle_mid.gd, jungle_boss.gd over mission_adapter.gd) do around the native pieces, for a host without Godot: `open(map, seed, tables, world, options)` (the mission's `_init` and `objects()`: its tables, the rolls, the setup, the controller), `step(dt, players)` (the bootstrap, the players as each room reads them: centers, and the Elite Strands rooms' hurt boxes as `Rect2`s where the script reads nodes), `damage`, `native_destroy`, `interact`, and the accessors (`spawn_id`, `exit_id`, `boss_ids`, `dynamic_ids`, `current_targets`, `chest_feet`). Every WorldHost call comes back as an effect in order, `MissionAdapter.apply`'s generic events included (`MissionExtras` first, as `apply_extra`), and the boss guard's server-only meta as `[GUARD, ids, refusing]`. The state is the plain form of MA17, so a run can adjust it as full_run.gd adjusts the script's (`options.normal_rules`, the pack's tables). The Elite Strands rooms' GDScript constants (FAUNA, P, the vid lists) are generated C++ (`ma_mission_data.inc`, `tools/ma_mission_data_export`: floats by their bits).
  - For the standalone build: compat's `Array::shuffle` is `std::shuffle` on a random seed, so `ForestController` now spells out Godot's own shuffle (from the last item down, `Math::rand() % (i + 1)` on the global generator); and a compat Variant does not own the object it holds (a `Ref` stored in a row is freed when the Ref goes), so the Swirl's orbiters keep their orbit as a plain Dictionary of its fields, moved through one `JungleOrbit`. HulkRoom's supply drop (`[DROP_SUPPLY, feet]`, hulk_mid.gd names the map) is given its map in MaMission's form.
  - Checks: `ma_mission_native_verify` (new) 27/27: the five constant tables equal to the scripts', three fights a room on all seven (the Graveyard's and the city's second under the normal rules), 123,066 steps, 2,597,851 host calls identical in order, 44,365 hits, 4,709 client destroys, 622 uses, 28,040 boss-guard comparisons, the state after every call (the rooms' fields and the controllers' status), 0 script errors; `research/tools/ma/ma_mission_replay` (new; built by `build_replay.sh` against `native/standalone/compat` with no Godot) replays `tools/ma_mission_record`'s recording of all seven rooms (float inputs by their bits, vectors in the answers by their bits: compat prints a Vector2 at full precision where Godot prints 7 digits) 31,527/31,527 answers byte-identical (two seeds a room, 1,500 world ticks each); `forest_controller_native_verify` 13/13 with the spelled-out shuffle; `jungle_room_native_verify` 6/6 with the Dictionary orbits; boot (ready, 0 script errors); `world_native_verify` all seven rooms identical; `linux_check.sh` clean.
- **Milestone after MA18**: the 19-scene set all pass with 0 script errors (one scene at a time, `milestone.lock` in the LANES folder), on codex-port `68b47797` plus this lane: `vq_run_game_verify` 112/112, `evq` 69/69, `gy` 55/55, `egy` 49/49, `est` 22/22, `eff` 22/22, `ff` 58/58, `st` 50/50, `etl_retail_mechanics_verify` 15/15, `mission_drops_verify` 289/289 among them.
- **Lane MA for the no-Godot server (round 3, 2026-11-22)**: `MaMission` plays all seven of this lane's rooms with plain inputs and effects out, held to the GDScript adapters in Godot and reproduced byte for byte without Godot (MA18). What stays in GDScript, and why:
  - The GDScript adapters themselves: Godot's server keeps running them (with every native piece); `MaMission` is their engine-free twin, held to them by `ma_mission_native_verify`. A standalone host calls `MaMission` and applies its effects to its own store (`RunObjects`); wiring it into `native/standalone` (`PORTED_MODULES`: `ma_*.cpp`, `mission_kernel.cpp`, `mission_grid.cpp`, `world_room_data.cpp`, `world_json.cpp`; a host for the Graveyard and Vanquished fights and the ready missions) is the main session's.
  - The reference copies behind `BARSTEAK_GLUE_NATIVE=0`, as before.
  - Node-bound reads: `_refresh_players` (PlayerHurt nodes: `MaMission` takes their boxes), `_sync_boss_guard`'s `set_meta` (`MaMission` returns `[GUARD, ids, refusing]`), `WorldData.load` (`MaMission.tables_for` names the tables a host loads).
  - Lane MB's: `full_run_egy.gd` still makes the script `HulkMidMission.Controller` for the EGY minis (`HulkController.setup` takes the same pack, or a Dictionary).
  - Found in `native/standalone/compat` (the main session's; worked around here): a Variant does not own the object it holds (a `Ref` stored in a container dies with its last `Ref`); `Array::shuffle` is not Godot's algorithm; `JSON.stringify`/`str` print a `Vector2` at full precision where Godot prints 7 digits; no `Variant::get_indexed` or `VARIANT_ENUM_CAST`.
- **MA22 `MaRunRoom`: the Graveyard runs' mid** (`egy_run@mid`, `gy_run@mid`; base codex-port `d9a2cb90`): full_run.gd's Graveyard mid without Godot, in the run's `RetailRun` (`open_in`): the room is the recipe's world (WorldData.objects), and hulk_mid's fight plays on it (MaMission "hulk_mid" from the recipe's source seed, its objects_mp replaced by the room's rows, next_id = dynamic_id_start + 1000, gy_run's `mid-rules` over the pack as `_normal_graveyard_mid`); the fight's fall sets the run's mid_defeated and marks "mid" defeated (FullRun.step and `room_victory`); `_refresh_links`' Graveyard parts (a coloured gate drawn only once open; the switches' vid and interact from the activated colours and the mid's fall) and `_on_interact`'s switch (WorldRunState.activate).
  - The Graveyard state is the run's (lane W's rooms read it: the hall's yellow switch, the boss gate). RetailRun keeps it private, so I proposed four accessors to lane W (`activate(colour)`, `activated_colours()`, `mid_defeated()`, `set_mid_defeated()`); `ma_run_room.cpp` uses them as soon as RetailRun has them (a compile-time check), and until then keeps the state in the room itself (the mid's own links do not need it: the checks below pass either way).
  - Checks: `ma_run_room_check.py --map=egy_run@mid,gy_run@mid` PASS over 900 frames with a player and hits (47,0 store and 105,991 published rows identical); `--long` through the Seekers' death (7,200 frames: Godot's room won, its chest dropped; 12,051 store and 59,287 published rows identical); `--create-world` both CreateWorlds and LoadPVids identical to the Godot hub's `/map egy_run mid` / `/map gy_run mid`; `evq_run@mid` and `city_mid` rechecked; `linux_check.sh --standalone` clean.
- **MA22 `MaRunRoom`: the Graveyard runs' mid** (`egy_run@mid`, `gy_run@mid`; base codex-port `d9a2cb90`): full_run.gd's Graveyard mid without Godot, in the run's `RetailRun` (`open_in`): the room is the recipe's world (WorldData.objects), and hulk_mid's fight plays on it (MaMission "hulk_mid" from the recipe's source seed, its objects_mp replaced by the room's rows, next_id = dynamic_id_start + 1000, gy_run's `mid-rules` over the pack as `_normal_graveyard_mid`); the fight's fall sets the run's mid_defeated and marks "mid" defeated (FullRun.step and `room_victory`); `_refresh_links`' Graveyard parts (a coloured gate drawn only once open; the switches' vid and interact from the activated colours and the mid's fall) and `_on_interact`'s switch (WorldRunState.activate).
  - The Graveyard state is the run's (lane W's rooms read it: the hall's yellow switch, the boss gate). RetailRun keeps it private, so I proposed four accessors to lane W (`activate(colour)`, `activated_colours()`, `mid_defeated()`, `set_mid_defeated()`); `ma_run_room.cpp` uses them as soon as RetailRun has them (a compile-time check), and until then keeps the state in the room itself (the mid's own links do not need it: the checks below pass either way).
  - Checks: `ma_run_room_check.py --map=egy_run@mid,gy_run@mid` PASS over 900 frames with a player and hits (46,995 store and 105,991 published rows identical); `--long` through the Seekers' death (7,200 frames: Godot's room won, its chest dropped; 12,051 store and 59,287 published rows identical); `--create-world` both CreateWorlds and LoadPVids identical to the Godot hub's `/map egy_run mid` / `/map gy_run mid`; `evq_run@mid` and `city_mid` rechecked; `linux_check.sh --standalone` clean.
- **MA23 `maegy::Ship`: the Graveyard boss's Dropship without the engine** (G6, agreed with lane W; base codex-port `75c6ccf9`): `native/src/ma_egy_ship.{h,cpp}`, egy_ship.gd's EgyShip as plain state: the motion programs (the entry's legs, bobs, settles, the four slide halves, waits, the swoop from its 50 ms table with its height change, the crash sink and its re-triggered interact animation) and the parts riding the ship: 22 ledges (extend / retract on the 1782 ms animation, solid when it ends, timed re-extends, the one-way margin growing with the climb), five generators (closed, open, armed, closing, destroyed; damage, hit points, flash clock), their access panels (lit, armed, the press's latency, the generator's open), the turrets (wake, turn, hold, muzzle); EgyArena's turret_layout, choose_weapons, side_step, pick_weighted, swoop_table. The fight is asked through `ShipFight` (a turret's target, turrets_active, generator_destroyed, panel_used, sounds, crashed); the parts' bodies are the host's (ledge_rect, weakspot_rect, velocity, margin). EgyArena's constants: `native/src/ma_egy_arena_data.inc`, generated by `game/tools/ma_egy_arena_export.gd` bit for bit (a Vector4i is an Array in the standalone).
  - Checks: `game/tools/ma_egy_ship_verify.tscn` (probe `MaEgyShipProbe`, Godot-only) against egy_ship.gd's GDScript step: every constant; turret_layout over 300 seeds x 6 variants and pick_weighted on both spawn pools (rng states too); two ships through the same script (60 Hz Elite 3,400 frames; a 20 Hz host's 50 ms steps, normal, 1,150 frames: entry, bobs, swoops, settles, slides, a wait, the crash; ledges, panels, a generator opened, damaged, destroyed; turrets woken, turned, held; ledge_under, bay_spawn_feet, muzzle, random_explosion_point): PASS, 3,396,636 checks, every part after every step and every event identical. Standalone compile clean; `linux_check.sh` clean; boot clean.
  - Next (G6): the boss fight's schedule on lane W's mob room (EgyFight's opening, entry, door, programs, salvos, panels, bays and loaders, ledge drops, swoop jumps, crash, victory), the barrels, then the room in the standalone.
- **MA24 `maegy::BossFight`: the Graveyard boss fight without the engine** (G6, lane MA's part; lane MB hosts the room; base codex-port `75c6ccf9` + lane W's series5/0010 + lane MB's `a6869199`): `native/src/ma_egy_fight.{h,cpp}`, egy_fight.gd's EgyFight boss stage on lane W's `egymob::Room` (players' late views, mobs, drones, shots, drops, berserkers), MA23's Ship as the Dropship and lane MB's `egybarrel::Barrel` for the opening's barrels (the fight is their `egybarrel::Host`, stepping them after its own step): the opening (mechs and barrels from the seed), the entry and the door's timing, the hover's bobs and decisions (swoop, settle, slides with their ledge-pair retracts), the three salvo clocks firing charging shots on the turrets (csbullet and telegraph, scattershot spread, homing missiles), turret locks, the panels' schedule, the generators' deaths and the crash, the bays' first waves, timers, sleeps, wakes and the entity cap, ghosts becoming lizards and loaders on or above the ledge, bay engineers' drones from their own generators, the swoop's jumps, the ledge drops, the crash's explosions, the wreck (victory, ruin, the ship's bodies freed at the frame's end), the win's notes; `/set turrets|seeking|shotgun`. The ledges and armed generators are static bodies moved at once with the ship (margin grown by the climb, velocity the ship's); sounds as EgyShip.sfx lets them (one per name a physics frame, retail_game `_egy_sound`'s places); a generator hit draws its damage number's global `randi()`.
  - Interface for MB's host is written down in the shared notes (lane-MA-done.md, "Graveyard boss room").
  - Checks: `game/tools/ma_egy_fight_verify.tscn` (`MaEgyFightProbe`; run with `--fixed-fps`): the real EgyFight, seeded, art-free like the production server, two retail-like player stand-ins, the same hits and presses on both sides every frame (opening mechs shot, lit panels pressed, armed generators shot, a scavenger killed every 1.5 s, drones shot). Elite at 20 Hz, seed 4242: every compared value identical for 509 frames (25 s: the opening, the entry, the door, the first generator's death, the first waves); with Godot's broadphase order injected (`--godot-order`) also past frame 510. With mob/drone/shot positions allowed 0.01 px of drift, everything else exact (stage, clocks, schedule history, every generator's state: fight, drops, salvos, bays, ship; the ship and its 22 ledges, generators, panels, turrets; ghosts; the order of _mobs' children; sounds): identical to frame 896 (45 s, the second generator's death, 70 schedule events, 19 mobs), drift at most 0.0046 px. Normal at 60 Hz, seed 777: identical for 1,394 frames (23 s: the opening, the entry, the door, the first waves at the normal tier), then the same ledge-contact drift (0.02 px). Boot clean; `linux_check.sh` clean; the standalone compiles it.
  - Known differences, egyphys (lane W's physics port), not the fight: (1) the broadphase order (W's documented case; gone with `--godot-order`); (2) a mob placed exactly on a descending ledge ends 7e-5 px lower than Godot's; (3) frame 897: a crouching rpgscavenger straddling two overlapping row-3 ledges while the ship climbs at 124 px/s (one-way margin 9.23) is pushed 4.55 px above them by Godot and left on them by egyphys (ledge bodies bit-identical on both sides at that frame). Lane W also has to add the damage number's global `randi()` to `Mob`/`Drone::take_damage` (asked; the verifier shims it).

## port-missions-b (round 5): the Fungus Cave boss rooms in native/standalone

Lane MB, after merging codex-port 782526f0.

- **`cavemission::Boss`** (`native/src/mb_cave_mission.{h,cpp}`): CaveBossMission (`cave_boss.gd`: the pack, the claws' rounds, arms, flinches and hiding, the body's rises, scales and their regrowth, hives, insects, rollers and acid, the death and the way out) with MissionAdapter's generic event applier (`mission_adapter.gd` `apply` / `_apply_script`), statement for statement, on MB5's `CaveBossController` and its `CaveBossKernel` flies. Engine-free, with a RunObjects `StoreHost` (effects `sound`, `shake`; notes `victory` once, `leave`, `drop_supply`).
- **`GodotRunRoom`** now hosts the Fungus Cave boss mission (`cave_boss`) and both runs' boss rooms (`efc_run@boss` reads `cave_boss`, `fc_run@boss` reads `fc_boss`), nested as FullRun nests the mission: the pack's objects, the mission's dynamic ids in FullRun's order, its defeat marking the room and opening the links, the boss room's chest (a `chest_due` note), a kill's drop (a `kill` note with its props). The room's trigger objects are checked after the stepper (`RunObjects::check_triggers`, swept, as `WorldObject._check_trigger`): the wake line and drop-in box are spent on the first player in them, the mission's exit leads home once the boss is dead.
- **`GodotRunRoom::record()`** (for lane R's RetailPlay, asked for by the main session): retail_game.gd's room record, shared (`retail_record`); `publish(population, now_ms)` and `clock()` (the frames' time); the publication applies `_refused` (a credit the encounter has not taken within REFUSED_MS, 500, gives the object its hit points back and re-arms it), as RetailRunRoom's does.
- **`tools/godot_run_room_check.py`**: its own store check (run_room_check.py's as it stood at b00d6149: one room, frame by frame), since lane W's now compares a newer document (`rooms`) this dump and `godot_mission_room_record.gd` do not write; `--hits` passed to both sides.
- **PORTED_MODULES**: `mb_cave_boss.cpp`, `cave_boss_kernel.cpp`, `mb_cave_mission.cpp`.
- Checks, seed 12345, against Godot: `cave_boss`, `efc_run@boss`, `fc_run@boss`: CreateWorld identical (515, 515, 368 rows); 3600 frames with a player at the spawn identical (408,277 / 706,125; 408,338 / 706,186; 392,922 / 513,022 store / published rows); `cave_boss` with seeded hits on the weak claws, scales and body, 1800 frames (two rounds of claws killed, 110 scale breaks, the body's rises) identical (101,629 / 176,277). Standalone tree builds and links; `linux_check.sh` clean (both builds).

## port-missions-b (round 5, part 2): the other mission fights, and the Graveyard runs' minis

- **`mbmission::Adapter`** (`native/src/mb_ice_missions.{h,cpp}`): MissionAdapter (`mission_adapter.gd`: `step`, `on_damage`, `on_native_destroy`, `on_interact`, `apply` and its generic `_apply_script`), engine-free on a `cavemission::Host`, and on it, statement for statement:
  - `IceMid` (`ice_mid.gd`, on MB1's `IceMidController`: the seeded roll, its death and the next door) and `IceBoss` (`ice_boss.gd`, on MB4's `IceBossController`: r4's layout picked from the seed, solids, ledges and spikes, its drops, the safe ceiling, the gates and the portal);
  - `ScBonesaw` and `ScPatriarch` (`native/src/mb_sc_missions.{h,cpp}`: `sc_bonesaw.gd` / `sc_patriarch.gd`'s session halves on MB2 / MB3's controllers: platform hit points as `_publish_boss_hp` gives them, the dying and dead platforms, the Patriarch's rocks, bombs, snakes and spirits, the doors);
  - `LabMid` (`native/src/mb_lab_missions.{h,cpp}`: `lab_mid.gd`'s session, ~700 lines: the eye's patrol tours and dance, seeds landing as pogo zombies and the zombies' walking, hopping and dropping, the volleys, the death flight and the door, in 1/60 s slices, on MB8's `LabMidTerrain` / `LabMidController` with the adapter's own RNG shared, as the script shares it).
- **`cavemission::Host`** gained `say_npc` (a `say` note: the Patriarch's "<name>, face me!", `MissionAdapter.say_npc`), `pass_for` (a `pass_for` note, `{id, players}` by the players' keys: the Patriarch's per-viewer trapdoor, which retail_game `_personal_pass` sends each listed client as its own TERRAINTYPE 0) and `object_props` (`WorldHost.get_object`: the eye's position is the store's); `world_sound` effects; a `victory` note carries `chest_feet` where the adapter names its chest's spot (the Patriarch's (256, 360), `WorldHost._victory_chest`).
- **`GodotRunRoom`** hosts `ice_mid`, `ice_boss`, `sc_bonesaw`, `sc_patriarch` and `lab_mid` (role `entry`); WorldRoom.setup's spawn rule (`spawn_of`: the adapter's spawn id, else the world document's `spawn`); the players handed to an adapter carry names (`sc_patriarch`) or hurt boxes (`lab_mid`) where the script reads them. `hosts()` now refuses only `lab_hard` among the Godot-played missions.
- **`full_run_egy.gd`'s mini-Seekers** take HulkMidMission's own controller (`_new_controller`: lane MA's native `HulkController` where the library has it) instead of always the script's; `HulkMidMission.native_controller` is copied from the run's mid (`mini_native`). New `game/tools/egy_minis_native_verify.tscn`: two minis' AIs as full_run_egy.gd builds them, script vs native controller, on recording WorldHosts, fed the same seeded players, minis, hits and kills at hulk_mid's step rate: PASS 2/2 (40 runs, 215,806 host calls, 1,062 minis).
- **PORTED_MODULES**: `mb_ice_mid.cpp`, `mb_ice_boss.cpp`, `mb_ice_missions.cpp`, `mb_sc_bonesaw.cpp`, `mb_sc_patriarch.cpp`, `mb_sc_missions.cpp`, `mission_kernel.cpp`, `mb_lab_mid.cpp`, `mb_lab_missions.cpp`. Unused `callable_method_pointer.hpp` includes dropped from five lane files (they broke the standalone build).
- Checks against Godot's room (`tools/godot_run_room_check.py`), store and every publication frame by frame:
  - `ice_mid`: CreateWorld 34/34; 3600 frames 9,737 / 27,767 rows identical (store / published); hits 1500 frames 3,921 / 11,451; seed 777, 1800 frames 5,542 / 14,572.
  - `ice_boss`: CreateWorld 274/274; 3600 frames 120,801 / 164,674; hits 1500 frames 50,451 / 68,774; seed 777, 1800 frames 60,501 / 82,474.
  - `sc_bonesaw`: CreateWorld 43/43; 3600 frames 23,974 / 32,388; hits 1800 frames 11,323 / 15,537; seed 777 12,464 / 16,678.
  - `sc_patriarch`: CreateWorld 27/27; 3600 frames 19,728 / 25,738; hits 900 frames 9,110 / 12,120; seed 777 9,463 / 12,473.
  - `lab_mid`: CreateWorld 46/46; 3600 frames 14,250 / 33,482 (the patrol from 20.5 s); hits 1800 frames 30,525 / 40,157; seed 777 7,438 / 17,070; seed 777 with hits 2:500, 1200 frames 61,008 / 73,840 (blocks broken, seeds landing as zombies, zombies killed).
  - Tool limits, not differences: hit runs stop short of the victory, since Godot's recorder aborts (-6) right after the victory chest (seen on `ice_mid` and `sc_patriarch`: `RETAIL_CHEST`, then the abort); a kill that rolls a drop logs `item_type` on Nil on Godot's side only (the `lab_mid` hit runs report FAIL for those script errors with every row identical).
  - Server boot clean (STARBREAK_SERVER_READY, 0 script errors).
  - `egy_run_game_verify` 49/49, `gy_run_game_verify` 55/55; `linux_check.sh` clean (162 standalone files; the lane's files in the Godot build).
- **Not ported: `lab_hard`** (the Elite Temple of the Lost's boss on its own): `lab_hard.gd`'s session half is ~1,860 lines (volleys, spikes, claws, wall pulls, seekers, gas, the body, the death) over MB's native motion and controller classes; `hosts()` refuses it.
- **MA20 `MaRunRoom`: the lane's rooms in the standalone server** (`native/standalone/server/ma_run_room.{hpp,cpp}`, round 2's fourth assignment; base codex-port `782526f0`): Eschaton's ready missions MaMission plays, hosted without Godot with RetailRunRoom's interface (`open`, `spawn_feet`, `art_pvid`, `create_world`, `publish`, `frame`, `player_row`, `damage`, `destroyed`, `interact`, `take_effects`, `take_commands`, `take_notes`, `take_removed_reasons`, `record`). The rooms, as session.cpp routes them (`MaRunRoom::rooms()`, `hosts()`): `city_mid@entry`, `city_boss@entry`, `forest_mid@entry`, `forest_boss@entry`, `jungle_mid@entry`, `jungle_boss@entry`, `hulk_mid@entry`. It follows lane MB's GodotRunRoom mission path (Room._build_world_room for a mission map: the world, the adapter's objects, WorldRoom.setup's partition with the world's own spawn where the adapter has none, WorldHost.begin; the publication as retail_game.gd's), with MaMission as the adapter and its effects as WorldHost's calls on the RunObjects store (sounds and shakes as effects, supply drops, the victory and the way out as notes, the boss guard as the store's `refusing` meta).
  - Checks: `tools/ma_run_room_check.py` (new; lane MB's `godot_mission_room_record.gd` in Godot against `tools/ma_run_room_dump --store`) all seven rooms PASS: 900 frames each, a player at the spawn and a hit every 6 frames on both sides, 164,240 store rows and 469,454 published rows identical; the recorder's stand-in retail game stops on supply-drop pickups (no item catalogue: `retail_catalogue.gd` from `_capture_node`), reported, not compared (the pickups are the hub's). `--create-world` (lane W's `run_room_check.py` with this dump): all seven CreateWorlds and LoadPVids identical to the Godot hub's on the admin's `/map <room>` (world props, spawn object, 1,375 rows). `linux_check.sh --standalone` clean (15 files: the room, its dump, the lane's modules); boot (ready, 0 script errors).
  - Not here: the Vanquished runs' mid and boss rooms (`evq_run`/`vq_run` `@mid`/`@boss`: FullRun's links, travel and victory around the nested CityMission, on the run instance RetailRunRoom's rooms share; next), the Graveyard runs' mid (lane W's), the victory chest and the supply drops' pickups (the hub's, lane IP).
- **MA21 `MaRunRoom`: the Vanquished runs' mid and boss rooms** (`evq_run@mid`, `evq_run@boss`, `vq_run@mid`, `vq_run@boss`, which `RetailRunRoom::hosts` refuses): FullRun around the nested CityMission, without Godot. `open_in(run, role)` puts the room in a `RetailRun` instance (lane W's: the run's generation and AI kernels, its defeated rooms and cursor), so the hub can host it beside the run's kernel rooms (`open` makes a run of its own). It follows full_run.gd: the room's recipe (its world document, links, spawn marker), the city fight's own objects (seed: the recipe's source seed ^ the run's; vq_run's normal-stats), `_dynamic_ids_script` with the fight's, the walk-in doors, the AI kernel told the room is active, `_refresh_links`, `_check_boundaries` and `_travel` (travel and leave notes, as RetailRunRoom's), the fight's fall marking the room defeated (its doors open, the doors re-arm), `room_victory` (the mid's fall opens the way on, the Grand Overseer's wins the run: a victory note with the room's way out, or an Eschaton portal's feet), a client kill as a `kill` note (FullRun._drop_for: the hub's roll), `exit_id`, and `chest_view()` for lane IP's RunChests.
  - Checks: `ma_run_room_check.py` all four PASS over 900 frames with a player and hits (78,391 store and 104,879 published rows identical); `--long` (lane MA's copy of the recorder, `tools/ma_mission_room_record.gd`, which takes a won room's chest out before publishing: capturing it crashes the stand-in retail game, signal 11 in `retail_game.gd _capture_children` -> `_interact_rule`, its `ids` key missing) through each fight's end: `evq_run@mid` and `vq_run@mid` 6,600 frames past the fall (26,115 store and 38,491 published rows identical; Godot's room won, its chest dropped), `evq_run@boss` 30,000 frames past the Grand Overseer's fall (8,917 and 16,933 rows identical; the standalone's victory note names the boss room's lobby portal, 88); `--create-world`: all four CreateWorlds and LoadPVids identical to the Godot hub's `/map <run> <role>`. The seven ready missions rechecked (600 frames, all PASS). `linux_check.sh --standalone` clean.

## port-missions-b (round 6): fc_run floor4's 3 px drop, and the kill check

- **The 3 px is not GodotRunRoom's.** Lane IP's `run_loot_check.py` (fc_run floor4, seed 12345, 40 kills every 6 frames) differs at kill #253 (a native swarmer, frame 234, item 137): Godot's pickup at (536216, 277774) mp, the standalone's at (534528, 278528). In Godot's own store the swarmer sits still at (1040, 520) px, 16x24, on that frame: its feet are (1048, 544), the drop note's exactly (`full_run_efc.gd _drop_at`: pos + (w/2, h)). Godot's EgyPickup is a CharacterBody2D (`move_and_slide`, no x velocity): placed at those feet it is pushed out of the terrain by about (+3.3, -1.5) px before retail_game captures it. That is the pickup's motion (RunLoot's), not the kill handling.
- **Kill check** (`tools/godot_run_room_check.py --kills=EVERY:COUNT`): `godot_mission_room_record.gd` kills as lane IP's recorder does (the next alive enemy by id, ownertype 2, more than 1 hit point; `WorldObject.remove(REASON_HITPOINTS, true)`; the global seed per kill) and records each kill's drops where `_drop_at` placed them (as they join the host); `godot_run_room_dump --kills-from` replays the kills (`destroyed(id, 2)` after the frame). The store is compared frame by frame, and each Godot drop against the room's drop note. fc_run seed 12345, 600 frames: floor4 46 kills, 39,363 / 39,363 store rows, drops 10 / 10 at the note's feet; floor6 72 kills, 49,959 / 49,959, drops 7 / 7. (Publications are left out with kills: a drop is a pickup node retail_game captures only with a server stand-in.)
- **`mbmission::LabHard`** (`native/src/mb_lab_hard_mission.{h,cpp}`): `lab_hard.gd`'s session half, statement for statement (~1,500 lines): the room (one of r4's 46 captured layouts by `posmod(seed, 46)`, `WorldData` listing `lab_hard/variants`; the pack's terrain replaced; the four fixed walls thickened and their backing added), the volleys (single, triple, rings), the spikes and the spike balls they grow (clipped against ledges and moving crush walls), the claws' strikes, the wall pulls (grouped, the hands' reach, drag and retract, the walls home, shakes, seekers born along the arm), the seekers, the line and special gas, the body's pursuit (inside the walls' faces) and the death, on MB6 / MB7's `LabHardArenaMotion`, `LabHardTargetLock` and `LabHardController` (the adapter's RNG shared; the wall clock's idle claws a callable back into the adapter). Players are keyed by objid; `GodotRunRoom::damage` hands the hitter to the adapter (`Adapter::hitter`, the script's `Net.hitter_peer`). `GodotRunRoom` now hosts every Godot-played mission (`hosts()` refuses none).
- **Compat gap, worked around in the lane:** a `Ref` held only in an Array dies under compat (lane MA's finding 1): `LabHardPhaseMachine`'s specs were freed when `specs_from_document` returned, and the standalone crashed on `spec()`. `LabHardPhaseMachine::owned_specs` keeps them (`specs_from_document_owned`); Godot is unchanged (`lab_hard_control_native_verify` PASS 4/4).
- **Victory notes for the hub:** a victory a client's kill brings on carries `fallen_feet` (the boss's box bottom middle, logical px, when it is an enemy with `most_hitpoints` >= 1000: `WorldHost._victory_chest`'s `last_native_destroyed`), beside `chest_feet` (sc_patriarch). The notes' meaning, for the hub to carry out (`say` -> CHAT_ENEMY chat to the room; `pass_for` -> per-client TERRAINTYPE (24) modifyprops with `_personal_pass_script`'s bookkeeping; `victory` -> `_victory_chest`'s feet, mid and recorded spot, then `MissionChest.drop`), is written out in the shared notes (port-missions-b-notes.md, round 6).
- Checks against Godot's room (store and every publication frame by frame): `lab_hard` seed 12345: CreateWorld 331/331; 900 frames 74,245 / 101,335; 3600 frames 182,520 / 236,610; hits 2:400 (all targets) 165,947 / 220,037; hits on the boss only, 7200 frames 219,715 / 273,805 (phase 2, wall pulls, seekers and their shots, gas, spike balls). Seed 777 (another layout): CreateWorld 327/327; hits 3:300, 3600 frames 180,013 / 225,088. Server boot clean; `lab_hard_control_native_verify` PASS 4/4; `linux_check.sh` clean on the lane's files (both builds). The standalone tree's linux_check now flags `compat/src/variant.cpp`'s `#include <execinfo.h>` (ba73c96f; the proxy's musl and mingw headers lack it, glibc has it): not this lane's file.
- Every store result above is `godot_run_room_check.py`'s own single-room comparison (it replaces run_room_check.py's `store_check`, which since lane W's change compares a `rooms` key these documents do not write): each line prints the rows it compared.
- **One victory a room** (main session's report: two RETAIL_BOSS_DEFEATED for sc_patriarch@entry#1): not reproduced on the room. Each mission's StoreHost passes its first victory only (`won`), and the Patriarch driven to death by hits, by hits plus the client's kill, or with notes taken every frame gives exactly one victory note. `GodotRunRoom::take_notes` now also passes one victory a room whatever its source, as `WorldHost.declare_victory`'s `won`, and prints `GODOT_RUN_ROOM_VICTORY_REPEAT <map>@<role> dropped` when it drops one. If the hub still sees two wins without that line, the second comes from outside the room.

## port-missions-b (round 7): the Graveyard runs' mini-Seekers (for lane W)

Lane MB takes, with lane W's agreement (2026-11-22), the Graveyard boss arena, the mini-Seekers and the barrels, in new files over lane W's engine-free modules.

- **`egymini::Minis`** (`native/src/mb_egy_minis.{h,cpp}`): full_run_egy.gd's mini_ai without Godot. `_ready`'s setup (hulk_mid's state for the run's source seed through lane MA's `MaMission`, the minis' own `HulkController`, next_id 100000000, the room's bounds in mp, the recipe's solid objects as tick_solids, cleared in place), `native_actor` (an egy_actor's hulk.miniseeker into actors), `step` (set_players, then HulkMidMission's own 1/60 s `_step_actors` steps on `HulkRoom.step_actors_effects`), `on_damage` / `on_destroy` (HulkMidMission's, for its actors only), every effect applied to the run room's RunObjects store through a `cavemission::StoreHost` (hulk_mid.gd `_apply_effects`). `players_for_controller` from feet and size (PlayerHurt.box).
- **`egymini::EgyMinisHost`, `make_egy_minis`** (`native/src/mb_egy_minis_host.h`, header only): lane W's `egymob::MiniHost` (egy_room.h) on it, for `egymob::Room::minis`; it compiles once lane W's egy_room.h is in the tree (checked against lane W's worktree headers).
- **Check** `native/standalone/tools/egy_minis_check.py`: `game/tools/egy_minis_record.tscn` records full_run_egy.gd's minis in Godot (its `_ready` mini_ai, `FullRunEgy.native_actor` itself, its `_physics_process` steps, FullRun's hits and kills; seeded players, commands, deltas of 1/60 and 1/20 s) and every host call; `tools/egy_minis_dump` (`tools/egy_minis_build.sh`) replays the record on `egymini::Minis`. Seeds 12345 and 777, 1800 frames: 45 and 62 minis, host calls 6,384 / 6,384 and 10,075 / 10,075 identical. The record writes its doubles (deltas, players' centres) as hex: compat's JSON reads `0.016666666666666666` as `0.016666666666666659` (3 ulp), which drifted the replay's clock (a note for compat's JSON numbers; Godot's own parser may do the same).
- PORTED_MODULES: `mb_egy_minis.cpp`. Godot lib and standalone build; boot clean; linux_check clean (199 files).
- Next: the boss arena (EgyFight's Dropship fight, with the barrels) as its own room kind, on lane W's egyphys / egymob modules once they are merged.
- **`egybarrel::Barrel`** (`native/src/mb_egy_barrel.{h,cpp}`): egy_barrel.gd's EgyBarrel, statement for statement, on lane W's `egyphys::Space`: the standing barrel a one-way ledge collider (layer 2, down, margin 3); any player hit breaks it; kicked, a rolling barrel (its collider off every layer) falling in 20 ms steps by `test_body_motion` (test_move: layers 1 and 2, margin 0.08, the server's transform the frame's start), breaking on a surface or on the first enemy / drone / standing barrel it touches (`egybarrel::Host::barrel_touch`, groups in order), given up after 6 s; broken, the player-owned BARRELX blast at its centre (`Host::barrel_blast`) and its sound. Built only with lane W's egy_physics.h in the tree (`__has_include`); for lane MA's `maegy::BossFight` (agreed split: MA the boss stage on its EgyShip, MB the barrels and the boss room's host).
- **Check** `native/standalone/tools/egy_barrel_check.py`: `game/tools/egy_barrel_record.tscn` records real EgyBarrel nodes (room.gd statics, dummy enemies, seeded kicks and hits at each frame's start); `tools/egy_barrel_dump` (`tools/egy_barrel_build.sh`, with lane W's egy_physics.cpp: `EGYPHYS_SRC` until merged) replays it. 19 seeds x 900 frames (75 kicks, 10 rolling hits, every barrel broken): every barrel's place, velocity, state and hit points each frame, and every hit, identical.

## port-missions-b: the Graveyard boss arena host (2026-11-22)

Lane MB, base codex-port `cd0caa3a` (MA23 `maegy::Ship`, MA24 `maegy::BossFight`, lane W's series6, MB's barrels).

- **`standalone::EgyBossRoom`** (`native/standalone/server/egy_boss_room.{hpp,cpp}`, in SConstruct): `egy_run@boss` (elite) and `gy_run@boss` (normal) with RetailRunRoom's interface. Godot's room is room.gd's EGY arena (no world room: EgyDecor, the arena's bodies, FullRunReturn, the EgyFight).
  - Static part: `native/standalone/data/egy_arena.json` from `game/tools/egy_arena_export.tscn` (`-- --check` compares). The room built as ensure_room builds it, without its fight, published as `_travel`'s arrival: 1,264 / 1,262 rows (scene 6000000+, the walls' geometry 5000000+, the gate beacon), the decor's six sprite entries (the door's two pieces moved with the fight's `door_tops`), the world data, the 160 `hulk` clips, the victory portal (`_spawn_eschaton_exit_portal("EgyVictoryPortal")`: prompt, box, art as placed, `base` `lobbyportal`).
  - The fight: lane MA's `maegy::BossFight`, stepped as EgyFight._physics_process with the room's players (retail players: always airborne). `fight_seed` -1 on the server (randomized, as EgyFight there); >= 0 for tools (EgyFight.initial_seed; the global seed initial_seed * 31 + 7).
  - Publication: retail_game.gd `_objects`' capture walk over the EgyFight subtree in its order (`_mobs`: mobs, drones, barrels, a bay spawn's cover and ghost; `_projectiles`; the Dropship: hull, bays, ledges, generators and panels, turrets; the wreck), then the victory portal (a room child after the fight). Receivers (ServerGlue.capture_receiver), sprites (CaptureRows.sprite_row), interactables (a barrel's use, a lit panel, the portal: an exit, room.EXIT_PORTALS), shot and touch boxes (ShotRows; a player-owned shot, a barrel's blast, is not a bullet: no boxes, its art at its own z), the shapes of bodies on layers 1, 2, 32 (retail_geometry: a generator is solid terrain while damageable, layers 1 and 6; boxes summed as Godot's `shape.global_transform * rect`). NetCapture.Ids small ids. Every part's clock follows its art each frame (a restart between publications starts on its frame).
- **Hub calls** (session.cpp, for the main session to wire): `EgyBossRoom::load_data(<game>/../native/standalone/data)` once (egy_arena.json + egy_tables.json); `hosts(map, role)`; `open(map + "@boss@" + entry, seed, "boss", &err)`; `spawn_feet()` = EGY_ENTRANCE (293, 864); `art_pvid()` "hulk"; `create_world(world_id, spawn, quick, population)` (invultime 6000, 0 when quick, as `_travel`); `frame(players, dt)` every physics frame with RetailRunRoom::player_row rows; `publish(population, now_ms)`; `damage(oid, dealt, player)`; `interact(oid, player)` (a barrel: kicked the way the row's `facing` says; a lit panel; the portal); `arrived`, `destroyed` (no-op); `take_effects()` = `["egy_sound", name, kind, index, at]` (retail_game `_egy_sound`); `take_notes()`: `{"kind": "victory", "portal_feet", "chest_feet"}` once (the hub's chest and boss win; the room publishes the portal itself), `{"kind": "egy_drop", "spec", "feet", "killer"}` (EgyFight._maybe_drop: the hub's loot, MissionDrops spec), `{"kind": "travel", "destination": "eschaton", "mission": true, "link": {"destination": "eschaton"}, "player"}` (the portal used); `take_commands`, `take_removed_reasons`, `record()`, `store()`, `clock()`, `phase()`.
- **Checks.** `native/standalone/tools/egy_arena_check.py` (`game/tools/egy_arena_record.tscn` in Godot against `tools/egy_arena_dump`, `tools/egy_arena_build.sh`): seed 12345, fight seed 4242, a player at the arrival, publications every 30 frames, rows compared in order.
  - 600 frames, no hits: egy_run 27,405 / 27,405 rows identical. 1,800 frames, hits of 60 every 60 frames on every receiver: 79,622 / 79,622.
  - 7,200 frames, every interactable used and every receiver hit for 500 every 60 frames (`--hit=500 --hit-every=60 --use=1`): both runs through the opening, entry, fight and crash to the victory and its portal (stage 4 on both): egy_run 326,727 / 326,735 rows, gy_run 318,963 / 318,969; drops 25 / 25 and 24 / 24 (same order, kinds, x). The 8 and 6 others are 1 mp (1/512 px) on mobs riding the Dropship's moving ledges, isolated (the next publication agrees): the egy_physics ledge drift lane MA reported (ma_egy_fight_verify frame 1503). Not fixed: it does not block the frames.
  - `tools/run_travel_frames.py --run=egy_run@boss` (Godot hub, the admin's /map): worldprops identical (invultime 0: a quick arrival); the arena's 1,265 rows (scene, walls, decor, beacon, spawn) identical and in order but the spawn; the fight's own rows differ as its random opening does (the server's fight is unseeded).
  - `linux_check.sh --standalone` clean (egy_boss_room, ma_egy_ship, ma_egy_fight, the dump); standalone scons -j4 builds; boot 1 ready, 0 script errors.
  - Recorder notes: the stand-in's viewport is in NetPlayers.BACKGROUND_GROUP (else the fight never sees a remote player and never starts), and its client is heard every frame before the room's physics (RetailPlayer.is_present compares `heard` with the wall clock: the fight otherwise started a frame or two late, run to run). Its endpoint stub takes EgyPickups as loot (`item_type`, `spawn_loot`, `get_stats`, `item_description`).
- PORTED_MODULES: `ma_egy_ship.cpp`, `ma_egy_fight.cpp`.
- **Known differences** (for the coordinator):
  - Godot's server kicks a barrel to the right whatever the kicker faces (egy_barrel.gd `_on_used` reads the first node in group "player": none on a server). The standalone kicks the way the kicker's row faces, as the barrel's code means to. The check's player reports no facing, so both kick right there. A Godot server bug, kept fixed here: say if it should match instead.
  - A trip from the hub (from_map empty: `_arrival_spot`'s login rule) lands in Godot at the arena data's spawn object (-29, 224), off the arena; `spawn_feet` gives EGY_ENTRANCE, the run's arrival from its previous room. The /map admin path only.
  - A drop's loot: Godot spawns it where its EgyPickup is when the next walk sees it (fallen meanwhile); the note gives the kill's feet.
  - /rapid's next round through the victory portal (room.gd `_restart_egy_round`) is not ported: the portal goes home. (2026-11-28: the hub's rapid restart now does it; see "Command coverage and Graveyard rapid" below.)

## web bridge

`game/server/web_bridge.gd` (942 lines) and `game/scripts/web_accounts.gd`
(569 lines) ported to a second no-Godot program, `barsteak_web_bridge`
(`native/standalone/web/`, built by `native/standalone/SConstruct`), port of
the logic only: same options, same accounts folder and files, same bytes to
the browser and the server. 2026-11-22, branch `claude/port-web-bridge-c81ffe`.

**Ported**
- `web_accounts.cpp`: the whole store (sign-in by name/e-mail/token, guests,
  REGISTER from a guest, CHANGE PASSWORD, devices, networks, renames, the
  login-failure and registration limits, PBKDF2 on a worker thread with the
  callback on the main loop as `call_deferred` ran it). Records stay Variant
  trees (compat Dictionary/Array/JSON), so a number read back from
  accounts.json stays a float (`1700000000.0`) and one set here an int,
  exactly as Godot writes them. Writes only `<accounts>/accounts.json` and
  `accounts.jsonl` (0600, temp file then rename) and `banned.json`; no other
  copies, logs or caches of passwords or tokens.
- `web_net.cpp`: TCPServer, StreamPeerTCP and the server side of
  WebSocketPeer (handshake with our own SHA-1 + base64, subprotocol
  "binary", one binary frame per send, ping/pong, close echo, 4 MB inbound /
  8 MB outbound / 4096-message limits, the 15 s handshake limit).
- `web_bridge.cpp`: the bridge line by line: login/reg/changepassword
  answered from the store, guests by browser key (137), the official name
  (144), client logs (138), PLAY's join with the token check, enckey_ added
  and RC4 toward the server (`StarBreakProtocol`, the standalone's codec),
  Joined rewritten, report 139 (bsip), the "accountname"/"nametaken"
  controls (135, unname), held-back controls for clients without the
  runtime, empty bays (140-143 -> 132), banned.json, admin/owner accounts
  needing their password on a new network, the served inject.js runtime
  check, host_of/bsip, MAX_SESSIONS, TCP_NODELAY (BARSTEAK_BRIDGE_NODELAY),
  and /single: the bridge's own Hello, then a private `barsteak_server`
  (same options the Godot bridge gave starbreak_server.tscn) on 24800-24899,
  at most 2, killed (SIGKILL + wait, as `OS.kill`) when the player leaves,
  reaped every 5 s.

**Checked** (`native/standalone/tools/web_bridge_check.py OUT`): both
bridges, each on a fresh standalone `barsteak_server --seed=12345` behind a
recording proxy, fresh temp accounts folders seeded alike, 19 scripted
browser sockets (bad handshake, title with a key, guest, PLAY as a new guest
to CreateWorld and into the game, REGISTER, LOGIN by e-mail, CHANGE
PASSWORD, wrong password, unknown e-mail, token login, GeneralResponse,
legacy account with float numbers + adopted e-mail + admin new-network
refusal/allow, banned name + browser key added, PLAY as the account, /single).
**40/40 pass**:
- 19/19 sockets byte-identical (HTTP answer, WebSocket framing, StarBreak
  frames, close echo), after masking only tokens, Spark digits, the Hello
  challenge;
- both PLAY sockets: every one of the server's 305 frames relayed byte for
  byte by each bridge (deciphered from the proxy), Joined rewritten
  identically; bridge -> server streams identical (139, Connect + enckey,
  22, 11, 135 name reports; masked: challenge and seed);
- accounts.json (1478 B), accounts.jsonl (275 B), banned.json (108 B)
  identical after masking salts/hashes/token digests/timestamps; modes
  identical (0600); every hash is PBKDF2 of the typed password; nothing else
  written in the store; 22 bridge log lines identical;
- /single: the bridge's Hello identical; the C++ bridge's /single PLAY
  reaches its private barsteak_server's CreateWorld.
- Linux: `tools/linux_check.sh --standalone` on the 3 files: 0 failures
  (LP64 pass; the gcc pass skips POSIX files).

**Known differences** (none visible on the wire)
- The Godot bridge's /single PLAY was not run here: it would start a second
  Godot process (its private server), which this checkout's rules forbid.
  Its Hello was compared; the C++ /single was played through.
- `barsteak_server` ignores `--parent-pid` ("not ported yet"): a private
  server does not end by itself when the bridge dies. On Linux the bridge
  sets PR_SET_PDEATHSIG (SIGTERM) on it; `main.cpp` should honour
  --parent-pid (as starbreak_host.gd does).
- Event-driven loop (poll, 20 ms cap) instead of Godot's 1 ms frames:
  BARSTEAK_BRIDGE_SLEEP_US is not used. Writes to the game server are queued
  instead of blocking the bridge. Sockets are close-on-exec (the private
  servers do not inherit the bridge's sockets).
- A request line with fewer than 3 words is a failed handshake (dropped),
  where Godot indexes the missing word.
- New options: `--path=<game dir>` (Godot's --path: the protocol archive),
  `--server-binary=<path>` (default: barsteak_server beside the bridge).

**Replaces barsteak-bridge.service's ExecStart** (build dir as deployed):
```
ExecStart=/home/ubuntu/barsteak/native/standalone/build/linux-release/barsteak_web_bridge \
  --path=/home/ubuntu/barsteak/game --port=24700 --bind=127.0.0.1 --target=127.0.0.1:2048 \
  --public=150-136-45-125.sslip.io:443 --accounts=/home/ubuntu/barsteak-data/web-accounts \
  --admin-accounts=${BARSTEAK_ADMIN_ACCOUNTS} --owner-accounts=${BARSTEAK_OWNER_ACCOUNTS} --admins=${BARSTEAK_ADMINS}
```
(WorkingDirectory, User, EnvironmentFile unchanged; barsteak_server must sit
beside it for /single, or pass --server-binary=.)

**Next**: --parent-pid in `barsteak_server`; a Linux build of the bridge on
the VM (only the LP64 syntax pass has run).

## Command coverage and Graveyard rapid (2026-11-28)

Lane: TCP coverage for the admin commands the handoff listed as model-only, the
Graveyard `/rapid` next round, and sc_bonesaw's sine clock. Branch
`claude/command-coverage-bfeef8`, base `725da0c6`. This PC has no Godot: every
Godot-side comparison is **BLOCKED**; the GDScript (`retail_social.gd`,
`retail_game.gd` run_text and `_create_world`, `retail_commands.gd`,
`admin_commands.gd`, `room.gd`, `egy_fight.gd`) is the written reference.
Builds and runs: WSL Ubuntu 24.04 x86_64, GCC 13.3, `-j2`, loopback only, synthetic
clients (Olly, Ann, Sam, Pat) and a throwaway `--profiles` folder. `GAME-TEST-RUNNING`
was present during the runs; nothing here measures timing. The shared SCons `cache_dir`
gave this worktree no hits (a full ~80-minute rebuild beside three other builds).

**New check: `native/standalone/tools/admin_commands_wire_check.py`.** One server
(`--max-clients=6 --owner-accounts=Olly --admins=Ann --semi-admins=Sam --profiles=<tmp>`)
and four original-protocol clients. Each command is typed as PlayerText and judged on
what reaches the clients: chat text and chat type, the 0x4253 client controls,
CreatePlayer refreshes, CreateLoot offers, CreateWorld trips and their invultime, peer
sub-worlds, ShowCharScore, the semi-admin store, and the profiles read back by logging in
again. `--only=rights,lists,invis,lock,health,character,spawn,trips,saves` runs a part.

Results (the counts below are this lane's runs):
- Base binary (`725da0c6`, the main checkout's linux-release copy): **50/54**. The 4
  failures were the gaps fixed below (`/version` and `/build` twice, `/score` twice).
- This branch (`a9be3519`): **54/54**, and `admin_server_check.py` still PASS. The binary
  was linked by hand in `/tmp` from this worktree's scons objects, in SConstruct's order
  (the whole core archive's members, then the server objects, `-lz -lpthread`; 225 objects),
  because writing the 2.5 GB archive to `/mnt/d` took over 20 minutes. `session.cpp` itself
  compiled with SConstruct's flags (GCC 13.3, `-O2 -g`, no warnings).

**Fixed in `session.cpp` (focused edits):**
- `/score` did nothing: SocialPlay hands back `show_score`, and `Hub::social_actions`
  only logged it. Godot: retail_social.gd handle_text -> retail_game.gd `show_score(id, false)`
  -> ShowCharScore. Now `RetailPlay::show_score` with the boss tables' score tables, its
  `char_score` sent through `death_actions`. This also makes `/set level` observable: its
  level and XP floor are the character's `_simulator` (no CreatePlayer, as
  retail_commands.gd refreshes only a changed wire), and `/score`'s total is that XP.
- `/version` and `/build` answered "BarSteak standalone". Godot: build_info.gd `lines()`.
  Now the same summary line ("BarSteak <LABEL> | network <PROTOCOL_VERSION> | <n> additional
  maps") from two new admin-table keys, `build_label` and `protocol_version`
  (`game/tools/admin_tables.gd` exports them; `admin_tables.json` was edited by hand to
  match, so the export's `--check` is BLOCKED here and should be rerun with Godot), then
  "Godot: none (the standalone C++ server)" (INFERRED: there is no engine) and the absolute
  project folder, as `globalize_path("res://")`.
- `/quick` and `/quickserv` never removed the arrival invulnerability. `enter_run` passed
  `quick=false` to every room's `create_world`. Godot `_create_world`: a mission room's
  CreateWorld carries invultime 0 for `quick_on(id)` (multiplayer: the player's own
  `/quick`, else the server's `/quickserv` for an admin; Singleplayer: the save's
  `quick_mode`; USER-REQUESTED 2026-11-10). Ported, with Godot's `RETAIL_QUICK_ARRIVAL`
  line. The wire check sees invultime 0 for the admin and the owner under `/quickserv`, the
  room's window for the semi-admin (own `/quick off`) and the player, and the window again
  after the admin's `/quick off`. The all-maps check leaves invultime out where Godot's is 0
  for its admin traveller; the standalone now gives such an admin the same 0.

**Graveyard `/rapid` next round through the victory portal: already ported.**
lane MB's note ("the portal goes home") predates the hub wiring. The arena's portal note
is `travel` to Eschaton; `run_notes` sends it to `exit_run`, which queues a rapid restart
when the room's record has `rapid`; `process_rapid_restarts` opens a fresh `EgyBossRoom`
under the same key with `rapid` (egy_fight.gd `_begin_rapid_round`) and the room's turret
settings, as retail_game.gd `_rapid_restart` -> room.gd `_restart_egy_round`. New
`run_kill_check.py --rapid` (with `--clear-dropship`): `/rapid on`, clear the Dropship,
take the chest offer, press the portal; the next CreateWorld must be the arena again in the
same instance, without the last round's portal, without opening mechs (a first round has
1 to 4 `hulk.scavengerloader`), and the log must show the arena opened afresh.
On the base binary: `egy_run@boss --rapid` and `gy_run@boss --rapid` both `RUN_KILL ok`
(opening mechs 4 then 0, both arrivals in `<run>@boss#1`, chest offer and death sound
first), and the plain `egy_run@boss --clear-dropship` still returns to Eschaton. On this
branch's binary `egy_run@boss --rapid` is `RUN_KILL ok` again (the `/quick` arrival change
leaves Singleplayer's `--max-clients=1` arrivals alone).

**sc_bonesaw's sine clock: no longer differs; no C++ change.** The 83 ms was measured at
`a05194ed` (IP25), when `run_tick` framed every run room, including one whose only client
was still loading. The arrival CreateWorld's rows hold the live `move` law
(`client_law`), so the frames of the art round trip showed as `sin.pos = 83` (INFERRED:
about five 60 Hz frames; `a05194ed` was not rebuilt here to replay it). Since
`2abbee94` only rooms with a PLAYING client step, as Godot freezes a room
(`_publish_rooms_script`: PROCESS_MODE_DISABLED unless a client plays in it). The base
binary sends rows 9 and 10 (`sc.fledge160`) without a `pos`, with an immediate and with a
1 s delayed art ack. `all_maps_check.py --no-godot` now reports the arrival's law clocks
and runs `--only` targets without Godot's room list: `sc_bonesaw@entry ... law clocks at 0`
on both the base and this branch's binary. The Godot side of that comparison is BLOCKED here.

**Commits** (one per verified step, oldest first): `a430718c` run_kill_check `--rapid`;
`a781c4e7` all_maps_check law clocks; `276e6550` `/score`; `79318738` `/version` and `/build`
(with the two admin-table keys); `9604da73` the `/quick` arrival invultime; `a9be3519` the
admin wire check; then these notes. The three fixes touch separate functions of
`session.cpp` (`social_actions`; a new `version_lines` and `model_command`'s ctx;
`enter_run`) and apply in any order. Each intermediate `session.cpp` compiles; the
behaviour was checked on the server with all three.

**Decisions** (answered here, for the coordinator):
- `/version`'s engine line names the C++ server rather than imitating a Godot version.
- `/leave` stays the faction command (retail_social.gd FACTION_ALIASES, USER-REPORTED
  2026-11-10); `/disconnect` is the leave control. The check asserts both.
- The admin tables gained two keys instead of hard-coding build_info.gd's LABEL and
  net.gd's PROTOCOL_VERSION in C++.

**Not covered (still model-only or refusal-only):** wearing an owned `/skin` (no skin can be
owned without the EC shop; the list and refusals are observed), `/quick`'s effect on a pressed
hub portal's entrance (its status lines and the arrival invultime are observed), `/scboss`'s
skip targets (its status in the begun fight is observed).

## Legacy arenas (2026-11-28)

Legacy arenas lane, branch `claude/legacy-arenas-1bd750` (base `725da0c6`). The
user's current request is to convert the rest of the code. That reverses the
earlier low-priority exclusion of the maps no Eschaton portal opens. Bots stay
excluded. The hub calls are in
[legacy-arenas-hub-calls.md](research/docs/standalone-handoff/legacy-arenas-hub-calls.md).

### Ported

- **`hulk_normal`**, r4's normal Graveyard boss room. Godot reaches it only by
  an admin's `/map hulk_normal`; its portal opens `gy_run`.
  - `room.gd` builds it as the normal run's boss arena (`is_egy_map`,
    `is_normal_egy_map`, `EgyFight.normal`) with no run around it.
  - `EgyBossRoom` now hosts it on the `gy_run` variant of `egy_arena.json`
    (data id `hulk_normal`, normal tier), with role `entry` (or `boss`). Its
    record key and tally are the map itself.
  - INFERRED: there is no `FullRunReturn` door to leave out. The export's
    `gy_run` rows are only the scene, the decor's six sprites, 8 walls and the
    beacon.
  - The chest and the Eschaton return use the existing mission paths. The
    chest is `RunChests` map `egy` (`egy_fight.gd` drops it as `egy`) at the
    note's `chest_feet`. The portal's `travel` note goes home.
- **`sc_boss_elite`** and **`sc`**, the legacy Star Cathedral arenas
  (`room.gd` `_spawn_sc_boss`, `SCFight` normal and Elite). This is Codex's
  unfinished work from `codex-hive` commit `bfcd00ab`, taken as new files only
  (the branch was never merged):
  - `native/src/sc_arena_{phase,platforms,actors,formations,shots,fight}.*`
    and `sc_arena_terrain.h`;
  - `server/sc_fight_room.{hpp,cpp}` (`ScFightRoom`, HiveRoom's interface);
  - `data/sc_fight_room.json`;
  - the `game/tools/sc_*_record` Godot recorders;
  - the `tools/sc_*` dumps and checks.

  PORTED_MODULES gained the six `sc_arena_*.cpp`, `sc_shot_kernel.cpp` and
  `client_anim_rules.cpp`. SConstruct's server list gained `sc_fight_room.cpp`.
- **Hub wiring** in `session.{hpp,cpp}`, each beside its HiveRoom counterpart:
  - `RunStream::sc_room`, included in `with()`;
  - `ScFightRoom::load_data` in `load_run_data`;
  - an `enter_run` branch;
  - the player rows;
  - the publication.

  Everything else goes through the generic `with()` and `apply_play` paths. The
  chest is the generic mission one (`RunChests(map, role)`): victory `boss`, at
  the recorded Cathedral spot (816, 1104).
- **Eschaton returns.** `hub_returns.json` gained `hulk_normal` (784, 1632) and
  `sc_boss_elite` (2000, 1232). These are `Room._world_portal_at_script`'s slot
  cells, 154436 and 154447 in `eschaton_map.gd`. `godot_export_hub_returns.gd`
  now lists both, so its `--check` covers them on a Godot machine.
- **Tools:**
  - `tools/legacy_arena_check.py`: the end-to-end wire check;
  - `tools/map_rooms_no_godot.py`: `all_maps_check.py`'s target list without
    Godot. The kernel runs' roles come from `kernel_replay --dump` on
    `init_generation`, the other runs' from their `run.json.gz`, and the
    missions from `world_missions.gd`.

### Checks

Godot is not installed on this PC, so every Godot reference run is BLOCKED.
Runs were on WSL Ubuntu 24.04 x86_64 with GCC 13.3, loopback only, with
synthetic clients. The test binary was a hybrid build: this branch's 12 new or
changed translation units, compiled with SConstruct's flags, linked with the
main checkout's `725da0c6` objects (used read only).

| Check | Result |
|---|---|
| Standalone boot (`barsteak_server --map=eschaton --duration=10`) | PASS: READY, 580 ticks, `STANDALONE_EXIT`, no errors |
| Godot boot (AGENTS.md) | BLOCKED (no Godot) |
| `sc_fight_room_dump` offline, 23,460 frames, 100,000 damage every 37 frames, seed 12345 (`sc`, `sc_boss_elite`) | PASS for both. Phases began at frames 1815, 6330, 11115, 16215 and 21615 (30.25-360.25 s) and the fight completed at 23130 (385.5 s), matching SCArena.PHASE_BOUNDARIES plus the next hit. The dump's own asserts passed: one victory note with chest_feet (811.5, 1120), one Eschaton exit target, and a `leave` note for the presser |
| `run_kill_check.py --run=hulk_normal --goto --clear-dropship --seconds=180` (`--travel-on-join`) | PASS: 5/5 damageable gone, victory chest offer, `hulk.bossdeath`, portal to `lobby` |
| `legacy_arena_check.py --map=hulk_normal --via=map --goto` | PASS: art `hulk`, 1,293 CreateWorld rows; the room steps once a player is near; chest; `RETAIL_MISSION_SCORE hulk_normal`; Eschaton at the new return point; `RETAIL_ROOM_CLOSED hulk_normal@entry#1` |
| `legacy_arena_check.py --map=sc_boss_elite --via=map` | PASS: art `scboss`, zone `schard`, 29 rows; 29 new and 4 gone in 10 s without shots; 375 s of shooting to the win; chest; `RETAIL_MISSION_SCORE sc_elite`; Eschaton at (2000, 1232); room closed |
| `legacy_arena_check.py --map=sc --via=join` | PASS: zone `sc_boss`; the same sequence; `RETAIL_MISSION_SCORE sc`; comes back at the login spawn (no return point, see known differences); room closed |
| The Cathedral head on the wire (final runs of the two checks above) | PASS: the head showed each of its five stages at its start, then the gate (1 or 2) once the stage was spent. Normal: 5000, 15001, 20002, 25003, 50004. Elite: 7500, 22501, 30002, 37503, 75004. These are SCArena.PHASE_TABLE (Elite ×1.5) plus the gate revision. A solo shooter's own hits are not echoed (`_own_credit`), so the client sees a stage whole until it is spent. A stage ends only after its HP is dealt (`SCFight.report_damage`) |
| `legacy_arena_check.py --map=sc --via=join --players=2` (two clients, the room's co-op books) | PASS: both shoot; after the win the first presses "Enter Eschaton" and leaves alone (the second stays, zone `sc_boss`); the second gets its own chest offer, then leaves; the room closes after both |
| `session_regressions` (in-memory sockets) | PASS 3/3: publication disconnect, descriptor reuse, loading occupancy and room and Home lifetimes; the Dropship's Ironclad shield; held Graveyard victory press and Home return |
| `linux_check.sh --standalone` | Not run: it needs emsdk's clang, which this PC lacks. The real GCC 13.3 Linux compile and link of every new or changed file covers it (no warnings) |
| `all_maps_check.py --no-godot`, 229 targets at seed 12345 (target list from `map_rooms_no_godot.py`): base `725da0c6` binary against this branch | PASS, no regressions. Hosted went from 227 to 229: `hulk_normal@entry` and `sc_boss_elite@entry` are newly hosted, and base refused both "not hosted natively". 225 of the 227 rooms both host have identical arrival CreateWorlds (world props, art, spawn, every row). The other two are `egy_run@boss` and `gy_run@boss`: their scene (1,249 and 1,247 rows), walls, decor, beacon and world props are identical, and only the unseeded Dropship fight's opening rows differ (`fight_seed` -1, as lane MB documented). The killable-in-15 s set is identical plus `hulk_normal` (7/7 gone). `sc_boss_elite` is not killable in 15 s, as expected: its stages are timed (30-385 s). Summary line: "hosted 229 ... killable in 15s: 145 of 153 other rooms, 30 of 59 fight rooms". The Godot CreateWorld column is BLOCKED |
| SCons build (`scons -Q -j2 cache_dir=...`, 78 min on the shared PC) | Compile PASS. All 245 objects were built, including the six `sc_arena_*`, `sc_shot_kernel`, `client_anim_rules`, `sc_fight_room`, `session` and `egy_boss_room`, with no warnings in any new or changed file. The final `ranlib` of the 2.5 GB core archive on `/mnt/d` got a SIGTERM from outside this lane (`Error -15`), so `build/linux-release` has no linked binary: rerun `scons` there. The same objects were linked in WSL `/tmp` in SConstruct's order (202 PORTED_MODULES, 18 server objects): no undefined symbols, 839 MB `barsteak_server`. On that binary: boot PASS (588 ticks, 0 over budget); `legacy_arena_check --map=hulk_normal --via=map --goto` PASS; `legacy_arena_check --map=sc --via=join --players=2` PASS (stages 5000, 15000, 20001, 25002 and 50003; the second player stayed, then left; room closed) |
| Godot parity: `sc_fight_room_check.py`, `sc_arena_{phase,platforms}_check.py`, the actors dump, `run_travel_frames.py`, `boss_chest_sweep.py`, `sc_elite_publication_check.py` | BLOCKED (need Godot). Codex reported, on its Mac, phase 50,000/50,000, platforms 241/241 and actors 1,698/1,698 identical. Those runs were not repeated here, and the room check was never run |

### Known differences

- **The Cathedral rows were never compared with Godot.** Codex's notes called
  `ScFightRoom` "in progress" and its `sc_fight_room_check.py` was never run.
  The squid, hopper, shot and platform rows, the art clocks and the head's
  gate are Codex's port, and only their behaviour is checked here (above).
- **Hidden HP.** Godot's `_hide_hp` hides the Cathedral head's HP (`hidden_mode`)
  when every player's module reports rows below 0 (report 136
  "negative-rows=1": the Mac, Windows and web modules). The standalone instead
  shows the stage's HP and the gate. Every standalone room does the same
  (`run_room.cpp` and `godot_run_room.cpp` set `hidden_mode` false), so this is
  not new here.
- **`sc` comes back at the login spawn.** In Godot, `_arrival_point("eschaton",
  "sc")` gives (1432, 2000): the floor under the key depository (INFERRED from
  `eschaton_surface_y_at` over `eschaton_map.gd`'s rects). It is not in
  `hub_returns.json`: its rule does not hold with a room address, so the
  exporter's `--check` would refuse it, and `/map` never reaches `sc` anyway.
- **Already true of every `/map` trip (not changed here):**
  - The standalone sends an admin's `/map` through `portal_press`, so the trip
    opens a portal record and announces it (`RETAIL_PORTAL_OPENED hulk_normal
    #1`, and `sc_run #1` for `sc_boss_elite`, the mission TripFacts gives it).
    Godot's `/map` calls `_travel` directly.
  - The callout and key-winner damage tally is 0 in the arena rooms
    (`RETAIL_KEY_WINNERS ... damage={ 2: 0 }`). The base `725da0c6` binary's
    `gy_run@boss` clear logs the same. INFERRED: the play loop tallies under
    the record's `tally` key, and `boss_win` reads the room key.
- **Barrels, loot spot, `/rapid` portal and ledge drift.** The `hulk_normal`
  differences are the ones `gy_run@boss` already has (lane MB's notes in
  mb-egy-arena-hub-calls.md).

### Needs a Godot parity run later

- `tools/sc_fight_room_build.sh`, then
  `sc_fight_room_check.py --map=sc|sc_boss_elite --frames=23460 --every=15 --hits=37:100000`
  (`game/tools/sc_fight_room_record.tscn`): the full arena rows, frame by frame.
- `sc_arena_phase_check.py`, `sc_arena_platforms_check.py` and the actors
  dump, to confirm Codex's 50,000 / 241 / 1,698 on the current tree.
- `run_travel_frames.py --run=sc_boss_elite` (and `hulk_normal`) against the
  Godot hub's `/map`: the CreateWorld rows, LoadPVid and world props.
- `research/tools/wire/boss_chest_sweep.py --rooms=sc,sc_boss_elite` and
  `sc_elite_publication_check.py`: the chest and exit spots, the head and squid
  art, the void strip and the sounds.
- `godot_export_hub_returns.gd --check`, for the two new return points.
- `all_maps_check.py` with Godot, for the CreateWorld comparison of the two
  newly hosted targets.

### Decisions

- `/map sc_boss` stays "Unknown map", as in Godot (`retail_game.gd` `_run_route
  "map"` takes only the hubs, the Hives and `WorldMissions` ids, and
  `MAP_NAMES` sends `/map sc` to `sc_run`). The normal arena `sc` is hosted
  and was checked through `--travel-on-join=sc`.
- `hulk_normal` runs on `EgyBossRoom`'s `gy_run` variant rather than on a new
  export. Godot builds the same arena for both (`is_normal_egy_map`), and the
  export's `gy_run` variant has no run-only rows.
- Codex's files were taken unchanged. They compiled under GCC 13.3 with
  SConstruct's flags and no warnings. Codex's `sc_fight_room_check` stays as
  the parity tool for a Godot machine.
- Most checks ran on a hybrid link. The `-j2` SCons build was slow on this
  shared PC: ~60 objects in its first 35 min with other sessions compiling,
  then 78 min for the full resumed build. The shared `cache_dir` mostly missed,
  because the command lines carry each worktree's absolute paths (INFERRED;
  the command-coverage lane saw the same). So the 12 new or changed
  translation units were compiled with SConstruct's flags and linked beside
  the base `725da0c6` objects. The final checks were repeated on a binary
  linked from SCons's own objects (row above).
- The Cathedral damage evidence on the wire is the five stage starts, not a
  falling stage value. With `_own_credit`, a solo shooter never sees its own
  hits echoed, as in Godot. A stage only ends once its full HP is dealt.

## Home storage bug (2026-11-29)

Home-storage session, branch `claude/home-storage-eb789c` (base `f4bbc438`). Checks ran on x86_64 WSL
(GCC 13.3), loopback only, with synthetic accounts. Godot comparisons were BLOCKED (no Godot on this PC).

- **The bug** (USER-REPORTED 2026-11-29): "putting a shell into a shell storage after switching once makes
  the shell u put in the storage look wrong, like it's over the shell storage texture".
- **Cause** (reproduced over TCP on `f4bbc438`):
  - A bay's stored-shell figure and its glass case are both z −2. The original client draws equal z by
    object id (`WorldView::Drawable::compare`).
  - `HomeRoom` gave ids on first visible sight (`NetCapture.Ids.of`). So a bay that was empty when the Home
    first published got its figure's id after its case's.
  - A shell stored there got figure 3000084 over case 3000058, drawn on top of the glass.
  - The earlier switch is incidental: a store without one gives the same ids. A bay that held a shell at
    entry was always right.
- **Fix** (`1ffe3677`, `home_room.cpp`): a hidden walk sprite (an empty bay's figure, an empty chest
  slot's mark) still takes its id in walk order. After the fix the stored figure is 3000091, under case
  3000092.
  - Deliberate difference from Godot: the GDScript has the same first-sight rule (INFERRED from reading).
    A Godot comparison of a Home with empty bays or chest slots now differs in those ids.
- **Checks:**
  - boot PASS;
  - `session_regressions` PASS. Its Home case now stores into a bay that was empty at entry and checks
    that the figure's id is below the glass's. The same fixture linked with the base `home_room.cpp`
    fails it;
  - `shell_switch_wire_check` (standalone) PASS;
  - `admin_commands_wire_check` 54/54 (4 of 5 runs; one 51/54 run under load, failures not captured;
    that check never enters Home).
- **Test client** (`b4c79f06`): `starbreak_perf_client.Client.send` had no lock. A check's presses from
  its main thread raced the client thread's state replies on the RC4 stream. The server then dropped the
  client ("Invalid frame header"), MEASURED in a switch-then-store run.
- **`run_trip_check` on egy_run (0/3) and etl_run (1/3)** (`91c13ea5`): both the tool and the server.
  - Tool:
    - every egy_run link is a press door;
    - etl_run's `room_02_fixed_pattern` exit requires its `lab.switch` press;
    - a return trip lands inside the door it came through.
  - The tool now presses press doors and the room's switches, steps out before a walk-in, and sets a
    shut door aside. The server's dev print adds `RETAIL_RUN_PRESS_LINK` and ` requires=`.
  - Now: eff_run 3/3, etl_run 3/3, egy_run 0/3.
  - Server: the remaining misses are presses that never reach a kernel run room (`RetailRunRoom` builds
    no press targets). The ub-bugs session found this and is fixing it. Rerun egy_run and etl_run after
    that fix.

## Graveyard bugs (2026-11-29)

egy-bugs lane, branch `claude/egy-bugs-bc6ea5` (base `f4bbc438`). Three USER-REPORTED
live bugs on the C++ server. In each, the C++ fight logic matched the GDScript. What
was missing was a part of `retail_game.gd` that the standalone hub never passed to
its rooms.

- **`fd57ae5a` "seeking in egy not really working still".** The homing missiles
  (`/set seeking`, the missilers' `smissile`), the lizards' aim and the drones'
  steering all see the player late, as MEASURED on retail: 275 ms, the whole
  loop the player saw. On the multiplayer server, `retail_game.gd` keeps each
  client's `net_view_s` (its smoothed round trip + buffer + 75 ms), and
  `EgyFight.view_delay` takes that off the 275 ms. That was the 2026-11-21 fix
  for "laggy, and swing too wide". `PlayRules` already kept `net_view_s` in the
  client's books, but `publish_run` never put it in the fight's player rows. So
  a remote player was seen 275 ms late on top of its network.
  - The rows now carry `view_s`, and `targetable` (`is_enemy_targetable`: not
    downed, not `/invis`).
  - The reply's buffer honours `BARSTEAK_CLIENT_BUFFER_MS`, as
    `_client_buffer_ms` does.
  - MEASURED with `research/tools/wire/egy_missile_lag_wire_check.py --server`
    (100 ms round trip, 150 ms buffer): the turns followed the jumps 300 ms
    after them as received (450 ms seen). Now they follow at 50 ms (200 ms
    seen). Godot's own fix measured the same change, 300 to 50.
  - Singleplayer keeps the full 275 ms (USER-STATED 2026-11-21).
- **`33893335` "the lizards that come out of mechs are a little weird".** A dead
  mech stays for `MECH_DEATH_DELAY` (0.21-0.32 s on the client's clock, the
  trip included), and its berserker climbs out in the Delta that removes it.
  `_credit_hit` sets each hit enemy's `kill_latency`, so the server waits only
  for what the connection leaves of that delay. The run rooms had this;
  `EgyBossRoom` did not, so every Dropship-fight mech waited the whole delay
  plus the network.
  - MEASURED with `kill_delay/pilot_latency.py` (`PILOT_SERVER=`), time from
    the kill to the mech's removal and its berserker's creation (always in the
    same Delta):
    - straight: 314 ms before, 163 ms now;
    - through a 60-120 ms proxy: 483 ms before, 216 ms now;
    - Godot after its fix: 131 ms and 250 ms.
- **Checks on the final binary** (x86_64 WSL, GCC 13.3):
  - boot READY with 0 errors;
  - `session_regressions` 3/3;
  - `run_kill_check` `egy_run`, `egy_run@mid` and `egy_run@boss --goto
    --clear-dropship`: PASS, world/wall 1.000;
  - `admin_commands_wire_check` 54/54;
  - `egy_missile_lag_wire_check --server` 50 ms as received (200 ms seen).
  - Godot comparisons were BLOCKED (no Godot on this PC). The reference
    figures are the Godot runs recorded in `egy_fight.gd` and
    `NATIVE_CLIENT_STATUS_2026-11-09.md`.
- **`97b20475` "enemies still target the player if they are a spark".**
  `retail_game.gd` gives a room's controllers, mission adapters and kernel
  step only `is_enemy_targetable` players (`WorldHost.players_for_controller`).
  It marks a fallen player's stand-in `downed`. The C++ hub gave every room
  every player, so a Spark was chased and shot like a shell.
  - Now `run_tick` gives every room's player row `targetable`: not a Spark
    (`charprops.type` 0), not downed, not hidden.
  - `server/room_targets.hpp` (`targetable_rows`) feeds the kernel step,
    GodotRunRoom's missions, adapters and cave rooms, and MaRunRoom's
    controllers. The Graveyard, Hive and Cathedral rooms already read
    `targetable`. Doors, triggers and publication keep every player.
  - INFERRED, a GDScript gap closed: the `downed` mark lives on the death
    room's stand-in only, so the GDScript's Spark was a target again in its
    next room. Here the Spark itself is never a target.
  - MEASURED with `tools/spark_target_check.py`: enemy damage objects arriving
    on the player, as shell / Spark where it fell / Spark after a trip:

    | Room | Before | After |
    |---|---|---|
    | `eff_run` | 13 / 15 / 20 | 11 / 1 / 0 |
    | `egy_run` | 15 / 1 / 0 | 20 / 0 / 0 |
    | `egy_run@boss` | 24 / 1 | 16 / 0 |
    | `dumb_wave` | 8 / 25 / 24 | 9 / 0 / 0 |
    | `jungle_mid` | 24 / 33 / 30 | 25 / 3 / 1 |

    `jungle_mid`'s few are shots aimed at r4's no-target point, the room's
    origin.
  - Checks on this binary:
    - boot READY with 0 errors;
    - `session_regressions` 3/3;
    - `run_kill_check` `eff_run` and `egy_run@boss --clear-dropship`: PASS,
      world/wall 1.000;
    - `admin_commands_wire_check` 54/54.
- **Seen in passing, not fixed:**
  - The C++ hub never sends `retail_game.gd`'s `dead` control: freed Godot
    enemies, by hurtbox link, except mechs. So a lizard that a teammate or the
    server kills stays drawn until its destroy plays, a buffer later (the
    2026-11-09 co-op report).
  - The Dropship victory's tick took 0.2-2.7 s in every run, the base's
    included (636 ms there). It is right after `RETAIL_MISSION_SCORE`. Cause
    not looked into.
  - `is_enemy_targetable`'s `is_present` (a client silent for `STALE_MS`) is
    not ported.

## Underground Base bugs (2026-11-29)

Session ub-bugs, branch `claude/ub-bugs-2fc606` (base `f4bbc438`), commits `53fdab75`, `7a366461`,
`5cdf0a90`. The user found three bugs on the live C++ server (USER-REPORTED 2026-11-29): "teleporters
don't work in ub", "players can't leave infinite waves", "I also couldn't go back to eschaton when I
went in ub". New check `native/standalone/tools/ub_wire_check.py`: loopback, one or two synthetic
clients over the original protocol. It covers telepads, the Eschaton portal, the Endless Wave's pad,
/lobby, /eschaton and [H]. Its default set went from 9/15 before to 15/15 after (x86_64 WSL,
GCC 13.3).

- **No press reached a run room** (`53fdab75`).
  - `retail_game.gd _objects` rebuilds `record.targets` every publication, and
    `_object_rows_script` makes each live object with `interact > 0` a press target.
  - The standalone's `RetailRunRoom`, `GodotRunRoom` and `MaRunRoom` never built targets, so
    `PlayRules::input` found nothing to press. That covered every kernel run room, every
    Godot-driven mission room and lane MA's rooms: their Eschaton portals, interact links,
    switches and exits did nothing.
  - Now `RunRows::press_targets_begin` / `press_target` (native/src/run_rows.*, C++ only) do the
    same on the hub's clock, with `PRESS_HISTORY_MS` 2000.
  - Also: a mission room's press "leave" named nobody, which `Hub::run_notes` reads as everyone
    in the room. It now names the presser, as `WorldHost.leave_mission` ->
    `retail_room.gd retail_leave(interact_user)` does.
  - MEASURED: before, `portal:eub_run` and `portal:ub_run` made no trip. Now they reach Eschaton
    (zone lobby).
  - `wavein:eub_run --seed=3`: the Elite entry room's orange pad now takes the player into
    `dumb_wave@entry#1`, the run's instance.
- **Telepads** (`7a366461`).
  - `ub_run`: 9 of its 15 recorded floors had no `interactreaction.teleport` and no use mark on
    any pad anchor: every room of the 2026-11-17 run, plus the 2026-11-15 run's entry, sector_1,
    one sector_7 and approach. So did 3 of `eub_run`'s 30. The original client moves itself on a
    use (Reaction.teleport), so those pads did nothing. MEASURED: 18 of 18 in ub_run's entry. The
    pack is shared, so Godot had the same problem.
  - INFERRED pairing: in every floor that kept its targets, 348 of 356 anchors pair with the next
    anchor in id order: 1st with 2nd, 3rd with 4th, and so on (eub 314/318, ub 34/38).
    `fullrun_eub_gen.cpp restore_telepad_pairs` pairs the other floors that way at load. It adds
    the recorded use mark (type 6), the reaction (sound dumb.teleport) and the mechanics' pairs. A
    floor with an odd count is left as recorded.
  - Wave rooms (`dumb_wave`, `dumb_normal_wave`): r4's data has no teleport reaction in any room,
    and `dumb_common.gd use_telepad` returns for the original client's player. Their pads did
    nothing either. `GodotRunRoom` now gives each scene telepad's anchor the use mark and a reaction
    to its destination's anchor, as `_boss_telepad_reactions` does for the boss room. This is C++
    only: the GDScript has no such fixup.
  - The Elite run and both boss rooms already worked, once the client applies the later
    IDESCRIPTION modifies. (`mark_telepads` runs after the arrival's CreateWorld.)
- **The Endless Wave's way out** (`5cdf0a90`).
  - `dumb_wave` never completes: it has no doors. Its recorded spawn object 35 is the anchor of the
    orange pad players arrive on, a teleport use (interact 1, type 6, no reaction).
  - The server published its spawn marker in that object's place, and nothing answered a press
    on it. The only ways out were /lobby, /eschaton and [H], and the waves' damage cancels the
    [H] countdown.
  - INFERRED: the pad is the room's way out, like the Elite run's orange pad that leads in (a
    type-6 use that the server answers). `GodotRunRoom` now publishes the anchor as recorded,
    without its spawn flag, as a press target. `Wave::on_interact` sends the presser alone to
    Eschaton.
  - This is C++ only: the GDScript `dumb_wave.gd` still has no way out there.

Checks on the final tree (x86_64 WSL build, loopback, synthetic data; Godot comparisons BLOCKED on
this PC; `GAME-TEST-RUNNING` absent):

| Check | Result |
|---|---|
| boot (10 s) | READY, `STANDALONE_EXIT`, 595 ticks, 0 errors |
| `ub_wire_check.py` (default set) | PASS 15/15 (before: 9/15) |
| `ub_wire_check.py --case=wavein:eub_run --seed=3` | PASS (orange pad 157 -> `dumb_wave@entry#1`) |
| `session_regressions` | PASS 3/3 |
| `admin_commands_wire_check.py` | PASS 54/54 |
| `run_kill_check` eub_run, ub_run (30 s) | ok, world/wall 1.000, gaps p99 51.1 ms |
| `run_kill_check` eub_run@boss, ub_run@boss `--goto` (60 s) | ok, world/wall 1.000, gaps p99 51.1 ms |
| `handshake_check --standalone --clients 3`, `admin_server_check` | PASS |
| `run_trip_check` eub_run | 3/3 |
| `run_trip_check` ub_run | 2/3: the third door is the mid room's, which requires `encounter:mid` (both its doors) |
| `run_trip_check` egy_run | 0/3, "no walk-in door in egy_run@entry#1", as recorded before this series |

Per commit: the checks ran once, on the final tree, and each commit's C++ is a subset of it. The
committed files are byte-identical to the built sources.

Not done:
- The GDScript reference was not changed for the wave rooms' pads or the Endless Wave's way out, so
  a Godot rollback would still lack them.
- Later, on a scratch build of this branch plus home-storage's unmerged `91c13ea5` (its
  `run_trip_check.py` presses press doors and switches) and `b4c79f06` (perf client send lock):
  egy_run 3/3 (0/3 without this series), etl_run 4/4 (link 14 opens after the `lab.switch`
  press; it stayed shut without), eff_run 3/3. Other run rooms' presses were not walked.
- `ub_wire_check.py` presses from its main thread beside the perf client's state replies; until
  `b4c79f06` (the client's send lock) is merged, its frames can interleave.

## Eschaton bugs (2026-11-29)

Eschaton bugs lane, branch `claude/eschaton-bugs-c47f82` (base `f4bbc438`). Live bugs on the
C++ server, USER-REPORTED 2026-11-29 (the Temple ones relayed by the main session). Each was
reproduced over loopback with synthetic clients, fixed in the C++ against the GDScript
reference, and checked on native Linux x86_64. Godot runs were BLOCKED here (no Godot). Not
deployed.

| Commit | Bug | Cause, fix |
|---|---|---|
| `a1d10f16` | "donating keys doesn't really work" | `Hub::prepare_scene` dropped each scene entry's `kind`, which `PlayRules`' press reads (`_target_kind`), so a pillar press did nothing (the client still spent its key). Targets keep their kind now; the deposit event plays the pillar's 264 ms `lobby.keydrop` and then `_show_key_pillars`; `pillar_vid` reads HubShops' depository; `take_key_drop` takes only the pillar's zone, once. |
| `59a9dc15` | "sc opening sequence not working, a portal doesn't even appear" | The hub only printed HubShops' `open`/`close` events. `Hub::cathedral_event` now plays `_eschaton_event`: the depository's 9 s opening under shake 8, then the Star Cathedral portal (Godot's two rows: interact, mk 5, MEASURED 64 x 100 at (1400, 1830); art `lobby.scportal` arrival 726 ms then idle) leading to `sc_run`; the closing removes it and closes the Cathedral's portal-book entries. |
| `f6dbb229` | "the dummy in eschaton shouldn't report its health" | `_hide_dummy_hp` was never ported. In a room where every player reports `negative-rows=1` (the arriving one too) the dummy goes out at 1 with no max, as live; otherwise 500,000,000 / -1, as Godot. |
| `88a9dfe0` | "tl/etl boss shouldn't report its health" | `RetailRunRoom` set `hidden_mode` false and had no `_hide_hp` branch. Ported `_hidden_begin` (the hub's per-room mode) and `_hide_hp` for `HIDDEN_HP_VIDS` (SC head, Elite UB boss parts, `lab.zomputer`/`zomputerc`) and the barricade turrets at removetype 0. |
| `a565ed6a` | "the shields shouldn't report their health" | USER-REQUESTED: `lab.zshield` (the Temple mid's 8 shield blocks) added to the same rule. Live and the GDScript show theirs (MEASURED 9000 hp). The Graveyard has no shield objects with HP (its rooms' HP rows are the loaders and mechs), so nothing there changes. |
| `6d8147be` | "Key master is also broken. He thinks I'm not in a faction even though I am" | `Hub::hub_client` never filled the faction, so the Key Master always saw none; the portal trip had the same gap (faction keys never locked a portal). Ported `_faction_name` (the player's name, then the social store's faction, then its display name) for both, and the dropped `save_character` social action (`RetailSocial._apply`: the members' `factionname`). |
| `a84c5f4b` | "someone hitting the dummy in eschaton did not show it getting damaged animation" | The hub ran no state reply in Eschaton, so no hit reached the dummy (in Godot `_credit_hit` -> `TrainingDummy.take_damage` -> `_play_hit`). Ported: `Hub::hub_state_reply` (RetailPlay on the hub record) and `dummy_rows` (`lobby.tdummy` state 1 for 264 ms, MEASURED live, then idle; the flash serial). Health stays hidden. The Temple boss and shields have no server hit animation to restore (`hit_watch_check.py`: hiding only removes their health numbers). |

Checks:
- New `native/standalone/tools/eschaton_wire_check.py`: 10/10 (with the dummy-hit check); each phase failed on the base build
  `f4bbc438`. It covers the deposit
  (count, firework, pillar art, key spent), a pillar filled to 250, the opening and portal,
  the trip into `sc_run@boss`, the closing, the dummy at 1 or 500,000,000 by module, and the
  Key Master: a player without a faction is told so and refused; a registered member is
  greeted with "Faction: Keyholders." and buys a faction key; the key locks a gate's portal
  to Keyholders and the other player is refused there.
- `run_kill_check.py --negative-rows` (new): a client whose own number on a placeholder row
  runs below 0. `etl_run@boss` / `tl_run@boss --goto`, 330 s: the boss at 1 with no max,
  1,576,250 / 1,227,500 dealt and all credited; the boss dies with `RETAIL_BOSS_DEFEATED`,
  the callout and the chest, as in the plain run (no module, HP shown).
- Temple mid, `--negative-rows`, 60 s: the 8 `lab.zshield` at 1 with no max (were 9000 /
  4500); hits credited from below 0; 4 of 8 gone on the 15 s gates, as before. The
  `sc_run@boss` and `esc_run@boss` head goes out at 1 too.
- After each commit: boot clean, `session_regressions` 3/3, `admin_commands_wire_check`
  54/54, `admin_server_check` PASS.

Known differences and follow-ups:
- The pillars start at 0 on each server start and aren't saved, as the GDScript retail server
  (`_setup_depository`). A deploy empties them.
- The SC portal's per-entry animation (live `{animid 3, time 1386}`) isn't played (nor by
  Godot's server).
- The defeat callout's damage tally reads 0 (`damage={ 2: 0 }`) in both modes; this was there
  before.
- Hidden HP is ported for the kernel run rooms (`RetailRunRoom`), which host every hidden vid
  probed here (the Temple boss and shields, the SC head, the Elite UB boss shield).
  `GodotRunRoom` and `MaRunRoom` still publish with `hidden_mode` false.
- The Temple mid spawns zombie seeds per credited shield damage. Hidden shields credit every
  point dealt, continuously. Before, credit stopped at the shield's HP until a re-send. Worth
  watching with the lab_mid zombie work.

  - GDScript's walk-in doors (`full_run.gd _check_boundaries`) also take only
    `players_for_controller`, so a downed player in its death room cannot use
    them. The C++ doors still take every player. Left unchanged (not
    reported; changing it could strand a Spark).


## Temple mid (2026-11-29)

Lane: the Temple of the Lost mid room (`tl_run@mid`, `etl_run@mid`, the zombie
room) on the live C++ server, USER-REPORTED 2026-11-29 (tl-mid session,
branch `claude/tl-mid-8bf6f9`, base `4fefb0f8`). Numbers MEASURED on this PC's
WSL Ubuntu 24.04 x86_64 (GCC 13.3), `GAME-TEST-RUNNING` absent, other sessions
building at load 2-5 unless noted. Godot reference checks BLOCKED (no Godot).

### 1. "investigate the lag"
- **Not ARM-specific and not the bot's starved CPU: the server degrades.**
  `run_kill_check.py --run=etl_run@mid --goto --seconds=60`,
  `BARSTEAK_LOAD_LOG=10`, `BARSTEAK_ROOM_THREADS=1` (the A1's pool size),
  server ticks per 10 s:
  | where | base `4fefb0f8` | this branch |
  |---|---|---|
  | unpinned (20 threads, 8 room threads) | 488, 295, 135, 95, 75, 55 (one run); 555, 468, 454, 573, 595, 600 (another) | 557-601 (ok); 565-601 (ok); 562, 445, 473, 598-601 |
  | server + bot on 2 cores | 569-602 (ok) | 574-600 (ok) |
  | server + bot on 1 core (the A1's pattern) | **444, 145, 95, 65, 50, 40** | 524, 220, 115, 80, 60, 45 |
  | server alone on 1 core, bot on 4 others | 511, 245, 115, 85, 60, 50 | 511, 175, 75, 55, 40, 35 |
  The A1 (cb64af6c, bot on the same 4 cores): 467, 125, 60, 40, 30.
- **Trigger: the shields' `_refused` reset.** The kernel never answers a
  shield's credited hits with HITPOINTS, so `run_room.cpp` resets a shield to
  9000 500 ms after its last credit (`RETAIL_HP_REFUSED ... 0 -> 9000`,
  ~470-540 a minute). The test bot takes 25 % of every object's maximum per
  reply, so each reset refills ~45 seeds per shield: 14,500-17,000 seeds and
  18-40 M damage a minute (~300k DPS). Seeds come with the clock (the
  resets), kills with the reply rate; once the server slows, seeds and
  zombies pile up (4,000-5,800 seeds in flight, 8,500-11,000 rows) and
  publication (5.7 s per 10 s) and the frames (3.5 s) take the main thread.
  Bistable: the same build recovered in one unpinned run and not in another.
  **Experiment** (a binary with only the reset skipped, not committed): one
  shared core, **557, 600, 600, 601, 601, 601**, mean tick 0.6 ms, seeds
  ~0, 4 of 8 shields gone, world/wall 1.000, RUN_KILL ok. The reset is armed
  by `credit_hit.cpp` (`credited_at` while `record.hidden_mode` is false);
  the eschaton-bugs session's hidden Temple shield HP is the place to end it
  (told). Real players: their seeds follow their own damage (retail keeps
  throwing seeds below 0), so the reset shows them a shield jumping back to
  9000 but does not multiply their seeds; the test's collapse is the bot's
  model plus the reset.
- **Per-zombie cost** (`crowd_view_check.py`, 1,200 stress zombies, no damage):
  - unpinned: compact client 529, 485, 440, 408 ticks per 10 s; legacy
    client 346, 270, 240, 230. The near-only view costs the server: each
    publication sorts the crowd per client, copies the view, diffs it alone
    and churns creates/destroys (5,400 in 40 s).
  - server + bot on one core: 1,200 zombies compact 203, 200, 165, 165
    (legacy 159, 135, 125, 130); 500 zombies compact 572-602 (legacy
    496-575).
  - server time per state reply at 500 rows (both show all 500): **2.0 ms
    compact vs 5.7 ms full rows**; upload 101 vs 745 KB/s.
  - profile (1,200 zombies, compact): kernel frame 41 % (the kernel request
    27 %), publication 36 % (row copies 12.6 %, Steering 7.9 %, Crowd 5.4 %,
    diff 6.4 %), state replies 20 %. Each kind's Crowd is now built only for
    the clients here (byte-identical).
- Left: 1,200 zombies do not hold 60 Hz on one core with either client. The
  publication's per-row work (perf-20's "What still limits it") is the next
  lever; not changed here.

### 2. "the zombie enemies can get spawned outside of the map" (`6ce9339f`)
- Cause: a seed (`lab.zombieseed`) is BLOCK_REMOVE_ALL (blocktype 3). The
  client and the run room remove it at its first terrain contact; the kernel
  (as `lab_mid.gd` and the reference `session.py`) mirrored only floors from
  above, so a seed that hit a wall or the ceiling flew on through it and made
  its zombie on top of the ceiling, in the walls or in the sealed fill.
- Fix (`fullrun_lab_mid.cpp`, game runs only): the hall flood-filled on a
  4096 mp grid from the boss's start; a seed also ends where it runs into a
  solid from the side or below or is made inside one, its zombie at the
  nearest place in the hall; a landing over a wall's face moves along its
  floor; the stress hook uses only the hall's floors. GDScript unchanged.
- `lab_mid_spawn_check.py` (new; every create and later XMP/YMP against the
  hall): base 117 of 16,510 zombies outside (67 in a wall, 50 beside the
  hall), and at rate 0.01 25 of 2,739 made and 104 positions outside; new
  etl 0 of 10,149 and 0 of 10,088, tl 0 of 9,969; rate 0.01 etl 0 of 2,812
  (23,926 positions, 0 outside), tl 0 of 1,659 (11,668, 0 outside).

### 3. Every zombie shown (`a98a2aab` server, `05bb6239` client modules)
USER-REQUESTED 2026-11-29: "There's a feature where only the zombies close by
are rendered. I don't like that" (as many as possible, all shown).
- The modules cut each kept state-reply row to hitpoints and maxhitpoints
  (the only fields the server reads from a row) and say "compact-rows=1" in
  report 136. The server budgets such a client's crowd at ~21 B a zombie
  (hit points counted as a 10-byte negative), so the 56 KiB budget shows
  every zombie up to ~2,800; a client without the flag keeps the old budget.
- `crowd_view_check.py` (new), 1,200 zombies: compact 0 left out (1,417 held),
  all 1,200 killed, none destroyed early, largest reply 13,415 B; legacy up to
  860 left out, 45,856 B. 3,000 zombies compact: 2,857 shown, 28,737 B.
  Received with all 1,200 shown: 98 KB/s unpinned (retail: 225 KB/s at 660).
- Byte parity (`tools/wire_replay.cpp`): the server change alone on base:
  20 clients 45 s (default rotation, with tl_run@mid and lab_mid) and one
  player etl_run@mid 60 s at 0.25 identical to base (FNV dc62d98f435bd5fe,
  5abf5ff084635113). The whole branch: identical without the mid rooms (20
  clients, FNV ffd66014c5dd18c8); the mid rooms differ (the spawn fix).
- Clients: Windows DLL builds with MinGW (no warnings); Mac: g++ syntax-only
  with stub mach headers gives the same 73 Mac-API errors as base; web: the
  whole inject.js parses (Chromium), bs_state runs right under JScript on a
  fake heap. **No real client was run; a client release needs the user's OK.**

### 4. Kill checks (final build `96ae34f4...`, unpinned)
- `etl_run@mid`, 3 runs: ok (557-601 ticks, 4 of 8 gone), ok (565-601, 4 of
  8), FAILED (562, 445, 473, 598-601; 3 of 8 gone); world/wall 1.000 in all.
  Base `4fefb0f8`, 3 unpinned runs: FAILED in all (1, 3, 3 of 8 gone; one
  collapsed to 55 ticks). The check stays flaky until the shield reset
  (section 1) is gone: this branch does not touch it.
- `tl_run@mid`, 2 runs: ok (583-601, 4 of 8), ok (564-601, 4 of 8);
  world/wall 1.000.
session_regressions 3/3 PASS; boot READY with 0 errors.

## Godot removed from the source (2026-11-29)

USER-REQUESTED 2026-11-29: "for barsteak source remove all the godot shit plz". Session
remove-godot, branch `claude/remove-godot-795520` from `02710794`; nothing pushed or deployed.
The git history keeps everything removed. Status note with the merge list:
`side-session-notes/local_11ad69a4-.../remove-godot-status.md`.

**Commits** (13,819 files and 152.9 MB removed in all; tracked files 32,484 -> 18,668):
- `fff36439` the GDScript and the Godot project: every `*.gd`, `*.tscn`, `*.tres`, `*.import`,
  `*.uid` outside the tool folders, `project.godot`, `export_presets.cfg`, `game/.godot`,
  `game/addons`, `game/net/web_host` (10,867 files, 32.5 MB). The web bridge's default
  `user://bridge-accounts` folder name came from `project.godot`; it is a constant now (same folder).
- `12ff6923` the GDExtension build: `native/SConstruct`, `native/build_web.sh`, `game/bin/*`,
  `native/client/windows/build_server.sh`, and the 139 `native/src` files the standalone never
  compiles or includes (75 `.cpp`, 63 `.h`, `room_tables_data.inc`; 150 files, 58.3 MB).
  `#ifdef/#ifndef BARSTEAK_STANDALONE` resolved in 30 kept files. MEASURED: `g++ -E -P` of all 263
  standalone-compiled sources identical before and after (web_bridge.cpp differs by the constant).
- `bb941dfb` godot-cpp: the 27 files the build uses (20 headers incl. 3 generated, 7 math sources)
  copied unmodified, with godot-cpp's MIT licence, to `native/standalone/third_party/godot-cpp`;
  SConstruct and the tool build scripts point there; the rest of `native/godot-cpp` removed (173
  files, 39.4 MB, plus the 19 MB generated `gen/`). MEASURED: the generated headers are
  byte-identical when generated for arm64 and x86_64, so a clean checkout needs no header step.
- `288d811e` the Godot-only tools and verifier scenes (2,629 files, 22.6 MB): `game/tools`, the
  research `.gd/.tscn` probes, 131 research wire checks and the perf runs that start only Godot,
  the Godot web export, `oracle/deploy.sh` and the Godot units, the bot-training pipeline, 25
  `native/standalone/tools` checks whose reference was a Godot run, the `godot_*.gd` recorders,
  `data_sources_check.py` (retired) and `sync_wire_props.py` (retired;
  `server/starbreak_wire_props.inc` is the source now). Tools that also run standalone keep
  working with the Godot option dropped (old flags still accepted).
- `80d834ca` docs: README, AGENTS, NEXT_AGENT_PROMPT, CODEX_HANDOFF, the standalone-handoff
  install and portability notes, native/, native/standalone/ and game/ READMEs; Godot-era text
  kept as history.

**Evidence** (WSL Ubuntu 24.04 x86_64, GCC 13.3, loopback; GAME-TEST-RUNNING present):
- Baseline `02710794`: boot, handshake, session regressions, admin_server, admin 54/54,
  eschaton_wire 10/10, ub_wire 15/15, web bridge 0 failures, egy_run@boss clear, run_trip 3/3.
- File opens of barsteak_server and the bridge (LD_PRELOAD log) through those checks: only
  `native/standalone/data`, `game/runtime/*.zip`, `game/data/**`, `game/assets/texture/*.bpb`, and
  `project.godot` once (the bridge; now the constant). Same 11 checks PASS with the baseline
  binaries on the trimmed `game/`.
- After `12ff6923` (clean export, cached build): the same 11 PASS (egy_run@boss world/wall 1.000).
- After `bb941dfb`: a `git clone --depth 1` built with no Godot and no header generation; every
  object and both binaries matched the cache: byte-identical to `12ff6923`'s.
- Final `80d834ca`, a shallow export built with no cache (245 compiles, 8 min 50 s, exit 0; only
  warnings already in unchanged code): all 26 checks exit 0: boot READY+EXIT,
  handshake PASS, session regressions PASS, admin_server PASS, admin 54/54, eschaton_wire 10/10,
  ub_wire 15/15, web bridge 0 failures, egy_run@boss clear (world/wall 1.000, worst gap 53 ms),
  run_trip egy_run 3/3, modules_smoke PASS, rng_selftest, death OK, home_trip OK, home_bay OK, chat
  OK (and --stores), world_check EFF and --peers (41/41 relayed), hub_login_frames, run_travel_frames,
  all_maps_check (eff_run@entry, sc_bonesaw hosted), wire ip_limit PASS and shell_switch PASS,
  `a1_local_verify --mode checks` PASS 6 / FAIL 0 / BLOCKED 3 (the Mac-only syntax proxy x2 and A1
  acceptance, as before; both Dropship victories PASS). barsteak_server sha256 `29a3e41d...`.
- Windows client: `barsteak_client.dll` and `BarSteakLaunch.exe` build with i686-w64-mingw32-g++ 13 and
  build.sh's flags, 0 warnings; their compiled inputs are unchanged; the launcher is byte-identical
  (the DLL embeds `__DATE__`/`__TIME__` and is not reproducible build to build).
- Not run here: macOS build, the Mac launchers and installer, real clients, `linux_check.sh` (needs
  emsdk + mingw on macOS), `a1_local_verify --mode soaks`.

**Left / for the user:**
- Publishing the web extension (`/srv/barsteak/play`, the extension zip, client add-on files, the
  Caddyfile) was only in `deploy.sh`; no C++-era script does it yet (`git show 02710794:research/tools/oracle/deploy.sh`).
- New Windows/Mac client packages have no Singleplayer server (it was a Godot export; there is no
  Windows/macOS package of the C++ server yet).
- Bots and the neural trainer went with GDScript. `research/docs/**` is dated history, not rewritten.

## World at 20 Hz (2026-11-29)

**Verified, ready to merge:** `2eeb72b5` (the 20 Hz tick), `505c66a5` (ETL/TL exploration on the
kernel's 1/60 s steps), and this section. Every check below passes. See the side-session note
tick20-status.md.

Lane: tick20 (branch `claude/tick20-ef4895`, base `02710794`). USER-REQUESTED
2026-11-29: "let's do it the same way as real starbreak. It doesn't seem like
doing 60 changes anything". Live StarBreak's server frame is 50 ms (MEASURED,
`research/docs/NET_SMOOTHNESS.md`: dt 50-55 ms, ~19.6 frames/s); the Godot
server ran every mission and the hub at 20 Hz since 2026-11-18
(`retail_game.gd` `WORLD_HZ_20_MISSIONS`, `research/docs/WORLD_HZ_20.md`,
`EGY_20HZ.md`, `REGULAR_MISSIONS_20HZ.md`). The standalone had kept 60.

### What changed
- **One switch.** `--world-hz=N` (its old spelling `--tick-hz` still works;
  `BARSTEAK_WORLD_HZ=N` in the environment when neither is given), 20..60,
  **default 20**. The main loop ticks at that rate; every room steps once a
  tick by `1/world_hz` s. The server prints `STANDALONE_WORLD_HZ 20 step_ms=50`
  after READY. The A1 unit needs no change (it passes no tick option); the
  rollback is `BARSTEAK_WORLD_HZ=60` in `/etc/barsteak.env` and a restart.
- **The rooms get the tick's real step** (before, every `frame()` used its
  1/60 default): run rooms, chests, kill-drop pickups, placed chests, Home,
  and the `--role` single-room mode (its Delta dt from the rate). The
  Cathedral rooms' 50 ms kernel steps are spread over the rate's ticks
  (`RetailRunRoom::ticks_per_second`, `FullRun._phase_wait`): at 20 Hz every
  tick is a step, as before every third.
- **Each module keeps its 60 Hz results by its own 50 ms path**, the one the
  Godot room hosts used at 20 Hz and the ports carried over (audited; file:line
  in the session's notes):
  - the run kernel: `Worker::steps60` (eub every room; efb/eff/ff exploration),
    `fullrun_step60.h` (EST hoppers and pollen, Derelict), EVQ at 1/60;
  - the Graveyard: EgyFight's chance rolls once a 50 ms tick (`roll_dt`), AI on
    50 ms thinks, swept moves, the minis on 1/60 s steps;
  - the mission adapters and Godot-run rooms: `slice_count` 1/60 slices
    (dumb, lab, jungle boss), 1/60 or 1/120 controllers (hulk, city, forest,
    jungle mid, ice, bonesaw, patriarch, cave boss), cave_fsm's 50 ms thinks;
  - the SC arenas: 1/60 slices; the Hive: every turn due; objects
    (`RunObjects::step`): ms with the fraction carried, trapezoid motion;
    chests and pickups: a swept fall.
- **Fixed: the Graveyard's hit flashes** (`egy_boss_room.cpp`, `run_room.cpp`).
  A credited hit was kept until one frame after the publication that showed
  it, counted in world frames; Godot counts it in process frames (60 fps). At
  20 Hz each hit showed in two publications (two flashes). Now the counter
  advances by 1/60 s frames (`step60::count`): one at 60 Hz (unchanged), three
  a tick at 20 Hz.
- **Opt-in 60 Hz sub-steps**: `BARSTEAK_ROOM_STEP60=<list>` runs the listed
  rooms' tick as 1/60 s frames (each with its shield pass): `all`, a kind
  (`kernel`, `graveyard`, `ma`, `hive`, `egy_boss`, `sc`, `godot`) or a map
  (`etl_run`, `etl_run@mid`). Unset by default (no module needed it); a
  rollback for one room kind without the whole server at 60.
- Input and state replies are handled as they arrive (the event loop runs
  between ticks, unchanged); publication stays one Delta per 50 ms tick;
  a credited kill still publishes at the next tick.
- Tools: `wire_replay --world-hz=N` (the hub ticks every 60/N client ticks;
  default 60, the replays recorded before); `soak_check.py` judges ticks and
  mean tick against the server's printed rate (was a fixed 60).
- Below 20 Hz is clamped to 20: the Graveyard AI thinks at most once a
  tick (`egy_mobs.cpp` `if`, 50 ms THINK).

### Accepted differences (all within one 50 ms frame; Godot's 20 Hz had them too)
- Blocked objects are tested at the tick's end (`run_objects.cpp`), so a
  removal can come up to 50 ms late, and a very fast object could pass terrain
  thinner than its tick's travel (600 px/s: 30 px). REGULAR_MISSIONS_20HZ.md.
- An object made during a tick starts at the tick's end (up to 33 ms later).
- Free falls integrate per tick: a Graveyard mob's fall ends ~5 px lower;
  chests land on the same floor (swept), a frame earlier or later.
- ETL pressure plate 67 -> 100 ms, EVQ 83 -> 100 ms (WORLD_HZ_20.md).
- Walk-in doors and boss triggers read the player's box once a tick (the box
  comes from 20 Hz client reports anyway).
- The STANDALONE_LOAD `over` count is now ticks over 50 ms (the step).

### Checks: base `02710794` at 60 Hz vs this branch at 20 Hz, same seed
MEASURED on this PC's WSL Ubuntu 24.04 x86_64 (GCC 13.3), ext4 stages.
`GAME-TEST-RUNNING` was present throughout, and another session's kill checks
shared the WSL during the first kill set (load 3-4 on 20 threads). Godot
reference runs BLOCKED (no Godot).

`run_kill_check.py` (seed 12345; `--goto` for the boss and mid rooms):
| run | base, 60 Hz | 20 Hz |
|---|---|---|
| egy_run | 76/76 gone, 14 loot, max gap 52 ms, w/w 1.000 | 76/76, 14 loot, 53 ms, 1.000 |
| egy_run@mid | 22/24, 51 ms, 1.000 | 22/24, 51 ms, 1.000 |
| egy_run@boss `--clear-dropship` | chest, sound, portal to Eschaton; max 970 ms (the victory tick), 0.996 | chest, sound, portal; max 100 ms, 0.999 |
| egy_run@boss `--clear-dropship --rapid` | next round in the same instance; max 781 ms, 1.000 | the same; max 100 ms, 0.999 |
| gy_run@boss `--clear-dropship` | chest, sound, portal; 55 ms, 1.000 | the same; 99 ms, 0.999 |
| eff_run | 88/88, 42 loot, 52 ms | 88/88, 40 loot, 55 ms |
| etl_run | 54/54, 4 loot, 56 ms | 54/54, 2 loot, 91 ms |
| etl_run@mid `--negative-rows` 60 s | 4/8 shields, 38.8 updates/s, 53 ms | 4/8, 19.8/s, 107 ms (shared CPU; clean rerun below) |
| etl_run@boss `--negative-rows` | ok, 87 ms | ok, 69 ms |
| sc_run@boss | ok, 381 ms | ok, 91 ms |
Every run ok at both rates, with every update gap's p50 50 ms. Loot counts
are the hub's unseeded rolls. The Graveyard boss rows are unseeded too
(`egy_seed` -1), so their mob counts differ run to run.

- **Updates a second:** 20.0 at 20 Hz everywhere. At 60 Hz a credited kill
  published on the next 17 ms tick, so busy rooms sent more (etl_run@mid
  36-39/s). At 20 Hz a kill publishes on the next tick, which is the regular
  one: 20/s, like live (19.6/s). The test bot deals damage per state reply,
  so it dealt about half as much in etl_run@mid (a property of the bot, not
  of players, whose hits follow their shots).
- **etl_run@mid tick time** (`BARSTEAK_LOAD_LOG=2`, 30 s, the same build):
  20 Hz: mean tick 7-11 ms, max 13 ms, 0 ticks over the 50 ms budget, room
  frames ~200 ms and publication ~200 ms per 2 s, gaps max 53 ms. 60 Hz:
  mean 11-13 ms, max 27 ms, 10-54 ticks per 2 s over the 16.7 ms budget,
  frames ~700 ms and publication ~700 ms per 2 s. The 107 ms gaps of the first
  run came in its first 20 s while another session's checks shared the CPU.
- Wire checks, the same at both: `admin_commands_wire_check` 54/54,
  `eschaton_wire_check` 10/10, `ub_wire_check` 15/15, `spark_target_check`
  eff_run and etl_run PASS (egy_run FAILs on the base too: "not standing
  among enemies", the check's own precondition at egy_run's spawn),
  `run_trip_check` egy_run, etl_run and eub_run 3/3 each,
  `session_regressions` 3/3, boot READY with 0 errors.
- **Byte parity:** `wire_replay --clients=8 --seconds=60`: the base and this
  branch at `--world-hz=60` send identical bytes (14,609 sends,
  `fnv1a64=ebf12ee278e6958a`). 60 Hz is unchanged. At 20 Hz the tick CPU
  fell from 24.6 s (base) and 23.7 s (this build at 60 Hz) to 19.4 s.

### Enemy motion, 60 vs 20 Hz (same seed, the player standing at its arrival)
A scratch tracer (one perf client, no combat) recorded every object's
published place against the world time the Deltas carried, 15 s a room; the
same build was run at `BARSTEAK_WORLD_HZ=60` twice and at 20 Hz. Objects
matched by id and vid, sampled every 100 ms.
| room | 60 vs 60 (noise) | 60 vs 20 |
|---|---|---|
| etl_run entry | identical (97 moving objects, 0 px) | before `505c66a5`: **chargers off their path**, one charger and its shield 1,920-1,970 px apart after 15 s; others mean 3-5 px. With it: chargers 0.3 px (below) |
| eub_run entry (kernel's 1/60 s steps already) | identical | within 10 px (lights 8 px, troopers 2.5 px: a tick's phase) |
| est_run entry (hoppers and pollen on `step60`) | identical | flyers mean 20 px (max 39), stingers 20 (29), stonepushers 0.1; removals within a frame (median 51 ms) |
| jungle_boss (mission adapter, 1/60 s) | identical | mean 0.5 px, p95 4.4, max 17 |
| sc_run entry | nothing moves without combat | the same |

**The chargers: a step-size rule in the ETL kernel.** `fullrun_etl_live.cpp`
`ground_step` turns a walker (charger, rover, shambler, stone, tumble) where
`ground.support(x + direction * speed * dt)` fails: the look-ahead grows with
the step, 2.2 px at 60 Hz and 6.6 px at 20 Hz for a charger (133 px/s). The
charger at 60 Hz walks down a step at x -3012 and goes on; at 20 Hz it turns
back at -3059, 4.5 s in. Godot's 20 Hz audit did not flag ETL
(WORLD_HZ_20.md lists only its pressure plate). **Fix (kernel):** the ETL and
TL exploration rooms run a 50 ms command as three 1/60 s runtime steps
(`EtlWorker`/`TlWorker::steps60`, as eub/eff/efb/ff already did:
`Worker::step`), so their rooms are the 60 Hz world's exactly; the mid and
boss keep the whole step. At 60 Hz it is one step, the same call as before.

**Checks of `505c66a5`** (a build of the branch with it, the same seed):
- motion 60 vs 20 Hz: etl_run's chargers and shields within 0.3 px (were
  1,920), turrets 5 px, seekers mean 1.4 px (max 11); tl_run every moving
  object within 10 px (p95 5 px). The only larger etl_run rows are shots whose
  ids moved by one (52 vid mismatches): different shots, paired by id.
- 60 Hz: etl_run's motion identical to the build before it (97 objects, 0 px);
  `wire_replay --clients=8 --seconds=60 --world-hz=60` byte-identical to the
  base again (`fnv1a64=ebf12ee278e6958a`). Tick CPU: base 24.5 s, this at
  60 Hz 24.2 s, at 20 Hz 20.0 s (-18 %).
- `run_kill_check` etl_run 54/54 and tl_run 77/77, world/wall 1.000, 20.0
  updates/s; `run_trip_check` etl_run and tl_run 3/3; `spark_target_check`
  etl_run PASS.

### CPU: 8-client soak, 60 vs 20 Hz
`soak_check.py --clients 8 --seconds 120` (the soak rotation of every kind of
room), the branch with `505c66a5`, `BARSTEAK_WORLD_HZ=60` then 20, the server
under `/usr/bin/time`: **SOAK PASS at both**.
| | 60 Hz | 20 Hz |
|---|---|---|
| server CPU (user + sys) | 54.2 s | **43.0 s (-21 %)** |
| tick time per 30 s window | 10.4-11.0 s | 8.4-9.0 s |
| room frames per window | 2.4-3.7 s | 1.2-1.8 s |
| publication per window | 4.3-4.9 s | 4.0-4.9 s |
| ticks over budget (16.7 / 50 ms) | 31 | 7 |
| worst tick (the window opening rooms) | 1,711 ms | 448 ms |
| ticks per 30 s with 8 clients | 1,701-1,801 | 595-601 |
The rooms' frames cost half; publication, state replies and the network do
not depend on the tick.
