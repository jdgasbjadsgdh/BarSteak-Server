# BarSteak Mac installer (2026-11-09)

USER-REQUESTED (2026-11-09): BarSteak as "a single installer that u download",
so that StarBreak launched through regular Steam (or SBPE's `RUN.command`)
shows the original title with **PLAY** (official servers, untouched),
**SINGLEPLAYER** (a simulator on the player's Mac) and **MULTIPLAYER** (the
hosted server, `research/docs/ORACLE_HOSTING.md`).

Build: `research/tools/mac_installer/build.sh` gives
`builds/mac-installer/BarSteak-Mac.dmg` (about 316 MB).

## Decisions

| Question | Decision | Why |
| --- | --- | --- |
| Package form | **`.dmg`** holding `Install BarSteak.app`, `Uninstall BarSteak.app` and `READ ME FIRST.txt` | One download. The apps run as the player (no administrator password, no root-owned files in their home). They can ask questions a `.pkg` cannot: whether SBPE is used (folder picker), and whether to quit Steam, which must be closed before its settings can change. A `.pkg` has no uninstall of its own and its scripts run as root. |
| Where | **`~/Library/Application Support/BarSteak`** | Per user. It is the folder SBPE's hook already reads (`steam-launch.path`) and where the client module's recorder writes. Nothing goes into Steam's or StarBreak's program folders. |
| Singleplayer server | **`BarSteak Server.app`**: the server exported with Godot 4.7.1's stock macOS **debug** template (universal, with the debug `libbarsteak` framework) | Godot 4.7's official templates refuse `--path` and scene arguments ("compiled without support for path overrides"), so the dev command line (`godot --path game res://server/starbreak_server.tscn`) cannot run on a template. Bundling the editor binary instead would be 347 MB and has the `editor` feature, so `reference_run_bridge.gd` would try `/usr/bin/python3`, which on a Mac without developer tools pops up an install prompt. The debug template plus debug library is the same configuration the dev launcher and the Oracle server run. |
| Client module | `libbarsteak-client.dylib` prebuilt (x86_64 like the game, macOS 10.13 minimum, ad-hoc signed) | Players have no `clang++`. The dev build has a macOS 15 minimum. |
| Signing | Ad-hoc only (no Apple Developer ID) | Paying for a Developer ID is the user's call (see Signing). |

## Automatic updates (2026-11-10)

From build 2026.11.10 the installer lays out an auto-updating install:
`BarSteak Steam Launch.command` is a small bootstrap that runs
`barsteak-update` (signed updates from our server) and then
`versions/<serial>/launch.sh` (the launch logic described below, one copy
per version, with the module and server beside it). `build.sh` also writes
the signed release of each build; `research/tools/client_update/publish.sh`
makes it live. Full description, tests and limits:
`research/docs/CLIENT_UPDATES.md`. Older installs (2026.11.09.2128 and
before) need this one manual install; the tables below describe the files
before that change.

## What it installs

`~/Library/Application Support/BarSteak/`:

| Item | What |
| --- | --- |
| `BarSteak Server.app` | Singleplayer server (Godot template 187 MB + pack 282 MB). Its `user://` is `BarSteak/server-data` (Godot log only). |
| `libbarsteak-client.dylib` | Title buttons and client compatibility (`native/client/retail_menu.cpp`). |
| `BarSteak Steam Launch.command` | The launcher Steam runs (`research/tools/mac_installer/BarSteak Steam Launch.command`). |
| `steam-launch.conf` | Settings written by each install: `BARSTEAK_MULTIPLAYER="193.122.239.245:2048"` (the reserved address since the 2026-11-10 rebuild; 150.136.45.125 before), and SBPE paths when chosen. |
| `steam-launch.local.conf` | Optional, the player's own settings, kept across installs (e.g. `BARSTEAK_OFFICIAL=0`). |
| `steam-launch.path` | The registered launcher, read by SBPE's hook. |
| `saves/` | The Singleplayer save (`--profile=saves/server-profile.json`; the server writes `server-profile.sav`). |
| `logs/<time>-<pid>/` | `launcher.log`, `server.log`, `client.log` (the last 10 launches). |
| `install-state`, `backup/` | What the installer changed, for the uninstaller. |
| `barsteak-setup.sh`, `steam_config.js`, `VERSION`, `Uninstall BarSteak.command` | Uninstall and status (`barsteak-setup.sh status`). |

Outside that folder it changes only:

- **Steam** `userdata/<account>/config/localconfig.vdf`, every account on the
  Mac: StarBreak's (app 420790) `LaunchOptions` becomes
  `"<home>/Library/Application Support/BarSteak/BarSteak Steam Launch.command" %command%`.
  Only while Steam is closed (Steam rewrites the file when it quits). A copy
  is kept beside it (`localconfig.vdf.before-barsteak-<time>`), any earlier
  launch option is saved in `backup/launchoptions-<account>`, and the edit
  touches only that entry (the rest of the file stays byte for byte). The
  Steam client itself is never modified.
- **SBPE** (only if the player picks its folder): `START_GAME.sh` gets the
  same `BARSTEAK-HOOK` block as the project's `Set Up Steam Launch.command`
  (either tool recognises the other's), copy kept as
  `START_GAME.sh.before-barsteak-<time>`. The older `SBPE-Mac` package's
  layout (`export DYLD_INSERT_LIBRARIES=…; exec "$GAME_EXE"`) gets an
  equivalent block in front of those lines (since 2026.11.09.1831). An
  `SBPE-Mac` folder whose `RUN.command` only forwards to
  `../SBPE-Mac-Windows-Parity` (`UPDATED_ROOT=`) stands for that folder; if
  the folder is missing, SBPE cannot start at all, so BarSteak leaves SBPE
  out and says why. Answering "No" to SBPE (`--no-sbpe`) removes an earlier
  SBPE setting and the installer's hook. Choosing another SBPE folder moves
  the hook.
- If another launcher was already registered (the project's own
  `BarSteak Steam Launch.command` on the developer's Mac), it is recorded and
  restored on uninstall.

The edits are done in JavaScript for Automation (`osascript -l JavaScript`),
because macOS has shipped no Python since 12.3 (`/usr/bin/python3` is only
a developer-tools installer prompt).

## How a launch works

1. Steam runs the launch option with `%command%` = the game. SBPE's hooked
   `START_GAME.sh` runs the same launcher with `SBPE_DYLIB` set.
2. The launcher checks the game's SHA-256 against StarBreak 1.14.6
   (`8ab9adf4…`, the build the module's hooks are pinned to). Any other build
   is started plain, without BarSteak (with SBPE when configured), so a
   StarBreak update cannot break the official game. `BARSTEAK_ANY_CLIENT=1`
   overrides.
3. It picks a free local port and starts `BarSteak Server.app` headless on it
   (natively on Apple silicon via `arch -arm64`; `--parent-pid` makes it exit
   with the game), waits at most 6 s for `STARBREAK_SERVER_READY`, then
   starts the game anyway. A supervisor restarts the server on the same port
   if it stops (at most 5 times). If the server cannot start, PLAY and
   MULTIPLAYER still work.
4. It `exec`s the game with `DYLD_INSERT_LIBRARIES=libbarsteak-client.dylib`
   (`:sbpe-mac.dylib` when SBPE is used), `BARSTEAK_NATIVE_MENU=1`,
   `BARSTEAK_LOCAL_PORT`, `BARSTEAK_MULTIPLAYER` and `BARSTEAK_RECORD=0`.

Differences from the developer launchers (`BarSteak Steam Launch.command`,
`Play Original Client Local.command`), which it otherwise follows: the
exported server instead of Godot and `game/`; the prebuilt module; saves and
logs in the BarSteak folder; the game starts before the server is ready; an
unknown game build runs plain; the client module's **message recorder is off**
(`BARSTEAK_RECORD=0`; the module's default records official sessions to
`BarSteak/recordings`, a research tool players should not get silently;
`steam-launch.local.conf` can turn it back on). `BARSTEAK_LOCAL_DATA=<folder>`
gives the game a separate settings folder (tests). Keep the two in step when
the dev launcher's server arguments change.

## Singleplayer server build

`build.sh` copies `game/` to `builds/mac-installer/stage/game` (what
`research/tools/oracle/deploy.sh` uploads, plus the editor's import cache, minus
`dev/`, `net/`, `web/`), and changes only the copy:

- `run/main_scene="res://server/starbreak_server.tscn"`;
- `run/flush_stdout_on_print=true`: without it the exported server's stdout
  to a file is buffered and the launcher never sees `STARBREAK_SERVER_READY`
  (found in testing: the first build's server looked "not started");
- `config/name="BarSteak Server"`; `user://` = `Application Support/BarSteak/server-data`
  through `.template` overrides, so only the exported server uses it (the
  editor that exports the staged copy would otherwise write its own log
  there on the build Mac);
- the export plugin `research/tools/mac_installer/server_export_plugin`
  (installed as `addons/barsteak_server_export`). The server reads raw files a
  game export does not pack: `assets/texture/dataVersion.bpb`
  (`starbreak_server.cpp`; without it: "Bundled DataVersion is unavailable or
  invalid") and every atlas set's `<set>.m.bpb` and `<set>.m0.<n>.png`
  (`BpbLibrary`, mip 0; the server is not `art_free`). Bundled Textures packs
  only `BpbLibrary.BUNDLED_SETS`; the plugin adds the other 85 files (all
  `.bpb`/`.pb` and the other sets' mip-0 pages). Mips 1-3 and the original
  client's `.d.` pages are never read by the server and stay out.

Export: `Godot --headless --path stage/game --export-debug "BarSteak Server"`.
The build then starts the exported server the way the launcher does and fails
unless it reports ready while running.

Startup: 42-55 s to `STARBREAK_SERVER_READY` on the build Mac at load
average ~25 (other sessions' builds and servers), 18 s in the last build at
lower load. Not measured on an idle Mac. This is why the game does not wait
for it.

## Uninstall

`Uninstall BarSteak.app` (on the disk image) or
`~/Library/Application Support/BarSteak/Uninstall BarSteak.command`
(`--purge` also deletes the save). It restores each Steam account's earlier
launch option (or removes ours), takes the SBPE hook out if the installer
added it, restores an earlier registered launcher, and deletes the program
files, settings, logs and backups. It keeps `saves/` (unless the player
chooses to delete it), `recordings/` and anything else not its own, and keeps
the Steam copies (`localconfig.vdf.before-barsteak-*`). If Steam is open, the
launch option stays and the launcher is replaced by a stand-in that starts the
plain game, so Steam keeps working until the player clears the option.

## Signing and notarization

USER-DECIDED (2026-11-09): "Ship unsigned for now" (no Apple Developer ID).

Today everything is ad-hoc signed (Godot's export signs the server app; the
build signs the module and the applets). macOS therefore blocks the first
open of `Install BarSteak.app` from a downloaded disk image:

- macOS 15 Sequoia and later: "Apple could not verify 'Install BarSteak' is
  free of malware". Click **Done**, open **System Settings > Privacy &
  Security**, click **Open Anyway** next to "Install BarSteak", enter the Mac
  password, then **Open Anyway** again. (Right-click > Open no longer
  bypasses this on 15.)
- macOS 14 and earlier: right-click (Control-click) the app > **Open** > **Open**.
- `Uninstall BarSteak.app` needs the same once.
- After that nothing else asks: the installer removes the quarantine flag
  from what it installs, and the launcher, server and module run without
  prompts. macOS may ask once to let the installer read the Downloads folder
  if the SBPE folder is there.

With an Apple Developer ID (Apple Developer Program, US$99 a year, the
user's decision): sign the applets, the server app (hardened runtime; its
GDExtension framework needs `com.apple.security.cs.disable-library-validation`,
which Godot's export entitlements offer) and the module with the
"Developer ID Application" certificate, sign the disk image, notarize it with
`xcrun notarytool submit BarSteak-Mac.dmg --wait` and staple it
(`xcrun stapler staple`). Players then open it with no warning. The game
itself is unsigned and unchanged; it loads the module through
`DYLD_INSERT_LIBRARIES` either way.

## Requirements (players)

macOS 11 or later (Intel or Apple silicon; the game runs under Rosetta as
always), StarBreak 1.14.6 from Steam, about 500 MB free. Steam is not
required to be closed for the install, but then the player pastes the launch
option (the installer puts it on the clipboard).

## Testing (2026-11-09)

All on the build Mac (macOS 15.7.4, Apple silicon) with a stand-in home
(`HOME=<scratch>/home`): copies of this Mac's five Steam accounts'
`localconfig.vdf` (one given a prior option `-windowed %command%`), a copy of
SBPE's original `START_GAME.sh` and `sbpe-mac.dylib`, a pre-registered "dev"
launcher and a `recordings/` file. The real Steam was open and the user was
playing; nothing of theirs was touched: no `before-barsteak` copy exists in
the real Steam folders, SBPE's `START_GAME.sh` is unchanged. (Early builds
wrote `BarSteak/server-data` into the real folder, from the smoke test and the
exporting editor; removed both times, and fixed as described above.)

| Check | Result |
| --- | --- |
| Install from the mounted DMG (copy marked quarantined) | 10 s; 5 accounts set; SBPE hooked; earlier registration recorded; no quarantine left; signatures valid |
| JXA edits | Hook output byte-identical to `Set Up Steam Launch.command`'s; unhook gives SBPE's original back; set/clear of a launch option leaves `localconfig.vdf` byte-identical |
| Uninstall | All five `localconfig.vdf` and `START_GAME.sh` byte-identical to before; `-windowed %command%` restored; dev launcher re-registered; save, recordings and own settings kept |
| Steam launch (the account's launch option read back from its `localconfig.vdf`, `%command%` = the installed `MVMMOClient.app`, run through `/bin/sh -c`; UI script in `BARSTEAK_UI_SCRIPT`) | Title shows **PLAY, SINGLEPLAYER, MULTIPLAYER** with official servers enabled (`[BarSteak] Native title menu: Official / Singleplayer / Multiplayer`; capture `00-title-three-buttons`; no click) |
| SINGLEPLAYER (build 2026.11.09.1634; the final 1645 differs only in the `.template` user-dir overrides and passed the build's smoke test, `BARSTEAK_OFFICIAL=0`, click 340,410 after the server was ready) | Joined the installed server: `RETAIL_TRAVEL 2 eschaton objects=276`, 324 state updates, the character moved; save written to `saves/server-profile.sav`; the server exited with the game |
| MULTIPLAYER (click 340,474) | Joined 150.136.45.125:2048 and moved in Eschaton |
| SBPE: the hooked `START_GAME.sh` run as SBPE runs it (`arch -x86_64`), then SINGLEPLAYER | Both modules loaded (`sbpe-mac.log`: configuration and hooks installed); joined Singleplayer |
| Uninstall `--purge` | Everything but `recordings/` and the restored earlier `steam-launch.path` removed |

| Build 2026.11.09.1713 (client module rebuilt from `retail_menu.cpp` of 17:09: no forced 40 ms server-time buffer on a non-loopback Multiplayer host; same server export as 1645) | Installed from the DMG; SINGLEPLAYER joined (299 state updates, moved) and MULTIPLAYER joined 150.136.45.125:2048 and moved; no client errors; uninstall clean |
| Build 2026.11.09.1817 (client module from `retail_menu.cpp` of 18:13: a repeated object create is skipped instead of aborting with "Duplicate object insertion"; the 1713 buffer change; `/hurt` refuses a Spark; same server export) | Installed from the DMG; SINGLEPLAYER joined (328 state updates, moved) and MULTIPLAYER joined 150.136.45.125:2048 at 18:20 and moved; no client errors; uninstall clean |

| Build 2026.11.09.1831: a friend's report (2026-11-09) | The friend chose `SBPE-Mac`, the forwarder package without `SBPE-Mac-Windows-Parity` beside it. SBPE's own `RUN.command` already stopped ("The updated SBPE Mac build is missing…"). BarSteak 1645 called its `START_GAME.sh` unrecognised and still pointed Steam launches at its old `sbpe-mac.dylib`. Now, tested with copies of those files: forwarder without target → SBPE left out with an explanation, `SBPE-Mac` untouched, and an upgrade from that 1645 state drops the old SBPE setting; forwarder with target → Parity used and hooked; the older layout → hooked, its hooked `START_GAME.sh` (SBPE beta 0.18) started BarSteak with both modules and joined SINGLEPLAYER (303 state updates, no client errors); switching folders and "No" move or remove the hook; uninstall restores the older `START_GAME.sh` exactly |
| Build 2026.11.09.1849 (client module from `retail_menu.cpp` of 18:42: shot layering, enemy and other players' shots behind the player and the player's own in front; `BARSTEAK_LAYER_TRACE` diagnostic, off unless set; same server export and SBPE handling as 1836) | Installed from the DMG; SINGLEPLAYER joined (325 state updates, moved) and MULTIPLAYER joined 150.136.45.125:2048 and moved; no client errors; uninstall clean |
| Build 2026.11.09.2128 (client module from `retail_menu.cpp` of 21:03: own avatar over other players, Z_PLAYER -30000 / Z_PLAYER_OWNED -29999 / Z_PEER -29998 / Z_BEHIND_PLAYERS -29997; hit numbers at Z_HIT_NUMBER -30020; same server export and SBPE handling) | Built only, **no game launched** (the user was playing, pid 32692, and the main session said not to start game processes). Checked: the source was unchanged during the build; the module is x86_64, macOS 10.13 minimum, validly signed; its instructions match a fresh build of the current source and carry -29997 (3 times) and -30020 (once); the DMG's installer signature is valid and it carries that module; installed from a quarantined copy (no quarantine left, signatures valid, launcher syntax OK) and uninstalled with all five Steam configs byte-identical; the server smoke test passed (ready in 7.9 s). Not checked: SINGLEPLAYER, MULTIPLAYER, and the layering on screen (nobody has seen either change on screen yet) |

Captures: `builds/mac-installer/test-captures/` (`00-title-three-buttons.png`,
`singleplayer-eschaton.png`, `multiplayer-joined.png`).

Bug found on the way, in the dev tree, not the installer:
`game/server/retail_catalogue.gd` (`_install_super_stats`) registered five
items all named "Super Stat"; the original client aborts on the second
(`ItemLibrary.cc:27 ... Duplicate use of type: 10302`) right after joining
SINGLEPLAYER, and on joining the Oracle server, which already ran it
(16:32; it had been deployed at 16:19). The Oracle session rolled the server
back to the 16:03 build at 16:32, and the main session fixed the tree at 16:33
("Super Stat I"-"V"). The installer's final build contains the fix. The fixed
server went live on Oracle at 16:37:38, so the Multiplayer join in the table
(16:41:54) ran against the fix (per the Oracle session).

Not verified: the applets' dialogs clicked through by hand; quitting Steam
through `steam://exit`; a launch started by Steam itself (Steam stayed open
for the user, so its `localconfig.vdf` was not changed); a separate macOS user
account (not created: it would change the system); Intel Macs; macOS before
15; a Mac without developer tools.

## SBPE for friends (2026-11-09)

USER-REQUESTED: a clean copy of SBPE to send a friend whose `SBPE-Mac` is only
the forwarder. `builds/mac-installer/share/SBPE-Mac-Windows-Parity.zip`
(222 KB, `.sha256` beside it; staged in `share/stage`): the 9 files SBPE
reads at runtime from `~/Downloads/SBPE-Mac-Windows-Parity` (`RUN.command`,
`START_GAME.sh` as before the BarSteak hook, `FIND_GAME.sh`, `PLATFORM.sh`,
`PREPARE_RETINA.sh`, `sbpe-mac.dylib` of 14:57, `config.ini`, `README.md`,
`LICENSE.txt`) plus `INSTALL FIRST.txt`. Left out: logs, crash reports,
captures, recordings, backups, candidate libraries, sources and the
dev-Mac-only tools. `config.ini` is the owner's, with the personal highlight
lists (`[native_highlight]` players and factions, `[native_spark_labels]`)
emptied and the lab features off (`plugin_loading_probe`,
`plugin_reconnect_lab`, `plugin_godot_bridge`). Tested in the stand-in home:
the zip extracted (quarantined) next to the forwarder `SBPE-Mac`, BarSteak
installed choosing `SBPE-Mac` (it used the Parity folder and hooked it), and
`SBPE-Mac/RUN.command` ran SBPE 0.19 (quarantine removed by its own
launcher, retina copy made) with BarSteak into SINGLEPLAYER (328 state
updates, no client errors); uninstall restored its `START_GAME.sh` exactly.

## Rebuilding and releasing

1. `research/tools/mac_installer/build.sh` (`--skip-server` to reuse the
   last export when only the scripts changed). It snapshots `game/` as it is,
   so build from a state that passes the dev checks.
2. Install the result on a test home and run the Steam launch test (above),
   or install it for real and start StarBreak from Steam.
3. Upload `builds/mac-installer/BarSteak-Mac.dmg`. When the Oracle server's
   address changes, update `barsteak-setup.sh` (the `BARSTEAK_MULTIPLAYER`
   line it writes) and the launcher's default, and rebuild.
