# Eschaton midboss entrances and closed portal art

User requests, October 14, 2026: move all midboss entrances to Eschaton's left
side, use their own zone's portal artwork, finish the reference simulator's
closed artwork, retain the EFB entrance size, and prevent negative armor.

The source simulator is `yosukira/starbreak-singleplayer`, commit
`13ee4aa59ec43a409557e047a30f8fda306ac6cf`. Its `maps/lobby/scene.json` says
`portal_state: closed`. Its `maps/lobby/templates.json` selects the separate
`nu*portal` BPB clips, with pose 1 and facing 0. The running isolated native
client's diagnostic actor records also identify those clips. This is the
source of the closed art choice; no brightness multiplier is applied.
`game/tools/closed_portal_reference.json` records the source map, templates
hash, portal properties and bundled BPB hashes.

Shared Cathedral/Hive entrances use `lobby.nuscportal`, idle state 0
(pose 1, 21 frames, 33 parts per frame). The simulator's
`localserver/maps/hub/rules.py::closed_portal_vid` explicitly prepends `nu`
to portal names, preserving their namespace; `lobby.scportal` becomes
`lobby.nuscportal`. The earlier open idle and `ANIM_USED` selections were
incorrect. Used animation 78 adds a glowing usage indicator, not closed art.

The unused SC clip has one source-asset pivot discrepancy: its glass sprite
109 has offset `(-35,-68)`, while the pixel-identical glass in the working
closed EFB clip has offset `(0,0)`. Both are 69 by 136 atlas pixels, with
RGBA SHA256 `a73846cca95f256277962c8b8a834470c6fe02f4d2aec26ef02bc7459cce4a43`.
All 693 part records across the 21 closed idle frames have the same authored
transforms as EFB. The mismatched reference point shifts the SC glass above
the doorway. `bpb/closed_portal_art.gd` compensates that pivot in only the
unused SC idle's glass parts, when `BpbLibrary` loads the document. The
original descriptors and atlas pixels are untouched. Every other lobby clip,
including open/create/used SC artwork, retains its original geometry. Fresh
multiplayer client documents receive the same repair. No tint, replacement
texture, or usage animation is used.

`MissionPortal` resolves open zone clip names to these closed variants and
uses `ClientAnim.for_pose` for every closed doorway. This changes their
presentation; playable entrances retain their activation and destination.
`PortalVisuals` normalizes their complete artwork bounds, including glow, to
the existing EFB artwork and keeps the 55 by 80 logical-unit interaction body.

All nine midboss encounters use existing native ledges:

| Encounter | Slot | Closed clip |
| --- | ---: | --- |
| Elite Frozen Blight Mid | 154539 | `base.nueiceportal` |
| Elite Fire Forest Mid | 154538 | `base.nueforestportal` |
| Elite Vanquished Mid | 154473 | `base.nuecityportal` |
| Elite Underground Base Mid | 154441 | `base.nuedumbportal` |
| Elite Strands Mid | 154428 | `base.nuejungleportal` |
| Elite Graveyard Mid | 154434 | `base.nuehulkportal` |
| Elite Temple of the Lost Mid | 154427 | `base.nuelabportal` |
| Patriarch | 154472 | `lobby.nuscportal` idle |
| Bonesaw | 154435 | `lobby.nuscportal` idle |

`WorldMissions.slot` supplies both entrance placement and the arrival point
when returning from an encounter, so moved entrances remain the return point.
Elite Vanquished's boss entrance uses the regular right-side captured slot
154431, body `(1812.5,1472,55,80)`, feet `(1840,1552)`. Slot 154360 is an
additional left-side entrance in the capture and is not used for the boss.
Elite Vanquished Mid stays on the left at 154473.

`PlayerStats.armor` clamps assignments to zero. `get_effective_armor` also
clamps the total after equipment penalties; the status display and damage
calculation already use that getter. Negative equipment penalties remain
penalties in item descriptions and cannot make the player's final armor
negative.

Headless validation: `res://tools/portal_layout_verify.tscn` checks source art
and BPB identity, every portal's native pose and EFB size, unique slots,
left-side placement on real ledges, overlap, all nine real portal trips and
return points, and raw/effective/displayed armor and damage at the zero floor.
Tests use `--no-persistence`. Screen control and further test windows require
the user's permission.

Validation notes: all 461 focused assertions pass, including the nine midboss
round trips, Elite Vanquished's corrected entrance/return and every shared
SC portal's unused clip/idle state/frame composition. The dedicated
`sc_closed_art_verify.tscn` compares all SC frame geometry with native closed
EFB, checks source pixels and untouched unrelated artwork, and tests a fresh
network copy. `research/tools/sc_closed_art_audit.py` independently decodes the
source BPBs and compares all 21 runtime frames, with a preview in
`research/artifacts/sc_closed_art_audit.png`. Raster comparisons allow only
float32/float64 interpolation differences (worst mean RGB channel error
0.000243/255, at most three edge pixels over 1/255 in a 240 by 240 frame).
The broader damage suite passes all armor cases but has two
outdated encounter-average DPS expectations against the current one-second
rolling counter (86/88 overall). Repeated midboss visits also expose an
unresolved shutdown diagnostic: 55 retained objects / 10 resources after the
ten tested encounter trips, involving
mission adapters and their scripts. No encounter or DPS logic was changed as
part of portal presentation/layout or the armor floor.
