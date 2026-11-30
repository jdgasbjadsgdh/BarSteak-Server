# Mirrored Warp, Mimic, and Abiding Warp capture

Two read-only SBPE 1.7 plugins record the live Duskwing Warp variants:

| Plugin | Item types | Output folder |
|---|---:|---|
| `mirror_mimic_warp_capture.py` | Mirrored Warp 112, Mimic 222 | `mirror_mimic_warp_captures/` |
| `abiding_warp_capture.py` | Abiding Warp 98 | `abiding_warp_captures/` |

The source is `research/tools/sbpe/warp_capture/core.py`; run
`python3 research/tools/sbpe/warp_capture/build.py` to regenerate the two
standalone plugin files. Install both generated files in SBPE's `plugins/`
directory. They have no runtime dependency on the source or on each other.

## Capture checklist

Equip **one item at a time**. In a quiet area with room to warp, leave at least
one second between casts:

1. Mirrored Warp: side warp right three times and left three times; repeat once
   toward a wall, and once through a damageable target from each side.
2. Mimic: repeat the same sequence against the same target. Its extra damage
   can then be separated from direction, crit, and target armour.
3. Abiding Warp: side warp right and left three times, with one pass through a
   damageable target in each direction. Let the stars disappear before the next
   cast so their lifetime and spawn interval can be measured.
4. For each item, perform a down-diagonal warp in the air and one toward a
   damageable target. This checks whether the variant also changes the dive.
5. If available, perform two stock Warp casts under the same conditions. This
   gives a direct baseline for speed, duration, boxes, and damage.

The plugin records the equipped item description and rolled boosts, its two
authored object descriptions, the `DashAction` or `DashDownAction` fields,
and the player before and during each cast. It identifies the mirror by
`DashAction.mirror` (the client's own object ID), tracks that object's path in
the opposite direction, and records all nearby new client objects, including
secondary `Explosion` objects created during the dash. The player's and each
object's `movetrail` visual ID and draw modifier image maps are also retained.
Abiding Warp additionally exports each observed animation's frame elements and
PNG texture crops, including the loot icon and star trail visuals. Set
`texture_dir` to the game's extracted `data/texture` folder if it cannot find
the pages next to the configured client executable. Its output is a
`.textures.json` manifest plus a `.textures/` directory alongside the raw
capture. Texture export is disabled for the Mirrored Warp/Mimic plugin by
default. Each frame includes
active hitboxes and rig-authored hitboxes; damage events and target HP changes
are timestamped. The recorder does not alter game state.

After the last cast, wait 20 seconds or leave the world. The plugin writes a
`.jsonl.gz` raw stream, `.summary.txt`, and `.digest.json` per recording.
Please provide the **raw `.jsonl.gz` and `.summary.txt`** for each item; the
raw frames are needed to reconstruct exact trail cadence and hitbox timing.
The small bottom-right `MIRROR/MIMIC` and `ABIDING` indicators report ready,
recording, saved, or an error (`remote.log`).

The summary gives cast distance/duration, the mirror ID and whether its
measured displacement opposed the caster's, each spawned object's visual ID,
movement, lifetime observed, active box sizes, target HP changes, and the
relative times of stars spawned by Abiding Warp. The raw stream retains exact
mPixel positions (512 per Godot logical pixel), input, pose, animation, damage
generator, and full hitbox geometry every frame.

## Validation

The fake-client test uses SBPE's actual cdefs and Manager. It covers both
mirror variants, both horizontal input directions, the down-warp action,
opposite mirror motion, repeated Abiding explosions, active hitboxes, item
descriptions, target HP changes, and written summaries:

```sh
<venv-with-cffi-and-Pillow>/bin/python research/tools/sbpe/harness/warp_capture_test.py
```

The fake client checks field access and output structure; only a live capture
can establish the game's actual damage, timing, visual ID, and box values.

## Supplied Mirrored Warp reference

The 2026-09-27 capture in `references/mirror_mimic_warp_capture_20260927/`
records type 112 Mirrored Warp with base damage 40–50, speed 240 and a 400 ms
life. Its `mwarp` damage object copies the attack's damage generator, starts
about 15 logical pixels behind the caster and travels in the opposite
horizontal direction. Per the user's wall behavior correction, the mirrored
copy disappears when it reaches a solid wall while the player continues
warping; its visual and damage both end there. The sweep leaves a half-pixel
gap at the top and bottom so a floor touched at a room spawn does not count
as a wall, and the mirror's first sprite frame is ready on the cast frame.
The supplied ZIP
contains no Mimic item record; the
user supplied its 55–70 damage range and confirmed that its behavior matches
Mirrored Warp. The larger gzip in that ZIP is truncated but contains readable
complete rows, including the mirror spawns. The shipped BPB art matches the
user's icons: `loot-mwarp` is Mirrored Warp's purple double arrow and
`loot-mwarp2` is Mimic's green streak. Both are wired directly to those clips
in Godot's content registry. Their mirror sprites use the same Duskwing
character map as the equipped main weapon, including the empty loadout.

## Supplied Abiding Warp reference

The 2026-09-27 capture in `references/abiding_warp_capture_20260927/`
contains the raw stream, summary, digest, texture manifest, and 60 PNG crops.
The manifest identifies `assassin`, `bwarpx`, and `loot-bwarp`; texture export
reports `TextureManager ready`. Godot uses the shipped `loot-bwarp` icon and
the confirmed `bwarpx` state 0 clip for each star. Its nine frames play over
594 ms; the star persists until its separate lifetime expires.

The item record gives the main warp 30–40 base damage, 240 speed, and 400 ms
lifetime. Its secondary `Explosion` has its own 20–30 base damage, 50 ms
creation interval, 30 × 30 client-unit hitbox (15 × 15 Godot logical pixels),
1000 ms lifetime, speed 14, and `pc.duskwing.bwarpsub` creation sound. Stars
spawn at the player's standing body center during side and down warps, then
drift in varying directions at about 27 logical pixels per second. The
captured equipped item had +80 speed and +150 ms lifetime; its long side
warps emitted nine stars in most recorded casts. The implementation keeps
each star's damage independent of the main warp's damage and allows each star
to hit a target once.
