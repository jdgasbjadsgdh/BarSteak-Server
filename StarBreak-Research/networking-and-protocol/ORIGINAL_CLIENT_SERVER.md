# Original StarBreak client simulator

This is the original Mac 1.14.6 client running against our local Godot/C++
server. Normal startup opens the original title with Singleplayer and
Multiplayer choices. The installed Steam client is unchanged.

## Run it

Current status, root causes and evidence: `NATIVE_CLIENT_STATUS_2026-11-09.md`.

From Steam (official servers + Singleplayer + Multiplayer, SBPE optional): set
StarBreak's Launch Options to
`"<project>/BarSteak Steam Launch.command" %command%`. It runs the installed,
unmodified game with the compatibility library injected; the title offers
PLAY (official), SINGLEPLAYER and MULTIPLAYER. `builds/starbreak-compat/steam-launch.conf`
loads SBPE and holds optional `BARSTEAK_OFFICIAL` / `BARSTEAK_MULTIPLAYER`.

Separate test copy: double-click `Play Original Client Local.command` or the prepared
`builds/starbreak-compat/BarSteak Retail Test.app`, then select Singleplayer.
The launcher starts its own server on a free loopback port and stops that
server when this client closes. There is no play-session time limit.

Prepare or refresh the separate app with:

```bash
python3 research/tools/prepare_starbreak_mac_client.py
# Refresh launcher metadata without copying the original executable again:
python3 research/tools/prepare_starbreak_mac_client.py --refresh-launcher
```

Logs: `builds/starbreak-compat/logs/<timestamp>-<pid>/{server,client}.log`.
Native saves: `builds/starbreak-compat/client-data/server-profile.json`.
This is separate from the normal Godot player's save. Existing native saves
are preserved; `/reset` explicitly applies the current Godot starting kit.
Fresh profiles get `game/data/starting_profile.json`: Wildfire active,
Ironclad/Duskwing/Fabricator in Home bays, gear, boosts, cosmetics, and stash.
`/quick` defaults off and is per native session/profile.

Useful environment overrides:

- `BARSTEAK_GODOT=/absolute/path/to/Godot`
- `BARSTEAK_CLIENT_DATA=/absolute/isolated/test-profile`
- `BARSTEAK_START_MAP=hive` (development shortcut; normal start is Eschaton)
- `BARSTEAK_MULTIPLAYER=host:port` (explicit separate endpoint)
- `BARSTEAK_SBPE_DYLIB=/absolute/path/to/your/Mac/SBPE.dylib`

An unset Multiplayer endpoint gives a local explanatory message. It does
not try a nonexistent localhost server. Godot-client multiplayer and native
multiplayer use different protocols. No Oracle instance has been deployed.

## Architecture and boundaries

`native/src/starbreak_protocol.*` implements bounded framing, native Hello,
RC4 streams, protobuf and CreateWorld compression. `starbreak_server.*`
implements connections, room loading, time credit, environment diffs,
character/inventory persistence, and native state feedback.

`game/server/starbreak_server.tscn` is the normal server entry point.
`retail_game.gd` runs existing Godot rooms in separate viewports and exports
their live geometry, art, hurtboxes, interactions and attacks. Native combat
predictions return through real WorldState acknowledgements and damage the
same Godot encounter receivers. Enemy AI uses the native player's position.
The protocol tests can still use the older standalone EFF script entry.

Movement, weapon execution, projectiles, animation, inventory UI and sound
use the original client. The remaining custom encounter/adapter code retains
GDScript. Six full runs use native simulation; generated EGY still uses the
existing reference bridge. This is an incremental C++ port, not a claim that
the entire Godot game has been ported or that public multiplayer is ready.
Player movement and client-reported combat are trusted for local development;
authoritative player simulation/authentication remain deployment work.
Other native players' avatars replicate, but their projectile/construct
replication is incomplete.

`retail_character.gd` converts the shared Godot character and item model to
native messages. `retail_catalogue.gd` supplies missing starter descriptions
using the authored Godot values and recorded native item families. These
simulator-only types use IDs above 10000. Derived descriptions establish
playability; they are not evidence of exact original retail balance.

`retail_commands.gd` reuses the shared AdminCommands parser. Item aliases,
modifier caps, currency, boosts, keys, healing, invulnerability, save codes,
reset, map travel and room settings use that parser. Native clipboard,
chat clear and damage actions are adapted through the compatibility module.
Save codes retain the native document as an extra backup while keeping the
shared Godot save shape. Native `/bot` is explicitly unported; it reports that
fact instead of starting a disconnected Godot teammate. Godot host/join and
SBPE editor commands are not native-server equivalents. Enemy-health number
rendering and death/rapid/nohit flows still need broader native integration
coverage; do not describe every command as fully validated.

## Client preservation

Preparation validates original SHA-256
`8ab9adf4a5900a18532f3403bd07f9515fb59f4afbc5e8ebdb795aeeaf698d57`.
The copied executable's text differs only at offset `0x85e26` (the official
Connect encryption compare). The compatibility library now sets that byte at
runtime for each connection — encrypted for official servers, plain for ours —
so the test copy and the unmodified installed executable behave the same.

`native/client/retail_menu.cpp` is an independent compatibility dylib. Runtime
hooks validate the pinned executable's instruction prefixes. They add title
choices, local menu layout, shared chat command forwarding, native persistence
reports, safe-world silent refill, custom visual bounds, collision-only art
suppression and the shipped SC glass-pivot correction. SBPE can be injected
alongside it. The app's native launcher preserves the Launch Services process
ID so Finder launches and the server's parent watchdog agree.

The Mac Hello parser requires fixed32 hid. CharacterProperties.type selects
the shell (1/2/3/5); CreatePlayer.playertype selects character (1) or Spark
(2). Confusing those produced Spark Duskwing sessions and fatal Ironclad /
Fabricator loads. A new connection normalizes old saved player-kind values.
Mac runtime validation does not establish Windows-client runtime support.

## Repeatable verification

```bash
./Verify\ Original\ Client.command view      # screenshots (+ research/tools/native_view_compare.py)
./Verify\ Original\ Client.command death     # hub / solo / rapid / Spark / revive
./Verify\ Original\ Client.command commands  # every shared command, by effect
./Verify\ Original\ Client.command clear     # assisted completion of every boss map / run boss
./Verify\ Original\ Client.command ui research/tools/ui-scripts/lifecycle.txt
./Verify\ Original\ Client.command          # entire native weapon/Hive suite
./Verify\ Original\ Client.command weapons  # weapon matrix only
./Verify\ Original\ Client.command hive     # entry, stages, clear and exit
python3 research/tools/starbreak_journey_verify.py
/Applications/Godot.app/Contents/MacOS/Godot --headless --path game \
  --no-persistence res://tools/retail_world_verify.tscn
/Applications/Godot.app/Contents/MacOS/Godot --headless --path game \
  --no-persistence --script res://tools/starbreak_protocol_verify.gd
python3 research/tools/starbreak_server_verify.py
```

The native verifier launches the actual executable with an isolated profile,
never the user's ordinary native save. It drives the client's original key
edge method and observes real native WorldState and equipment reports.
Each weapon case creates a fresh native world, so a previous Fabricator drone
or lingering projectile cannot make another weapon appear to work. The
probe receives real native attacks. Ordinary games never instantiate the
driver, and test-placement controls require `BARSTEAK_NATIVE_VERIFY`.

Reports go to `builds/verification/native-play/<timestamp>-<pid>/verification.json`.
A finished run records its failure count and closes the test client. Set
`BARSTEAK_VERIFY_KEEP_OPEN=1` to inspect the final view. The Hive scenario
uses the shipped starting Soidal, actual portal input, normal stage health
and timers, and admin invulnerability to isolate encounter integration from
survival skill. Diagnostic placement sets up the player near the target;
it does not reduce boss health, call the boss's damage method directly, or
skip stage gates. It is not a claim of a fair unassisted solo clear.

## Findings and evidence, 2026-11-08

Artifacts: `builds/verification/starbreak-world-integration-20261108/`.

- `weapon-matrix.json`: 112 distinct weapons, 113 compatible shell/weapon
  cases, all passed. Wildfire 35, Duskwing 27, Ironclad 24, Fabricator 27.
  Source is the isolated `native-play-v4/verification.json`; its later Hive
  attempt used an obsolete placement helper and is not Hive-clear evidence.
- `journey-result.log`: 24/24 independent TCP checks, including actual room
  messages, Home, equipment travel, generated forest AI, and multiple peers.
  This is protocol/server evidence, separate from executing the native client.
- `retail_world_verify.log`: all item mappings and modifiers, default shell
  bays, all exported rooms, required native world properties, non-damageable
  hub fixtures, damageable dummy, opening sequence and portal order.
- `quick_mode_verify.log`: 94/94 shared Godot quick-mode/panel checks; shutdown
  reports existing resource leaks. `command_hud_verify.log` had a separate
  one-second DPS-boundary assertion failure; do not count it as all passing.

Concrete native issues found:

1. Custom collision terrain must keep draw=true for native world-bounds
   calculation. The module suppresses only its fallback art. draw=false on
   every Hive collider caused the empty-world crash.
2. The spawn marker must survive subsequent publications. TileMap::generate
   looks it up again when WorldView is recreated; removing it caused the
   real resize/focus crash with `missing spawn obj`.
3. Zero-size visual bodies were culled by their anchor. A drawable-only
   MapInfo::getTouching adapter uses cached actual animation bounds, retaining
   native z sorting. Large Hive background/body art now renders.
4. Native damage target indexes test protobuf field presence, not numeric
   damage/HP values. Hub props omit those fields entirely. The training dummy
   has one real hurtbox and retains hit feedback without dying.
5. Closed SC glass has a shipped sprite-pivot discrepancy. The native fix
   copies the known matching glass transforms, preserving its original art.
6. Native room acknowledgement, old-room packet races, equipment reports,
   own-player z updates, and menu attachment all required explicit handling.
   In-flight previous-room events are epoch-tagged and ignored after travel.
7. Sending only a total input mask does not synthesize key-down events for
   secondary attacks. The verifier uses the real updateInput edges instead.
8. CreatePlayer retains old local projectiles; fresh worlds are essential
   for an isolated weapon matrix.

Open work includes full native command semantics, full visual-transform and
custom immediate-draw export, multiplayer combat replication, authoritative
player simulation, generated EGY's remaining port and Oracle deployment.
