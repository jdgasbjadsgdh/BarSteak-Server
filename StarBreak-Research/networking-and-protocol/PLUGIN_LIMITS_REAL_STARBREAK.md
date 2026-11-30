# What a client plugin can and can't do on real StarBreak (1.14.6)

USER-ASKED 2026-11-14: "based on everything u have learned about real
starbreak, what is the most a plugin can do to help the player? can items be
spawned in? stuff like that" — and, later, "or even altering the client
without plugins".

Analysis only, from notes already in this repo. Nothing was sent to, probed on
or tested against official servers, and no client was launched.

Tags: **MEASURED** (captures, logs), **DISASSEMBLED/DECOMPILED** (client
binary), **COMMUNITY** (SBPE's hand-kept registries/README), **INFERRED**.

## Short answer

- **No, a plugin cannot spawn, duplicate or upgrade items on the official
  servers.** Items, stats, currency and progress live on the server. A plugin
  can only change what its own screen shows, and the server's next update
  replaces it.
- The real client predicts things so the game feels instant: its own movement,
  shots and hits. Those predictions don't count. On the official server the
  client sends only its **inputs and time steps**, never its world state, and
  the server runs the game from them.
- Altering the client in any other way (a patched executable, a memory editor,
  edited files, changing the network traffic, or a home-made client) hits the
  **same ceiling**. The limit is the server, not the method.
- What a plugin *can* do is show the player information the client already
  has, and improve the interface. That is what SBPE does.

## 1. How the work is split

| | The client | The server |
|---|---|---|
| Own movement, shots, hits | predicts them locally at once (DISASSEMBLED, `NET_SMOOTHNESS.md` §1.1) | INFERRED: re-simulates each player from the inputs it receives |
| What the client sends | inputs (MT14), time steps of 10–40 ms (MT15), an ack for every update (MT13) (DISASSEMBLED, §1.1) | never asks for the client's world state: 0 of ~222,000 live updates (MEASURED, §1.3) |
| Item data | none built in: item descriptions are requested and arrive over the wire (DECOMPILED, `SBPE_CLIENT_MODEL.md` §3) | owns every item's numbers |
| Per-room rules | reads them | sends gravity, movement multiplier, entry invulnerability time, stash/teleport permissions per world (DECOMPILED, `SBPE_CLIENT_MODEL.md` §6) |
| Enemies, bosses | draws them; runs the motion laws it's given | simulates them (`SBPE_CLIENT_MODEL.md` §9, §11.4) |
| Damage events | draws the numbers | sends them: value, crit, armour, place (DECOMPILED, §7) |

## 2. Verdicts

| Area | Verdict on official servers | Evidence |
|---|---|---|
| **Spawning items** (inventory, stash, chests, ground drops, shops) | **Blocked by the server.** A locally added item would only be drawn by this client until the next inventory update replaces it. | Item data is server-sent (DECOMPILED). INFERRED for spawning itself: nothing the client sends carries items. |
| **Duplicating items** | **Blocked.** The project's own earlier live trial found no duplicate: the server's next inventory showed the item gone, and the client crashed out of sync. | MEASURED (`ITEM_FLOW_INVESTIGATION.md`, 2026-10-31) |
| **Changing an item's stats or modifiers** | **Visual only.** A tooltip can be rewritten; the real numbers stay on the server. | DECOMPILED (§3) + INFERRED |
| **Currency, purchases** | **Blocked.** The project's item audit found the server checks purchases against its own record. | MEASURED (audit, cited in `ITEM_FLOW_INVESTIGATION.md`) |
| **Damage numbers** (colour, size, place, hiding, merging) | **Client-side possible.** It's purely display. | DISASSEMBLED (`TOASTER_ANCIENT_SHELLS.md` rounds 19–21: `WorldView::handleDamage`, `HitNumberGraphic`) |
| **Real damage, crits, kills** | **Blocked / visual only.** The client's numbers are its prediction; the server's own simulation decides. | DECOMPILED (client damage generator) + INFERRED (server re-simulation) |
| **Player HP, heals, invulnerability** | **Treated as server-side.** Not measured, and the project won't measure it on official servers. | INFERRED |
| **Movement: air jumps, speed, position, collision** | **Probably blocked.** A local change makes the client disagree with the server's re-simulation rather than becoming real. Not measured. | DISASSEMBLED (client side) + INFERRED (server side) |
| **Information the client already has** | **Client-side possible.** A plugin can read every object in the room and its properties, the room's geometry, other players in the room, and every damage number. Most bosses don't send their real HP, so a boss HP bar can't be exact. | DECOMPILED (`SBPE_CLIENT_MODEL.md` §10, §11) + COMMUNITY (SBPE README, cited in `SBPE_CLIENT_MODEL.md` §8) |
| **Information the client doesn't get** | **Not possible.** Item numbers before the server describes them, drop tables, enemy AI, unopened rooms. | DECOMPILED (§9) |
| **UI and quality of life** (overlays, keybinds, zoom, FPS, textures, sounds, chat) | **Client-side possible.** | DECOMPILED (`FRAME_CAP.md`), project modules |
| **XP, levels, deeds, account, saves** | **Blocked by the server.** The client's own saved file holds settings only (for example the VSync and ally-number options). | MEASURED (`FRAME_CAP.md`: `LocalStorage.pb` contents) + INFERRED |

## 3. Altering the client without a plugin

| Method | What it can reach |
|---|---|
| The game's own settings | legitimate options: VSync off (up to 100 simulation steps a second, the client's own maximum, `FRAME_CAP.md`), hiding ally numbers, etc. |
| Swapping texture or sound files | visual and audio only. This project loads its art add-ons at run time instead, because the Steam install must never be modified. |
| A patched executable or a memory editor | exactly what a plugin reaches: everything inside the client process, nothing on the server. |
| Changing the traffic between client and server | the client only sends inputs and acknowledgements, so the server still runs the game. Not explored: sending anything non-standard to official servers is against this project's standing rule. |
| A home-made client | the same as above. The server's rules apply to whatever connects. |

Any of these used against official servers also risks the account, and
the project's rule is never to send anything non-standard there.

## 4. On our BarSteak server

We control both sides, so the answer changes:

- **Items can be spawned** with admin commands: `/give`, `/item`, `/spawn
  chest` (including EC), `/give implant slot`. Also `/heal`, `/nohit`,
  `/rapid`, `/savecode`/`/loadcode`, `/opensc`, `/kill`
  (`CHAT_ADMIN_COMMANDS.md`).
- **Our server trusts the client more than the official one does.** It trusts
  player movement and client-reported combat (`ORIGINAL_CLIENT_SERVER.md`,
  "Architecture and boundaries"), asks for the client's world state to credit
  damage (`NET_SMOOTHNESS.md` §1.4), and checks no jumps or air jumps
  (`TOASTER_ANCIENT_SHELLS.md` round 22).
- That is why our client modules can do things that would be pointless on
  official servers: refill air jumps after a Toaster combo, draw the Extra Hit
  as the player's own number, stretch hit boxes. Our server agrees with them.
- It also means a modified client could do more on BarSteak than on the
  official game. `ORIGINAL_CLIENT_SERVER.md` already lists an authoritative
  player simulation as remaining deployment work.
- Our own SBPE helpers stay inert outside simulator sessions
  (`SBPE_SIMULATOR_GUARD.md`).

## 5. The strongest legitimate features for official servers

All of these only read what the client already has, or change the interface:

1. **Information overlays:** DPS and total damage, HP bars where the server
   sends real HP, a damage log.
2. **Maps** of rooms the client has received.
3. **Timers:** the SC portal (~20 minutes, `SBPE_CLIENT_MODEL.md` §8), the
   Star's 3 s, cooldowns.
4. **Readable tooltips:** the modifier table is fully decoded
   (`SBPE_CLIENT_MODEL.md` §1).
5. **Camera zoom** and frame pacing (VSync off).
6. **Visibility:** texture swaps, minimal textures, sound cues, number styles.
7. **Comfort:** keybinds, chat highlighting, lag diagnostics.

## Scope and gaps

- This report stops at the line between what the client can and can't decide.
  The notes record some open questions about how much the official server
  trusts certain client reports. Mapping or testing those against official
  servers is out of bounds, and they are not covered here.
- Two research helpers for this report were stopped by Anthropic's safety
  filter. So SBPE's validation files and source, and our modules' full hook
  list, were not audited line by line. The sections above rest on the docs
  cited.
