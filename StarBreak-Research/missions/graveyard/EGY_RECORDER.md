# Elite Graveyard capture

**Superseded 2026-09-25** by the single fighter-side plugin
[`egy_ai_capture.py`](EGY_AI_CAPTURE.md); this watcher recorder is disabled in
the SBPE config and kept for the recordings it made (the look, textures,
draws). What it measured is in [EGY_BOSS_MEASURED.md](EGY_BOSS_MEASURED.md).

For where the Graveyard work stands, see [EGY_HANDBOOK.md](EGY_HANDBOOK.md).

`research/tools/sbpe/egy_recorder.py` is an SBPE 1.7 plugin for measuring the
live Elite Graveyard fight before building it in Godot. It is generated from
`research/tools/sbpe/egy/` plus the tested reader and visual capture methods
in `sc_boss_recorder.py`; edit the source parts and rebuild it with:

```sh
python3 research/tools/sbpe/egy/build_egy_recorder.py
```

The installed copy is `~/Downloads/sbpe-windows-1.7.0/plugins/egy_recorder.py`.
The recorder runs **only in Elite Graveyard**. Each Hulk room visit gets a
separate file labeled `boss` or `preboss`. The boss label requires zone or
music `hulk_boss`; rooms whose zone or music starts with `hulk` are preboss.
The actual zone, music, floor, difficulty value and world ID are preserved.
Other rooms produce no recording.

## What it records

- Every server object, including distinct scavenger variants: its exact visual
  ID, complete `Properties` snapshot, initial and changed health/armor/damage,
  animation, motion descriptor, position every update frame, active damage
  boxes, creation ID/creator link, server commands, damage events and removal.
  Players, their own shots and allied players are included. The recorder does
  not collapse all scavengers into one enemy type.
- Room bounds, full tile grid at entry and when bytes change, every frame's
  terrain/platform/wall object and its collision state, decoration recipe and
  placed graphics, including moving scatter and named groups. All encountered
  Visual, Animation, Texture and rig records preserve atlas source rectangles,
  frame timing, points and authored boxes.
- Full atlas page PNGs for the room's loaded texture packs, plus `hulk` and
  `base` pages during EGY visits, and `ui` pages for the HUD. `*.pages.json`
  has SHA-256 and byte counts. Every rendered frame's draw calls are recorded;
  sprite crops and foreground screenshots are also enabled by default. An
  unmapped draw handle is reported, and a frame reaching the hook cap emits
  `capture_limit`.
- Per-frame population counts by exact family and owner type. They give the
  observed peak needed to estimate the encounter's entity cap. The client
  does not expose a server-rejected spawn request, so a single run proves only
  a **lower bound**; repeated maker pauses near a stable peak are evidence for
  an actual cap.

The report keeps provisional family names (`loader_candidate`,
`drone_maker_candidate`, `preboss_generator_candidate`) separate from the
exact atlas visual ID. `hulk.eloader` and `hulk.scavengerloader`, for example,
are *candidate* mech sprites until live recordings establish which corresponds
to the opening wave. The raw records and source visual ID stay available if
that mapping changes. A `hulk.scavenger*` variant is retained by full name,
allowing rushing, shooting and post-mech creatures to be measured separately.
Trial boss data identifies five `hulk.weakspot*` generators and five matching
`hulk.accesspanel*` openers; the right wall pieces are `hulk.bwall`.
The full measurements and their group-run limitations are in
[EGY_TRIAL_FINDINGS.md](EGY_TRIAL_FINDINGS.md).

## Questions the report answers

`*.summary.json` and the readable `*.summary.txt` include:

- first observed loader/barrel/turret/generator counts; the complete type
  catalog, health, damage, lifespan, movement and animation frequencies;
- exact server creator links, plus separately labeled nearby scavenger spawns
  after a loader's death (a spatial candidate is never claimed as parentage);
- drone spawn intervals from maker entry, the prior drone spawn, the prior
  drone death and the maker's last animation; drone deaths after maker death;
- every ship position, x/y excursion and vertical turn; gate and weak-spot
  visual transitions; generator losses and platform collision changes in the
  following second, plus broader simultaneous platform-change batches;
- turret positions relative to the ship, projectiles created by each turret,
  shot heading against each observed player's position, and projectile steering
  step/turn distributions. These are the measurements for fixed-direction
  versus player-targeted fire and regular versus seeking shots;
- barrel damage, destruction and created children; player invulnerability
  changes and sampled health after an observed ship wreck;
- enemy animation and movement state transitions with time in the previous
  state, nearest-player distance, nearest-other-enemy distance, nearest-terrain
  distance and remaining client-side health.

A Spark observer can record while another player fights without installing the
plugin on the fighter's client. The raw `ally` rows include that player's
position, size, health, pose, facing, animation and invulnerability on every
client update. The report excludes Spark positions from aim and state analysis
and identifies whether a shot was compared with the local player or an ally.
The ally data do not expose the fighter's direct velocity or private inputs;
velocity can be derived from sampled positions. Keep the fighter within your
client's observed room and view when possible so that relevant client effects
and rendered visuals remain available. The watcher may still lag, but its work
runs on the Spark observer's client. The fighter does not need any plugin.

The [developer's enemy AI post](https://www.crunchy.com/building-levels-pt-1-creating-enemies.html)
describes separate movement/attack state machines and triggers involving time,
player proximity, enemy proximity, terrain, health and event spacing. That is
why the recorder preserves the underlying state context rather than assigning
one behavior to a visual ID.

The raw `*.jsonl.gz` is authoritative. Position is in **mPixel** (512 mp per
Godot logical pixel); velocity is in client units (131.072 per logical px/s);
`t` is the server sub-world clock in milliseconds. A sprite can change visual
ID without getting a new object ID. Boss hitpoint fields can be counters
rather than true health, so inspect their change history and bitmask before
using them as HP.

## Using the capture

Leave the plugin enabled and play normally through preboss floors and the boss,
or stay in the same room as a Spark while someone else fights. On room exit it
writes `sbpe-windows-1.7.0/egy_logs/`:

```text
egy_boss_<timestamp>.jsonl.gz       complete frame and event stream
egy_boss_<timestamp>.summary.json   indexed analysis, for smaller files
egy_boss_<timestamp>.summary.txt    readable analysis or offline instruction
egy_boss_<timestamp>.pages.json     full atlas page manifest
egy_boss_<timestamp>_pages/         copied page PNGs
egy_boss_<timestamp>.textures.json  sprite crop manifest
egy_boss_<timestamp>_stills/        foreground screenshots
```

Files for `preboss` rooms use the same pattern. The orange bottom-right
indicator names the current category and elapsed time. A crash may leave a
partial gzip; the offline reader stops at the last intact block. Analysis runs
in a background thread for files below `ingame_analysis_max_mb`. Large files
get a short offline instruction instead. After play, generate the indexed
`*.summary.json` and readable `*.summary.txt` for a large recording with:

```sh
python3 research/tools/sbpe/egy_recorder.py \
  /path/to/egy_logs/egy_boss_<timestamp>.jsonl.gz
```

Send the **whole `egy_logs` folder**, including page PNGs, for reconstruction.
One complete boss run, a preboss run with drone makers, and additional runs
that leave drones alive or stress the entity population will reveal more than
one run alone. The capture already separates room visits and identities, so
ordinary play remains useful.

The watcher defaults remain exhaustive: object, player, ally and collision
states, all rendered draw calls, foreground screenshots, sprite crops and full
atlas pages. Gzip compression uses its fastest level. A full boss recording
will be large and can lag the watcher. The supplied group-fight trial had
16,788 game updates and 17,013 draw frames; about 471 MB of its 514 MB
uncompressed stream was draw data. These are trial measurements, not a solo
fight model. The recorder now records only EGY rooms, so unrelated rooms do
not add work or files. The final `egy_capture_status` record includes plugin
update-time and per-stage timings to identify any remaining spikes.

An optional [fighter probe](../tools/sbpe/egy_solo_probe.py) is installed but
disabled. If enabled on the fighter's own SBPE client, it writes only local
position, direct velocity, collision flags, health, pose and animation to
`egy_solo_logs/`. It makes no world scans, draw hooks, screenshots or atlas
copies. On a separate fighter installation, set
`[plugin_egy_recorder] enabled = no` and
`[plugin_egy_solo_probe] enabled = yes`; leave the supplied Spark installation
as configured. Match the two raw files by room seed and server `t` when both
are used. The Spark watcher alone is sufficient for the main boss study.

## Verification

The fake-client test covers preboss and boss recording, skipping ordinary rooms,
Spark and ally targeting, creator links, population, health/terrain events, the
ship/gate/generator sequence, draw-hook
coordination with another recorder, in-place tile changes, visuals and the
offline summary:

```sh
python3 -m venv /tmp/egy-env
/tmp/egy-env/bin/pip install cffi pillow
/tmp/egy-env/bin/python research/tools/sbpe/harness/egy_capture_test.py \
  research/tools/sbpe/egy_recorder.py
/tmp/egy-env/bin/python research/tools/sbpe/harness/egy_solo_probe_test.py \
  research/tools/sbpe/egy_solo_probe.py
```

This uses SBPE's own `cdefs` with a simulated client. It proves the plugin
loads and records those structures, but the `hulk_boss` identification and
candidate sprite roles still need a live run to confirm them.
