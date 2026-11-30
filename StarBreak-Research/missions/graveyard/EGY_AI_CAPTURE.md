# Elite Graveyard AI capture (`egy_ai_capture.py`)

One SBPE plugin, run by the **soloer on their own client**, that records what
the Elite Graveyard's enemies decide and everything that only the fighter's
client receives. It replaces both earlier plugins: the Spark watcher
(`egy_recorder.py`) and the fighter's probe (`egy_solo_probe.py`). No second
PC, no watcher character.

Source: `research/tools/sbpe/egy_ai_capture.py`, installed identical in
`~/Downloads/sbpe-windows-1.7.0/plugins/`. The SBPE `config.ini` there has it
enabled and the two old EGY plugins disabled.

## Why one fighter-side plugin

The watcher saw the fighter only as an ally, 0.4..3.2 s late on a clock that
had to be fitted, and it never received the health drops (the server sends
them only to the killer). The fighter's own client has the enemies, the
fighter and the drops on one clock, exactly as the server ordered them. The
look (textures, draws, stills) is already rebuilt, so none of that is taken.

## What it records

Only in Elite Graveyard rooms: the boss room (`hulk_boss` music) and, unless
`preboss = no`, the other Hulk rooms. One file per room visit.

| Row | What |
| --- | --- |
| `sp` | Every server object as it appears: vid, box, owner, health, pose, facing, damage, lifetime, animation, movement order, **creator id** (who fired or spawned it) and server create time |
| `st` | Enemy / terrain changes: pose (+ its server time), facing, hp, hitbox damage, invulnerable, vid, **attack clip** (`an` = animid, length, loop, pos, clip state), restarts |
| `mv` | Each movement order the server gives (velocity, target, waypoints …), new / changed / re-sent / ended |
| `ps` | Enemy, ship and gate positions every 50 ms while they move |
| `go` | Every object's end: last position, life, destroy reason (hitpoints, lifetime …) |
| `pl` | The fighter every 33 ms of its own clock and on every change: position, velocity, hp, **ammo and max ammo**, pose, facing, on-ground |
| `hu` / `he` / `ag` | The fighter losing hp / gaining hp / gaining ammo, with every object within 40 px (alive or just gone) |
| `dm` | Server damage events: who hit what for how much (kill attribution, aggro-on-hit) |
| `cr` / `why` | Creates never seen in the world; destroy reasons that arrive late |
| `cs` | The fighter's own shots, only counted by vid |
| `net` | The client's buffers (timeReserve, targetBuffer, inputBuffer) and ally count |
| `pf` | The plugin's own cost per frame and any shedding |

Drops are caught in both places the client can hold them: the server's world
(any object) and the fighter's own world (anything not owned by the player, or
named like loot/health/pickup).

Left out on purpose: textures, atlas pages, draw calls, screenshots, decor,
camera, authored hit boxes (`rig`), sounds, chat, other players' worlds, live
analysis.

## Cost

It times itself every frame. If the average goes over `budget_ms` (1.5) for
two seconds it sheds optional detail — level 1 stops tracking shot positions,
level 2 halves the sample rates and drops damage rows — and takes it back
when well under budget. Spawns, deaths, poses, attacks, orders, creators,
hits and heals are never shed. Harness numbers under CPython (PyPy is faster):
150 moving enemies + 400 moving shots cost 0.8 ms per frame on average.
The summary file states the real cost measured in the game.

## What to play

Record normally — every run counts. These trials answer the open questions
in [EGY_BOSS_MEASURED.md](EGY_BOSS_MEASURED.md#open-questions):

1. **Three or more normal boss runs**, killing as usual. (Attacks, movement,
   drops per variant, the ship's slides, berserkers.)
2. **Aggro walk** (a preboss room is fine): stand still for 10 s at the room's
   start, then walk slowly toward an idle group, stopping ~2 s every ~100 px.
   Once more with a wall or platform between you and them. Once, hit a single
   idle enemy from as far as your weapon reaches, then stand still.
3. **High ground** (boss room): stand on the ship's ledges or a high spot for
   30 s while lizards gather below, then drop down among them.
4. **Cooldowns**: stand still in reach of one engineer for 30 s, then one
   see-through mech (scavengerloader).
5. **Drops**: kill 20+ enemies and leave their drops alone for 30 s (do they
   expire?); use some secondary ammo, then walk over ammo crates.
6. **Turret wake** (boss room, during the hover): walk from the far left toward
   the ship slowly, stopping every ~50 px.
7. **Entity limit / population**: one boss run killing nothing for 3+ minutes
   (stay safe, let the room fill), then everything. The watcher data showed
   individual bays going silent, not one global cap; this run, on the
   fighter's own client, counts the drops the watcher never saw.

## What comes back

The whole `egy_ai_logs/` folder next to SBPE: one `egy_ai_<boss|preboss>_<time>.jsonl.gz`
per room visit and a short `.summary.txt` beside each (room, length, cost per
frame, deaths per variant, who made what, drops seen, heals). A capture cut
short by a crash is readable up to its last second.

Read them with

```
python3 research/tools/egy_analysis/egy_ai_report.py egy_ai_logs/*.jsonl.gz
```

which prints aggro distances, attack reach / gap floors / rates by relation,
pose shares by distance, what each variant fires, drop chance per variant
(and after the fighter's kills), drop lifetimes, heals and ammo gains, what hit
the fighter, and kill attribution.

## First results (2026-09-25, solo captures only)

The first logs came from version 1.0.0 (before the ammo rows; 1.1.0 is
installed now). Only the captures with no ally in the room at any moment were
used: two boss runs (21:05:31, 424 s; 21:34:50, 165 s) and twelve preboss
visits. What they settled, all written into
[EGY_BOSS_MEASURED.md](EGY_BOSS_MEASURED.md) and the game:

- **Drops**: 24 × 24 objects of the killer's own world, created 0.1..0.2 s
  after the kill at the dead enemy's centre, gone after 15 s; medkit on 10 of
  193 deaths, ammo crate on 11, credits 13, gear 3 (`egy_ai_drops.py`).
- **Attacks**: reach and rates by where the target stands (level with it a
  gun lizard fires within ~40 ms of being able to; above, it mostly lets it
  pass); the watcher's cooldown floors confirmed (`egy_ai_attacks.py`).
- **Movement**: gun lizards stand within 300 px of a level target and run
  toward it beyond, never walk; they stand only when the target is far
  below. Shredders attack within ~60 px, punch under 40 px, tail from 40 px.
- **Population**: a bay's timer spawns every time up to 34 enemies alive,
  0.63 at 40..44, 0.16 at 50..54 (`egy_ai_bays.py`); what the limit counts is
  still open.
- **Drones**: they patrol -- wait for the target within 340 px, rise 120 px,
  fly 5.12 s legs, climb at 45° when the target is level or above -- and fire
  ahead of themselves, not at the target (`egy_ai_drones.py`).
- **The swoop**: at its pose 2 every lizard on the floor jumps (gun lizards
  straight up, shredders the way they face) and those under the ship land on
  it; lizards riding the ledges drop through them far more often while it
  swoops.

Still needed, in order: a run with 1.1.0 that picks up ammo crates after
spending ammo (the amount), the "kill nothing" population trial, the aggro
walk (too few first reactions so far), and a two-fighter run.

## Options (`[plugin_egy_ai_capture]`)

| Option | Default | |
| --- | --- | --- |
| `record` | yes | master switch |
| `preboss` | yes | also record the preboss Hulk rooms |
| `boss_music` | hulk_boss | music (or zone) that marks the boss room |
| `output_dir` | egy_ai_logs | relative to the SBPE folder |
| `compress` | yes | gzip, flushed every `flush_s` |
| `flush_s` | 1.0 | seconds between writes |
| `actor_sample_ms` | 50 | enemy position samples while moving |
| `player_sample_ms` | 33 | fighter samples (every change is written anyway) |
| `budget_ms` | 1.5 | cost per frame above which it sheds detail |
| `end_grace_s` | 3.0 | how long without a world before a file closes |
| `summary` | yes | write the `.summary.txt` |
| `track_vids` | the ship, wreck, gate | objects without health that still get positions and orders |

## Tests

```
cd research/tools/sbpe/harness
/tmp/egy-env/bin/python egy_ai_capture_test.py ../egy_ai_capture.py   # 76 checks
```

A solo Elite Graveyard room with known decisions (`egy_ai_world.py`): the room
gate, every stream against the simulated server, hurt/heal attribution, drops
in both worlds, late destroys, reloads, shedding, the crowded-room cost, that
nothing visual is used, and the report's numbers from the same file.
