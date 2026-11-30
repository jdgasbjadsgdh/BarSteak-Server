# Inventory UI reconstruction notes

## Reference scale

The supplied recording is 2560 × 1440. The room geometry and HUD align with a
1280 × 720 logical canvas after a 0.5 scale, matching the scale used by the
existing movement reconstruction. All coordinates below are logical pixels.

## Persistent equipment strip

Approximate slot centers:

```text
Main      ( 993, 32)
Second    (1040, 32)
Special   (1087, 32)
Mobility  (1134, 32)
Body      (1181, 32)
Home      (1233, 32)
```

Labels begin near y = 9. Equipment centers sit at y = 32 and key labels at
y = 43. This revision starts with Shotgun in Main and Blast in Special; Second,
Mobility, and Body remain empty. Home is a permanent navigation action and uses
the supplied crystal texture.

## Inventory panel

```text
Panel rectangle:  (1122, 57, 144, 132)
Grid columns:      x = 1147, 1190, 1235
Grid rows:         y = 84, 121, 158
```

The first eight row-major cells are item slots. The ninth cell contains the
search icon. The source selector texture is 60 × 60 in the 2× sheet and is
rendered as 30 × 30 logical pixels. An empty selected slot uses the selector
with a five-pixel dark center dot, matching the recording.

## Left panels

```text
Name panel:        (13, 96, 106, 47)
Status panel:      (13, 146, 106, 149)
Status title:      (19, 148)
First stat row:    y = 165
Row spacing:       10
Label column:      x = 21
Value column:      x = 80
```

The measured list contains 12 rows and ends with Knockback Resist. Level is set
to 1 by request; every other displayed value follows the recording.

## Exit prompt

The prompt is placed at `(1229, 198, 67, 31)`. Its outer edge intentionally
extends beyond the right edge of the logical viewport, reproducing the clipped
panel edge from the recording. `[Tab]` is cyan and `Exit` is white.

## Art assembly

The supplied 1024 × 1024 UI page is a 2× source. Relevant components were
cropped, downsampled once with high-quality filtering, and saved at final logical
sizes. Panels combine a measured chamfered polygon, the source checker fill, and
source top/bottom caps. This preserves the original authored details while
allowing the panels to be resized to their measured dimensions.

## Font rendering

Tenby Five is used at logical sizes 7, 8, 9, 11, and 12 -- body text, values,
key hints, and the STATUS panel's per-row field labels. Hemi Head Bold is used
at 16 and 32 for the resource readouts, and at 8, 9, and 12 for section headers
("NAME", "STATUS", "INVENTORY", "SELECTED") and the equipment slot names,
matching `stat_bars.gd`'s LABEL_FONT/VALUE_FONT split on the Character screen.
That split does NOT reach the STATUS rows: a user-supplied side-by-side of the
real panel shows its labels in the same condensed Tenby as the values beside
them, and the label/value columns (x=21 and x=80) were measured with that font
in place -- the widest label, "Movement Speed:", is 57.5 px at tenby8 and ends
1.5 px short of the value column. ASCII glyphs are baked to transparent
PNGs with proportional advance metadata. `BitmapTextRenderer` draws only while
the Control's `_draw()` callback is active, allowing live changes to all player
values.

## Inventory data

`PlayerStats` contains:

- five nullable equipment entries;
- eight nullable inventory entries;
- signals for stats, inventory, and open-state changes;
- slot-correct equip, unequip, in-place swap, pickup, and drop operations;
- effective-stat methods that add equipped `ItemData` modifiers.

The SELECTED panel begins at `(1010, 57)` and grows to fit the item's non-zero
tooltip rows. While the inventory is open, A equips/unequips and D drops. A
dropped item uses its `loot-<item>` BPB clip and shows an in-world `[A] Equip`
panel when the player overlaps it. Empty slots remain inert.
