# Eschaton's wings: longer at each end, a portal tower beside each tall one

**OFF since 2026-11-21.** USER-REQUESTED: "the portal rotating is quite broken. Let's switch eschaton back to it's original size, making everything the same except keeping the key master."
- `EschatonWings.enabled()` is now on only with `BARSTEAK_ESCHATON_WINGS=1`.
- Off, Eschaton is the September record as captured (x 0..2512). The key master sits on his bench where the capture has it (object 59, x 117). The lodge stands only on the wings, so it's gone too. The Derelict's portal moves to live slot 154430, top right (USER-STATED 2026-11-21: "have the derlict still be in the top right"; PORTAL_ROTATION.md).
- The gate rule that came with this change is in PORTAL_ROTATION.md ("2026-11-21").
- The rest of this document describes the wings as built, for `=1`.

## The requests

USER-REQUESTED 2026-11-13, with a screenshot of our Eschaton: "Can u make eschaton bigger also, by making it longer on each side. and add another portal tree tower thingy with portals on each side."

On the first layout's schematic, where the new towers stood out in the wings with steps: "Can we put the new trees closer to the other trees and connect them? we can re arrange some things to make space". Through the main session, that meant:
- move each new tower next to its tall neighbour;
- move the end buildings and shops out into the wings;
- bridge the towers with the live map's walkway;
- keep the stump portal, statue, key depository, perf chest and arrival spot where they are.

Labels: MEASURED (from the September Eschaton capture), INFERRED (our choice or reading), USER-REQUESTED/USER-STATED (the user's own words). Units: logical px (2 native client px, 512 mp). Repo rule: AGENTS.md, "StarBreak art reference rule".

Code:
- **Layout:** `game/server/eschaton_wings.gd` (`EschatonWings`: data plus the record edit).
- **Glue in `retail_game.gd`:** `ensure_room` (Eschaton branch) widens the record; `_setup_gates` adds the new towers' slots; `_key_master_box` moves the key master with his bench.
- **Off switch:** `BARSTEAK_ESCHATON_WINGS=0`.
- **Native:** none for the wings. The gate rule for slot 154439 uses `GateRotation.set_slot_gates` (PORTAL_ROTATION.md).

## Reference (MEASURED)

- **The record.** The original client draws Eschaton from the retail record `game/data/retail/eschaton.json.gz`, which is the September capture (`research/docs/references/eschaton_capture_20260918_133540.json`; `ESCHATON_CAPTURE.md`).
  - Its own tile layer draws every `lobby.floor`, `lobby.ledge` and `lobby.spire` object; the tower props are sprites.
  - The world bounds are the union of the drawn terrain (DECOMPILED `WorldView::recalculateWorldBounds`). Here that's a 2512 × 16 `lobby.floor` and two 0 × 0 ladder-type markers at x 0 and 2512. The camera bounds are the same union over `boundsworld` objects.
- **A tall tower:**
  - a 96-wide `lobby.spire` column (left tower: object 19, 960 tall; right: object 20, 992);
  - a 128 × 72 `lobby.spirebase`, a 96 × 96 `lobby.spiretop` and a 96 × 16 `lobby.topledge`;
  - `lobby.ledge` shelves 80–112 × 16 on both sides, overlapping the column by 16.
  - The left tall tower spans x 304–592, the right 1952–2240.
- **How live towers are joined:**
  - neighbouring spires stand 240 px apart;
  - a 272 × 16 `lobby.ledge` walkway lies 16 px onto each spire;
  - ledge 21 (480–752, y 1776) joins the left tall spire and the short one; ledge 32 (1776–2048, y 1680) joins the short one and the right tall spire.
- **The ends:**
  - left: buildings 12, 4, 5, 6 with roof ledges 15, 14, 13, 7, a plant (61), and the bench (59) with its seat (125). The bench is the key master's.
  - right: buildings 11, 9 with roof ledges 85, 10, tables (64) with seats 65–67, the roomba (52), a light (58), the old lady (95), the phone booth (63) with its ledge (224), and the hoverbot (102).
  - Their outermost pieces stand 48 px (left) and 11.7 px (right, the hoverbot) from the walls.
- **Gate slots:** the live slots (`EschatonMap.PORTALS` plus the two extra live slots) are 55 × 80 with their feet on these shelves: 14 on the left tall tower, 12 on the right.

## The layout

| | before | after |
|---|---|---|
| world x (floor, markers) | 0 .. 2512 (2512 px) | −336 .. 2848 (**3184 px**) |
| walls | x −64 and 2512 | x −400 and 2848 |
| record objects (sent) | 233 | 267 (+34) |
| end groups | as captured | moved out 336: left 11 objects, right 14 |
| rotating gate slots (`RETAIL_GATES`) | slots=25, taken=11 (154439 rotates; see below) | **slots=50**, taken=11 |

- **The bounds:** the seven bounds objects (walls 1 and 2, floor 3, ceiling 92, bottom 225, markers 93 and 94) reach out W = 336 on each side.
- **The ends move out:** each end's group moves out by W, so every piece keeps its live distance to its wall. Nothing else moves. In particular the stump portal's slot (154439), the statue, the key depository, the shops, the UC shop, the guild registry, the Home door and the arrival spot (1208.5, 1965) stay put.
- **The left new tower:**
  - a copy of the left tall tower (spire 19, base 74, top 80, top ledge 70 and its 13 shelves), shifted −336, in the room the left end left;
  - its spire is at x 64–160, the live 240 px from the tall spire (400–496);
  - its walkway is a copy of live walkway ledge 21, 272 × 16, at (144, 1872), lying 16 px on each spire.
- **The right new tower:**
  - a copy of the right tall tower (spire 20, base 50, top 84, top ledge 73 and its 11 shelves), shifted +336;
  - its spire is at x 2368–2464, 240 px from the tall spire (2032–2128);
  - its walkway is at (2112, 1744), 272 × 16, 64 px below live ledge 32 and reached from it.
  - It first stood at ledge 32's own height, 1680. Live it drew short of the right tall spire, leaving a gap of sky (USER-REPORTED 2026-11-13, in-game screenshot: "fix this gap on the right side").
  - MEASURED: no live spire is ever met by ledges from both sides on one row, and at 1680 ledge 32 and the walkway met that spire from both sides.
  - MEASURED from the capture's tile layer: the client draws a ledge over [x − 16, x + w), less the spire's columns (which get "ledge through the spire" tiles). So a box 16 px over a spire's edge draws flush, as every live shelf and walkway does; only the both-sides row was new.
  - Off that row, the walkway meets the spire as live right-side shelves do. `eschaton_wings_verify` now checks that no spire is met from both sides on one row; that check flags the old 1680 layout and passes the new one.
- **The copies are the live objects themselves:** the same vids, sizes, z and flags, with x changed. They take ids 6900000+.
- **The key master** moves with his bench: `KeyMaster.box()` (a native constant) is offset by the bench's move in `retail_game.gd` `_key_master_box`, for his press box and his reach check.
- **INFERRED:**
  - W = 336, which keeps both ends' live wall margins once their groups move out by W.
  - Each copy stands W further out than its source tower, so its spire is the live 240 from its neighbour.
  - The left walkway's height, 1872: the only height between the two facing columns that's clear of every portal box (live slots reach down to y 1808 on the tall tower, and new slots to 1648 on the copy).
  - The right walkway's height, 1744: clear of every portal box, one row below live ledge 32 (see above), and 128 below the new tower's lowest left shelf.
  - No live Eschaton is wider, so nothing measures a wing.
- **The first layout's steps are dropped:** the new towers are reached the live way, from the moved end buildings' roofs (each tower has the same relation to them as its source has to the originals) and over the walkways.

### The Derelict's shelf (USER-REQUESTED 2026-11-13)

"make the derilict's main portal area the top of the left side of hte new branch."
- The topmost left shelf of the left new tower is reserved for the Derelict's own portal and never holds a rotating gate.
- The shelf is the copy of record shelf 30: (−16, 1072) 96 × 16, wing object 6900008.
- Feet (16, 1072), which is xmp 8192, ymp 548864. That's the live gate slot's own spot on that shelf (the extra live slot (324.5, 992) shifted −336). Its slot box is (−11.5, 992, 55, 80).
- The constant is `EschatonWings.DERELICT_FEET`, and `reserved_slots()` returns the slot. The Derelict portal session places the portal from it; the session was sent the coordinates.

### Gate rotation

- The rotating slots are the live slots no fixed portal stands in, plus the new towers' slots: the source tower's live slots, shifted with the copy (`EschatonWings.gate_slots`).
- The left new tower rotates 13 (its 14 less the Derelict's) and the right 12, so the right has one fewer.
- The rotation rules are unchanged (PORTAL_ROTATION.md). Frozen Blight and Fire Forest stand only on slot 154439, never on these towers.

### What the client generates (INFERRED, not yet seen in the client)

- The background scatter comes from the decoration recipe across the world bounds (each layer spreads over `view + (world - view) × parallax/100`, `ESCHATON_CAPTURE.md`). With a wider world, the client places it afresh across the whole map.
- The backdrop is tiled and simply continues.
- Floors, shelves and walkways draw through the client's tile layer.

## Checks (2026-11-13, local)

**`game/tools/eschaton_wings_verify.gd`** (headless; `--dump=<path>` for the schematic): PASS, 23 checks, including that no spire is met by ledges from both sides on one row.
- Bounds:
  - the world reaches −336 and 2848;
  - the walls, ceiling and slab span it.
- Moved and untouched objects:
  - the 25 end-group objects moved exactly ±336 and are otherwise unchanged, keeping their live wall margins (48 / 11.7 px);
  - the other 217 record objects are untouched;
  - the bench moved with its key master box.
- Towers and walkways:
  - each new tower equals its source, shifted;
  - each walkway is live ledge 21's object, the new spire is the live 240 from its neighbour, and the walkway lies 16 px on each spire;
  - everything added is inside the floor;
  - no new ledge runs into another.
- Slots:
  - 25 new slots (13 + 12) on copied shelves;
  - the Derelict's slot is on the left new tower's topmost left shelf;
  - no two slots (live, new, reserved) overlap;
  - no walkway crosses a portal box.
- Reachability, with hops rising at most 128 and gaps at most 64 (what the live towers require):
  - the rule reaches all 34 live slots on the unchanged map;
  - on the wider map it reaches all 60 slots (live, new and the Derelict's) and every moved roof ledge and seat.

**`research/tools/wire/eschaton_wings_wire_check.py`**, against a wings-off baseline: see the hand-over note and the main session's report for the final numbers.

**Schematic:** `research/artifacts/eschaton-wings/eschaton_wings_schematic.png`, before and after, drawn from the record's object rects. It's a schematic, not the client's art. A real-client view wasn't taken, because the user's StarBreak was running.

## Not done / open

- **Real client:** not run. The first look at the layout and the regenerated scatter will be in the client.
- **Godot side:** the generated `eschaton_map.gd` and `eschaton_decor.gd`, used only by the Godot game, aren't widened. The original-client server doesn't use them for terrain.
- **`game/server/retail_play_verify.gd`** (a Godot tool) still presses `KeyMaster.box()` directly, so with the wings on it presses where the bench was.
- **Singleplayer:** the packaged client's local server runs this checkout's scripts and data, so it gets the new layout with a new client package.
