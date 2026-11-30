# HUD, Hive and browser delivery — 2026-10-15

## HUD and controls

The installed SBPE `plugins/dps.py`, `dps2.py`, `extra_info.py` and `fps.py`
were read as reference; installed plugins were not changed or launched.
Godot ports their self/ally totals, percentages, one-second damage sum,
session peak, zone/floor naming and top-right FPS style. FPS averages actual
frame intervals over one second, refreshing every half second. No artificial
native-client time-reserve value is displayed. Private dummy damage remains
private; real party damage is delivered separately from the hitter's feedback.

`/quick` is on at startup; `/quick off` restores full missions and the host
continues to control the setting. The bottom-right view notice was removed.
The Commands settings section and its command-binding implementation were
removed at the user's request.

Checks: HUD **20/20**, health HUD **11/11**, view controls **32/32**,
settings **30/30**, quick mode **74/74**, damage **90/90**, and localhost
ENet party DPS **6/6 host + 7/7 client**. The networking test verifies actual
post-mitigation feedback, no duplicate own damage, map filtering and privacy.

## Hive split origin

Reference: `localserver/maps/sc_hive/session.py`,
`ScHiveLiveSession._clear_split_origin`, source commit
`13ee4aa59ec43a409557e047a30f8fda306ac6cf` (MIT).
The reference moves both child rectangles backward out of terrain before
launching them: up to 64 half-pixel steps. Godot previously spawned them at
the collision ray's contact point, leaving their boxes overlapping terrain.
One child could immediately burst on an adjacent platform.

`HiveProjectile._clear_split_origin` now applies that clearance once and gives
both children the same cleared origin. Velocities, split angle, damage and
normal/Elite multipliers are preserved. Shards still collide with terrain
normally after they launch; no blanket invulnerability was added.

`hive_split_verify.tscn`: **707/707 passed**, including a wall/ledge corner
that produced one surviving child before the fix and two afterward in both
difficulties, plus a larger sweep of 234 normal/Elite trajectories.
The older all-in-one `hive_boss_probe` is not a clean validation of the current
reference port: it still asserts superseded residue size/lifetime, phase HP
and contact values, and did not finish its old stage-clock path. These legacy
expectations were not used to justify the split fix. Simulator guard: **9/9**.

## Chromebook delivery

The repository has desktop local-preview helpers (`Play.bat`, `Play.command`)
that launch a Python HTTP server. ChromeOS play must instead use an approved
hosted game URL. The Web preset already uses single-threaded WebAssembly and
does not require cross-origin isolation headers.

Each Web export now creates **BrowserUpload.zip** with an `index.html` entry
and website assets only. Desktop launchers, Python and executables are excluded.
The shell's existing fetch adapter loads gzip WASM/PCK directly, so their large
uncompressed duplicates are omitted from the upload. Non-index export filenames
remain valid: only the HTML entry is named `index.html` in the upload ZIP, while
its relative engine and asset references keep their original names.

The initial 9-file ZIP was **187.68 MiB**. The subsequent complete-audio fix
in `WEB_EXPORT.md` raises it to **191.91 MiB**. Validation checks its entry point, browser-only
contents, compressed-data equality to the export, safe relative names and
[itch.io's documented limits](https://itch.io/docs/creators/html5).
The ZIP alone was extracted and served on a separate localhost origin in
headless Chrome, without the desktop launcher and without uncompressed WASM/PCK.
The game reached the play screen and accepted the start click. A real managed
Chromebook and its school policies were not available to test. Nothing has
been published to a public site.

Browser delivery does not add support for desktop ENet/Tailscale multiplayer
or the Windows-only full-map Python worker. If the school blocks the hosted
site or WebAssembly, school IT must approve it. The package does not alter
managed-device policy.

See `WEB_EXPORT.md` for upload steps. Generated files and logs stay in ignored
`builds/browser-share` and `builds/verification`.
