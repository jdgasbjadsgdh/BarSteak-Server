# SBPE camera, supply indicators and gain text

User request, 2026-10-14: match the owner's SBPE camera and zooms, copy its HP
pickup highlights/arrows, restore native HP/ammo expiry blinking, and add HP,
ammo and Leech gain text. Implemented in `game/`, the BarSteak Godot project.

## Sources and behavior

The installed `Desktop/sbpe-windows-1.7.0` supplies `plugins/misc.py`, `zoom.py`,
`noise.py`, `extra_info.py` and the active settings. Their source and the
relevant configuration subset are archived under `references/sbpe_visuals/`.
The subset contains no account or network configuration. Native client
behavior comes from the local decompilation of `mvmmoclient.exe`:

- `WorldObject::center`, lines 172468–172482: floor the object's top-left to
  client pixels, then add half its integer size. These are the fixed native
  WorldObject dimensions, not the pose collider. `PlayerCharacter` initializes
  them from `CharacterDescription.w/h` at 144224–144234. Its crouch update,
  `PlayerCharacter::updateFacing`, 139976–140044, changes the crouching flag,
  facing and pose without shrinking these dimensions. Thus crouching does not
  move the camera; shell changes and Spark still update its body center.
  The previous use of `Player.current_size()` incorrectly followed the
  shrinking collider. `camera_body_size()` now supplies the correct native
  dimensions. The old drop-through anti-reversal workaround is unnecessary
  and was removed; native rounding and SBPE centering remain in place.
- `WorldView::updateOffsets`, 257493–257531: clamp the target-center minus
  half the integer canvas. When either room dimension is smaller than the
  canvas, center that dimension; signed integer division truncates toward
  zero. SBPE's centered mode clears `offsetsInitialized` every frame, so its
  camera snaps rather than using the unmodified client's dead zone/easing.
  Mode 2 expands player bounds by one million client pixels on each side.
  B retains the recreation's existing toggle; Keypad 4 adds the SBPE binding.
- Graphics → **Camera** (USER-REQUESTED 2026-10-24: "use the sbpe type of
  camera, or the native client camera"), saved, SBPE by default. **Native**
  keeps `updateOffsets`' state between frames (DECOMPILED, 257493–257610):
  across, the view moves toward the clamped target-centre at 1 client px/ms,
  or |dx|/200 px/ms when 100+ px off; vertically it only re-aims once the
  target leaves the middle 30–70% of the view height, at 0.6 px/ms, faster
  to keep it inside 20–80%; a new room starts on the target. Native also
  shakes the view (bounded random offset) instead of SBPE's `[SHAKE]` notice.
  B's centring still widens the bounds in either mode. `RoomCamera._native_offsets`.
- `zoom.py`: 100 ms quadratic ease-out `t*(2-t)`; round both canvas dimensions
  with Python's ties-to-even rule. Retarget from the currently rounded canvas
  width. A retarget can re-round height by one client pixel. Window aspect
  controls height. One logical world unit remains two client pixels.
- Active V widths: 1920, 2560, 4480. Keypad 1: -1,1200,700,400,200;
  Keypad decimal: 1536; Keypad 5: 5000; Keypad 6 hold/release: 8000/6000;
  Keypad 9 hold/release: 12000/1920. Default -1 means physical window width.
  Existing saved custom widths remain valid. Old empty secondary B bindings
  acquire Keypad 4 once, unless it was assigned elsewhere; later unbindings
  remain user choices.
- The active `noise.replace_shake=yes` suppresses camera displacement and
  shows the yellow 30 px TenbyFive `[SHAKE]` indicator for timed shakes.
  The native bounded random shake remains available internally by setting
  `replace_shake=false`. The Graveyard now uses the same camera API rather
  than its former arbitrary floating-point jitter.
- `extra_info.py`: `loot-health1` and `loot-xmas`, only for a PlayerCharacter
  missing health. On-screen: additive green frame (99 px, normally fills the
  entire pickup box). Off-screen: green triangle with black outline at the
  screen boundary, oriented toward the pickup. Arrow 30x20 physical px,
  outline 2; fade below 500 client px; triangular alpha pulse every 0.3 s.
  Native canvas coordinates, clipping, frame geometry, alpha flooring and
  triangle rounding are preserved. There are no ammo arrows in this pool.
- `WorldView::drawObjectVisual`, 258142–258151: an interact/trigger pickup
  with an explicit remaining lifetime below 4000 ms is hidden when
  `(lifetime / 200) % 2 == 1`. Respect `interactdescription.noblink`. This is
  independent of SBPE's always-pulsing HP highlight. Applied to local supplies
  and the generic ported world-object renderer. Pickup lifetime is still 15 s;
  hiding art never disables collection or resets animation.
- `WorldView::handlePlayerStatBoost`, 258791–258800, and
  `PlayerBoostGraphic`, 252676–253268: text starts at the player's top-center,
  HemiHeadBold 18 client px, black 2 px outline, green positive gain, 1500 ms
  lifetime, quadratic rise of 64 client px, full opacity for 750 ms then linear
  fade. Pickup text uses the boost's nominal value, including ammo multiplier
  before capacity clamping (`PlayerCharacter::applyBoost`, 144560–144566).
  Leech text appears only for health actually restored, once per eligible
  target according to the existing combat logic. Ordinary Bandolier gives
  two ammo per crate; Double Bandolier gives three. Their stats were preserved.

Runtime files: `room_camera.gd`, `game_settings.gd`, `main.gd`,
`pickup_visuals.gd`, `pickup_indicators.gd`, `player_boost_number.gd`,
`egy_pickup.gd`, `world/world_object.gd`, `player.gd`, `egy_fight.gd`.

## Verification

`research/tools/build_sbpe_visual_reference.py` executes the archived Python
plugins with controlled native references and a fixed clock. It generates
300 independent HP rendering cases (different zooms, on/off-screen positions,
negative origins, pulse phases, close-range borders) and 21 zoom samples.
Rebuild with bundled Python; `--sbpe <folder>` refreshes the archived subset.

`res://tools/sbpe_visuals_verify.tscn --no-persistence --fixed-fps 60` checks
those outputs, real camera/shell/crouch framing, small/odd/negative bounds,
zoom bindings, saved-binding migration, shake suppression, real pickup art
blinking/removal, full-health filtering, normal and multiplied ammo gains,
Leech deduplication, and boost rise/fade/lifetime. The rendered run also writes
`game/artifacts/sbpe_camera_pickups.png`. Use `map_zoom_verify`, `camera_probe`,
`view_controls_probe`, and `settings_verify.gd` for the existing view controls.

Launch repair: the first saved-binding migration compared the string tags in
controller axis/button bindings against an integer keyboard key. Complete
legacy profiles therefore stopped during `PlayerStats._initial_load`, while
the small migration fixtures passed. The migration now checks the binding's
type before comparing key codes. `settings_verify.gd` includes a complete
legacy JSON profile with keyboard, axis and button entries, and accepts
`--settings-file=<save.json>` for a read-only reproduction of a reported save.
Normal rendered startup was checked with the affected player's existing save;
non-settings progress fields were identical after the run.

The older `duskwing_verify` still assumes the third Home bay is empty, before
Fabricator was added. The older `egy_verify` still assumes normal Graveyard
commands are refused and references the removed inventory `_prompt_at` field.
Those stale assertions are unrelated to this change; the new supply and Leech
integration checks exercise the current scene directly.
