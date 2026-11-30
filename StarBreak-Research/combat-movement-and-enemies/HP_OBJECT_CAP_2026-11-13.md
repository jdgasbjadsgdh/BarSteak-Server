# State-reply guard: a byte budget, nothing hidden (2026-11-13)

## Reports
1. USER-REPORTED: "I went in etl and started spawning a bunch of mobs and it created a crash loop".
   - ETL mid grew to 785–829 objects.
   - The original client aborted with "message 13 too long: 65695". Message 13 is the ServerDeltaAck carrying its WorldState, and native messages have a 16-bit length.
   - Each rejoin took the client back into the room.
   - Fixed at the source (`fullrun_lab_mid.cpp` LIVE_POPULATION_CAP, by fullrun-content), plus a rejoin-loop guard (`retail_game.gd` REJOIN_LOOP_MS).
2. USER-REPORTED against the first guard: "sometimes in etl boss, when the arms spawn enemies, they are invisible and behave strangely".
   - That guard kept 300 hit-point rows per publication and left the newest out of it.
   - The ETL boss room needs more than 300, so the arms' newest seekers were left out while they kept moving and shooting.
   - Oracle journal: RETAIL_HP_CAP on etl_run@boss #35, #112, #190, #232 and #4, with 1–3 held back.

## The ETL boss room, measured
- **Retail.** Source: `~/Downloads/SBPE-Mac-Windows-Parity/etl_captures`, 22 boss visits; the room is entered with 204 `lab.barmsegment`. Measured from the wire's creates and destroys per second.
  - 25 s visits: 257–359 hit-point objects at once.
  - One 188 s fight: up to 690 (455 `lab.brambled`, 24 `lab.seeker`; 835 objects in all).
  - Seekers made at 0.13/s in that fight.
- **Ours, at entry.** 211 hit-point objects: 204 arm segments, 6 claws and the `lab.zomputerc`.
- **Ours, over a fight.** Brambles add 144–180. Over a full fight (`game/tools/etl_boss_population_verify.gd`, 2500 DPS on the boss, no seeker ever killed):
  - up to 418 hit-point objects;
  - up to 59 seekers alive, made at 0.16–0.18/s;
  - the fight ends at 332–363 s.
  - **That is within retail, so the arms are not capped at their source.**
- **Row size.** Our rows encode to 63–71 B each (server codec), so 355 rows come to 22.3 KB.

## The guard now (`native/src/hp_object_cap.{h,cpp}`, `retail_game.gd _cap_hp_objects`)
- **Limit.** It is the real one, bytes: BUDGET = 56 KiB of estimated rows.
  - The estimate (`estimate_row`) is protobuf sizes with every tag counted as 2 bytes, so it errs high.
  - It never under-counts the codec: heavy 207/176 B, arm segment 75/58, bramble 47/42.
  - Rows are taken from the lowest object id up; players' objects are always counted.
- **Past the budget.** The newest rows are published with `hitpoints` -1, the client's "no hit points" (each in a copy, so shared rows are untouched).
  - The client draws them and they act in plain view.
  - Its state reply leaves them out (`write_state`), and it does not hit them.
  - They get their hit points back once the room is under the budget.
  - **Nothing ever leaves the publication.**
- **Where it applies.** Every publication, and the arrival's CreateWorld (`_travel`).
- **Which library.** It runs only with a library that has `HpObjectCap.budget`; the earlier `limit` version is not used.
- **Logging.** `RETAIL_HP_CAP` once going over, and once back under 90 % of the budget, no sooner than 10 s later.
- **Test override.** `BARSTEAK_HP_BUDGET` (bytes) overrides the budget, for tests.

## Tests
- `game/tools/hp_object_cap_verify.gd`: 17/17.
  - 690 ETL boss rows at the retail peak: 38 KB estimated, 32 KB encoded, nothing muted.
  - 700 heavy rows: the newest 425 muted, none removed; the reply comes to 48 KB.
- `game/tools/etl_boss_population_verify.gd`: 6/6 (300 s at 800 DPS, and the full fight at 2500 DPS).
- `research/tools/wire/hp_cap_rejoin_wire_check.py`: PASS, with the server at BARSTEAK_HP_BUDGET=6000.
  - ETL mid goes over the budget while Ann fights.
  - Up to 35 enemies reach her without hit points; nothing is held back.
  - Her largest reply re-encoded with every prop is 5.2 KB.
  - The rejoin-loop steps also pass.
- ETL game 22/22; ETL playable 771/771.
