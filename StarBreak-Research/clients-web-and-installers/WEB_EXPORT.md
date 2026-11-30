# Web export

Open `game/project.godot` in Godot 4.7.1 and select the existing **Web** preset
in Project → Export. Its saved output path is preserved. For a website or
itch.io upload, choose `index.html` in a dedicated export folder and upload
**BrowserUpload.zip**. It contains all website files, including the numbered
content slices. The export folder also retains large original assets for local
checks; those originals do not belong in the hosted upload. Do not rename
individual files in the ZIP.
Keep Bundled Textures, Bundled Audio and Web Delivery plugins enabled.

The preset uses the Compatibility renderer, single-threaded WebAssembly and
Godot's default web sample audio. It requires no cross-origin isolation headers.
Probe scenes and screenshots are excluded from the Web package, including
captured QA images outside the runtime asset folders. All runtime scripts stay
included: selecting only the main scene misses some `class_name` dependencies.

## Latest build — host fix, verified 2026-11-08

Use `builds/browser-share-20261107-hostfix/BrowserUpload.zip` (clean commit
`2e88ee8e`, built 11-07, final verification 11-08). 225,924,465 bytes; 27 website
files; SHA-256
`e1cf92ece0d56246d67fdefc2ae86f64a514af7aef6dd9c709cf0f9c2508f0ae`.
Largest hosted file: 16,777,216 bytes (16 MiB). No upload was performed.

USER-REPORTED: the stretched title/poster looked wrong and must have no loading
bar; PLAY appeared black; the hosted game always failed with "Failed to fetch".
Reproduced at `https://jdgasbjadsgdh.itch.io/singleplayer` (old iframe upload
20359580). The host transparently decoded the first `.bin` because it began with
gzip magic, despite returning no Content-Encoding header. Its 67,697,166 returned
bytes and SHA-256 exactly match inflating the original 64 MiB gzip fragment;
subsequent fragments were unchanged. Rejoining those fragments cannot work.
Proof: `builds/verification/web-hostfix-20261108/itch-transform-proof.json`.

- Every compressed slice now starts with the opaque `BARSTEAK-CHUNK-1\n` header.
  The loader validates and removes that header before rejoining and decompressing
  the stream. The host no longer sees gzip magic at the beginning of the file.
  Both the boot pack and world pack use wrapped slices capped at 16 MiB including
  the wrapper. Failed fetches and interrupted response bodies retry up to three
  times, with a 90-second attempt timeout and a filename in the terminal error.
- The boot title uses separate native background/logo/font/menu components in
  the live title's window-pixel units (including devicePixelRatio), rather than
  scaling a whole 1280x720 screenshot. Its assets have preload priority. There
  is no loading message or progress bar on the title. Heavy content still starts
  downloading when the page opens.
- PLAY immediately displays the separate black Loading... card with progress.
  The HTML bridge stays visible until the native title or loading screen has
  actually drawn, instead of disappearing when startGame merely resolves. The
  loading card also uses window-pixel units independently of map zoom.

The extracted ZIP passes `verify_web_upload.py`, including every reconstructed
payload's hash and every hosted file's size. Startup regression 12/12, title
verifier PASS, inventory keys regression 16/16. Final browser verification uses a
server that models the observed itch.io gzip transformation and intentionally
cuts one content response short: wrapped files stay untouched, the loader logs
one retry, mounts the content, and reaches Eschaton with zero console errors.
The title has no progress UI and PLAY visibly opens the separate loading card.
Evidence: `builds/verification/web-hostfix-20261108/`. The live itch.io upload
still needs to be replaced with this ZIP.

## Earlier build — 2026-11-07, title-first loading and itch.io file limit

USER-REPORTED: itch.io rejected `index.pck.gz` at 201.86 MB (max 200 MB per
file). USER-REQUESTED: replace the generic browser startup page with the actual
StarBreak title/loading screens, start loading on page launch, wait after PLAY
until ready, and add an initial loading bar.

Exported from clean commit `79a86f63`, with the earlier keys crash fix and the
per-zone completion screens/movement retained. Upload
`builds/browser-share-20261107-title-loading/BrowserUpload.zip`:
225,743,678 bytes; 16 website files; SHA-256
`97911c89c2955d77dd11257deb1b9902875ad1c13aad1fd7cfebef02699dfc86`.
Every ZIP entry is below 200,000,000 bytes. Largest: 67,108,864 bytes (64 MiB).
The total ZIP may exceed 200 MB: the reported host restriction is per file.
No upload was performed.

- The smaller boot pack contains scripts, player/UI/title art, raw descriptors,
  sound effects, root item data and title music. The content pack contains map
  textures, map data, reference archives and other music. Both start downloading
  from page launch. `web_content_pack.gd` is shared by the texture/audio exporters.
- The initial browser view uses a rendered still of the existing title plus a
  real boot-download bar; it hands off to the live title as soon as the engine
  starts. There is no extra browser click-to-play/help page. Its PLAY button also
  works before the engine starts: the request is handed to the native title once.
- PLAY uses the existing black Hemi-font Loading... card, now with a real content
  progress bar. The game stays paused until the content pack is mounted and the
  starting room/deferred spawn setup are ready. The title music remains until
  play. A failed download remains covered with a reload instruction.
- `web_delivery_export.gd` divides compressed assets over 64 MiB into numbered
  `.bin` slices and embeds their manifest in HTML. The page caches each finite
  slice, joins them as a byte stream and then decompresses the original pack.
  Monolithic originals remain beside the local export but are omitted from the
  upload ZIP. An exporter guard rejects any remaining oversized ZIP entry.

Verification: `research/tools/verify_web_upload.py` checks ZIP integrity, every
entry's size, exported configuration, and reconstruction of all compressed
assets byte-for-byte against the originals. `web_startup_verify` 12/12,
`title_screen_verify` PASS, `room_instances_verify` 55/55, key inventory 16/16,
mission completion (including movement) 20/20. Browser checks used the extracted
ZIP and controlled HTTP download gates: content is requested before PLAY; the
live title appears with content withheld; PLAY stays covered, the bar advances
when the first slice is released, then Eschaton appears on completion. A second
cold-start test holds the boot pack too: one early PLAY click survives engine
initialization and enters Eschaton after content loads. Native code loads and
console has no errors. Evidence in `builds/verification/web-title-loading-20261107/`.

## Earlier build — 2026-11-07, inventory key crash fix

Exported from a clean worktree of `da8d1f8e` (committed work only), including
`37739606`'s individual full-map completion artwork and movement while the
completion screen is visible. Fixes the USER-REPORTED crash when selecting
inventory's KEYS cell after collecting keys: `_draw_keys_panel` assigned an
untyped `[]` to `Array[String]` in its populated branch. The new
`keys_inventory_verify` collects a real key and draws empty, collected,
multiple, all-types-at-cap and empty-again panels while capturing draw errors.
It reproduces the bug before the fix (12/16), and passes afterward headless
and with rendering (16/16). Completion verification 20/20 (including walking
while the overlay is visible), close 4/4, key depository 57/57, inventory
shortcuts 46/46. Evidence: `builds/verification/keys-inventory-20261107/`.

Upload `builds/browser-share-20261107-keys-fix/BrowserUpload.zip`:
224,627,582 bytes, eleven website files, SHA-256
`be3f8890d83b99f56ef7fed4e05733753788deddeb8820e7d90818b50bcf3c1f`.
Export has no script errors. ZIP integrity passes and its native library matches
the committed web library. Tested from the extracted ZIP over local HTTP:
PLAY reaches Eschaton, `BarSteak native code: loaded`, `/keys all 20` followed
by Tab and selecting KEYS displays all eight counts with no console errors.
Real pickup-to-inventory tested by the rendered regression tool; a mission win
was not played through in this browser check. No upload was performed.

## Earlier build — 2026-11-07

Exported from a clean worktree of `37739606` (committed work only, as asked):
everything in the 11-06 build, plus the `/keys` parse fix and the rebuilt web
libraries now committed (`66196574`), and the completion screens -- each
mission's own zone outro (DECOMPILED `_PVIDS[zonetype].outro`), TIMES COMPLETED
as `count/cap` or `MAX`, no screen for the Hive pair, and the player free to move
while it shows. Network protocol 18.
`Godot --headless --path game --export-release "Web" ../builds/browser-share-20261107/index.html`.
Upload `builds/browser-share-20261107/BrowserUpload.zip`: 224,627,550 bytes,
eleven website files, SHA-256
`dc335b32f801dd206df930591ec832dcbd8b520a8ae92f757d2abea207113ba7`.
No upload was performed.

Checked from the extracted ZIP over HTTP: the archive tests clean, its C++ library
is the committed rebuilt one, the console shows `BarSteak native code: loaded` with
no errors, the title screen shows and PLAY reaches Eschaton. Not checked in the
browser: a mission win's completion screen (rendered on desktop for five zones),
multiplayer, audio and persistence.

## Earlier build — 2026-11-06 (exported 11-07 10:28)

USER-REQUESTED: rebuild from the committed work only, not the working tree (it
held another session's unfinished changes). Exported from a clean worktree of
`26748489` -- the four room-instance steps: Eschaton and Home stand between
visits, travel in the real client's order with each room's own arrival window,
the server's shared Eschaton (network **protocol 18**), and the ported-mission
leak fix -- with
`Godot --headless --path game --export-release "Web" ../builds/browser-share-20261106/index.html`.
Upload `builds/browser-share-20261106/BrowserUpload.zip`: 224,627,253 bytes,
eleven website files, SHA-256
`f24dc6f277677853c85dbc5e4f106f35bb57fcffa745241b83b065a91c5dae7a`.
No upload was performed.

Two things the clean export needed beyond the commit:
- **The web C++ library was rebuilt** from `26748489`'s `native/` (`build_web.sh`,
  Emscripten 4.0.20). The committed `game/bin` web libraries (11-05 16:59) predate
  the C++ commit `21863012` (11-05 23:33); the rebuilt release library differs
  (5,219,182 bytes against 5,221,685), so the 11-05 22:05 export likely carried the
  older native code.
- **`26748489` itself does not parse:** `admin_commands.gd` declares `_keys_command`
  twice (and `command_help.gd` lists `/keys` twice), which stops `AdminCommands`,
  `Net`, `PlayerStats` and `Audio` from compiling. The working tree's uncommitted
  edit only deletes the duplicates; the same two deletions were applied to the
  export's worktree, and nothing else from the working tree.

Checked from the extracted ZIP over HTTP: the archive tests clean, its C++ library
is byte-identical to the rebuilt one, the console shows `BarSteak native code:
loaded` with no errors, Eschaton renders, and the trip Home ([H]) shows Home with
no errors. Not checked in the browser: the walk back to the standing Eschaton
(covered headless by `room_instances_verify`), a mission, multiplayer, audio and
persistence. The tab title still shows `BuildInfo.LABEL` "sc-fullrun-20261103-3".

## Earlier build — 2026-11-04

The working tree with every full run ported to C++ (`FullRunKernel`: Graveyard,
Fungus Cave, Hive, Ironclad Graveyard, Lab and the Star Cathedral, boss included),
exported with
`Godot --headless --path game --export-release "Web" ../builds/browser-share-20261104/index.html`
so the 11-03 folders stay as they were (re-exported 2026-11-05 22:05). Upload
`builds/browser-share-20261104/BrowserUpload.zip`: 220,544,759 bytes, eleven
website files, SHA-256
`fb8eb1dde6e4fae3244f9eb5ec57d722aa70de60d8ff674f79f5550f0f604d78`.
USER-REPORTED (2026-11-04) of the 16:57 export on itch.io: "the new maps
weren't in, also quick mode was automatically off". The native full runs read
their maps from `runtime/reference.zip` and `runtime/sc_reference.zip`
(`Archive::open`), and the Bundled Textures export plugin packed `runtime/`
only into Windows builds, for the Python worker, so no full run could start in
the browser, and quick mode, which only sends a full run's portal to its boss,
had nothing to act on. The plugin now packs both archives (and
`REFERENCE_LICENSE.txt`) into every other export too; the 17:06 pack has them
(+15.4 MB). USER-REPORTED (2026-11-04): uploaded to itch.io, "works".

Re-exported 2026-11-05 for a Cathedral crash (USER-REPORTED: "game runtime
stopped" while doing SC; log: `Full-map AI: SnapshotMessagePropertyMissing`).
The boss clears a message property (MOVE, animation) with a value-less
ModifyProps, which sc_reference's `world_snapshot.py` treats as a clear that
freezes the object in place; the native snapshot only had the older
reference's error. Ported under `motion_revision >= 1`
(`fullrun_snapshot.cpp`); sc_run 9,061 + sc_run_combat 109,861 still identical.
This export also carries the working tree's other changes since 11-04
(EUB telepads among them). Re-exported 22:05 with three more USER-REPORTED
Cathedral fixes: tank/flytank laser volumes now hurt (`FullRun._hurting_volume`
gives the art-less damage35 volumes ownertype 2), hits on enemies without a
soundprefix play `<vid>hit` (`WorldHost.sound_prefix`), and a freed collision
exception no longer stops the game (`player.gd` `_has_standing_clearance`).
sc_run_native_game_verify 18/18, sc_run_game_verify 22/22. Not yet uploaded.

Checked from the extracted ZIP over HTTP: the archive tests clean, the native
library in it is byte-identical to the rebuilt `game/bin` one, the page reaches
Play, the console shows `BarSteak native code: loaded` with no errors, and
Eschaton renders. Not checked in the browser: entering a full run (the runs
themselves are checked headless against the recorded worker transcripts, from
the same sources), multiplayer, audio and persistence.

## Earlier build — 2026-11-03, second

The working tree on top of `6f9fc548` -- the SC full run (`sc-fullrun-20261103-1`,
uncommitted), the Graveyard fixes (proxies and dropped items fall off a
retracted ledge; napalm, dronebombs and eloader flames as the attached
simulator has them), emotes as the original client draws them and relayed to
other players, and the HUD/chat size fix -- exported with
`Godot --headless --path game --export-release "Web" ../builds/browser-share/index.html`.
Upload `builds/browser-share/BrowserUpload.zip`: 203,767,435 bytes, eleven
website files, SHA-256
`a2aec653e92248408c9e59a4a10b3623647b48357623021ff3337fd7d34c8da9`.
Re-exported at 13:12 for the SC boss head (USER-REPORTED "invisible now"):
world objects with no `z` now draw at the client's own default, 10 for an
enemy's and 40 otherwise (`WorldObject._refresh_z`), so the head draws over
its body again; it replaces a 12:51 export of the same build without it.
No upload was performed. The build below is kept in
`builds/browser-share-20261103-hud/`.

**Network protocol 15** (14: SC full-run rooms and mission-wide announcements;
15: emotes): browser players and hosts must both run this build.

Checked from the extracted ZIP over HTTP: the archive tests clean, the native
library in it is the rebuilt `game/bin` one, the page reaches Play, the console
shows `BarSteak native code: loaded` with no errors, and Eschaton renders.
Not checked in the browser: an emote on screen (600 ms is shorter than a
screenshot round trip), a Graveyard fight, the SC full run, multiplayer, audio
and persistence.

## Earlier build — 2026-11-03

The source at `1cddb630`, plus the uncommitted HUD/chat size fix
(`UiSkin.HUD_SIZE = 0.8`), was rebuilt to `builds/browser-share/index.html`
with `Godot --headless --path game --export-release "Web"`. Upload
`builds/browser-share/BrowserUpload.zip` to replace the live itch.io build.
The ZIP is 203,745,756 bytes and contains eleven website files. It now includes
the engine's side module and the BarSteak C++ library. SHA-256:
`8e2f7780c0c0fb44dcb60f89259aa9de171819b945c1185302fdd9d5562da87c`.
No upload was performed. The live version changes only when this ZIP is
uploaded. The previous build is kept in `builds/browser-share-20261020/`.

It picks up the 37 commits since the 2026-10-20 build. The most important
change is **network protocol 13** (the 10-20 build spoke 11), so browser
players cannot join current hosts until it is uploaded. It also brings the
native C++ simulation for Graveyard, Cathedral, Hive and ETL in the browser,
the Elite Fungus Cave run, rapid/no-hit in every boss room, the Graphics
Camera and VSync settings, the native status HUD, zoom about the view's
centre, loading-screen and Locust volume fixes, and inventory quick-swaps.

Checked from the extracted ZIP over HTTP: the archive tests clean, each `.gz`
decompresses to its uncompressed twin, the page reaches Play, and the console
shows `BarSteak native code: loaded` with no errors. Eschaton renders with the
native HUD, and keyboard input moves the player. Not rerun: the multiplayer
(`verify_web_browser.mjs`), audio and persistence suites, and a fight in the
browser.

## Build — 2026-10-20

Superseded by the build above; its ZIP was 201,341,875 bytes, SHA-256
`b9e8cc8ca12e5e131a38d44251aa6951ce5a71ef13857b52e7aeb7cdd96b821c`.

**Graphics → Cycle Zoom [V]** now offers a saved checklist of 21 common zooms,
from 200 to 16000 plus Window. V traverses only the checked widths; at least one
stays checked. Defaults remain 1920, 2560 and 4480. Reset inside the checklist
restores those selections; Graphics reset restores them too. The current zoom
does not change while editing the checklist. Menus retain a usable physical
size and native font detail even at the closest and widest game views.

Native zoom/map/settings interaction checks passed **100/100**. The exact ZIP
passed **16/16** browser checks for checklist clicks, last-selection protection,
V traversal, close/wide menu input, saved selections across reload and reset,
with no script errors. Screenshot glyphs retain identical detail at Window and
16000. ZIP CRC, HTML/gzip equality and cache signatures passed **5/5**. Evidence:
`builds/verification/zoom-checklist-20261020/`.

The export also includes **Graphics → Equipment HUD** (enabled by
default). Turning it off hides the top-right equipment strip during play;
opening inventory still shows equipped items. Graphics reset restores it.
**Y** toggles chat visibility, with a rebindable **Toggle Chat** entry in
Controls → Hot Keys. Hidden chat is temporarily shown by Enter for composing;
closing input restores the hidden state. Both preferences persist in the normal
character/settings save. The Controls dialog grows vertically for longer tabs
so the added binding does not overlap the bottom buttons.

The preceding visibility export passed **14/14** real-browser checks, including actual
checkbox/keyboard input, saved values read from IndexedDB, reloads, chat input
and reset. Screenshot measurements confirm the strip is absent when disabled
and restored for inventory and reset. Native settings **30/30**, chat paste
**10/10**, and archive integrity **6/6** passed. Visibility evidence:
`builds/verification/equipment-hud-20261020/`.

The starting screen lists all commands from `scripts/command_help.gd`, shared
with in-game `/help`, and links to the supplied Windows Drive file. The commands
are available while the game downloads, scroll separately on desktop and stack
below the Play/Join panel on narrow screens. Reading commands, typing in Join
and opening the download do not dismiss the starting screen. The Drive file
still needs to be replaced with `builds/windows-host-path-fix-20261020/BarSteak.exe`
to deliver the fixed Windows host to downloaders.

The preceding starting-screen ZIP passed **18/18** isolated Chrome checks for loading, command/help
contents, scrolling, the actual download link, Join input, desktop/390px/768px
layouts, Play/audio activation, in-game `/help` and no script errors. The
resize checks wait for Godot's canvas to finish resizing. Screenshots and logs:
`builds/verification/web-start-screen-20261020/`. That export also passed its ZIP/HTML/gzip/cache-signature checks.
The pack includes the Windows host-launch and rapid Graveyard portal fixes.

The preceding same-day export passed **15/15** multiplayer/persistence checks
(startup, compressed downloads, Play/audio, saved username across reload,
dedicated-host join, presence, movement and chat) and **630/630** audio checks:
`builds/verification/web-update-20261020/`. Those broader checks were not repeated
after the starting-screen/portal changes. Protocol remains **11**. Public TLS
routing and actual itch.io deployment were not retested in this update.

## Local preview

### Chromebook delivery

Every new Web export also creates **BrowserUpload.zip** and **CHROMEBOOK.txt**.
Export to `index.html` in a fresh folder, then upload BrowserUpload.zip to an
HTML5 game host such as itch.io. Choose "play in the browser" and share its
HTTPS game-page URL. The ZIP contains only website assets, with no executable,
Python server, shell launcher or extension for the Chromebook to run.

`Play.bat` and `Play.command` are desktop preview helpers, not Chromebook
launchers. Opening the exported HTML from the Files app still cannot fetch
its WASM/PCK through `file://`; it must be served over HTTP(S). Renaming an
executable or disabling school device controls does not solve that browser
requirement. If school policy blocks the hosted site or WebAssembly, school IT
must approve access. Managed-device access has not been tested here.

Browser multiplayer uses secure WebSockets to a Windows `/hostweb` game.
The host's `/copyjoin` command can be pasted into **Join game** on the browser
opening screen, or into game chat. The Windows host runs full-map AI; guests
build the bundled map geometry and receive its enemies, projectiles and events.
Offline browser play still cannot run the Windows-only full-map Python worker.
See [browser multiplayer](WEB_MULTIPLAYER.md) for hosting, delivery and tests.

After exporting, double-click **Play.command** on Mac or **Play.bat** on
Windows in the export folder. The launcher starts a local preview and opens
the browser automatically. It requires Python 3. Close its terminal window
when you finish playing. Repeated launches reuse the same preview and origin
when it is still running, so browser saves stay available.

Godot's browser preview button is also available. For command-line use:

```bash
python3 research/tools/serve_web.py /path/to/export/index.html
```

This starts a localhost server, opens the exported page, serves WebAssembly with
its correct MIME type and allows caching with revalidation after new exports.
Press Ctrl+C to stop it. It selects an available port starting at 8000; use
`--port 8001` to choose another starting port or `--no-open` to leave the
browser closed. The server is only for local previews.

Double-clicking an HTML file opens `file://`, where browsers cannot fetch the
engine and game pack. The custom startup page explains this instead of showing
a blank canvas and points to the Play launcher. A hosted copy opens directly
in the browser; visitors do not need Python or a local server.

## Download size and caching

Web Delivery writes `.wasm.gz` and `.pck.gz` beside the normal engine and pack.
The shell downloads and decompresses these in browsers with
`DecompressionStream`, without requiring special compression headers on the
host. Keep the uncompressed files too: older browsers and hosts missing the
`.gz` files use the normal loading path.

On HTTPS and localhost, the shell stores these large downloads in CacheStorage
when browser storage permits it. An export signature computed from the engine
and pack invalidates the cache after either changes. Ordinary HTTP caching is
also allowed by the preview server. Startup still includes engine compilation
and game initialization, even when assets are cached.

Bundled Audio includes the complete original sound and music archive on Web
and desktop: 607 effects and 23 music tracks. This includes enemy impacts,
deaths, generators, interactions, Hive and SC projectile sounds; all are loaded
dynamically and must be bundled even without a static resource reference.
The earlier minimal hub build downloaded about 66.9 MiB. The current complete
browser upload is approximately 192.01 MiB, including bundled map data and zone music. These
are file sizes, not a guarantee of loading time on every computer or connection.

### Missing enemy audio correction — 2026-10-15

The former Web-only player/loot whitelist omitted 507 sounds. Desktop exports
had those files, so tests against the project or a Windows PCK missed the bug.
The whitelist is removed; every export now bundles both complete audio roots.

`research/tools/verify_audio_pack.py` generates expected hashes independently
from the source audio tree, then runs `game/tools/audio_catalogue_verify.gd`
by absolute path against the **actual exported Web PCK**. It checks raw file
presence, byte hashes, decoding through Audio and routing to the playback pool.
The probe runs outside the project directory, so project files cannot cover
up missing packaged sounds. Example:

```powershell
python research/tools/verify_audio_pack.py --godot C:/path/to/godot.exe --pack builds/browser-share/index.pck --log builds/verification/web-audio-after.log
```

Before the fix: **123/630** clips, 507 missing. After: **630/630** clips,
zero missing, changed or invalid. Targeted export checks also include lizard
hit/death, generator hit/death, SC returning/eye/pop shots, Hive residue and
interaction effects. The browser-only ZIP is still 9 files and satisfies
itch.io's 200 MB per-file and 500 MB extracted-total limits. Gzip assets
were checked byte-for-byte against the verified PCK/engine. Users must replace
the old itch.io upload with the newly generated BrowserUpload.zip; the new
pack hash automatically invalidates the shell's old asset cache.

## Startup and saves

`game/web/shell.html` is the preset's custom HTML shell. It shows loading
progress and errors, then asks for a click, tap or Enter to enable browser
audio and start the game. The first click, touch or Enter/Space dismisses the
overlay, focuses the canvas, and resumes the engine's AudioContext inside that
real user gesture (Chrome refuses to start audio from script-dispatched or
touch-emulated events, and Godot does not resume audio on touch at all, so the
shell captures the AudioContext and resumes it directly). The controls stay the
same as the desktop game, so a physical keyboard and pointer are still required
to play — Chromebooks in laptop mode work as-is.

`WebRuntime` saves changed player state during play on the web and when the
window loses focus. Desktop builds keep their existing save behavior. This
avoids relying on desktop shutdown notifications, which do not reliably happen
on browser reload or tab closure. The engine stores `user://` in IndexedDB;
allow storage for the game and keep the same site origin to retain saves.

See Godot's [Web export documentation](https://docs.godotengine.org/en/stable/tutorials/export/exporting_for_web.html)
and [custom HTML shell documentation](https://docs.godotengine.org/en/stable/tutorials/platform/web/customizing_html5_shell.html)
for the platform requirements and export placeholders.
