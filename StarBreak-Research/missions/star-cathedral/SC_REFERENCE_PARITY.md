# SC bullets and platform layouts — 2026-10-15

> 2026-11-09: a solo no-hit video corrects three things in the C++ kernel's
> boss (phase 4 → 5 gate, phase-5 rumble, first spout/bomb wave); see
> [SC_BOSS_VIDEO_2026-11-09.md](SC_BOSS_VIDEO_2026-11-09.md).

The production Godot SC fight now takes its projectile lanes, layout snapshots,
and layout probabilities from `yosukira/starbreak-singleplayer`, MIT, commit
`13ee4aa59ec43a409557e047a30f8fda306ac6cf`. This replaces the older nine-capture
approximations for these parts of the fight. It applies to **both `sc` and
`sc_boss_elite`**. The existing fixed boss position and user-corrected projectile
damage rule remain: 20 base damage, 25 in Elite.

The source was inspected and executed locally. No native client, SBPE plugin,
visible game window, or screen automation was started for this work.

## Source findings

Relevant files in the reference repository:

- `localserver/maps/sc_boss/session.py`: `UNLIMITED_SHOTS`, `BLOCKED_SHOTS`,
  `_profile_actor`, `_plan_rshot_recall`, `_slot_plan`, `_match_slot_pieces`,
  `_orbit_targets`, `_plinko_step`, `_bomb_step`, `_bits_step`, `_loop_fine`.
- `localserver/maps/sc_boss/motion.py`: analytic native MOVE evaluation.
- `localserver/maps/sc_boss/collision.py`: whole-rectangle sweep and surface snap.
- `localserver/maps/sc_boss/plinko.py`: peg balancing and low-energy rolling.
- `localserver/maps/sc_boss/choreography.py`: snapshot selection, attack timing,
  same-side ladder retraction, synthesized left Nova rotation.
- `localserver/maps/sc_boss/difficulty.py` and `sc_boss_elite/scene.py`:
  Elite motion conversion and complete Nova launch/bloom/ring groups.
- `maps/sc_boss/{entities,programs,templates}.json`: probabilities and native
  payloads. The imported data retains its MIT notice in
  `game/data/world/sc_reference/SOURCE.LICENSE.txt`.

### Projectile behavior

Only squid/eye shots and yellow lob shots block on **solid** terrain; they have
0.15 seconds of spawn grace. One-way fragments do not stop them. Returning shots,
Nova launch shots, and Nova bloom/ring shots pass through terrain. This differs
from the former Godot rule that stopped every orb on the opening ledge.

Lob and returning-shot motion now follows the native command lanes instead of
independently drawn approximations and perpetual player homing. Returning shots
use the source's recorded recall, or its weighted dwell, outbound extension,
return duration, and formation-window cutoff. Equal-time recorded and synthetic
events retain their source order.

Plinko balls start from the source's sampled horizontal speed and fixed initial
downward speed. Gravity is 340000 mp/s² (664.0625 logical pixels/s²), with a
180000 mp/s fall-speed cap. Vertical rebound is 0.625 and side rebound is 0.8.
Low-energy balls roll toward an open edge, including across touching pegs. They
ride moving support and only collide with one-way pegs from above. Their former
12.5-second lifetime is removed, as in the reference.

Nova attacks include the native launch, short bloom, and all 128 ring particles
per burst; there are 130 objects including the launch. Positions, packet timings,
animation changes and lifetimes come from the payload. The source's synthesized
left-hand Nova rotation is applied before export.

Bombs use the native hold/shake command and the source's capped fall law
(`yaccel=87`, `maxyvel=48000` in wire units). The four recorded bomb columns are
emitted together on the source's 8.7-second cadence and 0.56-second delay.
Each impact produces exactly eight fragments with the source velocity range,
edge-facing rule, acceleration and cap. Fragments land on platform tops, enter
pose 4 and remain until their 1.5-second lifetime ends; they do not bounce.

### Elite behavior

Both difficulties use the same layout policy and geometry. Elite shot profiles
are exported by executing the reference's actual `actor_profile`, including the
special returning-shot time conversion that preserves its dwell. The Godot
runtime does **not** multiply those already-converted lanes by 1.2 again.
Plinko physics instead uses a dilated integration step, once.

Elite Nova payloads are exported by executing the reference's `nova_payload`.
This increases launch cadence while keeping complete launch/bloom/four-ring
groups inside the same platform window. Across the imported Nova variants,
there are 87 normal bursts and 101 Elite bursts. Bomb hold/shake times stay
unchanged while the fall law receives the source's rounded Elite conversion.

### Layouts and probabilities

There are **48 selectable native payload snapshots**, plus the separate upper
bar formed after the second shatter. The previous random cloud generators are
replaced for these formations. Snapshot selection uses the source's own
`snapshot_geometry` function; Plinko chooses the widest of its four candidate
snapshots. Current fragments are matched to donor positions in angle order, with
nearest-angle reuse when there are more current pieces. The source's peg-board
balancing prevents surplus Plinko pegs from stacking on one side. The board uses
the exact template head centre rather than its rounded historical measurement.

The newly available choices include bottom Nova and ladder at the second
right-side stop. Nova is no longer gated to phases 3 and 4. A Nova has 1/2/3
circles with probabilities **50%/35%/15%**. Radius, centre and period are taken
from the chosen native payload; a single circle has the source's minimum radius.

Effective weights, after filtering out missing payloads, are:

| Stop | Triangle | Ladder | Plinko | Normal upper bar | Nova |
|---|---:|---:|---:|---:|---:|
| Opening upper bar | — | — | — | 1 | — |
| First right | 19/28 | 9/28 | — | — | — |
| Bottom | — | 6/29 | 16/29 | — | 7/29 |
| Left | 17/29 | 7/29 | — | — | 5/29 |
| Top | — | 4/29 | — | 13/29 | 12/29 |
| Second right | 8/29 | 7/29 | — | — | 14/29 |

The raw source table lists first-right Nova with weight 1/29, but ships no
payload for it. Its `_slot_plan` filters it out; copying that behavior gives the
19/28 and 9/28 weights above. Each available payload within a mode is equally
likely. The initial coarse circuit retains the first-right policy on another
coarse lap. After the second shatter, the fine circuit follows the source's
R/D/L/U loop and uses the second-right policy for R. It does not replay another
coarse side split on each fine lap.

`fine-directions.json` also contains an old left-side snapshot. The current
reference's `_fine_left_segment` is not called by its fine loop, so it was not
invented as another weighted choice.

## Implementation and regeneration

Runtime changes are confined to the SC fight, shot and platform scripts, plus
`sc_reference.gd`, `sc_reference_motion.gd`, `sc_shot_physics.gd` and the gzip data
bank. The existing export plugin recursively packages that bank for friends;
the source checkout and reference executable are not runtime dependencies.

Regenerate data and independent fixtures with:

```powershell
python research/tools/r4port/export_sc_reference.py --source C:/path/to/starbreak-singleplayer
```

The output bank is `game/data/world/sc_reference/patterns.json.gz`, containing
20142 normal/Elite profiles. Uncompressed JSON SHA-256:
`88d88fac6249371c7a150058d085f99057ff027110b5770d82a43401d2bd5882`.
The data is deterministic; gzip timestamps are fixed to zero.

The exporter also executes the Python implementation to generate independent
test fixtures for 19996 motion lanes, 1500 rectangle sweeps, 15 rolling cases,
10 stateful normal/Elite Plinko simulations and 98 full layout assignments
(all 49 arrangements at 75 and 140 current fragments). The test does not derive
its expected results from the Godot implementation.

## Verification

Run with Godot 4.7, headless, `--no-persistence --fixed-fps 60`:

- `res://tools/sc_reference_verify.tscn`: source trajectory/physics/layout parity,
  30000 layout draws per stop, ring probabilities, complete normal/Elite Nova
  bursts, actual formations, bomb impacts and settled fragments.
- `res://tools/sc_reference_game_verify.tscn`: actual normal and Elite `Room`
  initialization, formations/attacks, complete five-phase fights, finite platform
  paths, shot sound decoding and room cleanup. Also runnable from a Windows PCK
  in a directory without `project.godot`.
- `res://tools/sc_enemy_damage_check.tscn`: retained 20-base-damage rule, player
  contact, shield behavior and the reference terrain pass/block rules.
- `res://tools/sc_room_verify.tscn`: room geometry, entry, boss binding and cleanup.

The older `SC_BOSS_MEASURED.md` and nine-capture formation-generator tests remain
historical evidence. Their old phase-gated Nova, eight-run probabilities and
restitution guesses no longer define the new runtime behavior.

Final results on 2026-10-15:

- Source parity: **248625/248625 checks passed**. Largest native motion error
  was 0.000244617 logical pixel (Godot's float Vector2 precision).
- Standalone Windows PCK: **1291/1291 checks passed**, including complete
  normal and Elite five-phase fights and all supported mode integrations.
- SC room regression: **25/25 passed**.
- SC enemy damage/contact/terrain regression: **PASS**.
- Windows PCK export completed without script/parse errors. The pack ran from
  `builds/verification`, without a project directory or external source checkout.

Logs are in `builds/verification/sc-reference.log`, `sc-packed-game.log`,
`sc-room.log`, `sc-damage.log` and `sc-export-pack.log`. Verification pack:
`builds/verification/sc-reference.pck`. These are generated local artifacts.

During export, two missing local type annotations in the existing temporary city
comparison helper (`game/tools/_tmp_city_old.gd`) prevented its dependent test
scene from compiling. They were made explicit `Dictionary` annotations; this
does not change the city mission implementation.

## Follow-up corrections — 2026-10-15

The first source-layout port shortened the opening gathering by about 5.5 s.
The user explicitly required its previous timing. The opening bar therefore
keeps the earlier random gather assignment, and attack lead times keep
`SCArena.STAGE_ATTACK.first`. With seed 62014, both the original controller and
the corrected controller first fire DSHOT at 72.9 s (gathering finishes at
72.6333 s). Later native layout probabilities and projectile motion remain.

WorldObject and the native client default missing POSE to **1**, rather than
state index 0. BPB pose selection now uses ClientAnim, and pose time wraps at
the clip duration before seeking. This fixes the returning-shot animation
freezing at its apex. Eye/squid SSHOT uses native firing animation 5 for 528 ms,
then pose 1; charging uses looping animation 1. Its actual rendered bounds at
the final sampled flight frame are 20.79 × 20.25 logical pixels, with the native
10 × 10 object rectangle. No arbitrary texture enlargement was added.

Bullet art now uses the native bottom-center anchor (center for rotating
objects), rather than centering the currently visible artwork. Mouth shots
use the displayed head's active authored pink mouth box; eye shots use the
displayed eye sprites. Nova launch, bloom and ring objects retain one shared
translation, keyed by the source's nova group ID. Native motion stays intact
under that translation. Squids fire from their source object center.

At defeat, the reference removes eyes and stops pending attacks/spouts. The
head and body play their authored ganim 60 destruction states: 1254 ms and
2508 ms. Each sprite hides at its own animation's end; boss collision, enemy
targeting and health text stop immediately, and the exit portal remains.

Follow-up checks passed: **771/771** native WorldObject/BPB frame, dimension,
anchor, origin and defeat checks; **248625/248625** source parity checks;
**1291/1291** standalone Windows PCK checks, including both complete fights.
Logs: `builds/verification/sc-visual.log`, `sc-reference-current.log`,
`sc-packed-current.log` and `sc-timing-probe.log`.

### Boss impact sound — 2026-10-15

Reference `maps/sc_boss/templates.json`, object 6 (`scboss.bosshead`), supplies
`soundprefix: "scboss.boss"`. The object-hit suffix is `hit`, resolving to the
existing `scboss/bosshit.ogg`. The standalone Godot SC boss bypasses WorldHost's
generic sound-prefix handler, so its damage handler was missing this cue.
Accepted positive-damage hits now play that exact clip and enqueue it through
`Net.world_sound` for multiplayer guests. This applies to normal and Elite SC;
zero-damage requests and hits after defeat remain silent.

The reference's `localserver/maps/sc_boss/session.py:1684` assigns active squids
`SOUNDPREFIX='scboss.summons'`. The supplied SC sound set has no corresponding
`summonshit.ogg` or `summonsdeath.ogg`; its `sshot.ogg` is the projectile firing
cue. No substitute squid hit/death sound was invented.

`res://tools/sc_hit_sound_verify.tscn` passed **16/16** checks: decoded cue,
one play per accepted hit, unchanged normal/Elite armor damage, guest sound
queue, zero-damage/defeat guards, unchanged squid-hit audio and no missing audio
requests. Log: `builds/verification/sc-hit-sound.log`.

Concurrent multiplayer work introduced a temporary parse error during export.
The release was therefore rebuilt from `c7cba4a4` plus this sound fix in ignored
`builds/verification/sc-hit-release`, preserving the other task's edits. The
isolated source also passed 16/16 (`sc-hit-isolated.log`).

## Novas twice as likely in SC, four times in Elite SC — 2026-11-18

USER-REQUESTED 2026-11-18: "make novas in sc 2x more likely, and 4x more
likely in esc". A deliberate departure from the measured stop weights (the
29-run `slot_mix` in `maps/sc_boss/entities.json`): at each stop of the
boss's circuit the nova's weight is multiplied by 2 in the Star Cathedral and
by 4 in the Elite Star Cathedral, against the other shapes at that stop. A
literal 2x/4x probability cannot be had where the nova is already 41-48%, so
the weight is what scales. The opening right stop (slot 1) has no nova
payload and still never rolls one; the opening bar (slot 0) is unchanged.

- Native kernel (sc_run@boss and esc_run@boss): `native/src/fullrun_sc_boss.cpp`
  `NOVA_ODDS` / `ELITE_NOVA_ODDS`, applied in `slot_plan()` through the
  session's `elite` flag. `BARSTEAK_SC_COURSE_TRACE=1` now also prints
  `SC_SLOT_TRACE` per stop (elite flag, effective weights, roll).
- Godot fallback arena (sc_boss_elite, used only when esc_run is not built):
  `SCReference.draw_shape(..., nova_odds)`, passed 4 in Elite and 2 otherwise
  by `SCFight._draw_shape`. `tools/sc_reference_verify` keeps odds 1 (it
  checks the reference distribution).

Nova share per stop (slot: measured -> SC -> Elite SC). 20,000 draws per
cell through `draw_shape`, expected value in brackets:

| Stop | Reference | SC (x2) | Elite SC (x4) |
|---|---|---|---|
| 2 (down) | 24.4% [24.1] | 39.4% [38.9] | 55.2% [56.0] |
| 3 (left) | 17.1% [17.2] | 29.2% [29.4] | 45.3% [45.5] |
| 4 (up) | 41.4% [41.4] | 58.8% [58.5] | 74.0% [73.8] |
| 5 (right, fine cycle) | 48.2% [48.3] | 64.8% [65.1] | 78.6% [78.9] |

VERIFIED 2026-11-18. In live kernel fights the `SC_SLOT_TRACE` weights were
nova x2 in sc_run's boss (`elite=0`, slot 5: 0.966 against 0.276/0.241) and
x4 in esc_run's (`elite=1`, slot 5: 1.931). `esc_run_verify` 108/108,
`sc_run_native_game_verify` 18/18, `sc_reference_verify` 248625/248625,
`sc_native_verify` 2/2 (sc and sc_boss_elite identical native and script),
boot check 0 script errors.
`full_run_native_verify --maps=sc_run` now differs from the recorded worker
from the boss room's first slot roll on (`step boss`, reply 8992 / 80092),
by design; the same build with both odds set to 1 gives 9061 and 109861
identical replies.
