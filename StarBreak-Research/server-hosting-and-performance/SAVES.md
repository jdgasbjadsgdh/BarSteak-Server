# Saves, save codes and the new-player kit

## Where a save lives

`PlayerStats.save_game` writes `user://barsteak_save.sav`, a compact save of
one cookie-sized line (since 2026-11-09, `COMPACT_SAVES.md`); the earlier
`user://barsteak_save.json` is read only when there is no `.sav` and is kept
as the pre-migration backup. On the desktop the folder is `%APPDATA%/Godot/app_userdata/Starbreak Movement, Blast, and Inventory Study/`
(the editor's runs and the Windows export share it). In a browser, Godot keeps
`user://` in IndexedDB (`/userfs`) and `WebRuntime` saves about a second after
any change to the character (and when the page loses focus).

Headless and `--no-persistence` runs (every verify tool) use
`barsteak_save.test.sav` / `.test.json` instead and never touch the real save.

**Browser persistence (2026-10-16).** Tested locally: the browser build writes
the save to IndexedDB within a second of a change and loads it on reload.
The character JSON is only a few KB, comfortably within normal browser
storage quotas. On itch.io the game runs in a cross-site frame. Browser
privacy policies, private/guest sessions, clearing site data and device
management can restrict or remove stored data. Storage stays in that browser
profile on that device; it is not tied to the player's itch.io account.

## Username and controls cookie

USER-STATED (2026-10-16): "implement the cookies save" for usernames and key
bindings. `WebRuntime` restores a separate cookie after the initial character
load. Cookie values take precedence for the name and controls only; other
settings and all gear/progress remain in the normal save. If no valid cookie
exists, the current character's preferences seed it. Changes write immediately;
unrelated combat and audio changes do not rewrite it. Resetting controls updates
the cookie, and an explicit character `/reset` still clears the name as before.

- `scripts/cookie_preferences.gd`: versioned JSON, gzip and base64 (`BP1-`),
  restricted to `player_name` and all three binding columns. Bounded decoding
  validates the data before it reaches settings/InputMap. Default controls,
  including the unbound inventory shortcuts, and a Unicode name fit below
  the 4 KB cookie cap.
- `web/shell.html`: one-year cookie, root path and stable BarSteak-specific name
  so replacing the upload path does not lose it. HTTPS uses
  `__Host-barsteak_preferences_v1; Secure; SameSite=None; Partitioned`, following
  [CHIPS](https://developer.mozilla.org/en-US/docs/Web/Privacy/Guides/Third-party_cookies/Partitioned_cookies).
  HTTP local previews use the unprefixed name and `SameSite=Lax`.
- Denied, missing, oversized or malformed cookies never prevent playing or
  normal character saves. Cookie storage can still be blocked or cleared.
- `tools/cookie_preferences_verify.tscn` verifies codec and actual startup,
  change and restore paths against an isolated cookie backend. The browser
  integration check is `research/tools/verify_cookie_preferences.cjs` (Node with
  Playwright), including embedded HTTPS with third-party-cookie phaseout,
  persistence, upload path changes, partition isolation and blocked storage.

## Save codes

USER-STATED (2026-10-16): "let's do the copy saves".

- `/savecode` copies the whole character as text: name, current shell and
  bays, every shell's gear and boosts, hats, EC/UC, implant slot and stash.
  Settings and key bindings are left out (they belong to the device).
  In a browser it copies with `window.barsteakCopy` (`web/shell.html`,
  `execCommand('copy')` inside the Enter key, which works inside itch.io's
  frame); if the browser refuses, the code downloads as
  `barsteak-save-code.txt`.
- `/loadcode <code>` replaces the character with the code's (outside a
  mission), keeps this device's settings, and saves.
- Format (`scripts/save_code.gd`): since 2026-11-09 a compact save
  (`BS2-`, `COMPACT_SAVES.md`) of `PlayerStats.save_data(false)`, about 650
  characters for the owner's kit (1,700 before). Earlier `BS1-` codes
  (base64(gzip(JSON))) still load.
  `PlayerStats.apply_save_data` refuses another `SAVE_VERSION` or a wrongly
  shaped save without changing anything.
- The chat box keeps the native 160-character limit for chat, but a line that
  starts with `/loadcode`, `BS2-` or `BS1-` may be up to 16,400
  (`ChatUI.input_limit`). Past 160 characters the box shows the line's start
  and its length (`ChatUI.shown_input`): the input is drawn as one texture,
  and a whole code would be wider than some Chromebooks' GPUs allow. A bare
  pasted code is not sent to chat; the game says to use `/loadcode`.

## The new-player kit

USER-STATED (2026-10-16): "Let's no longer start the player with the stock
gear. make the starting gear the gear I have in my inventory right now, in
godot. and the shell stats too, and the santa hats."

- Follow-up request, 2026-10-16: spawn with "the items and shells that I
  currently have, basically with my save instead of stock loot."
- `res://data/starting_profile.json` now holds the owner's saved character:
  active shell and shell bays, every shell's equipped/carried items with
  modifiers, boosts (MK), hats (`xmas`), implant slot, stash and EC/UC
  (`PlayerStats.STARTING_PROFILE_KEYS`). Re-baked from the owner's save for
  this browser build, with the requested starting shell: active **Wildfire**,
  bays **Ironclad / Duskwing / Fabricator / empty**. The source save is read
  without modifying it; Wildfire swaps places with the saved active shell.
- A new player (no save) and `/reset` get it (`PlayerStats._start_new_player`
  → `grant_starting_profile`). Name and device settings belong to each player.
- Follow-up request, 2026-10-16: "they don't have to use /reset" and "start on
  my wildfire". Existing browser saves automatically receive the complete
  profile on their next launch. Name and device settings are preserved.
  `starting_profile_revision = wildfire-20261016-1` is saved immediately, so the
  upgrade happens once and later progress and shell choices persist normally.
  Desktop saves are not upgraded. Save codes retain the revision; importing a
  legacy code without one keeps the current revision.
- Test runs (headless, `--no-persistence`) keep the stock kit
  (`_grant_starting_gear`), which many verify tools are written against.
- To re-copy the owner's current kit: close the game once (the desktop saves on
  close), then from `game/`:
  `godot --headless --path . -s res://tools/bake_starting_profile.gd`.
  The tool only reads the save. Every `res://data/*.json` ships in every export
  (`addons/bundled_textures`), the browser build included.

## Checks

- `tools/save_code_verify.tscn` (210 checks): stock kit in test runs, fresh
  startup as Wildfire with the complete profile, automatic existing-browser
  upgrade, preserved name/settings, persisted revision, progress/shell choice
  kept on subsequent launches, desktop save preservation, reset, the profile
  applied item by item (with modifiers), boosts and hats, a code round
  trip including the stash, damaged/cut/foreign/wrong-version codes refused
  with nothing changed, `/savecode` and `/loadcode`, the long chat line.
- `tools/chat_paste_verify.tscn`, `tools/chat_capture_verify.tscn`: the
  160-character chat limit and the save-code exception.
- `tools/persistence_verify.tscn` (54 checks): save/load unchanged.
- Run these two scenes sequentially: both exercise the common test save file.
