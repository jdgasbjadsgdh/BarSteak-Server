# No interaction mid-Blast (Wildfire)

USER-REQUESTED 2026-11-17 (relayed by the main session): "make sure the
wildfire cannot open gens/ interact with stuff while mid blast."

## What the original game does (DISASSEMBLED, Steam Mac 1.14.6)

- `PlayerCharacter::doInput` (0x100025600) first hands the key to the running
  action (`action->handleInput`, vtable +0x10, at 0x1000256ab); if that returns
  false the action is cancelled.
- Then, while an action is still running (`+0x1b0` non-null, the test at
  0x10002576e), it skips the whole key switch. That switch's 0x80 (INTERACT)
  case calls `hitInteract` (vtable +0x278, 0x100025afa).
- The Blast is `BombJumpAction`. Its vtable (0x1001f4960, slot +0x10) keeps
  `Action::handleInput` (0x1000204d0), which returns true. So the action runs
  on, and an INTERACT pressed during it does nothing: no generator, door,
  portal, chest, stand, bay or pickup.
- The Blast's poses are `soldier` states 19-22: GeneralAnim 69 `special`, 76
  `specialup` (20 air, 21 ground), 77 `specialdown`, 462 ms each, the action's
  whole length. `bpb_render.py --list soldier` shows them, and
  `blast_interact_verify` reads them from `base.m.bpb`. See also
  `SHOTGUN_BLAST_RECONSTRUCTION.md` and `MEASUREMENTS.md` (28 ticks).

There is no live capture of a press mid-Blast. The rule rests on the user's
request and the disassembly above.

## Why ours let it through

The server judges the raw press (PlayerInput `hit` 128) against the room's
targets (`retail_game.gd _player_input` → `_hold_press` / `_resolve_press`).
Every interaction a player can make goes through there: Eschaton gates and
doors, mission portals, EGY generator panels, Star Cathedral switches and core
doors (`FullRun.on_interact` → kernel), chests, the shops and stands, the key
pillar, the key master, Toaster dispensers and stations, Home bays and the
stash. It never asked whether the client itself would have pressed.

## What it does now

`_player_input` asks `BlastGate.judge(pose, state)` (`native/src/blast_gate.{h,cpp}`).
A press is refused when the Wildfire's pose is in states 19-22:

- **The pose at the key-down:** the desktop modules send the client's whole
  Properties as MT133 just before the press (`retail_menu.cpp input`,
  `barsteak_client.cpp`). This is exact.
- **Otherwise, the last state reply:** the web client sends no MT133. This is
  at most one reply interval stale (50 ms at 20 Hz, about 17 ms at 60 Hz).

A refused press does nothing at all:

- no target is used;
- no press is held for a pickup;
- no bay swap is noted, so no avatar is re-issued (the client swapped nothing,
  and a CreatePlayer would cut its Blast short).

It logs `RETAIL_PRESS_BLAST_BLOCKED <id> <room> press|state state=<n>`. The
next press after the Blast is judged as before.

Nothing can be half-done, lost or duplicated:

- **The client:** it made no press of its own, so nothing happened there.
- **The server:** the refusal comes before anything starts.
- **Pickups:** these are the client's own (`hitInteract`), and its own Blast
  stops them.

Switches:

- `BARSTEAK_BLAST_PRESS=0` turns the rule off.
- `BARSTEAK_GLUE_NATIVE=0` uses the GDScript reference
  (`game/server/blast_gate.gd`) instead of the native class. A library built
  without `BlastGate` falls back to the GDScript too.

Room hosts relay every client frame, MT133 included, to the host that plays
the room (`starbreak_server.cpp relay_frame_in`). So a Cathedral on its own
host, at 20 Hz or 60 Hz, applies the same rule in its own `_player_input`.

Not changed: the Godot client's own co-op path (`net.gd _c2s_interact`). The
original-client server is the target.

## Checks

- `game/tools/blast_interact_verify.tscn` (headless). It checks:
  - the base pack's states;
  - the rule over 135 cases;
  - that native and GDScript agree;
  - `_player_input` with a stand-in endpoint: a generator-like target, the
    press pose and the state-reply paths, a bay press, and a control.
- `research/tools/wire/blast_interact_wire_check.py ROOT OUT [--game DIR] [--hz 20|60]`.
  It runs the real server with a room host and a synthetic Wildfire through
  three cases:
  - Eschaton's Home door;
  - the EGY boss's first generator panel;
  - a Star Cathedral switch and its core door into the generator room (on
    the host).
