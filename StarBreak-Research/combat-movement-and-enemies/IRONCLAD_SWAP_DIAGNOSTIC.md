# Ironclad swap diagnostic — 2026-11-15

User direction: the armor/Frenzied and Stompers/Boosters plugin should work in
both official StarBreak and BarSteak, equipping the temporary items for as
little time as possible while retaining the complete swing/boost. On official
StarBreak, test the first inventory item because the user lacks the rare gear.
Final clarification: a successful real-game test is sufficient; stop further
BarSteak testing. This native plugin is explicitly authorized in both games;
the restrictions on unrelated Python simulator helpers remain in force.

## Installed result

Source/installer: `research/tools/sbpe_mac_swap_probe/`. Active installation:
`~/Downloads/SBPE-Mac-Windows-Parity/`, loaded in the user's existing native
client. F2 or `TEST FIRST INVENTORY ITEM.command` runs one trial on the first
occupied bag slot. `SWAP TEST STATUS.command` reads the result. No login-time
test and no continuous loop. The command launcher checks its request nonce so
it cannot present an old run as the response to a new request.

The trial checks native inventory vtable entries, connected local-player
identity, capacity, ownership, item name/slot, the production bag search and
stat-safety readers, native canDoAction/terrain calls, the production swap-in,
normal ModifyInv moves, and bonus/slot restoration after two seconds. Unsafe
capacity modifiers block the trial on either side. Native original rules and
input-budget costs are preserved. A missing hook fails closed.

## Measured in real StarBreak

`research/artifacts/swap-probe/retail-ordered-sledge-20261115.txt`:

- First occupied bag slot 1: **Sledge**, native destination `0x100`.
- Own character: Ironclad. Hammer, plain Item and terrain hooks available.
- Native MOVE charged 75 input units; both moves totaled 150.
- Temporary Sledge restored **after the normal native action message**, with
  **4,577 microseconds** equipped and no frame fallback.
- Both original slots and damage/crit bonus values remained restored after
  two seconds. The earlier direct same-frame round trip also passed.
- A separate ordinary hammer press reached the installed local Hammer hook.

These observations establish working native swapping/restoration and the
sender callback in the official client. They do not establish authoritative
server acceptance of enhanced damage or altered flight. No Frenzied swing or
Stompers/Boosters exchange was performed on the official character.

## Timing correction

DISASSEMBLED from the pinned owned Mac client:

- `WorldClient::updateInput` `0x1000f5340` calls local `addPlayerInput` before
  sending MT14; `doTimePasses` `0x1000f53f0` similarly simulates before MT15.
- `handleModifyInv` `0x1000f56c0` applies the normal local move before sending
  MT18. Restoring inside the original doUse wrapper therefore emitted
  MOVE/MOVE/INPUT-or-TIME, allowing the equipment to be restored before the
  server received the action.
- The installed production correction queues restoration until **after** the
  original native MT14/MT15 sender returns: MOVE/INPUT-or-TIME/MOVE. It does
  not invent or modify an action message. It supports a swing and boost in
  the same input, reserves every outstanding restoration cost, checks item
  identity, and measures equipped time.
- The existing connection plugin already hooks the protobuf sender. The new
  code chains its continuation, preserving its telemetry. Without that hook,
  an exact-signature Intel trampoline is installed instead.
- All four `Item::getDamageGenerator` sites for the hammer's emitted objects
  and attack generator are inside `Hammer::doUse` `0x100040850`.
  `Booster::doUse` `0x100036b40` copies duration/acceleration/speed into its
  action; `BoosterAction::update` `0x100036d30` consumes those stored values.
  These are client-side timing findings, not live proof of every hit/flight.

## Limited BarSteak observation before stopping

The user's BarSteak bag slot 1 held Frenzied Berserker. A normal hammer press
read damage bonus **170 versus 80**, crit chance **1275 versus 975**, and crit
damage **540 versus 440**, then restored the original armor after the native
action in **1,834 microseconds**. This was a local swing snapshot in Eschaton,
not a measured enemy hit. Equipped mobility was Overloaded Boosters; the
Stompers exchange was not tested live.

The idle first-item probe restored correctly but twice used the next-render
fallback before the next simulation message at the higher BarSteak render
rate. Those reports explicitly say **action order inconclusive**. That idle
probe result must not be presented as a failed production swing: the actual
swing restored at its native message boundary. Keep this diagnostic limitation
visible if extending the optional ordered idle trial.

## Offline validation

`research/artifacts/swap-probe/native-validation-20261115.txt` records the
probe, production Ironclad, inventory and Controls fixtures passing ASan/UBSan
on arm64 and Intel/Rosetta, including MOVE/INPUT/MOVE, MOVE/TIME/MOVE,
simultaneous swing/boost, rejected moves, empty destinations, capacity gates,
recovery, stale identity and bonus mismatch. The Intel dylib passed the
existing verifier against the exact owned executable's SHA/UUID, 127 symbol
addresses, macOS 10.14 minimum and system dependencies.

Installed source/config/library backups are in
`~/Downloads/SBPE-Mac-Windows-Parity/backups/before-swap-probe-*`. The Steam
executable was not modified. No server process or second client was launched.
