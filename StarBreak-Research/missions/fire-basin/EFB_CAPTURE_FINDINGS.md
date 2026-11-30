# EFB capture findings (partial runs, 2026-11-01)

USER (2026-11-01): "I did some efb partial runs. See what u can get and if any
improvements can be made to the plugin." Recorder: `research/tools/sbpe_mac_elite/`.

## What was recorded

Two Elite Frozen Blight sessions in `~/Downloads/SBPE-Mac-Windows-Parity/efb_captures/`
(14:43 with recorder v4, 14:48 with v5), plus a 2-second ETL session from just before the
game was closed. Both EFB sessions closed cleanly with no lost records, original textures
loaded, and decoded with no errors.

| Run | Floor | Time | Starting hostiles (most common) | `allowrejoin` / `allowteleport` |
| --- | --- | --- | --- | --- |
| A | 0 | 67 s | bug 35, iturret 14, spiner 5 | yes / yes |
| A | 1 | 111 s | rdino 4, mrangthrower 2, mcharger 2, maxethrower 2 | yes / yes |
| A | 2 | 18 s | tunneler 13, rdino 3, yetikong 1 | yes / yes |
| B | 0 | 59 s | bug 23, iturret 10, spiner 6 | yes / yes |
| B | 1 | 76 s | ddebris 33, mcharger 7, rdino 6, msworder 4 | yes / yes |
| B | 2 | 53 s | tunneler 24, rdino 10, yetikong 4 | yes / yes |
| B | 3 | 64 s | **crossbeast 1** (midboss; reported HP 1000) | **no / no** |
| B | 4 | 55 s | bug 26, iturret 18, mrangthrower 6, maxethrower 6, yetikong 5, minicrossbeast 1 | yes / no |
| B | 5 | 37 s | ddebris 34, maxethrower 24, tunneler 14, yetikong 3 | yes / no |

Every room is `iceHard` / music `ice`; the floor number is in the world properties. Each
floor is its own room, and the zone ID stays the same through the run while the game ID
changes every floor. Neither run reached the boss.

## Room generation

EFB floors are assembled from map parts, as EFC's are. EFC's repeated-wall-run method
(`efc_analysis/repeats.py`) applied to the 9 floors finds 36 shared runs of 5 or more walls.
The longest runs (10–19 walls) recur at different positions on different floors and in
both runs, for example run A floor 1 and floor 2 (19 walls), run B floors 2 and 5 (18), and
both runs' floor 0 (18). The two runs' floors 0–2 have different layouts. The midboss room
is a small fixed arena (16 walls, 47 objects). Wall vids are `ice.wall` plus the slope
families `ice.tslope`, `ice.mslope`, `ice.sslope` and `ice.lslope` (shapes 1–4).

This run's structure is 3 floors (0–2), then the midboss on floor 3, then floors 4–5 and
onwards. `game/data/world/efb_run/fullrun` has 4 rooms before the midboss (entry,
sector_1–3). That is one run's evidence; full runs will confirm the floor count.

## AI evidence

The midboss room shows the shape of the evidence: 1,268 server messages over 64 s, of
which 712 are Deltas (1,862 creates, 1,861 destroys, 1,852 offsets) and 556 are motion
orders, mostly `ice.crosspart` (1,807), `ice.crossseed` and `ice.crossx` (27 each). Object
samples ran at about 24 Hz, because this Mac renders at about 48 fps and the 33 ms limit
lands on every other frame.

## Backgrounds

Snapshots hold the real backdrop: full-screen tint fills plus about 550 `ice` sheet draws
each, so the flat-background bypass works. They covered 97–100% of the room area the
camera showed. Draw handles that are not in any pack (about 15 per frame) are the
client's dynamic text textures.

## Recorder v6 (installed 2026-11-01 15:08)

- **Midboss at full rate.** The Crossbeast room is the only one without `allowrejoin`, and
  its zone and music are the run's, so v5 sampled it at about 24 Hz. v6 samples every
  rendered frame in a room without `allowrejoin` once the session has seen it set. EFC
  never sets it, so nothing changes there.
- **New-area background snapshots.** The "camera moved 192 px, at most once a second"
  rule became "a tenth of the view is background no snapshot of this visit has held,
  at most 4 a second", on a 128 px grid clipped to the room. Replayed on these runs, it
  holds 98–100% of what the camera showed with about a fifth fewer snapshots, and
  a fast crossing can no longer outrun it.
- **Exporter.** Sheets from other packs (ui, title, lobby, home, hulk) are no longer
  reported as missing textures, which had marked both sessions incomplete. They are listed
  under `other_pack_sheets`. Each room now reports `background.snapshot_coverage_pct`,
  clipped to the room so SBPE's zoom-out does not count area outside it.

## Still needed

- The boss room (`ice_boss`) and floors after 5.
- 3 or more full runs, to fill each floor's set of parts and confirm the floor count.
- Vanquished, ETL and EUB runs.
