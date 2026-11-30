# BarSteak — complete handoff

> **Update:** the historical inventory/item sections in this broad handoff predate
> the completed Shotgun/Blast pass. Use `SHOTGUN_BLAST_RECONSTRUCTION.md` and
> `RESUME_HERE.md` for the current implementation, evidence ranking, and next
> actions. The broader system inventory below remains background reference.
>
> **EGY update, 2026-08-27:** Eschaton's shipped orange Elite Graveyard portal
> and its initial empty 2624 x 976 boss room are implemented. The room has the
> measured closed perimeter, left-side entry and immediate return portal, dark
> Hulk backdrop, approved right wall, Graveyard boss music, and the shipped
> closed garage shutter. The Dropship/boss is deliberately not present yet.
> The floor, ceiling, and left wall remain visually unfinished: the current
> orange `hulk.bossledge` intermediate was rejected and must be removed in favor
> of the blue/green/bronze strip in
> `docs/egy_room_boundary_reference.png`. `RESUME_HERE.md` and
> `START_NEW_CONVERSATION_PROMPT.md` carry the exact state and next action.

**Generated:** 2026-07-14  
**Primary artifact:** `starbreak_movement_blast_inventory_ground_lift_godot_4_7`  
**Machine-readable companion:** `starbreak_reference_data.json`

## Read this first

Client compatibility, reference-content origins and retained credits are recorded
in [project context](../../PROJECT_CONTEXT.md). This handoff tracks implementation state
and measured behavior; keep its evidence labels and source citations intact.

This document is intended to be uploaded or pasted into a new AI conversation. It preserves the exact state of the current Godot prototype, the user's behavioral corrections, measurements from every supplied reference, public StarBreak facts/data gathered during research, source disagreements, and remaining work.

It is **not** the original game's source code and does not claim that fitted values are original constants. Use these provenance labels:

- **IMPLEMENTED** — exists in the Godot source.
- **MEASURED** — derived from the supplied screenshots/video.
- **USER RULE** — explicitly required or corrected by the user.
- **PUBLIC** — stated by an official/community page.
- **INFERENCE** — model fitted from visible behavior.
- **CONFLICT** — sources/builds disagree.
- **TODO** — not implemented or not verified.

Do not redistribute the supplied TTF files. The project contains only baked glyph PNGs. The UI art used in the project was supplied by the user, who stated that they drew it.

## 1. Current requested behavior and latest change

**USER RULE:** A horizontal Blast fired on the ground must also thrust the player upward. It does so on **every** grounded horizontal cast — the "while already running" qualifier this entry used to carry was refuted by re-measuring the reference clip; see below.

**MEASURED:**

- video: 433 frames, 7.211232 s, approximately 60.045 fps;
- visible rise: 22.05–22.29 screen px = 11.03–11.15 logical px;
- floor-to-floor flight: 0.369–0.377 s;
- continuous fit: approximately 117–121 logical px/s upward and 622–655 px/s² gravity.

**RE-MEASURED (`clip_1,786,499,352,798.mp4`, six casts):** peak rise 22 video px = **11.00 logical px** every time, flight 350 ms, and the green HUD readout pinned above the character has a bit-for-bit constant x for the 8–25 frames before each cast — **all six are fired from a dead standstill**. There is no run requirement.

**IMPLEMENTED:** `scripts/player.gd` exports `blast_ground_horizontal_lift_speed = 115.0`. A horizontal direction plus `grounded_before_input` is the whole condition. Gravity is **not** applied on the firing tick — the gravity branch is guarded by `not is_on_floor()`, which still reports the previous move — so the first step uses the whole assigned speed and 115 produces the measured 11.0 px apex. (This entry said 126 for a long time, from a derivation that assumed same-tick gravity; 126 actually overshoots to 13.1 px. See `docs/MEASUREMENTS.md`.) It works firing with or against travel, from rest, while crouching, and while the gun action is running. Because the shot begins grounded, it does not consume the air-Blast allowance.

The removed gate — `absf(velocity.x)` sampled before the firing arrow was processed, against `blast_ground_lift_min_run_speed = 1.0` — is what made the hop intermittent: it also failed on the tick after an arrow is released, while crouching, and while the grounded gun action pins `velocity.x` to zero.

The exact changed logic is conceptually:

```gdscript
_apply_horizontal_motion(delta)
_try_blast_input(modifier, new_direction, grounded_at_start)

# In horizontal recoil:
velocity.x = -direction.x * 175.0
if grounded_at_start:
    velocity.y = -115.0

# On the landing tick, which ends the horizontal carry at 22 ticks:
_blast_control_lock_timer = 0.0
```

## 2. Project architecture

| Property | Value |
| --- | --- |
| Engine target | Godot 4.7 |
| Logical viewport | 1280 × 720 |
| Physics | 60 ticks/s |
| Renderer | gl_compatibility |
| Main scene | res://main.tscn |
| Autoload | PlayerStats → res://scripts/player_stats.gd |
| Default player spawn | (423, 568), origin at feet |

Physics layers:

| Layer | Meaning |
| --- | --- |
| 1 | Solid Walls |
| 2 | One-way Floors |
| 3 | Player |
| 4 | Player Blasts |
| 5 | Enemy Hurtboxes |

Important files:

| File | Responsibility |
| --- | --- |
| scripts/player.gd | Movement, hitbox changes, one-way drop, Blast input/recoil/lift, inventory lock. |
| scripts/blast.gd | Two stationary Area2D damage components and lifetime/damage handling. |
| scripts/room.gd | Flat-color geometry and collision. |
| scripts/player_stats.gd | Global initial stats, inventory/equipment containers, effective stat summation. |
| scripts/item_data.gd | Data-only future item Resource schema. |
| scripts/inventory_ui.gd | HUD/equipment strip/inventory panels and navigation. |
| scripts/bitmap_text.gd | Baked bitmap-glyph rendering. |
| scripts/main.gd | Input action registration. |
| docs/MEASUREMENTS.md | Measured mechanics and room coordinates. |
| docs/INVENTORY_UI.md | Measured UI coordinates. |
| docs/BARSTEAK_HANDOFF.md | Human-readable handoff. |
| docs/starbreak_reference_data.json | Machine-readable handoff. |

No Godot executable was available in the build environment, so the source was statically validated but still needs one in-editor launch test.

## 3. Implemented controls and input ordering

| Action | Input / rule |
| --- | --- |
| Move | Left / Right arrows |
| Aim up | Up arrow |
| Crouch / aim down | Down arrow |
| Jump | Space or F |
| Drop through one-way floor | Hold Down, then press Jump |
| Blast | Hold Shift, then newly press a cardinal arrow |
| Inventory | Tab |
| Reset | R |

**Critical Blast ordering:** Shift only arms. Pressing Shift after an arrow is already held does not fire, recoil, or reverse the player. A direction must be newly pressed while Shift is held, or Shift and direction must begin on the same physics tick. Left/Right remain movement inputs while Shift is held. If both are held, the newest horizontal press wins. A valid held chord can repeat after cooldown; an invalid Shift-after-arrow chord cannot. Down pressed under Shift is downward Blast; Down held before Shift remains crouch/drop.

## 4. Room geometry and measurements

All coordinates are logical `Rect2(x, y, width, height)` values on 1280×720.

### Colors

| Element | RGBA8 |
| --- | --- |
| outside | [215, 220, 249, 255] |
| solid_wall | [176, 179, 194, 255] |
| solid_wall_edge | [142, 146, 161, 255] |
| room_teal | [19, 157, 155, 255] |
| room_dark_teal | [14, 139, 143, 255] |
| visual_only_texture_box | [56, 239, 217, 255] |
| visual_only_texture_edge | [20, 147, 151, 255] |
| one_way_floor | [201, 215, 123, 255] |
| one_way_floor_edge | [151, 175, 107, 255] |

### Solid collision rectangles

- `(175, 136, 481, 16)`
- `(175, 136, 16, 128)`
- `(175, 472, 16, 112)`
- `(175, 568, 481, 16)`
- `(640, 136, 16, 144)`
- `(640, 472, 16, 112)`
- `(0, 248, 175, 16)`
- `(0, 472, 175, 16)`
- `(656, 264, 175, 16)`
- `(656, 472, 175, 16)`
- `(831, 184, 449, 16)`
- `(831, 184, 16, 400)`
- `(831, 568, 449, 16)`
- `(1264, 184, 16, 400)`

### One-way floor rectangles

- `(191, 313, 449, 15)`
- `(17, 333, 118, 15)`
- `(526, 391, 66, 15)`
- `(911, 296, 353, 14)`
- `(911, 407, 353, 13)`
- `(911, 487, 353, 13)`

### Room visual fills

- `(0, 264, 191, 208)`
- `(191, 152, 449, 161)`
- `(191, 328, 449, 240)`
- `(656, 280, 175, 192)`
- `(847, 200, 417, 368)`

### Light-blue visual-only rectangles

- `(224, 377, 64, 191)`
- `(288, 377, 205, 191)`
- `(493, 377, 147, 191)`
- `(535, 280, 46, 191)`
- `(928, 200, 65, 96)`
- `(1007, 200, 65, 96)`
- `(1087, 200, 65, 96)`
- `(1167, 200, 65, 96)`
- `(928, 328, 65, 79)`
- `(1007, 328, 65, 79)`
- `(1087, 328, 65, 79)`
- `(1167, 328, 65, 79)`
- `(928, 440, 65, 47)`
- `(1007, 440, 65, 47)`
- `(1087, 440, 65, 47)`
- `(1167, 440, 65, 47)`
- `(928, 520, 65, 48)`
- `(1007, 520, 65, 48)`
- `(1087, 520, 65, 48)`
- `(1167, 520, 65, 48)`

The light-blue rectangles create no physics bodies. One-way floors use downward one-way collision with margin 3 px.

## 5. Player hitbox, movement, jumping, and crouch

| Value | Current implementation |
| --- | --- |
| Standing hitbox | 16 × 36 |
| Crouching hitbox | 16 × 24 |
| Origin | Feet |
| Movement stat | 22 |
| Speed mapping | 22 × 6.36 = 139.92 logical px/s |
| Jump stat | 22 |
| Launch mapping | 333.96 × √(jump_stat / 22) → apex linear in stat (stat 47 ≈ 185 px apex) |
| Gravity | 660 px/s² |
| Horizontal acceleration | none — instant start/stop/reverse, ground and air (USER RULE) |
| Jump release multiplier | 0.35 |
| Terminal velocity | 760 px/s |
| Coyote time | 0.08 s |
| Jump buffer | 0.10 s |
| One-way drop window | 0.24 s |

**MEASURED:** full run plateau ≈140 logical px/s. Full held jump ≈87.3 logical px apex and ≈1.03 s level-ground flight.

**USER RULE / IMPLEMENTED crouch:** Crouch cannot begin in midair. Holding Down while airborne keeps the standing hitbox and immediately changes to crouch on the exact landing physics tick. A crouched player that leaves a ledge expands to standing if solid-layer clearance permits. Standing clearance ignores one-way floors. Crouch movement multiplier is 0.

**IMPLEMENTED variable jump:** releasing Jump while rising multiplies remaining upward velocity by 0.35; holding Jump preserves the full arc.

## 6. Blast implementation

### Geometry and placement

- Two stationary `Area2D` components, each 20×20 logical px.
- Component-center separation: 32 px; clear gap: about 12 px.
- Anchor: `(0, -32)` from feet; forward offset 32; perpendicular offset ±16.
- Right centers: `(32,-48)`, `(32,-16)`.
- Left centers: `(-32,-16)`, `(-32,-48)`.
- Up centers: `(-16,-64)`, `(16,-64)`.
- Down centers: `(16,0)`, `(-16,0)`.
- Lifetime: 500 ms.
- Each component independently rolls 10–20 damage and can damage the same receiver once.
- Receiver method names accepted: `take_damage`, `apply_damage`, `receive_damage`.
- Blast collision layer 4; it scans only enemy layer 5. It ignores room collision, so it can remain inside/through walls.

### Recoil and limits

| Parameter | Value / status |
| --- | --- |
| Horizontal recoil | 175 px/s opposite aim, carried for the 22 airborne ticks and ended by landing; MEASURED at 64.26 px of travel over six casts |
| Vertical recoil | 285 px/s opposite aim; fitted estimate, no downward cast in any reference clip |
| Grounded horizontal lift | 115 px/s upward on every grounded horizontal cast, no run requirement; gravity is skipped on the firing tick, giving an 11.0 px apex |
| Control lock | 0.16 s; fitted estimate |
| Repeat cooldown | 0.60 s; fitted estimate |
| Air uses | 1; refreshed on landing |
| Grounded air-use consumption | None |

## 7. Inventory and data model

**IMPLEMENTED behavior:** Tab toggles inventory. Equipment strip remains visible while closed. Open state shows NAME, STATUS, 3×3 grid, selector, and `[Tab] Exit`. The first eight grid cells are empty future item slots; the ninth is search. Arrow keys and mouse move selection. Empty activation does nothing. Player controls are captured while world physics continues.

### Exact UI layout

Equipment centers: `{"main": [993, 32], "second": [1040, 32], "special": [1087, 32], "mobility": [1134, 32], "body": [1181, 32], "home": [1233, 32]}`  
Inventory centers: `[[1147, 84], [1190, 84], [1235, 84], [1147, 121], [1190, 121], [1235, 121], [1147, 158], [1190, 158], [1235, 158]]`  
Panels: `{"name": [13, 96, 106, 47], "status": [13, 146, 106, 149], "inventory": [1122, 57, 144, 132], "exit": [1229, 198, 67, 31]}`

UI colors: `{"white": [236, 240, 237, 255], "cyan": [0, 245, 198, 255], "green": [126, 255, 135, 255], "dark": [2, 6, 5, 246], "line": [16, 24, 21, 170], "outline": [165, 175, 169, 255], "inner_outline": [45, 57, 54, 255]}`

### Initial project stats

| Stat | Value |
| --- | --- |
| player_name |  |
| level | 1 |
| max_level | 20 |
| shell | Wildfire |
| mark | I |
| health | 80 |
| max_health | 80 |
| energy | 4 |
| max_energy | 4 |
| experience | 0 |
| experience_to_next_level | 100 |
| ec | 0 |
| uc | 0 |
| armor | 0 |
| movement_speed | 22.0 |
| jump_height | 22.0 |
| damage_bonus_fraction | 0.0 |
| critical_chance_fraction | 0.0 |
| critical_damage_multiplier | 1.4 |
| air_jumps | 0 |
| knockback_resistance_fraction | 0.0 |
| blast_damage | [10.0, 20.0] |
| blast_lifetime_ms | 500.0 |

The project begins at **Level 1** by user request and displays Max Level 20. Public descriptions say an original new account's Max Level starts at 2; this is an intentional project-vs-original difference.

Implemented equipment slots are Main, Second, Special, Mobility, Body, and Implant. A new player starts without the Implant cell; `/give implant slot` unlocks it. Inventory capacity is 8. Nineteen tier-1/tier-2 implant `ItemData` resources use the shipped `base.m.bpb` loot clips.

Item schema fields: `display_name, slot_type, icon, description, tooltip_stat_lines, max_health, damage_min, damage_max, damage_bonus, critical_chance, critical_damage, armor, knockback_resistance, movement_speed, jump_height, air_jumps, lifetime_ms, blasts`.

## 8. Public StarBreak overview

Official pages describe StarBreak as a skill-based action-platformer MMO set in sci-fi worlds, played alongside many other players against aliens and bosses. Steam lists a May 10, 2016 release, Crunchy Games as developer/publisher, and Free to Play distribution.

### Original default keyboard controls

| Action | Original default |
| --- | --- |
| directions | Arrow keys |
| jump | ['Space', 'F'] |
| main_attack | D |
| secondary_attack | S |
| interact | A |
| home | H |
| modifier | ['Left Shift', 'Right Shift'] |
| inventory | ['Tab', 'I'] |
| character | C |
| text_chat | Enter |
| fullscreen | O |
| performance_stats | P |
| quality_down | [ |
| quality_up | ] |
| music | M |
| sfx | N |
| chat_up | Page Up |
| chat_down | Page Down |
| menu | ['Escape', 'U'] |

Emotes: `{"1": "Help", "2": "HP", "3": "Treasure", "4": "RIP", "5": "Happy", "6": "Sad", "7": "Follow", "8": "Good Job", "9": "Thanks", "0": "Heart"}`.

## 9. Original progression, levels, score, and ranks

- Wildfire available initially; Duskwing unlocks level 3, Ironclad level 5, Fabricator level 7.
- Community sources describe account level as persistent and applied from accumulated shell results on shell death, capped by Max Level.
- Max Level is described as starting at 2, rising by one for each first mission completion including tutorial, and capping at 20.

Historical version-1.10 XP thresholds:

| Current level | XP to next |
| --- | --- |
| 1 | 50 |
| 2 | 200 |
| 3 | 300 |
| 4 | 400 |
| 5 | 500 |
| 6 | 1000 |
| 7 | 1300 |
| 8 | 2000 |
| 9 | 2500 |
| 10 | 4000 |
| 11 | 6000 |
| 12 | 8000 |
| 13 | 12000 |
| 14 | 17000 |
| 15 | 25000 |
| 16 | 30000 |
| 17 | 50000 |
| 18 | 70000 |
| 19 | 100000 |
| 20 | — |

Mission score per completion/cap:

| Mission | Points | Count cap |
| --- | --- | --- |
| Fire Forest | 10 | 4 |
| Frozen Blight | 10 | 4 |
| Elite Fire Forest | 20 | 6 |
| Elite Frozen Blight | 20 | 6 |
| Fungus Cave | 20 | 8 |
| Vanquished | 20 | 8 |
| Elite Fungus Cave | 40 | 12 |
| Elite Vanquished | 40 | 12 |
| Underground Base | 40 | 16 |
| Strands | 40 | 16 |
| Elite Underground Base | 80 | 24 |
| Elite Strands | 80 | 24 |
| Graveyard | 80 | unlimited |
| Temple of the Lost | 80 | unlimited |
| Elite Graveyard | 160 | unlimited |
| Elite Temple of the Lost | 160 | unlimited |
| Star Cathedral | 160 | unlimited |

Rank thresholds: C 500, B 1000, A 4000, S 9000.

Bonuses are applied in order and percentage bonuses compound sequentially: Mark (+25/+50/+100/+200/+400), Gear, Full Sets (512×), Elite Sets (1024×), No Heals +25%, No Reloads +5%, Ascetic +25%, Stock +25%, Irregular +10%, One-Handed +5%, Restrained +10%, Never Say Die +25%, Naked +15%, Barefoot +15%. All percentage bonuses together are reported as about 4.3×.

Gear score columns are Stock/Modified/Custom/Experimental/Prototype:

| Tier | Values |
| --- | --- |
| starter | 0, 0, 0, 0, 0 |
| tier1 | 2, 4, 8, 16, 32 |
| tier2 | 4, 8, 16, 32, 64 |
| tier3 | 8, 16, 32, 64, 128 |
| tier4 | 16, 32, 64, 128, 256 |
| tier5 | 32, 64, 128, 256, 512 |
| exotic_t4_tier6 | 64, 128, 256, 512, 1024 |
| exotic_t5_tier7 | 128, 256, 512, 1024, 2048 |
| columns | Stock, Modified, Custom, Experimental, Prototype |

Implants: Lesser 96 score, standard 384.

## 10. Original general mechanics and formulas

- Critical hits are reported to ignore enemy armor.
- Maximum post-hit control lock: Wildfire 800 ms, Duskwing 650 ms, Ironclad 600 ms, Fabricator 400 ms; KBR reduces it, and touching down ends the reaction early.
- Damage invulnerability after a hit: 1.5 s.
- Vertical knockback is described so the shell returns to the hit height after 500 ms.
- Homing takes 10 s normally, is cancelled by a hit, resets when Home is pressed again, preserves crouch/shield state, and has a temporary instant-home period after zone entry.
- Jump height is variable by release. Pressing Home, Inventory, or Character while ascending is reported to force a full jump.
- Zone-portal entry invulnerability: 5 s.
- Armor formula: `max(0.4 * raw_damage, raw_damage - floor((armor + 3) / 4))`, producing at most 60% reduction.
- Gravity Factor is normally 100%; Lightfoot can reduce it.

## 11. Shell numerical tables

### Wildfire

**Unlock/availability:** 1  
**Role note:** Starting shell; ranged firearms, Frags, and Blast mobility.

| Stat | I | II | III | IV | V | VI |
| --- | --- | --- | --- | --- | --- | --- |
| Max HP | 80 | 90 | 100 | 110 | 120 | 130 |
| Max Ammo | 4 | 5 | 6 | 7 | 8 | 9 |
| Armor | 0 | 4 | 8 | 12 | 16 | 20 |
| Movement Speed | 22 | 27 | 32 | 37 | 42 | 47 |
| Jump Height | 22 | 27 | 32 | 37 | 42 | 47 |
| Damage Bonus % | 0 | 10 | 20 | 30 | 40 | 50 |
| Crit Chance % | 0 | 1 | 2 | 3 | 4 | 5 |
| Crit Damage × | 1.4 | 1.8 | 2.2 | 2.6 | 3.0 | 3.4 |

**Starting gear data**

| Slot | Data |
| --- | --- |
| Main | `{"name": "Shotgun", "damage": [6, 12], "speed": 160, "lifetime": 360, "range": 225, "shots": 5}` |
| Second | `{"name": "Frag", "damage": [40, 80]}` |
| Special | `{"name": "Blast", "damage": [10, 20], "lifetime_ms": 500, "components": 2}` |

**MK VI base:** `{"max_hp": 130, "max_ammo": 9, "armor": 20, "movement_speed": 47, "jump_height": 47, "damage_bonus_percent": 50, "crit_chance_percent": 5, "crit_damage_multiplier": 3.4}`  
**Maximum-achievable community table:** `{"max_hp": 170, "max_ammo": 48, "armor": 80, "movement_speed": 86, "jump_height": 77, "damage_bonus_percent": 193, "crit_chance_percent": 24, "crit_damage_multiplier": 5.9, "knockback_resist_percent": 50}`

**Mechanics known from public sources**
- Main guns generally suspend grounded movement briefly or while firing, but aerial firing permits movement.
- Frags are arrow-aimed and normally bounce; standard Frags damage on explosion.
- Blast is arrow-aimed, pushes the player opposite the aim, and can arrest a fall.
- The original Blast has two components; many variants are described as having three.
- Forceful Blast and Fireform produce stronger displacement than standard Blast.
### Duskwing

**Unlock/availability:** 3  
**Startup override (user-required 2026-08-31):** Home's first shell-storage bay begins with Duskwing even though the player still spawns in Eschaton as Wildfire.
**Current starting loadout (user-required 2026-09-01):** Duskwing starts
with no equipment and an empty eight-cell inventory because none of its weapons
have been introduced yet. Shell storage preserves each body's equipment,
inventory, progression, and cosmetic separately. Existing Wildfire items cannot
be equipped, carried, picked up, or withdrawn from a stash by Duskwing. The
shipped `assassin.empty` character map supplies the correct unarmed head/body;
`assassin.xmas` remains available when Santa is explicitly equipped, but is not
part of the starting appearance.
**Role note:** Fast melee/spin shell with aerial invulnerability and directional Warp.

| Stat | I | II | III | IV | V | VI |
| --- | --- | --- | --- | --- | --- | --- |
| Max HP | 50 | 60 | 70 | 80 | 90 | 100 |
| Max Ammo | 3 | 4 | 5 | 6 | 7 | 8 |
| Armor | 0 | 2 | 4 | 6 | 8 | 10 |
| Movement Speed | 30 | 35 | 40 | 45 | 50 | 55 |
| Jump Height | 40 | 45 | 50 | 55 | 60 | 65 |
| Damage Bonus % | 0 | 10 | 20 | 30 | 40 | 50 |
| Crit Chance % | 0 | 1.5 | 3 | 4.5 | 6 | 7.5 |
| Crit Damage × | 1.4 | 2.2 | 3.0 | 3.8 | 4.6 | 5.4 |

**Reference-only original starting gear data (not yet implemented)**

| Slot | Data |
| --- | --- |
| Main | `{"name": "Skein", "damage": [15, 30], "spin_time_ms": 600}` |
| Second | `{"name": "Aesc", "damage": [15, 25], "speed": 260, "lifetime": 2000}` |
| Special | `{"name": "Warp", "damage": [20, 30], "speed": 220, "lifetime": 380}` |

**MK VI base:** `{"max_hp": 100, "max_ammo": 8, "armor": 10, "movement_speed": 55, "jump_height": 65, "damage_bonus_percent": 50, "crit_chance_percent": 7.5, "crit_damage_multiplier": 5.4}`  
**Maximum-achievable community table:** `{"max_hp": 140, "max_ammo": 45, "armor": 44, "movement_speed": 102, "jump_height": 95, "damage_bonus_percent": 193, "crit_chance_percent": 31.5, "crit_damage_multiplier": 9.9, "knockback_resist_percent": 50}`

**Mechanics known from public sources**
- Grounded Skein attack can be cancelled immediately by jump or Warp.
- Aerial Skein attack has brief startup, then invulnerability; listed spin time is 600 or 800 ms, hits every 100 ms, and each hit is one-third listed damage.
- Side Warps are invincible; downward Warps are not.
- Normally one Warp is available until landing; modifiers or a downward hit can restore/add Warps.
- A downward Warp that hits an enemy restores all Warps and air jumps.
- Warp passes through enemies except wall-like enemies; colliding with a wall ends it.
### Ironclad

**Unlock/availability:** 5  
**Role note:** Durable melee/shield shell with accelerating special dash and exceptional KBR.

| Stat | I | II | III | IV | V | VI |
| --- | --- | --- | --- | --- | --- | --- |
| Max HP | 100 | 110 | 120 | 130 | 140 | 150 |
| Max Ammo | 4 | 5 | 6 | 7 | 8 | 9 |
| Armor | 0 | 6 | 12 | 18 | 24 | 30 |
| Movement Speed | 16 | 20 | 24 | 28 | 32 | 36 |
| Jump Height | 20 | 24 | 28 | 32 | 36 | 40 |
| Damage Bonus % | 0 | 10 | 20 | 30 | 40 | 50 |
| Crit Chance % | 0 | 0.75 | 1.5 | 2.25 | 3.0 | 3.75 |
| Crit Damage × | 1.4 | 1.8 | 2.2 | 2.6 | 3.0 | 3.4 |

**Starting gear data**

| Slot | Data |
| --- | --- |
| Main | `{"name": "Sledge", "damage": [30, 50]}` |
| Second | `{"name": "Kyeser", "hit_damage": [30, 50], "explosion_damage": [40, 80], "acceleration": 40}` |
| Special | `{"name": "Mantlet", "damage": [30, 50], "speed": 140, "acceleration": 40, "armor_bonus": 2}` |

**MK VI base:** `{"max_hp": 150, "max_ammo": 9, "armor": 30, "movement_speed": 36, "jump_height": 40, "damage_bonus_percent": 50, "crit_chance_percent": 3.75, "crit_damage_multiplier": 3.4}`  
**Maximum-achievable community table:** `{"max_hp": 190, "max_ammo": 48, "armor": 130, "movement_speed": 62, "jump_height": 65, "damage_bonus_percent": 240, "crit_chance_percent": 24.75, "crit_damage_multiplier": 7.65, "knockback_resist_percent": 150}`

**Mechanics known from public sources**
- Crouching lowers a shield that blocks projectiles and can reflect them with an appropriate modifier.
- The special is a dash that accelerates toward a modifier-determined speed and can also block/reflect.
- Ironclad can reach 100% or more KBR; community maximum-achievable table lists 150%.
- Directional Sledge attacks depend on crouch/up/forward state.
### Fabricator

**Unlock/availability:** 7  
**Role note:** Precision/timing shell with constructs, high mobility potential, and strong critical scaling.

| Stat | I | II | III | IV | V | VI |
| --- | --- | --- | --- | --- | --- | --- |
| Max HP | 60 | 70 | 80 | 90 | 100 | 110 |
| Max Ammo | 2 | 3 | 4 | 5 | 6 | 7 |
| Armor | 0 | 3 | 6 | 9 | 12 | 15 |
| Movement Speed | 28 | 32 | 36 | 40 | 44 | 48 |
| Jump Height | 30 | 35 | 40 | 45 | 50 | 55 |
| Damage Bonus % | 0 | 10 | 20 | 30 | 40 | 50 |
| Crit Chance % | 0 | 1.25 | 2.5 | 3.75 | 5.0 | 6.25 |
| Crit Damage × | 1.4 | 2.0 | 2.6 | 3.2 | 3.8 | 4.4 |

**Starting gear data**

| Slot | Data |
| --- | --- |
| Main | `{"name": "Dancer", "damage": [4, 8], "range": 300, "duration_ms": 1000, "cycle_ms": 150}` |
| Second | `{"name": "Antiphon", "damage": [25, 35], "speed": 100, "acceleration": 20, "lifetime": 4500, "hp": 60, "range": 781, "cooldown_ms": 500}` |
| Special | `{"name": "Macron", "duration_ms": 3000, "damage": [20, 30]}` |

**MK VI base:** `{"max_hp": 110, "max_ammo": 7, "armor": 15, "movement_speed": 48, "jump_height": 55, "damage_bonus_percent": 50, "crit_chance_percent": 6.25, "crit_damage_multiplier": 4.4}`  
**Maximum-achievable community table:** `{"max_hp": 150, "max_ammo": 11, "armor": 60, "movement_speed": 105, "jump_height": 80, "damage_bonus_percent": 90, "crit_chance_percent": 27.25, "crit_damage_multiplier": 8.15, "knockback_resist_percent": 50}`

**Mechanics known from public sources**
- Class equipment includes Dancer-style mains, Antiphon constructs, Macrons, and Blink/Skiff variants.
- Community descriptions emphasize precision/timing and very high gear-assisted mobility/crit potential.
- Lightfoot can reduce Gravity Factor, a stat not shown in the ordinary status window.
### Ancient

**Unlock/availability:** tutorial-specific  
**Role note:** Tutorial-only shell automatically obtained in the tutorial.

| Stat | I |
| --- | --- |
| Max HP | 1000 |
| Max Ammo | 10 |
| Armor | 0 |
| Movement Speed | 28 |
| Jump Height | 24 |
| Damage Bonus % | 0 |
| Crit Chance % | 0 |
| Crit Damage × | 1.0 |

**Starting gear data**

| Slot | Data |
| --- | --- |
| Main | `{"name": "Ancient Gun", "damage": [300, 500], "speed": 300, "lifetime": 256, "range": 300}` |
| Second | `{"name": "Ancient Grenade", "damage": [4000, 8000]}` |
| Special | None |

**Mechanics known from public sources**
- Cannot collect normal loot to raise stats and cannot MK up.
- Non-Watcher tutorial damage is described as reducing HP no lower than 1.
- Only Main and Second equipment slots are used.


## 12. Boosts and MK progression

Boosts permanently improve the current shell. The shell starts MK I; filling all boost slots for a mark raises it, with MK VI reached after filling MK V. A community source claims the MK-up effect deals `new_mark * 1000` area damage.

Fixed effects: HP +2, Ammo +1, Damage +2%, Armor +1, Crit Chance +0.25%, Crit Damage +0.2. Movement/Jump increments differ by shell/mark.

| Mark / zone | Boost types |
| --- | --- |
| I — Fire Forest / Frozen Blight | all eight |
| II — Fungus Cave | HP, movement, jump, crit chance |
| II — Vanquished | ammo, damage, armor, crit damage |
| III — Strands | HP, ammo, movement, crit damage |
| III — Underground Base | damage, armor, jump, crit chance |
| IV — Temple of the Lost | HP, movement, crit chance, crit damage |
| IV — Graveyard | ammo, damage, armor, jump |
| V — Star Cathedral | all eight |

## 13. Gear, known item names, and selected data

Original slot categories: Main, Second, Special, Mobility, Body, Implant. Standard gear has five zone tiers; exotic gear is boss-only and can break normal patterns. Modifiers are random. Public rank labels conflict between source versions, so do not hard-code a single taxonomy without choosing a target version.

Known historical quick-reference names:

```json
{
  "Wildfire": {
    "main": [
      "Shotgun",
      "Arblast",
      "Dragoon",
      "Bombard",
      "Jansky Repeater",
      "Soidal Repeater",
      "Bolt Thrower"
    ],
    "second": [
      "Frag",
      "Tripwires",
      "Proxies",
      "Cluster",
      "Swarm Cluster",
      "Hydra"
    ],
    "special": [
      "Blast",
      "Forceful Blast",
      "Fireform",
      "Scattered Blast"
    ]
  },
  "Duskwing": {
    "main": [
      "Skein",
      "Polychrome Skein",
      "Motley",
      "Skyfire Skein",
      "Balefire Skein",
      "Baetyl",
      "Needlebow",
      "Stonebow"
    ],
    "second": [
      "Aesc",
      "Haunting Aesc",
      "Gnawing Aesc",
      "Kulbeda",
      "Kunai",
      "Triad"
    ],
    "special": [
      "Warp",
      "Mirrored Warp",
      "Mimic",
      "Residual Warp",
      "Abiding Warp"
    ]
  },
  "Ironclad": {
    "main": [
      "Sledge",
      "Lancet",
      "Baculus",
      "Adjudicator",
      "Quaestor",
      "Preceptor"
    ],
    "second": [
      "Kyeser",
      "Swarmers",
      "Locust",
      "Hotfoot",
      "Burners"
    ],
    "special": [
      "Mantlet"
    ]
  },
  "Fabricator": {
    "main": [
      "Dancer",
      "Telson",
      "Gavotte",
      "Trinity",
      "Volta",
      "Quickstep"
    ],
    "second": [
      "Antiphon",
      "Silent Antiphon",
      "Whispered Antiphon",
      "Mangonel",
      "Scorpion"
    ],
    "special": [
      "Macron",
      "Mechanized Macron",
      "Skiff",
      "Blink"
    ]
  },
  "shared_mobility": [
    "Empyreals",
    "Aeonic Empyreals",
    "Stompers",
    "Spiked Stompers",
    "Lightfoot",
    "Gliders",
    "Volatile Gliders",
    "Boosters",
    "Overloaded Boosters"
  ],
  "shared_body": [
    "Berserker",
    "Frenzied Berserker",
    "Bandolier",
    "Double Bandolier",
    "Blockers",
    "Enraged Blockers",
    "Enlarged Blockers"
  ],
  "warning": "Names/drop mappings were gathered from historical community guides and are not guaranteed exhaustive or spelling-stable. Verify each item against a current source or footage before coding."
}
```

Selected Wildfire progression data:

```json
{
  "wildfire_blast_progression": {
    "Blast": {
      "tier": "starter",
      "damage": [
        10,
        20
      ],
      "lifetime_ms": 500,
      "components": "2 in Fandom/video; some guide tables conflict"
    },
    "Empowered Blast": {
      "tier": 1,
      "damage": [
        10,
        20
      ]
    },
    "Withering Blast": {
      "tier": 2,
      "damage": [
        15,
        25
      ]
    },
    "Voracious Blast": {
      "tier": 3,
      "damage": [
        20,
        30
      ]
    },
    "Zealous Blast": {
      "tier": 4,
      "damage": [
        25,
        35
      ]
    },
    "Furious Blast": {
      "tier": 5,
      "damage": [
        30,
        40
      ]
    },
    "Forceful Blast": {
      "tier": 3,
      "damage": [
        20,
        30
      ],
      "speed": 50,
      "lifetime_ms": 500
    },
    "Fireform": {
      "tier": 5,
      "damage": [
        30,
        40
      ],
      "speed": 50,
      "lifetime_ms": 500
    },
    "Scattered Blast": {
      "tier": 4,
      "damage": [
        5,
        15
      ],
      "speed": 30,
      "lifetime_ms": 500,
      "components": 10
    }
  },
  "wildfire_frag_progression": {
    "Frag": {
      "tier": "starter",
      "damage": [
        40,
        80
      ]
    },
    "Improved Frag": {
      "tier": 1,
      "damage": [
        60,
        100
      ]
    },
    "Contrived Frag": {
      "tier": 2,
      "damage": [
        80,
        120
      ]
    },
    "Synthetic Frag": {
      "tier": 3,
      "damage": [
        100,
        140
      ]
    },
    "Reforged Frag": {
      "tier": 4,
      "damage": [
        120,
        160
      ]
    },
    "Unstable Frag": {
      "tier": 5,
      "damage": [
        140,
        180
      ]
    }
  },
  "body_examples": {
    "Jerkin T1": {
      "armor": 5,
      "movement": -2,
      "source_conflict": "Eschaton current item page may list a different base value; verify version."
    },
    "Durable body T2": {
      "armor": 10
    },
    "Augmented body T3": {
      "armor": 15
    },
    "Reinforced body T4": {
      "armor": 20
    },
    "Resilient body T5": {
      "armor": 25
    },
    "Hyrst T1": {
      "armor": 2,
      "movement": 3
    },
    "Bandolier T2": {
      "ammo_multiplier_add": 1
    },
    "Double Bandolier T4": {
      "ammo_multiplier_add": 2
    },
    "Berserker T3": {
      "armor": -20,
      "damage_bonus_percent": 40
    },
    "Frenzied Berserker T5": {
      "armor": -30,
      "damage_bonus_percent": 60,
      "base_crit_chance_percent": 3,
      "crit_damage_multiplier_add": 1.0
    }
  },
  "sources": [
    "steam_wildfire_guide",
    "eschaton_items"
  ]
}
```

The Eschaton items page is a much larger item-by-item database. Before implementing a specific item, retrieve that row and compare it with footage because community values are versioned and sometimes contradictory.

## 14. Implants

**IMPLEMENTED 2026-08-25.** The player starts without this slot. `/give implant
slot` unlocks the empty HUD/equipment cell; `/give <implant name>` follows the
normal physical ground-drop path. All nineteen obtainable rows below are real
items with effective stats and matching `loot-i*` / `loot-*` clips from
`base.m.bpb`. Inferiors render at their small authored size; regular implants
render at their larger authored size. The tooltip strings are retained verbatim
from the selected target page.

| Implant | Reported effect |
| --- | --- |
| Inferior Armites | {"armor": 10} |
| Armites | {"armor": 20} |
| Inferior Bellites | {"damage_bonus_percent": 20} |
| Bellites | {"damage_bonus_percent": 40} |
| Inferior Calites | {"max_ammo": 2} |
| Calites | {"max_ammo": 4} |
| Inferior Delites | {"crit_chance_percent": 6} |
| Delites | {"crit_chance_percent": 12} |
| Inferior Emites | {"jump_height": 10} |
| Emites | {"jump_height": 20} |
| Inferior Firites | {"knockback_resist_percent": 25} |
| Firites | {"knockback_resist_percent": 50} |
| Inferior Salites | {"max_hp": 20} |
| Salites | {"max_hp": 40} |
| Inferior Velites | {"movement_speed": 10} |
| Velites | {"movement_speed": 20} |
| Exites | {"air_jumps": 1} |
| Inferior Ultrites | {"damage_bonus_percent": 10, "max_hp": 10, "crit_chance_percent": 3, "crit_damage_source_text": "+0.5% (likely formatting/unit anomaly)", "max_ammo": 1, "armor": 5, "jump_height": 5, "movement_speed": 5} |
| Ultrites | {"damage_bonus_percent": 20, "max_hp": 20, "crit_chance_percent": 6, "crit_damage_source_text": "+1% (likely formatting/unit anomaly)", "max_ammo": 2, "armor": 10, "jump_height": 10, "movement_speed": 10} |

**CONFLICT:** later Eschaton lists Inferior/standard Delites as +6%/+12% crit chance; older guides use +5%/+10%. This implementation targets the later Eschaton values at the user's direction. Ultrites' displayed crit-damage rows retain the source's `%` text verbatim, while gameplay currently treats the bonuses as +0.5x/+1x; verify those units against original data if it becomes available.

## 15. Zones, bosses, portals, and secrets

| Tier | Zones |
| --- | --- |
| 1 | Fire Forest, Frozen Blight, Elite Fire Forest, Elite Frozen Blight |
| 2 | Fungus Cave, Vanquished, Elite Fungus Cave, Elite Vanquished |
| 3 | Strands, Underground Base, Elite Strands, Elite Underground Base |
| 4 | Graveyard, Temple of the Lost, Elite Graveyard, Elite Temple of the Lost |
| 5 | Star Cathedral |

Known names gathered: Leaping Lobster (Fire Forest), Sarlacc/Wurm/Earthworm naming for Fungus Cave, Securon and a community “Lego Cloud” miniboss reference for Underground Base, implant-source names Polaris/Dropship/Thornmaster, and Star Cathedral guardians Pat, Bones, Hive, Jump, followed by the Watcher.

Historical secret notes:

```json
{
  "Fire Forest": [
    "Interact/Z-switch secret",
    "Miner rare enemy"
  ],
  "Fungus Cave": [
    "wall secret",
    "HP recovery pool"
  ],
  "Vanquished": [
    "interact/door secret"
  ],
  "Underground Base": [
    "wall/light secret",
    "Z-switch secret shop"
  ],
  "Strands": [
    "hole secret",
    "Z-switch secret shop"
  ],
  "Graveyard": [
    "green-door secret",
    "purple-door shop",
    "arcade"
  ],
  "Temple of the Lost": [
    "time-sensitive pressure-plate secret",
    "pressure-plate plus Z-switch shop",
    "arcade"
  ]
}
```

**CONFLICT — portals:** one mechanics page says 4 minutes under ten entrants and approximately 30 seconds after the tenth; the zones page says five minutes and 10–17 seconds between portal replacement.  
**CONFLICT — Star Cathedral:** one current page says 25 minutes plus one minute per generator; older research says 24 minutes plus two minutes for the first three. Do not implement these timers until the target version is selected and visually verified.

## 16. What is not known or not yet implemented

- Public StarBreak wikis are community maintained and often describe different historical versions (notably 1.10/2017/2018 material).
- Starter Blast is strongly supported as two components by the supplied video and Fandom; some historical guide tables use three or blur starter/variant behavior.
- Portal lifetime/spawn claims conflict between Fandom pages.
- Star Cathedral timer/generator increments conflict between source versions.
- Modifier rank labels differ between score tables and item pages.
- Delites and Ultrites values/units differ or appear malformed across sources.
- Project recoil speed, control lock, and cooldown are fitted estimates, not extracted original constants.
- Movement mapping converts user-visible stats to logical pixels based on video; it is not proof of the original engine's internal formula.
- The project starts at level 1 and displays Max Level 20 by user request, even though public descriptions say a new account's Max Level starts at 2.
- No original source code, server code, enemy data, drop tables, procedural-generation code, networking protocol, or complete combat database has been obtained.

## 17. Recommended continuation order

1. Runtime-test the updated project in Godot 4.7 and record a 60 fps debug-hitbox capture for frame comparison.
2. Verify the new ground-running Blast hop in four cases: running with aim, running against aim, firing from rest, and firing airborne.
3. Add an automated movement test scene that samples apex, flight ticks, recoil displacement, and hitbox state.
4. Verify original tier-3/Superior implant data before exposing the shipped `loot-s*` clips; do not infer unobtainable stats.
5. Decide whether inventory opening should force a full jump exactly like the public original mechanic; the current project captures input but does not intentionally force the jump.
6. Add starter Wildfire Main/Second/Special only after obtaining item-specific video and deciding whether to model every modifier.
7. Build enemy hurtboxes on physics layer 5 and add deterministic seeded damage tests.
8. Preserve provenance labels for every future constant: measured, user rule, public source, inferred, or unverified.

## 18. Ready-to-paste new-conversation instruction

> Continue the attached BarSteak Godot 4.7 project. Read `docs/BARSTEAK_HANDOFF.md`, `docs/starbreak_reference_data.json`, `docs/MEASUREMENTS.md`, and the current scripts before changing anything. Preserve the 1280×720 logical scale, exact room geometry/colors, feet-origin 16×36/16×24 player hitboxes, measured movement/jump values, crouch-on-landing rule, Shift-then-new-arrow Blast input ordering, two stationary 20×20 Blast components, 500 ms lifetime, wall penetration, one air Blast, and the ground-running horizontal Blast lift (115 px/s, an 11.0 px apex). Do not add original copyrighted textures; the existing UI crops are user-authored. Do not redistribute font binaries. Label every new constant as measured, user-required, public-source, inferred, or unverified. Start by running the current project and testing the four ground-Blast cases before adding new systems.

## 19. Source index

Public data are secondary unless marked official and may represent different game versions.

| ID | Type | Title | URL | Used for |
| --- | --- | --- | --- | --- |
| official_site | official | StarBreak official site | https://www.starbreak.com/ | Official one-sentence game description and trademark attribution. |
| steam_store | official_store | StarBreak on Steam | https://store.steampowered.com/app/420790/StarBreak/ | Release date, developer/publisher, platforms/features, and official description. |
| eschaton_index | community | Eschaton Eye StarBreak Wiki | https://ee.wrya.net/wiki/starbreak:index | Historical mechanics and numerical tables. Pages may describe older builds. |
| eschaton_controls | community | Eschaton controls | https://ee.wrya.net/wiki/starbreak:controls | Default keyboard/controller bindings. |
| eschaton_stats | community | Eschaton stats | https://ee.wrya.net/wiki/starbreak:stats | Definitions of status values, Max Level behavior, shell names, gravity factor. |
| eschaton_boosts | community | Eschaton boosts | https://ee.wrya.net/wiki/starbreak:boosts | Boost effects, mark progression, and zone distribution. |
| eschaton_score | community | Eschaton score | https://ee.wrya.net/wiki/starbreak:score | Mission score, bonuses, gear score, implant score, and rank thresholds. |
| eschaton_items | community | Eschaton items database | https://ee.wrya.net/wiki/starbreak:items | Large historical item-stat database. Consult item-by-item before implementation. |
| eschaton_implants | community | Eschaton implants | https://ee.wrya.net/wiki/starbreak:implants | Implant effects and drop notes; page modified in 2024. |
| fandom_mechanics | community | Fandom Mechanics | https://starbreak.fandom.com/wiki/Mechanics | Hit control lock, invulnerability, homing, variable jump, portals, armor formula. |
| fandom_wildfire | community | Fandom Wildfire | https://starbreak.fandom.com/wiki/Wildfire | Wildfire MK stats, starting gear, max values, and Blast mechanics. |
| fandom_duskwing | community | Fandom Duskwing | https://starbreak.fandom.com/wiki/Duskwing | Duskwing MK stats, starting gear, max values, and Warp/Skein mechanics. |
| fandom_ironclad | community | Fandom Ironclad | https://starbreak.fandom.com/wiki/Ironclad | Ironclad MK stats, starting gear, max values, shield and dash mechanics. |
| fandom_fabricator | community | Fandom Fabricator | https://starbreak.fandom.com/wiki/Fabricator | Fabricator MK stats, starting gear, max values, and class mechanics. |
| fandom_shells | community | Fandom Shells | https://starbreak.fandom.com/wiki/Shells | Cross-shell MK VI and maximum-achievable stat comparison. |
| fandom_levels | community | Fandom Levels | https://starbreak.fandom.com/wiki/Levels | Level cap and shell unlock thresholds. |
| fandom_zones | community | Fandom Zones | https://starbreak.fandom.com/wiki/Zones | Zone tiers, portal/key claim. |
| fandom_gear | community | Fandom Gear | https://starbreak.fandom.com/wiki/Gear | Standard/exotic gear, modifiers, implants, shell-specific gear. |
| fandom_ancient | community | Fandom Ancient | https://starbreak.fandom.com/wiki/Ancient | Tutorial shell stats, gear, and invulnerability behavior. |
| fandom_star_cathedral | community | Fandom Star Cathedral | https://starbreak.fandom.com/wiki/Star_Cathedral | Final-dungeon overview, guardians, and one timing claim. |
| jp_level_wiki | community_historical | Historical Japanese StarBreak level page | https://w.atwiki.jp/starbreak/pages/59.html | Version-1.10 XP thresholds and corroborating score tables; last updated 2017. |
| steam_wildfire_guide | community_guide_historical | Way of the Wildfire | https://steamcommunity.com/sharedfiles/filedetails/?id=760273701 | Historical item tables and play notes; updated 2018 and partly self-qualified. |
| steam_rebuild_guide | community_guide_historical | Quick Rebuilding Handbook | https://steamcommunity.com/sharedfiles/filedetails/?id=782178794 | Gear/drop lists, secrets, keys, and older implant notes; explicitly incomplete in places. |
