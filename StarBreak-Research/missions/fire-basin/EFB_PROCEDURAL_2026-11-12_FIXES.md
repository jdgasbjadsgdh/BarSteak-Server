# Procedural EFB floors: fixes after the first live day — 2026-11-12

USER-REPORTED (via the main session), live since the 04:00 deploy: "some efb
parts are a bit messed up" (an orange grid block, piled enemies, enemies in
rock), then "just fix the floors that have that problems": the generator stays
as it is (research/docs/EFB_PROCEDURAL_2026-11-11.md); only what makes those
floors is fixed.

`game/tools/efb_pieces_scan.tscn` draws floors through the client's own tiler,
headless, and reports for each one:
- untiled terrain (a tile vid no drawn tile covers) and unresolved tile patterns;
- piles (3+ hostiles within 24 px);
- hostiles over rock (a slope counts only its solid half);
- with `--walk`, walkers that end deeper in rock after 15 s, each with a
  stand-in player beside it;
- moving ledges whose waypoints leave the floor.

It runs with `--recorded` for the baseline.

| check | recorded floors (30) | procedural before (839) | procedural after (199 walked + 200 static) |
| --- | --- | --- | --- |
| untiled terrain / unresolved patterns | 0 / 0 | 166 / 236 floors | 0 / 0 |
| walkers into rock (tunnelers, mites) | tunnelers on 6 of 9 tunneler floors (old library); 0 (new) | not walked with the old library | 0 |
| moving ledges' waypoints off the floor | 0 | every moved one (its law kept the recording's positions) | 0 |
| hostiles over rock | turrets 1/3, bats 2/3 (as placed live) | the same species and shares | the same |
| piles | bugs and debris clusters (p50 4, max 13) | the same (p50 5, max 13) | the same |

## Causes and fixes

- **The orange grid: two ledge rows a cell apart** (every untiled object was an
  `ice.ledge`). A ledge just below one piece's cut met a ledge just above the
  other piece's. No recorded floor puts overlapping ledges closer than 2 rows,
  and the tiler has no pattern for 1. `pieces.py` now keeps every cut one cell
  clear of a ledge (`LEDGE_CLEAR`), so ledges across a join are 3+ rows apart.
  Cuts per floor fell, e.g. sector_3 to 1-7. Distinct floors in 40 seeds:
  entry 39, sector_1 40, sector_2 21, sector_3 7, final approach 34.
- **Moving ledges.** An `ice.wledge`'s waypoint law names absolute positions.
  `fullrun_efb_pieces.cpp` now moves the law with its piece (`moved_law`);
  before, a moved moving ledge flew back to its recording's place.
- **Enemies in rock.**
  - Tunnelers took their walk from a wall under them only. One standing on a
    ledge (51 of 79 on the recorded floors) walked ±640 px through rock.
    MEASURED live (69 tunnelers): each walks its own support, wall or ledge,
    end to end. That is now the rule (game runs only,
    `fullrun_efb_live.cpp`), and a wall beside it ends its walk.
  - Bats flying through rock is live behaviour: 197 of 829 tracked live bats
    went into it, 44 wholly.
  - Chargers flagged on slopes were walking a slope's open half.
- **Piles.** None beyond live's own clustering on the placed floors.
