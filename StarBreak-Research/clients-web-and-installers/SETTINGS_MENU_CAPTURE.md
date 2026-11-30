# Settings and character UI capture

The original client's SBPE output is in
`~/Downloads/settings_captures/`. Each numbered capture
has a 2560 × 1600 PNG and a JSON file with renderer draw calls, fills, texture
sizes, and the client rectangle. The screenshots are the source for visible
text and tab state. The renderer calls establish sprite aliases and positions.

| Capture suffix | Screen |
| --- | --- |
| `135231_01` | HUD |
| `135237_02` | Inventory |
| `135242_03` | Character and stat bars |
| `135257_04` | Escape menu |
| `135301_05` | Controls: Gameplay 1 |
| `135306_06` | Controls: Gameplay 2 |
| `135308_07` | Controls: Hot Keys |
| `135311_08` | Controls: Emotes |
| `135317_09` | Graphics |
| `135320_10` | Sound |

**Gameplay 2 was captured.** Capture `_06` has the four Special rows: Left and
Right unbound in Primary and Secondary, Up on Z, Down on X, and all four on the
right stick in Tertiary. The user's close-up screenshot confirms this page.
`GameSettings` supplies those actions to `InputMap`; `Player` handles them as
direct Blast/Warp directions. Gameplay 1's Secondary left stick and Tertiary
controller buttons were also captured and are represented in Controls.

The deployed plugin version failed while reading the client's UI hierarchy:
each JSON contains `client_ui_error: AttributeError: module
'_settings_ui_reader' has no attribute 'UIReader'`. Its PNG, `draws`, and
`fills` were still saved; `_06` contains 1,367 draw calls and 10 fill calls.
The hierarchy failure limits structured element inspection, but does not leave
Gameplay 2's visible layout or rendered art uncaptured. The current source of
`settings_menu_capture.py` expects `UIReader`; a new capture should use matching
copies of that file and `ui_damage_capture.py` if the hierarchy is needed.

The settings UI uses the shipped `ui.m.bpb` art: `ui.dialogbg*` frames,
`ui.tab`/`ui.stab`, `ui.sliderbg`/`ui.slider`, `ui.cbcheck`, and sound icons.
Controls' dialog starts at 700 × 560 client pixels and grows for tabs with
more than twelve bindings; Graphics and Sound are 500 × 540.
`research/scripts_commented/settings_ui.gd` records the measured positions and
identifies inferred interaction details. The Character grid's sprite recipe and
cell geometry live in `research/scripts_commented/stat_bars.gd`.

Verification:

```sh
/Applications/Godot.app/Contents/MacOS/Godot --headless --path game --script res://tools/settings_verify.gd --no-persistence
/Applications/Godot.app/Contents/MacOS/Godot --headless --path game res://tools/special_bindings_probe.tscn --no-persistence
/Applications/Godot.app/Contents/MacOS/Godot --path game res://tools/ui_capture_shot.tscn --no-persistence --out=/tmp/starbreak_ui_shots
```

The last command needs a renderer and writes one shot for each captured screen.
It stages temporary gear and never loads or writes the player's save.

## Visibility controls — 2026-10-20

Graphics now has an **Equipment HUD** checkbox. It hides the top-right strip
during gameplay while keeping equipped-item selection available in inventory.
The setting is saved as `equipment_hud_visible`, defaults to true for older
saves and is restored by Graphics reset.

Controls → Hot Keys has **Toggle Chat**, default **Y**. `chat_visible` persists
with the normal settings save. Enter temporarily shows hidden chat while
composing a message; closing input restores the hidden state. Typing Y inside
chat does not change visibility.

The final web ZIP passed 14 browser interaction/persistence checks. Settings
verification passed 30 checks and chat paste verification passed 10. Evidence:
`builds/verification/equipment-hud-20261020/`.

## Configurable V zoom cycle — 2026-10-20

Graphics → **Cycle Zoom [V]** opens a three-column checklist with 21 presets:
Window, 200, 400, 600, 700, 800, 1000, 1200, 1280, 1536, 1920, 2560, 3200,
3840, 4480, 5000, 6000, 8000, 10000, 12000 and 16000. Smaller numbers show a
closer view; larger numbers show more of the map. The original default checks
are 1920, 2560 and 4480.

Click a checkbox or its label, or navigate with arrows and toggle with Space
or Enter. At least one width stays checked. V uses only selected widths, in
catalogue order, and wraps. Selection changes leave the current zoom alone.
The checklist’s reset affects only the cycle; Graphics reset also restores the
default cycle. Done/Escape returns from the checklist to Graphics.

`cycle_zoom_levels` persists with settings; missing, empty or malformed saved
choices fall back to the original cycle. Unsupported/duplicate entries are
filtered. The separate close/hold zoom keys retain their existing behavior.

Settings panels now keep their physical size across zooms and fit smaller
windows, with pointer coordinates transformed accordingly. While a menu is
open, font rasterization uses native detail; closing restores the game’s
zoom-specific font scale. This keeps the checklist readable at both extremes.
Native `map_zoom_verify` passed **100/100** checks. The final web archive passed
**16/16** browser input/persistence checks and **5/5** package integrity checks.
A screenshot comparison confirms that menu digits have the same glyph detail
at Window and 16000. Evidence: `builds/verification/zoom-checklist-20261020/`.
