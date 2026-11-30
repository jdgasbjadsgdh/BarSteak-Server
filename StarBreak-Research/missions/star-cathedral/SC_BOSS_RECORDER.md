# Recording the Star Cathedral boss — version 2, 2026-09-21

The SC boss cannot be measured off video, so `sc_boss_recorder.py`, an SBPE
plugin, **reads the client's own memory while the fight runs** and writes it to
a file. Version 1 (2026-09-17) recorded what the fight *does*; nine recordings
made with it are the source of [`SC_BOSS_MEASURED.md`](SC_BOSS_MEASURED.md).
Version 2 keeps every stream version 1 wrote and adds three things, all aimed
at what those nine recordings could not settle:

1. **How the fight looks.** The parallax sky exactly as the client builds it,
   every sprite frame with its page and source rectangle, the client's own
   effect animations, the camera and its shake, a record of every sprite drawn
   in chosen frames, screenshots, and the textures themselves cut out of the
   game's pages as PNGs.
2. **The fight understood while it is recorded.** A digest runs inside the
   plugin: it names every platform stage as it happens, puts everything on the
   boss's own clock, and writes a report the moment you leave — no 20 MB limit,
   no waiting.
3. **Many fights together.** Each run leaves a small `.digest.json`; one command
   turns any number of them into the chances of each stage, with confidence
   intervals.

- the plugin: `~/Downloads/sbpe-windows-1.7.0/plugins/sc_boss_recorder.py`
- mirrored in this repo at `research/tools/sbpe/sc_boss_recorder.py`
- its fake-client harness and what it does and does not prove:
  `research/tools/sbpe/README.md`

## Using it

1. Copy `sc_boss_recorder.py` over the old one in SBPE's `plugins/` folder. The
   existing `[plugin_sc_boss_recorder]` section keeps working; the new options
   are added with their defaults the first time it loads.
2. Play the fight. **It records in the Patriarch's arena and nowhere else** — a
   room counts only when its own zone or music name is `sc_boss`
   (USER-CONFIRMED 2026-09-17). The bottom-right line now says what the
   recorder understands, live:

   | | |
   |---|---|
   | `SC rec` (grey) | loaded, waiting for the boss room |
   | `REC 3:12  P3 arrow_r 7 sq` (red) | recording: phase 3, the platforms holding the right-hand arrow, 7 squids alive |
   | `REC 3:12 ... FULL` | past `max_mb`, positions no longer sampled |
   | `REC 3:12 ... !` | a step failed; `remote.log` has the traceback |
   | `SC rec: writing report` | the digest, the report and the texture crops being written |
   | `SC rec: saved` | done |

   The line disappears for one frame whenever a screenshot is taken, so it is
   not in the picture.
3. Leave the room. In `sbpe/sc_boss_logs/`:

       scboss_<date>_<time>.jsonl.gz       the recording (gzip, about 25 MB for a full fight)
       scboss_<date>_<time>.summary.txt    the report - read this
       scboss_<date>_<time>.digest.json    the same, for tools and for --aggregate
       scboss_<date>_<time>.textures.json  which sprite came from which page, page hashes
       scboss_<date>_<time>_stills/        screenshots (Windows, game in the foreground)
       textures/                           the sky images and every sprite seen drawn, as PNGs

   Send the `.jsonl.gz`, the `.digest.json` and the `.summary.txt`. The digest
   alone (about 2 MB: it keeps every object's generator parameters so fights
   can be pooled) is enough to add a run to the chances and the mechanics; the
   recording is what anything new is measured from.

Offline, with plain Python 3.6+ and no game:

```bash
python sc_boss_recorder.py sc_boss_logs/scboss_20260921_201500.jsonl.gz
```

```bash
python sc_boss_recorder.py --aggregate sc_boss_logs/*.digest.json
```

```bash
python sc_boss_recorder.py --v1 sc_boss_logs/scboss_20260921_201500.jsonl.gz
```

The first re-digests a recording (version-1 `.jsonl` files too — their v2
report goes to `.summary.v2.txt` so the old `.summary.txt` stays). The second
prints and writes `sc_boss_aggregate.txt/.json`: for each stop of the circuit,
which shape it chose, how often, and a 95 % interval. The third produces the
version-1 report for comparison.

## What is in a recording

One JSON object per line, `k` naming the kind. `t` is milliseconds on the
server sub-world clock; positions are mPixel (1 lpx = 512 mp = 2 client px);
velocity 131.072 units = 1 lpx/s.

Everything version 1 wrote is still there, unchanged: `hdr`, `seg`, `world`,
`bounds`, `tiles`, `decor`, `gfx`, `spawn`, `chg`, `mv`, `pos`, `anim`, `hb`,
`gone`, `gu`, `ou`, `hit`, `plr`, `ally`, `chat`, `clock`, `note`, `end`. Two
fixes: `gfx` now reads the view's own graphics set, so the scatter decoration
(thunder, back rocks, clouds, tentacles) is finally in it — version 1 found
nothing there; and a visual's type is read from its low byte, because the
client leaves junk in the upper bytes.

New in version 2:

| `k` | what it is |
|---|---|
| `fmt` | the field order of the list-shaped records below |
| `roster` | every object alive, once a second — a still platform writes no samples, so this is what says it is still there |
| `stage` | the digest naming a global re-plan of the platforms as it happens: label, pieces, cruise speed, arrival; `fix: 1` when a later event renames it (a formation that turns out to be a nova's entry becomes `prering`) |
| `uniform` | the parallax backdrop: every Uniform (z, parallax, x/y scroll, quality range) and its layers (tile size, depth range, y range, blend, flips, the visual it draws), plus the view's fills |
| `vis` | a Visual, once: an image's page handle, source rectangle and anchor; an animated image's texture and animations; a visual set |
| `anm` | an Animation, once: its length, looping, and each frame's time, texture and elements (page, source, size, offset, angle, opacity, blend, flips, anchors) |
| `tex` | a texture pack, once: its name, data version, image ids, the renderer's handle for each page, and the page file on disk |
| `fx` | a client-side effect animation as it starts: position, rotation, flips, draw rectangle, animation, texture |
| `cam` | the camera: offset, target, shake (magnitude, position, duration) and flash — every frame while it shakes or flashes |
| `draws` | a draw snapshot: every `XDL_DrawTexture` call of one frame (page handle, source, destination, rotation, anchor, flip, colour, blend) and every `XDL_FillRect`, with each handle's page |
| `drawn` | at the end: every distinct sprite rectangle the snapshots saw, and how often |
| `still` | a screenshot: file, reason, where the window was |
| `sprite` | the sprite census: sprites drawn for the first time this recording (texture, source, where drawn, colour, blend), every `sprite_census_every` frames |
| `rig` | each kind of object's rig, once: every animation with its authored hit / hurt / shield boxes over time and its points (x, y, angle) — the boss's, the squids', the players' |
| `pvid` | what the players' own objects are, counted by kind, size and flags (their shots are not recorded one by one) |

Two version-1 kinds carry more now: `gu` also holds **`destroy` events from
other players' worlds** that end one of the server's objects (their shield
eating a shot, a shot landing on them) — `sw` is their world, `why` the reason;
before, such an end looked like the object simply vanished (37 % of the yellow
balls in the nine recordings). And each `ally` row goes on past the name with
pose, facing, animation and invulnerability, 20 times a second.

Samples: platforms and anything in `hot_vids` (plinkos, bomb, bits, dshot,
gshot, rshot, scream by default) every frame; everything else every 50 ms.
Squid shots, squids and hoppers are moved by a stream of server `moveto`
commands (~25 per second) — those `ou` records are the server's own trajectory
and were already in version 1.

## The digest

The same code runs live in the game and offline, fed the same records, and
the harness checks the two come out identical. What it reads out:

- **The fight clock.** Every object the room starts with carries `posetime`,
  the milliseconds since it was created. The boss is created with the fight,
  so `t − (spawn t − posetime)` is the server's fight clock. On it, the swing
  that opens phase 1 lands at **29.99 – 30.04 s in all nine runs**, and the
  ledge breaks at 32.24 – 32.28; on room-entry time the same events spread over
  0.35 s. It should also hold for someone who joins late, but every recording
  so far started with the fight, so that is untested.
- **The stage script.** Every time at least 60 % of the platform pieces get a
  new `wp` or `ell` descriptor within 350 ms, that is one re-plan. It is named
  by where the pieces end up (the rules the formation library was built with),
  cross-checked against each shape's measured envelope, and given its slots,
  cruise speed (which says the phase: 76.3 lpx/s × 1, 1.25, 1.5, 1.75, 2),
  arrival, hold and the one attack it fired. Run on the nine recordings it
  reproduces every event of every run to within 0.06 s.
- **Phases.** The swing, the phase-5 rumble (screen shake, magnitude 4) and
  the kill mark three boundaries; the platforms' speed brackets the other
  three, and when it disagrees with the timers the report says so. Damage per
  phase comes from the boss head's hitpoint counter, which every hit
  decrements and nothing ever raises.
- **Break-ups, with their particles**: the ledge split, the halves' shatter,
  the phase-4 re-split — pieces by width before and after, cells, the sounds,
  how long after the scream — and each burst of `scboss.particle` with its
  count, launch speed, angle spread and gravity.
- **Attacks**: every lob, launch, drop, aimed shot and scream by phase and by
  stage; every nova burst with its centre and ring radii.
- **Squids**: each summon with what was going on (squids and markers alive,
  players, the stage, time since a squid died, damage in the last 5 s) — the
  context needed to find what triggers the extra summons; gaps per phase,
  hatch delay, shot timing, deaths.
- **Vortices, hoppers, lava**: batches, the phase-5 spouts, bomb waves, bits.
- **The backdrop**: each sky layer with its image, page and source rectangle.

### The mechanics finder

The point is not to replay what one fight did but to find the rule that made
it. For every object the boss makes, the digest keeps its whole life — spawn
point and offset from its creator, every field of every motion command in
order, the exact server time between commands, a fit of the motion law behind
anything the server simulates and streams (speed, acceleration, turning,
heading against the nearest player), and how it ended. Then, per kind of
object, every parameter is labelled: **constant**, **one of a few values**
(and whether evenly), **uniform over a range**, **normal**, or other — and
parameters that move together are listed. A random element nobody has noticed
shows up as a parameter that is not constant.

It also records how each **stage transition** is built (the ease-in cut of each
path, the route's corners and each piece's offset, which piece goes to which
slot, compared with nearest-first and with any pairing), how each **formation**
is built (rows, columns, spacing, whether positions sit on a 16-lpx lattice,
extent), the **halves'** free drift after the split and their rise, **how the
halves are cut** row by row, **the re-split** frame by frame (raw lists kept),
**how squids and hoppers move** by distance to the nearest player, and **where
shots aim** (at the player, or where the player is going).

`--aggregate` pools all of it across fights: the generator of every kind of
object from every run at once, the transitions per stage, what each formation's
construction keeps fixed, the cutting statistics and the movement tables. The
pooled result for the nine existing recordings is kept as
[`references/sc_boss_mechanics.json`](references/sc_boss_mechanics.json) (and
`.txt`), and what it says is written up in
[`SC_BOSS_MEASURED.md`](SC_BOSS_MEASURED.md) §11.

## What to record next

Any ordinary run now also sharpens every generator above — the aggregate's
ranges and discrete sets settle with more samples. Beyond that:

Each of these settles something `SC_BOSS_MEASURED.md` §9 still lists as unknown.

- **More ordinary runs.** Every full run adds one sample to each stop of the
  circuit. With eight, the right-hand stop's arrow is 75 % with an interval of
  41 – 93 %; the aggregate report shows the interval shrinking as runs are
  added. Nothing special to do — just record.
- **A run where damage, not the timer, ends the phases.** Every run so far was
  a 20–35-player public run that dealt the phase HP in seconds, so the HP
  column is still COMMUNITY. A small group or a solo attempt that overruns the
  timers makes the report's `over` column positive and its `dealt` column the
  phase's HP, read off the boss's own counter.
- **Leave the squids alive.** The caps (9/15/21/27/33) and the phase-5
  "no new squids while 8+ are alive" rule were never approached (peak 11). A
  run where nobody kills squids shows where the summons stop.
- **Hit a squid the instant it hatches** (the green marker turning into the
  squid). The damage numbers show whether it is invulnerable for half a
  second, as the community says.
- **Stand still somewhere with a clear view of the sky during the intro.** The
  first screenshot and draw snapshot of every run is the backdrop; a view with
  nothing in front of it makes the sky's colours easy to check.

## Traps

- **Draw snapshots hook a function of the game.** They use the subhook library
  SBPE uses for its own hooks, on `XDL_DrawTexture` and `XDL_FillRect`, for
  one frame at a time: armed at the end of `afterUpdate`, removed at the start
  of `onPresent`, before any plugin draws. If the hook cannot be made,
  `remote.log` says so once and the rest of the recording carries on.
  `draw_snapshots = no` turns them off.
- **Screenshots only happen while the game is the foreground window**, and
  only on Windows (it is the same capture `ui_damage_capture.py` uses).
- **Texture crops need to find the game's `data/texture` folder.** By default
  it is next to the `game =` path in `[general]` of SBPE's `config.ini`;
  `texture_dir` overrides it. `.textures.json` records every page's SHA-256,
  so a page can be matched against the copies in `game/assets/texture`.
- **The boss's `hitpoints` is not its health.** It is a counter the client
  decrements for every hit it applies; it starts at 1 and only goes down. That
  is what makes it a damage meter.
- **Your damage and the server's reaction are on different clocks.** A local
  hit changes the counter at once; the server's answer arrives a buffer plus a
  ping later.
- **Nothing is written to game memory**, apart from the one-frame draw hook.
  The plugin puts itself first in SBPE's callback order so it sees objects
  before `squid_prediction` shifts the green markers off screen for a frame
  (and undoes that shift if it ever sees one).
- **A room is identified by its music, not its zone.** Boss arenas carry no
  zone name, so `zones = sc_boss` is matched against both fields, ignoring
  case, `_` and a `.ogg` suffix. A room it declines is logged once to
  `remote.log`.

## Options

Everything from version 1 still applies (`zones`, `sample_ms`,
`platform_sample_ms`, `record_*`, `max_mb`, `analyze`, `indicator*`). New:

| option | default | |
|---|---|---|
| `compress` | yes | write `.jsonl.gz` |
| `roster_s` | 1.0 | how often to list every object alive (0: never) |
| `hot_vids` | plinkos bomb bits dshot gshot rshot scream | sampled every frame |
| `record_visuals` | yes | textures, the parallax sky, sprite frames |
| `record_fx` | yes | the client's own effect animations |
| `fx_per_s` | 60 | at most this many new effects per second of game time |
| `record_camera` | yes | camera, shake, flash |
| `draw_snapshots` | yes | every sprite drawn, one frame at a time |
| `max_draw_snapshots` | 40 | per fight |
| `stills` | yes | screenshots at the digest's moments |
| `still_every_s` | 20 | and this often besides (0: only at moments) |
| `max_stills` | 150 | per fight |
| `still_format` | jpg | `png` for lossless |
| `still_quality` | 90 | JPEG quality |
| `texture_crops` | yes | cut the sprites out of the texture pages |
| `texture_dir` | (blank) | where the pages are, if not beside `[general] game` |
| `indicator_detail` | yes | phase, stage and squids on the status line |
| `record_client_destroys` | yes | boss objects ended by other players' clients |
| `record_player_blockers` | yes | players' shields and walls (not their shots) |
| `record_rigs` | yes | every rig's authored boxes and points |
| `sprite_census_every` | 30 | frames between sprite-census frames; each costs a few ms, 0 turns it off |
| `ally_sample_ms` | 50 | the other players, now 20 times a second (was 100) |
