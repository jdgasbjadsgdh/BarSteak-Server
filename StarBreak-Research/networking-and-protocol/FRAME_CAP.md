# Original client frame cap (2026-11-12)

USER-REQUESTED 2026-11-12: "Starbreak seems to have an fps cap. can we remove it?"

## Cause (DECOMPILED, StarBreak 1.14.6, Mac x86_64 and Windows PE32 builds)

- **VSync.** `main` creates the window with
  `vsync = !Settings::getOption("disableVsync")` (Graphics menu, "VSync",
  ticked unless the player unticked it) and `XDL_SetVsync`
  (Mac `0x1000fb2e0`, Windows `0x4e34d0`) calls `SDL_GL_SetSwapInterval(1)`.
  Every frame then waits for the display: 60 frames a second on a 60 Hz panel
  (this Mac's built-in Liquid Retina display, MEASURED with system_profiler).
  Neither the user's settings nor the test profile has `disableVsync` set
  (MEASURED: no such key in either `LocalStorage.pb`).
- **A frame is a simulation step.** `Stage::Run` (Mac `0x100075ea0`, Windows
  `0x465080`): `NowMS`, `XDL_DoEvents` (input), each element's `update(dt)`,
  draw, `XDL_Present`. `GameClient::update` calls
  `WorldClient::doTimePasses` (Mac `0x1000f53f0`, Windows `0x4e09c0`):
  - `elapsed = NowMS - last` (`+0x74` Mac, `+0x44` Windows), times
    `flags::tmult` (1.0 as shipped);
  - `elapsed <= 9`: `usleep((10 - elapsed) * 1000)` and return, no step;
  - else `last = now`, `n = ceil(elapsed / 40)`, and `n` times a TimePasses of
    `elapsed / n` ms: `ClientWorld::addTimePasses` steps the local world and the
    TimePasses goes to the server (MT15).
  - `ClientWorld::addTimePasses` (Mac `0x100015a30`, Windows `0x40e740`)
    refuses any dt outside 10..40 ms.
- So the step rate is the frame rate, never more than 100 a second. A frame
  drawn without a step shows the same world again. Above 100 frames a second
  nothing new can be drawn, and steps shorter than 10 ms do not exist in this
  client or its protocol.
- Per step (`ClientWorld::internalUpdate`): every foreign (server) subworld is
  advanced by dt scaled to the time-buffer lead (8/10 .. 17/10, in pieces of at
  most 60 ms), the player's own subworld by dt once. Contact and damage checks
  (`NativeObject::playerOwnerUpdate`: `findPlayerDamage`, `getTouching`,
  hitbox hits) run once per step.
- The game ships the other configuration itself: unticking VSync gives steps of
  10 ms + one frame's draw (the frame after a step usleeps to the floor and
  draws a repeat), and a 120 Hz display gives 10 ms steps too. Live players
  already send 10-11 ms TimePasses that way.

## Change (native/client/retail_menu.cpp, native/client/windows/barsteak_client.cpp)

In BarSteak sessions (SINGLEPLAYER / MULTIPLAYER, `barsteak_session`):

- swap interval 0 (`SDL_GL_SetSwapInterval`, checked each frame);
- `Stage::Run` is hooked: before the original runs (so before input is polled)
  it sleeps until just before the step floor (last step + 10 ms; Mac 1.5 ms
  early, Windows 2 ms), on the client's own `NowMS` clock (Mac:
  `mach_absolute_time` with `TimeUtil::offset_`/`timebaseInfo_`; Windows: QPC
  with `TimeUtil::offset_`/`frequency_`). Menus and loading (no step within
  100 ms): 10 ms per frame, so nothing spins.
- `doTimePasses` is hooked: it waits out the rest so the original starts
  exactly on the floor and sees 10 ms (Mac: usleep to within 0.3 ms, then
  sched_yield; Windows: a high-resolution waitable timer, else Sleep, then
  Sleep(0)). Every frame is one step of exactly 10 ms, no repeated frames.
  The original step code is not changed.

Official sessions: nothing paced; when an official session starts after a
BarSteak one, the swap interval goes back to the player's own setting
(`!disableVsync`). The Mac module never touches the swap interval before the
first BarSteak session.

`BARSTEAK_FPS_CAP=1` (Windows also `fps_cap=1` in barsteak.ini) keeps the
original cap everywhere: no hooks at all. Development: `BARSTEAK_FPS_PROBE=1`
(Mac) logs FPS_RATE (frames, steps, messages sent by type, TimePasses dt) each
second and drives a fixed input script on the simulation clock with FPS_STEP
lines; `research/tools/perf/fps_parity.py` compares runs;
`research/tools/ui-scripts/fps-parity.txt` is the run.

## Measurements (MEASURED 2026-11-12, Mac, test app, Singleplayer Home)

`research/tools/ui-scripts/fps-parity.txt` with `BARSTEAK_FPS_PROBE=1`, the
probe's script on the simulation clock (run right 1.5 s, jump held 1.5 s,
primary fire held 3 s, run left 1.5 s). Logs in builds/starbreak-compat/logs:
capped 20261112-162342-18050, first uncapped 20261112-162655-19790 (frame
woken at the floor only), final 20261112-163035-21035.

| | capped (stock, VSync 60 Hz) | uncapped, first try | uncapped, final |
|---|---|---|---|
| Stage frames / s | 119.7 | 93.2 | 99.8 |
| steps (distinct frames) / s | 60.0 | 93.2 | 99.8 |
| TimePasses dt | 16 (34 %), 17 (62 %) | 10 (25 %), 11 (74 %) | 10 (98 %) |
| MT15 TimePasses / s | 60 | 93 | 99.8 |
| MT13 state reports / s | 20 | 20 | 20 |
| MT14 inputs, MT128/129/132 kit reports | unchanged (on input / every 2 s) | unchanged | unchanged |
| run speed right / left (px/s) | 457.03 / -457.03 | 457.03 / -457.03 | 457.03 / -457.03 |
| run vx | 29952 | 29952 | 29952 |
| jump apex (y units / 256) | 275.086 | 275.070 | 275.039 |
| jump apex / landing after takeoff (ms) | 650 / 1350 | 645 / 1346 | 650 / 1342 |
| jump arc, max diff vs capped (best alignment) | - | 1.79 | 1.25 |
| primary (srepeater) shots in 3 s | 45 | 45 | 45 |
| primary 3-shot cycle (ms) | 50+67+83 = 200 | 64+65+75 .. 55+66+86 = 202-208 | 60+70+70 = 200 |

- Movement and jumps: the same (speed identical to the unit; apex within
  0.05; times within one 60 Hz step, which is where the takeoff and landing are
  sampled).
- Primary fire: steps of 10-11 ms fired the starter weapon ~2.4 % slower
  (mean 67.9 ms vs 66.7): its 3-shot cycle is 200 ms and the overshoot past
  each step is not carried (INFERRED from the gaps); 200 ms is 12 whole 60 Hz
  steps and 20 whole 10 ms steps, so exact 10 ms steps match 60 Hz. A timer
  that is a multiple of 10 ms is exact at 100 Hz; at 60 Hz only multiples of
  50 ms are.
- `bulletx` (a second object kind; impacts, INFERRED from its irregular timing) varies: 77 / 73 / 75.
- Title screen (no BarSteak session) in every run: swap 1, ~120 frames, no
  pacing: stock.
- This Mac's display: 60 Hz (NSScreen.maximumFramesPerSecond). SBPE's FPS
  counter counts every Stage draw, repeats included: 145 with VSync unticked
  (USER-REPORTED) is ~72 steps drawn twice (INFERRED from the loop above).
- Server cost: +40 MT15 per player per second (a few bytes each), which our
  server only sums into a frame clock (starbreak_server.cpp MT15). Live
  servers re-simulate each player's steps (INFERRED, NET_SMOOTHNESS.md), which
  is the likely reason for the client's 10 ms floor; BarSteak never applies
  the change on official servers.

### Repeated frames (USER-REQUESTED 2026-11-12: "make the fps number able go higher")

Between two steps the module draws the last step again while there is time
(a repeat starts only if, at its recent cost + 0.5 ms, it ends before the next
step frame must wake), up to `BARSTEAK_FPS_MAX` (Windows `fps_max`) frames a
second: default 100 = none (USER 2026-11-12: "ok just leave it at 100."),
0 = no limit. Nothing steps in a
repeat (`time_passes` returns without calling doTimePasses, the stock non-step
path without its usleep). Frame counters such as SBPE's count them; motion
still changes 100 times a second.

| limit (logs) | counter (frames/s) | steps/s | dt 10 ms | client CPU % (median of 25 s, ps) | run / jump apex / 3-shot cycle |
|---|---|---|---|---|---|
| 100, default (20261112-164608-28669) | 100.0 | 100.0 | 99.5 % | 9.8 | 457.03 / 275.04 / 200-201 ms |
| 240 (20261112-164442-27548) | 200.0 | 99.7 | 98.9 % | 20.4 | 457.03 / 274.99 / 200 ms |
| none (20261112-164525-28130) | 987.5 | 100.0 | 99.0 % | 51.9 | 457.03 / 275.09 / 200-201 ms |

240 gives 200: repeats fit as whole frames inside a 10 ms step (two frames
per step at ~4 ms apart). One earlier 240 run (20261112-164206-26152) stopped
against something at x=775532 and landed on it (y=941312), unlike every other
run; not reproduced in the rerun (INFERRED: a moving object in Home, not the
frame rate). CPU is the test client under Rosetta, 100 % = one core.

### Drawing between steps (Mac; USER-REQUESTED 2026-11-12, "perhaps images can be generated inbetween updates?")

`BARSTEAK_FPS_SMOOTH=between` (or `ahead`; off by default): frames follow the
display (swap interval 1), steps stay exactly 10 ms on their own timeline
(`smooth_time_passes`: every step due when a frame starts, each handed to
doTimePasses as 10 ms; a stall over 60 ms uses the stock catch-up), and
`WorldView::draw` runs with every object moved to where it was at the frame's
time (between the last two steps, i.e. 10 ms behind the newest; `ahead`:
along the newest step's motion), then put back. The camera, names and bars
follow (WorldView::updateOffsets reads the player's center inside draw,
DECOMPILED 0x1000e1840). Objects that moved since the newest step, new ones,
and jumps over 64 px per step are drawn where they are.
For comparison, BarSteak's Godot client steps at 60 Hz and draws only the
player and the camera between steps (player.gd, room_camera.gd).

MEASURED (test app, same probe script; logs 20261112-170222-35900 at steps,
20261112-170308-36456 between):

| | at steps (default) | between |
|---|---|---|
| steps / s, dt | 100, 10 ms (99.7 %) | 100, 10 ms (100 %) |
| run / jump apex / fire (srepeater) | 457.03 / 275.04 / 90 | 457.03 / 275.04 / 90 |
| frames / s | 100 | ~117 (VSync here gives ~2 frames per 60 Hz refresh, 3 and 13.5 ms apart) |
| drawn player vs steady motion at draw time (px, max) | 0.33 | 0.00 |
| simulated 60 Hz screen, motion per refresh | 4.6 or 9.1 px (spread 29 %) | 5.7-7.7 px (spread 9-10 %) |
| client CPU (median) | 9.4 % | 6.9 % |

The simulated screen samples the newest presented frame every 16.7 ms from an
arbitrary phase; which frames macOS actually shows was not observed (no
screen capture), so the real spread is INFERRED to be at most that. Visual
delay: 10 ms behind the newest step (INFERRED; by construction).
A glFinish after each frame (to force one frame per refresh) changed nothing
measurable and was removed.

Up to 240 (USER 2026-11-12: "Can we increase smoothness to accomodate up to
240 fps?"): smooth mode follows the display, so a 240 Hz screen gets a drawn
frame per refresh (INFERRED; no screen over 60 Hz here). With VSync off,
`BARSTEAK_FPS_MAX` over 100 paces smooth frames on a fixed cadence instead
(0 = 1 ms apart). MEASURED, between + 240 (log 20261112-171448-43343): 240.0
frames/s, every frame drawn at its own moment (0.00 px from steady motion),
steps 100/s at 10 ms (100 %), run/jump/fire unchanged, client CPU 13.9 %.
Side by side on this 60 Hz screen (USER-REPORTED): "the right one [between]
is better".

### Graphics menu toggle (USER 2026-11-12: "In-game Graphics menu")

A row "BarSteak Smooth Motion" under the game's own Graphics options, made
with the dialog's own `addCheckbox` (DECOMPILED: Mac GraphicsOptions()
0x1000b1eb0, addCheckbox 0x1000b2760, refresh 0x1000b28b0, reset 0x1000b2a10;
Windows 0x4974b0, 0x497240, 0x496eb0, 0x497090). Stored like the stock rows
(Settings option `barsteakNoSmoothMotion`, set = off), so it is ON unless
unticked; "Reset to defaults" turns it back on. Read every 250 ms, so a click
applies at once. `BARSTEAK_FPS_SMOOTH` (Windows `smooth_motion=`) overrides it.
Only BarSteak sessions are ever drawn smoothly; official play is unchanged.
With the row on, frames are drawn up to 240 a second (VSync off) unless
`BARSTEAK_FPS_MAX` / `fps_max=` is set (USER 2026-11-12: "my fps doesnt go
to 240 when I activate it"; it followed the 60 Hz display before); 100 or less
then follows the display. The 240 path is the one MEASURED above (240.0 fps,
0.00 px off, CPU 13.9 %).
MEASURED (Mac test app): the row shows under "Recommendation Arrow" inside the
dialog (capture), unticking saves `barsteakNoSmoothMotion=true` to the
profile's LocalStorage and the session runs at steps (swap 0, 100 frames,
dt 10); untouched it runs smooth (swap 1, 120 frames, 0.00 px off, run/jump/
fire unchanged, CPU 8.7 %). Windows: built, verify_offline.py PASS (29 hooks,
100 symbols); not run.

Not tested at runtime: the Windows module (built and checked offline with
verify_offline.py only), and the swap-interval restore when an official
session follows a BarSteak one (scripts never join official servers).

## Web client (game/web/barsteak-web-extension/inject.js, runtime 9, extension 1.9.0)

USER 2026-11-12: the toggle for "windows and mac and web". The official
1.14.6 web client (Emscripten asm.js, builds/starbreak-web-client/original)
as the extension edits it; names are this build's (found by their code).

Stock web client (DECOMPILED): `Cja` is WorldClient::doTimePasses, called
from GameClient::update (`xG`) once per frame. Last step at WorldClient +68;
`af()` is TimeUtil::NowMS (whole ms of `performance.now()` since its first
call, base double at `HEAPF64[19826]`); `g[8703]` is flags::tmult. Under
10 ms it calls `_usleep`, which in the browser busy-waits; otherwise it steps
the whole elapsed time (pieces of at most 40 ms) and sends TimePasses
(`CM(conn, 15, ..)`). Frames come from requestAnimationFrame
(`emscripten_set_main_loop(f, 0, 1)`), so a 60 Hz screen gives one step of
16-17 ms per frame and a faster screen gives steps of 10-12 ms with busy
waits between. `Th` is ClientWorld::getObjs; objects keep id +8, x +16,
y +20 (1/256 px); the player is world +672, its vx +220 and vy +224
(MEASURED: +220 is 29952 while running, +224 runs -48328 .. 40960 in a jump).
`wba` WorldView::draw places the camera from the player inside the draw
(`yba` reads the player's center), as the Mac's updateOffsets does.

Change, only where the extension has edited the client (an unknown client
version gets no edit at all, and with the extension every server socket goes
to the BarSteak bridge, so official play never runs it):

- `Cja` is wrapped (`bsTimePasses`): with smooth motion on, the runtime takes
  every step due on its own 10 ms timeline, each one a call of the original
  with +68 set to NowMS - 10 (`bs_Cja`), none when none is due, and after a
  stall over 60 ms the original's catch-up. Mirrors `smooth_time_passes`.
- After each step every object's position is recorded (`record`,
  `smooth_record`); before `wba` draws, each one that moved by the newest step
  is moved to `prev + (cur - prev) * alpha`, alpha = time since the newest step
  / 10 ms on the client's clock with its fraction (`smoothApply`), and after
  the draw put back (`bsWorldDrawn`, `smooth_restore`). New objects, ones moved
  since the newest step and jumps over 64 px are drawn where they are.
- The browser paces frames to the display; there is no swap interval or frame
  pacing to manage, and no 240 option: a 120/144/240 Hz screen gets a frame
  per refresh, each drawn at its own moment (INFERRED from the unlimited run
  below; no screen over 60 Hz here).
- Graphics row "BarSteak Smooth Motion" (DECOMPILED): GraphicsOptions' ctor
  `P$` (dialog 500 x 540) adds its checkboxes inline (addCheckbox: CheckboxLine
  `e8a(52)` + `uZ(row, label)`, box +48 with checked byte +52 and change
  handlers +32 added by `H$`; the handler is a std::function of vtable 41400,
  whose call `c0` is `Settings::setOption(key, !checked)`; x 60, y = previous
  y + h + 2, `o1` adds the child; last stock row +112, hideRArrow). `O$`
  refresh ticks a box when `aaa(F9(), key)` (Settings::getOption) is false;
  `N$` handleResetToDefaults clears the stock keys with `baa` (setOption +
  save). The three are wrapped (`bsGraphics`); ours is made the same way, key
  `barsteakNoSmoothMotion` (set = off): ON by default, back on with Reset to
  defaults. The page's settings live in `barsteak:LocalStorage.pb` (the
  extension's prefix). Read every 250 ms.
- RUNTIME 9 (loader BUNDLED 9, manifest 1.9.0, web_bridge.gd CURRENT_RUNTIME
  9): an installed loader takes it from the server once deployed.

MEASURED 2026-11-12, headless Chrome 157 with this checkout's extension on the
official page against a local server + bridge (research/tools/perf/web_fps/run.py,
logs builds/web-fps-parity/20261112-175246 and 20261112-175428-unlimited), the
desktop probe's script on the simulation clock from a fresh Home spawn,
compared with fps_parity.py:

| | stock, 60 fps | smooth, 60 fps | stock, no frame limit | smooth, no frame limit |
|---|---|---|---|---|
| frames / s | 60 | 60 | 190 | 806 |
| steps / s | 60 | 100 | 94.9 | 99.9 |
| TimePasses dt on the wire | 15-18 (16: 36 %, 17: 53 %) | 10 (99.7 %) | 10 (49 %), 11 (51 %) | 10 (99.8 %) |
| run right / left (px/s) | 457.03 / -457.43 | 457.03 / -457.43 | 457.03 / -457.43 | 457.03 / -457.43 |
| run vx | 29952 | 29952 | 29952 | 29952 |
| jump apex (px) | 275.074 | 275.023 | 275.012 | 275.039 |
| jump arc, max diff vs the stock run beside it | - | 0.26 | - | 0.28 |
| srepeater shots in 3 s / first cycles (ms) | 45 / 49+66+84 | 45 / 60+70+70 | 45 / 56+74+74 | 45 / 60+70+70 |
| 3-shot cycle, mean of 14 (ms) | 199.93 (199-201) | 200.00 (all 200) | 201.14 (197-209) | 200.00 (all 200) |
| drawn player vs steady motion (px, max) | 0.34 | 0.04 | 2.51 | 0.68 |

- Run speed is identical, jump apex within 0.07 px, and the starter weapon
  fires 45 shots in 3 s with a 200 ms cycle (60+70+70) in smooth mode at any
  frame rate; stock at 60 fps fires 49+66+84 as the desktop at 60 Hz. Stock
  with no frame limit steps 10-11 ms and its cycles wander (197-209 ms, mean
  201.14, 0.6 % slow): the Mac's timer-carry finding, here on the web.
- Smooth mode never busy-waits; stock does under 10 ms.
- With the row unticked the client is stock (the "stock" columns are that
  setting). Unticked live in the in-game Graphics menu: the next second
  went from 100 steps at dt 10 to 60 at dt 16-18 (MEASURED).
- Row MEASURED on the title's and the in-game Graphics menu (screenshots):
  under "Recommendation Arrow", ticked by default; unticking stores
  `barsteakNoSmoothMotion` in `barsteak:LocalStorage.pb`; Reset to defaults
  ticks it again; a reopened dialog shows the stored state.
- Cost, Eschaton lobby (304 objects): record 0.018 ms per step, apply
  0.012 ms per frame. A 300 ms main-thread stall caught up with 8 stock
  TimePasses of 39 ms, then 10 ms steps again (MEASURED).
- asm.js: Chrome 157 has no asm.js translation (its `%IsAsmWasmCode` runtime
  is gone; INFERRED), so the client runs as JavaScript there either way; the
  new asm.js lines use the same forms as the extension's existing edits
  (checked by reading, not by a validator).
- Not run: official play (by construction it never reaches this code), a real
  high-refresh screen, Firefox.
