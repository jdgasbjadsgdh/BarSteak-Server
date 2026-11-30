# Toaster (CharacterType 4) and Ancient (6)

USER-REQUESTED 2026-11-13 (relayed by the main session): make the original
client's two shells our server lacked playable. USER-STATED mid-task: "they
shold only be accessible by commands for now". So an admin's `/shell` is the
only way in: no Home bay, no creation screen, no `home.toasterdispenser`.

Labels: **MEASURED** (read from the client's files or a capture),
**DECOMPILED** (Steam Mac 1.14.6 `mvmmoclient`, read-only, `objdump` of a
scratch copy), **WIKI** (community tables in
`BARSTEAK_HANDOFF.md`), **INFERRED** (our choice; no source).

## How to use (2026-11-13, after the user's design change)

USER-STATED (relayed): "make toaster an actual shell not a temporary one.
Remove /back and /shell make the only way to use it makingthe dispenser".

- **`/shell` is gone** (toaster, ancient, back). The only way to a Toaster is a
  **Toaster dispenser**: an admin's `/spawn toaster` (per player, like a chest)
  or Home's own permanent one (the Eschaton/Home session's
  `retail_toaster_station.gd`), both through `_become_toaster(id)`: a Spark
  becomes a Toaster; anyone else is told only a Spark can.
- **The Toaster is a shell like the others**: saved in the profile, kept across
  rooms, rejoins and restarts, stored in and taken from a Home bay (its bay
  shows the `toaster` rig, state 0: it has no slot clip), lost when it falls.
- **Starts at MK I** (USER-CONFIRMED: not maxed), Kick in main, **the Star as
  its secondary** (USER-STATED: "in this version of the server, the toaster's
  special should be its secondary"), the special slot empty and the Teleport in
  its first inventory slot, an implant slot.
- **The Ancient has no way in now**; its description and data stay (a question
  for the user: its own dispenser?).
- Admins: `/set mk N` on a Toaster uses its own lists.

## What the client does (DECOMPILED)

| Where | What |
|---|---|
| `ClientWorld::handleCreatePlayer` 0x1000164c0 | playertype 1 + `charprops.type` 1..6 builds Wildfire / Duskwing / Ironclad / **Toaster** (0x430 bytes) / Fabricator / **Ancient**. Same playertype 1 as every shell. |
| `PlayerCharacter::PlayerCharacter` 0x100022840 | `CharacterLibrary::lookup(type)`; no description = assert in `PlayerCharacter.cc`. Then vid = `desc.vid` (`setStringProperty(PROPERTY_VID 43)`), size = `desc.w/h` (native px). |
| `GameClient::handleDescribeChar` 0x10007be20 | the only filler of CharacterLibrary: server message 17. Our bundled catalogue had 1/2/3/5 only, so the server must send 4 and 6. |
| `Toaster::hitDash` 0x10002c630 | dash uses the SPECIAL (0x300) item with no air-dash limit (the Wildfire needs ground or a charge). |
| `Star::doUse` 0x10004bfc0 (ITEMCLASS_STAR 18) | needs ammo > 0 and a Toaster (dynamic_cast); `doStar(obj_[0]'s DamageGenerator)`, then `modifyAmmo(-1)`. |
| `Toaster::doStar` 0x10002c690 | `setBoolProperty(PROPERTY_INVULNERABLE 31, true)`, vid `toasterstar`, timer 3000 ms. |
| `Toaster::internalUpdate` 0x10002c750 | timer -= dt; each new 100 ms bucket clears its hit set (contact damage re-applies every 100 ms); at 0: INVULNERABLE false, `clearProperty(PROPERTY_DAMAGE 17)`, vid back to `desc.vid`. `hasPlayerDamage` = timer > 0; `getPlayerDamage` = the stored generator: the body hurts what it touches. |
| `Kick::doUse` 0x1000470d0 (ITEMCLASS_KICK 17) | a 3-hit chain on `ANIM_SLASH 17 + combo`; the third hit's DamageGenerator scaled 300 %. The `toaster` clip's attack states are exactly SLASH / SLASH2 / SLASH3 (MEASURED), so the Toaster's main is a Kick. |
| `Ancient::Ancient` 0x1000221f0 | sets its displayname to "Ancient". |
| `Ancient::doDamage` 0x1000223d0 | damage >= HP becomes HP - 1: it never dies of damage. |
| `Ancient::doInput` 0x100022270 | on HOME (input 0x100): `applyBoost(STAT_DEED, val 0 = ZONE_TUTORIAL)` and a world handler, then the normal input (homes only if `desc.canhome`). |
| `Ancient::onDestroy` 0x100022360 | `Player::onDestroy` (not PlayerCharacter's death work) and the description's deathsound. |
| `characterUtil::mk` 0x100067d90 | MK = per stat, how many later columns the value reaches, capped at the list's last index; the lowest. |
| `PlayerCharacter::applyBoostToStat` 0x100027d10 | a boost raises a stat at most to `list[min(level, size-1)]`. |
| `CharacterDescription::SharedCtor` 0x100133480 | defaults: hasspecialslot / hasbodyslot / hasmobslot / canhome true, lockfacingincrouch false, usecharstats true (it gates CharStats counters only: `setItem`, `charStatInc`). |
| `TextureLoader::loadCurrent` 0x10008f650 | resident art = `base` + `ui` + ONE zone pack (LoadPVid replaces the last). |

So the Ancient's **no loot to raise stats, no MK** (WIKI) needs no server
rule: a one-column description makes every boost a no-op and pins MK I in
the client itself.

## What the client has (MEASURED)

- `base`: `toaster` (32 states: idle, crouch, SLASH 1/2/3, HIT, DESTROY_HITPOINTS; maps empty, ally), `toasterstar` (23), `auratoaster`, `auratoasterstar`. `ui`: `ui.porttoaster`. `home`: `home.toasterdispenser` (unused: commands only).
- `tutorial` pack: `tutorial.ancient` (38 states; maps repeater, krepeater, arblast, ally, empty; its named `repeater`/`krepeater` states mirror the Wildfire rig's exactly) and `tutorial.ancientdead`. No other Ancient clip, aura or portrait exists.
- Sounds: `client/data/sfx/pc/toaster/{jump,hit,death,kick,star,clone}.ogg`, `sfx/pc/ancient/{jump,hit,death,krepeater,repeater,throw,fragx}.ogg`.
- The live catalogue (232 items) has no Toaster or Ancient gear.

## What we send

`ExtraShells` (`native/src/extra_shells.{h,cpp}`) holds the data and rules;
`StarBreakServer.register_character_description` adds a description to the
login set; `retail_game.gd` installs both at start and runs `/shell`.

### Toaster (type 4)

| Field | Value | Source |
|---|---|---|
| vid / auravid / portraitvid | `toaster` / `auratoaster` / `ui.porttoaster` | MEASURED clips |
| w x h | 26 x 28 | INFERRED: idle art 22.5 x 15 logical px; the Duskwing's 22.5 x 33 is 26 x 62 |
| HP (+2 a slot) | 50 60 70 80 90 (100); slots 5 5 5 5 (5) | MEASURED (live window: the boxes' slots); column V INFERRED |
| ammo (+1) | 2 3 3 4 4 (5); slots 1 0 1 0 (1) | MEASURED (no box at II and IV); column V INFERRED |
| damage bonus (+2 %) | 0 10 20 30 40 50 %; slots (5) | MK I MEASURED; slots INFERRED (every shell's 5) |
| armor (+1) | 0 3 6 9 12 15; slots (3) | MK I MEASURED; slots INFERRED |
| speed (+1; wire +50) | 40 45 50 55 60 65 (wire 90..115); slots (5) | MK I MEASURED; slots INFERRED |
| jump (+1; wire +150) | 45 50 55 60 65 70 (wire 195..220); slots (5) | MK I MEASURED; slots INFERRED |
| crit chance (+0.25 %) | 2 3.25 4.5 5.75 7 8.25 % (wire 200..825); slots (5) | MK I MEASURED; slots INFERRED |
| crit damage (+0.2 x) | 3.0 3.6 4.2 4.8 5.4 6.0 x (wire 300..600); slots (3) | MK I MEASURED; slots INFERRED |
| slots | main 1, second 1, implant 0/1 (a new Toaster starts with its slot unlocked), inventory 8; special/body/mobility on | INFERRED (defaults); the unlocked slot DECIDED 2026-11-13 |
| sounds | `pc.toaster.jump/hit/death` | MEASURED files |
| kit | **Kick** (10601, KICK 17, main) 20-30 a hit (third 60-90); **Star** (10602, STAR 18, special) 10-15 a touch | classes DECOMPILED; damage INFERRED |

**The live window (USER-PROVIDED screenshots, 2026-11-13).** An MK I Toaster
wearing Ultrites: the Character window and the Status window. DECOMPILED Mac
1.14.6, how to read them:
- `ProgressWindow::draw` 0x1000c5440 passes each **base** stat
  (CharacterProperties, no gear) and the description's list to
  `StatLine::setValue` 0x1000cc8b0.
- The number is the value: speed - 50, jump - 150, crit and crit x / 100.0
  (`StatLine::valToText` 0x1000cc9d0).
- Column i holds `(list[i+1] - list[i]) / step` pips, filled by
  `(value - list[i]) / step`; steps HP 2, ammo 1, damage 2, armor 1, speed 1,
  jump 1, crit 25, crit x 20 (`StatLine::StatLine`); a 0-pip box is not drawn
  (`StatBar::draw` 0x1000cc320).

Read: HP 90, columns I-IV full with 5 pips each, V empty -> 50 60 70 80 90.
Ammo 4, columns I and III one pip and full, II and IV not drawn, V empty ->
2 3 3 4 4. Damage 0, armor 0, speed 40, jump 45, crit 2, crit x 3, every box
empty -> those are MK I. The Status window (armor 10, speed 50, jump 55,
damage +20 %, crit 8 %, crit 4 x) is exactly that plus Ultrites' live boosts
(item 309: armor/jump/speed +10, damage +20 %, crit +6 %, crit damage +1 x),
which confirms the reading.

**Slots per mark** (USER, relayed 2026-11-13: "u can see based on how many
slots it has for stats"). Each box is one mark; its pips are that mark's boost
slots, each worth the fixed step (BARSTEAK_HANDOFF.md §12; the
client's steps above). Our four shells follow that rule exactly: every live
description's per-mark rise is a whole number of slots, the same in every mark
(player_stats.gd: e.g. Wildfire armor 4 slots = +4, Ironclad speed and jump 4
slots = +4, Duskwing crit 6 slots = +1.5 %). In the screenshot:
- **visible**: HP 5 slots in I-IV (the dividers over the green fill); ammo 1,
  0, 1, 0 (one-pip fills at I and III, no box at II and IV); V of both is an
  empty box (>= 1 slot);
- **not visible**: the 30 boxes of damage, armor, speed, jump, crit and crit x
  are all empty, and an empty box's dividers are dark on dark. A shear-corrected
  pixel profile along each box finds the HP boxes' 5 slots and no periodic
  divider pattern in any empty one. They show only that every mark has >= 1
  slot.

So HP and ammo are slot-measured (and match the lists already used); the other
six keep MK I from the window and INFERRED whole-slot counts, uniform per mark
like every live shell: damage 5 (every shell has 5), armor 3, speed 5, jump 5,
crit 5, crit damage 3. A screenshot with one boost in each of those rows, or a
higher-MK Toaster, would show their slots. Size and gear damage remain guesses.

### Ancient (type 6)

| Field | Value | Source |
|---|---|---|
| vid | `tutorial.ancient` | INFERRED (the only Ancient clip) |
| w x h | 30 x 70 | INFERRED: idle art 28 x 37 logical, the Wildfire's 38 tall is 70 |
| HP / ammo / armor | 1000 / 10 / 0 (one column) | WIKI |
| speed / jump | 28 / 24 (wire 78 / 174) | WIKI |
| damage / crit / crit damage | 0 % / 0 % / 1.0 x (wire 100) | WIKI |
| slots | main 1, second 1, implant 0, inventory 8; no special, body or mobility | WIKI ("only Main and Second") |
| sounds | `pc.ancient.jump/hit/death` | MEASURED files |
| kit | **Ancient Gun** (10611, GUN 3): `krepeater` 14 x 14, 300-500, speed 300, lifetime 256, angle 24, aaid/imagemap `krepeater`, `pc.ancient.krepeater`; **Ancient Grenade** (10612, GRENADE 5): `frag` -> `fragx` 50 x 50, 4000-8000, `pc.ancient.throw` / `pc.ancient.fragx` | damage WIKI; the gun's speed/lifetime are the live Kantikoy Repeater's (type 31) exactly; the grenade's shape is the live Improved Frag's (type 38); art from `base` |

### The rules on our side

- `/shell` sets the active shell aside in `_simulator.extra_shell_aside` (once;
  switching Toaster <-> Ancient keeps the original), `/shell back` restores it
  -- also from the Spark a fallen Toaster becomes; refused once the player has
  made or taken another shell.
- A bay press as a Toaster or Ancient is refused and the unchanged avatar is
  re-issued (`_settle_bay_presses`): commands only.
- Commands that run through the Godot model (`retail_commands.gd`), which only
  knows 1/2/3/5, may not change a Toaster's or Ancient's shell (`/set mk`,
  boosts, cosmetics); health, account and travel commands still work.
  `/reset` and `/loadcode` replace the whole character and drop the aside.
- Drops that depend on MK use `ExtraShells.mark` (the client's own rule).
- Hits: nothing type-specific. The client predicts its own damage (Kick,
  Star contact, gun, grenade) and the state replies carry it; `_state`
  credits it like any shell's.

## Implants on the Toaster (2026-11-13, after the first deploy)

USER-REPORTED (relayed): "shell should be able to use ultrites / i mean
toaster" and "the stats are not showing up int he stat menu" (a screenshot of
the Toaster's Character window: HP 50, ammo 2, damage 0, armor 0, speed 40,
jump 45, crit 2, crit x 3, every box empty, ammo boxes at I, III and V only).

- **Why no implant:** a fresh Toaster had `impslots 0`, so the client refused
  every implant. Nothing else blocks one: the live implants have no `usableby`
  (all 13: any shell), the server's `modify_inventory` only moves items, and
  the Toaster's `impslots_ {0, 1}` lets the live Implant Slot item (type 51,
  STAT_IMPSLOT level 1) unlock it (`PlayerCharacter::applyBoostToStat` caps it
  at `impslots_[1]` = 1). **Fix (DECIDED):** `/shell toaster` and the
  dispenser now make a Toaster with its implant slot unlocked, as every shell
  of the user's own profile has, and as the retail Toaster of the screenshots
  wore Ultrites. Superior implants are implants too (no `usableby`). The
  Ancient keeps none (`impslots_ {0}`; wiki: only Main and Second). A Home
  station shell still starts without one (the Implant Slot item unlocks it).
  A Toaster saved before this still has `impslots 0`: the Implant Slot item
  in Eschaton's perf chest unlocks it, or a new `/shell toaster`.
- **Gear bonuses are the client's, for every shell:** the server keeps the
  base stats and the items (CharacterProperties); the client adds each worn
  item's boosts itself (`PlayerCharacter::recalculateBonuses`) and its Status
  window shows the total, which is how the retail Status window read
  base + Ultrites exactly. Nothing per shell type is needed on our side.
- **The Character window is not broken:** it shows the base stats and the
  boost progress, never gear (`ProgressWindow::draw` 0x1000c5440 passes the
  CharacterProperties values). A new Toaster is MK I with no boosts, so the
  values are its MK I base and every box is empty, with ammo boxes only where
  a mark adds ammo (I, III, V). That is what the retail window shows for an
  MK I Toaster's untouched rows. A Wildfire looks full only because the user's
  own profile shells are MK VI; a new shell from the Home station is MK I with
  empty boxes too. Boosts the Toaster picks up fill its boxes (its lists have
  six columns). If Toasters should start maxed like the profile shells, that
  is a choice for the user (not made here).
- **Test:** `extra_shells_wire_check.py` now also checks the implant slot,
  `/give ultrites` (one Ultrites dropped), the client's equip report at 0x600
  kept across a room trip with impslots 1 and the base stats unchanged:
  port 53275, **PASS 31/31**. (Two harness fixes in it: sends serialized, since
  the test thread and the client thread shared one RC4 stream and once
  interleaved a frame; the dummy prediction restarts on each new world.)
  Not run in the real client.

## Live reports after the deploy (2026-11-13, round 3)

USER-REPORTED (relayed): "when ur a toaster the game thinks ur a spark", "it
seems that th etoaster thinks it is always mk6. even when it is mk1", "sparks
cant use the toaster dispenser", "let toaster use ALL mobility and body",
"also doesnt the toaster have a telporting ability? also add in icons for the
toasters main and secondary and speical", "shouldnt the toaster have attack
sounds?".

- **"Thinks it's a Spark" -- the client modules (FIXED, needs the client
  packages).** Each module decides "in a shell" by the player's vtable
  (`is_shell`), and listed only PlayerCharacter, Wildfire, Duskwing, Ironclad
  and Fabricator. A Toaster (and the Ancient) failed it, so the module sent no
  kit reports (MT128/129/132: its boosts, pickups and gear were never saved and
  every CreatePlayer reset them), gave no safe-room refill and answered /hurt
  with "A Spark takes no damage." Added, all MEASURED from each build:
  Mac `native/client/retail_menu.cpp` 0x1001e4e00 / 0x1001e4040 (vtable for
  Toaster / Ancient + 0x10); Windows `barsteak_client.cpp` 0x68db68 / 0x68d6c8
  (`_ZTV7Toaster` 0x68db60, `_ZTV7Ancient` 0x68d6c0, + 8, from the exe's
  symbols); web `inject.js` 18360 / 16452 (found from the typeinfo names
  `7Toaster` / `7Ancient` in the web client's memory image, the same search
  that gives the five known addresses exactly). Both modules compile; the JS
  parses. **Ships only with new Mac/Windows packages and the web extension.**
- **"Always MK6" -- the server's MK is right.** `_mark_of` uses
  `ExtraShells.mark` (the client's own characterUtil::mk) on the Toaster's
  saved stats: the wire check gets the MK I super stat (10301) for a fresh
  Toaster and the MK III one (10303) after a kit report at MK III stats. The
  disagreement came from the missing kit reports above (the client's boosts and
  Super Stats were never saved, so client and server differed after every
  room). Note: Eschaton's automatic perf chest holds six Super Stats, which
  take any shell, the Toaster too, to MK VI client-side on pickup.
- **All body and mobility items (DONE, server).** `ExtraShells.install` adds
  the Toaster to the `usableby` of every body (0x400) and mobility (0x500)
  item that names shells -- live, Superior and this simulator's -- through the
  new `StarBreakServer.replace_item_description` (login set, before any
  client). The client refuses an item whose `usableby` lacks the shell
  (`PlayerCharacter::canApply`); Booster (Gliders, Boosters) and PetCreator
  (Blockers) cast to no shell class (DECOMPILED), so they work on a Toaster
  as on their own shells. Not run in the real client.
- **Teleport (DONE, INFERRED item).** No Toaster method teleports;
  `Toaster::hitDash` sends dash input to its special. The client's
  TeleportThrow class (ITEMCLASS 15, used by no live item; DECOMPILED
  0x10004c110 / 0x10004c550) is a dash-triggered teleport: a dash
  (left/right/up) throws a `teleportthrow` beacon (235/305/270 degrees) and
  the thrower is moved to it when it ends; client-side, no ammo, no animation.
  New item **Teleport** (10603, special, Toaster only, beacon 34 x 34 from the
  clip, speed 240 / lifetime 400 from the Duskwing's Acrotic Warp), in a new
  Toaster's first inventory slot to swap with the Star. Our server takes the
  client's positions, so nothing snaps it back. Not run in the real client.
- **Attack sounds (DONE, server-sent).** The client has
  `pc.toaster.{kick,star,jump,hit,death,clone}.ogg`, but no path plays a Kick's
  or a Star's (DECOMPILED: only Boomerang, Dash, Flail and Hammer call
  `Action::setSound`; Kick, SimpleWeapon and Star never do; jump, hit and death
  come from the description, set). The server now plays `pc.toaster.kick` to
  the room when a Toaster's reported state enters a SLASH state (the `toaster`
  clip's states 4-22, `toasterstar`'s 2-19, MEASURED) and `pc.toaster.star` as
  it turns `toasterstar` (`ExtraShells.attack_sound`, `_toaster_sound`). The
  player hears it one round trip late. `clone` has no use we can find.
- **Icons: no art exists (MEASURED; since made from client art, see "Icons from client art").** None of the client's 36 packs has a loot
  or icon clip for the Kick, the Star or the Teleport (the item icon is the
  description's `lootvid`). Not made: the art rules need the user's word.
  Options: client art that is not an icon (`teleportthrow`, `toaster`,
  `auratoasterstar`) or new art.
- **"Sparks can't use the dispenser": not reproduced.** The client admits
  Sparks (`requiredplayertype` is a mask against `playerType()`, Spark 2,
  shell 1: DECOMPILED `Spark::hitInteract` 0x100054d00), and the wire check's
  Spark (a bay-stored shell) manifests. Reading the live server log was not
  allowed from this session; its `RETAIL_TOASTER_DISPENSER refused` / `used`
  lines (with the reason) would show what the live Spark hit.
- **Test:** `extra_shells_wire_check.py` 53280: **PASS 41/41** (adds the kick and
  star sounds, the MK I / MK III super stats, every body and mobility
  description naming the Toaster, one of each shell's in the check, Plating and
  Valenki worn with Ultrites across a trip, the Teleport's description and
  place in the kit).

## Round 4: a permanent shell (2026-11-13)

- **"Already MK 6" (FOUND, FIXED).** It is our `/set mk` ("You are already MK
  %s.", `admin_commands.gd`). The command model knew only types 1/2/3/5, so it
  read a Toaster as a Wildfire, and the player's stored MK VI Wildfire (in a
  bay, as every Spark who used a dispenser has) then filled that same
  "Wildfire" slot: MK VI. Now `/set mk` on a Toaster runs on its own lists
  (`ExtraShells.set_mark`, `retail_commands.gd _extra_shell_mark`), and
  `retail_character.gd TYPES` names type 4 so a Toaster is never read as a
  Wildfire.
- **"Stats reset when you switch rooms"** was the client module's missing
  Toaster vtable (round 3: no kit reports reached the server). The server
  keeps whatever the client reports: the wire check's HP 60, Ultrites, Plating
  and Valenki survive two trips, a bay swap out and back, a rejoin and a
  server restart.
- **"Sparks can't use the dispenser" (FOUND, FIXED).** A Spark is usually
  someone just back from Home, standing on Eschaton's "Enter Home" door (a
  type-12 target, 896-944 x 1920-2000). A dispenser spawned there overlapped
  the door and the door won the press: the Spark went Home (MEASURED: the
  first run of the new check, RETAIL_TRAVEL home right after the press).
  `/spawn toaster` now takes the nearest floor beside the admin (0, then
  +-96 px steps to +-384) whose box overlaps no other press target.
- **The hat stand** refused a Toaster as a Spark too (`HatShop.combat_shell`
  listed 1/2/3/5): it now counts 4 and 6; a hat's own `usableby` still decides.
- **The Star as a secondary**: `PlayerCharacter::doSec` (0x100028730) uses the
  0x200 item with input 0x40, and `Star::doUse` ignores the input, so the Star
  is a secondary item (`slot` 0x200) and fires from the secondary key. The
  **Teleport cannot be a secondary**: `TeleportThrow::doUse` acts only on the
  dash bits (0x400/0x800/0x1000), which only `Toaster::hitDash` passes, to the
  special slot. So it stays a special the player may equip (the special slot
  starts empty).
- **Home's dispenser**: the Eschaton/Home session calls `_become_toaster(id)`
  from its permanent station (never used up).
- **Profiles from the `/shell` era** (deploy of 22:03) may still hold
  `_simulator.extra_shell_aside`, and with `/shell back` gone it would be
  unreachable (an Ancient would be stuck). `retail_game.gd
  _retire_shell_aside` runs on each trip, before `enter_world`: when the
  active shell is a Spark, Toaster or Ancient, the aside comes back as the
  active shell (as `/shell back` did); otherwise it goes into the first free
  bay, and if no bay is free nothing changes (the aside stays, never lost).
  Profiles without an aside are untouched. **Test (MEASURED):** a crafted
  legacy profile, Ancient active with a Wildfire aside: after one `/home`
  the player is the Wildfire (type 1, its eight items, playertype 1), log
  `RETAIL_SHELL_ASIDE_RETIRED 2 active=6 aside=1 to=active`.
- **Test:** `extra_shells_wire_check.py` rewritten for the new flow, port
  53292: **PASS 40/40** -- /shell unknown; a Spark (shell stored in a bay) at
  a /spawn toaster dispenser; Kick / Star (secondary) / Teleport (inventory),
  MK I, implant slot; dummy credits; kick and star sounds; MK I and MK III
  super stats, `/set mk 1` "already MK I", `/set mk 3` to the MK III column,
  "already MK III", `/set mk 7` refused; every body and mobility item names the
  Toaster; HP 60 + Ultrites + Plating + Valenki across two trips, the bay
  (showing the toaster rig) and back, a rejoin and a server restart; no script
  errors. (Its harness now applies vid modifies, as the bay's figure changes
  its vid in place.)

## Icons from client art (2026-11-13, after the 22:57 deploy)

USER-CHOSEN 2026-11-13 (relayed): "Reuse client art". The Kick, Star and
Teleport descriptions now name `lootvid` `loot-toaster-kick`, `-star` and
`-teleport` (`ExtraShells` gear). These are new clips made from stock frames
of the base pack, chosen and measured with `research/tools/bpb_render.py`:

| Icon | Stock clip, state, frame | Frame (logical px) | Scale | Icon (logical px) |
| --- | --- | --- | --- | --- |
| Kick | `toaster` 4 (param 17, SLASH 1), frame 1 (66 ms): leg out in its green arc | 42.5 x 22.0 | 0.75 | 32.0 x 17.0 |
| Star | `toasterstar` 0, frame 2 (132 ms): the orb in its green ring | 56.2 x 42.8 | 0.55 | 31.0 x 23.0 |
| Teleport | `teleportthrow` 0, frame 0: the beacon | 33.8 x 32.5 | 0.8 | 27.5 x 26.5 |

- **Framed like the stock icons (MEASURED, all 291 `loot-*` clips):** one
  state (flags 1, 66 ms, as `loot-awarp`), one frame, one part, the sprite
  centered on the origin. The stock main-weapon icons are 22-35 logical px
  wide, and the Duskwing's Acrotic Warp `loot-awarp` is 25.9 x 24.9. The
  scales are chosen to land in that range (INFERRED fit; no Toaster icon
  ever existed to measure).
- **How they are made:** each frame is drawn whole (every part, with its
  offsets, angles, scales and alpha; none of these frames uses a blend mode,
  MEASURED field 13) at atlas resolution, trimmed, then area-scaled in
  premultiplied alpha into one sprite. The sprites go into
  `game/assets/texture/toaster_icons.m.bpb` + `toaster_icons.m0.0.png`,
  written by `research/tools/client_addons/build_toaster_icons.py`.
- **Comparison:** `research/artifacts/toaster-icons/icons-vs-stock.png` shows
  the three icons beside `loot-shotgun`, `loot-sledge`, `loot-dancer3`,
  `loot-awarp`, `loot-nbow` and `loot-frag` at the same scale.
- **Shipping:** they are `build_superior_base.FOREIGN` clips (both forms), so
  every add-on carries them:
  - the desktop overlay (Mac and Windows packages, any `base`, modded
    included): sprites 375-377 of the overlay page;
  - the patched `base` that `deploy.sh` serves the web client: `.d` sprites
    4513-4515 on base.1, `.m` the same on base.m0.3; ~8k px, which fit next
    to the Ancient.
  - MEASURED from the built files: each clip resolves to the icon pack's
    exact pixels and offsets in all three.
- **Checks:**
  - `verify_superior_base` PASS and `verify_addon_overlay` PASS (including
    the C++ merge = Python on the stock, minimal, edited and short packs).
  - `superior_addon_parse_verify.gd` 32/32 with the game's own BPB reader
    (now expects stock + 14 clips and checks the three icons' pixels).
  - `extra_shells_wire_check` 41/41: the descriptions carry the three
    lootvids.
- **Without the add-on** a client lacks these clips. It shows an empty cell
  where worn and a cyan box as loot (MEASURED for a missing loot clip,
  SUPERIOR_IMPLANTS.md test B). Before this change there was no icon at all.
  The web client gets the icons with the next server deploy (the add-on is
  served from `/play/`, `Cache-Control: no-cache`); desktop players get them
  with the next client package.
- **Not yet seen on a real client.** The user's StarBreak (`mvmmoclient`) was
  running, so no test client was launched (the launch rule). Still to check
  on the Mac test app, on Windows and on the web: a Toaster's inventory and
  equipped cells.

## The Toaster dispenser (/spawn toaster)

USER-REQUESTED 2026-11-13 (relayed): "can u make a command that spawns a shell
creation thingy (like teh shell creator in the home) for everyone, that turns
them into a toaster if they are a spark? make it like a chest so tha tif they
leave and come back it dissapears".

- **Who:** admins (`RetailSocial.command_denied`; a semi-admin's `/spawn` is
  `chest` only). Listed in the admin `/help`.
- **Where:** on the floor under the admin (`MissionChest.find_floor`, as
  `/spawn chest`).
- **Per player, like a chest:** each client playing in the room is sent its
  own copy once (two objects created in that client's world alone: the art row
  and an invisible interact box), and so is one that first arrives while the
  room lasts. `_travel` makes a new proxy per arrival, so a player who leaves
  and comes back is not sent another and the old one's press target is gone.
  Only holders can press it (`record.targets` entry with `only`).
- **What it does:** a Spark that presses it becomes a Toaster with the
  `/shell toaster` kit (`ExtraShells.manifest`: Kick + Star, full health, a
  fallen shell's revive record cleared, nothing set aside). Anyone else is told
  "Only a Spark can become a Toaster here." and nothing changes.
- **DECIDED: one use per player.** A successful use destroys that player's copy
  (and its target), as a chest gives each player one copy; a refused press
  does not use it up.
- **Interaction (DECOMPILED):** the Home creation screens' CHARACTER interact
  (type 2, `chartype 4`, `requiredplayertype 2`). `CharInteractElement::create`
  0x1000a5430 takes the name and blurb from the client's own `charData_`
  (0x1001eb460), which has a Toaster entry: "Toaster" / "A strange shell that
  despite its small size excels in martial arts." (MEASURED), and adds its own
  "You must be a Spark" line for anyone else.
- **Art:** per client, since round 6 (next section): the add-on's
  `toasterspawner` for a client whose module reports it, else a stock clip
  (the Home pack's `home.toasterdispenser` in Home, the base pack's `toaster`
  elsewhere). Before round 6 it was `home.toasterdispenser` in Home and an
  overlay-only copy `toasterdispenser` elsewhere, which no published add-on
  carried: invisible outside Home (USER-REPORTED 2026-11-13).
- **Box:** 64 x 78 logical px over the tank (INFERRED from the art's bounds;
  the Home screens use 64 x 96 for 73 x 80 art).
- **Lifetime:** with the room's record, as the room's chests.
- **Tests (2026-11-13):** `research/tools/wire/toaster_dispenser_wire_check.py ROOT OUT [PORT]`
  (the real server, two synthetic clients, `--admins=Ann`), port 53261: **PASS 28/28** (re-run
  after the implant change, port 53277: 28/28) --
  Bea stores her shell in a Home bay (a Spark) and comes back; her `/spawn toaster` is an
  unknown command; Ann's sends each of them their own art row (`toasterdispenser`, state 0
  looping, 990 ms) and box (type 2, chartype 4, requiredplayertype 2, 64 x 78); Ann (a
  Wildfire) is told only a Spark can, no CreatePlayer; Bea becomes a Toaster (Kick + Star,
  full health), her copy is destroyed, Ann keeps hers, a second press does nothing; Ann
  goes Home, becomes a Spark, comes back: nothing re-sent and her press there does nothing;
  in her Home the copy is `home.toasterdispenser` and she becomes a Toaster; no script
  errors. Regressions after it: `extra_shells_wire_check` 27/27 (53262),
  `shell_switch_wire_check` PASS (53263). Add-ons: `verify_superior_base` PASS (the patch
  byte-identical to the Ancient-only build); `build_addon_overlay` 375 sprites on one
  1024 x 1024 page, 12 clips, `verify_addon_overlay` PASS (C++ merge on stock, modded,
  edited and short packs). Not run in the real client.

## Round 6: the Toaster spawner (2026-11-13, after the 22:57 deploy)

USER-REPORTED (relayed): "toaster spawner cant be interacted with as a spark.
also the spawner is invisible. make a spawner based on the textures for the
other spawners in the home."

### Its art: the Home shell dispensers' tube (MEASURED, built from their pixels)

- The Home pack's five shell dispensers (`home.soldierdispenser`,
  `-assassin-`, `-heavy-`, `-fabricator-`, `-random-`) share one frame: one
  state (flags 1, 990 ms, 15 frames), seven parts a frame, 141.6 x 120.3
  logical px. They are all the same sprites except the tube front (120 x 191
  px), which has the shell's silhouette baked in. `home.toasterdispenser` is a
  different, shorter tube (134 x 77).
- `toasterspawner` is `home.soldierdispenser` frame for frame (141.6 x 120.4),
  with a new tube front (`research/tools/client_addons/build_toaster_spawner.py`):
  - the empty tube: per pixel, the brightest of the five fronts, plus one
    speck where all five have a silhouette, filled down its columns;
  - the Toaster silhouette: the original artist's, lifted from
    `home.toasterdispenser`'s front, drawn at 2x in the silhouettes' own colour,
    standing on their floor (row 179) and centered (x 60).
- The stock silhouettes are at world scale (the soldier's 78 px = 39 logical px).
  At that scale the Toaster's would be 30 px, an unreadable blob, so the 2x is
  a readability choice (INFERRED).
- Two of its sprites are stored at the size the clip draws them: the base (73,
  at 33 x 28 %) and the crown (32, at 26 x 24 %). The glow (55, a soft
  gradient) is stored at half size and drawn at 446 x 200 %. That is 64k px
  instead of 160k, so it fits the web's patched `base.1` too (170k px free
  there). The frame bounds match within the glow's 1 px.
- Picture: `research/artifacts/toaster-icons/spawner-vs-home.png` (soldier,
  heavy, `toasterspawner`, the stock short Toaster tube).
- It ships as a `build_superior_base.FOREIGN` clip in both forms: the desktop
  overlay (Mac and Windows, any `base`, modded included) and the web's patched
  `base`. It replaces the overlay-only `toasterdispenser`.

### Which art each client gets (ExtraShells::dispenser_art)

- Report 136 (the module's PlayerText) now ends with ` addon-clips=<name>,...`:
  the clips the module's overlay actually added to the installed pack
  (`addon_overlay.h` `Merged::names`, `clips_word`; Mac `retail_menu.cpp`,
  Windows `barsteak_client.cpp`). The web extension reports the add-on's
  `clips.txt` once both its files came from the add-on (`inject.js`
  `addonClipsWord`; `build_superior_base.py` writes `clips.txt`, `deploy.sh`
  ships it).
- The server keeps up to 1024 characters of the report (was 120).
- Each copy of a /spawn toaster dispenser is that client's own, so each gets
  its own art (`_offer_dispensers`, logged `sent #n to id art=<addon|home|stock> <vid>`):
  - `toasterspawner` when the report lists it;
  - in Home, the Home pack's `home.toasterdispenser`;
  - elsewhere the base pack's `toaster`: the shell itself, standing idle (state 0,
    528 ms). Base is loaded in every room, so every client draws it.
- Every client published before this (no ` addon-clips=` in its report) gets
  the stock art: visible right away, with no client update.

### Pressing it as a Spark

- **What the client needs:** the press object the dispenser has always had:
  `interact 1`, `draw false`, its box (`wmp`/`hmp`), and the CHARACTER
  `interactdescription` (type 2, chartype 4, requiredplayertype 2). DECOMPILED:
  `Spark::hitInteract` 0x100054d00 tests `requiredplayertype` as a mask
  against `playerType()` (Spark 2), so a Spark may use it.
- The server judges the press itself (`_resolve_press`: the client's
  interaction pose, MT133, then the press in MT14), whatever the client draws.
- **The user's case, reproduced and passing locally:** a shell lost in
  eff_run@boss (RETAIL_SHELL_LOST), `/spawn toaster` there, the press: "sent #1
  to 2", "used #1 by 2", a Toaster.
- The live log has no "used" or "refused" line at all. Asked main for the
  "sent"/press lines to find where the live presses went. Not yet answered.

### Home's station

The Home station (`retail_toaster_station.gd`, the Eschaton/Home session's,
built only with BARSTEAK_HOME_WING=1) still draws `home.toasterdispenser`.
Home is per player, so it can take the same per-client choice: the publish
block sets the station's `vid`/`animprops` from
`ExtraShells.dispenser_art(server.get_module_info(<Home's player>), true)`.
Proposed to that session, not done here.

### Tests (2026-11-13)

- `toaster_dispenser_wire_check.py` 53322: **PASS 37/37**. It adds:
  - Ann's module reports the add-on, so her copy is `toasterspawner` (990 ms);
  - Bea reports none, so hers is `toaster` (state 0, 528 ms), and Bea, a Spark,
    presses that copy and becomes a Toaster;
  - the log names each art;
  - in Home, Ann gets `toasterspawner` and Cal (no add-on) gets
    `home.toasterdispenser`;
  - Ann loses her shell in eff_run@boss, spawns one there, presses it as that
    Spark and becomes a Toaster.
- `extra_shells_wire_check` 41/41 (53323).
- Add-ons: `verify_superior_base` PASS, `verify_addon_overlay` PASS (C++ merge
  = Python), `superior_addon_parse_verify.gd` 34/34 (+15 clips,
  `toasterspawner` one state / 15 frames). The modules pass syntax checks
  (clang++ Mac, i686 mingw Windows), and so does `inject.js` (JavaScriptCore).
- Real client (MEASURED, 2026-11-13, no user StarBreak running at either
  launch): `research/tools/wire/toaster_spawner_real_client.py`
  (`ui-scripts/mp-toaster-spawner.txt`). The prepared test client joined
  through Multiplayer, ran /map eff_run@boss and /hurt 99999 (RETAIL_SHELL_LOST
  2), then /spawn toaster.
  - **With the add-on:** the module reported its 15 clips (" addon-clips=...")
    and the server sent `art=addon toasterspawner`. The client draws it: the
    tall tube with the Toaster silhouette, the Spark in front of it
    (`builds/verification/toaster-spawner-real-client/addon-*/client/captures/06-after.png`).
  - **Without (BARSTEAK_CLIENT_ADDONS=0):** no clips reported, so the server
    sent `art=stock toaster`, and the client draws the base pack's Toaster
    standing there (`stock-*/.../06-after.png`). So a client with no update
    sees it now.
  - **The press: not yet shown in the real client.** After a shell is lost the
    client shows its death summary, and the first [A] closes it ("[A] Exit"):
    in both runs that press used nothing. The rerun with more presses was
    refused because the user's Steam StarBreak was running (the launch rule).
  - INFERRED, for the live reports: until now the art never drew outside Home,
    and a Spark floats. A player hovering above the 78 px box, or looking for
    an invisible spawner, pressed nowhere near it. That fits "no used or
    refused line".
- **The live log (main, 22:57-23:00 UTC, player 2):**
  - Copies #2-#5 were all "sent" to 2 while 2 was a Spark, and no line
    followed.
  - The module was a dev build from 16:40 local: no add-on, no Toaster vtables.
  - A press that finds no target is silent on this server, so that log cannot
    tell a press that never came from one that missed the box.
  - Now `_note_dispenser_miss` logs `RETAIL_TOASTER_DISPENSER missed #n by id
    body=<where it stood> box=<the copy's box> went=<target or -1>
    spark=<bool>` for every press by a holder of a copy that does not go to it
    (`toaster_dispenser_wire_check` 38/38 checks it).
- **The press box for /spawn toaster copies is now 64 x 96** (`spawner_box`,
  the tall tube's body; the Home screens' box too); it was 64 x 78. The Home
  station keeps `box` 64 x 78 (its short tube; `home_wing_wire_check`).
  `toaster_dispenser_wire_check` 53332: **37/37** with it, `extra_shells` 41/41,
  `shell_switch` 28/28; boot clean.

## Round 7: the perf chest and the special (2026-11-13, after the 23:53 UTC deploy)

USER-REPORTED (relayed): "when I try to spawn a perf chest as a toaster it says
I must be on a shell" and "I didnt spawn with teh special".

- **The refusal (FOUND):**
  - `admin_commands.gd _preset_chest` accepted only Wildfire, Duskwing,
    Ironclad and Fabricator ("Equip a shell first (...)").
  - The server's per-player kit (`retail_game.gd _preset_items`, which both
    `/spawn chest perf` and Eschaton's permanent perf chest use) had no
    Toaster gear.
  - Now a Toaster passes, and its chest is filled per player.
- **What a Toaster's perf chest holds (DECIDED, as main relayed):**
  - its own gear, `ExtraShells.perf_gear` (C++): Kick, Star and Teleport,
    each with one tier;
  - every body, mobility and implant piece of the four shells' perf kits, at
    their preset rolls, without duplicates. The Toaster can wear them all
    (`install` widens their usableby);
  - as for every shell: 6 Super Stats, an Implant Slot and 5 of each key.
  - MEASURED (wire check): 10601-10603 plus 145, 205, 206, 246, 255, 256,
    266, 274 and 309 (Ultrites), and 51 (the Implant Slot).
- **The special:** a new Toaster (`ExtraShells.starter`, both the dispensers
  and the Home station) starts with the Teleport equipped at 0x300, the slot
  `Toaster::hitDash` uses; it used to start in the first inventory slot. The
  Star stays the secondary. Toasters already saved keep the layout they have.
- **Other shell lists (searched GDScript and native):**
  - Already counting the Toaster: HatShop `combat_shell`, the Santa stand
    (`retail_character.gd TYPES`), the server's MK (`_mark_of`), and the client
    modules' `is_shell`.
  - Spark checks compare against type 0, so a Toaster is a shell there.
  - Left on purpose: Home's four creation screens (`STATION_TYPES`, the stock
    stations; the Toaster has its own) and the Godot single-player tables
    (`COMBAT_SHELLS`, `shell_station.gd`, `compact_save.gd`).
- **Tests:**
  - `extra_shells_wire_check` 53352: **44/44**. The kit is (10603, 768), and
    `/spawn chest perf` as a Toaster spawns a chest with Kick, Star, Teleport
    and the shared gear (`RETAIL_CHEST eschaton items=47`).
  - `toaster_dispenser_wire_check` 38/38 (the kit at 768).
  - `shell_switch_wire_check` 28/28.
  - Boot clean.

## Round 8: hats (2026-11-13)

USER-REQUESTED (relayed): "create art for the toaster shell having hats. make
the hats smaller to accomodate his head, and decide which ones might not work
(like helmets wont work for example) the santa hat must work though".

### How a hat draws (MEASURED, base pack; INFERRED the client's use)

- A hat is a character map (`ImageMapDescription`) of the shell's own clip,
  named for the hat's `imagemap` (`xmas`, `beret1` ...).
- The four shells' rigs have a hat part (seven head views, each a Spriter
  placeholder sprite) that the hat's map swaps for its view. For example, the
  soldier's and fabricator's `xmas` map swaps 4068 -> 3408 and six more.
- The client builds one version per map (`Animation(Texture*, Description,
  ImageMaps*)`, `VisualSet::getByVersionId`, DISASSEMBLED symbols). So a map
  the clip has draws on any shell wearing that `imagemap`.
- **The stock `toaster` clip has no hat maps** (only `empty` and `ally`) and
  no hat part. It is frame-by-frame art: 104 sprites, each pose one whole-body
  sprite.

### The art (research/tools/client_addons/build_toaster_hats.py)

- A Toaster hat is a map that swaps each body sprite for the same pose with
  the hat painted on. It follows every frame of every state, because every
  frame draws its own body sprite with its own transform.
- 33 body sprites per hat (the box's magenta, 25 px or more). For each one:
  - the box: the magenta's minimum-area rectangle;
  - "up": from the legs (light grey) to the box. When that points sideways (a
    leg kicked out: sprite 1629, kick 3 and the ledge pose), screen up;
  - the hat: its own client view 0 (the side view the soldier's idle wears),
    scaled so its width is the box's side (the hats are made for the shells'
    heads), turned to up, its brim 2 px into the box top.
- No hat on 6 sprites where the box is not a clean square: the spin's blur
  (states 26-28) and the lunge's cropped box (state 22, 1 frame). No hat
  either in the Star form: `toasterstar` is another clip.
- The base packs number the Toaster's sprites differently (.d / .m). So the
  maps name each body sprite by its ORDINAL in the order the clip's frames
  first draw them: the same order in both forms (MEASURED, 105 of 105).
- The art is one pack per hat: `game/assets/texture/toaster_hat_{xmas,beret1}.m.*`,
  ~42k px each.
- Pictures:
  - `research/artifacts/toaster-icons/toaster-hats-poses.png` (idle, run,
    jump, fall, the three kicks, slide and ledge, bare / Santa / beret);
  - `toaster-santa-animation.png` (the Santa hat over idle 8, run 10, kick 1
    and kick 3 frames).

### Kept and refused (DECIDED)

| Hat | Map | Toaster |
| --- | --- | --- |
| Santa Hat (EC shop) | xmas | **kept** (must work) |
| Red Beret | beret1 | **kept** (a cap on the box) |
| Repurposed Helmet | helmet1 | refused (helmet) |
| Silver Headguard | headguard1 | refused (wraps the head) |
| Bunny Mask | mask1 | refused (a face mask) |
| The Goggles | shades1 | refused (eyewear for a face) |
| Blue Paisley Bandana | bandana1 | refused (wraps a head) |
| Cloth Plate, Fox Plate | clothedplate1, foxplate | refused (Ironclad plates) |

- **Server:**
  - HatShop's table adds the Toaster (4) to the Red Beret.
  - `ExtraShells.install` widens the beret's live description's usableby to
    match, since the client checks usableby (canApply) before buying.
  - The Santa hat's usableby is empty (anyone).
  - A refused hat: the client refuses it itself (error sound), and the server
    tells a Toaster "The Toaster can't wear the <hat>."
  - `/give santa` works on a Toaster: the extra-shell command guard ignores
    `imagemap`.

### Shipping: AMENDMENTS (addon_overlay.h, build_superior_base.py)

- The overlay could only ADD clips; a clip the pack has was left alone. Now
  an add-on clip with no states, only maps, named for a clip the pack has, is
  an AMENDMENT:
  - its maps are added after the pack clip's own, in place;
  - entries name the pack's sprites by ordinal (resolved against the
    installed clip), and the add-on sprites are moved like any other;
  - a map name the clip already has is left alone;
  - a clip whose frames draw another number of sprites (field 15: 104) gets
    nothing (a modded Toaster of other art: no hats rather than wrong ones);
  - several amendments of one clip apply in turn.
- The Mac and Windows modules share this code. They now report the maps
  ("toaster:xmas,toaster:beret1") in report 136.
- The web's patched base splices them into its stock `toaster` clip
  (`clips.txt` lists them).
- **The Ancient's art is now desktop-overlay only on the web's patched
  base.1.** Nobody can become the Ancient (no dispenser, no bay), and its
  ~473k px were the only room for the hats there. MEASURED: neither hat fit
  beside it. Reversible in FOREIGN.
- Old modules (without amendments) see the `toaster` fragment clip as one the
  pack has and skip it, so they show no hat and nothing breaks.

### Tests (2026-11-13)

- Add-ons:
  - `verify_superior_base` PASS (34; the amended `toaster` = the stock clip,
    byte for byte, then the hat maps);
  - `verify_addon_overlay` PASS (49; C++ = Python on the stock .d and .m
    packs, minimal v11 modded, edited and short: amended=toaster:xmas,toaster:beret1);
  - `superior_addon_parse_verify.gd` 36/36 (the game's own reader: `toaster`
    keeps its states and gains xmas and beret1).
- `extra_shells_wire_check` 50/50:
  - the beret's description names 4, the helmet's and the Goggles' do not;
  - a Toaster buys the Santa hat (`RETAIL_SHOP ... result=bought imagemap=xmas`)
    and the Red Beret (`RETAIL_HAT ... result=bought imagemap=beret1`);
  - a hat it cannot wear: `result=shell` and the message.
- `hat_shop_wire_check` PASS, `santa_shop_wire_check` PASS,
  `toaster_dispenser_wire_check` 38/38, `shell_switch_wire_check` 28/28;
  boot clean.
- **Real client (MEASURED, no user StarBreak running at launch;
  `toaster_spawner_real_client.py hats`, `ui-scripts/mp-toaster-hats.txt`):**
  - The module reported `addon-clips=toaster:xmas,toaster:beret1,...`.
  - /map eff_run@boss, /hurt 99999 (RETAIL_SHELL_LOST), /spawn toaster
    (`art=addon toasterspawner`).
  - [A] closed the death summary; [A] again pressed the spawner:
    `RETAIL_TOASTER_DISPENSER used #1 by 2`. **The real-client press as a
    Spark, which was still open in round 6.**
  - The HUD showed the Toaster with the Kick, Star and Teleport icons in Main,
    Second and Special (the Teleport equipped).
  - `/give santa`: "Santa hat equipped.", and the client draws the Santa hat
    on the Toaster's box (`research/artifacts/toaster-icons/real-client-santa-before-after.png`).

## Round 9: no Boosters (2026-11-13)

USER-REQUESTED (relayed): "make toaster not able to use booster" (an
exception to "let toaster use ALL mobility and body").

- **What a Booster is (MEASURED, live catalogue):**
  - Gliders (105), Volatile Gliders (106), Boosters (277) and Overloaded
    Boosters (274) are all item class 21, slot 0x500, aaid `booster`.
  - The Gliders climb slowly (speed -10, accel -110/-130); the Boosters thrust
    (speed -100/-150, accel -400/-600).
  - The class cannot tell them apart. So a Booster is class 21 named
    "...Booster..." (`ExtraShells.is_booster`). That covers the live two and any
    Superior or new "Booster" variant.
- **`ExtraShells.install`:** a Booster's usableby keeps every shell but the
  Toaster (an empty usableby becomes 1, 2, 3, 5), so the client refuses it on
  a Toaster (canApply). Gliders and every other body and mobility item stay
  the Toaster's.
- **A Toaster already wearing one:**
  - On every profile load (`StarBreakServer::prepared_player`, after
    `rehome_stash`), `ExtraShells.unequip_boosters` moves it to the first free
    inventory slot, logged `RETAIL_TOASTER_BOOSTER <name> type T 0x500 -> 0xf0N (inventory)`.
  - With no free slot it stays where it is, saved, never dropped, logged
    "kept ... (no free inventory slot)".
- **Test:** `extra_shells_wire_check` 53385, **56/56**:
  - 277 and 274 lack 4; 105 and 106 name it;
  - a Toaster reporting Boosters at 0x500 comes back from a rejoin with them
    at 0xf00 (`RETAIL_TOASTER_BOOSTER Ann type 277 0x500 -> 0xf00`) and the
    rest of its kit in place;
  - Gliders worn at 0x500 stay worn across a load.
  - `toaster_dispenser_wire_check` 38/38; boot clean.

## Round 10: the Toaster in a bay, and what its abilities do (2026-11-13)

USER-REPORTED (relayed): "I can't see the toaster because thye are at the
bottom center them" (a Toaster stored in a Home bay showed no figure).
USER-REQUESTED: "also add the kick and other toasster abilites to the
description of the things".

### The bay figure

- **Cause (MEASURED, base pack, render):**
  - A bay shows the stored shell's clip, state 0, at the bay's origin, z -2,
    under the glass case (`home.charslot`).
  - The four shells' state 0 is a bay pose (flags 0, param 82, 24 frames,
    1584 ms) floating in the glass: 33-66 logical px tall, feet at -21..-26.
  - The Toaster has no bay pose. Its state 0 is its idle, 22.5 x 15 px with
    its feet at the floor, all behind the case's bottom cap.
- **Fix (`shell_storage.gd`):** a Toaster's figure is drawn at 2x (45 x 30,
  between the Wildfire's 42 and the Fabricator's 50 tall), its middle in the
  glass, the feet at (-3.5, -34).
  - The scale reaches the original client as the sprite-scale tag
    (armorpierce 0xB5200200, `_sprite_orientation`; Mac, Windows and web apply
    it). A module without the tag draws it 1:1, still raised into the glass.
  - The stored Toaster's hat is published with it (drawmods imagemap "empty",
    "<hat>"), drawn by the add-on's hat maps.
- Render (stock case, the five shells; before and after):
  `research/artifacts/toaster-icons/bays-five-shells.png`.
- **Tests:**
  - A fresh Home with a Toaster in a bay publishes `toaster` at the bay
    origin + (-3.5, -34), armorpierce 0xB5200200, imagemap ["empty", "xmas"].
  - `extra_shells_wire_check` 57/57: the bay swap's in-place modify carries
    the tag and the raised position.
  - `shell_switch_wire_check` 28/28.
  - Both checks now accept the widened Home's five bays.

### What the Toaster's abilities do

- **Where text can go (DISASSEMBLED, Mac 1.14.6):**
  - The client's `ItemDescription` has no description or flavor field (its
    fields: aaid, sounds, anim, autoapply, bounces, build, candrop, cooldown,
    currency, imagemap, itemclass, subclass, jitter, loot*, maxheat, name,
    numsubs, obj, price, secondarysubs, simultaneous, slot, speed,
    statboosts, tier, type, unhitcancel, usableby). Its item cards are built
    from those.
  - The spawner's tooltip is the client's own `charData_` blurb for the
    Toaster ("A strange shell that despite its small size excels in martial
    arts.").
  - So no item text can reach an item card without a client-module hook.
- **What is done:** a new Toaster is told in chat, after "You are a Toaster
  now." (`ExtraShells.abilities`, DECOMPILED facts only, no inferred damage):
  - "Kick (Main): a three-kick combo. The third kick hits three times as hard."
  - "Star (Second): costs 1 ammo. For 3 seconds you are an invulnerable star that hurts whatever you touch, again every 0.1 s."
  - "Teleport (Special): dash to throw a beacon, and you teleport to it when it stops. Dashing again throws a new one."
  - "A Toaster can wear any body or mobility gear except Boosters."
- **Test:** `toaster_dispenser_wire_check` 39/39 (Bea, a new Toaster, is told
  all four).

## Round 11: upgraded attacks, Ember and Amethyst (2026-11-13)

USER-REQUESTED (relayed): "Add more toaster attacks, 2 levels, one with 2
times as much range and damage as the stock, the other with 2.5. also make
the new attacks have different colours".

| Item | Type | Tier | Slot | Damage (obj min-max) | Map | Icon |
| --- | --- | --- | --- | --- | --- | --- |
| Ember Kick | 10604 | 2 | Main | 40-60 (2x 20-30) | kick2 | loot-toaster-kick2 |
| Amethyst Kick | 10605 | 3 | Main | 50-75 (2.5x) | kick3 | loot-toaster-kick3 |
| Ember Star | 10606 | 2 | Second | 20-30 (2x 10-15) | star2 | loot-toaster-star2 |
| Amethyst Star | 10607 | 3 | Second | 25-38 (2.5x, 37.5 rounded up) | star3 | loot-toaster-star3 |

The Teleport is not an attack (it deals no damage), so it has no tiers. The
stock damage itself (20-30, 10-15) is INFERRED (round 1), and the tiers scale
it.

### What the client reads (DISASSEMBLED, Mac 1.14.6)

- **Damage: yes.**
  - `Kick::doUse` (0x1000470d0) and `Star::doUse` (0x10004bfc0) both take
    `Item::getDamageGenerator(0)`, from the item's obj[0] min/max and the
    player's own modifiers.
  - The third kick scales it to 300 % (`DamageGenerator::scale(300)`).
  - The Star stores it on the Toaster (`doStar`). `Toaster::getPlayerDamage`
    draws from it on each touch, again every 100 ms (`internalUpdate`: the
    hit list is cleared at each 100 ms step of the 3000 ms countdown).
- **Range: no item field.**
  - The Kick builds an `AttackAction` with no `EmitObjs`, so its reach is the
    `toaster` clip's own hit boxes in its SLASH states, the same for every
    Kick. The 100 it passes is the attack animation's speed (hit-stop sets it).
  - `Star::doUse` hands `doStar` an obj field that `doStar` never reads. The
    Star lasts the constant 3000 ms (`movl $0xbb8, 0x404`), and its area is the
    `toasterstar` clip's boxes.
  - So the tiers raise damage only. Range would take a client-module change
    (scaling the local Toaster's hit boxes and the Star's countdown when a tier
    is equipped, in the Mac, Windows and web modules), which is not made.

### Colours (`research/tools/client_addons/build_toaster_tiers.py`)

- **How they reach the client (MEASURED, live catalogue):** a main weapon's
  `imagemap` names a map on the shell's clip. The stock tiers of one weapon
  share their aaid and differ only by it (Compound..Aerolith Repeater: aaid
  krepeater, imagemap repeater2..5).
- So each tier item names a map, and the add-on adds the maps to the stock
  clips by amendment:
  - `toaster` gains `kick2`/`kick3` (34 effect sprites: the kick trails, the
    third kick's streak and orb, the lunge's flash);
  - `toasterstar` gains `star2`/`star3` (42: orb, swirls, lightning, the star
    form's own kicks);
  - `auratoasterstar` gains `star2`/`star3` (5).
- **The recolour:** each effect sprite's saturated pixels are turned on the hue
  wheel so the sprite's own main hue lands on the tier's. Tier 2 **Ember** is
  orange-red (22 deg); tier 3 **Amethyst** is violet (280 deg). Saturation,
  value and alpha are kept.
- **Icons:** the Kick and Star icons with their effect hue turned the same way
  (the Toaster's magenta box kept).
- **Not established:** whether the client applies a SECONDARY's imagemap. Only
  main items carry one live, so the Star tiers' colour is unproven until a
  real-client run.
- **Shipping:** the maps are ~357k px a tier, so they go to the desktop
  overlay only. The web gets the four icons and no tier colours (its patched
  base has no room).
- **Drawn art (2026-11-13).** USER-REQUESTED: "note that the new kicks need
  new textures". The user generated redrawn sheets in ChatGPT from the
  reference sheets and prompts in `output/toaster-kick-reference/` and
  `output/toaster-star-reference/`.
  - `research/tools/client_addons/fit_tier_sheet.py ROOT KIND TIER SHEET`
    splits a sheet by its own size into the reference grid (the first Ember
    kick sheet came back exactly 2x wide). It fits each cell's art onto the
    stock frame's art box at the stock size and copies the Toaster's grey leg
    back from the stock frame. Offsets, sizes and timing stay the stock ones.
  - Output: `research/artifacts/toaster-tiers/<kind><t>/NN.png` plus
    `compare.png`. The source sheets are kept in
    `research/artifacts/toaster-tiers/sources/`.
  - `build_toaster_tiers.py` uses a drawn frame wherever one exists and the
    recolour everywhere else.
  - Status: all four drawn (`kick2`, `kick3`: 34 frames each; `star2`,
    `star3`: 47 each, the aura drop included). No tier frame is a recolour
    now; only the tier icons still are.
- Pictures: `research/artifacts/toaster-icons/toaster-tier-colours.png`
  (stock / Ember / Amethyst: kicks 1, 2, 3, the star, the aura) and
  `toaster-tier-icons.png`.

### Getting them

- `/give <name>` (any case), e.g. `/give ember kick`: dropped at the
  player's feet (`retail_commands.gd _extra_shell_give`,
  `ExtraShells.gear_by_name`).
- Proposed, not done: the Amethyst tier in the Toaster's perf chest (the perf
  kits hold each shell's best gear), and the Ember tier as a rare boss-chest
  drop.

### Tests (2026-11-13)

- `extra_shells_wire_check` 53404, **64/64**:
  - the four descriptions read back: name, tier, slot, usableby [4], map,
    icon, and damage exactly 2x and 2.5x the stock's;
  - `/give ember kick` drops 10604;
  - with each tier's Kick and Star reported equipped, the dummy credits a kick,
    a third kick at 300 % and a star touch scaled 2x / 2.5x. The synthetic
    client chooses those numbers; the scaling itself is the client's, above.
- Add-ons: `verify_superior_base` PASS, `verify_addon_overlay` PASS (C++ =
  Python; `toaster` has xmas, beret1, kick2, kick3; `toasterstar` has star2,
  star3; on stock .d and .m, minimal, edited and short),
  `superior_addon_parse_verify.gd` 36/36. Boot clean.
- **Not run in the real client yet:** the tier colours in game, and whether
  the Star tiers' secondary imagemap is applied.

## Round 12: the tiers' range, in the client modules (2026-11-13)

USER-APPROVED (relayed): "Yes, add range" for the Ember and Amethyst tiers,
in the client add-on modules, in BarSteak sessions only.

### What "range" is (DECIDED)

- **Kick: the reach of its hit boxes.**
  - `AttackAction::doHitboxes` reads the attacker's BOX_HIT (1) boxes through
    `WorldObject::getBoxVec`. These are world boxes, centred on the object's
    middle x (Mac x +0x18, w +0x20; Windows x +0x10, w +0x18).
  - For a Toaster whose main is an Ember / Amethyst Kick, each box's near and
    far edge move 2x / 2.5x as far from that middle. The client's own hit
    prediction uses those boxes, and the server credits the HP the client
    reports. It checks no distance, so nothing on the server changes.
  - MEASURED stock reach (`toaster` clip): the first two kicks reach about
    17.5 logical px from the middle, the third about 49.
- **Star: its duration.** Its touch area is the Toaster's own body rect
  (`rectmp`, which `NativeObject::findPlayerDamage` intersects with an enemy's
  boxes). That rect is also its collision box, so scaling it would change
  movement and terrain. After `Star::doUse` of an Ember / Amethyst Star, the
  3000 ms countdown `doStar` set becomes 6000 / 7500 ms: invulnerable and
  hitting every 0.1 s for twice / 2.5 times as long.
  - **Reverted 2026-11-14.** USER-REQUESTED: "let's make all the stars have
    the same duration". `tier::star_countdown` now returns the countdown
    unchanged, so every Star lasts the stock 3000 ms and the Star tiers
    differ by damage only. The `star_use` hooks stay (they also play the
    Star's sound). The web never stretched the Star. `tier_range_test` PASS 9/9.

### Where (all keyed on the item's type, as the client sees it)

- **Shared math:** `native/client/tier_range.h` (`tier::percent`, `reach`,
  `star_countdown`). `research/tools/client_addons/tier_range_test.cpp` checks
  it: **PASS 9/9** (2x and 2.5x reach, a negative-width box facing left, 100 %
  unchanged, 6 / 7.5 s, a running countdown left alone).
- **Mac** (`retail_menu.cpp`, hooks "tiers"; DISASSEMBLED Mac 1.14.6):
  - `box_vec` on `WorldObject::getBoxVec` 0x100055e00;
  - `star_use` on `Star::doUse` 0x10004bfc0;
  - main item via `PlayerCharacter::getItem` 0x100026d90 (slot 0x100);
  - an item's type: Item +0x10 -> ItemDescription, type at +0x10;
  - the countdown at Toaster +0x404.
- **Windows** (`barsteak_client.cpp`; the exe's own symbol table):
  - `getBoxVec` 0x44f240, `Star::doUse` 0x441670, `getItem` 0x41bd00;
  - Item +0x8 -> ItemDescription, type at +0x8; the owner at +0x4;
  - the countdown at +0x2f0.
- Both modules compile (clang++ x86_64; i686 mingw). Both act only while
  `barsteak_session` is set (official play's Connect path), so official play
  is untouched.
- **Web (inject.js): not done.** The web client is an asm.js build without
  symbols, and its strings sit in its memory image, so these two functions
  have to be found by their code's shape first. Web players keep stock range
  (and stock tier colours, round 11).

### Tests

- Unit: `tier_range_test` PASS 9/9.
- **Real client, written, not yet run:** `"Verify Original Client.command"
  toastertiers` (`retail_play_verify.gd toaster_tiers`), run when no user
  StarBreak runs (the user's was running at every check). For the stock,
  Ember and Amethyst Kick in turn:
  - a Toaster placed facing the training dummy, its near edge 25 logical px
    from the Toaster's middle (past stock's 17.5, inside 35 / 43.75);
  - one tap of main: expected 0 hits for stock, hits for both tiers;
  - each Star's toasterstar time: expected 3 / 6 / 7.5 s.
- The synthetic wire checks can't test this: their client runs no module.
- Server unchanged but for the verify suite; boot clean.

## Round 12b: the kick and star sounds, played by the client (2026-11-13)

USER-REPORTED (relayed): "it seems like the suond for the kick comes late".
The server played `pc.toaster.kick` / `pc.toaster.star` when the next state
report showed the attack: a round trip late.

- **Client (Mac `retail_menu.cpp`, Windows `barsteak_client.cpp`, BarSteak
  sessions only):**
  - `kick_use` hooks `Kick::doUse` (Mac 0x1000470d0, Windows 0x43dba0). When
    a kick starts (the player's current action, Mac +0x1b0 / Windows +0x138,
    becomes a new one: each kick of the chain), it plays `pc.toaster.kick` at
    once.
  - `star_use` (already on `Star::doUse` for the tier length) plays
    `pc.toaster.star` when the star begins (`doStar` raised the countdown).
  - Both go through the client's own path for an action's sound (DISASSEMBLED
    `AttackAction::update`; `Action::setSound` is how Boomerang, Dash, Flail
    and Hammer give theirs): the owner's world (vtable Mac +0x10 / Windows
    +0x8) plays (Mac +0x48 / Windows +0x24) name, type 1, owner.
- **Capability:** report 136 now carries " toaster-sounds=1" (both modules).
- **Server (`retail_game.gd _toaster_sound`):** a client that reports it is not
  sent its own kick or star sound (`_room_sound`'s `except`). Everyone else in
  the room still gets them as before. A client without the update (web, older
  packages) still gets the server's late sound.
- **Test:** `extra_shells_wire_check` 53423, **66/66**. After Ann reports
  `toaster-sounds=1`, her kick and star states send her no sound, while Dee,
  in the room, hears both. Without the report she still hears each (the
  earlier checks). The check server now takes two clients, `--admins=Ann`.
- **Not run:** hearing it in the real client (the user's StarBreak was
  running). Web: not done, the server's sound stays its fallback.

## Round 13: a web Toaster's gear across rooms (2026-11-13)

USER-REPORTED (relayed): "gear still resets when u switch rooms on web too".

- **The vtables are right (MEASURED).** In the served build's memory image
  (VR1574197275, the memory initializer at GLOBAL_BASE 8), the vtable whose
  typeinfo names `7Toaster` / `7Ancient` gives object vtable pointers 18360 /
  16452; the same search gives the five older SHELLS values exactly
  (`15PlayerCharacter` 17780, `8Wildfire` 18692, `8Duskwing` 16784,
  `8Ironclad` 17448, `10Fabricator` 17116).
- **The report path is right.** `report` (after every Delta) sends 128/129/132
  whenever `isShell` holds; a CreatePlayer (field 4) or a `sync` clears the
  sent copies, so all of them go again in each new room.
- **The cause: the copy that runs (FOUND).** The Toaster's vtables went out
  in inject.js still marked `RUNTIME = 9`. An installed extension (1.9.0, its
  loader `BUNDLED = 9`) stores a served copy only when it is newer, so it kept
  running its bundled 9, which has no Toaster; and a bookmark copy next to an
  installed extension steps aside for any copy "of this version or newer"
  that already ran. Only a browser with no extension at all ran the served
  fix. Loader test (node, the installed 1.9.0 loader.js against the served
  file): served as 9, load 1 and load 2 both run the bundled copy and nothing
  is stored; served as 10, load 1 shows "BarSteak has been updated", stores
  it, load 2 runs 10.
- **Fix:** `RUNTIME = 10` (inject.js), loader.js `BUNDLED = 10`, manifest
  1.10.0, `web_bridge.gd` CURRENT_RUNTIME 10. After a deploy an installed
  extension takes the new copy on its next load (one reload), and the
  bookmark's copy takes over from an older extension's in the same page.
  Until then the bridge names a 1.9.0 extension "UPDATE YOUR EXTENSION".
- **Test:** `research/tools/wire/web_toaster_kit_check.py [new|old|both]`.
  The real web client (the local page, builds/starbreak-web-client/play-ext),
  a guest in a throwaway headless Chrome, through the real bridge, on its own
  server. The guest's shell is lost in eff_run's boss room, it uses a
  `/spawn toaster` dispenser and picks up `/give ultrites` with the interact
  key. Then `/home` and `/lobby`; each arrival's CreatePlayer is read in the
  page from the runtime's own Delta hook.
  - old (HEAD's inject.js, no Toaster): no kit report as a Toaster (MT128
    count unchanged, `isShell` false); after both trips the kit is the
    dispenser's Kick / Star / Teleport only, the Ultrites gone. This is the
    user's report. Bridge: `runtime 9; reports { 136: 1, 128: 5, ... }`
    (all five from before the Toaster). **6/9**, the three kit checks
    failed.
  - new (this checkout, RUNTIME 10): the Toaster's own reports (type 4) carry
    the Ultrites. After `/home` and after `/lobby` the CreatePlayer is a
    Toaster with 309, 10601, 10602 and 10603. Bridge: `runtime 10; reports {
    136: 1, 128: 22, ... }`. **PASS 9/9**, server clean (port 53580;
    builds/verification/web-toaster-kit/).
- **Live evidence (main, 2026-11-13).** The user's web clients (ids 22 and
  24, spark10335) reported `web negative-rows=1` with no ` addon-clips=`,
  although the served copy (01:14 UTC) has that code and
  `/play/client-addons/superior_implants/clips.txt` is served (200, 321 B,
  checked over HTTPS). The served inject.js is `RUNTIME = 9`. That is the
  extension's bundled 1.9.0 copy running, as above; a browser restart keeps
  it.

## Round 14: the bay crash, the Toaster 1:1 in its bay, /toaster items (2026-11-13)

USER-REPORTED (relayed): the client aborted when the user switched to the
Toaster in Home: `F1113 21:31:09 WorldObject.cc:313] Can not clear property
35` (WorldObject::clearProperty <- ForeignObject::handleModifyProps <-
handleObjectUpdate). USER-REQUESTED: "the toaster shouldnt be so huge in the
shell storage bay. It should be the same size, just floating in the middle";
"plz make /toaster items work as well".

### What the client can clear (DISASSEMBLED)

- Windows 1.14.6 `WorldObject::clearProperty` 0x450100 (the same source as
  Mac's WorldObject.cc:313):
  - It returns when the object lacks the property (`hasProperty`, vtable
    +0x34).
  - Otherwise it switches on property - 11 (jump table 0x652ad8, 43 entries).
    The default is the fatal "Can not clear property N".
- **Clearable:** 11 Z, 13 FACING, 14 LIFETIME, 17 DAMAGE, 18 HITBOXDAMAGE,
  19 HITPOINTS, 20 MAXHITPOINTS, 26 IDESCRIPTION, 41 MOVE, 42 MOVE_TO,
  44 DRAWMODS, 50 MOVETRAIL, 51 SOUNDPREFIX, 52 IREACTION, 53 TREACTION.
- **Fatal for anything else it holds**, among them 35 ARMORPIERCE, 43 VID and
  49 ANIMPROPS.

### The cause (FOUND, reproduced)

- The server's in-place update (`starbreak_server.cpp`, the row diff) sends a
  ModifyProps with no value for any number or flag a row no longer has.
- The 2x bay Toaster carried its scale tag in ARMORPIERCE (0xB5200200). When
  the bay's figure changed back to another shell, the tag went as a clear of
  35, and the client aborted.
- The diff's incomplete-animprops branch could also clear ANIMPROPS, which is
  fatal too.

### Fix

- `fullrun::client_can_clear` (`fullrun_wire.cpp`): the list above.
- `DeltaBatch::modify` drops any modify with no value whose property is not
  on it, so the client keeps its old value. This also covers the kernels'
  `clear_prop`.
- The row diff resets a field the client cannot clear to 0 (or false)
  instead of clearing it, and no longer clears ANIMPROPS (the client keeps
  the last one).
- **Bay figure (`shell_storage.gd`):** the stored Toaster is drawn 1:1 with
  no scale tag. Its idle measures 23.25 x 15.75 px, middle (1.875, -6.375).
  The four shells' bay poses have their middles at about (0, -42), so its
  feet go to (-1.875, -35.625). Its hat stays.
  - Render: `research/tools/client_addons/render_toaster_bays.py`, which
    measures the shells and writes
    `research/artifacts/toaster-icons/bays-five-shells.png` (the four shells;
    the Toaster now, with and without the Santa hat; the earlier 2x).

### `/toaster items [slot]`

- `ExtraShells::item_lines` reads the server's catalogue: per slot, what
  names the Toaster (or anyone), never a Booster, and the hats it can wear
  (the Santa Hat, the Red Beret).
- Glue: `retail_commands.gd _extra_shell_items`. `toaster` is added to
  `RetailSocial.PLAYER_COMMANDS` and to the player help.

### Tests (port 53630 and up; `builds/verification/bay-clear-fix/`)

- `extra_shells_wire_check`: **PASS**.
  - The bay figure goes heavy -> toaster -> heavy in place, and no update
    clears a property the client cannot clear.
  - The figure sits at the case + (-960, -18240) mp with no 0xB5 tag.
- **Negative control:** the library from before the fix with the 2x bay
  (`extra_shells_wire_check` with a GAME_DIR copy). **FAIL**: object 3000049
  gets a clear of property 35, which is the user's crash.
- `shell_switch_wire_check`: **PASS**.
- Not run in the real client: the user's StarBreak was running (pid 55492).

## Round 15: the Ember and Amethyst Kicks' modifiers (2026-11-13)

USER-REQUESTED (relayed): "Give the new kicks (not the base one) the
following modifiers: extra hit, crit chance, leech, crit damage".

- **Values (DECIDED):** one step each. That is the rule `/give` uses for a
  named modifier, the Duskwing Skein's specs (`item_database.gd
  _skein_modifiers`), and the perf chest's Vitreous Skein:
  - Crit Chance +5% (STAT_ITEMCRITCHANCE 24 = 500; crit is stored x100);
  - Crit Damage +2x (STAT_ITEMCRITMULT 25 = 200);
  - Leech +1 HP (50 = 1);
  - Extra Hit +1 (51 = 1).
- **Where they come from** (superseded by round 18: only typed modifiers, no
  load-time addition): `ExtraShells::tier_boosts` / `gear_item`.
  - `/give ember kick` and `/give amethyst kick` (`retail_commands.gd
    _extra_shell_give`) and `perf_gear` hand out `gear_item`.
  - Every load (`prepared_player`, `ExtraShells::give_tier_boosts`) sets
    exactly these four on each Ember or Amethyst Kick worn, carried or in a
    bay, including ones from before this (`RETAIL_TOASTER_TIER_MODS`).
  - The base Kick and the Stars have none.
- **The item card (DISASSEMBLED, Windows 1.14.6):** `ItemToolTip::addModLabel`
  names each stat by `enumNames::statInfo`, whatever the item class: "Crit
  Chance" (/100, "%"), "Crit Damage" (/100, "x"), "Leech" ("HP"), "Extra
  Hit". So the card reads Crit Chance +5%, Crit Damage +2x, Leech +1 HP and
  Extra Hit +1. Not seen in the real client (the user's StarBreak was
  running).
- **What they do (DISASSEMBLED):**
  - `Item::applyBoost` (0x43b750) stores them on the item: crit chance +0x74,
    crit damage +0x78, leech +0x7c, extra hit +0x80.
  - `Kick::doUse` builds its damage from `Item::getDamageGenerator`
    (0x43b950), which adds the item's crit chance and crit damage to the
    player's. **So the Kick's crits use both.**
  - Only `Flail::attack` (and `Hammer::doUse`, for extra hit) read leech or
    extra hit. **The Kick ignores Extra Hit and Leech**: they show on the
    card and do nothing.
  - The server applies none of a weapon's modifiers itself. It credits the
    client's own damage (LAT_CREDIT), so the crits reach enemies as the
    client rolls them.
  - Making Extra Hit and Leech work on the Kick would need either the client
    modules (Mac and Windows hooks; not the web) or, for Leech, the server
    healing a Toaster on its credited kick hits (the heal control every
    client handles). Not done; a decision for main and the user.
- **Test:** `extra_shells_wire_check`, port 53660: **PASS**.
  - `/give ember kick` and `/give amethyst kick` drop exactly the four;
    `/give kick`, `/give ember star` and `/give amethyst star` drop none.
  - An Amethyst Kick reported without modifiers has all four after a rejoin
    (logged).
  - No dummy hit can show the crits: the synthetic client stands in for the
    client's prediction, and the server applies nothing of its own.

## Round 16: no interacting while the Star is active (2026-11-13)

USER-REQUESTED (relayed): "make it so that the toaster cant interact (like
open gens for example) while his secondary is active". The secondary is the
Star (round 7: "the toaster's special should be its secondary").

- **How the server knows (DISASSEMBLED, Mac 1.14.6 `Toaster::doStar`
  0x10002c690):** the Star draws the player as `toasterstar` until its
  countdown ends, then as `toaster` again. Every state reply carries the vid.
- **Rule:** `ExtraShells::blocks_interact(props)` is true when the last
  reported vid is `toasterstar`.
- **Where it applies:** `retail_game.gd _player_input` drops the use-key
  press (hit 128) before anything judges it (`RETAIL_PRESS_STAR_BLOCKED`).
  Every server-side interaction goes through that press: EGY and SC
  generators, doors, portals, chests, bays, dispensers and creation screens.
  It is judged at the press from the last state reply, so the first press
  after the Star ends goes through. There is no timer and no lockout. It
  works for the web client too.
  - A bay press is still noted first (`_note_bay_press`). The client drops
    its own avatar at a bay (its switchcharslot reaction), so the server
    re-issues the same avatar when no switch follows.
  - The H key (going Home) is not an interaction and is unchanged.
- **Item pickup is not blocked.** It takes the same key, but the client
  resolves it in its own world (`PlayerCharacter::hitInteract` 0x100028800:
  touched loot is taken locally). The server sees only the next kit report,
  so it cannot refuse a pickup without a client-module hook.
- **Test:** `extra_shells_wire_check`, port 53670: **PASS**, 77 checks, none
  failed (`builds/verification/star-interact/`).
  - With the Star active (state vid `toasterstar`), the Eschaton "Enter Home"
    door press makes no trip and is logged.
  - A press on bay 0 swaps nothing: the bay still holds the Ironclad, and
    the player is still a Toaster.
  - With the Star over, the same bay press swaps at once.
  - Not run in the real client.

## Round 17: Extra Hit and Leech, applied by the server (2026-11-13)

USER-DECIDED (relayed): the Ember and Amethyst Kicks' Extra Hit and Leech
"Server-side, all clients" (round 15: the original Kick reads neither).

- **Which hits count:** the credit (`_state`, LAT_CREDIT) does not say what
  dealt it. A credit counts as a kick hit when:
  - the reply's vid is `toaster` (the Star's form is `toasterstar`, so star
    touches and the star form's own kicks are left out);
  - a kick attack state (`ExtraShells::is_kick_state`: `toaster` states
    4-22, the ANIM_SLASH states) was reported within 400 ms
    (`KICK_CREDIT_MS`). A kick's hit is predicted mid-swing and reported in
    that reply or the next;
  - the worn main (slot 0x100) is an Ember or Amethyst Kick.
    `ExtraShells::kick_bonus` took the values from the server's own table
    (`tier_boosts`). Since round 18 it takes the worn Kick's own modifiers,
    each capped at one step.
  - Known gap: a Blocker's hit landing during a kick also counts.
- **Extra Hit N:** the credited damage N more times, applied inside the same
  credit:
  - `dealt` for kernel objects;
  - `take_damage` with the 100 armour-pierce the credit uses, for Godot
    receivers;
  - the dummy.
  - So invulnerable and refused objects never get one (they are skipped
    before), and a kill is handled once by the same removal.
  - Damage pools, gated stages and hidden-HP bosses get no extra hit; their
    own floors and numbers stay as they are. **Limitation.**
  - The mission damage tally counts the extra damage as the player's. The
    kill and its credit are unchanged.
- **What the client sees (DISASSEMBLED, Windows 1.14.6):** the server sends
  the attacker a GeneralUpdate Damage of the extra amount, the same message
  as the co-op relays. `ForeignSubWorld::handleDamage` 0x453c90 ->
  `WorldObject::onDamage` 0x44bff0 draws the number and takes it off the
  client's own copy of the HP (+0x40).
  - The low the client will report next is set to match
    (`credit_lows` / `dummy_low` = remaining - extra), so that drop is never
    credited again.
  - The publication's own credit holds the whole drop, so the HP is not
    re-sent.
  - In co-op the extra goes as a loss for everyone, its client included
    (`_coop_extra`: a pend entry with no owner, as a late credit). The relays
    carry the number and every view's ledger counts it.
- **Leech L:** L HP per credited kick hit (one per object credited in a
  reply), capped at the maximum from the client's last state. It is sent
  through the heal control (`client_control "heal"`, as `/heal`), which the
  Mac, Windows and web modules all handle (`RETAIL_TOASTER_LEECH`).
- The stock Kick and the Stars get neither.
- **Test:** `extra_shells_wire_check`, port 53680: **PASS**, 86 checks, none
  failed (`builds/verification/kick-extra-leech/`). The synthetic client now
  applies damage numbers to its dummy copy, as `WorldObject::onDamage` does.
  - Ember Kick, kicking, two hits of 40: credited [40, 40] (no double
    credit). `RETAIL_TOASTER_EXTRA_HIT ... fresh=40 extra=40` twice. Damage
    numbers [40, 40] to the attacker.
  - Leech at 45/50 HP: `healed=1` per hit. At 50/50: `healed=0`, no heal
    sent.
  - With the Ember Kick worn, a Star touch (vid `toasterstar`): neither. The
    stock Kick, kicking: neither.
  - Exercised on the training dummy only. The kernel-object, Godot-enemy
    and co-op branches share the change but no run here hits them. With no
    extra hit every value in them is as before.
  - Not seen in the real client (the user's StarBreak was running).

## Round 18: modifiers only when typed (2026-11-13)

USER-REQUESTED (relayed): "spawning the amethyst kick without modoifiers
shouldnt spawn it with teh mods. U should have to type all of those".

- **`/give`:** `ExtraShells::give_gear` (glue: `retail_commands.gd
  _extra_shell_give`) reads `<gear name> [modifiers]`.
  - The longest run of leading words that names a piece of the Toaster's
    gear is the item.
  - Each later word or pair must be a modifier, by /give's names for them
    (the Duskwing Skein's aliases): crit chance / critical chance /
    critchance / cc; crit damage / critical damage / critdamage / cd;
    leech / life steal / lifesteal; extra hit / extrahit / hit.
  - Each counts once, at one step (`tier_boosts`: 500, 200, 1, 1).
  - `/give ember kick` and `/give amethyst kick` drop bare Kicks. Any subset
    can be typed, e.g. `/give amethyst kick crit chance crit damage leech
    extra hit`. The reply names them: "Spawned Amethyst Kick (Crit Chance,
    Crit Damage, Leech, Extra Hit).".
  - Refused: a repeat ("already on it"), an unknown word ("Unknown
    modifier"), and any modifier on the stock Kick, the Stars or the
    Teleport ("takes no modifiers").
- **No addition on load:** `give_tier_boosts` and its `prepared_player` call
  (`RETAIL_TOASTER_TIER_MODS`) are gone. Nothing is taken off either: the
  Kicks it gave their four keep them (the live log shows jdgas's at 03:43).
- **Extra Hit and Leech:** `kick_bonus` now reads the worn Ember or Amethyst
  Kick's own stat 51 and 50 from the server's character record. Each is
  capped at the one step /give gives, because a client reports that record
  and a higher value is not a real roll. A tier Kick without them gets
  neither.
- **The perf chest:** unchanged. It gives the stock Kick, Star and Teleport
  (`perf_gear`), not an Ember or Amethyst Kick, and no modifiers.
- **Test:** `extra_shells_wire_check`, port 53690: **PASS**, 95 checks, none
  failed (`builds/verification/kick-typed-mods/`).
  - A plain `/give` of all five pieces drops each with no modifiers.
  - All four typed give exactly those four. `cc leech` gives just those two.
    A repeat, an unknown word, and a modifier on the stock Kick are each
    refused.
  - On a rejoin, a bare Amethyst Kick stays bare and an Ember Kick keeps its
    two.
  - A bare Ember Kick gives neither. With Leech only it leeches, with no
    extra hit.
  - With all four, but Extra Hit reported as 5: the extra hit is +40 (one
    step), with leech healing 1 and stopping at full HP.
  - Star hits and the stock Kick get neither.
  - Not run in the real client.

## Round 19: making the extra hit visible (2026-11-13)

USER-REPORTED (relayed): "im only seeing 1 hit with extra hit on kick" (Mac
client, module 2026.11.13.2245). The live log had the hits applied (82
`RETAIL_TOASTER_EXTRA_HIT` for that client), so the problem was the display.

### How the client draws a damage message

DISASSEMBLED: Mac 1.14.6 `ForeignSubWorld::handleDamage` 0x100061bf0;
Windows 1.14.6 `ForeignSubWorld::handleDamage` 0x453c90 ->
`WorldObject::onDamage` 0x44bff0 -> `WorldView::handleDamage` 0x4d1a00 ->
`HitNumberGraphic` 0x4c81f0.

- **MEASURED:**
  - The message's ownerid and objid are only the key of the object hit.
    The number's owner is the world that sent the message (the subworld's
    own id: Mac `this+0x8`, Windows `this+4`), so it is the server's world 1
    and never the attacker.
  - `WorldView::handleDamage` draws no number when the owner is not the
    viewer and the client option `hideAllyHitDamage` is on.
  - `HitNumberGraphic` picks its style by "is the owner me". The table at
    0x65b8e0 holds (ARGB colour, size):
    - the viewer's own hits: white 0xffffffff (style 2), pink 0xffff0080
      at size 0x18 for crits (4), grey-green when mitigated (6);
    - anyone else's: grey 0xffa8a8a8 (3), dim pink (5), dark grey (7).
  - `onDamage` takes the value off the client's copy (+0x40) and records
    the object's damage time (+0xd4, which `sinceDamage` reads).
  - Each message makes a new number. Nothing merges numbers.
  - The `fx` field draws an animation only when that clip has the
    hit-effect state (anim 0x43). None of the 621 base clips has one, so it
    draws nothing.
- **The cause:** the extra hit's number reached its own client as an
  ally's hit: grey, the size of a normal number, at the object's middle, a
  round trip after the client's own white number and near it. It is
  hidden entirely with `hideAllyHitDamage` on.
  - INFERRED: that it read as one hit. The user's installed client's saved
    settings (`LocalStorage.pb`) do not set `hideAllyHitDamage`, so the
    number was most likely drawn, grey and easy to miss.
  - No message field can make it the viewer's own style.
- **Change (server-side, every client):**
  - The number goes `EXTRA_HIT_DELAY_MS` (120) after the credit, through
    `_send_extra_numbers`: a scene-tree timer that sends only if the
    client is still in that room (`RETAIL_TOASTER_EXTRA_SHOWN`).
  - It is placed `EXTRA_HIT_OFFSET` (16, -16) native px from the middle:
    up and right, off the client's own number.
  - Co-op relays of an extra hit (`_coop_extra`'s pend entries, marked
    `true`) get the same offset at the next publication.
  - The bookkeeping is unchanged. The credit's low already counts the extra
    hit, so replies before the number lands credit nothing new for it.
- **Not possible server-side:** drawing it white or pink like the client's
  own hits. That needs a client-module hook (Mac, Windows, web).
- **Test:** `extra_shells_wire_check`, port 53700: **PASS**, 99 checks, none
  failed (`builds/verification/extra-hit-shown/`).
  - Two Ember Kick hits of 40: credited [40, 40], each extra hit +40.
  - The numbers landed 0.129 s and 0.130 s after their credits, at (16, -65)
    for the dummy (hmp 25344: its middle -49, then -16).
  - `RETAIL_TOASTER_EXTRA_SHOWN` twice. Every earlier check is unchanged.
  - Not run in the real client: the user's StarBreak was running.

## Round 20: the extra hit drawn as the player's own (2026-11-14)

USER-APPROVED (relayed): "Client-module fix". The user still saw no extra-hit
numbers: they play with SBPE, whose `hide_ally_numbers` hides ally number
styles at the HitNumberGraphic draw, and round 19 found that a server damage
message is always drawn as an ally's.

- **Marker (server, `retail_game.gd`):** the extra hit's GeneralUpdate
  Damage carries `damagefxvid` = `OWN_HIT_MARKER` ("barsteak.ownhit").
  - Solo: always.
  - Co-op: `_coop_extra` keeps the dealer in its pend entry, and
    `_coop_send` marks only that player's copy. Teammates get it unmarked,
    as an ally number with the offset.
  - The 120 ms delay and the (16, -16) offset stay.
  - DISASSEMBLED (Windows 1.14.6, `TextureManager::findAnimationForAnim`
    0x47ec40 -> `findAnimImage` -> `findId` 0x47eb60: a plain hash lookup):
    an original client looks the name up as an effect clip, finds none and
    draws the number as before (grey). There is no log and no crash.
- **Hook (client modules): `WorldView::handleDamage`.** It is the one
  function where the owner decides the style and SBPE's and
  hideAllyHitDamage's hiding.
  - Mac 1.14.6 0x1000e0230: prologue `55 48 89 e5 41 57 41 56 41 55 41 54 53
    48 83 ec 58`, `retail_menu.cpp damage_view`, hook "ownhits".
  - Windows 1.14.6 0x4d1a00: `55 89 e5 81 ec a8 00 00 00`, thiscall,
    `barsteak_client.cpp damage_view`.
  - On the marker it sets the owner to the viewer's own id, exactly what
    the function compares against (`object->vtable[2]()` + 0x148 on Mac,
    + 0xa4 on Windows). It also clears the effect name. The number is then
    drawn in the player's own style: white (style 2), or pink if the message
    were a crit (the server sends none).
- **Web (`inject.js`, runtime 11):** `qca` is this build's
  `WorldView::handleDamage`. It is the only function that reads the
  hideAllyHitDamage option (its string at 130013). Its "mine" test is
  vtable slot 2 + 164, as Windows. It is wrapped as the other edits are:
  `qca` checks the marker through the `bsOwnHit` import
  (`R.ownHit`: a C-string compare), then calls `qca_bs` with the owner
  set. Extension 1.11.0, loader `BUNDLED = 11`, `web_bridge.gd`
  CURRENT_RUNTIME 11.
- **Tests:**
  - `tools/extra_hit_marker_verify`: **PASS 5/5**. The marker; the solo
    number; co-op marks the dealer's copy only; the teammate gets the kick
    hit unchanged and the extra hit unmarked.
  - `extra_shells_wire_check`, port 53710: **PASS**, 99 checks, none
    failed. Both extra hits arrive marked, delayed 0.13 s and offset.
  - Web edits applied offline to VR1574197275: all 25 match once and the
    result parses.
  - Both modules compile. In the compiled Windows hook, the stack arguments
    pass through to the original in thiscall order with owner and effect
    name rewritten.
- **Not verified:** the hooks in the real Mac, Windows and web clients
  (the user's StarBreak was running), and SBPE keeping the white number.

## Round 21: the extra hit at the kick's own moment (2026-11-14)

USER-REPORTED (relayed): "the extra hit comes late it should come at the
same time as teh first one". A server number trails the client's own
predicted one by a report, a server frame, the 120 ms timer and the
client's ~150 ms server-world buffer.

### Design

- **The module draws it itself, with the kick's own number** (Mac and
  Windows `damage_view`, web `qca`).
  - When is a hit the player's own kick hit: the number is its own (owner
    = its id), the local player is a Toaster not in its Star, its current
    action is a kick, and the main is an Ember or Amethyst Kick. Then the
    module draws the server's Extra Hit count more numbers at once:
    white, same value, (16, -16) native px apart.
  - Star check: the countdown is 0. That is +0x404 on Mac, +0x2f0 on
    Windows, +744 on the web (MEASURED: `Toaster::doStar`, the web's `Am`,
    sets it to 3000; `internalUpdate` zeroes it at the end).
  - Kick check: the current action's vtable is `KickAction`'s.
    | | current action | KickAction vtable |
    |---|---|---|
    | Mac | +0x1b0 | 0x1001f6660 |
    | Windows | +0x138 | 0x686748 |
    | web | +316 (its `Kick::doUse`, `ut`) | 27868 (typeinfo `10KickAction`) |
  - Main-item check: on desktop via `getItem` (type 10604 / 10605). The web
    has no `getItem` hook and trusts the server's count.
- **Which objects get local numbers:** the server tells the module (controls
  for clients reporting "extra-hits=1", `retail_game.gd _extra_hit_controls`,
  every 500 ms when changed, again in each new room):
  - `extrahit N`: the worn Kick's Extra Hit, from `kick_bonus`, one step;
  - `noextra <ids>`: this room's damage pools, gates included, and its
    hidden-HP bosses, where the server deals none. The module compares the
    object id: Mac +0x0c, Windows +0x08, web +8.
  - A module that has not said "extra-hits=1" gets no controls.
  - Old modules ignore unknown controls: an else-if chain with no catch-all
    (Mac, Windows) and an if-chain (web).
- **The server's copy still goes, at once:** the 120 ms timer is gone. It
  still takes the hit off the client's copy of the object (`onDamage`,
  before the draw), which the credit's low counts on, so the bookkeeping is
  unchanged.
  - A module that drew the extra hit at the kick does not draw this copy
    again: a pending amount per object covers it.
  - A copy with nothing pending is drawn as before, late but never lost.
  - A local number no copy confirms within 1.5 s marks that object
    unconfirmed: no more local numbers on it until a copy for it arrives.
    That limits a mismatch (a phase starting a pool between the list's
    sends, a refused hit) to one phantom number per object.
- **Co-op:** teammates get the extra hit as an unmarked ally number, as
  before. The dealer's copy is marked and covered by its own local number.
- **Clients without the new module:** round-20 modules draw the server's
  copy white, late. Stock clients draw it grey. Web runtime 12 (extension
  1.12.0, loader `BUNDLED = 12`, `web_bridge.gd` 12), because round 20's
  runtime 11 is already served.

### Tests

- `tools/extra_hit_marker_verify`: **PASS 11/11**. The round-20 marker
  cases plus: a module with "extra-hits=1" and an Ember Kick with Extra Hit
  gets `extrahit 1` and `noextra 4100 4200 4300` (a pool, a gate, a hidden
  boss); one without gets nothing; the stock Kick gets `extrahit 0` and no
  list; nothing is re-sent within 500 ms or unchanged; a changed list goes.
- `extra_shells_wire_check`, port 53730: **PASS**, 102 checks, none failed
  (`builds/verification/extra-hit-local/`).
  - A client without "extra-hits=1" gets no controls. With it and the Ember
    Kick (Extra Hit 5 reported, one step counted) it gets `extrahit 1` and
    `noextra []` (Eschaton has none).
  - The marked numbers now go 0.012 s and 0.015 s after their credits.
  - Every earlier check is unchanged.
- Web: the 25 edits apply to VR1574197275 and the result parses. Both
  modules compile without warnings.
- **Not verified:** any of it in a real Mac, Windows or web client (the
  user's StarBreak was running): the local numbers' timing and place, the
  suppression of the server's copy, and the web offsets beyond the code
  that reads them.

## Round 22: air jumps back when a kick combo completes (2026-11-14)

USER-REQUESTED (relayed): "Can u make it so that when teh toaster fully
completes a combo, he gets all of his air jumps back".

### The client's own combo (DISASSEMBLED, Mac and Windows 1.14.6; the web build's code)

- `Kick::doUse` (Mac 0x1000470d0, Windows 0x43dba0, web `ut`) chains a new
  kick only while the current action is a KickAction that has connected
  (its hit flag) with chain index 0 or 1. The new kick has index + 1.
  So the full combo is three kicks, and the third exists only after the
  first two landed.
- `KickAction::update` (Mac 0x1000475c0, Windows 0x5859e0, web `wt`): when
  the hitboxes connect it sets the hit flags. On the third kick (index 2)
  it then starts the finisher: a 200 ms lunge (a timer, -1 until then) and
  a velocity burst (±30000, -30000). When the timer runs out the action
  ends.
- The air jumps: `PlayerCharacter::tryJump` spends one (jumps left -1) when
  the player stands on nothing. `PlayerCharacter::internalUpdate` calls
  `resetAirActions` (vtable slot 0x128) every frame the player stands on
  terrain. That sets jumps left to the maximum and refills two other air
  counters (air dashes and blasts).

### Definition (DECIDED)

The combo completes on the frame the third kick connects: the client's own
finisher moment (its timer goes from -1 to 200 on chain index 2).
- Performing the third kick already requires two hits.
- "Fully completes" read as the finisher landing; a whiffed third kick did
  not complete it.
- Alternatives: the third kick starting (two hits landed), or its action
  ending, about 200 ms after the hit. Each is a one-line change.
- Every Kick tier and the star form's kicks count: they are the same
  KickAction.
- Only the air jumps go back to the maximum, not the air dashes or blasts
  `resetAirActions` also refills.

### Hooks

| | KickAction::update | chain index | finisher timer | owner | jumps left / max |
|---|---|---|---|---|---|
| Mac | 0x1000475c0 (16-byte prologue `55 48 89 e5 41 57 41 56 53 50 41 89 d6 41 89 f7`), `retail_menu.cpp kick_update`, hook "combojumps" | +0xf8 | +0x100 | +0x8 | +0x340 / +0x33c |
| Windows | 0x5859e0 (`55 89 e5 56 53`, thiscall, ret 8), `barsteak_client.cpp kick_update` | +0x80 | +0x88 | +0x4 | +0x270 / +0x26c |
| web | `wt` -> `wt_bs` (vtable 27868 slot 4 via table `uc`), inject.js runtime 13 | +152 | +160 | +4 | +632 / +628 (this build's `resetAirActions` is `vl`) |

- The owner must be a Toaster: Mac `is_toaster`, Windows `VT_Toaster`,
  web 18360.
- Desktop: BarSteak sessions only. The web edits run only for BarSteak.
- Its own client only: other players' actions are not run on a viewer's
  client, and they are drawn from the Toaster's reports.
- **Server:** no change. It checks no jumps or air jumps. The reported
  positions only drive what others see (`starbreak_server.cpp`'s motion
  laws relay them), in singleplayer and multiplayer alike. The level
  generators' AIR_JUMPS are reachability, not checks.

### Tests

- `research/tools/web_edits/combo_jumps_check.js` (the edited client's own
  `wt` and `wt_bs` on a fake heap): **PASS 5/5**.
  - The third kick connecting gives all 3 air jumps back and starts the
    timer.
  - No refill for: the third kick swinging without a hit yet; the second
    kick connecting; the lunge counting down; a non-Toaster.
- Web: 26 edits each match once on VR1574197275 and the result parses.
  Extension 1.13.0, loader 13, `web_bridge.gd` 13.
- Mac and Windows modules compile without warnings. In the compiled
  Windows hook the original goes through the trampoline and returns with
  `ret 8`.
- **Not verified:** any of it in a real client (the user's StarBreak was
  running): the refill at the finisher, the air jumps after it, the hook
  sites at run time.

## Round 23: no late copy of the extra hit (2026-11-14)

USER-REPORTED (relayed): "it appears that th elate hit is still there for
toaster. There are the 2 correct immeadiate hits, and then the late hit,
makign the toaster have 3 hits". Live evidence from main: the user's Mac
module (rounds 21 and 22, `extra-hits=1`), solo on the training dummy
(oid 3500001), `extrahit 1` and `noextra []` received, and
`RETAIL_TOASTER_EXTRA_HIT ... fresh=X extra=X` with values 6, 425, 177, 203,
419, each followed by one marked copy.

### Why round 21's match failed

Round 21 matched each marked copy's value against the numbers the module
had drawn on that object, and gave up on a leftover after 1.5 s (the object
went "unconfirmed": later copies were drawn whole, and later kicks got no
local number). That assumed one copy per kick, arriving within 1.5 s. The
server's copies are neither:

- **A kick is credited in parts.** `_state` sets the credit low to
  `remaining - extra` when it deals an extra hit, as if the copy had already
  landed. A reply sent before that copy reaches the client (the copy also
  waits out the client's 150-250 ms server-world buffer) still shows the
  higher HP. So the next kick is credited as only its difference from the
  last (the user's `fresh=6`: a 209 kick after a 203 one), and the rest a
  round trip after the copy lands. Copies like 425 and 419 are catch-ups.
- **A late part gets no extra.** `_kick_bonus_now` deals the extra only
  within `KICK_CREDIT_MS` (400 ms) of a reported kick state. The rest of the
  last kick in a combo usually comes later, so the copies add up to less
  than what the module drew. That leftover is what expired.
- **With server lag**, copies also come more than 1.5 s after the kick.

SIMULATED (`research/tools/web_edits/extra_hit_match_check.js`):
- The setup: the server's dummy credit as coded, against 3-kick combos at
  RTT 40-300 ms and 0-2000 ms of server lag, 70 rooms, 8400 kicks.
- The copies it produces look like the user's values (2, 6, 13, 15, 413...).
- Round 21's matcher drew 1360 late copies on it: 2 at 40 ms RTT, 29 at 80,
  148 at 120, and 190-368 with lag.
- With the kick window removed on the server, round 21 drew none without
  lag. The window is the cause without lag; lag is a second cause.
- The removed C++ (restored in a scratch copy) gives exactly the same 1360
  late copies.

### Fix (client modules only; no server change)

Mac and Windows `damage_view`, web `markedExtra` / `localExtra`:

- **The match is per room, not per value.** In a room where the module has
  drawn an extra hit, no marked copy is drawn. Its hit is still taken off
  the object (`onDamage` runs first). The numbers drawn at the kick stand
  for the server's.
- **Fallback.** If no copy at all arrives within `EXTRA_CONFIRM_MS` (now
  3000 ms) of a number drawn here, the server dealt none: the module stops
  drawing numbers itself and draws copies instead. That can happen on an
  object the "noextra" list has not caught up with. The next copy is drawn,
  and local numbers resume.
- **No number drawn here in the room:** copies are drawn whole, as before.
- **A new "noextra" list** (each room) resets all of it.
- **Web runtime 14:** extension 1.14.0, loader `BUNDLED = 14`,
  `web_bridge.gd` CURRENT_RUNTIME 14. The asm.js edits are unchanged; only
  the matcher methods changed.

Accepted cost: a hit the server credits an extra on but the module does not
see as a kick hit gets no number. Such hits include a non-Kick hit within
400 ms of a kick, or one landing while local drawing is paused.

### Tests

- `research/tools/web_edits/extra_hit_match_check.js INJECT_JS TIMELINE`:
  **PASS**. It runs inject.js's own matcher code.
  - On the simulated timelines: 0 late copies, and 1200 of 1200 kicks per
    case drawn at once.
  - 14 unit cases:
    - the kick's copy, a split copy (6) and a catch-up copy (425) are not
      drawn;
    - no local number for a teammate's number, a "noextra" object, the Star,
      or `extrahit 0`;
    - a room with no local numbers draws its copies whole;
    - after 3 s with no copy, the next copy is drawn and local numbers
      resume.
- `research/tools/client_addons/extra_hit_match_cpp_check.py ROOT TIMELINE`:
  **PASS** for Mac and for Windows. It compiles each module's own code, from
  `OWN_HIT_MARKER` to `damage_view` plus its "extrahit"/"noextra" control
  branch, with stubbed game calls.
  - The same unit cases.
  - The same timelines: 8400 of 8400 kicks drawn at once, 0 late copies.
  - The round-21 code fails it: 1360 late copies.
- Modules: `builds/verification/extra-hit-match-modules/`.
  - Mac x86_64 dylib, ad-hoc signed.
  - Windows DLL, built with build.sh's compiler flags but not with build.sh,
    so the staged release (`builds/client-update/release/windows`) was not
    touched. `verify_offline.py` passed against mvmmoclient.exe.
  - Both compile without warnings.
- Web: 26 edits each match once on VR1574197275 and the result parses.
  `combo_jumps_check` still passes. The bridge boots clean.
- **Not verified:** a real client (the user's StarBreak was running).

### Follow-up (server, not done)

The credit low (`remaining - extra` while copies are in flight) and the
400 ms window also short the Extra Hit's damage itself: the late part of a
combo's last kick is credited with no extra. That needs a fix in
`retail_game.gd _state`, which another session is editing.

## Round 24: perf kit, item cards, Leech (2026-11-14)

### The Toaster's perf kit

USER-REQUESTED (relayed): "also plz make the perf toaster chest have the
correct items".
- Before: the stock Kick, Star and Teleport (10601-10603). The four shells'
  kits hold their best weapons with their preset modifier rolls
  (`admin_commands.gd` `preset_gear`, `PERF_EXTRA_GEAR`).
- Now (`ExtraShells::perf_gear`, `native/src/extra_shells.cpp`):
  - the Amethyst Kick (10605) with all four of its modifiers, each at the
    one step `tier_boosts` defines (the most `kick_bonus` counts): Crit
    Chance +5% (24 = 500), Crit Damage +2x (25 = 200), Leech +1 HP
    (50 = 1), Extra Hit +1 (51 = 1);
  - the Amethyst Star (10607), which takes no modifiers;
  - the Teleport (10603).
- Unchanged: the shells' body, mobility and implant gear (Frenzied
  Berserker 256, Resilient Woven 266, Resilient Plating 255, Aeonic
  Empyreals 246, Overloaded Boosters 274, Ultrites 309), 6 Super Stats, an
  Implant Slot and the keys (`RetailGame._preset_items`, which needed no
  change).
- Both Eschaton's permanent chest and `/spawn chest perf` use it. Main's
  admin-only rule for Ember/Amethyst `/give` and `/spawn` does not touch it.
- The server library needs a rebuild for Singleplayer and Oracle builds its
  own on deploy. `game/bin` was not replaced here, because another session
  builds there.

### The item cards

USER-REPORTED (relayed, with a screenshot of the Kick's card: only "Slot:
Main" and "Usable by: Toaster"): "the toaster items in the inventory still
don't have the stat descriptions. it should show the damage and stuff and
range".

- **Cause, DISASSEMBLED.** `ItemToolTip::ItemToolTip` (Mac 0x1000cdac0,
  Windows 0x4b9160, web `C7`) adds its "Slot" line, then switches on the
  item class for the base lines (`addBasePropLabel`: name, value, second
  value or -1, the item's bonus).
  - TELEPORTTHROW 15, KICK 17 and STAR 18 fall to the default case: no live
    item had those classes. The jump tables: Mac at 0x1000cf28c, Windows at
    0x65a38c.
  - The item's modifiers (CC/CD/Leech/Extra Hit) are drawn by the client
    after the switch, so they already showed. Only the base lines were
    missing.
- **Fix (client modules, BarSteak sessions only).** Right after a Toaster
  item's "Slot" line, the modules add the lines a live class would have,
  from the description the server sends:
  - **Kick:** Damage min - max, and Range. Range is the reach in native px,
    the unit of the client's own Range lines (speed x lifetime / 256 for a
    shot): 35, and 2x / 2.5x for the tiers (70 / 87).
    - `tier::kick_range` in `native/client/tier_range.h`. MEASURED Round 12:
      kicks 1-2 reach 17.5 logical px.
    - The web shows 35 for every tier, because its Kick keeps the stock
      reach.
  - **Star:** Damage min - max a touch, and Duration 3000. The ms unit is
    the client's own. Every tier keeps the stock 3 s.
  - **Teleport:** Range 375 (240 x 400 / 256, the client's own formula).
  - Each line adds the item's own STAT_DAMAGE (9) or STAT_RANGE (13) bonus,
    as the client does.
- **Where:**
  - Mac `retail_menu.cpp` `item_tooltip` / `key_val`, hook "cards":
    - `ItemToolTip` C2 at 0x1000cdac0 and `addKeyValLabel` at 0x1000d1870;
    - `addBasePropLabel` 0x1000cf2e0, `ItemLibrary::get` / `lookup`
      0x100045ac0 / 0x100045ff0, `RepeatedPtrField::Get` stub 0x10018e714;
    - offsets: desc type +0x10, class +0x24, obj +0xc8 / count +0xd0; obj
      min +0x20, max +0x24, lifetime +0x28, speed +0x2c; props type +0x8,
      statboosts +0x10 / count +0x18.
  - Windows `barsteak_client.cpp`, same names:
    - addresses 0x4b9160, 0x4bfc90, 0x4b7e60, 0x43d160 / 0x43d370;
    - offsets: desc type +0x8, class +0x1c, obj +0x90 / count +0x94; obj
      min +0x14, max +0x18, lifetime +0x1c, speed +0x20; props type +0x4,
      statboosts +0xc / count +0x10.
  - Web `inject.js` `bs_card`, called in `C7` after `V7(b,121631,...)`; its
    lines through `D7`.
    - Runtime 15: extension 1.15.0, loader `BUNDLED = 15`, `web_bridge.gd`
      15.

### Leech

USER-REPORTED (relayed): "leech on kicks doesnt wokr". Live: `healed=1` on
several lines in a row at the same HP, and later 35 -> 38 -> 39.

- **The heal was applied, but nothing was drawn.**
  - The module's `heal` control calls `PlayerCharacter::modifyHitpoints(N,
    relative, !force)` (Mac 0x1000254f0). DISASSEMBLED: no combat, action,
    Star or minimum check. Only a safe world refills to the maximum.
  - So each kick hit gave +1 HP of 120 with nothing on screen.
  - The repeated HP values are several credits arriving within one round
    trip of reports, before the first heal shows. 35 -> 38 -> 39 is the
    heals landing.
- **What Leech is in the real game.** The client's own card names it
  "Leech +N HP": `enumNames::statInfo` gives STAT_LEECH (50) the unit "HP",
  so it is a flat heal per hit, as ours is. The `noLeech` object property
  exists in the client, but no client code heals by it: the live server
  did the healing.
- **Fix (`retail_game.gd _toaster_leech`, one line):** the heal goes as the
  client's own heal, `{"statboost": {"stat": 1 (STAT_HP), "val": N,
  "increment": true}}`.
  - DISASSEMBLED Mac: `ClientWorld::handleStatBoost` -> `PlayerCharacter::
    applyBoost` 0x100026e20. For STAT_HP it calls `modifyHitpoints(val,
    increment, !increment)`, the same heal as before.
  - It then runs the boost handler -> `WorldView::handlePlayerStatBoost`,
    which draws a `PlayerBoostGraphic` over the player, as a pickup's boost
    does.
  - Every client has this: no module or web runtime is needed.
  - `increment` must be set: without it the client sets the HP to N.

### Tests

- `research/tools/wire/extra_shells_wire_check.py`, port 53740: **PASS**,
  104 checks, none failed.
  - Run on a copy of the project with the scratch-built library, since
    `game/bin` was left alone.
  - The perf chest holds the Amethyst Kick with exactly those four
    modifiers, the Amethyst Star and the Teleport, and no stock Kick or
    Star.
  - Leech arrives as two STAT_HP +1 increment boosts, and none at full HP.
- `research/tools/client_addons/toaster_card_cpp_check.py`: **PASS** for
  Mac and for Windows, 8 cases each. It compiles each module's own card
  code with the game stubbed (Windows with its 32-bit field layout).
  - Cases: stock / Ember / Amethyst Kick (Range 35 / 70 / 87, item bonuses
    passed through); Star and Amethyst Star (Duration 3000); Teleport
    (Range 375); a gun gets nothing; official play gets nothing.
  - The lines come right after "Slot", before "Usable by".
- `research/tools/web_edits/toaster_card_check.js EDITED_CLIENT`: **PASS**,
  7 cases. It runs the edited client's own `bs_card`, and checks the call
  site in `C7`.
- Web: 28 edits each match once on VR1574197275 and the result parses.
  - The "Invalid asm.js: Undefined function" warning is the unedited
    client's own.
  - `combo_jumps_check` and `extra_hit_match_check` still pass.
- Modules (`builds/verification/toaster-cards-modules/`):
  - they include round 23;
  - both compile without warnings;
  - Windows `verify_offline.py` passed, and the Windows build did not
    restage the release folder;
  - `tier_range_test` PASS.
- Boot checks on the checkout: server ready, no script errors; bridge
  listening, no errors.
- **Not verified:** any of it in a real client (the user's StarBreak was
  running):
  - the card lines' look;
  - the boost graphic for a Leech heal;
  - the Amethyst kit in the real inventory.

## Round 25: Boosters on the Toaster (2026-11-14)

USER-REQUESTED (relayed): "make toaster able to use booster and make it
functional". This undoes Round 9 ("make toaster not able to use booster").

### Which items

The booster class (ItemDescription class 21, slot 0x500, aaid `booster`)
holds four live items, all IC/FB in live (`ITEM_INVENTORY_2026-11-11.md`):
- Gliders (105);
- Volatile Gliders (106);
- Overloaded Boosters (274);
- Boosters (277).

All four are covered.

### Why a Booster did nothing on a Toaster (DISASSEMBLED, Mac 1.14.6)

- **Triggering it is generic.** `PlayerCharacter::tryMobility` /
  `doInput` use the mobility item with input 0x10, on the ground or with an
  air use left. The air uses are +0x350, refilled from +0x34c (1,
  `recalculateBonuses`) by `resetAirActions` on landing. None of this
  checks the shell.
- **`Booster::doUse` (0x100036b40) has two conditions:**
  - it acts only in the air (`attachedTerrainType` 0);
  - it needs an animation for the item's aaid in the wearer's clip:
    `WorldObject::getAnimId(getGanim("booster"))`.
- **Then the client runs a `BoosterAction`:** the found anim, looping at
  100 %, with +0x40 the obj's lifetime, +0x44 its accel and +0x48 its
  speed << 8. Its `update` moves the vertical speed (+0x124) toward that
  speed for that long, in the air.
- **Only two clips have the animation (MEASURED, base pack).** A clip's
  states are keyed by name (`booster`), by anim number (the Kick's 17-19)
  or by pose. Only `heavy` (state 3) and `fabricator` (state 4) have a
  `booster` state, which is why all four items are IC/FB in live.
  - The `toaster` clip has none, so `getAnimId` returned -1 and `doUse`
    returned before boosting.
  - The client add-on cannot add a state to a stock clip: its overlay adds
    clips and leaves the pack's own as they are.

### Fix

- **Server (`native/src/extra_shells.cpp`):**
  - `install` gives the booster-class items the Toaster as it does every
    body and mobility item: usableby IC/FB + Toaster.
  - `unequip_boosters` moves nothing now. It is still called by
    `StarBreakServer::prepared_player`, which logs what it returns.
  - `/toaster items` lists the Boosters.
  - The abilities chat now says "Boosters and Gliders included".
  - **The server library needs a rebuild.** `game/bin` was not replaced:
    the lag session builds there.
- **Client modules (BarSteak sessions only).** While a Toaster's
  `Booster::doUse` runs, a failed `getAnimId` answers the anim of its
  current pose, picked the way `WorldObject::animData` picks it every frame
  (`getFullPose`, then `VidAnimData::getAnimIdForPose`). In the air that is
  its own air pose, and the rest is the client's own boost.
  - **Mac** (`retail_menu.cpp` `booster_use` / `get_anim_id`, hook
    "boosters"):
    - hooks `Booster::doUse` 0x100036b40 and `getAnimId` 0x100055bc0;
    - `pose::getFullPose` 0x10005b0c0 and `getAnimIdForPose` 0x10000f570;
    - fields: anims +0x110, facing +0x30, pose +0xac, +0xb0, +0xb4, id
      +0x0c.
  - **Windows** (`barsteak_client.cpp`, same names):
    - hooks `Booster::doUse` 0x42f9c0 (owner +0x4) and `getAnimId`
      0x44e2f0;
    - `fullPose` 0x44e2a0 and `getAnimIdForPose` 0x40bb30;
    - fields: anims +0xd0, +0x94, +0x98, id +0x8.
  - **Web** (`inject.js`): in `Cp` (`Booster::doUse`), a failed `Hx`
    (`getAnimId`) for a Toaster (vtable 18360) takes `bs_pose_anim`: `zf`
    (`getAnimIdForPose`) with `Ix` (`fullPose`), +152, +148 and id +8.
    - Runtime 16: extension 1.16.0, loader 16, `web_bridge.gd` 16.

### What "functional" means here

- **Works:** the boost itself, the client's own, with the item's
  lifetime, accel and speed:
  - the Boosters thrust (speed -100 / -150, accel -400 / -600);
  - the Gliders climb slowly (speed -10);
  - one use in the air, refilled on landing, as on the Ironclad and the
    Fabricator.
- **Art:** the Toaster's own current-pose animation (in the air, its air
  pose). No jet or flames: there is no booster art for the Toaster, and a
  stock clip cannot gain a state through the add-on.
- **Sound:** `BoosterAction` plays none. Whatever the IC/FB `booster` states
  carry plays only on those clips.
- **Perf kit:** no change needed. The Toaster's perf chest already holds
  Overloaded Boosters (274, from the Ironclad's and the Fabricator's kits),
  which it can now wear.

### Tests

- `research/tools/web_edits/toaster_booster_check.js EDITED_CLIENT`:
  **PASS**, 9 cases. It runs the edited client's own `Cp` and
  `bs_pose_anim`.
  - A Toaster in the air gets its pose anim, looked up with animData's
    arguments.
  - The `BoosterAction` (vtable 23660) carries the item's lifetime, accel
    and speed, and the stack pointer is restored.
  - Nothing happens on the ground, with no pose anim either, for another
    shell without the state, or when the player cannot act.
  - An Ironclad keeps its own anim.
- `research/tools/client_addons/toaster_booster_cpp_check.py`: **PASS** for
  Mac and for Windows, 7 cases each. It compiles each module's own code
  with the game stubbed.
  - Cases: the Toaster's pose anim, with animData's arguments; an Ironclad
    unchanged; no pose anim gives no boost.
  - Lookups outside `doUse` are left alone, a clip that has the anim keeps
    its own, and official play is untouched.
- `research/tools/wire/extra_shells_wire_check.py`, port 53750: **PASS**,
  104 checks, none failed. Run on the project copy with the scratch-built
  library.
  - All four booster-class items name IC, FB and the Toaster.
  - A Toaster's worn Boosters stay at 0x500 after a load: nothing moved,
    nothing logged.
  - `/toaster items` lists Boosters and Gliders.
  - Its `clearable` set now includes 49 (ANIMPROPS), matching
    `client_can_clear`.
- `research/tools/wire/toaster_dispenser_wire_check.py`, port 53760:
  **PASS**, 39 checks. The abilities chat says "Boosters and Gliders
  included".
- Web: 30 edits each match once and the result parses. `toaster_card_check`,
  `combo_jumps_check` and `extra_hit_match_check` still pass.
- Modules (`builds/verification/toaster-booster-modules/`):
  - they include rounds 23-24;
  - both compile without warnings;
  - Windows `verify_offline.py` passed;
  - `build.sh` was not run, so the release folder was not touched.
- `toaster_card_cpp_check` and `extra_hit_match_cpp_check` still pass.
  Bridge boot clean.
- **Not verified:** any of it in a real client (the user's StarBreak was
  running):
  - that the boost lifts a Toaster;
  - how its air pose looks while boosting;
  - which input fires it on a Toaster (generic `tryMobility`, not seen
    live).

## Round 26: a Toaster on a client too old to keep its loot (2026-11-15)

USER-REPORTED (relayed): "acounts reported not being able to keep the loot on
toaster".

### Live evidence (the server journal, as relayed by main)

- acounts is a new account. Its client (id 6) reported `windows 2026.11.13.0109
  ... scene-layout=1 negative-rows=1`, with no `toaster-sounds` or
  `extra-hits`.
- At Home a press took an item (`RETAIL_PRESS_PICKUP 6 home:6 kit=8->9`).
- Then, as a Toaster in a mission (kit 3: Kick, Star, Teleport), there were
  178 presses over loot. Each was held for the client's kit report
  (`RETAIL_PRESS_HELD ... kit=3`), the kit never grew, and the press resumed
  (`RETAIL_PRESS_RESUMED`).

### Cause: that client sends no kit report for a Toaster

- Each module sends its kit reports (MT128/129/132) only while the local
  player is "in a shell" (`is_shell`, by the player's vtable).
- The Toaster and the Ancient were added to `is_shell` in round 3 ("Live
  reports after the deploy", 2026-11-13), after the 01:09 build.
- MEASURED, the shipped Windows zips' `barsteak_client.dll`, counting the
  Toaster vtable compare (0x68db68) and the `toaster-sounds=1` word:

  | Build | Toaster compare | `toaster-sounds=1` |
  |---|---|---|
  | 2026.11.12.1754 | none | no |
  | 2026.11.13.0109 | none | no |
  | 2026.11.13.2111 | yes | no |
  | 2026.11.13.2132 and later | yes | yes |

- So on 0109 a Toaster's pickups stay in the client's own world only. The
  server never gets them, and the next CreatePlayer (a trip, a respawn)
  gives back the server's kit without them.
- Mac (0x1001e4e00) and web (18360, runtime 10+) builds since round 3 count
  the Toaster. Other shells on the old client report their kits as before:
  hence the Home pickup.
- **Answers to main's questions:**
  - **Toaster-specific:** yes, only to old clients. Its inventory, slots and
    item classes are not involved.
  - **Windows 1736 and Mac:** they count the Toaster as a shell, so they
    report its kit.
  - **What "can't keep" means:** picked up in the client, never reported,
    then taken back at the next CreatePlayer.

### Why a new player had 0109

- The Windows package players install is a zip the user hands out; the
  server does not serve it.
  - `builds/windows-client/BarSteak-Windows-2026.11.13.0109.zip` is a
    versioned copy that fits.
  - Newer zips exist, up to `BarSteak-Windows-2026.11.14.1846.zip` here;
    1736 itself was built elsewhere.
- **0109 does auto-update, but not on the first start**
  (`native/client/updater/bs_update.h` `run`). The launcher finds the
  update (~450 MB), which is over the 48 MB `sync_limit`, and downloads it
  in the background. That start uses the installed version, and Windows
  shows no message (`CLIENT_UPDATES.md`).
- So a new install plays its first session on 0109, and the next start
  after the download uses the update.
- **The real fix for new players is the user's:** replace the handed-out zip
  with a current one.

### Fix (server; the client fix exists already)

- **`ExtraShells::old_toaster_client(module_info)`** (`native/src/
  extra_shells.cpp`): "" for a client that can save a Toaster's kit, else
  what to tell its player.
  - It can if its report 136 has ` toaster-sounds=1` (desktop, round 12b)
    or ` extra-hits=1` (all platforms, round 21), or there is no report at
    all (tests, bots).
  - The message names the version and says how to update:
    - desktop: "Close StarBreak and start it again to use the update it has
      downloaded";
    - web: "Reload the page".
  - Builds 2111 and web runtimes 10-11 are told too, though they do report
    a Toaster's kit. They are old and update themselves.
- **`retail_game.gd`, glue only:**
  - `_become_toaster` refuses a Toaster to such a client (the dispensers
    and the Home station), logged `RETAIL_TOASTER_OLD_CLIENT refused`.
  - `_warn_old_toaster_client` tells a Toaster on such a client once in
    each room, logged `RETAIL_TOASTER_OLD_CLIENT warned`. That covers a
    stored one taken from a bay, a saved one logging in, and `/shell`.
  - `_hold_press` no longer holds such a Toaster's press for a kit report
    that never comes. That was up to 1.5 s on each press near loot.
  - The call is guarded with `class_has_method`, so a library built before
    this passes everyone.

### Tests

- `research/tools/wire/old_client_toaster_wire_check.py ROOT OUT [PORT]
  [GAME_DIR]` (new), port 53790: **PASS**, 16 checks. Run on a copy of the
  project with the scratch-built library.
  - Oli (0109's report 136), a Spark, presses a dispenser: refused, told
    why with his version, still a Spark (`RETAIL_TOASTER_OLD_CLIENT
    refused`).
  - On a current module the dispenser makes him a Toaster, nobody warns
    him, and his press over loot he dropped is held, with the pickup
    counted.
  - Back on the old module (report 136 again) he is told once in each room
    he enters, and his press over loot is not held.
  - Its client sends `vid` in its state replies, as a real client does.
- `toaster_dispenser_wire_check.py`, port 53800: **PASS**, 39 checks. Ann
  now sends a current module's report 136 (`toaster-sounds=1`).
- `pickup_targets_wire_check.py`: Ann now sends `toaster-sounds=1
  extra-hits=1`, as current Mac modules do. Its Home bay count is now "4
  or more": the Home session widened the room to 5.
- Boot check on the checkout's own (older) library: ready, no script
  errors, thanks to the `class_has_method` guard.
- **Not verified:** a real client.

## Round 27: Windows add-on clips (2026-11-16)

USER-REPORTED (relayed): "windows players like a new spark also reported not
being able to see the new toaster textures".

### Evidence

- The live journal (via main) had Windows 2026.11.15.1736 report
  `... toaster-sounds=1 extra-hits=1` with no ` addon-clips=` (and no
  `derelict-art=1`).
- Mac and web runtime 18 report their clips, Toaster maps included
  (`toaster:kick2`, `toaster:xmas`, ...).
- The Windows module appends its added clips to report 136 just as the Mac
  one does (`added_clips_word`), so the overlay merged nothing on that PC.
- The add-on itself is the Mac's: the same `overlay.bpb`, Toaster maps
  included, shipped in the Windows release (`client-addons/
  superior_implants/` in the manifest).
- The Windows overlay had never run on a Windows PC (`SUPERIOR_IMPLANTS.md`).
  The VM can't be used now: it is encrypted, needs the Fusion app driven
  with the user's approval, and shares the user's Steam session.

### Possible causes (static), and what changed

1. **A module started after the game made its texture loader.** The overlay
   joins the pack through `dataVersion.bpb`, which `TextureLoader`'s
   constructor reads once (`TextureLoader::get`'s static; guard variable at
   0x696d28, MEASURED from the exe's symbols).
   - `BarSteakLaunch.exe` injects the module into the suspended game, which
     is early enough.
   - SBPE's BarSteak plugin (`sbpe_plugin/barsteak.py`) loads it from
     inside the running game (`ctypes.CDLL`, `barsteak_init`), which may be
     too late.
   - **Now detected** in `load_addons` (the guard is already set):
     `addon-state=late`, and a log line saying to start from Steam.
2. **Report 136 sent before the merge.** Texture loads run on another
   thread, and the report goes out once, when the server asks for the
   account name.
   - **Now** `note_added_clips` sets `module_report_due`, and the next Delta
     sends report 136 again with the clips. The server keeps the newest one
     (`starbreak_server.cpp`, `STARBREAK_CLIENT_MODULE`).
3. **A non-ASCII Windows profile folder.** The add-on page went to SDL
   through `ascii_path`, which fails without 8.3 short names; the merged
   dataVersion and descriptor in `%TEMP%` did the same.
   - **Now** the page (and the Derelict images, as the Derelict session
     asked) goes to SDL as UTF-8 (`utf8_path`: `IMG_Load` ->
     `SDL_RWFromFile` takes UTF-8).
   - The `%TEMP%` copies `FileUtil::readFile` opens use the ANSI code page
     when the name survives it, else `ascii_path` (`ansi_path`).
4. **Anything else is now named.** While no clip was added, report 136
   carries ` addon-state=<why>`, the last step that stopped it:
   - none (no add-on beside the module), off, bad-files, bad-fragment;
   - late, img-load-differs;
   - add-image, pending (listed; its pack not read yet);
   - merge-failed, write-failed.

   Each also has a log line. The next Windows player's
   `STARBREAK_CLIENT_MODULE` line in the journal says which.

### Where

- `native/client/windows/barsteak_client.cpp`, edited on top of the
  Derelict session's version (agreed with it):
  - `TextureLoader_guard`;
  - `set_addon_state` / `addon_state_word`;
  - `note_added_clips` sets `module_report_due`;
  - `module_info_text` / `send_module_report` (report 136 split out of
    `report_account_name`);
  - the re-send in the Delta handler;
  - `utf8_path` / `ansi_path`;
  - the states in `load_addons`, `addon_read_redirect` and the IMG_Load
    check;
  - `derelict_upload` takes `utf8_path`.
- `native/client/windows/verify_offline.py`: `TextureLoader_guard` checked
  against "guard variable for TextureLoader::get()::textureLoader".
- `research/tools/client_addons/test_windows_derelict_draw.py`: a
  `utf8_path` stub beside its `ascii_path`.
- No server change: report 136's extra word is only logged.
  `has_addon_clip` reads ` addon-clips=` only, and `old_toaster_client`
  looks for its own words only.

### Tests

- `research/tools/client_addons/windows_addon_report_check.py ROOT` (new):
  **PASS**, 9 checks. It compiles the module's own clip list, state,
  `note_added_clips`, `module_info_text` and `send_module_report` with the
  Windows calls stubbed.
  - The version from the VERSION file and the capability words.
  - With no clip, ` addon-state=none`, then the last state set (late).
  - Clips after a report make one due; the next report names them, with
    no state word, and clears the flag.
  - The same clips again make nothing due; a new one does.
- The Windows DLL compiles without warnings. `verify_offline.py` passes: 104
  symbols, the hooks, the add-on paths, the Derelict calls.
- `test_windows_derelict_draw.py` passes.
- `toaster_card_cpp_check`, `toaster_booster_cpp_check` and
  `extra_hit_match_cpp_check` still pass.
- **Not verified:** a Windows PC. Whether the add-on art now shows depends
  on which cause it was; `addon-state` will say.

## Round 28: the Toaster's gear spawned like other items, and in chests (2026-11-16)

USER-REPORTED (relayed): "it says only admins can spawn the toaster items for
some reaosn. they also cant be spawned in chessts".

### Spawning

- **Why it was admin-only (a deliberate rule).** On 2026-11-14 the user
  asked: "make it so that only admins can spawn items not in the real game.
  like superior implants, and incendiary on swarm cluster and hydra".
  - `retail_commands.gd` (`NOT_REAL_EXTRA_GEAR`, `not_in_real_game`)
    applied that to the Ember and Amethyst Kick and Star too, since the real
    game never had them.
  - The new report asks for the opposite for the Toaster's gear, and the
    later request wins.
- **Now** `NOT_REAL_EXTRA_GEAR` is gone and `_extra_shell_give` has no admin
  check. Whoever may `/give` other items (admins and semi-admins) may
  `/give` any Toaster gear, with the modifiers typed.
- **Unchanged:** Superior implants, the command-only modifiers and the
  Motley's stacked Spin Time stay the admins' (`not_in_real_game`).

### `/spawn chest`

- **Cause.** `/spawn chest` reads its items through the Godot item model
  (`admin_commands.gd _spawn_command`, `Items.match_tokens`), which has no
  Toaster gear: "Unknown item near 'amethyst'".
- **Now** `ExtraShells::chest_spawn_split` splits a `/spawn chest` line:
  - its Toaster gear (each name and the modifiers typed after it, read by
    `give_gear`, so its errors are `/give`'s);
  - the rest, which the model reads as before.
- `RetailCommands.run` adds the gear to the chest as `{"native":
  ItemProperties}` entries and names it in "Spawned a chest: ...".
  `_offer_chest` sends such an entry as it is.

### Chests

Standard gear only, as the rest of a shell's line.

- **No exotics:** the Toaster has no zone exotics. (Since Round 30 the
  stock Kick is one: a tier-1 boss exotic.)
- **Not from its dispensers:** the dispensers are the Spark-to-Toaster
  step.
- **Pools, by damage against the live families.** MEASURED from the
  sc_reference catalogue: T1..T5 of the Repeater, Skein, Sledge, Aesc and
  Dancer lines deal 1.0, 1.29-1.43, 1.57-1.86, 1.86-2.29 and 2.14-2.71x
  their T1 line (their min + max).
  - **Tier 1:** the stock Kick, Star and Teleport (x1).
  - **Tier 4:** the Ember Kick and Star (x2; Ember was made "2 times as
    much range and damage as the stock").
  - **Tier 5:** the Amethyst Kick and Star (x2.5).
  - The Toaster has no tier 2-3 gear, so those pools are unchanged.
- **Rates.** `STANDARD` draws one of its tier's 20 lines uniformly
  (MEASURED: the recorded chests drew every line of their tier). Each
  Toaster line joins its tier's pool as one more line, which is
  `ExtraShells::chest_lines`.
  - A standard draw is a Toaster item 3 in 23 at tier 1 (EFB, EFF) and 2 in
    22 at tier 4 (ETL, EGY, the Derelict) and tier 5 (the Star Cathedral).
  - Each other line goes from 1/20 to 1/23 or 1/22 of draws.
  - That is the share a shell's lines have: about 4 of 20 each.
- **Modifiers.** A tier Kick rolls the chest's standard count, as standard
  gear does (`standard_mod_count`). That is N-1..N for a source of loot
  tier N, and 0-4 in the Cathedral.
  - The modifiers are drawn from its own four (Crit Chance +5%, Crit
    Damage +2x, Leech +1 HP, Extra Hit +1), each once at its step, so at
    most four (`ExtraShells::chest_item`).
  - The Stars and the stock gear take none, as items without modifier
    specs.
- **Godot game unchanged.** Only the original-client server turns it on
  (`MissionChests.extra_shell_gear`, set in `retail_game.gd` start, as
  `uc_in_chests`), because its client has the Toaster's items.

### Files

- `native/src/extra_shells.cpp` and `.h`: `chest_spawn_split`,
  `chest_lines` and `chest_item`. The server library needs a rebuild.
- `game/server/retail_commands.gd`: the admin check and the
  `NOT_REAL_EXTRA_GEAR` const are gone; the `/spawn chest` split is added.
- `game/server/retail_game.gd`: the `native` branch in `_offer_chest` and
  the `extra_shell_gear` line in start. Both are guarded by
  `class_has_method`, so an older library adds nothing.
- `game/scripts/world/mission_chests.gd`: `extra_shell_gear` and the
  Toaster lines in `_add_standard`.
- `game/tools/toaster_chest_drops_verify.gd` / `.tscn` (new).
- `research/tools/wire/toaster_spawn_rules_wire_check.py` (new).
- `research/tools/wire/semi_admin_wire_check.py`: a semi-admin's Ember Kick
  and Amethyst Star `/give` now works.

### Tests

- `toaster_chest_drops_verify` (headless, scratch library): **PASS**, 18
  checks.
  - Off: no Toaster gear in 600 ETL chests.
  - On, 800 chests per family: only the tier's lines, each seen, at one
    line's share of the standard draws.
    - EFB 0.129 (expected 0.130); ETL 0.096, EGY 0.091 and SC 0.095
      (expected 0.091); EFC and EUB none.
    - Every tier Kick's modifiers are its own, distinct, at their step,
      within the chest's count; the rest have none.
  - `chest_spawn_split`: the Toaster's two items and the model's rest; a
    lone Teleport; `/give`'s error for "kick extra hit"; a regular line
    untouched; not a chest command, nothing split.
- `toaster_spawn_rules_wire_check.py` (port 53820, Bob a semi-admin, Cy a
  regular player): **PASS**, 10 checks.
  - Bob's `/give` of the Amethyst Kick (cc, leech), the Ember Star and the
    Ember Kick (extra hit): each spawned with exactly what he typed.
  - Superior Armites: still "Only admins can spawn".
  - `/spawn chest amethyst kick extra hit kantikoy repeater ember kick`:
    one 3-item chest (types 31, 10604, 10605; the Amethyst with Extra Hit),
    and the message names all three.
  - Cy's `/give amethyst kick` is refused exactly as Cy's `/give kantikoy
    repeater` is.
- `semi_admin_wire_check.py` (port 53830): **PASS**, with a semi-admin's
  Ember Kick and Amethyst Star `/give` now expected to work.
- `extra_shells_wire_check.py` (port 53840, the scratch library): **PASS**,
  104 checks.
- Boot check of the checkout with its own (older) library: ready, no
  script errors.

## Round 29: Leech on the combo's last hit, always counted (2026-11-16)

USER-REQUESTED (relayed): "Make toaster only leech on the last hit of its
combo. And make sure th eleech always gets counted".

### The last hit

- **The combo** (Round 22, DISASSEMBLED): three kicks, each chained only
  after the one before connected. The third kick (chain index 2) is the
  finisher: `KickAction::update` starts its 200 ms lunge (timer -1 -> 200)
  on the frame it connects.
- **Its damage** (DISASSEMBLED Mac 1.14.6 `Kick::doUse` 0x1000471ae: `cmpl
  $0x1, %r12d; jg` -> `DamageGenerator::scale(0x12c)`): chain index above 1
  deals 300 %. The first two deal 100 %.
- **Its states** (MEASURED, the base pack's `toaster` clip, `State.param`):
  kick 1 = states 4-9 (param 17, 264 ms, 3 frames), kick 2 = 10-15 (18,
  264 ms, 4 frames), **the third kick = 16-21 (19 = SLASH3, 462 ms, 7
  frames)**, 22 = a short kick-1 pose (17, 132 ms). `toasterstar` has its own
  (14-18), which are the Star's, not the Kick's.

### The amount (USER-DECIDED: exactly 1 HP)

- **USER-CORRECTED 2026-11-17 (relayed), after snap37 went live with 3:**
  "toaster is only supposed to leech 1 hp on its third hit not 3". The
  finisher now heals **exactly 1 HP**, the card's "Leech +1 HP"
  (`ExtraShells::finisher_leech`: 1 with any Leech on the worn Kick, 0
  without; one constant, FINISHER_LEECH_HP).
- The first version paid L x 3. That reading came from the finisher's 300 %
  damage scale and from three per-hit heals in a full combo. The user's rule
  replaces it. The 3 came from that constant alone: there was no per-hit
  sum and no triple credit (the logs showed one `leech=3` per combo).
- The real game's Leech is a flat heal per hit: the client's card gives
  STAT_LEECH (50) the unit "HP" (Round 24).
- One heal per third kick, however many targets it hits. A whiffed third
  kick heals nothing. Kicks 1 and 2 heal nothing.

### How it is counted

- **Modules (Mac, Windows, web runtime 19):** on the finisher frame (the
  Round 22 hook, `kick_update` / web `wt`), for the client's own Toaster,
  they send the reserved chat line `/__barsteak finisher` on the world
  client the last Delta came through. Report 136 says `finisher-leech=1`.
- **Server (`retail_game.gd _text`, first thing):** the line goes to the
  combo tracker (`ExtraShells::combo_claim`, native). Each state report's
  Toaster state goes to `combo_report` (`_toaster_sound`).
  - A third-kick state entered (or started over: `pos` falls) opens the
    next window.
  - A claim during the window, or within 400 ms after it with no new kick
    since, is paid at once, once per window.
  - The server reads texts before state replies in each frame, and the line
    is sent at the hit, possibly before the report that shows the third
    kick. So a claim with no window open waits up to 1 s for the next one
    (at most 4 wait). A claim that matches nothing is logged
    `RETAIL_TOASTER_FINISHER_UNMATCHED`.
- **Clients without the line** (modules from before this round): a kick hit
  credited while the third kick is the state (or within 400 ms, no new kick
  since) claims it (`source=credit`), once per window. Such a client still
  loses the heal when its finisher's hit is never credited (below).
- **The heal** (`_toaster_leech`): the whole amount is always sent, as the
  client's own heal (StatBoost STAT_HP, increment). DISASSEMBLED Mac 1.14.6
  `PlayerCharacter::modifyHitpoints` 0x1000254f0: the new HP is `min(hp +
  val, max)`, never below 0, so it never overheals. The log's `healed=` is
  only the estimate from the server's copy of the HP.
  `RETAIL_TOASTER_LEECH <id> leech=N healed=H hp=a/b source=module|credit
  combo=W`.

### Silent drops this removes

- **Capped by a stale HP.** The heal was capped by the server's copy of the
  HP, which is the client's last report and can be a round trip old. With
  that copy at full (a hit taken since), the heal was dropped (`healed=0`,
  nothing sent). Now it is always sent.
- **The hit not credited.** The old leech counted credits only. Every
  `continue` in the credit loop lost it:
  - the target already dead on the server (its own earlier credit, a
    teammate's);
  - absent or refused objects;
  - damage pools;
  - a co-op reply whose view is not acknowledged (`ack < 0`);
  - a drop already credited (`fresh <= 0`).
  The module's line does not depend on any credit, so none of these apply.
- **Late replies.** Credits more than KICK_CREDIT_MS (400 ms) after the last
  kick state got no leech (lag, a catch-up burst). The line is read in
  stream order, and its window match does not depend on when the credit
  arrives.
- **Room hosts:** the hub relays every frame of a relayed client to its host
  (`relay_frame_in`), report 136 included, and the host gets the module
  info at attach. The line, the reports and the heal all go through the
  host.

### Files

- `native/src/extra_shells.h/.cpp`: `is_finisher_state`, `finisher_leech`,
  `combo_report`, `combo_claim`.
- `game/server/retail_game.gd`:
  - `_text` (the line, first);
  - `_toaster_sound` (`_toaster_combo_report`);
  - the credit loop (the per-hit leech replaced by the credit claim);
  - `_toaster_leech` (always sent, logged with its source);
  - the helpers `_has_combo`, `_finisher_module`, `_toaster_combo`,
    `_toaster_combo_report`, `_toaster_finisher_claim`,
    `_toaster_combo_claim`, `_toaster_finisher_leech`.
- `native/client/retail_menu.cpp` (Mac) and
  `native/client/windows/barsteak_client.cpp`:
  - `finisher_world_client`, set in `delta`;
  - the line in `kick_update`;
  - `finisher-leech=1` in report 136.
- `game/web/barsteak-web-extension/inject.js`:
  - the `bsFinisher` import;
  - the line in `wt`;
  - `R.finisher`;
  - report 136.
  Runtime 19; `loader.js` BUNDLED 19, `manifest.json` 1.19.0, README.
  `web_bridge.gd` CURRENT_RUNTIME left alone (still 17). The bridge reads
  the served `inject.js`'s RUNTIME (`served_runtime`) and uses this constant
  only as a fallback. The file also holds web-account changes that are not
  to be deployed.

### Calls made on best judgment (the user away: "do what is best")

- The amount: first L x 3; corrected by the user to exactly 1 HP (above).
- One heal per third kick, not one per enemy it hits.
- At full HP the heal is still sent and drawn. The client clamps it.
- Modules from before this round keep a credit-based fallback, not nothing.
- A duplicate line waits 1 s for another third kick, then lapses. It can
  never pay a window twice.

### Tests

- `game/tools/toaster_finisher_leech_verify.tscn` (the combo tracker,
  native): **PASS**, 23 checks.
  - The third kick is states 16-21 only. Leech 0/1/2/5 pays 0/1/1/1.
  - The claim at the hit is paid once per third kick. A claim read before
    the third kick's report waits for it and is paid there.
  - A whiffed finisher pays nothing; the next combo that lands pays.
  - A burst of two combos' claims pays both, each in its window.
  - Credit fallback: kicks 1 and 2 pay nothing; the third kick's first hit
    pays and its second does not; 300 ms after the kick it still pays,
    500 ms after it does not, and not once the next combo has begun.
  - Limits: at most 4 claims wait; a claim older than 1 s pays nothing.
  - 20 combos with claims at every report: each third kick paid exactly
    once.
- `research/tools/client_addons/finisher_line_cpp_check.py` (each module's
  own `kick_update` compiled with the game stubbed): **PASS**, 9 cases each
  for Mac and Windows.
  - The line goes once, on the frame the client's own Toaster's third kick
    connects, and the jumps come back.
  - Nothing for: the swing before a hit; kicks 1 and 2; the lunge counting
    down; another player's Toaster; a non-Toaster; official play.
  - No world client yet: no line, and the jumps still come back.
- `research/tools/web_edits/combo_jumps_check.js`: **PASS**, 6 checks. The
  edited `wt` calls `bsFinisher` once, with the Toaster, only when the
  third kick connects.
- Web: 30 edits each match once on VR1574197275 and the result parses.
  `extra_hit_match_check`, `toaster_card_check` and `toaster_booster_check`
  pass.
- Modules: Mac (x86_64) and Windows (i686 mingw, `build.sh`'s flags, built
  to scratch; the release folder untouched) compile without warnings.
  Windows `verify_offline.py`: passed, 110 symbols. `toaster_card_cpp_check`,
  `toaster_booster_cpp_check`, `extra_hit_match_cpp_check` and
  `windows_addon_report_check` pass.
- `research/tools/wire/toaster_finisher_leech_wire_check.py` (port 53960:
  the hub with one room host, two synthetic Toasters wearing an Ember Kick
  with Leech +1, combos reported as the clip's real states 4 -> 10 -> 16 ->
  0): **PASS**, 27 checks.
  - Ann (`finisher-leech=1`), on the dummy:
    - three kicks hit (25, 25, 75 credited): one heal of 1 after the third
      kick, none on kicks 1-2, one StatBoost +1 (+1 HP in all for the
      combo);
    - her line read before the third kick's report: paid there, once;
    - a whiffed third kick: none;
    - a third kick with no credit at all (its target gone): still 1;
    - the line twice: one heal, the second claim lapses (logged);
    - two combos: two heals;
    - at full HP: still sent (+1), logged `healed=0`.
  - Bob (a module from before this round: `extra-hits=1`, no line): one
    heal from the third kick's credit, none before. Two hits in one third
    kick: one heal. Kicks 1-2 hit and the third misses: none.
  - Co-op in one EGY room (Bob `/tp Ann`): each kills an enemy with the
    third kick (its last HP reported gone). One heal of 1 each: Ann's from
    her line, Bob's from the killing credit.
  - Through the room host (Ann `/map sc`, relayed): three combos, the first
    and third connecting -> two heals of 1, the line handled by the host.
  - No script error in any process's log; no other claim unmatched.
- `extra_shells_wire_check.py` (port 53980), its Leech checks moved to this
  rule: **PASS**, 107 checks.
  - First-kick hits: none.
  - The third kick's two hits: one `leech=1 healed=1 source=credit` and one
    StatBoost +1.
  - At full HP: `healed=0`, +1 sent.
- Boot checks: the scratch library and the checkout's own (older) library
  are both ready, with no script errors. With the older library the
  finisher Leech is off (`_has_combo`), and the per-hit Leech is gone too.
  The deploy's library build carries the new methods.
- **Not verified:** any of it in a real client (the user's StarBreak may be
  running; no test client launched):
  - the line from the real `KickAction::update` frame;
  - the heal's graphic at full HP.

## Round 30: the Kick is an exotic (2026-11-21)

USER-REQUESTED 2026-11-21 (relayed): "also make the toaster kicks an exotic
item plz". The real game has no Toaster and so no Toaster exotic. The zones
and the rate below are INFERRED.

### The item

- The stock Kick's ItemDescription (10601) now carries `build` 1,
  `ITEMBUILD_EXOTIC` (wire schema `ItemBuild`: STANDARD 0, EXOTIC 1).
  - Every live exotic carries `build` 1. MEASURED: the Skiff and Blink rows
    in sc_reference.
  - The client takes the item's exotic standing from this field: the exotic
    colour in its tooltip and on the ground. That is INFERRED from the live
    exotics; it has not been seen with the Kick in a real client.
- The rank word (Modified..Prototype) still comes from the modifier count.
  The stock Kick takes no modifiers, so it shows as a plain exotic "Kick".
- Its art, numbers and starter-kit place are unchanged. A new Toaster's
  starting Kick is the same item, so it is an exotic too.

### Drops

- `ExtraShells::chest_lines(1)` is now only the Star and Teleport. The Kick
  is no longer a standard line.
- `ExtraShells::chest_exotics(family)` gives the Kick weight 1 in `efb`, `fb`
  and `eff` (`ff_run` is family `eff`). These are the tier-1 zones it
  dropped from as standard gear.
  - Weight 1 is the rule `MissionChests.EXOTICS` follows for an exotic that
    no recording holds.
  - `MissionChests._add_exotic` adds it to the family's list when
    `extra_shell_gear` is on (the original-client server only) and drops it
    as `{"native": ...}`.
- Per exotic draw, the Kick is: EFB 1/7, FB 1/8, EFF and FF 1/16.
- Per boss chest, at least one Kick:
  - EFB about 37 % (3 exotics);
  - FB about 23 % (2 exotics);
  - EFF about 18 % (3 exotics).
- It drops only from boss chests, as every exotic does. It used to drop from
  tier-1 midboss chests too.
- The other exotics of those zones get slightly rarer. For example, EFB's
  Triad goes from 2/6 to 2/7 per draw.

### Not changed

- **The Ember and Amethyst Kicks** stay standard tier-4 and tier-5 lines,
  with modifiers. The request named "the toaster kicks". Whether it meant
  the upgraded Kicks too is open. They are the Toaster's tiered standard
  gear, so they were left as they are.
- **The Godot game:** it has no Toaster gear, and `extra_shell_gear` is off
  there.

### Files

- `native/src/extra_shells.cpp` and `.h`: `ITEMBUILD_EXOTIC` on the Kick,
  `chest_lines(1)` without it, and the new `chest_exotics`.
- `game/scripts/world/mission_chests.gd`: `_add_exotic` and the
  `extra_shell_gear` comment.
- The macOS template_debug library was rebuilt and moved into `game/bin`
  (temp name, then `mv -f`, 14:34). The pending `fullrun_ff.cpp` (map-ff)
  was compiled into it as well. The Windows, web and release libraries were
  not rebuilt.

### Tests

- `toaster_chest_drops_verify`: **PASS**, with new checks for:
  - the Kick at `build` 1, and the Ember/Amethyst, Star and Teleport at 0;
  - a real StarBreakServer describing it as `build` 1;
  - no standard line is the Kick;
  - boss exotic share over 600 chests per zone: EFB 0.142 (expected
    0.143), FB 0.129 (0.125), EFF 0.061 (0.062), and 0 in EFC, ETL and SC;
  - no Kick in 200 midboss chests;
  - none with `extra_shell_gear` off.
- `mission_drops_verify` 287/287. `mechanized_macron_verify` 27/27 on the
  new library.
- Server boot: 0 SCRIPT ERROR / Parse Error, READY, ExtraShells installed.
- **Not verified:** a real client showing the Kick's exotic colour.

## Known limits

- **The Ancient's body needs the client add-on.** `tutorial.ancient` lives in
  the tutorial pack, which the client loads only as a zone's pack
  (`TextureLoader::loadCurrent`), and we have no tutorial zone. USER-REQUESTED
  2026-11-13 ("yea do tat"): the `base` client add-on
  (`research/tools/client_addons/build_superior_base.py`, FOREIGN) now also
  carries `tutorial.ancient` under its own name -- the clip byte for byte with
  its sprite indices moved, its 360 sprites copied from the tutorial pack's
  matching form into `base`'s last page (4153..4512, after the ten Superior
  implants', which keep 4143..4152): both forms fit (`.d` base.1, `.m`
  base.m0.3). `verify_superior_base.py`: PASS 26/26 (the clip byte for byte,
  every pixel the pack's, no overlaps, stock untouched). Rendered from the
  add-on's base it is pixel-identical to the tutorial pack's. A client without
  the add-on (stock Steam StarBreak, an old package) still draws no body.
  **Ships with the next package build / deploy** (their scripts rebuild the
  add-on): not rebuilt, published or deployed here.
- No loot icon exists for the Kick or the Star (no `loot-*` clip), so their
  inventory icons are blank.
- Toaster: MK I and the HP/ammo columns are the live window's; the later
  columns of the other six stats, its size and its gear's damage are guesses.
  A screenshot of a higher-MK Toaster's Character window would settle the steps.
- Not run in the real client: the user's StarBreak was running at every check
  (`pgrep -x mvmmoclient`).

## Tests

`research/tools/wire/extra_shells_wire_check.py ROOT OUT [PORT]`: the real
server and one synthetic native-protocol client in Eschaton.
2026-11-13, port 53250: **PASS 27/27** --
- login: DescribeChar carries 1/2/3/4/5/6 with the values above; the four gear descriptions;
- `/shell toaster`: CreatePlayer playertype 1, type 4, Kick + Star, 70/70 HP, ammo 3
  (re-run after the live window's stats, port 53252: PASS 27/27, now 50/50 HP, ammo 2,
  the lists HP 50..90, ammo 2 3 3 4 4, MK I speed 90, jump 195, crit 200, crit x 300);
  after the slot recount (values unchanged), port 53253: PASS 27/27;
- the dummy credited 25, 75, 12 (a Kick, the third hit, a Star touch) from state replies (`LAT_CREDIT fresh=`);
- `/set mk 3` refused on the Toaster, no CreatePlayer;
- `/shell ancient`: type 6, 1000/1000 HP, ammo 10, Gun + Grenade; 400 and 6000 credited;
- a Home bay press as the Ancient: refused, the unchanged avatar re-issued (`RETAIL_BAY_PRESS_REISSUED`);
- `/shell back`: the Wildfire with its own seven-item kit; again: "No shell is set aside";
- no script errors in the server log.

Regression: `research/tools/wire/shell_switch_wire_check.py` (Home bays and
screens, port 53251): PASS (its overall verdict; 28 checks seen, none failed).

The synthetic client stands in for the real one's prediction (it lowers the
dummy's HP by the stated amounts); the real client's Kick / Star / gun /
grenade behaviour is DECOMPILED, not watched.

Library: macOS template_debug rebuilt and installed into `game/bin`
(2026-11-13 15:37). macOS release, Windows and web libraries not rebuilt;
Oracle builds its Linux library on deploy.
