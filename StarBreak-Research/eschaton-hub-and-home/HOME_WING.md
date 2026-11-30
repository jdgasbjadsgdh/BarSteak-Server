# Home's storage room, one column wider: a fifth bay, two more chests and the Toaster's screen

## The requests

- **First design** (USER-REQUESTED 2026-11-13): "put the toaster dispenser in the home, and expand the home to accomate it. add in extra chests too, just make the left side of the home larger".
  - It was built as a whole second storage room on the left, with chests 8..15 and a dispenser.
  - It was live from 23:53 that day.
- **Its replacement** (USER-REQUESTED the same day, relayed by the main session): "I just want the right side of the home area, where all the chests and shell creation thingies are to be expanded just to accomodate 2 extra chests and the extra spawner. It should look more normal that way."
  - The left side is back to the live original.
  - The storage room is one column wider.
  - The extra chests are owned by everyone ("Free and unlocked", USER-DECIDED the same day).
- **Then, the same day:** "add another shell stoarge too", a fifth bay in the new column.

Labels: MEASURED, DECOMPILED (Mac client 1.14.6, a scratch copy; the Steam install untouched), INFERRED, USER-REQUESTED. Units: logical px (2 client px, 512 mp). Repo rule: AGENTS.md, "StarBreak art reference rule".

Code:
- **Layout:** `game/scripts/home_wing.gd`, which holds the data.
- **room.gd:**
  - `home_wing`, set before the room enters the tree;
  - `_home_solids`;
  - the longer ledges and bounds;
  - chests 8 and 9;
  - `_home_wing_art`, the art crops, which also hides the stock storage art;
  - the starfield area.
- **The station:** `game/server/retail_toaster_station.gd`.
- **retail_game.gd glue:**
  - `ensure_room` builds the room and the station (logs `RETAIL_HOME_WING`);
  - the station's art row, per Home owner;
  - `_use_toaster_station`, which calls the shells session's `_become_toaster` and then plays the screen's ANIM_INTERACT.
- **Saves:** `retail_character.gd` `STASH_KEYS`.
- **Native:** `starbreak_server.cpp` `STASH_CHESTS` and `rehome_stash`.
- **The add-on clip:** `research/tools/client_addons/build_toaster_screen.py` builds `toasterscreen`, and `build_superior_base.py` `TOASTER_SCREEN` ships it.
- **Off switch:** `BARSTEAK_HOME_WING=0`. Only the original-client server builds it; the Godot game's own Home is unchanged.

## Reference (MEASURED)

Home's geometry (`room.gd`) was authored from live Home captures at exactly 2.000 capture px per logical px (`RESUME_HERE.md`, 2026-09-02).

**The storage room:**
- Interior x 847..1264, y 200..568, with walls 16 thick.
- Its art is `home.workroom2`: one sprite (13) of 835 × 740 client px, anchored at its floor centre (1056, 568), so x 847.5..1265.
- Columns stand 80 apart (960, 1040, 1120, 1200):
  - the bays on the top shelf (296);
  - the creation screens (`home.bd1/2/3/5`) on the middle shelf, feet 407;
  - the stash chests on the bottom shelf (feet 487) and on the floor (568).
- Its three shelves start at x 911 (y 296, 408, 488) and run into the right wall.

**A creation screen** is 145 × 160 client px (72.5 × 80) and has three parts: the frame (sprite 30), the glass (128) and the figure (186 for the Wildfire, at 40 % alpha).
- State 1 (param 55, ANIM_INTERACT, 2112 ms for `home.bd1`) is the pod filling.
- The client has no Toaster screen: `home.bd4` and the locked twins `home.bdd*` draw the Wildfire's figure.

**`toasterspawner`** (the shells session's tall Toaster spawner) is `home.soldierdispenser`'s frame, solid over about 116 logical px. Under the bays' shelf the screens have 95 px, so it does not fit there.

## The layout

| | before | after |
|---|---|---|
| world x | 0 .. 1280 | 0 .. **1360** |
| storage room interior | 847 .. 1264 | 847 .. **1344** |
| stash chests | 8 (0..7) | **10 (0..9)** |
| creation screens | 4 | 4 + the Toaster's |
| shell bays | 4 (slots 0..3) | **5 (0..4)** |

**INFERRED** (ours; the live room was never wider): one more column, 80 px further out at x 1280.
- **Walls and ledges:** the right wall moves to x 1344..1360, and the ceiling, floor and three shelves are each 80 longer.
- **The new column** holds a fifth shell bay on the bays' shelf (feet 296, slot 4), the Toaster's screen on the screens' shelf (feet 407), and stash chests 8 (bottom shelf, feet 487) and 9 (floor, 568).
- **The art:** the stock sprite is hidden, and drawn instead as three crops of itself at its own depth (z_index 1). They don't overlap, so the screens, bays and chests stay in front of them as before.
  - x 847.5..1112 is drawn where it was.
  - 1032..1112 is drawn again at 1112..1192.
  - The right part, 1112..1265 (the pipe and the shelves' ends), moves out 80 to 1192..1345.
  - The seam is at x 1112, where the art repeats best at an 80 px period (MEASURED: mean difference 2.4 levels, the lowest between 990 and 1190).
  - The crops are scene draws (`barsteak.tex`), as Home's walls and starfield already are.
- **Nothing else moves:** the left side, the alcove, the hallway, the bays, the four screens, chests 0..7, the exit and the arrival (800, 464).

### The Toaster's screen

- **The clip:** `toasterscreen` is `home.bd1`'s clip (both states, frame for frame) with its figure (sprite 186) replaced.
  - The new figure is the original artist's Toaster silhouette, from the Home pack's own `home.toasterdispenser` tube front (sprite 60).
  - It's scaled to the Wildfire figure's height (38 client px) and drawn in that figure's colour, with its bottom centre where the Wildfire's is.
  - It ships in the desktop add-on overlay (Mac, Windows). The web's patched base page has no room.
- **Who sees it:**
  - The server publishes it as the station's art row, z −2 like the other screens, when the Home's owner's client reports the clip (report 136 " addon-clips="). A Home is its owner's alone.
  - A client without it is sent no art, never an unknown vid; its tooltip still names the Toaster.
  - **Its body covers all its art:** both states' frames, MEASURED from the built clip at −60.3..53.8 × −83..0 about the feet. The body is ±61 × 84, centred on the feet, so the client draws all of it whenever any of it is on screen (`EDGE_CULLING_2026-11-13.md`). Terraintype and blocktype are 0.
- **Interaction:** the box is the screens' own (`ShellStorage.HOVER_RECT`, 64 × 96). The interaction is `ExtraShells.dispenser(4)`'s CHARACTER (chartype 4, requiredplayertype 2).
- **A press:**
  - It goes to the shells session's `_become_toaster`.
  - On success the screen plays state 1 once (2112 ms, not looping), then idles on state 0 (66 ms, looping), as the other screens do when they make a shell.
  - It's never used up.

### Stash chests (DECOMPILED)

- **Chest slots:** the client's stash window gives chest n the slots `((n | 0x10) << 8) + 0..5` (StashWindow ctor 0x1000cbc10), so 16 chests at most. The server's stash test, (slotpos & 0xf000) == 0x1000, covers the same 16.
- **Opening a chest:** a press with an `openstash` reaction opens that page with no check (PlayerCharacter::doReaction 0x100025194).
- **Slots shown:** the page shows 6 slots only if bit n of `numstash` is set (PlayerCharacter::getNumPos 0x100026ca0, Player::hasStash 0x100053420).
- **Auto-placement:** the client only places items into the page that's open (getEmptySlotPos 0x100026650). A chest no Home shows takes nothing.
- **How live did it:** live Home chests were the client's own `Stash` objects (foreignclass 2). An unowned one draws `home.stashd` and offers itself for 40 UC.
- **numstash:** `STASH_CHESTS` = 0x3ff (chests 0..9) is the starting profile's numstash, and `prepared_player` ORs it into every loaded profile. Bits are only ever added: saves from the first design keep 0xffff.

### The fifth bay (DECOMPILED)

- **Ownership:** `numcharslots` is the client's bay ownership bitmask (Player::hasCharSlot 0x100053440, bit n). A press whose `switchcharslot` bay isn't owned does nothing (PlayerCharacter::hitInteract 0x10002899b; an `openstash` likewise needs its `numstash` bit).
  - We sent 15 (bays 0..3).
  - `CHAR_SLOTS` = 0x1f is now the starting profile's `numcharslots`, and `prepared_player` ORs it into every loaded profile. Bits are only ever added.
- **The client's stored-shell report (MT132)** is now accepted for slots 0..4 (`last_slot_report[5]`). It used to refuse slot 4 as an error.
- **The bay** is a `ShellStorage` node with storage_index 4, at (1280, 296), published like the others: CHARSLOT, `switchcharslot` 4, the bays' 64 × 96 box, and its `home.charslot` art 80 px past the fourth bay's.
- **An empty bay looks empty, in all five:** a bay's case is `home.charslot` (green glass, mean alpha ~128) while it holds a shell, and `home.charslote` (glass at ~5 % alpha, so the dark background shows) while it's empty. That's `ShellStorage`, as the client's own CharSlot swaps its art.
  - USER-REPORTED 2026-11-13 after the 01:14 UTC deploy: the fifth bay's tube was "dark". It was empty.
  - MEASURED in that screenshot: bay 5's tube matches `charslote` over the background, and bays 1..4 match `charslot`.
  - In the stock Home's wire-check snapshot, the empty fourth bay is `charslote` too.
- **The server's character model** (`retail_character.gd`, `BAYS` = 5) reads and writes five bays. PlayerStats' four-entry defaults are applied to the first four (`reset_to_new_player` and `apply_save_data` overrides). The Godot game keeps four.

### Chests 10..15: moved on load, never lost

The first design's chests 8..15 were live from 23:53. Chests 8 and 9 keep their numbers (the new column), so their items appear there. Chests 10..15 have no chest any more.

- **The move:** `starbreak_server.cpp` `rehome_stash`, called from `prepared_player` on every profile load, moves each item in slots 0x1a00..0x1fff into the first free slot of chests 0..9. If those are full, it goes to the first free inventory slot (SLOT_INV 0xf00, `invslots` of them).
- **Logging:** each move is logged as `STARBREAK_STASH_REHOME <name> 0x<from> -> 0x<to> (stash|inventory) type <type>`.
- **No room anywhere:** an item with no free slot stays where it is, saved and logged as `kept`. `STASH_KEYS` still keys 10..15, so a Godot-model write never drops it.
- **The live profiles were not read.** The read-only check of `/home/ubuntu/barsteak-data/profiles` on the VM was refused by this session's permission settings. The move runs on every load either way.

## Checks (2026-11-13, local)

- **`game/tools/home_wing_verify.tscn`** (the server's Home room, headless; `-- --dump=<path>`): PASS, 37 checks, including the fifth bay.
  - Walls, ledges, room:
    - the Home is 80 px wider on the right only;
    - only the storage room's right wall, ceiling, floor and shelves change;
    - the room is walled all round but for its doorway;
    - the colliders are built.
  - Art:
    - `home.workroom2` is sprite 13 at its rect;
    - the three crops tile the stock art's place and the new width;
    - the first crop is the stock art itself, and the last two meet seamlessly;
    - the right part ends past the new wall as it did past the old;
    - the rows are unchanged;
    - all three are drawn at the stock depth, with the stock sprite hidden;
    - the starfield and the background cover the new width.
  - Chests:
    - chests 0..7 haven't moved;
    - 8 and 9 are on the chest rows in the new column, matching `STASH_KEYS`;
    - 10..15 are still keyed;
    - the boxes don't overlap.
  - The Toaster's screen:
    - it's on the screens' shelf in the screens' frame;
    - it has the screens' box and the CHARACTER chartype 4 interaction;
    - there's no art of its own on the node;
    - a check confirms the tall spawner would not fit (95 < 116).
  - Nothing else in Home moved.
- **`research/tools/wire/home_wing_wire_check.py`:** PASS 48/48 (with the fifth bay and the screen's body), with the default (on) against `BARSTEAK_HOME_WING=0`. It also stores a shell in bay 4 and takes it back.
  - Terrain and art rows: only the storage room's right wall, ceiling, floor and shelves change; the stock art is replaced by crops; `toasterscreen` and chests 8 and 9 are added.
  - Interacts: openstash 8 and 9, and the station with the screens' box.
  - The arrival is unchanged.
  - The station: refuses a Wildfire, makes a Spark a Toaster, plays ANIM_INTERACT once then idles, and stays; it works in Bea's Home too, where a stock client gets no `toasterscreen`.
  - Chest 8 keeps its item and shows its mark; numstash covers chests 0..9.
- **`research/tools/wire/home_stash_persist_wire_check.py ROOT OUT PORT OLD_GAME LEFT_GAME NEW_GAME`:** a profile from before (numstash 255), and a first-design profile with items in chests 8, 10 and 15, loaded by the new server, plus travel, rejoin, a restart and the switch off: PASS 37/37, including a shell stored in bay 4 and numcharslots 0x1f. The two moves are logged into chest 0; chest 8's item stays put; nothing is lost.
- **Render:** `research/artifacts/home-wing/home_storage_before_after.png`. The client's own Home-pack sprites at the server's positions, the crops cut from the same picture, the Toaster's screen from the built clip, and walls as flat rects. A composite, not a client screenshot.

## Not done / open

- **Real client:** not run.
- **Web:** gets no `toasterscreen`, since the patched base page has no room. Web players see the station's box but no screen art.
- **Libraries:** the native changes (`STASH_CHESTS`, `rehome_stash`) are in `native/src`, tested on a scratch macOS debug build. The deploy builds Linux from `native/`.
