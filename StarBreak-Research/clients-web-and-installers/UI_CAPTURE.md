# UI capture reference

See [Settings and character UI capture](SETTINGS_MENU_CAPTURE.md) for the ten
SBPE PNG/JSON pairs, capture coverage, the missing UI hierarchy, and verification
commands. Code comments in `ui_skin.gd`, `inventory_ui.gd`, `character_ui.gd`,
`stat_bars.gd`, and `settings_ui.gd` record the per-element measurements read
from those captures.

## Item comparisons (2026-10-06)

The user's original-game screenshots show EQUIPPED next to SELECTED both in
Tab inventory and on ground loot. Existing `ui.ttbg*` captures already contain
the complete panel chrome, including `ui.ttbgtopselect`'s cyan bar. The source
provides the comparison rules and coordinates, so another plugin is unnecessary:

- `EquipSlotSprite::getComparisonToolTip`: bag/stash items the character may
  equip compare against the worn item in their own slot. Equipment selections
  do not create a duplicate comparison.
- `InventoryOverlay::updateItemWindow`: SELECTED directly left of INVENTORY,
  EQUIPPED directly left of SELECTED, with the same header y.
- `ToolTip::ToolTip`: element width 228 client pixels, although the header
  sprite is 223. This replaces the inferred 236-pixel pair spacing.
- `HUD::placeInteractElements`: ground SELECTED nearest the loot, comparison
  farther from it. Facing right puts the pair on the left when it fits; facing
  left puts it on the right. The top clamps to zero and the selected panel's
  bottom aligns with the object's base.

`item_comparison_verify.tscn` checks actual cyan/plain header texture patterns
over a neutral background and saves inventory and ground preview images with
`--out=<directory>`. Run with `--no-persistence`.
