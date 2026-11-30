# game/: the server's data

Since 2026-11-29 this folder holds only data; the Godot project that used to be
here (GDScript, scenes, `project.godot`, `addons/`, `bin/`, Godot-only tools) was
removed from the source (USER-REQUESTED: "for barsteak source remove all the
godot shit plz"; the git history keeps it). The C++ server and bridge
(`native/standalone`) take this folder as `--path=game` (`res://` = this folder):

- `data/`: room data (`data/world/<map>/*.json.gz`), the retail and catalogue
  tables, `starting_profile.json`, AI tables.
- `runtime/`: the reference archives (`reference.zip`, `sc_reference.zip`) the
  run kernels and the Python wire tools read, and `full_map_worker.py` /
  `run_generation.py` (the reference worker the C++ kernels were ported from).
- `assets/`: art and sound the server or the client add-ons read
  (`assets/texture/dataVersion.bpb`, `texture_layouts.json`, the Derelict
  manifests and pieces, `assets/sfx/`).
- `web/barsteak-web-extension/`: the web client extension the bridge serves;
  `web/multiplayer.html` is the itch.io installer page.
- `builds/verification/`, `artifacts/`: recorded test profiles and screenshots.

`native/standalone/data/` (beside `native/`, not here) holds the tables the C++
server generated or recorded from the old GDScript.

## History: the Godot project (removed 2026-11-29)

Everything below described the Godot 4.7 game that ran from this folder. None
of it runs any more.

#### StarBreak reconstruction — the runnable project

Open `project.godot` in Godot 4.7 and run `main.tscn`. Nothing else is needed.

On Windows, the matching six right-side portals in Eschaton provide Frozen Blight,
Fire Forest, Underground Base, Strands, Graveyard and Temple of the Lost.
Rooms retain their enemies, switches and progress when revisited. EGY uses
our AI and existing Dropship arena; the other five run the source simulator's
AI through a bundled, private background worker. No separate installation
is needed. SC remains excluded. The export plugin includes the full-map
runtime automatically in Windows builds. See
[`FULL_MAP_PORT.md`](../research/docs/FULL_MAP_PORT.md) for source and test notes.

Boss shortcuts are on by default. `/quick` toggles them for those six entrances.
`/quick on` enables them and `/quick off` restores the complete missions. The setting lasts for
the current game session and the host controls it in multiplayer.

Tab inventory and stash show EQUIPPED alongside SELECTED for a usable item
with an occupied matching slot. Hold the Map binding (O by default) to see
live red enemies, gray platforms, green walls and your yellow player marker.
Moving boss platforms and ship ledges follow their current world positions.
Enemy markers also resize with their current animation hitboxes, including crouches.

The camera uses SBPE's centered view and native pixel rounding, including
small rooms when zoomed out. **V** cycles **1920 / 2560 / 4480** client-pixel
widths. **Keypad 1** cycles Window / 1200 / 700 / 400 / 200; **Keypad .** sets
1536; **Keypad 5** sets 5000. Hold **Keypad 6** for 8000 (release: 6000), or
**Keypad 9** for 12000 (release: 1920). **B / Keypad 4** toggle map bounds.
Window keeps the physical window's width; every view follows its aspect ratio.
Crouching keeps the camera still, matching the native fixed-body center used
by SBPE; changing the collision pose does not recenter the view.
Zoom changes no longer show a notice in the bottom-right corner.

The bottom-right HUD follows the installed SBPE damage plugins: self/ally zone
totals and percentages, a one-second damage sum and a peak that survives idle
time. The zone label follows native world metadata. The top-right FPS counter
uses the plugin's one-second average and half-second refresh.

When health is missing, HP drops have a steady green highlight on-screen and green arrows
at the screen edge when off-screen, using the owner's SBPE settings. HP and
ammo blink during their last four seconds. Taking supplies shows **+25 HP**
or **+1 AMMO**, multiplied by the equipped Bandolier (**+3 AMMO** with a Double
Bandolier). Leech shows **+1 HP** when it heals. These use the client's rising,
fading green boost text. See `../research/docs/SBPE_CAMERA_AND_PICKUPS.md`.

Midboss entrances, including Patriarch and Bonesaw, are on Eschaton's left
side. Each midboss uses its own zone's portal art. Zone entrances use the
simulator's authored closed portal clips, including the unused SC doorway with
its glass aligned to the frame. Elite Vanquished's boss entrance is in its
right-side zone slot. All entrances keep the EFB portal's size.
Effective armor has a minimum of zero, including equipment
penalties. See `../research/docs/ESCHATON_PORTAL_LAYOUT.md`.

Kunai cannot be thrown during a Duskwing spin. Blocked presses spend no ammo
and keep the spin animation; a new press works once the spin ends.

This folder holds only what the game reads at runtime. Everything else — the
research, the measurements, the reference captures, the probe suite, and the
fully commented source — lives beside it in `../research`.

### What is here

| | |
|---|---|
| `project.godot`, `main.tscn` | the project and its one scene |
| `scripts/` | gameplay, rendering and full-mission scripts |
| `assets/texture/` | every shipped `.bpb` set and atlas page |
| `assets/music/`, `assets/sfx/` | every shipped track and effect |
| `assets/font/`, `assets/ui/` | the two TTFs and the UI sprites |
| `export_presets.cfg` | export configuration |
| `addons/bundled_textures/` | the editor plugin that packs the atlases into every export |
| `data/world/*/fullrun/` | complete source-generated full-mission room banks |
| `runtime/` | bundled Windows interpreter, MIT reference AI and private stdio worker |

### Player aura

Press **Esc → Graphics** and uncheck **Player Aura** to hide the ring around
your shell. The choice takes effect immediately and saves between launches.
**Reset to Defaults** turns it back on.

### Chat

Press **Enter** (or your Text Chat binding) to open chat. Enter submits; Escape
cancels. Clicking away keeps your draft for next time. The native input allows
160 characters and scrolls horizontally to keep the caret visible.

**Ctrl+Up / Ctrl+Down** page through ten messages at a time. Live messages
expire after 30 seconds; history retains them. Wrapped messages count as one
entry. Chat glyphs and enemy-health digits use the original client's captured
textures. Local commands such as `/help`, `/give`, `/heal` and `/numbers` remain.

### Multiplayer

Coming soon. Multiplayer is being redone the StarBreak way, as a full server
(on a free Oracle Cloud machine). Until then the title's MULTIPLAYER item is a
placeholder and the chat's `/host`, `/hostweb`, `/copyjoin` and `/join` say
so. The built-in Tailscale link is gone.

The networking underneath still works and is kept for the server: the hidden
server and mission workers (`research/docs/DEDICATED_SERVER.md`), ENet and the
browser WebSocket path. The net tools switch the chat commands back on with
`AdminCommands.multiplayer_commands_enabled` (e.g.
`tools/dedicated_server_verify.tscn`).

How the game works with others:

- Eschaton is where players meet. A mission portal takes everyone who is in
  Eschaton with you. Someone who arrives while the party is in a mission waits
  in Eschaton until it comes back.
- Your Home is your own. Going Home, or leaving it, moves only you, and nobody
  sees anyone in a Home. Swap shells at the Home bays, as in single player.
- The host runs the missions, so the host cannot go Home while anyone else is
  in a mission, and nobody can start one while the host is at Home.
- Items are your own. Nobody else sees what you drop. Stash, inventory and
  progress are saved on each player's own machine.
- Eschaton's training dummy is there for everyone and flinches at anyone's hit.
  You only see your own damage numbers.
- Dying in a mission makes you a Spark until the party leaves the mission, or
  until everyone has fallen.

To try it on one machine, start two copies. Give the second its own save so
the two never write over each other:

```bash
godot --path . -- --host
godot --path . --no-persistence -- --join=127.0.0.1 --net-name=Tester
```

### Three things to know before editing

**The comments are not gone, they are next door.** `../research/scripts_commented`
is the same 47 files with all 396 KB of commentary intact, and that commentary is
this project's evidence: which numbers were measured, off which capture, and
which are inferred. Edit there and re-strip, or edit here and port the change
back — but do not treat the stripped copy as the source of truth for *why* a
constant has the value it has.

**The atlas folder is never imported, on purpose.** Every `.import` file in
`assets/texture` says `keep` or `skip`. Godot would otherwise import all 952 atlas
files into `.godot/imported`, which cost 609 MB and bought nothing: `BpbLibrary`
reads the `.bpb` descriptors and PNG pages raw through `res://`. Every texture
file itself is still here and untouched.

**An exported build starts with the art packed into it.** It never looks at the
player's own StarBreak install, a command-line switch, or the folder it was
launched from. Builds used to fall back to the Steam install folders, and the
Windows export, whose preset packed the pages but not the descriptors, drew
whatever StarBreak the player had installed, or nothing. The
`addons/bundled_textures` plugin now packs every set in `BpbLibrary.BUNDLED_SETS`
(descriptor and mip-0 pages, 51 MB) into every preset, so no preset needs an
include filter for them. Keep the plugin enabled. If game code starts drawing
from a new set, add it to `BUNDLED_SETS`; an editor run warns about any set
missing from that list. Before sharing a build, run
`../research/tools/export_texture_check.sh`. It exports every preset and
launches each pack with no StarBreak installed, with one installed, and from a
stray folder, and fails unless all of them draw the bundled art.

### Swapping textures

Press **Esc → Graphics → Swap Texture** and choose one or more PNG sheets.
Use Ctrl-click or Shift-click on Windows, or Command-click on Mac, to select
several. Sheet names such as `hulk.m0.1.png` and the original StarBreak names
such as `hulk.1.nfnRkZIcq50duR3y1mEubA.png` are accepted. Download/copy names
such as `hulk.m0.1 (1).png` and `hulk.m0.1 - Copy.png` work too. Keep the
original pixel dimensions and sprite positions. The game replaces all selected sheets
together and saves its own copies for the next launch. A selection containing
an unknown filename, invalid PNG or wrong dimensions leaves current textures
intact. Native exports use a system file picker; Web exports use the browser's
picker and save replacements in browser storage.

Names identify the sheet and page; the game does not guess from dimensions.
Selecting two differently named copies of the same sheet is rejected. Feedback
names the selected sheet; saved replacements use this game's mip-page names.

Original downloaded sheets use a different arrangement from the local mip
pages. The importer aligns their sprites automatically, using the paired BPB
descriptors. Keep original filenames when editing a sheet. Recognizable original
sheets renamed to `hulk.m0.*.png` are also converted; fully redesigned sheets
need their original naming format because their layout cannot be inferred.
Select one naming format per texture set in a batch; the other can be imported
separately. Old saved swaps with a recognizable original layout are repaired
when the game starts. Reset still restores every affected page.

**Reset Textures**, directly below Swap Texture, clears all replacements and
restores the bundled originals immediately. Texture changes preserve the game's
animation data and combat geometry. Re-export existing builds to include this
feature.

### The probes

They are in `../research/tools`. To run them, copy that folder in beside
`scripts/` and run e.g.

```bash
godot --headless --path . res://tools/items_verify.tscn
```

then remove it again. The full suite was run against this stripped source and
matches the commented build exactly — items 329/329, chat 89/89, Hive 266/266,
bpb 75/75, and every other suite unchanged.

### Exporting for the web

Choose the **Web** preset. The startup page displays loading progress and asks
for a click or Enter to enable audio. Web builds autosave player changes so
browser reloads retain progress.

Each export includes **Play.command** (Mac) and **Play.bat** (Windows).
Double-click the launcher to open the game automatically; Python 3 is required.
You can also use Godot's browser preview.

Web exports include compressed downloads, cache them for repeat visits and
omit editor captures. All 607 sound effects and 23 music tracks are bundled,
including enemy impacts/deaths, generators and SC. The complete browser upload
is about 192 MiB, with the original art and map data preserved.

For Chromebook play, upload **BrowserUpload.zip** to an HTML5 game host and
share its browser URL. The ZIP includes an `index.html` entry and compressed
assets; no executable, Python server or extension runs on the Chromebook.
School IT must approve access if the managed browser blocks that website.

For other hosting, export as `index.html` and upload all generated files together.
The launcher runs a local web server for you. Double-clicking the HTML itself
cannot start Godot's WebAssembly files. See
[the web export guide](../research/docs/WEB_EXPORT.md).

The current label is `fabricator-20261014-4` (network 5, 20 additional maps).
`/version` shows the label and actual running project folder; `/maps` lists the available new rooms; `/netinfo` explains the current
connection step and last failure. If a command is unknown or that label is
missing, check that this is the same clone you pulled, then restart the game.
All map data and zone art are included in the repository and bundled into
exports automatically; no separate map downloads or manual copies are needed.
