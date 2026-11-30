# Derelict: reference-calibrated art and room progression

The current combat playtest is described in `DERELICT_COMBAT_V6.md`.
`DERELICT_SECURITY_V5.md` records the room expansion; the dimensions and
validation below describe the earlier art/placement passes.

Current playable pass, 2026-11-13. The existing room geometry is retained,
with textured scenery, separated platform types, directional door frames,
shared deterioration and seeded pacing. Traps and boss combat remain pending.

### Background placement correction (revision 4)

User feedback: the background artifacts were badly placed. The first pass
repeated role-wide coordinates and filled old graybox machine rectangles;
those choices made standing machinery float and clipped props against terrain.
That placement scheme has been removed.

`research/tools/derelict/scene_layout.py` now gives each piece a small workcell
or related group. Crates, pipe units, cabinets, bunks and console banks rest on
actual structural top edges; hoists and the engine nozzle hang from real beam
undersides. Wall fixtures use clear rear-wall space. Their aspect ratios are
preserved, with one smaller standard size available for a narrow mount.
Equipment is omitted when the piece has no suitable support and clearance.
The large rectangular backing plates and floating console rows are gone.
Windows fit a clear opening in the particular piece rather than a shared box.
Narrow hangers/legs connect fixed shelves whose old supports assumed a graybox
machine was present. Platform positions, motion and collision are unchanged.

The placement references are the retained EFF edge-bound scenery and the
original-client ETL exploration capture (`ref-etl-exploration.bmp`, run
`20261113-140621-81588`), together with the original decoration rules:
`lab.box`, `lab.table`, `lab.pipe`, and `lab.hose` use edge placement; rear
`lab.backpanel`/`backpanel2` belong to a separate scatter layer. This informs
the ship's anchoring and depth distinction, not a claim to retail's private
placement algorithm. Small props use the existing measured box/panel size
classes; the corrected compositions adapt those classes to this geometry.

`game/assets/derelict/scene-v3/placements-v4.json` records all 50 placed props,
their anchors, and four omitted candidates across the 30 cached scenes.
A build-time audit verified structural contact for every standing/hanging prop,
no prop cut through terrain, and clear hover-body/bob/ring envelopes.
The original-client review completed as `20261113-144427-8006`, capturing the
entrance, cargo, assembly and crew annex without script errors. The assembly
has floor-mounted workstations in the normal camera view as well as its upper
robot racks. `builds/derelict-graybox/placement-client-review-v4.png` is the
four-view review; `full-map-textured-v4.png` is the updated seed-0 overview.

## Real StarBreak references

Before the final scale/placement decisions, the native client was used to
inspect EFF entrance, exploration and approach rooms, EUB, and ETL. The
existing native generators also produced 45 room recipes across three seeds
(23, 91, 217), saved under
`research/artifacts/derelict/reference-study/`. `summary.json` keeps the concise
generation information; `art-scale-samples.json` records original BPB sprite
dimensions and `decoration-reference.json` retains the real decoration rules.
`builds/derelict-graybox/starbreak-client-reference-study.png` is the captured
client comparison board.

These are simulator generations using original client art and retained retail
room data. They do not recover the original servers' private generation code.
The generation metadata distinguishes recorded rooms, inferred combinations,
and protected encounter layouts; the study preserves those distinctions.

One logical pixel is two native client pixels or 512 mp.

| Decision | Measured reference | Applied to the ship |
| --- | --- | --- |
| Door scale | EUB `dumb.nextDoor` / `prevDoor`: 60×100 logical object bounds. Original Hulk doorway sprites: 189×198–200 native pixels. | 60×100 logical doors, 120×200 native art; threshold at y=576. |
| Door silhouette and mounting | Original Hulk illuminated trapezoid frames and tutorial recessed entrances, extracted from their actual BPBs. | Angled jambs, a continuous mounting spine, mirrored left/right frames embedded at the outer walls. |
| Foreground edge width | Tutorial wall sprite 252 is 16 native pixels wide. | The user's requested doubled width is 32 native / 16 logical pixels, consistently across floors, walls and ceilings. |
| Rear-wall repeat | ETL `lab.lowtile2`: 600×400 native uniform tiles. | 300×200 logical rear panel repeats, behind the brighter collision edges. |
| Industrial scenery scale | `lab.box`: 40×51.5 to 48.5×80 logical; `lab.pipe3`: 64×102; `lab.pipe`: 75×319; `lab.panel1` / `wall1`: large 104–361-wide, 215–328.5-high pieces. | Small fixtures and standing workcells use corresponding size classes, fitted to real support spans with preserved sprite proportions. Old graybox machine footprints are no longer art placement bounds. |
| Scenery attachment and spacing | ETL edge rules put hoses/pipes on surfaces and space major wall elements around 300 native pixels; EFF uses edge-bound plants/roots and distinct distant layers. | Equipment meets floor/ceiling support edges and small rear fixtures stay separate; hovering bodies and rings have visible air around their full motion. The rear service grid rounds the reference spacing to 160 logical pixels to fit the authored 640-wide modules. Background machinery is shaded rather than made translucent. |
| Background motion | EFF and ETL use slow drifting scenery, mist and small particles at separate depths. | Only small status-light pulses, conduit signals and three dust motes per visible piece move. |
| Encounter pacing | EFF keeps protected encounters among varying support combinations; EUB composes port-compatible chambers and protects fixed arenas. | Keep the room's intro, landmark and exit, vary compatible connecting pieces and length, and retain one fixed bridge arena. |

The Custodian is original art, not a measured native boss. Its 320-logical-pixel
height is a custom decision informed by the native large industrial panels,
ETL's 304-high midground structures and EUB's larger boss architecture, then
checked against the actual client camera. It is currently scenery, not a fight.

## Progression and platform placement

- Hull breach: damaged pressure hull, torn ribs, vents, cable reels and space beyond.
- Freight hold: cargo stacks, restraints and a crane bay.
- Reactor: cyan coolant fittings and service panels around the core-tower route.
- Upper cargo decks: deeper freight views and layered catwalks.
- Security production: dormant robot racks, presses and manufacturing arms with amber services.
- Exposed hull: open starfield, broken ribs and engine housings.
- Command security: more intact bulkheads, red/amber service signals and server cabinets.
- Bridge: panoramic observation glazing, powered consoles and the Custodian.
- Crew annex: bunks, lockers and small observation windows.

The 45 hover decks were moved away from scenery and terrain, retaining their
gentle ±3-pixel bob and expanding/fading rings. The 33 stationary catwalks use
box girders, bolted end plates and structural supports at attached positions.
Tiny footing patches remain fixed, so the earlier small floor slots stay closed.
Sparse chipped paint, seam oxidation and scratches are shared across surfaces
and platform bodies. The removed green solid-fill pattern remains removed.

Cargo, reactor, upper decks, assembly and hull now choose three or four authored
pieces per run. An extra compatible piece comes before the main landmark;
the introduction and exit families stay fixed. Seeded reflections remain.
The approach, crew annex and entrance keep their authored three-part pacing;
the boss stays one open-control-room piece. All connectors still meet at y=576.

## Rendering and reproduction

`game/assets/derelict/scene-v3/` holds the selected generated assets, packed
props, doors, fixed platform art and 30 role-specific scene images. The earlier
surface assets remain in `surfaces-v2/`. All images are cached once. Background
images use one texture pixel per logical pixel; animation draws at most nine
small primitives per visible piece. No per-frame image generation, blur,
full-screen postprocessing or new physics runs for the scenery.

Development build order:

1. `research/tools/derelict/export_geometry_playtest.py`
2. `research/tools/derelict/build_surfaces_v2.py`
3. `research/tools/derelict/build_scene_v3.py`
4. Rebuild the native library after changing C++.

The runtime remains C++/Godot. The Python files are development asset packers.
Restart `Preview Derelict Graybox.command` to load the new images in the original
client. It uses a separate playtest profile.

Validation: 129/129 playable-room/physics checks, 149/149 generation checks over
16 seeds, and eight Python geometry/clearance regressions. The client smoke
test visits all nine ship rooms and records the background/hover cycle and the
bridge. `full-map-textured-v3.png` is a seed-0 overview built from native recipes.

The final scale check is scripted by
`research/tools/ui-scripts/derelict-final-review.txt`: it captures both entrance
sides, the attached cargo catwalks, the bridge entrance and the Custodian from
the original client. Current PNG copies are under `builds/derelict-graybox/`
with the `final-` prefix. The earlier all-room captures use the
`native-<role>-scene-v3.png` names and predate the final door calibration.
The final check completed in `20261113-141900-87704` with five captures and
no script errors; the current 129-check room/physics suite also passed again.
Additional reference captures from `20261113-140621-81588` show EUB's
`room_02_exploration` and ETL's `room_03_exploration` in the original client.

Generated art used the built-in image tool. Prompts and reference provenance:
`research/artifacts/derelict/materials/generation-prompts-v3.json`,
`door-prompts-v3.json`, and `door-angled-prompts-v3.json`. The original door and
wall reference sprites are retained beside those files. New work must follow
the user's reference rule in the root `AGENTS.md`.
