# Chat and Wildfire admin commands

## Chat

- The authored input strip is always visible at the exact bottom-left viewport
  corner. `Enter` activates it and starts the original-style blinking caret.
- `Enter` submits; `Escape` cancels.
- Player names and their colon use opaque `0xff00ff00` green; the message body
  is white, matching the supplied in-game capture.
- Each message row and the persistent input strip use the authored `ui.chatbg`
  alias from `assets/texture/ui.m.bpb`. The input restores the reference's
  one-pixel pale perimeter, dark translucent field, and rounded lower corners.
  Input text, its outline, and its caret are drawn with the supplied
  `TenbyFive.ttf`; the native Godot `LineEdit` skin is fully transparent and no
  chat panel texture is generated.
- Every message owns its own 30-second expiration time.
- Movement, attacks, inventory shortcuts, and Character-screen shortcuts are
  locked while the input has focus.

## Commands

```text
/help
/clear
/items [main|second|special|mobility|body|implant]
/wildfire items | /duskwing items | /ironclad items [slot]
/item <item name or alias>
/give [wildfire] <item name or alias> [modifiers]
/give implant slot
/give santa
/set name [NAME]
/heal [amount]
/set turrets <left> <top> <bottom> [right]
/set seeking <n>
/set shotgun <n>
/rapid [on|off]
/quick [on|off]
/nohit [on|off]
/savecode
/loadcode <code>
/reset
```

`/savecode` copies the whole character as a code and `/loadcode <code>` loads
one, on any device or browser (USER-STATED 2026-10-16); `/reset` starts over
with the new-player kit. See `SAVES.md`.

**Elite Graveyard practice.** `/set turrets L T B [R]` (2 3 3 up to 9 12 12 9),
`/set seeking N` and `/set shotgun N` change the Dropship's turrets while an
opening mech is still alive. The optional fourth number adds a right-hand
column (not in the game; USER-STATED 2026-09-28) next to the rightmost
platform, just in front of the thrusters, firing right; without it there is none. `/set seeking N`: N of
the top and bottom turrets fire homing missiles. `/set shotgun N` (also
`/set scatter`): N of the side turrets, left and right columns together, fire
the scattershot, the rest single charging shots; each keeps the other rows'
weapons. `/rapid` (USER-STATED 2026-09-27) toggles rapid mode (first in the
Graveyard; every boss room since 2026-10-25, below). In the Graveyard, while
it is on:

- A death restarts the fight in place: the player at the room's left side, the
  opening mechs already dead (their barrels are still there), and the Dropship
  all the way in, ledges out. The fight picks up at the entry's first bob, so
  the door is still closing and the first wave comes out of the bays about
  2.7 s later.
- The victory portal after a win does the same, instead of going to Eschaton.
- The turrets are drawn at random each round unless the player has set them.
  Set turrets stay exactly the same round after round.
- `/set turrets`, `/set seeking` and `/set shotgun` during a round apply from
  the next round.

Leaving the Graveyard turns rapid mode off and forgets the choice.
`game/tools/egy_rapid_verify.tscn` checks all of it (58 checks).
Rapid restarts also remove every connected player’s old victory portal and any
queued copy while loading; `game/tools/egy_rapid_portal_verify.tscn` covers these
Normal/Elite multiplayer cleanup paths (22 checks).

`/nohit` (USER-STATED 2026-10-05: "if u get hit once it kills you, or resets
in the case of rapid mode") toggles no-hit mode (every boss room since
2026-10-25, below): every
hit that does damage kills (`Room.hits_kill`, `Player.take_damage`). The death
is the usual one -- back to Eschaton, or with `/rapid` on a new round -- and
the mode stays on round to round. Godmode still keeps every hit off; a hit the
Ironclad's shield blocks is no hit. Like `/rapid` it ends when the player
leaves the Graveyard. `game/tools/egy_nohit_probe.tscn` (11 checks).

**Every boss room** (USER-REQUESTED 2026-10-25: "add rapid mode to all boss
maps. also add no hit mode"): `/rapid` and `/nohit` work in every boss and
mid-boss room (`Room.is_boss_map`): the Graveyards, Hive and the Elite Hive,
the Cathedral and its Elite, every ported boss and mid-boss room (ETL's,
the Frozen Blight's, and so on), and a full run's boss room. Not in the wave
rooms or the rest of a run. Outside the Graveyard, rapid mode restarts the
room from its start (built afresh, the player at its entrance with full
health and Second ammo, every Spark back in its shell) after a death or
through the way out after a win; a full run's boss room starts a fresh run
state. `/nohit` is the same rule everywhere. In a game the mission's worker
restarts it for everyone in it. `game/tools/boss_rapid_verify.tscn` (89
checks over seven rooms).

**In multiplayer** (USER-STATED 2026-10-15, asked; replaces 2026-10-12's
host-only rule): `/rapid`, `/nohit`, `/set turrets`, `/set seeking` and
`/set shotgun` work for anyone in the mission, and change it for everyone in
it. A guest's command runs on the host, which runs every mission, and the
others in the mission get a chat line saying who changed what. A mission's
settings stay with it while anyone is in it; it starts fresh after it closes.
`/quick [on|off]` is each player's own setting: it decides where a portal you
open starts; joining a portal someone else opened takes you to wherever that
mission already is. See `MISSION_INSTANCES.md`. On the shared native server
`/quick` is admin-only and starts **off** at every login: an admin's run
portal opens at the run's first floor, `/quick on` makes it the boss room, and
whoever joins that open portal goes where the admin went. Regular players'
own portals lead to the boss.

On the Mac source project, full missions now use the installed Python 3
interpreter. Previously a Windows-only availability check hid their entrances,
leaving standalone boss portals in both quick modes. Restart the running play
session after this fix. `/quick on` starts at the boss and `/quick off` at the
first room; a bare `/quick` toggles the setting. The default is on.
The portal/runtime/UI check passes 80/80 on macOS.

`/heal N` restores N HP and never goes past max HP. Asking for more than is
missing sets HP to max, and a bare `/heal` fills it (USER-REQUIRED 2026-09-24).
A negative amount is refused; use `/hurt` to go down.

Names may be quoted, but do not need to be: the parser matches the longest known
item name. The shell argument is optional because this pass intentionally exposes
Wildfire items only.

Examples:

```text
/give wildfire soidal penetrating 2 shots
/give "Soidal Repeater" penetrating shots=2
/give empowered blasts=5 airblast=2 damage=3
/give jerkin movement=1 damage_bonus=4
/give implant slot
/give inferior armites
/give ultrites
/give santa
/set name Santa Shell
```

For count fields (`Shots`, `Bounce`, `Bombs`, `Blasts`, and `Air Blast`), a
number is the requested final total. Other numeric values are modifier ranks and
are clamped to the documented maximum. A bare modifier name with no number (e.g.
`/give soidal range`) applies its max rank, the same as a flag needing no
number -- not rank 1. Flags such as `Penetrating`, `Explosive`, and `Incendiary`
need no number.

**A bare COUNT field is one step, and naming it again adds one** (the count
fields are the `ItemData.COUNT_MODIFIER_PROPERTIES` below: Shots, Bounce, Bombs,
Blasts, Air Blast, Simultaneous). Each step is its own modifier, so taking the
max would spend several of the four at once. USER-STATED (2026-09-26): "for some
reason can only have 3 mods at a time on stonebow. The following configuration
should be possible: armor piercing, penetrating, bounce, range" -- a bare
`bounce` used to be both Stonebow bounces, two modifiers -- and "To put 2 simult
on should be /give kunai simultaneous simultaneous".

USER-REQUIRED: **an item cannot carry more than four MODIFIERS at once.** Once
it has any, its name gains a prefix naming how many: `Modified` (1), `Custom`
(2), `Experimental` (3), `Prototype` (4). A request past the cap is dropped in
request order and `/give` says how many were ignored. A count field that only
partly fits keeps the steps that fit (`armor piercing penetrating range bounce
bounce` on a Stonebow keeps one bounce and reports one ignored).

**What counts as one modifier.** A flag is one. A ranked modifier is one however
deep the rank goes -- the Prototype Soidal capture carries Range +125 (five 25-px
ranks in this build) alongside three flags and is still Prototype, so a Range
roll is one modifier whose SIZE varies. A **count field** is the exception: every
step of it is its own roll, so five Blasts against a stock three is two
modifiers. USER-STATED: "a fireform with 5 blasts, trisected and air blasts is
prototype. Each extra blast is one modifier." `2 shots` is still one, because
Shots only has one rank to give. `ItemData.COUNT_MODIFIER_PROPERTIES` is the
list.

```text
/give soidal range                              -> Modified Soidal Repeater
/give soidal range penetrating precise armor piercing -> Prototype Soidal Repeater
/give stonebow armor piercing penetrating bounce range -> Prototype Stonebow, 1 bounce
/give stonebow bounce bounce                    -> Custom Stonebow, 2 bounces
/give kunai simultaneous simultaneous           -> Custom Kunai, 3 at once
```

`/give` creates an independent item instance at the character's centre through
the same `GroundItem` path used by `[D] Drop`. It falls under the same gravity
and comes to rest on the same floor collision. Press `[A]` to pick it up;
inventory capacity is checked at pickup time, not command time.

`/give implant slot` is the one exception to the item-spawn path: it unlocks
the initially absent Implant cell and does not create an item. Implant names
use ordinary `/give` behavior and spawn as physical drops. A named implant may
be collected into inventory before the slot is unlocked, but it cannot be
equipped until the unlock command succeeds.

### Shared-server admin tools (original-client server, 2026-11-09)

USER-REQUESTED ("add in a command to instantly fill the keys and open sc";
"Consider adding tools for the admin account to test the stuff"). Admins
only; anyone else gets `Unknown command '/<name>'. Type /help.`
(`retail_social.gd command_denied`).

- `/opensc` (alias `/fillkeys`): fills the Key Depository and opens the Star
  Cathedral, as the last real key would.
- `/closesc`: empties the Depository and closes the Cathedral again.
- `/kill`: lethal damage to every enemy in the admin's mission room, repeated
  twice a second until the boss falls, `/kill off`, the admin leaves the room
  or 10 minutes pass. It repeats because encounters keep retail's
  minimum-time HP floors (MEASURED on the wire: the Elite city boss fell
  after 199 s). The callout, Callouts boost and portal closing follow as in
  a normal kill.
- `/map <map>` and `/announce <text>` are listed in the admin `/help`.

Checks: `game/tools/callout_verify.tscn`, `key_depository_verify.tscn`, and
`research/tools/wire/admin_callout_wire_check.py ROOT OUT <mode>` (`opensc`, `denied`,
`callout:<map>`, `kill:<map>`); `research/tools/wire/hurtbox_armor_survey.py` lists hurtbox armour per map.

### Eschaton's permanent perf chest (everyone, 2026-11-09)

USER-REQUESTED: "can u just make it so that there's permnantly a perf chest
in ecschaotn so players can always get a perf shell wehenver". Not a
command: a chest that is always in Eschaton (`scripts/world/perf_chest.gd`,
placed by `room.gd`), 96 px left of the arrival point on the main floor
(feet x 1160, y 2000), clear of the Home pod, pillars, portals, dummy and
registry. Every player, admin or not, gets one chest of their own each time
they come into Eschaton; it holds the `/spawn chest perf` kit for the shell
they wear (the old default save's gear for that shell,
6 Super Stats from their own MK, an Implant Slot; a Spark gets the Super
Stats and the slot). The Duskwing kit also holds a Vitreous Skein with
Leech, Extra Hit, Crit Chance and Crit Damage (USER-REQUESTED 2026-11-10;
`AdminCommands.PERF_EXTRA_GEAR`, so `/spawn chest perf` has it too): item
215, stats 24 = 500 (+5%), 25 = 200 (+2x), 51 = 1, 50 = 1 (+1 HP); stat ids
DECOMPILED, crit values MEASURED on a recorded skein, Extra Hit +1 MEASURED on
a recorded Quaestor, Leech +1 HP USER-STATED. Every kit also holds 5 of
each regular key (USER-REQUESTED 2026-11-10: "also can u put 5 of each key in
the perf chest as well"; `AdminCommands.perf_key_specs`): the eight
depository pillars' keys that `/keys all` sets and the portals take (Fungus
Cave, Vanquished, Underground Base, Strands, Temple of the Lost, Graveyard,
Unknown, Mysterious; on the original client item types 10202, 10207, 10203,
10205, 145, 10204, 205, 206), not the elite, unbound or faction keys. They are
the chest's own contents, not boss-chest keys, so turning keys off in boss
chests (`MissionChests.keys_in_chests`) leaves them. A kit is 53-56 items.

Once a visit (USER-REPORTED 2026-11-10: "It shouldn't create a new one when u
open it and stay in the room, only when u leaeve and come back in the
room"): once opened it stays open for that player, with no new chest and no
second kit, until they leave Eschaton and come back. Each player's chest is
their own; one player opening theirs changes nothing for anyone else.

- Original client (shared server and Singleplayer, `retail_game.gd
  _offer_perf_chest`): the client's own Chest, sent as a boss chest is
  (multi-item CreateLoots) to each player alone once per arrival (a visit =
  the player's arrival record, which `_travel` makes anew on every arrival).
  The kit is split evenly over chests of at most 30 items, the live game's
  largest recorded (2 chests of 27-28: x 1160 and 1130 on the main floor),
  so no chest is bigger than the client is known to take. Opening them and
  taking the items happen in that client, which keeps them open. The server
  publishes no chest object of its own. It logs `RETAIL_PERF_CHEST <id>
  shell=<shell> items=<n> chests=<k> types=[...]` per visit.
  Not before the server has the player's own character (USER-REPORTED
  2026-11-10, live journal: right after a restart four reconnecting players
  were sent Wildfire kits, one a Duskwing). A login starts on the starting
  character; the save replaces it when the client reports its account name
  (report 135, asked as it starts playing). So the chests wait for the client
  to report from the room and for its name (and with it the save) and for the
  rejoin decision (`_perf_chest_ready`); a login that is moved straight on to
  its old room gets none for that pass-through. A client that sends no name
  keeps the starting character and gets its chests 5 s into the visit.
- Godot builds (singleplayer, web, Windows; their Eschaton is local): the
  local player's [A] opens it once, throws the kit on their own screen
  (`MissionChest.throw_local`) and leaves it open; leaving parks Eschaton
  (`Room._park_map`) and coming back closes it again
  (`PerfChest._enter_tree`). One open a second stays as a safety net.

Checks: `game/tools/perf_chest_verify.tscn` (49/49: placement, kit per shell,
keys, the skein's read-back as the client would report it equipped, the
server's once-a-visit chests per player, at most 30 items each, side by side
on the floor, waiting for the client's reports, name and rejoin decision,
the saved shell's kit and never the starting Wildfire one, a nameless
client's after 5 s, the Godot chest opening once a visit) and
`research/tools/wire/perf_chest_wire_check.py ROOT OUT [PORT]` (60/60: real
server, non-admin synthetic clients; one set each on arrival, 2 chests of
26-28 items at x 1160/1130; no server chest object; pressing [A] and staying
brings nothing; Bob through Duskwing, Ironclad and Fabricator at Home: one
fresh set per visit, each with that shell's gear count (Wildfire 7, Duskwing
9 with the Vitreous Skein, Ironclad 6, Fabricator 8), every gear item usable
by that shell in the client's catalogue, 6 Super Stats, the Implant Slot and
5 of each key; Bob logging in again on his Fabricator save gets a Fabricator
kit, sent after the save loaded, never Wildfire; Ann logging in again after
leaving from Home is moved straight Home with no chest, and gets one when
back in Eschaton; neither is ever sent the other's; no script errors). Opening is
the client's own and NOT seen in a real client (the user's game was
running): how long it keeps an opened chest is not checked.

### EC in admin chests (`/spawn chest ... ec [amount]`, 2026-11-10)

USER-REQUESTED: "make me able to add ec to chests also". Admin-only like the
rest of `/spawn chest` (anyone else: `Unknown command '/spawn'. Type /help.`).
`ec [amount]` (default 1; at most 1000 EC in one chest) mixes with items,
keys, Super Stats and the Implant Slot, and ends an item's modifiers:
`/spawn chest soidal penetrating ec 35 key graveyard`. The amount goes in as
the live game's chests hold EC: pieces of the catalogue's EC loot (items 49,
96, 50, 97 = 1, 5, 10, 25 EC, autoapply stat 16, clips `loot-1ec` ...
`loot-25ec`; recorded boss chests held 4-6 pieces, 8-35 EC,
`MISSION_DROPS.md`), the fewest pieces largest first (35 = 25 + 10). The
reply names the total: "Spawned a chest: 41 EC (4 pieces)."

Per player: on the original-client server each player in the room gets
their own chest with the same EC (`retail_game.gd _offer_chest`); a chest
of one piece stays the server's chest, and its open sends every player in
the room their own piece (`spawn_loot`). Godot builds throw EC pickups.

Checks: `game/tools/chest_ec_verify.tscn` (11/11: parse, limit, modifiers,
per-player server offer with types 97/50/96/49, Godot chest throws 35 EC) and
`research/tools/wire/chest_ec_wire_check.py ROOT OUT` (11/11: real server,
admin + regular synthetic clients; the regular player's /spawn is refused;
41 EC reaches each player as their own chest of types 49/50/96/97; a
one-piece chest's open gives each their own type 49). NOT checked: the
client adding a picked-up piece to its EC (the synthetic client does not
pick up; enemy EC drops already use these types) and a real client.

## Santa hat

`/give santa` equips the shell's shipped Santa hat immediately and creates no
ground item. It is a BPB character map, not a generated overlay:
`base.m.bpb` names the map `xmas` on all four playable shell clips (`soldier`,
`assassin`, `heavy`, and `fabricator`). Each shell wears its own: the
Wildfire uses `base.soldier`'s seven pose-specific head substitutions, the
Duskwing `base.assassin`'s, Ironclad `base.heavy`'s and Fabricator
`base.fabricator`'s, each remembered per shell and displayed in Home storage.

Weapon maps hide those same seven accessory source sprites. `BpbSprite` composes
the equipped weapon map first and `xmas` second, allowing Santa to override only
the hidden head slots while the held weapon and its action art remain intact.
The cosmetic map is excluded from derived vulnerability bounds, so a larger hat
does not change gameplay collision. Repeating `/give santa` is harmless and
reports that the hat is already equipped.

## Player name

`/set name [NAME]` updates `PlayerStats.player_name`. Unquoted multi-word names
are accepted, as are quoted names. The new value is used by subsequent chat
messages and redrawn immediately in the inventory's NAME panel. Repeating the
same request is idempotent; an empty name is rejected.

## Wildfire registry

The registry now has 77 records: the existing 58 Wildfire gear definitions plus
the 19 obtainable Inferior/standard implants from the target implant table.
Shotgun, Soidal, Frag, Blast, Forceful Blast and Fireform retain their
implemented behavior. Other combat
items are deliberately safe placeholders: they can be given, inspected,
equipped, dropped, and carry independent modifiers, but they do not fire using
a guessed behavior. "Placeholder" now refers only to behavior: all 77 item
records use their authored `loot-*` BPB art for inventory, equipment, and ground
drops.
Mobility/body base stats and generated modifiers feed the existing effective-
stat calculations.

### Soidal Repeater

The stock Soidal is one shot, Damage 11–17, Speed 200, Lifetime 480, and Range
375. Its six possible modifiers -- Range, Shots, Penetrating, Explosive Ammo,
Armor Piercing, and Precise, at most four active at once -- are exactly the
wiki's own list for "the Soidal Repeater exotic series," which Jansky Repeater
(Damage 6–12, otherwise identical) shares. Numeric modifiers replace the
affected stat row and turn that row green; qualitative modifiers such as
`Armor Piercing`, `Precise`, `Penetrating`, and `Explosive Ammo` are appended
as green rows. A second shot follows the paired, opposite-phase weave.

Its held/action art comes from the `srepeater` action family plus the
`srepeater` Wildfire character map (the unnumbered stem, i.e. "S" for Soidal --
`srepeater2` is Jansky Repeater's parallel, independently-authored set, the
other member of "the Soidal Repeater exotic series" per the wiki); shot,
impact, and fizzle art use `srepeater`, ground/inventory art uses
`loot-srepeater`, and the explosion uses `bulletx`. Explosive ammunition makes
a radius-16, 400 ms impact burst. A non-penetrating projectile is consumed by
its explosion; `Explosive Ammo` plus `Penetrating` leaves the projectile alive
after its own burst.

### Main (15)

Shotgun, Repeater, Kantikoy Repeater, Compound Repeater, Redshift Repeater,
Tektite Repeater, Aerolith Repeater, Arblast, Soidal Repeater, Bolt Thrower,
Needlebow, Stonebow, Dragoon, Bombard, Jansky Repeater.

**Bombard is implemented** and is no longer a placeholder. It rolls seven
modifier kinds, four at a time — `range`, `shots`, `quick shot`, `armor pierce`,
`penetrating`, `explosive ammo`, `bounce` — and `shots` and `bounce` take a
TOTAL, not a rank:

```text
/give bombard                              -> Bombard              (8 shots, Range 225)
/give bombard range 1 shots 12 quick armor pierce
                                           -> Prototype Bombard    (the captured roll)
/give bombard bounce 2 explosive ammo      -> Prototype Bombard    (bounce costs two of the four)
```

### Second (11)

Frag, Improved Frag, Contrived Frag, Synthetic Frag, Reforged Frag, Unstable
Frag, Cluster, Swarm Cluster, Proxies, Tripwires, Hydra.

### Forceful Blast and Fireform

Both are implemented, and both exist in **exactly two forms** — the two the
reference captures show. There is no free modifier roll on either: `create_item`
refuses one and `/give` takes a form number and nothing else.

```text
/give forceful 1     -> Prototype Forceful Blast   ("4 AP Tri Air Blast")
/give forceful 2     -> Prototype Forceful Blast   ("5 Tri Air Blast")
/give fireform 1     -> Prototype Fireform
/give fireform 2     -> Prototype Fireform
```

| | form 1 | form 2 |
|---|---|---|
| Blasts | 4 | 5 |
| Air Blast | +1 | +1 |
| Armor Pierce | +100% | — |
| Trisected | yes | yes |
| name prefix | Prototype (4 modifiers, the cap) | Prototype (4 modifiers too) |

Both forms name themselves **Prototype**: form 1 is four separate rolls, and
form 2 gets there too because each extra Blast is its own modifier — USER-STATED.
They are told apart by their stats, not their names.

Stock stats are the wiki's: Forceful Blast Damage 20–30, Fireform Damage 30–40,
both Speed 50 / Lifetime 500 / Blasts 3. `/give fireform` on its own is refused
and says which forms exist.

Blasts is a stock row, so a form's count recolours `Blasts: 4` green in place.
Air Blast, Armor Pierce and Trisected are on no Blast at stock, so all three
append at the bottom — also green.

**What the Speed row does.** Their damage boxes TRAVEL along the cast direction
at 97.66 logical px/s for the item's Lifetime, where the starter Blast's stand
still. The components sit in an even row across the cast at a measured 20 px
pitch with a small jitter, each box 25 logical px square, and the burst is drawn
with normal alpha blending rather than the additive the rest of the FX registry
assumes. Forceful Blast draws the authored `fblastx` and Fireform `ffblastx`;
the two are the same artwork apart from the ring `ffblastx` adds over its first
three frames.

**The throw.** A vertical cast throws the caster at 362 logical px/s against the
starter Blast's 285 — a 100 px apex rather than 63.5. Every one of those numbers
is measured; `docs/MEASUREMENTS.md` carries the fits.

### Blast modifiers

PUBLIC-SOURCE, `ee.wrya.net/wiki/starbreak:wildfire_equipment`. Every Blast that
rolls at all rolls the same four, and **the starter Blast rolls nothing**:

| modifier | wiki text | notes |
|---|---|---|
| Blasts | `+1 Blasts, 2 Max (5 Total)` | Scattered Blast rolls `+2` to a 14 total |
| Air Blast | `+1 Air Blast` | not a stock row; adds one air cast |
| Armor Pierce | `+100% Armor Pierce` | one roll, not two halves |
| Trisected | `Trisected` | carried and printed; no behaviour yet |

There is **no Damage modifier on any Blast**. An earlier pass generated one, and
it is why the "5" in a rolled name looked like a damage rank — it is the blast
COUNT. `Blasts` and `Air Blast` are count fields, so their number is the wanted
TOTAL; Armor Pierce takes a rank and Trisected takes none. Forceful Blast and
Fireform are form-locked and do not use this grammar at all.

### Special (9)

Blast, Empowered Blast, Withering Blast, Voracious Blast, Zealous Blast, Furious
Blast, Forceful Blast, Scattered Blast, Fireform.

### Mobility (11)

Equipoise, Empyreal, Talons, Durable Talons, Augmented Talons, Reinforced Talons,
Resilient Talons, Trackers, Durable Trackers, Empyreals, Aeonic Empyreals.

### Body (12)

Jerkin, Durable Jerkin, Augmented Jerkin, Reinforced Jerkin, Resilient Jerkin,
Hyrst, Durable Hyrst, Brigandine, Bandolier, Double Bandolier, Berserker,
Frenzied Berserker.

Bandolier and Double Bandolier are usable by all shells. `/give bandolier`
and `/give double bandolier` provide x2 and x3 ammo capacity. Add `ammo` for
the COMMUNITY +1 Max Ammo modifier: it is applied before multiplication.
The decompiled source also multiplies ammo-pickup gains, preserves current
ammo when gear increases capacity, and scales carried ammo down when the
multiplier falls. A returned Kunai or Proxy refunds one charge.

### Implant (19)

Inferior Armites, Inferior Bellites, Inferior Calites, Inferior Delites,
Inferior Emites, Inferior Firites, Inferior Salites, Inferior Velites, Inferior
Ultrites, Armites, Bellites, Calites, Delites, Emites, Exites, Firites, Salites,
Velites, Ultrites.

The player starts with no Implant cell. `/give implant slot` inserts the empty
cell before Home, matching the reference equipment strip. Every implant uses
its original `base.m.bpb` loot clip. Inferiors keep their smaller authored
13×24 logical size; regular implants are allowed their full authored size
(the jar family is about 16.5×31.7), rather than being reduced to the generic
26×26 item box. Their SELECTED rows are copied verbatim from the target implant
page, including its Ultrites capitalization and punctuation.

The wiki is historical and differs from other historical lists already in the
repository. Every Mobility and Body item's base stats and modifiers are now
PUBLIC-SOURCE from the wiki, except three that appear on none of this
project's sources (the wiki page, `docs/BARSTEAK_HANDOFF.md`, or
`docs/starbreak_reference_data.json`) and remain honest bare placeholders:
**Equipoise**, the singular **Empyreal** (distinct from "Empyreals"), and
**Brigandine**. Unknown base stats and modifier steps remain empty rather than
being invented; they can be filled once original `ItemDescription` records or
targeted footage settles them.

## Verification

```text
godot --headless --path . res://tools/chat_commands_verify.tscn
godot --headless --path . res://tools/implant_verify.tscn
godot --headless --path . res://tools/soidal_verify.tscn
godot --path . res://tools/implant_shot.tscn
godot --path . res://tools/slot_audit_export.tscn --slot=implant
godot --path . res://tools/chat_shot.tscn
godot --path . res://tools/santa_hat_shot.tscn
godot --path . res://tools/wildfire_item_art_shot.tscn
godot --path . --script res://tools/soidal_visual_verify.gd
```

The first suite checks filled BPB art coverage, alias parsing, modifier cloning,
world-drop spawning, Wildfire-only gating, the exact chat color, independent
expiration, persistent bottom-left anchoring, player-name propagation, the
shipped Santa map and weapon/cosmetic composition, and effective stat changes. The
Soidal suite checks its command drop, gravity, wave geometry, paired phase,
explosion lifetime/radius/art/damage, and the Explosive + Penetrating
interaction. The chat renderer writes closed, focused, typed, and stacked-message
captures to `artifacts/chat_*.png` from the live main scene. The Santa renderer
writes `artifacts/santa_hat_bpb.png`, showing weapon and cosmetic composition.
The item renderer writes
`artifacts/wildfire_item_art.png`, a contact sheet rendered through the same BPB
path used in play. The Soidal renderer writes its modifier tooltip, action/weave,
and impact/explosion captures to `artifacts/soidal_*.png`.

## The Ironclad's Seconds (2026-09-30)

`/give kyeser`, `/give swarmer` and `/give locust` hand over the Ironclad's
Rocket Seconds. The Swarmer and the Locust take the modifiers
`acceleration`, `missiles 1|2`, `armor piercing`, `max ammo 1|2`, `seeking`
and `trisected` (at most four modifier steps, `missiles 2` counting as two).
Each Missiles modifier adds two, so `missiles 2` takes the Locust to 11 and the
Swarmer to 9, e.g. `/give locust missiles 2 seeking trisected`. Acceleration
takes the base 40 to 80 (USER-STATED 2026-10-03); `acceleration 80` names that
total. `/ironclad items` lists the shell's kit.


Quaestor: `/give quaestor` gives stock (80–140, four Plinks). Each Plinks modifier adds two and counts as one of the four modifiers: `/give quaestor plinks` gives six, `/give quaestor plinks plinks` (or `plinks 2`) eight (USER-STATED 2026-10-03). `/give quaestor plinks speed extra hit knockback resist` reproduces the captured six-plink modifier combination. `/give quaestor armor piercing` adds Armor Piercing.

Boosters: `/give overloaded boosters` and `/give boosters` (Mobility). Both take `armor`, `speed` and `jump` (+5 each, USER-STATED).
