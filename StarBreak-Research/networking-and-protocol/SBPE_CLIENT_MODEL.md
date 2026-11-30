# The client's own type model, out of SBPE

**Source:** `~/Downloads/sbpe-windows-1.7.0/` — the StarBreak Plugin Engine, a
cffi/pypy plugin host that injects into the live client. It is **outside this
repo** and nothing here reads it at runtime.

It matters because it carries three things this project did not have:

1. **`cdefs/generated.h`** — 125 KB of struct and enum declarations recovered
   from the client's own DWARF info. Field names, field order, enum values.
   This is DECOMPILED-grade evidence of the same kind as `mvmmoclient.exe.c`,
   but structured: `mvmmoclient.exe.c` has the logic, this has the shapes.
2. **`items.json` + `boosts.json`** — community-maintained registries keyed on
   the client's own numeric ids. 258 items, 36 stat ids.
3. **A way to read the live game.** Plugins run inside the process and can walk
   `ClientWorld` object by object. Anything below can be measured off a running
   client rather than off video.

Provenance labels below: **DECOMPILED** = out of `generated.h`/`proto.json`,
**COMMUNITY** = out of the JSON registries or plugin source (accurate but
hand-entered, and demonstrably wrong in places — see the caveat on `id_name`).

---

## 1. The modifier system is fully decoded

`boosts.json`'s `id` **is** the client's `Stat` enum. 36 of 36 match with no
misses, which is what makes this a decode rather than a guess.

| id | `Stat` (DECOMPILED) | name(s) (COMMUNITY) | display |
|---|---|---|---|
| 4 | `STAT_MAXAMMO` | Max Ammo | `+N` |
| 10 | `STAT_ARMOR` | Armor | `+N` |
| 11 | `STAT_WALKSPEED` | Movement Speed | `+N` |
| 12 | `STAT_JUMPSPEED` | Jump Height | `+N` |
| 13 | `STAT_RANGE` | Range | `+N` |
| 14 | `STAT_PRECISION` | Precise | flag |
| 18 | `STAT_DAMAGEBONUS` | Damage | `+N%` |
| 20 | `STAT_CRITMULT` | Base Crit Damage | `+N x`, value ÷100 |
| 21 | `STAT_MAXAIRDASH` | Air Blasts / Air Warps | `+N` |
| 22 | `STAT_KNOCKBACKRESIST` | Knockback Resist | `+N%` |
| 23 | `STAT_CRITCHANCE` | Base Crit Chance | `+N%`, value ÷100 |
| 24 | `STAT_ITEMCRITCHANCE` | Crit Chance | `+N%`, value ÷100 |
| 25 | `STAT_ITEMCRITMULT` | Crit Damage | `+N x`, value ÷100 |
| 32 | `STAT_PENETRATING` | Penetrating | flag |
| 33 | `STAT_BOUNCE` | Bounce | `+N` |
| 34 | `STAT_EXPLOSIVE` | Explosive Ammo | flag |
| 35 | `STAT_INCENDIARY` | Incendiary | flag |
| 36 | `STAT_NUMSUBS` | Shots / Bombs / Blasts / Plinks / Height / Missiles / Blockers / Dances | `+N` |
| 37 | `STAT_SPEED` | Speed | `+N` |
| 38 | `STAT_LIFETIME` | Lifetime / Duration | `+N` |
| 39 | `STAT_SEEKING` | Seeking | flag |
| 42 | `STAT_ACCEL` | Acceleration | `+N` |
| 43 | `STAT_ARMORPIERCE` | Armor Piercing | flag |
| 45 | `STAT_SIMULTANEOUS` | Simultaneous | `+N` |
| 46 | `STAT_NUMSECSUBS` | Shrapnel / Burns | `+N` |
| 47 | `STAT_BARBED` | Barbed | flag |
| 48 | `STAT_TRISECTED` | Trisected | flag |
| 49 | `STAT_GRAVITYACCEL` | Gravity | `-N%` |
| 50 | `STAT_LEECH` | Leech | `+N HP` |
| 51 | `STAT_EXTRAHIT` | Extra Hit | `+N` |
| 52 | `STAT_REFLECT` | Reflect | flag |
| 53 | `STAT_MOVETIME` | Spin Time | `+N` |
| 54 | `STAT_ITEMARMOR` | Armored | flag |
| 55 | `STAT_ANIMSPEED` | Quick Shot / Quick Summon | flag |
| 56 | `STAT_SHIELDED` | Shielded | flag |
| 57 | `STAT_COOLDOWN` | Cycle Time / Cooldown | bare `N` |

`display_type` (COMMUNITY, read off `sb_chest_display.py`): 0 = name only,
1 = `+N`, 2 = `+N%`, 3 = `+Nx`, 4 = bare `N`, 5 = `+NHP`, 6 = `-N%`.
`divide_value = 1` means the stored integer is **hundredths**.

### What this settles

- **One numeric stat is renamed per class and slot.** `STAT_NUMSUBS` is
  "Shots" on a Wildfire Main, "Bombs" on its Secondary, "Blasts" on its
  Special, "Plinks"/"Height"/"Missiles" on Ironclad, "Blockers"/"Dances" on
  Fabricator. This is the general rule behind "the leading number in a Blast's
  community name is the BLAST COUNT" — it is the same stat as a gun's shot
  count. `STAT_MAXAIRDASH` is likewise "Air Blasts" / "Air Warps",
  `STAT_LIFETIME` is "Lifetime" / "Duration", `STAT_COOLDOWN` is
  "Cycle Time" / "Cooldown".
- **Flag vs numeric is structural, not cosmetic.** `struct Item` carries every
  numeric modifier as an `int` (`damageBoost`, `rangeBoost`, `precisionBoost`,
  `numSubsBoost`, `speedBoost`, `lifetimeBoost`, `radiusBoost`, `accelBoost`,
  `armorPierceBoost`, `simulBoost`, `bounceBoost`, `secSubsBoost`,
  `critChanceBoost`, `critMultBoost`, `leechBoost`, `extraHitBoost`,
  `moveTimeBoost`, `itemArmor`, `animSpeedBoost`, `cooldownBoost`) and every
  flag as a `bool` (`penetrating`, `explosive`, `incendiary`, `seeking`,
  `barbed`, `trisected`, `reflect`, `shielded`). DECOMPILED. This confirms the
  project's "flag rows carry no value and no colon" reading exactly, and it
  confirms **Armor Piercing is one qualitative roll whose numeric strength
  stays internal** — `armorPierceBoost` is an int, but its display type is 0.
- **Crit is stored ×100.** A "+0.25% crit chance" boost is the integer 25.
  This is the unit for `STAT_CRITCHANCE`, `STAT_CRITMULT`,
  `STAT_ITEMCRITCHANCE`, `STAT_ITEMCRITMULT`.
- **Weapon crit and character crit are separate stats**, exactly as this
  project concluded from tooltips: `STAT_CRITCHANCE`/`STAT_CRITMULT` (character,
  named "Base …", rolled on Mobility and Body) against
  `STAT_ITEMCRITCHANCE`/`STAT_ITEMCRITMULT` (item, named plainly, rolled on
  Main/Secondary/Special).
- **No weapon rolls Damage.** `STAT_DAMAGEBONUS` appears only on Mobility and
  Body. The project found this for Blasts; it generalises to every slot.
- **`Leech` is flat HP per hit**, not a percentage (display type 5). Duskwing
  Main only.
- **`Spin Time` is `STAT_MOVETIME`**, and it lands on `FlailSpinAction.moveTime`
  — see §4.

### The rank prefix is a client enum

DECOMPILED:

    enum Rank { STOCK = 0, MODIFIED = 1, CUSTOM = 2, EXPERIMENTAL = 3,
                PROTOTYPE = 4, NUM_RANK = 5 };

`sb_chest_display.py` indexes it by **the number of modifiers on the item**
(`ITEM_MODS[len(boosts)]`). `scripts/item_data.gd`'s
`MODIFIER_TIER_PREFIX := ["", "Modified", "Custom", "Experimental", "Prototype"]`
is an exact independent match, and `NUM_RANK = 5` is why four modifiers is the
cap.

---

## 2. `items.json` — 258 items with their numeric type ids

The `id` column is `ItemProperties.type`, the value the server sends. This is
the join this project has never had between a chest's wire data and an item
name. Full table is in the file; the shape is:

    {"id": 216, "name": "Motley", "id_name": "loot-pskein2",
     "class": "Duskwing", "slot": "Main"}

Counts: Wildfire 45, Fabricator 44, Ironclad 40, Duskwing 37, Miscellaneous 57
(boosts, keys, EC/UC), Any/Implant 19, plus 16 cross-class records.

**The `id_name` column is not trustworthy.** It is COMMUNITY data and carries
at least four provable errors: `Soidal Repeater` → `loot-krepeater` (duplicates
Kantikoy), `Stonebow` and `Durable Hyrst` both → `loot-boots5`, `Daedal Warp` →
`loot-skein`. This project already found the Soidal/Jansky art swap
independently. **Use the `id` → `name` → `class`/`slot` mapping; verify art
against the `.bpb` as always.**

Useful even so: it names every unbuilt item in the four kits, and it confirms
the exotic/standard families the project inferred — e.g. the Duskwing Main list
is Skein, Nacre, Cobalt, Sapphire, Berylblade, Vitreous (standard series),
Polychrome + Motley on `pskein`, Balefire + Skyfire on `bskein`, plus Baetyl
and Kunai.

---

## 3. The item data path — this is task 11's answer

DECOMPILED, and it is the record the behaviour factories should consume:

```c
struct ItemDescription {
  STDString *name;  uint32 type;  uint32 build;  int32 tier;
  uint32 price;  uint32 currency;  uint32 itemclass;  int32 itemsubclass;
  uint32 slot;    RepeatedField_int usableby;
  STDString *lootvid, *lootdestroyvid, *lootsound;  int32 lootlifetime;
  uint32 anim;    STDString *aaid, *imagemap, *sound, *altsound, *emitsound;
  int32 cooldown, numsubs, jitter;
  bool autoapply, candrop, lootisglobalplayerevent, unhitcancel;
  int32 maxheat, speed, secondarysubs, simultaneous;
  AnchoredImage *anchoredimage;
  RepeatedPtrField statboosts;   // StatBoost
  RepeatedPtrField obj;          // ItemObjDescription
  int32 bounces;
};

struct ItemObjDescription {          // what the item emits
  STDString *name, *vid;  int32 w, h;
  int32 mindamage, maxdamage, lifetime, speed, speedjitter, accel,
        dist, movetime, radius, hitpoints;
  uint32 chartype;  int32 jitter;
  STDString *damagefxvid, *createsound;  int32 angle, cooldown;
  STDString *soundprefix;  int32 behavior;  bool rotate;
};
```

So the per-item numbers this project hand-entered — damage range, projectile
box `w`/`h`, lifetime, speed, jitter, accel, radius, launch angle, bounces,
cooldown, and the sound/FX vids — all live on these two records. `imagemap` is
the character map (the weapon skin), `anim` is an `Anim` value, `build` is
`ITEMBUILD_STANDARD`/`EXOTIC`, `slot` is the `Slot` enum, `usableby` is a list
of `CharacterType`.

**They arrive over the wire, not from a local file** — `MT_DESCRIBE_ITEM = 0x10`
requests one. That is why `mvmmoclient.exe.c` has the logic and not the data.
A plugin can read them out of a live client; nothing else can.

Damage itself is generated by:

    struct DamageGenerator { uint min100; uint diff100; int critChance;
                             int critMult; int armorPierce; PRNG prng; };

**Damage is stored in hundredths** (`min100`, `diff100` = (max−min)×100), and
every attack carries its own generator plus its own crit and armour-pierce.

---

## 4. The action model — the Skein and the Warp are client classes

DECOMPILED. `Action` → `AttackAction` → the per-item actions:

```c
struct AttackAction {
  Handler onEmit;
  bool canTransToAir;     // survives leaving the ground
  bool canTransToGround;  // survives landing
  bool jumpCancels;
  bool canChangeFacing;
  TerrainType terrainType;
  int fullPose;                       // posev*11 + pose
  EmitObjs emitObjs;
  DamageGenerator damage;
  STDString damageFXVid, emitSound;
  STDVector damaged;                  // unordered_map<ObjKey,int>
};
```

- `damaged` is a **per-target map of already-hit objects with a timer**. That
  is the mechanism behind the measured 100 ms re-damage cadence — it is a
  per-target cooldown, not a global one.
- `canTransToAir` / `canTransToGround` / `jumpCancels` / `canChangeFacing` are
  the four authored rules behind "the ground decides which attack", "commit the
  grounded whip, don't cancel it on release", and the facing behaviour. They
  are per-action booleans in the data, not global policy.

**The Skein is `Flail`:**

```c
struct FlailAction : AttackAction {
  int leech;  ItemObjDescription *hitObjDesc;  STDDeque hitObjs;
  DamageGenerator hitObjDamage;  int lastHitObjT;  int leeched;
};
struct FlailAttackAction : FlailAction { int extraHit; int hit; };   // ground swing
struct FlailSpinAction  : FlailAction { int moveTime; int hitTime;
                                        int soundTime; int diveFacing; };  // air spin
```

- `extraHit` exists **only on the grounded swing**. The airborne spin has no
  such field. That is structural confirmation of the project's Extra Hit rule.
- `leeched` is a running total on the shared base — the latch
  `Player._begin_skein_spin` zeroes.
- `moveTime` on the spin is `STAT_MOVETIME`, the "Spin Time" modifier.
- `hitTime` is the spin's own damage cadence; `soundTime` its sound cadence.

**The Warp is `Dash`:** `DashAction` (side/level warp: `moveXVel`, `lifetime`,
`hit`, `untilSub`, `subDamage`, `mirror`, `dashing`) and `DashDownAction`
(the dive: adds `moveYVel` and a `PlayerCharacter*`). `untilSub` + `subDamage`
is the periodic sub-damage during the dash. `mirror` is presumably the Mirrored
Warp.

**The Blast is `BombJump`** (`BombJumpAction`), which the project already found
via `BombJump::doUse`. Guns carry `heat` / `untilCooldown` / `bullets[]` — an
**overheat** model, with the cap in `ItemDescription.maxheat`.

Full behaviour taxonomy (`enum ItemClass`, 22 values): ITEM, SIMPLEWEAPON,
FLAIL, GUN, BOOMERANG, GRENADE, HAMMER, ROCKET, FLASK, GROUPHEAL, DASH, PINATA,
PLATFORMCREATOR, HOVERGUN, DRONEMAKER, TELEPORTTHROW, BOMBJUMP, KICK, STAR,
SHIELD, PETCREATOR, BOOSTER.

---

## 5. Rig-format fields this settles

`docs/BPB_FORMAT.md` §10 lists `State.flags` and `State.param` as unknown, and
the `Box` category as unknown. All three are named enums in the client.

- **`State.param` is `Anim`.** The project already had 69/76/77 pinned as
  SPECIAL/SPECIALUP/SPECIALDOWN; the rest follow. On `base.soldier` this
  confirms three INFERRED registry entries and explains one oddity:
  s10 `param=1` = `ANIM_HIT` (`wildfire/hit`), s11 `param=62` =
  `ANIM_DESTROY_HITPOINTS` (`wildfire/death`), and s0 `param=82` = `ANIM_SLOT`
  — an **inventory-slot display pose**, which is why it sits 43 px off the
  ground and must not be used in world.
- **`State.flags` is a `FullPose`**, and the client gives the formula:
  `pose::getFullPose(pose, posev) → posev * 11 + pose`, with
  `Pose` = {AIR 1, FLY_HORIZ 2, FLY_VERT 3, STAND 4, WALK 5, RUN 6, CROUCH 7,
  HOLD 8, CLIMB_HORIZ 9, CLIMB_VERT 10} and `PoseV` = {NORMAL 0, UP 1, DOWN 2}.
  `AttackAction.fullPose` is the same value. So `soldier`'s seven repeater
  firing states decode as air-normal, air-up (12), air-down (23), stand-normal
  (4), stand-up (15), crouch-normal (7), crouch-down (29) — seven, because you
  cannot aim up crouched or down while standing. Every row of the verified
  soldier table agrees (4 = STAND idle, 5 = WALK run, 7 = CROUCH crouch).
- **`Box.id` is `BoxType`: `BOX_VUL = 0`, `BOX_HIT = 1`, `BOX_SHIELD = 2`.**
  The project's "id 0 is the vulnerability box, anything else is damage" is
  right, and there is a third category it has not seen.
- **`Point.id` is `PointType`:** `POINT_EMIT = 0`, `POINT_POS = 1`,
  `POINT_AURA = 2`, `POINT_ANCHOR_BACK = 3`, `POINT_ANCHOR_HEAD = 4`,
  `POINT_ANCHOR_HIP = 5`. So id 0 anchors really are projectile origins, and
  the three ANCHOR types are the cosmetic hang points (the Santa hat path).
- `Clip` field 2, also listed unread, is a **variant index** — mirrored pairs on
  some clips (`scboss.summons`, `summonsb`, `eye`), distinct art on others
  (`bits` ×15, `particle` ×10).

---

## 6. World and character models

```c
struct WorldProperties {
  uint32 zoneid, gameid;  STDString *zone;  int32 floor;  int32 gdv;
  STDString *music;  uint32 seed;  int32 gravity;
  DecorationDescription *decoration;
  bool safe, tutorial, nocreateplayer, nohome;
  int32 fadein;  STDString *title;  int32 invultime;
  bool allowteleport, allowstash, allowcharslots, allowrejoin;
  int32 movemult;  int32 forceplayertype;
};
```

**Gravity, the entry invulnerability window, and a movement multiplier are
per-world data**, not global constants — so the measured 5 s portal
invulnerability is `invultime` on a particular world, and any room can change
gravity. `seed` is the procedural generation seed. `title` is the world-title
card. `gdv` is `GDV_NORMAL`/`GDV_HARD` — the Elite flag.

```c
struct CharacterDescription {
  uint32 type;  int32 w, h;                    // the shell's collision box
  STDString *vid, *auravid, *portraitvid;
  RepeatedField_int maxhitpoints, maxammo, damagebonus, armor,
                    walkspeed, jumpspeed, critchance, critmult,
                    mainslots, secslots, impslots, invslots;
  int32 walkaccel, airaccel, climbspeed;
  bool hasspecialslot, hasbodyslot, hasmobslot, canhome,
       lockfacingincrouch, usecharstats;
  STDString *jumpsound, *hitsound, *deathsound;
  RepeatedPtrField startingitems;
};
```

Every stat is a **list, one entry per Mark** — this is the Mk I–VI table, as
data. `w`/`h` is the shell's authored collision box (the project measured the
Duskwing's at 14 × 32). `walkaccel`, `airaccel`, `climbspeed` are per-shell
movement constants. `lockfacingincrouch` is a rule this project does not
implement.

`PlayerCharacter` tracks **three separate air resources**: `maxAirJumps` /
`numAirJumps` (Empyreals), `maxAirDashes` / `numAirDashes`
(`STAT_MAXAIRDASH` — the Air Blast / Air Warp charge) and `maxAirMobility` /
`numAirMobility`. Also `keys[20]`, `ec`, `uc`, `knockbackResist`, `tryClimb`,
`secondarySpamTimer`, and `StatVal { base; bonus }` for each boostable stat —
so boosts add to `bonus` and the base comes from the Mark table.

`Slot`: MAIN 0x100, SEC 0x200, SPECIAL 0x300, BODY 0x400, MOB 0x500, IMP 0x600,
INV 0xF00, STASH 0x1000, **REJOIN 0xFD00, KEYS 0xFE00, HOME 0xFF00**. The
equipment strip's sixth slot really is a Home slot; there are `HomeSlotSprite`,
`KeysSlotSprite` and `RejoinSlotSprite` UI classes to match.

`enum CharacterType`: WILDFIRE 1, DUSKWING 2, IRONCLAD 3, **TOASTER 4**,
FABRICATOR 5, ANCIENT 6. `toaster` is a real clip name (`extra_info.py` lists
it alongside `soldier assassin heavy fabricator`) and a real `ClientObject`
subclass.

---

## 7. Server → client events

```c
struct GeneralUpdate_Damage {
  uint32 ownerid, objid;  int32 val;
  bool iscrit;  bool armormitigated;
  int32 x, y;  STDString *damagefxvid;
};
```

The server sends the damage **number**, whether it crit, **whether armour
mitigated it**, where to float it, and which impact clip to play. `armormitigated`
is a distinct flag — worth checking whether the real HUD colours those
differently, because this build does not.

Also on `GeneralUpdate`: `Create` (props + objid + creatorid), `Destroy`
(objid + `DestroyReason`), `PlaySound`, `ScreenShake { magnitude, duration }`,
`ScreenFlash { start, hold, end, color }` — a three-phase envelope —
`RunDecorationAnim { name, anim }` (the server can drive a named decoration
into an `Anim`), `CutScene { vid }`, `WorldTitle { title, x, y }`.

`DestroyReason` = {NONE, INTERNAL, HITPOINTS, SHIELD, DAMAGES, BLOCKED,
LIFETIME, CANCEL} and maps one-to-one onto the `ANIM_DESTROY_*` family — an
object plays the destroy animation for the reason it died.

Other enums worth having: `TerrainType` {NONE, PLATFORM, LEDGE, CLIMBWALL,
LADDER}; `BlockType` {NONE, MOVE_ALL, MOVE_PLATFORM, REMOVE_ALL,
REMOVE_PLATFORM}; `ShapeType` {RECT, LR_TRI, LL_TRI, UL_TRI, UR_TRI} — **slopes
exist**; `OwnerType` {NONE, PLAYER, ENEMY}; `ObjType` {BLOCKING, CLIMB,
DRAWABLE, DAMAGES_PLAYER, PLAYER_DAMAGEABLE, ENEMY_DAMAGEABLE, ACTIVATE};
`EdgeType` {GROUND, LEFTWALL, CEILING, RIGHTWALL, OBJBOTTOM, OBJLEFT, OBJTOP,
OBJRIGHT}; `ScatterType` {FLOAT, BOTTOM, LEFT, TOP, RIGHT, INSIDE, OUTSIDE} —
the decoration scatterer; `InteractType` (13 kinds).

---

## 8. Zone naming, and why boss rooms are identified by music

COMMUNITY, from `more_misc.py`'s own documentation:

| zone string | area |
|---|---|
| `home` | personal home |
| `lobby` | **Eschaton Station** |
| `shop` | secret shop (secrets carry no zone name; shops do) |
| `forest` / `forestHard` / `forest_boss` | (Elite) Fire Forest |
| `ice` / … | (Elite) Frozen Blight |
| `cave` / … | (Elite) Fungus Cave |
| `city` / … | (Elite) Vanquished |
| `dumb` / … | (Elite) Underground Base |
| `jungle` / … | (Elite) Strands |
| `hulk` / … | (Elite) Graveyard |
| `lab` / … | (Elite) Temple of the Lost |
| `sc`, `sc_boss` | Star Cathedral (no Elite variant) |

> "Since boss rooms do not have zone names, the music is used to detect it
> instead."

That is why every plugin reads `props.zone.s **or** props.music.s`. **A boss
room's `zone` is empty and its `music` names it.** This corroborates the
project's current position on Hive: a room playing `sc.ogg` is an ordinary `sc`
room, and Hive is a generator guardian inside the zone rather than the zone's
boss encounter. The Patriarch's arena is the one that reads `sc_boss` -
**USER-CONFIRMED on 2026-09-17** ("its called sc_boss"), so the SC boss
recorder gates on that one name.

`enum ZoneType` (DECOMPILED) confirms the set and adds ids: TUTORIAL 0,
FOREST 1, CAVE 2, DUMB 3, HULK 4, JUNGLE 5, LAB 6, CITY 7, the seven `_HARD`
variants 8–14, UNKNOWN 15, MYSTERIOUS 16, **SC 17**, ICE 18, ICE_HARD 19.

Two loose facts from the same plugin, both COMMUNITY:

- **Star Cathedral opens once eight deposits are filled** — it counts objects
  with vid `lobby.keydropdone` and fires its cue at 8.
- **An SC portal stays open ~20 minutes**, closing over a further ~90 s. This
  is a hard number against the "portal timing conflict" left open in
  `starbreak_reference_data.json`, though it is for SC specifically.

Also worth knowing, from the SBPE README: **most bosses do not report real HP
to the client** — `props.hitpoints` "just goes negative and doesn't actually
represent internal state." So the number over a boss is not its health bar, and
the Hive stage readout this project transcribed off video is right to be
treated as its own thing.

---

## 9. What this does not give

- **No per-item values.** `ItemDescription` is a shape, not a table; the numbers
  come over the wire. Reading them needs a plugin against a live client.
- **No enemy or boss behaviour.** Server-authoritative, as before.
- **No drop tables, no generation code.**
- `items.json`'s art column is unreliable (§2).

## 10. How to read live data, if that is ever wanted

A plugin is a `manager.PluginBase` subclass with `onInit` / `beforeUpdate` /
`afterUpdate` / `onPresent`. `afterUpdate` fires at `XDL_Clear` (after the world
update, before drawing) and `onPresent` at `XDL_Present` (after drawing), which
is why overlay plugins hide an object in `afterUpdate` and restore it in
`onPresent`. `util.worldobjects(cw.serverSubWorld)` walks every server object;
`cw.mySubWorld` holds the locally-predicted ones. `util.getClassName(obj)` reads
the C++ vtable type name, and `refs.CASTABLE` gives the subclass sets from
`proto.json` so a cast can be checked before it is made.

`tools/` in this repo has no equivalent and does not need one — but if a
measurement ever needs the client's own numbers rather than a video, this is
the instrument.

**It was wanted, on 2026-09-17.** `research/tools/sbpe/sc_boss_recorder.py` is
that instrument built out: it reads `Properties`, the `move` descriptor union,
`activeHitboxes`, the `generalUpdates` deque, each object's `ObjectUpdate`
queue, the chat log and the damage numbers, and writes the Star Cathedral boss
fight to a file. Two things in this section turned out to matter in practice.
The `afterUpdate`/`onPresent` hide-and-restore dance means a plugin that reads
objects after `squid_prediction` sees markers shifted by ±2^29, so the recorder
inserts itself first in `manager.priority` and un-shifts anything it still
catches. And the structure layouts here are only half the job: libstdc++'s COW
string, `std::deque`'s 512-byte nodes and the `unordered_map` node chains all
have to be walked by hand on a 32-bit pointer width. Both are documented, with
a test harness that builds a fake client out of these same cdefs, in
[`../tools/sbpe/README.md`](../tools/sbpe/README.md) and
[`SC_BOSS_RECORDER.md`](SC_BOSS_RECORDER.md).

---

## 11. What version 2 of the boss recorder had to decode, 2026-09-22

Everything here is DECOMPILED (`cdefs/generated.h`) confirmed against nine
live recordings, and all of it is used by
[`SC_BOSS_RECORDER.md`](SC_BOSS_RECORDER.md).

### 11.1 `posetime` is a clock, and it dates the fight

`Properties.posetime` counts milliseconds since the object was created. Every
object a room starts with therefore carries the room's own age: for an object
seen at sub-world time `t`, the room began at `t − posetime`. In the SC boss
arena the boss is created with the fight, so this is **the server's fight
clock**, and on it the same events in nine different runs agree to 0.05 s
(room-entry time drifts 0.35 s). A late joiner gets the same clock for free.

### 11.2 What blocks what: `BlockType` × `TerrainType`

`TerrainType`: 1 `PLATFORM` (solid), 2 `LEDGE` (one-way), 3 climb wall,
4 ladder. `BlockType` on a projectile says what *removes* it:
1 `MOVE_ALL` (it bounces off everything — `plinkos`), 2 `MOVE_PLATFORM`,
3 `REMOVE_ALL` (`bomb`), 4 `REMOVE_PLATFORM` — removed by **solid** terrain
only (`dshot`, `sshot`). That last one is why the boss's yellow balls fly
straight through the one-way platform pieces and die on the floor.

### 11.3 A destroy in another player's sub-world is that player's doing

`GeneralUpdate_Destroy.ownerid` is the world that owns the destroyed object,
not the destroyer. So a destroy sitting in **another player's** `ForeignSubWorld`
queue whose `ownerid` is the server world is that player's client reporting
that it ended a server object — a shield eating a shot, a shot landing on them.
Reading only the server sub-world (version 1) makes those look like the object
vanishing: 37 % of the boss's yellow balls in the nine recordings.

### 11.4 Two ways the server moves things

Either it sends a **motion law** in `Properties.move` (a `Vel` with
acceleration and caps, a `Waypoint` path, an `Elliptical`), which the client
runs, or it **simulates the object itself and streams positions** as
`ObjectUpdate` move-tos at ~20 a second (`u.t` is the server time the step
applies). Squids, their shots, the homing orb, plinkos, hoppers, bits, the
scream waves, a bomb after its hold, the halves' first two seconds and the
boss head's figure-eight are all streamed; the law behind them has to be
fitted from those positions.

### 11.5 Reaching the renderer's own data

- `WorldView.uniforms` is the parallax backdrop: each `Uniform` (z, parallax,
  x/y scroll, quality range) holds `Uniform::Layer`s **by value** (tile size,
  depth range, y range, blend, flips, `Visual *`). `WorldView.fills` are the
  flat colour layers.
- `WorldView.graphics` (an `unordered_set<Graphic*>`) is the authoritative list
  of placed decoration; `graphicGrid` misses the scatter, which is why version
  1 found no decoration in this room at all.
- `WorldView.dynamicGraphics` holds `AnimationGraphic` (the client's own effect
  animations) and `HitNumberGraphic`.
- The camera is `offset` / `currOffset` / `goalOffset` / `targetPos`, with
  `shakeMagnitude` / `shakePos` / `shakeDuration` and `flash*` beside it.
- `Visual.type` must be read as its **low byte**; the upper bytes hold junk.
  `Image` gives `sheet` + source rect + anchor; `AnimatedImage` gives a
  `Texture *` and its `Animation`s, each `Frame` a time plus `FrameElement`s
  (sheet, source, size, offset, angle, opacity, blend, flips, anchors).

### 11.6 Sheet numbers are texture handles, and they name a file

There is no reachable pointer to the `TextureManager`, but any `AnimatedImage`
or `Frame` carries a `Texture *`, and that is enough:
`Texture.pvidDesc` is a `PVidDescription` with the pack `name`, the data
version `descid` and one `imageids` entry per page, while `Texture.sheets`
holds the renderer's handle for each page **in page order**. So
`sheet → (pack, page)` → the file on disk, `data/texture/<pack>.<page>.<imageid>.png`
(the same pixels as `<pack>.m0.<page>.png`). Every sprite the client draws can
then be cut out of its page, because a draw call carries the same handle.

### 11.7 The rig carries its own boxes and attach points

`WorldObject.vad` (`VidAnimData`, shared per vid) has one `AnimationData` per
animation, and each carries `boxes[3]` — three channels of `AnimBoxes`
(`time`, `length`, and rectangles), which is where hit, hurt and **shield**
boxes live (`VidAnimData.hasShieldBoxes` says whether the third is used) — and
`point[6]`, channels of `AnimPoint` (`time`, `x`, `y`, `angle`): the authored
places a shot leaves from, with its angle.

### 11.8 A plugin can watch the renderer for one frame

`XDL_DrawTexture` and `XDL_FillRect` are ordinary symbols in `symbols.json`, so
a plugin can hook them with the same `subhook` library SBPE uses for its own
hooks, using a cffi callback as the destination. `subhook_get_trampoline` may
return NULL (as it does for SBPE's own hooks), in which case the original is
reached by removing the hook for the one call and re-installing it. Armed at
the end of `afterUpdate` — which runs from `hook_Clear`, just before the client
draws the world — and removed at the start of `onPresent`, before any plugin
draws its overlay, this yields exactly one frame of the client's own draw
calls: page handle, source rect, destination, rotation, anchor, flip, colour
modulation and blend mode.

### 11.9 What the bundled runtime has

The PyPy that SBPE ships carries `zlib`/`gzip`, Pillow 7 (so `PIL.ImageGrab`
can screenshot the client area on Windows, and pages can be cropped) and
protobuf 3.11 with `bpb_pb2`, so a plugin can read the game's own `.bpb`
description files if it ever needs to.

## 12. Bandolier and shared ammo — September 30 source correction

USER-STATED: Bandolier and Double Bandolier are usable by all shells,
including Fabricator. DECOMPILED `PlayerCharacter::isCompatible` accepts any
shell when the item's `usableby` array is empty (`mvmmoclient.exe.c`, lines
139720–139761). Both item definitions now use that universal case, and the
tooltip displays "Usable by: All shells". Existing bundled loot art remains
`loot-band` and `loot-dband`.

The ammo pool belongs to the shell. DECOMPILED `applyBonus` adds
`STAT_MAXAMMO` (4) to the bonus and `STAT_AMMOMULT` (27) to a multiplier that
starts at 1. `recalculateBonuses` first gathers every equipped item's base
and rolled boosts, then computes:

```text
maximum ammo = max(0, shell base including character boosts + equipment Max Ammo)
               * (1 + equipment Ammo Multiplier)
```

Source locations: `applyBonus`, 139879–139922; multiplier reset, 143717–143718;
final capacity arithmetic, 143843–143845. Bandolier's +1x and Double's +2x
are the previously USER-CONFIRMED item values, giving x2 and x3. The Max Ammo
modifier is COMMUNITY +1 once; its raw value has not been measured from a
live Bandolier description. With a four-ammo shell, stock capacity is 8 or
12; with that modifier it is `(4+1)*2 = 10` or `(4+1)*3 = 15` (DERIVED).
Character ammo boosts, Secondary ammo modifiers and implant bonuses are all
inside the multiplication. The August interpretation of an unmultiplied
flat +3 is superseded: a raw +1 already produces +3 under Double Bandolier.

DECOMPILED gear-change rules, 143930–143953:

- If the multiplier falls, carried ammo becomes integer
  `current * new_multiplier / old_multiplier`, truncating toward zero.
- Increasing capacity grants no ammo outside a hub. Swapping a Secondary
  also preserves the shared pool instead of refilling it.
- Carried ammo is clamped to the new maximum. In a hub, recalculation fills
  the pool to maximum.

DECOMPILED `applyBoost(STAT_AMMO)`, 144559–144566, multiplies pickup gains by
the current multiplier before `modifyAmmo` clamps the pool (138115–138145).
A one-ammo crate therefore adds 2 with Bandolier or 3 with Double (DERIVED).
Weapon recoveries call `modifyAmmo(1, true)` directly (152873 and 156352),
so a recovered Proxy or Kunai refunds exactly one, without multiplication.
`collect_second_ammo` handles crate gains; `restore_second_charge` remains
the direct weapon-refund path.

September 30 implementation: universal item definitions and tooltips,
capacity arithmetic, proportional decreases, no Secondary-swap refill,
and EGY pickup multiplication are updated. Existing ammo-probe expectations
were corrected; no tests were run for this source correction.
