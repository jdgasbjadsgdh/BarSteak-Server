# Original-client chat capture — 2026-10-05

`research/tools/sbpe/chat_capture.py` is a standalone SBPE 1.7.0 plugin,
installed as an identical copy in the supplied `sbpe-windows-1.7.0/plugins/`.
It records native chat state, text and background textures, font glyphs,
layout, input editing and draw calls. It sends no messages or packets and
does not change game fields. Temporary font textures are created through the
client's renderer, read, and immediately destroyed.

The Godot chat was rebuilt on **2026-10-06** from the supplied
`chat_20261006_112723_812` recording and the decompile. Existing local/admin
commands and the user's click-away draft preservation remain.

## Capture results and implementation, 2026-10-06

- Archived evidence: `research/docs/references/chat_20261006_112723_812/`.
  There are 83 complete frame files, 95 printable ASCII glyphs, exact positive
  and negative HemiHeadBold16 dictionaries, and three entries across about
  22 seconds. `summary.json` was written while recording (82 frames); the last
  complete frame followed it. The gzip stream has no final trailer. Its 160
  complete records are preserved in `timeline_recovered.jsonl`; the original
  compressed stream is retained unchanged.
- `build_chat_assets.py` packs captured glyph coverage into
  `game/assets/chat/glyph_layers.png`. Native hinted advances/negative bearings
  come from the shipped TenbyFive at size14; captured widths include outlines
  and overhang and must not be used as advances. SDL_ttf combines glyph coverage
  with bitwise OR before SDL's truncating foreground/outline blend. Combining
  outlined glyph images with ordinary blending creates dark seams. The builder
  independently reconstructs all 13 observed text textures byte for byte.
- `NativeChatFont` performs that composition and caches up to 512 text/color
  textures. Every captured glyph and observed composed texture is byte-identical
  in the Godot probe. Unicode uses the shipped TTF fallback and clips/edits
  normally; uncaptured Unicode rasterization is not claimed exact.
- `ChatUI` uses the native 340×24 input at half logical scale, maximum160,
  square two-pixel white perimeter, alpha168 black fill, 250/250ms caret, and
  native horizontal clipping/offset. Closed input is detached, as recorded;
  history settles at the viewport bottom. Open input moves it up by24 native px.
- History has 4px top/bottom padding and 4px gaps, with 17px body line spacing.
  Username, white colon, and body are separate labels. Colon overlaps at
  name-width−3; body starts at name-width+colon-width. Wrapped body rows keep
  that indent and use the remaining334px label width. The cap is ten entries,
  including all wrapped rows. Ctrl+Up/Down follow the decompiled ten-entry page
  offsets; live entries expire at30s, history retains the existing200-entry cap.
- `add_client_entry` retains the native self/raw/filtered body selection and
  red enemy/green self-or-friend/yellow other sender colors. Only friend and
  player body styles were observed. Existing local announcement/error styles
  remain for unobserved types; no switch-table values or chat networking were
  invented. Escape cancels; clicking away preserves the draft; Tab retains focus.
- `EnemyHealthNumbers` now uses both exact native size16 sheets, captured digit
  widths/positions, spacing2, height21, and the plugin's truncating position
  arithmetic. Screen-size behavior, excluded HP values, armor, `/numbers`, boss
  counters and floating damage figures keep their existing behavior.
- `chat_capture_verify`: 303/303 checks, including 95 glyphs, 13 composed
  textures, both HP sheets, paging, expiry, wrapping, long draft offsets,
  filtering and focus. All83 same-frame layouts match. Replaying the native draw
  calls with their original RGBA assets onto a neutral background matches Godot
  at every pixel within2 byte levels (GPU blend rounding). Raw framebuffer
  screenshots contain world art and are not treated as isolated chat overlays.
  Local/admin suite 131/131; focus 17/17; rendered HP suite 21/21.
  The same 303 capture checks pass in the exported Windows-preset pack running
  on the stock Mac release template. The encrypted production Windows export
  succeeds at `builds/chat-capture-update/bs2.exe` (222,593,928 bytes). The actual
  Windows executable remains untested on this Mac.

This short capture did not demonstrate long wrapping, ten-entry scrolling or
30-second expiry; their behavior is taken from the functions below and checked
independently. Tell/enemy/announcement/admin/faction body styles and non-ASCII
pixels remain unobserved. This is not a claim that every unseen chat variant
has been visually verified.

## Collect a recording

1. Run StarBreak through the supplied SBPE installation and log in. The plugin
   records automatically. The console/`remote.log` reports its output folder.
   Leave the game at its usual zoom; canvas/window/viewport scaling is recorded.
2. In Home, press Enter, type a short message, move the caret left/right,
   Backspace/Delete, and cancel once with Escape. Reopen, type a long draft
   until it scrolls horizontally, and try the 160-character limit. Submit a
   normal message yourself. The recorder never submits a draft for you.
3. Collect several normal messages, including a long message that wraps.
   If available, include a friend's message, a private tell, faction chat,
   and system/zone/error/announcement messages. These are optional: the
   summary explicitly lists types that were not observed.
4. Use Ctrl+Up several times and Ctrl+Down back to the live view. With more
   than ten messages this demonstrates the native page size. Leave the view
   alone for at least 35 seconds to capture message expiry. Leave it running
   around two minutes so the native font glyph queue can finish.
5. Press **Ctrl+Shift+F11** to stop and close the recording. The same chord
   resumes into a new folder. Leaving the game also closes it. Send the whole
   newly created `sbpe-windows-1.7.0/chat_captures/chat_<date>_<time>_<pid>/`
   folder, including its subfolders. Keep it as a folder; no texture pack is
   involved.

The output includes chat usernames, messages, tell targets, and **typed
drafts**. Account IDs and clipboard contents are not collected. Keyboard and
mouse-button polling is limited to the foreground game process. Avoid private
conversations during the capture, or review the folder before sharing it.

Other capture plugins keep their settings. If another recorder owns the draw
hooks, this plugin records chat state and waits for a free frame; it counts
skipped frames in the summary. Capture in Home away from combat to avoid this.
There is no capture overlay drawn over the chat being measured.

## Files

| File | Contents |
| --- | --- |
| `manifest.json` | Version, draw-field schema, coordinate conventions, scope |
| `summary.json` | Seen/missing types, observed body styles, glyph progress, errors and limits |
| `timeline.jsonl.gz` | Every new chat entry, changed UI/input/key state, periodic heartbeat and frame references |
| `frames/000001.json` | Same-frame native UI layout, ordered chat draws, textures and crop reference |
| `frames/<hash>.png` | Chat-region framebuffer pixels, top row first; includes the world behind translucent chat |
| `textures/<hash>.png` | Exact RGBA text/glyph/background textures, including outlines and alpha |
| `health_numbers.json` | Native advanced_hp number dictionaries, configured colors/sizes, exact PNGs and digit layout |
| `fonts/<style>.json` | Native glyph PNG references, `XDL_CalculateTextWidth` and `XDL_LineSpacing` values |

Texture files are named by dimensions plus pixel-content SHA-256. A mutable
input texture that retains its handle gets a new PNG when its pixels change;
old captures cannot be overwritten by later drafts. The static `ui.chatbg`
atlas is read once per handle per session. Text textures are read each sampled
frame. Printable ASCII and Unicode seen in chat are queued for glyph capture;
the font queue is capped at 16 styles and 512 characters per style.

State is inspected after every client update. Draw/pixel frames are sampled
at 4 Hz by default, rather than recording every rendered frame. Post-draw
metadata includes the actual caret clock and ChatWindow redraw result. The
timeline also retains native message receive times. Draws are filtered by
known chat handles and geometry; overlapping world fills/borders can appear
in the crop and are not claimed to be uniquely attributable to chat.

## Source findings

Source: `~/Downloads/mvmmoclient.exe.c`, decompiled original client. Relevant
native field definitions: SBPE `cdefs/generated.h` and `cdefs/internals.h`.
All dimensions below are **client pixels**; the recreation's logical scale
is one half.

| Source function / line | Confirmed behavior |
| --- | --- |
| `ChatInput::ChatInput`, 214722 | Input 340×24; TenbyFive size 14, white, outline 2 black; maximum 160 codepoints |
| `ChatInput::draw`, 214752 | Background `0xa8000000`; square white rectangles at `(0,0,w,h)` and `(1,1,w-2,h-2)` |
| `TextInputField::draw`, 189445 | Native texture clipping/offset; focused caret 2×(height−8), y=4; 250 ms visible / 250 ms hidden |
| `TextInputField::renderText`, 189739 | Editing resets caret clock; measures prefix width and adjusts horizontal text offset |
| `TextInputField::handleKeyboardEvent`, 189911 | Enter, Escape, Tab, Backspace, Delete, left/right cursor edits |
| `ChatWindow::draw`, 214769 | Tiles `ui.chatbg`; top partial tile uses the bottom of its source rectangle; black outline in history mode |
| `ChatWindow::ChatLine`, 214866 | Username and colon are separate Labels; colon x=username-width−3, body x=colon-x+colon-width+3 |
| Same constructor | Enemy name red; self/friend name green; other names yellow; colon white. Raw/filtered body selection follows raw-chat, self and protobuf presence bits |
| Same constructor, 214959–214960 | Body colors/sizes use `_CSWTCH_303`/`_CSWTCH_304`; their values are absent from the decompiled text. Capture actual Labels instead of guessing |
| `ChatWindow::internalRedraw`, 215078 | Top/bottom padding 4; line x=2; native wrapped body height; inter-entry gap 4 |
| `ChatWindow::redraw`, 215171 | Live view uses at most ten **entries**, from those received in the last 30 seconds; history uses ten entries regardless of age |
| `ChatWindow::scroll`, 215219 | Up pages back ten entries; Down pages forward ten, then returns offset to −1 for the live view |
| `ChatLog::indexWithin`, 248686 | Uses receive time and `TimeUtil::NowMS` for the 30-second cutoff |
| `GameClient`, 193782–193810 | Creates input at the bottom of the client area |
| `GameClient::handleTextInput`, 196127 | Handles local client commands first; otherwise sends PlayerText. Recorder does not reproduce/inject the send |

Historical Godot differences, corrected by the 2026-10-06 rebuild: font size 8 logical vs
native 7; input height 13 vs 12; maximum 200 vs 160; nine rows vs ten entries;
one-row scroll vs ten-entry pages; rounded input and alpha .78 vs native
square borders and alpha 168/255; caret timing 500/500 vs 250/250; approximate
fixed row height and message colors vs native wrapped Label metrics.

## Configuration and validation

Installed configuration:

```ini
[plugin_chat_capture]
enabled = yes
record = yes
output_dir = chat_captures
capture_hz = 4
max_seconds = 600
max_frames = 2400
max_mb = 256
textures = yes
pixel_crops = yes
glyphs = yes
health_numbers = yes
```

The limits end the session or stop sampled frames explicitly in the summary;
they never silently discard the evidence and claim full coverage. F11's
Ctrl+Shift chord has no existing binding in the supplied configuration.

Offline integration test, using SBPE's real Manager and its native CFFI
definitions:

```sh
<python-with-cffi-and-Pillow> research/tools/sbpe/harness/chat_capture_test.py \
    research/tools/sbpe/chat_capture.py
```

**40/40 checks pass**: Unicode input, exact layout/style reads, message bursts,
raw/filtered text, caret/history state, exact RGBA bytes, reused texture IDs,
glyph metrics/resources, draw forwarding/order, hook conflicts and cleanup,
session/duration behavior, native HP dictionaries, and OpenGL readback with binding/framebuffer restoration
and error draining. The Windows game is not runnable on this Mac; actual
Windows capture remains to be verified from the user's recording.

## Enemy-health-number follow-up

The user clarified that the additional request concerns enemy **HP readouts**,
not floating damage numbers. Authority: the supplied `plugins/advanced_hp.py`,
`util.NumberDict`, and `[plugin_advanced_hp]` in the supplied config.

- HemiHeadBold size 16, black outline 2; pale yellow `#ffff80`, negative blue
  `#8080ff`. Zero is positive; negative numbers show their absolute value.
- Excluded HP values are `-1` and `1`; armor >0 is shown even if HP is excluded.
- HP is bottom-centered at the object's collision-box centre. Armor is
  top-centered below it.
- NumberDict switches to window coordinates for each draw. The glyph size
  remains fixed in screen pixels when the camera zoom or window stretch changes.

`game/scripts/enemy_health_numbers.gd` shares those rules across Elite
Graveyard enemies/drones/generators, SC squids/head, and Hive. The boss stage
counters and timer content remain; their number styling is shared. The
existing `/numbers` preference controls both HP and armor.

The previous glyph fallback used the previously captured native size-18 digit
sheet scaled to size 16, with its original black outline. It was closer to the
plugin than the old Godot TTF approximation, but was **not a
pixel-perfect size-16 rasterization**. This recorder additionally writes
`health_numbers.json` and the exact configured native size-16 dictionaries,
and the 2026-10-06 rebuild replaces that fallback with the actual rasterization.

`game/tools/enemy_health_numbers_verify.tscn` passes **21/21** checks with the
renderer: plugin colors, zero/negative/excluded values, native-sized glyphs,
identical pixels at 0.75×/1×/2× world scales, armor placement, and `/numbers`.
The existing chat/admin-command suite passes **131/131**, Hive **328/328**,
and EGY **304/304**. Updated Windows export: `builds/chat-hp-update/bs2.exe`
(exported successfully; Windows runtime unavailable on this Mac).

Floating damage figures were left unchanged after the clarification.
