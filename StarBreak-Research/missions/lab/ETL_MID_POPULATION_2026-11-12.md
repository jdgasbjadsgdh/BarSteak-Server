# Elite Temple of the Lost midboss: zombies capped — 2026-11-12

USER-REPORTED (via the main session): "I went in etl and started spawning a
bunch of mobs and it created a crash loop". On the live server, etl_run@mid
grew from 75 objects to 785-829 in about a minute with no admin spawns. The
original client's state reply then passed its 64 KiB limit ("message 13 too
long: 65695"), and the client aborted on every rejoin.

## What spawns

The room is the Lab mid (`native/src/fullrun_lab_mid.cpp`, a port of
localserver/maps/lab_mid):
- The boss (oid 3) sits behind 8 blocks (oids 4-11, 9000 hp each).
- Every 200 damage to a block throws a **seed** (`lab.zombieseed`). Each seed
  lands as a **zombie** (`lab.pogozombie`, 400 hp) whose lifetime is 1800 s.
- A block whose hp reaches 0 is only "pending". Blocks die one at a time, the
  lowest oid first, once per 15 s time gate. Until then they still take damage
  and still throw seeds.

So a player who keeps firing at the blocks makes zombies at DPS / 200 a second
for the whole ~2 minutes of the block phase, and nothing removes them.

**MEASURED** with `game/tools/etl_mid_population_verify.tscn` (2500 DPS on the
blocks, before this change):
- A player who never kills a zombie: 1,761 dynamic objects.
- A player who kills one zombie a second: 1,620.
- About 1,720 zombies made either way.

## The original (MEASURED, ETL recordings)

The figures come from `~/Downloads/SBPE-Mac-Windows-Parity/etl_captures`: 40
sessions, 5 visits to this room. On the wire the room shows as zone
`labHard`, `lab.midboss` plus 8 `lab.zshield`. The analysis scripts and the
per-second series are in the session scratch (`labmid_wire/`).

The original server behaves the same way:
- **Blocks keep throwing seeds below 0 hp.**
  - All 143 seed bursts recorded came from blocks already at or below 0.
  - Blocks went as low as -281,664 before their gate.
  - A block that keeps taking damage bursts about every 1.08 s, at about 1
    seed per 223 damage, up to 177 seeds in one burst.
  - Every block destroy adds 5-10 seeds.
- **The server never publishes the blocks' (or the boss's) hp.**
- **Zombies are never despawned.** About 3,600 zombie destroys, all of them
  `HITPOINTS` (killed); not one `LIFETIME`.
- **The rooms stayed small because players killed the zombies.** A zombie
  lived 4.5 s median (p99 14.8 s).
  - Peak alive with one player: 294 zombies.
  - Peak alive with 27 players: 974 zombies, with 1.1-1.3 k objects.
  - The original client survived that 1.3 k.

So the original has no limit either. Ours crashed near 800 objects, which
the original did not. What the client's state reply carries per object is a
server-side matter (main session).

## Change

`LIVE_POPULATION_CAP = 300`, **the game's runs only** (`Pack::game`, passed as
`mid_session(..., live)` from `fullrun_etl.cpp`):
- While the room holds 300 zombies and seeds in flight, the blocks throw no
  more seeds. Damage still counts toward the blocks.
- As players kill zombies, seeds resume.
- 300 is one player's measured peak.

The worker transcripts (no `retail_floors`) are unchanged.

## Checks

`etl_mid_population_verify.tscn -- --seconds=300` runs 2500 DPS into the
blocks, then into the boss, with and without killing a zombie a second, on
seeds 7 and 12345.
- Game runs:
  - at most 300 zombies and seeds at once (before: about 1,720);
  - at most 335-352 dynamic objects in all (before: 1,620-1,761);
  - zombies keep coming as they are killed (431 made in the clearing run);
  - all 8 blocks die and the fight ends at 147-151 s, as before.
- The transcript runs are unchanged at up to 1,761 objects.
- 20/20 checks pass.
- `full_run_native_verify`: 7 ported, 0 failing; etl_run's 3,021 and 58,221
  replies are identical.

ETL exploration rooms are large by design: 500-1,100 recipe objects, up to
231 with hp (room_07_exploration: 1,036 objects, 219 with hp, in seeds 7,
28 and 29).
They have no spawner like this one.
