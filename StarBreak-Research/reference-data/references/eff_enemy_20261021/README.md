# EFF enemy evidence — 2026-10-21

Derived from the user's three native Mac SBPE recordings dated 2026-10-20.
See [the behavior report](../../EFF_ENEMY_BEHAVIOUR.md) for conclusions and
[the analysis README](../../../tools/eff_analysis/README.md) for reproduction.

This directory is analysis evidence, not shipping runtime data. Original raw
captures and their owned Forest/base texture assets remain under
`~/Downloads/SBPE-Mac-Windows-Parity/eff_captures/`.

| Raw session | SHA-256 of `capture.sbc.gz` |
|---|---|
| `20261020-210128-840894000-51017` | `b9fcc4edd5172db5b15cfd94e752fdeb7c84c8d2ee04056473969b00f0e6be7b` |
| `20261020-210728-516658000-51017` | `35b611aa432b1ab86f083403266a1ed7925cff14d68a25dc49288229c36ada09` |
| `20261020-212616-599898000-52924` | `34ab8d66d244988661e453943d9f12976f57f3c6bae95af092fdfef48ac5955b` |

All three native status files report clean shutdown, zero lost records and zero
asset errors. The audit reports zero sequence/decode errors across 24 entries,
and the rebuilt enemy tracks report zero unknown-object updates. Every-frame
character census has a maximum of one character in all 24 visits.

An entry state is the complete state received at that entry. It cannot reveal
inaccessible server history before the recorder entered. Missing destroy events
do not prove survival. A stationary-parent muzzle mode is stronger evidence than
a raw difference against a moving parent's last commanded target.

The original bundled reference archive was not modified. Its SHA-256 remains
`76799ad119490f291c2b6555fd8f472001e07aac98a348085987b8093ffd400b`.
