# A press the client offers is a press the server takes (2026-11-21)

USER-REPORTED 2026-11-21 (screenshot `builds/home-portal-top-user-20261121.png`,
relayed): "Sitting on top of the home portal, I can't enter the home. If it says
I can interact, I should be able to interact. See if this occurs elsewhere." The
player stood on the Home booth with their feet on its top edge. The client showed
"[A] Enter"; pressing did nothing.

## The client's rule (DISASSEMBLED, Mac 1.14.6)

- `MapInfo::getActivates` (0x10001bc50) takes every object whose interact
  mask matches and whose shape **touches** the player's box. That test is
  `Shape` vtable +0x18, which for a rectangle is `Rect::touches` (0x100068ed0):
  `ox <= x+w && ox+ow >= x && oy <= y+h && oy+oh >= y`, edges included.
  `Rect::overlaps` (0x100068e90, strict) is slot +0x10 and is not used here.
- Among them it keeps the highest `WorldObject::overlapPerc` (0x1000571e0): the
  overlap's width and height in whole client pixels (mPixels >> 8), times 1024,
  over the object's own. It is 0 when the boxes only touch, so a lone touching
  object is still chosen. Equal values go to the lower key.

## Ours before

The server chose with `Interactable.overlap_score`, which returned -1 (no target)
unless the boxes shared a positive area. Feet exactly on a box's top edge (or a
body flush against a side) got the client's prompt and no press. Every press
target shares that function:

- Eschaton's Home portal, standing gates and fixed portals
- the Derelict portal, the key depository, the key master
- chests, shops, bays, toaster stations and dispensers
- switches and pressed doors (world objects)

So the mismatch was everywhere one could stand on or against a target. Each
target's box was checked against the props the client is sent, and they agree.
Interactables publish `roundi(box * 512)`; world objects, gates, the Derelict
portal, the key master and dispensers use the same box for both.

## Fix

`game/scripts/interactable.gd`:

- `overlap_score` now follows the client in mPixels: -1 only when the boxes don't
  touch, otherwise `overlapPerc` (0 for an edge).
- `can_activate_for` (Godot's own prompt) uses the same test.

`retail_game.gd` is unchanged; `_resolve_press`, `_press_score` and
`_note_bay_press` all call this function.

## Check

`research/tools/wire/press_edge_wire_check.py ROOT OUT [--port P]`, Eschaton's
Home portal, feet at its horizontal centre:

| Where | After (main) | Before (old interactable.gd) |
|---|---|---|
| 1 px above the top edge | no press | no press |
| on the top edge | Home | stayed (FAIL) |
| inside the box | Home | not reached |

The server boot check after the save: 0 SCRIPT ERROR / Parse Error, READY.
