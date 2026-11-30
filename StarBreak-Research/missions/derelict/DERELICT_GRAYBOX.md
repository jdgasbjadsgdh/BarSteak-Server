# The Derelict: procedural room and trap design

**Current build: V6 original art and combat.** All nine areas have expanded
rooms and connected hull surfaces; the ship now contains six animated mob
types, many traps and a four-stage Custodian fight. See
[the current combat/reference notes](DERELICT_COMBAT_V6.md).
The descriptions below preserve the earlier design and implementations.

**Previous V2 playtest: Layout C, revised surfaces and hovering platforms.** The preview launcher used
the reviewed denser room shapes, joined floor sections and open control
room. No traps or damaging objects are spawned. Boss combat and the large
gantries' horizontal travel are still pending. The older trap/branch design
below is preserved as history.
The active catalog is `game/data/world/derelict_run/geometry-pieces.json`,
exported from the reviewed part ideas with `research/tools/derelict/export_geometry_playtest.py`.

The current art is in `game/assets/derelict/surfaces-v2/`. The green wall-fill
pattern is removed. Floors, walls and ceilings use a matching 32-client-pixel
(16-logical-pixel) edge, doubled from the initial v2 review. Wall faces share
the floor-panel material and retain the original tutorial sprite 252's outer
silver bevel, copied without recoloring. Eight explicit corner pieces cover
inside and outside turns in all four orientations. Solid interiors have a
flat dark fill; backgrounds remain plain.

Free-standing one-way decks have new platform bodies and two boosters. They
bob +/-3 logical pixels over 4–4.8 seconds, using the existing native `sin`
motion law for both their art and physical collider. A standing character is
carried. Tiny footing bridges and decks without booster clearance stay fixed.
Each booster emits three staggered cyan rings: they start small and bright,
expand while descending, and fade out over a 1.4-second cycle. The original
client and Godot draw these cosmetic particles independently of collision.

`python3 research/tools/derelict/build_surfaces_v2.py` packs the materials,
corner caps and 49 eligible hover decks across 17 authored pieces. It checks
opaque terrain masks and preserves the original tutorial reference pixels;
sub-pixel raster cracks are sealed before edge detection. Re-run after
changing geometry. This is a build tool only; C++ still composes and mirrors
the same piece layouts. The earlier v1 material experiment is retained.
Generation prompts and reference provenance:
`research/artifacts/derelict/materials/generation-prompts-v2.json`.

`barsteak.derelict:` draws these images in Godot and the Mac original client.
The launcher copies the images beside the compatibility module and uses the
client's own PNG loader. Original game atlases are unchanged.
Restart the preview to load updated art. Other original-client platforms
still need the new surface draw path before this texture pass is available.

Surface-pass validation: 17 terrain-mask checks, five floor-pocket regression
tests, and 101/101 playable-room checks passed, including physical bobbing,
collider alignment and carrying a standing body. A separate original Mac
client visited all nine rooms and recorded the ring cycle in
`builds/verification/native-play/20261112-144309-76989/captures/`.
The final matched-wall/corner pass was inspected in the entry, cargo and
bridge rooms in `builds/verification/native-play/20261112-144959-79184/captures/`.
`builds/derelict-graybox/matched-walls-native-v2.png` and
`builds/derelict-graybox/hover-rings-client.gif` show the actual client render.

Original content, started 2026-11-12. This is a playable room-design prototype
for the simulator and original client. Difficulty above EGY/ETL is the design
target, not an established playtest result. Robots, supply balance, mission
objectives and the Custodian fight are not implemented in this pass.

The design follows Crunchy's explanation of authored objects inside map
parts and matching transitions between parts: [Specifying Map Parts](https://www.crunchy.com/building-levels-pt-2-specifying-map-parts.html)
and [Generating Levels](https://www.crunchy.com/building-levels-pt-3-generating-levels.html).
Their [Creating Enemies](https://www.crunchy.com/building-levels-pt-1-creating-enemies.html)
post also describes coordinating separate behavior state machines, relevant
to the future multipart boss. This is original ship content, not a recovered
copy of their generator or Architect.

## Play and inspect

Double-click `Preview Derelict Graybox.command`, then choose Singleplayer.
The existing original-client launcher runs a local simulator; this preview
uses its own profile in `builds/derelict-playtest`. It starts in the ship.

In an ordinary restarted local game, `/quick off` and `/map derelict_run`
also reach it. `/map derelict_run@reactor` jumps to a named room.
The prototype is available through map commands, outside the public portal
rotation. The bridge exits to Eschaton without awarding a fake boss win.
The updated macOS debug native library is required; other platforms and
release exports require rebuilding their native library before testing it.

## Mission geography

| Role | Room | Pieces per room | Design and trap sockets |
|---|---|---:|---|
| entry | Hull Breach | 2–3 | Torn ribs, cargo airlocks and service shelves; vent, vertical beam or sentry introduces a clear tell. |
| cargo | Freight Hold | 3–5 | Crate stacks, crane gaps, loading overhangs, forklift bays; falling presses, sweep lanes, vents and destructible sentries. |
| reactor | Reactor Cooling Gallery | 3–4 | Cooling islands, a stepped core, discharge gap and service ring; vents between islands, vertical discharge, sweep above the core. |
| catwalks | Freight Overlook | 3–5 | Broken spans, two-level walks, inspection gaps, cable stairs and lift bypasses; recoverable lower troughs, raised vents, beams and sentries. |
| assembly | Security Assembly | 3–4 | Press beds, conveyor obstacles, inspection stations and welding gantries; press heads, floor sweeps, sentries and vertical discharge. Future production sockets sit on the upper lane. |
| hull | Fractured Hull | 3–4 | Hull ribs, engine mouths, defense pylons and torn gantries; exhaust vents, beams, sweeps and sentries. The recovery shelf catches missed jumps. |
| approach | Command Lockdown | 3–4 | Chicanes, floor grids, bulkheads and split scans; combine the earlier trap types with changing height and cover. |
| boss | Custodian Bridge | 3 | Two seeded console/gallery/balcony flanks surround the command cradle. Platforms reserve arm-debris approaches and the overhead core route. This is the arena blockout, without boss actors. |
| salvage | Crew Service Annex | 2–3 | Optional loop off the overlook; bunks, observation stations, service recesses and mess tables. Supply/reward positions remain a design reservation. Both ends return to the overlook. |

Main order: entry → cargo → reactor → catwalks → assembly → hull → approach
→ bridge. Rooms have reciprocal doors and explicit safe arrivals; the annex
returns to its own overlook arrival. The lower-to-upper ordering establishes
the ship's deck geography. A persistent power-change/revisit objective is
still future work; this first implementation supplies the pieces and traps.

## Piece grammar

`game/data/world/derelict_run/pieces.json` is the editable design source:
47 authored gameplay piece definitions (44 main-path pieces and three upper
branch ends), two fixed doorway caps and nine room grammars. Each piece has a family, width,
solid rectangles, one-way platforms and trap sockets, all in logical pixels.

- Standard pieces are 640 wide by 640 high; the bridge cradle is 896 wide.
- Main-path connectors meet at feet y=576, with 96px horizontal sleeves and
  160px of clear height. The generator reserves 256px arrival caps.
- Explicit part types distinguish entrances, mids, three-transition
  junctions, branch ends and exits. Doorway caps never mirror. Unique parts
  cannot repeat within a room; each main part exposes its mirror setting.
- Room seed plus role chooses piece count, a bag within the room's families
  and independent horizontal reflections. Pieces are composed, rather than
  selecting a whole room.
- Cargo, reactor, overlook, assembly, hull, command and crew rooms each have
  a 70% chance to include an upper service branch. A junction has a third,
  upward 128px transition. Only a downward transition of the same size and
  matching attachment position can fill its 384×256 upper chamber. Three
  authored branch ends vary the internal platforms and traps. The generator
  refuses an incompatible attachment. Chambers occupy reserved space, so
  they cannot collide with neighboring parts.
- Generation is independent of room-request order. The generator and live
  runtime consume the same catalog, so first-entry recipes and reactivated
  rooms agree. Host recipes use the existing full-run sharing path.
- Standard climbs are at most 64px between usable platforms. Broken
  catwalks/hull spans have a lower recovery route. No equipment-specific
  movement, air jump or narrow crouch opening is necessary to cross a piece.
- Recovery troughs have ribs that return the player to the upper route;
  their floor is not a continuous shortcut under all of the machinery.
- Each trap's warning footprint stays inside its piece's connector sleeves.
  Three circuit slots separate adjacent pieces' active periods. Longer
  rooms may activate nonadjacent traps together.

The layout is intentionally graybox geometry: gray solids, lighter one-way
platforms, cyan exit markers. Trap warning/damage colors are functional.
There are no environment textures or new sprite assets.

## Trap programs

Initial occupied-room grace is two seconds. Each circuit slot has a 1.2s
warning, 0.9s active interval and at least 1.3s recovery before the next
slot. Three slots form a 10.2s circuit. Empty rooms pause their runtime.

| Trap | Warning / action | Counterplay |
|---|---|---|
| Exhaust vent | Amber footprint, then a 52px-high damaging plume; damage 32. | Leave its marked width or use the alternate shelf. |
| Discharge beam | Amber column, then full vertical damage volume; damage 40. | Cross during cooldown or wait outside the marked column. |
| Cargo / assembly press | Amber press lane; a 48px head drops through it over 0.3s, then rests until recovery; damage 45. | Move sideways out of the lane before impact. The head has no terrain collision, avoiding embedding/pushing the native player. |
| Sweep emitter | Amber horizontal sweep range; a 64px head crosses that range during the active interval; damage 32. | Jump the low beam or change levels. |
| Tracking sentry | A visible marker freezes on a player's position for 1.2s, then fires three rounds at that position over 0.32s. | Move after lock, block its rounds or destroy the mount. Rounds deal 32, fly at 190px/s, last 2.4s and retain native shield-removal semantics. Mount: 1,600 HP, 20 armor. |

Sentries independently rotate through living targets, without preferring the
nearest player or highest damage dealer; volleys beyond 720px are suppressed.
Their destruction persists on revisits. Floor/beam/press hazards cannot be
removed by a shield. Gunfire remains blockable by the ordinary Ironclad
shield. These are starting tuning values, authored for this map.

## Implementation and checks

- `native/src/fullrun_derelict.cpp`: original C++ full-run registry entry,
  piece composition, current room snapshots, trap circuits, native velocity
  shots and damage/destruction feedback. No Python runtime or reference zip.
- `WorldObject.GrayboxArt`: Godot preview of the same `barsteak.tri` geometry
  already supported by the Mac/Windows native compatibility renderer.
- `game/tools/derelict_verify.gd`: multi-seed composition, connections,
  clear/supported arrivals, stable generation, warning-before-damage,
  target rotation, native projectile laws, paused rooms and turret retention.
- `game/tools/derelict_play_verify.tscn`: actual world/host/collider creation,
  trap runtime startup and room revisit preservation.
- `research/tools/derelict/inspect_graybox.py`: independent sampled
  ballistic/body-clearance audit in both orientations, plus piece and room
  contact sheets under `builds/derelict-graybox`. It uses a conservative
  32×42 body, 128.90625px/s run, 332.03125px/s jump and 656.1279px/s² gravity.
  This is a geometry audit, not proof of surviving every trap combination.
- `research/tools/ui-scripts/derelict-graybox.txt`: isolated original-client
  input/capture journey through all nine room types.

Commands from the project root:

```bash
BARSTEAK_RUN_PREFETCH=0 /Applications/Godot.app/Contents/MacOS/Godot \
  --headless --path game --no-persistence --script res://tools/derelict_verify.gd \
  -- --seeds=40 --dump="$PWD/builds/derelict-graybox"
BARSTEAK_RUN_PREFETCH=0 /Applications/Godot.app/Contents/MacOS/Godot \
  --headless --path game --no-persistence res://tools/derelict_play_verify.tscn
python3 research/tools/derelict/inspect_graybox.py
BARSTEAK_RUN_PREFETCH=0 BARSTEAK_START_MAP=derelict_run \
  ./Verify\ Original\ Client.command ui research/tools/ui-scripts/derelict-graybox.txt
```
