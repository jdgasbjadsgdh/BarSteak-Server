# EFF evidence recorder — Mac, 2026-10-20

The user's next mission is improving Elite Fire Forest, especially its enemy AI.
They requested a recorder for their Mac SBPE, with enemy types and positions
preserved at each room's inception, original textures, bullets and map export.
Their latest requirements are **EFF-only activation** and a **bottom-right indicator**.
They will supply the exported recording to drive the reconstruction pass.

Implementation and usage: [native Mac EFF recorder](../tools/sbpe_mac_eff/README.md).
Source and installer are under `research/tools/sbpe_mac_eff/`, separate from
the older simulator-only Python helpers. Those helpers and their guards were
not changed. This new Mac retail recorder is directly authorized by the user's
current request and does not launch or control the game itself.

Installed into `~/Downloads/SBPE-Mac-Windows-Parity`; their usual
`~/Downloads/SBPE-Mac/RUN.command` already forwards there. The existing running
game was left alone. Restart SBPE to load the new dylib. Capture begins at the
first verified EFF CreateWorld, before native dispatch; normal Forest and other
missions do not record. One run can contain multiple separately saved room
visits. Leaving EFF closes the log. To share it, double-click
`SBPE-Mac-Windows-Parity/EXPORT EFF CAPTURE.command`.

Each entry retains the raw server snapshot and all object properties, including
hostile visual/type IDs and exact positions. The v2 recorder keeps every server
motion/pose/create/destroy/damage message, samples observed state at 20 Hz with
an immediate first frame per room, records changed active damage hitboxes and
retains original Forest/base PNG/BPB files through a shared hardlink cache.
Full-rate renderer interception and unrelated asset copies were removed after
analysing the first two runs. Old v1 recordings remain fully readable.
The exporter writes per-visit initial JSON/PB, an enemy CSV, structural SVG map,
compressed event/frame logs, asset hashes, completeness checks and a ZIP.

Two actual eight-room runs were exported completely: no record gaps, malformed
records, native losses or missing textures. A doubled page number in exported
texture filenames was corrected, including in those generated manifests.
See [EFF_CAPTURE_FINDINGS.md](EFF_CAPTURE_FINDINGS.md) for the data audit,
implemented changes and remaining uncertainty.

Validation: Python codec/export/revisit/projectile/crash-recovery fixtures;
native Intel/Rosetta dispatch trampoline, EFF gates, exact enemy snapshots,
20 Hz rate limit, immediate room state, hitbox deduplication, queue failure,
background gzip writing, hardlinked assets and clean shutdown under ASan/UBSan;
the pinned game/dylib binary verifier. The v2 recorder has not yet been loaded
in a live EFF run; restarting SBPE loads it.

Use a fresh run and visit every room. Initial state means the exact server
snapshot at client entry. A late join cannot reconstruct the room's earlier
state; unvisited rooms and private server AI internals are unavailable. The
new data should inform measured EFF corrections, not an unsupported claim of
having obtained the real server AI source.

**Removed from SBPE (2026-10-21, USER-STATED).** The EFF recorder was replaced by
the [Elite Fungus Cave recorder](../tools/sbpe_mac_efc/README.md), which uses the
same hooks and format. Both hook the same dispatch, so only one is installed.
`eff_captures/` recordings stay in the SBPE folder; this directory's exporter
still reads them, and the EFF export command/tools are in that install's backup.
