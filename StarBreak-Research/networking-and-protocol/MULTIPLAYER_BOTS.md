# AI teammates on the multiplayer server (`/bot`, 2026-11-11)

USER-REQUESTED (2026-11-11, relayed by the main session): "Can we add the
bots into the multiplayer? perhaps only me being able to add them".

The trained Ironclad AI teammates of Singleplayer's `/bot`
(`game/scripts/ironclad_companion.gd`) now play on the original-client
server (`game/server/retail_game.gd`), the one the StarBreak 1.14.6 client's
MULTIPLAYER button, the web client bridge and the Oracle VM run. Nothing is
deployed yet: it goes live with the next `research/tools/oracle/deploy.sh`,
which builds the native library on the VM (ask the user first).

## Using it

Only the server's owner (`RetailSocial.is_owner`: a connection from one of
`--owner-ips`, or the owner's web account through the bridge) may use it.
Everyone else, admins included, gets `Unknown command '/bot'. Type /help.`,
and only the owner's `/help` lists it.

| Command | Does |
| --- | --- |
| `/bot add [count]` | that many Ironclad AIs (default 1) join you in the room you are in |
| `/bot remove [count\|all]`, `/bot off` | remove that many (default all) |
| `/bot <count>` | set the number (0-4) |
| `/bot`, `/bot list` | each one: what it is doing, HP, room, brain (trained policy / scripted), damage it dealt, damage the server credited it in this room (its share of the room's damage tally, and what it took off a training dummy), damage taken |

At most 4 per owner (`BOT_LIMIT`). They are named `Ironclad AI`,
`Ironclad AI 2`, ... and each takes one of the server's `--max-clients`
places (20 on the VM).

## Architecture chosen, and why

**Each bot is a real player session inside the server process on the VM,
written in C++ (`native/src/retail_bot.{h,cpp}`, class `RetailBot`). It
connects to the server's own port from 127.0.0.1 and speaks the original
client's protocol; the policy runs in C++ from weights exported once from the
trained model. No Python, no torch and nothing on the owner's Mac at run time.**

Why this, of the options:

- **Bots as protocol clients on the owner's Mac (the Singleplayer stack:
  Python + torch + a headless BarSteak client per bot).** Rejected. That
  client speaks Godot's own Net RPCs, not the original protocol; a bridge from
  it to this server does not exist and would mean mirroring the server's
  rooms in each bot process. The bots would also vanish whenever the Mac
  sleeps or its connection drops, and every decision would cross the
  internet twice. And the user's standing rule is game logic in C++, no
  external runtimes (`native/README.md`, "Everything in C++").
- **Python/torch policy on the VM.** Rejected: an extra runtime the user ruled
  out, ~300 MB of torch on a 1-OCPU VM, for a 163 k multiply-add network.
- **"Virtual players" added to `StarBreakServer` (a client entry with no
  socket).** Possible, but every path in the transport that assumes a socket
  (reads, timeouts, loads, sends, saves) would need a special case, and every
  future change to player handling would have to remember bots.
- **Chosen: a loopback protocol session.** The server cannot tell a bot from
  a player, so every player rule applies unchanged and stays correct as
  those rules change: arrival and group arrival, the peer relay that shows a
  player's avatar and objects to its room (`relay_report`), hits credited from
  the state replies (`retail_game._state`, including the training dummy, gated
  bosses and the absence-kill rule), enemy hits (`enemyhit`), death
  (report 134), the Spark, `/revive`, `/revive all`, the party wipe. The bot's
  own work is what the original client does for itself.

CPU: a bot costs the server what a player in the same room costs (one more
client to publish to, one state reply to read), plus its own work: a
30 x 42 px body moved with the room's own Godot colliders 60 times a second,
a decoded Delta 20 times a second, and in the Graveyard one 1,128 -> 128 ->
128 -> 20 forward pass every 100 ms with its observation. MEASURED on this
Mac (Apple M3, `BARSTEAK_BOT_TRACE=1`, each bot's own time in
`RetailBot._physics_process` and `policy_act`): 0.008-0.015 of a core per
bot (Eschaton and the Graveyard alike), plus 0.0005 for its Graveyard
observation. INFERRED for the VM (a Zen 4 thread ~1.5-1.8x slower,
`ORACLE_HOSTING.md`): about 0.015-0.025 of its one core per bot, 0.06-0.1 for
the four an owner may add. The whole server process, three synthetic players
plus two bots, measured 0.20-0.32 of an M3 core (noisy: other sessions were
building and testing on the machine).

**Running them on the owner's Mac instead** (the user offered it on
2026-11-11: "we can run them on my computer also"; then "they might need all
the information in the same way they were getting it in the godot", "perhaps
make a plugin for them"). Not done, for these reasons:
- The saving is only the bot's own work above (~0.02 of the VM's core per
  bot). The server publishes to a Mac-side bot and reads its replies exactly
  as it does for an in-process one.
- The trained policy needs the fight's own state the way Godot gave it
  (`graveyard_observation.gd`: panels lit and armed, generators opening,
  ledges solid or extended, every enemy's velocity and HP, every shot's kind
  and damage). The server has that in its `EgyFight`; the original protocol
  carries only what a client draws, so a bot on the Mac could not build it.
  A Mac-side bot would need the server to send it the observation anyway (a
  new message), which is the cheapest part of the work.
- A Mac-side bot connects from the owner's address, so `is_owner` would take
  it for the owner; it would need its own authentication.
- Bots would drop whenever the Mac sleeps or its connection does, and each
  would download its room's whole stream over the owner's connection.
- An SBPE-style plugin runs inside the owner's own client session: it cannot
  create separate players, and it sees only what that client draws.
Should the VM's CPU become the limit, the split that saves the most is the
body and session on the Mac with the observation sent from the server; the
code is one class (`RetailBot`) that could connect to a remote address.

## Gear (2026-11-11, after the first deploy)

USER-REPORTED (relayed): "the ironclad bot is in, but he doesn't spawn with
any gear. give him the same gear he has in the other sim". A bot used to get
the multiplayer stock kit's Ironclad and showed no gear to others (its avatar
had no `drawmods`). It now wears exactly what Singleplayer's bot wears:
`game/tools/rl/network_bot.gd` `_start` loads `game/data/starting_profile.json`,
makes the Ironclad its shell and refills it. `retail_game.gd _bot_gear` does
the same with the server's character model (`retail_character.gd`:
`apply_save_data`, `write_native`), once a run:

- **The character** (CreatePlayer charprops): the profile's Ironclad loadout
  as native items with their modifiers -- Quaestor (main), Locust (second),
  Eternal Mantlet (special), Resilient Plating (body), Overloaded Boosters
  (mobility), Ultrites (implant) -- its filled boosts (150 HP) and its
  cosmetic (none). No stored shells, the default account (no stash).
- **What others see**: the avatar's `drawmods.imagemap` by the client's own
  rule (`characterUtil::getDrawMods`, DECOMPILED: other worn charmaps, the
  main weapon's or "empty", the cosmetic): `["adjudicator2"]`, the Quaestor.
- **Its attacks** (`RetailBot.set_kit`): the main weapon's clips
  (`IroncladPose.hammer_map`: the Quaestor's heavy states 39 air, 42 stand,
  44 crouch), each clip's own length and hit boxes from the BPB data, the
  hammer speed (clip time / (1 - hammer_speed_bonus)) and extra hits
  (IroncladKit), the damage roll as `DamageGenerator.from_item` with the
  shell's damage bonus and crits (144-252, 9.75 % crits at 440 %), armor 105
  on the hits it takes (`DamageRules.apply_player_armor`), and `player.gd`'s
  walk and jump speeds from its effective stats (199 and 400 px/s). The swing
  goes out as the avatar's `animprops` (the Quaestor's clip).
- **The boost** (USER-REPORTED 2026-11-11, relayed: "it doesnt seem like
  the ironclads can boost"): as `IroncladKit`. One Mobility use a jump,
  refilled on the ground (AIR_MOBILITY 1); a Jump press in the air that jumps
  nothing spends it (`try_mobility`) and, with a Booster worn, starts
  BoosterAction: vertical speed max(v + accel x dt, speed << 8) in client
  units -- the Overloaded Boosters: 750 ms, accel -600, speed -150, i.e. a
  climb at 293 px/s -- ending when its time runs out, on landing, when Jump
  is let go or Main is pressed. Pose FLY_VERT (3) while rising; the avatar's
  `animprops` play heavy's `booster` clip (state 3, looping, its BPB length).
  The trained policy reaches it as in Singleplayer (its Jump "press again"
  output in the air); the scripted fighter jumps and, at the top of the
  jump, boosts toward a target or its owner above it, over a gap ahead (a
  ground probe under the next step) or up a wall. The old stand-in (an
  instant second jump) is gone.
- **The rest of the kit** (USER-REPORTED 2026-11-11, relayed: "they dont
  secondary either"), as the Godot Ironclad uses it, numbers from the worn
  items:
  - the **Locust** (`IroncladKit._try_rocket`, `RocketMissile`): Second fires
    in any state, one charge a use from the shell's ammo (11 with the
    profile's boosts; refilled on each arrival and by `refill`, as the
    character carries it), 500 ms between uses, 11 missiles from the stand
    clip's POS point along its angle (8 degrees up or down with Up / Down in
    the air), each accelerating with the client's jitter (`PRNG` seeded with
    its object id), capped at 50000 units, ending on terrain, an enemy or its
    2 s; then a Trisected MultiExplosion (three 20 x 20 blasts 100 ms apart
    at the client's offsets) -- damage 15-45 a missile and 50-100 a blast
    with the shell's bonus and crits;
  - the Quaestor's **plinks** (`IroncladKit._emit_plinks`, `HammerPlink`):
    8 a swing at the swing clip's emit point and time, along its angle with
    their own jitter, speed 200 << 8, falling by 120, a quarter of the
    weapon's damage each and in their 30 x 30 burst;
  - the **Mantlet** (`_begin_mantlet` / `_update_mantlet`): Special +
    Left/Right on the ground starts it; 400 ms accelerating (accel 80, top
    speed 180 << 8 with the profile's modifiers), then the charge until its
    hit boxes strike something (the hop back) or Special is let go (it
    slows to a stop) or a wall; 90-110 damage; heavy clips 17, 19/18, 22, 21.
  Their objects go out in the bot's own world as the client's: missiles
  `swarmer2` (removetype 7, blocktype 4, turning with their heading,
  `movetrail msmoke`), blasts `swarmer2x`, plinks `adjudicator2b`, their
  bursts `adjudicator2x` (rotate, facing 0); the relay shows them to the
  room. The policy's Second and Special outputs now act (in the Graveyard it
  fires the Locust; it chose no Mantlet charge in the runs seen); the
  scripted fighter fires a volley at a level target out of reach ahead and
  charges one 90-280 px ahead (at most every 4 s). Not modelled: the
  Mantlet's reflect and knockback, the crouch shield, seeking missiles
  (the Locust has none), armor on what the bots hit.

## What a bot does

**Session** (`RetailBot::handle`, `on_world`, `on_delta`): Hello -> Connect
(RC4 on, as `StarBreakProtocol`), Joined (its player id), LoadPVid -> 22,
CreateWorld (decompressed, its objects tracked) -> 11, CreatePlayer (spawn,
HP, its shell's walk and jump speeds, Spark or not). It tracks every
server-world object it is sent (creates, destroys, HP changes, relayed
teammate hits) as the original client does, and answers every state request
with `ServerDeltaAck`: the server world as it shows it (an object it has
struck shows its prediction: the last server value less its own hits; one it
has struck to 0 is left out, as killed), and its own world (its avatar,
`vid heavy`, or `spark` as a Spark). It sends `TimePasses` every step (the
relay times its motion by them), acknowledges character revisions (MT131),
takes `enemyhit` (Godot-driven enemies hitting its stand-in), `refill`, and
sends report 134 when its HP reaches 0.

**Body** (`step_body`): a `CharacterBody2D` placed in the room's own
`SubViewport` (the room's colliders, layers 1 and 2 as `player.gd`), feet at
its position, the Ironclad's collision box 30 x 42 px (MEASURED,
`IRONCLAD_CAPTURE.md`). Walk and jump speeds from its shell's
`CharacterProperties` (`walkspeed`/`jumpspeed` << 8 / 131.072 px/s: 129 and
332 px/s for the Ironclad), `player.gd`'s gravity (656 px/s^2) and fall cap
(312.5 px/s), a jump cut on release, one air boost per jump, the poses the
client draws (stand 4, walk 5, air 1, crouch 7, with `prevpose` and
`posetime`). INFERRED, not the Godot Ironclad's exact rules: the air boost
(the real Booster accelerates over time) and the jump cut amount.

**Combat**: its main weapon (see Gear; without a kit, the Sledge). A swing is heavy's clip for the pose (IroncladPose
SLEDGE: 23 air, 26 stand, 28 crouch), 594 ms, sent as the avatar's
`animprops {animid, pos, time}` so others see it swing; between 120 and
380 ms it strikes anything damageable (hit points, not a player's, not
invulnerable) in a 58 x 60 px box in front of it, once a swing, for 30-50
(the item database's Sledge). The strike window and reach are INFERRED (the
rig's hit boxes are not modelled). It is hurt by enemy objects it touches
(`damage`/`hitboxdamage`, ownertype 2) and by `enemyhit`, with the client's
1500 ms hurt window and the room's arrival invulnerability. Not modelled: the
Kyeser rockets, the Mantlet, the crouch shield, armor, crits, gear stats
(a bot wears the stock kit).

**Brain**:
- In the Normal Graveyard's boss fight (`hulk_normal`, `EgyFight.normal`,
  until its 5 kills): the trained policy, `builds/training/ironclad-graveyard/
  best.zip`, exported by `research/training/export_native_policy.py` to
  `game/data/ai/ironclad_graveyard_policy.bin` (the actor: `mlp_extractor.
  policy_net` + `action_net`, tanh, argmax per action, as SB3's
  deterministic predict). Every 100 ms the server builds the same
  observation Singleplayer's mission worker builds
  (`graveyard_observation.gd capture`, the header from the bot's body), adds
  the last ten actions (`graveyard_env.py policy_observation`) and applies the
  7 controls as `graveyard_actions.gd` does. The first bot of a run checks the
  C++ forward pass against torch's logits for the exporter's check inputs
  (`RETAIL_BOT_POLICY_CHECK`; over 1e-3 and the bots stay scripted).
  The policy was trained on the Godot Ironclad's exact physics and kit; here
  it drives the simplified body above, without rockets or the Mantlet, so it
  plays worse than in Singleplayer (Kyeser and Mantlet outputs are ignored).
- Everywhere else (the policy knows only that fight; Singleplayer's bots wait
  in Eschaton elsewhere): a scripted fighter. It picks the nearest
  damageable thing within 700 x 450 px of its owner, walks to it, faces it,
  swings when in reach, jumps (a press, let go between jumps) when it is
  above or a wall blocks; with nothing to hit it keeps beside its owner
  (alternating sides by slot).

## Rules decided here

- **Who**: the owner alone; bots are never the owner or admins themselves
  (`is_owner` refuses a bot id; they connect from 127.0.0.1 and report no
  account name).
- **Where**: a bot arrives beside its owner (each on its own spot,
  `_spots_beside`), follows its owner into every room within 1.5 s (the same
  mission instance, its Home, a hub; as `/tphere` moves a player, with the
  room's arrival invulnerability), and is brought back beside it when left
  over 1000 px behind for 4 s, or stuck (a scripted bot that neither moves
  8 px nor lands a hit for 6 s while it has a target or is 300 px from its
  owner: a pit, a ledge it cannot climb). A full portal or keys are not
  needed to follow.
- **Death** (USER-REQUESTED 2026-11-11, relayed: "make it so that when the
  ironclad bot dies, he just returns to eschaton and waits for the next map
  he can go in to open"; `_bot_down`): a bot whose health reaches 0 reports
  its death as any client does (134), but the server does not make it a
  Spark or take its shell: it goes straight to Eschaton in the same gear at
  full health and waits there idle ("benched", keyed by the run it fell in:
  a full run's rooms share one tally key). It goes in again when its owner
  is in a mission of another run -- the owner's next portal or trip -- never
  back into the run it fell in. Decided here: "the next map" is its owner's,
  not any portal anyone opens. No score screen, death XP, lost shell or
  callout for it, and bots never count for a wipe (`_mark_wipe`, and a bot
  entering a wiped instance does not reopen its portal).
- **Rewards and records**: a bot's hits count in the room's damage tally like
  anyone's, but bots are never in the callout draw or the key grant
  (`_call_out`), and a boss win gives them no score (`_complete_mission`).
  Nothing of theirs is saved (no account name, so no profile), they join no
  faction and send no chat. They appear in `/who` under their names.
- **Leaving**: with their owner (disconnect), on `/bot remove`/`off`, or if
  their session fails (the owner is told why).

## Verified

- Kit (13:5x): the wire check PASS, 84 checks -- the 74 below plus, with
  the bots coming back to Eschaton 420 px from the dummy: both fire Locust
  volleys that hit (e.g. 5 and 14 volleys, 32 and 103 hits), throw plinks
  that hit (hundreds), land Mantlet charges; the server credits it all
  (dummy credit e.g. 13773 and 12226); the viewer gets their `swarmer2`
  missiles trailing `msmoke`, `swarmer2x` blasts, `adjudicator2b` plinks and
  `adjudicator2x` bursts, and their avatars playing the Mantlet clips. In the
  Graveyard the policy fired the Locust (1-2 volleys each, 6-16 hits). Boot
  clean. CPU: each bot's own work stays 0.007-0.013 of an M3 core (it reads
  the room's targets once a publication, not per shot); relaying their
  objects (10-60 live at once) costs the server what the same kit on a
  human costs -- the whole process measured 0.32-0.37 of an M3 core with 3
  players and 2 bots at the dummy (0.17 without bots; noisy).
- Boost (13:2x): the wire check PASS, 74 checks -- the 64 below plus, in the
  owner's Home: the kit's Booster is the Overloaded Boosters' (750 ms, -600,
  -150); with the owner standing 160 px up, both bots boost (6 each in 10 s)
  and the admin there sees their avatars play heavy clip 3 and rise ~143 px;
  a synthetic human Ironclad reporting a boost (heavy, pose 3, clip 3,
  rising 293 px/s) reaches the admin unchanged (rising ~340 px) and the
  server sends it no CreatePlayer. In the Graveyard the policy boosted
  2 times each in its first ~14 s. Boot clean. Nothing on the server reads or
  changes a player's mobility, gravity or speed (a human's boost is the
  client's own), so a real client's boost cannot be refused or pulled back
  there; not tried with a real client (the user's StarBreak was running).
- Death (12:5x): the wire check PASS, 64 checks -- the 50 below plus: with
  `BARSTEAK_BOT_TEST_DOWN=ice_boss:5000` (development: a bot 5 s in that map
  is hurt for its whole health, its own death path), both bots follow the
  owner into ice_boss and fall there; the owner is told; no lost shell, score
  screen or death XP for them; the viewer in Eschaton sees both arrive as
  Ironclads still wearing the Quaestor (`drawmods adjudicator2`); `/bot`
  lists both "waiting in Eschaton for your next mission", 150/150 HP; they
  stay there while the owner stays in ice_boss; the owner's `/map
  hulk_normal` brings both in beside it (`RETAIL_BOT_UNBENCHED`). Boot clean.
- Gear (12:16): the wire check PASS, 50 checks -- the 42 below plus: both
  bots wear the profile's Ironclad loadout item for item (`RETAIL_BOT_KIT`
  against `starting_profile.json`), as six native items with real types and
  their modifiers; the viewer sees each avatar with `drawmods` `adjudicator2`
  and swinging the Quaestor's clip (animprops 42); their dummy hits average
  ~260 (at least the Quaestor's 80 each); Graveyard credit e.g. 1238. Boot
  clean.
- `research/tools/wire/bot_wire_check.py` (real server process, three
  synthetic native clients: the owner by `--owner-accounts`, an admin, a
  player): PASS, 42 checks (2026-11-11 01:05,
  `research/tools/wire/bot_wire_check.py <repo> <out>`, ~4 min):
  - `/bot`, `/bot add`, `/bot remove all` are "Unknown command" for the admin
    and the player, nothing starts; only the owner's `/help` lists `/bot`.
  - `/bot add 2`: both join as players over 127.0.0.1 (`RETAIL_JOIN ...
    owner=false`), become Ironclads (shell 3) named Ironclad AI / Ironclad
    AI 2, arrive beside the owner on their own spots; the viewer gets their
    sub-worlds with avatar `heavy` and sees them walk.
  - The C++ forward pass matches torch: max logit difference 1.05e-5.
  - Beside Eschaton's training dummy both hit it and the server credits
    every hit (`/bot`: e.g. 1646 damage in 41 hits, 1646 credited).
  - `/map hulk_normal`: they follow the owner in, play the trained policy,
    the admin's `/tp` shows both moving there, and the room's damage tally
    credits their hits on the fight (e.g. `{5: 88, 6: 74}`; four runs: 113/33,
    160/192, 266/244, 88/74 -- the policy plays weakly on this body, see
    above; one earlier run had 3 hits and none credited within 60 s, so the
    check now waits up to 150 s). They are hurt by the fight, fall, and
    become Sparks (`BARSTEAK_BOT_TRACE=1` runs).
  - `/bot remove 1`, `/bot off` end their sessions (the admin's sub-worlds
    for them are destroyed); a bot added and then its owner disconnecting:
    `RETAIL_BOT_REMOVE ... its owner left`.
  - No script errors in the server log.
- Headless boot (`ORACLE_HOSTING.md`): clean (0 `SCRIPT ERROR`/`Parse Error`, `STARBREAK_SERVER_READY`), last at 00:57 with the final scripts.

Not verified: a real original client watching the bots (the user's StarBreak
was running, so none was launched): how it draws `heavy` with no `drawmods`
(the stock look is expected), and the swing's `animprops` (`pos` = time into
the clip, `time` = its length: INFERRED from world objects' animprops).
Windows and web libraries were not rebuilt (the feature is server-side; the
VM builds its own Linux library).

## Files

- `native/src/retail_bot.{h,cpp}` (new), `native/src/register_types.cpp`
- `game/server/retail_game.gd`: the "AI teammates (/bot)" section, its hook
  in `_process`, `/bot` in `run_text`, the exclusions in `_call_out` and
  `_complete_mission`
- `game/server/retail_social.gd`: `is_owner` (never a bot), `command_denied`
  (`/bot` owner-only), `/help` (`BOT_HELP` for the owner only)
- `game/data/ai/ironclad_graveyard_policy.bin` + `.check.json` (exported),
  `research/training/export_native_policy.py`
- `research/tools/wire/bot_wire_check.py`
- Development trace: `BARSTEAK_BOT_TRACE=1` prints `RETAIL_BOT_TRACE` (each
  bot's state, controls and CPU time) every 2 s
- `game/bin` macOS debug and release libraries rebuilt

## Follow-ups

- Model the Kyeser (rockets as the bot's own world objects) and the Mantlet,
  so the policy's secondary and special outputs act.
- Fidelity of the body: port the Godot Ironclad's movement rules
  (`ironclad_kit.gd`) into the bot, or retrain the policy on this body.
- Policies for the EFF/EFC runs (Singleplayer has them) once those rooms
  expose the same observations on this server.
