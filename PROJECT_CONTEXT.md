# BarSteak compatibility and source context

This note records the compatibility contract, source references, and historical
decisions behind the current codebase. Active engineering prompts link here so
they can focus on the implementation work without repeating the background.

## Client and content context

BarSteak is the project name. Its current standalone server supports the existing
StarBreak desktop and web clients' binary protocol. Existing missions, item and
character catalogues, retained room captures, and BPB descriptors are part of the
current implementation and research inputs. Some implementation notes cite
measurements, disassembly, or decompiled client behavior; retain those citations.

The original StarBreak server source is not available in this repository.
Descriptions of its likely architecture are historical inferences, not verified
facts. Project naming does not establish ownership or a license for third-party
content. Existing license notices, credits, asset restrictions, and attribution
still apply. This documentation change does not establish permission to reuse
third-party material or claim that all content is original.

The project notes identify Derelict's textures, robot enemies and Custodian art
as original project content. Its calibration uses retained StarBreak references
for scale, placement and timing. Keep original artwork and reference inputs
distinct when describing or changing the mission.

## Engineering compatibility contract

The port replaced the Godot-dependent server implementation with standalone C++
(live on the A1 since 2026-11-29; Godot removed from the source the same day).
Preserve the deployed protocol, current supported-client behavior, save formats,
and verified gameplay behavior. Compare against the previous standalone build
and the existing fixtures (the Godot implementation is in the git history). Keep measured results, user
requirements, inferences, and unverified claims labeled accurately.

Do not change live services, contact official game servers, or deploy as part of
a local source or documentation task. Follow AGENTS.md and current user
authorization for operational access.

## Retained art calibration rules

# StarBreak art reference rule

User direction (2026-11-13): always consult real StarBreak maps before deciding
the size or placement of any game art, including backgrounds, scenery, doors,
platforms, foreground terrain, and custom mission props.

Enemy animations must use the full frame counts of comparable regular
StarBreak enemies. Consult the actual BPB clips for the frame counts and
timing; do not substitute a few repeated poses for a complete animation.

All Derelict map textures, including enemies and terrain, must be original
art. Real StarBreak remains a reference for scale/placement/timing, not a
source of reused sprite pixels in this mission.

Use original client sprites/BPB descriptors and captured retail room data as
the scale and placement baseline. Inspect the relevant real map in the client
or its retained captures. Record the reference and units in the applicable
design note; one logical pixel equals two native client pixels / 512 mp.
Simulator generation choices are not evidence of the original server's rules.
For original content, adapt the closest measured references and identify any
inference rather than presenting an arbitrary size as a native-game fact.

The Derelict reference study is in
`research/artifacts/derelict/reference-study/` and its original doorway sprite
references are in `research/artifacts/derelict/materials/`. Consult
`research/docs/DERELICT_ART_PASS_V3.md` for this pass's calibration and decisions.


## Historical stack rationale (2026-11-21)

The following records the earlier request, measurements and inferences.
Use CODEX_BRIEF.md for current engineering directions.

## Phase 2 target stack (USER-REQUESTED 2026-11-21: "use what the actual starbreak runs on")
The real StarBreak client (`mvmmoclient`) is a custom C++ engine. Its linked
libraries, MEASURED with otool on 2026-11-21, are SDL2 (+ image, ttf, mixer),
OpenGL, Google protobuf-lite (the network messages), glog (logging) and the
Steam API. The original server code isn't available. It most likely shares
that C++ world code, without graphics or sound, and runs on AWS Linux.

Build the standalone server the same way:
- plain C++17;
- POSIX sockets, or standalone asio if you need it;
- protobuf-lite-style messages, reusing our existing encoders such as
  `native/src/fullrun_pb.*` and the server codec;
- glog-style logging;
- a fixed-tick world loop.

No game engine and no SDL on the server.

### Update (USER-STATED 2026-11-21)
"we don't have to do everything the same as starbreak as long as there is
something faster/better that will function the same."

The stack above is a reference, not a requirement. Pick whatever is fastest
and most reliable, as long as wire output and gameplay stay identical and the
wire checks pass. For example:
- C++20;
- kqueue/epoll, or asio, event loops;
- one process with a thread per room instead of a separate room-host process
  per room, if that saves memory without hurting isolation;
- flat structs instead of dictionary-like values;
- encoding without extra copies.

Record each choice, with before/after measurements, under "Decisions" in
`PORT_PROGRESS.md`.
