# Elite Graveyard trial capture findings

Source: `~/Downloads/egy_logs/`, collected 2026-09-24.
These were **group runs**, not solo runs. Counts and timings below describe the
recorded visit; they are not universal boss constants. The recorder was the
original exhaustive version and ran outside EGY too.

## Capture cost

The 142.3-second boss log has 16,788 update frames, 17,013 draw frames, 79
foreground screenshots and 7,889,548 draw calls. Its JSONL stream is about
514 MB before gzip, of which about 471 MB is the `draws` records. This strongly
supports the per-frame render hook and serialization as the main source of
observer-side frame drops. The current watcher keeps those data because the
user wants exhaustive capture, but records only EGY rooms. The optional fighter
probe has no render hooks or screenshots, and the fighter can run no plugin.
**All 79 boss still PNGs have the same SHA-256.** Their visible image shows a
preboss scene despite boss timestamps. They are stale captures and must not be
used to validate the boss visuals or event timing. The raw draw rows, atlas
pages and world events still advance; verify future screenshot hashes early.

## Boss room sequence in this visit

- At the first frame: three loader candidates (`hulk.eloader` or
  `hulk.scavengerloader`), one `hulk.standingbarrel`, twelve
  `hulk.bossgunturret`, five `hulk.weakspotclosed` generators, five associated
  `hulk.accesspanel*` openers, and two `hulk.bwall` pieces at the right wall.
- The `hulk.dropship` object exists at the first frame, outside the right edge
  of the room. The right wall pieces start moving at 11,945 ms. The ship's
  rectangle first overlaps room bounds at 16,855 ms. The recorder now
  distinguishes object creation from arena entry.
- The five access panels light at 32,332, 56,501, 76,830, 96,454 and
  115,052 ms. Their paired weakspots open and then change to
  `hulk.weakspotdestroyed`. Destruction times are 41,380, 61,680, 81,328,
  99,901 and 118,621 ms. The report's `platform_changes_next_second` at each
  destruction is the **weakspot object itself** changing state; it is not
  evidence that all 22 ship ledges deactivated then. Separate
  `hulk.bossledgeshort` collision changes happen in batches at other times.
  The ship changes to a wreck at 122,666 ms.
- The report pairs each panel with its nearest weakspot and preserves the
  object IDs and exact transition times. `hulk.fgen` appears on preboss floors
  and is no longer counted as one of the five ship generators.

## Drone makers and players

The boss log has twelve drone spawns; a sampled preboss log has two. Their
server create events have **no creator ID**. In both logs, every drone appears
within one logical pixel of a `hulk.scavengerengineer` at spawn. The current
report uses a labeled proximity candidate to measure maker and replacement
intervals while retaining exact creator links in a separate field. Spatial
proximity alone does not prove server parentage.

The boss log has the local fighter plus several other players, recorded in
`ally` rows on nearly every update. Their positions, pose and health are
available to a Spark observer; direct velocity and private inputs are not.
The report now excludes Sparks from aim analysis, reports all available player
aim candidates in group fights, and marks the nearest player comparison as
unconfirmed targeting.

## Still open

The peak `enemy_candidate` population was 45 in this group run. It is a lower
bound on any boss-room entity cap, not proof of the server's actual limit. A
preboss trial reached 129 on this same recorder metric, so do not carry the 45
over to all EGY rooms. The local and two remaining allied players had no
sampled HP decrease after the wreck, although their client-side invulnerable
flags stayed false; no deliberate post-victory hit test was recorded. Solo behavior,
Spark observation in the live client, turret target selection and drone maker
timing after a drone's death need purpose-built runs.
