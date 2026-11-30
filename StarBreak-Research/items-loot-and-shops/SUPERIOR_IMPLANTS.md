# Superior implants, 2026-11-11

USER-REQUESTED 2026-11-11 (relayed): "I mdae textures for superior implants.
Add them into the game. Like regular implants have twice the effect of
inferior implants, superior implants should have 3x the effect of inferior
implants".

**Done:**
- **The items:** ten Superior implants, one for each regular implant, at three
  times their Inferior's stats.
- **Godot:** they use the user's art.
- **Original-client server:** they work there.
- **Client art pack:** built (2026-11-12). It is in the Mac and Windows
  packages and served to the web client. It holds the user's art for all
  ten, including the rainbow Superior Ultrites, drawn at 85 % of the user's
  PNGs (see "85 % size").
- **Server art switch:** off. The server keeps sending the stock art until
  `BARSTEAK_SUPERIOR_IMPLANT_ART=1`, after the packages are published.

## The rule and the numbers

**USER-STATED:** a superior implant is 3× its inferior.

**MEASURED, from the live catalogue rows in `sc_reference.zip`:** every regular
implant that has a live row is exactly 2× its inferior.

| Implant | Live row | Inferior | Regular |
|---|---|---|---|
| Armites | 85 / 86 | Armor 10 | 20 |
| Salites | 76 / 77 | Max HP 20 | 40 |
| Firites | 302 / 303 | Knockback 25 | 50 |
| Ultrites | 308 / 309 | (8 stats) | each 2× |

The other inferiors also have live rows (Bellites 73, Emites 89, Velites 299),
and Delites has a regular row (80, crit 1200 = 2× the Godot inferior's 600).
Calites has neither.

| Superior | Stats (3× Inferior) | Simulator type |
|---|---|---|
| Superior Armites | Armor +30 | 10501 |
| Superior Bellites | Damage +60% | 10502 |
| Superior Calites | Max Ammo +6 | 10503 |
| Superior Delites | Crit Chance +18% | 10504 |
| Superior Emites | Jump Height +30 | 10505 |
| Superior Exites | Air Jumps +2 (INFERRED, see below) | 10506 |
| Superior Firites | Knockback Resist +75% | 10507 |
| Superior Salites | Max HP +60 | 10508 |
| Superior Velites | Movement Speed +30 | 10509 |
| Superior Ultrites | Damage +30%, Max HP +30, Crit +9%, Base Crit Damage +1.5x, Max Ammo +3, Armor +15, Jump +15, Movement +15 | 10510 |

- **Exites (INFERRED, open question):** there is no Inferior Exites. The
  inferior would be half an Exites' +1 air jump, so 3× is +1.5, and air jumps
  are whole numbers. I rounded up to +2 (`SUPERIOR_EXITES_AIR_JUMPS`). The
  user can choose +1 or +2.
- **How the numbers are made:** they are computed from the inferior
  definitions (`ItemDatabase._superior_implant_definitions`), so they stay 3×
  if an inferior changes.
- **Inferiors with no live row (Calites, Delites):** these use Godot's existing
  numbers. The live Delites (80, 1200) is 2× Godot's Inferior Delites (600).

## Art

The user's files are used as they are:
- `game/assets/implants/superior/*.png`: the sources, never changed. They are
  56 × 73, Exites 82 × 73, and the rainbow Ultrites 41 × 79.
- `game/assets/texture/superior_implants.m.bpb` and `superior_implants.m0.0.png`
  (512 × 256): the set both clients draw. It holds ten clips
  `loot-superior-<name>`, rebuilt from those sources at 85 % by
  `research/tools/client_addons/build_superior_atlas.py` (see "85 % size").

They were already wired into Godot before this work: `BpbLibrary.BUNDLED_SETS`
and `BpbContent._register_superior_implants` register `icon/superior_<name>` and
`ground/superior_<name>`. The item ids `superior_<name>` use those keys.

## Godot

- `game/scripts/item_database.gd`: `SUPERIOR_IMPLANTS` and
  `_superior_implant_definitions`. The implants sit in the implant slot, are
  usable by every shell, and have tooltips that list their stats.
- `/give superior <name>`, for example `/give superior armites`. `/give armites`
  still gives the regular Armites.
- **Drops:** the Elite Star Cathedral's boss chest, one in every chest (each
  kind 3 in 28, the Ultrites 1 in 28). USER-STATED 2026-11-16 (relayed): "elite
  sc should drop all prototype items and superior implants". See
  `MissionChests.IMPLANTS.superior` and BOSS_DROPS.md "Elite Star Cathedral".
  Nowhere else: not in another chest, the perf chest or the starting profile.
  `/give` and `/spawn` stay admin-only.
  (Until 2026-11-16 they dropped nowhere; the user had given no rule.)

## Original-client server

`game/server/retail_catalogue.gd` `_install_superior_implants` registers each
implant before any client connects:
- type `10500 + n`, using the slot 1536 implant range;
- each is based on its regular implant's live row (else its inferior's, else
  Inferior Bellites');
- named "Superior <name>", tier 5;
- `statboosts` built from the Godot item (`RetailCatalogue.implant_boosts`,
  native Stat numbers 2, 4, 8, 10, 11, 12, 18, 20, 22, 23).

The client applies an equipped item's `statboosts` itself, so the description
is where the 3× lives for the original client. The server's own character
model (`RetailCharacter`) reads the type back as the Godot Superior and sums
the same 3× stats.

Types 10501–10510 do not collide with the other simulator types:
- `RetailCatalogue.FAMILIES` 10001–10021;
- keys 10200+ (Elite Key 10217);
- Super Stats 10301–10305;
- the Santa hat 10400.

**Art on the original client:** by default the description's `lootvid` is
the stock `loot-<name>`, the regular implant's art (INFERRED stand-in, as the
Elite Key and the Needlebow). `BARSTEAK_SUPERIOR_IMPLANT_ART=1` switches it to
`loot-superior-<name>` for all ten. Turn it on only once players have the art
pack (next section). A client without the pack draws a cyan box (MEASURED,
test B).

## The client art pack (built 2026-11-12)

USER-APPROVED 2026-11-12 (relayed): "Yes, build it" for building and shipping
the client art pack.

**Superior Ultrites has the user's own art.** The rainbow
`superior_ultrites.png` is theirs. USER-STATED 2026-11-12 (relayed): "I meant I
dont have them as they arent appearing in my game, I did make them. they are
the rainbow one". An earlier relay had it using the stock Ultrites art; that
is undone everywhere: Godot, the add-on (10 clips) and the server.

### 85 % size

USER-REQUESTED 2026-11-12 (relayed): "can u make all the implants textures 15%
smaller". This is read as the ten Superior textures the user made. Stock
implant art is untouched; whether the user also meant the stock implants is
an open question.

How it is built:
- `research/tools/client_addons/build_superior_atlas.py ROOT [--scale 0.85]`
  rebuilds `superior_implants.m.bpb` and `superior_implants.m0.0.png` from the
  user's PNGs. Those PNGs are unchanged.
- Resample: nearest-neighbour, so no blur and no new colours.
- Layout: the same as before (slots, aliases, clips). Each sprite keeps its
  visual centre where the full-size one had it: half its width left of the
  anchor and 6 atlas px above it. So the icon stays centred in its cell.
- The tool is faithful: at `--scale 1.0` it reproduces the previous
  descriptor byte for byte, and every visible pixel. Only the hidden colour
  of fully transparent pixels differs.
- `build_superior_base.py` takes this set into the client add-on, so both
  clients draw the same sizes.

Sizes in Godot logical px, as an inventory cell draws them
(`BpbContent.icon_draw_size`); atlas px are twice these:

| Icon | Full size (before) | 85 % (now) | Stock regular | Stock inferior |
|---|---|---|---|---|
| Superior Armites, Bellites, Calites, Delites, Emites, Firites, Salites, Velites | 28 × 36.5 | 24 × 31 | 16.5 × 31.68 (Firites 21, Salites 16.8 wide) | 13 × 24 |
| Superior Exites | 41 × 36.5 | 35 × 31 | Exites 24.5 × 31.68 | none |
| Superior Ultrites | 20.5 × 39.5 | 17.5 × 33.5 | Ultrites 16.5 × 31.68 | 13 × 24 |

At 85 % the Superiors are about as tall as the stock regular implants (31
against 31.68), and wider because they show two or three vials.

A full-size against 85 % sheet is in `builds/client-addons/superior_implants_85_preview.png`.

### Tops cut below the HUD label

USER-REPORTED 2026-11-12 (relayed, with a screenshot of Superior Ultrites
equipped): "ultrite textures cover the implant word on the hud. Try to remove
the top part make the top part of the implants textures smoother so they dont
cover it. maybe just literally cut out the parts cover it".

How the client places the icon (MEASURED from the real client's own frames in
test A and test B, builds/verification/native-play/20261112-012833 and 20261112-012945):
- The HUD draws an implant at its clip's anchor, 1 screen px per atlas px. The
  full-size Superior Armites, 56 × 73, was drawn at exactly 56 × 73, with the
  anchor at screen (1178, 66).
- The IMPLANT letters end 32 px above the anchor.

Visible tops, in atlas px above the anchor:

| Icon | Top | Covers the letters? |
|---|---|---|
| Stock regular implants (the tallest stock) | −29 (from their `base` clips) | no |
| Stock inferiors | −27 | no |
| Superiors at 85 %, before the cut | −37 (Ultrites −39) | yes, all ten |
| Superiors after the cut | −29 | no: 3 px gap |

The cut, in `build_superior_atlas.py` (`TOP_LIMIT = -29`, `cut_top`):
- Each Superior is cut at the stock line: 8 rows, 10 for Ultrites. The
  anchor and the bottom stay, so the body sits where it was.
- Spike stubs left beside the crown are removed down to the first solid row.
- The cut row is finished like the art's own edges: the sprite's darkest crown
  colour, with one pixel bevelled off each end.
- Sizes now: 48 × 54, Exites 70 × 54, Ultrites 35 × 57 (atlas px; before the
  cut, 48 × 62, 70 × 62, 35 × 67).
- The user's PNGs are unchanged.

Renders:
- `builds/client-addons/superior_implants_tops_before_after.png`: each icon
  before and after, with the stock line.
- `builds/client-addons/superior_implants_tops_zoom.png`: the cut edges up close.
- `builds/client-addons/superior_implants_hud_mock.png`: the real client's empty
  implant cell, each icon at the measured anchor, before (top row) and after;
  the first column is the stock implant as the client drew it.

Checks after the cut:
- `verify_superior_base.py`: PASS.
- `superior_addon_parse_verify`: 26/26.
- `superior_implants_verify`: 152/152. Each icon: width at 85 %, top no
  higher than −29, the bottom where it was.
- Not run in a real client: the user's Steam StarBreak was running.

### How the client loads art (MEASURED, read-only)

- **Which packs.** The client loads the packs its own
  `data/texture/dataVersion.bpb` names. On the Mac Steam install that file has
  id `EPREccMdnFQ8-gdEwi1SwQ`, timestamp 1470335003 and 34 packs. That is the
  id the server's Hello announces, so the client downloads nothing.
- **Loot art.** Loot icons are clips in `base`: `base.d.krtr_qDcGGKK6e7e1Hjk2w.bpb`
  plus two 2048 × 2048 pages. The module's `barsteak.tex:` path draws scene
  objects only, so the clips have to be in a pack the client loads.
- **The loading calls (DISASSEMBLED, Mac 1.14.6).** `TextureLoader::TextureRequest::run`
  loads `texture/<pack>.<descid>.bpb` with `XDL_LoadTextFile` (0x1000fdd60) and
  each page `texture/<pack>.<imageid>.png` with `XDL_LoadTextureFile`
  (0x1000fd350). Both prefix `"data/"`.
- **Windows (DISASSEMBLED, from the exe's symbols).** The same two functions,
  at 0x4ea9a0 and 0x4ea320, also prefix `"data/"`. They end in
  `FileUtil::readFile` and SDL2_image's `IMG_Load`, both of which the module
  already hooks.
- **Web.** `XDL_LoadTextFile` is an XHR, and `XDL.loadTexture` is
  `new Image(); image.src = filename`. Both use `texture/<file>`, and the web
  client fetches the same `.d` base files as the desktop.
- **Checking a clip.** `TextureManager::find` (0x100092030) is a plain lookup
  that returns null when a name is missing, so it is safe to use as a check.

### What was built

`research/tools/client_addons/build_superior_base.py ROOT OUT`
(`bpb_raw.py`: byte-preserving protobuf) writes the stock `base` set plus the
user's 10 sprites (at 85 %) and 10 `loot-superior-<name>` clips, in both forms:

| Form | Descriptor | Page | New sprites | Who loads it |
|---|---|---|---|---|
| `.d` | `base.d.krtr_qDcGGKK6e7e1Hjk2w.bpb` | `base.1.j_z_6z4bG7QN93eXF12ccw.png` (page 1 of 2) | 4143–4152 | Mac, stock Windows, web |
| `.m` | `base.m.bpb` | `base.m0.3.png` (page 3 of 4) | 4143–4152 | Windows after SBPE |

How it keeps stock intact:
- **Indices.** The new sprites go after the last page's stock sprite records,
  so stock indices 0–4142 do not move. The new clips go after the 621 stock
  clips.
- **Placement.** Pixels go in the last page's free space: no stock sprite
  rectangle and no opaque pixel, with 2 px padding. Page sizes, file names and
  `dataVersion` are unchanged.
- **Content.** Each clip is the user's own state, frame and part, with only
  the sprite index moved.

`addon.txt` lists each file with its stock size, its stock FNV-1a 64 and the
add-on's size.

**Desktop (both modules).** `client-addons/superior_implants/` ships beside the
module. A listed file is served from there only when the client's own copy is
the stock file it was built from. So:
- a player with another texture pack keeps that pack;
- nothing in the game folder is written;
- `BARSTEAK_CLIENT_ADDONS=0` turns it off.

How each module does it:
- **Mac** (`native/client/retail_menu.cpp`):
  - It hooks `XDL_LoadTextFile` and `XDL_LoadTextureFile` (SHA-pinned
    prologues) and climbs from `data/texture` to the add-on's absolute path.
  - Once a world draws, it logs whether `loot-superior-armites` and
    `loot-superior-velites` are in the TextureManager.
  - The add-on table is a function-local static. The first build used a
    global `std::map`, which the module's load-time constructor used before it
    was constructed. That crashed the test client (MEASURED: SIGSEGV at 0 in
    `load_addons`). Fixed and re-tested.
- **Windows** (`native/client/windows/barsteak_client.cpp`):
  - The same check runs inside the existing `FileUtil::readFile` and
    `IMG_Load` redirects. These are now installed when add-on files exist, not
    only for `stock_textures=1`.
  - It logs the same check.

**Packages.**
- `research/tools/mac_installer/build.sh` and `native/client/windows/build.sh`
  build and check the add-on, then copy it to `app/client-addons/superior_implants/`
  (5 files, 7.4 MB).
- The update releases include it, because they copy `app/` recursively.

**Web.**
- `game/web/barsteak-web-extension/inject.js` redirects the two `.d` base files,
  both the XHR and the image `src` (anonymous CORS), to
  `/play/client-addons/superior_implants/`. It does this only in a BarSteak
  session.
- It redirects only after `addon.txt` answers there. If an add-on page fails
  to load, the client's own retry goes to the stock file. Without this, a
  missing file would leave the client retrying `base` forever.
- `RUNTIME` stays 8, so players are not asked to update their extension.
- `research/tools/oracle/deploy.sh` (not run) builds the add-on and uploads
  the two files. Its activation step installs them under
  `/srv/barsteak/play/client-addons/superior_implants/`, where Caddy already
  sends `Access-Control-Allow-Origin: *`.

**2026-11-13: the same add-on also carries `tutorial.ancient`** (the Ancient
shell's body, TOASTER_ANCIENT_SHELLS.md): `FOREIGN` in the builder, sprites
4153..4512 after the Superiors' 4143..4152, clip after theirs. The add-on is
still named `superior_implants` (the modules, inject.js and the build scripts
use that name).

### Built package files (2026-11-12; nothing published, deployed or committed)

**These packages are out of date:** they were built before the 85 % rebuild
and hold the earlier 9-clip, full-size add-on. Rebuild both packages before
publishing; their build scripts rebuild and re-check the add-on.

- **Mac:** `builds/mac-installer/BarSteak-Mac.dmg`, version 2026.11.12.0131,
  update serial 20261112063133. It includes `app/client-addons/superior_implants/`
  and the fixed module.
- **Windows:** `builds/windows-client/BarSteak-Windows-20261112.zip` and
  `builds/windows-client/package/`, version 2026.11.12.0127, update serial
  20261112062740. It includes the same add-on.
- **Update releases:** `builds/client-update/release/{mac,windows}`. Not
  published (`research/tools/client_update/publish.sh`).
- **The server inside both packages is the previous export.** The Mac build
  ran with `--skip-server`, and Windows used `builds/windows-client/server`.
  So their Singleplayer servers lack today's server changes: the Superior
  implants and the new live items. A full server export
  reads `game/bin`, which MapWork and fullrun-content were rebuilding, so it
  should be redone once they are done.

### Tests (2026-11-12)

The latest pack (10 clips, 85 %, rebuilt 2026-11-12 in the morning):
- `verify_superior_base.py`: PASS, 22/22 (10 clips, `loot-superior-ultrites`
  included).
- `superior_addon_parse_verify`: 26/26.
- `superior_implants_verify`: 152/152, including each Superior at 85 % of its
  PNG with its centre kept.
- **Not run in a real client:** your own Steam StarBreak was running
  (`pgrep -x mvmmoclient`: pid 23251), so no test client was started. Rerun
  it once StarBreak is closed:
  `BARSTEAK_SUPERIOR_IMPLANT_ART=1 BARSTEAK_OFFICIAL=0 "Verify Original Client.command" addon`,
  after copying `builds/client-addons/superior_implants/` to
  `builds/starbreak-compat/client-addons/` (already done).

The runs below are from the earlier 9-clip, full-size pack.

- **`research/tools/client_addons/verify_superior_base.py ROOT ADDON`: PASS,
  22/22.** For each form:
  - every top-level field but the last page byte-identical to stock: pages,
    aliases, all 621 clips;
  - the last page's 3146 / 1590 stock sprite records unchanged and in order;
  - all 4143 stock indices decode the same;
  - exactly 9 clips appended, with no `loot-superior-ultrites`;
  - each clip is the user's own;
  - the page is identical to stock outside the new rectangles, and the new
    rectangles were transparent before;
  - the user's pixels, sizes and offsets are exact;
  - no overlap with stock sprites;
  - the other pages are not shipped;
  - `addon.txt`'s stock sizes and hashes are right.
- **`game/tools/superior_addon_parse_verify.tscn` (the game's own BPB reader):
  26/26.** Both forms parse, stock clips read the same, there is no
  `loot-superior-ultrites`, and each of the 9 draws the user's art from
  sprites 4143–4151.
- **The real client, test A** (an isolated test copy, `Verify Original Client.command addon`,
  run 20261112-012833). The add-on was beside the test module, the server ran
  with `BARSTEAK_SUPERIOR_IMPLANT_ART=1`, and no user client was running
  (`pgrep -x mvmmoclient`).
  - **Load:** the module found the 4 files and judged the installed
    `base.d…bpb` and `base.1…png` stock, so it served the add-on's. Its check
    logged `loot-superior-armites found, loot-superior-velites found`.
  - **Server:** all 10 `/give superior <name>` drops landed, Superior Armites
    was worn in the implant slot, the client stayed connected, and the run had
    0 failures.
  - **Frames:** the client's implant cell draws the user's Superior Armites
    art. Its item card reads "Superior Armites — Slot: Implant, Armor: +30",
    the 3× stat the server described.
- **The real client, test B (MEASURED: a client without the pack while the
  server sends `loot-superior-*`).** Run 20261112-012945,
  `BARSTEAK_CLIENT_ADDONS=0`.
  - No crash: no new crash report, the client stayed connected, 0 failures.
  - Its check logged `loot-superior-armites MISSING`.
  - It draws dropped Superior loot as a cyan placeholder box, and shows an
    empty implant cell when one is worn.
  - So turning on `BARSTEAK_SUPERIOR_IMPLANT_ART=1` before every client has
    the pack is safe but looks broken for those clients.
- **The web client, locally** (the extension's test page with the new
  `inject.js`, the add-on behind a CORS file server, the real 1.14.6 webgl
  client):
  - It fetched `base.d.krtr…bpb` and `base.1.j_z…png` from
    `/play/client-addons/superior_implants/` (200 each), and the stock page 0
    from its usual path.
  - It loaded `base` with no texture or WebGL errors and showed the title.
  - Not checked: the clips inside the web client's TextureManager. Not run:
    a full web session with a bridge.
- **The modules:**
  - Mac compiles. Windows compiles, and `verify_offline.py` passes against the
    Windows exe: 24 hooks, 87 symbols.
  - The Windows module was not run in a client (no VM run).
- **Godot:** `superior_implants_verify` 142/142, including Superior Ultrites
  on the stock `loot-ultrites`.

## Any base pack: the desktop overlay (2026-11-13)

USER-REQUESTED 2026-11-13 (relayed): "can we just make it so that he can have
the new textures even if his other textures are altered?" A player on Windows
2026.11.12.1754 saw no Superior Ultrites art. The modules served the add-on's
two `base` files only when the installed ones were stock (size and FNV in
`addon.txt`). Any modded base (an SBPE texture pack, minimal textures) got
none of the add-on: no Superior clips and no Ancient body.

**Now (Mac and Windows): the art is a page of its own on top of whatever
`base` is installed.** The player's own texture changes stay.

**How the client finds a pack's art (DISASSEMBLED, Mac 1.14.6 and Windows
1.14.6).**
- TextureLoader's constructor reads `data/texture/dataVersion.bpb` through
  `FileUtil::readFile` (Mac 0x100007980; Windows 0x404970, called at
  0x47ded3).
- dataVersion is `DataVersion { 1 version, 2 time, 3 repeated
  PVidDescription { 1 name, 2 descriptor id, 3 repeated image id } }`.
- `TextureRequest::run` loads `texture/<name>.<descriptor id>.bpb` and, for
  each image id in order, `texture/<name>.<image id>.png`. Image i is the
  descriptor's page i.
- A sprite's index counts across all pages. A descriptor page holds only
  sprite records: no size, no image name.

**The pieces** (`native/client/addon_overlay.h`, shared by both modules):

| Step | Mac | Windows |
|---|---|---|
| dataVersion: `base`'s entry gains image id `barsteak-superior_implants` after its own | `FileUtil::readFile` hook; the client's own `std::string` is reassigned (libc++ on both sides) | `FileUtil::readFile` hook reads the merged copy from `%TEMP%\BarSteak-addons` (the game's string is GCC's copy-on-write one, never touched) |
| The `base` descriptor *as installed* gains the add-on page, at index = its image's index, and the add-on clips, their sprite indices moved past the pack's own | `XDL_LoadTextFile` hook: the client reads the player's file, our callback merges and hands the bytes on | the merged copy in `%TEMP%\BarSteak-addons`, written once per run |
| The image id's page is the add-on's `overlay.png` | `XDL_LoadTextureFile` path redirect | `IMG_Load` path redirect |

**Rules for a pack's own state.**
- A clip the installed pack already has is left as the pack has it; the add-on
  never overrides it.
- A pack whose descriptor has fewer pages than its images gets empty pages up
  to the add-on page.
- A pack whose descriptor has more pages than its images is left as it is,
  and the log says so.
- Nothing installed is written or replaced.
- `BARSTEAK_CLIENT_ADDONS=0` is still the off switch.

**What a modded player loses: nothing of theirs.** Their own `base` art,
including any clip they replaced, stays. They gain the Superior clips and the
Ancient body. If a mod already named a clip `loot-superior-*` or
`tutorial.ancient`, theirs is drawn.

**The files** (`research/tools/client_addons/build_addon_overlay.py`):
- `overlay.bpb` (22 986 bytes): one page of 370 sprites and 11 clips — the ten
  `loot-superior-<name>` and `tutorial.ancient`, with indices local to the page.
- `overlay.png` (1024 × 1024): those sprites. The user's pixels come from
  `superior_implants.m0.0.png`, the Ancient's from the stock `.d` tutorial
  pages. Sizes and anchors are unchanged.
- `overlay.txt`: `base overlay.bpb <size> overlay.png <size>`.
- The Mac and Windows packages ship these three files instead of the
  replacement base files.

**Web: unchanged.** A web player's `base` comes from starbreak.com and cannot
be modded. dataVersion is baked into the client JS
(`FS_createDataFile("/data/texture","dataVersion.bpb",fileData0,...)`).
inject.js still swaps in the two full stock-based files
(`build_superior_base.py`, `addon.txt`), and deploy.sh still uploads those.

**Checks.**
- `verify_addon_overlay.py ROOT ADDON_DIR` builds the modules' own merge
  (`overlay_merge_test.cpp`, the shared header) and runs it on seven packs:
  stock `.d`; SBPE `.m`; the real minimal-textures v11 mod (descriptor and
  pages modified); an edited stock pack (40 sprites and a clip removed, its
  own `loot-superior-armites` added: kept); a pack one page short (padded);
  one with too many pages (refused); and the already-merged dataVersion
  (unchanged).
- For each pack it checks:
  - the installed bytes are kept as a prefix;
  - dataVersion changes only by the one image id;
  - the add-on page lands at the image's index;
  - each added clip equals the add-on's with indices moved (C++ = Python);
  - every sprite drawn lands on the add-on page, and the add-on page's
    pixels are the source art's.
- `native/client/windows/verify_offline.py` now also confirms in
  mvmmoclient.exe the paths the Windows hooks see:
  - TextureLoader reads `data/texture/dataVersion.bpb` through readFile;
  - `XDL_LoadTextFile` reads `"data/"` + path through readFile;
  - `XDL_LoadTextureFile` loads `"data/"` + path through the IMG_Load slot;
  - `TextureRequest::run` calls both.
- Both modules compile clean (Mac clang++, Windows i686 MinGW).
- The Windows DLL has never run on a Windows PC.
- **The real Mac client on a modded base (2026-11-13).**
  - Setup: a test copy, `builds/addon-overlay-test/BarSteak Overlay Test.app`.
    Its `base` is the minimal-textures v11 trio (descriptor and both pages
    modified). Everything else links read-only into the Steam install, and
    the Steam install is unchanged.
  - Run: `Verify Original Client.command addon` with
    `BARSTEAK_SUPERIOR_IMPLANT_ART=1`, after checking that no StarBreak
    client was running.
  - Client log: dataVersion's `base` gained `barsteak-superior_implants` as
    page 2; `base.d.krtr_qDcGGKK6e7e1Hjk2w.bpb + 370 sprites on page 2, 11
    clips`; check `loot-superior-armites found, loot-superior-ultrites found,
    tutorial.ancient found`. The old rule would have refused this base
    (not stock).
  - Suite: all 13 checks pass (all ten dropped, Superior Armites worn, the
    client still connected).
  - Frames: the ground pile shows the user's rainbow Superior Ultrites, and
    the HUD implant slot shows Superior Armites below the IMPLANT label.
    Crops are in `builds/client-addons/superior_implants_modded_base_real_client.png`.
    The run is in `builds/verification/native-play/20261113-164054-21504`.
  - Not drawn in this run: the Ancient body. Its clip is in the pack (found),
    but no Ancient shell was worn.

## Tests (2026-11-12)

- **`game/tools/superior_implants_verify.tscn`: 142/142.** It covers:
  - the set and page load;
  - each Superior is 3× its Inferior on every stat, and 1.5× the regular;
  - Exites gives +2;
  - the art keys are the user's clips;
  - `/give superior <name>`, while `/give <name>` stays the regular one;
  - no drop pool;
  - the stock `loot-<name>` exists in `base`;
  - on a real StarBreakServer: the type, slot 1536, the stand-in lootvid, and
    boosts 3× the live Inferior row (Armites, Bellites, Emites, Firites,
    Salites, Velites, Ultrites);
  - the server's model wearing each one gives 3× what it gives wearing the
    Inferior (2× the regular for Exites);
  - reading back.
- **`research/tools/wire/superior_implants_wire_check.py ROOT OUT` (port
  53395): PASS, 43/43.** It covers:
  - each Superior described to the client as its type, in slot 1536, with
    boosts 3× the live Inferior row (Calites, Delites: 3× Godot's; Exites
    +2), drawn with the stock loot art;
  - `/give superior <name>` dropping each type, and `/give armites` still the
    regular 86;
  - each worn in the implant slot through a travel (the server's
    CreatePlayer);
  - no script errors.

### Other checks run after the change

**Passing:**
- `items_verify` 344/344
- `chest_verify` 31/31
- `perf_chest_verify` 49/49
- `new_items_verify` 137/137

**Counts updated for the ten new implants:**
- `chat_commands_verify`: 211 items, 29 implants. It is now 129/132; the three
  failures are the key-reward boss-callout lines, not this change.
- `implant_verify`: 29 implant definitions.

**Failures not from this change:**
- `implant_verify` stops later on a script error. The test calls
  `inventory_ui.gd` `_item_icon_box`, which no longer exists.
- `mission_drops_verify` is 153/154. "A boss chest holds only its 5-10 keys"
  fails because another session set `MissionChests.CONTENTS_ENABLED` to
  `true`. The Superior implants are in no pool.

## Open questions for the user

1. **Superior Exites:** +2 air jumps (as built) or +1?
2. **Drops:** where should Superior implants drop? Only `/give` for now.
3. **Turning on the art:** publish the client update and deploy (`inject.js`
   and the add-on files), then set `BARSTEAK_SUPERIOR_IMPLANT_ART=1`. A
   per-client choice of lootvid, using a module that reports it has the
   add-on, is not built.
