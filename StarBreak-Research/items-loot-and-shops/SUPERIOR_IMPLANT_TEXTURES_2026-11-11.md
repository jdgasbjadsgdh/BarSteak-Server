# Superior implant textures

User-requested custom art, generated with the built-in ImageGen tool using
the original `base.m.bpb` implant compositions and bundled atlas pixels as
references. These are new superior-tier textures, not recovered retail art.

## Files for the next editor

- Individual transparent PNGs: `game/assets/implants/superior/superior_*.png`.
- Runtime atlas: `game/assets/texture/superior_implants.m0.0.png` (512 × 256).
- Matching descriptor: `game/assets/texture/superior_implants.m.bpb`.
- Preview: `research/artifacts/superior_implants/preview.png`.
- Full ImageGen prompts: `research/artifacts/superior_implants/generation_prompts.json`.
- Sprite rectangles, vial counts and logical sizes:
  `research/artifacts/superior_implants/atlas_manifest.json`.
- Large generated originals: `output/superior_implants/generated/`.
- Original BPB reference renders: `output/superior_implants/references/`.

## Design and scale

Atlas pixels are twice the game's logical pixels. Regular Exites' original
BPB bounds measure 49 × 63.36 atlas pixels. Regular Ultrites measures
33 × 63.36 atlas pixels.

| Superior types | Vials | Atlas pixels | Logical pixels |
| --- | --- | --- | --- |
| Armites, Bellites, Calites, Delites, Emites, Firites, Salites, Velites | 2 | 56 × 73 | 28 × 36.5 |
| Exites | 3, purple | 82 × 73 | 41 × 36.5 |
| Ultrites | 1, rainbow | 41 × 79 | 20.5 × 39.5 |

The paired sprites are about 15% larger than original Exites; rounding to
whole atlas pixels gives +14.3% width and +15.2% height. Three-vial Exites
uses the same height and extends the casing horizontally for its third vial.
The user specifically changed Ultrites to one rainbow vial, 25% larger than
regular Ultrites; whole-pixel rounding gives +24.2% width and +24.7% height.
Other vial contents follow each existing implant, including Firites' cyan
crescents and Velites' cobalt squiggles.

## Integration

`BpbContent` registers `icon/superior_<name>` and `ground/superior_<name>` for
all ten types. Their set is `superior_implants`; their animation names are
`loot-superior-<name>`, state 0. `BpbLibrary.BUNDLED_SETS` includes the new
set, so the existing export plugin packs both the atlas and descriptor.
The new atlas also participates in the existing texture-swap catalogue.

This change supplies art and art references only. No superior item statistics,
drop tables, catalogue entries, or original-client protocol items are defined.
Original inferior/regular implant textures and item definitions remain intact.

## Mechanical export and verification

The original ImageGen alpha is retained in the saved large source files.
The mechanical export thresholds the near-transparent fringe, crops to
the object and resizes with nearest-neighbor sampling to atlas resolution.
The standalone PNGs and packed atlas contain the same pixels.

Rebuild from the saved generated originals:

```sh
/Applications/Godot.app/Contents/MacOS/Godot --headless --path output/superior_implants --script "$PWD/research/tools/prepare_superior_implants.gd" -- "$PWD"
python3 research/tools/pack_superior_implants.py
```

Verified with Godot 4.7.1: **65/65 integration checks passed**, covering
the real BPB parser, all icon and ground references, actual atlas loading,
sprite application, exact logical sizes, transparent standalone PNGs,
export inclusion and the original Exites reference. An independent Python
BPB decode also confirms all ten clip bounds. This verifies the Godot art
pipeline; it does not claim original-client item implementation.
