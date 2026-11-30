# Fabricator native implementation investigation

Integrated into the playable Godot implementation on 2026-10-14. The controller
is `game/scripts/fabricator_kit.gd`; construct behavior is in
`game/scripts/fabricator_construct.gd`. The native evidence below now drives
these actions, rather than the first pass's inferred behavior.

## Evidence inspected

- Local native-client decompilation: `Desktop/New folder (2)/mvmmoclient.exe.c`.
  The simulator repository supplies item descriptions; this separate file has
  the client ability logic missing from that repository.
- Actual `base` BPBs, decoded through the game's existing BPB reader.
- Pinned simulator item descriptions and affix pools in
  `game/data/fabricator_reference.json` and `game/data/fabricator_body_reference.json`.

Run `res://tools/fabricator_bpb_probe.tscn` with Godot's `--path game` and
`--no-persistence` to dump animation states, emit points and hitboxes to
`game/artifacts/fabricator-bpb.json`. It finds 74 relevant animation clips.

## Native rules implemented

- `HoverGun::handleEquip` (159654): creates two hovering guns, using object 0's
  vid plus `1` and `2`. Both follow the player's position and facing.
- `Hoverer::shoot` (440816): each gun has its own item-description cooldown;
  seeds emit at BPB point 0. Dancer's emit is at 66 ms. Quickstep emits at 0 ms.
- `HoverGun::endUse` (159417): releasing fire destroys the current seed,
  triggering its field early. `update` repeats Quickstep after 79 ms;
  ordinary Dancers do not use that held-fire repeat branch.
- `Hoverer::shoot` (441021..441025): subclass 1 (Quickstep) gives its seed
  `removetype_=7` and `damage_=0`. The missing enemy-contact removal is now
  implemented: sweep the full seed box against solid terrain and enemy
  hurtboxes, stop at the earliest contact, and bloom the normal damage field.
  Starting overlaps also stop it. Travel is capped at the seed's remaining
  lifetime before testing contact, so a long frame cannot skip the collision.
  Ordinary Dancer seeds retain their separate collision behavior.
- `Hoverer::shoot` (441059): Range adds `(rangeBoost << 8) / seedSpeed` to
  flight milliseconds. A +100 roll with speed 256 adds 100 ms, not 100% range.
- `Seed::onDestroy` (435894): behavior 1 is elliptical, with horizontal radius
  `radius`, vertical radius `radius / 3`, and sector-midpoint starting angles.
  Behavior 2 scatters into angular sectors, with initial speeds 5000 through
  the object's speed, and per-axis deceleration toward zero over 200 ms.
- `SeedX::internalUpdate` (437206): Seeking belongs to the resulting fields;
  it acquires every 250 ms in a 600 by 600 native-pixel square and adjusts
  per-axis velocity with acceleration 10 and a +/-12000 native velocity cap.
- `Seed::onDestroy` (436316) sets SeedX `rotate_=true`.
  `WorldView::drawAnimatedImage` (257843..257857) positions rotated art at the
  object's centre, and draws its frame with `BLENDMODE_BLEND` (257938..257950).
  Field sprites now use that centre pivot; Volta uses normal alpha blending.
  Its `trinity2seedx` live BPB state is flags 1, four frames over 264 ms.
- `DroneMaker::makeDrone` (154621): summon is an AttackAction using the shell's
  animation. Fabricator BPB summon states 18..24 last 1056 ms and emit at
  792 ms. Quick Summon 40 makes the action take 60% of its normal duration;
  it does not speed up the drone's firing cycle.
- `AggressorDrone::internalUpdate` (420809): drones fly in their launch
  direction, bounce from blocked axes, and aim shots at nearby targets.
  They do not steer their bodies toward their shooting target.
- `DroneMaker::makeDrone` (154936..155011): the mortar branch creates a
  `MortarDrone` with `hasGravity_=true` and block type 1. Scorpion now uses
  the existing native object fall acceleration/cap, lands without bouncing,
  and retains its summon facing. Its mortar balls already had gravity;
  the body had incorrectly reused the flying-drone movement branch.
- `PetCreator::addPet` (162016..162066) makes a body's Blockers with period
  2000 ms and evenly spaced indices, enabling damage only when the source
  object has a positive minimum damage. `Blocker::Blocker` (149430..149610)
  sets `isshield_`, centres the art, uses equal orbit radii
  `(creator width + creator height) / 2 + 10` in native pixels, and sets a
  2000 ms redamage interval. `internalUpdate` (149400) arms damage only
  after 1000 ms. These rules drive Enraged and Enlarged Blockers; Woven's
  five tiers use their raw armor/movement boosts and reference affix pools.
- `AggressorDrone::onDestroy` (421166): lifetime expiry creates a deactivated,
  falling drone. `DeactivatedDrone::onTrigger` (429426) returns ammo on pickup;
  being destroyed does not immediately refund ammo. Active drones can also
  be recalled through their interaction handler.
- `PlatformCreator::update` (162291): available uses refill only while attached
  to terrain type 1. Standing on a created terrain-type-2 platform does not
  refill them. `doUse` checks available uses AND simultaneous live platforms;
  it does not replace the oldest platform to bypass the limit.
- Fabricator BPB states 15/16/17 implement up/side/down Macron placement:
  GeneralAnim 76/69/77, 330 ms total, point 0 at 132 ms. The native
  `PlatformCreator::doTeleport` places the player on the resulting platform
  only when the destination is clear.
- Blink creates a `ProtoCreatedPlatform`, which travels for its source
  lifetime before creating the real platform; it is not an immediate dash.
- `CreatedPlatform::onDestroy` (424661): normal detonation creates three
  explosions 50 ms apart, distributed 120 degrees apart at 3/4 box width.
  Shrapnel creates actual bullets at 50% damage, not extra full-damage blasts.
  Incendiary replaces the explosions with three 2000 ms fires at 33% damage,
  random native speed 0..26000, using `burnerb` art. This can replace the
  current inferred attached burn implementation.

## Remaining source differences

User correction (2026-10-14): Volta restores the earlier 25-logical-pixel circle,
with evenly spaced fields immediately at birth and a one-second revolution.
The inspected native ellipse/ramp adaptation looked too bunched and flat in
this port. Trinity keeps that adaptation. This is a deliberate Volta override,
verified independently of the native ellipse assertions. Two Shots rolls add
two fields to the base four; each roll consumes one modifier slot.

The body's guide names stat 46 as the Blockers count roll, while the inspected
native `PetCreator` adds stat 36 (`numSubsBoost_`) to its base count. The port
exposes the body guide's roll as `blockers`, adding one orbiting shield per
modifier slot. This explicitly maps the guide's intended body-item behavior
despite the native stat-number discrepancy.

The simulator's Antiphon pool contains stat 46 (secondary subobjects). This
native client's DroneMaker reads stat 36 (`numSubsBoost_`) for orbiting Blockers,
while Item::applyBoost stores stat 46 separately in `secSubsBoost_`. There is no
consumer of that field in DroneMaker. The raw affix is retained and serialized;
its intended behavior needs reconciliation with a matching client version.
The old invented extra-bullet spread has been removed.

Collision response, native integer rounding, animation transitions between
stances, and ellipse interpolation still use Godot adapters; there has not been
a frame-by-frame capture comparison of every weapon. Inactive drones currently
use a 60-second pickup lifetime (the native non-arena branch).

`research/drafts/fabricator_kit.gd.txt` has been superseded by the runnable,
verified controller and removed to avoid reusing its obsolete APIs.

NativeObject::process movement (167620..167675) distributes air acceleration
by the sum of the absolute axis differences. Drones now accelerate toward their
launch velocity with raw acceleration 20; Skiff accelerates from rest with 6;
Blink starts at raw speed 400 and decelerates with 150. A moving-Skiff rider test
verifies actual Godot carry behavior. Seeking uses the same axis distribution.
