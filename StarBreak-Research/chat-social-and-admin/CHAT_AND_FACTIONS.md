# Chat, factions and shared-server permissions (original client) — 2026-11-09

Server: `game/server/retail_social.gd` (hooked from `retail_game.gd`), C++
`StarBreakServer::send_chat_entry` / `send_faction_roster` and the
`faction_request_received` signal. Client module: two additions in
`native/client/retail_menu.cpp`.

## Chat

| What | How | Wire (Chat MT20) | Seen by |
| --- | --- | --- | --- |
| Room chat | plain text | `CHAT_PLAYER` 0, sender name + accountid | players in the same room |
| Private message | `/t <name> <msg>` (`/tell`), `/r <msg>` | `CHAT_TELL` 1, `target` = recipient | sender and recipient |
| Faction chat | `/f <msg>` | `CHAT_FACTION` 9 | online faction members, any room |
| Faction notices | joins, leaves, ranks | `CHAT_FACTION` 9, no username | online faction members |
| Server messages | command replies, `/announce` | username `BarSteak`, `CHAT_ANNOUNCE` 3 / `CHAT_ERROR` 6 | the player / everyone |
| Portal opened | a new mission portal opening (not a join; not the Star Cathedral) | `CHAT_ANNOUNCE` 3, no username, `<name> has opened a portal to the <zone>` (MEASURED, 27 live lines; `native/src/portal_announce.cpp`) | everyone online; a faction-key portal: that faction only (ours) |
| Star Cathedral | the depository opens it | `CHAT_IANNOUNCE` 4, no username, `A portal to the Star Cathedral has opened!` (MEASURED) | everyone online |
| SC run lines | generators, firing-sequence minutes, cancel | `CHAT_ZONEANNOUNCE` 5 (INFERRED), `research/docs/KEY_DEPOSITORY.md` | everyone in that run |

The server owner's NAME is magenta `#FF00FF` (USER-DECIDED 2026-11-11, "Yes,
magenta"; USER-STATED after: "only my name should be a different color, not the
text I send", so their lines are ordinary `CHAT_PLAYER`) in chat lines and over
their character, for every client with the current module: the server sends `ownerid <accountid>[,...]` (empty: none
online) to every playing client when it changes or the client is new
(`retail_social.gd _send_owner_ids`); the Mac (`retail_menu.cpp` chat_line,
name_texture), Windows (`barsteak_client.cpp`, same) and web (`inject.js`, EX
and Iba wrappers) modules recolour the name Label and the
`WorldView::getNameTexture` texture (desaturated as the client does; the
client caches that texture by name and level, so two players sharing both
would share the colour: names are unique here). Older modules keep the
client's colours. Checks: `wire/owner_chat_wire_check.py` (control, 12/12),
`wire/owner_hue_real_client.py` (Mac client, owner magenta, Bob yellow/white),
`wire/owner_hue_web_check.py` (web client, 5/5), `wire/web_edits_offline_check.py`,
`native/client/windows/verify_offline.py`. Not run: a real Windows client.

Admins who are not the owner have an ORANGE name, `#FF9B00` (USER-REQUESTED
2026-11-18, relayed: "give admins who are not owner a light green name", then
"Actually, scratch that. Give them an orange name"). Every admin tier counts:
full admins (`--admins`, `--admin-accounts`, `--admin-ips`) and semi-admins
(`--semi-admins`, the owner's `/semiadmin`); there is no other tier (faction
ranks are not server rights). The shade is the client's own CHAT_ANNOUNCE
orange, so it reads as part of the palette and stays apart from the yellow
names, friend green, faction cyan and the owner's magenta. The same path as
the owner's: the server sends `adminid <accountid>[,...]` (empty: none) to
every playing client, and the Mac, Windows and web modules recolour those
names in chat lines and over the character (desaturated as the client does).
Precedence: the owner's magenta wins (the owner is never in `adminid`); an
admin's orange then replaces the client's own name colour (yellow, own or
friend green, enemy red); faction names under players and the line text keep
the client's colours. Bots and single-player servers (everyone an admin) get
none, nor does `--admins=*`. Native `NameHues` (`native/src/name_hues.cpp`)
picks the ids, keeps each verdict until the player's name, save, account or
any admin list changes (the rights read the character, ~1 ms with a full
stash), and sends only clients that lack the current list; glue in
`retail_social.gd _send_admin_ids` (once a second, after `_send_owner_ids`).
The hub decides for everyone and tells its room hosts (`admin_ids`, also in
each hand-over; `retail_game.gd hub_admin_ids`). Live: a `/semiadmin` given or
taken away, from Eschaton or a host, shows within about a second, no relog;
the clients redraw lines already in chat too. Web: runtime 20, extension
1.20.0. Checks: `game/tools/name_hues_verify.tscn` (18/18),
`wire/admin_hue_wire_check.py` (11/11), `wire/admin_hue_room_host_check.py`,
`wire/admin_hue_web_check.py` (9/9, web client), `wire/admin_hue_real_client.py`
(Mac client), `wire/web_edits_offline_check.py`, Windows `verify_offline.py`.
Not run: a real Windows client.

Names are coloured by the client (`ChatWindow::ChatLine`): enemy red,
own/friend green, everyone else yellow. "Own" means the line's username
equals GameService's username, which our `Joined` sets to "Tester N", so the
server sends a `chatname` control and the module stores the player's chat
name there. USER-STATED: the `BarSteak` name is hot pink (`0xFFFF69B4`): the
module recolours the name Label of lines named BarSteak **without** an
accountid (player lines always carry one, so a player called BarSteak cannot
fake it). Body colours come from the client's own table: tell `#afafff`,
announce orange `#ff9b00`, error red, admin magenta, friend green, faction
cyan `#00ffec`.

## Factions

- The Eschaton Faction Registry (object 222, `lobby.guildreg`) gets the
  native `interactreaction.openfactionregistrar`. The client opens its own
  register window (price shown: 50000 EC; `registerFaction` requires
  EC > 49999) or, once `PlayerData.factionname` is set, the roster window
  (`GetFactionRoster` 45 → `FactionRosterResponse` 46, ranks owner 100 /
  officer 50 / member 0).
- Registering (`FactionAction` 44, type 1) charges 50000 EC server-side too.
  Names: 3–24 letters/digits/single spaces, unique ignoring case. Max 50
  members (our choice; the original's limit is unknown).
- Commands (everyone; 2026-11-10 after USER-REPORTED "faction commands like
  /invite still dont work"):

  | Command | Does | Name source |
  | --- | --- | --- |
  | `/invite <name>` | invite an online player (owner/officer) | USER-STATED (the user types it in the real game) |
  | `/accept`, `/decline` | answer an invite | INFERRED |
  | `/kick <name>` | remove a lower-ranked member (owner/officer) | INFERRED |
  | `/promote <name>`, `/demote <name>` | Member <-> Officer (owner) | INFERRED |
  | `/roster` (`/members`) | member list in chat | INFERRED |
  | `/faction` | summary + all faction commands | ours |
  | `/faction <invite\|accept\|decline\|kick\|promote\|demote\|roster\|leave\|owner> [name]` | the same, one command | INFERRED |
  | `/leave` (`/fleave`, `/faction leave`) | leave your faction | USER-STATED (below) |
  | `/fowner <name>` | hand ownership over | ours |
  | `/finvite /faccept /fdecline /fkick /fpromote /fdemote /froster` | aliases | ours (the first names) |

  Evidence: none MEASURED for the names. The original client sends only
  `FactionAction` CREATE and its strings name no faction command (only the
  `/friend` and `/help` tips); the official-session recordings in
  `~/Library/Application Support/BarSteak/recordings/` are empty headers, the
  SBPE chat capture (`chat_20261006_112723_812`) holds no faction lines, the
  reference plugins only read `PlayerData.factionname`, and the community
  wikis (Fandom, Eschaton Eye) only say an owner "can invite anyone". The
  client's `ResponseCode` enum (MEASURED) shows the live server answered
  faction actions with `RC_IN_FACTION`, `RC_NOT_IN_FACTION`, `RC_NOT_ALLOWED`,
  `RC_FACTION_MAX_MEMBERS` and `RC_ALREADY_FACTION_RANK` (so ranks changed by
  some action), not how they were typed. The replies are ours too.
  Clashes: nothing else used `/kick`, `/accept`, `/decline`, `/promote`,
  `/demote` or `/roster`. `/leave` used to disconnect (ours, not live).
- `/leave`, USER-REPORTED 2026-11-10: "/leave also shouldnt make u leave the
  game. It makes u leave the faction". The original client runs only
  `/crash`, `/lag`, `/tmult`, `/xdldebug` itself (MEASURED, its strings) and
  our compatibility module passes `/leave` on, so it always reached the
  server; ours answered with the module's "leave" control (back to the
  menu). Now `retail_social.gd` takes it first: "You left <faction>.", the
  members hear "<name> left the faction." (`CHAT_FACTION`). INFERRED, no
  capture: outside a faction "You are not in a faction."; an owner leaving
  hands the faction to the highest-ranked member ("<name> left; <heir> now
  owns the faction."); the last one out disbands it ("<faction> had no other
  members and is disbanded."). `/disconnect` still leaves the game.
- `CreatePlayer.factionname` is updated at once in Eschaton/Home, otherwise
  at the next room (a refresh respawns the avatar).
- Store: `--factions=<path>`, else `factions.json` beside `--profile`, else
  `factions.json` beside the `--profiles` folder (the hosted server: USER-
  REQUESTED 2026-11-09, factions used to be lost at every restart there),
  else `user://server-factions.json`; memory only under `--no-persistence`
  with none of the three. Written atomically at every change. The server
  prints `RETAIL_FACTIONS <count> from <path>` at start
  (`research/tools/starbreak_faction_store_verify.py`: kill, restart, intact).

## Friends

USER-REQUESTED 2026-11-10 (relayed): "add /friend to the thing". Native
`RetailFriends` (`native/src/retail_friends.cpp`), called from
`retail_social.gd`; everyone may use it.

| Command | Does | Name source |
| --- | --- | --- |
| `/friend <name>` (`/friend add <name>`) | mark a player as a friend: online, or known here (a save in `--profiles` or a list of their own) | `/friend` MEASURED (the client's tip: 'use the "/friend" chat command to mark other players as friends'); `add` INFERRED |
| `/friend`, `/friends`, `/friend list` | the list, who is online | INFERRED |
| `/unfriend <name>`, `/friend remove <name>` | unmark | INFERRED |

What the client does with it (Mac client 1.14.6, disassembly, read-only):

- `UserLinksMessage` (MT_USER_LINKS 43: `ignoreid` 1, `friendid` 2, repeated
  strings) — MEASURED: `UserLinks::update` clears its map, then ORs 1 into
  each ignore id and 2 into each friend id, so every message is the whole
  list. `ChatWindow::ChatLine` draws the speaker's name green when
  `lookup(line.accountid) & 2` (after enemy red and self green; else yellow);
  `WorldView::getNameTexture` draws the nameplate green the same way (else
  white). So the server sends the friends' account ids. Ours are
  `barsteak-dev-<client id>`, new at every connection, so the list holds the
  online friends and is sent again whenever one logs in.
- The login line, MEASURED in a live capture
  (`references/chat_20261006_112723_812`): `CHAT_FRIEND` (8), no username,
  "1 friend online: Venum". The plural ("2 friends online: A, B"), silence
  with none online, and "<name> is online." to those who marked a player
  when they log in are INFERRED.
- Refusals: the client's `ResponseCode` enum has `RC_UNKNOWN_USERNAME`,
  `RC_IS_ALREADY`, `RC_IS_NOT`, `RC_IS_SELF` (MEASURED that they existed);
  our replies' wording is ours: "No player named X.", "X is already your
  friend.", "X is not your friend.", "You can not add yourself as a friend."
- One-sided: marking needs no answer from the other player (the tip says
  "mark"). 100 friends at most (ours). `/ignore` is not implemented
  (`ignoreid` is always empty). There is no friends window in the client.
- Store: lists by player name, `--friends=<path>`, else `friends.json`
  beside the faction store (hosted: `/home/ubuntu/barsteak-data/friends.json`
  beside the profiles folder), written atomically at every change. The
  server prints `RETAIL_FRIENDS <count> from <path>`. A rename (`/set name`)
  moves the player's own list.

## Who may use which command

A single-client server (Singleplayer, `--max-clients=1`) allows everything.
On a shared server only the accounts in `--admins=Name1,Name2` (`*` = all,
for test servers) get admin/cheat commands. USER-STATED: "It should play like
regular starbreak": everyone else gets `/help /clear /items /item
/<shell> items /numbers /players /who /version /home /lobby /disconnect` and the
chat/faction commands. `/map`, `/revive`, `/loadcode`, mission settings and
all cheats are admin-only. `/announce <msg>` (`/broadcast`) is admin-only.

## Checks

- `research/tools/starbreak_social_verify.py`: 3 protocol clients. Since
  2026-11-10 it also checks a regular player's `/invite` is a faction command
  (not "Unknown command"), `/decline`, the `/finvite`/`/faccept` aliases, and
  that a non-admin officer's `/invite` reaches Carol and her `/accept` joins,
  then `/roster`, `/members`, `/faction promote`, `/demote` and `/kick`: 31/31 (2026-11-10).
  `starbreak_faction_store_verify.py` (still the `/finvite` alias): 11/11.
- `research/tools/starbreak_journey_verify.py` (now `--admins=*`): 24/24.
- Real client: `BARSTEAK_OFFICIAL=0 "Verify Original Client.command" ui
  research/tools/ui-scripts/chat-factions.txt` — room chat, replies, the
  registry, roster, faction chat and `/announce`. Screenshots in
  `builds/verification/starbreak-social-20261109/`.
- Not checked in the real client: tells and multi-player faction chat (need
  two real clients); covered by the protocol test only.
