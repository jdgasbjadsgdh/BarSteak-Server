# Faction-locked portals: per-player look (2026-11-17)

USER-REQUESTED 2026-11-17 (relayed by the main session): when a player uses a
faction key on a portal, players **not** in that faction still see it
**closed** (the normal closed look), tinted in the faction text colour;
players **in** that faction see it **open**, with the same tint. "tell gemini
or gpt to generate the textures".

The lock itself is older (research/docs/KEY_MASTER.md: `_faction_lock`, only
members may enter). This adds only how the portal looks to each player.

## What each player sees

| Viewer | Client reports `factionportal` (report 136 `addon-clips=`) | Older client |
| --- | --- | --- |
| In the portal's faction | `factionportal`, the zone's **open** idle, tinted | the gate's stock open clip (`hulkportal`, `ehulkportal`, ...) |
| Anyone else | `factionportal`, the zone's **shut** idle, tinted | the gate's stock shut clip (`nuhulkportal`, ...) |

Before this, everyone saw the shared open portal. Old clients now at least
see the right state, untinted.

Who is "in": `KeyMaster.may_enter` (the same rule that lets them through).

## How (server)

- `native/src/faction_portal.{h,cpp}` (`FactionPortal`): every rule. Zone of a
  gate clip, the clip state, the stock fallback, the per-client art object's
  props, the hidden shared row, object ids 6810000..6810063.
- `game/server/retail_game.gd`:
  - one call in `_objects`, after `_capture_children` (Eschaton only);
  - section "faction-locked portals' looks": `_faction_portal_looks`,
    `_faction_portal_row`.
- The room's rows are one shared stream, so the look is per client, as the
  Derelict portal and the lodge already do it:
  - While a portal is locked, its shared art row goes out with `draw false`.
    That row is the gate's own object for a rotating gate, or the Eschaton
    MissionPortal's sprite row (3000000 + id). Its press card stays.
  - Each client in Eschaton gets its own art object, one per locked portal
    (6810000 + n, the lowest free n). Its place, layer and orientation are
    copied from the shared row; it carries the clip (or the stock fallback)
    looping its idle. It is never interactable and never hit.
  - The art is sent on arrival and again (destroy, create) when the viewer's
    state or art changes. It is checked every 250 ms, and at once when the
    set of locked portals changes.
  - Once the portal shuts, the art is destroyed for everyone. A shared row
    that was hidden goes out with `draw true` again: the client keeps a
    field that is no longer sent.
  - An Eschaton portal's art is a new sprite (a new row) when it opens or
    shuts, so the art objects are keyed by portal, not by row.
  - Logged: `RETAIL_FACTION_PORTAL_LOOK <client> <portal> art=<id>
    open|shut <vid> state=<n> faction=<f>`, and `... art=<id> gone`.
- A library without `FactionPortal` falls back to the old behaviour:
  everyone sees the shared open portal.

## The art (AGENTS.md reference rule)

- **Reference: the stock gates themselves** (MEASURED, `base.m.bpb` +
  `base.m0.*.png`; `research/tools/bpb_render.py`).
  - Every Eschaton gate is `nu<zone>portal` (shut) plus `<zone>portal`
    (open). The elite gates are `nue<zone>portal` / `e<zone>portal`.
  - Shut: state 0 idle (21 frames, 1386 ms, pose flags 1) and state 1
    (11 frames, 726 ms).
  - Open: state 0 idle (21 frames, 1386 ms), state 1 (8 frames, 528 ms), and
    state 2, the opening (21 frames, 1386 ms).
  - Frame-0 bounds: x −47 .. 48.5, y −105.6 .. 26.3 logical about the feet
    (1 logical px = 2 atlas px = 512 mp). This is the same for every zone.
  - The gates share every sprite but the zone's door picture:
    - glow 178 (101×222 atlas px);
    - glass 11 (69×136, shut only);
    - beam 7;
    - crescents 37/121/44;
    - sparks 1451/1608/2330/2531/3143/3935.
  - Pictures: ice 269, forest 284, cave 324, city 286, dumb 315, jungle 263,
    hulk 288, lab 252 (60–62 × 126–129).
  - The elite gates differ only in a red glow and red flames (153/1590/2329).
- **Size and placement are the stock gates'.** `factionportal` is their
  frames, parts, timing, pose flags and blend modes byte for byte. Only the
  sprite indices change, and each sprite keeps the stock one's size, anchor
  and alpha. The server draws it where the gate's own row draws. Nothing is
  rescaled or moved, so there is no inferred size.
- **Clip layout:** 8 zones × 5 states, in the order ice, forest, cave, city,
  dumb, jungle, hulk, lab. Zone k has:
  - shut idle `5k`, shut state 1 `5k+1`;
  - open idle `5k+2`, then `5k+3` and `5k+4`.

  One clip keeps the shared sprites once: 25 sprites, 134k px, on a 512×512
  page.
- **Elite gates:** a zone's elite and normal gates share its states. Once
  tinted, the red/blue glow difference is gone. The card still says
  "Elite".
- **Faction colour: `#00ffec`** (MEASURED). The Mac client's ChatWindow
  colour table (`mvmmoclient` file offset 0x1bbf20) has one ARGB per chat
  type from CHAT_TELL 1. Type 9, CHAT_FACTION, is `0xff00ffec`. The Windows
  exe has the same table (0x255660). CHAT_AND_FACTIONS.md's "faction cyan
  #00ffec" agrees.

### Texture generation and status

- `research/artifacts/portals/faction/make_ai_sheets.py` writes the AI's
  input sheets, `ai-input-closed.png` and `ai-input-open.png` (1536², 3×,
  premultiplied on black), plus their cell layouts (`.json`).
  - The closed sheet holds every sprite the shut states draw.
  - The open sheet holds every sprite the open states draw, plus the eight
    pictures. The shut gate shows its picture under the glass, so the open
    sheet's picture serves both.
- `research/tools/client_addons/build_faction_portal_clip.py` cuts the
  recoloured sheets back out, one cell per sprite:
  - Each cell is registered within ±24 px (an AI may shift pieces),
    downsampled to the stock sprite's exact size, and un-premultiplied by
    the stock alpha, which it keeps.
  - It writes `game/assets/texture/faction_portal.m.bpb` + `.m0.0.png`, and
    `research/artifacts/portals/faction/faction_portal_build.json`, which
    records each sheet's source.
  - Sources, first found wins: `ai-output-<sheet>.png` (the image AI's
    recolour), then `code-tint-<sheet>.png`.
- **Status 2026-11-17: Gemini's recolours are in place.**
  - Made in the Gemini Mac app ("Hydrogen Thinking"), one chat ("Cyan
    Portal Sprite Sheet Recoloring"), after the user approved the app.
    Each sheet was pasted in as an image and returned as a 1024² image:
    `ai-output-closed.png`, `ai-output-open.png`.
  - Prompts, in short. Both: tint every piece cyan #00FFEC (RGB 0,255,236),
    the faction chat colour; keep highlights near white; keep every piece's
    shape, size and position and the pure black background; add, remove
    and move nothing; no text. The open sheet also asked that the door
    pictures keep all their detail, seen through a strong cyan filter.
  - Fit: Gemini kept the layout. Every cell registered within 2 sheet px,
    under one sprite pixel at 3× (`faction_portal_build.json`
    `offsets`). The cut keeps each stock sprite's exact size and alpha,
    and the frames, timing and blend modes are the stock clips' byte for
    byte. Nothing of Gemini's output changes the size, placement or frame
    counts.
  - Compared with the earlier code tint (`code-tint-*.png`, kept): Gemini's
    glow and glass are brighter and closer to the stock portals'
    brightness, and its pictures keep more contrast. Compare sheet:
    `compare-code-tint-vs-gemini.png` (stock, code tint, Gemini; shut, then
    open). Earlier preview: `preview-code-tint.png`.
  - Earlier the same day, the Gemini app's computer-use grant was declined
    once, so the code tint shipped as a stand-in until the user said
    "Yes, retry Gemini".
  - To redo the art: replace `ai-output-*.png`, then rerun
    `build_faction_portal_clip.py` and `render_preview.py`, and rebuild the
    add-ons (below).
- Preview, stock beside faction, shut and open, all zones:
  `research/artifacts/portals/faction/preview.png`
  (`render_preview.py`).

## Clients

- **Mac and Windows** (desktop overlay,
  `builds/client-addons/superior_implants/overlay.*`):
  - `build_superior_base.FOREIGN` carries the clip (`FACTION_PORTAL`), so
    `build_addon_overlay.py` adds it. The modules merge it on any base pack
    and report it in `addon-clips=`.
  - This includes the Windows late (SBPE) start: the clip is new, so it is
    loaded with the `barsteak-addons` set.
  - No new texture file names: SBPE's `hook_textureCallback` sees the same
    names as before.
  - **Overlay page:** the page was 99% full (1024 × 2048, sprites to row
    2026). `build_addon_overlay.py` now packs 2048 wide rather than 4096
    tall when it outgrows 1024 × 2048, so no side passes the stock pages'
    2048.
    - The page is now 2048 × 2048: 16 MB as a texture instead of 8 MB.
    - Every overlay check passes on it (below).
  - **A Mac and a Windows client build are needed.** Their build scripts
    rebuild and verify the overlay.
- **Web:** `build_superior_base.py` also patches the clip into the web's
  `base.d` / `base.1` (base.1 had room). `clips.txt` lists `factionportal`,
  and `inject.js` reports it unchanged. **The next deploy is enough.**
  `deploy.sh` rebuilds `client-addons/superior_implants`.
- **Old clients** (no `factionportal`): the stock shut or open clip.

## Checks (2026-11-17, scratch macOS debug library + scratch project; game/bin untouched)

- `game/tools/faction_portal_verify.tscn`: **22/22**. Covers:
  - zone and state for all 32 gate clips, and the stock fallbacks;
  - non-gates refused, and who sees it open;
  - art props from a gate row and from a portal sprite row, and the hidden
    row;
  - the clip has 40 states, each with the stock state's frame count,
    timing and flags.
- `research/tools/wire/faction_portal_wire_check.py ROOT OUT`: **PASS
  43/43**. This is the real server with 7 synthetic clients:
  - a member and a non-member, each with and without the add-on, see the
    right art at the portal's feet, and the shared row is hidden;
  - a late arrival gets the same;
  - the refusal is unchanged;
  - after the unlock, the art is gone and the portal draws again;
  - a rotating elite gate (Elite Temple, fallback `nuelabportal`) behaves
    the same;
  - no script errors.
- Regressions: `key_master_wire_check.py` PASS 42/42;
  `derelict_portal_wire_check.py --part off` PASS 40/40.
- Server boot checks: 0 script errors, on the scratch library and on the
  checkout's own `game/bin` library (no `FactionPortal`: the old
  behaviour).
- **Real Mac client, code-tint textures** (`research/tools/wire/faction_portal_real_client.py`,
  the prepared test app with isolated data, after checking that no
  StarBreak was running). Captures and crops are in
  `builds/verification/faction-portal-real-client/`.
  - `addon`: before the lock, the stock blue shut gate. Locked, outside the
    faction: the cyan shut gate (`factionportal` 30). After `/accept`, as a
    member: the cyan open gate (32). Same size and place; the card and
    highlight are unchanged.
  - `stock` (`BARSTEAK_CLIENT_ADDONS=0`): outside, the stock `nuhulkportal`;
    as a member, the stock `hulkportal`.
- **After the switch to Gemini's textures:**
  - Clip, overlay and web base rebuilt. Rerun and passed:
    `faction_portal_verify` 22/22, `faction_portal_wire_check` 43/43,
    `verify_addon_overlay`, `late_addon_test`, `verify_superior_base`.
  - The first real Mac client rerun was refused by its own guard: the
    user's StarBreak (Steam) was running.
  - **Real Mac client rerun, Gemini textures**, after StarBreak closed
    (`addon-1794944685`, crops in
    `faction_portal_real_client_gemini_crops.png`). The client loaded the
    overlay (716 sprites, 31 clips, page 2).
    - Before the lock: the stock blue shut gate.
    - Locked, outside the faction: Gemini's cyan shut gate (state 30),
      brighter than the code tint; consecutive frames differ (animated).
    - As a member after `/accept`: the cyan open gate (32).
    - Same size and place throughout.
- Add-ons:
  - `verify_addon_overlay.py`: PASS. It covers stock .d/.m, minimal v11,
    edited, short, more pages and again; 716 sprites, 23 clips added.
  - `late_addon_test.py` on the new fragment: PASS, 23 added on stock.
  - `test_windows_late_addon.py`: PASS.
  - `verify_superior_base.py`: PASS.
- Not run: a real Windows client or the real web client. Both draw the
  clip through the same paths as the Derelict portal's `derelictportal`
  (the overlay merge; the web's patched base and `clips.txt`).
