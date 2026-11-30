# Full-run doors: no interact prompt on walk-in doors (2026-11-21)

USER-REPORTED 2026-11-21, with a screenshot (`builds/door-interact-user-20261121.png`,
a Lab room): "there shouldn't be an option to interact with ANY intra room doors
anywhere, this appears in many maps." The original client drew **[A] Interact**
over a `lab.nextdoor` (48 x 128 logical, the green box) with its walk-in trigger
(the pink right half) while the player stood in it.

## What retail sends (MEASURED)

Source: the friend's recordings, `builds/map-captures-20261121/Captures/*_captures`
(decoded with `research/tools/sbpe_windows_maps/export_capture.export`; 81+ room
snapshots across all 16 missions, plus `game/data/world/etl_run/retail-floors.json.gz`
for the lab boss gate). Property 25 is INTERACT.

| Doors | Retail props | How the player goes through |
|---|---|---|
| ice `nextDoor`/`prevDoor`/`bossgate` (FB, EFB) | art only; `closeddoor` swaps VID to `ice.nextDoor` | an undrawn `trigger` box over the opening (1 forward, 255 back): walk in |
| cave `nextDoor`/`prevDoor`/`bossgate` (FC) | art only | trigger box: walk in |
| lab `nextdoor`/`prevdoor` (ETL, TL) | art only | trigger box: walk in |
| dumb `nextDoor`/`prevDoor` (UB) | art only | trigger box: walk in |
| forest `nextdoor`/`prevdoor`/`unextdoor`/`bossgate` (FF) | art only | trigger box: walk in |
| city `nextDoor`/`prevDoor` (VQ, EVQ) | `interact 1`, `interactdescription {type 12}`; `nextDoor` goes to 255 | no trigger: pressed |
| jungle `door` (ST) | `interact 1` then 255, `{type 12}` (EST: the recordings read were made on our server) | no trigger: pressed |
| hulk `door1/2/3`, `prevdoor` (GY, EGY) | `interact 1`, 255 once that branch is done | no trigger: pressed |
| lab `bossgate` (ETL) | `interact 1` (8 of 8 recorded final_approach rooms) | no trigger: pressed |
| dumb `bossgateclosed` in the EUB boss room | no retail recording (the EUB sessions read were made on our server) | |
| Star Cathedral core doors | no recording | (ours: pressed) |

For a type-0 or missing description the client's own label is **[A] Interact**
(DECOMPILED `HUD::setInteractObj`, research/docs/KEY_MASTER.md).

## Our difference (cause)

Every C++ full run (all but EFC/FC) runs the kernel's progress pass,
`native/src/fullrun_actors.cpp` `apply_progress`. It set `INTERACT 1` on **every**
link with a `requires` once the requirement was met, whatever the link's trigger.
So a walk-in door with a gate got a prompt the moment its room was won:

- ETL/TL: the bulkhead and mid rooms' `lab.nextdoor` / `lab.closedprevdoor`
  (`encounter:*`, `bulkhead_switch`, `mid_cleared`). The user's screenshot.
- EUB/UB: the wave and mid rooms' `dumb.closedDoor`, the boss room's back gate.
- EFB/FB: the mid's `ice.closeddoor`. VQ/EVQ: the mid's exit.
- SC/ESC: the midboss rooms' `sc.cdoor` exits (the Hive, Patriarch, Bonesaw).
- Derelict: its gated bulkheads.

The GDScript side (`full_run.gd` `_refresh_links`) already sent `interact 0` for
boundary links, but it only pushes its own changes, so the kernel's later
`INTERACT 1` stood. Pressing did nothing there (`on_interact` travels only on
"interact" links); walking in travelled.

VQ/EVQ's city doors also carried r4's `interact 1` + `{type 12}` from the start:
a prompt on every door, while the server moved the player by walking.

A second source (MEASURED, wire check before the guard): the mid encounters'
own victory props. `ice_mid.gd` sets `INTERACT 255` on the FB/EFB mid's door 37
and `forest.gd` on the FF/EFF mid's exit (the "portal" `midboss_exit_door`
turned into a `forest.nextdoor`; the kernel still sees that one as an
"interact" link and set `INTERACT 1` too).

## Fix

1. C++ (`native/src/fullrun_actors.cpp` `apply_progress`): a link whose trigger
   is a boundary (`boundary`, `native-door-boundary`) is a walk-in door. It
   never gets `INTERACT` from the gate: an existing nonzero value goes to 0 and
   the snapshot drops its `interactdescription`.
2. Glue (`game/scripts/missions/full_run.gd` `begin`,
   `game/scripts/world/world_host.gd` `walk_in_doors`, `without_prompt`): the
   run room hands its boundary links' ids to its WorldHost, whose `set_props` /
   `create` keep `INTERACT` at 0 on them, whoever sets it (encounter scripts,
   kernel events); `FullRun._poll` filters the kernel's first object rows the
   same way (the city kernels build their own snapshot, without
   `apply_progress`, from r4 rows carrying `INTERACT 1`). This alone keeps the
   wire right with a library that predates step 1.

The gate stays the server's (`WorldRunState.allows` in
`FullRun._check_boundaries`), so travel is unchanged: walk in, as retail.
Doors that are links of kind "interact" (lab boss gate, hulk, jungle, SC core,
portals) keep their prompt, as do chests, switches, the key depository and
Eschaton's portals.

## Deviations from retail (follow the user's words)

- VQ/EVQ city doors: retail presses them; ours were already walk-in (boundary),
  now without the prompt.
- EUB/UB boss room's back gate: ours is a walk-in boundary, now without the prompt. (The
  "retail interact 1 after the boss" read here first came from a capture made on our
  server; no retail recording of it.)

Correction (later 2026-11-21): many of the friend's Elite captures were recorded on our
server (`createplayer` accountid `barsteak-dev-*`), not retail -- in the sessions read here
EFC, EFF, EGY, EST and EUB all, and one EFB. Retail sessions carry numeric account ids.

## Not changed (retail presses these; decided: keep as retail, 2026-11-21)

lab `bossgate` (ETL/TL), hulk doors (GY/EGY), jungle doors (ST/EST), the Star
Cathedral core doors. Retail shows a prompt on these; asked whether to remove them
too, the answer was "Keep them as retail".

## Checks

`research/tools/wire/door_prompt_wire_check.py ROOT OUT [--port P] [--cases ...]`:
one admin client; per case `/map <run>@<role>`; no walk-in door is ever sent
`INTERACT > 0` (CreateWorld or delta); gated rooms `/kill` until won; walking
through the forward door travels on.

- Before (library without step 1, old GDScript): FB mid's door 37 sent
  `INTERACT 255` (ice_mid.gd) then `INTERACT 1` (kernel). FAIL, as the user saw.
- After step 1 only: ETL mid, TL mid, SC Hive pass; FB/FF mids still got the
  encounters' 255.
- Final, main checkout: etl_mid, tl_mid, tl_entry, fb_mid, ff_mid, ub_entry,
  vq_entry, sc_hive all pass (no prompt; walking through travels: ETL mid ->
  room_07, TL mid -> sector_4, TL entry -> bulkhead_1, FB mid -> sector_3, FF
  mid -> exploration5, UB entry -> room_02, VQ entry -> floor1, Hive -> a path
  room); no script errors.
- Server boot after each GDScript save: 0 SCRIPT ERROR / Parse Error, READY
  (eschaton; ff_run@mid).
- Library: macOS `template_debug` built with step 1 (scratch). Main's
  `game/bin` copy was relinked by another session at 14:28 from the shared
  `native/obj`, which held this `fullrun_actors.os` (14:26). Windows, web,
  release and Linux libraries are not rebuilt; step 2 covers them on the wire.
- Not run: a real-client look (the user's own StarBreak was running).

# Where a walk-in door sends the player on (2026-11-21, later)

USER-REPORTED (relayed): "in tl, players can get sent to the next room before
actually touching the part of the door that should send them to the next room.
check if this happens elsewhere too."

## Retail (MEASURED)

- **The trigger box.** Every recorded walk-in door's undrawn trigger is the door's
  **outer half at full height**: a forward door's right half (trigger 1), a back
  door's left half (facing 180, trigger 255). Recorded:
  - lab: 24 of 48 (ETL 8 doors, TL 4)
  - ice: 56 of 112 (EFB, FB)
  - cave and forest: 50 of 100 (FC 21, FF 15)
  - dumb: 30 of 60 (UB 4)
  - ice/forest boss gates: 61 of 122
- **Where players are.** Measured on 11 exits (TL 2, UB 4, FF 4, EFB 1), from the
  client's own body box (15 x 35) against that trigger:
  - Before each exit the player stood 3-7 frames inside the door art short of the
    trigger (leading edge 0.3-9 px before it) and did not travel.
  - The first frame on the trigger had the leading edge 0-10 px into it (one
    frame's walk at 30 Hz).
  - The room changed 33-483 ms later.

## Ours before

`FullRun._check_boundaries` tests the client-reported body box (the same box)
against `WorldRunState.boundary_rect` of the link's object:

| Doors | What we tested | Effect |
|---|---|---|
| lab (ETL, TL), ice (EFB, FB), dumb (EUB, UB), city (EVQ, VQ) doors and gates | the whole door body | sent on up to 24 / 56 / 30 / 50 px early (61 for the ice gate) |
| forest (EFF, FF) | a 1 px strip at the outer edge | sent on late, at the wall |
| cave (EFC, FC) | the recorded trigger objects themselves | already retail |
| Star Cathedral (sc, esc) | `bind_triggers`' outer-half trigger | already the rule |
| Derelict | an 8 px strip mid-door | its own |

## Fix

- `game/scripts/world/world_run_state.gd` `boundary_rect`: a door or gate's art
  tests its outer half (left half when facing 180 or a `prev` door: the city's
  prev doors have no facing). An undrawn trigger is still its own box.
- `native/src/fullrun_derelict.cpp` `door()`: the trigger is the frame's outer
  half at full height (INFERRED for this original door from UB's 60 x 100 doors).
  Rebuilt the macOS debug library and installed it in `game/bin` (sha256
  8f84051462963b89...). Windows, web, release and Linux libraries are not rebuilt.

## Check

`research/tools/wire/door_trigger_wire_check.py ROOT OUT [--cases ...]`, in each
run's entry room at the forward door:

1. The body wholly in the inner half for 2.5 s: no travel.
2. The leading edge 2 px into the outer half: travel.

Results:

- **After, main checkout:** tl, fb, ff, ub, vq, derelict 12/12 PASS; no script errors.
- **Before (the old rule):** tl and fb travelled from the inner half (FAIL). That
  is the user's report.
- **Server boot (tl_run):** 0 SCRIPT ERROR / Parse Error, READY.
