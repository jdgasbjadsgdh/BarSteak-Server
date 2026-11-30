# Elite Fire Forest: enemies, state machines and projectiles

2026-10-21. This extends [the texture and recorder investigation](EFF_CAPTURE_FINDINGS.md).
The main implementation is `game/runtime/eff_capture_policy.py`; the immutable
MIT reference archive is still the underlying simulator. None of these changes
replays a recorded path or recovers the original server Lua.

## Evidence and units

Three native Mac SBPE recordings contain **24 room visits**, floors 0–6 and
Mother in each run. The retained server clocks cover **786.265 seconds**. The
first two include complete Mother fights; the third boss visit lasts 11.941 s.
All recordings closed cleanly: no lost records, sequence gaps, decode errors or
asset-copy errors. Their **98,634 rendered frames** were all checked for player
characters, before thinning position samples. Every room's maximum is one
character. Player-owned weapons are excluded from that census, and native
Duskwing `assassin` is included.

| Session suffix, all 2026-10-20 | Room visits | Rendered frames |
|---|---:|---:|
| `210128-840894000-51017` | 8 | 43,455 |
| `210728-516658000-51017` | 8 | 37,983 |
| `212616-599898000-52924` | 8 | 17,196 |

Original recordings remain in
`~/Downloads/SBPE-Mac-Windows-Parity/eff_captures/`. The compact evidence is
[references/eff_enemy_20261021](references/eff_enemy_20261021/). It retains each
room's complete entry state, all decoded server messages, bounded object/draw
samples, **70 Forest visual profiles**, and **2,758 parented births**. Initial
enemy types, positions and received properties remain separately preserved for
each visit. The rebuilt tracks have **zero updates to unknown server objects**.

Labels follow [the EGY handbook](EGY_HANDBOOK.md) and
[the Scavenger behavior investigation](EGY_LIZARD_BEHAVIOUR.md):

- **MEASURED:** a received property, event, command or repeated signature.
- **DERIVED:** a stated calculation from those measurements.
- **FIT:** an implementation chosen to reproduce a bounded measured pattern.
- **SIM:** a gameplay policy inherited or selected without establishing its
  original server predicate.
- **UNRESOLVED:** the evidence does not yet distinguish plausible explanations.

One logical Godot pixel is **512 mPixels (mp)**, or two native client pixels.
`MOVE_TO` velocities below are target displacement / target duration, expressed
in logical px/s. Wire velocity fields use `mp/ms × 256`; multiply a wire velocity
by `1000 / 131072` for logical px/s. Wire `yaccel` uses the corresponding squared
time conversion. Positive y is downward. Widths/heights are object properties,
not necessarily the active pose's vulnerable or damage boxes.

Room-entry objects have censored birth times. A missing server destroy does not
prove an enemy survived: client-predicted deaths are not always echoed. Muzzle
differences from a moving parent's last target can include interpolation error.
The report therefore preserves stable modes and full events rather than treating
every sample as an exact launch point. Property defaults, same-packet births,
embedded launch velocities and independent subworld clocks are handled by
[the analysis tools](../tools/eff_analysis/README.md).

## What “state machine” means here

The term is **finite state machine (FSM)**. An enemy can have a movement machine
and an attack machine, each occupying one state at a time. They can be evaluated
serially during the same update: an attack can be recovering while movement has
already resumed. A scheduled windup also needs a cancellation path when its
owner dies.

[Crunchy's enemy-design article](https://www.crunchy.com/building-levels-pt-1-creating-enemies.html)
describes that architecture, timed sleeps, and decisions based on proximity,
terrain, health and time since events. Its Underground Base Trooper example
motivates testing facing as a predicate; it does not establish Forest Trooper's
exact facing, range or cooldown rules. The constants below come from recordings.

The EGY method is useful here: test conditions at a decision's start, include
cases where the action did not occur, and account for target-perception latency.
A player's position at projectile birth alone cannot establish the earlier
decision rule. These three solo runs support emitter timing much more strongly
than wake thresholds, target selection or probability distributions.

The implemented Trooper separates the two machines explicitly:

```mermaid
stateDiagram-v2
    state Movement {
        [*] --> Patrol
        Patrol --> Hold: attack begins
        Hold --> Patrol: 528 ms clip hold ends
    }
    state Attack {
        [*] --> Ready
        Ready --> Windup: fitted facing/range predicate
        Windup --> Recovery: fire after 300 ms
        Recovery --> Ready: fitted recovery deadline
    }
```

This diagram describes the current simulator, **not proven original Lua**.
Death retires the controller and cancels its pending shot. Terrain integration
continues independently of the 50 ms fitted decision cadence.

## Roster and ordinary movement

Counts are instances across visits, including later births. They are not unique
enemies across a persistent world. HP is the property visible to the recorder.
In particular, a boss's reported HP is not a measurement of total fight damage.

| Enemy / native visual ID | Instances (entry) | Logical body | Received HP | Contact damage |
|---|---:|---:|---:|---:|
| Sworder `goblinsworder` | 62 (58) | 32×34 | 25 | 20 |
| Shield goblin `gsshield` | 32 (32) | 32×34 | 25 | 20 |
| Thrower `goblinthrower` | 123 (112) | 32×34 | 25 | 20 |
| Fire thrower `goblinfirethrower` | 145 (131) | 32×34 | 25 | 20 |
| Hopling `goblinhopling` | 128 (118) | 32×34 | 25 | 20 |
| Bomb crawler `bombcrawler` | 53 (52) | 23×23 | 20 | 20 |
| Bomb dropper `bombdropper` | 47 (45) | 30×20 | 30 | 20 |
| Trooper `trooper` | 91 (61) | 27×48 | 240 | 30 |
| Large plant `largeplant` | 26 (25) | 48×96 | 400 | 20 |
| Hive `goblinhive` | 4 (3) | 96×128 | 400 | 20 |
| Jumper `jumper` | 110 (104) | 30×20 | 20 | 20 |
| Small frog `yjball` | 51 (24) | 25×15 | 10 | 20 |
| Gobling `gobling` | 85 (25) | 16×16 | 10 | 20 |
| Ordinary Master `goblinmaster` | 1 (1) | 128×80 | 500 | 30 |
| Elite Master `egoblinmaster` | 3 (3) | 128×80 | 1,000 | 30 |
| Mother `goblinmother` | 3 (3) | 160×160 | 1,000 | hitbox damage 30 |

Mother also has received armor **50**. No Miner was recorded; the current bank's
Miner behavior has not been retuned from these runs.

Stable horizontal movement commands are asymmetric after native quantization:

| Family/state | Right, logical px/s | Left, logical px/s |
|---|---:|---:|
| Sworder/shield/thrower patrol | 37.1094 | −39.0625 |
| Sworder/shield run | 189.4531 | −191.4063 |
| Crawler/Trooper patrol | 76.1719 | −78.1250 |
| Hopling | 136.7188 | −138.6719 |
| Jumper/small frog/Gobling moving leg | 113.2813 | −115.2344 |

Jumper/small-frog falling acceleration clusters around **340,000 mp/s²**
(664.0625 logical px/s²), rather than the ordinary fauna adapter's former
179,200. That adapter now uses 340,000 and preserves the measured leftward
speed. Gobling's strong 280,000 mode is compatible with the existing 281,250
simulation value, so it was retained. Consecutive target commands have timing
noise; jump/teleport outliers do not establish launch speeds. Hopling already
uses the ordinary terrain integrator's 340,000 gravity.

The reference still approximates ordinary wake distance, melee acquisition,
edge-turn rules, patrol changes and jump/rest decisions. In particular, the
Sworder/shield speed families are measured, but the exact rule for switching
between them is not. Shield goblins keep their separate relative shield object;
the logical body rectangle alone is not a shield collision shape.

## Trooper

**MEASURED:** 48 attack actions use slot **2 / 528 ms**. There are 44 bullets,
predominantly born 300–315 ms after the action; three 265 ms cases prevent an
exact universal-delay claim. Eleven same-parent repeat gaps span
**1.239–1.341 s**, median 1.285 s. All bullet births use one of two muzzle
offsets from the Trooper's top-left: right `(14336,6400)` mp, left
`(-3072,6400)` mp.

At action start, 45/48 sampled body centers face the player's center. The three
exceptions are within about 20 logical pixels horizontally, where body overlap
and perception delay matter. Observed action distances span **10–561 logical
pixels**, not a recovered maximum range. Twelve clips also contain nonzero
movement commands; the entire native locomotion/attack interaction is not
established by the majority stationary cases.

**Implemented FIT/SIM:** a 300 ms windup, 528 ms movement hold, 1.25 s readiness
deadline, 50 ms decisions and a facing-gated 600-logical-pixel range. Patrol does
not turn merely because the target is behind. This is a bounded starting policy
with separate movement/attack states, rather than a claim of exact perception.

The native bullet is **5×5 logical pixels**, damage **30**, lifetime **4,000 ms**,
blocktype **4**, removetype **3**. Native `MOVE_TO` commands imply
**169.6–172.8 logical px/s**, consistent with nominal 22,500 wire speed and
per-axis quantization. Integer-degree-only aim did not explain all 44 bullets,
so that restriction was rejected. The simulator aims at its current selected
player and quantizes components; native perception delay is unresolved.

**Content gap:** the current 16-plan bank contains neither Troopers nor ordinary
Masters. Trooper traits/controller now work when one is created, with isolated
integration fixtures, but this does not add Troopers to default room layouts.
Native blank helper objects also account for 30 later Trooper births; their
trigger conditions are unresolved. No invented spawn placements were added.

**Update 2026-11-09** (research/docs/FULL_RUN_IMPROVEMENTS_2026-11-09.md):
Troopers now appear in game through the user's recorded floor-6 Trooper
rooms (`approach`, 5 of 7 recorded floor 6s). The helper births are
resolved: each Trooper room has one hidden trigger (73728×106496) and ten
helper boxes (17920×38400); a player entering the trigger brings a
`forest.teleportfxenemy` on each helper and a Trooper 750–800 ms later
(median 770, n=30), bottom-centred, facing 180.

## Throwers, dropper and crawler

**Thrower:** 101 actions use slot **1 / 1,782 ms**, producing 172 `gtproj` shots.
The three phases start near **0.4 / 0.6 / 0.8 s**. The third scheduled delay is
now .792 s rather than the fire thrower's .759 s. Positive-facing muzzle
offsets are `(17664,1024)`, `(16896,1024)`, `(16896,1280)` mp; negative-facing
offsets mirror the 32-pixel body and 9-pixel shot. These replace body-center
emission. Shots are horizontal, `xvel=±10000`, damage 20, lifetime 1,000 ms.
Repeat acquisition/cooldown policy remains SIM.

**Fire thrower:** 125 actions use slot **6 / 1,782 ms**, producing 324 `gftseed`
shots. Their three birth clusters are roughly **.4 / .6 / .76 s**; they should
not be silently retimed to the ordinary thrower's last phase. Stable native
right-facing muzzle offsets are `(6400,1792)`, `(6912,2048)`, `(7424,2560)` mp;
left-facing offsets are `(5376,1792)`, `(4864,2048)`, `(4352,2560)` mp. The
existing phase-specific calibrated motion, asymmetric reflection and side-wall
bounce logic are retained. Ground contact makes a separate `gftfire` damage
hitbox: 321 were observed. Three seeds without that child are censored cases,
not proof of a different impact branch.

**Dropper:** 41 actions use slot **1 / 1,386 ms**, producing 79 bombs. This is a
three-phase fan rather than continuous per-shot pursuit. Facing right, wire
launches are `(-12202,27406)`, `(0,30000)`, `(19283,22981)`; facing left mirrors
x. Fitted action-relative delays are **.10 / .86 / 1.27 s**. Animated muzzle
offsets now use `(6400,7168)`, `(6656,6656)`, `(6656,5888)` mp facing right;
left phase two/three use x=6144. Flight routing and burst-start predicates remain
SIM. The recorded bodies are ballistic projectiles followed by separate blast
hitboxes, not the same damage object enlarged in place.

**Crawler:** 376 bombs form three repeating arcs. Facing right, the wire
vectors are `(20784,-12000)`, `(19283,-22981)`, `(15732,-43225)`, all with
`yaccel=40`; x mirrors with facing. Median first-to-second and second-to-third
gaps are **715 / 719 ms**. The 92 third-to-next-first gaps span **1.870–3.800 s**,
median **2.900 s**. The former unconditional .710 s cadence incorrectly erased
the rest between triples. The simulator now inserts a seeded **1.85–3.75 s FIT
rest** after phase three; a uniform distribution is not established native RNG.
The launch point is centered horizontally with y=−1280 mp; moving-parent
interpolation explains horizontal scatter in raw differences.

## Plant, walking flames and hive

**Large plant:** all 36 `lpseed` launches have nominal speed **30,000**,
`yaccel=30`, and integer-degree vectors in the ±15° cone around upward vertical.
All 36 use muzzle `(8192,-4096)` mp. The distribution within that cone and the
exact acquisition predicate remain unresolved. Nineteen same-parent repeat gaps
have median **1.014 s**, with one much longer gap; the reference 1.05 s cadence
is retained as a fit. Seeds visibly open using slot **5 / 660 ms** while airborne.

There are 34 complete plant-seed impacts, each creating two `lpflame` children;
six midboss `mbseed` impacts create another twelve. All **80 flames** are
16×16 logical pixels, damage 20, blocktype 1, lifetime **1,000 ms**. They rise,
fall and frequently enter walk pose **5** on the ground. They are not meant to
disappear immediately on their first floor contact.

The ordinary-room controller now uses terrain-aware flame motion: +54,000 /
−55,000 mp/s horizontally, initial vertical speed −48,000 mp/s, gravity
340,000 mp/s², fitted at 50 ms steps. Its initial vertical target increments
are −1550, −700, +150 mp. It keeps the flame moving after landing and expires
it at its native lifetime. Removing the old client ballistic `MOVE` prevents
double motion. The pair's equal-body impact origin is **FIT**, not a muzzle
proven by the sampled parent positions. Nineteen native flames were removed
with INTERNAL rather than lifetime; that early-retirement predicate remains
unresolved.

The playtest follow-up also applies the measured flame speed, gravity and
one-second lifetime to the separate midboss `ForestController`, with fixed
50 ms terrain steps and a walk pose after landing. Its spawned frogs now use
340,000 mp/s² gravity. Their exact launch-speed selection is still a fit.

**Hive:** 16 actions use slot **1 / 2,000 ms**. Fifteen observed children arrive
around **1.198–1.230 s**: six fire throwers, four throwers, four hoplings and one
Sworder. All start at x=**11776 mp** relative to the hive, feet aligned with its
bottom. The old centered placement was wrong; the native exit position is now
used. The reference child cap of six, species probabilities, recharge timing
and living-child accounting policy are still SIM; these 15 births do not prove
an original cap or distribution.

## Elite Master and Mother

Elite Master has two observed action families: slot **3 / 2,178 ms** (16) and
slot **2 / 2,178 ms** (10). It creates **42 `gmseed`, six `mbseed` and 24 `yjball`**.
Three births per action cluster around **.66 / .99 / 1.32 s**. The ordinary
Master's two observed slot-3 actions and three frogs support a related family,
but one encounter cannot establish all its branches.

All 42 `gmseed` launches have nominal **30,000 wire speed**, `yaccel=40`.
Integer-degree vectors match within one wire unit; Python/native trig truncation
differs at −120°. The scoped controller now normalizes the old variable-speed
seed launches to that measured family. Each of the 42 seeds creates exactly
**five fragments** (210 total). Native fragment speed is nominal **12,000**,
damage 20, lifetime 5,000 ms. Existing split and targeting policy remains a fit.
The six `mbseed` launches use `yaccel=15`; the exact aim rule is unresolved.
Master branch selection by distance, total fight damage and time gates remain
reference policy, not deductions from the received 1,000-HP placeholder.

Mother's captures show ground attacks, jumping/slamming, transition clips,
flight, airborne firebombs, Gobling drops and a death sequence. Slot numbers
depend on the branch: observed signatures include 2/1188 ms, 1/1518 ms,
5/660 ms, 2/660 ms, 8/1518 ms, 3/660 ms, 4/660 ms, 3/1188 ms,
4/594 ms and 1/3696 ms. These are signatures to match to the actor's state,
not a globally ordered animation list.

There are **46 ground fireballs**, each accompanied by five tail visuals
(`fbtail28`, `24`, `20`, `16`, `12`). Launch speed is nominal **35,840 wire**;
integer-degree vectors agree within one unit, and `maxyvel=20000`. Crucially,
native `yaccel` varies **12–24**, while the reference uses a constant gravity.
That is an unresolved ballistic-aiming discrepancy; assigning an arbitrary
distribution would hide it. All 46 observed impacts create `firebombx`.

The follow-up also quantizes simulated fireball directions to integer degrees,
normalizes their launch speed to 35,840, and preserves the 20,000 fall-speed cap.
Seed fragments similarly use the measured 12,000 wire-speed family.

There are **54 airborne firebombs**, nominal wire speed **17,920**, zero wire
acceleration, plus 54 Gobling births. Native firebombs include upward launches.
The old `max(100,dy)` aim forced every airborne shot downward. That clamp is
removed, and the measured launch speed is used. Exact native target age, muzzle
while Mother moves, aiming quantization and the reference's safety lifetime
remain unresolved. These observations do not establish health thresholds or the
probabilities of phase actions.

## Projectile properties preserved by the audit

These are received fields, not all collision/render dimensions. Missing lifetime
means no explicit lifetime in these creates, not infinite life. Damage and
hitbox damage are distinct native fields.

| Object | Count | Logical body | Damage field | Explicit lifetime |
|---|---:|---:|---|---:|
| `bullet` | 44 | 5×5 | damage 30 | 4000 ms |
| `gtproj` | 172 | 9×9 | damage 20 | 1000 ms |
| `gftseed` | 324 | 9×9 | damage 20 | 2000 ms |
| `gftfire` | 321 | 20×40 | hitbox damage 25 | 1000 ms |
| `bcbomb` | 376 | 5×5 | damage 20 | 800 ms |
| `bcbombx` | 362 | 25×25 | damage 20; HP 5 | 4000 ms |
| `bdbomb` | 79 | 5×5 | damage 20 | — |
| `bdbombx` | 78 | 25×25 | hitbox damage 25 | 1000 ms |
| `lpseed` | 36 | 16×16 | damage 20 | — |
| `mbseed` | 6 | 16×16 | damage 20 | — |
| `lpflame` | 80 | 16×16 | damage 20 | 1000 ms |
| `gmseed` | 42 | 16×16 | damage 20 | — |
| `gmseedpart` | 210 | 10×10 | damage 20 | 5000 ms |
| `fireball` | 46 | 16×16 | damage 30 | — |
| `firebomb` | 54 | 16×16 | damage 30 | — |

For crawler bombs the explicit 800 ms field often ends in a server destroy near
850 ms. Preserve the field and distinguish server quantization from a different
authored lifetime. Original explosions, seeds and enemy art still come from the
owned BPB/PNG files; no replacement textures were generated in this pass.

## Remaining work, in order of impact

1. **Room content:** recover native Trooper/Master modules and helper spawn
   conditions, then fit placements against the preserved entry states. A working
   enemy controller cannot fix an absent spawn table.
2. **Mother's ballistic aim:** explain variable fireball gravity using native
   aim decisions and target age; retain the measured vector/property pairs.
3. **Midboss decisions:** distinguish thrown-frog launch selection, later jump
   selection and target age. Phase muzzles and the separately tested flame
   motion are now applied; exact distance branches remain a fit.
4. **Decision predicates:** mine negative cases at stable decision times for
   facing, range, target height, terrain and recent events. Avoid fitting each
   trajectory by continuously steering toward the current player.
5. **Caps and RNG:** record longer controlled holds to separate recharge,
   child-alive limits and probability. Miner needs an actual capture before
   claiming native tuning.

## Verification and delivery

- Analysis format regressions: **6 cases pass**.
- New live-worker behavior regressions: **17 cases pass**, covering independent
  Trooper recovery/death cancellation, phase muzzles, crawler rest, flame launch,
  floor walking/lifetime, hive exit, Jumper gravity, upward Mother aim,
  midboss frogs outside the former acquisition radius, a 128-client-pixel cliff
  step, all 16 banked midboss layouts, native frog phase muzzles and the midboss
  flame path.
- Existing emitter integration: **155 checks pass**.
- Six-mission worker protocol: **775 exchanges, zero failures**.
- EFF encounter completion: **3 progression checks pass**, including midboss at
  31 simulated seconds and Mother at 127 simulated seconds.
- Godot full-run playable fixture: **2,139 checks pass**; slope fixture:
  **118 checks pass**. These exercise the current in-progress shared checkout.

The extracted capture policy is included by the export plugin and runtime
materializer. Restart a running play session to launch a fresh Python worker.
No retail client was launched or controlled during this investigation, no
recording was deleted, and the recorder's EFF-only gating/bottom-right indicator
were not changed in this pass.
