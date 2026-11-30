# Eschaton's rotating mission gates

The user asked whether the real game's portal rotation had been captured ("there can be multiple egys open and stuff").
It had been. This document covers what the captures show and how the original-client server now reproduces it.

## 2026-11-21: Eschaton as live again (the current rule)

USER-REQUESTED 2026-11-21: "the portal rotating is quite broken. Let's switch eschaton back to it's original size, making everything the same except keeping the key master."

- **Size:** the wings are off by default (`EschatonWings.enabled()` needs `BARSTEAK_ESCHATON_WINGS=1`). Eschaton is the September capture's own record: floor x 0..2512, 233 objects, no wing towers, walkways, lodge or Derelict shelf (ESCHATON_WINGS.md).
- **Gates:** 35 of the 36 live slots rotate (`RETAIL_GATES slots=35 taken=1`); the 36th holds the Derelict. 15 of the 35 are a zone's own; the other 20 take any gate (table below; `retail_game.gd` `LIVE_SLOT_GATES`, `GateRotation.set_slot_gates`).
  - Unopened 301 s, open 240 s, refill 10–20 s, the keyuse per gate: the native rules are unchanged, and the same for both kinds of slot (MEASURED below).
- **No fixed mission portal stands in Eschaton** (`retail_game.gd` `_live_gates`, `_free_gate_slot_portals`, logged `RETAIL_ESCHATON_LIVE_GATES`). MEASURED: live had none; the September snapshot's 34 portals are that moment's gates. Removed:
  - every WorldMissions portal (`WorldPortal_*`, including the Elite Graveyard's on ledge 38);
  - the Hive's two (slots 154452 and 154448), USER-STATED 2026-11-21: "Actually, remove hive and elite hive from eschaton." Both maps stay, reachable by `/map`. Both slots are any-gate slots in the captures, so they rotate like the rest.
- **The Derelict stands top right.** USER-STATED 2026-11-21: "have the derlict still be in the top right".
  - INFERRED: the spot. Live slot 154430, box (2148.5, 960, 55, 80), feet (2176, 1040): the right tall tower's topmost right-hand shelf, the mirror of its wing spot (the topmost left shelf).
  - That slot is an any-gate slot in the captures, so no zone loses its own slot. It holds no gate (`DERELICT_SLOT`, `_derelict_feet`).
  - With `BARSTEAK_ESCHATON_WINGS=1` it goes back to the wing shelf.

### Two user rules over the data (USER-STATED 2026-11-21, relayed, with a screenshot of the towers)

- **"ff should only appear on that one spot where it rotates with fb, same for fb."**
  - Frozen Blight and Fire Forest stand only on the stump (154439). The any-gate slots draw the other 14 (`retail_game.gd` `STUMP_ONLY_GATES`).
  - The captures disagree: FB/FF were 12 of the 126 gates seen in the any-gate slots (4 on the right, 8 on the left).
- **"The portals on the right side should be much more likely to be elite portals. on the right side, 33% of the portals that rotate and don't have a fixed portal assignment should be elite."**
  - I flagged that 33% was below the plain mix (8 Elite of 14 = 57%). The user then said "Make it 67%" and "I think I meant that the left side should have the 33% thing".
  - So the any-gate slots **stand about 67% Elite on the right and 33% on the left**. Each draw rolls Elite or normal first, then picks any Elite alike, else any of the 6 others alike (`retail_game.gd` `RIGHT_SIDE_SLOTS` / `RIGHT_SIDE_ELITE_SHARE`, `LEFT_SIDE_SLOTS` / `LEFT_SIDE_EXTRA_SLOTS` / `LEFT_SIDE_ELITE_SHARE`; native `GateRotation.set_slot_elite_share`).
  - The rolls are set lower than those shares: **0.62 right, 0.26 left**. Under the normal cap (below), a capped normal draw becomes Elite. USER-STATED: "so that it ends up being 66% on the right for elite maps and 33% on the left".
  - The rolls were tuned in 6-hour simulations of this layout (standing Elite: right 0.65–0.67, left 0.32–0.34).
  - INFERRED which slots count as each side:
    - **Right**, x > 1256: the 8 any-gate slots, all on the right tall tower: 154440, 154444, 154447, 154450, 154445, 154446, 154448, 154452. 154430 there is the Derelict's.
    - **Left**, x ≤ 1256: the 12 any-gate slots on the left tall tower and the short tower beside it: 154360, 154539, the extra slot (324.5, 992), 154427, 154428, 154538, 154453, 154434, 154473, 154441, 154472, 154432.
  - Every zone slot on the right is an Elite zone's; every one on the left is a normal zone's.
  - The captures disagree: the right's any-gate slots held Elite 33 times in 56 (59%), the left's 42 in 70 (60%). No side difference shows. USER-STATED 2026-11-21.
- **The normal-map cap** (USER-STATED 2026-11-21, relayed): "For the whole map, make it so that there can only be at most two of non elite maps in eschaton". Confirmed: at most that many portals of each normal map at once, its own zone slot included; Elite maps uncapped.
  - Then, asked directly with the numbers, the user chose a cap of **3**. At 2 there is room for only 6 extra normal portals Eschaton-wide, so the left couldn't stand below ~54% Elite even when always drawing normal; the right then sat near 94%.
  - Measured options (6 h simulations, standing Elite left / right):
    - cap 2 with rolls 0.33 / 0.67: 0.62 / 0.85;
    - cap 2 with the left always drawing normal: 0.54 / 0.94;
    - cap 3 with rolls 0.26 / 0.62: 0.32–0.34 / 0.65–0.67 (built).
  - Native `GateRotation.set_normal_cap` (`retail_game.gd` `NORMAL_GATE_CAP` 3): a slot that may hold more than one gate draws only the normal maps under the cap. It counts every other slot's standing gate, and counts an empty zone slot as held for its own map, so a zone slot refilling never makes one too many. With no normal map left, it draws Elite.
  - Not in the data: live had no such cap (the captures show uniform draws).
- **Checks:**
  - `gate_rotation_verify.gd` PASS: a 0.33 slot drew Elite 0.328 of 20,000; a slot without a share drew 0.570 (8/14 = 0.571).
  - `gate_rotation_verify.gd` (3 h of this layout, cap 3, rolls 0.26 / 0.62): no normal map ever stood more than 3 times; standing Elite 0.320 left, 0.673 right.
  - `gate_rotation_wire_check.py --part original` PASS 42/42:
    - never more than 3 of a normal map (sampled every 0.5 s);
    - the any-gate slots drew only the 14;
    - on that sample the right drew 0.69 Elite of 32 and the left 0.29 of 49.

### The Star Cathedral's Difficulty (USER-STATED 2026-11-21)

"SC difficulty should be extreme"; "esc should be extreme as well"; "everything else is right just sc is wrong".

- The Star Cathedral portal sends `mk 5`, Extreme (`retail_game.gd` `SC_PORTAL_MK`). MEASURED live too: `lobby.scportal` has `mk 5` in every KEY capture.
- It was `mk 1` (Low), from the generic portal rule "2 if Elite, else 1".
- The Elite Star Cathedral is that same portal, opened with an elite key (`elite_key.cpp`), so it shows Extreme too.
- Every other portal's `mk` is unchanged: the gates' measured values, the Derelict's 5.
- Check: `gate_rotation_wire_check.py --part original` PASS 40/40. After `/opensc`, the Star Cathedral portal reads `mk 5`.

### Per slot (MEASURED 2026-11-21)

Source: the six live KEY captures of 2026-11-06/07, 214 distinct gates over all 36 slots, plus the September snapshot. Tools: `research/tools/sbpe_mac_elite/eschaton_slot_mix.py` and `eschaton_slot_timing.py`, run on `export_capture.export` of each capture.

- **15 slots only ever held one zone's gate** (5–7 gates each, every one that zone). The September snapshot's portal in each agrees.
  - The stump held Frozen Blight 4 times and Fire Forest once. That is also the user's own rule since 2026-11-13.
  - So: a dedicated slot for each of the 16 gates, except normal Fire Forest, which shares the stump with Frozen Blight.
- **The other 21 held any of the 16** (146 gates, all 16 types). The mix reads as uniform (INFERRED).
  - χ² is about 29 at 15 df: possibly not uniform, but no rule shows. The counts: EUB 16, EVQ 15, VQ 14, TL 13, ETL 13, EST 10, EFF 10, EGY 9, ST 8, EFC 8, FF 8, FB 6, GY 6, EFB 5, FC 3, UB 2.
  - A refill repeated the gone gate 1 time in 20: no "never the same twice" rule shows.
- **Timing is the same in both kinds of slot:** unopened 300.9–301.2 s (12 zone-slot and 22 any-slot gates); refill 10.4–19.1 s (12 and 20 pairs).
- **Positions** are EschatonMap logical px; feet = (x + 27.5, y + 80).

| Slot | Box x, y | Feet | Holds | Seen (n) | Source |
|---|---|---|---|---|---|
| 154439 (stump) | 996.5, 1840 | 1024, 1920 | Frozen Blight, Fire Forest (and nowhere else: USER-STATED 2026-11-21) | FB 4, FF 1 | MEASURED (+ USER-STATED 2026-11-13) |
| 154455 | 836.5, 1664 | 864, 1744 | Fungus Cave | 7/7 | MEASURED |
| 154435 (walkway over the shop) | 580.5, 1696 | 608, 1776 | Vanquished | 6/6 | MEASURED + USER-STATED 2026-11-21 "can only have vq" |
| 154438 | 676.5, 1600 | 704, 1680 | Underground Base | 7/7 | MEASURED |
| 154443 | 500.5, 1568 | 528, 1648 | Strands | 5/5 | MEASURED |
| 154436 | 756.5, 1552 | 784, 1632 | Graveyard | 6/6 | MEASURED |
| 154442 | 340.5, 1632 | 368, 1712 | Temple of the Lost | 6/6 | MEASURED |
| 154449 | 1540.5, 1488 | 1568, 1568 | Elite Frozen Blight | 5/5 | MEASURED |
| 154426 | 1620.5, 1536 | 1648, 1616 | Elite Fire Forest | 6/6 | MEASURED |
| 154433 | 1716.5, 1424 | 1744, 1504 | Elite Fungus Cave | 6/6 | MEASURED |
| 154431 | 1812.5, 1472 | 1840, 1552 | Elite Vanquished | 6/6 | MEASURED |
| 154437 | 1860.5, 1600 | 1888, 1680 | Elite Underground Base | 6/6 | MEASURED |
| 154451 | 1956.5, 1536 | 1984, 1616 | Elite Strands | 6/6 | MEASURED |
| extra (not in the Sept snapshot) | 1956.5, 1280 | 1984, 1360 | Elite Graveyard | 6/6 | MEASURED |
| 154454 | 1972.5, 1408 | 2000, 1488 | Elite Temple of the Lost | 5/5 | MEASURED |
| 154430 | 2148.5, 960 | 2176, 1040 | the Derelict (no gate) | any 7 | USER-STATED "top right"; spot INFERRED |
| 154360 | 420.5, 880 | 448, 960 | any but FB/FF; ~33% Elite standing | 6 | MEASURED; share USER-STATED |
| 154539 | 500.5, 928 | 528, 1008 | any but FB/FF; ~33% Elite standing | 5 | MEASURED; share USER-STATED |
| extra | 324.5, 992 | 352, 1072 | any but FB/FF; ~33% Elite standing | 6 | MEASURED; share USER-STATED |
| 154427 | 500.5, 1056 | 528, 1136 | any but FB/FF; ~33% Elite standing | 7 | MEASURED; share USER-STATED |
| 154428 | 340.5, 1120 | 368, 1200 | any but FB/FF; ~33% Elite standing | 6 | MEASURED; share USER-STATED |
| 154538 | 516.5, 1184 | 544, 1264 | any but FB/FF; ~33% Elite standing | 6 | MEASURED; share USER-STATED |
| 154453 | 340.5, 1248 | 368, 1328 | any but FB/FF; ~33% Elite standing | 6 | MEASURED; share USER-STATED |
| 154434 | 500.5, 1312 | 528, 1392 | any but FB/FF; ~33% Elite standing | 6 | MEASURED; share USER-STATED |
| 154473 | 324.5, 1376 | 352, 1456 | any but FB/FF; ~33% Elite standing | 5 | MEASURED; share USER-STATED |
| 154441 | 500.5, 1440 | 528, 1520 | any but FB/FF; ~33% Elite standing | 6 | MEASURED; share USER-STATED |
| 154472 | 324.5, 1504 | 352, 1584 | any but FB/FF; ~33% Elite standing | 5 | MEASURED; share USER-STATED |
| 154432 | 324.5, 1728 | 352, 1808 | any but FB/FF; ~33% Elite standing | 6 | MEASURED; share USER-STATED |
| 154450 | 2052.5, 848 | 2080, 928 | any but FB/FF; ~67% Elite standing | 5 | MEASURED; share USER-STATED |
| 154440 | 1956.5, 896 | 1984, 976 | any but FB/FF; ~67% Elite standing | 6 | MEASURED; share USER-STATED |
| 154444 | 1956.5, 1024 | 1984, 1104 | any but FB/FF; ~67% Elite standing | 5 | MEASURED; share USER-STATED |
| 154446 | 2164.5, 1088 | 2192, 1168 | any but FB/FF; ~67% Elite standing | 7 | MEASURED; share USER-STATED |
| 154447 | 1972.5, 1152 | 2000, 1232 | any but FB/FF; ~67% Elite standing | 8 | MEASURED; share USER-STATED |
| 154445 | 2148.5, 1216 | 2176, 1296 | any but FB/FF; ~67% Elite standing | 6 | MEASURED; share USER-STATED |
| 154448 (was Elite Hive) | 2164.5, 1344 | 2192, 1424 | any but FB/FF; ~67% Elite standing | 6 | MEASURED; Hive removed, share USER-STATED |
| 154452 (was Hive) | 2148.5, 1472 | 2176, 1552 | any but FB/FF; ~67% Elite standing | 6 | MEASURED; Hive removed, share USER-STATED |

- **Not covered by the data (INFERRED):**
  - the any-slot mix (uniform);
  - the stump's split (uniform between its two);
  - refills uniform within 10–20 s;
  - every gate's age at boot;
  - where a returning player arrives;
  - how a gate closes early (full, boss down, empty).
- **The record's frozen gates go too** (`_drop_captured_gates`, logged `RETAIL_ESCHATON_CAPTURED_GATES dropped=25`). This applies whenever the rotation is on, in either mode.
  - The September capture froze the 25 closed gates standing at that moment as record objects: 154427 and on, vid `nu<zone>portal`, interact 0, drawn at z 0, each in a live slot. Live, those objects *were* the rotation.
  - MEASURED 2026-11-21: the wire check's client got all 25 in its CreateWorld, beside the rotating gates.
  - So until now the client drew a dead closed portal in 25 of the slots: under the slot's rotating gate (often a different zone's), and alone in every refill gap. That fits the user's "quite broken".
- **Routes:** each gate leads to the ready mission of its name (`_mission_titled`). Since 2026-11-21 that's all 16:

| Normal | → | Elite | → |
|---|---|---|---|
| Frozen Blight | fb_run | Elite Frozen Blight | efb_run |
| Fire Forest | ff_run | Elite Fire Forest | eff_run |
| Fungus Cave | fc_run (key 2) | Elite Fungus Cave | efc_run (key 2) |
| Vanquished | vq_run (key 7) | Elite Vanquished | evq_run (key 7) |
| Underground Base | ub_run (key 3) | Elite Underground Base | eub_run (key 3) |
| Strands | st_run (key 5) | Elite Strands | est_run (key 5) |
| Graveyard | gy_run (key 4) | Elite Graveyard | egy_run (key 4) |
| Temple of the Lost | tl_run (key 6) | Elite Temple of the Lost | etl_run (key 6) |

- **Kept:** what live Eschaton had (Home, the Star Cathedral's portal and its elite-key use, the Key Depository, the shops), plus the key master on his own bench (object 59, x 117 y 1970: where the capture has the bench man, his spot since 2026-11-10).
  - Also still there, and not live (non-portal extras the request didn't name): the perf chest and the Santa hat on the EC shop's first stand.
- **A player back from a mission** arrives where that mission's fixed portal stood (`Room.world_portal_at`: its slot's feet; the Elite Graveyard on ledge 38), as before. INFERRED: no capture shows where live put a returning player.
- **Earlier rule:** `BARSTEAK_ESCHATON_FIXED_PORTALS=1` brings back the 2026-11-11..21 rule (the sections below): fixed portals stay, only empty slots rotate, the stump rule. Add `BARSTEAK_ESCHATON_WINGS=1` for the wings.
- **Checks (2026-11-21):**
  - `gate_rotation_verify.gd` PASS (the native rules);
  - `gate_rotation_wire_check.py --part original` (now the default part; gate clock ×20): **PASS 38/38**.
    - 140 gates seen; 30–35 standing at once.
    - 60 gates in the zone slots, every one its slot's own; 154435 Vanquished 4/4.
    - 80 gates in the any-gate slots, all 16 types.
    - All 16 types entered their runs.
    - It checks:
      - the September size, the key master on bench 59, the Derelict's card on 154430;
      - no fixed mission portal (the Hive's two included) and no frozen record gate;
      - 35 slots, 15 zone slots, 20 any-gate slots;
      - each zone slot holds only its own gate (154435 only Vanquished), and the any-gate slots draw all 16;
      - the Derelict's slot never holds a gate;
      - every gate is the measured live gate of its name;
      - a fresh gate of each of the 16 enters its run.
    - An earlier run (all 36 slots any-gate, before the per-slot rule) passed 33/33.
    - The first run of all, before `_drop_captured_gates`, failed only "no fixed mission portal": the 25 frozen record gates. That run is how they were found.
  - boot clean: 0 SCRIPT ERROR / Parse Error.
  - The older parts set the earlier rule's env themselves.

**USER-STATED 2026-11-11, after seeing it live: "the actual protals that were there are ALWAYS there. only the empty slots rotate."** (Superseded 2026-11-21, above.)
- Eschaton's own portals stay exactly as they were: every WorldMissions portal, the Hive's two, the Star Cathedral's, Home. None of them expires, vanishes, moves or is replaced.
- Gates fill only the gate slots that none of those portals stands in or overlaps.

Labels:
- **MEASURED**: read from a capture of the live game.
- **DECOMPILED**: read from the Mac 1.14.6 client's disassembly.
- **INFERRED**: our reading, not seen directly.
- **USER-STATED** / **USER-REQUESTED**: the user's own words.

Code:
- Rules and numbers: `native/src/gate_rotation.{h,cpp}` (`GateRotation`).
- Glue: `game/server/retail_game.gd`, section "gate rotation".
- Wire check: `research/tools/wire/gate_rotation_wire_check.py`.

**The rotation is ON unless `BARSTEAK_GATE_ROTATION=0`.** USER-REQUESTED 2026-11-11: "Put in the portal rotation, activated."
- History: an unfinished build went live in the 04:16:57 UTC deploy. The user said "can u undeploy the portal work also", so it was opt-in until it was finished.
- With `=0`, or with a library that has no `GateRotation`, Eschaton has only its own portals, as before.

## Evidence

**Live game: the user's KEY captures**
- Location: `~/Downloads/SBPE-Mac-Windows-Parity/key_captures/2026110[67]-*`.
- Exported with `research/tools/sbpe_mac_elite/export_capture.py`.
- Six visits to Eschaton, 5–204 s each, on three live server worlds.
- 248 distinct gates.
- An object's snapshot `posetime` (its age in ms) plus the time to its destroy gives a gate's whole life, even when the capture is shorter than that life.

**September snapshot**
- File: `research/docs/references/eschaton_capture_20260918_133540.json`.
- Its 34 gate slots are `EschatonMap.PORTALS`.

**The Nov 9 KEY captures are not the live game.**
- `20261109-112817`, `-144955` and `-145752` are captures of **our own server**. MEASURED:
  - their CreateWorld has `zone "lobby"` and `invultime`, which the live server never sends (its `zone` is empty);
  - their 12 gates are exactly our Eschaton of that day: Hive, Elite Hive, Elite Star Cathedral (r4's own, not a live gate), Graveyard and the eight Elite runs, all with our `mk 1/2`.
- So the "only 12 portals" question is not about player count. Those captures show our fixed portals, not the live rotation.

## MEASURED: the live rotation

| What | Measured |
|---|---|
| Slots | 36 fixed gate slots: the September 34, plus two more at client (132.5, −480) and (1764.5, −192), which are EschatonMap (324.5, 992) and (1956.5, 1280). The Star Cathedral's portal is separate (its own slot, lobby.scportal). |
| Standing at once | 33–36 gates (36 at one visit). |
| Mix | Any of the 16 gates (8 zones plus their Elites), re-rolled for every new gate. Duplicates are common (e.g. 6 Elite Vanquished at once). Over 248 gates no gate stands out from uniform (χ² 20.6, 15 df). |
| New gate | Create `{xmp, ymp, wmp 28160, hmp 40960, interact 1, recommend 1, vid "nu<zone>portal"}`. In the same packet, ModifyProps 26 `interactdescription {type 3, gatename, requireddeed, mk, numused 0, totaluses 40}` and, for a zone that takes a key, ModifyProps 52 `interactreaction {keyuse}`. |
| Unopened life | `interact` goes 0 at 300.0 s; the gate is destroyed 1.0 s later, **reason 1**. The total is 301.0 s every time. |
| Refill | The slot gets a new random gate **10.4–19.1 s** after its gate is destroyed, at the same spot. All 32 slot pairs fit, both after an unopened gate's end and after an opened one's. Every new gate that could not be paired fell in a slot already empty when the capture started. |
| Opening (a key used) | The **same object**: ModifyProps 14 `lifetime 240000`, 43 `vid "<zone>portal"`, 25 `interact 255`, 52 with **no value** (keyuse cleared), and 26 with `numused 1`, `requireddeed −1`. |
| Entries | Each entry adds 1 to `numused` (a ModifyProps 26), up to `totaluses` 40. |
| Open end | Destroyed when its lifetime runs out, **reason 6** (LIFETIME). A snapshot carries `lifetime` as the time left. |

**Per gate (MEASURED)**

| gatename | unopened vid | opened vid | mk | unopened requireddeed | keyuse |
|---|---|---|---|---|---|
| Frozen Blight | nuiceportal | iceportal | 1 | −1 | — |
| Fire Forest | nuforestportal | forestportal | 1 | −1 | — |
| Fungus Cave | nucaveportal | caveportal | 2 | −1 | 2 |
| Vanquished | nucityportal | cityportal | 2 | −1 | 7 |
| Underground Base | nudumbportal | dumbportal | 3 | −1 | 3 |
| Strands | nujungleportal | jungleportal (INFERRED) | 3 | −1 | 5 |
| Graveyard | nuhulkportal | hulkportal (Sept snapshot) | 4 | −1 | 4 |
| Temple of the Lost | nulabportal | labportal (INFERRED) | 4 | −1 | 6 |
| Elite Frozen Blight | nueiceportal | eiceportal | 2 | −1 | — |
| Elite Fire Forest | nueforestportal | eforestportal | 2 | 1 | — |
| Elite Fungus Cave | nuecaveportal | ecaveportal | 3 | 2 | 2 |
| Elite Vanquished | nuecityportal | ecityportal | 3 | 7 | 7 |
| Elite Underground Base | nuedumbportal | edumbportal | 4 | 3 | 3 |
| Elite Strands | nuejungleportal | ejungleportal | 4 | 5 | 5 |
| Elite Graveyard | nuehulkportal | ehulkportal | 5 | 4 | 4 |
| Elite Temple of the Lost | nuelabportal | elabportal | 5 | 6 | 6 |

Notes on the table:
- The keyuse values are this server's existing rule (`KeyDepository.portal_zone`): EFB and EFF take no key, and an Elite takes its normal zone's key.
- `interact`: 1 unopened, 0 in the last second, 255 open. INFERRED: a mask of who may use the gate (255 = anyone, Sparks included). The server sends the measured values.

## DECOMPILED: what `mk` and `requireddeed` do

Source: Mac 1.14.6 `GateInteractElement::create`, 0x1000b6680.

**`mk`**
- The tooltip's **"Difficulty"** line (0x1000b72a9).
- Its text comes from `_difficultyMap` (0x1001fc300): 1 Low, 2 Medium, 3 High, 4 Very High, 5 Extreme.
- `mk` gates nothing.
- Before this change our portals sent `mk 2` for any Elite and `1` otherwise. The gates now send the measured value.

**`requireddeed`**
- −1 means none (`cmpl $-1`, 0x1000b6700).
- Otherwise the client tests that bit of the player's deeds (`btl`, 0x1000b6720; AccountProgress.deeds is bit `1 << ZoneType` per completed zone).
- Without the bit, the tooltip is the red line "You must complete a <zone> to open this portal". That replaces the key text, and the element shows no press prompt.
- So live, an unopened Elite gate needs its normal zone completed. The opened gate shows −1, so the requirement is only for opening, not joining. That last point is INFERRED from the values.
- Whether the client also refuses the press itself is not determined (INFERRED: probably).

**This server sends `requireddeed −1` on every gate.**
- Its deeds come only from the missions it runs (`retail_game.gd _deeds`).
- Of the normal zones, it runs only the Graveyard. With the measured values, six of the eight Elite gates could never be opened here.
- This conflicts with our rules, so ours win (`GateRotation::REQUIRE_DEEDS`).

**`recommend 1`** is on every live gate and is sent as is. INFERRED: the client's "recommended object" marker (`HUD::getRecommendedObj`).

## What this server does

**Slots: only the empty ones (USER-STATED, above)**
- A slot rotates only if no interactable Eschaton already has sits on it or overlaps it. That covers the portals, Home, the pillars and the shops, plus the Star Cathedral portal's spot, which is checked even while that portal is away (`_fixed_boxes`).
- Of the 36 MEASURED slots, 25 rotate. The other 11 hold, or touch, Eschaton's own portals: the eight WorldMissions portals in capture slots and the Hive's two, among others.
- The boot logs the count: `RETAIL_GATES slots=25 taken=11 ...`.
- The rotation starts once the server's Eschaton room is built (at boot), because its portals decide which slots are empty.

**Gates: only the types Eschaton already has its own portal for.** USER-REQUESTED 2026-11-11, after the 06:33 UTC deploy: "for portal rotation the portals that rtoate should actually be enterable. Perhaps only put portals in the rotation that we have added so far and that are already in eschaton."
- `_setup_gates` reads Eschaton's own MissionPortal nodes. A gate type rotates only if one of them has that name, and the gate leads to that portal's `mission_map`. So it goes through the same `run_entrance`, `/quick`, group arrival, faction lock and announcement, and takes the same key (`_mission_zone` of that map, exactly as the portal's own reaction). No key for EFB and EFF, and none in Singleplayer.
- Today that's the same nine, each matching its own portal:

| Gate | Leads to |
|---|---|
| Graveyard | hulk_normal |
| Elite Frozen Blight | efb_run |
| Elite Fire Forest | eff_run |
| Elite Fungus Cave | efc_run |
| Elite Vanquished | city_boss |
| Elite Underground Base | eub_run |
| Elite Strands | est_run |
| Elite Temple of the Lost | etl_run |
| Elite Graveyard | egy_run |

- The boot logs each gate's map and key zone: `RETAIL_GATES ... gates={"Graveyard": {"map": "hulk_normal", "keyuse": 4}, ...}`.
- **Left out** (not playable here): Frozen Blight, Fire Forest, Fungus Cave, Vanquished, Underground Base, Strands and Temple of the Lost (the seven normal zones but the Graveyard).
- A zone can have both its own fixed portal and gates. Each opens its own instance: the fixed portal its one-per-mission portal (key = the mission), every gate its own (key = `gate:<oid>`).

**Mix and timings**
- The mix is uniform over the playable gates (INFERRED, since the live mix is uniform over all 16).
- Timings are as measured.
- At boot every slot stands with a random age in [0, 300) s, so the gates don't all end together (INFERRED; a live server has been up a while).

**How gates are published**
- As live objects: one object each, ids 7000000+, drawn by the client from its vid (the live way).
- **Drawn as live portals draw.** Every one of the September snapshot's 34 portals has `z 0`, `pose 1`, `draw`, `decorate` and `boundsworld` (MEASURED, open and unopened alike), and the gates now send the same values.
  - The cause: an object whose Properties never set `z` draws at **40** (DECOMPILED `WorldView::getObjectZ`, ESCHATON_CAPTURE.md). The first gates sent no `z`, so one standing on the stone spire drew behind the spire's scenery. USER-REPORTED 2026-11-11 from a live screenshot: "the portal in. the top right the art is layered wrong its layerede bellow the background".
  - `pose 1` picks the clip's POSE_AIR state, as live.
  - No slot needed dropping: every rotating slot is a slot where live portals stand (the September 34 plus the 2 seen in the November captures).
- Eschaton's own portals keep their own publication (an art sprite plus an invisible interact target) and are not touched.

**Per-portal instances**
- `portals` is keyed per portal: `"gate:<oid>"` for a gate, and the mission's base map for the one-per-mission portals (Star Cathedral, Hive, a `/map` trip).
- Each record carries its `"mission"`.
- A press on a gate goes through `_pressed_gate` into `run_entrance` and `_instance_for`, so two Elite Frozen Blight gates open two instances (`efb_run@boss#1`, `#2`), each with its own count, timer and rooms.
- Every reader was moved to per-portal keys: `_mark_wipe`, `_portal_holds`, `_close_room` ("empty"), `_close_boss_portal` ("boss"), the Cathedral's close ("cathedral", `/closesc`), `_show_open_portals` ("timer").
- `GroupArrival.decide` now finds the portal by instance (`native/src/group_arrival.cpp`).
- Unchanged: key spending (`_spend_key`), the faction lock, the open announcement, `/quick` entrances, rejoin and `/tp` (both carry their instance), the elite key and the Key Master.
- `RETAIL_TRAVEL` lines now end with `room=<key>`, so each trip's instance shows.

**Gate life on this server**
- **Unopened:** 300 s, then interact 0, then destroyed at 301 s with reason 1 (MEASURED).
- **Opened:**
  - `lifetime` is the time left; 240 s (MEASURED).
  - USER-STATED: after the 10th entry it drops to 30 s.
  - The publisher never re-sends a lifetime that falls, so `GateRotation` leaves `lifetime` out of one publication and the next one sends the cut value.
  - At the end the gate is destroyed with reason 6.
- **Closed early, reason 1 (INFERRED; no live capture shows these):**
  - at 40 entries (USER-STATED cap; live totaluses 40);
  - when its mission's boss falls (USER-REQUESTED "close when the boss is defeated");
  - when its instance empties (Singleplayer).
- In every case the slot refills 10–20 s later (the refill MEASURED; its distribution, uniform, INFERRED).

**Clearing the key reaction**
- Live clears the keyuse reaction when a gate opens (ModifyProps 52, no value).
- The native diff never cleared message fields, so an opened portal kept asking joiners for a key. That included the old fixed portals.
- `starbreak_server.cpp` now clears `interactreaction` when a row drops it.

**Development knob:** `BARSTEAK_GATE_CLOCK=<factor>` runs the measured timings that many times faster.

## One slot, two gates (USER-REQUESTED 2026-11-13)

The user pointed at the portal on the short striped stump left of the central statue, with the Home capsule to its left: "this portal here should only rotate between fb and ff, and fb and ff should only appear there".
- That spot is live slot **154439**: box (996.5, 1840, 55, 80), feet (1024, 1920), on the stump's top ledge (record object 68). In the September snapshot it held an open Frozen Blight portal ("iceportal").
- Until now, Eschaton's own Frozen Blight portal (`WorldPortal_fb_run`) stood there, fixed.
- Now (`retail_game.gd` `GATE_SLOT_ONLY`):
  - With the rotation on, that fixed portal gives way (`RETAIL_GATE_SLOT_ONLY 154439 WorldPortal_fb_run gives way`), and the slot rotates only "Frozen Blight" and "Fire Forest".
  - Neither type rotates in any other slot, the wing towers included.
  - Each leads to the ready mission of that title (`_mission_titled`): Frozen Blight to `fb_run`, keyless as before. No "Fire Forest" mission exists yet, so for now the slot rotates Frozen Blight alone; Fire Forest joins once a mission of that title exists.
  - Timers, keyuse and counts are as for every slot.
  - The other slots rotate the remaining types: Graveyard, and the Elite Frozen Blight, Fire Forest, Fungus Cave, Vanquished, Underground Base, Strands, Graveyard and Temple of the Lost.
- **Native:** `GateRotation.set_slot_gates(per_slot)`, called before `setup`, gives each slot the gate names it may hold. A restricted slot draws only from those; one allowed no playable gate stays empty.
- **Fallback:** a library without the method (the `game/bin` libraries until MapWork rebuilds them) keeps the fixed Frozen Blight portal there and rotates neither type anywhere, so Frozen Blight still appears only at that spot. The live server builds its Linux library from `native/` at deploy, so it gets the full rule.
- **Checks** (scratch macOS debug library built from `native/` into the scratchpad; `game/bin` untouched):
  - `gate_rotation_verify.gd` PASS 29/29. Over 20,000 rotations of 6 slots the only-slot held only Frozen Blight and neither type appeared elsewhere. With a Fire Forest mission added, the two shared the slot 2005/1995 and still never appeared elsewhere. A slot allowed no playable gate stays empty.
  - `gate_rotation_wire_check.py --part only` (gate clock ×20, 90 s, about 300 gates): the slot holds only Frozen Blight, no other gate is either type, the Derelict shelf never holds a gate, and a press on the slot's gate enters `fb_run`.

## With the rotation off (the default): what is different from before

The refactor ships even while the rotation is off. With it off:
- Eschaton is unchanged: no gates, the same portals.
- Every portal is keyed by its mission, exactly as before, so `portals[mission]` holds the same record plus a `"mission"` field.
- Every rule is unchanged: keys, timer, crowd, capacity, faction, announcement, `/quick` entrances, wipes, boss close, Cathedral close.

The differences:
- **The keyuse reaction is cleared** (native, `starbreak_server.cpp`). When a portal opens and its row drops `interactreaction`, the client is now sent ModifyProps 52 with no value, as live does. Before, the client kept the keyuse reaction on an open portal: a joiner's tooltip still said "Use a <zone> key", and their client took a key itself on entering. This applies to any object that drops its reaction.
- **Stale portals are logged.** A portal found already past its time or full when someone presses it is now closed through `_close_portal`, so `RETAIL_PORTAL_CLOSED <mission> #n timer|full` is logged. Before, it was dropped silently. The effect is the same.
- **`RETAIL_TRAVEL` lines end with ` room=<room key>`.**
- **GroupArrival lookup** (`group_arrival.cpp`): an "@" destination's portal is looked up by the mission first, as before, and by instance only when that record is another instance's. With the rotation off this never changes the answer. `decide` only sees the instance `_instance_for` just took from that same mission-keyed record. A rejoin (`GroupArrival.rejoin`) and `/tp` (a spot of its own) don't call it, and `/rapid` stays in the player's own instance, which `decide` leaves early.

## Verified (2026-11-10/11, local, macOS debug library built 23:15)

**`game/tools/gate_rotation_verify.gd`** (`godot --headless --path game -s res://tools/gate_rotation_verify.gd`): PASS 23/23. The native rules, to the millisecond:
- interact 1 at 299 999 ms and 0 at 300 000; standing at 300 999 and gone at 301 000, INTERNAL.
- No opening once shut.
- Open: the same object, vid, interact 255, lifetime 240000, deed −1, no reaction.
- An open gate doesn't end on the unopened clock.
- The crowd cut: lifetime left out of one publication, then sent; it is never lengthened.
- Closed with LIFETIME, and the slot refills.
- 4500 refills all within 10 000–20 000 ms.
- The mix is even over the 9 gates (462–541 each).

**`gate_rotation_wire_check.py --part all`** (ports 53476–53478, 2026-11-11 00:30): PASS 67/67. The real server process and synthetic protocol clients.

Part baseline (rotation off): records Eschaton's 63 interact targets and portal art rows, the reference for the other parts. The portals among them: the 9 WorldMissions portals, Hive and Elite Hive.

Part cap (`BARSTEAK_PORTAL_CAPACITY=3`, rotation on):
- Every one of Eschaton's own portals is there, identical to the baseline. No gate sits on or over any interact target.
- totaluses shows 3. Three players enter through one gate into one instance; at 3 it goes, reason 1 ("full"); nobody follows; the slot refills 10–20 s later.
- The fixed Elite Vanquished portal still opens its own instance (`city_boss #2`, no gate). An Elite Vanquished gate beside it opens another (`city_boss #3 gate=…`).

Part live (measured clock, about 6 min):
- At entry:
  - Eschaton's own portals are identical to the baseline.
  - 25 slots rotate and 11 are taken (`RETAIL_GATES`); 25 gates stand, none on or over any interact target.
  - Only the 9 playable gates, with duplicates; every gate is a live unopened gate.
- Bob opens a gate of one zone and Cy a second gate of the same zone:
  - two instances, each its own count;
  - same object, keyuse cleared, lifetime = the time left;
  - Ann joins each one with no key spent.
- The crowd cut on gate 2: lifetime re-sent at about 30 s, then reason 6.
- Gate 1 ends at 240 s, reason 6, where its published lifetime ran out.
- Rotation, as the client saw it:
  - an unopened gate shuts at 300.2 s and is gone at 301.2 s, reason 1;
  - every unopened end comes 0.75–1.26 s after its shut;
  - all 25 refills come 10.35–19.34 s after, at the same spot.
- Through the whole 330 s: no change and no destroy to any of Eschaton's portals, identical to the baseline at the end, and no gate ever on or over a target.

Earlier runs:
- Another session's hat stands (not portals) re-make their targets at every 30-minute boundary (`HatShop`, `floor(unix / 1800)`). They were in the first version of the "no change" assertion, which now covers portals only.
- With other servers running on the same machine, the client saw shut→gone gaps of up to 1.33 s. The check allows 0.6–1.5 s, and the rule itself is exact (`gate_rotation_verify.gd`).

**With the rotation off** (the default, as deployed), the re-keyed portal code on the old path, final code, 2026-11-11 00:20–00:50, two checks at a time:
- `quick_portal_wire_check.py` PASS 24/24.
- `sc_portal_open_wire_check.py` PASS 23/23: SC untimed, full, `/closesc` "cathedral"; EFB timer.
- `key_reward_wire_check.py` PASS 180/180 (callouts and key grants).
- `rejoin_room_wire_check.py` PASS 21/21.
- `group_arrival_wire_check.py` PASS 32/32.
- `game/tools/callout_verify.tscn` 34/34 and `quick_entrance_verify.tscn` 35/35. Both write `game.portals[<mission>]` directly.
- `elite_key_wire_check.py`: 21 pass, 9 fail, none from this work.
  - Its step 5 waits for the Star Cathedral portal to "shut on its 4-minute timer". Since 22:15 on 2026-11-10 that portal is untimed (`PortalRules`, the elite-key session: "SC portals untimed"), so it never shuts and the 8 checks that follow fail with it. The elite-key note records this check passing 30/30 at 13:10, before that change.
  - The ninth, "/keys lists 2 unbound keys", is EliteKey/KeyMaster code, which this work does not touch.
  - The check needs updating for the untimed SC portal.

**`gate_rotation_wire_check.py --part all`, final code (2026-11-11 ~11:20 EST, with the draw fields; macOS libraries rebuilt then): PASS 106/106** (baseline, types with `/quick` on and off, cap, live). `gate_rotation_verify.gd`: PASS. The "identical to rotation off" comparison covers Eschaton's 47 portal objects; the hat stands change stock every 30 minutes.

**Draw fields:** in the cap and live parts, every gate seen, at entry and through the whole run, has the live portals' `z 0`, `pose 1`, `draw`, `decorate` and `boundsworld`. The check reads them from the September snapshot and asserts that all 34 portals agree.

**`--part types`** (USER-REQUESTED "enterable"; gate clock ×10 so every type comes round): the rotating types are exactly Eschaton's own portal types, and the 7 others are left out. One fresh server per pass, because a fixed portal is one per mission and stays open 4 min.
- For each type, Ann presses a fresh unopened gate, then that type's own portal. Both open a new instance of the same destination, announce it alike, and spend a key alike: Graveyard, EFC, EVQ, EUB, EST, EGY and ETL take one; EFB and EFF don't.
- `/quick` on: all 9 types to the same place (runs to `<run>@boss@default`). In the first run, one ETL gate didn't come round within the check's 40 s window; the window is now 90 s.
- `/quick` off: all 9, runs at their first floor (`efb_run@entry#n`).
- Bob joins Ann's Elite Frozen Blight through the gate and through its own portal: her room and a group arrival (`RETAIL_GROUP_ARRIVAL`) both ways.

**Not verified: the live journal.** Reading Oracle's journal to see what happened when players pressed gates after 06:33 UTC was refused here by the permission rules ("Production Reads"), and no real client was run (the user's StarBreak was running). So no live gate press has been examined.

**Keys: the client's own spend (reproduced and fixed 2026-11-11).**
- What happens: on a press of a key-taking portal (fixed or gate), the client takes a key itself (its keyuse reaction), and its account report (MT129) replaces the server's keys. When that report reached the server before the press:
  - a player with exactly one key was refused ("You need a … key") after the client had spent it;
  - a player with more lost a second key, which the client's later reports never restored (byte-identical repeats are skipped).
- Reproduced with `research/tools/wire/portal_key_race_wire_check.py` on the old library: 7 failures, both kinds, for a fixed portal and a gate.
- The fix:
  - `starbreak_server.cpp` notes each zone whose count an account report lowers below the server's.
  - `_instance_for` asks `take_key_drop(id, zone, 3000 ms)`. If this press's key was already taken that way, it doesn't spend again (logged `RETAIL_KEY_PAID_BY_CLIENT`).
  - The usual order (press, then report) is unchanged.
  - After the fix the check passes 21/21: one key enters through the portal and a gate ("0 left"), three keys keep two, the usual order keeps one, and no key is refused and logged.
- Every refused portal press is now logged: `RETAIL_PORTAL_REFUSED <id> <mission> <reason>[ gate=<oid>]`, with reason `no_key zone=<z>`, `gate_shut` or `faction`. Before, only the player's chat line showed it.
- The Key Depository pillars (`_retail_deposit`) spend keys the same way, so they get the same guard (the main session's request, 2026-11-11).
  - When the client already paid, the deposit counts without spending again, logged `RETAIL_KEY_PAID_BY_CLIENT <id> pillar <object> zone=<z>`.
  - A deposit refused for want of a key is logged `RETAIL_DEPOSIT_REFUSED <object> by <id> no_key zone=<z>`.
  - The check's cases 6 and 7 cover it: one key with the report first deposits, and three keys with a report of two keep two. Full check: PASS 28/28.
  - The pillar path isn't separately reproduced on the old code; it calls the same `_spend_key` as the portal cases that were.
  - Separately, `game/tools/key_depository_verify` fails one check unrelated to this: `/keys` now lists one more line, the unbound keys.

**With the rotation on by default** (2026-11-11 00:55–01:30, no env override; the portal lookups skip gates):
- All pass: quick_portal 24/24, sc_portal_open 23/23, group_arrival 32/32, rejoin_room 21/21, quick_arrival 20/20, portal_announce 21/21, hidden_anchor 10/10, sc_boss_warp 13/13, sbpe_vid 32/32, key_master 42/42, elite_key 30/30 (since updated by its own session), key_reward 180/180, callout_verify 34/34 and quick_entrance_verify 35/35.

**Headless boot** (`starbreak_server.tscn --map=eschaton --duration=20`): clean with the rotation on and off, after every save of `retail_game.gd`.

## Not done / open

- Libraries:
  - macOS debug and release rebuilt (23:15).
  - Windows DLLs and web wasm **not** rebuilt. Without `GateRotation` the glue falls back to the fixed portals, and the `interactreaction` clear and the GroupArrival lookup are missing there.
  - The Oracle deploy builds the Linux library from `native/`.
- Not measured live:
  - a gate reaching 40;
  - what a gate does when its boss dies;
  - the press refusal for a missing deed.
- Older wire checks pressed a portal by its gatename, taking the first object of that name, and a gate of the same name could be found first. These now skip gates (ids 7000000+) and pass with the rotation on: quick_portal, group_arrival, rejoin_room, quick_arrival, portal_announce, sc_portal_open, hidden_anchor, sc_boss_warp and key_master. sbpe_vid reads only ids 2000000–2999999, and elite_key's portal list holds with gates, so neither needed a change.
- Real client: not run. These checks use synthetic protocol clients only, so how the client draws the gates is not yet seen.
