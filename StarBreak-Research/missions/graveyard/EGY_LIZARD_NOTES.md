# Elite Graveyard lizards — running research notes

Started 2026-09-28. A running log: every finding is written here the moment it
is learned, with the command or file that produced it, before it is organised
into the spec (`EGY_LIZARD_BEHAVIOUR.md`). Nothing here is deleted; a finding
that later proves wrong is struck through and the correction is written under it.

Data examined:

- `research/egy_ai_20260926/egy ai/` — plugin 1.0.0 logs of 2026-09-25 (the
  set `EGY_BOSS_MEASURED.md` already used; only its solo visits were used there).
- `research/eGY/` — new logs of 2026-09-27 (pushed 2026-09-28 in 5cbacec9).

---

## 0. What the existing docs already say (before touching the data)

Source: `research/docs/EGY_BOSS_MEASURED.md` (updated 2026-09-26),
`research/docs/EGY_AI_CAPTURE.md`, `START_NEW_CONVERSATION_PROMPT.md`
"Elite Graveyard boss".

- Enemy set in `game/scripts/egy_enemy.gd`: "the eight scavengers, both mechs
  and the bomb rover". "Lizards" in the docs = the scavengers: gun lizards
  (gunman, commando, missiler, shotgunner, rpg), engineer, shredder,
  shredder-energy; berserkers are shredder / shredder-energy vids spawned from
  a dying loader. Sound prefixes: `lizard`, `elizard` (lizards),
  `scavengerloader` (mechs), `bombrover`.
- Stats table (MEASURED): gun lizards 750 hp / armor 0 / contact 30 / body
  25x45 / walk 37.8 run 154.2; engineer same but never runs; shredders 1000 hp,
  contact 40, walk 46.9 run 183.6; loaders 2000 hp armor 75 contact 35 40x80
  walk 23.4 run 115.2; rover 280 hp once armed, 16x16, 78.1.
- Measured right/left speed asymmetry: gun lizards 37.1/39.1 walk,
  152.3/154.3 run; shredders 44.9/46.9, 181.6/183.6; mechs 21.5/23.4,
  113.3/115.2 (px/s, right/left). Drones show the same 1950 vs 2000 units/tick
  split — it is the client's fixed-point rounding, not AI.
- Attack clip params: shots by aim param 2 up (target dy -316..-103), 3 level,
  4 down (+16..+272), aim snapped 0/±45°. Commando grenade param 27; rpg rocket
  param 2 (76/145), ngrenade 27. Shredder punch param 17 (858 ms, hitbox dmg
  60), tail param 22 (1584 ms, 50). Engineer tail 22 (1584 ms, 50).
- Cooldown floors (solo): gunman 1.776..1.793, commando 1.608..1.642,
  missiler 2.095..2.117, shotgunner 1.950..1.967, rpg 4.550..4.570,
  shredders 1.683..1.685. Engineer: unresolved.
- Reach q90 [level/above/below]: gunman 210/223/153, commando 275/232/265,
  missiler 248/208/172, shotgunner 226/242/316, rpg 232/192/144.
- Hazard (attacks/s in reach, off floor) [level/above/below]: gunman
  7.76/0.18/0.47, commando 2.94/0.24/0.60, missiler 5.94/0.15/0.27,
  shotgunner 5.00/0.15/0.23, rpg 1.86/0.16/0.15, engineer 0.56. "Level" = feet
  within 40 px.
- Hold range: gun lizards stand 57..98 % of the time within 300 px (level).
- Level bouts (egy_ai_bouts.py): runs toward 0.45 s (300..600 px), 0.79
  (600..1200), 0.84 beyond; pauses 0.41/0.22/0.17; brief back-steps. Close-in
  rates gun lizards 72.6/127.3/141.9 px/s; shredders 50.1/43.5/19.0/50.3 at
  100..300/300..600/600..1200/beyond.
- Target below and >~1000 px across: stand (87..94 % beyond 1200).
- Target above: no jumping at it (air 0..2 %); pace under it, turning a median
  500..780 px past it; shredders climb side walls (pose 2, x ~50 or ~2350)
  ~92 px/s up to feet y ~383, hang 0.07..1.57 s, drop.
- Engineers keep away (57..71 % of moving time away).
- Aggro (watcher, preboss): median first-reaction distance gunman 599,
  commando 692, missiler 572, shotgunner 592, rpg 610, engineer 628, shredder
  554, shredder-energy 544, loaders 505. Exceptions unresolved.
- Swoop jumps: at ship pose 2 (3.07 s into swoop) every floor lizard jumps;
  gun lizards/engineers straight up 0.084..0.117 s after, apex 96.9 px
  (356.6 px/s); shredders 0.30..0.43 s after, forward at run speed, apex
  130.4 px (414.0 px/s). Riders stay (55/56).
- Leaving ledges: 51 % off a ledge end, 30 % fall with row retract, 8 % jump,
  4 % drop alone; drop-through 0.0026 per riding lizard-second, after a crouch
  of 0.55..0.58 s.
- Berserkers: 56/57 loader deaths spawn one (79 % shredder, 21 % energy),
  1000 hp, z 5; appears feet 35 px above loader's feet, climbs straight up
  115.2 px/s for 34.6 px (0.30 s), leaps out the way the loader faced at run
  speed, apex +9.96, falls.
- Melee (solo): attack within ~60 px; punch |dx| median 29, tail median 52;
  <40 px: 41 punch / 14 tail; >=40: 33 tail / 11 punch.
- Muzzles (front-x, y from feet) — see EGY_BOSS_MEASURED "Muzzles".
- Drops: 24x24, 0.1..0.2 s after kill at dead enemy centre, 15 s life;
  medkit 10/193, ammo 11/193, credits 13, gear 3.
- Object gravity 656 px/s^2, fall cap 312.5 px/s (from Drops section).
- Shots pass through the player (441/494 lived on >300 ms).
- Open (docs): aggro rule exceptions, engineer cooldown, lizard pathing when
  the target is high, ammo per crate, which variants drop, missing berserker.

## 1. Data files and format

(filled in below as learned)

### 1.1 Row format (learned from `research/tools/sbpe/egy_ai_capture.py`)

- Units: `x`,`y` are mPixel (512 per logical px), top-left of the box;
  `wd`,`ht` mPixel. Feet = (x + wd/2, y + ht). `t` = server sub-world ms of the
  fighter's client; `mt` = the fighter's own sub-world ms. Velocities in `mv`
  are 256ths of mPixel per ms: 131.072 units per logical px/s.
- `sp` object appeared (vid, box, `own` ownertype: 2 = enemy, 1 = player, 0 =
  neutral/ghost; `face`, `z`, `hp`/`mhp`, `dmg`, `hbd` hitbox damage, `lt`
  lifetime, `ter`, `blk`, `arm`, `pose`, `pt` posetime, `an`, `mv`, `cr` creator
  id, `gt` server create time, `pre` = already there when the capture began).
- `st` changes of pose / face / hp / mhp / hbd / dmg / blk / ter / arm / wd / ht
  / inv / vid; `an` = [animid, length ms, loop, pos, ganim] where ganim is the
  clip state the server named; `re` = the same clip restarted; `pt` posetime
  with a pose change. A row carries the object's x,y at that frame.
- `mv` the server's movement order: `why` new|change|restart|end, `mv` = {hb
  bits; `to` Linear {x,y,pos,dt,sx,sy}; `vel` {vx,vy,ax,ay,minx,miny,maxx,maxy};
  `wp` waypoints; `ell`; `fol`; `lerp`; `sin`; `rel` relative-to object}.
- `ps` positions every 50 ms while an actor moves; `go` object gone (`why`
  destroy reason: 0 none, 1 internal, 2 hitpoints, 3 shield, 4 damages, 5
  blocked, 6 lifetime, 7 cancel; `note` 'replaced'); a fighter's kill reaches
  its own client with no reason.
- `pl` fighter every 33 ms and on change (x, y, vx, vy, hp, pose, face, an,
  `yb` on ground, inv, wd/ht/mhp; `am` ammo only from plugin 1.1.0).
- `hu`/`he` fighter lost/gained hp, `near` = objects within 40 px
  ([id, vid, dx, dy from the feet in lpx, alive, world]).
- `room` row: the fighter changed room INSIDE one file. **Each room's `t`
  restarts at 0** (a new sub-world). The header's `room` names only the first
  room, and so does the filename (`egy_ai_preboss_20260927_222222` holds 205.6 s
  of preboss then a 251.3 s BOSS fight). `egy_ai_report.Capture` reads only the
  header's room and merges the two clocks -- do not use it on multi-room files.
- `net` rows: `al` = allies in the room. Solo = `al` 0 throughout.
- Pose numbers (report's POSES): 1 air, 4 stand, 5 walk, 6 run, 7 crouch;
  pose 2 = wall climb (shredders, from EGY_BOSS_MEASURED). Others: to learn.

### 1.2 Inventory (`tools/egy_analysis/egy_lz_inventory.py`, 2026-09-28)

**Every file in both folders is plugin 1.0.0** (the new 2026-09-27 set too),
so no file has ammo (`am`) or ammo-gain (`ag`) rows: the ammo per crate
cannot be measured from either folder.

`research/eGY/` (2026-09-27, 10 files):

| file | rooms | allies | lizards |
| --- | --- | --- | --- |
| 221955 | preboss hulkHard seed 377915147, 3.6 s | 0 | 21 |
| 221959 | preboss seed 1509230869, 4.6 s | 0 | 6 |
| 222004 | preboss seed 1711708944, 74.6 s | 0 | 0 (an empty room) |
| 222119 | preboss seed 1509230869 again, 0.6 s | 0 | 6 |
| 222119_2 | preboss seed 377915147 again, 5.8 s | 0 | 21 |
| 222125 | preboss seed 1567858469, 13.1 s | 0 | 61 |
| 222139 | preboss seed 377915147 again, 6.0 s | 0 | 17 |
| 222145 | preboss seed 470493884, 37.2 s | 0 | 65 |
| **222222** | **preboss seed 377915147 205.6 s, then BOSS seed 1623144407 251.3 s** | 0 | 14 + **113** |
| 223118 | preboss hulkHard seed 1728907198, 67.7 s; gzip CUT SHORT (no end row, readable to 67.7 s) | <=1 | 16 |

=> **A third SOLO boss run** (222222's second room, 251 s, 113 lizards incl.
bay spawns) that `EGY_BOSS_MEASURED.md` has never seen, and ~350 s of solo
preboss. The same preboss seed (377915147, hulkHard) was entered 4 times.

`research/egy_ai_20260926/egy ai/` (2026-09-25, 44 files): the set
EGY_BOSS_MEASURED used. Boss: 210531 (424 s, solo), 212054 (125 s, <=1
ally), 212621 (294 s, <=3), 213450 (165 s, solo), 214034 (358 s, <=2).
39 preboss visits, several revisiting a seed, allies 0..31 (211644 / 211711
had 16..31 allies -- a crowded public room).

Solo boss runs across both folders: 210531, 213450, **222222/boss**.

Enemy vids seen with own=2 over everything: rpgscavenger 662, commando 260,
shotgunner 258, shredder 254, missiler 251, gunman 238, shredderenergy 209,
engineer 192, sdrone 99, bdrone 98, scavengerloader 97, eloader 86,
**scavengerwaller 15, scavengerwallerenergy 13** (preboss only; fire
`cannonshot` / `cannonshotenergy`; never mentioned in EGY_BOSS_MEASURED). Also
preboss-only: loaders make `seekercanister` -> `miniseeker` -> `minispawn`.
Spawn ghosts in the boss room carry lizard vids with own=0 (not enemies).

## 2. What `game/scripts/egy_enemy.gd` does today (read 2026-09-28, 1315 lines)

No commented copy exists in `research/scripts_commented/` for any `egy_*.gd`;
the game's own file carries the comments.

- One `EgyEnemy` (CharacterBody2D, origin = feet) for all 8 lizards + 2 mechs +
  rover. Templates: SHOOTER (gunman, commando, missiler, shotgunner, rpg),
  PATROL (engineer), MELEE (shredder, shredder-energy), MECH, ROVER.
- `VARIANTS` [hp, armor, contact, size, walk, run, jump take-off, template];
  gravity 656.1279 px/s^2 (86 units/ms), fall cap 312.5 px/s.
- Spawn: random facing, cooldown rand 0.3..1.0 s, idle (`_aggro` false).
- Aggro (`_engaged`): Euclidean distance <= AGGRO_RANGE[vid] (feet to feet),
  or any damage. Once aggro, never loses it. No line of sight.
- Shooter per frame: if not engaged -> stand. rel = level/above/below by
  |dy|<40. Below and |dx|>1000 -> face, stand. Fire if cooldown<=0, on
  floor, |dx|<=ATTACK_REACH[rel], and Poisson(ATTACK_HAZARD[rel]). Else move:
  above -> `_pace` (run, turn PACE_PAST 100..1150 px past target); level ->
  stand if |dx|<=300 else LEVEL_BOUTS; below -> BELOW_BOUTS.
- Fire: aim = target feet - 16 px, snapped to 0/±45° on the facing side;
  param 2/3/4 from the snapped angle; shot created SHOT_DELAY after the attack
  begins (gunman 0.681, missiler 0.676, shotgunner 0.699, commando shoot 0.766
  / throw 0.953, rpg shoot 1.283 / throw 1.535). Attack lengths used: shoot
  1.056 s, commando throw 1.386, rpg shoot 1.584, rpg throw 2.112. During an
  action velocity.x = 0. Cooldown drawn uniform in COOLDOWN[vid] at the start.
- Commando throw chance 144/281; rpg rocket 76/145; shotgunner pellets from
  [3,3,3,4,4,5,5,5], spread ±15° uniform (DERIVED).
- Melee: level -> attack within 60 px & |dy|<=37 (tail chance by distance);
  within 60 stand; <100 run in; else LEVEL_BOUTS (MELEE). Below -> bouts;
  above -> pace + wall climb (CLIMB_SPEED 92, top y 383, hang 0.07..1.57).
- Engineer: tail if |dx|<=86, -171<=dy<=0, hazard; level & |dx|<1200 -> walk
  away; else `_hold` (DERIVED stand/walk timers).
- Swoop jump, drop-through (crouch 0.55..0.58, LEDGE_DROP_RATE roll), berserker
  emerge: implemented.
- Not implemented / not modelled at all: hit reaction (flinch/knockback), death
  animation/corpse, target choice among several players, facing rules beyond
  "face target / face move direction", lizard-lizard spacing, jumping up to
  ledges (other than the swoop), preboss room pathing, wallers.

## 3. Catalog (`tools/egy_analysis/egy_lz_catalog.py`, all 55 room segments)

Loader: `tools/egy_analysis/egy_lz_lib.py` (splits files by room, reads cut
gzip, caches). Catalog over every lizard life in both folders (own=2): rpg 662,
commando 260, shotgunner 258, shredder 254, missiler 251, gunman 238,
shredderE 209, engineer 192, waller 15, wallerE 13.

### 3.1 Poses -- what each value means ON A LIZARD

Client enum (`tools/sbpe/egy_recorder.py` POSE_NAMES): 1 air, 2 fly_horiz,
3 fly_vert, 4 stand, 5 walk, 6 run, 7 crouch (8 hold, 9/10 climb never seen).

- **3 (fly_vert) = a JUMP, the whole of it, take-off to landing.** Not only the
  rise: e.g. boss 210531 t=108232, a commando, gunman and rpg side by side jump
  on the same tick (the swoop): y 224 -> 125.7 (98.3 px up) and land at 109351
  (1.12 s), x unchanged; pose goes 4 -> 3 -> 6 (stand, jump, run on landing).
  The pose row arrives ~50 ms after the first rising sample (pt 7).
  Gun lizards: pose-3 durations q10 267 / q50 925 / q90 1083 ms; engineers
  q50 1066. Shredder pose 3 is a long leap (dx q50 200 px, up to 516).
- **1 (air) = falling WITHOUT having jumped** (off a ledge end, dropped
  through, spawned in the air, knocked?). Never rises (rise 0 in 100 %).
- **2 (fly_horiz) = the shredders' wall climb** (EGY_BOSS_MEASURED calls it
  "climb"). Only shredders.
- **7 crouch** on gun lizards: ~0.65 s (q10 565, q50 653, q90 809 ms). 1057
  crouches; transitions run->crouch->run 607, run->crouch->air 113 (a drop),
  stand->crouch->stand 100. So most crouches are NOT drop-throughs. TO STUDY.
- Engineers never crouch (1 case) and never run (pose 6 never seen). Shredders
  never crouch.
- Wallers crouch for ~1.6 s (q50 1584 ms) from stand, then stand.

### 3.2 Spawn properties (sp rows)

- Every lizard: size 25 x 45, `mhp` -1 (max hp not sent), armor none, lifetime
  -1, facing 0 or 180 only (0 = right, 180 = left).
- Full-strength: gun lizards / engineer / wallers hp 750 dmg (contact) 30;
  shredders hp 1000 dmg 40.
- **Half-strength lizards exist**: hp 375 dmg 20 (gun lizards, engineer,
  wallers) and shredders hp 500 dmg 30. Commando 31, shotgunner 29, missiler
  28, gunman 24, shredder 14, shredderE 10, engineer 9, waller 4+2. TO CHECK:
  which rooms (zone `hulk` vs `hulkHard`?).
- z 5 = a berserker (shredder 57+, shredderE 16+); z 0 otherwise.
- Odd hp values at spawn (e.g. 570, 26) = already damaged when the capture
  began or on re-entry.

### 3.3 Animation clips per variant (animid, ganim=clip state; length ms)

ganim names (ANIM_NAMES in egy_recorder.py): 2 shoot, 3 shoot2, 4 shoot3,
12 launch, 17 slash, 22 swing, 27 throw, 28 throw2, 32 lob, 55 interact,
56 interact2. An `an` of None = the clip was cleared (back to pose art).

| variant | clips |
| --- | --- |
| gunman | (10,2) up 1056; (12,3) level 1056; (14,4) down 1056; (13,3) 1320 from crouch x2 |
| commando | (9,2) up 1056; (11,3) level 1056; (13,4) down 1056; (0,27) throw 1386; (14,4) 1452 from crouch x1 |
| missiler | (10,2) up 1056; (12,3) level 1056; (14,4) down 1056; (11,2) 1320 from crouch x2 |
| shotgunner | (10,2) up 1056; (12,3) level 1056; (14,4) down 1056; (13,3) 1320 from crouch x1 |
| rpg | (12,2) rocket 1584; (0,27) throw 2112; (13,2) 1848 x1 |
| engineer | (3,22) tail 1584 (only 23 in all data) |
| shredder / shredderE | (2,17) punch 858; (4,22) tail 1584; (10,55) interact 528 at a wall climb's start; (8,56) interact2 5346 started while RUNNING (372 + 283) |
| waller | (1,28) throw2 1056; (8,32) lob 1056 |
| wallerE | (8,32) lob 1056; (9,32) lob 1320 (from crouch) |

- Attack clips start in pose stand almost always (air 2..8 %, jump pose few).
- A shot clip from CROUCH exists and is longer (1320 / 1452 ms): a crouching
  shot. Rare (1..2 per variant).

### 3.4 Movement orders

Every lizard movement order is a `to` Linear (no vel, wp, ell, follow, sin):
the server streams one ~50 ms leg at a time (dt 36..70 ms, x/y target and
start), a `change` every tick while it moves, `end` when it stops. Walking,
running, jumping and falling are all streamed this way -- server-side physics,
the client only interpolates. So the positions ARE the server's simulation.

### 3.5 Tiers: Elite vs regular Graveyard

Half-strength lizards (gun lizards / engineer / wallers 375 hp, contact 20;
shredders 500 hp, contact 30) occur ONLY in zone `hulk` rooms (205604, 211253,
211417) and the rooms entered right after them with a blank zone (205608,
211259): the regular Graveyard. Every `hulkHard` room and every boss room is
full strength (750/30, 1000/40). `egy_lz_lib.Seg.tier` = 'elite' | 'normal'.
Behaviour numbers below use ELITE rooms only unless stated.

## 4. Physics (`tools/egy_analysis/egy_lz_physics.py`, `egy_lz_jumps.py`; elite rooms)

- **Ground speeds are exact and constant, per family and direction** (px/s,
  right / left; mode of 10^4..10^5 legs, >95 % of legs):
  gun lizards walk 37.1 / 39.1, run 152.3 / 154.3; engineers walk 37.1 /
  39.1 (never run); wallers walk 37.1 / 39.1, run 152.3 / 154.3; shredders
  walk 44.9 / 46.9, run 181.6 / 183.6. The 2 px/s right/left split is the
  client's fixed-point rounding (same on drones); an implementation can use
  one value (38.1, 153.3, 45.9, 182.6) or keep the split.
- **No acceleration**: the first moving leg after standing is already at full
  walk/run speed (gun run 380/383 legs at 152/154; shredder walk 577/587).
  Stopping is instant too (the next leg is 0).
- Standing lizards with nonzero leg speeds (23, 52.6, 81.3, 104.8, 112,
  126.8, 230.4 px/s) = riding the Dropship's ledges (ship leg speeds).
- **Gravity 654.6 px/s^2** (fit median over 1706 gun-lizard jumps, q90 656.7)
  = the known object gravity 656.13 (86 units/ms). **Fall cap 312.5 px/s**
  exactly (40960 units), reached in most long falls.
- **Jump** (pose 3), parabola fitted on the streamed legs:
  gun lizards take-off q50 356.0 px/s (q90 358.8), apex q50 96.9 px (q90
  98.4), straight up (|vx| q90 21 px/s; 83 of 960 boss and 49 of 746 preboss
  jumps had vx > 30); engineers the same (355.9, apex 96.8, vx 0);
  shredders take-off 408.2 (q90 414.0), apex 130.1 (q90 132.1), forward at
  their run speed (|vx| q50 181.6). Wallers: few jumps (13, preboss).
- Time in the air: see 3.1 (gun ~0.93..1.08 s to the same height).
- Jumps are NOT only the swoop: 746 gun-lizard jumps in PREBOSS rooms (no
  ship) and 960 in boss rooms; the fighter was ABOVE at 1384 of 1706 take-offs.
  q10 of (landing y - take-off y) is -80 px: many land ~80 px HIGHER (onto a
  ledge). => lizards jump up to platforms. TO STUDY (next).

### 1.3 Two more file-format traps (found 2026-09-28)

- **A new room's rows start BEFORE its `room` row.** In 222222 the server
  clock falls from 205604 to 0 at line 3754 (the boss sub-world), but the
  `room` row naming the boss comes at line 3919 (t=189). Split a file where
  the clock jumps back, not at the `room` row.
- **Rooms of the same kind are not named at all.** The plugin keys a capture
  on (ClientWorld, serverSubWorld addresses, worldId); when the client reuses
  them for the next room the file just continues, and a `room` row is written
  only if the KIND changes. 5 old files hold an unnamed preboss->preboss change
  (210229, 211644, 211711, 211735, 212456): same kind, seed unknown.
- After both fixes (`egy_lz_lib.parse`): 60 room segments. Elite boss 6 (solo
  3: 210531, 213450, 222222#1), elite preboss 39 (solo 16), regular-Graveyard
  preboss 5, lizard-less 10.

## 5. Qualitative reads (`tools/egy_analysis/egy_lz_timeline.py SEG ID`)

### 5.1 rpg 178, preboss 210318 (solo)

- Placed on a ledge, pose air -> stand at t=57 (spawned 0.06 s above its
  floor?). Stood 13.2 s; woke when the fighter was dx -506, dy -96 (Euclid
  ~515) -- by WALKING toward it (39.1 px/s), not running.
- Movement orders arrive as ~50 ms legs; an `end` followed by `new` within
  ~17 ms is only a leg boundary, not a stop (pose stays walk).
- At dx ~-306 it stood 50 ms, walked on, then turned and walked AWAY
  (19432, fighter dx -269) for ~4 s, then back.
- 24092: jumped straight up (fighter 91 px above) onto a ledge 64 px higher,
  then ran (154 px/s) end to end on that 96 px ledge, turning at each end
  (never ran off), in a pit between walls. Fired its rocket (clip 12 ganim 2,
  1584 ms) standing, fighter dx -169 dy -57; the `hulk.rpg` was created
  +1301 ms into the clip.
- **Dither at a ledge end**: from 32219 for >2 s, face and velocity flip
  every ~50 ms (+152.3 / -154.3 px/s) at x 1575..1583, the ledge's left end
  (1568), with the fighter 510 px to the left and 32 px above, beyond the end.
  It wants to go toward the fighter, will not step off, turns, and turns back
  on the next decision. A server artefact worth reproducing: it is what the
  real game looks like.

### 5.2 shredder 180, preboss 210318 (solo)

- Placed, stood 13 s; woke at dx -490, dy -133 (Euclid ~508) by WALKING
  (46.9) for 1.95 s, then ran (183.6).
- **Shredders always walk ~100 ms before a run** (stand -> walk 100 ms ->
  run): the catalog's shredder walk median 100 ms and stand->walk 1791,
  walk->run 1697 transitions. After landing they stand ~250..300 ms first.
- **Wall loop, target above and behind a wall** (fighter dx -83..-129, dy
  -77..-96, up behind the wall at x 1216..1232 with a ceiling at y 480..496):
  run toward it -> leap (pose 3) into the wall -> cling (pose 2) and play
  clip (10, ganim 55 'interact', 528 ms) -> spring off BACKWARDS, away from
  the wall, at run speed with vy +15.6 (pose 3) -> land 45 px out -> stand
  ~250 ms -> walk ~100 ms -> run at the wall again. Cycle ~1.7 s, repeated 5x.
- Reaching the wall on foot (26809): clip (8, ganim 56 'interact2', 5346 ms)
  starts at the wall, pose 2, climbs straight up at 95.7 px/s until its head
  meets the ceiling (19 px here), then clip 55 (528 ms) and the same spring off.
  => ganim 56 = the climb loop, ganim 55 = let go / push off.
- 39272: a forward leap with vy -365 (take-off); hit for 421 mid-air (hp 1000
  -> 579) -- no visible reaction in pose.
- With the fighter 400..700 px away and 32 px above (the "level/above"
  border), it WALKED back and forth on its ledge (44.9 / 46.9), turning at the
  ledge's ends, for >5 s.

### 5.3 engineer 104, preboss 210318 (solo)

- Woke only when the fighter came to dx -294, dy -44 (Euclid ~297) -- NOT at
  the 628 px in AGGRO_RANGE. Walked toward it 0.9 s.
- Hit twice (750 -> 470 -> 128), then WALKED AWAY (+37.1 px/s) while STILL
  FACING the fighter (no face change): engineers back-pedal. Stood, died.

### 5.4 gunman 489, boss 213450 (solo)

- Bay spawn: appears in the air at the bay (pose 1), falls to the floor
  (0.83 s), walks 116 ms, then runs toward the fighter (level, dx +995).
- Level and far: one long run at 152.3/154.3 px/s straight at the fighter,
  reversing when the fighter changes side. Stops between runs are ONE tick
  (stand 50 ms) -- decisions every 50 ms server tick.
- Fighter above on the ship (dy -300..-750): runs back and forth under it
  across the whole floor (turning ~1000..1300 px past it or at the wall).
- Turned toward the fighter (dx +174, dy -36 = level by the 40 px rule),
  stopped and shot on the same tick (clip ganim 3 level, bullet at +667 ms),
  stood 750 ms after the clip ended, then ran again.

## 6. Occupancy while awake (`tools/egy_analysis/egy_lz_moves.py --solo`)

Per 50 ms tick, awake (bay spawns at once; placed ones from their first
reaction), grounded (pose 4/5/6), not in an attack clip, elite solo rooms;
ship-ledge riders' velocity taken relative to the Dropship. walk = 5..100
px/s, run >= 100. "+" toward the fighter's side, "-" away.

Gun lizards (5 variants pooled), % of ticks:

| rel | \|dx\| | ticks | stand | walk+ | walk- | run+ | run- |
| --- | --- | --- | --- | --- | --- | --- | --- |
| level | 0-50 | 623 | 59 | 21 | 15 | 1 | 3 |
| level | 50-100 | 1219 | 78 | 11 | 5 | 3 | 2 |
| level | 100-200 | 3531 | 73 | 11 | 2 | 11 | 3 |
| level | 200-300 | 3342 | 56 | 7 | 3 | 28 | 5 |
| level | 300-400 | 2174 | 26 | 8 | 5 | 53 | 8 |
| level | 400-600 | 4847 | 18 | 7 | 5 | 62 | 8 |
| level | 600-800 | 5603 | 7 | 4 | 2 | 80 | 7 |
| level | 800-1200 | 10279 | 3 | 2 | 1 | 89 | 5 |
| level | 1200+ | 5885 | 5 | 1 | 1 | 89 | 3 |
| above | 0-50 | 9335 | 10 | 2 | 2 | 42 | 44 |
| above | 100-200 | 20840 | 9 | 3 | 3 | 46 | 40 |
| above | 400-600 | 39302 | 6 | 4 | 3 | 47 | 41 |
| above | 600-800 | 43444 | 30 | 2 | 2 | 35 | 31 |
| above | 800-1200 | 43020 | 3 | 2 | 2 | 50 | 42 |
| above | 1200+ | 29990 | 7 | 5 | 6 | 47 | 35 |
| below | 0-50 | 895 | 7 | 35 | 33 | 12 | 12 |
| below | 100-200 | 2118 | 14 | 31 | 36 | 10 | 10 |
| below | 400-600 | 3578 | 10 | 34 | 35 | 15 | 7 |
| below | 800-1200 | 4178 | 6 | 25 | 26 | 23 | 19 |
| below | 1200+ | 2645 | 17 | 30 | 31 | 13 | 11 |

(full table incl. every band: run the script.)

Shredders: level 0-50 stand 60 %; level 50..1200 run+ 27..56 % AND run- 18..33 %
(they run away a lot even level); walk+ grows with distance (23..34 % at
400..800). Above: run+/run- ~40/40 at every distance (pacing). Below: walk
dominates; far below (800+) walk- 43..49 %, run- 0 %.

Engineers: stand 22..41 % level, 33..48 % above; walk- 53..66 % (level
50..800), walk+ 2..9 %; stand 66..84 % beyond 800..1200 px.

Facing:
- gun lizards standing face the target 73 % (26396 / 36361); walking and
  running face the move direction 98.4 % / 99.7 %.
- **engineers walk BACKWARDS: facing opposite to their motion in 10548 of
  11644 walking ticks (91 %)** -- they back away from the target facing it.
- shredders standing face the target 87 %; moving face the move dir 98..100 %.
- wallers: walk 99.6 % facing the move dir (few samples, preboss only).

## 7. Crouching (`tools/egy_analysis/egy_lz_crouch.py`; elite rooms)

Pose 7 on gun lizards is three different things:

1. **Drop-through intent on a one-way ledge.** Comes out of a RUN mostly
   (506 of 650 with the target below). Static preboss ledges: the crouch ends
   in a drop through the ledge 89 % of the time with the target below (45),
   75..83 % otherwise; crouch length before a drop 543..611 ms (q50 566) --
   matches `DROP_CROUCH` 0.55..0.58.
   **On the Dropship's ledges most crouches do NOT drop**: of 840 (all
   families, all boss runs), 252 (30 %) went through their ledge (measured
   against the ledge's own top, the ship moves) and 588 (70 %) stood up and
   RAN (584 of 588 next pose run). Stayed-crouches last q50 658 ms (q10 616,
   q90 700); drop-crouches q50 617. After a crouch that stayed (gun
   lizards, 683): 88 % run TOWARD the target's side; within 3 s 63 % are
   still on that ledge, 28 % ran off its end, 6 % dropped later, 3 % jumped.
   The target at the crouch's end was below 386, above 180, level 117.
   Ship crouches are often simultaneous: 541 of 840 within +-60 ms of another
   lizard's (up to 6 together) -- consistent with all riders reacting on the
   same tick to the target going below. 525 of 840 happen with the ship
   still (not tied to its moves).
2. **The crouching shot**: clips (13,3)/(11,2)/(14,4) of 1320..1452 ms start
   IN pose 7 (e.g. missiler 79, preboss 222125: fell onto the floor, landed
   crouched and fired up at a fighter 320 px above; pose back to stand ~700 ms
   into the clip). Rare: 6 in all data.
3. **Crouch on SOLID ground from standing**: 89 with the target above, 23
   below, 6 level; never goes down; q50 1.08 s (above) / 0.86 s (below), up
   to 4.2 s; the target far (|dx| q50 2278 above, 1590 below). Wallers do the
   same (q50 1.59 s). An idle/cover crouch? TO CHECK what triggers it.

Engineers never crouch (1 case); shredders never.

## 8. Attacks (`tools/egy_analysis/egy_lz_attacks.py --solo`; 3 solo boss runs + solo elite preboss)

Counts (solo): gunman 151, commando 237, missiler 304, shotgunner 173, rpg
182, engineer 8, shredder 77, shredderE 52, waller 2, wallerE 1.

### 8.1 Timing is frame-exact (66 ms frames)

Every clip length is a whole number of 66 ms BPB frames: 1056 = 16, 1320 =
20, 1386 = 21, 1452 = 22, 1584 = 24, 1848 = 28, 2112 = 32, 858 = 13, 528 = 8,
5346 = 81. **Each shot is created at a fixed frame of its clip, then on the
next 50 ms server tick** (spread 0..55 ms):

| clip | shot | created at ms into the clip (min / q50 / max) | frame |
| --- | --- | --- | --- |
| gunman up/level/down | sgmbullet | 661 / 671..705 / 715 | 10 (660) |
| missiler up/level/down | smissile | 661 / 673..700 / 715 | 10 |
| shotgunner level, down | sshot x3..5 | 661 / 673..705 / 714 | 10 |
| **shotgunner up** | sshot x3..5 | 727 / 760 / 781 | 11 (726) |
| commando up/level/down | sgmbullet | 727 / 760..769 / 786 | 11 |
| commando throw (0,27) | boundinggrenade | 925 / 955 / 990 | 14 (924) |
| rpg rocket (12,2) | rpg | 1255 / 1280 / 1313 | 19 (1254) |
| rpg throw (0,27) | ngrenade | 1520 / 1541 / 1572 | 23 (1518) |
| missiler crouch shot (11,2) 1320 | smissile | 955 / 965 | ~14.5? (2 only) |
| waller / wallerE lob (8,32) | cannonshot(energy) | 765 | (1 each) |

`SHOT_DELAY` in egy_enemy.gd uses the medians (0.681 ...): right within a
tick. Exact rule: frame N start + next server tick. A lizard killed before
that frame never fires (died during the clip: gunman 15, rpg 20, ...).

### 8.2 The attack starts out of a run, facing the target

- Pose the tick before an attack starts: gun lizards `run` 47..86 %
  (gunman up 45/59, missiler up 76/94, rpg rocket 51/92), else stand; the
  lizard stops and starts the clip on the same tick (no slow-down).
- It turns to face the target on that tick: facing the target at the start
  90..97 % for level shots (gunman 71/74, missiler 177/186, shotgunner
  83/85); 70..80 % for up shots (the target is often right overhead).
- **Every shot flies the way the lizard faces when the shot is created**
  (100 %, 1300+ shots); ~10 % end up going away from the target because it
  crossed over during the wind-up.
- Shredders: punches come out of a WALK (gunman-style stop not needed:
  walk 31/39, 18/25), tails out of a RUN (30/38, 22/27).

### 8.3 Rooted for the whole cooldown

**The first movement after an attack starts comes at the cooldown floor, not
at the clip's end** (ms from the attack's start to the first walk / run /
jump / crouch / fall, q50): gunman 1810..1816, commando 1618..1656 (shots),
missiler 2139..2172, shotgunner 1996..2012, rpg rocket 4509 (q90 4614),
shredder 1606..1612, engineer 2103. After the clip ends the lizard STANDS
out the rest (gunman 1056 + ~750, missiler 1056 + ~1100, rpg 1584 + ~2950).
The earlier outliers (min 52..568 ms) are falls/jumps forced on it (ledge
retracts, swoop). The next attack can start right at the floor (next attack
q10 = floor). **egy_enemy.gd frees the lizard at the clip's end: wrong.**

### 8.4 What each clip fires (initial motion from the shot's spawn row)

- `sgmbullet` (gunman, commando): exactly 0 deg or +-45 deg from the facing,
  228.9 px/s (1500 units... vel 21213,21213 at 45), dmg 35, lifetime 4500,
  2560 mPx box (5 x 5 px). Centre created at (front x, y from feet): level
  (27..30, -30..-34.5), up (20..25, -44..-47), down (24..27, -15..-23).
- `sshot` (shotgunner): 137.3 px/s, dmg 35, lt 4000, 4 x 4 px; 3, 4 or 5
  pellets per shot in equal thirds (26/24/26 level, 27/26/21 up); integer
  degree headings scattered about the aim (level about 0, up about 45..50,
  down about -45..-60). See 8.6 for the spread.
- `smissile` (missiler): streamed (homing), first leg 56.6..64.9 px/s at
  about the aim angle; dmg 35, lt 40000.
- `boundinggrenade` (commando throw): **not aimed: always 57.8..58.1 deg up,
  256.3 px/s** (107 of 107 measured), dmg 35, lt 8000; created at (6.8,
  -39.8). Streamed (it bounces).
- `rpg` (rpg rocket): horizontal, 80.3..83.5 px/s at launch (vx -10624..
  -10828 units), accelerating ax 12 units/ms^2 (91.6 px/s^2) to max 40000
  units (305 px/s); dmg 30, lt -1; created at (36.6, -25.5).
- `ngrenade` (rpg throw): **not aimed: 55.7..56.3 deg up, 167.8..173.5 px/s**
  (vx 12500 units = 95.4 px/s, vy -18125..-18550), gravity ay 25 units/ms^2
  = 190.7 px/s^2, dmg 30, lt 1500; created at (29.9, -45.3).
- `cannonshot` / `cannonshotenergy` (wallers' lob): 304.8 / 308.0 px/s at
  74..78 deg (1 each).

### 8.5 Which aim (`tools/egy_analysis/egy_lz_aim.py`, 1609 aimed shots, elite)

- Aims: level 814, up 637, down 158.
- Against the fighter's LIVE position no dy or angle rule fits better than
  14.5 % errors. **Against the fighter's position 275 ms earlier** (the delay
  the homing missiles showed, EGY_BOSS_MEASURED "The missiles see the player
  275 ms late") the angle rule fits best: angle from the lizard's feet to the
  target's feet, **diagonal (up / down) when |angle| > ~25 deg** (best 25.5;
  22.5 = nearest-of-three is within noise), else level: 8.7 % errors (lag 0:
  16 %, 100: 12.7 %, 200: 9.6 %, 275: 8.7 %, 400: 11.7 %, 700: 19.8 %).
  A dy-only rule is worse at every lag (best 10.3 %: up if dy < -88, down if
  dy > 48). => the server's lizards see the player ~275 ms late, like its
  missiles; implement the aim on a 275 ms-old target position.
- The shot's angle is exactly 0 / +-45 deg for bullets; the aim is snapped.

### 8.6 Shotgun spread

Pellet heading minus the aim (0 / +45 / -45): **uniform integer degrees in
[-23, +23]** (1503 pellets; flat histogram; min -23, max 23, mean ~0), each
pellet independent -- the same +-23 as the turrets' scattershot. The build's
`SHOTGUN_SPREAD` = +-15 (DERIVED) is too narrow. Pellet count 3 / 4 / 5 in
equal thirds (the build's [3,3,3,4,4,5,5,5] weights 3 and 5 too heavily).

### 8.7 When they attack: per-tick chance (`egy_lz_hazard1d.py`, `egy_lz_hazard.py`; elite, all rooms)

A "free tick" = a 50 ms tick with the lizard awake, grounded (stand / walk /
run), not in a clip, and at least its cooldown floor since its last attack
start. The target position is the server's view, 275 ms late. Chance (%)
that an attack starts on that tick, with the number of free ticks:

relations: level |dy| < 40; above -300..-40; far above < -300; below
40..300; far below > 300.

gunman
| rel | 0-50 | 50-100 | 100-150 | 150-200 | 200-250 | 250-300 | 300-350 | 350-400 | 400+ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| level | - (14) | 21.7 (23) | 11.4 (44) | 28.4 (74) | 12.1 (190) | 9.1 (219) | 0.7 (269) | 0.3 (291) | 0.1 (8266) |
| above | 7.6 (250) | 10.2 (294) | 6.7 (345) | 5.9 (542) | 3.6 (615) | 1.8 (736) | 0.2 (809) | 0.0 | 0.0 |
| far above | 0.3 | 0.0 | 0.0 | 0.0 | 0.1 | 0.0 | 0.0 | 0.0 | 0.0 |
| below | 3.5 (115) | 2.1 (95) | 6.2 (113) | 1.5 (132) | 2.8 (145) | 0.6 (156) | 0.0 | 0.0 | 0.1 |
| far below | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0.1 |

commando: level 15.4 / 9.5 / 19.4 / 20.4 / 15.1 / 4.2 / 0.2 / 0 / 0.1;
above 7.7 / 9.6 / 7.0 / 6.9 / 4.1 / 1.6 / 0.2 / 0.1 / 0.1; below 4.8 / 4.4 /
8.5 / 4.5 / 2.6 / 0.4 / 0.4 / 0 / 0.2; far above / far below ~0.
missiler: level 21.4 / 23.4 / 32.4 / 27.4 / 17.9 / 5.7 / 0.4 / 0 / 0.1;
above 6.8 / 7.0 / 5.7 / 4.4 / 3.3 / 1.9 / 0.1 / 0 / 0; below 3.1 / 2.7 / 0.8
/ 0.8 / 1.2 / 0.9 / 0.3 / 0 / 0.1.
shotgunner: level 3.1 / 16.7 / 25.5 / 26.1 / 14.2 / 5.9 / 1.3 / 0 / 0.1;
above 8.3 / 7.3 / 5.5 / 5.8 / 2.8 / 1.0 / 0.2 / 0 / 0; below 1.8 / 5.3 / 3.1
/ 0.5 / 1.0 / 0.6 / 0.6 / 0.4 / 0.1; far below up to 1.9 (sparse).
rpg: level 4.6 / 3.8 / 7.8 / 8.0 / 5.6 / 2.2 / 1.1 / 0 / 0.1; above 3.3 /
3.6 / 3.6 / 3.0 / 2.5 / 1.0 / 0.1 / 0.1 / 0; below 3.4 / 1.8 / 1.7 / 0.5 /
1.1 / 0 / 0.2 / 0.3 / 0.1.
shredder: level 15.5 (0-50) / 9.5 (50-100) / 0.4 (100-150) / 0 beyond;
anything not level: 0. shredderE: level 14.5 / 10.1 / 0 ...
engineer: level 21.6 (0-50) / 7.0 (50-100) / 2.0 (100-150) / 0 beyond; not
level: ~0 (0.4 % with the target just above at 0-50).
wallers: too few ticks.

Reading: gun lizards' reach is |dx| < ~300 on the late view (sharp drop at
300), level or up to 300 px above; with the target 40..300 below they rarely
fire (0.5..8 %), beyond 300 px above/below never. Level is 2..5x more likely
than above. Implement as: each free tick, attack with the table's chance.
Melee: shredders only level and within 100 px; engineers level within ~100.

## 9. Waking up (aggro) (`egy_lz_aggro.py`, `egy_lz_aggro2.py`, `egy_lz_aggro3.py`)

Placed lizards (preboss rooms; `pre` = present when the capture began, idle:
stand, no move order in their first 1.5 s, full hp). Elite, all rooms: 639
idle, 402 woke, 237 never woke. Solo only: 234 idle, 133 woke, 101 never.

- **First reaction = a movement order** (371 of 402), an attack (19), a turn
  (9). **They WALK first** -- gun lizards walk 229 toward / 48 away, 39 stood;
  shredders 37 / 12; engineers 25 / 6; wallers 7 / 0 -- and keep walking
  ~2 s (gun: q50 2257 ms until they stop, 1900 until they break into a run).
  They do not charge on waking.
- **Most wakes are PROPAGATED from a neighbour**: 329 of 402 (all rooms) /
  98 of 133 (solo) woke within 1.5 s / 1 s after another placed lizard
  within 350 px woke. Delay after the neighbour: q10 51, q50 ~205, q90 ~600
  ms (histogram 0-100: 42, 100-200: 70, 200-300: 46, 300-400: 28, 400-500:
  13, 500-600: 15, 600-700: 7, 700-800: 8); distance to it q10 57, q50 ~128,
  q90 ~340 px (max ~600). Chains: most propagated wakes came from a lizard
  that was itself propagated. => groups wake together; model: when a lizard
  wakes, each idle lizard within ~350 px wakes after a delay drawn ~U(0, 600)
  ms (heavier at 100..300).
- **Direct wakes** (no neighbour woke first; 35 solo): best rule on the
  275 ms-late view is a BOX, not a circle: **|dx| <= 500 and |dy| <= ~350**
  (106 of 136 solo non-propagated cases right to +-300 ms, 12 too early, 18
  never predicted; |dy| limit anywhere 275..375 scores the same). Best circle
  (R 425) scores 103. Never-woke lizards: the fighter came 515..700 px, mostly
  VERTICALLY (dy -528..-704 with |dx| < 250), without waking them -- a circle
  of 500+ would have woken them.
- **Line of sight is not required**: at 304 of 398 wakes a wall stood between
  the lizard's chest and the fighter (the preboss rooms are mazes).
- Hit before waking: only 4 cases (a commando took 612 damage from 446 px and
  died without ever reacting, so damage does not ALWAYS wake at once).
- The EGY_BOSS_MEASURED `AGGRO_RANGE` medians (505..692, watcher, live view)
  mix propagated wakes with direct ones; they overstate the direct radius.

## 10. Taking damage and dying (`tools/egy_analysis/egy_lz_hits.py`; elite)

- **No hit reaction on the server**: of 2127 hits on gun lizards 1925 (90 %)
  changed no pose within 250 ms, and the changes that did occur are ordinary
  moves (stand 102, run 54, air 28 ...). Shredders 981 / 1425 no change,
  engineers 273 / 351.
- **No knockback**: the position change around a hit that the movement legs
  do not explain is 0 px median, q90 0.8 px (gun), 2.4 (shredder), max ~12.
- **No invulnerability**: the `inv` flag never set on a lizard.
- **A hit does not interrupt an attack**: the clip kept playing through 1112
  of 1124 hits (12 cut short).
- No turn toward the attacker (toward 85 / away 52 within 300 ms of a hit).
- Damage per hit seen (the fighter's weapons, for reference): gun lizards q50
  109, shredders 73, engineers 81.
- **Death is an instant removal** in whatever pose it was in (gun lizards:
  stand 358, run 226, walk 29, jump 22, air 15, crouch 8). The fighter's own
  kills reach its client with no destroy reason (630) -- the client removes
  the object itself; reason 2 (hitpoints) 28 = kills by something else.
  The last hp seen is still positive (q50 155): the killing blow's hp never
  arrives. Death visuals/sound are client-side (destroy clip, soundprefix).
- Hit flash: client-side (not in this capture); USER-STATED 132 ms white.

## 11. The movement machine, re-read on the server's 275 ms-late view

Tools: `egy_lz_markov.py` (per-tick states S / W+ / W- / R+ / R-, walk vs run
from the SERVER POSE, +/- toward/away from the late target; only free ticks:
not in a clip, not rooted after an attack, grounded), `egy_lz_pace.py`, and
tick strings printed ad hoc (legend: state + |dx|//50; `..` = not free; `AT`
attack start).

### 11.1 Gun lizards, target level: chase, fire, rooted, repeat

Raw tick strings (boss 210531, solo) show it plainly: level with the target
they RUN straight at it (R+ every tick, with a rare single-tick S) from any
distance, and the attack starts out of the run at |dx| ~150..250 (late view):

    missiler 127: R+12 R+12 ... R+14 S14 S14 R+14 ... R+6 R+5 R+5 R+4 AT3 ..3 ..3
    shotgunner 140: R+13 ... S13 R+14 ... R+5 R+4 R+4 AT4 AT4 ..4

- There is NO separate "hold at 300 px" state: the stand share within 300 px
  in section 6 is the post-attack rooting (8.3). Free ticks level at 200..400
  px are R+ 64..74 %; at 400+ R+ 82..95 %.
- Once in reach they fire again the tick the cooldown ends (8.7 hazard 10..30
  %/tick): close and level the loop is AT, ~40 ticks rooted, 1 free tick, AT
  (missiler 1412 fired every ~2.1 s beside the fighter).
- Single-tick stands (S for 50 ms) punctuate long runs every ~1..3 s (a
  re-plan tick: the movement order ends and a new one starts next tick). The
  existing `LEVEL_BOUTS` (runs of 0.45..0.84 s with pauses 0.17..0.41 s)
  were built on the live view with rooted time included: they make lizards
  hesitate where the real ones run straight in.

### 11.2 Target above: pace under it, reverse at walls and ledge ends

- When the target goes above, the first move is a RUN toward its side (gun
  945 of 1073: R+ 945, W+ 53, W- 40, R- 35).
- They run on past it; a run under a target above ends in a reversal at a
  WALL (529) or a LEDGE END (622, they do not run off -- see 11.4), or in the
  open (191..205) after passing the target by q10 231 / q50 681 / q90 1268 px
  (late view; histogram roughly flat 200..1300, tail to 1550). The build's
  PACE_PAST uniform 100..1150 is close; 200..1300 fits better.
- Free-tick occupancy above: R+ ~50 %, R- ~40 %, S 2..3 % (29 % at 600..800
  -- ship riders), W 2..6 %.
- They attack a target up to 300 px above when |dx| < ~300 (8.7: 3..10 %
  per tick), so pacing under a player on the ship's bottom row gets shots off.
- Engineers: walk away (W-) 52..68 % of free ticks, stand 31..57 %, never
  run; far above (1200+) stand 83 %.

## 12. Merged the user's push 8cedabc0 (2026-09-28) and the devlog

- New data folder `research/egy_ai_logs/` (2026-09-27 21:22..21:45, 33
  captures, plugin 1.0.0). **It holds three more SOLO BOSS fights**:
  `egy_ai_boss_20260927_213642` (266.9 s) and two hidden in files named
  preboss: `egy_ai_preboss_20260927_212912` (a 2.4 s preboss, then a 220.2 s
  boss) and `egy_ai_preboss_20260927_214538` (4.7 s preboss, then 290.2 s
  boss). With 210531, 213450 and 222222#1 that is **six solo boss runs**
  (~27 min) and 44 solo elite preboss rooms. (The push's commit counts "23 solo
  captures" -- it reads the header's room only, so the two hidden boss fights
  and the 222222 boss were counted as preboss.)
- The other session's findings, now in egy_enemy.gd / EGY_BOSS_MEASURED:
  placed gunmen, commandos, missilers, shotgunners, shredders and engineers
  wake only with the target IN FRONT of them (30 of 30); rpgs and mechs on
  distance; shredders' stand is a fixed 0.25..0.30 s; shredders leap at an
  AIRBORNE target (322 of 330 non-swoop leaps), 365.2 px/s up at run speed,
  q50 0.80 s after the target left the ground.
- **The devlog** (Crunchy, 2015-07-16) -- the user supplied the page since the
  cloud cannot reach crunchy.com / moddb / indiedb; section B saved verbatim at
  `research/docs/references/crunchy_devlog_creating_enemies.md`. It says:
  enemy AI is Lua finite state machines; transitions on time in the state,
  proximity to the player(s), **proximity of other enemies**, proximity and
  configuration of terrain, remaining health, time between events; a
  patroller patrols its platform, attacks a player within range at a set
  frequency, turns at walls and when FACING A LEDGE EDGE; the Trooper won't
  turn hostile until facing its target; several machines per enemy run
  serially (a MOVEMENT machine and an ATTACK machine); machines SLEEP for a set
  time and wake in the next state; the Graveyard's dozen+ scavenger types use
  three machines: melee, cover, patrolling.
  Data that fits it: fixed sleeps (attack clip + rooted cooldown = one sleep;
  the shredder's 0.25 s stand; the 0.65 s crouch; the 0.10 s shredder step),
  the edge turn (11.4), the facing wake, and the neighbour wake (9) =
  "proximity of other enemies".

## 13. Jumping up (`tools/egy_analysis/egy_lz_jumprule.py`, elite, old sets)

Chance a jump starts per free 50 ms tick (swoops excluded), gun lizards:

| target | ledge within reach overhead (top 8..97 px up, over the body) | standing | moving |
| --- | --- | --- | --- |
| above 40..100 | yes | 3.63 % (0.73/s) | 1.17 % |
| above 40..100 | no | 0.43 % | 0.10 % |
| above 100..200 | yes | 3.75 % (0.75/s) | 1.12 % |
| above 100..200 | no | 0.45 % | 0.15 % |
| above 200+ | yes | 6.21 % (1.24/s) | 0.66 % |
| above 200+ | no | 0.40 % | 0.04 % |
| level | yes / no | 1.08 / 0.89 % | 0.65 / 0.06 % |
| below | yes / no | 0.79 / 0.54 % | 0.60 / 0.26 % |

=> gun lizards climb toward a target above by standing under a one-way
ledge and jumping straight up through it (3.6..6.2 %/tick standing). Without
a ledge overhead they rarely jump. The landing is on that ledge (5.x: 281 of
333 ledge landings took off under the ledge's span, median 14 px from its
nearer end). Engineers almost never jump (<0.5 %). Shredders jump mostly
WHILE RUNNING (level 1.9 %, above 40..200 2.9..4.7 %/tick): the leap at an
airborne target (the other session's rule), not a ledge climb.

## 11.4 Ends of platforms (`tools/egy_analysis/egy_lz_edges.py --solo`)

A moving lizard reaching the end of its support (nothing continuing at that
height), next 600 ms:
- gun lizards: turned back 52..60 %, went off (ran/walked off) 14..23 %,
  jumped 6..21 %, stopped 2..8 %, crouched 1..9 %, in every relation (level /
  above / below) and every drop height (<=100, 100..300, >300; >300 turned
  back 59..75 %). Repeated approaches -> the dither at the edge (5.1) until one
  goes off. The devlog's patroller turns at a ledge edge.
- shredders: stopped 25..67 %, jumped (leapt) 13..44 %, went off 10..24 %,
  turned back 7..32 %.
- engineers: stopped ~50 %.

## 9b. Aggro re-checked on ALL solo data, with the facing rule (`egy_lz_aggro4.py` + ad hoc)

- Facing read 60 ms BEFORE the wake (the lizard often turns on the wake
  tick). Direct wakes (no neighbour within 350 px woke in the last 1 s, no hp
  drop) of the "facing" kinds: target in front 44, BEHIND 54 (45 of the 54
  then turned and moved toward it). Propagated: front 86, behind 148.
- Wake rate per second of exposure inside a box (|dy| <= 350, late view):
  facing kinds within 300 px: front 20.1 s -> 2 wakes (0.10/s), behind 2.4 s
  -> 5 (2.1/s); within 500: front 0.33/s, behind 0.77/s; within 700: front
  0.23/s, behind 0.29/s. RPGs: within 300 front 1.40/s vs behind 0.15/s;
  within 500 0.98 vs 0.19.
- So on this larger set the facing rule (the other session's 30 of 30, first
  reactions after the first second, live view) is NOT borne out for the six
  "facing" kinds; if anything the rpgs prefer the front. Small counts and
  confounds (lizards placed facing walls, already-awake neighbours not counted
  as "neighbours", noise from fights) keep this UNRESOLVED. The implementation
  keeps the user-pushed `WAKES_FACING` as a switch and adds the measured box
  and the neighbour wake.
- Box scoring on all solo data (414 non-propagated cases): best |dx| <= 500,
  |dy| <= 350..500: 260 right, 34..43 too early, 111..120 never predicted
  (those woke far out -- probably through neighbours this test cannot see).

## 14. Which Scavenger runs which of the devlog's three machines (`egy_lz_machines.py`, solo elite, awake time)

The devlog: "over a dozen different types of Scavenger enemies in the
Graveyard ... specified using only three different types of state machines:
melee, cover, patrolling". The Scavengers: gunman, commando, missiler,
shotgunner, rpg, engineer, shredder, shredderE, waller, wallerE, and the two
mechs (hulk.SCAVENGERloader, eloader) = 12 (+ berserker forms). Signatures:

| variant | time share | stand bout (no clip) | walk bout | run bout | other |
| --- | --- | --- | --- | --- | --- |
| shredder / E | run 48..50 %, climb 15..16 %, walk 13..15 %, leap 13 %, stand 6..7 % | **fixed 250..267 ms** (q10 248..250) -> walk | **~100 ms** step -> run | q50 0.5 s -> leap / stand | climbs walls |
| gunman / commando / missiler / shotgunner | run 73..75 %, stand 8..10 %, walk 8..10 % | **one tick** (q50 51, q90 66) -> run | q50 0.5..1.1 s | q50 ~4.2 s -> stand | crouch 0.65 s |
| rpg | run 54 %, walk 27 %, stand 10 % | one tick -> run / walk | q50 3.8 s | q50 4.2 s | crouch 0.66 s |
| engineer | walk 54 %, stand 40 % | q50 0.52 s (0.05..7 s) | q50 2.9 s | never runs | walks BACKWARDS 88 % |
| scavengerloader / eloader | walk 42..48 %, run 27..28 %, stand 23..30 % | 1.42 s (EGY_BOSS_MEASURED) | 1.63 s; q50 4.1..4.8 s here | runs always end in a WALK (920 / 922) | back-walks 8 % |

=> **melee** = shredder, shredderE (+ berserkers): stand-step-run-strike /
leap / climb on fixed sleeps. **cover** = gunman, commando, missiler,
shotgunner, rpg (+ wallers?): chase, pace, climb ledges, crouch, fire at range
and stay rooted. **patrolling** = engineer, scavengerloader, eloader:
walk-dominant, alternating stand / walk on timers, never charging at run
speed for long (the mechs run and fall back to a walk; the engineer backs
away). The rpg moves like a cover lizard but wakes like the mechs (distance
alone, the user's session) -- per-variant parameters of one machine, as the
devlog says designers set parameters per object. Wallers: too few.

## 15. Attack chances refreshed on all solo data (`egy_lz_hazard1d.py --solo`)

Re-run on every solo elite room (six solo boss fights + 44 preboss rooms, the
new logs included). Per free 50 ms tick, %, bands 0/50/100/.../400+ px of
|dx| on the late view:

- gunman: level [-, 13.0, -, 47.4, 14.5, 5.4, 0.8, 0, 0]; above [7.3, 10.4,
  4.8, 6.0, 4.3, 2.1, 0.3, 0, 0]; below [9.5, 5.1, 5.5, 2.9, 0.9, 1.3, 0, 0, 0]
- commando: level [-, 14.3, 17.7, 18.4, 16.8, 5.5, 0.4, 0, 0]; above [11.6,
  11.3, 7.9, 5.2, 4.0, 1.0, 0.2, 0.1, 0]; below [10.4, 3.3, 4.1, 5.5, 4.4,
  0.4, 0, 0, 0]
- missiler: level [-, 25.0, 35.5, 31.0, 16.4, 7.0, 0.6, 0, 0]; above [8.4,
  8.3, 7.7, 4.7, 3.5, 1.4, 0.1, 0, 0]; below [3.8, 3.1, 0.9, 3.1, 0.4, 1.0,
  0, 0, 0]
- shotgunner: level [-, 17.4, 35.8, 30.0, 12.7, 4.0, 1.9, 0, 0]; above
  [11.6, 7.9, 7.7, 5.2, 2.6, 1.1, 0.2, 0.2, 0]; below [0.9, 4.5, 2.5, 2.6,
  1.4, 0.9, 0.3, 0, 0.1]
- rpg: level [8.8, 3.8, 7.1, 7.3, 5.8, 4.3, 1.4, 0, 0]; above [3.8, 3.3,
  3.5, 3.4, 2.2, 1.2, 0, 0, 0]; below [3.5, 3.2, 2.0, 1.5, 0.8, 0.2, 0.2, 0, 0]
- shredder level [14.4, 11.6, 0.2, 0 ...]; shredderE [16.1, 10.1, 0.7, 0
  ...]; engineer [10.3, 5.8, 1.0, 0 ...]

"-" = fewer than 20 free ticks there: the gun lizards are rarely free and
level within 50 px (they stand still there, so the attack started before);
the gunman's 100..150 band is thin too. In the game those cells take the
next band's value (0..50 = the 50..100 value) or the mean of the two either
side (gunman 100..150 = 30.2), labelled DERIVED. Against 8.7 (all elite rooms,
not only solo): the same shape -- level peaks at 100..250 px, a sharp drop
past 300 px -- but the solo level peaks are higher (gunman 150..200: 47.4 vs
28.4 %) and the gunman / commando fire more with the target just below
(0..50 px: 9.5 / 10.4 vs 3.5 / 4.8 %). This table is
`EgyEnemy.ATTACK_CHANCE` and the spec's section 5.2.

## 16. Crouch rates per tick (`egy_lz_crouchrate.py`, solo elite, late view)

Chance a gun lizard starts a crouch on a 50 ms tick, by what it stands on,
the target's relation, far (|dx| > 1000) or near, and moving / standing:

| surface | relation | near moving | near standing | far moving | far standing |
| --- | --- | --- | --- | --- | --- |
| ship ledge | level | 4.99 % (3344 ticks) | 11.54 % (416) | 4.95 % (202) | - |
| ship ledge | above | 0.09 % (43436) | 0.45 % (1993) | 0.61 % (988) | - |
| ship ledge | below | 1.45 % (17186) | 5.04 % (1032) | 1.45 % (4082) | 3.67 % (300) |
| static ledge (preboss) | below | 0.15 % (20719) | 1.94 % (516) | 0.17 % (4746) | 2.48 % (605) |
| static ledge | above | 0 % (11263) | 0.18 % (552) | 0 % (18554) | 1.07 % (1305) |
| static ledge | level | 0.51 % (2548) | - | 0.75 % (1467) | - |
| solid | level | 0 % (32871) | 0 % (1366) | 0 % (16781) | 0.28 % (724) |
| solid | above | 0 % (408674) | 0.07 % (19502) | 0 % (149249) | 0.68 % (10604) |
| solid | below | 0 % (14102) | 0.12 % (842) | 0 % (14206) | 0.99 % (1012) |

(cells under 200 ticks: "-".) Reading: on solid ground a lizard NEVER
crouches while moving -- the cover crouch comes out of a stand, and mostly
with the target far off. On the ship's ledges it crouches while moving too,
most with the target level (!) or below: the ship crouch is the riders'
reaction, and it is followed by a run (70 %) or a drop. Near and far barely
differ on the ship. In the game: `SHIP_CROUCH` [relation][moving, standing]
and `COVER_CROUCH` [relation][near, far], standing only, replacing the
DERIVED 1.2 % / 0.4 %.

## 17. The engineer's tail whip (all elite rooms; USER-REPORTED "engineers are supposed to be able to tailwhip they just dont rn in godot")

34 whips (clip 3, ganim 22, 1584 ms) in all the data. On the late view the
fighter was **level or a little above**: dy -62..+4 (live -87..+79 as the
fighter moved), |dx| 2..115 (live up to 203); 27 of 34 came out of a stand.
Per free 50 ms tick (awake, grounded, no clip, 2.1 s since the last whip), by
the late-view dy band and |dx| band:

| dy (up < 0) | 0..50 | 50..100 | 100..150 | 150+ |
| --- | --- | --- | --- | --- |
| -160..-70 | 0 / 371 | 0 / 425 | 0 / 508 | 0 |
| -70..-40 | 4.9 % (3 / 61) | 3.3 % (3 / 90) | 0.7 % (1 / 148) | 0 |
| -40..+20 | 20.0 % (10 / 50) | 6.7 % (11 / 163) | 1.1 % (3 / 271) | 0 |
| +20..+60 | 0 / 43 | 0 / 37 | 0 / 90 | 0 |

The game's table had the engineer level-only (|dy| < 40) at 10.3 / 5.8 / 1.0
%, so a target standing on anything a little higher, or jumping at it, was
never whipped.

USER-STATED (2026-09-28): "the tail whip only activates when the player is in
front of them, not above their line of sight". With the 17:42 capture (43
whips): 39 with the fighter already in front before the whip (6 turned during
it); by the late-view dy and the side the engineer faces, per free tick:

| dy | side | 0..50 | 50..100 | 100..150 |
| --- | --- | --- | --- | --- |
| -100..-45 | front | 0 / 138 | 2 / 186 | 1 / 255 |
| -45..-40 | front | 3 / 14 | 1 / 23 | 0 / 26 |
| -40..+20 | front | 12 / 42 | 16 / 173 | 3 / 300 |
| -40..+20 | behind | 2 / 15 | 0 / 2 | 0 / 5 |
| +20..+60 | any | 0 / 56 | 0 / 51 | 0 / 98 |

-> in front and from 45 px above (the engineer's height: its line of sight)
to 20 px below: **26.8 / 8.7 / 0.9 %** at 0..50 / 50..100 / 100..150 px
(`ATTACK_CHANCE`, `ATTACK_BAND` -45..+20, `ATTACK_FRONT_ONLY`).

## 18. The air pose (USER-REPORTED "drone makers just float in the air sometimes")

The patrol machine never set the air pose: an engineer that fell (its ledge
moving away or retracting, a drop from a bay) kept its stand or walk pose,
and one asleep in a long stand (up to ~21 s far out) kept it the whole fall.
`EgyEnemy._update_air_pose` now shows pose 1 (air) for every lizard off the
ground 0.1 s or more and a ground pose on landing; `_patrol_away` lets a
falling engineer fall straight instead of starting a stand in mid-air.

## 19. Wall climbing (`egy_lz_wallclimb.py`; USER-REPORTED 2026-10-01 "Lizards in the godot don't climb on walls like they do in the game")

Every pose-2 (fly_horiz) episode in the 99 rooms of the egy_ai captures:
**1413, all shredders** (shredder / shredderE, berserkers included): boss
672 + 515 by 463 shredder lives (~2.6 a life), preboss 115 + 111. Gun
lizards, engineers and wallers: none in 2940 lives.

**Trigger** (`--walls`, every lizard whose move met a solid wall in its way):

| | climb | turn | stop / other |
| --- | --- | --- | --- |
| shredder RUNNING, target above | 610 | 0 | 58 |
| shredder running, target level | 121 | 0 | 14 |
| shredder running, target below | 16 | 3 | 19 |
| shredder WALKING, target above / level / below | 215 / 60 / 8 | 418 / 26 / 158 | 41 / 4 / 36 |
| gun lizards running / walking | 0 | 2142 / 3138 | 2071 / 1212 |
| engineers (walk) | 0 | 2 | 134 |

A running shredder that meets a wall climbs it, whatever the target does; a
walking one mostly turns (the walking climbs are mostly the 0.1 s step into
a run). Before the climb: run 929, a leap or spring (pose 3) 461, a fall 19.
The walls: `hulk.wall` 1321, the boss room's door slabs `hulk.bwall` 168,
preboss `barrier` 45, `fgen` 28, `ffield` 18 -- any solid terrain (ter 1).

**Where the target is**: at the climb's start (275 ms late) dy q10 -608 /
q50 -242 / q90 +9, |dx| q50 1122 (q10 216, q90 1801); behind the climber
(away from the wall) 1248 of 1388. With the target above, shredders do not
pace back and forth (the watcher's 500..780 px turn was every lizard
together): of 1700 runs in the boss rooms 597 ended climbing the far wall,
51 stopping at it, 948 in a leap at the airborne target, 4 turning on the
open floor.

**The climb**: the climb clip (ganim 56, 5346 ms, 45 frames) starts the tick
it reaches the wall; the first upward order 50 ms later (q10 48, q90 58);
straight up at **95.7 px/s** (53810 legs: q10..q90 all -95.7), vx 0, facing
the wall (1386 of 1388). Height q50 278, max 485; length q50 2.94 s, max 5.12.

**What ends it**:
- **the cap**: 298 climbs let go 5.00..5.07 s after the first upward order
  (q50 5.026) -- from the boss floor (864) that is feet y 379..386: the
  watcher's "climb top y 383" was this cap, not a place;
- **a minimum**: no let-go before 1.0 s of climbing -- 140 let go at
  1.00..1.04 s, nearly all with the target level at the start (dy q50 -31)
  and springing away (136): it climbs its second with the target level;
- **the target below**: the rest let go as the target comes under them.
  Tick-exact fits (`--fit`): the target's centre 60..80 px under the
  climber's feet on the let-go tick, 217..232 of 511 exact; the let-go
  after the first chance q50 -14..+44 ms. Replaying all 793 boss climbs
  through the game's rule (feet 85 px under, 275 ms late, 1.0 s min, 5.0 s
  cap; `--replay`): the right ending (target / cap) in 755, the let-go
  within 100 ms of the recorded one in 78 %, within 250 ms in 92 %, error
  q50 -18 ms. The fit is flat: 70..100 px and 250..300 ms all give 75..81 %;
- a ceiling over the head (45 let-gos with terrain right over it) and the
  wall's top (a step: 0.15 s of climbing, then (+-183.6, -95.7) over it and
  pose 3 -- the 44 "springs toward the wall", all in the preboss rooms).

**Letting go**: the let-go clip (ganim 55 'interact', 528 ms, 4 frames) on
the wall, then the next order 0.58..0.64 s after its start (q50 0.613, 614):
- after a let-go for the target: **the spring** -- pose 3, turned away from
  the wall, at run speed (181.6 right / 183.6 left) with vy **+15.6** (748)
  or +17.6 (230), then the fall: 492 of 507 such let-gos sprang away;
- after the cap: **a drop** -- v(0, +15.6), still facing the wall (283 of
  298) -- then **0.08..0.14 s later (q50 0.101) it clings again** (pose 2,
  the let-go clip) and springs away **0.57..0.64 s** after that (q50 0.611);
- **a cling from the air** (pose 3 -> pose 2, 450: 283 the capped drops, 160
  real leaps or springs into a wall, 2 falls): the let-go clip on the same
  tick, the spring 0.613 s later (q10 0.594, q90 0.625).
It lands q50 262 px out from the wall (q10 65, q90 331), then the melee
machine's fixed stand, the step, the run (§7). 30 died on the wall.

**The game before**: a shredder climbed only from `_pace` with the target
above, on the floor, within 40 px of a side wall -- and its pacing turned
100..1150 px past the target, so it seldom got there; it climbed at 92 px/s
to the fixed y 383 in the air pose, hung 0.07..1.57 s and dropped.

## 20. The mechs' crouch and dash (`egy_ai_mech_dash.py`; USER-REPORTED 2026-10-09 "the mechs ... never do their crouched dash mode")

**What was missed.** §14 counted the mechs "run 27..28 %" of their awake
time and "runs always end in a WALK", and the game kept them to a 1.42 s
stand / 1.63 s walk cycle that never ran. Every capture has it plainly
(all 293 mechs, 2026-10-09): scavengerloaders spent 2955 s and eloaders
2090 s in pose 6 (run), always at 115.2 / 113.3 px/s, and played clip
param 55 2919 times -- once before every run (runs and clip-55 plays per
mech match one for one). The art says what it is (`hulk.m.bpb`, rendered
with `bpb_render.py`): param 55 (990 ms, 14 frames, 53 boxes) lowers the
mech into a crouch, drill forward; the run state (flags 6, 132 ms, 2 frames,
8 boxes) is that crouched pose with sparks streaming behind it. That is the
crouched dash. (`hulk.loadercharge`, the same pose without sparks, never
appears in a capture.) The other clips: 22 drill, 12 / 32 the eloader's
flames, 27 / 32 (33 on the eloader) a throw (an arm reaching back for a green
canister; 15 plays by scavengerloaders, all in preboss rooms, none in the
boss room; not built), 62 the death.

**The crouch and the dash** (solo, 1422 floor dashes):
- the crouch begins as a stand begins (the clip at the pose change; 1825 of
  2014 walk -> stand switches; the rest flames 141, drills 37, 11 bare);
- the clip ends at 0.99 s; the mech then creeps ~2 px/s (q10 0.29, q90 3.79)
  the way it will go, and dashes **1.426 s after the crouch began** (q10
  1.400, q90 1.446; the motion, not the pose row);
- the dash: the run pose at **115.2 px/s going left, 113.3 going right**
  (74 000 legs), always **the way it faces** (1422 of 1422), toward the
  target in 1087 of 1422 (it faced it from its walk);
- it ends one tick after the target's 275 ms-late feet are no longer ahead:
  1280 of 1483 stops come 0..100 ms after the tick they are level or behind
  (805 at +50 ms, the server's next tick); replaying all 1747 open dashes
  tick by tick, the stop tick is right (+-50 ms) in 1349 with "less than
  8 px ahead", 1280 with "level or behind" (view 200 ms: 1303; 0 ms far
  worse). With the target behind from the start it lasts one tick (602 of
  the 634 one-tick dashes away from an edge);
- then a walk (1779): **1.62 s from the stop to the next crouch** (q10 1.60,
  q90 1.64, 1730);
- at its platform's end (all on the ship's ledges; the boss room's floor is
  wall to wall) its centre stops 5.2 px short of the end (q10 -1.2, q90 11.3,
  321) and it stands (250 of 321): it **turns round** (213 of 250) and its
  next crouch begins on that very tick; at a wall the same (4 of 4);
- damage stays 35 (no `dmg` change on any mech): the dash and the crouch hurt
  through their clips' own authored boxes.

**What turns a mech to it: its first hurt.** Every mech that ever crouched
had been hurt first (105 of 105: 55 eloaders, 50 scavengerloaders); the 39
never hurt never crouched. From then on it does nothing else: turned
scavengerloaders crouched with the target in drill reach 40 of 40 and never
drilled; turned eloaders are hurt, so never flame (the 2026-10-05 rule). The
turn: hurt while walking or standing (59), its next stand -- the crouch --
comes **0.32 s after the hurt** (q10 0.255, q25 0.270, q75 0.374, q90 0.492,
max 0.66), cutting its walk short (the 2 hurt before their first move
crouched 0.32 / 0.35 s after it, one just after it began to walk, the other
before moving: the reaction runs through the wake); in that moment a
scavengerloader with the target in reach drills instead (14, 0.11..0.53 s
after the hurt). Hurt in an attack, or turning as one began, it attacks on
and crouches as the attack ends, at a fixed time after its clip -- **0.55 s
after the drill's** (0.517..0.562, 18) and **0.07 s after the flames'**
(0.055..0.099, 24), not the spread a mech never hurt stands on for after an
attack (`MECH_ROOT`); hurt in the clip's last 0.3 s (4 lobs, 3 captures),
0.45..0.57 s after the hurt instead. No mech attacked again before that
crouch (0 of 42).

**Mechs never hurt** walk on and stand only to attack: 108 of their 117
stands (awake) were flames or drills, 9 bare. Their walks are long (q50 5.3 s
on the ship, 9.3 s on the floor, n 216), not on the 1.63 s timer, and end in
an attack, a fall or death. When an unhurt eloader stands to flame is not
settled: with the target facing and in its sight box it walked on a further
q50 2.5 s (q10 0.28, q90 16.5) first, and its walks show no 1.63 s
multiples (UNRESOLVED; the game keeps the decision at each 1.63 s walk's
end, now walking on when no attack is due).

**The game** (2026-10-09): `EgyEnemy._mech` -- never hurt: walk on, the
eloader's flames decided as each 1.63 s walk ends (stand, flames 0.10 s
later), the drill whenever the target is in reach (unchanged); the first
hurt starts `MECH_HURT_REACT` (counting through a wake reaction), then a
stand: a drill if in reach, else the crouch (`_turn`; hurt in an attack or
as one begins, the crouch as it ends, `MECH_TURN_AFTER`, or after the
reaction if later), and `_mech_cycle` for good: `MECH_WALK`, `_crouch` (clip
55, an action), the creep, `_mech_dash` (run pose, `MECH_DASH_SPEED`, stop a
tick after the late target is under `MECH_DASH_PASS` 8 px ahead; at its
platform's end -- its ground probe `MECH_DASH_EDGE` 8.1 px ahead finding
nothing, so it stops 2.3..8.1 px short -- or a wall: turn, crouch), walk.
After any attack's rooting a mech now walks at once (the rest of a 1.42 s
stand used to follow `MECH_ROOT`, which already runs to its next move).
`egy_verify` `_mech_dash_checks` (15; unrun: no Godot here);
`egy_opening_replay` counts a crouch as a stand, not an attack (the recorded
attacks are clips 2..46).
