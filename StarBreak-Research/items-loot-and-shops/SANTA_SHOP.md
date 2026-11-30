# Eschaton Santa hat shop

USER-REQUESTED 2026-11-10: "put santa hat in the shop". Any player buys the
Santa hat in Eschaton for **100 EC**. It puts the shells' shipped `xmas` map
on the shell they are wearing, the same look `/give santa` gives. It is
saved with that shell. EC only: no UC, no real-money flow, nothing sent to
official servers.

## Where: the EC shop

USER-REQUESTED 2026-11-10 (later): "Also, the santa hat is supposed to be in
the ec shop". Live, Eschaton had two shops: the hat store (four
`lobby.hatmerchant` stands, hats for UC) and the EC shop (the merchant store,
`lobby.merchantstore`: two rows of six `lobby.merchant` stands under
`lobby.merchanttop`, equipment for EC). The first version sat in the hat
store; it now sits in the EC shop.

The stand is the EC shop's first stand, top row left: object 149
`lobby.merchant`, box (1568, 1856, 40 x 64). The hat (`loot-xmas`) sits
behind the stand's glass at the live stock's origin (1588, 1900), its slot
object 150 (live `loot-pmacron`, 24 x 24 at +8, +20), drawn between the stand
and its cover (151 `lobby.merchantcover`), as live. Every other stand of the EC
shop sells nothing here and is empty; the hat store's four stands sell
the rotating hats (HAT_SHOP.md).

The other hats are in the hat shop (the hat store's four stands, USER:
"the hats go in the hat shop, only santa in the ec shop"), rotating every 30
minutes: research/docs/HAT_SHOP.md. The Santa hat is the EC shop's only item.
A player wearing another hat can buy the Santa hat: it swaps, the old hat
is replaced and not kept (USER: "u can buy a hat if u already have one
equipped, it just swaps the hat"; the client's canApply refuses only the
same map, DECOMPILED, HAT_SHOP.md). Since then the Santa
hat's purchase on the server goes through the same native rules
(`RetailShop.buy` → `HatShop.buy`).

## How a stand shows its item

USER-REPORTED 2026-11-10: "the santa hat should be visible in the shop". The
first deploy showed all the hat stands as solid yellow and empty.

- **Live (MEASURED, capture):** the client draws nothing from the purchase
  data. The server sends each stand's stock as its own object: `loot-<item>`
  (the item's ground-loot clip), 24 x 24, attached at (+8, +18) px, with
  z 39. The stand (`lobby.hatmerchant`) sets no z; its glass
  (`lobby.hatmerchantcover`, alpha 0.4) is z 38.
- **Client rule (DECOMPILED):**
  - `WorldView::getObjectZ` (0x1000e3080) draws an object at its sent z when
    the field is present, and at 40 only when it is absent.
  - `Drawable::compare` (0x1000e3160) orders by higher z first, then by world,
    then by object id.
- **Why it was empty:** our Eschaton record sends every object the capture
  holds with z 0 (133 of them) with an explicit `z 0`. So each stand (z 0)
  drew in front of its stock (39) and glass (38). A render of the record with
  that rule matches the user's screenshot exactly. This hid the live stock on
  every stand, not just the Santa hat.
- **Fix, the two shops only (`RetailShop.enable_retail`):**
  - The Santa stand's stock is its live slot, object 150, now `loot-xmas`.
  - That stock and all sixteen glass covers (12 EC, 4 hat) are sent at the
    stands' own z 0.
  - At equal z the id order draws stand 149, then hat 150, then glass 151:
    the live layering. Nothing outside the shops' stands changes.
  - Every other stand's live stock (11 in the EC shop, all 4 in the hat
    store) is removed. Their glass draws over them as live, empty. This
    follows the earlier USER-REQUIRED rule "make them be empty".
  - SantaShop's Godot sprite is no longer sent to the original client.
    Godot draws its own Eschaton, where this already worked.

## What the live game did (evidence)

| fact | source |
|---|---|
| Hat stands are type-7 (PURCHASE) interactables with a `loot-*` stock object attached (`rel`, +8/+18 px, z 39) | MEASURED, `docs/references/eschaton_capture_20260918_133540.json` |
| A stand carries `interactreaction.itempurchase {price, currency, itemprops}` | MEASURED, SBPE item-audit `server_purchase_properties` (80 records) |
| Live hat stands 194/197/200/203 sold hats 278/280/285/283 for **5 UC** (currency 1, the premium currency sold for real money). Equipment stands sold for 50–1200 EC | MEASURED, same traces |
| A hat is an autoapply item whose only boost is `STAT_IMAGEMAP` (60) naming its map, e.g. Repurposed Helmet 278 = {60, "helmet1"}, `loot-helmet1` | MEASURED, `sc_reference.zip` item catalogue |
| The captured catalogue (232 items) has **no Santa hat**. `loot-xmas` in the base pack is a Santa hat icon (`loot-santahat` is a gift box) | MEASURED, rendered with `bpb_render.py` |
| On [A], the client checks the price and the hat itself. It refuses a Spark, a hat it already wears and too little EC (`ui.error`). Otherwise it applies the item and deducts the price from its own EC | DECOMPILED Mac 1.14.6 `PlayerCharacter::hitInteract` 0x100028800, `doReaction` 0x100024b40, `canApply` 0x100026130, `applyBoost` → `recalculateBonuses` |
| The only thing sent to the server is the interact press (PlayerInput hit 128). There is no purchase message: `INIT/FINALIZE_PURCHASE` belong to the real-money UC store | DECOMPILED + MEASURED (no INIT/FINALIZE during a live 600 EC buy) |
| The live server sent no CreatePlayer at a buy. The new EC arrived with the next room's CreatePlayer | MEASURED, trace-92654: 4549 → 3949 EC about 3 s later |
| UC converted to EC at 100 UC → 100..2000 EC by level | DECOMPILED `score::ucConversion_` 0x1001b5660 |

**Price:** 100 EC (INFERRED). A 5 UC hat was worth 5..100 EC at the live
exchange rate. 100 EC is the top of that range and is also the cheapest live
equipment price. The item type 10400 belongs to this simulator, not the live
game.

## How it works here

- `game/scripts/world/santa_shop.gd` (`SantaShop`) is an Interactable added
  by `room.gd` to Eschaton. It has the stand's box, a type-7 description and
  the `loot-xmas` stock sprite. In Godot (singleplayer and the Godot
  web/Windows builds), pressing [A] runs `buy_local()`, which takes the EC
  from `PlayerStats`, sets the `xmas` cosmetic and saves.
- `game/server/retail_shop.gd` (`RetailShop`) handles the original client:
  - It registers the Santa Hat item. This is a copy of live hat 278 with
    type 10400, "xmas", `loot-xmas`, no `usableby` (any shell), price 100 and
    currency EC.
  - It provides the stand's `itempurchase` reaction.
  - It edits the shops in the Eschaton record (`enable_retail`, above).
  - It applies the purchase on the server's record (`buy`): same checks,
    EC − 100, `charprops.imagemap = "xmas"`, `set_character(..., false)`.
    The server sends no CreatePlayer, matching live; the save happens through
    the profile.
- `game/server/retail_game.gd` installs the item, edits the shops,
  publishes the reaction on the SantaShop box, and routes the press to
  `_buy_from_shop`. It logs `RETAIL_SHOP <id> ... result=bought|owned|ec|spark ec=.. imagemap=..`.
- Other players see the hat on the buyer's avatar. The buyer's client
  relays its own DrawMods, which it rebuilds after the purchase.

The server treats "already wearing xmas" as "no charge". This also covers the
case where the client's own report (EC − 100, xmas) reaches the server before
the press does: the price is still taken only once.

## Tests

- `research/tools/wire/santa_shop_wire_check.py ROOT OUT` runs the real
  server process with synthetic clients on port 53220. **PASS, 34 checks**
  (2026-11-10, after the move to the EC shop). The display checks are: the
  stand is object 149's box; object 150 is the only `loot-xmas`, at the live
  stock box (1576, 1876); 149/150/151 are all sent at z 0; every other stand's
  stock is gone in both shops and all 16 covers are at z 0; all 16 stands and
  covers still draw.
  It covers:
  - the stand's box, the live reaction, and the item description sent to
    the client;
  - the hat art in place of `loot-helmet2`;
  - refusal at 0 EC, then a purchase at 150 EC leaving 50;
  - a second press refused as already owned, with no charge;
  - another player drawing the buyer's avatar with `xmas`;
  - a client that sends no character reports buying at exactly 100 EC, with
    its next CreatePlayer carrying the hat and 0 EC;
  - after a server restart on the same profiles, both buyers still having
    the hat and their EC.
- `game/tools/santa_shop_verify.tscn` (headless): **35/35** (EC shop). It covers
  placement and z, the rules, the Godot local purchase through [A], and
  the server side on a stub.
- `game/tools/eschaton_capture_verify.tscn` expects the Santa stand
  (`SantaShop.STAND_OBJECT`, now 149) to target SantaShop. It scores 61/64; the 3 failures were already there and come from
  other sessions (world portals, perf chest, ground lights).

## Not verified

- The hat in the stand was not seen in the real client: the user was
  playing. The fix rests on the DECOMPILED z rule plus a render of the
  received objects under that rule (`bpb_render`, no additive blend). That
  render reproduces the user's empty-stand screenshot before the fix and shows
  the hat behind the glass after it.
- **Remaining, outside this shop:** the same explicit `z 0` affects every
  other capture object. Two visible effects:
  - Other players (z 0 + 20 = 20) draw behind all 133 such objects in
    Eschaton.
  - The roomba (39), the hoverbot (20) and the 12 equipment stands' stock and
    glass also draw behind them.

  Dropping `z` when it is 0 across the record would restore the live order.
  The equipment stands would then show their live stock, which would need
  removing to stay empty. Not done here.

- The real Mac client was not tested on screen, because the user was
  playing. The tooltip, the client-side purchase and the hat redraw are
  DECOMPILED, not seen.
- The original web client (through `web_bridge`) was not tested. It speaks the
  same protocol.
- A hat belongs to one shell (`charprops.imagemap`), as live hats do, so
  buying it for another shell costs another 100 EC. There is no way to take it
  off; the live game had none in this flow either.
- The server trusts the client's own character reports (an existing design).
  A modified client could report the hat without paying, just as it could
  report any amount of EC.

## Deploy

GDScript only, so no library rebuild is needed:
- `scripts/world/santa_shop.gd`
- `server/retail_shop.gd`
- `server/retail_game.gd`
- `scripts/room.gd`

Run a plain `research/tools/oracle/deploy.sh` (not done here). Players must
reconnect after the deploy, because the item catalogue is sent at login.
