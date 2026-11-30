# Derelict: original art and full combat playtest

Historical V6 baseline. The current turret, collision, boss-arm and victory
changes are documented in [V7](DERELICT_COMBAT_V7.md).

2026-11-13. Supersedes the V5 security prototype. The larger ship now has six
original animated robot types, procedural defenses and a complete four-stage
Custodian encounter. The difficulty target is above EGY/ETL; comparative
balance still needs player testing.

## Play

Restart `Preview Derelict Graybox.command`, then choose Singleplayer. It runs
the original Mac client against the local simulator with a separate profile.
Use `/map derelict_run@cargo@security` for a safe arrival near enemies or
`/map derelict_run@boss@combat` to enter the boss arena. Ordinary doors still
follow the route and the crew-service side loop. `/godmode on` is useful for
inspection; `/godmode off` restores normal damage. Release testing should use
a fresh mission, with god mode and `/kill` disabled.

This pass is installed in the local macOS debug native library. Other native
targets need a rebuild. This work has not been published to a remote server.

## Joined geometry and original materials

The previous ceiling ends did not share a consistent socket with adjacent
pieces and the arrival caps. Every module now has the same 48-logical-pixel
ceiling sleeve, meeting y=328; floors meet at y=832. The seam regression
checks both sides of all 16 modules, including reflection, so every pair of
these ports agrees. Existing floor-pocket and platform-clearance checks also
remain in place.

Solid hull interiors have textured plates again, clipped to the actual solid
mask. Air behind the traversable route uses a quieter rear-wall material.
New matching strips supply floors, ceilings, walls and explicit corner caps.
The earlier copied tutorial bevel and unchanged retail drone art are gone.
Existing custom platforms, doors, scenery and portal art remain original.

The new terrain, mob parts, trap hardware, projectiles and Custodian parts were
made with the built-in image-generation tool. Source atlases and exact prompts
are in `game/assets/derelict/combat-v6/source/` and `combat-v6/prompts.json`.
Clean transparent mob/boss atlases were obtained through the same tool.
`research/tools/derelict/build_combat_v6.py` composes articulated animation
frames from those parts. Runtime PNGs are in `scene-v3/pieces/`; terrain is in
`surfaces-v2/` to preserve the established asset keys.

## References, size and animation

The scale/placement baseline remains the retained EFF, EUB and ETL client
captures and original BPB descriptors in
`research/artifacts/derelict/reference-study/`. One logical pixel is two native
client pixels or 512 mp. The V3 art note documents those measured map samples.

The new rims keep the requested 32-native/16-logical thickness. Rear-wall
repeats use ETL `lab.lowtile2`'s 600×400-native size; hull fill uses a 200×200
native repeat informed by ETL's block material. Door bounds remain the measured
EUB 60×100 logical size. Those are size references, with no reused pixels.
Trap hardware attaches to selected structural support spans and uses the
same small-fixture size classes documented in the V3 reference study.

`combat-animation-budgets-v6.json` records the exact `dumb.m.bpb` clip indices,
frame counts and durations used as the animation baseline. All packed mob
frames are composed poses; the client crops a cached sheet and changes frames
on the measured timeline. The budgets are:

| Enemies | Move | Attack | Death |
| --- | --- | --- | --- |
| Skimmer, Lancer, Bomber, Prism | 15 / 1320 ms | 21 / 1386 ms | 9 / 594 ms |
| Warden | 14 / 1000 ms | 26 / 1782 ms | 24 / 1650 ms |
| Bulwark | 14 / 1000 ms | 48 / 5544 ms | 27 / 1980 ms |

There are 333 mob frames in total, plus a nine-frame projectile pulse.
Warden uses `dumb.heavy` states 12/16/4; Bulwark uses 12/10/5. The flying roles
use `dumb.robosweeper` states 0/1/2. The Custodian's articulated rig uses the
28-pose idle, 31-pose charge, 30-pose attack and 23-pose death budgets of
`dumb.boss` states 0/1/3/2, with original movement and artwork. Its approximately
326-logical-pixel height follows the earlier original industrial-boss scale
decision, checked in the real client; its upper body extends beyond the
ground-level camera, so platforms and jumps reveal the upper target.

## Enemy roles and room progression

| Mob | HP | Behavior |
| --- | ---: | --- |
| Skimmer | 900 | Flying scout; five-shot aimed fans and stand-off pursuit. |
| Warden | 1,600 | Walking rifle sentry; jumps obstructions and fires seven-shot fans. |
| Lancer | 1,300 | Hover interceptor; narrow nine-shot burst followed by a checked dash. |
| Bomber | 1,200 | Overhead pressure; drops shootable proximity mines and spread shots. |
| Bulwark | 4,800 | Armored ground unit; dense opening fans and a sustained cannon salvo. |
| Prism | 1,800 | Ring-shot support bot; heals nearby damaged allies through clear sight. |

Hull breach starts with scouts and wardens. Freight adds bombers. Reactor and
upper freight add interceptors and support bots. Assembly, exposed hull and
command security use three enemies per piece, including the heavier units.
Seed 0 contains 92 mobs across the eight non-boss rooms. Positions come from
clear navigation cells; grounded units settle against terrain. The first
entry piece stays clear for arrival.

Enemies acquire through line of sight, keep distance, and freeze their aim
for the 1.122-second firing tell. Damage interrupts a charge. Flying motion
uses the cached navigation grid and swept collision checks; projectiles stop
at terrain. Deaths and HP persist on revisits, and empty rooms pause. Mines
have 180 HP, arm after 1.1 seconds, then give a 0.7-second proximity tell before
their ring burst. Prism heals 180 HP per nearby ally every 2.5 seconds.

## Defenses

Defenses are selected against real floor/support geometry, up to three per
piece: an electric floor plate, a destructible turret, and an alternating
crusher or horizontal laser lane where clearance allows. Seed 0 has 113 room
defenses plus eight boss-floor panels. Counts vary with compatible supports.

Room defenses wake only within 480 logical pixels and start with a safe delay.
Their 1.1-second amber warning precedes 1.05 seconds of active damage, then
recovery. Staggered cycles prevent the room firing everything on arrival.
Turrets have 2,400 HP and fire five three-shot bursts at their frozen target.
Crushers descend in 0.28 seconds after the floor warning. Floor/beam damage is
48 and crusher damage is 72, with armor piercing of 80. Mines can be shot
before their burst. These hazards, support bots, dashes and attacks from
different angles put pressure on passive shield play; this is a playtest
design, not a guarantee that every safe spot or leech strategy is eliminated.

## Custodian

The control room stays open with independent moving gantries/lifts and eight
powered floor lanes. The live boss has six separately moving original parts.
Total base HP is 480,000: two 45,000-HP arms, a 90,000-HP head, and a
300,000-HP reactor. Each additional player adds 30%, capped at six players.

1. **Guarded chassis.** Break both arms while dodging aimed crossfire and
   marked impact attacks. The core and head are protected.
2. **Head module.** Broken arms become orbiting guns. The exposed head drops
   into the lower fighting space and floats independently.
3. **Reactor breach.** The head detaches into a mobile turret. The reactor is
   vulnerable and begins moving; rotating ring patterns retain a gap to dodge.
4. **Meltdown.** At 30% reactor HP, the legs separate and the torso levitates
   and pursues. Faster spirals overlap head fire and denser floor-lane cycles.

Boss attacks use a 1.98-second charge, 1.98-second firing timeline and recovery.
Floor cycles warn for 1.2 seconds before 1.15 seconds of danger. Two lanes
activate in early stages, four in the later stages, with the chosen group
rotating every 3.4 seconds. They do not energize the entire floor at once.
Hostile bullets are capped at 320 per room and use cached artwork.

Engagement locks retreat. Core death clears hostile shots, disables hazards,
plays the part-breakup timeline, opens the exit and records the boss defeat.
The ordinary reward path currently uses ETL's loot family and supply rules;
exclusive Derelict equipment is outside this pass. Victory persists on
revisit and cannot generate a second boss win.

## Verification and review files

- 66/66 combat checks: roster, original visual IDs, defenses, bullet density,
  invulnerability, all four stages, moving meltdown, persistent death and
  victory cleanup. Final log: `builds/derelict-combat-verify-v6.log`.
- 138/138 room/physics checks and 149/149 generation checks over 16 seeds.
- Nine Python floor-pocket, platform-clearance and seam regressions.
- Universal macOS native library and original-client compatibility renderer
  compile successfully.
- Real-client review `20261113-165744-37181`: original mobs, traps, boss
  crossfire, arm/head/core transitions, destroyed boss and cleared attacks.
  The scripted `/kill` review advances the HP transitions quickly; the
  separate combat checks explicitly exercise low-HP meltdown. It is not a
  normal-damage balance run.

`builds/derelict-graybox/full-map-textured-v6.png` is the seeded room overview.
`mob-roster-animated-v6.gif` shows the packed mob animations at their timings.
`custodian-bullet-hell-v6.png` and `custodian-cleared-v6.png` are actual original
client captures. The reproducible client script is
`research/tools/ui-scripts/derelict-combat-v6.txt`.

Build order: export geometry, build surfaces, build combat sheets, rebuild the
native library, run generation verification to refresh seed-0 recipes, then
build scenes. Scripts are under `research/tools/derelict/`; the packers are
development tools, with no Python dependency in the running game.
