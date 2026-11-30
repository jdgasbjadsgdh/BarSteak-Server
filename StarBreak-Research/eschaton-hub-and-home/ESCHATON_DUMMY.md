# Eschaton's training dummy: no health shown

USER-REQUESTED 2026-11-21 (relayed): "make the dummy in eschaton not report its health to the player."

## MEASURED live (the six KEY captures, record object 101, `lobby.tdummy`)

- **Created** with `hitpoints 1`, `removetype 0`, no `maxhitpoints`, never invulnerable.
- **On a hit**, it plays its hit animation (ModifyProps 49, `animid 1`, 264 ms), and the server sends `HITPOINTS 1` again (ModifyProps 19). In one visit that was 424 times, to 481 animations.
- **A joiner's snapshot** can hold it below 0 (−106, −81, −48).
- So the client takes its own hits off 1, and its number runs below 0. It shows blue, with no health. That's the same pattern as the hidden bosses (`HIDDEN_HP_VIDS`).

## Ours

- **Before:** the dummy went out at 500,000,000 with max −1. Both `PublishRows.hub_rows` (native) and the GDScript fallback set it, and the client and the BarSteak HP readout showed it (the "499996579" in the user's screenshots).
- **Now** (`retail_game.gd` `_hide_dummy_hp`): while every player in Eschaton runs a module that keeps rows below 0 (report 136 `negative-rows=1`: the Mac, Windows and web modules; `_room_below_zero`, logged `RETAIL_HIDDEN_HP eschaton true`), the dummy goes out at **1 with no max**, removetype 0, as live.
- **Hits** are credited from the client's number below 0 by the dummy branch of `_credit_hit`, and the DPS readout (`TrainingDummy.take_damage`) gets them as before.
- **Mode switch:** a jump of 100,000,000 or more in a client's reported number (`DUMMY_REBASE`) is the published value changing between 1 and 500M as the room's mode changes. That client's count restarts from it, with nothing credited, so a stale view seen ~150 ms late is never read as a hit.

## Clients without the module

- If any player in Eschaton lacks the negative-rows module, the whole room keeps the old 500,000,000 (max −1), so the health shows again.
- The reason: those clients drop their rows below 0, so the hits past 1 would never be credited.
- That covers a module older than negative-rows and the web client run without the BarSteak extension. All current modules report it.

## INFERRED / left out

- Live re-sent 1 after hits, so its number snapped back up. Ours stays at 1, so the client's number keeps falling, blue, while the dummy is hit.
- A re-send landing ~150 ms late would be read as fresh hits, which is the reason the dummy's crediting keeps the running low.

## Checks (2026-11-21)

- **Boot** (eschaton): 0 SCRIPT ERROR / 0 Parse Error.
- **`research/tools/wire/hp_rise_check.py`** (new `keep=1`: keep hitting a removetype-0 object below 0, as the client does), 20 s, one client:
  - `negrows=1 keep=1`: hidden mode on; 57 hits; 12,540 dealt, 12,540 credited (100 %); the number never rose.
  - Without the module (`any=1`): the dummy at 500,000,000 / −1; 59 hits; 12,980 dealt, 12,980 credited (100 %).
- **Not run:**
  - the mode switch (a module-less player joining mid-hit);
  - a real client, so how the blue readout looks is unseen.
