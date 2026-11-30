# Eschaton hat shop: rotating hats

USER-REQUESTED 2026-11-10: "Also, can we add the rest of the hats into the
shop? Make them rotate every 30 minutes" (after "the santa hat is supposed to
be in the ec shop"; see SANTA_SHOP.md). The first version put them on the EC
shop's top row and went live at 21:36 UTC. The user then corrected it:
"nonono, the hats go in the hat shop, only santa in the ec shop".

## What players see

- **The hat shop** (the hat store's four `lobby.hatmerchant` stands 194,
  197, 200 and 203; MEASURED capture) sells four of the hats below. The four
  change every 30 minutes.
- **The EC shop** (the merchant store's twelve `lobby.merchant` stands) sells
  only the Santa hat, on stand 149 (SANTA_SHOP.md). Its other stands are
  empty.
- Each hat costs **5 UC**, as live (USER-STATED 2026-11-10: "the hats are 5
  uc each"; MEASURED item-audit: the live hat stands' itempurchase was 5,
  currency 1). The UC comes from the player's in-game balance, the one the
  HUD shows. The Santa hat in the EC shop stays **100 EC**.
- Buying a hat while wearing another one swaps it (USER: "u can buy a hat if
  u already have one equipped, it just swaps the hat"). This applies to the
  Santa hat too.
  - The new hat's map replaces the worn one.
  - The old hat is not kept: it never becomes an inventory or stash item.
    This is DECOMPILED for the client (an autoapply hat is applied, never
    stored). It is INFERRED for the live server, as no capture of a live swap
    exists.
  - Only the hat the shell already wears is refused, by the client's own
    `canApply` ("owned").

## Paying in UC never starts a real-money flow (DECOMPILED Mac 1.14.6)

- `PlayerCharacter::hitInteract` (0x100028800), for an `itempurchase`
  reaction, checks the balance of the reaction's currency:
  - EC: the player's +0x218;
  - UC: +0x21c, the account's `progress.uc`;
  - any other currency is fatal ("Invalid currency").
- Short on that balance, the client plays `ui.error` and sends nothing. So
  with under 5 UC a real client is refused by itself, with the error sound.
  A press the server refuses anyway (a client whose view differs) gets the
  chat line "<hat> costs 5 UC, and you have N."
- Otherwise `PlayerCharacter::doReaction` (0x100024b40) pays and applies the
  hat in the client:
  - it builds a StatBoost of stat 26 (UC; stat 16 for EC) worth −price;
  - it runs a local event handler with the item, price and currency;
  - it applies the hat.
  Only the interact press (PlayerInput hit) reaches the server.
- The real-money path is `WorldClient::initPurchase` → `XDL_InitPurchase`,
  then `MT_INIT_PURCHASE` (32) / `MT_FINALIZE_PURCHASE` (33).
  - Its only caller is `WorldClient::handleFailedUCPurchase`, which opens the
    `UCPurchaseWindow`.
  - That is bound to a ClientWorld handler (+0x3b8) that no itempurchase code
    runs.
  - The server never sends anything that opens it.

## The hats (MEASURED)

These are every hat item in the bundled live catalogue (`sc_reference.zip`,
`data/catalogue/item_descriptions.jsonl`): the autoapply items whose only
stat boost is `STAT_IMAGEMAP` (60).

| type | name | map | shells (`usableby`) |
|---|---|---|---|
| 278 | Repurposed Helmet | helmet1 | Wildfire |
| 279 | Silver Headguard | headguard1 | Wildfire, Duskwing, Fabricator |
| 280 | Red Beret | beret1 | Wildfire, Duskwing, Fabricator |
| 281 | Bunny Mask | mask1 | Wildfire, Duskwing, Fabricator |
| 283 | The Goggles | shades1 | Wildfire, Duskwing, Fabricator |
| 286 | Cloth Plate | clothedplate1 | Ironclad |
| 287 | Fox Plate | foxplate | Ironclad |
| 290 | Blue Paisley Bandana | bandana1 | Fabricator |

The art packs have more hat maps than the catalogue has items:
- The Wildfire rig alone also has hat1, skull1, ears1, visor1, bandana2,
  helmet2 and flatcap1.
- The live hat store's stock in the capture showed helmet2, bandana2,
  steelskull and flatcap1.

Those have no item descriptions here, so the shells that can wear them are
unknown, and they are not sold.

## The rotation

- Window k = floor(unix seconds / 1800).
- Stand i (0..3) of window k sells hat (5k + i) mod 8 of the table above.
- Five and eight share no factor, so:
  - the eight windows of a cycle each show a different four;
  - each window's four differ from the last;
  - every hat is on sale in four windows out of every eight;
  - the cycle repeats every 4 hours.
- Each window's four come from the wall clock alone, so every server and
  client agrees, and a restart changes nothing.

## The rules (DECOMPILED client order)

These come from Mac 1.14.6 `PlayerCharacter::hitInteract` 0x100028800 and
`canApply` 0x100026130. A purchase is refused, in this order, when:
1. the buyer is a Spark;
2. the shell they're wearing isn't in the hat's `usableby`;
3. that shell already wears that very hat ("owned"; another hat swaps);
4. they have less than 5 UC ("uc"; for the Santa hat, 100 EC: "ec").

The client checks these itself, pays and puts the hat on. The only thing it
sends is the interact press. The server repeats the checks on its own record
(`HatShop.buy`): `accountprops.progress.uc` − 5 (or EC − 100 for the Santa
hat), and `charprops.imagemap` set to the hat's map, replacing any other. It
sends no CreatePlayer, as live. The Santa hat now goes through the same
native rules (`RetailShop.buy` → `HatShop.buy`).

## Code

- `native/src/hat_shop.{h,cpp}` (`HatShop`, registered in
  `register_types.cpp`) holds the hats, the stands, the price, the rotation,
  the reaction and the rules.
- `game/scripts/world/hat_shelf.gd` (`HatShelf`, added by `room.gd` to
  Eschaton) checks the window twice a second. When it changes, the shelf
  replaces its four `HatStand`s.
  - On the original-client server, that removes the old stands' objects and
    creates the new ones for everyone in Eschaton.
  - `BARSTEAK_HAT_ROTATION_S` shortens the period, for tests only.
- `game/scripts/world/hat_stand.gd` (`HatStand`) is one stand:
  - an Interactable with the stand's box, PURCHASE type 7, and a prompt;
  - its `Stock` sprite, the hat's `loot-<map>` clip, z 39 in Godot. The
    clip's own art bounds are centred on the stand's box (the capsule).
    USER-REPORTED 2026-11-10 with a real-client screenshot: "hats are off
    center shold just be in the middle". At the live stock origin (+8, +18
    box), each hat hung from its own anchor, low and off by its shape. The
    original client gets the same origin;
  - a local purchase for the Godot builds (`buy_local`).
- `game/server/retail_game.gd`:
  - the reaction on each HatStand comes from `HatShop.reaction`;
  - the stock goes to the original client at z −1 (`HAT_STOCK_Z`), because
    the record's stands are sent at an explicit z 0 (SANTA_SHOP.md), so the
    live z 39 would hide it behind the stand;
  - a press reaches `_buy_hat`, which logs
    `RETAIL_HAT <id> stand=.. type=.. name=.. result=bought|owned|shell|uc|spark uc=.. ec=.. imagemap=.. was=..`.
- `game/server/retail_shop.gd`: `enable_retail` removes every live stock
  except the Santa stand's (both shops; the hat store's stands show
  HatStand's sprites instead) and puts all 16 covers at z 0.
  `buy` uses `HatShop.buy` when the library has it.

## Tests (2026-11-10, after 5 UC and swaps)

- `game/tools/hat_shop_verify.tscn` (headless): **73/73**. It covers:
  - every hat's art centred in its capsule (within 1 px), all eight hats
    across windows;
  - the eight hats at 5 UC, with the Santa hat at 100 EC;
  - the four hat store stands, with the Santa hat alone in the EC shop;
  - the window maths;
  - the reactions: 5 UC (currency 1) for the hats, 100 EC for the Santa hat;
  - the refusals in order:
    - a hat needs 5 UC, and EC doesn't count;
    - the Santa hat needs 100 EC, and UC doesn't count;
    - wearing another hat is no refusal;
  - a Duskwing in the Red Beret buying the Silver Headguard:
    - 7 → 2 UC, with EC untouched;
    - the headguard replaces the beret, and nothing else changes;
    - then 2 UC is refused "uc", and the same hat again "owned";
  - no progress record counts as 0 UC;
  - the Santa hat over the Bunny Mask: 100 EC, with UC untouched;
  - the Godot shelf, its stands' "Purchase for 5 UC" prompt, and a local
    purchase:
    - 4 UC is refused;
    - 7 UC buys over the Santa hat, a swap, leaving 2 UC;
    - a second press is refused "owned".
- `research/tools/wire/hat_shop_wire_check.py ROOT OUT` runs the real server
  with `BARSTEAK_HAT_ROTATION_S=60` and synthetic original clients on port
  53331: **PASS, 25/25** (after the centring; it now waits for a window
  with two hats Ann's shell can wear and one it can't). It covers:
  - the four stands sell this window's four for 5 UC (currency 1);
  - the Santa hat alone in the EC shop;
  - each stock inside its capsule, at z −1;
  - Ann (Wildfire, 150 EC / 7 UC):
    - buys the Silver Headguard: 7 → 2 UC, with EC untouched;
    - the same hat again is refused "owned";
    - the Red Beret with 2 UC is refused "uc", with the chat line "Red Beret
      costs 5 UC, and you have 2.";
    - at 7 UC again, the Red Beret swaps over the headguard (`was=headguard1`);
    - the Santa hat swaps over the beret: 150 → 50 EC, with UC still 2;
  - Cal, without reports, buys The Goggles with exactly 5 UC, and his next
    CreatePlayer carries it with 0 UC;
  - a live rotation;
  - no script errors.
  - That window had no hat a Wildfire can't wear, so the wrong-shell press on
    the real server was covered by the earlier run (Cloth Plate refused
    "shell") and by the unit check.
- `santa_shop_verify` 35/35 and `santa_shop_wire_check` PASS 34/34 still
  pass.

## Not verified

- Not seen in a real client. The hat drawn at z −1 in front of the glass is
  inferred from the client's draw order (`Drawable::compare`). The real
  client wasn't run.
- If someone presses a stand while it rotates, their client buys the hat it
  showed, but the server's check uses the new hat. The client's next
  character report (128/129) overwrites the server's record, so the client's
  view wins.

## Deploy

Deployed at 22:00 UTC on 2026-11-10 (main session): the hat store, the 5 UC
price and swaps. The hats' centring in `hat_stand.gd` came later and goes out
with the next deploy.

- Native: `hat_shop.{h,cpp}` and `register_types.cpp`. The Oracle deploy
  builds the Linux library.
- GDScript: `hat_shelf.gd`, `hat_stand.gd`, `room.gd`, `retail_game.gd`,
  `retail_shop.gd`.

Players see the hats after the server restarts. No client update is needed,
because the hats are live catalogue items the client already knows.
