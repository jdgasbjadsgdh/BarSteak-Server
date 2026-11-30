# Shell skins (Eschaton's EC shop)

USER-REQUESTED 2026-11-16 (relayed by the main session): "can we add in
duskwing and wilfire skins too? theres a shop in the game that lets u buy a
skin for each shell that changes the shell's whole textures. let's just add in
the skins".

## What the original game has

| | Wildfire | Duskwing | Ironclad | Fabricator |
|---|---|---|---|---|
| Rig clip (characters.json `vid`) | `soldier` | `assassin` | `heavy` | `fabricator` |
| Whole-body skin map | **`berserker`**, 466 sprites | **`killer`**, 524 sprites | none | none |
| Largest other map | `empty` 14, hats 7 | weapons 50–87, hats 75–142 | `adjudicator2` 33 | hats 7 |

- **The art (MEASURED, `base.m.bpb` clip variants):** each rig clip carries
  named image maps, i.e. sprite remaps: weapon maps, hats, `xmas`. Two of them
  remap the whole body. Every combat shell's rig was listed; Ironclad and
  Fabricator have no such map, so they have no skin, and none was invented.
- **Every client has it:** the Mac Steam client
  (`data/texture/base.d.krtr_qDcGGKK6e7e1Hjk2w.bpb`), the web client's cache
  and the Windows package ship the same descriptor (same content hash). Each
  contains both maps. No add-on art, client module or client update is needed.
- **Worn by live players (MEASURED, the user's captures, decoded with
  `measure_elite_drops`'s reader):** six Eschaton sessions (`key_captures`)
  and eight Vanquished sessions (`evq_captures`). Avatars' DrawMods image maps
  were `[weapon map, "berserker"]` on a `soldier` (`repeater5`, `srepeater`,
  `repeater4`) and `[weapon map, "killer"]` on an `assassin` (`pskein2`,
  `bskein`). That's the cosmetic slot hats use (`[srepeater, ears1]`,
  `[adjudicator2, steelskull]`, …): never three maps, so a skin and a hat are
  never worn together.
- **How the client applies it (DECOMPILED Mac 1.14.6):**
  - `characterUtil::getDrawMods` (0x100068050) builds the list from the main
    weapon's map, or `empty`, then `CharacterProperties.imagemap`.
  - `PlayerCharacter::applyBoost` (0x100026e20, the stat-60 branch at
    0x100026efa) sets the player's map to a StatBoost's `subtypestr`, any
    string including `""`, and recalculates.
  - So a skin is applied exactly as a hat (HAT_SHOP.md): an autoapply item
    whose only boost is STAT_IMAGEMAP 60.
- **Not in the recordings (so INFERRED here):**
  - The live shop and price: none of the captured catalogue's 232 items
    carries either map (its stat-60 items are the eight hats).
  - No stand in the recorded Eschaton (`lobby.merchant`, `lobby.hatmerchant`,
    `lobby.ucshop`) sold one.
  - None of the SBPE item audits' purchases was a skin.
  - The client's strings name no skin or costume shop; "UC SHOP" is the
    real-money UC window. The user remembers a shop, but this client version
    and the recordings don't hold it.

## What's built

- **Native rules:** `native/src/skin_shop.{h,cpp}` (`SkinShop`, registered).
  - **Items:** 10410 "Berserker Skin" (Wildfire, `usableby [1]`) and 10411
    "Killer Skin" (Duskwing, `[2]`), in the simulator's 10000+ range like the
    Santa hat's 10400. Each is the live hat row 278's shape: autoapply, its
    only boost `{stat 60, subtypestr map}`, `lootvid` the rig.
  - **Stands:** the EC shop's empty `lobby.merchant` stands **152** and
    **155**, next to the Santa hat's 149 (MEASURED boxes, 40 × 64; INFERRED
    choice).
  - **Price: 25 UC** each (INFERRED: no live price exists, so five hats'
    worth). The other shell cosmetics are UC (hats 5 UC), but UC is scarce
    here (10 a level, Star Cathedral chests), so 25 is a deliberate choice.
    It's `SkinShop.PRICE`, one constant.
  - **Reaction:** `itempurchase {25, currency 1, type}` plus `sound
    "interact.purchase"`. The client plays it only after a purchase it made
    (WorldObject::doReaction, as the UC/EC conversion).
- **Stand stock (fixed 2026-11-17).** USER-REPORTED from a live
  screenshot: "center the skins too, make them smaller if u have too and make
  it loook like they are behind the glass". The first version showed the
  rig's state 0, the bay preview: 45.8 px tall for the Berserker and 38.2 for
  the Killer, a separate object at z −1, so it stood out of the case and in
  front of the glass.
  - **The glass (MEASURED, `research/tools/bpb_render.py`, alpha ≥ 40):**
    `lobby.merchantcover` covers x −20..19, y −54.25..−14.75 from the stand's
    feet: a 39 × 39.5 opening, uniformly 42 % opaque. The stand
    (`lobby.merchant`) is its whole 40 × 64 box.
  - **Where the client draws an object's clip:** at its box's centre
    (MEASURED, real Mac client 2026-11-17). A pose-sized box with the origin
    at its bottom drew each pose half the box's height too high (14.5 and
    18.25 px). So the stock is now sent as a point box (`wmp`/`hmp` 0) at the
    pose's origin, as the Godot sprites go out.
  - **No scaling in the client:** Properties has `z`, `draw`, `drawmods`,
    `rotate` and no scale; DrawMods has only image maps. So each stand shows
    the largest of the rig's own looping poses that fits the glass:
    - **Wildfire Berserker: the crouch**, state 2: 8 frames, 1056 ms,
      31.25 × 29 with the skin, 3.9 px to spare. Its idle (state 1) is 38.8
      tall, and its preview 45.8.
    - **Duskwing Killer: the idle**, state 1: 8 frames, 1584 ms, 18.5 × 36.5,
      1.5 px to spare.
  - Each pose's bounds over all its frames are centred on the glass's centre
    (`SkinShop.stock`: offset = glass centre − pose centre, from the stand's
    feet; `SkinShop.glass`).
  - **Behind the glass:** to the original client the pose is the stand's own
    live stock object (stand + 1: 153, 156), rewritten by
    `RetailShop.enable_retail` with the rig, the skin's DrawMods, a looping
    `animprops` and a point box at the pose's origin, at z 0. Stand (152), stock (153) and glass
    (154) are all z 0, and equal z draws by object id
    (WorldView::Drawable::compare), so the glass is drawn over the skin, as
    over the live stock. The Godot sprite is no longer sent. In Godot the
    SkinStand draws the same pose at the live stock's z 39, behind the glass's
    38.
  - The stands stay pressable: the press target is the SkinStand's own box
    (the stand's), and the stock object has no interact.
- **Purchase (original client):**
  - The client refuses with `ui.error` and sends nothing when: the buyer is a
    Spark; the shell isn't the skin's; it already wears that skin; or it has
    under 25 UC.
  - Otherwise it pays and wears it. The press reaches `_buy_skin`
    (`SkinShop.buy`), which on the record sets the active shell's
    `charprops.imagemap` (a hat goes, as live), adds the map to the account's
    owned skins (`_simulator.skins`, saved with the profile) and, the first
    time, takes 25 UC. It saves at once.
  - Log: `RETAIL_SKIN <id> stand=.. type=.. map=.. result=bought|refunded|<why> uc=.. imagemap=.. was=.. owned=[..]`.
- **Owned means free to wear again:**
  - Pressing an owned skin's stand: the client still pays, and the server gives
    the 25 UC back with a StatBoost of stat 26, as the level-up UC.
  - `/skin`: lists your skins. `/skin <name>` wears an owned one;
    `/skin default` (also `off`, `none`) wears the default look. On the
    original-client server it is the client's own STAT_IMAGEMAP StatBoost (`""`
    for the default), and the record changes the same way, saved at once.
  - Log: `RETAIL_SKIN_WEAR`. Refusals: a Spark, unknown, another shell's,
    unowned, already worn.
  - `/skin` is a player command (`RetailSocial.PLAYER_COMMANDS`,
    `AdminCommands.ACCOUNT_PLAYER_COMMANDS`, `command_help.gd`).
- **What persists:**
  - A skin is worn by one shell (`charprops.imagemap`, as a hat), so stored
    shells keep their own look across shell switches.
  - Ownership is the account's.
  - The worn look reaches others through the client's own DrawMods (its state
    reports), as hats do. Room hosts receive the character in its
    CreatePlayer.
  - Both survive relogs and restarts (the profile).
- **Singleplayer / Godot builds:**
  - `SkinStand.buy_local`: the same rules, an owned skin free.
  - `PlayerStats.owned_skins`: saved, loaded, kept in the compact save, reset
    for a new player.
  - `shell_cosmetics` per shell; `ShellAnimator` stacks the map on the rig as
    for hats.
  - `/skin` in `AdminCommands`.
- No MT 32/33: an itempurchase never opens the real-money window (HAT_SHOP.md).

## Tests (2026-11-16)

- `game/tools/skins_verify.tscn`: **43/43** (after the stock fix). It covers:
  - the skins table and price;
  - the client art (both maps ≥ 400 sprites; Ironclad and Fabricator have no
    map over 100);
  - the items, the reaction with its sound, the stock;
  - the refusal order;
  - `buy`: first, again (refund), the client's report first (not charged
    twice), short, another shell, Spark;
  - `wear`;
  - the Eschaton stands: boxes, prompt, stock state 0, no overlap;
  - singleplayer: buy, worn, `/skin default`, owned again free, `/skin`,
    another shell refused, saved, loaded, compact save, shell switches keeping
    each look.
- `research/tools/wire/skins_wire_check.py ROOT OUT` (port `WIRE_PORT`,
  default 53336): **PASS, 30/30** (after the stock fix: each stock is object
  stand + 1, the right rig, map and looping pose, z 0 between the stand and
  its glass, a point box at its origin, and centred in the glass: Berserker
  3.88 px to spare, Killer 1.50). It covers:
  - the two stands' reactions and items;
  - the stocks: rig + DrawMods, z −1;
  - Ann buys: 30 → 5 UC, worn, owned, the sound, the chat line; Bob draws her
    with `berserker`;
  - `/skin default` (the STAT_IMAGEMAP `""` boost), and Bob sees it;
  - buying it again refunded (StatBoost 26 +25);
  - `/skin berserker` free, and `/skin` lists it;
  - the Duskwing skin refused by her client (no press), and a raw press
    refused by the server ("shell");
  - after a SIGTERM restart: still worn, still owned, and Bob sees it;
  - no script errors.
- `eschaton_capture_verify` maps 152/155 as ours. Its three other failures and
  two script errors (ground lights, the portal list, the hidden portals, the
  Hive portal hover, a missing EgyPortal) predate this change and don't
  involve the shop.
- Unchanged: `hat_shop_verify` 73/73, `currency_verify` 30/30. Headless
  server boot clean.
- **Real Mac client** (`research/tools/wire/skins_real_client.py`, UI script
  `research/tools/ui-scripts/mp-skins.txt`, the prepared test app with
  isolated saves, checked that no StarBreak was running). The frames are in
  `builds/verification/skins-real-client/client-1794877419/captures/`; see
  `summary-sheet.png`.
  - The stands draw the Berserker Wildfire filling stand 152's capsule and the
    Killer Duskwing hovering in 155. A synthetic Duskwing peer wearing
    `killer` is drawn with it.
  - The client's own tooltips: "Berserker Skin · Player Cosmetic · NOTE: Lost
    on shell destruction · Usable by: Wildfire · [A] Purchase for 25 UC". The
    Killer stand says "Usable by: Duskwing · Can not purchase" to a Wildfire,
    and the server's reply is "The Killer Skin is for the Duskwing.".
  - [A] at 152: the player wears the red Berserker, UC 60 → 35
    (`RETAIL_SKIN … result=bought uc=35 imagemap=berserker was=berserker`:
    the client's own report came first, and it was charged once).
  - `/skin default` brings back the default look; `/skin berserker` the skin
    again. It runs in it.
  - "Lost on shell destruction" is the client's wording for every cosmetic.
    Here the skin stays owned, so `/skin berserker` wears it again for free on
    a new shell.
  - **After the stock fix (2026-11-17,**
    `builds/verification/skins-real-client/client-1794886006/captures/`,
    `06-stands.png` and `stands-zoom.png`): the crouching Berserker and the
    Killer's idle sit centred, wholly inside their glass, under its green
    tint, so behind it. Compare the synthetic peer standing in front of the
    Santa stand in full colour. Buying, `/skin default` and `/skin berserker`
    work as before (`RETAIL_SKIN … result=bought uc=35`).
  - Not run: the Windows and web clients. They load the same art descriptor
    and speak the same protocol (itempurchase, STAT_IMAGEMAP, DrawMods); no
    module hook is involved.
