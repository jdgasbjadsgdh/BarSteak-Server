# EFF playtest fixes — 2026-10-21

The user reported invisible floors on returning to an earlier room, misplaced
invisible door triggers, players lingering in the room after leaving in
multiplayer, and stuck midboss minions.

## Terrain on revisits

`WorldDecor` retains tile draws in RenderingServer canvas items to avoid
rebuilding thousands of draw commands during camera zoom. Their lifetime was
incorrectly tied to `tree_exiting`. Caching a room reparents it, emitting that
signal while keeping its nodes alive. The rendering items were therefore freed
on leaving, and the same retained room returned without floor art.

`WorldDecor.TileRun` now owns the item until `NOTIFICATION_PREDELETE`. Reparenting
and freeze/thaw retain its commands. This does not rebuild the room or respawn
enemies. A rendered real-Forest fixture compares all terrain image bytes across
three leave/return cycles and verifies it starts with textured pixels.

## Door trigger geometry

The whole 100×100 logical-pixel Forest door body includes decorative rock outside
the opening. The former full-AABB overlap transferred a player on first touching
that decorative rectangle. Native exit samples instead repeatedly show the
player's leading edge against its far edge: a Duskwing center at x+93.5 for a
100-wide door and x+115.5 for a 122-wide boss gate.

`WorldRunState.boundary_rect` supplies a one-logical-pixel strip at x+w for
right-facing doors, x for left-facing doors. Height remains the authored door or
boss-gate height. The strip admits bodies clamped exactly to that edge and does
not shrink or move their art. It is a geometry fit to the native entry/exit
evidence, not a recovered server Lua trigger. Other maps and interactable
portals keep their existing rectangles. Arrival overlap still needs to be left
before the trigger can arm again. EFF route guidance uses the same boundary.

## Immediate multiplayer departure

Previously the room stopped receiving the departing player's unreliable
presence, but it had no departure event. `RemotePlayer.STALE_MS` kept its shell
visible for up to two seconds.

The central server now broadcasts a reliable room-change event when an admitted
player changes rooms or leaves a mission. Receivers immediately hide that player,
clear their old effects and targeting flags, and await fresh destination
presence. An authoritative per-peer room guard rejects old unreliable packets
arriving after the event, preventing a shell from briefly reappearing. A normal
same-room presence does not resend the event. The worker's room/seed/membership
validation remains in place.

An accepted door departure is announced before constructing the destination's
terrain/AI. The worker yields one frame to flush the event and stops targeting
that player immediately, then hands them to the retained/new room. Concurrent
arrivals recheck for a room another member has just created.

Reliable room changes initially advanced the network protocol to 12. The shared
workspace now uses **13**, which also sends host-generated room recipes. All
participating games/server builds must load the updated scripts; mixed protocol
versions are rejected by the existing handshake. Neither presence frequency nor
smoothing was increased.

## Midboss minions and boss projectiles

The stuck-frog case reproduces through the real EFF worker. The old encounter
controller zeroed an airborne frog's horizontal velocity if no player was within
520 client pixels (260 logical). After landing outside that range, it never
started another hop. Native midboss data contains moving frogs beyond that
distance, with samples reaching roughly 502 logical pixels.

The encounter's frog targeting now retains the nearest living room player
outside that old radius (**SIM acquisition**, not a measured infinite range).
It preserves the thrown leg, then uses measured later horizontal movement and
340,000 mp/s² gravity. A fitted terrain-aware jump chooses enough height for a
nearby step, bounded by a 200,000 mp/s launch cap; the ordinary jump fit is
135,000 mp/s, informed by native −118,000 first rising legs. A regression crosses
the 128-client-pixel cliff. These are live terrain/target decisions, not capture
replays. Frog launch and jump selection are not claimed as original Lua.

Midboss frog/seed emission uses the recorded phase-specific muzzles, mirrored
for the opposite facing. Its ground-seed flames now use the measured walking
flame family, land in walk pose and expire after one second. Mother's ground
fireballs use nominal 35,840 wire speed, integer-degree launch vectors and the
20,000 downward cap; five tail visuals remain attached. Seed fragments use
nominal 12,000 speed. Mother's variable native gravity and hidden phase/aim
predicates remain unresolved; see [the full enemy report](EFF_ENEMY_BEHAVIOUR.md).

## Reproduce the checks

From the repository root:

```sh
/Applications/Godot.app/Contents/MacOS/Godot --path game \
  --rendering-method gl_compatibility --resolution 640x360 \
  res://tools/room_transition_verify.tscn
python3 research/tools/r4port/room_transition_net_verify.py
python3 research/tools/r4port/room_transition_net_verify.py --websocket
python3 research/tools/eff_analysis/test_behaviour.py
python3 research/tools/eff_analysis/verify_emitters.py
python3 research/tools/r4port/full_run_completion_verify.py eff_run
```

The network driver uses two local headless game clients and their real dedicated
server/mission worker. It crosses a next door, checks that the observer stays in
the old room and receives departure before the stale timeout, then crosses back
and checks room retention and the player's return. Logs remain in
`builds/verification/room-transitions-*`. No public tunnel or retail game is used.

Latest validation: rendered terrain/door/presence checks **29/29**; encounter
behavior tests **17/17** (including all 16 midboss bank plans); real ENet travel
**22/22** (`room-transitions-enet-20261021-193202`); real WebSocket travel
**22/22** (`room-transitions-websocket-20261021-193244`). The observed departure
notification took 305 ms on ENet and 244 ms on WebSocket under local training
load, before the old two-second visibility timeout. The network drivers use
stand-in art to avoid headless texture assembly interrupting connection
heartbeats; the separate rendered test covers actual Forest textures.
