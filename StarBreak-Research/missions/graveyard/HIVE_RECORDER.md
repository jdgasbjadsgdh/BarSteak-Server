# Recording the Hive fight, 2026-09-18

Every number the recreation's Hive uses (`game/scripts/hive_*.gd`) was
measured off the user's fight video. `hive_recorder.py` is an SBPE plugin that
reads the same fight out of the running client instead, and its report checks
each of those numbers against what the client actually did.

- the plugin: `~/Downloads/sbpe-windows-1.7.0/plugins/hive_recorder.py`
- mirrored at `research/tools/sbpe/hive_recorder.py`, **built** from
  `research/tools/sbpe/hive/` by `build_hive_recorder.py` (see "How it is built")
- tests: `research/tools/sbpe/harness/run_hive.py` (61 checks), see the README there
- its sibling, whose format it shares: `docs/SC_BOSS_RECORDER.md`

## Using it

1. Installed and configured (`[plugin_hive_recorder]` in `config.ini`).
2. Walk into the Hive room. **It records in "sc 19" and nowhere else** —
   USER-STATED, 2026-09-18: "The hive room name is sc 19". That is the label
   `extra_info.py` draws in the corner, `zone + (floor + 1)`, so the client's
   own floor field is **18**; matching on 19 would never have fired. `rooms`
   takes labels exactly as they appear on screen, comma separated, and every
   room it declines is named in `remote.log` with its zone, music and floor
   field — the Elite Hive's label can be read off there and added.
3. The bottom-right corner shows `HIVE rec` (grey, idle) or `HIVE REC 1:23`
   (orange, recording), stacked above `sc_boss_recorder`'s line so the two never
   overlap.
4. Leave the room. `sbpe/hive_logs/hive_<date>_<time>.jsonl`, `.summary.txt`
   and `.summary.json` appear. Send the `.jsonl`.

## What it records

The same record kinds as the SC recorder (`SC_BOSS_RECORDER.md` has the table),
with three differences, all chosen for bullet paths:

- **Everything every frame.** Every object that moved, every frame it moved;
  you and every other player every frame. `sample_ms = 0` for all of them.
- **A compact `vel` record for each steering step.** When only an object's
  velocity changed — which is what a seeking bullet's turn looks like — it is
  written as `{"k":"vel","t","id","vx","vy","x","y"}` instead of a full motion
  record. Tested: 4,572 of them for 4,475 simulated turns plus platform flips.
- **The players' own shots are skipped**, as in the SC recorder.

## What the report measures

It assumes nothing about names: a bullet is anything damaging that does not
have hitpoints, and families are defined by how they came to exist — **root**
(fired by the boss or a spawner), **child** (made by another bullet: a split),
**stationary** (does not move: residue).

- **Check table**, first: every figure in the recreation against the recording
  — bullet and shard speed, seek step, seek interval, seek range, shard spread,
  bullet box, residue box and its appear/fade times, fire interval, holes per
  side, animation → volley delay, stage count and minimum time, the three damage
  values — with `matches` / `DIFFERS (+x%)`.
- **Steering**: each velocity change's step size, the time between them per
  bullet (frame-quantisation makes single gaps alternate; the per-bullet mean
  does not), the turn-rate cap from positions, when turning starts, and **who
  it homes on**: the share of turns toward you, toward the nearest player, and
  toward the nearest *other* player — which is how client-side seeking toward
  your own character would show itself. Then the box (and circle) that best
  separates "steering" from "not", i.e. the seek range.
- **Aim at spawn**: error against each player now, the latency or lead that
  explains it best, and whether each spawn point just fires a fixed direction.
- **Splits**: age at split against the bullet's own `lifetime` property,
  distance to the nearest player at the split (a proximity trigger shows here),
  child count, the child heading pattern relative to the parent, child speed.
- **Residue**: size, damage, lifetime, and the damage box's appear / active /
  gone timings.
- **Firing pattern**: spawn points relative to the shooter, the order they
  fire in, the delay of each shot within a volley, the volley clock, and the
  shooter-animation → volley delay.
- **Platforms**: every terrain object that moved even half a pixel; per axis,
  the amplitude, period and a sine fit — flagged `NOT sine-like` when the motion
  is a triangle or anything else — plus the body box, any damage box and the
  server descriptor if there is one.
- **Players**: every hit, attributed to what hit them, with the health lost.
- **Stages**: the recreation's model (4 × 20,000, 15 s minimum, overflow
  discarded) and an alternative (overflow carried), each tested against every
  recurring event the client saw; the best stage-like marker then gives
  measured stage times, which stages the timer decided, and HP bounds.

## Traps

- **Which hits count for which stage near a change is not observable.** A hit
  applies to the boss's counter at once; the change is seen a lag later, and the
  lag itself is an estimate. The simulator showed it: one ×5 hit landing 50 ms
  either side of a boundary moves a stage's end by 1.2 s. So measured HP bounds
  are widened by every hit within 0.15 s of either boundary, and say how much of
  the range that is.
- **A player who dies and heals within one frame is invisible** to any sampler;
  health drops are only counted when a frame shows them.
- **Velocities are integers shifted `>> 8` by the client.** `-1048 >> 8` is -5
  while `1048 >> 8` is 4, so a platform flipping between ±1048 drifts. If a real
  platform drifts slowly, that is why, not a recorder fault.
- **Every number in the harness is invented.** The simulator deliberately uses
  values that differ from the recreation's so the check table has something to
  disagree with; none of it says anything about the real Hive.

## How it is built

SBPE loads each plugin as one file, so the Hive plugin cannot import the SC
one. Instead `research/tools/sbpe/hive/build_hive_recorder.py` assembles it: the
Hive parts in that folder plus the SC recorder's reading engine and generic
analysis, extracted by name, with every edit to shared code spelled out in the
script. A fix to the shared engine reaches both plugins by re-running:

```bash
python research/tools/sbpe/hive/build_hive_recorder.py research/tools/sbpe/sc_boss_recorder.py research/tools/sbpe/hive_recorder.py
```

It refuses to build if an edit no longer applies or an SC-specific name leaks
through.
