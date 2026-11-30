# Proxies — live-client capture and what the game is built from

The Wildfire's **Proxies** (Second slot) are a grenade that sticks where it
lands and goes off when an enemy touches it. The game's Proxies
(`game/scripts/proxy.gd`, `proxy_burst.gd`, `proxy_fire.gd`,
`proxy_pickup.gd`) is built from one live-client capture and the user's
statements. Labels: MEASURED (in the capture), DERIVED (worked out from
measured numbers), USER-STATED, UNRESOLVED (no data yet — each says which
capture would settle it).

## The capture (2026-09-26)

`references/proxy_capture_20260926/proxy_captures/proxy_20260926_171449.*`:
22 throws of **one roll** — the user's *Prototype Proxies*
([tooltip](references/proxy_tooltip_20260926.png): Damage 200–275,
Max Ammo +2, Armor Piercing, Incendiary, Trisected) — in the lobby, at the
training dummy. Every proxy was thrown at the dummy and went off in the air
next to it; **none ever landed**. The lobby also keeps ammo full, so no ammo
change was recorded. Recompute everything below with

```sh
python3 research/tools/proxy_analysis/proxy_report.py \
    research/docs/references/proxy_capture_20260926/proxy_captures/proxy_20260926_171449.jsonl.gz
```

Units: 512 mPx per game px; a native velocity unit is 1/131.072 px/s; rig
points are client px (twice game px).

### The item — MEASURED

| | |
| --- | --- |
| record | `Proxies`, type 110, Second slot (512), Wildfire only (usable by [1]) |
| flight object | `proxies`, **24 x 12** client px (12 x 6), behavior 1 (sticky), speed 156, descriptor lifetime 60 000 |
| explosion object | `ifragx`, **50 x 50** client px (25 x 25), **300 ms**, **200–275**, sound `pc.wildfire.ifragx` |
| roll | stat 43 Armor Piercing 100 (all armor), stat 35 Incendiary, stat 48 Trisected; max ammo 5 with Max Ammo +2, so **3** of its own (DERIVED) |
| art | `proxies` (4 frames, 990 ms), `ifragx` (8, 528 ms), `incenifragx` (state 1: 3 frames 198 ms, then state 0: 12 frames 792 ms), `loot-proxies` — all already in the bundled `base` set, sprite for sprite |

### The throw — MEASURED

The throw is the Wildfire rig's own grenade throw (`soldier`, ganim 32). Each
animation is 264 ms long and emits at **132 ms** from an authored point at an
authored angle. The client throws at the flight object's speed, **156**, along
that angle, cutting each component to a whole unit and shifting by 8 bits. So
75 degrees becomes (40, −150) x 256 native, which is exactly what was
captured:

| throw | anim | emit point (px from the feet) | angle | velocity (px/s) | captured |
| --- | --- | --- | --- | --- | --- |
| ground, Up | 13 | (23, −9.5) | 75° up | (78.125, −292.969) | 4 |
| ground, no arrow | 12 | (23, −9.5) | 45° up | (214.844, −214.844) | 4 |
| ground, Down standing | 14 | (18, −18) | flat | (304.688, 0) | — |
| ground, Down moving | 15 | (17.5, **+4**) | 33° down | (253.906, 164.063) | — |
| air, Up | 17 | (16.5, −35) | 75° up | (78.125, −292.969) | 5 |
| air, no arrow | 16 | (17.5, −31) | 45° up | (214.844, −214.844) | 3 |
| air, Down | 18 | (17, −21) | **45° down** | (214.844, 214.844) | 6 |

The two ground Down throws were not thrown in the capture. Their numbers are
the rig's own point and angle, run through the same rule. The thrower's
velocity is not added. The fastest repeat was **354 ms** from one proxy to the
next; the item's own cooldown is 0.

**The Frag does not match these yet.** The Frag uses the video-fitted 305 px/s
at 75 / 45 / 0 / −28 degrees, one set of release points for ground and air, and
a Second cooldown of 1250 ms. That cooldown was only ever an upper bound. The
video's numbers agree with the rig for up and neutral (within 2 %), and for the
flat throw (304.5 against 304.69). The Frag's single "down while moving or in
the air" throw is two different throws in the rig: 33 degrees on the ground,
where the video's 255 px/s horizontal speed matches the rig's 253.9, and
45 degrees in the air. Aligning the Frag is a separate change.

### Flight and the trigger — MEASURED

- Gravity 86 native per ms: **656.128 px/s²**. Every one of 634 velocity steps
  below the cap is a whole number of milliseconds of 86. No fall is faster than
  **40 960 native = 312.5 px/s**. The horizontal speed is constant.
- It rises up through one-way ledges from below (a throw from under the shop
  ledge).
- **It goes off on contact.** A proxy detonates in the update whose move would
  put its box on an enemy, and it does so **where it was before that move**.
  All 22 fire groups spawned at the proxy's last position, 0 to 4.2 px short of
  the dummy — always less than that update's move. The descriptor's radius is
  0, so there is no reach beyond the box.
- The live lifetime starts at **10 000 ms** (the descriptor says 60 000).
- Every proxy is interactable from the moment it is thrown (interact 1,
  description type 8), which is the [A] pickup.

### Incendiary — MEASURED (66 fires)

- Incendiary turns the explosion **into fire**: none of the 22 detonations made
  an explosion object. Trisected makes **three** fires, all at once.
- Each fire leaves at **14 000 native (106.81 px/s)** along 120-degree spokes
  from a random start angle, **plus the proxy's horizontal speed** (not its
  vertical speed).
- A fire is born as a **25 x 25** box standing on the proxy's top (centre
  15.5 px above the proxy's), and lives **2000 ms**.
- It falls like the proxy (656.128 px/s², capped at 312.5 px/s) and keeps its
  horizontal speed in the air. On a floor it slows by **20 native per ms
  (152.59 px/s²)**, over 3342 samples, and it slides off ledges it has not
  stopped on. It rises up through one-way ledges.
- Damage: the proxy's generator scaled to **50 %** (min100 34 000 → 17 000,
  diff100 12 751 → 6 375). Its 44 single hits on the dummy did 170–234. A fire
  hits the same target again every **500 ms** (redamage 500; 500–512 ms seen),
  so at most four times in its life.

## In the game

| part | where | what it follows |
| --- | --- | --- |
| tooltip | "Max Ammo: +2, Armor Piercing, Incendiary, Trisected" -- ammo now sorts with armor, ahead of the damage group | MEASURED (the tooltip screenshot) |
| item | `ItemDatabase` "proxies": 200–275, `sticky`, 25 x 25 / 300 ms explosion, 132 ms emit, 264 ms cooldown (DERIVED: the action length, under the 354 ms repeat) | MEASURED item record; modifiers USER-STATED (Max Ammo 1–2, Armor Piercing 100 %, Incendiary, Barbed, Trisected) |
| throw | `Player._release_proxy` with `Proxy.THROWS` / `Proxy.throw_key()`; the grounded flag is the one the throw started with | the rig table above |
| flight | `Proxy`: 12 x 6 box, 656.128 / 312.5 | MEASURED |
| sticking | lands on any floor or one-way platform from above and stops dead; carried by a moving floor; a floor that goes away drops it | USER-STATED ("stick to floors or platforms (horizontal ones)"); no landing in the capture |
| walls | stop dead sideways and fall straight down to the floor | USER-STATED 2026-09-27 "proxies shouldnt bounce off a wal. they should just fall straight to the floor", replacing the earlier "should bounce off walls" (the Frag's half-speed rebound) |
| ceilings | stop rising | DERIVED |
| trigger | enemy hurt boxes (layer 5) and solid enemy bodies (6), never the player, at the current and the next position; goes off at the current one; meeting a solid enemy body (an armed generator) sets it off like the Frag | MEASURED (in flight); the same test while stuck |
| lifetime | 10 s, then it goes off | start MEASURED; the end is UNRESOLVED |
| explosion | `ProxyBurst`: 25 x 25, 300 ms, each target once, `ifragx` art, `ifragx` sound | MEASURED object |
| Trisected | three explosions 100 ms apart, 120° apart at 18.75 px, from a random start | USER-STATED "triples the explosion effect"; layout DERIVED from the DECOMPILED MultiExplosion (`CapturedBlast`) |
| Barbed | explosion damage x2; fire x2 with it | USER-STATED "doubles the explosion damage"; the fire follows the MEASURED 50 % ratio (DERIVED) |
| Incendiary | `ProxyFire`, one fire (three with Trisected); a fire touching a solid enemy body -- within 1 px of an armed generator, on top, against a side or under it -- burns it every 500 ms like anything else it touches (an armed generator is solid, so a fire never overlaps its hurt box) | MEASURED above; the single fire without Trisected is DERIVED; USER-REPORTED "proxies should be able to damage generators"; USER-STATED 2026-09-27 "proxie incendiaries should do tick damage to gens" (a fire at rest against a generator had burned it once) |
| drawing | the proxy's and the fire's art hang from their box's bottom centre; a fire is mirrored while it faces left (it faces 0 moving right, 180 moving left, and keeps its facing when it stops); the fire is alpha-blended | origin DECOMPILED (`WorldView::drawAnimatedImage`), facing MEASURED; alpha DERIVED from the art's purple shading, which additive blending washes to white (USER-REPORTED "the incendiary texture is a bit off" and "they float a bit above the ground": drawn from the box centre, the fire sat 12.5 px up and the proxy 3 px) |
| leaving a map | its proxies go with it, without going off (`Room._clear_map`) | DERIVED, like items left on the ground |
| pickup | `ProxyPickup`: [A] and nothing else, while the player's box overlaps the proxy and a Proxies is the equipped Second; one charge back (none over full, none in a hub), `pickup` sound; outranks a chest or portal in reach | USER-STATED mechanic and "just show the [A] indicator"; interactable MEASURED |

`game/tools/proxy_verify.tscn` checks all of it (161 checks), including the
throws against the bundled rig and the [A] pickup through the real player.

### Fixed on the way in (USER-REPORTED 2026-09-26)

- **Picking up a proxy crashed the game.** `Interactable.active_target()`
  caches its winner for the frame. The proxy is freed at the end of the physics
  step [A] is pressed in, and the inventory prompt asked again in the same
  frame. It got the freed node back and assigned it to a typed variable ("Trying
  to assign invalid previously freed instance"). That stops the game in the
  editor and can crash an export. The cache (and `GroundItem`'s) now holds an
  instance id and recomputes a winner that is gone, and the prompt tracks its
  target by id, so its [A] also goes away with the proxy. A freed node compares
  equal to null, which is why a null check could not catch this.
- **The game lagged when the first proxy spawned.** The first version bundled a
  second copy of the whole `base` atlas as a `proxycap` set (about 9 MB, loaded
  on the first throw). The bundled `base` already holds the same proxy sprites,
  so that set is gone.
- An accidental space in `inventory_ui.gd` broke the inventory script.

## Still open — and the capture that settles each

1. **Landing and sticking**: offset, bounce or not, walls, moving platforms.
   Throw a stock proxy onto open flat ground, onto a one-way ledge from above,
   and into a wall, with no enemy within 200 px.
2. **The stuck trigger**: a stuck proxy, then walk an enemy into it. That gives
   the distance at which it goes off.
3. **The end of its life**: leave one stuck with nothing near for 70 s. It
   either goes off or vanishes, at 10 s or at 60 s.
4. **The plain explosion, Trisected without Incendiary, and Barbed**: a stock
   roll, a Trisected roll and a Barbed roll going off on the dummy.
5. **Fire against walls and ceilings**, whether a fire sounds, and a
   screenshot of a real fire to confirm its alpha blending. The plain
   explosion's art is still drawn from its box centre, as the Frag's is.
6. **Ammo**: throw and pick up outside the lobby (a Graveyard run) to see the
   charge counts.

## The plugin

`research/tools/sbpe/proxy_capture.py` is a read-only SBPE 1.7 plugin. Copy it
to `sbpe-windows-1.7.0/plugins/`. It selects the live `Grenade` item whose name
contains `prox`; no item type or damage value is hard-coded. The bottom-right
indicator reads `PROXY ready`, `PROXY REC`, or `PROXY saved`.

It writes `proxy_captures/proxy_*.jsonl.gz`, `.digest.json`, `.summary.txt`
and `.textures.json` beside SBPE, and copies the original `base` BPB
descriptors and atlas pages into `proxy_captures/textures/`, hashed in the
texture manifest. The copy happens **after** recording closes, so the file I/O
cannot disturb the measured throw. For each item roll the log keeps the live
item description, all object descriptors, stat boosts and the modifier flags;
the player's ammo, input, facing, pose, throw action and rig; each proxy's
launch velocity and angle, then its position, velocity, blocked and attached
state on every client update; nearby target boxes and HP; damage hit maps; and
every `Explosion`, `MultiExplosion` and `Incendiary` created near a proxy,
through its lifetime. The raw JSONL is the full trace; the digest and summary
are indexes. The file closes 25 seconds after the last active capture: wait for
`PROXY saved` before copying.

The fake-client check exercises launch angles, sticky impact, target HP,
MultiExplosion and Incendiary tracking, item flags and texture copying:

```sh
/tmp/starbreak_blast_venv/bin/python research/tools/sbpe/harness/proxy_capture_test.py
```
