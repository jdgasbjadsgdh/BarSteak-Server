# Balefire, Kunai, and Stonebow live-client capture

## Balefire implementation from the 2026-09-25 captures

The two original capture sets are archived at
`research/docs/references/balefire_capture_20260925/`. The first session covers
standing directions and spins in open space. The second records hits on the
training dummy, including 66 `DamageOverTime` objects and their damage ticks.

Godot now registers `balefire_skein` (command alias `balefire`) as a Duskwing
Main. Its captured base stats are 15–25 damage and 600 ms spin time. The
`bskein` character map and authored assassin states 29–33 drive its spin and
four ground attack poses. Every authored hit box is read from the `.bpb` rig,
including the distinct forward, upward, crouched forward, and downward boxes;
the existing Skein controller mirrors them when facing left.

Each successful melee hit can create a `balefire` residue at the contact point.
The original client's `FlailAction::handleHit` limits this to one new residue
per client update. The Godot attack pass applies the same one-per-tick limit.
The object attaches to the struck target at the original contact offset,
starts ticking on the next physics update, rolls an independent 4–10 damage
attack every 550 ms, and lasts 4,000 ms. Its original 24 × 24 client-pixel
size is 12 × 12 Godot pixels. It uses the captured create, idle, and end
animation states, and the melee hit uses `bskeinfx`.

The recorded roll has +5% Crit Chance and +2x Crit Damage, and its melee and
residue generators both include those bonuses. Balefire has no Leech option,
per the user's item description; the rest of the Skein modifier pool follows
the shared Skein family. The capture only proves the two rolled modifiers,
so the availability of Spin Time and Extra Hit remains an inference until
their own rolls are recorded.

`game/tools/skein_probe.tscn` verifies the item, all five rig states and their
hit-box counts, residue creation through a real swing, target attachment,
eight periodic ticks, and expiration. It also runs the existing Skein and
Motley regression checks.

## Kunai and Stonebow implementation from the 2026-09-25 captures

The original Kunai session is archived at
`research/docs/references/kunai_capture_20260925/`, and both Stonebow sessions
at `research/docs/references/stonebow_capture_20260925/`.

Kunai is now a Duskwing Secondary with the captured base projectile: 100–140
damage, 260 speed, 1,000 ms lifetime, 20 × 20 client-pixel hit box, four wall
bounces, and one simultaneous projectile. It uses `saesc2` art and the authored
Duskwing throw states 47–53, emitting from point 0 at 66 ms. The six directions
are horizontal forward and approximately 23° up or 22° down on either side,
as measured from projectile velocities in the capture. Each wall bounce reflects
velocity, retains its magnitude, clears prior target hits, and resets the
1,000 ms lifetime, matching `BounceBoomerang::internalUpdate`. The base
one-in-flight limit is also confirmed by `Boomerang::doUse` in the client
decompile. Kunai **penetrates enemies by default**: the user clarified this
after providing the capture. The supplied Kunai recording has no enemy hits
to measure this from. The user also clarified that a Kunai returning through
the player after a wall bounce disappears and refunds its ammo. Each Secondary
button press launches exactly one Kunai. One Simultaneous modifier permits two
separate throws to coexist; two such modifiers permit three. Each rank counts
as one modifier. `Boomerang::doUse` in the client decompile calls
`throwBoomerang` once per use and checks the active count against the
Simultaneous total. Godot gives Kunai its own 198 ms throw cooldown, matching
the captured action length, so another press can occur during the base
1,000 ms flight. The live recording has no Simultaneous roll or return catch,
so those effects follow the user's descriptions. For Godot's `/give` command,
`/give kunai simultaneous` requests one modifier and
`/give kunai simultaneous 2` requests two.

USER-STATED (2026-09-25, replacing the earlier "walls even while closed"): a
closed generator is neither a wall nor a projectile wall -- the player walks
through it and every shot, Kunai and grenade passes. An armed generator (0.925 s
after opening until 0.925 s after closing, measured) is both: Kunai bounces from
it with an impact effect; other bullets show their usual impact or explosion
there, including boss projectiles and thrown grenades. Armed generators take
projectile damage once on contact. A Kunai fired while
touching a wall in its firing direction bounces immediately and passes through
the player without a catch or ammo refund. Catching is enabled only after the
outbound Kunai has cleared the player's hitbox.

The user's listed Kunai modifiers are implemented as separate options: Speed
260→340, Lifetime 1,000→2,000 ms, +1 Bounce up to three times, +1 Simultaneous
up to twice, +5% Crit Chance, and +2 Max Ammo. The supplied live item has only
the Crit Chance roll; the other modifier amounts and rank limits come from the
user's description and have not yet been captured as rolled items.

Stonebow is now a Main usable by Wildfire and Duskwing. Its captured base shot
has 160–240 damage, 450 speed, 256 ms lifetime, one 10 × 10 client-pixel bullet,
and a 750 ms cooldown. Warp input waits for the captured 528 ms Duskwing firing
animation to finish, even if the attack button is released; the cooldown remains
separate. The `stonebow` projectile and `loot-stonebow` icon are
wired to the shipped art. Duskwing uses captured gun states 40–46; Wildfire
uses the named `stonebow` firing states. Its emit sound is
`pc.wildfire.stonebow` on either shell, as in the live descriptor. A captured
+100 Range / +1 Bounce roll extends the projectile life to approximately
313 ms and lets it reflect once; a bounce resets that life. The remaining
Penetrating, second Bounce, and Armor Piercing modifiers follow the user's
description and the existing projectile damage rules. The supplied sessions
did not include those three rolls.

`game/tools/kunai_stonebow_probe.tscn` checks the registered items, modifier
outcomes, authored pose and projectile clips, repeated controller firing,
Simultaneous in-flight limits, returning Kunai catches and ammo refunds,
close-wall pass-through, shots passing closed generators and impacting armed
ones (Kunai, bullets, grenades and boss shots), both wall bounces, and
penetrating Kunai and Stonebow shots through two targets.

These are **three separate, read-only SBPE 1.7 plugins**. They record the
original client's item data and behavior for the Godot 4.7 recreation. Copy
the three generated files into `sbpe-windows-1.7.0/plugins/`:

- `research/tools/sbpe/balefire_capture.py` — item type **116**, Balefire Skein.
- `research/tools/sbpe/kunai_capture.py` — item type **219**, Kunai.
- `research/tools/sbpe/stonebow_capture.py` — item type **144**, Stonebow.

SBPE loads them automatically. A `BALEFIRE ready`, `KUNAI ready`, or
`STONEBOW ready` indicator appears in the bottom-right. It turns red during
an attack and says `saved` after a file closes. The files go into three separate
folders beside SBPE: `balefire_captures/`, `kunai_captures/`, and
`stonebow_captures/`. Each recording closes 20 seconds after the last attack,
when leaving the world, or when SBPE unloads the plugin. Keep the game open
until the indicator says `saved` if possible.

Each folder contains:

- `*.jsonl.gz`: the full lossless event and per-frame log. **Send this file.**
- `*.summary.txt`: short readable attack, item, projectile, bounce, and damage
  timeline. **Send this too.**
- `*.digest.json`: grouped item rolls, attacks, projectile paths, hit box poses,
  and target HP changes. **Send this too.**

The plugins read the equipped item's complete `ItemDescription`, all live
boosts and flags, all object descriptions, character ammo and max ammo, the
attack's damage generator and action state, the full authored rig hit/hurt
boxes and emit points, the player's active boxes every frame, new nearby
objects and their animation/lifetime/position/velocity, each projectile's
per-target hit map, server-side target HP changes, and projectile bounce
counter changes. Balefire additionally records the `DamageOverTime` residue's
target, size, life, and damage generator. Coordinates are the client's integer
mPixels; **512 mPixels = one Godot logical pixel**. Time is the client's own
subworld clock in milliseconds.

## Capture plan

Record stock and rolled forms separately. Put the item name and modifier set
in a note or filename beside each file. The item data is also inside the log,
so a missing note does not erase the roll.

### Balefire Skein

1. Equip stock Balefire. On flat ground, attack forward facing right and left;
   aim upward while facing each way; aim downward while facing each way. Give
   each attack room to finish. Repeat each against the training dummy, including
   a hit at the edge of reach. This captures all standing directions and exact
   damage boxes.
2. Jump and spin facing right and left, once in open air and once across the
   dummy. Let the residue expire before the next hit so its lifetime and every
   damage tick can be read clearly.
3. If a roll changes Crit Chance, Crit Damage, Extra Hit, or Spin Time, repeat
   the attacks that exercise it. Balefire should have **no Leech modifier**;
   capture a rolled Balefire tooltip if you see otherwise. Its residue is
   created on a hit and is tracked as its own object.

### Kunai

1. Equip stock Kunai (Secondary). Fire forward, upward, and downward while
   facing right, then the same three directions while facing left. Do this
   first in open space, then toward a wall/floor/ceiling. Let each shot expire
   naturally. This establishes the six aim cases, constant travel speed,
   bounce response, and 1,000 ms base life. Repeat with the Lifetime modifier
   to measure its 2,000 ms life.
2. Repeat with each available **+1 Bounce** rank (one, two, and three extra
   bounces). A corridor with two walls is useful. Let a bounced Kunai return
   through the player to capture its disappearance and ammo refund. Capture
   **+1 Simultaneous** with one and two ranks: press Secondary twice or three
   times while earlier Kunai are still flying, then try one more press. Record
   one launch per press, ammo spent, and the live-projectile limit.
3. Capture a **+5% Crit Chance** roll by hitting the dummy repeatedly, and a
   **+2 Max Ammo** roll with the ammo display visible. The log records actual
   item rolls, damage generator crit chance, ammo, and max ammo every frame.

### Stonebow

1. Equip stock Stonebow on Duskwing and fire facing right and left in open
   space. Repeat on Wildfire if available. It should emit one bullet straight
   ahead. Also try up and down input to establish whether those inputs affect
   its fire direction.
2. Capture each modifier: **+100 Range** in open space; **Penetrating** through
   two targets; **+1 Bounce** and **+2 Bounce** against walls; **Armor Piercing**
   against an armored target. The log records each bullet's movement, impact
   and bounce state, item flag/boost, hit target IDs, and target HP changes.

For isolated damage readings, pause between hits. For penetration, use two
targets along the same bullet path. If a target's server-side HP never changes
in a setup, try a target that can take damage; the plugin still records the
bullet and its active hitbox.

## Notes for interpretation

The community `items.json` calls Kunai a Main and gives Stonebow the same loot
visual as Durable Hyrst. Those fields have known errors. These plugins select
items by the client's numeric type and log the **live descriptor slot and
visual IDs**, so the original client decides both facts. The item's actual
modifier counts and values are saved; the requested values above are test
targets, not hard-coded into the capture.

The generated files are built from `research/tools/sbpe/weapon_capture/core.py`
with `python3 research/tools/sbpe/weapon_capture/build.py`. The three generated
files have no sibling-module dependency in SBPE. Their fake-client check is
`/tmp/starbreak_blast_venv/bin/python research/tools/sbpe/harness/weapon_capture_test.py`.
