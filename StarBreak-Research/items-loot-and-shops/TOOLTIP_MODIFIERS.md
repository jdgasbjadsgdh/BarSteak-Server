# How a modified item's tooltip reads

USER-SUPPLIED RULE, established from three SELECTED captures. It is one rule
with two halves, and getting either half alone produces a wrong tooltip.

> When a modifier changes something the item **already has**, that attribute's
> own row turns green and shows the new number in place. Every **other**
> modifier is appended at the bottom, ordered **movement first, armor second,
> damage-changing after, alphabetical otherwise**.

## The three captures

| capture | folds in | appends |
|---|---|---|
| Prototype Soidal Repeater | `Range: 500`, `Shots: 2` | `Armor Piercing`, `Penetrating` |
| Prototype Swarmer | `Acceleration: 80`, `Missiles: 9` | `Trisected` |
| Prototype Aeonic Empyreals | *(nothing)* | `Movement Speed: +10`, `Armor: +4`, `Base Crit Chance: +3%`, `Base Crit Damage: +0.5x` |

The Empyreals are the decisive one. Its four modifiers touch Movement Speed,
Armor and the crit pair, and **all four append** -- because at stock the boots
have Air Jumps and nothing else. The same Armor modifier on an item that already
has Armor would fold in instead. **The deciding fact is the item's stock value,
not the property's name.**

## What that means in code

`ItemData.modifier_base_values` records what each touched property held BEFORE
its modifier was applied, because by tooltip time the stock value is gone.

- `_has_at_stock(property)` -- did the item carry this before any modifier?
- `_modifier_has_inline_tooltip_property(spec)` -- fold in, or append?
- `_modifier_sort_rank(spec)` -- 0 movement, 1 armor, 2 damage-changing, 3 rest;
  ties break alphabetically, **within** a group as well as across.
  Ammo sorts with armor: the Prototype Proxies tooltip (MEASURED 2026-09-26,
  `references/proxy_tooltip_20260926.png`) reads "Max Ammo: +2" above Armor
  Piercing, Incendiary, Trisected.

Group membership is decided by the PROPERTIES a modifier touches, so a modifier
that moves `movement_speed` sorts as movement whatever it happens to be called.

## Formatting, from the captures

- Value lines carry a colon: `Movement Speed: +10`, `Base Crit Chance: +3%`.
- **Penetrating comes before Explosive Ammo**, which alphabetical gets backwards.
  USER-STATED for the Soidal family. `ItemData.MODIFIER_ORDER_OVERRIDE` states
  the order for the three damage-changing lines that have been observed --
  Armor Piercing, Penetrating, Explosive Ammo -- and anything absent from it
  sorts alphabetically after them, so Precise stays last. This is the only place
  the alphabet is overruled.
- Flag lines carry neither colon nor value: `Penetrating`, `Trisected`.
- Crit Damage carries an `x`: `Base Crit Damage: +0.5x`.
- The crit labels are `Base Crit Chance` / `Base Crit Damage`, not `Crit ...`.
- Movement's label is `Movement Speed`, and air jumps is `Air Jumps` -- both were
  singular/short before and neither matched the game.

## Three bugs this turned up

1. **A stat row and its modifier line both printed.** USER-REPORTED: a Modified
   Aeonic Empyreals showed `Movement Speed: 10` and `Movement Speed: +10`. Both
   halves were individually right -- the modifier appends because the item has no
   Movement Speed at stock, and the stat row printed because the value is
   non-zero *now*. A stat row belongs to the item only if the item had it at
   stock; anything a modifier conjured from nothing is the modifier's line alone.

2. **`%g` is not a GDScript format specifier.** `"%s +%g%%"` came out as the
   literal string. Every percent and every fractional modifier line had been
   rendering as `%s +%g%%` on screen. Nothing caught it because the two flag-only
   reference tooltips never exercised that path -- flags take an early return.
   `_trim_number()` does what `%g` would have.

3. **Appended order was insertion order** -- i.e. whatever order the `/give`
   arguments happened to be typed in, so the same item could produce two
   different tooltips.

## Stat row order

A fourth capture, a **Custom Frenzied Berserker**, fixes the order of the stat
block itself:

```text
Damage: +100%
Armor: -10
Base Crit Chance: +3%
Base Crit Damage: +1x
```

**Damage first, then Armor**, crit pair last. An earlier pass had Armor first,
from a wiki reading of that same item that turned out to be the wrong way round.
Movement's position relative to these is still unestablished -- nothing observed
carries both Damage and Movement in its stat block.

## Still wrong, and known

The **Aeonic Empyreals' own stat values** in `item_database.gd` do not match the
capture. USER-FLAGGED. `tools/tooltip_modifier_verify.gd` deliberately asserts
the ORDER and the fold-vs-append decision rather than those numbers, so the
suite does not bake in a value that is known to be wrong.

## Verifying

```text
godot --headless --path . res://tools/tooltip_modifier_verify.tscn
# 19/19 -- fold-in, append order, alphabetical ties, no duplicate rows
```
