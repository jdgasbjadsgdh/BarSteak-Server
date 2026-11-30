# Adding animations and art

> **New here? Read [`BPB_AND_TEXTURES.md`](BPB_AND_TEXTURES.md) first.** This
> file is the how-to for the registry; that one is how the files themselves
> work, and it carries the rule this project has had to be told three times:
> the `.bpb` dictates WHERE the textures go, the textures are in the PNGs.

Everything drawable is looked up through one table, so new content is wired in by
editing that table rather than by touching gameplay code.

## Where art comes from

Art **ships with the project** in `assets/texture` and is read from there, so a
fresh checkout draws on any platform with no switches. **An exported build reads
only that bundled art, from its own pack.** It never reads an installed StarBreak
or anything else on the player's machine. Builds used to fall back to the Steam
install folders, and a Windows export that lacked the descriptors drew the
player's own StarBreak instead.

In an **editor run** `BpbLibrary` searches, in order:

1. `--sb-texture-dir=<path>` on the command line
2. `BpbLibrary.texture_dir` (empty by default)
3. `res://assets/texture`, the bundled art

An exported build skips 1 and 2. What it carries is `BpbLibrary.BUNDLED_SETS`,
each set's `.m.bpb` descriptor and mip-0 pages, packed by the
`addons/bundled_textures` export plugin whatever the preset's filters say.
**Art from a set outside that list draws in the editor and is missing from every
export**, so add the set to `BUNDLED_SETS` when you start drawing from it. An
editor run warns once for any set that is not on the list.

Pages are read raw through `res://` (`FileAccess` bytes into
`Image.load_png_from_buffer`), not as imported resources. Every `.import` in
the atlas folder is `keep` or `skip`, so the editor never imports them.

If none exist the project still runs: `ShellAnimator` falls back to the original
flat green box, and every lookup logs one warning instead of failing.

## The registry

`scripts/bpb/bpb_content_registry.gd` (autoload `BpbContent`) maps a logical key
to a clip:

```gdscript
_add("wildfire/run",            # key gameplay asks for
     "soldier",                 # clip name inside the .bpb set
     "", -1,                    # weapon name + stance/aim selector
     Status.CONFIRMED,
     {"index": 4,               # state index — preferred, it is unambiguous
      "variant": "shotgun",     # character map
      "loop": true,
      "note": "6f 396ms"})
```

Every entry records provenance in `status`:

| Status | Meaning |
| --- | --- |
| `CONFIRMED` | decoded and visually verified against the atlas |
| `INFERRED` | the clip renders, but its gameplay role is a best-effort reading |
| `TODO` | deliberately unfilled; resolves to a placeholder |

`BpbContent.todo_keys()` lists what is still unfilled.

## Adding a new animation

1. Find the clip. Set names are the `<set>` part of the filenames in
   `data/texture` (`base`, `forest`, `cave`, `ui`, …); `base` holds all shared
   items, projectiles and effects.

   ```gdscript
   var doc := BpbLibrary.get_document("base")
   print(doc.animation_names())
   ```

2. Add a registry entry. Prefer `index` over `state_name`/`state_flags` — several
   states share a flags value, so name+flags can be ambiguous.

3. Use it:

   ```gdscript
   BpbContent.apply(my_sprite, "fx/blast")
   ```

**Check the clip is grounded.** A gameplay clip puts its lowest artwork pixel on
the feet origin. Some clips do not — `soldier` state 0 sits 43 atlas px high
because it is the Home hub's hovering dispenser preview, and using it in-world
makes the player float 22 logical px above the floor. `tools/bpb_verify.gd`
asserts this invariant; add a probe there for any new locomotion clip.

## Already wired

Verified against gameplay footage:

- `wildfire/run` — the 6-frame / 396 ms cycle, matching frame-for-frame
- `wildfire/idle` — the 8-frame standing bob
- `wildfire/crouch` — shortest silhouette, carries an authored box
Same data, role still inferred:

- `wildfire/jump` / `wildfire/air` / `wildfire/fall` — there are exactly three
  distinct airborne poses (verified from the file), and footage shows three
  phases, but which pose belongs to which phase is a visual read that no
  quantitative check could confirm. See `docs/BPB_FORMAT.md` for the six methods
  tried and why each failed. If the poses look swapped in motion, swap the
  `index` values on these three entries — that is the one knob.
- `wildfire/run_start`, `wildfire/hit`, `wildfire/death`, `wildfire/preview`

`ShellAnimator` picks between the three airborne poses from vertical velocity,
using `apex_velocity_band` (default ±35 px/s) as the hang window.
- `wildfire/fire/*` — seven stance/aim firing poses
- `fx/blast` plus tier/Forceful/Fireform/Scattered/Empowered variants
- `fx/frag`, `fx/frag/explode`, `fx/shotgun/shot`, `fx/bullet`
- `fx/aura/wildfire`, `fx/pickup`, `fx/mkup`, `fx/teleport`

Placeholders awaiting art: `wildfire/blast_recoil`, `wildfire/land`,
`wildfire/drop`, `fx/frag/bounce`, `fx/muzzle_flash`, `room/tile`,
`enemy/placeholder`.

## Swapping weapons and cosmetics

Weapons and hats are Spriter **character maps** — sprite substitutions applied to
the same animation, so no re-animation is needed. Weapons use the primary map:

```gdscript
BpbContent.set_wildfire_loadout("arblast")   # or repeater, stonebow, nbow, ...
```

Cosmetics layer afterward so they do not replace the equipped weapon:

```gdscript
shell_sprite.additional_variant_names = PackedStringArray(["xmas"])
```

Later maps override earlier maps for the same original source sprite. That order
is required for Santa: every Wildfire weapon/empty map hides the seven accessory
slots, and `xmas` replaces those exact slots with pose-specific hats. The chat
command `/give santa` stores `xmas` in `PlayerStats.shell_cosmetic`, and
`ShellAnimator` performs this composition automatically.

`BpbContent.WILDFIRE_VARIANTS` lists all 31 available on the Wildfire. `"empty"`
hides all equipment; `"berserker"` reskins the whole body. The `xmas` map also
exists on the Duskwing (`assassin`), Ironclad (`heavy`), and Fabricator
(`fabricator`) clips in `base.m.bpb`.

Only six action families are named (`repeater`, `krepeater`, `srepeater`,
`stonebow`, `arblast`, `bthrower`). Other weapons reuse one and swap art. The
starter Shotgun specifically uses `arblast`; this pairing reproduces its recoil
and baked discharge effect frame-for-frame while the `shotgun` map supplies the
held gun.

## Attaching things to the character

Clips carry authored **Emit Points** (projectile origins, with an angle) and
**Draw Points**. Weapon clips emit from point id 0; points 2-5 are body/draw
anchors.

```gdscript
var muzzle := shell_animator.muzzle_global_position(Vector2(12, -20))
var angle  := shell_animator.sprite.point_angle(0)
```

`muzzle_global_position` falls back to the offset you pass when a clip carries no
emit point, so it is always safe to call.

## Hitboxes

Two different things are called "hitbox" here:

- **The physics body box** on `player.gd` — 16×36 standing, 16×24 crouching,
  measured from reference footage. It stays authoritative for movement and
  collision. Turn on `debug_draw_hitbox` to see it.
- **The animation hitbox** driven by `BpbHitboxDriver`, which follows the artwork
  frame by frame. This is what attacks should query.

The driver has three sources: `BOUNDS` (exact silhouette), `AUTHORED` (the
`.bpb`'s own Box records — real authored data, but the rectangle convention is
unverified; see `docs/BPB_FORMAT.md` §8), and `INSET`, the default, which trims
the silhouette toward the torso because the developers state the authored vul box
excludes head, hair and cape.

## Environment art

`room.gd`'s 20 light-blue `TEXTURE_BOXES` are the intended slots for tiles. Note
the developers deliberately **decoupled collision from environment art** — ledges
are authored separately from the decorative trunks — so drive room collision from
the measured rectangles in `docs/MEASUREMENTS.md`, not from tile bounds.
