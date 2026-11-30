# Graveyard capture (`gy_capture.py`)

One SBPE plugin, run by the **soloer on their own client**, that records the
regular (non-Elite) Graveyard boss for its recreation. USER (2026-10-06): the
Graveyard boss "functions very similar to egy, just with fewer lizard types,
less damage, lizards and generators have less health, and less turrets (1 2 2
to 3 6 6). Also turrets dont have seeking. The textures are also a little
different"; "The gy portal is next to the home portal"; "The plugin should be
used by the soloer."

Source: `research/tools/sbpe/gy_capture.py`, installed identical in
`~/Downloads/sbpe-windows-1.7.0/plugins/`, enabled in that SBPE's `config.ini`
(`[plugin_gy_capture]`).

## Which rooms

The regular and the Elite Graveyard are **the same rooms**: zone or music
`hulk...`, the boss room's music `hulk_boss`. The world's difficulty value
tells them apart (DECOMPILED `enum GDV`: `GDV_NORMAL` 0, `GDV_HARD` 1;
MEASURED in our captures: every Elite room gdv 1, the six regular rooms gdv 0).
`gy_capture` records Hulk rooms of gdv 0; `egy_ai_capture` (1.2.0) now records
only gdv 1 -- until then it took the regular rooms too, mislabelled as Elite.
The two can stay enabled together: in any room at most one records.

## What it records

Everything [`egy_ai_capture`](EGY_AI_CAPTURE.md) records (`sp` `st` `mv` `ps`
`go` `pl` `hu` `he` `ag` `dm` `cr` `why` `cs` `net` `pf`: every server object,
pose, attack clip, movement order, creator, death, the fighter, drops, hits,
heals, damage events), plus:

| Row | What |
| --- | --- |
| `lobby` | The Eschaton second before the Graveyard: where the fighter stood and every mission portal within 400 px (vid, box, gate name, uses, lifetime), nearest first. Mission portals come and go (the 2026-09-18 Eschaton capture had the Graveyard's at (756.5, 1552) with 138.8 s left and 5 of 40 uses), so this is where it was that day. |
| `st` for the ship's parts | The Dropship, its ledges, bays, generators (`weakspot*`), access panels, turrets, the gate and barrels are watched from their first frame (`track_words`), so a panel lighting, a generator opening/arming/closing (vid, hp, blocktype), a ledge changing and a turret turning all have exact times. The Elite capture never had these. |
| `layout` | Once the Dropship is in (and again after the crash): every part on it, with its offset from the ship's top-left -- the turret layout of this run. |
| `decor` | The room's decoration recipe, every entry with its gdv (-1 = any) and the room's own gdv. |
| `uniform` | The backdrop layers and the fills the view actually draws (what gdv left of the recipe). |
| `tilemap` | The tile map: bounds, size, tile-set ids and z, the tile types run-length coded. |
| `graphics` | The placed decoration (scatter, edge elements) with their vids, and the named groups. |
| `draws` | A few single frames of the client's own `XDL_DrawTexture` / `XDL_FillRect` calls (6 per room, 30 s apart, from 3 s in; one more 1.5 s after the crash), with each texture handle turned into its pack page where known, the texture sizes and the camera. |
| `vis` / `anm` / `tex` | The visuals, animations and texture packs those meet, once each. |

After each room it writes `<file>.pages.json`: every page of the packs met
(`hulk`, `base`, ...) with its size and SHA-256, so the recreation's bundled
copies can be checked against the live client's.

Not taken: screenshots, page copies (the shipped pages are in the repo), rigs,
sounds, chat, other players' worlds.

## Cost

As `egy_ai_capture`: it times itself every frame and sheds optional detail
over `budget_ms` (1.5). The look is read once per room. A draw frame costs
the one frame it is taken in (a Python callback per draw call); six per
room, and each `draws` row carries that frame's drawing time (`frame_ms`)
next to the usual (`base_ms`), so the real cost in the game is measured,
not guessed (the summary lists them). Harness under CPython (PyPy is faster): 150 moving
enemies + 400 moving shots + the Dropship's parts, draw frames included, avg
0.86 ms a frame. `draws = 0` turns the draw frames off without touching the
rest; the summary states the real cost measured in the game.

## What to play

Every run counts; solo only (no ally in the room at any moment).

1. **Enter from Eschaton**, through the Graveyard portal, with the plugin on
   (the `lobby` row). Floors before the boss are recorded too (`preboss`).
2. **Three or more normal boss runs**, killing as usual. Turrets are drawn
   per run (1 2 2 up to 3 6 6), so each run adds a layout; this also gives
   the spawn pool, every enemy's health and damage, drops, the slides and
   swoops, the crash.
3. **Get hit by each kind of lizard and by each turret shot** at least once
   (the damage table: the summary lists hits by what touched you).
4. **Every generator**: use each panel; once, let a generator close without
   killing it (open, armed, closed timings and its health, which persists).
5. **One run killing nothing for ~3 minutes** (stay safe, let the room fill),
   then everything: the population limit for this difficulty.
6. Optional: stand still in reach of one engineer for 30 s, then of one mech
   (cooldowns).

## What comes back

The whole `gy_logs/` folder next to SBPE: per room visit
`gy_<boss|preboss>_<time>.jsonl.gz`, `.summary.txt` and `.pages.json`. The
summary already shows the room's gdv, the portal, each vid's health / damage /
armor as it appeared, the hits taken by source, the Dropship's parts and
offsets, the decoration's tiles and fills, the backdrop, and the draw frames.

## Already known (before any Graveyard capture)

From the six regular preboss rooms the Elite capture picked up by mistake
(MEASURED, `egy_ai_capture` 1.0/1.1, 2026-09-25..27): **the same vids**, with
**half the health and 10 less damage**:

| vid | regular (gdv 0) | Elite (gdv 1) |
| --- | --- | --- |
| gunman, commando, missiler, shotgunner, engineer, wallers | 375 hp, contact 20 | 750 hp, contact 30 |
| shredder, shredderenergy | 500 hp, contact 30 | 1000 hp, contact 40 |
| scavengerloader | 1000 hp, contact 25, armor 50 | 2000 hp, 35, armor 75 |
| bdrone / miniseeker | 250 hp / 175 hp, 30 | 500 hp / 350 hp, 40 |
| sgmbullet, sshot, smissile, boundinggrenade | 25 | 35 |
| sshotx, smissilex / grenadex / dronebomb | 30 / 35 / 45 | 40 / 45 / 55 |
| grenade pulse (hitbox) | 25 | 35 |
| napalm | 25 | 25 |

The boss room's decoration recipe (`hulk3`, from the 2026-09-24 watcher
recordings) has exactly one gdv-specific entry: the fill at z 82, color
0xE62B59F1, blend 4 (MOD), **gdv 1 only** -- the blue that tints the backdrop
in the Elite room. In the regular room it should not be drawn; the `uniform`
row will confirm. Tiles (`hulk.external2`), the backdrop (`hulk.wall1`), the
scatter and edges are gdv -1 (both).

## Options (`[plugin_gy_capture]`)

| Option | Default | |
| --- | --- | --- |
| `record` | yes | master switch |
| `preboss` | yes | also record the floors before the boss |
| `boss_music` | hulk_boss | music (or zone) of the boss room |
| `gdv` | 0 | the world difficulty recorded (0 regular, 1 Elite) |
| `output_dir` | gy_logs | relative to the SBPE folder |
| `compress` / `flush_s` | yes / 1.0 | gzip, written every second |
| `actor_sample_ms` / `player_sample_ms` | 50 / 33 | position samples |
| `budget_ms` | 1.5 | cost per frame above which it sheds detail |
| `end_grace_s` | 3.0 | how long without a world before a file closes |
| `summary` | yes | write the `.summary.txt` |
| `track_vids` / `track_words` | the ship, wreck, gate / dropship bossgate bossledge bossportal bossengine weakspot accesspanel bossgunturret bwall barrel | what gets the full watch from its first frame |
| `look` / `look_after_s` | yes / 3.0 | the recipe, backdrop, tile map, placed decoration |
| `draws` / `draw_every_s` / `draw_crash` | 6 / 30.0 / yes | draw frames per room, apart, and one after the crash |
| `pages_manifest` / `texture_dir` | yes / (the game's data/texture) | the page hashes after a room |
| `lobby` / `lobby_radius` | yes / 400 | the Eschaton portal, and how far around the fighter |

## Tests

```
cd research/tools/sbpe/harness
<venv with cffi + pillow>/bin/python gy_capture_test.py ../gy_capture.py       # 74 checks
<venv>/bin/python egy_ai_capture_test.py ../egy_ai_capture.py                  # 77 checks
```

A fake client (`egy_ai_world.SoloRoom`, now with a `gdv`): the gate (regular
rooms only, Elite and Eschaton give no file, preboss switchable), the lobby
portal, the parts' vid/health/solidity/facing changes on their exact frames,
the layout before and after the crash, every look row, the draw frames (count,
spacing, crash frame, handles to pages, the hook never left in), the page
manifest, the summary, reloads, shedding and a crowded room's cost. Both
plugins parse as Python 3.6 (the client's PyPy).
