# Spawned chests per player, and a pickup press that does nothing else

2026-11-12. Original-client server only (`game/server/retail_game.gd`,
`retail_commands.gd`). GDScript only: no native change, no client change.

## 1. Every /spawn chest opens for each player alone

USER-REPORTED (relayed): "if U spawn a chest, and someone else opens it, the
items will also come out for you."

**Cause.** A chest with 2+ items already went to each player as a client
`CreateLoot` chest of their own (`_offer_chest`). A chest with 0 or 1 item
cannot be one: the client shows a one-item `CreateLoot` as a plain item
(DECOMPILED `ClientWorld::handleCreateLoot` 0x100016b60). So it stayed the
server's own chest object, and any player's press emitted `activated`. That
opened it for the room: `MissionChest.open` threw its contents as Godot drops,
and `spawn_loot` sent each drop to every client in the room. Only
`/spawn chest` makes these chests: the empty one, and one gear item, key, EC
piece, Super Stat or Implant Slot. Live chests held 2-30 items (MEASURED,
MISSION_DROPS.md).

**Now** (`_open_chest_for`). A press on the server's chest opens it for the
presser alone, once per account. The account is used, as the chest's UC is,
so a rejoin does not give a second copy.

- Each item goes to that player as a one-item `CreateLoot` in their own
  client world. The items are spread as `MissionChest._throw` spreads them.
- The player's own `interact.chest` sound goes to them only.
- A preset (perf) chest gives each player their own shell's kit.
- A boss chest's winner gets their keys and UC with it, as inside a client
  chest.
- The lid opens for the room the first time, as Godot Net's
  `MissionChest.activate_for` does. The chest stays pressable for everyone
  else until its 45 s run out.
- The chest's Godot contents are never thrown into the room.
- Log lines: `RETAIL_CHEST_OPENED <id> <room> <account> items= types=`, and
  `RETAIL_CHEST_ALREADY` for a repeat press.

For a server chest, a boss winner's keys no longer come out when someone else
opens it. The winner gets them when they open it themselves, as a client chest
already worked. Since `MissionChests.CONTENTS_ENABLED` (on 2026-11-12), boss
chests have 2+ items and are client chests anyway.
`research/tools/wire/key_reward_wire_check.py` still expects the keys-only
server chest from before that switch, so it is out of date.

## 2. A press that takes loot does nothing else

USER-REPORTED (relayed): "if u pick up an item on the ground while in front of
a portal or teleporter or anything, u will go into the portal and lose the
item, it shouldnt be like this."

**Live (DISASSEMBLED, Mac 1.14.6).** `PlayerCharacter::hitInteract` 0x100028800
acts on one interact target. Loot it touches is taken in the client's own
world, and nothing else is pressed. The live server never sees the press
itself. It sees only a touched server object's PlayerEvent
(`ForeignObject::onInteract` 0x10002fe80), and a pickup raises none.

**Ours.** The server judges the raw press (`hit` 128) by where the player
stood. So the press that took the item also went through the portal, opened
the chest or used the stand under it. A trip then lost the item:

1. The compatibility client reports its kit (MT128) on a received Delta, at
   most every 100 ms, and only when it changed (`retail_menu.cpp`).
2. That report reached the server while the client was loading the next room.
   The server drops reports there (`starbreak_server.cpp`: reports before
   PLAYING).
3. The arrival's `CreatePlayer` carried the kit without the item.

**Now** (`_hold_press`, `_settle_held_presses`). A press is held when it comes
near loot this client was sent in its current room (`_note_loot`):

- **What counts as loot.** Every `CreateLoot` and `spawn_loot` counts except
  autoapply items. Keys, EC, UC, Implant Slots and Super Stats are taken on
  touch and add no kit item.
- **How near.** Within 48 px of where the loot was made. Contents of a client
  or perf chest count within 160 px of the chest, because a chest throws them
  out to the sides (INFERRED).
- **How long the hold lasts.** Until the client's next kit report must be in.
  - DISASSEMBLED `WorldClient::input` 0x1000f5340: the client queues the press
    in its world (`ClientWorld::addPlayerInput`) and sends PlayerInput (MT14)
    at once. The pickup and its report therefore come after the press.
  - Any Delta sent 150 ms or more after the press arrived makes the client
    report its kit, unless a report with the pickup has already gone.
  - The client's state replies (MT13) travel on the same TCP stream. Once two
    of them have arrived for requests sent after that point, the report is in
    (`_count_held_replies`).
  - A client that stops answering is waited for 1.5 s at most.
- **Pickup.** If the reported kit gained an item, the press was the pickup.
  Nothing else happens (`RETAIL_PRESS_PICKUP`). The gain is counted from the
  kit before the press (`_remember_kit`), because a report and the press can
  be read in the same server poll.
- **No pickup.** The press is judged as before (`RETAIL_PRESS_RESUMED`): where
  the player stood at the key-down, against the targets as they were then. A
  trip it makes never starts with a pickup still on its way.
- **Cost.** Only presses near loot wait: 250 ms on loopback, about one round
  trip plus 150 ms remotely. Every other press is unchanged.

`BARSTEAK_PRESS_PICKUP_WAIT=0` restores the old rule.

**Limits.**

- A full bag. The client targets the loot but cannot take it, so the kit does
  not change. The press then goes ahead (live: nothing would happen).
- Opening a client chest (2+ items) while standing in a portal still sends the
  press on after the hold. Opening a chest changes no kit, so the server cannot
  see it. The Star Cathedral's chest spot was moved off its portal for this
  reason (`MissionChest.BOSS_SPOTS`).
- Autoapply items touched just before a trip that does not come from a press
  (a walk-in exit, /commands, death) can still go in a dropped report. That
  needs a native change: carry an MT128/MT129 that arrives while loading. It
  is not done here.

## 3. Drops, doors, bays and stations (2026-11-13)

USER-REPORTED (relayed): "picking up items over doors or over shel creators
makes u switch shells or go in the door and lose the item".

**Cause 1: the player's own drops were not loot to the server.**
- DISASSEMBLED (Mac 1.14.6): `PlayerCharacter::dropItem` (0x100026a50)
  releases the item and makes a Loot in the client's own world (`Loot::Loot`,
  `ClientWorld::createObj`). It sends no message.
- The server only saw the next kit report without the item, so no `_note_loot`
  spot was ever made.
- A press to take the item back over a door, bay, shell creator or Toaster
  station was therefore never held, and went to the target.

**Fix 1** (`_watch_drops`).
- Every 100 ms, and at each press, the server looks at each client's
  processed kit reports (StarBreakServer's per-client `character_reports`).
  It reads the kit only when that count moved.
- An item the kit has fewer of, in the same room and shell, is a drop at the
  player's feet. It becomes a loot spot (`RETAIL_DROP_SEEN`).
- A shell change or a trip only resets the comparison.
- Anything else that takes an item from the kit can at most make a later
  press at that spot wait.

**Cause 2: bay presses re-sent the avatar too early.**
- With the bays' client-side `switchcharslot` reaction, the server re-sends
  the player's avatar after any bay press that did not become a switch
  (`_settle_bay_presses`).
- It did so at the end of the press's frame, while the press was still held.
  That CreatePlayer carried the kit from before the pickup, so the client
  would lose the item it had just taken.
- MEASURED: pickup_targets_wire_check, a CreatePlayer right after the press.

**Fix 2.** A held press keeps its bay entry pending.
- A pickup forgets it: the client took the loot, not the bay, and kept its
  avatar.
- A press that goes ahead settles it afterwards.

**What is covered.** Every press target already sits behind the hold, because
`_resolve_press` runs only after it:
- doors and exits (Eschaton's Enter Home, Home's Return to Eschaton, mission
  exits, portals);
- bays, shell creators, the Toaster station, `/spawn toaster` dispensers;
- chests, shops, stands, NPCs.

Verified by `research/tools/wire/pickup_targets_wire_check.py`.

## Verification

- `research/tools/wire/loot_press_wire_check.py ROOT OUT`: the real server,
  two native-protocol clients, Ann and Bob. 38/38 checks pass
  (`builds/verification/loot-press-20261112.txt`).
  - A. Every `/spawn chest` form. For the empty, gear, key, EC, Super Stat
    and Implant Slot chests: Bob opens it and gets the item alone, then Ann
    gets her own, then Bob's repeat press gets nothing. The two-item and perf
    chests go to each player as their own client chest, with no shared object.
  - B. A pickup in the Elite Fire Forest portal's box: no trip
    (`RETAIL_PRESS_PICKUP` after 173 ms). Her next press goes through at once,
    and she arrives with the Bombard. Bob, with loot he does not take, is held
    250 ms and then goes through.
  - C. A pickup in a telepad's box (eub_run entry): nobody is moved. A press
    without loot uses the pad.
  - D. No script errors.
- `--old` (the old rule) reproduces the bug: the pickup press went through the
  portal, and she arrived without the Bombard
  (`builds/verification/loot-press-old-20261112.txt`).
- `chest_ec_wire_check.py` was updated for per-player opening: Ann's press
  gives Ann her EC and Bob nothing, then Bob's own press gives him his. Its
  "nothing was sent" step now ignores Eschaton's perf chest, which arrives at
  login. It passes.
- Press-path neighbours: `perf_chest_wire_check` and `shell_bay_wire_check`
  pass.
  - `hat_shop_wire_check` passes when run alone. In a run with four servers
    at once, the client's own UC report raced the stand press. No press was
    held in that run.
  - `own_chest_wire_check`: its Star Cathedral half passes. The script then
    stops itself: it reuses the name `lines` for a list, which replaces the
    server-log queue, so its log reader dies. That is a bug in the script,
    not in this change.
- Godot verifiers: `perf_chest_verify` passes (49/49). `chest_offer_verify`
  and `chest_ec_verify` fail on the `CHEST_FROM` log line in `_offer_chest`,
  because their fixtures have no `record.room`. That failure was there before
  this change. Their stubs now also answer `item_description`.
