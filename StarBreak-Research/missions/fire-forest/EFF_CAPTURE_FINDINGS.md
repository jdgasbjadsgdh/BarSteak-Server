# Elite Fire Forest capture findings — 2026-10-20

**2026-10-21 continuation:** [EFF_ENEMY_BEHAVIOUR.md](EFF_ENEMY_BEHAVIOUR.md)
extends the enemy audit to three native sessions / 24 visits, adds explicit
Trooper FSM support and further emitter/motion corrections, and documents the
remaining room-content and boss-policy gaps. The two-session counts and earlier
cooldown implementation described below are historical; the new report and
`references/eff_enemy_20261021/` contain the current enemy evidence. The texture
and recorder findings below still apply.

## Evidence

Two native Mac SBPE recordings contain eight complete room entries each: floors 0–6 and the boss. Every binary record was streamed through the audit; every server event and entry snapshot was retained. There are 81,438 rendered frames in total. Both recordings closed cleanly with zero lost records, zero malformed records and zero asset-copy errors. Initial states preserve enemy visual/type IDs, positions, facing, pose and all received properties, separately for each visit.

Original sessions remain under `~/Downloads/SBPE-Mac-Windows-Parity/eff_captures/`. Compact evidence lives in `references/eff_capture_20261020/`: per-room initial JSON, all decoded server events, sampled observed objects and ordered native draws. `audit_capture.py` rebuilds these from the original logs.

| Session | Visit / floor | Initial objects | Ownership-2 objects | Duration (s) |
|---|---:|---:|---:|---:|
| 20261020-210128-840894000-51017 | 1 / 0 | 355 | 69 | 17.5 |
| 20261020-210128-840894000-51017 | 2 / 1 | 319 | 63 | 31.6 |
| 20261020-210128-840894000-51017 | 3 / 2 | 32 | 3 | 4.8 |
| 20261020-210128-840894000-51017 | 4 / 3 | 383 | 80 | 75.2 |
| 20261020-210128-840894000-51017 | 5 / 4 | 48 | 1 | 28.6 |
| 20261020-210128-840894000-51017 | 6 / 5 | 472 | 99 | 30.0 |
| 20261020-210128-840894000-51017 | 7 / 6 | 131 | 20 | 13.3 |
| 20261020-210128-840894000-51017 | 8 / boss | 138 | 1 | 152.7 |
| 20261020-210728-516658000-51017 | 1 / 0 | 217 | 58 | 19.1 |
| 20261020-210728-516658000-51017 | 2 / 1 | 186 | 41 | 13.5 |
| 20261020-210728-516658000-51017 | 3 / 2 | 32 | 3 | 3.0 |
| 20261020-210728-516658000-51017 | 4 / 3 | 198 | 42 | 23.2 |
| 20261020-210728-516658000-51017 | 5 / 4 | 48 | 1 | 37.7 |
| 20261020-210728-516658000-51017 | 6 / 5 | 349 | 120 | 25.0 |
| 20261020-210728-516658000-51017 | 7 / 6 | 140 | 21 | 16.3 |
| 20261020-210728-516658000-51017 | 8 / boss | 141 | 1 | 163.4 |

The ownership count includes any server object marked hostile, including encounter mechanisms; full properties and visual IDs distinguish their types. A late join preserves the state sent at entry, not inaccessible earlier server history.

Raw capture SHA-256:

- `20261020-210128-840894000-51017`: `b9fcc4edd5172db5b15cfd94e752fdeb7c84c8d2ee04056473969b00f0e6be7b`
- `20261020-210728-516658000-51017`: `35b611aa432b1ab86f083403266a1ed7925cff14d68a25dc49288229c36ada09`

## Texture corrections implemented

The captured Forest PNG/BPB files match the project’s source files byte for byte. The defects were in terrain generation, draw ordering and atlas import support. No replacement artwork was made.

1. **Exterior fill:** native `TileMap::generate` treats EMPTY (255), the external set and transition set as allowed exterior neighbours. `WorldTiles` omitted EMPTY, filling empty space with excessive transition art. Restoring that lookup entry changes the recorded entrance from 6,881 to 5,213 terrain placements. All 572 frozen native terrain draws now match atlas region, world pivot, rotation and flip. The world bounds match `(416, -384, 7776, 3392)` client pixels. The source is the recovered native `TileMap::generate`, around lines 254950–255060 in `~/Downloads/mvmmoclient.exe.c`.

2. **Painter order:** page-sorted chunks reordered overlapping Forest grass and rocks. Forest now retains native row traversal order in contiguous spatial batches. Other packs keep their existing batching. Atlas-only offline renders of the checked view differ from the native draw sample at 82,973 pixels with the former page order, versus 803 with row order. These are CPU raster comparisons; fringe/culling differences remain, and this is not a claim of whole-frame GPU pixel identity. `compare_textures.py` writes the images and comparison JSON in `game/artifacts/`.

3. **Original-sheet imports:** Forest was absent from `texture_layouts.json`, causing its sheets to be refused or to lack source-to-mip conversion. The paired BPB descriptors provide a complete bijection of 1,313 sprites from four downloaded pages to the bundled atlas pages, preserving dimensions and trim offsets. Visible stock pixels agree at 99.9659%; this small source/mip pixel difference is retained, not painted over. The live importer now accepts all original Forest sheets together and preserves each source sprite region.

## Emitter corrections implemented

The [Crunchy enemy-design article](https://www.crunchy.com/building-levels-pt-1-creating-enemies.html) explains finite-state machines, separate movement/attack controllers, timed actions and decision predicates. Together with `EGY_HANDBOOK.md` and `EGY_LIZARD_BEHAVIOUR.md`, it supports analysing state transitions and decision points instead of fitting continuous player tracking to every shot. The article supplies design principles; the following constants come from this capture, not the article.

The shipped MIT reference archive remains unchanged. `full_map_worker.py` applies a scoped EFF subclass to its ordinary-enemy emitter, retaining the reference state machines and movement. Velocities below use wire units.

- **Bomb crawler:** 269 launch velocity orders. Three cyclic arcs have positive-facing `(xvel,yvel)` values `(20784,-12000)`, `(19283,-22981)`, `(15732,-43225)`, all `yaccel=40`. The prior emitter repeated only the first arc. Horizontal sign follows facing. The capture shows roughly 700–750 ms between the first/second and second/third shots; the longer rest after a triple varies with circumstances. This change restores the arc sequence; the existing reference cooldown/acquisition policy remains an approximation.

- **Bomb dropper:** 55 launch velocity orders. The fan has `(xvel,yvel)` values `(-12202,27406)`, `(0,30000)`, `(19283,22981)` for positive facing, mirrored horizontally for negative facing. Observed multi-shot sequences support approximately 760 ms then 410 ms gaps, now represented by delays 0.10, 0.86 and 1.27 seconds from the attack action. The prior emitter aimed continuously at the player. The burst start, flight routing and between-burst cooldown remain reference approximations.

- **Large plant:** 29 launch velocity orders lie on integer-degree samples of the ±15° cone around upward vertical, speed 30,000, using truncated sine/cosine and `yaccel=30`. This supports a discrete-angle fit; it does not establish the hidden distribution. The prior continuous ±5,000 horizontal range was narrower than observed shots.

Hidden server wake predicates, target acquisition, RNG, patrol decisions, thresholds and cooldown logic cannot be recovered with certainty from two runs. Their approximations remain labelled SIM in the reference policy. These changes improve observed emitters; they do not establish complete original-server AI parity.

## Recorder cleanup installed

The v1 sessions contain about 10.8 GB of uncompressed object/draw records but only about 3.4 MB of server-message records. The v2 recorder removes interception of the native renderer and all full-frame draw buffers. It retains every CreateWorld and server Delta/MTC/compressed Delta, including short-lived bullet events. Object snapshots are capped at 20 Hz, with an immediate first snapshot on each entry; active hitboxes are saved when changed at those sampling points. Only Forest/Forest-s/base PNG/BPB assets are copied. A shared immutable cache supplies per-session hardlinks, avoiding duplicate assets on disk while keeping exported ZIPs self-contained.

EFF-only gating and the bottom-right status indicator remain. Existing raw sessions and their v1 draw evidence were not removed. A doubled page number in exported texture filenames was corrected; both generated eight-room exports now report complete with no quality issues. The exporter accepts both page-prefixed native IDs and legacy IDs. Restart SBPE to load v2; live v2 performance has not yet been observed.

## Verification

- `/quick` on macOS: **80/80** portal/runtime/UI checks, all six real boss workers plus entry-room restoration. The cause was a Windows-only full-run availability gate; the Mac source project now uses installed Python 3. Mac exports still require a bundled interpreter.
- EFF native texture fixture/imports: **1895/1895** checks, including all 572 recorded tiles, preserved batching order and all 1,313 sprite conversions.
- Full terrain: **493526/493526** checks across 812 room recipes. No missing patterns or uncovered terrain centres; the two previously documented EFB unfitted candidates remain.
- Reference worker: **775** exchanges across six full missions, zero failures.
- EFF emitter integration: **155** checks for mirrored crawler arcs, timed dropper fans, death cancellation and plant cone.
- Recorder/export fixtures: **9** Python cases; native Intel/Rosetta fixture under ASan/UBSan for dispatch, gating, snapshots, 20 Hz limiting, immediate room state, deduplicated hitboxes, queue overflow, gzip shutdown and cache hardlinks.

The terrain comparison images are reconstructed from the owned BPB/PNG assets. No live game was launched or controlled for this analysis.

## Supply drops per kill (2026-10-21)

USER-REQUESTED: measure the real EFF health/ammo/EC drop rates and match them;
the user then recorded three more runs. `research/tools/eff_analysis/measure_drops.py`
reads the seven audited sessions in `references/eff_enemy_20261021/` (six
full runs and one entry room) and writes `drop_measurements.json`.

- **Kills.** The server never destroys a killed enemy: the client removes it
  at zero predicted health. A kill is a damageable hostile that leaves the
  20 Hz client samples before the room ends, with no server destroy of its own
  (1,164 kills). The server's `statboost` stat 59 is not a kill counter for
  every enemy (one approach room credited 9 kills while 22 drops fell).
- **Drops.** Every `CreateLoot` falls at a dead enemy's feet within about
  0.2 s of its last sample. Knockback can carry an enemy 80-270 px after that
  sample, so matching is tight in time and loose in place; 535 of 562 drops
  match a kill.
- **Supply items per kill** (HP, ammo, EC; gear and run boosts left out):
  regular enemies 24.5% (768 kills, 95% CI 21.6-27.6), `gobling` 16.8% (185),
  `yjball` 1.1% (88), troopers and large plants 61% (106), hives 10 of 10.
  One HP/ammo/EC mix fits every group: HP 28.8%, ammo 32.5%, EC 1/5/10
  26.8/6.8/5.1%, no 25 EC. A midboss death drops one bundle with exactly one
  supply item (8 kills); the final boss's bundle holds 5-6 supply items,
  mostly 1 EC (5 kills).
- **Applied.** `full_map_worker.py` (`EFF_DROP_CHANCE`, `EFF_DROP_MIX`,
  `EFF_BOSS_BUNDLES`) replaces the reference default (1% HP, 1% ammo, no
  EC); each kill rolls its group, encounter bugs and frogs roll as such, and a
  boss death drops one recorded bundle at random. Other maps are unchanged.
  `test_drops.py` (5 checks against the real worker): tables equal the
  measurement, 60,000 rolls per group match, per-kill groups, midboss and
  boss rooms, other maps unchanged.
- **Not modelled:** gear and run-boost drops (about 0.3 per kill), which this
  game's drops do not include.
