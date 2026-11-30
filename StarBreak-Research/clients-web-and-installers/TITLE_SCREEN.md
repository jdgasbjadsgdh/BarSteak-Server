# Title screen

The game now opens on StarBreak's own title screen, the client's `MainMenu`,
instead of dropping straight into the hub. It is the way into single player
(PLAY) and multiplayer (MULTIPLAYER), and the settings' EXIT GAME comes back
to it.

Code: `game/scripts/title/`
- `title_screen.gd` (`TitleScreen`): the menu
- `title_decoration.gd` (`TitleDecoration`): the animated background
- `title_visual.gd` (`TitleVisual`): draws one `title.*` vid

It is wired into `scripts/main.gd` and `settings_ui.gd` (EXIT GAME). The
`title` set is in `BpbLibrary.BUNDLED_SETS`, so the Bundled Textures plugin
ships its atlas in every export. The music is `assets/music/title.ogg`.

## Sources

**DECOMPILED** from the native Mac client,
`MVMMOClient.app/Contents/MacOS/mvmmoclient` in the MacSteam profile. Its
symbols are intact, so `nm | c++filt` names every function, and
`objdump -d --start-address=...` reads it. The struct layouts come from SBPE's
`generated.h` (`~/Downloads/SBPE-Mac-Windows-Parity/analysis/.../src/generated.h`).

| Function | Address | What it gives |
|---|---|---|
| `MainMenu::MainMenu(int,int)` | 0x1000bfaf0 | elements, fonts, sizes, colours, strings |
| `MainMenu::positionElements()` | 0x1000c14c0 | every position (constants 0.25 and 0.3 at 0x1001bdb28/30) |
| `MainMenu::handleAddedToStage()` | 0x1000c0d10 | music `title`, black stage, controller label |
| `MainMenu::refresh()` | 0x1000c2330 | PLAY selected first; account buttons LOGIN / REGISTER / CHANGE PASSWORD / LOGOUT / IMPORT / EXPORT |
| `TextButton::TextButton` | 0x100076810 | label upper-cased in HemiHeadBold; `title.cursor` centred, shown when selected; `ui.buttonclick` |
| `DecoratedBackground::refresh()` | 0x1000a6ec0 | the background generator (below) |
| `DecorationVisualElement::draw` | 0x1000a8760 | drift and wrap |
| `PRNG::next` / `nextBetween` | 0x10000a2d0 / a310 | 32-bit xorshift |
| `UIBGDecorationDescription_Scatter(_Bounds)::SharedCtor` | 0x1001497c0 / 0x100149020 | defaults: whole-screen bounds, blendmode 1 |

**MEASURED**
- `client/data/uibgdecoration/title.bpb`, bundled as
  `game/assets/uibgdecoration/title.bpb`. It is a `UIBGDecorationFile`
  protobuf, decoded into `TitleDecoration.UNIFORMS` / `SCATTERS`.
  `tools/title_screen_verify` re-decodes the file and compares.
- **USER-PROVIDED** screenshot of the original at a 2560 x 1600 window
  (2026-11-06). It matches every position below.

**USER-STATED** (2026-11-06):
- The screen is the entry to single and multiplayer.
- Accounts come later; show "SIGNED IN AS: [Unknown]" for now.
- No EXPORT / IMPORT, no Crunchy Games logo.
- EXIT GAME in the game returns to the title.

## Layout (client px = window pixels)

The client's UI is not scaled, so the title lays itself out in window pixels.
The CanvasLayer's transform undoes the game's canvas stretch and zoom.

| Element | Where / how |
|---|---|
| stage | black |
| background | `DecoratedBackground` of the file above |
| black bar | 220 px wide, full height, opaque black, centred on x = W*0.25 |
| logo | `title.logo` at (W*0.25, H*0.3); plays Anim 70 (ANIM_CREATE, state 1) once, then its idle (state 0) loops |
| first item (PLAY) | HemiHeadBold 32, white, centred on W*0.25, y = logo.y + 160 |
| second item | HemiHeadBold 14, `0xffff9b00`, y = logo.y + 200 + first item's height |
| further items | as the second, each 40 px lower |
| cursor | `title.cursor` centred on the selected item |
| version | HemiHeadBold 16 white at (4, H-4-h), upper-cased (the client shows `1.14.6 (OpenGL)`; this shows `BuildInfo.LABEL`) |
| SERVER: [None] | at (W-4-w, H-4-h) |
| SIGNED IN AS: [Unknown] | 4 px left of SERVER |
| controller | "CONTROLLER (NOT) DETECTED", HemiHeadBold 16 on `0x3f000000`, white or `0xffb4b4b4`, at (W-6-w, server.y-4-h) |

The intro: ANIM_CREATE draws `title.blackbar` scaled to cover the screen and
fades it out while the grey logo turns to the coloured one. For the first
~2 s, everything but the logo is dark; this is the original's own fade-in.

### Background (`DecoratedBackground::refresh`)

1. **Uniforms.** Each is tiled from x0 = W/2 - tw/2, stepped back whole tiles
   past 0 (`x0 -= (x0/tw + 1) * tw`), out to W, and the same for y.
2. **Scatters.** Each gets `max(1, W*H*frequency/1e6)` tries.
   - Each try draws x = `nextBetween(W*left, W*right)` and y the same from the
     bounds.
   - A try is dropped when it falls within (spacingwidth, spacingheight) of an
     earlier placement of the same scatter.
   - Each placement then draws, in order:
     - z += `next() % 2j - j` for zjitter
     - xps the same, with xpsjitter
     - yps the same, with ypsjitter
3. **PRNG seed** words: 0x24BCCE84, 0x075BCD15, 0x159A55E5, 0x1F123BB5. The
   layout is the same every launch at a given window size.
4. **Order.** The list is `std::random_shuffle`d, then sorted by z, larger
   first (behind).
5. **Drift.** `x = startX + xps*t/1000`, wrapping once it is fully off one
   side; the same for y. Only the clouds move: `title.cloud` (additive) and
   `title.cloud2`.
6. The tree, rings, rocks and floating particles animate their own clips.

INFERRED:
- Which clip of a many-clip vid each placement uses (six `title.cloud`, six
  `title.floaty`), and the shuffle's tie order. The client uses `rand()`;
  this uses a fresh random generator.
- Where the multiplayer panel sits (centred right of the bar).
- The controller label sits in the server chooser's place when there is no
  server.

## Menus

- **Main:** PLAY (single player, the hub as before), MULTIPLAYER, OPTIONS, EXIT
  (desktop only).
- **MULTIPLAYER** is a placeholder. USER-STATED (2026-11-06): "redo our
  multiplayer function to make it more like starbreak (run a full server with
  the free oracle server thing), so remove the other stuff with tailscale, and
  make the multiplayer a placeholder for now", and "Keep all the
  infrastructure that makes multiplayer work though. Just remove those
  options".
  - It shows a "coming soon" panel on the client's AccountWindow art
    (`title.formbgtop/mid/bot`), with BACK in the menu column.
  - The chat's `/host`, `/hostweb`, `/copyjoin` and `/join` answer with
    `AdminCommands.MULTIPLAYER_PLACEHOLDER`, and `/help` no longer lists them,
    `/leave`, `/players` or `/netinfo`.
  - The itch.io page's join box is gone.
  - The Tailscale link is removed: `tailnet.gd`, the packed `bstnet` helpers,
    the key, its Go source and its tools.
  - Everything else stays and is tested: Net, the hidden server and mission
    workers, ENet, the browser WebSocket path and its Cloudflare link. The net
    tools set `AdminCommands.multiplayer_commands_enabled = true` to drive the
    commands. `dedicated_server_verify` passes 18/18 over ENet.
- **OPTIONS** opens the game's settings above the title: the Interface layer
  goes over it and its HUD children are hidden until the settings close.
- **Input:** Up/Down select, Enter/Space pick, Esc goes back. Mouse hover
  selects and a click picks, as do the gamepad D-pad, A and B.

## Logo

USER-STATED (2026-11-06): "Use this logo instead of the starbreak one". The
user's picture (`research/references/barsteak_logo_source.jpeg`) shows the
BarSteak logo over the title's starfield and bar.

`tools/barsteak_logo_build.tscn` cuts it out:
- Inside the bar's columns every pixel is kept, since the title's own bar is
  the same black underneath.
- Outside them, the starfield is flooded away.
- The cut is scaled so the picture's bar becomes the title's 220 px bar, then
  aligned on it.

It writes `game/assets/title/barsteak_logo.png` and a grey copy.
`TitleVisual.SPRITE_OVERRIDES` draws them in place of sprites 40 (the coloured
logo) and 39 (the grey logo `ANIM_CREATE` starts from). The clip's intro and
pulse are unchanged.

## Behaviour

- While the title is up the tree is paused. Audio, Net, Settings, Chat and
  Inventory already run while paused, and inventory input checks `paused`.
- The title shows only for a player's own window. It is skipped for:
  - headless, server or worker runs
  - tools that instance `main.tscn` inside their own scene
  - `-- --host`, `--hostweb`, `--join=` and `--no-title`
- Leaving restores the room's music and unpauses.
- **EXIT GAME** (settings) leaves any multiplayer game (`Net.leave()`) and
  brings the title back; EXIT on the title quits.
- **Web:** the HTML page keeps its "Click to play" overlay, which the browser
  needs to unlock audio; it leads to this title. Its join box was removed with
  the other multiplayer options.

The editor-only fake browser bar (`dev/browser_preview`, its Graphics-menu
checkbox and the canvas inset it imposed) was removed at the user's request on
the same day.

## Checks

```bash
godot --headless --path game res://tools/title_screen_verify.tscn
godot --path game res://tools/title_screen_shot.tscn
```

**verify** (headless, 36 checks):
- the decoration constants equal the file
- every vid resolves
- the title set is bundled
- the menu lays out where positionElements says
- MULTIPLAYER shows its placeholder and BACK closes it
- the host/join chat commands answer with the placeholder
- PLAY unpauses

**shot** (windowed, writes `game/artifacts/title_*.png`):
- the title is up on launch and the game paused
- the background moves between two captures
- MULTIPLAYER shows its placeholder
- OPTIONS shows the settings
- PLAY runs the game
- EXIT GAME returns to the title

Real input is disabled on the photographed title, so a keypress can't pick
PLAY.

Not verified here: a fresh browser export. The web path still runs the same
scene behind the page's overlay.
