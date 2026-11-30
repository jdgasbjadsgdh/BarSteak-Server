# Fabricator playable port

Fabricator occupies the third Home shell bay for new games. Press A at its bay
to exchange shells. Existing saves receive its starter equipment and the first
empty bay; occupied bays are preserved. D fires Dancer, S summons Antiphon,
and Shift + a direction deploys Macron. The normal inventory, modifier, save,
shell exchange and multiplayer systems are used.

The catalogue includes all 25 Fabricator weapons and seven body items and their affix pools from
[yosukira/starbreak-singleplayer](https://github.com/yosukira/starbreak-singleplayer)
at commit `13ee4aa59ec43a409557e047a30f8fda306ac6cf`, plus plain Dancer and
Macron starter definitions derived from their families. The original MIT notice
and raw item data are in `game/data/fabricator_reference*` and
`game/data/fabricator_body_reference.json`.

The pinned reference supplies the item records and affix pools. The native
client decompilation and shipped BPBs now drive the following behavior:

- Dancer equips two hovering guns with independent cooldowns. Seeds emit on
  their BPB point (66 ms for Dancer, 0 for Quickstep). Release blooms an ordinary
  seed immediately; Quickstep repeats while held. Range adds flight time using
  the native formula.
- Cycle Time (the client's tooltip name) is how often a field hits each
  target: its field object's `cooldown_` (150 ms; 350 for Gavotte and Telson)
  plus the item's Cycle Time rolls (stat 57, -50 each; rolls stack and each
  uses a modifier slot, as r4's Direfall Dancer -50/-50). The tooltip shows
  `Cycle Time: N`; `/give volta cycle` (or the old `cooldown`) adds a roll.
  The guns' own 1000 ms cooldown is separate. The real client recorded
  through r4 showed `redamage_time 50` on a Volta with a -100 roll.
- Quickstep seeds stop on the first enemy or solid wall and bloom at contact;
  the seed itself deals no extra direct damage. A full-box sweep catches thin
  hitboxes, grazing hits, initial overlaps and long frames. Its normal field
  damage/lifetime and held-fire cadence remain in use; ordinary Dancer seeds
  keep their separate enemy-passing behavior.
- Trinity creates elliptical fields; Gavotte/Telson scatter and decelerate.
  Volta retains the earlier full circular spacing requested by the user.
  Seeking acts on the fields, rather than steering the seed.
- Antiphon emits at 792 ms of its 1056 ms summon, consuming ammo at emission.
  Quick Shot 40 shortens those times to 60%. Drone bodies accelerate in their
  launch direction, bounce from terrain, and shoot at targets in range.
  As in the client (Aggressor/MortarDrone), a drone's shot timer starts full
  and restarts every cycle whether or not anything is in range; an Antiphon
  shoots only if a target is within 100 px at that moment.
  Scorpion falls under native object gravity (656.128 logical pixels/s²,
  capped at 312.5 pixels/s), settles on solid and one-way terrain, and fires
  gravity-affected mortar rounds using its own BPB emit point and summon
  facing. Its Cycle Time (1250 ms) and Cycle Time roll (-200) set its shot
  cycle; Antiphons take no Cycle Time roll. Recorded through r4: first mortar
  1024 ms after the drone appears, then one every ~1005 ms with a -250 roll.
- Active drones can be recalled with A. Lifetime expiry leaves a falling drone
  that returns ammo on pickup. Damage destruction never refunds ammo; damage
  has a 150 ms recovery window.
- Macron uses the up/side/down BPB actions (132 ms emit, 330 ms total). It
  relocates the owner onto the platform only if the destination is clear.
  Air uses recharge on world terrain, including authored one-way ledges,
  and never on created platforms. The live cap refuses additional platforms.
- Every created platform shows its duration bars: `timer3` for 3000 ms,
  `timer4` for 4000 ms (Lifetime +1000), centred 2 px under it, moving with
  it (Skiff) and gone with it (PlatformCreator / CreatedPlatform).
- Skiff accelerates and carries its rider. Blink travels as a precursor for
  750 ms before materializing its platform and relocating the owner.
- Macron expiry makes three explosions, 50 ms apart, 120 degrees apart from a
  random 0-119 degree start (MultiExplosion offsetAngle_). Shrapnel makes actual
  400 ms bullets at 50% damage. Incendiary replaces the explosions with three
  native `burnerb` fires (5 by 5 logical pixels, 2000 ms, 33% damage).
- Blink's damage is read from its explosion record, rather than its precursor.

All 27 catalogue entries and their source affix pools remain available.
Antiphon's secondary-subobject roll is stored but has an unresolved source
version discrepancy: its guide uses stat 46, while the inspected native
DroneMaker consumes stat 36 for orbiting Blockers. The port does not invent an
extra-bullet spread for that roll. See [native findings](FABRICATOR_NATIVE_FINDINGS.md)
for source locations and the remaining animation/physics fidelity limits.

The player node is visible in the main scene, fixing invisibility across every
shell. Duskwing refreshes floor contact after Warp so leaving a platform cannot
refill the spent Warp from a stale grounded flag. Legitimate Air Warp modifiers
and landing recharge still work.

## Head, Santa hat and Boosters

Every Fabricator body action uses the rig's standard `empty` character map,
which hides the seven editor head markers. Its native `xmas` map layers over
that appearance for `/give santa`, including the Home storage preview. Hat
choices remain per shell and are carried in the normal multiplayer sprite
records; gameplay collision is unaffected.

Boosters and Overloaded Boosters work in Fabricator's Mobility slot. A normal
ground Jump takes off; press and hold Jump again while airborne to boost. The
native `booster` animation is Fabricator state 4. Overloaded uses the existing
750 ms, acceleration -600, max speed -150 definition and the same native
BoosterAction update as Ironclad. There is one air mobility use, restored on
landing. Releasing Jump, attacking, knockback or unequipping ends the boost;
full knockback resistance and opening inventory preserve it.

## Body gear

All seven Fabricator-only Body items use their shipped loot icons and work
through normal inventory equip/unequip, `/give`, save/load and shell exchange.

| Body item | Armor | Movement speed |
| --- | ---: | ---: |
| Woven | +3 | +3 |
| Durable Woven | +6 | +4 |
| Augmented Woven | +9 | +5 |
| Reinforced Woven | +12 | +6 |
| Resilient Woven | +15 | +7 |

Every Woven tier can roll Movement Speed +5, Base Crit Chance +2%, and Base
Crit Damage +0.25x, from the pinned reference's exact affix pool.

Plain **Blockers** (USER-REQUESTED 2026-11-11, relayed: "is there enough info
to add blockers?") is the live catalogue's type 191 (MEASURED,
`sc_reference.zip` `item_descriptions.jsonl`): tier 2, body, Fabricator only,
`loot-blockers`, two `blocker` orbiters 20 x 20 (10 by 10 logical pixels) and no
damage fields. So it is two Enraged-sized shields with no contact damage, and
otherwise behaves like Enlarged Blockers. The pinned reference lacks it, so its
row lives in `game/data/fabricator_body_live.json`
(`ItemDatabase.fabricator_body_rows` merges it). The reference's affix guide has
no entry for 191, so its modifier pool is INFERRED from the other two: Blockers
(stat 46), step 1, up to four rolls. `/give blockers [n blockers]`; natively type
191, Blockers rolls as stat 46. Like the other Blockers it isn't in any drop,
chest or perf kit. On the original-client server every client-side Blocker,
of all three items, is a shield the server's shield pass sees: DISASSEMBLED
`Blocker::Blocker` 0x100031020 sets ownertype 1 and isshield, as the Shielded
platform does, so `StarBreakServer.get_player_shields` returns it
(`retail_player.gd construct_shields`). Checks: `game/tools/blockers_verify.tscn`
24/24; `research/tools/wire/blockers_wire_check.py` 8/8 (port `WIRE_PORT`,
default 53339).

Enraged Blockers equips two 10 by 10 logical-pixel orbiting shields and arms
20–40 contact damage after one second, with a two-second per-target hit interval.
Enlarged Blockers equips two larger, 15 by 15 shields and has no contact damage.
Both orbit around the shell with a two-second revolution and remove the same
flagged enemy shots as existing shields. Unequipping, shell exchange, death and
room travel clear the old shields. Their art and shield rectangles travel in
the existing multiplayer presence/effect records; a client's shields block
shots simulated by the host.

The body Blockers roll adds one shield, and rolls once, as in the live game
(2026-11-15, `DUPLICATE_MODIFIERS.md`): `/give enlarged blockers blockers
blockers` gives three shields and says the repeat was ignored; `/give resilient
woven speed speed crit chance crit damage` gives all four Woven rolls (Movement
Speed twice).

Large player updates are compressed before sending so a full set of Blockers,
hover guns and constructs does not trigger ENet's oversized-unreliable-packet
warning. This uses network version 5; both players must run the updated project.

## Volta fields and Shots

Volta's four fields begin evenly spaced on the full 25-logical-pixel circle,
with one revolution per second. This restores the earlier pattern after the
native ellipse/ramp adaptation made its large fields overlap and look flat.
The circle is a user-requested correction; Trinity keeps its separate ellipse.

The rotating fields use the shipped `trinity2seedx` live state (flags 1,
four frames over 264 ms), at its authored proportions. SeedX art is positioned
at the object's centre rather than below it, matching native `rotate_=true`
placement. Volta uses normal alpha blending, matching the native world draw
path, instead of additive blending that washes out overlapping fields.

Each Shots modifier adds one field and consumes one of the four modifier slots.
`/give volta shots shots` creates six fields; `/give volta 2 shots` is equivalent.
The old `subobjects` alias still works. Both modifiers survive saving and the
tooltip reports `Shots: 6`.

## Validation

Run scenes in `game/tools` with Godot 4.7 and `--no-persistence`.

- `fabricator_catalogue_verify`: 527 damage, gun-art, emit-point and modifier checks across 27 weapons.
- `fabricator_equipment_verify`: 61 gameplay/appearance checks (62 with rendered comparison).
- `fabricator_game_verify`: 147 checks in the whole game (main.tscn): every
  weapon, body item and Boosters made with `/give`, put on from the ground and
  used with the player's keys on Eschaton's dummy; every construct's art, the
  platforms' duration bars, Blockers, Woven stats, boosts, chat Cycle Time.
- `fabricator_body_verify`: 135 catalogue, modifier, inventory, save, shield,
  damage, compression, Scorpion gravity and shot-cycle checks (136 with
  rendered body art).
- `chat_commands_verify`: 131 chat, admin and Santa checks.
- `fabricator_native_verify`: 105 native timing, modifier, Cycle Time,
  duration-bar, air-use and construct checks.
- `quickstep_verify`: 22 enemy-contact, terrain ordering, thin/grazing hitbox,
  lifetime, modifier, harmless-copy and actual held-fire checks.
- `volta_verify`: 69 count, command, save, orbit, BPB and actual firing checks
  (70 with the rendered four/six-field comparison in `artifacts/volta_fields.png`).
- `fabricator_verify`: 39 gameplay, damage, deployment and save migration checks.
- `platform_warp_verify`: 10 platform/air allowance and landing checks.
- `warp_probe`: 172 checks.
- `ironclad_verify`: 260 checks, including the updated Home bay expectations.
- `items_verify`: 344 checks.
- `proxy_verify`: 161 checks, preserving the default Proxy fire behavior.
- `connection_diagnostics_verify`: 19 checks, including no automatic map/build chat.
- `shell_visibility_verify`: four rendered shell checks; screenshots in local artifacts.
- `fabricator_net_verify`: two actual localhost instances, 22 host and six client
  checks, including guns, Santa, Booster/Macron art, rolled Blockers and actual
  host-side blocking of a client's shields. Use `--max-fps 60` on both instances;
  the fixture preloads Hive art before the timed action sequence.

All 32 Fabricator items' records were compared field by field with the real
client's item catalogue (r4's `data/catalogue/item_descriptions.jsonl`):
identical. Plain Boosters (277) is absent from it and stays a placeholder.

The existing damage suite has two unrelated stale DPS assertions: it expects
encounter averages while the current counter uses a rolling one-second window.
That counter and its tests were not changed by this port.
