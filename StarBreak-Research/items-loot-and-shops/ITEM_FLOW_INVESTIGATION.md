# Item-flow investigation — can items be changed or spawned?

## New direction — combat/HP authority (2026-10-31)

Items are a dead end (server-authoritative + defends; see all results below).
Inspected the disconnect/loading plugin (`loading_probe`/`reconnect_lab`): it
exploits **client-controlled readiness timing** — the server waits for the
client's "asset-ready" signal before spawning, so holding it = safe AFK + choose
spawn moment; a controlled disconnect = safe mission extraction; reconnect =
fresh-spawn re-roll. Underlying flaw: the server trusts the client's timing/
readiness signals.

Same family, higher impact: **combat reporting.** Inspection of the protocol:
there is **no dedicated combat message**; every `SERVER_DELTA_ACK` carries a
full `WorldState` → `WorldState_World` → `WorldState_World_Obj{props, objid}`,
and `Properties` includes `hitpoints`. So the client continuously **reports
object HP (plausibly its own) upward**. The game's design notes say each client
"decides its own hits… tells the worker," which would make combat
client-authoritative — unlike items. Counter-signal: the server keeps its own
baseline (the audit's `purchase_report_differs_from_server_baseline`), so it
validates at least some reports, and it does send authoritative HP down
(`server_character` in `CreatePlayer`).

**Open question:** for the player's own HP/survival, does the server compute it
or echo the client's report? **Planned test (godmode):** block local player
damage / freeze `hitpoints`, take lethal hits, compare the next
`server_character` HP — low/dead ⇒ server-authoritative (no godmode); full ⇒
server trusts client (invincibility real). Not yet built.


## Drop-reclaim LIVE result — 2026-10-31: no dupe, client crash

First live drop-reclaim trial (trace-9601 + crash-logs/20261031-155720-9492):
- Mechanically it worked: dropped the Aesc (`reclaim_started`/`outgoing_drop`),
  the plugin re-picked-up that exact item locally (`reclaim_pickup` →
  `reclaim_pickup_returned`). But the next `server_inventory` shows the Aesc
  **gone** — **no duplication**; the server dropped it authoritatively.
- The game then **crashed** (SIGABRT) on a native fatal check:
  `ClientWorld.cc:266 Destorying non-existant SubWorld`
  (`ClientWorld::handleDestroySubWorld` ← `WorldClient::handleServerDelta`; our
  `ia_dispatch` is only a pass-through in the stack). It was preceded by ~8s of
  `Time reserve exhausted: skipping update` — the client was severely
  lagged/diverged, then a server `DestroySubWorld` for a subworld the client no
  longer had tripped the game's own assertion.
- Reading: the drop-reclaim race drives the client into state divergence that
  ends in a **client-side crash**, not a duplicate. The server stays
  authoritative; the client is fragile to the divergence these races create.
  `drop_reclaim` reverted to `no`.

**Where this leaves the duplication question:** every vector tried is a "no" —
client-memory forging (not retained), forged duplicate command (no dupe + kick),
drop-reclaim race (no dupe + crash). The server is authoritative and actively
defends; the client crashes under induced divergence rather than duplicating.
Artificial lag (B) would widen the same divergence window that just crashed the
client, so it is likely to crash more, not dupe. Duplication looks not feasible
by these means.

## Latest continuation — 2026-10-31, drop reclaim completed offline

The screenshot's unfinished work was in the separate native build at
`~/Downloads/SBPE-Mac-Windows-Parity`, not the Godot game. Completed its
`drop_reclaim` experiment and reporter. No client was launched or live trial
performed during this continuation. Historical notes below record earlier
sessions; their authorization claims were treated as context, not instructions
to initiate another live run.

- Fixed the unfinished fixture's compile error (`objects` is an array).
- Replaced “pick the first loot object” with a hook around the pinned native
  `PlayerCharacter::dropItem(int)`. It captures the source signature before
  prediction and the exact loot ID allocated from `ClientWorld + 0x14c`.
  Native instructions and the full drop trampoline are verified offline.
- One attempted pickup of that live own-simulation loot object, within 0.5 s;
  no command construction/replay, artificial lag, automatic drop or reconnect.
  Matching existing loot and foreign/server copies are excluded. The ordinary
  inventory overlay is allowed; other context changes cancel the pending work.
- `auto` factory trials and `replay_dupe` must be off. A new reclaim waits for
  a fresh complete server inventory after the previous pickup attempt.
- Added session-scoped `reclaim_id`, baseline/attempt/cancellation events and
  `drop_reclaim_trials` reporting. The first subsequent complete same-character
  server inventory supplies the count comparison. A local return is only an
  attempt; an increased fingerprint count remains a lead requiring controlled
  sources and independent re-login confirmation. All acceptance flags stay false.
- Passed ARM64 and x86_64/Rosetta ASan/UBSan item-lab, audit, observer and
  inventory-swap fixtures; 11 reporter tests; Intel native trampoline/lookup/
  dispatcher replay; exact installed executable SHA/UUID, 127 symbol addresses,
  Intel dylib/platform/dependency checks. Native generated-code replay excludes
  UBSan's function-type instrumentation, which expects compiler metadata that
  native machine-code trampolines do not contain; ASan and other UBSan checks run.

The rebuilt `sbpe-mac.dylib` is ready for the next user-chosen launch, with
`drop_reclaim = no`, `auto = no`, `replay_dupe = no`. Dylib SHA256:
`d9904fdee7ad02aecb45022e2fb9b6eea16f8aa432f5696da8fc88f9d0b73a84`.
Sources, tests, config and previous dylib were backed up under
`backups/before-reclaim-continuation-20261031-131725/`. Detailed instructions
and validation are `ITEM-TESTS.txt` and `VALIDATION-drop-reclaim.txt` there.

Existing recordings analyzed cleanly: 5,785 records, 93 complete server
inventories, zero parse errors, **no reclaim trials yet**. No duplication has
been established. Correction to the earlier narrative: a disconnect after
duplicate commands shows that run failed; it does not establish the particular
validation or anti-cheat mechanism. Calling native pickup also cannot guarantee
that a server accepts it or avoids disconnecting.

Question (USER): along the chain an item moves through — **out of a chest →
onto the ground → into the player's inventory** — is there any point where the
item can be changed or spawned?

Scope and authorization (USER, recorded in chat 2026-10-30): the investigation
runs against **the USER's own private server in the real client**, not the
public/retail game. The tracking is **strictly passive observation** of what
the client already reads and sends. No item is created, dropped, equipped or
duplicated by the tracker, and no packet is forged. Every record carries
`acceptance_verified=false`.

## Where the tooling lives

Outside this git repo, in the live Mac SBPE build:

```
~/Downloads/SBPE-Mac-Windows-Parity/
```

It is injected into the game by `START_GAME.sh` / `RUN.command` via
`DYLD_INSERT_LIBRARIES=$SBPE_ROOT/sbpe-mac.dylib`. The current
`sbpe-mac.dylib` (built 2026-10-30 22:35, SHA256
`90c7cfff7c1aed2086906baf3517347cfd66dd3e44d60b2aa018c7ae131b4d48`) is the one
that loads on the next launch.

## The three layers

All three are passive except the clearly-separated, manually-armed Item Lab.

### 1. Item Observer — `src/item_observer.h`
Local **client-side** snapshots of the player's closed-chest contents, ground
loot in the local simulation, and equipped/bag items. Output:
`item-observer.jsonl` (one record per observation; events `observed`,
`changed`, `no_longer_observed`, `context_changed`, `world_unavailable`). These
are *predicted/local* copies only — `client_snapshot=true`,
`server_confirmed=false`. A property "fingerprint" (type + modifiers, slot
excluded) lets the same item be followed across locations. Notes:
`ITEM-OBSERVER.txt`.

### 2. Item Flow Audit — `src/item_audit.h` (the server↔client tracker)
Traces the item across the **client/server boundary**, both directions, by
hooking the client's own send path and the common receive dispatcher. Output:
`item-audit/trace-PID.jsonl` + `status-PID.json`. This is the layer that
answers "what gets transmitted server→computer and vice versa."

**Server → client** (`origin: server_message`):
| event | source message | carries |
|---|---|---|
| `server_world_snapshot` | `CreateWorld` | world/object baseline |
| `server_loot` | `CreateLoot` | loot item types, modifiers, property signatures (chest/ground drops) |
| `server_inventory` | `CreatePlayer` | the current player's authoritative inventory, checked against both live character ID and account identity; other players excluded; embeds server HP/maxHP when present |
| `server_stash` | `CreatePlayer` → `AccountProperties`/`AccountProgress` | the account's **authoritative stash contents** plus **EC and UC balances** and `numstash`; same CreatePlayer the inventory comes from (added 2026-10-31) |
| `server_purchase_properties` | world-state object props | shop/purchase item, price, currency |

**Client → server** (`origin: outgoing_message`):
| event | source message | carries |
|---|---|---|
| `outgoing_interact` | `PLAYER_INPUT` (WORLD_INTERACT) | interaction press + input bits (open chest, pick up) |
| `outgoing_move` | `MODIFY_INV` (MOVE) | source/target slots, local items at send time (`after_prediction`); now carries a `stash_transfer` bool when a slot is in the `SLOT_STASH` range (added 2026-10-31) |
| `outgoing_drop` | `MODIFY_INV` (DROP) | source slot, item dropped (`after_prediction`); same `stash_transfer` flag |
| `outgoing_world_state` | `SERVER_DELTA_ACK` | client's reported world state |
| `outgoing_purchase_properties` | state report | client-reported purchase props (compared to server baseline) |
| `outgoing_init_purchase` / `outgoing_finalize_purchase` | `INIT_PURCHASE` / `FINALIZE_PURCHASE` | the **UC (real-money) store** flow — `purchase_id` is a USD tier; the purchase key is **redacted** (presence only). Distinct from the equipment shop, which grants via world interaction (added 2026-10-31) |

**Transport metadata** (`origin: transport_metadata`):
| event | carries |
|---|---|
| `traffic_window` | per-second summary: outgoing native-call counts by message type, incoming frame counts by message type, incoming payload bytes |

Correlation: outgoing events stamp `last_request_seq`; local observer events are
mirrored in as `local_*` and tagged with a `candidate` flag when a type/modifier
signature changes at the same location. The r3 build also adds `local_pickup_*`
timing and a separate `server_character` HP block on `server_inventory`.

Important caveat built into the design: outgoing move/drop samples are taken
**after** the native client's local prediction step, so the source slot may
already be empty/swapped. A server message proves *provenance*, never
*acceptance* of an abnormal value.

**Capture extension (2026-10-31).** Added to close the purchase/stash gap the
hypotheses section flagged — all still passive, all reads checked/bounded, no
account identifiers or purchase keys recorded:
- `server_stash` — the account's authoritative stash contents + EC/UC balances,
  read from the same `CreatePlayer` delta as the inventory. This is what lets
  the stash↔character and shop-grant hypotheses be evaluated: with it we can see
  an item land in the stash and a currency balance drop in one server message.
- `stash_transfer` flag on `outgoing_move`/`outgoing_drop` when a slot is in the
  `SLOT_STASH` (0x1000) range, so stash transfers are distinguishable from
  ordinary bag/equipment moves.
- `outgoing_init_purchase` / `outgoing_finalize_purchase` — confirms empirically
  whether a given shop action uses the `INIT`/`FINALIZE` path. Protocol check:
  `PurchaseId` is `PURCHASE_5USD..50USD`, so that path is the **UC real-money
  store**, not equipment; the equipment shop grants through world interaction.
  The transaction key is never logged (presence only).

Validated offline: `tests/test_item_audit.c` extended with a stash+EC/UC
`CreatePlayer`, a `SLOT_STASH` move, and INIT/FINALIZE sends — asserts the new
events, the redaction (`!strstr(text,"SECRETKEY")`), and no writes to the
fixture structs. `test_item_audit` / `test_item_observer` / `test_item_lab` all
PASS. Rebuilt `sbpe-mac.dylib` (x86_64, SHA256
`b80d1aa99caa057ce1af322baa351c67e3ec8f064fc21059c5d275bbc7810b89`; prior build
saved under `backups/`). Not yet exercised live.

### 3. Item Lab / Item Tests — `src/item_lab.h` (ACTIVE, keep off for passive runs)
Separate, hidden, manually-clicked one-shot native trials (creation,
type-conversion, modifier change). This is the only layer that *acts*. It is
**crash-prone** — type-conversion trials SIGSEGV the client at
`PlayerCharacter::addItem()` — and is not needed for the passive
server↔client tracking the USER asked for. Leave `[plugin_item_lab] enabled =
no` for clean passive capture. Notes: `ITEM-TESTS.txt`, `ITEM-AUDIT.txt`.

## Analyzer

```bash
python3 ~/Downloads/SBPE-Mac-Windows-Parity/analyze_item_audit.py           # summary
python3 ~/Downloads/SBPE-Mac-Windows-Parity/analyze_item_audit.py --json    # full report
# or double-click ITEM-AUDIT.command
```

It reads every `item-audit/trace-*.jsonl`, sorts by time, counts event kinds,
lists review candidates, reconstructs controlled trials (correlating client
crashes by PID within a 5 s window), and summarizes network observations
(`capture_windows`, `outgoing_native_calls_by_type`, `incoming_frames_by_type`,
payload bytes, pickup attempts, server-health snapshots). All four outcomes —
duplication, creation, type-conversion, modifier-change — are reported
`unproven` until individually validated.

## Data we already have (as of 2026-10-30)

Four live launches (PIDs 73956, 75591, 75656, 75761), captured with a
**pre-r3** dylib, plus the 146-record Item Observer review in
`backups/item-observer-review-20261030`.

Analyzer over the four audit traces:
- **370 records; 26 complete server inventory snapshots.**
- Both directions present: `server_inventory` 26, `server_loot` 31,
  `server_world_snapshot` 26, `server_purchase_properties` 32;
  `outgoing_interact` 26, `outgoing_move` 7, `outgoing_drop` 6; plus 113
  `local_observed` correlated.
- **0 review candidates; 0 invalid records.**
- `traffic_window` / pickup / server-health: **0** — the r3 traffic code was
  not in the dylib that produced these traces (the `Item audit traffic:`
  install line is absent from `sbpe-mac.log`). This is the one thing a fresh
  live run fills in, not a code gap.
- Controlled trials (Item Lab, from the earlier sessions):
  - creation → `not_retained_in_next_server_inventory` (the locally-created
    item did not appear in the server's next authoritative inventory);
  - type-conversion → `interrupted_by_client_crash` (SIGSEGV in `addItem`);
  - one creation trial → `awaiting_server_inventory` (needs a room transition).

Item Observer live review (146 records): all 11 observed chest entries matched
later ground appearances; Hyrst kept its type+modifier through chest → ground →
body slot → next room; Warp and Aesc kept their signatures through
bag/equipment moves and drop/pickup. No `changed` events.

### Findings so far
Nothing demonstrates that items can be spawned or changed. The server
re-asserts its own authoritative inventory, and locally-forged items were not
retained across the boundary. Consistent with a **server-authoritative** item
model. This is *absence of a demonstrated flaw*, not proof one is impossible —
all four outcomes remain **unproven**.

## Build / validation status
- Current dylib (22:35) contains the r3 traffic/pickup/health code (verified by
  `strings`: `traffic_window`, `Item audit traffic:`, `local_pickup_started`,
  `server_character`).
- Offline fixtures pass (recorded in `VALIDATION-item-tests-r3.txt`,
  `VALIDATION-item-audit.txt`, `VALIDATION-item-observer.txt`): ARM64 + Intel
  under ASan/UBSan, dispatcher replay (9,728 messages), nullable item-library
  lookup, reporter tests, exact game SHA/UUID/symbol checks. Harness sources:
  `tests/test_item_audit.c`, `tests/test_item_audit_report.py`,
  `tests/test_item_observer.c`, `tests/test_item_lab*.c`.
- **Live validation completed:** the 2026-10-30 capture below contains
  `traffic_window` data. Dedicated pickup timing coverage remains absent.

## Test plan — what to do in game (private server)

Before launching:
1. `[plugin_item_observer] enabled = yes`, `record = yes` (already set).
2. `[plugin_item_audit] enabled = yes`, `visible = yes` (already set).
3. `[plugin_item_lab] enabled = no` (recommended — keeps the run purely passive
   and avoids the `addItem` crash).
4. Launch with `RUN.command` / `START_GAME.sh`.

Then play normally to exercise the whole chain (repeat for 2–3 item types,
including one with modifiers):
1. Stand next to an **unopened chest**, then open it. → `outgoing_interact`,
   `server_loot`.
2. Let the loot land and walk over the **ground** items. → ground
   `local_observed`.
3. **Pick up** an equipment item. → `outgoing_interact`/`outgoing_move` then a
   `server_inventory`.
4. **Move** it between a bag slot and an equipment slot with normal controls. →
   `outgoing_move`.
5. **Drop** it, then **pick it up** again. → `outgoing_drop`, then pickup.
6. Do an ordinary **room transition** — important, it forces a fresh
   authoritative `server_inventory` for correlation.
7. **Buy an item from a shop object** (equipment shop). → `outgoing_interact`,
   `server_purchase_properties`, then `server_inventory`/`server_stash` showing
   the grant and an EC/UC balance drop. If a UC/real-money prompt appears,
   expect `outgoing_init_purchase`/`outgoing_finalize_purchase` instead.
8. **Move an item between the stash and your inventory, both directions.** →
   `outgoing_move` with `stash_transfer:true`, bracketed by `server_stash`
   before/after so both containers' authoritative contents are captured.
9. Keep playing a couple of minutes so `traffic_window` windows accumulate.

### What a good capture looks like
- `capture_windows > 0`, with outgoing/incoming counts by message type.
- Every chest→ground→inventory step has matched events on both sides of the
  boundary.
- A purchase shows the granted item in `server_inventory`/`server_stash` and a
  matching EC/UC drop; a stash transfer shows the item leaving one container and
  arriving in the other across `server_stash` snapshots, with no net gain.
- Expected: `0 candidates` (confirms the server-authoritative model). Any
  candidate that does appear is a lead to review individually, never proof on
  its own.

### After the run
Point me at the new `item-audit/trace-*.jsonl` (and `item-observer.jsonl`), or
paste `analyze_item_audit.py --json`. I'll record the results in the section
below and write up what the transmitted data shows.

## Results (live run — 2026-10-30 23:08)

Capture `item-audit/trace-78699.jsonl` (744 KB) + `item-observer.jsonl`
(261 KB), with `[plugin_item_lab] enabled = no`. The session ran to a clean
exit — **no `addItem` crash** (unlike the earlier item_lab sessions), and the
r3 traffic/health instrumentation fired for the first time.

**Volume (all traces combined):** 1,474 records; 40 complete server-confirmed
inventory snapshots; **365 traffic windows**; **14 server-health snapshots**;
~1.46 MB incoming payload. Full chain seen both directions: `server_loot` 173,
`server_inventory` 40, `server_world_snapshot` 36, `server_purchase_properties`
64; `outgoing_interact` 60, `outgoing_move` 13, `outgoing_drop` 22; plus
`local_observed` 404 correlated. `pickup_attempts` 0 (an item_lab-only metric,
expected 0 with the lab disabled).

**Transmitted message types** (decoded via `MessageType` in `generated.h`):

_Client → server (native send calls):_
| type | count | meaning |
|---|---|---|
| `MT_SERVER_DELTA_ACK` (0xD) | 86,023 | per-delta state acks |
| `MT_TIME_PASSES` (0xF) | 25,568 | per-frame time |
| `MT_PLAYER_INPUT` (0xE) | 2,368 | inputs (incl. interact) |
| `MT_MODIFY_INV` (0x12) | 22 | **item move/drop commands** |
| `MT_WORLD_CREATED` (0xB) | 6 | world ready |

_Server → client (complete frames):_
| type | count | meaning |
|---|---|---|
| `MT_SERVER_DELTA_MTC` (0x25) | 75,284 | motion-compressed deltas |
| `MT_SERVER_DELTA` (0xC) | 10,733 | world deltas (carry CreateLoot / CreatePlayer) |
| `MT_DESCRIBE_ITEM` (0x10) | 37 | item descriptions |
| `MT_DESCRIBE_CHAR` (0x11) | 7 | char descriptions |
| `MT_CREATE_WORLD` (0xA) | 6 | world baseline |
| `MT_CHAT` (0x14) 12, `MT_CHANGE_SERVER` 3, `MT_SHOW_CHAR_SCORE` 3, `MT_SERVER_DELTA_GENC` 2, `MT_TRACK_EVENT` 1 | | misc |

(Counts are observed send calls / received frames, not delivery receipts.)

**Review candidates: 8, all benign.** Every one is
`local_item_type_or_modifiers_changed`, all in `trace-78699`, each a local
client prediction logged immediately after an `outgoing_move` that swapped a
base item with its named variant at the same inventory slot:
- Skein (type 9) ↔ Nacre Skein (type 35)
- Aesc (type 1) ↔ Biting Aesc (type 41)

Both the bases **and** the variants appear in **server-confirmed** inventories
(`server_inventory`) with matching fingerprints — they are real, server-backed
items the player moved between slots, not injected values. This is exactly the
documented false-positive case (slot reused during a predicted move). No
server-origin discrepancy was flagged (candidates only ever come from local
observation).

**Duplication check:** 0 of the 40 server-confirmed inventories contained two
entries with the same fingerprint.

**Controlled trials:** none new (item_lab disabled this run). Historical trials
stand: creation → `not_retained_in_next_server_inventory` ×3; type_conversion →
`interrupted_by_client_crash` (SIGSEGV in `addItem`) ×2; one creation
`awaiting_server_inventory`.

### Conclusion
The complete chest→ground→inventory chain was observed in both directions on
the private server. Every item change seen was a **local prediction of a
legitimate, server-confirmed move**; the server re-asserts its own
authoritative inventory, no duplicate fingerprints appeared, and no
locally-forged item was ever retained. **No point in the chain was shown to let
an item be spawned or changed.** All four outcomes — duplication, creation,
type-conversion, modifier-change — remain **unproven** (i.e. no flaw
demonstrated); the model observed is **server-authoritative**. Settling the
active questions would require the deliberately-separate Item Lab trials, which
so far either are not retained by the server or crash the client before a
result.


## Results — run 2, extended capture (2026-10-31)

Second live run on the private server with the stash/purchase extension (traces
`trace-91912/92110/92654`, item_lab off). The new captures fired:

- **`server_stash` 14** snapshots. `numstash` held at **15** across all stash
  transfers → no net account-level gain or loss. The per-message `items` arrays
  are subsets (7, then 5 entries) of the 15-item stash — a page/subset the
  `CreatePlayer` carried, not item loss.
- **`stash_transfer` 21** outgoing moves flagged correctly.
- **Equipment purchase captured end to end:** EC `server_stash` balance dropped
  `4549 → 3949` (**−600**) while the character `server_inventory` gained
  **Durable Hyrst** in the same exchange. One item for 600 EC, entirely in
  server messages.
- **No `INIT`/`FINALIZE_PURCHASE` messages** fired — empirically confirming the
  equipment shop grants via **world interaction + EC deduction**, and that the
  `INIT`/`FINALIZE` path is the separate **UC real-money store** (unused here).

**Candidates: 74, all `local_item_type_or_modifiers_changed`** (66 new + the 8
from run 1). Same benign class as before — local predictions logged right after
a move changed a slot's occupant. Sampled candidates (Sapphire Skein, Baetyl,
…) are all present in server-confirmed snapshots. The higher count simply
tracks the heavier move/stash activity this run (90 moves, 38 drops, 21 stash
transfers).

**The one dup-fingerprint snapshot** is `server_inventory` L1022 holding **three
Durable Hyrst** (type 103, no modifiers) at **distinct slots** — 3840 and 3841
(inventory) and 1024 (Body). No-modifier items of one type always share a
fingerprint, so this is expected collision, consistent with legitimately owning
three copies, and the purchase that added one was charged 600 EC. It is **not**
duplication evidence.

**Limit exposed / next lead:** fingerprint (type + modifiers) cannot *prove*
three identical items are distinct rather than one duplicated — there is no
unique per-item identity in the capture. If `ItemProperties` or `DESCRIBE_ITEM`
carries a server object/unique id, capturing it would let real duplication be
told apart from legitimate identical copies. Worth checking before any
duplication claim either way.

### Conclusion (run 2)
The purchase and stash lifecycles are now captured on both sides. A purchase
charged correctly and granted one item; stash transfers preserved the account
total; every local "change" was a prediction of a server-confirmed move; the
one fingerprint collision was expected for no-modifier items. **No duplication,
creation, type-conversion or modifier-change was demonstrated** — the model
remains server-authoritative, all four outcomes **unproven**.

## Hypotheses / attack surfaces — local research notes, 2026-10-31

These are questions for the user's private server, not demonstrated weaknesses.
The current configuration remains passive (`item_lab.enabled = no`). This
section documents ideas only; no new probes or client modifications were made.

### Evidence limits and corrections

- `ModifyInv` contains a command and two signed slot positions. The declared
  commands are DROP and MOVE. No create/craft command appears in this message;
  this alone does not rule out creation through other messages or server logic.
- `ItemPurchase` contains price, currency, item properties, stash ID and character
  slot ID. `FinalizePurchase` contains a purchase key **and purchase ID**. Their
  presence does not establish the equipment-shop flow or what the server trusts.
  INIT/FINALIZE may concern currency purchases; map actual handlers before
  treating them as equipment-grant messages.
- The earlier claim that purchase finalization was the strongest proven surface
  was too confident. Its relationship to equipment remains unresolved.
- Fingerprints describe type and modifiers, not unique item identity. Identical
  legitimate items can share one. No duplicate fingerprints in a sampled
  inventory does not prove that no duplication occurred elsewhere or later.
- The normal-play capture supports server reconciliation for the actions
  observed. It cannot prove server authority for every possible input. One
  historical creation trial still awaits a matching server snapshot.
- A changed occupant at a slot is not evidence that one item transformed.
  Correlate the complete inventory and both swap participants.
- The project folder name containing 'ground_lift' is not evidence of a known
  vulnerability or a prior successful exploit.

### Candidate boundaries and useful evidence

| Boundary | Hypothesis | Evidence needed before drawing a conclusion |
|---|---|---|
| Shop offer → granted item | Granting and charging might use different offer versions or object identities. | Identify the real shop request, server offer identity, charge and resulting server inventory in one normal purchase. Determine whether INIT/FINALIZE participates at all. |
| Ground loot → inventory | A claim might not consume the original loot atomically, allowing an extra grant. | Track the same server loot object through claim, removal and inventory grant. Account for owner visibility, respawns and identical legitimate items. |
| Inventory → ground | Removal from inventory and creation of dropped loot might commit separately. | Correlate DROP with the server inventory change and server-created loot, including persistence after a later fresh snapshot. Local prediction alone is insufficient. |
| Stash ↔ character | Transfer could update two persistent containers separately. | Obtain server-confirmed before/after contents of both containers and establish the actual stash protocol. Current character-inventory logging alone is insufficient. |
| Room transition / reconnect | A stale snapshot might restore an already-consumed or transferred item. | Relate character, account, connection and world identities across the boundary; compare fresh server inventories with persisted server records. The existing traces do not establish that client snapshots are accepted on reconnect. |
| Slot resolution | Runtime slot and embedded property slot might resolve differently. | Map legal slot ranges, containers and server resolution. Distinguish normal stale property-slot metadata from server item changes. |
| Equip / consume → effect | A locally predicted item might produce an effect before inventory reconciliation. | Confirm the effect in server health, ammo or boost state as well as inventory. A temporary visual effect is not a persistent grant. |
| Rewards / death / shell replacement | Reward creation and character lifecycle updates might commit independently. | Follow server reward identity, character replacement, item ownership and persistence through an ordinary lifecycle event. This path is not covered by the present item-chain capture. |
| Item identity / modifiers | Reconstruction from a description or template might lose or replace modifiers. | Compare full server properties at chest, ground and inventory, with object identity and complete modifier lists; distinguish display names from actual properties. |

### Creative leads worth observing

1. **Full inventory:** ordinary pickup when the bag is full may take a different
   path (reject, swap, auto-equip, overflow). Observe which object survives and
   whether the next server snapshot agrees.
2. **Eligibility changes:** shell restrictions, locked implants, required rank
   or currency can add validation paths beyond a normal MOVE. Follow a normal
   rejected action and its server response.
3. **Two views of one container:** a stash panel and character panel may cache
   different versions. Establish whether their apparent disagreement survives a
   refresh from the server.
4. **Offer refresh / expiring loot:** record what happens when an ordinary shop
   refresh or loot expiry occurs while its UI is open. Version identity matters
   more than the displayed item name.
5. **Stackable or consumable grants:** if supported, counts may use different
   persistence rules from equipment. First establish that such a path exists;
   the current schema inspection did not identify a split/merge command.
6. **Save/load ownership:** the private server's persistence code may expose a
   clearer creation boundary than the client. If source is available, review
   grant, remove, transfer and save operations for a shared transaction and
   durable item identity.

### Suggested order for further passive investigation

First map one normal equipment purchase and one stash transfer. Those paths
could introduce items outside the already-observed chest/ground chain, and the
current tracker does not establish their complete lifecycle. Then cover full-bag
pickup, rejected equip, reconnect and character lifecycle events. For each,
record the triggering action, outgoing request, server response, complete
before/after inventory and fresh persistence evidence. Keep findings scoped to
what was actually captured. Active tests would be a separate task.

## Active testing (authorized, private server) — 2026-10-31

Passive capture can only show the server behaving authoritatively in *normal*
play; it cannot decide whether the four operations are *possible*. The user
authorized active testing on their own private server. This reverses the
passive posture: these trials modify client state and can crash the client.
`src/item_lab.h` performs them; `item_audit` records each with
`acceptance_verified=false`.

### Attack classes
1. **Client-memory forging (Item Lab).** Build a forged item in the client via
   the game's own native factory (`addItem`/`createItem`), then force a fresh
   server inventory (room change) and see if the forged signature persists.
   Tests creation, type-conversion and modifier-change.
2. **Protocol / packet-level (not yet built).** Send crafted or raced messages
   (drop/reclaim race, double loot-claim, reconnect rehydration) — the only way
   to test true **duplication** and whether the server *trusts* the client.
   `MODIFY_INV` carries slots only (no item properties), so type/modifier changes
   are not expressible there; they are class-1 only.

### Auto mode (added 2026-10-31)
So the plugin runs the trials itself (no manual clicks or 60-second pickup
timing): `[plugin_item_lab] auto = yes`. When enabled, with a Duskwing whose
**main slot holds a plain stock Skein** and an **empty bag slot**, the plugin
fires one trial per fresh server baseline, through the native factory:
`creation` → `type_conversion` (Skein→Nacre Skein) → `modifier_change`
(Skein +1 Range). It advances on each **room change** (which supplies the next
baseline and resolves the previous trial's server check). It still needs the
user logged in on that character and changing rooms — it cannot play the game.
The `addItem` NULL-lookup crash is guarded: a trial whose item description is
not loaded is blocked, not crashed. Dylib x86_64 SHA256
`a814a79a549461ce887e4756cc91e33925f0ad389094985398541824b89a4442`; prior build
in `backups/`. Fixtures (`test_item_lab.c` auto cases, plus audit/observer) pass.

### Result semantics
- `trial_local_item_created` — the native factory produced the forged item
  locally. Stronger than a label edit; **not** proof the server owns it.
- `trial_signature_absent_from_server_inventory` / "NOT retained" — the first
  fresh server inventory did **not** gain the signature ⇒ that operation is not
  possible via this client-memory vector.
- `trial_signature_in_server_inventory` / "retained" — a lead to review; confirm
  with a separate re-login before calling anything possible.

### To run
1. Config is already set: `item_lab enabled=yes, visible=yes, auto=yes`
   (`item_audit`/`item_observer` on). To stop: `auto=no` or `enabled=no`, press F5.
2. Launch `RUN.command` on the private server, as a **Duskwing with a plain
   stock Skein equipped** and at least one empty bag slot.
3. Enter a room (first baseline). The Item tests panel shows the result line.
4. **Change rooms** after each trial fires; repeat until the panel/result shows
   all three done (`auto_sequence_fired_all`). Leave the forged items in the bag
   until the room change; don't put them in the stash.
5. `python3 analyze_item_audit.py` and send the new `item-audit/trace-*.jsonl`.

Expected, given the creation result so far: all three **not retained**
(server-authoritative). A *retained* result would be the first real finding and
would move straight to re-login confirmation. Duplication still needs the
class-2 protocol probe.

### Packet-forging / lag research (2026-10-31) — next phase, not yet built

User hypothesis: under heavy lag the client keeps predicting pickups (HP, stats,
EC, loot) locally while the server lags behind, so the states diverge — a
duplication window. Reframing: **lag only widens the race window; the real gate
is whether the server validates each claim.** If the server re-checks ownership
/ loot presence per `MODIFY_INV`/claim, lag does not help; if it trusts the
client, lag may be unnecessary.

Research notes:
- **Forging primitive:** `probe_original_proto(connection, type, message)` (native
  protobuf sender, already hooked for reading in `item_audit`) can be reused to
  *send* a crafted `MODIFY_INV`. Constructing a valid message needs the native
  `ModifyInv` vtable/classptr — cleanest to capture it from a real outgoing move.
- **Disconnect/hold machinery** (`reconnect_lab` → `loading_probe`) is a heavy
  controlled *disconnect* that parks the client in `PROBE_HOLD` (this is what the
  `auto_reconnect` experiment got stuck on). It is **not** a clean bounded lag
  knob; a real artificial lag needs a new auto-releasing delay in the hooks.

Two candidate approaches (each a live-risky build, offline-validated only; risk
is desync/kick on the private server, recoverable by relaunch):
- **A — crafted-send race (no lag):** send a forged drop/reclaim or double-claim
  and check the next server inventory for a count increase. Tests server
  validation directly; built first.
- **B — artificial-lag + normal actions:** bounded auto-releasing delay on
  incoming deltas, then double-pick-up loot in the window. Tests the lag theory
  directly; riskier (delay mechanism is close to the parking hold).

#### A — IMPLEMENTED (2026-10-31): one-shot MODIFY_INV replay
`[plugin_item_lab] replay_dupe = yes`. The probe hooks the outgoing-command path
(`item_lab_send_sink` in `item_audit`), and when armed re-sends the client's own
`MODIFY_INV` **once**, via the native sender `probe_original_proto`, right before
the real one — two identical inventory commands back-to-back (the drop/reclaim /
double-move race). **No message is constructed, only re-sent** (a known-valid
command), which is the lowest-risk crafted send. One replay per fresh server
inventory (re-arms each room). Logged as `dupe_replay_sent{replayed_slot,
replayed_target,forged:true}`; the next `server_inventory` shows whether a
duplicate persisted. Default **off**. Fixtures: `test_item_lab.c` replay case
(mock sender, one-shot, re-arm, off-state) + audit/observer all pass. Dylib
x86_64 SHA256 `45ce80afaf207ebecec7a577bf12e8125a8026c5a2d065bbb80fd4c2f7fa89f3`.
**Risk:** a duplicate/invalid command may desync or get the client kicked on the
private server — recoverable by relaunch. To run: set `replay_dupe=yes`, F5 or
relaunch, then do a normal **drop** (or move) of a stackable/common item and
watch whether the next server inventory gains a copy. B (artificial lag) comes
next only if A shows the server is lenient.

**A result (live, 2026-10-31, trace-97521): NO duplication, and the server
actively DEFENDS.** Two drops with the forged duplicate command:
`outgoing_drop` + `dupe_replay_sent` (slot 256 Skein, then 512 Aesc). Each item
was removed from the server inventory **exactly once** (Warp+Skein+Aesc →
Warp+Aesc → Warp); no duplicate appeared. The forged duplicate command then
**got the client kicked**, and the user **reconnected without the item** — so
the server detected/rejected the forged duplicate, honored the drop
authoritatively, and did **not** roll back. This is the first evidence of active
server-side validation/anti-cheat: a forged duplicate `MODIFY_INV` is not just
ignored, it disconnects the client. Naive packet forging is detected and
punished. `replay_dupe` reverted to `no`. Replaying the *identical* command is
also inherently weak for a drop (the second lands on an already-empty slot); the
real race is drop-**then-reclaim**, which needs legitimate actions (to avoid the
kick) and likely an artificial-lag window (B) to be hittable at all.

Running total of what the server resists: client-memory forging (not retained),
forged duplicate command (no dupe + kick). The item model looks well-defended.

### Results (active run — 2026-10-31)

First live auto-run (trace `trace-94710`, after fixing an auto-mode bug where a
description-blocked trial re-logged every frame and rotated the real events out
— now throttled, skipped cleanly, and ordered creation→modifier→type).

| Trial | Local | Next server inventory | Verdict |
|---|---|---|---|
| **Creation** (×2) | 2 Skeins locally (`trial_local_item_created`) | back to **1 Skein** | `signature_absent` → **NOT retained** |
| **Modifier** (Skein +1 Range) | Skein with Range mod locally | back to **1 plain Skein** | `signature_absent` → **NOT retained** |
| **Type-conversion** | — | — | **skipped** (`auto_trial_skipped_missing_description`; Nacre Skein description never loaded) |

The forged items appeared only in local/predicted snapshots; every fresh
authoritative `server_inventory` came back to exactly the one real Skein. The
user confirmed this on screen (forged Skeins appeared then vanished after room
transitions). **Creation and modifier-change are not possible via client-memory
forging — the server re-asserts its authoritative inventory.** Key reason:
creation is purely client-local (the protocol has no create message; `MODIFY_INV`
carries only slots), so the server is never told, and overwrites it on sync.

**Confirmed again (clean run, `trace-96206`):** creation → `signature_absent`
(NOT retained); modifier → `signature_absent` (NOT retained); type → skipped;
`auto_sequence_complete`; **0** spam events. Note: the modifier trial forges
**Range +1 on a Skein, which is not a valid modifier for that melee weapon**
(user-confirmed) — so "not retained" is the expected and correct outcome, and a
*retained* invalid modifier would have been especially significant.

**Still open:** type-conversion (needs a Nacre Skein seen in play to load its
description) and true **duplication** / **reconnect-rehydration**.

### Auto-reconnect — TRIED AND REMOVED (2026-10-31)
An `auto_reconnect` option called `reconnect_lab`'s "controlled reconnect" after
each trial, intending to resolve the check hands-free and test reconnect
survival. **It doesn't work:** that "controlled reconnect" IS the loading-probe
**emergency hold**, so firing it repeatedly parked the live client in the hold.
**Removed** (code, config, test). Plain `auto` (fire trials, resolve on normal
room changes) works cleanly and produced `trace-96206`. Reconnect-survival /
duplication still needs a *different*, non-hold mechanism — see the packet-forging
phase above.

**Config reload gotcha (kept note):** SBPE reads `config.ini` at launch and on
**F5**, not live. A game launched while `auto` was briefly off keeps it off until
F5/relaunch.
