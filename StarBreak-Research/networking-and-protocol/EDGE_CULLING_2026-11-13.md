# Enemies not drawn at the screen edge (2026-11-13)

USER-REPORTED: "sometimes it seems like the game deosnt render lizards/enemies that are off the screen or almost off the screen".

## The server sends everything
`_objects(record)` → `server.publish_world` has no view, distance or interest culling. Every object goes into every publication and every arrival's CreateWorld, and the server's AI keeps running for objects off screen. HpObjectCap's budget mutes hit points but keeps every row.

MEASURED (scratch walk, `hulk_normal` and EFB floors):
- All 34 Graveyard enemy sprite rows and 6 hurtboxes reached the client on arrival.
- They stayed held at every position along the room (x 100–4000).

## The client draws by body box
DISASSEMBLED, Mac 1.14.6:
- `WorldView::draw` (0x1000e2489) takes its draw list from `MapInfo::getTouching(2, view x, y, w, h << 8)`. That is the exact view, with no margin: the objects whose **body** (xmp, ymp, wmp, hmp) touches it.
- The art is drawn about the body's anchor and often reaches well past the body.
- `AnimatedImage::drawRect` / `Animation::drawRect` take the union over all animations and frames.

Body vs art, from the published bodies and the game's BPB clips, in logical px:

| vid | body | art, all frames |
| --- | --- | --- |
| ice.rdino (the dinos) | 64×128 | 223×237 |
| ice.yetikong | 96×128 | 261×194 |
| ice.msworder | 25×55 | 170×205 |
| ice.mcharger | 25×55 | 135×99 |
| hulk.scavengerloader | sprite row | 233×173 |

So an enemy whose body is just past the edge is not drawn while its head, tail or weapon would be on screen, and it appears late as it walks in. The bodies are the retail templates', so the original server's game looks the same.

Rooms published as sprite rows (Godot rooms: Graveyard, Elite Graveyard, Eschaton, Home) already had their art bounds added by the clients' culling hook (ids 3,000,000–3,499,999). Kernel rooms (EFB, EUB, EFF, ETL, ...) publish real bodies and had nothing.

Before and after, modelled: the scratch evaluator replays both rules over camera positions on the published objects, with a 1280×720 client-px view.
- EFB floor 2: 827 of the enemy-in-reach cases were not drawn (42%).
- EFB floor 3: 3,961 of those cases (48%).
- The new rule draws them all.
- The model uses the clips' union bounds, so it over-counts how much art is visible in any one frame.

## The change (BarSteak sessions only; official play stays stock)
The culling hook now keeps every drawn server object while its art can reach the view:
- **Mac:** `native/client/retail_menu.cpp` `overlapping`.
- **Windows:** `native/client/windows/barsteak_client.cpp` `touching`.
- **Web:** `game/web/barsteak-web-extension/inject.js` `cull`.

Rules:
- Every object under 3,500,000, not only the sprite rows. Hurtboxes and collision rows are not art.
- The art's anchor is taken anywhere from the body's top to its bottom centre. For a sprite row (0 tall) that is the same check as before.

Checks:
- The Mac module builds (clang++, x86_64, 10.13).
- Windows passes `-fsyntax-only` (mingw).
- `inject.js` parses (JavaScriptCore).
- **Not run in the real client:** the user's StarBreak was running.
