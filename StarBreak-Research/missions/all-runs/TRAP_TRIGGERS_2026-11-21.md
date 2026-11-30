# Trap trigger boxes: spent when a player steps in (2026-11-21)

USER-REPORTED: "for sbpe players, When they walk over a trap trigger (which they
can see with sbpe) in the real game, the trap trigger and the purple box which
identify it dissapear, but in barsteak this does not happen." / "there are
other traps in the game like in sc and such." / "SC/ESC does have trap/trigger
boxes. Think of the walls that come down."

SBPE draws a frame around every object with no VID and a nonzero TRIGGER
(`~/Downloads/SBPE-Mac-Windows-Parity/src/sbpe.c` `draw_triggers`, colour
`80ff00ff`). The frame goes when TRIGGER goes to 0 or the object is destroyed.

## Measured (retail server streams)

Tool: `research/tools/trap_triggers/survey.py` (python3 -I; every object with
Properties.trigger; first overlap with a recorded player's box from the
every-frame records; Destroy, ModifyProps, creations in the next 1.5 s).
Recordings: `builds/map-captures-20261121/Captures/*_captures` (friend) and
`~/Downloads/SBPE-Mac-Windows-Parity/*_captures`. Retail zones are `ice`,
`iceHard`, `cave`, `caveHard`, `''` (boss rooms)...; a `cave_boss` zone is
BarSteak's own naming (one friend EFC session is our server) and is excluded.

| run | box (logical px) | what retail does when it fires | n |
|---|---|---|---|
| FB | trap boxes (32x160 ... 80x160) | ModifyProps TRIGGER intval 0, 32-115 ms after first overlap (median 79); object kept | 25 |
| EFB | trap boxes (48x112 ... 304x144) | the same (teammates fire it too) | 71 |
| FC / EFC boss room | wake line 656x16, drop-in box 64x160 | the same: TRIGGER 0 (82-115 ms) | FC 4, EFC 28 |
| FB/EFB/FC/EFC/FF/EFF/UB/EUB doors | 56x112, 50x100, 30x100 | 1 -> 255 (a door's, not a trap's) | 230+ |
| EFC/FC exploration | 268x16, 224x2 lines | stay TRIGGER 1 | 19 |
| EFF | ambush box 144x208 | stays TRIGGER 1 after the troopers come | 4 |
| UB / EUB | telepad lines 48x0.5 | stay TRIGGER 1 | 120+ |
| EUB / UB mid | arena box 720x320 | Destroy INTERNAL ~3-6 s after the fight is cleared (not a trap) | 7 |
| EST | 96x128 | stays TRIGGER 1 | 2 |
| VQ / EVQ | copter lines (no HMP: SBPE does not draw them) | Destroy INTERNAL once their wave is in | 19 |
| GY / EGY, ST | no VID-less trigger boxes (barrels, turtles have VIDs) | - | - |

## Changed

- `native/src/fullrun_wire.cpp` `property_numbers()`: `TRIGGER` (27) was
  missing, so every native `trigger` change (this one, and ETL/TL's
  `set_prop(..., "trigger", 0)`) went out as PROPERTY_INVALID (0) and never
  reached a client. Added.
- `native/src/fullrun_trap_triggers.{h,cpp}` (new): `TrapTriggers` arms every
  actor with no VID and TRIGGER 1 that is not a door's (a room link's object,
  its `trigger_id`, or a box touching a link object); the first live player
  overlapping it gets it TRIGGER 0 (one ModifyProps, that tick); it is not
  destroyed and is spent once.
- `native/src/fullrun_efb_live.cpp` ExplorationMechanics: FB and EFB game runs
  (`game_rules`) prepare and step it. Reference transcripts are unchanged.
- `game/scripts/missions/cave_boss.gd` `on_trigger` + `full_run.gd`
  `on_trigger` (glue): the Fungus Cave boss room (standalone, efc_run, fc_run)
  spends its wake line and drop-in box (`host.set_props(id, {TRIGGER: 0})`);
  the exit trigger is not spent.

Unchanged on purpose (retail keeps them): EFF ambush, UB/EUB telepad lines,
EST boxes, EFC/FC exploration lines; VQ/EVQ already destroy their lines
(`fullrun_evq.cpp` triggers_step). ETL/TL: map-etl's (they already send
TRIGGER 0; it now reaches the client through the table fix).

## Not measured

- SC / ESC drop walls (`sc.dropwall`): no retail recording of SC rooms exists
  (the SC raid logs are boss-room only; `sc_reference.zip` rooms carry only
  the 40x96 door boxes, 0/255). See "SC / ESC" below: the box is INFERRED.
- Derelict: original content; its only trigger objects are door boundaries.
- EUB/UB mid arena removal at the fight's end: measured, not changed (not a
  trap; `fullrun_dumb_mid.cpp`).

## SC / ESC drop walls (USER-STATED, INFERRED geometry)

USER-STATED: "SC/ESC does have trap/trigger boxes. Think of the walls that
come down." The user chose the walls' current range for the box
("Use current wall range"). `native/src/fullrun_sc_mech.cpp` `wall_box`: a
waiting `sc.dropwall` gets an undrawn object {TRIGGER 1, draw false} over the
range that dropped it before (x: the wall's centre +- `wall_trigger_x_px` 500
client px; y: from 16 px above the wall's bottom to `wall_trigger_y_px` 640
below), i.e. 500x328 logical px. A player overlapping it drops the wall
(`start_wall`) and the box is spent (TRIGGER 0). The firing test is now the
box overlap (before: the player's centre / feet against the same range; the
edges differ by half a player). Both sc_run and esc_run (same mechanics). A
re-entered room reuses a box in the same place. Retail's own box size and
place are unknown (no recording).

## Warping through a box (USER-REPORTED, rule not measurable)

USER-REPORTED (relayed): "It seems as though warping through traps doesn't
activate them, as it should." Our tests looked only at where the player's box
is at each step, so a warp, blink or fast dash between two steps jumped over
a box. `research/tools/trap_triggers/warp_sweep.py` looked for retail
frame-to-frame jumps (40+ px in one frame) whose path crossed an armed,
visible trigger box: 0 in all 17 capture sets (friend + older: FB, EFB, FC,
EFC, FF, EFF, TL, ETL, UB, EUB, ST, EST; the only crossings are UB's 0.5 px
telepad lines, which never spend). So the rule is the user's, not measured.

- `fullrun_trap_triggers.h` `PlayerSweep`: each step remembers every live
  player's box; `touches` is true when the box now overlaps the rectangle or
  its straight path since the last step crossed it (centre path against the
  rectangle grown by half the box). First sight (arrival) and jumps over 600
  logical px (a respawn, a server teleport) are tested where they land
  (INFERRED limit: no measured warp; the friend's recordings' largest jumps
  are 16-80 px).
- Used by `TrapTriggers` (FB/EFB), the SC/ESC drop-wall boxes
  (`fullrun_sc_mech.cpp`), and the GDScript world's trigger test
  (`world_object.gd` `_check_trigger`, same rule and limit: the Fungus Cave
  boss room and every GDScript room's triggers).
- ETL/TL: map-etl applied it in `fullrun_etl_retail_mechanics.inc` (a
  `PlayerSweep` member, `update` at the start of `retail_step`, `touches` for
  every non-door trigger); their kernel probe: a 266 px jump across an ETL
  entry-room trigger spends it.

## Checks

`research/tools/wire/trap_trigger_wire_check.py ROOT OUT --game DIR --map M`
(real server, synthetic original-protocol client standing in each box):
efb_run@entry 2 boxes, fb_run@sector_1 3 boxes, fc_run@boss 2 boxes,
sc_run@engine 1 drop-wall box: each gets ModifyProps TRIGGER intval 0 in
0.11-0.32 s, stays published, spent once; no 255 door box changed; no script
errors. PASS x4. With --warp (one report clear of the box, the next clear of
its other side): efb_run@entry 2/2, fc_run@boss 2/2 (the GDScript path),
sc_run@engine 2 boxes spent (one at 0.64 s); PASS. Server boot (eschaton)
after the world_object.gd change: READY, no errors. A kernel probe of sc_run engine: the wall starts
(HITPOINTS 5000) the same step its box is spent. Server boot (eschaton): READY,
no errors.
