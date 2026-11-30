# Movement capture — running, jumping and movement Specials off the live client

`research/tools/sbpe/movement_capture.py` is a read-only SBPE plugin. It
records how the local character moves: running, stopping, full and cut
jumps, air jumps, falling, and every movement Special (Blast, side Warp,
down Warp, kick, booster). It also records **what the character is wearing
and what its stats are at that moment**. Both come straight out of the
client's memory, so every measurement arrives tagged with its stat level
and nobody has to label anything.

The job is fixing the Godot movement, which drifts further from the real game
as the stats climb. `Player._apply_horizontal_motion` sets the run speed
instantly as `99.92 + 1.8439 × stat` px/s, and `_try_buffered_jump` launches
at `302.55 + 1.6650 × stat`. Both are straight-line fits made at a few stat
levels. The plugin gets the client's own numbers, and its own acceleration
rules, at every level you record.

## RESULTS — 2026-09-24, and what the build now does

Three recordings: `move_20260924_221521` (a mission, Eschaton and Home, 13,443
client steps), `_222049` and `_222959`. They cover a Mk VI Wildfire at shown
Speed 62 and 64 with Jump 52, and a Mk I Duskwing at 30 / 40. Every number
below agrees across all three, and every one is an exact integer in client
units.

| | the client | before | now |
|---|---|---|---|
| internal walkSpeed | **shown Speed + 50** (shell table 72…97 = Mk I…VI 22…47; Duskwing 80 = 30) | — | — |
| internal jumpSpeed | **shown Jump + 150** (172…197; Duskwing 190 = 40) | — | — |
| run | `walkSpeed << 8`: 62 → 28672, 64 → 29184, Duskwing 30 → 20480. Instant start, stop and turn; air speed = ground speed (`walkAccel`/`airAccel` 65535) | `99.92 + 1.8439·s` | `(s + 50) × 1.953125` |
| launch | `jumpSpeed << 8`, ground and air jumps alike: 52 → 51712, 40 → 48640 (127 takeoffs, 0 exceptions) | `302.55 + 1.6650·j` | `(j + 150) × 1.953125` |
| rise cap | **none**: a Jump 52 launch leaves at -51712, and the down-warp bounce at about -52000 | 381.47 px/s | none |
| jump release | **`yVel = min(yVel + 30000, -5000)`** while `yVel < -5000`, then that step's gravity. 96 of 96 releases match to the unit. It applies during gun and melee attacks, but **not during a Blast** | ×0.35 | the client's rule, `Player.jump_release_velocity()` |
| fall cap | **40960 units = 312.5 px/s** in every room and on both shells, whether or not Down is held | 381.47 | 312.5 |
| gravity | 86 units/ms, confirmed frame by frame | 656.13 | unchanged |
| Blast re-cast | the next cast can begin **one step (12 ms) after the last ends**. A grounded side cast's action ends the step it lands (action length = landing time, 420–441 ms). A grounded up cast runs ~455–460 ms | 0.60 s cooldown, not cleared on landing | cooldown = the 0.462 s lock, cleared on landing with it |
| Warp | side speed `speed << 8` (Tacent 240 → 61440); dive slope 0.4246 | 1.954 px/s per point, slope 0.4238 | unchanged (already right) |
| Blast throw | side `speed×768/5` sideways and `speed×512/5` up (Scattered Blast 180 → 27648 / 18432; Furious 175 → 26880), as decompiled | | not changed here; see BLAST_CAPTURE.md |

What these fix: the old fits' slopes ran 6% (speed) and 15% (jump) shallow.
That's close at base and grows with every point, which is the reported "more
incorrect when changing stats". At Speed 62 the old fit ran 214.2 px/s
against 218.75; at Jump 52 it launched 389.1 against 394.5, and then the
381.47 rise cap cut that again. The Blast bug: the 0.60 s cooldown outlived
the 0.462 s lock, and landing never cleared it.

`game/tools/movement_capture_probe.tscn` (36 checks) drives the real
controller and checks every row above in client units. Against the old
`player.gd` it fails 13 movement checks and the Blast re-cast.

### Full jumps, and the client's integrator (2026-09-24, `_225056` / `_225232`)

These recordings hold full, held jumps from flat ground:

| | apex | apex time | air time | Godot before | Godot now |
|---|---|---|---|---|---|
| Wildfire, Jump 52 (launch 51712) | **119.19 px** | 600 ms | 1221 ms | 121.96 | 119.25 |
| Duskwing, Jump 40 (launch 48640) | **105.48 px** | 566 ms | 1137 ms | 108.09 | 105.55 |

yVel follows +86 units/ms exactly on every frame. The position is the client
stepping in **whole milliseconds**, each moving by the **average** of that
millisecond's old and new yVel in integer mPixel:
`nv = clamp(v + 86, …, 40960); y += (v + nv) >> 9`. That reproduces 2429
free-flight frames within 94 mPixel (0.18 px), and both apexes exactly. The
integer rounding is why the apex sits about 0.55 px above v²/2g. The first
airborne frame of every jump carries that step's gravity; the displacement on
it matches the exact arc to the mPixel.

Godot's 2.8 px overshoot came from two things. Its semi-implicit step at
60 Hz was one. The other: it skipped gravity on the takeoff tick.
`Player._integrate_gravity` now runs the client's step (16 or 17 whole
milliseconds per tick, with the carry). It hands `move_and_slide()` the
step's exact displacement, and `_end_vertical_step()` restores the true yVel
unless a floor or ceiling stopped the move. The takeoff tick integrates too.

A knock-on effect: every Blast arc now follows the same step. The starter's
sideways hop peaks at 10.2 px instead of the 11.0 fitted from video under the
old step; its hop speed was not changed. `blast_throw_probe` now expects each
item's v²/2g.

### Animation: the client's pose, and the rig's transition clips

The recorder samples the client's `Properties.pose` every frame. Across four
recordings, **every** non-shooting airborne frame follows one rule:
`FLY_VERT` (3) while the step **starts** with yVel < 0, and `AIR` (1) once
it doesn't. A step from -126 to +1078 still draws `FLY_VERT`; the next one
draws `AIR`. On the ground, a moving character is `WALK` (5; the client
never uses `RUN`), a still one is `STAND` (4), and Down is `CROUCH` (7). The
Warp draws `FLY_HORIZ` (2) and the dive `FLY_VERT`. Mid-shot, the flip comes
one step earlier (7 of ~5400 frames), but those frames draw the firing clip.

**Which clip a pose draws is in the rig itself.** A `.bpb` State's `flags` is
the pose it draws. Its field 2, never read before, is **the pose it is a
transition FROM**:

| soldier state | pose | from | ms | | assassin state | pose | from | ms |
|---|---|---|---|---|---|---|---|---|
| 1 | STAND | — | 1056 loop | | 1 | STAND | — | 1584 loop |
| 2 | CROUCH | — | 1056 loop | | 2 | CROUCH | — | 1584 loop |
| **3** | WALK | **STAND** | 132 | | **3** | WALK | **STAND** | 66 |
| 4 | WALK | — | 396 loop | | 4 | WALK | — | 396 loop |
| **5** | FLY_VERT | **WALK** | 66 | | 5 | FLY_VERT | — | loop |
| 6 | FLY_VERT | — | loop | | **6** | AIR | **FLY_VERT** | 198 |
| **7** | AIR | **FLY_VERT** | 198 | | 7 | AIR | — | loop |
| 8 | AIR | — | loop | | | | | |
| **9** | FLY_VERT | **AIR** | 66 | | | | | |

So the 198 ms "apex" clip plays **once when the rise turns into the fall**,
then the AIR loop. Walking off a ledge goes straight to the loop, and
starting to run from a stand plays the short walk-from-stand clip first.
Godot used to show the 198 ms clip whenever |vy| < 35 px/s, starting it
~50 ms before the apex and also when stepping off ledges; it never played
`run_start`. `ShellAnimator.POSE_TRANSITIONS` now drives this.
`wildfire/jump` is state 6 (the loop), with `jump_from_run` (5) and
`jump_from_air` (9) added; 5, 6 and 9 are byte-identical art. The
registry's air entries are CONFIRMED now.

The recorder (1.2.0) also dumps the client's own `VidAnimData.animMap` /
`transMap` and logs `posetime`/`prevpose` every frame. The next recording
will show the client's selection table directly, and the summary prints the
rig and a POSES line with the pose rule's match count.

**Also seen, not changed:** the client's physics box is **15 × 35 px**
(Wildfire, 7680 × 17920 mPixel) and **13 × 31** (Duskwing), and it keeps
the same height while crouched. Godot uses 16 × 36 / 14 × 32, and 16 × 24 /
14 × 21 crouched. The 16 × 36 is the rig's box that the map scales were
calibrated from, so changing it is a separate decision.

### What the first live run found in the plugin (fixed in 1.1.0)

- `PlayerCharacter.items` holds the **inventory (0xF00…) and stash
  (0x1000…)** as well as the six worn slots. Only worn slots count now; the
  rest are listed under `carried`.
- `charStats` / `totalCharStats` are **score counters** (kills, damage…) that
  tick all through play. They made 177 "loadouts" out of five. They are still
  recorded, but they no longer start a loadout, and the analyzer merges old
  files by stats and worn gear.
- SBPE runs `afterUpdate` **twice per client step**. The second call is
  skipped now, and the analyzer drops duplicates in old files.
- The Shift+arrow bits are **not** in `PlayerCharacter.total`. A Special's
  direction now comes from what its Action pushes.
- Weapon Actions (`GunAction`, `AttackAction`…) don't change how a jump or
  fall moves, so the analyzer no longer throws those frames away.
- `CharacterProperties` (`slottedCharProps`) is empty on the live client.
- The C key does open `ProgressOverlay`, and the Character page read
  correctly.

## Install

Copy `movement_capture.py` into `sbpe-windows-1.7.0/plugins/`. It needs no
other file. (The copy on this machine is
`C:\Users\aaw71\Desktop\Folders\Apps\sbpe-windows-1.7.0\plugins\movement_capture.py`.
Keep the two in step after editing either one.)

## What to record

The plugin notices every shell, gear or MK change by itself and starts a new
**loadout** in the same file. For each loadout:

1. **Open the Character page (C) for a second**, then the Inventory (I) for a
   second. This reads the numbers the game SHOWS (Speed 22, Jump 27…) and
   pairs them with the internal values. The corner line says `open C once`
   in orange until it has a reading for the loadout you are wearing now.
2. On flat open ground, run left for about 2 s and stop. Then run right for
   about 2 s and stop.
3. Standing still, do 3 **full** jumps (hold Jump the whole way), then 3
   **short** hops (tap Jump), then 2 jumps released halfway up.
4. Do 2 full jumps while running. If the gear gives air jumps: jump, then jump
   again near the top (x3).
5. Walk off a high ledge and fall the whole way (this measures the fall cap).
6. For the Specials (Wildfire Blast, Duskwing Warp), cast each direction x2,
   both standing and at the top of a jump. **Tap** the arrow and land before
   the next cast.

Then change ONE thing (a shell, a Mobility item, an MK level) and repeat. The
most useful spread is several speed and jump levels on the same shell.

**F7** drops a numbered mark into the recording ("marks 3–4 are the air
jumps"). The corner line shows the last mark number.

## What comes back

The recording closes when you leave the game, when the plugin is reloaded, or
after `idle_close_s` (180 s) with no input. The files go to
`sbpe-windows-1.7.0/movement_captures/`:

| file | |
|---|---|
| `move_<date>_<time>.jsonl.gz` | everything, raw. **Send this one.** |
| `… .summary.txt` | the readable report |
| `… .digest.json` | the same report, for tools |

### The stat curve

The first table in the summary has one row per loadout:

| column | from |
|---|---|
| SPEED / JUMP | the text the Character page showed |
| walk b+b / jump b+b | `PlayerCharacter.walkSpeed` / `jumpSpeed`, a `StatVal {base, bonus}` |
| run exp / jmp exp | the unit chain's prediction: `(base+bonus) << 8` units, 131.072 units = 1 lpx/s |
| run MEAS / jmp MEAS | measured: the steady run speed, and the launch off every takeoff's first airborne frame with that step's gravity taken back out |
| movement gear | every worn modifier that touches movement (WALKSPEED, JUMPSPEED, MAXAIRJUMPS, GRAVITYACCEL…) |

`python movement_capture.py --aggregate movement_captures/*.digest.json`
joins every file's rows into one table. That table is the stat → px/s map
the Godot build needs.

### Per loadout

- **The shell's own per-level tables.** `CharacterDescription.walkspeed[]` and
  `jumpspeed[]` (and every other stat's table) are dumped whole, so one
  recording may carry the entire curve for that shell.
- **The rest of the stat state:** `charStats` and `totalCharStats` (stat-id →
  level maps), the server's `CharacterProperties` for every character slot,
  `gravityAccel`, `walkAccel`, `airAccel` and `instantWalkDecel`.
- **Run:** the steady speed, and the ramp up to it (time and units per ms,
  which is the walk acceleration).
- **Stop:** the time from release to rest, and the deceleration.
- **Full jump:**
  - the apex height and the time to reach it, plus total air time
  - the launch, estimated three ways: from the apex height; from the first
    airborne frame; and from the first airborne frame with that frame's
    gravity taken back out. Real data will show which order the client
    applies the launch and gravity in.
  - gravity, fitted from the flight
- **Cut jump:** the vy multiplier applied on the release frame. This is the
  real value of Godot's `jump_release_multiplier` (a PUBLIC-SOURCE 0.35
  today). Also the hold time and the apex.
- **Air jump, air control** (air acceleration, top air speed), **fall cap.**
- **Specials,** per Action × item × direction × ground/air:
  - the first-frame velocity and the peak speed
  - how long the Action ran
  - the displacement when it ended, the travel speed, and the rise
  - landing time and position
  - for the down Warp, the slope, taken from its velocities because the
    landing frame is cut short by the floor
- **Every jump and every Special** is also listed individually, along with
  teleports (frames that moved further than their velocity allows) and marks.

## How the plugin knows what you are doing

| you do | the client runs | the plugin ties it to |
|---|---|---|
| Blast | `BombJumpAction` (`totalT`, `moveXVel`) | the worn item of class BOMBJUMP: its name, modifiers, `speed` |
| side Warp | `DashAction` (`moveXVel`, `lifetime`, `dashing` …) | the Action's own `ItemDescription`, and the worn DASH item |
| down Warp | `DashDownAction` (`moveXVel`, `moveYVel` …) | the same |
| kick / booster | `KickAction` / `BoosterAction` | the worn KICK / BOOSTER item |
| any Shift+arrow | the dash input bits | the worn Special |

The direction comes from the Shift+arrow bits (`0x400` left, `0x800` right,
`0x1000` up, `0x2000` down). Any `TeleportObj`, `Explosion` or
`MultiExplosion` a Special makes is followed for 1.5 s, and so is anything
else that appears near the character within 600 ms of a Special.

The Character page is `WorldClient.overlay` when it is a `ProgressOverlay`:
its `ProgressWindow` has eight `StatLine`s, each with a `PWStat`, the shown
`valLabel` text and five pip bars. The Inventory is an `InventoryOverlay`
whose `StatsWindow` holds 12 label/value pairs.

## What is recorded, raw

The file holds one JSON record per line. The `k` field says which kind:

| k | when | holds |
|---|---|---|
| `hdr` | first | version, config, units, input bit names |
| `world` | on entering a room | zone, music, floor, room `gravity` and `movemult` |
| `loadout` | first seen and on any change | the shell, every StatVal, air counts, accelerations, the shell tables, the charStats maps, `cprops`, every item (class, slot, name, boosts, flags, StatBoosts, ItemDescription) |
| `page` | when a page is open and its content changes | Character page lines, or Inventory stats rows, tagged with the loadout |
| `s` | every frame that changes; a still frame once a second | position, size, `xVel`/`yVel`, `moveXVel`/`moveYVel`, `attXVel`, what it stands on, pose, facing, blocked flags, crouch, held input bits, air jumps/dashes left, the Action and its fields, teleport-item state, tracked objects |
| `act` / `act_end` | every Action | class, anim, fields, Shift+arrow direction, item, the frame before |
| `spawn` / `gone` | objects a Special makes | class, vid, place, size, velocity, creator |
| `tele` | a frame that moved beyond its velocity | from, to |
| `mark`, `note`, `end` | | |

Units: positions are in mPixel (512 = 1 logical px), velocity in client units
(131.072 = 1 lpx/s), acceleration in units/ms, and time in ms on the client's
own sub-world clock.

## Options (`[plugin_movement_capture]` in config.ini)

`record` · `output_dir` · `zones` (blank = every room) · `idle_close_s` 180 ·
`keepalive_ms` 1000 · `loadout_ms` 250 (how often gear and pages are re-read,
on the client clock) · `track_ms` 1500 · `near_action_ms` 600 ·
`near_action_lpx` 400 · `tele_slack_lpx` 24 · `max_mb` 400 · `mark_key` (F7) ·
`compress` · `analyze` · `analyze_missing` · `indicator` and its colours.

## Offline

```sh
python movement_capture.py movement_captures/move_20260924_201500.jsonl.gz
python movement_capture.py --aggregate movement_captures/*.digest.json
```

It runs on plain Python 3.6+, and was checked under SBPE's own PyPy 3.6.9.
A recording the game stopped writing partway still analyses everything up to
the cut.

## The harness

```sh
<venv>/python harness/movement_capture_test.py  movement_capture.py   # 113 checks
<venv>/python harness/movement_capture_edges.py movement_capture.py   # 15 checks
```

`harness/movement_world.py` is a fake client whose character moves by
**invented** rules: walk acceleration 40, air 15, jump cut ×0.55, gravity 80
rather than 86, and made-up shell tables and Special speeds. A check therefore
cannot pass by echoing a real constant; it has to measure. Every figure above
is checked against the simulation's own truth: steady speed, ramp, stop,
every takeoff's apex, the launch, the cut, gravity, the air jump, air
control, the fall cap, every Special's class, item, direction,
ground-or-air, throw and travel, the teleport, the page text, and each
loadout's StatVals, tables, maps, items and modifiers. The edge-case test
covers `record = no`, the `zones` filter, travel between rooms mid-recording,
SBPE live reload, the ±2²⁹ hide shift other plugins use, and a truncated
file.

`harness/mem.py` used `ffi.dlopen(None)`, which Windows Python 3 refuses. It
now opens `msvcrt` there instead; only enum constants are read through it.
Every harness in this folder runs on Windows now (`blast_capture_test.py`
156/156 re-checked).

## Still open

- **The Blast's throw per item.** The capture confirms the decompiled
  `speed × 768/5` / `speed × 512/5`, but the Godot Blasts still use their
  fitted per-item numbers. `blast_capture.py` is the tool for that pass.
- **A full, held ground jump** was never recorded (every ground jump in these
  files was released early), so the apex-based launch is unmeasured. The
  first-frame launch is exact on 127 takeoffs, so this is a cross-check only.
- **Whether the down-warp bounce keeps the dive's speed.** It launched at
  about -52000 against a 56529 dive. Nothing in the build was changed for it
  beyond lifting the rise cap.
