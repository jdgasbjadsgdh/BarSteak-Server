# Eschaton's movers: the old lady and her dog, the roomba, the drone

The user's requests, 2026-11-21:
- With a screenshot of the old lady and the roomba standing still in ours (`builds/eschaton-walkers-user-20261121.png`): "also, make these eschaton features functional. They are both supposed to move around the map."
- "also make the drone work, it is supposed to fly around eschaton."
- USER-STATED: "The dog does follow the old man."

Labels: MEASURED (the live KEY captures or the client's own art), USER-STATED, INFERRED (our reading). Units: EschatonMap logical px; 1 px = 512 mp.

## What they are

| Record object | vid | Box | What it is |
|---|---|---|---|
| 95 | `lobby.oldlady` | 30 × 40, y 1960 (feet on the floor at 2000) | The grey-haired old lady with a cane, and the dog on her leash. |
| 52 | `lobby.roomba` | 20 × 6.5, y 1993.5 | The grey floor robot. |
| 102 | `lobby.hoverbot` | 24 × 18 | The drone: a hover bike with an exhaust plume (clip 45 frames, 2970 ms). |

**The dog follows her (USER-STATED; MEASURED from the art).**
- The dog is drawn by her own clip. `lobby.oldlady`'s frames hold her and the dog on its leash, about 14 px behind her (rendered with `research/tools/bpb_render.py`).
- The client mirrors the whole clip with her facing, so the dog trails her wherever she walks.
- No record object of its own stands near her (the only neighbours are the light 58, the phone booth 63 and its ledge 224).
- So making her walk makes the dog follow. The distance is fixed by the art; there is no separate timing.

## MEASURED (six live KEY captures of 2026-11-06/07)

Tools: `research/tools/sbpe_mac_elite/eschaton_walkers.py` (the walkers) and `eschaton_drone.py` (the drone), run on `export_capture.export` of each capture.

### The old lady and the roomba
- **Floor only.** y never changes: the roomba at 1993.5, the old lady at 1960. The live server sends each a move-to every tick (1,355 to 4,008 per visit).
- **Speed** is a whole number of mp per ms of the tick's dt, the same in every capture (counts of (dt, step) pairs):
  - roomba: +13 going right (650 at dt 50, 663 at 51 …) and −14 going left (25.4 / 27.3 px/s);
  - old lady: +1 going right and −2 going left (2.0 / 3.9 px/s).
  - It reads as a 13.5 / 1.5 mp/ms speed floored per ms. We send the measured steps.
- **Facing** is 0 while going right, 180 going left, flipped with each turn (ModifyProps 13, one tick after). The pose stays 2 (prevpose 1).
- **The roomba's turns:**
  - at a world edge: x 0.0 and 2492.0, the floor's 2512 less its 20 px width;
  - or in open floor after 328–866 px (the 11 whole runs that ended away from an edge, 13–34 s each);
  - with no pause: the next run starts on the same tick.
- **The old lady** was never seen turning in 6 visits of up to 204 s. She walked 373 … 2391 across them.
- **The roomba and the old lady move independently.**

### The drone
- **A move-to every tick**, as the walkers.
- **Range:** x 0 … 2488 (2512 less its 24 px width) and y 0 … 1982 (the ceiling to 18 px above the floor).
- **Cruise speed:** 58.3 mp/ms (113.9 px/s); 56.8–59.5 over the steady runs.
  - One leg flew at 137.8 mp/ms, from the top right corner down to (1668, 1746).
- **Steering:** toward each new velocity at about 0.25 mp/ms² (median of 923 turning ticks; p10 0.07, p90 0.32).
- **At a wall,** the component into it drops at once and the rest carries on. A 45° climb into the right wall became (0, −39.5) up the wall.
- **Three poses** (ModifyProps 46):
  - **2, wandering:** it holds a heading for about 3 s (constant runs of 2.5–3.0 s plus the turn), within 45° of horizontal (−45 … 44°).
  - **3, a long leg:** either a 45° climb into a top corner (6 legs at 44–46°, sliding along the walls) or a steeper dive toward a low spot (51–65°), where it stops.
  - **1, resting:** still, for 19.7 and 30.1 s (the two rests seen whole). It rested in a top corner ((0, 0), (2488, 0)) or low over the floor (y 1873–1906).
- **Facing** follows the velocity it steers toward: 0 when that points right, 180 left. It flips at the start of each turn, before the velocity crosses 0.
- **No player chasing showed:** its legs and rests didn't track the recording player (frames' player positions vs the drone, capture 20261107-155702).

### ModifyProps 42 (MOVE_TO)
- It is a general wire form, not drone behaviour: two position samples at sub-tick offsets inside one update (`{xmp, ymp, dt}`, the second with `offset`).
- In the captures it is almost all on object 1. It reached the drone once, at one pose change (capture 20261107-155702, 82.52 s: dt 31, then dt 20 at offset 31).
- Our publisher sends one move-to per publication, which the client animates over its dt. INFERRED: nothing lost.

### Draw depth (USER-REQUESTED 2026-11-21)
"The roomba and old lady textures should be over the backgriund textures in eschaton(not over the players though)."

- **DECOMPILED** (`WorldView::getObjectZ`, `Drawable::compare`; ESCHATON_CAPTURE.md, SANTA_SHOP.md): an object draws at its sent z, or 40 when none is sent. Higher z draws first, so a lower z is in front.
- **MEASURED live:**
  - the scenery and the old lady send no z (40);
  - the roomba is 39, the drone 20, the floor lights −5.
  - So live, the movers drew over the scenery, the drone over the roomba and the roomba over the old lady, and the lights over all of them.
- **Ours, before:** the record (the snapshot's client state) sends that scenery with an explicit z 0. So the roomba (39) drew behind every building, and the old lady (0) behind every z-0 piece with a higher object id: the stores, the depository, the shops.
- **Now:** the live order is kept, moved in front of z 0: old lady −1, roomba −2, drone −3 (`EschatonWalkers` `*_Z`, sent in their rows). They're still behind the floor lights (−5), Godot-captured props at −(z index), and players: the BarSteak client module draws avatars at about −30000 (WINDOWS_CLIENT_PORT.md).
- **INFERRED / not checked:** the web client has no such module, so how its players order against these three is unchecked. No real client was run.

## What the server does

- **Native:** `native/src/eschaton_walkers.{h,cpp}` (`EschatonWalkers`).
  - The walkers: the measured steps per direction; a turn at an edge or at the end of a run of random length; facing 0 or 180.
  - The drone, a small state machine with the measured numbers:
    - wander (pose 2): a new heading every 3 s, within 45°;
    - a leg (pose 3): either a 45° climb into a top corner, sliding along the walls, or straight to a random low spot, easing to a stop there;
    - rest (pose 1): still.
    - Steering at 0.25 mp/ms², wall components dropped, facing from the velocity it steers toward. Integrated in 10 ms steps.
- **Glue:** `retail_game.gd` `_publish_walkers`.
  - Each Eschaton publication sets the rows' `xmp` and `facing`, and the drone's `ymp` and `pose`. The publisher sends a moved row as a move-to with the publication's dt, as live does; facing and pose go as ModifyProps 13 and 46.
  - Their clock is the publications' own dt (`publish_credit`), so each move-to's step is the speed times the dt it carries. That's what live does, and what the client animates over.
  - A newcomer's CreateWorld has them where they are. A gap over 1 s (nobody in Eschaton) counts at its wall time.
- **Off switch:** `BARSTEAK_ESCHATON_WALKERS=0` makes all three stand still as before. So does a library without the class (Windows and web until rebuilt).
- **INFERRED:**
  - The walkers:
    - a run's length is uniform in 328–866 px for both walkers (only the roomba's runs were seen whole; at the old lady's pace that's 84–433 s, which fits never seeing her turn in 204 s);
    - the old lady turns at the edges as the roomba does;
    - all start from their record spot and facing at boot.
  - The drone's order of things:
    - a wander lasts 10–50 s, then a leg;
    - after a rest, a wander or a leg at even odds;
    - a leg's goal is either top corner or a random low spot, at even odds;
    - a heading's angle is uniform within 45°, and a rest uniform in 19.7–30.1 s;
    - a wander bounces off what it meets;
    - pose 1 is set on arrival (live set it up to 7 s after reaching a corner);
    - a corner climb's components are 58.3/√2 = 41.2 mp/ms each (live 39–43, mean 40.9).
  - Left out: the one 137.8 mp/ms leg, and the ModifyProps 42 (MOVE_TO with a dt) live sent twice at one pose change.

## Checks (2026-11-21)

**`research/tools/wire/eschaton_walkers_wire_check.py`** (real server, synthetic clients, `--seconds 90`): PASS 27/27 (final run, 14:50 library).
- A newcomer's CreateWorld has the depths −1 / −2 / −3.
- The drone cruised at 58.3 mp/ms over 801 steady stretches, steered within 0.32 mp/ms², and ran poses 2 → 3 → 1 → 2 → 3.
- The drone now lands on a low spot only once it can stop within a step (live eased to 1–1.5 mp/ms). Before that change, one run showed a 0.39 mp/ms² snap.

Earlier run, PASS 26/26:
- Roomba: right 12.99 and left 13.97 mp/ms; four turns with no pause; whole runs 454–549 px.
- Old lady: right 0.99 and left 2.00 mp/ms.
- Both stay on their floor y, and their facing matches the way they walk.
- Bob, joining 25 s in, gets them where they walked to.
- Drone: 1,377 move-tos; inside x 0–2488 and y 0–1982; cruising at 58.3 mp/ms over 779 steady stretches off the walls.
- Drone steering: within 0.32 mp/ms² off the walls (the live p90).
- Drone facing matches its flight; its poses ran 2 → 3 → 1 → 3.
- The check times the drone by the server's own update dt. Wall-clock timing is too jittery for this.

**Boot** (eschaton): 0 SCRIPT ERROR / 0 Parse Error, after every save.

**Library:** the macOS debug library was rebuilt into a staging folder and installed with a temp name and `mv -f`. Another session's new `kill_drops.cpp` (KillDrops) compiled into it too. The Linux deploy builds from `native/`.

## Open

- **Not rebuilt:** the macOS release, Windows and web libraries.
- **No real client was run,** so the drone's look in flight (its one-state clip at each pose) is unseen.
- **The drone's decision rules are INFERRED.** The captures show what it does, not why.
