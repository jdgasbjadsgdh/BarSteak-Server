# Star Cathedral boss against a solo no-hit video — 2026-11-09

Ground truth: `~/Downloads/[StarBreak] fab SC solo (no hit) - uran_sb (1080p).mp4`
(247 MB, 1918 × 1080, H.264 at a constant 59.626 fps, 26 278 frames, 440.7 s;
one Fabricator, solo, no hits). The whole video is the boss room: frame 0 is
the arrival (both pre-placed summon markers already sitting on the ledge),
the kill is at ≈416.1 s and the "STAR CATHEDRAL — COMPLETE" panel at 419.2 s.

Every SC boss number before this came from 20–35-player raids
(`SC_BOSS_MEASURED.md`) and from the `yosukira` reference that the C++ kernel
ports (`SC_REFERENCE_PARITY.md`, `FULL_RUN_NATIVE_PORT.md`). This is the first
solo reference.

Labels: **MEASURED** = read off this video (frames, the boss's own damage
readout, or its sound track); **RAIDS** = already measured from the client's
memory in `SC_BOSS_MEASURED.md`; **INFERRED** = a reading that needs an
assumption, stated with it.

## 1. How it was read

No ffmpeg; nothing was installed. OpenCV 4 already in the user's Python site
packages decodes the MP4; a 30-line Swift/AVFoundation reader
(`research/tools/sc_boss_video/pts.swift`) confirmed the frame timestamps are
constant-rate (16.77 ms every frame). `afconvert` (macOS) decodes both the
video's AAC track and the shipped `game/assets/sfx/scboss/*.ogg`. The tools are
in `research/tools/sc_boss_video/`, the extracted event lists in its `data/`.

- **Scale (MEASURED).** The opening `lrledge` (736 logical px) spans 1104 video
  px: **1.50 video px per logical px**, a 1280 × 720 logical view. The camera is
  locked on the player: the player's own HP label sits at (960.8, 532.9) to a
  tenth of a pixel whenever nothing shakes the screen.
- **Damage clock (MEASURED).** The head's blue readout is cumulative damage
  and keeps counting through the intro (9 255 at 10 s, 25 911 at 30 s); the
  gold row is armour 50. `readout.py` finds and crops it.
- **Sound clock (MEASURED).** A normalised waveform cross-correlation of each
  shipped boss sound against the sound track (`wave_match.py`) finds summon,
  scream, lob (`dshot`), homing orb (`rshot`), squid/eye shot (`sshot`),
  plinko (`pshot`), bomb and bits events at peaks of 0.3–0.8 against a noise
  floor of 0.05. `fracture`, `shatter`, `gshot` and `grow` never rise above
  noise, so those are read from frames. The sound track drifts against the
  frames by +0.11 s at the start to +0.8 s at 6 min; every sound time below is
  converted with `video = (audio − 0.11) / 1.0021`, fitted on 17 summons seen
  in both.
- **Markers (MEASURED).** The green summon markers are the only saturated
  green blobs of their size; `scan_green.py`/`markers.py` track them in every
  frame. Off-camera summons are missed by the frames and partly recovered from
  the sound.
- **Screen shake (MEASURED).** `playerpos.py` tracks the player's HP label:
  0.0 px jitter when still, ±0.7–1.0 px while the screen shakes.
- **Clock alignment (INFERRED, ±0.5 s).** Video time ≈ room time from the
  player's arrival. The pre-placed pair hatches at 1.98 s (raids: +1.97 s
  after creation at 0.02 s); the first real summon is 4.80 s (kernel 4.93 s).

## 2. Timeline (video seconds)

| t | event | source |
|---|---|---|
| 0.00 | arrival on the 736-wide ledge; two summon markers pre-placed at (424, 1208)/(1032, 1208) centre | MEASURED |
| 1.98 | the pre-placed pair hatches into squids | MEASURED |
| 4.80, 6.34 | summon (markers from both hands, crossing), then a second one 1.54 s later | MEASURED frames + sound |
| 11.24, 18.95, 23.89 | summons | MEASURED |
| ≈32–35 | ledge splits in two (camera on the head; first frame showing halves 35.5) | MEASURED (bracketed) |
| 36–47 | halves drift, then rise to head height either side of the head | MEASURED |
| 50.41 | scream (sound) | MEASURED |
| ≈50.8–51.3 | each half shatters as its wave arrives (right first) | MEASURED |
| 52–75 | fragments gather into the bar above the head | MEASURED |
| 75.65 – 96.08 | lob run from the bar: ≈36 `dshot`, spacing 0.72 s falling to 0.40 s | MEASURED sound |
| ≈104 | bar leaves for the right side (circuit: bar → right) | MEASURED |
| 120.8 – 126.0 | right stop: 22 homing orbs, 0.21–0.25 s apart; 25 recall sounds 130.8–138.6 | MEASURED sound |
| ≈150–180 | bottom stop (pachinko cloud) | MEASURED |
| 165.5 – 168.8 | plinko burst (10 detected, 0.25–0.31 s apart) | MEASURED sound |
| ≈188–232 | left stop (triangle); orbs 206.7–208.3, 211.4–212.7, 217.4–224.4 | MEASURED |
| ≈236–266 | top stop: staircase (V) round the head; hopper portals 251–255 | MEASURED |
| ≈268–282 | retract above the head | MEASURED |
| ≈284–310 | second right stop: 21 orbs 291.9–296.1 at 0.21 s; recalls 300.9–308.1 | MEASURED |
| ≈312–328 | the two side blocks hug the head | MEASURED |
| 328.81 | scream (sound) → re-split; fragments blasted | MEASURED |
| 342.35 – 363.28 | bar again: ≈37 lobs, the same 0.75 → 0.35 s acceleration; hopper portals 342.5–346.5 | MEASURED |
| 356.05 – 368.05 | readout 267 129 → 268 022: almost no head hits (the head is below the camera) | MEASURED |
| ≈366.5 | platforms leave the bar on the normal route | MEASURED |
| 370.0 → 371.5 | readout 268 022 → 269 764: head hits resume | MEASURED |
| **371.05** | **phase 5: screen rumble starts, platforms re-targeted into the line** | MEASURED |
| ≈374.2 | the line is in place under the head | MEASURED |
| 371.05 – ≈378.8 | rumble (visible jitter ≈7.8 s; raids: mag 4, 8 150 ms) | MEASURED |
| 377.7 | the six spouts open (P5 + 6.65 s) | MEASURED |
| ≈378.2 | first bombs in their spouts (P5 + 7.2 s) | MEASURED |
| ≈381.3 | first bombs drop (P5 + 10.3 s) | MEASURED frames |
| 388.4, 397.1, 406.9, 415.6 | bomb impact waves (bits sound), 4–5 impacts ≈1.03 s apart, waves ≈8.6–9.8 s apart | MEASURED sound |
| 365.4 | last summon of the fight; none at all in phase 5 | MEASURED sound + frames |
| 415.2 / 416.0 | readout 319 424 | MEASURED |
| ≈416.15 | kill: the boss's X-beam death art; spouts gone by 417.35; head gone ≈418.2 | MEASURED |
| 419.15 | "COMPLETE" | MEASURED |

## 3. Measured numbers

**Damage and phases.** The Fabricator dealt ≈46 k by 40 s, 180 k by 180 s,
218 k by 278 s, 267 k by 356 s and ≈319.4 k at the kill: 700–1 200 per second
while on the head. Phases 1–4 are therefore timer-limited even solo (they need
5 k / 15 k / 20 k / 25 k), as in the raids. The phase changes 1→4 have no
on-screen marker; the attack repertoire and circuit order match the raids'
fixed timer schedule (30 / 105 / 185 / 270 s).

- **Phase 5 start (MEASURED): 371.05 s**, the first head hit after the upper
  bar's window ended (bar lobs to 363.28 s, platforms off the bar ≈366.5 s,
  hits resume ≈370.8–371.0 s). Not 360 s, and not delayed by any further
  circuit stop.
- **Phase 5 length and HP (MEASURED):** 371.05 → ≈416.1 s = **45.1 s**, with
  ≈50–51 k damage on the readout (268 022–269 764 at the start, 319 424 at the
  last reading). Phase 5 is HP-limited solo; the 50 000 gate holds. In the raids
  it always ran its 25 s.
- **Phase 5 sequence (MEASURED):** line in place +3.2 s; spouts +6.65 s; first
  bombs +7.2 s; first drop +10.3 s; waves ≈8.7 s apart (8.7 / 9.8 / 8.7 between
  impact waves); 4–5 bombs per wave, their impacts ≈1.03 s apart.

**Summons (MEASURED, partially observed).** Merged frame + sound detections
(`data/summon_events.json`): 0 (pre-placed), 4.80, 6.34, 11.24, 18.95, 23.89,
48.44, 67.39, 73.41, 91.52, 108.17, 119.92, 125.80, 133.12, 146.04, 159.66,
171.38, 182.55, 192.80, 205.35, 208.00, 219.59, 231.79, 243.12, 250.98,
266.38, 276.56, 284.46, 287.79, 297.59, 302.70, 310.27, 315.79, 323.06,
328.84, 334.10, 350.86, 357.41, 365.38; none in phase 5 (≥ 15–20 squids alive
on screen, the source's "no summon while ≥ 8 alive" rule). Gaps as short as
1.54 s exist (4.80 → 6.34). Summons whose hands and flight were off camera
and whose sound was masked are missing, so gaps are upper bounds.

**Attacks (MEASURED).**

| attack | video | kernel (same law) |
|---|---|---|
| opening-bar lob run | ≈36 lobs over 20.4 s, 0.72 → 0.40 s | 36 lobs over 19.5 s, 0.72 → 0.40 s |
| post-re-split bar lob run | ≈37 lobs over 20.9 s, 0.75 → 0.35 s | 32 lobs over 16.7 s, 0.70 → 0.37 s |
| side-arrow launch | 22 orbs, 0.21–0.25 s apart (twice) | 24–29 per stop |
| plinko | ≥ 10 at 0.25–0.31 s | 16–20 at 0.27–0.31 s |
| bombs | waves ≈8.7 s, 4–5 bombs | waves 8.7 s, 4 bombs |

**Squids (INFERRED from label tracking, noisy).** Tracked HP labels move
toward the screen-centred player at a mean −3 to −11 logical px/s while moving
≈35–50 px/s: a heading cosine ≈ 0.2. They drift toward the solo player only
weakly — the raids' "they do not chase" (cosine 0.13–0.15) holds solo too.

**Platforms and arena (MEASURED where stated).** Ledge 736 wide (1104 px at
1.50 px/px); circuit bar → right → bottom → left → top → right → sides →
scream/re-split → bar → phase-5 line, as in every raid. Shapes seen: triangle
(right), pachinko cloud (bottom), triangle (left), staircase (top), triangle
(right), sides, bar. No nova in this run. The boss never moves; the six spouts
pulse every 1.19 s (kernel `animprops` 1 188 ms).

## 4. Kernel before the change, solo

`game/tools/sc_boss_solo_probe.tscn` (new) runs the boss room of `sc_run` on the
C++ kernel with the player held in place under godmode and the head taking a
scripted 10 hits/s (ASSISTED: a measurement rig, not a fair clear). Two runs
before the change, two after (the room's seed varies per run).

| | video | before (2 runs) | after (2 runs) |
|---|---|---|---|
| phase 5 starts | 371.05 (first hit after the bar window) | **387.6, ≈408–411** | 360.03 when no bar is up at 360 (10 runs); 374.7 when it is (seed 88: last lob 372.3) |
| phase-5 rumble | 4 / 8 150 ms (raids), ≈7.8 s seen | **none** | shake(4, 8150) at the phase change |
| spouts after P5 start | +6.65 | **+9.6** (move + 6.2) | +9.5 → **+6.67** (fix 3) |
| first bombs after P5 start | ≈ +7.2 | **+10.2** | +7.24 |
| first impact after P5 start | ≈ +10.3 | **+12.8** | +9.84 |
| kill | 416.1 | **454.4, none by 480** | 426.8 |
| phase-5 damage | ≈50–51 k | 50 025 | 50 025 |

The probe's effective rate is ≈750/s (a quarter of its scripted hits do not
land), so its phase 5 runs 66.8 s for 50 k; the video's ≈1 100/s takes 45 s.
That is the same 50 000 gate.

## 5. Discrepancies, before → after

| # | what | video | before | after | label |
|---|---|---|---|---|---|
| 1 | phase 4 → 5 gate | first head hit after the stage-4 timer, waiting only for an active upper-bar window (371.05) | also required the fine rise settled **and** half of the next right stop's attack (`final_unlock_at`): P5 at 384–412 s, the circuit carried on | `final_transition_ready()` = not inside an active U window | MEASURED (video + raids' 363.0 run) |
| 2 | phase-5 rumble | ≈7.8 s jitter from 371.05; raids mag 4, 8 150 ms | none | `batch.shake(4, 8150)` on stage 5 | MEASURED (raids exact, video confirms) |
| 3 | first spout/bomb wave | spouts P5 + 6.65 s, bombs ≈ +7.2 s | `final_locked + 6.2` (P5 + 7.7 … 9.6 s) | `max(final_locked, P5 start + 6.65)` | MEASURED |
| 4 | kill time | 45 s of phase 5 at ≈1.1 k/s | ≥ 66 s later than needed (gate 1) | follows from 1; P5 HP 50 000 unchanged | MEASURED |
| 5 | post-re-split bar | ≈37 lobs, 20.9 s | 32 lobs, 16.7 s (`fine_attacks`) | **not changed** | MEASURED; the source program looks cut short (INFERRED: its raid went to phase 5 mid-bar) |
| 6 | summon cadence | gaps 1.5 – 19 s, none on a fixed grid; short doubles exist | fixed grid 6.0 / 7.8 / 5.7 / 3.8 / 2.3 s, capped | **not changed** | MEASURED partially; one solo run cannot separate the timer from the cap (§6) |
| 7 | pre-placed pair hatch | 1.98 s | 1.555 s (born −0.445) | **not changed** | MEASURED, but the clock alignment is ±0.5 s |
| 8 | opening timing | scream 50.41, first lob 75.65 | scream 46.46 (fixed), first lob 69.4–70.2 | **not changed** | MEASURED; the raids' scream spans 43.9–49.6 (room) / 44.2–50.2 (fight clock), so one run cannot move a fixed time |
| 9 | circuit stop times | right 120.8, bottom 165.5, left 206.7, re-split 328.8 | right 110.1, bottom 152.5–169.6, left 191.1, re-split 284.1–340.1 | **not changed** | MEASURED; inside the kernel's own run-to-run spread except the left stop |
| 10 | death shake | not separable from player motion here | none | **not changed** | RAIDS say mag 12; its duration was never recorded |

Nothing in the probe or the video contradicts: phase HP 5 k / 15 k / 20 k /
25 k / 50 k and the "one more hit" rule; timers 30 / 75 / 80 / 85 / 90 / 25 s;
no summons in phase 5 with ≥ 8 alive; the circuit order; lob, launch and bomb
laws; spout positions and pulse; squid HP 1 500 (labels read 1500).

## 6. Still uncertain

- **Summon rule solo.** P2/P3 detections are ≈11–13 s apart, where the
  kernel's grid would summon every 5.7 / 3.8 s unless 13 / 19 squids were alive.
  The camera shows 3–6 squids near the player in P2/P3, which argues for a
  slower solo timer, but the detection is incomplete (the 125.8 s summon was
  heard, not seen), so a ≈6 s timer with half the summons missed also fits. A
  solo recording with `sc_boss_recorder.py` settles it in one run.
- **Squid caps 9/15/21/27/33** are still COMMUNITY; the solo video reaches
  ≥ 15–20 visible in phase 5 only.
- **Eye shots, squid shot interval, projectile speeds** were not re-measured
  (positions need a world camera fix; the raids' memory recordings are exact
  and solo does not change them).
- **Why the post-re-split bar runs 37 lobs here and 32 in the program.**
- **Clock offset** between the video and the server's fight clock (±0.5 s).

## 7. Verification

The library was built (`scons platform=macos target=template_debug
out_dir=<scratch>`) and every run below used it through an overlay project
(symlinks to `game/` with its own `bin/`). **`game/bin` was not swapped**: the
shipped macOS debug library, and the release/Windows/Web ones, do not contain
the change until the next rebuild there.

| check | result | label |
|---|---|---|
| the three kernel edits | in `fullrun_sc_boss.cpp` | implemented |
| `sc_boss_solo_probe`, 2 runs after fix 1–3 + 9 seeded runs to 385 s | P5 on the first hit after the stage-4 timer: 360.03 s whenever no bar was up; **seed 88: re-split 343.1 s, bar lobs to 372.3 s, P5 374.7 s** (bar left 2.4 s after its last lob, no further stop) — the video's pattern; spouts P5 + 6.67 s, bombs + 7.24 s, first impact + 9.84 s; kill after 50 025 stage-5 damage | narrow fixture (ASSISTED: godmode, fixed position, scripted hits) |
| `full_run_native_verify --maps=sc_run` | `sc_run_combat` **109 861 replies identical**; `sc_run` **9 061 identical** with `--ignore=over_budget` | regression only: the transcripts never pass stage 1, so they do not reach the changed code |
| the `over_budget` mismatch without `--ignore` | the Patriarch room's count of ticks over 16.7 ms wall-clock (`fullrun_sc_patriarch.cpp:1069`); it tripped (1 vs 0) while two other Godot processes ran | not a boss difference |
| `sc_run_native_game_verify` | 18/18 | regression (enters the boss room; does not fight it) |
| `sc_run_game_verify` | 22/22 | regression |
| original client, `clear` `sc_run@boss@default` | **ok**: boss defeated, completed by the exit portal, left to Eschaton, 382.9 s after the driver started (≈386 s room time: P5 ≈361 s + its 25 s), 0 failures | ASSISTED (admininvul + placement + main +300 % damage, 100 % armour pierce) — not a fair solo clear |
| original client, `harm` `sc_run@boss@default` | **ok**: standing beside a squid, 115 → 10 HP, then died, 16.6 s | fully native, unassisted (harm suite) |
| side by side, client captures vs the video at the same fight times | `research/artifacts/sc_boss_video/side_by_side_*.jpg`: at ~367 s and ~382 s the client shows the six spouts with bombs and the line, as the video does from 377.7 s on its own (later) P5; art, squids and readout render | visually checked; the courses differ run to run, and the test client's 1366 × 768 window is zoomed closer than the video's |

Not verified: an unassisted solo clear in either client; the summon cadence
(unchanged); anything in the standalone GDScript `sc` map.

**Follow-up (not done here):** the standalone `sc` / `sc_boss_elite` map
(`game/scripts/sc_fight.gd`) has its own phase clock — absolute boundaries
360/385 s, no wait for the bar, no phase-5 rumble, spouts after its own line —
so the same three corrections apply there separately.

## 7a. Live head HP in game runs (requested by the full-run content session)

In the game's own runs (`Pack::game`, set when the init command carries
`retail_floors`) the head now publishes its stage's remaining HP instead of the
source's `1 - damage`, which went negative and made the original-client server
give it a 1 000 000 damage pool: the first stage's 5 000 through the intro,
the stage's HP on every `stage_start` and after every head hit, never below 1
(it sits at 1 between a stage's HP running out and its timer), and again when
the head object is re-created. Transcript replays keep `1 - damage`.
Probe: 5 000 → 3 575 at 31.9 s → 1 → 15 000 at 105 s → 20 000 at 185 s.
`sc_run` and `sc_run_combat` stay identical. (The video's own readout is the
retail client's cumulative damage counter; this changes what our server
publishes, not the measured fight.)

## 8. Files

- `native/src/fullrun_sc_boss.cpp`: `final_transition_ready()`, the stage-5
  shake, `final_started` and the first bomb wave; `live_hp` /
  `publish_head_hp()`.
- `native/src/fullrun_sc_encounters.h`, `native/src/fullrun_sc.cpp`:
  `boss_session` takes `live_hp` (`run->pack->game`).
- `game/tools/sc_boss_solo_probe.{gd,tscn}`: the solo probe (ASSISTED).
- `research/tools/sc_boss_video/`: frame, marker, readout, shake and sound tools;
  `data/` holds the summon list, marker tracks and sound events.

## 9. 2026-11-21: squid clumping and the body's hands

USER-REPORTED: "the squid behaviour is a little off, I believe they clump
together too much" and "the boss hands should be animated, they move when the
boss splits platforms". Both changes are in `fullrun_sc_boss.cpp`, game runs only
(`Pack::game`, the `live_hp` flag); transcript replays keep the source. The video
file is no longer on this machine; the numbers below come from the ten raw raid
recordings (`~/Desktop/untitled folder/scboss_*.jsonl`), the saved video data
and the solo probe (`game/tools/sc_boss_solo_probe.tscn`, now with `--kill-every`
and a once-a-second squid/body sample).

**Squids.** Cause: the source aims every leg at the nearest player's position
and stops there — its own `squid-calibration.json` calls that "a live
reconstruction required by the user, not a decoded AI field". Solo, every squid
stacks on the one player.

| | raids (MEASURED, 3 recordings) | kernel before (probe) | kernel after (probe) |
|---|---|---|---|
| nearest other squid, median | 235 – 275 px | **1 px** | 237 – 243 px |
| squids within 48 px of another | 2 – 3 % | **77 – 93 %** | 0.5 % |
| on-screen squids at 40–150 / 150–300 / 300–600 / 600+ px from the player | video 13 / 35 / 38 / 15 % | **80 / 9 / 10 / 0 %** | 8–10 / 25–29 / 54–58 / 7–9 % |

New leg rule (`wander_heading`): straight legs on the recorded speed curves (raid
turning median 0); a random heading, vertical-weighted (x × 0.45; raid |vy|
median 47 vs |vx| 15 px/s after the vertical window), accepted toward the player
with probability (1 + 0.26 cos) / 1.26 — mean cos 0.13, the raids' 0.129; of five
such headings the one whose leg ends farthest from the other squids and inside x
−150…1650, y 200…1600 wins; beyond 600 px from the player the bias is 1.0. The
first vertical window (MEASURED) is unchanged. Its own random generator, so the
course and summon draws stay the source's. **INFERRED:** the anisotropy factor,
the 5-candidate spacing choice, the area box and the 600-px pull-back are fitted
to those statistics, not decoded AI.

**Hands.** The hands are the `scboss.bossbody` rig. Its clips (shipped
`scboss.m.bpb`): 0 idle 5808 ms, 1 `swing` 2904 ms (ganim 22), 2 destroy, 3
`swingUNUSED`, 4 `summon` 2904 ms (ganim 71), 5 `interact` 3564 ms (ganim 55).
MEASURED in the raids' `anim` records on object 7: `summon` on every summon,
`swing` exactly once at 29.5–29.7 s (2.24–2.26 s before the ledge splits), and
`interact` at the kill — nothing at the later shatters or the phase-5 line. The
kernel already sent `summon` and (game runs) `interact`; it now also sends
`swing` at `split_s − 2.25` s (30.0 s), before the 31.9 s split. The video file
was gone, so the swing's look in it was not re-checked.

Checks: probe before/after (above; body clip 1 seen at 30.0 s); macOS debug
library rebuilt and swapped into `game/bin`; `sc_run_native_game_verify` 18/18;
server boot (eschaton, 20 s) ready, 0 script errors. Not run this time:
transcript parity (the changes are behind the game-run flag) and the original
client.

## 10. 2026-11-21: the grey wall at the arena's edge

USER-REPORTED: "there is a weird grey wall on the edge of the map in sc/esc, the
barrier should be there, but should be invisible."

**Where.** The boss room of `sc_run` and `esc_run` (role `boss`, recipe
`maps/sc_run/rooms/scboss.json`; `esc_run` builds the same room). The four
vid-less boundary terrain objects **1–4** — left wall x −272…−256, right wall x
1808…1824 (16 × 1984), ceiling y 0…16, floor y 1984…2000 — were published with
`draw: true`, and the room had no corner markers. The world and camera bounds
were therefore the union of the walls (−272, 0, 2096 × 2000), so at either side
the 16-px wall itself was on screen, and the original client drew it as a grey
strip. No other room of the run draws vid-less terrain.

**Retail (MEASURED, the `spawn` records of every raid recording).** Objects 1–4:
`draw: false, decorate: true`, terraintype 1, boundsworld — collision only. Four
zero-size markers, ids **22–25**, terraintype 4, `draw: true`, `boundsworld:
true`, z 200, at the interior's corners (−256, 16), (−256, 1984), (1808, 1984),
(1808, 16). They give the recordings' bounds (−256…1808 × 16…1984; `bounds`
[-512, 32, 4128, 3936] client px). The scboss decoration has no tiles, so
`decorate` draws nothing.

**Change** (`fullrun_sc_gen.cpp`, `ScPack::room` for `boss`, game runs only —
`Pack::game`; the worker transcripts keep the source room): objects 1–4 get
retail's `draw: false, decorate: true` in both the recipe's `objects` and its
published `world`, and markers 22–25 are added as retail has them. The walls'
collision is unchanged (vid-less terraintype-1 objects are static terrain
whatever `draw` says). Probe: the room publishes those values and the Godot
room's bounds are now (−256, 16, 2064 × 1968), the recordings' exactly.

Not changed: the standalone `sc` / `sc_boss_elite` maps' own data
(`game/data/world/sc_boss*/world.json.gz`) carries the same four drawn walls;
whether the original-client server shows them for those maps is decided in
`retail_game.gd`, not here. Not checked in the original client (no launch).

## 11. 2026-11-21: SBPE squid prediction

USER-REPORTED: "squid prediction doesn't work in barsteak"; "Both windows and
mac version should work".

The plugin is `reference-plugins/squid_prediction.py` (v3.3, Alexrns); the Mac
copy (`~/Downloads/SBPE-Mac`) and the Windows/parity copy
(`~/Downloads/SBPE-Mac-Windows-Parity`) are the same file apart from line endings.
What it reads, all from the client's world: (1) the gate — `zone`, else `music`,
must be `sc_boss`; (2) each `scboss.summonsb` marker's `move.to` (target `xmp`,
`ymp`, `dt`, `pos`), where it draws the landing box and a `(dt − pos)/10`
countdown, hiding the marker; (3) the count of `scboss.summons` objects.

MEASURED against the raid recordings: the real boss room's world has **zone ""**
and music `sc_boss` (`seg` record), and every marker spawns with a 2000-ms `to`
from a hand. Ours already sent the markers' `to` (from the recorded flight
table: dt 2000, from (439.5, 975.5) — retail's hand is (435, 977)) and the
squids' vid; the boss room's zone was the source room's **"sc"**, which the
original-client server merges into the world (`_world_props`), so the gate never
opened. Fix (`fullrun_sc_gen.cpp`, `ScPack::room`, normal run's boss, game runs
only): zone "" as retail. The empty string is still encoded (StarBreakProtocol
round trip: `zone_: ""` present), as WorldProperties requires the field. Because
the fix is in what the server sends, it covers the Mac and Windows SBPE alike.

The prediction does not depend on how squids move after hatching (§9), only on
the server-chosen marker targets, which are the recorded ones.

**Not changed: esc.** Its boss room keeps zone "schard" (USER-REQUESTED
2026-11-11 for esc rooms, so SBPE tells them apart), so the plugin's gate stays
shut there; zone "" would turn prediction on and drop "schard" for that room. USER-DECIDED 2026-11-21: keep "schard"; prediction stays off in esc.

Checks: probe (zone "", music sc_boss; markers with `move.to` dt 2000);
`sc_run_native_game_verify` 18/18; `esc_run_verify --kernel-only` 28/28; server
boot ready, 0 script errors. Not run with SBPE or the original client.

## 12. 2026-11-21: squid prediction steady, as retail

USER-REPORTED: "squid prediction is very laggy and jittery ... In real
starbreak, it just shows one spot where the squid is going to be exactly, with a
countdown"; then "Just make it so that squid prediction works".

**Wire, before** (one synthetic native client in `sc_run@boss@default`): each
`scboss.summonsb` marker was created with **no** `move`, then a `moveto` of dt
50 ms every ~50 ms for its whole flight — ~40 updates per marker. The client makes
each a new 50-ms `move.to`, so the plugin's box followed the marker with a ~0
countdown. **Retail** (MEASURED, the raid recordings): the marker is created with
ONE `to` (dt 2000) and gets nothing until it hatches (the recorder's `mv`
"end" at +1.99 s). The kernel already hands over that `to`; the shared
publication rule — any law with `to` is a streamed server step — dropped it and
streamed positions instead.

**Change** (shared networking code, narrowed to this one vid; other maps'
long `to` laws — Dumbacon and Lab bosses, ETL — are untouched): a
`scboss.summonsb` law whose `to` has dt ≥ 500 ms is client-flown — in
`native/src/starbreak_server.cpp` (`client_law`, now given the row's vid: no
positions while it flies, one move-to when it ends), `native/src/server_glue_rows.cpp`
(`marker_flight`, the rows builder) and the GDScript fallback
`game/server/retail_game.gd` (`_marker_flight` in `_client_law` / `_live_law`).

**Wire, after**, on both publication paths (native rows and the GDScript
fallback): create with `move.to` {dt 2000}, **0** position updates in flight,
the vid change to `scboss.summons` 2.0 s later, then the squid's usual stream.
Checks: server boot ready, 0 script errors; `sc_run_native_game_verify` 18/18.
Not run with SBPE itself or the original client.

Possible follow-up (not done): the SC platform fragments' phase-5 move into the
line is also one long `to` (lock_final, dt ≥ 1500 ms), which retail's raids show as
client-flown descriptor motion; ours still streams it. Extending the marker rule to
it (or making long `to` laws client-flown generally) changes every map's long `to`
objects and was held back until those can be tested.
