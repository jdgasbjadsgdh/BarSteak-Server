# Elite Frozen Blight floors, procedural — 2026-11-11

USER-REQUESTED (via the main session): "The efb needs to be fully procedural
btw" — every EFB floor generated each run, as live is, from our CreateWorld
recordings (materials exact), in the live style, every floor enclosed and
climbable by all four shells, no estimated textures, checked by eye against
recorded floors.

## What live does (MEASURED)

- **Every floor is its own.** The 30 recorded EFB floors (13 entry, 8
  sector_1, 4 sector_2, 3 sector_3, 2 final approach;
  `retail-floors.json.gz`) are 30 distinct layouts, each with its own server
  room seed.
- **They are built from shared parts.** Groups of 30-49 walls recur at other
  offsets on other floors and other runs (median best share between two
  floors: 28 walls). The server writes a floor part by part (runs of object
  ids), as EFC's do (`research/docs/EFB_CAPTURE_FINDINGS.md`).
- **The shapes.** Every floor climbs from a spawn at the bottom left to the
  way on at the top right:
  - towers of ~1000-1250 px bands, offset into staircases, with side pods;
  - long corridors of pods joined by tunnels (sector_1, up to 7184 x 544 px);
  - floors that mix the two.

## How ours does it

**The pieces** (`research/tools/efb_parts/pieces.py` writes
`game/data/world/efb_run/pieces.json.gz`, 112 KB). Every recorded floor is cut
at its **necks**. A neck is a row or column line where:
- the floor's interior (the client's own flood, below) on the two lines either
  side is one and the same straight open run, so the interior on each side
  meets only there;
- the spawn and the way on lie on opposite sides;
- nothing but a plain `ice.wall` rect crosses it. No enemy, ledge, slope,
  trap, door or trigger is ever cut; a wall is clipped at the line, exactly.

One cut per straight stretch gives 1-23 cuts a floor and 256 pieces. Every
interior cell falls in exactly one piece, and each piece's interior is
connected (checked for all 30 floors).

**The walk** (`native/src/fullrun_efb_pieces.{h,cpp}`; reference
`research/tools/efb_parts/assemble.py`). A floor starts at a random
recording's spawn piece and goes piece by piece. After each piece it goes on
in the same recording or, half the time, switches at the cut to a piece of
another recording of the same floor number whose entry is the same kind of
passage (axis, width, direction). That piece is placed so the two passages
meet wall for wall. The walk ends at a piece holding the way on. A floor is
kept only if:
- it joins at least two recordings;
- no piece's interior meets another's interior or walls;
- its interior's size is within the recorded floors' range for that number
  (±15 %);
- the client's interior flood from its spawn stays inside its walls;
- all four shells can climb from the spawn to the way on.

The builder makes up to 400 walks. If none passes, the floor falls back to the
old draw; none of 300 test floors needed that.

**Rules held:**
- Only the game's run builds procedural floors (`retail_floors`), so the
  worker transcripts are unchanged.
- `fb_run` keeps its recorded floors.
- Mid and boss are not generated.
- A research replay can ask for the recorded floors with the new init flag
  `recorded_floors` (`efb_behaviour_replay.gd`, `efb_retail_floors_verify.gd`
  and `efb_minicrossbeast_verify.gd` now do).

**Materials.** Every object is a recorded one, moved: vids, props and slopes
exact, walls exact or a straight clip of a recorded wall. Nothing is
estimated; the tiles come from the vids and the room's own recorded
decoration (`worldprops_` of the start recording, with a new seed).

## Checks

- **Enclosure.** `research/tools/efb_parts/floors.py` floods exactly as
  `research/tools/eff_parts/enclosure.py` (the client's `world_tiles.gd`
  flood) does: 30/30 recorded floors give identical interiors with no leak.
  Two things it had to match:
  - a slope counts as a whole wall cell;
  - CreateWorld leaves out zero props (a wall at y 0 has no `ymp`).
- **Reach.** The EFF four-shell model (`eff_parts/reach.py`), with slopes as
  their solid halves and ledges and nests as ledges, passes 30/30 recorded
  floors unchanged and fails 30/30 with their ledges taken out
  (`efb_parts/reach_check.py`).
- **`game/tools/efb_pieces_verify.tscn -- --seeds=60`: 2200/2200 checks pass.**
  - Every floor of 60 seeds x 5 floor numbers is procedural (no fallback).
  - Each joins at least two recordings, with its way on, its way back and its
    spawn.
  - Distinct floors: entry 58, sector_1 58, sector_2 53, sector_3 43,
    final approach 60 of 60.
  - The same seed builds the same floor.
  - The reference run and `recorded_floors` never get a procedural floor.
  - Three floors of each number are activated and stepped 10 s without error.
- **Independent re-check of all 300 dumped floors** (`efb_parts/check_dump.py`,
  using the research tools rather than the builder's C++ copies): 300/300 are
  enclosed by `enclosure.py`, reachable by all four shells, and made only of
  recorded objects.
- **Hostiles a floor**, procedural p10/50/90 against the recorded floors:

  | floor | procedural | recorded |
  | --- | --- | --- |
  | entry | 28/52/84 | 35-99 |
  | sector_1 | 5/35/152 | 8-149 |
  | sector_2 | 12/31/42 | 17-38 |
  | sector_3 | 34/57/80 | 50-72 |
  | final approach | 38/67/88 | 27, 81 |

- **By eye.** `game/tools/efb_floor_render.tscn` draws floors through the
  client's own tiler (WorldDecor / WorldTiles with the room's decoration) and
  composites the atlas into a PNG, headless. Procedural and recorded floors
  look alike: solid ice outside, no sky anywhere, no visible seams.
  `efb_parts/render.py` draws plans (walls, ledges, hostiles, doors).
- **Walls touching no interior.** Live floors have them too: inner layers of
  thick walls, 3-11 per recorded floor. Procedural floors have about as many,
  except the final approach (about 24 against 11). The client fills
  everything outside the interior with `ice.wall` (EFB's `externaltiles_`),
  so they do not show.

## Mid and boss (live varies them; ours is unchanged)

- **Mid.** All 5 recorded mids differ. They share one frame: a box 640 px
  tall, spawn bottom left, the way on top right on a ledge. Widths run
  928-1152 px and the 5 ledge rows differ.
- **Boss.** Both recorded bosses differ: arenas 2080 and 3104 px wide, with a
  different debris ceiling and different ledges.
- **Ours.** The game draws one of 6 mids and 3 bosses: the recorded ones and
  the reference's, each exact.
- **Why not generated here.** Their fights place their pieces by measured
  offsets (the Crossbeast from the exit door, the King Mite from the gate
  wall), and an open arena has no necks to cut at. Generating them would mean
  a new row-by-row generator; that is a follow-up.

## Normal Frozen Blight (fb_run): live is procedural too, ours is unchanged

Four of the friend's five FB floors repeat EFB parts: 24-36 walls each at
other offsets, as EFB floors do among themselves. Each FB room has its own
seed. The final approach (4672 x 1248 px) shares only 4 walls with any EFB
floor; its shape is one EFB's recordings lack.

So live FB floors come from the same procedural generator. With one FB
recording a floor, ours keeps them as recorded. Generating FB would need EFB's
pieces carrying FB's normal rosters; that is a follow-up.

## Files

- `native/src/fullrun_efb_pieces.{h,cpp}`: the builder.
- `fullrun_efb.cpp` `EfbRunPack`: the hook.
- `fullrun_kernel.cpp/.h` and `fullrun_run.h`: the `recorded_floors` flag.
- `game/data/world/efb_run/pieces.json.gz`: the pieces library.
- `research/tools/efb_parts/`: `floors.py`, `pieces.py`, `assemble.py`,
  `reach_check.py`, `check_dump.py`, `render.py`.
- `game/tools/`: `efb_pieces_verify`, `efb_floor_render` (new), and
  `efb_behaviour_replay`, `efb_retail_floors_verify`,
  `efb_minicrossbeast_verify` (now ask for `recorded_floors`).
