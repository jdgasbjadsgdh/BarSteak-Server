# Enemy hits: what the client decides, and why big enemies "regenerated" (2026-11-21)

USER-REPORTED 2026-11-21: "enemies with a lot of health still sometimes
regenerate health/dont seem to count hits. can we just make it like the real
game where enemy kills are reported by the client?"

## 1. What the real game does

| # | Finding | Grade | Source |
|---|---|---|---|
| 1 | There is no hit, damage or kill message from the client. Client → server traffic is `TimePasses {dt}` (15), `PlayerInput {total, hit, unhit}` (14), `ServerDeltaAck {worldstate}` (13), plus `ModifyInv` / `WorldCreated`. | DECOMPILED + MEASURED | `research/tools/sbpe_windows_maps/native/generated.h` (structs); `ITEM_FLOW_INVESTIGATION.md` (live send counts: only 0xD, 0xF, 0xE, 0x12, 0xB) |
| 2 | The client writes its `WorldState` (every object's hit points as it sees them) into the ack only when a Delta sets `staterequested`. | DECOMPILED | `NET_SMOOTHNESS.md` §1.1, `WorldClient::handleServerDelta` 0x1000f4aa0 |
| 3 | The live server never sets `staterequested`: 0 of ~222,000 Deltas in 13 captures. So it never receives the client's view of enemy HP at all. | MEASURED | `NET_SMOOTHNESS.md` §1.3 |
| 4 | Each client computes its own hits (`WorldObject::doDamage` builds a `GeneralUpdate_Damage {ownerid, objid, val, iscrit, armormitigated, x, y}`). The others get that update in the hitter's sub-world. A player's own hits are never sent back to it. | DECOMPILED + MEASURED | `CALLOUT_TRACKER.md`; `NET_SMOOTHNESS.md` ("live never echoes a player's own hits") |
| 5 | A REMOVETYPE 1 enemy is removed by the client that spends its last hit point, at once. A REMOVETYPE 0 enemy (mechs, encounter parts) goes below 0 on the client and is destroyed by the server, 220–274 ms later. | MEASURED | user's EGY captures, side note `enemy-death-delay.md` |
| 6 | A boss the server keeps alive shows a number running below 0, and the server never re-sends its HP. | MEASURED | `SC_BOSS_MEASURED.md`; SBPE README (COMMUNITY) |
| 7 | Since the client's hits never travel up, the live server must reproduce them itself. It re-simulates each player's sub-world from its inputs and time steps, and the per-Delta acks tell it what that player was seeing. | INFERRED (from 1–4) | — |

**Conclusion.** The real game does not take kill reports from the client.
What it does guarantee is that a hit the player sees is never taken back:
- the client's own number only falls, and is never corrected upward for its own hits;
- the server reaches the same hits by replaying the client's inputs.

BarSteak cannot replay the original client's simulation, so it asks for the
state reply (`staterequested`) and credits the HP drops the client reports
(`retail_game.gd _state`). That is already the nearest equivalent of "the
client reports its hits". The bug was this server overriding that report.

## 2. Cause (MEASURED)

The state reply dropped every row below 0, except a hidden-HP boss's. Once a
client's number on an enemy passed 0, its further hits could not be reported.
Two "corrections" then pushed the number back up:

- **`RETAIL_HP_RESEND`** (`ServerGlue.credit_loop`, the stuck rule). The enemy was not listed for 500 ms while the server still had it alive, so the server re-sent its value.
  - Elite Vanquished boss (`city.gd gated_damage`): the claws have 1600 HP and a floor falling from 1200 to 0 over 24 s; the body has a 5000 floor.
  - Oracle journal, 48 h: 93 re-sends in one co-op fight (`evq_run@boss#756`). Also ETL, EST and EFC bosses, EUB mids and others.
- **`RETAIL_HP_REFUSED`** (`_refused`). It reset an encounter-owned object to its encounter's last value 500 ms after the last credit.
  - The ETL mid's 9000-HP `lab.zshield` shields take their damage in `fullrun_lab_mid.cpp`, which never sends their hit points back. The silence read as a refusal.
  - Oracle, 7 days: about 220 resets, nearly all on these shields, including `0 -> 9000` (co-op `etl_run@mid#60`).

Reproduced with `research/tools/wire/hp_rise_check.py` (synthetic
original-protocol clients, 60–120 ms proxy). `negrows=1` models the current
client module. Settings: ETL mid, `target=lab.zshield`, 150 damage every 100 ms, 60 s.

| | HP jumps up while hitting | credited / dealt | hits to kill 9000 HP (ideal 60) |
|---|---|---|---|
| solo, before | 63 (to 9001) | 144 % (re-credited after resets) | 135 |
| solo, after | **0** | **100 %** | **60** |
| 2 players, before | 72 (`-300 → 0 → 9000`) | 93 % | 267 |
| 2 players, after | **0** | **100 %** | **64** (in-flight overkill) |
| 2 players, after, native publication rows (as live) | **0** | — | **63.5** |

## 3. The fix (`game/server/retail_game.gd`, GDScript glue only)

Everything below applies only to a client whose module reports rows below 0
(report 136 `negative-rows=1`: the current Mac, Windows and web modules;
`native/client/retail_menu.cpp write_state` keeps every row but -1).

- **`_state`.** That client's rows below 0 are credited for every object, as a hidden boss's already were.
  - Damage pools and gates are the exception: they keep their own rule (a gate counts hits).
  - The native `ServerGlue.state_observed` is only passed `expected` instead of `hidden_now`; no native change.
  - So the client is never "not listed" because of its own hits, and the stuck re-send no longer fires.
- **`_credit_hit`**, in a room where every player's module does that (`_room_below_zero`):
  - `_refused` is not armed: no `credited_at` meta, which the native and GDScript row builders both read. The client keeps reporting every further hit, and the encounter keeps being told and decides on the death, as live does.
  - An encounter-owned (removetype 0) object that a credit takes to 0 is kept at 1 until its encounter ends it, so no publication sends a drawn, living object at 0.
  - `_own_credit` runs after the encounter's answer. A floor the encounter keeps (EVQ claws) is then not published as a rise.
- **Sane limits.**
  - Damage below 0 kills nothing its encounter keeps alive: floors and timers stay server-side.
  - In the callout tally (`_tally_damage`, damage-squared lottery), the part of a credit below 0 counts only up to the HP the enemy had here, so a forged huge negative inflates nothing.
  - `_kill_pending` (an immediate publication) fires only on the credit that crosses 0, not on each report below it.
- **Unchanged.**
  - Clients without such a module, and any room with one, keep the earlier rules (re-send, `_refused`).
  - `BARSTEAK_BELOW_ZERO_CREDIT=0` turns all of it off.

## 4. Checks

- **`hp_rise_check.py`**, as in the table above, plus a 2-player run on the native publication rows (`env:BARSTEAK_LATENCY_TRACE=0`). In every run: 0 script errors, 0 would-abort events, 0 `REFUSED` and 0 `RESEND`.
- **Synthetic EGY boss room** (Godot enemies, before the change): solo and 2 players, 0 lost and 0 rises. The problem is not in the Godot-enemy path.
- **`game/tools/state_credit_verify.tscn`**: 76/76.
- **Boot**: hub plus one room host (`--room-hosts=1`, `BARSTEAK_ROOM_HOST_MAPS=all`). Both READY, 0 SCRIPT ERROR / Parse Error.

## 5. Not verified / not covered

- **Real clients.** No real Mac, Windows or web client was run. The module's below-0 rows were read from source (`write_state`) and from earlier use by hidden-HP bosses.
- **EVQ boss floors** (claws, body) were not played. The ETL run covers below-0 crediting and `_refused`, but not `_own_credit` after a synchronous floor. That part is INFERRED from `city.gd`.
- **Wire runs were single-process**, not hub plus room host. Room hosts run the same `retail_game.gd`; only the boot was checked there.
- **Asynchronous native kernels** that answer a credit with a higher HITPOINTS a step later still publish that rise (unchanged).
- **Gated objects** (removetype 0 at 1 HP or less, e.g. the EVQ tanks waiting for their timer) keep the gate's 1↔2 re-arm (unchanged).
- **No damage-rate cap.** Pre-existing, not introduced here: a modified client could already report any enemy at 0 and have the rest credited.

## 6. Graveyard generators: "overreported"? (2026-11-21, follow-up)

USER-REPORTED (relayed): "Also damage on teh generators in egy and gy seems to
be overreported idk if that's true".

**Verdict: BarSteak does not apply more damage than the client deals.** No
over-application was found on either kind of generator. A different defect
was found: the field generators' HP number jumps up.

### Boss-ship generators (`hulk.weakspot*`, EGY / GY boss)

Source: the friend's captures, `builds/map-captures-20261121/Captures/egy_captures/`.
Every session with generators there was played on BarSteak: they carry the
3500000+ hurtbox ids and 0xF1 sprite tags.

- **Solo** (MEASURED, 10/10 generators): the server destroyed each one only after the client's own number had passed 0, 114–197 ms later.
- **Co-op** (MEASURED): every destroy lines up with teammates' relayed hits (e.g. 554+224+115+825 before one destroy).
- **Hit size** (MEASURED): non-crit hits on generators are 74–200, matching the same player's hits on unarmored scavengers (120–197).
  - The large numbers are crits. That character has crit chance 82.5 %, crit ×6 and +50 % damage.
  - Its crits are 1606 / 1868 on generators and up to 5797 on armor-75 mechs (crits ignore armor).
- **Armor** (UNRESOLVED): no retail recording of an armed weakspot's armor was found. BarSteak publishes none.
  - If retail has some (the field generators and mechs have 75), retail's non-crit numbers on it would be about 4× smaller.
  - That is the only way "overreported" could be true. It needs a retail boss-room capture.

### Field generators (`hulk.fgen`, `egy_run` floors)

**Retail** (MEASURED):
- Sources: the friend's retail sessions 20261118-220544 / -220639 (no BarSteak beacon), and `references/damage_number_capture_20260924`.
- Properties: 3000 HP, armor 75, no MAXHITPOINTS, ownertype 0, no removetype.
- Hits show armour-mitigated numbers 3–24; crits 237–368.

**BarSteak on the wire** (`hp_rise_check.py map=egy_run@purple@default any=1 target=hulk.fgen negrows=1 dump=hulk.fgen ends=1`):
- Properties: 3000 HP and armor 75 (right); **removetype 1** (retail has none, so the client ends it itself).
- **Solo:** 26 upward jumps in 40 s, and 3920–3960 damage dealt to kill a 3000-HP generator.
- **2 players:** 82 jumps and 159 co-op resets in 50 s; 1.11× the HP dealt per kill.
- **Damage was lost, not added.** A generator removed with only 40–240 dealt is its pair, retired when the other one opened the field, as in the reference mechanics.

**Cause** (INFERRED from the trace): `fullrun_egy_live.cpp feedback` answers each credited hit with HITPOINTS one kernel step later.
- By then the server has already credited newer hits.
- So `_unechoed` / `_coop_value` read the late value as a rise, publish it, and the client's newer hits are wiped from its number.
- Example: published 3000 → 2240 while the client was at 2120.

**Fixed** (USER-APPROVED 2026-11-21: "Yes, fix it"), GDScript glue only, no native change:
- **`WorldHost.hp_answer`**: an encounter's HITPOINTS answer is held below by the credited damage it does not hold yet (`hp_pending`).
  - An answer above the encounter's previous value (a heal, its next stage) is taken as it is.
  - `encounter_hp` is still the encounter's own value.
- **`retail_game.gd _credit_hit`**: a credit adds to `hp_pending` only when the encounter did not answer within `on_damage` (a native kernel). City's synchronous floors are unaffected.
- It covers every native-kernel run object, so `gy_run` too (same path, INFERRED; not run).

Verified, same wire settings:

| | HP jumps | damage per own kill (3000 HP) |
|---|---|---|
| solo, before | 26 in 40 s | 3920–3960 |
| solo, after | **0** | **3000** |
| 2 players, before | 82 (159 co-op resets) | ~3300–3400 in all |
| 2 players, after | **0** (0 resets) | **3160** in all (in-flight hits) |

- `state_credit_verify` 76/76; boot with a room host clean.
- Not done: (b) removetype 0 for `hulk.fgen` as retail (it changes who ends it, not the damage).
- Not done: the SC runs' full-object refresh (`full_run.gd`, `reply.objects` → `object.set_props`), which bypasses `WorldHost.set_props`.
