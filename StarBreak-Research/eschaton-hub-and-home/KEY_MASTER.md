# Eschaton key master

USER-REQUESTED 2026-11-10: "Let's add a key master npc. In the screenshot I
sent, this guy will be the key master, he'll be interactable and have a menu.
You can buy special keys from him. One key will be a faction key, for 5 keys of
one portal type, and 500 ec, u can buy a faction key, which when u open a
portal only members of ur faction can enter. And for the elite key, make star
cathedral drop an unbound key to whoever got callout, and u need two unbound
keys and 10 of each regular key to turn it into an elite key."

The Star Cathedral's unbound-key drop and the elite key's portal rule belong to
the SC work (`native/src/elite_key.*`, [sc-announcements](#local_f77daa57-6e9b-4bae-bb23-da298a570238)).
This covers the NPC, his menu, both purchases and faction-locked portals.

USER-REQUESTED 2026-11-10 (later): "Also for the key master, 5 keys of a type
and 500ec gives u a faction of THAT type." So each faction key has a portal
type, named in the key ("Faction key (Graveyard)") and the menu, held per type,
and it locks only the next portal of that type.

## Who he is

He is the man on Eschaton's bench: live object 59 `lobby.bench`, box (117, 1970,
75 x 30), at the west end of Eschaton. The bench clip draws him sitting on it
(MEASURED, the capture's object and the rendered clip). The server makes that
record object an interact object with interact 1 and InteractDescription type 0.
For type 0 the client shows its own **[A] Interact** label (DECOMPILED
`HUD::setInteractObj`, 0x1000ba1d1).

## The menu: a window like the faction registry's (module), chat otherwise

USER-REQUESTED 2026-11-10: "Also for the key master guy it should be a menu
like the faction guy".

**What the faction NPC does (DECOMPILED Mac 1.14.6).**
- Its object carries `Reaction.openfactionregistrar`.
  `WorldClient::handleFactionRegistrar` (0x1000f40e0) then picks a window
  itself.
- **Not in a faction:** it opens `FactionRegisterWindow(EC)`. That is a modal
  over the `ui.halftone`, centred, closed by Esc. It has two panels:
  - Left: a `FactionVendorWindow` with the portrait `ui.factionreg` (the
    registrar's own two characters), "FACTION REGISTRY" (HemiHeadBold 22,
    orange) and two TenbyFive-14 lines.
  - Right, 24 px further: a 420 x 280 `FactionRegisterDialog` on
    `BackgroundVH::dialogbg`, with a "Faction Name" input, "Price: 50000 EC"
    and 128 x 48 `DialogButton`s Register / Cancel.
  - Register sends only FactionAction CREATE, and the client blocks it below
    50,000 EC.
- **In a faction:** it opens the read-only roster.
- No server message can change those texts or buttons.

**So the key master's window is built by the compatibility module**
(`native/client/retail_menu.cpp`, `open_key_master`). It creates that same
`FactionRegisterWindow` (same modal, frame, fonts, buttons, Esc), then:
- **Left panel:** replaces the texts with "KEY MASTER", "Keys for every lock,
  friend." and "What can we do for you?". The registrar's portrait is hidden;
  in its place go the dialog's frame and the bench man (`lobby.bench`, from the
  loaded lobby set).
- **Right panel:** hides the dialog's input, price and Register, and lays out
  rows on a frame of its width:
  - info lines;
  - an orange heading per key;
  - one `DialogButton` per offer, each sending `/buy <offer>` and closing the
    window;
  - Cancel.
- It opens the window the next frame through `AsyncRun::once_` and
  `WorldClient::openWindow`, as the client does.

The server builds the rows (`KeyMaster.window`): one faction offer per key
type with 5 or more keys (members only), named by its type, and the elite
offer. Rows are `info\t…`, `head\t…`, `<option>\t<label>` and `elite\t…`.

```
KEY MASTER | Keys for every lock, friend. | What can we do for you?
187 EC,  0 Unbound keys,  0 Elite Keys.
Faction keys: Graveyard 1, Strands 2.        ("none" when there are none)
FACTION KEY: 5 keys of a type + 500 EC
The next portal of THAT type you open
lets only your faction in.
[FACTION KEY (GRAVEYARD)]   (members only; "Join a faction to buy faction keys." otherwise)
ELITE KEY: 2 Unbound + 10 of each key
[MAKE AN ELITE KEY]
[CANCEL]
```

**Which clients get the window.**
- Once a connection plays, the server sends the control `keymaster-hello`. A
  module with the window answers with the reserved chat line
  `/__barsteak keymaster-window`, which the server swallows.
- The web client's inject.js answers the same way (same window, see Clients).
- An older module or an older inject.js ignores unknown controls (`control`
  returns before acting). Those clients get the chat list below. The server
  logs `RETAIL_KEY_MASTER_CLIENT_WINDOW <id>` once for a client that answered.
- No new message type was added, so mismatched client and server versions
  cannot disconnect each other.

**Chat fallback (older modules and inject.js copies):** [A] on him prints
his list in chat, to that player only, and `/buy` buys from it:

```
Key Master: Keys for every lock, friend. What'll it be?
FACTION KEYS: 5 keys of a type + 500 EC make a Faction key of THAT type. The next portal of that type you open lets only your faction in. Yours: Strands 2.
  /buy 3  Faction key (Graveyard): 5 Graveyard keys + 500 EC (you have 7 keys)
ELITE KEY: 2 Unbound keys + 10 of each regular key. ...
  /buy elite  (Unbound 0/2, Fungus Cave 3/10, Underground Base 10/10, ...)
You have 1234 EC. Faction: Keyholders.
```

- Option *n* is always the same key type: the portal types, zones 2..7 in the
  client's zone order (1 Fungus Cave, 2 Underground Base, 3 Graveyard,
  4 Strands, 5 Temple of the Lost, 6 Vanquished). Unknown and Mysterious keys
  open no portal of their own, so they make no faction key.
- `/buy graveyard` and `/buy faction grave` work too.
- `/buy` only works within 160 px of the bench, from the window or typed.

## The keys

| key | where it is held | why |
|---|---|---|
| regular keys | `AccountProgress.keys {zone, count}`, clamped 0..20 per zone by the client | the live game's own key counts (KEY_DEPOSITORY.md) |
| elite key | ZoneType 17 in the same list | `EliteKey` (SC work). The client calls it a "Star Cathedral" key. The Star Cathedral portal uses one up when it takes the holder to the Elite Star Cathedral (USER-STATED "Yes, used up") |
| faction keys | `character._simulator.faction_key_types` `{"<zone>": count}`, one count per portal type. `_simulator.faction_keys` is a generic key bought before keys had types: it still opens any type's portal, after a typed one | the client has no key type or item for it. The free ZoneTypes 0/1/18/19 would show as Brink, Fire Forest or Frozen Blight keys |
| unbound keys | ZoneType 0's count in `AccountProgress.keys` (since 2026-11-10 evening, the SC session: "in the inventory key counter", USER-ASKED); clamped 0..20; the client's inventory names it "Brink" (its own zoneNames[0]). A legacy `_simulator.unbound_keys` is still read and folded in | `EliteKey.unbound` / `add_unbound` own it (SC session); the key master only calls them. The Star Cathedral callout and `/give key unbound [n]` add them |

`_simulator` is saved with the profile and never sent on the wire. Faction keys
and unbound keys are shown only in the key master's menu.

**Item IDs:** no live item fits. The captured catalogue's only keys are 145
(Temple of the Lost), 205 (Unknown) and 206 (Mysterious), all `STAT_KEY` boosts
into the counts above. So no item types were added: every key here is a count.

## Rules (USER-STATED prices; checks INFERRED)

**Faction key: 5 keys of a type + 500 EC gives a Faction key of THAT type**
- The buyer must be in a faction (`retail_social.gd`).
- Types: the portal types, ZoneTypes 2..7 (Fungus Cave .. Vanquished).
- Refusals name the key: "A Faction key (Graveyard) is for faction members",
  "A Faction key (Strands) costs 5 Strands keys, and you have 3", "… costs 500
  EC, and you have 100".

**Using it**
- When its holder opens a portal (the first entry, `_instance_for`) while in a
  faction, one faction key **of that portal's type** is used (the type is
  `KeyDepository.portal_zone`'s, so an Elite Graveyard portal takes a Graveyard
  faction key). The holder is told "Faction key (Graveyard) used: only *F*
  members can enter this portal. (0 left.)". A Strands key never locks a
  Graveyard portal.
- The portal then admits only that faction. Anyone else is refused at the
  portal with "This portal was opened with a faction key: only *F* members can
  enter."
- It is used automatically on the next portal its holder opens.
- The Star Cathedral's portal is the depository's, not a player's, and is never
  locked.

**Elite key: 2 unbound keys + 10 of each regular key**
- Regular keys are the depository's eight: Fungus Cave, Underground Base,
  Graveyard, Strands, Temple of the Lost, Vanquished, Unknown and Mysterious
  (INFERRED reading of "each regular key").
- Elite keys are used up, so more can be bought, up to the 20 the client holds per key type. The 21st is refused.
- No faction is needed.

**Applying a purchase**
- The new keys and EC reach the client by a CreatePlayer in Eschaton (a safe
  map), the same way the faction registry's purchase does.

**Admin test aid**
- Admins give unbound keys with `/give key unbound [n]` (SC work).

## Code

- `native/src/key_master.{h,cpp}` (`KeyMaster`, registered in
  `register_types.cpp`) holds every rule, price and line. Elite and unbound
  key storage goes through `EliteKey`'s helpers (`native/src/elite_key.h`).
- `game/server/retail_game.gd` is the glue:
  - `KeyMaster.enable_record` on the Eschaton record;
  - the bench's target in `_objects`;
  - [A] → `_key_master_menu`;
  - `_text` → `_key_master_text` (`/buy`);
  - `_instance_for` → `_faction_lock` and `_faction_may_enter`.
- Every call is guarded by `ClassDB.class_exists("KeyMaster")`, so an older
  library still runs (without the key master).
- Log lines: `RETAIL_KEY_MASTER_MENU`, `RETAIL_KEY_MASTER_BUY`,
  `RETAIL_FACTION_PORTAL`, `RETAIL_FACTION_PORTAL_REFUSED`.

## Tests (2026-11-10)

- **Real Mac client, window** (separate test app, `Play Original Client
  Local.command` with `BARSTEAK_VERIFY=keymaster`, the `retail_play_verify.gd`
  suite and a `BARSTEAK_UI_SCRIPT`):
  - the module answers `keymaster-hello`;
  - [A] at the bench opens the window (screenshot in the shared notes:
    `key-master-window-real-client.png`);
  - clicking MAKE AN ELITE KEY sends `/buy elite` (server
    `RETAIL_KEY_MASTER_BUY 2 elite ok=false`, refused for keys, the reason in
    chat) and closes the window;
  - CANCEL closes it and sends nothing;
  - 0 failures, no crash.
  - Not run in the real client: a faction member's offer buttons (the wire
    check covers their rows).

- **Real web client, window** (headless Chrome, throwaway profile, the live
  www.starbreak.com client with this checkout's inject.js, a local server and
  bridge; driver in the shared notes, `key-master-web-drive.py`):
  - the edits all apply once and the edited client parses;
  - it answers `keymaster-hello` (server `RETAIL_KEY_MASTER_CLIENT_WINDOW`);
  - a `keymaster` control opens the window (screenshot
    `key-master-window-web-client.png`): KEY MASTER, the bench man, the info
    lines, "FACTION KEY (GRAVEYARD)" / "(STRANDS)", MAKE AN ELITE KEY, CANCEL;
  - clicking FACTION KEY (GRAVEYARD) sent `/buy 3` (the server's answer, away
    from the bench, appeared in chat) and closed the window;
  - CANCEL and Esc close it and send nothing; no page errors.
  - Not run in the web client: walking to the bench and pressing [A] (the
    server side of that is the wire check's and the Mac client's).
- `game/tools/key_master_verify.tscn` (headless, native rules): **31/31**.
  Per type: the offer and window row name the type; the purchase adds one key
  of that type; a Graveyard portal uses the Graveyard key first and then a
  generic one; a Strands key does not open a Graveyard portal; Unknown keys
  make none.
- `research/tools/wire/key_master_wire_check.py ROOT OUT` runs the real server
  with four synthetic clients on port 53330: **PASS, 42/42**. It passed again
  after unbound keys moved into the key counter (zone 0). Its synthetic
  client now applies STAT_KEY (44) boosts to its own key counts, as the real
  client does, so its account report doesn't undo a `/give key unbound`. It
  covers:
  - the bench's box and its Interact prompt;
  - the menu sent to the presser alone;
  - `/buy` refused away from him;
  - a Faction key (Graveyard) refused without a faction, then bought
    (CreatePlayer: 7 → 2 Graveyard keys, 500 EC less), then shown as
    "Yours: Graveyard 1.";
  - Cal's window offering only "Faction key (Strands)" for his 5 Strands keys;
  - refusals for too few keys and for 100 EC;
  - the elite key refused at 1 Unbound key, then bought (zone 17 = 1, each
    regular key 20 → 10), with a second asking for the keys again;
  - a Graveyard portal (zone 4) opened by Ann locked to her faction by her
    Graveyard key ("Faction key (Graveyard) used … (0 left.)"), with Bob refused
    and left in Eschaton and Cal (same faction) let in;
  - unbound keys and the elite key still held across two server restarts;
  - no script errors;
  - the window path: each client asked once; a client that answers gets the
    window's rows instead of the chat list (offers only for members); the
    reply line reaches no one; a button's `/buy` behaves as typed.

## Clients

- **Original Mac client:** the target. It gets the window with the new module
  (verified in the real client) and the chat list with an older one.
- **Windows client** (`native/client/windows/barsteak_client.cpp`): the same
  window, ported with 32-bit offsets, `thiscall` and GCC 4.8 `std::function`.
  Addresses come from the executable's symbols and the sizes from its
  disassembly. Its two controls are behind `#ifdef BARSTEAK_KEYMASTER_WINDOW`,
  off in package 2026.11.10.1433, so Windows players get the chat list until a
  build defines it. **Tested on Windows 2026-11-10** (VM, a scratch DLL built
  with the define in the installed 1433 package, Singleplayer in Eschaton;
  the user ran the steps): the window opened at the bench three times
  (`RETAIL_KEY_MASTER_WINDOW`, which that server sends only after the hello
  was answered); MAKE AN ELITE KEY sent `/buy elite` (`RETAIL_KEY_MASTER_BUY
  ... elite ok=false`, nothing to pay with); Cancel and Esc closed it with
  nothing sent; no crash. The `#ifdef` was then removed (auto-update session):
  Windows release 2026.11.10.1527 (serial 20261110202751) has the window, held
  with Mac 1506 until the user okays publishing.
- **Original web client** (starbreak.com's WebGL client through
  `web_bridge.gd`): the same window, in
  `game/web/barsteak-web-extension/inject.js` (`openKeyMaster`). The asm.js
  functions are this build's: `rY` FactionRegisterWindow (84 bytes), `bD`
  DialogButton (80; id string +64), `cD` setDisabled, `WD` Label (100), `bE`
  setText, `nC` BackgroundVH (72; style at 160668), `hG` VisualElement (108),
  `YF` addChild, `dG` calculateWHFromChildren, `iia` WorldClient::openWindow,
  `uY` the registry's Cancel (closes next frame), and `Hra`/`Eoa` PlayerText for
  chat (message 19, as the client's own chat `QG`). A new std::function cannot
  be made from JavaScript, so a click is caught by one more EDITS entry in the
  button's mouse handler (`aD`): after its click sound it asks `bsButton`, and
  only the runtime's own buttons (ids "KeyMaster / <offer>") act. RUNTIME stays
  6: copies without the window get the chat list.
- **Our Godot client:** its Eschaton is local and has no factions, so the bench
  stays scenery there. The user asked that this work target the
  original-client server, not the Godot Net path.
