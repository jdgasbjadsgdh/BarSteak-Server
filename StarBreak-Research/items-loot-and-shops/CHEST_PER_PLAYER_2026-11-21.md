# Chests are each player's own (2026-11-21)

USER-REPORTED (relayed): "Opening a chest starts the opening animation for
everyone, even if everyone else doesn't open it or is not near it. Furthermore,
the prompt to open the chest doesn't disappear after it is opened. Finally, the
green box around chests is the wrong size."

## Retail (MEASURED)

From the friend's captures: client frames, where `source` 2 is the client's own
world and 3 is a peer world the server relays. Only retail sessions were used:
numeric account ids, not `barsteak-dev-*`, which are ours.

- **Where chests come from.** A boss/mid chest is one multi-item `CreateLoot`
  to each player. The client makes it its own `chest` in its own world,
  32 x 16 (wmp 16384, hmp 8192), lifetime 120000. CreateLoot's (x, y) is its
  bottom centre.
- **What opening changes.** Opening turns that client's `chest` into
  `chestopen` (pose 4).
- **What other players see.** In 2-3 player rooms (FF 20261115-155015, UB
  20261115-151024, TL 20261116-224223, EVQ 20261118-221912, TL 20261118-225127),
  a peer's relayed world held avatars, shots and effects only. It never held
  `chest`, `chestopen` or `loot-*`; those appear only in each client's own world.

## Ours before

- **The relay copied private loot.** `StarBreakServer::peer_rows`
  (native/src/starbreak_server.cpp) relayed every object with a vid in a
  player's client world, chests and loot included. Everyone saw a player's
  chest open on top of their own; the relayed chest, still closed, kept
  prompting the others after they opened theirs.
- **The server's own chest opened for the room.** This is a 0-1-item
  `MissionChest`, which a one-item CreateLoot can't show as a chest; `/spawn
  chest X` makes them. Pressing it opened the lid for the whole room
  (`_show_open`), kept prompting its opener, and published a 24 x 21 box.

## Fix

- **C++, `peer_rows`:** skips `chest`, `chestopen` and `loot-*`. Built into
  the macOS debug library and installed in `game/bin` (sha256 6378e551...).
  Windows, web, release and Linux libraries are not rebuilt.
- **`retail_game.gd`:**
  - `CHEST_BOX` (32 x 16 about the chest's feet) is the server chest's
    published and press box. Godot's `MissionChest.SIZE` stays the Godot
    client's.
  - `_chest_opened_for` sends the opener alone `INTERACT 0` on the chest's press
    object and `VID chestopen` on its art. The room's copy stays closed and
    offered.
  - The press target gets a `not_for` list, so the server never picks that chest
    for a player who opened it.

## Check

`research/tools/wire/chest_per_player_wire_check.py ROOT OUT [--port P]`, run
with two clients in Eschaton.

After (main checkout): 15/15 PASS.

1. **Relay.** Ann's client world holds `chestopen`, `loot-ammo` and a shot.
   Bob is relayed Ann's avatar and shot only.
2. **The server's own chest** (`/spawn chest bombard`):
   - Its box is 32 x 16.
   - Ann opens it: she alone gets `INTERACT 0` and `chestopen`. Bob's copy is
     untouched and still offered.
   - Bob opens his own.
   - Ann's second press is not taken.
3. **A 2-item chest:** one CreateLoot to each client.

Before (the old library and scripts): 5 FAIL. Bob is relayed `chestopen` and
`loot-ammo`; the box is 24 x 21; Ann gets no `INTERACT 0`; Bob's copy opens too;
Ann's second press is taken.

The server boot check after each save: 0 SCRIPT ERROR / Parse Error, READY.

## Data caveat (for other sessions)

Many of the friend's Elite captures were recorded on our server, not retail:
`createplayer` accountid `barsteak-dev-<id>`. In the sessions read here that was
every EFC, EFF, EGY, EST and EUB session and EFB 20261117-234401. Our server also
puts the client's own world at the player's id, not 2. Filter by account before
calling anything MEASURED.
