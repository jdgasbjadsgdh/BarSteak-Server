# Blast capture — the SBPE plugin that records how a Blast works

`research/tools/sbpe/blast_capture.py` is an SBPE plugin that reads the live
client while you cast a Blast and writes down everything the Forceful Blast /
Fireform fix needs: **how far and how high each cast throws the caster, every
Explosion touch rectangle on every frame, the caster's animation, and
every texture the blast draws.** It is read-only (it never writes game memory)
and records any Special of item class `BOMBJUMP`: the starter Blast, Forceful
Blast, Fireform, and the rest of the family.

It is installed at `~/Downloads/sbpe-windows-1.7.0/plugins/blast_capture.py`
and mirrored here; keep the two identical (`cmp` them after editing either).

## Using it

1. Nothing to configure. Optional: set `hide_effects = no` under
   `[plugin_noise]` for the capture — that setting silences the client's effect
   animations (hit sparks), which this plugin also records.
2. Equip the Blast. Cast. The bottom-right corner shows
   `BLAST REC cast 8` (red) while a cast is recorded and
   `BLAST cap: 8 casts | last down ground: apex 101.2, dx 0.0 lpx` (grey) when it
   is ready for the next one.
3. What to cast, for **each** Blast (Forceful, Fireform, and the plain Blast if
   there is one — it calibrates the rest):
   - standing still on flat open ground: **Shift+Down ×3** (throws you up)
   - standing still: **Shift+Left ×3**, **Shift+Right ×3**
   - jump, and near the top: **Shift+Up ×2** (throws you down), **Shift+Left ×2**,
     **Shift+Right ×2**, **Shift+Down ×2**
   - one of each direction **into a training dummy** (damage and boxes)

   **Tap** the arrow (press and release) and wait for the grey indicator before
   the next cast.
4. 30 s after the last cast (or on leaving the game) it writes, in
   `<sbpe>/blast_captures/`:

| file | |
|---|---|
| `blast_<date>_<time>.jsonl.gz` | everything, raw: one JSON record per line |
| `.summary.txt` | **read this** — every cast, then item × direction × ground/air averaged |
| `.digest.json` | the same, for tools |
| `.textures.json` + `textures/` | every sprite rectangle the blast drew, cut out of the game's own pages, with each page's SHA-256 |

Send the `.summary.txt` (small) and, when asked, the `.jsonl.gz`.

Offline, with plain Python 3.6+ and no game:

```bash
python3 research/tools/sbpe/blast_capture.py blast_captures/blast_20260923_201500.jsonl.gz
python3 research/tools/sbpe/blast_capture.py --aggregate blast_captures/*.digest.json
```

## Supplied live captures and the Godot fit (2026-09-24)

The user supplied `~/Downloads/blast_captures/blast_20260923_231056.jsonl.gz`
(29 casts) and `blast_20260923_231222.jsonl.gz` (23 casts). The plugin's offline
analyser now produces version 1.1.0 digests with `touch_rect_path` for **every
Explosion on every sampled frame**: 10,863 rectangle samples in the first
capture and 10,117 in the second. The four `base.m0.*.png` pages used by the
effects have SHA-256 hashes identical to the bundled Godot atlas pages.

| Captured rule | Result |
|---|---|
| Both items' BombJump throw stat | `speed=200`; plain cast has 3 explosions |
| Grounded down cast | 116.87–116.89 logical px apex in two clean Fireform casts; Godot uses 386 logical px/s for a 116.82 px apex |
| Grounded side cast | 234.375 logical px/s away, 156.25 px/s upward; about 18.8 px hop and 109–111 px travel on clean casts |
| Emit instant | 66 ms into Wildfire states 19–22, at `POINT_EMIT` positions from the caster's location then |
| Plain Fireform | 3 moving 30 × 30 logical px `Explosion` rectangles, `ffblastx` |
| Captured Forceful form 2 | 5 invisible moving `MultiExplosion`s, each spawning 3 moving 25 × 25 logical px rectangles at 0, >100, >200 ms; `fblastx` |
| Both projectile speeds and lives | 97.65625 logical px/s, 500 ms damage lifetime per `Explosion`; 528 ms authored texture clip |

The user's play correction governs the upward cast: on the ground it remains
stationary; in the air it throws down with the same launch magnitude the down
cast uses to throw up. If it lands during the 462 ms action, the remaining pose
plays as grounded-up and movement stays locked until it finishes. Shift+Up and
Space on the same frame starts the blast rather than a jump.

Godot draws the exact authored `fblastx` / `ffblastx` clips over the world and
below the player. Damage numbers appear over the clips at the intersection of
the specific Explosion rectangle and the target hurtbox.

## What the client does — DECOMPILED, and what the capture checks

All of this is from `mvmmoclient.exe.c` (function names below) and
`cdefs/generated.h`. The plugin records every one of these values as the client
actually ran them, so none of it has to be taken on trust.

**The input.** `PlayerCharacter::doInput` turns an arrow press into a DASH bit
only when Shift is **already** held (`this->total_ & 0x200` before `total_` is
updated): right `0x800`, left `0x400`, up `0x1000`, down `0x2000`. With no action
running, that calls the Special's `doUse`.

**`BombJump::doUse(hit)`**:

- **Anim:** side casts play ganim 69 `special`, up casts 76 `specialup`, down
  casts 77 `specialdown`, looked up in the caster's own rig.
- **Objects:** `numsubs + numSubsBoost` of them. A plain item makes
  `Explosion`s; a **Trisected** item makes `MultiExplosion`s instead. The
  supplied captures have a plain Fireform and a five-blast Trisected Forceful.
- **Explosion** (`Explosion::Explosion`, fields from `ItemObjDescription` obj[0]):
  size `w × h` client px, `lifetime + lifetimeBoost`, vid, `speed = obj.speed << 8`,
  `jitter = obj.jitter`, `angleJitter = obj.angle`, `useMoveFacing`.
  `Explosion::onCreate` moves the centre by `nextBetween(0, jitter) − jitter/2`
  client px on x, then on y; `Explosion::setMovement` turns the heading by
  `next() % angleJitter − angleJitter/2` degrees. Both rolls come from a fresh
  `PRNG{w=0x24bcce84, x=objId, y=0x159a55e5, z=0x1f123bb5}` (xorshift128,
  `PRNG::next`), so they are **reproducible from the object id**. The plugin
  replays them.
- **MultiExplosion** (`MultiExplosion::doExplosion`, `internalUpdate`): 3
  Explosions (`num 3`, `interval 100` ms). The first fires on creation. The
  parent then moves, and fires the next each time more than 100 ms has built
  up. Each child is placed at `(cos, sin)(i·120 + offsetAngle) × ¾·w` from the
  parent's centre, with `offsetAngle = next() % 120` from the parent's own
  objId. The parent dies in the update that fires its third child. **This is
  the likely reading of the old hitbox capture's "~700 ms per cast, 8–9 boxes
  alive against four".**
- **Placement** (`AttackAction::doEmits`, `WorldObject::setEmitPosition`):
  object *i* goes to emit point `i % 5`; the last `n % 5` objects instead use
  `numSubsEmitPoints[(n−1) % 5][i % 5]`, a 5×5 table the plugin reads from memory. A
  point fires once the anim reaches its time. The object is centred on the
  caster's `POINT_EMIT` point: x from the caster's centre (mirrored when facing
  left), y from its feet, in client px. The emit comes **before** the caster
  moves that update (`ClientObject::internalUpdate`: action, then move).
- **THE THROW** comes from `ItemDescription.speed` — not the explosion's speed:

| cast | yVel (units) | x | |
|---|---|---|---|
| down `0x2000` | `−speed·256` | 0 | thrown up |
| up `0x1000` | `+speed·256` | 0 | thrown down; `canTransToGround` |
| right / left | `−speed·512/5` | `BombJumpAction.moveXVel = ∓speed·768/5` | thrown away from the blast |

  So the **force changes with direction in fixed proportions**: vertical
  1 : side-x 0.6 : side-y 0.4, all from one number. (131.072 units = 1 lpx/s.)
  `BombJumpAction::allowAirMovement` is false: no air control while it runs.
- **Damage rectangles:** The live `fblastx` and `ffblastx` rigs have no
  `BOX_HIT` track. Their damaging `Explosion` objects still hit through
  `NativeObject::playerIsHit` / `MapInfo::getTouching`, which tests each
  object's `Properties` rectangle against the target's vulnerability boxes.
  That rectangle is 25 × 25 logical px for the captured Forceful and 30 × 30
  for Fireform. `touch_rect_path` stores its position and size on every sampled
  frame. `box_timeline` separately reports authored rig boxes; its
  `pose`/`none` entry does not mean no Explosion damage.
- **Damage roll** (`DamageGenerator::next`):
  `d100 = min100 + (diff100 > 1 ? rand % (diff100+99) : 0)`, damage `d100 / 100`,
  crit when `rand % 10000 < critChance`.
- **World stepping** (`ClientWorld::addTimePasses`): the client advances in
  `TimePasses` of **10–40 ms** taken from real frame time. That is why this
  plugin avoids slowing frames — see below.

The older video fit estimated 362 lpx/s vertically and 270/175 lpx/s for side
casts. The live capture supersedes those estimates. The Godot exotic settings
above reproduce its measured apex and side vector; the starter Blast retains
its existing controller values.

## What it records

| record `k` | what |
|---|---|
| `hdr` | versions, units, symbol status, `numSubsEmitPoints`, TextureManager status, other plugins' draw-affecting settings, the client's debug-draw flags |
| `item` | the Blast: every `ItemDescription` field (`speed`, `numsubs`, `cooldown`, `obj[]`), every `Item` boost and flag, its stat boosts (the modifiers) |
| `char` | the caster's class, stats, gravityAccel, air blasts |
| `cast` | one per cast: the action (`BombJumpAction`: anim, `moveXVel`, emits still pending), direction, the caster before and at the cast, held input bits |
| `f` | every frame of a cast window: the caster (position, velocity, `moveXVel`, what it stands on, pose, facing, anim, action, air blasts), every tracked object (position, size, anim + anim time, lifetime, velocity), authored `getBoxes` output, the caster's own boxes, the camera. The digest adds each Explosion's per-frame `touch_rect_path` from these object snapshots. |
| `spawn` / `chg` / `mv` / `gone` / `untracked` | each object the cast made: all Properties, class fields (`Explosion`: speed/jitter/angleJitter/damage; `MultiExplosion`: num/interval/angle/offsetAngle ...), motion, the replayed rolls |
| `rig` | authored boxes and points of the explosion's, the caster's and any target's animations |
| `vis` / `anm` / `tex` / `vis_anims` / `vid` | the renderer's own Visual, Animation frames (page, source rect, size, offset, angle, opacity, **blend**, flips) and texture packs (page handles → page files) |
| `draws` | per frame of a draw-captured cast: every `XDL_DrawTexture` call near the cast (page, source, destination, rotation, pivot, flip, colour/alpha, blend) |
| `fx` | the client's effect animations that started during a cast |
| `dmg` / `target` / `hitnum` | who each explosion hit and when, the target's box, the damage numbers |
| `cast_end` / `end` | window and recording ends |

**What the summary works out, per cast:** the caster's path every 50 ms, apex,
landing, the carry and its duration, the launch speed fitted to the flight (and
gravity, as a check against 656.13), air blasts used; the caster's anims (with
the anim time and playback rate, which sprite frame shows when, pose and facing
over time, its own boxes, the sprites drawn for it); every object's birth point
from the cast origin, **checked against the rig's emit point** (with the
residual); for every Explosion, **which MultiExplosion made it, checked against
the ring geometry**; each object's size, velocity, heading, life, damage range,
and its **touch rectangles on every sampled frame**, plus any authored rig-box timeline; which draw calls drew each
explosion; frame steps. Then everything averaged by item × direction ×
ground/air.

## Measurement hygiene

- **The throw is measured on undisturbed casts.** The draw capture is a Python
  hook on every `XDL_DrawTexture`, and a slower frame means a longer
  `TimePasses` step. So it runs only on the **first** cast of each item ×
  direction × ground/air (`draw_casts_per_kind = 1`), and every cast reports its
  client steps and frame wall times. Compare a draw-captured cast with a clean
  one of the same kind to see what the hook cost.
- **Stills are off** (`stills = no`). Each screenshot stalls a frame; the draw
  calls already say exactly what was drawn.
- It never arms its hook in a frame where another recorder's tap
  (`sc_boss_recorder`, `hive_recorder`) is armed.

## The two symbols it looks up

The loader passes plugins a fixed list of symbols. Two more are needed:
`TextureManager::get()::tm` (the vid → Visual table the renderer draws objects
from) and `numSubsEmitPoints`. On first run the plugin runs SBPE's own
`symquery --list` on the game exe, as `loader.py` does, on a background thread.
It caches the answer in `blast_captures/symbols_cache.json`, keyed by the exe's
size and date.

- The TextureManager is **validated before use**: the textures vector must look
  like one, the first pack name must be printable, and the visuals count must be
  sane. A bad address is rejected, not walked.
- If either symbol is missing, the corner says `(no visuals)` and everything
  else is still recorded. Frame data, boxes, rigs and draw calls do not depend on
  it.
- Manual override: `symbols = texture_manager=0x... emit_points=0x...` in
  `[plugin_blast_capture]`. The cache lists near-miss names under `candidates`.

## Options (`[plugin_blast_capture]`)

`record`, `output_dir`, `preroll_ms 300`, `tail_ms 400`, `max_cast_s 8`,
`idle_close_s 30`, `track_all_new_objects yes`, `draw_capture yes`,
`draw_casts_per_kind 1`, `max_draw_frames_per_cast 150`, `draw_focus_pad 96`,
`visuals yes`, `resolve_symbols yes`, `symbols`, `texture_crops yes`,
`texture_dir` (blank: `<game>/data/texture`), `stills no`, `still_ms`,
`still_pad`, `max_stills`, `hit_numbers yes`, `record_fx yes`, `compress yes`,
`analyze yes`, `analyze_missing yes`, and the indicator's size, font, position
(`indicator_y 56` sits above the SC and UI capture lines) and colours.

## Tests

The game runs only on Windows, so the plugin is exercised against a fake client
built from SBPE's own cdefs. `harness/blast_world.py` casts Blasts the way
`BombJump::doUse` does: emit points, the `numSubsEmitPoints` plan, Trisected
MultiExplosions, objId-seeded jitter, the throw from `ItemDescription.speed`,
rig boxes that change mid-life, a training dummy, a hit spark, a
TextureManager, and draw calls. All its numbers are invented, so a check cannot
pass by echoing the recreation's constants.

```bash
python3 -m venv <venv> && <venv>/bin/pip install cffi pillow
cd research/tools/sbpe/harness
<venv>/bin/python blast_capture_test.py  ../blast_capture.py   # 152 checks
<venv>/bin/python blast_capture_edges.py ../blast_capture.py   # 20 checks
```

What the harness does not prove: the real symquery output format (the parser
takes both demangled forms and the mangled one), and 32-bit pointer width (the
readers are the SC recorder's, which already run on the real client).
