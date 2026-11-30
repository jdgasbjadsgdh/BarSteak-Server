# Derelict: larger rooms, security prototype and portal art

Historical V5 notes. The current original-art roster, traps and completed
Custodian fight are described in [the V6 combat pass](DERELICT_COMBAT_V6.md).

2026-11-13. Continues the reference and placement work in
`DERELICT_ART_PASS_V3.md`. Traps and the Custodian fight remain pending.

## Room dimensions

All nine rooms are 960 logical pixels tall, up from 704 (+36%). Normal rooms
assemble five pieces, or five to six where length varies, instead of three
or three to four. Their widths are 3712–4352 logical pixels including the
entrance/exit caps. The bridge's one-piece arena grows from 2304 to 3072 wide,
or 3584 including its caps (previously 2816).

This is an original adaptation informed by real-map measurements, not a copy
of a retail layout. The retained seed-23 reference recipes include EFF's
3680×1296 entrance and 3552×1504 exploration room, EUB's 2688×1792 exploration
room, and ETL's 1968×1408 fixed room. These dimensions come from the real room
terrain bounds in `research/artifacts/derelict/reference-study/`.

The middle vertical band opens by 256 pixels. The lower route retains its
existing step heights, and extra rungs bridge expanded ladder intervals.
The floor sockets move from y=576 to y=832; spawn markers, triggers, doors,
scene art, platforms and surface masks use the same dimensions. Actors,
doorway art and the 32-native-pixel terrain trim retain their scale. Scenery
is placed again against the expanded geometry using the revision-4 anchoring
rules, including clearance for the hover effects.

Development reproduction: export_geometry_playtest.py, build_surfaces_v2.py,
native library build, derelict_generation_verify.tscn (updates seed-0 recipes),
then build_scene_v3.py. All development scripts are in research/tools/derelict.

## First security enemy

The security drone is a behavior prototype using the unchanged EUB
`dumb.robosweeper` visual and sound package. Its behavior is original:

- Patrol a local region; acquire the nearest visible living player within
  300 logical pixels. Pursue around solid terrain using a cached 32-pixel
  navigation grid, with swept movement checks against thin terrain.
- Keep some distance, face the target and start a visible charging animation.
  Aim freezes at the tell. After 1.122 seconds fire three bolts at 220 logical
  pixels/second with a small spread, followed by recovery and cooldown.
- Cancel a charge when sight is lost. Hits interrupt the charge; death removes
  the actor exactly once. Bolts stop at terrain and expire after two seconds.
- Retain damage/deaths across revisits and pause in empty rooms. Snapshots
  restore animation progress, so a resumed charge does not restart its visual
  tell while keeping an almost-finished firing timer.

The initial tuning is 480 HP, or 640 in assembly/approach, armor 10, contact
damage 20 and bolt damage 28. Entrance and annex rooms have one drone; the
other non-boss rooms have two or three. This is an initial combat pass, not
the finished harder-than-EGY/ETL balance or the complete enemy roster.

## Full native animation clips

The actual `game/assets/texture/dumb.m.bpb` was inspected. No source frames
were removed, replaced by held stills or resampled into a shorter clip.

| Action | BPB state | Frames | Duration |
| --- | --- | --- | --- |
| Flight loop | 0 | 15 | 1320 ms |
| Charge / attack | 1 | 21 | 1386 ms |
| Death explosion | 2 | 9 | 594 ms |
| Projectile loop | 0 | 9 | 594 ms |

Attack timing retains the 1.122-second cue used by the existing EUB enemy,
with the remaining 264 ms of the full attack clip as recovery. Normal engine
hit flashing handles damage feedback. The source measurements are in
`reference-study/security-animation-clips-v5.json`; the full 45-frame actor
preview is `builds/derelict-graybox/security-native-clips-v5.gif`.

The map now declares `pvid: dumb`, so the original client loads the complete
atlas. The original `dumb.grunt` sound prefix also accompanies the actor.

## Portal design

The new portal shows a damaged ship corridor through a slanted cyan rift,
with torn ribs, exposed stars and amber interference. Its original generated
image is `game/assets/derelict/scene-v3/source/portal-generated-v5.png`, and the
packed sprite is `pieces/portal-derelict-v3.png` in the same asset directory.
The built-in image tool was used; prompt and reference paths are retained in
`research/artifacts/derelict/materials/portal-prompt-v5.json`.

The real Star Cathedral portal was measured at roughly 104×164 logical pixels
including glow, with a 21-frame / 1386 ms loop. The new sprite uses a 208×328
native canvas and a lightweight 21-step glow pulse on that timing. Godot and
the original-client renderer support its `barsteak.derelict:portal-` key.
`scene-v3/portal-v5.json` records the size and feet origin; the review animation
is `builds/derelict-graybox/portal-preview-v5.gif`. This is the portal art
package; the prototype remains excluded from the normal hub portal list.

## Review and verification

Restart `Preview Derelict Graybox.command` for the expanded map. For a nearby
enemy inspection, use `/map derelict_run@cargo@security` (or another non-boss
room). Normal entry/exit addresses and the crew-annex route remain available.

Verification includes room/physics, seeded generation, geometry/hover
clearance and security behavior checks. The security checks cover acquisition,
the full tell, frozen aim, collision, interruption, death, empty-room pause,
and persistent room state. Original-client captures and build logs are saved
under `builds/`; the scripted review is
`research/tools/ui-scripts/derelict-security-v5.txt`.

Final results: 138/138 room/physics checks, 149/149 generation checks over
16 seeds, 24/24 security checks, and eight geometry/clearance regressions.
The foreground native library and client compatibility library compile.
The final original-client run, `20261113-152217-43914`, records 23 combat and
death frames with no script or missing-sound errors. The GIF
`builds/derelict-graybox/security-gameplay-v5.gif` is sampled gameplay, while
`security-native-clips-v5.gif` renders all 45 original actor frames directly.
