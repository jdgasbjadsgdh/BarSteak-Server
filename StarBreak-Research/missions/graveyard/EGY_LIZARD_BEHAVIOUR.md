# Elite Graveyard lizards — the complete behaviour spec

Written 2026-09-28 from every `egy_ai_capture` log in the repo. This is the
document to implement from. Every number carries a label:

- **MEASURED** — read off the recordings; the script that reproduces it is
  named, with its sample size.
- **DERIVED** — computed from measured values by a stated rule.
- **USER-STATED** — the user's description.
- **DEVLOG** — StarBreak's own developer blog (below).
- **UNRESOLVED** — not settled by the data; say so, do not guess.

The raw research log, with every intermediate result and the wrong turns, is
[`EGY_LIZARD_NOTES.md`](EGY_LIZARD_NOTES.md). The fight around the lizards
(ship, turrets, bays, drops, projectiles) is in
[`EGY_BOSS_MEASURED.md`](EGY_BOSS_MEASURED.md); this file does not repeat it
except where a lizard touches it.

---

## 0. Sources and how to reproduce

### 0.1 The data

Three folders of fighter-side captures (`egy_ai_capture.py`, all plugin
1.0.0 — no file has ammo rows):

| folder | recorded | what is in it |
| --- | --- | --- |
| `research/egy_ai_20260926/egy ai/` | 2026-09-25 | 5 boss visits (2 solo: 210531, 213450), 39 preboss |
| `research/eGY/` | 2026-09-27 22:19..22:31 | 10 files; **222222 holds 205.6 s of preboss and then a 251.3 s solo BOSS fight**; 223118 is gzip-truncated |
| `research/egy_ai_logs/` | 2026-09-27 21:22..21:45 | 33 files; **three solo boss fights**: `egy_ai_boss_20260927_213642` (266.9 s), and two inside files named preboss: `…_212912` (220.2 s) and `…_214538` (290.2 s) |

Totals (elite rooms, solo = no ally in the room at any moment): **six solo
boss fights (~27 min)** and **44 solo preboss rooms**. Five preboss rooms are
the regular (non-elite) Graveyard (half-strength lizards, §1.3) and are left
out of every number here.

**Two traps in the files** (both handled by `egy_lz_lib.py`):

1. A file can hold several rooms. The server clock `t` restarts at 0 in each;
   the new room's rows begin **before** its `room` row; and a change between
   two rooms of the same kind writes no `room` row at all. Split at the clock
   reset. The header (and the file name) names only the first room.
2. A crash leaves a truncated gzip; read it with `zlib.decompressobj`.

### 0.2 The scripts (`research/tools/egy_analysis/`)

| script | what it answers |
| --- | --- |
| `egy_lz_lib.py` | loader: splits rooms, reads cut files, caches; terrain model incl. the ship's relative ledges; 50 ms samples |
| `egy_lz_inventory.py` | every room in every file, allies, lizards |
| `egy_lz_catalog.py` | poses, clips (animid → clip state, length), orders per variant |
| `egy_lz_physics.py`, `egy_lz_jumps.py` | speeds, gravity, fall cap, jump fits |
| `egy_lz_vjumps.py`, `egy_lz_jumprule.py` | voluntary jumps and when they happen |
| `egy_lz_moves.py`, `egy_lz_markov.py`, `egy_lz_bouts2.py` | movement shares, per-tick state machine |
| `egy_lz_pace.py`, `egy_lz_edges.py` | pacing reversals, ledge ends |
| `egy_lz_crouch.py` | the three kinds of crouch |
| `egy_lz_attacks.py`, `egy_lz_aim.py`, `egy_lz_hazard.py`, `egy_lz_hazard1d.py` | clips, shot frames, aim, per-tick attack chance |
| `egy_lz_aggro.py` … `egy_lz_aggro4.py` | waking up |
| `egy_lz_hits.py` | damage and death |
| `egy_lz_timeline.py SEG ID` | one lizard's life, readable |
| `egy_lz_wallclimb.py [--timing] [--fit] [--replay] [--walls]` | every wall climb: trigger, speed, cap, let-go rule, spring, cling; the game's rule replayed (§7.1) |
| `egy_ai_rider_bouts.py [--turns]` | riders with the target below, in world direction (a run across the target is one bout); turn gaps (the jitter test); with `--turns`, where on the ledge span each turn happened (§6.4) |
| `egy_opening_extract.py CAPTURE SECONDS` | a recorded opening as a scenario for `game/tools/egy_opening_replay.tscn` (§12) |

Run any of them with no arguments from that folder (the data paths are
built in; `--solo` restricts to solo rooms). The first run builds a cache in
`/tmp/egy_lz_cache` (~1.5 min); a full pass over the samples takes minutes.

### 0.3 The devlog (DEVLOG)

Crunchy Games, *Building Levels Pt. 1 – Creating Enemies* (2015-07-16),
section B saved verbatim at
[`references/crunchy_devlog_creating_enemies.md`](references/crunchy_devlog_creating_enemies.md).
What it says about these enemies:

- Enemy AI is **Lua finite state machines**. A machine is in one state; it
  moves to another when prerequisites are met. Transitions use: **time in the
  current state; proximity to the player(s); proximity of other enemies;
  proximity and configuration of terrain; remaining health; time between
  events.**
- An enemy can run **several machines serially — e.g. one for movement and
  one for attacks.**
- A machine can be **put to sleep for a set time**; when it wakes it is in
  the proper next state.
- A **patroller** patrols its platform, attacks a player within a range at a
  set frequency, and **turns around when it bumps a wall or faces a ledge
  edge**.
- The Trooper (underground base) **won't turn hostile until it faces its
  target**.
- "Over a dozen different types of Scavenger enemies in the Graveyard are
  specified using only three different types of state machines: **one for
  melee Scavengers, one for cover Scavengers and one for patrolling
  Scavengers.**"

**Which Scavenger runs which machine** (MEASURED signatures,
`egy_lz_machines.py`; the notes §14). The Graveyard's Scavengers are the ten
lizards of §1 plus the two mechs (hulk.*scavenger*loader, eloader) — "over a
dozen" with the berserker forms — so the mechs share the three machines too:

| machine | variants | signature |
| --- | --- | --- |
| **melee** | shredder, shredderE, berserkers | stand a FIXED 0.25..0.27 s → one 0.10 s step → run → strike / leap / wall climb |
| **cover** | gunman, commando, missiler, shotgunner, rpg (wallers?) | stands of ONE tick between long runs (q50 4.2 s); chase, pace, climb ledges, crouch 0.65 s, fire at range, rooted for the cooldown |
| **patrolling** | engineer, scavengerloader, eloader | walk-dominant (the engineer backs away); a mech never hurt walks on and stands only to attack, and from its first hurt runs the CROUCH-AND-DASH cycle: a 1.63 s walk, the crouch (clip 55), a dash at 115 px/s that stops at the target, the walk again (§8.1; the "1.42 s stand" once measured here was the crouch) |

Per-variant parameters inside one machine differ, as the devlog says
designers set parameters per object: e.g. the rpg moves like a cover lizard
but wakes on distance like the mechs; the engineer backs away where the mechs
close in.

---

## 1. The roster

### 1.1 Variants (MEASURED, spawn rows of every lizard)

| vid | short | machine | hp | contact dmg | body | walk px/s (R / L) | run px/s (R / L) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| hulk.scavengergunman | gunman | cover | 750 | 30 | 25 × 45 | 37.1 / 39.1 | 152.3 / 154.3 |
| hulk.scavengercommando | commando | cover | 750 | 30 | 25 × 45 | 37.1 / 39.1 | 152.3 / 154.3 |
| hulk.scavengermissiler | missiler | cover | 750 | 30 | 25 × 45 | 37.1 / 39.1 | 152.3 / 154.3 |
| hulk.scavengershotgunner | shotgunner | cover | 750 | 30 | 25 × 45 | 37.1 / 39.1 | 152.3 / 154.3 |
| hulk.rpgscavenger | rpg | cover | 750 | 30 | 25 × 45 | 37.1 / 39.1 | 152.3 / 154.3 |
| hulk.scavengerengineer | engineer | patrolling | 750 | 30 | 25 × 45 | 37.1 / 39.1 | never runs |
| hulk.scavengershredder | shredder | melee | 1000 | 40 | 25 × 45 | 44.9 / 46.9 | 181.6 / 183.6 |
| hulk.scavengershredderenergy | shredderE | melee | 1000 | 40 | 25 × 45 | 44.9 / 46.9 | 181.6 / 183.6 |
| hulk.scavengerwaller(energy) | waller | ? | 750 | 30 | 25 × 45 | 37.1 / 39.1 | 152.3 / 154.3 |

- `mhp` is always -1 (never sent); armor none; lifetime -1; facing is only
  ever 0 (right) or 180 (left).
- Speeds: the mode of 10⁴..10⁵ server legs each (`egy_lz_physics.py`), >95 %
  of legs exactly these values. The 2 px/s right/left split is fixed-point
  rounding (drones show it too); one value per speed (38.1, 153.3, 45.9,
  182.6) is fine.
- Berserkers are shredder / shredderE vids at z 5 spawned by a dying mech
  (EGY_BOSS_MEASURED "Berserkers climb out").
- Wallers (`cannonshot` / `cannonshotenergy`, 28 lives, preboss only) are not
  in the boss room; §9.

### 1.2 Sounds (MEASURED, EGY_BOSS_MEASURED "Sounds")

soundprefix `lizard` (all but shredderE), `elizard` (shredderE); hit / death
by prefix; attack sounds: commando `throw`, shredder `punch` / `tail`
(`epunch` / `etail` energy), engineer `tail`.

### 1.3 The regular Graveyard (not EGY)

Zone `hulk` rooms and the rooms right after them hold **half-strength**
lizards: gun lizards / engineer / wallers 375 hp, contact 20; shredders 500
hp, contact 30 (MEASURED, 5 rooms, 113 lizards). Every `hulkHard` and boss
room is full strength. Not needed for EGY; noted so nobody mixes them up.

---

## 2. Time, space and what a lizard sees

- **The server thinks in 50 ms ticks.** Every lizard movement is a stream of
  `to` legs of ~50 ms (no velocity, waypoint or follow orders ever): the
  server simulates, the client interpolates. A decision can change at most
  once per tick; the "dither" of §7.4 flips every tick. (MEASURED, 1.2 M
  orders, `egy_lz_catalog.py`.)
- **Animation runs in 66 ms frames.** Every lizard clip length is a whole
  number of frames (1056 = 16 f, 1320 = 20, 1386 = 21, 1452 = 22, 1584 = 24,
  2112 = 32, 858 = 13, 528 = 8, 5346 = 81). Shots come out on a fixed frame
  (§5.4).
- **Lizards see the player 275 ms late.** The aim choice fits best against
  the player's position 275 ms earlier (8.7 % errors vs 16 % live, §5.3) —
  the same delay the homing missiles show (EGY_BOSS_MEASURED). Every rule
  below that mentions "the target" uses this late view unless it says live.
  `EgyFight.missile_target()` already keeps the history.
- **Feet** = (body centre x, body bottom y). dx = target feet x − lizard feet
  x; **dy = target feet y − lizard feet y (negative = target above).**
- **Relation**: level |dy| < 40; above dy ≤ −40; below dy ≥ 40. The attack
  tables split further: above −300..−40, far above < −300, below 40..300,
  far below > 300.
- **In front**: (dx > 0) == (facing is right).

---

## 3. Body and physics (MEASURED)

| quantity | value | source |
| --- | --- | --- |
| gravity | 656.13 px/s² (86 units/ms; fit q50 654.6, q90 656.7 over 1706 jumps) | `egy_lz_jumps.py` |
| fall cap | 312.5 px/s exactly (40960 units) | `egy_lz_physics.py` |
| acceleration | none: the first leg after standing is already full speed; stops are instant | 380 + 383 gun runs, 577 + 587 shredder walks |
| jump take-off, cover + engineers | 356 px/s up (q50 356.0, q90 358.8) → apex 96.9 px (q90 98.4), straight up (vx 0) | 1706 jumps |
| jump take-off, shredders (swoop) | 414 px/s up at run speed → apex 130 px | EGY_BOSS_MEASURED |
| leap, shredders at an airborne target | 365.2 px/s up at run speed → ~108 px, ~1.26 s | the user's session (326 take-offs) |
| time in a jump to the same height | ~1.0..1.1 s (gun: q50 0.93 s of pose 3 after the ~50 ms first leg) | `egy_lz_catalog.py` |

### 3.1 Poses: what the server's pose number means on a lizard

Client enum: 1 air, 2 fly_horiz, 3 fly_vert, 4 stand, 5 walk, 6 run, 7 crouch.

| pose | on a lizard | evidence |
| --- | --- | --- |
| 1 air | **falling without having jumped** (off an end, through a ledge, from a bay, off a retracting ledge). Never rises. | rise 0 in 100 % of 2057 gun-lizard air spells |
| 2 fly_horiz | **the shredders' wall climb / cling** | only shredders; clips 55/56 play in it |
| 3 fly_vert | **a whole jump, take-off to landing** (not just the rise); on shredders also the leap and the spring off a wall | 1924 gun-lizard spells rise 77..80 px after the pose row, ~1 s long |
| 4 stand | standing (also riding a moving ledge) | |
| 5 walk | walking (engineers walk backwards in it, §8) | |
| 6 run | running | |
| 7 crouch | the drop-through crouch, the cover crouch, the crouching shot (§6.4, §6.7) | |

The pose row arrives ~50 ms after the motion it describes starts.
Engineers never crouch or run; shredders never crouch.

---

## 4. The machines (DEVLOG + MEASURED)

Each lizard runs **two machines, serially, every 50 ms tick**:

1. the **attack machine** (§5) — decides first; while it holds the lizard
   (clip + cooldown) it puts the movement machine to sleep;
2. the **movement machine** of its template (§6 cover, §7 melee, §8
   patrolling).

Plus a few **scripted interruptions** that override both (the fight drives
them): the swoop jump, a berserker's climb out, a ledge retracting under it.

Every "sleep" below is a fixed or drawn time after which the machine wakes
in its next state — the devlog's deferred execution. Fixed sleeps show up in
the data as tight distributions (the rooted cooldown ±15 ms, the shredder
stand 0.25..0.30 s, the step 0.10 s, the crouch 0.55..0.58 s).

```
                 ┌──────────── attack machine ────────────┐
   READY ──(chance per tick, §5.2)──▶ WINDUP (clip) ──▶ ROOTED ──(cooldown floor
     ▲                                                    since the start)──┐
     └────────────────────────────────────────────────────────────────────┘
   while WINDUP or ROOTED: the movement machine sleeps (the lizard stands)
```

---

## 5. The attack machine

### 5.1 READY

The attack machine can fire only on a **free tick**: awake, on the ground
(pose stand / walk / run), not already in a clip, and at least the
**cooldown floor** since its last attack began:

| variant | cooldown floor (s, from the attack's START) | MEASURED |
| --- | --- | --- |
| gunman | 1.785..1.800 | 227 gaps (watcher) / 1.776..1.793 solo |
| commando | 1.610..1.630 | |
| missiler | 2.108..2.134 | |
| shotgunner | 1.951..1.975 | |
| rpg | 4.550..4.575 | |
| shredder / shredderE | 1.685..1.699 | |
| engineer | ~2.10 (first move after its tail, 6 cases) | UNRESOLVED (few) |

It does not need line of sight: 94..100 % of attacks had it, but the rooms
are mazes and nothing shows a wall stopping one (MEASURED, `egy_lz_attacks.py`,
LOS test from 30 px up to the target's centre).

### 5.2 The chance to attack, per free tick (MEASURED, `egy_lz_hazard1d.py --solo`)

On each free tick the lizard starts an attack with this chance (%), by the
target's relation and |dx| on the late view. Solo elite rooms: the six solo
boss fights and 44 preboss rooms (free ticks behind each cell in
`egy_lz_hazard1d.py`'s output; values marked * had fewer than 20 free ticks
and take the neighbouring band's, DERIVED). This is `EgyEnemy.ATTACK_CHANCE`.

| gunman | 0-50 | 50-100 | 100-150 | 150-200 | 200-250 | 250-300 | 300-350 | 350-400 | 400+ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| level | 13.0* | 13.0 | 30.2* | 47.4 | 14.5 | 5.4 | 0.8 | 0 | 0 |
| above −300..−40 | 7.3 | 10.4 | 4.8 | 6.0 | 4.3 | 2.1 | 0.3 | 0 | 0 |
| below 40..300 | 9.5 | 5.1 | 5.5 | 2.9 | 0.9 | 1.3 | 0 | 0 | 0 |

| commando | 0-50 | 50-100 | 100-150 | 150-200 | 200-250 | 250-300 | 300-350 | 350-400 | 400+ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| level | 14.3* | 14.3 | 17.7 | 18.4 | 16.8 | 5.5 | 0.4 | 0 | 0 |
| above | 11.6 | 11.3 | 7.9 | 5.2 | 4.0 | 1.0 | 0.2 | 0.1 | 0 |
| below | 10.4 | 3.3 | 4.1 | 5.5 | 4.4 | 0.4 | 0 | 0 | 0 |

| missiler | 0-50 | 50-100 | 100-150 | 150-200 | 200-250 | 250-300 | 300-350 | 350-400 | 400+ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| level | 25.0* | 25.0 | 35.5 | 31.0 | 16.4 | 7.0 | 0.6 | 0 | 0 |
| above | 8.4 | 8.3 | 7.7 | 4.7 | 3.5 | 1.4 | 0.1 | 0 | 0 |
| below | 3.8 | 3.1 | 0.9 | 3.1 | 0.4 | 1.0 | 0 | 0 | 0 |

| shotgunner | 0-50 | 50-100 | 100-150 | 150-200 | 200-250 | 250-300 | 300-350 | 350-400 | 400+ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| level | 17.4* | 17.4 | 35.8 | 30.0 | 12.7 | 4.0 | 1.9 | 0 | 0 |
| above | 11.6 | 7.9 | 7.7 | 5.2 | 2.6 | 1.1 | 0.2 | 0.2 | 0 |
| below | 0.9 | 4.5 | 2.5 | 2.6 | 1.4 | 0.9 | 0.3 | 0 | 0.1 |

| rpg | 0-50 | 50-100 | 100-150 | 150-200 | 200-250 | 250-300 | 300-350 | 350-400 | 400+ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| level | 8.8 | 3.8 | 7.1 | 7.3 | 5.8 | 4.3 | 1.4 | 0 | 0 |
| above | 3.8 | 3.3 | 3.5 | 3.4 | 2.2 | 1.2 | 0 | 0 | 0 |
| below | 3.5 | 3.2 | 2.0 | 1.5 | 0.8 | 0.2 | 0.2 | 0 | 0 |

| melee (level only) / engineer | 0-50 | 50-100 | 100-150 | 150+ |
| --- | --- | --- | --- | --- |
| shredder | 14.4 | 11.6 | 0.2 | 0 |
| shredderE | 16.1 | 10.1 | 0.7 | 0 |
| engineer, in front, 45 px above .. 20 below | 26.8 | 8.7 | 0.9 | 0 |

Everything **far above (< −300) or far below (> 300) is ~0 %** (0..0.3) for
every variant; melee lizards and engineers never attack a target that is not
level (0 %). The sharp edge at |dx| ≈ 300 is the cover lizards' reach.

Reading it: level and inside 300 px a gun lizard fires within a few ticks of
being able to (median 35..49 ms, the user's session); above it takes seconds
(3..10 %/tick); below it rarely fires.

The engineer whips only with the target in front of it and between its own
height (45 px) above and 20 px below its feet (USER-STATED 2026-09-28 "only
... when the player is in front of them, not above their line of sight";
MEASURED on 43 whips, research notes 17).

### 5.3 Which clip (MEASURED)

- **Aim (gunman, commando, missiler, shotgunner):** the angle from the
  lizard's feet to the target's feet **on the 275 ms-late view**; **up or
  down (the ±45° clip) when |angle| > ~25°, else level** (1609 aimed shots:
  8.7 % errors; `egy_lz_aim.py`; 22.5° — nearest of the three — is within
  the noise). Clip params: 2 up, 3 level, 4 down.
- **Commando:** grenade throw (clip ganim 27) on 51 % of attacks (MEASURED
  144 / 281 and 246 of 488 solo), else an aimed shot.
- **Rpg:** rocket (ganim 2, horizontal) 50 %, grenade (ganim 27) 50 % (92 / 90
  solo). Neither is aimed up or down.
- **Shredders:** punch (ganim 17) or tail (ganim 22) by distance: under 40 px
  41 punches to 14 tails; from 40 px 33 tails to 11 punches (EGY_BOSS_MEASURED).
- **Engineer:** tail (ganim 22).
- **Crouching shot** (gun lizards, ~1 %): a 1320 ms clip (1452 commando)
  started in pose crouch — see §6.7.

### 5.4 The clip: WINDUP (MEASURED, `egy_lz_attacks.py`)

On the tick the attack starts, the lizard **stops dead** (it was running the
tick before in 47..86 % of gun-lizard attacks: no slow-down) and **turns to
face the target** (level shots start facing it 90..97 %; up shots 70..80 % —
the target is often straight overhead). A hit never interrupts the clip
(1112 of 1124 hits).

| clip (animid, ganim) | length | shot | created at (frame / ms into the clip, min–max) |
| --- | --- | --- | --- |
| gunman up (10,2) / level (12,3) / down (14,4) | 1056 | 1 sgmbullet | frame 10: 661–716 |
| missiler up (10,2) / level (12,3) / down (14,4) | 1056 | 1 smissile | frame 10: 661–720 |
| shotgunner level (12,3) / down (14,4) | 1056 | 3–5 sshot | frame 10: 661–714 |
| **shotgunner up (10,2)** | 1056 | 3–5 sshot | **frame 11: 727–781** |
| commando up (9,2) / level (11,3) / down (13,4) | 1056 | 1 sgmbullet | frame 11: 727–786 |
| commando throw (0,27) | 1386 | 1 boundinggrenade | frame 14: 925–990 |
| rpg rocket (12,2) | 1584 | 1 rpg | frame 19: 1255–1313 |
| rpg throw (0,27) | 2112 | 1 ngrenade | frame 23: 1520–1572 |
| any crouching shot (20-frame clip) | 1320 | as the variant | frame 14: 925–975 |
| shredder punch (2,17) | 858 | — (hitbox damage 60) | |
| shredder tail (4,22) | 1584 | — (hitbox damage 50) | |
| engineer tail (3,22) | 1584 | — (50) | |

"Frame N" = N × 66 ms; the shot then appears on the next 50 ms server tick
(0..55 ms later). **A lizard killed before its frame never fires.** The shot
flies **the way the lizard faces when the shot is created** (100 % of 1300+),
so ~10 % go away from a target that crossed over during the wind-up.

### 5.5 What each shot is (MEASURED, the shots' spawn rows)

| shot | from (front x, y above feet) | motion at creation | dmg | life |
| --- | --- | --- | --- | --- |
| sgmbullet | level (27..30, −30..−34.5), up (20..25, −44..−47), down (24..27, −15..−23) | 228.9 px/s at exactly 0° / ±45° | 35 | 4.5 s |
| sshot | level (27..30, −33..−37), up (19..21, −40..−43), down (23, −19) | 137.3 px/s; each pellet at an independent **integer angle uniform in [−23°, +23°] about the aim**; 3, 4 or 5 pellets in equal thirds | 35 | 4.0 s |
| smissile | (18..20, −29.5) level, (21, −37) up, (17, −23) down | homing (EGY_BOSS_MEASURED: 58.6 px/s cruise, turns within 200 px of its late view) | 35 | 40 s |
| boundinggrenade | (6.8, −39.8) | **not aimed: 57.8..58.1° up at 256.3 px/s** (first 50 ms leg ±135.7, −216.8), **rising under a weak gravity, 228.9 px/s² (30 units/ms), for 0.75 s**, then the object gravity: 104.5..105 px up at 0.85 s (`egy_ai_grenade_throw.py`, 366 grenades); then bounces | 35 | 8 s |
| rpg | (36.6, −25.5) | horizontal, 80..83 px/s, accelerating 91.6 px/s² to 305 px/s | 30 | ∞ |
| ngrenade | (29.9, −45.3) | **not aimed: 56° up at ~171 px/s**, gravity 190.7 px/s² | 30 | 1.5 s |

### 5.6 ROOTED (MEASURED, 2000+ attacks)

**The lizard stands, does not move, for the whole cooldown floor counted from
the attack's start** — not just the clip. The first own movement after an
attack starts comes at: gunman 1.81..1.82 s (q50), commando 1.62..1.66 (shots),
missiler 2.14..2.17, shotgunner 2.00..2.01, rpg rocket 4.51 (q90 4.61),
shredders 1.61, engineer 2.10. After the clip ends it stands out the rest
(gunman 1056 + ~750 ms, missiler 1056 + ~1080, rpg 1584 + ~2950).
Exceptions are only forced: a ledge retracting (fall), the swoop jump.

Then READY again: close and level it fires again within a tick or two (the
missiler beside the fighter fired every ~2.1 s, AT–rooted–AT). The next
attack starts at the floor in the q10 of every variant.

---

## 6. The cover machine (gunman, commando, missiler, shotgunner, rpg)

States: **IDLE → AWAKENING (walk) → then each tick by the target's relation:
CHASE (level), CLIMB / PACE (above), DESCEND (below)**; plus CROUCH (drop),
COVER (crouch-and-fire), EDGE (the ledge-end decision), and the scripted
FALL / JUMP.

### 6.1 IDLE and waking (MEASURED, `egy_lz_aggro*.py`)

Placed lizards stand still (pose stand, facing as placed) until one of:

1. **The target comes near: |dx| ≤ 500 and |dy| ≤ ~350 on the late view**
   (a box, not a circle: 106 of 136 solo non-propagated wakes timed to
   ±300 ms; the best circle, R 425, gets 103; lizards passed 515..700 px
   straight above or below never woke).
2. **A neighbour wakes** (DEVLOG: "proximity of other enemies"): most wakes
   (329 of 402 all rooms; 98 of 133 solo) follow another placed lizard
   within **350 px** waking **0.05..0.6 s earlier** (q10 51, q50 ~205, q90
   ~600 ms). Chains run through whole groups.
3. Damage (DERIVED; only 4 cases in the data, and one commando died from 446
   px without ever reacting).
4. **Facing** (USER'S SESSION, `egy_ai_aggro_facing.py`, 30 of 30 first
   reactions): gunmen, commandos, missilers, shotgunners, shredders and
   engineers wake only with the target in front; rpgs and mechs on distance
   alone — the devlog's Trooper rule. **UNRESOLVED on the larger set**: of 98
   direct wakes of those six, 54 had the target behind (facing read 60 ms
   before the wake; 45 then turned and walked to it), and the wake rate per
   second inside 500 px was 0.33/s in front vs 0.77/s behind; rpgs clearly
   prefer the front (1.40 vs 0.15/s within 300 px). Keep it switchable.

Line of sight is **not** needed (a wall stood between at 304 of 398 wakes).

**AWAKENING:** the first thing a woken lizard does is **walk** (never run):
placed gun lizards walk toward 229 / away 48 of 316, for q50 ~2 s (stop 2.26 s,
run 1.9 s); bay spawns walk after ~0.6 s (407 of 451 walk first) for q10 0.21 /
q50 0.64 / q90 2.7 s, then run.

### 6.2 CHASE — target level (MEASURED, `egy_lz_markov.py` + raw tick strings)

**Run straight at the target at run speed, from any distance, until the
attack machine takes over.** Free-tick shares level: R+ 64 % (200..300 px),
74 % (300..400), 82 % (400..600), 90..95 % beyond; stands 2..10 %. The attack
starts out of the run at |dx| ~150..250 (late view). There is no "hold at
300 px" state — the standing seen within 300 px is the ROOTED time (§5.6).

Two small real effects:
- a **single-tick stand** (50 ms) every ~1..3 s of running (a re-plan tick);
- a single-tick **run away** (R−) that flips straight back (R− dwell ~55..66
  ms, 95..100 % back to R+).

Very close (|dx| < 100, level) and READY, it attacks; if it cannot, it walks
a little either way (live-view shares at 0..50 px: stand 59 %, walk+ 21 %,
walk− 15 %).

The build's `LEVEL_BOUTS` (runs 0.45..0.84 s, pauses 0.17..0.41 s) came from
the live view with the rooted time counted as pauses; they make the lizards
hesitate where the real ones run straight in. The average approach speed the
user's session measured (78 / 124 / 129 px/s at 300..600 / 600..1200 / beyond)
is the chase interrupted by attacks and rooting, which the machines above
reproduce on their own.

### 6.3 Target ABOVE — CLIMB or PACE (MEASURED, `egy_lz_pace.py`, `egy_lz_jumprule.py`)

- **CLIMB**: if a one-way ledge is within jump reach overhead (its top 8..97
  px above the feet, overlapping the body), the lizard **stands under it and
  jumps straight up through it**: 3.6..6.2 % per standing tick (0.7..1.2/s),
  1.1 % per moving tick; without a ledge overhead 0.04..0.45 %. It lands on
  that ledge (281 of 333 ledge landings took off under the ledge's span,
  median 14 px in from its nearer end). Then the rules start again from the
  new floor — this is how lizards climb the preboss rooms' ledge stacks
  (80 px apart) toward a player above.
- **PACE** (no ledge to climb — e.g. the player on the Dropship, 300+ px
  up): **run toward the target's side** (first move R+ 945 of 1073), pass
  under it and run on. Reverse:
  - at a **wall** (529 of 1361 reversals),
  - at a **ledge end** (622; the edge rule of §6.5 — it rarely runs off),
  - or in the open after passing the target by **q10 231 / q50 681 / q90
    1268 px** (205 reversals; roughly uniform 200..1300).
  Free ticks above: R+ ~50 %, R− ~40 %, stand 2..3 %.
- Attacks above: §5.2 (3..10 %/tick within 300 px; never beyond 300 px up).

### 6.4 Target BELOW — DESCEND (MEASURED, `egy_lz_moves.py`, `egy_lz_crouch.py`, `egy_lz_edges.py`)

- Mostly **walking**, both ways: walk toward 26..41 %, walk away 25..39 %,
  run 10..24 %, stand 4..17 % of free ticks (every |dx|). Walk bouts last ~1
  s (0.8..2 s), then usually reverse (W+ → W− ~60 %).
- **CROUCH and drop**: on a one-way ledge it crouches, holds **0.55..0.58 s**,
  and drops through (static preboss ledges: 89 % of crouches with the target
  below end in a drop; 45 cases). On the Dropship only 30 % of crouches
  drop (252 of 840); the rest stand up after ~0.66 s and **run toward the
  target's side** (88 %) — 28 % of those run off the ledge's end within 3 s.
  Ship crouches are often simultaneous (all the riders react on one tick).
- **Off the end**: at the end of its surface the edge rule (§6.5) applies; with
  the target below it goes off a little more often.
- Riders of the ship: EGY_BOSS_MEASURED "Leaving the ship" (51 % leave off an
  end, 30 % fall as a row retracts, 8 % jump, 4 % drop alone; the floor a
  median 3.2..5.7 s after spawning).
- **Far below** (|dx| > ~1000): stand (87..94 % beyond 1200 px, the earlier
  measurement; free-tick stand 17 % at 1200+ here).
- **Riding the Dropship** (MEASURED, `egy_ai_rider_bouts.py --turns`, the six
  solo boss fights): gun riders run across their ledge span (touching ledges
  merged) and **turn at its end** -- 79 % of 216 facing turns came within 20
  px of the end they were heading for (q50 12 px: the body's front at the
  end); free ticks run 53 %, crouch 25 %, stand 11 %, walk 10 %. Turns are
  never under 0.15 s apart and 81 % are 0.8 s or more (72 gaps; legs of ~0.85
  s are a 150 px span at run speed). Shredders turn mid-span as often as at
  an end, 64 % of 22 gaps under 0.15 s. (`egy_ai_bouts.py --below` labels
  each 100 ms sample toward / away by that sample's dx and ends a bout at a
  band edge, so one run across the target reads as a short run+ and run-;
  BELOW_BOUTS keeps its gait shares, not its reversals, for gun riders.)

### 6.5 EDGE — the end of what it stands on (MEASURED, `egy_lz_edges.py --solo`)

Reaching the end of its support (nothing continuing at that height), the next
600 ms, gun lizards, every relation: **turn back 52..60 %, go off 14..23 %,
jump 6..21 %, stop 2..8 %, crouch 1..9 %.** Drop height barely matters
(>300 px: turn back 59..75 %). The DEVLOG's patroller "turns around when it
faces a ledge edge". Repeated approaches make the **edge dither** (§7.4 of
the notes: face and velocity flipping every 50 ms for seconds at the end of
a 96 px ledge) until one attempt goes off. Walls: always reverse.

### 6.6 Jumps that are not climbs

- **Swoop jump** (scripted, EGY_BOSS_MEASURED): at the Dropship's pose 2 every
  floor lizard jumps; gun lizards and engineers 0.05..0.13 s later straight
  up to 96.9 px. Riders stay.
- Level with a ledge overhead, standing: 1.1 %/tick; below: 0.5..0.8 %/tick —
  small, real, left to the implementer (they look like the climb rule firing
  late).

**Crouch rates per 50 ms tick (MEASURED, `egy_lz_crouchrate.py`)** — the
ship crouch, on the Dropship's ledges, [moving, standing]: target level 5.0 /
11.5 %, above 0.09 / 0.45 %, below 1.45 / 5.0 %. The cover crouch on solid
ground comes ONLY from standing (0 of 636k moving ticks): [near, far (|dx| >
1000)] level 0 / 0.28 %, above 0.07 / 0.68 %, below 0.12 / 0.99 %.
(`EgyEnemy.SHIP_CROUCH`, `COVER_CROUCH`.)

### 6.7 COVER — the crouch on solid ground (MEASURED, few)

On SOLID ground (not a one-way ledge), from standing, with the target FAR
(|dx| q50 1590..2278 px) and above (89) or below (23): crouch for **0.3..4.2 s
(q50 1.08 s above, 0.86 below)**, never dropping, then stand. Occasionally the
crouch carries a **crouching shot**: a 1320 ms clip (1452 for the commando)
started in pose crouch, shot at frame 14 (925..975 ms), then it stays
crouched and fires again ~1.9 s later (gunman 4, commando 5, missiler 3,
shotgunner 1 of ~1900 attacks). This is the most "cover"-like thing the cover
Scavengers do. Rare enough to add last.

---

## 7. The melee machine (shredder, shredderE; berserkers)

States: IDLE → STAND (fixed) → STEP → RUN → STRIKE (attack machine) /
LEAP / WALL CLIMB; plus AWAY runs.

- **STAND is a fixed 0.25..0.30 s** (level q10 0.249, q50 0.258, q90 0.301;
  the user's session, `egy_ai_shredder_cycle.py`); it is always followed by a
  walk. After landing from a leap or a wall spring it stands first.
- **STEP**: 88..96 % of walks are one **0.10 s** step (q50 100, q10 56, q90
  111 ms; bay spawns 115 of 115), then a RUN. The few long walks at range
  (~5 s each) carry most walking time there; the build keeps them in
  `LEVEL_BOUTS` (the user's session found they reproduce the recorded ~19
  px/s approach at 600..1100 px).
- **RUN** toward the target until the attack machine strikes (within ~60 px,
  level; §5.2). Punches come out of a walk (31 / 39), tails out of a run
  (30 / 38).
- **After a punch** it stands ~0.74 s after the 858 ms clip (first move 1.61 s
  after the start, the floor) and then walks; **after a tail** it moves at
  once (the 1584 ms clip already covers the floor) — walk or run.
- **AWAY runs**: level, shredders run away 15..35 % of free ticks (with long
  dwell); an implementation can keep the existing melee `LEVEL_BOUTS`.
- **LEAP at an airborne target** (the user's session): 322 of 330 non-swoop
  leaps began with the target off the ground. A running shredder leaps
  straight at it at run speed, 365.2 px/s up, after a delay (q05 0.35, q10
  0.38, q25 0.48, q50 0.80, q75 1.73, q90 4.34 s) — likelier the closer in
  height (83 % of chances up to 100 px above, 68 % at 100..200, 25..30 %
  higher, 48 % level to 100 below, 0..10 % lower). Per tick while running:
  level 1.9 %, above 40..200 2.9..4.7 % (`egy_lz_jumprule.py`).
- **Target above: no pacing -- on to the wall** (MEASURED, 1700 boss-room
  runs, `egy_lz_wallclimb.py`): it runs toward the target's side, passes
  under it and runs on to the far wall (597 climbed it, 51 stopped there),
  unless it leaps at the target in the air (948); 4 turned on the open floor.
- **WALL CLIMB** -- §7.1.
- **Target below**: walks, both ways; stands 17..37 %; at an edge it mostly
  stops (25..67 %) or leaps (13..44 %).
- **Berserkers** (EGY_BOSS_MEASURED): appear inside the dead mech, feet 35 px
  above its feet, climb straight up at 115.2 px/s for 34.6 px, leap out the
  way the mech faced at run speed (+9.96 px higher), fall; engaged at once.

### 7.1 WALL CLIMB (MEASURED, `egy_lz_wallclimb.py`, 1413 climbs; EGY_LIZARD_NOTES.md 19)

Only shredders (berserkers too); gun lizards, engineers and wallers turn or
stop at walls and never climb.

```
RUN into a wall --> CLIMB --(5.0 s up)-------------> LET GO(capped) --0.61 s--> DROP --0.10 s--> CLING
                      |---(ceiling)----------------> LET GO
                      |---(1.0 s+, target 85 below)-> LET GO --0.61 s--> SPRING --> land --> STAND (fixed)
                      `---(the wall ends)----------> over the top (a jump) --> land
in the air, touching a wall ---------------------------------------------------------> CLING --0.61 s--> SPRING
```

- **Trigger**: a shredder that RUNS into a solid wall (any terrain, ter 1)
  climbs it whatever the target does (747 of 838; 3 turned). Walking into a
  wall it turns (the bouts' rule). In the air (a leap, a spring, a capped
  climb's drop) touching a wall, it CLINGS.
- **CLIMB**: the climb clip (param 56, 5346 ms) at the wall on that tick,
  facing the wall; from the next tick straight up at **95.7 px/s**, nothing
  sideways. It stops (LET GO) when:
  - it has climbed **5.0 s** (the cap: 5.00..5.07, 298 -- from the boss
    floor that is feet y ~386; the old "climb top y 383" was this);
  - its head meets a ceiling;
  - **from 1.0 s on** (140 let go at 1.00..1.04 s with the target level), the
    target seen 275 ms late stands **85 px or more under its feet** (DERIVED:
    the best tick fits are the target's centre 60..80 px under; replayed
    through this rule the 793 boss climbs end the right way in 755 and let go
    within 100 ms of the recording in 78 %, 250 ms in 92 %);
  - or the wall ends beside it (a step): it carries on over the top at run
    speed, still rising at 95.7, and falls from there (pose 3).
- **LET GO**: the let-go clip (param 55, 528 ms), hanging on; **0.61 s** later
  (0.58..0.64) the SPRING -- or, after the cap, the DROP.
- **SPRING**: pose 3, turned away from the wall, at run speed with vy +15.6
  (+17.6 in a quarter), then the fall (656 px/s^2). It lands q50 262 px out
  and goes on with the melee machine's fixed stand, step and run -- away from
  the wall, under the target, to the other wall.
- **DROP** (capped climbs, 283 of 298): v(0, +15.6), still facing the wall;
  0.10 s later it CLINGS: the let-go clip again, 0.61 s, then the spring.
- **CLING**: the let-go clip on the same tick, facing the wall, 0.61 s, then
  the spring (450: the 283 drops, 160 leaps or springs into a wall).

So in the boss room a shredder with the target on the ship runs wall to wall
under it and climbs each one: ~2.6 climbs a shredder life.

---

## 8. The patrolling machine (engineer)

- **Walks, never runs.** Awake, level: **walks AWAY 50..66 % of free ticks**
  (walk toward 1..9 %), stands 26..49 %; beyond ~800 px it mostly stands (63
  ..69 %); target above: walk away 43..68 %, stand 31..57 %, far above (1200+)
  stand 83 %.
- **It walks away BACKWARDS, facing the target** (91 % of walking ticks
  facing opposite to its motion — 10548 of 11644).
- **Tail** (ganim 22, 1584 ms, hitbox 50) only level and within ~100 px
  (21.6 %/tick at 0..50, 7 % at 50..100, 2 % at 100..150); then rooted to
  ~2.1 s, then walks (6 of 6).
- **Edges**: stops at the end of its ledge (~50..59 %) — the devlog's
  patroller.
- **Drones**: the fight makes them (EGY_BOSS_MEASURED "engineers make
  drones": first 0.05..2.3 s after it appears, one at a time, a replacement
  4.50..4.59 s after its drone dies).
- Jumps only when the swoop makes it (voluntary < 0.5 %/tick).

### 8.1 Mechs: walk, attack -- and once hurt, crouch and dash (MEASURED 2026-10-09, `egy_ai_mech_dash.py`; EGY_LIZARD_NOTES.md 20)

USER-REPORTED 2026-10-09: "the mechs ... never do their crouched dash mode".

- **Never hurt** (awake): it walks at the target and stands only to attack
  (108 of 117 stands): the scavengerloader drills with the target in reach
  (`MECH_DRILL_REACT`); the eloader flames as a walk ends when it faces the
  target and has it in its sight box (`ELOADER_SIGHT`; when exactly an
  unhurt eloader stands is UNRESOLVED). After an attack's rooting
  (`MECH_ROOT`) it walks.
- **The first hurt turns it, for good** (105 of 105 mechs that ever crouched
  were hurt first; none never hurt crouched): 0.32 s later (q10 0.255, q90
  0.49; `MECH_HURT_REACT`) a stand begins -- a drill if the target is in
  reach, else **the crouch**. Hurt in an attack, or turning as one began, it
  attacks on and crouches as the attack ends: 0.55 s after the drill's clip,
  0.07 s after the flames' (`MECH_TURN_AFTER`; 42, none attacking again
  first). Turned, it never drills (40 of 40 crouched with the target in
  reach) or flames again.
- **The crouch**: clip param 55 (990 ms: it lowers itself, drill forward) on
  the spot; then a creep of ~2 px/s the way it faces.
- **The dash**: 1.426 s after the crouch began (q10 1.400, q90 1.446), the
  run pose (the crouched pose, sparks streaming behind) at **115.2 px/s
  going left, 113.3 going right**, always the way it faces (1422 of 1422).
  It stops one tick after the target's 275 ms-late feet are less than 8 px
  ahead (`MECH_DASH_PASS`; behind from the start, a one-tick dash), then
  **walks** (toward the target, turning as it walks) and crouches again
  1.62 s after the stop (q10 1.60, q90 1.64; `MECH_WALK` 1.63). At its platform's end (centre ~5 px short) or a wall it stops,
  **turns round** and crouches again on that tick.
- Touch damage 35 throughout, through the clips' authored boxes (the run
  state's own 8, the crouch's 53).

---

## 9. Wallers (preboss only; MEASURED, 28 lives)

`hulk.scavengerwaller` / `...energy`: 750 hp, walk 37/39, run 152/154,
crouch for ~1.6 s from standing (q50 1584 ms) on solid ground, clips (1,28)
throw2 1056 and (8,32) / (9,32) lob 1056 / 1320; fire `cannonshot` /
`cannonshotenergy` (~305 px/s at 74..78° up, created 765 ms in). Too few to
say more; not in the boss room.

---

## 10. Taking damage and dying (MEASURED, `egy_lz_hits.py`)

- **No hit reaction on the server**: 90 % of 2127 hits on gun lizards changed
  no pose within 250 ms; **no knockback** (unexplained displacement q90 0.8
  px); **no invulnerability** (the flag never set); **attacks keep playing**
  (1112 of 1124); no turn toward the attacker (85 toward / 52 away).
- The white flash (132 ms) and the health number are client-side
  (USER-STATED).
- **Death is instant removal** in whatever pose (stand 358, run 226, walk 29,
  jump 22, air 15, crouch 8 of the gun lizards' deaths); the destroy clip and
  death sound are client-side. The fighter's own kills arrive with no destroy
  reason. Drops: EGY_BOSS_MEASURED "Drops".

---

## 11. Physics rules an implementation must keep

- The ship's ledges are one-way platforms that carry riders exactly
  (EGY_BOSS_MEASURED; the ledge-ride probes).
- Standing lizards on a moving ledge show the ship's leg speeds (23..230 px/s)
  — it is the ledge moving, not the lizard.
- A lizard never lands inside another; they overlap freely (UNRESOLVED:
  spacing was not measured — the bodies are not solid to each other).
- Stepping off the moving ship keeps only the lizard's own run speed
  (EGY_BOSS_MEASURED).

---

## 12. What `egy_enemy.gd` got wrong, and what is now implemented

As of this branch the lizards run on the three devlog machines
(`game/scripts/egy_fsm.gd`, one `EgyFsm` per machine; `egy_enemy.gd`: the
attack machine `_atk_*`, then the template's movement machine `_cover_*`,
`_melee_*` or `_patrol_*`). "done" means written into the game code and
parsing; **the Godot probes (`tools/egy_verify.gd` and the others) could not
be run in the session that wrote it** (no Godot there). Since run
(2026-09-28): `egy_verify` 246/246; rows 15..18 were found and checked in
Godot.

| # | before | now | status |
| --- | --- | --- | --- |
| 1 | the lizard is free to move when its clip ends | **rooted until ROOT_AFTER from the attack's start** (§5.6): attack machine READY → WINDUP → ROOTED | done |
| 2 | level: stand within 300 px, bouts beyond | cover machine CHASE: run at the target; stands under 100 px, a one-tick blink now and then; the attack machine stops it (§6.2) | done |
| 3 | attack eligibility = reach[rel] + an attacks-per-second hazard | `ATTACK_CHANCE`, per 50 ms tick, on the **275 ms-late view** (`EgyFight.lizard_view`) (§5.2) | done |
| 4 | aim from the live target, 45° snap by angle to (target − 16 px) | late-view angle feet to feet, diagonal beyond 25° (§5.3) | done |
| 5 | shotgun spread ±15°, pellets weighted [3,3,3,4,4,5,5,5] | integer uniform ±23°, 3/4/5 in equal thirds (§5.5) | done |
| 6 | shots at the median ms (SHOT_DELAY) | clip frame × 66 ms, then the next 50 ms think tick (`SHOT_FRAME`) | done |
| 7 | aggro = circle AGGRO_RANGE 505..692 (+ facing) | box 500 × 350 on the late view (+ WAKES_FACING, kept), **neighbour wake** 350 px after 0.05..0.6 s (§6.1) | done |
| 8 | woken lizards charge | AWAKEN: walk first (bay spawn q50 0.64 s, placed 1.9 s, engineer 0.67 s) (§6.1) | done |
| 9 | no climbing of ledges | CLIMB: jump straight up through a one-way ledge 8..97 px overhead when the target is above (§6.3) | done |
| 10 | ledge ends: bouts ignore them below; `_blocked` turns | edge decision turn 55 / off 20 / jump 15 / stop 10 %, rolled once per arrival (§6.5) | done (cover machine) |
| 11 | pace reversal 100..1150 px past | 200..1300 px (§6.3) | done |
| 12 | no cover crouch / crouching shot | cover crouch on solid ground from standing, and the ship crouch then a run toward the target's side, both at the measured per-tick rates | done; **the crouching shot is not** (6 cases in all the data, its clip unsettled) |
| 13 | engineer walks away facing the way it walks | patrolling machine AWAY: backwards, facing the target; stands out far (§8) | done |
| 14 | no hit reaction, instant death, swoop, drop crouch 0.55..0.58, shredder stand / leap | kept; the shredder's stand / step / leap now live in the melee machine's states | kept |
| 15 | riders re-picked toward / away every tick and every bout: with the target nearly below they turned mid-ledge, 25 % of turns within 0.15 s of the last (USER-REPORTED "lizards jitter back and forth on the ship when it moves up and down") | a bout keeps the way it began (`_bout_toward`); a gun rider with the target below keeps its way and turns only at its span's end (edge rule) or a wall, BELOW_BOUTS setting the gait (`_ride`, §6.4); a waking walk keeps its first way | done: `tools/egy_rider_jitter_probe.tscn` gun gaps under 0.15 s 4..6 %, 0.8 s+ 75 % (recorded 0 %, 81 %) |
| 16 | the ship steps before its riders: in a climb over 1.5 px a frame `EgyShip.ledge_under` missed the rider (fell back to the old bouts, turned) and the edge ray from 2 px up started inside the risen ledge (a false ledge end) | `ledge_under` also accepts the ship's last step; the edge ray starts 8 px up; any foot on a ledge counts as riding | done: turns on a climbing ship 0.95 → 0.33 a second |
| 17 | mechs woke and drilled on the live view, ran past 360 px, drilled again every 1.85 s, were removed at hp 0 | late view + reaction (`MECH_WAKE_REACT`, `MECH_DRILL_REACT`), walk only, `MECH_ROOT`, `MECH_DEATH_DELAY` (EGY_BOSS_MEASURED "Mechs") | done: `tools/egy_opening_replay.tscn` (three recorded openings, 5 runs each) matches every wake, drill, death, removal, berserker and the Dropship entry |
| 18 | the late view was the arrival point in the fight's first 275 ms | nothing seen until there is 275 ms of history | done (replay) |
| 19 | lizards jumped in the air: the climb state (standing under a ledge) kept rolling its jump while falling, and a shredder that ran off a ledge kept its run speed and leapt at an airborne target | a jump (`_take_off`, `_climb_up`) only from the ground; the climb state leaves once off its floor; a shredder leaps only running ON the ground (USER-REPORTED 2026-09-30 "they should not have air jumps") | done (egy_verify) |
| 20 | an attack whose ground went (a ledge retracting or going passable) played on in the air: "the tail whip in mid air" | an attack off the ground for `AIR_POSE_AFTER` (0.1 s; a rider loses its floor for a frame now and then) ends: no hitbox, no shots, the air pose, then its rooting (`_cancel_action`) | done (egy_verify) |
| 21 | shredders turned and ran away after a stand: `LEVEL_BOUTS` sent 26..30 % of their stands into `run-`, and `BELOW_BOUTS`' 0..50 px row every stand into `walk-` and half the runs in into `run-` | re-measured with each bout labelled toward / away at its FIRST tick (`egy_ai_level_bouts.py [--below]`): from a stand 0..2 % run away (backward moves are short walks); a run in ends in a stand. The old per-sample labels read a run carried past the target as `run-` (USER-REPORTED 2026-09-30 "run towards the player, then run away") | done: `tools/egy_turn_away_probe.tscn` run in then run away 19 % -> 0.9 % of runs; closing speed at 600..1100 px 91 px/s (recorded 85.1 once the away runs entered fresh -- after leaps, walls, height changes, 28 % of the ticks -- are left out; 15.6 with them) |
| 22 | eloaders flamed on an old per-second hazard (0.04 / 0.01 / 0.15 a second, level / above / below): with the target above, the usual case, almost never | `ELOADER_FLAME_CHANCE`: the measured chance per free 50 ms tick by relation and |dx| on the late view (68 flame attacks; above 0.1..0.8 %, level 0.2..1.5 %, below 0.9..4.3 %, none from 300 px across or 350 px up or down) (USER-REPORTED 2026-09-30 "mechs are mostly inactive and don't use fire") | superseded 2026-10-05 by row 29 (the chances were the stand-start rule seen from outside) |
| 23 | a shot kept the world point where its clip began: a lizard riding the moving Dropship fired 0.7..1.5 s later from where it had been (up to 162 px off with only riders shooting) -- "complete a shoot animation but not shoot, and sometimes bullets come out of no where" (USER-REPORTED 2026-10-01; the user's own theory) | a queued shot keeps its place relative to the shooter and leaves from its gun where it is when the frame comes (MUZZLE is measured relative to the maker's feet at creation) | done: `tools/egy_shot_origin_probe.tscn` 8 of 179 rider shots off -> 0 of 197; egy_verify carries a gunman 120 px mid-clip |
| 19 | shredders climbed only while pacing under a target above, on the floor within 40 px of a side wall -- and paced 100..1150 px past the target, so seldom got there -- at 92 px/s to a fixed y 383 in the air pose, then hung 0.07..1.57 s and dropped (USER-REPORTED 2026-10-01 "Lizards in the godot don't climb on walls like they do in the game") | any RUN into a solid wall climbs it (`_wall_contact`), at 95.7 px/s with the climb clip, facing it; let go at 5.0 s, at a ceiling, or from 1.0 s with the target 85 px under; over the top where the wall ends; the let-go clip 0.61 s, then the spring (or after the cap the drop and a cling); in the air against a wall a cling; a shredder's pace no longer turns in the open, and a wall just ahead is no ledge's end for it (`_solid_ahead`: by the right wall the edge probe started inside the wall) (§7.1) | done; **unrun in Godot** (`egy_verify` `_wall_climb_checks`, 20 checks) |
| 24 | a commando grenade bounced off a floor with its fall speed reversed: thrown from a ledge it bounced back up to the ledge's height, again and again, and its pulses hung up there (USER-REPORTED 2026-10-03 "the bouncy bullets ... bounce too high/double bounces sometimes and the lingering part of it is NOT where it is supposed to be") | every floor bounce sends it up at the same `GRENADE_BOUNCE_VY` 262.4 px/s, about 52 px, whatever it fell from (MEASURED: 374 grenades in the egy_ai captures, one floor bounce every 0.80 s, q10..q90 0.80 over 1041 bounces); walls still reverse it | done (egy_verify: from 150 px up, every bounce rises 52..55 px) |
| 25 | a bomb rover (the white mine) armed 0.1..0.45 s after appearing even in the air: it could hurt and be hit, and rockets, plinks and proxies burst on it, before it landed | it arms only once it has also landed (USER-STATED 2026-10-03 "should not be tangible until they hit the ground or a platform"): until then its hurt box has no layer (nothing finds it), it takes no damage and touches no one | done (egy_verify) |
| 26 | an eloader's ten flames all left from one median point (launch (36.5, -36.9), lob (36.5, -70.1)) and were drawn with state 0 of `hulk.flame`, a faint ember trail (USER-REPORTED 2026-10-03 "either spawn the top flame or the bottom part of the flame, never both") | each flame leaves from its own point of the arm's swing (`FLAME_LAUNCH_ORIGINS`, `FLAME_LOB_ORIGINS`: q50 per flame over 37 attacks in three captures; the lob sweeps from over the mech's head, 95 px up, down to its waist) and is the full fireball, the clip's pose-1 state (MEASURED: all 2274 captured flames are pose 1 their whole 1.75 s life) | done: `tools/egy_flame_probe.tscn` (10 flames an attack, from 8..9 heights, drawn, hurting). The user then said "mech flames dont work at all rn" (the pushed build): not reproduced -- there, too, eloaders flamed 4..8 times a minute with the player in range and every flame hurt; ask what is seen |
| 27 | a touch's hurt number started at the attacker's centre: a mech's touch put the number on the mech (USER-REPORTED 2026-10-03 "If a green mech does damage to you the damage number comes out of the mech, not you") | it starts where the hit box meets the player's hurt box (`EgyFight.contact_point`): DECOMPILED `WorldView::handleDamage` puts a number at its target's bottom-centre plus the hit's offset; MEASURED, the 4 recorded hurt numbers all started on the fighter's body | done (egy_verify) |
| 28 | a lizard's pose played the first clip state with its flags: for pose 7 that was, on the gunners, their crouched shot aiming up (anim 2), and on the shredders the bare crouch loop, so a lizard about to drop through a ledge showed no squat (USER-REPORTED 2026-10-05: "there is no animation for them doing that, like there is in the game") | DECOMPILED `VidAnimData::getAnimIdForPose`: a pose plays its transition from the pose before (the state whose `prevpose`, AnimationDescription field 2, is that pose; now parsed as `BpbState.prev_pose`) while it lasts, then its own loop (no prevpose, no anim). Every lizard has a 660 ms stand -> crouch squat; a drop shows it and goes straight to the air pose (MEASURED: pose 7 for 0.55..0.58 s, then pose 1), and a think tick no longer flashes the stand pose mid-fall | done: `tools/egy_drop_pose_probe.tscn` 6/6 (gunman, rpg, shredder) |
| 29 | eloaders flamed on a per-tick chance (0.1..4.3 %, 2026-09-30), then briefly "always in range" (USER-STATED 2026-10-05; checked against the data and rejected: 7 % of in-range spells flamed) | no chance (USER-STATED "dont make the mechanic based on chance. Look for the underlying conditions"): an eloader decides as a stand begins (all 232 flames 0.05..0.11 s after a switch into the stand, none after a walk's start) and flames then exactly when it has never been hurt (184 of 184; hurt 6 of 162), faces the target (facing away 3 of 151) and has its 275 ms-late feet in its sight box 500 x 350 (`ELOADER_SIGHT`); mechs turn only while walking (2527 eloader turns, none standing), so they stand facing the way they walked | done: egy_verify (5 checks); the opening replay matches the recorded mechs again |
| 30 | the rpg stopped with its centre on a wall's face and burst there, so half its napalm began inside the wall; a napalm that met a wall "landed" on its side and hung there; napalm started at 32 px/s down (USER-REPORTED 2026-10-05: the flames from the arrows "clip through the wall ... and don't spread out", "they dont stick to walls they just hit them and keep falling") | MEASURED (`egy_ai_napalm.py`): the napalm starts 13.6 / 19.9 / 26.2 px (q10/q50/q90) out from the face, never in it -- the rocket is stopped at its last 50 ms server tick before the wall (`_stop_short`: half its length plus up to one tick's travel); a napalm sent at a wall stops with its edge on the face and falls on down it; it starts with no vertical speed (6588 falls: v0 q50 -2.3 px/s, g 648) | done: `tools/egy_napalm_probe.tscn` 6/6 (starts 13.5 / 19.1 / 25.8) |
| 31 | (question) what ends a ship crouch in a drop rather than a run | MEASURED (`egy_ai_ship_crouch.py`, 1537 crouches): the hold separates them -- under 600 ms (q50 567) 112 of 122 dropped, 600 ms or more 22 of 1415; both mostly start from a run (so both show the crouch loop, not the squat). Most crouches on the ship stand up and run, in the game too (USER-REPORTED 2026-10-05 "the lizards crouch and then they just dont go through the platform": ours drop through every time they choose to, 60 of 60 on the moving ship) | measured; what decides drop vs run at a crouch's start is still open |
| 32 | a commando grenade was thrown at (±140, −200) px/s under the full object gravity from the start: it rose 30 px, and turned round at a floor up to a frame's fall above it (bounces 52..55 px) (found 2026-10-05 while writing EGY_HANDBOOK.md: the code kept an older 55° throw, not the 58° in the table above) | MEASURED (`egy_ai_grenade_throw.py`, 366 grenades): the first 50 ms leg is (±135.7, −216.8) px/s (134.8 right, 136.7 left) in every throw; each rising leg is 11.4 px/s slower than the one before (234.4 / 195.3 px/s², mean 228.8: 30 units/ms) through the 15th leg, then the object gravity (308 of 366 switch in the 16th leg, ~0.74 s in): the apex is 104.5 / 105.0 px (q10 / q50 of 340 clean throws) at 0.85 s. `GRENADE_VX` 135.74, `GRENADE_VY` −222.5 (DERIVED: the server moves a leg at its speed before gravity changes it), `GRENADE_RISE_GRAVITY` 228.88 for `GRENADE_RISE_TIME` 0.75 s; moved by each frame's mean speed, and turned where it touches a floor or wall | done: egy_verify (rises 103.9 px, peaks 0.82 s; bounces 52.47 px); kunai_stonebow_probe 149/149 |
| 33 | mechs never ran: a 1.42 s stand and a 1.63 s walk, turn after turn, whether hurt or not (§14 of the notes had seen "run 27..28 %" and called it a walk) (USER-REPORTED 2026-10-09: "the mechs ... never do their crouched dash mode") | MEASURED (`egy_ai_mech_dash.py`, 293 mechs): the "stand" was the CROUCH (clip 55) of the crouch-and-dash cycle a mech runs from its first hurt (105 of 105): 0.32 s after the hurt the crouch, the dash 1.426 s after it at 115.2 / 113.3 px/s the way it faces, stopping a tick after the late target is under 8 px ahead (1349 of 1747 stop ticks replayed right), a 1.63 s walk, again; at its platform's end it turns and crouches. Hurt in an attack, it crouches 0.55 s after the drill's clip, 0.07 s after the flames' (42). Never hurt, it walks on and stands only to attack (108 of 117); turned, it never drills or flames. After any attack's rooting it walks at once (`EgyEnemy._mech`, `_turn`, `_mech_cycle`, `_crouch`, `_mech_dash`; §8.1) | done; **unrun in Godot** (`egy_verify` `_mech_dash_checks`, 15 checks) |
| 34 | at a fight's start a batch's five enemies all walked off their landing on one tick (USER-REPORTED 2026-10-20: "in the godot, many enemies spawn at the same time, while in the real game they spawn slightly one after the other") | MEASURED (`egy_sh_spawn_start.py`, 1476 bay spawns): the batches appear on one tick in both; a real spawn shows the air pose, is out on its ledge at once or falls 25 px (by the ship's motion), then STANDS before its first move -- gun lizards q50 0.35 s (12 % straight off), shredders/engineers ~0.16 s, mechs 0.20, rovers 0.25..0.30 -- no attack in it (0 of 923); a shredder that stood steps first. `EgyEnemy.SPAWN_STAND`, `from_bay`, `EgyArena.SPAWN_ON_LEDGE` | done; `egy_spawn_start_probe` passes (gun lizards' stand q50 0.37 s, first move 0.50 s after appearing) |

**The opening replay** (`game/tools/egy_opening_replay.tscn`; scenarios in
`game/tools/replays/` from `egy_opening_extract.py`) plays a recorded
opening: the fighter along its recorded path, the mechs and barrels where the
room put them, the fighter's damage at the recorded times; then it compares
each mech's and berserker's events with the recording over REPEAT runs. The
one difference left: a barrel chain goes off 0.18..0.42 s earlier than
recorded in two openings (barrels 57, 53) -- the real client spawns the chain
with its own delays; UNRESOLVED (a barrel-chain capture would settle it).

Checks added to `tools/egy_verify.gd` (`_machine_checks`, unrun): the machine
each variant gets; the gunman's rooting (it first moves ≈1.87 s after the attack starts: ROOT_AFTER plus the next think tick; then it runs at top speed);
aim clips at −45/0/45°; shotgun pellets 3/4/5 at whole-degree headings within
±23°; neighbour wake (a lizard 200 px from a woken one wakes, one 450 px from
the nearest woken one does not); an engineer walking away faces its target; a shotgunner 60 px off
stands and fires. Two expectations were changed to the measurements: the
gunman bullet now leaves at frame 10 + the next tick (0.689 ± 0.03 s after
the clip starts), and the gunman's approach speed band is 100 ± 40 px/s (it
walks when it wakes, then chases in bursts cut by its rooting).

## 13. Open questions (UNRESOLVED)

1. The facing rule for waking (§6.1): the user's session and this set
   disagree. A capture that settles it: walk up to an idle group from BEHIND,
   stopping every ~100 px, then from the front.
2. The neighbour-wake radius and delay are measured on groups that were
   placed close together; whether a wall between blocks it is untested.
3. What decides at its start whether a ship crouch ends in a drop or a run (MEASURED 2026-10-05: the hold separates them, 567 vs ~658 ms, 122 vs 1415; the trigger is open).
4. The cover crouch on solid ground: what triggers it (target far and off
   level is all that is known).
5. Lizard–lizard spacing (they overlap; no data on avoidance).
6. Engineer cooldown (6 samples) and tail reach.
7. Wallers.
8. The ammo a crate gives (no 1.1.0 capture exists yet).
